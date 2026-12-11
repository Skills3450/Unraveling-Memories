#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EnemyAIController.generated.h"

UENUM(BlueprintType)
enum class EEnemyAIState : uint8
{
    Idle,
    Chasing,
    Investigating,
    Searching,
    ReturningHome,
    Patrolling
};

UCLASS()
class PROJECT_MINOTAUR_API AEnemyAIController : public AAIController
{
    GENERATED_BODY()

public:
    AEnemyAIController();
    virtual void Tick(float DeltaTime) override;

    void WakeFromNearbyEnemy(APawn* SharedTarget);
    void ReceivePlayerSighting(APawn* SharedTarget, const FVector& ReportedLocation);

    UFUNCTION(BlueprintPure, Category = "Enemy|AI")
    bool IsReturningHome() const
    {
        return CurrentState == EEnemyAIState::ReturningHome;
    }

    UFUNCTION(BlueprintPure, Category = "Enemy|AI|Patrol")
    bool IsPatrolling() const { return CurrentState == EEnemyAIState::Patrolling; }

    UFUNCTION(BlueprintPure, Category = "Enemy|AI|Recovery")
    bool IsRecoveringMovement() const { return bMovementRecoveryActive; }

    UFUNCTION(BlueprintPure, Category = "Enemy|AI|Patrol")
    FVector GetPatrolDestination() const { return PatrolDestination; }

protected:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Wake", meta = (ClampMin = "0.0"))
    float WakeAllyRadius = 1000.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Animation", meta = (ClampMin = "0.01"))
    float MinimumAnimationRate = 0.96f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Animation", meta = (ClampMin = "0.01"))
    float MaximumAnimationRate = 1.04f;

    virtual void OnPossess(APawn* InPawn) override;
    virtual void OnUnPossess() override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
    float SightRadius = 1200.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
    float LoseSightRadius = 1500.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
    float VisionAngle = 70.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
    float ChaseStopDistance = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Vision")
    float PeripheralVisionAngle = 110.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Vision")
    float PeripheralSightRadius = 500.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
    float AttackRange = 120.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
    float InvestigationArrivalRadius = 85.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Investigation", meta = (ClampMin = "0.0"))
    float InvestigationSpreadRadius = 220.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Investigation", meta = (ClampMin = "0.0"))
    float InvestigationMinimumSeparation = 110.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Investigation", meta = (ClampMin = "0.0"))
    float InvestigationVicinityRadius = 150.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Navigation")
    bool bUseNavMeshChasing = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Navigation", meta = (ClampMin = "0.1"))
    float NavigationRefreshInterval = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Navigation", meta = (ClampMin = "0.0"))
    float NextWaypointAcceptanceRadius = 60.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Navigation", meta = (ClampMin = "0.0"))
    float ChaseTurnDegreesPerSecond = 120.0f;


    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
    float PostAttackTrackingDuration = 2.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
    float HomeAcceptanceRadius = 75.0f;

    // Large root-motion enemies need a wider arrival tolerance.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Return Home", meta = (ClampMin = "0.0"))
    float BigEnemyHomeAcceptanceRadius = 250.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Return Home")
    bool bStopBigEnemyRootMotionAtHome = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Return Home")
    bool bDrawReturnHomeDebug = false;

    // Applies only to ABig_Enemy (including Blueprint subclasses).
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol")
    bool bBigEnemyPatrolEnabled = true;

    // If false, preserve the normal proximity/delay wake-up gate.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol")
    bool bBigEnemyPatrolFromSpawn = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol", meta = (ClampMin = "100.0"))
    float PatrolSearchRadius = 5000.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol", meta = (ClampMin = "0.0"))
    float PatrolPreferredMinDistance = 900.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol", meta = (ClampMin = "25.0"))
    float PatrolArrivalRadius = 150.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol", meta = (ClampMin = "10.0"))
    float PatrolWaypointRadius = 65.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol", meta = (ClampMin = "25.0"))
    float PatrolVerticalTolerance = 150.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol", meta = (ClampMin = "0.0"))
    float PatrolPauseDuration = 0.75f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol", meta = (ClampMin = "0.5"))
    float PatrolStuckTimeout = 2.5f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol", meta = (ClampMin = "1.0"))
    float PatrolWalkFacingAngle = 35.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol", meta = (ClampMin = "1.0"))
    float BigEnemyInvestigationTimeout = 15.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Patrol")
    bool bDrawPatrolDebug = false;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Recovery")
    bool bBigEnemyStuckRecovery = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Recovery", meta = (ClampMin = "0.5"))
    float BigEnemyStuckTimeout = 2.5f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Recovery", meta = (ClampMin = "10.0"))
    float RecoveryProgressDistance = 35.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Recovery", meta = (ClampMin = "100.0"))
    float RecoverySearchRadius = 900.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Recovery", meta = (ClampMin = "0.1"))
    float RecoveryRetryDelay = 0.65f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Recovery", meta = (ClampMin = "1.0"))
    float RecoveryRouteTimeout = 15.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Recovery", meta = (ClampMin = "1.0"))
    float RecoveryAvoidDuration = 15.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|AI|Recovery")
    bool bDrawRecoveryDebug = false;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
    EEnemyAIState CurrentState = EEnemyAIState::Idle;

private:
    UPROPERTY()
    TObjectPtr<APawn> PlayerTarget;

