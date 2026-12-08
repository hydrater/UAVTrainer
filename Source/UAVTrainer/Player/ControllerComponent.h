// What the handheld controller sees: a live bird's-eye camera over the real 3D world for the GPS
// screen, and a close-up capture of the target's face for the briefing photo.
#pragma once

#include "Components/ActorComponent.h"
#include "ControllerComponent.generated.h"

class AReconEntity;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

UCLASS()
class UControllerComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UControllerComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void SetOpen(bool bInOpen) { bOpen = bInOpen; }
	bool IsOpen() const { return bOpen; }

	// GPS screen (square, north up)
	void CentreOn(const FVector2D& Point, double HalfWidth);
	void Pan(const FVector2D& DeltaUV);
	/** Zooms about a point of the screen; below one zooms in. */
	void Zoom(float Factor, const FVector2D& UV);
	double GetHalfWidth() const { return HalfWidth; }
	/** World point under a screen position. */
	bool Pick(const FVector2D& UV, FVector2D& OutGround) const;
	/** Screen position of a world point, 0..1 when on screen. */
	bool Project(const FVector& World, FVector2D& OutUV) const;

	UTextureRenderTarget2D* GetMap() const { return Map; }
	UTextureRenderTarget2D* GetTargetPhoto() const { return TargetPhoto; }

private:
	void Aim();
	void Photograph(const AReconEntity* Entity, UTextureRenderTarget2D* Into);
	USceneCaptureComponent2D* MakeCapture(const TCHAR* Name);

	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> MapCapture;
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> FaceCapture;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Map;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> TargetPhoto;
	FVector2D Centre = FVector2D::ZeroVector;
	double HalfWidth = 200000.0;
	float PhotoTimer = 0.f;
	bool bOpen = false;
};
