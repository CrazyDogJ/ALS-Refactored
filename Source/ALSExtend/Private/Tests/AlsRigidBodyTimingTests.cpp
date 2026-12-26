#include "Nodes/AlsAnimNode_SynchronousRigidBody.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Chaos/ParticleHandle.h"
#include "Chaos/ShapeInstance.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/MemStack.h"
#include "Misc/ScopeExit.h"
#include "Physics/ImmediatePhysics/ImmediatePhysicsActorHandle.h"
#include "Physics/ImmediatePhysics/ImmediatePhysicsSimulation.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAlsRigidBodyTimingTest, "ALSExtend.RigidBody.TimingAndWorldCollision",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAlsRigidBodyTimingTest::RunTest(const FString& Parameters)
{
	auto* MeshAsset = LoadObject<USkeletalMesh>(nullptr, TEXT("/ALS/ALS/Character/SKM_Als.SKM_Als"));
	if (!TestNotNull(TEXT("ALS skeleton fixture"), MeshAsset)) return false;

	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	auto* Owner = World->SpawnActor<AActor>();
	auto* Platform = World->SpawnActor<AActor>();
	auto* Floor = World->SpawnActor<AActor>();
	if (!Owner || !Platform || !Floor) return false;

	auto* Mesh = NewObject<USkeletalMeshComponent>(Owner);
	Owner->SetRootComponent(Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetSkeletalMeshAsset(MeshAsset);
	Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Mesh->RegisterComponent();
	auto* Instance = Mesh->GetAnimInstance();
	if (!TestNotNull(TEXT("Animation instance"), Instance)) return false;

	// Drop one unconstrained sphere onto a platform. Only the node's world snapshot can support it.
	auto* Asset = NewObject<UPhysicsAsset>();
	auto* Sphere = NewObject<USkeletalBodySetup>(Asset);
	Sphere->BoneName = MeshAsset->GetRefSkeleton().GetBoneName(0);
	Sphere->PhysicsType = PhysType_Simulated;
	Sphere->AggGeom.SphereElems.Emplace(5.0f);
	Asset->SkeletalBodySetups.Add(Sphere);
	Asset->UpdateBodySetupIndexMap();

	auto* Box = NewObject<UBoxComponent>(Platform);
	Platform->SetRootComponent(Box);
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetBoxExtent(FVector(100, 100, 5));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->RegisterComponent();

	// A static triangle mesh below the moving box must remain when movable collision is filtered out.
	auto* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (!TestNotNull(TEXT("Triangle mesh fixture"), Plane)) return false;
	auto* Ground = NewObject<UStaticMeshComponent>(Floor);
	Floor->SetRootComponent(Ground);
	Ground->SetMobility(EComponentMobility::Static);
	Ground->SetStaticMesh(Plane);
	Ground->SetWorldLocation(FVector(0, 0, -45));
	Ground->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Ground->SetCollisionResponseToAllChannels(ECR_Block);
	Ground->RegisterComponent();

	struct FTestProxy : FAnimInstanceProxy
	{
		explicit FTestProxy(UAnimInstance* Anim) : FAnimInstanceProxy(Anim)
		{
			InitializeObjects(Anim);
			RecalcRequiredBones(Anim->GetSkelMeshComponent(), Anim->GetSkelMeshComponent()->GetSkeletalMeshAsset());
			PreUpdate(Anim, 1.0f / 60.0f);
		}

		void Advance() { EvaluationCounter.Increment(); }
	};

	FMemMark Mark(FMemStack::Get());
	TArray<double> Synchronous;
	for (const auto Timing : {ESimulationTiming::Synchronous, ESimulationTiming::Deferred})
	{
		FTestProxy Proxy(Instance);
		FAlsAnimNode_SynchronousRigidBody Node;
		TestTrue(TEXT("New nodes default to deferred world simulation"),
			Node.SimulationTiming == ESimulationTiming::Deferred && Node.SimulationSpace == ESimulationSpace::WorldSpace);
		Node.OverridePhysicsAsset = Asset;
		Node.SimulationTiming = Timing;
		Node.OnInitializeAnimInstance(&Proxy, Instance);
		Node.Initialize_AnyThread(FAnimationInitializeContext(&Proxy));
		Node.CacheBones_AnyThread(FAnimationCacheBonesContext(&Proxy));
		if (!TestNotNull(TEXT("Private physics simulation"), Node.GetSimulation())) return false;

		TArray<double> Heights;
		for (int32 Frame = 0; Frame < 160; ++Frame)
		{
			FMemMark FrameMark(FMemStack::Get());
			// Move the collider while a deferred step may still own the previous solver state.
			const double Lift = FMath::Clamp(Frame - 45, 0, 20) * 0.5;
			Box->SetWorldLocation(FVector(0, 0, -30 + Lift));
			Node.bIncludeMovableWorldGeometry = Frame < 85;
			Node.bEnableWorldGeometry = Frame < 135;
			Node.PreUpdate(Instance);
			Node.UpdateInternal(FAnimationUpdateContext(&Proxy, 1.0f / 60.0f));

			// UpdateInternal has joined the old task. Inspect the snapshot before starting another one.
			if (Frame == 120)
			{
				auto* Simulation = Node.GetSimulation();
				if (!TestEqual(TEXT("Only the root and ground remain"), Simulation->NumActors(), 2)) return false;
				const auto& Shapes = Simulation->GetActorHandle(1)->GetParticle()->ShapesArray();
				TestTrue(TEXT("Ground uses cooked triangle contacts"), !Shapes.IsEmpty() &&
					Shapes[0]->GetCollisionTraceType() == Chaos::EChaosCollisionTraceFlag::Chaos_CTF_UseComplexAsSimple);
			}

			FComponentSpacePoseContext Pose(&Proxy);
			Pose.ResetToRefPose();
			TArray<FBoneTransform> Transforms;
			Node.EvaluateSkeletalControl_AnyThread(Pose, Transforms);
			Proxy.Advance();
			if (!TestEqual(TEXT("Simulated root bone"), Transforms.Num(), 1)) return false;
			Heights.Add(Transforms[0].Transform.GetTranslation().Z);
		}
		TestTrue(TEXT("Graph timing survives initialization and updates"), Node.SimulationTiming == Timing);
		TestTrue(TEXT("Rests on the platform"), FMath::IsNearlyEqual(Heights[44], -20.0, 2.0));
		TestTrue(TEXT("Follows the moving platform"), FMath::IsNearlyEqual(Heights[84], -10.0, 2.0));
		TestTrue(TEXT("Lands on the static triangle mesh"), FMath::IsNearlyEqual(Heights[134], -40.0, 2.0));
		TestTrue(TEXT("Falls after world collision is disabled"), Heights.Last() < -70.0);
		if (Timing == ESimulationTiming::Synchronous)
		{
			Synchronous = MoveTemp(Heights);
		}
		else
		{
			TestTrue(TEXT("Deferred simulation returns the previous result during free fall"),
				FMath::IsNearlyEqual(Heights[8], Synchronous[7], 0.05) && Heights[8] > Synchronous[8]);
		}
	}
	return true;
}

#endif
