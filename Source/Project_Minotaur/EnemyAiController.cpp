#include "EnemyAIController.h"
#include "Base_Enemy.h"
#include "Big_Enemy.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "NavigationData.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"

AEnemyAIController::AEnemyAIController()
{
    PrimaryActorTick.bCanEverTick = true;

    bSetControlRotationFromPawnOrientation = false;
}

void AEnemyAIController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);

    if (!InPawn)
    {
        return;
    }

    bHomeMovementPaused = false;
    ClearMovementRecovery();
    FailedRoutes.Reset();
    PatrolPath.Reset();
    RecentPatrolDestinations.Reset();
    PatrolWaypointIndex = 0;
    PatrolPauseRemaining = 0.0f;
    PatrolStuckTime = 0.0f;
    PatrolDestination = FVector::ZeroVector;
    HomeLocation = InPawn->GetActorLocation();
    HomeRotation = InPawn->GetActorRotation();
    SetControlRotation(FRotator(0.0f, HomeRotation.Yaw, 0.0f));

    SetAIState(EEnemyAIState::Idle);

    WakeTimer = 0.0f;
    SightingBroadcastCooldown = 0.0f;
    SharedSightingTimeRemaining = 0.0f;
    AttackTrackingTime = 0.0f;
    bWasInAttackState = false;
    bHasLastKnownLocation = false;

    if (ABase_Enemy* Enemy = Cast<ABase_Enemy>(InPawn))
    {
        bHasWokenUp = !Enemy->UsesWakeUp() ||
            (ShouldBigEnemyPatrol() && bBigEnemyPatrolFromSpawn);
        Enemy->SetHasWokenUp(bHasWokenUp);

        Enemy->bUseControllerRotationYaw = false;
        Enemy->bUseControllerRotationPitch = false;
        Enemy->bUseControllerRotationRoll = false;

        if (UCharacterMovementComponent* Movement =
            Enemy->GetCharacterMovement())
        {
            Movement->bOrientRotationToMovement = false;
            Movement->bUseControllerDesiredRotation = false;
        }

        if (USkeletalMeshComponent* Mesh = Enemy->GetMesh())
        {
            const float MinRate = FMath::Max(0.01f, MinimumAnimationRate);
            const float MaxRate = FMath::Max(MinRate, MaximumAnimationRate);
            Mesh->GlobalAnimRateScale = FMath::FRandRange(MinRate, MaxRate);
        }

        Enemy->SetRunning(false);
        Enemy->SetAtHome(true);
    }
}

void AEnemyAIController::OnUnPossess()
{
    RestoreHomeMovement();
    ClearMovementRecovery();
    FailedRoutes.Reset();
    Super::OnUnPossess();
}

void AEnemyAIController::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());

    if (!Enemy || Enemy->IsDead())
    {
        StopMovement();
        return;
    }

    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    PlayerTarget = PC ? PC->GetPawn() : nullptr;

    SightingBroadcastCooldown = FMath::Max(0.0f, SightingBroadcastCooldown - DeltaTime);
    SharedSightingTimeRemaining = FMath::Max(0.0f, SharedSightingTimeRemaining - DeltaTime);

    if (!Enemy->UsesWakeUp())
    {
        bHasWokenUp = true;
        Enemy->SetHasWokenUp(true);
    }

    if (!bHasWokenUp)
    {
        StopMovement();

        WakeTimer += DeltaTime;

        if (WakeTimer < Enemy->GetWakeDelay() ||
            !IsValid(PlayerTarget))
        {
            return;
        }

        const float Distance = FVector::Dist(
            Enemy->GetActorLocation(),
            PlayerTarget->GetActorLocation()
        );

        if (Distance > Enemy->GetWakeDistance())
        {
            return;
        }

        bHasWokenUp = true;
        Enemy->SetHasWokenUp(true);

        LastKnownLocation = PlayerTarget->GetActorLocation();
        bHasLastKnownLocation = true;

        StartChasing();
        WakeNearbyEnemies();
        return;
    }

    if (!Enemy->CanMove())
    {
        ResetMovementProgress();
        if (Enemy->IsInAttackState())
        {
            bWasInAttackState = true;

            if (IsValid(PlayerTarget))
            {
                LastKnownLocation = PlayerTarget->GetActorLocation();
                bHasLastKnownLocation = true;
            }
        }

        StopMovement();
        return;
    }

    if (bWasInAttackState)
    {
        bWasInAttackState = false;

        if (IsValid(PlayerTarget))
        {
            AttackTrackingTime = PostAttackTrackingDuration;

            LastKnownLocation = PlayerTarget->GetActorLocation();
            bHasLastKnownLocation = true;

            StartChasing();
        }
    }

    AttackTrackingTime = FMath::Max(
        0.0f,
        AttackTrackingTime - DeltaTime
    );

    // Turning away from an obstacle must not count as an intentional loss of sight.
    // Keep the current AI state until the escape finishes, but remember visible targets.
    if (bMovementRecoveryActive && UsesBigEnemyRecovery())
    {
        const float Now = GetWorld()->GetTimeSeconds();
        FailedRoutes.RemoveAll([Now](const FBlockedRoute& Route) { return Route.ExpiresAt <= Now; });
        if (CanSeePlayer())
        {
            LastKnownLocation = PlayerTarget->GetActorLocation();
            bHasLastKnownLocation = true;
        }
        if (UpdateMovementRecovery(DeltaTime)) return;
    }

    if (IsValid(PlayerTarget))
    {
        if (AttackTrackingTime > 0.0f &&
            CurrentState == EEnemyAIState::Chasing)
        {
            LastKnownLocation = PlayerTarget->GetActorLocation();
            bHasLastKnownLocation = true;
        }
        else if (CurrentState != EEnemyAIState::Searching || ShouldBigEnemyPatrol())
        {
            if (CurrentState != EEnemyAIState::Chasing || SharedSightingTimeRemaining <= 0.0f || CanSeePlayer())
            {
                UpdateVision();
            }
        }
    }
    else if (CurrentState == EEnemyAIState::Chasing)
    {
        StartInvestigation();
    }

    if (!Enemy->CanMove())
    {
        StopMovement();
        return;
    }

    if (UsesBigEnemyRecovery())
    {
        const float Now = GetWorld()->GetTimeSeconds();
        FailedRoutes.RemoveAll([Now](const FBlockedRoute& Route) { return Route.ExpiresAt <= Now; });
    }
    else if (bMovementRecoveryActive) ClearMovementRecovery();
    UpdateBehavior(DeltaTime);
}

