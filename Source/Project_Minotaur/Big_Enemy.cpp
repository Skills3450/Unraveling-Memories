#include "Big_Enemy.h"
#include "DrawDebugHelpers.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Controller.h"
#include "EnemyAIController.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

ABig_Enemy::ABig_Enemy()
{
    PrimaryActorTick.bCanEverTick = true;
    MaxHealth = 500.0f;
    MoveSpeed = 40.0f;
    ChaseSpeed = 110.0f;
    AttackRange = 460.0f;
    WakeDelay = 0.0f;
    WakeDistance = 900.0f;
}

void ABig_Enemy::BeginPlay()
{
    Super::BeginPlay();
    ResetAttackPressure();
}

void ABig_Enemy::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (IsDead()) return;
    ChargeCooldownRemaining = FMath::Max(0.f, ChargeCooldownRemaining - DeltaTime);
    const bool bWasBusy = IsPerformingAttack();
    if (IsChargeAttacking()) UpdateCharge(DeltaTime);
    else UpdateCombat(DeltaTime);
    UpdateRoar(DeltaTime);
    if (bDrawAllAttackHitboxes && bPreviewAllAttackHitboxes) DrawDebugPreview();

    // One decision path for melee, charge and roar, independent of AI tick rate.
    TargetRequestRemaining = FMath::Max(0.f, TargetRequestRemaining - DeltaTime);
    if (!bWasBusy || IsPerformingAttack()) UpdateAttackSelection(DeltaTime);
}

void ABig_Enemy::TryAttack(ACharacter* Target)
{
    // Shared controller can request a target every frame. It must not roll RNG.
    if (!IsDead() && IsValid(Target))
    {
        RequestedAttackTarget = Target;
        TargetRequestRemaining = 0.5f;
    }
}

void ABig_Enemy::ResetAttackPressure()
{
    AttackPressure = FMath::Clamp(StartingAttackPressure, 0.f, 1.f);
    DecisionTimeRemaining = FMath::Max(0.05f, AttackDecisionInterval);
}

float ABig_Enemy::GetSecondsSinceAttack(EBigEnemyAttackChoice Choice) const
{
    const int32 Index = static_cast<int32>(Choice);
    return Index > 0 && Index < static_cast<int32>(UE_ARRAY_COUNT(AttackAges)) ? AttackAges[Index] : 0.f;
}

float ABig_Enemy::GetAttackWeight(EBigEnemyAttackChoice Choice) const
{
    float BaseWeight = 0.f;
    switch (Choice)
    {
    case EBigEnemyAttackChoice::SingleSweep: BaseWeight = SingleSweepWeight; break;
    case EBigEnemyAttackChoice::TripleCombo: BaseWeight = ComboWeight; break;
    case EBigEnemyAttackChoice::StandaloneSlam: BaseWeight = SlamWeight; break;
    case EBigEnemyAttackChoice::Charge: BaseWeight = bEnableCharge ? ChargeWeight : 0.f; break;
    case EBigEnemyAttackChoice::Roar: BaseWeight = bEnableWeightedRoar ? RoarWeight : 0.f; break;
    default: break;
    }
    const float Multiplier = FMath::Min(FMath::Max(1.f, MaxNeglectMultiplier),
        1.f + GetSecondsSinceAttack(Choice) * FMath::Max(0.f, NeglectBonusPerSecond));
    return FMath::Max(0.f, BaseWeight) * Multiplier;
}

void ABig_Enemy::FinishSelectedAttack()
{
    const int32 Index = static_cast<int32>(ActiveAttackChoice);
    if (Index > 0 && Index < static_cast<int32>(UE_ARRAY_COUNT(AttackAges))) AttackAges[Index] = 0.f;
    ActiveAttackChoice = EBigEnemyAttackChoice::None;
    ResetAttackPressure();
}

