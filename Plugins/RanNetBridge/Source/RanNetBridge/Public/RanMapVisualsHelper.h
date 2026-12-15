#pragma once

#include "CoreMinimal.h"

class ARanPlayerController;

/**
 * Step 4 (v3.4.0): Resolves 100% of MapRegistry.tsv map meshes across /Game/Maps/RanWorld/*
 * and dedicated map folders, computes active map bounds, and automatically spawns/clears
 * grounded night streetlamps on any streamed or native map when Night Mode is active.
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

	static FMapMeshResolution ResolveMapMeshPaths(const FString& InWldStem, int32 MapMainID, int32 MapSubID);
	static FBox ComputeActiveMapBounds(ARanPlayerController* Controller);
	static void ClearNightLamps(ARanPlayerController* Controller);
	static int32 SpawnNightLampsForActiveMap(ARanPlayerController* Controller, bool bNightActive);
	static void ApplyDayNightLightingState(ARanPlayerController* Controller, bool bNight);
	static double GetActiveOpaqueMapScaleY(ARanPlayerController* Controller, const FString& ActiveKey, bool bIsNativeSchool);
	static bool ShouldFlipActiveMapY(ARanPlayerController* Controller);
};
