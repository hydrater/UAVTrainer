// Town layout as pure data: abandoned multi-storey buildings plus the walking graph people follow
// through them. The terrain renders the pieces, and Tests/UAVTests.cpp checks that no path crosses one.
#pragma once

#include "CoreMinimal.h"

enum class EPiece : uint8 { Concrete, Brick, Slab, Frame, Stair, Rubble, Count };

/** An axis-aligned block. Z is measured from the town's ground. */
struct FPiece
{
	FVector Center, Half;
	EPiece Type;
};

struct FHouse
{
	FVector2D Center, Half;
	/** Floors above the ground floor. */
	int32 Storeys;
};

struct FNavNode
{
	FVector2D Pos;
	/** Height of the floor under the node, from the ground floor. */
	double Z;
	TArray<int32> Links;
	bool bIndoors;
};

struct FTown
{
	FVector2D Center;
	TArray<FHouse> Houses;
	TArray<FPiece> Pieces;
	TArray<FNavNode> Nodes;
};

namespace UAVTown
{
	constexpr double Pitch = 3600.0;              // street spacing
	constexpr double HalfExtent = 1.5 * Pitch;    // town footprint
	constexpr double StoreyHeight = 420.0;

	/** One per UAVMap::Towns(), in order. */
	const TArray<FTown>& All();
	/** Forget the layout after UAVMap::Generate. */
	void Reset();
	bool IsInTown(const FVector2D& P, double Margin = 0.0);
	/** True when a floor overhead hides someone standing at this height from the day camera. */
	bool IsCovered(const FVector2D& P, double FloorZ);
}
