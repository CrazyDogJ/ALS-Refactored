#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "AlsBlueprintMoveAnimationState.generated.h"

/** Value snapshot built on the game thread. Contains no actors, component references or hit results. */
USTRUCT(BlueprintType)
struct ALSEXTEND_API FAlsBlueprintMoveAnimationState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	bool bActive = false;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	FGameplayTag AbilityTag;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	bool bOverridesRotation = false;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	FVector Velocity = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	bool bHasTarget = false;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	bool bRelativeTarget = false;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	FVector TargetLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	FVector TargetDirection = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	float TargetDistance = 0.0f;

	/** Only the predicting owner and server have simulation inputs. */
	UPROPERTY(BlueprintReadOnly, Category = "Blueprint Move")
	bool bHasSimulationInput = false;

	static FAlsBlueprintMoveAnimationState Capture(const AActor* Owner);
};
