#pragma once

#include "CoreMinimal.h"
#include <cstdint>
#include "RanPhaseGTypes.generated.h"

// ============================================================================
// Phase G Wire Protocol Structs (Zero Win32 APIs, MSVC-compatible packing)
// ============================================================================

#pragma pack(push, 8)

struct FRanWireNetMsgGeneric
{
	uint32 dwSize;
	int32 nType;
};
static_assert(sizeof(FRanWireNetMsgGeneric) == 8, "FRanWireNetMsgGeneric must be 8 bytes");

struct FRanWirePcBroad
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwGaeaID;
};
static_assert(sizeof(FRanWirePcBroad) == 12, "FRanWirePcBroad must be 12 bytes");

struct FRanWireCrowBroad
{
	FRanWireNetMsgGeneric nmg;
	uint32 emCrow;
	uint32 dwID;
};
static_assert(sizeof(FRanWireCrowBroad) == 16, "FRanWireCrowBroad must be 16 bytes");

struct FRanWireNativeID
{
	uint16 wMainID;
	uint16 wSubID;
};
static_assert(sizeof(FRanWireNativeID) == 4, "FRanWireNativeID must be 4 bytes");

struct FRanWireInvenPos
{
	uint16 wPosX;
	uint16 wPosY;
};
static_assert(sizeof(FRanWireInvenPos) == 4, "FRanWireInvenPos must be 4 bytes");

struct FRanWireCharStats
{
	uint16 wPow;
	uint16 wStr;
	uint16 wSpi;
	uint16 wDex;
	uint16 wInt;
	uint16 wSta;
};
static_assert(sizeof(FRanWireCharStats) == 12, "FRanWireCharStats must be 12 bytes");

struct FRanWireSearchItemData
{
	char szItemName[50];
	uint32 dwReqCharClass;
	uint32 dwSuitType;
	uint16 wReqLevel;
	FRanWireCharStats sReqStats;
	int64 llPRICE;
	uint8 RandOptTYPE1;
	uint8 RandOptTYPE2;
	uint8 RandOptTYPE3;
	uint8 RandOptTYPE4;
	float fRandOptValue1;
	float fRandOptValue2;
	float fRandOptValue3;
	float fRandOptValue4;
	uint8 cDAMAGE;
	uint8 cDEFENSE;
	uint8 cRESIST_FIRE;
	uint8 cRESIST_ICE;
	uint8 cRESIST_ELEC;
	uint8 cRESIST_POISON;
	uint8 cRESIST_SPIRIT;
};
static_assert(sizeof(FRanWireSearchItemData) == 120, "FRanWireSearchItemData must be 120 bytes");

struct FRanWireSearchItemResult
{
	char szShopName[50];
	float vShopPos[3];
	FRanWireNativeID nSearchItemID;
	int64 llPRICE;
};
static_assert(sizeof(FRanWireSearchItemResult) == 80, "FRanWireSearchItemResult must be 80 bytes");

struct FRanWirePandoraBox
{
	int32 nIndex;
	FRanWireNativeID sItemID;
	int64 llGold;
	uint16 wEP;
	float fRate;
};
static_assert(sizeof(FRanWirePandoraBox) == 24, "FRanWirePandoraBox must be 24 bytes");

struct FRanWirePandoraBoxStatus
{
	uint8 uCount;
	float fReqDelay;
	int32 emStatus;
};
static_assert(sizeof(FRanWirePandoraBoxStatus) == 12, "FRanWirePandoraBoxStatus must be 12 bytes");

struct FRanWireDailyLoginCharData
{
	uint32 dwDay;
	uint8 bRewardClaimed;
	int64 cDailyLoginTime;
};
static_assert(sizeof(FRanWireDailyLoginCharData) == 16, "FRanWireDailyLoginCharData must be 16 bytes");

struct FRanWireBattlePassRewardCharData
{
	uint32 dwLevel;
	uint8 bNormalClaimed;
	uint8 bPremiumClaimed;
};
static_assert(sizeof(FRanWireBattlePassRewardCharData) == 8, "FRanWireBattlePassRewardCharData must be 8 bytes");

struct FRanWireActivityCharData
{
	uint32 dwActivityID;
	int32 emType;
	FRanWireNativeID sidProgress;
	uint32 dwProgressNow;
	uint32 dwProgressMax;
};
static_assert(sizeof(FRanWireActivityCharData) == 20, "FRanWireActivityCharData must be 20 bytes");

struct FRanWireBattlePassCharData
{
	uint32 dwBattlePassID;
	int32 emType;
	FRanWireNativeID sidProgress;
	uint32 dwProgressNow;
	uint32 dwProgressMax;
};
static_assert(sizeof(FRanWireBattlePassCharData) == 20, "FRanWireBattlePassCharData must be 20 bytes");

struct FRanWireCodexCharData
{
	uint32 dwCodexID;
	int32 emType;
	FRanWireNativeID sidProgress;
	uint32 dwProgressNow;
	uint32 dwProgressMax;
	FRanWireNativeID sidProgressItem1;
	FRanWireNativeID sidProgressItem2;
	FRanWireNativeID sidProgressItem3;
	FRanWireNativeID sidProgressItem4;
	FRanWireNativeID sidProgressItem5;
	uint32 dwProgressItemDone1;
	uint32 dwProgressItemDone2;
	uint32 dwProgressItemDone3;
	uint32 dwProgressItemDone4;
	uint32 dwProgressItemDone5;
	uint16 wQuantity1;
	uint16 wQuantity2;
	uint16 wQuantity3;
	uint16 wQuantity4;
	uint16 wQuantity5;
	uint16 wItemGrade1;
	uint16 wItemGrade2;
	uint16 wItemGrade3;
	uint16 wItemGrade4;
	uint16 wItemGrade5;
};
static_assert(sizeof(FRanWireCodexCharData) == 80, "FRanWireCodexCharData must be 80 bytes");

struct FRanWirePartyFinderResult
{
	uint32 dwPartyID;
	uint32 dwPartyMembers;
	uint16 wPartyMoneyOption;
	uint16 wPartyItemOption;
	uint32 dwLeaderCharID;
	uint16 wLeaderSchool;
	uint16 wLeaderClass;
	char szLeaderName[33];
	char szMapName[32];
};
static_assert(sizeof(FRanWirePartyFinderResult) == 88, "FRanWirePartyFinderResult must be 88 bytes");

struct FRanWirePartyFinderQuestion
{
	uint32 dwPartyID;
	uint32 dwCharID;
	uint16 wSchool;
	uint16 wClass;
	uint16 wLevel;
	char szName[33];
};
static_assert(sizeof(FRanWirePartyFinderQuestion) == 48, "FRanWirePartyFinderQuestion must be 48 bytes");

struct FRanWirePersonalLock
{
	uint8 bLock;
	char szPin[5];
	uint16 wErrorCount;
};
static_assert(sizeof(FRanWirePersonalLock) == 8, "FRanWirePersonalLock must be 8 bytes");

