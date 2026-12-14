#include "AlsBlueprintMoveAbility.h"

#include "Components/PrimitiveComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Crc.h"
#include "StructUtils/UserDefinedStruct.h"
#include "UObject/CoreNet.h"
#include "UObject/UnrealType.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

namespace AlsPrediction
{
	// Plugin policy, not the engine's per-struct limit. One packed RPC may contain three moves.
	constexpr int32 MaxBits = 768;
	constexpr int32 MovementReserveBits = 1792;
	constexpr int32 LengthBits = 10;
	constexpr int32 HashBits = 32;
	constexpr int32 ReferenceBits = 512;
	constexpr int32 PointBits = 7 + 3 * 64; // FVector_NetQuantize10, including its full precision fallback.

	int32 Budget()
	{
		static const auto* Limit = IConsoleManager::Get().FindConsoleVariable(TEXT("p.NetPackedMovementMaxBits"));
		const int32 PacketBits = Limit ? Limit->GetInt() : 4096;
		return FMath::Clamp((FMath::Max(0, PacketBits) - MovementReserveBits) / 3, 0, MaxBits);
	}

	struct FField
	{
		const FProperty* Property;
		int32 Offset;
		int32 Bits;

		bool Valid(const uint8* Base) const
		{
			const auto* Address = Base + Offset;
			const auto* Numeric = CastField<FNumericProperty>(Property);
			const auto* EnumProperty = CastField<FEnumProperty>(Property);
			if (EnumProperty) Numeric = EnumProperty->GetUnderlyingProperty();
			if (!Numeric) return true; // bool
			if (Numeric->IsFloatingPoint()) return FMath::IsFinite(Numeric->GetFloatingPointPropertyValue(Address));
			const auto* Enum = EnumProperty ? EnumProperty->GetEnum() : Numeric->GetIntPropertyEnum();
			return !Enum || Enum->IsValidEnumValue(Numeric->GetSignedIntPropertyValue(Address));
		}

		void Transfer(FArchive& Ar, uint8* Base) const
		{
			auto* Address = Base + Offset;
			if (const auto* Bool = CastField<FBoolProperty>(Property))
			{
				uint8 Value = Ar.IsSaving() && Bool->GetPropertyValue(Address);
				Ar.SerializeBits(&Value, 1);
				if (Ar.IsLoading()) Bool->SetPropertyValue(Address, Value != 0);
			}
			else
			{
				// Only scalar numeric storage. Never copy a struct's padding, pointers or containers.
				Ar.SerializeBits(Address, Bits);
			}
		}
	};

	template<typename T>
	int64 Position(const T& Ar)
	{
		if constexpr (std::is_same_v<T, FNetBitReader>) return Ar.GetPosBits();
		else return Ar.GetNumBits();
	}

	template<typename T>
	bool TransferTarget(T& Ar, UPackageMap* Map, FAlsBlueprintMoveTarget& Target)
	{
		uint8 Flags = (Target.bValid ? 1 : 0) | (Target.bRelative ? 2 : 0);
		Ar.SerializeBits(&Flags, 2);
		if (Ar.IsError() || Flags == 2) return false;
		Target.bValid = (Flags & 1) != 0;
		Target.bRelative = (Flags & 2) != 0;
		if (!Target.bValid) return true;
		if (Target.bRelative)
		{
			if (!Map) return false;
			UObject* Object = Target.Component.Get();
			const int64 Start = Position(Ar);
			const bool bMapped = Map->SerializeObject(Ar, UPrimitiveComponent::StaticClass(), Object);
			if (Ar.IsError() || Position(Ar) - Start > ReferenceBits) return false;
			// An unresolved reference must stay relative. It consumes its slot and fails gameplay validation.
			if (Ar.IsLoading()) Target.Component = bMapped ? Cast<UPrimitiveComponent>(Object) : nullptr;
		}
		bool bSuccess = false;
		return Target.Point.NetSerialize(Ar, Map, bSuccess) && bSuccess && !Ar.IsError() &&
		       !Target.Point.ContainsNaN() && Target.Point.GetAbsMax() <= WORLD_MAX;
	}
}

