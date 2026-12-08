#include "Core/UAVGameMode.h"

#include "Core/Missions.h"
#include "Core/SimPlayer.h"
#include "Core/UAVAudio.h"
#include "Core/UAVPlayerController.h"
#include "Engine/World.h"
#include "Player/ControllerComponent.h"
#include "Player/OperatorCharacter.h"
#include "Recon/ReconEntity.h"
#include "EngineUtils.h"
#include "Recon/ReconSensorComponent.h"
#include "UAV/AbilityComponent.h"
#include "UAV/FlightComponent.h"
#include "UAV/StrikeDive.h"
#include "UAV/UAVPawn.h"
#include "World/TerrainActor.h"
#include "World/Town.h"

namespace
{
	const FLinearColor Warn(1.f, 0.65f, 0.1f), Bad(1.f, 0.2f, 0.15f), Good(0.2f, 1.f, 0.5f);
}

AUAVGameMode::AUAVGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AOperatorCharacter::StaticClass();
	UAVClass = AUAVPawn::StaticClass();
	PlayerControllerClass = AUAVPlayerController::StaticClass();
}

void AUAVGameMode::BeginPlay()
{
	// The map places one so the editor viewport shows the world; spawn it for other maps.
	for (TActorIterator<ATerrainActor> It(GetWorld()); It; ++It) Terrain = *It;
	if (!Terrain) Terrain = GetWorld()->SpawnActor<ATerrainActor>();
	Super::BeginPlay();
	UAV = GetWorld()->SpawnActor<AUAVPawn>(UAVClass);
	int32 Seed = FMath::RandRange(1, 999999);
	FParse::Value(FCommandLine::Get(), TEXT("MapSeed="), Seed);
	Generate(Seed);
	for (const TCHAR* Loop : { TEXT("Wind"), TEXT("Radio") })
	{
		if (USoundBase* Sound = UAVAudio::Load(Loop)) UGameplayStatics::PlaySound2D(this, Sound, 0.25f);
	}
}

