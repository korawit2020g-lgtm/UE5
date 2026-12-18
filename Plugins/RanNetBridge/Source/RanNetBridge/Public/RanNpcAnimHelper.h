#pragma once

#include "CoreMinimal.h"

class ARanPlayerController;
class URanNetBridgeSubsystem;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UAnimSequence;
class AActor;

/**
 * Step 3 (v3.3.0) + v4.1.0 R1 Parity:
 * Resolves and animates all 223 rigged Crows/Bosses (/Game/RanChars/CrowsRigged/)
 * and 100 rigged NPCs (/Game/RanChars/NpcRigged/) using CrowRigAssetMap from CrowChfMap.tsv,
 * including NPC Idle <-> Talk dialogue transitions and runtime uprightness/scale/floor normalization.
 */
class RANNETBRIDGE_API FRanNpcAnimHelper
{
public:
	static constexpr float ActorFloorZ = -52.0f;

	struct FRigResolution
	{
		FString RigMeshPath;
		FString RootFolder;
		FString MeshName;
		bool bIsNpcRig = false;
	};

	static bool IsNonHumanoidCrowAsset(const FString& AssetName);

	static bool ResolveCrowOrNpcRig(
		URanNetBridgeSubsystem* Net,
		int32 NativeMainID,
		int32 NativeSubID,
		const FString& FallbackChfAsset,
		FRigResolution& OutRig);

	static UAnimSequence* LoadRigClip(const FString& RootFolder, const FString& MeshName, const TCHAR* Clip);
	static UAnimSequence* LoadEntityClip(USkeletalMesh* SkelMeshAsset, const TCHAR* Clip);

	static bool PlayEntityClip(
		USkeletalMeshComponent* SkelMesh,
		const TCHAR* Clip,
		bool bLoop = true,
		float PlayRate = 1.0f,
		float MeshScale = 1.0f);

	static void NormalizeRiggedComponent(
		USkeletalMeshComponent* SkelMesh,
		float MeshScale = 1.0f,
		bool bFixOrientation = true);

	static bool NormalizeStaticCrowComponent(
		UStaticMeshComponent* StaticComp,
		const FString& AssetName,
		float MeshScale = 1.0f);

	static bool ApplyRiggedCrowOrNpcVisual(
		URanNetBridgeSubsystem* Net,
		int32 NativeMainID,
		int32 NativeSubID,
		const FString& ChfAssetName,
		USkeletalMeshComponent* SkelMesh,
		AActor* OwnerActor,
		float MeshScale);

	static void AuditCrowRigCoverage(
		URanNetBridgeSubsystem* Net,
		int32& OutTotalMapped,
		int32& OutIdleResolved,
		FString& OutSummary);

	/** Phase F (v4.8.0): Full accounting over CrowChfMap.tsv where Rigged + StaticProp + MissingSlim == Total. */
	static void AuditCrowRigCoverageDetailed(
		URanNetBridgeSubsystem* Net,
		int32& OutTotal,
		int32& OutRigged,
		int32& OutStaticProp,
		int32& OutMissingSlim,
		int32& OutIdleResolved,
		FString& OutSummary);

	static bool IsStaticPropCrowEntry(
		const FString& ChfStem,
		const FString& AssetName = TEXT(""),
		const FString& SkeletonStem = TEXT(""));

	static UAnimSequence* LoadEntityClipFromRegistry(
		URanNetBridgeSubsystem* Net,
		USkeletalMesh* SkelMeshAsset,
		const FString& SkeletonStem,
		const TCHAR* Clip,
		bool bRequireExactSkeleton = false);

	void PlayNpcTalkAnimation(ARanPlayerController* Controller, int32 NpcGlobID);
	void RestoreNpcIdleAnimation(ARanPlayerController* Controller);
	void HandleEntityRemoved(int32 EntityID);
	void Reset();
	int32 GetActiveTalkingNpcGlobID() const { return ActiveTalkingNpcGlobID; }

private:
	static FString ResolveCrowSkeletonStemForMesh(
		URanNetBridgeSubsystem* Net,
		ARanPlayerController* PC,
		AActor* OwnerActor,
		USkeletalMesh* SM);

	int32 ActiveTalkingNpcGlobID = 0;
};