void ABig_Enemy::UpdateAttackSelection(float DeltaTime)
{
    if (IsDead() || IsWakingUp()) return;
    ACharacter* Target = TargetRequestRemaining > 0.f ? RequestedAttackTarget.Get() : nullptr;
    if (!IsValid(Target)) Target = UGameplayStatics::GetPlayerCharacter(this, 0);
    AController* OwnerController = GetController();
    const bool bBusy = IsPerformingAttack();
    const AEnemyAIController* EnemyAI = Cast<AEnemyAIController>(OwnerController);
    const bool bPatrolling = EnemyAI && (EnemyAI->IsPatrolling() || EnemyAI->IsRecoveringMovement());
    const bool bEngaged = !bPatrolling && !IsAtHome() && IsValid(Target) && OwnerController && OwnerController->LineOfSightTo(Target);
    if (!bEngaged && !bBusy)
    {
        // No attack pressure buildup while patrolling or after losing the target.
        ResetAttackPressure();
        return;
    }

    // Neglected attacks gain weight even during another attack or cooldown.
    // The active choice's age stays at zero until its entire sequence finishes.
    // Keep the actual elapsed combat age; only the weight multiplier is capped.
    constexpr float AgeCap = 86400.f;
    for (int32 Index = 1; Index < static_cast<int32>(UE_ARRAY_COUNT(AttackAges)); ++Index)
    {
        if (Index != static_cast<int32>(ActiveAttackChoice))
            AttackAges[Index] = FMath::Min(AgeCap, AttackAges[Index] + DeltaTime);
    }
    if (bBusy || !bEngaged || !CanMove() || !IsAttackReady() ||
        AttackState != EBigEnemyAttackState::Ready) return;

    // Pressure rises while free to attack, even if still approaching the target.
    AttackPressure = FMath::Clamp(AttackPressure + FMath::Max(0.f, AttackPressurePerSecond) * DeltaTime, 0.f, 1.f);
    DecisionTimeRemaining -= DeltaTime;
    if (DecisionTimeRemaining > 0.f) return;
    DecisionTimeRemaining = FMath::Max(0.05f, AttackDecisionInterval);

    struct FAttackCandidate { EBigEnemyAttackChoice Choice; float Weight; };
    TArray<FAttackCandidate, TInlineAllocator<5>> Candidates;
    float TotalWeight = 0.f;
    const auto AddCandidate = [&](EBigEnemyAttackChoice Choice, bool bEligible)
    {
        if (!bEligible) return;
        const float Weight = GetAttackWeight(Choice);
        if (Weight <= 0.f) return;
        Candidates.Add(FAttackCandidate{Choice, Weight});
        TotalWeight += Weight;
    };
    const FVector Offset = Target->GetActorLocation() - GetActorLocation();
    const float Distance = static_cast<float>(Offset.Size2D());
    const bool bMeleeHeight = FMath::Abs(Offset.Z) <= AttackHeightTolerance;
    AddCandidate(EBigEnemyAttackChoice::SingleSweep, bMeleeHeight && Distance <= SweepRange);
    AddCandidate(EBigEnemyAttackChoice::TripleCombo, bMeleeHeight && Distance <= SweepRange);
    AddCandidate(EBigEnemyAttackChoice::StandaloneSlam, bMeleeHeight && Distance <= SlamRange);
    AddCandidate(EBigEnemyAttackChoice::Charge, CanStartCharge(Target));
    AddCandidate(EBigEnemyAttackChoice::Roar, RoarCooldownRemaining <= 0.f && Distance <= RoarRadius);

    if (bDrawAttackSelectionDebug && GetWorld())
    {
        FString DebugText = FString::Printf(TEXT("Attack pressure: %.0f%%"), AttackPressure * 100.f);
        for (const FAttackCandidate& Candidate : Candidates)
        {
            const TCHAR* Name = TEXT("?");
            switch (Candidate.Choice)
            {
            case EBigEnemyAttackChoice::SingleSweep: Name = TEXT("Left"); break;
            case EBigEnemyAttackChoice::TripleCombo: Name = TEXT("Combo"); break;
            case EBigEnemyAttackChoice::StandaloneSlam: Name = TEXT("Slam"); break;
            case EBigEnemyAttackChoice::Charge: Name = TEXT("Charge"); break;
            case EBigEnemyAttackChoice::Roar: Name = TEXT("Roar"); break;
            default: break;
            }
            DebugText += FString::Printf(TEXT("\n%s: %.0f%% | weight %.1f | age %.1fs"),
                Name, 100.f * Candidate.Weight / TotalWeight, Candidate.Weight, GetSecondsSinceAttack(Candidate.Choice));
        }
        if (Candidates.Num() == 0) DebugText += TEXT("\nNo eligible attacks");
        DrawDebugString(GetWorld(), FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 65.f),
            DebugText, this, FColor::White, DecisionTimeRemaining, false);
    }

    if (Candidates.Num() == 0 || AttackPressure <= 0.f ||
        (AttackPressure < 1.f && FMath::FRand() >= AttackPressure)) return;

    float Roll = FMath::FRand() * TotalWeight;
    EBigEnemyAttackChoice Choice = Candidates.Last().Choice;
    for (const FAttackCandidate& Candidate : Candidates)
    {
        Roll -= Candidate.Weight;
        if (Roll < 0.f) { Choice = Candidate.Choice; break; }
    }
    ActiveAttackChoice = Choice;
    LastSelectedAttack = Choice;
    AttackAges[static_cast<int32>(Choice)] = 0.f;
    ResetAttackPressure();
    switch (Choice)
    {
    case EBigEnemyAttackChoice::SingleSweep: BeginMove(EBigEnemyMove::LeftSweep, Target); break;
    case EBigEnemyAttackChoice::TripleCombo: BeginMove(EBigEnemyMove::LeftSweep, Target, false, true); break;
    case EBigEnemyAttackChoice::StandaloneSlam: BeginMove(EBigEnemyMove::ConeSlam, Target); break;
    case EBigEnemyAttackChoice::Charge: BeginMove(EBigEnemyMove::Charge, Target); break;
    case EBigEnemyAttackChoice::Roar: StartRoar(); break;
    default: FinishSelectedAttack(); break;
    }
}

