#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BabyKing_Glob.generated.h"

class USphereComponent;
class UStaticMeshComponent;

UCLASS()
class PROJECT_MINOTAUR_API ABabyKing_Glob : public AActor
{
    GENERATED_BODY()

public:
    ABabyKing_Glob();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;

    UFUNCTION(BlueprintCallable, Category="Baby King|Glob")
    void Launch(const FVector& Direction, float InitialSpeed);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Glob")
    float ChaseSpeed = 170.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Glob")
    float Damage = 8.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Glob")
    float Lifetime = 11.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Baby King|Glob")
    float DamageDistance = 75.0f;

private:
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<USphereComponent> Collision;

    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UStaticMeshComponent> Visual;

    FVector Velocity = FVector::ZeroVector;
    float Age = 0.0f;
    float LaunchTime = 0.75f;
};
