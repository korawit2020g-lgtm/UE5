#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "UObject/StrongObjectPtr.h"
#include "RanPlayerCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class USkeletalMesh;
class UAnimSequence;
class UTexture2D;
class UWidgetComponent;
class UNiagaraComponent;
class URanNetBridgeSubsystem;
class SImage;
class SBox;
class STextBlock;
struct FSlateBrush;

/**
 * Third-person RAN-style Player Character using real UE5 Mannequin Skeletal Mesh
 * with live Idle / Run / Attack Skeletal Animations, orbit camera, zoom,
 * WASD + Click-to-Move, and live FieldServer coordinate sync.
 */
UCLASS()
class RANNETBRIDGE_API ARanPlayerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ARanPlayerCharacter();

	virtual void Tick(float DeltaTime) override;

	void MoveToWorldLocation(const FVector& TargetLocation);
	void StopClickMove();
	void AddCameraOrbit(float YawDelta, float PitchDelta);
	void AddCameraZoom(float WheelDelta);
	void SetCameraOrbitAndDistance(float InYaw, float InPitch, float InArmLen);
	void SetMapCalibration(const FVector& InMapOrigin, float InMapScale);
	void SetMapMeshGroundOffsetZ(double InOffsetZ) { MapMeshGroundOffsetZ = InOffsetZ; }
	void SetActiveMapBounds(const FBox& InBounds);
	void SetSafeGroundLocation(const FVector& InGroundActorPos, bool bIsGrounded);
	void TeleportToRanPos(const FVector& RanPos);
	void TriggerAttackAnim();
	void TriggerSkillAnim();
	void TriggerSkillAnimVariant(int32 SkillMainID, int32 SkillSubID);
	void TriggerHitRecoilAnim();
	bool PlayEmoteAnim(const FString& EmoteKey);
	void AuditExpandedAnims(FString& OutSummary, int32& OutMaleLoaded, int32& OutFemaleLoaded, bool& bOutWingsOnSpine2) const;
	static void AuditRankBadges(URanNetBridgeSubsystem* Net, FString& OutSummary, int32& OutLoadedRanks, bool& bOutGuiMmrLoaded, bool& bOutThresholdsOk);
	void SetWeaponVisible(bool bVisible);
	void SetWeaponType(int32 ClassIdx);
	void SetWeaponAniSubType(int32 AniSubType);
	void SetCustomWeaponMesh(const FString& GearAssetName, int32 WeaponArchetypeOverride = -1);
	void SetLeftWeaponVisible(bool bVisible, const FString& GearAssetName = FString());
	void SetHeadGearMesh(const FString& GearAssetName);
	void SetFaceStyle(int32 FaceIdx);
	void SetHairStyle(int32 HairIdx, int32 HairColor = 0);
	int32 GetFaceStyle() const { return CurrentFaceIdx; }
	int32 GetHairStyle() const { return CurrentHairIdx; }
	void SetBodyArmorVariant(int32 SlotIndex, int32 MainID, int32 SubID);
	void SetBodyArmorMeshByPath(int32 SlotIndex, const FString& AssetOrCpsToken);
	void ClearBodyArmorSlot(int32 SlotIndex);
	void ClearAllEquipmentSlots();
	bool IsCompatibleWithBaseSkeleton(const USkeletalMesh* Candidate) const;
	void SetCostumePreset(int32 PresetIdx); // 0=Off, 1=School Uniform, 2=10Y Suit, 3=Dandy Full Modular Set
	static FString ResolveBodyArmorMeshPath(int32 SlotIndex, int32 MainID, int32 SubID, bool bFemale = false, const FString& CpsFileName = FString());
	void SetClassMesh(int32 ClassIdx);
	void SetGenderFemale(bool bFemale);
	bool IsFemaleCharacter() const { return bIsFemaleCharacter; }
	void SetCloseUpInspectCamera();
	void SetWeaponUpgradeAura(int32 Grade);
	int32 GetWeaponUpgradeGrade() const { return CurrentWeaponUpgradeGrade; }
	void SetLobbyCameraMode(bool bLobbyMode, float LobbyYaw = 155.0f);

	// Phase S / Step 8: 3D Vehicle (Bike/Board [V]) with sitting anims, Phoenix Wings, Companion Pet, Local Nameplate+Emblem
	void ToggleVehicle(int32 StyleIdx = -1);
	void SetVehicleStateFromServer(bool bActive, int32 InVehicleType, const FString& VehicleAsset = FString());
	bool IsVehicleMounted() const { return bVehicleMounted; }
	int32 GetVehicleType() const { return VehicleType; }
	bool IsUsingSkeletalVehicle() const { return bUsingSkeletalVehicle; }
	USkeletalMeshComponent* GetVehicleSkelMesh() const { return VehicleSkelMesh.Get(); }
	static UAnimSequence* ResolveVehicleAnim(bool bFemale, int32 InVehicleType, const TCHAR* ActionName);
	static UAnimSequence* ResolveVehicleAnim(const URanNetBridgeSubsystem* Net, bool bFemale, int32 InVehicleType, const TCHAR* ActionName, const FString& VehicleSkelOrAsset = FString());
	void AuditVehicleAnims(FString& OutSummary) const;

	void ToggleWings();
	void SetWingsFromPutOn(bool bActive, const FString& WingAsset = FString());
	bool IsWingsEquipped() const { return bWingsEquipped; }
	void TogglePet();
	void SetPetActiveFromServer(bool bActive, int32 PetType = 0);
	void SetPetVisualFromServer(bool bActive, int32 PetType, const FString& ChfOrAssetStem, const URanNetBridgeSubsystem* Net = nullptr);
	bool IsPetActive() const { return bPetActive; }
	bool IsUsingSkeletalPet() const { return bUsingSkeletalPet; }
	USkeletalMeshComponent* GetPetSkelMesh() const { return PetSkelMesh.Get(); }
	int32 GetWeaponClassIdx() const { return CurrentWeaponClassIdx; }

	/** Step 8 + Phase C (v4.5.0): Update local player overhead PcThaiNameplateWidget with 16x11 Club Emblem and Rank Badge/Name. */
	void UpdateLocalNameplate(const FString& InCharName, int32 InClubID, int32 InMarkVer, URanNetBridgeSubsystem* Net = nullptr, bool bShowNameplate = true, int32 InMMR = 0, bool bInRankName = false, bool bInRankMark = false);

	/** Milestone M4 (Style #3 R4): Drive floor-hugging glowing magic circle & rising 3D sparks (suppressed in Lobby/CharSelect). */
	void SetStyle3MagicCircleState(bool bEnabled, int32 QualityPreset, bool bInWorldGameplay);
	void RefreshStyle3MagicCircle(bool bForceImmediate = false);

	/** Milestone 2 (Pillars 4, 5, 7): Contact/Capsule Shadows, 3D CharSelect Studio, NPC Soft DoF & Photo Mode. */
	void ApplyCharacterShadowQuality(int32 QualityTier);
	void SetCharSelectStudioMode(bool bActive, bool bEnableSoftDof = true);
	bool IsCharSelectStudioMode() const { return bCharSelectStudioActive; }
	void SetNpcDialogDofActive(bool bActive);
	void SetPhotoModeActive(bool bActive, float InFocalDistance = 320.0f, float InApertureFstop = 2.8f);
	void UpdatePhotoModeCameraSettings(float InArmLen, float InFocalDistance, float InApertureFstop);
	float GetCameraArmLength() const { return TargetArmLen; }
	float GetCameraYaw() const { return CameraYaw; }
	float GetCameraPitch() const { return CameraPitch; }

	/** Phase G: TransformSkinSet skeletal mesh swap & clean modular restoration on buff end. */
	void SetTransformSkin(int32 SkinID, const FString& ChfFile);
	int32 GetActiveTransformSkinID() const { return ActiveTransformSkinID; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPlayer")
	FVector MapOrigin = FVector(0.0, 0.0, 2500.0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPlayer")
	float MapScale = 500.0f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ApplyMeshColor(UStaticMeshComponent* Comp, const FLinearColor& Color);
	void AttachWingsToSpineSocket();
	void AttachHeadGearToHeadBone();

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UStaticMeshComponent> GroundRingMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UStaticMeshComponent> RanCharMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UStaticMeshComponent> EquippedWeaponMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UStaticMeshComponent> EquippedWeaponMeshL;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UStaticMeshComponent> WeaponAuraShellMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UStaticMeshComponent> EquippedHeadMesh;

	// Step 2 (v3.2.0): Modular Face & Hair SkeletalMeshes driven by SetLeaderPoseComponent(GetMesh())
	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> FaceMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> HairMesh;

	// Step 2: True Per-Piece 3D Modular Body Armor & Costumes driven by SetLeaderPoseComponent(GetMesh())
	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> ArmorUpperMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> ArmorLowerMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> ArmorHandMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> ArmorFootMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> ArmorCostumeMesh;

	// v4.9.1: Rigged .cps SkeletalMesh slots (1:1 RAN alignment via SetLeaderPoseComponent(GetMesh()))
	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> HeadGearSkelMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> WeaponSkelMeshR;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> WeaponSkelMeshL;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> WingsSkelMesh;

	bool bWeaponVisibleDesired = false;
	bool bUsingSkelWeaponR = false;
	bool bUsingSkelWeaponL = false;
	bool bUsingSkelHeadGear = false;
	bool bUsingSkelWings = false;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UPointLightComponent> WeaponAuraLight;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UNiagaraComponent> WeaponAuraEmbersComp;

	TWeakObjectPtr<AActor> CharSelectStudioActor;
	TMap<TWeakObjectPtr<class ULightComponentBase>, float> StudioDimmedLightOriginals;

	// Phase S / Phase F: 3D Vehicle (Static + Skeletal .vcf), Wings, and Pet Companion (Static + Skeletal .chf)
	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UStaticMeshComponent> VehicleMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> VehicleSkelMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UPointLightComponent> VehicleThrusterLight;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UStaticMeshComponent> WingsMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UStaticMeshComponent> PetMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<USkeletalMeshComponent> PetSkelMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visual")
	TObjectPtr<UWidgetComponent> PcThaiNameplateWidget;

	TSharedPtr<SBox> LocalRankBadgeBox;
	TSharedPtr<SImage> LocalRankBadgeImage;
	TSharedPtr<STextBlock> LocalRankNameText;
	TSharedPtr<FSlateBrush> LocalRankBadgeBrushHold;
	TStrongObjectPtr<UTexture2D> LocalRankBadgeTextureHold;
	TSharedPtr<SBox> LocalEmblemBox;
	TSharedPtr<SImage> LocalEmblemImage;
	TSharedPtr<STextBlock> LocalNameplateText;
	TSharedPtr<FSlateBrush> LocalEmblemBrushHold;
	FString CachedNameplateCharName;
	int32 CachedNameplateClubID = 0;
	int32 CachedNameplateMarkVer = 0;
	int32 CachedNameplateMMR = 0;
	bool bCachedNameplateRankName = false;
	bool bCachedNameplateRankMark = false;

	bool bVehicleMounted = false;
	bool bUsingSkeletalVehicle = false;
	int32 VehicleStyleIdx = 0; // 0=Astral Bike, 1=Hoverboard
	int32 VehicleType = -1;    // GLVehicle VEHICLE_TYPE_* (0=Board, 1=Bike, -1=Unset)
	FString CurrentVehicleAsset;
	FString CurrentVehicleSkeletonStem;
	UPROPERTY()
	TObjectPtr<UAnimSequence> CurrentVehicleIdleAnim;
	UPROPERTY()
	TObjectPtr<UAnimSequence> CurrentVehicleWalkAnim;
	UPROPERTY()
	TObjectPtr<UAnimSequence> CurrentVehicleRunAnim;
	UPROPERTY()
	TObjectPtr<UAnimSequence> CurrentVehicleBoosterAnim;
	UPROPERTY()
	TObjectPtr<UAnimSequence> LastAppliedVehicleAnim;

	bool bWingsEquipped = false;
	FString CurrentWingAsset;
	bool bPetActive = false;
	bool bUsingSkeletalPet = false;
	int32 CurrentPetType = 0;
	FString CurrentPetAssetStem;
	FString CurrentPetSkeletonStem;
	FVector CurrentPetAttOffset = FVector::ZeroVector;
	float CurrentPetGroundBaseZ = -52.0f;
	UPROPERTY()
	TObjectPtr<UAnimSequence> CurrentPetIdleAnim;
	UPROPERTY()
	TObjectPtr<UAnimSequence> CurrentPetWalkAnim;
	UPROPERTY()
	TObjectPtr<UAnimSequence> LastAppliedPetAnim;
	float PetOrbitTime = 0.0f;

	UPROPERTY()
	TObjectPtr<UStaticMesh> WeaponMeshSword;

	UPROPERTY()
	TObjectPtr<UStaticMesh> WeaponMeshBow;

	UPROPERTY()
	TObjectPtr<UStaticMesh> WeaponMeshGun;

	UPROPERTY()
	TObjectPtr<UStaticMesh> WeaponMeshStaff;

	UPROPERTY()
	TObjectPtr<UStaticMesh> WeaponMeshGlove;

	UPROPERTY()
	TObjectPtr<UStaticMesh> WeaponMeshScythe;

	UPROPERTY()
	TObjectPtr<UStaticMesh> WeaponMeshDagger;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> WeaponAuraDynMat;

	int32 CurrentWeaponClassIdx = 1;
	int32 CurrentAniSubType = -1;
	bool bIsFemaleCharacter = false;
	bool bLeftHandWeaponActive = false;
	bool bSkelWeaponRAttachedToSocket = false;
	int32 CurrentFaceIdx = 0;
	int32 CurrentHairIdx = 0;
	int32 CurrentHairColor = 0;
	int32 CurrentWeaponUpgradeGrade = 0;
	float WeaponAuraBaseIntensity = 0.0f;
	float WeaponAuraPulseTime = 0.0f;

	UPROPERTY()
	TObjectPtr<UAnimSequence> SkillAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> Skill2Anim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> Skill3Anim;

	bool bUsingRanStaticModel = false;
	float WalkCycleTime = 0.0f;

	UPROPERTY()
	TObjectPtr<UAnimSequence> IdleAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> WalkAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> RunAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> HitAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AttackAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> Attack2Anim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> Attack3Anim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> LastAppliedAnim;

	int32 AttackComboIndex = 0;
	float HitRecoilTimer = 0.0f;
	float EmoteAnimTimer = 0.0f;
	bool bEmoteLooping = false;

	bool bIsPlayingWalk = false;
	bool bHasClickTarget = false;
	FVector ClickTargetLocation = FVector::ZeroVector;
	float CameraYaw = 0.0f;
	float CameraPitch = -26.0f;
	float TargetArmLen = 380.0f;

	float AttackAnimTimer = 0.0f;
	float FootstepTimer = 0.0f;
	float MoveSyncTimer = 0.0f;
	FVector LastSyncedUEPos = FVector::ZeroVector;
	FVector LastValidGroundPos = FVector::ZeroVector;
	bool bHasValidGroundPos = false;
	FBox ActiveMapBounds = FBox(EForceInit::ForceInit);
	bool bHasActiveMapBounds = false;
	bool bFieldSynced = false;
	double MapMeshGroundOffsetZ = 0.0;

	bool bStyle3MagicCircleEnabled = true;
	int32 Style3MagicCirclePreset = 2;
	bool bStyle3MagicCircleWorldActive = false;
	bool bStyle3MagicCircleDirty = true;
	float MagicCircleUpdateAccum = 0.0f;
	FVector LastMagicCircleWorldPos = FVector::ZeroVector;

	// Milestone 2: Shadows, Studio Mode, NPC Soft DoF, Photo Mode & smooth zoom
	void ApplyCameraDof();
	void RefreshCharSelectStudioTransform();
	UPROPERTY()
	TArray<TObjectPtr<UObject>> PreloadedM2Assets;
	int32 CachedShadowQualityTier = 2;
	bool bCharSelectStudioActive = false;
	bool bCharSelectSoftDofAllowed = true;
	bool bNpcDialogDofActive = false;
	bool bPhotoModeActive = false;
	bool bCameraTooCloseHideSelf = false;
	float PhotoFocalDistance = 320.0f;
	float PhotoApertureFstop = 2.8f;
	float SmoothedArmLen = 380.0f;

	int32 ActiveTransformSkinID = -1;
	FString ActiveTransformChf;
	bool bTransformHiddenWeapon = false;
};
