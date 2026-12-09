#include "RootMotionSteering.h"

void URootMotionSteering::InitializeComponent()
{
    Super::InitializeComponent();
    ProcessRootMotionPostConvertToWorld.BindUObject(this, &URootMotionSteering::SteerRootMotion);
}

void URootMotionSteering::SetSteeringTargetYaw(float InTargetYaw)
{
    SteeringTargetYaw = FRotator::NormalizeAxis(InTargetYaw);
    bHasSteeringTarget = true;
}

void URootMotionSteering::ClearSteeringTarget()
{
    bHasSteeringTarget = false;
}

FTransform URootMotionSteering::SteerRootMotion(
    const FTransform& RootMotion,
    UCharacterMovementComponent* MovementComponent,
    float DeltaSeconds)
{
    if (!bHasSteeringTarget || SteeringStrength <= 0.0f ||
        DeltaSeconds <= 0.0f || !UpdatedComponent)
    {
        return RootMotion;
    }

    const FVector OriginalTranslation = RootMotion.GetTranslation();
    FVector Horizontal(OriginalTranslation.X, OriginalTranslation.Y, 0.0f);
    const float Distance = Horizontal.Size();

    if (Distance <= KINDA_SMALL_NUMBER)
    {
        return RootMotion;
    }

    const float TravelYaw = Horizontal.Rotation().Yaw;
    const float AngleError = FMath::FindDeltaAngleDegrees(TravelYaw, SteeringTargetYaw);

    if (FMath::Abs(AngleError) <= SteeringDeadZoneDegrees)
    {
        return RootMotion;
    }

    const float MaxStep = MaxSteeringDegreesPerSecond * DeltaSeconds;
    const float SteerDegrees = FMath::Clamp(AngleError * SteeringStrength, -MaxStep, MaxStep);
    Horizontal = FRotator(0.0f, SteerDegrees, 0.0f).RotateVector(Horizontal);

    FTransform Result = RootMotion;
    Result.SetTranslation(FVector(Horizontal.X, Horizontal.Y, OriginalTranslation.Z));
    return Result;
}