struct FRanWirePersonalLockPin
{
	char szPin[5];
};
static_assert(sizeof(FRanWirePersonalLockPin) == 5, "FRanWirePersonalLockPin must be 5 bytes");

struct FRanWireWoeSched
{
	uint16 wStartDay;
	uint16 wStartHour;
	uint16 wStartMinute;
};
static_assert(sizeof(FRanWireWoeSched) == 6, "FRanWireWoeSched must be 6 bytes");

struct FRanWireWoeSchedNext
{
	uint32 dwIndex;
	FRanWireWoeSched sStartSched;
	uint16 wPrevStartHour;
	uint16 wPrevStartMinute;
	uint16 wPrevEndHour;
	uint16 wPrevEndMinute;
	uint16 wBattleStartHour;
	uint16 wBattleStartMinute;
	uint16 wBattleEndHour;
	uint16 wBattleEndMinute;
};
static_assert(sizeof(FRanWireWoeSchedNext) == 28, "FRanWireWoeSchedNext must be 28 bytes");

struct FRanWirePbgSched
{
	uint16 wStartDay;
	uint16 wStartHour;
	uint16 wStartMinute;
	int32 bCombatRecord;
};
static_assert(sizeof(FRanWirePbgSched) == 12, "FRanWirePbgSched must be 12 bytes");

struct FRanWirePbgSchedNext
{
	uint32 dwIndex;
	FRanWirePbgSched sStartSched;
	uint16 wPrevStartHour;
	uint16 wPrevStartMinute;
	uint16 wPrevEndHour;
	uint16 wPrevEndMinute;
	uint16 wBattleStartHour;
	uint16 wBattleStartMinute;
	uint16 wBattleEndHour;
	uint16 wBattleEndMinute;
};
static_assert(sizeof(FRanWirePbgSchedNext) == 32, "FRanWirePbgSchedNext must be 32 bytes");

struct FRanWirePbgPlayerData
{
	uint32 dwInfoCharID;
	char szInfoCharName[33];
	uint16 wInfoSchool;
	uint16 wInfoClass;
	uint16 wRank;
	uint16 wScoreKill;
	uint16 wScoreDeath;
	uint32 dwScoreHeal;
	uint16 wScoreResu;
	uint32 dwScoreTotal;
	uint16 wRewardPoint;
};
static_assert(sizeof(FRanWirePbgPlayerData) == 64, "FRanWirePbgPlayerData must be 64 bytes");

struct FRanWireWoeGuildRankEx
{
	uint32 dwClubID;
	uint16 wClubRanking;
	uint16 wKillNum;
	uint16 wDeathNum;
	uint32 dwMarkVer;
	char szClubName[11];
	char szLeaderName[34];
};
static_assert(sizeof(FRanWireWoeGuildRankEx) == 64, "FRanWireWoeGuildRankEx must be 64 bytes");

struct FRanWireWoeGuildRank
{
	int32 nIndex;
	uint32 dwClubID;
	uint16 wClubRanking;
	char szClubName[11];
	char szLeaderName[34];
	uint16 wKillNum;
	uint16 wDeathNum;
	uint32 dwMarkVer;
};
static_assert(sizeof(FRanWireWoeGuildRank) == 64, "FRanWireWoeGuildRank must be 64 bytes");

struct FRanWireWoePlayerRankEx
{
	uint16 wRanking;
	uint16 wKillNum;
	uint16 wDeathNum;
	uint16 wSchool;
	uint16 wClass;
	char szName[21];
	uint32 dwHitCount;
};
static_assert(sizeof(FRanWireWoePlayerRankEx) == 36, "FRanWireWoePlayerRankEx must be 36 bytes");

struct FRanWireWoePlayerRank
{
	int32 nIndex;
	uint32 dwCharID;
	uint16 wRanking;
	char szName[21];
	uint16 wKillNum;
	uint16 wDeathNum;
	uint16 wSchool;
	uint16 wClass;
	uint32 dwCountHit;
};
static_assert(sizeof(FRanWireWoePlayerRank) == 44, "FRanWireWoePlayerRank must be 44 bytes");

struct FRanWireWoeResuRankEx
{
	uint16 wRanking;
	uint16 wResuNum;
	uint16 wClass;
	uint16 wSchool;
	char szName[21];
};
static_assert(sizeof(FRanWireWoeResuRankEx) == 30, "FRanWireWoeResuRankEx must be 30 bytes");

struct FRanWireWoeRankResu
{
	int32 nIndex;
	uint32 dwCharID;
	uint16 wRanking;
	char szName[21];
	uint16 wResuNum;
	uint16 wClass;
	uint16 wSchool;
};
static_assert(sizeof(FRanWireWoeRankResu) == 40, "FRanWireWoeRankResu must be 40 bytes");

struct FRanWireSkillFactImpact
{
	int32 emADDON;
	float fADDON_VAR;
};
static_assert(sizeof(FRanWireSkillFactImpact) == 8, "FRanWireSkillFactImpact must be 8 bytes");

struct FRanWireSkillFactSpec
{
	int32 emSPEC;
	float fSPEC_VAR1;
	float fSPEC_VAR2;
	uint32 dwSPEC_FLAG;
	FRanWireNativeID dwSPEC_NativeID;
};
static_assert(sizeof(FRanWireSkillFactSpec) == 20, "FRanWireSkillFactSpec must be 20 bytes");

struct FRanWireSkillFact
{
	FRanWireNativeID sNATIVEID;
	uint16 wLEVEL;
	float fAGE;
	int32 emTYPE;
	float fMVAR;
	uint32 dwSpecialSkill;
	uint8 bRanderSpecialEffect;
	FRanWireSkillFactImpact sImpacts[5];
	FRanWireSkillFactSpec sSpecs[5];
	uint16 wCasterCrow;
	uint32 dwCasterID;
};
static_assert(sizeof(FRanWireSkillFact) == 176, "FRanWireSkillFact must be 176 bytes");

struct FRanWirePKComboCount
{
	uint32 dwCount[8];
};
static_assert(sizeof(FRanWirePKComboCount) == 32, "FRanWirePKComboCount must be 32 bytes");

struct FRanWireGameItemShopData
{
	uint32 wIndex;
	uint32 wProductNum;
	FRanWireNativeID sItemID;
	uint32 wCategory;
	uint32 wStock;
	uint32 wPrice;
	uint32 wType;
};
static_assert(sizeof(FRanWireGameItemShopData) == 28, "FRanWireGameItemShopData must be 28 bytes");

struct FRanWireLiveShopCartLine
{
	uint32 index;
	uint32 quantity;
};
static_assert(sizeof(FRanWireLiveShopCartLine) == 8, "FRanWireLiveShopCartLine must be 8 bytes");

#pragma pack(pop)

// ============================================================================
// Pack(1) Outer Wire Packets (Zero Win32 APIs)
// ============================================================================

#pragma pack(push, 1)

