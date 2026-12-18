#include "RanStyle3VisualsManager.h"
#include "RanGraphicsOptimizer.h"

#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/ReflectionCaptureComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/HitResult.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/SphereReflectionCapture.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundWave.h"

namespace
{
	const TCHAR* GMpcRanVisualsPath = TEXT("/Game/RanEffects/MPC_RanVisuals.MPC_RanVisuals");
	const TCHAR* GVolumetricCloudMatPath = TEXT("/Game/RanEffects/M_RanVolumetricCloud.M_RanVolumetricCloud");
	const TCHAR* GRainNiagaraPath = TEXT("/Game/RanEffects/Niagara/NS_Ran_Rain.NS_Ran_Rain");
	const TCHAR* GRainSfxPath = TEXT("/Game/Audio/SFX/SFX_Ran_Rain_Ambient.SFX_Ran_Rain_Ambient");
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
		if (FRanStyle3VisualsManager::IsSkySphereActor(HitActor))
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
				|| TS == TEXT("RanStyle3FoliageActor")
				|| TS == TEXT("RanStyle3DecalActor")
				|| TS == TEXT("RanStyle3WeatherActor"))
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

	AActor* FindWeatherActor(UWorld* World)
	{
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* A = *It;
			if (A && IsValid(A) && A->Tags.Contains(FRanStyle3VisualsManager::WeatherActorTag))
			{
				return A;
			}
		}
		return nullptr;
	}

	void ApplyWeatherRainState(
		UWorld* World,
		bool bRainActive,
		float RainIntensity,
		int32 Tier,
		bool bAudioMuted)
	{
		if (!World)
		{
			return;
		}

		AActor* WeatherActor = FindWeatherActor(World);
		if (!bRainActive)
		{
			if (WeatherActor)
			{
				TInlineComponentArray<UNiagaraComponent*> NCs;
				WeatherActor->GetComponents(NCs);
				for (UNiagaraComponent* NC : NCs)
				{
					if (NC && IsValid(NC))
					{
						if (NC->IsActive())
						{
							NC->Deactivate();
						}
						NC->SetVisibility(false);
						NC->SetHiddenInGame(true);
					}
				}
				TInlineComponentArray<UAudioComponent*> ACs;
				WeatherActor->GetComponents(ACs);
				for (UAudioComponent* AC : ACs)
				{
					if (AC && IsValid(AC) && AC->IsPlaying())
					{
						AC->Stop();
					}
				}
				WeatherActor->SetActorHiddenInGame(true);
			}
			return;
		}

		FVector FollowPos = FVector::ZeroVector;
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (const APawn* Pawn = PC->GetPawn())
			{
				FollowPos = Pawn->GetActorLocation();
			}
			else if (PC->PlayerCameraManager)
			{
				FollowPos = PC->PlayerCameraManager->GetCameraLocation();
			}
		}

		if (!WeatherActor)
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			SP.ObjectFlags |= RF_Transient;
			WeatherActor = World->SpawnActor<AActor>(AActor::StaticClass(), FollowPos, FRotator::ZeroRotator, SP);
			if (!WeatherActor)
			{
				return;
			}
			WeatherActor->Tags.AddUnique(FRanStyle3VisualsManager::WeatherActorTag);
			USceneComponent* Root = NewObject<USceneComponent>(WeatherActor, TEXT("WeatherRoot"));
			WeatherActor->SetRootComponent(Root);
			Root->RegisterComponent();
			WeatherActor->SetActorLocation(FollowPos);
		}
		WeatherActor->SetActorHiddenInGame(false);
		WeatherActor->SetActorLocation(FollowPos);

		UNiagaraComponent* RainComp = WeatherActor->FindComponentByClass<UNiagaraComponent>();
		if (UNiagaraSystem* RainSys = LoadObject<UNiagaraSystem>(nullptr, GRainNiagaraPath))
		{
			if (!RainComp)
			{
				RainComp = NewObject<UNiagaraComponent>(WeatherActor, TEXT("RanRainNiagara"));
				if (RainComp)
				{
					RainComp->SetupAttachment(WeatherActor->GetRootComponent());
					RainComp->SetAutoActivate(false);
					RainComp->SetAsset(RainSys);
					RainComp->RegisterComponent();
				}
			}
			if (RainComp)
			{
				if (RainComp->GetAsset() != RainSys)
				{
					RainComp->SetAsset(RainSys);
				}
				const float SpawnScale = RainIntensity * ((Tier >= 3) ? 1.25f : ((Tier == 2) ? 1.0f : 0.65f));
				RainComp->SetRelativeLocation(FVector(0.0, 0.0, 380.0));
				RainComp->SetBoundsScale(8.0f);
				RainComp->SetVariableFloat(TEXT("User.RainIntensity"), RainIntensity);
				RainComp->SetFloatParameter(TEXT("RainIntensity"), RainIntensity);
				RainComp->SetVariableFloat(TEXT("User.SpawnRateScale"), SpawnScale);
				RainComp->SetFloatParameter(TEXT("SpawnRateScale"), SpawnScale);
				RainComp->SetVariableFloat(TEXT("User.VfxScale"), 1.0f);
				RainComp->SetFloatParameter(TEXT("VfxScale"), 1.0f);
				RainComp->SetVisibility(true);
				RainComp->SetHiddenInGame(false);
				if (!RainComp->IsActive())
				{
					RainComp->Activate(true);
				}
			}
		}

		UAudioComponent* AudioComp = WeatherActor->FindComponentByClass<UAudioComponent>();
		if (!bAudioMuted)
		{
			if (USoundWave* RainSfx = LoadObject<USoundWave>(nullptr, GRainSfxPath))
			{
				RainSfx->bLooping = true;
				if (!AudioComp)
				{
					AudioComp = NewObject<UAudioComponent>(WeatherActor, TEXT("RanRainAmbientAudio"));
					if (AudioComp)
					{
						AudioComp->bAutoActivate = false;
						AudioComp->bIsUISound = true;
						AudioComp->SetupAttachment(WeatherActor->GetRootComponent());
						AudioComp->SetSound(RainSfx);
						AudioComp->RegisterComponent();
					}
				}
				if (AudioComp)
				{
					if (AudioComp->Sound != RainSfx)
					{
						AudioComp->SetSound(RainSfx);
					}
					AudioComp->SetVolumeMultiplier(0.36f * FMath::Clamp(RainIntensity, 0.4f, 1.0f));
					if (!AudioComp->IsPlaying())
					{
						AudioComp->Play();
					}
				}
			}
		}
		else if (AudioComp && AudioComp->IsPlaying())
		{
			AudioComp->Stop();
		}
	}
}

