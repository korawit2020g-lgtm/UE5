#include "RanGraphicsOptimizer.h"
#include "RanPlayerCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "RHI.h"

namespace
{
	struct FRanPresetParams
	{
		const TCHAR* Name;
		int32 PoolMB;
		float ViewDistanceScale;
		int32 SkelLODBias;
		float StaticLODDistanceScale;
		int32 LumenDGI;
		int32 LumenRefl;
		int32 ShadowQuality;
		int32 DistanceFieldShadowing;
		int32 VolumetricFog;
		float ScreenPercentage;
		float PropDist;
		float LootDist;
		float EntityDist;
		float StreetLampDist;
		float GateDist;
		float GrassDensityRatio;
		float NiagaraSpawnRateScale;
		int32 NiagaraQualityLevel;
		int32 VolumetricCloudAllow;
	};

	const FRanPresetParams GRanPresets[4] =
	{
		// Low (0): 512MB, Grass 0%, WetRoadRefl 0, Rain 0, VolCloud 0, VolSun 0, SkillLights 0, Niagara 0.25x
		{ TEXT("Low"),    512,  0.55f, 2, 1.60f, 0, 0, 0, 0, 0,  75.0f,  4500.0f, 3000.0f,  6500.0f,  6000.0f,  9000.0f, 0.00f, 0.25f, 0, 0 },
		// Medium (1): 1024MB, Grass 40%, Niagara 0.50x
		{ TEXT("Medium"), 1024, 0.75f, 1, 1.25f, 1, 1, 3, 0, 1,  85.0f,  7000.0f, 4000.0f,  9000.0f,  8000.0f, 12000.0f, 0.40f, 0.50f, 1, 1 },
		// High (2): 1536MB, Grass 80%, Niagara 0.85x
		{ TEXT("High"),   1536, 1.00f, 0, 1.00f, 1, 1, 5, 1, 1, 100.0f, 10500.0f, 5000.0f, 12000.0f,  9500.0f, 16000.0f, 0.80f, 0.85f, 2, 1 },
		// Epic (3): 2560MB, Grass 100%, Niagara 1.00x
		{ TEXT("Epic"),   2560, 1.25f, 0, 0.75f, 1, 1, 5, 1, 1, 100.0f, 16000.0f, 6500.0f, 16000.0f, 12000.0f, 22000.0f, 1.00f, 1.00f, 3, 1 },
	};

