#include "AlsCameraComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AlsCameraSettings.h"
#include "Animation/AnimInstance.h"
#include "Components/BoxComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Utility/AlsCameraConstants.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAlsCameraMovementBaseTest, "ALSCamera.MovementBase.PivotLag",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAlsCameraMovementBaseTest::RunTest(const FString& Parameters)
{
	auto* CameraMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/ALS/ALSCamera/SKM_Als_Camera.SKM_Als_Camera"));
	if (!TestNotNull(TEXT("Camera mesh"), CameraMesh)) return false;

	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	auto* Character = World->SpawnActor<ACharacter>();
	auto* Platform = World->SpawnActor<AActor>();
	if (!Character || !Platform) return false;

	auto* Base = NewObject<UBoxComponent>(Platform);
	Platform->SetRootComponent(Base);
	Base->SetMobility(EComponentMobility::Movable);
	Base->SetWorldLocation(FVector(0.0, 80.0, 0.0));
	Base->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Base->RegisterComponent();
	FMovementBaseInterfaceData BaseData(Base);
	FMovementBaseInterfaceData NoBase;

	auto* Camera = NewObject<UAlsCameraComponent>(Character);
	Camera->Settings = NewObject<UAlsCameraSettings>(Camera);
	Camera->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Camera->SetSkeletalMeshAsset(CameraMesh);
	Camera->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Camera->RegisterComponent();
	auto* Anim = Camera->GetAnimInstance();
	if (!TestNotNull(TEXT("Camera animation instance"), Anim)) return false;

	constexpr float DeltaTime = 1.0f / 60.0f;
	constexpr float HalfLife = 0.1f;
	Anim->OverrideCurveValue(UAlsCameraConstants::CameraOffsetXCurveName(), -300.0f);
	Anim->OverrideCurveValue(UAlsCameraConstants::LocationLagXCurveName(), HalfLife);
	Anim->OverrideCurveValue(UAlsCameraConstants::LocationLagYCurveName(), HalfLife);
	Anim->OverrideCurveValue(UAlsCameraConstants::LocationLagZCurveName(), HalfLife);

	auto* Movement = Character->GetCharacterMovement();
	const auto MoveBase = [&](const FVector& Delta, const double Yaw = 0.0)
	{
		Base->AddWorldOffset(Delta);
		Base->AddWorldRotation(FRotator(0.0, Yaw, 0.0));
		Movement->UpdateBasedMovement(DeltaTime);
		Movement->SaveBaseLocation();
	};

	for (const bool bIgnoreRotation : {false, true})
	{
		Movement->bIgnoreBaseRotation = bIgnoreRotation;
		Character->SetBase(&BaseData);
		Camera->TickCamera(DeltaTime, false);
		const auto Start = Camera->PivotTargetLocation;
		const auto StartCamera = Camera->CameraLocation;
		const FVector Displacement(30.0, -20.0, 10.0);
		MoveBase(Displacement);
		Camera->TickCamera(DeltaTime);
		TestEqual(TEXT("Character rides the platform"), Camera->PivotTargetLocation, Start + Displacement);
		TestEqual(TEXT("Platform motion has no lag"), Camera->PivotLagLocation, Camera->PivotTargetLocation);
		TestEqual(TEXT("Camera follows the platform in the same frame"), Camera->CameraLocation, StartCamera + Displacement);

		const auto RelativeStart = Camera->PivotTargetLocation - Base->GetComponentLocation();
		MoveBase(Displacement, 45.0);
		Camera->TickCamera(DeltaTime);
		TestEqual(TEXT("Character follows the turn"), Camera->PivotTargetLocation,
		          Base->GetComponentLocation() + FRotator(0.0, 45.0, 0.0).RotateVector(RelativeStart));
		TestEqual(TEXT("Turning platform has no pivot lag"), Camera->PivotLagLocation, Camera->PivotTargetLocation);

		// A fast base must not trigger the character teleport threshold.
		MoveBase(FVector(500.0, 0.0, 0.0));
		const FVector Step(0.0, 8.0, 0.0);
		Character->AddActorWorldOffset(Step);
		Camera->TickCamera(DeltaTime);
		const auto ExpectedLag = Step * (1.0f - UAlsMath::DamperExactAlpha(DeltaTime, HalfLife));
		TestEqual(TEXT("Only walking on the platform lags"), Camera->PivotLagLocation, Camera->PivotTargetLocation - ExpectedLag);

		Anim->OverrideCurveValue(UAlsCameraConstants::FirstPersonOverrideCurveName(), 1.0f);
		Character->AddActorWorldOffset(Step);
		Camera->TickCamera(DeltaTime);
		Anim->OverrideCurveValue(UAlsCameraConstants::FirstPersonOverrideCurveName(), 0.0f);
		MoveBase(Displacement);
		Camera->TickCamera(DeltaTime);
		TestEqual(TEXT("Leaving first person uses the latest pivot"), Camera->PivotLagLocation, Camera->PivotTargetLocation);

		Character->AddActorWorldOffset(FVector(300.0, 0.0, 0.0));
		Camera->TickCamera(DeltaTime);
		TestEqual(TEXT("Relative teleport still snaps"), Camera->PivotLagLocation, Camera->PivotTargetLocation);

		Character->SetBase(&NoBase);
		Base->AddWorldOffset(Displacement);
		Character->AddActorWorldOffset(Step);
		Camera->TickCamera(DeltaTime);
		TestEqual(TEXT("Detached motion uses world space"), Camera->PivotLagLocation, Camera->PivotTargetLocation - ExpectedLag);
	}
	return true;
}

#endif
