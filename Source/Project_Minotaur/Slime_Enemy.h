#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Slime_Enemy.generated.h"

class UProceduralMeshComponent;
class USceneComponent;
class USphereComponent;
class UMaterialInterface;
class APawn;

// A single closed, spring-deformed surface-following blob. No skeletal mesh needed.
UCLASS(Blueprintable)
class PROJECT_MINOTAUR_API ASlime_Enemy : public AActor
{
    GENERATED_BODY()

public:
    ASlime_Enemy();
    virtual void Tick(float DeltaSeconds) override;
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent,
        AController* EventInstigator, AActor* DamageCauser) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slime|Components")
    TObjectPtr<UProceduralMeshComponent> BodyMesh;

    // The actual navigation core. The visual body is not a rigid obstacle.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Slime|Components")
    TObjectPtr<USphereComponent> SlimeCore;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Core", meta=(ClampMin="5", ClampMax="150", Units="cm"))
    float CoreRadius = 25.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Core", meta=(ClampMin="0.5", ClampMax="10", Units="cm"))
    float CoreSurfaceGap = 2.f;
    // During travel, move the body envelope behind the navigation sphere.
    // 0 = centered; 0.7 = core near the front, but still inside the footprint.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Core", meta=(ClampMin="0", ClampMax="0.85"))
    float CoreLeadFraction = 0.70f;
    // Exponential response in inverse seconds; also controls recentering at rest.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Core", meta=(ClampMin="0.1", ClampMax="20"))
    float CoreLeadResponse = 4.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Debug")
    bool bDrawCore = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement")
    TObjectPtr<AActor> TargetActor;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement")
    bool bFollowPlayerZero = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement")
    bool bAllowWallClimbing = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="0"))
    float CrawlSpeed = 65.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="0"))
    float ClimbSpeed = 55.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="0"))
    float StopDistance = 175.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="5"))
    float ObstacleProbeDistance = 18.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="10"))
    float SurfaceProbeDepth = 45.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="10"))
    float CrestProbeHeight = 45.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="0.1"))
    float AdhesionSpeed = 5.f;
    // Close-range contact step; a separate wide probe only anticipates obstacles.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="1", ClampMax="15"))
    float ContactProbeHeight = 6.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="0.1", ClampMax="10"))
    float SurfaceTurnSpeed = 2.5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="0", ClampMax="1"))
    float WallSteering = 0.10f;
    // Prefer a ground-level detour instead of attaching the center to walls.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement")
    bool bPreferGroundDetours = true;
    // Target actor Z above contact required before ordinary upward climbing is allowed.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="0", Units="cm"))
    float ClimbTargetHeight = 180.f;
    // Center clearance, deliberately independent of the deformable body's full radius.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="1", ClampMax="100", Units="cm"))
    float CornerClearance = 5.f;
    // Smooth heading changes without rotating the actor or mesh.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="1", ClampMax="30"))
    float CornerSteeringResponse = 7.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="0", ClampMax="100", Units="cm"))
    float CornerLookAhead = 25.f;
    // Smooth the movement signal that drives body stretch and leading offset.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="1", ClampMax="30"))
    float BodyMotionResponse = 5.f;
    // If progress is poor for this long, choose one verified escape route.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement|Recovery", meta=(ClampMin="0.2", ClampMax="3.0", Units="s"))
    float StuckDetectionTime = 0.5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement|Recovery", meta=(ClampMin="20", ClampMax="200", Units="cm"))
    float RecoveryLookAhead = 90.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement|Recovery", meta=(ClampMin="0.1", ClampMax="3.0", Units="s"))
    float RecoveryRetryDelay = 0.5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Debug")
    bool bDrawRecovery = false;
    // Fade changes in the collision-projected goal rather than snapping a fold.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Safety", meta=(ClampMin="1", ClampMax="40"))
    float BodyCornerResponse = 10.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Debug")
    bool bDrawDetour = false;

    // Let the leading skirt flow up a contacted wall before the center arrives.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="0", ClampMax="1"))
    float WallFlowStrength = 0.65f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Movement", meta=(ClampMin="0", ClampMax="400"))
    float MaxWallFlowHeight = 140.f;

    // Let mesh samples slide around the reference surface rather than bind to
    // a permanent material-space location. Connectivity is retained.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Flow")
    bool bAdaptiveVertexFlow = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Flow", meta=(ClampMin="0", ClampMax="20"))
    float VertexFlowRate = 5.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Flow", meta=(ClampMin="0", ClampMax="5"))
    float VertexRedistributionRate = 0.75f;

    // Extra forward transport for lagging rear surface samples. The normal
    // spring, front vertices and navigation core retain their V5.9 behavior.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Rear Catchup")
    bool bRearCatchup = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Rear Catchup", meta=(ClampMin="0", ClampMax="100", Units="cm"))
    float RearCatchupStartLag = 12.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Rear Catchup", meta=(ClampMin="1", ClampMax="300", Units="cm"))
    float RearCatchupFullLag = 65.f;
    // Maximum ADDITIONAL transport speed, not a cap on the original springs.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Rear Catchup", meta=(ClampMin="0", ClampMax="1200", Units="cm/s"))
    float RearCatchupExtraSpeed = 650.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Rear Catchup", meta=(ClampMin="0", ClampMax="25"))
    float RearCatchupResponse = 10.f;

    // Soft visual collision release. Core navigation is never affected.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Safety")
    bool bProtectBodyGeometry = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Safety", meta=(ClampMin="1.5", ClampMax="6.0"))
    float MaxBodyEdgeStretch = 2.5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Safety", meta=(ClampMin="1", ClampMax="40"))
    float CollisionReleaseRate = 18.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Safety", meta=(ClampMin="0.5", ClampMax="15"))
    float CollisionRestoreRate = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics|Safety", meta=(ClampMin="0", ClampMax="300", Units="cm/s"))
    float SoftRepairSpeed = 90.f;

    // Extra distance a vertex can stretch beyond its normal radius from Core.
    // Zero disables extra stretch, not the body's normal size.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="0", Units="cm"))
    float MaxWallStretch = 80.f;
    // Gradually pull stretched vertices inward before the hard distance limit.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="0", ClampMax="40"))
    float WallReleaseSpeed = 12.f;


    // Length is the full diameter along the initial body axis; width and height are radii.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Shape", meta=(ClampMin="20"))
    float BodyLength = 300.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Shape", meta=(ClampMin="10"))
    float BodyHalfWidth = 140.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Shape", meta=(ClampMin="10"))
    float BodyHalfHeight = 48.f;
    // 1 = 42 vertices, 2 = 162, 3 = 642. Reset shape after changing this.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Shape", meta=(ClampMin="1", ClampMax="3"))
    int32 MeshSubdivisions = 2;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Shape", meta=(ClampMin="0", ClampMax="15"))
    float SurfaceGap = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Shape", meta=(ClampMin="0", ClampMax="20"))
    float WobbleAmplitude = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Shape", meta=(ClampMin="0"))
    float WobbleFrequency = 0.8f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Shape", meta=(ClampMin="0", ClampMax="0.75"))
    float MovementStretch = 0.20f;

    // Height of the rim above the collision clearance, in world centimeters.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Shape", meta=(ClampMin="1", ClampMax="30"))
    float RimHeight = 4.f;
    // Higher values make the dome taper more gently into its thin outer edge.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Shape", meta=(ClampMin="1.0", ClampMax="3.0"))
    float DomeProfilePower = 1.65f;
    // Pull the underside and rim toward the support plane after volume correction.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Shape", meta=(ClampMin="0.0", ClampMax="1.0"))
    float GroundHugStrength = 0.85f;


    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="1", ClampMax="300"))
    float ShapeSpring = 46.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="1", ClampMax="40"))
    float VelocityDamping = 14.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="0", ClampMax="1"))
    float EdgeStiffness = 0.08f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="0", ClampMax="1"))
    float VolumePreservation = 0.20f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="0", ClampMax="1"))
    float ObstacleSquash = 0.35f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="1", ClampMax="8"))
    int32 SolverIterations = 2;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="15", ClampMax="60"))
    float SimulationHz = 30.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Visual")
    bool bInterpolateMesh = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="0"))
    float ImpactStiffeningSeconds = 0.35f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="1", ClampMax="5"))
    float ImpactStiffnessMultiplier = 2.5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Physics", meta=(ClampMin="0"))
    float ImpactSpeedThreshold = 110.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Collision")
    TEnumAsByte<ECollisionChannel> EnvironmentTraceChannel = ECC_Visibility;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Collision", meta=(ClampMin="0.5", ClampMax="10"))
    float VertexCollisionRadius = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Collision")
    bool bBlockPlayer = true;
    // Enable if the player's weapon uses a Visibility trace. The blockers are approximate hitboxes.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Collision")
    bool bBlockVisibilityForHits = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Visual")
    TObjectPtr<UMaterialInterface> SlimeMaterial;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Debug")
    bool bDrawSurfaceProbes = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Debug")
    bool bDrawContact = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Collision")
    bool bTraceComplexEnvironment = false;

    // Direct contact damage while inside; shared poison only after sustained exposure.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Combat|Poison")
    bool bPoisonOnContact = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Combat|Poison", meta=(ClampMin="0.1"))
    float PoisonDuration = 4.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Combat|Poison", meta=(ClampMin="0"))
    float PoisonDamagePerSecond = 5.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Combat|Poison", meta=(ClampMin="0.0"))
    float ContactDamagePerTick = 5.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Combat|Poison", meta=(ClampMin="0.1"))
    float ContactDamageInterval = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Combat|Poison", meta=(ClampMin="0.0", ClampMax="0.5"))
    float ContactExitGrace = 0.05f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Combat|Poison", meta=(ClampMin="0", ClampMax="50", Units="cm"))
    float PoisonContactPadding = 25.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Slime|Combat|Poison")
    bool bPoisonDebug = true;

    // Diagnostic: apply the same shared poison, without requiring body contact.
    UFUNCTION(BlueprintCallable, Category="Slime|Combat|Poison")
    bool TestPoisonOnPlayer();

    UFUNCTION(BlueprintCallable, Category="Slime|Movement")
    void SetSlimeTarget(AActor* NewTarget);
    UFUNCTION(BlueprintCallable, Category="Slime|Movement")
    void SetSlimeMovementEnabled(bool bEnabled);
    UFUNCTION(BlueprintPure, Category="Slime|Movement")
    bool IsClimbing() const { return bClimbing; }
    UFUNCTION(BlueprintCallable, Category="Slime|Shape")
    void ResetSlimeShape();
    // World-space direction of the incoming force. Call from a custom damage system if needed.
    UFUNCTION(BlueprintCallable, Category="Slime|Physics")
    void NotifySlimeImpact(FVector WorldImpactPoint, FVector WorldImpulse);
    UFUNCTION(BlueprintPure, Category="Slime|Physics")
    bool IsStiffened() const { return StiffTimeLeft > 0.f; }

