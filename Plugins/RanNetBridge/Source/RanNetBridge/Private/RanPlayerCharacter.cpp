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

	GetCapsuleComponent()->InitCapsuleSize(42.0f, 96.0f);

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

	// Authentic Rigged RAN Online Fighter SkeletalMesh + Idle / Walk / Attack Animations
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> SkelMeshFinder(
		TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Player/SKM_RanChar_Player/SkeletalMeshes/SKM_RanChar_Player.SKM_RanChar_Player"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleAnimFinder(
		TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Player/SKM_RanChar_Player/SkeletalMeshes/SKM_RanChar_PlayerAnim_Idle.SKM_RanChar_PlayerAnim_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkAnimFinder(
		TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Player/SKM_RanChar_Player/SkeletalMeshes/SKM_RanChar_PlayerAnim_Walk.SKM_RanChar_PlayerAnim_Walk"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> AttackAnimFinder(
		TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Player/SKM_RanChar_Player/SkeletalMeshes/SKM_RanChar_PlayerAnim_Attack.SKM_RanChar_PlayerAnim_Attack"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> SkillAnimFinder(
		TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Player/SKM_RanChar_Player/SkeletalMeshes/SKM_RanChar_PlayerAnim_Skill.SKM_RanChar_PlayerAnim_Skill"));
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
		SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -96.0f));
		SkelMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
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
	// Prevent inheriting glTF bone 100x scale -> keep exact 1:1 weapon size (106 cm blade)!
	EquippedWeaponMesh->SetUsingAbsoluteScale(true);
	EquippedWeaponMesh->SetWorldScale3D(FVector(0.85f));
	EquippedWeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EquippedWeaponMesh->SetCastShadow(true);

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
	EquippedHeadMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 8.0f));
	EquippedHeadMesh->SetUsingAbsoluteScale(true);
	EquippedHeadMesh->SetWorldScale3D(FVector(0.90f));
	EquippedHeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EquippedHeadMesh->SetCastShadow(true);
	EquippedHeadMesh->SetVisibility(false);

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
		TargetArmLen = 340.0f;
		if (CameraBoom)
		{
			// Frame the hero RAN Fighter cleanly on the right side of the Login box (classic Juver2010 composition!)
			CameraBoom->SocketOffset = FVector(0.0f, -115.0f, 24.0f);
		}
	}
	else
	{
		CameraPitch = -28.0f;
		TargetArmLen = 680.0f;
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
			UEPos.Z = Hit.ImpactPoint.Z + 105.0;
			bSnappedToGround = true;
		}
	}

	if (!bSnappedToGround)
	{
		UEPos.Z = FMath::Max(UEPos.Z + 120.0, MapOrigin.Z + 105.0);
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
				VehicleMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -92.0f));
				VehicleMesh->SetRelativeScale3D(FVector(0.72f));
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
				WingsMesh->SetRelativeLocation(FVector(-22.0f, 0.0f, 20.0f));
				WingsMesh->SetRelativeScale3D(FVector(0.58f));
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
	const int32 Clamped = FMath::Clamp(ClassIdx, 0, 4);
	static const TCHAR* ClassNames[5] = {
		TEXT("SKM_RanChar_Npc"),      // 0: Brawler / Fighter (textured)
		TEXT("SKM_RanChar_Player"),   // 1: Swordsman (textured)
		TEXT("SKM_RanChar_RemotePC"), // 2: Archer (textured)
		TEXT("SKM_RanChar_Npc2"),     // 3: Shaman (textured)
		TEXT("SKM_RanChar_Npc")       // 4: Gunner Male (textured male jacket + 3D Gun)
	};
	const FString Base = FString::Printf(TEXT("/Game/RanChars/Skeletal/%s/%s/SkeletalMeshes/%s"),
		ClassNames[Clamped], ClassNames[Clamped], ClassNames[Clamped]);

	USkeletalMesh* NewMesh = LoadObject<USkeletalMesh>(nullptr, *(Base + TEXT(".") + ClassNames[Clamped]));
	if (!NewMesh || !GetMesh()) return;

	GetMesh()->SetSkeletalMesh(NewMesh);
	if (UAnimSequence* A = LoadObject<UAnimSequence>(nullptr, *(Base + TEXT("Anim_Idle.") + ClassNames[Clamped] + TEXT("Anim_Idle")))) IdleAnim = A;
	if (UAnimSequence* A = LoadObject<UAnimSequence>(nullptr, *(Base + TEXT("Anim_Walk.") + ClassNames[Clamped] + TEXT("Anim_Walk")))) WalkAnim = A;
	if (UAnimSequence* A = LoadObject<UAnimSequence>(nullptr, *(Base + TEXT("Anim_Attack.") + ClassNames[Clamped] + TEXT("Anim_Attack")))) AttackAnim = A;
	if (UAnimSequence* A = LoadObject<UAnimSequence>(nullptr, *(Base + TEXT("Anim_Skill.") + ClassNames[Clamped] + TEXT("Anim_Skill")))) SkillAnim = A;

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
}

