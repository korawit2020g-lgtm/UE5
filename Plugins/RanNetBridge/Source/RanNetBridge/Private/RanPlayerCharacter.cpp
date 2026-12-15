#include "RanPlayerCharacter.h"
#include "RanCharacterAppearance.h"
#include "RanGameMode.h"
#include "RanNetBridgeSubsystem.h"
#include "RanRemotePlayerManager.h"
#include "RanProceduralTextures.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameInstance.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"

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
	static ConstructorHelpers::FObjectFinder<UAnimSequence> AttackAnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Attack.SKM_RanPlayer_MasterSword_Attack"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> SkillAnimFinder(
		TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_MasterSword_Skill.SKM_RanPlayer_MasterSword_Skill"));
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
	if (AttackAnimFinder.Succeeded()) AttackAnim = AttackAnimFinder.Object;
	if (SkillAnimFinder.Succeeded()) SkillAnim = SkillAnimFinder.Object;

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

	// Ground Indicator Ring
	GroundRingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundRingMesh"));
	GroundRingMesh->SetupAttachment(RootComponent);
	GroundRingMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -94.0f));
	GroundRingMesh->SetRelativeScale3D(FVector(0.95f, 0.95f, 0.015f));
	GroundRingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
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
	if (GetMesh())
	{
		EquippedHeadMesh->SetupAttachment(GetMesh(), TEXT("Bip01_Head"));
	}
	else
	{
		EquippedHeadMesh->SetupAttachment(RootComponent);
	}
	EquippedHeadMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 4.0f));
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

	// Phase S: 3D Vehicle (Astral Bike / Hoverboard), Phoenix Wings, and Companion Pet
	VehicleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VehicleMesh"));
	VehicleMesh->SetupAttachment(RootComponent);
	VehicleMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -88.0f));
	VehicleMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	VehicleMesh->SetRelativeScale3D(FVector(1.0f));
	VehicleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VehicleMesh->SetVisibility(false);

	VehicleThrusterLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("VehicleThrusterLight"));
	VehicleThrusterLight->SetupAttachment(VehicleMesh);
	VehicleThrusterLight->SetRelativeLocation(FVector(0.0f, 0.0f, 12.0f));
	VehicleThrusterLight->SetLightColor(FLinearColor(0.15f, 0.85f, 1.0f));
	VehicleThrusterLight->SetIntensity(3200.0f);
	VehicleThrusterLight->SetAttenuationRadius(360.0f);
	VehicleThrusterLight->SetCastShadows(false);
	VehicleThrusterLight->SetVisibility(false);

	WingsMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WingsMesh"));
	WingsMesh->SetupAttachment(RootComponent);
	WingsMesh->SetRelativeLocation(FVector(-26.0f, 0.0f, 24.0f));
	WingsMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	WingsMesh->SetRelativeScale3D(FVector(1.45f, 0.25f, 0.85f));
	WingsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WingsMesh->SetVisibility(false);

	PetMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PetMesh"));
	PetMesh->SetupAttachment(RootComponent);
	PetMesh->SetRelativeLocation(FVector(-45.0f, 75.0f, -40.0f));
	PetMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	PetMesh->SetRelativeScale3D(FVector(0.38f));
	PetMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PetMesh->SetVisibility(false);

	// Optional static fallback component (unused when rigged SkeletalMesh is active)
	RanCharMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RanCharMesh"));
	RanCharMesh->SetupAttachment(RootComponent);
	RanCharMesh->SetVisibility(false, true);
	RanCharMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	bUsingRanStaticModel = false;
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
}

