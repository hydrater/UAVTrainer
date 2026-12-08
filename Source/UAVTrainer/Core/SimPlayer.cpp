#include "Core/SimPlayer.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Core/Missions.h"
#include "Core/UAVGameMode.h"
#include "Core/UAVPlayerController.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/Paths.h"
#include "Player/ControllerComponent.h"
#include "Player/OperatorCharacter.h"
#include "Recon/ReconEntity.h"
#include "Recon/ReconSensorComponent.h"
#include "UAV/AbilityComponent.h"
#include "UAV/FlightComponent.h"
#include "UAV/StrikeDive.h"
#include "UAV/UAVPawn.h"
#include "UI/SUAVHud.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "World/TerrainActor.h"

namespace
{
	constexpr double LookSeconds = 4.0;
	constexpr double ViewingHeight = 16000.0; // as low as it can go and stay clear of every weapon

	/** Depth-first search over what is actually laid out on screen. */
	bool Find(const TSharedRef<SWidget>& Widget, const FGeometry& Geometry, TFunctionRef<bool(SWidget&)> Wanted, FGeometry& Out)
	{
		if (Wanted(Widget.Get()))
		{
			Out = Geometry;
			return true;
		}
		FArrangedChildren Children(EVisibility::Visible);
		Widget->ArrangeChildren(Geometry, Children);
		for (int32 i = 0; i < Children.Num(); ++i)
		{
			if (Find(Children[i].Widget, Children[i].Geometry, Wanted, Out)) return true;
		}
		return false;
	}

	bool FindOnScreen(TFunctionRef<bool(SWidget&)> Wanted, FGeometry& Out)
	{
		TArray<TSharedRef<SWindow>> Windows = FSlateApplication::Get().GetInteractiveTopLevelWindows();
		for (const TSharedRef<SWindow>& Window : Windows)
		{
			if (Find(Window, Window->GetWindowGeometryInScreen(), Wanted, Out)) return true;
		}
		return false;
	}

	void Key(const FKey& Which, bool bDown)
	{
		const FKeyEvent Event(Which, FModifierKeysState(), 0, false, 0, 0);
		if (bDown) FSlateApplication::Get().ProcessKeyDownEvent(Event);
		else FSlateApplication::Get().ProcessKeyUpEvent(Event);
	}

	void Click(const FVector2D& Screen)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		const auto Event = [&](bool bHeld, const FKey& Button)
		{
			TSet<FKey> Held;
			if (bHeld) Held.Add(EKeys::LeftMouseButton);
			return FPointerEvent(0, FSlateApplicationBase::CursorPointerIndex, Screen, Screen, Held, Button, 0.f, FModifierKeysState());
		};
		Slate.SetCursorPos(Screen);
		Slate.ProcessMouseMoveEvent(Event(false, EKeys::Invalid));
		Slate.ProcessMouseButtonDownEvent(nullptr, Event(true, EKeys::LeftMouseButton));
		Slate.ProcessMouseButtonUpEvent(Event(false, EKeys::LeftMouseButton));
	}

	bool ClickText(const FString& Start)
	{
		FGeometry Found;
		const bool bFound = FindOnScreen([&](SWidget& Widget)
		{
			return Widget.GetType() == TEXT("STextBlock") && static_cast<STextBlock&>(Widget).GetText().ToString().StartsWith(Start);
		}, Found);
		if (bFound) Click(FVector2D(Found.GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5))));
		return bFound;
	}
}

ASimPlayer::ASimPlayer()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ASimPlayer::Shot(const TCHAR* Name)
{
	if (!bTest || Taken.Contains(Name)) return;
	Taken.Add(Name);
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Demo") / FString(Name) + TEXT(".png"), true, false);
	NextAction = FPlatformTime::Seconds() + 1.0; // let the capture happen before the scene changes
}

void ASimPlayer::Do(const FKey& Which, TFunctionRef<void()> Order)
{
	if (!bTest)
	{
		Order();
		return;
	}
	Key(Which, true);
	Key(Which, false);
}

