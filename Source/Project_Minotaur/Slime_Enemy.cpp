#include "Slime_Enemy.h"
#include "HospitalStatusComponent.h"
#include "PoisonDamageType.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/DamageType.h"
#include "Math/UnrealMathUtility.h"
#include "ProceduralMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "CollisionShape.h"
#include "DrawDebugHelpers.h"
#include "Materials/MaterialInterface.h"
#include "CollisionQueryParams.h"

namespace
{
    float BlendAlpha(float Rate, float Dt)
    {
        return 1.f - FMath::Exp(-FMath::Max(0.f, Rate) * Dt);
    }

    uint64 EdgeKey(int32 A, int32 B)
    {
        return (uint64(FMath::Min(A, B)) << 32) | uint64(FMath::Max(A, B));
    }
}

ASlime_Enemy::ASlime_Enemy()
{
    PrimaryActorTick.bCanEverTick = true;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SlimeRoot"));
    SetRootComponent(SceneRoot);

    SlimeCore = CreateDefaultSubobject<USphereComponent>(TEXT("SlimeCore"));
    SlimeCore->SetupAttachment(SceneRoot);
    SlimeCore->SetSphereRadius(25.f);
    // Explicit swept queries below control navigation. Do not let the core
    // or the visual body's hitboxes add a second movement constraint.
    SlimeCore->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SlimeCore->SetGenerateOverlapEvents(false);
    SlimeCore->SetCanEverAffectNavigation(false);

    BodyMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("ContinuousBody"));
    BodyMesh->SetupAttachment(SceneRoot);
    BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BodyMesh->SetCanEverAffectNavigation(false);

    BlockerFront = CreateDefaultSubobject<USphereComponent>(TEXT("BlockerFront"));
    BlockerMiddle = CreateDefaultSubobject<USphereComponent>(TEXT("BlockerMiddle"));
    BlockerRear = CreateDefaultSubobject<USphereComponent>(TEXT("BlockerRear"));
    for (USphereComponent* Blocker : {BlockerFront.Get(), BlockerMiddle.Get(), BlockerRear.Get()})
    {
        Blocker->SetupAttachment(SceneRoot);
        Blocker->SetSphereRadius(35.f);
        Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Blocker->SetCollisionObjectType(ECC_WorldDynamic);
        Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
        Blocker->SetGenerateOverlapEvents(false);
        Blocker->SetCanEverAffectNavigation(false);
    }
}

void ASlime_Enemy::BeginPlay()
{
    Super::BeginPlay();
    ResetSlimeShape();
}

AActor* ASlime_Enemy::ResolveTarget() const
{
    if (IsValid(TargetActor.Get())) return TargetActor.Get();
    return bFollowPlayerZero ? UGameplayStatics::GetPlayerPawn(this, 0) : nullptr;
}

void ASlime_Enemy::SetSlimeTarget(AActor* NewTarget)
{
    TargetActor = NewTarget;
    GroundVelocity = FVector::ZeroVector;
    ClearGroundDetour();
    ResetGroundRecovery();
}

void ASlime_Enemy::SetSlimeMovementEnabled(bool bEnabled)
{
    bMovementEnabled = bEnabled;
    if (!bEnabled) { GroundVelocity = FVector::ZeroVector; ClearGroundDetour(); ResetGroundRecovery(); }
}

bool ASlime_Enemy::SurfaceTrace(const FVector& Start, const FVector& End, FHitResult& Hit) const
{
    if (!GetWorld()) return false;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(SlimeSurface), bTraceComplexEnvironment, this);
    if (AActor* Target = ResolveTarget()) Params.AddIgnoredActor(Target);
    if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0)) Params.AddIgnoredActor(Player);
    const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, EnvironmentTraceChannel, Params);
    if (bDrawSurfaceProbes)
    {
        DrawDebugLine(GetWorld(), Start, End, bHit ? FColor::Green : FColor::Red, false, 0.06f);
    }
    return bHit;
}

bool ASlime_Enemy::VertexSweep(const FVector& Start, const FVector& End, FHitResult& Hit) const
{
    if (!GetWorld() || Start.Equals(End, 0.01)) return false;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(SlimeVertex), bTraceComplexEnvironment, this);
    if (AActor* Target = ResolveTarget()) Params.AddIgnoredActor(Target);
    if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0)) Params.AddIgnoredActor(Player);
    const FCollisionShape Shape = FCollisionShape::MakeSphere(FMath::Max(0.5f, VertexCollisionRadius));
    return GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity,
        EnvironmentTraceChannel, Shape, Params);
}

float ASlime_Enemy::GetNavigationRadius() const
{
    return FMath::Clamp(CoreRadius, 5.f, 150.f);
}

FVector ASlime_Enemy::CoreAt(const FVector& SurfacePoint, const FVector& Normal) const
{
    return SurfacePoint + Normal.GetSafeNormal() *
        (GetNavigationRadius() + FMath::Clamp(CoreSurfaceGap, 0.5f, 10.f));
}

bool ASlime_Enemy::SweepCore(const FVector& Start, const FVector& End, FHitResult& Hit) const
{
    if (!GetWorld() || Start.Equals(End, 0.001)) return false;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(SlimeCoreSweep), bTraceComplexEnvironment, this);
    if (AActor* Target = ResolveTarget()) Params.AddIgnoredActor(Target);
    if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0)) Params.AddIgnoredActor(Player);
    return GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity,
        EnvironmentTraceChannel, FCollisionShape::MakeSphere(GetNavigationRadius()), Params);
}

bool ASlime_Enemy::IsCoreFree(const FVector& Center) const
{
    if (!GetWorld()) return false;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(SlimeCoreOverlap), bTraceComplexEnvironment, this);
    if (AActor* Target = ResolveTarget()) Params.AddIgnoredActor(Target);
    if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0)) Params.AddIgnoredActor(Player);
    return !GetWorld()->OverlapBlockingTestByChannel(Center, FQuat::Identity,
        EnvironmentTraceChannel, FCollisionShape::MakeSphere(GetNavigationRadius()), Params);
}

bool ASlime_Enemy::CanMoveCoreTo(const FVector& SurfacePoint, const FVector& Normal) const
{
    const FVector Start = CoreAt(Contact, ContactNormal);
    const FVector End = CoreAt(SurfacePoint, Normal);
    FHitResult Hit;
    return IsCoreFree(End) && !SweepCore(Start, End, Hit);
}

bool ASlime_Enemy::FindGround()
{
    FHitResult Hit;
    const FVector Start = GetActorLocation() + FVector::UpVector * 30.f;
    if (!SurfaceTrace(Start, Start - FVector::UpVector * 700.f, Hit) || Hit.ImpactNormal.Z < 0.35)
        return false;
    if (!IsCoreFree(CoreAt(Hit.ImpactPoint, Hit.ImpactNormal))) return false;
    SetContact(Hit, false);
    return true;
}

void ASlime_Enemy::SetContact(const FHitResult& Hit, bool bDown)
{
    const FVector NewNormal = Hit.ImpactNormal.GetSafeNormal();
    if (NewNormal.IsNearlyZero() || NewNormal.Z < -0.30) return;
    if (FVector::DotProduct(ContactNormal, NewNormal) < 0.70)
        SurfaceChangeCooldown = 0.12f;
    Contact = Hit.ImpactPoint;
    ContactNormal = NewNormal;
    bClimbing = ContactNormal.Z < 0.55;
    bDescending = bClimbing && bDown;
}

bool ASlime_Enemy::TryCorner(const FVector& Candidate, const FVector& Direction,
    FHitResult& Hit, bool& bDown) const
{
    if (!bAllowWallClimbing || SurfaceChangeCooldown > 0.f) return false;
    const double Near = FMath::Clamp(double(ContactProbeHeight), 2.0, 12.0);
    if (bClimbing && !bDescending)
    {
        // Probe just inside the wall, then down onto the top. Limit the height
        // difference: a distant floor is not a valid crest.
        const FVector Inside = Candidate - ContactNormal * Near;
        const double Rise = FMath::Clamp(double(CrestProbeHeight), 10.0, 35.0);
        if (SurfaceTrace(Inside + FVector::UpVector * Rise,
                         Inside - FVector::UpVector * (Near + 4.0), Hit) &&
            Hit.ImpactNormal.Z > 0.65 &&
            FMath::Abs(Hit.ImpactPoint.Z - Contact.Z) <= Near + 8.0)
        {
            bDown = false;
            return true;
        }
    }
    else if (!bClimbing)
    {
        // Top of a box or furniture: the supporting floor ended. Find the
        // outside face a few centimeters below the lip, not far below it.
        const FVector Outside = Candidate + Direction * Near - ContactNormal * Near;
        if (SurfaceTrace(Outside, Outside - Direction * (Near * 2.5), Hit) &&
            Hit.ImpactNormal.Z >= -0.30 && Hit.ImpactNormal.Z < 0.55 &&
            FVector::DotProduct(Hit.ImpactNormal, Direction) > 0.45)
        {
            bDown = true;
            return true;
        }
    }
    return false;
}

void ASlime_Enemy::ClearGroundDetour()
{
    bFollowingWall = false;
    DetourNormal = FVector::ZeroVector;
    DetourStart = Contact;
    DetourClearTime = 0.f;
}

