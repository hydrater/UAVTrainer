#include "UI/SUAVHud.h"

#include "Core/Missions.h"
#include "Core/UAVGameMode.h"
#include "Player/ControllerComponent.h"
#include "Player/OperatorCharacter.h"
#include "Recon/ReconEntity.h"
#include "Recon/ReconSensorComponent.h"
#include "UAV/AbilityComponent.h"
#include "UAV/FlightComponent.h"
#include "UAV/UAVPawn.h"
#include "UI/SFeedWidget.h"
#include "UI/SGpsWidget.h"
#include "UI/SPicture.h"
#include "UI/UIStyle.h"
#include "World/TerrainActor.h"
#include "Brushes/SlateColorBrush.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FButtonStyle& ButtonStyle()
	{
		static const FButtonStyle Style = FButtonStyle()
			.SetNormal(FSlateColorBrush(UI::PanelLight))
			.SetHovered(FSlateColorBrush(FLinearColor(0.03f, 0.16f, 0.16f)))
			.SetPressed(FSlateColorBrush(FLinearColor(0.08f, 0.35f, 0.32f)))
			.SetDisabled(FSlateColorBrush(FLinearColor(0.01f, 0.018f, 0.02f)))
			.SetNormalPadding(FMargin(0))
			.SetPressedPadding(FMargin(0));
		return Style;
	}

	TSharedRef<STextBlock> Label(const FString& Value, int32 Size = 10, const FLinearColor& Color = UI::Text, const char* Face = "Mono")
	{
		return SNew(STextBlock).Text(FText::FromString(Value)).Font(UI::Font(Size, Face)).ColorAndOpacity(Color).AutoWrapText(true);
	}

	/** Text that is re-evaluated every frame. */
	TSharedRef<STextBlock> Live(TFunction<FString()> Value, int32 Size = 10, TFunction<FLinearColor()> Color = nullptr, bool bWrap = false)
	{
		return SNew(STextBlock)
			.Text_Lambda([Value] { return FText::FromString(Value()); })
			.Font(UI::Font(Size))
			.AutoWrapText(bWrap)
			.ColorAndOpacity_Lambda([Color] { return FSlateColor(Color ? Color() : UI::Text); });
	}

	/** Buttons never take keyboard focus, so Space and Enter stay game controls. */
	TSharedRef<SButton> Button(const FString& Title, TFunction<void()> Action, TFunction<bool()> Highlight = nullptr)
	{
		return SNew(SButton)
			.ButtonStyle(&ButtonStyle())
			.IsFocusable(false)
			.HAlign(HAlign_Center)
			.ContentPadding(FMargin(10, 6))
			.OnClicked_Lambda([Action] { Action(); return FReply::Handled(); })
			[
				SNew(STextBlock)
				.Text(FText::FromString(Title))
				.Font(UI::Font(10, "Bold"))
				.ColorAndOpacity_Lambda([Highlight] { return FSlateColor(Highlight && Highlight() ? UI::Amber : UI::Accent); })
			];
	}

	TSharedRef<SBorder> Frame(const TSharedRef<SWidget>& Content, const FLinearColor& Color = UI::Panel, const FMargin& Padding = FMargin(8))
	{
		return SNew(SBorder).BorderImage(UI::White()).BorderBackgroundColor(Color).Padding(Padding)[ Content ];
	}

	/** Dimmed full-screen backdrop with a centred card. */
	TSharedRef<SWidget> Modal(const TSharedRef<SWidget>& Content, float Width)
	{
		return SNew(SBorder).BorderImage(UI::White()).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.78f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(Width)[ Frame(Content, UI::Panel, FMargin(24)) ]
			];
	}

	EVisibility ShowIf(bool bShow) { return bShow ? EVisibility::Visible : EVisibility::Collapsed; }

	const TCHAR* PhaseName(EMissionPhase Phase)
	{
		static const TCHAR* Names[] = { TEXT("BRIEFING"), TEXT("READY"), TEXT("TRANSIT"), TEXT("ON STATION"), TEXT("RETURNING"), TEXT("DEBRIEF") };
		return Names[static_cast<int32>(Phase)];
	}
}

