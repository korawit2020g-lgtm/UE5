#include "RanStyle3VisualsManager.h"

#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/HitResult.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

namespace
{
	const TCHAR* GMpcRanVisualsPath = TEXT("/Game/RanEffects/MPC_RanVisuals.MPC_RanVisuals");
	const TCHAR* GMagicCircleDecalMatPath = TEXT("/Game/RanEffects/M_RanMagicCircle_Decal.M_RanMagicCircle_Decal");
	const TCHAR* GMagicCircleEmissiveMatPath = TEXT("/Game/RanEffects/M_RanMagicCircle_Emissive.M_RanMagicCircle_Emissive");
	const TCHAR* GMagicCircleSparksPath = TEXT("/Game/RanEffects/Niagara/NS_Ran_MagicCircleSparks.NS_Ran_MagicCircleSparks");
	const TCHAR* GPlaneMeshPath = TEXT("/Engine/BasicShapes/Plane.Plane");

	constexpr float GGlowByTier[4] = { 3.0f, 5.5f, 8.0f, 11.0f };
	constexpr float GSparksRateByTier[4] = { 0.30f, 0.65f, 1.00f, 1.50f };
	constexpr float GVolFogDistByTier[4] = { 0.0f, 2500.0f, 4500.0f, 6500.0f };
	constexpr float GLightShaftBloomByTier[4] = { 0.0f, 0.25f, 0.38f, 0.52f };
	constexpr float GDayVolFogExtinctionByTier[4] = { 0.0f, 0.85f, 1.15f, 1.45f };
	constexpr float GDaySunIntensityByTier[4] = { 6.8f, 7.3f, 7.8f, 8.4f };

	FRanStyle3Settings GLastAppliedSettings;
	bool GHasAppliedStyle3 = false;

