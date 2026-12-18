#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "RanNetBridgeSubsystem.h"
#include "RanKeySettings.h"
#include "Styling/SlateTypes.h"
#include "Framework/SlateDelegates.h"
#include "Engine/Texture2D.h"
#include "UObject/StrongObjectPtr.h"
#include "RanGameMode.generated.h"

class SWidget;
class SVerticalBox;
class SHorizontalBox;
class SScrollBox;
class SButton;
class SEditableTextBox;
class STextBlock;
class SProgressBar;
class SSlider;
class SImage;
class SBox;
class SBorder;
struct FSlateBrush;
class UTextRenderComponent;
class UWidgetComponent;
class USkeletalMeshComponent;
class USkeletalMesh;
class UAnimSequence;
class UMaterialInstanceDynamic;
class UTexture2D;
class SRanMinimapWidget;
class FRanRemotePlayerManager;
class FRanNpcAnimHelper;
class FRanMapVisualsHelper;
class FRanVfxAudioManager;
class FRanQuickbarSync;
class FRanParityWindows;
class FRanWarAndPetHelper;
class FRanPhaseGWindows;
class FRanPhaseGAudit;
class SRanQuickSlotCell;
class UNiagaraSystem;
class USoundWave;
class UMaterialInterface;

UCLASS()
class RANNETBRIDGE_API URanCombatShakeModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	void TriggerImpulse(float Intensity = 1.0f);

	virtual void ModifyCamera(
		float DeltaTime,
		FVector ViewLocation,
		FRotator ViewRotation,
		float FOV,
		FVector& NewViewLocation,
		FRotator& NewViewRotation,
		float& NewFOV) override;

private:
	float RemainingTime = 0.0f;
	float TotalDuration = 0.18f;
	float Amplitude = 1.0f;
	float Elapsed = 0.0f;
};

/**
 * RAN-style PlayerController (Phase 1 Upgraded):
 * - Thai-font Slate Login -> Character Select -> In-World HUD (HP/MP/SP Bars, Gold, EXP, Target HP Bar) + Live Chat Box
 * - Camera-facing Nameplates with live HP on all NPCs/Mobs/Players
 * - 3D Floating Damage Numbers (-DMG / CRIT / MISS)
 * - 3D Dropped Items & Gold with Click-to-Pickup and 'G' Nearest Pickup + DROP_OUT cleanup
 * - Supports WASD, Space jump, Left-Click-to-Move / Target / Pickup, F to Attack, G to Pickup, Right-Click orbit, Wheel zoom
 * - Supports -RanAutoTest CLI switch for automated end-to-end verification
 */
UCLASS()
class RANNETBRIDGE_API ARanPlayerController : public APlayerController
{
	GENERATED_BODY()
	friend class FRanRemotePlayerManager;
	friend class FRanNpcAnimHelper;
	friend class FRanMapVisualsHelper;
	friend class FRanVfxAudioManager;
	friend class FRanQuickbarSync;
	friend class FRanParityWindows;
	friend class FRanWarAndPetHelper;
	friend class FRanPhaseGWindows;
	friend class FRanPhaseGAudit;

public:
	ARanPlayerController();

	bool IsAudioMuted() const { return bAudioMuted; }
	bool IsCombatShakeEnabled() const { return bCombatShakeEnabled; }
	bool IsCharRimAndDofEnabled() const { return bCharRimAndDofEnabled; }
	int32 GetActiveGraphicsQuality() const { return ActiveGraphicsQuality; }
	int32 GetUiThemeMode() const { return UiThemeMode; }
	TSharedPtr<FSlateBrush> GetSoftTooltipPanelBrush() const { return SoftTooltipPanelBrush; }
	void TriggerCombatMicroShake(float Intensity = 1.0f);
	bool IsInWorldGameplay() const { return UIPhase == 2; }
	bool IsDevToolsEnabled() const;
	bool IsStyle3AuditEnabled() const;
	bool IsForcePKDown() const { return bForcePKHeld; }
	void OpenSettingsToTab(int32 TabIdx);
	void PlayFootstepSfx(const FVector& WorldLoc);
	void InspectRemotePMarket(int32 SellerGaeaID);
	FSlateFontInfo GetThaiFont(int32 Size) const;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PlayerTick(float DeltaTime) override;

private:
	struct FSyncedEntity
	{
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<UTextRenderComponent> Nameplate;
		TSharedPtr<STextBlock> NameplateText;
		TWeakObjectPtr<USkeletalMeshComponent> SkelMesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> BodyMat;
		TWeakObjectPtr<UMaterialInstanceDynamic> HitFlashMID;
		FLinearColor BaseColor = FLinearColor(0.92f, 0.45f, 0.08f);
		FLinearColor HitFlashColor = FLinearColor(1.0f, 0.42f, 0.28f);
		float HitFlashTimer = 0.0f;
		float ActionAnimTimer = 0.0f;
		bool bIsDead = false;
		bool bIsWalking = false;
		bool bIsBoss = false;
		bool bIsNpc = false;
		bool bHideHPBar = false;
		int32 NativeCrowType = 0; // 1=NPC, 2=MOB, 5=PET, 8=ZONE_NAME, 9=GATE_NAME
		FVector TargetUEPos = FVector::ZeroVector;
		FVector LastRanPos = FVector::ZeroVector;
		FString DisplayName;
		int32 CrowType = 2; // 0=PC, 1=NPC, 2=MOB
		int32 EntityID = 0;
		int32 NativeMainID = 0;
		int32 NativeSubID = 0;
		int32 NowHP = 100;
		int32 MaxHP = 100;
	};

	struct FDroppedLoot
	{
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<UTextRenderComponent> Nameplate;
		int32 CrowType = 3; // 3=ITEM, 4=MONEY
		int32 GlobID = 0;
		FString Label;
	};

	struct FFloatingDamageText
	{
		TWeakObjectPtr<AActor> Actor;
		float RemainingLife = 1.15f;
		float RiseSpeed = 120.0f;
	};

	struct FSkillVfxRing
	{
		TWeakObjectPtr<AActor> Actor;
		float Age = 0.0f;
		float Duration = 0.65f;
		float MaxScale = 4.5f;
		float RiseSpeed = 60.0f;
	};

	struct FHotbarSkillSlot
	{
		int32 MainID = -1;
		int32 SubID = -1;
		int32 Level = 0;
		float CooldownRemaining = 0.0f;
		float CooldownDuration = 2.0f;
		TSharedPtr<STextBlock> LabelText;
		TSharedPtr<STextBlock> KeyHintText;
		TSharedPtr<SImage> IconImage;
		TSharedPtr<FSlateBrush> IconBrush;
		TSharedPtr<SRanQuickSlotCell> QuickCell;
	};

	struct FPotionSlot
	{
		int32 PosX = -1;
		int32 PosY = -1;
		int32 MainID = -1;
		int32 SubID = -1;
		int32 Count = 0;
		float CooldownRemaining = 0.0f;
		TSharedPtr<STextBlock> LabelText;
		TSharedPtr<STextBlock> KeyHintText;
		TSharedPtr<SImage> IconImage;
		TSharedPtr<FSlateBrush> IconBrush;
		TSharedPtr<SRanQuickSlotCell> QuickCell;
	};

	struct FWarpGatePortal
	{
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<UTextRenderComponent> Label;
		TWeakObjectPtr<UWidgetComponent> GateLabelWidget;
		int32 GateID = 0;
		FString GateName;
	};

	struct FChatEntry
	{
		int32 TabIndex = 6; // 0=All, 1=Whisper, 2=Party, 3=Club, 4=Alliance, 5=Area, 6=System
		FString Line;
		FString SenderName;
		int32 ChannelType = 0;
	};

	struct FRanQuickTravelEntry
	{
		int32 MainID = 0;
		int32 SubID = 0;
		FString WldStem;
		FString Label;
	};