bool SUAVHud::IsControllerOpen() const
{
	const AOperatorCharacter* Player = Mode.IsValid() ? Mode->GetPlayer() : nullptr;
	return Player && Player->Device->IsOpen();
}

void SUAVHud::Construct(const FArguments& InArgs)
{
	Mode = InArgs._Mode;
	LastPhase = EMissionPhase::Briefing;
	SetVisibility(EVisibility::SelfHitTestInvisible);
	auto InPlay = [this]
	{
		const EMissionPhase Phase = Mode.IsValid() ? Mode->GetPhase() : EMissionPhase::Briefing;
		return Phase != EMissionPhase::Briefing && Phase != EMissionPhase::Debrief;
	};

	ChildSlot
	[
		SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()
		[
			SNew(SBox).Visibility_Lambda([this, InPlay] { return InPlay() && !IsControllerOpen() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[ WalkingHud() ]
		]
		+ SOverlay::Slot()
		[
			SNew(SBox).Visibility_Lambda([this, InPlay] { return ShowIf(InPlay() && IsControllerOpen()); })[ ControllerScreen() ]
		]
		+ SOverlay::Slot()
		[
			SNew(SBox).Visibility_Lambda([this] { return ShowIf(Mode.IsValid() && Mode->GetPhase() == EMissionPhase::Briefing); })[ BriefingScreen() ]
		]
		+ SOverlay::Slot()
		[
			SNew(SBox).Visibility_Lambda([this] { return ShowIf(Mode.IsValid() && Mode->IsStrikePending()); })[ ConfirmDialog() ]
		]
		+ SOverlay::Slot()
		[
			SNew(SBox).Visibility_Lambda([this] { return ShowIf(Mode.IsValid() && Mode->GetPhase() == EMissionPhase::Debrief); })
			[
				Modal(SAssignNew(Debrief, SVerticalBox), 720)
			]
		]
		// Watching a simulation: nothing underneath takes clicks, only the stop button.
		+ SOverlay::Slot()
		[
			SNew(SBorder).BorderImage(UI::White()).BorderBackgroundColor(FLinearColor::Transparent)
			.Visibility_Lambda([this] { return ShowIf(Mode.IsValid() && Mode->IsSimulation()); })
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 48)
		[
			SNew(SBox).Visibility_Lambda([this] { return Mode.IsValid() && Mode->IsSimulation() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
			[
				Frame(SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[ Label(TEXT("SIMULATION: the AI is playing"), 13, UI::Amber, "Bold") ]
					+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).Visibility(AUAVGameMode::IsStream() ? EVisibility::Collapsed : EVisibility::Visible)
						[ Button(TEXT("STOP [X]"), [this] { if (Mode.IsValid()) Mode->ToMenu(); }) ] ])
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).Visibility_Lambda([this] { return Mode.IsValid() && Mode->IsNewMapNotice() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				Frame(Label(TEXT("FIVE LOSSES: NEW MAP, NEW TARGET"), 20, UI::Red, "Bold"), UI::Panel, FMargin(24))
			]
		]
		+ SOverlay::Slot()
		[
			SNew(SBox).Visibility_Lambda([this] { return ShowIf(bHelp); })[ HelpScreen() ]
		]
	];
}

TSharedRef<SWidget> SUAVHud::TargetPhoto(float Size)
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Label(TEXT("TARGET"), 10, UI::Amber, "Bold") ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(SBox).WidthOverride(Size).HeightOverride(Size)
			[
				SNew(SPicture).Size(Size).Source([this]() -> UTextureRenderTarget2D*
				{
					const AOperatorCharacter* Player = Mode.IsValid() ? Mode->GetPlayer() : nullptr;
					return Player ? Player->Device->GetTargetPhoto() : nullptr;
				})
			]
		];
}

TSharedRef<SWidget> SUAVHud::LogLines(int32 Count)
{
	// The most recent log lines, newest at the bottom.
	auto Game = [this] { return Mode.Get(); };
	TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
	for (int32 Age = Count - 1; Age >= 0; --Age)
	{
		auto Line = [Game, Age]() -> const FLogLine*
		{
			if (!Game() || Game()->GetLog().Num() <= Age) return nullptr;
			return &Game()->GetLog()[Game()->GetLog().Num() - 1 - Age];
		};
		Lines->AddSlot().AutoHeight()
		[
			Live([Line] { const FLogLine* L = Line(); return L ? FString::Printf(TEXT("%6.1f  %s"), L->Time, *L->Text) : FString(TEXT(" ")); },
				9, [Line] { const FLogLine* L = Line(); return L ? L->Color : UI::Text; })
		];
	}
	return Lines;
}

TSharedRef<SWidget> SUAVHud::StatusBar()
{
	auto Game = [this] { return Mode.Get(); };
	return Live([Game]
	{
		const AUAVPawn* U = Game() ? Game()->GetUAV() : nullptr;
		if (!U) return FString();
		const FMissionStats S = Game()->GetStats();
		return FString::Printf(TEXT("MAP %06d  %s  T+%02d:%02d  HGT %.0f m  SPD %.0f km/h  BATT %.0f%%  SYSTEMS %d  LOSSES %d/%d  AIRFRAME %d/%d"),
			UAVMap::Seed(), PhaseName(Game()->GetPhase()), static_cast<int32>(S.Seconds) / 60, static_cast<int32>(S.Seconds) % 60,
			FMath::Max(0.0, U->GetActorLocation().Z - ATerrainActor::Height(U->Flight->HasDestination() ? U->Flight->GetOrbitCenter() : FVector2D(U->GetActorLocation()))) / 100.0,
			U->Flight->IsAirborne() ? U->Flight->GetSpeed() * 0.036 : 0.0, U->Flight->GetBattery() * 100.f,
			U->Abilities->GetCharges(), Game()->GetLosses(), UAVConst::MaxLosses,
			UAVConst::Airframe - U->Flight->GetHits(), UAVConst::Airframe);
	}, 11);
}

TSharedRef<SWidget> SUAVHud::WalkingHud()
{
	return SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(16)[ Frame(TargetPhoto(170)) ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(16)[ Frame(StatusBar()) ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(16)[ LogLines(4) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(16)
		[
			Frame(Label(TEXT("[C] CONTROLLER    WASD move    SHIFT run    [H] help"), 11, UI::Accent))
		];
}

TSharedRef<SWidget> SUAVHud::ControllerScreen()
{
	return SNew(SBorder).BorderImage(UI::White()).BorderBackgroundColor(FLinearColor(0.004f, 0.006f, 0.006f, 0.97f)).Padding(14)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 16, 0)[ Label(TEXT("KESTREL CONTROLLER"), 14, UI::Accent, "Bold") ]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ StatusBar() ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)[ Button(TEXT("MAP"), [this] { SetScreen(0); }, [this] { return Screen == 0; }) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)[ Button(TEXT("DRONE CAMERA"), [this] { SetScreen(1); }, [this] { return Screen == 1; }) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0, 14, 0)[ Button(TEXT("TARGET  [V]"), [this] { SetScreen(2); }, [this] { return Screen == 2; }) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)[ Button(TEXT("HELP [H]"), [this] { ToggleHelp(); }) ]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					Button(TEXT("PUT AWAY [C]"), [this]
					{
						if (AOperatorCharacter* Player = Mode.IsValid() ? Mode->GetPlayer() : nullptr) Player->Device->SetOpen(false);
					})
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SWidgetSwitcher).WidgetIndex_Lambda([this] { return Screen; })
				+ SWidgetSwitcher::Slot()
				[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 10, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().FillHeight(1.f)[ SNew(SGpsWidget, Mode.Get()) ]
					+ SVerticalBox::Slot().AutoHeight()[ FlightBar() ]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(500)[ ReconPanel() ]
				]
				]
				+ SWidgetSwitcher::Slot()[ CameraScreen() ]
				+ SWidgetSwitcher::Slot()[ TargetScreen() ]
			]
		];
}

