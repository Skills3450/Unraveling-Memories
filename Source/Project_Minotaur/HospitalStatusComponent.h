#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HospitalStatusComponent.generated.h"

UENUM(BlueprintType)
enum class EHospitalStatus : uint8
{
    Nausea,
    Blindness,
    Poison
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHospitalStatusEvent, EHospitalStatus, Status);

// Add this component to BP_FirstPersonCharacter. Blueprint can react to the
// OnStatusStarted / OnStatusEnded events to drive camera effects and HUD.
UCLASS(ClassGroup=(Hospital), meta=(BlueprintSpawnableComponent))
class PROJECT_MINOTAUR_API UHospitalStatusComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UHospitalStatusComponent();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    UFUNCTION(BlueprintCallable, Category="Hospital|Status")
    void ApplyStatus(EHospitalStatus Status, float Duration, float DamagePerSecond = 3.0f);

    // Call once on the victim's component after a successful syringe hit.
    // The return value identifies the selected effect for optional Blueprint feedback.
    UFUNCTION(BlueprintCallable, Category="Hospital|Status")
    EHospitalStatus ApplyRandomSyringeStatus(float NauseaDuration = 5.f,
        float BlindnessDuration = 3.f, float PoisonDuration = 4.f,
        float SyringePoisonDamagePerSecond = 5.f);

    UFUNCTION(BlueprintPure, Category="Hospital|Status")
    bool HasStatus(EHospitalStatus Status) const;

    UPROPERTY(BlueprintAssignable, Category="Hospital|Status")
    FHospitalStatusEvent OnStatusStarted;

    UPROPERTY(BlueprintAssignable, Category="Hospital|Status")
    FHospitalStatusEvent OnStatusEnded;

private:
    float NauseaRemaining = 0.f;
    float BlindnessRemaining = 0.f;
    float PoisonRemaining = 0.f;
    float PoisonTickAccumulator = 0.f;
    float PoisonDamagePerSecond = 3.f;
};
