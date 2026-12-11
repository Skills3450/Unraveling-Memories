#pragma once

#include "CoreMinimal.h"
#include "Base_Enemy.h"
#include "BabyKing_Enemy.generated.h"

class UStaticMeshComponent;
class ABabyKing_Glob;

UENUM(BlueprintType)
enum class EBabyKingAttack : uint8
{
    Slam,
    Swipe,
    GlobThrow,
    Spin,
    Charge,
    ForwardSlam, // forward rectangular lane, separate from jumping Slam
    Shed         // eject several ground-crawling blobs
};

UCLASS()
class PROJECT_MINOTAUR_API ABabyKing_Enemy : public ABase_Enemy
{
    GENERATED_BODY()

public:
    ABabyKing_Enemy();
    virtual void Tick(float DeltaTime) override;
    virtual void TryAttack(ACharacter* Target) override;
    virtual void TakeEnemyDamage(float DamageAmount) override;

    UFUNCTION(BlueprintCallable, Category="Baby King|Combat")
    void StartBossFight();

    UFUNCTION(BlueprintCallable, Category="Baby King|Combat")
    void StopBossFight();

    UFUNCTION(BlueprintPure, Category="Baby King|Health")
    float GetHealthPercent() const;

    UPROPERTY(BlueprintReadOnly, Category="Baby King|Combat")
    int32 CurrentPhase = 1;

    UPROPERTY(BlueprintReadOnly, Category="Baby King|Combat")
    EBabyKingAttack CurrentAttack = EBabyKingAttack::Slam;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Testing")
    bool bAutoStartFight = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Movement", meta=(ClampMin="100.0"))
    float ChaseStopDistance = 260.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Movement")
    float TurningSpeed = 5.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Combat")
    float Phase1Cooldown = 2.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Combat")
    float Phase2Cooldown = 1.4f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Combat")
    float Phase3Cooldown = 0.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Slam", meta=(ClampMin="50.0"))
    float SlamRadius = 350.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Slam")
    float SlamDamage = 30.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Slam", meta=(ClampMin="0.1"))
    float SlamWindup = 0.85f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Slam", meta=(ClampMin="0.1"))
    float SlamRecovery = 0.75f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Swipe")
    float SwipeDamage = 16.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Swipe")
    float SwipeRange = 280.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Charge")
    float ChargeSpeed = 520.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Charge")
    float ChargeDamage = 22.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Spin")
    float SpinDuration = 6.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Spin")
    float StartingSpinSpeed = 80.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Spin")
    float MaxSpinSpeed = 800.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Spin")
    float GlobReleaseInterval = 0.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Globs", meta=(ClampMin="0"))
    int32 MaxActiveGlobs = 10;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Core")
    float ExposedDamageMultiplier = 2.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Core")
    float ExposedDuration = 2.5f;

    UPROPERTY(BlueprintReadOnly, Category="Baby King|Core")
    bool bCoreExposed = false;

    UPROPERTY(BlueprintReadOnly, Category="Baby King|Combat")
    bool bBossAttacking = false;

    // Distance-aware attack choices, with variety and readable commitments.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|AI")
    bool bUseTacticalAttacks = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|AI", meta=(ClampMin="0.0", ClampMax="1.0"))
    float AttackRandomness = 0.18f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Slam", meta=(ClampMin="200.0"))
    float ShockwaveMaxRange = 950.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Slam", meta=(ClampMin="100.0"))
    float ShockwaveSpeed = 1050.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Slam", meta=(ClampMin="20.0"))
    float ShockwaveThickness = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Swipe", meta=(ClampMin="100.0"))
    float ExtendedSwipeRange = 600.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Swipe")
    float SwipeHalfWidth = 260.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Forward Slam")
    float ForwardSlamLength = 900.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Forward Slam")
    float ForwardSlamHalfWidth = 175.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Forward Slam")
    float ForwardSlamDamage = 28.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Jump Slam")
    float JumpSlamMaxDistance = 900.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Jump Slam")
    float JumpSlamRadius = 280.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Jump Slam")
    float JumpSlamUpVelocity = 650.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Jump Slam")
    float JumpSlamFlightTime = 1.15f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Jump Slam")
    float JumpSlamWindup = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Shed")
    int32 ShedGlobCount = 5;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Shed")
    float ShedCooldown = 11.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Shed")
    float ShedRadius = 220.0f;

    // Phase 1 stays simple. Phases 2-3 can chain committed attacks.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Combos")
    bool bEnableAttackChains = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Combos", meta=(ClampMin="0.0", ClampMax="1.0"))
    float Phase2ChainChance = 0.48f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Combos", meta=(ClampMin="0.0", ClampMax="1.0"))
    float Phase3ChainChance = 0.72f;

    // An actual recovery gap, so the player can recognize the follow-up.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Combos", meta=(ClampMin="0.15"))
    float ComboFollowupDelay = 0.45f;

    // Includes initial attack. 2 = one follow-up, 3 = two follow-ups.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Combos", meta=(ClampMin="1", ClampMax="3"))
    int32 MaxPhase3ComboAttacks = 3;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Combos", meta=(ClampMin="100.0"))
    float ComboMaxTargetDistance = 1150.0f;

    UPROPERTY(BlueprintReadOnly, Category="Baby King|Combos")
    bool bComboQueued = false;

    UPROPERTY(BlueprintReadOnly, Category="Baby King|Combos")
    int32 ComboAttackNumber = 0;

    UPROPERTY(BlueprintReadOnly, Category="Baby King|Combat")
    bool bSwipeRightArm = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Debug")
    bool bShowAIChoices = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Debug")
    bool bShowSlamWarning = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Debug")
    bool bDrawHitDebug = false;

