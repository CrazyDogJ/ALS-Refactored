#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "Engine/NetSerialization.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "StructUtils/InstancedStruct.h"
#include "AlsBlueprintMoveAbility.generated.h"

class ACharacter;
class UPrimitiveComponent;
struct FAlsPredictionLayout;

/** The tag routes the command. All ability-specific input is owned by the instanced struct. */
USTRUCT(BlueprintType)
struct ALSEXTEND_API FAlsBlueprintMoveInput
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	FGameplayTag AbilityTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	FInstancedStruct PredictionData;
};

/** Built-in grapple schema. Make Grapple Move Input captures a hit once, in the appropriate space. */
USTRUCT(BlueprintType, meta = (DisplayName = "ALS Grapple Target"))
struct ALSEXTEND_API FAlsBlueprintMoveTarget
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Target")
	bool bValid = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Target")
	bool bRelative = false;

	UPROPERTY()
	TWeakObjectPtr<UPrimitiveComponent> Component;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Target")
	FVector_NetQuantize10 Point = FVector::ZeroVector;

	bool Resolve(FVector& OutLocation) const;
};

struct ALSEXTEND_API FAlsMoveDataAudit
{
	int32 SampleBits = 0;
	int32 MaxBits = 0;
	int32 BudgetBits = 0;
	FString Error;
	bool Passed() const { return Error.IsEmpty(); }
	FString Describe() const;
};

/** Ability instances may run more than once for a move. Read the saved input, not mutable ability state. */
UCLASS(Abstract, Blueprintable, BlueprintType)
class ALSEXTEND_API UAlsBlueprintMoveAbility : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override;

	/** Set the allowed struct type and its initial values in Class Defaults. Both peers must use the same schema. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Prediction")
	FInstancedStruct PredictionData;

	/** Only validated presentation targets are copied to other clients, never the arbitrary prediction struct. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Prediction")
	bool bReplicateVerifiedTarget = false;

private:
	mutable TSharedPtr<const FAlsPredictionLayout> CachedPredictionLayout;
	const FAlsPredictionLayout& GetPredictionLayout() const;

public:
	FAlsMoveDataAudit AuditPredictionData() const;
	bool AcceptsPredictionData(const FInstancedStruct& Data) const;
	bool SerializePredictionData(FArchive& Ar, UPackageMap* Map, FInstancedStruct& Data) const;
	virtual bool ValidatePrediction(ACharacter& Character, FInstancedStruct& Data, FAlsBlueprintMoveTarget& Presentation) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	/** Optional. Produce a new typed snapshot once per local request. Never called by the receiver or replay. */
	UFUNCTION(BlueprintNativeEvent, Category = "ALS|Blueprint Move")
	FInstancedStruct BuildPredictionData(ACharacter* Character, const FInstancedStruct& InitialData) const;

	/** Called for each move on both peers. Reject invalid data and check gameplay permissions. */
	UFUNCTION(BlueprintNativeEvent, Category = "ALS|Blueprint Move")
	bool CanSimulateMove(ACharacter* Character, const FAlsBlueprintMoveInput& Input) const;

	/** Return world velocity in cm/s. Returning false yields to normal movement. */
	UFUNCTION(BlueprintNativeEvent, Category = "ALS|Blueprint Move")
	bool ComputeMoveVelocity(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	                         const FVector& CurrentVelocity, float DeltaTime, FVector& OutVelocity) const;

	UFUNCTION(BlueprintNativeEvent, Category = "ALS|Blueprint Move")
	bool ComputeMoveRotation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	                         const FRotator& CurrentRotation, const FVector& MoveVelocity,
	                         float DeltaTime, FRotator& OutRotation) const;

	/** Optional world target for animation. Called only after CanSimulateMove accepts this input. */
	UFUNCTION(BlueprintNativeEvent, Category = "ALS|Blueprint Move")
	bool GetMoveAnimationTarget(ACharacter* Character, const FAlsBlueprintMoveInput& Input, FVector& WorldTarget) const;

	/** Zero applies the rotation immediately. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Physics", meta = (ClampMin = "0"))
	float RotationInterpSpeed = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Physics", meta = (ClampMin = "0", Units = "cm/s"))
	float MaxMoveSpeed = 1800.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Physics")
	bool bSlideAlongSurface = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Physics")
	bool bStopOnRelease = false;
};

UCLASS(Blueprintable)
class ALSEXTEND_API UAlsGrappleMoveAbility : public UAlsBlueprintMoveAbility
{
	GENERATED_BODY()

public:
	UAlsGrappleMoveAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple", meta = (ClampMin = "1", Units = "cm"))
	float StopDistance = 120.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple")
	TEnumAsByte<ECollisionChannel> VerificationChannel = ECC_Visibility;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple", meta = (ClampMin = "1", Units = "cm"))
	float MaxHitDistance = 3000.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple", meta = (ClampMin = "1", Units = "cm"))
	float HitTolerance = 10.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple")
	bool bTrackMovingHits = true;

	virtual bool ValidatePrediction(ACharacter& Character, FInstancedStruct& Data, FAlsBlueprintMoveTarget& Presentation) const override;
	virtual bool ComputeMoveRotation_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	                                               const FRotator& CurrentRotation, const FVector& MoveVelocity,
	                                               float DeltaTime, FRotator& OutRotation) const override;
	virtual bool CanSimulateMove_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input) const override;
	virtual bool ComputeMoveVelocity_Implementation(ACharacter* Character, const FAlsBlueprintMoveInput& Input,
	                                               const FVector& CurrentVelocity, float DeltaTime, FVector& OutVelocity) const override;
};

/** Helpers for constructing a typed request from a trace or an arbitrary Blueprint struct. */
UCLASS()
class ALSEXTEND_API UAlsBlueprintMoveLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
	static FAlsBlueprintMoveInput MakeGrappleMoveInput(FGameplayTag AbilityTag, const FHitResult& HitResult, bool bHasHitResult = true);
	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
	static bool ResolveGrappleTarget(const FInstancedStruct& PredictionData, FVector& WorldPoint);
};