FVector ASlime_Enemy::GroundDetourDirection(const FVector& TargetLocation,
    const FVector& Desired, float Step, float Dt)
{
    if (Desired.IsNearlyZero()) return FVector::ZeroVector;
    // The sweep distance is measured from the sphere's surface, so this
    // clearance is extra room, not the sphere radius or full body width.
    const double Clearance = FMath::Clamp(double(CornerClearance), 1.0, 100.0);
    const double Look = Clearance + FMath::Max(double(CornerLookAhead), FMath::Max(10.0, double(Step) * 2.0));
    const FVector Start = CoreAt(Contact, ContactNormal);
    // Project the wall normal into the current support plane. This also works
    // on moderately sloped floors without making the center climb the wall.
    auto PlanarNormal = [&](const FHitResult& Hit)
    {
        return FVector::VectorPlaneProject(Hit.ImpactNormal, ContactNormal).GetSafeNormal();
    };
    auto WallHit = [&](const FVector& RayStart, const FVector& RayEnd, FHitResult& Hit)
    {
        return SweepCore(RayStart, RayEnd, Hit) &&
            FVector::DotProduct(Hit.ImpactNormal, ContactNormal) < 0.70 &&
            !PlanarNormal(Hit).IsNearlyZero();
    };
    auto AlongWall = [&](const FVector& Normal)
    {
        return FVector::CrossProduct(ContactNormal, Normal).GetSafeNormal() * double(WallFollowSide);
    };
    auto ClearDistance = [&](const FVector& Direction, double Distance)
    {
        FHitResult Test;
        if (WallHit(Start, Start + Direction * Distance, Test)) return double(Test.Distance);
        return Distance;
    };
    FHitResult DirectHit;
    const bool bDirectBlocked = WallHit(Start, Start + Desired * Look, DirectHit);
    if (!bFollowingWall)
    {
        if (!bDirectBlocked) return Desired;
        DetourNormal = PlanarNormal(DirectHit);
        const FVector Tangent = FVector::CrossProduct(ContactNormal, DetourNormal).GetSafeNormal();
        const double TestLength = FMath::Clamp(double(GetNavigationRadius()) * 4.0, 100.0, 300.0);
        // Pick the open side with the best target progress once; keep it until
        // the target is reachable or the wall changes direction.
        const double Left = ClearDistance(Tangent, TestLength) +
            FVector::DotProduct(Tangent, Desired) * TestLength * 0.5;
        const double Right = ClearDistance(-Tangent, TestLength) -
            FVector::DotProduct(Tangent, Desired) * TestLength * 0.5;
        WallFollowSide = Left >= Right ? 1 : -1;
        bFollowingWall = true;
        DetourStart = Contact;
    }
    else
    {
        // Don't switch between direct pursuit and detouring every frame.
        // Leave the wall only after advancing and obtaining a clear route to
        // the target's projection onto this floor (not to their camera).
        const FVector TargetOnPlane = Start + FVector::VectorPlaneProject(TargetLocation - Contact, ContactNormal);
        FHitResult TargetHit;
        const bool bClear = !bDirectBlocked &&
            FVector::DistSquared(Contact, DetourStart) >= FMath::Square(Clearance * 0.75) &&
            !WallHit(Start, TargetOnPlane, TargetHit);
        // Require sustained clearance so a single clear sample at a corner
        // cannot repeatedly switch the core between chase and wall-following.
        DetourClearTime = bClear ? DetourClearTime + Dt : 0.f;
        if (DetourClearTime >= 0.15f)
        {
            ClearGroundDetour();
            return Desired;
        }
    }

    FVector Tangent = AlongWall(DetourNormal);
    // At an inside corner the forward feeler meets a new wall. Keep the
    // same handedness, but follow the new wall's normal instead.
    FHitResult Ahead;
    if (WallHit(Start, Start + Tangent * Look, Ahead) &&
        FVector::DotProduct(PlanarNormal(Ahead), Tangent) < -0.30)
    {
        DetourNormal = PlanarNormal(Ahead);
        Tangent = AlongWall(DetourNormal);
    }
    // Maintain a small center clearance. At an outside corner, the side
    // feeler loses the wall; curve inward until the next face is found.
    FHitResult SideHit;
    const bool bHasSide = WallHit(Start, Start - DetourNormal * FMath::Max(Clearance * 2.5, 15.0), SideHit);
    FVector Direction;
    if (bHasSide)
    {
        const FVector SideNormal = PlanarNormal(SideHit);
        if (FVector::DotProduct(SideNormal, DetourNormal) > 0.35)
        {
            DetourNormal = SideNormal;
            Tangent = AlongWall(DetourNormal);
        }
        const double Correction = FMath::Clamp((Clearance - double(SideHit.Distance)) / FMath::Max(Clearance, 10.0), -0.45, 0.65);
        Direction = (Tangent + DetourNormal * Correction).GetSafeNormal();
    }
    else
    {
        Direction = (Tangent - DetourNormal * 0.65).GetSafeNormal();
        // A diagonal probe can see the next face around a convex corner.
        FHitResult CornerHit;
        if (WallHit(Start, Start + Direction * Look, CornerHit) &&
            FVector::DotProduct(PlanarNormal(CornerHit), Direction) < -0.25)
        {
            DetourNormal = PlanarNormal(CornerHit);
            Direction = AlongWall(DetourNormal);
        }
    }
    // Never deliberately step through the wall. Slide along a close face
    // instead; if even that is blocked, hold the anchor for this step.
    FHitResult CloseHit;
    const double StepCheck = double(Step) + 1.0;
    if (WallHit(Start, Start + Direction * StepCheck, CloseHit))
    {
        DetourNormal = PlanarNormal(CloseHit);
        Direction = AlongWall(DetourNormal);
        // The actual ground sweep below can slide along the obstacle instead
        // of discarding the entire movement step when this feeler hits.
    }
    if (bDrawDetour && GetWorld())
    {
        DrawDebugLine(GetWorld(), Start, Start + Direction * 80.0, FColor::Magenta, false, 0.08f, 0, 2.f);
        DrawDebugLine(GetWorld(), Start, Start + DetourNormal * 50.0, FColor::Orange, false, 0.08f);
    }
    return Direction;
}

bool ASlime_Enemy::TryGroundSlide(const FVector& Delta, FHitResult& Support) const
{
    if (Delta.IsNearlyZero()) return false;
    const FVector Start = CoreAt(Contact, ContactNormal);
    FVector Center = Start;
    FVector Remaining = Delta;
    const double Skin = 0.35;
    // Spend the remaining movement along a wall after first contact. Each
    // segment is sphere-swept; the visual body never drives navigation.
    for (int32 Pass = 0; Pass < 3 && !Remaining.IsNearlyZero(0.01); ++Pass)
    {
        FHitResult Hit;
        if (!SweepCore(Center, Center + Remaining, Hit))
        {
            Center += Remaining;
            break;
        }
        if (Hit.bStartPenetrating) break;
        const double Len = Remaining.Size();
        const FVector Travel = Remaining / Len;
        const double Advance = FMath::Clamp(double(Hit.Distance) - Skin, 0.0, Len);
        Center += Travel * Advance;
        FVector Rest = Remaining * (1.0 - Advance / Len);
        // Remove only the component going into the obstruction. Never use an
        // upward slide to escape a wall when pursuing a ground-level target.
        const FVector Wall = FVector::VectorPlaneProject(Hit.ImpactNormal, ContactNormal).GetSafeNormal();
        if (Wall.IsNearlyZero()) break;
        const double Into = FVector::DotProduct(Rest, Wall);
        if (Into < 0.0) Rest -= Wall * Into;
        else break;
        Remaining = FVector::VectorPlaneProject(Rest, ContactNormal);
    }
    if (Center.Equals(Start, 0.01)) return false;
    const double Depth = FMath::Clamp(double(SurfaceProbeDepth), 7.0, 18.0);
    const FVector Candidate = Contact + (Center - Start);
    if (!SurfaceTrace(Candidate + ContactNormal * Depth, Candidate - ContactNormal * Depth, Support)) return false;
    if (Support.ImpactNormal.Z < 0.55 ||
        FVector::DotProduct(Support.ImpactNormal, ContactNormal) < 0.85) return false;
    // Don't snap to a different floor or to the top of nearby furniture.
    const double HeightDelta = FMath::Abs(FVector::DotProduct(Support.ImpactPoint - Candidate, ContactNormal));
    if (HeightDelta > FMath::Max(1.0, Delta.Size() * 1.25)) return false;
    const FVector End = CoreAt(Support.ImpactPoint, Support.ImpactNormal);
    if (FVector::Distance(Center, End) > FMath::Max(2.0, Delta.Size() * 1.5)) return false;
    FHitResult FinalHit;
    return IsCoreFree(End) && !SweepCore(Center, End, FinalHit);
}

void ASlime_Enemy::ResetGroundRecovery()
{
    bRecoveryActive = false;
    RecoveryWaypoint = Contact;
    ProgressOrigin = Contact;
    ProgressTime = 0.f;
    ProgressExpected = 0.f;
    RecoveryWait = 0.f;
    RecoveryTimeLeft = 0.f;
    RecoveryAttempt = 0;
}

bool ASlime_Enemy::FindRecoveryWaypoint(const FVector& Desired)
{
    const FVector Start = CoreAt(Contact, ContactNormal);
    const FVector Fwd = FVector::VectorPlaneProject(Desired, ContactNormal).GetSafeNormal();
    if (Fwd.IsNearlyZero()) return false;
    const double Look = FMath::Clamp(double(RecoveryLookAhead), 20.0, 200.0);
    // Check a fan of alternate routes. No trial movements are committed.
    // Prefer longer, clear tangent paths and the current wall-follow side.
    const double Angles[] = {0., 30., -30., 60., -60., 90., -90., 120., -120., 150., -150., 180.};
    double BestScore = -1.e30;
    FVector Best = Contact;
    const FVector WallTangent = bFollowingWall ?
        FVector::CrossProduct(ContactNormal, DetourNormal).GetSafeNormal() * double(WallFollowSide) : FVector::ZeroVector;
    for (double Angle : Angles)
    {
        const FVector Dir = Fwd.RotateAngleAxis(Angle, ContactNormal).GetSafeNormal();
        FHitResult Hit;
        double Reach = Look;
        if (SweepCore(Start, Start + Dir * Reach, Hit))
        {
            if (Hit.bStartPenetrating) continue;
            Reach = FMath::Max(0.0, double(Hit.Distance) - 1.0);
        }
        if (Reach < 12.0) continue;
        // Validate the floor along the path in short segments. Never choose
        // a waypoint across a drop, on top of furniture, or through a wall.
        FVector LastSupport = Contact;
        FVector LastCore = Start;
        double SafeReach = 0.0;
        const int32 Samples = FMath::Max(1, FMath::CeilToInt(Reach / 10.0));
        for (int32 I = 1; I <= Samples; ++I)
        {
            const double D = Reach * double(I) / double(Samples);
            const FVector Candidate = Contact + Dir * D;
            FHitResult Support;
            if (!SurfaceTrace(Candidate + ContactNormal * 12.0,
                              Candidate - ContactNormal * 12.0, Support) ||
                Support.ImpactNormal.Z < 0.55 ||
                FVector::DotProduct(Support.ImpactNormal, ContactNormal) < 0.85 ||
                FMath::Abs(FVector::DotProduct(Support.ImpactPoint - Candidate, ContactNormal)) > 5.0)
                break;
            const FVector NextCore = CoreAt(Support.ImpactPoint, Support.ImpactNormal);
            FHitResult SegmentHit;
            if (SweepCore(LastCore, NextCore, SegmentHit) || !IsCoreFree(NextCore)) break;
            LastSupport = Support.ImpactPoint;
            LastCore = NextCore;
            SafeReach = D;
        }
        if (SafeReach < 12.0) continue;
        // On repeated failures, reduce forward bias to permit backing out.
        const double ForwardBias = RecoveryAttempt > 1 ? 0.05 : 0.30;
        const double Score = SafeReach * (1.0 + ForwardBias * FVector::DotProduct(Dir, Fwd)
            + 0.12 * FVector::DotProduct(Dir, WallTangent));
        if (Score > BestScore) { BestScore = Score; Best = LastSupport; }
    }
    if (BestScore < -1.e20) return false;
    RecoveryWaypoint = Best;
    bRecoveryActive = true;
    RecoveryTimeLeft = float(FVector::Distance(Contact, Best) /
        FMath::Max(5.f, CrawlSpeed)) * 3.f + 1.f;
    ProgressOrigin = Contact;
    ProgressTime = ProgressExpected = 0.f;
    GroundVelocity = FVector::ZeroVector;
    if (bDrawRecovery && GetWorld())
        DrawDebugSphere(GetWorld(), RecoveryWaypoint + ContactNormal * 8.0, 7.f, 12, FColor::Green, false, RecoveryTimeLeft);
    return true;
}

