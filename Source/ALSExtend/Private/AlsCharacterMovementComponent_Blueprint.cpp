#include "AlsCharacterMovementComponent_Extend.h"

#include "GameFramework/Character.h"
#include "Components/PrimitiveComponent.h"

bool FAlsBlueprintMoveTarget::Resolve(FVector& OutLocation) const
{
	if (!bValid) return false;
	const auto* Target = Component.Get();
	if (bRelative && (!Target || !Target->IsRegistered())) return false;
	const FVector WorldPoint = bRelative ? Target->GetComponentTransform().TransformPosition(Point) : FVector(Point);
	if (WorldPoint.ContainsNaN()) return false;
	OutLocation = WorldPoint;
	return true;
}

FAlsBlueprintMoveAnimationState FAlsBlueprintMoveAnimationState::Capture(const AActor* Owner)
{
	check(IsInGameThread());
	const auto* Character = Cast<ACharacter>(Owner);
	const auto* Movement = IsValid(Character) ? Cast<UAlsCharacterMovementComponent_Extend>(Character->GetCharacterMovement()) : nullptr;
	return IsValid(Movement) ? Movement->GetBlueprintMoveAnimationState() : FAlsBlueprintMoveAnimationState();
}

FAlsBlueprintMoveAnimationState UAlsCharacterMovementComponent_Extend::GetBlueprintMoveAnimationState() const
{
	check(IsInGameThread());
	FAlsBlueprintMoveAnimationState State;
	if (!HasValidData() || !IsBlueprintMoving() || !ActiveBlueprintMoveTag.IsValid()) return State;

	State.bActive = true;
	State.AbilityTag = ActiveBlueprintMoveTag;
	State.Velocity = Velocity;
	State.bOverridesRotation = bBlueprintMoveOverridesRotation;
	State.bHasSimulationInput = CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy &&
	                            SimulationInput.AbilityTag == ActiveBlueprintMoveTag;
	const auto& Target = State.bHasSimulationInput && LocalBlueprintTarget.bValid ? LocalBlueprintTarget : VerifiedBlueprintTarget;
	State.bHasTarget = Target.Resolve(State.TargetLocation);
	State.bRelativeTarget = State.bHasTarget && Target.bRelative;
	if (State.bHasTarget)
	{
		const FVector ToTarget = State.TargetLocation - CharacterOwner->GetActorLocation();
		State.TargetDirection = ToTarget.GetSafeNormal();
		State.TargetDistance = UE_REAL_TO_FLOAT(ToTarget.Size());
	}
	return State;
}

FInstancedStruct UAlsCharacterMovementComponent_Extend::GetActivePredictionData() const
{
	check(IsInGameThread());
	if (!HasValidData() || !IsBlueprintMoving() || CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy ||
	    !ActiveBlueprintMoveTag.IsValid() || SimulationInput.AbilityTag != ActiveBlueprintMoveTag) return {};
	return SimulationInput.PredictionData;
}

bool UAlsCharacterMovementComponent_Extend::RequestBlueprintMove(const FAlsBlueprintMoveInput& Input)
{
	if (!HasValidData() || !CharacterOwner->IsLocallyControlled() || IsReplayingBlueprintMove() ||
	    (CharacterOwner->GetLocalRole() == ROLE_AutonomousProxy && !ShouldUsePackedMovementRPCs()) ||
	    !BlueprintMoveAbilities.FindRef(Input.AbilityTag))
	{
		return false;
	}

	const auto* Ability = ResolveBlueprintMove(Input.AbilityTag);
	if (!IsValid(Ability)) return false;
	const auto& Initial = Input.PredictionData.IsValid() ? Input.PredictionData : Ability->PredictionData;
	if (!Ability->AcceptsPredictionData(Initial)) return false;
	auto Data = Ability->BuildPredictionData(CharacterOwner, Initial);
	if (!HasValidData() || !IsValid(Ability) || !Ability->AcceptsPredictionData(Data)) return false;
	RequestedBlueprintInput.AbilityTag = Input.AbilityTag;
	RequestedBlueprintInput.PredictionData = MoveTemp(Data);
	return true;
}

void UAlsCharacterMovementComponent_Extend::StopBlueprintMove()
{
	if (!IsReplayingBlueprintMove())
	{
		RequestedBlueprintInput = FAlsBlueprintMoveInput();
	}
}

