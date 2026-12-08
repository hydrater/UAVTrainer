#include "UI/SFeedWidget.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Core/UAVGameMode.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Recon/ReconEntity.h"
#include "Recon/ReconSensorComponent.h"
#include "UAV/FlightComponent.h"
#include "UAV/UAVPawn.h"
#include "UI/UIStyle.h"

void SFeedWidget::Construct(const FArguments& InArgs, AUAVGameMode* InMode)
{
	Mode = InMode;
	SetClipping(EWidgetClipping::ClipToBounds);
}

bool SFeedWidget::Project(const AReconEntity& Entity, const FVector2D& Size, FVector2D& Out) const
{
	const AUAVPawn* UAV = Mode.IsValid() ? Mode->GetUAV() : nullptr;
	const USceneCaptureComponent2D* Capture = UAV ? UAV->Sensor->GetCapture() : nullptr;
	FVector2D UV;
	if (!Capture || !UAVRules::ProjectToFeed(Capture->GetComponentTransform(), Capture->FOVAngle, 16.0 / 9.0, Entity.GetFocus(), UV)) return false;
	Out = UV * Size;
	return UV.X > 0 && UV.X < 1 && UV.Y > 0 && UV.Y < 1;
}

int32 SFeedWidget::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
	FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	const FVector2D Size(Geometry.GetLocalSize());
	UI::FPainter Paint{ Geometry, Out, Layer };
	Paint.Box(FVector2D::ZeroVector, Size, FLinearColor::Black);

	AUAVGameMode* Game = Mode.Get();
	const AUAVPawn* UAV = Game ? Game->GetUAV() : nullptr;
	if (!UAV || !UAV->Sensor->GetFeed()) return Layer;

	FeedBrush.SetResourceObject(UAV->Sensor->GetFeed());
	FeedBrush.ImageSize = Size;
	if (!UAV->Flight->IsAirborne())
	{
		++Paint.Layer;
		Paint.Label(Size * 0.5 + FVector2D(-60, -8), TEXT("SENSOR STANDBY"), UI::Amber, 11);
		return Paint.Layer;
	}

	++Paint.Layer;
	Paint.Image(FVector2D::ZeroVector, Size, FeedBrush);

	++Paint.Layer;
	const double Time = FPlatformTime::Seconds();
	const FVector2D Mid = Size * 0.5;
	const FLinearColor Hud(0.7f, 1.f, 0.9f, 0.8f);
	for (const FVector2D& Axis : { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1) })
	{
		Paint.Line(Mid + Axis * 10.0, Mid + Axis * 30.0, Hud);
	}
	// Moving scan line.
	const double ScanY = FMath::Fmod(Time * 60.0, Size.Y);
	Paint.Line(FVector2D(0, ScanY), FVector2D(Size.X, ScanY), FLinearColor(0.1f, 1.f, 0.7f, 0.12f), 2.f);

	for (const AReconEntity* Entity : Game->GetContacts())
	{
		FVector2D P;
		if (!Entity->IsInView() || !Project(*Entity, Size, P)) continue;
		const bool bSelected = Entity == Game->GetSelected();
		const FLinearColor Color = Entity->IsNeutralized() ? UI::Dim : bSelected ? UI::Amber : UI::Accent;
		const double R = FMath::Min((bSelected ? 26.0 : 18.0) * (18.0 / UAV->Sensor->GetFov() * 0.4 + 0.6), Size.Y * 0.3);
		// Corner brackets.
		for (const FVector2D& C : { FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) })
		{
			const FVector2D Corner = P + C * R;
			Paint.Lines({ Corner - FVector2D(C.X * R * 0.45, 0), Corner, Corner - FVector2D(0, C.Y * R * 0.45) }, Color, 2.f);
		}
		Paint.Label(P + FVector2D(-R, -R - 15), FString::Printf(TEXT("%s %s"), *Entity->GetCallsign(), *Entity->GetDisplayName()), Color, 8);
	}

	const bool bJammed = UAV->Sensor->IsJammed();
	if (bJammed)
	{
		FRandomStream Rand(static_cast<int32>(Time * 20.0));
		for (int32 i = 0; i < 26; ++i)
		{
			Paint.Box(FVector2D(Rand.FRand() * Size.X, Rand.FRand() * Size.Y), FVector2D(Rand.FRandRange(20, 120), 2), FLinearColor(1, 1, 1, 0.25f));
		}
	}

	++Paint.Layer;
	static const TCHAR* ZoomNames[] = { TEXT("WIDE"), TEXT("MED"), TEXT("NARROW"), TEXT("CLOSE") };
	const TCHAR* Rec = FMath::Fmod(Time, 1.0) < 0.6 ? TEXT("REC") : TEXT("   ");
	if (UAV->Sensor->IsStrikeCam())
	{
		Paint.Lines({ { 2, 2 }, { Size.X - 2, 2 }, { Size.X - 2, Size.Y - 2 }, { 2, Size.Y - 2 }, { 2, 2 } }, UI::Red, 3.f);
		Paint.Label(FVector2D(8, 6), FString::Printf(TEXT("%s STRIKE CAM - TERMINAL DIVE"), Rec), UI::Red, 11);
	}
	else
	{
		Paint.Label(FVector2D(8, 6), FString::Printf(TEXT("%s EO-1 %s %s"), Rec, ZoomNames[UAV->Sensor->GetZoom()],
			UAV->Sensor->IsThermal() ? TEXT("THERMAL") : TEXT("DAY")), Hud);
	}
	Paint.Label(FVector2D(8, Size.Y - 18), TEXT("AIM ") + UAVRules::FormatCoords(FVector2D(UAV->Sensor->GetAimPoint())), Hud);
	if (bJammed) Paint.Label(FVector2D(Size.X - 130, 6), TEXT("EW INTERFERENCE"), UI::Red);
	return Paint.Layer;
}

FReply SFeedWidget::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	AUAVGameMode* Game = Mode.Get();
	if (!Game) return FReply::Unhandled();
	const FVector2D Local = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	double Nearest = 40.0;
	AReconEntity* Hit = nullptr;
	for (AReconEntity* Entity : Game->GetContacts())
	{
		FVector2D P;
		if (Project(*Entity, FVector2D(Geometry.GetLocalSize()), P) && FVector2D::Distance(P, Local) < Nearest)
		{
			Nearest = FVector2D::Distance(P, Local);
			Hit = Entity;
		}
	}
	if (Hit) Game->Select(Hit);
	return FReply::Handled();
}
