#include "RanNpcAnimHelper.h"
#include "RanCharacterAppearance.h"
#include "RanGameMode.h"
#include "RanNetBridgeSubsystem.h"
#include "RanVfxAudioManager.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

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

	bool FindFirstValidBoneCompPos(USkeletalMeshComponent* SkelMesh, std::initializer_list<const TCHAR*> Candidates, FVector& OutCompPos)
	{
		if (!SkelMesh || !SkelMesh->GetSkeletalMeshAsset())
		{
			return false;
		}
		for (const TCHAR* Name : Candidates)
		{
			const FName BoneFName(Name);
			if (SkelMesh->GetBoneIndex(BoneFName) != INDEX_NONE)
			{
				OutCompPos = SkelMesh->GetBoneLocation(BoneFName, EBoneSpaces::ComponentSpace);
				return true;
			}
		}
		return false;
	}

	// Evaluate a candidate animation at t=0 on SkelMesh to detect T-pose / near-identity UpperArm clips
	// so SKM_CrowMxf_* models never fall into T-pose when CrowAnims has unrotated arms while local clip is posed.
	bool HasNearIdentityUpperArmsOnMesh(USkeletalMeshComponent* SkelMesh, UAnimSequence* Seq)
	{
		if (!SkelMesh || !Seq || !SkelMesh->GetSkeletalMeshAsset())
		{
			return false;
		}
		if (FRanNpcAnimHelper::IsNonHumanoidCrowAsset(SkelMesh->GetSkeletalMeshAsset()->GetName()))
		{
			return false;
		}
		auto FindBone = [&](std::initializer_list<const TCHAR*> Candidates) -> int32
		{
			for (const TCHAR* N : Candidates)
			{
				const int32 Idx = SkelMesh->GetBoneIndex(FName(N));
				if (Idx != INDEX_NONE) return Idx;
			}
			return INDEX_NONE;
		};
		const int32 RArm = FindBone({ TEXT("Bip01_R_UpperArm"), TEXT("Bip001_R_UpperArm") });
		const int32 LArm = FindBone({ TEXT("Bip01_L_UpperArm"), TEXT("Bip001_L_UpperArm") });
		if (RArm == INDEX_NONE && LArm == INDEX_NONE)
		{
			return false;
		}
		const EVisibilityBasedAnimTickOption PrevTickOpt = SkelMesh->VisibilityBasedAnimTickOption;
		SkelMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		SkelMesh->PlayAnimation(Seq, false);
		SkelMesh->TickAnimation(0.0f, false);
		SkelMesh->RefreshBoneTransforms();
		SkelMesh->VisibilityBasedAnimTickOption = PrevTickOpt;

		const TArray<FTransform>& LocalXfs = SkelMesh->GetBoneSpaceTransforms();
		auto IsNearId = [&](int32 Idx) -> bool
		{
			if (!LocalXfs.IsValidIndex(Idx)) return true;
			return FMath::Abs(LocalXfs[Idx].GetRotation().W) > 0.985f;
		};
		const bool bRId = (RArm == INDEX_NONE) || IsNearId(RArm);
		const bool bLId = (LArm == INDEX_NONE) || IsNearId(LArm);
		return bRId && bLId;
	}
}