void ABig_Enemy::BeginMove(EBigEnemyMove Move, ACharacter* Target, bool bComboContinuation, bool bStartCombo)
{
    if (IsDead() || !IsValid(Target))
    {
        return;
    }

    CombatTarget = Target;
    CurrentMove = Move;
    bIsSlamming = Move == EBigEnemyMove::ConeSlam;
    bIsSwiping = Move == EBigEnemyMove::LeftSweep || Move == EBigEnemyMove::RightSweep;
    AttackState = EBigEnemyAttackState::WindingUp;
    SetAttackState(true);
    SetCanMove(false);
    if (UCharacterMovementComponent* Movement = GetCharacterMovement())
    {
        Movement->StopMovementImmediately();
    }

    // Lock the facing at attack start: the player can dodge out of the threatened area.
    if (!bComboContinuation)
    {
        bComboSlamActive = false;
        LockedAttackForward = Target->GetActorLocation() - GetActorLocation();
        LockedAttackForward.Z = 0.0f;
        LockedAttackForward = LockedAttackForward.GetSafeNormal();
        if (LockedAttackForward.IsNearlyZero())
        {
            LockedAttackForward = GetActorForwardVector().GetSafeNormal2D();
        }
        SetActorRotation(LockedAttackForward.Rotation());
        bQueueRightSweep = Move == EBigEnemyMove::LeftSweep && bStartCombo;
    }

    if (Move == EBigEnemyMove::Charge)
    {
        if (AController* OwnerController = GetController())
            OwnerController->SetControlRotation(LockedAttackForward.Rotation());
        SetRunning(false);
        bChargeHit = false;
        ChargeBlockedTime = 0.f;
        ChargeTravelled = 0.f;
        ChargeElapsed = 0.f;
        ChargeTravelGoal = 0.f;
        StateTimeRemaining = FMath::Max(0.01f, ChargeWindup);
        BP_ChargeWindupStarted();
    }
    else if (Move == EBigEnemyMove::ConeSlam)
    {
        bSlamShockwavePending = false;
        SlamShockwaveTimeRemaining = 0.f;
        StateTimeRemaining = FMath::Max(0.01f,
            (bComboSlamActive && bUseSeparateComboSlamWindup) ? ComboSlamWindup : SlamWindup);
        BP_SlamStarted();
    }
    else
    {
        StateTimeRemaining = FMath::Max(0.01f, bComboContinuation ? ComboWindup : SweepWindup);
        BP_SweepStarted(Move == EBigEnemyMove::LeftSweep);
    }
}

void ABig_Enemy::UpdateCombat(float DeltaTime)
{
    if (IsDead() || AttackState == EBigEnemyAttackState::Ready)
    {
        return;
    }

    StateTimeRemaining -= DeltaTime;
    if (AttackState == EBigEnemyAttackState::WindingUp)
    {
        const bool bDebug = CurrentMove == EBigEnemyMove::ConeSlam ? bDrawSlamDebug : bDrawSweepDebug;
        if (bDrawAllAttackHitboxes && bDebug)
        {
            DrawAttackArea(CurrentMove, FColor::Yellow, 0.0f);
            if (CurrentMove == EBigEnemyMove::ConeSlam)
                DrawAttackArea(EBigEnemyMove::SlamContact, FColor::Yellow, 0.f);
        }
        if (StateTimeRemaining <= 0.0f)
        {
            ExecuteImpact();
            if (IsDead()) return;
            AttackState = EBigEnemyAttackState::Recovering;
            StateTimeRemaining = FMath::Max(0.01f,
                CurrentMove == EBigEnemyMove::ConeSlam ? SlamRecovery : SweepRecovery);
            // Never leave recovery before the delayed damage has fired.
            if (bSlamShockwavePending)
                StateTimeRemaining = FMath::Max(StateTimeRemaining, SlamShockwaveTimeRemaining);
        }
        return;
    }

    if (AttackState == EBigEnemyAttackState::Recovering)
    {
        if (CurrentMove == EBigEnemyMove::ConeSlam && bSlamShockwavePending)
        {
            SlamShockwaveTimeRemaining -= DeltaTime;
            if (SlamShockwaveTimeRemaining <= 0.f)
            {
                bSlamShockwavePending = false;
                SlamShockwaveTimeRemaining = 0.f;
                ExecuteSlamShockwave();
                if (IsDead()) return;
            }
            else if (bDrawAllAttackHitboxes && bDrawSlamDebug)
            {
                DrawAttackArea(EBigEnemyMove::ConeSlam, FColor::Yellow, 0.f);
            }
        }
        if (!bSlamShockwavePending && StateTimeRemaining <= 0.0f)
        {
            CompleteRecovery();
        }
        return;
    }

    if (AttackState == EBigEnemyAttackState::Cooldown && StateTimeRemaining <= 0.0f)
    {
        AttackState = EBigEnemyAttackState::Ready;
        CurrentMove = EBigEnemyMove::None;
        StateTimeRemaining = 0.0f;
    }
}