	void BuildSlateUI();
	void RebuildSlateUI();
	void SetupNextGenEnvironment();
	void ApplyLightingMood(int32 Mood);
	void ApplyDayNightLighting(bool bNight);
	void EnsureCampusLampsSpawned();
	void OptimizeNightLampActors();
	void TickGraphicsTestHook(float DeltaTime);
	void UpdateMinimap();
	void RefreshUIState();
	void RefreshVitalsHUD();
	void RefreshTargetHUD();
	void AppendChatLine(const FString& Line, int32 TabIndex = 6, const FString& SenderName = FString(), int32 ChannelType = 0);
	void RefreshChatDisplay();
	void FocusChatForWhisper(const FString& TargetName);
	FReply OnChatSenderClicked(FString SenderName);
	void SwitchSkillTrayPage(int32 NewPage);
	void ToggleLargeMapWindow();
	void RefreshTabVisuals();
	void UpdateEntityMovement(TMap<int32, FSyncedEntity>& EntityMap, float DeltaTime, float MoveSpeed);
	void UpdateBillboardsAndLoot(float DeltaTime);
	void UpdateFloatingDamage(float DeltaTime);
	void UpdateSkillVfx(float DeltaTime);
	void UpdateHotbarCooldowns(float DeltaTime);
	void RefreshHotbarUI();
	void SpawnSkillVfxRing(const FVector& WorldPos, const FLinearColor& Color, float MaxScale = 4.5f, float Duration = 0.65f, const TCHAR* ForcedTexturePath = nullptr);
	void TriggerSkillVfxForSkill(int32 SkillMainID, int32 SkillSubID, const FVector& TargetPos, const FVector& CasterPos = FVector::ZeroVector);
	void ApplyCharSelectPreview(int32 CharId);
	void RefreshPhase3EconomyUI();
	void RefreshPartyOverlayHUD();
	void TogglePrivateMarketWindow();
	void ToggleTradeWindow(bool bOpen);
	void ToggleClubFullWindow();
	FReply OnPMarketRegisterFirstBagItem();
	FReply OnPMarketRegisterBagItem(int32 PosX, int32 PosY);
	FReply OnPMarketOpenStallClicked();
	FReply OnPMarketCloseStallClicked();
	FReply OnPMarketDisItemClicked(int32 SaleX, int32 SaleY);
	FReply OnPMarketInspectSellerClicked(int32 SellerGaeaID);
	FReply OnPMarketBuyItemClicked(int32 SellerGaeaID, int32 SaleX, int32 SaleY, int32 Num);
	FReply OnTradeOfferBagItemClicked(int32 PosX, int32 PosY);
	FReply OnTradeRemoveMyItemClicked(int32 TradePosX, int32 TradePosY);
	FReply OnTradeSetGoldClicked();
	FReply OnTradeLockClicked();
	FReply OnTradeAgreeClicked();
	bool FindFreeTradeGridSlot(int32 SizeX, int32 SizeY, int32& OutX, int32& OutY) const;
	FReply OnStorageChannelClicked(int32 ChannelIdx);
	FReply OnStorageDepositBagItemClicked(int32 PosX, int32 PosY);
	FReply OnStorageWithdrawItemClicked(int32 Channel, int32 PosX, int32 PosY);
	FReply OnStorageSaveGoldClicked();
	FReply OnStorageDrawGoldClicked();
	FReply OnPartyKickMemberClicked(int32 TargetGaeaID);
	FReply OnPartyTransferLeaderClicked(int32 TargetGaeaID);
	FReply OnClubSaveNoticeClicked();
	FReply OnClubInviteAnswerClicked(bool bAccept);
	FReply OnClubTabClicked(int32 TabIdx);
	FReply OnClubStorageChannelClicked(int32 ChannelIdx);
	FReply OnClubStorageCellClicked(int32 PosX, int32 PosY);
	FReply OnClubStorageCellRightClicked(int32 Channel, int32 PosX, int32 PosY);
	FReply OnClubStorageDepositBagItemClicked(int32 PosX, int32 PosY);
	FReply OnClubStorageSaveGoldClicked();
	FReply OnClubStorageDrawGoldClicked();
	FReply OnClubStorageRefreshClicked();
	FReply OnClubSubMasterSelectMemberClicked(int32 MemberCharID, int32 CurrentFlags);
	FReply OnClubSubMasterToggleFlagClicked(int32 FlagBit);
	FReply OnClubSubMasterApplyClicked();
	void RefreshLocalPlayerNameplate();
	FReply OnTryArmorPresetClicked(int32 PresetIdx);
	void ShowSoftBanner(int32 BannerType, const FString& Title, const FString& SubText, float Duration = 3.2f);
	void PlaySoftVfx(int32 VfxType, const FVector& WorldPos = FVector::ZeroVector, bool bUseWorldPos = false);
	void UpdateSoftBannerAndVfx(float DeltaTime);
	void TargetNearestMob();
	void TriggerSkillSlot(int32 SlotIndex);
	void TriggerPotionSlot(int32 SlotIndex);
	void ClearWorldEntities();
	void SpawnWarpGatesForCurrentMap();
	void UpdateWarpGateCulling();
	void RequestWarpGate(int32 GateID);
	void ToggleInventoryWindow();
	void RefreshInventoryUI();
	void ToggleCharacterWindow();
	void RefreshCharacterUI();
	void ToggleSkillWindow();
	void RefreshSkillWindowUI();
	void ToggleSocialWindow(int32 Mode); // 1=Party, 2=Club, 3=Quest, 4=Friend
	void RefreshSocialWindowUI();
	void ToggleSettingsWindow();
	void RefreshSettingsUI();
	FReply OnSettingsTabClicked(int32 TabIdx);
	void RefreshKeyBindingsUI();
	void RefreshAudioSettingsUI();
	void ToggleHelpWindow();
	void RefreshHelpWindowUI();
	void ToggleChatMacroWindow();
	void RefreshChatMacroUI();
	void SendChatMacro(int32 MacroIndex);
	void ToggleVehicleWindow();
	void RefreshVehicleWindowUI();
	void ToggleSkillTrayMini();
	void SelectActiveSkillSlot(int32 SlotIndex);
	void ExecuteActiveSkillAtCursor();
	void ClearPendingSkillApproach();
	void ApplyCharSelectStudioVisualTuning(bool bActive);
	void OpenP2PContextMenu(int32 TargetGaeaID, const FString& TargetName, const FVector2D& ScreenPos);
	void CloseP2PContextMenu();
	bool IsTextInputFocused() const;
	bool IsCursorOverInteractiveUI() const;
	bool IsPvPAllowedWith(int32 TargetGaeaID) const;
	void ToggleStorageWindow();
	void ToggleShopWindow();
	void ToggleItemBankWindow();
	// Phases R-X Extensions (implemented in RanPhaseRXExtensions.cpp)
	void BuildPhaseRXWindows(TSharedPtr<SWidget>& RootOverlayWidget);
	void RefreshPhaseRXVisibility();
	void TickPhaseRXSystems(float DeltaTime);
	void TickStep10QaHook(float DeltaTime);
	void LogStep10QaEvent(const FString& EventLine) const;
	void PersistLauncherSettings() const;
	void OpenNpcDialog(const FString& NpcName, int32 NpcGlobID = 0);
	void ToggleQuestWindow();
	void ToggleUpgradeWindow();
	void ToggleItemMallWindow();
	void TriggerClassCombatVfx(int32 ClassIdx, const FVector& TargetPos, const FVector& CasterPos = FVector::ZeroVector);
	FReply OnNpcDialogAction(int32 ActionIdx);
	FReply OnQuestActionClicked(int32 QuestIdx);
	FReply OnUpgradeAttemptClicked();
	FReply OnItemMallSelectClicked(int32 ProductIdx);
	FReply OnTyrannyJoinClicked();
	FReply OnToggleAutoBotClicked();
	FReply OnMarketSearchClicked();
	void PlayRanSfx(const FString& SfxName, float Volume = 0.70f);
	void PlayRanSfxAtLocation(const FString& SfxName, const FVector& WorldLoc, float Volume = 0.75f);
	void PlayMapBgm(int32 MapMainID, int32 MapSubID = 0);
	FReply OnToggleAudioMuteClicked();
	FReply OnToggleSettingsClicked();
	FReply OnToggleAutoPotionClicked();
	FReply OnToggleNightModeClicked();
	FReply OnCycleLightingMoodClicked();
	FReply OnSelectLightingMoodClicked(int32 Mood);
	FReply OnToggleWeatherRainClicked();
	FReply OnToggleCloudShadowsClicked();
	FReply OnToggleCharRimAndDofClicked();
	FReply OnToggleCombatShakeClicked();
	FReply OnToggleSkillQuickCastClicked();
	FReply OnSelectUiThemeClicked(int32 ThemeMode);
	FReply OnToggleAutoAttackSettingClicked();
	FReply OnToggleGrassFoliageClicked();
	FReply OnToggleWetRoadPbrClicked();
	FReply OnToggleMagicCircleVfxClicked();
	FReply OnToggleVolumetricSunClicked();
	void ApplyCurrentStyle3Visuals(bool bUpdateFoliage = false);
	void RebuildActiveMapFoliage();
	bool IsCurrentMapIndoor() const;
	void SpawnNpcParityTestActors();
	void TickStyle3CliHooks(float DeltaTime);
	void TickM2CliHooks(float DeltaTime);
	void TickM3VfxAuditHook(float DeltaTime);
	void TickPerfBenchHook(float DeltaTime);
	void ApplyEntityHitFlash(FSyncedEntity& Entity, bool bCriticalHit);
	void UpdateEntityHitFlash(FSyncedEntity& Entity, float DeltaTime);
	void TogglePhotoMode();
	void RefreshPhotoModeUI();
	FReply OnPhotoModeZoomStepClicked(float DeltaZoom);
	FReply OnPhotoModeApertureClicked(float Fstop);
	FReply OnPhotoModeFocalStepClicked(float DeltaFocal);
	FReply OnPhotoModeMoodCycleClicked();
	FReply OnPhotoModeExitClicked();
	void OnStyle3ScreenshotCaptured(int32 Width, int32 Height, const TArray<FColor>& Colors);
	FReply OnSettingsWarpMapClicked(int32 MapMainID);
	FReply OnSettingsWarpQuickTravelClicked(int32 EntryIndex);
	FReply OnSettingsStepQuickTravelClicked(int32 Delta);
	void BuildQuickTravelMapList();
	void SwitchMapVisualGeometryByStem(const FString& InWldStem, int32 MapMainID, int32 MapSubID);
	void TeleportPlayerToSafeGroundOnCurrentMap(int32 MapMainID, const FString& WldStem);
	FReply OnSettingsWeaponAuraClicked(int32 Grade);
	FReply OnSettingsGraphicsQualityClicked(int32 QualityLevel);
	FReply OnSettingsResolutionClicked(int32 Width, int32 Height);
	FReply OnSettingsToggleFullscreenClicked();
	FReply OnSettingsToggleVSyncClicked();
	FReply OnSettingsFpsCapClicked(int32 FpsCap);
	FReply OnSettingsTestVfxClicked();
	FReply OnToggleStorageClicked();
	FReply OnRequestStorageClicked();
	FReply OnTogglePrivateMarketClicked();
	FReply OnTradeRequestClicked();
	FReply OnTradeAcceptClicked();
	FReply OnTradeDeclineClicked();
	FReply OnTradeCancelClicked();
	FReply OnDuelRequestClicked();
	FReply OnDuelAcceptClicked();
	FReply OnDuelDeclineClicked();
	FReply OnClubCreateClicked();
	FReply OnClubInviteClicked();
	FReply OnClubLeaveClicked();
	FReply OnToggleShopClicked();
	FReply OnShopBuySlotClicked(int32 PosX, int32 PosY, FString ItemLabel);
	FReply OnCharTabClicked(int32 TabIdx);
	FReply OnOpenSocialWindowClicked(int32 Mode);
	FReply OnCloseSocialWindowClicked();
	TSharedRef<SWidget> MakeRanWindowFrame(const FString& Title, TSharedRef<SWidget> BodyContent, bool bShowCloseButton = false, FOnClicked OnCloseClicked = FOnClicked()) const;
	UTexture2D* LoadRanUiTexture(const FString& FileStem);
	TSharedPtr<FSlateBrush> MakeRanIconBrush(const FString& FileStem, int32 IconX, int32 IconY, float DisplaySize);
	TSharedPtr<FSlateBrush> MakeRanAtlasBrush(const FString& FileStem, int32 PixelX, int32 PixelY, int32 PixelW, int32 PixelH, float DrawW, float DrawH);
	TSharedPtr<FSlateBrush> MakeSoftImageBrush(const FString& SoftFileName, float DrawW, float DrawH);
	TSharedPtr<FSlateBrush> MakeSoftBoxBrush(const FString& SoftFileName, float LeftPx, float TopPx, float RightPx, float BottomPx);
	FReply OnVirtualKeyClicked(FString KeyChar);
	FReply OnSkillSlotClicked(int32 SlotIndex);
	FReply OnPotionSlotClicked(int32 SlotIndex);
	FReply OnQuickWarpClicked();
	FReply OnToggleInventoryClicked();
	FReply OnToggleCharacterClicked();
	FReply OnToggleSkillClicked();
	FReply OnToggleMinimapZoomClicked();
	FReply OnToggleLargeMapClicked();
	FReply OnCycleSkillTrayPageClicked();
	FReply OnQuickBarSwapClicked();
	FReply OnSkillTabClicked(int32 TabIdx);
	FReply OnInvenPageClicked(int32 PageIdx);
	FReply OnChatTabClicked(int32 TabIdx);
	FReply OnSkillCardCastClicked(int32 MainID, int32 SubID);
	FReply OnSkillUpClicked(int32 MainID, int32 SubID);
	FReply OnStatUpClicked(int32 StatType);
	bool TryPlaceOrSwapHoldInInven(int32 CellX, int32 CellY);
	void RefreshFloatingHoldCursor();
	void ClearHoldAndModalsUI();
	bool FindFreeInvenCell(int32 NeedW, int32 NeedH, int32& OutX, int32& OutY) const;
	FReply OnInventoryCellRightClicked(int32 PosX, int32 PosY);
	FReply OnInventoryEmptyCellClicked(int32 PosX, int32 PosY);
	FReply OnEquipSlotClicked(int32 SlotIndex);
	FReply OnEquipCellClicked(int32 SlotIndex);
	FReply OnSwitchWeaponSetClicked();
	void OpenPMarketRegModal(int32 PosX, int32 PosY);
	void OpenPMarketBuyModal(int32 SellerGaeaID, int32 SaleX, int32 SaleY);
	FReply OnPMarketRegModalConfirmClicked();
	FReply OnPMarketRegModalCancelClicked();
	FReply OnPMarketBuyModalConfirmClicked();
	FReply OnPMarketBuyModalCancelClicked();
	FReply OnDropConfirmYesClicked();
	FReply OnDropConfirmNoClicked();
	FReply OnResetConfirmYesClicked();
	FReply OnResetConfirmNoClicked();
	FReply OnTeleportConfirmYesClicked();
	FReply OnTeleportConfirmNoClicked();
	FReply OnStorageCellClicked(int32 CellX, int32 CellY);
	FReply OnTradeMyCellClicked(int32 CellX, int32 CellY);
	FReply OnTradeMyEmptyCellClicked(int32 CellX, int32 CellY);
	FReply OnPMarketMyCellClicked(int32 SaleX, int32 SaleY);
	FReply OnPMarketBrowseCellClicked(int32 SellerGaeaID, int32 SaleX, int32 SaleY);
	FReply OnClubMemberKickClicked(int32 MemberCharID);
	FReply OnClubAuthorityReqClicked(int32 MemberCharID);
	FReply OnClubAuthorityAnswerClicked(bool bOK);
	FReply OnClubMemberNickSaveClicked();
	FReply OnClubAllianceInviteClicked();
	FReply OnClubAllianceAnswerClicked(bool bOK);
	FReply OnClubAllianceKickClicked(int32 DelClubID);
	FReply OnClubAllianceSecedeClicked();
	FReply OnClubAllianceDisbandClicked();
	void SetupPhaseBTestMockUI();
	FReply OnNpcQuickBuyClicked();
	FReply OnNpcQuickSellClicked();
	FReply OnPartyInviteClicked();
	FReply OnPartyAcceptClicked();
	FReply OnPartyDeclineClicked();
	FReply OnPartyLeaveClicked();
	FReply OnInventoryItemClicked(int32 PosX, int32 PosY);
	FReply OnCharCardClicked(int32 CharId);
	FReply OnStartSelectedCharClicked();
	FReply OnOpenCharCreateClicked();
	FReply OnCancelCharCreateClicked();
	FReply OnConfirmCharCreateClicked();
	FReply OnDeleteSelectedCharClicked();
	FReply OnSelectNewCharSchool(int32 SchoolIdx);
	FReply OnSelectNewCharClass(int32 ClassIdx);
	FReply OnToggleNewCharGender();
	FReply OnStepNewCharFace(int32 Delta);
	FReply OnStepNewCharHair(int32 Delta);
	void RefreshCharCreateUI();
	void SpawnFloatingText(const FVector& WorldPos, const FString& Text, const FColor& Color, float WorldSize = 44.0f, float InDuration = 1.15f, float InRiseSpeed = 125.0f);
	AActor* SpawnStylizedHumanoid(const FVector& Location, UTexture2D* ArmorTex, const FLinearColor& FallbackColor, const FString& LabelText, const FColor& LabelColor, const FName& EntityTag, float MeshScale, bool bAddNpcDiamond, UTextRenderComponent*& OutNameplate, USkeletalMeshComponent*& OutSkelMesh, UMaterialInstanceDynamic*& OutBodyMat);
	AActor* SpawnDroppedLootActor(const FVector& Location, bool bIsMoney, const FString& LabelText, const FName& EntityTag, UTextRenderComponent*& OutNameplate, const FString& DropMeshPath = FString(), bool bIsRareDrop = false);
	void UpdateEntityNameplate(FSyncedEntity& Entity);
	void SelectTarget(int32 CrowType, int32 EntityID, const FString& DisplayName, AActor* TargetActor, int32 NowHP, int32 MaxHP);
	void ClearTarget();
	void UpdateTargetRing();
	void PickupNearestLoot();