AOperatorCharacter* AUAVGameMode::GetPlayer() const
{
	return Cast<AOperatorCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

void AUAVGameMode::Generate(int32 Seed)
{
	if (!UAV) return;

	bBriefing = true;
	bDebrief = bAnnouncedBattery = false;
	TargetDownFor = NewMapIn = DebriefLeft = 0.f;
	NoticeUntil = 0.0;
	if (Seed != UAVMap::Seed()) Losses = 0; // a retry keeps the count
	Elapsed = 0.f;
	LastFireWarning = -100.f;
	Log.Reset();
	Selected = nullptr;
	PendingTarget = nullptr;
	UAV->Flight->ResetAtBase();
	UAV->Abilities->Rearm();
	UAV->Flight->SetHeight(UAVConst::DefaultFlightHeight);
	UAV->Sensor->Track = nullptr;
	UAV->Sensor->SetThermal(false); // before the floors it hides are rebuilt
	for (TActorIterator<AStrikeDive> It(GetWorld()); It; ++It) It->Destroy();
	TimeRate = 1.f;
	UGameplayStatics::SetGlobalTimeDilation(this, TimeRate);
	UGameplayStatics::SetGamePaused(this, false);

	for (AReconEntity* Entity : Entities)
	{
		if (Entity) Entity->Destroy(); // they point into the town layout
	}
	Entities.Reset();
	UAVMap::Generate(Seed);
	UAVTown::Reset();
	if (Terrain) Terrain->Rebuild();
	SpawnMissionEntities();

	if (AOperatorCharacter* Player = GetPlayer())
	{
		// Behind the launcher, with it in view.
		Player->PlaceAt(UAVConst::BasePos + FVector2D(-320, 60), 5.0);
		Player->Device->SetOpen(false);
		Player->Device->CentreOn(FVector2D::ZeroVector, UAVConst::WorldHalf * 1.02);
	}
}

void AUAVGameMode::Start(bool bSimulate)
{
	if (!bBriefing) return;
	bSimulation = bSimulate;
	Accept();
	if (bSimulation && !Sim) Sim = GetWorld()->SpawnActor<ASimPlayer>();
}

bool AUAVGameMode::IsStream()
{
	return FParse::Param(FCommandLine::Get(), TEXT("UAVStream"));
}

void AUAVGameMode::ToMenu()
{
	if (Sim) Sim->Destroy();
	Sim = nullptr;
	bSimulation = false;
	Generate(FMath::RandRange(1, 999999));
	UE_LOG(LogTemp, Display, TEXT("UAVMENU map=%d"), UAVMap::Seed());
}

bool AUAVGameMode::IsNewMapNotice() const
{
	return GetWorld()->GetTimeSeconds() < NoticeUntil;
}

void AUAVGameMode::AddLoss()
{
	if (Losses >= UAVConst::MaxLosses) return;
	++Losses;
	AddLog(FString::Printf(TEXT("Loss %d of %d."), Losses, UAVConst::MaxLosses), Warn);
	if (Losses >= UAVConst::MaxLosses) NewMapIn = 4.f; // time to see what happened
}

void AUAVGameMode::NotifyStrike(bool bAimedAtPerson)
{
	const FMissionStats Stats = GetStats();
	if (UAVRules::IsSuccess(Stats)) return;
	// Taking out a vehicle is a fair use of a system. Killing the wrong person or a hostage is a loss,
	// and so is spending the last one without getting the target.
	if (bAimedAtPerson || Stats.HostagesHarmed > 0 || UAV->Abilities->GetCharges() == 0) AddLoss();
}

void AUAVGameMode::Accept()
{
	if (!bBriefing) return;
	bBriefing = false;
	AddLog(TEXT("Press C to take out the controller."));
	UAVAudio::Play(this, TEXT("Radio_Open"));
}

void AUAVGameMode::SpawnMissionEntities()
{
	const TArray<FTown>& Towns = UAVTown::All();
	TArray<TArray<int32>> Rooms;
	for (const FTown& Town : Towns)
	{
		TArray<int32>& Free = Rooms.AddDefaulted_GetRef();
		for (int32 i = 0; i < Town.Nodes.Num(); ++i)
		{
			if (Town.Nodes[i].bIndoors) Free.Add(i);
		}
	}

	FRandomStream Rand(UAVMap::Seed());
	TArray<FSpawn> Roster = UAVMap::Roster(UAVMap::Seed());
	// Contact numbers must not hint at class or target, so deal them in a random order.
	for (int32 i = Roster.Num() - 1; i > 0; --i) Roster.Swap(i, Rand.RandRange(0, i));

	int32 Number = 1;
	for (const FSpawn& Spawn : Roster)
	{
		AReconEntity* Entity = GetWorld()->SpawnActor<AReconEntity>();
		const int32 TownIndex = Rand.RandRange(0, Towns.Num() - 1);
		if (UAVRules::IsHumanoid(Spawn.Class))
		{
			TArray<int32>& Free = Rooms[TownIndex];
			const int32 Pick = Rand.RandRange(0, Free.Num() - 1);
			Entity->InitPerson(Spawn, Towns[TownIndex], Free[Pick], Number++);
			Free.RemoveAtSwap(Pick);
			Entities.Add(Entity);
			continue;
		}

		// Rejection-sample dry open ground outside the town and clear of other units.
		const FVector2D Area = Towns[TownIndex].Center;
		FVector2D Spot = Area + FVector2D(0, UAVTown::HalfExtent + 3000.0);
		for (int32 Try = 0; Try < 200; ++Try)
		{
			const double Angle = Rand.FRandRange(0.0, UE_DOUBLE_TWO_PI);
			const FVector2D Candidate = Area + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Rand.FRandRange(8500.0, 24000.0);
			const bool bCrowded = Entities.ContainsByPredicate([&](const AReconEntity* E) { return FVector2D::Distance(E->GetPos(), Candidate) < 4000.0; });
			if (ATerrainActor::IsLand(Candidate) && !UAVTown::IsInTown(Candidate, 600.0) && !bCrowded)
			{
				Spot = Candidate;
				break;
			}
		}
		Entity->Init(Spawn, Spot, Number++);
		Entity->SetActorRotation(FRotator(0, Rand.FRandRange(0.f, 360.f), 0)); // parked any which way
		Entities.Add(Entity);
	}
}

EMissionPhase AUAVGameMode::GetPhase() const
{
	if (bBriefing) return EMissionPhase::Briefing;
	if (bDebrief) return EMissionPhase::Debrief;
	switch (UAV ? UAV->Flight->GetState() : EFlightState::Grounded)
	{
	case EFlightState::Transit: return EMissionPhase::Transit;
	case EFlightState::Orbit: return EMissionPhase::OnStation;
	case EFlightState::Returning:
	case EFlightState::Landed: return EMissionPhase::Returning;
	default: return EMissionPhase::Planning;
	}
}

bool AUAVGameMode::IsSortieActive() const
{
	const EMissionPhase Phase = GetPhase();
	return Phase == EMissionPhase::Transit || Phase == EMissionPhase::OnStation || Phase == EMissionPhase::Returning;
}

FMissionStats AUAVGameMode::GetStats() const
{
	FMissionStats Stats;
	for (const AReconEntity* Entity : Entities)
	{
		const bool bHostile = UAVRules::Info(Entity->GetEntityClass()).bHostile;
		Stats.Targets += Entity->IsTarget();
		Stats.TargetsDown += Entity->IsTarget() && Entity->IsNeutralized();
		Stats.OthersDown += bHostile && !Entity->IsTarget() && Entity->IsNeutralized();
		Stats.HostagesHarmed += Entity->GetEntityClass() == EEntityClass::Hostage && Entity->IsNeutralized();
	}
	if (UAV)
	{
		Stats.BatteryLeft = UAV->Flight->GetBattery();
		Stats.SystemsLost = UAV->Abilities->GetSystemsLost();
		Stats.StrikesFlown = UAbilityComponent::MaxCharges - UAV->Abilities->GetCharges() - Stats.SystemsLost;
	}
	Stats.Seconds = Elapsed;
	return Stats;
}

void AUAVGameMode::EndMission()
{
	if (bBriefing || bDebrief) return;
	bDebrief = true;
	PendingTarget = nullptr;
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	const FMissionStats Stats = GetStats();
	const bool bSuccess = UAVRules::IsSuccess(Stats);
	UAVAudio::Play(this, bSuccess ? TEXT("Success") : TEXT("Failure"));
	OnMissionEnded(UAVRules::Score(Stats), bSuccess);
	UE_LOG(LogTemp, Display, TEXT("UAVEND success=%d hostages=%d map=%d sim=%d"), bSuccess, Stats.HostagesHarmed, UAVMap::Seed(), bSimulation);
	if (!bSuccess && Stats.HostagesHarmed == 0 && UAV->Abilities->GetCharges() > 0) AddLoss(); // aborted
	// A win returns to the menu, and the AI retries by itself. A beaten player chooses.
	DebriefLeft = bSuccess || bSimulation ? 10.f : 0.f;
}

void AUAVGameMode::LoseSystem(const TCHAR* Reason)
{
	UAV->PlayShotDown();
	UAV->Abilities->LoseSystem();
	PendingTarget = nullptr;
	AddLog(FString::Printf(TEXT("SYSTEM LOST: %s. %s"), Reason,
		UAV->Flight->IsAirborne() ? TEXT("Next one launched from base.") : TEXT("None left.")), Bad);
	AddLoss();
}

void AUAVGameMode::NotifyFire(AReconEntity* Shooter, bool bHit)
{
	if (!UAV || !UAV->Flight->IsAirborne()) return;
	if (!bHit)
	{
		if (Elapsed - LastFireWarning > 8.f)
		{
			LastFireWarning = Elapsed;
			AddLog(TEXT("TAKING FIRE - move the orbit away."), Warn);
			UAVAudio::Play(this, TEXT("Alert"), 0.6f);
		}
		return;
	}
	if (Shooter->GetWeapon().bBurnsOut)
	{
		LoseSystem(TEXT("electronics burned out by microwave"));
		return;
	}
	if (UAV->Flight->TakeHit())
	{
		LoseSystem(Shooter->GetEntityClass() == EEntityClass::Jammer ? TEXT("link severed") : TEXT("shot down"));
		return;
	}
	AddLog(FString::Printf(TEXT("HIT. Airframe %d/%d."), UAVConst::Airframe - UAV->Flight->GetHits(), UAVConst::Airframe), Bad);
	UAVAudio::Play(this, TEXT("Alert"));
}

void AUAVGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bBriefing || !UAV) return;

	// Maps are replaced here, never from inside a unit's own update.
	if (NewMapIn > 0.f && !AStrikeDive::FindFlying(GetWorld()))
	{
		const FMissionStats Now = GetStats();
		const bool bWon = UAVRules::IsSuccess(Now); // a strike already diving can still win
		NewMapIn = bWon ? 0.f : NewMapIn - DeltaTime;
		if (NewMapIn <= 0.f && !bWon)
		{
			Generate(FMath::RandRange(1, 999999));
			Accept();
			NoticeUntil = GetWorld()->GetTimeSeconds() + 6.0;
			AddLog(TEXT("Five losses. New map, new target."), Warn);
			return;
		}
	}
	if (bDebrief)
	{
		if (DebriefLeft <= 0.f || NewMapIn > 0.f) return;
		DebriefLeft -= DeltaTime;
		if (DebriefLeft > 0.f) return;
		if (UAVRules::IsSuccess(GetStats()))
		{
			ToMenu();
			if (IsStream()) Start(true);
		}
		else
		{
			Generate(UAVMap::Seed());
			Accept();
		}
		return;
	}

	UFlightComponent* Flight = UAV->Flight;
	if (Flight->GetState() == EFlightState::Grounded) return;
	Elapsed += DeltaTime;
	if (AStrikeDive::FindFlying(GetWorld())) return; // let it arrive before judging anything

	// The mission is over a few seconds after the target is down, so the blast can be watched.
	const FMissionStats Stats = GetStats();
	if (Stats.TargetsDown >= Stats.Targets) TargetDownFor += DeltaTime;
	// A dead hostage fails the mission at once.
	if (Stats.HostagesHarmed > 0 || TargetDownFor > 4.f || Flight->GetState() == EFlightState::Landed)
	{
		EndMission();
		return;
	}
	if (Flight->GetBattery() <= 0.f)
	{
		LoseSystem(TEXT("battery depleted"));
		return;
	}
	if (Flight->GetBattery() > 0.25f) bAnnouncedBattery = false; // a fresh system
	if (!bAnnouncedBattery && Flight->GetBattery() < 0.25f)
	{
		bAnnouncedBattery = true;
		AddLog(TEXT("BATTERY 25% - strike or abort."), Warn);
		UAVAudio::Play(this, TEXT("Alert"));
	}
}

