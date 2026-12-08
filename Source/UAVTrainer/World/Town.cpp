#include "World/Town.h"

#include "Core/Missions.h"

namespace
{
	constexpr double DoorHalf = 170.0;
	constexpr double WallHalf = 20.0;
	constexpr double SlabHalf = 15.0;
	constexpr double WallTop = UAVTown::StoreyHeight - SlabHalf; // underside of the floor above

	int32 AddNode(FTown& Town, const FVector2D& Pos, double Z = 0.0, bool bIndoors = false)
	{
		return Town.Nodes.Add({ Pos, Z, {}, bIndoors });
	}

	void Link(FTown& Town, int32 A, int32 B)
	{
		Town.Nodes[A].Links.Add(B);
		Town.Nodes[B].Links.Add(A);
	}

	/** Part of a wall: From..To along one axis, Bottom..Top above the floor at Z. */
	void Block(FTown& Town, EPiece Type, bool bAlongY, double Fixed, double From, double To, double Z, double Bottom, double Top)
	{
		const double Mid = (From + To) / 2, Half = (To - From) / 2;
		Town.Pieces.Add({
			FVector(bAlongY ? Fixed : Mid, bAlongY ? Mid : Fixed, Z + SlabHalf + (Bottom + Top) / 2),
			FVector(bAlongY ? WallHalf : Half, bAlongY ? Half : WallHalf, (Top - Bottom) / 2), Type });
	}

	/** One bay of an outer wall in a random state of ruin. Damage rises from 0 (ground) to 2 (top). */
	void Bay(FTown& Town, FRandomStream& Rand, EPiece Type, bool bAlongY, double Fixed, double From, double To, double Z, int32 Damage)
	{
		// Cumulative chances of: whole wall, window opening, half wall, jagged remains. The rest is gone.
		static const float Odds[3][4] = { { 0.3f, 0.7f, 0.85f, 0.95f }, { 0.12f, 0.45f, 0.72f, 0.9f }, { 0.f, 0.1f, 0.5f, 0.85f } };
		const float Roll = Rand.FRand();
		const double Top = WallTop - SlabHalf;
		if (Roll < Odds[Damage][0])
		{
			Block(Town, Type, bAlongY, Fixed, From, To, Z, 0, Top);
		}
		else if (Roll < Odds[Damage][1])
		{
			const double Jamb = (To - From) * 0.2;
			Block(Town, Type, bAlongY, Fixed, From, To, Z, 0, 130);
			Block(Town, Type, bAlongY, Fixed, From, From + Jamb, Z, 130, 300);
			Block(Town, Type, bAlongY, Fixed, To - Jamb, To, Z, 130, 300);
			Block(Town, Type, bAlongY, Fixed, From, To, Z, 300, Top);
		}
		else if (Roll < Odds[Damage][2])
		{
			Block(Town, Type, bAlongY, Fixed, From, To, Z, 0, Rand.FRandRange(120.0, 200.0));
		}
		else if (Roll < Odds[Damage][3])
		{
			const double Step = (To - From) / 3;
			for (int32 i = 0; i < 3; ++i)
			{
				Block(Town, Type, bAlongY, Fixed, From + i * Step, From + (i + 1) * Step, Z, 0, Rand.FRandRange(40.0, 330.0));
			}
		}
	}

