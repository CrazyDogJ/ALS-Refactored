#include "Nodes/AlsAnimGraphNode_SynchronousRigidBody.h"

#include "DetailLayoutBuilder.h"
#include "PropertyHandle.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AlsAnimGraphNode_SynchronousRigidBody)

#define LOCTEXT_NAMESPACE "AlsAnimGraphNode_SynchronousRigidBody"

FText UAlsAnimGraphNode_SynchronousRigidBody::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return GetControllerDescription();
}

FText UAlsAnimGraphNode_SynchronousRigidBody::GetControllerDescription() const
{
	return LOCTEXT("Title", "ALS Synchronous Rigid Body");
}

FText UAlsAnimGraphNode_SynchronousRigidBody::GetTooltipText() const
{
	return LOCTEXT("Tooltip", "Simulates Physics Asset bodies synchronously in world space. "
		"Nearby blocking geometry, including cooked triangle meshes, affects the bones without pushing the world.");
}

FString UAlsAnimGraphNode_SynchronousRigidBody::GetNodeCategory() const
{
	return TEXT("ALS|Dynamics");
}

void UAlsAnimGraphNode_SynchronousRigidBody::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	Super::CustomizeDetails(DetailBuilder);

	const auto NodeHandle = DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UAlsAnimGraphNode_SynchronousRigidBody, Node));
	for (const FName Property : {GET_MEMBER_NAME_CHECKED(FAnimNode_RigidBody, SimulationTiming),
	                             GET_MEMBER_NAME_CHECKED(FAnimNode_RigidBody, SimulationSpace),
	                             GET_MEMBER_NAME_CHECKED(FAnimNode_RigidBody, BaseBoneRef),
	                             GET_MEMBER_NAME_CHECKED(FAnimNode_RigidBody, CachedBoundsScale)})
	{
		if (const auto Handle = NodeHandle->GetChildHandle(Property))
		{
			DetailBuilder.HideProperty(Handle);
		}
	}
}

#undef LOCTEXT_NAMESPACE
