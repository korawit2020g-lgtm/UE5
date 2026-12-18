#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "RanPhaseGTypes.h"
#include "RanNetBridgeSubsystem.generated.h"

class FSocket;
class UTexture2D;

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanGameServerInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString ServerIP;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ServicePort = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ServerGroup = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ServerNumber = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CurrentUsers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxUsers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bPK = true;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanCrowInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 GlobID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NativeMainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NativeSubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FVector RanPos = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NowHP = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NowMP = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPlayerVitals
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HP = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxHP = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MP = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxMP = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SP = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxSP = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CP = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxCP = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bSafeTime = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanDropItemInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 GlobID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NativeMainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NativeSubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TurnNum = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Grade = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FVector RanPos = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanDropMoneyInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 GlobID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 Amount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FVector RanPos = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanSkillInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Level = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanInvenItemInfo
{
	GENERATED_BODY()

	FRanInvenItemInfo()
	{
		OptType.Init(0, 4);
		OptValue.Init(0, 4);
	}

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PosX = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PosY = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TurnNum = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DisguiseMainID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DisguiseSubID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cDAMAGE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cDEFENSE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_FIRE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_ICE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_ELEC = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_POISON = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_SPIRIT = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> OptType;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> OptValue;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SetItemID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Color1 = 32767;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Color2 = 32767;

	int32 GetMaxGrade() const { return FMath::Max(cDAMAGE, cDEFENSE); }
	bool IsValid() const { return MainID >= 0 && SubID >= 0 && TurnNum > 0; }
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPutOnItemInfo
{
	GENERATED_BODY()

	FRanPutOnItemInfo()
	{
		OptType.Init(0, 4);
		OptValue.Init(0, 4);
	}

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SlotIndex = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TurnNum = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DisguiseMainID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DisguiseSubID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cDAMAGE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cDEFENSE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_FIRE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_ICE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_ELEC = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_POISON = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_SPIRIT = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> OptType;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> OptValue;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SetItemID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Color1 = 32767;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Color2 = 32767;

	int32 GetMaxGrade() const { return FMath::Max(cDAMAGE, cDEFENSE); }
	bool IsValid() const { return MainID >= 0 && SubID >= 0; }
	void Reset()
	{
		MainID = -1;
		SubID = -1;
		TurnNum = 1;
		DisguiseMainID = -1;
		DisguiseSubID = -1;
		cDAMAGE = 0;
		cDEFENSE = 0;
		cRESIST_FIRE = 0;
		cRESIST_ICE = 0;
		cRESIST_ELEC = 0;
		cRESIST_POISON = 0;
		cRESIST_SPIRIT = 0;
		OptType.Init(0, 4);
		OptValue.Init(0, 4);
		SetItemID = 0;
		Color1 = 32767;
		Color2 = 32767;
	}
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanRemotePlayerInfo
{
	GENERATED_BODY()

	FRanRemotePlayerInfo()
	{
		PutOnMainIDs.Init(-1, 20);
		PutOnSubIDs.Init(-1, 20);
		PutOnGrades.Init(0, 20);
		PutOnDisguiseMainIDs.Init(-1, 20);
		PutOnDisguiseSubIDs.Init(-1, 20);
	}

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 GaeaID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString PlayerName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Level = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FVector RanPos = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClassFlags = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 School = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HairIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 FaceIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HairColor = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> PutOnMainIDs;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> PutOnSubIDs;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> PutOnGrades;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> PutOnDisguiseMainIDs;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> PutOnDisguiseSubIDs;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Action = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ActState = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 AniSubType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bVehicle = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 VehicleType = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bUseArmSub = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bPrivateMarketOpen = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString MarketTitle;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString ClubName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClubMarkVer = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PartyID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ScaleRange = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HPNow = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HPMax = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MMR = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bRankName = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bRankMark = false;

	bool IsFemale() const
	{
		constexpr uint32 FemaleMask = (0x0004u | 0x0008u | 0x0020u | 0x0040u | 0x0080u | 0x0800u | 0x2000u | 0x8000u);
		return (static_cast<uint32>(ClassFlags) & FemaleMask) != 0;
	}

	int32 GetWeaponClassIdx() const
	{
		if (ClassFlags & (0x0001 | 0x0040)) return 0; // Brawler
		if (ClassFlags & (0x0002 | 0x0080 | 0x0010 | 0x0020 | 0x1000 | 0x2000)) return 1; // Swordsman / Extreme / Assassin
		if (ClassFlags & (0x0004 | 0x0100)) return 2; // Archer
		if (ClassFlags & (0x0008 | 0x0200 | 0x4000 | 0x8000)) return 3; // Shaman / Tricker
		if (ClassFlags & (0x0400 | 0x0800)) return 4; // Gunner
		return 1;
	}

	bool GetVisualPutOnItem(int32 Slot, int32& OutMainID, int32& OutSubID, int32& OutGrade) const
	{
		if (Slot < 0 || Slot >= 20) return false;
		const int32 DisM = PutOnDisguiseMainIDs.IsValidIndex(Slot) ? PutOnDisguiseMainIDs[Slot] : -1;
		const int32 DisS = PutOnDisguiseSubIDs.IsValidIndex(Slot) ? PutOnDisguiseSubIDs[Slot] : -1;
		const int32 NatM = PutOnMainIDs.IsValidIndex(Slot) ? PutOnMainIDs[Slot] : -1;
		const int32 NatS = PutOnSubIDs.IsValidIndex(Slot) ? PutOnSubIDs[Slot] : -1;
		OutGrade = PutOnGrades.IsValidIndex(Slot) ? PutOnGrades[Slot] : 0;
		if (DisM >= 0 && DisS >= 0)
		{
			OutMainID = DisM;
			OutSubID = DisS;
			return true;
		}
		if (NatM >= 0 && NatS >= 0)
		{
			OutMainID = NatM;
			OutSubID = NatS;
			return true;
		}
		OutMainID = -1;
		OutSubID = -1;
		return false;
	}
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanCharProfile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString CharName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Level = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClassFlags = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 School = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HairIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 FaceIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HairColor = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 Money = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Pow = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Str = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Spi = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Dex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 IntStat = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Sta = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 StatsPoint = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SkillPoint = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 AP = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DP = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 ExpNow = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 ExpMax = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CharID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Bright = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Living = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PA = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SA = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MA = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PKCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ContributionPoint = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ActivityPoint = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MMR = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bRankName = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bRankMark = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanLobbyCharInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CharID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString CharName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClassFlags = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 School = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HairIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 FaceIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HairColor = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Level = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HPNow = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HPMax = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> PutOnMainIDs;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> PutOnSubIDs;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPartyMemberInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 GaeaID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString MemberName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Level = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HP = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxHP = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MP = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxMP = 100;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClassFlags = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 School = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bConfront = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MapMainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MapSubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FVector RanPos = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanStorageItemInfo
{
	GENERATED_BODY()

	FRanStorageItemInfo()
	{
		OptType.Init(0, 4);
		OptValue.Init(0, 4);
	}

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Channel = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PosX = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PosY = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TurnNum = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DisguiseMainID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DisguiseSubID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cDAMAGE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cDEFENSE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_FIRE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_ICE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_ELEC = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_POISON = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_SPIRIT = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> OptType;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> OptValue;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SetItemID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Color1 = 32767;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Color2 = 32767;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPMarketItemInfo
{
	GENERATED_BODY()

	FRanPMarketItemInfo()
	{
		OptType.Init(0, 4);
		OptValue.Init(0, 4);
	}

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SellerGaeaID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SaleX = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SaleY = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 InvenPosX = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 InvenPosY = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TurnNum = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 Price = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bSold = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DisguiseMainID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DisguiseSubID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cDAMAGE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cDEFENSE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_FIRE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_ICE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_ELEC = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_POISON = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cRESIST_SPIRIT = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> OptType;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> OptValue;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SetItemID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Color1 = 32767;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Color2 = 32767;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanClubMemberInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CharID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Flags = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString MemberName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bOnline = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Channel = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MapMain = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MapSub = -1;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanClubAllianceEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString ClubName;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanClubInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString ClubName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString NickName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MasterID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString MasterName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Notice;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CDCert = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Rank = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MarkVer = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FString> MemberNames;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanTyrannyStateInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 State = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float RemainTimeSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float NextStartRemainTimeSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NextMapMainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NextMapSubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SchoolWinner = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bRegistered = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LastRegisterFeedback = -1;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanTyrannyPlayerRankEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Rank = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CharID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString CharName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 School = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClassFlags = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ScoreKill = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ScoreDeath = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ScoreDamage = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ScoreHeal = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ScoreResu = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TotalPoint = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 RewardPoint = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanWarClubRankEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Rank = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Kills = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Deaths = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Points = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString ClubName;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanWarPlayerRankEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Rank = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CharID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 School = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClassFlags = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Kills = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Deaths = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Points = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString CharName;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanMapRegistryEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString WldStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString BgmName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString MinimapTex;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float MapSizeX = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float MapStartX = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float MapSizeY = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float MapStartY = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float TexW = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float TexH = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float PosL = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float PosT = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float PosW = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float PosH = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bHasAxisInfo = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge|PhaseG")
	bool bBossMap = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge|PhaseG")
	bool bUseAutoPotion = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge|PhaseG")
	bool bUseAutoPilot = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanMapLightFixtureEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString WldStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bIsIndoor = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Source;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float UEX = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float UEY = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float UEZ = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float RangeUE = 1200.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float R = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float G = 0.76f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float B = 0.42f;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanQuickbarSkillSlot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = -1;

	bool IsValid() const { return MainID >= 0 && SubID >= 0; }
	void Reset() { MainID = -1; SubID = -1; }
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanQuickbarActionSlot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Act = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = -1;

	bool IsValid() const { return Act != 0 && MainID >= 0 && SubID >= 0; }
	void Reset() { Act = 0; MainID = -1; SubID = -1; }
};

UENUM(BlueprintType)
enum class ERanActionBindState : uint8
{
	Idle = 0,
	AwaitingPutOnHold = 1,
	AwaitingActionFBAndRelease = 2
};

UENUM(BlueprintType)
enum class ERanHoldActionMode : uint8
{
	None = 0,
	QuickbarBind = 1,
	NpcSell = 2,
	InvenGrind = 3,
	StorageDeposit = 4,
	StorageWithdraw = 5
};

UENUM(BlueprintType)
enum class ERanSkillCheckResult : uint8
{
	OK = 0,
	NoTarget = 1,
	OutOfRange = 2,
	WrongWeapon = 3,
	NotEnoughMP = 4,
	NotEnoughSP = 5,
	NotEnoughAmmo = 6,
	OnCooldown = 7,
	NeedSwapWeapon = 8,
	NotLearned = 9,
	NotEnoughHP = 10
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanCharDerivedStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SumPow = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SumStr = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SumSpi = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SumDex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SumSta = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DamageLow = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DamageHigh = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Defense = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HitRate = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 AvoidRate = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PA = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SA = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MA = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float AttackSpeed = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxHP = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxMP = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxSP = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanItemStatMeta
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ItemType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SuitType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Grade = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ReqClassFlags = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ReqLevel = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ReqPow = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ReqDex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ReqInt = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ReqStr = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ReqSpi = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ReqStm = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 AttackLow = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 AttackHigh = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Defense = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResistFire = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResistIce = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResistElec = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResistPoison = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResistSpirit = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 BuyPrice = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 SellPrice = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TurnNum = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxPile = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Weight = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 FlagsMask = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SkillBookMainID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SkillBookSubID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString BoxItems;

	/** v4.9.2: Authentic Juver2010 SSUIT::emAttack (GLITEM_ATT 0..15) and SSUIT::dwHAND (BOTHHAND=1, BIG=2, BROOM=4). */
	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 AttackType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HandFlags = 0;

	/** v4.9.3: Authentic Juver2010 SITEMBASIC::strFieldFile (e.g. nd_item.x, nd_cloth.x, nd_amulet.x, d_isc0001.x, drop_rare_*.egp). */
	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString FieldFile;

	/** v4.9.5: Authentic Juver2010 SSUIT::nHitRate, nAvoidRate, and sADDON[4] ("emTYPE:nVALUE,...") for 1:1 GLCHARLOGIC stats. */
	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HitRate = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 AvoidRate = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Addons;

	bool CanSell() const { return (FlagsMask & 0x01) != 0; }
	bool CanTrade() const { return (FlagsMask & 0x02) != 0; }
	bool CanDrop() const { return (FlagsMask & 0x04) != 0; }
	bool IsCostume() const { return (FlagsMask & 0x08) != 0; }
	bool IsGrindable() const { return (FlagsMask & 0x10) != 0; }
	bool IsBothHand() const { return (HandFlags & 0x01) != 0; }
	bool IsBigWeapon() const { return (HandFlags & 0x02) != 0; }
	bool IsBroomWeapon() const { return (HandFlags & 0x04) != 0; }
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanSkillMeta
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SkillClassIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 RoleType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Grade = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MaxLevel = 9;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ActionType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TargetType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TargetRange = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ApplyRange = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ImpactSide = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LearnReqLevel = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LearnReqSkillPoint = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LearnReqMainID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LearnReqSubID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LearnReqSkillLevel = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LearnReqPow = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LearnReqDex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LearnReqInt = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LearnReqStr = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LearnReqSpi = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LearnReqStm = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 UseSp = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 UseMp = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 UseHp = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float CooldownSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float DurationSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float BasicValLv0 = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float BasicValLvMax = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 IconMain = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 IconSub = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Desc;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge|PhaseG")
	int32 TransformSkinID = -1;

	/** v4.9.4: Optional trailing SkillMeta.tsv columns (indices 33..41). Default NeedWeapon = 25 (SKILLATT_NOCARE). */
	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NeedWeaponL = 25;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NeedWeaponR = 25;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> ReqArrow;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> ReqBullet;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> ReqCharm;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> UseMpLvl;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> UseSpLvl;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<int32> UseHpLvl;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<float> CooldownLvl;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bHiddenWeapon = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanQuestMeta
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 QuestID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString QuestFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Title;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Desc;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LimitTime = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LimitParty = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bRepeat = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bGiveUp = true;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 StartMapMain = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 StartMapSub = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 StartNpcMain = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 StartNpcSub = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 StepCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString StepTitles;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString StepObjectives;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 RewardExp = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 RewardMoney = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 RewardSkillPoints = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 RewardStats = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString RewardItems;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanNpcTalkAnswer
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 AnswerIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 GlobID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ActionType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ActionNo = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ActionParam1 = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ActionParam2 = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString BusFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString NeedItems;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString ResultItems;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString QuestStartIDs;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 QuestStepID = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString RandomPageIDs;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString AnswerText;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanNpcDialoguePage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString TalkFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 BasicFlagsMask = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DialogID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString TalkText;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FRanNpcTalkAnswer> Answers;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanCrowSaleItemEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SaleFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TabIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString TabName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PosX = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PosY = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TurnNum = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cDmg = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cDef = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cResF = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cResI = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cResE = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cResP = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 cResS = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 NpcSellValue = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 Price = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanNpcShopItemEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SaleFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ShopType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString CategoryName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TurnNum = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 Price = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ShopOption = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanExchangeRecipeEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SaleFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TradeID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResMain = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResSub = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResNum = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 Price = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString ReqItems;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanCrowSaleMeta
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CrowMain = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CrowSub = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString TalkFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FString> CrowSaleFiles;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString NpcShopFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString ExchangeFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FRanCrowSaleItemEntry> CrowSaleItems;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FRanNpcShopItemEntry> NpcShopItems;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FRanExchangeRecipeEntry> ExchangeRecipes;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge|PhaseG")
	FString CurrencyShopFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge|PhaseG")
	FString ContributionShopFile;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanCrowSpawnEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString WldStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CrowMain = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CrowSub = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CrowType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bIsBoss = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FVector RanPos = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float RegenSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Label;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanQuestProgressInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 QuestID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 EditVer = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Flags = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 AttemptCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bComplete = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bIsEndedList = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float LapsTime = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CurrentStep = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 StartTime = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 EndTime = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bTalk = true;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bQItem = true;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bMobKillAll = true;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NumMobKill = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bReachZone = true;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bLevel = true;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanFriendInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CharID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CharFlag = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString CharName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString PhoneNumber;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bOnline = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Channel = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanMapEffectPlacement
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString WldStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString EffectName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString EgpStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float RanX = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float RanY = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float RanZ = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float YawDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float Scale = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float Val1 = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float Val2 = 0.0f;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanMapPropPlacement
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString WldStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString PropAsset;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float RanX = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float RanY = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float RanZ = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float PitchDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float YawDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float RollDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ScaleX = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ScaleY = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ScaleZ = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bIsMasked = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanEffectEgpLayer
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString EgpStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LayerIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TypeID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString TypeName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString TextureStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 BlendMode = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ColorR = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ColorG = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ColorB = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ColorA = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float SizeStart = 10.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float SizeEnd = 10.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float Rate = 10.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float LifeTime = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float LocalX = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float LocalY = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float LocalZ = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SfxStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Flags = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanRankEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 RankIndex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MinMMR = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString RankName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString BadgeFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString AssetPath;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString AltAssetPath;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanInspectCharInfo
{
	GENERATED_BODY()

	FRanInspectCharInfo()
	{
		PutOnItems.SetNum(20);
		for (int32 i = 0; i < 20; ++i)
		{
			PutOnItems[i].SlotIndex = i;
			PutOnItems[i].Reset();
		}
	}

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 CharID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 GaeaID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString CharName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ClassFlags = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 School = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HairIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HairColor = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 FaceIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Level = 1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Reborn = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString ClubName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DamageLow = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DamageHigh = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 HP = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MP = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SP = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FRanPutOnItemInfo> PutOnItems;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Pow = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Str = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Spi = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Dex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 IntStat = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Sta = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PA = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SA = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MA = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResistFire = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResistIce = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResistElec = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResistPoison = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ResistSpirit = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Def = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Hit = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Avoid = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bUseArmSub = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bPrivate = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Badge;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ScaleRange = 1.0f;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanChargedItemInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DwID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString PurKey;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanGateRegistryEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MapMain = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MapSub = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 GateID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FVector RanPos = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DestMain = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 DestSub = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Label;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanSkillEffectSlot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 EffectTime = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 EffectPos = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString DefaultStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString RawSpec;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FString> ElementStems;

	FString GetStemForElement(int32 ElemIdx = 0) const
	{
		if (ElementStems.IsValidIndex(ElemIdx) && !ElementStems[ElemIdx].IsEmpty())
		{
			return ElementStems[ElemIdx];
		}
		return DefaultStem;
	}

	bool HasAnyStem() const
	{
		if (!DefaultStem.IsEmpty()) return true;
		for (const FString& Stem : ElementStems)
		{
			if (!Stem.IsEmpty()) return true;
		}
		return false;
	}
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanSkillEffectsEntry
{
	GENERATED_BODY()

	FRanSkillEffectsEntry()
	{
		SelfZones.SetNum(3);
		TargZones.SetNum(3);
		TargBodies.SetNum(2);
	}

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 AnimMain = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 AnimSub = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float Delay4Damage = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TargTime = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TargPosA = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TargPosB = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bTargOne = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString TargEgp;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FRanSkillEffectSlot TargSlot;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FRanSkillEffectSlot> SelfZones;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FRanSkillEffectSlot> TargZones;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FRanSkillEffectSlot SelfBodySlot;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SelfBodyEgp;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FRanSkillEffectSlot> TargBodies;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FRanSkillEffectSlot HoldoutSlot;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString HoldoutEgp;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanEffectCharLayer
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString FileName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bIsArray = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PieceType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LayerIdx = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 EffTypeID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString EffTypeName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString EgpRef;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString TextureStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FLinearColor Color = FLinearColor::White;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ColorR = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ColorG = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ColorB = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float ColorA = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float Intensity = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Flags = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanAnimStrikeEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Piece = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Effect = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Frame = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanAnimSoundEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString WavStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Frame = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bLoop = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanAnimCfgEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString CfgStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SkeletonStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Flag = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 UnitTime = 160;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 STime = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ETime = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FRanAnimStrikeEvent> StrikeEvents;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FRanAnimSoundEvent> SoundEvents;

	float FrameToSeconds(int32 FrameTick, float ActualSeqLength = 0.0f, float PlayRate = 1.0f) const
	{
		const float SafeRate = FMath::Max(0.1f, PlayRate);
		if (ETime > STime && ActualSeqLength > 0.0f)
		{
			const float NormT = FMath::Clamp(static_cast<float>(FrameTick - STime) / static_cast<float>(ETime - STime), 0.0f, 1.0f);
			return NormT * (ActualSeqLength / SafeRate);
		}
		return FMath::Max(0.0f, static_cast<float>(FrameTick - STime) / FMath::Max(1.0f, static_cast<float>(UnitTime) * 30.0f)) / SafeRate;
	}
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanExpTableRow
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Level = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 ExpMax = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 ExpMax2nd = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 ExpPcBase = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanSetOptionStage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PieceCount = 2;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 VarType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString VarName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float DisplayValue = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bIsPercent = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanSetOptionEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SetID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SetName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PartsMask = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FString> PartsLabels;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FRanSetOptionStage> Stages;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString GenSources;

	int32 GetTotalPartsCount() const
	{
		int32 Count = 0;
		for (int32 i = 0; i < 13; ++i)
		{
			if ((PartsMask & (1 << i)) != 0)
			{
				++Count;
			}
		}
		return (Count > 0) ? Count : PartsLabels.Num();
	}
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanTransportStop
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Kind;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SourceFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 LinkID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TaxiMapIdx = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 TaxiStopIdx = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MapMain = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MapSub = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PosX = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 PosY = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NpcMain = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 NpcSub = -1;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 BasicCharge = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int64 Charge = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Prob = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString MapName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString StopName;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanMapAmbientSoundDef
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString WldStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SoundName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString WavStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float MinRange = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float MaxRange = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float Volume = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float LoopTime = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	bool bLoop = false;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FVector RanPos = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanAnimClipDef
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SkeletonStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 MainType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SubType = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString CfgStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString UEAssetPath;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float DurationSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Flag = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanAttBoneDef
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Key;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Type;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SourceFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString SkeletonStem;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString AttachBone;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString MaskFile;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString PieceFiles;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	float Scale = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FVector Offset = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FRotator Rot = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString AssetPath;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanStatusChanged, const FString&, StatusMessage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanVersionVerified, int32, ServerPatchVer, int32, ServerGameVer);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanServerListReceived, const TArray<FRanGameServerInfo>&, Servers);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanLoginResult, bool, bSuccess, int32, ResultCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanCharacterIdsReceived, const TArray<int32>&, CharacterIds);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanJoinedWorld, int32, GaeaID, int32, MapMainID, int32, MapSubID, FVector, RanWorldPos);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanCrowSpawned, const FRanCrowInfo&, CrowInfo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanCrowMoved, int32, GlobID, FVector, CurPos, FVector, TarPos);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanPlayerSpawned, const FString&, PlayerName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanRemotePlayerSpawned, const FRanRemotePlayerInfo&, PlayerInfo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanPlayerMoved, int32, GaeaID, FVector, CurPos, FVector, TarPos);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanChatReceived, int32, ChatType, const FString&, SenderName, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanDamageReceived, int32, TargetCrowType, int32, TargetID, int32, Damage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanDamageFlagReceived, int32, TargetCrowType, int32, TargetID, int32, Damage, int32, DamageFlag);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanItemPickedUp, int32, ItemMainID, int32, ItemSubID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanVitalsUpdated, const FRanPlayerVitals&, Vitals);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanExpUpdated, int64, NowExp);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanMoneyUpdated, int64, TotalMoney, int64, DeltaPickup);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanRemotePlayerHPUpdated, int32, GaeaID, int32, NowHP, int32, MaxHP);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanCrowDamaged, int32, CrowGlobID, int32, Damage, int32, RemainingHP, int32, DamageFlag);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanAttackAvoided, int32, TargetCrowType, int32, TargetID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanDropItemSpawned, const FRanDropItemInfo&, ItemInfo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanDropMoneySpawned, const FRanDropMoneyInfo&, MoneyInfo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanEntityRemoved, int32, CrowType, int32, EntityID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanSkillsReceived, const TArray<FRanSkillInfo>&, Skills);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanInvenItemReceived, const FRanInvenItemInfo&, ItemInfo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanDrugCountUpdated, int32, PosX, int32, PosY, int32, TurnNum);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FOnRanSkillBroadcast, int32, CasterCrowType, int32, CasterID, int32, SkillMainID, int32, SkillSubID, FVector, TargetRanPos);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanSkillFeedback, int32, FeedbackCode, const FString&, TargetName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanMapChanged, int32, NewMapMainID, int32, NewMapSubID, FVector, NewRanWorldPos, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanCharProfileReceived, const FRanCharProfile&, Profile);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanPutOnItemReceived, int32, SlotIndex, int32, MainID, int32, SubID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanStatUpFeedback, int32, StatType, int32, RemainingStatPoints);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanSkillUpFeedback, int32, SkillMainID, int32, SkillSubID, int32, NewLevel, int32, ResultCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanPartyInviteReceived, int32, PartyID, int32, MasterID, const FString&, InviterName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanPartyFeedback, int32, AnswerCode, const FString&, TargetName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanTradeInviteReceived, int32, RequesterGaeaID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanClubFeedback, int32, MsgType, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanCharActionFeedback, bool, bSuccess, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanCrowAttacked, int32, CrowGlobID, int32, TargetCrowType, int32, TargetID, int32, AttackType);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanLobbyCharInfoReceived, const FRanLobbyCharInfo&, LobbyChar);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanPartyMemberUpdated, const FRanPartyMemberInfo&, Member);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanPartyMemberRemoved, int32, MemberGaeaID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRanPartyDissolved);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanStorageItemReceived, const FRanStorageItemInfo&, StorageItem);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanStorageMoneyUpdated, int64, StorageGold);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanPMarketStateChanged, int32, SellerGaeaID, bool, bOpen, const FString&, StallTitle);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanPMarketItemReceived, const FRanPMarketItemInfo&, MarketItem);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanTradeStateUpdated, int32, EventType, int64, Value, int32, Param1, int32, Param2);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanTradeItemRegist, int32, OwnerGaeaID, bool, bIsMine, const FRanInvenItemInfo&, TradeItem);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanClubInfoReceived, const FRanClubInfo&, ClubInfo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanRemotePutOnUpdated, int32, GaeaID, int32, SlotIndex, int32, ReleaseSlot);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanRemotePutOnReleased, int32, GaeaID, int32, SlotIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanRemotePutOnChanged, int32, GaeaID, bool, bUseArmSub);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanRemotePlayerAttacked, int32, AttackerGaeaID, int32, TargetCrowType, int32, TargetID, int32, AniSel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanRemoteVehicleChanged, int32, GaeaID, bool, bActive);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanQuickbarSynced, int32, ActiveSkillSlot, const TArray<FRanQuickbarSkillSlot>&, SkillQuickSlots, const TArray<FRanQuickbarActionSlot>&, ActionQuickSlots);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRanQuickbarReset);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanSkillQuickUpdated, int32, Slot, int32, MainID, int32, SubID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanActionQuickUpdated, int32, Slot, int32, Act, int32, MainID, int32, SubID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanInvenItemRemoved, int32, PosX, int32, PosY);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanHoldItemChanged, bool, bHolding, int32, MainID, int32, SubID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanPutOnItemReleased, int32, SlotIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanQuickbarNotice, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanPutOnItemInfoUpdated, int32, SlotIndex, const FRanPutOnItemInfo&, ItemInfo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FOnRanGrindingResult, bool, bSucceeded, bool, bReset, bool, bTerminate, int32, AntiDisappear, int32, GrindFB);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanNpcSellResult, bool, bSuccess, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanNpcShopPurchaseResult, bool, bSuccess, int32, FeedbackCode, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanNpcExchangeResult, bool, bSuccess, int32, FeedbackCode, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FOnRanLearnSkillFeedback, int32, SkillMainID, int32, SkillSubID, int32, ItemMainID, int32, ItemSubID, int32, CheckCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanQuestProgressUpdated, const FRanQuestProgressInfo&, QuestInfo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRanQuestListUpdated);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanQuestCompleteFeedback, int32, QuestID, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanQuestActionFeedback, int32, MsgType, int32, QuestID, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanFriendListUpdated, const TArray<FRanFriendInfo>&, Friends);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanChargedItemListUpdated, const TArray<FRanChargedItemInfo>&, Items);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanChargedItemGetFeedback, int32, FeedbackCode, int32, ItemMainID, int32, ItemSubID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanStorageListUpdated, int32, Channel, const TArray<FRanStorageItemInfo>&, Items);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanStorageItemRemoved, int32, Channel, int32, PosX, int32, PosY);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanStorageOpenFeedback, int32, FeedbackCode, int32, PosX, int32, PosY);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanTradeAnswerFeedback, int32, TargetGaeaID, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanTradeItemRemoved, int32, OwnerGaeaID, int32, TradePosX, int32, TradePosY);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanPMarketFeedback, int32, MsgType, int32, FeedbackCode, const FString&, Info);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FOnRanPMarketItemUpdated, int32, SellerGaeaID, int32, SaleX, int32, SaleY, int32, RemainNum, bool, bSold);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanPartyOptionsUpdated, int32, PartyID, int32, GetItemRule, int32, GetMoneyRule, bool, bPrivateParty);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanPartyMasterChanged, int32, PartyID, int32, NewMasterID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanClubInviteReceived, int32, MasterGaeaID, const FString&, ClubName, const FString&, MasterName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanClubMembersUpdated, const TArray<FRanClubMemberInfo>&, Members);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanClubNoticeUpdated, int32, FeedbackCode, const FString&, Notice);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanClubMarkReceived, int32, ClubID, int32, MarkVer, const TArray<uint8>&, MarkPixelsBGRA);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanRemoteClubUpdated, int32, GaeaID, int32, ClubID, int32, MarkVer, const FString&, NickName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanLocalVehicleChanged, bool, bActive, int32, VehicleType, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FOnRanPetStateChanged, bool, bActive, int32, PetGUID, int32, PetID, int32, PetType, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanPetRightOfItem, int32, FeedbackCode, bool, bIsSkillB);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanTyrannyStateChanged, const FRanTyrannyStateInfo&, StateInfo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanTyrannyRegisterFeedback, int32, MsgType, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanTyrannyTowerUpdated, int32, TowerIndex, int32, OwnerSchool, int32, OwnerClubID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRanTyrannyRankingUpdated);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRanClubWarRankingUpdated);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanConfrontInviteReceived, int32, EmType, int32, RequesterGaeaID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanConfrontStateChanged, int32, State, int32, PartnerOrEndCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanBusFeedback, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanTaxiFeedback, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanInspectCharInfoReceived, int32, FeedbackCode, const FRanInspectCharInfo&, CharInfo);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanFriendAddLure, const FString&, RequesterName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanFriendAddResult, int32, FeedbackCode, const FString&, TargetName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanHoldItemUpdated, bool, bHasHold, const FRanInvenItemInfo&, HoldItem);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanArmSubChanged, bool, bUseArmSub);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanBoxOpenResult, bool, bIsRandomBox, int32, FeedbackCode, int32, SelectedIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanDisguiseResult, bool, bIsCleanser, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanResetSkillStatsResult, int32, FeedbackCode, int32, ItemNum, int32, StatsPoint);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanPetGiveFoodResult, int32, FeedbackCode, int32, PetID, int32, NewFullness);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanVehicleGiveBatteryResult, int32, FeedbackCode, int32, VehicleID, int32, NewBatteryFullness);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanSocialFeedback, const FString&, Domain, int32, FeedbackCode, const FString&, TargetName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRanClubAuthorityAsk);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanClubAuthorityChanged, int32, FeedbackCode, int32, NewMasterCharID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanClubMemberNickUpdated, int32, FeedbackCode, const FString&, NickName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanClubAllianceAsk, int32, ChiefCharID, const FString&, ChiefName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanClubAlliancesUpdated, const TArray<FRanClubAllianceEntry>&, Alliances);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanClubStorageMoneyUpdated, int64, ClubStorageGold);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanClubStorageListUpdated, int32, Channel, const TArray<FRanStorageItemInfo>&, Items);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanClubStorageItemReceived, const FRanStorageItemInfo&, ClubStorageItem);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanClubStorageItemRemoved, int32, Channel, int32, PosX, int32, PosY);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRanClubStorageReset);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanClubSubMasterFeedback, int32, FeedbackCode, int32, MemberCharID, int32, Flags);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanClubSubMasterUpdated, int32, MemberCharID, int32, Flags, int32, CDCertifior);

