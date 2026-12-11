#include "BabyKing_Enemy.h"
#include "BabyKing_Glob.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr int32 GlobCount = 18;
    float Smooth01(float T)
    {
        T = FMath::Clamp(T, 0.0f, 1.0f);
        return T * T * (3.0f - 2.0f * T);
    }
}

ABabyKing_Enemy::ABabyKing_Enemy()
{
    PrimaryActorTick.bCanEverTick = true;
    MaxHealth = 1000.0f;
    bUseWakeUp = false;
    MoveSpeed = 140.0f;
    ChaseSpeed = 195.0f;
    AttackRange = 1000.0f;
    bDrawAttackDebug = false;

    // Custom procedural chase: do NOT use the root-motion enemy controller here.
    AIControllerClass = AAIController::StaticClass();
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
    bUseControllerRotationYaw = false;
    GetCharacterMovement()->bOrientRotationToMovement = false;
    GetCapsuleComponent()->InitCapsuleSize(90.0f, 155.0f);
    GetMesh()->SetVisibility(false);
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(
        TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(
        TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

    CoreVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoreVisual"));
    CoreVisual->SetupAttachment(GetCapsuleComponent());
    CoreVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CoreVisual->SetRelativeLocation(FVector(42.0f, 0.0f, 15.0f));
    CoreVisual->SetRelativeScale3D(FVector(0.7f));
    if (Sphere.Succeeded()) CoreVisual->SetStaticMesh(Sphere.Object);

    // Scaled flat cylinder: an easy-to-see warning disc on the ground.
    WarningDisc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SlamWarningDisc"));
    WarningDisc->SetupAttachment(GetCapsuleComponent());
    WarningDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    WarningDisc->SetCastShadow(false);
    WarningDisc->SetRelativeLocation(FVector(0.0f, 0.0f, -148.0f));
    WarningDisc->SetRelativeScale3D(FVector(0.01f, 0.01f, 0.02f));
    if (Cylinder.Succeeded()) WarningDisc->SetStaticMesh(Cylinder.Object);

    for (int32 Index = 0; Index < GlobCount; ++Index)
    {
        UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(
            *FString::Printf(TEXT("BodyGlob_%02d"), Index));
        Part->SetupAttachment(GetCapsuleComponent());
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (Sphere.Succeeded()) Part->SetStaticMesh(Sphere.Object);
        BodyGlobs.Add(Part);
    }

    // All limbs use built-in cylinders. No animation assets or skeletal rig required.
    auto MakeCylinder = [&](const TCHAR* Name) -> UStaticMeshComponent*
    {
        UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Part->SetupAttachment(GetCapsuleComponent());
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (Cylinder.Succeeded()) Part->SetStaticMesh(Cylinder.Object);
        return Part;
    };
    auto MakeSphere = [&](const TCHAR* Name) -> UStaticMeshComponent*
    {
        UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Part->SetupAttachment(GetCapsuleComponent());
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (Sphere.Succeeded()) Part->SetStaticMesh(Sphere.Object);
        return Part;
    };
    LeftUpperArm = MakeCylinder(TEXT("LeftUpperArm"));
    LeftLowerArm = MakeCylinder(TEXT("LeftLowerArm"));
    RightUpperArm = MakeCylinder(TEXT("RightUpperArm"));
    RightLowerArm = MakeCylinder(TEXT("RightLowerArm"));
    LeftHand = MakeSphere(TEXT("LeftHand"));
    RightHand = MakeSphere(TEXT("RightHand"));
    LeftLeg = MakeCylinder(TEXT("LeftLeg"));
    RightLeg = MakeCylinder(TEXT("RightLeg"));
}

void ABabyKing_Enemy::BeginPlay()
{
    Super::BeginPlay();
    CurrentPhase = 1;
    GetCharacterMovement()->MaxWalkSpeed = ChaseSpeed;
    if (IsValid(WarningDisc)) WarningDisc->SetVisibility(false);

    RestPositions.Reset();
    RestScales.Reset();
    for (int32 Index = 0; Index < BodyGlobs.Num(); ++Index)
    {
        const float Angle = Index * 2.39996323f;
        const float Ring = (Index % 3 == 0) ? 55.0f : 78.0f;
        const float Height = -48.0f + (Index % 6) * 39.0f;
        RestPositions.Add(FVector(FMath::Cos(Angle) * Ring,
                                  FMath::Sin(Angle) * Ring, Height));
        const float Size = 0.62f + 0.12f * (Index % 4);
        RestScales.Add(FVector(Size, Size * 0.85f, Size * 1.15f));
    }

    if (bAutoStartFight) StartBossFight();
}

float ABabyKing_Enemy::GetHealthPercent() const
{
    return MaxHealth > KINDA_SMALL_NUMBER
        ? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f)
        : 0.0f;
}

void ABabyKing_Enemy::StartBossFight()
{
    if (IsDead()) return;
    bFightStarted = true;
    CancelQueuedCombo();
    CooldownRemaining = 0.6f;
}

void ABabyKing_Enemy::StopBossFight()
{
    bFightStarted = false;
    CancelQueuedCombo();
    bBossAttacking = false;
    bIsSpinning = false;
    bSlamWaveActive = false;
    SetAttackState(false);
    SetCanMove(true);
    if (IsValid(WarningDisc)) WarningDisc->SetVisibility(false);
}

void ABabyKing_Enemy::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Clock += DeltaTime;

    if (IsDead())
    {
        UpdateDeathVisuals(DeltaTime);
        return;
    }

    CooldownRemaining = FMath::Max(0.0f, CooldownRemaining - DeltaTime);
    ShedCooldownRemaining = FMath::Max(0.0f, ShedCooldownRemaining - DeltaTime);
    if (bCoreExposed)
    {
        ExposureRemaining -= DeltaTime;
        if (ExposureRemaining <= 0.0f) bCoreExposed = false;
    }

    BossTarget = UGameplayStatics::GetPlayerCharacter(this, 0);
    if (bComboQueued) UpdateQueuedCombo(DeltaTime);

    if (bFightStarted && IsValid(BossTarget) && !bBossAttacking && !bComboQueued)
    {
        FVector Delta = BossTarget->GetActorLocation() - GetActorLocation();
        Delta.Z = 0.0f;
        const float Distance = Delta.Size();

        if (Distance > FMath::Max(100.0f, ChaseStopDistance) && CanMove())
            AddMovementInput(Delta.GetSafeNormal(), 1.0f);

        if (Distance <= 1200.0f && !Delta.IsNearlyZero())
        {
            const FRotator Facing(0.0f, Delta.Rotation().Yaw, 0.0f);
            SetActorRotation(FMath::RInterpTo(GetActorRotation(), Facing,
                DeltaTime, FMath::Max(0.1f, TurningSpeed)));
        }

        if (Distance <= AttackRange && CooldownRemaining <= 0.0f)
            BeginBossAttack(BossTarget.Get());
    }

    if (bBossAttacking) UpdateBossAttack(DeltaTime);
    UpdateShockwave(DeltaTime);
    UpdateSlamWarning(DeltaTime);
    UpdateVisuals(DeltaTime);
}