	void SetCVarInt(const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			CVar->Set(Value, ECVF_SetByCode);
		}
	}

	void SetCVarFloat(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			CVar->Set(Value, ECVF_SetByCode);
		}
	}

	int32 GetCVarInt(const TCHAR* Name, int32 DefaultVal)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			return CVar->GetInt();
		}
		return DefaultVal;
	}

	float GetCVarFloat(const TCHAR* Name, float DefaultVal)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			return CVar->GetFloat();
		}
		return DefaultVal;
	}

	int32 NormalizeQualityLevel(int32 QualityLevel)
	{
		if (QualityLevel < 0)
		{
			return 2;
		}
		return FMath::Clamp(QualityLevel, 0, 3);
	}

	bool IsLocalPlayerActor(const AActor* Actor)
	{
		if (!Actor)
		{
			return false;
		}
		if (Actor->IsA<ARanPlayerCharacter>())
		{
			return true;
		}
		if (const UWorld* World = Actor->GetWorld())
		{
			if (const APlayerController* PC = World->GetFirstPlayerController())
			{
				if (PC->GetPawn() == Actor)
				{
					return true;
				}
			}
		}
		return false;
	}

	bool IsMonolithicMapOrSkyComponent(const AActor* Actor, const UStaticMeshComponent* SMC)
	{
		if (!Actor || !SMC)
		{
			return false;
		}
		if (Actor->Tags.Contains(TEXT("RAN_MARKET_MAP")) || Actor->Tags.Contains(TEXT("RAN_EXTRA_MAP")))
		{
			return true;
		}
		if (Actor->GetName().Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase))
		{
			return true;
		}
		const FString CompName = SMC->GetName();
		if (CompName.Equals(TEXT("RanExtraOpaqueComp"), ESearchCase::IgnoreCase)
			|| CompName.Equals(TEXT("RanExtraAlphaComp"), ESearchCase::IgnoreCase))
		{
			return true;
		}
		if (const UStaticMesh* SM = SMC->GetStaticMesh())
		{
			const FString MeshName = SM->GetName();
			if (MeshName.Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase)
				|| MeshName.Equals(TEXT("SM_w_school_01_Tex"), ESearchCase::IgnoreCase)
				|| (MeshName.StartsWith(TEXT("SM_"), ESearchCase::IgnoreCase)
					&& (MeshName.EndsWith(TEXT("_Opaque"), ESearchCase::IgnoreCase)
						|| MeshName.EndsWith(TEXT("_Alpha"), ESearchCase::IgnoreCase))))
			{
				return true;
			}
		}
		if (SMC->Bounds.SphereRadius >= 2500.0f)
		{
			return true;
		}
		return false;
	}

	bool IsStyle3ExemptActor(const AActor* Actor)
	{
		return Actor && (Actor->Tags.Contains(TEXT("RanStyle3FoliageActor"))
			|| Actor->Tags.Contains(TEXT("RanStyle3DecalActor"))
			|| Actor->Tags.Contains(TEXT("RanStyle3AtmosphereActor"))
			|| Actor->Tags.Contains(TEXT("RanStyle3WeatherActor"))
			|| Actor->Tags.Contains(TEXT("RanStyle3MagicCircle"))
			|| Actor->Tags.Contains(TEXT("RanAutoReflectionCapture")));
	}

	bool IsStyle3ExemptComponent(const UActorComponent* Comp)
	{
		if (!Comp)
		{
			return false;
		}
		if (Comp->IsA<UInstancedStaticMeshComponent>())
		{
			return true;
		}
		return Comp->ComponentHasTag(TEXT("RanStyle3MagicCircle")) || Comp->ComponentHasTag(TEXT("RanStyle3MagicCircleSparks"));
	}
}

bool FRanGraphicsOptimizer::bLastNegativeScaleLumenWorkaround = false;
int32 FRanGraphicsOptimizer::LastAppliedQualityLevel = -1;

bool FRanGraphicsOptimizer::IsLumenSupportedByActiveRHI()
{
	if (!GDynamicRHI)
	{
		return false;
	}
	if (GDynamicRHI->GetInterfaceType() == ERHIInterfaceType::D3D11)
	{
		return false;
	}
	return FDataDrivenShaderPlatformInfo::GetSupportsLumenGI(GMaxRHIShaderPlatform);
}

FString FRanGraphicsOptimizer::GetActiveRHILabel()
{
	if (!GDynamicRHI)
	{
		return TEXT("Unknown RHI");
	}
	const ERHIInterfaceType RHIType = GDynamicRHI->GetInterfaceType();
	if (RHIType == ERHIInterfaceType::D3D11)
	{
		return TEXT("DX11 (SM5)");
	}
	if (RHIType == ERHIInterfaceType::D3D12)
	{
		return IsLumenSupportedByActiveRHI()
			? TEXT("DX12 (Lumen SM6)")
			: TEXT("DX12 (SM5)");
	}
	return FString(GDynamicRHI->GetName());
}

void FRanGraphicsOptimizer::ApplyStreamedMapLumenWorkaround(bool bNegativeScaleStreamedMap)
{
	bLastNegativeScaleLumenWorkaround = bNegativeScaleStreamedMap;

	if (IsLumenSupportedByActiveRHI())
	{
		const int32 QL = (LastAppliedQualityLevel >= 0)
			? NormalizeQualityLevel(LastAppliedQualityLevel)
			: ResolveSavedGraphicsPreset(UGameUserSettings::GetGameUserSettings());
		const bool bCurrentPresetLumenDGI = (GRanPresets[QL].LumenDGI != 0);
		const int32 DiffuseAllow = (bCurrentPresetLumenDGI && !bNegativeScaleStreamedMap) ? 1 : 0;

		SetCVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), bCurrentPresetLumenDGI ? 1 : 0);
		SetCVarInt(TEXT("r.Lumen.DiffuseIndirect.Allow"), DiffuseAllow);

		UE_LOG(LogTemp, Display, TEXT("[RanGraphicsOptimizer] StreamedMapLumenWorkaround NegScale=%d PresetQL=%d DGI=%d DiffuseIndirect.Allow=%d"),
			bNegativeScaleStreamedMap ? 1 : 0, QL, bCurrentPresetLumenDGI ? 1 : 0, DiffuseAllow);
	}
	else
	{
		SetCVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), 0);
		SetCVarInt(TEXT("r.Lumen.DiffuseIndirect.Allow"), 0);
	}
}

