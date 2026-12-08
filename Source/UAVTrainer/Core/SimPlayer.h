// The AI that plays the mission, for simulation mode and for the end-to-end test.
// It searches through the drone camera, looking at one person at a time up close. It does not try to
// recognise faces: it is allowed to know which person is the target, and passes over everyone else.
//
// In simulation mode it gives the game its orders directly, so it never touches the real mouse.
// With -UAVDemo it plays the way a person does, through key presses and clicks sent to Slate,
// and takes screenshots. -UAVDemoSeed=N picks the map; results go to the log (UAVDEMO).
#pragma once

#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "SimPlayer.generated.h"

class AReconEntity;
class AUAVGameMode;

UCLASS()
class ASimPlayer : public AActor
{
	GENERATED_BODY()
public:
	ASimPlayer();
	virtual void Tick(float DeltaTime) override;

	/** The end-to-end test: real input and screenshots. */
	bool bTest = false;

private:
	void Play(AUAVGameMode& Mode);
	/** Forgets everything about the previous map or attempt. */
	void Forget(bool bNewMap);
	void Shot(const TCHAR* Name);
	/** A key press when testing, otherwise the order it stands for. */
	void Do(const FKey& Which, TFunctionRef<void()> Order);
	void Select(AUAVGameMode& Mode, AReconEntity& Contact);
	/** Brings the controller to the map (0), camera (1) or target (2) screen. False while still changing. */
	bool ShowScreen(int32 Screen);
	bool SetZoom(AUAVGameMode& Mode, int32 Zoom);
	/** Taps the controller's map over a point, or orders the system there. */
	void SendTo(AUAVGameMode& Mode, const FVector2D& Point);

	TSet<int32> Rejected;              // contact numbers already looked at
	TMap<int32, double> NoSight;       // contacts given up on for now, and when
	TSet<FString> Taken;
	TWeakObjectPtr<AReconEntity> Checking;
	TWeakObjectPtr<AReconEntity> Match;
	FVector Walked = FVector::ZeroVector;
	double Started = 0.0;
	double NextAction = 0.0;
	double WalkUntil = 0.0;
	double SelectedAt = 0.0;
	double LastNews = 0.0;             // when there was last someone to check
	int32 Seed = 0;
	int32 Town = 0;
	bool bPlaying = false;
	bool bMoveOn = false;              // this town is exhausted
	bool bDebriefShown = false;
};
