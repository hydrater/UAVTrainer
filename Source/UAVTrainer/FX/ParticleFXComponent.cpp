#include "FX/ParticleFXComponent.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UParticleFXComponent::UParticleFXComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	SetStaticMesh(Sphere.Object);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCastShadow(false);
	// Particles live in world space and must not follow the owner.
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
	NumCustomDataFloats = 3;
}

void UParticleFXComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UAV/Materials/M_Particle.M_Particle")))
	{
		SetMaterial(0, Material);
	}
	SetWorldTransform(FTransform::Identity);
	Particles.SetNum(PoolSize);
	Transforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), PoolSize);
	AddInstances(Transforms, false, true);
}

void UParticleFXComponent::Emit(const FVector& Position, const FVector& Velocity, const FLinearColor& Color, float Size, float Life)
{
	if (Particles.IsEmpty()) return;
	Particles[Next] = { Position, Velocity, Color, Size, 0.f, Life };
	Next = (Next + 1) % Particles.Num();
	Alive = FMath::Max(Alive, 1);
}

void UParticleFXComponent::Burst(const FVector& Origin, int32 Count, float Speed, const FLinearColor& Color, float Size, float Life)
{
	for (int32 i = 0; i < Count; ++i)
	{
		Emit(Origin, FMath::VRand() * Speed * FMath::FRandRange(0.3f, 1.f), Color, Size, Life * FMath::FRandRange(0.6f, 1.f));
	}
}

void UParticleFXComponent::Ring(const FVector& Center, float Radius, float ExpandSpeed, int32 Count, const FLinearColor& Color, float Size, float Life)
{
	for (int32 i = 0; i < Count; ++i)
	{
		const float A = UE_TWO_PI * i / Count;
		const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0.f);
		Emit(Center + Dir * Radius, Dir * ExpandSpeed, Color, Size, Life);
	}
}

void UParticleFXComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (Alive == 0) return;

	Alive = 0;
	for (int32 i = 0; i < Particles.Num(); ++i)
	{
		FParticle& P = Particles[i];
		float Scale = 0.f, Fade = 0.f;
		if (P.Age < P.Life)
		{
			P.Age += DeltaTime;
			P.Position += P.Velocity * DeltaTime;
			Fade = FMath::Max(0.f, 1.f - P.Age / P.Life);
			Scale = P.Size / 100.f; // the engine sphere is 100 cm across
			++Alive;
		}
		Transforms[i] = FTransform(FQuat::Identity, P.Position, FVector(Scale));
		const float Data[] = { P.Color.R * Fade, P.Color.G * Fade, P.Color.B * Fade };
		SetCustomData(i, MakeArrayView(Data, 3), false);
	}
	BatchUpdateInstancesTransforms(0, Transforms, true, true, true);
}
