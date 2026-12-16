#pragma once

#include "CoreMinimal.h"

class AActor;
class UDirectionalLightComponent;
class UWorld;
struct FPostProcessSettings;

/**
 * Style #3 visual configuration state driven by [O] Graphics Settings
 * and active map environment (Day/GoldenHour/Night, Weather Rain, Clouds, Indoor/Outdoor, Low-Epic preset).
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

	// v4.2.0 M1 extensions
	int32 LightingMood = 0; // 0=Day, 1=Golden Hour, 2=Night
	bool bWeatherRainEnabled = false;
	bool bCharRimAndDofEnabled = true;
	bool bCloudShadowsEnabled = true;
	bool bAudioMuted = false;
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

	// v4.2.0 M1 extensions
	int32 LightingMood = 0;
	float WeatherRainIntensity = 0.0f;
	float NightEmissiveIntensity = 0.0f;
	float MacroVariationStrength = 0.0f;
	float CharRimLightStrength = 0.0f;
	bool bWeatherRainActive = false;
	bool bVolumetricCloudsActive = false;
	bool bCharRimActive = false;
};

/**
 * Coordinator for Style #3 Sky/Atmosphere/VolumetricCloud/Rain, Wet Road PBR via MPC_RanVisuals,
 * ACES Filmic PP, and Glowing Ground Magic Circle + NS_Ran_MagicCircleSparks.
 */
class RANNETBRIDGE_API FRanStyle3VisualsManager
{
public:
	static constexpr const TCHAR* MagicCircleTag = TEXT("RanStyle3MagicCircle");
	static constexpr const TCHAR* MagicCircleSparksTag = TEXT("RanStyle3MagicCircleSparks");
	static constexpr const TCHAR* WeatherActorTag = TEXT("RanStyle3WeatherActor");

	static bool IsSkySphereActor(const AActor* Actor);

	static void ApplyStyle3Visuals(UWorld* World, const FRanStyle3Settings& Settings);
	static void ApplyDX11SkyLightFill(UWorld* World, int32 LightingMood, bool bIsRaining, bool bIsIndoorMap);
	static void ApplyDX11DirectionalLightCSM(UDirectionalLightComponent* DLC);
	static void ApplyDX11PostProcessLookdev(FPostProcessSettings& PPS, bool bIsRaining, bool bIsIndoorMap);
	static void RefreshWorldReflectionCaptures(UWorld* World);

	static void UpdateRainFollowTarget(UWorld* World, const FVector& TargetWorldLoc);
	static void ClearWeatherActors(UWorld* World);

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