void ARanPlayerCharacter::SetLobbyCameraMode(bool bLobbyMode, float LobbyYaw)
{
	if (bLobbyMode)
	{
		CameraPitch = -10.0f;
		CameraYaw = LobbyYaw;
		TargetArmLen = 200.0f;
		if (CameraBoom)
		{
			// Frame the 0.54x exact 1:1 Client-proportioned hero cleanly on the right of the Login box
			CameraBoom->SocketOffset = FVector(0.0f, -62.0f, 12.0f);
		}
	}
	else
	{
		CameraPitch = -26.0f;
		TargetArmLen = 380.0f;
		if (CameraBoom)
		{
			CameraBoom->SocketOffset = FVector::ZeroVector;
		}
	}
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
	if (CameraBoom)
	{
		CameraBoom->SocketOffset = FVector(0.0f, 0.0f, 4.0f);
		CameraBoom->TargetArmLength = TargetArmLen;
		CameraBoom->SetRelativeRotation(FRotator(CameraPitch, CameraYaw, 0.0f));
	}
}

void ARanPlayerCharacter::SetGenderFemale(bool bFemale)
{
	if (bIsFemaleCharacter == bFemale) return;
	bIsFemaleCharacter = bFemale;
	for (int32 s : {1, 2, 3, 4, 14}) ClearBodyArmorSlot(s);
	SetClassMesh(CurrentWeaponClassIdx);
	SetFaceStyle(CurrentFaceIdx);
	SetHairStyle(CurrentHairIdx, CurrentHairColor);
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
		UEPos.Z = SnappedGroundZ + 53.0;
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

void ARanPlayerCharacter::TriggerAttackAnim()
{
	AttackAnimTimer = 0.45f;
	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		if (AttackAnim)
		{
			SkelMesh->PlayAnimation(AttackAnim, false);
			bIsPlayingWalk = false;
		}
	}
}

void ARanPlayerCharacter::TriggerSkillAnim()
{
	AttackAnimTimer = 0.70f;
	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		if (SkillAnim)
		{
			SkelMesh->PlayAnimation(SkillAnim, false);
			bIsPlayingWalk = false;
		}
	}
}

void ARanPlayerCharacter::SetWeaponVisible(bool bVisible)
{
	if (EquippedWeaponMesh)
	{
		EquippedWeaponMesh->SetVisibility(bVisible, true);
	}
	if (EquippedWeaponMeshL)
	{
		EquippedWeaponMeshL->SetVisibility(bVisible && bLeftHandWeaponActive, true);
	}
	if (WeaponAuraShellMesh)
	{
		WeaponAuraShellMesh->SetVisibility(bVisible && CurrentWeaponUpgradeGrade >= 7, true);
	}
	if (WeaponAuraLight)
	{
		WeaponAuraLight->SetVisibility(bVisible && CurrentWeaponUpgradeGrade >= 7);
	}
}

void ARanPlayerCharacter::ToggleVehicle(int32 StyleIdx)
{
	if (StyleIdx >= 0)
	{
		VehicleStyleIdx = FMath::Clamp(StyleIdx, 0, 1);
		bVehicleMounted = true;
	}
	else
	{
		bVehicleMounted = !bVehicleMounted;
	}

	if (VehicleMesh)
	{
		if (bVehicleMounted)
		{
			const TCHAR* AssetPath = (VehicleStyleIdx == 0)
				? TEXT("/Game/RanChars/Accessories/SM_RanVehicle_Bike.SM_RanVehicle_Bike")
				: TEXT("/Game/RanChars/Accessories/SM_RanVehicle_Board.SM_RanVehicle_Board");
			if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, AssetPath))
			{
				VehicleMesh->SetStaticMesh(M);
				VehicleMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f));
				VehicleMesh->SetRelativeScale3D(FVector(0.54f));
			}
			else if (UStaticMesh* Fallback = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
			{
				VehicleMesh->SetStaticMesh(Fallback);
				VehicleMesh->SetRelativeScale3D(FVector(1.8f, 0.65f, 0.25f));
				ApplyMeshColor(VehicleMesh, FLinearColor(0.10f, 0.78f, 1.0f));
			}
		}
		VehicleMesh->SetVisibility(bVehicleMounted);
	}
	if (VehicleThrusterLight)
	{
		VehicleThrusterLight->SetLightColor(VehicleStyleIdx == 0 ? FLinearColor(0.15f, 0.85f, 1.0f) : FLinearColor(1.0f, 0.72f, 0.18f));
		VehicleThrusterLight->SetVisibility(bVehicleMounted);
	}
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = bVehicleMounted ? 860.0f : 480.0f;
	}
}