bool ABig_Enemy::IsTargetInAttackArea(EBigEnemyMove Move, ACharacter* Target) const
{
    if (!IsValid(Target))
    {
        return false;
    }
    const FVector Offset = Target->GetActorLocation() - GetActorLocation();
    if (FMath::Abs(Offset.Z) > AttackHeightTolerance)
    {
        return false;
    }
    const FVector FlatOffset(Offset.X, Offset.Y, 0.0f);
    const float Distance = FlatOffset.Size();
    const float Range = Move == EBigEnemyMove::ConeSlam ? SlamRange :
        (Move == EBigEnemyMove::SlamContact ? SlamContactRange : SweepRange);
    if (Distance > Range)
    {
        return false;
    }
    if (Distance < KINDA_SMALL_NUMBER)
    {
        return true;
    }

    const FVector Forward = LockedAttackForward.GetSafeNormal2D();
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal2D();
    const FVector Direction = FlatOffset / Distance;
    const float Angle = FMath::RadiansToDegrees(FMath::Atan2(
        FVector::DotProduct(Direction, Right), FVector::DotProduct(Direction, Forward)));

    if (Move == EBigEnemyMove::ConeSlam)
    {
        return FMath::Abs(Angle) <= SlamHalfAngleDegrees;
    }
    if (Move == EBigEnemyMove::SlamContact)
    {
        return FMath::Abs(Angle) <= SlamContactHalfAngleDegrees;
    }
    if (Move == EBigEnemyMove::LeftSweep)
    {
        return Angle >= -SweepSideAngleDegrees && Angle <= SweepAcrossCenterDegrees;
    }
    if (Move == EBigEnemyMove::RightSweep)
    {
        return Angle >= -SweepAcrossCenterDegrees && Angle <= SweepSideAngleDegrees;
    }
    return false;
}

void ABig_Enemy::ExecuteImpact()
{
    if (IsDead()) return;

    if (CurrentMove == EBigEnemyMove::ConeSlam)
    {
        // First hit: short, centered physical smash. Independently test player position.
        bSlamShockwavePending = true;
        SlamShockwaveTimeRemaining = FMath::Max(0.01f, SlamShockwaveDelay);
        if (bDrawAllAttackHitboxes && bDrawSlamDebug)
            DrawAttackArea(EBigEnemyMove::SlamContact, FColor::Red, DebugImpactDuration);
        if (IsTargetInAttackArea(EBigEnemyMove::SlamContact, CombatTarget.Get()))
            UGameplayStatics::ApplyDamage(CombatTarget.Get(), SlamContactDamage, GetController(), this,
                UDamageType::StaticClass());
        if (!IsDead()) BP_SlamContactImpact();
        return;
    }

    if (bDrawAllAttackHitboxes && bDrawSweepDebug)
        DrawAttackArea(CurrentMove, FColor::Red, DebugImpactDuration);
    if (IsTargetInAttackArea(CurrentMove, CombatTarget.Get()))
        UGameplayStatics::ApplyDamage(CombatTarget.Get(), SweepDamage, GetController(), this,
            UDamageType::StaticClass());
    if (!IsDead()) BP_SweepImpact(CurrentMove == EBigEnemyMove::LeftSweep);
}

void ABig_Enemy::ExecuteSlamShockwave()
{
    if (IsDead() || CurrentMove != EBigEnemyMove::ConeSlam) return;
    // Second hit: larger forward cone, even if the first hit already dealt damage.
    if (bDrawAllAttackHitboxes && bDrawSlamDebug)
        DrawAttackArea(EBigEnemyMove::ConeSlam, FColor::Red, DebugImpactDuration);
    if (IsTargetInAttackArea(EBigEnemyMove::ConeSlam, CombatTarget.Get()))
        UGameplayStatics::ApplyDamage(CombatTarget.Get(), SlamDamage, GetController(), this,
            UDamageType::StaticClass());
    if (!IsDead()) BP_SlamImpact(); // Existing Niagara event stays on shockwave.
}

void ABig_Enemy::CompleteRecovery()
{
    if (CurrentMove == EBigEnemyMove::LeftSweep && bQueueRightSweep && IsValid(CombatTarget))
    {
        bQueueRightSweep = false;
        BP_SweepComboStarted();
        BeginMove(EBigEnemyMove::RightSweep, CombatTarget.Get(), true);
        return;
    }
    if (CurrentMove == EBigEnemyMove::RightSweep && bEnableComboSlam && IsValid(CombatTarget))
    {
        bComboSlamActive = true;
        // Keep the locked direction and attack lock through the entire combo.
        BeginMove(EBigEnemyMove::ConeSlam, CombatTarget.Get(), true);
        return;
    }
    BeginCooldown();
}

void ABig_Enemy::BeginCooldown()
{
    FinishSelectedAttack();
    const bool bWasSlam = CurrentMove == EBigEnemyMove::ConeSlam;
    StateTimeRemaining = FMath::Max(0.01f, bWasSlam ? SlamCooldown : SweepCooldown);
    AttackState = EBigEnemyAttackState::Cooldown;
    CurrentMove = EBigEnemyMove::None;
    CombatTarget = nullptr;
    bQueueRightSweep = false;
    bComboSlamActive = false;
    bSlamShockwavePending = false;
    SlamShockwaveTimeRemaining = 0.f;
    bIsSlamming = false;
    bIsSwiping = false;
    SetAttackState(false);
    if (!IsDead())
    {
        SetCanMove(true);
    }
}