	FReply OnLoginClicked();
	FReply OnOfflineExploreClicked();
	FReply OnSelectCharacterClicked(int32 CharId);
	FReply OnDisconnectClicked();
	FReply OnSendChatClicked();
	void OnChatTextCommitted(const FText& Text, ETextCommit::Type CommitType);

	UFUNCTION()
	void HandleStatusChanged(const FString& StatusMessage);

	UFUNCTION()
	void HandleServerListReceived(const TArray<FRanGameServerInfo>& Servers);

	UFUNCTION()
	void HandleLoginResult(bool bSuccess, int32 ResultCode);

	UFUNCTION()
	void HandleCharacterIdsReceived(const TArray<int32>& CharacterIds);

	UFUNCTION()
	void HandleCharActionFeedback(bool bSuccess, const FString& Message);

	UFUNCTION()
	void HandleJoinedWorld(int32 GaeaID, int32 MapMainID, int32 MapSubID, FVector RanWorldPos);

	UFUNCTION()
	void HandleCrowSpawned(const FRanCrowInfo& CrowInfo);

	UFUNCTION()
	void HandleCrowMoved(int32 GlobID, FVector CurPos, FVector TarPos);

	UFUNCTION()
	void HandleRemotePlayerSpawned(const FRanRemotePlayerInfo& PlayerInfo);

	UFUNCTION()
	void HandlePlayerMoved(int32 GaeaID, FVector CurPos, FVector TarPos);

	UFUNCTION()
	void HandleChatReceived(int32 ChatType, const FString& SenderName, const FString& Message);

	UFUNCTION()
	void HandleDamageReceived(int32 TargetCrowType, int32 TargetID, int32 Damage);

	UFUNCTION()
	void HandleDamageFlagReceived(int32 TargetCrowType, int32 TargetID, int32 Damage, int32 DamageFlag);

	UFUNCTION()
	void HandleItemPickedUp(int32 ItemMainID, int32 ItemSubID);

	UFUNCTION()
	void HandleVitalsUpdated(const FRanPlayerVitals& Vitals);

	UFUNCTION()
	void HandleExpUpdated(int64 NowExp);

	UFUNCTION()
	void HandleMoneyUpdated(int64 TotalMoney, int64 DeltaPickup);

	UFUNCTION()
	void HandleRemotePlayerHPUpdated(int32 GaeaID, int32 NowHP, int32 MaxHP);

	UFUNCTION()
	void HandleCrowDamaged(int32 CrowGlobID, int32 Damage, int32 RemainingHP, int32 DamageFlag);

	UFUNCTION()
	void HandleAttackAvoided(int32 TargetCrowType, int32 TargetID);

	UFUNCTION()
	void HandleDropItemSpawned(const FRanDropItemInfo& ItemInfo);

	UFUNCTION()
	void HandleDropMoneySpawned(const FRanDropMoneyInfo& MoneyInfo);

	UFUNCTION()
	void HandleEntityRemoved(int32 CrowType, int32 EntityID);

	UFUNCTION()
	void HandleSkillsReceived(const TArray<FRanSkillInfo>& Skills);

	UFUNCTION()
	void HandleInvenItemReceived(const FRanInvenItemInfo& ItemInfo);

	UFUNCTION()
	void HandleDrugCountUpdated(int32 PosX, int32 PosY, int32 TurnNum);

	UFUNCTION()
	void HandleSkillBroadcast(int32 CasterCrowType, int32 CasterID, int32 SkillMainID, int32 SkillSubID, FVector TargetRanPos);

