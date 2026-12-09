#include "Recon/ReconSensorComponent.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Core/UAVGameMode.h"
#include "Core/UAVRules.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "Recon/ReconEntity.h"
#include "UAV/FlightComponent.h"
#include "UAV/StrikeDive.h"
#include "World/TerrainActor.h"
#include "World/Town.h"

namespace
{
	// Wide, medium, narrow, close.
	constexpr float Fovs[] = { 30.f, 14.f, 6.f, 1.5f };
	static_assert(UE_ARRAY_COUNT(Fovs) == UReconSensorComponent::Zooms, "one field of view per zoom step");
	constexpr double SightRange = 90000.0;
	constexpr double JammerRange = 20000.0;
}

UReconSensorComponent::UReconSensorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UReconSensorComponent::SetCapture(USceneCaptureComponent2D* InCapture)
{
	Capture = InCapture;
	Feed = NewObject<UTextureRenderTarget2D>(this);
	Feed->RenderTargetFormat = RTF_RGBA8_SRGB;
	Feed->InitAutoFormat(1600, 900); // also shown full screen
	Capture->TextureTarget = Feed;
}

float UReconSensorComponent::GetFov() const { return bStrikeCam ? 55.f : Fovs[Zoom]; }

void UReconSensorComponent::SetThermal(bool bOn)
{
	bThermal = bOn;
	// Thermal looks through the upper floors; the player's 3D view keeps them.
	for (TActorIterator<ATerrainActor> It(GetWorld()); It && Capture; ++It)
	{
		if (UPrimitiveComponent* Floors = It->GetFloors())
		{
			if (bThermal) Capture->HideComponent(Floors);
			else Capture->HiddenComponents.Remove(Floors);
		}
	}
	if (!Capture) return;
	// A monochrome high-contrast look for the infrared channel.
	FPostProcessSettings& PP = Capture->PostProcessSettings;
	PP.bOverride_ColorSaturation = bThermal;
	PP.ColorSaturation = FVector4(0, 0, 0, 1);
	PP.bOverride_ColorContrast = bThermal;
	PP.ColorContrast = FVector4(1.45, 1.45, 1.45, 1);
}

FVector UReconSensorComponent::DesiredAim() const
{
	if (const AReconEntity* Target = Track.Get()) return Target->GetFocus();
	// The camera watches the spot the player touched.
	const UFlightComponent* Flight = GetOwner()->FindComponentByClass<UFlightComponent>();
	const FVector2D Point = Flight ? Flight->GetOrbitCenter() : FVector2D::ZeroVector;
	return FVector(Point, FMath::Max(ATerrainActor::Height(Point), 0.0));
}

void UReconSensorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const UFlightComponent* Flight = GetOwner()->FindComponentByClass<UFlightComponent>();
	const FVector Eye = GetOwner()->GetActorLocation() - FVector(0, 0, 25);
	// Slew to a new point, then hold it exactly: at close zoom any lag would lose the face.
	const FVector Wanted = DesiredAim();
	AimPoint = Track.IsValid() && FVector::Dist(AimPoint, Wanted) < 300.0 ? Wanted : FMath::VInterpTo(AimPoint, Wanted, DeltaTime, 3.f);
	const AStrikeDive* Dive = AStrikeDive::FindFlying(GetWorld());
	bStrikeCam = Dive != nullptr;
	if (Capture)
	{
		// Ride just ahead of the system's nose so its own airframe stays out of shot.
		FVector From = Dive ? Dive->GetActorLocation() + Dive->GetActorForwardVector() * 90.0 : Eye;
		FVector At = Dive ? Dive->GetAimPoint() : AimPoint;
		float Fov = GetFov();
		// After a win the replacement system sits at base, so circle the downed target instead.
		const AUAVGameMode* Mode = Cast<AUAVGameMode>(GetWorld()->GetAuthGameMode());
		if (!Dive && Mode && UAVRules::IsSuccess(Mode->GetStats()))
		{
			for (TActorIterator<AReconEntity> It(GetWorld()); It; ++It)
			{
				if (!It->IsTarget() || !It->IsNeutralized()) continue;
				const double Angle = GetWorld()->GetTimeSeconds() * 0.5;
				At = It->GetFocus();
				From = At + FVector(FMath::Cos(Angle) * 3500.0, FMath::Sin(Angle) * 3500.0, 1800.0);
				Fov = 40.f;
				break;
			}
		}
		Capture->SetWorldLocationAndRotation(From, (At - From).Rotation());
		Capture->FOVAngle = Fov;
	}
	bJammed = false;
	if (!Flight || !Flight->IsAirborne())
	{
		for (TActorIterator<AReconEntity> It(GetWorld()); It; ++It) It->SetInView(false);
		return;
	}

	for (TActorIterator<AReconEntity> It(GetWorld()); It; ++It)
	{
		bJammed |= It->GetEntityClass() == EEntityClass::Jammer && !It->IsNeutralized()
			&& FVector2D::Distance(It->GetPos(), FVector2D(Eye)) < JammerRange;
	}

	const FTransform Camera(FRotationMatrix((AimPoint - Eye).Rotation()).ToQuat(), Eye);
	FCollisionQueryParams Sight(SCENE_QUERY_STAT(ReconSight));
	if (bThermal)
	{
		for (TActorIterator<ATerrainActor> Terrain(GetWorld()); Terrain; ++Terrain) Sight.AddIgnoredComponent(Terrain->GetFloors());
	}
	for (TActorIterator<AReconEntity> It(GetWorld()); It; ++It)
	{
		AReconEntity* Entity = *It;
		const FVector Focus = Entity->GetFocus();
		FVector2D UV;
		bool bSeen = !bStrikeCam && FVector2D::Distance(Entity->GetPos(), FVector2D(Eye)) < SightRange
			&& UAVRules::ProjectToFeed(Camera, GetFov(), 16.0 / 9.0, Focus, UV) && UV.X > 0 && UV.X < 1 && UV.Y > 0 && UV.Y < 1
			&& (bThermal || !Entity->IsCovered()) && ATerrainActor::HasLineOfSight(Eye, Focus);
		// Buildings and walls block the view too; stop short of the target so its own room does not.
		if (bSeen) bSeen = !GetWorld()->LineTraceTestByChannel(Eye, Eye + (Focus - Eye) * 0.995, ECC_Visibility, Sight);
		Entity->SetInView(bSeen);
		if (bSeen) Entity->MarkSeen();
	}
}
