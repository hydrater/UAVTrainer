// The controller's GPS screen: the live bird's-eye picture with the route and contacts drawn over it.
// Touch the ground to send the system there. Drag pans, the wheel zooms.
#pragma once

#include "Widgets/SLeafWidget.h"

class AUAVGameMode;

class SGpsWidget : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGpsWidget) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, AUAVGameMode* InMode);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
		FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(600, 600); }
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	/** The map is the largest square that fits, centred. */
	static void Square(const FVector2D& Area, FVector2D& OutCorner, double& OutSide);
	FVector2D ScreenUV(const FGeometry& Geometry, const FPointerEvent& Event) const;

	TWeakObjectPtr<AUAVGameMode> Mode;
	mutable FSlateBrush Brush;
	FVector2D LastUV = FVector2D::ZeroVector;
	double Dragged = 0.0;
};