void ASimPlayer::Select(AUAVGameMode& Mode, AReconEntity& Contact)
{
	if (!bTest)
	{
		Mode.Select(&Contact);
		return;
	}
	// Click its box on the camera picture, as a person would.
	const USceneCaptureComponent2D* Camera = Mode.GetUAV()->Sensor->GetCapture();
	FGeometry Found;
	FVector2D UV;
	if (FindOnScreen([](SWidget& Widget) { return Widget.GetType() == TEXT("SFeedWidget"); }, Found)
		&& UAVRules::ProjectToFeed(Camera->GetComponentTransform(), Camera->FOVAngle, 16.0 / 9.0, Contact.GetFocus(), UV))
	{
		Click(FVector2D(Found.LocalToAbsolute(UV * FVector2D(Found.GetLocalSize()))));
	}
}

bool ASimPlayer::ShowScreen(int32 Screen)
{
	const AUAVPlayerController* Pilot = Cast<AUAVPlayerController>(GetWorld()->GetFirstPlayerController());
	const TSharedPtr<SUAVHud> Hud = Pilot ? Pilot->GetHud() : nullptr;
	if (!Hud || Hud->GetScreen() == Screen) return true;
	Do(EKeys::V, [Hud, Screen] { Hud->SetScreen(Screen); });
	NextAction = FPlatformTime::Seconds() + 0.6;
	return false;
}

bool ASimPlayer::SetZoom(AUAVGameMode& Mode, int32 Zoom)
{
	UReconSensorComponent* Sensor = Mode.GetUAV()->Sensor;
	if (Sensor->GetZoom() == Zoom) return true;
	Do(EKeys::Z, [Sensor, Zoom] { Sensor->SetZoom(Zoom); });
	return false;
}

void ASimPlayer::SendTo(AUAVGameMode& Mode, const FVector2D& Point)
{
	if (!bTest)
	{
		Mode.SetDestination(Point, false);
		return;
	}
	// Zoom the map right out, then tap. The map is the largest square that fits its widget, centred.
	UControllerComponent* Device = Mode.GetPlayer()->Device;
	Device->CentreOn(FVector2D::ZeroVector, UAVConst::WorldHalf * 1.02);
	FGeometry Found;
	FVector2D UV;
	if (!FindOnScreen([](SWidget& Widget) { return Widget.GetType() == TEXT("SGpsWidget"); }, Found)
		|| !Device->Project(FVector(Point, ATerrainActor::Height(Point)), UV))
	{
		UE_LOG(LogTemp, Error, TEXT("UAVDEMO could not tap the map"));
		return;
	}
	const FVector2D Area(Found.GetLocalSize());
	const double Side = FMath::Min(Area.X, Area.Y);
	Click(FVector2D(Found.LocalToAbsolute((Area - FVector2D(Side, Side)) * 0.5 + UV * Side)));
}

void ASimPlayer::Forget(bool bNewMap)
{
	if (bNewMap)
	{
		Rejected.Reset();
		Town = 0;
	}
	NoSight.Reset();
	bMoveOn = false;
	Checking = nullptr;
	Match = nullptr;
}

void ASimPlayer::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>();
	if (!Mode || !Mode->GetUAV() || !Mode->GetPlayer()) return;

	const double Now = FPlatformTime::Seconds();
	if (Started == 0.0)
	{
		Started = Now;
		NextAction = Now + 1.0;
		if (bTest)
		{
			NextAction = Now + 8.0; // shaders and streaming settle
			int32 Wanted = 1;
			FParse::Value(FCommandLine::Get(), TEXT("UAVDemoSeed="), Wanted);
			Mode->Generate(Wanted);
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
		}
	}
	if (bTest && Now - Started > 900.0)
	{
		UE_LOG(LogTemp, Error, TEXT("UAVDEMO TIMEOUT"));
		FPlatformMisc::RequestExit(false);
		return;
	}
	// Walking needs input every frame, so it runs outside the action timer.
	if (WalkUntil > 0.0)
	{
		if (Now < WalkUntil)
		{
			if (!bTest) Mode->GetPlayer()->AddMovementInput(Mode->GetPlayer()->GetActorForwardVector(), 1.f);
			return;
		}
		if (bTest) Key(EKeys::W, false);
		WalkUntil = -1.0;
		NextAction = Now + 0.5;
	}
	if (Now < NextAction) return;
	NextAction = Now + 0.3;
	Play(*Mode);
}