// Phase G Dynamic Delegates
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanPhaseGStateUpdated, const FString&, Domain);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanPKComboNotice, int32, ComboType, int32, ComboCountType, int32, ComboCount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnRanEnchantNotice, const FString&, CharName, int32, ItemMainID, int32, ItemSubID, int32, Grade);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanComboWhoreNotice, const FString&, CharName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanTransformSkinChanged, int32, GaeaID, bool, bIsLocalPlayer, int32, SkinID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanBossDetailUpdated, const FRanBossDetailState&, BossDetail);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanAutoPilotStateUpdated, const FRanAutoPilotState&, AutoPilotState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanAutoPotionUpdated, const FRanAutoPotionState&, AutoPotionState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanLiveShopUpdated, const FRanLiveShopState&, LiveShopState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanPersonalLockUpdated, int32, SlotIndex, bool, bLocked, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanPbgUpdated, const FRanPbgState&, PbgState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanWoeUpdated, const FRanWoeState&, WoeState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanPartyFinderUpdated, int32, FeedbackCode, const TArray<FRanPartyFinderEntry>&, Results);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRanShopSearchUpdated, int32, TotalCount, const TArray<FRanShopSearchResultEntry>&, Results);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanPandoraUpdated, const FRanPandoraBoxState&, PandoraState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanCodexUpdated, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanActivityUpdated, int32, ActivityPoint);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanBattlePassUpdated, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRanDailyLoginUpdated, int32, FeedbackCode);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnRanPhaseGFeedbackNotice, const FString&, Domain, int32, FeedbackCode, const FString&, Message);

/**
 * Native TCP + minTea + LZO1X client bridge for Juver2010 RAN Online Server protocol (NET_MSG_BASE = 1101).
 * Supports LoginServer -> AgentServer -> FieldServer GameJoin, REQ_READY, GOTO Movement, and Entity Sync.
 */
