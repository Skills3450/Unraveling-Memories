#pragma once

#include "CoreMinimal.h"
#include "Grabber_Enemy.h"
#include "HospitalStatusComponent.h"
#include "Nurse_Enemy.generated.h"

/**
 * Nurse is a Grabber with a one-use syringe.
 * She inherits Grabber's wake-up, AI, scratch and grab code without modifying it.
 * While holding the syringe, only syringe lunges are allowed.
 * After a SUCCESSFUL injection, TryAttack delegates to Grabber_Enemy::TryAttack.
 */
UCLASS()
class PROJECT_MINOTAUR_API ANurse_Enemy : public AGrabber_Enemy
{
    GENERATED_BODY()

public:
    ANurse_Enemy();

    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void TryAttack(ACharacter* Target) override;
    virtual void OnPlayerSpotted() override;

    UFUNCTION(BlueprintPure, Category="Nurse|Syringe")
    bool HasSyringe() const { return bHasSyringe; }

    UFUNCTION(BlueprintPure, Category="Nurse|Syringe")
    bool IsLunging() const { return bIsLunging; }

    /** Animation Blueprint hooks: place lunge / syringe / conversion visuals here. */
    UFUNCTION(BlueprintImplementableEvent, Category="Nurse|Animation")
    void BP_OnLungeStarted();

    UFUNCTION(BlueprintImplementableEvent, Category="Nurse|Animation")
    void BP_OnLungeFinished(bool bInjected);

    /** Called once when injection lands. Cosmetic hook only; C++ applies the random status. */
    UFUNCTION(BlueprintImplementableEvent, Category="Nurse|Syringe")
    void BP_OnSyringeInjected(ACharacter* Target);

protected:
    virtual void Die_Implementation() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Movement", meta=(ClampMin="1.0"))
    float ArmedWalkSpeed = 240.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Movement", meta=(ClampMin="1.0"))
    float BurstWalkSpeed = 510.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Movement", meta=(ClampMin="0.0"))
    float BurstDuration = 0.45f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Movement", meta=(ClampMin="0.0"))
    float BurstCooldown = 2.3f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Movement", meta=(ClampMin="0.0"))
    float BurstMinDistance = 390.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Movement", meta=(ClampMin="0.0"))
    float BurstMaxDistance = 950.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Lunge", meta=(ClampMin="1.0"))
    float LungeTriggerRange = 360.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Lunge", meta=(ClampMin="1.0"))
    float LungeSpeed = 1100.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Lunge", meta=(ClampMin="0.05"))
    float LungeDuration = 0.36f;

    // Stationary recovery after the forward lunge; IsLunging stays true.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Lunge", meta=(ClampMin="0.0"))
    float LungeRecoveryDuration = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Lunge", meta=(ClampMin="1.0"))
    float LungeHitDistance = 125.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Lunge", meta=(ClampMin="0.0"))
    float LungeDamage = 12.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Lunge", meta=(ClampMin="0.0"))
    float FailedLungeCooldown = 1.4f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Lunge", meta=(ClampMin="0.0"))
    float PostInjectionCooldown = 0.9f;

    // Random syringe effects: each of the three statuses has an equal chance.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Syringe|Status", meta=(ClampMin="0.1"))
    float SyringeNauseaDuration = 5.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Syringe|Status", meta=(ClampMin="0.1"))
    float SyringeBlindnessDuration = 3.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Syringe|Status", meta=(ClampMin="0.1"))
    float SyringePoisonDuration = 4.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Syringe|Status", meta=(ClampMin="0.0"))
    float SyringePoisonDamagePerSecond = 5.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Syringe|Status")
    bool bDebugSyringeStatus = true;

    // Testing only. Leave false for the normal equal-chance random selection.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Syringe|Status")
    bool bForceSyringeStatus = false;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nurse|Syringe|Status", meta=(EditCondition="bForceSyringeStatus"))
    EHospitalStatus ForcedSyringeStatus = EHospitalStatus::Poison;

private:
    UPROPERTY(VisibleAnywhere, Category="Nurse|Syringe")
    bool bHasSyringe = true;

    UPROPERTY(VisibleAnywhere, Category="Nurse|Syringe")
    bool bIsLunging = false;

    UPROPERTY()
    TObjectPtr<ACharacter> LungeTarget;

    // Only chase/lunge after inherited OnPlayerSpotted has initiated wake-up.
    bool bNurseAlerted = false;
    bool bDidInjectThisLunge = false;
    FVector LungeDirection = FVector::ForwardVector;
    float LungeTimeRemaining = 0.f;
    bool bInLungeRecovery = false;
    float LungeRecoveryRemaining = 0.f;
    float LungeCooldownRemaining = 0.f;
    float BurstTimeRemaining = 0.f;
    float BurstCooldownRemaining = 0.f;
    float OriginalWalkSpeed = 240.f;

    void UpdateArmedMovement(float DeltaSeconds);
    void BeginLunge(ACharacter* Target);
    void UpdateLunge(float DeltaSeconds);
    void BeginLungeRecovery();
    void FinishLunge(bool bSuccessfulInjection);
    bool CanSeeTarget(ACharacter* Target) const;
    void SetMovementSpeed(float Speed);
};
