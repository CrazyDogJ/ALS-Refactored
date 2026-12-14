// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AlsCharacterMovementComponent.h"
#include "AlsBlueprintMoveNetwork.h"
#include "AlsBlueprintMoveAnimationState.h"
#include "Settings/AlsMovementSettings_Extend.h"
#include "Utility/WaterInfoForSwim.h"
#include "WaterBodyComponent.h"
#include "Utility/CustomMovementMode.h"
#include "AlsCharacterMovementComponent_Extend.generated.h"

class UAlsAttributeSet;
class UAbilitySystemComponent;
class UAlsCapsuleSizeSettings;
class AAlsCharacter_Extend;

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class ALSEXTEND_API UAlsCharacterMovementComponent_Extend : public UAlsCharacterMovementComponent
{
	GENERATED_BODY()

	friend AAlsCharacter_Extend;
	friend class FAlsSavedMove_Extend;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FAlsBlueprintMoveSimulationTest;
	friend class FAlsMoveSchemaTest;
#endif

public:
	/** Only these exact tags can select an ability. No class references are accepted from the network. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ALS|Blueprint Move")
	TMap<FGameplayTag, TSubclassOf<UAlsBlueprintMoveAbility>> BlueprintMoveAbilities;

	/** Set or refresh held input on the owning player. Success means queued, not approved. */
	UFUNCTION(BlueprintCallable, Category = "ALS|Blueprint Move")
	bool RequestBlueprintMove(const FAlsBlueprintMoveInput& Input);

	/** Release held input. Bind to both Completed and Canceled. */
	UFUNCTION(BlueprintCallable, Category = "ALS|Blueprint Move")
	void StopBlueprintMove();

	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
	bool IsBlueprintMoving() const { return MovementMode == MOVE_Custom && CustomMovementMode == CMOVE_Blueprint; }

	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
	bool IsReplayingBlueprintMove() const { return GetCurrentReplayedSavedMove() != nullptr; }

	virtual bool ShouldCorrectRotation() const override;
	virtual void PhysicsRotation(float DeltaTime) override;

	/** Game thread only. Animation instances copy this value before parallel evaluation. */
	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
	FAlsBlueprintMoveAnimationState GetBlueprintMoveAnimationState() const;

	/** Game thread only. Returns an empty struct for inactive moves and simulated proxies. */
	UFUNCTION(BlueprintPure, Category = "ALS|Blueprint Move")
	FInstancedStruct GetActivePredictionData() const;

	/** For presentation. Simulated proxies never receive the raw input or hit. */
	UPROPERTY(Replicated, Transient, BlueprintReadOnly, Category = "ALS|Blueprint Move")
	FGameplayTag ActiveBlueprintMoveTag;

private:
	FAlsBlueprintMoveDataContainer BlueprintMoveDataContainer;

	virtual void CallServerMovePacked(const FSavedMove_Character* NewMove, const FSavedMove_Character* PendingMove,
	                                  const FSavedMove_Character* OldMove) override;

	UPROPERTY(Replicated, Transient)
	FAlsBlueprintMoveTarget VerifiedBlueprintTarget;

	FAlsBlueprintMoveTarget LocalBlueprintTarget;

	// Live controls are never overwritten by corrections. SimulationInput belongs to exactly one move.
	UPROPERTY(Transient)
	FAlsBlueprintMoveInput RequestedBlueprintInput;
	UPROPERTY(Transient)
	FAlsBlueprintMoveInput SimulationInput;

	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<UAlsBlueprintMoveAbility>> BlueprintMoveInstances;

	UAlsBlueprintMoveAbility* ResolveBlueprintMove(const FGameplayTag& Tag);
	void UpdateBlueprintMove();
	void PhysBlueprintMove(float DeltaTime, int32 Iterations);
	void LeaveBlueprintMove();

	// Local physics result, recomputed on replay. No extra field in the movement RPC.
	bool bBlueprintMoveOverridesRotation = false;

	virtual void TickCharacterPose(float DeltaTime) override;
	bool bPendingMontageFacingUpdate = false;

	//adjust for swimming
	virtual void PhysicsVolumeChanged(class APhysicsVolume* NewVolume) override;
	virtual APhysicsVolume* GetPhysicsVolume() const override;
	virtual bool IsInWater() const override;
	virtual float ImmersionDepth() const override;
	virtual void PhysSwimming(float deltaTime, int32 Iterations) override;
	virtual void StartSwimming(FVector OldLocation, FVector OldVelocity, float timeTick, float remainingTime, int32 Iterations) override;
	virtual bool CanCrouchInCurrentState() const override;
	virtual bool IsWalkable(const FHitResult& Hit) const override;
	
	// ReSharper disable once CppHidingFunction
	float Swim(const FVector& Delta, FHitResult& Hit);
	// ReSharper disable once CppHidingFunction
	FVector FindWaterLine(const FVector& Start, const FVector& End) const;

	UFUNCTION(BlueprintPure, Category = "Character Movement: Swimming")
	FVector GetWaterSurface() const;

	void UpdateWaterInfoForSwim();

	UAbilitySystemComponent* GetAbilitySystemComponent() const;
	void GetDefaultUnscaledCapsule(float& OutCapsuleHalfHeight, float& OutCapsuleRadius) const;
	void GetDefaultScaledCapsule(float& OutCapsuleHalfHeight, float& OutCapsuleRadius) const;
	void GetUnscaledCrouchHalfHeight(float& OutCapsuleHalfHeight) const;
	
public:
	// Override the properties
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "State", Transient)
	TObjectPtr<UAlsMovementSettings_Extend> MovementSettings_Extend;
	
	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "Character Movement: Swimming")
	TArray<UWaterBodyComponent*> WaterBodyComponents;

	UPROPERTY(BlueprintReadOnly, VisibleAnywhere, Category = "Character Movement: Swimming")
	FWaterInfoForSwim WaterInfoForSwim;
	
	// Sets default values for this component's properties
	UAlsCharacterMovementComponent_Extend();

	// Fix crouch half height adjust Start
	virtual void Crouch(bool bClientSimulation = false) override;
	virtual void UnCrouch(bool bClientSimulation) override;
	// Fix crouch half height adjust End
	
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = Movement)
	bool bPhysicsVolumeAffectMovement = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Movement: Walking")
	float MaxSpeedSlopeBaseValue = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Movement: Walking", meta=(ClampMin=0, ClampMax=1, UIMin=0, UIMax=1))
	float SlopeUpwardAlpha = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Movement: Walking", meta=(ClampMin=0, ClampMax=1, UIMin=0, UIMax=1))
	float SlopeDownwardAlpha = 0.f; 
	
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
	
