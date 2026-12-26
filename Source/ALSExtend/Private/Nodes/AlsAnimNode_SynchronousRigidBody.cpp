#include "Nodes/AlsAnimNode_SynchronousRigidBody.h"

#include "Animation/AnimInstance.h"
#include "Chaos/ImplicitObject.h"
#include "Chaos/ParticleHandle.h"
#include "Chaos/PhysicalMaterials.h"
#include "Chaos/ShapeInstance.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Physics/Experimental/ChaosScopedSceneLock.h"
#include "Physics/ImmediatePhysics/ImmediatePhysicsActorHandle.h"
#include "Physics/ImmediatePhysics/ImmediatePhysicsSimulation.h"
#include "Physics/PhysicsInterfaceCore.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"
#include "UObject/ObjectKey.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AlsAnimNode_SynchronousRigidBody)

// PreUpdate runs on the game thread before parallel animation work. UpdateInternal consumes the
// snapshot after the base node has synchronized its private solver. No world reads in evaluation.
struct FAlsRigidBodyWorld
{
	using FBodyKey = TTuple<FObjectKey, int32>;
	using FShapeKey = TTuple<FObjectKey, int32, int32>;

	struct FCollider
	{
		// Hold the source alive so rebuilding a physics state cannot recycle the address under us.
		Chaos::FImplicitObjectPtr Source;
		Chaos::FImplicitObjectPtr PendingGeometry;
		ImmediatePhysics::FActorHandle* Actor{nullptr};
		FTransform Target{FTransform::Identity};
		bool bTriangleMesh{false};
		bool bSeen{false};
	};

	TMap<FShapeKey, FCollider> Colliders;
	TArray<ImmediatePhysics::FActorHandle*> Retired;

	// Game-thread scratch storage. Reuse allocations across both queries and subsequent frames.
	TArray<FOverlapResult> Hits;
	TSet<FBodyKey> Visited;

	void Retire(FCollider& Collider)
	{
		if (Collider.Actor)
		{
			Retired.Add(Collider.Actor);
			Collider.Actor = nullptr;
		}
	}

	void GatherBody(FBodyInstance& Body, const FBodyKey& Key, bool bPreferComplex, int32& Remaining)
	{
		FPhysicsCommand::ExecuteRead(Body.GetPhysicsActor(), [&](const FPhysicsActorHandle& Actor)
		{
			const auto& Shapes = Actor->GetGameThreadAPI().ShapesArray();
			const auto IsTriangle = [](const auto& Shape)
			{
				const auto* Leaf = Shape->GetLeafGeometry();
				return Leaf && Chaos::GetInnerType(Leaf->GetType()) == Chaos::ImplicitObjectType::TriangleMesh;
			};

			// A mesh can carry both a simple hull and query-only triangles. Import only one representation.
			bool bUseTriangles = false;
			for (const auto& Shape : Shapes)
			{
				if ((Shape->GetSimEnabled() || (bPreferComplex && Shape->GetQueryEnabled())) && IsTriangle(Shape))
				{
					bUseTriangles = true;
					break;
				}
			}

			FTransform Target = Body.GetUnrealWorldTransform_AssumesLocked();
			// Cooked shape wrappers already contain the instance scale and local shape offset.
			Target.SetScale3D(FVector::OneVector);
			for (int32 Index = 0; Index < Shapes.Num() && Remaining > 0; ++Index)
			{
				const auto& Shape = Shapes[Index];
				if (IsTriangle(Shape) != bUseTriangles ||
				    !(Shape->GetSimEnabled() || (bUseTriangles && bPreferComplex && Shape->GetQueryEnabled())))
				{
					continue;
				}

				const auto* Leaf = Shape->GetLeafGeometry();
				if (!Leaf)
				{
					continue;
				}
				switch (Chaos::GetInnerType(Leaf->GetType()))
				{
					case Chaos::ImplicitObjectType::TriangleMesh:
					case Chaos::ImplicitObjectType::HeightField:
					case Chaos::ImplicitObjectType::Convex:
					case Chaos::ImplicitObjectType::Sphere:
					case Chaos::ImplicitObjectType::Capsule:
					case Chaos::ImplicitObjectType::Box:
						break;
					default:
						continue;
				}

				auto& Collider = Colliders.FindOrAdd(FShapeKey(Key.Get<0>(), Key.Get<1>(), Index));
				const auto Source = Shape->GetGeometry();
				if (Collider.Source.GetReference() != Source)
				{
					Retire(Collider);
					Collider.Source = Source;
					// Bare height fields have no CopyGeometry implementation. Keep their cooked data
					// by reference, just as transformed height fields do. Avoid deep-copying raw meshes.
					const bool bShareCookedData = Chaos::GetInnerType(Leaf->GetType()) == Chaos::ImplicitObjectType::HeightField ||
					                              Source->GetType() == Chaos::ImplicitObjectType::TriangleMesh;
					Collider.PendingGeometry = bShareCookedData ? Collider.Source : Source->CopyGeometry();
					Collider.bTriangleMesh = bUseTriangles;
				}
				if (Collider.Actor || Collider.PendingGeometry)
				{
					Collider.Target = Target;
					Collider.bSeen = true;
					--Remaining;
				}
			}
		});
	}