void ASimPlayer::Play(AUAVGameMode& Mode)
{
	const double Now = FPlatformTime::Seconds();
	AOperatorCharacter* Player = Mode.GetPlayer();
	UControllerComponent* Device = Player->Device;
	AUAVPawn* UAV = Mode.GetUAV();

	if (Seed != UAVMap::Seed())
	{
		Seed = UAVMap::Seed();
		Forget(true);
	}
	if (Mode.GetPhase() == EMissionPhase::Briefing)
	{
		if (!bTest) return; // the menu belongs to the person watching
		if (!Taken.Contains(TEXT("1_briefing"))) Shot(TEXT("1_briefing"));
		else if (!ClickText(TEXT("PLAY"))) UE_LOG(LogTemp, Error, TEXT("UAVDEMO no PLAY button"));
		return;
	}
	if (Mode.GetPhase() == EMissionPhase::Debrief)
	{
		bPlaying = false;
		if (!bTest) return; // the game moves on by itself
		if (!bDebriefShown)
		{
			bDebriefShown = true;
			NextAction = Now + 1.0; // let the screen lay out
		}
		else if (!Taken.Contains(TEXT("9_debrief"))) Shot(TEXT("9_debrief"));
		else
		{
			const FMissionStats S = Mode.GetStats();
			UE_LOG(LogTemp, Display, TEXT("UAVDEMO RESULT success=%d grade=%s score=%d target=%d hostages=%d lost=%d seconds=%.0f"),
				UAVRules::IsSuccess(S), UAVRules::Grade(S), UAVRules::Score(S), S.TargetsDown, S.HostagesHarmed, S.SystemsLost, S.Seconds);
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	if (!bPlaying)
	{
		bPlaying = true;
		Forget(false);
	}

	// On foot first: walk a few steps, then take out the controller.
	if (bTest && !Taken.Contains(TEXT("2_launcher"))) { Shot(TEXT("2_launcher")); return; }
	if (WalkUntil == 0.0)
	{
		Walked = Player->GetActorLocation();
		if (bTest) Key(EKeys::W, true);
		WalkUntil = Now + 2.0;
		return;
	}
	if (!Device->IsOpen())
	{
		if (bTest) UE_LOG(LogTemp, Display, TEXT("UAVDEMO WALKED %.0f cm"), FVector::Dist2D(Walked, Player->GetActorLocation()));
		Do(EKeys::C, [Device] { Device->SetOpen(true); });
		NextAction = Now + 3.0;
		return;
	}

	// The towns are plain to see on the map: try the nearest first.
	TArray<FVector2D> Towns = UAVMap::Towns();
	Towns.Sort([](const FVector2D& A, const FVector2D& B) { return FVector2D::Distance(A, UAVConst::BasePos) < FVector2D::Distance(B, UAVConst::BasePos); });
	if (!UAV->Flight->HasDestination())
	{
		if (!ShowScreen(0)) return;
		if (bTest && !Taken.Contains(TEXT("3_gps"))) { Shot(TEXT("3_gps")); return; }
		SendTo(Mode, Towns[Town]);
		LastNews = Now;
		NextAction = Now + 1.0;
		return;
	}
	if (AStrikeDive::FindFlying(GetWorld()))
	{
		if (ShowScreen(1)) Shot(TEXT("7_strikecam"));
		return;
	}
	if (Mode.IsStrikePending())
	{
		if (bTest && !Taken.Contains(TEXT("6_confirm"))) { Shot(TEXT("6_confirm")); return; }
		// A dead hostage fails the mission: wait while one is in, or just outside, the blast.
		const bool bHostageNear = UAbilityComponent::Within(GetWorld(), Mode.GetSelected()->GetPos(), UAVConst::StrikeRadius + 600.0)
			.ContainsByPredicate([](const AReconEntity* E) { return E->GetEntityClass() == EEntityClass::Hostage; });
		if (!bHostageNear)
		{
			Do(EKeys::Enter, [&Mode] { Mode.ConfirmEngagement(); });
			NextAction = Now + 0.2;
		}
		else
		{
			Do(EKeys::BackSpace, [&Mode] { Mode.CancelEngagement(); });
			NextAction = Now + 3.0;
		}
		return;
	}

	if (bMoveOn)
	{
		if (!ShowScreen(0)) return;
		Town = (Town + 1) % Towns.Num();
		if (Town == 0) Rejected.Reset(); // everyone checked and no target: look again
		SendTo(Mode, Towns[Town]);
		UE_LOG(LogTemp, Display, TEXT("UAVDEMO moving to town %d"), Town);
		bMoveOn = false;
		LastNews = Now;
		NextAction = Now + 1.0;
		return;
	}

	// Compress time on the way, normal speed on station.
	const bool bFar = FVector2D::Distance(FVector2D(UAV->GetActorLocation()), UAV->Flight->GetOrbitCenter()) > 50000.0;
	if (bFar != (Mode.GetTimeRate() > 2.f))
	{
		Do(EKeys::T, [&Mode] { Mode.CycleTimeRate(); });
		return;
	}
	if (bFar)
	{
		LastNews = Now;
		return;
	}
	// Search through the full-screen drone camera, from a little lower.
	if (!Match.IsValid() && !ShowScreen(1)) return;
	if (UAV->Flight->GetHeight() > ViewingHeight)
	{
		Do(EKeys::Down, [&Mode] { Mode.AdjustHeight(-UAVConst::HeightStep); });
		return;
	}

	if (AReconEntity* Found = Match.Get())
	{
		if (Found->IsNeutralized()) return; // the mission ends by itself
		if (bTest && !Taken.Contains(TEXT("5_target")))
		{
			// Show the target screen once on the way.
			if (ShowScreen(2)) Shot(TEXT("5_target"));
			return;
		}
		if (!ShowScreen(1)) return;
		if (Mode.GetSelected() != Found)
		{
			if (!SetZoom(Mode, 0)) return;
			Select(Mode, *Found);
		}
		else if (UAV->Abilities->Blocker(Found).IsEmpty())
		{
			Do(EKeys::Q, [&Mode] { Mode.RequestStrike(); });
		}
		// Otherwise wait: a replacement system may still be on its way.
		NextAction = Now + 1.0;
		return;
	}

	if (AReconEntity* Current = Checking.Get())
	{
		LastNews = Now;
		if (Mode.GetSelected() != Current || Current->IsNeutralized())
		{
			NoSight.Add(Current->GetNumber(), Now);
			Checking = nullptr;
			return;
		}
		// Close in: colour where there is open sky, thermal to see through a floor.
		if (UAV->Sensor->IsThermal() != Current->IsCovered())
		{
			Do(EKeys::I, [UAV] { UAV->Sensor->SetThermal(!UAV->Sensor->IsThermal()); });
			return;
		}
		if (!SetZoom(Mode, UReconSensorComponent::CloseZoom))
		{
			SelectedAt = Now;
			return;
		}
		if (Now - SelectedAt < LookSeconds) return;
		if (Current->IsTarget())
		{
			Shot(TEXT("5_identify"));
			Match = Current;
			UE_LOG(LogTemp, Display, TEXT("UAVDEMO %s is the target"), *Current->GetCallsign());
		}
		else
		{
			Shot(Current->IsCovered() ? TEXT("4_covered") : TEXT("4_closeup"));
			Rejected.Add(Current->GetNumber());
			UE_LOG(LogTemp, Display, TEXT("UAVDEMO looked at %s, passing over"), *Current->GetCallsign());
		}
		Checking = nullptr;
		return;
	}

	// Pull back out, with thermal so that people under floors are listed too.
	if (!SetZoom(Mode, 0)) return;
	if (!UAV->Sensor->IsThermal())
	{
		Do(EKeys::I, [UAV] { UAV->Sensor->SetThermal(true); });
		return;
	}

	// Next humanoid in view that has not been looked at.
	for (AReconEntity* Contact : Mode.GetContacts())
	{
		const double* GaveUp = NoSight.Find(Contact->GetNumber());
		if (!Contact->IsPerson() || !Contact->IsInView() || Contact->IsNeutralized()
			|| Rejected.Contains(Contact->GetNumber()) || (GaveUp && Now - *GaveUp < 30.0)) continue;
		if (bTest && !Taken.Contains(TEXT("4_listing"))) { Shot(TEXT("4_listing")); return; }
		Select(Mode, *Contact);
		if (Mode.GetSelected() != Contact)
		{
			NoSight.Add(Contact->GetNumber(), Now); // another box was in the way
			continue;
		}
		Checking = Contact;
		SelectedAt = Now;
		return;
	}

	// Nobody new: let go of the last one so the camera returns to the town, then try the next town.
	if (Mode.GetSelected()) Do(EKeys::BackSpace, [&Mode] { Mode.Select(nullptr); });
	bMoveOn = Now - LastNews > 12.0;
}
