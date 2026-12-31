#pragma once

#include "Nodes/AlsRigUnit_ApplyFootOffsetLocation.h"
#include "Nodes/AlsRigUnit_ApplyFootOffsetRotation.h"
#include "AlsRigUnit_ApplyLegIk.generated.h"

/// Place one leg using the animated lengths and twist, with limited extra reach for a planted foot.
/// Use a separate node for each leg so their springs and pole histories stay independent.
USTRUCT(DisplayName = "Apply Leg IK", Meta = (Category = "ALS", NodeColor = "0.0 0.36 1.0"))
struct ALS_API FAlsRigUnit_ApplyLegIk : public FRigUnitMutable
{
	GENERATED_BODY()

	UPROPERTY(Meta = (Input))
	FRigElementKey PelvisItem;

	UPROPERTY(Meta = (Input))
	FRigElementKey ThighItem;

	UPROPERTY(Meta = (Input))
	FRigElementKey CalfItem;

	UPROPERTY(Meta = (Input))
	FRigElementKey FootItem;

	UPROPERTY(Meta = (Input))
	FRigElementKey FootIkItem;

	UPROPERTY(Meta = (Input))
	bool bUseFootIkBones{false};

	UPROPERTY(Meta = (Input))
	FVector TargetLocation{ForceInit};

	UPROPERTY(Meta = (Input))
	FQuat TargetRotation{FQuat::Identity};

	UPROPERTY(Meta = (Input))
	float OffsetLocationZ{0.0f};

	UPROPERTY(Meta = (Input))
	FVector OffsetNormal{FVector::UpVector};

	UPROPERTY(Meta = (Input))
	float PelvisOffset{0.0f};

	UPROPERTY(Meta = (Input))
	float MovingAmount{0.0f};

	UPROPERTY(Meta = (Input))
	float StandingAmount{0.0f};

	UPROPERTY(Meta = (Input))
	float Weight{1.0f};

	UPROPERTY(Meta = (Input, ClampMin = 0, ClampMax = 1))
	float LockAmount{0.0f};

	UPROPERTY(Meta = (Input))
	bool bFootTransformsValid{true};

	/// Local knee direction used if the very first pose has a straight leg.
	UPROPERTY(Meta = (Input))
	FVector SecondaryAxis{FVector::YAxisVector};

	UPROPERTY(Transient)
	FAlsRigUnit_ApplyFootOffsetLocation Location;

	UPROPERTY(Transient)
	FAlsRigUnit_ApplyFootOffsetRotation Rotation;

	UPROPERTY(Transient)
	FVector PoleDirection{ForceInit};

	UPROPERTY(Transient)
	FCachedRigElement CachedFootIkItem;

	/// Retargeting correction expressed in the locked IK foot's local frame.
	UPROPERTY(Transient)
	FVector LockedOffset{ForceInit};

	UPROPERTY(Transient)
	FQuat LockedRotation{FQuat::Identity};

	UPROPERTY(Transient)
	bool bHasLockedOffset{false};

	virtual void Initialize() override;

	RIGVM_METHOD()
	virtual void Execute() override;
};
