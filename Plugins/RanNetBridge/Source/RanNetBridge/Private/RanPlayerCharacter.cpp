#include "RanPlayerCharacter.h"
#include "RanCharacterAppearance.h"
#include "RanClubEmblemManager.h"
#include "RanGameMode.h"
#include "RanNetBridgeSubsystem.h"
#include "RanNpcAnimHelper.h"
#include "RanRemotePlayerManager.h"
#include "RanProceduralTextures.h"
#include "RanStyle3VisualsManager.h"
#include "RanVfxAudioManager.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "EngineUtils.h"
#include "Components/WidgetComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#include "Misc/Paths.h"

namespace
{
	bool ResolveAttBoneForSlot(
		const URanNetBridgeSubsystem* Net,
		int32 SlotA,
		int32 SlotB,
		const FString& LookupToken,
		FRanAttBoneDef& OutDef)
	{
		if (!Net)
		{
			return false;
		}
		if (!LookupToken.IsEmpty() && Net->ResolveAttBoneAsset(LookupToken, OutDef))
		{
			return true;
		}
		auto TryPutOnSlot = [Net, &OutDef](int32 SlotIdx) -> bool
		{
			if (SlotIdx < 0)
			{
				return false;
			}
			FRanPutOnItemInfo Eq;
			if (!Net->GetEquippedPutOnItem(SlotIdx, Eq) || !Eq.IsValid())
			{
				return false;
			}
			const int32 EffM = (Eq.DisguiseMainID >= 0 && Eq.DisguiseSubID >= 0) ? Eq.DisguiseMainID : Eq.MainID;
			const int32 EffS = (Eq.DisguiseMainID >= 0 && Eq.DisguiseSubID >= 0) ? Eq.DisguiseSubID : Eq.SubID;
			const FString CpsFile = Net->GetItemCpsFileName(EffM, EffS);
			if (!CpsFile.IsEmpty() && Net->ResolveAttBoneAsset(CpsFile, OutDef))
			{
				return true;
			}
			const FString AssetName = Net->GetItemCpsAsset(EffM, EffS);
			if (!AssetName.IsEmpty() && Net->ResolveAttBoneAsset(AssetName, OutDef))
			{
				return true;
			}
			return false;
		};
		return TryPutOnSlot(SlotA) || TryPutOnSlot(SlotB);
	}

	bool IsBowWeaponTokenOrArchetype(int32 Archetype, const FString& TokenOrPath)
	{
		if (Archetype == 2)
		{
			return true;
		}
		const FString Lo = TokenOrPath.ToLower();
		if (Lo.IsEmpty())
		{
			return false;
		}
		if (Lo.Contains(TEXT("gun")) || Lo.Contains(TEXT("glv")) || Lo.Contains(TEXT("brawler"))
			|| Lo.Contains(TEXT("fist")) || Lo.Contains(TEXT("sword")) || Lo.Contains(TEXT("scythe"))
			|| Lo.Contains(TEXT("dagger")) || Lo.Contains(TEXT("staff")) || Lo.Contains(TEXT("spear")))
		{
			return false;
		}
		return Lo.Contains(TEXT("bdn")) || Lo.Contains(TEXT("_bow")) || Lo.Contains(TEXT("bow_")) || Lo.Contains(TEXT("whal"));
	}

	FName ResolveBowAttachSocket(const USkeletalMeshComponent* SkelMesh, const FName& FallbackHandSocket)
	{
		if (SkelMesh)
		{
			const FName WhalSock = FRanCharacterAppearance::ResolveAttachBoneName(SkelMesh, TEXT("whal"));
			if (WhalSock != NAME_None)
			{
				return WhalSock;
			}
		}
		return FallbackHandSocket;
	}

	void ResetSkelWeaponSlotToLeaderPose(USkeletalMeshComponent* BaseMesh, USkeletalMeshComponent* WeaponSkelComp, USkeletalMesh* NewMesh, bool bVisible)
	{
		if (!BaseMesh || !WeaponSkelComp)
		{
			return;
		}
		WeaponSkelComp->AttachToComponent(BaseMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, NAME_None);
		WeaponSkelComp->SetUsingAbsoluteScale(false);
		WeaponSkelComp->SetRelativeLocation(FVector::ZeroVector);
		WeaponSkelComp->SetRelativeRotation(FRotator::ZeroRotator);
		WeaponSkelComp->SetRelativeScale3D(FVector::OneVector);
		WeaponSkelComp->EmptyOverrideMaterials();
		WeaponSkelComp->SetSkeletalMesh(NewMesh);
		WeaponSkelComp->SetLeaderPoseComponent(BaseMesh);
		WeaponSkelComp->SetVisibility(bVisible, true);
	}

	void AttachBowSkelMeshToHandOrWhal(USkeletalMeshComponent* BaseMesh, USkeletalMeshComponent* BowSkelComp, USkeletalMesh* BowSkel, bool bFemale, bool bVisible)
	{
		if (!BaseMesh || !BowSkelComp || !BowSkel)
		{
			return;
		}

		const FReferenceSkeleton& RefSkel = BowSkel->GetRefSkeleton();
		int32 HandBoneIdx = RefSkel.FindBoneIndex(TEXT("Bip01_L_Hand"));
		if (HandBoneIdx == INDEX_NONE)
		{
			HandBoneIdx = RefSkel.FindBoneIndex(TEXT("Bip01 L Hand"));
		}
		if (HandBoneIdx == INDEX_NONE)
		{
			ResetSkelWeaponSlotToLeaderPose(BaseMesh, BowSkelComp, BowSkel, bVisible);
			return;
		}

		// Accumulate Bip01_L_Hand RefPose component-space transform inside the .cps SkeletalMesh
		const TArray<FTransform>& RefPoses = RefSkel.GetRefBonePose();
		FTransform T_HandRef = RefPoses[HandBoneIdx];
		int32 WalkIdx = RefSkel.GetParentIndex(HandBoneIdx);
		int32 Guard = 0;
		while (WalkIdx != INDEX_NONE && Guard++ < 64)
		{
			T_HandRef = T_HandRef * RefPoses[WalkIdx];
			WalkIdx = RefSkel.GetParentIndex(WalkIdx);
		}

		const FName WhalSock = FRanCharacterAppearance::ResolveAttachBoneName(BaseMesh, TEXT("whal"));
		const bool bHasWhalSocket = (WhalSock != NAME_None);
		const FName TargetSocket = bHasWhalSocket ? WhalSock : FName(TEXT("Bip01_L_Hand"));

		// Exact 1:1 PC calibration from b_w/b_m + s_w_whal/s_m_whal + a_w_10_stay/a_m_10_stay:
		// CPS bows were baked with s_w_whal horizontal fwm (+Z_dx) on Bip01_L_Hand; rotate around grip to upright PC whal pose!
		const FRotator FixRot = bHasWhalSocket
			? (bFemale ? FRotator(-0.978f, -175.328f, -0.331f) : FRotator(-1.489f, 175.688f, -0.114f))
			: (bFemale ? FRotator(-0.071f, 0.086f, 95.132f)    : FRotator(7.365f, -16.923f, 89.438f));

		BowSkelComp->SetLeaderPoseComponent(nullptr);
		BowSkelComp->EmptyOverrideMaterials();
		BowSkelComp->SetSkeletalMesh(BowSkel);
		BowSkelComp->AttachToComponent(BaseMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TargetSocket);
		BowSkelComp->SetUsingAbsoluteScale(true);

		const FVector S_sock = BaseMesh->GetSocketTransform(TargetSocket, RTS_Component).GetScale3D();
		const FVector SafeSockScale(
			FMath::Abs(S_sock.X) > 1e-4 ? S_sock.X : 1.0,
			FMath::Abs(S_sock.Y) > 1e-4 ? S_sock.Y : 1.0,
			FMath::Abs(S_sock.Z) > 1e-4 ? S_sock.Z : 1.0);

		const FQuat ChildRelQuat = FQuat(FixRot) * T_HandRef.GetRotation().Inverse();
		const FVector HandGripPivotLocal = ChildRelQuat.RotateVector(T_HandRef.GetLocation());
		const FVector ChildRelLoc(
			-HandGripPivotLocal.X / SafeSockScale.X,
			-HandGripPivotLocal.Y / SafeSockScale.Y,
			-HandGripPivotLocal.Z / SafeSockScale.Z);

		BowSkelComp->SetRelativeLocation(ChildRelLoc);
		BowSkelComp->SetRelativeRotation(ChildRelQuat.Rotator());
		BowSkelComp->SetWorldScale3D(BaseMesh->GetComponentScale());
		BowSkelComp->SetVisibility(bVisible, true);
	}

	void ApplyAttBoneToAttachedMesh(
		USkeletalMeshComponent* SkelMesh,
		UStaticMeshComponent* Comp,
		const FName& DefaultSocket,
		const FVector& DefaultRelLoc,
		const FRotator& DefaultRelRot,
		float DefaultWorldScale,
		const FRanAttBoneDef& AttDef,
		bool bIsFemale = false)
	{
		if (!SkelMesh || !Comp)
		{
			return;
		}
		FName TargetSocket = DefaultSocket;
		bool bWhalFallbackToLHand = false;
		if (!AttDef.AttachBone.IsEmpty())
		{
			const FName CustomSocket = FRanCharacterAppearance::ResolveAttachBoneName(SkelMesh, AttDef.AttachBone);
			if (CustomSocket != NAME_None)
			{
				TargetSocket = CustomSocket;
			}
			else if (AttDef.AttachBone.Equals(TEXT("whal"), ESearchCase::IgnoreCase))
			{
				const FName LHandSock = FRanCharacterAppearance::ResolveAttachBoneName(SkelMesh, TEXT("Bip01_L_Hand"));
				TargetSocket = (LHandSock != NAME_None) ? LHandSock : DefaultSocket;
				bWhalFallbackToLHand = true;
			}
		}
		Comp->AttachToComponent(SkelMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TargetSocket);
		Comp->SetUsingAbsoluteScale(true);

		double SockScale = 1.0;
		if (TargetSocket != NAME_None && SkelMesh->DoesSocketExist(TargetSocket))
		{
			const FVector S = SkelMesh->GetSocketTransform(TargetSocket, RTS_World).GetScale3D();
			if (S.X > 0.002)
			{
				SockScale = S.X;
			}
		}

		const float AttScale = (AttDef.Scale > 0.01f && AttDef.Scale <= 20.0f) ? AttDef.Scale : 1.0f;
		const FVector ScaledOffset = AttDef.Offset.IsNearlyZero() ? FVector::ZeroVector : (AttDef.Offset / SockScale);
		// v4.9.2: For explicit ABL entries (including composed dummy-bone weapon grips), ALWAYS honor AttDef.Offset & AttDef.Rot even if (0,0,0)!
		const bool bIsAbl = AttDef.Type.Equals(TEXT("ABL"), ESearchCase::IgnoreCase) && !AttDef.AttachBone.IsEmpty();
		const bool bHasExplicitAtt = bIsAbl || !AttDef.Offset.IsNearlyZero() || !AttDef.Rot.IsNearlyZero();
		FRotator FinalRot = bHasExplicitAtt ? AttDef.Rot : DefaultRelRot;
		if (bWhalFallbackToLHand)
		{
			const FRotator WhalToLHandRot = bIsFemale
				? FRotator(-4.487f, -178.494f, -95.478f)
				: FRotator(-3.063f, 164.598f, -89.746f);
			FinalRot = (FQuat(WhalToLHandRot) * FQuat(FinalRot)).Rotator();
		}
		Comp->SetRelativeLocation(bHasExplicitAtt ? ScaledOffset : DefaultRelLoc);
		Comp->SetRelativeRotation(FinalRot);
		Comp->SetWorldScale3D(FVector(DefaultWorldScale * AttScale));
	}

	UAnimSequence* LoadAnimClipFromRegistry(
		const URanNetBridgeSubsystem* Net,
		const FString& SkelStem,
		int32 MainType,
		int32 SubType,
		const FString& FallbackCfgStem = FString())
	{
		if (!Net || SkelStem.IsEmpty())
		{
			return nullptr;
		}
		const FString ClipPath = Net->ResolveAnimClipAssetPath(SkelStem, MainType, SubType, FallbackCfgStem);
		return !ClipPath.IsEmpty() ? LoadObject<UAnimSequence>(nullptr, *ClipPath) : nullptr;
	}

	FString InferVehicleOrPetSkelStem(const FString& AssetOrObjPath, const FRanAttBoneDef* AttDef, bool bIsPet)
	{
		if (AttDef && !AttDef->SkeletonStem.IsEmpty())
		{
			return AttDef->SkeletonStem;
		}
		FString Stem = FPaths::GetBaseFilename(AssetOrObjPath).TrimStartAndEnd().ToLower();
		if (Stem.IsEmpty())
		{
			return FString();
		}
		if (bIsPet && Stem.StartsWith(TEXT("skm_pet_")))
		{
			Stem.RightChopInline(8);
		}
		else if (!bIsPet && Stem.StartsWith(TEXT("skm_vehicle_")))
		{
			Stem.RightChopInline(12);
		}
		else if (!bIsPet && Stem.StartsWith(TEXT("sm_vehicle_")))
		{
			Stem.RightChopInline(11);
		}
		return Stem;
	}
}

ARanPlayerCharacter::ARanPlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(22.0f, 52.0f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->RotationRate = FRotator(0.0f, 720.0f, 0.0f);
		MoveComp->MaxWalkSpeed = 520.0f;
		MoveComp->JumpZVelocity = 420.0f;
		MoveComp->AirControl = 0.35f;
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = TargetArmLen;
	CameraBoom->TargetOffset = FVector(0.0f, 0.0f, 34.0f);
	CameraBoom->ProbeSize = 14.0f;
	CameraBoom->bUsePawnControlRotation = false;
	CameraBoom->bInheritPitch = false;
	CameraBoom->bInheritYaw = false;
	CameraBoom->bInheritRoll = false;
	CameraBoom->bDoCollisionTest = true;
	CameraBoom->SetRelativeRotation(FRotator(CameraPitch, CameraYaw, 0.0f));

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	// Step 4: Unified Master Player SkeletalMesh + 21 Authentic Per-Weapon .bin Animations (Brawler/Sword/Bow/Staff/Gun)
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> SkelMeshFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_Master.SKM_RanPlayer_Master"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleAnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Idle.SKM_RanPlayer_MasterSword_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkAnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Walk.SKM_RanPlayer_MasterSword_Walk"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> RunAnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Run.SKM_RanPlayer_MasterSword_Run"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> HitAnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Hit.SKM_RanPlayer_MasterSword_Hit"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> AttackAnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Attack.SKM_RanPlayer_MasterSword_Attack"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Attack2AnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Attack2.SKM_RanPlayer_MasterSword_Attack2"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Attack3AnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Attack3.SKM_RanPlayer_MasterSword_Attack3"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> SkillAnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Skill.SKM_RanPlayer_MasterSword_Skill"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Skill2AnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Skill2.SKM_RanPlayer_MasterSword_Skill2"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Skill3AnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Skill3.SKM_RanPlayer_MasterSword_Skill3"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SwordMeshFinder(
		TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Sword.SM_RanWeapon_Sword"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BowMeshFinder(
		TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Bow.SM_RanWeapon_Bow"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GunMeshFinder(
		TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Gun.SM_RanWeapon_Gun"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> StaffMeshFinder(
		TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Staff.SM_RanWeapon_Staff"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GloveMeshFinder(
		TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Glove.SM_RanWeapon_Glove"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ScytheMeshFinder(
		TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Scythe.SM_RanWeapon_Scythe"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DaggerMeshFinder(
		TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Dagger.SM_RanWeapon_Dagger"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylFinder(
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	if (SwordMeshFinder.Succeeded()) WeaponMeshSword = SwordMeshFinder.Object;
	if (BowMeshFinder.Succeeded()) WeaponMeshBow = BowMeshFinder.Object;
	if (GunMeshFinder.Succeeded()) WeaponMeshGun = GunMeshFinder.Object;
	if (StaffMeshFinder.Succeeded()) WeaponMeshStaff = StaffMeshFinder.Object;
	if (GloveMeshFinder.Succeeded()) WeaponMeshGlove = GloveMeshFinder.Object;
	if (ScytheMeshFinder.Succeeded()) WeaponMeshScythe = ScytheMeshFinder.Object;
	if (DaggerMeshFinder.Succeeded()) WeaponMeshDagger = DaggerMeshFinder.Object;

	if (IdleAnimFinder.Succeeded()) IdleAnim = IdleAnimFinder.Object;
	if (WalkAnimFinder.Succeeded()) WalkAnim = WalkAnimFinder.Object;
	if (RunAnimFinder.Succeeded()) RunAnim = RunAnimFinder.Object;
	if (HitAnimFinder.Succeeded()) HitAnim = HitAnimFinder.Object;
	if (AttackAnimFinder.Succeeded()) AttackAnim = AttackAnimFinder.Object;
	if (Attack2AnimFinder.Succeeded()) Attack2Anim = Attack2AnimFinder.Object;
	if (Attack3AnimFinder.Succeeded()) Attack3Anim = Attack3AnimFinder.Object;
	if (SkillAnimFinder.Succeeded()) SkillAnim = SkillAnimFinder.Object;
	if (Skill2AnimFinder.Succeeded()) Skill2Anim = Skill2AnimFinder.Object;
	if (Skill3AnimFinder.Succeeded()) Skill3Anim = Skill3AnimFinder.Object;

	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		if (SkelMeshFinder.Succeeded())
		{
			SkelMesh->SetSkeletalMesh(SkelMeshFinder.Object);
		}
		SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f));
		SkelMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
		SkelMesh->SetRelativeScale3D(FVector(0.54f));
		SkelMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		SkelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SkelMesh->SetCastShadow(true);
	}

	// Ground Indicator Ring (replaced visually by Style #3 Magic Circle; keep base offset at capsule bottom instead of -94 underground)
	GroundRingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundRingMesh"));
	GroundRingMesh->SetupAttachment(RootComponent);
	GroundRingMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -50.5f));
	GroundRingMesh->SetRelativeScale3D(FVector(0.95f, 0.95f, 0.015f));
	GroundRingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GroundRingMesh->SetVisibility(false, true);
	if (CylFinder.Succeeded()) GroundRingMesh->SetStaticMesh(CylFinder.Object);

	// Real 3D RAN Greatsword attached directly to Bip01_R_Hand bone socket!
	EquippedWeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EquippedWeaponMesh"));
	if (GetMesh())
	{
		EquippedWeaponMesh->SetupAttachment(GetMesh(), TEXT("Bip01_R_Hand"));
	}
	else
	{
		EquippedWeaponMesh->SetupAttachment(RootComponent);
	}
	if (SwordMeshFinder.Succeeded())
	{
		EquippedWeaponMesh->SetStaticMesh(SwordMeshFinder.Object);
	}
	EquippedWeaponMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 0.0f));
	EquippedWeaponMesh->SetRelativeRotation(FRotator(78.0f, 0.0f, -15.0f));
	// Prevent inheriting glTF bone 100x scale -> keep exact 1:1 Client weapon proportion at 0.54x hero scale!
	EquippedWeaponMesh->SetUsingAbsoluteScale(true);
	EquippedWeaponMesh->SetWorldScale3D(FVector(0.46f));
	EquippedWeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EquippedWeaponMesh->SetCastShadow(true);
	EquippedWeaponMesh->SetVisibility(false, true);

	// Dual-wield Left-Hand Weapon attached to Bip01_L_Hand (Knuckles / Daggers / Dual-wield)
	EquippedWeaponMeshL = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EquippedWeaponMeshL"));
	if (GetMesh())
	{
		EquippedWeaponMeshL->SetupAttachment(GetMesh(), TEXT("Bip01_L_Hand"));
	}
	else
	{
		EquippedWeaponMeshL->SetupAttachment(RootComponent);
	}
	EquippedWeaponMeshL->SetRelativeLocation(FVector::ZeroVector);
	EquippedWeaponMeshL->SetRelativeRotation(FRotator::ZeroRotator);
	EquippedWeaponMeshL->SetUsingAbsoluteScale(true);
	EquippedWeaponMeshL->SetWorldScale3D(FVector(0.44f));
	EquippedWeaponMeshL->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EquippedWeaponMeshL->SetCastShadow(true);
	EquippedWeaponMeshL->SetVisibility(false, true);

	// Dynamic Upgrade Glow Aura Shell + PointLight attached to weapon (+7 Cyan, +9 Gold, +11 Crimson-Violet)
	WeaponAuraShellMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponAuraShellMesh"));
	WeaponAuraShellMesh->SetupAttachment(EquippedWeaponMesh);
	WeaponAuraShellMesh->SetRelativeLocation(FVector::ZeroVector);
	WeaponAuraShellMesh->SetRelativeRotation(FRotator::ZeroRotator);
	WeaponAuraShellMesh->SetRelativeScale3D(FVector(1.08f, 1.08f, 1.04f));
	WeaponAuraShellMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponAuraShellMesh->SetCastShadow(false);
	WeaponAuraShellMesh->SetVisibility(false);

	// Modular Headgear Mesh attached to Bip01_Head socket for live PUTON Slot 0 swapping
	EquippedHeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EquippedHeadMesh"));
	if (GetMesh() && GetMesh()->GetBoneIndex(TEXT("Bip01_Head")) != INDEX_NONE)
	{
		EquippedHeadMesh->SetupAttachment(GetMesh(), TEXT("Bip01_Head"));
		EquippedHeadMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 4.0f));
	}
	else if (GetMesh())
	{
		EquippedHeadMesh->SetupAttachment(GetMesh());
		EquippedHeadMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 140.0f));
	}
	else
	{
		EquippedHeadMesh->SetupAttachment(RootComponent);
		EquippedHeadMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 140.0f));
	}
	EquippedHeadMesh->SetUsingAbsoluteScale(true);
	EquippedHeadMesh->SetWorldScale3D(FVector(0.50f));
	EquippedHeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EquippedHeadMesh->SetCastShadow(true);
	EquippedHeadMesh->SetVisibility(false);

	// Step 2: True Per-Piece Modular 3D Armor Slots driven by SetLeaderPoseComponent(GetMesh())
	auto MakeArmorSlot = [&](const TCHAR* CompName) -> USkeletalMeshComponent*
	{
		USkeletalMeshComponent* Comp = CreateDefaultSubobject<USkeletalMeshComponent>(CompName);
		Comp->SetupAttachment(GetMesh() ? static_cast<USceneComponent*>(GetMesh()) : RootComponent.Get());
		Comp->SetRelativeLocation(FVector::ZeroVector);
		Comp->SetRelativeRotation(FRotator::ZeroRotator);
		Comp->SetRelativeScale3D(FVector(1.0f));
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(true);
		Comp->SetVisibility(false);
		return Comp;
	};
	FaceMesh = MakeArmorSlot(TEXT("FaceMesh"));
	HairMesh = MakeArmorSlot(TEXT("HairMesh"));
	ArmorUpperMesh = MakeArmorSlot(TEXT("ArmorUpperMesh"));
	ArmorLowerMesh = MakeArmorSlot(TEXT("ArmorLowerMesh"));
	ArmorHandMesh = MakeArmorSlot(TEXT("ArmorHandMesh"));
	ArmorFootMesh = MakeArmorSlot(TEXT("ArmorFootMesh"));
	ArmorCostumeMesh = MakeArmorSlot(TEXT("ArmorCostumeMesh"));
	HeadGearSkelMesh = MakeArmorSlot(TEXT("HeadGearSkelMesh"));
	WeaponSkelMeshR = MakeArmorSlot(TEXT("WeaponSkelMeshR"));
	WeaponSkelMeshL = MakeArmorSlot(TEXT("WeaponSkelMeshL"));
	WingsSkelMesh = MakeArmorSlot(TEXT("WingsSkelMesh"));

	WeaponAuraLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("WeaponAuraLight"));
	WeaponAuraLight->SetupAttachment(EquippedWeaponMesh);
	WeaponAuraLight->SetRelativeLocation(FVector(0.0f, 0.0f, 45.0f));
	WeaponAuraLight->bUseInverseSquaredFalloff = false;
	WeaponAuraLight->SetLightFalloffExponent(2.2f);
	WeaponAuraLight->SetSourceRadius(16.0f);
	WeaponAuraLight->SetIntensity(0.0f);
	WeaponAuraLight->SetAttenuationRadius(200.0f);
	WeaponAuraLight->SetCastShadows(false);
	WeaponAuraLight->SetVisibility(false);

	WeaponAuraEmbersComp = CreateDefaultSubobject<UNiagaraComponent>(TEXT("WeaponAuraEmbersComp"));
	WeaponAuraEmbersComp->SetupAttachment(EquippedWeaponMesh);
	WeaponAuraEmbersComp->SetRelativeLocation(FVector(0.0f, 0.0f, 20.0f));
	WeaponAuraEmbersComp->SetAutoActivate(false);
	WeaponAuraEmbersComp->SetVisibility(false);

	// Phase S / Phase F: 3D Vehicle (Static + Skeletal .vcf), Wings, and Companion Pet (Static + Skeletal .chf)
	VehicleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VehicleMesh"));
	VehicleMesh->SetupAttachment(RootComponent);
	VehicleMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f));
	VehicleMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	VehicleMesh->SetRelativeScale3D(FVector(1.0f));
	VehicleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VehicleMesh->SetVisibility(false);

	VehicleSkelMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("VehicleSkelMesh"));
	VehicleSkelMesh->SetupAttachment(RootComponent);
	VehicleSkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f));
	VehicleSkelMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	VehicleSkelMesh->SetRelativeScale3D(FVector(0.54f));
	VehicleSkelMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	VehicleSkelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VehicleSkelMesh->SetCastShadow(true);
	VehicleSkelMesh->SetVisibility(false);

	VehicleThrusterLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("VehicleThrusterLight"));
	VehicleThrusterLight->SetupAttachment(RootComponent);
	VehicleThrusterLight->SetRelativeLocation(FVector(0.0f, 0.0f, -40.0f));
	VehicleThrusterLight->SetLightColor(FLinearColor(0.15f, 0.85f, 1.0f));
	VehicleThrusterLight->SetIntensity(3200.0f);
	VehicleThrusterLight->SetAttenuationRadius(360.0f);
	VehicleThrusterLight->SetCastShadows(false);
	VehicleThrusterLight->SetVisibility(false);

	WingsMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WingsMesh"));
	if (GetMesh())
	{
		WingsMesh->SetupAttachment(GetMesh(), TEXT("Bip01_Spine2"));
	}
	else
	{
		WingsMesh->SetupAttachment(RootComponent);
	}
	WingsMesh->SetRelativeLocation(FVector(-14.0f, 0.0f, 6.0f));
	WingsMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	WingsMesh->SetUsingAbsoluteScale(true);
	WingsMesh->SetWorldScale3D(FVector(0.44f));
	WingsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WingsMesh->SetVisibility(false);

	PetMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PetMesh"));
	PetMesh->SetupAttachment(RootComponent);
	PetMesh->SetRelativeLocation(FVector(-45.0f, 75.0f, -40.0f));
	PetMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	PetMesh->SetRelativeScale3D(FVector(0.38f));
	PetMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PetMesh->SetVisibility(false);

	PetSkelMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("PetSkelMesh"));
	PetSkelMesh->SetupAttachment(RootComponent);
	PetSkelMesh->SetRelativeLocation(FVector(-45.0f, 75.0f, -52.0f));
	PetSkelMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	PetSkelMesh->SetRelativeScale3D(FVector(0.54f));
	PetSkelMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	PetSkelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PetSkelMesh->SetCastShadow(true);
	PetSkelMesh->SetVisibility(false);

	// Optional static fallback component (unused when rigged SkeletalMesh is active)
	RanCharMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RanCharMesh"));
	RanCharMesh->SetupAttachment(RootComponent);
	RanCharMesh->SetVisibility(false, true);
	RanCharMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	bUsingRanStaticModel = false;

	// Step 8: Overhead local PcThaiNameplateWidget with 16x11 Club Emblem
	PcThaiNameplateWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("PcThaiNameplateWidget"));
	PcThaiNameplateWidget->SetupAttachment(RootComponent);
	PcThaiNameplateWidget->SetRelativeLocation(FVector(0.0f, 0.0f, 68.0f));
	PcThaiNameplateWidget->SetWidgetSpace(EWidgetSpace::Screen);
	PcThaiNameplateWidget->SetDrawAtDesiredSize(true);
	PcThaiNameplateWidget->SetPivot(FVector2D(0.5f, 1.0f));
	PcThaiNameplateWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PcThaiNameplateWidget->SetVisibility(false, true);
}