bool FRanGraphicsOptimizer::IsNegativeScaleLumenWorkaroundActive()
{
	return bLastNegativeScaleLumenWorkaround;
}

FString FRanGraphicsOptimizer::GetPresetName(int32 QualityLevel)
{
	return GRanPresets[NormalizeQualityLevel(QualityLevel)].Name;
}

float FRanGraphicsOptimizer::GetGrassDensityRatio(int32 QualityLevel)
{
	return GRanPresets[NormalizeQualityLevel(QualityLevel)].GrassDensityRatio;
}

float FRanGraphicsOptimizer::GetNiagaraSpawnRateScale(int32 QualityLevel)
{
	return GRanPresets[NormalizeQualityLevel(QualityLevel)].NiagaraSpawnRateScale;
}

int32 FRanGraphicsOptimizer::ResolveSavedGraphicsPreset(const UGameUserSettings* GUS)
{
	if (!GUS)
	{
		return 2;
	}
	const int32 Overall = GUS->GetOverallScalabilityLevel();
	if (Overall >= 0)
	{
		return FMath::Clamp(Overall, 0, 3);
	}
	// Custom ResolutionScale (75/85) causes GetOverallScalabilityLevel() to return -1 on reload;
	// recover persisted tier if ViewDistance, Texture, and Shadow qualities agree within [0..3].
	const int32 ViewDistQ = GUS->GetViewDistanceQuality();
	const int32 TextureQ = GUS->GetTextureQuality();
	const int32 ShadowQ = GUS->GetShadowQuality();
	if (ViewDistQ == TextureQ && TextureQ == ShadowQ && ViewDistQ >= 0 && ViewDistQ <= 3)
	{
		return ViewDistQ;
	}
	return 2;
}

