// Everything on screen: the walking HUD, the handheld controller and the modal screens.
#pragma once

#include "Widgets/SCompoundWidget.h"

class AUAVGameMode;
class SScrollBox;
class SVerticalBox;
enum class EMissionPhase : uint8;

class SUAVHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SUAVHud) : _Mode(nullptr) {}
		SLATE_ARGUMENT(AUAVGameMode*, Mode)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& Geometry, const double Time, const float DeltaTime) override;

	void ToggleHelp() { bHelp = !bHelp; }
	/** The controller's screens: GPS map, full drone camera, target beside the live picture. */
	void SetScreen(int32 Index) { Screen = Index % 3; }
	void CycleScreen() { SetScreen(Screen + 1); }
	int32 GetScreen() const { return Screen; }
	bool IsHelpShown() const { return bHelp; }

private:
	bool IsControllerOpen() const;
	TSharedRef<SWidget> WalkingHud();
	TSharedRef<SWidget> ControllerScreen();
	TSharedRef<SWidget> StatusBar();
	TSharedRef<SWidget> FlightBar();
	TSharedRef<SWidget> ReconPanel();
	TSharedRef<SWidget> CameraScreen();
	TSharedRef<SWidget> TargetScreen();
	TSharedRef<SWidget> SensorButtons();
	TSharedRef<SWidget> StrikeButton();
	TSharedRef<SWidget> SelectionText();
	TSharedRef<SWidget> LogLines(int32 Count);
	TSharedRef<SWidget> TargetPhoto(float Size);
	TSharedRef<SWidget> BriefingScreen();
	TSharedRef<SWidget> ConfirmDialog();
	TSharedRef<SWidget> HelpScreen();
	void RebuildContacts(const TArray<class AReconEntity*>& Contacts);
	void RebuildDebrief();

	TWeakObjectPtr<AUAVGameMode> Mode;
	TSharedPtr<SScrollBox> ContactList;
	TSharedPtr<SVerticalBox> Debrief;
	TArray<TWeakObjectPtr<class AReconEntity>> Listed;
	EMissionPhase LastPhase;
	bool bHelp = false;
	int32 Screen = 0;
};