bool AEnemyAIController::CanSeePlayer() const
{
    if (!IsValid(PlayerTarget) || !GetPawn())
    {
        return false;
    }

    const FVector EnemyLocation = GetPawn()->GetActorLocation();
    const FVector PlayerLocation = PlayerTarget->GetActorLocation();

    FVector Direction = PlayerLocation - EnemyLocation;
    Direction.Z = 0.0f;

    const float Distance = Direction.Size();

    if (Distance <= KINDA_SMALL_NUMBER)
    {
        return true;
    }

    const float MaxSightDistance =
        CurrentState == EEnemyAIState::Chasing
        ? LoseSightRadius
        : SightRadius;

    const FVector Forward =
        GetPawn()->GetActorForwardVector().GetSafeNormal2D();

    const float Dot = FVector::DotProduct(
        Forward,
        Direction.GetSafeNormal()
    );

    const float NormalMinimumDot = FMath::Cos(
        FMath::DegreesToRadians(VisionAngle)
    );

    const float PeripheralMinimumDot = FMath::Cos(
        FMath::DegreesToRadians(PeripheralVisionAngle)
    );

    const bool bNormalVision =
        Distance <= MaxSightDistance &&
        Dot >= NormalMinimumDot;

    const bool bPeripheralVision =
        Distance <= PeripheralSightRadius &&
        Dot >= PeripheralMinimumDot;

    if (!bNormalVision && !bPeripheralVision)
    {
        return false;
    }

    return LineOfSightTo(PlayerTarget);
}

void AEnemyAIController::UpdateVision()
{
    if (CanSeePlayer())
    {
        LastKnownLocation = PlayerTarget->GetActorLocation();
        bHasLastKnownLocation = true;

        if (SightingBroadcastCooldown <= 0.0f)
        {
            SightingBroadcastCooldown = 0.35f;
            BroadcastPlayerSighting();
        }

        if (CurrentState != EEnemyAIState::Chasing)
        {
            StartChasing();
        }
    }
    else if (CurrentState == EEnemyAIState::Chasing)
    {
        StartInvestigation();
    }
}

void AEnemyAIController::RotateTowards(
    const FVector& TargetLocation,
    float DeltaTime)
{
    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy)
    {
        return;
    }

    FVector Direction = TargetLocation - Enemy->GetActorLocation();
    Direction.Z = 0.0f;

    if (Direction.IsNearlyZero())
    {
        return;
    }

    const float CurrentYaw = Enemy->GetActorRotation().Yaw;
    const float TargetYaw = Direction.Rotation().Yaw;
    const float NewYaw = FMath::FixedTurn(
        CurrentYaw, TargetYaw, ChaseTurnDegreesPerSecond * DeltaTime);
    Enemy->SetActorRotation(FRotator(0.0f, NewYaw, 0.0f));
}

void AEnemyAIController::UpdateBehavior(float DeltaTime)
{
    StateTimer += DeltaTime;

    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());

    if (!Enemy || !Enemy->CanMove())
    {
        return;
    }

    switch (CurrentState)
    {
    case EEnemyAIState::Idle:
    {
        Enemy->SetRunning(false);
        if (ShouldBigEnemyPatrol())
        {
            StartPatrolling();
        }
        break;
    }

    case EEnemyAIState::Patrolling:
    {
        UpdatePatrol(DeltaTime);
        break;
    }

    case EEnemyAIState::Chasing:
    {
        if (!IsValid(PlayerTarget))
        {
            StartInvestigation();
            break;
        }

        FVector ToPlayer = PlayerTarget->GetActorLocation() - Enemy->GetActorLocation();
        ToPlayer.Z = 0.0f;
        const float Distance = ToPlayer.Size();

        const float StopDistance = FMath::Max(0.0f, ChaseStopDistance);

        FVector FacingTarget = PlayerTarget->GetActorLocation();
        if (Distance > StopDistance)
        {
            FacingTarget = (Distance <= AttackRange + 50.0f || !bUseNavMeshChasing)
                ? PlayerTarget->GetActorLocation()
                : GetNavSteeringPoint(PlayerTarget->GetActorLocation(), DeltaTime);
            RotateTowards(FacingTarget, DeltaTime);
        }

        if (Distance <= AttackRange &&
            (CanSeePlayer() || AttackTrackingTime > 0.0f))
        {
            Enemy->TryAttack(Cast<ACharacter>(PlayerTarget));
            if (!Enemy->CanMove())
            {
                break;
            }
        }

        const bool bShouldWalk = Distance > StopDistance;
        if (UsesBigEnemyRecovery())
        {
            if (bShouldWalk)
            {
                const FVector Direction = (FacingTarget - Enemy->GetActorLocation()).GetSafeNormal2D();
                const float YawError = Direction.IsNearlyZero() ? 0.0f : FMath::Abs(FMath::FindDeltaAngleDegrees(
                    Enemy->GetActorRotation().Yaw, Direction.Rotation().Yaw));
                Enemy->SetRunning(YawError <= FMath::Clamp(PatrolWalkFacingAngle, 1.0f, 90.0f));
                if (MonitorMovement(DeltaTime, FacingTarget, BigEnemyStuckTimeout))
                    BeginMovementRecovery(FacingTarget);
            }
            else
            {
                Enemy->SetRunning(false);
                ResetMovementProgress();
            }
        }
        else Enemy->SetRunning(bShouldWalk);

        break;
    }

    case EEnemyAIState::Investigating:
    {
        const float DistanceToTarget = FVector::Dist2D(
            Enemy->GetActorLocation(), InvestigationTarget);
        const float DistanceToLastSighting = FVector::Dist2D(
            Enemy->GetActorLocation(), LastKnownLocation);

        if (DistanceToTarget <= InvestigationArrivalRadius ||
            DistanceToLastSighting <= InvestigationVicinityRadius ||
            (ShouldBigEnemyPatrol() && StateTimer >= BigEnemyInvestigationTimeout))
        {
            StartSearching();
            break;
        }

        const FVector Waypoint = GetNavSteeringPoint(InvestigationTarget, DeltaTime);
        RotateTowards(Waypoint, DeltaTime);
        if (UsesBigEnemyRecovery())
        {
            const FVector Direction = (Waypoint - Enemy->GetActorLocation()).GetSafeNormal2D();
            const float YawError = Direction.IsNearlyZero() ? 0.0f : FMath::Abs(FMath::FindDeltaAngleDegrees(
                Enemy->GetActorRotation().Yaw, Direction.Rotation().Yaw));
            Enemy->SetRunning(YawError <= FMath::Clamp(PatrolWalkFacingAngle, 1.0f, 90.0f));
            if (MonitorMovement(DeltaTime, Waypoint, BigEnemyStuckTimeout)) BeginMovementRecovery(Waypoint);
        }
        else Enemy->SetRunning(true);
        break;
    }

    case EEnemyAIState::Searching:
    {
        Enemy->SetRunning(false);

        if (UCharacterMovementComponent* Movement =
            Enemy->GetCharacterMovement())
        {
            Movement->StopMovementImmediately();
        }

        if (StateTimer >= FMath::Max(1.0f, Enemy->GetSearchDuration()))
        {
            if (SharedSightingTimeRemaining > 0.0f && IsValid(PlayerTarget))
            {
                StartChasing();
            }
            else
            {
                StartReturningHome();
            }
        }

        break;
    }

    case EEnemyAIState::ReturningHome:
    {
        if (ShouldBigEnemyPatrol())
        {
            StartPatrolling();
            break;
        }
        const float Distance = FVector::Dist2D(
            Enemy->GetActorLocation(), HomeLocation);
        const bool bBigEnemy = Enemy->IsA<ABig_Enemy>();
        const float ArrivalRadius = bBigEnemy
            ? FMath::Max(HomeAcceptanceRadius, BigEnemyHomeAcceptanceRadius)
            : HomeAcceptanceRadius;

        if (bDrawReturnHomeDebug && GetWorld())
        {
            DrawDebugCylinder(GetWorld(), HomeLocation - FVector(0, 0, 40),
                HomeLocation + FVector(0, 0, 40), ArrivalRadius, 32,
                FColor::Green, false, 0.0f, 0, 2.0f);
            DrawDebugLine(GetWorld(), Enemy->GetActorLocation(), HomeLocation,
                FColor::Cyan, false, 0.0f, 0, 2.0f);
            DrawDebugString(GetWorld(), Enemy->GetActorLocation() + FVector(0, 0, 100),
                FString::Printf(TEXT("Returning home: %.0f / %.0f UU"), Distance, ArrivalRadius),
                nullptr, FColor::White, 0.0f, false);
        }

        if (Distance <= ArrivalRadius)
        {
            FinishReturningHome();
            break;
        }

        Enemy->SetRunning(true);
        RotateTowards(GetNavSteeringPoint(HomeLocation, DeltaTime), DeltaTime);
        break;
    }
    }
}