bool FRanNpcAnimHelper::IsNonHumanoidCrowAsset(const FString& AssetName)
{
	if (AssetName.IsEmpty())
	{
		return false;
	}
	static const TCHAR* NonHumanoidTokens[] = {
		TEXT("mobiletruck"),
		TEXT("npc_mobiletruck"),
		TEXT("cart"),
		TEXT("npc_cart"),
		TEXT("SM_Crow_trans"),
		TEXT("s_trap"),
		TEXT("muhantrap_"),
		TEXT("muhantrap"),
		TEXT("dice_machine"),
		TEXT("npc_dice_machine"),
		TEXT("accountmachine"),
		TEXT("npc_accountmachine"),
		TEXT("account_machine"),
		TEXT("20_3dprint"),
		TEXT("sum_machine"),
		TEXT("emperium_crystal"),
		TEXT("gate_holl"),
		TEXT("hide_box"),
		TEXT("gbox"),
		TEXT("ldg_box"),
		TEXT("object_break_stones"),
		TEXT("break_stones"),
		TEXT("npc_flag_"),
		TEXT("npc_flag"),
		TEXT("school_flag"),
		TEXT("trickboom"),
		TEXT("trickrboom"),
		TEXT("trickvisibleboom"),
		TEXT("tombs"),
		TEXT("tree")
	};
	for (const TCHAR* Tok : NonHumanoidTokens)
	{
		if (AssetName.Contains(Tok, ESearchCase::IgnoreCase))
		{
			return true;
		}
	}
	if (AssetName.Contains(TEXT("school_"), ESearchCase::IgnoreCase) && AssetName.Contains(TEXT("_flag"), ESearchCase::IgnoreCase))
	{
		return true;
	}
	return AssetName.Equals(TEXT("trans"), ESearchCase::IgnoreCase);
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
				if (!bNpc)
				{
					const FString HeroBossPath = FRanCharacterAppearance::ResolveHeroBossRigMeshPath(MeshStem);
					if (!HeroBossPath.IsEmpty())
					{
						OutRig.RigMeshPath = HeroBossPath;
						OutRig.MeshName = ExtractMeshStemFromObjectPath(HeroBossPath);
						OutRig.bIsNpcRig = false;
						OutRig.RootFolder = TEXT("/Game/RanChars/BossesHero");
						return true;
					}
				}
				OutRig.RigMeshPath = MappedPath;
				OutRig.MeshName = MeshStem;
				OutRig.bIsNpcRig = bNpc;
				OutRig.RootFolder = bNpc ? TEXT("/Game/RanChars/NpcRigged") : TEXT("/Game/RanChars/CrowsRigged");
				return true;
			}
		}
	}

	if (!FallbackChfAsset.IsEmpty())
	{
		const FString HeroBossPath = FRanCharacterAppearance::ResolveHeroBossRigMeshPath(FallbackChfAsset);
		if (!HeroBossPath.IsEmpty())
		{
			OutRig.RigMeshPath = HeroBossPath;
			OutRig.MeshName = ExtractMeshStemFromObjectPath(HeroBossPath);
			OutRig.bIsNpcRig = false;
			OutRig.RootFolder = TEXT("/Game/RanChars/BossesHero");
			return true;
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

	if (Name.StartsWith(TEXT("SKM_HeroBoss_"), ESearchCase::IgnoreCase))
	{
		const FString Stem = Name.Mid(13);
		if (UAnimSequence* Seq = LoadRigClip(TEXT("/Game/RanChars/BossesHero"), Name, Clip))
		{
			return Seq;
		}
		if (UAnimSequence* Seq = LoadRigClip(TEXT("/Game/RanChars/BossesHero"), Stem, Clip))
		{
			return Seq;
		}
		if (UAnimSequence* Seq = LoadRigClip(TEXT("/Game/RanChars/CrowsRigged"), FString(TEXT("SKM_CrowMxf_")) + Stem, Clip))
		{
			return Seq;
		}
		if (UAnimSequence* Seq = LoadRigClip(TEXT("/Game/RanChars/CrowsRigged"), FString(TEXT("SKM_Crow_")) + Stem, Clip))
		{
			return Seq;
		}
		if (ClipStr.Equals(TEXT("Skill"), ESearchCase::IgnoreCase))
		{
			return LoadEntityClip(SkelMeshAsset, TEXT("Attack"));
		}
		return nullptr;
	}

	if (Name.StartsWith(TEXT("SKM_Crow"), ESearchCase::IgnoreCase))
	{
		if (UAnimSequence* Seq = LoadRigClip(TEXT("/Game/RanChars/CrowsRigged"), Name, Clip))
		{
			return Seq;
		}

		// Handle UE5 path-truncated clip names (e.g. pet_leopards_basemodel_01 / pet_dinosaur_basemodel_01)
		const FString DirPkg = FPackageName::GetLongPackagePath(SkelMeshAsset->GetOutermost()->GetName());
		auto TryDirClip = [&](const FString& AssetStem) -> UAnimSequence*
		{
			const FString FullPath = FString::Printf(TEXT("%s/%s%s.%s%s"), *DirPkg, *AssetStem, Clip, *AssetStem, Clip);
			return LoadObject<UAnimSequence>(nullptr, *FullPath);
		};
		if (Name.Contains(TEXT("pet_l_opards_basemodel_01"), ESearchCase::IgnoreCase))
		{
			if (ClipStr.Equals(TEXT("Idle"), ESearchCase::IgnoreCase) || ClipStr.Equals(TEXT("Walk"), ESearchCase::IgnoreCase))
			{
				if (UAnimSequence* Seq = TryDirClip(TEXT("SKM_CrowMxf_s_pet_l_ds_basemodel_01"))) return Seq;
			}
			else if (ClipStr.Equals(TEXT("Skill"), ESearchCase::IgnoreCase))
			{
				if (UAnimSequence* Seq = TryDirClip(TEXT("SKM_CrowMxf_s_pet_l_s_basemodel_01"))) return Seq;
			}
			else if (ClipStr.Equals(TEXT("Attack"), ESearchCase::IgnoreCase))
			{
				if (UAnimSequence* Seq = TryDirClip(TEXT("SKM_CrowMxf_s_pet_l__basemodel_01"))) return Seq;
			}
			else if (ClipStr.Equals(TEXT("Die"), ESearchCase::IgnoreCase))
			{
				if (UAnimSequence* Seq = TryDirClip(TEXT("SKM_CrowMxf_s_pet_l_rds_basemodel_01"))) return Seq;
			}
		}
		else if (Name.Contains(TEXT("pet_d_nosaur_basemodel_01"), ESearchCase::IgnoreCase))
		{
			if (ClipStr.Equals(TEXT("Idle"), ESearchCase::IgnoreCase) || ClipStr.Equals(TEXT("Walk"), ESearchCase::IgnoreCase))
			{
				if (UAnimSequence* Seq = TryDirClip(TEXT("SKM_CrowMxf_s_pet_d_ur_basemodel_01"))) return Seq;
			}
			else if (ClipStr.Equals(TEXT("Skill"), ESearchCase::IgnoreCase))
			{
				if (UAnimSequence* Seq = TryDirClip(TEXT("SKM_CrowMxf_s_pet_d_r_basemodel_01"))) return Seq;
			}
			else if (ClipStr.Equals(TEXT("Attack"), ESearchCase::IgnoreCase))
			{
				if (UAnimSequence* Seq = TryDirClip(TEXT("SKM_CrowMxf_s_pet_d__basemodel_01"))) return Seq;
			}
			else if (ClipStr.Equals(TEXT("Die"), ESearchCase::IgnoreCase))
			{
				if (UAnimSequence* Seq = TryDirClip(TEXT("SKM_CrowMxf_s_pet_d_aur_basemodel_01"))) return Seq;
			}
		}

		if (ClipStr.Equals(TEXT("Skill"), ESearchCase::IgnoreCase))
		{
			return LoadEntityClip(SkelMeshAsset, TEXT("Attack"));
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

void FRanNpcAnimHelper::NormalizeRiggedComponent(USkeletalMeshComponent* SkelMesh, float MeshScale, bool bFixOrientation)
{
	if (!SkelMesh || !SkelMesh->GetSkeletalMeshAsset())
	{
		return;
	}

	USkeletalMesh* SkelAsset = SkelMesh->GetSkeletalMeshAsset();
	const FString MeshName = SkelAsset->GetName();

	const FRotator BaselineRot(0.0f, -90.0f, 0.0f);
	float EffectiveScale = FMath::Max(MeshScale, 0.1f) * 0.54f;
	FRotator EffectiveRot = BaselineRot;

	// Never apply humanoid pitch/roll heuristics to vehicles, machines, traps, or portal markers
	if (IsNonHumanoidCrowAsset(MeshName))
	{
		SkelMesh->SetRelativeRotation(BaselineRot);
		SkelMesh->SetRelativeScale3D(FVector(EffectiveScale));
		SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, ActorFloorZ));
		return;
	}

	// Only check/adjust orientation and scale on Crow/NPC/HeroBoss skeletal rigs (not modular player armor)
	const bool bIsCrowOrNpc = MeshName.StartsWith(TEXT("SKM_Npc_"), ESearchCase::IgnoreCase)
		|| MeshName.StartsWith(TEXT("SKM_Crow"), ESearchCase::IgnoreCase)
		|| MeshName.StartsWith(TEXT("SKM_HeroBoss_"), ESearchCase::IgnoreCase);
	if (!bIsCrowOrNpc)
	{
		return;
	}

	// Evaluate current animated pose so we measure actual Head & Foot bone positions even before first render
	const EVisibilityBasedAnimTickOption PrevTickOpt = SkelMesh->VisibilityBasedAnimTickOption;
	SkelMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	SkelMesh->TickAnimation(0.0f, false);
	SkelMesh->RefreshBoneTransforms();
	SkelMesh->VisibilityBasedAnimTickOption = PrevTickOpt;

	int32 HeadBoneIdx = INDEX_NONE;
	int32 AnchorBoneIdx = INDEX_NONE;
	auto FindFirstBoneIdx = [&](std::initializer_list<const TCHAR*> Candidates) -> int32
	{
		for (const TCHAR* Name : Candidates)
		{
			const int32 Idx = SkelMesh->GetBoneIndex(FName(Name));
			if (Idx != INDEX_NONE) return Idx;
		}
		return INDEX_NONE;
	};
	HeadBoneIdx = FindFirstBoneIdx({ TEXT("Bip01_Head"), TEXT("Bip001_Head"), TEXT("Bip01_Neck"), TEXT("Bip001_Neck"), TEXT("Bip01_Spine2"), TEXT("Bip001_Spine1"), TEXT("Head") });
	const int32 PelvisBoneIdx = FindFirstBoneIdx({ TEXT("Bip01_Pelvis"), TEXT("Bip001_Pelvis"), TEXT("Bip001"), TEXT("Bip01") });
	const int32 LFootBoneIdx = FindFirstBoneIdx({ TEXT("Bip01_L_Foot"), TEXT("Bip001_L_Foot"), TEXT("Bip01_L_Calf"), TEXT("Bip001_L_Calf"), TEXT("L_Foot") });
	const int32 RFootBoneIdx = FindFirstBoneIdx({ TEXT("Bip01_R_Foot"), TEXT("Bip001_R_Foot"), TEXT("Bip01_R_Calf"), TEXT("Bip001_R_Calf"), TEXT("R_Foot") });

	FVector HeadComp = FVector::ZeroVector;
	FVector PelvisComp = FVector::ZeroVector;
	FVector LFootComp = FVector::ZeroVector;
	FVector RFootComp = FVector::ZeroVector;
	FVector LToeComp = FVector::ZeroVector;
	FVector RToeComp = FVector::ZeroVector;

	const bool bHasHead = (HeadBoneIdx != INDEX_NONE) && FindFirstValidBoneCompPos(SkelMesh,
		{ TEXT("Bip01_Head"), TEXT("Bip001_Head"), TEXT("Bip01_Neck"), TEXT("Bip001_Neck"), TEXT("Bip01_Spine2"), TEXT("Bip001_Spine1"), TEXT("Head") }, HeadComp);
	const bool bHasPelvis = (PelvisBoneIdx != INDEX_NONE) && FindFirstValidBoneCompPos(SkelMesh,
		{ TEXT("Bip01_Pelvis"), TEXT("Bip001_Pelvis"), TEXT("Bip001"), TEXT("Bip01") }, PelvisComp);
	const bool bHasLFoot = (LFootBoneIdx != INDEX_NONE) && FindFirstValidBoneCompPos(SkelMesh,
		{ TEXT("Bip01_L_Foot"), TEXT("Bip001_L_Foot"), TEXT("Bip01_L_Calf"), TEXT("Bip001_L_Calf"), TEXT("L_Foot") }, LFootComp);
	const bool bHasRFoot = (RFootBoneIdx != INDEX_NONE) && FindFirstValidBoneCompPos(SkelMesh,
		{ TEXT("Bip01_R_Foot"), TEXT("Bip001_R_Foot"), TEXT("Bip01_R_Calf"), TEXT("Bip001_R_Calf"), TEXT("R_Foot") }, RFootComp);
	const bool bHasLToe = FindFirstValidBoneCompPos(SkelMesh, { TEXT("Bip01_L_Toe0"), TEXT("Bip001_L_Toe0") }, LToeComp);
	const bool bHasRToe = FindFirstValidBoneCompPos(SkelMesh, { TEXT("Bip01_R_Toe0"), TEXT("Bip001_R_Toe0") }, RToeComp);

	const bool bHasFootBones = (bHasLFoot || bHasRFoot);
	if (bHasHead && (bHasFootBones || bHasPelvis))
	{
		AnchorBoneIdx = bHasFootBones ? (bHasLFoot ? LFootBoneIdx : RFootBoneIdx) : PelvisBoneIdx;

		FVector AnchorComp = PelvisComp;
		if (bHasFootBones)
		{
			FVector FootAvgComp = FVector::ZeroVector;
			int32 FootCount = 0;
			if (bHasLFoot) { FootAvgComp += LFootComp; ++FootCount; }
			if (bHasRFoot) { FootAvgComp += RFootComp; ++FootCount; }
			AnchorComp = FootAvgComp / static_cast<float>(FootCount);

			const FVector SpineBase = BaselineRot.RotateVector((HeadComp - AnchorComp) * EffectiveScale);
			const float SpineLenUE = SpineBase.Size();

			// Clamp severely oversized or underscaled humanoid NPCs/mobs to ~100cm UE scale (* MeshScale)
			const float TargetHeightUE = 96.0f * FMath::Max(MeshScale, 0.1f);
			if (SpineLenUE > 135.0f * FMath::Max(MeshScale, 0.1f) || (SpineLenUE > 1.0f && SpineLenUE < 45.0f * FMath::Max(MeshScale, 0.1f)))
			{
				const float ScaleFix = FMath::Clamp(TargetHeightUE / SpineLenUE, 0.04f, 4.0f);
				EffectiveScale *= ScaleFix;
			}
		}

		// Build component-space RefPose transforms so we detect bind-upright HeroBoss meshes inverted by legacy clips
		const FReferenceSkeleton& RefSkel = SkelAsset->GetRefSkeleton();
		const TArray<FTransform>& RefBonePose = RefSkel.GetRefBonePose();
		TArray<FTransform> RefCompTransforms;
		RefCompTransforms.SetNum(RefBonePose.Num());
		for (int32 BoneIdx = 0; BoneIdx < RefBonePose.Num(); ++BoneIdx)
		{
			const int32 ParentIdx = RefSkel.GetParentIndex(BoneIdx);
			RefCompTransforms[BoneIdx] = (ParentIdx != INDEX_NONE)
				? (RefBonePose[BoneIdx] * RefCompTransforms[ParentIdx])
				: RefBonePose[BoneIdx];
		}

		const FBox AssetBox = SkelAsset->GetBounds().GetBox();
		const bool bHeroBindUpright = MeshName.StartsWith(TEXT("SKM_HeroBoss_"), ESearchCase::IgnoreCase)
			&& AssetBox.Min.Z >= -15.0f && AssetBox.Max.Z > 100.0f;

		FVector VisualUpDir = BaselineRot.RotateVector((HeadComp - AnchorComp).GetSafeNormal());
		if (bHeroBindUpright
			&& RefCompTransforms.IsValidIndex(HeadBoneIdx)
			&& RefCompTransforms.IsValidIndex(AnchorBoneIdx))
		{
			const FVector RefSpineDir = (RefCompTransforms[HeadBoneIdx].GetLocation() - RefCompTransforms[AnchorBoneIdx].GetLocation()).GetSafeNormal();
			const FVector AnimSpineDir = (HeadComp - AnchorComp).GetSafeNormal();
			if (!RefSpineDir.IsNearlyZero() && !AnimSpineDir.IsNearlyZero())
			{
				const FQuat AnimDeltaFromRef = FQuat::FindBetweenNormals(RefSpineDir, AnimSpineDir);
				VisualUpDir = BaselineRot.RotateVector(AnimDeltaFromRef.RotateVector(FVector::UpVector));
			}
		}

		if (bFixOrientation && !VisualUpDir.IsNearlyZero())
		{
			if (FMath::Abs(VisualUpDir.Z) < 0.55f || VisualUpDir.Z < -0.35f)
			{
				const FQuat UprightDelta = FQuat::FindBetweenNormals(VisualUpDir, FVector::UpVector);
				const FQuat CorrectedQuat = UprightDelta * BaselineRot.Quaternion();
				EffectiveRot = CorrectedQuat.Rotator();
			}
		}

		// Place lowest foot/toe sole (or animated bounds bottom when legless) flush on ActorFloorZ (-52.0f)
		const FQuat FinalQuat = EffectiveRot.Quaternion();
		float MinFootZ = TNumericLimits<float>::Max();
		if (bHasFootBones)
		{
			auto AccumFootZ = [&](const FVector& CompPt, float SolePadUE)
			{
				const FVector ActorPt = FinalQuat.RotateVector(CompPt * EffectiveScale);
				MinFootZ = FMath::Min(MinFootZ, ActorPt.Z - SolePadUE);
			};
			const float ScaleRatio = EffectiveScale / 0.54f;
			if (bHasLToe) AccumFootZ(LToeComp, 1.5f * ScaleRatio);
			if (bHasRToe) AccumFootZ(RToeComp, 1.5f * ScaleRatio);
			if (!bHasLToe && bHasLFoot) AccumFootZ(LFootComp, 4.0f * ScaleRatio);
			if (!bHasRToe && bHasRFoot) AccumFootZ(RFootComp, 4.0f * ScaleRatio);
		}
		else
		{
			const int32 RootIdx = RefCompTransforms.IsValidIndex(0) ? 0 : INDEX_NONE;
			const FTransform RefRoot = (RootIdx != INDEX_NONE) ? RefCompTransforms[RootIdx] : FTransform::Identity;
			const FTransform AnimRoot = (RootIdx != INDEX_NONE) ? SkelMesh->GetBoneTransform(RootIdx, FTransform::Identity) : FTransform::Identity;
			for (int32 CornerIdx = 0; CornerIdx < 8; ++CornerIdx)
			{
				const FVector Corner(
					(CornerIdx & 1) ? AssetBox.Max.X : AssetBox.Min.X,
					(CornerIdx & 2) ? AssetBox.Max.Y : AssetBox.Min.Y,
					(CornerIdx & 4) ? AssetBox.Max.Z : AssetBox.Min.Z);
				const FVector AnimCompPt = (RootIdx != INDEX_NONE)
					? AnimRoot.TransformPosition(RefRoot.InverseTransformPosition(Corner))
					: Corner;
				const FVector RotPt = FinalQuat.RotateVector(AnimCompPt * EffectiveScale);
				MinFootZ = FMath::Min(MinFootZ, RotPt.Z);
			}
		}

		SkelMesh->SetRelativeRotation(EffectiveRot);
		SkelMesh->SetRelativeScale3D(FVector(EffectiveScale));

		if (MinFootZ < TNumericLimits<float>::Max() * 0.5f && FMath::IsFinite(MinFootZ))
		{
			const float RelZ = FMath::Clamp(ActorFloorZ - MinFootZ, -450.0f, 250.0f);
			SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, RelZ));
			return;
		}
	}

	// Fallback if bone names unavailable
	SkelMesh->SetRelativeRotation(EffectiveRot);
	SkelMesh->SetRelativeScale3D(FVector(EffectiveScale));
	const float FallbackRelZ = MeshName.Equals(TEXT("SKM_CrowMxf_s_mob_ssireum"), ESearchCase::IgnoreCase) ? -26.0f : ActorFloorZ;
	SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, FallbackRelZ));
}

