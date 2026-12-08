// The one mission, generated from a seed: where the towns are, who is on the map, what everyone
// looks like and which guard is the target. Pure data, so the tests can check any seed.
#pragma once

#include "Core/UAVTypes.h"

struct FSpawn
{
	EEntityClass Class;
	FFace Face; // humanoids only
	bool bTarget = false;
};

namespace UAVMap
{
	/** Rebuilds the town sites for this seed. Terrain and towns must be rebuilt afterwards. */
	void Generate(int32 Seed);
	int32 Seed();
	const TArray<FVector2D>& Towns();
	TArray<FSpawn> Roster(int32 Seed);
}