void ABabyKing_Enemy::TryAttack(ACharacter* Target)
{
    if (bFightStarted && IsValid(Target) && !IsDead() && !bBossAttacking && !bComboQueued &&
        CooldownRemaining <= 0.0f && FVector::Dist2D(
            Target->GetActorLocation(), GetActorLocation()) <= AttackRange)
    {
        BeginBossAttack(Target);
    }
}

void ABabyKing_Enemy::BeginBossAttack(ACharacter* Target, bool bFollowUp,
    EBabyKingAttack FollowUpAttack)
{
    if (!IsValid(Target) || !bFightStarted || bBossAttacking || IsDead()) return;
    // Follow-ups are chosen at the END of the previous recovery, never mid-swing.
    if (!bFollowUp)
    {
        ComboAttackNumber = 1;
        bSwipeRightArm = false;
    }
    else
    {
        ComboAttackNumber = FMath::Max(1, ComboAttackNumber) + 1;
    }
    BossTarget = Target;
    bBossAttacking = true;
    bHitApplied = false;
    bHasChargeDirection = false;
    // Keep an already-launched shockwave alive even during a follow-up.
    AttackElapsed = 0.0f;
    SetAttackState(true);
    SetCanMove(false);
    GetCharacterMovement()->StopMovementImmediately();

    CurrentAttack = bFollowUp ? FollowUpAttack :
        (bUseTacticalAttacks ? PickTacticalAttack(Target) :
        static_cast<EBabyKingAttack>(FMath::RandRange(0, CurrentPhase == 1 ? 2 : 4)));

    // Alternating hands makes double-swipes visibly different.
    if (CurrentAttack == EBabyKingAttack::Swipe)
    {
        bSwipeRightArm = bFollowUp && PreviousAttack == EBabyKingAttack::Swipe
            ? !bSwipeRightArm : false;
    }

    if (CurrentAttack == PreviousAttack) ++ConsecutiveAttackCount;
    else ConsecutiveAttackCount = 0;
    PreviousAttack = CurrentAttack;
    if (bShowAIChoices && GEngine)
    {
        GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Yellow,
            FString::Printf(TEXT("Baby King attack %d / combo %d / dist %.0f"),
                static_cast<int32>(CurrentAttack), ComboAttackNumber,
                FVector::Dist2D(GetActorLocation(), Target->GetActorLocation())));
    }
    AttackDuration = 1.5f;

    if (CurrentAttack == EBabyKingAttack::Slam)
    {
        // Old Slam enum is now the jumping body-slam; keeps BP enum numeric values compatible.
        AttackDuration = JumpSlamWindup + JumpSlamFlightTime + SlamRecovery;
        JumpLandingPoint = FindFloorPoint(Target->GetActorLocation());
        bJumpLaunched = false;
        if (bShowSlamWarning && IsValid(WarningDisc)) WarningDisc->SetVisibility(true);
    }
    else if (CurrentAttack == EBabyKingAttack::ForwardSlam)
    {
        AttackDuration = SlamWindup + SlamRecovery;
        ForwardSlamDirection = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
        if (ForwardSlamDirection.IsNearlyZero()) ForwardSlamDirection = GetActorForwardVector().GetSafeNormal2D();
    }
    else if (CurrentAttack == EBabyKingAttack::Shed)
    {
        AttackDuration = 1.7f;
        ShedCooldownRemaining = FMath::Max(1.0f, ShedCooldown);
    }
    else if (CurrentAttack == EBabyKingAttack::Swipe)
    {
        AttackDuration = CurrentPhase == 3 ? 1.0f : 1.35f;
    }
    else if (CurrentAttack == EBabyKingAttack::GlobThrow)
    {
        AttackDuration = 1.4f;
    }
    else if (CurrentAttack == EBabyKingAttack::Spin)
    {
        AttackDuration = FMath::Max(0.5f, SpinDuration);
        bIsSpinning = true;
        SpinElapsed = 0.0f;
        GlobElapsed = 0.0f;
    }
    else if (CurrentAttack == EBabyKingAttack::Charge)
    {
        AttackDuration = 1.7f;
        ChargeDirection = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
        bHasChargeDirection = !ChargeDirection.IsNearlyZero();
    }

    OnBossAttackStarted(CurrentAttack);
}