struct FRanWireEventClubFinalEntry
{
	uint32 dwClubID;
	uint32 dwMarkVer;
	uint16 wRank;
	uint16 wKillNum;
	uint16 wDeathNum;
	int32 nPhasePointsX10;
	int32 nRankPointsX10;
	int32 nEventTotalX10;
	int32 nCumulativeTotalX10;
	char szClubName[33];
	char szLeaderName[33];
};
static_assert(sizeof(FRanWireEventClubFinalEntry) == 96, "FRanWireEventClubFinalEntry must be 96 bytes");

struct FRanWireLiveShopReceipt
{
	uint8 Order[16];
	uint32 units;
	uint32 topupCost;
	uint32 onlineCost;
	int32 gift;
	char recipient[33];
	char committedUTC[20];
};
static_assert(sizeof(FRanWireLiveShopReceipt) == 85, "FRanWireLiveShopReceipt must be 85 bytes");

struct FRanWireItemCompoundStartReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwProductID;
};
static_assert(sizeof(FRanWireItemCompoundStartReq) == 12, "FRanWireItemCompoundStartReq must be 12 bytes");

struct FRanWireItemCompoundStartFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
	int32 bItemCompoundTask;
	uint32 dwItemCompoundTaskID;
	float fItemCompoundTaskTime;
	float fItemCompoundTaskTimer;
};
static_assert(sizeof(FRanWireItemCompoundStartFB) == 28, "FRanWireItemCompoundStartFB must be 28 bytes");

struct FRanWireItemCompoundProcessFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
};
static_assert(sizeof(FRanWireItemCompoundProcessFB) == 12, "FRanWireItemCompoundProcessFB must be 12 bytes");

struct FRanWirePandoraOpenReq
{
	FRanWireNetMsgGeneric nmg;
	int32 emReq;
};
static_assert(sizeof(FRanWirePandoraOpenReq) == 12, "FRanWirePandoraOpenReq must be 12 bytes");

struct FRanWirePandoraOpenFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
};
static_assert(sizeof(FRanWirePandoraOpenFB) == 12, "FRanWirePandoraOpenFB must be 12 bytes");

struct FRanWirePandoraBoxResult
{
	FRanWireNetMsgGeneric nmg;
	FRanWirePandoraBox sBOX[10];
	FRanWirePandoraBoxStatus sStatus;
};
static_assert(sizeof(FRanWirePandoraBoxResult) == 260, "FRanWirePandoraBoxResult must be 260 bytes");

struct FRanWirePandoraBuyItemReq
{
	FRanWireNetMsgGeneric nmg;
	int32 emReq;
	int16 nIndex;
};
static_assert(sizeof(FRanWirePandoraBuyItemReq) == 14, "FRanWirePandoraBuyItemReq must be 14 bytes");

struct FRanWirePandoraBuyItemFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
};
static_assert(sizeof(FRanWirePandoraBuyItemFB) == 12, "FRanWirePandoraBuyItemFB must be 12 bytes");

struct FRanWirePandoraClearReq
{
	FRanWireNetMsgGeneric nmg;
};
static_assert(sizeof(FRanWirePandoraClearReq) == 8, "FRanWirePandoraClearReq must be 8 bytes");

struct FRanWirePandoraClearFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
};
static_assert(sizeof(FRanWirePandoraClearFB) == 12, "FRanWirePandoraClearFB must be 12 bytes");

struct FRanWirePandoraRareBrd
{
	FRanWirePcBroad broad;
	char szChaName[34];
	FRanWirePandoraBox sBOX;
};
static_assert(sizeof(FRanWirePandoraRareBrd) == 70, "FRanWirePandoraRareBrd must be 70 bytes");

struct FRanWirePandoraSettingInfo
{
	FRanWireNetMsgGeneric nmg;
	int64 llGold;
	uint16 wEP;
	float fPremChance;
	float fReqDelay;
};
static_assert(sizeof(FRanWirePandoraSettingInfo) == 26, "FRanWirePandoraSettingInfo must be 26 bytes");

struct FRanWireContriShopPurchaseReq
{
	FRanWireNetMsgGeneric nmg;
	FRanWireNativeID sidCrow;
	FRanWireNativeID sidItem;
};
static_assert(sizeof(FRanWireContriShopPurchaseReq) == 16, "FRanWireContriShopPurchaseReq must be 16 bytes");

struct FRanWireCurrencyShopPurchaseReq
{
	FRanWireNetMsgGeneric nmg;
	FRanWireNativeID sCrowID;
	FRanWireNativeID sItemID;
};
static_assert(sizeof(FRanWireCurrencyShopPurchaseReq) == 16, "FRanWireCurrencyShopPurchaseReq must be 16 bytes");

struct FRanWireShopPurchaseFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
};
static_assert(sizeof(FRanWireShopPurchaseFB) == 12, "FRanWireShopPurchaseFB must be 12 bytes");

struct FRanWirePurchaseSkillReq
{
	FRanWireNetMsgGeneric nmg;
	FRanWireNativeID sSkillID;
};
static_assert(sizeof(FRanWirePurchaseSkillReq) == 12, "FRanWirePurchaseSkillReq must be 12 bytes");

struct FRanWirePurchaseSkillFB
{
	FRanWireNetMsgGeneric nmg;
	FRanWireNativeID sSkillID;
	int32 emFB;
};
static_assert(sizeof(FRanWirePurchaseSkillFB) == 16, "FRanWirePurchaseSkillFB must be 16 bytes");

struct FRanWireRegisterCodexReq
{
	FRanWireNetMsgGeneric nmg;
	FRanWireNativeID sItemID;
	uint32 sActivityID;
	uint16 wGrade;
	uint16 wQuantity;
};
static_assert(sizeof(FRanWireRegisterCodexReq) == 20, "FRanWireRegisterCodexReq must be 20 bytes");

struct FRanWireRegisterCodexFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
};
static_assert(sizeof(FRanWireRegisterCodexFB) == 12, "FRanWireRegisterCodexFB must be 12 bytes");

struct FRanWireCodexUpdateMsg
{
	FRanWireNetMsgGeneric nmg;
	FRanWireCodexCharData sData;
};
static_assert(sizeof(FRanWireCodexUpdateMsg) == 88, "FRanWireCodexUpdateMsg must be 88 bytes");

struct FRanWireActivityUpdateMsg
{
	FRanWireNetMsgGeneric nmg;
	FRanWireActivityCharData sData;
};
static_assert(sizeof(FRanWireActivityUpdateMsg) == 28, "FRanWireActivityUpdateMsg must be 28 bytes");

struct FRanWireBadgeChangeReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwBadgeID;
};
static_assert(sizeof(FRanWireBadgeChangeReq) == 12, "FRanWireBadgeChangeReq must be 12 bytes");

struct FRanWireBadgeChangeFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
	char szBadge[33];
};
static_assert(sizeof(FRanWireBadgeChangeFB) == 45, "FRanWireBadgeChangeFB must be 45 bytes");