	void Gather(const USkeletalMeshComponent& Mesh, const FAlsAnimNode_SynchronousRigidBody& Node)
	{
		UWorld* World = Mesh.GetWorld();
		if (!World || !World->GetPhysicsScene())
		{
			return;
		}

		const auto Bounds = Mesh.CalcBounds(Mesh.GetComponentTransform());
		const auto Volume = FCollisionShape::MakeSphere(FMath::Max(1.0f, static_cast<float>(Bounds.SphereRadius) + Node.WorldCollisionPadding));
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AlsSynchronousRigidBody), Node.bPreferComplexCollision, Mesh.GetOwner());
		Params.AddIgnoredComponent(&Mesh);
		if (!Node.bIncludeMovableWorldGeometry)
		{
			Params.MobilityType = EQueryMobilityType::Static;
		}

		int32 Remaining = FMath::Max(1, Node.MaxWorldShapes);
		// Query complex geometry first. A second pass also finds simple-only volumes and primitives.
		for (int32 Pass = 0; Pass < (Node.bPreferComplexCollision ? 2 : 1) && Remaining > 0; ++Pass)
		{
			Params.bTraceComplex = Node.bPreferComplexCollision && Pass == 0;
			World->OverlapMultiByChannel(Hits, Bounds.Origin, FQuat::Identity, Node.OverlapChannel, Volume, Params);
			for (const FOverlapResult& Hit : Hits)
			{
				if (Remaining == 0)
				{
					break;
				}
				UPrimitiveComponent* Component = Hit.GetComponent();
				if (!Component || Component->IsA<USkeletalMeshComponent>() || !Component->IsPhysicsCollisionEnabled() ||
				    Component->GetCollisionResponseToChannel(Node.OverlapChannel) != ECR_Block ||
				    (!Node.bIncludeMovableWorldGeometry && Component->Mobility != EComponentMobility::Static))
				{
					continue;
				}

				const bool bInstanced = Component->IsA<UInstancedStaticMeshComponent>();
				const int32 Item = bInstanced ? Hit.GetItemIndex() : INDEX_NONE;
				if (bInstanced && Item == INDEX_NONE)
				{
					continue;
				}
				const FBodyKey Key(FObjectKey(Component), Item);
				bool bDuplicate;
				Visited.Add(Key, &bDuplicate);
				if (!bDuplicate)
				{
					FBodyInstance* Body = Component->GetBodyInstance(NAME_None, false, Item);
					if (Body && !Body->WeldParent && Body->IsValidBodyInstance())
					{
						GatherBody(*Body, Key, Node.bPreferComplexCollision, Remaining);
					}
				}
			}
			Hits.Reset();
		}
		Visited.Reset();
	}

	void EndGather()
	{
		for (auto It = Colliders.CreateIterator(); It; ++It)
		{
			if (!It.Value().bSeen)
			{
				Retire(It.Value());
				It.RemoveCurrent();
			}
			else
			{
				It.Value().bSeen = false;
			}
		}
	}

	void Apply(ImmediatePhysics::FSimulation& Simulation)
	{
		for (auto* Actor : Retired)
		{
			Simulation.DestroyActor(Actor);
		}
		Retired.Reset();

		for (auto& Pair : Colliders)
		{
			auto& Collider = Pair.Value;
			if (Collider.Actor)
			{
				Collider.Actor->SetKinematicTarget(Collider.Target);
				continue;
			}
			if (!Collider.PendingGeometry)
			{
				continue;
			}

			ImmediatePhysics::FActorSetup Setup;
			Setup.ActorType = ImmediatePhysics::EActorType::KinematicActor;
			Setup.bEnableGravity = false;
			Setup.Transform = Collider.Target;
			Setup.Geometry = MoveTemp(Collider.PendingGeometry);
			Setup.Material = MakeUnique<Chaos::FChaosPhysicsMaterial>();
			Collider.Actor = Simulation.CreateActor(MoveTemp(Setup));
			if (!Collider.Actor)
			{
				continue;
			}

			// UE 5.8 builds fresh particle shapes in CreateActor. Setting the flag on the source
			// or on FActorSetup alone leaves triangle contacts filtered out by Chaos.
			if (Collider.bTriangleMesh)
			{
				for (auto& Shape : Collider.Actor->GetParticle()->ShapesArray())
				{
					Shape->SetCollisionTraceType(Chaos::EChaosCollisionTraceFlag::Chaos_CTF_UseComplexAsSimple);
				}
			}
			Collider.Actor->InitWorldTransform(Collider.Target);
			Simulation.AddToCollidingPairs(Collider.Actor);
		}
	}
};