void ABabyKing_Enemy::UpdateBossAttack(float DeltaTime)
{
    const float PreviousElapsed = AttackElapsed;
    AttackElapsed += DeltaTime;
    const float Alpha = FMath::Clamp(AttackElapsed / FMath::Max(0.1f, AttackDuration), 0.0f, 1.0f);

    if (CurrentAttack == EBabyKingAttack::Slam)
    {
        // Windup -> physically launch at a locked-in landing location -> impact on landing.
        if (!bJumpLaunched && AttackElapsed >= JumpSlamWindup)
        {
            bJumpLaunched = true;
            const FVector Offset = JumpLandingPoint - GetActorLocation();
            FVector Flat = Offset.GetClampedToMaxSize2D(FMath::Max(200.0f, JumpSlamMaxDistance));
            Flat.Z = 0.0f;
            LaunchCharacter(Flat / FMath::Max(0.25f, JumpSlamFlightTime) +
                FVector(0, 0, JumpSlamUpVelocity), true, true);
        }
        if (bJumpLaunched && !bHitApplied && AttackElapsed >= JumpSlamWindup + 0.20f &&
            (GetCharacterMovement()->IsMovingOnGround() ||
             AttackElapsed >= JumpSlamWindup + JumpSlamFlightTime))
        {
            bHitApplied = true;
            JumpSlamImpact();
        }
    }
    else if (CurrentAttack == EBabyKingAttack::ForwardSlam)
    {
        if (!bHitApplied && AttackElapsed >= SlamWindup)
        {
            bHitApplied = true;
            ForwardSlamImpact();
        }
    }
    else if (CurrentAttack == EBabyKingAttack::Shed)
    {
        if (!bHitApplied && Alpha >= 0.52f)
        {
            bHitApplied = true;
            ShedGlobs();
        }
    }
    else if (CurrentAttack == EBabyKingAttack::Swipe)
    {
        if (!bHitApplied && Alpha >= 0.52f)
        {
            bHitApplied = true;
            // Wide HORIZONTAL arc: increased reach and wide sweep across the player's lane.
            if (IsValid(BossTarget))
            {
                const FVector Offset = BossTarget->GetActorLocation() - GetActorLocation();
                const float Forward = FVector::DotProduct(Offset, GetActorForwardVector());
                const float Side = FVector::DotProduct(Offset, GetActorRightVector());
                if (Forward > 0.0f && Forward <= ExtendedSwipeRange &&
                    FMath::Abs(Side) <= SwipeHalfWidth && FMath::Abs(Offset.Z) <= 230.0f)
                    DamageNearby(ExtendedSwipeRange + 10.0f, SwipeDamage, true);
            }
        }
    }
    else if (CurrentAttack == EBabyKingAttack::GlobThrow)
    {
        if (!bHitApplied && Alpha >= 0.56f)
        {
            bHitApplied = true;
            FVector Dir = IsValid(BossTarget) ?
                BossTarget->GetActorLocation() - GetActorLocation() : GetActorForwardVector();
            ReleaseGlob(Dir.GetSafeNormal2D());
        }
    }
    else if (CurrentAttack == EBabyKingAttack::Spin)
    {
        SpinElapsed += DeltaTime;
        GlobElapsed += DeltaTime;
        const float Progress = FMath::Clamp(SpinElapsed /
            FMath::Max(0.1f, SpinDuration), 0.0f, 1.0f);
        SpinSpeed = FMath::Lerp(StartingSpinSpeed, MaxSpinSpeed, Progress);
        AddActorWorldRotation(FRotator(0.0f, SpinSpeed * DeltaTime, 0.0f));

        const float Interval = FMath::Max(0.12f,
            FMath::Lerp(GlobReleaseInterval, GlobReleaseInterval * 0.4f, Progress));
        if (GlobElapsed >= Interval)
        {
            GlobElapsed -= Interval;
            const float Angle = FMath::FRandRange(-PI, PI);
            ReleaseGlob(FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f));
        }
    }
    else if (CurrentAttack == EBabyKingAttack::Charge)
    {
        // Fixed heading once the windup completes, rather than unfairly homing.
        if (Alpha > 0.30f && Alpha < 0.77f && bHasChargeDirection)
        {
            AddActorWorldOffset(ChargeDirection * FMath::Max(0.0f, ChargeSpeed) * DeltaTime, true);
            // Single hit on first contact; does not repeatedly damage per tick.
            if (!bHitApplied && IsValid(BossTarget) &&
                FVector::Dist2D(GetActorLocation(), BossTarget->GetActorLocation()) <= 190.0f)
            {
                bHitApplied = true;
                DamageNearby(200.0f, ChargeDamage);
            }
        }
    }

    if (AttackElapsed >= AttackDuration) FinishBossAttack();
}

void ABabyKing_Enemy::SlamImpact()
{
    // Kept for existing Blueprint call sites; Slam now means JumpSlam.
    JumpSlamImpact();
}

FVector ABabyKing_Enemy::FindFloorPoint(const FVector& HorizontalPoint) const
{
    if (!GetWorld()) return HorizontalPoint;
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BabyKingFindFloor), false, this);
    Params.AddIgnoredActor(this);
    const FVector Start = HorizontalPoint + FVector(0, 0, 1000);
    const FVector End = HorizontalPoint - FVector(0, 0, 3000);
    if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
        return Hit.ImpactPoint;
    return HorizontalPoint;
}

void ABabyKing_Enemy::JumpSlamImpact()
{
    if (IsValid(WarningDisc)) WarningDisc->SetVisibility(false);
    if (IsValid(BossTarget))
    {
        const FVector Delta = BossTarget->GetActorLocation() - GetActorLocation();
        if (Delta.Size2D() <= JumpSlamRadius && FMath::Abs(Delta.Z) < 260.0f)
            DamageNearby(JumpSlamRadius, SlamDamage);
    }
    OnSlamImpact();
    if (bDrawHitDebug)
        DrawDebugSphere(GetWorld(), GetActorLocation(), JumpSlamRadius, 24, FColor::Orange,
            false, 1.2f);
}