void AEnemyAIController::SetAIState(EEnemyAIState NewState)
{
    if (CurrentState == NewState)
    {
        return;
    }

    ClearMovementRecovery();

    // Restore the exact pre-idle movement mode before the next chase/search.
    if (NewState != EEnemyAIState::Idle)
    {
        RestoreHomeMovement();
    }

    if (ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn()))
    {
        if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement())
        {
            if (CurrentState == EEnemyAIState::Searching && bSearchMovementPaused)
            {
                Movement->SetMovementMode(PreviousSearchMovementMode, PreviousSearchCustomMovementMode);
                bSearchMovementPaused = false;
            }

            if (NewState == EEnemyAIState::Searching)
            {
                PreviousSearchMovementMode = Movement->MovementMode;
                PreviousSearchCustomMovementMode = Movement->CustomMovementMode;
                Movement->StopMovementImmediately();
                Movement->DisableMovement();
                bSearchMovementPaused = true;
            }
        }
    }

    if (CurrentState == EEnemyAIState::Patrolling)
    {
        PatrolPath.Reset();
        PatrolWaypointIndex = 0;
        PatrolPauseRemaining = 0.0f;
        PatrolStuckTime = 0.0f;
    }
    CurrentState = NewState;
    StateTimer = 0.0f;
    NavigationRefreshRemaining = 0.0f;
}

void AEnemyAIController::WakeFromNearbyEnemy(APawn* SharedTarget)
{
    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy || Enemy->IsDead() || bHasWokenUp || !IsValid(SharedTarget))
    {
        return;
    }

    PlayerTarget = SharedTarget;
    bHasWokenUp = true;
    Enemy->SetHasWokenUp(true);
    WakeTimer = 0.0f;
    LastKnownLocation = SharedTarget->GetActorLocation();
    bHasLastKnownLocation = true;
    StartChasing();
}

void AEnemyAIController::ReceivePlayerSighting(
    APawn* SharedTarget,
    const FVector& ReportedLocation)
{
    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy || Enemy->IsDead() || !IsValid(SharedTarget))
    {
        return;
    }

    if (!bHasWokenUp)
    {
        WakeFromNearbyEnemy(SharedTarget);
    }

    PlayerTarget = SharedTarget;
    LastKnownLocation = ReportedLocation;
    bHasLastKnownLocation = true;
    SharedSightingTimeRemaining = 1.0f;

    if (Enemy->CanMove() && !bMovementRecoveryActive && CurrentState != EEnemyAIState::Chasing &&
        CurrentState != EEnemyAIState::Searching)
    {
        StartChasing();
    }
}

void AEnemyAIController::BroadcastPlayerSighting()
{
    const ABase_Enemy* SourceEnemy = Cast<ABase_Enemy>(GetPawn());
    if (!SourceEnemy || !GetWorld() || !IsValid(PlayerTarget))
    {
        return;
    }

    const FVector SourceLocation = SourceEnemy->GetActorLocation();
    const FVector ReportedLocation = PlayerTarget->GetActorLocation();
    const float RadiusSquared = FMath::Square(FMath::Max(0.0f, WakeAllyRadius));

    for (TActorIterator<ABase_Enemy> It(GetWorld()); It; ++It)
    {
        ABase_Enemy* OtherEnemy = *It;
        if (!IsValid(OtherEnemy) || OtherEnemy == SourceEnemy || OtherEnemy->IsDead() ||
            FVector::DistSquared(SourceLocation, OtherEnemy->GetActorLocation()) > RadiusSquared)
        {
            continue;
        }

        if (AEnemyAIController* OtherController = Cast<AEnemyAIController>(OtherEnemy->GetController()))
        {
            OtherController->ReceivePlayerSighting(PlayerTarget.Get(), ReportedLocation);
        }
    }
}

