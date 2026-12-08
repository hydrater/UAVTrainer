#include "UAV/UAVPawn.h"

#include "Components/AudioComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Core/UAVAudio.h"
#include "Engine/StaticMesh.h"
#include "FX/ParticleFXComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Recon/ReconSensorComponent.h"
#include "UAV/AbilityComponent.h"
#include "UAV/FlightComponent.h"
#include "UObject/ConstructorHelpers.h"

AUAVPawn::AUAVPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	const FRotator Along(90, 0, 0); // lay a cylinder along the X axis
	AddPart(TEXT("Fuselage"), Cylinder.Object, FVector(0, 0, 0), FVector(0.7, 0.7, 5.0), Along);
	AddPart(TEXT("Nose"), Sphere.Object, FVector(250, 0, 0), FVector(1.1, 0.7, 0.7));
	AddPart(TEXT("Wing"), Cube.Object, FVector(20, 0, 20), FVector(0.9, 7.4, 0.08));
	AddPart(TEXT("TailLeft"), Cube.Object, FVector(-230, -80, 50), FVector(0.6, 2.0, 0.06), FRotator(0, 0, -38));
	AddPart(TEXT("TailRight"), Cube.Object, FVector(-230, 80, 50), FVector(0.6, 2.0, 0.06), FRotator(0, 0, 38));
	AddPart(TEXT("Gimbal"), Sphere.Object, FVector(170, 0, -50), FVector(0.55));
	Propeller = AddPart(TEXT("Propeller"), Cube.Object, FVector(-265, 0, 0), FVector(0.06, 2.0, 0.14));

	FeedCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("FeedCapture"));
	FeedCapture->SetupAttachment(RootComponent);
	FeedCapture->SetUsingAbsoluteRotation(true);
	FeedCapture->CaptureSource = SCS_FinalColorLDR;
	FeedCapture->bAlwaysPersistRenderingState = true;

	Flight = CreateDefaultSubobject<UFlightComponent>(TEXT("Flight"));
	Sensor = CreateDefaultSubobject<UReconSensorComponent>(TEXT("Sensor"));
	Abilities = CreateDefaultSubobject<UAbilityComponent>(TEXT("Abilities"));

	Exhaust = CreateDefaultSubobject<UParticleFXComponent>(TEXT("Exhaust"));
	Exhaust->SetupAttachment(RootComponent);
	Effects = CreateDefaultSubobject<UParticleFXComponent>(TEXT("Effects"));
	Effects->PoolSize = 900;
	Effects->SetupAttachment(RootComponent);
}

UStaticMeshComponent* AUAVPawn::AddPart(const FName Name, UStaticMesh* Shape, const FVector& Offset, const FVector& Scale, const FRotator& Rotation)
{
	UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Part->SetStaticMesh(Shape);
	Part->SetupAttachment(RootComponent);
	Part->SetRelativeTransform(FTransform(Rotation, Offset * UAVConst::AirframeScale, Scale * UAVConst::AirframeScale));
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Parts.Add(Part);
	return Part;
}

void AUAVPawn::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Base, this);
	Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.22f, 0.25f, 0.28f));
	for (UStaticMeshComponent* Part : Parts) Part->SetMaterial(0, Paint);

	// The feed must not show the airframe that carries the camera (its effects must stay visible).
	for (UStaticMeshComponent* Part : Parts) FeedCapture->HideComponent(Part);
	Sensor->SetCapture(FeedCapture);
	Flight->ResetAtBase();

	if (USoundBase* Engine = UAVAudio::Load(TEXT("Engine")))
	{
		EngineAudio = UGameplayStatics::SpawnSound2D(this, Engine, 0.05f, 1.f, 0.f, nullptr, false, false);
	}
}

void AUAVPawn::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const bool bAirborne = Flight->IsAirborne();
	if (EngineAudio) EngineAudio->SetVolumeMultiplier(bAirborne ? 0.22f : 0.04f);
	Propeller->AddLocalRotation(FRotator(0, 0, (bAirborne ? 1500.f : 200.f) * DeltaTime));
	if (!bAirborne) return;

	const FVector Back = GetActorLocation() - GetActorForwardVector() * 70.0;
	// Fill the gap since last frame so the trail stays continuous at high time compression.
	const int32 Puffs = FMath::Clamp(FMath::CeilToInt32(Flight->GetSpeed() * DeltaTime / 45.0), 1, 10);
	for (int32 i = 0; i < Puffs; ++i)
	{
		Exhaust->Emit(Back - GetActorForwardVector() * (i * 45.0), FMath::VRand() * 8.0, FLinearColor(0.08f, 0.16f, 0.32f), 9.f, 0.45f);
	}
}

void AUAVPawn::PlayShotDown()
{
	const FVector At = GetActorLocation();
	Effects->Burst(At, 80, 900.f, FLinearColor(3.f, 1.6f, 0.4f), 260.f, 0.7f);
	Effects->Burst(At, 60, 2500.f, FLinearColor(0.1f, 0.08f, 0.07f), 200.f, 2.f);
	UAVAudio::Play(this, TEXT("Explosion"), 0.6f);
}

