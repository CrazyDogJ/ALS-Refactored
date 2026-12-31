#include "Nodes/AlsRigUnit_ApplyLegIk.h"

#include "TwoBoneIK.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AlsRigUnit_ApplyLegIk)

void FAlsRigUnit_ApplyLegIk::Initialize()
{
	Location.Initialize();
	Rotation.Initialize();
	PoleDirection = FVector::ZeroVector;
	bHasLockedOffset = false;
}

FAlsRigUnit_ApplyLegIk_Execute()
{
	DECLARE_SCOPE_HIERARCHICAL_COUNTER_RIGUNIT()

	const auto ResetState = [&]()
	{
		Location.Initialize();
		Rotation.Initialize();
		PoleDirection = FVector::ZeroVector;
		bHasLockedOffset = false;
	};

	auto* Hierarchy{ExecuteContext.Hierarchy};
	if (!bFootTransformsValid || !IsValid(Hierarchy) || !FAnimWeight::IsRelevant(Weight) ||
	    !Location.CachedPelvisItem.UpdateCache(PelvisItem, Hierarchy) ||
	    !Location.CachedThighItem.UpdateCache(ThighItem, Hierarchy) ||
	    !Rotation.CachedCalfItem.UpdateCache(CalfItem, Hierarchy) ||
	    !Rotation.CachedFootItem.UpdateCache(FootItem, Hierarchy))
	{
		ResetState();
		return;
	}

	auto Thigh{Hierarchy->GetGlobalTransform(Location.CachedThighItem)};
	auto Calf{Hierarchy->GetGlobalTransform(Rotation.CachedCalfItem)};
	auto Foot{Hierarchy->GetGlobalTransform(Rotation.CachedFootItem)};

	const auto Hip{Thigh.GetLocation()};
	const auto Knee{Calf.GetLocation()};
	const auto Ankle{Foot.GetLocation()};
	const auto UpperLength{FVector::Distance(Hip, Knee)};
	const auto LowerLength{FVector::Distance(Knee, Ankle)};
	const auto Length{UpperLength + LowerLength};
	if (FMath::Min(UpperLength, LowerLength) <= UE_KINDA_SMALL_NUMBER)
	{
		ResetState();
		return;
	}

	Location.PelvisItem = PelvisItem;
	Location.ThighItem = ThighItem;
	Location.FootTargetLocation = TargetLocation;
	Rotation.FootTargetRotation = TargetRotation;

	// Idle IK tracks can still be in the source skeleton's proportions. Transfer
	// the lock delta from that track to the animated foot before terrain offsets.
	const auto StationaryAmount{1.0f - UAlsMath::Clamp01(MovingAmount)};
	const auto IdleAmount{StationaryAmount * UAlsMath::Clamp01(StandingAmount)};
	const auto LockAlpha{UAlsMath::Clamp01(LockAmount)};
	if (bUseFootIkBones && FAnimWeight::IsRelevant(IdleAmount) && CachedFootIkItem.UpdateCache(FootIkItem, Hierarchy))
	{
		const auto IkFoot{Hierarchy->GetGlobalTransform(CachedFootIkItem)};
		const auto AnimatedAnkle{Ankle - FVector::UpVector * PelvisOffset};
		auto Offset{IkFoot.GetRotation().UnrotateVector(AnimatedAnkle - IkFoot.GetLocation())};
		auto RelativeRotation{IkFoot.GetRotation().Inverse() * Foot.GetRotation()};

		// Freeze the last displayed pose's correction in the target frame.
		// This also works when the component turns or the base moves.
		if (!bHasLockedOffset || !FAnimWeight::IsRelevant(LockAlpha) || !FAnimWeight::IsFullWeight(IdleAmount))
		{
			LockedOffset = Offset;
			LockedRotation = RelativeRotation;
			bHasLockedOffset = true;
		}
		if (FAnimWeight::IsRelevant(LockAlpha))
		{
			Offset = FMath::Lerp(Offset, LockedOffset, LockAlpha);
			RelativeRotation = FQuat::Slerp(RelativeRotation, LockedRotation, LockAlpha);
		}

		Location.FootTargetLocation += TargetRotation.RotateVector(Offset) * IdleAmount;
		Rotation.FootTargetRotation = FQuat::Slerp(TargetRotation, TargetRotation * RelativeRotation, IdleAmount).GetNormalized();
	}
	else
	{
		bHasLockedOffset = false;
	}

	// Interpolate changes in ground height, not the travel of the ankle
	// across a stationary slope. Project the retargeted ankle onto the same
	// plane as the trace so the spring does not lag behind on touchdown.
	const auto SlopeHeight = [&OffsetNormal](const FVector& Point)
	{
		return OffsetNormal.Z > UE_KINDA_SMALL_NUMBER
			       ? UE_REAL_TO_FLOAT((Point.Z - FVector::DotProduct(Point, OffsetNormal)) / OffsetNormal.Z)
			       : 0.0f;
	};
	const auto AnkleSlopeHeight{SlopeHeight(Location.FootTargetLocation)};
	Location.FootTargetLocation.Z += AnkleSlopeHeight;
	Location.FootOffsetLocationZ = OffsetLocationZ - SlopeHeight(TargetLocation);
	// The default 50 cm clearance assumes a standing pelvis. In a crouch it
	// can push even the uphill foot down to the level of the downhill foot.
	Location.MinPelvisToFootDistanceZ = 50.0f * UAlsMath::Clamp01(StandingAmount);
	// On a slope, the downhill foot can already reach the plane while the
	// pelvis is still settling. Keep the actual limb reach as the lower limit.
	Location.PelvisOffset = OffsetNormal.Z < 1.0 - UE_KINDA_SMALL_NUMBER
		                        ? FMath::Min(PelvisOffset - AnkleSlopeHeight, Location.FootOffsetLocationZ)
		                        : PelvisOffset;
	Location.LegLength = UE_REAL_TO_FLOAT(Length);
	// Keep the stretch guard, but never shorten an already valid animated stance.
	const auto ReachRatio{FMath::Max(0.99f, UE_REAL_TO_FLOAT(FVector::Distance(Hip, Ankle) / Length))};
	// A rotating hip can move a planted ankle a few millimetres beyond full
	// extension. Only allow extra reach past straight, and fade it with the lock.
	constexpr float MaxReach{1.025f};
	Location.MaxLegStretchRatio = FMath::Lerp(ReachRatio, MaxReach, LockAlpha);
	Location.Execute(ExecuteContext);

	// A planted shoe follows the support surface directly. The pelvis and
	// the free foot can still interpolate independently across a step.
	if (FAnimWeight::IsRelevant(LockAlpha))
	{
		const auto GroundTarget{Location.FootTargetLocation + FVector::UpVector * Location.FootOffsetLocationZ};
		Location.FootLocation = FMath::Lerp(Location.FootLocation, GroundTarget, LockAlpha);
	}

	const auto Alpha{UAlsMath::Clamp01(Weight)};
	const auto Axis{(Ankle - Hip).GetSafeNormal()};
	auto Effector{FMath::Lerp(Ankle, Location.FootLocation, Alpha)};
	// A target inside the folded limb's minimum reach would shorten the calf.
	const auto MinReach{FMath::Abs(UpperLength - LowerLength) + UE_KINDA_SMALL_NUMBER};
	if (FVector::DistSquared(Effector, Hip) < FMath::Square(MinReach))
	{
		Effector = Hip + (Effector - Hip).GetSafeNormal(UE_SMALL_NUMBER, Axis) * MinReach;
	}

	const auto Bend{FVector::VectorPlaneProject(Knee - Hip, Axis)};

	// A tiny bend can change sign from frame to frame. Reproject this leg's previous
	// direction onto the current plane until the pose defines a reliable knee again.
	auto Previous{FVector::VectorPlaneProject(PoleDirection, Axis).GetSafeNormal()};
	if (Previous.IsNearlyZero())
	{
		Previous = FVector::VectorPlaneProject(Thigh.TransformVectorNoScale(SecondaryAxis), Axis).GetSafeNormal();
	}

	constexpr double MinBendRatio{0.005};
	if (Bend.SizeSquared() > FMath::Square(Length * MinBendRatio))
	{
		const auto Direction{Bend.GetSafeNormal()};
		if (PoleDirection.IsNearlyZero() || Previous.IsNearlyZero())
		{
			PoleDirection = Direction;
		}
		else if (FVector::DotProduct(Direction, Previous) < 0.0)
		{
			// Ignore a small hyperextension instead of flipping the knee.
			PoleDirection = Bend.SizeSquared() < FMath::Square(Length * 0.02) ? Previous : Direction;
		}
		else
		{
			PoleDirection = UAlsMath::DamperExact(Previous, Direction, UE_REAL_TO_FLOAT(ExecuteContext.GetDeltaTime()), 0.05f).GetSafeNormal();
		}
	}
	else
	{
		PoleDirection = Previous;
	}

	// Solve relative to the input rotations, including twist. A matching target
	// should leave the animated knee and ankle untouched, even during a transition.
	const auto Delta{FVector::Distance(Ankle, Effector)};
	if (Delta > UE_KINDA_SMALL_NUMBER)
	{
		// Ignore sub-millimeter IK track noise when blending the animated and
		// filtered knee planes. A straight leg always needs the explicit pole.
		const auto PoleWeight{Bend.SizeSquared() <= FMath::Square(Length * MinBendRatio)
			                      ? 1.0
			                      : FMath::SmoothStep(0.0, 0.02 * Length, Delta)};
		const auto Pole{Knee + PoleDirection * (0.5 * Length * PoleWeight)};
		AnimationCore::SolveTwoBoneIK(Thigh, Calf, Foot, Pole, Effector, UpperLength, LowerLength,
		                              Location.MaxLegStretchRatio > 1.0f, 1.0, MaxReach);
		Hierarchy->SetGlobalTransform(Location.CachedThighItem, Thigh, true);
		Hierarchy->SetGlobalTransform(Rotation.CachedCalfItem, Calf, true);
	}

	Rotation.CalfItem = CalfItem;
	Rotation.FootItem = FootItem;
	Rotation.FootOffsetNormal = OffsetNormal;
	Rotation.Swing2LimitAngle = FFloatInterval{-15.0f * StationaryAmount, 5.0f * StationaryAmount};
	Rotation.Execute(ExecuteContext);

	// The animation instance already constrains the locked yaw. Calf-space
	// limits would turn a planted shoe as the knee moves. Use the current
	// ground normal here, since the mesh rotates under a stationary slope.
	if (FAnimWeight::IsRelevant(LockAlpha))
	{
		const auto GroundRotation{FQuat::FindBetweenVectors(FVector::UpVector, OffsetNormal)};
		Rotation.FootRotation = FQuat::Slerp(Rotation.FootRotation, GroundRotation * Rotation.FootTargetRotation, LockAlpha);
	}

	Foot.SetRotation(FQuat::Slerp(Foot.GetRotation(), Rotation.FootRotation, Alpha).GetNormalized());
	Hierarchy->SetGlobalTransform(Rotation.CachedFootItem, Foot, true);
}