#pragma region Swimming
	/**
	 * Water surface to capsule bottom distance.
	 * Will include wave if Include Wave is true.
	 */
	UFUNCTION(BlueprintPure, Category = "Character Movement: Swimming")
	float GetImmerseDepth() const;

	UPROPERTY(BlueprintReadOnly, Category = "Character Movement: Swimming")
	bool bIsSwimOnSurface = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Character Movement: Swimming")
	uint8 bWantsToJumpOutOfWater = 1;

	UFUNCTION(BlueprintCallable)
	TArray<UWaterBodyComponent*> GetWaterBodyComponents() const;
	
	UFUNCTION(BlueprintCallable)
	UWaterBodyComponent* GetCurrentWaterBodyComponent() const;

	UPROPERTY(Transient)
	bool bJumpInputUnderWater = false;
	
	bool bJumpingOutOfWater = false;
#pragma endregion 

#pragma region FreeClimb
private:
	FVector ClimbDashDirection;
	
	float CurrentClimbDashTime = 0;

	//Enter climb time.
	float TryEnterClimbTime = 0.0f;

	bool bSwimToClimb = false;
	bool HasClimbDownLedgeAction() const;
	bool bClimbDownHandoffReady = false;
	bool bClimbDownClientWantsToClimb = false;
	bool bRequireClimbApprovalAfterLedge = false;

	//爬下边缘检测结果
	TArray<FHitResult> CurrentDownHits;

	FHitResult CurrentDownHit;

	//传递给碰撞检测的所需的参数
	FCollisionQueryParams ClimbQueryParams;

	FVector CurrentClimbingNormal;
	FVector CurrentClimbingPosition;

	/**
	 * Set character attachment base component.Like floor or wall.
	 * @param BaseComponent Base component
	 * @param SocketName Base component bone socket
	 */
	UFUNCTION(BlueprintCallable)
	void SetCharacterBase(UPrimitiveComponent* BaseComponent, const FName SocketName = FName());
	
	void UpdateClimbingBase();

	void PhysClimbing(float deltaTime, int32 Iterations);
	void PhysRootMotionBased(float DeltaTime);

	static float AngleToZ(const float InAngle)
	{
		return FMath::Cos(FMath::DegreesToRadians(InAngle));
	}

	static float ZToAngle(const float InZ)
	{
		return FMath::RadiansToDegrees(FMath::Acos(InZ));
	}
	
	FQuat GetClimbingRotation(float deltaTime) const;
	void SingleSweep(FHitResult& Hit, const FVector& Start, const FVector& End, const FCollisionShape Shape) const;
	void SweepAndStoreWallHits(TArray<FHitResult>& Results, FHitResult& Hits_Velocity, bool& bAllSweepCollided, const FVector& CompLocation, const FVector& CompForwardVector) const;
	
	// Helper functions of free climbing.
	float GetAngleBaseDistance(const float CompRadius, const float HeightOffset) const;
	FVector GetEyeLocation(const FVector& CompLoc, const FVector& CompUp, const float Offset) const;
	bool EyeHeightTrace(const float TraceDistance, const FVector& CompLoc, const FVector& CompUp, const FVector& CompForward) const;
	bool IsFacingSurface(const FVector& CompLoc, const FVector& CompUp, const FVector& CompForward, const float CompHalfHeight, const float CompRadius) const;
	// Helper functions of free climbing.
	
	void ComputeSurfaceInfo(TArray<FHitResult>& WallHits, FVector& Position, FVector& Normal, const FVector& VelocityHitNormal, const FVector& Start) const;
	void ComputeClimbingVelocity(float deltaTime);
	void AlignClimbDashDirection();
	bool ShouldStopClimbing(EStopClimbingType& StopClimbingType) const;
	bool HasReachedEdge() const;
	void StopClimbing(float deltaTime, int32 Iterations, const EStopClimbingType& StopClimbingType);
	void MoveAlongClimbingSurface(float deltaTime);
	void SnapToClimbingSurface(float deltaTime) const;
	bool ClimbDownToFloor() const;
	void UpdateClimbDashState(float deltaTime);
	void StopClimbDashing();
	void SetMovementSettingsExtend(UAlsMovementSettings_Extend* InSettings);
	const UAlsMovementSettings_Extend* GetMovementSettingsExtendSafe() const;
	