void FRanGraphicsOptimizer::ApplyQualityPreset(UWorld* World, int32 QualityLevel, bool bApplyGameUserSettings, bool bSaveUserSettings)
{
	const int32 QL = NormalizeQualityLevel(QualityLevel);
	LastAppliedQualityLevel = QL;
	const FRanPresetParams& P = GRanPresets[QL];

	if (bApplyGameUserSettings)
	{
		if (UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings())
		{
			GUS->SetOverallScalabilityLevel(QL);
			GUS->SetResolutionScaleValueEx(P.ScreenPercentage);
			GUS->ApplySettings(false);
			if (bSaveUserSettings)
			{
				GUS->SaveSettings();
			}
		}
	}

	// Override both ECVF_SetByScalability and ECVF_SetByProjectSetting with ECVF_SetByCode.
	// Never mutate startup-only r.Shadow.Virtual.Enable at runtime.
	const bool bAllowLumen = IsLumenSupportedByActiveRHI() && (P.LumenDGI != 0);
	const bool bAllowLumenDiffuse = bAllowLumen && !bLastNegativeScaleLumenWorkaround;
	const bool bAllowLumenRefl = bAllowLumen && (P.LumenRefl != 0);
	const int32 AntiAliasingMethod = bAllowLumen ? 4 : ((QL == 0) ? 1 : 2);
	const int32 SSRQuality = QL;
	const int32 MaxCSMCascades = (QL == 0) ? 1 : ((QL == 1) ? 2 : 4);
	const int32 MaxCSMRes = (QL == 0) ? 512 : ((QL == 1) ? 1024 : 2048);
	static constexpr float GShadowDistanceScales[4] = { 0.6f, 0.85f, 1.0f, 1.2f };
	const float ShadowDistanceScale = GShadowDistanceScales[QL];
	const int32 AmbientOcclusionLevels = QL;

	SetCVarInt(TEXT("r.Streaming.PoolSize"), P.PoolMB);
	SetCVarFloat(TEXT("r.ViewDistanceScale"), P.ViewDistanceScale);
	SetCVarInt(TEXT("r.SkeletalMeshLODBias"), P.SkelLODBias);
	SetCVarFloat(TEXT("r.StaticMeshLODDistanceScale"), P.StaticLODDistanceScale);
	SetCVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), bAllowLumen ? 1 : 0);
	SetCVarInt(TEXT("r.ReflectionMethod"), bAllowLumenRefl ? 1 : 2);
	SetCVarInt(TEXT("r.Lumen.DiffuseIndirect.Allow"), bAllowLumenDiffuse ? 1 : 0);
	SetCVarInt(TEXT("r.Lumen.Reflections.Allow"), bAllowLumenRefl ? 1 : 0);
	SetCVarInt(TEXT("r.AntiAliasingMethod"), AntiAliasingMethod);
	SetCVarInt(TEXT("r.SSR.Quality"), SSRQuality);
	SetCVarInt(TEXT("r.Shadow.CSM.MaxCascades"), MaxCSMCascades);
	SetCVarInt(TEXT("r.Shadow.MaxCSMResolution"), MaxCSMRes);
	SetCVarFloat(TEXT("r.Shadow.DistanceScale"), ShadowDistanceScale);
	SetCVarInt(TEXT("r.AmbientOcclusionLevels"), AmbientOcclusionLevels);
	SetCVarInt(TEXT("r.ShadowQuality"), P.ShadowQuality);
	SetCVarInt(TEXT("r.DistanceFieldShadowing"), P.DistanceFieldShadowing);
	SetCVarInt(TEXT("r.VolumetricFog"), P.VolumetricFog);
	SetCVarInt(TEXT("r.VolumetricCloud"), P.VolumetricCloudAllow);
	SetCVarFloat(TEXT("r.ScreenPercentage"), P.ScreenPercentage);
	SetCVarFloat(TEXT("foliage.DensityScale"), P.GrassDensityRatio);
	SetCVarFloat(TEXT("grass.DensityScale"), P.GrassDensityRatio);
	SetCVarFloat(TEXT("r.EmitterSpawnRateScale"), P.NiagaraSpawnRateScale);
	SetCVarInt(TEXT("fx.Niagara.QualityLevel"), P.NiagaraQualityLevel);

	if (World)
	{
		OptimizeWorldActorsAndCulling(World, QL);
	}

	UE_LOG(LogTemp, Display, TEXT("[RanGraphicsOptimizer] RHI=%s Preset=%s (%d) PoolMB=%d ViewDist=%.2f SkelBias=%d StaticScale=%.2f Lumen=%d/%d ReflMethod=%d AA=%d CSM=%d/%d/%.2f AO=%d SSRQ=%d ShadowQ=%d VolCloud=%d Grass=%.2f Niagara=%.2fx ScreenPct=%.0f"),
		*GetActiveRHILabel(), P.Name, QL, P.PoolMB, P.ViewDistanceScale, P.SkelLODBias, P.StaticLODDistanceScale,
		bAllowLumen ? 1 : 0, bAllowLumenRefl ? 1 : 0, bAllowLumenRefl ? 1 : 2, AntiAliasingMethod,
		MaxCSMCascades, MaxCSMRes, ShadowDistanceScale, AmbientOcclusionLevels, SSRQuality,
		P.ShadowQuality, P.VolumetricCloudAllow, P.GrassDensityRatio, P.NiagaraSpawnRateScale, P.ScreenPercentage);
}