bool ASlime_Enemy::GetRecoveryDirection(const FVector& Desired, float Step, float Dt, FVector& OutDirection)
{
    OutDirection = FVector::ZeroVector;
    if (RecoveryWait > 0.f)
    {
        RecoveryWait = FMath::Max(0.f, RecoveryWait - Dt);
        GroundVelocity = FVector::ZeroVector;
        return true; // remain still; do not repeatedly test and push
    }
    if (bRecoveryActive)
    {
        RecoveryTimeLeft -= Dt;
        const FVector ToWaypoint = FVector::VectorPlaneProject(RecoveryWaypoint - Contact, ContactNormal);
        if (ToWaypoint.Size() <= FMath::Max(2.0, double(Step)))
        {
            bRecoveryActive = false;
            ProgressOrigin = Contact;
            ProgressTime = ProgressExpected = 0.f;
            RecoveryAttempt = 0;
            ClearGroundDetour(); // re-evaluate only after finishing the escape
            return false;
        }
        if (RecoveryTimeLeft <= 0.f)
        {
            bRecoveryActive = false;
            RecoveryWait = FMath::Max(0.1f, RecoveryRetryDelay);
            ProgressOrigin = Contact;
            ProgressTime = FMath::Clamp(StuckDetectionTime, 0.2f, 3.f);
            ProgressExpected = FMath::Max(1.f, Step);
            GroundVelocity = FVector::ZeroVector;
            return true;
        }
        OutDirection = ToWaypoint.GetSafeNormal();
        return true;
    }
    if (ProgressTime < FMath::Clamp(StuckDetectionTime, 0.2f, 3.f)) return false;
    const double NetProgress = FVector::Distance(Contact, ProgressOrigin);
    const bool bStalled = NetProgress < FMath::Max(1.0, double(ProgressExpected) * 0.22);
    ProgressOrigin = Contact;
    ProgressTime = ProgressExpected = 0.f;
    if (!bStalled) { RecoveryAttempt = 0; return false; }
    ++RecoveryAttempt;
    if (FindRecoveryWaypoint(Desired))
        OutDirection = FVector::VectorPlaneProject(RecoveryWaypoint - Contact, ContactNormal).GetSafeNormal();
    else
    {
        // No physically clear route: stop and retry after a cooldown.
        RecoveryWait = FMath::Max(0.1f, RecoveryRetryDelay);
        ProgressTime = FMath::Clamp(StuckDetectionTime, 0.2f, 3.f);
        ProgressExpected = FMath::Max(1.f, Step);
        GroundVelocity = FVector::ZeroVector;
        if (bDrawRecovery && GetWorld())
            DrawDebugSphere(GetWorld(), CoreAt(Contact, ContactNormal), GetNavigationRadius(), 16, FColor::Orange, false, RecoveryWait);
    }
    return true;
}

void ASlime_Enemy::RecordGroundProgress(float Step, float Dt)
{
    ProgressTime += Dt;
    ProgressExpected += Step;
    if (bRecoveryActive && ProgressTime >= FMath::Clamp(StuckDetectionTime, 0.2f, 3.f))
    {
        if (FVector::Distance(Contact, ProgressOrigin) < FMath::Max(1.0, double(ProgressExpected) * 0.15))
        {
            // A moving obstacle may block the committed route. Do not pick
            // another direction every frame: stop, then perform a fresh fan.
            bRecoveryActive = false;
            RecoveryWait = FMath::Max(0.1f, RecoveryRetryDelay);
            GroundVelocity = FVector::ZeroVector;
            ProgressOrigin = Contact;
            ProgressTime = FMath::Clamp(StuckDetectionTime, 0.2f, 3.f);
            ProgressExpected = FMath::Max(1.f, Step);
        }
        else
        {
            ProgressOrigin = Contact;
            ProgressTime = ProgressExpected = 0.f;
        }
    }
}

void ASlime_Enemy::MoveContact(float Dt)
{
    // MoveContactStep emits a raw movement signal. Filter it separately from
    // the actual collision core, so the large envelope does not hop each time
    // a short obstacle probe pauses or redirects a single movement step.
    MoveContactStep(Dt);
    const FVector WantedMotion = MovementDirection * double(MoveAmount);
    FilteredBodyMotion = FMath::Lerp(FilteredBodyMotion, WantedMotion,
        double(BlendAlpha(BodyMotionResponse, Dt)));
    MoveAmount = float(FMath::Clamp(FilteredBodyMotion.Size(), 0.0, 1.0));
    MovementDirection = FilteredBodyMotion.GetSafeNormal();
    if (MoveAmount > 0.03f && !MovementDirection.IsNearlyZero())
        LastMoveDirection = MovementDirection;
    if (WantedMotion.IsNearlyZero())
        GroundVelocity *= FMath::Exp(-FMath::Max(1.f, CornerSteeringResponse) * Dt);
}

void ASlime_Enemy::MoveContactStep(float Dt)
{
    MoveAmount = 0.f;
    MovementDirection = FVector::ZeroVector;
    SurfaceChangeCooldown = FMath::Max(0.f, SurfaceChangeCooldown - Dt);
    Anticipation *= FMath::Exp(-6.f * Dt);
    if (!bMovementEnabled || !bSurfaceReady) return;
    AActor* Target = ResolveTarget();
    if (!IsValid(Target)) return;
    const FVector ToTarget = Target->GetActorLocation() - Contact;
    const FVector Projected = FVector::VectorPlaneProject(ToTarget, ContactNormal);
    const bool bGroundDetour = bPreferGroundDetours && !bClimbing &&
        ToTarget.Z < FMath::Max(0.f, ClimbTargetHeight);
    if (!bGroundDetour) { ClearGroundDetour(); ResetGroundRecovery(); }
    const double Near = FMath::Clamp(double(ContactProbeHeight), 2.0, 12.0);
    FHitResult Hit;
    if (!bClimbing && Projected.Size() <= FMath::Max(0.f, StopDistance))
    {
        // Do not stop on the opposite side of a wall or beneath a raised target.
        const FVector Eye = Contact + ContactNormal * FMath::Max(12.f, BodyHalfHeight * 0.5f);
        const bool bBlocked = SurfaceTrace(Eye, Target->GetActorLocation(), Hit);
        if (!bBlocked && FMath::Abs(FVector::DotProduct(ToTarget, ContactNormal)) < 150.0)
        {
            ClearGroundDetour();
            ResetGroundRecovery();
            GroundVelocity = FVector::ZeroVector;
            return;
        }
    }

    FVector Direction = Projected.GetSafeNormal();
    if (bClimbing)
    {
        const FVector Up = FVector::VectorPlaneProject(FVector::UpVector, ContactNormal).GetSafeNormal();
        const bool bTargetBelow = bPreferGroundDetours && ToTarget.Z < -35.0;
        if (bDescending || bTargetBelow)
        {
            Direction = -Up;
            bDescending = true;
        }
        else
        {
            const FVector Across = FVector::VectorPlaneProject(Projected, Up).GetSafeNormal();
            Direction = (Up + Across * FMath::Clamp(WallSteering, 0.f, 1.f)).GetSafeNormal();
        }
    }
    // An elevated target can stand directly above our anchor. Keep seeking
    // the last approach direction instead of stopping at a zero tangent.
    if (Direction.IsNearlyZero() && !bClimbing && ToTarget.Z > 150.0)
        Direction = FVector::VectorPlaneProject(LastMoveDirection, ContactNormal).GetSafeNormal();
    if (Direction.IsNearlyZero()) return;
    // Limit each contact step so high Blueprint speeds cannot skip thin edges.
    const float Step = FMath::Min(8.f, FMath::Max(0.f, bClimbing ? ClimbSpeed : CrawlSpeed) * Dt);
    if (Step < KINDA_SMALL_NUMBER) return;
    if (bGroundDetour)
    {
        FVector RecoveryDirection;
        const bool bHandledRecovery = GetRecoveryDirection(Direction, Step, Dt, RecoveryDirection);
        Direction = bHandledRecovery ? RecoveryDirection :
            GroundDetourDirection(Target->GetActorLocation(), Direction, Step, Dt);
        if (Direction.IsNearlyZero()) return;
    }
    const FVector Old = Contact;
    const FVector OldNormal = ContactNormal;
    FVector GroundDelta = Direction * Step;
    if (bGroundDetour)
    {
        const FVector DesiredVelocity = Direction * (double(Step) / FMath::Max(0.001f, Dt));
        GroundVelocity = FVector::VectorPlaneProject(GroundVelocity, ContactNormal);
        GroundVelocity = FMath::Lerp(GroundVelocity, DesiredVelocity,
            double(BlendAlpha(CornerSteeringResponse, Dt)));
        GroundDelta = (GroundVelocity * Dt).GetClampedToMaxSize(Step);
        if (!GroundDelta.IsNearlyZero()) Direction = GroundDelta.GetSafeNormal();
    }
    else GroundVelocity = FVector::ZeroVector;
    const FVector Candidate = Contact + Direction * Step;
    const FVector Start = Contact + ContactNormal * Near;

    // A body-sized feeler provides gradual compression before the anchor reaches
    // the obstacle. It NEVER teleports the anchor to the far hit.
    const double Radius = FMath::Max(double(BodyLength)*0.5, double(BodyHalfWidth));
    const double LookAhead = FMath::Max(double(ObstacleProbeDistance), Radius * 0.80);
    if (SurfaceTrace(Start, Start + Direction * LookAhead, Hit) &&
        FVector::DotProduct(Hit.ImpactNormal, Direction) < -0.45)
    {
        AnticipatedNormal = Hit.ImpactNormal.GetSafeNormal();
        const float Wanted = float(FMath::Clamp(1.0 - Hit.Distance / LookAhead, 0.0, 1.0));
        Anticipation = FMath::Lerp(Anticipation, Wanted, BlendAlpha(5.f, Dt));
    }

    if (bGroundDetour)
    {
        FHitResult Support;
        // One swept movement attempt per step. No sudden alternate heading.
        // If it fails, the progress monitor will select a committed waypoint.
        const bool bGroundMoved = TryGroundSlide(GroundDelta, Support);
        if (bGroundMoved)
        {
            SetContact(Support, false);
            const FVector Actual = Contact - Old;
            MovementDirection = Actual.GetSafeNormal();
            MoveAmount = FMath::Clamp(float(Actual.Size()) / FMath::Max(Step, 0.1f), 0.f, 1.f);
            // Keep the steering state consistent with motion that was actually
            // possible, rather than accumulating velocity into the obstacle.
            GroundVelocity = FMath::Lerp(GroundVelocity, Actual / FMath::Max(0.001f, Dt), 0.35);
        }
        else
        {
            // Remove blocked steering momentum without moving the mesh.
            GroundVelocity *= FMath::Exp(-12.f * Dt);
        }
        RecordGroundProgress(Step, Dt);
        return;
    }

    bool bMoved = false;
    // A sphere, not a ray at the floor, determines when the core reaches a wall.
    // Elevated targets can still trigger a local support change.
    const FVector SphereStart = CoreAt(Contact, ContactNormal);
    if (SweepCore(SphereStart, SphereStart + Direction * (Step + 1.0), Hit) &&
        FVector::DotProduct(Hit.ImpactNormal, Direction) < -0.45 &&
        FVector::DotProduct(Hit.ImpactNormal, ContactNormal) < 0.70)
    {
        if (Hit.ImpactNormal.Z < -0.30 ||
            ((!bAllowWallClimbing || bGroundDetour) && Hit.ImpactNormal.Z < 0.55)) return;
        if (SurfaceChangeCooldown <= 0.f && !Hit.bStartPenetrating &&
            CanMoveCoreTo(Hit.ImpactPoint, Hit.ImpactNormal))
        {
            SetContact(Hit, false);
            bMoved = true;
        }
        else return;
    }

    if (!bMoved)
    {
        // Only accept a nearby point with a compatible surface normal. A long
        // probe can find the opposite face of thin furniture or another floor.
        const double Depth = FMath::Clamp(double(SurfaceProbeDepth), Near + 1.0, 18.0);
        if (SurfaceTrace(Candidate + ContactNormal * Depth,
                         Candidate - ContactNormal * Depth, Hit) &&
            FVector::DotProduct(Hit.ImpactNormal, ContactNormal) > 0.65 &&
            FVector::Distance(Hit.ImpactPoint, Candidate) <= Depth &&
            CanMoveCoreTo(Hit.ImpactPoint, Hit.ImpactNormal))
        {
            SetContact(Hit, bDescending);
            bMoved = true;
        }
    }
    if (!bMoved)
    {
        bool bDown = false;
        if (TryCorner(Candidate, Direction, Hit, bDown) &&
            CanMoveCoreTo(Hit.ImpactPoint, Hit.ImpactNormal))
        {
            SetContact(Hit, bDown);
            bMoved = true;
        }
    }
    if (bMoved)
    {
        MovementDirection = (Contact - Old).GetSafeNormal();
        MoveAmount = FMath::Clamp(float(FVector::Distance(Old, Contact)) / FMath::Max(Step, 0.1f), 0.f, 1.f);
        // A corner is a change of support, not a damage impact. No stiffening.
        if (FVector::DotProduct(OldNormal, ContactNormal) < 0.70) MoveAmount *= 0.35f;
    }
}