void ABig_Enemy::DrawAttackArea(EBigEnemyMove Move, FColor Color, float Duration, bool bPreview) const
{
    UWorld* World = GetWorld();
    if (!World || (Move != EBigEnemyMove::ConeSlam && Move != EBigEnemyMove::SlamContact &&
        Move != EBigEnemyMove::LeftSweep && Move != EBigEnemyMove::RightSweep)) return;
    const float Range = Move == EBigEnemyMove::ConeSlam ? SlamRange :
        (Move == EBigEnemyMove::SlamContact ? SlamContactRange : SweepRange);
    float MinAngle = -SlamHalfAngleDegrees;
    float MaxAngle = SlamHalfAngleDegrees;
    if (Move == EBigEnemyMove::SlamContact) { MinAngle = -SlamContactHalfAngleDegrees; MaxAngle = SlamContactHalfAngleDegrees; }
    if (Move == EBigEnemyMove::LeftSweep) { MinAngle = -SweepSideAngleDegrees; MaxAngle = SweepAcrossCenterDegrees; }
    else if (Move == EBigEnemyMove::RightSweep) { MinAngle = -SweepAcrossCenterDegrees; MaxAngle = SweepSideAngleDegrees; }
    const FVector Center = GetActorLocation();
    const FVector Forward = bPreview ? GetActorForwardVector().GetSafeNormal2D() : LockedAttackForward.GetSafeNormal2D();
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal2D();
    const FVector Height(0.f, 0.f, AttackHeightTolerance);
    const int32 Segments = 32;
    FVector Previous = FVector::ZeroVector;
    // Extruded sector: range, angle and height match IsTargetInAttackArea.
    for (int32 Index = 0; Index <= Segments; ++Index)
    {
        const float Angle = FMath::DegreesToRadians(FMath::Lerp(MinAngle, MaxAngle, float(Index) / Segments));
        const FVector Point = Center + Range * (FMath::Cos(Angle) * Forward + FMath::Sin(Angle) * Right);
        if (Index > 0)
        {
            DrawDebugLine(World, Previous + Height, Point + Height, Color, false, Duration, 0, 1.5f);
            DrawDebugLine(World, Previous - Height, Point - Height, Color, false, Duration, 0, 1.5f);
            DrawDebugLine(World, Previous, Point, Color, false, Duration, 0, 1.f);
        }
        if (Index == 0 || Index == Segments)
        {
            DrawDebugLine(World, Center + Height, Point + Height, Color, false, Duration, 0, 1.5f);
            DrawDebugLine(World, Center - Height, Point - Height, Color, false, Duration, 0, 1.5f);
            DrawDebugLine(World, Center, Point, Color, false, Duration, 0, 1.f);
        }
        if (Index % 8 == 0) DrawDebugLine(World, Point - Height, Point + Height, Color, false, Duration, 0, 1.5f);
        Previous = Point;
    }
    DrawDebugLine(World, Center - Height, Center + Height, Color, false, Duration, 0, 1.5f);
}

void ABig_Enemy::DrawChargeArea(FVector From, FVector To, ACharacter* Target, FColor Color, float Duration) const
{
    UWorld* World = GetWorld();
    const UCapsuleComponent* OwnCapsule = GetCapsuleComponent();
    const UCapsuleComponent* TargetCapsule = IsValid(Target) ? Target->GetCapsuleComponent() : nullptr;
    if (!World || !OwnCapsule) return;
    // This is the target-center contact envelope, not an additional collision component.
    const float Radius = OwnCapsule->GetScaledCapsuleRadius() + (TargetCapsule ? TargetCapsule->GetScaledCapsuleRadius() : 0.f) + FMath::Max(0.f, ChargeContactPadding);
    const float HalfHeight = OwnCapsule->GetScaledCapsuleHalfHeight() + (TargetCapsule ? TargetCapsule->GetScaledCapsuleHalfHeight() : 0.f);
    From.Z = To.Z; // TryChargeHit compares target height to the current location.
    const FVector ZOffset(0.f, 0.f, HalfHeight);
    DrawDebugCylinder(World, From - ZOffset, From + ZOffset, Radius, 32, Color, false, Duration, 0, 1.5f);
    DrawDebugCylinder(World, To - ZOffset, To + ZOffset, Radius, 32, Color, false, Duration, 0, 1.5f);
    const FVector Side = FVector::CrossProduct(FVector::UpVector, (To - From).GetSafeNormal2D()) * Radius;
    for (int32 Sign = -1; Sign <= 1; Sign += 2)
    {
        DrawDebugLine(World, From + Side * Sign + ZOffset, To + Side * Sign + ZOffset, Color, false, Duration, 0, 1.5f);
        DrawDebugLine(World, From + Side * Sign - ZOffset, To + Side * Sign - ZOffset, Color, false, Duration, 0, 1.5f);
    }
    DrawDebugLine(World, From, To, Color, false, Duration, 0, 2.f);
}

