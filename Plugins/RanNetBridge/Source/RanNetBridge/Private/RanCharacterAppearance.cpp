#include "RanCharacterAppearance.h"
#include "RanNetBridgeSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "HAL/CriticalSection.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"

namespace
{
	static const int32 GValidMaleHairIds[] = {
		0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10,
		11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 22
	};
	static const int32 GValidFemaleHairIds[] = {
		0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10,
		11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 23
	};

	const TSet<FString>& GetMaleCpsStemSet()
	{
		static const TSet<FString> MaleSet = {
			TEXT("cfn0044_f"), TEXT("cfn0045_f"), TEXT("cod0030_m"), TEXT("cof0030_m"),
			TEXT("cou0002"), TEXT("cou0003_m"), TEXT("cou0004"), TEXT("cou0006_m"),
			TEXT("cou0008"), TEXT("cou0009_m"), TEXT("cou0010_m"), TEXT("cou0011_m"),
			TEXT("cou0012"), TEXT("cou0015"), TEXT("cou0020_m"), TEXT("cou0030_m"),
			TEXT("cun0006"), TEXT("cun0007"), TEXT("cun0009"), TEXT("cun0014"),
			TEXT("cun0015"), TEXT("cun0016"), TEXT("cun0017"), TEXT("cun0018"),
			TEXT("cun0019"), TEXT("cun0020"), TEXT("cun0021"), TEXT("cun0022"),
			TEXT("cun0023"), TEXT("cun0080_m"), TEXT("cun0200_m"), TEXT("cun0504_m"),
			TEXT("gbn0035_f"), TEXT("gbn0036_f"), TEXT("gbn0036_k"), TEXT("gbn0037_f"),
			TEXT("gbn0037_k"), TEXT("gbn0038_f"), TEXT("gbn0038_k"), TEXT("gbn0039_f"),
			TEXT("gbn0039_k"), TEXT("gbn0040_f"), TEXT("gbn0040_k"), TEXT("gbn0041_f"),
			TEXT("gbn0041_k"), TEXT("gbn0080_k_m"), TEXT("gbn0200_f_m"), TEXT("gbn0504_m"),
			TEXT("gbn0506_m"),
			TEXT("m_cos_adidas_body_colored"), TEXT("m_cos_anubis_body"), TEXT("m_cos_anubis_hand"),
			TEXT("m_cos_anubis_legs"), TEXT("m_cos_bikesuit_hand01"), TEXT("m_cos_butler_body"),
			TEXT("m_cos_dog_su_hand"), TEXT("m_cos_dots_body"), TEXT("m_cos_dots_foot"),
			TEXT("m_cos_dots_hand"), TEXT("m_cos_dots_leg"), TEXT("m_cos_lion_body"),
			TEXT("m_cos_magwayen_body"), TEXT("m_cos_magwayen_hand"), TEXT("m_cos_magwayen_leg"),
			TEXT("m_cos_ninja_body01"), TEXT("m_cos_ninja_body02"), TEXT("m_cos_pirate_body"),
			TEXT("m_cos_pirate_foot"), TEXT("m_cos_pirate_hand"), TEXT("m_cos_pirate_legs"),
			TEXT("m_cos_psy_body"), TEXT("m_cos_samurai_body"), TEXT("m_cos_syncmaster_body"),
			TEXT("m_cos_syncmaster_hand"), TEXT("m_cos_syncmaster_leg"), TEXT("m_cos_vip_admiral_body"),
			TEXT("m_cos_vip_admiral_foot"), TEXT("m_cos_vip_admiral_hand"), TEXT("m_cos_vip_admiral_leg"),
			TEXT("m_ez_jacket")
		};
		return MaleSet;
	}

	const TSet<FString>& GetFemaleCpsStemSet()
	{
		static const TSet<FString> FemaleSet = {
			TEXT("cfn0039_a"), TEXT("cfn0041_a"), TEXT("cfn0042_a"), TEXT("cfn0043_a"),
			TEXT("cfn0043_s"), TEXT("cfn0044_a"), TEXT("cfn0044_s"), TEXT("cfn0045_a"),
			TEXT("cfn0045_s"), TEXT("cod0001"), TEXT("cod0010_w"), TEXT("cod0020_w"),
			TEXT("cod0030_w"), TEXT("cof0020_w"), TEXT("cof0030_w"), TEXT("cot0020_w"),
			TEXT("cot0041"), TEXT("cou0001"), TEXT("cou0003_w"), TEXT("cou0005"),
			TEXT("cou0007"), TEXT("cou0009_w"), TEXT("cou0010_w"), TEXT("cou0011_w"),
			TEXT("cou0013"), TEXT("cou0014"), TEXT("cou0016_w"), TEXT("cou0017_w"),
			TEXT("cou0018_w"), TEXT("cou0020_w"), TEXT("cou0022_w"), TEXT("cou0030_w"),
			TEXT("cou1003_w"), TEXT("cun0010"), TEXT("cun0011"), TEXT("cun0012"),
			TEXT("cun0013"), TEXT("cun0024"), TEXT("cun0025"), TEXT("cun0026"),
			TEXT("cun0027"), TEXT("cun0028"), TEXT("cun0029"), TEXT("cun0030"),
			TEXT("cun0031"), TEXT("cun0032"), TEXT("cun0033"), TEXT("cun0300_w"),
			TEXT("cun0400_w"), TEXT("gbn0035_a"), TEXT("gbn0036_a"), TEXT("gbn0036_s"),
			TEXT("gbn0037_a"), TEXT("gbn0037_s"), TEXT("gbn0038_a"), TEXT("gbn0038_s"),
			TEXT("gbn0039_a"), TEXT("gbn0039_s"), TEXT("gbn0040_a"), TEXT("gbn0040_s"),
			TEXT("gbn0041_a"), TEXT("gbn0041_s"), TEXT("gbn0300_a_w"), TEXT("gbn0400_s_w")
		};
		return FemaleSet;
	}

	FCriticalSection& GetAppearanceCacheMutex()
	{
		static FCriticalSection Mutex;
		return Mutex;
	}

	TMap<FString, FString>& GetCpsArmorPathCache()
	{
		static TMap<FString, FString> Cache;
		return Cache;
	}

	TMap<FString, FString>& GetStaticAssetPathCache()
	{
		static TMap<FString, FString> Cache;
		return Cache;
	}

	FString NormalizeAssetTokenBase(const FString& Raw)
	{
		FString S = Raw.TrimStartAndEnd();
		if (S.IsEmpty())
		{
			return S;
		}
		int32 SlashIdx = INDEX_NONE;
		if (S.FindLastChar(TEXT('/'), SlashIdx))
		{
			S.RightChopInline(SlashIdx + 1);
		}
		if (S.FindLastChar(TEXT('\\'), SlashIdx))
		{
			S.RightChopInline(SlashIdx + 1);
		}
		static const TCHAR* KnownExts[] = {
			TEXT(".cps"), TEXT(".abl"), TEXT(".abf"), TEXT(".aps"), TEXT(".vcf"), TEXT(".vps"), TEXT(".chf"), TEXT(".mxf"), TEXT(".uasset"), TEXT(".x")
		};
		for (const TCHAR* Ext : KnownExts)
		{
			if (S.EndsWith(Ext, ESearchCase::IgnoreCase))
			{
				S.LeftChopInline(FCString::Strlen(Ext));
				break;
			}
		}
		FString Left, Right;
		if (S.Split(TEXT("."), &Left, &Right) && Left.Equals(Right, ESearchCase::IgnoreCase))
		{
			S = Left;
		}
		return S.TrimStartAndEnd();
	}

	FString ToPackagePathOnly(const FString& AssetOrPkgPath)
	{
		FString Pkg = AssetOrPkgPath.TrimStartAndEnd();
		int32 DotIdx = INDEX_NONE;
		if (Pkg.FindChar(TEXT('.'), DotIdx))
		{
			Pkg.LeftInline(DotIdx);
		}
		return Pkg;
	}

