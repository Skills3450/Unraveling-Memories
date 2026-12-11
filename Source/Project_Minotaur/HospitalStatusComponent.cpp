#include "HospitalStatusComponent.h"
#include "PoisonDamageType.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"

UHospitalStatusComponent::UHospitalStatusComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
}

bool UHospitalStatusComponent::HasStatus(EHospitalStatus Status) const
{
    switch (Status)
    {
    case EHospitalStatus::Nausea: return NauseaRemaining > 0.f;
    case EHospitalStatus::Blindness: return BlindnessRemaining > 0.f;
    case EHospitalStatus::Poison: return PoisonRemaining > 0.f;
    }
    return false;
}

void UHospitalStatusComponent::ApplyStatus(EHospitalStatus Status, float Duration, float DamagePerSecond)
{
    if (Duration <= 0.f) return;
    const bool bAlreadyActive = HasStatus(Status);
    switch (Status)
    {
    case EHospitalStatus::Nausea:
        NauseaRemaining = FMath::Max(NauseaRemaining, Duration);
        break;
    case EHospitalStatus::Blindness:
        BlindnessRemaining = FMath::Max(BlindnessRemaining, Duration);
        break;
    case EHospitalStatus::Poison:
        // A fresh poison effect starts with a fresh tick accumulator.
        if (!bAlreadyActive) PoisonTickAccumulator = 0.f;
        PoisonRemaining = FMath::Max(PoisonRemaining, Duration);
        PoisonDamagePerSecond = FMath::Max(0.f, DamagePerSecond);
        break;
    }
    if (!bAlreadyActive) OnStatusStarted.Broadcast(Status);
}

EHospitalStatus UHospitalStatusComponent::ApplyRandomSyringeStatus(
    float NauseaDuration, float BlindnessDuration, float PoisonDuration,
    float SyringePoisonDamagePerSecond)
{
    switch (FMath::RandRange(0, 2))
    {
    case 0:
        ApplyStatus(EHospitalStatus::Nausea, NauseaDuration);
        return EHospitalStatus::Nausea;
    case 1:
        ApplyStatus(EHospitalStatus::Blindness, BlindnessDuration);
        return EHospitalStatus::Blindness;
    default:
        ApplyStatus(EHospitalStatus::Poison, PoisonDuration, SyringePoisonDamagePerSecond);
        return EHospitalStatus::Poison;
    }
}

void UHospitalStatusComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    auto Reduce = [this, DeltaTime](float& Remaining, EHospitalStatus Status)
    {
        if (Remaining <= 0.f) return;
        Remaining = FMath::Max(0.f, Remaining - DeltaTime);
        if (Remaining == 0.f) OnStatusEnded.Broadcast(Status);
    };

    if (PoisonRemaining > 0.f)
    {
        PoisonTickAccumulator += FMath::Min(DeltaTime, PoisonRemaining);
        while (PoisonTickAccumulator >= 1.f)
        {
            PoisonTickAccumulator -= 1.f;
            if (AActor* Victim = GetOwner())
            {
                UGameplayStatics::ApplyDamage(Victim, PoisonDamagePerSecond, nullptr, nullptr, UPoisonDamageType::StaticClass());
            }
        }
    }
    else PoisonTickAccumulator = 0.f;

    Reduce(NauseaRemaining, EHospitalStatus::Nausea);
    Reduce(BlindnessRemaining, EHospitalStatus::Blindness);
    Reduce(PoisonRemaining, EHospitalStatus::Poison);
}
