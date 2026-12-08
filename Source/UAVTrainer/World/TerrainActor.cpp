#include "World/TerrainActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Core/Missions.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "World/Town.h"

namespace
{
	double Noise(const FVector2D& P, double Scale, double Offset)
	{
		// The seed slides the noise field, so every map has its own hills, water and woods.
		const double Slide = (UAVMap::Seed() % 997) * 0.731;
		return FMath::PerlinNoise2D(P / Scale + FVector2D(Offset + Slide, Offset * 1.7 + Slide * 0.37));
	}

	double RawHeight(const FVector2D& P)
	{
		double H = 2600.0 + 5200.0 * Noise(P, 110000.0, 3.1) + 3200.0 * Noise(P, 42000.0, 11.4) + 800.0 * Noise(P, 12000.0, 27.9);
		const double Massif = FMath::Max(0.0, Noise(P, 140000.0, 41.3));
		H += 30000.0 * FMath::Square(Massif);
		H += FMath::Min(1.0, Massif * 3.0) * 7000.0 * FMath::Square(1.0 - FMath::Abs(Noise(P, 30000.0, 77.7))); // ridges
		return FMath::Min(H, 28000.0);
	}

	/** Levels the ground under a settlement. */
	double Flatten(double H, const FVector2D& P, const FVector2D& Center)
	{
		const double Alpha = FMath::SmoothStep(8500.0, 26000.0, FVector2D::Distance(P, Center));
		return FMath::Lerp(1200.0, H, Alpha);
	}

	FLinearColor GroundColor(const FVector2D& P, double H, double Slope)
	{
		if (ATerrainActor::RoadDistance(P) < 900.0 && H > 100.0) return FLinearColor(0.23f, 0.17f, 0.10f);
		if (H < 250.0) return FLinearColor(0.30f, 0.25f, 0.14f);                  // shore
		const FLinearColor Grass(0.045f, 0.095f, 0.025f), Scrub(0.14f, 0.13f, 0.055f), Rock(0.13f, 0.115f, 0.10f);
		FLinearColor C = FMath::Lerp(Grass, Scrub, static_cast<float>(FMath::Clamp(0.5 + 1.6 * Noise(P, 17000.0, 5.5), 0.0, 1.0)));
		const double Rocky = FMath::Max(FMath::SmoothStep(0.22, 0.45, Slope), FMath::SmoothStep(11000.0, 17000.0, H));
		C = FMath::Lerp(C, Rock, static_cast<float>(Rocky));
		return FMath::Lerp(C, FLinearColor(0.55f, 0.57f, 0.6f), static_cast<float>(FMath::SmoothStep(19000.0, 23000.0, H))); // snow
	}
}

double ATerrainActor::Height(const FVector2D& P)
{
	double H = Flatten(RawHeight(P), P, UAVConst::BasePos);
	for (const FVector2D& Town : UAVMap::Towns()) H = Flatten(H, P, Town);
	return H;
}

bool ATerrainActor::Raycast(const FVector& Origin, const FVector& Direction, FVector2D& OutHit)
{
	const auto Below = [](const FVector& P) { return P.Z <= FMath::Max(Height(FVector2D(P)), 0.0); };
	double Near = 0.0;
	for (double Far = 500.0; Far < 1500000.0; Near = Far, Far += FMath::Max(500.0, Far * 0.01))
	{
		if (!Below(Origin + Direction * Far)) continue;
		for (int32 i = 0; i < 20; ++i)
		{
			const double Mid = (Near + Far) / 2;
			(Below(Origin + Direction * Mid) ? Far : Near) = Mid;
		}
		OutHit = FVector2D(Origin + Direction * Far);
		return true;
	}
	return false;
}

double ATerrainActor::RoadDistance(const FVector2D& P)
{
	// A road runs from the base through the towns in turn.
	double Best = TNumericLimits<double>::Max();
	FVector2D From = UAVConst::BasePos;
	for (const FVector2D& To : UAVMap::Towns())
	{
		Best = FMath::Min(Best, (P - FMath::ClosestPointOnSegment2D(P, From, To)).Size());
		From = To;
	}
	return Best;
}

