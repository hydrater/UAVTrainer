// The drone system. Behaviour lives in components; this class only assembles and decorates them.
// Tune values in the BP_UAV Blueprint.
#pragma once

#include "GameFramework/Pawn.h"
#include "Core/UAVTypes.h"
#include "UAVPawn.generated.h"

class UAbilityComponent;
class UAudioComponent;
class UFlightComponent;
class UParticleFXComponent;
class UReconSensorComponent;
class USceneCaptureComponent2D;

UCLASS()
class AUAVPawn : public APawn
{
	GENERATED_BODY()
public:
	AUAVPawn();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** The airframe breaks up where it is. */
	void PlayShotDown();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "UAV") TObjectPtr<UFlightComponent> Flight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "UAV") TObjectPtr<UReconSensorComponent> Sensor;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "UAV") TObjectPtr<UAbilityComponent> Abilities;

private:
	UStaticMeshComponent* AddPart(const FName Name, UStaticMesh* Shape, const FVector& Offset, const FVector& Scale, const FRotator& Rotation = FRotator::ZeroRotator);

	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Propeller;
	UPROPERTY(VisibleAnywhere, Category = "UAV") TObjectPtr<USceneCaptureComponent2D> FeedCapture;
	UPROPERTY(VisibleAnywhere, Category = "UAV") TObjectPtr<UParticleFXComponent> Exhaust;
	UPROPERTY(VisibleAnywhere, Category = "UAV") TObjectPtr<UParticleFXComponent> Effects;
	UPROPERTY() TObjectPtr<UAudioComponent> EngineAudio;
};
