#pragma once

#include "CoreMinimal.h"

class ARanPlayerController;
class URanNetBridgeSubsystem;
class USkeletalMesh;
class USkeletalMeshComponent;
class UAnimSequence;
class AActor;

/**
 * Step 3 (v3.3.0): Resolves and animates all 223 rigged Crows/Bosses (/Game/RanChars/CrowsRigged/)
 * and 100 rigged NPCs (/Game/RanChars/NpcRigged/) using CrowRigAssetMap from CrowChfMap.tsv,
 * including NPC Idle <-> Talk dialogue transitions.
 */
class RANNETBRIDGE_API FRanNpcAnimHelper
{
public:
	struct FRigResolution
	{
		FString RigMeshPath;
		FString RootFolder;
		FString MeshName;
		bool bIsNpcRig = false;
	};

	static bool ResolveCrowOrNpcRig(
		URanNetBridgeSubsystem* Net,
		int32 NativeMainID,
		int32 NativeSubID,
		const FString& FallbackChfAsset,
		FRigResolution& OutRig);

	static UAnimSequence* LoadRigClip(const FString& RootFolder, const FString& MeshName, const TCHAR* Clip);
	static UAnimSequence* LoadEntityClip(USkeletalMesh* SkelMeshAsset, const TCHAR* Clip);

	static bool ApplyRiggedCrowOrNpcVisual(
		URanNetBridgeSubsystem* Net,
		int32 NativeMainID,
		int32 NativeSubID,
		const FString& ChfAssetName,
		USkeletalMeshComponent* SkelMesh,
		AActor* OwnerActor,
		float MeshScale);

	void PlayNpcTalkAnimation(ARanPlayerController* Controller, int32 NpcGlobID);
	void RestoreNpcIdleAnimation(ARanPlayerController* Controller);
	void HandleEntityRemoved(int32 EntityID);
	void Reset();
	int32 GetActiveTalkingNpcGlobID() const { return ActiveTalkingNpcGlobID; }

private:
	int32 ActiveTalkingNpcGlobID = 0;
};