void ASlime_Enemy::UpdateFrame(float Dt)
{
    // Parallel transport the old frame by a small rotation: no yaw toward the
    // player and no singularity when the old forward axis meets a wall normal.
    const FVector OldNormal = ShapeNormal;
    const FQuat FullRotation = FQuat::FindBetweenNormals(OldNormal, ContactNormal);
    const double Angle = FullRotation.GetAngle();
    const double Fraction = Angle > 0.0001 ? FMath::Min(1.0,
        double(FMath::Max(0.1f, SurfaceTurnSpeed) * Dt) / Angle) : 1.0;
    const FQuat Turn = FQuat::Slerp(FQuat::Identity, FullRotation, Fraction).GetNormalized();
    ShapeNormal = Turn.RotateVector(OldNormal).GetSafeNormal();
    Forward = FVector::VectorPlaneProject(Turn.RotateVector(Forward), ShapeNormal).GetSafeNormal();
    Side = FVector::CrossProduct(ShapeNormal, Forward).GetSafeNormal();
    Forward = FVector::CrossProduct(Side, ShapeNormal).GetSafeNormal();
    VisualContact = FMath::Lerp(VisualContact, Contact, BlendAlpha(AdhesionSpeed, Dt));

    // The actor and its navigation sphere share a single world-space center.
    // The world-space soft body is free to lag and deform around this point.
    Core = CoreAt(Contact, ContactNormal);
    if (SlimeCore) SlimeCore->SetSphereRadius(GetNavigationRadius(), false);
    SetActorLocation(Core, false, nullptr, ETeleportType::TeleportPhysics);
    if (bDrawCore && GetWorld())
        DrawDebugSphere(GetWorld(), Core, GetNavigationRadius(), 24, FColor::Cyan, false, 0.10f, 0, 1.5f);
    if (bDrawContact && GetWorld())
    {
        DrawDebugSphere(GetWorld(), Contact, 7.f, 10, FColor::Cyan, false, 0.08f);
        DrawDebugLine(GetWorld(), Contact, Contact + ContactNormal * 45.f, FColor::Yellow, false, 0.08f);
    }
}

void ASlime_Enemy::BuildTopology()
{
    UnitVertices.Reset();
    Triangles.Reset();
    Edges.Reset();
    const double G = (1.0 + FMath::Sqrt(5.0)) * 0.5;
    UnitVertices = {
        FVector(-1,G,0), FVector(1,G,0), FVector(-1,-G,0), FVector(1,-G,0),
        FVector(0,-1,G), FVector(0,1,G), FVector(0,-1,-G), FVector(0,1,-G),
        FVector(G,0,-1), FVector(G,0,1), FVector(-G,0,-1), FVector(-G,0,1)
    };
    for (FVector& V : UnitVertices) V.Normalize();
    Triangles = {0,11,5, 0,5,1, 0,1,7, 0,7,10, 0,10,11,
        1,5,9, 5,11,4, 11,10,2, 10,7,6, 7,1,8,
        3,9,4, 3,4,2, 3,2,6, 3,6,8, 3,8,9,
        4,9,5, 2,4,11, 6,2,10, 8,6,7, 9,8,1};

    for (int32 Level = 0; Level < FMath::Clamp(MeshSubdivisions, 1, 3); ++Level)
    {
        TMap<uint64, int32> Midpoints;
        auto Mid = [&](int32 A, int32 B) -> int32
        {
            const uint64 Key = EdgeKey(A, B);
            if (const int32* Existing = Midpoints.Find(Key)) return *Existing;
            const FVector V = (UnitVertices[A] + UnitVertices[B]).GetSafeNormal();
            const int32 Index = UnitVertices.Add(V);
            Midpoints.Add(Key, Index);
            return Index;
        };
        TArray<int32> Next;
        Next.Reserve(Triangles.Num() * 4);
        for (int32 I = 0; I < Triangles.Num(); I += 3)
        {
            const int32 A = Triangles[I], B = Triangles[I+1], C = Triangles[I+2];
            const int32 AB = Mid(A,B), BC = Mid(B,C), CA = Mid(C,A);
            Next.Append({A,AB,CA, B,BC,AB, C,CA,BC, AB,BC,CA});
        }
        Triangles = MoveTemp(Next);
    }

    // PMC's winding and normal convention: (C-A) cross (B-A) faces outward.
    TSet<uint64> Seen;
    for (int32 I = 0; I < Triangles.Num(); I += 3)
    {
        const FVector A = UnitVertices[Triangles[I]];
        const FVector B = UnitVertices[Triangles[I+1]];
        const FVector C = UnitVertices[Triangles[I+2]];
        if (FVector::DotProduct(FVector::CrossProduct(C-A, B-A), A+B+C) < 0.0)
            Swap(Triangles[I+1], Triangles[I+2]);
        for (int32 J = 0; J < 3; ++J)
        {
            const int32 X = Triangles[I+J], Y = Triangles[I+(J+1)%3];
            const uint64 Key = EdgeKey(X,Y);
            if (Seen.Contains(Key)) continue;
            Seen.Add(Key);
            FEdge Edge;
            Edge.A = X;
            Edge.B = Y;
            Edges.Add(Edge);
        }
    }

    InitialUnitVertices = UnitVertices;
    FlowNeighbors.Reset();
    FlowNeighbors.SetNum(UnitVertices.Num());
    FlowFaces.Reset();
    FlowFaces.SetNum(UnitVertices.Num());
    for (const FEdge& E : Edges)
    {
        FlowNeighbors[E.A].Add(E.B);
        FlowNeighbors[E.B].Add(E.A);
    }
    for (int32 I = 0; I < Triangles.Num(); I += 3)
        for (int32 J = 0; J < 3; ++J)
            FlowFaces[Triangles[I+J]].Add(I);

    Positions.SetNumZeroed(UnitVertices.Num());
    Velocities.Init(FVector::ZeroVector, UnitVertices.Num());
    Goals.SetNumZeroed(UnitVertices.Num());
    UVs.SetNum(UnitVertices.Num());
    Colors.Init(FLinearColor::White, UnitVertices.Num());
    for (int32 I = 0; I < UnitVertices.Num(); ++I)
    {
        const FVector& V = UnitVertices[I];
        // Planar coordinates avoid a split seam in the closed simulation mesh.
        // Use a triplanar material if you want texture detail on vertical sides.
        UVs[I] = FVector2D((V.X+1.0)*0.5, (V.Y+1.0)*0.5);
    }
}

void ASlime_Enemy::MakeGoals(float Dt)
{
    Phase += FMath::Max(0.f, WobbleFrequency) * Dt * 2.f * PI;
    const float Rigidity = IsStiffened() ? 0.20f : 1.f;
    const double Stretch = 1.0 + FMath::Clamp(MovementStretch, 0.f, 0.75f) * MoveAmount * Rigidity;
    const double S = FMath::Clamp(ObstacleSquash, 0.f, 1.f);
    // Compress along contacted axes and redistribute into less obstructed axes.
    double X = 1.0 - S * Squash.X;
    double Y = 1.0 - S * Squash.Y;
    double Z = 1.0 - S * Squash.Z;
    const double Restore = FMath::Clamp(FMath::Pow(FMath::Max(0.1, X*Y*Z), -1.0/6.0), 1.0, 1.12);
    X *= Restore; Y *= Restore; Z *= Restore;
    const double RX = FMath::Max(10.f, BodyLength * 0.5f) * X;
    const double RY = FMath::Max(10.f, BodyHalfWidth) * Y;
    const double RZ = FMath::Max(10.f, BodyHalfHeight) * Z;
    // Stretch along actual travel without rotating the vertex labels or UVs.
    const FVector Flow = FVector::VectorPlaneProject(LastMoveDirection, ShapeNormal).GetSafeNormal();
    const double EffectiveStretch = Flow.IsNearlyZero() ? 1.0 : Stretch;
    const double Transverse = 1.0 / FMath::Sqrt(EffectiveStretch);
    const double Clearance = FMath::Max(double(SurfaceGap), double(VertexCollisionRadius) + 0.5);
    const double Rim = FMath::Clamp(double(RimHeight), 1.0, 30.0);
    const double DomePower = FMath::Clamp(double(DomeProfilePower), 1.0, 3.0);
    // The sphere remains the sole navigation anchor. Shift the reference
    // envelope behind it, rather than moving/rotating the mesh or its vertices.
    // Use the radius along the actual travel axis, including current squash
    // and stretch. Leave room for the navigation sphere in the leading skirt.
    FVector WantedOffset = FVector::ZeroVector;
    if (!Flow.IsNearlyZero() && bMovementEnabled)
    {
        const double FX = FVector::DotProduct(Flow, Forward) / RX;
        const double FY = FVector::DotProduct(Flow, Side) / RY;
        const double FlowRadius = EffectiveStretch /
            FMath::Sqrt(FMath::Max(1.e-10, FX*FX + FY*FY));
        // During a blocked retry, do not keep pulling a giant body forward
        // solely because an obstacle remains in the anticipatory feeler.
        const float Drive = RecoveryWait > 0.f ? MoveAmount :
            FMath::Max(MoveAmount, FMath::Max(Obstruction, Anticipation));
        const double Activity = FMath::Clamp(double(Drive), 0.0, 1.0);
        const double FrontRoom = 2.0 * double(GetNavigationRadius()) + Clearance;
        const double MaxOffset = FMath::Max(0.0, FlowRadius - FrontRoom);
        const double Requested = FMath::Min(MaxOffset, FlowRadius *
            FMath::Clamp(double(CoreLeadFraction), 0.0, 0.85) * Activity);
        // VisualContact already lags behind the collision anchor. Avoid adding
        // the same lag twice when choosing the rearward displacement.
        const double ExistingLag = FMath::Max(0.0, FVector::DotProduct(Contact - VisualContact, Flow));
        WantedOffset = -Flow * FMath::Max(0.0, Requested - ExistingLag);
    }
    // MakeGoals is called again with Dt=0 by adaptive vertex redistribution.
    // Advance this state only once per actual simulation step.
    if (Dt > 0.f)
    {
        BodyLeadOffset = FMath::Lerp(BodyLeadOffset, WantedOffset,
            double(BlendAlpha(FMath::Clamp(CoreLeadResponse, 0.1f, 20.f), Dt)));
    }
    // Keep the lead offset on the current visual support plane during climbing.
    BodyLeadOffset = FVector::VectorPlaneProject(BodyLeadOffset, ShapeNormal);
    const FVector Base = VisualContact + BodyLeadOffset + ShapeNormal * Clearance;
    for (int32 I = 0; I < UnitVertices.Num(); ++I)
    {
        const FVector U = UnitVertices[I];
        const double Wave = Rigidity * FMath::Max(0.f, WobbleAmplitude) * (0.65 *
            FMath::Sin(Phase + U.X*2.4 + U.Y*1.6) + 0.35 * FMath::Sin(Phase*0.67 - U.Y*3.0));

        // Remap the closed sphere into a puddle: the entire lower hemisphere
        // becomes a shallow underside, and the equator is just above the floor.
        // The top hemisphere is a dome tapering smoothly down to that same rim.
        const double Top = FMath::Pow(FMath::Max(0.0, U.Z), DomePower);
        const double HeightAboveBase = U.Z >= 0.0
            ? Rim + RZ * 1.4 * Transverse * Top
            : Rim * (1.0 + U.Z);
        const FVector Planar = Forward * (U.X * RX) + Side * (U.Y * RY);
        const FVector AlongFlow = Flow * FVector::DotProduct(Planar, Flow);
        const FVector Stretched = Planar * Transverse + AlongFlow * (EffectiveStretch - Transverse);
        const FVector RimDirection = (Forward*U.X + Side*U.Y).GetSafeNormal();
        const double RimWave = Wave * FMath::Sqrt(FMath::Max(0.0, 1.0-U.Z*U.Z));
        // Vertical wobble fades out completely near the rim and underside.
        const double HeightWave = Wave * Top * 0.30;
        Goals[I] = Base + Stretched + RimDirection * RimWave
            + ShapeNormal * FMath::Max(0.0, HeightAboveBase + HeightWave);
    }
}