void AUAVGameMode::SetDestination(const FVector2D& Point, bool bAppend)
{
	const EMissionPhase Phase = GetPhase();
	if (!UAV || Phase == EMissionPhase::Briefing || Phase == EMissionPhase::Debrief) return;
	UAV->Flight->SetDestination(Point, bAppend);
	if (UAV->Flight->Launch())
	{
		AddLog(TEXT("KESTREL airborne."), Good);
		UAVAudio::Play(this, TEXT("Launch"));
		return;
	}
	AddLog(FString::Printf(TEXT("%s %s"), bAppend ? TEXT("Waypoint added") : TEXT("Orbit point"), *UAVRules::FormatCoords(Point)));
	UAVAudio::Play(this, TEXT("Waypoint"));
}

void AUAVGameMode::ReturnToBase()
{
	if (!UAV || !UAV->Flight->IsAirborne()) return;
	UAV->Flight->ReturnToBase();
	AddLog(TEXT("Aborting: returning to base."));
	UAVAudio::Play(this, TEXT("Waypoint"));
}

void AUAVGameMode::SetPattern(EOrbitPattern Pattern)
{
	if (UAV) UAV->Flight->SetOrbit(Pattern, UAV->Flight->GetOrbitRadius());
	UAVAudio::Play(this, TEXT("Click"));
}

