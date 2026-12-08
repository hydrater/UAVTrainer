#include "UAV/FlightComponent.h"

#include "Core/UAVRules.h"
#include "GameFramework/Actor.h"
#include "World/TerrainActor.h"

namespace
{
	constexpr double Lookahead = 9000.0;
	constexpr double WaypointRadius = 15000.0;
}

UFlightComponent::UFlightComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UFlightComponent::ResetAtBase()
{
	State = EFlightState::Grounded;
	Route.Reset();
	bHasDestination = false;
	Battery = 1.f;
	Hits = 0;
	Speed = 0.0;
	GetOwner()->SetActorHiddenInGame(false);
	GetOwner()->SetActorLocationAndRotation(
		FVector(UAVConst::BasePos, ATerrainActor::Height(UAVConst::BasePos) + 110.0), FRotator(0, 45, 0));
}

void UFlightComponent::Relaunch()
{
	const FVector2D Center = OrbitCenter;
	ResetAtBase();
	SetDestination(Center, false);
	Launch();
}

void UFlightComponent::Expend()
{
	State = EFlightState::Landed;
	Route.Reset();
	Speed = 0.0;
	GetOwner()->SetActorHiddenInGame(true);
}

void UFlightComponent::SetDestination(const FVector2D& Point, bool bAppend)
{
	const double Limit = UAVConst::WorldHalf * 0.97;
	const FVector2D P(FMath::Clamp(Point.X, -Limit, Limit), FMath::Clamp(Point.Y, -Limit, Limit));
	if (!bAppend) Route.Reset();
	else if (Route.IsEmpty() && State == EFlightState::Orbit) Route.Add(OrbitCenter);
	Route.Add(P);
	OrbitCenter = P;
	bHasDestination = true;
	if (IsAirborne()) State = EFlightState::Transit;
}

bool UFlightComponent::Launch()
{
	if (State != EFlightState::Grounded || !bHasDestination) return false;
	State = EFlightState::Transit;
	return true;
}

void UFlightComponent::ReturnToBase()
{
	if (!IsAirborne()) return;
	Route = { UAVConst::BasePos };
	State = EFlightState::Returning;
}

void UFlightComponent::SetOrbit(EOrbitPattern NewPattern, double NewRadius)
{
	Pattern = NewPattern;
	Radius = FMath::Clamp(NewRadius, MinRadius, MaxRadius);
}

void UFlightComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsAirborne()) return;

	Battery = FMath::Max(0.f, Battery - DeltaTime / EnduranceSeconds);
	Speed = FMath::FInterpTo(Speed, CruiseSpeed, static_cast<double>(DeltaTime), 0.8);
	const FVector2D Here(GetOwner()->GetActorLocation());

	if (State == EFlightState::Orbit)
	{
		// Chase a point that slides along the pattern; skip ahead until it is a lookahead away.
		FVector2D Carrot = UAVRules::OrbitPoint(Pattern, OrbitCenter, Radius, Phase);
		for (int32 i = 0; i < 64 && FVector2D::Distance(Here, Carrot) < Lookahead; ++i)
		{
			Phase += 0.05;
			Carrot = UAVRules::OrbitPoint(Pattern, OrbitCenter, Radius, Phase);
		}
		FlyToward(Carrot, DeltaTime);
		return;
	}

	if (Route.IsEmpty()) return;
	const double Remaining = FVector2D::Distance(Here, Route[0]);
	FlyToward(Route[0], DeltaTime);
	if (State == EFlightState::Returning)
	{
		if (Remaining < 6000.0)
		{
			State = EFlightState::Landed;
			Speed = 0.0;
			Route.Reset();
		}
	}
	else if (Route.Num() > 1)
	{
		if (Remaining < WaypointRadius) Route.RemoveAt(0);
	}
	else if (Remaining < Radius + Lookahead)
	{
		Route.Reset();
		State = EFlightState::Orbit;
		Phase = FMath::Atan2(Here.Y - OrbitCenter.Y, Here.X - OrbitCenter.X);
	}
}

void UFlightComponent::FlyToward(const FVector2D& Target, float DeltaTime)
{
	AActor* Owner = GetOwner();
	const FVector Location = Owner->GetActorLocation();
	const FVector2D To = Target - FVector2D(Location);
	const double Yaw = Owner->GetActorRotation().Yaw;
	const double Error = FMath::FindDeltaAngleDegrees(Yaw, FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)));
	// Turn harder when the target is close, so the aircraft cannot orbit a waypoint forever.
	const double Rate = To.Size() < 20000.0 ? TurnRate * 2.0 : TurnRate;
	const double NewYaw = Yaw + FMath::Clamp(Error, -Rate * DeltaTime, Rate * DeltaTime);
	const double Bank = FMath::Clamp(Error, -30.0, 30.0);
	const FRotator Rotation(0.0, NewYaw, FMath::FInterpTo(Owner->GetActorRotation().Roll, Bank, static_cast<double>(DeltaTime), 2.0));

	FVector Next = Location + FRotator(0, NewYaw, 0).Vector() * Speed * DeltaTime;
	// Level above the ground at the orbit point, climbing early for any hill in the way.
	double Altitude = ATerrainActor::Height(OrbitCenter) + Height;
	if (State == EFlightState::Returning) // descend on the way home
	{
		const double Low = ATerrainActor::Height(UAVConst::BasePos) + 3000.0;
		Altitude = FMath::Lerp(Low, Altitude, FMath::Clamp(To.Size() / 60000.0, 0.0, 1.0));
	}
	const FVector2D Ahead = FVector2D(Next) + FVector2D(FRotator(0, NewYaw, 0).Vector()) * 25000.0;
	const double Ground = ATerrainActor::Height(FVector2D(Next));
	const double Clear = FMath::Max(Ground, ATerrainActor::Height(Ahead)) + 3000.0;
	const bool bHill = State != EFlightState::Returning && Location.Z < Clear;
	Next.Z = FMath::FInterpConstantTo(Location.Z, bHill ? FMath::Max(Altitude, Clear) : Altitude, static_cast<double>(DeltaTime),
		bHill ? ClimbRate * 3.0 : ClimbRate);
	// Never into a hillside, once clear of the launch rail.
	if (FVector2D::Distance(FVector2D(Next), UAVConst::BasePos) > 15000.0) Next.Z = FMath::Max(Next.Z, Ground + 1000.0);
	Owner->SetActorLocationAndRotation(Next, Rotation);
}
