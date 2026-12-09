#include "ProceduralLevelGenerator.h"
#include "ProceduralRoom.h"
#include "Components/ArrowComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

AProceduralLevelGenerator::AProceduralLevelGenerator()
{
    PrimaryActorTick.bCanEverTick = false;

    RootComponent = CreateDefaultSubobject<USceneComponent>(
        TEXT("GeneratorRoot")
    );
}

void AProceduralLevelGenerator::BeginPlay()
{
    Super::BeginPlay();

    if (bGenerateOnBeginPlay)
    {
        GenerateLevel();
    }
}

TSubclassOf<AProceduralRoom>
AProceduralLevelGenerator::PickRoomClass()
{
    int32 TotalWeight = 0;

    for (const FProceduralRoomChoice& Choice : RoomPool)
    {
        if (Choice.RoomClass && Choice.Weight > 0)
        {
            TotalWeight += Choice.Weight;
        }
    }

    if (TotalWeight <= 0)
    {
        return nullptr;
    }

    int32 Roll = Stream.RandRange(1, TotalWeight);

    for (const FProceduralRoomChoice& Choice : RoomPool)
    {
        if (!Choice.RoomClass || Choice.Weight <= 0)
        {
            continue;
        }

        Roll -= Choice.Weight;

        if (Roll <= 0)
        {
            return Choice.RoomClass;
        }
    }

    return nullptr;
}

bool AProceduralLevelGenerator::HasAvailableDoor(
    const AProceduralRoom* Room
) const
{
    if (!IsValid(Room))
    {
        return false;
    }

    TArray<UArrowComponent*> Doors;
    Room->GetDoors(Doors);

    for (UArrowComponent* Door : Doors)
    {
        if (Room->IsDoorAvailable(Door))
        {
            return true;
        }
    }

    return false;
}

bool AProceduralLevelGenerator::DoesRoomOverlap(
    const AProceduralRoom* Candidate,
    const AProceduralRoom* ConnectingRoom,
    const FVector& ConnectionPoint
) const
{
    TArray<FBox> CandidateBounds;
    Candidate->GetRoomFootprints(CandidateBounds);

    if (CandidateBounds.IsEmpty())
    {
        return true;
    }

    for (const AProceduralRoom* Existing : SpawnedRooms)
    {
        if (!IsValid(Existing))
        {
            continue;
        }

        TArray<FBox> ExistingBounds;
        Existing->GetRoomFootprints(ExistingBounds);

        for (const FBox& NewBounds : CandidateBounds)
        {
            for (const FBox& OldBounds : ExistingBounds)
            {
                const float MinX = FMath::Max(
                    NewBounds.Min.X,
                    OldBounds.Min.X
                );

                const float MaxX = FMath::Min(
                    NewBounds.Max.X,
                    OldBounds.Max.X
                );

                const float MinY = FMath::Max(
                    NewBounds.Min.Y,
                    OldBounds.Min.Y
                );

                const float MaxY = FMath::Min(
                    NewBounds.Max.Y,
                    OldBounds.Max.Y
                );

                if (MaxX - MinX <= 4.0f ||
                    MaxY - MinY <= 4.0f)
                {
                    continue;
                }

                if (Existing == ConnectingRoom)
                {
                    const FVector2D Corners[] =
                    {
                        FVector2D(MinX, MinY),
                        FVector2D(MinX, MaxY),
                        FVector2D(MaxX, MinY),
                        FVector2D(MaxX, MaxY)
                    };

                    const FVector2D DoorCenter(
                        ConnectionPoint.X,
                        ConnectionPoint.Y
                    );

                    bool bInsideDoorArea = true;

                    for (const FVector2D& Corner : Corners)
                    {
                        if (FVector2D::Distance(
                            Corner,
                            DoorCenter
                        ) > DoorOverlapAllowance)
                        {
                            bInsideDoorArea = false;
                            break;
                        }
                    }

                    if (bInsideDoorArea)
                    {
                        continue;
                    }
                }

                return true;
            }
        }
    }

    return false;
}

