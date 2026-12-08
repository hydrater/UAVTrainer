#include "Recon/ReconEntity.h"

#include "Components/StaticMeshComponent.h"
#include "Core/UAVGameMode.h"
#include "Core/UAVRules.h"
#include "Engine/StaticMesh.h"
#include "FX/ParticleFXComponent.h"
#include "UAV/FlightComponent.h"
#include "UAV/UAVPawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "World/TerrainActor.h"
#include "World/Town.h"

namespace
{
	/** Hat and vehicle colours: red, white, yellow, blue. */
	const FLinearColor Markings[] = { { 0.75f, 0.01f, 0.005f }, { 0.85f, 0.85f, 0.85f }, { 0.85f, 0.65f, 0.f }, { 0.01f, 0.1f, 0.8f } };
}

AReconEntity::AReconEntity()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	FX = CreateDefaultSubobject<UParticleFXComponent>(TEXT("FX"));
	FX->PoolSize = 120;
	FX->SetupAttachment(RootComponent);
}

void AReconEntity::Init(const FSpawn& Spawn, const FVector2D& Position, int32 InNumber)
{
	EntityClass = Spawn.Class;
	Face = Spawn.Face;
	bTarget = Spawn.bTarget;
	Number = InNumber;
	Home = Goal = Position;
	SetActorLocation(FVector(Position, ATerrainActor::Height(Position)));
	BuildModel();
}

void AReconEntity::InitPerson(const FSpawn& Spawn, const FTown& InTown, int32 Node, int32 InNumber)
{
	EntityClass = Spawn.Class;
	Face = Spawn.Face;
	bTarget = Spawn.bTarget;
	Number = InNumber;
	Town = &InTown;
	FromNode = ToNode = Node;
	const FVector2D Position = InTown.Nodes[Node].Pos;
	FloorHeight = InTown.Nodes[Node].Z;
	SetActorLocation(FVector(Position, ATerrainActor::Height(Position) + 15 + FloorHeight));
	BuildPerson();
}

UStaticMeshComponent* AReconEntity::AddPart(const TCHAR* Shape, const FVector& Offset, const FVector& Scale, const FLinearColor& Color,
	const FRotator& Rotation, USceneComponent* Parent)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape)));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, Part);
	Material->SetVectorParameterValue(TEXT("Color"), Color);
	Part->SetMaterial(0, Material);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetupAttachment(Parent ? Parent : RootComponent.Get());
	// Models are authored at life size and enlarged for readability from altitude. A person's Body is already scaled.
	const double Visual = Parent ? 1.0 : 1.6;
	Part->SetRelativeTransform(FTransform(Rotation, Offset * Visual, Scale * Visual));
	Part->RegisterComponent();
	return Part;
}

USceneComponent* AReconEntity::AddPivot(USceneComponent* Parent, const FVector& Offset)
{
	USceneComponent* Pivot = NewObject<USceneComponent>(this);
	Pivot->SetupAttachment(Parent);
	Pivot->SetRelativeLocation(Offset);
	Pivot->RegisterComponent();
	return Pivot;
}

void AReconEntity::BuildPerson()
{
	Body = AddPivot(RootComponent, FVector::ZeroVector);
	Body->SetRelativeScale3D(FVector(1.5));

	const bool bArmed = EntityClass == EEntityClass::Guard;
	const FLinearColor Coats[] = { { 0.035f, 0.05f, 0.02f }, { 0.1f, 0.08f, 0.05f }, { 0.03f, 0.04f, 0.07f } };
	const FLinearColor Coat = bArmed ? Coats[Number % UE_ARRAY_COUNT(Coats)] : FLinearColor(0.9f, 0.3f, 0.f);
	const FLinearColor Trousers(0.02f, 0.02f, 0.025f);

	AddPart(TEXT("Cube"), FVector(0, 0, 115), FVector(0.3, 0.5, 0.65), Coat, FRotator::ZeroRotator, Body);
	BuildHead();
	for (const double Side : { -1.0, 1.0 }) // legs, then arms
	{
		USceneComponent* Leg = AddPivot(Body, FVector(0, Side * 13, 84));
		AddPart(TEXT("Cylinder"), FVector(0, 0, -42), FVector(0.18, 0.18, 0.84), Trousers, FRotator::ZeroRotator, Leg);
		Limbs.Add(Leg);
		USceneComponent* Arm = AddPivot(Body, FVector(0, Side * 33, 143));
		AddPart(TEXT("Cylinder"), FVector(0, 0, -32), FVector(0.13, 0.13, 0.66), Coat, FRotator::ZeroRotator, Arm);
		Limbs.Add(Arm);
	}
	if (bArmed)
	{
		AddPart(TEXT("Cube"), FVector(32, 22, 112), FVector(0.95, 0.09, 0.12), Trousers, FRotator::ZeroRotator, Body);
	}
	else // kneeling, hands behind the back
	{
		Body->SetRelativeLocation(FVector(0, 0, -62));
		for (int32 i = 0; i < Limbs.Num(); ++i) Limbs[i]->SetRelativeRotation(FRotator(i % 2 ? -35.f : -95.f, 0, 0));
	}
}

