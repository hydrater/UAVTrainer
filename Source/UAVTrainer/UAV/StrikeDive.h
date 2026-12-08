// The system's terminal phase: the aircraft the player was flying closes on the target,
// dives and detonates.
#pragma once

#include "GameFramework/Actor.h"
#include "Core/UAVTypes.h"
#include "StrikeDive.generated.h"

class AReconEntity;
class UParticleFXComponent;

UCLASS()
class AStrikeDive : public AActor
{
	GENERATED_BODY()
public:
	AStrikeDive();
	virtual void Tick(float DeltaTime) override;

	void Launch(AReconEntity* InTarget);

	bool IsFlying() const { return !bSpent; }
	FVector GetAimPoint() const { return Aim; }

	static bool IsInbound(const UWorld* World, const AReconEntity* Target);
	/** A system still diving, for the strike camera; null when there is none. */
	static AStrikeDive* FindFlying(const UWorld* World);

private:
	void Detonate();

	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY() TObjectPtr<UParticleFXComponent> FX;
	TWeakObjectPtr<AReconEntity> Target;
	FVector Aim = FVector::ZeroVector;
	bool bDiving = false;
	bool bAimedAtPerson = false;
	bool bSpent = false;
};