	UFUNCTION()
	void HandleSkillFeedback(int32 FeedbackCode, const FString& TargetName);

	UFUNCTION()
	void HandleMapChanged(int32 NewMapMainID, int32 NewMapSubID, FVector NewRanWorldPos, int32 FeedbackCode);

	void SwitchMapVisualGeometry(int32 MapMainID, int32 MapSubID);

	UFUNCTION()
	void HandleCharProfileReceived(const FRanCharProfile& Profile);

	UFUNCTION()
	void HandlePutOnItemReceived(int32 SlotIndex, int32 MainID, int32 SubID);

	UFUNCTION()
	void HandleStatUpFeedback(int32 StatType, int32 RemainingStatPoints);

	UFUNCTION()
	void HandleSkillUpFeedback(int32 SkillMainID, int32 SkillSubID, int32 NewLevel, int32 ResultCode);

	UFUNCTION()
	void HandlePartyInviteReceived(int32 PartyID, int32 MasterID, const FString& InviterName);

	UFUNCTION()
	void HandlePartyFeedback(int32 AnswerCode, const FString& TargetName);

	UFUNCTION()
	void HandleTradeInviteReceived(int32 RequesterGaeaID);

	UFUNCTION()
	void HandleClubFeedback(int32 MsgType, int32 FeedbackCode);

	UFUNCTION()
	void HandleCrowAttacked(int32 CrowGlobID, int32 TargetCrowType, int32 TargetID, int32 AttackType);

	UFUNCTION()
	void HandleLobbyCharInfoReceived(const FRanLobbyCharInfo& LobbyChar);

	UFUNCTION()
	void HandlePartyMemberUpdated(const FRanPartyMemberInfo& Member);

	UFUNCTION()
	void HandlePartyMemberRemoved(int32 MemberGaeaID);

	UFUNCTION()
	void HandlePartyDissolved();

	UFUNCTION()
	void HandleStorageItemReceived(const FRanStorageItemInfo& StorageItem);

	UFUNCTION()
	void HandleStorageMoneyUpdated(int64 StorageGold);

	UFUNCTION()
	void HandlePMarketStateChanged(int32 SellerGaeaID, bool bOpen, const FString& StallTitle);

	UFUNCTION()
	void HandlePMarketItemReceived(const FRanPMarketItemInfo& MarketItem);

	UFUNCTION()
	void HandleTradeStateUpdated(int32 EventType, int64 Value, int32 Param1, int32 Param2);

	UFUNCTION()
	void HandlePhaseGStateUpdated(const FString& Domain);

	UFUNCTION()
	void HandlePKComboNotice(int32 ComboType, int32 ComboCountType, int32 ComboCount);

	UFUNCTION()
	void HandleEnchantNotice(const FString& CharName, int32 ItemMainID, int32 ItemSubID, int32 Grade);

	UFUNCTION()
	void HandleComboWhoreNotice(const FString& CharName);

	UFUNCTION()
	void HandleTransformSkinChanged(int32 GaeaID, bool bIsLocalPlayer, int32 SkinID);

	UFUNCTION()
	void HandlePhaseGFeedbackNotice(const FString& Domain, int32 FeedbackCode, const FString& Message);

	void TriggerEmoticonFromChat(const FString& Message, int32 SourceGaeaID = -1);
	FReply OnInventorySortClicked();

	UFUNCTION()
	void HandleClubInfoReceived(const FRanClubInfo& ClubInfo);

	UFUNCTION()
	void HandleRemotePutOnUpdated(int32 GaeaID, int32 SlotIndex, int32 ReleaseSlot);

	UFUNCTION()
	void HandleRemotePutOnReleased(int32 GaeaID, int32 SlotIndex);

	UFUNCTION()
	void HandleRemotePutOnChanged(int32 GaeaID, bool bUseArmSub);

	UFUNCTION()
	void HandleRemotePlayerAttacked(int32 AttackerGaeaID, int32 TargetCrowType, int32 TargetID, int32 AniSel);

	UFUNCTION()
	void HandleRemoteVehicleChanged(int32 GaeaID, bool bActive);

	UFUNCTION()
	void HandleQuickbarSynced(int32 ActiveSkillSlot, const TArray<FRanQuickbarSkillSlot>& InSkillQuickSlots, const TArray<FRanQuickbarActionSlot>& InActionQuickSlots);

	UFUNCTION()
	void HandleQuickbarReset();

	UFUNCTION()
	void HandleSkillQuickUpdated(int32 Slot, int32 MainID, int32 SubID);

	UFUNCTION()
	void HandleActionQuickUpdated(int32 Slot, int32 Act, int32 MainID, int32 SubID);

	UFUNCTION()
	void HandleInvenItemRemoved(int32 PosX, int32 PosY);

	UFUNCTION()
	void HandleHoldItemChanged(bool bHolding, int32 MainID, int32 SubID);

	UFUNCTION()
	void HandleQuickbarNotice(const FString& Message);

	UFUNCTION()
	void HandlePutOnItemInfoUpdated(int32 SlotIndex, const FRanPutOnItemInfo& ItemInfo);

	UFUNCTION()
	void HandlePutOnItemReleased(int32 SlotIndex);

	UFUNCTION()
	void HandleGrindingResult(bool bSucceeded, bool bReset, bool bTerminate, int32 AntiDisappear, int32 GrindFB);

	UFUNCTION()
	void HandleNpcSellResult(bool bSuccess, const FString& Message);

	UFUNCTION()
	void HandleNpcShopPurchaseResult(bool bSuccess, int32 FeedbackCode, const FString& Message);

	UFUNCTION()
	void HandleNpcExchangeResult(bool bSuccess, int32 FeedbackCode, const FString& Message);

	UFUNCTION()
	void HandleLearnSkillFeedback(int32 SkillMainID, int32 SkillSubID, int32 ItemMainID, int32 ItemSubID, int32 CheckCode);

	UFUNCTION()
	void HandleQuestProgressUpdated(const FRanQuestProgressInfo& QuestInfo);

	UFUNCTION()
	void HandleQuestListUpdated();

	UFUNCTION()
	void HandleQuestCompleteFeedback(int32 QuestID, int32 FeedbackCode);

	UFUNCTION()
	void HandleQuestActionFeedback(int32 MsgType, int32 QuestID, int32 FeedbackCode);

	UFUNCTION()
	void HandleFriendListUpdated(const TArray<FRanFriendInfo>& Friends);

	UFUNCTION()
	void HandleChargedItemListUpdated(const TArray<FRanChargedItemInfo>& Items);

	UFUNCTION()
	void HandleChargedItemGetFeedback(int32 FeedbackCode, int32 ItemMainID, int32 ItemSubID);

	// Step 8: Storage, Trade, PMarket, Party, Club, Vehicle, Pet, Tyranny & Club War handlers
	UFUNCTION()
	void HandleStorageListUpdated(int32 Channel, const TArray<FRanStorageItemInfo>& Items);

	UFUNCTION()
	void HandleStorageItemRemoved(int32 Channel, int32 PosX, int32 PosY);

	UFUNCTION()
	void HandleStorageOpenFeedback(int32 FeedbackCode, int32 PosX, int32 PosY);

	UFUNCTION()
	void HandleTradeAnswerFeedback(int32 TargetGaeaID, int32 FeedbackCode);

	UFUNCTION()
	void HandleTradeItemRemoved(int32 OwnerGaeaID, int32 TradePosX, int32 TradePosY);

	UFUNCTION()
	void HandlePMarketFeedback(int32 MsgType, int32 FeedbackCode, const FString& Info);

	UFUNCTION()
	void HandlePMarketItemUpdated(int32 SellerGaeaID, int32 SaleX, int32 SaleY, int32 RemainNum, bool bSold);

	UFUNCTION()
	void HandlePartyOptionsUpdated(int32 PartyID, int32 GetItemRule, int32 GetMoneyRule, bool bPrivateParty);

	UFUNCTION()
	void HandlePartyMasterChanged(int32 PartyID, int32 NewMasterID);

	UFUNCTION()
	void HandleClubInviteReceived(int32 MasterGaeaID, const FString& ClubName, const FString& MasterName);

	UFUNCTION()
	void HandleClubMembersUpdated(const TArray<FRanClubMemberInfo>& Members);

	UFUNCTION()
	void HandleClubNoticeUpdated(int32 FeedbackCode, const FString& Notice);

	UFUNCTION()
	void HandleClubMarkReceived(int32 ClubID, int32 MarkVer, const TArray<uint8>& MarkPixelsBGRA);

	UFUNCTION()
	void HandleRemoteClubUpdated(int32 GaeaID, int32 ClubID, int32 MarkVer, const FString& NickName);

	UFUNCTION()
	void HandleLocalVehicleChanged(bool bActive, int32 VehicleType, int32 FeedbackCode);

	UFUNCTION()
	void HandlePetStateChanged(bool bActive, int32 PetGUID, int32 PetID, int32 PetType, int32 FeedbackCode);

	UFUNCTION()
	void HandlePetRightOfItem(int32 FeedbackCode, bool bIsSkillB);

	UFUNCTION()
	void HandleTyrannyStateChanged(const FRanTyrannyStateInfo& StateInfo);

	UFUNCTION()
	void HandleTyrannyRegisterFeedback(int32 MsgType, int32 FeedbackCode);

	UFUNCTION()
	void HandleTyrannyTowerUpdated(int32 TowerIndex, int32 OwnerSchool, int32 OwnerClubID);

	UFUNCTION()
	void HandleTyrannyRankingUpdated();

	UFUNCTION()
	void HandleClubWarRankingUpdated();

	UFUNCTION()
	void HandleConfrontInviteReceived(int32 EmType, int32 RequesterGaeaID);

	UFUNCTION()
	void HandleConfrontStateChanged(int32 State, int32 PartnerOrEndCode);

	UFUNCTION()
	void HandleBusFeedback(int32 FeedbackCode);

