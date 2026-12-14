#include "AlsBlueprintMoveAbility.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AlsCharacterMovementComponent_Extend.h"
#include "Engine/Blueprint.h"
#include "Utility/AlsGameplayTags_Extend.h"
#include "EdGraphSchema_K2.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/StructureEditorUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "StructUtils/UserDefinedStruct.h"
#include "UObject/CoreNet.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAlsMoveSchemaTest, "ALSExtend.BlueprintMove.AssetAudit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAlsMoveSchemaTest::RunTest(const FString& Parameters)
{
	const auto NewStruct = []()
	{
		return FStructureEditorUtils::CreateUserDefinedStruct(GetTransientPackage(),
			MakeUniqueObjectName(GetTransientPackage(), UUserDefinedStruct::StaticClass(), TEXT("ALS_MoveFields")), RF_Transient);
	};
	const auto Add = [](UUserDefinedStruct* Type, FName Kind, UObject* Struct = nullptr, EPinContainerType Container = EPinContainerType::None)
	{
		return FStructureEditorUtils::AddVariable(Type, FEdGraphPinType(Kind, NAME_None, Struct, Container, false, FEdGraphTerminalType()));
	};

	auto* Schema = NewStruct(); // Starts with a bool.
	if (!TestNotNull(TEXT("Create Blueprint struct"), Schema) ||
	    !TestTrue(TEXT("Add integer"), Add(Schema, UEdGraphSchema_K2::PC_Int)) ||
	    !TestTrue(TEXT("Add vector"), Add(Schema, UEdGraphSchema_K2::PC_Struct, TBaseStructure<FVector>::Get()))) return false;

	AddExpectedMessage(TEXT("Select a Prediction Data struct in Class Defaults."), ELogVerbosity::Warning);
	auto* BP = FKismetEditorUtilities::CreateBlueprint(UAlsBlueprintMoveAbility::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BP_ALS_SchemaTest")), BPTYPE_Normal);
	if (!TestNotNull(TEXT("Create ability Blueprint"), BP) || !BP->GeneratedClass) return false;
	auto* Ability = CastChecked<UAlsBlueprintMoveAbility>(BP->GeneratedClass->GetDefaultObject());
	TestFalse(TEXT("Unconfigured type fails"), Ability->AuditPredictionData().Passed());
	Ability->PredictionData.InitializeAs(Schema);
	FKismetEditorUtilities::CompileBlueprint(BP);
	Ability = CastChecked<UAlsBlueprintMoveAbility>(BP->GeneratedClass->GetDefaultObject());
	const auto Result = Ability->AuditPredictionData();
	AddInfo(Result.Describe());
	if (!TestTrue(TEXT("Blueprint struct survives compilation"), Result.Passed() && Result.MaxBits == 267 && Result.SampleBits == 267)) return false;
	FDataValidationContext ValidContext;
	TestTrue(TEXT("Asset validation accepts bounded type"), BP->IsDataValid(ValidContext) == EDataValidationResult::Valid);
	FInstancedStruct Sample = Ability->PredictionData;
	auto* Memory = Sample.GetMutableMemory();
	for (TFieldIterator<FProperty> It(Schema); It; ++It)
	{
		if (auto* Flag = CastField<FBoolProperty>(*It)) Flag->SetPropertyValue_InContainer(Memory, true);
		if (auto* Number = CastField<FIntProperty>(*It)) Number->SetPropertyValue_InContainer(Memory, -73);
		if (auto* Vector = CastField<FStructProperty>(*It)) *Vector->ContainerPtrToValuePtr<FVector>(Memory) = FVector(321.25, -104.5, 9.0);
	}
	FNetBitWriter Writer(1024);
	if (!TestTrue(TEXT("Serialize non-default Blueprint data"), Ability->SerializePredictionData(Writer, nullptr, Sample))) return false;
	FNetBitReader Reader(nullptr, Writer.GetData(), Writer.GetNumBits());
	FInstancedStruct Received;
	TestTrue(TEXT("Runtime matches audit and round-trips every field"), Writer.GetNumBits() == Result.SampleBits &&
	         Ability->SerializePredictionData(Reader, nullptr, Received) && Reader.GetBitsLeft() == 0 && Received == Sample &&
	         !(Received == Ability->PredictionData));

	// Route an actual user-defined payload through all three CMC slots using this test Blueprint's CDO.
	auto* Movement = NewObject<UAlsCharacterMovementComponent_Extend>();
	Movement->BlueprintMoveAbilities.Add(AlsBlueprintMoveTags::Grapple, BP->GeneratedClass.Get());
	auto& Container = Movement->GetNetworkMoveDataContainer();
	Container.bHasPendingMove = Container.bHasOldMove = true;
	for (auto* Slot : {Container.GetNewMoveData(), Container.GetPendingMoveData(), Container.GetOldMoveData()})
	{
		auto* Move = static_cast<FAlsBlueprintNetworkMoveData*>(Slot);
		Move->CompressedMoveFlags = FAlsSavedMove_Extend::FLAG_BlueprintMove;
		Move->Input.AbilityTag = AlsBlueprintMoveTags::Grapple;
		Move->Input.PredictionData = Sample;
	}
	FNetBitWriter Packet(4096);
	if (!TestTrue(TEXT("Write UDS packet"), Container.Serialize(*Movement, Packet, nullptr))) return false;
	FNetBitReader PacketReader(nullptr, Packet.GetData(), Packet.GetNumBits());
	TestTrue(TEXT("Read UDS packet"), Container.Serialize(*Movement, PacketReader, nullptr) && PacketReader.GetBitsLeft() == 0 &&
	         static_cast<FAlsBlueprintNetworkMoveData*>(Container.GetOldMoveData())->Input.PredictionData == Sample);
	AddInfo(FString::Printf(TEXT("Three Blueprint struct moves with default ALS tags: %lld bits"), Packet.GetNumBits()));

	auto* Dynamic = NewStruct();
	if (!TestTrue(TEXT("Add array"), Add(Dynamic, UEdGraphSchema_K2::PC_Int, nullptr, EPinContainerType::Array))) return false;
	Ability->PredictionData.InitializeAs(Dynamic);
	AddExpectedMessage(TEXT("use bool, number, enum or a bounded struct."), ELogVerbosity::Warning,
	                   EAutomationExpectedMessageFlags::Contains, 0);
	FKismetEditorUtilities::CompileBlueprint(BP);
	Ability = CastChecked<UAlsBlueprintMoveAbility>(BP->GeneratedClass->GetDefaultObject());
	FDataValidationContext InvalidContext;
	TestTrue(TEXT("Reject an empty dynamic array even if its default is small"), !Ability->AuditPredictionData().Passed() &&
	         BP->IsDataValid(InvalidContext) == EDataValidationResult::Invalid);

	auto* Huge = NewStruct();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		if (!Add(Huge, UEdGraphSchema_K2::PC_Struct, TBaseStructure<FVector>::Get())) return false;
	}
	Ability->PredictionData.InitializeAs(Huge);
	const auto Oversize = Ability->AuditPredictionData();
	AddInfo(Oversize.Describe());
	TestTrue(TEXT("Oversized Blueprint struct fails runtime and audit"), !Oversize.Passed() &&
	         Oversize.MaxBits > Oversize.BudgetBits && !Ability->AcceptsPredictionData(Ability->PredictionData));
	Ability->PredictionData.InitializeAs(FHitResult::StaticStruct());
	TestFalse(TEXT("Hit results are not a bounded schema"), Ability->AuditPredictionData().Passed());
	return true;
}
#endif
