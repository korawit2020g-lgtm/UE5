#pragma once

#include "CoreMinimal.h"
#include "RanPhaseGTypes.h"

class ARanPlayerController;
class URanNetBridgeSubsystem;
class SOverlay;
class SWidget;
class SBox;
class SBorder;
class SVerticalBox;
class SHorizontalBox;
class STextBlock;
class SEditableTextBox;
class SScrollBox;

/**
 * Phase G Slate UI Manager (21 WindowKeys + AutoPotion + BuffBar + FeatureHub + Nurse Self-Buff).
 * Respects UiThemeMode, GetThaiFont, MakeRanWindowFrame, zero Win32 runtime APIs,
 * and exposes the frozen G-M3 <-> G-M4 audit seam (friend FRanPhaseGAudit + OpenWindowByKey).
 */
class RANNETBRIDGE_API FRanPhaseGWindows
{
	friend class FRanPhaseGAudit;

public:
	void BuildWindows(ARanPlayerController* PC, TSharedPtr<SOverlay> RootOverlay);
	void RefreshVisibility(ARanPlayerController* PC);
	void Tick(ARanPlayerController* PC, float DeltaTime);

	/** Frozen G-M3 <-> G-M4 Seam Contract (SPEC_PHASE_G.md §6.1). */
	bool OpenWindowByKey(ARanPlayerController* PC, const FString& WindowKey, bool bVisible = true);

	void CloseAllWindows(ARanPlayerController* PC);
	bool IsAnyWindowOpen() const;
	bool IsCursorOverWindow() const;

	void SetActiveNpcContext(int32 CrowGlobID, int32 CrowMainID, int32 CrowSubID, const FString& ShopFile = FString());
	void OpenNurseSelfBuffConfirm(ARanPlayerController* PC, int32 Mode, int32 CrowGlobID, int32 CrowMainID, int32 CrowSubID);
	void ToggleFeatureHub(ARanPlayerController* PC);
	void ToggleAutoPotionWindow(ARanPlayerController* PC);

	void RefreshAllOpenWindows(ARanPlayerController* PC);
	void RefreshDomain(ARanPlayerController* PC, FName Domain);
	void RefreshBuffBar(ARanPlayerController* PC);
	void ExecuteAutoPilotClientTick(ARanPlayerController* PC, float DeltaTime);

private:
	struct FWindowSlot
	{
		FString Key;
		TSharedPtr<SWidget> RootBox;
		bool bOpen = false;
	};

	TMap<FString, FWindowSlot> Windows;
	TWeakObjectPtr<ARanPlayerController> CachedPC;

	// Extra non-21 modal/hub/HUD slots
	TSharedPtr<SWidget> FeatureHubBox;
	bool bFeatureHubOpen = false;

	TSharedPtr<SWidget> AutoPotionWindowBox;
	bool bAutoPotionWindowOpen = false;

	TSharedPtr<SWidget> NurseConfirmBox;
	TSharedPtr<STextBlock> NurseConfirmText;
	bool bNurseConfirmOpen = false;
	int32 NurseMode = 1;
	int32 NurseGlobID = 0;
	int32 NurseNativeID = 0;

	TSharedPtr<SWidget> BuffBarContainerBox;
	TSharedPtr<SHorizontalBox> BuffBarRowBox;
	float BuffBarRefreshAccum = 0.0f;

	// Active NPC Context (for CurrencyShop, ContributionShop, ChaosMachine)
	int32 ActiveNpcGlobID = 0;
	int32 ActiveNpcMainID = 0;
	int32 ActiveNpcSubID = 0;
	FString ActiveNpcShopFile;

	// 1. ItemMix
	TSharedPtr<SVerticalBox> ItemMixListBox;
	TSharedPtr<STextBlock> ItemMixDetailText;
	TSharedPtr<STextBlock> ItemMixProgressText;
	TSharedPtr<SBorder> ItemMixProgressFill;
	int32 ItemMixFilterCat = -1;
	int32 SelectedItemMixProductID = -1;

	// 2. Pandora
	TSharedPtr<STextBlock> PandoraHeaderText;
	TSharedPtr<SVerticalBox> PandoraGridBox;
	TSharedPtr<STextBlock> PandoraStatusText;
	bool bPandoraCatalogTab = false;

