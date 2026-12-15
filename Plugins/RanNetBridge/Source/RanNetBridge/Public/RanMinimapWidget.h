#pragma once

#include "CoreMinimal.h"
#include "RanNetBridgeSubsystem.h"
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
 * Shared GLMapAxisInfo coordinate projection helper for World Map [M] & Minimap.
 */
struct FRanMapProjection
{
	static bool ProjectRanToUV(const FRanMapRegistryEntry& Axis, float RanX, float RanZ, FVector2D& OutUV)
	{
		if (FMath::IsNearlyZero(Axis.MapSizeX) || FMath::IsNearlyZero(Axis.MapSizeY))
		{
			return false;
		}
		const float TexLeftU = (Axis.TexW > 1.0f) ? (Axis.PosL / Axis.TexW) : 0.0f;
		const float TexTopV = (Axis.TexH > 1.0f) ? (Axis.PosT / Axis.TexH) : 0.0f;
		const float TexSpanU = (Axis.TexW > 1.0f && Axis.PosW > 1.0f) ? (Axis.PosW / Axis.TexW) : 1.0f;
		const float TexSpanV = (Axis.TexH > 1.0f && Axis.PosH > 1.0f) ? (Axis.PosH / Axis.TexH) : 1.0f;

		const float NormX = (RanX - Axis.MapStartX) / Axis.MapSizeX;
		const float NormY = (Axis.MapSizeY - RanZ + Axis.MapStartY) / Axis.MapSizeY;

		OutUV.X = TexLeftU + NormX * TexSpanU;
		OutUV.Y = TexTopV + NormY * TexSpanV;
		return true;
	}

	static bool ProjectRanToNormalized(const FRanMapRegistryEntry& Axis, float RanX, float RanZ, FVector2D& OutNorm)
	{
		if (FMath::IsNearlyZero(Axis.MapSizeX) || FMath::IsNearlyZero(Axis.MapSizeY))
		{
			return false;
		}
		OutNorm.X = (RanX - Axis.MapStartX) / Axis.MapSizeX;
		OutNorm.Y = (Axis.MapSizeY - RanZ + Axis.MapStartY) / Axis.MapSizeY;
		return true;
	}

	static bool InverseNormalizedToRan(const FRanMapRegistryEntry& Axis, const FVector2D& Norm, float& OutRanX, float& OutRanZ)
	{
		if (FMath::IsNearlyZero(Axis.MapSizeX) || FMath::IsNearlyZero(Axis.MapSizeY))
		{
			return false;
		}
		OutRanX = Axis.MapStartX + Norm.X * Axis.MapSizeX;
		OutRanZ = Axis.MapStartY + Axis.MapSizeY - Norm.Y * Axis.MapSizeY;
		return true;
	}

	static FIntPoint ToMap50Readout(const FRanMapRegistryEntry& Axis, float RanX, float RanZ)
	{
		if (Axis.bHasAxisInfo && !FMath::IsNearlyZero(Axis.MapSizeX) && !FMath::IsNearlyZero(Axis.MapSizeY))
		{
			const int32 MX = FMath::FloorToInt((RanX - Axis.MapStartX) / 50.0f);
			const int32 MY = FMath::FloorToInt((RanZ - Axis.MapStartY) / 50.0f);
			return FIntPoint(MX, MY);
		}
		return FIntPoint(FMath::RoundToInt(RanX / 50.0f), FMath::RoundToInt(RanZ / 50.0f));
	}
};

enum class ERanWorldMapMarkerKind : uint8
{
	Npc = 0,
	Boss = 1,
	Gate = 2,
	Party = 3,
	Monster = 4,
	MoveDest = 5
};

struct FRanWorldMapMarker
{
	ERanWorldMapMarkerKind Kind = ERanWorldMapMarkerKind::Npc;
	FVector RanPos = FVector::ZeroVector;
	FString Label;
	int32 GateID = -1;
	int32 DestMain = -1;
	int32 DestSub = -1;
	int32 CrowMain = 0;
	int32 CrowSub = 0;
};

DECLARE_DELEGATE_ThreeParams(FOnRanWorldMapClicked, const FVector2D& /*NormPos*/, const FRanWorldMapMarker* /*HitMarker*/, bool /*bHasMarker*/);

/**
 * Interactive 2D World Map Canvas [M] rendering the cropped GLMapAxisInfo minimap texture,
 * Boss / NPC / Gate / Party markers, click destination pin, and player heading arrow.
 */
