#include "Player/OperatorCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/UAVTypes.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/ControllerComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "World/TerrainActor.h"

namespace
{
	constexpr float MouseDegrees = 1.6f;
}

AOperatorCharacter::AOperatorCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
	SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	GetCharacterMovement()->MaxWalkSpeed = 600.f;
	GetCharacterMovement()->MaxStepHeight = 50.f; // the stairs in the ruins rise 42 cm a step
	GetCharacterMovement()->SetWalkableFloorAngle(55.f);

	Eyes = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
	Eyes->SetupAttachment(GetCapsuleComponent());
	Eyes->SetRelativeLocation(FVector(0, 0, 70));
	Eyes->bUsePawnControlRotation = true;

	Device = CreateDefaultSubobject<UControllerComponent>(TEXT("Device"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Handset = CreateDefaultSubobject<USceneComponent>(TEXT("Handset"));
	Handset->SetupAttachment(Eyes);
	Handset->SetRelativeLocationAndRotation(FVector(55, 20, -22), FRotator(35, -10, 0));
	const auto Part = [this](const TCHAR* Name, const FVector& Offset, const FVector& Scale)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetStaticMesh(Cube.Object);
		Mesh->SetupAttachment(Handset);
		Mesh->SetRelativeLocation(Offset);
		Mesh->SetRelativeScale3D(Scale);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
	};
	Part(TEXT("Case"), FVector::ZeroVector, FVector(0.12, 0.2, 0.015));
	Part(TEXT("Screen"), FVector(0, 0, 1), FVector(0.095, 0.15, 0.008));
	Part(TEXT("Antenna"), FVector(9, 8, 0), FVector(0.09, 0.01, 0.01));

	// A plain body, hidden from the player's own eyes but there on the GPS picture.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMeshComponent* Torso = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Torso"));
	Torso->SetStaticMesh(Cylinder.Object);
	Torso->SetupAttachment(GetCapsuleComponent());
	Torso->SetRelativeScale3D(FVector(0.55, 0.55, 1.7));
	Torso->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Torso->SetOwnerNoSee(true);
}

void AOperatorCharacter::BeginPlay()
{
	Super::BeginPlay();
	// The engine cube ships with a checkerboard, so everything carried or worn gets a plain colour.
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (UStaticMeshComponent* Part : Meshes)
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, Part);
		Material->SetVectorParameterValue(TEXT("Color"), Part->GetName() == TEXT("Screen")
			? FLinearColor(0.01f, 0.12f, 0.1f) : FLinearColor(0.02f, 0.025f, 0.015f));
		Part->SetMaterial(0, Material);
	}
}

void AOperatorCharacter::PlaceAt(const FVector2D& Point, double Yaw)
{
	TeleportTo(FVector(Point, ATerrainActor::Height(Point) + 200.0), FRotator(0, Yaw, 0), false, true);
	GetCharacterMovement()->StopMovementImmediately();
	if (AController* Pilot = GetController()) Pilot->SetControlRotation(FRotator(0, Yaw, 0));
}

double AOperatorCharacter::GroundBelow() const
{
	return ATerrainActor::Height(FVector2D(GetActorLocation()));
}

void AOperatorCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	APlayerController* Player = Cast<APlayerController>(GetController());
	if (!Player) return;
	Handset->SetVisibility(!Device->IsOpen(), true);

	// The terrain ends at the edge of the map.
	const FVector Here = GetActorLocation();
	const double Edge = UAVConst::WorldHalf * 0.98;
	if (FMath::Abs(Here.X) > Edge || FMath::Abs(Here.Y) > Edge)
	{
		SetActorLocation(FVector(FMath::Clamp(Here.X, -Edge, Edge), FMath::Clamp(Here.Y, -Edge, Edge), Here.Z));
	}

	// A visible cursor means a screen has the player's attention, so the body stays put.
	if (Player->bShowMouseCursor) return;
	float MouseX = 0.f, MouseY = 0.f;
	Player->GetInputMouseDelta(MouseX, MouseY);
	FRotator View = Player->GetControlRotation();
	View.Yaw += MouseX * MouseDegrees;
	View.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch) + MouseY * MouseDegrees, -85.0, 85.0);
	Player->SetControlRotation(View);

	const auto Axis = [Player](const FKey& Plus, const FKey& Minus)
	{
		return (Player->IsInputKeyDown(Plus) ? 1.f : 0.f) - (Player->IsInputKeyDown(Minus) ? 1.f : 0.f);
	};
	const FRotator Heading(0, View.Yaw, 0);
	GetCharacterMovement()->MaxWalkSpeed = Player->IsInputKeyDown(EKeys::LeftShift) ? 1400.f : 600.f;
	AddMovementInput(Heading.Vector(), Axis(EKeys::W, EKeys::S));
	AddMovementInput(FRotationMatrix(Heading).GetUnitAxis(EAxis::Y), Axis(EKeys::D, EKeys::A));
}