bool ATerrainActor::HasLineOfSight(const FVector& From, const FVector& To)
{
	const int32 Steps = FMath::Clamp(FMath::CeilToInt32(FVector::Dist(From, To) / 1500.0), 1, 64);
	for (int32 i = 1; i < Steps; ++i)
	{
		const FVector P = FMath::Lerp(From, To, static_cast<double>(i) / Steps);
		if (Height(FVector2D(P)) > P.Z) return false;
	}
	return true;
}

ATerrainActor::ATerrainActor()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ATerrainActor::Rebuild()
{
	TInlineComponentArray<UPrimitiveComponent*> Old(this);
	for (UPrimitiveComponent* Component : Old) Component->DestroyComponent();
	BuildMesh();
	ScatterProps();
	BuildTowns();
}

void ATerrainActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (IsTemplate() || Mesh || !GetWorld()) return;
	BuildMesh();
	ScatterProps();
	BuildTowns();
}

UInstancedStaticMeshComponent* ATerrainActor::MakeInstances(const TCHAR* Shape, const FLinearColor& Color)
{
	UInstancedStaticMeshComponent* Ism = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Ism->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape)));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, Ism);
	Material->SetVectorParameterValue(TEXT("Color"), Color);
	Ism->SetMaterial(0, Material);
	Ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ism->SetupAttachment(RootComponent);
	Ism->RegisterComponent();
	return Ism;
}

void ATerrainActor::BuildMesh()
{
	Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->RegisterComponent();

	constexpr int32 N = 401;
	const double Extent = UAVConst::WorldHalf * 1.25; // a margin past the playable map
	const double Step = 2.0 * Extent / (N - 1);

	TArray<FVector> Verts, Normals;
	TArray<int32> Tris;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	Verts.Reserve(N * N);
	for (int32 i = 0; i < N; ++i)
	{
		for (int32 j = 0; j < N; ++j)
		{
			const FVector2D P(-Extent + i * Step, -Extent + j * Step);
			const double H = Height(P);
			const double Dx = (Height(P + FVector2D(Step, 0)) - Height(P - FVector2D(Step, 0))) / (2 * Step);
			const double Dy = (Height(P + FVector2D(0, Step)) - Height(P - FVector2D(0, Step))) / (2 * Step);
			Verts.Add(FVector(P.X, P.Y, H));
			Normals.Add(FVector(-Dx, -Dy, 1.0).GetSafeNormal());
			UVs.Add(P / 2000.0);
			Colors.Add(GroundColor(P, H, FMath::Sqrt(Dx * Dx + Dy * Dy)));
		}
	}
	for (int32 i = 0; i < N - 1; ++i)
	{
		for (int32 j = 0; j < N - 1; ++j)
		{
			const int32 A = i * N + j, B = A + N;
			Tris.Append({ A, A + 1, B, B, A + 1, B + 1 });
		}
	}
	Mesh->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UVs, Colors, TArray<FProcMeshTangent>(), true, false);
	if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UAV/Materials/M_Terrain.M_Terrain")))
	{
		Mesh->SetMaterial(0, Material);
	}

	// Water is a flat sheet at Z = 0.
	TArray<FVector> Water = { { -Extent, -Extent, 0 }, { -Extent, Extent, 0 }, { Extent, -Extent, 0 }, { Extent, Extent, 0 } };
	TArray<FVector> Up;
	Up.Init(FVector::UpVector, 4);
	Mesh->CreateMeshSection_LinearColor(1, Water, { 0, 1, 2, 2, 1, 3 }, Up, { {0,0}, {0,1}, {1,0}, {1,1} },
		TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false, false);
	if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UAV/Materials/M_Water.M_Water")))
	{
		Mesh->SetMaterial(1, Material);
	}
}

