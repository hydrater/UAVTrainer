// Unit tests for the pure rules. Run: UnrealEditor-Cmd UAVTrainer.uproject -ExecCmds="Automation RunTests UAVTrainer; Quit" -unattended -nullrhi
#include "Core/Missions.h"
#include "Core/UAVRules.h"
#include "Misc/AutomationTest.h"
#include "World/TerrainActor.h"
#include "World/Town.h"

#if WITH_DEV_AUTOMATION_TESTS

#define UAV_TEST(Class, Path) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "UAVTrainer." Path, EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter) \
	bool Class::RunTest(const FString&)

UAV_TEST(FUAVListingTest, "Rules.Listing")
{
	using namespace UAVRules;
	TestEqual(TEXT("guards and hostages are listed alike"),
		FString(Info(EEntityClass::Guard).Listing), FString(Info(EEntityClass::Hostage).Listing));
	TestEqual(TEXT("as humanoids"), FString(Info(EEntityClass::Hostage).Listing), FString(TEXT("HUMANOID")));
	for (const EEntityClass Armed : { EEntityClass::Guard, EEntityClass::Tank, EEntityClass::Jammer, EEntityClass::Microwave })
	{
		TestTrue(TEXT("armed"), Weapon(Armed).Detection > 0.0);
		TestTrue(TEXT("detection is short: the default height is outside it"), Weapon(Armed).Detection < UAVConst::DefaultFlightHeight);
	}
	const FWeapon Gun = Weapon(EEntityClass::Tank);
	const FVector Origin = FVector::ZeroVector;
	TestTrue(TEXT("seen ahead"), Spots(Gun, Origin, 0.0, FVector(5000, 0, 6000)));
	TestTrue(TEXT("seen just inside the cone"), Spots(Gun, Origin, 0.0, FVector(5000, 4900, 4000)));
	TestFalse(TEXT("not seen outside the cone"), Spots(Gun, Origin, 0.0, FVector(5000, 5100, 4000)));
	TestFalse(TEXT("not seen from behind"), Spots(Gun, Origin, 0.0, FVector(-5000, 0, 4000)));
	TestTrue(TEXT("the cone wraps past 180 degrees"), Spots(Gun, Origin, 179.0, FVector(-5000, -500, 4000)));
	TestFalse(TEXT("not seen beyond range"), Spots(Gun, Origin, 0.0, FVector(Gun.Detection + 100.0, 0, 0)));
	TestFalse(TEXT("climbing takes the system out of range"), Spots(Gun, Origin, 0.0, FVector(5000, 0, Gun.Detection)));
	for (const EEntityClass Harmless : { EEntityClass::Hostage, EEntityClass::Car })
	{
		TestEqual(TEXT("unarmed"), Weapon(Harmless).Detection, 0.0);
	}
	for (const EEntityClass Vehicle : { EEntityClass::Tank, EEntityClass::Jammer, EEntityClass::Microwave, EEntityClass::Car })
	{
		TestEqual(TEXT("every vehicle is listed alike"), FString(Info(Vehicle).Listing), FString(TEXT("VEHICLE")));
	}
	return true;
}

UAV_TEST(FUAVFaceTest, "Rules.Faces")
{
	TSet<int32> TargetHats, TargetEyes;
	for (int32 Seed = 1; Seed <= 300; ++Seed)
	{
		const TArray<FSpawn> Roster = UAVMap::Roster(Seed);
		const FSpawn* Target = Roster.FindByPredicate([](const FSpawn& S) { return S.bTarget; });
		if (!TestNotNull(TEXT("there is a target"), Target)) return false;
		TestTrue(TEXT("the target is a guard"), Target->Class == EEntityClass::Guard);
		TargetHats.Add(Target->Face.Hat);
		TargetEyes.Add(Target->Face.Eyes);
		int32 Targets = 0, Hostages = 0, Matches = 0, NearMisses = 0, Microwaves = 0, Cars = 0;
		for (const FSpawn& Other : Roster)
		{
			Microwaves += Other.Class == EEntityClass::Microwave;
			Cars += Other.Class == EEntityClass::Car;
			Targets += Other.bTarget;
			Hostages += Other.Class == EEntityClass::Hostage;
			if (!UAVRules::IsHumanoid(Other.Class)) continue;
			Matches += Other.Face.Differences(Target->Face) == 0;
			NearMisses += Other.Face.Differences(Target->Face) == 1;
		}
		TestEqual(TEXT("one target"), Targets, 1);
		TestEqual(TEXT("only the target has that face"), Matches, 1);
		TestTrue(TEXT("with look-alikes to rule out"), NearMisses >= 3);
		TestTrue(TEXT("there are hostages"), Hostages >= 3);
		TestTrue(TEXT("there is a microwave truck among parked cars"), Microwaves >= 1 && Cars >= 8);
	}
	TestEqual(TEXT("every hat turns up"), TargetHats.Num(), FFace::Hats);
	TestEqual(TEXT("every kind of eyewear turns up"), TargetEyes.Num(), FFace::Eyewear);
	return true;
}

UAV_TEST(FUAVScoreTest, "Rules.Score")
{
	FMissionStats S;
	S.Targets = S.TargetsDown = S.StrikesFlown = 1;
	S.BatteryLeft = 0.5f;
	TestTrue(TEXT("target down succeeds"), UAVRules::IsSuccess(S));
	TestEqual(TEXT("one clean strike grades S"), FString(UAVRules::Grade(S)), FString(TEXT("S")));
	const int32 Clean = UAVRules::Score(S);
	S.HostagesHarmed = 1;
	TestFalse(TEXT("harming a hostage fails"), UAVRules::IsSuccess(S));
	TestTrue(TEXT("and costs points"), UAVRules::Score(S) < Clean);
	return true;
}

