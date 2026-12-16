#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/**
 * R3 & R4 Style #3 visual configuration state driven by [O] Graphics Settings
 * and active map environment (Day/Night, Indoor/Outdoor, Low-Epic preset).
 */
struct RANNETBRIDGE_API FRanStyle3Settings
{
	bool bGrassFoliageEnabled = true;
	bool bWetRoadPbrEnabled = true;
	bool bMagicCircleVfxEnabled = true;
	bool bVolumetricSunEnabled = true;
	int32 QualityPreset = 2; // 0=Low, 1=Medium, 2=High, 3=Epic
	bool bNightMode = false;
	bool bIsIndoorMap = false;
};

/**
 * Readback snapshot of active Style #3 rendering & magic-circle state for [Style3Audit] telemetry.
 */
struct RANNETBRIDGE_API FRanStyle3VisualState
{
	bool bMpcLoaded = false;
	float WetRoadEnabled = 0.0f;
	float NormalDetailStrength = 0.0f;
	float GrassWindStrength = 0.0f;
	float MagicCircleGlowIntensity = 0.0f;
	float QualityTier = 2.0f;
	bool bVolumetricFogActive = false;
	float VolumetricFogDistance = 0.0f;
	bool bLightShaftsActive = false;
	bool bMagicCircleActive = false;
	float SparksSpawnRateScale = 0.0f;
	int32 Preset = 2;
	bool bNightMode = false;
	bool bIsIndoorMap = false;
};

/**
 * Milestone M3: Coordinator for R3 (Wet Road PBR via MPC_RanVisuals) and R4
 * (Glowing Ground Magic Circle Decal/Mesh + NS_Ran_MagicCircleSparks + HDR Bloom + Volumetric Sun).
 */
class RANNETBRIDGE_API FRanStyle3VisualsManager
{
public:
	static constexpr const TCHAR* MagicCircleTag = TEXT("RanStyle3MagicCircle");
	static constexpr const TCHAR* MagicCircleSparksTag = TEXT("RanStyle3MagicCircleSparks");

	static void ApplyStyle3Visuals(UWorld* World, const FRanStyle3Settings& Settings);

	static void AttachOrUpdateMagicCircle(
		AActor* OwnerActor,
		const FLinearColor& Tint,
		float Scale,
		bool bVisible,
		bool bSpawnSparks,
		int32 QualityPreset,
		double ActorHalfHeight = 52.0);

	static void RemoveMagicCircle(AActor* OwnerActor);

	static FRanStyle3VisualState QueryCurrentVisualState(UWorld* World, AActor* MagicCircleOwner = nullptr);
	static FString GetLastAppliedSummary(UWorld* World = nullptr, AActor* MagicCircleOwner = nullptr);

	static float GetMagicCircleGlowForPreset(int32 QualityPreset, bool bEnabled);
	static float GetSparksSpawnRateForPreset(int32 QualityPreset);
	static float GetVolumetricFogDistanceForPreset(int32 QualityPreset, bool bVolumetricSunEnabled, bool bNightMode, bool bIsIndoorMap);
};