	FString ResolveFirstExistingPackageCached(const FString& CacheKey, const TArray<FString>& CandidatePackagePaths)
	{
		{
			FScopeLock Lock(&GetAppearanceCacheMutex());
			if (const FString* Found = GetStaticAssetPathCache().Find(CacheKey))
			{
				return *Found;
			}
		}

		FString ResolvedObjPath;
		for (const FString& RawCand : CandidatePackagePaths)
		{
			const FString Pkg = ToPackagePathOnly(RawCand);
			if (Pkg.IsEmpty())
			{
				continue;
			}
			if (FPackageName::DoesPackageExist(Pkg))
			{
				const FString Leaf = FPackageName::GetShortName(Pkg);
				ResolvedObjPath = FString::Printf(TEXT("%s.%s"), *Pkg, *Leaf);
				break;
			}
		}

		{
			FScopeLock Lock(&GetAppearanceCacheMutex());
			GetStaticAssetPathCache().Add(CacheKey, ResolvedObjPath);
		}
		return ResolvedObjPath;
	}
}

int32 FRanCharacterAppearance::GetFaceCount(bool bFemale)
{
	return bFemale ? 13 : 15;
}

int32 FRanCharacterAppearance::GetHairCount(bool bFemale)
{
	return bFemale ? UE_ARRAY_COUNT(GValidFemaleHairIds) : UE_ARRAY_COUNT(GValidMaleHairIds);
}

int32 FRanCharacterAppearance::NormalizeFaceIndex(bool bFemale, int32 FaceIdx)
{
	const int32 Count = GetFaceCount(bFemale);
	if (Count <= 0) return 0;
	const int32 Mod = FaceIdx % Count;
	return (Mod < 0) ? (Mod + Count) : Mod;
}

int32 FRanCharacterAppearance::NormalizeHairIndex(bool bFemale, int32 HairIdx)
{
	const int32* ValidIds = bFemale ? GValidFemaleHairIds : GValidMaleHairIds;
	const int32 Count = bFemale ? UE_ARRAY_COUNT(GValidFemaleHairIds) : UE_ARRAY_COUNT(GValidMaleHairIds);
	if (HairIdx >= 0)
	{
		for (int32 i = 0; i < Count; ++i)
		{
			if (ValidIds[i] == HairIdx)
			{
				return ValidIds[i];
			}
		}
	}
	const int32 Mod = HairIdx % Count;
	const int32 SafeSlot = (Mod < 0) ? (Mod + Count) : Mod;
	return ValidIds[SafeSlot];
}

FString FRanCharacterAppearance::GetFaceStem(bool bFemale, int32 FaceIdx)
{
	const int32 SafeIdx = NormalizeFaceIndex(bFemale, FaceIdx);
	return FString::Printf(TEXT("%s_%02d"), bFemale ? TEXT("SKM_W_Face") : TEXT("SKM_M_Face"), SafeIdx);
}

FString FRanCharacterAppearance::GetHairStem(bool bFemale, int32 HairIdx)
{
	const int32 SafeId = NormalizeHairIndex(bFemale, HairIdx);
	return FString::Printf(TEXT("%s_%02d"), bFemale ? TEXT("SKM_W_Hair") : TEXT("SKM_M_Hair"), SafeId);
}

FString FRanCharacterAppearance::ResolveFaceMeshPath(bool bFemale, int32 FaceIdx)
{
	const FString Stem = GetFaceStem(bFemale, FaceIdx);
	return FString::Printf(TEXT("/Game/RanChars/Faces/%s/%s/SkeletalMeshes/%s.%s"), *Stem, *Stem, *Stem, *Stem);
}

FString FRanCharacterAppearance::ResolveHairMeshPath(bool bFemale, int32 HairIdx)
{
	const FString Stem = GetHairStem(bFemale, HairIdx);
	return FString::Printf(TEXT("/Game/RanChars/Hair/%s/%s/SkeletalMeshes/%s.%s"), *Stem, *Stem, *Stem, *Stem);
}

bool FRanCharacterAppearance::IsGenderIncompatibleSkelPath(const FString& AssetPath, bool bFemale)
{
	if (AssetPath.IsEmpty())
	{
		return false;
	}
	const bool bIsMaleSkel = AssetPath.Contains(TEXT("/Armor/"), ESearchCase::IgnoreCase)
		|| AssetPath.Contains(TEXT("SKM_Armor_"), ESearchCase::IgnoreCase);
	const bool bIsFemaleSkel = AssetPath.Contains(TEXT("/ArmorFemale/"), ESearchCase::IgnoreCase)
		|| AssetPath.Contains(TEXT("SKM_FArmor_"), ESearchCase::IgnoreCase);
	return (bFemale && bIsMaleSkel) || (!bFemale && bIsFemaleSkel);
}

float FRanCharacterAppearance::GetCustomStaticEquipmentScale(bool bFemale)
{
	// Player mesh is baked at 9.313 cm/DX * 0.54 = 5.03 cm/DX (Male) or 9.686 * 0.52 = 5.04 cm/DX (Female).
	// StaticMesh equipment baked at 18.5..20.0 cm/DX needs 5.03 / 19.0 ~= 0.265 under SetUsingAbsoluteScale(true).
	return bFemale ? 0.26f : 0.27f;
}

FRotator FRanCharacterAppearance::GetBipedSpineUprightRotation()
{
	// On SKM_RanPlayer_Master / Female, Bip01_Spine2 & Bip01_Head have local +X=Up, +Y=Back, +Z=Left.
	// Verified via UE FRotationMatrix: FRotator(90, 180, 0) maps Mesh +X (Left/Right wingspan) -> Bone +Z (Left/Right),
	// Mesh +Y (Front/Back) -> Bone -Y (Forward/Back), Mesh +Z (Up) -> Bone +X (Up).
	return FRotator(90.0f, 180.0f, 0.0f);
}

