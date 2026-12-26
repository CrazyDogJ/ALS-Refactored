#include "Nodes/AlsAnimGraphNode_SynchronousRigidBody.h"

#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "PropertyHandle.h"
#include "PropertyRestriction.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AlsAnimGraphNode_SynchronousRigidBody)

#define LOCTEXT_NAMESPACE "AlsAnimGraphNode_SynchronousRigidBody"

FText UAlsAnimGraphNode_SynchronousRigidBody::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	if (TitleType == ENodeTitleType::MenuTitle)
	{
		return GetControllerDescription();
	}

	return Node.SimulationTiming == ESimulationTiming::Deferred
		? LOCTEXT("DeferredTitle", "ALS Rigid Body (Deferred)")
		: LOCTEXT("SynchronousTitle", "ALS Rigid Body (Synchronous)");
}

FText UAlsAnimGraphNode_SynchronousRigidBody::GetControllerDescription() const
{
	return LOCTEXT("Title", "ALS Synchronous Rigid Body");
}

FText UAlsAnimGraphNode_SynchronousRigidBody::GetTooltipText() const
{
	return LOCTEXT("Tooltip", "Simulates Physics Asset bodies in world space, synchronously or one frame deferred. "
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
	if (const auto Timing = NodeHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FAnimNode_RigidBody, SimulationTiming)))
	{
		// Keep the native property and restrict this node to explicit, per-instance timing.
		const auto Restriction = MakeShared<FPropertyRestriction>(LOCTEXT("ExplicitTiming", "Choose an explicit simulation timing."));
		Restriction->AddHiddenValue(TEXT("Default"));
		Timing->AddRestriction(Restriction);
		Timing->SetToolTipText(LOCTEXT("Timing", "Deferred runs physics in the background and uses the result on the next animation evaluation. "
			"Synchronous waits for the current result."));
		DetailBuilder.EditCategory(TEXT("Settings")).AddProperty(Timing, EPropertyLocation::Common);
	}

	for (const FName Property : {GET_MEMBER_NAME_CHECKED(FAnimNode_RigidBody, SimulationSpace),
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