struct FRanWireBadgeChangeBrd
{
	FRanWirePcBroad broad;
	char szBadge[33];
};
static_assert(sizeof(FRanWireBadgeChangeBrd) == 45, "FRanWireBadgeChangeBrd must be 45 bytes");

struct FRanWireBattlePassUpdateMsg
{
	FRanWireNetMsgGeneric nmg;
	FRanWireBattlePassCharData sData;
};
static_assert(sizeof(FRanWireBattlePassUpdateMsg) == 28, "FRanWireBattlePassUpdateMsg must be 28 bytes");

struct FRanWireBattlePassExpOrLevelMsg
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwValue;
	uint8 bNotice;
};
static_assert(sizeof(FRanWireBattlePassExpOrLevelMsg) == 13, "FRanWireBattlePassExpOrLevelMsg must be 13 bytes");

struct FRanWireBattlePassRewardDataMsg
{
	FRanWireNetMsgGeneric nmg;
	FRanWireBattlePassRewardCharData sRewardData;
};
static_assert(sizeof(FRanWireBattlePassRewardDataMsg) == 16, "FRanWireBattlePassRewardDataMsg must be 16 bytes");

struct FRanWireBattlePassRewardClaimReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwLevel;
	uint8 bPremium;
};
static_assert(sizeof(FRanWireBattlePassRewardClaimReq) == 13, "FRanWireBattlePassRewardClaimReq must be 13 bytes");

struct FRanWireBattlePassRewardClaimFB
{
	FRanWireNetMsgGeneric nmg;
	FRanWireNativeID sItemID;
	int32 emFB;
};
static_assert(sizeof(FRanWireBattlePassRewardClaimFB) == 16, "FRanWireBattlePassRewardClaimFB must be 16 bytes");

struct FRanWireBattlePassCardReq
{
	FRanWireNetMsgGeneric nmg;
	uint16 wPosX;
	uint16 wPosY;
};
static_assert(sizeof(FRanWireBattlePassCardReq) == 12, "FRanWireBattlePassCardReq must be 12 bytes");

struct FRanWireBattlePassPremiumCardFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
	uint8 bPremium;
};
static_assert(sizeof(FRanWireBattlePassPremiumCardFB) == 13, "FRanWireBattlePassPremiumCardFB must be 13 bytes");

struct FRanWireBattlePassLevelUpCardFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
};
static_assert(sizeof(FRanWireBattlePassLevelUpCardFB) == 12, "FRanWireBattlePassLevelUpCardFB must be 12 bytes");

struct FRanWireDailyLoginUpdateMsg
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwStreak;
};
static_assert(sizeof(FRanWireDailyLoginUpdateMsg) == 12, "FRanWireDailyLoginUpdateMsg must be 12 bytes");

struct FRanWireDailyLoginCompleteMsg
{
	FRanWireNetMsgGeneric nmg;
	FRanWireDailyLoginCharData sData;
};
static_assert(sizeof(FRanWireDailyLoginCompleteMsg) == 24, "FRanWireDailyLoginCompleteMsg must be 24 bytes");

struct FRanWireDailyLoginNotifyMsg
{
	FRanWireNetMsgGeneric nmg;
	float fRemain;
};
static_assert(sizeof(FRanWireDailyLoginNotifyMsg) == 12, "FRanWireDailyLoginNotifyMsg must be 12 bytes");

struct FRanWireDailyLoginClaimReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwDay;
};
static_assert(sizeof(FRanWireDailyLoginClaimReq) == 12, "FRanWireDailyLoginClaimReq must be 12 bytes");

struct FRanWireDailyLoginClaimFB
{
	FRanWireNetMsgGeneric nmg;
	FRanWireNativeID sItemID;
	int32 emFB;
};
static_assert(sizeof(FRanWireDailyLoginClaimFB) == 16, "FRanWireDailyLoginClaimFB must be 16 bytes");

struct FRanWirePartyFinderSearchReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwIndex;
};
static_assert(sizeof(FRanWirePartyFinderSearchReq) == 12, "FRanWirePartyFinderSearchReq must be 12 bytes");

struct FRanWirePartyFinderJoinReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwPartyID;
	uint16 wLevel;
};
static_assert(sizeof(FRanWirePartyFinderJoinReq) == 14, "FRanWirePartyFinderJoinReq must be 14 bytes");

struct FRanWirePartyFinderQuestionMsg
{
	FRanWireNetMsgGeneric nmg;
	FRanWirePartyFinderQuestion sQuestion;
};
static_assert(sizeof(FRanWirePartyFinderQuestionMsg) == 56, "FRanWirePartyFinderQuestionMsg must be 56 bytes");

struct FRanWirePartyFinderReplyReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwPartyID;
	uint32 dwCharID;
	int32 bAccept;
};
static_assert(sizeof(FRanWirePartyFinderReplyReq) == 20, "FRanWirePartyFinderReplyReq must be 20 bytes");

struct FRanWirePMarketSearchReq
{
	FRanWireNetMsgGeneric nmg;
	FRanWireSearchItemData sSearchData;
};
static_assert(sizeof(FRanWirePMarketSearchReq) == 128, "FRanWirePMarketSearchReq must be 128 bytes");

struct FRanWirePMarketSearchResultReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwPageNum;
};
static_assert(sizeof(FRanWirePMarketSearchResultReq) == 12, "FRanWirePMarketSearchResultReq must be 12 bytes");

struct FRanWirePMarketSearchResultMsg
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwSearchNum;
	FRanWireSearchItemResult sSearchResult[10];
	uint32 dwPageNum;
};
static_assert(sizeof(FRanWirePMarketSearchResultMsg) == 816, "FRanWirePMarketSearchResultMsg must be 816 bytes");

struct FRanWireOpenGachaReq
{
	FRanWireNetMsgGeneric nmg;
	FRanWireNativeID sItemID;
};
static_assert(sizeof(FRanWireOpenGachaReq) == 12, "FRanWireOpenGachaReq must be 12 bytes");

struct FRanWireUpdatePromisePointsMsg
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwVal;
	char szName[33];
};
static_assert(sizeof(FRanWireUpdatePromisePointsMsg) == 45, "FRanWireUpdatePromisePointsMsg must be 45 bytes");

struct FRanWireBossDetailReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwGlobID;
	FRanWireNativeID sMapID;
	FRanWireNativeID sMobID;
};
static_assert(sizeof(FRanWireBossDetailReq) == 20, "FRanWireBossDetailReq must be 20 bytes");

struct FRanWireBossDetailFB
{
	FRanWireNetMsgGeneric nmg;
	int32 bIsAlive;
	float fTimer;
	FRanWireNativeID sMobID;
};
static_assert(sizeof(FRanWireBossDetailFB) == 20, "FRanWireBossDetailFB must be 20 bytes");

