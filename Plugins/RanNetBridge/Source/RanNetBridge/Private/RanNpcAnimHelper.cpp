#include "RanNpcAnimHelper.h"
#include "RanGameMode.h"
#include "RanNetBridgeSubsystem.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"
#include "Misc/PackageName.h"

namespace
{
	FString ExtractMeshStemFromObjectPath(const FString& ObjectPath)
	{
		FString Working = ObjectPath.TrimStartAndEnd();
		int32 SlashIdx = INDEX_NONE;
		if (Working.FindLastChar(TEXT('/'), SlashIdx))
		{
			Working = Working.Mid(SlashIdx + 1);
		}
		int32 DotIdx = INDEX_NONE;
		if (Working.FindChar(TEXT('.'), DotIdx))
		{
			Working = Working.Left(DotIdx);
		}
		return Working;
	}
}

bool FRanNpcAnimHelper::ResolveCrowOrNpcRig(
	URanNetBridgeSubsystem* Net,
	int32 NativeMainID,
	int32 NativeSubID,
	const FString& FallbackChfAsset,
	FRigResolution& OutRig)
{
	OutRig = FRigResolution();

	if (Net)
	{
		const FString MappedPath = Net->GetCrowRigAssetPath(NativeMainID, NativeSubID);
		if (!MappedPath.IsEmpty())
		{
			const FString MeshStem = ExtractMeshStemFromObjectPath(MappedPath);
			if (!MeshStem.IsEmpty())
			{
				const bool bNpc = MappedPath.Contains(TEXT("/NpcRigged/"), ESearchCase::IgnoreCase)
					|| MeshStem.StartsWith(TEXT("SKM_Npc_"), ESearchCase::IgnoreCase);
				OutRig.RigMeshPath = MappedPath;
				OutRig.MeshName = MeshStem;
				OutRig.bIsNpcRig = bNpc;
				OutRig.RootFolder = bNpc ? TEXT("/Game/RanChars/NpcRigged") : TEXT("/Game/RanChars/CrowsRigged");
				return true;
			}
		}
	}

	// Fallback heuristic if an entry wasn't mapped in Cols[3] yet
	if (FallbackChfAsset.StartsWith(TEXT("SM_Crow"), ESearchCase::IgnoreCase))
	{
		const FString CandidateStem = FString(TEXT("SK")) + FallbackChfAsset.Mid(1);
		const FString CandidatePkg = FString::Printf(
			TEXT("/Game/RanChars/CrowsRigged/%s/%s/SkeletalMeshes/%s"),
			*CandidateStem, *CandidateStem, *CandidateStem);
		if (FPackageName::DoesPackageExist(CandidatePkg))
		{
			OutRig.RigMeshPath = CandidatePkg + TEXT(".") + CandidateStem;
			OutRig.MeshName = CandidateStem;
			OutRig.bIsNpcRig = false;
			OutRig.RootFolder = TEXT("/Game/RanChars/CrowsRigged");
			return true;
		}
	}

	return false;
}

UAnimSequence* FRanNpcAnimHelper::LoadRigClip(const FString& RootFolder, const FString& MeshName, const TCHAR* Clip)
{
	if (RootFolder.IsEmpty() || MeshName.IsEmpty() || !Clip)
	{
		return nullptr;
	}
	const FString Base = FString::Printf(TEXT("%s/%s/%s/SkeletalMeshes/"), *RootFolder, *MeshName, *MeshName);
	// Step 2/3 & new Step 3 assets use <MeshName><Clip>; earlier v3.0 assets use <MeshName>Anim_<Clip>
	const FString DirectPath = FString::Printf(TEXT("%s%s%s.%s%s"), *Base, *MeshName, Clip, *MeshName, Clip);
	if (UAnimSequence* DirectSeq = LoadObject<UAnimSequence>(nullptr, *DirectPath))
	{
		return DirectSeq;
	}
	const FString LegacyPath = FString::Printf(TEXT("%s%sAnim_%s.%sAnim_%s"), *Base, *MeshName, Clip, *MeshName, Clip);
	return LoadObject<UAnimSequence>(nullptr, *LegacyPath);
}

