#include "RanVfxAudioManager.h"
#include "RanGameMode.h"
#include "RanMapVisualsHelper.h"
#include "RanNetBridgeSubsystem.h"
#include "RanPlayerCharacter.h"
#include "Animation/AnimSequence.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "AudioDevice.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UObject/ObjectKey.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

float FRanVfxAudioManager::BGMVolume = 0.7f;
float FRanVfxAudioManager::SFXVolume = 0.85f;
bool FRanVfxAudioManager::bAudioMuted = false;

namespace
{
	const TCHAR* GRanAudioSettingsIniSection = TEXT("/Script/RanNetBridge.RanAudioSettings");
	const TCHAR* GRanLauncherSettingsIniSection = TEXT("/Script/RanNetBridge.RanLauncherSettings");
	bool GRanAudioSettingsLoaded = false;

	void EnsureAudioSettingsLoaded()
	{
		if (!GRanAudioSettingsLoaded)
		{
			FRanVfxAudioManager::LoadAudioSettings();
		}
	}
}

namespace
{
	struct FRanArchetypeDef
	{
		ERanVfxArchetype Archetype;
		const TCHAR* Name;
		const TCHAR* AssetPath;
		const TCHAR* FallbackRingTex;
		FLinearColor DefaultTint;
	};

	const FRanArchetypeDef GRanArchetypes[static_cast<int32>(ERanVfxArchetype::Count)] = {
		{ ERanVfxArchetype::Fire,      TEXT("Fire"),      TEXT("/Game/RanEffects/Niagara/NS_Ran_Fire.NS_Ran_Fire"),           TEXT("/Game/RanEffects/T_Eff_Fire.T_Eff_Fire"),           FLinearColor(1.0f, 0.34f, 0.06f) },
		{ ERanVfxArchetype::Ice,       TEXT("Ice"),       TEXT("/Game/RanEffects/Niagara/NS_Ran_Ice.NS_Ran_Ice"),             TEXT("/Game/RanEffects/T_Eff_Ice.T_Eff_Ice"),             FLinearColor(0.32f, 0.86f, 1.0f) },
		{ ERanVfxArchetype::Lightning, TEXT("Lightning"), TEXT("/Game/RanEffects/Niagara/NS_Ran_Lightning.NS_Ran_Lightning"), TEXT("/Game/RanEffects/T_Eff_Lightning.T_Eff_Lightning"), FLinearColor(0.55f, 0.72f, 1.0f) },
		{ ERanVfxArchetype::Poison,    TEXT("Poison"),    TEXT("/Game/RanEffects/Niagara/NS_Ran_Poison.NS_Ran_Poison"),       TEXT("/Game/RanEffects/T_Eff_Poison.T_Eff_Poison"),       FLinearColor(0.28f, 0.95f, 0.34f) },
		{ ERanVfxArchetype::Buff,      TEXT("Buff"),      TEXT("/Game/RanEffects/Niagara/NS_Ran_Buff.NS_Ran_Buff"),           TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining"),     FLinearColor(1.0f, 0.86f, 0.32f) },
		{ ERanVfxArchetype::Heal,      TEXT("Heal"),      TEXT("/Game/RanEffects/Niagara/NS_Ran_Heal.NS_Ran_Heal"),           TEXT("/Game/RanEffects/T_Eff_Heal.T_Eff_Heal"),           FLinearColor(0.25f, 1.0f, 0.55f) },
		{ ERanVfxArchetype::Laser,     TEXT("Laser"),     TEXT("/Game/RanEffects/Niagara/NS_Ran_Laser.NS_Ran_Laser"),         TEXT("/Game/RanEffects/T_Eff_Plasma.T_Eff_Plasma"),       FLinearColor(0.10f, 0.88f, 1.0f) },
		{ ERanVfxArchetype::Bullet,    TEXT("Bullet"),    TEXT("/Game/RanEffects/Niagara/NS_Ran_Bullet.NS_Ran_Bullet"),       TEXT("/Game/RanEffects/T_Eff_Flare.T_Eff_Flare"),         FLinearColor(0.45f, 0.92f, 1.0f) },
		{ ERanVfxArchetype::SwordWave, TEXT("SwordWave"), TEXT("/Game/RanEffects/Niagara/NS_Ran_SwordWave.NS_Ran_SwordWave"), TEXT("/Game/RanEffects/T_Eff_Slash.T_Eff_Slash"),         FLinearColor(1.0f, 0.84f, 0.20f) },
		{ ERanVfxArchetype::HitSpark,  TEXT("HitSpark"),  TEXT("/Game/RanEffects/Niagara/NS_Ran_HitSpark.NS_Ran_HitSpark"),   TEXT("/Game/RanEffects/T_Eff_Nova.T_Eff_Nova"),           FLinearColor(1.0f, 0.76f, 0.22f) }
	};

	const FRanArchetypeDef& GetArchetypeDef(ERanVfxArchetype Archetype)
	{
		const int32 Idx = FMath::Clamp(static_cast<int32>(Archetype), 0, static_cast<int32>(ERanVfxArchetype::Count) - 1);
		return GRanArchetypes[Idx];
	}

	ARanPlayerController* ResolveControllerFromContext(UObject* WorldContext)
	{
		if (ARanPlayerController* DirectPC = Cast<ARanPlayerController>(WorldContext))
		{
			return DirectPC;
		}
		if (UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr)
		{
			return Cast<ARanPlayerController>(W->GetFirstPlayerController());
		}
		return nullptr;
	}

	const TCHAR* GetLegacyBgmFallback(const FString& Stem)
	{
		if (Stem == TEXT("intro")) return TEXT("BGM_Ran_Intro");
		if (Stem == TEXT("market")) return TEXT("BGM_Ran_Market");
		if (Stem == TEXT("safe_zone") || Stem == TEXT("c1") || Stem == TEXT("centerarea")) return TEXT("BGM_Ran_SafeZone");
		if (Stem == TEXT("ran12") || Stem == TEXT("campus")) return TEXT("BGM_Ran_Campus");
		if (Stem == TEXT("ran11")) return TEXT("BGM_Ran_School2");
		if (Stem == TEXT("ran09")) return TEXT("BGM_Ran_School3");
		if (Stem == TEXT("m7a") || Stem == TEXT("ran07")) return TEXT("BGM_Ran_Field");
		if (Stem == TEXT("s1") || Stem == TEXT("m6a") || Stem == TEXT("underground")) return TEXT("BGM_Ran_Underground");
		return TEXT("BGM_Ran_Campus");
	}

	const TCHAR* GWeaponTrailNiagaraPath = TEXT("/Game/RanEffects/Niagara/NS_Ran_WeaponTrail.NS_Ran_WeaponTrail");
	const TCHAR* GHitFlashOverlayMatPath = TEXT("/Game/RanEffects/M_RanHitFlash_Overlay.M_RanHitFlash_Overlay");
	const TCHAR* GImpactDecalMatPaths[static_cast<int32>(ERanImpactDecalType::Count)] = {
		TEXT("/Game/RanEffects/Decals/M_RanImpactDecal_Fire.M_RanImpactDecal_Fire"),
		TEXT("/Game/RanEffects/Decals/M_RanImpactDecal_Ice.M_RanImpactDecal_Ice"),
		TEXT("/Game/RanEffects/Decals/M_RanImpactDecal_Lightning.M_RanImpactDecal_Lightning"),
		TEXT("/Game/RanEffects/Decals/M_RanImpactDecal_Poison.M_RanImpactDecal_Poison"),
		TEXT("/Game/RanEffects/Decals/M_RanImpactDecal_Slash.M_RanImpactDecal_Slash")
	};

	struct FSkillLightSlot
	{
		TWeakObjectPtr<UPointLightComponent> Light;
		double StartTime = 0.0;
		float Age = 0.0f;
		float Duration = 0.45f;
		float PeakIntensity = 25000.0f;
		bool bActive = false;
	};

	struct FImpactDecalSlot
	{
		TWeakObjectPtr<UDecalComponent> Decal;
		TWeakObjectPtr<UMaterialInstanceDynamic> MID;
		float Age = 0.0f;
		float Duration = 4.0f;
		float BaseOpacity = 0.92f;
		bool bActive = false;
	};

	struct FWeaponTrailEntry
	{
		TWeakObjectPtr<UNiagaraComponent> Comp;
		TWeakObjectPtr<USceneComponent> AttachTarget;
		float ActiveRemaining = 0.0f;
		float FadeRemaining = 0.0f;
		float ElapsedSinceTrigger = 0.0f;
		bool bDeactivated = false;
	};

	const TCHAR* GEgpAdditiveMatPath = TEXT("/Game/RanEffects/M_RanLevelEff_Additive.M_RanLevelEff_Additive");
	const TCHAR* GEgpAlphaMatPath    = TEXT("/Game/RanEffects/M_RanLevelEff_Alpha.M_RanLevelEff_Alpha");
	const TCHAR* GEgpFallbackMatPath = TEXT("/Game/RanEffects/M_RanNiagara_Sprite.M_RanNiagara_Sprite");
	const TCHAR* GEgpPlaneMeshPath   = TEXT("/Engine/BasicShapes/Plane.Plane");
	constexpr int32 MaxTransientEgpLayers = 64;
	constexpr int32 MaxPendingSkillImpacts = 16;

	struct FTransientEgpLayerVisual
	{
		TWeakObjectPtr<USceneComponent> Comp;
		TWeakObjectPtr<USceneComponent> Comp2;
		TWeakObjectPtr<UMaterialInstanceDynamic> MID;
		FLinearColor BaseTint = FLinearColor::White;
		float Age = 0.0f;
		float LifeTime = 1.0f;
		float SizeStart = 60.0f;
		float SizeEnd = 100.0f;
		float VerticalAspect = 1.0f;
		float BaseYawDeg = 0.0f;
		float SpinSpeedDegPerSec = 0.0f;
		bool bIsGround = false;
		bool bIsCrossed3D = false;
		bool bIsRibbon3D = false;
	};

	struct FPersistentDropEgpAuraLayer
	{
		TWeakObjectPtr<USceneComponent> CompA;
		TWeakObjectPtr<USceneComponent> CompB;
		TWeakObjectPtr<UMaterialInstanceDynamic> MID;
		FLinearColor BaseTint = FLinearColor::White;
		float BaseWidthCm = 48.0f;
		float BaseHeightCm = 80.0f;
		float BaseYawDeg = 0.0f;
		float SpinSpeedDeg = 0.0f;
		float PhaseOffset = 0.0f;
		bool bIsGround = false;
	};

	struct FPersistentDropEgpAuraEntry
	{
		int32 DropEntityID = 0;
		FVector WorldPos = FVector::ZeroVector;
		float Age = 0.0f;
		TArray<FPersistentDropEgpAuraLayer> Layers;
		TWeakObjectPtr<UPointLightComponent> GlowLight;
	};

	constexpr int32 MaxPersistentDropEgpAuras = 48;

	void DestroyDropAuraEntry(FPersistentDropEgpAuraEntry& Entry)
	{
		for (FPersistentDropEgpAuraLayer& Layer : Entry.Layers)
		{
			if (USceneComponent* CA = Layer.CompA.Get())
			{
				if (IsValid(CA)) CA->DestroyComponent();
			}
			if (USceneComponent* CB = Layer.CompB.Get())
			{
				if (IsValid(CB)) CB->DestroyComponent();
			}
		}
		Entry.Layers.Reset();
		if (UPointLightComponent* LC = Entry.GlowLight.Get())
		{
			if (IsValid(LC)) LC->DestroyComponent();
		}
		Entry.GlowLight.Reset();
	}

	struct FActiveSkillProjectile
	{
		TWeakObjectPtr<ARanPlayerController> PC;
		TWeakObjectPtr<AActor> TargetActor;
		TWeakObjectPtr<USceneComponent> RootComp;
		TWeakObjectPtr<UNiagaraComponent> TrailComp;
		TWeakObjectPtr<UPointLightComponent> LightComp;
		FVector StartPos = FVector::ZeroVector;
		FVector EndPos = FVector::ZeroVector;
		FLinearColor Tint = FLinearColor(0.25f, 0.90f, 1.0f, 1.0f);
		ERanVfxArchetype ImpactArchetype = ERanVfxArchetype::HitSpark;
		FString ImpactSfxKey;
		float Age = 0.0f;
		float TravelTime = 0.22f;
		float ImpactScale = 1.0f;
		bool bSpawnImpactDecal = true;
	};

	struct FBodyEffectFlashEntry
	{
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<UMaterialInterface> PrevOverlay;
		TWeakObjectPtr<UMaterialInstanceDynamic> PulseMID;
		TArray<TWeakObjectPtr<USkeletalMeshComponent>> SkelComps;
		FLinearColor Tint = FLinearColor(1.0f, 0.72f, 0.25f, 1.0f);
		float Remaining = 0.0f;
		float Duration = 1.6f;
		float Intensity = 1.2f;
	};

	struct FPendingSkillImpact
	{
		TWeakObjectPtr<ARanPlayerController> PC;
		TWeakObjectPtr<AActor> CasterActor;
		TWeakObjectPtr<AActor> TargetActor;
		FRanSkillEffectsEntry SkillFx;
		FVector CasterPos = FVector::ZeroVector;
		FVector TargetPos = FVector::ZeroVector;
		float YawDeg = 0.0f;
		int32 QualityTier = 2;
		int32 RemainingBudget = 8;
		TSet<FString> PlayedSfx;
		FTimerHandle TimerHandle;
		bool bDispatched = false;
	};

	struct FRanCombatPoolState
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AActor> LightPoolActor;
		FSkillLightSlot LightSlots[FRanVfxAudioManager::MaxConcurrentSkillLights];
		TWeakObjectPtr<AActor> DecalPoolActor;
		FImpactDecalSlot DecalSlots[FRanVfxAudioManager::MaxPooledImpactDecals];
		int32 DecalRingWriteIdx = 0;
		TArray<FWeaponTrailEntry> ActiveTrails;

		// Phase E pools & caches
		TWeakObjectPtr<AActor> EgpPoolActor;
		TArray<FTransientEgpLayerVisual> ActiveEgpLayers;
		TMap<int32, FPersistentDropEgpAuraEntry> ActiveDropEgpAuras;
		TArray<FActiveSkillProjectile> ActiveProjectiles;
		TArray<FBodyEffectFlashEntry> ActiveBodyEffectFlashes;
		TMap<FObjectKey, TArray<TWeakObjectPtr<UAudioComponent>>> ActiveLoopingAnimAudio;
		TMap<FObjectKey, TArray<FTimerHandle>> ActiveAnimTimers;
		TArray<TSharedPtr<FPendingSkillImpact>> PendingSkillImpacts;
		TMap<FString, TStrongObjectPtr<USoundWave>> CachedSfxMap;
		TMap<FString, TStrongObjectPtr<UTexture2D>> CachedEffTextures;
		TStrongObjectPtr<UMaterialInterface> CachedEgpAdditiveMat;
		TStrongObjectPtr<UMaterialInterface> CachedEgpAlphaMat;
		TStrongObjectPtr<UMaterialInterface> CachedEgpSpriteMat;
		TStrongObjectPtr<UStaticMesh> CachedPlaneMesh;
		TStrongObjectPtr<UMaterialInterface> CachedHitFlashMat;
	};

	void ResetPoolState(FRanCombatPoolState& Pool, UWorld* WorldForTimers)
	{
		if (WorldForTimers && IsValid(WorldForTimers))
		{
			FTimerManager& TM = WorldForTimers->GetTimerManager();
			for (auto& Pair : Pool.ActiveAnimTimers)
			{
				for (FTimerHandle& H : Pair.Value)
				{
					TM.ClearTimer(H);
				}
			}
			for (const TSharedPtr<FPendingSkillImpact>& Pending : Pool.PendingSkillImpacts)
			{
				if (Pending.IsValid())
				{
					TM.ClearTimer(Pending->TimerHandle);
					Pending->bDispatched = true;
				}
			}
		}
		Pool.ActiveAnimTimers.Reset();
		Pool.PendingSkillImpacts.Reset();

		for (auto& Pair : Pool.ActiveLoopingAnimAudio)
		{
			for (const TWeakObjectPtr<UAudioComponent>& WeakAC : Pair.Value)
			{
				if (UAudioComponent* AC = WeakAC.Get())
				{
					if (IsValid(AC))
					{
						AC->Stop();
						AC->DestroyComponent();
					}
				}
			}
		}
		Pool.ActiveLoopingAnimAudio.Reset();

		for (FBodyEffectFlashEntry& Flash : Pool.ActiveBodyEffectFlashes)
		{
			UMaterialInstanceDynamic* PulseMID = Flash.PulseMID.Get();
			UMaterialInterface* PrevMat = Flash.PrevOverlay.Get();
			for (const TWeakObjectPtr<USkeletalMeshComponent>& WeakSkel : Flash.SkelComps)
			{
				if (USkeletalMeshComponent* Skel = WeakSkel.Get())
				{
					if (IsValid(Skel) && (!PulseMID || Skel->GetOverlayMaterial() == PulseMID))
					{
						Skel->SetOverlayMaterial(PrevMat);
					}
				}
			}
		}
		Pool.ActiveBodyEffectFlashes.Reset();

		for (FTransientEgpLayerVisual& EgpVis : Pool.ActiveEgpLayers)
		{
			if (USceneComponent* Comp = EgpVis.Comp.Get())
			{
				if (IsValid(Comp))
				{
					Comp->DestroyComponent();
				}
			}
			if (USceneComponent* Comp2 = EgpVis.Comp2.Get())
			{
				if (IsValid(Comp2))
				{
					Comp2->DestroyComponent();
				}
			}
		}
		Pool.ActiveEgpLayers.Reset();

		for (auto& DropPair : Pool.ActiveDropEgpAuras)
		{
			DestroyDropAuraEntry(DropPair.Value);
		}
		Pool.ActiveDropEgpAuras.Reset();

		for (FActiveSkillProjectile& Proj : Pool.ActiveProjectiles)
		{
			if (UNiagaraComponent* NC = Proj.TrailComp.Get()) { if (IsValid(NC)) { NC->DeactivateImmediate(); NC->DestroyComponent(); } }
			if (UPointLightComponent* LC = Proj.LightComp.Get()) { if (IsValid(LC)) LC->DestroyComponent(); }
			if (USceneComponent* RC = Proj.RootComp.Get()) { if (IsValid(RC)) RC->DestroyComponent(); }
		}
		Pool.ActiveProjectiles.Reset();

		if (AActor* EA = Pool.EgpPoolActor.Get())
		{
			if (IsValid(EA)) EA->Destroy();
		}
		Pool.EgpPoolActor.Reset();

		if (AActor* LA = Pool.LightPoolActor.Get())
		{
			if (IsValid(LA)) LA->Destroy();
		}
		Pool.LightPoolActor.Reset();
		for (FSkillLightSlot& S : Pool.LightSlots) S = FSkillLightSlot();

		if (AActor* DA = Pool.DecalPoolActor.Get())
		{
			if (IsValid(DA)) DA->Destroy();
		}
		Pool.DecalPoolActor.Reset();
		for (FImpactDecalSlot& D : Pool.DecalSlots) D = FImpactDecalSlot();
		Pool.DecalRingWriteIdx = 0;

		for (FWeaponTrailEntry& Entry : Pool.ActiveTrails)
		{
			if (UNiagaraComponent* Comp = Entry.Comp.Get())
			{
				if (IsValid(Comp))
				{
					Comp->DeactivateImmediate();
					Comp->DestroyComponent();
				}
			}
		}
		Pool.ActiveTrails.Reset();

		Pool.CachedSfxMap.Reset();
		Pool.CachedEffTextures.Reset();
		Pool.CachedEgpAdditiveMat.Reset();
		Pool.CachedEgpAlphaMat.Reset();
		Pool.CachedEgpSpriteMat.Reset();
		Pool.CachedPlaneMesh.Reset();
		Pool.CachedHitFlashMat.Reset();
	}

	FRanCombatPoolState& GetPoolState(UWorld* World)
	{
		static FRanCombatPoolState GState;
		if (World && GState.World.Get() != World)
		{
			UWorld* OldWorld = GState.World.Get();
			ResetPoolState(GState, OldWorld);
			GState.World = World;
		}
		return GState;
	}

	struct FRanAmbientEmitterEntry
	{
		FString WavStem;
		FVector WorldPos = FVector::ZeroVector;
		float MinRangeCm = 150.0f;
		float MaxRangeCm = 750.0f;
		float DefVolume = 1.0f;
		float LoopTime = 0.0f;
		bool bLoop = false;
		bool bPlaying = false;
		bool bPlayedOnceInRange = false;
		float ReplayCooldown = 0.0f;
		TWeakObjectPtr<UAudioComponent> AudioComp;
		TStrongObjectPtr<USoundWave> BaseSoundWave;
		TStrongObjectPtr<USoundWave> EffectiveSoundWave;
	};