	UFUNCTION()
	void HandleTaxiFeedback(int32 FeedbackCode);

	UFUNCTION()
	void HandleInspectCharInfoReceived(int32 FeedbackCode, const FRanInspectCharInfo& CharInfo);

	UFUNCTION()
	void HandleFriendAddLure(const FString& RequesterName);

	UFUNCTION()
	void HandleFriendAddResult(int32 FeedbackCode, const FString& TargetName);

	UFUNCTION()
	void HandleHoldItemUpdated(bool bHasHold, const FRanInvenItemInfo& HoldItem);

	UFUNCTION()
	void HandleBoxOpenResult(bool bIsRandomBox, int32 FeedbackCode, int32 SelectedIndex);

	UFUNCTION()
	void HandleDisguiseResult(bool bIsCleanser, int32 FeedbackCode);

	UFUNCTION()
	void HandleResetSkillStatsResult(int32 FeedbackCode, int32 ItemNum, int32 StatsPoint);

	UFUNCTION()
	void HandlePetGiveFoodResult(int32 FeedbackCode, int32 PetID, int32 NewFullness);

	UFUNCTION()
	void HandleVehicleGiveBatteryResult(int32 FeedbackCode, int32 VehicleID, int32 NewBatteryFullness);

	UFUNCTION()
	void HandleArmSubChanged(bool bUseArmSub);

	UFUNCTION()
	void HandleSocialFeedback(const FString& Domain, int32 FeedbackCode, const FString& TargetName);

	UFUNCTION()
	void HandleClubAuthorityAsk();

	UFUNCTION()
	void HandleClubAuthorityChanged(int32 FeedbackCode, int32 NewMasterCharID);

	UFUNCTION()
	void HandleClubMemberNickUpdated(int32 FeedbackCode, const FString& NickName);

	UFUNCTION()
	void HandleClubAllianceAsk(int32 ChiefCharID, const FString& ChiefName);

	UFUNCTION()
	void HandleClubAlliancesUpdated(const TArray<FRanClubAllianceEntry>& Alliances);

	UFUNCTION()
	void HandleTradeItemRegist(int32 OwnerGaeaID, bool bIsMine, const FRanInvenItemInfo& TradeItem);

	UFUNCTION()
	void HandleClubStorageMoneyUpdated(int64 Money);

	UFUNCTION()
	void HandleClubStorageListUpdated(int32 Channel, const TArray<FRanStorageItemInfo>& Items);

	UFUNCTION()
	void HandleClubStorageItemReceived(const FRanStorageItemInfo& Item);

	UFUNCTION()
	void HandleClubStorageItemRemoved(int32 Channel, int32 PosX, int32 PosY);

	UFUNCTION()
	void HandleClubStorageReset();

	UFUNCTION()
	void HandleClubSubMasterFeedback(int32 FeedbackCode, int32 MemberCharID, int32 AuthorityFlags);

	UFUNCTION()
	void HandleClubSubMasterUpdated(int32 MemberCharID, int32 AuthorityFlags, int32 CDCertifier);

	TSharedPtr<SWidget> RootOverlay;
	TSharedPtr<SWidget> LoginBackdropBox;
	TSharedPtr<SWidget> CharSelectBackdropBox;
	TSharedPtr<SWidget> LobbyTopBarBox;
	TSharedPtr<SWidget> LobbyBottomBarBox;
	TSharedPtr<STextBlock> LobbyHeaderTextBlock;
	TSharedPtr<SWidget> LoginPanelBox;
	TSharedPtr<SWidget> CharSelectPanelBox;
	TSharedPtr<SVerticalBox> CharButtonsContainer;
	TSharedPtr<STextBlock> SelectedCharSummaryText;
	TSharedPtr<SWidget> InWorldHudBox;
	TSharedPtr<SWidget> TargetFrameBox;
	TSharedPtr<SWidget> MinimapPanelBox;
	TSharedPtr<SRanMinimapWidget> MinimapWidget;
	TSharedPtr<STextBlock> MinimapTitleTextBlock;
	TSharedPtr<STextBlock> MinimapCoordsTextBlock;
	TSharedPtr<SWidget> LargeMapPanelBox;
	TSharedPtr<STextBlock> LargeMapCoordsTextBlock;
	TSharedPtr<SBorder> LargeMapPlayerPin;
	TSharedPtr<SWidget> HotbarPanelBox;
	TSharedPtr<STextBlock> SkillTrayPageTextBlock;
	TSharedPtr<STextBlock> SkillTrayMiniPageTextBlock;
	TSharedPtr<SImage> SkillTrayMiniIconImage;
	TSharedPtr<SWidget> BottomFeatureBarBox;
	TSharedPtr<SWidget> BottomRightMenuBox;
	TSharedPtr<SButton> BottomMenuButtons[8];
	TSharedPtr<SWidget> InventoryPanelBox;
	TSharedPtr<SVerticalBox> InventoryListBox;
	TSharedPtr<STextBlock> InventoryGoldTextBlock;
	TSharedPtr<STextBlock> InvenPageTexts[3];
	TSharedPtr<SWidget> CharacterPanelBox;
	TSharedPtr<STextBlock> CharHeaderTextBlock;
	TSharedPtr<SImage> CharRankBadgeImage;
	TSharedPtr<STextBlock> CharRankTitleTextBlock;
	TSharedPtr<FSlateBrush> CharRankBadgeBrush;
	TMap<FString, TStrongObjectPtr<UTexture2D>> PinnedRankTextures;
	UTexture2D* LoadOrGetPinnedRankTexture(const FString& AssetPath);
	void UpdateCharacterRankDisplay(int32 OverrideMMR = -1);
	TSharedPtr<STextBlock> CharInfoBodyTextBlock;
	TSharedPtr<STextBlock> CharTabTexts[2];
	TSharedPtr<SWidget> SocialPanelBox;
	TSharedPtr<STextBlock> SocialTitleTextBlock;
	TSharedPtr<STextBlock> SocialBodyTextBlock;
	TSharedPtr<SHorizontalBox> SocialActionsBox;
	TSharedPtr<SHorizontalBox> TargetActionRow;
	TSharedPtr<SWidget> CharStatUpBar;
	int32 ActivePartyID = 0;
	bool bHasPendingPartyInvite = false;
	int32 PendingPartyID = 0;
	int32 PendingPartyMasterID = 0;
	FString PendingPartyInviterName;
	TSharedPtr<SWidget> SkillPanelBox;
	TSharedPtr<SVerticalBox> SkillListBox;
	TSharedPtr<STextBlock> SkillPointFooterTextBlock;
	TSharedPtr<SBorder> SkillTabBorders[4];
	TSharedPtr<STextBlock> SkillTabTexts[4];
	TMap<int32, TSharedPtr<SImage>> EquipSlotImages;
	TMap<int32, TSharedPtr<FSlateBrush>> EquipSlotBrushes;
	TSharedPtr<SRanQuickSlotCell> EquipQuickCells[20];
	TSharedPtr<SBorder> WeaponSetHighlightBorders[2];
	TSharedPtr<STextBlock> SwitchWeaponBtnText;
	TMap<int32, FIntPoint> LocalEquippedItems;
	FRanCharProfile LocalCharProfile;
	TSharedPtr<SWidget> ChatBoxPanel;
	TSharedPtr<SBorder> ChatTabBorders[7];
	TSharedPtr<STextBlock> ChatTabTexts[7];