void AReconEntity::BuildHead()
{
	// The head is a 30 cm sphere around the pivot, facing +X; features sit just proud of its surface.
	Head = AddPivot(Body, FVector(0, 0, 168));
	const FLinearColor Skins[] = { { 0.72f, 0.45f, 0.30f }, { 0.45f, 0.22f, 0.11f }, { 0.16f, 0.07f, 0.035f } };
	static_assert(UE_ARRAY_COUNT(Skins) == FFace::Skins, "one colour per skin tone");
	const FLinearColor Dark(0.012f, 0.008f, 0.006f), White(0.75f, 0.75f, 0.75f), Lips(0.25f, 0.03f, 0.03f);
	const FLinearColor Cloth = Markings[Face.HatColour];
	const auto Part = [this](const TCHAR* Shape, const FVector& At, const FVector& Scale, const FLinearColor& Color,
		const FRotator& Rotation = FRotator::ZeroRotator)
	{
		HeadParts.Add(AddPart(Shape, At, Scale, Color, Rotation, Head));
	};

	Part(TEXT("Sphere"), FVector::ZeroVector, FVector(0.30), Skins[Face.Skin]);
	for (const double Y : { -5.5, 5.5 })
	{
		Part(TEXT("Sphere"), FVector(13.6, Y, 2), FVector(0.045), White);
		Part(TEXT("Sphere"), FVector(15.6, Y, 2), FVector(0.022), Dark);
		Part(TEXT("Cube"), FVector(14.2, Y, 5.6), FVector(0.015, 0.055, 0.01), Dark);
	}
	Part(TEXT("Sphere"), FVector(15, 0, -2), FVector(0.045, 0.04, 0.06), Skins[Face.Skin] * 0.75f);
	Part(TEXT("Cube"), FVector(14, 0, -7.5), FVector(0.015, 0.065, 0.012), Lips);

	switch (Face.Hair)
	{
	case 1: // moustache
		Part(TEXT("Cube"), FVector(15, 0, -5.4), FVector(0.025, 0.12, 0.024), Dark);
		break;
	case 2: // full beard
		Part(TEXT("Sphere"), FVector(7, 0, -11), FVector(0.19, 0.25, 0.15), Dark);
		Part(TEXT("Cube"), FVector(15, 0, -5.2), FVector(0.025, 0.11, 0.022), Dark);
		break;
	case 3: // goatee
		Part(TEXT("Sphere"), FVector(11.5, 0, -12), FVector(0.07, 0.07, 0.09), Dark);
		break;
	default:
		break;
	}
	switch (Face.Eyes)
	{
	case 1: // glasses: rims and a bridge
		for (const double Y : { -5.5, 5.5 })
		{
			for (const double Z : { -2.0, 6.0 }) Part(TEXT("Cube"), FVector(16, Y, Z), FVector(0.01, 0.085, 0.01), Dark);
			for (const double Side : { -4.0, 4.0 }) Part(TEXT("Cube"), FVector(16, Y + Side, 2), FVector(0.01, 0.01, 0.085), Dark);
		}
		Part(TEXT("Cube"), FVector(16, 0, 3), FVector(0.01, 0.03, 0.01), Dark);
		break;
	case 2: // sunglasses
		for (const double Y : { -5.5, 5.5 }) Part(TEXT("Cube"), FVector(16.4, Y, 2), FVector(0.012, 0.09, 0.06), Dark);
		Part(TEXT("Cube"), FVector(16, 0, 3.5), FVector(0.01, 0.03, 0.012), Dark);
		break;
	case 3: // eye patch
		Part(TEXT("Cube"), FVector(16.4, -5.5, 2), FVector(0.012, 0.075, 0.07), Dark);
		Part(TEXT("Cube"), FVector(14, 0, 6.5), FVector(0.012, 0.26, 0.012), Dark, FRotator(0, 0, 16));
		break;
	default:
		break;
	}
	switch (Face.Hat)
	{
	case 1: // cap
		Part(TEXT("Sphere"), FVector(-1, 0, 9), FVector(0.30, 0.31, 0.17), Cloth);
		Part(TEXT("Cube"), FVector(18, 0, 9.5), FVector(0.14, 0.18, 0.015), Cloth);
		break;
	case 2: // beanie
		Part(TEXT("Sphere"), FVector(-1, 0, 11), FVector(0.31, 0.32, 0.24), Cloth);
		Part(TEXT("Sphere"), FVector(-1, 0, 25), FVector(0.08), Cloth);
		break;
	case 3: // helmet
		Part(TEXT("Sphere"), FVector(-2, 0, 11), FVector(0.37, 0.39, 0.22), Cloth);
		Part(TEXT("Cube"), FVector(0, 0, 9), FVector(0.33, 0.40, 0.018), Cloth);
		for (const double Y : { -15.0, 15.0 }) Part(TEXT("Cube"), FVector(3, Y, -3), FVector(0.015, 0.012, 0.2), Dark);
		break;
	case 4: // headscarf, falling to the shoulders
		Part(TEXT("Sphere"), FVector(-2, 0, 10), FVector(0.33, 0.34, 0.22), Cloth);
		for (const double Y : { -15.0, 15.0 }) Part(TEXT("Cube"), FVector(-2, Y, -4), FVector(0.16, 0.05, 0.30), Cloth);
		break;
	case 5: // wide brim
		Part(TEXT("Cylinder"), FVector(0, 0, 10), FVector(0.52, 0.52, 0.018), Cloth);
		Part(TEXT("Cylinder"), FVector(0, 0, 16), FVector(0.24, 0.24, 0.11), Cloth);
		break;
	default: // bare head: short hair
		Part(TEXT("Sphere"), FVector(-3, 0, 8), FVector(0.29, 0.30, 0.20), Dark);
		break;
	}
}