UAlsBlueprintMoveAbility* UAlsCharacterMovementComponent_Extend::ResolveBlueprintMove(const FGameplayTag& Tag)
{
	const TSubclassOf<UAlsBlueprintMoveAbility> AbilityClass = BlueprintMoveAbilities.FindRef(Tag);
	if (!AbilityClass || AbilityClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated))
	{
		return nullptr;
	}

	auto& Instance = BlueprintMoveInstances.FindOrAdd(Tag);
	if (!IsValid(Instance) || Instance->GetClass() != AbilityClass.Get())
	{
		Instance = NewObject<UAlsBlueprintMoveAbility>(this, AbilityClass.Get());
	}
	return Instance.Get();
}

void UAlsCharacterMovementComponent_Extend::UpdateBlueprintMove()
{
	// SetMoveFor captured the initial autonomous input; PrepMoveFor restored it during replay.
	// A listen host, standalone player or locally controlled bot runs without a saved move.
	if (CharacterOwner->HasAuthority())
	{
		if (const auto* Data = static_cast<const FAlsBlueprintNetworkMoveData*>(GetCurrentNetworkMoveData()))
		{
			SimulationInput = Data->Input;
		}
		else if (CharacterOwner->IsLocallyControlled())
		{
			SimulationInput = RequestedBlueprintInput;
		}
		else
		{
			// A forced server tick without a client command is not permission to start a new ability.
			SimulationInput = FAlsBlueprintMoveInput();
		}
	}

	if (!SimulationInput.AbilityTag.IsValid() && !IsBlueprintMoving())
	{
		return;
	}

	// Built-in ALS modes, movement locks and root motion always take priority.
	if (bMovementModeLocked || (!IsBlueprintMoving() && MovementMode != MOVE_Falling &&
	    MovementMode != MOVE_Walking && MovementMode != MOVE_NavWalking))
	{
		return;
	}

	UAlsBlueprintMoveAbility* Ability = SimulationInput.AbilityTag.IsValid() ? ResolveBlueprintMove(SimulationInput.AbilityTag) : nullptr;
	FAlsBlueprintMoveTarget Presentation;
	if (!Ability || bInputBlocked || HasAnimRootMotion() || CurrentRootMotion.HasVelocity() ||
	    !Ability->ValidatePrediction(*CharacterOwner, SimulationInput.PredictionData, Presentation) ||
	    !Ability->CanSimulateMove(CharacterOwner, SimulationInput))
	{
		LeaveBlueprintMove();
		return;
	}
	if (!HasValidData()) return;
	if (!Presentation.bValid)
	{
		FVector WorldTarget = FVector::ZeroVector;
		if (Ability->GetMoveAnimationTarget(CharacterOwner, SimulationInput, WorldTarget) &&
		    !WorldTarget.ContainsNaN() && WorldTarget.GetAbsMax() <= WORLD_MAX)
		{
			Presentation.bValid = true;
			Presentation.Point = WorldTarget.GridSnap(0.1);
		}
		if (!HasValidData()) return;
	}
	if (ActiveBlueprintMoveTag != SimulationInput.AbilityTag)
	{
		bBlueprintMoveOverridesRotation = false;
	}
	ActiveBlueprintMoveTag = SimulationInput.AbilityTag;
	LocalBlueprintTarget = Presentation;
	VerifiedBlueprintTarget = Ability->bReplicateVerifiedTarget ? Presentation : FAlsBlueprintMoveTarget();
	if (!IsBlueprintMoving())
	{
		SetMovementMode(MOVE_Custom, CMOVE_Blueprint);
	}
}

void UAlsCharacterMovementComponent_Extend::LeaveBlueprintMove()
{
	if (!HasValidData() || !IsBlueprintMoving() || bMovementModeLocked)
	{
		return;
	}
	const auto* Ability = BlueprintMoveInstances.FindRef(ActiveBlueprintMoveTag).Get();
	if (Ability && Ability->bStopOnRelease)
	{
		Velocity = FVector::ZeroVector;
	}

	// Let falling detect landing and process any remaining time through CMC.
	SetMovementMode(MOVE_Falling);
}