void FRanGraphicsOptimizer::OptimizeActor(AActor* Actor, int32 QualityLevel)
{
	if (!Actor)
	{
		return;
	}

	// 0. Style #3 R2 Foliage (HISM) & R4 Magic Circle actors manage their own preset cull distances/materials
	if (IsStyle3ExemptActor(Actor))
	{
		return;
	}

	const int32 QL = NormalizeQualityLevel(QualityLevel);
	LastAppliedQualityLevel = QL;
	const FRanPresetParams& P = GRanPresets[QL];

	// 1. Unconditional Local Player Exemption (hero, gear, weapons, vehicle, wings, pet)
	if (IsLocalPlayerActor(Actor))
	{
		TInlineComponentArray<UPrimitiveComponent*> Prims;
		Actor->GetComponents(Prims);
		for (UPrimitiveComponent* Prim : Prims)
		{
			if (!Prim || IsStyle3ExemptComponent(Prim)) continue;
			Prim->SetCullDistance(0.0f);
			Prim->SetCachedMaxDrawDistance(0.0f);
			Prim->LDMaxDrawDistance = 0.0f;
			if (USkinnedMeshComponent* Skel = Cast<USkinnedMeshComponent>(Prim))
			{
				Skel->OverrideMinLOD(0);
			}
			else if (UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(Prim))
			{
				SMC->bOverrideMinLOD = false;
				SMC->MinLOD = 0;
			}
			Prim->MarkRenderStateDirty();
		}
		return;
	}

	// Classify non-player actor category from tags
	bool bIsStreetLamp = Actor->Tags.Contains(TEXT("RAN_NIGHT_POLE")) || Actor->Tags.Contains(TEXT("RAN_NIGHT_LAMP"));
	bool bIsGate = false;
	bool bIsLoot = false;
	bool bIsEntity = false;
	for (const FName& Tag : Actor->Tags)
	{
		const FString TagStr = Tag.ToString();
		if (TagStr.StartsWith(TEXT("GATE_")))
		{
			bIsGate = true;
		}
		else if (TagStr.StartsWith(TEXT("ITEM_")) || TagStr.StartsWith(TEXT("MONEY_")))
		{
			bIsLoot = true;
		}
		else if (TagStr.StartsWith(TEXT("CROW_")) || TagStr.StartsWith(TEXT("PC_")))
		{
			bIsEntity = true;
		}
	}

	const float TargetDrawDist = bIsStreetLamp
		? P.StreetLampDist
		: (bIsGate ? P.GateDist : (bIsLoot ? P.LootDist : (bIsEntity ? P.EntityDist : P.PropDist)));

	// 2. Static & Skinned Mesh Components
	TInlineComponentArray<UStaticMeshComponent*> StaticComps;
	Actor->GetComponents(StaticComps);
	for (UStaticMeshComponent* SMC : StaticComps)
	{
		if (!SMC || IsStyle3ExemptComponent(SMC)) continue;
		const UStaticMesh* SM = SMC->GetStaticMesh();
		const bool bHasMultiLOD = (SM != nullptr && SM->GetNumLODs() > 1);

		if (IsMonolithicMapOrSkyComponent(Actor, SMC))
		{
			// Unconditionally unculled monolithic map / sky geometry
			SMC->SetCullDistance(0.0f);
			SMC->SetCachedMaxDrawDistance(0.0f);
			SMC->LDMaxDrawDistance = 0.0f;
			if (bHasMultiLOD)
			{
				SMC->bOverrideMinLOD = (QL == 0);
				SMC->MinLOD = (QL == 0) ? 1 : 0;
			}
			else
			{
				SMC->bOverrideMinLOD = false;
				SMC->MinLOD = 0;
			}
			SMC->MarkRenderStateDirty();
		}
		else
		{
			SMC->bAllowCullDistanceVolume = true;
			SMC->SetCullDistance(TargetDrawDist);
			SMC->SetCachedMaxDrawDistance(TargetDrawDist);
			if (bHasMultiLOD)
			{
				SMC->bOverrideMinLOD = (QL == 0);
				SMC->MinLOD = (QL == 0) ? 1 : 0;
			}
			else
			{
				SMC->bOverrideMinLOD = false;
				SMC->MinLOD = 0;
			}
			if (bIsStreetLamp || bIsGate || bIsLoot || (!bIsEntity && SMC->Bounds.SphereRadius < 800.0f))
			{
				SMC->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
			}
			if (bIsStreetLamp)
			{
				SMC->SetCastShadow(false);
			}
			else if (bIsLoot || (!bIsEntity && !bIsGate && SMC->Bounds.SphereRadius < 450.0f))
			{
				SMC->SetCastShadow(QL >= 1);
			}
			SMC->MarkRenderStateDirty();
		}
	}

	TInlineComponentArray<USkinnedMeshComponent*> SkelComps;
	Actor->GetComponents(SkelComps);
	for (USkinnedMeshComponent* Skel : SkelComps)
	{
		if (!Skel) continue;
		Skel->bAllowCullDistanceVolume = true;
		Skel->SetCullDistance(P.EntityDist);
		Skel->SetCachedMaxDrawDistance(P.EntityDist);
		if (Skel->GetNumLODs() > 1)
		{
			Skel->OverrideMinLOD((QL == 0) ? 1 : 0);
		}
		else
		{
			Skel->OverrideMinLOD(0);
		}
		Skel->MarkRenderStateDirty();
	}

	if (bIsLoot || bIsGate)
	{
		TInlineComponentArray<UTextRenderComponent*> TextComps;
		Actor->GetComponents(TextComps);
		for (UTextRenderComponent* TC : TextComps)
		{
			if (!TC) continue;
			TC->bAllowCullDistanceVolume = true;
			TC->SetCullDistance(TargetDrawDist);
			TC->SetCachedMaxDrawDistance(TargetDrawDist);
			TC->MarkRenderStateDirty();
		}
	}

	// 3. Sync Streetlamp Light Draw Distances with Pole Mesh Culling
	if (bIsStreetLamp)
	{
		TInlineComponentArray<ULightComponent*> Lights;
		Actor->GetComponents(Lights);
		for (ULightComponent* LC : Lights)
		{
			if (!LC) continue;
			LC->SetMaxDrawDistance(P.StreetLampDist);
			LC->MaxDistanceFadeRange = FMath::Min(2000.0f, P.StreetLampDist * 0.25f);
			LC->MarkRenderStateDirty();
		}
	}
}