FString FRanCharacterAppearance::ResolveCpsArmorMeshPath(const FString& CpsFileName, bool bFemale)
{
	const FString Trimmed = CpsFileName.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return FString();
	}

	if (Trimmed.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
	{
		// NEVER return a Male SKM_Armor_* for a Female character or vice-versa (causes SetLeaderPoseComponent collapse)!
		if (!IsGenderIncompatibleSkelPath(Trimmed, bFemale))
		{
			const FString CacheKey = FString::Printf(TEXT("RAW:%s:%s"), bFemale ? TEXT("F") : TEXT("M"), *Trimmed.ToLower());
			const FString Direct = ResolveFirstExistingPackageCached(CacheKey, { Trimmed });
			if (!Direct.IsEmpty())
			{
				return Direct;
			}
		}
		// Fall through to cross-gender stem remapping below (e.g. SKM_Armor_Cps_foo_m -> SKM_FArmor_Cps_foo_w)!
	}

	const FString RawBase = NormalizeAssetTokenBase(Trimmed);
	FString Stem = RawBase.ToLower();
	if (Stem.StartsWith(TEXT("skm_armor_cps_")))
	{
		Stem.RightChopInline(14);
	}
	else if (Stem.StartsWith(TEXT("skm_farmor_cps_")))
	{
		Stem.RightChopInline(15);
	}
	if (Stem.IsEmpty())
	{
		return FString();
	}

	const FString CacheKey = FString::Printf(TEXT("%s:%s"), bFemale ? TEXT("F") : TEXT("M"), *Stem);
	{
		FScopeLock Lock(&GetAppearanceCacheMutex());
		if (const FString* Cached = GetCpsArmorPathCache().Find(CacheKey))
		{
			return *Cached;
		}
	}

	// ALWAYS enforce character's actual gender skeleton (bFemale)!
	const bool bTargetFemale = bFemale;
	const TCHAR* Folder = bTargetFemale ? TEXT("ArmorFemale") : TEXT("Armor");
	const TCHAR* Prefix = bTargetFemale ? TEXT("SKM_FArmor_Cps_") : TEXT("SKM_Armor_Cps_");

	// Build stem variants (exact stem + gender-swapped _m/_w and m_/w_ twin if input came from opposite gender)
	TArray<FString> StemVariants;
	StemVariants.Add(Stem);
	if (bTargetFemale)
	{
		if (Stem.EndsWith(TEXT("_m")))
		{
			StemVariants.AddUnique(Stem.LeftChop(2) + TEXT("_w"));
		}
		if (Stem.StartsWith(TEXT("m_")))
		{
			StemVariants.AddUnique(TEXT("w_") + Stem.RightChop(2));
		}
	}
	else
	{
		if (Stem.EndsWith(TEXT("_w")))
		{
			StemVariants.AddUnique(Stem.LeftChop(2) + TEXT("_m"));
		}
		if (Stem.StartsWith(TEXT("w_")))
		{
			StemVariants.AddUnique(TEXT("m_") + Stem.RightChop(2));
		}
	}

	// Fast-path: curated 78 Male + 64 Female stems (verify package exists in case re-baked to flat path!)
	for (const FString& VarStem : StemVariants)
	{
		const bool bFastPathHit = bTargetFemale ? GetFemaleCpsStemSet().Contains(VarStem) : GetMaleCpsStemSet().Contains(VarStem);
		if (bFastPathHit)
		{
			const FString AssetStem = FString::Printf(TEXT("%s%s"), Prefix, *VarStem);
			const FString FastPkg = FString::Printf(
				TEXT("/Game/RanChars/%s/%s/%s/SkeletalMeshes/%s"),
				Folder, *AssetStem, *AssetStem, *AssetStem);
			if (FPackageName::DoesPackageExist(FastPkg))
			{
				const FString FastPath = FString::Printf(TEXT("%s.%s"), *FastPkg, *AssetStem);
				FScopeLock Lock(&GetAppearanceCacheMutex());
				GetCpsArmorPathCache().Add(CacheKey, FastPath);
				return FastPath;
			}
		}
	}

	// Dynamic lookup strictly within matching-gender folder (ArmorFemale for Female, Armor for Male!)
	TArray<FString> Candidates;
	for (const FString& VarStem : StemVariants)
	{
		const FString AssetStem = FString::Printf(TEXT("%s%s"), Prefix, *VarStem);
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/%s/%s/%s/SkeletalMeshes/%s"), Folder, *AssetStem, *AssetStem, *AssetStem));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/%s/%s/%s"), Folder, *AssetStem, *AssetStem));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/%s/%s"), Folder, *AssetStem));
	}

	FString ResolvedPath;
	for (const FString& Pkg : Candidates)
	{
		if (FPackageName::DoesPackageExist(Pkg))
		{
			const FString Leaf = FPackageName::GetShortName(Pkg);
			ResolvedPath = FString::Printf(TEXT("%s.%s"), *Pkg, *Leaf);
			break;
		}
	}

	{
		FScopeLock Lock(&GetAppearanceCacheMutex());
		GetCpsArmorPathCache().Add(CacheKey, ResolvedPath);
	}
	return ResolvedPath;
}

FString FRanCharacterAppearance::ResolveLegacyBodyArmorMeshPath(int32 SlotIndex, int32 MainID, int32 SubID, bool bFemale)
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

FString FRanCharacterAppearance::ResolveBodyArmorMeshPath(int32 SlotIndex, int32 MainID, int32 SubID, bool bFemale, const FString& CpsFileName)
{
	const FString DirectCpsPath = ResolveCpsArmorMeshPath(CpsFileName, bFemale);
	if (!DirectCpsPath.IsEmpty())
	{
		return DirectCpsPath;
	}
	return ResolveLegacyBodyArmorMeshPath(SlotIndex, MainID, SubID, bFemale);
}

void FRanCharacterAppearance::SetBaseFaceHairSectionsVisible(USkeletalMeshComponent* BaseMesh, bool bShowFace, bool bShowHair)
{
	if (!BaseMesh) return;
	const TArray<FName> SlotNames = BaseMesh->GetMaterialSlotNames();
	for (int32 i = 0; i < SlotNames.Num(); ++i)
	{
		const FString Low = SlotNames[i].ToString().ToLower();
		if (Low.Contains(TEXT("face")))
		{
			BaseMesh->ShowMaterialSection(i, 0, bShowFace, 0);
		}
		else if (Low.Contains(TEXT("hair")))
		{
			BaseMesh->ShowMaterialSection(i, 0, bShowHair, 0);
		}
	}
}

void FRanCharacterAppearance::SetBaseBodyRegionVisible(USkeletalMeshComponent* BaseMesh, int32 SlotIndex, bool bVisible)
{
	if (!BaseMesh) return;
	const TArray<FName> SlotNames = BaseMesh->GetMaterialSlotNames();
	for (int32 i = 0; i < SlotNames.Num(); ++i)
	{
		const FString Low = SlotNames[i].ToString().ToLower();
		if (Low.Contains(TEXT("face")) || Low.Contains(TEXT("hair")))
		{
			continue;
		}

		const bool bIsHand  = Low.Contains(TEXT("hand"));
		const bool bIsFoot  = Low.Contains(TEXT("foot"));
		const bool bIsLower = Low.Contains(TEXT("leg")) || (Low.Contains(TEXT("teacher_body")) && i == 0);
		const bool bIsUpper = Low.Contains(TEXT("body")) || Low.Contains(TEXT("arm")) || Low.Contains(TEXT("kucktoo"));

		bool bMatch = false;
		if (SlotIndex == 1) bMatch = bIsUpper && !bIsLower && !bIsHand && !bIsFoot;
		else if (SlotIndex == 2) bMatch = bIsLower;
		else if (SlotIndex == 3) bMatch = bIsHand;
		else if (SlotIndex == 4) bMatch = bIsFoot;
		else if (SlotIndex == 14) bMatch = bIsUpper || bIsLower || bIsFoot;
		else if (SlotIndex == -1) bMatch = bIsUpper || bIsLower || bIsHand || bIsFoot;

		if (bMatch)
		{
			BaseMesh->ShowMaterialSection(i, 0, bVisible, 0);
		}
	}
}

int32 FRanCharacterAppearance::DetectWeaponArchetype(int32 ClassFlags, const FString& WeaponCpsName, const FString& GearAssetName)
{
	const FString Combined = (WeaponCpsName + TEXT(" ") + GearAssetName).ToLower();
	if (!Combined.TrimStartAndEnd().IsEmpty())
	{
		if (Combined.Contains(TEXT("scythe"))) return 5;
		if (Combined.Contains(TEXT("dagger")) || Combined.Contains(TEXT("katar")) || Combined.Contains(TEXT("dirk"))) return 6;
		if (Combined.Contains(TEXT("bow")) || Combined.Contains(TEXT("bdn"))) return 2;
		if (Combined.Contains(TEXT("staff")) || Combined.Contains(TEXT("wand")) || Combined.Contains(TEXT("spear")) || Combined.Contains(TEXT("srn")) || Combined.Contains(TEXT("jipang"))) return 3;
		if (Combined.Contains(TEXT("gun")) || Combined.Contains(TEXT("rail")) || Combined.Contains(TEXT("portal")) || Combined.Contains(TEXT("pistol")) || Combined.Contains(TEXT("rifle"))) return 4;
		if (Combined.Contains(TEXT("glove")) || Combined.Contains(TEXT("knuckle")) || Combined.Contains(TEXT("gaunt")) || Combined.Contains(TEXT("fist")) || Combined.Contains(TEXT("ckn")) || Combined.Contains(TEXT("sck"))) return 0;
		if (Combined.Contains(TEXT("sword")) || Combined.Contains(TEXT("blade")) || Combined.Contains(TEXT("kat")) || Combined.Contains(TEXT("bld"))) return 1;
	}

	if (ClassFlags & (0x0001 | 0x0040)) return 0;                  // Brawler
	if (ClassFlags & (0x0004 | 0x0100)) return 2;                  // Archer
	if (ClassFlags & (0x0008 | 0x0200)) return 3;                  // Shaman
	if (ClassFlags & (0x0400 | 0x0800)) return 4;                  // Gunner
	if (ClassFlags & (0x4000 | 0x8000)) return 5;                  // Tricker -> Scythe / Polearm
	if (ClassFlags & (0x1000 | 0x2000)) return 6;                  // Assassin -> Dagger
	if (ClassFlags & (0x0002 | 0x0080 | 0x0010 | 0x0020)) return 1; // Swordsman / Extreme
	return 1;
}