void ARanPlayerCharacter::ToggleWings()
{
	bWingsEquipped = !bWingsEquipped;
	if (WingsMesh)
	{
		if (bWingsEquipped)
		{
			if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RanChars/Accessories/SM_RanWings_Phoenix.SM_RanWings_Phoenix")))
			{
				WingsMesh->SetStaticMesh(M);
				WingsMesh->SetRelativeLocation(FVector(-16.0f, 0.0f, 14.0f));
				WingsMesh->SetRelativeScale3D(FVector(0.44f));
				if (UMaterialInterface* GoldWingMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_Aura_Plus9_Gold.M_Aura_Plus9_Gold")))
				{
					const int32 NumWM = FMath::Max(1, WingsMesh->GetNumMaterials());
					for (int32 m = 0; m < NumWM; ++m)
					{
						WingsMesh->SetMaterial(m, GoldWingMat);
					}
				}
			}
			else if (UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")))
			{
				WingsMesh->SetStaticMesh(Cone);
				WingsMesh->SetRelativeScale3D(FVector(0.22f, 1.65f, 0.95f));
				ApplyMeshColor(WingsMesh, FLinearColor(1.0f, 0.52f, 0.10f));
			}
		}
		WingsMesh->SetVisibility(bWingsEquipped);
	}
}

void ARanPlayerCharacter::TogglePet()
{
	bPetActive = !bPetActive;
	if (PetMesh)
	{
		if (bPetActive)
		{
			if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RanChars/Accessories/SM_RanPet_Cat.SM_RanPet_Cat")))
			{
				PetMesh->SetStaticMesh(M);
				PetMesh->SetRelativeScale3D(FVector(1.0f));
			}
			else if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
			{
				PetMesh->SetStaticMesh(Sphere);
				PetMesh->SetRelativeScale3D(FVector(0.36f));
				ApplyMeshColor(PetMesh, FLinearColor(0.95f, 0.82f, 0.30f));
			}
		}
		PetMesh->SetVisibility(bPetActive);
	}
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
		return LoadObject<UAnimSequence>(nullptr, *FullPath);
	};

	if (UAnimSequence* A = LoadWeaponClip(TEXT("Idle")))   IdleAnim = A;
	if (UAnimSequence* A = LoadWeaponClip(TEXT("Walk")))   WalkAnim = A;
	if (UAnimSequence* A = LoadWeaponClip(TEXT("Attack"))) AttackAnim = A;
	if (UAnimSequence* A = LoadWeaponClip(TEXT("Skill")))  SkillAnim = A;

	if (IdleAnim)
	{
		GetMesh()->PlayAnimation(IdleAnim, true);
		bIsPlayingWalk = false;
		GetMesh()->TickAnimation(0.0f, false);
		GetMesh()->RefreshBoneTransforms();
	}
	if (EquippedWeaponMesh)
	{
		const FName HandSocket = GetMesh()->DoesSocketExist(TEXT("Bip01_R_Hand")) ? FName(TEXT("Bip01_R_Hand")) : FName(NAME_None);
		EquippedWeaponMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, HandSocket);
		EquippedWeaponMesh->SetUsingAbsoluteScale(true);
	}
	if (EquippedWeaponMeshL)
	{
		const FName LeftSocket = GetMesh()->DoesSocketExist(TEXT("Bip01_L_Hand")) ? FName(TEXT("Bip01_L_Hand")) : FName(NAME_None);
		EquippedWeaponMeshL->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, LeftSocket);
		EquippedWeaponMeshL->SetUsingAbsoluteScale(true);
	}
	USkeletalMeshComponent* Slots[7] = { FaceMesh.Get(), HairMesh.Get(), ArmorUpperMesh.Get(), ArmorLowerMesh.Get(), ArmorHandMesh.Get(), ArmorFootMesh.Get(), ArmorCostumeMesh.Get() };
	for (USkeletalMeshComponent* S : Slots)
	{
		if (S)
		{
			S->SetLeaderPoseComponent(GetMesh());
		}
	}
	FRanCharacterAppearance::SetBaseFaceHairSectionsVisible(
		GetMesh(),
		!(FaceMesh && FaceMesh->IsVisible() && FaceMesh->GetSkeletalMeshAsset()),
		!(HairMesh && HairMesh->IsVisible() && HairMesh->GetSkeletalMeshAsset()));
}

