// The 3D area of operations: heightfield, water, forests, rocks, base and towns.
// The height function is the single source of truth for the mesh, the GPS map, movement and line of sight.
// Geometry is generated on registration into transient components, so it shows in the editor
// viewport without being saved into the map.
#pragma once

#include "GameFramework/Actor.h"
#include "Core/UAVTypes.h"
#include "TerrainActor.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;

UCLASS()
class ATerrainActor : public AActor
{
	GENERATED_BODY()
public:
	ATerrainActor();
	virtual void PostRegisterAllComponents() override;

	/** Ground height in cm. Water surface is 0. */
	static double Height(const FVector2D& P);
	static bool IsLand(const FVector2D& P) { return Height(P) > 150.0; }
	/** True when no terrain blocks the segment. */
	static bool HasLineOfSight(const FVector& From, const FVector& To);
	/** First ground or water hit along a ray. */
	static bool Raycast(const FVector& Origin, const FVector& Direction, FVector2D& OutHit);
	/** Distance from the nearest road, cm. */
	static double RoadDistance(const FVector2D& P);

	/** Regenerates everything for the current UAVMap seed. */
	void Rebuild();

	/** Knocks down masonry around an explosion. */
	void Damage(const FVector& Center, double Radius);
	/** The upper floors, which the thermal camera looks through. */
	UPrimitiveComponent* GetFloors() const;

private:
	void BuildMesh();
	void ScatterProps();
	void BuildTowns();
	UInstancedStaticMeshComponent* MakeInstances(const TCHAR* Shape, const FLinearColor& Color);

	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Mesh;
	/** One per EPiece, in enum order, with the undamaged transforms alongside. */
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Masonry;
	TArray<TArray<FTransform>> Intact;
};