const FRanWeaponGripSpec& FRanCharacterAppearance::GetWeaponGripSpec(int32 WeaponArchetype, bool bIsFemale)
{
	static const FRanWeaponGripSpec MaleSpecs[7] = {
		// 0: Brawler / Glove (+X oriented, dual-wield)
		{
			TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Glove.SM_RanWeapon_Glove"),
			TEXT("Brawler"), 0,
			FVector(0.0f, 0.0f, 0.0f), FRotator(0.0f, 0.0f, 0.0f),
			FVector(0.0f, 0.0f, 0.0f), FRotator(0.0f, 180.0f, 0.0f),
			0.36f, 0.34f, true, false,
			FVector::ZeroVector, FVector::ZeroVector
		},
		// 1: Swordsman / Sword (-Z blade tip; handle Z~45.5, Hero/Legacy sword ~59.5cm * 0.78 = ~46cm realistic blade)
		{
			TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Sword.SM_RanWeapon_Sword"),
			TEXT("Sword"), 1,
			FVector(3.0f, 0.0f, 45.5f), FRotator(20.0f, 120.0f, -135.0f),
			FVector(3.0f, 0.0f, 45.5f), FRotator(20.0f, -60.0f, 135.0f),
			0.78f, 0.76f, false, false,
			FVector(7.73f, -1.53f, 2.82f), FVector(7.73f, 1.53f, -2.82f)
		},
		// 2: Archer / Bow (+Y limbs, +X sight arch; held vertically upright in LEFT HAND Bip01_L_Hand matching RAN Bow Idle AN_SUB_BOW=6 a_m_10_stay/a_w_10_stay)
		{
			TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Bow.SM_RanWeapon_Bow"),
			TEXT("Bow"), 2,
			FVector(0.0f, 0.0f, 0.0f), FRotator(0.0f, 30.0f, 0.0f),
			FVector(0.0f, 0.0f, 0.0f), FRotator(0.0f, 30.0f, 0.0f),
			0.31f, 0.30f, false, true,
			FVector::ZeroVector, FVector::ZeroVector
		},
		// 3: Shaman / Staff (+Y shaft; 259cm Hero Staff * 0.34 = 88cm!)
		{
			TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Staff.SM_RanWeapon_Staff"),
			TEXT("Staff"), 3,
			FVector(0.0f, 0.0f, 0.0f), FRotator(80.0f, 0.0f, -10.0f),
			FVector(0.0f, 0.0f, 0.0f), FRotator(80.0f, 180.0f, 10.0f),
			0.34f, 0.33f, false, false,
			FVector::ZeroVector, FVector::ZeroVector
		},
		// 4: Gunner / Gun (+Y barrel)
		{
			TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Gun.SM_RanWeapon_Gun"),
			TEXT("Gun"), 4,
			FVector(0.0f, 0.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f),
			FVector(0.0f, 0.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f),
			0.34f, 0.32f, false, false,
			FVector::ZeroVector, FVector::ZeroVector
		},
		// 5: Scythe (+Z shaft at X=16.40 Z=48; 292cm Hero Scythe * 0.34 = 99cm!)
		{
			TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Scythe.SM_RanWeapon_Scythe"),
			TEXT("Scythe"), 5,
			FVector(16.40f, 0.0f, 48.0f), FRotator(-25.0f, 135.0f, 45.0f),
			FVector(16.40f, 0.0f, 48.0f), FRotator(-25.0f, -45.0f, -45.0f),
			0.36f, 0.34f, false, false,
			FVector(7.73f, -1.53f, 2.82f), FVector(7.73f, 1.53f, -2.82f)
		},
		// 6: Dagger (+Z blade, Z=0..58, handle Z=8..14, dual-wield)
		{
			TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Dagger.SM_RanWeapon_Dagger"),
			TEXT("Dagger"), 6,
			FVector(0.0f, 0.0f, 8.0f), FRotator(78.0f, 0.0f, -15.0f),
			FVector(0.0f, 0.0f, 8.0f), FRotator(78.0f, 180.0f, 15.0f),
			0.34f, 0.34f, true, false,
			FVector::ZeroVector, FVector::ZeroVector
		}
	};

	static const FRanWeaponGripSpec FemaleSpecs[7] = {
		MaleSpecs[0],
		// 1: Female Sword (-Z blade, handle Z~45.5, calibrated to SKM_RanPlayer_Female Bip01_R_Hand)
		{
			TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Sword.SM_RanWeapon_Sword"),
			TEXT("Sword"), 1,
			FVector(3.0f, 0.0f, 45.5f), FRotator(5.0f, 30.0f, -180.0f),
			FVector(3.0f, 0.0f, 45.5f), FRotator(5.0f, -150.0f, 180.0f),
			0.74f, 0.72f, false, false,
			FVector(5.0f, -0.8f, 4.2f), FVector(5.0f, 0.8f, -4.2f)
		},
		// 2: Female Bow (+Y limbs, +X sight arch; calibrated upright on SKM_RanPlayer_Female Bip01_L_Hand in a_w_10_stay)
		{
			TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Bow.SM_RanWeapon_Bow"),
			TEXT("Bow"), 2,
			FVector(0.0f, 0.0f, 0.0f), FRotator(0.0f, 25.0f, 0.0f),
			FVector(0.0f, 0.0f, 0.0f), FRotator(0.0f, 25.0f, 0.0f),
			0.31f, 0.30f, false, true,
			FVector::ZeroVector, FVector::ZeroVector
		},
		MaleSpecs[3],
		MaleSpecs[4],
		// 5: Female Scythe (verified clean inside Female palm & clear of hair/shoulder)
		{
			TEXT("/Game/RanChars/Weapons/SM_RanWeapon_Scythe.SM_RanWeapon_Scythe"),
			TEXT("Scythe"), 5,
			FVector(16.40f, 0.0f, 48.0f), FRotator(-25.0f, -90.0f, -75.0f),
			FVector(16.40f, 0.0f, 48.0f), FRotator(-25.0f, 90.0f, 75.0f),
			0.34f, 0.32f, false, false,
			FVector(5.2f, -0.6f, 4.2f), FVector(5.2f, 0.6f, -4.2f)
		},
		MaleSpecs[6]
	};

	const int32 Idx = FMath::Clamp(WeaponArchetype, 0, 6);
	return bIsFemale ? FemaleSpecs[Idx] : MaleSpecs[Idx];
}

FVector FRanCharacterAppearance::ComputeHandRelativeLocation(
	const USkeletalMeshComponent* SkelMesh,
	const FName& SocketName,
	const FRotator& RelRot,
	const FVector& GripPointCm,
	float WeaponWorldScale,
	const FVector& PalmOffsetCm)
{
	if (GripPointCm.IsNearlyZero() && PalmOffsetCm.IsNearlyZero())
	{
		return FVector::ZeroVector;
	}
	double HandScale = 0.05;
	if (SkelMesh && SocketName != NAME_None && SkelMesh->DoesSocketExist(SocketName))
	{
		const FVector S = SkelMesh->GetSocketTransform(SocketName, RTS_World).GetScale3D();
		if (S.X > 0.002)
		{
			HandScale = S.X;
		}
	}
	const double Ratio = static_cast<double>(WeaponWorldScale) / HandScale;
	return (PalmOffsetCm / HandScale) + RelRot.RotateVector(-GripPointCm) * Ratio;
}