// Only the locally registered ability class chooses the type. The sender never transmits a UScriptStruct reference.
struct FAlsPredictionLayout
{
	const UScriptStruct* Type;
	uint32 Hash = FCrc::StrCrc32(TEXT("ALS.Prediction.v1"));
	int32 Bits = AlsPrediction::LengthBits + AlsPrediction::HashBits;
	TArray<AlsPrediction::FField> Fields;
#if WITH_EDITORONLY_DATA
	TMap<TWeakObjectPtr<const UScriptStruct>, int32> Revisions;
#endif

	bool NeedsRefresh() const
	{
#if WITH_EDITORONLY_DATA
		for (const auto& Pair : Revisions)
		{
			const auto* Struct = Pair.Key.Get();
			if (!Struct || Struct->FieldPathSerialNumber != Pair.Value) return true;
		}
#endif
		return false;
	}

	FString Error;

	explicit FAlsPredictionLayout(const UAlsBlueprintMoveAbility& Ability)
		: Type(Ability.PredictionData.GetScriptStruct())
	{
		if (!Type)
		{
			Error = TEXT("Select a Prediction Data struct in Class Defaults.");
		}
		else if (Type == FAlsBlueprintMoveTarget::StaticStruct())
		{
			Hash = FCrc::StrCrc32(TEXT("ALS.GrappleTarget.v1"), Hash);
			Bits += 2 + AlsPrediction::ReferenceBits + AlsPrediction::PointBits;
		}
		else if (Ability.IsA<UAlsGrappleMoveAbility>())
		{
			Error = TEXT("Native grapple requires ALS Grapple Target. Derive other schemas from AlsBlueprintMoveAbility.");
		}
		else
		{
			Append(Type, 0, Type->GetName(), 0);
		}
	}

