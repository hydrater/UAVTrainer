#include "UAV/AbilityComponent.h"

#include "Core/UAVTypes.h"
#include "EngineUtils.h"
#include "Recon/ReconEntity.h"
#include "UAV/FlightComponent.h"
#include "UAV/StrikeDive.h"

UAbilityComponent::UAbilityComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UAbilityComponent::LoseSystem()
{
	Charges = FMath::Max(Charges - 1, 0);
	++Lost;
	UFlightComponent* Flight = GetOwner()->FindComponentByClass<UFlightComponent>();
	if (Charges > 0) Flight->Relaunch();
	else Flight->Expend();
}

void UAbilityComponent::Rearm()
{
	Lost = 0;
	Charges = MaxCharges;
	Cooldown = 0.f;
}

void UAbilityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Cooldown = FMath::Max(0.f, Cooldown - DeltaTime);
}

FString UAbilityComponent::Blocker(const AReconEntity* Target) const
{
	const UFlightComponent* Flight = GetOwner()->FindComponentByClass<UFlightComponent>();
	if (!Target) return TEXT("No contact selected");
	if (!Flight || !Flight->IsAirborne()) return TEXT("Aircraft is not airborne");
	if (!Target->IsSeen()) return TEXT("Contact not detected");
	if (Target->IsNeutralized()) return TEXT("Already neutralized");
	if (AStrikeDive::IsInbound(GetWorld(), Target)) return TEXT("A system is already diving on it");
	if (Charges <= 0) return TEXT("No systems left");
	if (Cooldown > 0.f) return TEXT("Next system not ready");
	if (FVector2D::Distance(FVector2D(GetOwner()->GetActorLocation()), Target->GetPos()) > UAVConst::EngageRange) return TEXT("Out of range (700 m)");
	return FString();
}

TArray<AReconEntity*> UAbilityComponent::Affected(const AReconEntity* Target) const
{
	if (!Target) return {};
	return Within(GetWorld(), Target->GetPos(), UAVConst::StrikeRadius);
}

TArray<AReconEntity*> UAbilityComponent::Within(const UWorld* World, const FVector2D& Center, double Range)
{
	TArray<AReconEntity*> Result;
	for (TActorIterator<AReconEntity> It(World); It; ++It)
	{
		if (!It->IsNeutralized() && FVector2D::Distance(It->GetPos(), Center) <= Range) Result.Add(*It);
	}
	return Result;
}

bool UAbilityComponent::Strike(AReconEntity* Target)
{
	if (!Blocker(Target).IsEmpty()) return false;
	--Charges;
	Cooldown = 3.f;
	// This aircraft becomes the dive; the effect happens on impact. The next one takes over at base.
	UFlightComponent* Flight = GetOwner()->FindComponentByClass<UFlightComponent>();
	if (AStrikeDive* Dive = GetWorld()->SpawnActor<AStrikeDive>(GetOwner()->GetActorLocation(), GetOwner()->GetActorRotation()))
	{
		Dive->Launch(Target);
	}
	if (Charges > 0) Flight->Relaunch();
	else Flight->Expend();
	return true;
}
