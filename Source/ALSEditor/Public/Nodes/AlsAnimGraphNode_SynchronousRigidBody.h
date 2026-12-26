#pragma once

#include "AnimGraphNode_SkeletalControlBase.h"
#include "Nodes/AlsAnimNode_SynchronousRigidBody.h"
#include "AlsAnimGraphNode_SynchronousRigidBody.generated.h"

UCLASS(meta = (Keywords = "ALS RigidBody Synchronous Deferred Immediate Physics Complex Collision Triangle Mesh 同步 延迟 刚体 复杂碰撞"))
class ALSEDITOR_API UAlsAnimGraphNode_SynchronousRigidBody : public UAnimGraphNode_SkeletalControlBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = Settings)
	FAlsAnimNode_SynchronousRigidBody Node;

	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;
	virtual FString GetNodeCategory() const override;
	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;

protected:
	virtual FText GetControllerDescription() const override;
	virtual const FAnimNode_SkeletalControlBase* GetNode() const override { return &Node; }
};
