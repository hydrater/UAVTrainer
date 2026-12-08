// Small CPU particle system: instanced spheres with an additive material.
// shortcut: CPU-simulated with a few hundred particles per component; move to Niagara if effects need more.
#pragma once

#include "Components/InstancedStaticMeshComponent.h"
#include "ParticleFXComponent.generated.h"

UCLASS(ClassGroup = "UAV", meta = (BlueprintSpawnableComponent))
class UParticleFXComponent : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()
public:
	UParticleFXComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Size is the particle diameter in cm; brightness fades over Life seconds. */
	void Emit(const FVector& Position, const FVector& Velocity, const FLinearColor& Color, float Size, float Life);

	/** Particles thrown outwards from a point. */
	void Burst(const FVector& Origin, int32 Count, float Speed, const FLinearColor& Color, float Size, float Life);

	/** Particles on a circle, optionally expanding. */
	void Ring(const FVector& Center, float Radius, float ExpandSpeed, int32 Count, const FLinearColor& Color, float Size, float Life);

	UPROPERTY(EditAnywhere, Category = "FX") int32 PoolSize = 600;

private:
	// FVector does not zero itself, and unused slots are still submitted to the renderer.
	struct FParticle
	{
		FVector Position = FVector::ZeroVector, Velocity = FVector::ZeroVector;
		FLinearColor Color = FLinearColor::Black;
		float Size = 0, Age = 0, Life = 0;
	};
	TArray<FParticle> Particles;
	TArray<FTransform> Transforms;
	int32 Next = 0;
	int32 Alive = 0;
};
