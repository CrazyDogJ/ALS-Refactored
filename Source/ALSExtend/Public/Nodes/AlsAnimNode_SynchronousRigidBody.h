#pragma once

#include "BoneControllers/AnimNode_RigidBody.h"
#include "AlsAnimNode_SynchronousRigidBody.generated.h"

struct FAlsRigidBodyWorld;

/** Per-instance Immediate Physics in world space. The world solver never owns the simulated bones. */
USTRUCT(BlueprintInternalUseOnly)
struct ALSEXTEND_API FAlsAnimNode_SynchronousRigidBody : public FAnimNode_RigidBody
{
	GENERATED_BODY()

	FAlsAnimNode_SynchronousRigidBody();
	~FAlsAnimNode_SynchronousRigidBody();

	/** Prefer cooked triangle collision, even on meshes with separate simple collision. Fall back to simple shapes. */
	UPROPERTY(EditAnywhere, Category = CollisionSettings, meta = (EditCondition = "bEnableWorldGeometry"))
	bool bPreferComplexCollision{true};

	/** Also sample movable components as one-way kinematic obstacles. Their motion follows the game-thread snapshot. */
	UPROPERTY(EditAnywhere, Category = CollisionSettings, meta = (EditCondition = "bEnableWorldGeometry"))
	bool bIncludeMovableWorldGeometry{false};

	/** Extra distance around the skeletal mesh bounds to search each update, in cm. */
	UPROPERTY(EditAnywhere, Category = CollisionSettings, meta = (ClampMin = "0", Units = "cm", EditCondition = "bEnableWorldGeometry"))
	float WorldCollisionPadding{30.0f};

	/** Maximum number of nearby world shapes in this node's private simulation. */
	UPROPERTY(EditAnywhere, Category = CollisionSettings, meta = (ClampMin = "1", EditCondition = "bEnableWorldGeometry"))
	int32 MaxWorldShapes{64};

	virtual void OnInitializeAnimInstance(const FAnimInstanceProxy* InProxy, const UAnimInstance* InAnimInstance) override;
	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void PreUpdate(const UAnimInstance* InAnimInstance) override;
	virtual void UpdateInternal(const FAnimationUpdateContext& Context) override;

private:
	void ConfigureSimulation();

	// Only the owning simulation may delete its actor handles. Never serialize or copy handles between instances.
	TUniquePtr<FAlsRigidBodyWorld> CollisionWorld;
};

template<>
struct TStructOpsTypeTraits<FAlsAnimNode_SynchronousRigidBody> : TStructOpsTypeTraitsBase2<FAlsAnimNode_SynchronousRigidBody>
{
	enum
	{
		WithCopy = false,
		WithPostSerialize = WITH_EDITORONLY_DATA
	};
};