void ABig_Enemy::DrawRoarArea(FColor Color, float Duration) const
{
    UWorld* World = GetWorld();
    if (!World) return;
    const FVector Center = GetActorLocation();
    FVector Previous = Center + FVector(RoarRadius, 0.f, 0.f);
    for (int32 Index = 1; Index <= 48; ++Index)
    {
        const float Angle = 2.f * PI * Index / 48.f;
        const FVector Point = Center + FVector(RoarRadius * FMath::Cos(Angle), RoarRadius * FMath::Sin(Angle), 0.f);
        DrawDebugLine(World, Previous, Point, Color, false, Duration, 0, 1.5f);
        Previous = Point;
    }
}

void ABig_Enemy::DrawDebugPreview() const
{
    if (bDrawSlamDebug)
    {
        DrawAttackArea(EBigEnemyMove::ConeSlam, FColor::Orange, 0.f, true);
        DrawAttackArea(EBigEnemyMove::SlamContact, FColor::White, 0.f, true);
    }
    if (bDrawSweepDebug)
    {
        DrawAttackArea(EBigEnemyMove::LeftSweep, FColor::Cyan, 0.f, true);
        DrawAttackArea(EBigEnemyMove::RightSweep, FColor::Magenta, 0.f, true);
    }
    if (bDrawChargeDebug && bEnableCharge && !IsChargeAttacking())
    {
        const FVector Here = GetActorLocation();
        DrawChargeArea(Here, Here, UGameplayStatics::GetPlayerCharacter(this, 0), FColor::Green, 0.f);
    }
    if (bDrawRoarDebug) DrawRoarArea(FColor::Blue, 0.f);
}

bool ABig_Enemy::CanStartCharge(ACharacter* Target) const
{
    if (!bEnableCharge || ChargeCooldownRemaining > 0.f || !IsValid(Target) ||
        !GetController() || !GetController()->LineOfSightTo(Target)) return false;
    const FVector Offset = Target->GetActorLocation() - GetActorLocation();
    const float Distance = Offset.Size2D();
    return FMath::Abs(Offset.Z) <= AttackHeightTolerance &&
        Distance >= FMath::Max(ChargeMinRange, FMath::Max(SlamRange, SweepRange)) && Distance <= ChargeMaxRange;
}