void ARanPlayerCharacter::SetWeaponType(int32 ClassIdx)
{
	CurrentWeaponClassIdx = FMath::Clamp(ClassIdx, 0, 6);
	SetClassMesh(CurrentWeaponClassIdx);
	if (!EquippedWeaponMesh) return;

	const FRanWeaponGripSpec& Grip = FRanCharacterAppearance::GetWeaponGripSpec(CurrentWeaponClassIdx, bIsFemaleCharacter);
	UStaticMesh* TargetMesh = WeaponMeshSword;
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
	if (!TargetMesh && Grip.MeshPath)
	{
		TargetMesh = LoadObject<UStaticMesh>(nullptr, Grip.MeshPath);
	}

	const bool bWasVisible = EquippedWeaponMesh->IsVisible();
	if (TargetMesh)
	{
		const FVector RelLocR = FRanCharacterAppearance::ComputeHandRelativeLocation(
			GetMesh(), TEXT("Bip01_R_Hand"), Grip.RightRelRotation, Grip.RightGripPointCm, Grip.WorldScale, Grip.RightPalmOffsetCm);
		EquippedWeaponMesh->EmptyOverrideMaterials();
		WeaponAuraDynMat = nullptr;
		EquippedWeaponMesh->SetStaticMesh(TargetMesh);
		EquippedWeaponMesh->SetRelativeLocation(RelLocR);
		EquippedWeaponMesh->SetRelativeRotation(Grip.RightRelRotation);
		EquippedWeaponMesh->SetUsingAbsoluteScale(true);
		EquippedWeaponMesh->SetWorldScale3D(FVector(Grip.WorldScale));
		EquippedWeaponMesh->SetVisibility(bWasVisible, true);
	}

	bLeftHandWeaponActive = Grip.bDefaultDualWield;
	if (EquippedWeaponMeshL && TargetMesh)
	{
		const FVector RelLocL = FRanCharacterAppearance::ComputeHandRelativeLocation(
			GetMesh(), TEXT("Bip01_L_Hand"), Grip.LeftRelRotation, Grip.LeftGripPointCm, Grip.WorldScale, Grip.LeftPalmOffsetCm);
		EquippedWeaponMeshL->SetStaticMesh(TargetMesh);
		EquippedWeaponMeshL->SetRelativeLocation(RelLocL);
		EquippedWeaponMeshL->SetRelativeRotation(Grip.LeftRelRotation);
		EquippedWeaponMeshL->SetUsingAbsoluteScale(true);
		EquippedWeaponMeshL->SetWorldScale3D(FVector(Grip.WorldScale));
		EquippedWeaponMeshL->SetVisibility(bWasVisible && bLeftHandWeaponActive, true);
	}

	// Re-apply active upgrade glow aura on the newly equipped weapon
	SetWeaponUpgradeAura(CurrentWeaponUpgradeGrade);
}

