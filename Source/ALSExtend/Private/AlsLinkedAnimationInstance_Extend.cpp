// Fill out your copyright notice in the Description page of Project Settings.


#include "AlsLinkedAnimationInstance_Extend.h"

#include "Utility/AlsMacros.h"

UAlsLinkedAnimationInstance_Extend::UAlsLinkedAnimationInstance_Extend()
{
	bUseMainInstanceMontageEvaluationData = true;
}

void UAlsLinkedAnimationInstance_Extend::NativeUninitializeAnimation()
{
	BlueprintMoveState = FAlsBlueprintMoveAnimationState();
	Super::NativeUninitializeAnimation();
}

void UAlsLinkedAnimationInstance_Extend::NativeInitializeAnimation()
{
	BlueprintMoveState = FAlsBlueprintMoveAnimationState();
	ParentExtend = Cast<UAlsAnimationInstance_Extend>(GetSkelMeshComponent()->GetAnimInstance());
	CharacterExtend = Cast<AAlsCharacter_Extend>(GetOwningActor());

#if WITH_EDITOR
	const auto* World{GetWorld()};

	if (IsValid(World) && !World->IsGameWorld())
	{
		// Use default objects for editor preview.

		if (!ParentExtend.IsValid())
		{
			ParentExtend = GetMutableDefault<UAlsAnimationInstance_Extend>();
		}

		if (!IsValid(CharacterExtend))
		{
			CharacterExtend = GetMutableDefault<AAlsCharacter_Extend>();
		}
	}
#endif

	Super::NativeInitializeAnimation();
}

void UAlsLinkedAnimationInstance_Extend::NativeUpdateAnimation(float DeltaTime)
{
	Super::NativeUpdateAnimation(DeltaTime);
	// Linked graphs may update before their parent. Capture independently while still on the game thread.
	BlueprintMoveState = FAlsBlueprintMoveAnimationState::Capture(GetOwningActor());
}

void UAlsLinkedAnimationInstance_Extend::NativeBeginPlay()
{
#if WITH_EDITOR
	ALS_ENSURE_MESSAGE(ParentExtend.IsValid(),
					   TEXT("%s (%s) should only be used as a linked animation instance within the %s animation blueprint!"),
					   ALS_GET_TYPE_STRING(UAlsLinkedAnimationInstance_Extend).GetData(), *GetClass()->GetAuthoredName(),
					   ALS_GET_TYPE_STRING(UAlsAnimationInstance_Extend).GetData());
#endif
	Super::NativeBeginPlay();
}

UAlsAnimationInstance_Extend* UAlsLinkedAnimationInstance_Extend::GetParentExtend() const
{
	return ParentExtend.Get();
}

void UAlsLinkedAnimationInstance_Extend::RefreshSwimmingVelocityBlend()
{
	// 修复：基础 ALS 动画实例有效时，扩展类型转换仍可能失败。
	if (auto* ExtendedInstance = ParentExtend.Get())
	{
		ExtendedInstance->RefreshSwimmingVelocityBlend();
	}
}