void AEnemyAIController::WakeNearbyEnemies()
{
    ABase_Enemy* SourceEnemy = Cast<ABase_Enemy>(GetPawn());
    if (!SourceEnemy || !IsValid(PlayerTarget) || !GetWorld())
    {
        return;
    }

    const float RadiusSquared = FMath::Square(FMath::Max(0.0f, WakeAllyRadius));
    const FVector SourceLocation = SourceEnemy->GetActorLocation();

    for (TActorIterator<ABase_Enemy> It(GetWorld()); It; ++It)
    {
        ABase_Enemy* OtherEnemy = *It;
        if (!IsValid(OtherEnemy) || OtherEnemy == SourceEnemy || OtherEnemy->IsDead())
        {
            continue;
        }

        if (FVector::DistSquared(SourceLocation, OtherEnemy->GetActorLocation()) > RadiusSquared)
        {
            continue;
        }

        if (AEnemyAIController* OtherController = Cast<AEnemyAIController>(OtherEnemy->GetController()))
        {
            OtherController->WakeFromNearbyEnemy(PlayerTarget.Get());
        }
    }
}

void AEnemyAIController::StartChasing()
{
    if (!IsValid(PlayerTarget))
    {
        return;
    }

    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy)
    {
        return;
    }

    const bool bWasAtHome = Enemy->IsAtHome() || IsPatrolling();

    StopMovement();
    SetAIState(EEnemyAIState::Chasing);

    Enemy->SetAtHome(false);
    Enemy->SetRunning(true);

    if (UCharacterMovementComponent* Movement =
        Enemy->GetCharacterMovement())
    {
        Movement->bOrientRotationToMovement = false;
        Movement->bUseControllerDesiredRotation = false;
    }

    if (bWasAtHome)
    {
        Enemy->OnPlayerSpotted();
    }

}

void AEnemyAIController::ChooseInvestigationTarget()
{
    InvestigationTarget = LastKnownLocation;

    if (!bHasLastKnownLocation || !GetWorld())
    {
        return;
    }

    UNavigationSystemV1* NavSystem =
        FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());

    if (!NavSystem)
    {
        return;
    }

    const float MaxRadius = FMath::Max(0.0f, InvestigationSpreadRadius);
    const float MinimumRadius = FMath::Min(90.0f, MaxRadius);
    const float MinSeparationSquared =
        FMath::Square(FMath::Max(0.0f, InvestigationMinimumSeparation));

    for (int32 Attempt = 0; Attempt < 16; ++Attempt)
    {
        const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
        const float Radius = FMath::FRandRange(MinimumRadius, MaxRadius);
        const FVector Candidate = LastKnownLocation + FVector(
            FMath::Cos(Angle) * Radius,
            FMath::Sin(Angle) * Radius,
            0.0f);

        FNavLocation Projected;
        if (!NavSystem->ProjectPointToNavigation(
            Candidate, Projected, FVector(120.0f, 120.0f, 200.0f)))
        {
            continue;
        }

        bool bTooCloseToAnotherTarget = false;
        for (TActorIterator<AEnemyAIController> It(GetWorld()); It; ++It)
        {
            const AEnemyAIController* Other = *It;
            if (!IsValid(Other) || Other == this ||
                Other->CurrentState != EEnemyAIState::Investigating ||
                FVector::DistSquared2D(Other->LastKnownLocation, LastKnownLocation) >
                FMath::Square(InvestigationSpreadRadius * 2.0f))
            {
                continue;
            }

            if (FVector::DistSquared2D(
                Projected.Location, Other->InvestigationTarget) < MinSeparationSquared)
            {
                bTooCloseToAnotherTarget = true;
                break;
            }
        }

        if (bTooCloseToAnotherTarget)
        {
            continue;
        }

        if (UNavigationPath* Path =
            UNavigationSystemV1::FindPathToLocationSynchronously(
                this, GetPawn()->GetActorLocation(), Projected.Location, GetPawn()))
        {
            if (Path->IsValid() && !Path->IsPartial())
            {
                InvestigationTarget = Projected.Location;
                return;
            }
        }
    }

    FNavLocation ProjectedLastSeen;
    if (NavSystem->ProjectPointToNavigation(
        LastKnownLocation, ProjectedLastSeen, FVector(120.0f, 120.0f, 200.0f)))
    {
        InvestigationTarget = ProjectedLastSeen.Location;
    }
}

void AEnemyAIController::StartInvestigation()
{
    StopMovement();

    if (!bHasLastKnownLocation)
    {
        StartReturningHome();
        return;
    }

    if (ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn()))
    {
        Enemy->SetRunning(true);
    }

    SetAIState(EEnemyAIState::Investigating);
    ChooseInvestigationTarget();
}

void AEnemyAIController::StartSearching()
{
    StopMovement();

    if (ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn()))
    {
        Enemy->SetRunning(false);
    }

    SetAIState(EEnemyAIState::Searching);
}

void AEnemyAIController::StartReturningHome()
{
    if (ShouldBigEnemyPatrol())
    {
        StartPatrolling();
        return;
    }
    StopMovement();

    AttackTrackingTime = 0.0f;
    bHasLastKnownLocation = false;

    SetAIState(EEnemyAIState::ReturningHome);

    if (ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn()))
    {
        Enemy->SetRunning(true);
        Enemy->SetAtHome(false);

        if (UCharacterMovementComponent* Movement =
            Enemy->GetCharacterMovement())
        {
            Movement->bOrientRotationToMovement = false;
        }
    }

}

void AEnemyAIController::FinishReturningHome()
{
    StopMovement();

    if (ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn()))
    {
        Enemy->SetRunning(false);
        Enemy->SetAtHome(true);

        Enemy->SetActorRotation(FRotator(0.0f, HomeRotation.Yaw, 0.0f));
        if (Enemy->IsA<ABig_Enemy>())
        {
            SetControlRotation(FRotator(0.0f, HomeRotation.Yaw, 0.0f));
            if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement())
            {
                Movement->StopMovementImmediately();
                // StopMovement alone does not prevent fresh animation root motion.
                // Only pause a grounded Big Enemy, and only after returning home.
                if (bStopBigEnemyRootMotionAtHome && !bHomeMovementPaused && Movement->IsMovingOnGround())
                {
                    PreviousHomeMovementMode = Movement->MovementMode;
                    PreviousHomeCustomMovementMode = Movement->CustomMovementMode;
                    Movement->DisableMovement();
                    bHomeMovementPaused = true;
                }
            }
        }

        if (bDrawReturnHomeDebug && GetWorld())
        {
            DrawDebugString(GetWorld(), Enemy->GetActorLocation() + FVector(0, 0, 100),
                TEXT("Home reached - Idle"), nullptr, FColor::Green, 2.0f, false);
        }
    }

    SetAIState(EEnemyAIState::Idle);
}