	bool IsIgnoredFloorTraceActor(const AActor* HitActor, const AActor* OwnerActor)
	{
		if (!HitActor || HitActor == OwnerActor)
		{
			return true;
		}
		if (HitActor->GetName().Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase))
		{
			return true;
		}
		for (const FName& T : HitActor->Tags)
		{
			const FString TS = T.ToString();
			if (TS.StartsWith(TEXT("PC_"))
				|| TS.StartsWith(TEXT("CROW_"))
				|| TS.StartsWith(TEXT("ITEM_"))
				|| TS.StartsWith(TEXT("MONEY_"))
				|| TS.StartsWith(TEXT("GATE_"))
				|| TS == TEXT("RAN_NIGHT_LAMP")
				|| TS == TEXT("RAN_NIGHT_POLE")
				|| TS == TEXT("RanStyle3FoliageActor"))
			{
				return true;
			}
		}
		return false;
	}

	bool TraceMagicCircleFloor(
		UWorld* World,
		const AActor* OwnerActor,
		const FVector& OwnerLoc,
		double ActorHalfHeight,
		double& OutFloorZ,
		FVector& OutEffectiveNormal)
	{
		OutFloorZ = OwnerLoc.Z - ActorHalfHeight;
		OutEffectiveNormal = FVector::UpVector;

		if (!World || !OwnerActor)
		{
			return false;
		}

		const double SafeHalfHeight = FMath::Max(10.0, ActorHalfHeight);
		const double TopZ = OwnerLoc.Z + FMath::Max(25.0, SafeHalfHeight * 0.5);
		const double BotZ = OwnerLoc.Z - SafeHalfHeight - 40.0;
		const double ExpectedFloorZ = OwnerLoc.Z - SafeHalfHeight;

		struct FFloorCand
		{
			double Z = 0.0;
			FVector EffectiveNormal = FVector::UpVector;
			bool bExtraMap = false;
		};
		TArray<FFloorCand> Candidates;

		FCollisionQueryParams Params(SCENE_QUERY_STAT(RanStyle3MagicCircleFloor), true);
		Params.AddIgnoredActor(OwnerActor);
		Params.bReturnFaceIndex = false;

		auto CollectDirection = [&](bool bDownward, ECollisionChannel Channel)
		{
			double CurZ = bDownward ? TopZ : BotZ;
			const double EndZ = bDownward ? BotZ : TopZ;
			constexpr int32 MaxSteps = 6;

			for (int32 Step = 0; Step < MaxSteps; ++Step)
			{
				if (bDownward ? (CurZ <= EndZ + 0.5) : (CurZ >= EndZ - 0.5))
				{
					break;
				}

				TArray<FHitResult> Hits;
				World->LineTraceMultiByChannel(
					Hits,
					FVector(OwnerLoc.X, OwnerLoc.Y, CurZ),
					FVector(OwnerLoc.X, OwnerLoc.Y, EndZ),
					Channel,
					Params);
				if (Hits.Num() == 0)
				{
					break;
				}

				bool bHadBlocking = false;
				double NextStepZ = CurZ;
				for (const FHitResult& Hit : Hits)
				{
					if (!Hit.bBlockingHit)
					{
						continue;
					}

					const double HitZ = Hit.ImpactPoint.Z;
					if (!bHadBlocking)
					{
						bHadBlocking = true;
						NextStepZ = HitZ;
					}
					else
					{
						NextStepZ = bDownward ? FMath::Min(NextStepZ, HitZ) : FMath::Max(NextStepZ, HitZ);
					}

					const AActor* HitActor = Hit.GetActor();
					if (IsIgnoredFloorTraceActor(HitActor, OwnerActor))
					{
						continue;
					}

					const UPrimitiveComponent* HitComp = Hit.GetComponent();
					if (!HitComp)
					{
						continue;
					}

					const bool bNegScale = (HitComp->GetComponentToWorld().GetDeterminant() < 0.0);
					const bool bValidWinding = bDownward
						? (!bNegScale && Hit.ImpactNormal.Z > 0.35f)
						: (bNegScale && Hit.ImpactNormal.Z < -0.35f);
					if (!bValidWinding)
					{
						continue;
					}

					const FVector HitNormal = FVector(Hit.ImpactNormal);
					FVector EffNormal = bNegScale ? -HitNormal : HitNormal;
					EffNormal = EffNormal.GetSafeNormal();
					if (EffNormal.Z < 0.45f)
					{
						continue;
					}

					const bool bExtra = HitActor && HitActor->Tags.Contains(TEXT("RAN_EXTRA_MAP"));
					Candidates.Add({ HitZ, EffNormal, bExtra });
				}

				if (!bHadBlocking)
				{
					break;
				}
				CurZ = bDownward ? FMath::Min(CurZ - 2.0, NextStepZ - 2.0) : FMath::Max(CurZ + 2.0, NextStepZ + 2.0);
			}
		};

		CollectDirection(true, ECC_WorldStatic);
		CollectDirection(false, ECC_WorldStatic);
		CollectDirection(true, ECC_Visibility);
		CollectDirection(false, ECC_Visibility);

		if (Candidates.Num() == 0)
		{
			return false;
		}

		bool bAnyExtra = false;
		for (const FFloorCand& C : Candidates)
		{
			if (C.bExtraMap)
			{
				bAnyExtra = true;
				break;
			}
		}

		bool bFound = false;
		double BestDist = 1e12;
		for (const FFloorCand& C : Candidates)
		{
			if (bAnyExtra && !C.bExtraMap)
			{
				continue;
			}
			const double Dist = FMath::Abs(C.Z - ExpectedFloorZ);
			if (!bFound || Dist < BestDist - 0.5 || (FMath::Abs(Dist - BestDist) <= 0.5 && C.Z > OutFloorZ))
			{
				BestDist = Dist;
				OutFloorZ = C.Z;
				OutEffectiveNormal = C.EffectiveNormal;
				bFound = true;
			}
		}

		return bFound;
	}

	UMaterialInstanceDynamic* EnsureDynamicMaterial(UMaterialInterface* CurrentMat, UMaterialInterface* BaseMat, UObject* Outer, bool& bOutChanged)
	{
		bOutChanged = false;
		if (!BaseMat)
		{
			return nullptr;
		}
		if (UMaterialInstanceDynamic* ExistingMID = Cast<UMaterialInstanceDynamic>(CurrentMat))
		{
			if (ExistingMID->Parent == BaseMat)
			{
				return ExistingMID;
			}
		}
		bOutChanged = true;
		return UMaterialInstanceDynamic::Create(BaseMat, Outer);
	}
}

