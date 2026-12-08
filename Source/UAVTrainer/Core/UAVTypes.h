// Shared enums and constants. World units are Unreal centimetres: +X is north, +Y is east.
#pragma once

#include "CoreMinimal.h"
#include "UAVTypes.generated.h"

/** Guards (the target is one of them) and hostages are humanoids; the rest are vehicles. */
UENUM(BlueprintType)
enum class EEntityClass : uint8 { Guard, Hostage, Tank, Jammer, Microwave, Car };

/** A face, as an assortment of features. The target is known only by this. */
struct FFace
{
	static constexpr int32 Hats = 6, HatColours = 4, FacialHair = 4, Eyewear = 4, Skins = 3;
	uint8 Hat = 0;       // none, cap, beanie, helmet, headscarf, wide brim
	uint8 HatColour = 0; // red, white, yellow, blue
	uint8 Hair = 0;      // none, moustache, full beard, goatee
	uint8 Eyes = 0;      // none, glasses, sunglasses, eye patch
	uint8 Skin = 0;

	/** Number of features that look different. A bare head has no hat colour. */
	int32 Differences(const FFace& O) const
	{
		return (Hat != O.Hat) + (Hat && O.Hat && HatColour != O.HatColour) + (Hair != O.Hair) + (Eyes != O.Eyes) + (Skin != O.Skin);
	}
};

UENUM(BlueprintType)
enum class EOrbitPattern : uint8 { Circle, FigureEight, Racetrack };

UENUM(BlueprintType)
enum class EMissionPhase : uint8 { Briefing, Planning, Transit, OnStation, Returning, Debrief };

namespace UAVConst
{
	/** The map is a square of side 2 * WorldHalf (4 km). */
	constexpr double WorldHalf = 200000.0;
	/** Height the operator may set, above the ground at the orbit point. The default is out of every weapon's reach. */
	constexpr double MinFlightHeight = 4000.0, DefaultFlightHeight = 20000.0, MaxFlightHeight = 50000.0, HeightStep = 2000.0;
	constexpr double StrikeRadius = 1200.0;
	constexpr double EngageRange = 70000.0;
	inline const FVector2D BasePos(-150000.0, -150000.0);
	/** Hits that bring a system down. */
	constexpr int32 Airframe = 3;
	/** Failures allowed on one map before a new one is generated. */
	constexpr int32 MaxLosses = 5;
	/** Degrees either side of its facing that an armed unit can see. */
	constexpr double SightHalfAngle = 45.0;
	/** Shrinks the airframe model to a man-portable system: about 1.3 m long, 1.7 m span. */
	constexpr double AirframeScale = 0.23;
}
