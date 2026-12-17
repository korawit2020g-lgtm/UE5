#include "RanPhaseGAudit.h"

#include "RanCharacterAppearance.h"
#include "RanGameMode.h"
#include "RanNetBridgeSubsystem.h"
#include "RanPhaseGTypes.h"
#include "RanPhaseGWindows.h"
#include "RanVfxAudioManager.h"

#include "Engine/GameInstance.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	FString GetPhaseGAuditFilePath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanPhaseGAudit.txt"));
	}

	int32 CountBossMapsInRegistry(const URanNetBridgeSubsystem* Net)
	{
		if (!Net)
		{
			return 0;
		}
		int32 BossMaps = 0;
		for (const auto& Pair : Net->GetMapRegistry())
		{
			if (Pair.Value.bBossMap)
			{
				++BossMaps;
			}
		}
		return BossMaps;
	}

	bool FindFirstBossMapEntry(const URanNetBridgeSubsystem* Net, int32& OutMapMain, int32& OutMapSub)
	{
		if (Net)
		{
			for (const auto& Pair : Net->GetMapRegistry())
			{
				if (Pair.Value.bBossMap)
				{
					OutMapMain = Pair.Value.MainID;
					OutMapSub = Pair.Value.SubID;
					return true;
				}
			}
		}
		OutMapMain = 2;
		OutMapSub = 0;
		return false;
	}

	void CountTransformSkinsAndResolution(const URanNetBridgeSubsystem* Net, int32& OutTotal, int32& OutExactResolved, int32& OutFallback)
	{
		OutTotal = 0;
		OutExactResolved = 0;
		OutFallback = 0;
		if (!Net)
		{
			return;
		}
		for (int32 SkinID = 0; SkinID < 128; ++SkinID)
		{
			const FString ChfFile = Net->ResolveTransformSkinChf(SkinID);
			if (ChfFile.IsEmpty())
			{
				continue;
			}
			++OutTotal;
			bool bUsedFallback = false;
			const FString MeshPath = FRanCharacterAppearance::ResolveTransformSkinMeshPath(Net, ChfFile, &bUsedFallback);
			if (!MeshPath.IsEmpty() && !bUsedFallback)
			{
				++OutExactResolved;
			}
			else if (bUsedFallback)
			{
				++OutFallback;
			}
		}
	}

	void CountPKComboAudio(ARanPlayerController* PC, const URanNetBridgeSubsystem* Net, int32& OutTotal, int32& OutLoaded, int32& OutMissing)
	{
		OutTotal = 0;
		OutLoaded = 0;
		OutMissing = 0;
		if (!Net)
		{
			return;
		}
		for (int32 ComboIdx = 0; ComboIdx < 64; ++ComboIdx)
		{
			FRanPKComboDef Def;
			if (!Net->TryGetPKComboDef(ComboIdx, Def))
			{
				continue;
			}
			++OutTotal;
			const FString Stem = FPaths::GetBaseFilename(Def.SoundFile.TrimStartAndEnd());
			USoundWave* SW = !Stem.IsEmpty() ? FRanVfxAudioManager::ResolveSoundWave(PC, Stem) : nullptr;
			if (!SW && !Def.SoundFile.IsEmpty())
			{
				SW = FRanVfxAudioManager::ResolveSoundWave(PC, Def.SoundFile);
			}
			if (SW != nullptr)
			{
				++OutLoaded;
			}
			else
			{
				++OutMissing;
			}
		}
	}

	int32 CountColorTableEntries(const URanNetBridgeSubsystem* Net)
	{
		if (!Net)
		{
			return 0;
		}
		int32 Count = 0;
		for (int32 Idx = 0; Idx < 256; ++Idx)
		{
			FColor Tmp;
			if (Net->TryGetColorTableRGB(Idx, Tmp))
			{
				++Count;
			}
		}
		return Count;
	}
}