	void Append(const UScriptStruct* Struct, int32 Base, const FString& Path, int32 Depth)
	{
		const auto* UserStruct = Cast<UUserDefinedStruct>(Struct);
#if WITH_EDITORONLY_DATA
		if (UserStruct) Revisions.Add(Struct, Struct->FieldPathSerialNumber);
#endif
		if (Depth > 8 || (WITH_EDITOR && UserStruct && UserStruct->Status != UDSS_UpToDate))
		{
			Error = Path + TEXT(": nesting exceeds eight levels or the struct needs recompilation.");
			return;
		}
		if (!UserStruct && Struct != TBaseStructure<FVector>::Get() && Struct != TBaseStructure<FVector2D>::Get() &&
		    Struct != TBaseStructure<FRotator>::Get() && Struct != TBaseStructure<FLinearColor>::Get() &&
		    Struct != TBaseStructure<FIntPoint>::Get() && Struct != TBaseStructure<FIntVector>::Get())
		{
			Error = Path + TEXT(": unsupported struct. Use a Blueprint struct or a supported math type.");
			return;
		}

		Hash = FCrc::StrCrc32(*Struct->GetPathName(), Hash);
		const int32 InitialCount = Fields.Num();
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			const FProperty* P = *It;
			const FString FieldPath = Path + TEXT(".") + P->GetName();
			if (P->ArrayDim != 1 || P->HasAnyPropertyFlags(CPF_Transient | CPF_EditorOnly | CPF_RepSkip))
			{
				Error = FieldPath + TEXT(": fixed arrays or non-networked fields are not allowed.");
				return;
			}
			Hash = FCrc::StrCrc32(*P->GetName(), Hash);
			Hash = FCrc::StrCrc32(*P->GetClass()->GetName(), Hash);
			const int32 Offset = Base + P->GetOffset_ForInternal();
			if (const auto* Nested = CastField<FStructProperty>(P))
			{
				Append(Nested->Struct, Offset, FieldPath, Depth + 1);
				if (!Error.IsEmpty()) return;
				continue;
			}
			const auto* Numeric = CastField<FNumericProperty>(P);
			const auto* EnumProperty = CastField<FEnumProperty>(P);
			const bool bBool = P->IsA<FBoolProperty>();
			if (!Numeric && !EnumProperty && !bBool)
			{
				Error = FString::Printf(TEXT("%s (%s): use bool, number, enum or a bounded struct."), *FieldPath, *P->GetCPPType());
				return;
			}
			const UEnum* Enum = EnumProperty ? EnumProperty->GetEnum() : Numeric ? Numeric->GetIntPropertyEnum() : nullptr;
			if (Enum)
			{
				Hash = FCrc::StrCrc32(*Enum->GetPathName(), Hash);
				for (int32 Index = 0; Index < Enum->NumEnums(); ++Index)
				{
					Hash = FCrc::StrCrc32(*Enum->GetNameByIndex(Index).ToString(), Hash);
					Hash = FCrc::StrCrc32(*LexToString(Enum->GetValueByIndex(Index)), Hash);
				}
			}
			const int32 Width = bBool ? 1 : P->GetElementSize() * 8;
			Hash = FCrc::StrCrc32(*LexToString(Width), Hash);
			Fields.Add({P, Offset, Width});
			Bits += Width;
			if (Bits > AlsPrediction::MaxBits)
			{
				Error = FieldPath + TEXT(": prediction data exceeds the per-move budget.");
				return;
			}
		}
		if (Fields.Num() == InitialCount) Error = Path + TEXT(": empty struct.");
	}

	bool Accepts(const FInstancedStruct& Data) const
	{
		if (!Error.IsEmpty() || Bits > AlsPrediction::Budget() || !Data.IsValid() || Type != Data.GetScriptStruct()) return false;
		if (const auto* Target = Data.GetPtr<FAlsBlueprintMoveTarget>())
		{
			return (!Target->bRelative || Target->bValid) && !Target->Point.ContainsNaN() && Target->Point.GetAbsMax() <= WORLD_MAX;
		}
		for (const auto& Field : Fields)
		{
			if (!Field.Valid(Data.GetMemory())) return false;
		}
		return true;
	}

	template<typename T>
	bool Transfer(T& Ar, UPackageMap* Map, FInstancedStruct& Data) const
	{
		uint32 Signature = Hash;
		Ar.SerializeBits(&Signature, AlsPrediction::HashBits);
		if (Ar.IsError() || Signature != Hash) return false;
		if (Ar.IsLoading()) Data.InitializeAs(Type);
		if (auto* Target = Data.GetMutablePtr<FAlsBlueprintMoveTarget>())
		{
			return AlsPrediction::TransferTarget(Ar, Map, *Target);
		}
		for (const auto& Field : Fields)
		{
			Field.Transfer(Ar, Data.GetMutableMemory());
			if (Ar.IsError()) return false;
		}
		return true;
	}
};

const FAlsPredictionLayout& UAlsBlueprintMoveAbility::GetPredictionLayout() const
{
	// Editor struct recompilation may replace FProperty instances without changing the UScriptStruct pointer.
	const auto* Type = PredictionData.GetScriptStruct();
	if (!CachedPredictionLayout || CachedPredictionLayout->Type != Type || CachedPredictionLayout->NeedsRefresh())
	{
		CachedPredictionLayout = MakeShared<FAlsPredictionLayout>(*this);
	}
	return *CachedPredictionLayout;
}

bool UAlsBlueprintMoveAbility::AcceptsPredictionData(const FInstancedStruct& Data) const
{
	return GetPredictionLayout().Accepts(Data);
}

