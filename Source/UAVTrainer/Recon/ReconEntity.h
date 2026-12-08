// A simulated unit on the ground. People walk the streets and rooms of a town; machines roam outside it.
#pragma once

#include "GameFramework/Actor.h"
#include "Core/Missions.h"
#include "Core/UAVRules.h"
#include "ReconEntity.generated.h"

class UParticleFXComponent;
struct FTown;

UCLASS()
class AReconEntity : public AActor
{
	GENERATED_BODY()
public:
	AReconEntity();
	virtual void Tick(float DeltaTime) override;

	/** Call once, straight after spawning. */
	void Init(const FSpawn& Spawn, const FVector2D& Position, int32 InNumber);
	/** Places a person on a node of a town's walking graph. Use instead of a position for people. */
	void InitPerson(const FSpawn& Spawn, const FTown& InTown, int32 Node, int32 InNumber);

	/** The camera has had it in view: it stays on the controller's books. */
	void MarkSeen();
	bool IsSeen() const { return bSeen; }
	/** Caught in a blast: people fall, vehicles are disabled. */
	void Strike();

	UFUNCTION(BlueprintPure, Category = "Recon") EEntityClass GetEntityClass() const { return EntityClass; }
	UFUNCTION(BlueprintPure, Category = "Recon") FString GetCallsign() const { return FString::Printf(TEXT("C-%02d"), Number); }
	/** HUMANOID or VEHICLE: the controller never says more. */
	UFUNCTION(BlueprintPure, Category = "Recon") FString GetDisplayName() const;
	FString GetStatusText() const;
	bool IsNeutralized() const { return bNeutralized; }
	/** One of the assigned targets. The UI must not reveal this before the unit is down. */
	bool IsTarget() const { return bTarget; }
	FWeapon GetWeapon() const { return UAVRules::Weapon(EntityClass); }
	/** Inside the system camera's picture right now, as set by the sensor. */
	bool IsInView() const { return bInView; }
	void SetInView(bool bNow) { bInView = bNow; }
	int32 GetNumber() const { return Number; }
	/** Humanoids only: the head and everything on it, for the face camera. */
	const TArray<TWeakObjectPtr<UPrimitiveComponent>>& GetHeadParts() const { return HeadParts; }
	FTransform GetHeadTransform() const;
	FVector2D GetPos() const { return FVector2D(GetActorLocation()); }
	/** Aim point for the camera and overlays: a person's head, so a close zoom shows the face. */
	FVector GetFocus() const { return IsPerson() ? GetHeadTransform().GetLocation() : GetActorLocation() + FVector(0, 0, 250); }
	/** Inside a building with a floor overhead. */
	bool IsCovered() const;
	bool IsPerson() const { return UAVRules::IsHumanoid(EntityClass); }

private:
	UStaticMeshComponent* AddPart(const TCHAR* Shape, const FVector& Offset, const FVector& Scale, const FLinearColor& Color,
		const FRotator& Rotation = FRotator::ZeroRotator, USceneComponent* Parent = nullptr);
	USceneComponent* AddPivot(USceneComponent* Parent, const FVector& Offset);
	void BuildModel();
	void BuildPerson();
	void BuildHead();
	void Move(float DeltaTime);
	void WalkTown(float DeltaTime);
	/** Fires on the player's system when it is in reach and there is open sky overhead. */
	void Shoot(float DeltaTime);

	UPROPERTY() TObjectPtr<UParticleFXComponent> FX;
	/** People only: the whole figure, and its swinging limbs. */
	UPROPERTY() TObjectPtr<USceneComponent> Body;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Limbs;

	const FTown* Town = nullptr;
	int32 FromNode = INDEX_NONE;
	int32 ToNode = INDEX_NONE;
	float Pause = 0.f;
	double Walked = 0.0;
	double FloorHeight = 0.0;

	EEntityClass EntityClass = EEntityClass::Guard;
	int32 Number = 0;
	float FxTimer = 0.f;
	bool bNeutralized = false;
	bool bTarget = false;
	bool bInView = false;
	bool bSeen = false;
	FFace Face;
	UPROPERTY() TObjectPtr<USceneComponent> Head;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> HeadParts;
	float FireTimer = 0.f;
	FVector2D Home = FVector2D::ZeroVector;
	FVector2D Goal = FVector2D::ZeroVector;
};