void AEnemyAIController::RestoreHomeMovement()
{
    if (!bHomeMovementPaused)
    {
        return;
    }

    if (ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn()))
    {
        if (!Enemy->IsDead())
        {
            if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement())
            {
                Movement->SetMovementMode(PreviousHomeMovementMode, PreviousHomeCustomMovementMode);
            }
        }
    }
    bHomeMovementPaused = false;
}

FVector AEnemyAIController::GetNavSteeringPoint(
    const FVector& GoalLocation,
    float DeltaTime)
{
    APawn* ControlledPawn = GetPawn();
    if (!ControlledPawn)
    {
        return GoalLocation;
    }

    NavigationRefreshRemaining -= DeltaTime;
    const bool bGoalChanged = FVector::DistSquared2D(
        CachedNavigationGoal, GoalLocation) > FMath::Square(100.0f);

    if (NavigationRefreshRemaining <= 0.0f || bGoalChanged)
    {
        NavigationRefreshRemaining = FMath::Max(0.1f, NavigationRefreshInterval);
        CachedNavigationGoal = GoalLocation;
        CachedNavigationPoint = GoalLocation;

        if (UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
            this, ControlledPawn->GetActorLocation(), GoalLocation, ControlledPawn))
        {
            if (Path->IsValid() && Path->PathPoints.Num() > 1)
            {
                const FVector PawnLocation = ControlledPawn->GetActorLocation();
                for (int32 Index = 1; Index < Path->PathPoints.Num(); ++Index)
                {
                    if (FVector::DistSquared2D(Path->PathPoints[Index], PawnLocation) >
                        FMath::Square(NextWaypointAcceptanceRadius))
                    {
                        CachedNavigationPoint = Path->PathPoints[Index];
                        break;
                    }
                }
            }
        }
    }

    return CachedNavigationPoint;
}


bool AEnemyAIController::ShouldBigEnemyPatrol() const
{
    return bBigEnemyPatrolEnabled && IsValid(GetPawn()) && GetPawn()->IsA<ABig_Enemy>();
}

void AEnemyAIController::StartPatrolling()
{
    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy || Enemy->IsDead() || !Enemy->CanMove() || !ShouldBigEnemyPatrol()) return;

    StopMovement();
    AttackTrackingTime = 0.0f;
    bHasLastKnownLocation = false;
    SetAIState(EEnemyAIState::Patrolling); // Restores movement if previously searching/at home.
    Enemy->SetAtHome(false);
    Enemy->SetRunning(false);
    PatrolPath.Reset();
    PatrolWaypointIndex = 0;
    PatrolPauseRemaining = 0.0f;
    PatrolStuckTime = 0.0f;
    PatrolDestination = Enemy->GetNavAgentLocation();
}

void AEnemyAIController::RememberPatrolDestination(const FVector& Destination)
{
    RecentPatrolDestinations.Add(Destination);
    if (RecentPatrolDestinations.Num() > 6)
    {
        RecentPatrolDestinations.RemoveAt(0);
    }
}

bool AEnemyAIController::ChoosePatrolRoute()
{
    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy || !GetWorld()) return false;
    UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!NavSystem) return false;

    ANavigationData* NavData = NavSystem->GetNavDataForProps(Enemy->GetNavAgentPropertiesRef());
    if (!NavData) return false;

    const FVector Feet = Enemy->GetNavAgentLocation();
    FNavLocation ProjectedStart;
    if (!NavSystem->ProjectPointToNavigation(Feet, ProjectedStart, FVector(100, 100, 200), NavData))
    {
        return false;
    }
    const float Radius = FMath::Max(100.0f, PatrolSearchRadius);
    const float Arrival = FMath::Max(25.0f, PatrolArrivalRadius);
    const float Preferred = FMath::Max(Arrival * 2.0f, PatrolPreferredMinDistance);
    float BestScore = -BIG_NUMBER;
    TArray<FVector> BestPath;
    for (int32 Attempt = 0; Attempt < 10; ++Attempt)
    {
        FNavLocation Candidate;
        if (!NavSystem->GetRandomReachablePointInRadius(ProjectedStart.Location, Radius, Candidate, NavData))
            continue;
        const float Distance = static_cast<float>(FVector::Dist(Feet, Candidate.Location));
        if (Distance <= Arrival * 1.5f) continue;

        UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
            this, ProjectedStart.Location, Candidate.Location, NavData);
        if (!Path || !Path->IsValid() || Path->IsPartial() || Path->PathPoints.Num() < 2)
            continue;
        // Prefer new areas, but accept a shorter route when confined to a small room.
        float NearestRecent = Radius;
        for (const FVector& Recent : RecentPatrolDestinations)
        {
            NearestRecent = FMath::Min(NearestRecent, static_cast<float>(FVector::Dist(Recent, Candidate.Location)));
        }
        const FVector FirstDirection = (Path->PathPoints[1] - Feet).GetSafeNormal2D();
        const float ClearancePenalty = UsesBigEnemyRecovery() && !HasRecoveryClearance(FirstDirection) ? 5.0f : 0.0f;
        const float Score = FMath::Min(Distance / Preferred, 1.0f) * 2.0f +
            FMath::Min(NearestRecent / Preferred, 1.0f) * 3.0f + FMath::FRandRange(0.0f, 0.5f)
            - FailedDirectionPenalty(Feet, Path->PathPoints[1]) - ClearancePenalty;
        if (Score > BestScore)
        {
            BestScore = Score;
            BestPath = Path->PathPoints;
        }
    }
    if (BestPath.Num() < 2) return false;
    PatrolPath = MoveTemp(BestPath);
    PatrolWaypointIndex = 1;
    PatrolDestination = PatrolPath.Last();
    PatrolProgressLocation = Feet;
    PatrolStuckTime = 0.0f;
    ResetMovementProgress();
    return true;
}