bool UAlsBlueprintMoveAbility::SerializePredictionData(FArchive& Ar, UPackageMap* Map, FInstancedStruct& Data) const
{
	using namespace AlsPrediction;
	if (Ar.IsLoading()) Data.Reset();
	const auto& Layout = GetPredictionLayout();
	if (Ar.IsError() || !Layout.Error.IsEmpty() || Layout.Bits > Budget()) return false;
	uint16 Count = 0;
	if (Ar.IsSaving())
	{
		if (!Layout.Accepts(Data)) return false;
		FNetBitWriter Writer(Map, Layout.Bits);
		if (!Layout.Transfer(Writer, Map, Data) || Writer.GetNumBits() + LengthBits > Layout.Bits) return false;
		Count = static_cast<uint16>(Writer.GetNumBits());
		Ar.SerializeBits(&Count, LengthBits);
		Ar.SerializeBits(Writer.GetData(), Count);
		return !Ar.IsError();
	}
	Ar.SerializeBits(&Count, LengthBits);
	if (Ar.IsError() || Count < HashBits || Count + LengthBits > Layout.Bits ||
	    (!Layout.Fields.IsEmpty() && Count + LengthBits != Layout.Bits)) return false;
	uint8 Buffer[MaxBits / 8] = {};
	Ar.SerializeBits(Buffer, Count);
	if (Ar.IsError()) return false;
	FNetBitReader Reader(Map, Buffer, Count);
	FInstancedStruct Decoded;
	if (!Layout.Transfer(Reader, Map, Decoded) || Reader.GetBitsLeft() != 0 || !Layout.Accepts(Decoded)) return false;
	Data = MoveTemp(Decoded);
	return true;
}

FString FAlsMoveDataAudit::Describe() const
{
	return FString::Printf(TEXT("%s | sample=%d bits, bound=%d bits, budget=%d bits/move"),
		Passed() ? TEXT("PASS") : *Error, SampleBits, MaxBits, BudgetBits);
}

FAlsMoveDataAudit UAlsBlueprintMoveAbility::AuditPredictionData() const
{
	FAlsMoveDataAudit Result;
	// Recheck the schema, including changes to referenced enum assets.
	CachedPredictionLayout.Reset();
	const auto& Layout = GetPredictionLayout();
	Result.BudgetBits = AlsPrediction::Budget();
	Result.MaxBits = Layout.Bits;
	Result.Error = Layout.Error;
	if (!Result.Passed()) return Result;
	if (Result.MaxBits > Result.BudgetBits)
	{
		Result.Error = TEXT("Prediction data exceeds the current packed movement budget.");
		return Result;
	}

	// Use precisely the same framing and codec as ServerMovePacked. Never require a running net driver.
	auto Sample = PredictionData;
	FNetBitWriter Writer(Result.BudgetBits);
	if (!SerializePredictionData(Writer, nullptr, Sample))
	{
		Result.Error = TEXT("Invalid default values or an object reference requiring a live package map.");
		return Result;
	}
	Result.SampleBits = static_cast<int32>(Writer.GetNumBits());
	FNetBitReader Reader(nullptr, Writer.GetData(), Writer.GetNumBits());
	FInstancedStruct Decoded;
	if (!SerializePredictionData(Reader, nullptr, Decoded) || Reader.GetBitsLeft() || !(Decoded == Sample))
	{
		Result.Error = TEXT("Prediction Data defaults did not round-trip exactly.");
	}
	return Result;
}

#if WITH_EDITOR
EDataValidationResult UAlsBlueprintMoveAbility::IsDataValid(FDataValidationContext& Context) const
{
	const auto Parent = Super::IsDataValid(Context);
	const auto Audit = AuditPredictionData();
	if (!Audit.Passed())
	{
		Context.AddError(FText::FromString(Audit.Describe()));
		return EDataValidationResult::Invalid;
	}
	return Parent == EDataValidationResult::Invalid ? Parent : EDataValidationResult::Valid;
}
#endif