class SRanWorldMapCanvas : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SRanWorldMapCanvas) {}
		SLATE_EVENT(FOnRanWorldMapClicked, OnMapClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		OnMapClicked = InArgs._OnMapClicked;
		SetCanTick(false);
	}

	void SetMapData(
		const FRanMapRegistryEntry& InAxis,
		const TSharedPtr<FSlateBrush>& InMapBrush,
		const FVector& InPlayerRanPos,
		float InPlayerYawDeg,
		const TArray<FRanWorldMapMarker>& InMarkers,
		bool bInHasMoveDest,
		const FVector& InMoveDestRanPos)
	{
		Axis = InAxis;
		MapBrush = InMapBrush;
		PlayerRanPos = InPlayerRanPos;
		PlayerYawDeg = InPlayerYawDeg;
		Markers = InMarkers;
		bHasMoveDest = bInHasMoveDest;
		MoveDestRanPos = InMoveDestRanPos;
	}

	const FRanWorldMapMarker* GetHoveredMarker() const
	{
		return HoveredMarkerIndex >= 0 && Markers.IsValidIndex(HoveredMarkerIndex) ? &Markers[HoveredMarkerIndex] : nullptr;
	}

	FVector2D GetHoveredNormalized() const { return LastHoverNorm; }
	bool IsHovering() const { return bIsHovering; }

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(360.0f, 360.0f);
	}

	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
		const FVector2D Size = MyGeometry.GetLocalSize();
		if (Size.X > 1.0f && Size.Y > 1.0f)
		{
			bIsHovering = true;
			LastHoverNorm = FVector2D(FMath::Clamp(Local.X / Size.X, 0.0f, 1.0f), FMath::Clamp(Local.Y / Size.Y, 0.0f, 1.0f));
			HoveredMarkerIndex = FindNearestMarkerIndex(Local, Size, 12.0f);
		}
		return FReply::Unhandled();
	}

	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override
	{
		bIsHovering = false;
		HoveredMarkerIndex = -1;
	}

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
		{
			const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
			const FVector2D Size = MyGeometry.GetLocalSize();
			if (Size.X > 1.0f && Size.Y > 1.0f)
			{
				const FVector2D Norm(FMath::Clamp(Local.X / Size.X, 0.0f, 1.0f), FMath::Clamp(Local.Y / Size.Y, 0.0f, 1.0f));
				const int32 HitIdx = FindNearestMarkerIndex(Local, Size, 13.0f);
				if (HitIdx >= 0 && Markers.IsValidIndex(HitIdx))
				{
					OnMapClicked.ExecuteIfBound(Norm, &Markers[HitIdx], true);
				}
				else
				{
					OnMapClicked.ExecuteIfBound(Norm, nullptr, false);
				}
			}
			return FReply::Handled();
		}
		return FReply::Unhandled();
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
		const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");

		// Background dark frame
		FSlateDrawElement::MakeBox(
			OutDrawElements, LayerId,
			AllottedGeometry.ToPaintGeometry(),
			WhiteBrush, ESlateDrawEffect::None,
			FLinearColor(0.04f, 0.05f, 0.08f, 0.96f));

		if (MapBrush.IsValid())
		{
			FSlateDrawElement::MakeBox(
				OutDrawElements, LayerId + 1,
				AllottedGeometry.ToPaintGeometry(),
				MapBrush.Get(), ESlateDrawEffect::None,
				FLinearColor::White);
		}
		else
		{
			// Subtle coordinate grid fallback when map has no minimap texture
			for (int32 g = 1; g < 8; ++g)
			{
				const float FX = Size.X * (g / 8.0f);
				const float FY = Size.Y * (g / 8.0f);
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(),
					{ FVector2D(FX, 0.0f), FVector2D(FX, Size.Y) }, ESlateDrawEffect::None, FLinearColor(0.25f, 0.30f, 0.38f, 0.45f), true, 1.0f);
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(),
					{ FVector2D(0.0f, FY), FVector2D(Size.X, FY) }, ESlateDrawEffect::None, FLinearColor(0.25f, 0.30f, 0.38f, 0.45f), true, 1.0f);
			}
		}

		auto RanToLocal = [&](const FVector& RP) -> FVector2D
		{
			FVector2D Norm(0.5f, 0.5f);
			if (!FRanMapProjection::ProjectRanToNormalized(Axis, RP.X, RP.Z, Norm))
			{
				Norm.X = (RP.X + 2500.0f) / 5000.0f;
				Norm.Y = 1.0f - ((RP.Z + 2500.0f) / 5000.0f);
			}
			return FVector2D(FMath::Clamp(Norm.X, 0.02f, 0.98f) * Size.X, FMath::Clamp(Norm.Y, 0.02f, 0.98f) * Size.Y);
		};

		// Draw markers (NPC, Monster, Party, Gate, Boss)
		for (int32 i = 0; i < Markers.Num(); ++i)
		{
			const FRanWorldMapMarker& M = Markers[i];
			const FVector2D Pt = RanToLocal(M.RanPos);
			const bool bHover = (i == HoveredMarkerIndex);

			FLinearColor Col = FLinearColor(0.25f, 0.95f, 0.45f, 0.95f);
			float Sz = 6.0f;
			if (M.Kind == ERanWorldMapMarkerKind::Boss)
			{
				Col = FLinearColor(1.0f, 0.24f, 0.78f, 1.0f);
				Sz = 9.5f;
			}
			else if (M.Kind == ERanWorldMapMarkerKind::Gate)
			{
				Col = FLinearColor(0.15f, 0.96f, 0.92f, 1.0f);
				Sz = 9.0f;
			}
			else if (M.Kind == ERanWorldMapMarkerKind::Party)
			{
				Col = FLinearColor(0.28f, 0.65f, 1.0f, 1.0f);
				Sz = 7.0f;
			}
			else if (M.Kind == ERanWorldMapMarkerKind::Monster)
			{
				Col = FLinearColor(0.96f, 0.50f, 0.14f, 0.85f);
				Sz = 4.5f;
			}
			if (bHover) Sz += 3.0f;

			// Dark outline + fill box
			FSlateDrawElement::MakeBox(
				OutDrawElements, LayerId + 2,
				AllottedGeometry.ToPaintGeometry(FVector2D(Sz + 2.0f, Sz + 2.0f), FSlateLayoutTransform(Pt - FVector2D((Sz + 2.0f) * 0.5f, (Sz + 2.0f) * 0.5f))),
				WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
			FSlateDrawElement::MakeBox(
				OutDrawElements, LayerId + 3,
				AllottedGeometry.ToPaintGeometry(FVector2D(Sz, Sz), FSlateLayoutTransform(Pt - FVector2D(Sz * 0.5f, Sz * 0.5f))),
				WhiteBrush, ESlateDrawEffect::None, Col);

			if (M.Kind == ERanWorldMapMarkerKind::Gate || M.Kind == ERanWorldMapMarkerKind::Boss)
			{
				const float R = Sz * 0.85f;
				TArray<FVector2D> Ring = {
					Pt + FVector2D(-R, -R), Pt + FVector2D(R, -R),
					Pt + FVector2D(R, R), Pt + FVector2D(-R, R), Pt + FVector2D(-R, -R)
				};
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 4, AllottedGeometry.ToPaintGeometry(), Ring, ESlateDrawEffect::None,
					M.Kind == ERanWorldMapMarkerKind::Boss ? FLinearColor(1.0f, 0.84f, 0.15f, 0.95f) : FLinearColor(0.85f, 1.0f, 1.0f, 0.95f), true, 1.3f);
			}
		}

		// Click-to-move destination flag
		if (bHasMoveDest)
		{
			const FVector2D DstPt = RanToLocal(MoveDestRanPos);
			TArray<FVector2D> CrossA = { DstPt + FVector2D(-6.0f, -6.0f), DstPt + FVector2D(6.0f, 6.0f) };
			TArray<FVector2D> CrossB = { DstPt + FVector2D(-6.0f, 6.0f), DstPt + FVector2D(6.0f, -6.0f) };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 4, AllottedGeometry.ToPaintGeometry(), CrossA, ESlateDrawEffect::None, FLinearColor(1.0f, 0.92f, 0.25f, 0.98f), true, 2.0f);
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 4, AllottedGeometry.ToPaintGeometry(), CrossB, ESlateDrawEffect::None, FLinearColor(1.0f, 0.92f, 0.25f, 0.98f), true, 2.0f);
		}

		// Local Player marker & heading arrow
		const FVector2D PlayerPt = RanToLocal(PlayerRanPos);
		const float Rad = FMath::DegreesToRadians(PlayerYawDeg);
		const FVector2D Dir(FMath::Cos(Rad), FMath::Sin(Rad));
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 5, AllottedGeometry.ToPaintGeometry(),
			{ PlayerPt, PlayerPt + Dir * 14.0f }, ESlateDrawEffect::None, FLinearColor(1.0f, 0.25f, 0.25f, 1.0f), true, 2.2f);
		FSlateDrawElement::MakeBox(
			OutDrawElements, LayerId + 6,
			AllottedGeometry.ToPaintGeometry(FVector2D(9.0f, 9.0f), FSlateLayoutTransform(PlayerPt - FVector2D(4.5f, 4.5f))),
			WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.0f, 0.0f, 0.0f, 0.95f));
		FSlateDrawElement::MakeBox(
			OutDrawElements, LayerId + 7,
			AllottedGeometry.ToPaintGeometry(FVector2D(7.0f, 7.0f), FSlateLayoutTransform(PlayerPt - FVector2D(3.5f, 3.5f))),
			WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.20f, 0.95f, 1.0f, 1.0f));

		return LayerId + 8;
	}