void ARanPlayerCharacter::SetCustomWeaponMesh(const FString& GearAssetName, int32 WeaponArchetypeOverride)
{
	if (!EquippedWeaponMesh || GearAssetName.IsEmpty()) return;
	const FString MeshPath = FString::Printf(TEXT("/Game/RanChars/Gear/%s.%s"), *GearAssetName, *GearAssetName);
	if (UStaticMesh* CustomMesh = LoadObject<UStaticMesh>(nullptr, *MeshPath))
	{
		const int32 Archetype = (WeaponArchetypeOverride >= 0)
			? FMath::Clamp(WeaponArchetypeOverride, 0, 6)
			: FRanCharacterAppearance::DetectWeaponArchetype(0, GearAssetName, GearAssetName);
		const FRanWeaponGripSpec& Grip = FRanCharacterAppearance::GetWeaponGripSpec(Archetype, bIsFemaleCharacter);
		const float WScale = FMath::Max(Grip.WorldScale, 0.46f);
		const FVector RelLocR = FRanCharacterAppearance::ComputeHandRelativeLocation(
			GetMesh(), TEXT("Bip01_R_Hand"), Grip.RightRelRotation, Grip.RightGripPointCm, WScale, Grip.RightPalmOffsetCm);
		EquippedWeaponMesh->EmptyOverrideMaterials();
		WeaponAuraDynMat = nullptr;
		EquippedWeaponMesh->SetStaticMesh(CustomMesh);
		EquippedWeaponMesh->SetRelativeLocation(RelLocR);
		EquippedWeaponMesh->SetRelativeRotation(Grip.RightRelRotation);
		EquippedWeaponMesh->SetUsingAbsoluteScale(true);
		EquippedWeaponMesh->SetWorldScale3D(FVector(WScale));
		EquippedWeaponMesh->SetVisibility(true, true);
		SetWeaponUpgradeAura(CurrentWeaponUpgradeGrade);
	}
}

