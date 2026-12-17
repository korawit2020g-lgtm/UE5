#pragma once

#include "CoreMinimal.h"

class USkeletalMeshComponent;
class URanNetBridgeSubsystem;
struct FRanAttBoneDef;

struct RANNETBRIDGE_API FRanWeaponGripSpec
{
	const TCHAR* MeshPath = nullptr;
	const TCHAR* AnimPrefix = TEXT("Sword");
	int32 AnimClassIdx = 1; // 0..4 index into RanPlayerV2 clip sets
	FVector RightGripPointCm = FVector::ZeroVector;
	FRotator RightRelRotation = FRotator::ZeroRotator;
	FVector LeftGripPointCm = FVector::ZeroVector;
	FRotator LeftRelRotation = FRotator::ZeroRotator;
	float WorldScale = 0.46f;
	float HeroWorldScale = 0.34f;
	bool bDefaultDualWield = false;
	bool bPrimaryLeftHand = false;
	FVector RightPalmOffsetCm = FVector::ZeroVector;
	FVector LeftPalmOffsetCm = FVector::ZeroVector;
};

struct RANNETBRIDGE_API FRanWeaponAuraSpec
{
	bool bActive = false;
	FLinearColor Color = FLinearColor::White;
	float LightIntensity = 0.0f;
	float AttenRadius = 240.0f;
	float EmissiveBoost = 1.0f;
	float EmberSpawnRateScale = 0.0f;
	float EmberGradeScale = 1.0f;
	const TCHAR* MaterialPath = nullptr;
	FString EffectCharTexturePath;
};

/**
 * Step 2 (v3.2.0): Centralized character appearance resolver for all Male/Female
 * Faces, Hairstyles, direct ItemCpsMap (.cps) modular armor, 7-class Weapon Grip
 * socket transforms, and +7/+9/+11/+15 upgrade aura specifications.
 */
class RANNETBRIDGE_API FRanCharacterAppearance
{
public:
	static int32 GetFaceCount(bool bFemale);
	static int32 GetHairCount(bool bFemale);
	static int32 NormalizeFaceIndex(bool bFemale, int32 FaceIdx);
	static int32 NormalizeHairIndex(bool bFemale, int32 HairIdx);

	static FString GetFaceStem(bool bFemale, int32 FaceIdx);
	static FString GetHairStem(bool bFemale, int32 HairIdx);
	static FString ResolveFaceMeshPath(bool bFemale, int32 FaceIdx);
	static FString ResolveHairMeshPath(bool bFemale, int32 HairIdx);

	/** Resolves a RAN .cps filename (e.g. "cou0030_m.cps") to an imported SKM_Armor_Cps_* / SKM_FArmor_Cps_* asset path matching bFemale strictly. */
	static FString ResolveCpsArmorMeshPath(const FString& CpsFileName, bool bFemale);

	/** v4.9.1: Returns true if the given asset path targets a Male-only or Female-only player skeletal mesh incompatible with bFemale. */
	static bool IsGenderIncompatibleSkelPath(const FString& AssetPath, bool bFemale);

	/** v4.9.1: Authentic 1:1 RAN world scale (~5.03cm/DX) for 18.5-20.0cm-baked StaticMesh weapons/headgear/wings under SetUsingAbsoluteScale(true). */
	static float GetCustomStaticEquipmentScale(bool bFemale);

	/** v4.9.1: Exact UE5 FRotator aligning upright +Z-Up/+Y-Span meshes onto 3ds Max Biped Bip01_Spine2 / Bip01_Head (+X=Up, +Y=Back, +Z=Left). */
	static FRotator GetBipedSpineUprightRotation();

	/** Resolves Slot (1/2/3/4/14) + ItemID + optional .cps filename to modular 3D skeletal armor path, falling back cleanly for unmapped items. */
	static FString ResolveBodyArmorMeshPath(int32 SlotIndex, int32 MainID, int32 SubID, bool bFemale, const FString& CpsFileName = FString());

	/** Legacy starter armor fallback path (used when .cps has no direct SKM_*Armor_Cps_* import yet). */
	static FString ResolveLegacyBodyArmorMeshPath(int32 SlotIndex, int32 MainID, int32 SubID, bool bFemale);

	/** Hides or shows base skeletal mesh face/hair material sections when FaceMesh/HairMesh overrides are attached. */
	static void SetBaseFaceHairSectionsVisible(USkeletalMeshComponent* BaseMesh, bool bShowFace, bool bShowHair);

	/** Hides or shows base body armor regions (1=Upper, 2=Lower, 3=Hand, 4=Foot, 14=Costume, -1=All Body except Face/Hair). */
	static void SetBaseBodyRegionVisible(USkeletalMeshComponent* BaseMesh, int32 SlotIndex, bool bVisible);

	/** Detects 7-class weapon archetype (0=Glove, 1=Sword, 2=Bow, 3=Staff, 4=Gun, 5=Scythe, 6=Dagger). */
	static int32 DetectWeaponArchetype(int32 ClassFlags, const FString& WeaponCpsName = FString(), const FString& GearAssetName = FString());