	// 3. Codex
	TSharedPtr<STextBlock> CodexSummaryText;
	TSharedPtr<SVerticalBox> CodexListBox;
	TSharedPtr<SVerticalBox> CodexSlotsBox;
	int32 SelectedCodexID = -1;

	// 4. Activity
	TSharedPtr<STextBlock> ActivityHeaderText;
	TSharedPtr<SVerticalBox> ActivityListBox;
	int32 ActivityFilterMode = 0; // 0=All, 1=Incomplete, 2=Completed
	int32 ActivityPage = 0;

	// 5. BattlePass
	TSharedPtr<STextBlock> BattlePassHeaderText;
	TSharedPtr<SVerticalBox> BattlePassContentBox;
	int32 BattlePassTab = 0; // 0=Missions, 1=Rewards

	// 6. DailyLogin
	TSharedPtr<STextBlock> DailyLoginHeaderText;
	TSharedPtr<SVerticalBox> DailyLoginGridBox;

	// 7. PartyFinder
	TSharedPtr<STextBlock> PartyFinderMapText;
	TSharedPtr<SVerticalBox> PartyFinderListBox;
	TSharedPtr<STextBlock> PartyFinderStatusText;
	TSharedPtr<SWidget> PartyFinderPopupBox;
	TSharedPtr<STextBlock> PartyFinderPopupText;
	int32 SelectedPartyFinderMapIdx = 0;
	float PartyFinderSearchCD = 0.0f;
	float PartyFinderJoinCD = 0.0f;

	// 8. ShopSearch
	TSharedPtr<SEditableTextBox> ShopSearchInputBox;
	TSharedPtr<SVerticalBox> ShopSearchSuggestBox;
	TSharedPtr<SVerticalBox> ShopSearchResultBox;
	TSharedPtr<STextBlock> ShopSearchPageText;

	// 9. Gacha
	TSharedPtr<STextBlock> GachaHeaderText;
	TSharedPtr<SVerticalBox> GachaCouponListBox;
	TSharedPtr<STextBlock> GachaStatusText;

	// 10. BossViewer
	TSharedPtr<SVerticalBox> BossViewerListBox;
	TSharedPtr<STextBlock> BossViewerStatusText;
	float BossViewerTickAccum = 0.0f;

	// 11. PlatBuff
	TSharedPtr<STextBlock> PlatBuffHeaderText;
	TSharedPtr<STextBlock> PlatBuffStatusText;
	int32 SelectedPlatBuffType = 1;
	int32 SelectedPlatBuffDuration = 0;
	bool bPlatBuffUseGold = true;

	// 12. GameItemShop (LiveShop)
	TSharedPtr<STextBlock> LiveShopHeaderText;
	TSharedPtr<SVerticalBox> LiveShopCatalogBox;
	TSharedPtr<SVerticalBox> LiveShopCartBox;
	TSharedPtr<STextBlock> LiveShopQuoteText;
	TSharedPtr<SEditableTextBox> LiveShopRecipientBox;
	int32 LiveShopTab = 0; // 0=Topup, 1=Online, 2=Receipts
	bool bLiveShopGift = false;
	TArray<FRanLiveShopCartItem> LiveShopCart;

	// 13. PersonalLock
	TSharedPtr<STextBlock> PersonalLockStatusText;
	TSharedPtr<SVerticalBox> PersonalLockSlotsBox;
	TSharedPtr<SEditableTextBox> LockPinInputBox;
	TSharedPtr<SEditableTextBox> LockPin2InputBox;
	TSharedPtr<SEditableTextBox> LockOldPinInputBox;
	ERanPersonalLockSlot SelectedLockSlot = ERanPersonalLockSlot::Equip;

	// 14. AutoPilot
	TSharedPtr<STextBlock> AutoPilotHeaderText;
	TSharedPtr<STextBlock> AutoPilotConfigText;
	TSharedPtr<SVerticalBox> AutoPilotSkillPickBox;
	FRanAutoPilotConfigData DraftAutoPilotConfig;
	bool bAutoPilotConfigSynced = false;
	float AutoPilotAttackTimer = 0.0f;
	float AutoPilotSupportTimer = 0.0f;
	float AutoPilotConsumableTimer = 0.0f;
	int32 AutoPilotSkillSeqIdx = 0;
	int32 AutoPilotSupportSeqIdx = 0;
	TMap<int32, float> AutoPilotSupportCooldowns;

