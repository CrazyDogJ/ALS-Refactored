#include "AlsBlueprintMoveNetwork.h"

#include "AlsCharacterMovementComponent_Extend.h"
#include "Utility/AlsGameplayTags_Extend.h"
#include "HAL/IConsoleManager.h"
#include "UObject/CoreNet.h"

FAlsBlueprintMoveDataContainer::FAlsBlueprintMoveDataContainer()
{
	NewMoveData = &Slots[0];
	PendingMoveData = &Slots[1];
	OldMoveData = &Slots[2];
}

void UAlsCharacterMovementComponent_Extend::CallServerMovePacked(const FSavedMove_Character* NewMove,
	const FSavedMove_Character* PendingMove, const FSavedMove_Character* OldMove)
{
	TGuardValue<bool> Scope(BlueprintMoveDataContainer.bWritingPackedRPC, true);
	Super::CallServerMovePacked(NewMove, PendingMove, OldMove);
}

bool FAlsBlueprintMoveDataContainer::Serialize(UCharacterMovementComponent& Movement, FArchive& Ar, UPackageMap* Map)
{
	if (!FCharacterNetworkMoveDataContainer::Serialize(Movement, Ar, Map)) return false;
	if (bWritingPackedRPC && Ar.IsSaving())
	{
		// Measure after base movement, ALS, dynamic tags and every optional slot have been written.
		// Don't downcast arbitrary archives used by tooling outside CallServerMovePacked.
		static const auto* Limit = IConsoleManager::Get().FindConsoleVariable(TEXT("p.NetPackedMovementMaxBits"));
		const int64 Bits = static_cast<FNetBitWriter&>(Ar).GetNumBits();
		if (Bits > (Limit ? Limit->GetInt() : 4096))
		{
			UE_LOG(LogTemp, Warning, TEXT("ALS: rejected %lld-bit packed movement before RPC. Check movement/tag overhead and Prediction Data."), Bits);
			return false;
		}
	}
	return true;
}

void FAlsBlueprintNetworkMoveData::ClientFillNetworkMoveData(const FSavedMove_Character& Move, ENetworkMoveType MoveType)
{
	FAlsCharacterNetworkMoveData::ClientFillNetworkMoveData(Move, MoveType);
	Input = static_cast<const FAlsSavedMove_Extend&>(Move).SavedBlueprintInput;
}

bool FAlsBlueprintNetworkMoveData::Serialize(UCharacterMovementComponent& Movement, FArchive& Ar,
	UPackageMap* Map, ENetworkMoveType MoveType)
{
	if (Ar.IsLoading()) Input = {};
	// An RPC rejected by the packed-bit limit can reach CMC with an empty bit reader.
	// Reject it before the base serializer tries to read even the timestamp.
	if (Ar.IsError() || (Ar.IsLoading() && Ar.AtEnd()))
	{
		return false;
	}
	if (!FAlsCharacterNetworkMoveData::Serialize(Movement, Ar, Map, MoveType))
	{
		return false;
	}
	if ((CompressedMoveFlags & FAlsSavedMove_Extend::FLAG_BlueprintMove) == 0)
	{
		Input = FAlsBlueprintMoveInput();
		return true;
	}
	// Use this slot's saved tag, not the current active ability. Pending/Old may refer to different abilities.
	const auto* Extended = Cast<UAlsCharacterMovementComponent_Extend>(&Movement);
	if (!Extended) return false;
	uint8 CustomTag = Ar.IsSaving() && Input.AbilityTag != AlsBlueprintMoveTags::Grapple;
	Ar.SerializeBits(&CustomTag, 1);
	if (Ar.IsError()) return false;
	if (CustomTag)
	{
		bool bSuccess = false;
		if (!Input.AbilityTag.NetSerialize(Ar, Map, bSuccess) || !bSuccess || Ar.IsError()) return false;
	}
	else if (Ar.IsLoading())
	{
		Input.AbilityTag = AlsBlueprintMoveTags::Grapple;
	}

	const auto Class = Extended->BlueprintMoveAbilities.FindRef(Input.AbilityTag);
	if (!Class || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated) ||
	    !Class.GetDefaultObject()->SerializePredictionData(Ar, Map, Input.PredictionData))
	{
		if (Ar.IsLoading()) Input = {};
		return false;
	}
	return true;
}

bool FAlsSavedMove_Extend::IsImportantMove(const FSavedMovePtr& LastAckedMove) const
{
	if (!LastAckedMove.IsValid())
	{
		return true;
	}
	const auto& Previous = static_cast<const FAlsSavedMove_Extend&>(*LastAckedMove);
	const auto& OldInput = Previous.SavedBlueprintInput;
	return SavedBlueprintInput.AbilityTag != OldInput.AbilityTag ||
	       !(SavedBlueprintInput.PredictionData == OldInput.PredictionData) ||
	       FAlsSavedMove::IsImportantMove(LastAckedMove);
}