FString FRanNpcAnimHelper::ResolveCrowSkeletonStemForMesh(
	URanNetBridgeSubsystem* Net,
	ARanPlayerController* PC,
	AActor* OwnerActor,
	USkeletalMesh* SM)
{
		if (!Net || !SM)
		{
			return FString();
		}

		FString SkeletonStem;
		if (PC && OwnerActor)
		{
			for (const auto& Pair : PC->SpawnedCrows)
			{
				if (Pair.Value.Actor.Get() == OwnerActor)
				{
					SkeletonStem = Net->GetCrowSkeletonStem(Pair.Value.NativeMainID, Pair.Value.NativeSubID);
					if (!SkeletonStem.IsEmpty())
					{
						return SkeletonStem;
					}
					break;
				}
			}
		}

		FString ChfName = SM->GetName();
		if (ChfName.StartsWith(TEXT("SKM_CrowMxf_"), ESearchCase::IgnoreCase))
		{
			ChfName = ChfName.Mid(12);
		}
		else if (ChfName.StartsWith(TEXT("SKM_HeroBoss_"), ESearchCase::IgnoreCase))
		{
			ChfName = ChfName.Mid(13);
		}
		else if (ChfName.StartsWith(TEXT("SKM_Crow_"), ESearchCase::IgnoreCase))
		{
			ChfName = ChfName.Mid(9);
		}
		else if (ChfName.StartsWith(TEXT("SKM_Npc_"), ESearchCase::IgnoreCase))
		{
			ChfName = ChfName.Mid(8);
		}
		else if (ChfName.StartsWith(TEXT("SKM_Pet_"), ESearchCase::IgnoreCase))
		{
			ChfName = ChfName.Mid(8);
		}
		else if (ChfName.StartsWith(TEXT("SKM_"), ESearchCase::IgnoreCase))
		{
			ChfName = ChfName.Mid(4);
		}

		SkeletonStem = Net->GetCrowSkeletonStemByChf(ChfName);
		if (SkeletonStem.IsEmpty() && ChfName.StartsWith(TEXT("s_"), ESearchCase::IgnoreCase))
		{
			SkeletonStem = Net->GetCrowSkeletonStemByChf(ChfName.Mid(2));
		}
	return SkeletonStem.IsEmpty() ? ChfName : SkeletonStem;
}