FRanWeaponAuraSpec FRanCharacterAppearance::GetWeaponAuraSpec(int32 Grade)
{
	FRanWeaponAuraSpec Spec;
	if (Grade < 7)
	{
		return Spec;
	}
	Spec.bActive = true;
	if (Grade >= 15)
	{
		Spec.Color = FLinearColor(1.0f, 0.50f, 0.08f);
		Spec.LightIntensity = 6.0f;
		Spec.AttenRadius = 235.0f;
		Spec.EmissiveBoost = 2.10f;
		Spec.EmberSpawnRateScale = 1.80f;
		Spec.EmberGradeScale = 1.35f;
		Spec.MaterialPath = TEXT("/Game/RanEffects/M_Aura_Plus15_Solar.M_Aura_Plus15_Solar");
	}
	else if (Grade >= 11)
	{
		Spec.Color = FLinearColor(0.88f, 0.14f, 0.95f);
		Spec.LightIntensity = 4.6f;
		Spec.AttenRadius = 210.0f;
		Spec.EmissiveBoost = 1.85f;
		Spec.EmberSpawnRateScale = 1.30f;
		Spec.EmberGradeScale = 1.15f;
		Spec.MaterialPath = TEXT("/Game/RanEffects/M_Aura_Plus11_Crimson.M_Aura_Plus11_Crimson");
	}
	else if (Grade >= 9)
	{
		// Rich warm gold without blowing out to white bloom
		Spec.Color = FLinearColor(1.0f, 0.72f, 0.12f);
		Spec.LightIntensity = 3.2f;
		Spec.AttenRadius = 185.0f;
		Spec.EmissiveBoost = 1.35f;
		Spec.EmberSpawnRateScale = 0.95f;
		Spec.EmberGradeScale = 1.00f;
		Spec.MaterialPath = TEXT("/Game/RanEffects/M_Aura_Plus9_Gold.M_Aura_Plus9_Gold");
	}
	else
	{
		Spec.Color = FLinearColor(0.10f, 0.85f, 1.0f);
		Spec.LightIntensity = 2.8f;
		Spec.AttenRadius = 170.0f;
		Spec.EmissiveBoost = 1.45f;
		Spec.EmberSpawnRateScale = 0.65f;
		Spec.EmberGradeScale = 0.85f;
		Spec.MaterialPath = TEXT("/Game/RanEffects/M_Aura_Plus7_Cyan.M_Aura_Plus7_Cyan");
	}
	return Spec;
}

FRanWeaponAuraSpec FRanCharacterAppearance::GetWeaponAuraSpec(int32 Grade, const URanNetBridgeSubsystem* Net)
{
	FRanWeaponAuraSpec Spec = GetWeaponAuraSpec(Grade);
	if (!Spec.bActive || !Net)
	{
		return Spec;
	}

	const TCHAR* GradeStem = nullptr;
	if (Grade >= 15) GradeStem = TEXT("grade_5");
	else if (Grade >= 13) GradeStem = TEXT("grade_4");
	else if (Grade >= 11) GradeStem = TEXT("grade_3");
	else if (Grade >= 9) GradeStem = TEXT("grade_2");
	else if (Grade >= 7) GradeStem = TEXT("grade_1");

	if (!GradeStem)
	{
		return Spec;
	}

	const TArray<FRanEffectCharLayer> Layers = Net->GetEffectCharLayers(GradeStem);
	if (Layers.Num() == 0)
	{
		return Spec;
	}

	FVector ColorSum = FVector::ZeroVector;
	int32 ColorCount = 0;
	float IntensitySum = 0.0f;
	int32 IntensityCount = 0;
	FString ResolvedTexPath;

	for (const FRanEffectCharLayer& Layer : Layers)
	{
		const float Lum = Layer.ColorR + Layer.ColorG + Layer.ColorB;
		const bool bIsDefaultWhite = FMath::IsNearlyEqual(Layer.ColorR, 1.0f, 0.01f)
			&& FMath::IsNearlyEqual(Layer.ColorG, 1.0f, 0.01f)
			&& FMath::IsNearlyEqual(Layer.ColorB, 1.0f, 0.01f);
		if (Lum > 0.05f && !bIsDefaultWhite)
		{
			ColorSum += FVector(
				FMath::Clamp(Layer.ColorR, 0.0f, 1.5f),
				FMath::Clamp(Layer.ColorG, 0.0f, 1.5f),
				FMath::Clamp(Layer.ColorB, 0.0f, 1.5f));
			++ColorCount;
		}
		if (Layer.Intensity > 0.05f)
		{
			IntensitySum += FMath::Clamp(Layer.Intensity, 0.5f, 2.5f);
			++IntensityCount;
		}
		if (ResolvedTexPath.IsEmpty() && !Layer.TextureStem.IsEmpty())
		{
			TArray<FString> TexParts;
			Layer.TextureStem.ParseIntoArray(TexParts, TEXT(";"), true);
			for (const FString& RawPart : TexParts)
			{
				FString CleanTex = NormalizeAssetTokenBase(RawPart);
				FString Sanitized;
				bool bPrevUnder = false;
				for (int32 i = 0; i < CleanTex.Len(); ++i)
				{
					const TCHAR Ch = CleanTex[i];
					const bool bOk = (Ch >= TEXT('A') && Ch <= TEXT('Z')) || (Ch >= TEXT('a') && Ch <= TEXT('z')) || (Ch >= TEXT('0') && Ch <= TEXT('9')) || Ch == TEXT('_') || Ch == TEXT('-');
					if (bOk)
					{
						Sanitized.AppendChar(Ch);
						bPrevUnder = false;
					}
					else if (!bPrevUnder)
					{
						Sanitized.AppendChar(TEXT('_'));
						bPrevUnder = true;
					}
				}
				Sanitized = Sanitized.ToLower();
				if (Sanitized.IsEmpty()) continue;

				const FString LevelEditPkg = FString::Printf(TEXT("/Game/RanEffects/LevelEditTex/T_Eff_%s"), *Sanitized);
				const FString RootEffPkg = FString::Printf(TEXT("/Game/RanEffects/T_Eff_%s"), *Sanitized);
				const FString Found = ResolveFirstExistingPackageCached(
					FString::Printf(TEXT("EFFTEX:%s"), *Sanitized),
					{ LevelEditPkg, RootEffPkg });
				if (!Found.IsEmpty())
				{
					ResolvedTexPath = Found;
					break;
				}
			}
		}
	}

	if (ColorCount > 0)
	{
		const FLinearColor LayerAvgColor(
			FMath::Clamp(static_cast<float>(ColorSum.X / ColorCount), 0.05f, 1.0f),
			FMath::Clamp(static_cast<float>(ColorSum.Y / ColorCount), 0.05f, 1.0f),
			FMath::Clamp(static_cast<float>(ColorSum.Z / ColorCount), 0.05f, 1.0f),
			1.0f);
		Spec.Color = FLinearColor::LerpUsingHSV(Spec.Color, LayerAvgColor, 0.38f);
	}
	if (IntensityCount > 0)
	{
		const float AvgInt = FMath::Clamp(IntensitySum / static_cast<float>(IntensityCount), 0.85f, 1.45f);
		Spec.EmissiveBoost = FMath::Clamp(Spec.EmissiveBoost * AvgInt, 1.0f, 2.8f);
	}
	if (!ResolvedTexPath.IsEmpty())
	{
		Spec.EffectCharTexturePath = ResolvedTexPath;
	}

	return Spec;
}

FString FRanCharacterAppearance::ResolveHeroWeaponMeshPath(int32 WeaponArchetype)
{
	static const TCHAR* HeroNames[7] = {
		TEXT("SM_RanHeroWeapon_Glove"),
		TEXT("SM_RanHeroWeapon_Sword"),
		TEXT("SM_RanHeroWeapon_Bow"),
		TEXT("SM_RanHeroWeapon_Staff"),
		TEXT("SM_RanHeroWeapon_Gun"),
		TEXT("SM_RanHeroWeapon_Scythe"),
		TEXT("SM_RanHeroWeapon_Dagger")
	};
	const int32 Idx = FMath::Clamp(WeaponArchetype, 0, 6);
	const TCHAR* AssetName = HeroNames[Idx];
	const FString PkgPath = FString::Printf(TEXT("/Game/RanChars/Weapons/Hero/%s"), AssetName);
	if (FPackageName::DoesPackageExist(PkgPath))
	{
		return FString::Printf(TEXT("%s.%s"), *PkgPath, AssetName);
	}
	return FString();
}