TSharedRef<SWidget> SUAVHud::SensorButtons()
{
	auto Game = [this] { return Mode.Get(); };
	auto Sensor = [this]() -> UReconSensorComponent* { return Mode.IsValid() && Mode->GetUAV() ? Mode->GetUAV()->Sensor.Get() : nullptr; };
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 3, 0)[ Button(TEXT("ZOOM [Z]"), [Sensor] { if (Sensor()) Sensor()->CycleZoom(); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 3, 0)[ Button(TEXT("THERMAL [I]"), [Sensor] { if (Sensor()) Sensor()->SetThermal(!Sensor()->IsThermal()); }, [Sensor] { return Sensor() && Sensor()->IsThermal(); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 3, 0)[ Button(TEXT("LOWER [DOWN]"), [Game] { if (Game()) Game()->AdjustHeight(-UAVConst::HeightStep); }) ]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ Button(TEXT("CLIMB [UP]"), [Game] { if (Game()) Game()->AdjustHeight(UAVConst::HeightStep); }) ];
}

TSharedRef<SWidget> SUAVHud::StrikeButton()
{
	auto Game = [this] { return Mode.Get(); };
	return Button(TEXT("STRIKE [Q]"), [Game] { if (Game()) Game()->RequestStrike(); });
}

TSharedRef<SWidget> SUAVHud::SelectionText()
{
	return SNew(SBox).HeightOverride(46)
		[
			Live([this]
			{
				const AReconEntity* E = Mode.IsValid() ? Mode->GetSelected() : nullptr;
				if (!E) return FString(TEXT("Select a contact (click it, or TAB) to lock the camera on it, then ZOOM in to see who it is."));
				return FString::Printf(TEXT("%s %s   %s\nSTATUS %s%s"), *E->GetCallsign(), *E->GetDisplayName(),
					*UAVRules::FormatCoords(E->GetPos()), *E->GetStatusText(),
					E->IsInView() || E->IsNeutralized() ? TEXT("") : TEXT("  (no sight: try THERMAL)"));
			}, 10, nullptr, true)
		];
}

TSharedRef<SWidget> SUAVHud::CameraScreen()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				// As large as fits, keeping the camera's 16:9.
				SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
				[
					SNew(SBox).WidthOverride(1280).HeightOverride(720)[ SNew(SFeedWidget, Mode.Get()) ]
				]
			]
			// The face to look for, always to hand.
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)[ Frame(TargetPhoto(140), UI::Panel, FMargin(4)) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(2.f).Padding(0, 0, 10, 0)[ SensorButtons() ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ StrikeButton() ]
		]
		+ SVerticalBox::Slot().AutoHeight()[ SelectionText() ]
		+ SVerticalBox::Slot().AutoHeight()[ LogLines(2) ];
}

