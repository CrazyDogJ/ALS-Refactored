#pragma once

#include "Components/SkeletalMeshComponent.h"
#include "Interfaces/MovementBaseInterface.h"
#include "Utility/AlsMath.h"
#include "AlsCameraComponent.generated.h"

class UAlsCameraSettings;
class ACharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FCalPostProcess, FPostProcessSettings, PP_Settings, float, BlendWeight);

UCLASS(ClassGroup = "ALS", Meta = (BlueprintSpawnableComponent),
	HideCategories = ("ComponentTick", "Clothing", "Physics", "MasterPoseComponent", "Collision", "AnimationRig",
		"Lighting", "Deformer", "Rendering", "PathTracing", "HLOD", "Navigation", "VirtualTexture", "SkeletalMesh",
		"LeaderPoseComponent", "Optimization", "LOD", "MaterialParameters", "TextureStreaming", "Mobile", "RayTracing"))
class ALSCAMERA_API UAlsCameraComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

#if WITH_DEV_AUTOMATION_TESTS
	friend class FAlsCameraMovementBaseTest;
#endif

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	TObjectPtr<UAlsCameraSettings> Settings;

	// TODO Extend Start
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient, Meta = (ClampMin = 5, ClampMax = 360, ForceUnits = "deg"))
	float CameraFov{90.0f};

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ALS", Meta = (ClampMin = 0, ClampMax = 100))
	float CameraOrthoNearClipPlane{10.0f};
	
	UPROPERTY(BlueprintAssignable, Category = "Settings")
	FCalPostProcess CalPostProcessEvent;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	FPostProcessSettings OverridePostProcessSettings;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", Meta = (ClampMin = 0, ClampMax = 1))
	float OverridePostProcessWeight = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float MinOffsetX = -100;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float MaxOffsetX = 100;

	UPROPERTY(BlueprintReadOnly, Category = "Settings")
	float TargetOffsetX = 0;
	
	UPROPERTY(BlueprintReadOnly, Category = "Settings")
	float CurrentOffsetX = 0;

	//Photo Mode Start
	/** Used for photo mode */
	UPROPERTY(BlueprintReadWrite, Category = "Photo Mode")
	float CameraFovOverride{90.0f};

	/** Used for photo mode */
	UPROPERTY(BlueprintReadWrite, Category = "Photo Mode")
	float CameraRollOverride{0.0f};

	/** Used for photo mode */
	UPROPERTY(BlueprintReadWrite, Category = "Photo Mode")
	bool bIsPhotoMode = false;
	//Photo Mode End
	//TODO Extend End
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings", Meta = (InlineEditConditionToggle))
	uint8 bOverrideFieldOfView : 1 {false};

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings",
		Meta = (ClampMin = 5, ClampMax = 175, EditCondition = "bOverrideFieldOfView", ForceUnits = "deg"))
	float FieldOfViewOverride{90.0f};

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings", Meta = (ClampMin = 0, ClampMax = 1))
	float PostProcessWeight{0.0f};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
	TObjectPtr<ACharacter> Character;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient, Meta = (ShowInnerProperties))
	TWeakObjectPtr<UAnimInstance> AnimationInstance;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient, Meta = (ForceUnits = "x"))
	float PreviousGlobalTimeDilation{1.0f};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
	FVector PivotTargetLocation{ForceInit};

	UPROPERTY(Transient)
	FVector PivotTargetLocationMovementBaseSpace{ForceInit};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
	FVector PivotLagLocation{ForceInit};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
	FVector PivotLagLocationMovementBaseSpace{ForceInit};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
	FVector PivotLocation{ForceInit};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
	FVector CameraLocation{ForceInit};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
	FRotator CameraRotation{ForceInit};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
	FQuat CameraRotationMovementBaseSpace{ForceInit};

	UPROPERTY(Transient)
	FMovementBaseInterfaceData MovementBaseInterfaceData;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
	FName MovementBaseBoneName;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient, Meta = (ClampMin = 0, ClampMax = 1, ForceUnits = "%"))
	float TraceDistanceRatio{1.0f};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient, Meta = (ClampMin = 5, ClampMax = 175, ForceUnits = "deg"))
	float CameraFieldOfView{90.0f};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
	uint8 bRightShoulder : 1 {true};

public:
	UAlsCameraComponent();

	virtual void PostLoad() override;

	virtual void OnRegister() override;

	virtual void RegisterComponentTickFunctions(bool bRegister) override;

	virtual void Activate(bool bReset) override;

	virtual void InitAnim(bool bForceReinitialize) override;

	virtual void BeginPlay() override;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	virtual void CompleteParallelAnimationEvaluation(bool bDoPostAnimationEvaluation) override;