void ABabyKing_Enemy::ForwardSlamImpact()
{
    const FVector Start = GetActorLocation() + ForwardSlamDirection * 100.0f;
    // Damage in a FORWARD rectangle, not a radial wave.
    if (IsValid(BossTarget))
    {
        const FVector Offset = BossTarget->GetActorLocation() - Start;
        const float Along = FVector::DotProduct(Offset, ForwardSlamDirection);
        const FVector Right = FVector::CrossProduct(FVector::UpVector, ForwardSlamDirection);
        const float Across = FVector::DotProduct(Offset, Right);
        if (Along >= 0.0f && Along <= ForwardSlamLength &&
            FMath::Abs(Across) <= ForwardSlamHalfWidth && FMath::Abs(Offset.Z) <= 250.0f)
            DamageNearby(ForwardSlamLength + 200.0f, ForwardSlamDamage);
    }
    OnForwardSlam();
    if (bDrawHitDebug)
    {
        DrawDebugBox(GetWorld(), Start + ForwardSlamDirection * (ForwardSlamLength * 0.5f),
            FVector(ForwardSlamLength * 0.5f, ForwardSlamHalfWidth, 60.0f),
            ForwardSlamDirection.Rotation().Quaternion(), FColor::Red, false, 1.0f);
    }
}

void ABabyKing_Enemy::ShedGlobs()
{
    const int32 Count = FMath::Clamp(ShedGlobCount, 1, 12);
    for (int32 I = 0; I < Count; ++I)
    {
        const float Theta = 2.0f * PI * (static_cast<float>(I) / Count);
        FVector Direction(FMath::Cos(Theta), FMath::Sin(Theta), 0.0f);
        ReleaseGlob(Direction);
    }
    OnShed();
}

bool ABabyKing_Enemy::ChooseComboFollowUp(EBabyKingAttack& OutAttack) const
{
    if (!bEnableAttackChains || !IsValid(BossTarget) || CurrentPhase < 2 ||
        !bFightStarted || IsDead()) return false;

    const int32 MaxAttacks = CurrentPhase == 2 ? 2 :
        FMath::Clamp(MaxPhase3ComboAttacks, 1, 3);
    if (ComboAttackNumber >= MaxAttacks) return false;

    const FVector Offset = BossTarget->GetActorLocation() - GetActorLocation();
    const float Distance = Offset.Size2D();
    if (Distance > ComboMaxTargetDistance || FMath::Abs(Offset.Z) > 250.0f)
        return false;

    if (CurrentAttack == EBabyKingAttack::Spin || CurrentAttack == EBabyKingAttack::Shed)
        return false;

    // Signature combo: left horizontal slash -> right horizontal slash -> forward lane slam.
    if (CurrentAttack == EBabyKingAttack::Swipe && ComboAttackNumber == 1 &&
        Distance <= ExtendedSwipeRange + 100.0f)
        OutAttack = EBabyKingAttack::Swipe;
    else if (CurrentAttack == EBabyKingAttack::Swipe && ComboAttackNumber == 2 &&
             Distance <= ForwardSlamLength)
        OutAttack = EBabyKingAttack::ForwardSlam;
    else if (CurrentAttack == EBabyKingAttack::ForwardSlam && Distance < 450.0f)
        OutAttack = EBabyKingAttack::Swipe;
    else if (CurrentAttack == EBabyKingAttack::GlobThrow && Distance <= JumpSlamMaxDistance)
        OutAttack = EBabyKingAttack::Slam;
    else if (CurrentAttack == EBabyKingAttack::Charge && Distance <= ExtendedSwipeRange)
        OutAttack = EBabyKingAttack::Swipe;
    else if (CurrentAttack == EBabyKingAttack::Slam && Distance <= ExtendedSwipeRange)
        OutAttack = EBabyKingAttack::Swipe;
    else return false;

    return FMath::FRand() < (CurrentPhase == 2 ?
        FMath::Clamp(Phase2ChainChance, 0.0f, 1.0f) :
        FMath::Clamp(Phase3ChainChance, 0.0f, 1.0f));
}

void ABabyKing_Enemy::CancelQueuedCombo()
{
    bComboQueued = false;
    ComboWaitRemaining = 0.0f;
    ComboAttackNumber = 0;
}

void ABabyKing_Enemy::UpdateQueuedCombo(float DeltaTime)
{
    if (!bComboQueued) return;
    if (!bFightStarted || IsDead() || !IsValid(BossTarget) ||
        FVector::Dist2D(GetActorLocation(), BossTarget->GetActorLocation()) >
        ComboMaxTargetDistance)
    {
        CancelQueuedCombo();
        if (!IsDead()) SetCanMove(true);
        return;
    }

    ComboWaitRemaining -= DeltaTime;
    if (ComboWaitRemaining > 0.0f) return;

    // The follow-up is committed now. It cannot change based on last-second movement.
    bComboQueued = false;
    BeginBossAttack(BossTarget.Get(), true, QueuedComboAttack);
}

void ABabyKing_Enemy::FinishBossAttack()
{
    if (IsDead()) return;
    const bool bFinishedSpin = bIsSpinning;
    bBossAttacking = false;
    bIsSpinning = false;
    bHasChargeDirection = false;
    SetAttackState(false);
    if (IsValid(WarningDisc)) WarningDisc->SetVisibility(false);

    CooldownRemaining = CurrentPhase == 1 ? Phase1Cooldown :
        (CurrentPhase == 2 ? Phase2Cooldown : Phase3Cooldown);

    if (bFinishedSpin)
    {
        bCoreExposed = true;
        ExposureRemaining = FMath::Max(0.1f, ExposedDuration);
        CooldownRemaining = FMath::Max(CooldownRemaining, ExposureRemaining);
    }

    EBabyKingAttack NextAttack = EBabyKingAttack::Slam;
    if (!bFinishedSpin && ChooseComboFollowUp(NextAttack))
    {
        QueuedComboAttack = NextAttack;
        bComboQueued = true;
        ComboWaitRemaining = FMath::Max(0.15f, ComboFollowupDelay);
        SetCanMove(false);
        if (bShowAIChoices && GEngine)
            GEngine->AddOnScreenDebugMessage(-1, 1.5f, FColor::Orange,
                FString::Printf(TEXT("Baby King telegraphs combo: %d"),
                    static_cast<int32>(QueuedComboAttack)));
    }
    else
    {
        CancelQueuedCombo();
        SetCanMove(true);
    }
}

