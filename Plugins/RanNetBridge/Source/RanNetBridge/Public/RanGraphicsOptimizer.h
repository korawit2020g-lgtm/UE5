#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RanGraphicsOptimizer.generated.h"

class AActor;
class UGameUserSettings;
class UWorld;

UENUM(BlueprintType)
enum class ERanGraphicsPreset : uint8
{
	Low = 0,
	Medium = 1,
	High = 2,
	Epic = 3
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanGraphicsStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	int32 Preset = 2;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	FString PresetName = TEXT("High");

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	int32 StreamingPoolMB = 1536;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	float ViewDistanceScale = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	int32 SkeletalMeshLODBias = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	float StaticMeshLODDistanceScale = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	bool bLumenEnabled = true;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	FString ActiveRHILabel = TEXT("Unknown RHI");

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	float PropDrawDistanceUE = 10500.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	float EntityDrawDistanceUE = 12000.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	int32 OptimizedStaticMeshCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	int32 OptimizedSkelMeshCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	int32 CulledComponentCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	float GrassDensityRatio = 0.8f;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	float NiagaraSpawnRateScale = 0.85f;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	bool bVolumetricCloudsAllowed = true;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	bool bWeatherRainAllowed = true;

	UPROPERTY(BlueprintReadOnly, Category = "RanGraphics")
	bool bCharRimAndDofAllowed = true;
};

/**
 * Step 9 (v3.9.0) & M4 (v4.2.0): UE5 Graphics Preset, Scalability CVar Override, LOD & Distance Culling Optimizer.
 */
class RANNETBRIDGE_API FRanGraphicsOptimizer
{
public:
	static bool IsLumenSupportedByActiveRHI();
	static FString GetActiveRHILabel();
	static void ApplyStreamedMapLumenWorkaround(bool bNegativeScaleStreamedMap);
	static bool IsNegativeScaleLumenWorkaroundActive();
	static FString GetPresetName(int32 QualityLevel);
	static float GetGrassDensityRatio(int32 QualityLevel);
	static float GetNiagaraSpawnRateScale(int32 QualityLevel);
	static int32 ResolveSavedGraphicsPreset(const UGameUserSettings* GUS);
	static void ApplyQualityPreset(UWorld* World, int32 QualityLevel, bool bApplyGameUserSettings = true, bool bSaveUserSettings = false);
	static void OptimizeActor(AActor* Actor, int32 QualityLevel);
	static int32 OptimizeWorldActorsAndCulling(UWorld* World, int32 QualityLevel);
	static FRanGraphicsStats GetCurrentStats(UWorld* World);
	static FString FormatDiagnosticsLog(UWorld* World);

private:
	static bool bLastNegativeScaleLumenWorkaround;
	static int32 LastAppliedQualityLevel;
};

UCLASS()
class RANNETBRIDGE_API URanGraphicsOptimizer : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "RanGraphics")
	static bool IsLumenSupportedByActiveRHI()
	{
		return FRanGraphicsOptimizer::IsLumenSupportedByActiveRHI();
	}

	UFUNCTION(BlueprintPure, Category = "RanGraphics")
	static FString GetActiveRHILabel()
	{
		return FRanGraphicsOptimizer::GetActiveRHILabel();
	}

	UFUNCTION(BlueprintPure, Category = "RanGraphics")
	static int32 ResolveSavedGraphicsPreset(const UGameUserSettings* GUS)
	{
		return FRanGraphicsOptimizer::ResolveSavedGraphicsPreset(GUS);
	}

	UFUNCTION(BlueprintCallable, Category = "RanGraphics", meta = (WorldContext = "WorldContextObject"))
	static void ApplyQualityPreset(UObject* WorldContextObject, int32 QualityLevel, bool bApplyGameUserSettings = true, bool bSaveUserSettings = false);

	UFUNCTION(BlueprintCallable, Category = "RanGraphics")
	static void OptimizeActor(AActor* Actor, int32 QualityLevel)
	{
		FRanGraphicsOptimizer::OptimizeActor(Actor, QualityLevel);
	}

	UFUNCTION(BlueprintCallable, Category = "RanGraphics", meta = (WorldContext = "WorldContextObject"))
	static int32 OptimizeWorldActorsAndCulling(UObject* WorldContextObject, int32 QualityLevel);

	UFUNCTION(BlueprintPure, Category = "RanGraphics", meta = (WorldContext = "WorldContextObject"))
	static FRanGraphicsStats GetCurrentStats(UObject* WorldContextObject);

	UFUNCTION(BlueprintPure, Category = "RanGraphics", meta = (WorldContext = "WorldContextObject"))
	static FString FormatDiagnosticsLog(UObject* WorldContextObject);
};