TSharedRef<SWidget> SUAVHud::TargetScreen()
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[ TargetPhoto(520) ]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
				[
					SNew(SBox).WidthOverride(1280).HeightOverride(720)[ SNew(SFeedWidget, Mode.Get()) ]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)[ SensorButtons() ]
			+ SVerticalBox::Slot().AutoHeight()[ SelectionText() ]
			+ SVerticalBox::Slot().AutoHeight()[ StrikeButton() ]
		];
}

TSharedRef<SWidget> SUAVHud::FlightBar()
{
	auto Game = [this] { return Mode.Get(); };
	auto Pattern = [this](EOrbitPattern P)
	{
		return [this, P] { const AUAVPawn* U = Mode.IsValid() ? Mode->GetUAV() : nullptr; return U && U->Flight->GetPattern() == P; };
	};

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	auto Add = [&Row](const TSharedRef<SWidget>& W) { Row->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[ W ]; };
	Add(Button(TEXT("CIRCLE [1]"), [Game] { if (Game()) Game()->SetPattern(EOrbitPattern::Circle); }, Pattern(EOrbitPattern::Circle)));
	Add(Button(TEXT("FIG-8 [2]"), [Game] { if (Game()) Game()->SetPattern(EOrbitPattern::FigureEight); }, Pattern(EOrbitPattern::FigureEight)));
	Add(Button(TEXT("TRACK [3]"), [Game] { if (Game()) Game()->SetPattern(EOrbitPattern::Racetrack); }, Pattern(EOrbitPattern::Racetrack)));
	Add(Button(TEXT("R- [["), [Game] { if (Game()) Game()->AdjustRadius(-5000.0); }));
	Add(Button(TEXT("R+ ]]"), [Game] { if (Game()) Game()->AdjustRadius(5000.0); }));
	Add(Button(TEXT("TIME [T]"), [Game] { if (Game()) Game()->CycleTimeRate(); }, [Game] { return Game() && Game()->GetTimeRate() > 1.f; }));
	Add(Button(TEXT("ABORT [B]"), [Game] { if (Game()) Game()->ReturnToBase(); }));
	Add(SNew(SBox).VAlign(VAlign_Center)
		[
			Live([Game]
			{
				const AUAVPawn* U = Game() ? Game()->GetUAV() : nullptr;
				return U ? FString::Printf(TEXT("RADIUS %.0f m"), U->Flight->GetOrbitRadius() / 100.0) : FString();
			})
		]);

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)[ Row ]
		+ SVerticalBox::Slot().AutoHeight()[ LogLines(4) ];
}