FTransform AReconEntity::GetHeadTransform() const
{
	return Head ? Head->GetComponentTransform() : GetActorTransform();
}

void AReconEntity::BuildModel()
{
	const FLinearColor Olive(0.07f, 0.075f, 0.04f), Dark(0.015f, 0.015f, 0.017f), White(0.7f, 0.7f, 0.72f);

	auto Wheels = [&](double Length, double Width)
	{
		for (const double X : { -Length, 0.0, Length })
			for (const double Y : { -Width, Width })
				AddPart(TEXT("Cylinder"), FVector(X, Y, 55), FVector(1.1, 1.1, 0.5), Dark, FRotator(0, 0, 90));
	};

	switch (EntityClass)
	{
	case EEntityClass::Tank:
		AddPart(TEXT("Cube"), FVector(0, 0, 120), FVector(6.2, 3.0, 1.1), Olive);
		AddPart(TEXT("Cube"), FVector(0, 175, 70), FVector(6.6, 0.6, 1.1), Dark);
		AddPart(TEXT("Cube"), FVector(0, -175, 70), FVector(6.6, 0.6, 1.1), Dark);
		AddPart(TEXT("Cube"), FVector(-40, 0, 220), FVector(2.8, 2.2, 0.9), Olive);
		AddPart(TEXT("Cylinder"), FVector(260, 0, 225), FVector(0.3, 0.3, 3.8), Dark, FRotator(90, 0, 0));
		AddPart(TEXT("Cylinder"), FVector(-150, 80, 400), FVector(0.1, 0.1, 2.8), Dark);
		break;
	case EEntityClass::Microwave:
		AddPart(TEXT("Cube"), FVector(0, 0, 140), FVector(5.0, 2.4, 1.2), Olive);
		AddPart(TEXT("Cube"), FVector(180, 0, 250), FVector(1.4, 2.3, 1.2), Olive);
		AddPart(TEXT("Cylinder"), FVector(-110, 0, 235), FVector(0.7, 0.7, 0.7), Dark);
		// The flat emitter panel on its mount.
		AddPart(TEXT("Cube"), FVector(-110, 0, 360), FVector(0.3, 2.8, 2.0), Dark, FRotator(40, 0, 0));
		AddPart(TEXT("Cube"), FVector(-96, 0, 372), FVector(0.1, 2.5, 1.7), White, FRotator(40, 0, 0));
		Wheels(170, 130);
		break;
	case EEntityClass::Car:
	{
		const FLinearColor Paints[] = { { 0.55f, 0.55f, 0.57f }, { 0.25f, 0.02f, 0.015f }, { 0.02f, 0.07f, 0.22f }, { 0.05f, 0.055f, 0.05f } };
		const FLinearColor Paint = Paints[Number % UE_ARRAY_COUNT(Paints)];
		AddPart(TEXT("Cube"), FVector(0, 0, 80), FVector(4.3, 1.8, 0.6), Paint);
		AddPart(TEXT("Cube"), FVector(-30, 0, 135), FVector(2.2, 1.7, 0.55), Paint);
		AddPart(TEXT("Cube"), FVector(-30, 0, 140), FVector(2.25, 1.55, 0.35), Dark);
		for (const double X : { -140.0, 140.0 })
			for (const double Y : { -90.0, 90.0 })
				AddPart(TEXT("Cylinder"), FVector(X, Y, 35), FVector(0.7, 0.7, 0.3), Dark, FRotator(0, 0, 90));
		break;
	}
	case EEntityClass::Jammer:
		AddPart(TEXT("Cube"), FVector(0, 0, 140), FVector(5.0, 2.4, 1.2), Olive);
		AddPart(TEXT("Cube"), FVector(180, 0, 250), FVector(1.4, 2.3, 1.2), Olive);
		AddPart(TEXT("Cylinder"), FVector(-120, 0, 380), FVector(0.25, 0.25, 3.6), Dark);
		AddPart(TEXT("Cylinder"), FVector(-120, 0, 570), FVector(2.6, 2.6, 0.12), White, FRotator(35, 0, 0));
		Wheels(170, 130);
		break;
	default: // people are built by BuildPerson
		break;
	}
}