void ARanPlayerCharacter::ApplyMeshColor(UStaticMeshComponent* Comp, const FLinearColor& Color)
{
	if (!Comp) return;
	if (UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		if (UMaterialInstanceDynamic* DynMat = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			DynMat->SetVectorParameterValue(TEXT("Color"), Color);
			Comp->SetMaterial(0, DynMat);
		}
	}
}

void ARanPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();
	LastSyncedUEPos = GetActorLocation();

	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		SkelMesh->SetVisibility(true, true);
		if (IdleAnim)
		{
			SkelMesh->PlayAnimation(IdleAnim, true);
			bIsPlayingWalk = false;
		}
		// Sync Face, Hair, and all 5 modular armor slot components to follow the master player skeleton
		USkeletalMeshComponent* Slots[7] = { FaceMesh.Get(), HairMesh.Get(), ArmorUpperMesh.Get(), ArmorLowerMesh.Get(), ArmorHandMesh.Get(), ArmorFootMesh.Get(), ArmorCostumeMesh.Get() };
		for (USkeletalMeshComponent* S : Slots)
		{
			if (S) S->SetLeaderPoseComponent(SkelMesh);
		}
	}

	if (GroundRingMesh)
	{
		GroundRingMesh->SetVisibility(false, true);
	}
	AttachHeadGearToHeadBone();
	AttachWingsToSpineSocket();
	ApplyCharacterShadowQuality(CachedShadowQualityTier);
	RefreshStyle3MagicCircle(true);

	// Preload M2 Weapon Aura shaders & Niagara system at startup so shader compilation never lags behind live equips
	static const TCHAR* PreloadPaths[] = {
		TEXT("/Game/RanEffects/M_Aura_Plus7_Cyan.M_Aura_Plus7_Cyan"),
		TEXT("/Game/RanEffects/M_Aura_Plus9_Gold.M_Aura_Plus9_Gold"),
		TEXT("/Game/RanEffects/M_Aura_Plus11_Crimson.M_Aura_Plus11_Crimson"),
		TEXT("/Game/RanEffects/M_Aura_Plus15_Solar.M_Aura_Plus15_Solar"),
		TEXT("/Game/RanEffects/Niagara/NS_Ran_WeaponAuraEmbers.NS_Ran_WeaponAuraEmbers"),
		TEXT("/Game/RanEffects/Niagara/NS_Ran_DustMotes.NS_Ran_DustMotes")
	};
	for (const TCHAR* P : PreloadPaths)
	{
		if (UObject* Obj = LoadObject<UObject>(nullptr, P))
		{
			PreloadedM2Assets.AddUnique(Obj);
		}
	}
}

void ARanPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FRanVfxAudioManager::StopLoopingAnimAudioForActor(this);
	Super::EndPlay(EndPlayReason);
}

void ARanPlayerCharacter::SetLobbyCameraMode(bool bLobbyMode, float LobbyYaw)
{
	if (bLobbyMode)
	{
		const float RelYaw = (FMath::Abs(LobbyYaw) < 1.0f || FMath::IsNearlyEqual(LobbyYaw, 148.0f, 1.0f)) ? 164.0f : LobbyYaw;
		CameraPitch = -10.5f;
		CameraYaw = FMath::UnwindDegrees(GetActorRotation().Yaw + RelYaw);
		TargetArmLen = bCharSelectStudioActive ? 185.0f : 200.0f;
		if (CameraBoom)
		{
			// CharSelect has character list on right (+Y offset keeps hero centered-left); Login has form on left (-Y offset)
			CameraBoom->TargetOffset = FVector(0.0f, 0.0f, 8.0f);
			CameraBoom->SocketOffset = bCharSelectStudioActive ? FVector(0.0f, 32.0f, 10.0f) : FVector(0.0f, -58.0f, 12.0f);
		}
	}
	else
	{
		CameraPitch = -26.0f;
		TargetArmLen = 380.0f;
		if (CameraBoom)
		{
			CameraBoom->TargetOffset = FVector(0.0f, 0.0f, 34.0f);
			CameraBoom->SocketOffset = FVector::ZeroVector;
		}
	}
	SmoothedArmLen = TargetArmLen;
	if (CameraBoom)
	{
		CameraBoom->TargetArmLength = TargetArmLen;
		CameraBoom->SetRelativeRotation(FRotator(CameraPitch, CameraYaw, 0.0f));
	}
}

void ARanPlayerCharacter::SetCloseUpInspectCamera()
{
	CameraPitch = -10.0f;
	CameraYaw = -20.0f;
	TargetArmLen = 115.0f;
	SmoothedArmLen = TargetArmLen;
	if (CameraBoom)
	{
		CameraBoom->TargetOffset = FVector(0.0f, 0.0f, 16.0f);
		CameraBoom->SocketOffset = FVector(0.0f, 0.0f, 4.0f);
		CameraBoom->TargetArmLength = TargetArmLen;
		CameraBoom->SetRelativeRotation(FRotator(CameraPitch, CameraYaw, 0.0f));
	}
}

void ARanPlayerCharacter::SetGenderFemale(bool bFemale)
{
	if (bIsFemaleCharacter == bFemale) return;
	bIsFemaleCharacter = bFemale;
	ClearAllEquipmentSlots();
	SetClassMesh(CurrentWeaponClassIdx);
	SetFaceStyle(CurrentFaceIdx);
	SetHairStyle(CurrentHairIdx, CurrentHairColor);
}

bool ARanPlayerCharacter::IsCompatibleWithBaseSkeleton(const USkeletalMesh* Candidate) const
{
	if (!Candidate || !GetMesh() || !GetMesh()->GetSkeletalMeshAsset())
	{
		return false;
	}
	return Candidate->GetSkeleton() != nullptr
		&& Candidate->GetSkeleton() == GetMesh()->GetSkeletalMeshAsset()->GetSkeleton();
}

void ARanPlayerCharacter::ClearAllEquipmentSlots()
{
	for (int32 s : {1, 2, 3, 4, 14})
	{
		ClearBodyArmorSlot(s);
	}
	FRanCharacterAppearance::SetBaseBodyRegionVisible(GetMesh(), -1, true);
	if (HeadGearSkelMesh)
	{
		HeadGearSkelMesh->SetVisibility(false, true);
		HeadGearSkelMesh->SetSkeletalMesh(nullptr);
	}
	if (EquippedHeadMesh)
	{
		EquippedHeadMesh->SetVisibility(false, true);
	}
	bUsingSkelHeadGear = false;
	if (WeaponSkelMeshR)
	{
		ResetSkelWeaponSlotToLeaderPose(GetMesh(), WeaponSkelMeshR, nullptr, false);
	}
	if (WeaponSkelMeshL)
	{
		ResetSkelWeaponSlotToLeaderPose(GetMesh(), WeaponSkelMeshL, nullptr, false);
	}
	bUsingSkelWeaponR = false;
	bSkelWeaponRAttachedToSocket = false;
	bUsingSkelWeaponL = false;
	bLeftHandWeaponActive = false;
	SetWeaponVisible(false);
	if (WingsSkelMesh)
	{
		WingsSkelMesh->SetVisibility(false, true);
		WingsSkelMesh->SetSkeletalMesh(nullptr);
	}
	if (WingsMesh)
	{
		WingsMesh->SetVisibility(false, true);
	}
	bUsingSkelWings = false;
	bWingsEquipped = false;
	CurrentWingAsset.Reset();
	CurrentAniSubType = -1;
	bLeftHandWeaponActive = false;
}

void ARanPlayerCharacter::SetMapCalibration(const FVector& InMapOrigin, float InMapScale)
{
	MapOrigin = InMapOrigin;
	MapScale = InMapScale;
}

void ARanPlayerCharacter::SetActiveMapBounds(const FBox& InBounds)
{
	ActiveMapBounds = InBounds;
	bHasActiveMapBounds = InBounds.IsValid != 0;
}

void ARanPlayerCharacter::SetSafeGroundLocation(const FVector& InGroundActorPos, bool bIsGrounded)
{
	LastValidGroundPos = InGroundActorPos;
	bHasValidGroundPos = bIsGrounded;
	LastSyncedUEPos = InGroundActorPos;
	bHasClickTarget = false;
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->SetMovementMode(MOVE_Walking);
	}
	SetActorLocation(InGroundActorPos, false, nullptr, ETeleportType::TeleportPhysics);
	if (PcThaiNameplateWidget)
	{
		PcThaiNameplateWidget->SetRelativeLocation(FVector(0.0f, 0.0f, bVehicleMounted ? 78.0f : 68.0f));
	}
	bStyle3MagicCircleDirty = true;
	RefreshStyle3MagicCircle(true);
}

void ARanPlayerCharacter::TeleportToRanPos(const FVector& RanPos)
{
	FVector UEPos = URanNetBridgeSubsystem::RanPosToUnrealPos(RanPos, MapOrigin, MapScale);
	const double ExpectedGroundZ = UEPos.Z;
	double SnappedGroundZ = ExpectedGroundZ;
	bool bSnappedToGround = FRanRemotePlayerManager::FindWalkableFloorZ(
		GetWorld(),
		UEPos.X,
		UEPos.Y,
		ExpectedGroundZ + 600.0,
		ExpectedGroundZ - 2500.0,
		ExpectedGroundZ,
		this,
		SnappedGroundZ);

	if (!bSnappedToGround && bHasActiveMapBounds)
	{
		bSnappedToGround = FRanRemotePlayerManager::FindWalkableFloorZ(
			GetWorld(),
			UEPos.X,
			UEPos.Y,
			ActiveMapBounds.Max.Z + 800.0,
			ActiveMapBounds.Min.Z - 800.0,
			ActiveMapBounds.GetCenter().Z,
			this,
			SnappedGroundZ);
	}

	if (bSnappedToGround)
	{
		MapMeshGroundOffsetZ = SnappedGroundZ - ExpectedGroundZ;
		UEPos.Z = SnappedGroundZ + 53.5;
	}
	else
	{
		MapMeshGroundOffsetZ = 0.0;
		UEPos.Z = FMath::Max(UEPos.Z + 60.0, MapOrigin.Z + 53.0);
	}

	LastValidGroundPos = UEPos;
	bHasValidGroundPos = bSnappedToGround;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->SetMovementMode(MOVE_Walking);
	}

	SetActorLocation(UEPos, false, nullptr, ETeleportType::TeleportPhysics);
	LastSyncedUEPos = UEPos;
	bHasClickTarget = false;
	bFieldSynced = true;
	if (PcThaiNameplateWidget)
	{
		PcThaiNameplateWidget->SetRelativeLocation(FVector(0.0f, 0.0f, bVehicleMounted ? 78.0f : 68.0f));
	}
	bStyle3MagicCircleDirty = true;
	RefreshStyle3MagicCircle(true);
}

void ARanPlayerCharacter::MoveToWorldLocation(const FVector& TargetLocation)
{
	ClickTargetLocation = TargetLocation;
	bHasClickTarget = true;
}

void ARanPlayerCharacter::StopClickMove()
{
	bHasClickTarget = false;
}

void ARanPlayerCharacter::AttachWingsToSpineSocket()
{
	USkeletalMeshComponent* SkelMesh = GetMesh();
	if (!WingsMesh || !SkelMesh)
	{
		return;
	}
	static const TCHAR* SpineCandidates[] = {
		TEXT("Bip01_Spine2"),
		TEXT("Bip01_Spine1"),
		TEXT("Bip01_Spine")
	};
	FName ChosenSocket(NAME_None);
	for (const TCHAR* Cand : SpineCandidates)
	{
		if (SkelMesh->DoesSocketExist(Cand) || SkelMesh->GetBoneIndex(FName(Cand)) != INDEX_NONE)
		{
			ChosenSocket = FName(Cand);
			break;
		}
	}
	WingsMesh->AttachToComponent(SkelMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, ChosenSocket);
	WingsMesh->SetUsingAbsoluteScale(true);
	double SockScale = 0.05;
	if (ChosenSocket != NAME_None && SkelMesh->DoesSocketExist(ChosenSocket))
	{
		const FVector S = SkelMesh->GetSocketTransform(ChosenSocket, RTS_World).GetScale3D();
		if (S.X > 0.002) SockScale = S.X;
	}
	// On Bip01_Spine2: local +X = Up, local +Y = Back, local +Z = Left. Shift ~6cm behind back!
	WingsMesh->SetRelativeLocation(FVector(0.0f, static_cast<float>(6.0 / SockScale), 0.0f));
	WingsMesh->SetRelativeRotation(FRanCharacterAppearance::GetBipedSpineUprightRotation());
	WingsMesh->SetWorldScale3D(FVector(FRanCharacterAppearance::GetCustomStaticEquipmentScale(bIsFemaleCharacter)));
}

void ARanPlayerCharacter::AttachHeadGearToHeadBone()
{
	USkeletalMeshComponent* SkelMesh = GetMesh();
	if (!EquippedHeadMesh || !SkelMesh)
	{
		return;
	}
	const bool bHasHeadBone = (SkelMesh->GetBoneIndex(TEXT("Bip01_Head")) != INDEX_NONE);
	const FName HeadSocket = bHasHeadBone ? FName(TEXT("Bip01_Head")) : FName(NAME_None);
	EquippedHeadMesh->AttachToComponent(SkelMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, HeadSocket);
	EquippedHeadMesh->SetUsingAbsoluteScale(true);
	EquippedHeadMesh->SetRelativeLocation(bHasHeadBone ? FVector::ZeroVector : FVector(0.0f, 0.0f, 140.0f));
	EquippedHeadMesh->SetRelativeRotation(bHasHeadBone ? FRanCharacterAppearance::GetBipedSpineUprightRotation() : FRotator::ZeroRotator);
	EquippedHeadMesh->SetWorldScale3D(FVector(FRanCharacterAppearance::GetCustomStaticEquipmentScale(bIsFemaleCharacter)));
}

void ARanPlayerCharacter::TriggerAttackAnim()
{
	if (bVehicleMounted)
	{
		AttackAnimTimer = 0.0f;
		return;
	}
	HitRecoilTimer = 0.0f;
	EmoteAnimTimer = 0.0f;
	bEmoteLooping = false;
	AttackAnimTimer = 0.45f;

	UAnimSequence* Variants[3] = {
		AttackAnim.Get(),
		Attack2Anim ? Attack2Anim.Get() : AttackAnim.Get(),
		Attack3Anim ? Attack3Anim.Get() : (Attack2Anim ? Attack2Anim.Get() : AttackAnim.Get())
	};
	UAnimSequence* Chosen = Variants[AttackComboIndex % 3];
	AttackComboIndex = (AttackComboIndex + 1) % 3;

	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		if (Chosen)
		{
			SkelMesh->PlayAnimation(Chosen, false);
			SkelMesh->SetPlayRate(1.0f);
			LastAppliedAnim = Chosen;
			bIsPlayingWalk = false;

			if (ARanPlayerController* PC = Cast<ARanPlayerController>(GetController()))
			{
				static const int32 WeaponClassToAniSub[7] = { 15, 1, 6, 10, 19, 20, 4 };
				const int32 AniSub = (CurrentAniSubType >= 0) ? CurrentAniSubType : WeaponClassToAniSub[FMath::Clamp(CurrentWeaponClassIdx, 0, 6)];
				const FString SkelStem = bIsFemaleCharacter ? TEXT("b_w") : TEXT("b_m");
				FRanVfxAudioManager::ScheduleAnimCfgEvents(
					PC,
					this,
					Chosen,
					SkelStem,
					4, // AN_ATTACK
					AniSub,
					GetActorLocation(),
					1.0f);
			}
		}
	}
}

void ARanPlayerCharacter::TriggerSkillAnim()
{
	TriggerSkillAnimVariant(0, 0);
}

void ARanPlayerCharacter::TriggerSkillAnimVariant(int32 SkillMainID, int32 SkillSubID)
{
	if (bVehicleMounted)
	{
		AttackAnimTimer = 0.0f;
		return;
	}
	HitRecoilTimer = 0.0f;
	EmoteAnimTimer = 0.0f;
	bEmoteLooping = false;
	AttackAnimTimer = 0.70f;

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FString SkelStem = bIsFemaleCharacter ? TEXT("b_w") : TEXT("b_m");
	USkeleton* ActiveSkel = (GetMesh() && GetMesh()->GetSkeletalMeshAsset()) ? GetMesh()->GetSkeletalMeshAsset()->GetSkeleton() : nullptr;
	UAnimSequence* Chosen = nullptr;
	int32 ResolvedSkillAniMain = 9;
	int32 ResolvedSkillAniSub = -1;
	if (Net && SkillMainID >= 0 && SkillSubID >= 0)
	{
		FRanSkillEffectsEntry SkillEff;
		if (Net->GetSkillEffectsEntry(SkillMainID, SkillSubID, SkillEff) && SkillEff.AnimMain >= 0)
		{
			UAnimSequence* Cand = LoadAnimClipFromRegistry(Net, SkelStem, SkillEff.AnimMain, SkillEff.AnimSub);
			if (Cand && (!ActiveSkel || Cand->GetSkeleton() == ActiveSkel))
			{
				Chosen = Cand;
				ResolvedSkillAniMain = SkillEff.AnimMain;
				ResolvedSkillAniSub = SkillEff.AnimSub;
			}
		}
	}

	if (!Chosen)
	{
		const uint32 Hash = static_cast<uint32>(FMath::Abs(SkillMainID * 31 + SkillSubID * 17));
		const uint32 Slot = Hash % 3u;
		if (Slot == 1)
		{
			Chosen = Skill2Anim ? Skill2Anim.Get() : SkillAnim.Get();
		}
		else if (Slot == 2)
		{
			Chosen = Skill3Anim ? Skill3Anim.Get() : (Skill2Anim ? Skill2Anim.Get() : SkillAnim.Get());
		}
		else
		{
			Chosen = SkillAnim.Get();
		}
		if (!Chosen)
		{
			Chosen = AttackAnim.Get();
		}
	}
	else
	{
		AttackAnimTimer = FMath::Clamp(Chosen->GetPlayLength(), 0.70f, 1.80f);
	}

	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		if (Chosen)
		{
			SkelMesh->PlayAnimation(Chosen, false);
			SkelMesh->SetPlayRate(1.0f);
			LastAppliedAnim = Chosen;
			bIsPlayingWalk = false;

			if (ARanPlayerController* PC = Cast<ARanPlayerController>(GetController()))
			{
				static const int32 WeaponClassToAniSub[7] = { 15, 1, 6, 10, 19, 20, 4 };
				const int32 AniSub = (ResolvedSkillAniSub >= 0)
					? ResolvedSkillAniSub
					: ((CurrentAniSubType >= 0) ? CurrentAniSubType : WeaponClassToAniSub[FMath::Clamp(CurrentWeaponClassIdx, 0, 6)]);
				FRanVfxAudioManager::ScheduleAnimCfgEvents(
					PC,
					this,
					Chosen,
					SkelStem,
					ResolvedSkillAniMain,
					AniSub,
					GetActorLocation(),
					1.0f,
					SkillMainID,
					SkillSubID);
			}
		}
	}
}

void ARanPlayerCharacter::TriggerHitRecoilAnim()
{
	if (bVehicleMounted || AttackAnimTimer > 0.0f || GetVelocity().Size2D() > 25.0f)
	{
		return;
	}
	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		if (HitAnim)
		{
			EmoteAnimTimer = 0.0f;
			bEmoteLooping = false;
			HitRecoilTimer = 0.38f;
			SkelMesh->PlayAnimation(HitAnim, false);
			SkelMesh->SetPlayRate(1.0f);
			LastAppliedAnim = HitAnim;
			bIsPlayingWalk = false;
		}
	}
}