TSharedRef<SWidget> SUAVHud::ReconPanel()
{
	auto Game = [this] { return Mode.Get(); };
	return Frame(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(272)[ SNew(SFeedWidget, Game()) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[ SensorButtons() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4).HAlign(HAlign_Center)[ TargetPhoto(160) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
		[
			Live([Game] { return Game() ? FString::Printf(TEXT("IN CAMERA VIEW %d    [TAB] cycle"),
				Game()->GetContacts().FilterByPredicate([](const AReconEntity* E) { return E->IsInView(); }).Num()) : FString(); }, 11,
				[] { return UI::Accent; })
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SAssignNew(ContactList, SScrollBox)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[ SelectionText() ]
		+ SVerticalBox::Slot().AutoHeight()[ StrikeButton() ]);
}

void SUAVHud::RebuildContacts(const TArray<AReconEntity*>& Contacts)
{
	ContactList->ClearChildren();
	for (AReconEntity* Contact : Contacts)
	{
		TWeakObjectPtr<AReconEntity> E = Contact;
		auto Color = [this, E]
		{
			if (!E.IsValid() || E->IsNeutralized()) return UI::Dim;
			return Mode.IsValid() && Mode->GetSelected() == E.Get() ? UI::Amber : UI::Text;
		};
		ContactList->AddSlot().Padding(0, 0, 0, 2)
		[
			SNew(SButton)
			.ButtonStyle(&ButtonStyle())
			.IsFocusable(false)
			.ContentPadding(FMargin(6, 3))
			.OnClicked_Lambda([this, E] { if (Mode.IsValid() && E.IsValid()) Mode->Select(E.Get()); return FReply::Handled(); })
			[
				Live([E]
				{
					if (!E.IsValid()) return FString();
					return FString::Printf(TEXT("%s  %-9s %s"), *E->GetCallsign(), *E->GetDisplayName(),
						E->IsNeutralized() ? TEXT("DOWN") : E->IsInView() ? TEXT("") : TEXT("out of view"));
				}, 10, Color)
			]
		];
	}
}

TSharedRef<SWidget> SUAVHud::BriefingScreen()
{
	auto Game = [this] { return Mode.Get(); };
	return Modal(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("KESTREL // SYSTEM"), 28, UI::Accent, "Bold") ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 14)
		[
			Label(TEXT("A fictional simulation. The VORN Collective holds three settlements, with hostages inside. ")
				TEXT("Find the person with this face and take them out. Killing a hostage fails the mission at once. ")
				TEXT("Armed units only notice your system when it flies close, in front of them."), 11)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14).HAlign(HAlign_Center)[ TargetPhoto(300) ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 6, 0)[ Button(TEXT("PLAY"), [Game] { if (Game()) Game()->Start(false); }) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 6, 0)[ Button(TEXT("SIMULATION (AI PLAYS)"), [Game] { if (Game()) Game()->Start(true); }) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Button(TEXT("NEW MAP"), [Game] { if (Game()) Game()->Generate(FMath::RandRange(1, 999999)); }) ]
		], 760);
}

