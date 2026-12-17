#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RanMapPropManager.generated.h"

class ARanPlayerController;
class UWorld;

UCLASS(Transient)
class RANNETBRIDGE_API ARanMapPropsActor : public AActor
{
	GENERATED_BODY()

public:
	ARanMapPropsActor();
};

/**
 * Phase D (v4.6.0) M1B:
 * Runtime Hierarchical Instanced Static Mesh (HISM) prop manager for missing
 * .pie / .pie15 / .pis map props extracted into Content/RanData/MapPropsRegistry.tsv.
 * Groups placements by PropAsset on a transient ARanMapPropsActor (1 HISM draw call per mesh),
 * applies RanPosToUnrealPos + ShouldFlipActiveMapY polarity & Yaw mirroring,
 * enforces positive scale (Abs(Scale)) so normals never invert, and configures
 * CullDistance by QualityTier (Low 4500, Medium 7500, High 12000, Epic 0).
 */
class RANNETBRIDGE_API FRanMapPropManager
{
public:
	static void SpawnPropsForActiveMap(ARanPlayerController* Controller, const FString& WldStem, int32 QualityTier);
	static void ClearPropsForWorld(UWorld* World);
	static void UpdatePropQualityBudget(UWorld* World, int32 QualityTier);
	static void GetLastAuditStats(int32& OutUniqueMeshes, int32& OutInstances, int32& OutMissingAssets);
};
