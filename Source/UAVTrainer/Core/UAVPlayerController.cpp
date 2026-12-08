#include "Core/UAVPlayerController.h"

#include "Components/InputComponent.h"
#include "Core/SimPlayer.h"
#include "Core/UAVGameMode.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Player/ControllerComponent.h"
#include "Player/OperatorCharacter.h"
#include "Recon/ReconEntity.h"
#include "Recon/ReconSensorComponent.h"
#include "UAV/UAVPawn.h"
#include "UI/SUAVHud.h"

AUAVPlayerController::AUAVPlayerController()
{
	bShouldPerformFullTickWhenPaused = true;
}

void AUAVPlayerController::BeginPlay()
{
	Super::BeginPlay();
	AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>();
	if (!Mode || !GetWorld()->GetGameViewport()) return;

	SAssignNew(Hud, SUAVHud).Mode(Mode);
	GetWorld()->GetGameViewport()->AddViewportWidgetContent(Hud.ToSharedRef());

	if (FParse::Param(FCommandLine::Get(), TEXT("UAVDemo"))) GetWorld()->SpawnActor<ASimPlayer>()->bTest = true;
	if (AUAVGameMode::IsStream())
	{
		// Viewers' mouse and keyboard reach the game through the stream, so nothing here may respond to them.
		Hud->SetVisibility(EVisibility::HitTestInvisible);
		GetWorld()->GetGameViewport()->SetIgnoreInput(true);
		GEngine->SetMaxFPS(30.f); // half the work for the host, and a sharper picture for the same upload
	}
	if (AUAVGameMode::IsStream() || FParse::Param(FCommandLine::Get(), TEXT("UAVSim")))
	{
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]
		{
			if (AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>()) Mode->Start(true);
		}));
	}
}

void AUAVPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Hud && GetWorld() && GetWorld()->GetGameViewport())
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Hud.ToSharedRef());
	}
	Hud.Reset();
	Super::EndPlay(Reason);
}

void AUAVPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	const AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>();
	const AOperatorCharacter* Body = Cast<AOperatorCharacter>(GetPawn());
	if (!Mode || !Body || !Hud || AUAVGameMode::IsStream()) return;

	const EMissionPhase Phase = Mode->GetPhase();
	const bool bScreen = Mode->IsSimulation() || Body->Device->IsOpen() || Hud->IsHelpShown() || Mode->IsStrikePending()
		|| Phase == EMissionPhase::Briefing || Phase == EMissionPhase::Debrief;
	if (bScreen == bScreenHasMouse && bScreen == bShowMouseCursor) return;
	bScreenHasMouse = bShowMouseCursor = bScreen;
	if (bScreen)
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(InputMode);
	}
	else SetInputMode(FInputModeGameOnly());
}

void AUAVPlayerController::ToggleController()
{
	const AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>();
	AOperatorCharacter* Body = Cast<AOperatorCharacter>(GetPawn());
	if (!Mode || !Body || Mode->GetPhase() == EMissionPhase::Briefing || Mode->GetPhase() == EMissionPhase::Debrief) return;
	Body->Device->SetOpen(!Body->Device->IsOpen());
}

void AUAVPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	auto Bind = [this](const FKey& Key, TFunction<void(AUAVGameMode&)> Action, bool bWhileSimulating = false)
	{
		FInputKeyBinding Binding(Key, IE_Pressed);
		Binding.bExecuteWhenPaused = true;
		Binding.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this, [this, Action, bWhileSimulating]
		{
			AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>();
			if (Mode && (bWhileSimulating || !Mode->IsSimulation())) Action(*Mode);
		});
		InputComponent->KeyBindings.Add(MoveTemp(Binding));
	};

	Bind(EKeys::C, [this](AUAVGameMode&) { ToggleController(); });
	Bind(EKeys::V, [this](AUAVGameMode&) { if (Hud) Hud->CycleScreen(); });
	Bind(EKeys::B, [](AUAVGameMode& M) { M.ReturnToBase(); });
	Bind(EKeys::One, [](AUAVGameMode& M) { M.SetPattern(EOrbitPattern::Circle); });
	Bind(EKeys::Two, [](AUAVGameMode& M) { M.SetPattern(EOrbitPattern::FigureEight); });
	Bind(EKeys::Three, [](AUAVGameMode& M) { M.SetPattern(EOrbitPattern::Racetrack); });
	Bind(EKeys::LeftBracket, [](AUAVGameMode& M) { M.AdjustRadius(-5000.0); });
	Bind(EKeys::RightBracket, [](AUAVGameMode& M) { M.AdjustRadius(5000.0); });
	Bind(EKeys::Tab, [](AUAVGameMode& M) { M.SelectNext(); });
	Bind(EKeys::Q, [](AUAVGameMode& M) { M.RequestStrike(); });
	Bind(EKeys::Up, [](AUAVGameMode& M) { M.AdjustHeight(UAVConst::HeightStep); });
	Bind(EKeys::Down, [](AUAVGameMode& M) { M.AdjustHeight(-UAVConst::HeightStep); });
	Bind(EKeys::Enter, [](AUAVGameMode& M) { M.ConfirmEngagement(); });
	Bind(EKeys::BackSpace, [](AUAVGameMode& M)
	{
		if (M.IsStrikePending()) M.CancelEngagement();
		else M.Select(nullptr);
	});
	Bind(EKeys::Z, [](AUAVGameMode& M) { if (AUAVPawn* U = M.GetUAV()) U->Sensor->CycleZoom(); });
	Bind(EKeys::I, [](AUAVGameMode& M) { if (AUAVPawn* U = M.GetUAV()) U->Sensor->SetThermal(!U->Sensor->IsThermal()); });
	Bind(EKeys::T, [](AUAVGameMode& M) { M.CycleTimeRate(); });
	Bind(EKeys::P, [this](AUAVGameMode&) { SetPause(!IsPaused()); }, true);
	Bind(EKeys::X, [](AUAVGameMode& M) { if (M.IsSimulation()) M.ToMenu(); }, true);
	Bind(EKeys::F, [](AUAVGameMode& M)
	{
		if (AOperatorCharacter* Player = M.GetPlayer()) Player->Device->CentreOn(FVector2D(M.GetUAV()->GetActorLocation()), 40000.0);
	});
	Bind(EKeys::G, [](AUAVGameMode& M)
	{
		AOperatorCharacter* Player = M.GetPlayer();
		if (Player && M.GetSelected()) Player->Device->CentreOn(M.GetSelected()->GetPos(), 6000.0);
	});
	Bind(EKeys::H, [this](AUAVGameMode&) { if (Hud) Hud->ToggleHelp(); }, true);
}