UAnimSequence* FRanNpcAnimHelper::LoadEntityClip(USkeletalMesh* SkelMeshAsset, const TCHAR* Clip)
{
	if (!SkelMeshAsset || !Clip)
	{
		return nullptr;
	}

	const FString Name = SkelMeshAsset->GetName();
	const FString ClipStr(Clip);

	if (Name.StartsWith(TEXT("SKM_Npc_"), ESearchCase::IgnoreCase))
	{
		if (UAnimSequence* Seq = LoadRigClip(TEXT("/Game/RanChars/NpcRigged"), Name, Clip))
		{
			return Seq;
		}
		// Some stationary NPCs have Idle + Talk without Walk; keep Idle instead of mannequin fallback
		if (!ClipStr.Equals(TEXT("Idle"), ESearchCase::IgnoreCase))
		{
			return LoadRigClip(TEXT("/Game/RanChars/NpcRigged"), Name, TEXT("Idle"));
		}
		return nullptr;
	}

	if (Name.StartsWith(TEXT("SKM_Crow"), ESearchCase::IgnoreCase))
	{
		if (UAnimSequence* Seq = LoadRigClip(TEXT("/Game/RanChars/CrowsRigged"), Name, Clip))
		{
			return Seq;
		}
		if (ClipStr.Equals(TEXT("Skill"), ESearchCase::IgnoreCase))
		{
			return LoadRigClip(TEXT("/Game/RanChars/CrowsRigged"), Name, TEXT("Attack"));
		}
		return nullptr;
	}

	if (Name.StartsWith(TEXT("SKM_RanChar_"), ESearchCase::IgnoreCase))
	{
		if (UAnimSequence* Seq = LoadRigClip(TEXT("/Game/RanChars/Skeletal"), Name, Clip))
		{
			return Seq;
		}
		if (!ClipStr.Equals(TEXT("Idle"), ESearchCase::IgnoreCase))
		{
			return LoadRigClip(TEXT("/Game/RanChars/Skeletal"), Name, TEXT("Idle"));
		}
		return nullptr;
	}

	if (Name.StartsWith(TEXT("SKM_RanPlayer_"), ESearchCase::IgnoreCase))
	{
		const TCHAR* Stem = Name.Contains(TEXT("Female")) ? TEXT("SKM_RanPlayer_Female") : TEXT("SKM_RanPlayer_Master");
		const FString ClipPath = FString::Printf(
			TEXT("/Game/RanChars/PlayerV2/%s/%s/SkeletalMeshes/%sSword_%s.%sSword_%s"),
			Stem, Stem, Stem, Clip, Stem, Clip);
		if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *ClipPath))
		{
			return Seq;
		}
	}

	return nullptr;
}

bool FRanNpcAnimHelper::ApplyRiggedCrowOrNpcVisual(
	URanNetBridgeSubsystem* Net,
	int32 NativeMainID,
	int32 NativeSubID,
	const FString& ChfAssetName,
	USkeletalMeshComponent* SkelMesh,
	AActor* OwnerActor,
	float MeshScale)
{
	if (!SkelMesh)
	{
		return false;
	}

	FRigResolution Rig;
	if (!ResolveCrowOrNpcRig(Net, NativeMainID, NativeSubID, ChfAssetName, Rig))
	{
		return false;
	}

	USkeletalMesh* RiggedMesh = LoadObject<USkeletalMesh>(nullptr, *Rig.RigMeshPath);
	if (!RiggedMesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("[RanRig] Failed to load rigged mesh %s for (%d,%d)"), *Rig.RigMeshPath, NativeMainID, NativeSubID);
		return false;
	}

	SkelMesh->SetSkeletalMesh(RiggedMesh);
	SkelMesh->SetVisibility(true, true);
	SkelMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	SkelMesh->SetRelativeScale3D(FVector(MeshScale * 0.54f));

	// Lift crouching wrestler proportionately at 0.54x scale so feet rest solidly on terrain; standard rigs rest at -52
	const float RelZ = Rig.MeshName.Equals(TEXT("SKM_CrowMxf_s_mob_ssireum"), ESearchCase::IgnoreCase) ? -26.0f : -52.0f;
	SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, RelZ));

	if (UAnimSequence* RigIdle = LoadRigClip(Rig.RootFolder, Rig.MeshName, TEXT("Idle")))
	{
		SkelMesh->PlayAnimation(RigIdle, true);
		SkelMesh->SetPlayRate(1.0f);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[RanRig] Rigged mesh %s has no Idle clip"), *Rig.MeshName);
	}

	return true;
}

