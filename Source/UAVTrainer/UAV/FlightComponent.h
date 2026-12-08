// Autonomous navigation: waypoints, orbit patterns, return to base and battery.
#pragma once

#include "Components/ActorComponent.h"
#include "Core/UAVTypes.h"
#include "FlightComponent.generated.h"

UENUM(BlueprintType)
enum class EFlightState : uint8 { Grounded, Transit, Orbit, Returning, Landed };

UCLASS(ClassGroup = "UAV", meta = (BlueprintSpawnableComponent))
class UFlightComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UFlightComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Parks the aircraft at the base with a full battery. */
	void ResetAtBase();

	/** True when this hit brings the airframe down. */
	bool TakeHit() { return ++Hits >= UAVConst::Airframe; }
	int32 GetHits() const { return Hits; }

	/** The next system launches from base toward the same orbit area. */
	void Relaunch();
	/** The last system is gone: nothing left to fly. */
	void Expend();

	/** Replaces the route, or appends a waypoint. The last point is the orbit centre. */
	UFUNCTION(BlueprintCallable, Category = "UAV") void SetDestination(const FVector2D& Point, bool bAppend);
	/** False when there is no destination. */
	UFUNCTION(BlueprintCallable, Category = "UAV") bool Launch();
	UFUNCTION(BlueprintCallable, Category = "UAV") void ReturnToBase();
	UFUNCTION(BlueprintCallable, Category = "UAV") void SetOrbit(EOrbitPattern NewPattern, double NewRadius);

	EFlightState GetState() const { return State; }
	bool IsAirborne() const { return State == EFlightState::Transit || State == EFlightState::Orbit || State == EFlightState::Returning; }
	bool HasDestination() const { return bHasDestination; }
	FVector2D GetOrbitCenter() const { return OrbitCenter; }
	EOrbitPattern GetPattern() const { return Pattern; }
	double GetOrbitRadius() const { return Radius; }
	float GetBattery() const { return Battery; }
	double GetSpeed() const { return Speed; }

	// Typical of a man-portable drone system: cruise about 110 km/h, 20 minutes aloft.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight") double CruiseSpeed = 3100.0;   // cm/s
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight") double TurnRate = 18.0;        // deg/s
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight") double ClimbRate = 800.0;      // cm/s
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight") float EnduranceSeconds = 1200.f;

	/** The operator's height setting above the ground at the orbit point. */
	void SetHeight(double NewHeight) { Height = FMath::Clamp(NewHeight, UAVConst::MinFlightHeight, UAVConst::MaxFlightHeight); }
	double GetHeight() const { return Height; }

	static constexpr double MinRadius = 15000.0, MaxRadius = 50000.0;

private:
	void FlyToward(const FVector2D& Target, float DeltaTime);

	EFlightState State = EFlightState::Grounded;
	TArray<FVector2D> Route;
	FVector2D OrbitCenter = FVector2D::ZeroVector;
	bool bHasDestination = false;
	EOrbitPattern Pattern = EOrbitPattern::Circle;
	double Radius = 25000.0;
	double Phase = 0.0;
	double Speed = 0.0;
	double Height = UAVConst::DefaultFlightHeight;
	float Battery = 1.f;
	int32 Hits = 0;
};
