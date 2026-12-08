// The gimballed sensor: aims the live camera feed and notes what is in the picture.
#pragma once

#include "Components/ActorComponent.h"
#include "ReconSensorComponent.generated.h"

class AReconEntity;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

UCLASS(ClassGroup = "UAV", meta = (BlueprintSpawnableComponent))
class UReconSensorComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UReconSensorComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Wires up the scene capture owned by the aircraft and creates the feed texture. */
	void SetCapture(USceneCaptureComponent2D* InCapture);

	UTextureRenderTarget2D* GetFeed() const { return Feed; }
	USceneCaptureComponent2D* GetCapture() const { return Capture; }
	FVector GetAimPoint() const { return AimPoint; }
	float GetFov() const;
	int32 GetZoom() const { return Zoom; }
	static constexpr int32 Zooms = 4, CloseZoom = Zooms - 1; // the last one is close enough to read a face
	void CycleZoom() { Zoom = (Zoom + 1) % Zooms; }
	void SetZoom(int32 NewZoom) { Zoom = FMath::Clamp(NewZoom, 0, CloseZoom); }
	/** Thermal sees into roofed rooms; the day camera cannot. */
	void SetThermal(bool bOn);
	bool IsThermal() const { return bThermal; }
	/** True while the feed shows a diving system's nose camera. */
	bool IsStrikeCam() const { return bStrikeCam; }
	/** Inside a jammer's range: the picture breaks up. */
	bool IsJammed() const { return bJammed; }

	/** When set, the gimbal holds this contact. */
	TWeakObjectPtr<AReconEntity> Track;

private:
	FVector DesiredAim() const;

	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Capture;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Feed;
	FVector AimPoint = FVector::ZeroVector;
	int32 Zoom = 0; // wide, so a whole town starts in view
	bool bThermal = false;
	bool bStrikeCam = false;
	bool bJammed = false;
};
