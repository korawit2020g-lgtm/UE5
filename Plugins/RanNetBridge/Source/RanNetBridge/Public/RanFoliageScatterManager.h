#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Style #3 Multi-Layer Foliage, Street Decals & Outdoor Ambient Particle Scatter:
 * - GrassHISM (SM_RanGrassCluster_A), ShrubHISM (SM_RanRoadsideShrub_A), FlowerHISM (SM_RanFlowerCluster_A) on RanStyle3FoliageActor
 * - StreetDecalPool (UDecalComponent pool for cracks, puddles, leaves, drain grates) on RanStyle3DecalActor
 * - Outdoor ambient Niagara (NS_Ran_Petals, NS_Ran_DustMotes) at Tier >= 2 on RanStyle3AtmosphereActor
 * - Strict -Y-scaled Chaos collision support & zero indoor/plaza/stall violations
 */
class RANNETBRIDGE_API FRanFoliageScatterManager
{
public:
	static void RebuildFoliageForMap(
		UWorld* World,
		const FString& WldStem,
		bool bIsIndoor,
		int32 QualityLevel,
		bool bEnabled,
		const FBox& MapBounds,
		const FVector& FocusCenter,
		bool bEnableDecals = true,
		bool bEnableAmbientVfx = true);

	static void UpdateFoliageVisibilityAndPreset(
		UWorld* World,
		int32 QualityLevel,
		bool bEnabled,
		bool bEnableDecals = true,
		bool bEnableAmbientVfx = true);

	static void UpdateAmbientParticleAnchor(UWorld* World, const FVector& FocusCenter);

	static void ClearFoliage(UWorld* World);

	static int32 GetActiveGrassInstanceCount(UWorld* World);
	static int32 GetActiveFlowerInstanceCount(UWorld* World);
	static int32 GetActiveDecalCount(UWorld* World);
};
