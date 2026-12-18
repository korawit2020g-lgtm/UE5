#pragma once

#include "CoreMinimal.h"
#include "RanNetBridgeSubsystem.h"
#include "RanMinimapWidget.h"
#include "Input/Reply.h"
#include "Styling/SlateTypes.h"
#include "Framework/SlateDelegates.h"

class ARanPlayerController;
class IToolTip;
class SWidget;
class SBox;
class SBorder;
class SVerticalBox;
class SHorizontalBox;
class STextBlock;
class SEditableTextBox;
class SImage;
struct FSlateBrush;

/**
 * Step 7 (v3.7.0): 100% PC Client Parity Windows & XML-Faithful NPC Dialogue / Shop Grids.
 * Encapsulated friend helper on ARanPlayerController owning:
 * - DIALOGUE_WINDOW (uiinnercfg02.xml)
 * - MARKET_WINDOW (CrowSale 6x8 grid + Buy/Sell via Hold)
 * - NPCSHOP_WINDOW (2x10 cards + category sidebar + Purchase 4607)
 * - NPC_ITEM_EXCHANGE_WINDOW (5 recipe rows + Exchange 4673)
 * - QUEST_WINDOW [T] (Active/Completed tabs, Abandon 3652, Complete 3675)
 * - LARGEMAP_WINDOW [M] (GLMapAxisInfo projection, click-to-move, Boss/NPC/Gate/Party/Friend markers, gate warp confirm)
 * - ITEMBANK_WINDOW [B] (Live 3580/3582 Charged Items + Item Mall controls)
 * - GAME_MENU [Esc/O] (Settings, Audio, Graphics, CharSelect, Exit)
 * - Parity extensions for Inventory [I] (Comparison tooltips, Split Stack 3314, Grinding 3502/3503),
 *   Skills [K] (Class 4-tab ranges sorted by Grade, prereqs, Skill Up 3404, Skillbook Learn 3402),
 *   and Character [C] (PutOn 2485 tooltips, Resistances, PK/Bright/Living/Activity/Contribution).
 */
class RANNETBRIDGE_API FRanParityWindows
{
	friend class FRanPhaseGWindows;
public:
	void BuildWindows(ARanPlayerController* PC, TSharedPtr<SWidget>& RootOverlayWidget);
	void RefreshVisibility(ARanPlayerController* PC);
	void Tick(ARanPlayerController* PC, float DeltaTime);

	// NPC Dialogue & Shops
	void OpenDialogueForNpc(ARanPlayerController* PC, const FString& NpcName, int32 NpcGlobID, int32 NpcMainID, int32 NpcSubID);
	void OpenMarketForNpc(ARanPlayerController* PC, int32 NpcMainID, int32 NpcSubID, int32 NpcGlobID);
	void OpenNpcShopForNpc(ARanPlayerController* PC, int32 NpcMainID, int32 NpcSubID);
	void OpenExchangeForNpc(ARanPlayerController* PC, int32 NpcMainID, int32 NpcSubID);
	void CloseAllNpcShopWindows(ARanPlayerController* PC);

	// Inventory / Skills / Character / Grind / Split
	TSharedRef<IToolTip> BuildItemToolTip(
		ARanPlayerController* PC,
		int32 MainID,
		int32 SubID,
		const FRanInvenItemInfo* InvenOpt = nullptr,
		const FRanCrowSaleItemEntry* SaleOpt = nullptr,
		const FRanPutOnItemInfo* PutOnOpt = nullptr,
		int32 EquipSlotHint = -1,
		int32 DisguiseMainHint = -1,
		int32 DisguiseSubHint = -1);

	TSharedRef<IToolTip> BuildSkillToolTip(
		ARanPlayerController* PC,
		const FRanSkillMeta& Meta,
		int32 LearnedLevel,
		bool bLearned);

	void RefreshSkillWindow(ARanPlayerController* PC);
	void RefreshCharacterWindow(ARanPlayerController* PC);
	void RefreshInventoryExtras(ARanPlayerController* PC);
	void OpenSplitModalForItem(ARanPlayerController* PC, int32 PosX, int32 PosY);
	void CloseSplitModal() { bSplitModalOpen = false; }
	bool TryHandleInventoryClickInParityMode(ARanPlayerController* PC, int32 PosX, int32 PosY);