void FRanPhaseGAudit::Tick(ARanPlayerController* PC, float DeltaTime)
{
	FString WinArg;
	const bool bHasPhaseGFlag = FParse::Param(FCommandLine::Get(), TEXT("RanTestPhaseG"));
	const bool bHasWinFlag = FParse::Value(FCommandLine::Get(), TEXT("RanTestPhaseGWindow="), WinArg) && !WinArg.TrimStartAndEnd().IsEmpty();
	if (!bHasPhaseGFlag && !bHasWinFlag)
	{
		return;
	}

	static TWeakObjectPtr<ARanPlayerController> TrackedPC;
	static bool bAuditCompleted = false;
	static float AuditTimer = 0.0f;

	if (!PC || TrackedPC.Get() != PC || PC->UIPhase != 2)
	{
		if (!PC || TrackedPC.Get() != PC)
		{
			TrackedPC = PC;
		}
		bAuditCompleted = false;
		AuditTimer = 0.0f;
		return;
	}

	if (bAuditCompleted)
	{
		return;
	}

	AuditTimer += DeltaTime;
	if (AuditTimer < 1.8f)
	{
		return;
	}
	bAuditCompleted = true;

	RunAudit(PC);

	if (bHasWinFlag)
	{
		FString CleanWin = WinArg.TrimStartAndEnd();
		CleanWin.TrimQuotesInline();
		const FString LowerWin = CleanWin.ToLower();
		const bool bOpened = OpenWindowForAudit(PC, LowerWin);
		const FString WinLine = FString::Printf(TEXT("[PhaseG] Window Key=%s Opened=%d"), *LowerWin, bOpened ? 1 : 0);
		UE_LOG(LogTemp, Display, TEXT("%s"), *WinLine);

		const FString AuditLogPath = GetPhaseGAuditFilePath();
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(AuditLogPath), true);
		FFileHelper::SaveStringToFile(
			WinLine + LINE_TERMINATOR,
			*AuditLogPath,
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
			&IFileManager::Get(),
			FILEWRITE_Append);
	}

	FString ShotArg;
	const bool bHasShot = FParse::Value(FCommandLine::Get(), TEXT("RanTestShot="), ShotArg) && !ShotArg.TrimStartAndEnd().IsEmpty();
	if (!bHasShot && !PC->bAutoTestMode && !FParse::Param(FCommandLine::Get(), TEXT("RanTestStep10")))
	{
		FGenericPlatformMisc::RequestExit(false);
	}
}

