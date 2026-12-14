#include "RanPlayerCharacter.h"
#include "RanNetBridgeSubsystem.h"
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
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylFinder(
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	if (SwordMeshFinder.Succeeded()) WeaponMeshSword = SwordMeshFinder.Object;
	if (BowMeshFinder.Succeeded()) WeaponMeshBow = BowMeshFinder.Object;
	if (GunMeshFinder.Succeeded()) WeaponMeshGun = GunMeshFinder.Object;
	if (StaffMeshFinder.Succeeded()) WeaponMeshStaff = StaffMeshFinder.Object;
	if (GloveMeshFinder.Succeeded()) WeaponMeshGlove = GloveMeshFinder.Object;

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
	ArmorUpperMesh = MakeArmorSlot(TEXT("ArmorUpperMesh"));
	ArmorLowerMesh = MakeArmorSlot(TEXT("ArmorLowerMesh"));
	ArmorHandMesh = MakeArmorSlot(TEXT("ArmorHandMesh"));
	ArmorFootMesh = MakeArmorSlot(TEXT("ArmorFootMesh"));
	ArmorCostumeMesh = MakeArmorSlot(TEXT("ArmorCostumeMesh"));

	WeaponAuraLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("WeaponAuraLight"));
	WeaponAuraLight->SetupAttachment(EquippedWeaponMesh);
	WeaponAuraLight->SetRelativeLocation(FVector(0.0f, 0.0f, 45.0f));
	WeaponAuraLight->SetIntensity(0.0f);
	WeaponAuraLight->SetAttenuationRadius(260.0f);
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
		// Sync all 5 modular armor slot components to follow the master player skeleton
		USkeletalMeshComponent* Slots[5] = { ArmorUpperMesh.Get(), ArmorLowerMesh.Get(), ArmorHandMesh.Get(), ArmorFootMesh.Get(), ArmorCostumeMesh.Get() };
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
	if (bIsFemaleCharacter)
	{
		for (int32 s : {1, 2, 3, 4, 14}) ClearBodyArmorSlot(s);
	}
	SetClassMesh(CurrentWeaponClassIdx);
}

void ARanPlayerCharacter::SetMapCalibration(const FVector& InMapOrigin, float InMapScale)
{
	MapOrigin = InMapOrigin;
	MapScale = InMapScale;
}

void ARanPlayerCharacter::TeleportToRanPos(const FVector& RanPos)
{
	FVector UEPos = URanNetBridgeSubsystem::RanPosToUnrealPos(RanPos, MapOrigin, MapScale);
	bool bSnappedToGround = false;

	if (UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RanTeleportGroundSnap), true, this);
		const FVector TraceStart(UEPos.X, UEPos.Y, FMath::Max(UEPos.Z + 12000.0, MapOrigin.Z + 12000.0));
		const FVector TraceEnd(UEPos.X, UEPos.Y, MapOrigin.Z - 15000.0);
		if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_WorldStatic, Params) ||
			World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Params))
		{
			UEPos.Z = Hit.ImpactPoint.Z + 53.0;
			bSnappedToGround = true;
		}
	}

	if (!bSnappedToGround)
	{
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
	if (WeaponAuraLight && !bVisible)
	{
		WeaponAuraLight->SetVisibility(false);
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
	// Step 4 + v2.9.0: Male (SKM_RanPlayer_Master + a_m_XX) or Female (SKM_RanPlayer_Female + a_w_XX) per-weapon .bin clips!
	const int32 Clamped = FMath::Clamp(ClassIdx, 0, 4);
	static const TCHAR* WeaponAnimPrefixes[5] = {
		TEXT("Brawler"), // 0: Fist/Gauntlet (15)
		TEXT("Sword"),   // 1: Sword (02)
		TEXT("Bow"),     // 2: Bow (06)
		TEXT("Staff"),   // 3: Staff/Wand (08)
		TEXT("Gun")      // 4: Gun/Railgun (19)
	};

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

	const TCHAR* Pref = WeaponAnimPrefixes[Clamped];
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
	}
	if (EquippedWeaponMesh)
	{
		const FName HandSocket = GetMesh()->DoesSocketExist(TEXT("Bip01_R_Hand")) ? FName(TEXT("Bip01_R_Hand")) : FName(NAME_None);
		EquippedWeaponMesh->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, HandSocket);
		EquippedWeaponMesh->SetUsingAbsoluteScale(true);
	}
	USkeletalMeshComponent* Slots[5] = { ArmorUpperMesh.Get(), ArmorLowerMesh.Get(), ArmorHandMesh.Get(), ArmorFootMesh.Get(), ArmorCostumeMesh.Get() };
	for (USkeletalMeshComponent* S : Slots)
	{
		if (S)
		{
			S->SetLeaderPoseComponent(GetMesh());
		}
	}
}

