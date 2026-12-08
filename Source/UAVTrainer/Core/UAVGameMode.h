// Mission director: owns the mission lifecycle, contacts, selection, engagement confirmation and the log.
// The UI and input talk to this class; it talks to the aircraft's components.
#pragma once

#include "GameFramework/GameModeBase.h"
#include "Core/UAVRules.h"
#include "UAVGameMode.generated.h"

class AOperatorCharacter;
class ASimPlayer;
class AReconEntity;
class ATerrainActor;
class AUAVPawn;

struct FLogLine
{
	float Time;
	FString Text;
	FLinearColor Color;
};

UCLASS()
class AUAVGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AUAVGameMode();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	// Mission lifecycle
	/** Builds a new map and roster and shows its briefing. */
	void Generate(int32 Seed);
	/** Leaves the start menu, with the player or the AI in charge. */
	void Start(bool bSimulate);
	/** Back to the start menu on a new map. */
	void ToMenu();
	/** -UAVStream: an endless simulation for an audience that cannot touch it. */
	static bool IsStream();
	bool IsSimulation() const { return bSimulation; }
	/** Leaves the menu, keeping whoever is in charge: a retry or a regenerated map. */
	void Accept();
	/** Drones destroyed and failures to get the target on this map. */
	int32 GetLosses() const { return Losses; }
	/** True once the losses have run out and a new map is on its way. */
	bool IsNewMapDue() const { return NewMapIn > 0.f; }
	/** Seconds before the debrief moves on by itself; zero when it waits for the player. */
	float GetDebriefLeft() const { return DebriefLeft; }
	/** True for a few seconds after the losses brought a new map. */
	bool IsNewMapNotice() const;
	void EndMission();
	EMissionPhase GetPhase() const;
	/** True from launch until the debrief; the ground war is frozen otherwise. */
	bool IsSortieActive() const;
	FMissionStats GetStats() const;

	// Flight orders
	/** Sends the system to a point, launching it if it is still on the ground. */
	void SetDestination(const FVector2D& Point, bool bAppend);
	void ReturnToBase();
	void SetPattern(EOrbitPattern Pattern);
	void AdjustRadius(double Delta);
	void CycleTimeRate();
	void AdjustHeight(double Delta);
	float GetTimeRate() const { return TimeRate; }

	// Contacts and engagement
	const TArray<TObjectPtr<AReconEntity>>& GetEntities() const { return Entities; }
	/** What the system camera sees now, plus the selected contact, in number order. */
	TArray<AReconEntity*> GetContacts() const;
	AReconEntity* GetSelected() const { return Selected.Get(); }
	void Select(AReconEntity* Entity);
	void SelectNext();
	/** Opens the confirmation step; nothing happens until ConfirmEngagement. */
	void RequestStrike();
	void ConfirmEngagement();
	void CancelEngagement();
	bool IsStrikePending() const { return PendingTarget.IsValid(); }

	// Presentation
	AUAVPawn* GetUAV() const { return UAV; }
	AOperatorCharacter* GetPlayer() const;

	/** The system to spawn; BP_UAVGameMode points it at BP_UAV. */
	UPROPERTY(EditDefaultsOnly, Category = "Mission") TSubclassOf<AUAVPawn> UAVClass;
	const TArray<FLogLine>& GetLog() const { return Log; }
	void AddLog(const FString& Text, const FLinearColor& Color = FLinearColor(0.6f, 0.8f, 0.8f));

	// Called by entities
	void NotifySeen(AReconEntity* Entity);
	void NotifyNeutralized(AReconEntity* Entity);
	void NotifyFire(AReconEntity* Shooter, bool bHit);
	/** A strike has landed. */
	void NotifyStrike(bool bAimedAtPerson);

	// Hooks for Blueprint scripting (BP_UAVGameMode)
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission") void OnContactSeen(AReconEntity* Entity);
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission") void OnEntityNeutralized(AReconEntity* Entity);
	UFUNCTION(BlueprintImplementableEvent, Category = "Mission") void OnMissionEnded(int32 Score, bool bSuccess);

private:
	void SpawnMissionEntities();
	void LoseSystem(const TCHAR* Reason);
	void AddLoss();

	UPROPERTY() TObjectPtr<ATerrainActor> Terrain;
	UPROPERTY() TObjectPtr<AUAVPawn> UAV;
	UPROPERTY() TObjectPtr<ASimPlayer> Sim;
	UPROPERTY() TArray<TObjectPtr<AReconEntity>> Entities;
	TWeakObjectPtr<AReconEntity> Selected;
	TWeakObjectPtr<AReconEntity> PendingTarget;
	TArray<FLogLine> Log;
	float Elapsed = 0.f;
	float TimeRate = 1.f;
	float LastFireWarning = -100.f;
	float TargetDownFor = 0.f;
	float NewMapIn = 0.f;
	float DebriefLeft = 0.f;
	double NoticeUntil = 0.0;
	int32 Losses = 0;
	bool bSimulation = false;
	bool bBriefing = true;
	bool bDebrief = false;
	bool bAnnouncedBattery = false;
};
