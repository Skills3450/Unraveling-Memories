#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ProceduralRoom.generated.h"

class UArrowComponent;

UCLASS(Blueprintable)
class PROJECT_MINOTAUR_API AProceduralRoom : public AActor
{
    GENERATED_BODY()

public:
    AProceduralRoom();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Generation")
    bool bIsStartRoom = false;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Generation")
    bool bIsExitRoom = false;

    UFUNCTION(BlueprintPure, Category = "Generation")
    bool IsDoorConnected(FName DoorComponentName) const;

    UFUNCTION(BlueprintImplementableEvent, Category = "Generation")
    void OnRoomConnectionsReady();

    void GetDoors(TArray<UArrowComponent*>& OutDoors) const;

    void GetRoomFootprints(TArray<FBox>& OutFootprints) const;

    void ConnectDoor(UArrowComponent* Door);

    bool IsDoorAvailable(const UArrowComponent* Door) const;

    void RefreshConnections();

private:
    TSet<FName> ConnectedDoors;
};