bool ASlime_Enemy::IsFlowCoordinateValid(int32 Index, const FVector& Candidate) const
{
    // The reference mesh must stay a well-shaped, consistently oriented sphere.
    // Original coordinates define quality limits only, not desired locations.
    for (int32 Neighbor : FlowNeighbors[Index])
    {
        const double OriginalLength = FVector::Distance(InitialUnitVertices[Index], InitialUnitVertices[Neighbor]);
        const double Length = FVector::Distance(Candidate, UnitVertices[Neighbor]);
        if (Length < OriginalLength * 0.45 || Length > OriginalLength * 1.85)
            return false;
    }
    for (int32 Face : FlowFaces[Index])
    {
        const int32 A = Triangles[Face], B = Triangles[Face+1], C = Triangles[Face+2];
        const FVector VA = A == Index ? Candidate : UnitVertices[A];
        const FVector VB = B == Index ? Candidate : UnitVertices[B];
        const FVector VC = C == Index ? Candidate : UnitVertices[C];
        const double Original = FVector::DotProduct(InitialUnitVertices[A],
            FVector::CrossProduct(InitialUnitVertices[B], InitialUnitVertices[C]));
        if (FMath::Abs(Original) < 1.e-8) return false;
        const double SignedAreaRatio = FVector::DotProduct(VA, FVector::CrossProduct(VB, VC)) / Original;
        if (SignedAreaRatio < 0.25 || SignedAreaRatio > 3.5) return false;
    }
    return true;
}

void ASlime_Enemy::RedistributeVertices(float Dt)
{
    if (!bAdaptiveVertexFlow || Dt <= 0.f || UnitVertices.Num() != Positions.Num() ||
        FlowNeighbors.Num() != UnitVertices.Num() || IsStiffened()) return;
    const double FlowAlpha = BlendAlpha(FMath::Clamp(VertexFlowRate, 0.f, 20.f), Dt);
    const double SpreadAlpha = BlendAlpha(FMath::Clamp(VertexRedistributionRate, 0.f, 5.f), Dt);
    if (FlowAlpha <= 0.0 && SpreadAlpha <= 0.0) return;

    // Use a snapshot for local differential estimates. Accept candidate moves
    // sequentially against the CURRENT reference mesh to avoid face inversion.
    const TArray<FVector> Old = UnitVertices;
    const TArray<FVector> RawGoals = Goals;
    for (int32 I = 0; I < Old.Num(); ++I)
    {
        const TArray<int32>& Neighbors = FlowNeighbors[I];
        if (Neighbors.Num() < 3) continue;
        const FVector U = Old[I];
        const FVector Axis = FMath::Abs(U.Z) < 0.9 ? FVector::UpVector : FVector::RightVector;
        const FVector T1 = FVector::CrossProduct(Axis, U).GetSafeNormal();
        const FVector T2 = FVector::CrossProduct(U, T1).GetSafeNormal();
        double XX = 0.0, XY = 0.0, YY = 0.0, MinEdge = 10.0;
        FVector DX = FVector::ZeroVector, DY = FVector::ZeroVector, Mean = FVector::ZeroVector;
        for (int32 J : Neighbors)
        {
            const FVector Delta = Old[J] - U;
            const double X = FVector::DotProduct(Delta, T1), Y = FVector::DotProduct(Delta, T2);
            const FVector GoalDelta = RawGoals[J] - RawGoals[I];
            XX += X*X; XY += X*Y; YY += Y*Y;
            DX += GoalDelta*X; DY += GoalDelta*Y;
            Mean += Old[J];
            MinEdge = FMath::Min(MinEdge, Delta.Size());
        }
        const double RefDet = XX*YY-XY*XY;
        if (RefDet < 1.e-10) continue;
        const FVector J1 = (DX*YY-DY*XY)/RefDet;
        const FVector J2 = (DY*XX-DX*XY)/RefDet;
        // Damped least squares: find the local surface coordinates whose goal
        // is closer to the actual fluid vertex. No permanent angular tether.
        const FVector Error = Positions[I] - RawGoals[I];
        const double A = J1.SizeSquared(), B = FVector::DotProduct(J1,J2), C = J2.SizeSquared();
        const double Regularizer = FMath::Max(1.0, (A+C)*0.015);
        const double AA = A+Regularizer, CC = C+Regularizer;
        const double Det = AA*CC-B*B;
        FVector Drift = FVector::ZeroVector;
        if (Det > 1.e-8)
        {
            const double R1 = FVector::DotProduct(J1,Error), R2 = FVector::DotProduct(J2,Error);
            Drift = T1*((CC*R1-B*R2)/Det) + T2*((AA*R2-B*R1)/Det);
        }
        // Neighbor relaxation distributes samples without returning them to the
        // old sphere labels. It leaves the geometric surface goals intact.
        const FVector Spread = FVector::VectorPlaneProject(Mean/double(Neighbors.Num())-U,U);
        const FVector Change = (Drift*FlowAlpha + Spread*SpreadAlpha)
            .GetClampedToMaxSize(MinEdge*0.20);
        if (Change.ContainsNaN() || Change.IsNearlyZero()) continue;
        for (int32 Attempt = 0; Attempt < 4; ++Attempt)
        {
            const double Scale = 1.0 / double(1 << Attempt);
            const FVector Candidate = (U + Change*Scale).GetSafeNormal();
            if (!Candidate.IsNearlyZero() && IsFlowCoordinateValid(I,Candidate))
            {
                UnitVertices[I] = Candidate;
                break;
            }
        }
    }
    // Update only goals, not world-space positions or velocity. Consequently a
    // reparameterization cannot teleport the body or add collision impulses.
    MakeGoals(0.f);
}

float ASlime_Enemy::MeasureVolume() const
{
    double Volume = 0.0;
    for (int32 I = 0; I < Triangles.Num(); I += 3)
    {
        const FVector A = Positions[Triangles[I]] - Core;
        const FVector B = Positions[Triangles[I+1]] - Core;
        const FVector C = Positions[Triangles[I+2]] - Core;
        Volume += FVector::DotProduct(A, FVector::CrossProduct(B,C));
    }
    return float(FMath::Abs(Volume) / 6.0);
}

void ASlime_Enemy::SolveEdges(float Stiffness)
{
    for (const FEdge& E : Edges)
    {
        const FVector Delta = Positions[E.B] - Positions[E.A];
        const double Length = Delta.Size();
        if (Length < 0.001) continue;
        const FVector Correction = (Delta * ((Length-E.RestLength)/Length * 0.5 * Stiffness)).GetClampedToMaxSize(3.0);
        Positions[E.A] += Correction;
        Positions[E.B] -= Correction;
    }
}

void ASlime_Enemy::SolveVolume()
{
    const float Current = MeasureVolume();
    if (ReferenceVolume < 1.f || Current < 1.f) return;
    const double Ratio = FMath::Pow(double(ReferenceVolume) / Current, 1.0/3.0);
    const double Factor = 1.0 + FMath::Clamp(Ratio-1.0, -0.012, 0.012) * FMath::Clamp(VolumePreservation, 0.f, 1.f) * (1.0 - Obstruction);
    FVector Center = FVector::ZeroVector;
    for (const FVector& P : Positions) Center += P;
    Center /= FMath::Max(1, Positions.Num());
    for (FVector& P : Positions) P = Center + (P-Center)*Factor;
}

bool ASlime_Enemy::ResolveVertexCollision(const FVector& Previous, FVector& Proposed, FVector& HitNormal) const
{
    HitNormal = FVector::ZeroVector;
    FHitResult Hit;
    const double Gap = FMath::Max(0.5, double(SurfaceGap) * 0.25);
    bool bHit = false;
    // Goals have already been constrained against the environment. Sweep the
    // actual vertex motion once, instead of adding another long radial sweep.
    // Temporal sweep is final authority: no collision correction may push the
    // vertex through a second surface. No unswept slide after this step.
    if (VertexSweep(Previous, Proposed, Hit))
    {
        const FVector N = Hit.Normal.GetSafeNormal();
        if (Hit.bStartPenetrating)
            Proposed = Previous + N * FMath::Clamp(double(Hit.PenetrationDepth) + Gap, Gap, 12.0);
        else Proposed = Hit.Location + N * Gap;
        HitNormal = N;
        bHit = true;
    }
    return bHit;
}

double ASlime_Enemy::SafeReferenceEdgeLength(const FEdge& E, const TArray<FVector>& RawGoals) const
{
    // Thin underside triangles are intentional. Use a size-relative floor to
    // avoid treating every normal bend of the flat skirt as a failure.
    const double Floor = FMath::Max(2.0, 0.035 * FMath::Max(double(BodyLength)*0.5, double(BodyHalfWidth)));
    return FMath::Max(Floor, FVector::Distance(RawGoals[E.A], RawGoals[E.B]));
}

void ASlime_Enemy::UpdateBodyCollisionWeights(const TArray<FVector>& RawGoals, float Dt)
{
    if (BodyCollisionWeights.Num() != Positions.Num()) BodyCollisionWeights.Init(1.f, Positions.Num());
    if (!bProtectBodyGeometry) { BodyCollisionWeights.Init(1.f, Positions.Num()); return; }
    TArray<float> Risk;
    Risk.Init(0.f, Positions.Num());
    const double Limit = FMath::Clamp(double(MaxBodyEdgeStretch), 1.5, 6.0);
    const double Start = 1.0 + (Limit - 1.0)*0.55;
    for (const FEdge& E : Edges)
    {
        const double Ref = SafeReferenceEdgeLength(E, RawGoals);
        const double Ratio = FMath::Max(FVector::Distance(Positions[E.A], Positions[E.B]),
            FVector::Distance(Goals[E.A], Goals[E.B])) / Ref;
        const double T = FMath::Clamp((Ratio - Start) / (Limit - Start), 0.0, 1.0);
        const float R = float(T*T*(3.0-2.0*T));
        Risk[E.A] = FMath::Max(Risk[E.A], R);
        Risk[E.B] = FMath::Max(Risk[E.B], R);
    }
    // Spread release across the surrounding patch instead of switching a
    // single point from fully attached to fully detached.
    const TArray<float> OriginalRisk = Risk;
    for (const FEdge& E : Edges)
    {
        Risk[E.A] = FMath::Max(Risk[E.A], OriginalRisk[E.B]*0.55f);
        Risk[E.B] = FMath::Max(Risk[E.B], OriginalRisk[E.A]*0.55f);
    }
    for (int32 I = 0; I < Risk.Num(); ++I)
    {
        const float Wanted = 1.f - Risk[I];
        const float Rate = Wanted < BodyCollisionWeights[I] ? CollisionReleaseRate : CollisionRestoreRate;
        BodyCollisionWeights[I] = FMath::Lerp(BodyCollisionWeights[I], Wanted, BlendAlpha(Rate, Dt));
    }
}