UAV_TEST(FUAVMathTest, "Rules.Math")
{
	for (const EOrbitPattern Pattern : { EOrbitPattern::Circle, EOrbitPattern::FigureEight, EOrbitPattern::Racetrack })
	{
		FVector2D Previous = UAVRules::OrbitPoint(Pattern, FVector2D::ZeroVector, 20000, 0);
		for (int32 i = 1; i <= 200; ++i)
		{
			const FVector2D P = UAVRules::OrbitPoint(Pattern, FVector2D::ZeroVector, 20000, UE_DOUBLE_TWO_PI * i / 200);
			TestTrue(TEXT("pattern is continuous and closed"), FVector2D::Distance(P, Previous) < 2000);
			TestTrue(TEXT("pattern stays near its radius"), P.Size() <= 20000 * 1.3);
			Previous = P;
		}
	}
	FVector2D UV;
	TestTrue(TEXT("point ahead projects"), UAVRules::ProjectToFeed(FTransform::Identity, 90, 16.0 / 9.0, FVector(1000, 0, 0), UV));
	TestTrue(TEXT("to the centre"), UV.Equals(FVector2D(0.5, 0.5), 1e-6));
	UAVRules::ProjectToFeed(FTransform::Identity, 90, 16.0 / 9.0, FVector(1000, 1000, 0), UV);
	TestTrue(TEXT("edge of the field of view is the image edge"), FMath::IsNearlyEqual(UV.X, 1.0, 1e-6));
	TestFalse(TEXT("point behind does not project"), UAVRules::ProjectToFeed(FTransform::Identity, 90, 16.0 / 9.0, FVector(-1000, 0, 0), UV));
	return true;
}

UAV_TEST(FUAVWorldTest, "World.Layout")
{
	for (int32 Seed = 1; Seed <= 40; ++Seed)
	{
		UAVMap::Generate(Seed);
		TestTrue(TEXT("base is on land"), ATerrainActor::IsLand(UAVConst::BasePos));
		for (const FVector2D& Town : UAVMap::Towns())
		{
			TestTrue(TEXT("town is on land"), ATerrainActor::IsLand(Town));
			TestTrue(TEXT("town is on the map"), FMath::Abs(Town.X) < UAVConst::WorldHalf - 30000 && FMath::Abs(Town.Y) < UAVConst::WorldHalf - 30000);
		}
	}
	return true;
}

UAV_TEST(FUAVTownTest, "World.Towns")
{
	TArray<FTown> Towns;
	for (int32 Seed = 1; Seed <= 10; ++Seed)
	{
		UAVMap::Generate(Seed);
		UAVTown::Reset();
		Towns.Append(UAVTown::All());
	}
	for (const FTown& Town : Towns)
	{
		TestTrue(TEXT("town has buildings"), Town.Houses.Num() >= 8);
		for (const FHouse& House : Town.Houses) TestTrue(TEXT("buildings have upper floors"), House.Storeys >= 1);
		for (const FNavNode& Node : Town.Nodes)
		{
			// Upstairs there must be a floor to stand on.
			if (Node.Z > 0.0)
			{
				TestTrue(TEXT("upper node stands on a slab"), Town.Pieces.ContainsByPredicate([&](const FPiece& P)
				{
					return P.Type == EPiece::Slab && FMath::IsNearlyEqual(P.Center.Z, Node.Z, 1.0)
						&& FMath::Abs(P.Center.X - Node.Pos.X) < P.Half.X && FMath::Abs(P.Center.Y - Node.Pos.Y) < P.Half.Y;
				}));
			}
			// Every walking link must pass through doorways, never through a wall or column.
			for (const int32 Other : Node.Links)
			{
				const FVector From(Node.Pos, Node.Z + 75), To(Town.Nodes[Other].Pos, Town.Nodes[Other].Z + 75);
				for (const FPiece& Piece : Town.Pieces)
				{
					if (Piece.Type != EPiece::Concrete && Piece.Type != EPiece::Brick && Piece.Type != EPiece::Frame) continue;
					const FVector Half = Piece.Half + FVector(30, 30, 0);
					if (FMath::LineBoxIntersection(FBox(Piece.Center - Half, Piece.Center + Half), From, To, To - From))
					{
						AddError(FString::Printf(TEXT("path %s -> %s crosses a wall"), *From.ToString(), *To.ToString()));
					}
				}
			}
		}
		TSet<int32> Seen = { 0 };
		TArray<int32> Open = { 0 };
		while (!Open.IsEmpty())
		{
			for (const int32 Next : Town.Nodes[Open.Pop()].Links)
			{
				if (!Seen.Contains(Next))
				{
					Seen.Add(Next);
					Open.Add(Next);
				}
			}
		}
		TestEqual(TEXT("every room is reachable"), Seen.Num(), Town.Nodes.Num());
	}
	FVector2D Hit;
	TestTrue(TEXT("ray straight down hits"), ATerrainActor::Raycast(FVector(UAVMap::Towns()[0], 90000), FVector(0, 0, -1), Hit));
	TestTrue(TEXT("below the camera"), Hit.Equals(UAVMap::Towns()[0], 1.0));
	TestFalse(TEXT("ray into the sky misses"), ATerrainActor::Raycast(FVector(0, 0, 90000), FVector(0, 0, 1), Hit));
	return true;
}

#endif