void ABabyKing_Enemy::DamageNearby(float Radius, float Damage, bool bFrontOnly)
{
    if (!IsValid(BossTarget) || Damage <= 0.0f) return;
    FVector Delta = BossTarget->GetActorLocation() - GetActorLocation();
    if (FMath::Abs(Delta.Z) > 220.0f || Delta.Size2D() > Radius) return;

    Delta.Z = 0.0f;
    if (bFrontOnly && FVector::DotProduct(GetActorForwardVector().GetSafeNormal2D(),
        Delta.GetSafeNormal()) < 0.1f) return;

    // Avoid hitting through solid level geometry.
    FHitResult Hit;
    FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(BabyKingHit), false, this);
    QueryParams.AddIgnoredActor(this);
    const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit,
        GetActorLocation(), BossTarget->GetActorLocation(), ECC_Visibility, QueryParams);
    if (bBlocked && Hit.GetActor() != BossTarget.Get()) return;

    UGameplayStatics::ApplyDamage(BossTarget, Damage,
        GetController(), this, UDamageType::StaticClass());
}

void ABabyKing_Enemy::ReleaseGlob(const FVector& Direction)
{
    if (!GetWorld() || IsDead()) return;
    ActiveGlobs.RemoveAll([](const TObjectPtr<ABabyKing_Glob>& Glob)
        { return !IsValid(Glob.Get()); });
    if (ActiveGlobs.Num() >= FMath::Max(0, MaxActiveGlobs)) return;

    const FVector Flat = Direction.IsNearlyZero() ? GetActorForwardVector().GetSafeNormal2D()
        : Direction.GetSafeNormal2D();
    FVector Origin = FindFloorPoint(GetActorLocation() + Flat * (CurrentAttack == EBabyKingAttack::Shed ? ShedRadius : 150.0f));
    Origin.Z += 33.0f; // sphere collision radius: touching floor, never hovering torso-high
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.Instigator = this;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ABabyKing_Glob* Glob = GetWorld()->SpawnActor<ABabyKing_Glob>(
        ABabyKing_Glob::StaticClass(), Origin, FRotator::ZeroRotator, Params);
    if (IsValid(Glob))
    {
        Glob->Launch(Flat, 470.0f);
        ActiveGlobs.Add(Glob);
    }
}

void ABabyKing_Enemy::UpdatePhase()
{
    const float HP = GetHealthPercent();
    const int32 NewPhase = HP <= 0.35f ? 3 : HP <= 0.70f ? 2 : 1;
    if (NewPhase != CurrentPhase)
    {
        CurrentPhase = NewPhase;
        ChaseSpeed = CurrentPhase == 3 ? 320.0f : (CurrentPhase == 2 ? 240.0f : 195.0f);
        GetCharacterMovement()->MaxWalkSpeed = ChaseSpeed;
        OnPhaseChanged(CurrentPhase);
    }
}

void ABabyKing_Enemy::TakeEnemyDamage(float DamageAmount)
{
    if (IsDead() || DamageAmount <= 0.0f) return;
    Super::TakeEnemyDamage(bCoreExposed ? DamageAmount *
        FMath::Max(1.0f, ExposedDamageMultiplier) : DamageAmount);
    if (!IsDead()) UpdatePhase();
}

void ABabyKing_Enemy::UpdateSlamWarning(float DeltaTime)
{
    if (!IsValid(WarningDisc)) return;
    if (bBossAttacking && CurrentAttack == EBabyKingAttack::Slam && !bHitApplied && bShowSlamWarning)
    {
        const float Windup = FMath::Max(0.1f, JumpSlamWindup);
        const float Progress = Smooth01(AttackElapsed / Windup);
        // Mark the directional wave's starting point. Cylinder has ~100uu diameter.
        const FVector Foot = JumpLandingPoint + FVector(0.0f, 0.0f, 6.0f);
        WarningDisc->SetWorldLocation(Foot);
        const float Scale = (JumpSlamRadius * 2.0f / 100.0f) * (0.3f + 0.7f * Progress);
        WarningDisc->SetRelativeScale3D(FVector(Scale, Scale, 0.014f));
        WarningDisc->SetVisibility(true);
    }
    else if (bSlamWaveActive)
    {
        WarningDisc->SetWorldLocation(SlamOrigin);
        const float Size = FMath::Max(0.02f, ShockwaveRadiusNow * 2.0f / 100.0f);
        WarningDisc->SetRelativeScale3D(FVector(Size, Size, 0.012f));
        WarningDisc->SetVisibility(true);
    }
    else
    {
        WarningDisc->SetVisibility(false);
    }
}

void ABabyKing_Enemy::UpdateShockwave(float DeltaTime)
{
    if (!bSlamWaveActive || IsDead() || !GetWorld()) return;
    const float PreviousRadius = ShockwaveRadiusNow;
    ShockwaveRadiusNow += FMath::Max(100.0f, ShockwaveSpeed) * DeltaTime;
    const float MaxRange = FMath::Max(200.0f, ShockwaveMaxRange);

    if (!bShockwaveDamagedTarget && IsValid(BossTarget))
    {
        const FVector Offset = BossTarget->GetActorLocation() - SlamOrigin;
        const float Distance = Offset.Size2D();
        const float ForwardDot = FVector::DotProduct(SlamWaveForward,
            Offset.GetSafeNormal2D());
        const bool bInFront = ForwardDot >= 0.30f;
        const float Thickness = FMath::Max(20.0f, ShockwaveThickness);
        const bool bCrossed = Distance >= PreviousRadius - Thickness && Distance <= ShockwaveRadiusNow + Thickness;
        const bool bAtFloor = FMath::Abs(Offset.Z) <= 240.0f;
        if (Distance <= MaxRange && bInFront && bCrossed && bAtFloor)
        {
            FHitResult Hit;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(BabyKingWave), false, this);
            Params.AddIgnoredActor(this);
            const bool bTraceHit = GetWorld()->LineTraceSingleByChannel(Hit,
                SlamOrigin + FVector(0,0,70), BossTarget->GetActorLocation(), ECC_Visibility, Params);
            if (!bTraceHit || Hit.GetActor() == BossTarget.Get())
            {
                UGameplayStatics::ApplyDamage(BossTarget.Get(), SlamDamage, GetController(), this,
                    UDamageType::StaticClass());
            }
            bShockwaveDamagedTarget = true;
        }
    }
    if (ShockwaveRadiusNow >= MaxRange) bSlamWaveActive = false;
}

