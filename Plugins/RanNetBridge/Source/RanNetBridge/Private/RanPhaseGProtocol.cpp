#include "RanNetBridgeSubsystem.h"
#include "Sockets.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogRanPhaseG, Log, All);

namespace
{
	FString PhaseGDecodeBytes(const uint8* Bytes, int32 MaxBytes)
	{
		FString Out;
		if (!Bytes || MaxBytes <= 0)
		{
			return Out;
		}
		for (int32 i = 0; i < MaxBytes; ++i)
		{
			const uint8 Ch = Bytes[i];
			if (Ch == 0)
			{
				break;
			}
			if (Ch >= 0xA1 && Ch <= 0xFB)
			{
				Out.AppendChar(static_cast<TCHAR>(0x0E00 + (Ch - 0xA0)));
			}
			else if (Ch >= 0x20 && Ch < 0x7F)
			{
				Out.AppendChar(static_cast<TCHAR>(Ch));
			}
		}
		return Out;
	}

	void PhaseGEncodeBytes(const FString& Src, char* Dest, int32 MaxBytesWithNull)
	{
		if (!Dest || MaxBytesWithNull <= 0)
		{
			return;
		}
		FMemory::Memzero(Dest, MaxBytesWithNull);
		const FString Clean = Src.TrimStartAndEnd();
		int32 OutPos = 0;
		const int32 MaxChars = MaxBytesWithNull - 1;
		for (int32 i = 0; i < Clean.Len() && OutPos < MaxChars; ++i)
		{
			const TCHAR Ch = Clean[i];
			if (Ch >= 0x20 && Ch < 0x7F)
			{
				Dest[OutPos++] = static_cast<char>(static_cast<uint8>(Ch));
			}
			else if (Ch >= 0x0E01 && Ch <= 0x0E5B)
			{
				Dest[OutPos++] = static_cast<char>(static_cast<uint8>((Ch - 0x0E00) + 0xA0));
			}
		}
		Dest[OutPos] = '\0';
	}

	bool LoadPhaseGTsvLines(const FString& FilePath, TArray<TArray<FString>>& OutRows, int32 MinCols = 1)
	{
		OutRows.Reset();
		TArray<FString> Lines;
		if (!FPaths::FileExists(FilePath) || !FFileHelper::LoadFileToStringArray(Lines, *FilePath))
		{
			return false;
		}

		bool bSkippedHeader = false;
		for (const FString& RawLine : Lines)
		{
			const FString Trimmed = RawLine.TrimStartAndEnd();
			if (Trimmed.IsEmpty() || Trimmed.StartsWith(TEXT("#")) || Trimmed.StartsWith(TEXT("//")))
			{
				continue;
			}
			if (!bSkippedHeader)
			{
				bSkippedHeader = true;
				continue;
			}
			TArray<FString> Cols;
			RawLine.ParseIntoArray(Cols, TEXT("\t"), false);
			if (Cols.Num() >= MinCols)
			{
				OutRows.Add(MoveTemp(Cols));
			}
		}
		return true;
	}

	int32 ParseIntCol(const TArray<FString>& Cols, int32 Index, int32 DefaultVal = 0)
	{
		if (!Cols.IsValidIndex(Index))
		{
			return DefaultVal;
		}
		const FString Val = Cols[Index].TrimStartAndEnd();
		if (Val.IsEmpty())
		{
			return DefaultVal;
		}
		if (Val.StartsWith(TEXT("0x"), ESearchCase::IgnoreCase))
		{
			return static_cast<int32>(FCString::Strtoui64(*Val, nullptr, 16));
		}
		return FCString::Atoi(*Val);
	}

	int64 ParseInt64Col(const TArray<FString>& Cols, int32 Index, int64 DefaultVal = 0)
	{
		if (!Cols.IsValidIndex(Index))
		{
			return DefaultVal;
		}
		const FString Val = Cols[Index].TrimStartAndEnd();
		if (Val.IsEmpty())
		{
			return DefaultVal;
		}
		return FCString::Atoi64(*Val);
	}

	float ParseFloatCol(const TArray<FString>& Cols, int32 Index, float DefaultVal = 0.0f)
	{
		if (!Cols.IsValidIndex(Index))
		{
			return DefaultVal;
		}
		const FString Val = Cols[Index].TrimStartAndEnd();
		if (Val.IsEmpty())
		{
			return DefaultVal;
		}
		return FCString::Atof(*Val);
	}

	FString ParseStrCol(const TArray<FString>& Cols, int32 Index)
	{
		return Cols.IsValidIndex(Index) ? Cols[Index].TrimStartAndEnd() : FString();
	}

	FString FormatOrderHex(const uint8 Order[16])
	{
		return BytesToHex(Order, 16);
	}

	void ConvertWirePbgPlayer(const FRanWirePbgPlayerData& In, FRanPbgPlayerScoreEntry& Out)
	{
		Out.CharID = static_cast<int32>(In.dwInfoCharID);
		Out.CharName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(In.szInfoCharName), 33);
		Out.School = static_cast<int32>(In.wInfoSchool);
		Out.CharClass = static_cast<int32>(In.wInfoClass);
		Out.Rank = static_cast<int32>(In.wRank);
		Out.Kills = static_cast<int32>(In.wScoreKill);
		Out.Deaths = static_cast<int32>(In.wScoreDeath);
		Out.Heal = static_cast<int32>(In.dwScoreHeal);
		Out.Resu = static_cast<int32>(In.wScoreResu);
		Out.TotalScore = static_cast<int32>(In.dwScoreTotal);
		Out.RewardPoint = static_cast<int32>(In.wRewardPoint);
	}

	void ConvertWireWoeGuildRank(const FRanWireWoeGuildRank& In, FRanWoeGuildRankEntry& Out)
	{
		Out.Index = In.nIndex;
		Out.ClubID = static_cast<int32>(In.dwClubID);
		Out.ClubRanking = static_cast<int32>(In.wClubRanking);
		Out.Kills = static_cast<int32>(In.wKillNum);
		Out.Deaths = static_cast<int32>(In.wDeathNum);
		Out.MarkVer = static_cast<int32>(In.dwMarkVer);
		Out.ClubName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(In.szClubName), 11);
		Out.LeaderName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(In.szLeaderName), 34);
	}

	void ConvertWireWoePlayerRank(const FRanWireWoePlayerRank& In, FRanWoePlayerRankEntry& Out)
	{
		Out.Index = In.nIndex;
		Out.CharID = static_cast<int32>(In.dwCharID);
		Out.Ranking = static_cast<int32>(In.wRanking);
		Out.Kills = static_cast<int32>(In.wKillNum);
		Out.Deaths = static_cast<int32>(In.wDeathNum);
		Out.School = static_cast<int32>(In.wSchool);
		Out.CharClass = static_cast<int32>(In.wClass);
		Out.HitCount = static_cast<int32>(In.dwCountHit);
		Out.Name = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(In.szName), 21);
	}

	void ConvertWireWoeResuRank(const FRanWireWoeRankResu& In, FRanWoeResuRankEntry& Out)
	{
		Out.Index = In.nIndex;
		Out.CharID = static_cast<int32>(In.dwCharID);
		Out.Ranking = static_cast<int32>(In.wRanking);
		Out.ResuNum = static_cast<int32>(In.wResuNum);
		Out.School = static_cast<int32>(In.wSchool);
		Out.CharClass = static_cast<int32>(In.wClass);
		Out.Name = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(In.szName), 21);
	}

	ERanBossViewStatus ComputeBossStatus(bool bIsAlive, float TimerSec)
	{
		if (bIsAlive)
		{
			return ERanBossViewStatus::Alive;
		}
		if (FMath::IsNearlyEqual(TimerSec, -1.0f))
		{
			return ERanBossViewStatus::Conditional;
		}
		if (FMath::IsNearlyEqual(TimerSec, -2.0f))
		{
			return ERanBossViewStatus::Unknown;
		}
		if (TimerSec > 0.0f)
		{
			return ERanBossViewStatus::Countdown;
		}
		return ERanBossViewStatus::AwaitingServer;
	}
}

void URanNetBridgeSubsystem::BumpPhaseGStateVersion(FName Domain)
{
	++PhaseGStateVersion;
	OnPhaseGStateUpdatedNative.Broadcast(Domain);
	OnPhaseGStateUpdated.Broadcast(Domain.ToString());
}

bool URanNetBridgeSubsystem::SendPhaseGFieldPacket(int32 MsgType, const void* PacketBytes, int32 PacketSize)
{
	if (!IsFieldConnected() || !PacketBytes || PacketSize < 8)
	{
		return false;
	}
	const uint8* Body = (PacketSize > 8) ? (static_cast<const uint8*>(PacketBytes) + 8) : nullptr;
	const int32 BodySize = FMath::Max(0, PacketSize - 8);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, MsgType, Body, BodySize);
}

bool URanNetBridgeSubsystem::SendPhaseGAgentPacket(int32 MsgType, const void* PacketBytes, int32 PacketSize)
{
	if (!IsConnected() || !PacketBytes || PacketSize < 8)
	{
		return false;
	}
	const uint8* Body = (PacketSize > 8) ? (static_cast<const uint8*>(PacketBytes) + 8) : nullptr;
	const int32 BodySize = FMath::Max(0, PacketSize - 8);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, MsgType, Body, BodySize);
}

void URanNetBridgeSubsystem::LoadPhaseGTables(const FString& DataDir)
{
	PhaseGConfigMap.Reset();
	PhaseGConfigMap.Add(TEXT("PandoraGoldValue"), TEXT("50000"));
	PhaseGConfigMap.Add(TEXT("PandoraEpValue"), TEXT("10"));
	PhaseGConfigMap.Add(TEXT("PandoraReqDelay"), TEXT("2.0"));
	PhaseGConfigMap.Add(TEXT("GachaItemMain"), TEXT("0"));
	PhaseGConfigMap.Add(TEXT("GachaItemSub"), TEXT("23"));
	PhaseGConfigMap.Add(TEXT("GachaMaxPoint"), TEXT("29"));
	PhaseGConfigMap.Add(TEXT("SelfBuffPayBA"), TEXT("5000"));
	PhaseGConfigMap.Add(TEXT("SelfBuffPayFull"), TEXT("6000"));
	PhaseGConfigMap.Add(TEXT("PlatBuffGoldCosts"), TEXT("3000000;7000000;14000000"));
	PhaseGConfigMap.Add(TEXT("PlatBuffPointCosts"), TEXT("300;700;1400"));
	PhaseGConfigMap.Add(TEXT("DailyLoginTimeMax"), TEXT("900"));
	PhaseGConfigMap.Add(TEXT("AutoPilotRangeMax"), TEXT("500"));
	PhaseGConfigMap.Add(TEXT("PartyFinderSearchDelay"), TEXT("10"));
	PhaseGConfigMap.Add(TEXT("PartyFinderJoinDelay"), TEXT("5"));
	PhaseGConfigMap.Add(TEXT("CurrencyShopDelay"), TEXT("1"));
	PhaseGConfigMap.Add(TEXT("EnchantNoticeMinLevel"), TEXT("7"));

	TArray<TArray<FString>> Rows;

	// 1. PhaseGConfig.tsv
	if (LoadPhaseGTsvLines(DataDir / TEXT("PhaseGConfig.tsv"), Rows, 2))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			const FString Key = ParseStrCol(Cols, 0);
			if (!Key.IsEmpty())
			{
				FString Val = ParseStrCol(Cols, 1);
				if (Key == TEXT("PlatBuffGoldCosts") || Key == TEXT("PlatBuffPointCosts"))
				{
					Val.ReplaceInline(TEXT(","), TEXT(";"));
				}
				PhaseGConfigMap.Add(Key, Val);
			}
		}
	}

	// 2. ItemMixRegistry.tsv
	ItemMixRecipes.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("ItemMixRegistry.tsv"), Rows, 12))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanItemMixRecipe R;
			R.ProductID = ParseIntCol(Cols, 0);
			R.Category = ParseIntCol(Cols, 1);
			R.ResultMain = ParseIntCol(Cols, 2, 65535);
			R.ResultSub = ParseIntCol(Cols, 3, 65535);
			R.ResultNum = ParseIntCol(Cols, 4, 1);
			R.GoldCost = ParseInt64Col(Cols, 5);
			R.ActivityPointCost = ParseIntCol(Cols, 6);
			R.RatePct = ParseFloatCol(Cols, 7);
			R.DurationSec = ParseFloatCol(Cols, 8);
			R.ReqLevel = ParseIntCol(Cols, 9);
			R.ReqClassFlags = ParseIntCol(Cols, 10);
			R.ReqContri = ParseIntCol(Cols, 11);
			const FString MatsSpec = ParseStrCol(Cols, 12);
			TArray<FString> MatTokens;
			MatsSpec.ParseIntoArray(MatTokens, TEXT(";"), true);
			for (const FString& Tok : MatTokens)
			{
				TArray<FString> Parts;
				Tok.ParseIntoArray(Parts, TEXT(":"), true);
				if (Parts.Num() >= 3)
				{
					FRanItemMixMaterial Mat;
					Mat.MainID = FCString::Atoi(*Parts[0]);
					Mat.SubID = FCString::Atoi(*Parts[1]);
					Mat.Count = FCString::Atoi(*Parts[2]);
					R.Materials.Add(Mat);
				}
			}
			ItemMixRecipes.Add(MoveTemp(R));
		}
	}

	// 3. PandoraBoxRegistry.tsv
	PandoraBoxCatalog.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("PandoraBoxRegistry.tsv"), Rows, 7))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanPandoraBoxCatalogEntry E;
			E.Index = ParseIntCol(Cols, 0);
			E.ItemMain = ParseIntCol(Cols, 1, 65535);
			E.ItemSub = ParseIntCol(Cols, 2, 65535);
			E.ChancePct = ParseFloatCol(Cols, 3);
			E.GoldPrice = ParseInt64Col(Cols, 4);
			E.EpPrice = ParseIntCol(Cols, 5);
			E.RareTier = ParseIntCol(Cols, 6);
			E.bIsRare = (E.RareTier > 0);
			PandoraBoxCatalog.Add(E);
		}
	}

	// 4. ContributionShopRegistry.tsv
	ContributionShopItems.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("ContributionShopRegistry.tsv"), Rows, 15))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanContributionShopItem E;
			E.ShopFile = ParseStrCol(Cols, 0).ToLower();
			E.ShopTitle = ParseStrCol(Cols, 1);
			E.CategoryID = ParseIntCol(Cols, 2);
			E.CategoryName = ParseStrCol(Cols, 3);
			E.ItemMain = ParseIntCol(Cols, 4, 65535);
			E.ItemSub = ParseIntCol(Cols, 5, 65535);
			E.Damage = ParseIntCol(Cols, 6);
			E.Defense = ParseIntCol(Cols, 7);
			E.ResFire = ParseIntCol(Cols, 8);
			E.ResIce = ParseIntCol(Cols, 9);
			E.ResElec = ParseIntCol(Cols, 10);
			E.ResPoison = ParseIntCol(Cols, 11);
			E.ResSpirit = ParseIntCol(Cols, 12);
			E.GenRV = ParseIntCol(Cols, 13);
			E.ContributionPrice = ParseIntCol(Cols, 14);
			ContributionShopItems.Add(MoveTemp(E));
		}
	}

	// 5. CurrencyShopRegistry.tsv
	CurrencyShopItems.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("CurrencyShopRegistry.tsv"), Rows, 15))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanCurrencyShopItem E;
			E.ShopFile = ParseStrCol(Cols, 0).ToLower();
			E.ShopTitle = ParseStrCol(Cols, 1);
			E.ItemMain = ParseIntCol(Cols, 2, 65535);
			E.ItemSub = ParseIntCol(Cols, 3, 65535);
			E.Damage = ParseIntCol(Cols, 4);
			E.Defense = ParseIntCol(Cols, 5);
			E.ResFire = ParseIntCol(Cols, 6);
			E.ResIce = ParseIntCol(Cols, 7);
			E.ResElec = ParseIntCol(Cols, 8);
			E.ResPoison = ParseIntCol(Cols, 9);
			E.ResSpirit = ParseIntCol(Cols, 10);
			E.GenRV = ParseIntCol(Cols, 11);
			E.MoneyPrice = ParseInt64Col(Cols, 12);
			E.GamePointPrice = ParseIntCol(Cols, 13);
			E.WarChipPrice = ParseIntCol(Cols, 14);
			CurrencyShopItems.Add(MoveTemp(E));
		}
	}

	// 6. SkillPurchaseRegistry.tsv
	SkillPurchaseEntries.Reset();
	SkillPurchaseCostMap.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("SkillPurchaseRegistry.tsv"), Rows, 3))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanSkillPurchaseEntry E;
			E.SkillMain = ParseIntCol(Cols, 0, 65535);
			E.SkillSub = ParseIntCol(Cols, 1, 65535);
			E.Cost = ParseInt64Col(Cols, 2);
			SkillPurchaseEntries.Add(E);
			SkillPurchaseCostMap.Add(MakeNativeKey(E.SkillMain, E.SkillSub), E.Cost);
		}
	}

	// 7. CodexRegistry.tsv
	CodexDefs.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("CodexRegistry.tsv"), Rows, 26))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanCodexDef E;
			E.CodexID = ParseIntCol(Cols, 0);
			E.Category = ParseIntCol(Cols, 1);
			E.Title = ParseStrCol(Cols, 2);
			E.Badge = ParseStrCol(Cols, 3);
			E.RewardVal = ParseIntCol(Cols, 4);
			E.NotifyType = ParseIntCol(Cols, 5);
			for (int32 SlotIdx = 0; SlotIdx < 5; ++SlotIdx)
			{
				const int32 Base = 6 + SlotIdx * 4;
				FRanCodexItemSlotDef Slot;
				Slot.ItemMain = ParseIntCol(Cols, Base + 0, 65535);
				Slot.ItemSub = ParseIntCol(Cols, Base + 1, 65535);
				Slot.Grade = ParseIntCol(Cols, Base + 2);
				Slot.Qty = ParseIntCol(Cols, Base + 3);
				E.Slots.Add(Slot);
			}
			CodexDefs.Add(MoveTemp(E));
		}
	}

	// 8. ActivityRegistry.tsv
	ActivityDefs.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("ActivityRegistry.tsv"), Rows, 10))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanActivityDef E;
			E.ActivityID = ParseIntCol(Cols, 0);
			E.NotifyType = ParseIntCol(Cols, 1);
			E.ObjectType = ParseIntCol(Cols, 2);
			E.ObjectIDMain = ParseIntCol(Cols, 3, 65535);
			E.ObjectIDSub = ParseIntCol(Cols, 4, 65535);
			E.ProgressMax = ParseIntCol(Cols, 5);
			E.RewardPoint = ParseIntCol(Cols, 6);
			E.RewardBadge = ParseStrCol(Cols, 7);
			E.Title = ParseStrCol(Cols, 8);
			E.Desc = ParseStrCol(Cols, 9);
			ActivityDefs.Add(MoveTemp(E));
		}
	}

	// 9. BattlePassMissions.tsv + BattlePassRewards.tsv
	BattlePassMissionDefs.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("BattlePassMissions.tsv"), Rows, 7))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanBattlePassMissionDef E;
			E.MissionID = ParseIntCol(Cols, 0);
			E.Type = ParseIntCol(Cols, 1);
			E.TargetMain = ParseIntCol(Cols, 2, 65535);
			E.TargetSub = ParseIntCol(Cols, 3, 65535);
			E.ProgressMax = ParseIntCol(Cols, 4);
			E.RewardExp = ParseIntCol(Cols, 5);
			E.Title = ParseStrCol(Cols, 6);
			BattlePassMissionDefs.Add(MoveTemp(E));
		}
	}

	BattlePassRewardDefs.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("BattlePassRewards.tsv"), Rows, 5))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanBattlePassRewardDef E;
			E.Level = ParseIntCol(Cols, 0);
			E.NormalMain = ParseIntCol(Cols, 1, 65535);
			E.NormalSub = ParseIntCol(Cols, 2, 65535);
			E.PremiumMain = ParseIntCol(Cols, 3, 65535);
			E.PremiumSub = ParseIntCol(Cols, 4, 65535);
			BattlePassRewardDefs.Add(E);
		}
	}

	// 10. DailyLoginRegistry.tsv
	DailyLoginDayDefs.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("DailyLoginRegistry.tsv"), Rows, 3))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanDailyLoginDayDef E;
			E.Day = ParseIntCol(Cols, 0);
			E.RewardMain = ParseIntCol(Cols, 1, 65535);
			E.RewardSub = ParseIntCol(Cols, 2, 65535);
			DailyLoginDayDefs.Add(E);
		}
	}

	// 11. PartyFinderRegistry.tsv
	PartyFinderMapDefs.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("PartyFinderRegistry.tsv"), Rows, 4))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanPartyFinderMapDef E;
			E.Index = ParseIntCol(Cols, 0);
			E.MapMain = ParseIntCol(Cols, 1, 65535);
			E.MapSub = ParseIntCol(Cols, 2, 65535);
			E.MapLabel = ParseStrCol(Cols, 3);
			PartyFinderMapDefs.Add(MoveTemp(E));
		}
	}

	// 12. SearchItemList.tsv
	SearchItemWhitelist.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("SearchItemList.tsv"), Rows, 1))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			const FString Name = ParseStrCol(Cols, 0);
			if (!Name.IsEmpty())
			{
				SearchItemWhitelist.Add(Name);
			}
		}
	}

	// 13. TransformSkinRegistry.tsv
	TransformSkinChfMap.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("TransformSkinRegistry.tsv"), Rows, 2))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			const int32 SkinID = ParseIntCol(Cols, 0, -1);
			const FString Chf = ParseStrCol(Cols, 1);
			if (SkinID >= 0 && !Chf.IsEmpty())
			{
				TransformSkinChfMap.Add(SkinID, Chf);
			}
		}
	}

	// 14. PKComboRegistry.tsv
	PKComboDefMap.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("PKComboRegistry.tsv"), Rows, 3))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanPKComboDef E;
			E.ComboIndex = ParseIntCol(Cols, 0, -1);
			E.LabelKey = ParseStrCol(Cols, 1);
			E.SoundFile = ParseStrCol(Cols, 2);
			if (E.ComboIndex >= 0)
			{
				PKComboDefMap.Add(E.ComboIndex, MoveTemp(E));
			}
		}
	}

	// 15. EmoticonRegistry.tsv
	EmoticonDefs.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("EmoticonRegistry.tsv"), Rows, 4))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanEmoticonDef E;
			E.ID = ParseIntCol(Cols, 0);
			E.bUsed = (ParseIntCol(Cols, 1) != 0);
			E.Motion = ParseIntCol(Cols, 2);
			E.TermList = ParseStrCol(Cols, 3);
			EmoticonDefs.Add(MoveTemp(E));
		}
	}

	// 16. ColorTableRegistry.tsv
	ColorTableMap.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("ColorTableRegistry.tsv"), Rows, 4))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			const int32 Idx = ParseIntCol(Cols, 0, -1);
			const uint8 R = static_cast<uint8>(FMath::Clamp(ParseIntCol(Cols, 1), 0, 255));
			const uint8 G = static_cast<uint8>(FMath::Clamp(ParseIntCol(Cols, 2), 0, 255));
			const uint8 B = static_cast<uint8>(FMath::Clamp(ParseIntCol(Cols, 3), 0, 255));
			if (Idx >= 0)
			{
				ColorTableMap.Add(Idx, FColor(R, G, B, 255));
			}
		}
	}

	// 17. HelpRegistry.tsv
	HelpNodes.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("HelpRegistry.tsv"), Rows, 5))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanHelpNodeDef E;
			E.NodeIndex = ParseIntCol(Cols, 0);
			E.ParentIndex = ParseIntCol(Cols, 1, -1);
			E.Depth = ParseIntCol(Cols, 2);
			E.Title = ParseStrCol(Cols, 3);
			FString Body = ParseStrCol(Cols, 4);
			Body.ReplaceInline(TEXT("<br>"), TEXT("\n"), ESearchCase::IgnoreCase);
			Body.ReplaceInline(TEXT("\\n"), TEXT("\n"));
			E.Content = MoveTemp(Body);
			HelpNodes.Add(MoveTemp(E));
		}
	}

	// 18. TipRegistry.tsv
	TipTexts.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("TipRegistry.tsv"), Rows, 2))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			const FString Txt = ParseStrCol(Cols, 1);
			if (!Txt.IsEmpty())
			{
				TipTexts.Add(Txt);
			}
		}
	}

	// 19. ItemRestrictionRegistry.tsv
	ItemRestrictionEntries.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("ItemRestrictionRegistry.tsv"), Rows, 4))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanItemRestrictionEntry E;
			E.Scope = ParseStrCol(Cols, 0).ToUpper();
			E.ItemMain = ParseIntCol(Cols, 1, 65535);
			E.ItemSub = ParseIntCol(Cols, 2, 65535);
			E.TargetID = ParseIntCol(Cols, 3);
			ItemRestrictionEntries.Add(MoveTemp(E));
		}
	}

	// 20. MapDropFilterRegistry.tsv
	MapDropFilterEntries.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("MapDropFilterRegistry.tsv"), Rows, 4))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanMapDropFilterEntry E;
			E.MapMain = ParseIntCol(Cols, 0, 65535);
			E.MapSub = ParseIntCol(Cols, 1, 65535);
			E.ItemMain = ParseIntCol(Cols, 2, 65535);
			E.ItemSub = ParseIntCol(Cols, 3, 65535);
			MapDropFilterEntries.Add(E);
		}
	}

	// 21. ClassConstRegistry.tsv
	ClassConstDefs.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("ClassConstRegistry.tsv"), Rows, 20))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanClassConstDef E;
			E.ClassIdx = ParseIntCol(Cols, 0);
			E.WalkVelo = ParseFloatCol(Cols, 1);
			E.RunVelo = ParseFloatCol(Cols, 2);
			E.HP_STR = ParseFloatCol(Cols, 3);
			E.MP_SPI = ParseFloatCol(Cols, 4);
			E.SP_STA = ParseFloatCol(Cols, 5);
			E.HIT_DEX = ParseFloatCol(Cols, 6);
			E.AVOID_DEX = ParseFloatCol(Cols, 7);
			E.DEFENSE_DEX = ParseFloatCol(Cols, 8);
			E.PA_POW = ParseFloatCol(Cols, 9);
			E.PA_DEX = ParseFloatCol(Cols, 10);
			E.SA_POW = ParseFloatCol(Cols, 11);
			E.SA_DEX = ParseFloatCol(Cols, 12);
			E.MA_DEX = ParseFloatCol(Cols, 13);
			E.MA_SPI = ParseFloatCol(Cols, 14);
			E.MA_INT = ParseFloatCol(Cols, 15);
			E.CONV_AP = ParseFloatCol(Cols, 16);
			E.CONV_DP = ParseFloatCol(Cols, 17);
			E.CONV_PA = ParseFloatCol(Cols, 18);
			E.CONV_SA = ParseFloatCol(Cols, 19);
			E.BeginStats = ParseStrCol(Cols, 28);
			E.LvlUpStats = ParseStrCol(Cols, 29);
			E.ClassEffect = ParseStrCol(Cols, 30);
			ClassConstDefs.Add(MoveTemp(E));
		}
	}

	// 22. CharsetRegistry.tsv
	CharsetDefs.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("CharsetRegistry.tsv"), Rows, 12))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanCharsetDef E;
			E.CharsetStem = ParseStrCol(Cols, 0);
			E.Tribe = ParseIntCol(Cols, 1);
			E.CharClass = ParseIntCol(Cols, 2);
			E.School = ParseIntCol(Cols, 3);
			E.Sex = ParseIntCol(Cols, 4);
			E.Hair = ParseIntCol(Cols, 5);
			E.HairColor = ParseIntCol(Cols, 6);
			E.Face = ParseIntCol(Cols, 7);
			E.StartMapMain = ParseIntCol(Cols, 8, 65535);
			E.StartMapSub = ParseIntCol(Cols, 9, 65535);
			E.StartGate = ParseIntCol(Cols, 10);
			TArray<FString> PosParts;
			ParseStrCol(Cols, 11).ParseIntoArray(PosParts, TEXT(","), true);
			if (PosParts.Num() >= 3)
			{
				E.StartPos = FVector(FCString::Atof(*PosParts[0]), FCString::Atof(*PosParts[1]), FCString::Atof(*PosParts[2]));
			}
			CharsetDefs.Add(MoveTemp(E));
		}
	}

	// 23. ChaosMachineRegistry.tsv
	ChaosMachineDefs.Reset();
	if (LoadPhaseGTsvLines(DataDir / TEXT("ChaosMachineRegistry.tsv"), Rows, 14))
	{
		for (const TArray<FString>& Cols : Rows)
		{
			FRanChaosMachineDef E;
			E.ReqGroupID = ParseIntCol(Cols, 0);
			E.ResultGroupID = ParseIntCol(Cols, 1);
			E.Cost = ParseInt64Col(Cols, 2);
			E.ChancePct = ParseFloatCol(Cols, 3);
			for (int32 i = 0; i < 3; ++i)
			{
				const int32 Base = 4 + i * 3;
				FRanChaosMachineMat Mat;
				Mat.ItemMain = ParseIntCol(Cols, Base + 0, 65535);
				Mat.ItemSub = ParseIntCol(Cols, Base + 1, 65535);
				Mat.Num = ParseIntCol(Cols, Base + 2);
				E.Materials.Add(Mat);
			}
			E.bConsumeMainItem = (ParseIntCol(Cols, 13) != 0);
			ChaosMachineDefs.Add(MoveTemp(E));
		}
	}

	// Pre-populate BossDetailMap entries from MapRegistry bBossMap=1 + CrowSpawnMap if present
	BossDetailMap.Reset();
	for (const TPair<uint32, FRanMapRegistryEntry>& Pair : MapRegistry)
	{
		const FRanMapRegistryEntry& MapEntry = Pair.Value;
		if (!MapEntry.bBossMap)
		{
			continue;
		}
		if (const TArray<FRanCrowSpawnEntry>* Spawns = CrowSpawnMap.Find(MapEntry.WldStem))
		{
			for (const FRanCrowSpawnEntry& Spawn : *Spawns)
			{
				if (Spawn.bIsBoss)
				{
					const int32 MobKey = static_cast<int32>(MakeNativeKey(Spawn.CrowMain, Spawn.CrowSub));
					FRanBossDetailState State;
					State.GlobID = MobKey;
					State.MapMain = MapEntry.MainID;
					State.MapSub = MapEntry.SubID;
					State.MobMain = Spawn.CrowMain;
					State.MobSub = Spawn.CrowSub;
					State.bIsAlive = false;
					State.TimerSeconds = -2.0f;
					State.Status = ERanBossViewStatus::Unknown;
					BossDetailMap.Add(MobKey, State);
				}
			}
		}
	}

	PandoraBoxState.GoldSetting = FCString::Atoi64(*GetPhaseGConfigString(TEXT("PandoraGoldValue"), TEXT("50000")));
	PandoraBoxState.EpSetting = GetPhaseGConfigInt(TEXT("PandoraEpValue"), 10);
	PandoraBoxState.ReqDelay = GetPhaseGConfigFloat(TEXT("PandoraReqDelay"), 2.0f);

	UE_LOG(LogRanPhaseG, Display,
		TEXT("[RanNetBridge] Phase G Tables: ItemMix=%d Pandora=%d ContriShop=%d CurrShop=%d SkillPurch=%d Codex=%d Activity=%d BPMiss=%d BPRew=%d Daily=%d PartyMap=%d Search=%d TransSkin=%d PKCombo=%d Help=%d Tips=%d Restrict=%d DropFilter=%d ClassConst=%d Charset=%d Chaos=%d"),
		ItemMixRecipes.Num(), PandoraBoxCatalog.Num(), ContributionShopItems.Num(), CurrencyShopItems.Num(),
		SkillPurchaseEntries.Num(), CodexDefs.Num(), ActivityDefs.Num(), BattlePassMissionDefs.Num(),
		BattlePassRewardDefs.Num(), DailyLoginDayDefs.Num(), PartyFinderMapDefs.Num(), SearchItemWhitelist.Num(),
		TransformSkinChfMap.Num(), PKComboDefMap.Num(), HelpNodes.Num(), TipTexts.Num(),
		ItemRestrictionEntries.Num(), MapDropFilterEntries.Num(), ClassConstDefs.Num(), CharsetDefs.Num(),
		ChaosMachineDefs.Num());
}