float FRanStyle3VisualsManager::GetMagicCircleGlowForPreset(int32 QualityPreset, bool bEnabled)
{
	if (!bEnabled)
	{
		return 0.0f;
	}
	const int32 Tier = FMath::Clamp(QualityPreset, 0, 3);
	return GGlowByTier[Tier];
}

float FRanStyle3VisualsManager::GetSparksSpawnRateForPreset(int32 QualityPreset)
{
	const int32 Tier = FMath::Clamp(QualityPreset, 0, 3);
	return GSparksRateByTier[Tier];
}

float FRanStyle3VisualsManager::GetVolumetricFogDistanceForPreset(int32 QualityPreset, bool bVolumetricSunEnabled, bool bNightMode, bool bIsIndoorMap)
{
	const int32 Tier = FMath::Clamp(QualityPreset, 0, 3);
	if (!bVolumetricSunEnabled || Tier == 0 || bIsIndoorMap)
	{
		return 0.0f;
	}
	return GVolFogDistByTier[Tier];
}

void FRanStyle3VisualsManager::ApplyStyle3Visuals(UWorld* World, const FRanStyle3Settings& Settings)
{
	const int32 Tier = FMath::Clamp(Settings.QualityPreset, 0, 3);

	FRanStyle3Settings Normalized = Settings;
	Normalized.QualityPreset = Tier;
	GLastAppliedSettings = Normalized;
	GHasAppliedStyle3 = true;

	if (!World)
	{
		return;
	}

	// 1. Update MPC_RanVisuals scalars (R2 GrassWind, R3 WetRoad/NormalDetail, R4 MagicCircleGlow, QualityTier)
	const float WetRoadVal = (Settings.bWetRoadPbrEnabled && !Settings.bIsIndoorMap) ? 1.0f : 0.0f;
	const float NormalDetailVal = Settings.bWetRoadPbrEnabled ? 1.0f : 0.0f;
	const float GrassWindVal = Settings.bGrassFoliageEnabled ? (0.65f + 0.15f * static_cast<float>(Tier)) : 0.0f;
	const float MagicCircleGlowVal = GetMagicCircleGlowForPreset(Tier, Settings.bMagicCircleVfxEnabled);
	const float QualityTierVal = static_cast<float>(Tier);

	if (UMaterialParameterCollection* MPC = LoadObject<UMaterialParameterCollection>(nullptr, GMpcRanVisualsPath))
	{
		if (UMaterialParameterCollectionInstance* MpcInst = World->GetParameterCollectionInstance(MPC))
		{
			MpcInst->SetScalarParameterValue(TEXT("WetRoadEnabled"), WetRoadVal);
			MpcInst->SetScalarParameterValue(TEXT("NormalDetailStrength"), NormalDetailVal);
			MpcInst->SetScalarParameterValue(TEXT("GrassWindStrength"), GrassWindVal);
			MpcInst->SetScalarParameterValue(TEXT("MagicCircleGlowIntensity"), MagicCircleGlowVal);
			MpcInst->SetScalarParameterValue(TEXT("QualityTier"), QualityTierVal);
		}
	}

	// 2. PostProcessVolume: crisp HDR Bloom for golden magic circle & sunlight highlights without blowing out UI/text
	static constexpr float DayBloomIntensityByTier[4] = { 0.32f, 0.44f, 0.56f, 0.68f };
	static constexpr float NightBloomIntensityByTier[4] = { 0.38f, 0.50f, 0.62f, 0.72f };
	static constexpr float BaseBloomIntensityByTier[4] = { 0.25f, 0.32f, 0.38f, 0.44f };

	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		APostProcessVolume* PPV = *It;
		if (!PPV)
		{
			continue;
		}
		FPostProcessSettings& PPS = PPV->Settings;
		PPS.bOverride_BloomMethod = true;
		PPS.BloomMethod = EBloomMethod::BM_SOG;
		PPS.bOverride_BloomIntensity = true;
		PPS.bOverride_BloomThreshold = true;

		if (Settings.bNightMode)
		{
			PPS.BloomThreshold = 1.12f;
			PPS.BloomIntensity = Settings.bMagicCircleVfxEnabled
				? NightBloomIntensityByTier[Tier]
				: FMath::Max(0.35f, BaseBloomIntensityByTier[Tier]);
		}
		else
		{
			PPS.BloomThreshold = 1.28f;
			PPS.BloomIntensity = (Settings.bMagicCircleVfxEnabled || (Settings.bVolumetricSunEnabled && !Settings.bIsIndoorMap))
				? DayBloomIntensityByTier[Tier]
				: BaseBloomIntensityByTier[Tier];
		}
	}

	// 3. DirectionalLight: volumetric sun shafts & preset intensity scaling (disabled at night, indoors, Low, or toggle OFF)
	const bool bEnableSunShafts = Settings.bVolumetricSunEnabled && !Settings.bNightMode && !Settings.bIsIndoorMap && (Tier >= 1);
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		ADirectionalLight* DirLight = *It;
		if (!DirLight)
		{
			continue;
		}
		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(DirLight->GetLightComponent()))
		{
			DLC->SetLightShaftOverrideDirection(FVector::ZeroVector);
			if (bEnableSunShafts)
			{
				DLC->SetEnableLightShaftOcclusion(true);
				DLC->SetOcclusionMaskDarkness(0.32f);
				DLC->SetOcclusionDepthRange(100000.0f);
				DLC->SetEnableLightShaftBloom(true);
				DLC->SetBloomScale(GLightShaftBloomByTier[Tier]);
				DLC->SetBloomTint(FColor(255, 224, 158, 255));
				DLC->SetBloomThreshold(1.05f);
				DLC->SetBloomMaxBrightness(3.0f);
				DLC->SetIntensity(GDaySunIntensityByTier[Tier]);
			}
			else
			{
				DLC->SetEnableLightShaftOcclusion(false);
				DLC->SetEnableLightShaftBloom(false);
				DLC->SetBloomScale(0.0f);
				if (!Settings.bNightMode)
				{
					DLC->SetIntensity(Settings.bIsIndoorMap ? 5.5f : 7.5f);
				}
			}
		}
	}

	// 4. ExponentialHeightFog: Volumetric Fog distance & golden-day scattering
	const bool bEnableVolFog = Settings.bVolumetricSunEnabled && (Tier >= 1) && !Settings.bIsIndoorMap;
	const float VolFogDistance = GetVolumetricFogDistanceForPreset(Tier, Settings.bVolumetricSunEnabled, Settings.bNightMode, Settings.bIsIndoorMap);
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		AExponentialHeightFog* FogActor = *It;
		if (!FogActor)
		{
			continue;
		}
		if (UExponentialHeightFogComponent* FC = FogActor->GetComponent())
		{
			if (bEnableVolFog)
			{
				FC->SetVolumetricFog(true);
				FC->SetVolumetricFogDistance(VolFogDistance);
				FC->SetVolumetricFogStartDistance(150.0f);
				FC->SetVolumetricFogNearFadeInDistance(200.0f);
				if (!Settings.bNightMode)
				{
					FC->SetVolumetricFogScatteringDistribution(0.55f);
					FC->SetVolumetricFogAlbedo(FColor(255, 236, 198, 255));
					FC->SetVolumetricFogExtinctionScale(GDayVolFogExtinctionByTier[Tier]);
					FC->SetVolumetricFogEmissive(FLinearColor(0.032f, 0.024f, 0.012f));
				}
				else
				{
					FC->SetVolumetricFogScatteringDistribution(0.32f);
					FC->SetVolumetricFogAlbedo(FColor(150, 180, 235, 255));
					FC->SetVolumetricFogExtinctionScale(0.42f);
					FC->SetVolumetricFogEmissive(FLinearColor::Black);
				}
			}
			else
			{
				FC->SetVolumetricFog(false);
				FC->SetVolumetricFogDistance(0.0f);
				FC->SetVolumetricFogScatteringDistribution(0.2f);
				FC->SetVolumetricFogEmissive(FLinearColor::Black);
			}
		}
	}
}