FString FRanCharacterAppearance::ResolveHeroBossRigMeshPath(const FString& BossStem)
{
	FString Stem = BossStem.TrimStartAndEnd().ToLower();
	if (Stem.IsEmpty())
	{
		return FString();
	}
	if (Stem.StartsWith(TEXT("skm_crowmxf_")))
	{
		Stem.RightChopInline(12);
	}
	else if (Stem.StartsWith(TEXT("skm_crow_")))
	{
		Stem.RightChopInline(9);
	}
	else if (Stem.StartsWith(TEXT("sm_crow_")))
	{
		Stem.RightChopInline(8);
	}
	else if (Stem.StartsWith(TEXT("skm_heroboss_")))
	{
		Stem.RightChopInline(13);
	}
	if (Stem.EndsWith(TEXT(".chf")))
	{
		Stem.LeftChopInline(4);
	}

	const TArray<FString> Candidates = {
		FString::Printf(TEXT("/Game/RanChars/BossesHero/%s/SKM_HeroBoss_%s"), *Stem, *Stem),
		FString::Printf(TEXT("/Game/RanChars/BossesHero/SKM_HeroBoss_%s/SKM_HeroBoss_%s"), *Stem, *Stem),
		FString::Printf(TEXT("/Game/RanChars/BossesHero/%s/SKM_CrowMxf_%s"), *Stem, *Stem),
		FString::Printf(TEXT("/Game/RanChars/BossesHero/SKM_HeroBoss_%s"), *Stem),
		FString::Printf(TEXT("/Game/RanChars/BossesHero/SKM_CrowMxf_%s"), *Stem)
	};
	for (const FString& Pkg : Candidates)
	{
		if (FPackageName::DoesPackageExist(Pkg))
		{
			const FString Leaf = FPackageName::GetShortName(Pkg);
			return FString::Printf(TEXT("%s.%s"), *Pkg, *Leaf);
		}
	}
	return FString();
}

void FRanCharacterAppearance::ApplyContactAndCapsuleShadows(
	USkeletalMeshComponent* SkelMesh,
	bool bEnableContact,
	bool bEnableCapsule,
	float CapsuleShadowMinVisibility)
{
	if (!SkelMesh)
	{
		return;
	}
	SkelMesh->bCastContactShadow = bEnableContact ? 1 : 0;
	SkelMesh->bCastCapsuleIndirectShadow = bEnableCapsule ? 1 : 0;
	SkelMesh->CapsuleIndirectShadowMinVisibility = FMath::Clamp(CapsuleShadowMinVisibility, 0.05f, 1.0f);
	SkelMesh->MarkRenderStateDirty();
}

FString FRanCharacterAppearance::ResolveRankBadgePath(int32 RankIndex, bool bAltStyle)
{
	const int32 Clamped = FMath::Clamp(RankIndex, 0, 9);
	const int32 OneBased = Clamped + 1;
	if (bAltStyle)
	{
		return FString::Printf(TEXT("/Game/RanUI/Ranks2/T_RanRank2_%02d.T_RanRank2_%02d"), OneBased, OneBased);
	}
	return FString::Printf(TEXT("/Game/RanUI/Ranks/T_RanRank_%02d.T_RanRank_%02d"), OneBased, OneBased);
}

FString FRanCharacterAppearance::GetRankGuiMmrIconPath()
{
	return TEXT("/Game/RanUI/Ranks/T_RanGui_MMR.T_RanGui_MMR");
}

FString FRanCharacterAppearance::ResolveHeadGearMeshPath(const FString& GearAsset)
{
	const FString Trimmed = GearAsset.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return FString();
	}
	if (Trimmed.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
	{
		return ResolveFirstExistingPackageCached(FString::Printf(TEXT("HG:%s"), *Trimmed.ToLower()), { Trimmed });
	}

	const FString Base = NormalizeAssetTokenBase(Trimmed);
	if (Base.IsEmpty())
	{
		return FString();
	}

	const FString BaseLower = Base.ToLower();
	TArray<FString> Candidates;
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/%s"), *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/%s"), *Base));
	if (!Base.StartsWith(TEXT("SM_"), ESearchCase::IgnoreCase) && !Base.StartsWith(TEXT("SKM_"), ESearchCase::IgnoreCase))
	{
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/SM_Head_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/SM_Head_%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Head_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Head_%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Att_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Att_%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/SM_Gear_%s"), *BaseLower));
	}
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/%s/%s"), *Base, *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/%s/%s"), *Base, *Base));

	return ResolveFirstExistingPackageCached(FString::Printf(TEXT("HG:%s"), *BaseLower), Candidates);
}

FString FRanCharacterAppearance::ResolveWeaponSkinMeshPath(const FString& GearAsset)
{
	const FString Trimmed = GearAsset.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return FString();
	}
	if (Trimmed.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
	{
		return ResolveFirstExistingPackageCached(FString::Printf(TEXT("WS:%s"), *Trimmed.ToLower()), { Trimmed });
	}

	const FString Base = NormalizeAssetTokenBase(Trimmed);
	if (Base.IsEmpty())
	{
		return FString();
	}

	const FString BaseLower = Base.ToLower();
	TArray<FString> Candidates;
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/%s"), *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Weapons/Skins/%s"), *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Weapons/%s"), *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/%s"), *Base));
	if (!Base.StartsWith(TEXT("SM_"), ESearchCase::IgnoreCase) && !Base.StartsWith(TEXT("SKM_"), ESearchCase::IgnoreCase))
	{
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Weapons/Skins/SM_Weap_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Weapons/Skins/SM_Weap_%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Weapons/SM_Weap_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/SM_Weap_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/SM_Gear_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Att_%s"), *BaseLower));
	}
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Weapons/Skins/%s/%s"), *Base, *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Weapons/%s/%s"), *Base, *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/%s/%s"), *Base, *Base));

	return ResolveFirstExistingPackageCached(FString::Printf(TEXT("WS:%s"), *BaseLower), Candidates);
}

FString FRanCharacterAppearance::ResolveWingMeshPath(const FString& WingAssetOrCps)
{
	static const TCHAR* DefaultWingPath = TEXT("/Game/RanChars/Accessories/SM_RanWings_Phoenix.SM_RanWings_Phoenix");

	const FString Trimmed = WingAssetOrCps.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return DefaultWingPath;
	}
	if (Trimmed.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
	{
		const FString Found = ResolveFirstExistingPackageCached(FString::Printf(TEXT("WG:%s"), *Trimmed.ToLower()), { Trimmed });
		return Found.IsEmpty() ? FString(DefaultWingPath) : Found;
	}

	const FString Base = NormalizeAssetTokenBase(Trimmed);
	if (Base.IsEmpty())
	{
		return DefaultWingPath;
	}

	const FString BaseLower = Base.ToLower();
	TArray<FString> Candidates;
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/%s"), *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/%s/%s"), *Base, *Base));
	if (!Base.StartsWith(TEXT("SM_"), ESearchCase::IgnoreCase) && !Base.StartsWith(TEXT("SKM_"), ESearchCase::IgnoreCase))
	{
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Wing_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Wing_%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Att_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Att_%s"), *Base));
	}
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/%s"), *Base));

	const FString Found = ResolveFirstExistingPackageCached(FString::Printf(TEXT("WG:%s"), *BaseLower), Candidates);
	return Found.IsEmpty() ? FString(DefaultWingPath) : Found;
}