void AEnemyAIController::FinishPatrolLeg()
{
    ResetMovementProgress();
    if (PatrolPath.Num() > 0) RememberPatrolDestination(PatrolDestination);
    PatrolPath.Reset();
    PatrolWaypointIndex = 0;
    PatrolStuckTime = 0.0f;
    PatrolPauseRemaining = FMath::Max(0.0f, PatrolPauseDuration);
    if (ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn()))
    {
        Enemy->SetRunning(false);
        if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement())
            Movement->StopMovementImmediately();
    }
}

void AEnemyAIController::UpdatePatrol(float DeltaTime)
{
    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy || Enemy->IsDead() || !Enemy->CanMove()) return;
    if (!ShouldBigEnemyPatrol())
    {
        StartReturningHome();
        return;
    }
    if (PatrolPauseRemaining > 0.0f)
    {
        PatrolPauseRemaining = FMath::Max(0.0f, PatrolPauseRemaining - DeltaTime);
        Enemy->SetRunning(false);
        return;
    }
    if (!PatrolPath.IsValidIndex(PatrolWaypointIndex))
    {
        if (!ChoosePatrolRoute())
        {
            // No reachable path: wait and retry, never walk blindly through walls.
            Enemy->SetRunning(false);
            PatrolPauseRemaining = 1.0f;
            if (bDrawPatrolDebug && GetWorld())
                DrawDebugString(GetWorld(), Enemy->GetActorLocation() + FVector(0,0,100),
                    TEXT("Patrol: no reachable route"), nullptr, FColor::Red, 1.0f, false);
            return;
        }
    }
    const FVector Feet = Enemy->GetNavAgentLocation();
    while (PatrolPath.IsValidIndex(PatrolWaypointIndex))
    {
        const FVector& Point = PatrolPath[PatrolWaypointIndex];
        const bool bLast = PatrolWaypointIndex == PatrolPath.Num() - 1;
        const float Acceptance = bLast ? PatrolArrivalRadius : PatrolWaypointRadius;
        if (FVector::Dist2D(Feet, Point) > FMath::Max(10.0f, Acceptance) ||
            FMath::Abs(Feet.Z - Point.Z) > FMath::Max(25.0f, PatrolVerticalTolerance))
            break;
        ++PatrolWaypointIndex;
        ResetMovementProgress();
    }
    if (!PatrolPath.IsValidIndex(PatrolWaypointIndex))
    {
        FinishPatrolLeg();
        return;
    }

    const FVector Waypoint = PatrolPath[PatrolWaypointIndex];
    RotateTowards(Waypoint, DeltaTime);
    const FVector Direction = (Waypoint - Feet).GetSafeNormal2D();
    const float YawError = Direction.IsNearlyZero() ? 0.0f : FMath::Abs(FMath::FindDeltaAngleDegrees(
        Enemy->GetActorRotation().Yaw, Direction.Rotation().Yaw));
    // Turn in place before moving around tight corners; the run flag drives the WALK animation.
    const bool bFacingWaypoint = YawError <= FMath::Clamp(PatrolWalkFacingAngle, 1.0f, 90.0f);
    Enemy->SetRunning(bFacingWaypoint);

    if (UsesBigEnemyRecovery())
    {
        if (MonitorMovement(DeltaTime, Waypoint, PatrolStuckTimeout))
        {
            BeginMovementRecovery(Waypoint);
            return;
        }
    }
    // Retain the original patrol fallback if enhanced recovery is disabled.
    else if (FVector::DistSquared(Feet, PatrolProgressLocation) >= FMath::Square(20.0f))
    {
        PatrolProgressLocation = Feet;
        PatrolStuckTime = 0.0f;
    }
    else
    {
        PatrolStuckTime += DeltaTime;
    }
    if (!UsesBigEnemyRecovery() && PatrolStuckTime >= FMath::Max(0.5f, PatrolStuckTimeout))
    {
        if (bDrawPatrolDebug && GetWorld())
            DrawDebugString(GetWorld(), Enemy->GetActorLocation() + FVector(0,0,100),
                TEXT("Patrol blocked - choosing a new route"), nullptr, FColor::Red, 1.0f, false);
        FinishPatrolLeg();
        return;
    }

    if (bDrawPatrolDebug && GetWorld())
    {
        const FVector Lift(0,0,25);
        DrawDebugLine(GetWorld(), Feet + Lift, Waypoint + Lift, FColor::Cyan, false, 0.0f, 0, 4.0f);
        for (int32 Index = PatrolWaypointIndex; Index + 1 < PatrolPath.Num(); ++Index)
        {
            DrawDebugLine(GetWorld(), PatrolPath[Index] + Lift, PatrolPath[Index+1] + Lift,
                FColor::Green, false, 0.0f, 0, 3.0f);
        }
        DrawDebugSphere(GetWorld(), PatrolDestination + Lift, PatrolArrivalRadius, 16, FColor::Yellow, false, 0.0f, 0, 2.0f);
        DrawDebugString(GetWorld(), Enemy->GetActorLocation() + FVector(0,0,100),
            FString::Printf(TEXT("Patrol waypoint %d/%d"), PatrolWaypointIndex, PatrolPath.Num()-1),
            nullptr, FColor::Cyan, 0.0f, false);
    }
}


// Big Enemy only: recover using the existing root-motion walk and physical collision.
bool AEnemyAIController::UsesBigEnemyRecovery() const
{
    return bBigEnemyStuckRecovery && IsValid(GetPawn()) && GetPawn()->IsA<ABig_Enemy>();
}

void AEnemyAIController::ResetMovementProgress()
{
    bProgressInitialized = false;
    ProgressForward = 0.0f;
    NoProgressTime = 0.0f;
}