void ARanPlayerCharacter::SetLeftWeaponVisible(bool bVisible, const FString& GearAssetName)
{
	bLeftHandWeaponActive = bVisible;
	if (!EquippedWeaponMeshL) return;
	if (!bVisible)
	{
		EquippedWeaponMeshL->SetVisibility(false, true);
		return;
	}
	const FRanWeaponGripSpec& Grip = FRanCharacterAppearance::GetWeaponGripSpec(CurrentWeaponClassIdx, bIsFemaleCharacter);
	UStaticMesh* LMesh = nullptr;
	if (!GearAssetName.IsEmpty())
	{
		LMesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/RanChars/Gear/%s.%s"), *GearAssetName, *GearAssetName));
	}
	if (!LMesh)
	{
		LMesh = EquippedWeaponMesh ? EquippedWeaponMesh->GetStaticMesh() : nullptr;
	}
	if (LMesh)
	{
		const FVector RelLocL = FRanCharacterAppearance::ComputeHandRelativeLocation(
			GetMesh(), TEXT("Bip01_L_Hand"), Grip.LeftRelRotation, Grip.LeftGripPointCm, Grip.WorldScale, Grip.LeftPalmOffsetCm);
		EquippedWeaponMeshL->SetStaticMesh(LMesh);
		EquippedWeaponMeshL->SetRelativeLocation(RelLocL);
		EquippedWeaponMeshL->SetRelativeRotation(Grip.LeftRelRotation);
		EquippedWeaponMeshL->SetUsingAbsoluteScale(true);
		EquippedWeaponMeshL->SetWorldScale3D(FVector(Grip.WorldScale));
		EquippedWeaponMeshL->SetVisibility(EquippedWeaponMesh && EquippedWeaponMesh->IsVisible(), true);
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
	if (!EquippedHeadMesh) return;
	if (GearAssetName.IsEmpty())
	{
		EquippedHeadMesh->SetVisibility(false, true);
		return;
	}
	const FString MeshPath = FString::Printf(TEXT("/Game/RanChars/Gear/%s.%s"), *GearAssetName, *GearAssetName);
	if (UStaticMesh* HeadMesh = LoadObject<UStaticMesh>(nullptr, *MeshPath))
	{
		EquippedHeadMesh->SetStaticMesh(HeadMesh);
		EquippedHeadMesh->SetVisibility(true, true);
	}
}

FString ARanPlayerCharacter::ResolveBodyArmorMeshPath(int32 SlotIndex, int32 MainID, int32 SubID, bool bFemale, const FString& CpsFileName)
{
	return FRanCharacterAppearance::ResolveBodyArmorMeshPath(SlotIndex, MainID, SubID, bFemale, CpsFileName);
}

void ARanPlayerCharacter::SetBodyArmorVariant(int32 SlotIndex, int32 MainID, int32 SubID)
{
	// Step 2 + v3.2.0: Direct ItemCpsMap (.cps -> SKM_*Armor_Cps_*) + starter fallback modular 3D body armor!
	if (!GetMesh()) return;
	FString CpsFileName;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			CpsFileName = Net->GetItemCpsFileName(MainID, SubID);
		}
	}
	const FString MeshPath = ResolveBodyArmorMeshPath(SlotIndex, MainID, SubID, bIsFemaleCharacter, CpsFileName);
	if (MeshPath.IsEmpty()) return;

	USkeletalMeshComponent* TargetSlot = nullptr;
	if (SlotIndex == 1) TargetSlot = ArmorUpperMesh.Get();
	else if (SlotIndex == 2) TargetSlot = ArmorLowerMesh.Get();
	else if (SlotIndex == 3) TargetSlot = ArmorHandMesh.Get();
	else if (SlotIndex == 4) TargetSlot = ArmorFootMesh.Get();
	else if (SlotIndex == 14) TargetSlot = ArmorCostumeMesh.Get();
	if (!TargetSlot) return;

	if (USkeletalMesh* ArmorSkel = LoadObject<USkeletalMesh>(nullptr, *MeshPath))
	{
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
		UE_LOG(LogTemp, Display, TEXT("[RanPlayer] Equipped 3D Skeletal Armor (Female=%d) Slot=%d Item=(%d,%d) Cps='%s' -> %s"),
			bIsFemaleCharacter ? 1 : 0, SlotIndex, MainID, SubID, *CpsFileName, *MeshPath);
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
	if (PresetIdx == 1)
	{
		SetBodyArmorVariant(14, 0, 0); // Male: School Uniform | Female: Party Dress
	}
	else if (PresetIdx == 2)
	{
		SetBodyArmorVariant(14, 0, 1); // 10th Anniversary Suit (Male & Female)
	}
	else
	{
		// Modular 4-piece Dandy Jacket + Pants/Skirt + Gloves + Boots (Male & Female!)
		ClearBodyArmorSlot(14);
		SetBodyArmorVariant(1, 10, PresetIdx - 3);
		SetBodyArmorVariant(2, 20, 0);
		SetBodyArmorVariant(3, 30, 0);
		SetBodyArmorVariant(4, 40, 0);
	}
}