void AUAVGameMode::AdjustRadius(double Delta)
{
	if (UAV) UAV->Flight->SetOrbit(UAV->Flight->GetPattern(), UAV->Flight->GetOrbitRadius() + Delta);
	UAVAudio::Play(this, TEXT("Click"));
}

void AUAVGameMode::AdjustHeight(double Delta)
{
	if (UAV) UAV->Flight->SetHeight(UAV->Flight->GetHeight() + Delta);
	UAVAudio::Play(this, TEXT("Click"));
}

void AUAVGameMode::CycleTimeRate()
{
	TimeRate = TimeRate >= 4.f ? 1.f : TimeRate * 2.f;
	UGameplayStatics::SetGlobalTimeDilation(this, TimeRate);
	UAVAudio::Play(this, TEXT("Click"));
}

TArray<AReconEntity*> AUAVGameMode::GetContacts() const
{
	TArray<AReconEntity*> Contacts;
	for (AReconEntity* Entity : Entities)
	{
		if (Entity && (Entity->IsInView() || Entity == Selected.Get())) Contacts.Add(Entity);
	}
	// Number order says nothing about who anyone is.
	Contacts.Sort([](const AReconEntity& A, const AReconEntity& B) { return A.GetNumber() < B.GetNumber(); });
	return Contacts;
}

