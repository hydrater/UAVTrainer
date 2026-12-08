// Shared look of the interface, plus small immediate-mode drawing helpers.
#pragma once

#include "CoreMinimal.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Core/UAVTypes.h"

namespace UI
{
	const FLinearColor Panel(0.006f, 0.014f, 0.018f, 0.96f);
	const FLinearColor PanelLight(0.018f, 0.040f, 0.048f, 1.f);
	const FLinearColor Accent(0.10f, 0.85f, 0.75f);
	const FLinearColor Text(0.62f, 0.80f, 0.80f);
	const FLinearColor Dim(0.22f, 0.34f, 0.36f);
	const FLinearColor Amber(1.f, 0.55f, 0.05f);
	const FLinearColor Red(1.f, 0.12f, 0.08f);
	const FLinearColor Green(0.15f, 0.9f, 0.35f);

	inline FSlateFontInfo Font(int32 Size, const char* Style = "Mono") { return FCoreStyle::GetDefaultFontStyle(Style, Size); }
	inline const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }

	/** Draws into one widget, in its local coordinates. */
	struct FPainter
	{
		const FGeometry& Geometry;
		FSlateWindowElementList& Out;
		int32 Layer;

		void Box(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Color) const
		{
			FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), White(), ESlateDrawEffect::None, Color);
		}
		void Lines(const TArray<FVector2D>& Points, const FLinearColor& Color, float Thickness = 1.f) const
		{
			if (Points.Num() > 1)
			{
				FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Thickness);
			}
		}
		void Line(const FVector2D& A, const FVector2D& B, const FLinearColor& Color, float Thickness = 1.f) const
		{
			Lines({ A, B }, Color, Thickness);
		}
		void Circle(const FVector2D& Center, double Radius, const FLinearColor& Color, float Thickness = 1.f, int32 Segments = 48) const
		{
			TArray<FVector2D> Points;
			Points.Reserve(Segments + 1);
			for (int32 i = 0; i <= Segments; ++i)
			{
				const double A = UE_DOUBLE_TWO_PI * i / Segments;
				Points.Add(Center + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius);
			}
			Lines(Points, Color, Thickness);
		}
		/** A render target stretched over a rectangle. Captures leave alpha empty, so it is ignored. */
		void Image(const FVector2D& Pos, const FVector2D& Size, const FSlateBrush& Brush) const
		{
			FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), &Brush,
				ESlateDrawEffect::IgnoreTextureAlpha);
		}
		void Label(const FVector2D& Pos, const FString& String, const FLinearColor& Color, int32 Size = 9) const
		{
			FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(FVector2D(600, 40), FSlateLayoutTransform(Pos)),
				String, Font(Size), ESlateDrawEffect::None, Color);
		}
	};
}