    UFUNCTION(BlueprintImplementableEvent, Category="Baby King|Events")
    void OnPhaseChanged(int32 Phase);

    UFUNCTION(BlueprintImplementableEvent, Category="Baby King|Events")
    void OnBossAttackStarted(EBabyKingAttack Attack);

    UFUNCTION(BlueprintImplementableEvent, Category="Baby King|Events")
    void OnSlamImpact();

    UFUNCTION(BlueprintImplementableEvent, Category="Baby King|Events")
    void OnShed();

    UFUNCTION(BlueprintImplementableEvent, Category="Baby King|Events")
    void OnForwardSlam();

    UFUNCTION(BlueprintImplementableEvent, Category="Baby King|Events")
    void OnBossDied();

protected:
    virtual void BeginPlay() override;
    virtual void Die_Implementation() override;

private:
    UPROPERTY(VisibleAnywhere, Category="Baby King|Visuals")
    TObjectPtr<UStaticMeshComponent> CoreVisual;

    UPROPERTY(VisibleAnywhere, Category="Baby King|Visuals")
    TObjectPtr<UStaticMeshComponent> WarningDisc;

    UPROPERTY(VisibleAnywhere, Category="Baby King|Visuals")
    TArray<TObjectPtr<UStaticMeshComponent>> BodyGlobs;

    UPROPERTY(VisibleAnywhere, Category="Baby King|Visuals")
    TObjectPtr<UStaticMeshComponent> LeftUpperArm;
    UPROPERTY(VisibleAnywhere, Category="Baby King|Visuals")
    TObjectPtr<UStaticMeshComponent> LeftLowerArm;
    UPROPERTY(VisibleAnywhere, Category="Baby King|Visuals")
    TObjectPtr<UStaticMeshComponent> RightUpperArm;
    UPROPERTY(VisibleAnywhere, Category="Baby King|Visuals")
    TObjectPtr<UStaticMeshComponent> RightLowerArm;
    UPROPERTY(VisibleAnywhere, Category="Baby King|Visuals")
    TObjectPtr<UStaticMeshComponent> LeftHand;
    UPROPERTY(VisibleAnywhere, Category="Baby King|Visuals")
    TObjectPtr<UStaticMeshComponent> RightHand;
    UPROPERTY(VisibleAnywhere, Category="Baby King|Visuals")
    TObjectPtr<UStaticMeshComponent> LeftLeg;
    UPROPERTY(VisibleAnywhere, Category="Baby King|Visuals")
    TObjectPtr<UStaticMeshComponent> RightLeg;

    TArray<FVector> RestPositions;
    TArray<FVector> RestScales;

    UPROPERTY()
    TArray<TObjectPtr<ABabyKing_Glob>> ActiveGlobs;

    UPROPERTY()
    TObjectPtr<ACharacter> BossTarget;

    bool bFightStarted = false;
    bool bIsSpinning = false;
    bool bHitApplied = false;
    bool bSlamWaveActive = false;
    bool bHasChargeDirection = false;
    float Clock = 0.0f;
    float CooldownRemaining = 0.0f;
    float AttackElapsed = 0.0f;
    float AttackDuration = 1.5f;
    float SpinElapsed = 0.0f;
    float GlobElapsed = 0.0f;
    float SpinSpeed = 0.0f;
    float ExposureRemaining = 0.0f;
    float DeathElapsed = 0.0f;
    float SlamWaveElapsed = 0.0f;
    float LastVisibleMass = 1.0f;
    FVector ChargeDirection = FVector::ForwardVector;
    FVector SlamOrigin = FVector::ZeroVector;
    FVector SlamWaveForward = FVector::ForwardVector;
    EBabyKingAttack QueuedComboAttack = EBabyKingAttack::Slam;
    float ComboWaitRemaining = 0.0f;
    float ShockwaveRadiusNow = 0.0f;
    float ShedCooldownRemaining = 0.0f;
    bool bJumpLaunched = false;
    FVector JumpLandingPoint = FVector::ZeroVector;
    FVector ForwardSlamDirection = FVector::ForwardVector;
    bool bShockwaveDamagedTarget = false;
    EBabyKingAttack PreviousAttack = EBabyKingAttack::Charge;
    int32 ConsecutiveAttackCount = 0;

    void UpdateVisuals(float DeltaTime);
    void UpdateDeathVisuals(float DeltaTime);
    void UpdateSlamWarning(float DeltaTime);
    void UpdatePhase();
    void BeginBossAttack(ACharacter* Target, bool bFollowUp = false,
                         EBabyKingAttack FollowUpAttack = EBabyKingAttack::Slam);
    bool ChooseComboFollowUp(EBabyKingAttack& OutAttack) const;
    void UpdateQueuedCombo(float DeltaTime);
    void CancelQueuedCombo();
    void UpdateBossAttack(float DeltaTime);
    void FinishBossAttack();
    void ReleaseGlob(const FVector& Direction);
    void DamageNearby(float Radius, float Damage, bool bFrontOnly = false);
    void SlamImpact();
    void ForwardSlamImpact();
    void JumpSlamImpact();
    void ShedGlobs();
    FVector FindFloorPoint(const FVector& HorizontalPoint) const;
    EBabyKingAttack PickTacticalAttack(const ACharacter* Target) const;
    void UpdateShockwave(float DeltaTime);
    void AnimateLimbs(float DeltaTime);
    void PoseLimb(UStaticMeshComponent* Component, const FVector& Start, const FVector& End, float Radius);
};