public:
	
	UPROPERTY(Replicated, BlueprintReadOnly)
	bool bIsClimbDashing = false;
	
	//碰撞检测结果
	UPROPERTY(BlueprintReadOnly)
	TArray<FHitResult> CurrentWallHits;

	UPROPERTY(BlueprintReadOnly)
	FHitResult VelocityWallHit;
	
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Character Movement: Climbing")
	uint8 bWantsToClimb : 1;

	UFUNCTION(Category = "Character Movement: Climbing", BlueprintCallable)
	void EnterClimbing();
	
	UFUNCTION(Category = "Character Movement: Climbing", BlueprintCallable)
	void CancelClimbing();

	//Check climb down ledge
	void CheckClimbDownLedge(FVector& Forward, FVector& Down, FRotator& FaceTo, bool& bInCanClimbDown) const;
	UPROPERTY(BlueprintReadOnly, Category = "Character Movement: Climbing")
	bool bCanClimbDownLedge = false;

	UFUNCTION(BlueprintCallable)
	void TryClimbDashing();
	
	void StoreClimbDashDirection();

	UFUNCTION(BlueprintPure)
	bool IsClimbDashing() const;

	UFUNCTION(BlueprintPure)
	FVector GetClimbDashDirection() const;
	
	UPROPERTY(Category="Character Movement: Climbing", BlueprintReadOnly)
	float TryEnterClimbAlpha = 0.0f;

	//bool bShouldMantleOnEndClimb = false;
	
	UFUNCTION(BlueprintPure, Category = "Character Movement: Climbing")
	bool IsClimbing() const;

	UFUNCTION(BlueprintPure, Category = "Character Movement")
	bool IsRootMotionBased() const { return MovementMode == MOVE_Custom && CustomMovementMode == CMOVE_RootMotionBased; }
	
	bool CanStartClimbing(float& HorizontalAccelerationDegrees, TArray<FHitResult>& InCurrentWallHits, FHitResult& InVelocityWallHit, const
	                      FVector& CompLoc, const FVector& CompForwardVec, const bool bSkipEyeTrace = false) const;

	UFUNCTION(BlueprintCallable, Category = "Character Movement: Climbing")
	bool CheckCanStartClimbing(const FVector CompLoc, const FVector CompForwardVec);

	void StartClimbingTimer(float HorizontalAccelerationDegrees, float DeltaSeconds, bool bCanStartClimbing);

	UFUNCTION(BlueprintPure, Category = "Character Movement: Climbing")
	bool IsClimbMoving() const;

	UFUNCTION(BlueprintPure, Category = "Character Movement: Climbing")
	FVector GetClimbSurfaceNormal() const {return CurrentClimbingNormal;};

	UFUNCTION(BlueprintPure, Category = "Character Movement: Climbing")
	FVector GetCurrentClimbPosition() const {return CurrentClimbingPosition;};