bool ARanPlayerCharacter::PlayEmoteAnim(const FString& EmoteKey)
{
	if (bVehicleMounted)
	{
		return false;
	}
	const FString Key = EmoteKey.TrimStartAndEnd().ToLower();
	const TCHAR* EmoteSuffix = nullptr;
	bool bLoop = false;
	int32 RegistryMainType = -1;
	int32 RegistrySubType = -1;
	int32 AltSubType = -1;
	if (Key == TEXT("rest") || Key == TEXT("sit"))
	{
		EmoteSuffix = TEXT("Rest");
		bLoop = true;
		RegistryMainType = 1; // AN_PLACID
		RegistrySubType = 0;
		AltSubType = 75;
	}
	else if (Key == TEXT("wave"))
	{
		EmoteSuffix = TEXT("Wave");
		bLoop = false;
		RegistryMainType = 10; // AN_GESTURE
		RegistrySubType = 77;
		AltSubType = 1;
	}
	else if (Key == TEXT("dance"))
	{
		EmoteSuffix = TEXT("Dance");
		bLoop = true;
		RegistryMainType = 10; // AN_GESTURE
		RegistrySubType = 78;
		AltSubType = 79;
	}

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FString SkelStem = bIsFemaleCharacter ? TEXT("b_w") : TEXT("b_m");
	UAnimSequence* EmoteSeq = nullptr;

	if (Net)
	{
		if (RegistryMainType >= 0)
		{
			EmoteSeq = LoadAnimClipFromRegistry(Net, SkelStem, RegistryMainType, RegistrySubType);
			if (!EmoteSeq && AltSubType >= 0)
			{
				const int32 AltMain = (RegistryMainType == 1) ? 10 : RegistryMainType;
				EmoteSeq = LoadAnimClipFromRegistry(Net, SkelStem, AltMain, AltSubType);
			}
		}
		else if (!Key.IsEmpty())
		{
			if (Key.IsNumeric())
			{
				EmoteSeq = LoadAnimClipFromRegistry(Net, SkelStem, 10, FCString::Atoi(*Key));
			}
			else
			{
				EmoteSeq = LoadAnimClipFromRegistry(Net, SkelStem, -1, -1, Key);
			}
		}
	}

	if (!EmoteSeq && EmoteSuffix)
	{
		const TCHAR* MeshStem = bIsFemaleCharacter ? TEXT("SKM_RanPlayer_Female") : TEXT("SKM_RanPlayer_Master");
		const FString PrimaryPath = FString::Printf(
			TEXT("/Game/RanChars/PlayerV2/%s/%s/SkeletalMeshes/%sEmote_%s.%sEmote_%s"),
			MeshStem, MeshStem, MeshStem, EmoteSuffix, MeshStem, EmoteSuffix);
		EmoteSeq = LoadObject<UAnimSequence>(nullptr, *PrimaryPath);
		if (!EmoteSeq && bIsFemaleCharacter)
		{
			const FString FallbackPath = FString::Printf(
				TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterEmote_%s.SKM_RanPlayer_MasterEmote_%s"),
				EmoteSuffix, EmoteSuffix);
			EmoteSeq = LoadObject<UAnimSequence>(nullptr, *FallbackPath);
		}
	}
	if (!EmoteSeq)
	{
		return false;
	}

	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		AttackAnimTimer = 0.0f;
		HitRecoilTimer = 0.0f;
		bEmoteLooping = bLoop;
		EmoteAnimTimer = bLoop ? 3600.0f : FMath::Clamp(EmoteSeq->GetPlayLength(), 1.5f, 4.0f);
		SkelMesh->PlayAnimation(EmoteSeq, bLoop);
		SkelMesh->SetPlayRate(1.0f);
		LastAppliedAnim = EmoteSeq;
		bIsPlayingWalk = false;
		return true;
	}
	return false;
}

void ARanPlayerCharacter::AuditExpandedAnims(FString& OutSummary, int32& OutMaleLoaded, int32& OutFemaleLoaded, bool& bOutWingsOnSpine2) const
{
	auto CountGenderClips = [](const TCHAR* MeshStem) -> int32
	{
		int32 Count = 0;
		const FString Dir = FString::Printf(TEXT("/Game/RanChars/PlayerV2/%s/%s/SkeletalMeshes/"), MeshStem, MeshStem);
		auto TryLoad = [&](const FString& AssetName)
		{
			const FString FullPath = FString::Printf(TEXT("%s%s.%s"), *Dir, *AssetName, *AssetName);
			if (LoadObject<UAnimSequence>(nullptr, *FullPath) != nullptr)
			{
				++Count;
			}
		};

		static const TCHAR* FullPrefs[5] = { TEXT("Brawler"), TEXT("Sword"), TEXT("Bow"), TEXT("Staff"), TEXT("Gun") };
		static const TCHAR* FullSuffixes[10] = { TEXT("Idle"), TEXT("Walk"), TEXT("Run"), TEXT("Hit"), TEXT("Attack"), TEXT("Attack2"), TEXT("Attack3"), TEXT("Skill"), TEXT("Skill2"), TEXT("Skill3") };
		for (const TCHAR* P : FullPrefs)
		{
			for (const TCHAR* S : FullSuffixes)
			{
				TryLoad(FString::Printf(TEXT("%s%s_%s"), MeshStem, P, S));
			}
		}

		static const TCHAR* ExtraPrefs[2] = { TEXT("Scythe"), TEXT("Dagger") };
		static const TCHAR* ExtraSuffixes[7] = { TEXT("Idle"), TEXT("Walk"), TEXT("Run"), TEXT("Hit"), TEXT("Attack"), TEXT("Attack2"), TEXT("Skill") };
		for (const TCHAR* P : ExtraPrefs)
		{
			for (const TCHAR* S : ExtraSuffixes)
			{
				TryLoad(FString::Printf(TEXT("%s%s_%s"), MeshStem, P, S));
			}
		}

		TryLoad(FString::Printf(TEXT("%sDie"), MeshStem));
		TryLoad(FString::Printf(TEXT("%sEmote_Rest"), MeshStem));
		TryLoad(FString::Printf(TEXT("%sEmote_Wave"), MeshStem));
		TryLoad(FString::Printf(TEXT("%sEmote_Dance"), MeshStem));
		return Count;
	};

	OutMaleLoaded = CountGenderClips(TEXT("SKM_RanPlayer_Master"));
	OutFemaleLoaded = CountGenderClips(TEXT("SKM_RanPlayer_Female"));

	bOutWingsOnSpine2 = false;
	if (WingsMesh && GetMesh() && WingsMesh->GetAttachParent() == GetMesh())
	{
		const FName AttachSock = WingsMesh->GetAttachSocketName();
		bOutWingsOnSpine2 = (AttachSock == TEXT("Bip01_Spine2") || AttachSock == TEXT("Bip01_Spine1") || AttachSock == TEXT("Bip01_Spine"));
	}

	OutSummary = FString::Printf(
		TEXT("MaleClips=%d FemaleClips=%d WingsSpineSocket=%s (%s)"),
		OutMaleLoaded,
		OutFemaleLoaded,
		bOutWingsOnSpine2 ? TEXT("OK") : TEXT("FAIL"),
		WingsMesh ? *WingsMesh->GetAttachSocketName().ToString() : TEXT("None"));
}

void ARanPlayerCharacter::AuditRankBadges(URanNetBridgeSubsystem* Net, FString& OutSummary, int32& OutLoadedRanks, bool& bOutGuiMmrLoaded, bool& bOutThresholdsOk)
{
	OutLoadedRanks = 0;
	for (int32 i = 0; i < 10; ++i)
	{
		const FString Path = FRanCharacterAppearance::ResolveRankBadgePath(i, false);
		UTexture2D* Tex = Net ? Net->LoadOrGetCachedRankTexture(Path) : LoadObject<UTexture2D>(nullptr, *Path);
		if (Tex)
		{
			++OutLoadedRanks;
		}
	}

	const FString GuiPath = FRanCharacterAppearance::GetRankGuiMmrIconPath();
	UTexture2D* GuiTex = Net ? Net->LoadOrGetCachedRankTexture(GuiPath) : LoadObject<UTexture2D>(nullptr, *GuiPath);
	bOutGuiMmrLoaded = (GuiTex != nullptr);

	bOutThresholdsOk = false;
	if (Net)
	{
		const int32 Idx0 = Net->GetRankIndexFromMMR(0);
		const int32 Idx3k = Net->GetRankIndexFromMMR(3000);
		const int32 Idx20k = Net->GetRankIndexFromMMR(20000);
		bOutThresholdsOk = (Idx0 == 0 && Idx3k == 1 && Idx20k == 9);
	}

	OutSummary = FString::Printf(
		TEXT("RankTextures=%d/10 GuiMMR=%s Thresholds(0/3000/20000)=%s"),
		OutLoadedRanks,
		bOutGuiMmrLoaded ? TEXT("OK") : TEXT("FAIL"),
		bOutThresholdsOk ? TEXT("OK") : TEXT("FAIL"));
}

void ARanPlayerCharacter::SetWeaponVisible(bool bVisible)
{
	bWeaponVisibleDesired = bVisible;
	// v4.9.5: Never render a Swordsman weapon in unarmed Brawler boxing guard (which clips the blade across the face!)
	if (bVisible && CurrentWeaponClassIdx == 1 && CurrentAniSubType == 0)
	{
		SetWeaponAniSubType(1);
	}
	if (WeaponSkelMeshR)
	{
		WeaponSkelMeshR->SetVisibility(bVisible && bUsingSkelWeaponR && WeaponSkelMeshR->GetSkeletalMeshAsset() != nullptr, true);
	}
	if (WeaponSkelMeshL)
	{
		WeaponSkelMeshL->SetVisibility(bVisible && bLeftHandWeaponActive && bUsingSkelWeaponL && WeaponSkelMeshL->GetSkeletalMeshAsset() != nullptr, true);
	}
	if (EquippedWeaponMesh)
	{
		EquippedWeaponMesh->SetVisibility(bVisible && !bUsingSkelWeaponR, true);
	}
	if (EquippedWeaponMeshL)
	{
		EquippedWeaponMeshL->SetVisibility(bVisible && bLeftHandWeaponActive && !bUsingSkelWeaponL, true);
	}
	if (WeaponAuraShellMesh)
	{
		WeaponAuraShellMesh->SetVisibility(bVisible && !bUsingSkelWeaponR && CurrentWeaponUpgradeGrade >= 7, true);
	}
	if (WeaponAuraLight)
	{
		WeaponAuraLight->SetVisibility(bVisible && CurrentWeaponUpgradeGrade >= 7);
	}
	if (WeaponAuraEmbersComp)
	{
		const bool bShowEmbers = bVisible && CurrentWeaponUpgradeGrade >= 7;
		WeaponAuraEmbersComp->SetVisibility(bShowEmbers);
		if (bShowEmbers && WeaponAuraEmbersComp->GetAsset())
		{
			if (!WeaponAuraEmbersComp->IsActive())
			{
				WeaponAuraEmbersComp->Activate(true);
			}
		}
		else if (WeaponAuraEmbersComp->IsActive())
		{
			WeaponAuraEmbersComp->Deactivate();
		}
	}
}

UAnimSequence* ARanPlayerCharacter::ResolveVehicleAnim(bool bFemale, int32 InVehicleType, const TCHAR* ActionName)
{
	const TCHAR* GenderTag = bFemale ? TEXT("W") : TEXT("M");
	const bool bIsBoard = (InVehicleType == 0);
	const TCHAR* VehicleTag = bIsBoard ? TEXT("Board") : TEXT("BikeFront");

	FString EffAction = ActionName ? FString(ActionName) : FString(TEXT("Stay"));
	if (bIsBoard && EffAction.Equals(TEXT("Booster"), ESearchCase::IgnoreCase))
	{
		EffAction = TEXT("Run");
	}

	auto TryLoadClip = [](const FString& ClipName) -> UAnimSequence*
	{
		const FString FullPath = FString::Printf(TEXT("/Game/RanChars/PlayerV2/VehicleAnims/%s.%s"), *ClipName, *ClipName);
		return LoadObject<UAnimSequence>(nullptr, *FullPath);
	};

	// 1) Primary match: Anim_{M,W}_{Board|BikeFront}_{Action}
	if (UAnimSequence* Seq = TryLoadClip(FString::Printf(TEXT("Anim_%s_%s_%s"), GenderTag, VehicleTag, *EffAction)))
	{
		return Seq;
	}
	// 2) Fallback: Walk <-> Run <-> Stay within same gender & vehicle type
	if (EffAction.Equals(TEXT("Walk"), ESearchCase::IgnoreCase))
	{
		if (UAnimSequence* Seq = TryLoadClip(FString::Printf(TEXT("Anim_%s_%s_Run"), GenderTag, VehicleTag)))
		{
			return Seq;
		}
	}
	if (EffAction.Equals(TEXT("Run"), ESearchCase::IgnoreCase))
	{
		if (UAnimSequence* Seq = TryLoadClip(FString::Printf(TEXT("Anim_%s_%s_Walk"), GenderTag, VehicleTag)))
		{
			return Seq;
		}
	}
	if (UAnimSequence* Seq = TryLoadClip(FString::Printf(TEXT("Anim_%s_%s_Stay"), GenderTag, VehicleTag)))
	{
		return Seq;
	}
	// 3) Fallback to Anim_{M,W}_17_{Action}
	if (UAnimSequence* Seq = TryLoadClip(FString::Printf(TEXT("Anim_%s_17_%s"), GenderTag, *EffAction)))
	{
		return Seq;
	}
	// 4) Cross-gender fallback
	if (bFemale)
	{
		if (UAnimSequence* Seq = TryLoadClip(FString::Printf(TEXT("Anim_M_%s_%s"), VehicleTag, *EffAction)))
		{
			return Seq;
		}
		return TryLoadClip(FString::Printf(TEXT("Anim_M_%s_Stay"), VehicleTag));
	}
	return nullptr;
}

UAnimSequence* ARanPlayerCharacter::ResolveVehicleAnim(const URanNetBridgeSubsystem* Net, bool bFemale, int32 InVehicleType, const TCHAR* ActionName, const FString& VehicleSkelOrAsset)
{
	if (Net)
	{
		const FString EffAction = ActionName ? FString(ActionName).TrimStartAndEnd() : FString(TEXT("Stay"));
		int32 SubType = 1; // Stay
		if (EffAction.Equals(TEXT("Walk"), ESearchCase::IgnoreCase)) SubType = 2;
		else if (EffAction.Equals(TEXT("Run"), ESearchCase::IgnoreCase)) SubType = 3;
		else if (EffAction.Equals(TEXT("Booster"), ESearchCase::IgnoreCase) || EffAction.Equals(TEXT("Boost"), ESearchCase::IgnoreCase)) SubType = 4;
		else if (EffAction.Equals(TEXT("Die"), ESearchCase::IgnoreCase)) SubType = 5;

		const bool bIsBoard = (InVehicleType == 0);
		const int32 PrimaryMain = bIsBoard ? 25 : 21; // AN_FLIGHT (25) / AN_BIKE_A (21)
		const FString SkelStem = bFemale ? TEXT("b_w") : TEXT("b_m");
		if (UAnimSequence* Seq = LoadAnimClipFromRegistry(Net, SkelStem, PrimaryMain, SubType))
		{
			return Seq;
		}
		if (!bIsBoard)
		{
			if (UAnimSequence* Seq = LoadAnimClipFromRegistry(Net, SkelStem, 22, SubType))
			{
				return Seq;
			}
			if (UAnimSequence* Seq = LoadAnimClipFromRegistry(Net, SkelStem, 23, SubType))
			{
				return Seq;
			}
		}
		(void)VehicleSkelOrAsset;
		if (SubType != 1)
		{
			if (UAnimSequence* Seq = LoadAnimClipFromRegistry(Net, SkelStem, PrimaryMain, 1))
			{
				return Seq;
			}
		}
	}
	return ResolveVehicleAnim(bFemale, InVehicleType, ActionName);
}

void ARanPlayerCharacter::AuditVehicleAnims(FString& OutSummary) const
{
	const TCHAR* ClipNames[] = {
		TEXT("Anim_M_BikeFront_Stay"), TEXT("Anim_M_BikeFront_Walk"), TEXT("Anim_M_BikeFront_Run"), TEXT("Anim_M_BikeFront_Booster"), TEXT("Anim_M_BikeFront_Die"),
		TEXT("Anim_W_BikeFront_Stay"), TEXT("Anim_W_BikeFront_Walk"), TEXT("Anim_W_BikeFront_Run"), TEXT("Anim_W_BikeFront_Booster"), TEXT("Anim_W_BikeFront_Die"),
		TEXT("Anim_M_Board_Stay"), TEXT("Anim_M_Board_Walk"), TEXT("Anim_M_Board_Run"), TEXT("Anim_M_Board_Die"),
		TEXT("Anim_W_Board_Stay"), TEXT("Anim_W_Board_Walk"), TEXT("Anim_W_Board_Run"), TEXT("Anim_W_Board_Die"),
		TEXT("Anim_M_17_Stay"), TEXT("Anim_M_17_Walk"), TEXT("Anim_M_17_Run"),
		TEXT("Anim_W_17_Stay"), TEXT("Anim_W_17_Walk"), TEXT("Anim_W_17_Run")
	};
	int32 Loaded = 0;
	const int32 Total = UE_ARRAY_COUNT(ClipNames);
	for (const TCHAR* Name : ClipNames)
	{
		const FString FullPath = FString::Printf(TEXT("/Game/RanChars/PlayerV2/VehicleAnims/%s.%s"), Name, Name);
		if (LoadObject<UAnimSequence>(nullptr, *FullPath) != nullptr)
		{
			++Loaded;
		}
	}
	const bool bMBike = ResolveVehicleAnim(false, 1, TEXT("Stay")) != nullptr;
	const bool bWBike = ResolveVehicleAnim(true, 1, TEXT("Stay")) != nullptr;
	const bool bMBoard = ResolveVehicleAnim(false, 0, TEXT("Stay")) != nullptr;
	const bool bWBoard = ResolveVehicleAnim(true, 0, TEXT("Stay")) != nullptr;
	OutSummary = FString::Printf(TEXT("Loaded=%d/%d M_Bike=%s W_Bike=%s M_Board=%s W_Board=%s Mounted=%d Type=%d"),
		Loaded, Total,
		bMBike ? TEXT("OK") : TEXT("FAIL"),
		bWBike ? TEXT("OK") : TEXT("FAIL"),
		bMBoard ? TEXT("OK") : TEXT("FAIL"),
		bWBoard ? TEXT("OK") : TEXT("FAIL"),
		bVehicleMounted ? 1 : 0, VehicleType);
}

void ARanPlayerCharacter::SetVehicleStateFromServer(bool bActive, int32 InVehicleType, const FString& VehicleAsset)
{
	const bool bWasMounted = bVehicleMounted;
	const int32 PrevVehicleType = VehicleType;
	bVehicleMounted = bActive;

	if (InVehicleType >= 0)
	{
		VehicleType = InVehicleType;
		VehicleStyleIdx = (VehicleType == 0) ? 1 : 0;
	}
	else if (bActive && !bWasMounted && VehicleType < 0)
	{
		// Only default VehicleType on false -> true transition when never previously known
		VehicleType = (VehicleStyleIdx == 1) ? 0 : 1;
	}

	if (!VehicleAsset.IsEmpty())
	{
		CurrentVehicleAsset = VehicleAsset;
	}
	else if (InVehicleType >= 0 && PrevVehicleType >= 0 && InVehicleType != PrevVehicleType)
	{
		CurrentVehicleAsset.Reset();
	}

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (bVehicleMounted && CurrentVehicleAsset.IsEmpty() && Net)
	{
		FRanPutOnItemInfo VehEq;
		if (Net->GetEquippedPutOnItem(13, VehEq) && VehEq.IsValid())
		{
			const int32 EffM = (VehEq.DisguiseMainID >= 0 && VehEq.DisguiseSubID >= 0) ? VehEq.DisguiseMainID : VehEq.MainID;
			const int32 EffS = (VehEq.DisguiseMainID >= 0 && VehEq.DisguiseSubID >= 0) ? VehEq.DisguiseSubID : VehEq.SubID;
			const FString AssetFirst = Net->GetItemCpsAsset(EffM, EffS);
			CurrentVehicleAsset = !AssetFirst.IsEmpty() ? AssetFirst : Net->GetItemCpsFileName(EffM, EffS);
		}
	}

	const int32 EffType = (VehicleType >= 0) ? VehicleType : (VehicleStyleIdx == 1 ? 0 : 1);
	const bool bIsBoard = (EffType == 0);
	const bool bMoving = GetVelocity().Size2D() > 25.0f;

	bUsingSkeletalVehicle = false;
	CurrentVehicleSkeletonStem.Reset();
	CurrentVehicleIdleAnim = nullptr;
	CurrentVehicleWalkAnim = nullptr;
	CurrentVehicleRunAnim = nullptr;
	CurrentVehicleBoosterAnim = nullptr;
	LastAppliedVehicleAnim = nullptr;

	if (bVehicleMounted)
	{
		FRanAttBoneDef AttDef;
		const bool bHasAttBone = ResolveAttBoneForSlot(Net, 13, -1, CurrentVehicleAsset, AttDef);
		const FString AttVehiclePath = bHasAttBone ? FRanCharacterAppearance::ResolveAttBoneMeshPath(Net, AttDef.Key, nullptr) : FString();
		const FString ResolvedVehiclePath = FRanCharacterAppearance::ResolveVehicleMeshPath(CurrentVehicleAsset, EffType);

		USkeletalMesh* SkelVeh = !ResolvedVehiclePath.IsEmpty() ? LoadObject<USkeletalMesh>(nullptr, *ResolvedVehiclePath) : nullptr;
		if (!SkelVeh && !AttVehiclePath.IsEmpty())
		{
			SkelVeh = LoadObject<USkeletalMesh>(nullptr, *AttVehiclePath);
		}

		if (SkelVeh && VehicleSkelMesh)
		{
			bUsingSkeletalVehicle = true;
			if (VehicleMesh)
			{
				VehicleMesh->SetVisibility(false, true);
			}
			// v4.9.1: Phase F VCF skeletal vehicles are baked at 18.5cm/DX -> 0.27x yields 5.00cm/DX matching character 5.03cm/DX!
			const float BaseVehScale = 0.27f;
			const float VehScale = (bHasAttBone && AttDef.Scale > 0.05f && AttDef.Scale <= 10.0f) ? (BaseVehScale * AttDef.Scale) : BaseVehScale;
			VehicleSkelMesh->SetSkeletalMesh(SkelVeh);
			VehicleSkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f) + (bHasAttBone ? AttDef.Offset : FVector::ZeroVector));
			VehicleSkelMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f) + (bHasAttBone ? AttDef.Rot : FRotator::ZeroRotator));
			VehicleSkelMesh->SetRelativeScale3D(FVector(VehScale));
			VehicleSkelMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			VehicleSkelMesh->SetVisibility(true, true);

			CurrentVehicleSkeletonStem = InferVehicleOrPetSkelStem(SkelVeh->GetPathName(), bHasAttBone ? &AttDef : nullptr, false);
			if (Net && !CurrentVehicleSkeletonStem.IsEmpty())
			{
				CurrentVehicleIdleAnim = LoadAnimClipFromRegistry(Net, CurrentVehicleSkeletonStem, 0, -1);
				if (!CurrentVehicleIdleAnim)
				{
					CurrentVehicleIdleAnim = LoadAnimClipFromRegistry(Net, CurrentVehicleSkeletonStem, 1, -1);
				}
				CurrentVehicleWalkAnim = LoadAnimClipFromRegistry(Net, CurrentVehicleSkeletonStem, 1, -1);
				CurrentVehicleRunAnim = LoadAnimClipFromRegistry(Net, CurrentVehicleSkeletonStem, 3, -1);
				if (!CurrentVehicleRunAnim)
				{
					CurrentVehicleRunAnim = CurrentVehicleWalkAnim;
				}
				CurrentVehicleBoosterAnim = LoadAnimClipFromRegistry(Net, CurrentVehicleSkeletonStem, 2, -1);
				if (!CurrentVehicleBoosterAnim)
				{
					CurrentVehicleBoosterAnim = CurrentVehicleRunAnim;
				}
			}

			UAnimSequence* InitVehAnim = bMoving
				? (CurrentVehicleRunAnim ? CurrentVehicleRunAnim.Get() : (CurrentVehicleWalkAnim ? CurrentVehicleWalkAnim.Get() : CurrentVehicleIdleAnim.Get()))
				: CurrentVehicleIdleAnim.Get();
			if (InitVehAnim)
			{
				VehicleSkelMesh->PlayAnimation(InitVehAnim, true);
				VehicleSkelMesh->SetPlayRate(1.0f);
				LastAppliedVehicleAnim = InitVehAnim;
				VehicleSkelMesh->TickAnimation(0.0f, false);
				VehicleSkelMesh->RefreshBoneTransforms();
			}
		}
		else
		{
			if (VehicleSkelMesh)
			{
				VehicleSkelMesh->SetVisibility(false, true);
			}
			if (VehicleMesh)
			{
				UStaticMesh* M = !ResolvedVehiclePath.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, *ResolvedVehiclePath) : nullptr;
				if (!M && !AttVehiclePath.IsEmpty())
				{
					M = LoadObject<UStaticMesh>(nullptr, *AttVehiclePath);
				}
				if (M)
				{
					VehicleMesh->EmptyOverrideMaterials();
					VehicleMesh->SetStaticMesh(M);
					const float VehScale = (bHasAttBone && AttDef.Scale > 0.05f && AttDef.Scale <= 10.0f) ? (0.54f * AttDef.Scale) : 0.54f;
					VehicleMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f) + (bHasAttBone ? AttDef.Offset : FVector::ZeroVector));
					VehicleMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f) + (bHasAttBone ? AttDef.Rot : FRotator::ZeroRotator));
					VehicleMesh->SetRelativeScale3D(FVector(VehScale));
				}
				else if (UStaticMesh* Fallback = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
				{
					VehicleMesh->SetStaticMesh(Fallback);
					VehicleMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f));
					VehicleMesh->SetRelativeScale3D(FVector(1.8f, 0.65f, 0.25f));
					ApplyMeshColor(VehicleMesh, FLinearColor(0.10f, 0.78f, 1.0f));
				}
				VehicleMesh->SetVisibility(true, true);
			}
		}
	}
	else
	{
		if (VehicleMesh)
		{
			VehicleMesh->SetVisibility(false, true);
		}
		if (VehicleSkelMesh)
		{
			VehicleSkelMesh->SetVisibility(false, true);
		}
	}

	if (VehicleThrusterLight)
	{
		VehicleThrusterLight->SetLightColor(bIsBoard ? FLinearColor(1.0f, 0.72f, 0.18f) : FLinearColor(0.15f, 0.85f, 1.0f));
		VehicleThrusterLight->SetVisibility(bVehicleMounted);
	}
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = bVehicleMounted ? 860.0f : 520.0f;
	}

	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		const float BaseZ = bVehicleMounted ? (bIsBoard ? -36.0f : -20.0f) : -52.0f;
		SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, BaseZ));
		UAnimSequence* TargetAnim = nullptr;
		if (bVehicleMounted)
		{
			AttackAnimTimer = 0.0f;
			TargetAnim = ResolveVehicleAnim(Net, bIsFemaleCharacter, EffType, bMoving ? TEXT("Run") : TEXT("Stay"), CurrentVehicleAsset);
		}
		else
		{
			TargetAnim = bMoving ? (WalkAnim ? WalkAnim.Get() : IdleAnim.Get()) : IdleAnim.Get();
		}
		if (TargetAnim)
		{
			SkelMesh->PlayAnimation(TargetAnim, true);
			SkelMesh->SetPlayRate(1.0f);
			LastAppliedAnim = TargetAnim;
			bIsPlayingWalk = bMoving;
			SkelMesh->TickAnimation(0.0f, false);
			SkelMesh->RefreshBoneTransforms();
		}
	}
	if (PcThaiNameplateWidget)
	{
		PcThaiNameplateWidget->SetRelativeLocation(FVector(0.0f, 0.0f, bVehicleMounted ? 78.0f : 68.0f));
	}
	bStyle3MagicCircleDirty = true;
	RefreshStyle3MagicCircle(true);
}