struct FRanWirePlatBuffReq
{
	FRanWireNetMsgGeneric nmg;
	int32 nIndex;
	uint32 dwDuration;
	uint16 dwPlatinumAttack;
	uint16 dwPlatinumDefense;
	uint16 dwPlatinumShooting;
	uint16 dwPlatinumMelee;
	uint16 dwPlatinumEnergy;
	uint16 dwPlatinumHitrate;
	uint16 dwPlatinumAvoidrate;
	uint8 bGold;
	uint8 bPlatinumUsing;
	int64 tPlatinumExpiryTime;
};
static_assert(sizeof(FRanWirePlatBuffReq) == 40, "FRanWirePlatBuffReq must be 40 bytes");

struct FRanWirePlatBuffFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
	int32 nIndex;
	uint32 dwDuration;
	uint16 dwPlatinumAttack;
	uint16 dwPlatinumDefense;
	uint16 dwPlatinumShooting;
	uint16 dwPlatinumMelee;
	uint16 dwPlatinumEnergy;
	uint16 dwPlatinumHitrate;
	uint16 dwPlatinumAvoidrate;
	uint8 bGold;
	uint8 bPlatinumUsing;
	int64 tPlatinumExpiryTime;
};
static_assert(sizeof(FRanWirePlatBuffFB) == 44, "FRanWirePlatBuffFB must be 44 bytes");

struct FRanWireLiveShopOpenReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 version;
	uint32 request;
};
static_assert(sizeof(FRanWireLiveShopOpenReq) == 16, "FRanWireLiveShopOpenReq must be 16 bytes");

struct FRanWireLiveShopRecoverReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 version;
	uint32 request;
};
static_assert(sizeof(FRanWireLiveShopRecoverReq) == 16, "FRanWireLiveShopRecoverReq must be 16 bytes");

struct FRanWireLiveShopQuoteReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 version;
	uint32 request;
	int32 gift;
	char recipient[33];
	uint32 count;
	FRanWireLiveShopCartLine lines[10];
};
static_assert(sizeof(FRanWireLiveShopQuoteReq) == 137, "FRanWireLiveShopQuoteReq must be 137 bytes");

struct FRanWireLiveShopCommitReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 version;
	uint8 order[16];
	char confirmedRecipient[33];
};
static_assert(sizeof(FRanWireLiveShopCommitReq) == 61, "FRanWireLiveShopCommitReq must be 61 bytes");

struct FRanWireLiveShopCatalogMsg
{
	FRanWireNetMsgGeneric nmg;
	uint32 request;
	uint32 result;
	int32 first;
	int32 last;
	uint32 topup;
	uint32 online;
	uint32 count;
	FRanWireGameItemShopData items[40];
};
static_assert(sizeof(FRanWireLiveShopCatalogMsg) == 1156, "FRanWireLiveShopCatalogMsg must be 1156 bytes");

struct FRanWireLiveShopQuoteFB
{
	FRanWireNetMsgGeneric nmg;
	uint32 request;
	uint32 result;
	uint8 order[16];
	uint32 expiresSeconds;
	uint32 topupCost;
	uint32 onlineCost;
	uint32 topup;
	uint32 online;
	uint32 units;
	int32 gift;
	char recipient[33];
};
static_assert(sizeof(FRanWireLiveShopQuoteFB) == 93, "FRanWireLiveShopQuoteFB must be 93 bytes");

struct FRanWireLiveShopCommitFB
{
	FRanWireNetMsgGeneric nmg;
	uint32 result;
	uint8 order[16];
	uint32 topupCost;
	uint32 onlineCost;
	uint32 topup;
	uint32 online;
	uint32 units;
	int32 gift;
	char recipient[33];
};
static_assert(sizeof(FRanWireLiveShopCommitFB) == 85, "FRanWireLiveShopCommitFB must be 85 bytes");

struct FRanWireLiveShopReceiptsMsg
{
	FRanWireNetMsgGeneric nmg;
	uint32 version;
	uint32 request;
	uint32 result;
	uint32 capabilities;
	uint32 offset;
	uint32 total;
	uint32 count;
	FRanWireLiveShopReceipt receipts[8];
};
static_assert(sizeof(FRanWireLiveShopReceiptsMsg) == 716, "FRanWireLiveShopReceiptsMsg must be 716 bytes");

struct FRanWirePersonalLockReq
{
	FRanWireNetMsgGeneric nmg;
	int32 emLock;
};
static_assert(sizeof(FRanWirePersonalLockReq) == 12, "FRanWirePersonalLockReq must be 12 bytes");

struct FRanWirePersonalLockReqFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emLock;
	int32 emFB;
};
static_assert(sizeof(FRanWirePersonalLockReqFB) == 16, "FRanWirePersonalLockReqFB must be 16 bytes");

struct FRanWirePersonalLockCreatePinReq
{
	FRanWireNetMsgGeneric nmg;
	int32 emLock;
	char szPin1[5];
	char szPin2[5];
};
static_assert(sizeof(FRanWirePersonalLockCreatePinReq) == 22, "FRanWirePersonalLockCreatePinReq must be 22 bytes");

struct FRanWirePersonalLockInputPinReq
{
	FRanWireNetMsgGeneric nmg;
	int32 emLock;
	char szPin[5];
};
static_assert(sizeof(FRanWirePersonalLockInputPinReq) == 17, "FRanWirePersonalLockInputPinReq must be 17 bytes");

struct FRanWirePersonalLockInputPinFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emLock;
	int32 emFB;
	uint8 bLock;
};
static_assert(sizeof(FRanWirePersonalLockInputPinFB) == 17, "FRanWirePersonalLockInputPinFB must be 17 bytes");

struct FRanWirePersonalLockResetPinFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emLock;
	int32 emFB;
	uint8 bLock[3];
};
static_assert(sizeof(FRanWirePersonalLockResetPinFB) == 19, "FRanWirePersonalLockResetPinFB must be 19 bytes");

struct FRanWirePersonalLockChangePinReq
{
	FRanWireNetMsgGeneric nmg;
	int32 emLock;
	char szPinOld[5];
	char szPinNew[5];
	char szPinNew2[5];
};
static_assert(sizeof(FRanWirePersonalLockChangePinReq) == 27, "FRanWirePersonalLockChangePinReq must be 27 bytes");

struct FRanWirePersonalLockRecoverPinFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emLock;
	int32 emFB;
	FRanWirePersonalLockPin sPin[3];
};
static_assert(sizeof(FRanWirePersonalLockRecoverPinFB) == 31, "FRanWirePersonalLockRecoverPinFB must be 31 bytes");

struct FRanWirePbgBattleInfoPC
{
	FRanWireNetMsgGeneric nmg;
	FRanWirePbgSchedNext sScheduleNext;
	int32 emState;
	float fRemain;
	uint16 wLevelReq;
	uint32 dwContriReq;
	uint16 wPlayerLimit;
	uint16 wBattleTime;
	int32 bRegistered;
	int32 bQueued;
	uint16 wQueueNum;
};
static_assert(sizeof(FRanWirePbgBattleInfoPC) == 68, "FRanWirePbgBattleInfoPC must be 68 bytes");

struct FRanWirePbgRegisterReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwCharID;
	uint16 wLevel;
	uint32 dwContri;
	int32 bRegister;
	char szHASH[128];
};
static_assert(sizeof(FRanWirePbgRegisterReq) == 150, "FRanWirePbgRegisterReq must be 150 bytes");

struct FRanWirePbgRegisterFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
	uint16 wQueueNum;
};
static_assert(sizeof(FRanWirePbgRegisterFB) == 14, "FRanWirePbgRegisterFB must be 14 bytes");

struct FRanWireWoeBattleInfoPC
{
	FRanWireNetMsgGeneric nmg;
	FRanWireWoeSchedNext sScheduleNext;
	int32 emState;
	float fRemain;
	uint16 wLevelReq;
	uint16 wPlayerLimit;
	uint8 bRegistered;
};
static_assert(sizeof(FRanWireWoeBattleInfoPC) == 49, "FRanWireWoeBattleInfoPC must be 49 bytes");

struct FRanWireWoeRegisterReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwCharID;
	uint16 wLevel;
	int32 bRegister;
};
static_assert(sizeof(FRanWireWoeRegisterReq) == 18, "FRanWireWoeRegisterReq must be 18 bytes");

struct FRanWireWoeTowerCaptureF2C
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwClubID;
	uint32 dwMarkVer;
	char szName[11];
	int32 nCapturedFB;
};
static_assert(sizeof(FRanWireWoeTowerCaptureF2C) == 31, "FRanWireWoeTowerCaptureF2C must be 31 bytes");

struct FRanWireWoeTowerOwnerInfo
{
	FRanWireNetMsgGeneric nmg;
	uint16 wTowerGuild;
	uint32 dwCurHolder;
	uint32 dwCurMarkVer;
	char szName[11];
	char szLeader[11];
};
static_assert(sizeof(FRanWireWoeTowerOwnerInfo) == 40, "FRanWireWoeTowerOwnerInfo must be 40 bytes");

struct FRanWireWoeTowerWinnerA2C
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
	char szNamePrev[11];
	char szNameCur[11];
};
static_assert(sizeof(FRanWireWoeTowerWinnerA2C) == 34, "FRanWireWoeTowerWinnerA2C must be 34 bytes");

struct FRanWireWoeTowerWinnerF2C
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwClubID;
	uint32 dwMarkVer;
	char szNamePrev[11];
	char szNameCur[11];
	int32 nCapturedFB;
};
static_assert(sizeof(FRanWireWoeTowerWinnerF2C) == 42, "FRanWireWoeTowerWinnerF2C must be 42 bytes");

struct FRanWireWoeRankInfoPC
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwClubID;
	uint32 dwEmperiumMarkVer;
	char szName[11];
	char szLeader[11];
};
static_assert(sizeof(FRanWireWoeRankInfoPC) == 38, "FRanWireWoeRankInfoPC must be 38 bytes");

struct FRanWireWoeRankingClt
{
	FRanWireNetMsgGeneric nmg;
	uint32 wClubID;
	uint16 wClubKiller;
	uint16 wClubKilled;
	char szName[11];
	int32 nIndex;
};
static_assert(sizeof(FRanWireWoeRankingClt) == 31, "FRanWireWoeRankingClt must be 31 bytes");

struct FRanWireAutoPotionReq
{
	FRanWireNetMsgGeneric nmg;
	float fHP;
	float fMP;
	float fSP;
	int32 bActive;
};
static_assert(sizeof(FRanWireAutoPotionReq) == 24, "FRanWireAutoPotionReq must be 24 bytes");

struct FRanWireAutoPotionFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
	float fHP;
	float fMP;
	float fSP;
	int32 bActive;
};
static_assert(sizeof(FRanWireAutoPotionFB) == 28, "FRanWireAutoPotionFB must be 28 bytes");

struct FRanWireLegacyAutoPilotSetReq
{
	FRanWireNetMsgGeneric nmg;
	int32 bActive;
	float fRange;
};
static_assert(sizeof(FRanWireLegacyAutoPilotSetReq) == 16, "FRanWireLegacyAutoPilotSetReq must be 16 bytes");

struct FRanWireLegacyAutoPilotSetFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
	int32 bActive;
	float fRange;
};
static_assert(sizeof(FRanWireLegacyAutoPilotSetFB) == 20, "FRanWireLegacyAutoPilotSetFB must be 20 bytes");

struct FRanWireSelfBuffReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 dwGlobalID;
	uint32 dwNpcID;
};
static_assert(sizeof(FRanWireSelfBuffReq) == 16, "FRanWireSelfBuffReq must be 16 bytes");

struct FRanWireSelfBuffFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
};
static_assert(sizeof(FRanWireSelfBuffFB) == 12, "FRanWireSelfBuffFB must be 12 bytes");

struct FRanWireUpdatePKComboMsg
{
	FRanWireNetMsgGeneric nmg;
	int32 emPKCombo;
	int32 emPKComboCount;
	uint32 dwPKComboCount;
};
static_assert(sizeof(FRanWireUpdatePKComboMsg) == 20, "FRanWireUpdatePKComboMsg must be 20 bytes");

struct FRanWireComboWhoreNotifyMsg
{
	FRanWireNetMsgGeneric nmg;
	char szName[33];
};
static_assert(sizeof(FRanWireComboWhoreNotifyMsg) == 41, "FRanWireComboWhoreNotifyMsg must be 41 bytes");

struct FRanWireSkillHoldBrd
{
	FRanWireCrowBroad broad;
	FRanWireNativeID skill_id;
	uint16 wLEVEL;
	uint16 wSELSLOT;
	uint16 wCasterCrow;
	uint32 dwCasterID;
};
static_assert(sizeof(FRanWireSkillHoldBrd) == 30, "FRanWireSkillHoldBrd must be 30 bytes");

struct FRanWireSkillHoldRsBrd
{
	FRanWireCrowBroad broad;
	uint8 bRESET[28];
};
static_assert(sizeof(FRanWireSkillHoldRsBrd) == 44, "FRanWireSkillHoldRsBrd must be 44 bytes");

struct FRanWireSkillHoldExBrd
{
	FRanWireCrowBroad broad;
	uint16 wSLOT;
	FRanWireSkillFact sSKILLEF;
};
static_assert(sizeof(FRanWireSkillHoldExBrd) == 194, "FRanWireSkillHoldExBrd must be 194 bytes");

struct FRanWireInvenSortReq
{
	FRanWireNetMsgGeneric nmg;
	uint32 item_num;
};
static_assert(sizeof(FRanWireInvenSortReq) == 12, "FRanWireInvenSortReq must be 12 bytes");

struct FRanWireInvenSortFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
};
static_assert(sizeof(FRanWireInvenSortFB) == 12, "FRanWireInvenSortFB must be 12 bytes");

