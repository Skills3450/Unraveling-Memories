#include "Nurse_Enemy.h"
#include "HospitalStatusComponent.h"

#include "AIController.h"
#include "Engine/Engine.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

ANurse_Enemy::ANurse_Enemy()
{
    PrimaryActorTick.bCanEverTick = true;
}

void ANurse_Enemy::BeginPlay()
{
    Super::BeginPlay();
    if (bDebugSyringeStatus)
    {
        UE_LOG(LogTemp, Log, TEXT("[Nurse Syringe] Status debug build active: %s"), *GetName());
    }
    if (const UCharacterMovementComponent* Movement = GetCharacterMovement())
    {
        OriginalWalkSpeed = Movement->MaxWalkSpeed;
    }
}

void ANurse_Enemy::OnPlayerSpotted()
{
    if (IsDead()) return;

    bNurseAlerted = true;
    // Preserve ALL of Grabber's existing stand-up/wake-up behavior.
    Super::OnPlayerSpotted();
}

void ANurse_Enemy::Tick(float DeltaSeconds)
{
    // Keeps Grabber's UpdateStandUp and UpdateGrab behavior intact.
    Super::Tick(DeltaSeconds);

    if (IsDead()) return;

    if (bHasSyringe)
    {
        LungeCooldownRemaining = FMath::Max(0.f, LungeCooldownRemaining - DeltaSeconds);
        BurstCooldownRemaining = FMath::Max(0.f, BurstCooldownRemaining - DeltaSeconds);
    }

    if (bIsLunging)
    {
        UpdateLunge(DeltaSeconds);
        return;
    }

    // Recovery must be updated even after a successful hit consumes the syringe.
    if (!bHasSyringe) return;

    // Wake-up ends in Grabber::UpdateStandUp. Never interrupt it.
    if (!bNurseAlerted || IsWakingUp() || bIsGrabbing) return;

    UpdateArmedMovement(DeltaSeconds);

    // Do not rely on the AIController's close-range attack threshold (~120uu):
    // Nurse needs to initiate her lunge from several hundred units away.
    ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
    if (IsValid(Player))
    {
        TryAttack(Player);
    }
}

bool ANurse_Enemy::CanSeeTarget(ACharacter* Target) const
{
    if (!IsValid(Target)) return false;
    const AController* OwnerController = GetController();
    return IsValid(OwnerController) && OwnerController->LineOfSightTo(Target);
}

void ANurse_Enemy::TryAttack(ACharacter* Target)
{
    if (IsDead() || !IsValid(Target) || bIsLunging) return;

    // After using the syringe, the Nurse is just a Grabber mechanically.
    if (!bHasSyringe)
    {
        Super::TryAttack(Target);
        return;
    }

    // Armed Nurse NEVER scratches or grabs: only approaches + lunges.
    if (!bNurseAlerted || IsWakingUp() || bIsLunging || bIsGrabbing ||
        LungeCooldownRemaining > 0.f || !IsAttackReady())
    {
        return;
    }

    const float Dist = FVector::Dist2D(GetActorLocation(), Target->GetActorLocation());
    if (Dist <= LungeTriggerRange && CanSeeTarget(Target))
    {
        BeginLunge(Target);
    }
}

void ANurse_Enemy::SetMovementSpeed(float Speed)
{
    if (UCharacterMovementComponent* Movement = GetCharacterMovement())
    {
        Movement->MaxWalkSpeed = Speed;
    }
}