	/**
	 * A gutted building on a 2 (north-south) x 3 (east-west) grid of floor cells. Stairs alternate between
	 * the two rows, so each upper floor has a fixed connected core and a random remainder.
	 */
	void Building(FTown& Town, FRandomStream& Rand, const FVector2D& C, const FVector2D& H, int32 Storeys, int32 SouthStep, int32 NorthStep)
	{
		const double CellY = H.Y / 1.5; // width of a cell east-west; H.X is its depth north-south
		const auto CellAt = [&](int32 i, int32 j) { return C + FVector2D((i - 0.5) * H.X, (j - 1) * CellY); };
		const EPiece Skin = Rand.FRand() < 0.5f ? EPiece::Brick : EPiece::Concrete;

		// Ground floor: doors front and back, a broken divider with a doorway between two rooms.
		const double Inner = C.Y + H.Y * 0.45;
		Block(Town, EPiece::Concrete, true, C.X, C.Y - H.Y, Inner - DoorHalf, 0, 0, Rand.FRandRange(150.0, 260.0));
		Block(Town, EPiece::Concrete, true, C.X, Inner + DoorHalf, C.Y + H.Y, 0, 0, Rand.FRandRange(150.0, 390.0));
		const int32 South = AddNode(Town, CellAt(0, 1), 0, true);
		const int32 North = AddNode(Town, CellAt(1, 1), 0, true);
		const int32 ThroughS = AddNode(Town, FVector2D(C.X - 200.0, Inner), 0, true);
		const int32 ThroughN = AddNode(Town, FVector2D(C.X + 200.0, Inner), 0, true);
		const int32 StairFoot = AddNode(Town, CellAt(0, 0), 0, true);
		Link(Town, SouthStep, South);
		Link(Town, South, ThroughS);
		Link(Town, ThroughS, ThroughN);
		Link(Town, ThroughN, North);
		Link(Town, North, NorthStep);
		Link(Town, South, StairFoot);
		Link(Town, North, AddNode(Town, CellAt(1, 0), 0, true));

		int32 Foot = StairFoot;
		for (int32 Level = 1; Level <= Storeys; ++Level)
		{
			const double Z = Level * UAVTown::StoreyHeight;
			const int32 Row = (Level - 1) % 2, Other = 1 - Row;
			int32 Nodes[2][3];
			for (auto& Cells : Nodes)
				for (int32& Node : Cells) Node = INDEX_NONE;
			const auto Floor = [&](int32 i, int32 j)
			{
				const FVector2D P = CellAt(i, j);
				Town.Pieces.Add({ FVector(P, Z), FVector(H.X / 2, CellY / 2, SlabHalf), EPiece::Slab });
				Nodes[i][j] = AddNode(Town, P, Z, true);
				// Debris and snapped partition stubs, kept to the quarters of the cell so paths stay clear.
				for (int32 k = 0; k < 6; ++k)
				{
					const FVector2D Quarter((k % 2 ? 1 : -1) * H.X * Rand.FRandRange(0.2, 0.4), (k % 4 < 2 ? 1 : -1) * CellY * Rand.FRandRange(0.2, 0.4));
					const FVector Size(Rand.FRandRange(15.0, 70.0), Rand.FRandRange(15.0, 70.0), Rand.FRandRange(6.0, 30.0));
					Town.Pieces.Add({ FVector(P + Quarter, Z + SlabHalf + Size.Z), Size, k < 5 ? EPiece::Rubble : EPiece::Stair });
				}
			};
			// The cell (Row, 0) stays open: it is the stairwell the flight below rises through.
			Floor(Row, 1);
			Floor(Other, 1);
			Floor(Other, 0);
			Link(Town, Nodes[Row][1], Nodes[Other][1]);
			Link(Town, Nodes[Other][1], Nodes[Other][0]);
			for (int32 i = 0; i < 2; ++i)
			{
				if (Rand.FRand() < 0.4f)
				{
					Floor(i, 2);
					Link(Town, Nodes[i][1], Nodes[i][2]);
				}
			}
			if (Nodes[0][2] != INDEX_NONE && Nodes[1][2] != INDEX_NONE)
			{
				Block(Town, EPiece::Concrete, true, C.X, C.Y + CellY / 2, C.Y + H.Y, Z, 0, Rand.FRandRange(110.0, 200.0));
			}
			// Half wall guarding the stairwell.
			Block(Town, EPiece::Concrete, true, C.X, C.Y - H.Y, C.Y - CellY / 2, Z, 0, 120);

			const int32 Landing = Nodes[Row][1];
			Link(Town, Foot, Landing);
			const FVector2D From = Town.Nodes[Foot].Pos, To = Town.Nodes[Landing].Pos;
			constexpr int32 Steps = 10;
			for (int32 i = 0; i < Steps; ++i)
			{
				const FVector2D P = FMath::Lerp(From, To, (i + 0.5) / Steps);
				const double Rise = Z - UAVTown::StoreyHeight + SlabHalf + (i + 0.5) / Steps * UAVTown::StoreyHeight;
				Town.Pieces.Add({ FVector(P, Rise - 18), FVector(110, (To.Y - From.Y) / Steps / 2, 18), EPiece::Stair });
			}
			Foot = Nodes[Other][0];
		}

		// Outer walls storey by storey; the top one is a ragged parapet.
		for (int32 Level = 0; Level <= Storeys; ++Level)
		{
			const double Z = Level * UAVTown::StoreyHeight;
			const int32 Damage = Level == Storeys ? 2 : (Level == 0 ? 0 : 1);
			for (const double Side : { -1.0, 1.0 })
			{
				const double X = C.X + Side * H.X;
				for (int32 j = 0; j < 3; ++j)
				{
					const double From = C.Y - H.Y + j * CellY, To = From + CellY;
					if (Level == 0 && j == 1) // the doorway
					{
						Block(Town, Skin, true, X, From, C.Y - DoorHalf, Z, 0, WallTop - SlabHalf);
						Block(Town, Skin, true, X, C.Y + DoorHalf, To, Z, 0, WallTop - SlabHalf);
					}
					else Bay(Town, Rand, Skin, true, X, From, To, Z, Damage);
				}
				for (int32 i = 0; i < 2; ++i)
				{
					Bay(Town, Rand, Skin, false, C.Y + Side * H.Y, C.X + (i - 1) * H.X, C.X + i * H.X, Z, Damage);
				}
			}
			// Bare concrete columns, snapped off at the top.
			for (int32 i = -1; i <= 1; ++i)
			{
				for (const double Y : { -H.Y, -CellY / 2, CellY / 2, H.Y })
				{
					if (i == 0 && FMath::Abs(Y) < H.Y) continue;
					const double Tall = Level == Storeys ? Rand.FRandRange(80.0, 420.0) : UAVTown::StoreyHeight;
					Town.Pieces.Add({ FVector(C + FVector2D(i * H.X, Y), Z + Tall / 2), FVector(35, 35, Tall / 2), EPiece::Frame });
				}
			}
		}

		// Fallen masonry around the foot of the walls, clear of both doorways.
		for (int32 i = 0; i < 40; ++i)
		{
			const FVector2D P = C + FVector2D(Rand.FRandRange(-H.X - 330.0, H.X + 330.0), Rand.FRandRange(-H.Y - 330.0, H.Y + 330.0));
			const bool bInside = FMath::Abs(P.X - C.X) < H.X + 40 && FMath::Abs(P.Y - C.Y) < H.Y + 40;
			if (bInside || FMath::Abs(P.Y - C.Y) < 300.0) continue;
			const FVector Size(Rand.FRandRange(20.0, 90.0), Rand.FRandRange(20.0, 90.0), Rand.FRandRange(10.0, 55.0));
			Town.Pieces.Add({ FVector(P, Size.Z * 0.7), Size, EPiece::Rubble });
		}
		Town.Houses.Add({ C, H, Storeys });
	}