	void RefreshUpgradeWindow(ARanPlayerController* PC);
	void RefreshQuestWindow(ARanPlayerController* PC);
	void RefreshWorldMapWindow(ARanPlayerController* PC, bool bForceReloadMapTex = false);
	void RefreshItemBankWindow(ARanPlayerController* PC);
	void ToggleGameMenu(ARanPlayerController* PC);
	void ShowInspectWindow(ARanPlayerController* PC, const FRanInspectCharInfo& Info);
	void CloseInspectWindow(ARanPlayerController* PC);
	void ShowFriendInviteModal(ARanPlayerController* PC, const FString& RequesterName);
	void CloseFriendInviteModal(ARanPlayerController* PC);
	bool IsInspectWindowOpen() const { return bInspectWindowOpen; }
	bool IsFriendInviteOpen() const { return bFriendInviteOpen; }

	// Phase B (v4.4.0) M2A -> M2B Public Interface: Dedicated Friend [F], Party [P], Whisper Focus & PhaseB Test Hook
	void ToggleFriendWindow(ARanPlayerController* PC);
	void TogglePartyWindow(ARanPlayerController* PC);
	void CloseFriendWindow(ARanPlayerController* PC);
	void ClosePartyWindow(ARanPlayerController* PC);
	bool IsFriendWindowOpen() const { return bFriendWindowOpen; }
	bool IsPartyWindowOpen() const { return bPartyWindowOpen; }
	void RefreshFriendWindow(ARanPlayerController* PC);
	void RefreshPartyWindow(ARanPlayerController* PC);
	void FocusWhisperChat(ARanPlayerController* PC, const FString& TargetName);
	static TFunction<void(ARanPlayerController*)> PhaseBTestMockCallback;

	// Phase E (v4.7.0) M4: Bus Station UI, Taxi Card UI & Set Option Tooltip Audit
	void OpenBusWindowForNpc(ARanPlayerController* PC, const FString& TalkFile, int32 NpcGlobID, const FString& ExplicitBusFile = FString());
	void CloseBusWindow(ARanPlayerController* PC);
	bool IsBusWindowOpen() const { return bBusWindowOpen; }
	void OpenTaxiWindow(ARanPlayerController* PC, int32 InvenPosX, int32 InvenPosY);
	void CloseTaxiWindow(ARanPlayerController* PC);
	bool IsTaxiWindowOpen() const { return bTaxiWindowOpen; }
	void OnBusFeedbackReceived(ARanPlayerController* PC, int32 FeedbackCode);
	void OnTaxiFeedbackReceived(ARanPlayerController* PC, int32 FeedbackCode);
	FString BuildSetOptionTooltipAuditText(ARanPlayerController* PC, int32 SetID, int32& OutWidgetTextLen);

	// Server feedback callbacks
	void OnGrindingResult(ARanPlayerController* PC, bool bSucceeded, bool bReset, bool bTerminate, int32 AntiDisappear, int32 GrindFB);
	void OnNpcSellResult(ARanPlayerController* PC, bool bSuccess, const FString& Message);
	void OnNpcShopPurchaseResult(ARanPlayerController* PC, bool bSuccess, int32 FeedbackCode, const FString& Message);
	void OnNpcExchangeResult(ARanPlayerController* PC, bool bSuccess, int32 FeedbackCode, const FString& Message);
	void OnLearnSkillFeedback(ARanPlayerController* PC, int32 SkillMainID, int32 SkillSubID, int32 ItemMainID, int32 ItemSubID, int32 CheckCode);
	void OnFriendListUpdated(ARanPlayerController* PC, const TArray<FRanFriendInfo>& Friends);
	void OnChargedItemListUpdated(ARanPlayerController* PC, const TArray<FRanChargedItemInfo>& Items);
	void OnChargedItemGetFeedback(ARanPlayerController* PC, int32 FeedbackCode, int32 ItemMainID, int32 ItemSubID);

	// Verification & Audit
	void RunTestPanelsCommand(ARanPlayerController* PC);
	void EmitStep7Audit(ARanPlayerController* PC, const FString& ContextTag);

