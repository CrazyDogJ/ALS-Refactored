#pragma once

#include "AlsBlueprintMoveAbility.h"
#include "AlsCharacterMovementComponent.h"

// Preserve the ALS gait, stance and rotation payload, including its MoveAutonomous downcast.
class FAlsBlueprintNetworkMoveData final : public FAlsCharacterNetworkMoveData
{
public:
	FAlsBlueprintMoveInput Input;

	virtual void ClientFillNetworkMoveData(const FSavedMove_Character& Move, ENetworkMoveType MoveType) override;
	virtual bool Serialize(UCharacterMovementComponent& Movement, FArchive& Ar, UPackageMap* Map, ENetworkMoveType MoveType) override;
};

class FAlsBlueprintMoveDataContainer final : public FCharacterNetworkMoveDataContainer
{
public:
	FAlsBlueprintMoveDataContainer();

	virtual bool Serialize(UCharacterMovementComponent& Movement, FArchive& Ar, UPackageMap* Map) override;

	// True only while UE's CallServerMovePacked supplies its FNetBitWriter.
	bool bWritingPackedRPC = false;

private:
	TStaticArray<FAlsBlueprintNetworkMoveData, 3> Slots;
};