struct FRanWireBuffRemoveReq
{
	FRanWireNetMsgGeneric nmg;
	FRanWireNativeID skill_id;
};
static_assert(sizeof(FRanWireBuffRemoveReq) == 12, "FRanWireBuffRemoveReq must be 12 bytes");

struct FRanWireChaosMachineReq
{
	FRanWireNetMsgGeneric nmg;
	FRanWireInvenPos sInvenItem;
	uint32 dwNPCID;
};
static_assert(sizeof(FRanWireChaosMachineReq) == 16, "FRanWireChaosMachineReq must be 16 bytes");

struct FRanWireChaosMachineFB
{
	FRanWireNetMsgGeneric nmg;
	int32 emFB;
};
static_assert(sizeof(FRanWireChaosMachineFB) == 12, "FRanWireChaosMachineFB must be 12 bytes");

#pragma pack(pop)

// ============================================================================
// Pack(4) AutoPilot Wire Packets (GLAutoPilotMsg.h uses #pragma pack(push,4))
// ============================================================================

#pragma pack(push, 4)

struct FRanWireAutoPilotConfig
{
	int32 version;
	float huntRadius;
	int32 followLeader;
	int32 autoReskill;
	FRanWireNativeID attackSkills[40];
	FRanWireNativeID supportSkills[40];
	uint16 petFoodX;
	uint16 petFoodY;
	uint16 buffCardX;
	uint16 buffCardY;
	FRanWireNativeID petFoodID;
	FRanWireNativeID buffCardID;
	int64 petFoodInstance;
	int64 buffCardInstance;
};
static_assert(sizeof(FRanWireAutoPilotConfig) == 368, "FRanWireAutoPilotConfig must be 368 bytes");

struct FRanWireAutoBotConfigMsg
{
	FRanWireNetMsgGeneric nmg;
	int32 active;
	FRanWireAutoPilotConfig config;
};
static_assert(sizeof(FRanWireAutoBotConfigMsg) == 380, "FRanWireAutoBotConfigMsg must be 380 bytes");

struct FRanWireAutoBotMarkerMsg
{
	FRanWireNetMsgGeneric nmg;
	uint32 version;
	uint32 actor;
	uint32 character;
	uint32 map;
	int32 active;
};
static_assert(sizeof(FRanWireAutoBotMarkerMsg) == 28, "FRanWireAutoBotMarkerMsg must be 28 bytes");

struct FRanWireAutoBotStateMsg
{
	FRanWireNetMsgGeneric nmg;
	uint32 result;
	int32 active;
	uint32 remainingSeconds;
	uint32 bangkokDay;
	FRanWireAutoPilotConfig config;
};
static_assert(sizeof(FRanWireAutoBotStateMsg) == 392, "FRanWireAutoBotStateMsg must be 392 bytes");

#pragma pack(pop)

// ============================================================================
// Phase G Enums & UE UStruct Runtime Models (TSVs + Subsystem State)
// ============================================================================

UENUM(BlueprintType)
enum class ERanPersonalLockSlot : uint8
{
	Equip  = 0 UMETA(DisplayName = "Equipment"),
	Inven  = 1 UMETA(DisplayName = "Inventory"),
	Locker = 2 UMETA(DisplayName = "Locker")
};

UENUM(BlueprintType)
enum class ERanPvpEventState : uint8
{
	Ended    = 0 UMETA(DisplayName = "Ended"),
	Register = 1 UMETA(DisplayName = "Register"),
	Battle   = 2 UMETA(DisplayName = "Battle"),
	Reward   = 3 UMETA(DisplayName = "Reward")
};

UENUM(BlueprintType)
enum class ERanBossViewStatus : uint8
{
	Alive          = 0,
	Countdown      = 1,
	Conditional    = 2,
	Unknown        = 3,
	AwaitingServer = 4
};

// --- 24 TSV Row Definitions ---

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanItemMixMaterial
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MainID = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 SubID = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Count = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanItemMixRecipe
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProductID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Category = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResultMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResultSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResultNum = 1;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 GoldCost = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ActivityPointCost = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float RatePct = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float DurationSec = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ReqLevel = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ReqClassFlags = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ReqContri = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanItemMixMaterial> Materials;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPandoraBoxCatalogEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Index = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float ChancePct = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 GoldPrice = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 EpPrice = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 RareTier = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bIsRare = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanContributionShopItem
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString ShopFile;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString ShopTitle;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CategoryID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString CategoryName;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Damage = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Defense = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResFire = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResIce = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResElec = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResPoison = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResSpirit = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 GenRV = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ContributionPrice = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanCurrencyShopItem
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString ShopFile;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString ShopTitle;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Damage = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Defense = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResFire = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResIce = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResElec = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResPoison = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResSpirit = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 GenRV = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 MoneyPrice = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 GamePointPrice = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 WarChipPrice = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanSkillPurchaseEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 SkillMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 SkillSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 Cost = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanCodexItemSlotDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Grade = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Qty = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanCodexDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CodexID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Category = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Title;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Badge;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 RewardVal = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 NotifyType = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanCodexItemSlotDef> Slots;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanActivityDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ActivityID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 NotifyType = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ObjectType = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ObjectIDMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ObjectIDSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressMax = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 RewardPoint = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString RewardBadge;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Title;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Desc;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanBattlePassMissionDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MissionID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Type = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 TargetMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 TargetSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressMax = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 RewardExp = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Title;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanBattlePassRewardDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Level = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 NormalMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 NormalSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 PremiumMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 PremiumSub = 65535;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanDailyLoginDayDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Day = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 RewardMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 RewardSub = 65535;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPartyFinderMapDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Index = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MapMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MapSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString MapLabel;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPKComboDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ComboIndex = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString LabelKey;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString SoundFile;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanEmoticonDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bUsed = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Motion = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString TermList;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanHelpNodeDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 NodeIndex = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ParentIndex = -1;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Depth = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Title;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Content;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanItemRestrictionEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Scope;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 TargetID = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanMapDropFilterEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MapMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MapSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemSub = 65535;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanClassConstDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ClassIdx = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float WalkVelo = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float RunVelo = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float HP_STR = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float MP_SPI = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float SP_STA = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float HIT_DEX = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float AVOID_DEX = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float DEFENSE_DEX = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float PA_POW = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float PA_DEX = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float SA_POW = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float SA_DEX = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float MA_DEX = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float MA_SPI = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float MA_INT = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float CONV_AP = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float CONV_DP = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float CONV_PA = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float CONV_SA = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString BeginStats;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString LvlUpStats;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString ClassEffect;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanCharsetDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString CharsetStem;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Tribe = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CharClass = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 School = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Sex = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Hair = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 HairColor = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Face = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 StartMapMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 StartMapSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 StartGate = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FVector StartPos = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanChaosMachineMat
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Num = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanChaosMachineDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ReqGroupID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResultGroupID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 Cost = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float ChancePct = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanChaosMachineMat> Materials;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bConsumeMainItem = false;
};