void FRanStyle3VisualsManager::AttachOrUpdateMagicCircle(
	AActor* OwnerActor,
	const FLinearColor& Tint,
	float Scale,
	bool bVisible,
	bool bSpawnSparks,
	int32 QualityPreset,
	double ActorHalfHeight)
{
	if (!OwnerActor || !IsValid(OwnerActor))
	{
		return;
	}
	UWorld* World = OwnerActor->GetWorld();
	USceneComponent* RootComp = OwnerActor->GetRootComponent();
	if (!World || !RootComp)
	{
		return;
	}

	UDecalComponent* DecalComp = nullptr;
	UStaticMeshComponent* MeshComp = nullptr;
	UNiagaraComponent* SparksComp = nullptr;

	TInlineComponentArray<UActorComponent*> AllComps;
	OwnerActor->GetComponents(AllComps);
	for (UActorComponent* Comp : AllComps)
	{
		if (!IsValid(Comp))
		{
			continue;
		}
		if (Comp->ComponentHasTag(MagicCircleTag))
		{
			if (!DecalComp)
			{
				DecalComp = Cast<UDecalComponent>(Comp);
			}
			if (!MeshComp)
			{
				MeshComp = Cast<UStaticMeshComponent>(Comp);
			}
		}
		else if (Comp->ComponentHasTag(MagicCircleSparksTag))
		{
			if (!SparksComp)
			{
				SparksComp = Cast<UNiagaraComponent>(Comp);
			}
		}
	}

	if (!bVisible)
	{
		if (DecalComp)
		{
			DecalComp->SetVisibility(false);
			DecalComp->SetHiddenInGame(true);
		}
		if (MeshComp)
		{
			MeshComp->SetVisibility(false, true);
			MeshComp->SetHiddenInGame(true);
		}
		if (SparksComp)
		{
			if (SparksComp->IsActive())
			{
				SparksComp->Deactivate();
			}
			SparksComp->SetVisibility(false);
			SparksComp->SetHiddenInGame(true);
		}
		return;
	}

	const int32 Tier = FMath::Clamp(QualityPreset, 0, 3);
	const float ClampedScale = FMath::Clamp(Scale, 0.25f, 4.0f);
	const FVector OwnerLoc = OwnerActor->GetActorLocation();

	const double CapsuleBottomZ = OwnerLoc.Z - ActorHalfHeight;
	double FoundFloorZ = CapsuleBottomZ;
	FVector EffectiveNormal = FVector::UpVector;
	const bool bTraceHit = TraceMagicCircleFloor(World, OwnerActor, OwnerLoc, ActorHalfHeight, FoundFloorZ, EffectiveNormal);

	const double EffectiveGroundZ = bTraceHit ? FMath::Max(FoundFloorZ, CapsuleBottomZ - 2.0) : CapsuleBottomZ;
	const double CircleWorldZ = EffectiveGroundZ + 3.5;
	const FVector ForwardVec = OwnerActor->GetActorForwardVector();
	const FRotator DecalRot = FRotationMatrix::MakeFromXZ(-EffectiveNormal, ForwardVec).Rotator();
	const FRotator MeshRot = FRotationMatrix::MakeFromZX(EffectiveNormal, ForwardVec).Rotator();

	UMaterialInterface* DecalBaseMat = LoadObject<UMaterialInterface>(nullptr, GMagicCircleDecalMatPath);
	UMaterialInterface* EmissiveBaseMat = LoadObject<UMaterialInterface>(nullptr, GMagicCircleEmissiveMatPath);
	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, GPlaneMeshPath);
	UNiagaraSystem* SparksSys = bSpawnSparks ? LoadObject<UNiagaraSystem>(nullptr, GMagicCircleSparksPath) : nullptr;

	// 1. Primary: Slope-aligned Emissive Ground Plane (crisp bright golden rune circle on every surface)
	const bool bUsePrimaryMesh = (EmissiveBaseMat != nullptr) && (PlaneMesh != nullptr);
	if (bUsePrimaryMesh)
	{
		bool bCreatedMesh = false;
		if (!MeshComp)
		{
			MeshComp = NewObject<UStaticMeshComponent>(OwnerActor, TEXT("RanStyle3MagicCircleMesh"));
			if (MeshComp)
			{
				MeshComp->SetupAttachment(RootComp);
				MeshComp->ComponentTags.AddUnique(MagicCircleTag);
				MeshComp->SetStaticMesh(PlaneMesh);
				MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				MeshComp->SetCastShadow(false);
				MeshComp->bReceivesDecals = false;
				MeshComp->SetBoundsScale(4.0f);
				MeshComp->RegisterComponent();
				bCreatedMesh = true;
			}
		}
		if (MeshComp)
		{
			const bool bWasVisible = MeshComp->IsVisible() && !MeshComp->bHiddenInGame;
			if (MeshComp->GetStaticMesh() != PlaneMesh)
			{
				MeshComp->SetStaticMesh(PlaneMesh);
			}
			MeshComp->SetCastShadow(false);
			MeshComp->bReceivesDecals = false;
			MeshComp->SetBoundsScale(4.0f);
			bool bMatChanged = false;
			if (UMaterialInstanceDynamic* MeshMID = EnsureDynamicMaterial(MeshComp->GetMaterial(0), EmissiveBaseMat, OwnerActor, bMatChanged))
			{
				MeshMID->SetVectorParameterValue(TEXT("CircleTint"), Tint);
				MeshMID->SetScalarParameterValue(TEXT("GlowIntensity"), 1.0f);
				if (bMatChanged)
				{
					MeshComp->SetMaterial(0, MeshMID);
				}
			}
			MeshComp->SetUsingAbsoluteScale(true);
			MeshComp->SetWorldScale3D(FVector(2.2f * ClampedScale, 2.2f * ClampedScale, 1.0f));
			MeshComp->SetWorldLocationAndRotation(FVector(OwnerLoc.X, OwnerLoc.Y, CircleWorldZ), MeshRot);
			MeshComp->SetVisibility(true, true);
			MeshComp->SetHiddenInGame(false);

			if (bCreatedMesh || !bWasVisible)
			{
				const FVector MeshLoc = MeshComp->GetComponentLocation();
				UE_LOG(LogTemp, Display,
					TEXT("[Style3MagicCircleDiag] Owner=%s MeshVis=%d Hidden=%d Loc=(%.1f,%.1f,%.1f) FoundZ=%.1f CapBotZ=%.1f Mat=%s"),
					*OwnerActor->GetName(),
					MeshComp->IsVisible() ? 1 : 0,
					MeshComp->bHiddenInGame ? 1 : 0,
					MeshLoc.X, MeshLoc.Y, MeshLoc.Z,
					FoundFloorZ,
					CapsuleBottomZ,
					*GetNameSafe(MeshComp->GetMaterial(0)));
			}
		}
	}
	else if (MeshComp)
	{
		MeshComp->SetVisibility(false, true);
		MeshComp->SetHiddenInGame(true);
	}

	// 2. Fallback: Decal Component only when primary emissive plane material is unavailable (avoids double-ghosting)
	const bool bUseDecalFallback = !bUsePrimaryMesh && (DecalBaseMat != nullptr);
	if (bUseDecalFallback)
	{
		if (!DecalComp)
		{
			DecalComp = NewObject<UDecalComponent>(OwnerActor, TEXT("RanStyle3MagicCircleDecal"));
			if (DecalComp)
			{
				DecalComp->SetupAttachment(RootComp);
				DecalComp->ComponentTags.AddUnique(MagicCircleTag);
				DecalComp->SortOrder = 2;
				DecalComp->FadeScreenSize = 0.0f;
				DecalComp->RegisterComponent();
			}
		}
		if (DecalComp)
		{
			bool bMatChanged = false;
			if (UMaterialInstanceDynamic* DecalMID = EnsureDynamicMaterial(DecalComp->GetDecalMaterial(), DecalBaseMat, OwnerActor, bMatChanged))
			{
				DecalMID->SetVectorParameterValue(TEXT("CircleTint"), Tint);
				DecalMID->SetScalarParameterValue(TEXT("GlowIntensity"), 1.0f);
				if (bMatChanged)
				{
					DecalComp->SetDecalMaterial(DecalMID);
				}
			}
			DecalComp->DecalSize = FVector(48.0f, 110.0f * ClampedScale, 110.0f * ClampedScale);
			DecalComp->SetUsingAbsoluteScale(true);
			DecalComp->SetWorldScale3D(FVector::OneVector);
			DecalComp->SetWorldLocationAndRotation(FVector(OwnerLoc.X, OwnerLoc.Y, FoundFloorZ), DecalRot);
			DecalComp->SetVisibility(true);
			DecalComp->SetHiddenInGame(false);
		}
	}
	else if (DecalComp)
	{
		DecalComp->SetVisibility(false);
		DecalComp->SetHiddenInGame(true);
	}

	// 3. Rising 3D Niagara Sparks Component
	if (bSpawnSparks && SparksSys)
	{
		if (!SparksComp)
		{
			SparksComp = NewObject<UNiagaraComponent>(OwnerActor, TEXT("RanStyle3MagicCircleSparks"));
			if (SparksComp)
			{
				SparksComp->SetupAttachment(RootComp);
				SparksComp->ComponentTags.AddUnique(MagicCircleSparksTag);
				SparksComp->SetAutoActivate(false);
				SparksComp->SetAsset(SparksSys);
				SparksComp->RegisterComponent();
			}
		}
		if (SparksComp)
		{
			if (SparksComp->GetAsset() != SparksSys)
			{
				SparksComp->SetAsset(SparksSys);
			}
			const float SpawnRateScale = GSparksRateByTier[Tier];
			SparksComp->SetUsingAbsoluteScale(true);
			SparksComp->SetWorldScale3D(FVector(ClampedScale));
			SparksComp->SetWorldLocationAndRotation(FVector(OwnerLoc.X, OwnerLoc.Y, CircleWorldZ), MeshRot);
			SparksComp->SetVariableLinearColor(TEXT("User.TintColor"), Tint);
			SparksComp->SetColorParameter(TEXT("TintColor"), Tint);
			SparksComp->SetVariableFloat(TEXT("User.VfxScale"), ClampedScale);
			SparksComp->SetFloatParameter(TEXT("VfxScale"), ClampedScale);
			SparksComp->SetVariableFloat(TEXT("User.SpawnRateScale"), SpawnRateScale);
			SparksComp->SetFloatParameter(TEXT("SpawnRateScale"), SpawnRateScale);
			SparksComp->SetVisibility(true);
			SparksComp->SetHiddenInGame(false);
			if (!SparksComp->IsActive())
			{
				SparksComp->Activate(true);
			}
		}
	}
	else if (SparksComp)
	{
		if (SparksComp->IsActive())
		{
			SparksComp->Deactivate();
		}
		SparksComp->SetVisibility(false);
		SparksComp->SetHiddenInGame(true);
	}
}