bool FRanNpcAnimHelper::IsStaticPropCrowEntry(
	const FString& ChfStem,
	const FString& AssetName,
	const FString& SkeletonStem)
{
	FString Stem = ChfStem.TrimStartAndEnd().ToLower();
	if (Stem.StartsWith(TEXT("s_")))
	{
		Stem = Stem.Mid(2);
	}
	const FString RawLower = ChfStem.TrimStartAndEnd().ToLower();
	const FString SkelLower = SkeletonStem.TrimStartAndEnd().ToLower();
	const FString AssetLower = AssetName.TrimStartAndEnd().ToLower();

	if (SkelLower == TEXT("b_trap"))
	{
		return true;
	}

	static const TCHAR* StaticPropExact[] = {
		TEXT("emperium_crystal"), TEXT("gbox"), TEXT("gbox_02"), TEXT("gloveyard"),
		TEXT("goally_farm"), TEXT("ldg_box"), TEXT("millerworks_smith"), TEXT("mob_goldingot"),
		TEXT("mob_ng_02"), TEXT("mob_tf_01"), TEXT("muhantrap_blue"), TEXT("muhantrap_red"),
		TEXT("npc_accountmachine"), TEXT("npc_cart"), TEXT("npc_dice_machine"),
		TEXT("npc_flag_blue"), TEXT("npc_flag_red"), TEXT("npc_hangar"),
		TEXT("npc_mobiletruck"), TEXT("npc_post"), TEXT("object_break_stones"),
		TEXT("skill_skeleton"), TEXT("tombs"), TEXT("tradbur"), TEXT("trans"),
		TEXT("trap"), TEXT("trap_2"), TEXT("tree"), TEXT("tree_01"),
		TEXT("tree_mob2008"), TEXT("trickboom"), TEXT("trickrboom"), TEXT("trickvisibleboom")
	};
	for (const TCHAR* Exact : StaticPropExact)
	{
		if (Stem == Exact || RawLower == Exact)
		{
			return true;
		}
	}

	static const TCHAR* StaticPropPrefixes[] = {
		TEXT("object_"), TEXT("prop_"), TEXT("etc_"), TEXT("gate_"),
		TEXT("door_"), TEXT("get_"), TEXT("event_photo_"),
		TEXT("muhantrap_"), TEXT("npc_flag_"), TEXT("trick")
	};
	for (const TCHAR* Prefix : StaticPropPrefixes)
	{
		if (Stem.StartsWith(Prefix) || RawLower.StartsWith(Prefix))
		{
			return true;
		}
	}

	static const TCHAR* StaticPropTokens[] = {
		TEXT("s_trap"), TEXT("mobiletruck"), TEXT("dice_machine"),
		TEXT("accountmachine"), TEXT("emperium_crystal"), TEXT("_cart"), TEXT("flag_")
	};
	for (const TCHAR* Tok : StaticPropTokens)
	{
		if (RawLower.Contains(Tok) || Stem.Contains(Tok) || AssetLower.Contains(Tok))
		{
			return true;
		}
	}

	return false;
}

