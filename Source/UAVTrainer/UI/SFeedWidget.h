// Live reconnaissance camera with detection boxes. Click a box to select the contact.
#pragma once

#include "Widgets/SLeafWidget.h"

class AReconEntity;
class AUAVGameMode;

class SFeedWidget : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SFeedWidget) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, AUAVGameMode* InMode);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
		FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(480, 270); }
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	/** Screen position of a contact in this widget, if it is in view. */
	bool Project(const AReconEntity& Entity, const FVector2D& Size, FVector2D& Out) const;

	TWeakObjectPtr<AUAVGameMode> Mode;
	mutable FSlateBrush FeedBrush;
};