// --- Runtime Protocol State Structs (Consumed by G-M3) ---

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPandoraBoxSlotState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Index = -1;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 Gold = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 EP = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float Rate = 0.0f;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPandoraBoxState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 GoldSetting = 50000;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 EpSetting = 10;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float PremChance = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float ReqDelay = 2.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 OpenCount = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Status = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 LastFeedback = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanPandoraBoxSlotState> Results;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanCodexProgressState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CodexID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Type = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressNow = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressMax = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Quantity = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<int32> SlotItemDone;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<int32> SlotQuantities;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<int32> SlotGrades;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bCompleted = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanActivityProgressState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ActivityID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Type = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressNow = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressMax = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bCompleted = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanBattlePassMissionState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MissionID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Type = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressNow = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProgressMax = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bCompleted = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanBattlePassRewardState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Level = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bNormalClaimed = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bPremiumClaimed = false;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanBattlePassState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Level = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Exp = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bPremium = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TMap<int32, FRanBattlePassMissionState> Missions;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TMap<int32, FRanBattlePassRewardState> Rewards;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanDailyLoginDayState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Day = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bRewardClaimed = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 DailyLoginUnixTime = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanDailyLoginState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 StreakCounter = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float RemainSeconds = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TMap<int32, FRanDailyLoginDayState> Days;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPartyFinderEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 PartyID = -1;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 PartyMembers = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemOption = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MoneyOption = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 LeaderCharID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 LeaderSchool = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 LeaderClass = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString LeaderName;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString MapName;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPartyFinderJoinRequest
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 PartyID = -1;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CharID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 School = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CharClass = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Level = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Name;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanShopSearchQuery
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") FString ItemName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 ReqCharClass = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 SuitType = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 ReqLevel = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int64 MaxPrice = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanShopSearchResultEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString ShopName;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FVector ShopPos = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 Price = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanBossDetailState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 GlobID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MapMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MapSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MobMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MobSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bIsAlive = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float TimerSeconds = -2.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") ERanBossViewStatus Status = ERanBossViewStatus::Unknown;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPlatBuffState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 IndexType = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 DurationTier = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bUsing = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 ExpiryUnixTime = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Attack = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Defense = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Shooting = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Melee = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Energy = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Hitrate = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Avoidrate = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 LastFeedback = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanLiveShopProduct
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Index = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ProductNum = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ItemSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Category = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Stock = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Price = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ShopType = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanLiveShopCartItem
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 Index = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 Quantity = 1;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanLiveShopReceiptEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString OrderHex;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<uint8> OrderBytes;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Units = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 TopupCost = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 OnlineCost = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bGift = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Recipient;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString CommittedUTC;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanLiveShopState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 TopupBalance = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 OnlineBalance = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 LastCatalogResult = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanLiveShopProduct> Catalog;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bHasPendingQuote = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<uint8> PendingOrderBytes;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString PendingOrderHex;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 QuoteResult = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 QuoteExpiresSeconds = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 QuoteTopupCost = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 QuoteOnlineCost = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 QuoteUnits = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bQuoteGift = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString QuoteRecipient;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 LastCommitResult = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanLiveShopReceiptEntry> Receipts;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ReceiptsCapabilities = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ReceiptsTotal = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPersonalLockSlotState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bLocked = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ErrorCount = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString RecoveredPin;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPbgPlayerScoreEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CharID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString CharName;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 School = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CharClass = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Rank = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Kills = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Deaths = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Heal = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Resu = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 TotalScore = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 RewardPoint = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPbgState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") ERanPvpEventState State = ERanPvpEventState::Ended;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float RemainSeconds = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ToBattleSeconds = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 LevelReq = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ContriReq = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 PlayerLimit = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 BattleTime = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bRegistered = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bQueued = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 QueueNum = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 NextStartDay = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 NextStartHour = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 NextStartMinute = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FRanPbgPlayerScoreEntry MyScore;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanPbgPlayerScoreEntry> Rankings;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanPbgPlayerScoreEntry> TopRankings;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanWoeGuildRankEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Index = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ClubID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ClubRanking = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Kills = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Deaths = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MarkVer = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString ClubName;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString LeaderName;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanWoePlayerRankEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Index = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CharID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Ranking = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Kills = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Deaths = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 School = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CharClass = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 HitCount = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Name;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanWoeResuRankEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Index = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CharID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Ranking = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResuNum = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 School = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 CharClass = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString Name;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanWoeState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") ERanPvpEventState State = ERanPvpEventState::Ended;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float RemainSeconds = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ToBattleSeconds = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 LevelReq = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 PlayerLimit = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bRegistered = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 NextStartDay = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 NextStartHour = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 NextStartMinute = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 TowerHolderClubID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 TowerHolderMarkVer = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString TowerClubName;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString TowerLeaderName;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FString LastWinnerClubName;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FRanWoeGuildRankEntry MyGuildRank;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FRanWoePlayerRankEntry MyPlayerRank;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FRanWoeResuRankEntry MyResuRank;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanWoeGuildRankEntry> GuildRankings;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanWoePlayerRankEntry> PlayerRankings;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanWoeResuRankEntry> ResuRankings;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") TArray<FRanWoeGuildRankEntry> LiveKillFeed;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanAutoPilotConfigData
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 Version = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") float HuntRadius = 300.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") bool bFollowLeader = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") bool bAutoReskill = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") TArray<int32> AttackSkillKeys;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") TArray<int32> SupportSkillKeys;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 PetFoodX = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 PetFoodY = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 BuffCardX = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 BuffCardY = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 PetFoodMain = 65535;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 PetFoodSub = 65535;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 BuffCardMain = 65535;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int32 BuffCardSub = 65535;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int64 PetFoodInstance = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanPhaseG") int64 BuffCardInstance = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanAutoPilotState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bActive = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 Reason = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ResultCode = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 RemainingSeconds = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 BangkokDay = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bHasMarker = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MarkerVersion = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MarkerActorID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MarkerCharID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MarkerMapID = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MarkerMapMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 MarkerMapSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FVector MarkerPos = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") FRanAutoPilotConfigData Config;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanAutoPotionState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bActive = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float HPThreshold = 50.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float MPThreshold = 50.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float SPThreshold = 50.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 LastFeedback = 0;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanActiveSkillFactSlot
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 SlotIndex = -1;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") bool bActive = false;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 SkillMain = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 SkillSub = 65535;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 SkillLevel = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") float AgeSeconds = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 TransformSkinID = -1;
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanPhaseGAccountCurrencies
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 WarChips = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 GamePoints = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 PlayTime = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int64 PlayPoint = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 PPoints = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 VPoints = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ActivityPoint = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 ContributionPoint = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 GachaPromisePoint = 0;
	UPROPERTY(BlueprintReadOnly, Category = "RanPhaseG") int32 DayStreakCounter = 0;
};