	struct FRanAmbientSoundWorldState
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AActor> HostActor;
		FString ActiveWldStem;
		TArray<FRanAmbientEmitterEntry> Entries;
		int32 LastMapDefs = 0;
		int32 LastActiveVoices = 0;
		int32 LastCulled = 0;
		int32 LastMissingWav = 0;
	};

	FRanAmbientSoundWorldState& GetAmbientSoundState()
	{
		static FRanAmbientSoundWorldState State;
		return State;
	}

	int32 GetAmbientVoiceCapForTier(int32 QualityTier)
	{
		switch (FMath::Clamp(QualityTier, 0, 3))
		{
		case 0: return 4;   // Low
		case 1: return 8;   // Medium
		case 2: return 14;  // High
		default: return 20; // Epic
		}
	}

	int32 GetQualityTierEgpLayerCap(int32 QualityTier)
	{
		switch (FMath::Clamp(QualityTier, 0, 3))
		{
		case 0: return 4;
		case 1: return 8;
		case 2: return 14;
		default: return INT32_MAX;
		}
	}

	FString SanitizeRanEffTexStem(const FString& RawStem)
	{
		FString S = RawStem.TrimStartAndEnd();
		int32 SlashIdx = INDEX_NONE;
		if (S.FindLastChar(TEXT('/'), SlashIdx))
		{
			S = S.Mid(SlashIdx + 1);
		}
		if (S.FindLastChar(TEXT('\\'), SlashIdx))
		{
			S = S.Mid(SlashIdx + 1);
		}
		for (const TCHAR* Ext : { TEXT(".dds"), TEXT(".tga"), TEXT(".bmp"), TEXT(".png"), TEXT(".jpg") })
		{
			if (S.EndsWith(Ext, ESearchCase::IgnoreCase))
			{
				S.LeftChopInline(FCString::Strlen(Ext));
				break;
			}
		}

		// Mirror Python: re.sub(r"[^A-Za-z0-9_\-]+", "_", stem).strip(".")
		FString Out;
		Out.Reserve(S.Len());
		bool bPrevUnderscore = false;
		for (int32 i = 0; i < S.Len(); ++i)
		{
			const TCHAR Ch = S[i];
			const bool bAllowed =
				(Ch >= TEXT('A') && Ch <= TEXT('Z')) ||
				(Ch >= TEXT('a') && Ch <= TEXT('z')) ||
				(Ch >= TEXT('0') && Ch <= TEXT('9')) ||
				Ch == TEXT('_') ||
				Ch == TEXT('-');
			if (bAllowed)
			{
				Out.AppendChar(Ch);
				bPrevUnderscore = false;
			}
			else if (!bPrevUnderscore)
			{
				Out.AppendChar(TEXT('_'));
				bPrevUnderscore = true;
			}
		}
		return Out.ToLower();
	}

	UMaterialInterface* LoadEgpBaseMaterial(int32 BlendMode, FRanCombatPoolState& Pool)
	{
		// v4.9.3: Match Juver2010 DxEffect m_nBlend exactly: 0..3 = Additive (D3DBLEND_ONE), >= 4 = Alpha Translucent
		if (BlendMode <= 3)
		{
			if (!Pool.CachedEgpAdditiveMat.IsValid())
			{
				if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, GEgpAdditiveMatPath))
				{
					Pool.CachedEgpAdditiveMat = TStrongObjectPtr<UMaterialInterface>(M);
				}
			}
			if (Pool.CachedEgpAdditiveMat.IsValid()) return Pool.CachedEgpAdditiveMat.Get();
		}
		else
		{
			if (!Pool.CachedEgpAlphaMat.IsValid())
			{
				if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, GEgpAlphaMatPath))
				{
					Pool.CachedEgpAlphaMat = TStrongObjectPtr<UMaterialInterface>(M);
				}
			}
			if (Pool.CachedEgpAlphaMat.IsValid()) return Pool.CachedEgpAlphaMat.Get();
		}

		if (!Pool.CachedEgpSpriteMat.IsValid())
		{
			UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, GEgpFallbackMatPath);
			if (!M)
			{
				M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			}
			if (M)
			{
				Pool.CachedEgpSpriteMat = TStrongObjectPtr<UMaterialInterface>(M);
			}
		}
		return Pool.CachedEgpSpriteMat.Get();
	}

	UTexture2D* LoadEgpTexture(const FString& TextureStem, FRanCombatPoolState& Pool)
	{
		TArray<FString> Parts;
		TextureStem.ParseIntoArray(Parts, TEXT(";"), true);
		if (Parts.Num() == 0)
		{
			Parts.Add(TextureStem);
		}
		for (const FString& Part : Parts)
		{
			const FString Clean = SanitizeRanEffTexStem(Part);
			if (Clean.IsEmpty()) continue;
			if (const TStrongObjectPtr<UTexture2D>* Found = Pool.CachedEffTextures.Find(Clean))
			{
				if (Found->IsValid())
				{
					return Found->Get();
				}
				continue;
			}

			const FString StemNoPrefix = Clean.StartsWith(TEXT("t_eff_")) ? Clean.Mid(6) : Clean;
			const FString PrimaryPath = FString::Printf(TEXT("/Game/RanEffects/LevelEditTex/T_Eff_%s.T_Eff_%s"), *StemNoPrefix, *StemNoPrefix);
			UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *PrimaryPath);
			if (!Tex)
			{
				const FString AltPath = FString::Printf(TEXT("/Game/RanEffects/T_Eff_%s.T_Eff_%s"), *StemNoPrefix, *StemNoPrefix);
				Tex = LoadObject<UTexture2D>(nullptr, *AltPath);
			}
			Pool.CachedEffTextures.Add(Clean, TStrongObjectPtr<UTexture2D>(Tex));
			if (Tex)
			{
				return Tex;
			}
		}
		return nullptr;
	}

	AActor* EnsureEgpPoolActor(UWorld* World, FRanCombatPoolState& Pool)
	{
		if (!World) return nullptr;
		if (AActor* Existing = Pool.EgpPoolActor.Get())
		{
			if (IsValid(Existing)) return Existing;
		}
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.ObjectFlags |= RF_Transient;
		AActor* Host = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
		if (Host)
		{
			Host->Tags.AddUnique(TEXT("RanPhaseEEgpPool"));
			USceneComponent* Root = NewObject<USceneComponent>(Host, TEXT("EgpPoolRoot"));
			Host->SetRootComponent(Root);
			Root->RegisterComponent();
			Pool.EgpPoolActor = Host;
		}
		return Host;
	}

	bool TryMatchNiagaraArchetypeFromEgp(const FString& EgpStem, const FString& TextureStem, ERanVfxArchetype& OutArch)
	{
		const FString Combined = (EgpStem + TEXT(" ") + TextureStem).ToLower();
		if (Combined.Contains(TEXT("fire")) || Combined.Contains(TEXT("flame")) || Combined.Contains(TEXT("burn")) || Combined.Contains(TEXT("lava")))
		{
			OutArch = ERanVfxArchetype::Fire;
			return true;
		}
		if (Combined.Contains(TEXT("ice")) || Combined.Contains(TEXT("frost")) || Combined.Contains(TEXT("cold")))
		{
			OutArch = ERanVfxArchetype::Ice;
			return true;
		}
		if (Combined.Contains(TEXT("light")) || Combined.Contains(TEXT("elec")) || Combined.Contains(TEXT("thunder")))
		{
			OutArch = ERanVfxArchetype::Lightning;
			return true;
		}
		if (Combined.Contains(TEXT("poison")) || Combined.Contains(TEXT("venom")))
		{
			OutArch = ERanVfxArchetype::Poison;
			return true;
		}
		if (Combined.Contains(TEXT("heal")) || Combined.Contains(TEXT("cure")))
		{
			OutArch = ERanVfxArchetype::Heal;
			return true;
		}
		if (Combined.Contains(TEXT("slash")) || Combined.Contains(TEXT("sword")) || Combined.Contains(TEXT("cut")))
		{
			OutArch = ERanVfxArchetype::SwordWave;
			return true;
		}
		if (Combined.Contains(TEXT("laser")) || Combined.Contains(TEXT("beam")) || Combined.Contains(TEXT("plasma")))
		{
			OutArch = ERanVfxArchetype::Laser;
			return true;
		}
		if (Combined.Contains(TEXT("bullet")) || Combined.Contains(TEXT("shot")))
		{
			OutArch = ERanVfxArchetype::Bullet;
			return true;
		}
		if (Combined.Contains(TEXT("buff")) || Combined.Contains(TEXT("aura")) || Combined.Contains(TEXT("magic")) || Combined.Contains(TEXT("ring")))
		{
			OutArch = ERanVfxArchetype::Buff;
			return true;
		}
		return false;
	}

	FVector FindActorStrikePos(AActor* OwnerActor, const FVector& FallbackPos)
	{
		if (!OwnerActor || !IsValid(OwnerActor))
		{
			return FallbackPos + FVector(0.0, 0.0, 85.0);
		}
		TArray<USkeletalMeshComponent*> Skels;
		OwnerActor->GetComponents<USkeletalMeshComponent>(Skels);
		static const FName HandSockets[] = {
			FName(TEXT("Bip01_R_Hand")),
			FName(TEXT("Bip01 R Hand")),
			FName(TEXT("Bip01_L_Hand")),
			FName(TEXT("Bip01 L Hand"))
		};
		for (USkeletalMeshComponent* Skel : Skels)
		{
			if (!Skel || !IsValid(Skel)) continue;
			for (const FName& Sock : HandSockets)
			{
				if (Skel->DoesSocketExist(Sock))
				{
					return Skel->GetSocketLocation(Sock);
				}
			}
		}
		return OwnerActor->GetActorLocation() + OwnerActor->GetActorForwardVector() * 65.0 + FVector(0.0, 0.0, 85.0);
	}

	int32 ResolveQualityTier(UWorld* World)
	{
		if (World)
		{
			if (ARanPlayerController* PC = Cast<ARanPlayerController>(World->GetFirstPlayerController()))
			{
				return FMath::Clamp(PC->GetActiveGraphicsQuality(), 0, 3);
			}
		}
		return 2;
	}

	float GetPresetNiagaraRateScale(int32 QualityTier)
	{
		switch (FMath::Clamp(QualityTier, 0, 3))
		{
		case 0: return 0.25f;
		case 1: return 0.50f;
		case 2: return 0.85f;
		default: return 1.00f;
		}
	}

	ERanImpactDecalType ArchetypeToImpactDecalType(ERanVfxArchetype Arch)
	{
		switch (Arch)
		{
		case ERanVfxArchetype::Fire: return ERanImpactDecalType::Fire;
		case ERanVfxArchetype::Ice: return ERanImpactDecalType::Ice;
		case ERanVfxArchetype::Lightning:
		case ERanVfxArchetype::Laser:
			return ERanImpactDecalType::Lightning;
		case ERanVfxArchetype::Poison: return ERanImpactDecalType::Poison;
		default: return ERanImpactDecalType::Slash;
		}
	}

	USceneComponent* FindLocalWeaponAttachComp(ARanPlayerController* PC)
	{
		if (!PC) return nullptr;
		if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(PC->GetPawn()))
		{
			TArray<UStaticMeshComponent*> SMComps;
			RC->GetComponents<UStaticMeshComponent>(SMComps);
			for (UStaticMeshComponent* C : SMComps)
			{
				if (C && C->GetName() == TEXT("EquippedWeaponMesh") && C->IsVisible())
				{
					return C;
				}
			}
			if (USkeletalMeshComponent* Skel = RC->GetMesh())
			{
				return Skel;
			}
		}
		return nullptr;
	}
}

const TCHAR* FRanVfxAudioManager::GetNiagaraAssetPath(ERanVfxArchetype Archetype)
{
	return GetArchetypeDef(Archetype).AssetPath;
}

const TCHAR* FRanVfxAudioManager::GetArchetypeName(ERanVfxArchetype Archetype)
{
	return GetArchetypeDef(Archetype).Name;
}

UNiagaraSystem* FRanVfxAudioManager::LoadOrGetNiagaraSystem(ARanPlayerController* PC, ERanVfxArchetype Archetype)
{
	const FRanArchetypeDef& Def = GetArchetypeDef(Archetype);
	const FString Key(Def.Name);
	if (PC)
	{
		if (TObjectPtr<UNiagaraSystem>* Found = PC->CachedNiagaraSystems.Find(Key))
		{
			if (Found->Get())
			{
				return Found->Get();
			}
		}
	}
	UNiagaraSystem* Loaded = LoadObject<UNiagaraSystem>(nullptr, Def.AssetPath);
	if (PC && Loaded)
	{
		PC->CachedNiagaraSystems.Add(Key, Loaded);
	}
	return Loaded;
}

int32 FRanVfxAudioManager::PreloadAllAssets(ARanPlayerController* PC)
{
	if (!PC) return 0;

	int32 LoadedNiagara = 0;
	for (int32 i = 0; i < static_cast<int32>(ERanVfxArchetype::Count); ++i)
	{
		if (LoadOrGetNiagaraSystem(PC, static_cast<ERanVfxArchetype>(i)) != nullptr)
		{
			++LoadedNiagara;
		}
	}

	static const TCHAR* CoreSfxKeys[] = {
		TEXT("SFX_Ran_Footstep_01"), TEXT("SFX_Ran_Footstep_02"), TEXT("SFX_Ran_Footstep_03"), TEXT("SFX_Ran_Footstep_04"),
		TEXT("SFX_Ran_Sword_Cast"), TEXT("SFX_Ran_Sword_Hit"),
		TEXT("SFX_Ran_Knuckle_Cast"), TEXT("SFX_Ran_Knuckle_Hit"),
		TEXT("SFX_Ran_Bow_Cast"), TEXT("SFX_Ran_Bow_Hit"),
		TEXT("SFX_Ran_Staff_Cast"),
		TEXT("SFX_Ran_Gun_Cast"), TEXT("SFX_Ran_Gun_Hit"),
		TEXT("SFX_Ran_Elem_Fire"), TEXT("SFX_Ran_Elem_Ice"), TEXT("SFX_Ran_Elem_Lightning"), TEXT("SFX_Ran_Elem_Poison"), TEXT("SFX_Ran_Elem_Heal"),
		TEXT("SFX_Ran_CritHit"),
		TEXT("SFX_Ran_Mob_Hit"), TEXT("SFX_Ran_Mob_Die"),
		TEXT("SFX_Ran_Boss_Hit"), TEXT("SFX_Ran_Boss_Die"),
		TEXT("SFX_Ran_PC_Hurt"), TEXT("SFX_Ran_PC_Die"),
		TEXT("SFX_Ran_Coin"), TEXT("SFX_Ran_Loot"),
		TEXT("SFX_Ran_Warp"), TEXT("SFX_Ran_Click"), TEXT("SFX_Ran_Inven"), TEXT("SFX_Ran_Potion"), TEXT("SFX_Ran_LevelUp"),
		TEXT("SFX_Ran_Rain_Ambient"),
		TEXT("SFX_Ran_Skill"), TEXT("SFX_Ran_Sword"), TEXT("SFX_Ran_Gun"), TEXT("SFX_Ran_Hit"),
		// Phase C (v4.5.0) expanded SFX bank
		TEXT("SFX_Ran_Box_Open"), TEXT("SFX_Ran_Grind_OK"), TEXT("SFX_Ran_Grind_Fail"),
		TEXT("SFX_Ran_Trade_OK"), TEXT("SFX_Ran_SkillLearn"), TEXT("SFX_Ran_Teleport"),
		TEXT("SFX_Ran_Vehicle_Mount"), TEXT("SFX_Ran_Vehicle_Dismount"),
		TEXT("SFX_Ran_UI_Open"), TEXT("SFX_Ran_UI_Close"),
		TEXT("SFX_Ran_Quest_Start"), TEXT("SFX_Ran_Quest_Complete"),
		TEXT("SFX_Ran_Scythe_Cast"), TEXT("SFX_Ran_Scythe_Hit"),
		TEXT("SFX_Ran_Dagger_Cast"), TEXT("SFX_Ran_Dagger_Hit"),
		TEXT("SFX_Ran_Elem_Buff"), TEXT("SFX_Ran_Elem_Laser"), TEXT("SFX_Ran_Elem_SwordWave"),
		TEXT("SFX_Ran_Mob_Attack_01"), TEXT("SFX_Ran_Mob_Attack_02"), TEXT("SFX_Ran_Mob_Attack_03"), TEXT("SFX_Ran_Mob_Attack_04"),
		TEXT("SFX_Ran_Boss_Attack"), TEXT("SFX_Ran_Mob_Step"),
		TEXT("SFX_Ran_CD_01"), TEXT("SFX_Ran_CD_02"), TEXT("SFX_Ran_CD_03"), TEXT("SFX_Ran_CD_04"), TEXT("SFX_Ran_CD_05"),
		TEXT("SFX_Ran_PKCombo_00"), TEXT("SFX_Ran_PKCombo_01"), TEXT("SFX_Ran_PKCombo_02"), TEXT("SFX_Ran_PKCombo_03"),
		TEXT("SFX_Ran_PKCombo_04"), TEXT("SFX_Ran_PKCombo_05"), TEXT("SFX_Ran_PKCombo_06"), TEXT("SFX_Ran_PKCombo_07"),
		TEXT("SFX_Ran_PKCombo_08"), TEXT("SFX_Ran_PKCombo_09"), TEXT("SFX_Ran_PKCombo_10"), TEXT("SFX_Ran_PKCombo_11"),
		TEXT("SFX_Ran_PKCombo_12"), TEXT("SFX_Ran_PKCombo_13")
	};
	for (const TCHAR* Key : CoreSfxKeys)
	{
		ResolveSoundWave(PC, Key);
	}

	// Preload M3 Weapon Trail, Hit Flash Overlay & Ground Impact Decal materials
	LoadObject<UNiagaraSystem>(nullptr, GWeaponTrailNiagaraPath);
	LoadObject<UMaterialInterface>(nullptr, GHitFlashOverlayMatPath);
	for (const TCHAR* DecalMatPath : GImpactDecalMatPaths)
	{
		LoadObject<UMaterialInterface>(nullptr, DecalMatPath);
	}

	int32 RegSfxTotal = 0;
	int32 RegSfxResolved = 0;
	if (UGameInstance* GI = PC->GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			for (const auto& Pair : Net->GetAudioRegistryMap())
			{
				if (!Pair.Key.StartsWith(TEXT("bgm_")))
				{
					++RegSfxTotal;
					if (ResolveSoundWave(PC, Pair.Key) != nullptr)
					{
						++RegSfxResolved;
					}
				}
			}
		}
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("RanTestSfx")) || FParse::Param(FCommandLine::Get(), TEXT("RanTestVfx")))
	{
		UE_LOG(LogTemp, Display, TEXT("[PhaseC][SFX] Preloaded Niagara=%d CachedSFX=%d RegistrySFX=%d/%d"),
			LoadedNiagara, GetLoadedSfxCount(PC), RegSfxResolved, RegSfxTotal);
	}

	return LoadedNiagara;
}

int32 FRanVfxAudioManager::AuditAndLogSfxBank(ARanPlayerController* PC)
{
	if (!PC) return 0;
	PreloadAllAssets(PC);

	int32 RegSfxTotal = 0;
	int32 RegSfxDirectLoaded = 0;
	int32 RegSfxFailed = 0;
	TArray<FString> FailedKeys;

	if (UGameInstance* GI = PC->GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			for (const auto& Pair : Net->GetAudioRegistryMap())
			{
				if (Pair.Key.StartsWith(TEXT("bgm_")))
				{
					continue;
				}
				++RegSfxTotal;
				USoundWave* Direct = (!Pair.Value.IsEmpty()) ? LoadObject<USoundWave>(nullptr, *Pair.Value) : nullptr;
				if (Direct)
				{
					++RegSfxDirectLoaded;
				}
				else
				{
					++RegSfxFailed;
					if (FailedKeys.Num() < 12)
					{
						FailedKeys.Add(FString::Printf(TEXT("%s->%s"), *Pair.Key, *Pair.Value));
					}
				}
			}
		}
	}

	const int32 CachedCount = GetLoadedSfxCount(PC);
	UE_LOG(LogTemp, Display, TEXT("[PhaseC][SFX] Audit RegistrySFX=%d DirectLoaded=%d Failed=%d CachedTotal=%d"),
		RegSfxTotal, RegSfxDirectLoaded, RegSfxFailed, CachedCount);
	if (FailedKeys.Num() > 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PhaseC][SFX] FailedSamples: %s"), *FString::Join(FailedKeys, TEXT(", ")));
	}
	return RegSfxDirectLoaded;
}

int32 FRanVfxAudioManager::GetLoadedNiagaraCount(ARanPlayerController* PC)
{
	if (!PC) return 0;
	int32 Count = 0;
	for (int32 i = 0; i < static_cast<int32>(ERanVfxArchetype::Count); ++i)
	{
		if (LoadOrGetNiagaraSystem(PC, static_cast<ERanVfxArchetype>(i)) != nullptr)
		{
			++Count;
		}
	}
	return Count;
}

int32 FRanVfxAudioManager::GetLoadedSfxCount(ARanPlayerController* PC)
{
	if (!PC) return 0;
	int32 Count = 0;
	for (const auto& Pair : PC->CachedSoundWaves)
	{
		if (Pair.Value.Get() != nullptr)
		{
			++Count;
		}
	}
	return Count;
}

UNiagaraComponent* FRanVfxAudioManager::SpawnSkillNiagara(
	UObject* WorldContext,
	ERanVfxArchetype Archetype,
	const FVector& WorldPos,
	const FRotator& Rot,
	const FLinearColor& Tint,
	float Scale)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;

	ARanPlayerController* PC = ResolveControllerFromContext(WorldContext);
	UNiagaraSystem* Sys = LoadOrGetNiagaraSystem(PC, Archetype);
	const float ClampedScale = FMath::Clamp(Scale, 0.25f, 4.0f);
	const int32 QualityTier = ResolveQualityTier(World);
	const float RateScale = GetPresetNiagaraRateScale(QualityTier);

	if (Sys)
	{
		UNiagaraComponent* Comp = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			World,
			Sys,
			WorldPos,
			Rot,
			FVector(ClampedScale),
			true,
			true,
			ENCPoolMethod::AutoRelease);
		if (Comp)
		{
			Comp->SetColorParameter(TEXT("TintColor"), Tint);
			Comp->SetVariableLinearColor(TEXT("User.TintColor"), Tint);
			Comp->SetFloatParameter(TEXT("VfxScale"), ClampedScale);
			Comp->SetVariableFloat(TEXT("User.VfxScale"), ClampedScale);
			Comp->SetVariableFloat(TEXT("User.SpawnRateScale"), RateScale);
			return Comp;
		}
	}

	// Fallback if Niagara asset is missing: transient burst ring + pooled Dynamic Skill Light
	if (PC)
	{
		const FRanArchetypeDef& Def = GetArchetypeDef(Archetype);
		PC->SpawnSkillVfxRing(WorldPos, Tint, 3.6f * ClampedScale, 0.55f, Def.FallbackRingTex);
	}
	else
	{
		SpawnDynamicSkillLight(World, WorldPos, Tint, 28000.0f, 520.0f * ClampedScale, 0.45f);
	}
	return nullptr;
}

FLinearColor FRanVfxAudioManager::GetWeaponTrailTintForClass(int32 WeaponClassIdx)
{
	switch (FMath::Clamp(WeaponClassIdx, 0, 6))
	{
	case 0: return FLinearColor(1.00f, 0.42f, 0.12f, 1.0f); // Brawler fiery orange
	case 2: return FLinearColor(0.28f, 0.96f, 0.52f, 1.0f); // Archer emerald wind
	case 3: return FLinearColor(0.45f, 0.58f, 1.00f, 1.0f); // Shaman arcane blue-violet
	case 4: return FLinearColor(0.14f, 0.90f, 1.00f, 1.0f); // Gunner cyan plasma
	case 5: return FLinearColor(0.75f, 0.28f, 1.00f, 1.0f); // Extreme/Scythe violet
	case 6: return FLinearColor(0.95f, 0.25f, 0.55f, 1.0f); // Assassin crimson-magenta
	default: return FLinearColor(1.00f, 0.84f, 0.22f, 1.0f); // Swordsman gold
	}
}

UNiagaraComponent* FRanVfxAudioManager::AttachOrTriggerWeaponTrail(USceneComponent* AttachComp, const FLinearColor& Tint, float Duration)
{
	if (!AttachComp || !IsValid(AttachComp)) return nullptr;
	UWorld* World = AttachComp->GetWorld();
	if (!World) return nullptr;

	FRanCombatPoolState& Pool = GetPoolState(World);
	const float ClampedDur = FMath::Clamp(Duration, 0.12f, 2.0f);
	const int32 QualityTier = ResolveQualityTier(World);
	const float RateScale = GetPresetNiagaraRateScale(QualityTier);

	// Deduplicate rapid double-triggers on the same weapon component within 0.10s
	for (FWeaponTrailEntry& Entry : Pool.ActiveTrails)
	{
		if (Entry.AttachTarget.Get() == AttachComp && Entry.Comp.IsValid() && !Entry.bDeactivated && Entry.ElapsedSinceTrigger < 0.10f)
		{
			Entry.ActiveRemaining = FMath::Max(Entry.ActiveRemaining, ClampedDur);
			Entry.Comp->SetVariableLinearColor(TEXT("User.TintColor"), Tint);
			Entry.Comp->SetVariableFloat(TEXT("User.SpawnRateScale"), RateScale);
			return Entry.Comp.Get();
		}
	}

	// Cap active trails cleanly to avoid leaks during intense combat
	while (Pool.ActiveTrails.Num() >= 8)
	{
		if (UNiagaraComponent* OldComp = Pool.ActiveTrails[0].Comp.Get())
		{
			OldComp->DeactivateImmediate();
			OldComp->DestroyComponent();
		}
		Pool.ActiveTrails.RemoveAt(0);
	}

	UNiagaraSystem* TrailSys = LoadObject<UNiagaraSystem>(nullptr, GWeaponTrailNiagaraPath);
	if (!TrailSys) return nullptr;

	// Attach near weapon tip/center if it's a static weapon mesh, or at Bip01_R_Hand socket on SkeletalMesh
	FName SocketName = NAME_None;
	FVector LocalOffset = FVector::ZeroVector;
	if (USkeletalMeshComponent* Skel = Cast<USkeletalMeshComponent>(AttachComp))
	{
		if (Skel->DoesSocketExist(TEXT("Bip01_R_Hand")))
		{
			SocketName = TEXT("Bip01_R_Hand");
		}
	}
	else if (UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(AttachComp))
	{
		if (SM->GetStaticMesh())
		{
			const FBoxSphereBounds B = SM->GetStaticMesh()->GetBounds();
			LocalOffset = FVector(0.0f, 0.0f, FMath::Clamp(B.BoxExtent.Z * 0.45f, 0.0f, 38.0f));
		}
	}

	UNiagaraComponent* TrailComp = UNiagaraFunctionLibrary::SpawnSystemAttached(
		TrailSys,
		AttachComp,
		SocketName,
		LocalOffset,
		FRotator::ZeroRotator,
		EAttachLocation::KeepRelativeOffset,
		false, // Managed by PoolState so existing ribbon segments fade cleanly
		true,
		ENCPoolMethod::None,
		true);

	if (TrailComp)
	{
		TrailComp->SetVariableLinearColor(TEXT("User.TintColor"), Tint);
		TrailComp->SetVariableFloat(TEXT("User.VfxScale"), 1.0f);
		TrailComp->SetVariableFloat(TEXT("User.SpawnRateScale"), RateScale);

		FWeaponTrailEntry NewEntry;
		NewEntry.Comp = TrailComp;
		NewEntry.AttachTarget = AttachComp;
		NewEntry.ActiveRemaining = ClampedDur;
		NewEntry.FadeRemaining = 0.35f;
		NewEntry.ElapsedSinceTrigger = 0.0f;
		NewEntry.bDeactivated = false;
		Pool.ActiveTrails.Add(NewEntry);
	}
	return TrailComp;
}