int32 FRanGraphicsOptimizer::OptimizeWorldActorsAndCulling(UWorld* World, int32 QualityLevel)
{
	if (!World)
	{
		return 0;
	}
	const int32 QL = NormalizeQualityLevel(QualityLevel);
	int32 CulledCount = 0;

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor) continue;
		OptimizeActor(Actor, QL);

		TInlineComponentArray<UPrimitiveComponent*> Prims;
		Actor->GetComponents(Prims);
		for (const UPrimitiveComponent* Prim : Prims)
		{
			if (Prim && Prim->LDMaxDrawDistance > 0.0f)
			{
				CulledCount++;
			}
		}
	}
	return CulledCount;
}

FRanGraphicsStats FRanGraphicsOptimizer::GetCurrentStats(UWorld* World)
{
	FRanGraphicsStats Stats;

	const UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings();
	int32 ResolvedPreset = ResolveSavedGraphicsPreset(GUS);
	const int32 PoolMB = GetCVarInt(TEXT("r.Streaming.PoolSize"), 1536);

	// Keep Preset consistent with live PoolSize if GUS wasn't explicitly initialized
	if (!GUS || GUS->GetOverallScalabilityLevel() < 0)
	{
		if (PoolMB <= 512) ResolvedPreset = 0;
		else if (PoolMB <= 1024) ResolvedPreset = 1;
		else if (PoolMB <= 1536) ResolvedPreset = 2;
		else ResolvedPreset = 3;
	}

	const FRanPresetParams& P = GRanPresets[NormalizeQualityLevel(ResolvedPreset)];
	const bool bRhiSupportsLumen = IsLumenSupportedByActiveRHI();
	const int32 ActiveDgiMethod = GetCVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), (bRhiSupportsLumen && P.LumenDGI != 0) ? 1 : 0);

	Stats.Preset = NormalizeQualityLevel(ResolvedPreset);
	Stats.PresetName = P.Name;
	Stats.StreamingPoolMB = PoolMB;
	Stats.ViewDistanceScale = GetCVarFloat(TEXT("r.ViewDistanceScale"), P.ViewDistanceScale);
	Stats.SkeletalMeshLODBias = GetCVarInt(TEXT("r.SkeletalMeshLODBias"), P.SkelLODBias);
	Stats.StaticMeshLODDistanceScale = GetCVarFloat(TEXT("r.StaticMeshLODDistanceScale"), P.StaticLODDistanceScale);
	Stats.bLumenEnabled = bRhiSupportsLumen && (ActiveDgiMethod == 1);
	Stats.ActiveRHILabel = GetActiveRHILabel();
	Stats.PropDrawDistanceUE = P.PropDist;
	Stats.EntityDrawDistanceUE = P.EntityDist;
	Stats.GrassDensityRatio = P.GrassDensityRatio;
	Stats.NiagaraSpawnRateScale = P.NiagaraSpawnRateScale;
	Stats.bVolumetricCloudsAllowed = (P.VolumetricCloudAllow != 0);
	Stats.bWeatherRainAllowed = (Stats.Preset >= 1);
	Stats.bCharRimAndDofAllowed = (Stats.Preset >= 1);

	if (World)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (!Actor) continue;

			TInlineComponentArray<UStaticMeshComponent*> StaticComps;
			Actor->GetComponents(StaticComps);
			for (const UStaticMeshComponent* SMC : StaticComps)
			{
				if (SMC && (SMC->LDMaxDrawDistance > 0.0f || SMC->bOverrideMinLOD))
				{
					Stats.OptimizedStaticMeshCount++;
				}
			}

			TInlineComponentArray<USkinnedMeshComponent*> SkelComps;
			Actor->GetComponents(SkelComps);
			for (const USkinnedMeshComponent* Skel : SkelComps)
			{
				if (Skel && (Skel->LDMaxDrawDistance > 0.0f || Skel->MinLodModel > 0))
				{
					Stats.OptimizedSkelMeshCount++;
				}
			}

			TInlineComponentArray<UPrimitiveComponent*> Prims;
			Actor->GetComponents(Prims);
			for (const UPrimitiveComponent* Prim : Prims)
			{
				if (Prim && Prim->LDMaxDrawDistance > 0.0f)
				{
					Stats.CulledComponentCount++;
				}
			}
		}
	}

	return Stats;
}

