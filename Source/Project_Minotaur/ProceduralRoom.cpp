#include "ProceduralRoom.h"
#include "Components/ArrowComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"

AProceduralRoom::AProceduralRoom()
{
    PrimaryActorTick.bCanEverTick = false;

    RootComponent = CreateDefaultSubobject<USceneComponent>(
        TEXT("RoomRoot")
    );
}

void AProceduralRoom::GetDoors(
    TArray<UArrowComponent*>& OutDoors
) const
{
    OutDoors.Reset();

    TArray<UArrowComponent*> Components;
    GetComponents<UArrowComponent>(Components);

    for (UArrowComponent* Door : Components)
    {
        if (IsValid(Door) &&
            Door->ComponentHasTag(TEXT("RoomDoor")))
        {
            OutDoors.Add(Door);
        }
    }
}

void AProceduralRoom::GetRoomFootprints(
    TArray<FBox>& OutFootprints
) const
{
    OutFootprints.Reset();

    TArray<UStaticMeshComponent*> Components;
    GetComponents<UStaticMeshComponent>(Components);

    bool bHasFloors = false;

    for (UStaticMeshComponent* Mesh : Components)
    {
        if (IsValid(Mesh) &&
            Mesh->GetStaticMesh() &&
            Mesh->GetName().Contains(
                TEXT("Floor"),
                ESearchCase::IgnoreCase
            ))
        {
            bHasFloors = true;
            break;
        }
    }

    for (UStaticMeshComponent* Mesh : Components)
    {
        if (!IsValid(Mesh) || !Mesh->GetStaticMesh())
        {
            continue;
        }

        if (bHasFloors &&
            !Mesh->GetName().Contains(
                TEXT("Floor"),
                ESearchCase::IgnoreCase
            ))
        {
            continue;
        }

        const FBox MeshBounds = Mesh->Bounds.GetBox();

        if (MeshBounds.IsValid)
        {
            OutFootprints.Add(MeshBounds);
        }
    }
}

bool AProceduralRoom::IsDoorConnected(
    FName DoorComponentName
) const
{
    return ConnectedDoors.Contains(DoorComponentName);
}

bool AProceduralRoom::IsDoorAvailable(
    const UArrowComponent* Door
) const
{
    return IsValid(Door) &&
        !IsDoorConnected(Door->GetFName());
}

void AProceduralRoom::ConnectDoor(UArrowComponent* Door)
{
    if (IsValid(Door))
    {
        ConnectedDoors.Add(Door->GetFName());
    }
}

void AProceduralRoom::RefreshConnections()
{
    OnRoomConnectionsReady();
}