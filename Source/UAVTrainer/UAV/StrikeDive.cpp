#include "UAV/StrikeDive.h"

#include "Components/StaticMeshComponent.h"
#include "Core/UAVAudio.h"
#include "Core/UAVGameMode.h"
#include "Core/UAVRules.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FX/ParticleFXComponent.h"
#include "Recon/ReconEntity.h"
#include "UAV/AbilityComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "World/TerrainActor.h"

namespace
{
	constexpr double CruiseSpeed = 3100.0;
	constexpr double DiveSpeed = 5100.0; // about 185 km/h
	constexpr double DiveRange = 22000.0;
}

AStrikeDive::AStrikeDive()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto Part = [this](const TCHAR* Name, const FVector& Offset, const FVector& Scale, const FRotator& Rotation)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetStaticMesh(Cube.Object);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetRelativeTransform(FTransform(Rotation, Offset * UAVConst::AirframeScale, Scale * UAVConst::AirframeScale));
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Parts.Add(Mesh);
	};
	// The same outline as AUAVPawn's airframe.
	Part(TEXT("Fuselage"), FVector::ZeroVector, FVector(5.0, 0.7, 0.7), FRotator::ZeroRotator);
	Part(TEXT("Wing"), FVector(20, 0, 20), FVector(0.9, 7.4, 0.08), FRotator::ZeroRotator);
	Part(TEXT("TailLeft"), FVector(-230, -80, 50), FVector(0.6, 2.0, 0.06), FRotator(0, 0, -38));
	Part(TEXT("TailRight"), FVector(-230, 80, 50), FVector(0.6, 2.0, 0.06), FRotator(0, 0, 38));

	FX = CreateDefaultSubobject<UParticleFXComponent>(TEXT("FX"));
	FX->PoolSize = 700;
	FX->SetupAttachment(RootComponent);
}

void AStrikeDive::Launch(AReconEntity* InTarget)
{
	Target = InTarget;
	bAimedAtPerson = InTarget->IsPerson();
	Aim = InTarget->GetFocus();
	UAVAudio::Play(this, TEXT("Dive"));
}

bool AStrikeDive::IsInbound(const UWorld* World, const AReconEntity* Target)
{
	for (TActorIterator<AStrikeDive> It(World); It; ++It)
	{
		if (It->IsFlying() && It->Target.Get() == Target) return true;
	}
	return false;
}

AStrikeDive* AStrikeDive::FindFlying(const UWorld* World)
{
	for (TActorIterator<AStrikeDive> It(World); It; ++It)
	{
		if (It->IsFlying()) return *It;
	}
	return nullptr;
}

void AStrikeDive::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>();
	if (bSpent || !Mode || !Mode->IsSortieActive()) return;

	if (const AReconEntity* Victim = Target.Get()) Aim = Victim->GetFocus(); // tracks a moving target
	const FVector Here = GetActorLocation();
	bDiving |= FVector::Dist2D(Here, Aim) < DiveRange;

	// Cruise level toward the target, then tip over into the dive.
	const FVector Goal = bDiving ? Aim : FVector(Aim.X, Aim.Y, Here.Z);
	const double Step = (bDiving ? DiveSpeed : CruiseSpeed) * DeltaTime;
	if (bDiving && FVector::Dist(Here, Aim) <= Step + 150.0)
	{
		SetActorLocation(Aim);
		Detonate();
		return;
	}
	const FVector Direction = (Goal - Here).GetSafeNormal();
	SetActorLocationAndRotation(Here + Direction * Step, FMath::RInterpTo(GetActorRotation(), Direction.Rotation(), DeltaTime, 6.f));
	for (int32 i = 0; i < 6; ++i)
	{
		FX->Emit(Here - Direction * (Step * i / 6.0), FMath::VRand() * 20.0, FLinearColor(1.2f, 0.45f, 0.08f), 45.f, 0.5f);
	}
}

void AStrikeDive::Detonate()
{
	bSpent = true;
	for (UStaticMeshComponent* Part : Parts) Part->SetVisibility(false);

	FX->Burst(Aim, 60, 600.f, FLinearColor(3.f, 1.8f, 0.7f), 420.f, 0.3f);        // flash
	FX->Burst(Aim, 220, 3200.f, FLinearColor(1.6f, 0.42f, 0.03f), 260.f, 1.3f);  // fireball
	FX->Burst(Aim, 180, 6000.f, FLinearColor(3.f, 1.2f, 0.2f), 60.f, 1.6f);      // debris
	FX->Ring(FVector(Aim.X, Aim.Y, ATerrainActor::Height(FVector2D(Aim)) + 60), 100.f, 3500.f, 90, FLinearColor(1.f, 0.7f, 0.4f), 200.f, 0.6f);
	for (int32 i = 0; i < 90; ++i) // smoke column
	{
		FX->Emit(Aim + FMath::VRand() * 300.0, FVector(FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(100.f, 900.f)),
			FLinearColor(0.10f, 0.08f, 0.07f), 420.f, FMath::FRandRange(2.f, 4.5f));
	}
	for (TActorIterator<ATerrainActor> It(GetWorld()); It; ++It) It->Damage(Aim, UAVConst::StrikeRadius);
	UAVAudio::Play(this, TEXT("Explosion"));

	for (AReconEntity* Entity : UAbilityComponent::Within(GetWorld(), FVector2D(Aim), UAVConst::StrikeRadius)) Entity->Strike();
	if (AUAVGameMode* Judge = GetWorld()->GetAuthGameMode<AUAVGameMode>()) Judge->NotifyStrike(bAimedAtPerson);
	SetLifeSpan(6.f);
}