UCLASS(BlueprintType)
class RANNETBRIDGE_API URanNetBridgeSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool ConnectLoginServer(const FString& Ip = TEXT("140.99.98.179"), int32 Port = 7001, int32 PatchVer = 83, int32 GameVer = 1051);

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetSyncedPatchVer() const { return SyncedPatchVer; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetSyncedGameVer() const { return SyncedGameVer; }

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool ConnectAgentAndLogin(const FString& AgentIp, int32 AgentPort, const FString& UserId, const FString& Password, int32 Channel = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool RequestServerList();

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool RequestCharacterList();

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool JoinGameWithCharacter(int32 CharacterId);

	/** Create a new character via NET_MSG_CHA_NEW (2252). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendCreateCharacter(int32 ClassIdx, int32 SchoolIdx, int32 SexIdx, int32 HairIdx, int32 FaceIdx, const FString& CharName, int32 HairColor = 0);

	/** Delete an existing character via NET_MSG_CHA_DEL (2261). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendDeleteCharacter(int32 CharacterId, const FString& Pass2);

	/** Send NET_MSG_GCTRL_REQ_READY to FieldServer after CHAR_JOIN so nearby entities stream in. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendFieldReady();

	/** Send NET_MSG_GCTRL_GOTO movement command to FieldServer in RAN coordinates (X, Y=Up, Z). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendMoveTo(FVector TargetRanPos, int32 ActState = 0);

	/** Send Normal Chat message (NET_MSG_CHAT) to AgentServer. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendNormalChat(const FString& CharName, const FString& Message);

	/** Send real Juver2010 Grinding request (NET_MSG_GCTRL_INVEN_GRINDING = 3502). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendGrindingRequest(int32 InvenPosX, int32 InvenPosY);

	/** Send real Juver2010 Vehicle mount/dismount (NET_MSG_GCTRL_ACTIVE_VEHICLE = 4421). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendActiveVehicle(bool bActive);

	/** Send real Juver2010 Quest Start/Complete (3647 / 3675). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendQuestAction(int32 QuestID, bool bComplete, int32 NpcGlobID = 0, int32 TalkID = 0);

	/** Step 7: Quest [T] protocol actions (3647 / 3662 / 3652 / 3675). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendQuestStart(int32 NpcGlobID, int32 TalkID, int32 QuestID);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendQuestNpcTalk(int32 NpcGlobID, int32 TalkID, int32 QuestID);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendQuestAbandon(int32 QuestID);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendQuestComplete(int32 QuestID);

	/** Send real Juver2010 Tyranny War Register (NET_MSG_GCTRL_TYRANNY_C2A_REGISTER_REQ = 4639). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTyrannyRegister(int32 CharID, int32 Level, bool bRegister = true);

	/** Send basic attack packet (NET_MSG_GCTRL_ATTACK) to FieldServer. TargetCrowType: 0=PC, 1=NPC, 2=MOB. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendAttack(int32 TargetCrowType, int32 TargetID);

	/** Send pickup packet (NET_MSG_GCTRL_REQ_FIELD_TO_INVEN) to FieldServer. CrowType: 3=ITEM, 4=MONEY. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPickupField(int32 CrowType, int32 GlobID, bool bPet = false);

	/** Send skill cast packet (NET_MSG_GCTRL_REQ_SKILL) to FieldServer. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendUseSkill(int32 SkillMainID, int32 SkillSubID, int32 TargetCrowType, int32 TargetID, FVector TargetRanPos, const FString& SkillHash = TEXT(""));

	/** v4.9.4: Send multi-target skill cast packet (GLMSG::SNETPC_REQ_SKILL, 270B body, up to 24 main/sub STARIDs + TAR_SELF support). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendUseSkillTargets(int32 SkillMainID, int32 SkillSubID, const TArray<FIntPoint>& MainTargets, const TArray<FIntPoint>& SubTargets, FVector MainTargetRanPos, FVector SubTargetRanPos, float AttVelo = 1.0f, float AttVeloItem = 1.0f, const FString& SkillHash = TEXT(""));

	/** v4.9.4: GLCharacter::CHECHSKILL 1:1 PC validation + per-level resource/cooldown helpers. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	ERanSkillCheckResult ValidateSkillUse(int32 SkillMainID, int32 SkillSubID, int32 TargetCrowType = -1, int32 TargetID = -1, float TargetDistanceRan = 0.0f, int32 SkillLevelOverride = -1, bool bIgnoreCooldownCheck = false) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetSkillUseMp(int32 MainID, int32 SubID, int32 SkillLevel) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetSkillUseSp(int32 MainID, int32 SubID, int32 SkillLevel) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetSkillUseHp(int32 MainID, int32 SubID, int32 SkillLevel) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	float GetSkillCooldownSec(int32 MainID, int32 SubID, int32 SkillLevel) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	float GetSkillCooldownRemainingSec(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	void RecordSkillCooldown(int32 MainID, int32 SubID, float CooldownSec);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	void ClearSkillCooldown(int32 MainID, int32 SubID);

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanSkillInfo> GetCachedLearnedSkills() const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetLearnedSkillLevel(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FRanPlayerVitals GetCachedVitals() const { return CachedVitals; }

	/** v4.9.4: GLCHARLOGIC_CLIENT::SUM_ADDITION / UPDATE_DATA 1:1 PC derived character stats. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FRanCharDerivedStats ComputeDerivedCharStats(const FRanCharProfile& Profile, const TArray<FRanPutOnItemInfo>& PutOnItems, bool bArmSub, const TArray<FRanSkillInfo>& LearnedSkills, const TArray<FRanActiveSkillFactSlot>& ActiveBuffs) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FRanCharDerivedStats GetLocalDerivedCharStats() const;

	/** Send inventory potion/consumable use packet (NET_MSG_GCTRL_REQ_INVENDRUG) to FieldServer. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendUsePotion(int32 PosX, int32 PosY);

	/** Step 6: Skill & Action Quickbar server sync APIs (3431..3438, 3304, 3309, 3406, 4480). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendSkillQuickActive(int32 Slot);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendSkillQuickSet(int32 Slot, int32 MainID, int32 SubID);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendSkillQuickReset(int32 Slot);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendActionQuickBindFromInven(int32 Slot, int32 InvenPosX, int32 InvenPosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendActionQuickSwap(int32 SrcSlot, int32 DstSlot, int32 SrcInvenPosX = -1, int32 SrcInvenPosY = -1, int32 DstInvenPosX = -1, int32 DstInvenPosY = -1);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendActionQuickReset(int32 Slot);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendHoldToInven(int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendUseRecall(int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendUseTeleport(int32 PosX, int32 PosY);

	/** Step 10B: Take Bus Station via NPC (NET_MSG_GCTRL_REQ_BUS = 3409 -> FieldServer, requires ItemType == 8 ticket). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendBusRequest(int32 NpcGlobID, int32 StationID);

	/** Phase E (v4.7.0): Take Taxi Station via Taxi Card (NET_MSG_GCTRL_REQ_TAXI = 4549 -> AgentServer, requires ItemType == 54 card). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTaxiRequest(int32 PosX, int32 PosY, int32 SelectMapIdx, int32 SelectStopIdx, FVector RanPos = FVector::ZeroVector);

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	static FString GetTaxiFeedbackMessage(int32 FeedbackCode);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	void CheckActionBindTimeout();

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsQuickbarSyncedFromServer() const { return bQuickbarSyncedFromServer; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetCachedSkillQuickActive() const { return CachedSkillQuickActive; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanQuickbarSkillSlot> GetCachedSkillQuick() const { return CachedSkillQuick; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanQuickbarActionSlot> GetCachedActionQuick() const { return CachedActionQuick; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetLastCharJoinPacketSize() const { return LastCharJoinPacketSize; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetLastCharJoinNumInven() const { return LastCharJoinNumInven; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetLastCharJoinNumSkill() const { return LastCharJoinNumSkill; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool HasHoldItem() const { return bHasHoldItem; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetHoldMainID() const { return HoldMainID; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetHoldSubID() const { return HoldSubID; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetHoldTurnNum() const { return HoldTurnNum; }

	const FRanInvenItemInfo& GetCachedHoldItem() const { return CachedHoldItem; }

	const FRanInvenItemInfo& GetLastTradeRegistItem() const { return LastTradeRegistItem; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsLastTradeRegistMine() const { return bLastTradeRegistMine; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsDisguiseItem(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsStorageChannelUnlocked(int32 Channel) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsUseArmSub() const { return bUseArmSub; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	ERanActionBindState GetActionBindState() const { return ActionBindState; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	ERanHoldActionMode GetHoldActionMode() const { return HoldActionMode; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsHoldActionBusy() const { return HoldActionMode != ERanHoldActionMode::None || ActionBindState != ERanActionBindState::Idle || PendingSwap.bActive; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsActionBindBusy() const { return IsHoldActionBusy(); }

	bool FindCachedInventoryItemByID(int32 MainID, int32 SubID, FRanInvenItemInfo& OutItem) const;
	bool FindCachedInventoryItemAtPos(int32 PosX, int32 PosY, FRanInvenItemInfo& OutItem) const;
	bool GetItemAtGridCell(const TArray<FRanInvenItemInfo>& Items, int32 CellX, int32 CellY, FRanInvenItemInfo& OutItem) const;
	bool FindFirstFreeInventorySlot(int32& OutPosX, int32& OutPosY, int32 NeedW = 1, int32 NeedH = 1) const;
	int32 GetCachedInventoryCountByID(int32 MainID, int32 SubID) const;
	TArray<FRanInvenItemInfo> GetCachedInventoryItems() const;

	/** Phase B (v4.4.0) M1B: Direct Hold / Slot / Storage / Consumable protocol senders (FieldSocket). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendInvenToHold(int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendInvenExHold(int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendSlotToHold(int32 SlotIdx);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendSlotExHold(int32 SlotIdx);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendHoldToSlot(int32 SlotIdx);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendHoldToField(const FVector& RanPos);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendSlotChange();

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageToHold(int32 Channel, int32 PosX, int32 PosY, int32 NpcGlobID = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageExHold(int32 Channel, int32 PosX, int32 PosY, int32 NpcGlobID = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendHoldToStorage(int32 Channel, int32 PosX, int32 PosY, int32 NpcGlobID = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendBoxOpen(int32 PosX, int32 PosY, int32 Level = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendRandomBoxOpen(int32 PosX, int32 PosY, int32 Level = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendInvenDisguise(int32 TargetPosX, int32 TargetPosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendInvenCleanser(int32 TargetPosX, int32 TargetPosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendResetSkillStats(int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPetGiveFood(int32 PetCardPosX, int32 PetCardPosY, int32 PetType);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendVehicleGiveBattery(int32 VehiclePosX, int32 VehiclePosY);

	/** Step 7: Equipped PutOn items (0..19) decoded from full 80B SITEMCUSTOM (2485 / 3206 / 3204). */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanPutOnItemInfo> GetEquippedPutOnItems() const { return EquippedPutOnItems; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetEquippedPutOnItem(int32 SlotIndex, FRanPutOnItemInfo& OutItem) const;

	/** Step 7: Unified SLOT_HOLD = 20 transactions for NPC Sell (3304->3352) & Grinding (3304->3502->3503). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendSellItemToNpcViaHold(int32 CrowGlobID, int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendSellItemToNpcWithIdViaHold(int32 NpcMainID, int32 NpcSubID, int32 CrowGlobID, int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendGrindItemViaHold(int32 StonePosX, int32 StonePosY, int32 TargetPosX, int32 TargetPosY);

	/** Step 7: Special NPC Shop (4607), Item Exchange (4673), Inventory Split (3314), Skillbook Learn (3402). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendNpcShopPurchaseMoney(int32 CrowMainID, int32 CrowSubID, int32 ItemMainID, int32 ItemSubID, int32 ShopType = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendNpcItemExchangeTrade(int32 CrowMainID, int32 CrowSubID, int32 TradeID);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendInvenSplit(int32 PosX, int32 PosY, int32 SplitCount);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendLearnSkill(int32 PosX, int32 PosY);

	/** Step 7: Quest [T] state queries. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanQuestProgressInfo> GetActiveQuests() const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanQuestProgressInfo> GetCompletedQuests() const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool FindActiveQuest(int32 QuestID, FRanQuestProgressInfo& OutQuest) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetLastCharJoinNumQuestProc() const { return LastCharJoinNumQuestProc; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetLastCharJoinNumQuestEnd() const { return LastCharJoinNumQuestEnd; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetLastCharJoinNumChargeItem() const { return LastCharJoinNumChargeItem; }

	/** Step 7: Friends (3051/3058/3059) & Item Bank (3580..3584, 2448). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendReqFriendList();

	/** Phase A (v4.3.0): Friend Add request (3052 -> AgentServer Socket) & Answer (3054 -> AgentServer Socket). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendFriendAdd(const FString& TargetCharName);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendFriendAddAnswer(const FString& RequesterName, bool bAccept);

	/** Phase B (v4.4.0) M1B: Friend Delete (3056) & Block (3060) -> AgentServer Socket. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendFriendDel(const FString& CharName);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendFriendBlock(const FString& CharName, bool bBlock);

	/** Phase A (v4.3.0): Inspect remote player equipment & stats (4971 -> AgentServer Socket). */
	bool SendInspectCharacter(uint32 TargetGaeaID);

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanFriendInfo> GetFriendList() const { return FriendList; }

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendGetChargedItemFromDB();

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendGetChargedItemFromDBWithInfo(int32 CharID, const FString& UserID);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendChargedItemGet(int32 DwID, const FString& PurKey);

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanChargedItemInfo> GetChargedItemList() const { return ChargedItems; }

	/** Send gate warp request (NET_MSG_GCTRL_REQ_GATEOUT_REQ) to FieldServer. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendGateOut(int32 GateID, int32 ToIndex = 0);

	/** Send Stat Upgrade request (NET_MSG_GCTRL_REQ_STATSUP). StatType: 0=POW, 1=STR, 2=SPI, 3=DEX, 4=INT, 5=STA. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStatUp(int32 StatType);

	/** Send Skill Upgrade request (NET_MSG_GCTRL_REQ_SKILLUP). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendSkillUp(int32 SkillMainID, int32 SkillSubID);

	/** Equip item from Inventory (PosX, PosY) to equipment slot (NET_MSG_GCTRL_REQ_INVEN_TO_SLOT). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendEquipInvenToSlot(int32 PosX, int32 PosY, int32 TargetSlot);

	/** Unequip item from equipment slot (NET_MSG_GCTRL_REQ_SLOT_TO_HOLD). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendUnequipSlot(int32 SlotIndex);

	/** Buy item from NPC shop (NET_MSG_GCTRL_REQ_BUY_FROM_NPC). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendBuyFromNpc(int32 NpcMainID, int32 NpcSubID, int32 NpcGlobID, int32 Channel, int32 PosX, int32 PosY, int32 BuyNum = 1);

	/** Sell held/selected item to NPC (NET_MSG_GCTRL_REQ_SALE_TO_NPC). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendSellToNpc(int32 NpcMainID, int32 NpcSubID, int32 NpcGlobID);

	/** Invite remote player to Party (NET_MSG_GCTRL_PARTY_LURE -> AgentServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPartyInvite(int32 TargetGaeaID);

	/** Answer incoming Party invite (NET_MSG_GCTRL_PARTY_LURE_TAR_ANS -> AgentServer). AnswerCode: 0=OK, 1=REFUSE. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPartyAnswer(int32 AnswerCode, int32 PartyID, int32 MasterID);

	/** Leave or kick from Party (NET_MSG_GCTRL_PARTY_SECEDE -> AgentServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPartyLeave(int32 PartyID, int32 MemberGaeaID = -1);

	/** Phase B (v4.4.0) M1B: Change Party Options (3635 -> AgentServer Socket). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPartyChangeOption(int32 ItemOpt, int32 MoneyOpt, bool bPrivateParty);

	/** Send Private Whisper Chat (NET_MSG_CHAT with CHAT_TYPE_PRIVATE=4 -> AgentServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendWhisperChat(const FString& TargetName, const FString& Message);

	/** Request Player-to-Player Trade (NET_MSG_GCTRL_TRADE -> FieldServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTradeRequest(int32 TargetGaeaID);

	/** Answer incoming Trade invite (NET_MSG_GCTRL_TRADE_TAR_ANS -> FieldServer). AnswerCode: 0=OK, 1=CANCEL. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTradeAnswer(int32 TargetGaeaID, int32 AnswerCode);

	/** Cancel active Trade (NET_MSG_GCTRL_TRADE_CANCEL -> FieldServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTradeCancel();

	/** Step 10B: Request PvP Duel / Confront (NET_MSG_GCTRL_CONFRONT = 3512 -> AgentServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendConfrontRequest(int32 TargetGaeaID);

	/** Step 10B: Answer incoming PvP Duel / Confront invite (NET_MSG_GCTRL_CONFRONT_ANS = 3514 -> AgentServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendConfrontAnswer(int32 RequesterGaeaID, bool bAgree);

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetConfrontState() const { return ConfrontState; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetConfrontPartnerGaeaID() const { return ConfrontPartnerGaeaID; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetPendingConfrontRequesterGaeaID() const { return PendingConfrontRequesterGaeaID; }

	/** Set Private Market title (NET_MSG_GCTRL_PMARKET_TITLE = 3702 -> FieldServer). Call before registering items. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPrivateMarketTitle(const FString& Title);

	/** Open Private Market stall using ITEM_PRIVATEMARKET card (NET_MSG_GCTRL_PMARKET_OPEN = 3708 -> FieldServer). Does NOT send 3702 (which resets m_mapSALE). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPrivateMarketOpen(const FString& Title = TEXT(""));

	/** Resolve RAN Online inventory grid footprint (Width x Height cells) for an item. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FIntPoint GetItemGridFootprint(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	static FIntPoint GetItemGridFootprintByType(int32 ItemType, int32 SuitType);

	/** Close Private Market stall (NET_MSG_GCTRL_PMARKET_CLOSE -> FieldServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPrivateMarketClose();

	/** Request Storage/Locker contents from NPC (NET_MSG_GCTRL_REQ_GETSTORAGE -> FieldServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendRequestStorage(int32 NpcGlobID, int32 Channel = 0);

	/** Create a new Club/Guild via NPC (NET_MSG_GCTRL_CLUB_NEW -> FieldServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubCreate(int32 NpcGlobID, const FString& ClubName);

	/** Invite remote player to Club/Guild (NET_MSG_GCTRL_CLUB_MEMBER_REQ -> FieldServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubInvite(int32 TargetGaeaID);

	/** Leave current Club/Guild (NET_MSG_GCTRL_CLUB_MEMBER_SECEDE -> AgentServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubLeave();

	/** Step 4: Request detailed Lobby character info (Name/Level/Class/PutOn) via NET_MSG_REQ_CHA_BINFO (2353). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendRequestCharLobbyInfo(int32 CharacterId);

	/** Step 3: Private Market full flows (RegItem, DisItem, RequestItems, Buy). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPrivateMarketRegItem(int32 InvenPosX, int32 InvenPosY, int64 Price, int32 Num = 1);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPrivateMarketDisItem(int32 SalePosX, int32 SalePosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPrivateMarketRequestItems(int32 SellerGaeaID);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPrivateMarketBuy(int32 SellerGaeaID, int32 SalePosX, int32 SalePosY, int32 Num = 1);

	/** Step 3: Trade full flows (InsertItem, Money, Lock, Agree). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTradeInsertItem(int32 TradePosX, int32 TradePosY, int32 InvenPosX, int32 InvenPosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTradeMoney(int64 GoldAmount);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTradeLock();

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTradeAgree();

	/** Step 3 / Step 8: Storage/Locker item & gold deposit/withdraw. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageDepositItem(int32 Channel, int32 PosX, int32 PosY, int32 NpcGlobID = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageWithdrawItem(int32 Channel, int32 PosX, int32 PosY, int32 NpcGlobID = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageSaveMoney(int64 GoldAmount, int32 NpcGlobID = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageDrawMoney(int64 GoldAmount, int32 NpcGlobID = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageOpenCard(int32 InvenPosX, int32 InvenPosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageCloseCard();

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 ResolveNearbyLockerNpcGlobID(float MaxDist = 160.0f) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanStorageItemInfo> GetCachedStorageItems(int32 Channel = -1) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int64 GetCachedStorageMoney() const { return CachedStorageMoney; }

	/** Step 3 / Step 8: Club Notice, Invite Answer, Mark Request & Queries. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubNotice(const FString& NoticeText);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubInviteAnswer(int32 MasterGaeaID, bool bAccept);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendRequestClubMark(int32 ClubID);

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FRanClubInfo GetActiveClubInfo() const { return ActiveClubInfo; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanClubMemberInfo> GetCachedClubMembers() const { return CachedClubMembers; }

	/** Phase B (v4.4.0) M1B: Club Kick / Authority / Nick (FieldSocket!) / Alliance (AgentSocket). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubMemberDel(int32 MemberCharID);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubAuthorityReq(int32 MemberCharID);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubAuthorityAnswer(bool bOK);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubMemberNick(const FString& Nick);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubAllianceReq(int32 TargetCharID);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubAllianceAnswer(int32 ChiefCharID, bool bOK);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubAllianceDel(int32 DelClubID);

	/** v4.9.4: Club Storage (CLUB_GETSTORAGE +795..+811, FieldSocket) & Submaster (CLUB_SUBMASTER +825, AgentSocket). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubGetStorage();

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubStorageToHold(int32 Channel, int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubStorageExHold(int32 Channel, int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubHoldToStorage(int32 Channel, int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubStorageSplit(int32 Channel, int32 PosX, int32 PosY, int32 SplitNum);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubStorageSaveMoney(int64 GoldAmount);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubStorageDrawMoney(int64 GoldAmount);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubSubMaster(int32 MemberCharID, int32 AuthorityFlags);

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsClubStorageValid() const { return bClubStorageValid; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int64 GetCachedClubStorageMoney() const { return CachedClubStorageMoney; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanStorageItemInfo> GetCachedClubStorageItems(int32 Channel = -1) const;

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubAllianceSec();

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubAllianceDis();

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanClubAllianceEntry> GetCachedClubAlliances() const { return CachedClubAlliances; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetClubMyNickName() const { return ClubMyNickName; }

	/** Step 8: Trade remove item & Party leader/state queries. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTradeRemoveItem(int32 TradePosX, int32 TradePosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPartyTransferLeader(int32 PartyID, int32 TargetGaeaID);

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetActivePartyID() const { return ActivePartyID; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetPartyMasterID() const { return PartyMasterID; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanPartyMemberInfo> GetCachedPartyMembers() const { return CachedPartyMembers; }

	/** Step 8: Vehicle state getters. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsLocalVehicleActive() const { return bLocalVehicleActive; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetLocalVehicleType() const { return LocalVehicleType; }

	/** Step 8: Auto-Loot Pet protocol (4033..4036, 4054/4055, 4154..4157). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPetUseCard(int32 PosX, int32 PosY, bool bCheckDelay = false);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPetUnuseCard(int32 PetGUID = -1, int32 PetID = -1);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPetGoto(FVector CurRanPos, FVector TarRanPos, int32 MoveFlag = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPetStop(FVector CurRanPos = FVector::ZeroVector, int32 MoveFlag = 0, bool bStopAttack = true);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPetGetRightOfItemA(bool bEnable);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPetGetRightOfItemB(bool bEnable);

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsPetActive() const { return bPetActive; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetActivePetGUID() const { return ActivePetGUID; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetActivePetID() const { return ActivePetID; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetActivePetType() const { return ActivePetType; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetActivePetMainID() const { return ActivePetMainID; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetActivePetSubID() const { return ActivePetSubID; }

	/** Step 8: Tyranny War & Club War protocol (4631..4666, 4717..4731, 4232..4238, 5722). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTyrannyLateJoin(int32 CharID, int32 Level);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTyrannyRejoin();

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTyrannyMapExit();

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTyrannyRevive();

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTyrannyTowerInfoReq();

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTyrannyRankingReq(int32 MapID = -1);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTyrannyClubRankingReq(int32 MapID = -1);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubWarRankingReq(int32 MapID = -1);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubWarClubRankingReq(int32 MapID = -1);

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FRanTyrannyStateInfo GetTyrannyState() const { return TyrannyState; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<int32> GetTyrannyTowerSchools() const { return TyrannyTowerSchools; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<int32> GetTyrannyTowerClubs() const { return TyrannyTowerClubs; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanTyrannyPlayerRankEntry> GetTyrannyPlayerRankings() const { return TyrannyPlayerRankings; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanWarClubRankEntry> GetTyrannyClubRankings() const { return TyrannyClubRankings; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanWarPlayerRankEntry> GetClubWarPlayerRankings() const { return ClubWarPlayerRankings; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanWarClubRankEntry> GetClubWarClubRankings() const { return ClubWarClubRankings; }

	/** Resolve human-readable RAN Online Map Name from (MainID, SubID), consulting MapRegistry.tsv. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	static FString GetRanMapName(int32 MapMainID, int32 MapSubID);

	/** Resolve RAN Online .wld0 stem from MapRegistry.tsv for (MainID, SubID). */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetMapWldStem(int32 MainID, int32 SubID) const;

	/** Step 5: Resolve RAN Online BGM stem from MapRegistry.tsv for (MainID, SubID), falling back to MainID. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetMapBgmName(int32 MainID, int32 SubID) const;

	/** Step 5: Query AudioRegistry.tsv loaded from Content/RanData/AudioRegistry.tsv. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString ResolveAudioAssetPath(const FString& LogicalKey) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetAudioRegistryCount() const { return AudioRegistryMap.Num(); }

	const TMap<FString, FString>& GetAudioRegistryMap() const { return AudioRegistryMap; }

	/** Return full MapRegistry table loaded from Content/RanData/MapRegistry.tsv. */
	const TMap<uint32, FRanMapRegistryEntry>& GetMapRegistry() const { return MapRegistry; }

	/** Step 4.4: Query MapLightsRegistry.tsv loaded from Content/RanData/MapLightsRegistry.tsv. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetMapLightRegistryCount() const { return MapIndoorFlags.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool HasMapLightEntry(const FString& WldStem) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsMapIndoor(const FString& WldStem, bool& bOutKnownIndoor) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanMapLightFixtureEntry> GetMapLightFixtures(const FString& WldStem) const;

	TArray<FRanGateRegistryEntry> GetMapGates(int32 MapMain, int32 MapSub) const;

	/** Step 7: Extended TSV lookup APIs (ItemStats, SkillMeta, QuestRegistry, NpcTalkRegistry, CrowSaleRegistry, CrowSpawnRegistry, MapAxisInfo). */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetItemStatMeta(int32 MainID, int32 SubID, FRanItemStatMeta& OutMeta) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetSkillMeta(int32 MainID, int32 SubID, FRanSkillMeta& OutMeta) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanSkillMeta> GetSkillsForClassIndexRange(int32 MinClassIdx, int32 MaxClassIdx) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetQuestMeta(int32 QuestID, FRanQuestMeta& OutMeta) const;

	const TMap<int32, FRanQuestMeta>& GetQuestMetaMap() const { return QuestMetaMap; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetNpcDialoguePage(const FString& TalkFile, int32 DialogID, FRanNpcDialoguePage& OutPage) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetCrowSaleData(int32 CrowMain, int32 CrowSub, FRanCrowSaleMeta& OutData) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanCrowSaleItemEntry> GetCrowSaleItems(int32 CrowMain, int32 CrowSub) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanNpcShopItemEntry> GetCrowNpcShopItems(int32 CrowMain, int32 CrowSub) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanExchangeRecipeEntry> GetCrowExchangeRecipes(int32 CrowMain, int32 CrowSub) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanCrowSpawnEntry> GetMapSpawnsForStem(const FString& WldStem) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetMapAxisInfo(int32 MainID, int32 SubID, FRanMapRegistryEntry& OutEntry) const;

	/** Phase C (v4.5.0): MapEffectsRegistry.tsv, EffectEgpRegistry.tsv & RankRegistry.tsv lookups + GC-safe rank badge cache. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanMapEffectPlacement> GetMapEffectsForStem(const FString& WldStem) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanEffectEgpLayer> GetEffectEgpLayers(const FString& EgpStem) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetRankInfoForMMR(int32 MMR, int32& OutRankIdx, FString& OutRankName, FString& OutBadgeAssetPath) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetRankBadgePathForMMR(int32 MMR, bool bAltStyle = false) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetRankIndexFromMMR(int32 MMR) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetMapEffectsCount() const { return TotalMapEffectPlacementCount; }

	/** Phase D (v4.6.0): MapPropsRegistry.tsv lookups for FRanMapPropManager. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanMapPropPlacement> GetMapPropsForStem(const FString& WldStem) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetMapPropsCount() const { return TotalMapPropPlacementCount; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetEffectEgpCount() const { return EffectEgpRegistry.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetRankRegistryCount() const { return RankRegistry.Num(); }

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	UTexture2D* LoadOrGetCachedRankTexture(const FString& AssetPath);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	int32 PreloadAllRankTextures();

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetItemStatsCount() const { return ItemStatsMap.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetSkillMetaCount() const { return SkillMetaMap.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetQuestMetaCount() const { return QuestMetaMap.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetNpcTalkFileCount() const { return NpcDialogueMap.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetCrowSaleMetaCount() const { return CrowSaleMetaMap.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetCrowSpawnCount() const { return TotalCrowSpawnCount; }

	/** Resolve real RAN Online NPC/Monster name from CrowNames.tsv. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetCrowName(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetCrowChfAsset(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetCrowRigAssetPath(int32 MainID, int32 SubID) const;

	/** Phase E (v4.7.0): CrowChfMap.tsv 5th column SkeletonStem lookup. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetCrowSkeletonStem(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetCrowSkeletonStemByChf(const FString& ChfStem) const;

	/** v4.9.4: CrowType from CrowChfMap.tsv col 6 (1=NPC, 2=MOB, 3=MATERIAL, 4=SUMMON, 0=Unknown). */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetCrowTypeFromRegistry(int32 MainID, int32 SubID) const;

	/** v4.9.4: True only when Crow has shop/sale/exchange entries (not merely a TalkFile). */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool HasCrowSaleOrShop(int32 MainID, int32 SubID) const;

	/** Phase E (v4.7.0): SkillEffectsRegistry.tsv, EffectCharRegistry.tsv, AnimCfgRegistry.tsv, ExpTable.tsv, SetOptionRegistry.tsv & TransportRegistry.tsv lookups. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetSkillEffectsEntry(int32 MainID, int32 SubID, FRanSkillEffectsEntry& OutEntry) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetSkillEffectsCount() const { return SkillEffectsMap.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanEffectCharLayer> GetEffectCharLayers(const FString& FileName) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetEffectCharCount() const { return EffectCharMap.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetAnimCfgEntry(const FString& CfgStem, FRanAnimCfgEntry& OutEntry) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool FindAnimCfgByAction(const FString& SkeletonStem, int32 MainType, int32 SubType, FRanAnimCfgEntry& OutEntry) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetAnimCfgCount() const { return AnimCfgMap.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetAnimCfgStrikeCount() const { return TotalAnimCfgStrikeCount; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetAnimCfgSoundCount() const { return TotalAnimCfgSoundCount; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int64 GetExpMaxForLevel(int32 Level, bool bIs2nd = false) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetExpPcBaseForLevel(int32 Level) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetExpTableCount() const { return ExpTableRows.Num(); }

	const FRanCharProfile& GetLocalCharProfile() const { return LocalCharProfile; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int64 GetLocalExpMax() const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetSetOption(int32 SetID, FRanSetOptionEntry& OutEntry) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetSetOptionCount() const { return SetOptionMap.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanTransportStop> GetTransportStops() const { return TransportStops; }

	const TArray<FRanTransportStop>& GetAllTransportStops() const { return TransportStops; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanTransportStop> GetBusStopsForSource(const FString& SourceFile) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanTransportStop> GetTaxiStops() const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int64 GetTaxiBasicCharge() const { return CachedTaxiBasicCharge; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int64 GetCalcTaxiCharge(int32 SelectMapIdx, int32 SelectStopIdx, int32 CurrentMapMain, int32 CurrentMapSub) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetTransportStopCount() const { return TransportStops.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemCpsAsset(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemCpsFileName(int32 MainID, int32 SubID) const;

	/** v4.9.1: Per-gender wearing asset & filename lookups from 8-column ItemCpsMap.tsv (preventing Male/Female skeleton collisions). */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemCpsAssetForGender(int32 MainID, int32 SubID, bool bFemale) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemCpsFileNameForGender(int32 MainID, int32 SubID, bool bFemale) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemCpsLeftAsset(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemCpsLeftFileName(int32 MainID, int32 SubID) const;

	/** v4.9.2: Gender-aware dual-hand left weapon lookup + exact Juver2010 CHECK_ANISUB & ammo detection. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemCpsLeftAssetForGender(int32 MainID, int32 SubID, bool bFemale) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemCpsLeftFileNameForGender(int32 MainID, int32 SubID, bool bFemale) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsAmmoItem(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 ComputeWeaponAniSubType(int32 RMainID, int32 RSubID, int32 LMainID = -1, int32 LSubID = -1) const;

	/** v4.9.3: Resolve authentic 3D field-drop StaticMesh path (/Game/RanChars/Drops/SM_Drop_*) for dropped items & gold. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemDropMeshPath(int32 MainID, int32 SubID, bool& bOutIsRareDrop) const;

	/** v4.9.4: Return .egp stem from ItemStats.tsv FieldFile when it ends with '.egp' (e.g. q.egp -> q, drop_rare_armor01.egp -> drop_rare_armor01). */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemDropEgpStem(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	static FString GetMoneyDropMeshPath(int64 Amount);

	/** Phase D (v4.6.0): Category from ItemCpsMap.tsv (BODY / HEAD / WEAPON / WING / VEHICLE) & -RanTestCpsCoverage audit helper. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemCpsCategory(int32 MainID, int32 SubID) const;

	void AuditItemCpsCoverage(FString& OutSummary, int32& OutTotalRows, int32& OutMappedRows, int32& OutFailedSamples) const;

	const TMap<uint32, FString>& GetItemCpsAssetMap() const { return ItemCpsAssetMap; }
	const TMap<uint32, FString>& GetItemCpsFileMap() const { return ItemCpsFileMap; }
	const TMap<uint32, FString>& GetItemCpsCategoryMap() const { return ItemCpsCategoryMap; }

	/** Phase F (v4.8.0): MapSoundsRegistry.tsv, AnimClipRegistry.tsv, AttBoneRegistry.tsv & coverage audit APIs. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanMapAmbientSoundDef> GetMapAmbientSounds(const FString& WldStem) const;

	void GetMapAmbientSounds(const FString& WldStem, TArray<FRanMapAmbientSoundDef>& OutSounds) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetMapAmbientSoundTotalCount() const { return TotalMapAmbientSoundCount; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString ResolveAnimClipAssetPath(const FString& SkeletonStem, int32 MainType, int32 SubType, const FString& FallbackCfgStem = TEXT("")) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool GetAnimClipDef(const FString& SkeletonStem, int32 MainType, int32 SubType, FRanAnimClipDef& OutDef) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetAnimClipCount() const { return TotalAnimClipCount; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool ResolveAttBoneAsset(const FString& KeyOrStem, FRanAttBoneDef& OutDef) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetAttBoneCount() const { return AttBoneRegistryMap.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetItemCpsMappedCount() const { return ItemCpsAssetMap.Num(); }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	void AuditPhaseFCoverage(int32& OutItemCpsTotal, int32& OutItemCpsMapped, int32& OutAttBones, int32& OutAnimClips, int32& OutMapSounds, int32& OutCrowTotal, int32& OutCrowRigged) const;

	/** Resolve real RAN Online Item/Potion name from ItemNames.tsv. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemName(int32 MainID, int32 SubID) const;

	/** Resolve real RAN Online Skill name from SkillNames.tsv. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetSkillName(int32 MainID, int32 SubID) const;

	/** Resolve exact Juver2010 Skill MD5 Hash from SkillHashes.tsv. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetSkillHash(int32 MainID, int32 SubID) const;

	/** Resolve RAN Skill Icon sheet stem + (IconX, IconY) tile coords. */
	bool GetSkillIconInfo(int32 MainID, int32 SubID, FString& OutFileStem, int32& OutIconX, int32& OutIconY) const;

	/** Resolve RAN Item Icon sheet stem + (IconX, IconY) tile coords + ItemType. */
	bool GetItemIconInfo(int32 MainID, int32 SubID, FString& OutFileStem, int32& OutIconX, int32& OutIconY, int32& OutItemType) const;

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	void Disconnect();

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsConnected() const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsFieldConnected() const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetLastStatus() const { return LastStatus; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<FRanGameServerInfo> GetServerList() const { return ServerList; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	TArray<int32> GetCharacterIds() const { return CharacterIds; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FVector GetLastRanWorldPos() const { return LastRanWorldPos; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	int32 GetLocalGaeaID() const { return static_cast<int32>(LocalGaeaID); }

	const TMap<int32, FRanRemotePlayerInfo>& GetRemotePlayers() const { return RemotePlayers; }
	const FRanRemotePlayerInfo* FindRemotePlayer(int32 GaeaID) const { return RemotePlayers.Find(GaeaID); }

	/** Convert RAN Online world coords (X, Y=Height, Z) to UE5 coords given map origin and mesh scale. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	static FVector RanPosToUnrealPos(FVector RanPos, FVector MapOrigin = FVector(0.0, 0.0, 2500.0), float MapScale = 500.0f);

	/** Convert UE5 world coords back to RAN Online world coords (X, Y=Height, Z). */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	static FVector UnrealPosToRanPos(FVector UnrealPos, FVector MapOrigin = FVector(0.0, 0.0, 2500.0), float MapScale = 500.0f);

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanStatusChanged OnStatusChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanVersionVerified OnVersionVerified;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanServerListReceived OnServerListReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanLoginResult OnLoginResult;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanCharacterIdsReceived OnCharacterIdsReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanJoinedWorld OnJoinedWorld;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanCrowSpawned OnCrowSpawned;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanCrowMoved OnCrowMoved;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPlayerSpawned OnPlayerSpawned;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanRemotePlayerSpawned OnRemotePlayerSpawned;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPlayerMoved OnPlayerMoved;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanChatReceived OnChatReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanDamageReceived OnDamageReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanDamageFlagReceived OnDamageFlagReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanItemPickedUp OnItemPickedUp;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanVitalsUpdated OnVitalsUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanExpUpdated OnExpUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanMoneyUpdated OnMoneyUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanRemotePlayerHPUpdated OnRemotePlayerHPUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanCrowDamaged OnCrowDamaged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanAttackAvoided OnAttackAvoided;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanDropItemSpawned OnDropItemSpawned;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanDropMoneySpawned OnDropMoneySpawned;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanEntityRemoved OnEntityRemoved;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanSkillsReceived OnSkillsReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanInvenItemReceived OnInvenItemReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanDrugCountUpdated OnDrugCountUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanSkillBroadcast OnSkillBroadcast;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanSkillFeedback OnSkillFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanMapChanged OnMapChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanCharProfileReceived OnCharProfileReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPutOnItemReceived OnPutOnItemReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanStatUpFeedback OnStatUpFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanSkillUpFeedback OnSkillUpFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPartyInviteReceived OnPartyInviteReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPartyFeedback OnPartyFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanTradeInviteReceived OnTradeInviteReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubFeedback OnClubFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanCharActionFeedback OnCharActionFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanCrowAttacked OnCrowAttacked;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanLobbyCharInfoReceived OnLobbyCharInfoReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPartyMemberUpdated OnPartyMemberUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPartyMemberRemoved OnPartyMemberRemoved;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPartyDissolved OnPartyDissolved;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanStorageItemReceived OnStorageItemReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanStorageMoneyUpdated OnStorageMoneyUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPMarketStateChanged OnPMarketStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPMarketItemReceived OnPMarketItemReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanTradeStateUpdated OnTradeStateUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubInfoReceived OnClubInfoReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanRemotePutOnUpdated OnRemotePlayerPutOnUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanRemotePutOnReleased OnRemotePlayerPutOnReleased;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanRemotePutOnChanged OnRemotePlayerPutOnChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanRemotePlayerAttacked OnRemotePlayerAttacked;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanRemoteVehicleChanged OnRemoteVehicleChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanQuickbarSynced OnQuickbarSynced;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanQuickbarReset OnQuickbarReset;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanSkillQuickUpdated OnSkillQuickUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanActionQuickUpdated OnActionQuickUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanInvenItemRemoved OnInvenItemRemoved;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanHoldItemChanged OnHoldItemChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPutOnItemReleased OnPutOnItemReleased;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanQuickbarNotice OnQuickbarNotice;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPutOnItemInfoUpdated OnPutOnItemInfoUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanGrindingResult OnGrindingResult;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanNpcSellResult OnNpcSellResult;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanNpcShopPurchaseResult OnNpcShopPurchaseResult;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanNpcExchangeResult OnNpcExchangeResult;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanLearnSkillFeedback OnLearnSkillFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanQuestProgressUpdated OnQuestProgressUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanQuestListUpdated OnQuestListUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanQuestCompleteFeedback OnQuestCompleteFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanQuestActionFeedback OnQuestActionFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanFriendListUpdated OnFriendListUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanChargedItemListUpdated OnChargedItemListUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanChargedItemGetFeedback OnChargedItemGetFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanStorageListUpdated OnStorageListUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanStorageItemRemoved OnStorageItemRemoved;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanStorageOpenFeedback OnStorageOpenFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanTradeAnswerFeedback OnTradeAnswerFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanTradeItemRemoved OnTradeItemRemoved;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanTradeItemRegist OnTradeItemRegist;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPMarketFeedback OnPMarketFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPMarketItemUpdated OnPMarketItemUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPartyOptionsUpdated OnPartyOptionsUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPartyMasterChanged OnPartyMasterChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubInviteReceived OnClubInviteReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubMembersUpdated OnClubMembersUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubNoticeUpdated OnClubNoticeUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubMarkReceived OnClubMarkReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanRemoteClubUpdated OnRemoteClubUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanLocalVehicleChanged OnLocalVehicleChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPetStateChanged OnPetStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPetRightOfItem OnPetRightOfItem;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanTyrannyStateChanged OnTyrannyStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanTyrannyRegisterFeedback OnTyrannyRegisterFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanTyrannyTowerUpdated OnTyrannyTowerUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanTyrannyRankingUpdated OnTyrannyRankingUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubWarRankingUpdated OnClubWarRankingUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanConfrontInviteReceived OnConfrontInviteReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanConfrontStateChanged OnConfrontStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanBusFeedback OnBusFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanTaxiFeedback OnTaxiFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanInspectCharInfoReceived OnInspectCharInfoReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanFriendAddLure OnFriendAddLure;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanFriendAddResult OnFriendAddResult;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanHoldItemUpdated OnHoldItemUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanArmSubChanged OnArmSubChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanBoxOpenResult OnBoxOpenResult;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanDisguiseResult OnDisguiseResult;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanResetSkillStatsResult OnResetSkillStatsResult;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanPetGiveFoodResult OnPetGiveFoodResult;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanVehicleGiveBatteryResult OnVehicleGiveBatteryResult;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanSocialFeedback OnSocialFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubAuthorityAsk OnClubAuthorityAsk;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubAuthorityChanged OnClubAuthorityChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubMemberNickUpdated OnClubMemberNickUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubAllianceAsk OnClubAllianceAsk;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubAlliancesUpdated OnClubAlliancesUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubStorageMoneyUpdated OnClubStorageMoneyUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubStorageListUpdated OnClubStorageListUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubStorageItemReceived OnClubStorageItemReceived;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubStorageItemRemoved OnClubStorageItemRemoved;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubStorageReset OnClubStorageReset;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubSubMasterFeedback OnClubSubMasterFeedback;

	UPROPERTY(BlueprintAssignable, Category = "RanNetBridge")
	FOnRanClubSubMasterUpdated OnClubSubMasterUpdated;

	// =========================================================================
	// Phase G Public APIs, State Accessors, TSV Lookups & Delegates (for G-M3)
	// =========================================================================

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnRanPhaseGNativeUpdated, FName);
	FOnRanPhaseGNativeUpdated OnPhaseGStateUpdatedNative;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanPhaseGStateUpdated OnPhaseGStateUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanPKComboNotice OnPKComboNotice;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanEnchantNotice OnEnchantNotice;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanComboWhoreNotice OnComboWhoreNotice;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanTransformSkinChanged OnTransformSkinChanged;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanBossDetailUpdated OnBossDetailUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanAutoPilotStateUpdated OnAutoPilotStateUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanAutoPotionUpdated OnAutoPotionUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanLiveShopUpdated OnLiveShopUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanPersonalLockUpdated OnPersonalLockUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanPbgUpdated OnPbgUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanWoeUpdated OnWoeUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanPartyFinderUpdated OnPartyFinderUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanShopSearchUpdated OnShopSearchUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanPandoraUpdated OnPandoraUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanCodexUpdated OnCodexUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanActivityUpdated OnActivityUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanBattlePassUpdated OnBattlePassUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanDailyLoginUpdated OnDailyLoginUpdated;

	UPROPERTY(BlueprintAssignable, Category = "RanPhaseG")
	FOnRanPhaseGFeedbackNotice OnPhaseGFeedbackNotice;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG")
	int32 GetPhaseGStateVersion() const { return PhaseGStateVersion; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|Config")
	FString GetPhaseGConfigString(const FString& Key, const FString& DefaultValue = TEXT("")) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|Config")
	int32 GetPhaseGConfigInt(const FString& Key, int32 DefaultValue = 0) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|Config")
	float GetPhaseGConfigFloat(const FString& Key, float DefaultValue = 0.0f) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|Config")
	TArray<int64> GetPhaseGConfigInt64List(const FString& Key) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanItemMixRecipe>& GetItemMixRecipes() const { return ItemMixRecipes; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanPandoraBoxCatalogEntry>& GetPandoraCatalog() const { return PandoraBoxCatalog; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	TArray<FRanContributionShopItem> GetContributionShopItems(const FString& ShopFile) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	TArray<FRanCurrencyShopItem> GetCurrencyShopItems(const FString& ShopFile) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanSkillPurchaseEntry>& GetSkillPurchaseEntries() const { return SkillPurchaseEntries; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	bool TryGetSkillPurchaseCost(int32 SkillMain, int32 SkillSub, int64& OutCost) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanCodexDef>& GetCodexDefs() const { return CodexDefs; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanActivityDef>& GetActivityDefs() const { return ActivityDefs; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanBattlePassMissionDef>& GetBattlePassMissionDefs() const { return BattlePassMissionDefs; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanBattlePassRewardDef>& GetBattlePassRewardDefs() const { return BattlePassRewardDefs; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanDailyLoginDayDef>& GetDailyLoginDayDefs() const { return DailyLoginDayDefs; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanPartyFinderMapDef>& GetPartyFinderMaps() const { return PartyFinderMapDefs; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FString>& GetSearchItemNames() const { return SearchItemWhitelist; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	FString ResolveTransformSkinChf(int32 SkinID) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	bool TryGetPKComboDef(int32 ComboIndex, FRanPKComboDef& OutDef) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanEmoticonDef>& GetEmoticonDefs() const { return EmoticonDefs; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	bool TryGetColorTableRGB(int32 ColorIndex, FColor& OutColor) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanHelpNodeDef>& GetHelpNodes() const { return HelpNodes; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FString>& GetGameTips() const { return TipTexts; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanClassConstDef>& GetClassConstDefs() const { return ClassConstDefs; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanCharsetDef>& GetCharsetDefs() const { return CharsetDefs; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|TSV")
	const TArray<FRanChaosMachineDef>& GetChaosMachineDefs() const { return ChaosMachineDefs; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|Validation")
	bool IsItemRestrictedForLocalChar(int32 ItemMain, int32 ItemSub) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|Validation")
	bool IsItemDropFilteredOnMap(int32 MapMain, int32 MapSub, int32 ItemMain, int32 ItemSub) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const FRanPhaseGAccountCurrencies& GetPhaseGCurrencies() const { return PhaseGCurrencies; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const FRanPandoraBoxState& GetPandoraBoxState() const { return PandoraBoxState; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	TArray<FRanCodexProgressState> GetCodexProgressList() const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	TArray<FRanActivityProgressState> GetActivityProgressList() const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const FRanBattlePassState& GetBattlePassState() const { return BattlePassState; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const FRanDailyLoginState& GetDailyLoginState() const { return DailyLoginState; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const TArray<FRanPartyFinderEntry>& GetPartyFinderResults() const { return PartyFinderResults; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	bool GetPendingPartyFinderQuestion(FRanPartyFinderJoinRequest& OutQuestion) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const TArray<FRanShopSearchResultEntry>& GetShopSearchResults() const { return ShopSearchResults; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	int32 GetShopSearchTotalCount() const { return ShopSearchTotalCount; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	int32 GetShopSearchCurrentPage() const { return ShopSearchCurrentPage; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	bool GetBossDetailState(int32 GlobID, FRanBossDetailState& OutDetail) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	TArray<FRanBossDetailState> GetAllBossDetails() const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const FRanPlatBuffState& GetPlatBuffState() const { return PlatBuffState; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const FRanLiveShopState& GetLiveShopState() const { return LiveShopState; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	FRanPersonalLockSlotState GetPersonalLockState(ERanPersonalLockSlot Slot) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const FRanPbgState& GetPbgState() const { return PbgState; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const FRanWoeState& GetWoeState() const { return WoeState; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const FRanAutoPilotState& GetAutoPilotState() const { return AutoPilotState; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const FRanAutoPotionState& GetAutoPotionState() const { return AutoPotionState; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	int32 GetActiveGachaLastSelectedIndex() const { return LastGachaSelectedIndex; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	int32 GetActiveGachaLastFeedback() const { return LastGachaFeedback; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	int32 GetItemCompoundLastStartFB() const { return LastItemCompoundStartFB; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	int32 GetItemCompoundLastProcessFB() const { return LastItemCompoundProcessFB; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	bool IsItemCompoundTaskActive() const { return bItemCompoundTaskActive; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	float GetItemCompoundTaskProgressRatio() const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	int32 GetPKComboCountByTier(int32 TierIndex) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	const FString& GetLocalActiveBadge() const { return LocalActiveBadge; }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|State")
	FString GetRemotePlayerBadge(int32 RemoteGaeaID) const { return RemoteBadges.FindRef(RemoteGaeaID); }

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|Buffs")
	TArray<FRanActiveSkillFactSlot> GetLocalActiveBuffSlots() const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|Buffs")
	TArray<FRanActiveSkillFactSlot> GetRemoteActiveBuffSlots(int32 RemoteGaeaID) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|Buffs")
	int32 GetActiveTransformSkinID(int32 GaeaID, bool bIsLocalPlayer) const;

	UFUNCTION(BlueprintPure, Category = "RanPhaseG|Buffs")
	FString GetActiveTransformSkinChf(int32 GaeaID, bool bIsLocalPlayer) const;

	// --- Phase G Client Request Senders (22 Subsystems) ---

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendItemCompoundStart(int32 ProductID);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPandoraOpenBox(bool bUseEP);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPandoraBuyItem(bool bUseEP, int32 SlotIndex);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPandoraClearResults();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendContributionShopPurchase(int32 CrowMainID, int32 CrowSubID, int32 ItemMainID, int32 ItemSubID);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendCurrencyShopPurchase(int32 CrowMainID, int32 CrowSubID, int32 ItemMainID, int32 ItemSubID);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPurchaseSkill(int32 SkillMainID, int32 SkillSubID);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendRegisterCodex(int32 ItemMainID, int32 ItemSubID, int32 CodexID, int32 Grade, int32 Quantity);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendCharacterBadgeChange(int32 BadgeID);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendBattlePassRewardClaim(int32 Level, bool bPremium);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendBattlePassPremiumCard(int32 InvenPosX, int32 InvenPosY);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendBattlePassLevelUpCard(int32 InvenPosX, int32 InvenPosY);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendDailyLoginRewardClaim(int32 Day);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPartyFinderSearch(int32 MapIndex);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPartyFinderJoin(int32 PartyID, int32 MyLevel);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPartyFinderReply(int32 PartyID, int32 RequesterCharID, bool bAccept);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendShopItemSearch(const FRanShopSearchQuery& Query);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendShopItemSearchPage(int32 PageNum);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendOpenGacha(int32 ItemMainID, int32 ItemSubID);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendBossDetailRequest(int32 GlobID, int32 MapMainID, int32 MapSubID, int32 MobMainID, int32 MobSubID);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPlatBuffRequest(int32 ClassTypeIndex, int32 DurationTier, bool bUseGold);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendLiveShopOpen();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendLiveShopQuote(const TArray<FRanLiveShopCartItem>& CartItems, bool bGift, const FString& RecipientName);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendLiveShopCommit(const TArray<uint8>& OrderBytes, const FString& ConfirmedRecipientName);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendLiveShopRecover();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPersonalLockRequest(ERanPersonalLockSlot Slot);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPersonalLockCreatePin(ERanPersonalLockSlot Slot, const FString& Pin1, const FString& Pin2);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPersonalLockInputPin(ERanPersonalLockSlot Slot, const FString& Pin);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPersonalLockResetPin(ERanPersonalLockSlot Slot);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPersonalLockChangePin(ERanPersonalLockSlot Slot, const FString& OldPin, const FString& NewPin1, const FString& NewPin2);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPersonalLockRecoverPin(ERanPersonalLockSlot Slot);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPbgRegister(bool bRegister);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPbgRejoin();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPbgMapExit();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPbgScoreInfoRequest();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendPbgReviveRequest();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendWoeRegister(bool bRegister);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendWoeRejoin();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendWoeMapExit();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendWoeTowerInfoRequest();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendWoeReviveRequest();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendWoeGuildRankingRequest(int32 MapID = -1);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendWoePlayerRankingRequest(int32 MapID = -1);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendWoeResuRankingRequest(int32 MapID = -1);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendAutoPilotConfig(bool bActive, const FRanAutoPilotConfigData& Config);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendLegacyAutoPilotSet(bool bActive, float Range);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendLegacyAutoPilotReset();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendAutoPotionConfig(bool bActive, float HPThreshold, float MPThreshold, float SPThreshold);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendNurseSelfBuff(int32 Mode, int32 CrowGlobalID, int32 CrowNativeID);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendInventorySort();

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendRemoveBuff(int32 SkillMainID, int32 SkillSubID);

	UFUNCTION(BlueprintCallable, Category = "RanPhaseG|Actions")
	bool SendChaosMachine(int32 InvenPosX, int32 InvenPosY, int32 NpcGlobalID);

private:
	struct FPendingActionSwap
	{
		bool bActive = false;
		bool bIsSwap = false;
		int32 SrcSlot = -1;
		int32 DstSlot = -1;
		int32 SrcMainID = -1;
		int32 SrcSubID = -1;
		int32 DstMainID = -1;
		int32 DstSubID = -1;

		void Reset()
		{
			bActive = false;
			bIsSwap = false;
			SrcSlot = -1;
			DstSlot = -1;
			SrcMainID = -1;
			SrcSubID = -1;
			DstMainID = -1;
			DstSubID = -1;
		}
	};

	void ResetQuickbarState(bool bBroadcast = true);
	void ClearCachedHoldItem(bool bBroadcast = true);
	void UpdateCachedHoldItem(const FRanInvenItemInfo& NewHoldItem, bool bBroadcast = true);
	void TryCompleteActionBind();
	void CheckHoldActionTimeout();
	bool SendHoldToInvenInternal(int32 PosX, int32 PosY);
	bool RecoverHoldItemToInven(int32 PreferredPosX, int32 PreferredPosY);
	bool FindFirstFreeStorageSlot(int32 Channel, int32& OutPosX, int32& OutPosY, int32 NeedW = 1, int32 NeedH = 1) const;
	void UpsertCachedStorageItem(const FRanStorageItemInfo& Item);
	void RemoveCachedStorageItem(int32 Channel, int32 PosX, int32 PosY);
	static FString MakeTyrannyHash(int32 CharID);
	void UpsertCachedInventoryItem(const FRanInvenItemInfo& Item);
	void RemoveCachedInventoryItem(int32 PosX, int32 PosY);
	FSocket* CreateAndConnectTcp(const FString& Ip, int32 Port, const TCHAR* SocketName);
	bool ConnectRawTcp(const FString& Ip, int32 Port);
	void DisconnectField();
	bool TickSocket(float DeltaTime);
	void PumpSocket(FSocket* InSocket, TArray<uint8>& InBuffer, bool bFromField);
	bool SendRawPacket(FSocket* TargetSocket, int32 MsgType, const uint8* BodyData, int32 BodySize);
	bool SendGarbageWrappedPacket(FSocket* TargetSocket, int32& InOutGarbageIndex, int32 MsgType, const uint8* BodyData, int32 BodySize);
	bool SendWhitelistRequest();
	bool SendAgentLoginPacket();
	void SendHeartbeatAnswer(bool bToField);
	void ProcessBuffer(TArray<uint8>& Buffer, bool bFromField);
	void HandlePacket(int32 MsgType, const uint8* PacketData, int32 PacketSize, bool bFromField);
	void SetStatus(const FString& NewStatus);
	void LoadRanStringTables();
	static void LoadTsvTable(const FString& FilePath, TMap<uint32, FString>& OutMap);
	static uint32 MakeNativeKey(int32 MainID, int32 SubID) { return (static_cast<uint32>(MainID & 0xFFFF) << 16) | static_cast<uint32>(SubID & 0xFFFF); }

	static void TeaEncryptField(char* Buffer, int32 MaxLength);
	static bool Lzo1xDecompressSafe(const uint8* In, int32 InLen, TArray<uint8>& Out);

	FSocket* Socket = nullptr;
	FSocket* FieldSocket = nullptr;
	FTSTicker::FDelegateHandle TickerHandle;
	TArray<uint8> RecvBuffer;
	TArray<uint8> FieldRecvBuffer;
	TArray<FRanGameServerInfo> ServerList;
	TArray<int32> CharacterIds;
	FString LastStatus = TEXT("Disconnected");
	FString EncryptKey;
	uint8 EncryptKeyHeartBytes[13] = {};
	int32 GarbageIndex = 0;
	int32 FieldGarbageIndex = 0;
	bool bRequestedServerList = false;

	bool bIsAgentConnection = false;
	bool bLoginSent = false;
	FString PendingUserId;
	FString PendingPassword;
	FString PendingRandomPass;
	int32 PendingChannel = 0;

	uint16 CryptKeyDir = 0;
	uint16 CryptKeyVal = 0;
	uint32 LocalGaeaID = 0;
	FVector LastRanWorldPos = FVector::ZeroVector;
	int32 NearbyCrowCount = 0;
	int32 NearbyPlayerCount = 0;
	bool bLoggedFirstDropPc = false;
	TMap<int32, FRanRemotePlayerInfo> RemotePlayers;

	// Step 6: Server-synced Quickbars, SLOT_HOLD = 20 state machine & live inventory mirror
	TArray<FRanQuickbarSkillSlot> CachedSkillQuick;
	int32 CachedSkillQuickActive = 0;
	TArray<FRanQuickbarActionSlot> CachedActionQuick;
	bool bQuickbarSyncedFromServer = false;
	int32 LastCharJoinPacketSize = 0;
	int32 LastCharJoinNumInven = 0;
	int32 LastCharJoinNumSkill = 0;

	bool bHasHoldItem = false;
	int32 HoldMainID = -1;
	int32 HoldSubID = -1;
	int32 HoldTurnNum = 0;
	FRanInvenItemInfo CachedHoldItem;
	FRanInvenItemInfo LastTradeRegistItem;
	bool bLastTradeRegistMine = false;
	bool bStorageChannelUnlocked[5] = { true, true, true, false, false };
	bool bUseArmSub = false;
	ERanActionBindState ActionBindState = ERanActionBindState::Idle;
	int32 PendingActionBindSlot = -1;
	bool bGotActionFB = false;
	bool bGotHoldRelease = false;
	bool bGotInvenReturn = false;
	double ActionBindArmTimeSec = 0.0;
	FPendingActionSwap PendingSwap;
	TMap<uint32, FRanInvenItemInfo> CachedInventory;

	// Step 7: Unified SLOT_HOLD mutex, PutOn items, Crow cache, Quest/Friend/ItemBank state & Step 7 TSV tables
	ERanHoldActionMode HoldActionMode = ERanHoldActionMode::None;
	int32 HoldPendingStep = 0; // 0=Idle, 1=AwaitingPutOnHold, 2=AwaitingActionResult
	int32 PendingHoldOrigPosX = -1;
	int32 PendingHoldOrigPosY = -1;
	int32 PendingSellNpcMainID = -1;
	int32 PendingSellNpcSubID = -1;
	int32 PendingSellNpcGlobID = 0;
	int32 PendingGrindTargetPosX = -1;
	int32 PendingGrindTargetPosY = -1;
	int32 PendingStorageChannel = 0;
	int32 PendingStoragePosX = -1;
	int32 PendingStoragePosY = -1;
	int32 PendingStorageNpcGlobID = 0;
	double HoldArmTimeSec = 0.0;

	// Step 8: Storage, Party, Club, Vehicle, Pet, Tyranny & Club War state
	bool bStorageCardOpen = false;
	int64 CachedStorageMoney = 0;
	TMap<int32, TArray<FRanStorageItemInfo>> CachedStorageByChannel;

	int32 ActivePartyID = -1;
	int32 PartyMasterID = 0;
	TArray<FRanPartyMemberInfo> CachedPartyMembers;

	FRanClubInfo ActiveClubInfo;
	TArray<FRanClubMemberInfo> CachedClubMembers;
	TArray<FRanClubAllianceEntry> CachedClubAlliances;
	FString ClubMyNickName;

	bool bLocalVehicleActive = false;
	int32 LocalVehicleType = -1;
	int32 LocalVehicleGUID = -1;
	int32 LocalVehicleMainID = -1;
	int32 LocalVehicleSubID = -1;

	bool bPetActive = false;
	int32 ActivePetGUID = -1;
	int32 ActivePetID = -1;
	int32 ActivePetType = -1;
	int32 ActivePetMainID = -1;
	int32 ActivePetSubID = -1;

	FRanTyrannyStateInfo TyrannyState;
	TArray<int32> TyrannyTowerSchools;
	TArray<int32> TyrannyTowerClubs;
	TArray<FRanTyrannyPlayerRankEntry> TyrannyPlayerRankings;
	TArray<FRanWarClubRankEntry> TyrannyClubRankings;
	TArray<FRanWarPlayerRankEntry> ClubWarPlayerRankings;
	TArray<FRanWarClubRankEntry> ClubWarClubRankings;

	// Step 10B: Confront / PvP Duel state (3512..3520)
	int32 PendingConfrontEmType = 1;
	int32 PendingConfrontRequesterGaeaID = 0;
	uint8 PendingConfrontOption[16] = {};
	int32 ConfrontState = 0; // 0=None/Feedback, 1=Countdown, 2=FightActive, 3=Ended
	int32 ConfrontPartnerGaeaID = 0;

	TArray<FRanPutOnItemInfo> EquippedPutOnItems;
	TMap<int32, FRanCrowInfo> CachedCrows;
	int32 LocalCharID = 0;
	FString LocalUserID;
	int32 LastCharJoinNumQuestProc = 0;
	int32 LastCharJoinNumQuestEnd = 0;
	int32 LastCharJoinNumChargeItem = 0;
	TMap<int32, FRanQuestProgressInfo> ActiveQuests;
	TMap<int32, FRanQuestProgressInfo> CompletedQuests;
	TArray<FRanFriendInfo> FriendList;
	TArray<FRanChargedItemInfo> ChargedItems;
	int32 NextChargedRowID = 1;

	TMap<uint32, FRanItemStatMeta> ItemStatsMap;
	TMap<uint32, FRanSkillMeta> SkillMetaMap;
	TMap<int32, FRanQuestMeta> QuestMetaMap;
	TMap<FString, TMap<int32, FRanNpcDialoguePage>> NpcDialogueMap;
	TMap<uint32, FRanCrowSaleMeta> CrowSaleMetaMap;
	TMap<FString, TArray<FRanCrowSaleItemEntry>> CrowSaleItemsByFile;
	TMap<FString, TArray<FRanNpcShopItemEntry>> NpcShopItemsByFile;
	TMap<FString, TArray<FRanExchangeRecipeEntry>> ExchangeRecipesByFile;
	TMap<FString, TArray<FRanCrowSpawnEntry>> CrowSpawnMap;
	int32 TotalCrowSpawnCount = 0;

	// Step 9: Synced cVer.bin metadata loaded from Content/RanData/client_sync_meta.json (fallback 83 / 1051)
	int32 SyncedPatchVer = 83;
	int32 SyncedGameVer = 1051;

	struct FRanIconAtlasRef
	{
		FString FileStem;
		int32 IconX = 0;
		int32 IconY = 0;
		int32 ItemType = 0;
	};

	TMap<uint32, FString> CrowNameMap;
	TMap<uint32, FString> CrowChfAssetMap;
	TMap<uint32, FString> CrowRigAssetMap;
	TMap<uint32, FString> CrowSkeletonMap;
	TMap<FString, FString> CrowChfStemToSkeletonMap;
	TMap<uint32, int32> CrowTypeMap;
	TMap<uint32, FString> ItemCpsAssetMap;
	TMap<uint32, FString> ItemCpsFileMap;
	TMap<uint32, FString> ItemCpsCategoryMap;
	TMap<uint32, FString> ItemCpsFemaleFileMap;
	TMap<uint32, FString> ItemCpsFemaleAssetMap;
	TMap<uint32, FString> ItemCpsLeftFileMap;
	TMap<uint32, FString> ItemCpsLeftAssetMap;
	TMap<uint32, FString> ItemNameMap;
	TMap<uint32, FString> SkillNameMap;
	TMap<uint32, FString> SkillHashMap;
	TMap<uint32, FRanIconAtlasRef> SkillIconMap;
	TMap<uint32, FRanIconAtlasRef> ItemIconMap;
	TMap<uint32, FRanMapRegistryEntry> MapRegistry;
	TMap<FString, FString> AudioRegistryMap;
	TMap<FString, FString> AudioStemAliasMap;
	TMap<int32, FString> AudioWavIdMap;
	TMap<FString, bool> MapIndoorFlags;
	TMap<FString, TArray<FRanMapLightFixtureEntry>> MapLightFixtures;
	TMap<uint32, TArray<FRanGateRegistryEntry>> GateRegistry;

	// Phase C (v4.5.0): LevelEdit effects & Rank/MMR tables + UPROPERTY GC-rooted texture cache
	TMap<FString, TArray<FRanMapEffectPlacement>> MapEffectsRegistry;
	TMap<FString, TArray<FRanEffectEgpLayer>> EffectEgpRegistry;
	TArray<FRanRankEntry> RankRegistry;
	int32 TotalMapEffectPlacementCount = 0;

	// Phase D (v4.6.0): Curated missing map props registry (MapPropsRegistry.tsv)
	TMap<FString, TArray<FRanMapPropPlacement>> MapPropsRegistry;
	int32 TotalMapPropPlacementCount = 0;

	// Phase E (v4.7.0): Skill/EffectChar/AnimCfg/ExpTable/SetOption/Transport registries & LocalCharProfile EXP sync
	FRanCharProfile LocalCharProfile;
	int32 LastSyncedExpLevel = 0;
	TMap<uint32, FRanSkillEffectsEntry> SkillEffectsMap;
	TMap<FString, TArray<FRanEffectCharLayer>> EffectCharMap;
	TMap<FString, FRanAnimCfgEntry> AnimCfgMap;
	TMap<FString, FString> AnimCfgActionIndex;
	int32 TotalAnimCfgStrikeCount = 0;
	int32 TotalAnimCfgSoundCount = 0;
	TArray<FRanExpTableRow> ExpTableRows;
	TMap<int32, FRanSetOptionEntry> SetOptionMap;
	TArray<FRanTransportStop> TransportStops;
	int64 CachedTaxiBasicCharge = 8000;

	// Phase F (v4.8.0): MapSoundsRegistry.tsv, AnimClipRegistry.tsv & AttBoneRegistry.tsv
	int32 TotalCrowChfRowCount = 0;
	int32 TotalItemCpsRowCount = 0;
	TMap<FString, TArray<FRanMapAmbientSoundDef>> MapAmbientSoundsRegistry;
	int32 TotalMapAmbientSoundCount = 0;
	TMap<FString, FRanAnimClipDef> AnimClipActionMap;
	TMap<FString, FRanAnimClipDef> AnimClipMainTypeMap;
	TMap<FString, FRanAnimClipDef> AnimClipSkelCfgMap;
	TMap<FString, FRanAnimClipDef> AnimClipCfgMap;
	int32 TotalAnimClipCount = 0;
	TMap<FString, FRanAttBoneDef> AttBoneRegistryMap;

	UPROPERTY()
	TMap<FString, TObjectPtr<UTexture2D>> CachedRankTextures;

	// Phase G Helper Methods & State
	void LoadPhaseGTables(const FString& DataDir);
	void ParseCharJoinPhaseGFields(const uint8* CD, int32 CdLen);
	void TickPhaseGState(float DeltaTime);
	bool HandlePhaseGPacket(int32 MsgType, const uint8* PacketData, int32 PacketSize, bool bFromField);
	void OnPhaseGRandomBoxOpened(int32 EmFB, int32 SelectedIndex);
	void BumpPhaseGStateVersion(FName Domain);
	bool SendPhaseGFieldPacket(int32 MsgType, const void* PacketBytes, int32 PacketSize);
	bool SendPhaseGAgentPacket(int32 MsgType, const void* PacketBytes, int32 PacketSize);
	void UpdateSkillHoldBuffSlots(int32 CrowType, int32 TargetID, int32 SlotIndex, int32 SkillMain, int32 SkillSub, int32 SkillLevel, float AgeSec);
	void ResetSkillHoldBuffSlots(int32 CrowType, int32 TargetID, const uint8* ResetFlags28);
	int32 ResolveTransformSkinIDForSkill(int32 SkillMain, int32 SkillSub) const;

	int32 PhaseGStateVersion = 0;

	// Phase G TSV Caches (24 tables)
	TMap<FString, FString> PhaseGConfigMap;
	TArray<FRanItemMixRecipe> ItemMixRecipes;
	TArray<FRanPandoraBoxCatalogEntry> PandoraBoxCatalog;
	TArray<FRanContributionShopItem> ContributionShopItems;
	TArray<FRanCurrencyShopItem> CurrencyShopItems;
	TArray<FRanSkillPurchaseEntry> SkillPurchaseEntries;
	TMap<uint32, int64> SkillPurchaseCostMap;
	TArray<FRanCodexDef> CodexDefs;
	TArray<FRanActivityDef> ActivityDefs;
	TArray<FRanBattlePassMissionDef> BattlePassMissionDefs;
	TArray<FRanBattlePassRewardDef> BattlePassRewardDefs;
	TArray<FRanDailyLoginDayDef> DailyLoginDayDefs;
	TArray<FRanPartyFinderMapDef> PartyFinderMapDefs;
	TArray<FString> SearchItemWhitelist;
	TMap<int32, FString> TransformSkinChfMap;
	TMap<int32, FRanPKComboDef> PKComboDefMap;
	TArray<FRanEmoticonDef> EmoticonDefs;
	TMap<int32, FColor> ColorTableMap;
	TArray<FRanHelpNodeDef> HelpNodes;
	TArray<FString> TipTexts;
	TArray<FRanItemRestrictionEntry> ItemRestrictionEntries;
	TArray<FRanMapDropFilterEntry> MapDropFilterEntries;
	TArray<FRanClassConstDef> ClassConstDefs;
	TArray<FRanCharsetDef> CharsetDefs;
	TArray<FRanChaosMachineDef> ChaosMachineDefs;

	// Phase G Live Runtime State
	FRanPhaseGAccountCurrencies PhaseGCurrencies;
	FRanPandoraBoxState PandoraBoxState;
	TMap<int32, FRanCodexProgressState> CodexProgressMap;
	TMap<int32, FRanActivityProgressState> ActivityProgressMap;
	FRanBattlePassState BattlePassState;
	FRanDailyLoginState DailyLoginState;
	TArray<FRanPartyFinderEntry> PartyFinderResults;
	bool bHasPendingPartyFinderQuestion = false;
	FRanPartyFinderJoinRequest PendingPartyFinderQuestion;
	TArray<FRanShopSearchResultEntry> ShopSearchResults;
	int32 ShopSearchTotalCount = 0;
	int32 ShopSearchCurrentPage = 0;
	TMap<int32, FRanBossDetailState> BossDetailMap;
	FRanPlatBuffState PlatBuffState;
	FRanLiveShopState LiveShopState;
	FRanPersonalLockSlotState PersonalLockSlots[3];
	FRanPbgState PbgState;
	FRanWoeState WoeState;
	FRanAutoPilotState AutoPilotState;
	FRanAutoPotionState AutoPotionState;
	int32 PKComboTierCounts[8] = {};
	int32 LastGachaSelectedIndex = 0;
	int32 LastGachaFeedback = -1;
	int32 LastItemCompoundStartFB = -1;
	int32 LastItemCompoundProcessFB = -1;
	bool bItemCompoundTaskActive = false;
	float ItemCompoundTaskDuration = 0.0f;
	float ItemCompoundTaskTimer = 0.0f;
	uint32 LiveShopNextRequestId = 1;
	double LastCurrencyShopRequestTime = -100.0;
	double LastPersonalLockRequestTime = -100.0;
	double LastPartyFinderSearchTime = -100.0;
	double LastPartyFinderJoinTime = -100.0;
	double LastAutoPotionRequestTime = -100.0;
	float PhaseGSecondTickAccum = 0.0f;

	// SKILLFACT_SIZE=28 active buff slots + TransformSkin tracking (local + remote)
	TArray<FRanActiveSkillFactSlot> LocalActiveBuffSlots;
	TMap<int32, TArray<FRanActiveSkillFactSlot>> RemoteActiveBuffSlots;
	int32 LocalActiveTransformSkinID = -1;
	TMap<int32, int32> RemoteActiveTransformSkinIDs;
	FString LocalActiveBadge;
	TMap<int32, FString> RemoteBadges;

	// v4.9.4: Learned skill cache, vitals cache, per-skill cooldown expiry, ClassConst AP/DP/PA/SA extension, and Club Storage state
	struct FRanClassConstExt
	{
		float BeginAP = 0.0f;
		float BeginDP = 0.0f;
		float BeginPA = 0.0f;
		float BeginSA = 0.0f;
		float LvlUpAP = 0.0f;
		float LvlUpDP = 0.0f;
		float LvlUpPA = 0.0f;
		float LvlUpSA = 0.0f;
	};
	TMap<int32, FRanClassConstExt> ClassConstExtMap;
	TMap<uint32, FRanSkillInfo> CachedLearnedSkillsMap;
	FRanPlayerVitals CachedVitals;
	bool bHasCachedVitals = false;
	TMap<uint32, double> SkillCooldownExpireMap;

	bool bClubStorageValid = false;
	int64 CachedClubStorageMoney = 0;
	TMap<int32, TArray<FRanStorageItemInfo>> CachedClubStorageByChannel;
	void UpsertCachedClubStorageItem(const FRanStorageItemInfo& Item);
	void RemoveCachedClubStorageItem(int32 Channel, int32 PosX, int32 PosY);

	// Juver2010 BUILD_BASE protocol constants (NET_MSG_BASE = 1101)
	static constexpr int32 RAN_NET_MSG_BASE = 1101;
	static constexpr int32 RAN_NET_MSG_LGIN = RAN_NET_MSG_BASE + 450;             // 1551
	static constexpr int32 RAN_NET_MSG_LOBBY = RAN_NET_MSG_BASE + 950;            // 2051
	static constexpr int32 RAN_NET_MSG_GCTRL = RAN_NET_MSG_BASE + 1900;           // 3001

	static constexpr int32 RAN_MSG_VERSION_INFO = 110;
	static constexpr int32 RAN_MSG_SND_CRYPT_KEY = 140;
	static constexpr int32 RAN_MSG_RANDOM_NUM = 141;
	static constexpr int32 RAN_MSG_HEARTBEAT_CLIENT_REQ = 160;
	static constexpr int32 RAN_MSG_HEARTBEAT_CLIENT_ANS = 161;
	static constexpr int32 RAN_MSG_COMPRESS = 170;

	static constexpr int32 RAN_MSG_REQ_GAME_SVR = RAN_NET_MSG_LGIN + 100;         // 1651
	static constexpr int32 RAN_MSG_SND_GAME_SVR = RAN_NET_MSG_LGIN + 110;         // 1661
	static constexpr int32 RAN_MSG_SND_GAME_SVR_END = RAN_NET_MSG_LGIN + 120;     // 1671
	static constexpr int32 RAN_MSG_REQ_GAME_SVR_WHITELIST = RAN_NET_MSG_LGIN + 197; // 1748 (dmk14 whitelist)

	static constexpr int32 RAN_MSG_LOGIN_2 = RAN_NET_MSG_LOBBY + 107;             // 2158
	static constexpr int32 RAN_MSG_LOGIN_FB = RAN_NET_MSG_LOBBY + 108;            // 2159
	static constexpr int32 RAN_MSG_REQ_RAND_KEY = RAN_NET_MSG_LOBBY + 150;        // 2201
	static constexpr int32 RAN_MSG_SND_ENCRYPT_KEY = 2211;
	static constexpr int32 RAN_MSG_REQ_CHA_BAINFO = RAN_NET_MSG_LOBBY + 305;      // 2356
	static constexpr int32 RAN_MSG_CHA_BAINFO = RAN_NET_MSG_LOBBY + 306;          // 2357
	static constexpr int32 RAN_MSG_CHA_NEW = RAN_NET_MSG_LOBBY + 201;             // 2252
	static constexpr int32 RAN_MSG_CHA_NEW_FB = RAN_NET_MSG_LOBBY + 202;          // 2253
	static constexpr int32 RAN_MSG_CHA_DEL = RAN_NET_MSG_LOBBY + 210;             // 2261
	static constexpr int32 RAN_MSG_CHA_DEL_FB = RAN_NET_MSG_LOBBY + 211;          // 2262
	static constexpr int32 RAN_MSG_CHA_DEL_FB_OK = RAN_NET_MSG_LOBBY + 212;       // 2263
	static constexpr int32 RAN_MSG_CHA_DEL_FB_ERROR = RAN_NET_MSG_LOBBY + 213;    // 2264
	static constexpr int32 RAN_MSG_CHA_DEL_FB_CLUB = RAN_NET_MSG_LOBBY + 215;     // 2266
	static constexpr int32 RAN_MSG_LOBBY_CHAR_JOIN = RAN_NET_MSG_LOBBY + 391;     // 2442
	static constexpr int32 RAN_MSG_LOBBY_CHAR_ITEM = RAN_NET_MSG_LOBBY + 392;     // 2443
	static constexpr int32 RAN_MSG_LOBBY_CHAR_SKILL = RAN_NET_MSG_LOBBY + 394;    // 2445
	static constexpr int32 RAN_MSG_LOBBY_CHAR_PUTON_EX = RAN_NET_MSG_LOBBY + 434; // 2485
	static constexpr int32 RAN_MSG_LOBBY_GAME_JOIN = RAN_NET_MSG_LOBBY + 411;     // 2462
	static constexpr int32 RAN_MSG_CONNECT_CLIENT_FIELD = RAN_NET_MSG_LOBBY + 416;// 2467
	static constexpr int32 RAN_MSG_JOIN_FIELD_IDENTITY = RAN_NET_MSG_LOBBY + 417; // 2468

	static constexpr int32 RAN_MSG_CHAT = RAN_NET_MSG_GCTRL + 100;                // 3101
	static constexpr int32 RAN_MSG_CHAT_FB = RAN_NET_MSG_GCTRL + 101;             // 3102
	static constexpr int32 RAN_MSG_CHAT_PRIVATE_FAIL = RAN_NET_MSG_GCTRL + 102;   // 3103
	static constexpr int32 RAN_MSG_GCTRL_DROP_ITEM = RAN_NET_MSG_GCTRL + 120;     // 3121
	static constexpr int32 RAN_MSG_GCTRL_DROP_MONEY = RAN_NET_MSG_GCTRL + 121;    // 3122
	static constexpr int32 RAN_MSG_GCTRL_DROP_PC = RAN_NET_MSG_GCTRL + 123;       // 3124
	static constexpr int32 RAN_MSG_GCTRL_DROP_CROW = RAN_NET_MSG_GCTRL + 124;     // 3125
	static constexpr int32 RAN_MSG_GCTRL_DROP_OUT = RAN_NET_MSG_GCTRL + 127;      // 3128
	static constexpr int32 RAN_MSG_GCTRL_REQ_GATEOUT_REQ = RAN_NET_MSG_GCTRL + 130; // 3131
	static constexpr int32 RAN_MSG_GCTRL_REQ_GATEOUT_FB = RAN_NET_MSG_GCTRL + 132;  // 3133
	static constexpr int32 RAN_MSG_GCTRL_REQ_LANDIN = RAN_NET_MSG_GCTRL + 133;    // 3134
	static constexpr int32 RAN_MSG_GCTRL_REQ_READY = RAN_NET_MSG_GCTRL + 134;     // 3135
	static constexpr int32 RAN_MSG_GCTRL_GOTO = RAN_NET_MSG_GCTRL + 142;          // 3143
	static constexpr int32 RAN_MSG_GCTRL_GOTO_BRD = RAN_NET_MSG_GCTRL + 143;      // 3144
	static constexpr int32 RAN_MSG_GCTRL_ATTACK = RAN_NET_MSG_GCTRL + 144;        // 3145
	static constexpr int32 RAN_MSG_GCTRL_ATTACK_BRD = RAN_NET_MSG_GCTRL + 145;    // 3146
	static constexpr int32 RAN_MSG_GCTRL_ATTACK_AVOID = RAN_NET_MSG_GCTRL + 149;  // 3150
	static constexpr int32 RAN_MSG_GCTRL_ATTACK_AVOID_BRD = RAN_NET_MSG_GCTRL + 150; // 3151
	static constexpr int32 RAN_MSG_GCTRL_ATTACK_DAMAGE = RAN_NET_MSG_GCTRL + 151; // 3152
	static constexpr int32 RAN_MSG_GCTRL_ATTACK_DAMAGE_BRD = RAN_NET_MSG_GCTRL + 152; // 3153
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_STATE = RAN_NET_MSG_GCTRL + 154;  // 3155
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_EXP = RAN_NET_MSG_GCTRL + 155;    // 3156
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_MONEY = RAN_NET_MSG_GCTRL + 156;  // 3157
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_STATE_BRD = RAN_NET_MSG_GCTRL + 161; // 3162
	static constexpr int32 RAN_MSG_GCTRL_INVEN_INSERT = RAN_NET_MSG_GCTRL + 200;     // 3201
	static constexpr int32 RAN_MSG_GCTRL_INVEN_DELETE = RAN_NET_MSG_GCTRL + 201;     // 3202
	static constexpr int32 RAN_MSG_GCTRL_INVEN_DEL_INSERT = RAN_NET_MSG_GCTRL + 202; // 3203
	static constexpr int32 RAN_MSG_GCTRL_PUTON_RELEASE = RAN_NET_MSG_GCTRL + 203;    // 3204
	static constexpr int32 RAN_MSG_GCTRL_PUTON_RELEASE_BRD = RAN_NET_MSG_GCTRL + 204; // 3205
	static constexpr int32 RAN_MSG_GCTRL_PUTON_UPDATE = RAN_NET_MSG_GCTRL + 205;     // 3206
	static constexpr int32 RAN_MSG_GCTRL_PUTON_UPDATE_BRD = RAN_NET_MSG_GCTRL + 206;  // 3207
	static constexpr int32 RAN_MSG_GCTRL_INVEN_DRUG_UPDATE = RAN_NET_MSG_GCTRL + 207; // 3208
	static constexpr int32 RAN_MSG_GCTRL_INVEN_ITEM_UPDATE = RAN_NET_MSG_GCTRL + 209; // 3210
	static constexpr int32 RAN_MSG_GCTRL_PICKUP_MONEY = RAN_NET_MSG_GCTRL + 221;  // 3222
	static constexpr int32 RAN_MSG_GCTRL_PICKUP_ITEM = RAN_NET_MSG_GCTRL + 222;   // 3223
	static constexpr int32 RAN_MSG_GCTRL_REQ_FIELD_TO_INVEN = RAN_NET_MSG_GCTRL + 301; // 3302
	static constexpr int32 RAN_MSG_GCTRL_REQ_INVEN_TO_HOLD = RAN_NET_MSG_GCTRL + 303;  // 3304
	static constexpr int32 RAN_MSG_GCTRL_REQ_SLOT_TO_HOLD = RAN_NET_MSG_GCTRL + 305;   // 3306
	static constexpr int32 RAN_MSG_GCTRL_REQ_HOLD_TO_INVEN = RAN_NET_MSG_GCTRL + 308;  // 3309
	static constexpr int32 RAN_MSG_GCTRL_REQ_HOLD_TO_SLOT = RAN_NET_MSG_GCTRL + 309;   // 3310
	static constexpr int32 RAN_MSG_GCTRL_REQ_HOLD_FB = RAN_NET_MSG_GCTRL + 310;        // 3311
	static constexpr int32 RAN_MSG_GCTRL_REQ_INVEN_TO_SLOT = RAN_NET_MSG_GCTRL + 311;  // 3312
	static constexpr int32 RAN_MSG_GCTRL_PUTON_CHANGE_BRD = RAN_NET_MSG_GCTRL + 315;   // 3316
	static constexpr int32 RAN_MSG_GCTRL_REQ_BUY_FROM_NPC = RAN_NET_MSG_GCTRL + 350;   // 3351
	static constexpr int32 RAN_MSG_GCTRL_REQ_SALE_TO_NPC = RAN_NET_MSG_GCTRL + 351;    // 3352
	static constexpr int32 RAN_MSG_GCTRL_REQ_STATSUP = RAN_NET_MSG_GCTRL + 385;        // 3386
	static constexpr int32 RAN_MSG_GCTRL_REQ_STATSUP_FB = RAN_NET_MSG_GCTRL + 386;     // 3387
	static constexpr int32 RAN_MSG_GCTRL_REQ_INVENDRUG = RAN_NET_MSG_GCTRL + 400;      // 3401
	static constexpr int32 RAN_MSG_GCTRL_REQ_SKILLUP = RAN_NET_MSG_GCTRL + 403;        // 3404
	static constexpr int32 RAN_MSG_GCTRL_REQ_SKILLUP_FB = RAN_NET_MSG_GCTRL + 404;     // 3405
	static constexpr int32 RAN_MSG_GCTRL_REQ_RECALL = RAN_NET_MSG_GCTRL + 405;         // 3406
	static constexpr int32 RAN_MSG_GCTRL_REQ_RECALL_FB = RAN_NET_MSG_GCTRL + 406;      // 3407
	static constexpr int32 RAN_MSG_GCTRL_REQ_BUS = RAN_NET_MSG_GCTRL + 408;            // 3409
	static constexpr int32 RAN_MSG_GCTRL_REQ_BUS_FB = RAN_NET_MSG_GCTRL + 409;         // 3410
	static constexpr int32 RAN_MSG_GCTRL_REQ_SKILL = RAN_NET_MSG_GCTRL + 411;          // 3412
	static constexpr int32 RAN_MSG_GCTRL_REQ_SKILL_FB = RAN_NET_MSG_GCTRL + 412;       // 3413
	static constexpr int32 RAN_MSG_GCTRL_REQ_SKILL_BRD = RAN_NET_MSG_GCTRL + 413;      // 3414
	static constexpr int32 RAN_MSG_GCTRL_REQ_SKILLQ_ACTIVE = RAN_NET_MSG_GCTRL + 430;  // 3431
	static constexpr int32 RAN_MSG_GCTRL_REQ_SKILLQ_SET = RAN_NET_MSG_GCTRL + 431;     // 3432
	static constexpr int32 RAN_MSG_GCTRL_REQ_SKILLQ_RESET = RAN_NET_MSG_GCTRL + 432;   // 3433
	static constexpr int32 RAN_MSG_GCTRL_REQ_SKILLQ_FB = RAN_NET_MSG_GCTRL + 433;      // 3434
	static constexpr int32 RAN_MSG_GCTRL_REQ_ACTIONQ_SET = RAN_NET_MSG_GCTRL + 435;    // 3436
	static constexpr int32 RAN_MSG_GCTRL_REQ_ACTIONQ_RESET = RAN_NET_MSG_GCTRL + 436;  // 3437
	static constexpr int32 RAN_MSG_GCTRL_REQ_ACTIONQ_FB = RAN_NET_MSG_GCTRL + 437;     // 3438
	static constexpr int32 RAN_MSG_GCTRL_REQ_TELEPORT = RAN_NET_MSG_GCTRL + 1479;      // 4480
	static constexpr int32 RAN_MSG_GCTRL_PARTY_LURE = RAN_NET_MSG_GCTRL + 460;         // 3461
	static constexpr int32 RAN_MSG_GCTRL_PARTY_LURE_FB = RAN_NET_MSG_GCTRL + 461;      // 3462
	static constexpr int32 RAN_MSG_GCTRL_PARTY_LURE_TAR = RAN_NET_MSG_GCTRL + 462;     // 3463
	static constexpr int32 RAN_MSG_GCTRL_PARTY_LURE_TAR_ANS = RAN_NET_MSG_GCTRL + 463; // 3464
	static constexpr int32 RAN_MSG_GCTRL_PARTY_SECEDE = RAN_NET_MSG_GCTRL + 464;       // 3465
	static constexpr int32 RAN_MSG_GCTRL_REQ_GETSTORAGE = RAN_NET_MSG_GCTRL + 441;     // 3442
	static constexpr int32 RAN_MSG_GCTRL_REQ_STORAGE_TO_HOLD = RAN_NET_MSG_GCTRL + 446;// 3447
	static constexpr int32 RAN_MSG_GCTRL_REQ_HOLD_TO_STORAGE = RAN_NET_MSG_GCTRL + 448;// 3449
	static constexpr int32 RAN_MSG_GCTRL_STORAGE_SAVE_MONEY = RAN_NET_MSG_GCTRL + 453; // 3454
	static constexpr int32 RAN_MSG_GCTRL_STORAGE_DRAW_MONEY = RAN_NET_MSG_GCTRL + 454; // 3455
	static constexpr int32 RAN_MSG_GCTRL_TRADE = RAN_NET_MSG_GCTRL + 480;              // 3481
	static constexpr int32 RAN_MSG_GCTRL_TRADE_FB = RAN_NET_MSG_GCTRL + 481;           // 3482
	static constexpr int32 RAN_MSG_GCTRL_TRADE_TAR = RAN_NET_MSG_GCTRL + 482;          // 3483
	static constexpr int32 RAN_MSG_GCTRL_TRADE_TAR_ANS = RAN_NET_MSG_GCTRL + 483;      // 3484
	static constexpr int32 RAN_MSG_GCTRL_TRADE_AGREE = RAN_NET_MSG_GCTRL + 484;        // 3485
	static constexpr int32 RAN_MSG_GCTRL_TRADE_CANCEL = RAN_NET_MSG_GCTRL + 494;       // 3495
	static constexpr int32 RAN_MSG_GCTRL_TRADE_LOCK = RAN_NET_MSG_GCTRL + 1698;        // 4699
	static constexpr int32 RAN_MSG_GCTRL_TRADE_LOCK_TAR = RAN_NET_MSG_GCTRL + 1699;    // 4700
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_TITLE = RAN_NET_MSG_GCTRL + 701;      // 3702
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_REGITEM = RAN_NET_MSG_GCTRL + 703;    // 3704
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_OPEN = RAN_NET_MSG_GCTRL + 707;       // 3708
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_CLOSE = RAN_NET_MSG_GCTRL + 710;      // 3711
	static constexpr int32 RAN_MSG_GCTRL_CLUB_NEW = RAN_NET_MSG_GCTRL + 720;           // 3721
	static constexpr int32 RAN_MSG_GCTRL_CLUB_NEW_FB = RAN_NET_MSG_GCTRL + 724;        // 3725
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_REQ = RAN_NET_MSG_GCTRL + 755;    // 3756
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_REQ_ASK = RAN_NET_MSG_GCTRL + 756;// 3757
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_REQ_ANS = RAN_NET_MSG_GCTRL + 757;// 3758
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_REQ_FB = RAN_NET_MSG_GCTRL + 759; // 3760
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_SECEDE = RAN_NET_MSG_GCTRL + 769; // 3770
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_SECEDE_FB = RAN_NET_MSG_GCTRL + 770; // 3771
	static constexpr int32 RAN_MSG_GCTRL_INVEN_GRINDING = RAN_NET_MSG_GCTRL + 501;     // 3502
	static constexpr int32 RAN_MSG_GCTRL_CONFRONT = RAN_NET_MSG_GCTRL + 511;           // 3512
	static constexpr int32 RAN_MSG_GCTRL_CONFRONT_TAR = RAN_NET_MSG_GCTRL + 512;       // 3513
	static constexpr int32 RAN_MSG_GCTRL_CONFRONT_ANS = RAN_NET_MSG_GCTRL + 513;       // 3514
	static constexpr int32 RAN_MSG_GCTRL_CONFRONT_FB = RAN_NET_MSG_GCTRL + 514;        // 3515
	static constexpr int32 RAN_MSG_GCTRL_CONFRONT_START2_CLT = RAN_NET_MSG_GCTRL + 516;// 3517
	static constexpr int32 RAN_MSG_GCTRL_CONFRONT_FIGHT2_CLT = RAN_NET_MSG_GCTRL + 517;// 3518
	static constexpr int32 RAN_MSG_GCTRL_CONFRONT_END2_CLT = RAN_NET_MSG_GCTRL + 519;  // 3520
	static constexpr int32 RAN_MSG_GCTRL_REQ_QUEST_START = RAN_NET_MSG_GCTRL + 646;    // 3647
	static constexpr int32 RAN_MSG_GCTRL_REQ_QUEST_COMPLETE = RAN_NET_MSG_GCTRL + 674; // 3675
	static constexpr int32 RAN_MSG_GCTRL_ACTIVE_VEHICLE = RAN_NET_MSG_GCTRL + 1420;    // 4421
	static constexpr int32 RAN_MSG_GCTRL_ACTIVE_VEHICLE_BRD = RAN_NET_MSG_GCTRL + 1422;// 4423
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_C2A_REGISTER = RAN_NET_MSG_GCTRL + 1638; // 4639
	static constexpr int32 RAN_MSG_GCTRL_CROW_MOVETO = RAN_NET_MSG_GCTRL + 611;   // 3612
	static constexpr int32 RAN_MSG_GCTRL_CROW_ATTACK = RAN_NET_MSG_GCTRL + 612;   // 3613
	static constexpr int32 RAN_MSG_GCTRL_CROW_AVOID = RAN_NET_MSG_GCTRL + 613;    // 3614
	static constexpr int32 RAN_MSG_GCTRL_CROW_DAMAGE = RAN_NET_MSG_GCTRL + 614;   // 3615
	static constexpr int32 RAN_MSG_GCTRL_CROW_SKILL = RAN_NET_MSG_GCTRL + 615;    // 3616

	// Step 3 & Step 4 Protocol Opcodes (verified against Juver2010 s_NetMsgDefine.h)
	static constexpr int32 RAN_MSG_REQ_CHA_BINFO = RAN_NET_MSG_LOBBY + 302;       // 2353
	static constexpr int32 RAN_MSG_LOBBY_CHAR_SEL = RAN_NET_MSG_LOBBY + 390;      // 2441
	static constexpr int32 RAN_MSG_LOBBY_CLUB_INFO = RAN_NET_MSG_LOBBY + 399;     // 2450
	static constexpr int32 RAN_MSG_LOBBY_CLUB_MEMBER = RAN_NET_MSG_LOBBY + 400;   // 2451
	static constexpr int32 RAN_MSG_GCTRL_STORAGE_INSERT = RAN_NET_MSG_GCTRL + 449;// 3450
	static constexpr int32 RAN_MSG_GCTRL_STORAGE_DELETE = RAN_NET_MSG_GCTRL + 450;// 3451
	static constexpr int32 RAN_MSG_GCTRL_STORAGE_UPDATE_MONEY = RAN_NET_MSG_GCTRL + 455; // 3456
	static constexpr int32 RAN_MSG_GCTRL_PARTY_ADD = RAN_NET_MSG_GCTRL + 465;     // 3466
	static constexpr int32 RAN_MSG_GCTRL_PARTY_DEL = RAN_NET_MSG_GCTRL + 467;     // 3468
	static constexpr int32 RAN_MSG_GCTRL_PARTY_DISSOLVE = RAN_NET_MSG_GCTRL + 470;// 3471
	static constexpr int32 RAN_MSG_GCTRL_PARTY_FNEW = RAN_NET_MSG_GCTRL + 471;    // 3472
	static constexpr int32 RAN_MSG_GCTRL_PARTY_MBR_DETAIL = RAN_NET_MSG_GCTRL + 472; // 3473
	static constexpr int32 RAN_MSG_GCTRL_PARTY_MBR_POINT = RAN_NET_MSG_GCTRL + 474;  // 3475
	static constexpr int32 RAN_MSG_GCTRL_TRADE_AGREE_TAR = RAN_NET_MSG_GCTRL + 486;  // 3487
	static constexpr int32 RAN_MSG_GCTRL_TRADE_ITEM_REGIST = RAN_NET_MSG_GCTRL + 487;// 3488
	static constexpr int32 RAN_MSG_GCTRL_TRADE_ITEM_REGIST_TAR = RAN_NET_MSG_GCTRL + 488; // 3489
	static constexpr int32 RAN_MSG_GCTRL_TRADE_MONEY = RAN_NET_MSG_GCTRL + 491;   // 3492
	static constexpr int32 RAN_MSG_GCTRL_TRADE_MONEY_TAR = RAN_NET_MSG_GCTRL + 492; // 3493
	static constexpr int32 RAN_MSG_GCTRL_TRADE_COMPLETE_TAR = RAN_NET_MSG_GCTRL + 493; // 3494
	static constexpr int32 RAN_MSG_GCTRL_TRADE_CANCEL_TAR = RAN_NET_MSG_GCTRL + 495;   // 3496
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_DISITEM = RAN_NET_MSG_GCTRL + 705;    // 3706
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_OPEN_BRD = RAN_NET_MSG_GCTRL + 709;   // 3710
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_CLOSE_BRD = RAN_NET_MSG_GCTRL + 712;  // 3713
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_BUY = RAN_NET_MSG_GCTRL + 713;        // 3714
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_ITEM_INFO = RAN_NET_MSG_GCTRL + 715;  // 3716
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_ITEM_INFO_BRD = RAN_NET_MSG_GCTRL + 716; // 3717
	static constexpr int32 RAN_MSG_GCTRL_CLUB_INFO_2CLT = RAN_NET_MSG_GCTRL + 732;     // 3733
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_2CLT = RAN_NET_MSG_GCTRL + 734;   // 3735
	static constexpr int32 RAN_MSG_GCTRL_CLUB_NOTICE_REQ = RAN_NET_MSG_GCTRL + 821;    // 3822

	// Step 7 Protocol Opcodes (verified against Juver2010 s_NetMsgDefine.h)
	static constexpr int32 RAN_MSG_LOBBY_QUEST_END = RAN_NET_MSG_LOBBY + 395;          // 2446
	static constexpr int32 RAN_MSG_LOBBY_QUEST_PROG = RAN_NET_MSG_LOBBY + 396;         // 2447
	static constexpr int32 RAN_MSG_LOBBY_CHARGE_ITEM = RAN_NET_MSG_LOBBY + 397;        // 2448
	static constexpr int32 RAN_MSG_REQ_FRIENDLIST = RAN_NET_MSG_GCTRL + 50;            // 3051
	static constexpr int32 RAN_MSG_REQ_FRIENDADD = RAN_NET_MSG_GCTRL + 51;             // 3052
	static constexpr int32 RAN_MSG_REQ_FRIENDADD_LURE = RAN_NET_MSG_GCTRL + 52;        // 3053
	static constexpr int32 RAN_MSG_REQ_FRIENDADD_ANS = RAN_NET_MSG_GCTRL + 53;         // 3054
	static constexpr int32 RAN_MSG_REQ_FRIENDADD_FB = RAN_NET_MSG_GCTRL + 54;          // 3055
	static constexpr int32 RAN_MSG_FRIENDINFO = RAN_NET_MSG_GCTRL + 57;                // 3058
	static constexpr int32 RAN_MSG_FRIENDSTATE = RAN_NET_MSG_GCTRL + 58;               // 3059
	static constexpr int32 RAN_MSG_GCTRL_REQ_CHARINFO_GAEA = RAN_NET_MSG_GCTRL + 1970; // 4971
	static constexpr int32 RAN_MSG_GCTRL_REQ_CHARINFO_FB = RAN_NET_MSG_GCTRL + 1973;   // 4974
	static constexpr int32 RAN_MSG_GCTRL_PUTON_DRUG_UPDATE = RAN_NET_MSG_GCTRL + 208;  // 3209
	static constexpr int32 RAN_MSG_GCTRL_REQ_INVEN_SPLIT = RAN_NET_MSG_GCTRL + 313;    // 3314
	static constexpr int32 RAN_MSG_GCTRL_REQ_LEARNSKILL = RAN_NET_MSG_GCTRL + 401;     // 3402
	static constexpr int32 RAN_MSG_GCTRL_REQ_LEARNSKILL_FB = RAN_NET_MSG_GCTRL + 402;  // 3403
	static constexpr int32 RAN_MSG_GCTRL_INVEN_GRINDING_FB = RAN_NET_MSG_GCTRL + 502;  // 3503
	static constexpr int32 RAN_MSG_GCTRL_GET_CHARGEDITEM_FROMDB = RAN_NET_MSG_GCTRL + 579;    // 3580
	static constexpr int32 RAN_MSG_GCTRL_GET_CHARGEDITEM_FROMDB_FB = RAN_NET_MSG_GCTRL + 580; // 3581
	static constexpr int32 RAN_MSG_GCTRL_CHARGED_ITEM_GET = RAN_NET_MSG_GCTRL + 581;          // 3582
	static constexpr int32 RAN_MSG_GCTRL_CHARGED_ITEM_GET_FB = RAN_NET_MSG_GCTRL + 582;       // 3583
	static constexpr int32 RAN_MSG_GCTRL_CHARGED_ITEM_DEL = RAN_NET_MSG_GCTRL + 583;          // 3584
	static constexpr int32 RAN_MSG_GCTRL_REQ_QUEST_START_FB = RAN_NET_MSG_GCTRL + 647;        // 3648
	static constexpr int32 RAN_MSG_GCTRL_QUEST_PROG_GIVEUP = RAN_NET_MSG_GCTRL + 651;         // 3652
	static constexpr int32 RAN_MSG_GCTRL_QUEST_PROG_DEL = RAN_NET_MSG_GCTRL + 652;            // 3653
	static constexpr int32 RAN_MSG_GCTRL_QUEST_END_DEL = RAN_NET_MSG_GCTRL + 653;             // 3654
	static constexpr int32 RAN_MSG_GCTRL_QUEST_END_STREAM = RAN_NET_MSG_GCTRL + 654;          // 3655
	static constexpr int32 RAN_MSG_GCTRL_QUEST_PROG_STREAM = RAN_NET_MSG_GCTRL + 655;         // 3656
	static constexpr int32 RAN_MSG_GCTRL_QUEST_PROG_STEP_STREAM = RAN_NET_MSG_GCTRL + 656;    // 3657
	static constexpr int32 RAN_MSG_GCTRL_QUEST_PROG_NPCTALK = RAN_NET_MSG_GCTRL + 661;        // 3662
	static constexpr int32 RAN_MSG_GCTRL_QUEST_PROG_NPCTALK_FB = RAN_NET_MSG_GCTRL + 662;     // 3663
	static constexpr int32 RAN_MSG_GCTRL_QUEST_PROG_MOBKILL = RAN_NET_MSG_GCTRL + 663;        // 3664
	static constexpr int32 RAN_MSG_GCTRL_QUEST_PARTY_PROG_MOBKILL = RAN_NET_MSG_GCTRL + 664;  // 3665
	static constexpr int32 RAN_MSG_GCTRL_QUEST_PROG_QITEM = RAN_NET_MSG_GCTRL + 665;          // 3666
	static constexpr int32 RAN_MSG_GCTRL_QUEST_PARTY_PROG_QITEM = RAN_NET_MSG_GCTRL + 666;    // 3667
	static constexpr int32 RAN_MSG_GCTRL_QUEST_PROG_REACHZONE = RAN_NET_MSG_GCTRL + 667;      // 3668
	static constexpr int32 RAN_MSG_GCTRL_QUEST_COMPLETE_FB = RAN_NET_MSG_GCTRL + 673;         // 3674
	static constexpr int32 RAN_MSG_GCTRL_NPCSHOP_PURCHASE_MONEY = RAN_NET_MSG_GCTRL + 1606;   // 4607
	static constexpr int32 RAN_MSG_GCTRL_NPCSHOP_PURCHASE_MONEY_FB = RAN_NET_MSG_GCTRL + 1607;// 4608
	static constexpr int32 RAN_MSG_GCTRL_NPC_ITEM_EXCHANGE_TRADE = RAN_NET_MSG_GCTRL + 1672;  // 4673
	static constexpr int32 RAN_MSG_GCTRL_NPC_ITEM_EXCHANGE_TRADE_FB = RAN_NET_MSG_GCTRL + 1673;// 4674

	// Step 8 Protocol Opcodes (verified against Juver2010 s_NetMsgDefine.h)
	// Locker / Storage
	static constexpr int32 RAN_MSG_GCTRL_REQ_GETSTORAGE_FB = RAN_NET_MSG_GCTRL + 442;         // 3443
	static constexpr int32 RAN_MSG_GCTRL_REQ_GETSTORAGE_ITEM = RAN_NET_MSG_GCTRL + 443;       // 3444
	static constexpr int32 RAN_MSG_GCTRL_STORAGE_DEL_INSERT = RAN_NET_MSG_GCTRL + 451;        // 3452
	static constexpr int32 RAN_MSG_GCTRL_STORAGE_DRUG_UPDATE = RAN_NET_MSG_GCTRL + 452;       // 3453
	static constexpr int32 RAN_MSG_GCTRL_INVEN_STORAGEOPEN = RAN_NET_MSG_GCTRL + 566;         // 3567
	static constexpr int32 RAN_MSG_GCTRL_INVEN_STORAGEOPEN_FB = RAN_NET_MSG_GCTRL + 567;      // 3568
	static constexpr int32 RAN_MSG_GCTRL_INVEN_STORAGECLOSE = RAN_NET_MSG_GCTRL + 568;        // 3569
	static constexpr int32 RAN_MSG_GCTRL_STORAGE_ITEM_UPDATE = RAN_NET_MSG_GCTRL + 1260;      // 4261
	// Trade
	static constexpr int32 RAN_MSG_GCTRL_TRADE_ITEM_REMOVE = RAN_NET_MSG_GCTRL + 489;         // 3490
	static constexpr int32 RAN_MSG_GCTRL_TRADE_ITEM_REMOVE_TAR = RAN_NET_MSG_GCTRL + 490;     // 3491
	// Private Market
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_TITLE_FB = RAN_NET_MSG_GCTRL + 702;          // 3703
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_REGITEM_FB = RAN_NET_MSG_GCTRL + 704;        // 3705
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_DISITEM_FB = RAN_NET_MSG_GCTRL + 706;        // 3707
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_OPEN_FB = RAN_NET_MSG_GCTRL + 708;           // 3709
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_BUY_FB = RAN_NET_MSG_GCTRL + 714;            // 3715
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_ITEM_UPDATE_BRD = RAN_NET_MSG_GCTRL + 717;   // 3718
	// Party
	static constexpr int32 RAN_MSG_GCTRL_PARTY_AUTHORITY = RAN_NET_MSG_GCTRL + 469;           // 3470
	static constexpr int32 RAN_MSG_GCTRL_PARTY_MBR_MOVEMAP = RAN_NET_MSG_GCTRL + 473;         // 3474
	static constexpr int32 RAN_MSG_GCTRL_PARTY_MBR_POS = RAN_NET_MSG_GCTRL + 475;             // 3476
	static constexpr int32 RAN_MSG_GCTRL_PARTY_MASTER_RENEW = RAN_NET_MSG_GCTRL + 478;        // 3479
	static constexpr int32 RAN_MSG_GCTRL_PARTY_OPTIONTOPARTY = RAN_NET_MSG_GCTRL + 635;       // 3636
	// Club
	static constexpr int32 RAN_MSG_GCTRL_CLUB_DISSOLUTION_FB = RAN_NET_MSG_GCTRL + 727;       // 3728
	static constexpr int32 RAN_MSG_GCTRL_CLUB_DEL_2CLT = RAN_NET_MSG_GCTRL + 729;             // 3730
	static constexpr int32 RAN_MSG_GCTRL_CLUB_INFO_BRD = RAN_NET_MSG_GCTRL + 735;             // 3736
	static constexpr int32 RAN_MSG_GCTRL_CLUB_INFO_MARK_BRD = RAN_NET_MSG_GCTRL + 736;        // 3737
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MARK_INFO = RAN_NET_MSG_GCTRL + 740;            // 3741
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MARK_INFO_FB = RAN_NET_MSG_GCTRL + 741;         // 3742
	static constexpr int32 RAN_MSG_GCTRL_CLUB_NOTICE_FB = RAN_NET_MSG_GCTRL + 822;            // 3823
	static constexpr int32 RAN_MSG_GCTRL_CLUB_NOTICE_CLT = RAN_NET_MSG_GCTRL + 824;           // 3825
	// Vehicles
	static constexpr int32 RAN_MSG_GCTRL_ACTIVE_VEHICLE_FB = RAN_NET_MSG_GCTRL + 1421;        // 4422
	static constexpr int32 RAN_MSG_GCTRL_GET_VEHICLE_FB = RAN_NET_MSG_GCTRL + 1424;           // 4425
	static constexpr int32 RAN_MSG_GCTRL_GET_VEHICLE_BRD = RAN_NET_MSG_GCTRL + 1425;          // 4426
	// Auto-Loot Pets
	static constexpr int32 RAN_MSG_PET_DROPPET = RAN_NET_MSG_GCTRL + 1030;                    // 4031
	static constexpr int32 RAN_MSG_PET_REQ_USECARD = RAN_NET_MSG_GCTRL + 1032;                // 4033
	static constexpr int32 RAN_MSG_PET_REQ_USECARD_FB = RAN_NET_MSG_GCTRL + 1033;             // 4034
	static constexpr int32 RAN_MSG_PET_REQ_UNUSECARD = RAN_NET_MSG_GCTRL + 1034;              // 4035
	static constexpr int32 RAN_MSG_PET_REQ_UNUSECARD_FB = RAN_NET_MSG_GCTRL + 1035;           // 4036
	static constexpr int32 RAN_MSG_PET_REQ_GOTO = RAN_NET_MSG_GCTRL + 1053;                   // 4054
	static constexpr int32 RAN_MSG_PET_REQ_STOP = RAN_NET_MSG_GCTRL + 1054;                   // 4055
	static constexpr int32 RAN_MSG_PET_GETRIGHTOFITEM_A = RAN_NET_MSG_GCTRL + 1153;           // 4154
	static constexpr int32 RAN_MSG_PET_GETRIGHTOFITEM_A_FB = RAN_NET_MSG_GCTRL + 1154;        // 4155
	static constexpr int32 RAN_MSG_PET_GETRIGHTOFITEM_B = RAN_NET_MSG_GCTRL + 1155;           // 4156
	static constexpr int32 RAN_MSG_PET_GETRIGHTOFITEM_B_FB = RAN_NET_MSG_GCTRL + 1156;        // 4157
	// Tyranny
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_STATE_REGISTER = RAN_NET_MSG_GCTRL + 1630;   // 4631
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_STATE_BATTLE = RAN_NET_MSG_GCTRL + 1631;     // 4632
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_STATE_REWARD = RAN_NET_MSG_GCTRL + 1632;     // 4633
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_STATE_ENDED = RAN_NET_MSG_GCTRL + 1633;      // 4634
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_TOBATTLE_TIME = RAN_NET_MSG_GCTRL + 1634;    // 4635
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2FC_NEXTSCHED = RAN_NET_MSG_GCTRL + 1635;       // 4636
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_BATTLEINFO_PC = RAN_NET_MSG_GCTRL + 1637;    // 4638
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_REGISTER_FB = RAN_NET_MSG_GCTRL + 1639;      // 4640
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_QUEUE_MOVED = RAN_NET_MSG_GCTRL + 1640;      // 4641
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_QUEUE_UPDATE = RAN_NET_MSG_GCTRL + 1641;     // 4642
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_REJOIN_REQ = RAN_NET_MSG_GCTRL + 1643;       // 4644 (C2A_REJOIN_REQ)
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_REJOIN_FB = RAN_NET_MSG_GCTRL + 1644;        // 4645
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_C2A_MAPEXIT_REQ = RAN_NET_MSG_GCTRL + 1645;      // 4646
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_F2C_TOWER_CAPTURE = RAN_NET_MSG_GCTRL + 1649;    // 4650
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_C2A_TOWER_INFO_REQ = RAN_NET_MSG_GCTRL + 1650;   // 4651
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_TOWER_INFO = RAN_NET_MSG_GCTRL + 1651;       // 4652
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_F2A_TOWER_SCORE = RAN_NET_MSG_GCTRL + 1652;      // 4653
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_F2C_TOWER_WINNER = RAN_NET_MSG_GCTRL + 1654;     // 4655
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_C2F_REVIVE_REQ = RAN_NET_MSG_GCTRL + 1655;       // 4656
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_F2C_RANKING_UPDATE = RAN_NET_MSG_GCTRL + 1656;   // 4657
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_F2C_RANKING_END = RAN_NET_MSG_GCTRL + 1657;      // 4658
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_RANKINFO_PC = RAN_NET_MSG_GCTRL + 1659;      // 4660
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_C2A_LATE_JOIN_REQ = RAN_NET_MSG_GCTRL + 1664;    // 4665
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_A2C_LATE_JOIN_FB = RAN_NET_MSG_GCTRL + 1665;     // 4666
	// Tyranny mini-rankings & guild capture
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_RANK_POINT_UPDATE = RAN_NET_MSG_GCTRL + 1716;    // 4717
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_MYRANK_UPDATE = RAN_NET_MSG_GCTRL + 1717;        // 4718
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_RANKING_UPDATE = RAN_NET_MSG_GCTRL + 1718;       // 4719
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_C2F_RANKING_REQ = RAN_NET_MSG_GCTRL + 1719;      // 4720
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_MYRANK_RESU_UPDATE = RAN_NET_MSG_GCTRL + 1720;   // 4721
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_RANKING_RESU_UPDATE = RAN_NET_MSG_GCTRL + 1721;  // 4722
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_C2F_RANKING_RESU_REQ = RAN_NET_MSG_GCTRL + 1722; // 4723
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_CLUB_RANK_POINT_UPDATE = RAN_NET_MSG_GCTRL + 1723; // 4724
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_CLUB_MYRANK_UPDATE = RAN_NET_MSG_GCTRL + 1724;   // 4725
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_CLUB_RANKING_UPDATE = RAN_NET_MSG_GCTRL + 1725;  // 4726
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_C2F_CLUB_RANKING_REQ = RAN_NET_MSG_GCTRL + 1726; // 4727
	static constexpr int32 RAN_MSG_GCTRL_TYRANNY_F2C_GUILD_TOWER_CAPTURE = RAN_NET_MSG_GCTRL + 2721; // 5722
	// Club War
	static constexpr int32 RAN_MSG_GCTRL_CLUBWAR_MYRANK_RESU_UPDATE = RAN_NET_MSG_GCTRL + 1231;   // 4232
	static constexpr int32 RAN_MSG_GCTRL_CLUBWAR_RANKING_RESU_UPDATE = RAN_NET_MSG_GCTRL + 1232;  // 4233
	static constexpr int32 RAN_MSG_GCTRL_CLUBWAR_C2F_RANKING_RESU_REQ = RAN_NET_MSG_GCTRL + 1233; // 4234
	static constexpr int32 RAN_MSG_GCTRL_CLUBWAR_CLUB_RANK_POINT_UPDATE = RAN_NET_MSG_GCTRL + 1234; // 4235
	static constexpr int32 RAN_MSG_GCTRL_CLUBWAR_CLUB_MYRANK_UPDATE = RAN_NET_MSG_GCTRL + 1235;   // 4236
	static constexpr int32 RAN_MSG_GCTRL_CLUBWAR_CLUB_RANKING_UPDATE = RAN_NET_MSG_GCTRL + 1236;  // 4237
	static constexpr int32 RAN_MSG_GCTRL_CLUBWAR_C2F_CLUB_RANKING_REQ = RAN_NET_MSG_GCTRL + 1237; // 4238
	static constexpr int32 RAN_MSG_GCTRL_CLUBWAR_RANK_POINT_UPDATE = RAN_NET_MSG_GCTRL + 1727;    // 4728
	static constexpr int32 RAN_MSG_GCTRL_CLUBWAR_MYRANK_UPDATE = RAN_NET_MSG_GCTRL + 1728;        // 4729
	static constexpr int32 RAN_MSG_GCTRL_CLUBWAR_RANKING_UPDATE = RAN_NET_MSG_GCTRL + 1729;       // 4730
	static constexpr int32 RAN_MSG_GCTRL_CLUBWAR_C2F_RANKING_REQ = RAN_NET_MSG_GCTRL + 1730;      // 4731

	// Phase B (v4.4.0) M1B Protocol Opcodes (verified against Juver2010 s_NetMsgDefine.h)
	static constexpr int32 RAN_MSG_LOBBY_CLUB_ALLIANCE = RAN_NET_MSG_LOBBY + 401;                 // 2452
	static constexpr int32 RAN_MSG_REQ_FRIENDDEL = RAN_NET_MSG_GCTRL + 55;                        // 3056
	static constexpr int32 RAN_MSG_REQ_FRIENDDEL_FB = RAN_NET_MSG_GCTRL + 56;                     // 3057
	static constexpr int32 RAN_MSG_REQ_FRIENDBLOCK = RAN_NET_MSG_GCTRL + 59;                      // 3060
	static constexpr int32 RAN_MSG_REQ_FRIENDBLOCK_FB = RAN_NET_MSG_GCTRL + 60;                   // 3061
	static constexpr int32 RAN_MSG_GCTRL_REQ_INVEN_EX_HOLD = RAN_NET_MSG_GCTRL + 304;             // 3305
	static constexpr int32 RAN_MSG_GCTRL_REQ_SLOT_EX_HOLD = RAN_NET_MSG_GCTRL + 306;              // 3307
	static constexpr int32 RAN_MSG_GCTRL_REQ_HOLD_TO_FIELD = RAN_NET_MSG_GCTRL + 307;             // 3308
	static constexpr int32 RAN_MSG_GCTRL_PUTON_CHANGE = RAN_NET_MSG_GCTRL + 314;                  // 3315
	static constexpr int32 RAN_MSG_GCTRL_REQ_SLOT_CHANGE = RAN_NET_MSG_GCTRL + 317;               // 3318
	static constexpr int32 RAN_MSG_GCTRL_REQ_STORAGE_EX_HOLD = RAN_NET_MSG_GCTRL + 447;           // 3448
	static constexpr int32 RAN_MSG_GCTRL_INVEN_BOXOPEN = RAN_NET_MSG_GCTRL + 496;                 // 3497
	static constexpr int32 RAN_MSG_GCTRL_INVEN_BOXOPEN_FB = RAN_NET_MSG_GCTRL + 497;              // 3498
	static constexpr int32 RAN_MSG_GCTRL_INVEN_DISGUISE = RAN_NET_MSG_GCTRL + 498;                // 3499
	static constexpr int32 RAN_MSG_GCTRL_INVEN_DISGUISE_FB = RAN_NET_MSG_GCTRL + 499;             // 3500
	static constexpr int32 RAN_MSG_GCTRL_INVEN_CLEANSER = RAN_NET_MSG_GCTRL + 551;                // 3552
	static constexpr int32 RAN_MSG_GCTRL_INVEN_CLEANSER_FB = RAN_NET_MSG_GCTRL + 552;             // 3553
	static constexpr int32 RAN_MSG_GCTRL_INVEN_RESET_SKST = RAN_NET_MSG_GCTRL + 554;              // 3555
	static constexpr int32 RAN_MSG_GCTRL_INVEN_RESET_SKST_FB = RAN_NET_MSG_GCTRL + 555;           // 3556
	static constexpr int32 RAN_MSG_GCTRL_INVEN_RANDOMBOXOPEN = RAN_NET_MSG_GCTRL + 585;           // 3586
	static constexpr int32 RAN_MSG_GCTRL_INVEN_RANDOMBOXOPEN_FB = RAN_NET_MSG_GCTRL + 586;        // 3587
	static constexpr int32 RAN_MSG_GCTRL_PARTY_CHANGEOPTION = RAN_NET_MSG_GCTRL + 634;            // 3635
	static constexpr int32 RAN_MSG_GCTRL_CLUB_INFO_NICK_BRD = RAN_NET_MSG_GCTRL + 737;            // 3738
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_DEL = RAN_NET_MSG_GCTRL + 761;               // 3762
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_DEL_2CLT = RAN_NET_MSG_GCTRL + 763;          // 3764
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_DEL_FB = RAN_NET_MSG_GCTRL + 764;            // 3765
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_NICK = RAN_NET_MSG_GCTRL + 765;              // 3766
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_NICK_FB = RAN_NET_MSG_GCTRL + 766;           // 3767
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_STATE = RAN_NET_MSG_GCTRL + 767;             // 3768
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_POS = RAN_NET_MSG_GCTRL + 768;               // 3769
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_REQ = RAN_NET_MSG_GCTRL + 831;             // 3832
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_REQ_ASK = RAN_NET_MSG_GCTRL + 832;         // 3833
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_REQ_ANS = RAN_NET_MSG_GCTRL + 833;         // 3834
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_REQ_FB = RAN_NET_MSG_GCTRL + 834;          // 3835
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_ADD_CLT = RAN_NET_MSG_GCTRL + 838;         // 3839
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_DEL_REQ = RAN_NET_MSG_GCTRL + 839;         // 3840
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_DEL_FB = RAN_NET_MSG_GCTRL + 840;          // 3841
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_SEC_REQ = RAN_NET_MSG_GCTRL + 841;         // 3842
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_SEC_FB = RAN_NET_MSG_GCTRL + 842;          // 3843
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_DEL_CLT = RAN_NET_MSG_GCTRL + 844;         // 3845
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_DIS_REQ = RAN_NET_MSG_GCTRL + 845;         // 3846
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_DIS_FB = RAN_NET_MSG_GCTRL + 846;          // 3847
	static constexpr int32 RAN_MSG_GCTRL_CLUB_ALLIANCE_DIS_CLT = RAN_NET_MSG_GCTRL + 848;         // 3849
	static constexpr int32 RAN_MSG_PET_REQ_GIVEFOOD = RAN_NET_MSG_GCTRL + 1058;                   // 4059
	static constexpr int32 RAN_MSG_PET_REQ_GIVEFOOD_FB = RAN_NET_MSG_GCTRL + 1059;                // 4060
	static constexpr int32 RAN_MSG_VEHICLE_REQ_GIVE_BATTERY = RAN_NET_MSG_GCTRL + 1443;           // 4444
	static constexpr int32 RAN_MSG_VEHICLE_REQ_GIVE_BATTERY_FB = RAN_NET_MSG_GCTRL + 1444;        // 4445
	static constexpr int32 RAN_MSG_GCTRL_CLUB_AUTHORITY_REQ = RAN_NET_MSG_GCTRL + 1577;           // 4578
	static constexpr int32 RAN_MSG_GCTRL_CLUB_AUTHORITY_REQ_ASK = RAN_NET_MSG_GCTRL + 1578;       // 4579
	static constexpr int32 RAN_MSG_GCTRL_CLUB_AUTHORITY_REQ_ANS = RAN_NET_MSG_GCTRL + 1579;       // 4580
	static constexpr int32 RAN_MSG_GCTRL_CLUB_AUTHORITY_REQ_FB = RAN_NET_MSG_GCTRL + 1580;        // 4581
	static constexpr int32 RAN_MSG_GCTRL_CLUB_AUTHORITY_CLT = RAN_NET_MSG_GCTRL + 1581;           // 4582

	// v4.9.4 Club Storage & Submaster Opcodes (verified against Juver2010 s_NetMsgDefine.h)
	static constexpr int32 RAN_MSG_GCTRL_CLUB_GETSTORAGE = RAN_NET_MSG_GCTRL + 795;               // 3796
	static constexpr int32 RAN_MSG_GCTRL_CLUB_GETSTORAGE_FB = RAN_NET_MSG_GCTRL + 796;            // 3797
	static constexpr int32 RAN_MSG_GCTRL_CLUB_GETSTORAGE_ITEM = RAN_NET_MSG_GCTRL + 797;          // 3798
	static constexpr int32 RAN_MSG_GCTRL_CLUB_STORAGE_TO_HOLD = RAN_NET_MSG_GCTRL + 798;          // 3799
	static constexpr int32 RAN_MSG_GCTRL_CLUB_STORAGE_EX_HOLD = RAN_NET_MSG_GCTRL + 799;          // 3800
	static constexpr int32 RAN_MSG_GCTRL_CLUB_HOLD_TO_STORAGE = RAN_NET_MSG_GCTRL + 800;          // 3801
	static constexpr int32 RAN_MSG_GCTRL_CLUB_STORAGE_SPLIT = RAN_NET_MSG_GCTRL + 801;            // 3802
	static constexpr int32 RAN_MSG_GCTRL_CLUB_STORAGE_SAVE_MONEY = RAN_NET_MSG_GCTRL + 802;       // 3803
	static constexpr int32 RAN_MSG_GCTRL_CLUB_STORAGE_DRAW_MONEY = RAN_NET_MSG_GCTRL + 803;       // 3804
	static constexpr int32 RAN_MSG_GCTRL_CLUB_STORAGE_INSERT = RAN_NET_MSG_GCTRL + 804;           // 3805
	static constexpr int32 RAN_MSG_GCTRL_CLUB_STORAGE_DELETE = RAN_NET_MSG_GCTRL + 805;           // 3806
	static constexpr int32 RAN_MSG_GCTRL_CLUB_STORAGE_DEL_INS = RAN_NET_MSG_GCTRL + 806;          // 3807
	static constexpr int32 RAN_MSG_GCTRL_CLUB_STORAGE_UPDATE_ITEM = RAN_NET_MSG_GCTRL + 807;      // 3808
	static constexpr int32 RAN_MSG_GCTRL_CLUB_STORAGE_UPDATE_MONEY = RAN_NET_MSG_GCTRL + 808;     // 3809
	static constexpr int32 RAN_MSG_GCTRL_CLUB_STORAGE_RESET = RAN_NET_MSG_GCTRL + 811;            // 3812
	static constexpr int32 RAN_MSG_GCTRL_CLUB_SUBMASTER = RAN_NET_MSG_GCTRL + 825;                // 3826
	static constexpr int32 RAN_MSG_GCTRL_CLUB_SUBMASTER_FB = RAN_NET_MSG_GCTRL + 826;             // 3827
	static constexpr int32 RAN_MSG_GCTRL_CLUB_SUBMASTER_BRD = RAN_NET_MSG_GCTRL + 827;            // 3828

	// Phase E (v4.7.0) Protocol Opcodes (verified against Juver2010 s_NetMsgDefine.h)
	static constexpr int32 RAN_MSG_GCTRL_REQ_LEVELUP_FB = RAN_NET_MSG_GCTRL + 383;                // 3384
	static constexpr int32 RAN_MSG_GCTRL_REQ_TAXI = RAN_NET_MSG_GCTRL + 1548;                     // 4549
	static constexpr int32 RAN_MSG_GCTRL_REQ_TAXI_FB = RAN_NET_MSG_GCTRL + 1549;                  // 4550

	// =========================================================================
	// Phase G Protocol Opcodes (verified against Juver2010 s_NetMsgDefine.h)
	// =========================================================================

	// Lobby Join Follow-up Packets
	static constexpr int32 RAN_MSG_LOBBY_CHAR_ACTIVITY_PROG = RAN_NET_MSG_LOBBY + 436;            // 2487
	static constexpr int32 RAN_MSG_LOBBY_CHAR_ACTIVITY_DONE = RAN_NET_MSG_LOBBY + 437;            // 2488
	static constexpr int32 RAN_MSG_LOBBY_CHAR_INFO_PERSONAL_LOCK = RAN_NET_MSG_LOBBY + 500;       // 2551
	static constexpr int32 RAN_MSG_LOBBY_CHAR_INFO_PK_COMBO_COUNT = RAN_NET_MSG_LOBBY + 501;      // 2552
	static constexpr int32 RAN_MSG_LOBBY_CHAR_DAILYLOGIN_DATA = RAN_NET_MSG_LOBBY + 534;          // 2585
	static constexpr int32 RAN_MSG_LOBBY_CHAR_CODEX_PROG = RAN_NET_MSG_LOBBY + 535;               // 2586
	static constexpr int32 RAN_MSG_LOBBY_CHAR_CODEX_DONE = RAN_NET_MSG_LOBBY + 536;               // 2587
	static constexpr int32 RAN_MSG_LOBBY_CHAR_BATTLEPASS_PROG = RAN_NET_MSG_LOBBY + 537;          // 2588
	static constexpr int32 RAN_MSG_LOBBY_CHAR_BATTLEPASS_DONE = RAN_NET_MSG_LOBBY + 538;          // 2589
	static constexpr int32 RAN_MSG_LOBBY_CHAR_BATTLEPASS_REWARD_DATA = RAN_NET_MSG_LOBBY + 539;   // 2590

	// SkillHold Active Buff Sync & TransformSkinSet
	static constexpr int32 RAN_MSG_GCTRL_SKILLHOLD_BRD = RAN_NET_MSG_GCTRL + 415;                 // 3416
	static constexpr int32 RAN_MSG_GCTRL_SKILLHOLD_RS_BRD = RAN_NET_MSG_GCTRL + 419;              // 3420
	static constexpr int32 RAN_MSG_GCTRL_SKILLHOLDEX_BRD = RAN_NET_MSG_GCTRL + 420;               // 3421

	// Platinum Buff
	static constexpr int32 RAN_MSG_GCTRL_PLATINUM_BUFF = RAN_NET_MSG_GCTRL + 1238;                // 4239
	static constexpr int32 RAN_MSG_GCTRL_PLATINUM_BUFF_FB = RAN_NET_MSG_GCTRL + 1239;             // 4240

	// Shop Item Search
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_SEARCH_ITEM = RAN_NET_MSG_GCTRL + 1500;          // 4501
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_SEARCH_ITEM_RESULT = RAN_NET_MSG_GCTRL + 1501;   // 4502
	static constexpr int32 RAN_MSG_GCTRL_PMARKET_SEARCH_ITEM_RESULT_REQ = RAN_NET_MSG_GCTRL + 1502; // 4503

	// Currency, Contribution, PlayTime & RetrievePoints Live Updates
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_CONTRIBUTION_POINT = RAN_NET_MSG_GCTRL + 1616;    // 4617
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_WAR_CHIPS = RAN_NET_MSG_GCTRL + 1920;             // 4921
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_GAME_POINTS = RAN_NET_MSG_GCTRL + 1921;           // 4922
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_PLAY_TIME = RAN_NET_MSG_GCTRL + 2061;             // 5062
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_PLAY_POINT = RAN_NET_MSG_GCTRL + 2062;            // 5063
	static constexpr int32 RAN_MSG_RETRIEVE_POINTS = RAN_NET_MSG_GCTRL + 2767;                    // 5768
	static constexpr int32 RAN_MSG_RETRIEVE_POINTS_FB = RAN_NET_MSG_GCTRL + 2768;                 // 5769

	// Activity & Badges
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_ACTIVITY_POINT = RAN_NET_MSG_GCTRL + 1617;        // 4618
	static constexpr int32 RAN_MSG_GCTRL_ACTIVITY_COMPLETE_BRD = RAN_NET_MSG_GCTRL + 1677;        // 4678
	static constexpr int32 RAN_MSG_GCTRL_ACTIVITY_UPDATE = RAN_NET_MSG_GCTRL + 1678;              // 4679
	static constexpr int32 RAN_MSG_GCTRL_ACTIVITY_COMPLETE = RAN_NET_MSG_GCTRL + 1679;            // 4680
	static constexpr int32 RAN_MSG_GCTRL_ACTIVITY_NOTIFY_CLIENT = RAN_NET_MSG_GCTRL + 1681;       // 4682
	static constexpr int32 RAN_MSG_GCTRL_CHARACTER_BADGE_CHANGE = RAN_NET_MSG_GCTRL + 1682;       // 4683
	static constexpr int32 RAN_MSG_GCTRL_CHARACTER_BADGE_CHANGE_FB = RAN_NET_MSG_GCTRL + 1683;    // 4684
	static constexpr int32 RAN_MSG_GCTRL_CHARACTER_BADGE_CHANGE_BRD = RAN_NET_MSG_GCTRL + 1684;   // 4685

	// Item Mix / Compound
	static constexpr int32 RAN_MSG_GCTRL_ITEM_COMPOUND_START = RAN_NET_MSG_GCTRL + 1674;          // 4675
	static constexpr int32 RAN_MSG_GCTRL_ITEM_COMPOUND_START_FB = RAN_NET_MSG_GCTRL + 1675;       // 4676
	static constexpr int32 RAN_MSG_GCTRL_ITEM_COMPOUND_PROCESS_FB = RAN_NET_MSG_GCTRL + 1676;     // 4677

	// Inventory Sort & Manual Buff Remove
	static constexpr int32 RAN_MSG_GCTRL_INVEN_ITEM_SORT = RAN_NET_MSG_GCTRL + 1852;              // 4853
	static constexpr int32 RAN_MSG_GCTRL_INVEN_ITEM_SORT_FB = RAN_NET_MSG_GCTRL + 1853;           // 4854
	static constexpr int32 RAN_MSG_GCTRL_INVEN_ITEM_SORT_UPDATE = RAN_NET_MSG_GCTRL + 1854;       // 4855
	static constexpr int32 RAN_MSG_GCTRL_BUFF_REMOVE = RAN_NET_MSG_GCTRL + 1855;                  // 4856

	// Currency & Contribution Shops
	static constexpr int32 RAN_MSG_GCTRL_CURRENCY_SHOP_PURCHASE = RAN_NET_MSG_GCTRL + 1925;       // 4926
	static constexpr int32 RAN_MSG_GCTRL_CURRENCY_SHOP_PURCHASE_FB = RAN_NET_MSG_GCTRL + 1926;    // 4927
	static constexpr int32 RAN_MSG_GCTRL_NPC_CONTRIBUTION_SHOP_PURCHASE = RAN_NET_MSG_GCTRL + 2345; // 5346
	static constexpr int32 RAN_MSG_GCTRL_NPC_CONTRIBUTION_SHOP_PURCHASE_FB = RAN_NET_MSG_GCTRL + 2346; // 5347

	// Personal Lock
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_REQUEST = RAN_NET_MSG_GCTRL + 1935;        // 4936
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_REQUEST_FB = RAN_NET_MSG_GCTRL + 1936;     // 4937
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_CREATE_PIN = RAN_NET_MSG_GCTRL + 1937;     // 4938
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_CREATE_PIN_FB = RAN_NET_MSG_GCTRL + 1938;  // 4939
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_INPUT_PIN = RAN_NET_MSG_GCTRL + 1939;      // 4940
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_INPUT_PIN_FB = RAN_NET_MSG_GCTRL + 1940;   // 4941
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_RESET_PIN = RAN_NET_MSG_GCTRL + 1941;      // 4942
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_RESET_PIN_FB = RAN_NET_MSG_GCTRL + 1942;   // 4943
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_CHANGE_PIN = RAN_NET_MSG_GCTRL + 1943;     // 4944
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_CHANGE_PIN_FB = RAN_NET_MSG_GCTRL + 1944;  // 4945
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_RECOVER_PIN = RAN_NET_MSG_GCTRL + 1945;    // 4946
	static constexpr int32 RAN_MSG_GCTRL_PERSONAL_LOCK_RECOVER_PIN_FB = RAN_NET_MSG_GCTRL + 1946; // 4947

	// Party Finder
	static constexpr int32 RAN_MSG_GCTRL_PARTY_FINDER_SEARCH = RAN_NET_MSG_GCTRL + 1950;          // 4951
	static constexpr int32 RAN_MSG_GCTRL_PARTY_FINDER_SEARCH_FB = RAN_NET_MSG_GCTRL + 1951;       // 4952
	static constexpr int32 RAN_MSG_GCTRL_PARTY_FINDER_RESULT_UPDATE = RAN_NET_MSG_GCTRL + 1952;   // 4953
	static constexpr int32 RAN_MSG_GCTRL_PARTY_FINDER_RESULT_DONE = RAN_NET_MSG_GCTRL + 1953;     // 4954
	static constexpr int32 RAN_MSG_GCTRL_PARTY_FINDER_JOIN = RAN_NET_MSG_GCTRL + 1954;            // 4955
	static constexpr int32 RAN_MSG_GCTRL_PARTY_FINDER_JOIN_FB = RAN_NET_MSG_GCTRL + 1955;         // 4956
	static constexpr int32 RAN_MSG_GCTRL_PARTY_FINDER_QUESTION = RAN_NET_MSG_GCTRL + 1956;        // 4957
	static constexpr int32 RAN_MSG_GCTRL_PARTY_FINDER_REPLY = RAN_NET_MSG_GCTRL + 1957;           // 4958

	// PK Combo & Enchant & Chaos Machine & Currency Point Updates
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_PK_COMBO = RAN_NET_MSG_GCTRL + 2070;              // 5071
	static constexpr int32 RAN_MSG_GCTRL_INVEN_CHAOS_MACHINE = RAN_NET_MSG_GCTRL + 2220;          // 5221
	static constexpr int32 RAN_MSG_GCTRL_INVEN_CHAOS_MACHINE_FB = RAN_NET_MSG_GCTRL + 2221;       // 5222
	static constexpr int32 RAN_MSG_GCTRL_REQ_PURCHASE_SKILL = RAN_NET_MSG_GCTRL + 2366;           // 5367
	static constexpr int32 RAN_MSG_GCTRL_REQ_PURCHASE_SKILL_FB = RAN_NET_MSG_GCTRL + 2367;        // 5368
	static constexpr int32 RAN_MSG_ENCHANT_NOTIFY_CLIENT = RAN_NET_MSG_GCTRL + 2371;              // 5372
	static constexpr int32 RAN_MSG_COMBO_WHORE_NOTIFY_CLIENT = RAN_NET_MSG_GCTRL + 2373;          // 5374

	// AutoPotion & Legacy AutoPilot
	static constexpr int32 RAN_MSG_GCTRL_REQ_AUTO_POTION = RAN_NET_MSG_GCTRL + 2380;              // 5381
	static constexpr int32 RAN_MSG_GCTRL_REQ_AUTO_POTION_FB = RAN_NET_MSG_GCTRL + 2381;           // 5382
	static constexpr int32 RAN_MSG_GCTRL_REQ_AUTO_PILOT_SET = RAN_NET_MSG_GCTRL + 2385;           // 5386
	static constexpr int32 RAN_MSG_GCTRL_REQ_AUTO_PILOT_SET_FB = RAN_NET_MSG_GCTRL + 2386;        // 5387
	static constexpr int32 RAN_MSG_GCTRL_REQ_AUTO_PILOT_RESET = RAN_NET_MSG_GCTRL + 2387;         // 5388
	static constexpr int32 RAN_MSG_GCTRL_REQ_AUTO_PILOT_RESET_FB = RAN_NET_MSG_GCTRL + 2388;      // 5389

	// Party BattleGrounds (PBG)
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2FC_STATE_REGISTER = RAN_NET_MSG_GCTRL + 2500;  // 5501
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2FC_STATE_BATTLE = RAN_NET_MSG_GCTRL + 2501;    // 5502
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2FC_STATE_REWARD = RAN_NET_MSG_GCTRL + 2502;    // 5503
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2FC_STATE_ENDED = RAN_NET_MSG_GCTRL + 2503;     // 5504
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2C_TOBATTLE_TIME = RAN_NET_MSG_GCTRL + 2504;    // 5505
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2FC_NEXTSCHED = RAN_NET_MSG_GCTRL + 2505;       // 5506
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2C_BATTLEINFO_PC = RAN_NET_MSG_GCTRL + 2507;    // 5508
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_C2A_REGISTER_REQ = RAN_NET_MSG_GCTRL + 2508;     // 5509
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2C_REGISTER_FB = RAN_NET_MSG_GCTRL + 2509;      // 5510
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_C2A_REJOIN_REQ = RAN_NET_MSG_GCTRL + 2510;       // 5511
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2C_REJOIN_FB = RAN_NET_MSG_GCTRL + 2511;        // 5512
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2C_QUEUE_MOVED = RAN_NET_MSG_GCTRL + 2512;      // 5513
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2C_QUEUE_UPDATE = RAN_NET_MSG_GCTRL + 2513;     // 5514
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_F2C_PLAYER_SCORE_UPDATE = RAN_NET_MSG_GCTRL + 2516; // 5517
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_C2F_PLAYER_SCORE_INFO_REQ = RAN_NET_MSG_GCTRL + 2517; // 5518
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_C2AF_REVIVE_REQ = RAN_NET_MSG_GCTRL + 2518;      // 5519
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_F2AC_REVIVE_REQ_FB = RAN_NET_MSG_GCTRL + 2519;   // 5520
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_F2C_RANKING_UPDATE = RAN_NET_MSG_GCTRL + 2522;   // 5523
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_F2C_RANKING_END = RAN_NET_MSG_GCTRL + 2523;      // 5524
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_A2C_RANKINFO_PC = RAN_NET_MSG_GCTRL + 2525;      // 5526
	static constexpr int32 RAN_MSG_GCTRL_PVP_PBG_C2A_MAPEXIT_REQ = RAN_NET_MSG_GCTRL + 2526;      // 5527

	// Gacha, Daily Login, Boss Viewer
	static constexpr int32 RAN_MSG_GCTRL_OPEN_GACHA = RAN_NET_MSG_GCTRL + 2725;                   // 5726
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_CHA_PROMISE_POINTS = RAN_NET_MSG_GCTRL + 2726;    // 5727
	static constexpr int32 RAN_MSG_GCTRL_DAILYLOGIN_UPDATE = RAN_NET_MSG_GCTRL + 2727;            // 5728
	static constexpr int32 RAN_MSG_GCTRL_DAILYLOGIN_COMPLETE = RAN_NET_MSG_GCTRL + 2728;          // 5729
	static constexpr int32 RAN_MSG_GCTRL_DAILYLOGIN_COMPLETE_BRD = RAN_NET_MSG_GCTRL + 2729;      // 5730
	static constexpr int32 RAN_MSG_GCTRL_DAILYLOGIN_NOTIFY_CLIENT = RAN_NET_MSG_GCTRL + 2730;     // 5731
	static constexpr int32 RAN_MSG_GCTRL_REQ_DAILYLOGIN_REWARD_CLAIM = RAN_NET_MSG_GCTRL + 2731;  // 5732
	static constexpr int32 RAN_MSG_GCTRL_REQ_DAILYLOGIN_REWARD_CLAIM_FB = RAN_NET_MSG_GCTRL + 2732; // 5733
	static constexpr int32 RAN_MSG_GCTRL_BOSS_DETAIL_REQ = RAN_NET_MSG_GCTRL + 2733;              // 5734
	static constexpr int32 RAN_MSG_GCTRL_BOSS_DETAIL_FB = RAN_NET_MSG_GCTRL + 2734;               // 5735

	// Codex
	static constexpr int32 RAN_MSG_GCTRL_CODEX_COMPLETE_BRD = RAN_NET_MSG_GCTRL + 2735;           // 5736
	static constexpr int32 RAN_MSG_GCTRL_CODEX_UPDATE = RAN_NET_MSG_GCTRL + 2736;                 // 5737
	static constexpr int32 RAN_MSG_GCTRL_CODEX_COMPLETE = RAN_NET_MSG_GCTRL + 2737;               // 5738
	static constexpr int32 RAN_MSG_GCTRL_CODEX_NOTIFY_CLIENT = RAN_NET_MSG_GCTRL + 2739;          // 5740
	static constexpr int32 RAN_MSG_GCTRL_REGISTER_CODEX = RAN_NET_MSG_GCTRL + 2740;               // 5741
	static constexpr int32 RAN_MSG_GCTRL_REGISTER_CODEX_FB = RAN_NET_MSG_GCTRL + 2741;            // 5742

	// Battle Pass
	static constexpr int32 RAN_MSG_GCTRL_BATTLEPASS_UPDATE = RAN_NET_MSG_GCTRL + 2742;            // 5743
	static constexpr int32 RAN_MSG_GCTRL_BATTLEPASS_COMPLETE = RAN_NET_MSG_GCTRL + 2743;          // 5744
	static constexpr int32 RAN_MSG_GCTRL_BATTLEPASS_COMPLETE_BRD = RAN_NET_MSG_GCTRL + 2744;      // 5745
	static constexpr int32 RAN_MSG_GCTRL_BATTLEPASS_NOTIFY_CLIENT = RAN_NET_MSG_GCTRL + 2745;     // 5746
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_BATTLEPASS_EXP = RAN_NET_MSG_GCTRL + 2746;        // 5747
	static constexpr int32 RAN_MSG_GCTRL_UPDATE_BATTLEPASS_LEVEL = RAN_NET_MSG_GCTRL + 2747;      // 5748
	static constexpr int32 RAN_MSG_GCTRL_REQ_BATTLEPASS_REWARD_DATA = RAN_NET_MSG_GCTRL + 2748;   // 5749
	static constexpr int32 RAN_MSG_GCTRL_REQ_BATTLEPASS_REWARD_CLAIM = RAN_NET_MSG_GCTRL + 2749;  // 5750
	static constexpr int32 RAN_MSG_GCTRL_REQ_BATTLEPASS_REWARD_CLAIM_FB = RAN_NET_MSG_GCTRL + 2750; // 5751
	static constexpr int32 RAN_MSG_GCTRL_REQ_BATTLEPASS_PREMIUM_CARD = RAN_NET_MSG_GCTRL + 2751;  // 5752
	static constexpr int32 RAN_MSG_GCTRL_REQ_BATTLEPASS_PREMIUM_CARD_FB = RAN_NET_MSG_GCTRL + 2752; // 5753
	static constexpr int32 RAN_MSG_GCTRL_REQ_BATTLEPASS_LEVELUP_CARD = RAN_NET_MSG_GCTRL + 2753;  // 5754
	static constexpr int32 RAN_MSG_GCTRL_REQ_BATTLEPASS_LEVELUP_CARD_FB = RAN_NET_MSG_GCTRL + 2754; // 5755

	// Pandora's Box
	static constexpr int32 RAN_MSG_PANDORA_BOX_SETTING_INFO = RAN_NET_MSG_GCTRL + 2755;           // 5756
	static constexpr int32 RAN_MSG_PANDORA_BOX_OPEN_REQ = RAN_NET_MSG_GCTRL + 2756;               // 5757
	static constexpr int32 RAN_MSG_PANDORA_BOX_OPEN_FB = RAN_NET_MSG_GCTRL + 2757;                // 5758
	static constexpr int32 RAN_MSG_PANDORA_BOX_RESULT = RAN_NET_MSG_GCTRL + 2758;                 // 5759
	static constexpr int32 RAN_MSG_PANDORA_BOX_BUY_ITEM = RAN_NET_MSG_GCTRL + 2759;               // 5760
	static constexpr int32 RAN_MSG_PANDORA_BOX_BUY_ITEM_FB = RAN_NET_MSG_GCTRL + 2760;            // 5761
	static constexpr int32 RAN_MSG_PANDORA_BOX_REWARD_RARE_BRD = RAN_NET_MSG_GCTRL + 2761;        // 5762
	static constexpr int32 RAN_MSG_PANDORA_BOX_CLEAR_RESULTS_REQ = RAN_NET_MSG_GCTRL + 2762;      // 5763
	static constexpr int32 RAN_MSG_PANDORA_BOX_CLEAR_RESULTS_FB = RAN_NET_MSG_GCTRL + 2763;       // 5764

	// Nurse Self-Buff & AutoPilot (pack(4)) & GameItemShop (LIVESHOP_*)
	static constexpr int32 RAN_MSG_GCTRL_REQ_SELFBUFF_BA_ONLY = RAN_NET_MSG_GCTRL + 2809;         // 5810
	static constexpr int32 RAN_MSG_GCTRL_REQ_SELFBUFF_BA_ONLY_FB = RAN_NET_MSG_GCTRL + 2810;      // 5811
	static constexpr int32 RAN_MSG_GCTRL_REQ_SELFBUFF_FULL = RAN_NET_MSG_GCTRL + 2811;            // 5812
	static constexpr int32 RAN_MSG_GCTRL_REQ_SELFBUFF_FULL_FB = RAN_NET_MSG_GCTRL + 2812;         // 5813
	static constexpr int32 RAN_MSG_GCTRL_REQ_SELFBUFF_FULL_NO_BA = RAN_NET_MSG_GCTRL + 2813;      // 5814
	static constexpr int32 RAN_MSG_GCTRL_REQ_SELFBUFF_FULL_NO_BA_FB = RAN_NET_MSG_GCTRL + 2814;   // 5815
	static constexpr int32 RAN_MSG_GCTRL_AUTOBOT_CONFIG = RAN_NET_MSG_GCTRL + 2815;               // 5816
	static constexpr int32 RAN_MSG_GCTRL_AUTOBOT_STATE = RAN_NET_MSG_GCTRL + 2816;                // 5817
	static constexpr int32 RAN_MSG_GCTRL_LIVESHOP_OPEN = RAN_NET_MSG_GCTRL + 2821;                // 5822
	static constexpr int32 RAN_MSG_GCTRL_LIVESHOP_QUOTE = RAN_NET_MSG_GCTRL + 2822;               // 5823
	static constexpr int32 RAN_MSG_GCTRL_LIVESHOP_COMMIT = RAN_NET_MSG_GCTRL + 2823;              // 5824
	static constexpr int32 RAN_MSG_GCTRL_LIVESHOP_CATALOG = RAN_NET_MSG_GCTRL + 2824;             // 5825
	static constexpr int32 RAN_MSG_GCTRL_LIVESHOP_QUOTE_FB = RAN_NET_MSG_GCTRL + 2825;            // 5826
	static constexpr int32 RAN_MSG_GCTRL_LIVESHOP_COMMIT_FB = RAN_NET_MSG_GCTRL + 2826;           // 5827
	static constexpr int32 RAN_MSG_GCTRL_AUTOBOT_MARKER = RAN_NET_MSG_GCTRL + 2832;               // 5833
	static constexpr int32 RAN_MSG_GCTRL_LIVESHOP_RECOVER = RAN_NET_MSG_GCTRL + 2840;             // 5841
	static constexpr int32 RAN_MSG_GCTRL_LIVESHOP_RECEIPTS = RAN_NET_MSG_GCTRL + 2841;            // 5842

	// War of Emperium (WoE)
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2FC_STATE_REGISTER = RAN_NET_MSG_GCTRL + 3194;      // 6195
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2FC_STATE_BATTLE = RAN_NET_MSG_GCTRL + 3195;        // 6196
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2FC_STATE_REWARD = RAN_NET_MSG_GCTRL + 3196;        // 6197
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2FC_STATE_ENDED = RAN_NET_MSG_GCTRL + 3197;         // 6198
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2C_TOBATTLE_TIME = RAN_NET_MSG_GCTRL + 3198;        // 6199
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2FC_NEXTSCHED = RAN_NET_MSG_GCTRL + 3199;           // 6200
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2C_BATTLEINFO_PC = RAN_NET_MSG_GCTRL + 3201;        // 6202
	static constexpr int32 RAN_MSG_GCTRL_WOE_C2A_REGISTER_REQ = RAN_NET_MSG_GCTRL + 3202;         // 6203
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2C_REGISTER_FB = RAN_NET_MSG_GCTRL + 3203;          // 6204
	static constexpr int32 RAN_MSG_GCTRL_WOE_C2A_REJOIN_REQ = RAN_NET_MSG_GCTRL + 3207;           // 6208
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2C_REJOIN_FB = RAN_NET_MSG_GCTRL + 3208;            // 6209
	static constexpr int32 RAN_MSG_GCTRL_WOE_C2A_MAPEXIT_REQ = RAN_NET_MSG_GCTRL + 3209;          // 6210
	static constexpr int32 RAN_MSG_GCTRL_WOE_F2C_TOWER_CAPTURE = RAN_NET_MSG_GCTRL + 3213;        // 6214
	static constexpr int32 RAN_MSG_GCTRL_WOE_C2A_TOWER_INFO_REQ = RAN_NET_MSG_GCTRL + 3214;       // 6215
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2C_TOWER_INFO = RAN_NET_MSG_GCTRL + 3215;           // 6216
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2C_TOWER_WINNER = RAN_NET_MSG_GCTRL + 3218;         // 6219
	static constexpr int32 RAN_MSG_GCTRL_WOE_C2F_REVIVE_REQ = RAN_NET_MSG_GCTRL + 3219;           // 6220
	static constexpr int32 RAN_MSG_GCTRL_WOE_F2C_TOWER_WINNER = RAN_NET_MSG_GCTRL + 3220;         // 6221
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2C_RANKINFO_PC = RAN_NET_MSG_GCTRL + 3223;          // 6224
	static constexpr int32 RAN_MSG_WOE_RANKING_CLT = RAN_NET_MSG_GCTRL + 3249;                    // 6250
	static constexpr int32 RAN_MSG_GCTRL_WOE_GUILD_POINT_UPDATE = RAN_NET_MSG_GCTRL + 3252;       // 6253
	static constexpr int32 RAN_MSG_GCTRL_WOE_GUILD_MYRANK_UPDATE = RAN_NET_MSG_GCTRL + 3253;      // 6254
	static constexpr int32 RAN_MSG_GCTRL_WOE_GUILD_RANKING_UPDATE = RAN_NET_MSG_GCTRL + 3254;     // 6255
	static constexpr int32 RAN_MSG_GCTRL_WOE_GUILD_RANKING_REQ = RAN_NET_MSG_GCTRL + 3255;        // 6256
	static constexpr int32 RAN_MSG_GCTRL_WOE_PLAYER_MYRANK_UPDATE = RAN_NET_MSG_GCTRL + 3256;     // 6257
	static constexpr int32 RAN_MSG_GCTRL_WOE_PLAYER_RANKING_UPDATE = RAN_NET_MSG_GCTRL + 3257;    // 6258
	static constexpr int32 RAN_MSG_GCTRL_WOE_PLAYER_RANKING_REQ = RAN_NET_MSG_GCTRL + 3258;       // 6259
	static constexpr int32 RAN_MSG_GCTRL_WOE_RESU_MYRANK_UPDATE = RAN_NET_MSG_GCTRL + 3259;       // 6260
	static constexpr int32 RAN_MSG_GCTRL_WOE_RESU_RANKING_UPDATE = RAN_NET_MSG_GCTRL + 3260;      // 6261
	static constexpr int32 RAN_MSG_GCTRL_WOE_RESU_RANKING_REQ = RAN_NET_MSG_GCTRL + 3261;         // 6262
	static constexpr int32 RAN_MSG_WOE_F2C_DECLARE_WINNER = RAN_NET_MSG_GCTRL + 3265;             // 6266
	static constexpr int32 RAN_MSG_WOE_A2C_DECLARE_WINNER = RAN_NET_MSG_GCTRL + 3266;             // 6267
	static constexpr int32 RAN_MSG_GCTRL_WOE_A2C_CLUB_SCORE_SUMMARY = RAN_NET_MSG_GCTRL + 3272;   // 6273
};