bool AProceduralLevelGenerator::TryAppendRoom(
    AProceduralRoom* Parent
)
{
    if (!IsValid(Parent) || !HasAvailableDoor(Parent))
    {
        return false;
    }

    TArray<UArrowComponent*> ParentDoors;
    Parent->GetDoors(ParentDoors);

    ParentDoors.RemoveAll([Parent](UArrowComponent* Door)
        {
            return !Parent->IsDoorAvailable(Door);
        });

    if (ParentDoors.IsEmpty())
    {
        return false;
    }

    for (int32 Attempt = 0;
        Attempt < FMath::Max(1, AttemptsPerRoom);
        ++Attempt)
    {
        const TSubclassOf<AProceduralRoom> ChosenClass =
            PickRoomClass();

        if (!ChosenClass)
        {
            return false;
        }

        UArrowComponent* ParentDoor = ParentDoors[
            Stream.RandRange(0, ParentDoors.Num() - 1)
        ];

        FActorSpawnParameters Params;

        Params.SpawnCollisionHandlingOverride =
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

        AProceduralRoom* Candidate =
            GetWorld()->SpawnActor<AProceduralRoom>(
                ChosenClass,
                FTransform(
                    FRotator::ZeroRotator,
                    GetActorLocation()
                ),
                Params
            );

        if (!IsValid(Candidate))
        {
            continue;
        }

        Candidate->SetActorHiddenInGame(true);
        Candidate->SetActorEnableCollision(false);

        TArray<UArrowComponent*> CandidateDoors;
        Candidate->GetDoors(CandidateDoors);

        TArray<FBox> CandidateBounds;
        Candidate->GetRoomFootprints(CandidateBounds);

        if (CandidateDoors.IsEmpty() ||
            CandidateBounds.IsEmpty())
        {
            Candidate->Destroy();
            continue;
        }

        UArrowComponent* CandidateDoor = CandidateDoors[
            Stream.RandRange(0, CandidateDoors.Num() - 1)
        ];

        const float TargetYaw =
            ParentDoor->GetComponentRotation().Yaw + 180.0f;

        const float LocalDoorYaw =
            CandidateDoor->GetComponentRotation().Yaw -
            Candidate->GetActorRotation().Yaw;

        const float DesiredYaw = FMath::UnwindDegrees(
            TargetYaw - LocalDoorYaw
        );

        const float SnappedYaw =
            FMath::RoundToFloat(DesiredYaw / 90.0f) * 90.0f;

        if (FMath::Abs(
            FMath::FindDeltaAngleDegrees(
                DesiredYaw,
                SnappedYaw
            )) > 1.0f)
        {
            Candidate->Destroy();
            continue;
        }

        Candidate->SetActorRotation(
            FRotator(0.0f, SnappedYaw, 0.0f)
        );

        const FVector DoorDelta =
            ParentDoor->GetComponentLocation() -
            CandidateDoor->GetComponentLocation();

        Candidate->SetActorLocation(
            Candidate->GetActorLocation() + DoorDelta
        );

        if (DoesRoomOverlap(
            Candidate,
            Parent,
            ParentDoor->GetComponentLocation()
        ))
        {
            Candidate->Destroy();
            continue;
        }

        Parent->ConnectDoor(ParentDoor);
        Candidate->ConnectDoor(CandidateDoor);

        Candidate->SetActorHiddenInGame(false);
        Candidate->SetActorEnableCollision(true);

        SpawnedRooms.Add(Candidate);

        return true;
    }

    return false;
}

void AProceduralLevelGenerator::GenerateLevel()
{
    if (!GetWorld() || RoomPool.IsEmpty())
    {
        return;
    }

    for (AProceduralRoom* Room : SpawnedRooms)
    {
        if (IsValid(Room))
        {
            Room->Destroy();
        }
    }

    SpawnedRooms.Empty();

    if (bRandomSeed)
    {
        Seed = FMath::Rand();
    }

    Stream.Initialize(Seed);

    const TSubclassOf<AProceduralRoom> FirstClass =
        PickRoomClass();

    if (!FirstClass)
    {
        return;
    }

    FActorSpawnParameters Params;

    Params.SpawnCollisionHandlingOverride =
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AProceduralRoom* First =
        GetWorld()->SpawnActor<AProceduralRoom>(
            FirstClass,
            GetActorTransform(),
            Params
        );

    if (!IsValid(First))
    {
        return;
    }

    TArray<FBox> FirstBounds;
    First->GetRoomFootprints(FirstBounds);

    if (FirstBounds.IsEmpty())
    {
        First->Destroy();
        return;
    }

    First->bIsStartRoom = true;

    SpawnedRooms.Add(First);

    const int32 TargetCount = Stream.RandRange(
        FMath::Max(2, MinRooms),
        FMath::Max(
            FMath::Max(2, MinRooms),
            MaxRooms
        )
    );

    const int32 MainPathCount = FMath::Clamp(
        FMath::RoundToInt(
            TargetCount * MainPathFraction
        ),
        2,
        TargetCount
    );

    AProceduralRoom* MainPathEnd = First;

    for (int32 Index = 1;
        Index < MainPathCount;
        ++Index)
    {
        if (!TryAppendRoom(MainPathEnd))
        {
            break;
        }

        MainPathEnd = SpawnedRooms.Last();
    }

    MainPathEnd->bIsExitRoom = true;

    int32 FailedBranches = 0;

    while (SpawnedRooms.Num() < TargetCount &&
        FailedBranches < TargetCount * 8)
    {
        AProceduralRoom* Parent = SpawnedRooms[
            Stream.RandRange(
                0,
                SpawnedRooms.Num() - 1
            )
        ];

        if (TryAppendRoom(Parent))
        {
            FailedBranches = 0;
        }
        else
        {
            ++FailedBranches;
        }
    }

    for (AProceduralRoom* Room : SpawnedRooms)
    {
        if (IsValid(Room))
        {
            Room->RefreshConnections();
        }
    }
}