FString FRanCharacterAppearance::ResolveVehicleMeshPath(const FString& VehicleAssetOrCps, int32 VehicleType)
{
	const bool bIsBoard = (VehicleType == 0);
	const TCHAR* DefaultVehiclePath = bIsBoard
		? TEXT("/Game/RanChars/Accessories/SM_RanVehicle_Board.SM_RanVehicle_Board")
		: TEXT("/Game/RanChars/Accessories/SM_RanVehicle_Bike.SM_RanVehicle_Bike");

	const FString Trimmed = VehicleAssetOrCps.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return DefaultVehiclePath;
	}
	if (Trimmed.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
	{
		const FString Found = ResolveFirstExistingPackageCached(FString::Printf(TEXT("VH:%s"), *Trimmed.ToLower()), { Trimmed });
		return Found.IsEmpty() ? FString(DefaultVehiclePath) : Found;
	}

	const FString Base = NormalizeAssetTokenBase(Trimmed);
	if (Base.IsEmpty())
	{
		return DefaultVehiclePath;
	}

	const FString BaseLower = Base.ToLower();
	FString VehDirStem = BaseLower;
	if (VehDirStem.StartsWith(TEXT("skm_vehicle_")))
	{
		VehDirStem.RightChopInline(12);
	}
	else if (VehDirStem.StartsWith(TEXT("sm_vehicle_")))
	{
		VehDirStem.RightChopInline(11);
	}

	TArray<FString> Candidates;
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s"), *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/%s"), *Base, *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/%s/SkeletalMeshes/%s"), *Base, *Base, *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/SkeletalMeshes/%s"), *Base, *Base));
	if (!VehDirStem.IsEmpty() && VehDirStem != BaseLower)
	{
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/SKM_Vehicle_%s"), *VehDirStem, *VehDirStem));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/SkeletalMeshes/SKM_Vehicle_%s"), *VehDirStem, *VehDirStem));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/SKM_Vehicle_%s/SkeletalMeshes/SKM_Vehicle_%s"), *VehDirStem, *VehDirStem, *VehDirStem));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/SKM_Vehicle_%s"), *VehDirStem));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/%s"), *VehDirStem, *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/%s/SkeletalMeshes/%s"), *VehDirStem, *Base, *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/SkeletalMeshes/%s"), *VehDirStem, *Base));
	}
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/%s"), *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/%s/%s"), *Base, *Base));
	if (!Base.StartsWith(TEXT("SM_"), ESearchCase::IgnoreCase) && !Base.StartsWith(TEXT("SKM_"), ESearchCase::IgnoreCase))
	{
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/SKM_Vehicle_%s"), *BaseLower, *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/SKM_Vehicle_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/SKM_Vehicle_%s/SKM_Vehicle_%s"), *BaseLower, *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/SM_Vehicle_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/SM_Vehicle_%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SKM_Vehicle_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Vehicle_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Vehicle_%s"), *Base));
	}
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/%s"), *Base));

	const FString Found = ResolveFirstExistingPackageCached(FString::Printf(TEXT("VH:%s"), *BaseLower), Candidates);
	return Found.IsEmpty() ? FString(DefaultVehiclePath) : Found;
}

FString FRanCharacterAppearance::ResolveAttBoneMeshPath(const URanNetBridgeSubsystem* Net, const FString& CpsOrAblKey, FRanAttBoneDef* OutDef)
{
	const FString Trimmed = CpsOrAblKey.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return FString();
	}

	auto ResolveTokenToMesh = [](const FString& Token) -> FString
	{
		const FString CleanTok = Token.TrimStartAndEnd();
		if (CleanTok.IsEmpty())
		{
			return FString();
		}
		if (CleanTok.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
		{
			return ResolveFirstExistingPackageCached(FString::Printf(TEXT("ATT:%s"), *CleanTok.ToLower()), { CleanTok });
		}
		const FString Base = NormalizeAssetTokenBase(CleanTok);
		if (Base.IsEmpty())
		{
			return FString();
		}
		const FString BaseLower = Base.ToLower();
		TArray<FString> Candidates;
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/%s/%s"), *Base, *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/%s"), *Base, *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Weapons/Skins/%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Weapons/%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s"), *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s/%s"), *Base, *Base));
		if (!Base.StartsWith(TEXT("SM_"), ESearchCase::IgnoreCase) && !Base.StartsWith(TEXT("SKM_"), ESearchCase::IgnoreCase))
		{
			Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Att_%s"), *BaseLower));
			Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/%s/SKM_Vehicle_%s"), *BaseLower, *BaseLower));
			Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/SKM_Vehicle_%s"), *BaseLower));
			Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Vehicles/SM_Vehicle_%s"), *BaseLower));
			Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Weapons/Skins/SM_Weap_%s"), *BaseLower));
			Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Gear/SM_Head_%s"), *BaseLower));
			Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/SM_Wing_%s"), *BaseLower));
			Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s/SKM_Pet_%s"), *BaseLower, *BaseLower));
		}
		return ResolveFirstExistingPackageCached(FString::Printf(TEXT("ATT:%s"), *BaseLower), Candidates);
	};

	if (Net)
	{
		FRanAttBoneDef Def;
		if (Net->ResolveAttBoneAsset(Trimmed, Def))
		{
			if (OutDef)
			{
				*OutDef = Def;
			}
			if (!Def.AssetPath.IsEmpty())
			{
				const FString Resolved = ResolveTokenToMesh(Def.AssetPath);
				if (!Resolved.IsEmpty())
				{
					return Resolved;
				}
			}
			if (!Def.PieceFiles.IsEmpty())
			{
				FString NormalizedPieces = Def.PieceFiles;
				NormalizedPieces.ReplaceInline(TEXT(","), TEXT(";"));
				TArray<FString> Parts;
				NormalizedPieces.ParseIntoArray(Parts, TEXT(";"), true);
				for (const FString& Part : Parts)
				{
					const FString ResolvedPiece = ResolveTokenToMesh(Part);
					if (!ResolvedPiece.IsEmpty())
					{
						return ResolvedPiece;
					}
				}
			}
			if (!Def.SourceFile.IsEmpty())
			{
				const FString ResolvedSrc = ResolveTokenToMesh(Def.SourceFile);
				if (!ResolvedSrc.IsEmpty())
				{
					return ResolvedSrc;
				}
			}
		}
	}

	return ResolveTokenToMesh(Trimmed);
}

FString FRanCharacterAppearance::ResolvePetMeshPath(const FString& PetChfOrAssetStem)
{
	static const TCHAR* DefaultPetPath = TEXT("/Game/RanChars/Accessories/SM_RanPet_Cat.SM_RanPet_Cat");

	const FString Trimmed = PetChfOrAssetStem.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return DefaultPetPath;
	}
	// v4.9.2 STRICT GUARD: Never let a Pet resolve to a Player Weapon or Armor asset (fixes Pet Card spawning katana sword!)
	const FString TrimLower = Trimmed.ToLower();
	if (TrimLower.Contains(TEXT("/armor/")) || TrimLower.Contains(TEXT("/armorfemale/"))
		|| TrimLower.Contains(TEXT("/weapons/")) || TrimLower.Contains(TEXT("skm_armor_cps_"))
		|| TrimLower.Contains(TEXT("skm_farmor_cps_")) || TrimLower.Contains(TEXT("sm_weap_"))
		|| TrimLower.Contains(TEXT("sdn00")))
	{
		return DefaultPetPath;
	}
	if (Trimmed.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
	{
		const FString Found = ResolveFirstExistingPackageCached(FString::Printf(TEXT("PET:%s"), *TrimLower), { Trimmed });
		return Found.IsEmpty() ? FString(DefaultPetPath) : Found;
	}

	const FString Base = NormalizeAssetTokenBase(Trimmed);
	if (Base.IsEmpty())
	{
		return DefaultPetPath;
	}

	const FString BaseLower = Base.ToLower();
	if (BaseLower.StartsWith(TEXT("sdn")) || BaseLower.StartsWith(TEXT("skm_armor")) || BaseLower.StartsWith(TEXT("sm_weap")))
	{
		return DefaultPetPath;
	}
	FString PetDirStem = BaseLower;
	if (PetDirStem.StartsWith(TEXT("skm_pet_")))
	{
		PetDirStem.RightChopInline(8);
	}
	else if (PetDirStem.StartsWith(TEXT("skm_crow_")))
	{
		PetDirStem.RightChopInline(9);
	}

	TArray<FString> Candidates;
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s"), *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s/%s"), *Base, *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s/SkeletalMeshes/%s"), *Base, *Base));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s/%s/SkeletalMeshes/%s"), *Base, *Base, *Base));
	if (!PetDirStem.IsEmpty() && PetDirStem != BaseLower)
	{
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s/%s"), *PetDirStem, *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s/%s/SkeletalMeshes/%s"), *PetDirStem, *Base, *Base));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s/SkeletalMeshes/%s"), *PetDirStem, *Base));
	}
	if (!Base.StartsWith(TEXT("SM_"), ESearchCase::IgnoreCase) && !Base.StartsWith(TEXT("SKM_"), ESearchCase::IgnoreCase))
	{
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s/SKM_Pet_%s"), *BaseLower, *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/%s/SKM_Pet_%s/SkeletalMeshes/SKM_Pet_%s"), *BaseLower, *BaseLower, *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/SKM_Pet_%s"), *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/SKM_Pet_%s/SKM_Pet_%s"), *BaseLower, *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Pets/SKM_Pet_%s/SKM_Pet_%s/SkeletalMeshes/SKM_Pet_%s"), *BaseLower, *BaseLower, *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/CrowsRigged/SKM_Crow_%s/SKM_Crow_%s/SkeletalMeshes/SKM_Crow_%s"), *BaseLower, *BaseLower, *BaseLower));
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/CrowsRigged/SKM_CrowMxf_s_%s/SKM_CrowMxf_s_%s/SkeletalMeshes/SKM_CrowMxf_s_%s"), *BaseLower, *BaseLower, *BaseLower));
	}
	else if (Base.StartsWith(TEXT("SKM_Crow"), ESearchCase::IgnoreCase))
	{
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/CrowsRigged/%s/%s/SkeletalMeshes/%s"), *Base, *Base, *Base));
	}
	// Only check /Accessories/ for explicit pet/cat meshes (never arbitrary weapons/wings)
	if (BaseLower.Contains(TEXT("pet")) || BaseLower.Contains(TEXT("cat")) || BaseLower.Contains(TEXT("dog")) || BaseLower.Contains(TEXT("fox")))
	{
		Candidates.Add(FString::Printf(TEXT("/Game/RanChars/Accessories/%s"), *Base));
	}

	const FString Found = ResolveFirstExistingPackageCached(FString::Printf(TEXT("PET:%s"), *BaseLower), Candidates);
	return Found.IsEmpty() ? FString(DefaultPetPath) : Found;
}

