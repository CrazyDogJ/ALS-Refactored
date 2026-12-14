#include "AlsBlueprintMoveAbility.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

UWorld* UAlsBlueprintMoveAbility::GetWorld() const
{
	return !IsTemplate() && GetOuter() ? GetOuter()->GetWorld() : nullptr;
}

FInstancedStruct UAlsBlueprintMoveAbility::BuildPredictionData_Implementation(ACharacter* Character,
	const FInstancedStruct& InitialData) const
{
	return InitialData;
}

bool UAlsBlueprintMoveAbility::ValidatePrediction(ACharacter& Character, FInstancedStruct& Data,
	FAlsBlueprintMoveTarget& Presentation) const
{
	return AcceptsPredictionData(Data);
}

bool UAlsBlueprintMoveAbility::CanSimulateMove_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input) const
{
	return false;
}

bool UAlsBlueprintMoveAbility::ComputeMoveVelocity_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	const FVector& CurrentVelocity, float DeltaTime, FVector& OutVelocity) const
{
	OutVelocity = FVector::ZeroVector;
	return false;
}

bool UAlsBlueprintMoveAbility::ComputeMoveRotation_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	const FRotator& CurrentRotation, const FVector& MoveVelocity, float DeltaTime, FRotator& OutRotation) const
{
	OutRotation = CurrentRotation;
	return false;
}

bool UAlsBlueprintMoveAbility::GetMoveAnimationTarget_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	FVector& WorldTarget) const
{
	WorldTarget = FVector::ZeroVector;
	return false;
}

FAlsBlueprintMoveInput UAlsBlueprintMoveLibrary::MakeGrappleMoveInput(FGameplayTag AbilityTag, const FHitResult& HitResult,
	bool bHasHitResult)
{
	FAlsBlueprintMoveInput Input;
	auto* Component = HitResult.GetComponent();
	if (!bHasHitResult || !HitResult.IsValidBlockingHit() || HitResult.ImpactPoint.ContainsNaN())
	{
		return Input;
	}
	FVector Point = HitResult.ImpactPoint;
	auto& Target = Input.PredictionData.InitializeAs<FAlsBlueprintMoveTarget>();
	if (IsValid(Component) && Component->Mobility != EComponentMobility::Static)
	{
		const auto* Owner = Component->GetOwner();
		if (!Component->IsRegistered() || !IsValid(Owner) ||
		    (Owner->GetNetMode() != NM_Standalone && (!Component->IsSupportedForNetworking() ||
		     (!Owner->GetIsReplicated() && !Owner->IsNameStableForNetworking())))) return {};
		Target.bRelative = true;
		Target.Component = Component;
		Point = Component->GetComponentTransform().InverseTransformPosition(Point);
	}
	if (Point.ContainsNaN() || Point.GetAbsMax() > WORLD_MAX) return {};
	Target.Point = Point.GridSnap(Target.bRelative ? 0.1 : 1.0);
	Target.bValid = true;
	Input.AbilityTag = AbilityTag;
	return Input;
}

bool UAlsBlueprintMoveLibrary::ResolveGrappleTarget(const FInstancedStruct& PredictionData, FVector& WorldPoint)
{
	WorldPoint = FVector::ZeroVector;
	const auto* Target = PredictionData.GetPtr<FAlsBlueprintMoveTarget>();
	return Target && Target->Resolve(WorldPoint);
}

UAlsGrappleMoveAbility::UAlsGrappleMoveAbility()
{
	PredictionData.InitializeAs<FAlsBlueprintMoveTarget>();
	bReplicateVerifiedTarget = true;
	RotationInterpSpeed = 10.0f;
	bSlideAlongSurface = false;
	bStopOnRelease = true;
}

bool UAlsGrappleMoveAbility::ValidatePrediction(ACharacter& Character, FInstancedStruct& Data,
	FAlsBlueprintMoveTarget& Presentation) const
{
	if (!Super::ValidatePrediction(Character, Data, Presentation) || !Character.GetWorld()) return false;

	auto* Anchor = Data.GetMutablePtr<FAlsBlueprintMoveTarget>();
	FVector Point;
	if (!Anchor || !Anchor->Resolve(Point)) return false;
	const auto* Component = Anchor->Component.Get();
	if (Anchor->bRelative)
	{
		if (!bTrackMovingHits || !IsValid(Component) || !IsValid(Component->GetOwner()) ||
		    Component->GetWorld() != Character.GetWorld() || Component->GetOwner() == &Character ||
		    Component->Mobility == EComponentMobility::Static) return false;
	}
	const FVector Start = Character.GetActorLocation();
	const FVector Delta = Point - Start;
	const double Distance = Delta.Size();
	if (!FMath::IsFinite(Distance) || Distance < UE_KINDA_SMALL_NUMBER || Distance > MaxHitDistance) return false;

	FHitResult Hit;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(AlsBlueprintMoveVerification), false, &Character);
	if (!Character.GetWorld()->LineTraceSingleByChannel(Hit, Start, Point + Delta * (HitTolerance / Distance), VerificationChannel, Query) ||
	    !Hit.IsValidBlockingHit() || Hit.Distance > MaxHitDistance || !IsValid(Hit.GetComponent()) ||
	    (Anchor->bRelative ? Hit.GetComponent() != Component : Hit.GetComponent()->Mobility != EComponentMobility::Static) ||
	    FVector::DistSquared(Hit.ImpactPoint, Point) > FMath::Square(HitTolerance)) return false;

	// Change the simulation copy only. The request and saved moves retain their original point.
	Anchor->Point = Anchor->bRelative ? Component->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint) : FVector(Hit.ImpactPoint);
	Presentation = *Anchor;
	Presentation.Point = FVector(Presentation.Point).GridSnap(0.1);
	return true;
}

bool UAlsGrappleMoveAbility::CanSimulateMove_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input) const
{
	FVector Point;
	return IsValid(Character) && UAlsBlueprintMoveLibrary::ResolveGrappleTarget(Input.PredictionData, Point) &&
	       FVector::DistSquared(Character->GetActorLocation(), Point) > FMath::Square(StopDistance);
}

bool UAlsGrappleMoveAbility::ComputeMoveRotation_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	const FRotator& CurrentRotation, const FVector& MoveVelocity, float DeltaTime, FRotator& OutRotation) const
{
	OutRotation = CurrentRotation;
	FVector Point;
	if (!IsValid(Character) || !UAlsBlueprintMoveLibrary::ResolveGrappleTarget(Input.PredictionData, Point)) return false;
	const FVector ToAnchor = Point - Character->GetActorLocation();
	if (ToAnchor.SizeSquared2D() > UE_KINDA_SMALL_NUMBER)
	{
		OutRotation.Yaw = FMath::RadiansToDegrees(FMath::Atan2(ToAnchor.Y, ToAnchor.X));
	}
	return true;
}

bool UAlsGrappleMoveAbility::ComputeMoveVelocity_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	const FVector& CurrentVelocity, float DeltaTime, FVector& OutVelocity) const
{
	OutVelocity = FVector::ZeroVector;
	FVector Point;
	if (!IsValid(Character) || !UAlsBlueprintMoveLibrary::ResolveGrappleTarget(Input.PredictionData, Point)) return false;
	const FVector Delta = Point - Character->GetActorLocation();
	const double Travel = Delta.Size() - StopDistance;
	if (Travel <= UE_KINDA_SMALL_NUMBER || DeltaTime <= 0.0f) return false;
	OutVelocity = Delta.GetSafeNormal() * FMath::Min<double>(MaxMoveSpeed, Travel / DeltaTime);
	return true;
}