	TSharedPtr<SWidget> GetWorldMapWindowBox() const { return WorldMapWindowBox; }
	TSharedPtr<SWidget> GetInventoryExtrasBox() const { return InventoryExtrasBar; }
	bool IsSellModeActive() const { return bMarketSellMode; }

private:
	void RefreshDialogueUI(ARanPlayerController* PC);
	void OnDialogueAnswerClicked(ARanPlayerController* PC, int32 AnswerIndex);
	void RefreshMarketUI(ARanPlayerController* PC);
	void RefreshNpcShopUI(ARanPlayerController* PC);
	void RefreshNpcExchangeUI(ARanPlayerController* PC);
	void RefreshSplitModalUI(ARanPlayerController* PC);
	void RefreshFriendListUI(ARanPlayerController* PC);
	void RefreshBusWindow(ARanPlayerController* PC);
	void RefreshTaxiWindow(ARanPlayerController* PC);
	int32 CountBusTicketsInInventory(ARanPlayerController* PC) const;

	void ResolveClassSkillRange(const ARanPlayerController* PC, int32& OutMinIdx, int32& OutMaxIdx, FString& OutClassLabel, const TCHAR* (&OutTabNames)[4]) const;
	bool FindSkillBookInInventory(const ARanPlayerController* PC, int32 SkillMainID, int32 SkillSubID, int32& OutPosX, int32& OutPosY) const;
	TSharedPtr<FSlateBrush> GetCachedIconBrush(ARanPlayerController* PC, const FString& Stem, int32 IconX, int32 IconY, float Size);
	TSharedPtr<FSlateBrush> GetDialogueTopicIcon(ARanPlayerController* PC, int32 ActionType, int32 ActionNo);
	TSharedRef<SWidget> MakeCompactButton(ARanPlayerController* PC, const FString& Label, FOnClicked OnClick, float Height = 22.0f, bool bGold = false);

	// Brush cache kept alive for Slate
	TMap<FString, TSharedPtr<FSlateBrush>> CachedIconBrushes;
	TArray<TSharedPtr<FSlateBrush>> TransientBrushes;

	// ---- DIALOGUE_WINDOW ----
	TSharedPtr<SWidget> DialogueWindowBox;
	TSharedPtr<STextBlock> DialogueNpcHeaderText;
	TSharedPtr<STextBlock> DialogueQuestionText;
	TSharedPtr<SVerticalBox> DialogueAnswersListBox;
	FString ActiveNpcName;
	int32 ActiveNpcGlobID = 0;
	int32 ActiveNpcMainID = -1;
	int32 ActiveNpcSubID = -1;
	FString ActiveTalkFile;
	int32 ActiveDialogID = 1;
	FRanNpcDialoguePage CurrentDialoguePage;

	// ---- MARKET_WINDOW (CrowSale 6x8) ----
	TSharedPtr<SWidget> MarketWindowBox;
	TSharedPtr<STextBlock> MarketHeaderText;
	TSharedPtr<STextBlock> MarketTabTexts[3];
	TSharedPtr<SBorder> MarketTabBorders[3];
	TSharedPtr<SVerticalBox> MarketGridBox;
	TSharedPtr<STextBlock> MarketSelectedText;
	TSharedPtr<STextBlock> MarketGoldText;
	TSharedPtr<STextBlock> MarketSellModeBtnText;
	TSharedPtr<SHorizontalBox> MarketSellBagRow;
	int32 ActiveMarketTab = 0;
	int32 SelectedMarketPosX = -1;
	int32 SelectedMarketPosY = -1;
	int32 MarketBuyQty = 1;
	bool bMarketSellMode = false;
	TArray<FRanCrowSaleItemEntry> ActiveMarketAllItems;

	// ---- NPCSHOP_WINDOW (2x10 cards + category sidebar) ----
	TSharedPtr<SWidget> NpcShopWindowBox;
	TSharedPtr<STextBlock> NpcShopHeaderText;
	TSharedPtr<SVerticalBox> NpcShopGridBox;
	TSharedPtr<SVerticalBox> NpcShopCategoryBox;
	TSharedPtr<STextBlock> NpcShopPageText;
	TSharedPtr<STextBlock> NpcShopGoldText;
	TSharedPtr<STextBlock> NpcShopStatusText;
	TArray<FRanNpcShopItemEntry> ActiveNpcShopAllItems;
	int32 ActiveNpcShopType = -1;
	int32 NpcShopPage = 0;
	int32 SelectedNpcShopMain = -1;
	int32 SelectedNpcShopSub = -1;
	int32 SelectedNpcShopItemType = 0;
	int32 SelectedNpcShopOption = 0;
	bool bNpcShopConfirm = true;
	bool bFriendListBuiltForMapOpen = false;

