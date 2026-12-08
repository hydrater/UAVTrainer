// Creates the HUD, maps keys to game mode orders and decides who has the mouse: the player's body or a screen.
#pragma once

#include "GameFramework/PlayerController.h"
#include "UAVPlayerController.generated.h"

class SUAVHud;

UCLASS()
class AUAVPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	AUAVPlayerController();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

	void ToggleController();
	TSharedPtr<SUAVHud> GetHud() const { return Hud; }

private:
	TSharedPtr<SUAVHud> Hud;
	bool bScreenHasMouse = false;
};