UAnimSequence* FRanNpcAnimHelper::LoadEntityClipFromRegistry(
	URanNetBridgeSubsystem* Net,
	USkeletalMesh* SkelMeshAsset,
	const FString& SkeletonStem,
	const TCHAR* Clip,
	bool bRequireExactSkeleton)
{
	if (!Net || !SkelMeshAsset || SkeletonStem.IsEmpty() || !Clip)
	{
		return nullptr;
	}

	const FString ClipStr(Clip);
	int32 MainType = 1;
	int32 FallbackMainType = -1;
	int32 SubType = 0;

	if (ClipStr.Equals(TEXT("Idle"), ESearchCase::IgnoreCase) || ClipStr.Equals(TEXT("Talk"), ESearchCase::IgnoreCase))
	{
		MainType = 1;
		FallbackMainType = 0;
	}
	else if (ClipStr.Equals(TEXT("Walk"), ESearchCase::IgnoreCase) || ClipStr.Equals(TEXT("Run"), ESearchCase::IgnoreCase))
	{
		MainType = 3;
		FallbackMainType = 2;
	}
	else if (ClipStr.StartsWith(TEXT("Attack"), ESearchCase::IgnoreCase))
	{
		MainType = 4;
		if (ClipStr.Len() > 6 && FChar::IsDigit(ClipStr[6]))
		{
			SubType = FMath::Max(0, FCString::Atoi(*ClipStr.Mid(6)) - 1);
		}
	}
	else if (ClipStr.StartsWith(TEXT("Skill"), ESearchCase::IgnoreCase))
	{
		MainType = 5;
		FallbackMainType = 9;
		if (ClipStr.Len() > 5 && FChar::IsDigit(ClipStr[5]))
		{
			SubType = FMath::Max(0, FCString::Atoi(*ClipStr.Mid(5)) - 1);
		}
	}
	else if (ClipStr.Equals(TEXT("Die"), ESearchCase::IgnoreCase))
	{
		MainType = 7;
		FallbackMainType = 6;
	}

	auto TryResolvePath = [&](int32 InMain, int32 InSub) -> UAnimSequence*
	{
		const FString AssetPath = Net->ResolveAnimClipAssetPath(SkeletonStem, InMain, InSub);
		if (AssetPath.IsEmpty())
		{
			return nullptr;
		}
		UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *AssetPath);
		if (!Seq || !Seq->GetSkeleton() || !SkelMeshAsset->GetSkeleton())
		{
			return nullptr;
		}
		if (Seq->GetSkeleton() == SkelMeshAsset->GetSkeleton()
			|| (!bRequireExactSkeleton && Seq->GetSkeleton()->IsCompatibleMesh(SkelMeshAsset)))
		{
			return Seq;
		}
		return nullptr;
	};

	if (UAnimSequence* Seq = TryResolvePath(MainType, SubType))
	{
		return Seq;
	}
	if (SubType != 0)
	{
		if (UAnimSequence* Seq = TryResolvePath(MainType, 0))
		{
			return Seq;
		}
	}
	if (FallbackMainType >= 0)
	{
		if (UAnimSequence* Seq = TryResolvePath(FallbackMainType, SubType))
		{
			return Seq;
		}
		if (SubType != 0)
		{
			if (UAnimSequence* Seq = TryResolvePath(FallbackMainType, 0))
			{
				return Seq;
			}
		}
	}
	return nullptr;
}