	bool bCharCreateOpen = false;
	bool bNpcDialogOpen = false;
	bool bQuestWindowOpen = false;
	bool bUpgradeWindowOpen = false;
	bool bItemMallOpen = false;
	bool bNpcShopOpen = false;
	bool bNpcExchangeOpen = false;
	bool bItemBankOpen = false;
	bool bGameMenuOpen = false;
	bool bAutoBotEnabled = false;
	float AutoBotSkillTimer = 0.0f;
	float TyrannyTimerSeconds = 1800.0f;
	int32 ActiveQuestProgress = 3;
	FString ActiveNpcDialogName;
	TSharedPtr<SWidget> NpcDialogBox;
	TSharedPtr<STextBlock> NpcDialogTitleText;
	TSharedPtr<SWidget> QuestPanelBox;
	TSharedPtr<STextBlock> QuestBodyText;
	TSharedPtr<SWidget> UpgradePanelBox;
	TSharedPtr<STextBlock> UpgradeStatusText;
	TSharedPtr<SWidget> ItemMallPanelBox;
	TSharedPtr<SEditableTextBox> MarketSearchBox;
	TSharedPtr<STextBlock> MarketSearchResultText;
	TSharedPtr<SWidget> TyrannyHudBox;
	TSharedPtr<STextBlock> TyrannyTimerText;
	int32 NewCharSchoolIdx = 0; // 0=SacredGate, 1=MysticPeak, 2=Phoenix
	int32 NewCharClassIdx = 1;  // 0=Brawler, 1=Sword, 2=Archer, 3=Shaman, 4=Gunner
	int32 NewCharSexIdx = 0;    // 0=Male, 1=Female
	int32 NewCharFaceIdx = 0;
	int32 NewCharHairIdx = 0;
	int32 NewCharHairColor = 0;
	TSharedPtr<SWidget> CharCreatePanelBox;
	TSharedPtr<SEditableTextBox> NewCharNameBox;
	TSharedPtr<STextBlock> NewCharSummaryText;
	TSharedPtr<STextBlock> NewCharFaceLabel;
	TSharedPtr<STextBlock> NewCharHairLabel;
	bool bInventoryOpen = false;
	bool bCharacterOpen = false;
	bool bSkillWindowOpen = false;
	bool bLargeMapOpen = false;
	bool bNightMode = false;
	bool bVirtualCapsLock = false;
	TArray<TWeakObjectPtr<AActor>> NightLampActors;
	TArray<TWeakObjectPtr<class UPointLightComponent>> NightLampLightComps;
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> NightLanternMats;
	FString LastNightLampMapKey;
	int32 LastNightFixtureCount = 0;
	int32 LastNightPoleCount = 0;
	bool bLastNightMapIndoor = false;
	bool bShowingMarketGeometry = false;
	bool bLastMapLoadUsedFallback = false;
	int32 ActiveStreamedMapId = 2; // 2=SacredGate, 5=MysticPeak, 8=Phoenix, 22=Market
	FString ActiveStreamedMapKey = TEXT("w_school_01");
	TArray<TWeakObjectPtr<AActor>> CachedSchoolMapActors;
	TArray<TWeakObjectPtr<AActor>> SpawnedMarketMapActors;
	TMap<int32, TArray<TWeakObjectPtr<AActor>>> SpawnedExtraMapActors;
	TMap<FString, TArray<TWeakObjectPtr<AActor>>> SpawnedDynamicMapActors;
	TArray<FRanQuickTravelEntry> QuickTravelMaps;
	int32 QuickTravelIndex = 0;
	TSharedPtr<STextBlock> QuickTravelCurrentText;
	TWeakObjectPtr<class UAudioComponent> ActiveBgmComponent;
	FString CurrentBgmAssetName;
	bool bAudioMuted = false;
	TSharedPtr<SImage> AudioMuteCheckboxImg;
	TSharedPtr<SImage> PlayerPortraitImg;
	TSharedPtr<FSlateBrush> ClassIconBrushes[5]; // 0=Brawler, 1=Sword, 2=Archer, 3=Shaman, 4=Gunner
	int32 ActiveCharTab = 0;       // 0=พื้นฐาน, 1=อื่นๆ
	int32 ActiveSocialMode = 0;    // 0=Closed, 1=Party, 2=Club, 3=Quest, 4=Friend
	int32 ActiveSkillTrayPage = 0; // 0=F1, 1=F2, 2=F3, 3=F4
	int32 ActiveQuickBarPage = 0;  // 0 or 1
	int32 ActiveSkillTab = 0;      // 0..3
	int32 ActiveInvenPage = 0;     // 0..2 (Page 1, 2, 3)
	int32 ActiveChatTab = 0;       // 0..6 (All..System)
	TArray<FChatEntry> ChatEntries;
	int32 SelectedCharId = 0;
	TArray<int32> AvailableCharacterIds;
	TArray<FRanInvenItemInfo> LocalInventory;
	TArray<FRanSkillInfo> LocalSkills;
	TArray<TSharedPtr<FSlateBrush>> SkillWindowIconBrushes;
	TArray<TSharedPtr<FSlateBrush>> StaticUiBrushes;
	TSharedPtr<FSlateBrush> TitleLeftBrush;
	TSharedPtr<FSlateBrush> TitleMidBrush;
	TSharedPtr<FSlateBrush> TitleRightBrush;
	TSharedPtr<FSlateBrush> SoftWindowMainBrush;
	TSharedPtr<FSlateBrush> SoftTooltipPanelBrush;
	TSharedPtr<FSlateBrush> SoftPlayerUnitFrameBrush;
	TSharedPtr<FSlateBrush> SoftMinimapBezelBrush;
	TSharedPtr<FSlateBrush> SoftBossHpFrameBrush;
	TSharedPtr<FSlateBrush> SoftHotbar4SlotBrush;
	TSharedPtr<FSlateBrush> SoftInputFieldBrush;
	TSharedPtr<FSlateBrush> SoftDividerBrush;
	TSharedPtr<FSlateBrush> SoftCheckboxCheckedBrush;
	TSharedPtr<FSlateBrush> SoftCheckboxUncheckedBrush;
	TSharedPtr<SWidget> SettingsPanelBox;
	TSharedPtr<SWidget> PhotoModePanelBox;
	TSharedPtr<STextBlock> PhotoModeStatusText;
	TSharedPtr<STextBlock> PhotoModeMoodBtnText;
	bool bPhotoModeActive = false;
	float PhotoModeFocalDist = 320.0f;
	float PhotoModeApertureFstop = 2.8f;
	bool bM2CliBossSpawned = false;
	bool bM2CliPhotoTriggered = false;
	bool bM2CharSelectShotRequested = false;
	bool bM2CliNpcCamFramed = false;
	bool bM2CliWeaponGradeSynced = false;
	TWeakObjectPtr<AActor> M2TestCameraActor;
	float M2CliTimer = 0.0f;
	bool bM3VfxWarmupDone = false;
	bool bM3VfxAuditDone = false;
	float M3VfxAuditTimer = 0.0f;
	double LastCritShakeTime = -1.0;
	UPROPERTY()
	TObjectPtr<URanCombatShakeModifier> CombatShakeModifier;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> HitFlashOverlayBaseMat;
	TSharedPtr<SImage> AutoPotCheckboxImg;
	TSharedPtr<SImage> NightModeCheckboxImg;
	TSharedPtr<SBorder> LightingMoodBorders[3];
	TSharedPtr<SImage> WeatherRainCheckboxImg;
	TSharedPtr<SImage> CloudShadowsCheckboxImg;
	TSharedPtr<SImage> CharRimAndDofCheckboxImg;
	TSharedPtr<SImage> CombatShakeCheckboxImg;
	TSharedPtr<SImage> SkillQuickCastCheckboxImg;
	TSharedPtr<SBorder> UiThemeBorders[2];
	TSharedPtr<SBorder> QualityPresetBorders[4];
	TSharedPtr<SImage> AutoAtkCheckboxImg;
	TSharedPtr<SImage> GrassFoliageCheckboxImg;
	TSharedPtr<SImage> WetRoadPbrCheckboxImg;
	TSharedPtr<SImage> MagicCircleVfxCheckboxImg;
	TSharedPtr<SImage> VolumetricSunCheckboxImg;
	TSharedPtr<STextBlock> GraphicsStatusTextBlock;
	int32 LightingMood = 0; // 0=Day, 1=Golden Hour, 2=Night
	bool bWeatherRainEnabled = false;
	bool bCharRimAndDofEnabled = true;
	bool bCombatShakeEnabled = true;
	bool bSkillQuickCast = false;
	int32 UiThemeMode = 0; // 0=Classic RAN, 1=Soft/Modern
	bool bCloudShadowsEnabled = true;
	bool bGrassFoliageEnabled = true;
	bool bWetRoadPbrEnabled = true;
	bool bMagicCircleVfxEnabled = true;
	bool bVolumetricSunEnabled = true;
	bool bStyle3CliInitialized = false;
	bool bStyle3AuditLogged = false;
	bool bStyle3ScreenshotRequested = false;
	bool bStyle3ScreenshotCaptured = false;
	bool bStyle3CliNpcSpawned = false;
	bool bUiThemeCliApplied = false;
	bool bPerfBenchDone = false;
	float PerfBenchTimer = 0.0f;
	double PerfBenchSampleTime = 0.0;
	double PerfBenchGameMsSum = 0.0;
	double PerfBenchRenderMsSum = 0.0;
	double PerfBenchGpuMsSum = 0.0;
	int64 PerfBenchDrawCallsSum = 0;
	int32 PerfBenchFrameCount = 0;
	float Style3CliSettleTimer = 0.0f;
	float Style3ScreenshotWaitTimer = 0.0f;
	float Style3PostCaptureExitDelay = 0.0f;
	FString Style3PendingShotPath;
	FDelegateHandle Style3ScreenshotDelegateHandle;
	int32 ActiveGraphicsQuality = 2;
	float LevelEffectCullTimer = 0.0f;
	int32 PrevKnownCharLevel = 0;
	bool bPhaseCAuditCompleted = false;
	float PhaseCAuditTimer = 0.0f;
	void TickPhaseCAuditHooks(float DeltaTime);
	bool bPhaseEAuditCompleted = false;
	float PhaseEAuditTimer = 0.0f;
	float LastExpBarPercent = 0.0f;
	void TickPhaseEAuditHooks(float DeltaTime);