bool AEnemyAIController::MonitorMovement(float DeltaTime, const FVector& Goal, float Timeout)
{
    const ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy) return false;
    const FVector Feet = Enemy->GetNavAgentLocation();
    const FVector Direction = (Goal - Feet).GetSafeNormal2D();
    if (!bProgressInitialized)
    {
        bProgressInitialized = true;
        ProgressAnchor = ProgressLastLocation = Feet;
        ProgressDirection = Direction;
        return false;
    }
    // Count progress toward the intended direction, not just shuffling at a wall.
    ProgressForward += static_cast<float>(FVector::DotProduct(Feet - ProgressLastLocation, ProgressDirection));
    ProgressLastLocation = Feet;
    ProgressDirection = Direction;
    const float Required = FMath::Max(10.0f, RecoveryProgressDistance);
    if (ProgressForward >= Required && FVector::DistSquared2D(Feet, ProgressAnchor) >= FMath::Square(Required))
    {
        ProgressAnchor = Feet;
        ProgressForward = 0.0f;
        NoProgressTime = 0.0f;
    }
    else NoProgressTime += DeltaTime;
    // A deliberate turn gets a normal turn-time allowance but cannot wait forever.
    const float TurnAllowance = Enemy->IsRunning() ? 0.0f :
        FMath::Min(3.0f, 180.0f / FMath::Max(1.0f, ChaseTurnDegreesPerSecond));
    return NoProgressTime >= FMath::Max(0.5f, Timeout) + TurnAllowance;
}

void AEnemyAIController::RememberBlockedDirection(const FVector& Goal)
{
    const ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy || !GetWorld()) return;
    FBlockedRoute Route;
    Route.Location = Enemy->GetNavAgentLocation();
    Route.Direction = (Goal - Route.Location).GetSafeNormal2D();
    if (Route.Direction.IsNearlyZero()) Route.Direction = Enemy->GetActorForwardVector().GetSafeNormal2D();
    Route.ExpiresAt = GetWorld()->GetTimeSeconds() + FMath::Max(1.0f, RecoveryAvoidDuration);
    FailedRoutes.Add(Route);
    if (FailedRoutes.Num() > 12) FailedRoutes.RemoveAt(0);
}

float AEnemyAIController::FailedDirectionPenalty(const FVector& Start, const FVector& Next) const
{
    if (!UsesBigEnemyRecovery()) return 0.0f;
    const FVector Direction = (Next - Start).GetSafeNormal2D();
    float Penalty = 0.0f;
    for (const FBlockedRoute& Route : FailedRoutes)
    {
        if (FVector::DistSquared2D(Start, Route.Location) <= FMath::Square(250.0f) &&
            FMath::Abs(Start.Z - Route.Location.Z) <= 150.0f)
            Penalty = FMath::Max(Penalty, 8.0f * FMath::Max(0.0f, static_cast<float>(FVector::DotProduct(Direction, Route.Direction))));
    }
    return Penalty;
}

bool AEnemyAIController::HasRecoveryClearance(const FVector& Direction) const
{
    const ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy || !GetWorld() || Direction.IsNearlyZero()) return false;
    const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
    if (!Capsule) return false;
    // Short capsule sweep: catch props or walls not reflected in the baked navmesh.
    // Shrink slightly and raise the sweep to avoid normal floor contact.
    const float Radius = FMath::Max(1.0f, Capsule->GetScaledCapsuleRadius() - 3.0f);
    const float HalfHeight = FMath::Max(Radius, Capsule->GetScaledCapsuleHalfHeight() - 5.0f);
    const FVector Start = Capsule->GetComponentLocation() + FVector(0, 0, 6);
    const FVector End = Start + Direction.GetSafeNormal2D() * FMath::Clamp(Radius * 0.5f, 25.0f, 100.0f);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BigEnemyRecovery), false, Enemy);
    FHitResult Hit;
    if (!GetWorld()->SweepSingleByProfile(Hit, Start, End, FQuat::Identity,
        Capsule->GetCollisionProfileName(), FCollisionShape::MakeCapsule(Radius, HalfHeight), Params)) return true;
    // If already overlapping something, allow a collision-respecting attempt to
    // move OUT of the overlap, rather than rejecting every potential exit.
    return Hit.bStartPenetrating && FVector::DotProduct(Direction, Hit.Normal) > 0.25f;
}

void AEnemyAIController::BeginMovementRecovery(const FVector& BlockedGoal)
{
    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy || !UsesBigEnemyRecovery()) return;
    RememberBlockedDirection(BlockedGoal);
    Enemy->SetRunning(false);
    if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement()) Movement->StopMovementImmediately();
    NavigationRefreshRemaining = 0.0f;
    PatrolPath.Reset();
    PatrolWaypointIndex = 0;
    PatrolStuckTime = 0.0f;
    RecoveryPath.Reset();
    RecoveryWaypointIndex = 0;
    RecoveryElapsed = 0.0f;
    RecoveryWait = FMath::Max(0.1f, RecoveryRetryDelay);
    // Count recent local failures even after a previous escape route succeeded.
    int32 LocalFailures = 0;
    for (const FBlockedRoute& Route : FailedRoutes)
        if (FVector::DistSquared2D(Route.Location, Enemy->GetNavAgentLocation()) < FMath::Square(600.0f)) ++LocalFailures;
    RecoveryAttempts = FMath::Clamp(FMath::Max(RecoveryAttempts + 1, LocalFailures), 1, 6);
    bMovementRecoveryActive = true;
    ResetMovementProgress();
    if ((bDrawRecoveryDebug || bDrawPatrolDebug) && GetWorld())
        DrawDebugString(GetWorld(), Enemy->GetActorLocation() + FVector(0,0,120),
            FString::Printf(TEXT("Blocked: escape attempt %d"), RecoveryAttempts), nullptr, FColor::Red, 1.5f, false);
}