bool FRanNpcAnimHelper::PlayEntityClip(
	USkeletalMeshComponent* SkelMesh,
	const TCHAR* Clip,
	bool bLoop,
	float PlayRate,
	float MeshScale)
{
	if (!SkelMesh || !Clip)
	{
		return false;
	}
	USkeletalMesh* SM = SkelMesh->GetSkeletalMeshAsset();
	if (!SM)
	{
		return false;
	}

	AActor* OwnerActor = SkelMesh->GetOwner();
	ARanPlayerController* PC = nullptr;
	URanNetBridgeSubsystem* Net = nullptr;
	if (UWorld* World = SkelMesh->GetWorld())
	{
		PC = Cast<ARanPlayerController>(World->GetFirstPlayerController());
		if (PC && PC->GetGameInstance())
		{
			Net = PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>();
		}
	}

	FString SkeletonStem;
	if (Net)
	{
		SkeletonStem = ResolveCrowSkeletonStemForMesh(Net, PC, OwnerActor, SM);
	}
	// v4.9.4: For SKM_CrowMxf_* where AnimClipRegistry.tsv provides a SkeletonStem, prefer verified
	// AnimClipRegistry.tsv clip (requiring exact Seq->GetSkeleton() == SM->GetSkeleton()) BEFORE local
	// SKM_CrowMxf_* clips, unless the registry clip has near-identity T-pose UpperArms while local clip is posed.
	// Keep existing non-CrowMxf local-clip-first rule intact so Little Vulgarian / b_mob_chain stays zero T-pose!
	UAnimSequence* Seq = nullptr;
	if (SM->GetName().StartsWith(TEXT("SKM_CrowMxf_"), ESearchCase::IgnoreCase))
	{
		UAnimSequence* RegSeq = (Net && !SkeletonStem.IsEmpty())
			? LoadEntityClipFromRegistry(Net, SM, SkeletonStem, Clip, true)
			: nullptr;
		UAnimSequence* LocSeq = LoadEntityClip(SM, Clip);
		if (RegSeq && LocSeq && HasNearIdentityUpperArmsOnMesh(SkelMesh, RegSeq) && !HasNearIdentityUpperArmsOnMesh(SkelMesh, LocSeq))
		{
			Seq = LocSeq;
		}
		else
		{
			Seq = RegSeq ? RegSeq : LocSeq;
		}
	}
	else
	{
		Seq = LoadEntityClip(SM, Clip);
		if (!Seq && Net && !SkeletonStem.IsEmpty())
		{
			Seq = LoadEntityClipFromRegistry(Net, SM, SkeletonStem, Clip, false);
		}
	}
	if (!Seq)
	{
		return false;
	}

	SkelMesh->PlayAnimation(Seq, bLoop);
	SkelMesh->SetPlayRate(PlayRate);

	const FString ClipStr(Clip);
	const bool bFixOrientation = !ClipStr.Equals(TEXT("Die"), ESearchCase::IgnoreCase);
	NormalizeRiggedComponent(SkelMesh, MeshScale, bFixOrientation);

	if (OwnerActor)
	{
		if (bLoop)
		{
			FRanVfxAudioManager::StopLoopingAnimAudioForActor(OwnerActor);
		}
		else
		{
			int32 MainType = 0;
			if (ClipStr.StartsWith(TEXT("Attack"), ESearchCase::IgnoreCase))
			{
				MainType = 4;
			}
			else if (ClipStr.StartsWith(TEXT("Skill"), ESearchCase::IgnoreCase))
			{
				MainType = 5;
			}
			else if (ClipStr.Equals(TEXT("Die"), ESearchCase::IgnoreCase))
			{
				MainType = 7;
			}

			if (MainType > 0 && PC && !SkeletonStem.IsEmpty())
			{
				FRanVfxAudioManager::ScheduleAnimCfgEvents(
					PC,
					OwnerActor,
					Seq,
					SkeletonStem,
					MainType,
					0,
					OwnerActor->GetActorLocation(),
					PlayRate);
			}
		}
	}

	return true;
}