void FRanVfxAudioManager::SpawnDynamicSkillLight(
	UWorld* World,
	const FVector& Loc,
	const FLinearColor& Color,
	float Intensity,
	float Radius,
	float Duration)
{
	if (!World) return;

	// Low quality preset disables dynamic combat skill bounce lights cleanly
	const int32 QualityTier = ResolveQualityTier(World);
	if (QualityTier <= 0) return;

	FRanCombatPoolState& Pool = GetPoolState(World);
	AActor* PoolActor = Pool.LightPoolActor.Get();
	if (!PoolActor || !IsValid(PoolActor))
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.ObjectFlags |= RF_Transient;
		PoolActor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
		if (!PoolActor) return;
		PoolActor->Tags.AddUnique(TEXT("RanM3SkillLightPoolActor"));
		USceneComponent* Root = NewObject<USceneComponent>(PoolActor, TEXT("SkillLightPoolRoot"));
		PoolActor->SetRootComponent(Root);
		Root->RegisterComponent();
		Pool.LightPoolActor = PoolActor;
	}

	int32 ChosenIdx = INDEX_NONE;
	double OldestTime = TNumericLimits<double>::Max();
	int32 OldestIdx = 0;

	for (int32 i = 0; i < MaxConcurrentSkillLights; ++i)
	{
		FSkillLightSlot& Slot = Pool.LightSlots[i];
		if (!Slot.bActive || !Slot.Light.IsValid())
		{
			ChosenIdx = i;
			break;
		}
		if (Slot.StartTime < OldestTime)
		{
			OldestTime = Slot.StartTime;
			OldestIdx = i;
		}
	}
	if (ChosenIdx == INDEX_NONE)
	{
		ChosenIdx = OldestIdx;
	}

	FSkillLightSlot& TargetSlot = Pool.LightSlots[ChosenIdx];
	UPointLightComponent* LightComp = TargetSlot.Light.Get();
	if (!LightComp || !IsValid(LightComp))
	{
		LightComp = NewObject<UPointLightComponent>(PoolActor, *FString::Printf(TEXT("SkillLightSlot_%d"), ChosenIdx));
		if (!LightComp) return;
		LightComp->SetupAttachment(PoolActor->GetRootComponent());
		LightComp->bUseInverseSquaredFalloff = true;
		LightComp->SetSourceRadius(28.0f);
		LightComp->SetCastShadows(false);
		LightComp->RegisterComponent();
		TargetSlot.Light = LightComp;
	}

	const float ClampedDur = FMath::Clamp(Duration, 0.10f, 3.0f);
	const float ScaledIntensity = FMath::Clamp(Intensity, 400.0f, 22000.0f) * ((QualityTier == 1) ? 0.65f : 1.0f);
	const float ClampedRadius = FMath::Clamp(Radius, 120.0f, 950.0f);

	LightComp->SetWorldLocation(Loc);
	LightComp->SetLightColor(Color);
	LightComp->SetIntensity(ScaledIntensity);
	LightComp->SetAttenuationRadius(ClampedRadius);
	LightComp->SetVisibility(true);

	TargetSlot.StartTime = FPlatformTime::Seconds();
	TargetSlot.Age = 0.0f;
	TargetSlot.Duration = ClampedDur;
	TargetSlot.PeakIntensity = ScaledIntensity;
	TargetSlot.bActive = true;
}

void FRanVfxAudioManager::SpawnPooledImpactDecal(
	UWorld* World,
	const FVector& ImpactLoc,
	ERanImpactDecalType Type,
	const FVector& Size,
	float Duration)
{
	if (!World) return;
	const int32 TypeIdx = FMath::Clamp(static_cast<int32>(Type), 0, static_cast<int32>(ERanImpactDecalType::Count) - 1);
	UMaterialInterface* BaseDecalMat = LoadObject<UMaterialInterface>(nullptr, GImpactDecalMatPaths[TypeIdx]);
	if (!BaseDecalMat) return;

	FRanCombatPoolState& Pool = GetPoolState(World);
	AActor* PoolActor = Pool.DecalPoolActor.Get();
	if (!PoolActor || !IsValid(PoolActor))
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.ObjectFlags |= RF_Transient;
		PoolActor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
		if (!PoolActor) return;
		PoolActor->Tags.AddUnique(TEXT("RanM3ImpactDecalPoolActor"));
		USceneComponent* Root = NewObject<USceneComponent>(PoolActor, TEXT("ImpactDecalPoolRoot"));
		PoolActor->SetRootComponent(Root);
		Root->RegisterComponent();
		Pool.DecalPoolActor = PoolActor;
	}

	const int32 SlotIdx = Pool.DecalRingWriteIdx % MaxPooledImpactDecals;
	Pool.DecalRingWriteIdx = (Pool.DecalRingWriteIdx + 1) % MaxPooledImpactDecals;

	FImpactDecalSlot& Slot = Pool.DecalSlots[SlotIdx];
	UDecalComponent* DC = Slot.Decal.Get();
	if (!DC || !IsValid(DC))
	{
		DC = NewObject<UDecalComponent>(PoolActor, *FString::Printf(TEXT("RanImpactDecal_%d"), SlotIdx));
		if (!DC) return;
		DC->SetupAttachment(PoolActor->GetRootComponent());
		DC->SortOrder = 2;
		DC->FadeScreenSize = 0.001f;
		DC->RegisterComponent();
		Slot.Decal = DC;
	}

	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseDecalMat, PoolActor);
	if (MID)
	{
		MID->SetScalarParameterValue(TEXT("DecalOpacity"), 0.92f);
		DC->SetDecalMaterial(MID);
		Slot.MID = MID;
	}
	else
	{
		DC->SetDecalMaterial(BaseDecalMat);
		Slot.MID.Reset();
	}

	// Ground trace with -Y-scaled winding safety (GetDeterminant() < 0 -> negate ImpactNormal)
	FVector PlaceLoc = ImpactLoc;
	FVector EffectiveNormal = FVector::UpVector;
	FHitResult Hit;
	FCollisionQueryParams QP(SCENE_QUERY_STAT(RanM3ImpactDecalTrace), false);
	if (APawn* LocalPawn = World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr)
	{
		QP.AddIgnoredActor(LocalPawn);
	}
	if (World->LineTraceSingleByChannel(Hit, ImpactLoc + FVector(0.0, 0.0, 120.0), ImpactLoc - FVector(0.0, 0.0, 260.0), ECC_WorldStatic, QP) && Hit.bBlockingHit)
	{
		PlaceLoc = Hit.ImpactPoint + FVector(0.0, 0.0, 2.0);
		EffectiveNormal = Hit.ImpactNormal;
		if (Hit.Component.IsValid() && Hit.Component->GetComponentTransform().GetDeterminant() < 0.0f)
		{
			EffectiveNormal = -EffectiveNormal;
		}
		if (EffectiveNormal.Z < 0.25f)
		{
			EffectiveNormal = FVector::UpVector;
		}
	}
	else
	{
		PlaceLoc.Z -= 48.0;
	}

	const float DeterministicYaw = FMath::Fmod(FMath::Abs(static_cast<float>(ImpactLoc.X * 0.37 + ImpactLoc.Y * 0.73)), 360.0f);
	const float YawRad = FMath::DegreesToRadians(DeterministicYaw);
	const FVector Fwd(FMath::Cos(YawRad), FMath::Sin(YawRad), 0.0f);
	const FRotator DecalRot = FRotationMatrix::MakeFromXZ(-EffectiveNormal, Fwd).Rotator();

	DC->DecalSize = FVector(FMath::Max(Size.X, 24.0f), FMath::Max(Size.Y, 45.0f), FMath::Max(Size.Z, 45.0f));
	DC->SetWorldLocationAndRotation(PlaceLoc, DecalRot);
	DC->SetVisibility(true);
	DC->SetHiddenInGame(false);

	Slot.Age = 0.0f;
	Slot.Duration = FMath::Clamp(Duration, 1.0f, 10.0f);
	Slot.BaseOpacity = 0.92f;
	Slot.bActive = true;
}

void FRanVfxAudioManager::TriggerCritCameraShake(ARanPlayerController* PC, float Intensity)
{
	if (!PC || !PC->IsCombatShakeEnabled() || !PC->IsInWorldGameplay())
	{
		return;
	}
	PC->TriggerCombatMicroShake(Intensity);
}

void FRanVfxAudioManager::TickCombatPools(UWorld* World, float DeltaTime)
{
	if (!World) return;
	FRanCombatPoolState& Pool = GetPoolState(World);

	// 1. Update capped dynamic skill lights (<= 4)
	for (int32 i = 0; i < MaxConcurrentSkillLights; ++i)
	{
		FSkillLightSlot& Slot = Pool.LightSlots[i];
		if (!Slot.bActive) continue;

		UPointLightComponent* LightComp = Slot.Light.Get();
		if (!LightComp || !IsValid(LightComp))
		{
			Slot.bActive = false;
			continue;
		}
		Slot.Age += DeltaTime;
		if (Slot.Age >= Slot.Duration)
		{
			LightComp->SetIntensity(0.0f);
			LightComp->SetVisibility(false);
			Slot.bActive = false;
		}
		else
		{
			const float Alpha = FMath::Clamp(Slot.Age / FMath::Max(Slot.Duration, 0.01f), 0.0f, 1.0f);
			const float FadeCurve = (1.0f - Alpha) * (1.0f - Alpha);
			LightComp->SetIntensity(Slot.PeakIntensity * FadeCurve);
		}
	}

	// 2. Update pooled ground impact decals (<= 16, auto-fade over last 1.2s of Duration)
	for (int32 i = 0; i < MaxPooledImpactDecals; ++i)
	{
		FImpactDecalSlot& Slot = Pool.DecalSlots[i];
		if (!Slot.bActive) continue;

		UDecalComponent* DC = Slot.Decal.Get();
		if (!DC || !IsValid(DC))
		{
			Slot.bActive = false;
			continue;
		}
		Slot.Age += DeltaTime;
		if (Slot.Age >= Slot.Duration)
		{
			DC->SetVisibility(false);
			DC->SetHiddenInGame(true);
			Slot.bActive = false;
		}
		else
		{
			const float FadeWindow = FMath::Min(1.2f, Slot.Duration * 0.35f);
			const float Remaining = Slot.Duration - Slot.Age;
			const float FadeFactor = (Remaining < FadeWindow) ? FMath::Clamp(Remaining / FMath::Max(FadeWindow, 0.01f), 0.0f, 1.0f) : 1.0f;
			if (UMaterialInstanceDynamic* MID = Slot.MID.Get())
			{
				MID->SetScalarParameterValue(TEXT("DecalOpacity"), Slot.BaseOpacity * FadeFactor);
			}
		}
	}

	// 3. Update active weapon trail ribbons (deactivate at Duration, destroy after tail fade)
	for (int32 i = Pool.ActiveTrails.Num() - 1; i >= 0; --i)
	{
		FWeaponTrailEntry& Entry = Pool.ActiveTrails[i];
		Entry.ElapsedSinceTrigger += DeltaTime;
		UNiagaraComponent* Comp = Entry.Comp.Get();
		if (!Comp || !IsValid(Comp))
		{
			Pool.ActiveTrails.RemoveAtSwap(i);
			continue;
		}
		if (!Entry.bDeactivated)
		{
			Entry.ActiveRemaining -= DeltaTime;
			if (Entry.ActiveRemaining <= 0.0f)
			{
				Comp->Deactivate();
				Entry.bDeactivated = true;
			}
		}
		else
		{
			Entry.FadeRemaining -= DeltaTime;
			if (Entry.FadeRemaining <= 0.0f)
			{
				Comp->DestroyComponent();
				Pool.ActiveTrails.RemoveAtSwap(i);
			}
		}
	}

	// 4. Update transient Phase E .egp skill/effectchar layers
	for (int32 i = Pool.ActiveEgpLayers.Num() - 1; i >= 0; --i)
	{
		FTransientEgpLayerVisual& Vis = Pool.ActiveEgpLayers[i];
		USceneComponent* Comp = Vis.Comp.Get();
		if (!Comp || !IsValid(Comp))
		{
			if (USceneComponent* Comp2 = Vis.Comp2.Get())
			{
				if (IsValid(Comp2)) Comp2->DestroyComponent();
			}
			Pool.ActiveEgpLayers.RemoveAtSwap(i);
			continue;
		}
		Vis.Age += DeltaTime;
		if (Vis.Age >= Vis.LifeTime)
		{
			Comp->DestroyComponent();
			if (USceneComponent* Comp2 = Vis.Comp2.Get())
			{
				if (IsValid(Comp2)) Comp2->DestroyComponent();
			}
			Pool.ActiveEgpLayers.RemoveAtSwap(i);
			continue;
		}

		const float Alpha = FMath::Clamp(Vis.Age / FMath::Max(Vis.LifeTime, 0.01f), 0.0f, 1.0f);
		const float Fade = (Alpha < 0.15f)
			? FMath::Clamp(Alpha / 0.15f, 0.0f, 1.0f)
			: FMath::Clamp(1.0f - (Alpha - 0.15f) / 0.85f, 0.0f, 1.0f);
		const float CurSize = FMath::Lerp(Vis.SizeStart, Vis.SizeEnd, Alpha);

		if (UMaterialInstanceDynamic* MID = Vis.MID.Get())
		{
			FLinearColor AnimTint = Vis.BaseTint;
			AnimTint.A = FMath::Clamp(Vis.BaseTint.A * Fade, 0.0f, 1.0f);
			MID->SetVectorParameterValue(TEXT("TintColor"), AnimTint);
			MID->SetScalarParameterValue(TEXT("Opacity"), AnimTint.A);
		}

		if (Vis.bIsCrossed3D)
		{
			const float WScale = FMath::Clamp(CurSize / 100.0f, 0.18f, 12.0f);
			const float HScale = FMath::Clamp((CurSize * Vis.VerticalAspect) / 100.0f, 0.22f, 14.0f);
			const double CurYaw = static_cast<double>(Vis.BaseYawDeg) + static_cast<double>(Vis.SpinSpeedDegPerSec) * static_cast<double>(Vis.Age);
			Comp->SetWorldRotation(FRotator(90.0, CurYaw, 0.0));
			Comp->SetWorldScale3D(FVector(HScale, WScale, 1.0f));
			if (USceneComponent* Comp2 = Vis.Comp2.Get(); Comp2 && IsValid(Comp2))
			{
				Comp2->SetWorldRotation(FRotator(90.0, CurYaw + 90.0, 0.0));
				Comp2->SetWorldScale3D(FVector(HScale, WScale, 1.0f));
			}
		}
		else if (Vis.bIsRibbon3D)
		{
			const float LenScale = FMath::Clamp((CurSize * 1.45f) / 100.0f, 0.25f, 12.0f);
			const float WidScale = FMath::Clamp((CurSize * 0.45f) / 100.0f, 0.12f, 6.0f);
			Comp->SetWorldScale3D(FVector(LenScale, WidScale, 1.0f));
			if (USceneComponent* Comp2 = Vis.Comp2.Get(); Comp2 && IsValid(Comp2))
			{
				Comp2->SetWorldScale3D(FVector(LenScale, WidScale, 1.0f));
			}
		}
		else if (Vis.bIsGround)
		{
			const float PlaneScale = FMath::Clamp(CurSize / 100.0f, 0.2f, 14.0f);
			Comp->SetWorldScale3D(FVector(PlaneScale, PlaneScale, 1.0f));
			if (USceneComponent* Comp2 = Vis.Comp2.Get(); Comp2 && IsValid(Comp2))
			{
				const float CrossH = FMath::Clamp((CurSize * Vis.VerticalAspect) / 100.0f, 0.22f, 14.0f);
				Comp2->SetWorldScale3D(FVector(CrossH, PlaneScale, 1.0f));
			}
		}
		else if (UMaterialBillboardComponent* Bill = Cast<UMaterialBillboardComponent>(Comp))
		{
			if (Bill->Elements.Num() > 0)
			{
				Bill->Elements[0].BaseSizeX = CurSize;
				Bill->Elements[0].BaseSizeY = CurSize;
				Bill->MarkRenderStateDirty();
			}
		}
	}

	// 4a. Update persistent field-drop .egp aura animations (q.egp / drop_rare_* / drop_unique_*)
	if (Pool.ActiveDropEgpAuras.Num() > 0)
	{
		TArray<int32> DeadDropIDs;
		for (auto& DropPair : Pool.ActiveDropEgpAuras)
		{
			FPersistentDropEgpAuraEntry& Entry = DropPair.Value;
			Entry.Age += DeltaTime;
			int32 ValidLayers = 0;
			for (FPersistentDropEgpAuraLayer& DL : Entry.Layers)
			{
				USceneComponent* CA = DL.CompA.Get();
				if (!CA || !IsValid(CA)) continue;
				ValidLayers++;

				const float Pulse = 0.78f + 0.22f * FMath::Sin(Entry.Age * 2.8f + DL.PhaseOffset);
				if (UMaterialInstanceDynamic* MID = DL.MID.Get())
				{
					FLinearColor AnimTint = DL.BaseTint;
					AnimTint.A = FMath::Clamp(DL.BaseTint.A * Pulse, 0.12f, 1.0f);
					MID->SetVectorParameterValue(TEXT("TintColor"), AnimTint);
					MID->SetScalarParameterValue(TEXT("Opacity"), AnimTint.A);
					MID->SetScalarParameterValue(TEXT("Intensity"), 0.85f + 0.35f * Pulse);
				}

				if (DL.bIsGround)
				{
					const float S = FMath::Clamp((DL.BaseWidthCm * (0.94f + 0.08f * Pulse)) / 100.0f, 0.22f, 4.0f);
					CA->SetWorldScale3D(FVector(S, S, 1.0f));
					if (DL.SpinSpeedDeg != 0.0f)
					{
						CA->SetWorldRotation(FRotator(0.0, static_cast<double>(DL.BaseYawDeg + DL.SpinSpeedDeg * Entry.Age), 0.0));
					}
				}
				else
				{
					const double YawA = static_cast<double>(DL.BaseYawDeg + DL.SpinSpeedDeg * Entry.Age);
					const float WS = FMath::Clamp(DL.BaseWidthCm / 100.0f, 0.16f, 4.0f);
					const float HS = FMath::Clamp((DL.BaseHeightCm * (0.92f + 0.10f * Pulse)) / 100.0f, 0.24f, 6.0f);
					CA->SetWorldRotation(FRotator(90.0, YawA, 0.0));
					CA->SetWorldScale3D(FVector(HS, WS, 1.0f));
					if (USceneComponent* CB = DL.CompB.Get(); CB && IsValid(CB))
					{
						CB->SetWorldRotation(FRotator(90.0, YawA + 90.0, 0.0));
						CB->SetWorldScale3D(FVector(HS, WS, 1.0f));
					}
				}
			}
			if (ValidLayers == 0)
			{
				DeadDropIDs.Add(DropPair.Key);
			}
		}
		for (int32 DeadID : DeadDropIDs)
		{
			if (FPersistentDropEgpAuraEntry* Found = Pool.ActiveDropEgpAuras.Find(DeadID))
			{
				DestroyDropAuraEntry(*Found);
				Pool.ActiveDropEgpAuras.Remove(DeadID);
			}
		}
	}

	// 4b. Update 3D Moving Skill / Ranged Attack Projectiles (v4.9.3)
	for (int32 i = Pool.ActiveProjectiles.Num() - 1; i >= 0; --i)
	{
		FActiveSkillProjectile& Proj = Pool.ActiveProjectiles[i];
		USceneComponent* RootComp = Proj.RootComp.Get();
		if (!RootComp || !IsValid(RootComp))
		{
			Pool.ActiveProjectiles.RemoveAtSwap(i);
			continue;
		}
		if (AActor* TarAct = Proj.TargetActor.Get())
		{
			if (IsValid(TarAct))
			{
				Proj.EndPos = TarAct->GetActorLocation() + FVector(0.0, 0.0, 58.0);
			}
		}
		Proj.Age += DeltaTime;
		const float T = FMath::Clamp(Proj.Age / FMath::Max(Proj.TravelTime, 0.05f), 0.0f, 1.0f);
		const FVector CurPos = FMath::Lerp(Proj.StartPos, Proj.EndPos, T);
		const FVector MoveDir = (Proj.EndPos - Proj.StartPos).GetSafeNormal();
		RootComp->SetWorldLocationAndRotation(CurPos, MoveDir.IsNearlyZero() ? FRotator::ZeroRotator : MoveDir.Rotation());

		if (T >= 1.0f)
		{
			const FVector ImpactLoc = Proj.EndPos;
			if (ARanPlayerController* PC = Proj.PC.Get())
			{
				if (IsValid(PC))
				{
					const FRotator HitRot = MoveDir.IsNearlyZero() ? FRotator::ZeroRotator : MoveDir.Rotation();
					FRanVfxAudioManager::SpawnSkillNiagara(PC, Proj.ImpactArchetype, ImpactLoc, HitRot, Proj.Tint, Proj.ImpactScale);
					if (Proj.ImpactArchetype != ERanVfxArchetype::HitSpark)
					{
						FRanVfxAudioManager::SpawnSkillNiagara(PC, ERanVfxArchetype::HitSpark, ImpactLoc, HitRot, Proj.Tint, Proj.ImpactScale * 0.85f);
					}
					FRanVfxAudioManager::SpawnDynamicSkillLight(World, ImpactLoc + FVector(0.0, 0.0, 20.0), Proj.Tint, 16000.0f, 460.0f, 0.38f);
					if (Proj.bSpawnImpactDecal)
					{
						FRanVfxAudioManager::SpawnPooledImpactDecal(
							World,
							ImpactLoc - FVector(0.0, 0.0, 55.0),
							ArchetypeToImpactDecalType(Proj.ImpactArchetype),
							FVector(46.0f, 105.0f, 105.0f),
							3.5f);
					}
					if (!Proj.ImpactSfxKey.IsEmpty())
					{
						FRanVfxAudioManager::PlayRanSfxAtLocation(PC, Proj.ImpactSfxKey, ImpactLoc, 0.72f);
					}
				}
			}
			if (UNiagaraComponent* NC = Proj.TrailComp.Get()) { if (IsValid(NC)) { NC->Deactivate(); NC->DestroyComponent(); } }
			if (UPointLightComponent* LC = Proj.LightComp.Get()) { if (IsValid(LC)) LC->DestroyComponent(); }
			RootComp->DestroyComponent();
			Pool.ActiveProjectiles.RemoveAtSwap(i);
		}
	}

	// 5. Update transient EffectChar body overlay tint pulses (without clobbering hit flash)
	for (int32 i = Pool.ActiveBodyEffectFlashes.Num() - 1; i >= 0; --i)
	{
		FBodyEffectFlashEntry& Flash = Pool.ActiveBodyEffectFlashes[i];
		AActor* Actor = Flash.Actor.Get();
		if (!Actor || !IsValid(Actor))
		{
			Pool.ActiveBodyEffectFlashes.RemoveAtSwap(i);
			continue;
		}
		Flash.Remaining -= DeltaTime;
		if (Flash.Remaining <= 0.0f)
		{
			UMaterialInstanceDynamic* PulseMID = Flash.PulseMID.Get();
			UMaterialInterface* PrevMat = Flash.PrevOverlay.Get();
			for (const TWeakObjectPtr<USkeletalMeshComponent>& WeakSkel : Flash.SkelComps)
			{
				if (USkeletalMeshComponent* Skel = WeakSkel.Get())
				{
					if (IsValid(Skel) && (!PulseMID || Skel->GetOverlayMaterial() == PulseMID))
					{
						Skel->SetOverlayMaterial(PrevMat);
					}
				}
			}
			Pool.ActiveBodyEffectFlashes.RemoveAtSwap(i);
		}
		else if (UMaterialInstanceDynamic* PulseMID = Flash.PulseMID.Get())
		{
			const float Norm = FMath::Clamp(Flash.Remaining / FMath::Max(Flash.Duration, 0.05f), 0.0f, 1.0f);
			const float Pulse = 0.65f + 0.35f * FMath::Sin(Norm * PI * 4.0f);
			const float Strength = FMath::Clamp(Flash.Intensity * Norm * Pulse, 0.0f, 2.0f);
			PulseMID->SetScalarParameterValue(TEXT("FlashStrength"), Strength);
			PulseMID->SetScalarParameterValue(TEXT("Opacity"), Strength);
		}
	}

	// 6. Prune stale looping anim audio, completed anim timers & pending impact slots
	FTimerManager& TM = World->GetTimerManager();
	for (auto It = Pool.ActiveAnimTimers.CreateIterator(); It; ++It)
	{
		UObject* KeyObj = It.Key().ResolveObjectPtr();
		if (!KeyObj || !IsValid(KeyObj))
		{
			for (FTimerHandle& H : It.Value())
			{
				TM.ClearTimer(H);
			}
			It.RemoveCurrent();
			continue;
		}
		It.Value().RemoveAll([&TM](const FTimerHandle& H)
		{
			return !H.IsValid() || !TM.IsTimerActive(H);
		});
		if (It.Value().Num() == 0)
		{
			It.RemoveCurrent();
		}
	}

	for (auto It = Pool.ActiveLoopingAnimAudio.CreateIterator(); It; ++It)
	{
		UObject* KeyObj = It.Key().ResolveObjectPtr();
		const bool bOwnerDead = (!KeyObj || !IsValid(KeyObj));
		It.Value().RemoveAll([bOwnerDead](const TWeakObjectPtr<UAudioComponent>& WeakAC)
		{
			UAudioComponent* AC = WeakAC.Get();
			if (!AC || !IsValid(AC))
			{
				return true;
			}
			if (bOwnerDead)
			{
				AC->Stop();
				AC->DestroyComponent();
				return true;
			}
			if (!AC->IsPlaying())
			{
				AC->Play(0.0f);
			}
			return false;
		});
		if (bOwnerDead || It.Value().Num() == 0)
		{
			It.RemoveCurrent();
		}
	}

	Pool.PendingSkillImpacts.RemoveAll([](const TSharedPtr<FPendingSkillImpact>& Item)
	{
		return !Item.IsValid() || Item->bDispatched || !Item->PC.IsValid();
	});
}