void AReconEntity::MarkSeen()
{
	if (bSeen) return;
	bSeen = true;
	if (AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>()) Mode->NotifySeen(this);
}

void AReconEntity::Strike()
{
	if (bNeutralized) return;
	bNeutralized = true;
	if (Body)
	{
		// The blast takes the floor out from under them.
		Body->SetRelativeRotation(FRotator(-90, 0, 0));
		Body->SetRelativeLocation(FVector(0, 0, 25));
		FloorHeight = 0.0;
		SetActorLocation(FVector(GetPos(), ATerrainActor::Height(GetPos()) + 15));
	}
	else
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
		for (UStaticMeshComponent* Part : Meshes)
		{
			if (UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0)))
			{
				Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.006f, 0.005f, 0.004f)); // burnt out
			}
		}
	}
	if (AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>()) Mode->NotifyNeutralized(this);
}

FString AReconEntity::GetDisplayName() const
{
	return UAVRules::Info(EntityClass).Listing;
}

bool AReconEntity::IsCovered() const
{
	return Town && UAVTown::IsCovered(GetPos(), FloorHeight);
}

FString AReconEntity::GetStatusText() const
{
	if (bNeutralized) return TEXT("NEUTRALIZED");
	if (Town)
	{
		const int32 Level = FMath::RoundToInt32(FloorHeight / UAVTown::StoreyHeight);
		const TCHAR* Cover = IsCovered() ? TEXT(", under cover") : TEXT("");
		return Level > 0 ? FString::Printf(TEXT("Floor %d of a building%s"), Level, Cover) : FString::Printf(TEXT("On foot in town%s"), Cover);
	}
	return UAVRules::Info(EntityClass).Speed > 0 ? TEXT("Moving") : TEXT("Stationary");
}

void AReconEntity::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>();
	if (!Mode || !Mode->IsSortieActive()) return;
	FxTimer -= DeltaTime;

	if (bNeutralized)
	{
		if (!Body && FxTimer <= 0.f) // smoke so disabled machines remain visible in the feed
		{
			FxTimer = 0.25f;
			FX->Emit(GetFocus(), FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 300.f), FLinearColor(0.12f, 0.13f, 0.15f), 160.f, 2.5f);
		}
		return;
	}
	Shoot(DeltaTime);
	if (!Town) Move(DeltaTime);
	else if (EntityClass != EEntityClass::Hostage) WalkTown(DeltaTime);
}