#pragma endregion FreeClimb
#pragma region NetDebug
	// 修复：网络调试查询可在编辑器预览或世界退出时执行。
	UFUNCTION(BlueprintPure, Category = Network)
		int GetNetInRateByte() const
	{
		const auto* Driver = GetWorld() ? GetWorld()->GetNetDriver() : nullptr;
		return Driver ? Driver->InBytes : 0;
	}
	UFUNCTION(BlueprintPure, Category = Network)
		int GetNetOutRateByte() const
	{
		const auto* Driver = GetWorld() ? GetWorld()->GetNetDriver() : nullptr;
		return Driver ? Driver->OutBytes : 0;
	}
	UFUNCTION(BlueprintPure, Category = Network)
		int GetNetInRatePackets() const
	{
		const auto* Driver = GetWorld() ? GetWorld()->GetNetDriver() : nullptr;
		return Driver ? Driver->InPackets : 0;
	}
	UFUNCTION(BlueprintPure, Category = Network)
		int GetNetOutRatePackets() const
	{
		const auto* Driver = GetWorld() ? GetWorld()->GetNetDriver() : nullptr;
		return Driver ? Driver->OutPackets : 0;
	}
	UFUNCTION(BlueprintPure, Category = Network)
		int GetNetInLossPackets() const
	{
		const auto* Driver = GetWorld() ? GetWorld()->GetNetDriver() : nullptr;
		return Driver ? Driver->InPacketsLost : 0;
	}
	UFUNCTION(BlueprintPure, Category = Network)
		int GetNetOutLossPackets() const
	{
		const auto* Driver = GetWorld() ? GetWorld()->GetNetDriver() : nullptr;
		return Driver ? Driver->OutPacketsLost : 0;
	}