	// 15. Help (69-node tree + search + TipRegistry)
	TSharedPtr<SEditableTextBox> HelpSearchBox;
	TSharedPtr<STextBlock> HelpTipBannerText;
	TSharedPtr<SVerticalBox> HelpTreeListBox;
	TSharedPtr<STextBlock> HelpContentTitleText;
	TSharedPtr<STextBlock> HelpContentBodyText;
	int32 SelectedHelpNodeIdx = 0;
	TSet<int32> ExpandedHelpNodes;

	// 16. PBG
	TSharedPtr<STextBlock> PbgHeaderText;
	TSharedPtr<SVerticalBox> PbgScoreListBox;

	// 17. WoE
	TSharedPtr<STextBlock> WoeHeaderText;
	TSharedPtr<SVerticalBox> WoeRankListBox;
	int32 WoeRankTab = 0; // 0=Guild, 1=Player, 2=Resu

	// 18. ContributionShop
	TSharedPtr<STextBlock> ContriShopHeaderText;
	TSharedPtr<SVerticalBox> ContriShopCatBox;
	TSharedPtr<SVerticalBox> ContriShopListBox;
	int32 SelectedContriCatID = -1;

	// 19. CurrencyShop
	TSharedPtr<STextBlock> CurrencyShopHeaderText;
	TSharedPtr<SVerticalBox> CurrencyShopListBox;

	// 20. SkillPurchase
	TSharedPtr<STextBlock> SkillPurchaseHeaderText;
	TSharedPtr<SVerticalBox> SkillPurchaseListBox;

	// 21. ChaosMachine
	TSharedPtr<STextBlock> ChaosMachineHeaderText;
	TSharedPtr<SVerticalBox> ChaosMachineListBox;
	int32 SelectedChaosInvenX = -1;
	int32 SelectedChaosInvenY = -1;

	// AutoPotion UI controls
	TSharedPtr<STextBlock> AutoPotionStatusText;
	float DraftAutoPotHP = 55.0f;
	float DraftAutoPotMP = 40.0f;
	float DraftAutoPotSP = 30.0f;
	bool bDraftAutoPotActive = false;
	bool bDraftAutoPotSynced = false;

	// Refresh helpers per window
	void RefreshItemMix(ARanPlayerController* PC);
	void RefreshPandora(ARanPlayerController* PC);
	void RefreshCodex(ARanPlayerController* PC);
	void RefreshActivity(ARanPlayerController* PC);
	void RefreshBattlePass(ARanPlayerController* PC);
	void RefreshDailyLogin(ARanPlayerController* PC);
	void RefreshPartyFinder(ARanPlayerController* PC);
	void RefreshShopSearch(ARanPlayerController* PC);
	void RefreshGacha(ARanPlayerController* PC);
	void RefreshBossViewer(ARanPlayerController* PC);
	void RefreshPlatBuff(ARanPlayerController* PC);
	void RefreshLiveShop(ARanPlayerController* PC);
	void RefreshPersonalLock(ARanPlayerController* PC);
	void RefreshAutoPilot(ARanPlayerController* PC);
	void RefreshHelp(ARanPlayerController* PC);
	void RefreshPbg(ARanPlayerController* PC);
	void RefreshWoe(ARanPlayerController* PC);
	void RefreshContriShop(ARanPlayerController* PC);
	void RefreshCurrencyShop(ARanPlayerController* PC);
	void RefreshSkillPurchase(ARanPlayerController* PC);
	void RefreshChaosMachine(ARanPlayerController* PC);
	void RefreshAutoPotionUI(ARanPlayerController* PC);

	static TSharedRef<SWidget> MakePgBtn(ARanPlayerController* PC, const FString& Label, FOnClicked OnClick, float Height = 22.0f, bool bAccent = false);
	static int32 CountBagItem(ARanPlayerController* PC, int32 M, int32 S);
};