void ARanPlayerCharacter::ToggleVehicle(int32 StyleIdx)
{
	if (StyleIdx >= 0)
	{
		const int32 ClampedStyle = FMath::Clamp(StyleIdx, 0, 1);
		SetVehicleStateFromServer(true, (ClampedStyle == 0) ? 1 : 0, CurrentVehicleAsset);
	}
	else if (!bVehicleMounted)
	{
		const int32 NextType = (VehicleType >= 0) ? VehicleType : ((VehicleStyleIdx == 1) ? 0 : 1);
		SetVehicleStateFromServer(true, NextType, CurrentVehicleAsset);
	}
	else
	{
		SetVehicleStateFromServer(false, VehicleType, CurrentVehicleAsset);
	}
}

void ARanPlayerCharacter::ToggleWings()
{
	const FString SavedWingAsset = CurrentWingAsset;
	SetWingsFromPutOn(!bWingsEquipped, SavedWingAsset);
	CurrentWingAsset = SavedWingAsset;
}

void ARanPlayerCharacter::SetWingsFromPutOn(bool bActive, const FString& WingAsset)
{
	bWingsEquipped = bActive;
	CurrentWingAsset = bActive ? WingAsset : FString();
	if (!WingsMesh && !WingsSkelMesh)
	{
		return;
	}

	if (bWingsEquipped)
	{
		URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		if (CurrentWingAsset.IsEmpty() && Net)
		{
			FRanPutOnItemInfo WingEq;
			if (Net->GetEquippedPutOnItem(19, WingEq) && WingEq.IsValid())
			{
				const int32 EffM = (WingEq.DisguiseMainID >= 0 && WingEq.DisguiseSubID >= 0) ? WingEq.DisguiseMainID : WingEq.MainID;
				const int32 EffS = (WingEq.DisguiseMainID >= 0 && WingEq.DisguiseSubID >= 0) ? WingEq.DisguiseSubID : WingEq.SubID;
				const FString AssetFirst = Net->GetItemCpsAssetForGender(EffM, EffS, bIsFemaleCharacter);
				CurrentWingAsset = !AssetFirst.IsEmpty() ? AssetFirst : Net->GetItemCpsFileNameForGender(EffM, EffS, bIsFemaleCharacter);
			}
		}

		// v4.9.1: Try rigged .cps Wing SkeletalMesh FIRST (1:1 RAN back/hand alignment via SetLeaderPoseComponent)!
		const FString SkelWingPath = !CurrentWingAsset.IsEmpty()
			? FRanCharacterAppearance::ResolveCpsArmorMeshPath(CurrentWingAsset, bIsFemaleCharacter)
			: FString();
		if (USkeletalMesh* SkelWing = (!SkelWingPath.IsEmpty() && WingsSkelMesh) ? LoadObject<USkeletalMesh>(nullptr, *SkelWingPath) : nullptr)
		{
			if (IsCompatibleWithBaseSkeleton(SkelWing))
			{
				bUsingSkelWings = true;
				WingsSkelMesh->SetSkeletalMesh(SkelWing);
				WingsSkelMesh->SetLeaderPoseComponent(GetMesh());
				WingsSkelMesh->SetVisibility(true, true);
				if (WingsMesh) WingsMesh->SetVisibility(false, true);
				return;
			}
		}

		bUsingSkelWings = false;
		if (WingsSkelMesh) WingsSkelMesh->SetVisibility(false, true);
		if (!WingsMesh) return;

		FRanAttBoneDef AttDef;
		const bool bHasAttBone = ResolveAttBoneForSlot(Net, 19, -1, CurrentWingAsset, AttDef);
		FString ResolvedWingPath = FRanCharacterAppearance::ResolveWingMeshPath(CurrentWingAsset);
		if (bHasAttBone && ResolvedWingPath.Contains(TEXT("SM_RanWings_Phoenix")))
		{
			const FString AttPath = FRanCharacterAppearance::ResolveAttBoneMeshPath(Net, AttDef.Key, nullptr);
			if (!AttPath.IsEmpty())
			{
				ResolvedWingPath = AttPath;
			}
		}

		if (UStaticMesh* M = !ResolvedWingPath.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, *ResolvedWingPath) : nullptr)
		{
			const bool bIsLegacyPhoenix = ResolvedWingPath.Contains(TEXT("SM_RanWings_Phoenix"));
			const float WingScale = bIsLegacyPhoenix ? 0.36f : FRanCharacterAppearance::GetCustomStaticEquipmentScale(bIsFemaleCharacter);
			WingsMesh->EmptyOverrideMaterials();
			WingsMesh->SetStaticMesh(M);
			AttachWingsToSpineSocket();
			WingsMesh->SetWorldScale3D(FVector(WingScale));
			if (bHasAttBone && GetMesh())
			{
				const FName CurSock = WingsMesh->GetAttachSocketName();
				ApplyAttBoneToAttachedMesh(GetMesh(), WingsMesh, CurSock, WingsMesh->GetRelativeLocation(), FRanCharacterAppearance::GetBipedSpineUprightRotation(), WingScale, AttDef);
			}
			if (bIsLegacyPhoenix)
			{
				if (UMaterialInterface* GoldWingMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_Aura_Plus9_Gold.M_Aura_Plus9_Gold")))
				{
					const int32 NumWM = FMath::Max(1, WingsMesh->GetNumMaterials());
					for (int32 m = 0; m < NumWM; ++m)
					{
						WingsMesh->SetMaterial(m, GoldWingMat);
					}
				}
			}
		}
		else if (UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")))
		{
			WingsMesh->SetStaticMesh(Cone);
			AttachWingsToSpineSocket();
			WingsMesh->SetWorldScale3D(FVector(0.22f, 1.65f, 0.95f));
			ApplyMeshColor(WingsMesh, FLinearColor(1.0f, 0.52f, 0.10f));
		}
		WingsMesh->SetVisibility(true, true);
	}
	else
	{
		bUsingSkelWings = false;
		if (WingsSkelMesh) WingsSkelMesh->SetVisibility(false, true);
		if (WingsMesh) WingsMesh->SetVisibility(false, true);
	}
}

void ARanPlayerCharacter::SetPetActiveFromServer(bool bActive, int32 PetType)
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	FString StemToUse = CurrentPetAssetStem;
	if (bActive && StemToUse.IsEmpty() && PetType >= 0)
	{
		StemToUse = FString::Printf(TEXT("pet_%02d"), PetType + 1);
	}
	SetPetVisualFromServer(bActive, PetType, StemToUse, Net);
}

void ARanPlayerCharacter::SetPetVisualFromServer(bool bActive, int32 PetType, const FString& ChfOrAssetStem, const URanNetBridgeSubsystem* Net)
{
	if (!Net && GetGameInstance())
	{
		Net = GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>();
	}

	bPetActive = bActive;
	CurrentPetType = PetType;
	if (!ChfOrAssetStem.IsEmpty())
	{
		CurrentPetAssetStem = ChfOrAssetStem;
	}

	if (!bPetActive)
	{
		bUsingSkeletalPet = false;
		CurrentPetAttOffset = FVector::ZeroVector;
		CurrentPetGroundBaseZ = -52.0f;
		CurrentPetIdleAnim = nullptr;
		CurrentPetWalkAnim = nullptr;
		LastAppliedPetAnim = nullptr;
		if (PetMesh)
		{
			PetMesh->SetVisibility(false, true);
		}
		if (PetSkelMesh)
		{
			PetSkelMesh->SetVisibility(false, true);
		}
		return;
	}

	FRanAttBoneDef AttDef;
	const bool bHasAttBone = (Net != nullptr && !ChfOrAssetStem.IsEmpty() && Net->ResolveAttBoneAsset(ChfOrAssetStem, AttDef));
	FString PetMeshPath = FRanCharacterAppearance::ResolvePetMeshPath(ChfOrAssetStem);
	if (bHasAttBone && PetMeshPath.Contains(TEXT("SM_RanPet_Cat")))
	{
		const FString AttPath = FRanCharacterAppearance::ResolveAttBoneMeshPath(Net, AttDef.Key, nullptr);
		if (!AttPath.IsEmpty())
		{
			PetMeshPath = AttPath;
		}
	}

	USkeletalMesh* SkelPet = !PetMeshPath.IsEmpty() ? LoadObject<USkeletalMesh>(nullptr, *PetMeshPath) : nullptr;
	if (SkelPet && PetSkelMesh)
	{
		bUsingSkeletalPet = true;
		if (PetMesh)
		{
			PetMesh->SetVisibility(false, true);
		}
		CurrentPetAttOffset = bHasAttBone ? AttDef.Offset : FVector::ZeroVector;
		const float PetScale = (bHasAttBone && AttDef.Scale > 0.05f && AttDef.Scale <= 10.0f) ? (0.54f * AttDef.Scale) : 0.54f;
		PetSkelMesh->SetSkeletalMesh(SkelPet);
		PetSkelMesh->SetRelativeLocation(FVector(-45.0f, 75.0f, -52.0f) + CurrentPetAttOffset);
		PetSkelMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f) + (bHasAttBone ? AttDef.Rot : FRotator::ZeroRotator));
		PetSkelMesh->SetRelativeScale3D(FVector(PetScale));
		PetSkelMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		PetSkelMesh->SetVisibility(true, true);

		CurrentPetSkeletonStem = InferVehicleOrPetSkelStem(SkelPet->GetPathName(), bHasAttBone ? &AttDef : nullptr, true);
		if (CurrentPetSkeletonStem.IsEmpty() && Net && !ChfOrAssetStem.IsEmpty())
		{
			CurrentPetSkeletonStem = Net->GetCrowSkeletonStemByChf(ChfOrAssetStem);
		}

		CurrentPetIdleAnim = nullptr;
		CurrentPetWalkAnim = nullptr;
		LastAppliedPetAnim = nullptr;
		// v4.9.2: Prefer rigged mesh's own verified local Idle/Walk clips FIRST (matching CrowsRigged/Pets skeletons, preventing T-pose!)
		CurrentPetIdleAnim = FRanNpcAnimHelper::LoadEntityClip(SkelPet, TEXT("Idle"));
		CurrentPetWalkAnim = FRanNpcAnimHelper::LoadEntityClip(SkelPet, TEXT("Walk"));
		if (Net && !CurrentPetSkeletonStem.IsEmpty())
		{
			if (!CurrentPetIdleAnim)
			{
				UAnimSequence* Cand = LoadAnimClipFromRegistry(Net, CurrentPetSkeletonStem, 0, -1);
				if (Cand && Cand->GetSkeleton() == SkelPet->GetSkeleton()) CurrentPetIdleAnim = Cand;
			}
			if (!CurrentPetIdleAnim)
			{
				UAnimSequence* Cand = LoadAnimClipFromRegistry(Net, CurrentPetSkeletonStem, 1, -1);
				if (Cand && Cand->GetSkeleton() == SkelPet->GetSkeleton()) CurrentPetIdleAnim = Cand;
			}
			if (!CurrentPetWalkAnim)
			{
				UAnimSequence* Cand = LoadAnimClipFromRegistry(Net, CurrentPetSkeletonStem, 2, -1);
				if (Cand && Cand->GetSkeleton() == SkelPet->GetSkeleton()) CurrentPetWalkAnim = Cand;
			}
			if (!CurrentPetWalkAnim)
			{
				UAnimSequence* Cand = LoadAnimClipFromRegistry(Net, CurrentPetSkeletonStem, 3, -1);
				if (Cand && Cand->GetSkeleton() == SkelPet->GetSkeleton()) CurrentPetWalkAnim = Cand;
			}
		}

		const bool bMoving = GetVelocity().Size2D() > 25.0f;
		UAnimSequence* InitPetAnim = (bMoving && CurrentPetWalkAnim) ? CurrentPetWalkAnim.Get() : CurrentPetIdleAnim.Get();
		if (InitPetAnim)
		{
			PetSkelMesh->PlayAnimation(InitPetAnim, true);
			PetSkelMesh->SetPlayRate(1.0f);
			LastAppliedPetAnim = InitPetAnim;
			PetSkelMesh->TickAnimation(0.0f, false);
			PetSkelMesh->RefreshBoneTransforms();
		}
		// Normalize rigged Crow/Pet orientation & ground placement relative to capsule floor (-52cm)
		CurrentPetGroundBaseZ = -52.0f;
		const FBoxSphereBounds PetBounds = PetSkelMesh->CalcBounds(FTransform::Identity);
		const float PetMinZ = PetBounds.Origin.Z - PetBounds.BoxExtent.Z;
		const float PetHeight = PetBounds.BoxExtent.Z * 2.0f;
		if (PetHeight > 5.0f)
		{
			// Keep pets compact (~45-85cm tall) and grounded nicely beside the player
			float ClampedScale = PetScale;
			if (PetHeight * PetScale > 105.0f)
			{
				ClampedScale = 72.0f / PetHeight;
			}
			else if (PetHeight * PetScale < 26.0f)
			{
				ClampedScale = 42.0f / PetHeight;
			}
			PetSkelMesh->SetRelativeScale3D(FVector(ClampedScale));
			CurrentPetGroundBaseZ = FMath::Clamp(-52.0f - (PetMinZ * ClampedScale), -92.0f, -20.0f);
			PetSkelMesh->SetRelativeLocation(FVector(-45.0f, 75.0f, CurrentPetGroundBaseZ) + CurrentPetAttOffset);
		}
		return;
	}

	bUsingSkeletalPet = false;
	CurrentPetIdleAnim = nullptr;
	CurrentPetWalkAnim = nullptr;
	LastAppliedPetAnim = nullptr;
	if (PetSkelMesh)
	{
		PetSkelMesh->SetVisibility(false, true);
	}
	if (PetMesh)
	{
		if (UStaticMesh* M = !PetMeshPath.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, *PetMeshPath) : nullptr)
		{
			PetMesh->SetStaticMesh(M);
			PetMesh->SetRelativeScale3D(FVector(1.0f));
		}
		else if (UStaticMesh* FallbackCat = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RanChars/Accessories/SM_RanPet_Cat.SM_RanPet_Cat")))
		{
			PetMesh->SetStaticMesh(FallbackCat);
			PetMesh->SetRelativeScale3D(FVector(1.0f));
		}
		else if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
		{
			PetMesh->SetStaticMesh(Sphere);
			PetMesh->SetRelativeScale3D(FVector(0.36f));
			ApplyMeshColor(PetMesh, FLinearColor(0.95f, 0.82f, 0.30f));
		}
		PetMesh->SetVisibility(true, true);
	}
}

void ARanPlayerCharacter::UpdateLocalNameplate(const FString& InCharName, int32 InClubID, int32 InMarkVer, URanNetBridgeSubsystem* Net, bool bShowNameplate, int32 InMMR, bool bInRankName, bool bInRankMark)
{
	CachedNameplateCharName = InCharName;
	CachedNameplateClubID = InClubID;
	CachedNameplateMarkVer = InMarkVer;
	CachedNameplateMMR = InMMR;
	bCachedNameplateRankName = bInRankName;
	bCachedNameplateRankMark = bInRankMark;

	if (!PcThaiNameplateWidget)
	{
		return;
	}

	if (!Net && GetGameInstance())
	{
		Net = GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>();
	}

	if (!LocalNameplateText.IsValid())
	{
		FSlateFontInfo FontInfo = FCoreStyle::GetDefaultFontStyle("Regular", 9);
		if (ARanPlayerController* PC = Cast<ARanPlayerController>(GetController()))
		{
			FontInfo = PC->GetThaiFont(9);
		}
		const FSlateBrush* WBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
		PcThaiNameplateWidget->SetSlateWidget(
			SNew(SBorder)
			.BorderImage(WBrush)
			.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f))
			.Padding(FMargin(2.0f, 1.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 3.0f, 0.0f)
				[
					SAssignNew(LocalRankBadgeBox, SBox)
					.WidthOverride(16.0f)
					.HeightOverride(16.0f)
					.Visibility(EVisibility::Collapsed)
					[
						SAssignNew(LocalRankBadgeImage, SImage)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SAssignNew(LocalRankNameText, STextBlock)
					.Font(FontInfo)
					.Text(FText::GetEmpty())
					.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.86f, 0.35f, 1.0f)))
					.Justification(ETextJustify::Center)
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
					.Visibility(EVisibility::Collapsed)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SAssignNew(LocalEmblemBox, SBox)
					.WidthOverride(16.0f)
					.HeightOverride(11.0f)
					.Visibility(EVisibility::Collapsed)
					[
						SAssignNew(LocalEmblemImage, SImage)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SAssignNew(LocalNameplateText, STextBlock)
					.Font(FontInfo)
					.Text(FText::FromString(InCharName))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.98f, 1.0f, 1.0f)))
					.Justification(ETextJustify::Center)
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
				]
			]
		);
	}

	if (LocalNameplateText.IsValid())
	{
		LocalNameplateText->SetText(FText::FromString(InCharName));
	}

	int32 RankIdx = 0;
	FString RankName;
	FString BadgePath;
	if (!Net || !Net->GetRankInfoForMMR(InMMR, RankIdx, RankName, BadgePath))
	{
		static constexpr int32 GFallbackMinMMR[10] = { 0, 3000, 4800, 6800, 9000, 11400, 13400, 15600, 17800, 20000 };
		static const TCHAR* GFallbackRankNames[10] = {
			TEXT("Beginner"), TEXT("Trainee"), TEXT("Amatuer"), TEXT("Hustler"), TEXT("Veterean"),
			TEXT("SemiPro"), TEXT("Professional"), TEXT("Master"), TEXT("Legend"), TEXT("Immortal")
		};
		for (int32 i = 9; i >= 0; --i)
		{
			if (InMMR >= GFallbackMinMMR[i])
			{
				RankIdx = i;
				break;
			}
		}
		RankName = GFallbackRankNames[RankIdx];
		BadgePath = FRanCharacterAppearance::ResolveRankBadgePath(RankIdx, false);
	}

	if (LocalRankBadgeBox.IsValid() && LocalRankBadgeImage.IsValid())
	{
		const bool bShowBadge = (bInRankMark || InMMR > 0) && !BadgePath.IsEmpty();
		UTexture2D* RankTex = bShowBadge
			? (Net ? Net->LoadOrGetCachedRankTexture(BadgePath) : LoadObject<UTexture2D>(nullptr, *BadgePath))
			: nullptr;
		if (RankTex)
		{
			LocalRankBadgeTextureHold.Reset(RankTex);
			LocalRankBadgeBrushHold = MakeShared<FSlateBrush>();
			LocalRankBadgeBrushHold->SetResourceObject(RankTex);
			LocalRankBadgeBrushHold->ImageSize = FVector2D(16.0f, 16.0f);
			LocalRankBadgeBrushHold->DrawAs = ESlateBrushDrawType::Image;
			LocalRankBadgeImage->SetImage(LocalRankBadgeBrushHold.Get());
			LocalRankBadgeBox->SetVisibility(EVisibility::Visible);
		}
		else
		{
			LocalRankBadgeTextureHold.Reset();
			LocalRankBadgeBrushHold.Reset();
			LocalRankBadgeBox->SetVisibility(EVisibility::Collapsed);
		}
	}

	if (LocalRankNameText.IsValid())
	{
		if (bInRankName && !RankName.IsEmpty())
		{
			LocalRankNameText->SetText(FText::FromString(RankName + TEXT(" ")));
			LocalRankNameText->SetVisibility(EVisibility::Visible);
		}
		else
		{
			LocalRankNameText->SetText(FText::GetEmpty());
			LocalRankNameText->SetVisibility(EVisibility::Collapsed);
		}
	}

	LocalEmblemBrushHold = (InClubID > 0)
		? FRanClubEmblemManager::Get().GetOrRequestEmblemBrush(InClubID, InMarkVer, Net)
		: nullptr;
	if (LocalEmblemImage.IsValid() && LocalEmblemBox.IsValid())
	{
		if (LocalEmblemBrushHold.IsValid())
		{
			LocalEmblemImage->SetImage(LocalEmblemBrushHold.Get());
			LocalEmblemBox->SetVisibility(EVisibility::Visible);
		}
		else
		{
			LocalEmblemBox->SetVisibility(EVisibility::Collapsed);
		}
	}

	PcThaiNameplateWidget->SetVisibility(bShowNameplate && !bPhotoModeActive && !InCharName.IsEmpty(), true);
}

void ARanPlayerCharacter::TogglePet()
{
	SetPetActiveFromServer(!bPetActive, 0);
}