	/** Returns calibrated Bip01_R_Hand / Bip01_L_Hand grip transforms & anim mapping for WeaponArchetype (0..6). */
	static const FRanWeaponGripSpec& GetWeaponGripSpec(int32 WeaponArchetype, bool bIsFemale = false);

	/** Converts weapon-local GripPointCm + bone-local PalmOffsetCm into socket RelativeLocation accounting for glTF socket scale. */
	static FVector ComputeHandRelativeLocation(const USkeletalMeshComponent* SkelMesh, const FName& SocketName, const FRotator& RelRot, const FVector& GripPointCm, float WeaponWorldScale, const FVector& PalmOffsetCm = FVector::ZeroVector);

	/** Returns +7/+9/+11/+15 upgrade aura specification (M_Aura_Plus15_Solar for >= 15). */
	static FRanWeaponAuraSpec GetWeaponAuraSpec(int32 Grade);

	/** Phase E (v4.7.0): Enriches +7..+15 weapon aura spec with EffectCharRegistry grade_1..5 data when available. */
	static FRanWeaponAuraSpec GetWeaponAuraSpec(int32 Grade, const URanNetBridgeSubsystem* Net);

	/** Milestone 2: Resolves Blender-remastered Hero Weapon static mesh under /Game/RanChars/Weapons/Hero/ if baked. */
	static FString ResolveHeroWeaponMeshPath(int32 WeaponArchetype);

	/** Milestone 2: Resolves Blender-remastered Hero Boss skeletal mesh under /Game/RanChars/BossesHero/ if baked. */
	static FString ResolveHeroBossRigMeshPath(const FString& BossStem);

	/** Milestone 2 (Pillar 4): Enables/disables UE5 Contact Shadows and Capsule Indirect Shadows on character/NPC/crow meshes. */
	static void ApplyContactAndCapsuleShadows(USkeletalMeshComponent* SkelMesh, bool bEnableContact, bool bEnableCapsule, float CapsuleShadowMinVisibility = 0.25f);

	/** Phase C (v4.5.0): Resolves RankIndex (0..9) to /Game/RanUI/Ranks/T_RanRank_01..10 (or Ranks2/T_RanRank2_01..10). */
	static FString ResolveRankBadgePath(int32 RankIndex, bool bAltStyle = false);

	/** Phase C (v4.5.0): Returns the GUI MMR header icon texture path (/Game/RanUI/Ranks/T_RanGui_MMR). */
	static FString GetRankGuiMmrIconPath();

	/** Phase D (v4.6.0): Resolves HeadGear static mesh path under /Game/RanChars/Gear/<Asset> or /Game/RanChars/Accessories/<Asset>. */
	static FString ResolveHeadGearMeshPath(const FString& GearAsset);

	/** Phase D (v4.6.0): Resolves Weapon Skin static mesh path under /Game/RanChars/Gear/<Asset> or /Game/RanChars/Weapons/Skins/<Asset>. */
	static FString ResolveWeaponSkinMeshPath(const FString& GearAsset);

	/** Phase D (v4.6.0): Resolves Wing static mesh path under /Game/RanChars/Accessories/<Asset> (+ SM_Wing_*), falling back to SM_RanWings_Phoenix. */
	static FString ResolveWingMeshPath(const FString& WingAssetOrCps);

	/** Phase D (v4.6.0): Resolves Vehicle static/skeletal mesh path under /Game/RanChars/Vehicles/<Asset> or /Game/RanChars/Accessories/<Asset>, falling back to SM_RanVehicle_Bike / SM_RanVehicle_Board. */
	static FString ResolveVehicleMeshPath(const FString& VehicleAssetOrCps, int32 VehicleType);

	/** Phase F (v4.8.0): Resolves an AttBoneRegistry.tsv (.abl/.abf/.aps/.vcf/.vps) entry to its baked UE mesh path and optional transform metadata. */
	static FString ResolveAttBoneMeshPath(const URanNetBridgeSubsystem* Net, const FString& CpsOrAblKey, FRanAttBoneDef* OutDef = nullptr);

	/** Phase F (v4.8.0): Resolves skeletal Pet mesh path under /Game/RanChars/Pets/<PetStem>/SKM_Pet_* or /Game/RanChars/Accessories/, falling back to SM_RanPet_Cat. */
	static FString ResolvePetMeshPath(const FString& PetChfOrAssetStem);

	/** Phase F (v4.8.0): Resolves a RAN bone name (e.g. "Bip01 R Hand" or "Bip01_R_Hand") to an existing socket/bone FName on SkelMesh. */
	static FName ResolveAttachBoneName(const USkeletalMeshComponent* SkelMesh, const FString& RawBoneName);

	/** Phase G: Resolves a TransformSkinSet .chf file (TransformSkinRegistry.tsv -> CrowChfMap.tsv) to a rigged skeletal mesh asset path. */
	static FString ResolveTransformSkinMeshPath(const FString& ChfFile, bool* bOutUsedFallback = nullptr);
	static FString ResolveTransformSkinMeshPath(const URanNetBridgeSubsystem* Net, const FString& ChfFile, bool* bOutUsedFallback = nullptr);
};
