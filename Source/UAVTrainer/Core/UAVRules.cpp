#include "Core/UAVRules.h"

namespace UAVRules
{
const FEntityInfo& Info(EEntityClass Class)
{
	// Order matches EEntityClass. All units and factions are fictional.
	static const FEntityInfo Table[] = {
		{ TEXT("VORN Guard"), TEXT("HUMANOID"), true, 160 },
		{ TEXT("Hostage"), TEXT("HUMANOID"), false, 0 },
		{ TEXT("BTX Tank"), TEXT("VEHICLE"), true, 420 },
		{ TEXT("'Hush' Jammer Truck"), TEXT("VEHICLE"), true, 0 },
		{ TEXT("'Sunburn' Microwave Truck"), TEXT("VEHICLE"), true, 0 },
		{ TEXT("Civilian Car"), TEXT("VEHICLE"), false, 0 },
	};
	return Table[static_cast<int32>(Class)];
}

FWeapon Weapon(EEntityClass Class)
{
	switch (Class)
	{
	case EEntityClass::Guard: return { 12000.0, 2.f, 0.2f };
	case EEntityClass::Tank: return { 14000.0, 2.5f, 0.35f };
	case EEntityClass::Jammer: return { 12000.0, 2.5f, 0.35f };
	case EEntityClass::Microwave: return { 16000.0, 2.f, 1.f, true };
	default: return {};
	}
}

bool Spots(const FWeapon& Weapon, const FVector& Unit, double Yaw, const FVector& Drone)
{
	const FVector To = Drone - Unit;
	if (Weapon.Detection <= 0.0 || To.Size() > Weapon.Detection) return false;
	const double Bearing = FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X));
	return FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, Bearing)) <= UAVConst::SightHalfAngle;
}

bool IsSuccess(const FMissionStats& S)
{
	return S.Targets > 0 && S.TargetsDown >= S.Targets && S.HostagesHarmed == 0;
}

int32 Score(const FMissionStats& S)
{
	int32 Total = S.TargetsDown * 3000 + S.OthersDown * 100;
	if (IsSuccess(S)) Total += 1000 + FMath::RoundToInt32(S.BatteryLeft * 500.f);
	Total -= S.HostagesHarmed * 1000 + S.SystemsLost * 200;
	return FMath::Max(Total, 0);
}

const TCHAR* Grade(const FMissionStats& S)
{
	if (IsSuccess(S)) return S.SystemsLost == 0 && S.StrikesFlown <= 1 ? TEXT("S") : TEXT("A");
	return S.HostagesHarmed > 0 ? TEXT("F") : TEXT("C");
}

FVector2D ToLatLon(const FVector2D& World)
{
	constexpr double CmPerDegree = 11132000.0;
	constexpr double OriginLat = -23.5, OriginLon = -140.0;
	return FVector2D(OriginLat + World.X / CmPerDegree,
		OriginLon + World.Y / (CmPerDegree * FMath::Cos(FMath::DegreesToRadians(OriginLat))));
}

FString FormatCoords(const FVector2D& World)
{
	const FVector2D LL = ToLatLon(World);
	return FString::Printf(TEXT("%.5f%s %.5f%s"), FMath::Abs(LL.X), LL.X < 0 ? TEXT("S") : TEXT("N"),
		FMath::Abs(LL.Y), LL.Y < 0 ? TEXT("W") : TEXT("E"));
}

FVector2D OrbitPoint(EOrbitPattern Pattern, const FVector2D& Center, double Radius, double Phase)
{
	const double T = FMath::Fmod(FMath::Fmod(Phase, UE_DOUBLE_TWO_PI) + UE_DOUBLE_TWO_PI, UE_DOUBLE_TWO_PI);
	switch (Pattern)
	{
	case EOrbitPattern::FigureEight:
		return Center + FVector2D(Radius * FMath::Sin(T) * FMath::Cos(T), Radius * FMath::Sin(T));
	case EOrbitPattern::Racetrack:
	{
		// Two straights running east-west joined by semicircles, parameterised by arc length.
		const double Turn = Radius * 0.55, Leg = Radius;
		const double Total = 2 * Leg + UE_DOUBLE_TWO_PI * Turn;
		double D = T / UE_DOUBLE_TWO_PI * Total;
		if (D < Leg) return Center + FVector2D(Turn, -Leg / 2 + D);
		D -= Leg;
		if (D < UE_DOUBLE_PI * Turn) return Center + FVector2D(Turn * FMath::Cos(D / Turn), Leg / 2 + Turn * FMath::Sin(D / Turn));
		D -= UE_DOUBLE_PI * Turn;
		if (D < Leg) return Center + FVector2D(-Turn, Leg / 2 - D);
		D -= Leg;
		return Center + FVector2D(-Turn * FMath::Cos(D / Turn), -Leg / 2 - Turn * FMath::Sin(D / Turn));
	}
	default:
		return Center + FVector2D(Radius * FMath::Cos(T), Radius * FMath::Sin(T));
	}
}

bool ProjectToFeed(const FTransform& Camera, double HFovDeg, double Aspect, const FVector& World, FVector2D& OutUV)
{
	const FVector Local = Camera.InverseTransformPositionNoScale(World);
	if (Local.X <= 1.0) return false;
	const double HalfWidth = Local.X * FMath::Tan(FMath::DegreesToRadians(HFovDeg) * 0.5);
	OutUV.X = 0.5 + Local.Y / (2.0 * HalfWidth);
	OutUV.Y = 0.5 - Local.Z / (2.0 * HalfWidth / Aspect);
	return true;
}
}