	// Phase F (v4.8.0) audit hook (-RanTestPhaseF)
	bool bPhaseFAuditCompleted = false;
	float PhaseFAuditTimer = 0.0f;
	void TickPhaseFAuditHooks(float DeltaTime);
	bool bGraphicsTestEnabled = false;
	bool bGraphicsTestDone = false;
	bool bGraphicsTestHasPreset = false;
	int32 GraphicsTestForcedPreset = 2;
	int32 GraphicsTestCycleIndex = 0;
	float GraphicsTestTimer = 0.0f;
	TSharedPtr<SWidget> StoragePanelBox;
	TSharedPtr<SWidget> TradeDialogBox;
	TSharedPtr<STextBlock> TradeDialogTextBlock;
	TSharedPtr<SWidget> DuelDialogBox;
	TSharedPtr<STextBlock> DuelDialogTextBlock;
	TSharedPtr<STextBlock> PrivateMarketBtnText;
	TSharedPtr<SWidget> ShopPanelBox;
	TSharedPtr<STextBlock> ShopTitleTextBlock;
	bool bSettingsOpen = false;
	bool bStorageOpen = false;
	bool bPrivateMarketOpen = false;
	bool bPMarketWindowOpen = false;
	bool bTradeWindowOpen = false;
	bool bClubFullWindowOpen = false;
	bool bHelpWindowOpen = false;
	bool bChatMacroWindowOpen = false;
	bool bVehicleWindowOpen = false;
	bool bP2PContextMenuOpen = false;
	bool bSkillTrayMini = false;
	int32 ActiveSettingsTab = 0;
	TSharedPtr<SBorder> SettingsTabBorders[5];
	TSharedPtr<STextBlock> SettingsTabTexts[5];
	TSharedPtr<SWidget> SettingsTabPages[5];
	TSharedPtr<SSlider> BgmVolumeSlider;
	TSharedPtr<SSlider> SfxVolumeSlider;
	TSharedPtr<STextBlock> BgmVolumeLabel;
	TSharedPtr<STextBlock> SfxVolumeLabel;
	TSharedPtr<SVerticalBox> KeyBindingsListBox;
	TSharedPtr<STextBlock> KeyBindingConflictText;
	bool bWaitingKeyCapture = false;
	ERanKeyAction PendingCaptureAction = ERanKeyAction::Window_Inventory;
	TSharedPtr<SWidget> HelpWindowBox;
	TSharedPtr<SVerticalBox> HelpWindowListBox;
	TSharedPtr<SWidget> ChatMacroWindowBox;
	TSharedPtr<SEditableTextBox> ChatMacroInputs[9];
	TSharedPtr<SWidget> VehicleWindowBox;
	TSharedPtr<STextBlock> VehicleInfoText;
	TSharedPtr<SWidget> P2PContextMenuBox;
	TSharedPtr<STextBlock> P2PContextHeaderText;
	int32 P2PTargetGaeaID = -1;
	FString P2PTargetName;
	TSharedPtr<SWidget> SkillTrayFullBox;
	TSharedPtr<SWidget> SkillTrayMiniBox;
	TSharedPtr<SBorder> SkillSlotBorders[10];
	int32 SelectedSkillSlot = 0;
	bool bRunMode = true;
	bool bPeaceMode = false;
	bool bForcePKHeld = false;
	bool bLmbMoveDragging = false;
	float LmbMoveSendTimer = 0.0f;
	bool bRmbTracking = false;
	bool bRmbDragging = false;
	FVector2D RmbPressPos = FVector2D::ZeroVector;
	bool bMmbDragging = false;
	int32 PendingInteractNpcID = 0;
	float PendingNpcApproachTimer = 0.0f;
	int32 PendingSkillSlot = -1;
	int32 PendingSkillMainID = -1;
	int32 PendingSkillSubID = -1;
	int32 PendingSkillTargetCrowType = -1;
	int32 PendingSkillTargetID = 0;
	float PendingSkillApproachTimer = 0.0f;
	float PendingWeaponSwapWaitTimer = 0.0f;
	double LastSkillErrorChatTime = -10.0;
	int32 PendingTradeRequesterID = 0;
	int32 PendingConfrontRequesterID = 0;
	int32 ActiveConfrontState = 0; // 0=None/Feedback, 1=Countdown, 2=FightActive, 3=Ended
	int32 ActiveConfrontPartnerID = 0;

	// Step 3: Live Economy & Social State + Slate Widgets (built in RanPhaseRXExtensions.cpp)
	TMap<int32, FRanLobbyCharInfo> LobbyCharCache;
	TMap<int32, FRanPartyMemberInfo> PartyMembers;
	TArray<FRanStorageItemInfo> StorageItems;
	int32 ActiveStorageChannel = 0;
	int64 StorageGoldAmount = 0;
	TMap<int32, FString> NearbyPMarketStalls; // SellerGaeaID -> StallTitle
	TArray<FRanPMarketItemInfo> ActiveBrowsePMarketItems;
	TArray<FRanPMarketItemInfo> MyStallItems;
	struct FTradeOfferSlot
	{
		int32 PosX = 0;
		int32 PosY = 0;
		int32 SizeX = 1;
		int32 SizeY = 1;
		int32 MainID = 0;
		int32 SubID = 0;
		int32 TurnNum = 1;
		int32 Grade = 0;
		int32 DisguiseMainID = -1;
		int32 DisguiseSubID = -1;
		int32 Damage = 0;
		int32 Defense = 0;
		int32 ResistFire = 0;
		int32 ResistIce = 0;
		int32 ResistElec = 0;
		int32 ResistPoison = 0;
		int32 ResistSpirit = 0;
		TArray<int32> OptType;
		TArray<int32> OptValue;
		int32 SetItemID = 0;
		FString Label;
	};

	int32 ActiveInspectSellerID = 0;
	int32 ActiveTradePartnerGaeaID = 0;
	FString ActiveTradePartnerName;
	TArray<FTradeOfferSlot> MyTradeOfferSlots;
	TArray<FTradeOfferSlot> PartnerTradeOfferSlots;
	TArray<FString> MyTradeOfferLabels;
	TArray<FString> PartnerTradeOfferLabels;
	int64 MyTradeGold = 0;
	int64 PartnerTradeGold = 0;
	bool bMyTradeLocked = false;
	bool bPartnerTradeLocked = false;
	bool bMyTradeAgreed = false;
	bool bPartnerTradeAgreed = false;
	int32 PendingPMarketInvenX = -1;
	int32 PendingPMarketInvenY = -1;
	int64 PendingPMarketPrice = 0;
	int32 PendingPMarketQty = 1;
	bool bPendingHoldTradeDeposit = false;
	FIntPoint PendingHoldTradeCell = FIntPoint(-1, -1);
	FString PendingFriendAddRequesterName;
	int32 ActivePartyGetItemRule = 0;
	int32 ActivePartyGetMoneyRule = 0;
	bool bActivePartyPrivate = false;
	FRanClubInfo LocalClubInfo;
	TArray<FRanClubMemberInfo> CachedClubMembersList;
	int32 PendingClubInviteMasterID = 0;
	FString PendingClubInviteName;
	FString PendingClubInviteMasterName;
	TSharedPtr<SBox> ClubEmblemBox;
	TSharedPtr<SImage> ClubEmblemImage;
	TSharedPtr<FSlateBrush> ClubEmblemBrushHold;
	TSharedPtr<SWidget> ClubInviteBannerBox;
	TSharedPtr<STextBlock> ClubInviteBannerText;
	TSharedPtr<SBorder> LockerChannelTabBorders[5];
	TSharedPtr<STextBlock> LockerChannelTabTexts[5];
	TSharedPtr<STextBlock> LockerCh45HintText;
	TSharedPtr<SBox> FloatingHoldItemBox;
	TSharedPtr<SImage> FloatingHoldItemImage;
	TSharedPtr<STextBlock> FloatingHoldTurnText;
	TSharedPtr<STextBlock> FloatingHoldFallbackText;
	TSharedPtr<FSlateBrush> FloatingHoldBrushHold;
	bool bDropConfirmOpen = false;
	FVector PendingDropRanPos = FVector::ZeroVector;
	TSharedPtr<SBox> DropConfirmModalBox;
	TSharedPtr<STextBlock> DropConfirmTextBlock;
	bool bResetConfirmOpen = false;
	int32 PendingResetPosX = -1;
	int32 PendingResetPosY = -1;
	TSharedPtr<SBox> ResetConfirmModalBox;
	TSharedPtr<STextBlock> ResetConfirmTextBlock;
	bool bTeleportConfirmOpen = false;
	int32 PendingTeleportPosX = -1;
	int32 PendingTeleportPosY = -1;
	TSharedPtr<SBox> TeleportConfirmModalBox;
	TSharedPtr<STextBlock> TeleportConfirmTextBlock;
	bool bPMarketPriceModalOpen = false;
	int32 PendingModalPMarketX = -1;
	int32 PendingModalPMarketY = -1;
	int32 PendingModalPMarketMaxQty = 1;
	TSharedPtr<SBox> PMarketPriceModalBox;
	TSharedPtr<STextBlock> PMarketPriceModalTitleText;
	TSharedPtr<SEditableTextBox> PMarketModalPriceInputBox;
	TSharedPtr<SEditableTextBox> PMarketModalQtyInputBox;
	bool bPMarketBuyConfirmOpen = false;
	int32 PendingBuySellerID = 0;
	int32 PendingBuySaleX = 0;
	int32 PendingBuySaleY = 0;
	int32 PendingBuyMaxQty = 1;
	int64 PendingBuyUnitPrice = 0;
	TSharedPtr<SBox> PMarketBuyConfirmBox;
	TSharedPtr<STextBlock> PMarketBuyConfirmText;
	TSharedPtr<SEditableTextBox> PMarketBuyQtyInputBox;
	bool bClubAuthorityAskOpen = false;
	TSharedPtr<SBox> ClubAuthorityAskModalBox;
	TSharedPtr<STextBlock> ClubAuthorityAskText;
	int32 PendingClubAllianceChiefID = 0;
	FString PendingClubAllianceChiefName;
	TSharedPtr<SBox> ClubAllianceAskModalBox;
	TSharedPtr<STextBlock> ClubAllianceAskText;
	TSharedPtr<SEditableTextBox> ClubNickInputBox;
	TSharedPtr<SEditableTextBox> ClubAllianceInviteInputBox;
	TSharedPtr<SVerticalBox> ClubAllianceListBox;
	TArray<TSharedPtr<FSlateBrush>> LockerGridBrushes;
	TArray<TSharedPtr<FSlateBrush>> TradeGridBrushes;
	TArray<TSharedPtr<FSlateBrush>> PMarketGridBrushes;
	bool bPhaseBMockActive = false;
	bool bPhaseBMockUseArmSub = false;
	bool bPhaseBMockHasHold = false;
	FRanInvenItemInfo PhaseBMockHoldItem;
	TArray<FRanPutOnItemInfo> PhaseBMockPutOnItems;
	TArray<FRanStorageItemInfo> PhaseBMockStorageItems;
	bool bPhaseBMockStorageUnlocked[5] = { true, true, true, true, false };
	TArray<FRanClubAllianceEntry> PhaseBMockAlliances;
	FString PhaseBMockClubNick;