void ABig_Enemy::UpdateCharge(float DeltaTime)
{
    if (IsDead() || !IsChargeAttacking()) return;
    StateTimeRemaining -= DeltaTime;
    if (IsChargeWindingUp())
    {
        if (bDrawAllAttackHitboxes && bDrawChargeDebug)
        {
            const FVector Here = GetActorLocation();
            DrawChargeArea(Here, Here, CombatTarget.Get(), FColor::Yellow, 0.f);
        }
        if (!IsValid(CombatTarget)) { BeginChargeRecovery(TEXT("Target lost during windup")); return; }
        if (StateTimeRemaining <= 0.f)
        {
            // Aim at the latest target position before starting the run.
            ChargeStartLocation = GetActorLocation();
            const FVector Offset = CombatTarget->GetActorLocation() - ChargeStartLocation;
            const FVector NewForward = Offset.GetSafeNormal2D();
            if (!NewForward.IsNearlyZero()) LockedAttackForward = NewForward;
            SetActorRotation(LockedAttackForward.Rotation());
            if (AController* OwnerController = GetController())
                OwnerController->SetControlRotation(LockedAttackForward.Rotation());
            // A steering charge follows a moving target, so use the full travel budget.
            // A straight charge retains the original destination + overshoot limit.
            ChargeTravelGoal = ChargeTurnSpeed > 0.f ? FMath::Max(1.f, ChargeMaxTravel) :
                FMath::Clamp(static_cast<float>(Offset.Size2D()) +
                    FMath::Max(0.f, ChargeOvershoot), 1.f, FMath::Max(1.f, ChargeMaxTravel));
            AttackState = EBigEnemyAttackState::Charging;
            StateTimeRemaining = FMath::Max(0.05f, ChargeDuration);
            ChargePreviousLocation = ChargeStartLocation;
            ChargeBlockedTime = 0.f;
            ChargeTravelled = 0.f;
            ChargeElapsed = 0.f;
            if (bDrawAllAttackHitboxes && bDrawChargeDebug && GetWorld())
            {
                if (ChargeTurnSpeed <= 0.f)
                    DrawDebugLine(GetWorld(), ChargeStartLocation,
                        ChargeStartLocation + LockedAttackForward * ChargeTravelGoal,
                        FColor::Green, false, StateTimeRemaining, 0, 3.f);
                UE_LOG(LogTemp, Display, TEXT("%s charge start: target %.0f UU, travel goal %.0f UU, timeout %.2fs"),
                    *GetName(), Offset.Size2D(), ChargeTravelGoal, StateTimeRemaining);
            }
            BP_ChargeStarted();
        }
        return;
    }
    if (IsCharging())
    {
        const FVector Here = GetActorLocation();
        const double Progress = FVector::DotProduct(Here - ChargePreviousLocation, LockedAttackForward);
        ChargeElapsed += DeltaTime;
        // Accumulate forward progress along the curved path, using the heading
        // that was active during the last movement step (before steering below).
        // Backward movement and stationary turning do not consume travel budget.
        ChargeTravelled += static_cast<float>(FMath::Max(0.0, Progress));
        // Root motion is the only source of forward movement. Sample the capsule's
        // actual travel; do not use AddActorWorldOffset or MoveTo for the charge.
        if (bDrawAllAttackHitboxes && bDrawChargeDebug)
            DrawChargeArea(ChargePreviousLocation, Here, CombatTarget.Get(), FColor::Green, 0.f);
        if (TryChargeHit())
        {
            if (bDrawAllAttackHitboxes && bDrawChargeDebug)
                DrawChargeArea(ChargePreviousLocation, Here, CombatTarget.Get(), FColor::Red, DebugImpactDuration);
            if (!IsDead()) BeginChargeRecovery(TEXT("Player hit"));
            return;
        }
        ChargePreviousLocation = Here;
        // Ignore initial blend-in / first root-motion frames when detecting obstacles.
        if (ChargeElapsed <= FMath::Max(0.f, ChargeStartupGrace)) ChargeBlockedTime = 0.f;
        else if (Progress < 5.0 * DeltaTime) ChargeBlockedTime += DeltaTime;
        else ChargeBlockedTime = 0.f;

        if (!IsValid(CombatTarget)) BeginChargeRecovery(TEXT("Target lost"));
        else if (ChargeTravelled >= ChargeTravelGoal) BeginChargeRecovery(TEXT("Travel limit reached"));
        else if (ChargeBlockedTime >= FMath::Max(0.05f, ChargeBlockedTimeout))
            BeginChargeRecovery(TEXT("Blocked / no forward root motion"));
        else if (StateTimeRemaining <= 0.f) BeginChargeRecovery(TEXT("Safety timeout"));
        else if (ChargeTurnSpeed > 0.f)
        {
            // Steer after collision/progress checks so those checks use the previous
            // movement heading. Root motion still supplies all translation.
            const FVector DesiredForward = (CombatTarget->GetActorLocation() - Here).GetSafeNormal2D();
            if (!DesiredForward.IsNearlyZero())
            {
                const double CurrentYaw = GetActorRotation().Yaw;
                const double DesiredYaw = DesiredForward.Rotation().Yaw;
                const double YawDelta = FMath::FindDeltaAngleDegrees(CurrentYaw, DesiredYaw);
                const double MaxTurn = static_cast<double>(ChargeTurnSpeed) * FMath::Max(0.f, DeltaTime);
                const double NewYaw = CurrentYaw + FMath::Clamp(YawDelta, -MaxTurn, MaxTurn);
                const FRotator NewFacing(0.0, NewYaw, 0.0);
                LockedAttackForward = NewFacing.Vector().GetSafeNormal2D();
                SetActorRotation(NewFacing);
                if (AController* OwnerController = GetController())
                    OwnerController->SetControlRotation(NewFacing);
                if (bDrawAllAttackHitboxes && bDrawChargeDebug && GetWorld())
                    DrawDebugDirectionalArrow(GetWorld(), Here, Here + LockedAttackForward * 300.f,
                        45.f, FColor::Green, false, 0.f, 0, 3.f);
            }
        }
        return;
    }
    if (IsChargeRecovering() && StateTimeRemaining <= 0.f) FinishCharge();
}

bool ABig_Enemy::TryChargeHit()
{
    ACharacter* Target = CombatTarget.Get();
    if (bChargeHit || !IsValid(Target)) return false;
    const FVector Here = GetActorLocation();
    const FVector There = Target->GetActorLocation();
    const UCapsuleComponent* SelfCapsule = GetCapsuleComponent();
    const UCapsuleComponent* OtherCapsule = Target->GetCapsuleComponent();
    if (!SelfCapsule || !OtherCapsule) return false;
    if (FMath::Abs(Here.Z - There.Z) > SelfCapsule->GetScaledCapsuleHalfHeight() + OtherCapsule->GetScaledCapsuleHalfHeight()) return false;
    const FVector P(There.X, There.Y, 0.0);
    const FVector A(ChargePreviousLocation.X, ChargePreviousLocation.Y, 0.0);
    const FVector B(Here.X, Here.Y, 0.0);
    const float HitRadius = SelfCapsule->GetScaledCapsuleRadius() + OtherCapsule->GetScaledCapsuleRadius() + FMath::Max(0.f, ChargeContactPadding);
    if (FMath::PointDistToSegment(P, A, B) > HitRadius ||
        FVector::DotProduct(P - A, LockedAttackForward) < 0.0 ||
        (GetController() && !GetController()->LineOfSightTo(Target))) return false;
    bChargeHit = true;
    UGameplayStatics::ApplyDamage(Target, ChargeDamage, GetController(), this, UDamageType::StaticClass());
    if (IsDead()) return true;
    if (IsValid(Target) && ChargeKnockback > 0.f)
        Target->LaunchCharacter(LockedAttackForward * ChargeKnockback + FVector(0, 0, 100.f), true, true);
    if (IsValid(Target)) BP_ChargeHit(Target);
    return true;
}

