#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Milestone M2 (v4.1.0 Style #3 R2):
 * Deterministic 3D grass & roadside foliage scatter runtime using
 * UHierarchicalInstancedStaticMeshComponent on a transient actor tagged
 * "RanStyle3FoliageActor", with full -Y-scaled Chaos collision support.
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
		const FVector& FocusCenter);

	static void UpdateFoliageVisibilityAndPreset(UWorld* World, int32 QualityLevel, bool bEnabled);

	static void ClearFoliage(UWorld* World);

	static int32 GetActiveGrassInstanceCount(UWorld* World);
};
