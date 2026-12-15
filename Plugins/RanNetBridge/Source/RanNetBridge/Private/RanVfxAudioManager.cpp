#include "RanVfxAudioManager.h"
#include "RanGameMode.h"
#include "RanNetBridgeSubsystem.h"
#include "RanPlayerCharacter.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundWave.h"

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
		TEXT("SFX_Ran_Skill"), TEXT("SFX_Ran_Sword"), TEXT("SFX_Ran_Gun"), TEXT("SFX_Ran_Hit")
	};
	for (const TCHAR* Key : CoreSfxKeys)
	{
		ResolveSoundWave(PC, Key);
	}

	if (UGameInstance* GI = PC->GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			for (const auto& Pair : Net->GetAudioRegistryMap())
			{
				if (!Pair.Key.StartsWith(TEXT("bgm_")))
				{
					ResolveSoundWave(PC, Pair.Key);
				}
			}
		}
	}

	return LoadedNiagara;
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
			return Comp;
		}
	}

	// Fallback if Niagara asset is missing: transient Lumen burst ring / PointLight
	if (PC)
	{
		const FRanArchetypeDef& Def = GetArchetypeDef(Archetype);
		PC->SpawnSkillVfxRing(WorldPos, Tint, 3.6f * ClampedScale, 0.55f, Def.FallbackRingTex);
	}
	else
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AActor* BurstActor = World->SpawnActor<AActor>(AActor::StaticClass(), WorldPos, Rot, SP))
		{
			UPointLightComponent* BurstLight = NewObject<UPointLightComponent>(BurstActor, TEXT("FallbackLumenBurst"));
			BurstLight->SetLightColor(Tint);
			BurstLight->SetIntensity(28000.0f);
			BurstLight->SetAttenuationRadius(520.0f * ClampedScale);
			BurstLight->SetCastShadows(false);
			BurstActor->SetRootComponent(BurstLight);
			BurstLight->RegisterComponent();
			BurstActor->SetLifeSpan(0.45f);
		}
	}
	return nullptr;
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
			SfxKey = TEXT("SFX_Ran_Sword_Cast");
			break;
		case 6: // Assassin / Dagger -> SwordWave + HitSpark
			Primary = ERanVfxArchetype::SwordWave;
			Secondary = ERanVfxArchetype::HitSpark;
			PrimaryColor = FLinearColor(0.75f, 0.22f, 0.95f);
			SecondaryColor = FLinearColor(1.0f, 0.45f, 0.75f);
			SfxKey = TEXT("SFX_Ran_Sword_Cast");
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
	PlayRanSfxAtLocation(PC, SfxKey, TargetPos, 0.76f);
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
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Sword_Cast"), CasterPos, 0.74f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Sword_Hit"), TargetPos, 0.72f);
		break;
	case 6: // Dagger / Assassin
		SpawnSkillNiagara(PC, ERanVfxArchetype::SwordWave, TargetPos + FVector(0.0, 0.0, 35.0), AttackRot, FLinearColor(0.95f, 0.28f, 0.55f), 0.95f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Sword_Cast"), CasterPos, 0.72f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Sword_Hit"), TargetPos, 0.72f);
		break;
	default: // 1: Sword / Swordsman
		SpawnSkillNiagara(PC, ERanVfxArchetype::SwordWave, TargetPos + FVector(0.0, 0.0, 35.0), AttackRot, FLinearColor(1.0f, 0.86f, 0.22f), 1.10f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Sword_Cast"), CasterPos, 0.74f);
		PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_Sword_Hit"), TargetPos, 0.72f);
		break;
	}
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
		if (ARanPlayerController* PC = ResolveControllerFromContext(WorldContext))
		{
			PlayRanSfxAtLocation(PC, TEXT("SFX_Ran_CritHit"), WorldPos, 0.85f);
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
		if (CacheKey == TEXT("sfx_ran_sword_cast") || CacheKey == TEXT("sfx_ran_sword_hit")) LegacyKey = TEXT("SFX_Ran_Sword");
		else if (CacheKey == TEXT("sfx_ran_gun_cast") || CacheKey == TEXT("sfx_ran_gun_hit")) LegacyKey = TEXT("SFX_Ran_Gun");
		else if (CacheKey == TEXT("sfx_ran_knuckle_cast") || CacheKey == TEXT("sfx_ran_knuckle_hit") || CacheKey == TEXT("sfx_ran_bow_hit") || CacheKey == TEXT("sfx_ran_mob_hit") || CacheKey == TEXT("sfx_ran_boss_hit") || CacheKey == TEXT("sfx_ran_pc_hurt")) LegacyKey = TEXT("SFX_Ran_Hit");
		else if (CacheKey == TEXT("sfx_ran_staff_cast") || CacheKey.StartsWith(TEXT("sfx_ran_elem_"))) LegacyKey = TEXT("SFX_Ran_Skill");
		else if (CacheKey == TEXT("sfx_ran_crithit")) LegacyKey = TEXT("SFX_Ran_Hit");
		else if (CacheKey == TEXT("sfx_ran_coin")) LegacyKey = TEXT("SFX_Ran_Loot");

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

void FRanVfxAudioManager::PlayRanSfx(ARanPlayerController* PC, const FString& LogicalKey, float Volume)
{
	if (!PC || PC->IsAudioMuted() || !PC->GetWorld()) return;
	if (USoundWave* SW = ResolveSoundWave(PC, LogicalKey))
	{
		UGameplayStatics::PlaySound2D(PC, SW, Volume);
	}
}

void FRanVfxAudioManager::PlayRanSfxAtLocation(ARanPlayerController* PC, const FString& LogicalKey, const FVector& WorldLoc, float Volume)
{
	if (!PC || PC->IsAudioMuted() || !PC->GetWorld()) return;
	if (USoundWave* SW = ResolveSoundWave(PC, LogicalKey))
	{
		UGameplayStatics::PlaySoundAtLocation(PC, SW, WorldLoc, Volume);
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

	const FString DesiredAsset = FString::Printf(TEXT("BGM_%s"), *Stem);
	if (PC->CurrentBgmAssetName == DesiredAsset && PC->ActiveBgmComponent.IsValid() && PC->ActiveBgmComponent->IsPlaying())
	{
		PC->ActiveBgmComponent->SetVolumeMultiplier(PC->IsAudioMuted() ? 0.0f : 0.32f);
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
		if (UAudioComponent* Comp = UGameplayStatics::SpawnSound2D(PC, SW, PC->IsAudioMuted() ? 0.0f : 0.32f))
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