void URanNetBridgeSubsystem::ParseCharJoinPhaseGFields(const uint8* CD, int32 CdLen)
{
	if (!CD || CdLen < 648)
	{
		return;
	}

	uint32 WarChips = 0, GamePoints = 0, PPoints = 0, VPoints = 0;
	int64 PlayTime = 0, PlayPoint = 0;
	uint16 GachaPromise = 0;
	uint32 BPLevel = 0, BPExp = 0, DayStreak = 0, PlatDur = 0;
	uint8 BPPremium = 0, PlatUsing = 0;
	int32 PlatType = 0;
	int64 PlatExpiry = 0;
	uint16 PlatStats[7] = {};

	FMemory::Memcpy(&WarChips, CD + 500, 4);
	FMemory::Memcpy(&GamePoints, CD + 504, 4);
	FMemory::Memcpy(&PlayTime, CD + 512, 8);
	FMemory::Memcpy(&PlayPoint, CD + 520, 8);
	FMemory::Memcpy(&PPoints, CD + 540, 4);
	FMemory::Memcpy(&VPoints, CD + 544, 4);
	FMemory::Memcpy(&GachaPromise, CD + 548, 2);
	FMemory::Memcpy(&BPLevel, CD + 560, 4);
	FMemory::Memcpy(&BPExp, CD + 564, 4);
	FMemory::Memcpy(&BPPremium, CD + 568, 1);
	FMemory::Memcpy(&DayStreak, CD + 584, 4);
	FMemory::Memcpy(&PlatType, CD + 612, 4);
	FMemory::Memcpy(&PlatDur, CD + 616, 4);
	FMemory::Memcpy(&PlatUsing, CD + 620, 1);
	FMemory::Memcpy(&PlatExpiry, CD + 624, 8);
	FMemory::Memcpy(PlatStats, CD + 632, 14);

	PhaseGCurrencies.WarChips = static_cast<int32>(WarChips);
	PhaseGCurrencies.GamePoints = static_cast<int32>(GamePoints);
	PhaseGCurrencies.PlayTime = PlayTime;
	PhaseGCurrencies.PlayPoint = PlayPoint;
	PhaseGCurrencies.PPoints = static_cast<int32>(PPoints);
	PhaseGCurrencies.VPoints = static_cast<int32>(VPoints);
	PhaseGCurrencies.ActivityPoint = LocalCharProfile.ActivityPoint;
	PhaseGCurrencies.ContributionPoint = LocalCharProfile.ContributionPoint;
	PhaseGCurrencies.GachaPromisePoint = static_cast<int32>(GachaPromise);
	PhaseGCurrencies.DayStreakCounter = static_cast<int32>(DayStreak);

	BattlePassState.Level = static_cast<int32>(BPLevel);
	BattlePassState.Exp = static_cast<int32>(BPExp);
	BattlePassState.bPremium = (BPPremium != 0);

	DailyLoginState.StreakCounter = static_cast<int32>(DayStreak);

	PlatBuffState.IndexType = PlatType;
	PlatBuffState.DurationTier = static_cast<int32>(PlatDur);
	PlatBuffState.bUsing = (PlatUsing != 0);
	PlatBuffState.ExpiryUnixTime = PlatExpiry;
	PlatBuffState.Attack = static_cast<int32>(PlatStats[0]);
	PlatBuffState.Defense = static_cast<int32>(PlatStats[1]);
	PlatBuffState.Shooting = static_cast<int32>(PlatStats[2]);
	PlatBuffState.Melee = static_cast<int32>(PlatStats[3]);
	PlatBuffState.Energy = static_cast<int32>(PlatStats[4]);
	PlatBuffState.Hitrate = static_cast<int32>(PlatStats[5]);
	PlatBuffState.Avoidrate = static_cast<int32>(PlatStats[6]);

	// Reset per-session active buff slots on char join
	LocalActiveBuffSlots.SetNum(28);
	for (int32 i = 0; i < 28; ++i)
	{
		LocalActiveBuffSlots[i] = FRanActiveSkillFactSlot();
		LocalActiveBuffSlots[i].SlotIndex = i;
	}
	LocalActiveTransformSkinID = -1;
	RemoteActiveBuffSlots.Reset();
	RemoteActiveTransformSkinIDs.Reset();
	CodexProgressMap.Reset();
	ActivityProgressMap.Reset();
	BattlePassState.Missions.Reset();
	BattlePassState.Rewards.Reset();
	DailyLoginState.Days.Reset();

	BumpPhaseGStateVersion(TEXT("CharJoin"));
}

void URanNetBridgeSubsystem::TickPhaseGState(float DeltaTime)
{
	if (bItemCompoundTaskActive)
	{
		ItemCompoundTaskTimer = FMath::Max(0.0f, ItemCompoundTaskTimer - DeltaTime);
		if (ItemCompoundTaskTimer <= 0.0f)
		{
			bItemCompoundTaskActive = false;
			BumpPhaseGStateVersion(TEXT("ItemMix"));
		}
	}

	PhaseGSecondTickAccum += DeltaTime;
	if (PhaseGSecondTickAccum < 1.0f)
	{
		return;
	}
	const float WholeSeconds = FMath::FloorToFloat(PhaseGSecondTickAccum);
	PhaseGSecondTickAccum -= WholeSeconds;

	bool bBossChanged = false;
	for (TPair<int32, FRanBossDetailState>& Pair : BossDetailMap)
	{
		FRanBossDetailState& Boss = Pair.Value;
		// Preserve -1.0f (Conditional) and -2.0f (Unknown) sentinels strictly
		if (!Boss.bIsAlive && Boss.TimerSeconds > 0.0f)
		{
			Boss.TimerSeconds = FMath::Max(0.0f, Boss.TimerSeconds - WholeSeconds);
			Boss.Status = ComputeBossStatus(false, Boss.TimerSeconds);
			bBossChanged = true;
		}
	}
	if (bBossChanged)
	{
		BumpPhaseGStateVersion(TEXT("BossViewer"));
	}

	if (DailyLoginState.RemainSeconds > 0.0f)
	{
		DailyLoginState.RemainSeconds = FMath::Max(0.0f, DailyLoginState.RemainSeconds - WholeSeconds);
		BumpPhaseGStateVersion(TEXT("DailyLogin"));
	}

	if (PbgState.RemainSeconds > 0.0f)
	{
		PbgState.RemainSeconds = FMath::Max(0.0f, PbgState.RemainSeconds - WholeSeconds);
	}

	if (WoeState.RemainSeconds > 0.0f)
	{
		WoeState.RemainSeconds = FMath::Max(0.0f, WoeState.RemainSeconds - WholeSeconds);
	}
}

void URanNetBridgeSubsystem::OnPhaseGRandomBoxOpened(int32 EmFB, int32 SelectedIndex)
{
	LastGachaFeedback = EmFB;
	LastGachaSelectedIndex = SelectedIndex;
	BumpPhaseGStateVersion(TEXT("Gacha"));
}

int32 URanNetBridgeSubsystem::ResolveTransformSkinIDForSkill(int32 SkillMain, int32 SkillSub) const
{
	const uint32 Key = MakeNativeKey(SkillMain, SkillSub);
	if (const FRanSkillMeta* Meta = SkillMetaMap.Find(Key))
	{
		return Meta->TransformSkinID;
	}
	return -1;
}

void URanNetBridgeSubsystem::UpdateSkillHoldBuffSlots(int32 CrowType, int32 TargetID, int32 SlotIndex, int32 SkillMain, int32 SkillSub, int32 SkillLevel, float AgeSec)
{
	if (CrowType != 0 || SlotIndex < 0 || SlotIndex >= 28) // CROW_PC == 0
	{
		return;
	}

	const bool bIsLocal = (static_cast<uint32>(TargetID) == LocalGaeaID);
	TArray<FRanActiveSkillFactSlot>& Slots = bIsLocal ? LocalActiveBuffSlots : RemoteActiveBuffSlots.FindOrAdd(TargetID);
	if (Slots.Num() != 28)
	{
		Slots.SetNum(28);
		for (int32 i = 0; i < 28; ++i)
		{
			Slots[i].SlotIndex = i;
		}
	}

	const int32 SkinID = ResolveTransformSkinIDForSkill(SkillMain, SkillSub);
	FRanActiveSkillFactSlot& Slot = Slots[SlotIndex];
	Slot.SlotIndex = SlotIndex;
	Slot.bActive = (SkillMain != 0xFFFF && SkillSub != 0xFFFF);
	Slot.SkillMain = SkillMain;
	Slot.SkillSub = SkillSub;
	Slot.SkillLevel = SkillLevel;
	Slot.AgeSeconds = AgeSec;
	Slot.TransformSkinID = SkinID;

	int32 NewActiveSkinID = -1;
	for (const FRanActiveSkillFactSlot& S : Slots)
	{
		if (S.bActive && S.TransformSkinID >= 0)
		{
			NewActiveSkinID = S.TransformSkinID;
			break;
		}
	}

	if (bIsLocal)
	{
		if (LocalActiveTransformSkinID != NewActiveSkinID)
		{
			LocalActiveTransformSkinID = NewActiveSkinID;
			OnTransformSkinChanged.Broadcast(TargetID, true, NewActiveSkinID);
		}
	}
	else
	{
		const int32* PrevSkinPtr = RemoteActiveTransformSkinIDs.Find(TargetID);
		const int32 PrevSkin = PrevSkinPtr ? *PrevSkinPtr : -1;
		if (PrevSkin != NewActiveSkinID)
		{
			RemoteActiveTransformSkinIDs.Add(TargetID, NewActiveSkinID);
			OnTransformSkinChanged.Broadcast(TargetID, false, NewActiveSkinID);
		}
	}

	BumpPhaseGStateVersion(TEXT("SkillHold"));
}