FString FRanGraphicsOptimizer::FormatDiagnosticsLog(UWorld* World)
{
	const FRanGraphicsStats S = GetCurrentStats(World);
	const int32 ShadowQ = GetCVarInt(TEXT("r.ShadowQuality"), 5);
	return FString::Printf(
		TEXT("[Step9GraphicsAudit] Preset=%s PoolMB=%d ViewDist=%.2f SkelLODBias=%d StaticLODScale=%.2f LumenGI=%d ShadowQ=%d PropDrawDist=%.0f CulledComps=%d RHI=%s"),
		*S.PresetName,
		S.StreamingPoolMB,
		S.ViewDistanceScale,
		S.SkeletalMeshLODBias,
		S.StaticMeshLODDistanceScale,
		S.bLumenEnabled ? 1 : 0,
		ShadowQ,
		S.PropDrawDistanceUE,
		S.CulledComponentCount,
		*S.ActiveRHILabel);
}

void URanGraphicsOptimizer::ApplyQualityPreset(UObject* WorldContextObject, int32 QualityLevel, bool bApplyGameUserSettings, bool bSaveUserSettings)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	FRanGraphicsOptimizer::ApplyQualityPreset(World, QualityLevel, bApplyGameUserSettings, bSaveUserSettings);
}

int32 URanGraphicsOptimizer::OptimizeWorldActorsAndCulling(UObject* WorldContextObject, int32 QualityLevel)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	return FRanGraphicsOptimizer::OptimizeWorldActorsAndCulling(World, QualityLevel);
}

FRanGraphicsStats URanGraphicsOptimizer::GetCurrentStats(UObject* WorldContextObject)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	return FRanGraphicsOptimizer::GetCurrentStats(World);
}

FString URanGraphicsOptimizer::FormatDiagnosticsLog(UObject* WorldContextObject)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	return FRanGraphicsOptimizer::FormatDiagnosticsLog(World);
}
