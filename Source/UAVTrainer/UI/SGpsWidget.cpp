#include "UI/SGpsWidget.h"

#include "Core/UAVGameMode.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Player/ControllerComponent.h"
#include "Player/OperatorCharacter.h"
#include "Recon/ReconEntity.h"
#include "Recon/ReconSensorComponent.h"
#include "UAV/FlightComponent.h"
#include "UAV/UAVPawn.h"
#include "UI/UIStyle.h"
#include "World/TerrainActor.h"

void SGpsWidget::Construct(const FArguments& InArgs, AUAVGameMode* InMode)
{
	Mode = InMode;
	SetClipping(EWidgetClipping::ClipToBounds);
}

void SGpsWidget::Square(const FVector2D& Area, FVector2D& OutCorner, double& OutSide)
{
	OutSide = FMath::Min(Area.X, Area.Y);
	OutCorner = (Area - FVector2D(OutSide, OutSide)) * 0.5;
}

FVector2D SGpsWidget::ScreenUV(const FGeometry& Geometry, const FPointerEvent& Event) const
{
	FVector2D Corner;
	double Side;
	Square(FVector2D(Geometry.GetLocalSize()), Corner, Side);
	return (FVector2D(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) - Corner) / Side;
}

int32 SGpsWidget::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
	FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	UI::FPainter Paint{ Geometry, Out, Layer };
	AUAVGameMode* Game = Mode.Get();
	const AOperatorCharacter* Player = Game ? Game->GetPlayer() : nullptr;
	const AUAVPawn* UAV = Game ? Game->GetUAV() : nullptr;
	if (!Player || !UAV || !Player->Device->GetMap()) return Layer;
	const UControllerComponent* Device = Player->Device;

	FVector2D Corner;
	double Side;
	Square(FVector2D(Geometry.GetLocalSize()), Corner, Side);
	Brush.SetResourceObject(Device->GetMap());
	++Paint.Layer;
	Paint.Image(Corner, FVector2D(Side, Side), Brush);
	++Paint.Layer;

	const auto Screen = [&](const FVector& World, FVector2D& At)
	{
		FVector2D UV;
		if (!Device->Project(World, UV)) return false;
		At = Corner + UV * Side;
		return true;
	};
	const auto OnGround = [&](const FVector2D& Point, FVector2D& At) { return Screen(FVector(Point, ATerrainActor::Height(Point)), At); };
	// A path along the ground, broken where it leaves the screen.
	const auto Path = [&](int32 Count, TFunctionRef<FVector2D(int32)> Point, const FLinearColor& Color, float Thickness)
	{
		FVector2D Previous, At;
		bool bHad = false;
		for (int32 i = 0; i < Count; ++i)
		{
			const bool bHas = OnGround(Point(i), At);
			if (bHad && bHas) Paint.Line(Previous, At, Color, Thickness);
			Previous = At;
			bHad = bHas;
		}
	};

	const UFlightComponent* Flight = UAV->Flight;
	FVector2D At;
	if (OnGround(UAVConst::BasePos, At))
	{
		Paint.Circle(At, 7, UI::Green, 2.f);
		Paint.Label(At + FVector2D(10, -6), TEXT("BASE"), UI::Green, 8);
	}
	if (Flight->HasDestination())
	{
		const FVector2D Centre = Flight->GetOrbitCenter();
		Path(65, [&](int32 i) { return UAVRules::OrbitPoint(Flight->GetPattern(), Centre, Flight->GetOrbitRadius(), UE_DOUBLE_TWO_PI * i / 64); },
			UI::Accent, 1.5f);
		if (OnGround(Centre, At))
		{
			Paint.Line(At - FVector2D(8, 0), At + FVector2D(8, 0), UI::Accent, 2.f);
			Paint.Line(At - FVector2D(0, 8), At + FVector2D(0, 8), UI::Accent, 2.f);
		}
	}
	// Where the system camera is looking.
	if (Flight->IsAirborne())
	{
		const FVector2D Aim(UAV->Sensor->GetAimPoint());
		// Half the width of the picture on the ground, so the ring shrinks as the camera zooms in.
		const double Reach = FVector::Dist(UAV->GetActorLocation(), UAV->Sensor->GetAimPoint())
			* FMath::Tan(FMath::DegreesToRadians(UAV->Sensor->GetFov() * 0.5));
		Path(33, [&](int32 i) { return Aim + FVector2D(FMath::Cos(UE_DOUBLE_TWO_PI * i / 32), FMath::Sin(UE_DOUBLE_TWO_PI * i / 32)) * Reach; },
			FLinearColor(1, 1, 1, 0.5f), 1.f);
	}

	for (const AReconEntity* Entity : Game->GetContacts())
	{
		if (!Screen(Entity->GetFocus(), At)) continue;
		const bool bSelected = Entity == Game->GetSelected();
		const FLinearColor Color = Entity->IsNeutralized() ? UI::Dim : bSelected ? UI::Amber : UI::Red;
		if (Entity->IsPerson()) Paint.Circle(At, bSelected ? 9 : 5, Color, 2.f, 12);
		else Paint.Circle(At, bSelected ? 11 : 8, Color, 2.f, 4);
		Paint.Label(At + FVector2D(8, -14), Entity->GetCallsign(), Color, 8);
	}

	// Arrows for the player and the system. North is up.
	const auto Arrow = [&](const FVector& World, double Yaw, const FLinearColor& Color, const TCHAR* Name)
	{
		FVector2D P;
		if (!Screen(World, P)) return;
		const double A = FMath::DegreesToRadians(Yaw);
		const FVector2D Forward(FMath::Sin(A), -FMath::Cos(A)), Right(-Forward.Y, Forward.X);
		Paint.Lines({ P + Forward * 12, P - Forward * 7 + Right * 7, P - Forward * 3, P - Forward * 7 - Right * 7, P + Forward * 12 }, Color, 2.f);
		Paint.Label(P + FVector2D(10, 4), Name, Color, 8);
	};
	Arrow(Player->GetActorLocation(), Player->GetActorRotation().Yaw, UI::Green, TEXT("YOU"));
	if (!UAV->IsHidden()) Arrow(UAV->GetActorLocation(), UAV->GetActorRotation().Yaw, FLinearColor::White, TEXT("KESTREL"));

	++Paint.Layer;
	Paint.Label(Corner + FVector2D(8, 6), FString::Printf(TEXT("GPS LIVE   N^   %.0f m across"), Device->GetHalfWidth() / 50.0), UI::Accent, 10);
	if (!Flight->HasDestination())
	{
		Paint.Label(Corner + FVector2D(8, Side - 24), TEXT("TOUCH THE MAP TO LAUNCH"), UI::Amber, 12);
	}
	return Paint.Layer;
}