	FTown Build(const FVector2D& Center, int32 Seed)
	{
		using UAVTown::Pitch;
		FTown Town;
		Town.Center = Center;
		FRandomStream Rand(Seed);

		// 4 x 4 street intersections around a 3 x 3 block of lots; the middle lot is a plaza.
		int32 Street[4][4];
		for (int32 i = 0; i < 4; ++i)
			for (int32 j = 0; j < 4; ++j)
				Street[i][j] = AddNode(Town, Center + FVector2D((i - 1.5) * Pitch, (j - 1.5) * Pitch));

		// Doorstep nodes on the east-west streets (constant X), shared by the buildings on both sides.
		int32 Step[4][3];
		for (auto& Row : Step)
			for (int32& Node : Row) Node = INDEX_NONE;
		auto Doorstep = [&](int32 i, int32 b)
		{
			if (Step[i][b] == INDEX_NONE) Step[i][b] = AddNode(Town, Center + FVector2D((i - 1.5) * Pitch, (b - 1) * Pitch));
			return Step[i][b];
		};

		for (int32 a = 0; a < 3; ++a)
		{
			for (int32 b = 0; b < 3; ++b)
			{
				if (a == 1 && b == 1) continue;
				const FVector2D C = Center + FVector2D((a - 1) * Pitch, (b - 1) * Pitch);
				const FVector2D H(Rand.FRandRange(900.0, 1200.0), Rand.FRandRange(1050.0, 1300.0));
				const int32 Storeys = Rand.RandRange(1, 3);
				const int32 South = Doorstep(a, b), North = Doorstep(a + 1, b);
				Building(Town, Rand, C, H, Storeys, South, North);
			}
		}

		for (int32 i = 0; i < 4; ++i)
		{
			for (int32 b = 0; b < 3; ++b)
			{
				if (Step[i][b] == INDEX_NONE) Link(Town, Street[i][b], Street[i][b + 1]);
				else
				{
					Link(Town, Street[i][b], Step[i][b]);
					Link(Town, Step[i][b], Street[i][b + 1]);
				}
				Link(Town, Street[b][i], Street[b + 1][i]);
			}
		}
		return Town;
	}
}

namespace
{
	TArray<FTown> Layout;
}

const TArray<FTown>& UAVTown::All()
{
	if (Layout.IsEmpty())
	{
		int32 Seed = UAVMap::Seed() * 13;
		for (const FVector2D& Center : UAVMap::Towns()) Layout.Add(Build(Center, Seed += 7));
	}
	return Layout;
}

void UAVTown::Reset()
{
	Layout.Reset();
}

bool UAVTown::IsInTown(const FVector2D& P, double Margin)
{
	for (const FVector2D& C : UAVMap::Towns())
	{
		if (FMath::Abs(P.X - C.X) < HalfExtent + Margin && FMath::Abs(P.Y - C.Y) < HalfExtent + Margin) return true;
	}
	return false;
}

// shortcut: only floors hide people, walls and window openings are ignored, add a ray test if sight lines should matter.
bool UAVTown::IsCovered(const FVector2D& P, double FloorZ)
{
	if (!IsInTown(P)) return false;
	for (const FTown& Town : All())
	{
		for (const FPiece& Piece : Town.Pieces)
		{
			if (Piece.Type == EPiece::Slab && Piece.Center.Z > FloorZ + 200.0
				&& FMath::Abs(P.X - Piece.Center.X) <= Piece.Half.X && FMath::Abs(P.Y - Piece.Center.Y) <= Piece.Half.Y) return true;
		}
	}
	return false;
}