void FRanVfxAudioManager::ClearPoolsForWorld(UWorld* World)
{
	if (!World) return;
	ClearMapAmbientSoundsForWorld(World);
	FRanCombatPoolState& Pool = GetPoolState(World);
	ResetPoolState(Pool, World);
}

int32 FRanVfxAudioManager::GetActiveSkillLightCount(UWorld* World)
{
	if (!World) return 0;
	FRanCombatPoolState& Pool = GetPoolState(World);
	int32 Count = 0;
	for (const FSkillLightSlot& S : Pool.LightSlots)
	{
		if (S.bActive && S.Light.IsValid()) ++Count;
	}
	return Count;
}

int32 FRanVfxAudioManager::GetActiveImpactDecalCount(UWorld* World)
{
	if (!World) return 0;
	FRanCombatPoolState& Pool = GetPoolState(World);
	int32 Count = 0;
	for (const FImpactDecalSlot& D : Pool.DecalSlots)
	{
		if (D.bActive && D.Decal.IsValid()) ++Count;
	}
	return Count;
}

int32 FRanVfxAudioManager::GetActiveWeaponTrailCount(UWorld* World)
{
	if (!World) return 0;
	FRanCombatPoolState& Pool = GetPoolState(World);
	int32 Count = 0;
	for (const FWeaponTrailEntry& E : Pool.ActiveTrails)
	{
		if (E.Comp.IsValid() && !E.bDeactivated) ++Count;
	}
	return Count;
}

namespace
{
	int32 SpawnTransientEgpLayerVisual(
		ARanPlayerController* PC,
		const FRanEffectEgpLayer& Layer,
		const FVector& BasePos,
		float YawDeg,
		bool bStrikeHeight,
		float ScaleMul,
		TSet<FString>& InOutPlayedSfx)
	{
		if (!PC) return 0;
		UWorld* World = PC->GetWorld();
		if (!World) return 0;
		FRanCombatPoolState& Pool = GetPoolState(World);

		const FVector LocalDelta = URanNetBridgeSubsystem::RanPosToUnrealPos(
			FVector(Layer.LocalX, Layer.LocalY, Layer.LocalZ) * ScaleMul,
			FVector::ZeroVector,
			500.0f);
		FVector LayerWorldPos = BasePos + FRotator(0.0, static_cast<double>(YawDeg), 0.0).RotateVector(LocalDelta);
		const bool bIsGround = (Layer.TypeID == 0x0003 || Layer.TypeID == 0x0006);
		if (!bIsGround && bStrikeHeight)
		{
			LayerWorldPos.Z += 78.0;
		}
		else if (bIsGround)
		{
			LayerWorldPos.Z += 3.5;
		}

		const FLinearColor Tint(
			FMath::Clamp(Layer.ColorR, 0.0f, 1.35f),
			FMath::Clamp(Layer.ColorG, 0.0f, 1.35f),
			FMath::Clamp(Layer.ColorB, 0.0f, 1.35f),
			FMath::Clamp(Layer.ColorA > 0.01f ? Layer.ColorA * 0.65f : 0.58f, 0.08f, 0.72f));

		if (!Layer.SfxStem.IsEmpty())
		{
			const FString SfxKey = Layer.SfxStem.ToLower();
			if (!InOutPlayedSfx.Contains(SfxKey))
			{
				InOutPlayedSfx.Add(SfxKey);
				FRanVfxAudioManager::PlaySoundAtLocationByStem(PC, Layer.SfxStem, LayerWorldPos, false, nullptr, 0.76f);
			}
		}

		const float LifeTime = FMath::Clamp(Layer.LifeTime > 0.05f ? Layer.LifeTime : 0.85f, 0.22f, 2.2f);
		const bool bIsMesh3D = (Layer.TypeID == 0x0004);
		const bool bIsBlurTrail = (Layer.TypeID == 0x0008);
		const float RawStart = (bIsMesh3D || bIsBlurTrail)
			? (Layer.SizeStart > 0.05f ? Layer.SizeStart : 3.2f)
			: FMath::Max(Layer.SizeStart, 10.0f);
		const float RawEnd = (Layer.SizeEnd > 0.5f)
			? Layer.SizeEnd
			: (bIsMesh3D ? FMath::Max(RawStart * 1.45f, 4.5f) : (bIsBlurTrail ? FMath::Max(RawStart * 1.25f, 4.0f) : RawStart * 1.30f));
		// v4.9.4: Proportional RAN sizing for MESH (0..5 scale multipliers -> 35..150cm 3D meshes), BLURSYS ribbons, & combat sprites
		const float MaxStart = bIsGround ? 180.0f : ((bIsMesh3D || bIsBlurTrail) ? 135.0f : 96.0f);
		const float MaxEnd   = bIsGround ? 240.0f : ((bIsMesh3D || bIsBlurTrail) ? 170.0f : 138.0f);
		const float MeshUnitMul = (RawStart <= 12.0f && RawEnd <= 12.0f) ? 24.0f : 1.35f;
		const float SizeStartCm = (bIsMesh3D || bIsBlurTrail)
			? FMath::Clamp(RawStart * MeshUnitMul * ScaleMul, 32.0f, MaxStart)
			: FMath::Clamp(RawStart * 1.45f * ScaleMul, 24.0f, MaxStart);
		const float SizeEndCm = (bIsMesh3D || bIsBlurTrail)
			? FMath::Clamp(RawEnd * ((RawEnd <= 12.0f) ? 26.0f : 1.45f) * ScaleMul, 42.0f, MaxEnd)
			: FMath::Clamp(RawEnd * 1.55f * ScaleMul, 28.0f, MaxEnd);

		// PointLight layer (0x0013)
		if (Layer.TypeID == 0x0013)
		{
			const float LightRadius = FMath::Clamp(SizeStartCm * 3.0f, 220.0f, 900.0f);
			const float LightIntensity = FMath::Clamp(FMath::Max(Layer.Rate, 20.0f) * 280.0f, 3500.0f, 18000.0f);
			FRanVfxAudioManager::SpawnDynamicSkillLight(World, LayerWorldPos + FVector(0.0, 0.0, 60.0), Tint, LightIntensity, LightRadius, LifeTime);
			return 1;
		}

		AActor* HostActor = EnsureEgpPoolActor(World, Pool);
		if (!HostActor) return 0;

		if (Pool.ActiveEgpLayers.Num() >= MaxTransientEgpLayers)
		{
			FTransientEgpLayerVisual Oldest = Pool.ActiveEgpLayers[0];
			Pool.ActiveEgpLayers.RemoveAt(0);
			if (USceneComponent* OldComp = Oldest.Comp.Get())
			{
				if (IsValid(OldComp))
				{
					OldComp->DestroyComponent();
				}
			}
			if (USceneComponent* OldComp2 = Oldest.Comp2.Get())
			{
				if (IsValid(OldComp2))
				{
					OldComp2->DestroyComponent();
				}
			}
		}

		UMaterialInterface* BaseMat = LoadEgpBaseMaterial(Layer.BlendMode, Pool);
		UTexture2D* LayerTex = LoadEgpTexture(Layer.TextureStem, Pool);
		if (!LayerTex)
		{
			// v4.9.4: Never draw blank black/white squares when texture stem is empty or unresolved
			return 0;
		}
		UMaterialInstanceDynamic* MID = BaseMat ? UMaterialInstanceDynamic::Create(BaseMat, HostActor) : nullptr;
		if (!MID) return 0;

		MID->SetTextureParameterValue(TEXT("EffectTex"), LayerTex);
		MID->SetTextureParameterValue(TEXT("Texture"), LayerTex);
		MID->SetTextureParameterValue(TEXT("BaseTexture"), LayerTex);
		MID->SetTextureParameterValue(TEXT("EffectTexture"), LayerTex);
		MID->SetVectorParameterValue(TEXT("TintColor"), Tint);
		MID->SetScalarParameterValue(TEXT("Opacity"), Tint.A);
		const float BlendIntensity = (Layer.BlendMode == 3) ? 1.30f : ((Layer.BlendMode == 2) ? 1.05f : 0.90f);
		MID->SetScalarParameterValue(TEXT("Intensity"), BlendIntensity);

		auto GetOrLoadPlaneMesh = [&Pool]() -> UStaticMesh*
		{
			if (!Pool.CachedPlaneMesh.IsValid())
			{
				if (UStaticMesh* PM = LoadObject<UStaticMesh>(nullptr, GEgpPlaneMeshPath))
				{
					Pool.CachedPlaneMesh = TStrongObjectPtr<UStaticMesh>(PM);
				}
			}
			return Pool.CachedPlaneMesh.Get();
		};

		// v4.9.4: Authentic 3D crossed-plane / shockwave MESH (0x0004) & oriented 3D slash ribbon BLURSYS (0x0008)
		if (bIsMesh3D)
		{
			if (UStaticMesh* PlaneMesh = GetOrLoadPlaneMesh())
			{
				const FString TexLo = Layer.TextureStem.ToLower();
				const bool bIsGroundShock = TexLo.Contains(TEXT("shock")) || TexLo.Contains(TEXT("circle"))
					|| TexLo.Contains(TEXT("ring")) || TexLo.Contains(TEXT("wave")) || TexLo.Contains(TEXT("halo"));
				const bool bTallBeam = TexLo.Contains(TEXT("1d_lighting")) || TexLo.Contains(TEXT("beam"))
					|| TexLo.Contains(TEXT("lighting")) || TexLo.Contains(TEXT("thunder"));
				const float VertAspect = bTallBeam ? 1.65f : 1.05f;
				const float WScale = FMath::Clamp(SizeStartCm / 100.0f, 0.22f, 12.0f);
				const float HScale = FMath::Clamp((SizeStartCm * VertAspect) / 100.0f, 0.26f, 14.0f);

				if (bIsGroundShock)
				{
					UStaticMeshComponent* RingComp = NewObject<UStaticMeshComponent>(HostActor, NAME_None, RF_Transient);
					if (RingComp)
					{
						RingComp->SetupAttachment(HostActor->GetRootComponent());
						RingComp->SetStaticMesh(PlaneMesh);
						RingComp->SetMaterial(0, MID);
						RingComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
						RingComp->SetCastShadow(false);
						RingComp->SetWorldLocationAndRotation(BasePos + FVector(0.0, 0.0, 8.0), FRotator(0.0, static_cast<double>(YawDeg), 0.0));
						RingComp->SetWorldScale3D(FVector(WScale, WScale, 1.0f));
						RingComp->RegisterComponent();

						// Add 1 vertical crossed burst for 3D depth on power_shock02 / lightning shocks
						UStaticMeshComponent* BurstComp = NewObject<UStaticMeshComponent>(HostActor, NAME_None, RF_Transient);
						if (BurstComp)
						{
							BurstComp->SetupAttachment(HostActor->GetRootComponent());
							BurstComp->SetStaticMesh(PlaneMesh);
							BurstComp->SetMaterial(0, MID);
							BurstComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
							BurstComp->SetCastShadow(false);
							BurstComp->SetWorldLocationAndRotation(LayerWorldPos, FRotator(90.0, static_cast<double>(YawDeg), 0.0));
							BurstComp->SetWorldScale3D(FVector(HScale * 0.75f, WScale * 0.75f, 1.0f));
							BurstComp->RegisterComponent();
						}

						FTransientEgpLayerVisual Vis;
						Vis.Comp = RingComp;
						Vis.Comp2 = BurstComp;
						Vis.MID = MID;
						Vis.BaseTint = Tint;
						Vis.LifeTime = LifeTime;
						Vis.SizeStart = SizeStartCm;
						Vis.SizeEnd = SizeEndCm;
						Vis.VerticalAspect = VertAspect * 0.75f;
						Vis.BaseYawDeg = YawDeg;
						Vis.bIsGround = true;
						Pool.ActiveEgpLayers.Add(Vis);
						return 1;
					}
				}
				else
				{
					const FVector CenterPos = BasePos + FVector(0.0, 0.0, FMath::Clamp(SizeStartCm * VertAspect * 0.45f, 38.0f, 110.0f));
					UStaticMeshComponent* PlaneA = NewObject<UStaticMeshComponent>(HostActor, NAME_None, RF_Transient);
					UStaticMeshComponent* PlaneB = NewObject<UStaticMeshComponent>(HostActor, NAME_None, RF_Transient);
					if (PlaneA && PlaneB)
					{
						PlaneA->SetupAttachment(HostActor->GetRootComponent());
						PlaneA->SetStaticMesh(PlaneMesh);
						PlaneA->SetMaterial(0, MID);
						PlaneA->SetCollisionEnabled(ECollisionEnabled::NoCollision);
						PlaneA->SetCastShadow(false);
						PlaneA->SetWorldLocationAndRotation(CenterPos, FRotator(90.0, static_cast<double>(YawDeg), 0.0));
						PlaneA->SetWorldScale3D(FVector(HScale, WScale, 1.0f));
						PlaneA->RegisterComponent();

						PlaneB->SetupAttachment(HostActor->GetRootComponent());
						PlaneB->SetStaticMesh(PlaneMesh);
						PlaneB->SetMaterial(0, MID);
						PlaneB->SetCollisionEnabled(ECollisionEnabled::NoCollision);
						PlaneB->SetCastShadow(false);
						PlaneB->SetWorldLocationAndRotation(CenterPos, FRotator(90.0, static_cast<double>(YawDeg) + 90.0, 0.0));
						PlaneB->SetWorldScale3D(FVector(HScale, WScale, 1.0f));
						PlaneB->RegisterComponent();

						FTransientEgpLayerVisual Vis;
						Vis.Comp = PlaneA;
						Vis.Comp2 = PlaneB;
						Vis.MID = MID;
						Vis.BaseTint = Tint;
						Vis.LifeTime = LifeTime;
						Vis.SizeStart = SizeStartCm;
						Vis.SizeEnd = SizeEndCm;
						Vis.VerticalAspect = VertAspect;
						Vis.BaseYawDeg = YawDeg;
						Vis.SpinSpeedDegPerSec = bTallBeam ? 45.0f : 25.0f;
						Vis.bIsCrossed3D = true;
						Pool.ActiveEgpLayers.Add(Vis);
						return 1;
					}
					if (PlaneA) PlaneA->DestroyComponent();
					if (PlaneB) PlaneB->DestroyComponent();
				}
			}
		}

		if (bIsBlurTrail)
		{
			if (UStaticMesh* PlaneMesh = GetOrLoadPlaneMesh())
			{
				const float LenScale = FMath::Clamp((SizeStartCm * 1.45f) / 100.0f, 0.25f, 12.0f);
				const float WidScale = FMath::Clamp((SizeStartCm * 0.45f) / 100.0f, 0.12f, 6.0f);
				UStaticMeshComponent* RibbonA = NewObject<UStaticMeshComponent>(HostActor, NAME_None, RF_Transient);
				UStaticMeshComponent* RibbonB = NewObject<UStaticMeshComponent>(HostActor, NAME_None, RF_Transient);
				if (RibbonA && RibbonB)
				{
					RibbonA->SetupAttachment(HostActor->GetRootComponent());
					RibbonA->SetStaticMesh(PlaneMesh);
					RibbonA->SetMaterial(0, MID);
					RibbonA->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					RibbonA->SetCastShadow(false);
					RibbonA->SetWorldLocationAndRotation(LayerWorldPos, FRotator(18.0, static_cast<double>(YawDeg), 0.0));
					RibbonA->SetWorldScale3D(FVector(LenScale, WidScale, 1.0f));
					RibbonA->RegisterComponent();

					RibbonB->SetupAttachment(HostActor->GetRootComponent());
					RibbonB->SetStaticMesh(PlaneMesh);
					RibbonB->SetMaterial(0, MID);
					RibbonB->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					RibbonB->SetCastShadow(false);
					RibbonB->SetWorldLocationAndRotation(LayerWorldPos, FRotator(18.0, static_cast<double>(YawDeg), 70.0));
					RibbonB->SetWorldScale3D(FVector(LenScale, WidScale, 1.0f));
					RibbonB->RegisterComponent();

					FTransientEgpLayerVisual Vis;
					Vis.Comp = RibbonA;
					Vis.Comp2 = RibbonB;
					Vis.MID = MID;
					Vis.BaseTint = Tint;
					Vis.LifeTime = LifeTime;
					Vis.SizeStart = SizeStartCm;
					Vis.SizeEnd = SizeEndCm;
					Vis.BaseYawDeg = YawDeg;
					Vis.bIsRibbon3D = true;
					Pool.ActiveEgpLayers.Add(Vis);
					return 1;
				}
				if (RibbonA) RibbonA->DestroyComponent();
				if (RibbonB) RibbonB->DestroyComponent();
			}
		}

		if (bIsGround)
		{
			if (!Pool.CachedPlaneMesh.IsValid())
			{
				if (UStaticMesh* PM = LoadObject<UStaticMesh>(nullptr, GEgpPlaneMeshPath))
				{
					Pool.CachedPlaneMesh = TStrongObjectPtr<UStaticMesh>(PM);
				}
			}
			UStaticMesh* PlaneMesh = Pool.CachedPlaneMesh.Get();
			if (PlaneMesh)
			{
				UStaticMeshComponent* QuadComp = NewObject<UStaticMeshComponent>(HostActor, NAME_None, RF_Transient);
				if (QuadComp)
				{
					QuadComp->SetupAttachment(HostActor->GetRootComponent());
					QuadComp->SetStaticMesh(PlaneMesh);
					QuadComp->SetMaterial(0, MID);
					QuadComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					QuadComp->SetCastShadow(false);
					QuadComp->SetWorldLocationAndRotation(LayerWorldPos, FRotator(0.0, static_cast<double>(YawDeg), 0.0));
					const float PlaneScale = FMath::Clamp(SizeStartCm / 100.0f, 0.2f, 12.0f);
					QuadComp->SetWorldScale3D(FVector(PlaneScale, PlaneScale, 1.0f));
					QuadComp->RegisterComponent();

					FTransientEgpLayerVisual Vis;
					Vis.Comp = QuadComp;
					Vis.MID = MID;
					Vis.BaseTint = Tint;
					Vis.LifeTime = LifeTime;
					Vis.SizeStart = SizeStartCm;
					Vis.SizeEnd = SizeEndCm;
					Vis.bIsGround = true;
					Pool.ActiveEgpLayers.Add(Vis);

					if (Layer.TypeID == 0x0006)
					{
						ERanImpactDecalType DType = ERanImpactDecalType::Slash;
						ERanVfxArchetype MatchedArch = ERanVfxArchetype::SwordWave;
						if (TryMatchNiagaraArchetypeFromEgp(Layer.EgpStem, Layer.TextureStem, MatchedArch))
						{
							DType = ArchetypeToImpactDecalType(MatchedArch);
						}
						FRanVfxAudioManager::SpawnPooledImpactDecal(World, LayerWorldPos, DType, FVector(52.0f, SizeStartCm * 0.65f, SizeStartCm * 0.65f), FMath::Max(LifeTime * 2.5f, 3.0f));
					}
					return 1;
				}
			}
		}

		// Sprite billboard for PARTICLESYS (0x0002), SEQUENCE (0x0005), MESH/SKINMESH (0x0004/0x0011), BLURSYS (0x0008), LIGHTING (0x0009)
		UMaterialBillboardComponent* BillComp = NewObject<UMaterialBillboardComponent>(HostActor, NAME_None, RF_Transient);
		if (BillComp)
		{
			BillComp->SetupAttachment(HostActor->GetRootComponent());
			BillComp->SetWorldLocation(LayerWorldPos);
			BillComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			BillComp->SetCastShadow(false);
			BillComp->AddElement(MID, nullptr, false, SizeStartCm, SizeStartCm, nullptr);
			BillComp->RegisterComponent();

			FTransientEgpLayerVisual Vis;
			Vis.Comp = BillComp;
			Vis.MID = MID;
			Vis.BaseTint = Tint;
			Vis.LifeTime = LifeTime;
			Vis.SizeStart = SizeStartCm;
			Vis.SizeEnd = SizeEndCm;
			Vis.bIsGround = false;
			Pool.ActiveEgpLayers.Add(Vis);
			return 1;
		}
		return 0;
	}

	int32 DispatchEgpStemLayers(
		ARanPlayerController* PC,
		URanNetBridgeSubsystem* Net,
		const FString& EgpStem,
		const FVector& BasePos,
		float YawDeg,
		bool bStrikeHeight,
		int32& InOutRemainingBudget,
		TSet<FString>& InOutPlayedSfx,
		int32 QualityTier)
	{
		if (!PC || !Net || EgpStem.IsEmpty() || InOutRemainingBudget <= 0) return 0;

		const TArray<FRanEffectEgpLayer> Layers = Net->GetEffectEgpLayers(EgpStem);
		int32 Spawned = 0;
		bool bSpawnedNiagaraEnhance = false;
		// v4.9.3: Cap per-stem additive layers to 3 so stacked sprites stay crisp instead of washing out to solid white
		int32 StemVisualCap = 3;
		for (const FRanEffectEgpLayer& Layer : Layers)
		{
			if (InOutRemainingBudget <= 0 || StemVisualCap <= 0) break;
			const int32 Added = SpawnTransientEgpLayerVisual(PC, Layer, BasePos, YawDeg, bStrikeHeight, 1.0f, InOutPlayedSfx);
			if (Added > 0)
			{
				Spawned += Added;
				--InOutRemainingBudget;
				--StemVisualCap;
				if (!bSpawnedNiagaraEnhance && QualityTier >= 1 && Layer.TypeID == 0x0002)
				{
					ERanVfxArchetype Arch = ERanVfxArchetype::Buff;
					if (TryMatchNiagaraArchetypeFromEgp(EgpStem, Layer.TextureStem, Arch))
					{
						const FLinearColor Tint(
							FMath::Clamp(Layer.ColorR, 0.08f, 1.5f),
							FMath::Clamp(Layer.ColorG, 0.08f, 1.5f),
							FMath::Clamp(Layer.ColorB, 0.08f, 1.5f),
							1.0f);
						FRanVfxAudioManager::SpawnSkillNiagara(
							PC,
							Arch,
							BasePos + FVector(0.0, 0.0, bStrikeHeight ? 65.0 : 12.0),
							FRotator(0.0, static_cast<double>(YawDeg), 0.0),
							Tint,
							0.95f);
						bSpawnedNiagaraEnhance = true;
					}
				}
			}
		}
		return Spawned;
	}

	bool SlotHasStem(const FRanSkillEffectSlot& Slot, const FString& FallbackStem)
	{
		return Slot.HasAnyStem() || !FallbackStem.TrimStartAndEnd().IsEmpty();
	}

	FString ResolveSlotStem(const FRanSkillEffectSlot& Slot, const FString& FallbackStem)
	{
		const FString Primary = Slot.GetStemForElement(0).TrimStartAndEnd();
		return !Primary.IsEmpty() ? Primary : FallbackStem.TrimStartAndEnd();
	}

	bool SkillEffectsHasAnyEgpStem(const FRanSkillEffectsEntry& SkillFx)
	{
		if (SlotHasStem(SkillFx.TargSlot, SkillFx.TargEgp)) return true;
		if (SlotHasStem(SkillFx.SelfBodySlot, SkillFx.SelfBodyEgp)) return true;
		if (SlotHasStem(SkillFx.HoldoutSlot, SkillFx.HoldoutEgp)) return true;
		for (const FRanSkillEffectSlot& S : SkillFx.SelfZones)
		{
			if (S.HasAnyStem()) return true;
		}
		for (const FRanSkillEffectSlot& S : SkillFx.TargZones)
		{
			if (S.HasAnyStem()) return true;
		}
		for (const FRanSkillEffectSlot& S : SkillFx.TargBodies)
		{
			if (S.HasAnyStem()) return true;
		}
		return false;
	}