public:
	bool IsFieldOfViewOverriden() const;

	UFUNCTION(BlueprintCallable, Category = "ALS|Camera")
	void SetFieldOfViewOverriden(bool bNewFieldOfViewOverriden);

	float GetFieldOfViewOverride() const;

	UFUNCTION(BlueprintCallable, Category = "ALS|Camera")
	void SetFieldOfViewOverride(float NewFieldOfView);

	float GetPostProcessWeight() const;

	UFUNCTION(BlueprintCallable, Category = "ALS|Camera")
	void SetPostProcessWeight(float NewPostProcessWeight);

	bool IsRightShoulder() const;

	UFUNCTION(BlueprintCallable, Category = "ALS|Camera")
	void SetRightShoulder(bool bNewRightShoulder);

	UFUNCTION(BlueprintPure, Category = "ALS|Camera", Meta = (ReturnDisplayName = "Camera Location"))
	FVector GetFirstPersonCameraLocation() const;

	UFUNCTION(BlueprintPure, Category = "ALS|Camera", Meta = (ReturnDisplayName = "Camera Location"))
	FRotator GetFirstPersonCameraRotation() const;
	
	UFUNCTION(BlueprintPure, Category = "ALS|Camera", Meta = (ReturnDisplayName = "Pivot Location"))
	FVector GetThirdPersonPivotLocation() const;

	UFUNCTION(BlueprintPure, Category = "ALS|Camera", Meta = (ReturnDisplayName = "Trace Start"))
	FVector GetThirdPersonTraceStartLocation() const;

	UFUNCTION(BlueprintPure, Category = "ALS|Camera")
	void GetViewInfo(FMinimalViewInfo& ViewInfo) const;

	UFUNCTION(BlueprintCallable, Category = "ALS|Als Camera")
	void AddOffsetX(float Value);

	UFUNCTION(BlueprintCallable, Category = "ALS|Als Camera")
	void SetOffsetX(float Value, bool bClamp = false);
private:
	void TickCamera(float DeltaTime, bool bAllowLag = true);

	FRotator CalculateCameraRotation(const FRotator& CameraTargetRotation, float DeltaTime, bool bAllowLag) const;

	FVector CalculatePivotLagLocation(const FQuat& CameraYawRotation, float DeltaTime, bool bAllowLag) const;

	FVector CalculatePivotOffset() const;

	FVector CalculateCameraOffset() const;

	float CalculateFovOffset() const;

	FVector CalculateCameraTrace(const FVector& CameraTargetLocation, const FVector& PivotOffset,
	                             float DeltaTime, bool bAllowLag, float& NewTraceDistanceRatio) const;

	bool TryAdjustLocationBlockedByGeometry(FVector& Location, bool bDisplayDebugCameraTraces) const;

	// Debug

public:
	void DisplayDebug(const UCanvas* Canvas, const FDebugDisplayInfo& DisplayInfo, float& VerticalLocation) const;

private:
	static void DisplayDebugHeader(const UCanvas* Canvas, const FText& HeaderText, FLinearColor HeaderColor,
	                               float Scale, float HorizontalLocation, float& VerticalLocation);

	void DisplayDebugCurves(const UCanvas* Canvas, float Scale, float HorizontalLocation, float& VerticalLocation) const;

	void DisplayDebugShapes(const UCanvas* Canvas, float Scale, float HorizontalLocation, float& VerticalLocation) const;

	void DisplayDebugTraces(const UCanvas* Canvas, float Scale, float HorizontalLocation, float& VerticalLocation) const;
};

inline bool UAlsCameraComponent::IsFieldOfViewOverriden() const
{
	return bOverrideFieldOfView;
}

inline void UAlsCameraComponent::SetFieldOfViewOverriden(const bool bNewFieldOfViewOverriden)
{
	bOverrideFieldOfView = bNewFieldOfViewOverriden;
}

inline float UAlsCameraComponent::GetFieldOfViewOverride() const
{
	return FieldOfViewOverride;
}

inline void UAlsCameraComponent::SetFieldOfViewOverride(const float NewFieldOfView)
{
	FieldOfViewOverride = FMath::Clamp(NewFieldOfView, 5.0f, 175.0f);
}

inline float UAlsCameraComponent::GetPostProcessWeight() const
{
	return PostProcessWeight;
}

inline void UAlsCameraComponent::SetPostProcessWeight(const float NewPostProcessWeight)
{
	PostProcessWeight = UAlsMath::Clamp01(NewPostProcessWeight);
}

inline bool UAlsCameraComponent::IsRightShoulder() const
{
	return bRightShoulder;
}

inline void UAlsCameraComponent::SetRightShoulder(const bool bNewRightShoulder)
{
	bRightShoulder = bNewRightShoulder;
}