void ASlime_Enemy::RelaxOverstretchedEdges(const TArray<FVector>& RawGoals, float Dt)
{
    if (!bProtectBodyGeometry || SoftRepairSpeed <= 0.f) return;
    TArray<FVector> Corrections;
    TArray<int32> Counts;
    Corrections.Init(FVector::ZeroVector, Positions.Num());
    Counts.Init(0, Positions.Num());
    const double Limit = FMath::Clamp(double(MaxBodyEdgeStretch), 1.5, 6.0);
    for (const FEdge& E : Edges)
    {
        const FVector Delta = Positions[E.B] - Positions[E.A];
        const double Len = Delta.Size();
        const double Excess = Len - SafeReferenceEdgeLength(E, RawGoals)*Limit;
        if (Excess <= 0.0 || Len < 0.001) continue;
        const FVector Pull = Delta * (0.5 * Excess / Len);
        Corrections[E.A] += Pull;
        Corrections[E.B] -= Pull;
        ++Counts[E.A]; ++Counts[E.B];
    }
    // Bounded, simultaneous neighbor corrections: no global shape reset, no
    // collision sweep back onto the wall, and no artificial velocity impulse.
    const double MaxStep = double(SoftRepairSpeed)*Dt;
    for (int32 I = 0; I < Positions.Num(); ++I)
        if (Counts[I] > 0)
            Positions[I] += (Corrections[I]/double(Counts[I])).GetClampedToMaxSize(MaxStep);
}

void ASlime_Enemy::Simulate(float Dt)
{
    if (!bSurfaceReady)
    {
        if (FindGround()) { bSurfaceReady = true; ResetSlimeShape(); }
        return;
    }
    StiffTimeLeft = FMath::Max(0.f, StiffTimeLeft-Dt);
    MoveContact(Dt);
    UpdateFrame(Dt);
    MakeGoals(Dt);
    RedistributeVertices(Dt);
    const TArray<FVector> RawGoals = Goals;

    PreviousRenderPositions = Positions;
    const TArray<FVector>& Previous = PreviousRenderPositions;
    const float Multiplier = IsStiffened() ? FMath::Clamp(ImpactStiffnessMultiplier, 1.f, 2.5f) : 1.f;
    const float Spring = FMath::Clamp(ShapeSpring, 1.f, 100.f) * Multiplier;
    const float DampingRate = FMath::Max(FMath::Clamp(VelocityDamping, 1.f, 40.f), 2.f * FMath::Sqrt(Spring));
    const float Damping = FMath::Exp(-DampingRate * Dt);
    // Project goals first, so springs don't constantly pull into walls. The
    // final temporal sweep still checks actual vertex movement.
    FVector Pressure = FVector::ZeroVector;
    int32 Blocked = 0;
    const double Gap = FMath::Max(0.5, double(SurfaceGap) * 0.25);
    // The existing actor center (Core) remains the sole reference for release.
    // Measure the normal radius BEFORE projecting goals onto walls, otherwise
    // a stretched wall goal could continually increase its own leash.
    TArray<double> ReleaseRadii;
    ReleaseRadii.SetNumUninitialized(Positions.Num());
    const double ExtraStretch = FMath::Max(0.0, double(MaxWallStretch));
    for (int32 I = 0; I < Positions.Num(); ++I)
    {
        const double NormalRadius = FVector::Distance(Core, Goals[I]);
        ReleaseRadii[I] = NormalRadius + ExtraStretch;
        FHitResult Hit;
        if (VertexSweep(Core, Goals[I], Hit) && !Hit.bStartPenetrating)
        {
            const FVector N = Hit.Normal.GetSafeNormal();
            const FVector Safe = Hit.Location + N * Gap;
            // Tangential projection preserves a broad skirt along the floor/wall.
            const FVector RawGoal = Goals[I];
            Goals[I] = Safe + FVector::VectorPlaneProject(RawGoal - Safe, N);
            // Start bending the visible skirt up an approaching vertical wall
            // before the central anchor reaches it. Only use the actual hit
            // plane; do not bend the entire mesh on a distant feeler hit.
            if (bAllowWallClimbing && !bClimbing && Anticipation > 0.02f &&
                FMath::Abs(N.Z) < 0.35 && FVector::DotProduct(N, AnticipatedNormal) > 0.70)
            {
                const FVector UpWall = FVector::VectorPlaneProject(FVector::UpVector, N).GetSafeNormal();
                const double Depth = FMath::Max(0.0, FVector::DotProduct(Safe - RawGoal, N));
                const double Rise = FMath::Min(double(FMath::Max(0.f, MaxWallFlowHeight)),
                    Depth * FMath::Clamp(double(WallFlowStrength), 0.0, 1.0));
                Goals[I] += UpWall * Rise;
            }
            if (FVector::DotProduct(N, ContactNormal) < 0.75)
            {
                ++Blocked;
                Pressure += FVector(FMath::Abs(FVector::DotProduct(N, Forward)),
                    FMath::Abs(FVector::DotProduct(N, Side)), 0.0);
            }
        }
        // A wall may redirect a goal, but may not increase its allowed reach.
        Goals[I] = Core + (Goals[I] - Core).GetClampedToMaxSize(ReleaseRadii[I]);
    }
    UpdateBodyCollisionWeights(RawGoals, Dt);
    if (SmoothedGoalCorrections.Num() != Positions.Num())
        SmoothedGoalCorrections.Init(FVector::ZeroVector, Positions.Num());
    // Use the goal envelope's center, not the leading core, to identify the
    // rear. Otherwise virtually the whole slime would count as trailing.
    const FVector CatchupFlow = FVector::VectorPlaneProject(LastMoveDirection, ShapeNormal).GetSafeNormal();
    const bool bCatchupRear = bRearCatchup && !IsStiffened() && bMovementEnabled &&
        !CatchupFlow.IsNearlyZero() && RearCatchupExtraSpeed > 0.f && RearCatchupResponse > 0.f;
    FVector GoalCenter = FVector::ZeroVector;
    double RearDepth = 1.0;
    if (bCatchupRear && !RawGoals.IsEmpty())
    {
        for (const FVector& P : RawGoals) GoalCenter += P;
        GoalCenter /= double(RawGoals.Num());
        for (const FVector& P : RawGoals)
            RearDepth = FMath::Max(RearDepth, FVector::DotProduct(GoalCenter - P, CatchupFlow));
    }
    const double CatchupStart = FMath::Max(0.0, double(RearCatchupStartLag));
    const double CatchupFull = FMath::Max(CatchupStart + 1.0, double(RearCatchupFullLag));
    const double CatchupAlpha = BlendAlpha(FMath::Clamp(RearCatchupResponse, 0.f, 25.f), Dt);
    const auto SmoothWeight = [](double T)
    {
        T = FMath::Clamp(T, 0.0, 1.0);
        return T*T*(3.0 - 2.0*T);
    };
    for (int32 I = 0; I < Positions.Num(); ++I)
    {
        const double NormalRadius = FVector::Distance(Core, RawGoals[I]);
        // Filter only the collision displacement, never the raw fluid shape.
        // This avoids popping when a ray switches between two corner faces.
        const FVector WantedCorrection = (Goals[I] - RawGoals[I]) * double(BodyCollisionWeights[I]);
        SmoothedGoalCorrections[I] = FMath::Lerp(SmoothedGoalCorrections[I], WantedCorrection,
            double(BlendAlpha(BodyCornerResponse, Dt)));
        Goals[I] = RawGoals[I] + SmoothedGoalCorrections[I];
        const double ReleaseStart = NormalRadius + ExtraStretch * 0.5;
        const double Distance = FVector::Distance(Core, Positions[I]);
        const double ReleaseWeight = FMath::Clamp((Distance - ReleaseStart) /
            FMath::Max(1.0, ExtraStretch * 0.5), 0.0, 1.0);
        // Pull the outermost stretched region toward the core gradually;
        // ordinary fluid movement and wall contact are unchanged inside the leash.
        const FVector Pull = (Core - Positions[I]).GetSafeNormal() *
            FMath::Max(0.0, Distance - ReleaseStart);
        Velocities[I] = (Velocities[I] + (Goals[I]-Positions[I])*Spring*Dt)*Damping;
        Velocities[I] += Pull * (ReleaseWeight * BlendAlpha(WallReleaseSpeed, Dt) / FMath::Max(0.001f, Dt));
        Velocities[I] = Velocities[I].GetClampedToMaxSize(350.f);
        Positions[I] += Velocities[I]*Dt;
        if (bCatchupRear)
        {
            // Boost the rear progressively, with zero extra transport at or
            // ahead of the envelope midpoint. Use the current adaptive target,
            // including smoothed collision correction, not a fixed home point
            // and not the core itself (which would collapse the entire tail).
            const double RearWeight = SmoothWeight(FVector::DotProduct(
                GoalCenter - RawGoals[I], CatchupFlow) / FMath::Max(1.0, RearDepth*0.65));
            const double Lag = FVector::DotProduct(Goals[I] - Positions[I], CatchupFlow);
            const double LagWeight = SmoothWeight((Lag - CatchupStart) / (CatchupFull - CatchupStart));
            if (RearWeight > 0.0 && Lag > CatchupStart)
            {
                // This is bounded forward transport, not stored spring energy.
                // It cannot overshoot the target along the flow axis, or add
                // momentum that would later recoil. The existing temporal
                // collision sweep, edge solver and mesh interpolation still run.
                const double MaxExtraStep = double(FMath::Clamp(RearCatchupExtraSpeed, 0.f, 1200.f))*Dt;
                const double ExtraStep = FMath::Min(MaxExtraStep, Lag*CatchupAlpha) * RearWeight * LagWeight;
                Positions[I] += CatchupFlow * ExtraStep;
            }
        }
    }
    const float BlockFraction = FMath::Clamp(float(Blocked) / FMath::Max(1, Positions.Num()) * 3.f, 0.f, 1.f);
    Obstruction = FMath::Lerp(Obstruction, FMath::Max(BlockFraction, Anticipation), BlendAlpha(6.f, Dt));

    // Use collision-compatible rest lengths. Do not enforce volume/edge length
    // against a solid wall; collision and surface contact take precedence.
    for (FEdge& E : Edges)
    {
        double Length = FVector::Distance(Goals[E.A], Goals[E.B]);
        if (bProtectBodyGeometry)
            Length = FMath::Min(Length, SafeReferenceEdgeLength(E, RawGoals) *
                FMath::Clamp(double(MaxBodyEdgeStretch), 1.5, 6.0));
        E.RestLength = float(Length);
    }
    const int32 Iterations = FMath::Clamp(SolverIterations, 1, 3);
    const float EdgeStrength = FMath::Clamp(EdgeStiffness, 0.f, 0.20f) * (1.f - Obstruction * 0.8f);
    for (int32 Iteration = 0; Iteration < Iterations; ++Iteration) SolveEdges(EdgeStrength);
    if (Obstruction < 0.15f && FVector::DotProduct(ShapeNormal, ContactNormal) > 0.98)
        SolveVolume();

    const double Hug = FMath::Clamp(double(GroundHugStrength), 0.0, 1.0);
    for (int32 I = 0; I < Positions.Num(); ++I)
    {
        // A gentle frame-rate-independent skirt adhesion, rather than a hard
        // snap on every solver iteration.
        const double Weight = 1.0 - FMath::Clamp(UnitVertices[I].Z / 0.35, 0.0, 1.0);
        const double Lift = FVector::DotProduct(Positions[I] - Goals[I], ShapeNormal);
        if (Lift > 0.0) Positions[I] -= ShapeNormal * (Lift * Weight * Hug * BlendAlpha(12.f, Dt));
        FVector N;
        FVector Corrected = Positions[I];
        const double CollisionWeight = BodyCollisionWeights[I];
        if (CollisionWeight > 0.001 && ResolveVertexCollision(Previous[I], Corrected, N))
        {
            Positions[I] = FMath::Lerp(Positions[I], Corrected, CollisionWeight);
            Velocities[I] = FMath::Lerp(Velocities[I],
                FVector::VectorPlaneProject(Velocities[I], N)*0.65, CollisionWeight);
        }
        // A temporal sweep can keep a trailing vertex on an old wall even
        // while the core moves away. Re-anchor only if the leash is exceeded.
        // Recheck from the core so this escape does not place a point behind
        // a solid obstacle. The mesh topology and all other physics stay intact.
        if (!Positions[I].ContainsNaN() && FVector::DistSquared(Core, Positions[I]) > FMath::Square(ReleaseRadii[I]))
        {
            const FVector Radial = Positions[I] - Core;
            const FVector Limited = Core + Radial.GetClampedToMaxSize(ReleaseRadii[I]);
            // Move toward the current (collision-constrained) goal rather than
            // continuing to hug the old wall at the maximum stretch distance.
            const FVector Wanted = FMath::Lerp(Limited, Goals[I],
                double(BlendAlpha(WallReleaseSpeed, Dt)));
            FVector Released = Core + (Wanted - Core).GetClampedToMaxSize(ReleaseRadii[I]);
            FHitResult ReleaseHit;
            bool bSafeRelease = true;
            if (VertexSweep(Core, Released, ReleaseHit))
            {
                if (ReleaseHit.bStartPenetrating)
                    bSafeRelease = false; // Never force a release from an invalid core.
                else
                {
                    const FVector Ray = (Released - Core).GetSafeNormal();
                    const double SafeDistance = FMath::Max(0.0, double(ReleaseHit.Distance) - Gap);
                    Released = Core + Ray * FMath::Min(SafeDistance, ReleaseRadii[I]);
                }
            }
            if (bSafeRelease || (bProtectBodyGeometry && CollisionWeight < 0.5))
            {
                if (!bSafeRelease) Released = RawGoals[I];
                if (bProtectBodyGeometry)
                {
                    // Blend away from the wall and bound the release distance.
                    // During a risky fold the unconstrained goal wins over the hit.
                    const FVector FreeGoal = Core + (RawGoals[I]-Core).GetClampedToMaxSize(ReleaseRadii[I]);
                    const FVector Destination = FMath::Lerp(FreeGoal, Released, CollisionWeight);
                    const FVector Shift = (Destination - Positions[I]) * double(BlendAlpha(WallReleaseSpeed, Dt));
                    Positions[I] += Shift.GetClampedToMaxSize(350.0*Dt);
                    Velocities[I] *= FMath::Exp(-WallReleaseSpeed*Dt*0.5f);
                }
                else
                {
                    Positions[I] = Released;
                    Velocities[I] = FVector::ZeroVector;
                }
            }
        }
        // No collision-induced stiffening: weapon impacts use NotifySlimeImpact.
        if (Positions[I].ContainsNaN()) { Positions[I] = Previous[I].ContainsNaN() ? RawGoals[I] : Previous[I]; Velocities[I] = FVector::ZeroVector; }
    }
    RelaxOverstretchedEdges(RawGoals, Dt);
    Pressure *= 3.0 / FMath::Max(1, Positions.Num());
    if (!AnticipatedNormal.IsNearlyZero())
        Pressure += FVector(FMath::Abs(FVector::DotProduct(AnticipatedNormal, Forward)),
            FMath::Abs(FVector::DotProduct(AnticipatedNormal, Side)), 0.0) * (Anticipation * 0.5);
    Pressure.X = FMath::Clamp(Pressure.X, 0.0, 1.0);
    Pressure.Y = FMath::Clamp(Pressure.Y, 0.0, 1.0);
    Pressure.Z = 0.0;
    Squash = FMath::Lerp(Squash, Pressure, BlendAlpha(4.f, Dt));
}

