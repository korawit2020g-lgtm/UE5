#pragma once

#include "CoreMinimal.h"

class ARanPlayerController;
class UWorld;

/**
 * Phase C (v4.5.0) M1B:
 * Runtime LevelEdit (.egp / DXLANDEFF) world effect manager.
 * Reads MapEffectsRegistry.tsv & EffectEgpRegistry.tsv from URanNetBridgeSubsystem,
 * applies RanPosToUnrealPos + ShouldFlipActiveMapY polarity mirroring (including Yaw),
 * binds M_RanLevelEff_Additive / M_RanLevelEff_Alpha + T_Eff_<TextureStem> MIDs,
 * and enforces QualityTier (0..3) emitter & point-light distance culling budgets.
 */
class RANNETBRIDGE_API FRanLevelEffectManager
{
public:
	static void SpawnEffectsForActiveMap(ARanPlayerController* Controller, const FString& WldStem, int32 QualityTier);
	static void ClearEffectsForWorld(UWorld* World);
	static void UpdateEffectBudgetAndDistanceCulling(ARanPlayerController* Controller, const FVector& ViewerLoc, int32 QualityTier);
	static void GetLastAuditStats(int32& OutSpawnedCount, int32& OutCulledCount, int32& OutActiveLights);
	static void GetLastAuditDetail(int32& OutMissingTex, int32& OutMissingMat);
};