void ATerrainActor::ScatterProps()
{
	UInstancedStaticMeshComponent* Trees = MakeInstances(TEXT("Cone"), FLinearColor(0.015f, 0.06f, 0.02f));
	UInstancedStaticMeshComponent* Trunks = MakeInstances(TEXT("Cylinder"), FLinearColor(0.06f, 0.035f, 0.02f));
	UInstancedStaticMeshComponent* Rocks = MakeInstances(TEXT("Sphere"), FLinearColor(0.12f, 0.11f, 0.10f));
	UInstancedStaticMeshComponent* Base = MakeInstances(TEXT("Cube"), FLinearColor(0.09f, 0.085f, 0.04f));

	FRandomStream Rand(1337);
	const double Half = UAVConst::WorldHalf;
	auto Clear = [](const FVector2D& P)
	{
		return RoadDistance(P) > 2000.0 && !UAVTown::IsInTown(P, 1500.0) && FVector2D::Distance(P, UAVConst::BasePos) > 12000.0;
	};
	// Trees grow in noise-driven clumps so there are open areas to search.
	for (int32 i = 0; i < 42000; ++i)
	{
		const FVector2D P(Rand.FRandRange(-Half, Half), Rand.FRandRange(-Half, Half));
		const double H = Height(P);
		if (H < 350.0 || H > 14000.0 || !Clear(P) || Noise(P, 28000.0, 63.0) < 0.12) continue;
		const double S = Rand.FRandRange(1.1, 2.0);
		Trunks->AddInstance(FTransform(FRotator::ZeroRotator, FVector(P, H + 100 * S), FVector(0.4, 0.4, 2.0) * S), true);
		Trees->AddInstance(FTransform(FRotator::ZeroRotator, FVector(P, H + 450 * S), FVector(3.2, 3.2, 6.0) * S), true);
	}
	for (int32 i = 0; i < 2500; ++i)
	{
		const FVector2D P(Rand.FRandRange(-Half, Half), Rand.FRandRange(-Half, Half));
		if (Height(P) < 100.0 || !Clear(P)) continue;
		Rocks->AddInstance(FTransform(FRotator(Rand.FRandRange(-20, 20), Rand.FRandRange(0, 360), 0),
			FVector(P, Height(P)), FVector(Rand.FRandRange(1, 5), Rand.FRandRange(1, 4), Rand.FRandRange(0.6, 2.5))), true);
	}
	// Launch point: a rail under the system, ammunition crates, a sandbag wall and a radio mast.
	const auto Block = [Base](double X, double Y, double Up, const FVector& Scale, double Yaw = 45.0, double Pitch = 0.0)
	{
		const FVector2D P = UAVConst::BasePos + FVector2D(X, Y);
		Base->AddInstance(FTransform(FRotator(Pitch, Yaw, 0), FVector(P, Height(P) + Up), Scale), true);
	};
	Block(0, 0, 90, FVector(1.5, 0.12, 0.08), 45.0, 10.0);
	for (const double Along : { -45.0, 45.0 }) Block(Along * 0.7, Along * 0.7, 40, FVector(0.08, 0.4, 0.8));
	for (int32 i = 0; i < 4; ++i) Block(-250 + i * 170, 750 - i * 40, 35, FVector(1.4, 0.7, 0.7), 20.0 + i * 7);
	for (int32 i = 0; i < 9; ++i) Block(900, -500 + i * 125, 30, FVector(0.5, 1.2, 0.6), 0.0);
	Block(-600, 900, 300, FVector(0.12, 0.12, 6.0), 0.0);
}

