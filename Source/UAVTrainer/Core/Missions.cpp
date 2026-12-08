#include "Core/Missions.h"

namespace
{
	constexpr int32 NumTowns = 3;
	int32 CurrentSeed = 0;
	TArray<FVector2D> Sites;

	void Place(int32 Seed)
	{
		CurrentSeed = Seed;
		FRandomStream Rand(Seed);
		Sites.Reset();
		// Rejection-sample sites a fair flight from base and clear of each other.
		for (int32 Try = 0; Try < 2000 && Sites.Num() < NumTowns; ++Try)
		{
			const FVector2D P(Rand.FRandRange(-120000.0, 140000.0), Rand.FRandRange(-120000.0, 140000.0));
			const bool bCrowded = Sites.ContainsByPredicate([&](const FVector2D& S) { return FVector2D::Distance(S, P) < 70000.0; });
			if (!bCrowded && FVector2D::Distance(P, UAVConst::BasePos) > 130000.0) Sites.Add(P);
		}
		check(Sites.Num() == NumTowns);
	}
}

void UAVMap::Generate(int32 Seed)
{
	Place(Seed);
}

const TArray<FVector2D>& UAVMap::Towns()
{
	if (Sites.IsEmpty()) Place(1); // the editor viewport shows seed 1
	return Sites;
}

int32 UAVMap::Seed()
{
	Towns();
	return CurrentSeed;
}

TArray<FSpawn> UAVMap::Roster(int32 Seed)
{
	using E = EEntityClass;
	FRandomStream Rand(Seed * 31 + 7);
	const auto Pick = [&](int32 Count) { return static_cast<uint8>(Rand.RandRange(0, Count - 1)); };
	const auto Roll = [&]
	{
		return FFace{ Pick(FFace::Hats), Pick(FFace::HatColours), Pick(FFace::FacialHair), Pick(FFace::Eyewear), Pick(FFace::Skins) };
	};

	const FFace Target = Roll();
	TArray<FSpawn> Result = { { E::Guard, Target, true } };

	// Look-alikes that differ from the target in a single feature.
	const auto Other = [&](uint8 Value, int32 Count) { return static_cast<uint8>((Value + 1 + Pick(Count - 1)) % Count); };
	FFace Hat = Target, Hair = Target, Eyes = Target;
	Hat.Hat = Other(Target.Hat, FFace::Hats);
	Hair.Hair = Other(Target.Hair, FFace::FacialHair);
	Eyes.Eyes = Other(Target.Eyes, FFace::Eyewear);
	for (const FFace& Face : { Hat, Hair, Eyes }) Result.Add({ E::Guard, Face });

	const auto Add = [&](E Class, int32 Min, int32 Max)
	{
		for (int32 i = Rand.RandRange(Min, Max); i > 0; --i)
		{
			FFace Face = Roll();
			while (Face.Differences(Target) == 0) Face = Roll();
			Result.Add({ Class, Face });
		}
	};
	Add(E::Guard, 7, 10);
	Add(E::Hostage, 3, 5);
	Add(E::Tank, 2, 3);
	Add(E::Jammer, 1, 1);
	Add(E::Microwave, 1, 2);
	Add(E::Car, 8, 12);
	return Result;
}