	// ---- NPC_ITEM_EXCHANGE_WINDOW (5 rows/page) ----
	TSharedPtr<SWidget> NpcExchangeWindowBox;
	TSharedPtr<STextBlock> NpcExchangeHeaderText;
	TSharedPtr<SVerticalBox> NpcExchangeListBox;
	TSharedPtr<STextBlock> NpcExchangePageText;
	TSharedPtr<STextBlock> NpcExchangeStatusText;
	TArray<FRanExchangeRecipeEntry> ActiveExchangeRecipes;
	int32 NpcExchangePage = 0;

	// ---- Inventory Extras: Split Stack Modal + Action Bar ----
	TSharedPtr<SWidget> InventoryExtrasBar;
	TSharedPtr<SWidget> SplitStackModalBox;
	TSharedPtr<STextBlock> SplitItemLabelText;
	TSharedPtr<SEditableTextBox> SplitCountInputBox;
	int32 SplitPosX = -1;
	int32 SplitPosY = -1;
	int32 SplitMaxCount = 1;
	bool bSplitModalOpen = false;

	// ---- Grind / Upgrade Window [U] ----
	TSharedPtr<SWidget> GrindWindowBox;
	TSharedPtr<STextBlock> GrindTargetText;
	TSharedPtr<STextBlock> GrindStoneText;
	TSharedPtr<STextBlock> GrindResultText;
	TSharedPtr<SVerticalBox> GrindEquipListBox;
	TSharedPtr<SVerticalBox> GrindStoneListBox;
	int32 SelectedGrindTargetX = -1;
	int32 SelectedGrindTargetY = -1;
	int32 SelectedGrindStoneX = -1;
	int32 SelectedGrindStoneY = -1;

	// ---- QUEST_WINDOW [T] ----
	TSharedPtr<SWidget> QuestWindowBox;
	TSharedPtr<SBorder> QuestTabBorders[2];
	TSharedPtr<STextBlock> QuestTabTexts[2];
	TSharedPtr<SVerticalBox> QuestListBox;
	TSharedPtr<STextBlock> QuestDetailTitleText;
	TSharedPtr<STextBlock> QuestDetailBodyText;
	int32 ActiveQuestTab = 0; // 0=Active, 1=Completed
	int32 SelectedQuestID = -1;

	// ---- LARGEMAP_WINDOW [M] + Friend List ----
	TSharedPtr<SWidget> WorldMapWindowBox;
	TSharedPtr<STextBlock> WorldMapTitleText;
	TSharedPtr<SRanWorldMapCanvas> WorldMapCanvas;
	TSharedPtr<STextBlock> WorldMapCoordsText;
	TSharedPtr<STextBlock> WorldMapLegendText;
	TSharedPtr<SWidget> WorldMapGateConfirmBox;
	TSharedPtr<STextBlock> WorldMapGateConfirmText;
	TSharedPtr<SVerticalBox> WorldMapFriendListBox;
	TSharedPtr<FSlateBrush> LoadedWorldMapBrush;
	FString LoadedWorldMapTexStem;
	FRanMapRegistryEntry CurrentMapAxis;
	bool bHasMoveDest = false;
	FVector MoveDestRanPos = FVector::ZeroVector;
	int32 PendingWarpGateID = -1;
	int32 PendingWarpDestMain = -1;
	int32 PendingWarpDestSub = -1;
	FString PendingWarpLabel;

	// ---- ITEMBANK_WINDOW [B] (5x10 Icon Grid) & ITEMSHOP_WINDOW [U] ----
	TSharedPtr<SWidget> ItemBankWindowBox;
	TSharedPtr<SWidget> ItemShopWindowBox;
	TSharedPtr<SVerticalBox> ChargedItemListBox;
	TSharedPtr<STextBlock> ItemBankStatusText;
	TSharedPtr<SWidget> ItemBankConfirmBox;
	TSharedPtr<STextBlock> ItemBankConfirmText;
	TSharedPtr<SEditableTextBox> ParityMarketSearchBox;
	TSharedPtr<STextBlock> ParityMarketSearchResultText;
	bool bItemBankConfirmOpen = false;
	int32 PendingClaimDwID = 0;
	FString PendingClaimPurKey;
	FString PendingClaimItemName;