	bool IsImmediateEffectTime(int32 EffectTime)
	{
		// EMTIME_FIRST(0), EMTIME_PASSIVE(3), EMTIME_EFFECT_ACTIVATED(5) -> immediate
		// EMTIME_IMPACT(1), EMTIME_TARG_OVR(2) -> delayed via Delay4Damage / StrikeFrame
		return (EffectTime == 0 || EffectTime == 3 || EffectTime == 5);
	}

	int32 DispatchDelayedImpactSlots(
		ARanPlayerController* PC,
		URanNetBridgeSubsystem* Net,
		const FRanSkillEffectsEntry& SkillFx,
		const FVector& CasterPos,
		const FVector& TargetPos,
		float YawDeg,
		int32& InOutRemainingBudget,
		TSet<FString>& InOutPlayedSfx,
		int32 QualityTier,
		AActor* CasterActor,
		AActor* TargetActor,
		bool bIncludeImmediateToo)
	{
		if (!PC || !Net || InOutRemainingBudget <= 0) return 0;
		int32 TotalSpawned = 0;

		auto ProcessZoneOrPointSlot = [&](const FRanSkillEffectSlot& Slot, const FString& FallbackStem, const FVector& Pos, bool bIsBody, AActor* BodyActor)
		{
			if (InOutRemainingBudget <= 0) return;
			const FString Stem = ResolveSlotStem(Slot, FallbackStem);
			if (Stem.IsEmpty()) return;
			const bool bImmediate = IsImmediateEffectTime(Slot.EffectTime);
			if (!bIncludeImmediateToo && bImmediate) return;
			if (bIsBody)
			{
				if (BodyActor && IsValid(BodyActor))
				{
					const int32 BodyCnt = FRanVfxAudioManager::TriggerBodyEffectChar(PC, BodyActor, Stem, 1.8f);
					TotalSpawned += BodyCnt;
					InOutRemainingBudget = FMath::Max(0, InOutRemainingBudget - FMath::Max(BodyCnt, 1));
				}
				else
				{
					TotalSpawned += DispatchEgpStemLayers(PC, Net, Stem, Pos, YawDeg, true, InOutRemainingBudget, InOutPlayedSfx, QualityTier);
				}
				return;
			}
			const bool bStrikeHeight = (Slot.EffectPos != 0);
			TotalSpawned += DispatchEgpStemLayers(PC, Net, Stem, Pos, YawDeg, bStrikeHeight, InOutRemainingBudget, InOutPlayedSfx, QualityTier);
		};

		for (const FRanSkillEffectSlot& Slot : SkillFx.SelfZones)
		{
			ProcessZoneOrPointSlot(Slot, FString(), CasterPos, false, CasterActor);
		}
		ProcessZoneOrPointSlot(SkillFx.HoldoutSlot, SkillFx.HoldoutEgp, CasterPos, false, CasterActor);
		ProcessZoneOrPointSlot(SkillFx.SelfBodySlot, SkillFx.SelfBodyEgp, CasterPos, true, CasterActor);
		ProcessZoneOrPointSlot(SkillFx.TargSlot, SkillFx.TargEgp, TargetPos, false, TargetActor);
		for (const FRanSkillEffectSlot& Slot : SkillFx.TargZones)
		{
			ProcessZoneOrPointSlot(Slot, FString(), TargetPos, false, TargetActor);
		}
		for (const FRanSkillEffectSlot& Slot : SkillFx.TargBodies)
		{
			ProcessZoneOrPointSlot(Slot, FString(), TargetPos, true, TargetActor);
		}

		return TotalSpawned;
	}

	void FlushPendingSkillImpactForActor(UWorld* World, AActor* CasterActor)
	{
		if (!World || !CasterActor) return;
		FRanCombatPoolState& Pool = GetPoolState(World);
		FTimerManager& TM = World->GetTimerManager();

		for (const TSharedPtr<FPendingSkillImpact>& Pending : Pool.PendingSkillImpacts)
		{
			if (!Pending.IsValid() || Pending->bDispatched) continue;
			if (Pending->CasterActor.Get() != CasterActor) continue;

			TM.ClearTimer(Pending->TimerHandle);
			Pending->bDispatched = true;

			ARanPlayerController* PC = Pending->PC.Get();
			if (!PC || !IsValid(PC)) continue;
			UGameInstance* GI = PC->GetGameInstance();
			URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
			if (!Net) continue;

			const FVector TgtPos = Pending->TargetActor.IsValid()
				? Pending->TargetActor->GetActorLocation()
				: Pending->TargetPos;
			DispatchDelayedImpactSlots(
				PC,
				Net,
				Pending->SkillFx,
				Pending->CasterPos,
				TgtPos,
				Pending->YawDeg,
				Pending->RemainingBudget,
				Pending->PlayedSfx,
				Pending->QualityTier,
				Pending->CasterActor.Get(),
				Pending->TargetActor.Get(),
				false);
		}
	}
	void SpawnCombatProjectile(
		ARanPlayerController* PC,
		const FVector& CasterPos,
		const FVector& TargetPos,
		AActor* TargetActor,
		ERanVfxArchetype TrailArchetype,
		ERanVfxArchetype ImpactArchetype,
		const FLinearColor& Tint,
		const FString& ImpactSfxKey,
		float SpeedCmPerSec = 1900.0f,
		float BoltLengthScale = 0.65f,
		float ImpactScale = 1.0f,
		bool bSpawnImpactDecal = true,
		const FVector& StartLocalOffset = FVector(34.0, 0.0, 62.0))
	{
		if (!PC) return;
		UWorld* World = PC->GetWorld();
		if (!World) return;
		FRanCombatPoolState& Pool = GetPoolState(World);
		AActor* HostActor = EnsureEgpPoolActor(World, Pool);
		if (!HostActor) return;

		while (Pool.ActiveProjectiles.Num() >= 24)
		{
			FActiveSkillProjectile& Old = Pool.ActiveProjectiles[0];
			if (UNiagaraComponent* NC = Old.TrailComp.Get()) { if (IsValid(NC)) { NC->DeactivateImmediate(); NC->DestroyComponent(); } }
			if (UPointLightComponent* LC = Old.LightComp.Get()) { if (IsValid(LC)) LC->DestroyComponent(); }
			if (USceneComponent* RC = Old.RootComp.Get()) { if (IsValid(RC)) RC->DestroyComponent(); }
			Pool.ActiveProjectiles.RemoveAt(0);
		}

		const FVector Delta2D = TargetPos - CasterPos;
		const FRotator AimRot = (Delta2D.SizeSquared2D() > 16.0) ? Delta2D.Rotation() : FRotator::ZeroRotator;
		const FVector StartPos = CasterPos + AimRot.RotateVector(FVector(StartLocalOffset.X, StartLocalOffset.Y, 0.0)) + FVector(0.0, 0.0, StartLocalOffset.Z);
		const FVector EndPos = (TargetActor && IsValid(TargetActor))
			? (TargetActor->GetActorLocation() + FVector(0.0, 0.0, 58.0))
			: (TargetPos + FVector(0.0, 0.0, 58.0));
		const float Dist = FVector::Dist(StartPos, EndPos);
		const float TravelTime = FMath::Clamp(Dist / FMath::Max(SpeedCmPerSec, 600.0f), 0.10f, 0.42f);

		UStaticMesh* BoltMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* AddMat = LoadEgpBaseMaterial(0, Pool);
		UTexture2D* FlareTex = LoadEgpTexture(TEXT("flare"), Pool);
		if (!FlareTex) FlareTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/T_Eff_Flare.T_Eff_Flare"));

		UStaticMeshComponent* BoltComp = NewObject<UStaticMeshComponent>(HostActor, NAME_None, RF_Transient);
		if (!BoltComp) return;
		BoltComp->SetupAttachment(HostActor->GetRootComponent());
		if (BoltMesh) BoltComp->SetStaticMesh(BoltMesh);
		BoltComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BoltComp->SetCastShadow(false);
		BoltComp->SetWorldLocationAndRotation(StartPos, AimRot);
		BoltComp->SetWorldScale3D(FVector(BoltLengthScale, 0.14f, 0.14f));
		if (AddMat)
		{
			if (UMaterialInstanceDynamic* BoltMID = UMaterialInstanceDynamic::Create(AddMat, HostActor))
			{
				if (FlareTex) BoltMID->SetTextureParameterValue(TEXT("EffectTex"), FlareTex);
				BoltMID->SetVectorParameterValue(TEXT("TintColor"), Tint);
				BoltMID->SetScalarParameterValue(TEXT("Opacity"), 1.0f);
				BoltMID->SetScalarParameterValue(TEXT("Intensity"), 3.2f);
				BoltComp->SetMaterial(0, BoltMID);
			}
		}
		BoltComp->RegisterComponent();

		UNiagaraComponent* TrailNC = nullptr;
		if (UNiagaraSystem* Sys = FRanVfxAudioManager::LoadOrGetNiagaraSystem(PC, TrailArchetype))
		{
			TrailNC = UNiagaraFunctionLibrary::SpawnSystemAttached(
				Sys,
				BoltComp,
				NAME_None,
				FVector::ZeroVector,
				FRotator::ZeroRotator,
				FVector(0.62f),
				EAttachLocation::KeepRelativeOffset,
				false,
				ENCPoolMethod::None,
				true,
				true);
			if (TrailNC)
			{
				TrailNC->SetColorParameter(TEXT("TintColor"), Tint);
				TrailNC->SetVariableLinearColor(TEXT("User.TintColor"), Tint);
				TrailNC->SetVariableFloat(TEXT("User.VfxScale"), 0.62f);
			}
		}

		UPointLightComponent* BoltLight = NewObject<UPointLightComponent>(HostActor, NAME_None, RF_Transient);
		if (BoltLight)
		{
			BoltLight->SetupAttachment(BoltComp);
			BoltLight->SetRelativeLocation(FVector::ZeroVector);
			BoltLight->SetLightColor(Tint);
			BoltLight->SetIntensity(5500.0f);
			BoltLight->SetAttenuationRadius(240.0f);
			BoltLight->bUseInverseSquaredFalloff = false;
			BoltLight->SetCastShadows(false);
			BoltLight->RegisterComponent();
		}

		FActiveSkillProjectile Proj;
		Proj.PC = PC;
		Proj.TargetActor = TargetActor;
		Proj.RootComp = BoltComp;
		Proj.TrailComp = TrailNC;
		Proj.LightComp = BoltLight;
		Proj.StartPos = StartPos;
		Proj.EndPos = EndPos;
		Proj.Tint = Tint;
		Proj.ImpactArchetype = ImpactArchetype;
		Proj.ImpactSfxKey = ImpactSfxKey;
		Proj.Age = 0.0f;
		Proj.TravelTime = TravelTime;
		Proj.ImpactScale = ImpactScale;
		Proj.bSpawnImpactDecal = bSpawnImpactDecal;
		Pool.ActiveProjectiles.Add(Proj);
	}
}

void FRanVfxAudioManager::TriggerSkillVfxForSkill(
	ARanPlayerController* PC,
	int32 SkillMainID,
	int32 SkillSubID,
	const FVector& CasterPos,
	const FVector& TargetPos)
{
	if (!PC) return;

	FString SkillName;
	URanNetBridgeSubsystem* Net = nullptr;
	if (UGameInstance* GI = PC->GetGameInstance())
	{
		Net = GI->GetSubsystem<URanNetBridgeSubsystem>();
		if (Net)
		{
			SkillName = Net->GetSkillName(SkillMainID, SkillSubID);
		}
	}

	const FVector Delta = TargetPos - CasterPos;
	const float Dist2D = static_cast<float>(Delta.Size2D());
	const FRotator CastRot = (Delta.SizeSquared2D() > 25.0) ? Delta.Rotation() : FRotator::ZeroRotator;
	const float CastYawDeg = static_cast<float>(CastRot.Yaw);
	const int32 QualityTier = ResolveQualityTier(PC->GetWorld());

	// Resolve deterministic elemental/class visual identity FIRST so both .egp and 3D Niagara/Projectile work together seamlessly!
	const FString Low = SkillName.ToLower();
	int32 WeaponClassIdx = 1;
	if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(PC->GetPawn()))
	{
		WeaponClassIdx = RC->GetWeaponClassIdx();
	}
	int32 EffectiveClass = WeaponClassIdx;
	const bool bIsExtremeSkill = (SkillMainID >= 30 && SkillMainID <= 33);
	if (SkillMainID >= 0 && SkillMainID <= 3) EffectiveClass = 0;        // Brawler
	else if (SkillMainID >= 4 && SkillMainID <= 7) EffectiveClass = 1;   // Swordsman
	else if (SkillMainID >= 8 && SkillMainID <= 11) EffectiveClass = 2;  // Archer
	else if (SkillMainID >= 12 && SkillMainID <= 15) EffectiveClass = 3; // Shaman
	else if (bIsExtremeSkill) EffectiveClass = 1;                        // Extreme
	else if (SkillMainID >= 36 && SkillMainID <= 39) EffectiveClass = 4; // Gunner
	else if (SkillMainID >= 43 && SkillMainID <= 46) EffectiveClass = 6; // Assassin
	else if (SkillMainID >= 56 && SkillMainID <= 59) EffectiveClass = 5; // Tricker

	ERanVfxArchetype Primary = ERanVfxArchetype::SwordWave;
	ERanVfxArchetype Secondary = ERanVfxArchetype::HitSpark;
	FLinearColor PrimaryColor = GetArchetypeDef(Primary).DefaultTint;
	FLinearColor SecondaryColor = FLinearColor(0.55f, 0.85f, 1.0f);
	FString SfxKey = TEXT("SFX_Ran_Sword_Cast");
	bool bIsSelfBuffOrHeal = false;

	if (Low.Contains(TEXT("fire")) || Low.Contains(TEXT("flame")) || Low.Contains(TEXT("burn")) || Low.Contains(TEXT("inferno")) || Low.Contains(TEXT("ไฟ")) || Low.Contains(TEXT("เพลิง")))
	{
		Primary = ERanVfxArchetype::Fire; Secondary = ERanVfxArchetype::HitSpark;
		PrimaryColor = FLinearColor(1.0f, 0.34f, 0.06f); SecondaryColor = FLinearColor(1.0f, 0.78f, 0.18f);
		SfxKey = TEXT("SFX_Ran_Elem_Fire");
	}
	else if (Low.Contains(TEXT("ice")) || Low.Contains(TEXT("frost")) || Low.Contains(TEXT("cold")) || Low.Contains(TEXT("freeze")) || Low.Contains(TEXT("น้ำแข็ง")) || Low.Contains(TEXT("เยือก")))
	{
		Primary = ERanVfxArchetype::Ice; Secondary = ERanVfxArchetype::Buff;
		PrimaryColor = FLinearColor(0.32f, 0.86f, 1.0f); SecondaryColor = FLinearColor(0.85f, 0.96f, 1.0f);
		SfxKey = TEXT("SFX_Ran_Elem_Ice");
	}
	else if (Low.Contains(TEXT("light")) || Low.Contains(TEXT("elec")) || Low.Contains(TEXT("thunder")) || Low.Contains(TEXT("shock")) || Low.Contains(TEXT("สายฟ้า")) || Low.Contains(TEXT("อัสนี")))
	{
		Primary = ERanVfxArchetype::Lightning; Secondary = ERanVfxArchetype::HitSpark;
		PrimaryColor = FLinearColor(0.55f, 0.72f, 1.0f); SecondaryColor = FLinearColor(1.0f, 0.98f, 0.65f);
		SfxKey = TEXT("SFX_Ran_Elem_Lightning");
	}
	else if (Low.Contains(TEXT("poison")) || Low.Contains(TEXT("venom")) || Low.Contains(TEXT("toxic")) || Low.Contains(TEXT("acid")) || Low.Contains(TEXT("curse")) || Low.Contains(TEXT("พิษ")))
	{
		Primary = ERanVfxArchetype::Poison; Secondary = ERanVfxArchetype::HitSpark;
		PrimaryColor = FLinearColor(0.28f, 0.95f, 0.34f); SecondaryColor = FLinearColor(0.68f, 0.25f, 0.95f);
		SfxKey = TEXT("SFX_Ran_Elem_Poison");
	}
	else if (Low.Contains(TEXT("heal")) || Low.Contains(TEXT("cure")) || Low.Contains(TEXT("recover")) || Low.Contains(TEXT("ฟื้น")) || Low.Contains(TEXT("รักษา")))
	{
		Primary = ERanVfxArchetype::Heal; Secondary = ERanVfxArchetype::Buff; bIsSelfBuffOrHeal = true;
		PrimaryColor = FLinearColor(0.25f, 1.0f, 0.55f); SecondaryColor = FLinearColor(1.0f, 0.94f, 0.55f);
		SfxKey = TEXT("SFX_Ran_Elem_Heal");
	}
	else if (Low.Contains(TEXT("buff")) || Low.Contains(TEXT("aura")) || Low.Contains(TEXT("shield")) || Low.Contains(TEXT("bless")) || Low.Contains(TEXT("เสริม")))
	{
		Primary = ERanVfxArchetype::Buff; Secondary = ERanVfxArchetype::Heal; bIsSelfBuffOrHeal = true;
		PrimaryColor = FLinearColor(1.0f, 0.86f, 0.32f); SecondaryColor = FLinearColor(0.45f, 0.95f, 1.0f);
		SfxKey = TEXT("SFX_Ran_Elem_Heal");
	}
	else if (EffectiveClass == 4 && (Low.Contains(TEXT("laser")) || Low.Contains(TEXT("rail")) || Low.Contains(TEXT("plasma")) || Low.Contains(TEXT("beam")) || Low.Contains(TEXT("เลเซอร์"))))
	{
		Primary = ERanVfxArchetype::Laser; Secondary = ERanVfxArchetype::HitSpark;
		PrimaryColor = FLinearColor(0.10f, 0.88f, 1.0f); SecondaryColor = FLinearColor(0.90f, 0.98f, 1.0f);
		SfxKey = TEXT("SFX_Ran_Gun_Cast");
	}
	else if (EffectiveClass == 4 && (Low.Contains(TEXT("gun")) || Low.Contains(TEXT("shot")) || Low.Contains(TEXT("bullet")) || Low.Contains(TEXT("snipe")) || Low.Contains(TEXT("ปืน"))))
	{
		Primary = ERanVfxArchetype::Bullet; Secondary = ERanVfxArchetype::Laser;
		PrimaryColor = FLinearColor(0.45f, 0.92f, 1.0f); SecondaryColor = FLinearColor(1.0f, 0.86f, 0.35f);
		SfxKey = TEXT("SFX_Ran_Gun_Cast");
	}
	else if ((EffectiveClass == 1 || EffectiveClass == 5 || EffectiveClass == 6) && (Low.Contains(TEXT("sword")) || Low.Contains(TEXT("slash")) || Low.Contains(TEXT("blade")) || Low.Contains(TEXT("cut")) || Low.Contains(TEXT("ดาบ"))))
	{
		Primary = ERanVfxArchetype::SwordWave; Secondary = ERanVfxArchetype::Lightning;
		PrimaryColor = FLinearColor(1.0f, 0.84f, 0.20f); SecondaryColor = FLinearColor(0.55f, 0.85f, 1.0f);
		SfxKey = TEXT("SFX_Ran_Sword_Cast");
	}
	else
	{
		switch (FMath::Clamp(EffectiveClass, 0, 6))
		{
		case 0:
			Primary = ERanVfxArchetype::Fire; Secondary = ERanVfxArchetype::HitSpark;
			PrimaryColor = FLinearColor(1.0f, 0.42f, 0.12f); SecondaryColor = FLinearColor(1.0f, 0.82f, 0.30f);
			SfxKey = TEXT("SFX_Ran_Knuckle_Cast"); break;
		case 2:
			Primary = ERanVfxArchetype::Bullet; Secondary = ERanVfxArchetype::Buff;
			PrimaryColor = FLinearColor(0.24f, 0.96f, 0.52f); SecondaryColor = FLinearColor(0.85f, 1.0f, 0.65f);
			SfxKey = TEXT("SFX_Ran_Bow_Cast"); break;
		case 3:
			if ((SkillSubID & 1) == 0)
			{
				Primary = ERanVfxArchetype::Lightning; Secondary = ERanVfxArchetype::Buff;
				PrimaryColor = FLinearColor(0.45f, 0.40f, 1.0f); SecondaryColor = FLinearColor(0.20f, 0.90f, 1.0f);
				SfxKey = TEXT("SFX_Ran_Elem_Lightning");
			}
			else
			{
				Primary = ERanVfxArchetype::Ice; Secondary = ERanVfxArchetype::Buff;
				PrimaryColor = FLinearColor(0.32f, 0.86f, 1.0f); SecondaryColor = FLinearColor(0.85f, 0.96f, 1.0f);
				SfxKey = TEXT("SFX_Ran_Staff_Cast");
			}
			break;
		case 4:
			Primary = ERanVfxArchetype::Bullet; Secondary = ERanVfxArchetype::Laser;
			PrimaryColor = FLinearColor(0.10f, 0.88f, 1.0f); SecondaryColor = FLinearColor(0.85f, 0.96f, 1.0f);
			SfxKey = TEXT("SFX_Ran_Gun_Cast"); break;
		case 5:
			Primary = ERanVfxArchetype::Poison; Secondary = ERanVfxArchetype::SwordWave;
			PrimaryColor = FLinearColor(0.55f, 0.28f, 1.0f); SecondaryColor = FLinearColor(0.32f, 0.95f, 0.45f);
			SfxKey = TEXT("SFX_Ran_Scythe_Cast"); break;
		case 6:
			Primary = ERanVfxArchetype::SwordWave; Secondary = ERanVfxArchetype::HitSpark;
			PrimaryColor = FLinearColor(0.75f, 0.22f, 0.95f); SecondaryColor = FLinearColor(1.0f, 0.45f, 0.75f);
			SfxKey = TEXT("SFX_Ran_Dagger_Cast"); break;
		default:
			Primary = ERanVfxArchetype::SwordWave; Secondary = bIsExtremeSkill ? ERanVfxArchetype::Buff : ERanVfxArchetype::HitSpark;
			PrimaryColor = FLinearColor(1.0f, 0.84f, 0.20f); SecondaryColor = FLinearColor(0.55f, 0.85f, 1.0f);
			SfxKey = TEXT("SFX_Ran_Sword_Cast"); break;
		}
	}

	AActor* CasterActor = FindNearestActorNear(PC, CasterPos, 180.0f, true);
	AActor* TargetActor = FindNearestActorNear(PC, TargetPos, 240.0f, false);
	const bool bIsRangedSkill = !bIsSelfBuffOrHeal && (Dist2D > 135.0f) && (EffectiveClass == 2 || EffectiveClass == 3 || EffectiveClass == 4 || Primary == ERanVfxArchetype::Bullet || Primary == ERanVfxArchetype::Laser);

	// Phase E: Real SkillEffectsRegistry .egp VFX dispatch (additive-clean, zero black squares!)
	bool bAnyEgpDispatched = false;
	bool bPlayedAnySfx = false;
	if (Net)
	{
		FRanSkillEffectsEntry SkillFx;
		if (Net->GetSkillEffectsEntry(SkillMainID, SkillSubID, SkillFx) && SkillEffectsHasAnyEgpStem(SkillFx))
		{
			int32 RemainingBudget = GetQualityTierEgpLayerCap(QualityTier);
			TSet<FString> PlayedSfx;
			int32 ImmediateSpawned = 0;
			bool bHasDelayedImpact = false;

			auto DispatchImmediateOrCheckDelayed = [&](const FRanSkillEffectSlot& Slot, const FString& FallbackStem, const FVector& Pos, bool bIsBody, AActor* BodyActor)
			{
				const FString Stem = ResolveSlotStem(Slot, FallbackStem);
				if (Stem.IsEmpty()) return;
				if (!IsImmediateEffectTime(Slot.EffectTime))
				{
					bHasDelayedImpact = true;
					return;
				}
				if (RemainingBudget <= 0) return;
				if (bIsBody)
				{
					if (BodyActor && IsValid(BodyActor))
					{
						const int32 BodyCnt = TriggerBodyEffectChar(PC, BodyActor, Stem, 1.8f);
						ImmediateSpawned += BodyCnt;
						RemainingBudget = FMath::Max(0, RemainingBudget - FMath::Max(BodyCnt, 1));
					}
					else
					{
						ImmediateSpawned += DispatchEgpStemLayers(PC, Net, Stem, Pos, CastYawDeg, true, RemainingBudget, PlayedSfx, QualityTier);
					}
					return;
				}
				const bool bStrikeHeight = (Slot.EffectPos != 0);
				ImmediateSpawned += DispatchEgpStemLayers(PC, Net, Stem, Pos, CastYawDeg, bStrikeHeight, RemainingBudget, PlayedSfx, QualityTier);
			};

			for (const FRanSkillEffectSlot& Slot : SkillFx.SelfZones)
			{
				DispatchImmediateOrCheckDelayed(Slot, FString(), CasterPos, false, CasterActor);
			}
			DispatchImmediateOrCheckDelayed(SkillFx.HoldoutSlot, SkillFx.HoldoutEgp, CasterPos, false, CasterActor);
			DispatchImmediateOrCheckDelayed(SkillFx.SelfBodySlot, SkillFx.SelfBodyEgp, CasterPos, true, CasterActor);
			DispatchImmediateOrCheckDelayed(SkillFx.TargSlot, SkillFx.TargEgp, TargetPos, false, TargetActor);
			for (const FRanSkillEffectSlot& Slot : SkillFx.TargZones)
			{
				DispatchImmediateOrCheckDelayed(Slot, FString(), TargetPos, false, TargetActor);
			}
			for (const FRanSkillEffectSlot& Slot : SkillFx.TargBodies)
			{
				DispatchImmediateOrCheckDelayed(Slot, FString(), TargetPos, true, TargetActor);
			}

			if (bHasDelayedImpact && PC->GetWorld() && RemainingBudget > 0)
			{
				UWorld* World = PC->GetWorld();
				FRanCombatPoolState& Pool = GetPoolState(World);
				if (Pool.PendingSkillImpacts.Num() >= MaxPendingSkillImpacts)
				{
					if (Pool.PendingSkillImpacts[0].IsValid())
					{
						World->GetTimerManager().ClearTimer(Pool.PendingSkillImpacts[0]->TimerHandle);
						Pool.PendingSkillImpacts[0]->bDispatched = true;
					}
					Pool.PendingSkillImpacts.RemoveAt(0);
				}

				TSharedPtr<FPendingSkillImpact> Pending = MakeShared<FPendingSkillImpact>();
				Pending->PC = PC;
				Pending->CasterActor = CasterActor;
				Pending->TargetActor = TargetActor;
				Pending->SkillFx = SkillFx;
				Pending->CasterPos = CasterPos;
				Pending->TargetPos = TargetPos;
				Pending->YawDeg = CastYawDeg;
				Pending->QualityTier = QualityTier;
				Pending->RemainingBudget = RemainingBudget;
				Pending->PlayedSfx = PlayedSfx;
				Pending->bDispatched = false;

				const float DelaySec = FMath::Clamp(SkillFx.Delay4Damage, 0.05f, 1.5f);
				TWeakPtr<FPendingSkillImpact> WeakPending = Pending;
				World->GetTimerManager().SetTimer(
					Pending->TimerHandle,
					FTimerDelegate::CreateLambda([WeakPending]()
					{
						TSharedPtr<FPendingSkillImpact> P = WeakPending.Pin();
						if (!P.IsValid() || P->bDispatched) return;
						P->bDispatched = true;

						ARanPlayerController* LclPC = P->PC.Get();
						if (!LclPC || !IsValid(LclPC)) return;
						UGameInstance* LclGI = LclPC->GetGameInstance();
						URanNetBridgeSubsystem* LclNet = LclGI ? LclGI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
						if (!LclNet) return;

						const FVector LiveTargetPos = P->TargetActor.IsValid()
							? P->TargetActor->GetActorLocation()
							: P->TargetPos;
						DispatchDelayedImpactSlots(
							LclPC,
							LclNet,
							P->SkillFx,
							P->CasterPos,
							LiveTargetPos,
							P->YawDeg,
							P->RemainingBudget,
							P->PlayedSfx,
							P->QualityTier,
							P->CasterActor.Get(),
							P->TargetActor.Get(),
							false);
					}),
					DelaySec,
					false);
				Pool.PendingSkillImpacts.Add(Pending);
			}

			bAnyEgpDispatched = (ImmediateSpawned > 0 || bHasDelayedImpact);
			bPlayedAnySfx = (PlayedSfx.Num() > 0);
		}
	}

	// v4.9.3: ALWAYS complement .egp layers with crisp 3D Moving Projectile (ranged) or 3D Niagara Burst + Dynamic Light + Impact Decal!
	if (bIsRangedSkill)
	{
		const ERanVfxArchetype TrailArch = (Primary == ERanVfxArchetype::Laser || Primary == ERanVfxArchetype::Lightning)
			? ERanVfxArchetype::Laser
			: ERanVfxArchetype::Bullet;
		const ERanVfxArchetype ImpactArch = (Primary == ERanVfxArchetype::Bullet || Primary == ERanVfxArchetype::Laser)
			? Secondary
			: Primary;
		SpawnCombatProjectile(PC, CasterPos, TargetPos, TargetActor, TrailArch, ImpactArch, PrimaryColor, TEXT(""), 2000.0f, 0.72f, 1.15f, true);
		// Muzzle / cast burst at caster hands
		SpawnSkillNiagara(PC, ERanVfxArchetype::HitSpark, CasterPos + CastRot.RotateVector(FVector(36.0, 0.0, 62.0)), CastRot, PrimaryColor, 0.65f);
		SpawnDynamicSkillLight(PC->GetWorld(), CasterPos + FVector(0.0, 0.0, 72.0), PrimaryColor, 10000.0f, 360.0f, 0.28f);
	}
	else
	{
		const FVector BurstPos = bIsSelfBuffOrHeal ? CasterPos : TargetPos;
		SpawnSkillNiagara(PC, Primary, BurstPos + FVector(0.0, 0.0, 28.0), CastRot, PrimaryColor, bAnyEgpDispatched ? 0.95f : 1.20f);
		if (!bAnyEgpDispatched)
		{
			SpawnSkillNiagara(PC, Secondary, BurstPos + FVector(0.0, 0.0, 42.0), CastRot, SecondaryColor, 0.90f);
		}
		SpawnDynamicSkillLight(PC->GetWorld(), BurstPos + FVector(0.0, 0.0, 75.0), PrimaryColor, 14000.0f, 520.0f, 0.50f);
		if (!bIsSelfBuffOrHeal)
		{
			SpawnPooledImpactDecal(PC->GetWorld(), BurstPos, ArchetypeToImpactDecalType(Primary), FVector(52.0f, 125.0f, 125.0f), 3.8f);
		}
	}

	if (!bPlayedAnySfx)
	{
		PlayRanSfxAtLocation(PC, SfxKey, bIsSelfBuffOrHeal ? CasterPos : TargetPos, 0.74f);
	}

	if (APawn* LocalPawn = PC->GetPawn())
	{
		if (FVector::DistSquared2D(CasterPos, LocalPawn->GetActorLocation()) < 10000.0)
		{
			if (USceneComponent* AttachComp = FindLocalWeaponAttachComp(PC))
			{
				AttachOrTriggerWeaponTrail(AttachComp, PrimaryColor, 0.48f);
			}
		}
	}
}