void URanNetBridgeSubsystem::ResetSkillHoldBuffSlots(int32 CrowType, int32 TargetID, const uint8* ResetFlags28)
{
	if (CrowType != 0 || !ResetFlags28)
	{
		return;
	}

	const bool bIsLocal = (static_cast<uint32>(TargetID) == LocalGaeaID);
	TArray<FRanActiveSkillFactSlot>* SlotsPtr = bIsLocal ? &LocalActiveBuffSlots : RemoteActiveBuffSlots.Find(TargetID);
	if (!SlotsPtr || SlotsPtr->Num() != 28)
	{
		return;
	}

	for (int32 i = 0; i < 28; ++i)
	{
		if (ResetFlags28[i] != 0)
		{
			(*SlotsPtr)[i] = FRanActiveSkillFactSlot();
			(*SlotsPtr)[i].SlotIndex = i;
		}
	}

	int32 NewActiveSkinID = -1;
	for (const FRanActiveSkillFactSlot& S : *SlotsPtr)
	{
		if (S.bActive && S.TransformSkinID >= 0)
		{
			NewActiveSkinID = S.TransformSkinID;
			break;
		}
	}

	if (bIsLocal)
	{
		if (LocalActiveTransformSkinID != NewActiveSkinID)
		{
			LocalActiveTransformSkinID = NewActiveSkinID;
			OnTransformSkinChanged.Broadcast(TargetID, true, NewActiveSkinID);
		}
	}
	else
	{
		const int32* PrevSkinPtr = RemoteActiveTransformSkinIDs.Find(TargetID);
		const int32 PrevSkin = PrevSkinPtr ? *PrevSkinPtr : -1;
		if (PrevSkin != NewActiveSkinID)
		{
			RemoteActiveTransformSkinIDs.Add(TargetID, NewActiveSkinID);
			OnTransformSkinChanged.Broadcast(TargetID, false, NewActiveSkinID);
		}
	}

	BumpPhaseGStateVersion(TEXT("SkillHold"));
}