void ARanPlayerCharacter::SetWeaponType(int32 ClassIdx)
{
	CurrentWeaponClassIdx = FMath::Clamp(ClassIdx, 0, 4);
	SetClassMesh(CurrentWeaponClassIdx);
	if (!EquippedWeaponMesh) return;

	UStaticMesh* TargetMesh = WeaponMeshSword;
	FRotator RelRot(78.0f, 0.0f, -15.0f);
	FVector WorldScale(0.85f);

	switch (CurrentWeaponClassIdx)
	{
	case 0: // Brawler -> Glove
		if (WeaponMeshGlove) TargetMesh = WeaponMeshGlove;
		RelRot = FRotator(0.0f, 0.0f, 0.0f);
		WorldScale = FVector(0.90f);
		break;
	case 1: // Swordsman -> Sword
		if (WeaponMeshSword) TargetMesh = WeaponMeshSword;
		RelRot = FRotator(78.0f, 0.0f, -15.0f);
		WorldScale = FVector(0.85f);
		break;
	case 2: // Archer -> Bow
		if (WeaponMeshBow) TargetMesh = WeaponMeshBow;
		RelRot = FRotator(15.0f, 90.0f, 0.0f);
		WorldScale = FVector(0.85f);
		break;
	case 3: // Shaman -> Staff
		if (WeaponMeshStaff) TargetMesh = WeaponMeshStaff;
		RelRot = FRotator(80.0f, 0.0f, -10.0f);
		WorldScale = FVector(0.90f);
		break;
	case 4: // Gunner -> Gun
		if (WeaponMeshGun) TargetMesh = WeaponMeshGun;
		RelRot = FRotator(0.0f, 90.0f, 0.0f);
		WorldScale = FVector(0.85f);
		break;
	default:
		break;
	}

	if (TargetMesh)
	{
		// Clear any dynamic material override before swapping mesh so the new mesh's default MI is restored
		EquippedWeaponMesh->EmptyOverrideMaterials();
		WeaponAuraDynMat = nullptr;
		EquippedWeaponMesh->SetStaticMesh(TargetMesh);
		EquippedWeaponMesh->SetRelativeRotation(RelRot);
		EquippedWeaponMesh->SetUsingAbsoluteScale(true);
		EquippedWeaponMesh->SetWorldScale3D(WorldScale);
		EquippedWeaponMesh->SetVisibility(true, true);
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
		EquippedWeaponMesh->SetWorldScale3D(FVector(0.88f));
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

void ARanPlayerCharacter::SetBodyArmorVariant(int32 SlotIndex, int32 MainID, int32 SubID)
{
	// Live PUTON Body Armor / Costume Swapping (Slots: 1=Upper, 2=Lower, 3=Gloves, 4=Shoes, 13=Costume)
	if (SlotIndex != 1 && SlotIndex != 2 && SlotIndex != 13) return;
	static const TCHAR* OutfitPaths[5] = {
		TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Player/SKM_RanChar_Player/SkeletalMeshes/SKM_RanChar_Player.SKM_RanChar_Player"),
		TEXT("/Game/RanChars/Skeletal/SKM_RanChar_RemotePC/SKM_RanChar_RemotePC/SkeletalMeshes/SKM_RanChar_RemotePC.SKM_RanChar_RemotePC"),
		TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Npc2/SKM_RanChar_Npc2/SkeletalMeshes/SKM_RanChar_Npc2.SKM_RanChar_Npc2"),
		TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Mob2/SKM_RanChar_Mob2/SkeletalMeshes/SKM_RanChar_Mob2.SKM_RanChar_Mob2"),
		TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Npc/SKM_RanChar_Npc/SkeletalMeshes/SKM_RanChar_Npc.SKM_RanChar_Npc")
	};
	const int32 VariantIdx = FMath::Abs(MainID * 7 + SubID) % 5;
	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		if (USkeletalMesh* NewOutfit = LoadObject<USkeletalMesh>(nullptr, OutfitPaths[VariantIdx]))
		{
			SkelMesh->SetSkeletalMesh(NewOutfit);
			if (IdleAnim)
			{
				SkelMesh->PlayAnimation(IdleAnim, true);
				bIsPlayingWalk = false;
			}
		}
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
	TargetArmLen = FMath::Clamp(TargetArmLen - WheelDelta * 80.0f, 250.0f, 2200.0f);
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
					if (Cur.Z < Hit.ImpactPoint.Z + 85.0)
					{
						Cur.Z = Hit.ImpactPoint.Z + 100.0;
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

		const float BaseZ = bVehicleMounted ? -74.0f : -96.0f;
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