void ARanPlayerCharacter::SetWeaponType(int32 ClassIdx)
{
	CurrentWeaponClassIdx = FMath::Clamp(ClassIdx, 0, 4);
	SetClassMesh(CurrentWeaponClassIdx);
	if (!EquippedWeaponMesh) return;

	UStaticMesh* TargetMesh = WeaponMeshSword;
	FRotator RelRot(78.0f, 0.0f, -15.0f);
	FVector WorldScale(0.46f);

	switch (CurrentWeaponClassIdx)
	{
	case 0: // Brawler -> Glove
		if (WeaponMeshGlove) TargetMesh = WeaponMeshGlove;
		RelRot = FRotator(0.0f, 0.0f, 0.0f);
		WorldScale = FVector(0.42f);
		break;
	case 1: // Swordsman -> Sword
		if (WeaponMeshSword) TargetMesh = WeaponMeshSword;
		RelRot = FRotator(78.0f, 0.0f, -15.0f);
		WorldScale = FVector(0.46f);
		break;
	case 2: // Archer -> Bow
		if (WeaponMeshBow) TargetMesh = WeaponMeshBow;
		RelRot = FRotator(15.0f, 90.0f, 0.0f);
		WorldScale = FVector(0.46f);
		break;
	case 3: // Shaman -> Staff
		if (WeaponMeshStaff) TargetMesh = WeaponMeshStaff;
		RelRot = FRotator(80.0f, 0.0f, -10.0f);
		WorldScale = FVector(0.48f);
		break;
	case 4: // Gunner -> Gun
		if (WeaponMeshGun) TargetMesh = WeaponMeshGun;
		RelRot = FRotator(0.0f, 90.0f, 0.0f);
		WorldScale = FVector(0.46f);
		break;
	default:
		break;
	}

	if (TargetMesh)
	{
		const bool bWasVisible = EquippedWeaponMesh->IsVisible();
		// Clear any dynamic material override before swapping mesh so the new mesh's default MI is restored
		EquippedWeaponMesh->EmptyOverrideMaterials();
		WeaponAuraDynMat = nullptr;
		EquippedWeaponMesh->SetStaticMesh(TargetMesh);
		EquippedWeaponMesh->SetRelativeRotation(RelRot);
		EquippedWeaponMesh->SetUsingAbsoluteScale(true);
		EquippedWeaponMesh->SetWorldScale3D(WorldScale);
		EquippedWeaponMesh->SetVisibility(bWasVisible, true);
	}

	// Re-apply active upgrade glow aura on the newly equipped weapon
	SetWeaponUpgradeAura(CurrentWeaponUpgradeGrade);
}