FName FRanCharacterAppearance::ResolveAttachBoneName(const USkeletalMeshComponent* SkelMesh, const FString& RawBoneName)
{
	const FString Clean = RawBoneName.TrimStartAndEnd();
	if (!SkelMesh || Clean.IsEmpty())
	{
		return NAME_None;
	}

	auto CheckCandidate = [SkelMesh](const FName& Cand) -> bool
	{
		return Cand != NAME_None && (SkelMesh->DoesSocketExist(Cand) || SkelMesh->GetBoneIndex(Cand) != INDEX_NONE);
	};

	const FName Direct(*Clean);
	if (CheckCandidate(Direct))
	{
		return Direct;
	}

	FString Underscored = Clean;
	Underscored.ReplaceInline(TEXT(" "), TEXT("_"));
	const FName UnderName(*Underscored);
	if (CheckCandidate(UnderName))
	{
		return UnderName;
	}

	FString Spaced = Clean;
	Spaced.ReplaceInline(TEXT("_"), TEXT(" "));
	const FName SpaceName(*Spaced);
	if (CheckCandidate(SpaceName))
	{
		return SpaceName;
	}

	const FString TargetLower = Underscored.ToLower();
	const int32 NumBones = SkelMesh->GetNumBones();
	for (int32 i = 0; i < NumBones; ++i)
	{
		const FName BoneFName = SkelMesh->GetBoneName(i);
		FString BoneNorm = BoneFName.ToString();
		BoneNorm.ReplaceInline(TEXT(" "), TEXT("_"));
		if (BoneNorm.ToLower() == TargetLower)
		{
			return BoneFName;
		}
	}

	return NAME_None;
}

FString FRanCharacterAppearance::ResolveTransformSkinMeshPath(const FString& ChfFile, bool* bOutUsedFallback)
{
	return ResolveTransformSkinMeshPath(nullptr, ChfFile, bOutUsedFallback);
}

FString FRanCharacterAppearance::ResolveTransformSkinMeshPath(const URanNetBridgeSubsystem* Net, const FString& ChfFile, bool* bOutUsedFallback)
{
	(void)Net;
	if (bOutUsedFallback)
	{
		*bOutUsedFallback = false;
	}
	FString Stem = FPaths::GetBaseFilename(ChfFile.TrimStartAndEnd()).ToLower();
	if (Stem.IsEmpty())
	{
		return FString();
	}

	static FCriticalSection TransformMapLock;
	static bool bTransformMapLoaded = false;
	static TMap<FString, FString> ChfStemToRigPath;
	{
		FScopeLock Lock(&TransformMapLock);
		if (!bTransformMapLoaded)
		{
			bTransformMapLoaded = true;
			const FString CrowMapPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("RanData"), TEXT("CrowChfMap.tsv"));
			TArray<FString> Lines;
			if (FFileHelper::LoadFileToStringArray(Lines, *CrowMapPath))
			{
				for (const FString& RawLine : Lines)
				{
					FString Line = RawLine;
					Line.ReplaceInline(TEXT("\r"), TEXT(""));
					if (Line.TrimStartAndEnd().IsEmpty()) continue;
					TArray<FString> Cols;
					Line.ParseIntoArray(Cols, TEXT("\t"), false);
					if (Cols.Num() < 4) continue;
					FString ChfCol = FPaths::GetBaseFilename(Cols[1].TrimStartAndEnd()).ToLower();
					FString RigCol = Cols[3].TrimStartAndEnd();
					if (!ChfCol.IsEmpty() && !RigCol.IsEmpty() && RigCol.StartsWith(TEXT("/Game/")))
					{
						if (!RigCol.Contains(TEXT(".")))
						{
							const FString Leaf = FPackageName::GetLongPackageAssetName(RigCol);
							RigCol = RigCol + TEXT(".") + Leaf;
						}
						ChfStemToRigPath.FindOrAdd(ChfCol) = RigCol;
					}
				}
			}
		}
		if (const FString* Found = ChfStemToRigPath.Find(Stem))
		{
			const FString Pkg = Found->Contains(TEXT(".")) ? Found->Left(Found->Find(TEXT("."))) : *Found;
			if (FPackageName::DoesPackageExist(Pkg))
			{
				return *Found;
			}
		}
	}

	const FString HeroBoss = ResolveHeroBossRigMeshPath(Stem);
	if (!HeroBoss.IsEmpty())
	{
		return HeroBoss;
	}

	const FString PetPath = ResolvePetMeshPath(Stem);
	if (!PetPath.IsEmpty() && !PetPath.Contains(TEXT("SM_RanPet_Cat")))
	{
		return PetPath;
	}

	TArray<FString> Candidates;
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/CrowsRigged/SKM_Crow_%s/SKM_Crow_%s/SkeletalMeshes/SKM_Crow_%s"), *Stem, *Stem, *Stem));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/NpcRigged/SKM_Npc_%s/SKM_Npc_%s/SkeletalMeshes/SKM_Npc_%s"), *Stem, *Stem, *Stem));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/CrowsRigged/SKM_%s/SKM_%s/SkeletalMeshes/SKM_%s"), *Stem, *Stem, *Stem));
	Candidates.Add(FString::Printf(TEXT("/Game/RanChars/NpcRigged/SKM_%s/SKM_%s/SkeletalMeshes/SKM_%s"), *Stem, *Stem, *Stem));
	for (const FString& Pkg : Candidates)
	{
		if (FPackageName::DoesPackageExist(Pkg))
		{
			const FString Leaf = FPackageName::GetLongPackageAssetName(Pkg);
			return Pkg + TEXT(".") + Leaf;
		}
	}

	if (bOutUsedFallback)
	{
		*bOutUsedFallback = true;
	}
	return TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Mob/SKM_RanChar_Mob/SkeletalMeshes/SKM_RanChar_Mob.SKM_RanChar_Mob");
}