void ATerrainActor::BuildTowns()
{
	// Weathered concrete, brick, floor slabs, columns, stairs, rubble.
	const FLinearColor Colors[] = { { 0.30f, 0.28f, 0.23f }, { 0.25f, 0.10f, 0.055f }, { 0.17f, 0.16f, 0.14f },
		{ 0.10f, 0.095f, 0.085f }, { 0.22f, 0.20f, 0.17f }, { 0.13f, 0.10f, 0.075f } };
	static_assert(UE_ARRAY_COUNT(Colors) == static_cast<int32>(EPiece::Count), "one colour per piece type");
	Masonry.Reset();
	Intact.Reset();
	Intact.SetNum(UE_ARRAY_COUNT(Colors));
	for (const FLinearColor& Color : Colors) Masonry.Add(MakeInstances(TEXT("Cube"), Color));
	for (int32 i = 0; i < Masonry.Num(); ++i)
	{
		// Rubble is ankle-high clutter; everything else stops the player.
		if (i != static_cast<int32>(EPiece::Rubble)) Masonry[i]->SetCollisionProfileName(TEXT("BlockAll"));
	}
	UInstancedStaticMeshComponent* Floors = MakeInstances(TEXT("Cube"), FLinearColor(0.14f, 0.13f, 0.11f));
	UInstancedStaticMeshComponent* Streets = MakeInstances(TEXT("Cube"), FLinearColor(0.085f, 0.075f, 0.065f));

	for (const FTown& Town : UAVTown::All())
	{
		const double Ground = Height(Town.Center);
		for (int32 i = 0; i < 4; ++i)
		{
			const double Offset = (i - 1.5) * UAVTown::Pitch;
			const double Length = (3 * UAVTown::Pitch + 500.0) / 100.0;
			Streets->AddInstance(FTransform(FRotator::ZeroRotator, FVector(Town.Center + FVector2D(Offset, 0), Ground + 2), FVector(5, Length, 0.1)), true);
			Streets->AddInstance(FTransform(FRotator::ZeroRotator, FVector(Town.Center + FVector2D(0, Offset), Ground + 3), FVector(Length, 5, 0.1)), true);
		}
		for (const FHouse& House : Town.Houses)
		{
			Floors->AddInstance(FTransform(FRotator::ZeroRotator, FVector(House.Center, Ground + 8),
				FVector(House.Half.X / 50, House.Half.Y / 50, 0.12)), true);
		}
		for (const FPiece& Piece : Town.Pieces)
		{
			Intact[static_cast<int32>(Piece.Type)].Add(FTransform(FRotator::ZeroRotator, Piece.Center + FVector(0, 0, Ground),
				Piece.Half.GetAbs() / 50.0));
		}
	}
	for (int32 i = 0; i < Masonry.Num(); ++i) Masonry[i]->AddInstances(Intact[i], false, true);
}

// shortcut: the walking graph ignores damage, so survivors can cross a blown-out floor; prune links if that shows.
void ATerrainActor::Damage(const FVector& Center, double Radius)
{
	for (int32 Type = 0; Type < Masonry.Num(); ++Type)
	{
		for (int32 i = 0; i < Intact[Type].Num(); ++i)
		{
			const FTransform& T = Intact[Type][i];
			const FVector Half = T.GetScale3D() * 50.0;
			const FVector D = (Center - T.GetLocation()).GetAbs() - Half;
			if (FVector(FMath::Max(D.X, 0.0), FMath::Max(D.Y, 0.0), FMath::Max(D.Z, 0.0)).Size() >= Radius) continue;

			FTransform Hit = T;
			const double Bottom = T.GetLocation().Z - Half.Z;
			if (Bottom < Height(FVector2D(T.GetLocation())) + 60.0)
			{
				// Standing on the ground: leave a stump.
				Hit.SetScale3D(T.GetScale3D() * FVector(1, 1, 0.22));
				Hit.SetLocation(FVector(FVector2D(T.GetLocation()), Bottom + Half.Z * 0.22));
			}
			else Hit.SetScale3D(FVector::ZeroVector);
			Masonry[Type]->UpdateInstanceTransform(i, Hit, true, true, true);
		}
	}
}

UPrimitiveComponent* ATerrainActor::GetFloors() const
{
	const int32 Slab = static_cast<int32>(EPiece::Slab);
	return Masonry.IsValidIndex(Slab) ? Masonry[Slab].Get() : nullptr;
}
