#pragma once

#include "CoreMinimal.h"

class ARanPlayerController;
class UNiagaraComponent;
class UNiagaraSystem;
class USoundWave;

enum class ERanVfxArchetype : uint8
{
	Fire = 0,
	Ice,
	Lightning,
	Poison,
	Buff,
	Heal,
	Laser,
	Bullet,
	SwordWave,
	HitSpark,
	Count
};

/**
 * Step 5 (v3.5.0): Centralized UE5 Niagara Skill/Combat VFX & Client Audio Manager.
 * Preloads all 10 NS_Ran_* Niagara systems and AudioRegistry.tsv USoundWave assets into
 * UPROPERTY-held caches on ARanPlayerController, dispatches deterministic class/elemental
 * Niagara casts and hit sparks, resolves AudioRegistry.tsv SFX keys, and normalizes
 * MapRegistry.tsv BgmName stems per (MapMainID, MapSubID).
 */
class RANNETBRIDGE_API FRanVfxAudioManager
{
public:
	static int32 PreloadAllAssets(ARanPlayerController* PC);
	static int32 GetLoadedNiagaraCount(ARanPlayerController* PC);
	static int32 GetLoadedSfxCount(ARanPlayerController* PC);
	static const TCHAR* GetNiagaraAssetPath(ERanVfxArchetype Archetype);
	static const TCHAR* GetArchetypeName(ERanVfxArchetype Archetype);

	static UNiagaraSystem* LoadOrGetNiagaraSystem(ARanPlayerController* PC, ERanVfxArchetype Archetype);

	static UNiagaraComponent* SpawnSkillNiagara(
		UObject* WorldContext,
		ERanVfxArchetype Archetype,
		const FVector& WorldPos,
		const FRotator& Rot,
		const FLinearColor& Tint,
		float Scale = 1.0f);

	static void TriggerSkillVfxForSkill(
		ARanPlayerController* PC,
		int32 SkillMainID,
		int32 SkillSubID,
		const FVector& CasterPos,
		const FVector& TargetPos);

	static void TriggerClassCombatVfx(
		ARanPlayerController* PC,
		int32 WeaponClassIdx,
		const FVector& CasterPos,
		const FVector& TargetPos);

	static void SpawnHitSpark(
		UObject* WorldContext,
		const FVector& WorldPos,
		bool bCriticalHit);

	static USoundWave* ResolveSoundWave(ARanPlayerController* PC, const FString& LogicalKey);
	static void PlayRanSfx(ARanPlayerController* PC, const FString& LogicalKey, float Volume = 0.70f);
	static void PlayRanSfxAtLocation(ARanPlayerController* PC, const FString& LogicalKey, const FVector& WorldLoc, float Volume = 0.75f);

	static FString NormalizeBgmStem(const FString& RawBgmName);
	static FString PlayMapBgm(ARanPlayerController* PC, int32 MapMainID, int32 MapSubID = 0);
	static void PlayFootstepSfx(ARanPlayerController* PC, const FVector& WorldLoc, int32 StepIndex);
};