void FRanPhaseGAudit::RunAudit(ARanPlayerController* PC)
{
	if (!PC)
	{
		return;
	}

	UGameInstance* GI = PC->GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	const int32 ItemMixCount = Net ? Net->GetItemMixRecipes().Num() : 0;
	const int32 PandoraCount = Net ? Net->GetPandoraCatalog().Num() : 0;
	const int32 ContriShopCount = Net ? Net->GetContributionShopItems(TEXT("")).Num() : 0;
	const int32 CurrencyShopCount = Net ? Net->GetCurrencyShopItems(TEXT("")).Num() : 0;
	const int32 SkillPurchaseCount = Net ? Net->GetSkillPurchaseEntries().Num() : 0;
	const int32 CodexCount = Net ? Net->GetCodexDefs().Num() : 0;
	const int32 ActivityCount = Net ? Net->GetActivityDefs().Num() : 0;
	const int32 BPMissionsCount = Net ? Net->GetBattlePassMissionDefs().Num() : 0;
	const int32 BPRewardsCount = Net ? Net->GetBattlePassRewardDefs().Num() : 0;
	const int32 DailyLoginCount = Net ? Net->GetDailyLoginDayDefs().Num() : 0;
	const int32 PartyFinderCount = Net ? Net->GetPartyFinderMaps().Num() : 0;
	const int32 SearchItemsCount = Net ? Net->GetSearchItemNames().Num() : 0;
	const int32 EmoticonsCount = Net ? Net->GetEmoticonDefs().Num() : 0;
	const int32 ColorTableCount = CountColorTableEntries(Net);
	const int32 HelpNodesCount = Net ? Net->GetHelpNodes().Num() : 0;
	const int32 TipsCount = Net ? Net->GetGameTips().Num() : 0;
	const int32 ClassConstCount = Net ? Net->GetClassConstDefs().Num() : 0;
	const int32 CharsetsCount = Net ? Net->GetCharsetDefs().Num() : 0;
	const int32 BossMapsCount = CountBossMapsInRegistry(Net);

	int32 TransformSkinsTotal = 0;
	int32 TransformSkinsExactResolved = 0;
	int32 TransformSkinsFallback = 0;
	CountTransformSkinsAndResolution(Net, TransformSkinsTotal, TransformSkinsExactResolved, TransformSkinsFallback);

	int32 PKComboTotal = 0;
	int32 PKComboLoaded = 0;
	int32 PKComboMissing = 0;
	CountPKComboAudio(PC, Net, PKComboTotal, PKComboLoaded, PKComboMissing);

	TArray<FString> Lines;
	const FString RegLine = FString::Printf(
		TEXT("[PhaseG] Registries ItemMix=%d Pandora=%d ContriShop=%d CurrencyShop=%d SkillPurchase=%d Codex=%d Activity=%d BPMissions=%d BPRewards=%d DailyLogin=%d PartyFinder=%d SearchItems=%d TransformSkins=%d PKCombo=%d Emoticons=%d ColorTable=%d HelpNodes=%d Tips=%d ClassConst=%d Charsets=%d BossMaps=%d"),
		ItemMixCount, PandoraCount, ContriShopCount, CurrencyShopCount, SkillPurchaseCount,
		CodexCount, ActivityCount, BPMissionsCount, BPRewardsCount, DailyLoginCount,
		PartyFinderCount, SearchItemsCount, TransformSkinsTotal, PKComboTotal,
		EmoticonsCount, ColorTableCount, HelpNodesCount, TipsCount,
		ClassConstCount, CharsetsCount, BossMapsCount);
	Lines.Add(RegLine);

	const FString SkinLine = FString::Printf(
		TEXT("[PhaseG] TransformSkins Total=%d ExactResolved=%d Fallback=%d"),
		TransformSkinsTotal, TransformSkinsExactResolved, TransformSkinsFallback);
	Lines.Add(SkinLine);

	const FString PkLine = FString::Printf(
		TEXT("[PhaseG] PKComboAudio Loaded=%d Missing=%d"),
		PKComboLoaded, PKComboMissing);
	Lines.Add(PkLine);

	// Runtime inspection of excluded legacy features per SPEC_PHASE_G.md §1.3
	const int32 ExPost = (Net && Net->GetPhaseGConfigInt(TEXT("UsePost"), 0) != 0) ? 1 : 0;
	const int32 ExReborn = (Net && Net->GetPhaseGConfigInt(TEXT("RBSystem"), 0) != 0) ? 1 : 0;
	const int32 ExVIP = (Net && Net->GetPhaseGConfigInt(TEXT("VIPSystem"), 0) != 0) ? 1 : 0;
	const int32 ExAttendance = (Net && Net->GetPhaseGConfigInt(TEXT("UseAttendance"), 0) != 0) ? 1 : 0;
	const int32 ExCTF = (Net && Net->GetPhaseGConfigInt(TEXT("EventCTF"), 0) != 0) ? 1 : 0;
	const int32 ExSW = (Net && Net->GetPhaseGConfigInt(TEXT("EventSchoolWars"), 0) != 0) ? 1 : 0;
	const int32 ExCDM = (Net && Net->GetPhaseGConfigInt(TEXT("EventClubDeathMatch"), 0) != 0) ? 1 : 0;
	const int32 ExClubAllianceCfg = (Net && Net->GetPhaseGConfigInt(TEXT("UseClubAlliance"), 0) != 0) ? 1 : 0;
	const int32 ExClubAllianceUi = (!PC->ClubAllianceListBox.IsValid()) ? 0 : 1;
	const int32 ExClubAlliance = (ExClubAllianceCfg != 0 || ExClubAllianceUi != 0) ? 1 : 0;
	const FString ExcludedLine = FString::Printf(
		TEXT("[PhaseG] Excluded Post=%d Reborn=%d VIP=%d Attendance=%d CTF=%d SW=%d CDM=%d ClubAlliance=%d"),
		ExPost, ExReborn, ExVIP, ExAttendance, ExCTF, ExSW, ExCDM, ExClubAlliance);
	Lines.Add(ExcludedLine);

	for (const FString& L : Lines)
	{
		UE_LOG(LogTemp, Display, TEXT("%s"), *L);
	}

	const FString AuditLogPath = GetPhaseGAuditFilePath();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(AuditLogPath), true);
	FFileHelper::SaveStringArrayToFile(Lines, *AuditLogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool FRanPhaseGAudit::OpenWindowForAudit(ARanPlayerController* PC, const FString& WindowKey)
{
	if (!PC || !PC->PhaseGWindows.IsValid())
	{
		return false;
	}

	const FString CleanKey = WindowKey.TrimStartAndEnd().ToLower();
	if (CleanKey.IsEmpty())
	{
		return false;
	}

	PC->PhaseGWindows->CloseAllWindows(PC);

	// Ensure NPC-contextual shop windows display full TSV catalog when opened standalone offline
	if (CleanKey == TEXT("contrishop") || CleanKey == TEXT("currencyshop") || CleanKey == TEXT("chaosmachine"))
	{
		PC->PhaseGWindows->SetActiveNpcContext(0, 0, 0, TEXT(""));
	}

	const bool bOpened = PC->PhaseGWindows->OpenWindowByKey(PC, CleanKey, true);
	return bOpened;
}

bool FRanPhaseGAudit::HandleStep10Command(ARanPlayerController* PC, const FString& CmdLine, const FString& QaRole, TFunctionRef<void(const FString&)> AuditFn)
{
	if (!PC)
	{
		return false;
	}

	const FString Trimmed = CmdLine.TrimStartAndEnd();
	FString Cmd;
	FString Arg;
	if (!Trimmed.Split(TEXT(" "), &Cmd, &Arg))
	{
		Cmd = Trimmed;
	}
	Cmd = Cmd.TrimStartAndEnd().ToUpper();
	Arg = Arg.TrimStartAndEnd();

	UGameInstance* GI = PC->GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	if (Cmd == TEXT("PHASEG_AUDIT"))
	{
		RunAudit(PC);
		const int32 ItemMix = Net ? Net->GetItemMixRecipes().Num() : 0;
		const int32 Pandora = Net ? Net->GetPandoraCatalog().Num() : 0;
		const int32 Codex = Net ? Net->GetCodexDefs().Num() : 0;
		const int32 Activity = Net ? Net->GetActivityDefs().Num() : 0;
		const int32 DailyLogin = Net ? Net->GetDailyLoginDayDefs().Num() : 0;
		const int32 PartyFinder = Net ? Net->GetPartyFinderMaps().Num() : 0;
		const int32 SearchItems = Net ? Net->GetSearchItemNames().Num() : 0;
		const int32 BossMaps = CountBossMapsInRegistry(Net);

		AuditFn(FString::Printf(
			TEXT("[Step10QA] CMD_OK PHASEG_AUDIT Role=%s ItemMix=%d Pandora=%d Codex=%d Activity=%d DailyLogin=%d PartyFinder=%d SearchItems=%d BossMaps=%d"),
			*QaRole, ItemMix, Pandora, Codex, Activity, DailyLogin, PartyFinder, SearchItems, BossMaps));
		return true;
	}

	if (Cmd == TEXT("BOSS_DETAIL_REQ"))
	{
		int32 MapMain = 2;
		int32 MapSub = 0;
		FindFirstBossMapEntry(Net, MapMain, MapSub);
		const bool bSent = Net ? Net->SendBossDetailRequest(0, MapMain, MapSub, 0, 0) : false;
		AuditFn(FString::Printf(
			TEXT("[Step10QA] CMD_OK BOSS_DETAIL_REQ Role=%s Map=(%d,%d) Sent=%d Details=%d"),
			*QaRole, MapMain, MapSub, bSent ? 1 : 0, Net ? Net->GetAllBossDetails().Num() : 0));
		return true;
	}

	if (Cmd == TEXT("LIVESHOP_OPEN"))
	{
		const bool bSent = Net ? Net->SendLiveShopOpen() : false;
		const FRanLiveShopState St = Net ? Net->GetLiveShopState() : FRanLiveShopState{};
		AuditFn(FString::Printf(
			TEXT("[Step10QA] CMD_OK LIVESHOP_OPEN Role=%s Sent=%d Catalog=%d Topup=%d Online=%d"),
			*QaRole, bSent ? 1 : 0, St.Catalog.Num(), St.TopupBalance, St.OnlineBalance));
		return true;
	}

	if (Cmd == TEXT("PARTY_FINDER_SEARCH"))
	{
		const bool bSent = Net ? Net->SendPartyFinderSearch(0) : false;
		AuditFn(FString::Printf(
			TEXT("[Step10QA] CMD_OK PARTY_FINDER_SEARCH Role=%s Sent=%d Results=%d"),
			*QaRole, bSent ? 1 : 0, Net ? Net->GetPartyFinderResults().Num() : 0));
		return true;
	}

	if (Cmd == TEXT("PMARKET_SEARCH_ITEM"))
	{
		FRanShopSearchQuery Q;
		if (Net && Net->GetSearchItemNames().Num() > 0)
		{
			Q.ItemName = Net->GetSearchItemNames()[0];
		}
		else
		{
			Q.ItemName = TEXT("Potion");
		}
		const bool bSent = Net ? Net->SendShopItemSearch(Q) : false;
		AuditFn(FString::Printf(
			TEXT("[Step10QA] CMD_OK PMARKET_SEARCH_ITEM Role=%s Query=%s Sent=%d Results=%d"),
			*QaRole, *Q.ItemName, bSent ? 1 : 0, Net ? Net->GetShopSearchResults().Num() : 0));
		return true;
	}

	if (Cmd == TEXT("PBG_INFO"))
	{
		const bool bSent = Net ? Net->SendPbgScoreInfoRequest() : false;
		const FRanPbgState St = Net ? Net->GetPbgState() : FRanPbgState{};
		AuditFn(FString::Printf(
			TEXT("[Step10QA] CMD_OK PBG_INFO Role=%s Sent=%d State=%d Remain=%.1f Reg=%d"),
			*QaRole, bSent ? 1 : 0, static_cast<int32>(St.State), St.RemainSeconds, St.bRegistered ? 1 : 0));
		return true;
	}

	if (Cmd == TEXT("WOE_INFO"))
	{
		const bool bSent = Net ? Net->SendWoeTowerInfoRequest() : false;
		const FRanWoeState St = Net ? Net->GetWoeState() : FRanWoeState{};
		AuditFn(FString::Printf(
			TEXT("[Step10QA] CMD_OK WOE_INFO Role=%s Sent=%d State=%d Remain=%.1f Reg=%d"),
			*QaRole, bSent ? 1 : 0, static_cast<int32>(St.State), St.RemainSeconds, St.bRegistered ? 1 : 0));
		return true;
	}

	if (Cmd == TEXT("PHASEG_WIN"))
	{
		const FString CleanKey = Arg.ToLower();
		const bool bOpened = !CleanKey.IsEmpty() && OpenWindowForAudit(PC, CleanKey);
		if (bOpened)
		{
			AuditFn(FString::Printf(TEXT("[Step10QA] CMD_OK PHASEG_WIN Role=%s Key=%s Opened=1"), *QaRole, *CleanKey));
		}
		else
		{
			AuditFn(FString::Printf(TEXT("[Step10QA] CMD_ERR PHASEG_WIN Role=%s Key=%s Opened=0"), *QaRole, *CleanKey));
		}
		return true;
	}

	return false;
}