TSharedRef<SWidget> SUAVHud::ConfirmDialog()
{
	auto Game = [this] { return Mode.Get(); };
	return Modal(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("CONFIRM ENGAGEMENT"), 18, UI::Amber, "Bold") ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14)
		[
			Live([Game]
			{
				if (!Game() || !Game()->IsStrikePending() || !Game()->GetSelected() || !Game()->GetUAV()) return FString();
				const AReconEntity* Target = Game()->GetSelected();
				FString Result = FString::Printf(TEXT("STRIKE on %s %s\n\nThis system will dive and be expended.\nBlast radius %.0f m\n\nSeen in the blast:"),
					*Target->GetCallsign(), *Target->GetDisplayName(), UAVConst::StrikeRadius / 100.0);
				for (const AReconEntity* E : Game()->GetUAV()->Abilities->Affected(Target))
				{
					// Only what the sensor has seen is shown; anyone unseen is a risk the player takes.
					if (E->IsSeen()) Result += FString::Printf(TEXT("\n  %s  %s"), *E->GetCallsign(), *E->GetDisplayName());
				}
				return Result;
			}, 11)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 6, 0)[ Button(TEXT("CONFIRM [ENTER]"), [Game] { if (Game()) Game()->ConfirmEngagement(); }) ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Button(TEXT("CANCEL [BACKSPACE]"), [Game] { if (Game()) Game()->CancelEngagement(); }) ]
		], 520);
}

void SUAVHud::RebuildDebrief()
{
	AUAVGameMode* Game = Mode.Get();
	if (!Game) return;
	const FMissionStats S = Game->GetStats();
	const bool bSuccess = UAVRules::IsSuccess(S);
	Debrief->ClearChildren();
	auto Add = [this](const TSharedRef<SWidget>& W) { Debrief->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[ W ]; };

	Add(Label(bSuccess ? TEXT("MISSION ACCOMPLISHED") : S.HostagesHarmed > 0 ? TEXT("FAILED: HOSTAGE KILLED") : TEXT("MISSION FAILED"), 22, bSuccess ? UI::Green : UI::Red, "Bold"));
	Add(Label(FString::Printf(TEXT("GRADE %s     SCORE %d"), UAVRules::Grade(S), UAVRules::Score(S)), 18, UI::Amber, "Bold"));
	Add(TargetPhoto(150));
	Add(Label(FString::Printf(TEXT("Target down       %s\nOther units down  %d\nHostages harmed   %d\n")
		TEXT("Strikes flown     %d\nSystems lost      %d\nSortie time       %02d:%02d"),
		S.TargetsDown >= S.Targets ? TEXT("yes") : TEXT("no"), S.OthersDown, S.HostagesHarmed, S.StrikesFlown, S.SystemsLost,
		static_cast<int32>(S.Seconds) / 60, static_cast<int32>(S.Seconds) % 60), 11));

	// The debrief reveals who everyone was.
	TSharedRef<SScrollBox> Recon = SNew(SScrollBox);
	for (const AReconEntity* E : Game->GetEntities())
	{
		const TCHAR* Outcome = E->IsNeutralized() ? TEXT("down") : !E->IsSeen() ? TEXT("never seen") : TEXT("seen");
		Recon->AddSlot()
		[
			Label(FString::Printf(TEXT("%s  %-22s %-7s %-11s %s"), *E->GetCallsign(), UAVRules::Info(E->GetEntityClass()).Name,
				E->IsTarget() ? TEXT("TARGET") : TEXT(""), Outcome, *UAVRules::FormatCoords(E->GetPos())), 8)
		];
	}
	Add(SNew(SBox).MaxDesiredHeight(180)[ Recon ]);
	TWeakObjectPtr<AUAVGameMode> Weak = Game;
	Add(Live([Weak, bSuccess]
	{
		if (!Weak.IsValid()) return FString();
		if (Weak->IsNewMapDue()) return FString(TEXT("Five losses on this map. A new one follows."));
		const int32 Left = FMath::CeilToInt32(Weak->GetDebriefLeft());
		const FString Count = FString::Printf(TEXT("Losses on this map: %d of %d."), Weak->GetLosses(), UAVConst::MaxLosses);
		return Left > 0 ? Count + FString::Printf(TEXT("  %s in %d s."), bSuccess ? TEXT("Main menu") : TEXT("The AI retries"), Left) : Count;
	}, 11));
	TSharedRef<SHorizontalBox> Choices = SNew(SHorizontalBox);
	if (!bSuccess)
	{
		Choices->AddSlot().FillWidth(1.f).Padding(0, 0, 6, 0)[ Button(TEXT("RETRY THIS MAP"), [Game] { Game->Generate(UAVMap::Seed()); Game->Accept(); }) ];
	}
	Choices->AddSlot().FillWidth(1.f)[ Button(TEXT("MAIN MENU"), [Game] { Game->ToMenu(); }) ];
	Add(Choices);
}