int32 FRanVfxAudioManager::AuditSkillEgpDispatch(ARanPlayerController* PC, int32 SkillMainID, int32 SkillSubID, int32 QualityTier)
{
	if (!PC) return 0;
	UGameInstance* GI = PC->GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return 0;

	FRanSkillEffectsEntry SkillFx;
	if (!Net->GetSkillEffectsEntry(SkillMainID, SkillSubID, SkillFx) || !SkillEffectsHasAnyEgpStem(SkillFx))
	{
		return 0;
	}

	const FVector Origin = PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : FVector::ZeroVector;
	const FVector Target = Origin + FVector(220.0, 0.0, 0.0);
	int32 RemainingBudget = GetQualityTierEgpLayerCap(FMath::Clamp(QualityTier, 0, 3));
	TSet<FString> PlayedSfx;
	return DispatchDelayedImpactSlots(
		PC,
		Net,
		SkillFx,
		Origin,
		Target,
		0.0f,
		RemainingBudget,
		PlayedSfx,
		FMath::Clamp(QualityTier, 0, 3),
		PC->GetPawn(),
		nullptr,
		true);
}

int32 FRanVfxAudioManager::TriggerBodyEffectChar(ARanPlayerController* PC, AActor* TargetActor, const FString& EffectCharStem, float Duration)
{
	if (!PC || !TargetActor || !IsValid(TargetActor) || EffectCharStem.TrimStartAndEnd().IsEmpty())
	{
		return 0;
	}
	UWorld* World = PC->GetWorld();
	if (!World) return 0;
	UGameInstance* GI = PC->GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return 0;

	FRanCombatPoolState& Pool = GetPoolState(World);
	const int32 QualityTier = ResolveQualityTier(World);
	const FVector ActorPos = TargetActor->GetActorLocation();
	const float YawDeg = static_cast<float>(TargetActor->GetActorRotation().Yaw);
	TSet<FString> PlayedSfx;
	int32 TotalSpawned = 0;

	const TArray<FRanEffectCharLayer> CharLayers = Net->GetEffectCharLayers(EffectCharStem);
	FLinearColor DominantTint(1.0f, 0.72f, 0.28f, 1.0f);
	float DominantIntensity = 1.25f;
	bool bHasTint = false;

	int32 Budget = GetQualityTierEgpLayerCap(QualityTier);
	for (const FRanEffectCharLayer& CL : CharLayers)
	{
		if (!bHasTint && (CL.ColorR > 0.01f || CL.ColorG > 0.01f || CL.ColorB > 0.01f))
		{
			DominantTint = FLinearColor(
				FMath::Clamp(CL.ColorR, 0.05f, 2.0f),
				FMath::Clamp(CL.ColorG, 0.05f, 2.0f),
				FMath::Clamp(CL.ColorB, 0.05f, 2.0f),
				1.0f);
			DominantIntensity = FMath::Clamp(CL.Intensity, 0.4f, 2.5f);
			bHasTint = true;
		}
		if (!CL.EgpRef.IsEmpty() && Budget > 0)
		{
			TArray<FString> EgpParts;
			CL.EgpRef.ParseIntoArray(EgpParts, TEXT(";"), true);
			for (const FString& EgpPart : EgpParts)
			{
				if (Budget <= 0) break;
				TotalSpawned += DispatchEgpStemLayers(PC, Net, EgpPart.TrimStartAndEnd(), ActorPos, YawDeg, true, Budget, PlayedSfx, QualityTier);
			}
		}
		if (!CL.TextureStem.IsEmpty())
		{
			LoadEgpTexture(CL.TextureStem, Pool);
		}
	}

	// If stem is directly an .egp body effect (e.g. SelfBodySlot/TargBodies)
	if (CharLayers.Num() == 0 && Budget > 0)
	{
		TotalSpawned += DispatchEgpStemLayers(PC, Net, EffectCharStem, ActorPos, YawDeg, true, Budget, PlayedSfx, QualityTier);
	}

	// Transient emissive/overlay tint pulse on TargetActor's skeletal meshes
	TArray<USkeletalMeshComponent*> SkelComps;
	TargetActor->GetComponents<USkeletalMeshComponent>(SkelComps);
	if (SkelComps.Num() > 0 && (CharLayers.Num() > 0 || TotalSpawned > 0))
	{
		if (!Pool.CachedHitFlashMat.IsValid())
		{
			if (UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, GHitFlashOverlayMatPath))
			{
				Pool.CachedHitFlashMat = TStrongObjectPtr<UMaterialInterface>(BaseMat);
			}
		}
		UMaterialInterface* OverlayBase = Pool.CachedHitFlashMat.Get();
		if (OverlayBase)
		{
			// Restore any prior EffectChar pulse on this actor first
			for (int32 i = Pool.ActiveBodyEffectFlashes.Num() - 1; i >= 0; --i)
			{
				if (Pool.ActiveBodyEffectFlashes[i].Actor.Get() == TargetActor)
				{
					FBodyEffectFlashEntry& Old = Pool.ActiveBodyEffectFlashes[i];
					for (const TWeakObjectPtr<USkeletalMeshComponent>& WS : Old.SkelComps)
					{
						if (USkeletalMeshComponent* S = WS.Get())
						{
							if (IsValid(S) && S->GetOverlayMaterial() == Old.PulseMID.Get())
							{
								S->SetOverlayMaterial(Old.PrevOverlay.Get());
							}
						}
					}
					Pool.ActiveBodyEffectFlashes.RemoveAtSwap(i);
				}
			}

			UMaterialInstanceDynamic* PulseMID = UMaterialInstanceDynamic::Create(OverlayBase, TargetActor);
			if (PulseMID)
			{
				PulseMID->SetVectorParameterValue(TEXT("FlashColor"), DominantTint);
				PulseMID->SetVectorParameterValue(TEXT("TintColor"), DominantTint);
				PulseMID->SetScalarParameterValue(TEXT("FlashStrength"), FMath::Clamp(DominantIntensity * 0.65f, 0.25f, 1.5f));

				FBodyEffectFlashEntry Flash;
				Flash.Actor = TargetActor;
				Flash.PulseMID = PulseMID;
				Flash.Tint = DominantTint;
				Flash.Duration = FMath::Clamp(Duration, 0.25f, 6.0f);
				Flash.Remaining = Flash.Duration;
				Flash.Intensity = FMath::Clamp(DominantIntensity * 0.75f, 0.3f, 1.6f);
				Flash.PrevOverlay = SkelComps[0]->GetOverlayMaterial();

				for (USkeletalMeshComponent* Skel : SkelComps)
				{
					if (Skel && IsValid(Skel))
					{
						Skel->SetOverlayMaterial(PulseMID);
						Flash.SkelComps.Add(Skel);
					}
				}
				Pool.ActiveBodyEffectFlashes.Add(Flash);
				++TotalSpawned;
			}
		}
	}

	return TotalSpawned;
}

void FRanVfxAudioManager::StopLoopingAnimAudioForActor(AActor* OwnerActor)
{
	if (!OwnerActor) return;
	UWorld* World = OwnerActor->GetWorld();
	if (!World) return;
	FRanCombatPoolState& Pool = GetPoolState(World);
	const FObjectKey ActorKey(OwnerActor);

	if (TArray<FTimerHandle>* Timers = Pool.ActiveAnimTimers.Find(ActorKey))
	{
		FTimerManager& TM = World->GetTimerManager();
		for (FTimerHandle& H : *Timers)
		{
			TM.ClearTimer(H);
		}
		Pool.ActiveAnimTimers.Remove(ActorKey);
	}

	if (TArray<TWeakObjectPtr<UAudioComponent>>* Comps = Pool.ActiveLoopingAnimAudio.Find(ActorKey))
	{
		for (const TWeakObjectPtr<UAudioComponent>& WeakAC : *Comps)
		{
			if (UAudioComponent* AC = WeakAC.Get())
			{
				if (IsValid(AC))
				{
					AC->Stop();
					AC->DestroyComponent();
				}
			}
		}
		Pool.ActiveLoopingAnimAudio.Remove(ActorKey);
	}
}

void FRanVfxAudioManager::ScheduleAnimCfgEvents(
	ARanPlayerController* PC,
	AActor* OwnerActor,
	const UAnimSequence* PlayedSeq,
	const FString& CfgHintOrSkeleton,
	int32 ClipRoleMainType,
	int32 ClipSubType,
	const FVector& WorldPos,
	float PlayRate,
	int32 SkillMainID,
	int32 SkillSubID)
{
	if (!PC) return;
	UWorld* World = PC->GetWorld();
	if (!World) return;

	if (OwnerActor)
	{
		StopLoopingAnimAudioForActor(OwnerActor);
	}

	UGameInstance* GI = PC->GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	int32 EffectiveMain = ClipRoleMainType;
	int32 EffectiveSub = ClipSubType;
	if (SkillMainID >= 0)
	{
		FRanSkillEffectsEntry SkillFx;
		if (Net->GetSkillEffectsEntry(SkillMainID, SkillSubID, SkillFx))
		{
			if (SkillFx.AnimMain > 0) EffectiveMain = SkillFx.AnimMain;
			if (SkillFx.AnimSub > 0) EffectiveSub = SkillFx.AnimSub;
		}
	}

	FRanAnimCfgEntry Entry;
	bool bFound = false;
	const FString HintTrim = CfgHintOrSkeleton.TrimStartAndEnd();
	if (!HintTrim.IsEmpty())
	{
		bFound = Net->GetAnimCfgEntry(HintTrim, Entry);
		if (!bFound)
		{
			bFound = Net->FindAnimCfgByAction(HintTrim, EffectiveMain, EffectiveSub, Entry);
			if (!bFound && EffectiveSub != 0)
			{
				bFound = Net->FindAnimCfgByAction(HintTrim, EffectiveMain, 0, Entry);
			}
			// Fallback mapping between Ran spec enum (Skill=5, Die=7) and DxAniKeys (AN_SKILL_A=9, AN_DIE=6)
			if (!bFound && EffectiveMain == 5)
			{
				bFound = Net->FindAnimCfgByAction(HintTrim, 9, EffectiveSub, Entry)
					|| Net->FindAnimCfgByAction(HintTrim, 9, 0, Entry)
					|| Net->FindAnimCfgByAction(HintTrim, 4, 0, Entry);
			}
			else if (!bFound && EffectiveMain == 9)
			{
				bFound = Net->FindAnimCfgByAction(HintTrim, 5, EffectiveSub, Entry)
					|| Net->FindAnimCfgByAction(HintTrim, 5, 0, Entry);
			}
			else if (!bFound && EffectiveMain == 7)
			{
				bFound = Net->FindAnimCfgByAction(HintTrim, 6, 0, Entry);
			}
		}
	}

	if (!bFound || (Entry.SoundEvents.Num() == 0 && Entry.StrikeEvents.Num() == 0))
	{
		return;
	}

	const float SeqLen = PlayedSeq ? PlayedSeq->GetPlayLength() : 0.0f;
	FRanCombatPoolState& Pool = GetPoolState(World);
	FTimerManager& TM = World->GetTimerManager();
	const FObjectKey ActorKey(OwnerActor);
	const TWeakObjectPtr<ARanPlayerController> WeakPC(PC);
	const TWeakObjectPtr<AActor> WeakOwner(OwnerActor);
	const bool bHasActor = (OwnerActor != nullptr);

	for (const FRanAnimSoundEvent& Ev : Entry.SoundEvents)
	{
		if (Ev.WavStem.IsEmpty()) continue;
		const float DelaySec = Entry.FrameToSeconds(Ev.Frame, SeqLen, PlayRate);
		if (DelaySec <= 0.015f)
		{
			PlaySoundAtLocationByStem(PC, Ev.WavStem, WorldPos, Ev.bLoop, OwnerActor, 0.78f);
		}
		else
		{
			FTimerHandle H;
			const FString WavStemCopy = Ev.WavStem;
			const bool bLoopCopy = Ev.bLoop;
			TM.SetTimer(
				H,
				FTimerDelegate::CreateLambda([WeakPC, WeakOwner, bHasActor, WavStemCopy, bLoopCopy, WorldPos]()
				{
					ARanPlayerController* LclPC = WeakPC.Get();
					if (!LclPC || !IsValid(LclPC)) return;
					if (bHasActor && !WeakOwner.IsValid()) return;
					AActor* LclOwner = WeakOwner.Get();
					const FVector Pos = LclOwner ? LclOwner->GetActorLocation() : WorldPos;
					PlaySoundAtLocationByStem(LclPC, WavStemCopy, Pos, bLoopCopy, LclOwner, 0.78f);
				}),
				DelaySec,
				false);
			if (OwnerActor)
			{
				Pool.ActiveAnimTimers.FindOrAdd(ActorKey).Add(H);
			}
		}
	}

	for (const FRanAnimStrikeEvent& St : Entry.StrikeEvents)
	{
		const float DelaySec = Entry.FrameToSeconds(St.Frame, SeqLen, PlayRate);
		auto DispatchStrike = [WeakPC, WeakOwner, bHasActor, WorldPos]()
		{
			ARanPlayerController* LclPC = WeakPC.Get();
			if (!LclPC || !IsValid(LclPC)) return;
			if (bHasActor && !WeakOwner.IsValid()) return;
			AActor* LclOwner = WeakOwner.Get();
			const FVector StrikePos = FindActorStrikePos(LclOwner, WorldPos);
			SpawnHitSpark(LclPC, StrikePos, false);
			if (LclOwner)
			{
				FlushPendingSkillImpactForActor(LclPC->GetWorld(), LclOwner);
			}
		};

		if (DelaySec <= 0.015f)
		{
			DispatchStrike();
		}
		else
		{
			FTimerHandle H;
			TM.SetTimer(H, FTimerDelegate::CreateLambda(DispatchStrike), DelaySec, false);
			if (OwnerActor)
			{
				Pool.ActiveAnimTimers.FindOrAdd(ActorKey).Add(H);
			}
		}
	}
}

UAudioComponent* FRanVfxAudioManager::PlaySoundAtLocationByStem(
	ARanPlayerController* PC,
	const FString& WavStem,
	const FVector& WorldPos,
	bool bLoop,
	AActor* OwnerActor,
	float Volume)
{
	if (!PC || WavStem.TrimStartAndEnd().IsEmpty()) return nullptr;
	EnsureAudioSettingsLoaded();
	if (IsAudioMuted() || PC->IsAudioMuted()) return nullptr;

	const float EffectiveVol = FMath::Clamp(Volume * GetSFXVolume(), 0.0f, 1.0f);
	if (EffectiveVol <= KINDA_SMALL_NUMBER) return nullptr;

	USoundWave* SW = ResolveSoundWave(PC, WavStem);
	if (!SW) return nullptr;

	UAudioComponent* Comp = nullptr;
	if (OwnerActor && IsValid(OwnerActor) && OwnerActor->GetRootComponent())
	{
		Comp = UGameplayStatics::SpawnSoundAttached(
			SW,
			OwnerActor->GetRootComponent(),
			NAME_None,
			FVector::ZeroVector,
			EAttachLocation::SnapToTarget,
			true,
			EffectiveVol,
			1.0f,
			0.0f,
			nullptr,
			nullptr,
			!bLoop);
	}
	else
	{
		Comp = UGameplayStatics::SpawnSoundAtLocation(PC, SW, WorldPos, FRotator::ZeroRotator, EffectiveVol);
	}

	if (bLoop && Comp && OwnerActor && IsValid(OwnerActor))
	{
		Comp->bAutoDestroy = false;
		if (UWorld* World = PC->GetWorld())
		{
			FRanCombatPoolState& Pool = GetPoolState(World);
			Pool.ActiveLoopingAnimAudio.FindOrAdd(FObjectKey(OwnerActor)).Add(Comp);
		}
	}
	return Comp;
}

