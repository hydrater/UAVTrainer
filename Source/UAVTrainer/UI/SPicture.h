// A render target as a picture. SImage cannot be used: captures leave alpha empty.
#pragma once

#include "Engine/TextureRenderTarget2D.h"
#include "UI/UIStyle.h"
#include "Widgets/SLeafWidget.h"

class SPicture : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPicture) : _Size(150.f) {}
		SLATE_ARGUMENT(float, Size)
		/** Returns null to show a blank frame. */
		SLATE_ARGUMENT(TFunction<UTextureRenderTarget2D*()>, Source)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Size = InArgs._Size;
		Source = InArgs._Source;
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Size, Size); }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
		FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
	{
		UI::FPainter Paint{ Geometry, Out, Layer };
		const FVector2D Area(Geometry.GetLocalSize());
		Paint.Box(FVector2D::ZeroVector, Area, FLinearColor::Black);
		if (UTextureRenderTarget2D* Target = Source ? Source() : nullptr)
		{
			Brush.SetResourceObject(Target);
			++Paint.Layer;
			Paint.Image(FVector2D::ZeroVector, Area, Brush);
		}
		return Paint.Layer;
	}

private:
	TFunction<UTextureRenderTarget2D*()> Source;
	mutable FSlateBrush Brush;
	float Size = 150.f;
};