bool FRanStyle3VisualsManager::IsSkySphereActor(const AActor* Actor)
{
	if (!Actor)
	{
		return false;
	}
	if (Actor->GetName().Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase))
	{
		return true;
	}
	if (const UStaticMeshComponent* SMC = Actor->FindComponentByClass<UStaticMeshComponent>())
	{
		if (SMC->GetStaticMesh() && SMC->GetStaticMesh()->GetName().Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase))
		{
			return true;
		}
	}
	return false;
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

void FRanStyle3VisualsManager::UpdateRainFollowTarget(UWorld* World, const FVector& TargetWorldLoc)
{
	if (!World)
	{
		return;
	}
	if (AActor* WeatherActor = FindWeatherActor(World))
	{
		if (!WeatherActor->IsHidden())
		{
			WeatherActor->SetActorLocation(TargetWorldLoc);
		}
	}
}

void FRanStyle3VisualsManager::ClearWeatherActors(UWorld* World)
{
	if (!World)
	{
		return;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (A && IsValid(A) && A->Tags.Contains(WeatherActorTag))
		{
			A->Destroy();
		}
	}
}

static bool IsGroundZeroMapWorld(UWorld* World)
{
	if (!World)
	{
		return false;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (AActor* A = *It; A && !A->IsHidden() && A->Tags.Contains(TEXT("RAN_EXTRA_MAP")))
		{
			if (UStaticMeshComponent* SMC = A->FindComponentByClass<UStaticMeshComponent>())
			{
				if (SMC->GetStaticMesh() && SMC->GetStaticMesh()->GetName().Contains(TEXT("ground_zero"), ESearchCase::IgnoreCase))
				{
					return true;
				}
			}
		}
	}
	return false;
}