void FRanStyle3VisualsManager::RemoveMagicCircle(AActor* OwnerActor)
{
	if (!OwnerActor || !IsValid(OwnerActor))
	{
		return;
	}

	TArray<UActorComponent*> ToDestroy;
	TInlineComponentArray<UActorComponent*> AllComps;
	OwnerActor->GetComponents(AllComps);
	for (UActorComponent* Comp : AllComps)
	{
		if (!IsValid(Comp))
		{
			continue;
		}
		if (Comp->ComponentHasTag(MagicCircleTag) || Comp->ComponentHasTag(MagicCircleSparksTag))
		{
			if (UNiagaraComponent* NC = Cast<UNiagaraComponent>(Comp))
			{
				if (NC->IsActive())
				{
					NC->DeactivateImmediate();
				}
			}
			ToDestroy.Add(Comp);
		}
	}

	for (UActorComponent* Comp : ToDestroy)
	{
		Comp->DestroyComponent();
	}
}

FRanStyle3VisualState FRanStyle3VisualsManager::QueryCurrentVisualState(UWorld* World, AActor* MagicCircleOwner)
{
	FRanStyle3VisualState State;
	if (GHasAppliedStyle3)
	{
		State.Preset = GLastAppliedSettings.QualityPreset;
		State.bNightMode = GLastAppliedSettings.bNightMode;
		State.bIsIndoorMap = GLastAppliedSettings.bIsIndoorMap;
		State.QualityTier = static_cast<float>(GLastAppliedSettings.QualityPreset);
		State.SparksSpawnRateScale = GSparksRateByTier[FMath::Clamp(GLastAppliedSettings.QualityPreset, 0, 3)];
	}

	if (!World)
	{
		return State;
	}

	if (UMaterialParameterCollection* MPC = LoadObject<UMaterialParameterCollection>(nullptr, GMpcRanVisualsPath))
	{
		if (UMaterialParameterCollectionInstance* MpcInst = World->GetParameterCollectionInstance(MPC))
		{
			State.bMpcLoaded = true;
			MpcInst->GetScalarParameterValue(TEXT("WetRoadEnabled"), State.WetRoadEnabled);
			MpcInst->GetScalarParameterValue(TEXT("NormalDetailStrength"), State.NormalDetailStrength);
			MpcInst->GetScalarParameterValue(TEXT("GrassWindStrength"), State.GrassWindStrength);
			MpcInst->GetScalarParameterValue(TEXT("MagicCircleGlowIntensity"), State.MagicCircleGlowIntensity);
			MpcInst->GetScalarParameterValue(TEXT("QualityTier"), State.QualityTier);
			State.Preset = FMath::Clamp(FMath::RoundToInt(State.QualityTier), 0, 3);
		}
	}

	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		if (const UExponentialHeightFogComponent* FC = It->GetComponent())
		{
			State.bVolumetricFogActive = FC->bEnableVolumetricFog;
			State.VolumetricFogDistance = FC->VolumetricFogDistance;
			break;
		}
	}

	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (const UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			State.bLightShaftsActive = (DLC->bEnableLightShaftOcclusion != 0) || (DLC->bEnableLightShaftBloom != 0);
			break;
		}
	}

	if (MagicCircleOwner && IsValid(MagicCircleOwner))
	{
		State.SparksSpawnRateScale = 0.0f;
		TInlineComponentArray<UActorComponent*> Comps;
		MagicCircleOwner->GetComponents(Comps);
		for (UActorComponent* Comp : Comps)
		{
			if (!IsValid(Comp))
			{
				continue;
			}
			if (Comp->ComponentHasTag(MagicCircleTag))
			{
				if (const USceneComponent* SC = Cast<USceneComponent>(Comp))
				{
					if (SC->IsVisible() && !SC->bHiddenInGame)
					{
						State.bMagicCircleActive = true;
					}
				}
			}
			else if (Comp->ComponentHasTag(MagicCircleSparksTag))
			{
				if (const UNiagaraComponent* NC = Cast<UNiagaraComponent>(Comp))
				{
					if (NC->IsVisible() && !NC->bHiddenInGame && NC->IsActive())
					{
						State.SparksSpawnRateScale = GSparksRateByTier[FMath::Clamp(State.Preset, 0, 3)];
					}
				}
			}
		}
	}

	return State;
}

FString FRanStyle3VisualsManager::GetLastAppliedSummary(UWorld* World, AActor* MagicCircleOwner)
{
	const FRanStyle3VisualState S = QueryCurrentVisualState(World, MagicCircleOwner);
	return FString::Printf(
		TEXT("WetRoadEnabled=%.1f NormalDetail=%.1f GrassWind=%.2f MagicCircleActive=%d Glow=%.1f SparksRate=%.2f VolSunShafts=%d VolFog=%d(%.0f) Preset=%d Night=%d Indoor=%d"),
		S.WetRoadEnabled,
		S.NormalDetailStrength,
		S.GrassWindStrength,
		S.bMagicCircleActive ? 1 : 0,
		S.MagicCircleGlowIntensity,
		S.SparksSpawnRateScale,
		S.bLightShaftsActive ? 1 : 0,
		S.bVolumetricFogActive ? 1 : 0,
		S.VolumetricFogDistance,
		S.Preset,
		S.bNightMode ? 1 : 0,
		S.bIsIndoorMap ? 1 : 0);
}