void ABig_Enemy::BeginChargeRecovery(const TCHAR* Reason)
{
    if (!IsChargeAttacking() || IsChargeRecovering()) return;
    if (bDrawAllAttackHitboxes && bDrawChargeDebug && GetWorld())
    {
        const float TargetDistance = IsValid(CombatTarget) ?
            static_cast<float>(FVector::Dist2D(GetActorLocation(), CombatTarget->GetActorLocation())) : -1.f;
        const FString Message = FString::Printf(TEXT("Charge ended: %s | %.0f / %.0f UU | %.2fs | target %.0f UU"),
            Reason, ChargeTravelled, ChargeTravelGoal, ChargeElapsed, TargetDistance);
        UE_LOG(LogTemp, Display, TEXT("%s: %s"), *GetName(), *Message);
        DrawDebugString(GetWorld(), FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 100.f),
            Message, this, FColor::White, 3.f, false);
    }
    AttackState = EBigEnemyAttackState::Recovering;
    StateTimeRemaining = FMath::Max(0.01f, ChargeRecovery);
    if (UCharacterMovementComponent* Movement = GetCharacterMovement()) Movement->StopMovementImmediately();
    BP_ChargeRecoveryStarted(bChargeHit);
}

void ABig_Enemy::FinishCharge()
{
    FinishSelectedAttack();
    CurrentMove = EBigEnemyMove::None;
    AttackState = EBigEnemyAttackState::Ready;
    StateTimeRemaining = 0.f;
    CombatTarget = nullptr;
    ChargeCooldownRemaining = FMath::Max(0.f, ChargeCooldown);
    bChargeHit = false;
    SetAttackState(false);
    if (!IsDead()) SetCanMove(true);
    BP_ChargeFinished();
}

void ABig_Enemy::Die_Implementation()
{
    FinishSelectedAttack();
    RequestedAttackTarget.Reset();
    TargetRequestRemaining = 0.f;
    bChargeHit = false;
    ChargeCooldownRemaining = 0.f;
    bIsRoaring = false;
    bIsSlamming = false;
    bIsSwiping = false;
    CombatTarget = nullptr;
    bQueueRightSweep = false;
    bComboSlamActive = false;
    bSlamShockwavePending = false;
    SlamShockwaveTimeRemaining = 0.f;
    AttackState = EBigEnemyAttackState::Ready;
    CurrentMove = EBigEnemyMove::None;
    StateTimeRemaining = 0.0f;
    Super::Die_Implementation();
}

void ABig_Enemy::OnPlayerSpotted()
{
    Super::OnPlayerSpotted();
    // Roar now competes with the other eligible attacks in the weighted selector.
}

void ABig_Enemy::StartRoar()
{
    bIsRoaring = true;
    bRoarBroadcast = false;
    RoarElapsed = 0.0f;
    SetAttackState(true);
    SetCanMove(false);
    if (UCharacterMovementComponent* Movement = GetCharacterMovement())
    {
        Movement->StopMovementImmediately();
    }
    BP_RoarStarted();
}

void ABig_Enemy::UpdateRoar(float DeltaTime)
{
    if (IsDead())
    {
        return;
    }
    RoarCooldownRemaining = FMath::Max(0.0f, RoarCooldownRemaining - DeltaTime);
    if (!bIsRoaring)
    {
        return;
    }
    RoarElapsed += DeltaTime;
    if (bDrawAllAttackHitboxes && bDrawRoarDebug) DrawRoarArea(FColor::Blue, 0.f);
    if (!bRoarBroadcast && RoarElapsed >= RoarWindup)
    {
        bRoarBroadcast = true;
        BroadcastRoar();
        BP_RoarAlert();
    }
    if (RoarElapsed >= FMath::Max(RoarDuration, RoarWindup))
    {
        StopRoar();
    }
}

void ABig_Enemy::StopRoar()
{
    if (!bIsRoaring)
    {
        return;
    }
    bIsRoaring = false;
    FinishSelectedAttack();
    SetAttackState(false);
    RoarCooldownRemaining = FMath::Max(0.0f, RoarCooldown);
    BP_RoarFinished();
    if (!IsDead())
    {
        SetCanMove(true);
    }
}

void ABig_Enemy::BroadcastRoar()
{
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }
    APlayerController* PlayerController = World->GetFirstPlayerController();
    APawn* Player = PlayerController ? PlayerController->GetPawn() : nullptr;
    if (!IsValid(Player))
    {
        return;
    }
    for (TActorIterator<ABase_Enemy> It(World); It; ++It)
    {
        ABase_Enemy* Ally = *It;
        if (!IsValid(Ally) || Ally == this || Ally->IsDead() ||
            FVector::Dist2D(Ally->GetActorLocation(), GetActorLocation()) > RoarRadius)
        {
            continue;
        }
        if (AEnemyAIController* AI = Cast<AEnemyAIController>(Ally->GetController()))
        {
            AI->WakeFromNearbyEnemy(Player);
            AI->ReceivePlayerSighting(Player, Player->GetActorLocation());
        }
    }
}
