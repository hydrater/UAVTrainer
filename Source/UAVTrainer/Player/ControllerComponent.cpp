#include "Player/ControllerComponent.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Core/UAVGameMode.h"
#include "Core/UAVRules.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Recon/ReconEntity.h"
#include "World/TerrainActor.h"

namespace
{
	constexpr float MapFov = 30.f; // narrow, so the view reads like a map while staying a real camera
	constexpr double MinHalf = 3000.0, MaxHalf = 220000.0;
}

UControllerComponent::UControllerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
}

USceneCaptureComponent2D* UControllerComponent::MakeCapture(const TCHAR* Name)
{
	USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(GetOwner(), Name);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->SetUsingAbsoluteLocation(true);
	Capture->SetUsingAbsoluteRotation(true);
	Capture->SetupAttachment(GetOwner()->GetRootComponent());
	Capture->RegisterComponent();
	return Capture;
}

void UControllerComponent::BeginPlay()
{
	Super::BeginPlay();
	const auto MakeTarget = [this](int32 Size)
	{
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(this);
		Target->RenderTargetFormat = RTF_RGBA8_SRGB;
		Target->ClearColor = FLinearColor::Black;
		Target->InitAutoFormat(Size, Size);
		return Target;
	};
	Map = MakeTarget(1024);
	TargetPhoto = MakeTarget(512);

	MapCapture = MakeCapture(TEXT("MapCapture"));
	MapCapture->TextureTarget = Map;
	MapCapture->FOVAngle = MapFov;
	MapCapture->CaptureSource = SCS_FinalColorLDR;
	MapCapture->bAlwaysPersistRenderingState = true;
	// Haze and cloud between the camera and the ground would hide what the map is for.
	MapCapture->ShowFlags.SetFog(false);
	MapCapture->ShowFlags.SetAtmosphere(false);
	MapCapture->ShowFlags.SetCloud(false);

	// Faces are drawn flat and alone: no walls in the way, no shadows, and no clue to where they are.
	FaceCapture = MakeCapture(TEXT("FaceCapture"));
	FaceCapture->FOVAngle = 24.f;
	FaceCapture->CaptureSource = SCS_BaseColor;
	FaceCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Aim(); // the mission may have centred the map before this ran
}

void UControllerComponent::CentreOn(const FVector2D& Point, double InHalfWidth)
{
	Centre = Point;
	HalfWidth = FMath::Clamp(InHalfWidth, MinHalf, MaxHalf);
	Aim();
}

void UControllerComponent::Pan(const FVector2D& DeltaUV)
{
	// Screen right is east (+Y) and screen up is north (+X).
	Centre += FVector2D(DeltaUV.Y, -DeltaUV.X) * 2.0 * HalfWidth;
	Aim();
}

void UControllerComponent::Zoom(float Factor, const FVector2D& UV)
{
	const double Before = HalfWidth;
	HalfWidth = FMath::Clamp(HalfWidth * Factor, MinHalf, MaxHalf);
	const FVector2D Offset((0.5 - UV.Y) * 2.0, (UV.X - 0.5) * 2.0);
	Centre += Offset * (Before - HalfWidth);
	Aim();
}

void UControllerComponent::Aim()
{
	if (!MapCapture) return;
	const double Ground = FMath::Max(ATerrainActor::Height(Centre), 0.0);
	const double Above = HalfWidth / FMath::Tan(FMath::DegreesToRadians(MapFov / 2.0));
	MapCapture->SetWorldLocationAndRotation(FVector(Centre, Ground + Above), FRotator(-90, 0, 0));
}

bool UControllerComponent::Pick(const FVector2D& UV, FVector2D& OutGround) const
{
	if (!MapCapture) return false;
	const FTransform T = MapCapture->GetComponentTransform();
	const double Tan = FMath::Tan(FMath::DegreesToRadians(MapFov / 2.0));
	const FVector Direction = (T.GetUnitAxis(EAxis::X)
		+ T.GetUnitAxis(EAxis::Y) * ((UV.X * 2.0 - 1.0) * Tan)
		+ T.GetUnitAxis(EAxis::Z) * ((1.0 - UV.Y * 2.0) * Tan)).GetSafeNormal();
	return ATerrainActor::Raycast(T.GetLocation(), Direction, OutGround);
}

bool UControllerComponent::Project(const FVector& World, FVector2D& OutUV) const
{
	return MapCapture && UAVRules::ProjectToFeed(MapCapture->GetComponentTransform(), MapFov, 1.0, World, OutUV)
		&& OutUV.X >= 0 && OutUV.X <= 1 && OutUV.Y >= 0 && OutUV.Y <= 1;
}

void UControllerComponent::Photograph(const AReconEntity* Entity, UTextureRenderTarget2D* Into)
{
	if (!Entity || Entity->GetHeadParts().IsEmpty()) return;
	const FTransform Head = Entity->GetHeadTransform();
	const FVector At = Head.GetLocation();
	const FVector Forward = Head.GetUnitAxis(EAxis::X), Up = Head.GetUnitAxis(EAxis::Z);
	const FVector From = At + Forward * 220.0;
	FaceCapture->SetWorldLocationAndRotation(From, FRotationMatrix::MakeFromXZ(-Forward, Up).Rotator());
	FaceCapture->ShowOnlyComponents.Reset();
	for (const TWeakObjectPtr<UPrimitiveComponent>& Part : Entity->GetHeadParts()) FaceCapture->ShowOnlyComponents.Add(Part);
	FaceCapture->TextureTarget = Into;
	FaceCapture->CaptureScene();
}

void UControllerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>();
	if (!Mode) return;
	const EMissionPhase Phase = Mode->GetPhase();
	const bool bScreen = bOpen || Phase == EMissionPhase::Briefing || Phase == EMissionPhase::Debrief;
	// The GPS picture is only rendered while someone is looking at it.
	MapCapture->bCaptureEveryFrame = bOpen;
	if (!bScreen) return;

	PhotoTimer -= DeltaTime;
	if (PhotoTimer > 0.f) return;
	PhotoTimer = 0.25f;
	for (const AReconEntity* Entity : Mode->GetEntities())
	{
		if (Entity->IsTarget()) Photograph(Entity, TargetPhoto);
	}
}