void ARanPlayerCharacter::SetClassMesh(int32 ClassIdx)
{
	// Step 4 + v3.2.0: Male (SKM_RanPlayer_Master) or Female (SKM_RanPlayer_Female) per-weapon .bin clips + Face/Hair/Dual-hand sockets
	const FRanWeaponGripSpec& Grip = FRanCharacterAppearance::GetWeaponGripSpec(ClassIdx);

	const TCHAR* MeshStem = bIsFemaleCharacter ? TEXT("SKM_RanPlayer_Female") : TEXT("SKM_RanPlayer_Master");
	const FString BaseFolder = FString::Printf(TEXT("/Game/RanChars/PlayerV2/%s/%s/SkeletalMeshes/"), MeshStem, MeshStem);
	USkeletalMesh* MasterMesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%s%s.%s"), *BaseFolder, MeshStem, MeshStem));
	if (!MasterMesh && bIsFemaleCharacter)
	{
		MeshStem = TEXT("SKM_RanPlayer_Master");
		MasterMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_Master.SKM_RanPlayer_Master"));
	}
	if (!MasterMesh || !GetMesh()) return;

	if (GetMesh()->GetSkeletalMeshAsset() != MasterMesh)
	{
		GetMesh()->SetSkeletalMesh(MasterMesh);
	}
	GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f));
	GetMesh()->SetRelativeScale3D(FVector(bIsFemaleCharacter ? 0.52f : 0.54f));

	const TCHAR* Pref = Grip.AnimPrefix ? Grip.AnimPrefix : TEXT("Sword");
	const FString AnimDir = FString::Printf(TEXT("/Game/RanChars/PlayerV2/%s/%s/SkeletalMeshes/"), MeshStem, MeshStem);
	auto LoadWeaponClip = [&](const TCHAR* Suffix) -> UAnimSequence*
	{
		const FString ClipName = FString::Printf(TEXT("%s%s_%s"), MeshStem, Pref, Suffix);
		const FString FullPath = FString::Printf(TEXT("%s%s.%s"), *AnimDir, *ClipName, *ClipName);
		if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *FullPath))
		{
			return Seq;
		}
		if (bIsFemaleCharacter)
		{
			const FString MaleFallback = FString::Printf(
				TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_Master%s_%s.SKM_RanPlayer_Master%s_%s"),
				Pref, Suffix, Pref, Suffix);
			return LoadObject<UAnimSequence>(nullptr, *MaleFallback);
		}
		return nullptr;
	};

	// v4.9.2: Resolve ALL 29 authentic Juver2010 EMANI_SUBTYPE weapon stances from AnimClipRegistry.tsv first!
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	int32 EffAniSub = CurrentAniSubType;
	if (EffAniSub < 0)
	{
		switch (FMath::Clamp(ClassIdx, 0, 6))
		{
		case 0: EffAniSub = 15; break; // AN_SUB_GAUNT (Brawler)
		case 1: EffAniSub = 1;  break; // AN_SUB_ONEHSWORD (Swordsman)
		case 2: EffAniSub = 6;  break; // AN_SUB_BOW (Archer)
		case 3: EffAniSub = 10; break; // AN_SUB_STICK (Shaman)
		case 4: EffAniSub = 19; break; // AN_SUB_GUN (Gunner)
		case 5: EffAniSub = 20; break; // AN_SUB_SCYTHE (Assassin/Scythe)
		case 6: EffAniSub = 4;  break; // AN_SUB_DAGGER (Dagger)
		default: EffAniSub = 0; break;
		}
	}
	const FString SkelStem = bIsFemaleCharacter ? TEXT("b_w") : TEXT("b_m");
	const TCHAR* UnarmedStay = bIsFemaleCharacter ? TEXT("a_w_00_stay") : TEXT("a_m_00_stay");
	const TCHAR* UnarmedWalk = bIsFemaleCharacter ? TEXT("a_w_00_walk") : TEXT("a_m_00_walk");
	const TCHAR* UnarmedRun  = bIsFemaleCharacter ? TEXT("a_w_00_run")  : TEXT("a_m_00_run");
	auto LoadAuthenticClip = [&](int32 MainType, const TCHAR* UnarmedStem) -> UAnimSequence*
	{
		if (!Net) return nullptr;
		UAnimSequence* Seq = nullptr;
		if (EffAniSub == 0 && UnarmedStem && UnarmedStem[0] != 0)
		{
			const FString DirectPath = FString::Printf(
				TEXT("/Game/RanChars/PlayerV2/Anims/%s/A_%s.A_%s"),
				bIsFemaleCharacter ? TEXT("Female") : TEXT("Male"),
				UnarmedStem, UnarmedStem);
			Seq = LoadObject<UAnimSequence>(nullptr, *DirectPath);
		}
		if (!Seq && EffAniSub > 0)
		{
			Seq = LoadAnimClipFromRegistry(Net, SkelStem, MainType, EffAniSub);
		}
		if (Seq && MasterMesh && Seq->GetSkeleton() == MasterMesh->GetSkeleton())
		{
			return Seq;
		}
		return nullptr;
	};

	if (UAnimSequence* AuthIdle = LoadAuthenticClip(0, UnarmedStay)) IdleAnim = AuthIdle;
	else if (UAnimSequence* LegIdle = LoadWeaponClip(TEXT("Idle")))  IdleAnim = LegIdle;

	WalkAnim = LoadAuthenticClip(2, UnarmedWalk);
	if (!WalkAnim) WalkAnim = LoadWeaponClip(TEXT("Walk"));
	if (!WalkAnim) WalkAnim = IdleAnim;

	RunAnim = LoadAuthenticClip(3, UnarmedRun);
	if (!RunAnim) RunAnim = LoadWeaponClip(TEXT("Run"));
	if (!RunAnim) RunAnim = WalkAnim;

	HitAnim = LoadWeaponClip(TEXT("Hit"));

	if (UAnimSequence* AuthAtk = LoadAuthenticClip(4, nullptr))
	{
		AttackAnim  = AuthAtk;
		Attack2Anim = AuthAtk;
		Attack3Anim = AuthAtk;
	}
	else
	{
		if (UAnimSequence* LegAtk = LoadWeaponClip(TEXT("Attack"))) AttackAnim = LegAtk;
		Attack2Anim = LoadWeaponClip(TEXT("Attack2"));
		if (!Attack2Anim) Attack2Anim = AttackAnim;
		Attack3Anim = LoadWeaponClip(TEXT("Attack3"));
		if (!Attack3Anim) Attack3Anim = Attack2Anim;
	}

	// v4.9.3: Strictly separate per-class skill fallback animations by EMANI_MAINTYPE — NEVER cross-load Gunner(26) onto Brawler(9) or vice versa!
	auto LoadSkillClipPair = [&](int32 SkillMain, int32 SkillSub) -> UAnimSequence*
	{
		if (!Net) return nullptr;
		UAnimSequence* Seq = LoadAnimClipFromRegistry(Net, SkelStem, SkillMain, SkillSub);
		return (Seq && MasterMesh && Seq->GetSkeleton() == MasterMesh->GetSkeleton()) ? Seq : nullptr;
	};
	int32 DefSkillMain = 16;
	int32 DefSkillSub1 = 0, DefSkillSub2 = 10, DefSkillSub3 = 17;
	switch (FMath::Clamp(ClassIdx, 0, 6))
	{
	case 0: DefSkillMain = 9;  DefSkillSub1 = 0;  DefSkillSub2 = 25; DefSkillSub3 = 32; break; // Brawler (AN_SKILL_A: fs_backbo/boong/santa)
	case 1: DefSkillMain = 16; DefSkillSub1 = 0;  DefSkillSub2 = 10; DefSkillSub3 = 17; break; // Swordsman (AN_SKILL_B: ks_2dan/gumkyuck/hoeori)
	case 2: DefSkillMain = 17; DefSkillSub1 = 17; DefSkillSub2 = 4;  DefSkillSub3 = 10; break; // Archer (AN_SKILL_C: as_whayumsa/hyulgi/sooho)
	case 3: DefSkillMain = 18; DefSkillSub1 = 20; DefSkillSub2 = 22; DefSkillSub3 = 27; break; // Shaman (AN_SKILL_D: ss_junkyuck/manwal/walyong)
	case 4: DefSkillMain = 26; DefSkillSub1 = 4;  DefSkillSub2 = 5;  DefSkillSub3 = 6;  break; // Gunner (AN_SKILL_F: sc01_asid/slow/tearbomb)
	case 5: DefSkillMain = 27; DefSkillSub1 = 0;  DefSkillSub2 = 7;  DefSkillSub3 = 10; break; // Scythe/Tricker (AN_SKILL_G: dw_julgae/byukcham/sohon)
	case 6: DefSkillMain = 27; DefSkillSub1 = 0;  DefSkillSub2 = 4;  DefSkillSub3 = 2;  break; // Assassin (AN_SKILL_G: dw_julgae/daemyun/yojul)
	default: break;
	}
	UAnimSequence* AuthSkill1 = LoadSkillClipPair(DefSkillMain, DefSkillSub1);
	UAnimSequence* AuthSkill2 = LoadSkillClipPair(DefSkillMain, DefSkillSub2);
	UAnimSequence* AuthSkill3 = LoadSkillClipPair(DefSkillMain, DefSkillSub3);
	if (AuthSkill1)
	{
		SkillAnim  = AuthSkill1;
		Skill2Anim = AuthSkill2 ? AuthSkill2 : AuthSkill1;
		Skill3Anim = AuthSkill3 ? AuthSkill3 : Skill2Anim.Get();
	}
	else
	{
		SkillAnim = LoadWeaponClip(TEXT("Skill"));
		if (!SkillAnim) SkillAnim = AttackAnim;
		Skill2Anim  = LoadWeaponClip(TEXT("Skill2"));
		if (!Skill2Anim) Skill2Anim = SkillAnim;
		Skill3Anim  = LoadWeaponClip(TEXT("Skill3"));
		if (!Skill3Anim) Skill3Anim = Skill2Anim;
	}

	const int32 EffType = (VehicleType >= 0) ? VehicleType : (VehicleStyleIdx == 1 ? 0 : 1);
	const float BaseZ = bVehicleMounted ? (EffType == 0 ? -42.0f : -34.0f) : -52.0f;
	GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, BaseZ));

	UAnimSequence* InitialClip = bVehicleMounted
		? ResolveVehicleAnim(Net, bIsFemaleCharacter, EffType, TEXT("Stay"), CurrentVehicleAsset)
		: IdleAnim.Get();
	if (InitialClip)
	{
		GetMesh()->PlayAnimation(InitialClip, true);
		LastAppliedAnim = InitialClip;
		bIsPlayingWalk = false;
		GetMesh()->TickAnimation(0.0f, false);
		GetMesh()->RefreshBoneTransforms();
	}
	if (EquippedWeaponMesh)
	{
		const FName BaseHandSocket(Grip.bPrimaryLeftHand ? TEXT("Bip01_L_Hand") : TEXT("Bip01_R_Hand"));
		const FName WantedSocket = (CurrentWeaponClassIdx == 2) ? ResolveBowAttachSocket(GetMesh(), BaseHandSocket) : BaseHandSocket;
		const FName HandSocket = GetMesh()->DoesSocketExist(WantedSocket) ? WantedSocket : FName(NAME_None);
		EquippedWeaponMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, HandSocket);
		EquippedWeaponMesh->SetUsingAbsoluteScale(true);
	}
	if (EquippedWeaponMeshL)
	{
		const TCHAR* OffHandName = Grip.bPrimaryLeftHand ? TEXT("Bip01_R_Hand") : TEXT("Bip01_L_Hand");
		const FName LeftSocket = GetMesh()->DoesSocketExist(OffHandName) ? FName(OffHandName) : FName(NAME_None);
		EquippedWeaponMeshL->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, LeftSocket);
		EquippedWeaponMeshL->SetUsingAbsoluteScale(true);
	}
	AttachHeadGearToHeadBone();
	AttachWingsToSpineSocket();
	USkeletalMeshComponent* Slots[11] = {
		FaceMesh.Get(), HairMesh.Get(),
		ArmorUpperMesh.Get(), ArmorLowerMesh.Get(), ArmorHandMesh.Get(), ArmorFootMesh.Get(), ArmorCostumeMesh.Get(),
		HeadGearSkelMesh.Get(), WeaponSkelMeshR.Get(), WeaponSkelMeshL.Get(), WingsSkelMesh.Get()
	};
	for (USkeletalMeshComponent* S : Slots)
	{
		if (S == WeaponSkelMeshR.Get() && bSkelWeaponRAttachedToSocket && S && S->GetSkeletalMeshAsset())
		{
			AttachBowSkelMeshToHandOrWhal(GetMesh(), S, S->GetSkeletalMeshAsset(), bIsFemaleCharacter, bUsingSkelWeaponR && bWeaponVisibleDesired);
			continue;
		}
		if (S && S->GetSkeletalMeshAsset() && IsCompatibleWithBaseSkeleton(S->GetSkeletalMeshAsset()))
		{
			S->SetLeaderPoseComponent(GetMesh());
		}
		else if (S && S->GetSkeletalMeshAsset())
		{
			S->SetLeaderPoseComponent(nullptr);
			S->SetVisibility(false, true);
		}
	}
	FRanCharacterAppearance::SetBaseFaceHairSectionsVisible(
		GetMesh(),
		!(FaceMesh && FaceMesh->IsVisible() && FaceMesh->GetSkeletalMeshAsset()),
		!(HairMesh && HairMesh->IsVisible() && HairMesh->GetSkeletalMeshAsset()));
	ApplyCharacterShadowQuality(CachedShadowQualityTier);
}

void ARanPlayerCharacter::SetWeaponAniSubType(int32 AniSubType)
{
	if (CurrentAniSubType == AniSubType)
	{
		return;
	}
	CurrentAniSubType = AniSubType;
	SetClassMesh(CurrentWeaponClassIdx);
}

void ARanPlayerCharacter::SetWeaponType(int32 ClassIdx)
{
	CurrentWeaponClassIdx = FMath::Clamp(ClassIdx, 0, 6);
	SetClassMesh(CurrentWeaponClassIdx);
	if (!EquippedWeaponMesh) return;

	// Reset skeletal weapon override when switching to fallback archetype mesh
	bUsingSkelWeaponR = false;
	bSkelWeaponRAttachedToSocket = false;
	if (WeaponSkelMeshR)
	{
		ResetSkelWeaponSlotToLeaderPose(GetMesh(), WeaponSkelMeshR, nullptr, false);
	}

	const FRanWeaponGripSpec& Grip = FRanCharacterAppearance::GetWeaponGripSpec(CurrentWeaponClassIdx, bIsFemaleCharacter);
	UStaticMesh* TargetMesh = nullptr;
	bool bIsHeroWeapon = false;
	const FString HeroWeaponPath = FRanCharacterAppearance::ResolveHeroWeaponMeshPath(CurrentWeaponClassIdx);
	if (!HeroWeaponPath.IsEmpty())
	{
		TargetMesh = LoadObject<UStaticMesh>(nullptr, *HeroWeaponPath);
		bIsHeroWeapon = (TargetMesh != nullptr);
	}
	if (!TargetMesh)
	{
		TargetMesh = WeaponMeshSword;
		switch (CurrentWeaponClassIdx)
		{
		case 0: if (WeaponMeshGlove)  TargetMesh = WeaponMeshGlove;  break;
		case 1: if (WeaponMeshSword)  TargetMesh = WeaponMeshSword;  break;
		case 2: if (WeaponMeshBow)    TargetMesh = WeaponMeshBow;    break;
		case 3: if (WeaponMeshStaff)  TargetMesh = WeaponMeshStaff;  break;
		case 4: if (WeaponMeshGun)    TargetMesh = WeaponMeshGun;    break;
		case 5: if (WeaponMeshScythe) TargetMesh = WeaponMeshScythe; break;
		case 6: if (WeaponMeshDagger) TargetMesh = WeaponMeshDagger; break;
		default: break;
		}
	}
	if (!TargetMesh && Grip.MeshPath)
	{
		TargetMesh = LoadObject<UStaticMesh>(nullptr, Grip.MeshPath);
	}

	const float EffScale = bIsHeroWeapon ? Grip.HeroWorldScale : Grip.WorldScale;
	const bool bWasVisible = bWeaponVisibleDesired || EquippedWeaponMesh->IsVisible();
	const FName BaseHandSock = Grip.bPrimaryLeftHand ? FName(TEXT("Bip01_L_Hand")) : FName(TEXT("Bip01_R_Hand"));
	const FName PrimarySocket = (CurrentWeaponClassIdx == 2) ? ResolveBowAttachSocket(GetMesh(), BaseHandSock) : BaseHandSock;
	const FRotator PrimaryRot = Grip.bPrimaryLeftHand ? Grip.LeftRelRotation : Grip.RightRelRotation;
	const FVector PrimaryGripPt = Grip.bPrimaryLeftHand ? Grip.LeftGripPointCm : Grip.RightGripPointCm;
	const FVector PrimaryPalmOff = Grip.bPrimaryLeftHand ? Grip.LeftPalmOffsetCm : Grip.RightPalmOffsetCm;

	if (TargetMesh)
	{
		EquippedWeaponMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, PrimarySocket);
		const FVector RelLocR = FRanCharacterAppearance::ComputeHandRelativeLocation(
			GetMesh(), PrimarySocket, PrimaryRot, PrimaryGripPt, EffScale, PrimaryPalmOff);
		EquippedWeaponMesh->EmptyOverrideMaterials();
		WeaponAuraDynMat = nullptr;
		EquippedWeaponMesh->SetStaticMesh(TargetMesh);
		EquippedWeaponMesh->SetRelativeLocation(RelLocR);
		EquippedWeaponMesh->SetRelativeRotation(PrimaryRot);
		EquippedWeaponMesh->SetUsingAbsoluteScale(true);
		EquippedWeaponMesh->SetWorldScale3D(FVector(EffScale));
		EquippedWeaponMesh->SetVisibility(bWasVisible, true);
	}

	bLeftHandWeaponActive = Grip.bDefaultDualWield;
	if (EquippedWeaponMeshL && TargetMesh)
	{
		const FName OffSocket = Grip.bPrimaryLeftHand ? FName(TEXT("Bip01_R_Hand")) : FName(TEXT("Bip01_L_Hand"));
		EquippedWeaponMeshL->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, OffSocket);
		const FVector RelLocL = FRanCharacterAppearance::ComputeHandRelativeLocation(
			GetMesh(), OffSocket, Grip.LeftRelRotation, Grip.LeftGripPointCm, EffScale, Grip.LeftPalmOffsetCm);
		EquippedWeaponMeshL->SetStaticMesh(TargetMesh);
		EquippedWeaponMeshL->SetRelativeLocation(RelLocL);
		EquippedWeaponMeshL->SetRelativeRotation(Grip.LeftRelRotation);
		EquippedWeaponMeshL->SetUsingAbsoluteScale(true);
		EquippedWeaponMeshL->SetWorldScale3D(FVector(EffScale));
		EquippedWeaponMeshL->SetVisibility(bWasVisible && bLeftHandWeaponActive, true);
	}

	// Re-apply active upgrade glow aura on the newly equipped weapon
	SetWeaponUpgradeAura(CurrentWeaponUpgradeGrade);
}

void ARanPlayerCharacter::SetCustomWeaponMesh(const FString& GearAssetName, int32 WeaponArchetypeOverride)
{
	if (GearAssetName.IsEmpty() || !GetMesh()) return;
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	// v4.9.1: Check FIRST if this is a rigged .cps Weapon SkeletalMesh (1:1 RAN exact hand/angle/size via SetLeaderPoseComponent or Bow socket)!
	const FString SkelWeapPath = FRanCharacterAppearance::ResolveCpsArmorMeshPath(GearAssetName, bIsFemaleCharacter);
	if (USkeletalMesh* SkelWeap = (!SkelWeapPath.IsEmpty() && WeaponSkelMeshR) ? LoadObject<USkeletalMesh>(nullptr, *SkelWeapPath) : nullptr)
	{
		if (IsCompatibleWithBaseSkeleton(SkelWeap))
		{
			bUsingSkelWeaponR = true;
			const bool bIsBowCps = IsBowWeaponTokenOrArchetype(
				(WeaponArchetypeOverride >= 0) ? WeaponArchetypeOverride : CurrentWeaponClassIdx,
				GearAssetName + TEXT(" ") + SkelWeapPath);
			if (bIsBowCps)
			{
				bSkelWeaponRAttachedToSocket = true;
				AttachBowSkelMeshToHandOrWhal(GetMesh(), WeaponSkelMeshR, SkelWeap, bIsFemaleCharacter, true);
			}
			else
			{
				bSkelWeaponRAttachedToSocket = false;
				ResetSkelWeaponSlotToLeaderPose(GetMesh(), WeaponSkelMeshR, SkelWeap, true);
			}
			bWeaponVisibleDesired = true;
			if (EquippedWeaponMesh) EquippedWeaponMesh->SetVisibility(false, true);
			if (WeaponAuraShellMesh) WeaponAuraShellMesh->SetVisibility(false, true);
			// v4.9.2: Hide any fallback Hero off-hand clone (e.g. SM_RanHeroWeapon_Glove on Brawler) unless explicit left weapon is set!
			if (!bUsingSkelWeaponL && EquippedWeaponMeshL)
			{
				EquippedWeaponMeshL->SetVisibility(false, true);
				bLeftHandWeaponActive = false;
			}
			SetWeaponUpgradeAura(CurrentWeaponUpgradeGrade);
			return;
		}
	}

	if (!EquippedWeaponMesh) return;
	FRanAttBoneDef AttDef;
	const bool bHasAttBone = ResolveAttBoneForSlot(Net, 5, 11, GearAssetName, AttDef);
	FString MeshPath = FRanCharacterAppearance::ResolveWeaponSkinMeshPath(GearAssetName);
	if (MeshPath.IsEmpty() && bHasAttBone)
	{
		MeshPath = FRanCharacterAppearance::ResolveAttBoneMeshPath(Net, AttDef.Key, nullptr);
	}
	if (UStaticMesh* CustomMesh = !MeshPath.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, *MeshPath) : nullptr)
	{
		bUsingSkelWeaponR = false;
		bSkelWeaponRAttachedToSocket = false;
		if (WeaponSkelMeshR)
		{
			ResetSkelWeaponSlotToLeaderPose(GetMesh(), WeaponSkelMeshR, nullptr, false);
		}

		const int32 Archetype = (WeaponArchetypeOverride >= 0)
			? FMath::Clamp(WeaponArchetypeOverride, 0, 6)
			: FRanCharacterAppearance::DetectWeaponArchetype(0, GearAssetName, GearAssetName);
		const FRanWeaponGripSpec& Grip = FRanCharacterAppearance::GetWeaponGripSpec(Archetype, bIsFemaleCharacter);
		const FName BaseHandSock = Grip.bPrimaryLeftHand ? FName(TEXT("Bip01_L_Hand")) : FName(TEXT("Bip01_R_Hand"));
		const FName PrimarySocket = (Archetype == 2) ? ResolveBowAttachSocket(GetMesh(), BaseHandSock) : BaseHandSock;
		const FRotator PrimaryRot = Grip.bPrimaryLeftHand ? Grip.LeftRelRotation : Grip.RightRelRotation;
		// Custom StaticMesh weapons (SM_Weap_* / SM_Att_*) are baked at 18.5..20cm/DX with grip ALREADY at (0,0,0)!
		const float WScale = FRanCharacterAppearance::GetCustomStaticEquipmentScale(bIsFemaleCharacter);
		const FVector RelLocR = FRanCharacterAppearance::ComputeHandRelativeLocation(
			GetMesh(), PrimarySocket, PrimaryRot, FVector::ZeroVector, WScale, FVector::ZeroVector);
		EquippedWeaponMesh->EmptyOverrideMaterials();
		WeaponAuraDynMat = nullptr;
		EquippedWeaponMesh->SetStaticMesh(CustomMesh);
		if (bHasAttBone && GetMesh())
		{
			ApplyAttBoneToAttachedMesh(GetMesh(), EquippedWeaponMesh, PrimarySocket, RelLocR, PrimaryRot, WScale, AttDef, bIsFemaleCharacter);
		}
		else
		{
			EquippedWeaponMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, PrimarySocket);
			EquippedWeaponMesh->SetRelativeLocation(RelLocR);
			EquippedWeaponMesh->SetRelativeRotation(PrimaryRot);
			EquippedWeaponMesh->SetUsingAbsoluteScale(true);
			EquippedWeaponMesh->SetWorldScale3D(FVector(WScale));
		}
		bWeaponVisibleDesired = true;
		EquippedWeaponMesh->SetVisibility(true, true);
		// v4.9.2: Clear fallback Hero off-hand clone when equipping a custom .abl/.cps weapon (explicit LeftAsset will re-enable it cleanly)
		if (!bUsingSkelWeaponL && EquippedWeaponMeshL)
		{
			EquippedWeaponMeshL->SetVisibility(false, true);
			bLeftHandWeaponActive = false;
		}
		SetWeaponUpgradeAura(CurrentWeaponUpgradeGrade);
	}
}