void ASlime_Enemy::ResetSlimeShape()
{
    Accumulator = 0.f;
    Phase = 0.f;
    StiffTimeLeft = 0.f;
    MoveAmount = 0.f;
    MovementDirection = FVector::ZeroVector;
    BodyLeadOffset = FVector::ZeroVector;
    GroundVelocity = FVector::ZeroVector;
    FilteredBodyMotion = FVector::ZeroVector;
    Squash = FVector::ZeroVector;
    Obstruction = 0.f;
    Anticipation = 0.f;
    AnticipatedNormal = FVector::ZeroVector;
    SurfaceChangeCooldown = 0.f;
    ClearGroundDetour();
    bClimbing = false;
    bDescending = false;
    bSurfaceReady = FindGround();
    if (!bSurfaceReady)
    {
        Contact = GetActorLocation() - FVector::UpVector * FMath::Max(10.f, BodyHalfHeight);
        ContactNormal = FVector::UpVector;
    }
    ResetGroundRecovery();
    ShapeNormal = ContactNormal;
    VisualContact = Contact;
    Forward = FVector::VectorPlaneProject(GetActorForwardVector(), ShapeNormal).GetSafeNormal();
    if (Forward.IsNearlyZero()) Forward = FVector::VectorPlaneProject(FVector::RightVector,ShapeNormal).GetSafeNormal();
    Side = FVector::CrossProduct(ShapeNormal,Forward).GetSafeNormal();
    LastMoveDirection = Forward;
    UpdateFrame(0.f);
    BuildTopology();
    MakeGoals(0.f);
    Positions = Goals;
    BodyCollisionWeights.Init(1.f, Positions.Num());
    SmoothedGoalCorrections.Init(FVector::ZeroVector, Positions.Num());
    // Capture the undeformed closed volume before environment constraints.
    ReferenceVolume = MeasureVolume();
    const TArray<FVector> InitialGoals = Goals;
    for (FVector& P : Goals)
    {
        FVector N;
        ResolveVertexCollision(Core,P,N);
    }
    UpdateBodyCollisionWeights(InitialGoals, 1.f);
    for (int32 I = 0; I < Positions.Num(); ++I)
    {
        Positions[I] = FMath::Lerp(InitialGoals[I], Goals[I], double(BodyCollisionWeights[I]));
        SmoothedGoalCorrections[I] = Positions[I] - InitialGoals[I];
    }
    PreviousRenderPositions = Positions;
    UpdateMesh(true);
    UpdatePlayerBlockers();
}

void ASlime_Enemy::UpdateMesh(bool bCreate, float RenderAlpha)
{
    if (!BodyMesh || Positions.IsEmpty()) return;
    const FTransform Transform = BodyMesh->GetComponentTransform();
    TArray<FVector> Local, Normals;
    TArray<FProcMeshTangent> Tangents;
    Local.SetNum(Positions.Num());
    Normals.Init(FVector::ZeroVector, Positions.Num());
    Tangents.SetNum(Positions.Num());
    const bool bBlend = !bCreate && bInterpolateMesh && PreviousRenderPositions.Num() == Positions.Num();
    for (int32 I = 0; I < Positions.Num(); ++I)
    {
        const FVector P = bBlend ? FMath::Lerp(PreviousRenderPositions[I], Positions[I], RenderAlpha) : Positions[I];
        Local[I] = Transform.InverseTransformPosition(P);
    }
    for (int32 I = 0; I < Triangles.Num(); I += 3)
    {
        const int32 A = Triangles[I], B = Triangles[I+1], C = Triangles[I+2];
        const FVector N = FVector::CrossProduct(Local[C]-Local[A],Local[B]-Local[A]);
        Normals[A] += N; Normals[B] += N; Normals[C] += N;
    }
    const FVector LocalForward = Transform.InverseTransformVectorNoScale(Forward).GetSafeNormal();
    const FVector LocalSide = Transform.InverseTransformVectorNoScale(Side).GetSafeNormal();
    for (int32 I = 0; I < Normals.Num(); ++I)
    {
        Normals[I] = Normals[I].GetSafeNormal();
        if (Normals[I].IsNearlyZero()) Normals[I] = (Local[I]-Transform.InverseTransformPosition(Core)).GetSafeNormal();
        if (Normals[I].IsNearlyZero()) Normals[I] = FVector::UpVector;
        FVector T = FVector::VectorPlaneProject(LocalForward,Normals[I]).GetSafeNormal();
        if (T.IsNearlyZero()) T = FVector::VectorPlaneProject(LocalSide,Normals[I]).GetSafeNormal();
        Tangents[I] = FProcMeshTangent(T,false);
    }
    if (bCreate || !BodyMesh->GetProcMeshSection(0))
    {
        BodyMesh->ClearAllMeshSections();
        BodyMesh->CreateMeshSection_LinearColor(0,Local,Triangles,Normals,UVs,Colors,Tangents,false,false);
        if (SlimeMaterial) BodyMesh->SetMaterial(0,SlimeMaterial);
    }
    else
        BodyMesh->UpdateMeshSection_LinearColor(0,Local,Normals,UVs,Colors,Tangents,false);
}

void ASlime_Enemy::UpdatePlayerBlockers()
{
    if (Positions.IsEmpty()) return;
    const float Radius = FMath::Clamp(BodyHalfHeight * 0.65f, 8.f, 75.f);
    USphereComponent* Blockers[] = {BlockerFront.Get(), BlockerMiddle.Get(), BlockerRear.Get()};
    const float Offsets[] = {0.48f, 0.f, -0.48f};
    // Use centroids of front/middle/rear vertices, so the proxies roughly follow actual deformation.
    for (int32 B = 0; B < 3; ++B)
    {
        FVector Center = FVector::ZeroVector;
        double Weight = 0.0;
        for (int32 I = 0; I < Positions.Num(); ++I)
        {
            const double W = FMath::Max(0.0, 1.0-FMath::Abs(UnitVertices[I].X-Offsets[B])*2.0);
            Center += Positions[I]*W;
            Weight += W;
        }
        Center = Weight > 0.0 ? Center/Weight : Core;
        Blockers[B]->SetSphereRadius(Radius, false);
        Blockers[B]->SetWorldLocation(Center, false, nullptr, ETeleportType::TeleportPhysics);
        Blockers[B]->SetCollisionResponseToChannel(ECC_Pawn, bBlockPlayer ? ECR_Block : ECR_Ignore);
        Blockers[B]->SetCollisionResponseToChannel(ECC_Visibility, bBlockVisibilityForHits ? ECR_Block : ECR_Ignore);
        Blockers[B]->SetCollisionEnabled((bBlockPlayer || bBlockVisibilityForHits) ?
            ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
    }
}

void ASlime_Enemy::NotifySlimeImpact(FVector WorldImpactPoint, FVector WorldImpulse)
{
    StiffTimeLeft = FMath::Max(StiffTimeLeft, FMath::Max(0.f, ImpactStiffeningSeconds));
    const FVector Kick = WorldImpulse.GetClampedToMaxSize(250.f);
    const double Radius = FMath::Max(35.f, BodyHalfWidth);
    for (int32 I = 0; I < Positions.Num(); ++I)
    {
        const double Weight = FMath::Exp(-FVector::DistSquared(Positions[I],WorldImpactPoint)/(Radius*Radius));
        Velocities[I] += Kick * Weight;
    }
}

float ASlime_Enemy::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
    AController* EventInstigator, AActor* DamageCauser)
{
    const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
    if (Applied > 0.f && IsValid(this) && !IsActorBeingDestroyed())
    {
        const FVector Direction = IsValid(DamageCauser) ? (Core-DamageCauser->GetActorLocation()).GetSafeNormal() : FVector::ZeroVector;
        NotifySlimeImpact(Core-Direction*BodyHalfWidth*0.5f, Direction*FMath::Clamp(Applied*4.f, 20.f, 180.f));
    }
    return Applied;
}