EBabyKingAttack ABabyKing_Enemy::PickTacticalAttack(const ACharacter* Target) const
{
    if (!IsValid(Target)) return EBabyKingAttack::Swipe;
    const float D = FVector::Dist2D(GetActorLocation(), Target->GetActorLocation());
    float Scores[7] = {0, 0, 0, 0, 0, 0, 0};
    // Far = blobs, shed and occasional jump; medium = rectangular slam; near = swipes.
    Scores[0] = D > 340.0f && D < JumpSlamMaxDistance ? 1.5f : 0.0f; // jump slam
    Scores[1] = D < ExtendedSwipeRange ? 4.5f : 0.0f;               // horizontal slash
    Scores[2] = D > 620.0f ? 5.5f : 0.0f;                          // ranged glob throw
    Scores[3] = CurrentPhase >= 2 && D > 250.0f && D < 850.0f ? 1.4f : 0.0f;
    Scores[4] = CurrentPhase >= 2 && D > 850.0f ? 1.8f : 0.0f;
    Scores[5] = D > 240.0f && D < ForwardSlamLength ? 3.6f : 0.0f;
    Scores[6] = CurrentPhase >= 2 && D > 500.0f && ShedCooldownRemaining <= 0.0f
        ? 3.3f : 0.0f;
    if (ActiveGlobs.Num() >= FMath::Max(1, MaxActiveGlobs))
    {
        Scores[2] = 0.0f;
        Scores[3] = 0.0f;
        Scores[6] = 0.0f;
    }
    const int32 Prev = static_cast<int32>(PreviousAttack);
    if (Prev >= 0 && Prev < 7) Scores[Prev] *= ConsecutiveAttackCount >= 1 ? 0.15f : 0.45f;
    for (float& Score : Scores)
        if (Score > 0.0f) Score *= FMath::FRandRange(1.0f - AttackRandomness, 1.0f + AttackRandomness);
    int32 Best = 0;
    for (int32 I = 1; I < 7; ++I) if (Scores[I] > Scores[Best]) Best = I;
    return static_cast<EBabyKingAttack>(Best);
}

void ABabyKing_Enemy::PoseLimb(UStaticMeshComponent* Component, const FVector& Start,
    const FVector& End, float Radius)
{
    if (!IsValid(Component)) return;
    const FVector Delta = End - Start;
    const float Length = Delta.Size();
    if (Length < 1.0f) return;
    Component->SetRelativeLocation((Start + End) * 0.5f);
    // The stock Cylinder runs along its local Z axis and is 100 units long.
    Component->SetRelativeRotation(FRotationMatrix::MakeFromZ(Delta).Rotator());
    Component->SetRelativeScale3D(FVector(Radius / 50.0f, Radius / 50.0f, Length / 100.0f));
}

