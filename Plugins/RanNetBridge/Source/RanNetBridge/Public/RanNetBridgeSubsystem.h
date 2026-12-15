#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "RanNetBridgeSubsystem.generated.h"

class FSocket;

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
	int64 ExpMax = 100;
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
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanStorageItemInfo
{
	GENERATED_BODY()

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
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPMarketItemInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SellerGaeaID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SaleX = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 SaleY = 0;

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
	FString MasterName;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	FString Notice;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	int32 Rank = 0;

	UPROPERTY(BlueprintReadOnly, Category = "RanNetBridge")
	TArray<FString> MemberNames;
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
	bool SendQuestAction(int32 QuestID, bool bComplete);

	/** Send real Juver2010 Tyranny War Register (NET_MSG_GCTRL_TYRANNY_C2A_REGISTER_REQ = 4639). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendTyrannyRegister(int32 CharID, int32 Level);

	/** Send basic attack packet (NET_MSG_GCTRL_ATTACK) to FieldServer. TargetCrowType: 0=PC, 1=NPC, 2=MOB. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendAttack(int32 TargetCrowType, int32 TargetID);

	/** Send pickup packet (NET_MSG_GCTRL_REQ_FIELD_TO_INVEN) to FieldServer. CrowType: 3=ITEM, 4=MONEY. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPickupField(int32 CrowType, int32 GlobID);

	/** Send skill cast packet (NET_MSG_GCTRL_REQ_SKILL) to FieldServer. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendUseSkill(int32 SkillMainID, int32 SkillSubID, int32 TargetCrowType, int32 TargetID, FVector TargetRanPos, const FString& SkillHash = TEXT(""));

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
	ERanActionBindState GetActionBindState() const { return ActionBindState; }

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	bool IsActionBindBusy() const { return ActionBindState != ERanActionBindState::Idle || PendingSwap.bActive; }

	bool FindCachedInventoryItemByID(int32 MainID, int32 SubID, FRanInvenItemInfo& OutItem) const;
	bool FindCachedInventoryItemAtPos(int32 PosX, int32 PosY, FRanInvenItemInfo& OutItem) const;
	int32 GetCachedInventoryCountByID(int32 MainID, int32 SubID) const;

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

	/** Set Private Market title and open stall (PMARKET_TITLE + PMARKET_OPEN -> FieldServer). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendPrivateMarketOpen(const FString& Title);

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

	/** Step 3: Storage/Locker item & gold deposit/withdraw. */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageDepositItem(int32 Channel, int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageWithdrawItem(int32 Channel, int32 PosX, int32 PosY);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageSaveMoney(int64 GoldAmount, int32 NpcGlobID = 0);

	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendStorageDrawMoney(int64 GoldAmount, int32 NpcGlobID = 0);

	/** Step 3: Club Notice update (NET_MSG_GCTRL_CLUB_NOTICE_REQ). */
	UFUNCTION(BlueprintCallable, Category = "RanNetBridge")
	bool SendClubNotice(const FString& NoticeText);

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

	/** Resolve real RAN Online NPC/Monster name from CrowNames.tsv. */
	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetCrowName(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetCrowChfAsset(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetCrowRigAssetPath(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemCpsAsset(int32 MainID, int32 SubID) const;

	UFUNCTION(BlueprintPure, Category = "RanNetBridge")
	FString GetItemCpsFileName(int32 MainID, int32 SubID) const;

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
	void TryCompleteActionBind();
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
	ERanActionBindState ActionBindState = ERanActionBindState::Idle;
	int32 PendingActionBindSlot = -1;
	bool bGotActionFB = false;
	bool bGotHoldRelease = false;
	bool bGotInvenReturn = false;
	double ActionBindArmTimeSec = 0.0;
	FPendingActionSwap PendingSwap;
	TMap<uint32, FRanInvenItemInfo> CachedInventory;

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
	TMap<uint32, FString> ItemCpsAssetMap;
	TMap<uint32, FString> ItemCpsFileMap;
	TMap<uint32, FString> ItemNameMap;
	TMap<uint32, FString> SkillNameMap;
	TMap<uint32, FString> SkillHashMap;
	TMap<uint32, FRanIconAtlasRef> SkillIconMap;
	TMap<uint32, FRanIconAtlasRef> ItemIconMap;
	TMap<uint32, FRanMapRegistryEntry> MapRegistry;
	TMap<FString, FString> AudioRegistryMap;
	TMap<FString, bool> MapIndoorFlags;
	TMap<FString, TArray<FRanMapLightFixtureEntry>> MapLightFixtures;
	TMap<uint32, TArray<FRanGateRegistryEntry>> GateRegistry;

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
	static constexpr int32 RAN_MSG_GCTRL_CLUB_NEW_FB = RAN_NET_MSG_GCTRL + 722;        // 3723
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_REQ = RAN_NET_MSG_GCTRL + 755;    // 3756
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_REQ_FB = RAN_NET_MSG_GCTRL + 756; // 3757
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_SECEDE = RAN_NET_MSG_GCTRL + 769; // 3770
	static constexpr int32 RAN_MSG_GCTRL_CLUB_MEMBER_SECEDE_FB = RAN_NET_MSG_GCTRL + 770; // 3771
	static constexpr int32 RAN_MSG_GCTRL_INVEN_GRINDING = RAN_NET_MSG_GCTRL + 501;     // 3502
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
};