#pragma endregion NetDebug
	
protected:
	virtual void BeginPlay() override;
	
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

	virtual void PhysCustom(float deltaTime, int32 Iterations) override;

	virtual void RefreshGroundedMovementSettings() override;
	
	virtual float GetMaxSpeed() const override;

	virtual float GetMaxAcceleration() const override;

	virtual float GetMaxBrakingDeceleration() const override;
	
	virtual bool IsMovingOnGround() const override;
	
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;

	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	//virtual void ComputeFloorDist(const FVector& CapsuleLocation, float LineDistance, float SweepDistance, FFindFloorResult& OutFloorResult, float SweepRadius, const FHitResult* DownwardSweepResult) const override;

	//virtual void PhysWalking(float deltaTime, int32 Iterations) override;
#pragma region Slide
	
public:
	bool CanSlide() const;
	
private:
	void EnterSlide();
	void ExitSlide();
	void PhysSliding(float deltaTime, int32 Iterations);
	UFUNCTION(BlueprintPure, Category = "Character Movement: Sliding")
	bool IsSliding() const;

#pragma endregion Slide

#pragma region Glide
public:
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Character Movement: Gliding")
	uint8 bWantsToGlide : 1;
	
	UFUNCTION(BlueprintCallable, Category = "Character Movement: Gliding")
	void ToggleGlide();

	// Useful in Gameplay Ability
	UFUNCTION(BlueprintCallable)
	bool CheckCanGlide();
	
	UFUNCTION(BlueprintPure, Category = "Character Movement: Gliding")
	bool IsGliding() const;

	virtual bool IsFalling() const override;
private:
	virtual FVector NewFallVelocity(const FVector& InitialVelocity, const FVector& Gravity, float DeltaTime) const override;
	virtual FVector GetAirControl(float DeltaTime, float TickAirControl, const FVector& FallAcceleration) override;
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
	void PhysGliding(float deltaTime, int32 Iterations);

	virtual void ProcessLanded(const FHitResult& Hit, float remainingTime, int32 Iterations) override;
#pragma endregion 
};

class FAlsSavedMove_Extend :public FAlsSavedMove
{
private:
	typedef FAlsSavedMove Super;
	
public:
	enum CompressedFlags
	{
		FLAG_BlueprintMove = FSavedMove_Character::FLAG_Custom_0,
		FLAG_Climb = 0x20,
		FLAG_JumpOutWater = 0x40,
		FLAG_Glide = 0x80,
	};

	uint8 bSavedWantsToClimb : 1;
	uint8 bSavedWantsToJumpOutOfWater : 1;
	uint8 bSavedWantsToGlide : 1;

	FAlsBlueprintMoveInput SavedBlueprintInput;
	virtual bool IsImportantMove(const FSavedMovePtr& LastAckedMove) const override;

	///@brief Resets all saved variables.
	virtual void Clear() override;
	
	///@brief Store input commands in the compressed flags.
	virtual uint8 GetCompressedFlags() const override;

	///@brief This is used to check whether two moves can be combined into one.
	///Basically you just check to make sure that the saved variables are the same.
	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* Character, float MaxDelta) const override;

	///@brief Sets up the move before sending it to the server. 
	virtual void SetMoveFor(ACharacter* Character, float InDeltaTime, FVector const& NewAccel, class FNetworkPredictionData_Client_Character& ClientData) override;
	///@brief Sets variables on character movement component before making a predictive correction.
	virtual void PrepMoveFor(class ACharacter* Character) override;
};

class FAlsNetworkPredictionData_Extend : public FAlsNetworkPredictionData
{
public:
	FAlsNetworkPredictionData_Extend(const UCharacterMovementComponent& ClientMovement);

	typedef FAlsNetworkPredictionData Super;

	///@brief Allocates a new copy of our custom saved move
	virtual FSavedMovePtr AllocateNewMove() override;
};