void FRanStyle3VisualsManager::ApplyStyle3Visuals(UWorld* World, const FRanStyle3Settings& Settings)
{
	const int32 Tier = FMath::Clamp(Settings.QualityPreset, 0, 3);
	int32 EffectiveMood = FMath::Clamp(Settings.LightingMood, 0, 2);
	if (EffectiveMood == 0 && Settings.bNightMode)
	{
		EffectiveMood = 2;
	}
	const bool bIsNight = (EffectiveMood == 2);
	const bool bIsGoldenHour = (EffectiveMood == 1);
	const bool bWeatherRainActive = Settings.bWeatherRainEnabled && !Settings.bIsIndoorMap && (Tier >= 1);
	const bool bEnableVolClouds = !Settings.bIsIndoorMap && (Tier >= 1) && Settings.bCloudShadowsEnabled;
	const bool bCharRimActive = Settings.bCharRimAndDofEnabled && (Tier >= 1);

	FRanStyle3Settings Normalized = Settings;
	Normalized.QualityPreset = Tier;
	Normalized.LightingMood = EffectiveMood;
	Normalized.bNightMode = bIsNight;
	GLastAppliedSettings = Normalized;
	GHasAppliedStyle3 = true;

	if (!World)
	{
		return;
	}
	const bool bIsGroundZero = IsGroundZeroMapWorld(World);

	// 1. Update MPC_RanVisuals scalars (5 v4.1.0 params + 5 v4.2.0 M1 params)
	// v4.9.5: Keep dry abandoned highway in ground_zero free of mirror-white sky glare unless raining
	const float WetRoadVal = (Settings.bWetRoadPbrEnabled && !Settings.bIsIndoorMap)
		? (bIsGroundZero ? (bWeatherRainActive ? 0.35f : 0.0f) : 1.0f)
		: 0.0f;
	const float NormalDetailVal = Settings.bWetRoadPbrEnabled ? 1.0f : 0.0f;
	const float GrassWindVal = Settings.bGrassFoliageEnabled
		? (0.65f + 0.15f * static_cast<float>(Tier) + (bWeatherRainActive ? 0.25f : 0.0f))
		: 0.0f;
	const float MagicCircleGlowVal = GetMagicCircleGlowForPreset(Tier, Settings.bMagicCircleVfxEnabled);
	const float QualityTierVal = static_cast<float>(Tier);

	const float LightingMoodVal = static_cast<float>(EffectiveMood);
	const float WeatherRainVal = bWeatherRainActive ? ((Tier >= 2) ? 0.95f : 0.85f) : 0.0f;
	const float NightEmissiveVal = bIsNight ? 1.0f : 0.0f;
	const float MacroVariationVal = Settings.bWetRoadPbrEnabled
		? ((Tier == 0) ? 0.35f : ((Tier == 1) ? 0.65f : 1.0f))
		: 0.0f;
	const float CharRimVal = bCharRimActive
		? ((Tier == 1) ? 0.45f : ((Tier == 2) ? 0.75f : 1.0f))
		: 0.0f;

	if (UMaterialParameterCollection* MPC = LoadObject<UMaterialParameterCollection>(nullptr, GMpcRanVisualsPath))
	{
		if (UMaterialParameterCollectionInstance* MpcInst = World->GetParameterCollectionInstance(MPC))
		{
			MpcInst->SetScalarParameterValue(TEXT("WetRoadEnabled"), WetRoadVal);
			MpcInst->SetScalarParameterValue(TEXT("NormalDetailStrength"), NormalDetailVal);
			MpcInst->SetScalarParameterValue(TEXT("GrassWindStrength"), GrassWindVal);
			MpcInst->SetScalarParameterValue(TEXT("MagicCircleGlowIntensity"), MagicCircleGlowVal);
			MpcInst->SetScalarParameterValue(TEXT("QualityTier"), QualityTierVal);

			MpcInst->SetScalarParameterValue(TEXT("LightingMood"), LightingMoodVal);
			MpcInst->SetScalarParameterValue(TEXT("WeatherRainIntensity"), WeatherRainVal);
			MpcInst->SetScalarParameterValue(TEXT("NightEmissiveIntensity"), NightEmissiveVal);
			MpcInst->SetScalarParameterValue(TEXT("MacroVariationStrength"), MacroVariationVal);
			MpcInst->SetScalarParameterValue(TEXT("CharRimLightStrength"), CharRimVal);
		}
	}

	// 2. SkyAtmosphere + VolumetricCloud + SM_SkySphere Occlusion Guard
	FActorSpawnParameters EnvSP;
	EnvSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ASkyAtmosphere* SkyAtmo = nullptr;
	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
	{
		SkyAtmo = *It;
		break;
	}
	if (!SkyAtmo && !Settings.bIsIndoorMap)
	{
		SkyAtmo = World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, EnvSP);
	}
	if (SkyAtmo)
	{
		SkyAtmo->SetActorHiddenInGame(Settings.bIsIndoorMap);
		if (!Settings.bIsIndoorMap)
		{
			if (USkyAtmosphereComponent* SAC = SkyAtmo->FindComponentByClass<USkyAtmosphereComponent>())
			{
				if (bIsNight)
				{
					SAC->SetSkyLuminanceFactor(FLinearColor(0.005f, 0.011f, 0.038f));
					SAC->SetRayleighScatteringScale(0.025f);
					SAC->SetMieScatteringScale(0.003f);
					SAC->SetMultiScatteringFactor(0.18f);
				}
				else if (bIsGoldenHour)
				{
					SAC->SetSkyLuminanceFactor(FLinearColor(1.15f, 0.78f, 0.50f));
					SAC->SetRayleighScatteringScale(0.036f);
					SAC->SetMieScatteringScale(0.008f);
					SAC->SetMultiScatteringFactor(1.0f);
				}
				else
				{
					SAC->SetSkyLuminanceFactor(FLinearColor(1.0f, 1.0f, 1.0f));
					SAC->SetRayleighScatteringScale(0.0331f);
					SAC->SetMieScatteringScale(0.004f);
					SAC->SetMultiScatteringFactor(1.0f);
				}
				SAC->MarkRenderStateDirty();
			}
		}
	}

	AVolumetricCloud* VolCloud = nullptr;
	for (TActorIterator<AVolumetricCloud> It(World); It; ++It)
	{
		VolCloud = *It;
		break;
	}
	if (!VolCloud && bEnableVolClouds)
	{
		VolCloud = World->SpawnActor<AVolumetricCloud>(AVolumetricCloud::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, EnvSP);
	}

	UMaterialInterface* CloudMat = LoadObject<UMaterialInterface>(nullptr, GVolumetricCloudMatPath);
	for (TActorIterator<AVolumetricCloud> It(World); It; ++It)
	{
		AVolumetricCloud* VC = *It;
		if (!VC) continue;
		UVolumetricCloudComponent* VCC = VC->FindComponentByClass<UVolumetricCloudComponent>();
		if (bEnableVolClouds)
		{
			VC->SetActorHiddenInGame(false);
			if (VCC)
			{
				if (CloudMat)
				{
					UMaterialInstanceDynamic* CloudMID = Cast<UMaterialInstanceDynamic>(VCC->GetMaterial());
					if (!CloudMID || CloudMID->Parent != CloudMat)
					{
						CloudMID = UMaterialInstanceDynamic::Create(CloudMat, VC);
						VCC->SetMaterial(CloudMID);
					}
					if (CloudMID)
					{
						const FLinearColor CloudAlbedo = bIsNight
							? FLinearColor(0.003f, 0.005f, 0.014f, 1.0f)
							: (bIsGoldenHour ? FLinearColor(0.95f, 0.58f, 0.32f, 1.0f) : FLinearColor(0.88f, 0.92f, 0.98f, 1.0f));
						const FLinearColor CloudEmissive = bIsNight
							? FLinearColor(0.0f, 0.0f, 0.0f, 1.0f)
							: (bIsGoldenHour ? FLinearColor(0.008f, 0.004f, 0.002f, 1.0f) : FLinearColor(0.004f, 0.005f, 0.008f, 1.0f));
						const float CloudDensity = bIsNight ? 0.008f : 0.015f;
						CloudMID->SetVectorParameterValue(TEXT("CloudAlbedo"), CloudAlbedo);
						CloudMID->SetVectorParameterValue(TEXT("CloudEmissive"), CloudEmissive);
						CloudMID->SetScalarParameterValue(TEXT("CloudDensity"), CloudDensity);
					}
				}
				VCC->SetLayerBottomAltitude(2.4f);
				VCC->SetLayerHeight(3.6f);
				VCC->SetTracingStartMaxDistance(80.0f);
				VCC->SetTracingMaxDistance(35.0f);
				VCC->SetViewSampleCountScale(Tier >= 3 ? 1.0f : (Tier == 2 ? 0.72f : 0.45f));
				VCC->SetShadowViewSampleCountScale(Tier >= 2 ? 0.65f : 0.40f);
				VCC->SetbUsePerSampleAtmosphericLightTransmittance(true);
				VCC->SetVisibility(true);
				VCC->MarkRenderStateDirty();
			}
		}
		else
		{
			VC->SetActorHiddenInGame(true);
			VC->SetActorEnableCollision(false);
			if (VCC)
			{
				VCC->SetVisibility(false);
				VCC->MarkRenderStateDirty();
			}
		}
	}

	// Hide legacy opaque SM_SkySphere dome on Outdoor maps so SkyAtmosphere + VolumetricCloud + SkyLight render cleanly
	if (!Settings.bIsIndoorMap && SkyAtmo != nullptr)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* A = *It;
			if (A && IsSkySphereActor(A))
			{
				A->SetActorHiddenInGame(true);
				A->SetActorEnableCollision(false);
			}
		}
	}

	// 3. PostProcessVolume: ACES Filmic Tonemapper + selective HDR bloom (never blow out whites)
	static constexpr float DayBloomIntensityByTier[4] = { 0.28f, 0.38f, 0.48f, 0.58f };
	static constexpr float GoldenBloomIntensityByTier[4] = { 0.32f, 0.44f, 0.56f, 0.66f };
	static constexpr float NightBloomIntensityByTier[4] = { 0.34f, 0.46f, 0.56f, 0.66f };
	static constexpr float BaseBloomIntensityByTier[4] = { 0.22f, 0.28f, 0.34f, 0.40f };

	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		APostProcessVolume* PPV = *It;
		if (!PPV)
		{
			continue;
		}
		FPostProcessSettings& PPS = PPV->Settings;

		// ACES Filmic curve
		PPS.bOverride_FilmSlope = true;
		PPS.FilmSlope = 0.88f;
		PPS.bOverride_FilmToe = true;
		PPS.FilmToe = 0.55f;
		PPS.bOverride_FilmShoulder = true;
		PPS.FilmShoulder = 0.26f;

		PPS.bOverride_BloomMethod = true;
		PPS.BloomMethod = EBloomMethod::BM_SOG;
		PPS.bOverride_BloomIntensity = true;
		PPS.bOverride_BloomThreshold = true;

		PPS.bOverride_AutoExposureMethod = true;
		PPS.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
		PPS.bOverride_AutoExposureMinBrightness = true;
		PPS.bOverride_AutoExposureMaxBrightness = true;
		PPS.bOverride_AutoExposureBias = true;
		PPS.bOverride_VignetteIntensity = true;
		PPS.bOverride_ColorSaturation = true;

		PPS.bOverride_FilmSlope = true;
		PPS.FilmSlope = bIsGroundZero ? 0.90f : 0.88f;
		PPS.bOverride_FilmToe = true;
		PPS.FilmToe = bIsGroundZero ? 0.48f : 0.55f;
		PPS.bOverride_FilmShoulder = true;
		PPS.FilmShoulder = 0.26f;

		if (Settings.bIsIndoorMap)
		{
			PPS.AutoExposureMinBrightness = 1.0f;
			PPS.AutoExposureMaxBrightness = 1.0f;
			PPS.AutoExposureBias = bIsNight ? 0.0f : 0.15f;
			PPS.BloomThreshold = 1.25f;
			PPS.BloomIntensity = BaseBloomIntensityByTier[Tier];
			PPS.VignetteIntensity = 0.22f;
			PPS.ColorSaturation = FVector4(1.06, 1.06, 1.06, 1.0);
		}
		else if (bIsGroundZero)
		{
			if (bIsNight)
			{
				PPS.BloomThreshold = 1.15f;
				PPS.BloomIntensity = Settings.bMagicCircleVfxEnabled
					? NightBloomIntensityByTier[Tier]
					: FMath::Max(0.32f, BaseBloomIntensityByTier[Tier]);
				PPS.AutoExposureMinBrightness = 1.85f;
				PPS.AutoExposureMaxBrightness = 1.85f;
				PPS.AutoExposureBias = -0.05f;
				PPS.VignetteIntensity = 0.28f;
				PPS.ColorSaturation = FVector4(1.06, 1.08, 1.15, 1.0);
			}
			else if (bIsGoldenHour)
			{
				PPS.BloomThreshold = 1.26f;
				PPS.BloomIntensity = BaseBloomIntensityByTier[Tier];
				PPS.AutoExposureMinBrightness = 1.65f;
				PPS.AutoExposureMaxBrightness = 1.65f;
				PPS.AutoExposureBias = -0.18f;
				PPS.VignetteIntensity = 0.22f;
				PPS.ColorSaturation = FVector4(1.16, 1.08, 0.96, 1.0);
			}
			else
			{
				PPS.BloomThreshold = 1.35f;
				PPS.BloomIntensity = BaseBloomIntensityByTier[Tier];
				PPS.AutoExposureMinBrightness = 2.00f;
				PPS.AutoExposureMaxBrightness = 2.00f;
				PPS.AutoExposureBias = bWeatherRainActive ? -0.28f : -0.22f;
				PPS.VignetteIntensity = 0.18f;
				PPS.ColorSaturation = bWeatherRainActive
					? FVector4(0.98, 1.02, 1.08, 1.0)
					: FVector4(1.06, 1.06, 1.06, 1.0);
			}
		}
		else if (bIsNight)
		{
			PPS.BloomThreshold = 1.10f;
			PPS.BloomIntensity = Settings.bMagicCircleVfxEnabled
				? NightBloomIntensityByTier[Tier]
				: FMath::Max(0.32f, BaseBloomIntensityByTier[Tier]);
			// Keep Eye Adaptation dark enough for Night streetlamps/windows while keeping urban spaces readable
			PPS.AutoExposureMinBrightness = 2.30f;
			PPS.AutoExposureMaxBrightness = 2.30f;
			PPS.AutoExposureBias = -0.15f;
			PPS.VignetteIntensity = 0.34f;
			PPS.ColorSaturation = FVector4(1.06, 1.08, 1.18, 1.0);
		}
		else if (bIsGoldenHour)
		{
			PPS.BloomThreshold = 1.24f;
			PPS.BloomIntensity = (Settings.bMagicCircleVfxEnabled || (Settings.bVolumetricSunEnabled && !Settings.bIsIndoorMap))
				? GoldenBloomIntensityByTier[Tier]
				: BaseBloomIntensityByTier[Tier];
			PPS.AutoExposureMinBrightness = 2.00f;
			PPS.AutoExposureMaxBrightness = 2.00f;
			PPS.AutoExposureBias = -0.15f;
			PPS.VignetteIntensity = 0.24f;
			PPS.ColorSaturation = FVector4(1.18, 1.08, 0.92, 1.0);
		}
		else
		{
			PPS.BloomThreshold = 1.32f;
			PPS.BloomIntensity = (Settings.bMagicCircleVfxEnabled || (Settings.bVolumetricSunEnabled && !Settings.bIsIndoorMap))
				? DayBloomIntensityByTier[Tier]
				: BaseBloomIntensityByTier[Tier];
			PPS.AutoExposureMinBrightness = 2.00f;
			PPS.AutoExposureMaxBrightness = 2.00f;
			PPS.AutoExposureBias = bWeatherRainActive ? -0.22f : -0.15f;
			PPS.VignetteIntensity = 0.20f;
			PPS.ColorSaturation = bWeatherRainActive
				? FVector4(0.94, 0.99, 1.06, 1.0)
				: FVector4(1.06, 1.06, 1.06, 1.0);
		}

		ApplyDX11PostProcessLookdev(PPS, bWeatherRainActive, Settings.bIsIndoorMap);
	}

	// 4. DirectionalLight: 3 Moods + Cloud Shadows + Volumetric Sun Shafts
	const bool bEnableSunShafts = Settings.bVolumetricSunEnabled && !bIsNight && !Settings.bIsIndoorMap && (Tier >= 1) && !bWeatherRainActive;
	const bool bEnableCloudShadows = bEnableVolClouds && !bIsNight;

	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		ADirectionalLight* DirLight = *It;
		if (!DirLight)
		{
			continue;
		}
		if (bIsNight)
		{
			DirLight->SetActorRotation(FRotator(-34.0f, 135.0f, 0.0f));
		}
		else if (bIsGoldenHour)
		{
			DirLight->SetActorRotation(FRotator(bIsGroundZero ? -24.0f : -20.0f, bIsGroundZero ? -55.0f : -62.0f, 0.0f));
		}
		else
		{
			DirLight->SetActorRotation(FRotator(bIsGroundZero ? -42.0f : -38.0f, bIsGroundZero ? -38.0f : -45.0f, 0.0f));
		}

		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(DirLight->GetLightComponent()))
		{
			DLC->SetLightShaftOverrideDirection(FVector::ZeroVector);
			DLC->bCastCloudShadows = bEnableCloudShadows ? 1 : 0;
			DLC->CloudShadowStrength = bEnableCloudShadows ? 0.55f : 0.0f;
			DLC->CloudShadowOnSurfaceStrength = bEnableCloudShadows ? 0.55f : 0.0f;
			DLC->CloudShadowOnAtmosphereStrength = bEnableCloudShadows ? 0.45f : 0.0f;

			if (bIsNight)
			{
				DLC->SetAtmosphereSunLight(true);
				DLC->SetUseTemperature(false);
				DLC->SetLightColor(FLinearColor(0.22f, 0.40f, 0.96f));
				DLC->SetIntensity(bIsGroundZero ? 0.42f : 0.28f);
				DLC->SetEnableLightShaftOcclusion(false);
				DLC->SetEnableLightShaftBloom(false);
				DLC->SetBloomScale(0.0f);
			}
			else if (bIsGoldenHour)
			{
				DLC->SetAtmosphereSunLight(true);
				DLC->SetUseTemperature(false);
				DLC->SetLightColor(FLinearColor(1.0f, 0.50f, 0.18f));
				DLC->SetIntensity(Settings.bIsIndoorMap ? 4.2f : (bIsGroundZero ? (bWeatherRainActive ? 2.9f : 3.9f) : (bWeatherRainActive ? 3.5f : 5.2f)));
				if (bEnableSunShafts)
				{
					DLC->SetEnableLightShaftOcclusion(true);
					DLC->SetOcclusionMaskDarkness(0.30f);
					DLC->SetOcclusionDepthRange(100000.0f);
					DLC->SetEnableLightShaftBloom(true);
					DLC->SetBloomScale(GLightShaftBloomByTier[Tier] * 1.20f);
					DLC->SetBloomTint(FColor(255, 198, 122, 255));
					DLC->SetBloomThreshold(1.02f);
					DLC->SetBloomMaxBrightness(3.0f);
				}
				else
				{
					DLC->SetEnableLightShaftOcclusion(false);
					DLC->SetEnableLightShaftBloom(false);
					DLC->SetBloomScale(0.0f);
				}
			}
			else
			{
				DLC->SetAtmosphereSunLight(true);
				DLC->SetUseTemperature(true);
				DLC->SetTemperature(bIsGroundZero ? 5600.0f : 5800.0f);
				DLC->SetLightColor(FLinearColor::White);
				const float TargetIntensity = Settings.bIsIndoorMap ? 5.5f : (bIsGroundZero ? (bWeatherRainActive ? 3.2f : 4.2f) : (bWeatherRainActive ? 4.0f : 5.8f));
				DLC->SetIntensity(TargetIntensity);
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
				}
				else
				{
					DLC->SetEnableLightShaftOcclusion(false);
					DLC->SetEnableLightShaftBloom(false);
					DLC->SetBloomScale(0.0f);
				}
			}
			ApplyDX11DirectionalLightCSM(DLC);
			DLC->MarkRenderStateDirty();
		}
	}

	// 5. SkyLight: DX11 SM5 captured-scene ground-bounce fill vs DX12 Lumen real-time sky capture
	ApplyDX11SkyLightFill(World, EffectiveMood, bWeatherRainActive, Settings.bIsIndoorMap);

	// 6. ExponentialHeightFog: Aerial haze + Volumetric Fog per mood & rain
	const bool bEnableVolFog = Settings.bVolumetricSunEnabled && (Tier >= 1) && !Settings.bIsIndoorMap;
	const float VolFogDistance = GetVolumetricFogDistanceForPreset(Tier, Settings.bVolumetricSunEnabled, bIsNight, Settings.bIsIndoorMap);
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		AExponentialHeightFog* FogActor = *It;
		if (!FogActor)
		{
			continue;
		}
		if (UExponentialHeightFogComponent* FC = FogActor->GetComponent())
		{
			if (bIsNight)
			{
				FC->SetFogDensity(bIsGroundZero ? (bWeatherRainActive ? 0.011f : 0.0072f) : (bWeatherRainActive ? 0.015f : 0.011f));
				FC->SetFogInscatteringColor(bIsGroundZero ? FLinearColor(0.07f, 0.12f, 0.26f) : FLinearColor(0.04f, 0.08f, 0.20f));
				FC->SetStartDistance(bIsGroundZero ? (bWeatherRainActive ? 1050.0f : 1600.0f) : (bWeatherRainActive ? 750.0f : 1200.0f));
			}
			else if (bIsGoldenHour)
			{
				FC->SetFogDensity(bIsGroundZero ? (bWeatherRainActive ? 0.0085f : 0.0048f) : (bWeatherRainActive ? 0.013f : 0.0075f));
				FC->SetFogInscatteringColor(FLinearColor(0.74f, 0.50f, 0.32f));
				FC->SetStartDistance(bIsGroundZero ? (bWeatherRainActive ? 1150.0f : 2100.0f) : (bWeatherRainActive ? 850.0f : 1650.0f));
			}
			else
			{
				FC->SetFogDensity(bIsGroundZero ? (bWeatherRainActive ? 0.0075f : 0.0038f) : (bWeatherRainActive ? 0.012f : 0.006f));
				FC->SetFogInscatteringColor(bWeatherRainActive
					? FLinearColor(0.38f, 0.45f, 0.56f)
					: (bIsGroundZero ? FLinearColor(0.42f, 0.52f, 0.68f) : FLinearColor(0.45f, 0.58f, 0.78f)));
				FC->SetStartDistance(bIsGroundZero ? (bWeatherRainActive ? 1200.0f : 2600.0f) : (bWeatherRainActive ? 850.0f : 2200.0f));
			}

			if (bEnableVolFog)
			{
				FC->SetVolumetricFog(true);
				FC->SetVolumetricFogDistance(VolFogDistance);
				FC->SetVolumetricFogStartDistance(150.0f);
				FC->SetVolumetricFogNearFadeInDistance(200.0f);
				if (bIsNight)
				{
					FC->SetVolumetricFogScatteringDistribution(0.32f);
					FC->SetVolumetricFogAlbedo(FColor(150, 180, 235, 255));
					FC->SetVolumetricFogExtinctionScale(0.42f);
					FC->SetVolumetricFogEmissive(FLinearColor::Black);
				}
				else if (bIsGoldenHour)
				{
					FC->SetVolumetricFogScatteringDistribution(0.66f);
					FC->SetVolumetricFogAlbedo(FColor(255, 208, 150, 255));
					FC->SetVolumetricFogExtinctionScale(GDayVolFogExtinctionByTier[Tier] * 1.12f);
					FC->SetVolumetricFogEmissive(FLinearColor(0.045f, 0.026f, 0.010f));
				}
				else
				{
					FC->SetVolumetricFogScatteringDistribution(0.55f);
					FC->SetVolumetricFogAlbedo(FColor(255, 236, 198, 255));
					FC->SetVolumetricFogExtinctionScale(GDayVolFogExtinctionByTier[Tier]);
					FC->SetVolumetricFogEmissive(FLinearColor(0.032f, 0.024f, 0.012f));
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

	// 7. Weather Rain Niagara + Ambient Audio
	ApplyWeatherRainState(World, bWeatherRainActive, WeatherRainVal, Tier, Settings.bAudioMuted);

	// 8. Refresh transient ASphereReflectionCapture contents after atmosphere/sky/fog/weather updates
	RefreshWorldReflectionCaptures(World);
}

void FRanStyle3VisualsManager::ApplyDX11SkyLightFill(UWorld* World, int32 LightingMood, bool bIsRaining, bool bIsIndoorMap)
{
	if (!World)
	{
		return;
	}

	const int32 ClampedMood = FMath::Clamp(LightingMood, 0, 2);
	const bool bIsNight = (ClampedMood == 2);
	const bool bIsGoldenHour = (ClampedMood == 1);
	const bool bIsGroundZero = IsGroundZeroMapWorld(World);
	const bool bUseNonLumenSkyFill = !FRanGraphicsOptimizer::IsLumenSupportedByActiveRHI()
		|| FRanGraphicsOptimizer::IsNegativeScaleLumenWorkaroundActive();

	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		USkyLightComponent* SLC = It->GetLightComponent();
		if (!SLC)
		{
			continue;
		}

		SLC->bLowerHemisphereIsBlack = false;
		if (bIsIndoorMap)
		{
			SLC->SetRealTimeCapture(false);
			if (UTextureCube* DefaultCube = LoadObject<UTextureCube>(nullptr, TEXT("/Engine/EngineMaterials/DefaultCubemap.DefaultCubemap")))
			{
				SLC->SourceType = ESkyLightSourceType::SLS_SpecifiedCubemap;
				SLC->SetCubemap(DefaultCube);
			}
			else
			{
				SLC->SourceType = ESkyLightSourceType::SLS_CapturedScene;
			}

			SLC->SetLightColor(bIsNight ? FLinearColor(0.55f, 0.65f, 0.85f) : FLinearColor(0.92f, 0.94f, 0.98f));
			if (bUseNonLumenSkyFill)
			{
				SLC->LowerHemisphereColor = FLinearColor(0.22f, 0.22f, 0.25f, 1.0f);
				SLC->SetIntensity(bIsNight ? 0.45f : 0.68f);
			}
			else
			{
				SLC->LowerHemisphereColor = bIsNight ? FLinearColor(0.24f, 0.28f, 0.36f, 1.0f) : FLinearColor(0.38f, 0.40f, 0.44f, 1.0f);
				SLC->SetIntensity(0.75f);
			}
			SLC->MarkRenderStateDirty();
			if (SLC->SourceType == ESkyLightSourceType::SLS_CapturedScene)
			{
				SLC->RecaptureSky();
			}
		}
		else
		{
			SLC->SourceType = ESkyLightSourceType::SLS_CapturedScene;
			SLC->SetRealTimeCapture(!bUseNonLumenSkyFill);

			if (bUseNonLumenSkyFill)
			{
				FLinearColor LowerCol;
				float Intensity = 0.48f;
				if (bIsNight)
				{
					SLC->SetLightColor(FLinearColor(0.16f, 0.28f, 0.72f));
					LowerCol = bIsGroundZero ? FLinearColor(0.10f, 0.13f, 0.20f, 1.0f) : FLinearColor(0.045f, 0.06f, 0.11f, 1.0f);
					Intensity = bIsGroundZero ? (bIsRaining ? 0.34f : 0.40f) : (bIsRaining ? 0.21f : 0.26f);
				}
				else if (bIsGoldenHour)
				{
					SLC->SetLightColor(FLinearColor(1.0f, 0.64f, 0.36f));
					LowerCol = bIsGroundZero ? FLinearColor(0.22f, 0.17f, 0.14f, 1.0f) : FLinearColor(0.16f, 0.12f, 0.10f, 1.0f);
					Intensity = bIsGroundZero ? (bIsRaining ? 0.46f : 0.56f) : (bIsRaining ? 0.34f : 0.42f);
				}
				else
				{
					SLC->SetLightColor(FLinearColor::White);
					LowerCol = bIsGroundZero ? FLinearColor(0.18f, 0.20f, 0.24f, 1.0f) : FLinearColor(0.16f, 0.18f, 0.22f, 1.0f);
					Intensity = bIsGroundZero ? (bIsRaining ? 0.38f : 0.44f) : (bIsRaining ? 0.38f : 0.48f);
				}

				if (bIsRaining)
				{
					LowerCol.R *= 0.85f;
					LowerCol.G *= 0.85f;
					LowerCol.B *= 0.85f;
				}

				SLC->LowerHemisphereColor = LowerCol;
				SLC->SetIntensity(Intensity);
				SLC->MarkRenderStateDirty();
				SLC->RecaptureSky();
			}
			else
			{
				if (bIsNight)
				{
					SLC->SetLightColor(FLinearColor(0.16f, 0.28f, 0.72f));
					SLC->LowerHemisphereColor = bIsGroundZero ? FLinearColor(0.08f, 0.11f, 0.18f, 1.0f) : FLinearColor(0.015f, 0.025f, 0.06f, 1.0f);
					SLC->SetIntensity(bIsGroundZero ? 0.28f : 0.09f);
				}
				else if (bIsGoldenHour)
				{
					SLC->SetLightColor(FLinearColor(1.0f, 0.64f, 0.36f));
					SLC->LowerHemisphereColor = bIsGroundZero ? FLinearColor(0.18f, 0.14f, 0.11f, 1.0f) : FLinearColor(0.10f, 0.06f, 0.03f, 1.0f);
					SLC->SetIntensity(bIsGroundZero ? (bIsRaining ? 0.36f : 0.44f) : (bIsRaining ? 0.20f : 0.26f));
				}
				else
				{
					SLC->SetLightColor(FLinearColor::White);
					SLC->LowerHemisphereColor = bIsGroundZero ? FLinearColor(0.20f, 0.22f, 0.27f, 1.0f) : FLinearColor(0.10f, 0.12f, 0.16f, 1.0f);
					SLC->SetIntensity(bIsGroundZero ? (bIsRaining ? 0.44f : 0.54f) : (bIsRaining ? 0.24f : 0.30f));
				}
				SLC->MarkRenderStateDirty();
			}
		}
	}
}

void FRanStyle3VisualsManager::ApplyDX11DirectionalLightCSM(UDirectionalLightComponent* DLC)
{
	if (!DLC)
	{
		return;
	}
	if (!FRanGraphicsOptimizer::IsLumenSupportedByActiveRHI())
	{
		DLC->SetDynamicShadowDistanceMovableLight(16000.0f);
		DLC->SetDynamicShadowCascades(4);
		DLC->SetCascadeDistributionExponent(3.0f);
		DLC->SetCascadeTransitionFraction(0.25f);
		DLC->bUseInsetShadowsForMovableObjects = true;
		DLC->SetShadowBias(0.35f);
		DLC->SetShadowSlopeBias(1.5f);
	}
}

void FRanStyle3VisualsManager::ApplyDX11PostProcessLookdev(FPostProcessSettings& PPS, bool bIsRaining, bool bIsIndoorMap)
{
	if (!FRanGraphicsOptimizer::IsLumenSupportedByActiveRHI())
	{
		PPS.bOverride_AmbientOcclusionIntensity = true;
		PPS.AmbientOcclusionIntensity = 0.52f;
		PPS.bOverride_AmbientOcclusionRadius = true;
		PPS.AmbientOcclusionRadius = 180.0f;
		PPS.bOverride_AmbientOcclusionBias = true;
		PPS.AmbientOcclusionBias = 3.0f;

		PPS.bOverride_ReflectionMethod = true;
		PPS.ReflectionMethod = EReflectionMethod::ScreenSpace;
		PPS.bOverride_ScreenSpaceReflectionIntensity = true;
		PPS.ScreenSpaceReflectionIntensity = bIsRaining ? 95.0f : 72.0f;
		PPS.bOverride_ScreenSpaceReflectionQuality = true;
		PPS.ScreenSpaceReflectionQuality = 65.0f;
		PPS.bOverride_ScreenSpaceReflectionMaxRoughness = true;
		PPS.ScreenSpaceReflectionMaxRoughness = 0.72f;
	}
	else
	{
		PPS.bOverride_ReflectionMethod = false;
		if (FRanGraphicsOptimizer::IsNegativeScaleLumenWorkaroundActive())
		{
			PPS.bOverride_AmbientOcclusionIntensity = true;
			PPS.AmbientOcclusionIntensity = 0.52f;
			PPS.bOverride_AmbientOcclusionRadius = true;
			PPS.AmbientOcclusionRadius = 180.0f;
			PPS.bOverride_AmbientOcclusionBias = true;
			PPS.AmbientOcclusionBias = 3.0f;
		}
		else
		{
			PPS.bOverride_AmbientOcclusionIntensity = false;
			PPS.bOverride_AmbientOcclusionRadius = false;
			PPS.bOverride_AmbientOcclusionBias = false;
		}
	}
}

void FRanStyle3VisualsManager::RefreshWorldReflectionCaptures(UWorld* World)
{
	if (!World || World->bIsTearingDown)
	{
		return;
	}

	int32 MarkedCount = 0;
	for (TActorIterator<ASphereReflectionCapture> It(World); It; ++It)
	{
		if (UReflectionCaptureComponent* RCC = It->GetCaptureComponent())
		{
			RCC->MarkDirtyForRecapture();
			MarkedCount++;
		}
	}
	if (MarkedCount > 0)
	{
		UReflectionCaptureComponent::UpdateReflectionCaptureContents(World);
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

	// 1. Primary: Slope-aligned Emissive Ground Plane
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
				MeshMID->SetScalarParameterValue(TEXT("GlowIntensity"), 0.72f);
				if (bMatChanged)
				{
					MeshComp->SetMaterial(0, MeshMID);
				}
			}
			MeshComp->SetUsingAbsoluteScale(true);
			MeshComp->SetWorldScale3D(FVector(1.45f * ClampedScale, 1.45f * ClampedScale, 1.0f));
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

	// 2. Fallback: Decal Component only when primary emissive plane material is unavailable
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
		State.LightingMood = GLastAppliedSettings.LightingMood;
		State.bCharRimActive = GLastAppliedSettings.bCharRimAndDofEnabled && (GLastAppliedSettings.QualityPreset >= 1);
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

			float MoodScalar = static_cast<float>(State.LightingMood);
			if (MpcInst->GetScalarParameterValue(TEXT("LightingMood"), MoodScalar))
			{
				State.LightingMood = FMath::Clamp(FMath::RoundToInt(MoodScalar), 0, 2);
				State.bNightMode = (State.LightingMood == 2);
			}
			MpcInst->GetScalarParameterValue(TEXT("WeatherRainIntensity"), State.WeatherRainIntensity);
			MpcInst->GetScalarParameterValue(TEXT("NightEmissiveIntensity"), State.NightEmissiveIntensity);
			MpcInst->GetScalarParameterValue(TEXT("MacroVariationStrength"), State.MacroVariationStrength);
			MpcInst->GetScalarParameterValue(TEXT("CharRimLightStrength"), State.CharRimLightStrength);
			State.bCharRimActive = (State.CharRimLightStrength > 0.01f);
			State.bWeatherRainActive = (State.WeatherRainIntensity > 0.05f);
			State.Preset = FMath::Clamp(FMath::RoundToInt(State.QualityTier), 0, 3);
		}
	}

	for (TActorIterator<AVolumetricCloud> It(World); It; ++It)
	{
		const AVolumetricCloud* VC = *It;
		if (VC && !VC->IsHidden())
		{
			if (const UVolumetricCloudComponent* VCC = VC->FindComponentByClass<UVolumetricCloudComponent>())
			{
				if (VCC->IsVisible())
				{
					State.bVolumetricCloudsActive = true;
					break;
				}
			}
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
		TEXT("WetRoadEnabled=%.1f NormalDetail=%.1f GrassWind=%.2f MagicCircleActive=%d Glow=%.1f SparksRate=%.2f VolSunShafts=%d VolFog=%d(%.0f) Preset=%d Night=%d Indoor=%d LightingMood=%d WeatherRain=%d VolClouds=%d CharRim=%d"),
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
		(S.LightingMood == 2) ? 1 : 0,
		S.bIsIndoorMap ? 1 : 0,
		S.LightingMood,
		S.bWeatherRainActive ? 1 : 0,
		S.bVolumetricCloudsActive ? 1 : 0,
		S.bCharRimActive ? 1 : 0);
}