void ABabyKing_Enemy::AnimateLimbs(float DeltaTime)
{
    if (IsDead()) return;
    const float HPScale = FMath::Lerp(0.75f, 1.0f, GetHealthPercent());
    const float Walk = GetVelocity().Size2D() > 25.0f && !bBossAttacking ? 1.0f : 0.0f;
    const float Stride = FMath::Sin(Clock * (CurrentPhase == 3 ? 10.0f : 7.0f));

    FVector LShoulder(25, -92, 70), RShoulder(25, 92, 70);
    FVector LElbow(57, -137, 18), RElbow(57, 137, 18);
    FVector LHand(80, -150, -28), RHand(80, 150, -28);
    FVector LFoot(18 + Walk * Stride * 33.0f, -58, -137);
    FVector RFoot(18 - Walk * Stride * 33.0f, 58, -137);

    if (bBossAttacking)
    {
        const float Alpha = FMath::Clamp(AttackElapsed / FMath::Max(0.1f, AttackDuration), 0.0f, 1.0f);
        if (CurrentAttack == EBabyKingAttack::Slam)
        {
            const float Impact = FMath::Clamp(SlamWindup * (CurrentPhase == 3 ? 0.8f : 1.0f) /
                FMath::Max(AttackDuration, 0.1f), 0.05f, 0.95f);
            if (Alpha < Impact)
            {
                const float Raise = Smooth01(Alpha / Impact);
                LHand = FVector(135, -108, FMath::Lerp(-28.0f, 155.0f, Raise));
                RHand = FVector(135, 108, FMath::Lerp(-28.0f, 155.0f, Raise));
            }
            else
            {
                const float Recover = Smooth01((Alpha - Impact) / (1.0f - Impact));
                LHand = FMath::Lerp(FVector(235, -70, -140), FVector(80, -150, -28), Recover);
                RHand = FMath::Lerp(FVector(235, 70, -140), FVector(80, 150, -28), Recover);
            }
            LElbow = (LShoulder + LHand) * 0.5f + FVector(-35, -15, 65);
            RElbow = (RShoulder + RHand) * 0.5f + FVector(-35, 15, 65);
        }
        else if (CurrentAttack == EBabyKingAttack::ForwardSlam)
        {
            const float Raise = Smooth01(Alpha / 0.45f);
            const float Down = Smooth01((Alpha - 0.45f) / 0.18f);
            LHand = FMath::Lerp(LHand, FVector(120,-90,150), Raise);
            RHand = FMath::Lerp(RHand, FVector(120,90,150), Raise);
            LHand = FMath::Lerp(LHand, FVector(300,-65,-130), Down);
            RHand = FMath::Lerp(RHand, FVector(300,65,-130), Down);
        }
        else if (CurrentAttack == EBabyKingAttack::Shed)
        {
            const float Puff = FMath::Sin(Alpha * PI);
            LHand = FVector(100, -190 - Puff * 60, 60);
            RHand = FVector(100, 190 + Puff * 60, 60);
        }
        else if (CurrentAttack == EBabyKingAttack::Swipe)
        {
            const float Wind = Smooth01(Alpha / 0.38f);
            const float Swing = Smooth01((Alpha - 0.38f) / 0.22f);
            const float Recover = Smooth01((Alpha - 0.60f) / 0.40f);
            // Left arm extends and sweeps horizontally across the front.
            const FVector Cocked(80, -165, 85);
            const FVector Extended(ExtendedSwipeRange * 0.84f, 170, 48);
            if (bSwipeRightArm)
            {
                const FVector RightCocked(Cocked.X, -Cocked.Y, Cocked.Z);
                const FVector RightExtended(Extended.X, -Extended.Y, Extended.Z);
                RHand = FMath::Lerp(RHand, RightCocked, Wind);
                RHand = FMath::Lerp(RHand, RightExtended, Swing);
                RHand = FMath::Lerp(RHand, FVector(80,150,-28), Recover);
                RElbow = (RShoulder + RHand) * 0.5f + FVector(12,30,0);
            }
            else
            {
                LHand = FMath::Lerp(LHand, Cocked, Wind);
                LHand = FMath::Lerp(LHand, Extended, Swing);
                LHand = FMath::Lerp(LHand, FVector(80,-150,-28), Recover);
                LElbow = (LShoulder + LHand) * 0.5f + FVector(12,-30,0);
            }
        }
        else if (CurrentAttack == EBabyKingAttack::GlobThrow)
        {
            const float Raise = Smooth01(Alpha / 0.5f);
            const float Throw = Smooth01((Alpha - 0.5f) / 0.23f);
            RHand = FMath::Lerp(RHand, FVector(-60,145,130), Raise);
            RHand = FMath::Lerp(RHand, FVector(175,45,70), Throw);
            RElbow = (RShoulder + RHand) * 0.5f + FVector(0,32,50);
        }
        else if (CurrentAttack == EBabyKingAttack::Spin)
        {
            LHand = FVector(125,-205,20);
            RHand = FVector(125,205,20);
            LElbow = FVector(50,-155,45);
            RElbow = FVector(50,155,45);
        }
        else if (CurrentAttack == EBabyKingAttack::Charge)
        {
            LHand = FVector(165,-75,-55);
            RHand = FVector(165,75,-55);
        }
    }
    else
    {
        LHand.Z += Walk * Stride * 18.0f;
        RHand.Z -= Walk * Stride * 18.0f;
    }

    PoseLimb(LeftUpperArm, LShoulder * HPScale, LElbow * HPScale, 24.0f * HPScale);
    PoseLimb(LeftLowerArm, LElbow * HPScale, LHand * HPScale, 22.0f * HPScale);
    PoseLimb(RightUpperArm, RShoulder * HPScale, RElbow * HPScale, 24.0f * HPScale);
    PoseLimb(RightLowerArm, RElbow * HPScale, RHand * HPScale, 22.0f * HPScale);
    PoseLimb(LeftLeg, FVector(-20,-55,-40) * HPScale, LFoot * HPScale, 29.0f * HPScale);
    PoseLimb(RightLeg, FVector(-20,55,-40) * HPScale, RFoot * HPScale, 29.0f * HPScale);
    if (IsValid(LeftHand))
    {
        LeftHand->SetRelativeLocation(LHand * HPScale);
        LeftHand->SetRelativeScale3D(FVector(0.47f * HPScale));
    }
    if (IsValid(RightHand))
    {
        RightHand->SetRelativeLocation(RHand * HPScale);
        RightHand->SetRelativeScale3D(FVector(0.47f * HPScale));
    }
}

