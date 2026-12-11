#pragma once

#include "CoreMinimal.h"
#include "Base_Enemy.h"
#include "Big_Enemy.generated.h"

UENUM(BlueprintType)
enum class EBigEnemyAttackState : uint8
{
    Ready,
    WindingUp,
    Recovering,
    Cooldown,
    Charging
};

UENUM(BlueprintType)
enum class EBigEnemyMove : uint8
{
    None,
    ConeSlam,
    LeftSweep,
    RightSweep,
    Charge,
    SlamContact // Damage/debug area only; CurrentMove remains ConeSlam.
};

// Selection categories are separate from the current animation/attack phase.
UENUM(BlueprintType)
enum class EBigEnemyAttackChoice : uint8
{
    None,
    SingleSweep,
    TripleCombo,
    StandaloneSlam,
    Charge,
    Roar
};

UCLASS()
class PROJECT_MINOTAUR_API ABig_Enemy : public ABase_Enemy
{
    GENERATED_BODY()

public:
    ABig_Enemy();
    virtual void Tick(float DeltaTime) override;
    virtual void TryAttack(ACharacter* Target) override;
    virtual void OnPlayerSpotted() override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Enemy|Animation")
    bool bIsRoaring = false;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Enemy|Animation")
    bool bIsSlamming = false;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Enemy|Animation")
    bool bIsSwiping = false;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Enemy|Combat")
    EBigEnemyAttackState AttackState = EBigEnemyAttackState::Ready;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Enemy|Combat")
    EBigEnemyMove CurrentMove = EBigEnemyMove::None;

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsSlamming() const { return bIsSlamming; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsSlamWindingUp() const { return bIsSlamming && AttackState == EBigEnemyAttackState::WindingUp; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsSlamWaitingForShockwave() const { return bIsSlamming && bSlamShockwavePending; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsSlamRecovering() const { return bIsSlamming && AttackState == EBigEnemyAttackState::Recovering; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsSweeping() const { return bIsSwiping; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsSwiping() const { return bIsSwiping; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsLeftSweeping() const { return CurrentMove == EBigEnemyMove::LeftSweep; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsRightSweeping() const { return CurrentMove == EBigEnemyMove::RightSweep; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsSweepWindingUp() const { return bIsSwiping && AttackState == EBigEnemyAttackState::WindingUp; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsSweepRecovering() const { return bIsSwiping && AttackState == EBigEnemyAttackState::Recovering; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsSweepCombo() const { return IsRightSweeping(); }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsComboSlamming() const { return bIsSlamming && bComboSlamActive; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsTripleCombo() const { return bComboSlamActive || (bEnableComboSlam && (IsRightSweeping() || (IsLeftSweeping() && bQueueRightSweep))); }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsRoaring() const { return bIsRoaring; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsChargeWindingUp() const { return CurrentMove == EBigEnemyMove::Charge && AttackState == EBigEnemyAttackState::WindingUp; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsCharging() const { return CurrentMove == EBigEnemyMove::Charge && AttackState == EBigEnemyAttackState::Charging; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsChargeRecovering() const { return CurrentMove == EBigEnemyMove::Charge && AttackState == EBigEnemyAttackState::Recovering; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsChargeAttacking() const { return CurrentMove == EBigEnemyMove::Charge; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsPerformingAttack() const { return bIsSlamming || bIsSwiping || bIsRoaring || IsChargeAttacking(); }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsWalking() const { return !IsDead() && !IsWakingUp() && CanMove() && IsRunning() && !IsPerformingAttack(); }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    bool IsIdle() const { return !IsDead() && !IsWakingUp() && !IsWalking() && !IsPerformingAttack(); }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    EBigEnemyMove GetCurrentMove() const { return CurrentMove; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Animation")
    EBigEnemyAttackState GetAttackState() const { return AttackState; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Selection")
    float GetAttackPressure() const { return AttackPressure; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Selection")
    EBigEnemyAttackChoice GetLastSelectedAttack() const { return LastSelectedAttack; }

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Selection")
    float GetSecondsSinceAttack(EBigEnemyAttackChoice Choice) const;

    UFUNCTION(BlueprintPure, Category="Enemy|Big|Selection")
    float GetAttackWeight(EBigEnemyAttackChoice Choice) const;

    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_RoarStarted();
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_RoarAlert();
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_RoarFinished();
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_SlamStarted();
    // Physical hand impact, followed by the existing shockwave event.
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_SlamContactImpact();
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_SlamImpact();
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_SweepStarted(bool bLeftArm);
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_SweepImpact(bool bLeftArm);
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_SweepComboStarted();

    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_ChargeWindupStarted();
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_ChargeStarted();
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_ChargeHit(ACharacter* Target);
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_ChargeRecoveryStarted(bool bHitPlayer);
    UFUNCTION(BlueprintImplementableEvent, Category="Enemy|Big|Animation")
    void BP_ChargeFinished();

protected:
    virtual void BeginPlay() override;
    virtual void Die_Implementation() override;

    // Slam now hits a forward-facing CONE instead of a circle around the enemy.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Slam", meta=(ClampMin="0.0"))
    float SlamDamage = 45.0f; // Delayed shockwave damage.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Slam", meta=(ClampMin="0.0"))
    float SlamContactDamage = 22.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Slam", meta=(ClampMin="0.0"))
    float SlamContactRange = 330.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Slam", meta=(ClampMin="1.0", ClampMax="175.0"))
    float SlamContactHalfAngleDegrees = 61.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Slam", meta=(ClampMin="0.01"))
    float SlamShockwaveDelay = 0.25f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Slam", meta=(ClampMin="0.0"))
    float SlamRange = 460.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Slam", meta=(ClampMin="1.0", ClampMax="89.0"))
    float SlamHalfAngleDegrees = 43.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Slam", meta=(ClampMin="0.0"))
    float SlamWindup = 1.8f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Slam", meta=(ClampMin="0.0"))
    float SlamRecovery = 1.5f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Slam", meta=(ClampMin="0.0"))
    float SlamCooldown = 3.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Sweep", meta=(ClampMin="0.0"))
    float SweepDamage = 22.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Sweep", meta=(ClampMin="0.0"))
    float SweepRange = 330.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Sweep", meta=(ClampMin="10.0", ClampMax="175.0"))
    float SweepSideAngleDegrees = 110.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Sweep", meta=(ClampMin="0.0"))
    float SweepAcrossCenterDegrees = 12.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Sweep", meta=(ClampMin="0.0"))
    float SweepWindup = 0.55f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Sweep", meta=(ClampMin="0.0"))
    float SweepRecovery = 0.4f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Sweep", meta=(ClampMin="0.0"))
    float SweepCooldown = 1.6f;
    // Retained for existing Blueprint references; weighted selection no longer uses it.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Selection|Legacy", meta=(ClampMin="0.0", ClampMax="1.0", ToolTip="Legacy: use Single Sweep Weight and Combo Weight instead."))
    float LeftRightComboChance = 0.7f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Sweep", meta=(ClampMin="0.0"))
    float ComboWindup = 0.38f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Sweep")
    bool bEnableComboSlam = true;
    // Use the standalone slam timing by default; override only for a different combo animation.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Sweep")
    bool bUseSeparateComboSlamWindup = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Sweep", meta=(ClampMin="0.01", EditCondition="bUseSeparateComboSlamWindup"))
    float ComboSlamWindup = 1.8f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Combat", meta=(ClampMin="0.0"))
    float AttackHeightTolerance = 150.0f;
    // Retained for existing Blueprint references; weighted selection no longer uses it.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Selection|Legacy", meta=(ClampMin="0.0", ClampMax="1.0", ToolTip="Legacy: use Slam Weight instead."))
    float SlamSelectionChance = 0.45f;

    // A single timed decision rolls pressure first, then a weighted eligible attack.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Selection", meta=(ClampMin="0.05"))
    float AttackDecisionInterval = 0.35f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Selection", meta=(ClampMin="0.0", ClampMax="1.0"))
    float StartingAttackPressure = 0.10f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Selection", meta=(ClampMin="0.0", ClampMax="1.0"))
    float AttackPressurePerSecond = 0.30f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Selection", meta=(ClampMin="0.0"))
    float SingleSweepWeight = 25.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Selection", meta=(ClampMin="0.0"))
    float ComboWeight = 35.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Selection", meta=(ClampMin="0.0"))
    float SlamWeight = 40.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Selection", meta=(ClampMin="0.0"))
    float ChargeWeight = 50.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Selection", meta=(ClampMin="0.0"))
    float RoarWeight = 15.f;
    // Effective weight = base weight * min(max multiplier, 1 + age * bonus).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Selection", meta=(ClampMin="0.0"))
    float NeglectBonusPerSecond = 0.10f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Selection", meta=(ClampMin="1.0"))
    float MaxNeglectMultiplier = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Selection")
    bool bEnableWeightedRoar = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Debug")
    bool bDrawAttackSelectionDebug = false;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Enemy|Selection")
    float AttackPressure = 0.10f;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Enemy|Selection")
    EBigEnemyAttackChoice LastSelectedAttack = EBigEnemyAttackChoice::None;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Debug")
    bool bDrawSlamDebug = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Debug")
    bool bDrawSweepDebug = true;
    // Master switch for all Big Enemy attack visualization.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Debug")
    bool bDrawAllAttackHitboxes = true;
    // Show every attack volume even when idle, oriented to current actor facing.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Debug")
    bool bPreviewAllAttackHitboxes = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Debug")
    bool bDrawChargeDebug = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Debug")
    bool bDrawRoarDebug = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Enemy|Debug", meta=(ClampMin="0.0"))
    float DebugImpactDuration = 0.6f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Roar", meta=(ClampMin="0.0"))
    float RoarRadius = 1300.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Roar", meta=(ClampMin="0.0"))
    float RoarWindup = 0.8f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Roar", meta=(ClampMin="0.1"))
    float RoarDuration = 1.5f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Roar", meta=(ClampMin="0.0"))
    float RoarCooldown = 18.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge")
    bool bEnableCharge = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.0"))
    float ChargeMinRange = 650.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.0"))
    float ChargeMaxRange = 1400.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.01"))
    float ChargeWindup = 0.65f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.05"))
    float ChargeDuration = 4.5f; // Safety timeout, not the intended travel time.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.01"))
    float ChargeRecovery = 1.25f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.0"))
    float ChargeCooldown = 10.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.0"))
    float ChargeDamage = 35.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.0"))
    float ChargeKnockback = 650.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.0"))
    float ChargeContactPadding = 35.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="1.0"))
    float ChargeMaxTravel = 2000.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.05"))
    float ChargeBlockedTimeout = 0.75f;
    // Allow the AnimBP to transition into its root-motion run before checking for stalls.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.0"))
    float ChargeStartupGrace = 0.65f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.0"))
    float ChargeOvershoot = 300.f; // Used for straight charges when steering is disabled.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy|Charge", meta=(ClampMin="0.0", Units="deg/s"))
    float ChargeTurnSpeed = 120.f; // Maximum yaw change per second; zero disables steering.

private:
    UPROPERTY()
    TObjectPtr<ACharacter> CombatTarget;

    FVector LockedAttackForward = FVector::ForwardVector;
    bool bQueueRightSweep = false;
    bool bComboSlamActive = false;
    bool bSlamShockwavePending = false;
    float SlamShockwaveTimeRemaining = 0.f;
    float StateTimeRemaining = 0.0f;
    float RoarElapsed = 0.0f;
    float RoarCooldownRemaining = 0.0f;
    bool bRoarBroadcast = false;

    // Index by EBigEnemyAttackChoice; index zero is None.
    float AttackAges[6] = {};
    float DecisionTimeRemaining = 0.f;
    float TargetRequestRemaining = 0.f;
    TWeakObjectPtr<ACharacter> RequestedAttackTarget;
    EBigEnemyAttackChoice ActiveAttackChoice = EBigEnemyAttackChoice::None;
    void UpdateAttackSelection(float DeltaTime);
    void ResetAttackPressure();
    void FinishSelectedAttack();
    void BeginMove(EBigEnemyMove Move, ACharacter* Target, bool bComboContinuation = false, bool bStartCombo = false);
    void UpdateCombat(float DeltaTime);
    void ExecuteImpact();
    void ExecuteSlamShockwave();
    void CompleteRecovery();
    void BeginCooldown();
    bool IsTargetInAttackArea(EBigEnemyMove Move, ACharacter* Target) const;
    void DrawAttackArea(EBigEnemyMove Move, FColor Color, float Duration, bool bPreview = false) const;
    void DrawChargeArea(FVector From, FVector To, ACharacter* Target, FColor Color, float Duration) const;
    void DrawDebugPreview() const;
    void DrawRoarArea(FColor Color, float Duration) const;

    float ChargeCooldownRemaining = 0.f;
    float ChargeBlockedTime = 0.f;
    float ChargeTravelled = 0.f;
    float ChargeElapsed = 0.f;
    float ChargeTravelGoal = 0.f;
    FVector ChargeStartLocation = FVector::ZeroVector;
    bool bChargeHit = false;
    FVector ChargePreviousLocation = FVector::ZeroVector;
    bool CanStartCharge(ACharacter* Target) const;
    void UpdateCharge(float DeltaTime);
    bool TryChargeHit();
    void BeginChargeRecovery(const TCHAR* Reason);
    void FinishCharge();

    void StartRoar();
    void UpdateRoar(float DeltaTime);
    void StopRoar();
    void BroadcastRoar();
};
