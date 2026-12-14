#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

struct FRanMinimapBlip
{
	FVector2D RelativeOffsetUE = FVector2D::ZeroVector;
	FLinearColor Color = FLinearColor::Yellow;
	float Size = 5.0f;
	bool bIsTarget = false;
};

/**
 * High-FPS real-time vector Radar Minimap rendered via Slate OnPaint.
 * Displays Player heading, Remote Players (Cyan), NPCs/Mobs (Orange),
 * Selected Target (Red), Dropped Loot (Gold/Purple), and Compass (N/S/E/W).
 */
class SRanMinimapWidget : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SRanMinimapWidget) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		SetCanTick(false);
	}

	void UpdateRadarData(float InPlayerYawDeg, float InWorldRadiusUE, const TArray<FRanMinimapBlip>& InBlips)
	{
		PlayerYawDeg = InPlayerYawDeg;
		WorldRadiusUE = FMath::Max(InWorldRadiusUE, 500.0f);
		Blips = InBlips;
	}

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(128.0f, 128.0f);
	}

	virtual int32 OnPaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override
	{
		const FVector2D Size = AllottedGeometry.GetLocalSize();
		const FVector2D Center = Size * 0.5f;
		const float Radius = FMath::Min(Size.X, Size.Y) * 0.46f;
		const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");

		// Authentic RAN Online circular dark compass disc (rendered with radial segments)
		auto DrawCircleLines = [&](float R, const FLinearColor& Col, float Thickness, int32 LayerOffset = 1)
		{
			TArray<FVector2D> Pts;
			constexpr int32 Segs = 40;
			Pts.Reserve(Segs + 1);
			for (int32 i = 0; i <= Segs; ++i)
			{
				const float Ang = (static_cast<float>(i) / Segs) * 2.0f * PI;
				Pts.Add(Center + FVector2D(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R));
			}
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + LayerOffset, AllottedGeometry.ToPaintGeometry(), Pts, ESlateDrawEffect::None, Col, true, Thickness);
		};

		// Deep true-black translucent circular fill (sRGB-accurate!)
		const FLinearColor DeepDiscCol = FLinearColor::FromSRGBColor(FColor(10, 12, 15, 200));
		for (int32 r = 2; r < static_cast<int32>(Radius); r += 4)
		{
			DrawCircleLines(static_cast<float>(r), DeepDiscCol, 4.5f, 0);
		}

		// Metallic silver-grey double outer bezel (exact RAN compass rim)
		DrawCircleLines(Radius + 1.5f, FLinearColor::FromSRGBColor(FColor(8, 8, 10, 245)), 2.5f, 1);
		DrawCircleLines(Radius, FLinearColor::FromSRGBColor(FColor(158, 162, 170, 235)), 1.8f, 1);
		DrawCircleLines(Radius - 2.0f, FLinearColor::FromSRGBColor(FColor(52, 56, 62, 220)), 1.0f, 1);
		DrawCircleLines(Radius * 0.55f, FLinearColor::FromSRGBColor(FColor(90, 96, 105, 70)), 1.0f, 1);

		// Cardinal ticks (N / S / E / W)
		const float TickInner = Radius - 7.0f;
		const float TickOuter = Radius - 1.5f;
		for (int32 d = 0; d < 4; ++d)
		{
			const float Ang = d * HALF_PI;
			const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
			TArray<FVector2D> Tick = { Center + Dir * TickInner, Center + Dir * TickOuter };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Tick, ESlateDrawEffect::None,
				(d == 3) ? FLinearColor(0.95f, 0.25f, 0.25f, 0.95f) : FLinearColor(0.80f, 0.82f, 0.85f, 0.70f), true, 1.5f);
		}

		// Subtle crosshair
		TArray<FVector2D> HLine = { FVector2D(Center.X - Radius + 4.0f, Center.Y), FVector2D(Center.X + Radius - 4.0f, Center.Y) };
		TArray<FVector2D> VLine = { FVector2D(Center.X, Center.Y - Radius + 4.0f), FVector2D(Center.X, Center.Y + Radius - 4.0f) };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), HLine, ESlateDrawEffect::None, FLinearColor(0.50f, 0.52f, 0.56f, 0.18f), true, 1.0f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), VLine, ESlateDrawEffect::None, FLinearColor(0.50f, 0.52f, 0.56f, 0.18f), true, 1.0f);

		// Entity blips
		for (const FRanMinimapBlip& B : Blips)
		{
			FVector2D Norm(B.RelativeOffsetUE.X / WorldRadiusUE, B.RelativeOffsetUE.Y / WorldRadiusUE);
			const float Len = Norm.Size();
			if (Len > 0.90f)
			{
				Norm = (Norm / Len) * 0.90f;
			}
			const FVector2D Pt = Center + Norm * Radius;
			const float Half = B.Size * 0.5f;

			FSlateDrawElement::MakeBox(
				OutDrawElements, LayerId + 2,
				AllottedGeometry.ToPaintGeometry(FVector2D(B.Size, B.Size), FSlateLayoutTransform(Pt - FVector2D(Half, Half))),
				WhiteBrush, ESlateDrawEffect::None,
				B.Color);

			if (B.bIsTarget)
			{
				const float RingSz = B.Size + 5.0f;
				const float RingHalf = RingSz * 0.5f;
				TArray<FVector2D> BoxPts = {
					Pt + FVector2D(-RingHalf, -RingHalf),
					Pt + FVector2D(RingHalf, -RingHalf),
					Pt + FVector2D(RingHalf, RingHalf),
					Pt + FVector2D(-RingHalf, RingHalf),
					Pt + FVector2D(-RingHalf, -RingHalf)
				};
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 3, AllottedGeometry.ToPaintGeometry(), BoxPts, ESlateDrawEffect::None, FLinearColor(1.0f, 0.20f, 0.20f, 0.95f), true, 1.5f);
			}
		}

		// Classic RAN metallic compass needle (heading vector + tail)
		const float Rad = FMath::DegreesToRadians(PlayerYawDeg);
		const FVector2D Dir(FMath::Cos(Rad), FMath::Sin(Rad));
		TArray<FVector2D> HeadingFwd = { Center, Center + Dir * 16.0f };
		TArray<FVector2D> HeadingBack = { Center, Center - Dir * 10.0f };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 4, AllottedGeometry.ToPaintGeometry(), HeadingFwd, ESlateDrawEffect::None, FLinearColor(0.95f, 0.25f, 0.22f, 0.95f), true, 2.2f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 4, AllottedGeometry.ToPaintGeometry(), HeadingBack, ESlateDrawEffect::None, FLinearColor(0.82f, 0.85f, 0.90f, 0.85f), true, 1.8f);

		FSlateDrawElement::MakeBox(
			OutDrawElements, LayerId + 5,
			AllottedGeometry.ToPaintGeometry(FVector2D(5.0f, 5.0f), FSlateLayoutTransform(Center - FVector2D(2.5f, 2.5f))),
			WhiteBrush, ESlateDrawEffect::None,
			FLinearColor(0.95f, 0.96f, 0.98f, 1.0f));

		return LayerId + 6;
	}

private:
	float PlayerYawDeg = 0.0f;
	float WorldRadiusUE = 3500.0f;
	TArray<FRanMinimapBlip> Blips;
};