void ANurse_Enemy::UpdateArmedMovement(float DeltaSeconds)
{
    if (BurstTimeRemaining > 0.f)
    {
        BurstTimeRemaining = FMath::Max(0.f, BurstTimeRemaining - DeltaSeconds);
        if (BurstTimeRemaining == 0.f)
        {
            SetMovementSpeed(ArmedWalkSpeed);
        }
        return;
    }

    SetMovementSpeed(ArmedWalkSpeed);

    if (BurstCooldownRemaining > 0.f) return;

    ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
    if (!IsValid(Player) || !CanSeeTarget(Player)) return;

    const float Dist = FVector::Dist2D(GetActorLocation(), Player->GetActorLocation());
    if (Dist >= BurstMinDistance && Dist <= BurstMaxDistance)
    {
        BurstTimeRemaining = FMath::Max(0.f, BurstDuration);
        BurstCooldownRemaining = FMath::Max(0.f, BurstCooldown);
        SetMovementSpeed(BurstWalkSpeed);
    }
}

void ANurse_Enemy::BeginLunge(ACharacter* Target)
{
    if (!IsValid(Target) || bIsLunging) return;

    LungeTarget = Target;
    bIsLunging = true;
    bDidInjectThisLunge = false;
    bInLungeRecovery = false;
    LungeRecoveryRemaining = 0.f;
    LungeTimeRemaining = LungeDuration;
    BurstTimeRemaining = 0.f;

    FVector Aim = Target->GetActorLocation() - GetActorLocation();
    Aim.Z = 0.f;
    LungeDirection = Aim.GetSafeNormal();
    if (LungeDirection.IsNearlyZero()) LungeDirection = GetActorForwardVector();

    SetActorRotation(LungeDirection.Rotation());
    SetAttackState(true);
    SetCanMove(false);

    if (AAIController* AI = Cast<AAIController>(GetController()))
    {
        AI->StopMovement();
    }

    if (UCharacterMovementComponent* Movement = GetCharacterMovement())
    {
        Movement->StopMovementImmediately();
    }

    BP_OnLungeStarted();
}

void ANurse_Enemy::UpdateLunge(float DeltaSeconds)
{
    if (!bIsLunging) return;
    if (IsDead())
    {
        FinishLunge(false);
        return;
    }

    // Recovery never sweeps, tests the target or applies another hit.
    if (bInLungeRecovery)
    {
        LungeRecoveryRemaining = FMath::Max(0.f, LungeRecoveryRemaining - DeltaSeconds);
        if (LungeRecoveryRemaining <= 0.f)
        {
            FinishLunge(bDidInjectThisLunge);
        }
        return;
    }

    if (!IsValid(LungeTarget))
    {
        BeginLungeRecovery();
        return;
    }

    LungeTimeRemaining -= DeltaSeconds;

    FHitResult SweepHit;
    AddActorWorldOffset(LungeDirection * LungeSpeed * DeltaSeconds, true, &SweepHit);

    // Sweep blocks travel against walls / actors. Only the chased target may be hit.
    // Character capsules prevent zero-distance contact: allow generous hit distance.
    const float Distance2D = FVector::Dist2D(GetActorLocation(), LungeTarget->GetActorLocation());
    const float HeightDifference = FMath::Abs(GetActorLocation().Z - LungeTarget->GetActorLocation().Z);
    if (Distance2D <= LungeHitDistance && HeightDifference < 130.f && CanSeeTarget(LungeTarget.Get()))
    {
        bDidInjectThisLunge = true;

        ACharacter* InjectedPlayer = LungeTarget.Get();
        if (LungeDamage > 0.f)
        {
            UGameplayStatics::ApplyDamage(InjectedPlayer, LungeDamage, GetController(), this,
                UDamageType::StaticClass());
        }

        // Apply exactly one random status on a successful injection.
        // The player component owns the status timers and poison damage ticks.
        if (IsValid(InjectedPlayer))
        {
            if (UHospitalStatusComponent* Status = InjectedPlayer->FindComponentByClass<UHospitalStatusComponent>())
            {
                EHospitalStatus Selected;
                if (bForceSyringeStatus)
                {
                    Selected = ForcedSyringeStatus;
                    const float Duration = Selected == EHospitalStatus::Poison ? SyringePoisonDuration :
                        (Selected == EHospitalStatus::Blindness ? SyringeBlindnessDuration : SyringeNauseaDuration);
                    Status->ApplyStatus(Selected, FMath::Max(0.1f, Duration),
                        Selected == EHospitalStatus::Poison ? FMath::Max(0.f, SyringePoisonDamagePerSecond) : 0.f);
                }
                else
                {
                    Selected = Status->ApplyRandomSyringeStatus(
                        FMath::Max(0.1f, SyringeNauseaDuration),
                        FMath::Max(0.1f, SyringeBlindnessDuration),
                        FMath::Max(0.1f, SyringePoisonDuration),
                        FMath::Max(0.f, SyringePoisonDamagePerSecond));
                }
                if (bDebugSyringeStatus)
                {
                    const TCHAR* EffectName = Selected == EHospitalStatus::Poison ? TEXT("Poison") :
                        (Selected == EHospitalStatus::Blindness ? TEXT("Blindness") : TEXT("Nausea"));
                    const FString Message = FString::Printf(TEXT("[Nurse Syringe] %s -> %s; Active: %s"),
                        EffectName, *GetNameSafe(InjectedPlayer), Status->HasStatus(Selected) ? TEXT("YES") : TEXT("NO"));
                    UE_LOG(LogTemp, Log, TEXT("%s"), *Message);
                    if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Yellow, Message);
                }
            }
            else
            {
                const FString Message = FString::Printf(TEXT("[Nurse Syringe] %s has no HospitalStatusComponent"), *GetNameSafe(InjectedPlayer));
                UE_LOG(LogTemp, Warning, TEXT("%s"), *Message);
                if (bDebugSyringeStatus && GEngine)
                    GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, Message);
            }
        }

        // Keep the existing Blueprint event for animations, audio and syringe visuals.
        BP_OnSyringeInjected(InjectedPlayer);
        bHasSyringe = false;
        BeginLungeRecovery();
        return;
    }

    if (LungeTimeRemaining <= 0.f || (SweepHit.bBlockingHit && SweepHit.GetActor() != LungeTarget.Get()))
    {
        BeginLungeRecovery();
    }
}

