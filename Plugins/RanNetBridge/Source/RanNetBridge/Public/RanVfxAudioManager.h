#pragma once

#include "CoreMinimal.h"

class AActor;
class ARanPlayerController;
class UAnimSequence;
class UAudioComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class USceneComponent;
class USoundWave;
class UWorld;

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

enum class ERanImpactDecalType : uint8
{
	Fire = 0,
	Ice,
	Lightning,
	Poison,
	Slash,
	Count
};

/**
 * Step 5 (v3.5.0) + Milestone 3 (v4.2.0 Pillar 6):
 * Centralized UE5 Niagara Skill/Combat VFX, Weapon Trail Ribbons, Capped Dynamic Skill Lights (<=4),
 * Pooled Ground Impact Decals (<=16, 4.0s auto-fade), Crit Micro Camera Shake & Client Audio Manager.
 */
class RANNETBRIDGE_API FRanVfxAudioManager
{
public:
	static constexpr int32 MaxConcurrentSkillLights = 4;
	static constexpr int32 MaxPooledImpactDecals = 16;

	static int32 PreloadAllAssets(ARanPlayerController* PC);
	static int32 AuditAndLogSfxBank(ARanPlayerController* PC);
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

	static UNiagaraComponent* AttachOrTriggerWeaponTrail(
		USceneComponent* AttachComp,
		const FLinearColor& Tint,
		float Duration = 0.42f);

	static FLinearColor GetWeaponTrailTintForClass(int32 WeaponClassIdx);

	static void SpawnDynamicSkillLight(
		UWorld* World,
		const FVector& Loc,
		const FLinearColor& Color,
		float Intensity,
		float Radius,
		float Duration);

	static void SpawnPooledImpactDecal(
		UWorld* World,
		const FVector& ImpactLoc,
		ERanImpactDecalType Type,
		const FVector& Size = FVector(48.0f, 115.0f, 115.0f),
		float Duration = 4.0f);

	static void TriggerCritCameraShake(ARanPlayerController* PC, float Intensity = 1.0f);

	static void TickCombatPools(UWorld* World, float DeltaTime);
	static void ClearPoolsForWorld(UWorld* World);
	static int32 GetActiveSkillLightCount(UWorld* World);
	static int32 GetActiveImpactDecalCount(UWorld* World);
	static int32 GetActiveWeaponTrailCount(UWorld* World);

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

	// Phase E (v4.7.0): Real .egp skill VFX, EffectChar body FX, Animation.rcc timelines, & full 826 .wav audio
	static int32 AuditSkillEgpDispatch(ARanPlayerController* PC, int32 SkillMainID, int32 SkillSubID, int32 QualityTier);
	static int32 TriggerBodyEffectChar(ARanPlayerController* PC, AActor* TargetActor, const FString& EffectCharStem, float Duration = 1.6f);
	static void ScheduleAnimCfgEvents(
		ARanPlayerController* PC,
		AActor* OwnerActor,
		const UAnimSequence* PlayedSeq,
		const FString& CfgHintOrSkeleton,
		int32 ClipRoleMainType,
		int32 ClipSubType,
		const FVector& WorldPos,
		float PlayRate = 1.0f,
		int32 SkillMainID = -1,
		int32 SkillSubID = -1);
	static void StopLoopingAnimAudioForActor(AActor* OwnerActor);
	static UAudioComponent* PlaySoundAtLocationByStem(
		ARanPlayerController* PC,
		const FString& WavStem,
		const FVector& WorldPos,
		bool bLoop = false,
		AActor* OwnerActor = nullptr,
		float Volume = 0.78f);

	// Phase F (v4.8.0): DxSoundMan / CStaticSoundMan Map Ambient Point Sounds
	static void SpawnMapAmbientSoundsForActiveMap(ARanPlayerController* PC, const FString& WldStem, int32 QualityTier);
	static void UpdateMapAmbientSoundCulling(ARanPlayerController* PC, const FVector& ViewerLoc, int32 QualityTier, float DeltaTime = 0.0f);
	static void ClearMapAmbientSoundsForWorld(UWorld* World);
	static void GetLastAmbientSoundAuditStats(int32& OutMapDefs, int32& OutActiveVoices, int32& OutCulled, int32& OutMissingWav);

	// Phase E+ (v4.9.4): Persistent looping .egp aura VFX for field-dropped items (q.egp / drop_rare_* / drop_unique_*)
	static void SpawnPersistentDropEgpAura(UWorld* World, int32 DropEntityID, const FString& EgpStem, const FVector& WorldPos);
	static void RemovePersistentDropEgpAura(int32 DropEntityID);
	static void ClearAllPersistentDropEgpAuras();

	static FString NormalizeBgmStem(const FString& RawBgmName);
	static FString PlayMapBgm(ARanPlayerController* PC, int32 MapMainID, int32 MapSubID = 0);
	static void PlayFootstepSfx(ARanPlayerController* PC, const FVector& WorldLoc, int32 StepIndex);

	// Phase G: PKCombo WAV playback & Enchant feedback
	static void PlayPKComboSound(ARanPlayerController* PC, int32 ComboType, int32 ComboCount);
	static void PlayEnchantNoticeFeedback(ARanPlayerController* PC, int32 Grade);

	// Phase A (v4.3.0): Persistent BGM / SFX volume sliders & mute control
	static float BGMVolume;
	static float SFXVolume;
	static bool bAudioMuted;

	static void LoadAudioSettings();
	static void SaveAudioSettings();
	static float GetBGMVolume();
	static float GetSFXVolume();
	static bool IsAudioMuted();
	static void SetBGMVolume(ARanPlayerController* PC, float Volume);
	static void SetSFXVolume(float Volume);
	static void SetAudioMuted(ARanPlayerController* PC, bool bMuted);

private:
	static AActor* FindNearestActorNear(ARanPlayerController* PC, const FVector& WorldPos, float MaxDistCm, bool bPreferPawn);
};