void ARanPlayerCharacter::SetCustomWeaponMesh(const FString& GearAssetName)
{
	if (!EquippedWeaponMesh || GearAssetName.IsEmpty()) return;
	const FString MeshPath = FString::Printf(TEXT("/Game/RanChars/Gear/%s.%s"), *GearAssetName, *GearAssetName);
	if (UStaticMesh* CustomMesh = LoadObject<UStaticMesh>(nullptr, *MeshPath))
	{
		EquippedWeaponMesh->EmptyOverrideMaterials();
		WeaponAuraDynMat = nullptr;
		EquippedWeaponMesh->SetStaticMesh(CustomMesh);
		EquippedWeaponMesh->SetUsingAbsoluteScale(true);
		EquippedWeaponMesh->SetWorldScale3D(FVector(0.48f));
		EquippedWeaponMesh->SetVisibility(true, true);
		SetWeaponUpgradeAura(CurrentWeaponUpgradeGrade);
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

FString ARanPlayerCharacter::ResolveBodyArmorMeshPath(int32 SlotIndex, int32 MainID, int32 SubID, bool bFemale)
{
	const uint32 KeyHash = static_cast<uint32>(FMath::Abs(MainID * 31 + SubID));
	if (bFemale)
	{
		static const TCHAR* FUpperMeshes[4] = {
			TEXT("SKM_FArmor_Upper_Dandy01"),
			TEXT("SKM_FArmor_Upper_Jacket01"),
			TEXT("SKM_FArmor_Upper_VestSchool"),
			TEXT("SKM_FArmor_Upper_BadSchool")
		};
		static const TCHAR* FLowerMeshes[3] = {
			TEXT("SKM_FArmor_Lower_CuteSchool"),
			TEXT("SKM_FArmor_Lower_BadSchool"),
			TEXT("SKM_FArmor_Lower_Party")
		};
		static const TCHAR* FCostumeMeshes[2] = {
			TEXT("SKM_FArmor_Costume_Party"),
			TEXT("SKM_FArmor_Costume_10Y")
		};
		const TCHAR* Chosen = nullptr;
		if (SlotIndex == 1) Chosen = FUpperMeshes[KeyHash % 4];
		else if (SlotIndex == 2) Chosen = FLowerMeshes[KeyHash % 3];
		else if (SlotIndex == 3) Chosen = TEXT("SKM_FArmor_Hand_Acc01");
		else if (SlotIndex == 4) Chosen = TEXT("SKM_FArmor_Foot_Dandy01");
		else if (SlotIndex == 14) Chosen = FCostumeMeshes[KeyHash % 2];
		if (!Chosen) return FString();
		return FString::Printf(TEXT("/Game/RanChars/ArmorFemale/%s/%s/SkeletalMeshes/%s.%s"), Chosen, Chosen, Chosen, Chosen);
	}

	static const TCHAR* UpperMeshes[4] = {
		TEXT("SKM_Armor_Upper_Dandy01"),
		TEXT("SKM_Armor_Upper_Dandy02"),
		TEXT("SKM_Armor_Upper_Dandy03"),
		TEXT("SKM_Armor_Upper_Jacket01")
	};
	static const TCHAR* LowerMeshes[2] = {
		TEXT("SKM_Armor_Lower_Dandy01"),
		TEXT("SKM_Armor_Lower_BS")
	};
	static const TCHAR* HandMeshes[2] = {
		TEXT("SKM_Armor_Hand_Acc01"),
		TEXT("SKM_Armor_Hand_Acc02")
	};
	static const TCHAR* FootMeshes[2] = {
		TEXT("SKM_Armor_Foot_Dandy01"),
		TEXT("SKM_Armor_Foot_Party")
	};
	static const TCHAR* CostumeMeshes[2] = {
		TEXT("SKM_Armor_Costume_School"),
		TEXT("SKM_Armor_Costume_10Y")
	};

	const TCHAR* Chosen = nullptr;
	if (SlotIndex == 1) Chosen = UpperMeshes[KeyHash % 4];
	else if (SlotIndex == 2) Chosen = LowerMeshes[KeyHash % 2];
	else if (SlotIndex == 3) Chosen = HandMeshes[KeyHash % 2];
	else if (SlotIndex == 4) Chosen = FootMeshes[KeyHash % 2];
	else if (SlotIndex == 14) Chosen = CostumeMeshes[KeyHash % 2];
	if (!Chosen) return FString();
	return FString::Printf(TEXT("/Game/RanChars/Armor/%s/%s/SkeletalMeshes/%s.%s"), Chosen, Chosen, Chosen, Chosen);
}

static void RanSetBaseBodyRegionVisible(USkeletalMeshComponent* BaseMesh, int32 SlotIndex, bool bVisible)
{
	if (!BaseMesh) return;
	const TArray<FName> SlotNames = BaseMesh->GetMaterialSlotNames();
	for (int32 i = 0; i < SlotNames.Num(); ++i)
	{
		const FString Low = SlotNames[i].ToString().ToLower();
		// NEVER hide Face or Hair!
		if (Low.Contains(TEXT("face")) || Low.Contains(TEXT("hair"))) continue;

		const bool bIsHand  = Low.Contains(TEXT("hand"));
		const bool bIsFoot  = Low.Contains(TEXT("foot"));
		const bool bIsLower = Low.Contains(TEXT("leg")) || (Low.Contains(TEXT("teacher_body")) && i == 0);
		const bool bIsUpper = Low.Contains(TEXT("body")) || Low.Contains(TEXT("arm")) || Low.Contains(TEXT("kucktoo"));

		bool bMatch = false;
		if (SlotIndex == 1) bMatch = bIsUpper && !bIsLower && !bIsHand && !bIsFoot;
		else if (SlotIndex == 2) bMatch = bIsLower || (bIsFoot && Low.Contains(TEXT("w1_bs_foot")));
		else if (SlotIndex == 3) bMatch = bIsHand;
		else if (SlotIndex == 4) bMatch = bIsFoot;
		else if (SlotIndex == 14) bMatch = bIsUpper || bIsLower || bIsFoot;

		if (bMatch)
		{
			BaseMesh->ShowMaterialSection(i, 0, bVisible, 0);
		}
	}
}

void ARanPlayerCharacter::SetBodyArmorVariant(int32 SlotIndex, int32 MainID, int32 SubID)
{
	// Step 2 + v3.0.0: True Per-Piece 3D Modular Body Armor & Costume Swapping for BOTH Male & Female via SetLeaderPoseComponent(GetMesh())!
	if (!GetMesh()) return;
	const FString MeshPath = ResolveBodyArmorMeshPath(SlotIndex, MainID, SubID, bIsFemaleCharacter);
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

		// Smart slot-name ShowMaterialSection hiding works identically on both 5-slot Male & 10-slot Female composite bodies!
		RanSetBaseBodyRegionVisible(GetMesh(), SlotIndex, false);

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
		UE_LOG(LogTemp, Display, TEXT("[RanPlayer] Equipped 3D Skeletal Armor (Female=%d) Slot=%d Item=(%d,%d) -> %s"), bIsFemaleCharacter ? 1 : 0, SlotIndex, MainID, SubID, *MeshPath);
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

	RanSetBaseBodyRegionVisible(GetMesh(), SlotIndex, true);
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

	if (CurrentWeaponUpgradeGrade < 7)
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

	FLinearColor AuraColor(0.10f, 0.85f, 1.0f); // +7 Cyan
	float LightIntensity = 4500.0f;
	float AttenRadius = 240.0f;
	float EmissiveBoost = 2.2f;
	const TCHAR* AuraMatPath = TEXT("/Game/RanEffects/M_Aura_Plus7_Cyan.M_Aura_Plus7_Cyan");

	if (CurrentWeaponUpgradeGrade >= 11)
	{
		AuraColor = FLinearColor(0.88f, 0.12f, 0.95f); // +11 Crimson-Violet
		LightIntensity = 9000.0f;
		AttenRadius = 320.0f;
		EmissiveBoost = 4.5f;
		AuraMatPath = TEXT("/Game/RanEffects/M_Aura_Plus11_Crimson.M_Aura_Plus11_Crimson");
	}
	else if (CurrentWeaponUpgradeGrade >= 9)
	{
		AuraColor = FLinearColor(1.0f, 0.78f, 0.15f); // +9 Gold
		LightIntensity = 6500.0f;
		AttenRadius = 280.0f;
		EmissiveBoost = 3.2f;
		AuraMatPath = TEXT("/Game/RanEffects/M_Aura_Plus9_Gold.M_Aura_Plus9_Gold");
	}

	WeaponAuraBaseIntensity = LightIntensity;
	if (WeaponAuraLight)
	{
		WeaponAuraLight->SetLightColor(AuraColor);
		WeaponAuraLight->SetIntensity(LightIntensity);
		WeaponAuraLight->SetAttenuationRadius(AttenRadius);
		WeaponAuraLight->SetVisibility(EquippedWeaponMesh->IsVisible());
	}

	// Render additive emissive 3D Aura Shell around the equipped weapon (+7/+9/+11)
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

	// Bulletproof Anti-Fall-Through Floor Safety Net: tracks last solid floor and uses local trace so roofs never hijack!
	if (UWorld* World = GetWorld())
	{
		FVector Cur = GetActorLocation();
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
			if (bFallingFast || bBelowLastFloor || Cur.Z < MapOrigin.Z - 2500.0)
			{
				FHitResult Hit;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(RanAntiFallSnap), true, this);
				// Local downward trace (starts just above head so ceilings never hijack!)
				const FVector LocalStart(Cur.X, Cur.Y, Cur.Z + 140.0);
				const FVector LocalEnd(Cur.X, Cur.Y, Cur.Z - 1200.0);
				if (World->LineTraceSingleByChannel(Hit, LocalStart, LocalEnd, ECC_WorldStatic, Params) ||
					World->LineTraceSingleByChannel(Hit, LocalStart, LocalEnd, ECC_Visibility, Params))
				{
					if (Cur.Z < Hit.ImpactPoint.Z + 62.0)
					{
						Cur.Z = Hit.ImpactPoint.Z + 55.0;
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
			AttackAnimTimer = FMath::Max(0.0f, AttackAnimTimer - DeltaTime);
			const float Alpha = FMath::Sin(FMath::Clamp(AttackAnimTimer / 0.45f, 0.0f, 1.0f) * PI);
			// Per-weapon authentic combat stance motion:
			// 0=Brawler (rapid punch lunge), 1=Sword (wide slash twist), 2=Bow/4=Gun (recoil kickback), 3=Shaman (arcane hover channel)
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
			else if (CurrentWeaponClassIdx == 1)
			{
				SkelMesh->SetRelativeLocation(FVector(Alpha * 30.0f, 0.0f, BaseZ));
				SkelMesh->SetRelativeRotation(FRotator(Alpha * 16.0f, -90.0f + Alpha * 42.0f, 0.0f));
			}
			else
			{
				SkelMesh->SetRelativeLocation(FVector(Alpha * 34.0f, 0.0f, BaseZ));
				SkelMesh->SetRelativeRotation(FRotator(Alpha * 12.0f, -90.0f + Alpha * 22.0f, 0.0f));
			}
		}
		else
		{
			SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, BaseZ));
			SkelMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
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
							const FVector RanTarget = URanNetBridgeSubsystem::UnrealPosToRanPos(CurUE, MapOrigin, MapScale);
							Net->SendMoveTo(RanTarget, 0);
						}
					}
				}
			}
		}
	}
}