TSharedRef<SWidget> SUAVHud::HelpScreen()
{
	return Modal(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("CONTROLS"), 18, UI::Accent, "Bold") ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12)
		[
			Label(TEXT("WASD, mouse, Shift  walk, look, run\nC                   take out / put away the controller\n\n")
				TEXT("ON THE CONTROLLER\nV                   map / drone camera / target screen\nTap the map         send the system there (launches it)\n")
				TEXT("Shift + tap         add waypoint\nDrag, wheel         pan, zoom the map\nF / G               map to system / selection\n")
				TEXT("1 2 3, [ ]          orbit pattern, radius\nTab, or tap         select a contact\n")
				TEXT("Z / I               camera zoom / thermal\nUp / Down           climb / lower the system\nQ                   strike\n")
				TEXT("Enter / Backspace   confirm / cancel\nB                   abort the mission\n")
				TEXT("T / P               time compression / pause\nH                   this help\n\n")
				TEXT("Select a humanoid, zoom to CLOSE and compare the face you see with the target. Low and level shows it best.\n")
				TEXT("STRIKE destroys everything within 12 m, hostages included.\n")
				TEXT("Armed units fire if you fly close and they are facing you. A microwave hit is fatal.\n")
				TEXT("Five losses (drones destroyed, or strikes on the wrong person) bring a new map."), 11)
		]
		+ SVerticalBox::Slot().AutoHeight()[ Button(TEXT("CLOSE"), [this] { ToggleHelp(); }) ], 660);
}

void SUAVHud::Tick(const FGeometry& Geometry, const double Time, const float DeltaTime)
{
	SCompoundWidget::Tick(Geometry, Time, DeltaTime);
	AUAVGameMode* Game = Mode.Get();
	if (!Game) return;

	// Rebuild rows only when membership changes; row text updates itself.
	const TArray<AReconEntity*> Contacts = Game->GetContacts();
	bool bChanged = Contacts.Num() != Listed.Num();
	for (int32 i = 0; !bChanged && i < Contacts.Num(); ++i) bChanged = Listed[i].Get() != Contacts[i];
	if (bChanged)
	{
		Listed.Reset();
		for (AReconEntity* E : Contacts) Listed.Add(E);
		RebuildContacts(Contacts);
	}

	const EMissionPhase Phase = Game->GetPhase();
	if (Phase != LastPhase)
	{
		LastPhase = Phase;
		if (Phase == EMissionPhase::Debrief) RebuildDebrief();
	}
}