void FRanVfxAudioManager::TriggerClassCombatVfx(
	ARanPlayerController* PC,
	int32 WeaponClassIdx,
	const FVector& CasterPos,
	const FVector& TargetPos)
{
	if (!PC) return;

	const FVector Delta = TargetPos - CasterPos;
	const FRotator AttackRot = (Delta.SizeSquared2D() > 25.0) ? Delta.Rotation() : FRotator::ZeroRotator;
	AActor* TargetActor = FindNearestActorNear(PC, TargetPos, 240.0f, false);

	switch (FMath::Clamp(WeaponClassIdx, 0, 6))
	{
	case 0: // Knuckle / Brawler
		SpawnSkillNiagara(PC, ERanVfxArchetype::HitSpark, TargetPos + FVector(0.0, 0.0, 42.0), AttackRot, FLinearColor(1.0f, 0.45f, 0.12f), 1.05f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Knuckle_Cast"), CasterPos, 0.72f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Knuckle_Hit"), TargetPos, 0.72f);
		break;
	case 2: // Bow / Archer -> real moving energy arrow projectile!
		SpawnCombatProjectile(PC, CasterPos, TargetPos, TargetActor, ERanVfxArchetype::Bullet, ERanVfxArchetype::HitSpark, FLinearColor(0.32f, 0.98f, 0.52f), TEXT("SFX_Ran_Bow_Hit"), 2100.0f, 0.80f, 0.95f, false);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Bow_Cast"), CasterPos, 0.70f);
		break;
	case 3: // Staff / Shaman -> real moving arcane bolt projectile!
		SpawnCombatProjectile(PC, CasterPos, TargetPos, TargetActor, ERanVfxArchetype::Laser, ERanVfxArchetype::Lightning, FLinearColor(0.45f, 0.52f, 1.0f), TEXT(""), 1800.0f, 0.50f, 1.0f, true);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Staff_Cast"), CasterPos, 0.75f);
		break;
	case 4: // Gun / Gunner -> real moving plasma bullet projectile(s) + muzzle flash!
		SpawnCombatProjectile(PC, CasterPos, TargetPos, TargetActor, ERanVfxArchetype::Bullet, ERanVfxArchetype::HitSpark, FLinearColor(0.18f, 0.92f, 1.0f), TEXT("SFX_Ran_Gun_Hit"), 2350.0f, 0.65f, 0.95f, false, FVector(38.0, 14.0, 60.0));
		SpawnCombatProjectile(PC, CasterPos, TargetPos, TargetActor, ERanVfxArchetype::Laser, ERanVfxArchetype::HitSpark, FLinearColor(0.65f, 0.96f, 1.0f), TEXT(""), 2200.0f, 0.55f, 0.80f, false, FVector(34.0, -14.0, 60.0));
		SpawnSkillNiagara(PC, ERanVfxArchetype::HitSpark, CasterPos + AttackRot.RotateVector(FVector(38.0, 0.0, 60.0)), AttackRot, FLinearColor(0.45f, 0.94f, 1.0f), 0.55f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Gun_Cast"), CasterPos, 0.76f);
		break;
	case 5: // Scythe / Tricker
		SpawnSkillNiagara(PC, ERanVfxArchetype::SwordWave, TargetPos + FVector(0.0, 0.0, 40.0), AttackRot, FLinearColor(0.75f, 0.25f, 0.95f), 1.15f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Scythe_Cast"), CasterPos, 0.74f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Scythe_Hit"), TargetPos, 0.72f);
		break;
	case 6: // Dagger / Assassin
		SpawnSkillNiagara(PC, ERanVfxArchetype::SwordWave, TargetPos + FVector(0.0, 0.0, 40.0), AttackRot, FLinearColor(0.95f, 0.28f, 0.55f), 0.95f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Dagger_Cast"), CasterPos, 0.72f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Dagger_Hit"), TargetPos, 0.72f);
		break;
	default: // 1: Sword / Swordsman
		SpawnSkillNiagara(PC, ERanVfxArchetype::SwordWave, TargetPos + FVector(0.0, 0.0, 40.0), AttackRot, FLinearColor(1.0f, 0.86f, 0.22f), 1.10f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Sword_Cast"), CasterPos, 0.72f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Sword_Hit"), TargetPos, 0.70f);
		break;
	}

	// M3: Weapon trail ribbon on local attacker + subtle impact light & slash/scorch decal
	const FLinearColor TrailTint = GetWeaponTrailTintForClass(WeaponClassIdx);
	if (APawn* LocalPawn = PC->GetPawn())
	{
		if (FVector::DistSquared2D(CasterPos, LocalPawn->GetActorLocation()) < 10000.0)
		{
			if (USceneComponent* AttachComp = FindLocalWeaponAttachComp(PC))
			{
				AttachOrTriggerWeaponTrail(AttachComp, TrailTint, 0.42f);
			}
		}
	}
	const ERanImpactDecalType DecalType = (WeaponClassIdx == 0) ? ERanImpactDecalType::Fire
		: ((WeaponClassIdx == 3 || WeaponClassIdx == 4) ? ERanImpactDecalType::Lightning
		: ((WeaponClassIdx == 5) ? ERanImpactDecalType::Poison : ERanImpactDecalType::Slash));
	SpawnDynamicSkillLight(PC->GetWorld(), TargetPos + FVector(0.0, 0.0, 65.0), TrailTint, 9000.0f, 400.0f, 0.35f);
	SpawnPooledImpactDecal(PC->GetWorld(), TargetPos, DecalType, FVector(46.0f, 95.0f, 95.0f), 4.0f);
}

void FRanVfxAudioManager::SpawnHitSpark(UObject* WorldContext, const FVector& WorldPos, bool bCriticalHit)
{
	const FVector SparkPos = WorldPos + FVector(0.0, 0.0, 48.0);
	const FLinearColor Tint = bCriticalHit
		? FLinearColor(1.0f, 0.32f, 0.08f)
		: FLinearColor(1.0f, 0.76f, 0.22f);
	const float Scale = bCriticalHit ? 1.75f : 1.0f;

	SpawnSkillNiagara(WorldContext, ERanVfxArchetype::HitSpark, SparkPos, FRotator::ZeroRotator, Tint, Scale);

	if (bCriticalHit)
	{
		if (UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr)
		{
			SpawnDynamicSkillLight(World, SparkPos, Tint, 15000.0f, 460.0f, 0.35f);
		}
		if (ARanPlayerController* PC = ResolveControllerFromContext(WorldContext))
		{
			PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_CritHit"), WorldPos, 0.88f);
		}
	}
}

USoundWave* FRanVfxAudioManager::ResolveSoundWave(ARanPlayerController* PC, const FString& LogicalKey)
{
	const FString KeyTrim = LogicalKey.TrimStartAndEnd();
	if (KeyTrim.IsEmpty()) return nullptr;

	const FString BaseStem = FPaths::GetBaseFilename(KeyTrim).ToLower();
	const FString CacheKey = KeyTrim.ToLower();
	if (PC)
	{
		if (TObjectPtr<USoundWave>* Cached = PC->CachedSoundWaves.Find(CacheKey))
		{
			if (Cached->Get())
			{
				return Cached->Get();
			}
		}
		if (UWorld* World = PC->GetWorld())
		{
			FRanCombatPoolState& Pool = GetPoolState(World);
			if (const TStrongObjectPtr<USoundWave>* SfxCached = Pool.CachedSfxMap.Find(BaseStem))
			{
				if (SfxCached->IsValid())
				{
					return SfxCached->Get();
				}
			}
		}
	}

	USoundWave* SW = nullptr;
	if (PC)
	{
		if (UGameInstance* GI = PC->GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				const FString RegPath = Net->ResolveAudioAssetPath(KeyTrim);
				if (!RegPath.IsEmpty())
				{
					SW = LoadObject<USoundWave>(nullptr, *RegPath);
				}
				if (!SW && !BaseStem.IsEmpty() && BaseStem != CacheKey)
				{
					const FString StemRegPath = Net->ResolveAudioAssetPath(BaseStem);
					if (!StemRegPath.IsEmpty())
					{
						SW = LoadObject<USoundWave>(nullptr, *StemRegPath);
					}
				}
			}
		}
	}

	if (!SW && !BaseStem.IsEmpty())
	{
		const FString SfxStem = BaseStem.StartsWith(TEXT("sfx_")) ? BaseStem : (TEXT("SFX_") + BaseStem);
		const FString SfxPhaseEPath = FString::Printf(TEXT("/Game/Audio/SFX/%s.%s"), *SfxStem, *SfxStem);
		SW = LoadObject<USoundWave>(nullptr, *SfxPhaseEPath);
	}
	if (!SW)
	{
		const FString SfxSubPath = FString::Printf(TEXT("/Game/Audio/SFX/%s.%s"), *KeyTrim, *KeyTrim);
		SW = LoadObject<USoundWave>(nullptr, *SfxSubPath);
	}
	if (!SW)
	{
		const FString RootPath = FString::Printf(TEXT("/Game/Audio/%s.%s"), *KeyTrim, *KeyTrim);
		SW = LoadObject<USoundWave>(nullptr, *RootPath);
	}
	if (!SW)
	{
		// Legacy alias fallback for pre-Step5 logical names
		FString LegacyKey;
		if (CacheKey == TEXT("sfx_ran_sword_cast") || CacheKey == TEXT("sfx_ran_sword_hit") || CacheKey == TEXT("sfx_ran_scythe_cast") || CacheKey == TEXT("sfx_ran_scythe_hit") || CacheKey == TEXT("sfx_ran_dagger_cast") || CacheKey == TEXT("sfx_ran_dagger_hit")) LegacyKey = TEXT("SFX_Ran_Sword");
		else if (CacheKey == TEXT("sfx_ran_gun_cast") || CacheKey == TEXT("sfx_ran_gun_hit")) LegacyKey = TEXT("SFX_Ran_Gun");
		else if (CacheKey == TEXT("sfx_ran_knuckle_cast") || CacheKey == TEXT("sfx_ran_knuckle_hit") || CacheKey == TEXT("sfx_ran_bow_hit") || CacheKey == TEXT("sfx_ran_mob_hit") || CacheKey == TEXT("sfx_ran_boss_hit") || CacheKey == TEXT("sfx_ran_pc_hurt") || CacheKey == TEXT("sfx_ran_grind_fail")) LegacyKey = TEXT("SFX_Ran_Hit");
		else if (CacheKey == TEXT("sfx_ran_staff_cast") || CacheKey.StartsWith(TEXT("sfx_ran_elem_")) || CacheKey == TEXT("sfx_ran_skilllearn")) LegacyKey = TEXT("SFX_Ran_Skill");
		else if (CacheKey == TEXT("sfx_ran_crithit")) LegacyKey = TEXT("SFX_Ran_Hit");
		else if (CacheKey == TEXT("sfx_ran_coin") || CacheKey == TEXT("sfx_ran_box_open") || CacheKey == TEXT("sfx_ran_trade_ok") || CacheKey == TEXT("sfx_ran_quest_complete")) LegacyKey = TEXT("SFX_Ran_Loot");
		else if (CacheKey == TEXT("sfx_ran_grind_ok")) LegacyKey = TEXT("SFX_Ran_LevelUp");
		else if (CacheKey == TEXT("sfx_ran_ui_open") || CacheKey == TEXT("sfx_ran_ui_close") || CacheKey == TEXT("sfx_ran_quest_start")) LegacyKey = TEXT("SFX_Ran_Click");
		else if (CacheKey == TEXT("sfx_ran_teleport")) LegacyKey = TEXT("SFX_Ran_Warp");

		if (!LegacyKey.IsEmpty())
		{
			const FString AliasPath = FString::Printf(TEXT("/Game/Audio/%s.%s"), *LegacyKey, *LegacyKey);
			SW = LoadObject<USoundWave>(nullptr, *AliasPath);
		}
	}

	if (PC && SW)
	{
		PC->CachedSoundWaves.Add(CacheKey, SW);
		if (UWorld* World = PC->GetWorld())
		{
			FRanCombatPoolState& Pool = GetPoolState(World);
			if (!BaseStem.IsEmpty())
			{
				Pool.CachedSfxMap.Add(BaseStem, TStrongObjectPtr<USoundWave>(SW));
			}
		}
	}
	return SW;
}

void FRanVfxAudioManager::LoadAudioSettings()
{
	BGMVolume = 0.7f;
	SFXVolume = 0.85f;
	bAudioMuted = false;

	if (GConfig && !GGameUserSettingsIni.IsEmpty())
	{
		float LoadedBgm = BGMVolume;
		if (GConfig->GetFloat(GRanAudioSettingsIniSection, TEXT("BGMVolume"), LoadedBgm, GGameUserSettingsIni))
		{
			BGMVolume = FMath::Clamp(LoadedBgm, 0.0f, 1.0f);
		}

		float LoadedSfx = SFXVolume;
		if (GConfig->GetFloat(GRanAudioSettingsIniSection, TEXT("SFXVolume"), LoadedSfx, GGameUserSettingsIni))
		{
			SFXVolume = FMath::Clamp(LoadedSfx, 0.0f, 1.0f);
		}

		bool LoadedMute = false;
		if (GConfig->GetBool(GRanAudioSettingsIniSection, TEXT("bMuteAudio"), LoadedMute, GGameUserSettingsIni))
		{
			bAudioMuted = LoadedMute;
		}
		else if (GConfig->GetBool(GRanLauncherSettingsIniSection, TEXT("bMuteAudio"), LoadedMute, GGameUserSettingsIni))
		{
			bAudioMuted = LoadedMute;
		}
	}

	if (FParse::Param(FCommandLine::Get(), TEXT("RanMuteAudio")))
	{
		bAudioMuted = true;
	}

	GRanAudioSettingsLoaded = true;
}

void FRanVfxAudioManager::SaveAudioSettings()
{
	GRanAudioSettingsLoaded = true;
	BGMVolume = FMath::Clamp(BGMVolume, 0.0f, 1.0f);
	SFXVolume = FMath::Clamp(SFXVolume, 0.0f, 1.0f);

	if (GConfig && !GGameUserSettingsIni.IsEmpty())
	{
		GConfig->SetFloat(GRanAudioSettingsIniSection, TEXT("BGMVolume"), BGMVolume, GGameUserSettingsIni);
		GConfig->SetFloat(GRanAudioSettingsIniSection, TEXT("SFXVolume"), SFXVolume, GGameUserSettingsIni);
		GConfig->SetBool(GRanAudioSettingsIniSection, TEXT("bMuteAudio"), bAudioMuted, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

float FRanVfxAudioManager::GetBGMVolume()
{
	EnsureAudioSettingsLoaded();
	return BGMVolume;
}

float FRanVfxAudioManager::GetSFXVolume()
{
	EnsureAudioSettingsLoaded();
	return SFXVolume;
}

bool FRanVfxAudioManager::IsAudioMuted()
{
	EnsureAudioSettingsLoaded();
	return bAudioMuted;
}

void FRanVfxAudioManager::SetBGMVolume(ARanPlayerController* PC, float Volume)
{
	EnsureAudioSettingsLoaded();
	BGMVolume = FMath::Clamp(Volume, 0.0f, 1.0f);
	if (PC)
	{
		const bool bEffectiveMute = bAudioMuted || PC->IsAudioMuted();
		if (PC->ActiveBgmComponent.IsValid())
		{
			PC->ActiveBgmComponent->SetVolumeMultiplier(bEffectiveMute ? 0.0f : (BGMVolume * 0.45f));
		}
	}
	SaveAudioSettings();
}

void FRanVfxAudioManager::SetSFXVolume(float Volume)
{
	EnsureAudioSettingsLoaded();
	SFXVolume = FMath::Clamp(Volume, 0.0f, 1.0f);

	FRanAmbientSoundWorldState& AmbState = GetAmbientSoundState();
	for (FRanAmbientEmitterEntry& Entry : AmbState.Entries)
	{
		if (UAudioComponent* AC = Entry.AudioComp.Get())
		{
			if (IsValid(AC) && AC->IsPlaying())
			{
				AC->SetVolumeMultiplier(FMath::Clamp(SFXVolume * Entry.DefVolume, 0.0f, 1.0f));
			}
		}
	}

	SaveAudioSettings();
}

void FRanVfxAudioManager::SetAudioMuted(ARanPlayerController* PC, bool bMuted)
{
	EnsureAudioSettingsLoaded();
	bAudioMuted = bMuted;
	if (PC)
	{
		PC->bAudioMuted = bMuted;
		if (PC->ActiveBgmComponent.IsValid())
		{
			PC->ActiveBgmComponent->SetVolumeMultiplier(bMuted ? 0.0f : (BGMVolume * 0.45f));
		}
	}
	if (FAudioDeviceHandle MainAudio = FAudioDevice::GetMainAudioDevice())
	{
		MainAudio->SetTransientPrimaryVolume(bMuted ? 0.0f : 1.0f);
	}

	FRanAmbientSoundWorldState& AmbState = GetAmbientSoundState();
	if (bMuted)
	{
		for (FRanAmbientEmitterEntry& Entry : AmbState.Entries)
		{
			if (UAudioComponent* AC = Entry.AudioComp.Get())
			{
				if (IsValid(AC) && AC->IsPlaying())
				{
					AC->Stop();
				}
			}
			Entry.bPlaying = false;
		}
		AmbState.LastActiveVoices = 0;
		AmbState.LastCulled = AmbState.Entries.Num();
	}
	else if (PC)
	{
		const FVector ViewerLoc = PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : FVector::ZeroVector;
		UpdateMapAmbientSoundCulling(PC, ViewerLoc, PC->GetActiveGraphicsQuality(), 0.0f);
	}

	SaveAudioSettings();
}

void FRanVfxAudioManager::PlayRanSfx(ARanPlayerController* PC, const FString& LogicalKey, float Volume)
{
	EnsureAudioSettingsLoaded();
	if (!PC || bAudioMuted || PC->IsAudioMuted() || !PC->GetWorld()) return;
	const float ScaledVol = FMath::Max(0.0f, Volume) * FMath::Clamp(SFXVolume, 0.0f, 1.0f);
	if (ScaledVol <= KINDA_SMALL_NUMBER) return;
	if (USoundWave* SW = ResolveSoundWave(PC, LogicalKey))
	{
		UGameplayStatics::PlaySound2D(PC, SW, ScaledVol);
	}
}

void FRanVfxAudioManager::PlayRanSfxAtLocation(ARanPlayerController* PC, const FString& LogicalKey, const FVector& WorldLoc, float Volume)
{
	EnsureAudioSettingsLoaded();
	if (!PC || bAudioMuted || PC->IsAudioMuted() || !PC->GetWorld()) return;
	const float ScaledVol = FMath::Max(0.0f, Volume) * FMath::Clamp(SFXVolume, 0.0f, 1.0f);
	if (ScaledVol <= KINDA_SMALL_NUMBER) return;
	if (USoundWave* SW = ResolveSoundWave(PC, LogicalKey))
	{
		UGameplayStatics::PlaySoundAtLocation(PC, SW, WorldLoc, ScaledVol);
	}
}

FString FRanVfxAudioManager::NormalizeBgmStem(const FString& RawBgmName)
{
	FString Stem = RawBgmName.TrimStartAndEnd().ToLower();
	if (Stem.EndsWith(TEXT(".ogg"))) Stem.LeftChopInline(4);
	else if (Stem.EndsWith(TEXT(".wav"))) Stem.LeftChopInline(4);

	if (Stem.IsEmpty() || Stem == TEXT("null") || Stem == TEXT("none"))
	{
		return TEXT("safe_zone");
	}
	if (Stem == TEXT("market2020"))
	{
		return TEXT("market");
	}
	if (Stem == TEXT("event"))
	{
		return TEXT("c1");
	}
	return Stem;
}

FString FRanVfxAudioManager::PlayMapBgm(ARanPlayerController* PC, int32 MapMainID, int32 MapSubID)
{
	if (!PC || !PC->GetWorld()) return FString();

	FString Stem;
	if (MapMainID < 0)
	{
		Stem = TEXT("intro");
	}
	else
	{
		FString RawBgm;
		if (UGameInstance* GI = PC->GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				RawBgm = Net->GetMapBgmName(MapMainID, MapSubID);
			}
		}
		if (RawBgm.IsEmpty())
		{
			if (MapMainID == 22 || MapMainID == 10) RawBgm = TEXT("market2020");
			else if (MapMainID == 2 || MapMainID == 5 || MapMainID == 8) RawBgm = TEXT("ran12");
			else if (MapMainID == 3 || MapMainID == 6 || MapMainID == 9) RawBgm = TEXT("m7a");
			else if (MapMainID == 0 || MapMainID == 4 || MapMainID == 7) RawBgm = TEXT("ran07");
			else if (MapMainID == 27 || MapMainID == 32 || MapMainID == 33) RawBgm = TEXT("s1");
			else RawBgm = TEXT("safe_zone");
		}
		Stem = NormalizeBgmStem(RawBgm);
	}

	EnsureAudioSettingsLoaded();
	const bool bEffectiveMute = bAudioMuted || PC->IsAudioMuted();
	const float EffectiveBgmVol = bEffectiveMute ? 0.0f : (FMath::Clamp(BGMVolume, 0.0f, 1.0f) * 0.45f);

	const FString DesiredAsset = FString::Printf(TEXT("BGM_%s"), *Stem);
	if (PC->CurrentBgmAssetName == DesiredAsset && PC->ActiveBgmComponent.IsValid() && PC->ActiveBgmComponent->IsPlaying())
	{
		PC->ActiveBgmComponent->SetVolumeMultiplier(EffectiveBgmVol);
		return Stem;
	}

	if (PC->ActiveBgmComponent.IsValid())
	{
		PC->ActiveBgmComponent->Stop();
		PC->ActiveBgmComponent.Reset();
	}

	USoundWave* SW = nullptr;
	if (UGameInstance* GI = PC->GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			const FString RegPath = Net->ResolveAudioAssetPath(DesiredAsset);
			if (!RegPath.IsEmpty())
			{
				SW = LoadObject<USoundWave>(nullptr, *RegPath);
			}
		}
	}
	if (!SW)
	{
		const FString BgmPath = FString::Printf(TEXT("/Game/Audio/BGM/%s.%s"), *DesiredAsset, *DesiredAsset);
		SW = LoadObject<USoundWave>(nullptr, *BgmPath);
	}
	if (!SW)
	{
		const TCHAR* LegacyName = GetLegacyBgmFallback(Stem);
		const FString LegacyPath = FString::Printf(TEXT("/Game/Audio/%s.%s"), LegacyName, LegacyName);
		SW = LoadObject<USoundWave>(nullptr, *LegacyPath);
	}

	PC->CurrentBgmAssetName = DesiredAsset;
	if (SW)
	{
		SW->bLooping = true;
		if (UAudioComponent* Comp = UGameplayStatics::SpawnSound2D(PC, SW, EffectiveBgmVol))
		{
			PC->ActiveBgmComponent = Comp;
		}
	}
	return Stem;
}

void FRanVfxAudioManager::PlayFootstepSfx(ARanPlayerController* PC, const FVector& WorldLoc, int32 StepIndex)
{
	if (!PC || PC->IsAudioMuted() || !PC->IsInWorldGameplay()) return;
	static const TCHAR* FootKeys[4] = {
		TEXT("SFX_Ran_Footstep_01"),
		TEXT("SFX_Ran_Footstep_02"),
		TEXT("SFX_Ran_Footstep_03"),
		TEXT("SFX_Ran_Footstep_04")
	};
	const int32 Idx = ((StepIndex % 4) + 4) % 4;
	PlayRanSfxAtLocation(PC, FootKeys[Idx], WorldLoc, 0.42f);
}

AActor* FRanVfxAudioManager::FindNearestActorNear(ARanPlayerController* PC, const FVector& WorldPos, float MaxDistCm, bool bPreferPawn)
{
	if (!PC) return nullptr;
	const double MaxSq = static_cast<double>(MaxDistCm) * static_cast<double>(MaxDistCm);
	AActor* BestActor = nullptr;
	double BestSq = MaxSq;

	if (bPreferPawn)
	{
		if (APawn* P = PC->GetPawn())
		{
			const double Sq = FVector::DistSquared2D(P->GetActorLocation(), WorldPos);
			if (Sq <= BestSq)
			{
				BestSq = Sq;
				BestActor = P;
			}
		}
	}

	if (AActor* Sel = PC->SelectedTargetActor.Get())
	{
		if (IsValid(Sel))
		{
			const double Sq = FVector::DistSquared2D(Sel->GetActorLocation(), WorldPos);
			if (Sq <= BestSq)
			{
				BestSq = Sq;
				BestActor = Sel;
			}
		}
	}

	for (const auto& Pair : PC->SpawnedCrows)
	{
		if (AActor* A = Pair.Value.Actor.Get())
		{
			if (IsValid(A))
			{
				const double Sq = FVector::DistSquared2D(A->GetActorLocation(), WorldPos);
				if (Sq < BestSq)
				{
					BestSq = Sq;
					BestActor = A;
				}
			}
		}
	}

	for (const auto& Pair : PC->SpawnedPlayers)
	{
		if (AActor* A = Pair.Value.Actor.Get())
		{
			if (IsValid(A))
			{
				const double Sq = FVector::DistSquared2D(A->GetActorLocation(), WorldPos);
				if (Sq < BestSq)
				{
					BestSq = Sq;
					BestActor = A;
				}
			}
		}
	}
	return BestActor;
}

void FRanVfxAudioManager::ClearMapAmbientSoundsForWorld(UWorld* World)
{
	FRanAmbientSoundWorldState& State = GetAmbientSoundState();
	if (World && State.World.IsValid() && State.World.Get() != World)
	{
		if (AActor* Existing = State.HostActor.Get())
		{
			if (IsValid(Existing) && Existing->GetWorld() == World)
			{
				Existing->Destroy();
			}
		}
		return;
	}

	for (FRanAmbientEmitterEntry& Entry : State.Entries)
	{
		if (UAudioComponent* AC = Entry.AudioComp.Get())
		{
			if (IsValid(AC))
			{
				AC->Stop();
				AC->DestroyComponent();
			}
		}
		Entry.AudioComp.Reset();
		Entry.BaseSoundWave.Reset();
		Entry.EffectiveSoundWave.Reset();
		Entry.bPlaying = false;
	}

	if (AActor* Host = State.HostActor.Get())
	{
		if (IsValid(Host))
		{
			Host->Destroy();
		}
	}

	State.HostActor.Reset();
	State.World.Reset();
	State.ActiveWldStem.Empty();
	State.Entries.Reset();
	State.LastMapDefs = 0;
	State.LastActiveVoices = 0;
	State.LastCulled = 0;
	State.LastMissingWav = 0;
}

void FRanVfxAudioManager::SpawnMapAmbientSoundsForActiveMap(ARanPlayerController* PC, const FString& WldStem, int32 QualityTier)
{
	if (!PC)
	{
		return;
	}
	UWorld* World = PC->GetWorld();
	if (!World)
	{
		return;
	}

	ClearMapAmbientSoundsForWorld(nullptr);

	FRanAmbientSoundWorldState& State = GetAmbientSoundState();
	State.World = World;
	State.ActiveWldStem = FPaths::GetBaseFilename(WldStem.TrimStartAndEnd()).ToLower();

	UGameInstance* GI = PC->GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net || State.ActiveWldStem.IsEmpty())
	{
		return;
	}

	TArray<FRanMapAmbientSoundDef> Defs;
	Net->GetMapAmbientSounds(State.ActiveWldStem, Defs);
	State.LastMapDefs = Defs.Num();
	if (Defs.Num() == 0)
	{
		return;
	}

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SP.ObjectFlags |= RF_Transient;
	AActor* HostActor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
	if (!HostActor)
	{
		return;
	}
	HostActor->SetActorHiddenInGame(true);
	HostActor->SetCanBeDamaged(false);
	HostActor->Tags.AddUnique(TEXT("RanPhaseFAmbientSoundHost"));
	USceneComponent* Root = NewObject<USceneComponent>(HostActor, TEXT("AmbientSoundRoot"));
	HostActor->SetRootComponent(Root);
	Root->RegisterComponent();
	State.HostActor = HostActor;

	FRanCombatPoolState& Pool = GetPoolState(World);
	const bool bFlipY = FRanMapVisualsHelper::ShouldFlipActiveMapY(PC);
	// RanPosToUnrealPos default MapScale = 500.0f -> 500 / 100 = 5.0 cm per RAN world unit
	constexpr float ScaleCmPerRanUnit = 5.0f;

	State.Entries.Reserve(Defs.Num());
	int32 MissingWavCount = 0;

	for (const FRanMapAmbientSoundDef& Def : Defs)
	{
		FString Stem = FPaths::GetBaseFilename(Def.WavStem.TrimStartAndEnd()).ToLower();
		if (Stem.IsEmpty())
		{
			Stem = FPaths::GetBaseFilename(Def.SoundName.TrimStartAndEnd()).ToLower();
		}

		USoundWave* BaseSW = !Stem.IsEmpty() ? ResolveSoundWave(PC, Stem) : nullptr;
		if (!BaseSW && !Stem.IsEmpty())
		{
			const FString AmbPath = FString::Printf(TEXT("/Game/Audio/Ambient/%s.%s"), *Stem, *Stem);
			BaseSW = LoadObject<USoundWave>(nullptr, *AmbPath);
		}
		if (!BaseSW)
		{
			++MissingWavCount;
			continue;
		}

		FVector WorldPos = URanNetBridgeSubsystem::RanPosToUnrealPos(Def.RanPos);
		if (bFlipY)
		{
			WorldPos.Y = -WorldPos.Y;
		}

		const float MinRangeCm = FMath::Max(50.0f, Def.MinRange * ScaleCmPerRanUnit);
		const float RawMaxCm = (Def.MaxRange > 0.0f) ? (Def.MaxRange * ScaleCmPerRanUnit) : (MinRangeCm + 1500.0f);
		const float MaxRangeCm = FMath::Max(MinRangeCm + 50.0f, RawMaxCm);

		FRanAmbientEmitterEntry Entry;
		Entry.WavStem = Stem;
		Entry.WorldPos = WorldPos;
		Entry.MinRangeCm = MinRangeCm;
		Entry.MaxRangeCm = MaxRangeCm;
		Entry.DefVolume = FMath::Clamp(Def.Volume > 0.0f ? Def.Volume : 1.0f, 0.0f, 1.0f);
		Entry.LoopTime = FMath::Max(0.0f, Def.LoopTime);
		Entry.bLoop = Def.bLoop;
		Entry.bPlaying = false;
		Entry.bPlayedOnceInRange = false;
		Entry.ReplayCooldown = 0.0f;
		Entry.BaseSoundWave = TStrongObjectPtr<USoundWave>(BaseSW);
		Entry.EffectiveSoundWave = TStrongObjectPtr<USoundWave>(BaseSW);
		State.Entries.Add(MoveTemp(Entry));
	}

	State.LastMissingWav = MissingWavCount;

	const FVector InitialViewerLoc = PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : FVector::ZeroVector;
	UpdateMapAmbientSoundCulling(PC, InitialViewerLoc, QualityTier, 0.0f);
}