bool URanNetBridgeSubsystem::HandlePhaseGPacket(int32 MsgType, const uint8* PacketData, int32 PacketSize, bool /*bFromField*/)
{
	switch (MsgType)
	{
	// -------------------------------------------------------------------------
	// Lobby Follow-up Sync Packets
	// -------------------------------------------------------------------------
	case RAN_MSG_LOBBY_CHAR_ACTIVITY_PROG:
	case RAN_MSG_LOBBY_CHAR_ACTIVITY_DONE:
	{
		const bool bDone = (MsgType == RAN_MSG_LOBBY_CHAR_ACTIVITY_DONE);
		if (PacketSize >= 12)
		{
			uint32 Num = 0;
			FMemory::Memcpy(&Num, PacketData + 8, 4);
			const int32 MaxCount = (PacketSize - 12) / sizeof(FRanWireActivityCharData);
			const int32 Count = FMath::Min<int32>(static_cast<int32>(Num), MaxCount);
			for (int32 i = 0; i < Count; ++i)
			{
				FRanWireActivityCharData Wire;
				FMemory::Memcpy(&Wire, PacketData + 12 + i * sizeof(FRanWireActivityCharData), sizeof(Wire));
				FRanActivityProgressState& Entry = ActivityProgressMap.FindOrAdd(static_cast<int32>(Wire.dwActivityID));
				Entry.ActivityID = static_cast<int32>(Wire.dwActivityID);
				Entry.Type = Wire.emType;
				Entry.ProgressMain = static_cast<int32>(Wire.sidProgress.wMainID);
				Entry.ProgressSub = static_cast<int32>(Wire.sidProgress.wSubID);
				Entry.ProgressNow = static_cast<int32>(Wire.dwProgressNow);
				Entry.ProgressMax = static_cast<int32>(Wire.dwProgressMax);
				Entry.bCompleted = bDone || Entry.bCompleted;
			}
			BumpPhaseGStateVersion(TEXT("Activity"));
			OnActivityUpdated.Broadcast(PhaseGCurrencies.ActivityPoint);
		}
		return true;
	}

	case RAN_MSG_LOBBY_CHAR_INFO_PERSONAL_LOCK:
	{
		if (PacketSize >= 8 + 3 * static_cast<int32>(sizeof(FRanWirePersonalLock)))
		{
			for (int32 i = 0; i < 3; ++i)
			{
				FRanWirePersonalLock Wire;
				FMemory::Memcpy(&Wire, PacketData + 8 + i * sizeof(Wire), sizeof(Wire));
				PersonalLockSlots[i].bLocked = (Wire.bLock != 0);
				PersonalLockSlots[i].ErrorCount = static_cast<int32>(Wire.wErrorCount);
				OnPersonalLockUpdated.Broadcast(i, PersonalLockSlots[i].bLocked, 0);
			}
			BumpPhaseGStateVersion(TEXT("PersonalLock"));
		}
		return true;
	}

	case RAN_MSG_LOBBY_CHAR_INFO_PK_COMBO_COUNT:
	{
		if (PacketSize >= 8 + static_cast<int32>(sizeof(FRanWirePKComboCount)))
		{
			FRanWirePKComboCount Wire;
			FMemory::Memcpy(&Wire, PacketData + 8, sizeof(Wire));
			for (int32 i = 0; i < 8; ++i)
			{
				PKComboTierCounts[i] = static_cast<int32>(Wire.dwCount[i]);
			}
			BumpPhaseGStateVersion(TEXT("PKCombo"));
		}
		return true;
	}

	case RAN_MSG_LOBBY_CHAR_DAILYLOGIN_DATA:
	{
		if (PacketSize >= 12)
		{
			uint32 Num = 0;
			FMemory::Memcpy(&Num, PacketData + 8, 4);
			const int32 MaxCount = (PacketSize - 12) / sizeof(FRanWireDailyLoginCharData);
			const int32 Count = FMath::Min<int32>(static_cast<int32>(Num), MaxCount);
			for (int32 i = 0; i < Count; ++i)
			{
				FRanWireDailyLoginCharData Wire;
				FMemory::Memcpy(&Wire, PacketData + 12 + i * sizeof(Wire), sizeof(Wire));
				FRanDailyLoginDayState State;
				State.Day = static_cast<int32>(Wire.dwDay);
				State.bRewardClaimed = (Wire.bRewardClaimed != 0);
				State.DailyLoginUnixTime = Wire.cDailyLoginTime;
				DailyLoginState.Days.Add(State.Day, State);
			}
			BumpPhaseGStateVersion(TEXT("DailyLogin"));
			OnDailyLoginUpdated.Broadcast(0);
		}
		return true;
	}

	case RAN_MSG_LOBBY_CHAR_CODEX_PROG:
	case RAN_MSG_LOBBY_CHAR_CODEX_DONE:
	{
		const bool bDone = (MsgType == RAN_MSG_LOBBY_CHAR_CODEX_DONE);
		if (PacketSize >= 12)
		{
			uint32 Num = 0;
			FMemory::Memcpy(&Num, PacketData + 8, 4);
			const int32 MaxCount = (PacketSize - 12) / sizeof(FRanWireCodexCharData);
			const int32 Count = FMath::Min<int32>(static_cast<int32>(Num), MaxCount);
			for (int32 i = 0; i < Count; ++i)
			{
				FRanWireCodexCharData Wire;
				FMemory::Memcpy(&Wire, PacketData + 12 + i * sizeof(Wire), sizeof(Wire));
				FRanCodexProgressState& Entry = CodexProgressMap.FindOrAdd(static_cast<int32>(Wire.dwCodexID));
				Entry.CodexID = static_cast<int32>(Wire.dwCodexID);
				Entry.Type = Wire.emType;
				Entry.ProgressMain = static_cast<int32>(Wire.sidProgress.wMainID);
				Entry.ProgressSub = static_cast<int32>(Wire.sidProgress.wSubID);
				Entry.ProgressNow = static_cast<int32>(Wire.dwProgressNow);
				Entry.ProgressMax = static_cast<int32>(Wire.dwProgressMax);
				Entry.SlotItemDone = {
					static_cast<int32>(Wire.dwProgressItemDone1),
					static_cast<int32>(Wire.dwProgressItemDone2),
					static_cast<int32>(Wire.dwProgressItemDone3),
					static_cast<int32>(Wire.dwProgressItemDone4),
					static_cast<int32>(Wire.dwProgressItemDone5)
				};
				Entry.SlotQuantities = {
					static_cast<int32>(Wire.wQuantity1),
					static_cast<int32>(Wire.wQuantity2),
					static_cast<int32>(Wire.wQuantity3),
					static_cast<int32>(Wire.wQuantity4),
					static_cast<int32>(Wire.wQuantity5)
				};
				Entry.SlotGrades = {
					static_cast<int32>(Wire.wItemGrade1),
					static_cast<int32>(Wire.wItemGrade2),
					static_cast<int32>(Wire.wItemGrade3),
					static_cast<int32>(Wire.wItemGrade4),
					static_cast<int32>(Wire.wItemGrade5)
				};
				Entry.Quantity = Entry.SlotQuantities[0];
				Entry.bCompleted = bDone || Entry.bCompleted;
			}
			BumpPhaseGStateVersion(TEXT("Codex"));
			OnCodexUpdated.Broadcast(0);
		}
		return true;
	}

	case RAN_MSG_LOBBY_CHAR_BATTLEPASS_PROG:
	case RAN_MSG_LOBBY_CHAR_BATTLEPASS_DONE:
	{
		const bool bDone = (MsgType == RAN_MSG_LOBBY_CHAR_BATTLEPASS_DONE);
		if (PacketSize >= 12)
		{
			uint32 Num = 0;
			FMemory::Memcpy(&Num, PacketData + 8, 4);
			const int32 MaxCount = (PacketSize - 12) / sizeof(FRanWireBattlePassCharData);
			const int32 Count = FMath::Min<int32>(static_cast<int32>(Num), MaxCount);
			for (int32 i = 0; i < Count; ++i)
			{
				FRanWireBattlePassCharData Wire;
				FMemory::Memcpy(&Wire, PacketData + 12 + i * sizeof(Wire), sizeof(Wire));
				FRanBattlePassMissionState& Entry = BattlePassState.Missions.FindOrAdd(static_cast<int32>(Wire.dwBattlePassID));
				Entry.MissionID = static_cast<int32>(Wire.dwBattlePassID);
				Entry.Type = Wire.emType;
				Entry.ProgressMain = static_cast<int32>(Wire.sidProgress.wMainID);
				Entry.ProgressSub = static_cast<int32>(Wire.sidProgress.wSubID);
				Entry.ProgressNow = static_cast<int32>(Wire.dwProgressNow);
				Entry.ProgressMax = static_cast<int32>(Wire.dwProgressMax);
				Entry.bCompleted = bDone || Entry.bCompleted;
			}
			BumpPhaseGStateVersion(TEXT("BattlePass"));
			OnBattlePassUpdated.Broadcast(0);
		}
		return true;
	}

	case RAN_MSG_LOBBY_CHAR_BATTLEPASS_REWARD_DATA:
	{
		if (PacketSize >= 12)
		{
			uint32 Num = 0;
			FMemory::Memcpy(&Num, PacketData + 8, 4);
			const int32 MaxCount = (PacketSize - 12) / sizeof(FRanWireBattlePassRewardCharData);
			const int32 Count = FMath::Min<int32>(static_cast<int32>(Num), MaxCount);
			for (int32 i = 0; i < Count; ++i)
			{
				FRanWireBattlePassRewardCharData Wire;
				FMemory::Memcpy(&Wire, PacketData + 12 + i * sizeof(Wire), sizeof(Wire));
				FRanBattlePassRewardState State;
				State.Level = static_cast<int32>(Wire.dwLevel);
				State.bNormalClaimed = (Wire.bNormalClaimed != 0);
				State.bPremiumClaimed = (Wire.bPremiumClaimed != 0);
				BattlePassState.Rewards.Add(State.Level, State);
			}
			BumpPhaseGStateVersion(TEXT("BattlePass"));
			OnBattlePassUpdated.Broadcast(0);
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// Live Currency Updates
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_UPDATE_CONTRIBUTION_POINT:
	{
		if (PacketSize >= 12)
		{
			uint32 Val = 0;
			FMemory::Memcpy(&Val, PacketData + 8, 4);
			PhaseGCurrencies.ContributionPoint = static_cast<int32>(Val);
			LocalCharProfile.ContributionPoint = static_cast<int32>(Val);
			BumpPhaseGStateVersion(TEXT("Currency"));
		}
		return true;
	}

	case RAN_MSG_GCTRL_UPDATE_ACTIVITY_POINT:
	{
		if (PacketSize >= 12)
		{
			uint32 Val = 0;
			FMemory::Memcpy(&Val, PacketData + 8, 4);
			PhaseGCurrencies.ActivityPoint = static_cast<int32>(Val);
			LocalCharProfile.ActivityPoint = static_cast<int32>(Val);
			BumpPhaseGStateVersion(TEXT("Activity"));
			OnActivityUpdated.Broadcast(PhaseGCurrencies.ActivityPoint);
		}
		return true;
	}

	case RAN_MSG_GCTRL_UPDATE_WAR_CHIPS:
	{
		if (PacketSize >= 12)
		{
			uint32 Val = 0;
			FMemory::Memcpy(&Val, PacketData + 8, 4);
			PhaseGCurrencies.WarChips = static_cast<int32>(Val);
			BumpPhaseGStateVersion(TEXT("Currency"));
		}
		return true;
	}

	case RAN_MSG_GCTRL_UPDATE_GAME_POINTS:
	{
		if (PacketSize >= 12)
		{
			uint32 Val = 0;
			FMemory::Memcpy(&Val, PacketData + 8, 4);
			PhaseGCurrencies.GamePoints = static_cast<int32>(Val);
			BumpPhaseGStateVersion(TEXT("Currency"));
		}
		return true;
	}

	case RAN_MSG_GCTRL_UPDATE_PLAY_TIME:
	{
		if (PacketSize >= 16)
		{
			int64 Val = 0;
			FMemory::Memcpy(&Val, PacketData + 8, 8);
			PhaseGCurrencies.PlayTime = Val;
			BumpPhaseGStateVersion(TEXT("Currency"));
		}
		return true;
	}

	case RAN_MSG_GCTRL_UPDATE_PLAY_POINT:
	{
		if (PacketSize >= 16)
		{
			int64 Val = 0;
			FMemory::Memcpy(&Val, PacketData + 8, 8);
			PhaseGCurrencies.PlayPoint = Val;
			BumpPhaseGStateVersion(TEXT("Currency"));
		}
		return true;
	}

	case RAN_MSG_RETRIEVE_POINTS_FB:
	{
		if (PacketSize >= 20)
		{
			uint32 P = 0, V = 0;
			int32 FB = 0;
			FMemory::Memcpy(&P, PacketData + 8, 4);
			FMemory::Memcpy(&V, PacketData + 12, 4);
			FMemory::Memcpy(&FB, PacketData + 16, 4);
			PhaseGCurrencies.PPoints = static_cast<int32>(P);
			PhaseGCurrencies.VPoints = static_cast<int32>(V);
			BumpPhaseGStateVersion(TEXT("Currency"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("RetrievePoints"), FB, TEXT(""));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 1. Item Mix / Compound (4676, 4677)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_ITEM_COMPOUND_START_FB:
	{
		if (PacketSize >= sizeof(FRanWireItemCompoundStartFB))
		{
			FRanWireItemCompoundStartFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			LastItemCompoundStartFB = Msg.emFB;
			bItemCompoundTaskActive = (Msg.bItemCompoundTask != 0);
			ItemCompoundTaskDuration = Msg.fItemCompoundTaskTime;
			ItemCompoundTaskTimer = Msg.fItemCompoundTaskTimer;
			BumpPhaseGStateVersion(TEXT("ItemMix"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("ItemMixStart"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_ITEM_COMPOUND_PROCESS_FB:
	{
		if (PacketSize >= sizeof(FRanWireItemCompoundProcessFB))
		{
			FRanWireItemCompoundProcessFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			LastItemCompoundProcessFB = Msg.emFB;
			bItemCompoundTaskActive = false;
			ItemCompoundTaskTimer = 0.0f;
			BumpPhaseGStateVersion(TEXT("ItemMix"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("ItemMixProcess"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 2. Pandora's Box (5756, 5758, 5759, 5761, 5762, 5764)
	// -------------------------------------------------------------------------
	case RAN_MSG_PANDORA_BOX_SETTING_INFO:
	{
		if (PacketSize >= sizeof(FRanWirePandoraSettingInfo))
		{
			FRanWirePandoraSettingInfo Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			PandoraBoxState.GoldSetting = Msg.llGold;
			PandoraBoxState.EpSetting = static_cast<int32>(Msg.wEP);
			PandoraBoxState.PremChance = Msg.fPremChance;
			PandoraBoxState.ReqDelay = Msg.fReqDelay;
			BumpPhaseGStateVersion(TEXT("Pandora"));
			OnPandoraUpdated.Broadcast(PandoraBoxState);
		}
		return true;
	}

	case RAN_MSG_PANDORA_BOX_OPEN_FB:
	{
		if (PacketSize >= sizeof(FRanWirePandoraOpenFB))
		{
			FRanWirePandoraOpenFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			PandoraBoxState.LastFeedback = Msg.emFB;
			BumpPhaseGStateVersion(TEXT("Pandora"));
			OnPandoraUpdated.Broadcast(PandoraBoxState);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PandoraOpen"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_PANDORA_BOX_RESULT:
	{
		if (PacketSize >= sizeof(FRanWirePandoraBoxResult))
		{
			FRanWirePandoraBoxResult Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			PandoraBoxState.OpenCount = static_cast<int32>(Msg.sStatus.uCount);
			PandoraBoxState.ReqDelay = Msg.sStatus.fReqDelay;
			PandoraBoxState.Status = Msg.sStatus.emStatus;
			PandoraBoxState.Results.Reset();
			for (int32 i = 0; i < 10; ++i)
			{
				FRanPandoraBoxSlotState Slot;
				Slot.Index = Msg.sBOX[i].nIndex;
				Slot.ItemMain = static_cast<int32>(Msg.sBOX[i].sItemID.wMainID);
				Slot.ItemSub = static_cast<int32>(Msg.sBOX[i].sItemID.wSubID);
				Slot.Gold = Msg.sBOX[i].llGold;
				Slot.EP = static_cast<int32>(Msg.sBOX[i].wEP);
				Slot.Rate = Msg.sBOX[i].fRate;
				PandoraBoxState.Results.Add(Slot);
			}
			BumpPhaseGStateVersion(TEXT("Pandora"));
			OnPandoraUpdated.Broadcast(PandoraBoxState);
		}
		return true;
	}

	case RAN_MSG_PANDORA_BOX_BUY_ITEM_FB:
	{
		if (PacketSize >= sizeof(FRanWirePandoraBuyItemFB))
		{
			FRanWirePandoraBuyItemFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			PandoraBoxState.LastFeedback = Msg.emFB;
			BumpPhaseGStateVersion(TEXT("Pandora"));
			OnPandoraUpdated.Broadcast(PandoraBoxState);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PandoraBuy"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_PANDORA_BOX_REWARD_RARE_BRD:
	{
		if (PacketSize >= sizeof(FRanWirePandoraRareBrd))
		{
			FRanWirePandoraRareBrd Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			const FString Winner = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szChaName), 34);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PandoraRare"), static_cast<int32>(Msg.sBOX.sItemID.wMainID), Winner);
		}
		return true;
	}

	case RAN_MSG_PANDORA_BOX_CLEAR_RESULTS_FB:
	{
		if (PacketSize >= sizeof(FRanWirePandoraClearFB))
		{
			FRanWirePandoraClearFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			PandoraBoxState.LastFeedback = Msg.emFB;
			if (Msg.emFB == 0)
			{
				PandoraBoxState.Results.Reset();
			}
			BumpPhaseGStateVersion(TEXT("Pandora"));
			OnPandoraUpdated.Broadcast(PandoraBoxState);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PandoraClear"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 3 & 4. Contribution Shop, Currency Shop, Skill Purchase
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_NPC_CONTRIBUTION_SHOP_PURCHASE_FB:
	{
		if (PacketSize >= sizeof(FRanWireShopPurchaseFB))
		{
			FRanWireShopPurchaseFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			BumpPhaseGStateVersion(TEXT("ContriShop"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("ContriShop"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_CURRENCY_SHOP_PURCHASE_FB:
	{
		if (PacketSize >= sizeof(FRanWireShopPurchaseFB))
		{
			FRanWireShopPurchaseFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			BumpPhaseGStateVersion(TEXT("CurrencyShop"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("CurrencyShop"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_REQ_PURCHASE_SKILL_FB:
	{
		if (PacketSize >= sizeof(FRanWirePurchaseSkillFB))
		{
			FRanWirePurchaseSkillFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			BumpPhaseGStateVersion(TEXT("SkillPurchase"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("SkillPurchase"), Msg.emFB,
				FString::Printf(TEXT("%u_%u"), Msg.sSkillID.wMainID, Msg.sSkillID.wSubID));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 5. Codex (5736..5742)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_CODEX_UPDATE:
	case RAN_MSG_GCTRL_CODEX_COMPLETE:
	{
		if (PacketSize >= sizeof(FRanWireCodexUpdateMsg))
		{
			FRanWireCodexUpdateMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			FRanCodexProgressState& Entry = CodexProgressMap.FindOrAdd(static_cast<int32>(Msg.sData.dwCodexID));
			Entry.CodexID = static_cast<int32>(Msg.sData.dwCodexID);
			Entry.Type = Msg.sData.emType;
			Entry.ProgressMain = static_cast<int32>(Msg.sData.sidProgress.wMainID);
			Entry.ProgressSub = static_cast<int32>(Msg.sData.sidProgress.wSubID);
			Entry.ProgressNow = static_cast<int32>(Msg.sData.dwProgressNow);
			Entry.ProgressMax = static_cast<int32>(Msg.sData.dwProgressMax);
			Entry.SlotItemDone = {
				static_cast<int32>(Msg.sData.dwProgressItemDone1),
				static_cast<int32>(Msg.sData.dwProgressItemDone2),
				static_cast<int32>(Msg.sData.dwProgressItemDone3),
				static_cast<int32>(Msg.sData.dwProgressItemDone4),
				static_cast<int32>(Msg.sData.dwProgressItemDone5)
			};
			Entry.SlotQuantities = {
				static_cast<int32>(Msg.sData.wQuantity1),
				static_cast<int32>(Msg.sData.wQuantity2),
				static_cast<int32>(Msg.sData.wQuantity3),
				static_cast<int32>(Msg.sData.wQuantity4),
				static_cast<int32>(Msg.sData.wQuantity5)
			};
			Entry.SlotGrades = {
				static_cast<int32>(Msg.sData.wItemGrade1),
				static_cast<int32>(Msg.sData.wItemGrade2),
				static_cast<int32>(Msg.sData.wItemGrade3),
				static_cast<int32>(Msg.sData.wItemGrade4),
				static_cast<int32>(Msg.sData.wItemGrade5)
			};
			Entry.Quantity = Entry.SlotQuantities[0];
			Entry.bCompleted = (MsgType == RAN_MSG_GCTRL_CODEX_COMPLETE) || Entry.bCompleted;
			BumpPhaseGStateVersion(TEXT("Codex"));
			OnCodexUpdated.Broadcast(Entry.bCompleted ? 1 : 0);
		}
		return true;
	}

	case RAN_MSG_GCTRL_CODEX_COMPLETE_BRD:
	{
		return true;
	}

	case RAN_MSG_GCTRL_CODEX_NOTIFY_CLIENT:
	{
		if (PacketSize >= 8 + 33)
		{
			const FString CharName = PhaseGDecodeBytes(PacketData + 8, 33);
			const FString Title = PhaseGDecodeBytes(PacketData + 41, FMath::Min(250, PacketSize - 41));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("CodexNotify"), 1, FString::Printf(TEXT("%s: %s"), *CharName, *Title));
		}
		return true;
	}

	case RAN_MSG_GCTRL_REGISTER_CODEX_FB:
	{
		if (PacketSize >= sizeof(FRanWireRegisterCodexFB))
		{
			FRanWireRegisterCodexFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			BumpPhaseGStateVersion(TEXT("Codex"));
			OnCodexUpdated.Broadcast(Msg.emFB);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("CodexRegister"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 6. Activity & Badges (4678..4685)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_ACTIVITY_UPDATE:
	case RAN_MSG_GCTRL_ACTIVITY_COMPLETE:
	{
		if (PacketSize >= sizeof(FRanWireActivityUpdateMsg))
		{
			FRanWireActivityUpdateMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			FRanActivityProgressState& Entry = ActivityProgressMap.FindOrAdd(static_cast<int32>(Msg.sData.dwActivityID));
			Entry.ActivityID = static_cast<int32>(Msg.sData.dwActivityID);
			Entry.Type = Msg.sData.emType;
			Entry.ProgressMain = static_cast<int32>(Msg.sData.sidProgress.wMainID);
			Entry.ProgressSub = static_cast<int32>(Msg.sData.sidProgress.wSubID);
			Entry.ProgressNow = static_cast<int32>(Msg.sData.dwProgressNow);
			Entry.ProgressMax = static_cast<int32>(Msg.sData.dwProgressMax);
			Entry.bCompleted = (MsgType == RAN_MSG_GCTRL_ACTIVITY_COMPLETE) || Entry.bCompleted;
			BumpPhaseGStateVersion(TEXT("Activity"));
			OnActivityUpdated.Broadcast(PhaseGCurrencies.ActivityPoint);
		}
		return true;
	}

	case RAN_MSG_GCTRL_ACTIVITY_COMPLETE_BRD:
	{
		return true;
	}

	case RAN_MSG_GCTRL_ACTIVITY_NOTIFY_CLIENT:
	{
		if (PacketSize >= 8 + 33)
		{
			const FString CharName = PhaseGDecodeBytes(PacketData + 8, 33);
			const FString Title = PhaseGDecodeBytes(PacketData + 41, FMath::Min(250, PacketSize - 41));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("ActivityNotify"), 1, FString::Printf(TEXT("%s: %s"), *CharName, *Title));
		}
		return true;
	}

	case RAN_MSG_GCTRL_CHARACTER_BADGE_CHANGE_FB:
	{
		if (PacketSize >= sizeof(FRanWireBadgeChangeFB))
		{
			FRanWireBadgeChangeFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			const FString Badge = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szBadge), 33);
			if (Msg.emFB == 2) // EMFB_CHAR_TITLE_DONE
			{
				LocalActiveBadge = Badge;
			}
			BumpPhaseGStateVersion(TEXT("Badge"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("Badge"), Msg.emFB, Badge);
		}
		return true;
	}

	case RAN_MSG_GCTRL_CHARACTER_BADGE_CHANGE_BRD:
	{
		if (PacketSize >= sizeof(FRanWireBadgeChangeBrd))
		{
			FRanWireBadgeChangeBrd Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			const FString Badge = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szBadge), 33);
			RemoteBadges.Add(static_cast<int32>(Msg.broad.dwGaeaID), Badge);
			BumpPhaseGStateVersion(TEXT("Badge"));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 7. Battle Pass (5743..5755)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_BATTLEPASS_UPDATE:
	case RAN_MSG_GCTRL_BATTLEPASS_COMPLETE:
	{
		if (PacketSize >= sizeof(FRanWireBattlePassUpdateMsg))
		{
			FRanWireBattlePassUpdateMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			FRanBattlePassMissionState& Entry = BattlePassState.Missions.FindOrAdd(static_cast<int32>(Msg.sData.dwBattlePassID));
			Entry.MissionID = static_cast<int32>(Msg.sData.dwBattlePassID);
			Entry.Type = Msg.sData.emType;
			Entry.ProgressMain = static_cast<int32>(Msg.sData.sidProgress.wMainID);
			Entry.ProgressSub = static_cast<int32>(Msg.sData.sidProgress.wSubID);
			Entry.ProgressNow = static_cast<int32>(Msg.sData.dwProgressNow);
			Entry.ProgressMax = static_cast<int32>(Msg.sData.dwProgressMax);
			Entry.bCompleted = (MsgType == RAN_MSG_GCTRL_BATTLEPASS_COMPLETE) || Entry.bCompleted;
			BumpPhaseGStateVersion(TEXT("BattlePass"));
			OnBattlePassUpdated.Broadcast(0);
		}
		return true;
	}

	case RAN_MSG_GCTRL_BATTLEPASS_COMPLETE_BRD:
	{
		return true;
	}

	case RAN_MSG_GCTRL_BATTLEPASS_NOTIFY_CLIENT:
	{
		if (PacketSize >= 8 + 33)
		{
			const FString CharName = PhaseGDecodeBytes(PacketData + 8, 33);
			const FString Title = PhaseGDecodeBytes(PacketData + 41, FMath::Min(250, PacketSize - 41));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("BattlePassNotify"), 1, FString::Printf(TEXT("%s: %s"), *CharName, *Title));
		}
		return true;
	}

	case RAN_MSG_GCTRL_UPDATE_BATTLEPASS_EXP:
	{
		if (PacketSize >= sizeof(FRanWireBattlePassExpOrLevelMsg))
		{
			FRanWireBattlePassExpOrLevelMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			BattlePassState.Exp = static_cast<int32>(Msg.dwValue);
			BumpPhaseGStateVersion(TEXT("BattlePass"));
			OnBattlePassUpdated.Broadcast(0);
		}
		return true;
	}

	case RAN_MSG_GCTRL_UPDATE_BATTLEPASS_LEVEL:
	{
		if (PacketSize >= sizeof(FRanWireBattlePassExpOrLevelMsg))
		{
			FRanWireBattlePassExpOrLevelMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			BattlePassState.Level = static_cast<int32>(Msg.dwValue);
			BumpPhaseGStateVersion(TEXT("BattlePass"));
			OnBattlePassUpdated.Broadcast(0);
		}
		return true;
	}

	case RAN_MSG_GCTRL_REQ_BATTLEPASS_REWARD_DATA:
	{
		if (PacketSize >= sizeof(FRanWireBattlePassRewardDataMsg))
		{
			FRanWireBattlePassRewardDataMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			FRanBattlePassRewardState State;
			State.Level = static_cast<int32>(Msg.sRewardData.dwLevel);
			State.bNormalClaimed = (Msg.sRewardData.bNormalClaimed != 0);
			State.bPremiumClaimed = (Msg.sRewardData.bPremiumClaimed != 0);
			BattlePassState.Rewards.Add(State.Level, State);
			BumpPhaseGStateVersion(TEXT("BattlePass"));
			OnBattlePassUpdated.Broadcast(0);
		}
		return true;
	}

	case RAN_MSG_GCTRL_REQ_BATTLEPASS_REWARD_CLAIM_FB:
	{
		if (PacketSize >= sizeof(FRanWireBattlePassRewardClaimFB))
		{
			FRanWireBattlePassRewardClaimFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			BumpPhaseGStateVersion(TEXT("BattlePass"));
			OnBattlePassUpdated.Broadcast(Msg.emFB);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("BattlePassClaim"), Msg.emFB,
				FString::Printf(TEXT("%u_%u"), Msg.sItemID.wMainID, Msg.sItemID.wSubID));
		}
		return true;
	}

	case RAN_MSG_GCTRL_REQ_BATTLEPASS_PREMIUM_CARD_FB:
	{
		if (PacketSize >= sizeof(FRanWireBattlePassPremiumCardFB))
		{
			FRanWireBattlePassPremiumCardFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			if (Msg.bPremium != 0)
			{
				BattlePassState.bPremium = true;
			}
			BumpPhaseGStateVersion(TEXT("BattlePass"));
			OnBattlePassUpdated.Broadcast(Msg.emFB);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("BattlePassPremium"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_REQ_BATTLEPASS_LEVELUP_CARD_FB:
	{
		if (PacketSize >= sizeof(FRanWireBattlePassLevelUpCardFB))
		{
			FRanWireBattlePassLevelUpCardFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			BumpPhaseGStateVersion(TEXT("BattlePass"));
			OnBattlePassUpdated.Broadcast(Msg.emFB);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("BattlePassLevelUp"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 8. Daily Login (5728..5733)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_DAILYLOGIN_UPDATE:
	{
		if (PacketSize >= sizeof(FRanWireDailyLoginUpdateMsg))
		{
			FRanWireDailyLoginUpdateMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			DailyLoginState.StreakCounter = static_cast<int32>(Msg.dwStreak);
			PhaseGCurrencies.DayStreakCounter = DailyLoginState.StreakCounter;
			BumpPhaseGStateVersion(TEXT("DailyLogin"));
			OnDailyLoginUpdated.Broadcast(0);
		}
		return true;
	}

	case RAN_MSG_GCTRL_DAILYLOGIN_COMPLETE:
	{
		if (PacketSize >= sizeof(FRanWireDailyLoginCompleteMsg))
		{
			FRanWireDailyLoginCompleteMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			FRanDailyLoginDayState State;
			State.Day = static_cast<int32>(Msg.sData.dwDay);
			State.bRewardClaimed = (Msg.sData.bRewardClaimed != 0);
			State.DailyLoginUnixTime = Msg.sData.cDailyLoginTime;
			DailyLoginState.Days.Add(State.Day, State);
			BumpPhaseGStateVersion(TEXT("DailyLogin"));
			OnDailyLoginUpdated.Broadcast(1);
		}
		return true;
	}

	case RAN_MSG_GCTRL_DAILYLOGIN_COMPLETE_BRD:
	{
		return true;
	}

	case RAN_MSG_GCTRL_DAILYLOGIN_NOTIFY_CLIENT:
	{
		if (PacketSize >= sizeof(FRanWireDailyLoginNotifyMsg))
		{
			FRanWireDailyLoginNotifyMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			DailyLoginState.RemainSeconds = FMath::Max(0.0f, Msg.fRemain);
			BumpPhaseGStateVersion(TEXT("DailyLogin"));
			OnDailyLoginUpdated.Broadcast(0);
		}
		return true;
	}

	case RAN_MSG_GCTRL_REQ_DAILYLOGIN_REWARD_CLAIM_FB:
	{
		if (PacketSize >= sizeof(FRanWireDailyLoginClaimFB))
		{
			FRanWireDailyLoginClaimFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			BumpPhaseGStateVersion(TEXT("DailyLogin"));
			OnDailyLoginUpdated.Broadcast(Msg.emFB);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("DailyLoginClaim"), Msg.emFB,
				FString::Printf(TEXT("%u_%u"), Msg.sItemID.wMainID, Msg.sItemID.wSubID));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 9. Party Finder (4952..4957)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_PARTY_FINDER_SEARCH_FB:
	{
		if (PacketSize >= 12)
		{
			int32 EmFB = 0;
			FMemory::Memcpy(&EmFB, PacketData + 8, 4);
			if (EmFB == 0)
			{
				PartyFinderResults.Reset();
			}
			BumpPhaseGStateVersion(TEXT("PartyFinder"));
			OnPartyFinderUpdated.Broadcast(EmFB, PartyFinderResults);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PartyFinderSearch"), EmFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_PARTY_FINDER_RESULT_UPDATE:
	{
		if (PacketSize >= 10)
		{
			uint16 Num = 0;
			FMemory::Memcpy(&Num, PacketData + 8, 2);
			const int32 MaxCount = (PacketSize - 10) / sizeof(FRanWirePartyFinderResult);
			const int32 Count = FMath::Min<int32>(static_cast<int32>(Num), MaxCount);
			for (int32 i = 0; i < Count; ++i)
			{
				FRanWirePartyFinderResult Wire;
				FMemory::Memcpy(&Wire, PacketData + 10 + i * sizeof(Wire), sizeof(Wire));
				FRanPartyFinderEntry Entry;
				Entry.PartyID = static_cast<int32>(Wire.dwPartyID);
				Entry.PartyMembers = static_cast<int32>(Wire.dwPartyMembers);
				Entry.MoneyOption = static_cast<int32>(Wire.wPartyMoneyOption);
				Entry.ItemOption = static_cast<int32>(Wire.wPartyItemOption);
				Entry.LeaderCharID = static_cast<int32>(Wire.dwLeaderCharID);
				Entry.LeaderSchool = static_cast<int32>(Wire.wLeaderSchool);
				Entry.LeaderClass = static_cast<int32>(Wire.wLeaderClass);
				Entry.LeaderName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Wire.szLeaderName), 33);
				Entry.MapName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Wire.szMapName), 32);
				PartyFinderResults.Add(MoveTemp(Entry));
			}
			BumpPhaseGStateVersion(TEXT("PartyFinder"));
		}
		return true;
	}

	case RAN_MSG_GCTRL_PARTY_FINDER_RESULT_DONE:
	{
		BumpPhaseGStateVersion(TEXT("PartyFinder"));
		OnPartyFinderUpdated.Broadcast(0, PartyFinderResults);
		return true;
	}

	case RAN_MSG_GCTRL_PARTY_FINDER_JOIN_FB:
	{
		if (PacketSize >= 12)
		{
			int32 EmFB = 0;
			FMemory::Memcpy(&EmFB, PacketData + 8, 4);
			BumpPhaseGStateVersion(TEXT("PartyFinder"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PartyFinderJoin"), EmFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_PARTY_FINDER_QUESTION:
	{
		if (PacketSize >= sizeof(FRanWirePartyFinderQuestionMsg))
		{
			FRanWirePartyFinderQuestionMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			bHasPendingPartyFinderQuestion = true;
			PendingPartyFinderQuestion.PartyID = static_cast<int32>(Msg.sQuestion.dwPartyID);
			PendingPartyFinderQuestion.CharID = static_cast<int32>(Msg.sQuestion.dwCharID);
			PendingPartyFinderQuestion.School = static_cast<int32>(Msg.sQuestion.wSchool);
			PendingPartyFinderQuestion.CharClass = static_cast<int32>(Msg.sQuestion.wClass);
			PendingPartyFinderQuestion.Level = static_cast<int32>(Msg.sQuestion.wLevel);
			PendingPartyFinderQuestion.Name = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.sQuestion.szName), 33);
			BumpPhaseGStateVersion(TEXT("PartyFinder"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PartyFinderQuestion"), PendingPartyFinderQuestion.PartyID, PendingPartyFinderQuestion.Name);
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 10. Shop Item Search (4502)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_PMARKET_SEARCH_ITEM_RESULT:
	{
		if (PacketSize >= sizeof(FRanWirePMarketSearchResultMsg))
		{
			FRanWirePMarketSearchResultMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			ShopSearchTotalCount = static_cast<int32>(Msg.dwSearchNum);
			ShopSearchCurrentPage = static_cast<int32>(Msg.dwPageNum);
			ShopSearchResults.Reset();
			for (int32 i = 0; i < 10; ++i)
			{
				const FRanWireSearchItemResult& Wire = Msg.sSearchResult[i];
				if (Wire.nSearchItemID.wMainID == 0xFFFF && Wire.nSearchItemID.wSubID == 0xFFFF)
				{
					continue;
				}
				const FString ShopName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Wire.szShopName), 50);
				if (ShopName.IsEmpty() && Wire.llPRICE <= 0)
				{
					continue;
				}
				FRanShopSearchResultEntry Entry;
				Entry.ShopName = ShopName;
				Entry.ShopPos = FVector(Wire.vShopPos[0], Wire.vShopPos[1], Wire.vShopPos[2]);
				Entry.ItemMain = static_cast<int32>(Wire.nSearchItemID.wMainID);
				Entry.ItemSub = static_cast<int32>(Wire.nSearchItemID.wSubID);
				Entry.Price = Wire.llPRICE;
				ShopSearchResults.Add(MoveTemp(Entry));
			}
			BumpPhaseGStateVersion(TEXT("ShopSearch"));
			OnShopSearchUpdated.Broadcast(ShopSearchTotalCount, ShopSearchResults);
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 11. Gacha Promise Points (5727) (3587 handled via OnPhaseGRandomBoxOpened)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_UPDATE_CHA_PROMISE_POINTS:
	{
		if (PacketSize >= sizeof(FRanWireUpdatePromisePointsMsg))
		{
			FRanWireUpdatePromisePointsMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			PhaseGCurrencies.GachaPromisePoint = static_cast<int32>(Msg.dwVal);
			const FString Name = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szName), 33);
			BumpPhaseGStateVersion(TEXT("Gacha"));
			if (!Name.IsEmpty())
			{
				OnPhaseGFeedbackNotice.Broadcast(TEXT("GachaPromise"), PhaseGCurrencies.GachaPromisePoint, Name);
			}
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 12. Boss Viewer (5735)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_BOSS_DETAIL_FB:
	{
		if (PacketSize >= sizeof(FRanWireBossDetailFB))
		{
			FRanWireBossDetailFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			const int32 MobMain = static_cast<int32>(Msg.sMobID.wMainID);
			const int32 MobSub = static_cast<int32>(Msg.sMobID.wSubID);
			const bool bAlive = (Msg.bIsAlive != 0);
			const ERanBossViewStatus NewStatus = ComputeBossStatus(bAlive, Msg.fTimer);

			bool bMatched = false;
			for (TPair<int32, FRanBossDetailState>& Pair : BossDetailMap)
			{
				if (Pair.Value.MobMain == MobMain && Pair.Value.MobSub == MobSub)
				{
					Pair.Value.bIsAlive = bAlive;
					Pair.Value.TimerSeconds = Msg.fTimer;
					Pair.Value.Status = NewStatus;
					OnBossDetailUpdated.Broadcast(Pair.Value);
					bMatched = true;
				}
			}
			if (!bMatched)
			{
				const int32 SyntheticID = static_cast<int32>(MakeNativeKey(MobMain, MobSub));
				FRanBossDetailState& State = BossDetailMap.FindOrAdd(SyntheticID);
				State.GlobID = SyntheticID;
				State.MobMain = MobMain;
				State.MobSub = MobSub;
				State.bIsAlive = bAlive;
				State.TimerSeconds = Msg.fTimer;
				State.Status = NewStatus;
				OnBossDetailUpdated.Broadcast(State);
			}
			BumpPhaseGStateVersion(TEXT("BossViewer"));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 13. Platinum Buff (4240)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_PLATINUM_BUFF_FB:
	{
		if (PacketSize >= sizeof(FRanWirePlatBuffFB))
		{
			FRanWirePlatBuffFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			PlatBuffState.LastFeedback = Msg.emFB;
			PlatBuffState.IndexType = Msg.nIndex;
			PlatBuffState.DurationTier = static_cast<int32>(Msg.dwDuration);
			PlatBuffState.bUsing = (Msg.bPlatinumUsing != 0);
			PlatBuffState.ExpiryUnixTime = Msg.tPlatinumExpiryTime;
			PlatBuffState.Attack = static_cast<int32>(Msg.dwPlatinumAttack);
			PlatBuffState.Defense = static_cast<int32>(Msg.dwPlatinumDefense);
			PlatBuffState.Shooting = static_cast<int32>(Msg.dwPlatinumShooting);
			PlatBuffState.Melee = static_cast<int32>(Msg.dwPlatinumMelee);
			PlatBuffState.Energy = static_cast<int32>(Msg.dwPlatinumEnergy);
			PlatBuffState.Hitrate = static_cast<int32>(Msg.dwPlatinumHitrate);
			PlatBuffState.Avoidrate = static_cast<int32>(Msg.dwPlatinumAvoidrate);
			BumpPhaseGStateVersion(TEXT("PlatBuff"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PlatBuff"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 14. Game Item Shop LIVESHOP_* (5825, 5826, 5827, 5842)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_LIVESHOP_CATALOG:
	{
		if (PacketSize >= 36)
		{
			uint32 Request = 0, Result = 0, Topup = 0, Online = 0, Count = 0;
			int32 First = 0, Last = 0;
			FMemory::Memcpy(&Request, PacketData + 8, 4);
			FMemory::Memcpy(&Result, PacketData + 12, 4);
			FMemory::Memcpy(&First, PacketData + 16, 4);
			FMemory::Memcpy(&Last, PacketData + 20, 4);
			FMemory::Memcpy(&Topup, PacketData + 24, 4);
			FMemory::Memcpy(&Online, PacketData + 28, 4);
			FMemory::Memcpy(&Count, PacketData + 32, 4);

			LiveShopState.LastCatalogResult = static_cast<int32>(Result);
			LiveShopState.TopupBalance = static_cast<int32>(Topup);
			LiveShopState.OnlineBalance = static_cast<int32>(Online);
			PhaseGCurrencies.PPoints = LiveShopState.TopupBalance;
			PhaseGCurrencies.VPoints = LiveShopState.OnlineBalance;

			if (First != 0)
			{
				LiveShopState.Catalog.Reset();
			}

			const int32 MaxCount = (PacketSize - 36) / sizeof(FRanWireGameItemShopData);
			const int32 SafeCount = FMath::Min<int32>(static_cast<int32>(Count), MaxCount);
			for (int32 i = 0; i < SafeCount; ++i)
			{
				FRanWireGameItemShopData Wire;
				FMemory::Memcpy(&Wire, PacketData + 36 + i * sizeof(Wire), sizeof(Wire));
				FRanLiveShopProduct Prod;
				Prod.Index = static_cast<int32>(Wire.wIndex);
				Prod.ProductNum = static_cast<int32>(Wire.wProductNum);
				Prod.ItemMain = static_cast<int32>(Wire.sItemID.wMainID);
				Prod.ItemSub = static_cast<int32>(Wire.sItemID.wSubID);
				Prod.Category = static_cast<int32>(Wire.wCategory);
				Prod.Stock = static_cast<int32>(Wire.wStock);
				Prod.Price = static_cast<int32>(Wire.wPrice);
				Prod.ShopType = static_cast<int32>(Wire.wType);
				LiveShopState.Catalog.Add(Prod);
			}

			BumpPhaseGStateVersion(TEXT("LiveShop"));
			if (Last != 0 || Result != 0)
			{
				OnLiveShopUpdated.Broadcast(LiveShopState);
			}
		}
		return true;
	}

	case RAN_MSG_GCTRL_LIVESHOP_QUOTE_FB:
	{
		if (PacketSize >= sizeof(FRanWireLiveShopQuoteFB))
		{
			FRanWireLiveShopQuoteFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			LiveShopState.QuoteResult = static_cast<int32>(Msg.result);
			LiveShopState.bHasPendingQuote = (Msg.result == 0);
			LiveShopState.PendingOrderBytes.SetNumUninitialized(16);
			FMemory::Memcpy(LiveShopState.PendingOrderBytes.GetData(), Msg.order, 16);
			LiveShopState.PendingOrderHex = FormatOrderHex(Msg.order);
			LiveShopState.QuoteExpiresSeconds = static_cast<int32>(Msg.expiresSeconds);
			LiveShopState.QuoteTopupCost = static_cast<int32>(Msg.topupCost);
			LiveShopState.QuoteOnlineCost = static_cast<int32>(Msg.onlineCost);
			LiveShopState.TopupBalance = static_cast<int32>(Msg.topup);
			LiveShopState.OnlineBalance = static_cast<int32>(Msg.online);
			LiveShopState.QuoteUnits = static_cast<int32>(Msg.units);
			LiveShopState.bQuoteGift = (Msg.gift != 0);
			LiveShopState.QuoteRecipient = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.recipient), 33);
			BumpPhaseGStateVersion(TEXT("LiveShop"));
			OnLiveShopUpdated.Broadcast(LiveShopState);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("LiveShopQuote"), LiveShopState.QuoteResult, LiveShopState.PendingOrderHex);
		}
		return true;
	}

	case RAN_MSG_GCTRL_LIVESHOP_COMMIT_FB:
	{
		if (PacketSize >= sizeof(FRanWireLiveShopCommitFB))
		{
			FRanWireLiveShopCommitFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			LiveShopState.LastCommitResult = static_cast<int32>(Msg.result);
			LiveShopState.TopupBalance = static_cast<int32>(Msg.topup);
			LiveShopState.OnlineBalance = static_cast<int32>(Msg.online);
			PhaseGCurrencies.PPoints = LiveShopState.TopupBalance;
			PhaseGCurrencies.VPoints = LiveShopState.OnlineBalance;
			if (Msg.result == 0)
			{
				LiveShopState.bHasPendingQuote = false;
			}
			BumpPhaseGStateVersion(TEXT("LiveShop"));
			OnLiveShopUpdated.Broadcast(LiveShopState);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("LiveShopCommit"), LiveShopState.LastCommitResult, FormatOrderHex(Msg.order));
		}
		return true;
	}

	case RAN_MSG_GCTRL_LIVESHOP_RECEIPTS:
	{
		if (PacketSize >= 36)
		{
			uint32 Capabilities = 0, Offset = 0, Total = 0, Count = 0;
			FMemory::Memcpy(&Capabilities, PacketData + 20, 4);
			FMemory::Memcpy(&Offset, PacketData + 24, 4);
			FMemory::Memcpy(&Total, PacketData + 28, 4);
			FMemory::Memcpy(&Count, PacketData + 32, 4);
			LiveShopState.ReceiptsCapabilities = static_cast<int32>(Capabilities);
			LiveShopState.ReceiptsTotal = static_cast<int32>(Total);
			if (Offset == 0)
			{
				LiveShopState.Receipts.Reset();
			}
			const int32 MaxCount = (PacketSize - 36) / sizeof(FRanWireLiveShopReceipt);
			const int32 SafeCount = FMath::Min<int32>(static_cast<int32>(Count), MaxCount);
			for (int32 i = 0; i < SafeCount; ++i)
			{
				FRanWireLiveShopReceipt Wire;
				FMemory::Memcpy(&Wire, PacketData + 36 + i * sizeof(Wire), sizeof(Wire));
				FRanLiveShopReceiptEntry Entry;
				Entry.OrderBytes.SetNumUninitialized(16);
				FMemory::Memcpy(Entry.OrderBytes.GetData(), Wire.Order, 16);
				Entry.OrderHex = FormatOrderHex(Wire.Order);
				Entry.Units = static_cast<int32>(Wire.units);
				Entry.TopupCost = static_cast<int32>(Wire.topupCost);
				Entry.OnlineCost = static_cast<int32>(Wire.onlineCost);
				Entry.bGift = (Wire.gift != 0);
				Entry.Recipient = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Wire.recipient), 33);
				Entry.CommittedUTC = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Wire.committedUTC), 20);
				LiveShopState.Receipts.Add(MoveTemp(Entry));
			}
			BumpPhaseGStateVersion(TEXT("LiveShop"));
			OnLiveShopUpdated.Broadcast(LiveShopState);
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 15. Personal Lock (4937, 4939, 4941, 4943, 4945, 4947)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_PERSONAL_LOCK_REQUEST_FB:
	{
		if (PacketSize >= sizeof(FRanWirePersonalLockReqFB))
		{
			FRanWirePersonalLockReqFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			if (Msg.emLock >= 0 && Msg.emLock < 3)
			{
				OnPersonalLockUpdated.Broadcast(Msg.emLock, PersonalLockSlots[Msg.emLock].bLocked, Msg.emFB);
			}
			BumpPhaseGStateVersion(TEXT("PersonalLock"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PersonalLockReq"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_PERSONAL_LOCK_CREATE_PIN_FB:
	case RAN_MSG_GCTRL_PERSONAL_LOCK_CHANGE_PIN_FB:
	{
		if (PacketSize >= 16)
		{
			int32 SlotIdx = 0, EmFB = 0;
			FMemory::Memcpy(&SlotIdx, PacketData + 8, 4);
			FMemory::Memcpy(&EmFB, PacketData + 12, 4);
			if (SlotIdx >= 0 && SlotIdx < 3)
			{
				OnPersonalLockUpdated.Broadcast(SlotIdx, PersonalLockSlots[SlotIdx].bLocked, EmFB);
			}
			BumpPhaseGStateVersion(TEXT("PersonalLock"));
			OnPhaseGFeedbackNotice.Broadcast(
				(MsgType == RAN_MSG_GCTRL_PERSONAL_LOCK_CREATE_PIN_FB) ? TEXT("PersonalLockCreate") : TEXT("PersonalLockChange"),
				EmFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_PERSONAL_LOCK_INPUT_PIN_FB:
	{
		if (PacketSize >= sizeof(FRanWirePersonalLockInputPinFB))
		{
			FRanWirePersonalLockInputPinFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			if (Msg.emLock >= 0 && Msg.emLock < 3)
			{
				PersonalLockSlots[Msg.emLock].bLocked = (Msg.bLock != 0);
				OnPersonalLockUpdated.Broadcast(Msg.emLock, PersonalLockSlots[Msg.emLock].bLocked, Msg.emFB);
			}
			BumpPhaseGStateVersion(TEXT("PersonalLock"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PersonalLockInput"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_PERSONAL_LOCK_RESET_PIN_FB:
	{
		if (PacketSize >= sizeof(FRanWirePersonalLockResetPinFB))
		{
			FRanWirePersonalLockResetPinFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			for (int32 i = 0; i < 3; ++i)
			{
				PersonalLockSlots[i].bLocked = (Msg.bLock[i] != 0);
				OnPersonalLockUpdated.Broadcast(i, PersonalLockSlots[i].bLocked, Msg.emFB);
			}
			BumpPhaseGStateVersion(TEXT("PersonalLock"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PersonalLockReset"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_PERSONAL_LOCK_RECOVER_PIN_FB:
	{
		if (PacketSize >= sizeof(FRanWirePersonalLockRecoverPinFB))
		{
			FRanWirePersonalLockRecoverPinFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			FString AllPins;
			for (int32 i = 0; i < 3; ++i)
			{
				PersonalLockSlots[i].RecoveredPin = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.sPin[i].szPin), 5);
				OnPersonalLockUpdated.Broadcast(i, PersonalLockSlots[i].bLocked, Msg.emFB);
				AllPins += (i > 0 ? TEXT("|") : TEXT("")) + PersonalLockSlots[i].RecoveredPin;
			}
			BumpPhaseGStateVersion(TEXT("PersonalLock"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PersonalLockRecover"), Msg.emFB, AllPins);
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 16. Party BattleGrounds (PBG)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_PVP_PBG_A2FC_STATE_REGISTER:
	case RAN_MSG_GCTRL_PVP_PBG_A2FC_STATE_BATTLE:
	case RAN_MSG_GCTRL_PVP_PBG_A2FC_STATE_REWARD:
	{
		if (PacketSize >= 12)
		{
			float FTime = 0.0f;
			FMemory::Memcpy(&FTime, PacketData + 8, 4);
			PbgState.RemainSeconds = FMath::Max(0.0f, FTime);
			if (MsgType == RAN_MSG_GCTRL_PVP_PBG_A2FC_STATE_REGISTER) PbgState.State = ERanPvpEventState::Register;
			else if (MsgType == RAN_MSG_GCTRL_PVP_PBG_A2FC_STATE_BATTLE) PbgState.State = ERanPvpEventState::Battle;
			else PbgState.State = ERanPvpEventState::Reward;
			BumpPhaseGStateVersion(TEXT("PBG"));
			OnPbgUpdated.Broadcast(PbgState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_A2FC_STATE_ENDED:
	{
		PbgState.State = ERanPvpEventState::Ended;
		PbgState.RemainSeconds = 0.0f;
		PbgState.bRegistered = false;
		PbgState.bQueued = false;
		BumpPhaseGStateVersion(TEXT("PBG"));
		OnPbgUpdated.Broadcast(PbgState);
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_A2C_TOBATTLE_TIME:
	{
		if (PacketSize >= 10)
		{
			uint16 WTime = 0;
			FMemory::Memcpy(&WTime, PacketData + 8, 2);
			PbgState.ToBattleSeconds = static_cast<int32>(WTime);
			BumpPhaseGStateVersion(TEXT("PBG"));
			OnPbgUpdated.Broadcast(PbgState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_A2FC_NEXTSCHED:
	{
		if (PacketSize >= 8 + static_cast<int32>(sizeof(FRanWirePbgSchedNext)))
		{
			FRanWirePbgSchedNext Sched;
			FMemory::Memcpy(&Sched, PacketData + 8, sizeof(Sched));
			PbgState.NextStartDay = static_cast<int32>(Sched.sStartSched.wStartDay);
			PbgState.NextStartHour = static_cast<int32>(Sched.sStartSched.wStartHour);
			PbgState.NextStartMinute = static_cast<int32>(Sched.sStartSched.wStartMinute);
			BumpPhaseGStateVersion(TEXT("PBG"));
			OnPbgUpdated.Broadcast(PbgState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_A2C_BATTLEINFO_PC:
	{
		if (PacketSize >= sizeof(FRanWirePbgBattleInfoPC))
		{
			FRanWirePbgBattleInfoPC Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			PbgState.NextStartDay = static_cast<int32>(Msg.sScheduleNext.sStartSched.wStartDay);
			PbgState.NextStartHour = static_cast<int32>(Msg.sScheduleNext.sStartSched.wStartHour);
			PbgState.NextStartMinute = static_cast<int32>(Msg.sScheduleNext.sStartSched.wStartMinute);
			PbgState.State = static_cast<ERanPvpEventState>(FMath::Clamp(Msg.emState, 0, 3));
			PbgState.RemainSeconds = FMath::Max(0.0f, Msg.fRemain);
			PbgState.LevelReq = static_cast<int32>(Msg.wLevelReq);
			PbgState.ContriReq = static_cast<int32>(Msg.dwContriReq);
			PbgState.PlayerLimit = static_cast<int32>(Msg.wPlayerLimit);
			PbgState.BattleTime = static_cast<int32>(Msg.wBattleTime);
			PbgState.bRegistered = (Msg.bRegistered != 0);
			PbgState.bQueued = (Msg.bQueued != 0);
			PbgState.QueueNum = static_cast<int32>(Msg.wQueueNum);
			BumpPhaseGStateVersion(TEXT("PBG"));
			OnPbgUpdated.Broadcast(PbgState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_A2C_REGISTER_FB:
	{
		if (PacketSize >= sizeof(FRanWirePbgRegisterFB))
		{
			FRanWirePbgRegisterFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			PbgState.QueueNum = static_cast<int32>(Msg.wQueueNum);
			if (Msg.emFB == 9) { PbgState.bRegistered = true; PbgState.bQueued = false; }
			else if (Msg.emFB == 8) { PbgState.bQueued = true; PbgState.bRegistered = false; }
			else if (Msg.emFB == 10) { PbgState.bRegistered = false; PbgState.bQueued = false; }
			BumpPhaseGStateVersion(TEXT("PBG"));
			OnPbgUpdated.Broadcast(PbgState);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PbgRegister"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_A2C_REJOIN_FB:
	{
		if (PacketSize >= 12)
		{
			int32 EmFB = 0;
			FMemory::Memcpy(&EmFB, PacketData + 8, 4);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("PbgRejoin"), EmFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_A2C_QUEUE_MOVED:
	{
		PbgState.bQueued = false;
		PbgState.bRegistered = true;
		BumpPhaseGStateVersion(TEXT("PBG"));
		OnPbgUpdated.Broadcast(PbgState);
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_A2C_QUEUE_UPDATE:
	{
		if (PacketSize >= 10)
		{
			uint16 Q = 0;
			FMemory::Memcpy(&Q, PacketData + 8, 2);
			PbgState.QueueNum = static_cast<int32>(Q);
			BumpPhaseGStateVersion(TEXT("PBG"));
			OnPbgUpdated.Broadcast(PbgState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_F2C_PLAYER_SCORE_UPDATE:
	{
		if (PacketSize >= 8 + static_cast<int32>(sizeof(FRanWirePbgPlayerData)))
		{
			FRanWirePbgPlayerData Wire;
			FMemory::Memcpy(&Wire, PacketData + 8, sizeof(Wire));
			ConvertWirePbgPlayer(Wire, PbgState.MyScore);
			BumpPhaseGStateVersion(TEXT("PBG"));
			OnPbgUpdated.Broadcast(PbgState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_F2AC_REVIVE_REQ_FB:
	{
		BumpPhaseGStateVersion(TEXT("PBG"));
		OnPbgUpdated.Broadcast(PbgState);
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_F2C_RANKING_UPDATE:
	{
		if (PacketSize >= 10)
		{
			uint16 RankNum = 0;
			FMemory::Memcpy(&RankNum, PacketData + 8, 2);
			const int32 MaxCount = (PacketSize - 10) / sizeof(FRanWirePbgPlayerData);
			const int32 Count = FMath::Min<int32>(static_cast<int32>(RankNum), MaxCount);
			PbgState.Rankings.Reset();
			for (int32 i = 0; i < Count; ++i)
			{
				FRanWirePbgPlayerData Wire;
				FMemory::Memcpy(&Wire, PacketData + 10 + i * sizeof(Wire), sizeof(Wire));
				FRanPbgPlayerScoreEntry Entry;
				ConvertWirePbgPlayer(Wire, Entry);
				PbgState.Rankings.Add(MoveTemp(Entry));
			}
			BumpPhaseGStateVersion(TEXT("PBG"));
			OnPbgUpdated.Broadcast(PbgState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_F2C_RANKING_END:
	{
		BumpPhaseGStateVersion(TEXT("PBG"));
		OnPbgUpdated.Broadcast(PbgState);
		return true;
	}

	case RAN_MSG_GCTRL_PVP_PBG_A2C_RANKINFO_PC:
	{
		if (PacketSize >= 8 + 10 * static_cast<int32>(sizeof(FRanWirePbgPlayerData)))
		{
			PbgState.TopRankings.Reset();
			for (int32 i = 0; i < 10; ++i)
			{
				FRanWirePbgPlayerData Wire;
				FMemory::Memcpy(&Wire, PacketData + 8 + i * sizeof(Wire), sizeof(Wire));
				if (Wire.dwInfoCharID == 0xFFFFFFFF)
				{
					continue;
				}
				FRanPbgPlayerScoreEntry Entry;
				ConvertWirePbgPlayer(Wire, Entry);
				PbgState.TopRankings.Add(MoveTemp(Entry));
			}
			BumpPhaseGStateVersion(TEXT("PBG"));
			OnPbgUpdated.Broadcast(PbgState);
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 17. PVP War of Emperium (WoE)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_WOE_A2FC_STATE_REGISTER:
	case RAN_MSG_GCTRL_WOE_A2FC_STATE_BATTLE:
	case RAN_MSG_GCTRL_WOE_A2FC_STATE_REWARD:
	{
		if (PacketSize >= 12)
		{
			float FTime = 0.0f;
			FMemory::Memcpy(&FTime, PacketData + 8, 4);
			WoeState.RemainSeconds = FMath::Max(0.0f, FTime);
			if (MsgType == RAN_MSG_GCTRL_WOE_A2FC_STATE_REGISTER) WoeState.State = ERanPvpEventState::Register;
			else if (MsgType == RAN_MSG_GCTRL_WOE_A2FC_STATE_BATTLE) WoeState.State = ERanPvpEventState::Battle;
			else WoeState.State = ERanPvpEventState::Reward;
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_A2FC_STATE_ENDED:
	{
		WoeState.State = ERanPvpEventState::Ended;
		WoeState.RemainSeconds = 0.0f;
		WoeState.bRegistered = false;
		BumpPhaseGStateVersion(TEXT("WoE"));
		OnWoeUpdated.Broadcast(WoeState);
		return true;
	}

	case RAN_MSG_GCTRL_WOE_A2C_TOBATTLE_TIME:
	{
		if (PacketSize >= 10)
		{
			uint16 WTime = 0;
			FMemory::Memcpy(&WTime, PacketData + 8, 2);
			WoeState.ToBattleSeconds = static_cast<int32>(WTime);
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_A2FC_NEXTSCHED:
	{
		if (PacketSize >= 8 + static_cast<int32>(sizeof(FRanWireWoeSchedNext)))
		{
			FRanWireWoeSchedNext Sched;
			FMemory::Memcpy(&Sched, PacketData + 8, sizeof(Sched));
			WoeState.NextStartDay = static_cast<int32>(Sched.sStartSched.wStartDay);
			WoeState.NextStartHour = static_cast<int32>(Sched.sStartSched.wStartHour);
			WoeState.NextStartMinute = static_cast<int32>(Sched.sStartSched.wStartMinute);
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_A2C_BATTLEINFO_PC:
	{
		if (PacketSize >= sizeof(FRanWireWoeBattleInfoPC))
		{
			FRanWireWoeBattleInfoPC Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			WoeState.NextStartDay = static_cast<int32>(Msg.sScheduleNext.sStartSched.wStartDay);
			WoeState.NextStartHour = static_cast<int32>(Msg.sScheduleNext.sStartSched.wStartHour);
			WoeState.NextStartMinute = static_cast<int32>(Msg.sScheduleNext.sStartSched.wStartMinute);
			WoeState.State = static_cast<ERanPvpEventState>(FMath::Clamp(Msg.emState, 0, 3));
			WoeState.RemainSeconds = FMath::Max(0.0f, Msg.fRemain);
			WoeState.LevelReq = static_cast<int32>(Msg.wLevelReq);
			WoeState.PlayerLimit = static_cast<int32>(Msg.wPlayerLimit);
			WoeState.bRegistered = (Msg.bRegistered != 0);
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_A2C_REGISTER_FB:
	{
		if (PacketSize >= 12)
		{
			int32 EmFB = 0;
			FMemory::Memcpy(&EmFB, PacketData + 8, 4);
			if (EmFB == 6) WoeState.bRegistered = true;
			else if (EmFB == 7) WoeState.bRegistered = false;
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("WoeRegister"), EmFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_A2C_REJOIN_FB:
	{
		if (PacketSize >= 12)
		{
			int32 EmFB = 0;
			FMemory::Memcpy(&EmFB, PacketData + 8, 4);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("WoeRejoin"), EmFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_F2C_TOWER_CAPTURE:
	{
		if (PacketSize >= sizeof(FRanWireWoeTowerCaptureF2C))
		{
			FRanWireWoeTowerCaptureF2C Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			WoeState.TowerHolderClubID = static_cast<int32>(Msg.dwClubID);
			WoeState.TowerHolderMarkVer = static_cast<int32>(Msg.dwMarkVer);
			WoeState.TowerClubName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szName), 11);
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("WoeTowerCapture"), Msg.nCapturedFB, WoeState.TowerClubName);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_A2C_TOWER_INFO:
	{
		if (PacketSize >= sizeof(FRanWireWoeTowerOwnerInfo))
		{
			FRanWireWoeTowerOwnerInfo Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			WoeState.TowerHolderClubID = static_cast<int32>(Msg.dwCurHolder);
			WoeState.TowerHolderMarkVer = static_cast<int32>(Msg.dwCurMarkVer);
			WoeState.TowerClubName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szName), 11);
			WoeState.TowerLeaderName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szLeader), 11);
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_A2C_TOWER_WINNER:
	{
		if (PacketSize >= sizeof(FRanWireWoeTowerWinnerA2C))
		{
			FRanWireWoeTowerWinnerA2C Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			WoeState.TowerClubName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szNameCur), 11);
			WoeState.LastWinnerClubName = WoeState.TowerClubName;
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_F2C_TOWER_WINNER:
	{
		if (PacketSize >= sizeof(FRanWireWoeTowerWinnerF2C))
		{
			FRanWireWoeTowerWinnerF2C Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			WoeState.TowerHolderClubID = static_cast<int32>(Msg.dwClubID);
			WoeState.TowerHolderMarkVer = static_cast<int32>(Msg.dwMarkVer);
			WoeState.TowerClubName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szNameCur), 11);
			WoeState.LastWinnerClubName = WoeState.TowerClubName;
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_A2C_RANKINFO_PC:
	{
		if (PacketSize >= sizeof(FRanWireWoeRankInfoPC))
		{
			FRanWireWoeRankInfoPC Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			WoeState.TowerHolderClubID = static_cast<int32>(Msg.dwClubID);
			WoeState.TowerHolderMarkVer = static_cast<int32>(Msg.dwEmperiumMarkVer);
			WoeState.TowerClubName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szName), 11);
			WoeState.TowerLeaderName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szLeader), 11);
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_WOE_RANKING_CLT:
	{
		if (PacketSize >= sizeof(FRanWireWoeRankingClt))
		{
			FRanWireWoeRankingClt Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			FRanWoeGuildRankEntry Entry;
			Entry.Index = Msg.nIndex;
			Entry.ClubID = static_cast<int32>(Msg.wClubID);
			Entry.Kills = static_cast<int32>(Msg.wClubKiller);
			Entry.Deaths = static_cast<int32>(Msg.wClubKilled);
			Entry.ClubName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szName), 11);
			if (Msg.nIndex >= 0 && Msg.nIndex < 10)
			{
				if (WoeState.LiveKillFeed.Num() <= Msg.nIndex)
				{
					WoeState.LiveKillFeed.SetNum(Msg.nIndex + 1);
				}
				WoeState.LiveKillFeed[Msg.nIndex] = Entry;
			}
			else
			{
				WoeState.LiveKillFeed.Add(Entry);
			}
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_GUILD_POINT_UPDATE:
	{
		return true;
	}

	case RAN_MSG_GCTRL_WOE_GUILD_MYRANK_UPDATE:
	{
		if (PacketSize >= 8 + static_cast<int32>(sizeof(FRanWireWoeGuildRankEx)))
		{
			FRanWireWoeGuildRankEx Wire;
			FMemory::Memcpy(&Wire, PacketData + 8, sizeof(Wire));
			WoeState.MyGuildRank.ClubID = static_cast<int32>(Wire.dwClubID);
			WoeState.MyGuildRank.ClubRanking = static_cast<int32>(Wire.wClubRanking);
			WoeState.MyGuildRank.Kills = static_cast<int32>(Wire.wKillNum);
			WoeState.MyGuildRank.Deaths = static_cast<int32>(Wire.wDeathNum);
			WoeState.MyGuildRank.MarkVer = static_cast<int32>(Wire.dwMarkVer);
			WoeState.MyGuildRank.ClubName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Wire.szClubName), 11);
			WoeState.MyGuildRank.LeaderName = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Wire.szLeaderName), 34);
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_GUILD_RANKING_UPDATE:
	{
		if (PacketSize >= 10)
		{
			uint16 RankNum = 0;
			FMemory::Memcpy(&RankNum, PacketData + 8, 2);
			const int32 MaxCount = (PacketSize - 10) / sizeof(FRanWireWoeGuildRank);
			const int32 Count = FMath::Min<int32>(static_cast<int32>(RankNum), MaxCount);
			WoeState.GuildRankings.Reset();
			for (int32 i = 0; i < Count; ++i)
			{
				FRanWireWoeGuildRank Wire;
				FMemory::Memcpy(&Wire, PacketData + 10 + i * sizeof(Wire), sizeof(Wire));
				FRanWoeGuildRankEntry Entry;
				ConvertWireWoeGuildRank(Wire, Entry);
				WoeState.GuildRankings.Add(MoveTemp(Entry));
			}
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_PLAYER_MYRANK_UPDATE:
	{
		if (PacketSize >= 8 + static_cast<int32>(sizeof(FRanWireWoePlayerRankEx)))
		{
			FRanWireWoePlayerRankEx Wire;
			FMemory::Memcpy(&Wire, PacketData + 8, sizeof(Wire));
			WoeState.MyPlayerRank.Ranking = static_cast<int32>(Wire.wRanking);
			WoeState.MyPlayerRank.Kills = static_cast<int32>(Wire.wKillNum);
			WoeState.MyPlayerRank.Deaths = static_cast<int32>(Wire.wDeathNum);
			WoeState.MyPlayerRank.School = static_cast<int32>(Wire.wSchool);
			WoeState.MyPlayerRank.CharClass = static_cast<int32>(Wire.wClass);
			WoeState.MyPlayerRank.HitCount = static_cast<int32>(Wire.dwHitCount);
			WoeState.MyPlayerRank.Name = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Wire.szName), 21);
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_PLAYER_RANKING_UPDATE:
	{
		if (PacketSize >= 10)
		{
			uint16 RankNum = 0;
			FMemory::Memcpy(&RankNum, PacketData + 8, 2);
			const int32 MaxCount = (PacketSize - 10) / sizeof(FRanWireWoePlayerRank);
			const int32 Count = FMath::Min<int32>(static_cast<int32>(RankNum), MaxCount);
			WoeState.PlayerRankings.Reset();
			for (int32 i = 0; i < Count; ++i)
			{
				FRanWireWoePlayerRank Wire;
				FMemory::Memcpy(&Wire, PacketData + 10 + i * sizeof(Wire), sizeof(Wire));
				FRanWoePlayerRankEntry Entry;
				ConvertWireWoePlayerRank(Wire, Entry);
				WoeState.PlayerRankings.Add(MoveTemp(Entry));
			}
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_RESU_MYRANK_UPDATE:
	{
		if (PacketSize >= 8 + static_cast<int32>(sizeof(FRanWireWoeResuRankEx)))
		{
			FRanWireWoeResuRankEx Wire;
			FMemory::Memcpy(&Wire, PacketData + 8, sizeof(Wire));
			WoeState.MyResuRank.Ranking = static_cast<int32>(Wire.wRanking);
			WoeState.MyResuRank.ResuNum = static_cast<int32>(Wire.wResuNum);
			WoeState.MyResuRank.CharClass = static_cast<int32>(Wire.wClass);
			WoeState.MyResuRank.School = static_cast<int32>(Wire.wSchool);
			WoeState.MyResuRank.Name = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Wire.szName), 21);
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_RESU_RANKING_UPDATE:
	{
		if (PacketSize >= 10)
		{
			uint16 RankNum = 0;
			FMemory::Memcpy(&RankNum, PacketData + 8, 2);
			const int32 MaxCount = (PacketSize - 10) / sizeof(FRanWireWoeRankResu);
			const int32 Count = FMath::Min<int32>(static_cast<int32>(RankNum), MaxCount);
			WoeState.ResuRankings.Reset();
			for (int32 i = 0; i < Count; ++i)
			{
				FRanWireWoeRankResu Wire;
				FMemory::Memcpy(&Wire, PacketData + 10 + i * sizeof(Wire), sizeof(Wire));
				FRanWoeResuRankEntry Entry;
				ConvertWireWoeResuRank(Wire, Entry);
				WoeState.ResuRankings.Add(MoveTemp(Entry));
			}
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	case RAN_MSG_WOE_F2C_DECLARE_WINNER:
	case RAN_MSG_WOE_A2C_DECLARE_WINNER:
	{
		if (PacketSize >= 19)
		{
			WoeState.LastWinnerClubName = PhaseGDecodeBytes(PacketData + 8, 11);
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("WoeWinner"), 1, WoeState.LastWinnerClubName);
		}
		return true;
	}

	case RAN_MSG_GCTRL_WOE_A2C_CLUB_SCORE_SUMMARY:
	{
		if (PacketSize >= 86)
		{
			uint32 WinnerClubID = 0, WinnerMarkVer = 0;
			FMemory::Memcpy(&WinnerClubID, PacketData + 8, 4);
			FMemory::Memcpy(&WinnerMarkVer, PacketData + 12, 4);
			WoeState.LastWinnerClubName = PhaseGDecodeBytes(PacketData + 16, 33);
			BumpPhaseGStateVersion(TEXT("WoE"));
			OnWoeUpdated.Broadcast(WoeState);
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 18. AutoPilot & AutoPotion (5817, 5833, 5382, 5387, 5389)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_AUTOBOT_STATE:
	{
		if (PacketSize >= sizeof(FRanWireAutoBotStateMsg))
		{
			FRanWireAutoBotStateMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			AutoPilotState.ResultCode = static_cast<int32>(Msg.result);
			AutoPilotState.Reason = static_cast<int32>(Msg.result);
			AutoPilotState.bActive = (Msg.active != 0);
			AutoPilotState.RemainingSeconds = static_cast<int32>(Msg.remainingSeconds);
			AutoPilotState.BangkokDay = static_cast<int32>(Msg.bangkokDay);
			AutoPilotState.Config.Version = Msg.config.version;
			AutoPilotState.Config.HuntRadius = Msg.config.huntRadius;
			AutoPilotState.Config.bFollowLeader = (Msg.config.followLeader != 0);
			AutoPilotState.Config.bAutoReskill = (Msg.config.autoReskill != 0);
			AutoPilotState.Config.AttackSkillKeys.Reset();
			for (int32 i = 0; i < 40; ++i)
			{
				const uint16 M = Msg.config.attackSkills[i].wMainID;
				const uint16 S = Msg.config.attackSkills[i].wSubID;
				if (M != 0xFFFF && S != 0xFFFF)
				{
					AutoPilotState.Config.AttackSkillKeys.Add(static_cast<int32>(MakeNativeKey(M, S)));
				}
			}
			AutoPilotState.Config.SupportSkillKeys.Reset();
			for (int32 i = 0; i < 40; ++i)
			{
				const uint16 M = Msg.config.supportSkills[i].wMainID;
				const uint16 S = Msg.config.supportSkills[i].wSubID;
				if (M != 0xFFFF && S != 0xFFFF)
				{
					AutoPilotState.Config.SupportSkillKeys.Add(static_cast<int32>(MakeNativeKey(M, S)));
				}
			}
			AutoPilotState.Config.PetFoodX = static_cast<int32>(Msg.config.petFoodX);
			AutoPilotState.Config.PetFoodY = static_cast<int32>(Msg.config.petFoodY);
			AutoPilotState.Config.BuffCardX = static_cast<int32>(Msg.config.buffCardX);
			AutoPilotState.Config.BuffCardY = static_cast<int32>(Msg.config.buffCardY);
			AutoPilotState.Config.PetFoodMain = static_cast<int32>(Msg.config.petFoodID.wMainID);
			AutoPilotState.Config.PetFoodSub = static_cast<int32>(Msg.config.petFoodID.wSubID);
			AutoPilotState.Config.BuffCardMain = static_cast<int32>(Msg.config.buffCardID.wMainID);
			AutoPilotState.Config.BuffCardSub = static_cast<int32>(Msg.config.buffCardID.wSubID);
			AutoPilotState.Config.PetFoodInstance = Msg.config.petFoodInstance;
			AutoPilotState.Config.BuffCardInstance = Msg.config.buffCardInstance;
			BumpPhaseGStateVersion(TEXT("AutoPilot"));
			OnAutoPilotStateUpdated.Broadcast(AutoPilotState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_AUTOBOT_MARKER:
	{
		if (PacketSize >= sizeof(FRanWireAutoBotMarkerMsg))
		{
			FRanWireAutoBotMarkerMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			AutoPilotState.MarkerVersion = static_cast<int32>(Msg.version);
			AutoPilotState.MarkerActorID = static_cast<int32>(Msg.actor);
			AutoPilotState.MarkerCharID = static_cast<int32>(Msg.character);
			AutoPilotState.MarkerMapID = static_cast<int32>(Msg.map);
			AutoPilotState.MarkerMapMain = static_cast<int32>(Msg.map & 0xFFFF);
			AutoPilotState.MarkerMapSub = static_cast<int32>((Msg.map >> 16) & 0xFFFF);
			AutoPilotState.bHasMarker = (Msg.active != 0);
			BumpPhaseGStateVersion(TEXT("AutoPilot"));
			OnAutoPilotStateUpdated.Broadcast(AutoPilotState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_REQ_AUTO_PILOT_SET_FB:
	{
		if (PacketSize >= sizeof(FRanWireLegacyAutoPilotSetFB))
		{
			FRanWireLegacyAutoPilotSetFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			AutoPilotState.bActive = (Msg.bActive != 0);
			AutoPilotState.ResultCode = Msg.emFB;
			AutoPilotState.Config.HuntRadius = Msg.fRange;
			BumpPhaseGStateVersion(TEXT("AutoPilot"));
			OnAutoPilotStateUpdated.Broadcast(AutoPilotState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_REQ_AUTO_PILOT_RESET_FB:
	{
		if (PacketSize >= 12)
		{
			int32 bActive = 0;
			FMemory::Memcpy(&bActive, PacketData + 8, 4);
			AutoPilotState.bActive = (bActive != 0);
			BumpPhaseGStateVersion(TEXT("AutoPilot"));
			OnAutoPilotStateUpdated.Broadcast(AutoPilotState);
		}
		return true;
	}

	case RAN_MSG_GCTRL_REQ_AUTO_POTION_FB:
	{
		if (PacketSize >= sizeof(FRanWireAutoPotionFB))
		{
			FRanWireAutoPotionFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			AutoPotionState.LastFeedback = Msg.emFB;
			AutoPotionState.HPThreshold = Msg.fHP;
			AutoPotionState.MPThreshold = Msg.fMP;
			AutoPotionState.SPThreshold = Msg.fSP;
			AutoPotionState.bActive = (Msg.bActive != 0);
			BumpPhaseGStateVersion(TEXT("AutoPotion"));
			OnAutoPotionUpdated.Broadcast(AutoPotionState);
			OnPhaseGFeedbackNotice.Broadcast(TEXT("AutoPotion"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 19. Nurse Self-Buff FB (5811, 5813, 5815)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_REQ_SELFBUFF_BA_ONLY_FB:
	case RAN_MSG_GCTRL_REQ_SELFBUFF_FULL_FB:
	case RAN_MSG_GCTRL_REQ_SELFBUFF_FULL_NO_BA_FB:
	{
		if (PacketSize >= sizeof(FRanWireSelfBuffFB))
		{
			FRanWireSelfBuffFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("SelfBuff"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 20. PK Combo & Enchant Notice (5071, 5372, 5374)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_UPDATE_PK_COMBO:
	{
		if (PacketSize >= sizeof(FRanWireUpdatePKComboMsg))
		{
			FRanWireUpdatePKComboMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			if (Msg.emPKComboCount >= 0 && Msg.emPKComboCount < 8)
			{
				PKComboTierCounts[Msg.emPKComboCount] = static_cast<int32>(Msg.dwPKComboCount);
			}
			BumpPhaseGStateVersion(TEXT("PKCombo"));
			OnPKComboNotice.Broadcast(Msg.emPKCombo, Msg.emPKComboCount, static_cast<int32>(Msg.dwPKComboCount));
		}
		return true;
	}

	case RAN_MSG_ENCHANT_NOTIFY_CLIENT:
	{
		if (PacketSize >= 8 + 33 + 80)
		{
			const FString Name = PhaseGDecodeBytes(PacketData + 8, 33);
			uint16 ItemMain = 0xFFFF, ItemSub = 0xFFFF;
			FMemory::Memcpy(&ItemMain, PacketData + 41 + 0, 2);
			FMemory::Memcpy(&ItemSub, PacketData + 41 + 2, 2);
			const int32 DamageGrade = static_cast<int32>(PacketData[41 + 37]);
			const int32 DefenseGrade = static_cast<int32>(PacketData[41 + 38]);
			const int32 Grade = FMath::Max(DamageGrade, DefenseGrade);
			OnEnchantNotice.Broadcast(Name, static_cast<int32>(ItemMain), static_cast<int32>(ItemSub), Grade);
		}
		return true;
	}

	case RAN_MSG_COMBO_WHORE_NOTIFY_CLIENT:
	{
		if (PacketSize >= sizeof(FRanWireComboWhoreNotifyMsg))
		{
			FRanWireComboWhoreNotifyMsg Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			const FString Name = PhaseGDecodeBytes(reinterpret_cast<const uint8*>(Msg.szName), 33);
			OnComboWhoreNotice.Broadcast(Name);
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 21. Active Buff Sync (SKILLHOLD_*) (3416, 3420, 3421) + Inven Sort (4854, 4855)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_SKILLHOLD_BRD:
	{
		if (PacketSize >= sizeof(FRanWireSkillHoldBrd))
		{
			FRanWireSkillHoldBrd Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			UpdateSkillHoldBuffSlots(
				static_cast<int32>(Msg.broad.emCrow),
				static_cast<int32>(Msg.broad.dwID),
				static_cast<int32>(Msg.wSELSLOT),
				static_cast<int32>(Msg.skill_id.wMainID),
				static_cast<int32>(Msg.skill_id.wSubID),
				static_cast<int32>(Msg.wLEVEL),
				0.0f);
		}
		return true;
	}

	case RAN_MSG_GCTRL_SKILLHOLD_RS_BRD:
	{
		if (PacketSize >= sizeof(FRanWireSkillHoldRsBrd))
		{
			FRanWireSkillHoldRsBrd Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			ResetSkillHoldBuffSlots(
				static_cast<int32>(Msg.broad.emCrow),
				static_cast<int32>(Msg.broad.dwID),
				Msg.bRESET);
		}
		return true;
	}

	case RAN_MSG_GCTRL_SKILLHOLDEX_BRD:
	{
		if (PacketSize >= sizeof(FRanWireSkillHoldExBrd))
		{
			FRanWireSkillHoldExBrd Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			int32 SkinOverride = -1;
			for (int32 i = 0; i < 5; ++i)
			{
				if (Msg.sSKILLEF.sSpecs[i].emSPEC == 49) // EMSPECA_TRANSFORM
				{
					SkinOverride = static_cast<int32>(FMath::RoundToInt(Msg.sSKILLEF.sSpecs[i].fSPEC_VAR1));
					break;
				}
			}
			const int32 SkillMain = static_cast<int32>(Msg.sSKILLEF.sNATIVEID.wMainID);
			const int32 SkillSub = static_cast<int32>(Msg.sSKILLEF.sNATIVEID.wSubID);
			UpdateSkillHoldBuffSlots(
				static_cast<int32>(Msg.broad.emCrow),
				static_cast<int32>(Msg.broad.dwID),
				static_cast<int32>(Msg.wSLOT),
				SkillMain,
				SkillSub,
				static_cast<int32>(Msg.sSKILLEF.wLEVEL),
				Msg.sSKILLEF.fAGE);
			if (SkinOverride >= 0 && Msg.broad.emCrow == 0 && Msg.wSLOT < 28)
			{
				const bool bIsLocal = (Msg.broad.dwID == LocalGaeaID);
				TArray<FRanActiveSkillFactSlot>* SlotsPtr = bIsLocal ? &LocalActiveBuffSlots : RemoteActiveBuffSlots.Find(static_cast<int32>(Msg.broad.dwID));
				if (SlotsPtr && SlotsPtr->IsValidIndex(Msg.wSLOT))
				{
					(*SlotsPtr)[Msg.wSLOT].TransformSkinID = SkinOverride;
					if (bIsLocal && LocalActiveTransformSkinID != SkinOverride)
					{
						LocalActiveTransformSkinID = SkinOverride;
						OnTransformSkinChanged.Broadcast(static_cast<int32>(Msg.broad.dwID), true, SkinOverride);
					}
					else if (!bIsLocal)
					{
						const int32* Prev = RemoteActiveTransformSkinIDs.Find(static_cast<int32>(Msg.broad.dwID));
						if (!Prev || *Prev != SkinOverride)
						{
							RemoteActiveTransformSkinIDs.Add(static_cast<int32>(Msg.broad.dwID), SkinOverride);
							OnTransformSkinChanged.Broadcast(static_cast<int32>(Msg.broad.dwID), false, SkinOverride);
						}
					}
				}
			}
		}
		return true;
	}

	case RAN_MSG_GCTRL_INVEN_ITEM_SORT_FB:
	{
		if (PacketSize >= sizeof(FRanWireInvenSortFB))
		{
			FRanWireInvenSortFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			BumpPhaseGStateVersion(TEXT("InvenSort"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("InvenSort"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	case RAN_MSG_GCTRL_INVEN_ITEM_SORT_UPDATE:
	{
		if (PacketSize >= 16)
		{
			int32 bClear = 0;
			uint32 Num = 0;
			FMemory::Memcpy(&bClear, PacketData + 8, 4);
			FMemory::Memcpy(&Num, PacketData + 12, 4);
			if (bClear != 0)
			{
				CachedInventory.Reset();
			}
			// SINVENITEM = wPosX(2)+wPosY(2)+4B pad/reserved + SITEMCUSTOM(80B) = 88B in Juver2010
			const int32 ItemStride = 88;
			const int32 MaxCount = (PacketSize - 16) / ItemStride;
			const int32 Count = FMath::Min<int32>(static_cast<int32>(Num), MaxCount);
			for (int32 i = 0; i < Count; ++i)
			{
				const uint8* ItemBytes = PacketData + 16 + i * ItemStride;
				uint16 PX = 0, PY = 0;
				FMemory::Memcpy(&PX, ItemBytes + 0, 2);
				FMemory::Memcpy(&PY, ItemBytes + 2, 2);
				const uint8* Custom80 = ItemBytes + 8;
				uint16 MID = 0xFFFF, SID = 0xFFFF, DisM = 0xFFFF, DisS = 0xFFFF, TurnNum = 1, Color1 = 32767, Color2 = 32767, SetID = 0;
				FMemory::Memcpy(&MID, Custom80 + 0, 2);
				FMemory::Memcpy(&SID, Custom80 + 2, 2);
				FMemory::Memcpy(&DisM, Custom80 + 4, 2);
				FMemory::Memcpy(&DisS, Custom80 + 6, 2);
				FMemory::Memcpy(&TurnNum, Custom80 + 32, 2);
				FMemory::Memcpy(&Color1, Custom80 + 66, 2);
				FMemory::Memcpy(&Color2, Custom80 + 68, 2);
				FMemory::Memcpy(&SetID, Custom80 + 72, 2);
				if (MID == 0xFFFF && SID == 0xFFFF)
				{
					continue;
				}
				FRanInvenItemInfo Info;
				Info.PosX = static_cast<int32>(PX);
				Info.PosY = static_cast<int32>(PY);
				Info.MainID = static_cast<int32>(MID);
				Info.SubID = static_cast<int32>(SID);
				Info.DisguiseMainID = (DisM != 0xFFFF && DisS != 0xFFFF) ? static_cast<int32>(DisM) : -1;
				Info.DisguiseSubID = (DisM != 0xFFFF && DisS != 0xFFFF) ? static_cast<int32>(DisS) : -1;
				Info.TurnNum = FMath::Max<int32>(1, static_cast<int32>(TurnNum));
				Info.cDAMAGE = static_cast<int32>(Custom80[37]);
				Info.cDEFENSE = static_cast<int32>(Custom80[38]);
				Info.cRESIST_FIRE = static_cast<int32>(Custom80[39]);
				Info.cRESIST_ICE = static_cast<int32>(Custom80[40]);
				Info.cRESIST_ELEC = static_cast<int32>(Custom80[41]);
				Info.cRESIST_POISON = static_cast<int32>(Custom80[42]);
				Info.cRESIST_SPIRIT = static_cast<int32>(Custom80[43]);
				Info.OptType.SetNum(4);
				Info.OptValue.SetNum(4);
				for (int32 k = 0; k < 4; ++k)
				{
					Info.OptType[k] = static_cast<int32>(Custom80[44 + k]);
					int16 Val = 0;
					FMemory::Memcpy(&Val, Custom80 + 48 + k * 2, 2);
					Info.OptValue[k] = static_cast<int32>(Val);
				}
				Info.Color1 = static_cast<int32>(Color1);
				Info.Color2 = static_cast<int32>(Color2);
				Info.SetItemID = static_cast<int32>(SetID);
				UpsertCachedInventoryItem(Info);
				OnInvenItemReceived.Broadcast(Info);
			}
			BumpPhaseGStateVersion(TEXT("InvenSort"));
		}
		return true;
	}

	// -------------------------------------------------------------------------
	// 22. Chaos Machine (5222)
	// -------------------------------------------------------------------------
	case RAN_MSG_GCTRL_INVEN_CHAOS_MACHINE_FB:
	{
		if (PacketSize >= sizeof(FRanWireChaosMachineFB))
		{
			FRanWireChaosMachineFB Msg;
			FMemory::Memcpy(&Msg, PacketData, sizeof(Msg));
			BumpPhaseGStateVersion(TEXT("ChaosMachine"));
			OnPhaseGFeedbackNotice.Broadcast(TEXT("ChaosMachine"), Msg.emFB, TEXT(""));
		}
		return true;
	}

	default:
		break;
	}

	return false;
}

// ============================================================================
// Public TSV, Config, Validation & State Query APIs
// ============================================================================

FString URanNetBridgeSubsystem::GetPhaseGConfigString(const FString& Key, const FString& DefaultValue) const
{
	if (const FString* Found = PhaseGConfigMap.Find(Key))
	{
		return *Found;
	}
	return DefaultValue;
}

int32 URanNetBridgeSubsystem::GetPhaseGConfigInt(const FString& Key, int32 DefaultValue) const
{
	if (const FString* Found = PhaseGConfigMap.Find(Key))
	{
		return Found->IsEmpty() ? DefaultValue : FCString::Atoi(**Found);
	}
	return DefaultValue;
}

float URanNetBridgeSubsystem::GetPhaseGConfigFloat(const FString& Key, float DefaultValue) const
{
	if (const FString* Found = PhaseGConfigMap.Find(Key))
	{
		return Found->IsEmpty() ? DefaultValue : FCString::Atof(**Found);
	}
	return DefaultValue;
}

TArray<int64> URanNetBridgeSubsystem::GetPhaseGConfigInt64List(const FString& Key) const
{
	TArray<int64> Out;
	const FString Raw = GetPhaseGConfigString(Key, TEXT(""));
	if (Raw.IsEmpty())
	{
		return Out;
	}
	const TCHAR* Delims[] = { TEXT(";"), TEXT(",") };
	TArray<FString> Tokens;
	Raw.ParseIntoArray(Tokens, Delims, 2, true);
	for (const FString& Tok : Tokens)
	{
		const FString Clean = Tok.TrimStartAndEnd();
		if (!Clean.IsEmpty())
		{
			Out.Add(FCString::Atoi64(*Clean));
		}
	}
	return Out;
}

TArray<FRanContributionShopItem> URanNetBridgeSubsystem::GetContributionShopItems(const FString& ShopFile) const
{
	const FString Filter = FPaths::GetCleanFilename(ShopFile.TrimStartAndEnd()).ToLower();
	TArray<FRanContributionShopItem> Out;
	for (const FRanContributionShopItem& Item : ContributionShopItems)
	{
		if (Filter.IsEmpty() || Item.ShopFile == Filter)
		{
			Out.Add(Item);
		}
	}
	return Out;
}

TArray<FRanCurrencyShopItem> URanNetBridgeSubsystem::GetCurrencyShopItems(const FString& ShopFile) const
{
	const FString Filter = FPaths::GetCleanFilename(ShopFile.TrimStartAndEnd()).ToLower();
	TArray<FRanCurrencyShopItem> Out;
	for (const FRanCurrencyShopItem& Item : CurrencyShopItems)
	{
		if (Filter.IsEmpty() || Item.ShopFile == Filter)
		{
			Out.Add(Item);
		}
	}
	return Out;
}

bool URanNetBridgeSubsystem::TryGetSkillPurchaseCost(int32 SkillMain, int32 SkillSub, int64& OutCost) const
{
	if (const int64* Found = SkillPurchaseCostMap.Find(MakeNativeKey(SkillMain, SkillSub)))
	{
		OutCost = *Found;
		return true;
	}
	return false;
}

FString URanNetBridgeSubsystem::ResolveTransformSkinChf(int32 SkinID) const
{
	if (const FString* Found = TransformSkinChfMap.Find(SkinID))
	{
		return *Found;
	}
	return FString();
}

bool URanNetBridgeSubsystem::TryGetPKComboDef(int32 ComboIndex, FRanPKComboDef& OutDef) const
{
	if (const FRanPKComboDef* Found = PKComboDefMap.Find(ComboIndex))
	{
		OutDef = *Found;
		return true;
	}
	return false;
}

bool URanNetBridgeSubsystem::TryGetColorTableRGB(int32 ColorIndex, FColor& OutColor) const
{
	if (const FColor* Found = ColorTableMap.Find(ColorIndex))
	{
		OutColor = *Found;
		return true;
	}
	return false;
}

bool URanNetBridgeSubsystem::IsItemRestrictedForLocalChar(int32 ItemMain, int32 ItemSub) const
{
	bool bHasScopeEntry = false;
	bool bMatched = false;

	const int32 LocalUserNum = FCString::Atoi(*LocalUserID);
	const int32 LocalClub = ActiveClubInfo.ClubID;

	for (const FRanItemRestrictionEntry& Entry : ItemRestrictionEntries)
	{
		if (Entry.ItemMain != ItemMain || Entry.ItemSub != ItemSub)
		{
			continue;
		}
		bHasScopeEntry = true;
		if (Entry.Scope == TEXT("USER") && Entry.TargetID == LocalUserNum)
		{
			bMatched = true;
		}
		else if (Entry.Scope == TEXT("CHAR") && Entry.TargetID == LocalCharID)
		{
			bMatched = true;
		}
		else if (Entry.Scope == TEXT("CLUB") && LocalClub > 0 && Entry.TargetID == LocalClub)
		{
			bMatched = true;
		}
	}

	// Juver2010 GLItemUser::CharTest: when restricted item exists, ONLY allowed targets may use it; unlisted items are unrestricted.
	return bHasScopeEntry && !bMatched;
}

bool URanNetBridgeSubsystem::IsItemDropFilteredOnMap(int32 MapMain, int32 MapSub, int32 ItemMain, int32 ItemSub) const
{
	for (const FRanMapDropFilterEntry& Entry : MapDropFilterEntries)
	{
		if (Entry.MapMain == MapMain && Entry.MapSub == MapSub && Entry.ItemMain == ItemMain && Entry.ItemSub == ItemSub)
		{
			return true;
		}
	}
	return false;
}

TArray<FRanCodexProgressState> URanNetBridgeSubsystem::GetCodexProgressList() const
{
	TArray<FRanCodexProgressState> Out;
	CodexProgressMap.GenerateValueArray(Out);
	return Out;
}

TArray<FRanActivityProgressState> URanNetBridgeSubsystem::GetActivityProgressList() const
{
	TArray<FRanActivityProgressState> Out;
	ActivityProgressMap.GenerateValueArray(Out);
	return Out;
}

bool URanNetBridgeSubsystem::GetPendingPartyFinderQuestion(FRanPartyFinderJoinRequest& OutQuestion) const
{
	if (!bHasPendingPartyFinderQuestion)
	{
		return false;
	}
	OutQuestion = PendingPartyFinderQuestion;
	return true;
}

bool URanNetBridgeSubsystem::GetBossDetailState(int32 GlobID, FRanBossDetailState& OutDetail) const
{
	if (const FRanBossDetailState* Found = BossDetailMap.Find(GlobID))
	{
		OutDetail = *Found;
		return true;
	}
	return false;
}

TArray<FRanBossDetailState> URanNetBridgeSubsystem::GetAllBossDetails() const
{
	TArray<FRanBossDetailState> Out;
	BossDetailMap.GenerateValueArray(Out);
	return Out;
}

FRanPersonalLockSlotState URanNetBridgeSubsystem::GetPersonalLockState(ERanPersonalLockSlot Slot) const
{
	const int32 Idx = FMath::Clamp(static_cast<int32>(Slot), 0, 2);
	return PersonalLockSlots[Idx];
}

float URanNetBridgeSubsystem::GetItemCompoundTaskProgressRatio() const
{
	if (!bItemCompoundTaskActive || ItemCompoundTaskDuration <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}
	return FMath::Clamp(1.0f - (ItemCompoundTaskTimer / ItemCompoundTaskDuration), 0.0f, 1.0f);
}

int32 URanNetBridgeSubsystem::GetPKComboCountByTier(int32 TierIndex) const
{
	return (TierIndex >= 0 && TierIndex < 8) ? PKComboTierCounts[TierIndex] : 0;
}

TArray<FRanActiveSkillFactSlot> URanNetBridgeSubsystem::GetLocalActiveBuffSlots() const
{
	TArray<FRanActiveSkillFactSlot> ActiveOnly;
	for (const FRanActiveSkillFactSlot& S : LocalActiveBuffSlots)
	{
		if (S.bActive && S.SkillMain >= 0 && S.SkillMain < 65535 && S.SkillSub >= 0 && S.SkillSub < 65535)
		{
			ActiveOnly.Add(S);
		}
	}
	return ActiveOnly;
}

TArray<FRanActiveSkillFactSlot> URanNetBridgeSubsystem::GetRemoteActiveBuffSlots(int32 RemoteGaeaID) const
{
	if (const TArray<FRanActiveSkillFactSlot>* Found = RemoteActiveBuffSlots.Find(RemoteGaeaID))
	{
		return *Found;
	}
	return TArray<FRanActiveSkillFactSlot>();
}

int32 URanNetBridgeSubsystem::GetActiveTransformSkinID(int32 GaeaID, bool bIsLocalPlayer) const
{
	if (bIsLocalPlayer)
	{
		return LocalActiveTransformSkinID;
	}
	if (const int32* Found = RemoteActiveTransformSkinIDs.Find(GaeaID))
	{
		return *Found;
	}
	return -1;
}

FString URanNetBridgeSubsystem::GetActiveTransformSkinChf(int32 GaeaID, bool bIsLocalPlayer) const
{
	const int32 SkinID = GetActiveTransformSkinID(GaeaID, bIsLocalPlayer);
	return (SkinID >= 0) ? ResolveTransformSkinChf(SkinID) : FString();
}

// ============================================================================
// Client Request Senders (22 Subsystems)
// ============================================================================

bool URanNetBridgeSubsystem::SendItemCompoundStart(int32 ProductID)
{
	FRanWireItemCompoundStartReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_ITEM_COMPOUND_START;
	Msg.dwProductID = static_cast<uint32>(ProductID);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPandoraOpenBox(bool bUseEP)
{
	FRanWirePandoraOpenReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_PANDORA_BOX_OPEN_REQ;
	Msg.emReq = bUseEP ? 1 : 0;
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPandoraBuyItem(bool bUseEP, int32 SlotIndex)
{
	FRanWirePandoraBuyItemReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_PANDORA_BOX_BUY_ITEM;
	Msg.emReq = bUseEP ? 1 : 0;
	Msg.nIndex = static_cast<int16>(SlotIndex);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPandoraClearResults()
{
	FRanWirePandoraClearReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_PANDORA_BOX_CLEAR_RESULTS_REQ;
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendContributionShopPurchase(int32 CrowMainID, int32 CrowSubID, int32 ItemMainID, int32 ItemSubID)
{
	FRanWireContriShopPurchaseReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_NPC_CONTRIBUTION_SHOP_PURCHASE;
	Msg.sidCrow.wMainID = static_cast<uint16>(CrowMainID);
	Msg.sidCrow.wSubID = static_cast<uint16>(CrowSubID);
	Msg.sidItem.wMainID = static_cast<uint16>(ItemMainID);
	Msg.sidItem.wSubID = static_cast<uint16>(ItemSubID);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendCurrencyShopPurchase(int32 CrowMainID, int32 CrowSubID, int32 ItemMainID, int32 ItemSubID)
{
	const double Now = FPlatformTime::Seconds();
	const double Cooldown = FMath::Max(0.25f, GetPhaseGConfigFloat(TEXT("CurrencyShopDelay"), 1.0f));
	if ((Now - LastCurrencyShopRequestTime) < Cooldown)
	{
		return false;
	}
	LastCurrencyShopRequestTime = Now;

	FRanWireCurrencyShopPurchaseReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_CURRENCY_SHOP_PURCHASE;
	Msg.sCrowID.wMainID = static_cast<uint16>(CrowMainID);
	Msg.sCrowID.wSubID = static_cast<uint16>(CrowSubID);
	Msg.sItemID.wMainID = static_cast<uint16>(ItemMainID);
	Msg.sItemID.wSubID = static_cast<uint16>(ItemSubID);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPurchaseSkill(int32 SkillMainID, int32 SkillSubID)
{
	FRanWirePurchaseSkillReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_REQ_PURCHASE_SKILL;
	Msg.sSkillID.wMainID = static_cast<uint16>(SkillMainID);
	Msg.sSkillID.wSubID = static_cast<uint16>(SkillSubID);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendRegisterCodex(int32 ItemMainID, int32 ItemSubID, int32 CodexID, int32 Grade, int32 Quantity)
{
	FRanWireRegisterCodexReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_REGISTER_CODEX;
	Msg.sItemID.wMainID = static_cast<uint16>(ItemMainID);
	Msg.sItemID.wSubID = static_cast<uint16>(ItemSubID);
	Msg.sActivityID = static_cast<uint32>(CodexID);
	Msg.wGrade = static_cast<uint16>(FMath::Max(0, Grade));
	Msg.wQuantity = static_cast<uint16>(FMath::Max(1, Quantity));
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendCharacterBadgeChange(int32 BadgeID)
{
	FRanWireBadgeChangeReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_CHARACTER_BADGE_CHANGE;
	Msg.dwBadgeID = (BadgeID < 0) ? 0xFFFFFFFFu : static_cast<uint32>(BadgeID);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendBattlePassRewardClaim(int32 Level, bool bPremium)
{
	FRanWireBattlePassRewardClaimReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_REQ_BATTLEPASS_REWARD_CLAIM;
	Msg.dwLevel = static_cast<uint32>(FMath::Max(0, Level));
	Msg.bPremium = bPremium ? 1 : 0;
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendBattlePassPremiumCard(int32 InvenPosX, int32 InvenPosY)
{
	FRanWireBattlePassCardReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_REQ_BATTLEPASS_PREMIUM_CARD;
	Msg.wPosX = static_cast<uint16>(InvenPosX);
	Msg.wPosY = static_cast<uint16>(InvenPosY);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendBattlePassLevelUpCard(int32 InvenPosX, int32 InvenPosY)
{
	FRanWireBattlePassCardReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_REQ_BATTLEPASS_LEVELUP_CARD;
	Msg.wPosX = static_cast<uint16>(InvenPosX);
	Msg.wPosY = static_cast<uint16>(InvenPosY);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendDailyLoginRewardClaim(int32 Day)
{
	FRanWireDailyLoginClaimReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_REQ_DAILYLOGIN_REWARD_CLAIM;
	Msg.dwDay = static_cast<uint32>(FMath::Max(0, Day));
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPartyFinderSearch(int32 MapIndex)
{
	const double Now = FPlatformTime::Seconds();
	const double Cooldown = FMath::Max(1.0f, GetPhaseGConfigFloat(TEXT("PartyFinderSearchDelay"), 10.0f));
	if ((Now - LastPartyFinderSearchTime) < Cooldown)
	{
		return false;
	}
	LastPartyFinderSearchTime = Now;

	FRanWirePartyFinderSearchReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PARTY_FINDER_SEARCH;
	Msg.dwIndex = (MapIndex < 0) ? 0xFFFFFFFFu : static_cast<uint32>(MapIndex);
	return SendPhaseGAgentPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPartyFinderJoin(int32 PartyID, int32 MyLevel)
{
	const double Now = FPlatformTime::Seconds();
	const double Cooldown = FMath::Max(1.0f, GetPhaseGConfigFloat(TEXT("PartyFinderJoinDelay"), 5.0f));
	if ((Now - LastPartyFinderJoinTime) < Cooldown)
	{
		return false;
	}
	LastPartyFinderJoinTime = Now;

	FRanWirePartyFinderJoinReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PARTY_FINDER_JOIN;
	Msg.dwPartyID = static_cast<uint32>(PartyID);
	Msg.wLevel = static_cast<uint16>(FMath::Max(1, MyLevel));
	return SendPhaseGAgentPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPartyFinderReply(int32 PartyID, int32 RequesterCharID, bool bAccept)
{
	bHasPendingPartyFinderQuestion = false;
	FRanWirePartyFinderReplyReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PARTY_FINDER_REPLY;
	Msg.dwPartyID = static_cast<uint32>(PartyID);
	Msg.dwCharID = static_cast<uint32>(RequesterCharID);
	Msg.bAccept = bAccept ? 1 : 0;
	return SendPhaseGAgentPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendShopItemSearch(const FRanShopSearchQuery& Query)
{
	FRanWirePMarketSearchReq Msg{};
	FMemory::Memzero(&Msg, sizeof(Msg));
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PMARKET_SEARCH_ITEM;
	PhaseGEncodeBytes(Query.ItemName, Msg.sSearchData.szItemName, 50);
	Msg.sSearchData.dwReqCharClass = static_cast<uint32>(Query.ReqCharClass);
	Msg.sSearchData.dwSuitType = static_cast<uint32>(Query.SuitType);
	Msg.sSearchData.wReqLevel = static_cast<uint16>(FMath::Max(0, Query.ReqLevel));
	Msg.sSearchData.llPRICE = Query.MaxPrice;
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendShopItemSearchPage(int32 PageNum)
{
	FRanWirePMarketSearchResultReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PMARKET_SEARCH_ITEM_RESULT_REQ;
	Msg.dwPageNum = static_cast<uint32>(FMath::Max(0, PageNum));
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendOpenGacha(int32 ItemMainID, int32 ItemSubID)
{
	FRanWireOpenGachaReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_OPEN_GACHA;
	Msg.sItemID.wMainID = static_cast<uint16>(ItemMainID);
	Msg.sItemID.wSubID = static_cast<uint16>(ItemSubID);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendBossDetailRequest(int32 GlobID, int32 MapMainID, int32 MapSubID, int32 MobMainID, int32 MobSubID)
{
	FRanWireBossDetailReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_BOSS_DETAIL_REQ;
	Msg.dwGlobID = static_cast<uint32>(GlobID);
	Msg.sMapID.wMainID = static_cast<uint16>(MapMainID);
	Msg.sMapID.wSubID = static_cast<uint16>(MapSubID);
	Msg.sMobID.wMainID = static_cast<uint16>(MobMainID);
	Msg.sMobID.wSubID = static_cast<uint16>(MobSubID);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPlatBuffRequest(int32 ClassTypeIndex, int32 DurationTier, bool bUseGold)
{
	FRanWirePlatBuffReq Msg{};
	FMemory::Memzero(&Msg, sizeof(Msg));
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PLATINUM_BUFF;
	Msg.nIndex = FMath::Clamp(ClassTypeIndex, 1, 5);
	Msg.dwDuration = static_cast<uint32>(FMath::Clamp(DurationTier, 0, 2));
	Msg.bGold = bUseGold ? 1 : 0;
	Msg.bPlatinumUsing = 1;

	switch (Msg.nIndex)
	{
	case 1: Msg.dwPlatinumHitrate = 10; Msg.dwPlatinumAvoidrate = 10; break;
	case 2: Msg.dwPlatinumDefense = 80; Msg.dwPlatinumAvoidrate = 12; break;
	case 3: Msg.dwPlatinumMelee = 80; Msg.dwPlatinumHitrate = 12; break;
	case 4: Msg.dwPlatinumShooting = 80; Msg.dwPlatinumHitrate = 12; break;
	case 5: Msg.dwPlatinumEnergy = 130; Msg.dwPlatinumAttack = 40; break;
	default: break;
	}

	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendLiveShopOpen()
{
	FRanWireLiveShopOpenReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_LIVESHOP_OPEN;
	Msg.version = 1;
	Msg.request = LiveShopNextRequestId++;
	return SendPhaseGAgentPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendLiveShopQuote(const TArray<FRanLiveShopCartItem>& CartItems, bool bGift, const FString& RecipientName)
{
	if (CartItems.Num() <= 0 || CartItems.Num() > 10)
	{
		return false;
	}

	FRanWireLiveShopQuoteReq Msg{};
	FMemory::Memzero(&Msg, sizeof(Msg));
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_LIVESHOP_QUOTE;
	Msg.version = 1;
	Msg.request = LiveShopNextRequestId++;
	Msg.gift = bGift ? 1 : 0;
	PhaseGEncodeBytes(RecipientName, Msg.recipient, 33);
	Msg.count = static_cast<uint32>(CartItems.Num());
	for (int32 i = 0; i < CartItems.Num(); ++i)
	{
		Msg.lines[i].index = static_cast<uint32>(CartItems[i].Index);
		Msg.lines[i].quantity = static_cast<uint32>(FMath::Clamp(CartItems[i].Quantity, 1, 10));
	}
	return SendPhaseGAgentPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendLiveShopCommit(const TArray<uint8>& OrderBytes, const FString& ConfirmedRecipientName)
{
	if (OrderBytes.Num() != 16)
	{
		return false;
	}
	FRanWireLiveShopCommitReq Msg{};
	FMemory::Memzero(&Msg, sizeof(Msg));
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_LIVESHOP_COMMIT;
	Msg.version = 1;
	FMemory::Memcpy(Msg.order, OrderBytes.GetData(), 16);
	PhaseGEncodeBytes(ConfirmedRecipientName, Msg.confirmedRecipient, 33);
	return SendPhaseGAgentPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendLiveShopRecover()
{
	FRanWireLiveShopRecoverReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_LIVESHOP_RECOVER;
	Msg.version = 1;
	Msg.request = LiveShopNextRequestId++;
	return SendPhaseGAgentPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPersonalLockRequest(ERanPersonalLockSlot Slot)
{
	const double Now = FPlatformTime::Seconds();
	if ((Now - LastPersonalLockRequestTime) < 1.0)
	{
		return false;
	}
	LastPersonalLockRequestTime = Now;

	FRanWirePersonalLockReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PERSONAL_LOCK_REQUEST;
	Msg.emLock = static_cast<int32>(Slot);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPersonalLockCreatePin(ERanPersonalLockSlot Slot, const FString& Pin1, const FString& Pin2)
{
	FRanWirePersonalLockCreatePinReq Msg{};
	FMemory::Memzero(&Msg, sizeof(Msg));
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PERSONAL_LOCK_CREATE_PIN;
	Msg.emLock = static_cast<int32>(Slot);
	PhaseGEncodeBytes(Pin1, Msg.szPin1, 5);
	PhaseGEncodeBytes(Pin2, Msg.szPin2, 5);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPersonalLockInputPin(ERanPersonalLockSlot Slot, const FString& Pin)
{
	FRanWirePersonalLockInputPinReq Msg{};
	FMemory::Memzero(&Msg, sizeof(Msg));
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PERSONAL_LOCK_INPUT_PIN;
	Msg.emLock = static_cast<int32>(Slot);
	PhaseGEncodeBytes(Pin, Msg.szPin, 5);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPersonalLockResetPin(ERanPersonalLockSlot Slot)
{
	FRanWirePersonalLockReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PERSONAL_LOCK_RESET_PIN;
	Msg.emLock = static_cast<int32>(Slot);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPersonalLockChangePin(ERanPersonalLockSlot Slot, const FString& OldPin, const FString& NewPin1, const FString& NewPin2)
{
	FRanWirePersonalLockChangePinReq Msg{};
	FMemory::Memzero(&Msg, sizeof(Msg));
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PERSONAL_LOCK_CHANGE_PIN;
	Msg.emLock = static_cast<int32>(Slot);
	PhaseGEncodeBytes(OldPin, Msg.szPinOld, 5);
	PhaseGEncodeBytes(NewPin1, Msg.szPinNew, 5);
	PhaseGEncodeBytes(NewPin2, Msg.szPinNew2, 5);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPersonalLockRecoverPin(ERanPersonalLockSlot Slot)
{
	FRanWirePersonalLockReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PERSONAL_LOCK_RECOVER_PIN;
	Msg.emLock = static_cast<int32>(Slot);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPbgRegister(bool bRegister)
{
	FRanWirePbgRegisterReq Msg{};
	FMemory::Memzero(&Msg, sizeof(Msg));
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_PVP_PBG_C2A_REGISTER_REQ;
	Msg.dwCharID = static_cast<uint32>(LocalCharID);
	Msg.wLevel = static_cast<uint16>(FMath::Max(1, LocalCharProfile.Level));
	Msg.dwContri = static_cast<uint32>(FMath::Max(0, LocalCharProfile.ContributionPoint));
	Msg.bRegister = bRegister ? 1 : 0;
	PhaseGEncodeBytes(MakeTyrannyHash(LocalCharID), Msg.szHASH, 128);
	return SendPhaseGAgentPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendPbgRejoin()
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_PVP_PBG_C2A_REJOIN_REQ;
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &CID, 4);
	return SendPhaseGAgentPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendPbgMapExit()
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_PVP_PBG_C2A_MAPEXIT_REQ;
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &CID, 4);
	return SendPhaseGAgentPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendPbgScoreInfoRequest()
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_PVP_PBG_C2F_PLAYER_SCORE_INFO_REQ;
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &CID, 4);
	return SendPhaseGFieldPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendPbgReviveRequest()
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_PVP_PBG_C2AF_REVIVE_REQ;
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &CID, 4);
	return SendPhaseGFieldPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendWoeRegister(bool bRegister)
{
	FRanWireWoeRegisterReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_WOE_C2A_REGISTER_REQ;
	Msg.dwCharID = static_cast<uint32>(LocalCharID);
	Msg.wLevel = static_cast<uint16>(FMath::Max(1, LocalCharProfile.Level));
	Msg.bRegister = bRegister ? 1 : 0;
	return SendPhaseGAgentPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendWoeRejoin()
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_WOE_C2A_REJOIN_REQ;
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &CID, 4);
	return SendPhaseGAgentPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendWoeMapExit()
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_WOE_C2A_MAPEXIT_REQ;
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &CID, 4);
	return SendPhaseGAgentPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendWoeTowerInfoRequest()
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_WOE_C2A_TOWER_INFO_REQ;
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &CID, 4);
	return SendPhaseGAgentPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendWoeReviveRequest()
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_WOE_C2F_REVIVE_REQ;
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &CID, 4);
	return SendPhaseGFieldPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendWoeGuildRankingRequest(int32 MapID)
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_WOE_GUILD_RANKING_REQ;
	const uint32 Mid = (MapID < 0) ? 0xFFFFFFFFu : static_cast<uint32>(MapID);
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &Mid, 4);
	return SendPhaseGFieldPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendWoePlayerRankingRequest(int32 MapID)
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_WOE_PLAYER_RANKING_REQ;
	const uint32 Mid = (MapID < 0) ? 0xFFFFFFFFu : static_cast<uint32>(MapID);
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &Mid, 4);
	return SendPhaseGFieldPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendWoeResuRankingRequest(int32 MapID)
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_WOE_RESU_RANKING_REQ;
	const uint32 Mid = (MapID < 0) ? 0xFFFFFFFFu : static_cast<uint32>(MapID);
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &Mid, 4);
	return SendPhaseGFieldPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendAutoPilotConfig(bool bActive, const FRanAutoPilotConfigData& Config)
{
	const float MaxRadius = FMath::Max(1.0f, GetPhaseGConfigFloat(TEXT("AutoPilotRangeMax"), 500.0f));
	FRanWireAutoBotConfigMsg Msg{};
	FMemory::Memzero(&Msg, sizeof(Msg));
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_AUTOBOT_CONFIG;
	Msg.active = bActive ? 1 : 0;
	Msg.config.version = 2;
	Msg.config.huntRadius = FMath::Clamp(Config.HuntRadius, 10.0f, MaxRadius);
	Msg.config.followLeader = Config.bFollowLeader ? 1 : 0;
	Msg.config.autoReskill = Config.bAutoReskill ? 1 : 0;
	for (int32 i = 0; i < 40; ++i)
	{
		if (i < Config.AttackSkillKeys.Num())
		{
			const uint32 Key = static_cast<uint32>(Config.AttackSkillKeys[i]);
			Msg.config.attackSkills[i].wMainID = static_cast<uint16>((Key >> 16) & 0xFFFF);
			Msg.config.attackSkills[i].wSubID = static_cast<uint16>(Key & 0xFFFF);
		}
		else
		{
			Msg.config.attackSkills[i].wMainID = 0xFFFF;
			Msg.config.attackSkills[i].wSubID = 0xFFFF;
		}
		if (i < Config.SupportSkillKeys.Num())
		{
			const uint32 Key = static_cast<uint32>(Config.SupportSkillKeys[i]);
			Msg.config.supportSkills[i].wMainID = static_cast<uint16>((Key >> 16) & 0xFFFF);
			Msg.config.supportSkills[i].wSubID = static_cast<uint16>(Key & 0xFFFF);
		}
		else
		{
			Msg.config.supportSkills[i].wMainID = 0xFFFF;
			Msg.config.supportSkills[i].wSubID = 0xFFFF;
		}
	}
	Msg.config.petFoodX = static_cast<uint16>(FMath::Max(0, Config.PetFoodX));
	Msg.config.petFoodY = static_cast<uint16>(FMath::Max(0, Config.PetFoodY));
	Msg.config.buffCardX = static_cast<uint16>(FMath::Max(0, Config.BuffCardX));
	Msg.config.buffCardY = static_cast<uint16>(FMath::Max(0, Config.BuffCardY));
	Msg.config.petFoodID.wMainID = static_cast<uint16>(Config.PetFoodMain);
	Msg.config.petFoodID.wSubID = static_cast<uint16>(Config.PetFoodSub);
	Msg.config.buffCardID.wMainID = static_cast<uint16>(Config.BuffCardMain);
	Msg.config.buffCardID.wSubID = static_cast<uint16>(Config.BuffCardSub);
	Msg.config.petFoodInstance = Config.PetFoodInstance;
	Msg.config.buffCardInstance = Config.BuffCardInstance;

	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendLegacyAutoPilotSet(bool bActive, float Range)
{
	const float MaxRadius = FMath::Max(1.0f, GetPhaseGConfigFloat(TEXT("AutoPilotRangeMax"), 500.0f));
	FRanWireLegacyAutoPilotSetReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_REQ_AUTO_PILOT_SET;
	Msg.bActive = bActive ? 1 : 0;
	Msg.fRange = FMath::Clamp(Range, 0.0f, MaxRadius);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendLegacyAutoPilotReset()
{
	uint8 Packet[12] = {};
	const uint32 Sz = 12;
	const int32 Type = RAN_MSG_GCTRL_REQ_AUTO_PILOT_RESET;
	const int32 bActive = 0;
	FMemory::Memcpy(Packet + 0, &Sz, 4);
	FMemory::Memcpy(Packet + 4, &Type, 4);
	FMemory::Memcpy(Packet + 8, &bActive, 4);
	return SendPhaseGFieldPacket(Type, Packet, 12);
}

bool URanNetBridgeSubsystem::SendAutoPotionConfig(bool bActive, float HPThreshold, float MPThreshold, float SPThreshold)
{
	const double Now = FPlatformTime::Seconds();
	if ((Now - LastAutoPotionRequestTime) < 0.1)
	{
		return false;
	}
	LastAutoPotionRequestTime = Now;

	FRanWireAutoPotionReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_REQ_AUTO_POTION;
	Msg.bActive = bActive ? 1 : 0;
	Msg.fHP = FMath::Clamp(HPThreshold, 0.0f, 100.0f);
	Msg.fMP = FMath::Clamp(MPThreshold, 0.0f, 100.0f);
	Msg.fSP = FMath::Clamp(SPThreshold, 0.0f, 100.0f);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendNurseSelfBuff(int32 Mode, int32 CrowGlobalID, int32 CrowNativeID)
{
	int32 MsgType = RAN_MSG_GCTRL_REQ_SELFBUFF_FULL;
	if (Mode == 0) MsgType = RAN_MSG_GCTRL_REQ_SELFBUFF_BA_ONLY;
	else if (Mode == 2) MsgType = RAN_MSG_GCTRL_REQ_SELFBUFF_FULL_NO_BA;

	FRanWireSelfBuffReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = MsgType;
	Msg.dwGlobalID = static_cast<uint32>(CrowGlobalID);
	Msg.dwNpcID = static_cast<uint32>(CrowNativeID);
	return SendPhaseGFieldPacket(MsgType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendInventorySort()
{
	FRanWireInvenSortReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_INVEN_ITEM_SORT;
	Msg.item_num = static_cast<uint32>(CachedInventory.Num());
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendRemoveBuff(int32 SkillMainID, int32 SkillSubID)
{
	FRanWireBuffRemoveReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_BUFF_REMOVE;
	Msg.skill_id.wMainID = static_cast<uint16>(SkillMainID);
	Msg.skill_id.wSubID = static_cast<uint16>(SkillSubID);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}

bool URanNetBridgeSubsystem::SendChaosMachine(int32 InvenPosX, int32 InvenPosY, int32 NpcGlobalID)
{
	FRanWireChaosMachineReq Msg{};
	Msg.nmg.dwSize = sizeof(Msg);
	Msg.nmg.nType = RAN_MSG_GCTRL_INVEN_CHAOS_MACHINE;
	Msg.sInvenItem.wPosX = static_cast<uint16>(InvenPosX);
	Msg.sInvenItem.wPosY = static_cast<uint16>(InvenPosY);
	Msg.dwNPCID = static_cast<uint32>(NpcGlobalID);
	return SendPhaseGFieldPacket(Msg.nmg.nType, &Msg, sizeof(Msg));
}