bool UAlsCharacterMovementComponent_Extend::ShouldCorrectRotation() const
{
	// Restart relative/interpolated rotation from the server pose when CMC corrects a predicted move.
	return (IsBlueprintMoving() && bBlueprintMoveOverridesRotation) || Super::ShouldCorrectRotation();
}

void UAlsCharacterMovementComponent_Extend::PhysicsRotation(float DeltaTime)
{
	// CMC normally rotates again after StartNewPhysics. Never overwrite this step's ability result.
	if (!IsBlueprintMoving() || !bBlueprintMoveOverridesRotation)
	{
		Super::PhysicsRotation(DeltaTime);
	}
}

void UAlsCharacterMovementComponent_Extend::PhysBlueprintMove(float DeltaTime, int32 Iterations)
{
	if (!HasValidData() || DeltaTime < MIN_TICK_TIME || CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy ||
	    bMovementModeLocked)
	{
		return;
	}

	const auto* Ability = BlueprintMoveInstances.FindRef(ActiveBlueprintMoveTag).Get();
	if (!IsValid(Ability) || ActiveBlueprintMoveTag != SimulationInput.AbilityTag)
	{
		LeaveBlueprintMove();
		if (!IsBlueprintMoving())
		{
			StartNewPhysics(DeltaTime, Iterations);
		}
		return;
	}

	float Remaining = DeltaTime;
	while (Remaining >= MIN_TICK_TIME && Iterations < MaxSimulationIterations && HasValidData() && IsBlueprintMoving())
	{
		const float Step = GetSimulationTimeStep(Remaining, ++Iterations);
		FVector DesiredVelocity = FVector::ZeroVector;
		const bool bMove = !HasAnimRootMotion() && !CurrentRootMotion.HasVelocity() &&
		                   Ability->ComputeMoveVelocity(CharacterOwner, SimulationInput, Velocity, Step, DesiredVelocity);
		if (!HasValidData())
		{
			return;
		}
		if (!bMove || !IsBlueprintMoving() || DesiredVelocity.ContainsNaN() || !FMath::IsFinite(Ability->MaxMoveSpeed))
		{
			LeaveBlueprintMove();
			if (!IsBlueprintMoving())
			{
				StartNewPhysics(Remaining, Iterations);
			}
			return;
		}

		Remaining -= Step;
		bJustTeleported = false;
		Velocity = DesiredVelocity.GetClampedToMaxSize(FMath::Max(0.0f, Ability->MaxMoveSpeed));
		const FQuat CurrentQuat = UpdatedComponent->GetComponentQuat();
		const FRotator CurrentRotation = CurrentQuat.Rotator();
		FRotator DesiredRotation = CurrentRotation;
		const bool bOverride = Ability->ComputeMoveRotation(CharacterOwner, SimulationInput, CurrentRotation,
		                                                   Velocity, Step, DesiredRotation);
		if (!HasValidData() || !IsBlueprintMoving())
		{
			return;
		}

		bBlueprintMoveOverridesRotation = bOverride && !DesiredRotation.ContainsNaN();
		FQuat StepRotation = CurrentQuat;
		if (bBlueprintMoveOverridesRotation)
		{
			const float Speed = Ability->RotationInterpSpeed;
			const FRotator Target = DesiredRotation.GetNormalized();
			StepRotation = (Speed > 0.0f && FMath::IsFinite(Speed)
				? FMath::RInterpTo(CurrentRotation, Target, Step, Speed) : Target).Quaternion();
		}
		const FVector Delta = Velocity * Step;
		const FVector Start = UpdatedComponent->GetComponentLocation();
		FHitResult Hit;
		SafeMoveUpdatedComponent(Delta, StepRotation, true, Hit);
		if (Hit.IsValidBlockingHit() && HasValidData() && IsBlueprintMoving())
		{
			HandleImpact(Hit, Step, Delta);
			if (HasValidData() && IsBlueprintMoving() && Ability->bSlideAlongSurface)
			{
				SlideAlongSurface(Delta, 1.0f - Hit.Time, Hit.Normal, Hit, true);
			}
		}

		if (!HasValidData())
		{
			return;
		}
		if (!IsBlueprintMoving())
		{
			StartNewPhysics(Remaining, Iterations);
			return;
		}
		if (!bJustTeleported)
		{
			Velocity = (UpdatedComponent->GetComponentLocation() - Start) / Step;
		}
	}
}