void ARanPlayerCharacter::SetLeftWeaponVisible(bool bVisible, const FString& GearAssetName)
{
	bLeftHandWeaponActive = bVisible;
	if (!bVisible)
	{
		bUsingSkelWeaponL = false;
		if (WeaponSkelMeshL) WeaponSkelMeshL->SetVisibility(false, true);
		if (EquippedWeaponMeshL) EquippedWeaponMeshL->SetVisibility(false, true);
		return;
	}
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	// v4.9.1: Rigged .cps off-hand/dual weapon SkeletalMesh FIRST!
	if (!GearAssetName.IsEmpty() && WeaponSkelMeshL)
	{
		const FString SkelLPath = FRanCharacterAppearance::ResolveCpsArmorMeshPath(GearAssetName, bIsFemaleCharacter);
		if (USkeletalMesh* SkelL = !SkelLPath.IsEmpty() ? LoadObject<USkeletalMesh>(nullptr, *SkelLPath) : nullptr)
		{
			if (IsCompatibleWithBaseSkeleton(SkelL))
			{
				bUsingSkelWeaponL = true;
				WeaponSkelMeshL->EmptyOverrideMaterials();
				WeaponSkelMeshL->SetSkeletalMesh(SkelL);
				WeaponSkelMeshL->SetLeaderPoseComponent(GetMesh());
				WeaponSkelMeshL->SetVisibility(bWeaponVisibleDesired, true);
				if (EquippedWeaponMeshL) EquippedWeaponMeshL->SetVisibility(false, true);
				return;
			}
		}
	}

	bUsingSkelWeaponL = false;
	if (WeaponSkelMeshL) WeaponSkelMeshL->SetVisibility(false, true);
	if (!EquippedWeaponMeshL) return;

	FRanAttBoneDef AttDef;
	const bool bHasAttBone = ResolveAttBoneForSlot(Net, 6, 12, GearAssetName, AttDef);
	const FRanWeaponGripSpec& Grip = FRanCharacterAppearance::GetWeaponGripSpec(CurrentWeaponClassIdx, bIsFemaleCharacter);
	UStaticMesh* LMesh = nullptr;
	bool bCustomLMesh = false;
	if (!GearAssetName.IsEmpty())
	{
		FString LMeshPath = FRanCharacterAppearance::ResolveWeaponSkinMeshPath(GearAssetName);
		if (LMeshPath.IsEmpty() && bHasAttBone)
		{
			LMeshPath = FRanCharacterAppearance::ResolveAttBoneMeshPath(Net, AttDef.Key, nullptr);
		}
		if (!LMeshPath.IsEmpty())
		{
			LMesh = LoadObject<UStaticMesh>(nullptr, *LMeshPath);
			bCustomLMesh = (LMesh != nullptr);
		}
	}
	if (!LMesh)
	{
		// v4.9.2: NEVER clone right-hand weapon (e.g. hidden SM_RanHeroWeapon_Bow) into left hand for ammo slots (Arrows/Bullets/Charms)
		// or when right hand is a rigged .cps weapon! Only clone for fallback static dual-wield archetypes with empty token.
		if (!bUsingSkelWeaponR && GearAssetName.IsEmpty() && Grip.bDefaultDualWield)
		{
			LMesh = EquippedWeaponMesh ? EquippedWeaponMesh->GetStaticMesh() : nullptr;
		}
		else
		{
			bLeftHandWeaponActive = false;
			if (EquippedWeaponMeshL) EquippedWeaponMeshL->SetVisibility(false, true);
			return;
		}
	}
	if (LMesh)
	{
		const float LScale = bCustomLMesh
			? FRanCharacterAppearance::GetCustomStaticEquipmentScale(bIsFemaleCharacter)
			: Grip.WorldScale;
		const FVector LGripPt = bCustomLMesh ? FVector::ZeroVector : Grip.LeftGripPointCm;
		const FVector LPalmOff = bCustomLMesh ? FVector::ZeroVector : Grip.LeftPalmOffsetCm;
		const FVector RelLocL = FRanCharacterAppearance::ComputeHandRelativeLocation(
			GetMesh(), TEXT("Bip01_L_Hand"), Grip.LeftRelRotation, LGripPt, LScale, LPalmOff);
		EquippedWeaponMeshL->SetStaticMesh(LMesh);
		if (bHasAttBone && GetMesh())
		{
			ApplyAttBoneToAttachedMesh(GetMesh(), EquippedWeaponMeshL, TEXT("Bip01_L_Hand"), RelLocL, Grip.LeftRelRotation, LScale, AttDef, bIsFemaleCharacter);
		}
		else
		{
			EquippedWeaponMeshL->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("Bip01_L_Hand"));
			EquippedWeaponMeshL->SetRelativeLocation(RelLocL);
			EquippedWeaponMeshL->SetRelativeRotation(Grip.LeftRelRotation);
			EquippedWeaponMeshL->SetUsingAbsoluteScale(true);
			EquippedWeaponMeshL->SetWorldScale3D(FVector(LScale));
		}
		EquippedWeaponMeshL->SetVisibility(bWeaponVisibleDesired, true);
	}
}

void ARanPlayerCharacter::SetFaceStyle(int32 FaceIdx)
{
	CurrentFaceIdx = FMath::Max(0, FaceIdx);
	if (!FaceMesh || !GetMesh()) return;
	const FString FacePath = FRanCharacterAppearance::ResolveFaceMeshPath(bIsFemaleCharacter, CurrentFaceIdx);
	if (USkeletalMesh* LoadedFace = LoadObject<USkeletalMesh>(nullptr, *FacePath))
	{
		FaceMesh->SetSkeletalMesh(LoadedFace);
		FaceMesh->SetLeaderPoseComponent(GetMesh());
		FaceMesh->SetVisibility(true, true);
		FRanCharacterAppearance::SetBaseFaceHairSectionsVisible(
			GetMesh(),
			false,
			!(HairMesh && HairMesh->IsVisible() && HairMesh->GetSkeletalMeshAsset()));
	}
	else
	{
		FaceMesh->SetVisibility(false, true);
		FRanCharacterAppearance::SetBaseFaceHairSectionsVisible(
			GetMesh(),
			true,
			!(HairMesh && HairMesh->IsVisible() && HairMesh->GetSkeletalMeshAsset()));
	}
}

void ARanPlayerCharacter::SetHairStyle(int32 HairIdx, int32 HairColor)
{
	CurrentHairIdx = FMath::Max(0, HairIdx);
	CurrentHairColor = HairColor;
	if (!HairMesh || !GetMesh()) return;
	const FString HairPath = FRanCharacterAppearance::ResolveHairMeshPath(bIsFemaleCharacter, CurrentHairIdx);
	if (USkeletalMesh* LoadedHair = LoadObject<USkeletalMesh>(nullptr, *HairPath))
	{
		HairMesh->SetSkeletalMesh(LoadedHair);
		HairMesh->SetLeaderPoseComponent(GetMesh());
		HairMesh->SetVisibility(true, true);
		FRanCharacterAppearance::SetBaseFaceHairSectionsVisible(
			GetMesh(),
			!(FaceMesh && FaceMesh->IsVisible() && FaceMesh->GetSkeletalMeshAsset()),
			false);
	}
	else
	{
		HairMesh->SetVisibility(false, true);
		FRanCharacterAppearance::SetBaseFaceHairSectionsVisible(
			GetMesh(),
			!(FaceMesh && FaceMesh->IsVisible() && FaceMesh->GetSkeletalMeshAsset()),
			true);
	}
}

void ARanPlayerCharacter::SetHeadGearMesh(const FString& GearAssetName)
{
	if (!EquippedHeadMesh && !HeadGearSkelMesh) return;
	if (GearAssetName.IsEmpty())
	{
		bUsingSkelHeadGear = false;
		if (HeadGearSkelMesh) HeadGearSkelMesh->SetVisibility(false, true);
		if (EquippedHeadMesh) EquippedHeadMesh->SetVisibility(false, true);
		return;
	}

	// v4.9.1: Try rigged .cps Headgear SkeletalMesh FIRST (1:1 RAN head fit via SetLeaderPoseComponent)!
	const FString SkelHeadPath = FRanCharacterAppearance::ResolveCpsArmorMeshPath(GearAssetName, bIsFemaleCharacter);
	if (USkeletalMesh* SkelHead = (!SkelHeadPath.IsEmpty() && HeadGearSkelMesh) ? LoadObject<USkeletalMesh>(nullptr, *SkelHeadPath) : nullptr)
	{
		if (IsCompatibleWithBaseSkeleton(SkelHead))
		{
			bUsingSkelHeadGear = true;
			HeadGearSkelMesh->SetSkeletalMesh(SkelHead);
			HeadGearSkelMesh->SetLeaderPoseComponent(GetMesh());
			HeadGearSkelMesh->SetVisibility(true, true);
			if (EquippedHeadMesh) EquippedHeadMesh->SetVisibility(false, true);
			return;
		}
	}

	bUsingSkelHeadGear = false;
	if (HeadGearSkelMesh) HeadGearSkelMesh->SetVisibility(false, true);
	if (!EquippedHeadMesh) return;

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	FRanAttBoneDef AttDef;
	const bool bHasAttBone = ResolveAttBoneForSlot(Net, 0, -1, GearAssetName, AttDef);
	FString MeshPath = FRanCharacterAppearance::ResolveHeadGearMeshPath(GearAssetName);
	if (MeshPath.IsEmpty() && bHasAttBone)
	{
		MeshPath = FRanCharacterAppearance::ResolveAttBoneMeshPath(Net, AttDef.Key, nullptr);
	}
	if (UStaticMesh* HeadMesh = !MeshPath.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, *MeshPath) : nullptr)
	{
		AttachHeadGearToHeadBone();
		const float HeadScale = FRanCharacterAppearance::GetCustomStaticEquipmentScale(bIsFemaleCharacter);
		if (bHasAttBone && GetMesh())
		{
			const bool bHasHeadBone = (GetMesh()->GetBoneIndex(TEXT("Bip01_Head")) != INDEX_NONE);
			const FName HeadSocket = bHasHeadBone ? FName(TEXT("Bip01_Head")) : FName(NAME_None);
			const FVector DefRelLoc = bHasHeadBone ? FVector::ZeroVector : FVector(0.0f, 0.0f, 140.0f);
			const FRotator DefRelRot = bHasHeadBone ? FRanCharacterAppearance::GetBipedSpineUprightRotation() : FRotator::ZeroRotator;
			ApplyAttBoneToAttachedMesh(GetMesh(), EquippedHeadMesh, HeadSocket, DefRelLoc, DefRelRot, HeadScale, AttDef);
		}
		EquippedHeadMesh->EmptyOverrideMaterials();
		EquippedHeadMesh->SetStaticMesh(HeadMesh);
		EquippedHeadMesh->SetVisibility(true, true);
	}
	else
	{
		EquippedHeadMesh->SetVisibility(false, true);
	}
}

FString ARanPlayerCharacter::ResolveBodyArmorMeshPath(int32 SlotIndex, int32 MainID, int32 SubID, bool bFemale, const FString& CpsFileName)
{
	return FRanCharacterAppearance::ResolveBodyArmorMeshPath(SlotIndex, MainID, SubID, bFemale, CpsFileName);
}

void ARanPlayerCharacter::SetBodyArmorVariant(int32 SlotIndex, int32 MainID, int32 SubID)
{
	// Step 2 + v4.9.1: Per-gender ItemCpsMap lookup + STRICT skeleton-compatibility guard before hiding base body!
	if (!GetMesh()) return;
	FString CpsAssetName;
	FString CpsFileName;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			CpsAssetName = Net->GetItemCpsAssetForGender(MainID, SubID, bIsFemaleCharacter);
			CpsFileName = Net->GetItemCpsFileNameForGender(MainID, SubID, bIsFemaleCharacter);
		}
	}
	FString MeshPath;
	if (!CpsAssetName.IsEmpty())
	{
		MeshPath = FRanCharacterAppearance::ResolveCpsArmorMeshPath(CpsAssetName, bIsFemaleCharacter);
	}
	if (MeshPath.IsEmpty())
	{
		MeshPath = ResolveBodyArmorMeshPath(SlotIndex, MainID, SubID, bIsFemaleCharacter, CpsFileName);
	}
	if (MeshPath.IsEmpty())
	{
		ClearBodyArmorSlot(SlotIndex);
		return;
	}

	USkeletalMeshComponent* TargetSlot = nullptr;
	if (SlotIndex == 1) TargetSlot = ArmorUpperMesh.Get();
	else if (SlotIndex == 2) TargetSlot = ArmorLowerMesh.Get();
	else if (SlotIndex == 3) TargetSlot = ArmorHandMesh.Get();
	else if (SlotIndex == 4) TargetSlot = ArmorFootMesh.Get();
	else if (SlotIndex == 14) TargetSlot = ArmorCostumeMesh.Get();
	if (!TargetSlot) return;

	if (USkeletalMesh* ArmorSkel = LoadObject<USkeletalMesh>(nullptr, *MeshPath))
	{
		// CRITICAL v4.9.1 GUARD: NEVER bind an incompatible skeleton or hide base body (prevents floating-head ghost bug)!
		if (!IsCompatibleWithBaseSkeleton(ArmorSkel))
		{
			UE_LOG(LogTemp, Warning, TEXT("[RanPlayer] Rejected incompatible skeleton armor (Female=%d) Slot=%d Item=(%d,%d) -> %s (keeping base body visible)"),
				bIsFemaleCharacter ? 1 : 0, SlotIndex, MainID, SubID, *MeshPath);
			ClearBodyArmorSlot(SlotIndex);
			return;
		}
		TargetSlot->SetSkeletalMesh(ArmorSkel);
		TargetSlot->SetLeaderPoseComponent(GetMesh());
		TargetSlot->SetVisibility(true, true);

		// Smart slot-name ShowMaterialSection hiding works identically on both Male & Female composite bodies!
		FRanCharacterAppearance::SetBaseBodyRegionVisible(GetMesh(), SlotIndex, false);

		if (SlotIndex == 14)
		{
			if (ArmorUpperMesh) ArmorUpperMesh->SetVisibility(false, true);
			if (ArmorLowerMesh) ArmorLowerMesh->SetVisibility(false, true);
			if (ArmorFootMesh) ArmorFootMesh->SetVisibility(false, true);
		}
		else if (ArmorCostumeMesh && ArmorCostumeMesh->IsVisible())
		{
			ArmorCostumeMesh->SetVisibility(false, true);
		}
		UE_LOG(LogTemp, Display, TEXT("[RanPlayer] Equipped 3D Skeletal Armor (Female=%d) Slot=%d Item=(%d,%d) Asset='%s' Cps='%s' -> %s"),
			bIsFemaleCharacter ? 1 : 0, SlotIndex, MainID, SubID, *CpsAssetName, *CpsFileName, *MeshPath);
	}
	else
	{
		ClearBodyArmorSlot(SlotIndex);
	}
}

void ARanPlayerCharacter::SetBodyArmorMeshByPath(int32 SlotIndex, const FString& AssetOrCpsToken)
{
	if (!GetMesh() || AssetOrCpsToken.IsEmpty()) return;
	const FString MeshPath = FRanCharacterAppearance::ResolveCpsArmorMeshPath(AssetOrCpsToken, bIsFemaleCharacter);
	if (MeshPath.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[RanPlayer] SetBodyArmorMeshByPath failed to resolve Slot=%d Token='%s' (Female=%d)"),
			SlotIndex, *AssetOrCpsToken, bIsFemaleCharacter ? 1 : 0);
		return;
	}
	USkeletalMeshComponent* TargetSlot = nullptr;
	if (SlotIndex == 1) TargetSlot = ArmorUpperMesh.Get();
	else if (SlotIndex == 2) TargetSlot = ArmorLowerMesh.Get();
	else if (SlotIndex == 3) TargetSlot = ArmorHandMesh.Get();
	else if (SlotIndex == 4) TargetSlot = ArmorFootMesh.Get();
	else if (SlotIndex == 14) TargetSlot = ArmorCostumeMesh.Get();
	if (!TargetSlot) return;

	if (USkeletalMesh* ArmorSkel = LoadObject<USkeletalMesh>(nullptr, *MeshPath))
	{
		if (!IsCompatibleWithBaseSkeleton(ArmorSkel))
		{
			UE_LOG(LogTemp, Warning, TEXT("[RanPlayer] SetBodyArmorMeshByPath rejected incompatible skeleton Slot=%d -> %s"), SlotIndex, *MeshPath);
			return;
		}
		TargetSlot->SetSkeletalMesh(ArmorSkel);
		TargetSlot->SetLeaderPoseComponent(GetMesh());
		TargetSlot->SetVisibility(true, true);
		FRanCharacterAppearance::SetBaseBodyRegionVisible(GetMesh(), SlotIndex, false);
		UE_LOG(LogTemp, Display, TEXT("[RanPlayer] SetBodyArmorMeshByPath Slot=%d Female=%d -> %s"),
			SlotIndex, bIsFemaleCharacter ? 1 : 0, *MeshPath);
	}
}

void ARanPlayerCharacter::ClearBodyArmorSlot(int32 SlotIndex)
{
	USkeletalMeshComponent* TargetSlot = nullptr;
	if (SlotIndex == 1) TargetSlot = ArmorUpperMesh.Get();
	else if (SlotIndex == 2) TargetSlot = ArmorLowerMesh.Get();
	else if (SlotIndex == 3) TargetSlot = ArmorHandMesh.Get();
	else if (SlotIndex == 4) TargetSlot = ArmorFootMesh.Get();
	else if (SlotIndex == 14) TargetSlot = ArmorCostumeMesh.Get();
	if (TargetSlot) TargetSlot->SetVisibility(false, true);

	FRanCharacterAppearance::SetBaseBodyRegionVisible(GetMesh(), SlotIndex, true);
}

void ARanPlayerCharacter::SetCostumePreset(int32 PresetIdx)
{
	if (PresetIdx <= 0)
	{
		for (int32 s : {1, 2, 3, 4, 14}) ClearBodyArmorSlot(s);
		return;
	}
	// v4.9.1: Load curated legacy preset armor DIRECTLY via ResolveLegacyBodyArmorMeshPath (never collide with real ItemCpsMap IDs!)
	auto EquipLegacySlot = [&](int32 SlotIdx, int32 LegacyM, int32 LegacyS)
	{
		const FString MeshPath = FRanCharacterAppearance::ResolveLegacyBodyArmorMeshPath(SlotIdx, LegacyM, LegacyS, bIsFemaleCharacter);
		USkeletalMeshComponent* TargetSlot = nullptr;
		if (SlotIdx == 1) TargetSlot = ArmorUpperMesh.Get();
		else if (SlotIdx == 2) TargetSlot = ArmorLowerMesh.Get();
		else if (SlotIdx == 3) TargetSlot = ArmorHandMesh.Get();
		else if (SlotIdx == 4) TargetSlot = ArmorFootMesh.Get();
		else if (SlotIdx == 14) TargetSlot = ArmorCostumeMesh.Get();
		if (!TargetSlot || MeshPath.IsEmpty()) return;
		if (USkeletalMesh* ArmorSkel = LoadObject<USkeletalMesh>(nullptr, *MeshPath))
		{
			if (!IsCompatibleWithBaseSkeleton(ArmorSkel)) return;
			TargetSlot->SetSkeletalMesh(ArmorSkel);
			TargetSlot->SetLeaderPoseComponent(GetMesh());
			TargetSlot->SetVisibility(true, true);
			FRanCharacterAppearance::SetBaseBodyRegionVisible(GetMesh(), SlotIdx, false);
			if (SlotIdx == 14)
			{
				if (ArmorUpperMesh) ArmorUpperMesh->SetVisibility(false, true);
				if (ArmorLowerMesh) ArmorLowerMesh->SetVisibility(false, true);
				if (ArmorFootMesh) ArmorFootMesh->SetVisibility(false, true);
			}
			else if (ArmorCostumeMesh && ArmorCostumeMesh->IsVisible())
			{
				ArmorCostumeMesh->SetVisibility(false, true);
			}
		}
	};

	if (PresetIdx == 1)
	{
		EquipLegacySlot(14, 0, 0); // Male: School Uniform | Female: Party Dress
	}
	else if (PresetIdx == 2)
	{
		EquipLegacySlot(14, 0, 1); // 10th Anniversary Suit (Male & Female)
	}
	else
	{
		// Modular 4-piece Dandy Jacket + Pants/Skirt + Gloves + Boots (Male & Female!)
		ClearBodyArmorSlot(14);
		EquipLegacySlot(1, 10, PresetIdx - 3);
		EquipLegacySlot(2, 20, 0);
		EquipLegacySlot(3, 30, 0);
		EquipLegacySlot(4, 40, 0);
	}
}

void ARanPlayerCharacter::SetWeaponUpgradeAura(int32 Grade)
{
	CurrentWeaponUpgradeGrade = FMath::Max(0, Grade);
	if (!EquippedWeaponMesh) return;

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FRanWeaponAuraSpec AuraSpec = FRanCharacterAppearance::GetWeaponAuraSpec(CurrentWeaponUpgradeGrade, Net);
	if (!AuraSpec.bActive)
	{
		WeaponAuraBaseIntensity = 0.0f;
		if (WeaponAuraLight)
		{
			WeaponAuraLight->SetIntensity(0.0f);
			WeaponAuraLight->SetVisibility(false);
		}
		if (WeaponAuraShellMesh)
		{
			WeaponAuraShellMesh->SetVisibility(false);
		}
		if (WeaponAuraEmbersComp)
		{
			if (WeaponAuraEmbersComp->IsActive())
			{
				WeaponAuraEmbersComp->Deactivate();
			}
			WeaponAuraEmbersComp->SetVisibility(false);
		}
		EquippedWeaponMesh->SetOverlayMaterial(nullptr);
		if (EquippedWeaponMeshL)
		{
			EquippedWeaponMeshL->SetOverlayMaterial(nullptr);
		}
		if (WeaponSkelMeshR)
		{
			WeaponSkelMeshR->SetOverlayMaterial(nullptr);
		}
		if (WeaponSkelMeshL)
		{
			WeaponSkelMeshL->SetOverlayMaterial(nullptr);
		}
		EquippedWeaponMesh->EmptyOverrideMaterials();
		WeaponAuraDynMat = nullptr;
		return;
	}

	const FLinearColor AuraColor = AuraSpec.Color;
	const float LightIntensity = AuraSpec.LightIntensity;
	const float AttenRadius = AuraSpec.AttenRadius;
	const float EmissiveBoost = AuraSpec.EmissiveBoost;
	const TCHAR* AuraMatPath = AuraSpec.MaterialPath;

	const bool bAnyWeaponVis = bWeaponVisibleDesired || EquippedWeaponMesh->IsVisible() || (WeaponSkelMeshR && WeaponSkelMeshR->IsVisible());
	WeaponAuraBaseIntensity = LightIntensity * 42.0f;
	if (WeaponAuraLight)
	{
		WeaponAuraLight->SetLightColor(AuraColor);
		WeaponAuraLight->SetIntensity(WeaponAuraBaseIntensity);
		WeaponAuraLight->SetAttenuationRadius(FMath::Min(AttenRadius, 165.0f));
		WeaponAuraLight->SetVisibility(bAnyWeaponVis);
	}

	// Render Fresnel + Scrolling Rune additive overlay directly on weapon + tight outer halo shell (+7/+9/+11/+15)
	UMaterialInterface* AuraMat = LoadObject<UMaterialInterface>(nullptr, AuraMatPath);
	EquippedWeaponMesh->SetOverlayMaterial(AuraMat);
	if (EquippedWeaponMeshL)
	{
		EquippedWeaponMeshL->SetOverlayMaterial(bLeftHandWeaponActive ? AuraMat : nullptr);
	}
	if (WeaponSkelMeshR)
	{
		WeaponSkelMeshR->SetOverlayMaterial(bUsingSkelWeaponR ? AuraMat : nullptr);
	}
	if (WeaponSkelMeshL)
	{
		WeaponSkelMeshL->SetOverlayMaterial((bUsingSkelWeaponL && bLeftHandWeaponActive) ? AuraMat : nullptr);
	}
	if (WeaponAuraShellMesh && EquippedWeaponMesh->GetStaticMesh())
	{
		WeaponAuraShellMesh->SetStaticMesh(EquippedWeaponMesh->GetStaticMesh());
		WeaponAuraShellMesh->SetRelativeScale3D(FVector(1.06f, 1.06f, 1.015f));
		if (AuraMat)
		{
			const int32 NumMats = FMath::Max(1, WeaponAuraShellMesh->GetNumMaterials());
			for (int32 m = 0; m < NumMats; ++m)
			{
				WeaponAuraShellMesh->SetMaterial(m, AuraMat);
			}
		}
		WeaponAuraShellMesh->SetVisibility(!bUsingSkelWeaponR && EquippedWeaponMesh->IsVisible());
	}

	// Layer 3: Rising Ember Niagara sparks tightly bound in local space around high-grade weapons (>= +7)
	if (WeaponAuraEmbersComp)
	{
		WeaponAuraEmbersComp->SetRelativeLocation(FVector(0.0f, 0.0f, 22.0f));
		WeaponAuraEmbersComp->SetUsingAbsoluteScale(false);
		if (!WeaponAuraEmbersComp->GetAsset())
		{
			if (UNiagaraSystem* EmberSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/RanEffects/Niagara/NS_Ran_WeaponAuraEmbers.NS_Ran_WeaponAuraEmbers")))
			{
				WeaponAuraEmbersComp->SetAsset(EmberSys);
			}
		}
		if (WeaponAuraEmbersComp->GetAsset())
		{
			WeaponAuraEmbersComp->SetVariableLinearColor(TEXT("User.TintColor"), AuraColor);
			WeaponAuraEmbersComp->SetColorParameter(TEXT("TintColor"), AuraColor);
			WeaponAuraEmbersComp->SetVariableFloat(TEXT("User.GradeScale"), AuraSpec.EmberGradeScale);
			WeaponAuraEmbersComp->SetFloatParameter(TEXT("GradeScale"), AuraSpec.EmberGradeScale);
			WeaponAuraEmbersComp->SetVariableFloat(TEXT("User.SpawnRateScale"), AuraSpec.EmberSpawnRateScale);
			WeaponAuraEmbersComp->SetFloatParameter(TEXT("SpawnRateScale"), AuraSpec.EmberSpawnRateScale);
			const bool bShowEmbers = EquippedWeaponMesh->IsVisible();
			WeaponAuraEmbersComp->SetVisibility(bShowEmbers);
			if (bShowEmbers)
			{
				WeaponAuraEmbersComp->ReinitializeSystem();
				WeaponAuraEmbersComp->Activate(true);
			}
		}
	}

	// Keep underlying weapon geometry & metallic details crisp (never bloom out +9 Gold to white)
	if (UMaterialInterface* BaseMat = EquippedWeaponMesh->GetMaterial(0))
	{
		if (!WeaponAuraDynMat)
		{
			WeaponAuraDynMat = UMaterialInstanceDynamic::Create(BaseMat, this);
			if (WeaponAuraDynMat)
			{
				EquippedWeaponMesh->SetMaterial(0, WeaponAuraDynMat);
			}
		}
		if (WeaponAuraDynMat)
		{
			const float MeshEmissiveScale = (CurrentWeaponUpgradeGrade >= 15) ? 0.85f : (CurrentWeaponUpgradeGrade >= 11 ? 0.65f : 0.42f);
			const FLinearColor EmissiveVal = AuraColor * MeshEmissiveScale;
			WeaponAuraDynMat->SetVectorParameterValue(TEXT("EmissiveColor"), EmissiveVal);
			WeaponAuraDynMat->SetVectorParameterValue(TEXT("GlowColor"), EmissiveVal);
			WeaponAuraDynMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor::LerpUsingHSV(FLinearColor::White, AuraColor, 0.14f));
			WeaponAuraDynMat->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Min(EmissiveBoost * 0.45f, 1.15f));
			if (!AuraSpec.EffectCharTexturePath.IsEmpty())
			{
				if (UTexture2D* AuraTex = LoadObject<UTexture2D>(nullptr, *AuraSpec.EffectCharTexturePath))
				{
					WeaponAuraDynMat->SetTextureParameterValue(TEXT("EffectTex"), AuraTex);
					WeaponAuraDynMat->SetTextureParameterValue(TEXT("AuraTexture"), AuraTex);
				}
			}
		}
	}
}