protected:
    virtual void BeginPlay() override;

private:
    struct FEdge
    {
        int32 A = 0;
        int32 B = 0;
        float RestLength = 0.f;
    };

    UPROPERTY(VisibleAnywhere, Category="Slime|Components")
    TObjectPtr<USceneComponent> SceneRoot;
    UPROPERTY(VisibleAnywhere, Category="Slime|Components")
    TObjectPtr<USphereComponent> BlockerFront;
    UPROPERTY(VisibleAnywhere, Category="Slime|Components")
    TObjectPtr<USphereComponent> BlockerMiddle;
    UPROPERTY(VisibleAnywhere, Category="Slime|Components")
    TObjectPtr<USphereComponent> BlockerRear;

    // The solver runs in world space. The actor follows the body center for AI and hits.
    TArray<FVector> UnitVertices; // Adaptive, normalized reference coordinates.
    TArray<FVector> InitialUnitVertices; // Quality bounds only, never spring targets.
    TArray<TArray<int32>> FlowNeighbors;
    TArray<TArray<int32>> FlowFaces;
    TArray<FVector> Positions;
    TArray<FVector> PreviousRenderPositions;
    TArray<FVector> Velocities;
    TArray<FVector> Goals;
    TArray<float> BodyCollisionWeights;
    TArray<FVector> SmoothedGoalCorrections;
    TArray<FEdge> Edges;
    TArray<int32> Triangles;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Colors;
    FVector Contact = FVector::ZeroVector;
    FVector ContactNormal = FVector::UpVector;
    FVector VisualContact = FVector::ZeroVector;
    FVector LastMoveDirection = FVector::ForwardVector;
    FVector AnticipatedNormal = FVector::ZeroVector;
    float Anticipation = 0.f;
    float SurfaceChangeCooldown = 0.f;
    float Obstruction = 0.f;
    FVector ShapeNormal = FVector::UpVector;
    FVector Forward = FVector::ForwardVector;
    FVector Side = FVector::RightVector;
    FVector MovementDirection = FVector::ZeroVector;
    FVector Core = FVector::ZeroVector;
    FVector BodyLeadOffset = FVector::ZeroVector; // Smoothed rearward displacement of the goal envelope.
    FVector Squash = FVector::ZeroVector;
    float ReferenceVolume = 0.f;
    float Phase = 0.f;
    float StiffTimeLeft = 0.f;
    float Accumulator = 0.f;
    float MoveAmount = 0.f;
    bool bClimbing = false;
    bool bDescending = false;
    bool bMovementEnabled = true;
    bool bSurfaceReady = false;

    bool bFollowingWall = false;
    int32 WallFollowSide = 1;
    FVector DetourNormal = FVector::ZeroVector;
    FVector DetourStart = FVector::ZeroVector;
    FVector GroundVelocity = FVector::ZeroVector;
    FVector FilteredBodyMotion = FVector::ZeroVector;
    float DetourClearTime = 0.f;
    // Local recovery state: one committed, collision-checked waypoint.
    bool bRecoveryActive = false;
    FVector RecoveryWaypoint = FVector::ZeroVector;
    FVector ProgressOrigin = FVector::ZeroVector;
    float ProgressTime = 0.f;
    float ProgressExpected = 0.f;
    float RecoveryWait = 0.f;
    float RecoveryTimeLeft = 0.f;
    int32 RecoveryAttempt = 0;
    void ResetGroundRecovery();
    bool FindRecoveryWaypoint(const FVector& Desired);
    bool GetRecoveryDirection(const FVector& Desired, float Step, float Dt, FVector& OutDirection);
    void RecordGroundProgress(float Step, float Dt);
    bool TryGroundSlide(const FVector& Delta, FHitResult& Support) const;
    void MoveContactStep(float Dt);
    void ClearGroundDetour();
    FVector GroundDetourDirection(const FVector& TargetLocation, const FVector& Desired, float Step, float Dt);
    AActor* ResolveTarget() const;
    bool SurfaceTrace(const FVector& Start, const FVector& End, FHitResult& Hit) const;
    bool VertexSweep(const FVector& Start, const FVector& End, FHitResult& Hit) const;
    float GetNavigationRadius() const;
    FVector CoreAt(const FVector& SurfacePoint, const FVector& Normal) const;
    bool SweepCore(const FVector& Start, const FVector& End, FHitResult& Hit) const;
    bool IsCoreFree(const FVector& Center) const;
    bool CanMoveCoreTo(const FVector& SurfacePoint, const FVector& Normal) const;
    bool FindGround();
    void SetContact(const FHitResult& Hit, bool bDown);
    bool TryCorner(const FVector& Candidate, const FVector& Direction, FHitResult& Hit, bool& bDown) const;
    void MoveContact(float Dt);
    void UpdateFrame(float Dt);
    void BuildTopology();
    void MakeGoals(float Dt);
    void RedistributeVertices(float Dt);
    bool IsFlowCoordinateValid(int32 Index, const FVector& Candidate) const;
    float MeasureVolume() const;
    void SolveEdges(float Stiffness);
    void SolveVolume();
    bool ResolveVertexCollision(const FVector& Previous, FVector& Proposed, FVector& HitNormal) const;
    double SafeReferenceEdgeLength(const FEdge& E, const TArray<FVector>& RawGoals) const;
    void UpdateBodyCollisionWeights(const TArray<FVector>& RawGoals, float Dt);
    void RelaxOverstretchedEdges(const TArray<FVector>& RawGoals, float Dt);
    void Simulate(float Dt);
    void UpdateMesh(bool bCreate, float RenderAlpha = 1.f);
    void UpdatePlayerBlockers();
    double NextPoisonCheckTime = 0.0;
    double NextPoisonApplyTime = 0.0;
    double NextPoisonDebugTime = 0.0;
    TWeakObjectPtr<APawn> ContactPoisonPawn;
    bool bPlayerInSlime = false;
    int32 ContactTickCount = 0;
    double LastSlimeContactTime = 0.0;
    double NextContactDamageTime = 0.0;
    void ClearSlimeContact();
    void FinishSlimeContact(APawn* Player, double Now);
    bool IsPlayerTouchingSlime(APawn* Player, bool bLog) const;
    void UpdateContactPoison();
};