void FRanVfxAudioManager::UpdateMapAmbientSoundCulling(ARanPlayerController* PC, const FVector& ViewerLoc, int32 QualityTier, float DeltaTime)
{
	EnsureAudioSettingsLoaded();
	FRanAmbientSoundWorldState& State = GetAmbientSoundState();
	if (!PC || !State.World.IsValid() || PC->GetWorld() != State.World.Get())
	{
		return;
	}

	AActor* HostActor = State.HostActor.Get();
	if (!HostActor || !IsValid(HostActor))
	{
		State.LastActiveVoices = 0;
		State.LastCulled = State.Entries.Num();
		return;
	}

	const bool bEffectiveMute = bAudioMuted || PC->IsAudioMuted();
	if (bEffectiveMute)
	{
		for (FRanAmbientEmitterEntry& Entry : State.Entries)
		{
			if (UAudioComponent* AC = Entry.AudioComp.Get())
			{
				if (IsValid(AC) && AC->IsPlaying())
				{
					AC->Stop();
				}
			}
			Entry.bPlaying = false;
		}
		State.LastActiveVoices = 0;
		State.LastCulled = State.Entries.Num();
		return;
	}

	const int32 VoiceCap = GetAmbientVoiceCapForTier(QualityTier);
	const float StepDt = FMath::Max(0.0f, DeltaTime);

	struct FCandidateVoice
	{
		int32 Index = INDEX_NONE;
		double DistSq = 0.0;
	};
	TArray<FCandidateVoice> Candidates;
	Candidates.Reserve(State.Entries.Num());

	for (int32 i = 0; i < State.Entries.Num(); ++i)
	{
		FRanAmbientEmitterEntry& Entry = State.Entries[i];
		if (Entry.ReplayCooldown > 0.0f && StepDt > 0.0f)
		{
			Entry.ReplayCooldown = FMath::Max(0.0f, Entry.ReplayCooldown - StepDt);
		}

		const double DistSq = FVector::DistSquared(Entry.WorldPos, ViewerLoc);
		const double AudibleLimit = static_cast<double>(Entry.MaxRangeCm) * 1.25;
		if (DistSq <= (AudibleLimit * AudibleLimit))
		{
			Candidates.Add({ i, DistSq });
		}
		else
		{
			Entry.bPlayedOnceInRange = false;
		}
	}

	Candidates.Sort([](const FCandidateVoice& A, const FCandidateVoice& B)
	{
		return A.DistSq < B.DistSq;
	});

	TArray<bool> SelectedMask;
	SelectedMask.Init(false, State.Entries.Num());
	const int32 LimitCount = FMath::Min(VoiceCap, Candidates.Num());
	for (int32 c = 0; c < LimitCount; ++c)
	{
		SelectedMask[Candidates[c].Index] = true;
	}

	int32 ActiveVoices = 0;
	for (int32 i = 0; i < State.Entries.Num(); ++i)
	{
		FRanAmbientEmitterEntry& Entry = State.Entries[i];
		const bool bSelected = SelectedMask[i];

		if (!bSelected)
		{
			if (UAudioComponent* AC = Entry.AudioComp.Get())
			{
				if (IsValid(AC) && AC->IsPlaying())
				{
					AC->Stop();
				}
			}
			Entry.bPlaying = false;
			continue;
		}

		USoundWave* SW = Entry.EffectiveSoundWave.Get();
		if (!SW)
		{
			Entry.bPlaying = false;
			continue;
		}

		UAudioComponent* AC = Entry.AudioComp.Get();
		if (!AC || !IsValid(AC))
		{
			AC = NewObject<UAudioComponent>(HostActor);
			if (!AC)
			{
				Entry.bPlaying = false;
				continue;
			}
			AC->bAutoActivate = false;
			AC->bAutoDestroy = false;
			AC->bAllowSpatialization = true;
			AC->bOverrideAttenuation = true;
			AC->AttenuationOverrides.bAttenuate = true;
			AC->AttenuationOverrides.bSpatialize = true;
			AC->AttenuationOverrides.DistanceAlgorithm = EAttenuationDistanceModel::Linear;
			AC->AttenuationOverrides.AttenuationShape = EAttenuationShape::Sphere;
			AC->AttenuationOverrides.AttenuationShapeExtents = FVector(Entry.MinRangeCm, 0.0f, 0.0f);
			AC->AttenuationOverrides.FalloffDistance = FMath::Max(50.0f, Entry.MaxRangeCm - Entry.MinRangeCm);
			AC->SetWorldLocation(Entry.WorldPos);
			AC->SetSound(SW);
			if (USceneComponent* Root = HostActor->GetRootComponent())
			{
				AC->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);
			}
			AC->RegisterComponent();
			Entry.AudioComp = AC;
		}

		const float EffectiveVol = FMath::Clamp(SFXVolume * Entry.DefVolume, 0.0f, 1.0f);
		AC->SetVolumeMultiplier(EffectiveVol);

		const double DistSq = FVector::DistSquared(Entry.WorldPos, ViewerLoc);
		const double MaxSq = static_cast<double>(Entry.MaxRangeCm) * static_cast<double>(Entry.MaxRangeCm);

		if (Entry.bLoop)
		{
			if (!AC->IsPlaying())
			{
				AC->Play();
			}
		}
		else if (Entry.LoopTime > 0.0f)
		{
			if (DistSq <= MaxSq && Entry.ReplayCooldown <= 0.0f && !AC->IsPlaying())
			{
				AC->Play();
				Entry.ReplayCooldown = Entry.LoopTime;
			}
		}
		else
		{
			if (DistSq <= MaxSq && !Entry.bPlayedOnceInRange && !AC->IsPlaying())
			{
				AC->Play();
				Entry.bPlayedOnceInRange = true;
			}
		}

		Entry.bPlaying = AC->IsPlaying();
		if (Entry.bPlaying)
		{
			++ActiveVoices;
		}
	}

	State.LastActiveVoices = ActiveVoices;
	State.LastCulled = FMath::Max(0, State.Entries.Num() - ActiveVoices);
}

void FRanVfxAudioManager::GetLastAmbientSoundAuditStats(int32& OutMapDefs, int32& OutActiveVoices, int32& OutCulled, int32& OutMissingWav)
{
	const FRanAmbientSoundWorldState& State = GetAmbientSoundState();
	OutMapDefs = State.LastMapDefs;
	OutActiveVoices = State.LastActiveVoices;
	OutCulled = State.LastCulled;
	OutMissingWav = State.LastMissingWav;
}

void FRanVfxAudioManager::PlayPKComboSound(ARanPlayerController* PC, int32 ComboType, int32 ComboCount)
{
	(void)ComboCount;
	if (!PC || bAudioMuted) return;
	const float EffVol = FMath::Clamp(0.85f * SFXVolume, 0.0f, 1.5f);
	if (EffVol <= 0.001f) return;

	FString ChosenKey;
	if (UGameInstance* GI = PC->GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			FRanPKComboDef Def;
			if (Net->TryGetPKComboDef(ComboType, Def) && !Def.SoundFile.IsEmpty())
			{
				if (ResolveSoundWave(PC, Def.SoundFile) != nullptr)
				{
					ChosenKey = Def.SoundFile;
				}
			}
		}
	}

	if (ChosenKey.IsEmpty())
	{
		const int32 ClampedTier = FMath::Clamp(ComboType, 0, 13);
		const FString TierKey = FString::Printf(TEXT("SFX_Ran_PKCombo_%02d"), ClampedTier);
		if (ResolveSoundWave(PC, TierKey) != nullptr)
		{
			ChosenKey = TierKey;
		}
	}

	if (ChosenKey.IsEmpty())
	{
		ChosenKey = (ComboType >= 10) ? TEXT("SFX_Ran_LevelUp") : TEXT("SFX_Ran_CritHit");
	}

	PlayRanSfx(PC, ChosenKey, 0.85f);
}

void FRanVfxAudioManager::PlayEnchantNoticeFeedback(ARanPlayerController* PC, int32 Grade)
{
	if (!PC) return;
	if (!bAudioMuted && SFXVolume > 0.001f)
	{
		PlayRanSfx(PC, (Grade >= 9) ? TEXT("SFX_Ran_LevelUp") : TEXT("SFX_Ran_Grind_OK"), 0.80f);
	}
	if (APawn* Pawn = PC->GetPawn())
	{
		const FLinearColor Tint = (Grade >= 15)
			? FLinearColor(1.0f, 0.52f, 0.10f)
			: ((Grade >= 11) ? FLinearColor(0.88f, 0.22f, 0.96f) : FLinearColor(1.0f, 0.84f, 0.20f));
		SpawnSkillNiagara(PC, ERanVfxArchetype::Buff, Pawn->GetActorLocation(), FRotator::ZeroRotator, Tint, 1.25f);
	}
}

void FRanVfxAudioManager::SpawnPersistentDropEgpAura(UWorld* World, int32 DropEntityID, const FString& EgpStem, const FVector& WorldPos)
{
	if (!World || !IsValid(World) || DropEntityID <= 0)
	{
		return;
	}

	const FString CleanStem = FPaths::GetBaseFilename(EgpStem.TrimStartAndEnd()).ToLower();
	if (CleanStem.IsEmpty())
	{
		return;
	}

	FRanCombatPoolState& Pool = GetPoolState(World);
	if (FPersistentDropEgpAuraEntry* Existing = Pool.ActiveDropEgpAuras.Find(DropEntityID))
	{
		DestroyDropAuraEntry(*Existing);
		Pool.ActiveDropEgpAuras.Remove(DropEntityID);
	}

	UGameInstance* GI = World->GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net)
	{
		return;
	}

	TArray<FRanEffectEgpLayer> Layers = Net->GetEffectEgpLayers(CleanStem);
	if (Layers.Num() == 0)
	{
		return;
	}

	AActor* HostActor = EnsureEgpPoolActor(World, Pool);
	if (!HostActor)
	{
		return;
	}

	if (!Pool.CachedPlaneMesh.IsValid())
	{
		if (UStaticMesh* PM = LoadObject<UStaticMesh>(nullptr, GEgpPlaneMeshPath))
		{
			Pool.CachedPlaneMesh = TStrongObjectPtr<UStaticMesh>(PM);
		}
	}
	UStaticMesh* PlaneMesh = Pool.CachedPlaneMesh.Get();
	if (!PlaneMesh)
	{
		return;
	}

	// Evict oldest drop aura if at capacity so crowded fields never bloat components
	if (Pool.ActiveDropEgpAuras.Num() >= MaxPersistentDropEgpAuras)
	{
		int32 OldestID = 0;
		float MaxAge = -1.0f;
		for (const auto& Pair : Pool.ActiveDropEgpAuras)
		{
			if (Pair.Value.Age > MaxAge)
			{
				MaxAge = Pair.Value.Age;
				OldestID = Pair.Key;
			}
		}
		if (OldestID != 0)
		{
			if (FPersistentDropEgpAuraEntry* OldEntry = Pool.ActiveDropEgpAuras.Find(OldestID))
			{
				DestroyDropAuraEntry(*OldEntry);
			}
			Pool.ActiveDropEgpAuras.Remove(OldestID);
		}
	}

	const bool bIsUnique = CleanStem.Contains(TEXT("drop_unique"));
	const bool bIsRare = bIsUnique || CleanStem.Contains(TEXT("drop_rare"));

	FPersistentDropEgpAuraEntry NewEntry;
	NewEntry.DropEntityID = DropEntityID;
	NewEntry.WorldPos = WorldPos;

	// Build up to 4 authentic visual layers (prioritizing 0x0003 ground halo + 0x0004/0x0005 vertical aura beams)
	auto TryAddLayer = [&](const FRanEffectEgpLayer& Layer, int32 LayerOrder) -> bool
	{
		if (NewEntry.Layers.Num() >= 4) return false;
		if (Layer.TypeID != 0x0003 && Layer.TypeID != 0x0004 && Layer.TypeID != 0x0005 && Layer.TypeID != 0x0002)
		{
			return false;
		}
		const FString TexLo = Layer.TextureStem.ToLower();
		// Skip shadow-only dark circle_shadow layers on additive drops so we never draw flat squares
		if (TexLo.Contains(TEXT("circle_shadow")) && Layer.BlendMode <= 3)
		{
			return false;
		}
		UTexture2D* LayerTex = LoadEgpTexture(Layer.TextureStem, Pool);
		if (!LayerTex)
		{
			return false;
		}
		UMaterialInterface* BaseMat = LoadEgpBaseMaterial(Layer.BlendMode, Pool);
		UMaterialInstanceDynamic* MID = BaseMat ? UMaterialInstanceDynamic::Create(BaseMat, HostActor) : nullptr;
		if (!MID)
		{
			return false;
		}

		FLinearColor Tint(
			FMath::Clamp(Layer.ColorR, 0.05f, 1.0f),
			FMath::Clamp(Layer.ColorG, 0.05f, 1.0f),
			FMath::Clamp(Layer.ColorB, 0.05f, 1.0f),
			FMath::Clamp(Layer.ColorA > 0.01f ? Layer.ColorA : 0.85f, 0.20f, 1.0f));
		MID->SetTextureParameterValue(TEXT("EffectTex"), LayerTex);
		MID->SetTextureParameterValue(TEXT("Texture"), LayerTex);
		MID->SetTextureParameterValue(TEXT("BaseTexture"), LayerTex);
		MID->SetTextureParameterValue(TEXT("EffectTexture"), LayerTex);
		MID->SetVectorParameterValue(TEXT("TintColor"), Tint);
		MID->SetScalarParameterValue(TEXT("Opacity"), Tint.A);
		MID->SetScalarParameterValue(TEXT("Intensity"), bIsUnique ? 1.25f : (bIsRare ? 1.05f : 0.85f));

		const bool bGroundLayer = (Layer.TypeID == 0x0003);
		const float YawBase = static_cast<float>((DropEntityID * 37 + LayerOrder * 45) % 360);

		if (bGroundLayer)
		{
			const float RingSizeCm = bIsUnique ? 72.0f : (bIsRare ? 58.0f : 44.0f);
			UStaticMeshComponent* RingComp = NewObject<UStaticMeshComponent>(HostActor, NAME_None, RF_Transient);
			if (!RingComp) return false;
			RingComp->SetupAttachment(HostActor->GetRootComponent());
			RingComp->SetStaticMesh(PlaneMesh);
			RingComp->SetMaterial(0, MID);
			RingComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			RingComp->SetCastShadow(false);
			RingComp->SetWorldLocationAndRotation(WorldPos + FVector(0.0, 0.0, 3.0), FRotator(0.0, static_cast<double>(YawBase), 0.0));
			const float S = RingSizeCm / 100.0f;
			RingComp->SetWorldScale3D(FVector(S, S, 1.0f));
			RingComp->RegisterComponent();

			FPersistentDropEgpAuraLayer DL;
			DL.CompA = RingComp;
			DL.MID = MID;
			DL.BaseTint = Tint;
			DL.BaseWidthCm = RingSizeCm;
			DL.BaseHeightCm = RingSizeCm;
			DL.BaseYawDeg = YawBase;
			DL.SpinSpeedDeg = bIsRare ? 12.0f : 6.0f;
			DL.PhaseOffset = static_cast<float>(LayerOrder) * 1.1f;
			DL.bIsGround = true;
			NewEntry.Layers.Add(DL);
			return true;
		}

		// Crossed 3D vertical aura planes (0x0004 MESH 1d_lighting / 0x0005 SEQUENCE beam_120229 / _eff_flare02)
		const float WidthCm = (Layer.TypeID == 0x0002)
			? (bIsUnique ? 32.0f : 24.0f)
			: (bIsUnique ? 46.0f : (bIsRare ? 38.0f : 28.0f));
		const float HeightCm = (Layer.TypeID == 0x0002)
			? (bIsUnique ? 48.0f : 36.0f)
			: (bIsUnique ? 128.0f : (bIsRare ? 105.0f : 62.0f));
		const FVector CenterPos = WorldPos + FVector(0.0, 0.0, HeightCm * 0.45f);
		const float WS = WidthCm / 100.0f;
		const float HS = HeightCm / 100.0f;

		UStaticMeshComponent* PlaneA = NewObject<UStaticMeshComponent>(HostActor, NAME_None, RF_Transient);
		UStaticMeshComponent* PlaneB = NewObject<UStaticMeshComponent>(HostActor, NAME_None, RF_Transient);
		if (!PlaneA || !PlaneB)
		{
			if (PlaneA) PlaneA->DestroyComponent();
			if (PlaneB) PlaneB->DestroyComponent();
			return false;
		}

		PlaneA->SetupAttachment(HostActor->GetRootComponent());
		PlaneA->SetStaticMesh(PlaneMesh);
		PlaneA->SetMaterial(0, MID);
		PlaneA->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PlaneA->SetCastShadow(false);
		PlaneA->SetWorldLocationAndRotation(CenterPos, FRotator(90.0, static_cast<double>(YawBase), 0.0));
		PlaneA->SetWorldScale3D(FVector(HS, WS, 1.0f));
		PlaneA->RegisterComponent();

		PlaneB->SetupAttachment(HostActor->GetRootComponent());
		PlaneB->SetStaticMesh(PlaneMesh);
		PlaneB->SetMaterial(0, MID);
		PlaneB->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PlaneB->SetCastShadow(false);
		PlaneB->SetWorldLocationAndRotation(CenterPos, FRotator(90.0, static_cast<double>(YawBase) + 90.0, 0.0));
		PlaneB->SetWorldScale3D(FVector(HS, WS, 1.0f));
		PlaneB->RegisterComponent();

		FPersistentDropEgpAuraLayer DL;
		DL.CompA = PlaneA;
		DL.CompB = PlaneB;
		DL.MID = MID;
		DL.BaseTint = Tint;
		DL.BaseWidthCm = WidthCm;
		DL.BaseHeightCm = HeightCm;
		DL.BaseYawDeg = YawBase;
		DL.SpinSpeedDeg = bIsUnique ? 20.0f : (bIsRare ? 12.0f : 8.0f);
		DL.PhaseOffset = static_cast<float>(LayerOrder) * 0.9f;
		DL.bIsGround = false;
		NewEntry.Layers.Add(DL);
		return true;
	};

	// Pass 1: Ground halo + MESH + SEQUENCE vertical beams first
	int32 Order = 0;
	for (const FRanEffectEgpLayer& Layer : Layers)
	{
		if (Layer.TypeID == 0x0003 || Layer.TypeID == 0x0004 || Layer.TypeID == 0x0005)
		{
			TryAddLayer(Layer, Order++);
		}
	}
	// Pass 2: Particle flare accent if slots remain
	for (const FRanEffectEgpLayer& Layer : Layers)
	{
		if (NewEntry.Layers.Num() >= 4) break;
		if (Layer.TypeID == 0x0002)
		{
			TryAddLayer(Layer, Order++);
		}
	}

	if (NewEntry.Layers.Num() == 0)
	{
		return;
	}

	// Subtle ground glow point light for rare/unique drops
	if (bIsRare)
	{
		if (UPointLightComponent* LightComp = NewObject<UPointLightComponent>(HostActor, NAME_None, RF_Transient))
		{
			LightComp->SetupAttachment(HostActor->GetRootComponent());
			LightComp->SetWorldLocation(WorldPos + FVector(0.0, 0.0, 32.0));
			LightComp->SetCastShadows(false);
			LightComp->SetAttenuationRadius(bIsUnique ? 220.0f : 165.0f);
			LightComp->SetIntensity(bIsUnique ? 2200.0f : 1400.0f);
			LightComp->SetLightColor(NewEntry.Layers[0].BaseTint);
			LightComp->RegisterComponent();
			NewEntry.GlowLight = LightComp;
		}
	}

	Pool.ActiveDropEgpAuras.Add(DropEntityID, MoveTemp(NewEntry));
}

void FRanVfxAudioManager::RemovePersistentDropEgpAura(int32 DropEntityID)
{
	if (DropEntityID <= 0)
	{
		return;
	}
	FRanCombatPoolState& Pool = GetPoolState(nullptr);
	if (FPersistentDropEgpAuraEntry* Found = Pool.ActiveDropEgpAuras.Find(DropEntityID))
	{
		DestroyDropAuraEntry(*Found);
		Pool.ActiveDropEgpAuras.Remove(DropEntityID);
	}
}

void FRanVfxAudioManager::ClearAllPersistentDropEgpAuras()
{
	FRanCombatPoolState& Pool = GetPoolState(nullptr);
	for (auto& Pair : Pool.ActiveDropEgpAuras)
	{
		DestroyDropAuraEntry(Pair.Value);
	}
	Pool.ActiveDropEgpAuras.Reset();
}