FReply SGpsWidget::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	LastUV = ScreenUV(Geometry, Event);
	Dragged = 0.0;
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SGpsWidget::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	AOperatorCharacter* Player = Mode.IsValid() ? Mode->GetPlayer() : nullptr;
	if (!Player || !HasMouseCapture()) return FReply::Unhandled();
	const FVector2D UV = ScreenUV(Geometry, Event);
	Dragged += FVector2D::Distance(UV, LastUV);
	if (Dragged > 0.012) Player->Device->Pan(LastUV - UV);
	LastUV = UV;
	return FReply::Handled();
}

FReply SGpsWidget::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!HasMouseCapture()) return FReply::Unhandled();
	AUAVGameMode* Game = Mode.Get();
	AOperatorCharacter* Player = Game ? Game->GetPlayer() : nullptr;
	const FVector2D UV = ScreenUV(Geometry, Event);
	const bool bTap = Dragged <= 0.012 && Event.GetEffectingButton() == EKeys::LeftMouseButton
		&& UV.X >= 0 && UV.X <= 1 && UV.Y >= 0 && UV.Y <= 1;
	if (Player && bTap)
	{
		// A contact under the finger is selected; bare ground is a destination.
		AReconEntity* Hit = nullptr;
		double Nearest = 0.025;
		for (AReconEntity* Entity : Game->GetContacts())
		{
			FVector2D P;
			if (Player->Device->Project(Entity->GetFocus(), P) && FVector2D::Distance(P, UV) < Nearest)
			{
				Nearest = FVector2D::Distance(P, UV);
				Hit = Entity;
			}
		}
		FVector2D Ground;
		if (Hit) Game->Select(Hit);
		else if (Player->Device->Pick(UV, Ground)) Game->SetDestination(Ground, Event.IsShiftDown());
	}
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SGpsWidget::OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	AOperatorCharacter* Player = Mode.IsValid() ? Mode->GetPlayer() : nullptr;
	if (!Player) return FReply::Unhandled();
	Player->Device->Zoom(Event.GetWheelDelta() > 0 ? 0.8f : 1.25f, ScreenUV(Geometry, Event));
	return FReply::Handled();
}