    FVector HomeLocation = FVector::ZeroVector;
    FRotator HomeRotation = FRotator::ZeroRotator;
    FVector LastKnownLocation = FVector::ZeroVector;
    FVector InvestigationTarget = FVector::ZeroVector;
    bool bHasLastKnownLocation = false;
    bool bWasInAttackState = false;
    float AttackTrackingTime = 0.0f;
    float StateTimer = 0.0f;
    float WakeTimer = 0.0f;
    float SightingBroadcastCooldown = 0.0f;
    float SharedSightingTimeRemaining = 0.0f;
    bool bHasWokenUp = false;

    bool bHomeMovementPaused = false;
    EMovementMode PreviousHomeMovementMode = MOVE_Walking;
    uint8 PreviousHomeCustomMovementMode = 0;
    void RestoreHomeMovement();

    bool ShouldBigEnemyPatrol() const;
    void StartPatrolling();
    void UpdatePatrol(float DeltaTime);
    bool ChoosePatrolRoute();
    void FinishPatrolLeg();
    void RememberPatrolDestination(const FVector& Destination);
    TArray<FVector> PatrolPath;
    TArray<FVector> RecentPatrolDestinations;
    FVector PatrolDestination = FVector::ZeroVector;
    FVector PatrolProgressLocation = FVector::ZeroVector;
    int32 PatrolWaypointIndex = 0;
    float PatrolPauseRemaining = 0.0f;
    float PatrolStuckTime = 0.0f;

    bool UsesBigEnemyRecovery() const;
    void ResetMovementProgress();
    bool MonitorMovement(float DeltaTime, const FVector& Goal, float Timeout);
    void BeginMovementRecovery(const FVector& BlockedGoal);
    bool UpdateMovementRecovery(float DeltaTime);
    bool ChooseRecoveryRoute();
    void ClearMovementRecovery();
    float FailedDirectionPenalty(const FVector& Start, const FVector& Next) const;
    bool HasRecoveryClearance(const FVector& Direction) const;
    void RememberBlockedDirection(const FVector& Goal);

    struct FBlockedRoute
    {
        FVector Location = FVector::ZeroVector;
        FVector Direction = FVector::ZeroVector;
        float ExpiresAt = 0.0f;
    };
    TArray<FBlockedRoute> FailedRoutes;
    TArray<FVector> RecoveryPath;
    FVector ProgressAnchor = FVector::ZeroVector;
    FVector ProgressLastLocation = FVector::ZeroVector;
    FVector ProgressDirection = FVector::ZeroVector;
    float ProgressForward = 0.0f;
    float NoProgressTime = 0.0f;
    bool bProgressInitialized = false;
    bool bMovementRecoveryActive = false;
    int32 RecoveryWaypointIndex = 0;
    int32 RecoveryAttempts = 0;
    float RecoveryWait = 0.0f;
    float RecoveryElapsed = 0.0f;

    bool bSearchMovementPaused = false;
    EMovementMode PreviousSearchMovementMode = MOVE_Walking;
    uint8 PreviousSearchCustomMovementMode = 0;

    FVector GetNavSteeringPoint(const FVector& GoalLocation, float DeltaTime);
    FVector CachedNavigationGoal = FVector::ZeroVector;
    FVector CachedNavigationPoint = FVector::ZeroVector;
    float NavigationRefreshRemaining = 0.0f;
    void RotateTowards(const FVector& TargetLocation, float DeltaTime);
    void UpdateVision();
    void UpdateBehavior(float DeltaTime);
    bool CanSeePlayer() const;
    void StartChasing();
    void WakeNearbyEnemies();
    void BroadcastPlayerSighting();
    void ChooseInvestigationTarget();
    void StartInvestigation();
    void StartSearching();
    void StartReturningHome();
    void FinishReturningHome();
    void SetAIState(EEnemyAIState NewState);
};
