#include "BabyKing_Glob.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

ABabyKing_Glob::ABabyKing_Glob()
{
    PrimaryActorTick.bCanEverTick = true;

    Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
    SetRootComponent(Collision);
    Collision->InitSphereRadius(32.0f);
    Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Collision->SetCollisionResponseToAllChannels(ECR_Ignore);

    Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GlobVisual"));
    Visual->SetupAttachment(Collision);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual->SetRelativeScale3D(FVector(0.60f, 0.48f, 0.42f));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(
        TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (Sphere.Succeeded()) Visual->SetStaticMesh(Sphere.Object);
}

void ABabyKing_Glob::BeginPlay()
{
    Super::BeginPlay();
    SetLifeSpan(FMath::Max(0.5f, Lifetime));
}

void ABabyKing_Glob::Launch(const FVector& Direction, float InitialSpeed)
{
    FVector Flat = Direction;
    Flat.Z = 0.0f;
    Velocity = Flat.GetSafeNormal() * FMath::Max(0.0f, InitialSpeed);
    Velocity.Z = 190.0f;
    Age = 0.0f;
}

void ABabyKing_Glob::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Age += DeltaTime;

    ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
    if (!IsValid(Player)) return;

    const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
    const bool bAirborne = Age < LaunchTime;

    if (ToPlayer.Size2D() <= DamageDistance && FMath::Abs(ToPlayer.Z) < 170.0f)
    {
        UGameplayStatics::ApplyDamage(Player, Damage, nullptr, this,
            UDamageType::StaticClass());
        Destroy();
        return;
    }

    FVector Movement = FVector::ZeroVector;
    if (bAirborne)
    {
        Movement = Velocity;
        Velocity.Z -= 600.0f * DeltaTime;
    }
    else
    {
        FVector Direction = ToPlayer.GetSafeNormal2D();
        Movement = Direction * ChaseSpeed;
        // Small side-to-side crawl, not perfectly straight locomotion.
        const FVector Side = FVector::CrossProduct(Direction, FVector::UpVector);
        Movement += Side * FMath::Sin(Age * 9.0f) * 38.0f;
    }

    // Direct-motion prototype: walls are not path-found around yet.
    AddActorWorldOffset(Movement * DeltaTime, true);

    const float Wobble = 1.0f + 0.16f * FMath::Sin(Age * (bAirborne ? 18.0f : 11.0f));
    const float Bounce = bAirborne ? 0.0f : FMath::Abs(FMath::Sin(Age * 11.0f)) * 11.0f;
    Visual->SetRelativeLocation(FVector(0.0f, 0.0f, Bounce));
    Visual->SetRelativeScale3D(FVector(0.60f * Wobble,
        0.48f / FMath::Max(0.5f, Wobble), 0.42f / Wobble));
    Visual->AddLocalRotation(FRotator(bAirborne ? 240.0f * DeltaTime : 0.0f,
        110.0f * DeltaTime, 0.0f));
}
