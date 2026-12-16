#include "RanVfxAudioManager.h"
#include "RanGameMode.h"
#include "RanNetBridgeSubsystem.h"
#include "RanPlayerCharacter.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundWave.h"
#include "AudioDevice.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"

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

	struct FRanCombatPoolState
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AActor> LightPoolActor;
		FSkillLightSlot LightSlots[FRanVfxAudioManager::MaxConcurrentSkillLights];
		TWeakObjectPtr<AActor> DecalPoolActor;
		FImpactDecalSlot DecalSlots[FRanVfxAudioManager::MaxPooledImpactDecals];
		int32 DecalRingWriteIdx = 0;
		TArray<FWeaponTrailEntry> ActiveTrails;
	};

	FRanCombatPoolState& GetPoolState(UWorld* World)
	{
		static FRanCombatPoolState GState;
		if (World && GState.World.Get() != World)
		{
			// Map/world changed: discard stale weak references cleanly
			GState.World = World;
			GState.LightPoolActor.Reset();
			for (FSkillLightSlot& S : GState.LightSlots) S = FSkillLightSlot();
			GState.DecalPoolActor.Reset();
			for (FImpactDecalSlot& D : GState.DecalSlots) D = FImpactDecalSlot();
			GState.DecalRingWriteIdx = 0;
			GState.ActiveTrails.Reset();
		}
		return GState;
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
}