void ARanPlayerCharacter::SetWeaponUpgradeAura(int32 Grade)
{
	CurrentWeaponUpgradeGrade = FMath::Max(0, Grade);
	if (!EquippedWeaponMesh) return;

	const FRanWeaponAuraSpec AuraSpec = FRanCharacterAppearance::GetWeaponAuraSpec(CurrentWeaponUpgradeGrade);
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
		EquippedWeaponMesh->EmptyOverrideMaterials();
		WeaponAuraDynMat = nullptr;
		return;
	}

	const FLinearColor AuraColor = AuraSpec.Color;
	const float LightIntensity = AuraSpec.LightIntensity;
	const float AttenRadius = AuraSpec.AttenRadius;
	const float EmissiveBoost = AuraSpec.EmissiveBoost;
	const TCHAR* AuraMatPath = AuraSpec.MaterialPath;

	WeaponAuraBaseIntensity = LightIntensity;
	if (WeaponAuraLight)
	{
		WeaponAuraLight->SetLightColor(AuraColor);
		WeaponAuraLight->SetIntensity(LightIntensity);
		WeaponAuraLight->SetAttenuationRadius(AttenRadius);
		WeaponAuraLight->SetVisibility(EquippedWeaponMesh->IsVisible());
	}

	// Render additive emissive 3D Aura Shell around the equipped weapon (+7/+9/+11/+15)
	if (WeaponAuraShellMesh && EquippedWeaponMesh->GetStaticMesh())
	{
		WeaponAuraShellMesh->SetStaticMesh(EquippedWeaponMesh->GetStaticMesh());
		if (UMaterialInterface* AuraMat = LoadObject<UMaterialInterface>(nullptr, AuraMatPath))
		{
			const int32 NumMats = FMath::Max(1, WeaponAuraShellMesh->GetNumMaterials());
			for (int32 m = 0; m < NumMats; ++m)
			{
				WeaponAuraShellMesh->SetMaterial(m, AuraMat);
			}
		}
		WeaponAuraShellMesh->SetVisibility(EquippedWeaponMesh->IsVisible());
	}

	// Apply dynamic emissive tint on weapon material slot 0 if supported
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
			const FLinearColor EmissiveVal = AuraColor * EmissiveBoost;
			WeaponAuraDynMat->SetVectorParameterValue(TEXT("EmissiveColor"), EmissiveVal);
			WeaponAuraDynMat->SetVectorParameterValue(TEXT("GlowColor"), EmissiveVal);
			WeaponAuraDynMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor::LerpUsingHSV(FLinearColor::White, AuraColor, 0.35f));
			WeaponAuraDynMat->SetScalarParameterValue(TEXT("EmissiveStrength"), EmissiveBoost);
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
	TargetArmLen = FMath::Clamp(TargetArmLen - WheelDelta * 55.0f, 110.0f, 1400.0f);
	if (CameraBoom)
	{
		CameraBoom->TargetArmLength = TargetArmLen;
	}
}

void ARanPlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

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
		if (bShouldWalk && !bIsPlayingWalk && WalkAnim)
		{
			SkelMesh->PlayAnimation(WalkAnim, true);
			bIsPlayingWalk = true;
		}
		else if (!bShouldWalk && bIsPlayingWalk && IdleAnim)
		{
			SkelMesh->PlayAnimation(IdleAnim, true);
			SkelMesh->SetPlayRate(1.0f);
			bIsPlayingWalk = false;
		}

		if (bIsPlayingWalk)
		{
			SkelMesh->SetPlayRate(FMath::Clamp(Speed / 220.0f, 0.9f, 2.2f));
		}

		// v2.9.1 FIX: BaseZ MUST match Capsule HalfHeight (-52.0f) so soles rest flush on the floor (no sunken feet!)
		const float BaseZ = bVehicleMounted ? -34.0f : -52.0f;
		if (AttackAnimTimer > 0.0f)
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
			if (PrevTimer > 0.0f && AttackAnimTimer <= 0.0f && !bShouldWalk && IdleAnim)
			{
				SkelMesh->PlayAnimation(IdleAnim, true);
				SkelMesh->SetPlayRate(1.0f);
			}
		}
		else
		{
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

	// Phase S: Animate Companion Pet gentle hover + Wings subtle breath
	if (bPetActive && PetMesh)
	{
		PetOrbitTime += DeltaTime;
		const float BobZ = -40.0f + 12.0f * FMath::Sin(PetOrbitTime * 3.4f);
		const float SwayY = 78.0f + 8.0f * FMath::Cos(PetOrbitTime * 1.9f);
		PetMesh->SetRelativeLocation(FVector(-40.0f, SwayY, BobZ));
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
