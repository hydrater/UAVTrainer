// Pure game rules: weapons and what they spot, scoring, map maths.
// No world access, so everything here is covered by Tests/UAVTests.cpp.
#pragma once

#include "Core/UAVTypes.h"

struct FEntityInfo
{
	const TCHAR* Name;    // revealed only in the debrief
	const TCHAR* Listing; // all the controller ever says
	bool bHostile;
	double Speed;         // cm/s
};

struct FMissionStats
{
	int32 Targets = 0;
	int32 TargetsDown = 0;
	int32 OthersDown = 0;      // guards and vehicles other than the target
	int32 HostagesHarmed = 0;
	int32 SystemsLost = 0;   // shot down or out of battery
	int32 StrikesFlown = 0;
	float Seconds = 0.f;
	float BatteryLeft = 1.f;
};

/** How an armed unit fires on a system. Detection is straight-line distance in cm; zero means unarmed. */
struct FWeapon
{
	double Detection = 0.0;
	float Interval = 0.f;
	float HitChance = 0.f;
	bool bBurnsOut = false; // one hit kills
};

namespace UAVRules
{
	const FEntityInfo& Info(EEntityClass Class);
	inline bool IsHumanoid(EEntityClass Class) { return Class == EEntityClass::Guard || Class == EEntityClass::Hostage; }

	FWeapon Weapon(EEntityClass Class);
	/** Whether a unit facing Yaw notices a system at Drone: close enough, and inside its cone of sight.
	    The cone is judged by compass bearing, as a level one would never reach anything overhead. */
	bool Spots(const FWeapon& Weapon, const FVector& Unit, double Yaw, const FVector& Drone);

	int32 Score(const FMissionStats& Stats);
	const TCHAR* Grade(const FMissionStats& Stats);
	bool IsSuccess(const FMissionStats& Stats);

	/** Fictional GPS: the area of operations sits in open ocean. X = latitude, Y = longitude. */
	FVector2D ToLatLon(const FVector2D& World);
	FString FormatCoords(const FVector2D& World);

	/** Point on a orbit pattern. Phase is in radians and wraps at 2 pi. */
	FVector2D OrbitPoint(EOrbitPattern Pattern, const FVector2D& Center, double Radius, double Phase);

	/** Projects a world point into a camera image as 0..1 UV. False when behind the camera. */
	bool ProjectToFeed(const FTransform& Camera, double HFovDeg, double Aspect, const FVector& World, FVector2D& OutUV);
}