void ARanPlayerCharacter::AddCameraOrbit(float YawDelta, float PitchDelta)
{
	CameraYaw = FMath::UnwindDegrees(CameraYaw + YawDelta);
	CameraPitch = FMath::Clamp(CameraPitch + PitchDelta, -75.0f, -8.0f);
	if (CameraBoom)
	{
		CameraBoom->SetRelativeRotation(FRotator(CameraPitch, CameraYaw, 0.0f));
	}
}

void ARanPlayerCharacter::AddCameraZoom(float WheelDelta)
{
	const float MinArm = bPhotoModeActive ? 95.0f : 180.0f;
	const float MaxArm = bPhotoModeActive ? 1400.0f : 1800.0f;
	TargetArmLen = FMath::Clamp(TargetArmLen - WheelDelta * 55.0f, MinArm, MaxArm);
	if (CameraBoom)
	{
		if (FMath::Abs(SmoothedArmLen - TargetArmLen) > 400.0f || SmoothedArmLen <= 1.0f)
		{
			SmoothedArmLen = TargetArmLen;
			CameraBoom->TargetArmLength = TargetArmLen;
		}
	}
}

void ARanPlayerCharacter::SetCameraOrbitAndDistance(float InYaw, float InPitch, float InArmLen)
{
	CameraYaw = FMath::UnwindDegrees(InYaw);
	CameraPitch = FMath::Clamp(InPitch, -75.0f, -5.0f);
	TargetArmLen = FMath::Clamp(InArmLen, 95.0f, 1600.0f);
	SmoothedArmLen = TargetArmLen;
	if (CameraBoom)
	{
		CameraBoom->SocketOffset = FVector::ZeroVector;
		CameraBoom->TargetArmLength = TargetArmLen;
		CameraBoom->SetRelativeRotation(FRotator(CameraPitch, CameraYaw, 0.0f));
	}
}

void ARanPlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (CameraBoom && !FMath::IsNearlyEqual(SmoothedArmLen, TargetArmLen, 0.25f))
	{
		SmoothedArmLen = FMath::FInterpTo(SmoothedArmLen, TargetArmLen, DeltaTime, 12.0f);
		CameraBoom->TargetArmLength = SmoothedArmLen;
		if (bCharSelectStudioActive || bPhotoModeActive)
		{
			ApplyCameraDof();
		}
	}
	if (bCharSelectStudioActive)
	{
		RefreshCharSelectStudioTransform();
	}

	// v4.9.5: Prevent camera-inside-character clipping when SpringArm hits a wall/pillar behind the player!
	if (CameraBoom && FollowCamera)
	{
		const bool bCanAutoHideSelf = !bCharSelectStudioActive && !bPhotoModeActive && TargetArmLen >= 160.0f;
		const FVector CamPivot = GetActorLocation() + CameraBoom->TargetOffset;
		const float ActualCamDist = FVector::Dist(CamPivot, FollowCamera->GetComponentLocation());
		const bool bShouldHideSelf = bCanAutoHideSelf && (bCameraTooCloseHideSelf ? (ActualCamDist < 92.0f) : (ActualCamDist < 78.0f));
		if (bShouldHideSelf != bCameraTooCloseHideSelf)
		{
			bCameraTooCloseHideSelf = bShouldHideSelf;
			TInlineComponentArray<UMeshComponent*> MeshComps;
			GetComponents(MeshComps);
			for (UMeshComponent* MC : MeshComps)
			{
				if (!MC || MC == GroundRingMesh) continue;
				if (MC->ComponentHasTag(TEXT("RanStyle3MagicCircle"))) continue;
				MC->SetOwnerNoSee(bCameraTooCloseHideSelf);
			}
		}
	}

	// Bulletproof Anti-Fall-Through Floor & Edge Boundary Safety Net: keeps pawn inside map skirt and snaps onto solid floor!
	if (UWorld* World = GetWorld())
	{
		FVector Cur = GetActorLocation();
		if (bHasActiveMapBounds)
		{
			const double EdgePad = 60.0;
			const double MinClampX = ActiveMapBounds.Min.X + EdgePad;
			const double MaxClampX = ActiveMapBounds.Max.X - EdgePad;
			const double MinClampY = ActiveMapBounds.Min.Y + EdgePad;
			const double MaxClampY = ActiveMapBounds.Max.Y - EdgePad;
			if (MinClampX < MaxClampX && MinClampY < MaxClampY)
			{
				const bool bOutOfXY = (Cur.X < MinClampX || Cur.X > MaxClampX || Cur.Y < MinClampY || Cur.Y > MaxClampY);
				if (bOutOfXY)
				{
					Cur.X = FMath::Clamp(Cur.X, MinClampX, MaxClampX);
					Cur.Y = FMath::Clamp(Cur.Y, MinClampY, MaxClampY);
					double EdgeFloorZ = 0.0;
					if (FRanRemotePlayerManager::FindWalkableFloorZ(World, Cur.X, Cur.Y, ActiveMapBounds.Max.Z + 500.0, ActiveMapBounds.Min.Z - 500.0, Cur.Z - 52.0, this, EdgeFloorZ))
					{
						Cur.Z = EdgeFloorZ + 55.0;
					}
					else if (bHasValidGroundPos)
					{
						Cur = LastValidGroundPos + FVector(0.0, 0.0, 12.0);
					}
					SetActorLocation(Cur, false, nullptr, ETeleportType::TeleportPhysics);
					bHasClickTarget = false;
					if (UCharacterMovementComponent* EdgeMove = GetCharacterMovement())
					{
						EdgeMove->Velocity.X = 0.0f;
						EdgeMove->Velocity.Y = 0.0f;
					}
				}
			}
		}

		UCharacterMovementComponent* MoveComp = GetCharacterMovement();
		if (MoveComp && MoveComp->IsMovingOnGround())
		{
			LastValidGroundPos = Cur;
			bHasValidGroundPos = true;
		}
		else
		{
			const bool bFallingFast = MoveComp && MoveComp->IsFalling() && MoveComp->Velocity.Z < -120.0f;
			const bool bBelowLastFloor = bHasValidGroundPos && (Cur.Z < LastValidGroundPos.Z - 260.0);
			const bool bBelowMapMin = bHasActiveMapBounds && (Cur.Z < ActiveMapBounds.Min.Z - 180.0);
			if (bFallingFast || bBelowLastFloor || bBelowMapMin || Cur.Z < MapOrigin.Z - 2500.0)
			{
				double SnappedFloorZ = 0.0;
				const double SearchTop = bHasActiveMapBounds ? FMath::Max(Cur.Z + 180.0, ActiveMapBounds.Max.Z + 300.0) : (Cur.Z + 140.0);
				const double SearchBot = bHasActiveMapBounds ? FMath::Min(Cur.Z - 1200.0, ActiveMapBounds.Min.Z - 500.0) : (Cur.Z - 1200.0);
				if (FRanRemotePlayerManager::FindWalkableFloorZ(World, Cur.X, Cur.Y, SearchTop, SearchBot, Cur.Z - 52.0, this, SnappedFloorZ) &&
					SnappedFloorZ <= Cur.Z + 180.0)
				{
					if (Cur.Z < SnappedFloorZ + 62.0)
					{
						Cur.Z = SnappedFloorZ + 55.0;
						SetActorLocation(Cur, false, nullptr, ETeleportType::TeleportPhysics);
						LastValidGroundPos = Cur;
						bHasValidGroundPos = true;
						if (MoveComp)
						{
							MoveComp->Velocity.Z = 0.0f;
							MoveComp->SetMovementMode(MOVE_Walking);
						}
					}
				}
				else if (bHasValidGroundPos)
				{
					// Stepped over a seam/void gap in legacy RAN mesh -> smoothly return to last solid ground!
					const FVector SafePos = LastValidGroundPos + FVector(0.0, 0.0, 18.0);
					SetActorLocation(SafePos, false, nullptr, ETeleportType::TeleportPhysics);
					if (MoveComp)
					{
						MoveComp->Velocity = FVector::ZeroVector;
						MoveComp->SetMovementMode(MOVE_Walking);
					}
				}
				else if (Cur.Z < MapOrigin.Z + 96.0)
				{
					Cur.Z = MapOrigin.Z + 100.0;
					SetActorLocation(Cur, false, nullptr, ETeleportType::TeleportPhysics);
					if (MoveComp)
					{
						MoveComp->Velocity.Z = 0.0f;
						MoveComp->SetMovementMode(MOVE_Walking);
					}
				}
			}
		}
	}

	// Click-to-Move steering
	if (bHasClickTarget)
	{
		const FVector Current = GetActorLocation();
		FVector ToTarget = ClickTargetLocation - Current;
		ToTarget.Z = 0.0;
		if (ToTarget.Size() < 45.0)
		{
			bHasClickTarget = false;
		}
		else
		{
			AddMovementInput(ToTarget.GetSafeNormal(), 1.0f);
		}
	}

	// Animate authentic RAN 3D Character Mesh (idle breathing + rhythmic walk stride + attack lunge)
	if (bUsingRanStaticModel && RanCharMesh)
	{
		const float Speed = GetVelocity().Size2D();
		const bool bWalking = (Speed > 25.0f);
		WalkCycleTime += DeltaTime * (bWalking ? 11.5f : 2.4f);

		if (AttackAnimTimer > 0.0f)
		{
			AttackAnimTimer = FMath::Max(0.0f, AttackAnimTimer - DeltaTime);
			const float Alpha = FMath::Sin((AttackAnimTimer / 0.36f) * PI);
			RanCharMesh->SetRelativeLocation(FVector(Alpha * 30.0f, 0.0f, -96.0f + Alpha * 6.0f));
			RanCharMesh->SetRelativeRotation(FRotator(Alpha * 14.0f, -90.0f + Alpha * 28.0f, 0.0f));
		}
		else if (bWalking)
		{
			const float BobZ = FMath::Abs(FMath::Sin(WalkCycleTime)) * 8.5f;
			const float SwayRoll = FMath::Sin(WalkCycleTime) * 4.5f;
			RanCharMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -96.0f + BobZ));
			RanCharMesh->SetRelativeRotation(FRotator(6.0f, -90.0f, SwayRoll));
		}
		else
		{
			const float BreathZ = FMath::Sin(WalkCycleTime) * 1.4f;
			RanCharMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -96.0f + BreathZ));
			RanCharMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
		}
	}
	else if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		const float Speed = GetVelocity().Size2D();
		const bool bShouldWalk = (Speed > 25.0f);
		const int32 EffType = (VehicleType >= 0) ? VehicleType : (VehicleStyleIdx == 1 ? 0 : 1);
		ARanPlayerController* PC = Cast<ARanPlayerController>(GetController());
		const bool bVehicleBoost = (bVehicleMounted && PC && PC->IsInWorldGameplay() && PC->IsForcePKDown());
		if (bVehicleMounted)
		{
			if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
			{
				MoveComp->MaxWalkSpeed = bVehicleBoost ? 1140.0f : 860.0f;
			}
		}
		URanNetBridgeSubsystem* NetForVeh = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		UAnimSequence* TargetIdle = bVehicleMounted
			? ResolveVehicleAnim(NetForVeh, bIsFemaleCharacter, EffType, TEXT("Stay"), CurrentVehicleAsset)
			: IdleAnim.Get();
		UAnimSequence* GroundMoveClip = (Speed > 320.0f && RunAnim) ? RunAnim.Get() : WalkAnim.Get();
		UAnimSequence* TargetWalk = bVehicleMounted
			? ResolveVehicleAnim(NetForVeh, bIsFemaleCharacter, EffType, bVehicleBoost ? TEXT("Booster") : ((Speed > 420.0f) ? TEXT("Run") : TEXT("Walk")), CurrentVehicleAsset)
			: GroundMoveClip;
		UAnimSequence* DesiredClip = bShouldWalk ? (TargetWalk ? TargetWalk : TargetIdle) : TargetIdle;

		if (bVehicleMounted && bUsingSkeletalVehicle && VehicleSkelMesh)
		{
			UAnimSequence* DesiredVehAnim = CurrentVehicleIdleAnim.Get();
			if (bShouldWalk)
			{
				if (bVehicleBoost && CurrentVehicleBoosterAnim)
				{
					DesiredVehAnim = CurrentVehicleBoosterAnim.Get();
				}
				else if (Speed > 420.0f && CurrentVehicleRunAnim)
				{
					DesiredVehAnim = CurrentVehicleRunAnim.Get();
				}
				else if (CurrentVehicleWalkAnim)
				{
					DesiredVehAnim = CurrentVehicleWalkAnim.Get();
				}
				else if (CurrentVehicleRunAnim)
				{
					DesiredVehAnim = CurrentVehicleRunAnim.Get();
				}
			}
			if (DesiredVehAnim && LastAppliedVehicleAnim.Get() != DesiredVehAnim)
			{
				VehicleSkelMesh->PlayAnimation(DesiredVehAnim, true);
				LastAppliedVehicleAnim = DesiredVehAnim;
			}
			VehicleSkelMesh->SetPlayRate(bShouldWalk ? FMath::Clamp(Speed / 360.0f, 0.9f, 1.8f) : 1.0f);
		}

		if (bShouldWalk || bVehicleMounted)
		{
			HitRecoilTimer = 0.0f;
			EmoteAnimTimer = 0.0f;
			bEmoteLooping = false;
		}
		else if (AttackAnimTimer <= 0.0f)
		{
			if (HitRecoilTimer > 0.0f)
			{
				HitRecoilTimer = FMath::Max(0.0f, HitRecoilTimer - DeltaTime);
				if (HitRecoilTimer <= 0.0f && TargetIdle)
				{
					SkelMesh->PlayAnimation(TargetIdle, true);
					SkelMesh->SetPlayRate(1.0f);
					LastAppliedAnim = TargetIdle;
				}
			}
			else if (EmoteAnimTimer > 0.0f)
			{
				if (!bEmoteLooping)
				{
					EmoteAnimTimer = FMath::Max(0.0f, EmoteAnimTimer - DeltaTime);
					if (EmoteAnimTimer <= 0.0f && TargetIdle)
					{
						SkelMesh->PlayAnimation(TargetIdle, true);
						SkelMesh->SetPlayRate(1.0f);
						LastAppliedAnim = TargetIdle;
					}
				}
			}
		}

		if (AttackAnimTimer <= 0.0f && HitRecoilTimer <= 0.0f && EmoteAnimTimer <= 0.0f)
		{
			if (DesiredClip && LastAppliedAnim.Get() != DesiredClip)
			{
				SkelMesh->PlayAnimation(DesiredClip, true);
				LastAppliedAnim = DesiredClip;
				bIsPlayingWalk = bShouldWalk;
				if (!bShouldWalk)
				{
					SkelMesh->SetPlayRate(1.0f);
				}
			}

			if (bShouldWalk)
			{
				SkelMesh->SetPlayRate(bVehicleMounted ? FMath::Clamp(Speed / 360.0f, 0.9f, 1.8f) : FMath::Clamp(Speed / 220.0f, 0.9f, 2.2f));
			}
		}

		// v2.9.1 / Step 8: BaseZ matches Capsule (-52.0 standing, -42.0 Board deck, -34.0 Bike saddle)
		const float BaseZ = bVehicleMounted ? (EffType == 0 ? -42.0f : -34.0f) : -52.0f;
		if (!bVehicleMounted && AttackAnimTimer > 0.0f)
		{
			const float PrevTimer = AttackAnimTimer;
			AttackAnimTimer = FMath::Max(0.0f, AttackAnimTimer - DeltaTime);
			const float Alpha = FMath::Sin(FMath::Clamp(AttackAnimTimer / 0.45f, 0.0f, 1.0f) * PI);
			// Per-weapon authentic combat stance motion:
			// 0=Brawler (rapid punch lunge), 1=Sword/5=Scythe/6=Dagger (wide slash twist), 2=Bow/4=Gun (recoil kickback), 3=Shaman (arcane hover channel)
			if (CurrentWeaponClassIdx == 2 || CurrentWeaponClassIdx == 4)
			{
				SkelMesh->SetRelativeLocation(FVector(-Alpha * 16.0f, 0.0f, BaseZ));
				SkelMesh->SetRelativeRotation(FRotator(-Alpha * 8.0f, -90.0f + Alpha * 10.0f, 0.0f));
			}
			else if (CurrentWeaponClassIdx == 3)
			{
				SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, BaseZ + Alpha * 18.0f));
				SkelMesh->SetRelativeRotation(FRotator(-Alpha * 6.0f, -90.0f, 0.0f));
			}
			else if (CurrentWeaponClassIdx == 1 || CurrentWeaponClassIdx == 5 || CurrentWeaponClassIdx == 6)
			{
				SkelMesh->SetRelativeLocation(FVector(Alpha * 30.0f, 0.0f, BaseZ));
				SkelMesh->SetRelativeRotation(FRotator(Alpha * 16.0f, -90.0f + Alpha * 42.0f, 0.0f));
			}
			else
			{
				SkelMesh->SetRelativeLocation(FVector(Alpha * 34.0f, 0.0f, BaseZ));
				SkelMesh->SetRelativeRotation(FRotator(Alpha * 12.0f, -90.0f + Alpha * 22.0f, 0.0f));
			}
			if (PrevTimer > 0.0f && AttackAnimTimer <= 0.0f && !bShouldWalk && TargetIdle)
			{
				SkelMesh->PlayAnimation(TargetIdle, true);
				SkelMesh->SetPlayRate(1.0f);
				LastAppliedAnim = TargetIdle;
			}
		}
		else
		{
			if (bVehicleMounted)
			{
				AttackAnimTimer = 0.0f;
			}
			SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, BaseZ));
			SkelMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
		}
	}

	// Step 5: Footstep SFX gated strictly to UIPhase == 2 ground locomotion (not mounted or attacking)
	{
		ARanPlayerController* PC = Cast<ARanPlayerController>(GetController());
		UCharacterMovementComponent* MoveComp = GetCharacterMovement();
		const float GroundSpeed = GetVelocity().Size2D();
		if (PC && PC->IsInWorldGameplay() && MoveComp && MoveComp->IsMovingOnGround()
			&& GroundSpeed > 35.0f && !bVehicleMounted && AttackAnimTimer <= 0.0f)
		{
			const float StepInterval = FMath::Clamp(115.0f / FMath::Max(GroundSpeed, 120.0f), 0.24f, 0.44f);
			FootstepTimer -= DeltaTime;
			if (FootstepTimer <= 0.0f)
			{
				FootstepTimer = StepInterval;
				PC->PlayFootstepSfx(GetActorLocation());
			}
		}
		else
		{
			FootstepTimer = 0.0f;
		}
	}

	// Subtle pulsing glow for upgraded weapons (+7 / +9 / +11 / +15)
	if (CurrentWeaponUpgradeGrade >= 7 && WeaponAuraLight && WeaponAuraLight->IsVisible())
	{
		WeaponAuraPulseTime += DeltaTime * 3.8f;
		const float Pulse = 0.82f + 0.28f * FMath::Sin(WeaponAuraPulseTime);
		WeaponAuraLight->SetIntensity(WeaponAuraBaseIntensity * Pulse);
	}

	// Phase S / Phase F: Animate Companion Pet (skeletal Walk/Idle or static hover)
	if (bPetActive)
	{
		PetOrbitTime += DeltaTime;
		const float SwayY = 78.0f + 8.0f * FMath::Cos(PetOrbitTime * 1.9f);
		if (bUsingSkeletalPet && PetSkelMesh)
		{
			const float Speed = GetVelocity().Size2D();
			const bool bPetWalk = (Speed > 25.0f);
			const float BobZ = CurrentPetGroundBaseZ + (bPetWalk ? 1.5f : 0.8f) * FMath::Sin(PetOrbitTime * 3.4f);
			PetSkelMesh->SetRelativeLocation(FVector(-45.0f, SwayY, BobZ) + CurrentPetAttOffset);
			UAnimSequence* DesiredPetAnim = (bPetWalk && CurrentPetWalkAnim) ? CurrentPetWalkAnim.Get() : CurrentPetIdleAnim.Get();
			if (DesiredPetAnim && LastAppliedPetAnim.Get() != DesiredPetAnim)
			{
				PetSkelMesh->PlayAnimation(DesiredPetAnim, true);
				LastAppliedPetAnim = DesiredPetAnim;
			}
			PetSkelMesh->SetPlayRate(bPetWalk ? FMath::Clamp(Speed / 240.0f, 0.9f, 1.8f) : 1.0f);
		}
		else if (PetMesh)
		{
			const float BobZ = -40.0f + 12.0f * FMath::Sin(PetOrbitTime * 3.4f);
			PetMesh->SetRelativeLocation(FVector(-40.0f, SwayY, BobZ));
		}
	}

	// Style #3 R4: Keep golden magic circle & 3D rising sparks hugging sloped terrain when moving in world gameplay
	if (bStyle3MagicCircleWorldActive && bStyle3MagicCircleEnabled)
	{
		MagicCircleUpdateAccum += DeltaTime;
		const FVector CurLoc = GetActorLocation();
		if (bStyle3MagicCircleDirty
			|| FVector::DistSquared(CurLoc, LastMagicCircleWorldPos) > 25.0
			|| MagicCircleUpdateAccum >= 0.12f)
		{
			RefreshStyle3MagicCircle(false);
		}
	}

	// Periodic live position sync to FieldServer
	if (bFieldSynced)
	{
		MoveSyncTimer += DeltaTime;
		if (MoveSyncTimer >= 0.30f)
		{
			MoveSyncTimer = 0.0f;
			const FVector CurUE = GetActorLocation();
			if (FVector::Dist2D(CurUE, LastSyncedUEPos) > 55.0)
			{
				LastSyncedUEPos = CurUE;
				if (UGameInstance* GI = GetGameInstance())
				{
					if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
					{
						if (Net->IsFieldConnected())
						{
							const float HalfH = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 52.0f;
							FVector GroundUE = CurUE;
							GroundUE.Z -= (static_cast<double>(HalfH) + MapMeshGroundOffsetZ);
							const FVector RanTarget = URanNetBridgeSubsystem::UnrealPosToRanPos(GroundUE, MapOrigin, MapScale);
							Net->SendMoveTo(RanTarget, 0);
						}
					}
				}
			}
		}
	}
}