void AReconEntity::Shoot(float DeltaTime)
{
	const FWeapon Weapon = GetWeapon();
	AUAVGameMode* Mode = GetWorld()->GetAuthGameMode<AUAVGameMode>();
	const AUAVPawn* System = Mode ? Mode->GetUAV() : nullptr;
	if (Weapon.Detection <= 0.0 || !System || !System->Flight->IsAirborne() || IsCovered()) return;
	const FVector From = GetFocus(), At = System->GetActorLocation();
	// Only a system passing close, in front of the unit, gets noticed.
	if (!UAVRules::Spots(Weapon, From, GetActorRotation().Yaw, At) || !ATerrainActor::HasLineOfSight(From, At))
	{
		FireTimer = FMath::FRandRange(0.5f, 1.f) * Weapon.Interval; // time to take aim on the next pass
		return;
	}
	FireTimer -= DeltaTime;
	if (FireTimer > 0.f) return;
	FireTimer = Weapon.Interval;

	const bool bHit = FMath::FRand() < Weapon.HitChance;
	const FVector End = bHit ? At : At + FMath::VRand() * 1500.0;
	const FLinearColor Beam = Weapon.bBurnsOut ? FLinearColor(3.f, 10.f, 14.f)
		: EntityClass == EEntityClass::Jammer ? FLinearColor(6.f, 1.f, 12.f) : FLinearColor(14.f, 6.f, 1.f);
	for (int32 i = 1; i <= 40; ++i) // tracer, link attack or microwave pulse
	{
		FX->Emit(FMath::Lerp(From, End, i / 40.0), FVector::ZeroVector, Beam,
			Weapon.bBurnsOut ? 60.f + 6.f * i : 60.f, 0.15f + 0.35f * i / 40.f);
	}
	Mode->NotifyFire(this, bHit);
}

void AReconEntity::WalkTown(float DeltaTime)
{
	if (Pause > 0.f)
	{
		Pause -= DeltaTime;
		for (USceneComponent* Limb : Limbs) Limb->SetRelativeRotation(FRotator::ZeroRotator);
		return;
	}
	const FVector2D Here = GetPos();
	const FVector2D Target = Town->Nodes[ToNode].Pos;
	const double Step = UAVRules::Info(EntityClass).Speed * DeltaTime;
	const double Remaining = FVector2D::Distance(Here, Target);
	const FVector2D Next = Remaining <= Step ? Target : Here + (Target - Here) * (Step / Remaining);
	if (Remaining > 1.0)
	{
		// Climbing or descending a stair is a straight blend between the two floor heights.
		const double Length = FVector2D::Distance(Town->Nodes[FromNode].Pos, Target);
		const double Left = Length > 1.0 ? FVector2D::Distance(Next, Target) / Length : 0.0;
		FloorHeight = FMath::Lerp(Town->Nodes[ToNode].Z, Town->Nodes[FromNode].Z, FMath::Min(Left, 1.0));
		SetActorLocationAndRotation(FVector(Next, ATerrainActor::Height(Next) + 15 + FloorHeight),
			FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(Target.Y - Here.Y, Target.X - Here.X)), 0));
	}
	// Limbs are stored as leg, arm, leg, arm; opposite limbs swing together.
	Walked += Step;
	const double Swing = 34.0 * FMath::Sin(Walked / 32.0);
	for (int32 i = 0; i < Limbs.Num(); ++i)
	{
		Limbs[i]->SetRelativeRotation(FRotator(i == 0 || i == 3 ? Swing : -Swing, 0, 0));
	}

	if (Remaining <= Step)
	{
		// Carry on through the graph; only turn back at dead ends. Linger indoors now and then.
		TArray<int32> Options = Town->Nodes[ToNode].Links;
		if (Options.Num() > 1) Options.Remove(FromNode);
		FromNode = ToNode;
		ToNode = Options[FMath::RandRange(0, Options.Num() - 1)];
		if (Town->Nodes[FromNode].bIndoors && FMath::FRand() < 0.35f) Pause = FMath::FRandRange(2.f, 9.f);
	}
}

void AReconEntity::Move(float DeltaTime)
{
	const double Speed = UAVRules::Info(EntityClass).Speed;
	if (Speed <= 0.0) return;

	const double Step = Speed * 0.8 * DeltaTime;
	const FVector2D Here = GetPos();
	if (FVector2D::Distance(Here, Goal) < 300.0)
	{
		Goal = Home + FVector2D(FMath::FRandRange(-6000.0, 6000.0), FMath::FRandRange(-6000.0, 6000.0));
	}
	const FVector2D Dir = (Goal - Here).GetSafeNormal();
	const FVector2D Next = Here + Dir * Step;
	if (!ATerrainActor::IsLand(Next) || UAVTown::IsInTown(Next, 300.0))
	{
		Goal = Home;
		return;
	}
	SetActorLocationAndRotation(FVector(Next, FMath::Max(ATerrainActor::Height(Next), 0.0)),
		FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)), 0));

	if (FxTimer <= 0.f) // dust
	{
		FxTimer = 0.3f;
		FX->Emit(GetActorLocation() + FVector(-Dir * 500.0, 100.0), FVector(0, 0, 80), FLinearColor(0.12f, 0.09f, 0.05f), 220.f, 1.2f);
	}
}