bool FRanNpcAnimHelper::NormalizeStaticCrowComponent(UStaticMeshComponent* StaticComp, const FString& AssetName, float MeshScale)
{
	if (!StaticComp || !StaticComp->GetStaticMesh())
	{
		return false;
	}

	UStaticMesh* Mesh = StaticComp->GetStaticMesh();
	const FBox LocalBox = Mesh->GetBoundingBox();
	const FVector Size = LocalBox.GetSize();

	FRotator EffectiveRot(0.0f, -90.0f, 0.0f);
	float EffectiveScale = FMath::Max(MeshScale, 0.1f) * 0.54f;

	// Special marker SM_Crow_trans: keep unobtrusive ~140cm footprint centered on ground
	if (AssetName.Contains(TEXT("trans"), ESearchCase::IgnoreCase))
	{
		const float MaxXY = FMath::Max(Size.X, Size.Y);
		if (MaxXY > 300.0f)
		{
			EffectiveScale = 140.0f / MaxXY;
		}
		StaticComp->SetRelativeRotation(EffectiveRot);
		StaticComp->SetRelativeScale3D(FVector(EffectiveScale));
		const float ScaledMinZ = LocalBox.Min.Z * EffectiveScale;
		StaticComp->SetRelativeLocation(FVector(0.0f, 0.0f, ActorFloorZ - ScaledMinZ));
		return true;
	}

	// Explicitly exclude non-humanoid vehicles/tables/props from uprightness pitch/roll heuristics
	if (!IsNonHumanoidCrowAsset(AssetName))
	{
		// If static humanoid mesh is lying flat (Z extent < 55% of X or Y extent), pitch/roll upright
		if (Size.Z < Size.X * 0.55f && Size.X >= Size.Y)
		{
			// Lying along X -> pitch +90 around Y before yaw
			EffectiveRot = (FRotator(0.0f, -90.0f, 0.0f).Quaternion() * FRotator(90.0f, 0.0f, 0.0f).Quaternion()).Rotator();
		}
		else if (Size.Z < Size.Y * 0.55f && Size.Y > Size.X)
		{
			EffectiveRot = (FRotator(0.0f, -90.0f, 0.0f).Quaternion() * FRotator(0.0f, 0.0f, 90.0f).Quaternion()).Rotator();
		}

		// Measure rotated height & clamp oversized humanoids to ~96cm UE scale
		const FBox RotBox = LocalBox.TransformBy(FTransform(EffectiveRot, FVector::ZeroVector, FVector(EffectiveScale)));
		const float HeightUE = RotBox.GetSize().Z;
		const float TargetHeightUE = 96.0f * FMath::Max(MeshScale, 0.1f);
		if (HeightUE > 135.0f * FMath::Max(MeshScale, 0.1f) || (HeightUE > 1.0f && HeightUE < 45.0f * FMath::Max(MeshScale, 0.1f)))
		{
			EffectiveScale *= FMath::Clamp(TargetHeightUE / HeightUE, 0.04f, 4.0f);
		}
	}

	const FBox FinalBox = LocalBox.TransformBy(FTransform(EffectiveRot, FVector::ZeroVector, FVector(EffectiveScale)));
	const float RelZ = FMath::Clamp(ActorFloorZ - FinalBox.Min.Z, -450.0f, 250.0f);

	StaticComp->SetRelativeRotation(EffectiveRot);
	StaticComp->SetRelativeScale3D(FVector(EffectiveScale));
	StaticComp->SetRelativeLocation(FVector(0.0f, 0.0f, RelZ));
	return true;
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
	SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, ActorFloorZ));
	{
		bool bEnableShadows = true;
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ShadowQuality")))
		{
			bEnableShadows = (CVar->GetInt() >= 1);
		}
		FRanCharacterAppearance::ApplyContactAndCapsuleShadows(SkelMesh, bEnableShadows, bEnableShadows, 0.25f);
	}

	UAnimSequence* RigIdle = nullptr;
	if (RiggedMesh->GetName().StartsWith(TEXT("SKM_CrowMxf_"), ESearchCase::IgnoreCase))
	{
		FString SkelStem = Net ? Net->GetCrowSkeletonStem(NativeMainID, NativeSubID) : FString();
		if (SkelStem.IsEmpty() && Net)
		{
			SkelStem = ResolveCrowSkeletonStemForMesh(Net, nullptr, OwnerActor, RiggedMesh);
		}
		UAnimSequence* RegIdle = (Net && !SkelStem.IsEmpty())
			? LoadEntityClipFromRegistry(Net, RiggedMesh, SkelStem, TEXT("Idle"), true)
			: nullptr;
		UAnimSequence* LocIdle = LoadEntityClip(RiggedMesh, TEXT("Idle"));
		if (!LocIdle)
		{
			LocIdle = LoadRigClip(Rig.RootFolder, Rig.MeshName, TEXT("Idle"));
		}
		if (RegIdle && LocIdle && HasNearIdentityUpperArmsOnMesh(SkelMesh, RegIdle) && !HasNearIdentityUpperArmsOnMesh(SkelMesh, LocIdle))
		{
			RigIdle = LocIdle;
		}
		else
		{
			RigIdle = RegIdle ? RegIdle : LocIdle;
		}
	}
	else
	{
		RigIdle = LoadEntityClip(RiggedMesh, TEXT("Idle"));
		if (!RigIdle)
		{
			RigIdle = LoadRigClip(Rig.RootFolder, Rig.MeshName, TEXT("Idle"));
		}
		if (!RigIdle && Net)
		{
			const FString SkelStem = Net->GetCrowSkeletonStem(NativeMainID, NativeSubID);
			if (!SkelStem.IsEmpty())
			{
				RigIdle = LoadEntityClipFromRegistry(Net, RiggedMesh, SkelStem, TEXT("Idle"), false);
			}
		}
	}
	if (RigIdle)
	{
		SkelMesh->PlayAnimation(RigIdle, true);
		SkelMesh->SetPlayRate(1.0f);
		NormalizeRiggedComponent(SkelMesh, MeshScale, true);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[RanRig] Rigged mesh %s has no Idle clip"), *Rig.MeshName);
		NormalizeRiggedComponent(SkelMesh, MeshScale, true);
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
			const float MeshScale = Npc->bIsBoss ? 1.28f : 1.0f;
			if (PlayEntityClip(Skel, TEXT("Talk"), true, 1.0f, MeshScale))
			{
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
				const float MeshScale = Npc->bIsBoss ? 1.28f : 1.0f;
				PlayEntityClip(Skel, TEXT("Idle"), true, 1.0f, MeshScale);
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

void FRanNpcAnimHelper::AuditCrowRigCoverageDetailed(
	URanNetBridgeSubsystem* Net,
	int32& OutTotal,
	int32& OutRigged,
	int32& OutStaticProp,
	int32& OutMissingSlim,
	int32& OutIdleResolved,
	FString& OutSummary)
{
	OutTotal = 0;
	OutRigged = 0;
	OutStaticProp = 0;
	OutMissingSlim = 0;
	OutIdleResolved = 0;

	if (!Net)
	{
		OutSummary = TEXT("CrowAudit Total=0 Rigged=0 StaticProp=0 MissingSlim=0 (NoSubsystem)");
		return;
	}

	TMap<FString, bool> PathIdleCache;
	auto CheckIdleResolved = [&](const FString& RigPath, const FString& SkeletonStem) -> bool
	{
		if (RigPath.IsEmpty())
		{
			return false;
		}
		if (const bool* CachedOk = PathIdleCache.Find(RigPath))
		{
			return *CachedOk;
		}
		bool bIdleOk = false;
		if (USkeletalMesh* SkelAsset = LoadObject<USkeletalMesh>(nullptr, *RigPath))
		{
			if (!SkeletonStem.IsEmpty())
			{
				bIdleOk = (LoadEntityClipFromRegistry(Net, SkelAsset, SkeletonStem, TEXT("Idle")) != nullptr);
			}
			if (!bIdleOk)
			{
				bIdleOk = (LoadEntityClip(SkelAsset, TEXT("Idle")) != nullptr);
			}
		}
		PathIdleCache.Add(RigPath, bIdleOk);
		return bIdleOk;
	};

	const FString CrowTsvPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("RanData"), TEXT("CrowChfMap.tsv"));
	TArray<FString> Lines;
	if (FFileHelper::LoadFileToStringArray(Lines, *CrowTsvPath) && Lines.Num() > 1)
	{
		for (int32 LineIdx = 1; LineIdx < Lines.Num(); ++LineIdx)
		{
			const FString& Line = Lines[LineIdx];
			if (Line.TrimStartAndEnd().IsEmpty())
			{
				continue;
			}
			TArray<FString> Cols;
			Line.ParseIntoArray(Cols, TEXT("\t"), false);
			if (Cols.Num() < 2)
			{
				continue;
			}

			++OutTotal;
			const FString ChfStem = Cols.IsValidIndex(1) ? Cols[1].TrimStartAndEnd() : FString();
			const FString AssetName = Cols.IsValidIndex(2) ? Cols[2].TrimStartAndEnd() : FString();
			FString RigPath = Cols.IsValidIndex(3) ? Cols[3].TrimStartAndEnd() : FString();
			const FString SkeletonStem = Cols.IsValidIndex(4) ? Cols[4].TrimStartAndEnd() : FString();

			if (RigPath.IsEmpty() && !AssetName.IsEmpty())
			{
				RigPath = FRanCharacterAppearance::ResolveHeroBossRigMeshPath(AssetName);
			}

			if (!RigPath.IsEmpty())
			{
				++OutRigged;
				if (CheckIdleResolved(RigPath, SkeletonStem))
				{
					++OutIdleResolved;
				}
			}
			else if (IsStaticPropCrowEntry(ChfStem, AssetName, SkeletonStem))
			{
				++OutStaticProp;
			}
			else
			{
				++OutMissingSlim;
			}
		}
	}
	else
	{
		for (int32 M = 0; M <= 255; ++M)
		{
			for (int32 S = 0; S <= 127; ++S)
			{
				const FString ChfAsset = Net->GetCrowChfAsset(M, S);
				const FString RigPath = Net->GetCrowRigAssetPath(M, S);
				if (ChfAsset.IsEmpty() && RigPath.IsEmpty())
				{
					continue;
				}
				++OutTotal;
				const FString SkelStem = Net->GetCrowSkeletonStem(M, S);
				if (!RigPath.IsEmpty())
				{
					++OutRigged;
					if (CheckIdleResolved(RigPath, SkelStem))
					{
						++OutIdleResolved;
					}
				}
				else if (IsStaticPropCrowEntry(ChfAsset, ChfAsset, SkelStem))
				{
					++OutStaticProp;
				}
				else
				{
					++OutMissingSlim;
				}
			}
		}
	}

	OutSummary = FString::Printf(
		TEXT("CrowAudit Total=%d Rigged=%d StaticProp=%d MissingSlim=%d UniqueMeshes=%d IdleResolved=%d/%d"),
		OutTotal,
		OutRigged,
		OutStaticProp,
		OutMissingSlim,
		PathIdleCache.Num(),
		OutIdleResolved,
		OutRigged);
}

void FRanNpcAnimHelper::AuditCrowRigCoverage(
	URanNetBridgeSubsystem* Net,
	int32& OutTotalMapped,
	int32& OutIdleResolved,
	FString& OutSummary)
{
	int32 Total = 0;
	int32 StaticProp = 0;
	int32 MissingSlim = 0;
	AuditCrowRigCoverageDetailed(Net, Total, OutTotalMapped, StaticProp, MissingSlim, OutIdleResolved, OutSummary);
}

void FRanNpcAnimHelper::Reset()
{
	ActiveTalkingNpcGlobID = 0;
}