void ANurse_Enemy::BeginLungeRecovery()
{
    if (!bIsLunging || bInLungeRecovery) return;

    bInLungeRecovery = true;
    LungeRecoveryRemaining = FMath::Max(0.f, LungeRecoveryDuration);
    LungeTimeRemaining = 0.f;
    LungeTarget = nullptr;

    // Keep both bIsLunging and the shared attack state true until recovery ends.
    SetCanMove(false);
    if (UCharacterMovementComponent* Movement = GetCharacterMovement())
    {
        Movement->StopMovementImmediately();
    }

    if (LungeRecoveryRemaining <= 0.f)
    {
        FinishLunge(bDidInjectThisLunge);
    }
}

void ANurse_Enemy::FinishLunge(bool bSuccessfulInjection)
{
    if (!bIsLunging) return;

    bIsLunging = false;
    bInLungeRecovery = false;
    LungeRecoveryRemaining = 0.f;
    LungeTarget = nullptr;
    LungeTimeRemaining = 0.f;
    SetAttackState(false);
    LungeCooldownRemaining = bSuccessfulInjection ? PostInjectionCooldown : FailedLungeCooldown;
    StartAttackCooldown();

    // Return to default Grabber movement speed when syringe is gone.
    if (!bHasSyringe)
    {
        SetMovementSpeed(OriginalWalkSpeed);
    }
    else
    {
        SetMovementSpeed(ArmedWalkSpeed);
    }

    if (!IsDead()) SetCanMove(true);
    BP_OnLungeFinished(bSuccessfulInjection);
}

void ANurse_Enemy::Die_Implementation()
{
    if (bIsLunging) FinishLunge(false);
    Super::Die_Implementation();
}

void ANurse_Enemy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (bIsLunging) FinishLunge(false);
    Super::EndPlay(EndPlayReason);
}