void FRanVfxAudioManager::ClearPoolsForWorld(UWorld* World)
{
	if (!World) return;
	FRanCombatPoolState& Pool = GetPoolState(World);
	if (AActor* LA = Pool.LightPoolActor.Get())
	{
		LA->Destroy();
	}
	Pool.LightPoolActor.Reset();
	for (FSkillLightSlot& S : Pool.LightSlots) S = FSkillLightSlot();

	if (AActor* DA = Pool.DecalPoolActor.Get())
	{
		DA->Destroy();
	}
	Pool.DecalPoolActor.Reset();
	for (FImpactDecalSlot& D : Pool.DecalSlots) D = FImpactDecalSlot();
	Pool.DecalRingWriteIdx = 0;

	for (FWeaponTrailEntry& Entry : Pool.ActiveTrails)
	{
		if (UNiagaraComponent* Comp = Entry.Comp.Get())
		{
			Comp->DeactivateImmediate();
			Comp->DestroyComponent();
		}
	}
	Pool.ActiveTrails.Reset();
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

void FRanVfxAudioManager::TriggerSkillVfxForSkill(
	ARanPlayerController* PC,
	int32 SkillMainID,
	int32 SkillSubID,
	const FVector& CasterPos,
	const FVector& TargetPos)
{
	if (!PC) return;

	FString SkillName;
	if (UGameInstance* GI = PC->GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			SkillName = Net->GetSkillName(SkillMainID, SkillSubID);
		}
	}
	const FString Low = SkillName.ToLower();

	int32 WeaponClassIdx = 1;
	if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(PC->GetPawn()))
	{
		WeaponClassIdx = RC->GetWeaponClassIdx();
	}

	ERanVfxArchetype Primary = ERanVfxArchetype::SwordWave;
	ERanVfxArchetype Secondary = ERanVfxArchetype::HitSpark;
	FLinearColor PrimaryColor = GetArchetypeDef(Primary).DefaultTint;
	FLinearColor SecondaryColor = FLinearColor(0.55f, 0.85f, 1.0f);
	FString SfxKey = TEXT("SFX_Ran_Sword_Cast");

	if (Low.Contains(TEXT("fire")) || Low.Contains(TEXT("flame")) || Low.Contains(TEXT("burn")) || Low.Contains(TEXT("inferno")) || Low.Contains(TEXT("ไฟ")) || Low.Contains(TEXT("เพลิง")))
	{
		Primary = ERanVfxArchetype::Fire;
		Secondary = ERanVfxArchetype::HitSpark;
		PrimaryColor = FLinearColor(1.0f, 0.34f, 0.06f);
		SecondaryColor = FLinearColor(1.0f, 0.78f, 0.18f);
		SfxKey = TEXT("SFX_Ran_Elem_Fire");
	}
	else if (Low.Contains(TEXT("ice")) || Low.Contains(TEXT("frost")) || Low.Contains(TEXT("cold")) || Low.Contains(TEXT("freeze")) || Low.Contains(TEXT("น้ำแข็ง")) || Low.Contains(TEXT("เยือก")))
	{
		Primary = ERanVfxArchetype::Ice;
		Secondary = ERanVfxArchetype::Buff;
		PrimaryColor = FLinearColor(0.32f, 0.86f, 1.0f);
		SecondaryColor = FLinearColor(0.85f, 0.96f, 1.0f);
		SfxKey = TEXT("SFX_Ran_Elem_Ice");
	}
	else if (Low.Contains(TEXT("light")) || Low.Contains(TEXT("elec")) || Low.Contains(TEXT("thunder")) || Low.Contains(TEXT("shock")) || Low.Contains(TEXT("สายฟ้า")) || Low.Contains(TEXT("อัสนี")))
	{
		Primary = ERanVfxArchetype::Lightning;
		Secondary = ERanVfxArchetype::HitSpark;
		PrimaryColor = FLinearColor(0.55f, 0.72f, 1.0f);
		SecondaryColor = FLinearColor(1.0f, 0.98f, 0.65f);
		SfxKey = TEXT("SFX_Ran_Elem_Lightning");
	}
	else if (Low.Contains(TEXT("poison")) || Low.Contains(TEXT("venom")) || Low.Contains(TEXT("toxic")) || Low.Contains(TEXT("curse")) || Low.Contains(TEXT("พิษ")))
	{
		Primary = ERanVfxArchetype::Poison;
		Secondary = ERanVfxArchetype::HitSpark;
		PrimaryColor = FLinearColor(0.28f, 0.95f, 0.34f);
		SecondaryColor = FLinearColor(0.68f, 0.25f, 0.95f);
		SfxKey = TEXT("SFX_Ran_Elem_Poison");
	}
	else if (Low.Contains(TEXT("heal")) || Low.Contains(TEXT("cure")) || Low.Contains(TEXT("recover")) || Low.Contains(TEXT("ฟื้น")) || Low.Contains(TEXT("รักษา")))
	{
		Primary = ERanVfxArchetype::Heal;
		Secondary = ERanVfxArchetype::Buff;
		PrimaryColor = FLinearColor(0.25f, 1.0f, 0.55f);
		SecondaryColor = FLinearColor(1.0f, 0.94f, 0.55f);
		SfxKey = TEXT("SFX_Ran_Elem_Heal");
	}
	else if (Low.Contains(TEXT("buff")) || Low.Contains(TEXT("aura")) || Low.Contains(TEXT("shield")) || Low.Contains(TEXT("bless")) || Low.Contains(TEXT("เสริม")))
	{
		Primary = ERanVfxArchetype::Buff;
		Secondary = ERanVfxArchetype::Heal;
		PrimaryColor = FLinearColor(1.0f, 0.86f, 0.32f);
		SecondaryColor = FLinearColor(0.45f, 0.95f, 1.0f);
		SfxKey = TEXT("SFX_Ran_Elem_Heal");
	}
	else if (Low.Contains(TEXT("laser")) || Low.Contains(TEXT("rail")) || Low.Contains(TEXT("plasma")) || Low.Contains(TEXT("beam")) || Low.Contains(TEXT("เลเซอร์")))
	{
		Primary = ERanVfxArchetype::Laser;
		Secondary = ERanVfxArchetype::HitSpark;
		PrimaryColor = FLinearColor(0.10f, 0.88f, 1.0f);
		SecondaryColor = FLinearColor(0.90f, 0.98f, 1.0f);
		SfxKey = TEXT("SFX_Ran_Gun_Cast");
	}
	else if (Low.Contains(TEXT("gun")) || Low.Contains(TEXT("shot")) || Low.Contains(TEXT("bullet")) || Low.Contains(TEXT("snipe")) || Low.Contains(TEXT("ปืน")))
	{
		Primary = ERanVfxArchetype::Bullet;
		Secondary = ERanVfxArchetype::Laser;
		PrimaryColor = FLinearColor(0.45f, 0.92f, 1.0f);
		SecondaryColor = FLinearColor(1.0f, 0.86f, 0.35f);
		SfxKey = TEXT("SFX_Ran_Gun_Cast");
	}
	else if (Low.Contains(TEXT("sword")) || Low.Contains(TEXT("slash")) || Low.Contains(TEXT("blade")) || Low.Contains(TEXT("cut")) || Low.Contains(TEXT("ดาบ")))
	{
		Primary = ERanVfxArchetype::SwordWave;
		Secondary = ERanVfxArchetype::Lightning;
		PrimaryColor = FLinearColor(1.0f, 0.84f, 0.20f);
		SecondaryColor = FLinearColor(0.55f, 0.85f, 1.0f);
		SfxKey = TEXT("SFX_Ran_Sword_Cast");
	}
	else
	{
		// Deterministic class-aware & SkillMainID-range mapping (zero random % 6!)
		int32 EffectiveClass = WeaponClassIdx;
		const bool bIsExtremeSkill = (SkillMainID >= 30 && SkillMainID <= 33);
		if (SkillMainID >= 0 && SkillMainID <= 3) EffectiveClass = 0;        // Brawler
		else if (SkillMainID >= 4 && SkillMainID <= 7) EffectiveClass = 1;   // Swordsman
		else if (SkillMainID >= 8 && SkillMainID <= 11) EffectiveClass = 2;  // Archer
		else if (SkillMainID >= 12 && SkillMainID <= 15) EffectiveClass = 3; // Shaman
		else if (bIsExtremeSkill) EffectiveClass = 1;                        // Extreme
		else if (SkillMainID >= 36 && SkillMainID <= 39) EffectiveClass = 4; // Gunner
		else if (SkillMainID >= 43 && SkillMainID <= 46) EffectiveClass = 6; // Assassin

		switch (FMath::Clamp(EffectiveClass, 0, 6))
		{
		case 0: // Brawler -> Fiery Impact + HitSpark
			Primary = ERanVfxArchetype::Fire;
			Secondary = ERanVfxArchetype::HitSpark;
			PrimaryColor = FLinearColor(1.0f, 0.42f, 0.12f);
			SecondaryColor = FLinearColor(1.0f, 0.82f, 0.30f);
			SfxKey = TEXT("SFX_Ran_Knuckle_Cast");
			break;
		case 2: // Archer -> High-velocity Bullet + Buff Wind
			Primary = ERanVfxArchetype::Bullet;
			Secondary = ERanVfxArchetype::Buff;
			PrimaryColor = FLinearColor(0.24f, 0.96f, 0.52f);
			SecondaryColor = FLinearColor(0.85f, 1.0f, 0.65f);
			SfxKey = TEXT("SFX_Ran_Bow_Cast");
			break;
		case 3: // Shaman -> Deterministic elemental rotation by SkillMainID/SubID
			if ((SkillSubID & 1) == 0)
			{
				Primary = ERanVfxArchetype::Lightning;
				Secondary = ERanVfxArchetype::Buff;
				PrimaryColor = FLinearColor(0.45f, 0.40f, 1.0f);
				SecondaryColor = FLinearColor(0.20f, 0.90f, 1.0f);
				SfxKey = TEXT("SFX_Ran_Elem_Lightning");
			}
			else
			{
				Primary = ERanVfxArchetype::Ice;
				Secondary = ERanVfxArchetype::Buff;
				PrimaryColor = FLinearColor(0.32f, 0.86f, 1.0f);
				SecondaryColor = FLinearColor(0.85f, 0.96f, 1.0f);
				SfxKey = TEXT("SFX_Ran_Staff_Cast");
			}
			break;
		case 4: // Gunner -> Bullet + Laser
			Primary = ERanVfxArchetype::Bullet;
			Secondary = ERanVfxArchetype::Laser;
			PrimaryColor = FLinearColor(0.10f, 0.88f, 1.0f);
			SecondaryColor = FLinearColor(0.85f, 0.96f, 1.0f);
			SfxKey = TEXT("SFX_Ran_Gun_Cast");
			break;
		case 5: // Tricker / Scythe -> Poison + SwordWave
			Primary = ERanVfxArchetype::Poison;
			Secondary = ERanVfxArchetype::SwordWave;
			PrimaryColor = FLinearColor(0.55f, 0.28f, 1.0f);
			SecondaryColor = FLinearColor(0.32f, 0.95f, 0.45f);
			SfxKey = TEXT("SFX_Ran_Scythe_Cast");
			break;
		case 6: // Assassin / Dagger -> SwordWave + HitSpark
			Primary = ERanVfxArchetype::SwordWave;
			Secondary = ERanVfxArchetype::HitSpark;
			PrimaryColor = FLinearColor(0.75f, 0.22f, 0.95f);
			SecondaryColor = FLinearColor(1.0f, 0.45f, 0.75f);
			SfxKey = TEXT("SFX_Ran_Dagger_Cast");
			break;
		default: // Swordsman / Extreme
			Primary = ERanVfxArchetype::SwordWave;
			Secondary = bIsExtremeSkill ? ERanVfxArchetype::Buff : ERanVfxArchetype::HitSpark;
			PrimaryColor = FLinearColor(1.0f, 0.84f, 0.20f);
			SecondaryColor = FLinearColor(0.55f, 0.85f, 1.0f);
			SfxKey = TEXT("SFX_Ran_Sword_Cast");
			break;
		}
	}

	const FVector Delta = TargetPos - CasterPos;
	const FRotator CastRot = (Delta.SizeSquared2D() > 25.0) ? Delta.Rotation() : FRotator::ZeroRotator;
	const bool bBeamOrProjectile = (Primary == ERanVfxArchetype::Laser || Primary == ERanVfxArchetype::Bullet);
	const FVector PrimarySpawnPos = bBeamOrProjectile ? (CasterPos + FVector(0.0, 0.0, 55.0)) : TargetPos;

	SpawnSkillNiagara(PC, Primary, PrimarySpawnPos, CastRot, PrimaryColor, 1.20f);
	SpawnSkillNiagara(PC, Secondary, TargetPos + FVector(0.0, 0.0, 32.0), CastRot, SecondaryColor, 0.90f);
	PlayRanSfxAtLocation(PC, SfxKey, TargetPos, 0.74f);

	// M3: Capped dynamic skill light bounce (max 4 concurrent, 0 on Low) + pooled ground impact decal (max 16)
	SpawnDynamicSkillLight(PC->GetWorld(), TargetPos + FVector(0.0, 0.0, 75.0), PrimaryColor, 14000.0f, 560.0f, 0.55f);
	SpawnPooledImpactDecal(PC->GetWorld(), TargetPos, ArchetypeToImpactDecalType(Primary), FVector(52.0f, 130.0f, 130.0f), 4.0f);
	if (APawn* LocalPawn = PC->GetPawn())
	{
		if (FVector::DistSquared2D(CasterPos, LocalPawn->GetActorLocation()) < 10000.0)
		{
			if (USceneComponent* AttachComp = FindLocalWeaponAttachComp(PC))
			{
				AttachOrTriggerWeaponTrail(AttachComp, PrimaryColor, 0.50f);
			}
		}
	}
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

	switch (FMath::Clamp(WeaponClassIdx, 0, 6))
	{
	case 0: // Knuckle / Brawler
		SpawnSkillNiagara(PC, ERanVfxArchetype::HitSpark, TargetPos + FVector(0.0, 0.0, 35.0), AttackRot, FLinearColor(1.0f, 0.45f, 0.12f), 1.05f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Knuckle_Cast"), CasterPos, 0.72f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Knuckle_Hit"), TargetPos, 0.72f);
		break;
	case 2: // Bow / Archer
		SpawnSkillNiagara(PC, ERanVfxArchetype::Bullet, CasterPos + FVector(0.0, 0.0, 55.0), AttackRot, FLinearColor(0.28f, 0.95f, 0.48f), 0.95f);
		SpawnSkillNiagara(PC, ERanVfxArchetype::HitSpark, TargetPos + FVector(0.0, 0.0, 40.0), AttackRot, FLinearColor(0.65f, 1.0f, 0.45f), 0.90f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Bow_Cast"), CasterPos, 0.70f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Bow_Hit"), TargetPos, 0.70f);
		break;
	case 3: // Staff / Shaman
		SpawnSkillNiagara(PC, ERanVfxArchetype::Laser, CasterPos + FVector(0.0, 0.0, 55.0), AttackRot, FLinearColor(0.45f, 0.35f, 1.0f), 1.0f);
		SpawnSkillNiagara(PC, ERanVfxArchetype::HitSpark, TargetPos + FVector(0.0, 0.0, 40.0), AttackRot, FLinearColor(0.20f, 0.90f, 1.0f), 1.0f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Staff_Cast"), CasterPos, 0.75f);
		break;
	case 4: // Gun / Gunner
		SpawnSkillNiagara(PC, ERanVfxArchetype::Laser, CasterPos + FVector(0.0, 0.0, 55.0), AttackRot, FLinearColor(0.10f, 0.88f, 1.0f), 1.0f);
		SpawnSkillNiagara(PC, ERanVfxArchetype::Bullet, CasterPos + FVector(0.0, 0.0, 55.0), AttackRot, FLinearColor(0.55f, 0.94f, 1.0f), 0.95f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Gun_Cast"), CasterPos, 0.76f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Gun_Hit"), TargetPos, 0.74f);
		break;
	case 5: // Scythe / Tricker
		SpawnSkillNiagara(PC, ERanVfxArchetype::SwordWave, TargetPos + FVector(0.0, 0.0, 35.0), AttackRot, FLinearColor(0.75f, 0.25f, 0.95f), 1.15f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Scythe_Cast"), CasterPos, 0.74f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Scythe_Hit"), TargetPos, 0.72f);
		break;
	case 6: // Dagger / Assassin
		SpawnSkillNiagara(PC, ERanVfxArchetype::SwordWave, TargetPos + FVector(0.0, 0.0, 35.0), AttackRot, FLinearColor(0.95f, 0.28f, 0.55f), 0.95f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Dagger_Cast"), CasterPos, 0.72f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Dagger_Hit"), TargetPos, 0.72f);
		break;
	default: // 1: Sword / Swordsman
		SpawnSkillNiagara(PC, ERanVfxArchetype::SwordWave, TargetPos + FVector(0.0, 0.0, 35.0), AttackRot, FLinearColor(1.0f, 0.86f, 0.22f), 1.10f);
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
			}
		}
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