void FRanNpcAnimHelper::PlayNpcTalkAnimation(ARanPlayerController* Controller, int32 NpcGlobID)
{
	if (!Controller || NpcGlobID <= 0)
	{
		return;
	}

	if (ActiveTalkingNpcGlobID != 0 && ActiveTalkingNpcGlobID != NpcGlobID)
	{
		RestoreNpcIdleAnimation(Controller);
	}

	ARanPlayerController::FSyncedEntity* Npc = Controller->SpawnedCrows.Find(NpcGlobID);
	if (!Npc || Npc->bIsDead)
	{
		return;
	}

	// Gently turn stationary NPC to face the interacting player
	if (AActor* NpcActor = Npc->Actor.Get())
	{
		if (APawn* LocalPawn = Controller->GetPawn())
		{
			const FVector ToPlayer = LocalPawn->GetActorLocation() - NpcActor->GetActorLocation();
			if (ToPlayer.Size2D() > 10.0f)
			{
				NpcActor->SetActorRotation(FRotator(0.0f, ToPlayer.Rotation().Yaw, 0.0f));
			}
		}
	}

	if (USkeletalMeshComponent* Skel = Npc->SkelMesh.Get())
	{
		if (USkeletalMesh* SM = Skel->GetSkeletalMeshAsset())
		{
			if (UAnimSequence* TalkSeq = LoadEntityClip(SM, TEXT("Talk")))
			{
				Skel->PlayAnimation(TalkSeq, true);
				Skel->SetPlayRate(1.0f);
				Npc->ActionAnimTimer = 12.0f;
				Npc->bIsWalking = false;
				ActiveTalkingNpcGlobID = NpcGlobID;
				UE_LOG(LogTemp, Display, TEXT("[RanNpcAnim] Playing Talk animation on NPC #%d (%s) mesh=%s"),
					NpcGlobID, *Npc->DisplayName, *SM->GetName());
			}
		}
	}
}

void FRanNpcAnimHelper::RestoreNpcIdleAnimation(ARanPlayerController* Controller)
{
	if (!Controller || ActiveTalkingNpcGlobID <= 0)
	{
		ActiveTalkingNpcGlobID = 0;
		return;
	}

	const int32 PrevNpcID = ActiveTalkingNpcGlobID;
	ActiveTalkingNpcGlobID = 0;

	if (ARanPlayerController::FSyncedEntity* Npc = Controller->SpawnedCrows.Find(PrevNpcID))
	{
		Npc->ActionAnimTimer = 0.0f;
		Npc->bIsWalking = false;
		if (!Npc->bIsDead)
		{
			if (USkeletalMeshComponent* Skel = Npc->SkelMesh.Get())
			{
				if (USkeletalMesh* SM = Skel->GetSkeletalMeshAsset())
				{
					if (UAnimSequence* IdleSeq = LoadEntityClip(SM, TEXT("Idle")))
					{
						Skel->PlayAnimation(IdleSeq, true);
						Skel->SetPlayRate(1.0f);
					}
				}
			}
		}
	}
}

void FRanNpcAnimHelper::HandleEntityRemoved(int32 EntityID)
{
	if (ActiveTalkingNpcGlobID == EntityID)
	{
		ActiveTalkingNpcGlobID = 0;
	}
}

void FRanNpcAnimHelper::Reset()
{
	ActiveTalkingNpcGlobID = 0;
}