private:
	int32 FindNearestMarkerIndex(const FVector2D& LocalPos, const FVector2D& Size, float MaxDistPx) const
	{
		int32 BestIdx = -1;
		float BestDistSq = MaxDistPx * MaxDistPx;
		for (int32 i = 0; i < Markers.Num(); ++i)
		{
			const FRanWorldMapMarker& M = Markers[i];
			FVector2D Norm(0.5f, 0.5f);
			if (!FRanMapProjection::ProjectRanToNormalized(Axis, M.RanPos.X, M.RanPos.Z, Norm))
			{
				Norm.X = (M.RanPos.X + 2500.0f) / 5000.0f;
				Norm.Y = 1.0f - ((M.RanPos.Z + 2500.0f) / 5000.0f);
			}
			const FVector2D Pt(FMath::Clamp(Norm.X, 0.02f, 0.98f) * Size.X, FMath::Clamp(Norm.Y, 0.02f, 0.98f) * Size.Y);
			const float DistSq = FVector2D::DistSquared(LocalPos, Pt);
			// Prioritize Gate/Boss over generic NPC if overlapping
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				BestIdx = i;
			}
		}
		return BestIdx;
	}

	FRanMapRegistryEntry Axis;
	TSharedPtr<FSlateBrush> MapBrush;
	FVector PlayerRanPos = FVector::ZeroVector;
	float PlayerYawDeg = 0.0f;
	TArray<FRanWorldMapMarker> Markers;
	bool bHasMoveDest = false;
	FVector MoveDestRanPos = FVector::ZeroVector;
	FOnRanWorldMapClicked OnMapClicked;
	bool bIsHovering = false;
	FVector2D LastHoverNorm = FVector2D(0.5f, 0.5f);
	int32 HoveredMarkerIndex = -1;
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

		const FLinearColor DeepDiscCol = FLinearColor::FromSRGBColor(FColor(10, 12, 15, 200));
		for (int32 r = 2; r < static_cast<int32>(Radius); r += 4)
		{
			DrawCircleLines(static_cast<float>(r), DeepDiscCol, 4.5f, 0);
		}

		DrawCircleLines(Radius + 1.5f, FLinearColor::FromSRGBColor(FColor(8, 8, 10, 245)), 2.5f, 1);
		DrawCircleLines(Radius, FLinearColor::FromSRGBColor(FColor(158, 162, 170, 235)), 1.8f, 1);
		DrawCircleLines(Radius - 2.0f, FLinearColor::FromSRGBColor(FColor(52, 56, 62, 220)), 1.0f, 1);
		DrawCircleLines(Radius * 0.55f, FLinearColor::FromSRGBColor(FColor(90, 96, 105, 70)), 1.0f, 1);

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

		TArray<FVector2D> HLine = { FVector2D(Center.X - Radius + 4.0f, Center.Y), FVector2D(Center.X + Radius - 4.0f, Center.Y) };
		TArray<FVector2D> VLine = { FVector2D(Center.X, Center.Y - Radius + 4.0f), FVector2D(Center.X, Center.Y + Radius - 4.0f) };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), HLine, ESlateDrawEffect::None, FLinearColor(0.50f, 0.52f, 0.56f, 0.18f), true, 1.0f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), VLine, ESlateDrawEffect::None, FLinearColor(0.50f, 0.52f, 0.56f, 0.18f), true, 1.0f);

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
