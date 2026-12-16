#pragma once

#include "CoreMinimal.h"

class ARanPlayerController;

/**
 * Resolves 100% of MapRegistry.tsv map meshes across /Game/Maps/RanWorld/*
 * and dedicated map folders, computes active map bounds, applies 3-mood lighting
 * (Day / Golden Hour / Night), and automatically spawns/clears grounded night
 * streetlamps + fireflies on Outdoor maps when Night Mode (Mood == 2) is active.
 */
class RANNETBRIDGE_API FRanMapVisualsHelper
{
public:
	struct FMapMeshResolution
	{
		FString TargetKey;
		FString OpaquePath;
		FString AlphaPath;
		FString AltOpaquePath;
		FString AltAlphaPath;
		bool bIsNativeSchool = false;
	};

	static constexpr const TCHAR* AutoReflectionCaptureTag = TEXT("RanAutoReflectionCapture");

	static FMapMeshResolution ResolveMapMeshPaths(const FString& InWldStem, int32 MapMainID, int32 MapSubID);
	static FBox ComputeActiveMapBounds(ARanPlayerController* Controller);
	static void ClearNightLamps(ARanPlayerController* Controller);
	static int32 SpawnNightLampsForActiveMap(ARanPlayerController* Controller, bool bNightActive);
	static void ClearReflectionCaptures(UWorld* World);
	static int32 SpawnReflectionCapturesForActiveMap(ARanPlayerController* Controller);
	static void ApplyLightingMoodState(ARanPlayerController* Controller, int32 Mood);
	static void ApplyDayNightLightingState(ARanPlayerController* Controller, bool bNight);
	static double GetActiveOpaqueMapScaleY(ARanPlayerController* Controller, const FString& ActiveKey, bool bIsNativeSchool);
	static bool ShouldFlipActiveMapY(ARanPlayerController* Controller);
};
