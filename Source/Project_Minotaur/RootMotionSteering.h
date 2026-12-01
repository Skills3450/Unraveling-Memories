#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RootMotionSteering.generated.h"

UCLASS(ClassGroup=(Movement), meta=(BlueprintSpawnableComponent))
class PROJECT_MINOTAUR_API URootMotionSteering : public UCharacterMovementComponent
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Steering", meta=(ClampMin="0.0"))
    float MaxSteeringDegreesPerSecond = 35.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Steering", meta=(ClampMin="0.0", ClampMax="1.0"))
    float SteeringStrength = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Steering", meta=(ClampMin="0.0"))
    float SteeringDeadZoneDegrees = 2.0f;

    void SetSteeringTargetYaw(float InTargetYaw);
    void ClearSteeringTarget();

protected:
    virtual void InitializeComponent() override;

private:
    FTransform SteerRootMotion(const FTransform& RootMotion, UCharacterMovementComponent* MovementComponent, float DeltaSeconds);

    bool bHasSteeringTarget = false;
    float SteeringTargetYaw = 0.0f;
};