	// ---- FRIEND_WINDOW [F] (320x400) ----
	TSharedPtr<SWidget> FriendWindowBox;
	TSharedPtr<SBorder> FriendTabBorders[2];
	TSharedPtr<STextBlock> FriendTabTexts[2];
	TSharedPtr<SVerticalBox> FriendListBox;
	TSharedPtr<SEditableTextBox> FriendAddInputBox;
	TSharedPtr<STextBlock> FriendStatusText;
	bool bFriendWindowOpen = false;
	int32 ActiveFriendTab = 0; // 0=Friends, 1=Blocked
	FString SelectedFriendName;

	// ---- PARTY_WINDOW [P] (390x460) ----
	TSharedPtr<SWidget> PartyWindowBox;
	TSharedPtr<STextBlock> PartyHeaderText;
	TSharedPtr<SVerticalBox> PartyMemberListBox;
	TSharedPtr<SWidget> PartyInviteInlineBox;
	TSharedPtr<STextBlock> PartyInviteInlineText;
	TSharedPtr<STextBlock> PartyOptionSummaryText;
	TSharedPtr<SWidget> PartyTransferLeaderBtnBox;
	TSharedPtr<SWidget> PartyKickMemberBtnBox;
	TSharedPtr<SWidget> PartyLeaderOptionsBox;
	TSharedPtr<STextBlock> PartyItemOptText;
	TSharedPtr<STextBlock> PartyMoneyOptText;
	TSharedPtr<STextBlock> PartyPrivateToggleText;
	bool bPartyWindowOpen = false;
	int32 SelectedPartyMemberGaeaID = -1;
	int32 EditPartyItemOpt = 0;
	int32 EditPartyMoneyOpt = 0;
	bool bEditPartyPrivate = false;
	bool bPartyOptSyncedFromNet = false;

	// ---- INSPECT_WINDOW (P2P View Equipment) ----
	TSharedPtr<SWidget> InspectWindowBox;
	TSharedPtr<STextBlock> InspectHeaderText;
	TSharedPtr<STextBlock> InspectStatsText;
	TSharedPtr<SVerticalBox> InspectEquipListBox;
	bool bInspectWindowOpen = false;
	FRanInspectCharInfo CachedInspectInfo;

	// ---- FRIEND_INVITE_MODAL ----
	TSharedPtr<SWidget> FriendInviteBox;
	TSharedPtr<STextBlock> FriendInviteText;
	bool bFriendInviteOpen = false;
	FString PendingFriendRequester;

	// ---- GAME_MENU [Esc] ----
	TSharedPtr<SWidget> GameMenuWindowBox;
	TSharedPtr<STextBlock> GameMenuStatusText;

	// ---- BUSSTATION_WINDOW (EM_BUSSTATION) ----
	TSharedPtr<SWidget> BusWindowBox;
	TSharedPtr<STextBlock> BusHeaderText;
	TSharedPtr<STextBlock> BusTicketText;
	TSharedPtr<SVerticalBox> BusStopListBox;
	TSharedPtr<STextBlock> BusStatusText;
	bool bBusWindowOpen = false;
	int32 BusNpcGlobID = 0;
	FString BusSourceFile;
	TArray<FRanTransportStop> CachedBusStops;
	int32 SelectedBusStopIdx = -1;

	// ---- TAXI_WINDOW (ITEM_TAXI_CARD == 54) ----
	TSharedPtr<SWidget> TaxiWindowBox;
	TSharedPtr<STextBlock> TaxiHeaderText;
	TSharedPtr<STextBlock> TaxiFareSummaryText;
	TSharedPtr<SVerticalBox> TaxiStopListBox;
	TSharedPtr<STextBlock> TaxiStatusText;
	bool bTaxiWindowOpen = false;
	int32 TaxiInvenPosX = -1;
	int32 TaxiInvenPosY = -1;
	TArray<FRanTransportStop> CachedTaxiStops;
	int32 SelectedTaxiStopIdx = -1;

	// Test / Audit tracking
	bool bTestPanelsExecuted = false;
	float TestPanelsDelay = 0.0f;
	int32 LastRenderedDialogueAnswers = 0;
	int32 LastRenderedMarketItems = 0;
	int32 LastRenderedNpcShopItems = 0;
	int32 LastRenderedExchangeRecipes = 0;
	int32 LastRenderedGunnerSkillCount = 0;
};