	TSharedPtr<SWidget> PMarketWindowBox;
	TSharedPtr<SEditableTextBox> PMarketTitleInputBox;
	TSharedPtr<SEditableTextBox> PMarketPriceInputBox;
	TSharedPtr<SVerticalBox> PMarketMyStallListBox;
	TSharedPtr<SVerticalBox> PMarketBagQuickListBox;
	TSharedPtr<SVerticalBox> PMarketBrowseListBox;
	TSharedPtr<SVerticalBox> PMarketBrowseStallsBox;
	TSharedPtr<SWidget> TradeFullWindowBox;
	TSharedPtr<SEditableTextBox> TradeGoldInputBox;
	TSharedPtr<STextBlock> TradeStatusText;
	TSharedPtr<SVerticalBox> TradeMyOfferListBox;
	TSharedPtr<SVerticalBox> TradePartnerOfferListBox;
	TSharedPtr<SVerticalBox> TradeBagQuickListBox;
	TSharedPtr<SWidget> LockerFullWindowBox;
	TSharedPtr<STextBlock> LockerGoldText;
	TSharedPtr<SEditableTextBox> LockerGoldInputBox;
	TSharedPtr<SVerticalBox> LockerItemListBox;
	TSharedPtr<SVerticalBox> LockerBagQuickListBox;
	TSharedPtr<SWidget> PartyOverlayHudBox;
	TSharedPtr<SVerticalBox> PartyOverlayListBox;
	TSharedPtr<SWidget> ClubFullWindowBox;
	TSharedPtr<STextBlock> ClubHeaderText;
	TSharedPtr<SEditableTextBox> ClubNoticeInputBox;
	TSharedPtr<SVerticalBox> ClubMemberListBox;
	int32 ActiveClubTab = 0;
	int32 ActiveClubStorageChannel = 0;
	int32 SelectedClubSubMasterCharID = 0;
	int32 PendingClubSubMasterFlags = 0;
	TSharedPtr<SBorder> ClubTabBorders[2];
	TSharedPtr<STextBlock> ClubTabTexts[2];
	TSharedPtr<SWidget> ClubInfoTabBox;
	TSharedPtr<SWidget> ClubStorageTabBox;
	TSharedPtr<SBorder> ClubStorageTabBorders[5];
	TSharedPtr<STextBlock> ClubStorageTabTexts[5];
	TSharedPtr<STextBlock> ClubStorageGoldText;
	TSharedPtr<SEditableTextBox> ClubStorageGoldInputBox;
	TSharedPtr<SVerticalBox> ClubStorageItemListBox;
	TSharedPtr<SVerticalBox> ClubStorageBagQuickListBox;
	TArray<TSharedPtr<FSlateBrush>> ClubStorageGridBrushes;
	TSharedPtr<SWidget> ClubSubMasterBox;
	TSharedPtr<STextBlock> ClubSubMasterTargetText;
	TSharedPtr<STextBlock> ClubSubMasterFlagTexts[6];
	TSharedPtr<FSlateBrush> FallbackItemIconBrush;
	bool bShopOpen = false;
	bool bAutoPotionEnabled = false;
	float AutoPotionCooldown = 0.0f;
	TSharedPtr<FSlateBrush> SoftBannerBrushes[4]; // 0=Success, 1=Fail, 2=Event, 3=Warning
	TSharedPtr<FSlateBrush> SoftBadgeBrushes[4];
	TArray<TSharedPtr<FSlateBrush>> SoftVfxFrames[5]; // 0=Ripple, 1=LevelUp, 2=WindSlash, 3=UpgradeOK, 4=UpgradeFail
	TSharedPtr<SBox> SoftBannerBox;
	TSharedPtr<SImage> SoftBannerBgImage;
	TSharedPtr<SImage> SoftBannerBadgeImage;
	TSharedPtr<STextBlock> SoftBannerTitleText;
	TSharedPtr<STextBlock> SoftBannerSubText;
	float SoftBannerTimer = 0.0f;
	float SoftBannerDuration = 3.2f;
	TSharedPtr<SBox> SoftVfxBox;
	TSharedPtr<SImage> SoftVfxImage;
	int32 ActiveSoftVfxType = -1;
	float ActiveSoftVfxElapsed = 0.0f;
	bool bSoftVfxUseWorldPos = false;
	FVector ActiveSoftVfxWorldPos = FVector::ZeroVector;
	bool bAutoAttackActive = false;
	float AutoAttackCooldown = 0.0f;
	bool bLowHpWarned = false;
	FButtonStyle SoftGoldButtonStyle;
	FButtonStyle SoftCoralButtonStyle;

	float MinimapRadiusUE = 3500.0f;

	FProgressBarStyle CleanBarStyle;
	FProgressBarStyle HPBarStyle;
	FProgressBarStyle MPBarStyle;
	FProgressBarStyle SPBarStyle;
	FProgressBarStyle EXPBarStyle;
	FButtonStyle SlotButtonStyle;
	FButtonStyle RanButtonStyle;
	FButtonStyle RanCloseButtonStyle;

	TSharedPtr<SEditableTextBox> IpEditBox;
	TSharedPtr<SEditableTextBox> PortEditBox;
	TSharedPtr<SEditableTextBox> UserEditBox;
	TSharedPtr<SEditableTextBox> PassEditBox;
	TSharedPtr<SEditableTextBox> ChatInputBox;
	TSharedPtr<STextBlock> StatusTextBlock;
	TSharedPtr<STextBlock> HudInfoTextBlock;
	TSharedPtr<SScrollBox> ChatScrollBox;
	TSharedPtr<SVerticalBox> ChatLinesBox;

	// Player Status Bars
	TSharedPtr<SProgressBar> HPBar;
	TSharedPtr<SProgressBar> MPBar;
	TSharedPtr<SProgressBar> SPBar;
	TSharedPtr<SProgressBar> EXPBar;
	TSharedPtr<STextBlock> HPTextBlock;
	TSharedPtr<STextBlock> MPTextBlock;
	TSharedPtr<STextBlock> SPTextBlock;
	TSharedPtr<STextBlock> GoldExpTextBlock;

	// Target Frame
	TSharedPtr<SWidget> TargetHPBox;
	TSharedPtr<STextBlock> TargetNameTextBlock;
	TSharedPtr<SProgressBar> TargetHPBar;
	TSharedPtr<STextBlock> TargetHPTextBlock;

	TArray<FString> ChatHistory;
	FString PendingUserId = TEXT("jv111");
	FString PendingPassword = TEXT("123456");
	TArray<FRanGameServerInfo> CachedServerList;
	int32 CurrentServerTryIndex = 0;
	FString CurrentStatus = TEXT("Ready — Click Login to connect to RAN Server");
	int32 CurrentGaeaID = 0;
	int32 CurrentMapMain = 0;
	int32 CurrentMapSub = 0;
	int32 UIPhase = 0; // 0=Login, 1=CharSelect, 2=InWorld
	bool bAutoTestMode = false;
	float AutoTestTargetTimer = -1.0f; // -RanTestTarget: auto-select nearest mob after joining (verification only)

	FRanPlayerVitals LocalVitals;
	int32 PrevLocalHP = -1;
	int64 LocalExp = 0;
	int64 LocalMoney = 0;
	int32 FootstepCycleIdx = 0;

	// Target selection
	int32 SelectedTargetCrowType = -1;
	int32 SelectedTargetID = 0;
	FString SelectedTargetName;
	int32 SelectedTargetHP = 100;
	int32 SelectedTargetMaxHP = 100;
	TWeakObjectPtr<AActor> SelectedTargetActor;
	TWeakObjectPtr<AActor> TargetRingActor;
	TSharedPtr<FSlateBrush> TargetRingBrush;
	TSharedPtr<FSlateBrush> TargetRingBrushB;
	TSharedPtr<SImage> TargetRingImage;
	TSharedPtr<SImage> TargetRingImageB;

	UPROPERTY()
	TObjectPtr<USkeletalMesh> EntitySkeletalMesh;

	UPROPERTY()
	TObjectPtr<UAnimSequence> EntityIdleAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> EntityWalkAnim;

	UPROPERTY()
	TObjectPtr<UTexture2D> RemotePlayerTex;

	UPROPERTY()
	TObjectPtr<UTexture2D> FriendlyNpcTex;

	UPROPERTY()
	TObjectPtr<UTexture2D> MonsterTex;

	UPROPERTY()
	TObjectPtr<UTexture2D> BossMonsterTex;

	UPROPERTY()
	TObjectPtr<UTexture2D> WarpPortalTex;

	UPROPERTY()
	TObjectPtr<UTexture2D> LootGoldTex;

	UPROPERTY()
	TObjectPtr<UTexture2D> LootItemTex;

	UPROPERTY()
	TMap<FString, TObjectPtr<UTexture2D>> LoadedRanUiTextures;

	UPROPERTY()
	TMap<FString, TObjectPtr<UNiagaraSystem>> CachedNiagaraSystems;

	UPROPERTY()
	TMap<FString, TObjectPtr<USoundWave>> CachedSoundWaves;

	TArray<TSharedPtr<FSlateBrush>> InventoryIconBrushes;

	bool bRightMouseDown = false;
	FVector2D LastMousePos = FVector2D::ZeroVector;
	TMap<int32, FSyncedEntity> SpawnedCrows;
	TMap<int32, FSyncedEntity> SpawnedPlayers;
	TMap<int32, FDroppedLoot> SpawnedItems;
	TMap<int32, FDroppedLoot> SpawnedMoney;
	TArray<FFloatingDamageText> FloatingDamages;
	TArray<FSkillVfxRing> ActiveSkillVfx;
	TArray<FHotbarSkillSlot> SkillHotbar;
	TArray<FPotionSlot> PotionHotbar;
	TArray<FRanQuickbarSkillSlot> SkillQuickSlots;
	TArray<FRanQuickbarActionSlot> ActionQuickSlots;
	bool bQuickbarSyncedFromServer = false;
	int32 ActiveSkillQuickSlot = 0;
	TSharedPtr<SWidget> QuickBarSwapButtonBox;
	TArray<FWarpGatePortal> SpawnedWarpGates;
	TSharedPtr<FRanRemotePlayerManager> RemotePlayerManager;
	TSharedPtr<FRanNpcAnimHelper> NpcAnimHelper;
	TSharedPtr<FRanParityWindows> ParityWindows;
	TSharedPtr<FRanWarAndPetHelper> WarAndPetHelper;
	TSharedPtr<FRanPhaseGWindows> PhaseGWindows;
};

UCLASS()
class RANNETBRIDGE_API ARanGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARanGameMode();
};