bool ASlime_Enemy::TestPoisonOnPlayer()
{
    if (!HasAuthority()) return false;
    APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    UHospitalStatusComponent* Status = IsValid(Player) ? Player->FindComponentByClass<UHospitalStatusComponent>() : nullptr;
    if (!Status)
    {
        UE_LOG(LogTemp, Warning, TEXT("[Slime Poison] Player pawn is missing HospitalStatusComponent (or no player pawn exists)."));
        return false;
    }
    if (PoisonDamagePerSecond <= 0.f) return false;
    const float Duration = FMath::Max(0.1f, PoisonDuration);
    Status->ApplyStatus(EHospitalStatus::Poison, Duration, PoisonDamagePerSecond);
    if (bPoisonDebug)
        UE_LOG(LogTemp, Warning, TEXT("[Slime Poison] ApplyStatus called on %s: %.1f DPS for %.1f seconds."), *GetNameSafe(Player), PoisonDamagePerSecond, Duration);
    return true;
}

// Check current body geometry and the existing player-blocking proxies.
bool ASlime_Enemy::IsPlayerTouchingSlime(APawn* Player, bool bLog) const
{
    if (!IsValid(Player) || !GetWorld() || Positions.IsEmpty()) return false;
    const UCapsuleComponent* Capsule = Player->FindComponentByClass<UCapsuleComponent>();
    if (!Capsule)
    {
        if (bLog) UE_LOG(LogTemp, Warning, TEXT("[Slime Poison] No player capsule found."));
        return false;
    }
    const FVector Center = Capsule->GetComponentLocation();
    const double Radius = Capsule->GetScaledCapsuleRadius();
    const double HalfAxis = FMath::Max(0.0, double(Capsule->GetScaledCapsuleHalfHeight()) - Radius);
    const FVector Axis = Capsule->GetUpVector() * HalfAxis;
    const double Reach = Radius + FMath::Max(0.f, PoisonContactPadding);
    FBox MeshBounds(ForceInit);
    for (const FVector& P : Positions) MeshBounds += P;
    FBox CapsuleBounds(ForceInit);
    CapsuleBounds += Center - Axis;
    CapsuleBounds += Center + Axis;

    double BestDistanceSq = TNumericLimits<double>::Max();
    FVector ClosestSurface = Center;
    FVector ClosestSample = Center;
    double SolidAngle = 0.0;
    // Blocking spheres can stop the player slightly outside the visible surface.
    if (bBlockPlayer)
    {
        for (const USphereComponent* Blocker : {BlockerFront.Get(), BlockerMiddle.Get(), BlockerRear.Get()})
        {
            if (!IsValid(Blocker) || Blocker->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
            const FVector B = Blocker->GetComponentLocation();
            const FVector Q = Axis.IsNearlyZero() ? Center : FMath::ClosestPointOnSegment(B, Center-Axis, Center+Axis);
            const FVector D = Q-B;
            const double Distance = FMath::Max(0.0, D.Size()-Blocker->GetScaledSphereRadius());
            if (Distance*Distance < BestDistanceSq)
            {
                BestDistanceSq = Distance*Distance;
                ClosestSample = Q;
                ClosestSurface = Q-D.GetSafeNormal()*Distance;
            }
        }
    }
    if (MeshBounds.Intersect(CapsuleBounds.ExpandBy(Reach)))
    {
        for (int32 I = 0; I + 2 < Triangles.Num(); I += 3)
        {
            const FVector& A = Positions[Triangles[I]];
            const FVector& B = Positions[Triangles[I+1]];
            const FVector& C = Positions[Triangles[I+2]];
            if (FVector::CrossProduct(B-A, C-A).IsNearlyZero()) continue;
            for (int32 S = 0; S <= 8; ++S)
            {
                const FVector Sample = Center + Axis * (double(S)/4.0-1.0);
                const FVector Q = FMath::ClosestPointOnTriangleToPoint(Sample, A, B, C);
                const double D2 = FVector::DistSquared(Sample, Q);
                if (D2 < BestDistanceSq)
                {
                    BestDistanceSq = D2;
                    ClosestSurface = Q;
                    ClosestSample = Sample;
                }
            }
            const FVector U = A-Center, V = B-Center, W = C-Center;
            const double UL = U.Size(), VL = V.Size(), WL = W.Size();
            if (UL > 0.001 && VL > 0.001 && WL > 0.001)
            {
                const double Numerator = FVector::DotProduct(U, FVector::CrossProduct(V, W));
                const double Denominator = UL*VL*WL + FVector::DotProduct(U,V)*WL + FVector::DotProduct(V,W)*UL + FVector::DotProduct(W,U)*VL;
                SolidAngle += 2.0 * FMath::Atan2(Numerator, Denominator);
            }
        }
    }
    const bool bInside = FMath::Abs(SolidAngle) > 2.0 * PI;
    if (!bInside && BestDistanceSq > Reach*Reach)
    {
        if (bLog) UE_LOG(LogTemp, Log, TEXT("[Slime Poison] Waiting for body contact."));
        return false;
    }
    // Only reject a genuine intervening obstacle. A hit at the body endpoint
    // (e.g. the floor supporting the slime) must not cancel contact poison.
    if (!bInside && !ClosestSample.Equals(ClosestSurface, 0.1))
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(SlimePoisonContact), bTraceComplexEnvironment, this);
        Params.AddIgnoredActor(Player);
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, ClosestSample, ClosestSurface, EnvironmentTraceChannel, Params) &&
            !Hit.bStartPenetrating &&
            FVector::DistSquared(Hit.ImpactPoint, ClosestSurface) > FMath::Square(5.0))
        {
            if (bLog) UE_LOG(LogTemp, Log, TEXT("[Slime Poison] Contact obstructed by %s."), *GetNameSafe(Hit.GetActor()));
            return false;
        }
    }
    return true;
}

void ASlime_Enemy::ClearSlimeContact()
{
    bPlayerInSlime = false;
    ContactTickCount = 0;
    LastSlimeContactTime = 0.0;
    NextContactDamageTime = 0.0;
}

void ASlime_Enemy::FinishSlimeContact(APawn* Player, double Now)
{
    const bool bQualified = bPlayerInSlime && ContactTickCount >= 2;
    ClearSlimeContact();
    if (!bQualified || !IsValid(Player) || PoisonDamagePerSecond <= 0.f || Now < NextPoisonApplyTime) return;

    UHospitalStatusComponent* Status = Player->FindComponentByClass<UHospitalStatusComponent>();
    if (!Status)
    {
        if (bPoisonDebug) UE_LOG(LogTemp, Warning, TEXT("[Slime Poison] Contact damage worked, but lingering poison requires HospitalStatusComponent on %s."), *GetNameSafe(Player));
        return;
    }
    const float Duration = FMath::Max(0.1f, PoisonDuration);
    // The first second's poison dose is delivered immediately on confirmed exit.
    // Only the remaining duration is handed to the shared status component.
    // This assumes the shared component normally delays its first poison tick.
    const float FirstDoseSeconds = FMath::Min(1.f, Duration);
    const float FirstDose = PoisonDamagePerSecond * FirstDoseSeconds;
    const float RemainingDuration = Duration - FirstDoseSeconds;
    NextPoisonApplyTime = Now + Duration;
    UGameplayStatics::ApplyDamage(Player, FirstDose, GetInstigatorController(), this, UPoisonDamageType::StaticClass());
    if (!IsValid(this) || IsActorBeingDestroyed() || !IsValid(Player) || Player->IsActorBeingDestroyed()) return;
    Status = Player->FindComponentByClass<UHospitalStatusComponent>();
    if (IsValid(Status) && RemainingDuration > KINDA_SMALL_NUMBER)
    {
        Status->ApplyStatus(EHospitalStatus::Poison, RemainingDuration, PoisonDamagePerSecond);
    }
    if (bPoisonDebug) UE_LOG(LogTemp, Log, TEXT("[Slime Poison] Exit: immediate %.1f poison damage, %.1f seconds remaining at %.1f DPS."), FirstDose, RemainingDuration, PoisonDamagePerSecond);
}

void ASlime_Enemy::UpdateContactPoison()
{
    if (!HasAuthority() || !GetWorld()) return;
    if (!bPoisonOnContact || Positions.IsEmpty())
    {
        ClearSlimeContact();
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextPoisonCheckTime) return;
    // Check frequently; the damage interval does not delay the first contact hit.
    NextPoisonCheckTime = Now + 0.05;
    APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    if (ContactPoisonPawn.Get() != Player)
    {
        ClearSlimeContact();
        ContactPoisonPawn = Player;
        NextPoisonApplyTime = 0.0;
    }
    if (!IsValid(Player)) { ClearSlimeContact(); return; }
    const bool bLog = bPoisonDebug && Now >= NextPoisonDebugTime;
    if (bLog) NextPoisonDebugTime = Now + 2.0;
    if (!IsPlayerTouchingSlime(Player, bLog))
    {
        // Small grace window prevents false exits / repeated instant hits from contact jitter.
        if (bPlayerInSlime && Now - LastSlimeContactTime >= FMath::Max(0.f, ContactExitGrace))
            FinishSlimeContact(Player, Now);
        return;
    }

    LastSlimeContactTime = Now;
    if (!bPlayerInSlime)
    {
        bPlayerInSlime = true;
        ContactTickCount = 0;
        NextContactDamageTime = Now; // immediate first hit
    }
    if (Now < NextContactDamageTime || ContactDamagePerTick <= 0.f) return;
    NextContactDamageTime = Now + FMath::Max(0.1f, ContactDamageInterval);
    // Use Unreal's normal damage path, independent of the shared poison component.
    const float Applied = UGameplayStatics::ApplyDamage(Player, ContactDamagePerTick, GetInstigatorController(), this, UDamageType::StaticClass());
    if (!IsValid(this) || IsActorBeingDestroyed()) return;
    if (Applied > 0.f) ContactTickCount = FMath::Min(ContactTickCount + 1, 2);
    if (bPoisonDebug)
        UE_LOG(LogTemp, Log, TEXT("[Slime Poison] Contact damage: requested %.1f, applied %.1f, qualifying ticks %d/2."), ContactDamagePerTick, Applied, ContactTickCount);
}

void ASlime_Enemy::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Positions.IsEmpty()) return;
    const float Dt = 1.f/FMath::Clamp(SimulationHz,15.f,60.f);
    Accumulator = FMath::Min(Accumulator+FMath::Max(0.f,DeltaSeconds), Dt*3.f);
    bool bUpdated = false;
    for (int32 Step = 0; Accumulator >= Dt && Step < 3; ++Step)
    {
        Accumulator -= Dt;
        Simulate(Dt);
        bUpdated = true;
    }
    if (bUpdated) UpdatePlayerBlockers();
    if (bUpdated || bInterpolateMesh)
        UpdateMesh(false, FMath::Clamp(Accumulator / Dt, 0.f, 1.f));
    UpdateContactPoison();
}
