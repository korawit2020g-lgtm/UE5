#include "RanNpcAnimHelper.h"
#include "RanCharacterAppearance.h"
#include "RanGameMode.h"
#include "RanNetBridgeSubsystem.h"
#include "RanVfxAudioManager.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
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
	UAnimSequence* Seq = LoadEntityClip(SM, Clip);
	if (!Seq)
	{
		return false;
	}

	SkelMesh->PlayAnimation(Seq, bLoop);
	SkelMesh->SetPlayRate(PlayRate);

	const FString ClipStr(Clip);
	const bool bFixOrientation = !ClipStr.Equals(TEXT("Die"), ESearchCase::IgnoreCase);
	NormalizeRiggedComponent(SkelMesh, MeshScale, bFixOrientation);

	if (AActor* OwnerActor = SkelMesh->GetOwner())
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

			if (MainType > 0)
			{
				if (UWorld* World = SkelMesh->GetWorld())
				{
					if (ARanPlayerController* PC = Cast<ARanPlayerController>(World->GetFirstPlayerController()))
					{
						if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							FString SkeletonStem;
							for (const auto& Pair : PC->SpawnedCrows)
							{
								if (Pair.Value.Actor.Get() == OwnerActor)
								{
									SkeletonStem = Net->GetCrowSkeletonStem(Pair.Value.NativeMainID, Pair.Value.NativeSubID);
									break;
								}
							}
							if (SkeletonStem.IsEmpty())
							{
								FString ChfName = SM->GetName();
								if (ChfName.StartsWith(TEXT("SKM_CrowMxf_"), ESearchCase::IgnoreCase))
								{
									ChfName = ChfName.Mid(12);
								}
								else if (ChfName.StartsWith(TEXT("SKM_"), ESearchCase::IgnoreCase))
								{
									ChfName = ChfName.Mid(4);
								}
								SkeletonStem = Net->GetCrowSkeletonStemByChf(ChfName);
								if (SkeletonStem.IsEmpty())
								{
									SkeletonStem = ChfName;
								}
							}
							if (!SkeletonStem.IsEmpty())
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
				}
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

	UAnimSequence* RigIdle = LoadEntityClip(RiggedMesh, TEXT("Idle"));
	if (!RigIdle)
	{
		RigIdle = LoadRigClip(Rig.RootFolder, Rig.MeshName, TEXT("Idle"));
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

void FRanNpcAnimHelper::AuditCrowRigCoverage(
	URanNetBridgeSubsystem* Net,
	int32& OutTotalMapped,
	int32& OutIdleResolved,
	FString& OutSummary)
{
	OutTotalMapped = 0;
	OutIdleResolved = 0;
	if (!Net)
	{
		OutSummary = TEXT("CrowRigMapped=0 IdleResolved=0 (NoSubsystem)");
		return;
	}

	TMap<FString, bool> PathIdleCache;
	for (int32 M = 0; M <= 255; ++M)
	{
		for (int32 S = 0; S <= 127; ++S)
		{
			const FString RigPath = Net->GetCrowRigAssetPath(M, S);
			if (RigPath.IsEmpty())
			{
				continue;
			}
			++OutTotalMapped;

			if (const bool* CachedOk = PathIdleCache.Find(RigPath))
			{
				if (*CachedOk) ++OutIdleResolved;
				continue;
			}

			bool bIdleOk = false;
			if (USkeletalMesh* SkelAsset = LoadObject<USkeletalMesh>(nullptr, *RigPath))
			{
				bIdleOk = (LoadEntityClip(SkelAsset, TEXT("Idle")) != nullptr);
			}
			PathIdleCache.Add(RigPath, bIdleOk);
			if (bIdleOk) ++OutIdleResolved;
		}
	}

	OutSummary = FString::Printf(
		TEXT("CrowRigMapped=%d UniqueMeshes=%d IdleResolved=%d/%d"),
		OutTotalMapped,
		PathIdleCache.Num(),
		OutIdleResolved,
		OutTotalMapped);
}

void FRanNpcAnimHelper::Reset()
{
	ActiveTalkingNpcGlobID = 0;
}