void ABabyKing_Enemy::UpdateVisuals(float DeltaTime)
{
    const float HP = GetHealthPercent();
    const float MassScale = FMath::Lerp(0.7f, 1.0f, HP);
    const int32 VisibleCount = BodyGlobs.IsEmpty() ? 0 : FMath::Clamp(FMath::CeilToInt(
        BodyGlobs.Num() * (0.4f + HP * 0.6f)), 1, BodyGlobs.Num());

    const bool bWalking = !bBossAttacking && bFightStarted &&
        GetVelocity().SizeSquared2D() > FMath::Square(25.0f);
    const float WalkRate = CurrentPhase == 3 ? 11.0f : 7.5f;
    const float WalkBob = bWalking ? FMath::Abs(FMath::Sin(Clock * WalkRate)) * 20.0f : 0.0f;

    for (int32 Index = 0; Index < BodyGlobs.Num(); ++Index)
    {
        UStaticMeshComponent* Part = BodyGlobs[Index];
        if (!IsValid(Part)) continue;
        Part->SetVisibility(Index < VisibleCount);
        if (!RestPositions.IsValidIndex(Index) || !RestScales.IsValidIndex(Index)) continue;

        const float Phase = Clock * (CurrentPhase == 3 ? 8.0f : 4.0f) + Index * 1.73f;
        FVector Position = RestPositions[Index];
        Position.X += 9.0f * FMath::Sin(Phase);
        Position.Y += 8.0f * FMath::Cos(Phase * 0.8f);
        Position.Z += 8.0f * FMath::Sin(Phase * 1.3f) + WalkBob;
        float AttackScale = 1.0f;

        if (bBossAttacking)
        {
            const float Alpha = FMath::Clamp(AttackElapsed /
                FMath::Max(0.1f, AttackDuration), 0.0f, 1.0f);

            if (CurrentAttack == EBabyKingAttack::Slam)
            {
                const float Impact = FMath::Clamp(
                    SlamWindup * (CurrentPhase == 3 ? 0.8f : 1.0f) /
                    FMath::Max(0.1f, AttackDuration), 0.0f, 1.0f);
                if (Alpha < Impact)
                {
                    // Coil low, then rise high before impact.
                    const float T = Smooth01(Alpha / FMath::Max(0.01f, Impact));
                    Position.Z += FMath::Lerp(-28.0f, 90.0f, T);
                    Position.X -= 38.0f * T;
                    AttackScale = 1.0f + 0.18f * T;
                }
                else
                {
                    const float T = Smooth01((Alpha - Impact) /
                        FMath::Max(0.01f, 1.0f - Impact));
                    // Snap down onto the ground, then slowly re-form.
                    Position.Z += FMath::Lerp(-94.0f, 0.0f, T);
                    Position.X += 35.0f * (1.0f - T);
                    AttackScale = FMath::Lerp(1.28f, 1.0f, T);
                }
            }
            else if (CurrentAttack == EBabyKingAttack::Swipe)
            {
                const float Wind = Smooth01(FMath::Min(1.0f, Alpha / 0.35f));
                const float Swing = Smooth01(FMath::Clamp((Alpha - 0.35f) / 0.25f, 0.0f, 1.0f));
                const float Return = Smooth01(FMath::Clamp((Alpha - 0.60f) / 0.40f, 0.0f, 1.0f));
                const float Side = bSwipeRightArm ? -1.0f : 1.0f;
                Position.Y += Side * (-75.0f * Wind + 175.0f * Swing - 100.0f * Return);
                Position.X += 55.0f * Swing * (1.0f - Return);
            }
            else if (CurrentAttack == EBabyKingAttack::GlobThrow)
            {
                const float Prep = Smooth01(FMath::Min(1.0f, Alpha / 0.55f));
                const float Release = Smooth01(FMath::Clamp((Alpha - 0.55f) / 0.25f, 0.0f, 1.0f));
                Position.X += -50.0f * Prep + 105.0f * Release;
                Position.Z += 35.0f * Prep - 35.0f * Release;
            }
            else if (CurrentAttack == EBabyKingAttack::Spin)
            {
                const float Angle = Clock * (SpinSpeed / 100.0f) + Index * 1.73f;
                Position.X += 35.0f * FMath::Cos(Angle);
                Position.Y += 35.0f * FMath::Sin(Angle);
                Position.Z += 12.0f * FMath::Sin(Clock * 15.0f + Index);
                AttackScale = 0.90f + 0.14f * FMath::Sin(Clock * 15.0f);
            }
            else if (CurrentAttack == EBabyKingAttack::Charge)
            {
                const float Coil = Smooth01(FMath::Min(1.0f, Alpha / 0.30f));
                const float Dash = Smooth01(FMath::Clamp((Alpha - 0.30f) / 0.47f, 0.0f, 1.0f));
                const float Recover = Smooth01(FMath::Clamp((Alpha - 0.77f) / 0.23f, 0.0f, 1.0f));
                Position.X += -45.0f * Coil + 95.0f * Dash - 50.0f * Recover;
                Position.Z += -35.0f * Coil + 35.0f * Recover;
            }
        }

        Part->SetRelativeLocation(Position * MassScale);
        Part->SetRelativeScale3D(RestScales[Index] * MassScale * AttackScale);
        Part->AddLocalRotation(FRotator(0.0f, 20.0f * DeltaTime, 0.0f));
    }

    const float Pulse = 0.68f + 0.10f * FMath::Sin(Clock * (bCoreExposed ? 15.0f : 7.0f));
    if (IsValid(CoreVisual))
    {
        CoreVisual->SetRelativeScale3D(FVector(Pulse * (bCoreExposed ? 1.5f : 1.0f)));
    }
    AnimateLimbs(DeltaTime);
}

void ABabyKing_Enemy::UpdateDeathVisuals(float DeltaTime)
{
    DeathElapsed += DeltaTime;
    const float T = Smooth01(DeathElapsed / 1.6f);
    if (IsValid(WarningDisc)) WarningDisc->SetVisibility(false);
    for (int32 Index = 0; Index < BodyGlobs.Num(); ++Index)
    {
        UStaticMeshComponent* Part = BodyGlobs[Index];
        if (!IsValid(Part) || !RestPositions.IsValidIndex(Index) || !RestScales.IsValidIndex(Index)) continue;
        const FVector Start = RestPositions[Index];
        const FVector End(Start.X * 1.35f, Start.Y * 1.35f, -123.0f + (Index % 3) * 5.0f);
        Part->SetRelativeLocation(FMath::Lerp(Start, End, T));
        Part->SetRelativeScale3D(RestScales[Index] * FMath::Lerp(1.0f, 0.6f, T));
    }
    // Collapse limb pieces with the body. Keep components for reuse in Blueprint.
    for (UStaticMeshComponent* Limb : {LeftUpperArm.Get(), LeftLowerArm.Get(), RightUpperArm.Get(),
        RightLowerArm.Get(), LeftHand.Get(), RightHand.Get(), LeftLeg.Get(), RightLeg.Get()})
    {
        if (IsValid(Limb)) Limb->SetVisibility(T < 0.95f);
    }
    if (IsValid(CoreVisual))
    {
        CoreVisual->SetRelativeLocation(FMath::Lerp(FVector(42.0f,0.0f,15.0f),
            FVector(50.0f,0.0f,-119.0f), T));
        CoreVisual->SetRelativeScale3D(FVector(FMath::Lerp(0.7f, 0.2f, T)));
    }
}

void ABabyKing_Enemy::Die_Implementation()
{
    if (IsDead()) return;
    bFightStarted = false;
    CancelQueuedCombo();
    bBossAttacking = false;
    bIsSpinning = false;
    bSlamWaveActive = false;
    DeathElapsed = 0.0f;
    if (IsValid(WarningDisc)) WarningDisc->SetVisibility(false);
    Super::Die_Implementation();
    OnBossDied();
}