void ARanPlayerCharacter::SetStyle3MagicCircleState(bool bEnabled, int32 QualityPreset, bool bInWorldGameplay)
{
	bStyle3MagicCircleEnabled = bEnabled;
	Style3MagicCirclePreset = FMath::Clamp(QualityPreset, 0, 3);
	bStyle3MagicCircleWorldActive = bInWorldGameplay;
	if (PcThaiNameplateWidget)
	{
		PcThaiNameplateWidget->SetRelativeLocation(FVector(0.0f, 0.0f, bVehicleMounted ? 78.0f : 68.0f));
	}
	bStyle3MagicCircleDirty = true;
	RefreshStyle3MagicCircle(true);
}

void ARanPlayerCharacter::RefreshStyle3MagicCircle(bool bForceImmediate)
{
	if (GroundRingMesh)
	{
		GroundRingMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -50.5f));
		GroundRingMesh->SetVisibility(false, true);
	}

	if (!GetWorld())
	{
		return;
	}

	const bool bShouldShow = bStyle3MagicCircleWorldActive && bStyle3MagicCircleEnabled;
	if (!bForceImmediate && !bShouldShow && !bStyle3MagicCircleDirty)
	{
		return;
	}

	const double CapHalfHeight = GetCapsuleComponent()
		? static_cast<double>(GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
		: 52.0;
	const float CircleScale = bVehicleMounted ? 1.22f : 1.0f;
	const FLinearColor GoldenRuneTint(1.0f, 0.72f, 0.16f, 1.0f);

	FRanStyle3VisualsManager::AttachOrUpdateMagicCircle(
		this,
		GoldenRuneTint,
		CircleScale,
		bShouldShow,
		bShouldShow,
		Style3MagicCirclePreset,
		CapHalfHeight);

	bStyle3MagicCircleDirty = false;
	MagicCircleUpdateAccum = 0.0f;
	LastMagicCircleWorldPos = GetActorLocation();
}

void ARanPlayerCharacter::ApplyCharacterShadowQuality(int32 QualityTier)
{
	CachedShadowQualityTier = FMath::Clamp(QualityTier, 0, 3);
	const bool bEnableContact = (CachedShadowQualityTier >= 1);
	const bool bEnableCapsule = (CachedShadowQualityTier >= 1);

	FRanCharacterAppearance::ApplyContactAndCapsuleShadows(GetMesh(), bEnableContact, bEnableCapsule, 0.25f);
	USkeletalMeshComponent* ModularSlots[9] = {
		FaceMesh.Get(), HairMesh.Get(), ArmorUpperMesh.Get(),
		ArmorLowerMesh.Get(), ArmorHandMesh.Get(), ArmorFootMesh.Get(), ArmorCostumeMesh.Get(),
		VehicleSkelMesh.Get(), PetSkelMesh.Get()
	};
	for (USkeletalMeshComponent* Comp : ModularSlots)
	{
		FRanCharacterAppearance::ApplyContactAndCapsuleShadows(Comp, bEnableContact, false, 0.25f);
	}
	UStaticMeshComponent* StaticSlots[3] = { EquippedWeaponMesh.Get(), EquippedWeaponMeshL.Get(), EquippedHeadMesh.Get() };
	for (UStaticMeshComponent* SMC : StaticSlots)
	{
		if (SMC)
		{
			SMC->bCastContactShadow = bEnableContact ? 1 : 0;
			SMC->MarkRenderStateDirty();
		}
	}
}

void ARanPlayerCharacter::ApplyCameraDof()
{
	if (!FollowCamera)
	{
		return;
	}
	FPostProcessSettings& PPS = FollowCamera->PostProcessSettings;
	FollowCamera->PostProcessBlendWeight = 1.0f;

	if (bPhotoModeActive)
	{
		const bool bDofOn = (PhotoApertureFstop > 0.1f);
		PPS.bOverride_DepthOfFieldFstop = bDofOn;
		PPS.bOverride_DepthOfFieldFocalDistance = bDofOn;
		PPS.bOverride_DepthOfFieldSensorWidth = bDofOn;
		if (bDofOn)
		{
			PPS.DepthOfFieldFstop = FMath::Clamp(PhotoApertureFstop, 1.2f, 16.0f);
			PPS.DepthOfFieldFocalDistance = FMath::Clamp(PhotoFocalDistance, 60.0f, 3000.0f);
			PPS.DepthOfFieldSensorWidth = 36.0f;
		}
		return;
	}

	if (bCharSelectStudioActive && bCharSelectSoftDofAllowed)
	{
		PPS.bOverride_DepthOfFieldFstop = true;
		PPS.bOverride_DepthOfFieldFocalDistance = true;
		PPS.bOverride_DepthOfFieldSensorWidth = true;
		PPS.bOverride_DepthOfFieldDepthBlurAmount = true;
		PPS.DepthOfFieldFstop = 1.6f;
		PPS.DepthOfFieldFocalDistance = 185.0f;
		PPS.DepthOfFieldSensorWidth = 36.0f;
		PPS.DepthOfFieldDepthBlurAmount = 0.5f;
		return;
	}

	if (bNpcDialogDofActive)
	{
		PPS.bOverride_DepthOfFieldFstop = true;
		PPS.bOverride_DepthOfFieldFocalDistance = true;
		PPS.bOverride_DepthOfFieldSensorWidth = true;
		PPS.DepthOfFieldFstop = 3.8f;
		PPS.DepthOfFieldFocalDistance = FMath::Max(160.0f, SmoothedArmLen + 80.0f);
		PPS.DepthOfFieldSensorWidth = 36.0f;
		return;
	}

	PPS.bOverride_DepthOfFieldFstop = false;
	PPS.bOverride_DepthOfFieldFocalDistance = false;
	PPS.bOverride_DepthOfFieldSensorWidth = false;
}

void ARanPlayerCharacter::RefreshCharSelectStudioTransform()
{
	if (AActor* Studio = CharSelectStudioActor.Get())
	{
		const FVector ActorLoc = GetActorLocation();
		const double CapHalfHeight = GetCapsuleComponent()
			? static_cast<double>(GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
			: 52.0;
		const FVector FloorPos(ActorLoc.X, ActorLoc.Y, ActorLoc.Z - CapHalfHeight);
		Studio->SetActorLocationAndRotation(FloorPos, GetActorRotation());
	}
}

void ARanPlayerCharacter::SetCharSelectStudioMode(bool bActive, bool bEnableSoftDof)
{
	bCharSelectStudioActive = bActive;
	bCharSelectSoftDofAllowed = bEnableSoftDof;

	UWorld* World = GetWorld();
	if (!bActive || !World)
	{
		for (auto& Pair : StudioDimmedLightOriginals)
		{
			if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(Pair.Key.Get()))
			{
				DLC->SetIntensity(Pair.Value);
				DLC->MarkRenderStateDirty();
			}
			else if (USkyLightComponent* SLC = Cast<USkyLightComponent>(Pair.Key.Get()))
			{
				SLC->SetIntensity(Pair.Value);
				SLC->MarkRenderStateDirty();
			}
		}
		StudioDimmedLightOriginals.Empty();

		if (AActor* Existing = CharSelectStudioActor.Get())
		{
			Existing->Destroy();
			CharSelectStudioActor.Reset();
		}
		ApplyCameraDof();
		return;
	}

	// Temporarily dim world DirectionalLight & SkyLight (0.15x) so studio 3-point lighting & dark cyclorama pop cleanly
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			if (const float* Orig = StudioDimmedLightOriginals.Find(DLC))
			{
				if (DLC->Intensity > (*Orig) * 0.25f)
				{
					StudioDimmedLightOriginals[DLC] = DLC->Intensity;
					DLC->SetIntensity(DLC->Intensity * 0.15f);
					DLC->MarkRenderStateDirty();
				}
			}
			else
			{
				StudioDimmedLightOriginals.Add(DLC, DLC->Intensity);
				DLC->SetIntensity(DLC->Intensity * 0.15f);
				DLC->MarkRenderStateDirty();
			}
		}
	}
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (USkyLightComponent* SLC = It->GetLightComponent())
		{
			if (const float* Orig = StudioDimmedLightOriginals.Find(SLC))
			{
				if (SLC->Intensity > (*Orig) * 0.25f)
				{
					StudioDimmedLightOriginals[SLC] = SLC->Intensity;
					SLC->SetIntensity(SLC->Intensity * 0.15f);
					SLC->MarkRenderStateDirty();
				}
			}
			else
			{
				StudioDimmedLightOriginals.Add(SLC, SLC->Intensity);
				SLC->SetIntensity(SLC->Intensity * 0.15f);
				SLC->MarkRenderStateDirty();
			}
		}
	}

	AActor* Studio = CharSelectStudioActor.Get();
	if (!Studio)
	{
		const FVector ActorLoc = GetActorLocation();
		const double CapHalfHeight = GetCapsuleComponent()
			? static_cast<double>(GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
			: 52.0;
		const FVector FloorPos(ActorLoc.X, ActorLoc.Y, ActorLoc.Z - CapHalfHeight);

		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.ObjectFlags |= RF_Transient;
		Studio = World->SpawnActor<AActor>(AActor::StaticClass(), FloorPos, GetActorRotation(), SP);
		if (Studio)
		{
			Studio->Tags.AddUnique(TEXT("RanCharSelectStudio"));
			USceneComponent* Root = NewObject<USceneComponent>(Studio, TEXT("StudioRoot"));
			Studio->SetRootComponent(Root);
			Root->RegisterComponent();
			Studio->SetActorLocationAndRotation(FloorPos, GetActorRotation());

			// 1. Pedestal (Blender SM_RanCharSelect_Pedestal if baked, else sleek dark reflective cylinder disc)
			UStaticMeshComponent* PedestalComp = NewObject<UStaticMeshComponent>(Studio, TEXT("CharSelectPedestal"));
			PedestalComp->SetupAttachment(Root);
			PedestalComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			PedestalComp->SetCastShadow(true);
			if (UStaticMesh* PedestalSM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RanChars/Accessories/SM_RanCharSelect_Pedestal.SM_RanCharSelect_Pedestal")))
			{
				PedestalComp->SetStaticMesh(PedestalSM);
				const FBox Box = PedestalSM->GetBoundingBox();
				PedestalComp->SetRelativeLocation(FVector(0.0f, 0.0f, -Box.Max.Z));
			}
			else if (UStaticMesh* CylSM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
			{
				PedestalComp->SetStaticMesh(CylSM);
				PedestalComp->SetRelativeScale3D(FVector(1.55f, 1.55f, 0.08f));
				PedestalComp->SetRelativeLocation(FVector(0.0f, 0.0f, -4.0f));
				if (UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
				{
					if (UMaterialInstanceDynamic* PedMat = UMaterialInstanceDynamic::Create(BaseMat, Studio))
					{
						PedMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.05f, 0.07f, 0.11f));
						PedestalComp->SetMaterial(0, PedMat);
					}
				}
			}
			PedestalComp->RegisterComponent();

			// 2. Under/rim-pedestal Magic Circle (raised slightly above pedestal top Z=0 so it is never buried)
			if (UStaticMesh* PlaneSM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
			{
				UStaticMeshComponent* CircleComp = NewObject<UStaticMeshComponent>(Studio, TEXT("CharSelectMagicCircle"));
				CircleComp->SetupAttachment(Root);
				CircleComp->SetStaticMesh(PlaneSM);
				CircleComp->SetRelativeLocation(FVector(0.0f, 0.0f, 0.6f));
				CircleComp->SetRelativeScale3D(FVector(3.8f, 3.8f, 1.0f));
				CircleComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				CircleComp->SetCastShadow(false);
				if (UMaterialInterface* CircleMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanMagicCircle_Emissive.M_RanMagicCircle_Emissive")))
				{
					if (UMaterialInstanceDynamic* CircleMID = UMaterialInstanceDynamic::Create(CircleMat, Studio))
					{
						CircleMID->SetVectorParameterValue(TEXT("CircleTint"), FLinearColor(0.98f, 0.74f, 0.20f, 0.88f));
						CircleMID->SetScalarParameterValue(TEXT("GlowIntensity"), 1.35f);
						CircleComp->SetMaterial(0, CircleMID);
					}
				}
				CircleComp->RegisterComponent();
			}

			// 3. Ambient Floating Dust Motes
			if (UNiagaraSystem* DustSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/RanEffects/Niagara/NS_Ran_DustMotes.NS_Ran_DustMotes")))
			{
				UNiagaraComponent* DustComp = NewObject<UNiagaraComponent>(Studio, TEXT("CharSelectDustMotes"));
				DustComp->SetupAttachment(Root);
				DustComp->SetRelativeLocation(FVector(0.0f, 0.0f, 55.0f));
				DustComp->SetAsset(DustSys);
				DustComp->SetVariableFloat(TEXT("User.VfxScale"), 0.85f);
				DustComp->SetVariableFloat(TEXT("User.SpawnRateScale"), 1.35f);
				DustComp->RegisterComponent();
				DustComp->Activate(true);
			}

			// 4. 3-Point Studio Lights (Warm Key + Cool Rim + Soft Fill)
			auto MakeStudioLight = [&](const TCHAR* CompName, const FVector& RelLoc, const FLinearColor& Col, float Intensity, float Radius)
			{
				UPointLightComponent* Light = NewObject<UPointLightComponent>(Studio, CompName);
				Light->SetupAttachment(Root);
				Light->SetRelativeLocation(RelLoc);
				Light->bUseInverseSquaredFalloff = false;
				Light->SetLightFalloffExponent(1.6f);
				Light->SetSourceRadius(24.0f);
				Light->SetLightColor(Col);
				Light->SetIntensity(Intensity);
				Light->SetAttenuationRadius(Radius);
				Light->SetCastShadows(false);
				Light->RegisterComponent();
			};
			MakeStudioLight(TEXT("CharSelectKeyLight"),  FVector(150.0f,  110.0f, 135.0f), FLinearColor(1.00f, 0.90f, 0.78f), 18.0f, 480.0f);
			MakeStudioLight(TEXT("CharSelectRimLight"),  FVector(-140.0f, -95.0f, 120.0f), FLinearColor(0.32f, 0.76f, 1.00f), 26.0f, 420.0f);
			MakeStudioLight(TEXT("CharSelectFillLight"), FVector(110.0f, -135.0f,  65.0f), FLinearColor(0.84f, 0.88f, 1.00f), 8.0f, 420.0f);

			// 5. Sleek Dark Studio Cyclorama Backdrop (360-deg two-sided matte navy-obsidian cylinder enclosing the showcase)
			if (UStaticMesh* CylSM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
			{
				UStaticMeshComponent* BackdropComp = NewObject<UStaticMeshComponent>(Studio, TEXT("CharSelectStudioBackdrop"));
				BackdropComp->SetupAttachment(Root);
				BackdropComp->SetStaticMesh(CylSM);
				BackdropComp->SetRelativeLocation(FVector(0.0f, 0.0f, 180.0f));
				BackdropComp->SetRelativeScale3D(FVector(7.2f, 7.2f, 5.5f));
				BackdropComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				BackdropComp->SetCastShadow(false);
				if (UMaterialInterface* StudioMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanStudioBackdrop.M_RanStudioBackdrop")))
				{
					BackdropComp->SetMaterial(0, StudioMat);
				}
				BackdropComp->RegisterComponent();
			}

			CharSelectStudioActor = Studio;
		}
	}
	RefreshCharSelectStudioTransform();
	ApplyCameraDof();
}

void ARanPlayerCharacter::SetNpcDialogDofActive(bool bActive)
{
	if (bNpcDialogDofActive == bActive)
	{
		return;
	}
	bNpcDialogDofActive = bActive;
	ApplyCameraDof();
}

void ARanPlayerCharacter::SetPhotoModeActive(bool bActive, float InFocalDistance, float InApertureFstop)
{
	bPhotoModeActive = bActive;
	if (bActive)
	{
		PhotoFocalDistance = FMath::Clamp(InFocalDistance, 60.0f, 3000.0f);
		PhotoApertureFstop = (InApertureFstop <= 0.1f) ? 0.0f : FMath::Clamp(InApertureFstop, 1.2f, 16.0f);
		if (PcThaiNameplateWidget)
		{
			PcThaiNameplateWidget->SetVisibility(false, true);
		}
	}
	ApplyCameraDof();
}

void ARanPlayerCharacter::UpdatePhotoModeCameraSettings(float InArmLen, float InFocalDistance, float InApertureFstop)
{
	TargetArmLen = FMath::Clamp(InArmLen, 95.0f, 1400.0f);
	PhotoFocalDistance = FMath::Clamp(InFocalDistance, 60.0f, 3000.0f);
	PhotoApertureFstop = (InApertureFstop <= 0.1f) ? 0.0f : FMath::Clamp(InApertureFstop, 1.2f, 16.0f);
	if (CameraBoom && FMath::Abs(SmoothedArmLen - TargetArmLen) < 5.0f)
	{
		SmoothedArmLen = TargetArmLen;
		CameraBoom->TargetArmLength = TargetArmLen;
	}
	ApplyCameraDof();
}

void ARanPlayerCharacter::SetTransformSkin(int32 SkinID, const FString& ChfFile)
{
	if (SkinID < 0 || ChfFile.TrimStartAndEnd().IsEmpty())
	{
		if (ActiveTransformSkinID < 0)
		{
			return;
		}
		ActiveTransformSkinID = -1;
		ActiveTransformChf.Reset();

		SetClassMesh(CurrentWeaponClassIdx);

		auto RestoreSlot = [&](USkeletalMeshComponent* Comp, int32 RegionSlot)
		{
			if (Comp && Comp->GetSkeletalMeshAsset())
			{
				Comp->SetLeaderPoseComponent(GetMesh());
				Comp->SetVisibility(true, true);
				if (RegionSlot >= 0)
				{
					FRanCharacterAppearance::SetBaseBodyRegionVisible(GetMesh(), RegionSlot, false);
				}
			}
		};
		RestoreSlot(FaceMesh.Get(), -1);
		RestoreSlot(HairMesh.Get(), -1);
		RestoreSlot(ArmorUpperMesh.Get(), 1);
		RestoreSlot(ArmorLowerMesh.Get(), 2);
		RestoreSlot(ArmorHandMesh.Get(), 3);
		RestoreSlot(ArmorFootMesh.Get(), 4);
		RestoreSlot(ArmorCostumeMesh.Get(), 14);
		if (bUsingSkelHeadGear) RestoreSlot(HeadGearSkelMesh.Get(), -1);
		if (bUsingSkelWings && bWingsEquipped) RestoreSlot(WingsSkelMesh.Get(), -1);
		if (bUsingSkelWeaponR && !bTransformHiddenWeapon)
		{
			if (bSkelWeaponRAttachedToSocket && WeaponSkelMeshR && WeaponSkelMeshR->GetSkeletalMeshAsset())
			{
				AttachBowSkelMeshToHandOrWhal(GetMesh(), WeaponSkelMeshR, WeaponSkelMeshR->GetSkeletalMeshAsset(), bIsFemaleCharacter, true);
			}
			else
			{
				RestoreSlot(WeaponSkelMeshR.Get(), -1);
			}
		}
		if (bUsingSkelWeaponL && bLeftHandWeaponActive && !bTransformHiddenWeapon) RestoreSlot(WeaponSkelMeshL.Get(), -1);
		if (EquippedHeadMesh && !bUsingSkelHeadGear && EquippedHeadMesh->GetStaticMesh())
		{
			EquippedHeadMesh->SetVisibility(true, true);
		}
		if (WingsMesh && !bUsingSkelWings && bWingsEquipped)
		{
			WingsMesh->SetVisibility(true, true);
		}
		if (EquippedWeaponMesh)
		{
			EquippedWeaponMesh->SetVisibility(!bUsingSkelWeaponR && !bTransformHiddenWeapon, true);
		}
		if (EquippedWeaponMeshL)
		{
			EquippedWeaponMeshL->SetVisibility(!bUsingSkelWeaponL && bLeftHandWeaponActive && !bTransformHiddenWeapon, true);
		}
		bTransformHiddenWeapon = false;
		return;
	}

	if (ActiveTransformSkinID == SkinID && ActiveTransformChf.Equals(ChfFile, ESearchCase::IgnoreCase))
	{
		return;
	}

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FString MeshPath = FRanCharacterAppearance::ResolveTransformSkinMeshPath(Net, ChfFile);
	USkeletalMesh* TransMesh = !MeshPath.IsEmpty() ? LoadObject<USkeletalMesh>(nullptr, *MeshPath) : nullptr;
	if (!TransMesh || !GetMesh())
	{
		return;
	}

	if (ActiveTransformSkinID < 0)
	{
		const bool bHasVisibleSkelR = bUsingSkelWeaponR && WeaponSkelMeshR && WeaponSkelMeshR->IsVisible();
		const bool bHasVisibleSkelL = bUsingSkelWeaponL && bLeftHandWeaponActive && WeaponSkelMeshL && WeaponSkelMeshL->IsVisible();
		const bool bHasVisibleStaticR = !bUsingSkelWeaponR && EquippedWeaponMesh && EquippedWeaponMesh->IsVisible();
		bTransformHiddenWeapon = !bWeaponVisibleDesired && !bHasVisibleSkelR && !bHasVisibleSkelL && !bHasVisibleStaticR;
	}
	ActiveTransformSkinID = SkinID;
	ActiveTransformChf = ChfFile;

	USkeletalMeshComponent* ModularSlots[11] = {
		FaceMesh.Get(), HairMesh.Get(), ArmorUpperMesh.Get(), ArmorLowerMesh.Get(),
		ArmorHandMesh.Get(), ArmorFootMesh.Get(), ArmorCostumeMesh.Get(),
		HeadGearSkelMesh.Get(), WeaponSkelMeshR.Get(), WeaponSkelMeshL.Get(), WingsSkelMesh.Get()
	};
	for (USkeletalMeshComponent* SlotComp : ModularSlots)
	{
		if (SlotComp)
		{
			SlotComp->SetLeaderPoseComponent(nullptr);
			SlotComp->SetVisibility(false, true);
		}
	}
	if (EquippedHeadMesh) EquippedHeadMesh->SetVisibility(false, true);
	if (WingsMesh) WingsMesh->SetVisibility(false, true);
	if (EquippedWeaponMesh) EquippedWeaponMesh->SetVisibility(false, true);
	if (EquippedWeaponMeshL) EquippedWeaponMeshL->SetVisibility(false, true);

	GetMesh()->SetSkeletalMesh(TransMesh);
	GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f));
	GetMesh()->SetRelativeScale3D(FVector(0.54f));
	GetMesh()->SetVisibility(true, true);

	IdleAnim = FRanNpcAnimHelper::LoadEntityClip(TransMesh, TEXT("Idle"));
	WalkAnim = FRanNpcAnimHelper::LoadEntityClip(TransMesh, TEXT("Walk"));
	if (!WalkAnim) WalkAnim = IdleAnim;
	RunAnim = FRanNpcAnimHelper::LoadEntityClip(TransMesh, TEXT("Run"));
	if (!RunAnim) RunAnim = WalkAnim;
	HitAnim = FRanNpcAnimHelper::LoadEntityClip(TransMesh, TEXT("Hit"));
	AttackAnim = FRanNpcAnimHelper::LoadEntityClip(TransMesh, TEXT("Attack"));
	if (!AttackAnim) AttackAnim = IdleAnim;
	Attack2Anim = AttackAnim;
	Attack3Anim = AttackAnim;
	SkillAnim = FRanNpcAnimHelper::LoadEntityClip(TransMesh, TEXT("Skill"));
	if (!SkillAnim) SkillAnim = AttackAnim;
	Skill2Anim = SkillAnim;
	Skill3Anim = SkillAnim;

	if (IdleAnim)
	{
		GetMesh()->PlayAnimation(IdleAnim, true);
		LastAppliedAnim = IdleAnim;
		bIsPlayingWalk = false;
		GetMesh()->TickAnimation(0.0f, false);
		GetMesh()->RefreshBoneTransforms();
	}
}
