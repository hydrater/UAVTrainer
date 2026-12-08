// The strike: systems left, range checks and committing the airborne one to a dive.
#pragma once

#include "Components/ActorComponent.h"
#include "AbilityComponent.generated.h"

class AReconEntity;

UCLASS(ClassGroup = "UAV", meta = (BlueprintSpawnableComponent))
class UAbilityComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UAbilityComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Systems at the start: the one in the air plus the reserve at base. */
	static constexpr int32 MaxCharges = 10;

	void Rearm();
	/** The airborne system is gone without striking; the next one takes over if any is left. */
	void LoseSystem();
	int32 GetSystemsLost() const { return Lost; }
	int32 GetCharges() const { return Charges; }

	/** Units still active within Range of a point. */
	static TArray<AReconEntity*> Within(const UWorld* World, const FVector2D& Center, double Range);

	/** Why this target cannot be struck right now; empty when it can. */
	FString Blocker(const AReconEntity* Target) const;

	/** Every unit the blast would catch, bystanders included. */
	TArray<AReconEntity*> Affected(const AReconEntity* Target) const;

	/** Commits the airborne system. False when blocked. */
	bool Strike(AReconEntity* Target);

private:
	int32 Lost = 0;
	int32 Charges = MaxCharges;
	float Cooldown = 0.f;
};
