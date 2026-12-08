// The player: a person on the ground who walks the map and carries the system's controller.
#pragma once

#include "GameFramework/Character.h"
#include "OperatorCharacter.generated.h"

class UCameraComponent;
class UControllerComponent;

UCLASS()
class AOperatorCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	AOperatorCharacter();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Puts the player on the ground at a point, facing a heading. */
	void PlaceAt(const FVector2D& Point, double Yaw);
	/** Height of whatever the player is standing over. */
	double GroundBelow() const;

	UPROPERTY(VisibleAnywhere, Category = "Operator") TObjectPtr<UCameraComponent> Eyes;
	UPROPERTY(VisibleAnywhere, Category = "Operator") TObjectPtr<UControllerComponent> Device;

private:
	/** The handheld controller seen at the hip while it is stowed. */
	UPROPERTY() TObjectPtr<USceneComponent> Handset;
};