void AUAVGameMode::Select(AReconEntity* Entity)
{
	Selected = Entity;
	PendingTarget = nullptr;
	if (UAV) UAV->Sensor->Track = Entity;
	if (Entity) UAVAudio::Play(this, TEXT("Click"));
}

void AUAVGameMode::SelectNext()
{
	const TArray<AReconEntity*> Contacts = GetContacts();
	if (Contacts.IsEmpty()) return;
	Select(Contacts[(Contacts.IndexOfByKey(Selected.Get()) + 1) % Contacts.Num()]);
}

void AUAVGameMode::RequestStrike()
{
	if (!UAV || GetPhase() == EMissionPhase::Debrief || GetPhase() == EMissionPhase::Briefing) return;
	const FString Blocker = UAV->Abilities->Blocker(Selected.Get());
	if (!Blocker.IsEmpty())
	{
		AddLog(FString::Printf(TEXT("STRIKE unavailable: %s"), *Blocker), Warn);
		UAVAudio::Play(this, TEXT("Denied"));
		return;
	}
	PendingTarget = Selected;
	UAVAudio::Play(this, TEXT("Alert"), 0.5f);
}

void AUAVGameMode::ConfirmEngagement()
{
	AReconEntity* Target = PendingTarget.Get();
	PendingTarget = nullptr;
	if (!UAV || !Target) return;

	if (!UAV->Abilities->Strike(Target))
	{
		UAVAudio::Play(this, TEXT("Denied"));
		return;
	}
	AddLog(FString::Printf(TEXT("System diving on %s."), *Target->GetCallsign()), Warn);
	AddLog(UAV->Flight->IsAirborne() ? TEXT("Next system launched from base.") : TEXT("That was the last system."), Warn);
}

void AUAVGameMode::CancelEngagement()
{
	if (!PendingTarget.IsValid()) return;
	PendingTarget = nullptr;
	AddLog(TEXT("Engagement cancelled."));
	UAVAudio::Play(this, TEXT("Click"));
}

void AUAVGameMode::AddLog(const FString& Text, const FLinearColor& Color)
{
	Log.Add({ Elapsed, Text, Color });
	if (Log.Num() > 50) Log.RemoveAt(0);
	UE_LOG(LogTemp, Display, TEXT("UAVLOG %6.1f %s"), Elapsed, *Text);
}

void AUAVGameMode::NotifySeen(AReconEntity* Entity)
{
	AddLog(FString::Printf(TEXT("%s %s in view."), *Entity->GetCallsign(), *Entity->GetDisplayName()));
	UAVAudio::Play(this, TEXT("Ping"), 0.5f);
	OnContactSeen(Entity);
}

void AUAVGameMode::NotifyNeutralized(AReconEntity* Entity)
{
	if (UAVRules::Info(Entity->GetEntityClass()).bHostile)
	{
		AddLog(FString::Printf(TEXT("%s down.%s"), *Entity->GetCallsign(), Entity->IsTarget() ? TEXT(" TARGET CONFIRMED.") : TEXT("")), Good);
		UAVAudio::Play(this, TEXT("Neutralized"));
	}
	else if (!Entity->IsPerson())
	{
		AddLog(FString::Printf(TEXT("%s disabled."), *Entity->GetCallsign()), Good);
		UAVAudio::Play(this, TEXT("Neutralized"));
	}
	else
	{
		AddLog(FString::Printf(TEXT("HOSTAGE HARMED: %s"), *Entity->GetCallsign()), Bad);
		UAVAudio::Play(this, TEXT("Alert"));
	}
	OnEntityNeutralized(Entity);
}