FAlsAnimNode_SynchronousRigidBody::FAlsAnimNode_SynchronousRigidBody()
{
	SimulationSpace = ESimulationSpace::WorldSpace;
	SimulationTiming = ESimulationTiming::Deferred;
	bEnableWorldGeometry = true;
	OverlapChannel = ECC_PhysicsBody;
}

FAlsAnimNode_SynchronousRigidBody::~FAlsAnimNode_SynchronousRigidBody() = default;

void FAlsAnimNode_SynchronousRigidBody::OnInitializeAnimInstance(const FAnimInstanceProxy* InProxy, const UAnimInstance* InAnimInstance)
{
	CollisionWorld.Reset();
	// The one-way colliders use world transforms. Leave the timing chosen on the graph node intact.
	SimulationSpace = ESimulationSpace::WorldSpace;
	Super::OnInitializeAnimInstance(InProxy, InAnimInstance);
}

void FAlsAnimNode_SynchronousRigidBody::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
#if WITH_EDITOR
	// The parent recreates its simulation during blueprint reinstancing.
	if (GIsReinstancing)
	{
		CollisionWorld.Reset();
	}
#endif
	Super::Initialize_AnyThread(Context);
}

void FAlsAnimNode_SynchronousRigidBody::PreUpdate(const UAnimInstance* InAnimInstance)
{
	const auto* PreviousAsset = GetPhysicsAsset();
	const auto* PreviousSimulation = GetSimulation();
	// Keep the stock gravity, fields, asset switching and pose updates, but replace its collider collection.
	const bool bCollect = bEnableWorldGeometry;
	bEnableWorldGeometry = false;
	Super::PreUpdate(InAnimInstance);
	bEnableWorldGeometry = bCollect;

	if (PreviousAsset != GetPhysicsAsset() || PreviousSimulation != GetSimulation() || !GetSimulation())
	{
		CollisionWorld.Reset();
	}
	const auto* Mesh = InAnimInstance->GetSkelMeshComponent();
	const int32 MaxLOD = GetLODThreshold();
	if (bCollect && GetSimulation() && Mesh && (MaxLOD == INDEX_NONE || Mesh->GetPredictedLODLevel() <= MaxLOD))
	{
		if (!CollisionWorld)
		{
			CollisionWorld = MakeUnique<FAlsRigidBodyWorld>();
		}
		CollisionWorld->Gather(*Mesh, *this);
	}
	if (CollisionWorld)
	{
		CollisionWorld->EndGather();
	}
}

void FAlsAnimNode_SynchronousRigidBody::UpdateInternal(const FAnimationUpdateContext& Context)
{
	// The base update joins the previous deferred step before we touch any solver handles.
	// PreUpdate only staged new geometry, transforms and removals, even for moving platforms.
	Super::UpdateInternal(Context);
	if (CollisionWorld && GetSimulation())
	{
		CollisionWorld->Apply(*GetSimulation());
	}
}
