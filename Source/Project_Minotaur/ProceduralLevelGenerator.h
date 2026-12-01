#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ProceduralLevelGenerator.generated.h"

class AProceduralRoom;
class UArrowComponent;

USTRUCT(BlueprintType)
struct FProceduralRoomChoice
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    TSubclassOf<AProceduralRoom> RoomClass;

    UPROPERTY(EditAnywhere, BlueprintReadWrite,
        meta = (ClampMin = "1"))
    int32 Weight = 10;
};

UCLASS()
class PROJECT_MINOTAUR_API AProceduralLevelGenerator : public AActor
{
    GENERATED_BODY()

public:
    AProceduralLevelGenerator();

    UFUNCTION(BlueprintCallable, Category = "Generation")
    void GenerateLevel();

protected:
    virtual void BeginPlay() override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generation")
    TArray<FProceduralRoomChoice> RoomPool;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generation",
        meta = (ClampMin = "2"))
    int32 MinRooms = 8;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generation",
        meta = (ClampMin = "2"))
    int32 MaxRooms = 20;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generation",
        meta = (ClampMin = "1"))
    int32 AttemptsPerRoom = 100;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generation",
        meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float MainPathFraction = 0.6f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "Generation|Collision",
        meta = (ClampMin = "0.0"))
    float DoorOverlapAllowance = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generation")
    int32 Seed = 12345;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generation")
    bool bRandomSeed = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generation")
    bool bGenerateOnBeginPlay = true;

private:
    UPROPERTY(Transient)
    TArray<TObjectPtr<AProceduralRoom>> SpawnedRooms;

    FRandomStream Stream;

    TSubclassOf<AProceduralRoom> PickRoomClass();

    bool TryAppendRoom(AProceduralRoom* Parent);

    bool DoesRoomOverlap(
        const AProceduralRoom* Candidate,
        const AProceduralRoom* ConnectingRoom,
        const FVector& ConnectionPoint
    ) const;

    bool HasAvailableDoor(const AProceduralRoom* Room) const;
};