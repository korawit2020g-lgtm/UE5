#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace RanProceduralTextures
{
	inline UTexture2D* CreateTextureFromPixels(int32 Width, int32 Height, const TArray<FColor>& Pixels)
	{
		UTexture2D* Tex = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
		if (!Tex) return nullptr;
		Tex->SRGB = true;
		Tex->Filter = TF_Bilinear;
		Tex->AddressX = TA_Wrap;
		Tex->AddressY = TA_Wrap;

		FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
		Mip.BulkData.Unlock();
		Tex->UpdateResource();
		return Tex;
	}

	/** Rich armored/uniform woven texture with seams, hex/panel lines, and bright trim accents. */
	inline UTexture2D* CreateCharacterArmorTexture(const FLinearColor& Primary, const FLinearColor& Secondary, const FLinearColor& Accent)
	{
		constexpr int32 W = 256, H = 256;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(W * H);

		for (int32 y = 0; y < H; ++y)
		{
			for (int32 x = 0; x < W; ++x)
			{
				const float u = static_cast<float>(x) / W;
				const float v = static_cast<float>(y) / H;

				// Subtle fabric / carbon weave micro-detail
				const float Weave = (((x / 2) + (y / 2)) % 2 == 0) ? 1.04f : 0.94f;
				const float FineNoise = 0.96f + 0.08f * FMath::Sin(x * 0.45f) * FMath::Cos(y * 0.45f);

				// Panel grid & armor seam grooves
				const bool bMajorSeam = (x % 64 < 3) || (y % 64 < 3);
				const bool bTrimStripe = ((x + y) % 64 >= 28 && (x + y) % 64 <= 33);
				const bool bChestBand = (v > 0.42f && v < 0.50f);

				FLinearColor Col = Primary * Weave * FineNoise;
				if ((x / 64 + y / 64) % 2 == 1)
				{
					Col = FMath::Lerp(Primary, Secondary, 0.55f) * Weave;
				}
				if (bTrimStripe || bChestBand)
				{
					Col = FMath::Lerp(Col, Accent, 0.78f);
				}
				if (bMajorSeam)
				{
					Col *= 0.35f;
				}
				Pixels[y * W + x] = Col.ToFColor(true);
			}
		}
		return CreateTextureFromPixels(W, H, Pixels);
	}

	/** Glowing concentric rune circle texture for Warp Gate floor pads. */
	inline UTexture2D* CreateWarpPortalTexture()
	{
		constexpr int32 W = 256, H = 256;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(W * H);

		for (int32 y = 0; y < H; ++y)
		{
			for (int32 x = 0; x < W; ++x)
			{
				const float dx = (static_cast<float>(x) / W) * 2.0f - 1.0f;
				const float dy = (static_cast<float>(y) / H) * 2.0f - 1.0f;
				const float r = FMath::Sqrt(dx * dx + dy * dy);
				const float ang = FMath::Atan2(dy, dx);

				FLinearColor Col(0.03f, 0.08f, 0.14f, 1.0f);
				const bool bOuterRing = (r > 0.84f && r < 0.94f);
				const bool bMidRing = (r > 0.56f && r < 0.63f);
				const bool bInnerRing = (r > 0.24f && r < 0.30f);
				const float Spokes = FMath::Abs(FMath::Sin(ang * 6.0f));
				const bool bRune = (r > 0.63f && r < 0.84f && Spokes > 0.88f);

				if (bOuterRing || bInnerRing)
				{
					Col = FLinearColor(0.15f, 0.95f, 0.75f, 1.0f);
				}
				else if (bMidRing || bRune)
				{
					Col = FLinearColor(0.25f, 0.85f, 1.0f, 1.0f);
				}
				else if (r < 0.24f)
				{
					Col = FLinearColor(0.10f, 0.55f, 0.75f, 1.0f);
				}
				Pixels[y * W + x] = Col.ToFColor(true);
			}
		}
		return CreateTextureFromPixels(W, H, Pixels);
	}

	/** Crisp Gold Coin or Purple-Gold Treasure Chest texture for dropped loot. */
	inline UTexture2D* CreateLootTexture(bool bIsMoney)
	{
		constexpr int32 W = 128, H = 128;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(W * H);

		for (int32 y = 0; y < H; ++y)
		{
			for (int32 x = 0; x < W; ++x)
			{
				if (bIsMoney)
				{
					const float dx = (static_cast<float>(x) / W) * 2.0f - 1.0f;
					const float dy = (static_cast<float>(y) / H) * 2.0f - 1.0f;
					const float r = FMath::Sqrt(dx * dx + dy * dy);
					FLinearColor Col(0.95f, 0.75f, 0.12f, 1.0f);
					if (r > 0.78f && r < 0.90f) Col = FLinearColor(1.0f, 0.92f, 0.45f, 1.0f);
					else if (FMath::Abs(dx) < 0.14f && FMath::Abs(dy) < 0.45f) Col = FLinearColor(0.65f, 0.42f, 0.04f, 1.0f);
					Pixels[y * W + x] = Col.ToFColor(true);
				}
				else
				{
					const bool bBorder = (x < 12 || x >= W - 12 || y < 12 || y >= H - 12);
					const bool bBand = (FMath::Abs(x - W / 2) < 7 || FMath::Abs(y - H / 2) < 7);
					FLinearColor Col = (bBorder || bBand)
						? FLinearColor(0.96f, 0.78f, 0.22f, 1.0f)
						: FLinearColor(0.42f, 0.12f, 0.65f, 1.0f);
					Pixels[y * W + x] = Col.ToFColor(true);
				}
			}
		}
		return CreateTextureFromPixels(W, H, Pixels);
	}

	/** Create a Dynamic Material Instance from M_RAN_Opaque bound with a custom UTexture2D. */
	inline UMaterialInstanceDynamic* CreateTexturedMaterial(UObject* Outer, UTexture2D* Tex, const FLinearColor& FallbackColor)
	{
		if (UMaterialInterface* RanOpaque = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Maps/RanTest/Materials/M_RAN_Opaque.M_RAN_Opaque")))
		{
			if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(RanOpaque, Outer))
			{
				if (Tex)
				{
					MID->SetTextureParameterValue(TEXT("BaseColorTex"), Tex);
				}
				return MID;
			}
		}
		if (UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, Outer))
			{
				MID->SetVectorParameterValue(TEXT("Color"), FallbackColor);
				return MID;
			}
		}
		return nullptr;
	}
}