bool AEnemyAIController::ChooseRecoveryRoute()
{
    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy || !GetWorld()) return false;
    UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!Nav) return false;
    ANavigationData* NavData = Nav->GetNavDataForProps(Enemy->GetNavAgentPropertiesRef());
    if (!NavData) return false;
    const FVector Feet = Enemy->GetNavAgentLocation();
    FNavLocation Start;
    if (!Nav->ProjectPointToNavigation(Feet, Start, FVector(150,150,250), NavData)) return false;
    const float Radius = FMath::Max(100.0f, RecoverySearchRadius) * (1.0f + 0.3f * FMath::Min(RecoveryAttempts - 1, 4));
    const FVector Away = FailedRoutes.Num() > 0 ? -FailedRoutes.Last().Direction : -Enemy->GetActorForwardVector().GetSafeNormal2D();
    float BestScore = -BIG_NUMBER;
    TArray<FVector> BestPath;
    for (int32 Attempt = 0; Attempt < 16; ++Attempt)
    {
        FNavLocation Candidate;
        // Try retreat and side-step directions first, then random reachable points.
        if (Attempt < 6)
        {
            const float Angle = Attempt == 0 ? 0.0f : (Attempt % 2 == 0 ? 1.0f : -1.0f) * ((Attempt + 1) / 2) * 45.0f;
            const FVector Desired = Feet + Away.RotateAngleAxis(Angle, FVector::UpVector) * Radius * 0.55f;
            if (!Nav->ProjectPointToNavigation(Desired, Candidate, FVector(150,150,200), NavData)) continue;
        }
        else if (!Nav->GetRandomReachablePointInRadius(Start.Location, Radius, Candidate, NavData)) continue;
        if (FVector::DistSquared2D(Feet, Candidate.Location) < FMath::Square(180.0f)) continue;
        UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(this, Start.Location, Candidate.Location, NavData);
        if (!Path || !Path->IsValid() || Path->IsPartial() || Path->PathPoints.Num() < 2) continue;
        int32 FirstIndex = 1;
        while (FirstIndex < Path->PathPoints.Num() - 1 &&
            FVector::DistSquared2D(Feet, Path->PathPoints[FirstIndex]) < FMath::Square(40.0f)) ++FirstIndex;
        const FVector First = Path->PathPoints[FirstIndex];
        const FVector Direction = (First - Feet).GetSafeNormal2D();
        if (!HasRecoveryClearance(Direction)) continue;
        float PathLength = 0.0f;
        for (int32 Index = 1; Index < Path->PathPoints.Num(); ++Index)
            PathLength += static_cast<float>(FVector::Dist(Path->PathPoints[Index-1], Path->PathPoints[Index]));
        const float Score = 3.0f * static_cast<float>(FVector::DotProduct(Direction, Away))
            - FailedDirectionPenalty(Feet, First) - PathLength / 700.0f + FMath::FRandRange(0.0f, 0.25f);
        if (Score > BestScore)
        {
            BestScore = Score;
            BestPath = Path->PathPoints;
            BestPath.RemoveAt(0, FirstIndex);
        }
    }
    if (BestPath.IsEmpty()) return false;
    RecoveryPath = MoveTemp(BestPath);
    RecoveryWaypointIndex = 0;
    RecoveryElapsed = 0.0f;
    ResetMovementProgress();
    return true;
}

bool AEnemyAIController::UpdateMovementRecovery(float DeltaTime)
{
    if (!bMovementRecoveryActive) return false;
    ABase_Enemy* Enemy = Cast<ABase_Enemy>(GetPawn());
    if (!Enemy || Enemy->IsDead() || !UsesBigEnemyRecovery())
    {
        ClearMovementRecovery();
        return false;
    }
    if (RecoveryWait > 0.0f)
    {
        RecoveryWait -= DeltaTime;
        Enemy->SetRunning(false);
        return true;
    }
    if (!RecoveryPath.IsValidIndex(RecoveryWaypointIndex))
    {
        if (!ChooseRecoveryRoute())
        {
            Enemy->SetRunning(false);
            RecoveryAttempts = FMath::Min(RecoveryAttempts + 1, 6);
            // Fully wedged or no navmesh: keep collision intact, retry with a wider search.
            RecoveryWait = FMath::Max(0.25f, RecoveryRetryDelay) * FMath::Min(RecoveryAttempts, 3);
            if ((bDrawRecoveryDebug || bDrawPatrolDebug) && GetWorld())
                DrawDebugString(GetWorld(), Enemy->GetActorLocation() + FVector(0,0,120),
                    TEXT("Recovery: no clear exit; retrying"), nullptr, FColor::Red, RecoveryWait, false);
            return true;
        }
    }
    const FVector Feet = Enemy->GetNavAgentLocation();
    while (RecoveryPath.IsValidIndex(RecoveryWaypointIndex))
    {
        const FVector Point = RecoveryPath[RecoveryWaypointIndex];
        if (FVector::Dist2D(Feet, Point) > 75.0f || FMath::Abs(Feet.Z - Point.Z) > PatrolVerticalTolerance) break;
        ++RecoveryWaypointIndex;
        ResetMovementProgress();
    }
    if (!RecoveryPath.IsValidIndex(RecoveryWaypointIndex))
    {
        Enemy->SetRunning(false);
        ClearMovementRecovery();
        NavigationRefreshRemaining = 0.0f;
        // Keep the same AI state: chase resumes, investigate continues, patrol repaths.
        return true;
    }
    const FVector Point = RecoveryPath[RecoveryWaypointIndex];
    RotateTowards(Point, DeltaTime);
    const FVector Direction = (Point - Feet).GetSafeNormal2D();
    const float YawError = Direction.IsNearlyZero() ? 0.0f : FMath::Abs(FMath::FindDeltaAngleDegrees(
        Enemy->GetActorRotation().Yaw, Direction.Rotation().Yaw));
    Enemy->SetRunning(YawError <= FMath::Clamp(PatrolWalkFacingAngle, 1.0f, 90.0f));
    RecoveryElapsed += DeltaTime;
    if (MonitorMovement(DeltaTime, Point, BigEnemyStuckTimeout) || RecoveryElapsed >= FMath::Max(1.0f, RecoveryRouteTimeout))
    {
        BeginMovementRecovery(Point);
        return true;
    }
    if ((bDrawRecoveryDebug || bDrawPatrolDebug) && GetWorld())
    {
        const FVector Lift(0,0,30);
        DrawDebugLine(GetWorld(), Feet + Lift, Point + Lift, FColor::Magenta, false, 0.0f, 0, 5.0f);
        for (int32 Index = RecoveryWaypointIndex; Index + 1 < RecoveryPath.Num(); ++Index)
            DrawDebugLine(GetWorld(), RecoveryPath[Index]+Lift, RecoveryPath[Index+1]+Lift, FColor::Magenta, false, 0.0f, 0, 3.0f);
        for (const FBlockedRoute& Route : FailedRoutes)
            DrawDebugLine(GetWorld(), Route.Location+Lift, Route.Location+Lift+Route.Direction*180.0f, FColor::Red, false, 0.0f, 0, 3.0f);
    }
    return true;
}

void AEnemyAIController::ClearMovementRecovery()
{
    bMovementRecoveryActive = false;
    RecoveryPath.Reset();
    RecoveryWaypointIndex = 0;
    RecoveryAttempts = 0;
    RecoveryWait = 0.0f;
    RecoveryElapsed = 0.0f;
    ResetMovementProgress();
}
