#include "RanParityWindows.h"
#include "RanGameMode.h"
#include "RanPhaseGWindows.h"
#include "RanPlayerCharacter.h"
#include "RanNpcAnimHelper.h"
#include "RanQuickbarSync.h"
#include "RanCharacterAppearance.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SToolTip.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	FORCEINLINE FLinearColor PwSRGB(uint8 R, uint8 G, uint8 B, uint8 A = 255)
	{
		return FLinearColor::FromSRGBColor(FColor(R, G, B, A));
	}

	void ParseMultiDelimitedList(const FString& Spec, TArray<FString>& OutTokens)
	{
		OutTokens.Reset();
		if (Spec.IsEmpty()) return;
		FString Normalized = Spec.Replace(TEXT("|"), TEXT(","));
		Normalized.ParseIntoArray(OutTokens, TEXT(","), true);
		for (FString& Tok : OutTokens)
		{
			Tok = Tok.TrimStartAndEnd();
		}
		OutTokens.RemoveAll([](const FString& S) { return S.IsEmpty(); });
	}

	const TCHAR* GetSetOptionSlotDefaultLabel(int32 SetSlot)
	{
		switch (SetSlot)
		{
		case 0:  return TEXT("ศีรษะ (Headgear)");
		case 1:  return TEXT("เสื้อ (Upper)");
		case 2:  return TEXT("กางเกง (Lower)");
		case 3:  return TEXT("ถุงมือ (Hand)");
		case 4:  return TEXT("รองเท้า (Foot)");
		case 5:  return TEXT("อาวุธ (Weapon)");
		case 6:  return TEXT("สร้อยคอ (Neck)");
		case 7:  return TEXT("กำไล (Wrist)");
		case 8:  return TEXT("แหวน (Finger)");
		case 9:  return TEXT("เข็มขัด (Belt)");
		case 10: return TEXT("ต่างหู (Earring)");
		case 11: return TEXT("ประดับ (Accessory)");
		case 12: return TEXT("ตกแต่ง (Decoration)");
		default: return TEXT("ชิ้นส่วน");
		}
	}

	bool IsSetOptionSlotEquipped(const TArray<FRanPutOnItemInfo>& PutOnItems, int32 SetSlot, int32 TargetSetID)
	{
		if (TargetSetID <= 0) return false;
		auto CheckPutOnIdx = [&](int32 PutOnIdx) -> bool
		{
			if (!PutOnItems.IsValidIndex(PutOnIdx)) return false;
			const FRanPutOnItemInfo& Eq = PutOnItems[PutOnIdx];
			return Eq.IsValid() && (Eq.SetItemID == TargetSetID);
		};

		switch (SetSlot)
		{
		case 0:  return CheckPutOnIdx(0);
		case 1:  return CheckPutOnIdx(1);
		case 2:  return CheckPutOnIdx(2);
		case 3:  return CheckPutOnIdx(3);
		case 4:  return CheckPutOnIdx(4);
		case 5:  return CheckPutOnIdx(5) || CheckPutOnIdx(11) || CheckPutOnIdx(6) || CheckPutOnIdx(12);
		case 6:  return CheckPutOnIdx(7);
		case 7:  return CheckPutOnIdx(8);
		case 8:  return CheckPutOnIdx(9) || CheckPutOnIdx(10);
		case 9:  return CheckPutOnIdx(14);
		case 10: return CheckPutOnIdx(15);
		case 11: return CheckPutOnIdx(16) || CheckPutOnIdx(17);
		case 12: return CheckPutOnIdx(18);
		default: return false;
		}
	}

	FString FormatSetStageValue(float Value, bool bIsPercent)
	{
		const float Rounded = FMath::RoundToFloat(Value);
		FString NumStr = FMath::IsNearlyEqual(Value, Rounded, 0.05f)
			? FString::Printf(TEXT("%d"), FMath::RoundToInt(Rounded))
			: FString::Printf(TEXT("%.1f"), Value);
		if (bIsPercent)
		{
			NumStr += TEXT("%");
		}
		return NumStr;
	}

	const TCHAR* GetRanOptionLabel(int32 OptType)
	{
		switch (OptType)
		{
		case 1:  return TEXT("Damage");
		case 2:  return TEXT("Defense");
		case 3:  return TEXT("Hit Rate");
		case 4:  return TEXT("Avoid Rate");
		case 5:  return TEXT("HP");
		case 6:  return TEXT("MP");
		case 7:  return TEXT("SP");
		case 8:  return TEXT("HP Recovery");
		case 9:  return TEXT("MP Recovery");
		case 10: return TEXT("SP Recovery");
		case 11: return TEXT("HP+MP+SP Rec");
		case 12: return TEXT("Attack %");
		case 13: return TEXT("Defense %");
		case 14: return TEXT("Melee Attack");
		case 15: return TEXT("Shoot Attack");
		case 16: return TEXT("Energy Attack");
		case 17: return TEXT("Attack Range");
		case 18: return TEXT("Move Speed");
		case 19: return TEXT("Attack Speed");
		case 20: return TEXT("Crit Rate");
		case 21: return TEXT("Crushing Blow");
		case 22: return TEXT("POW");
		case 23: return TEXT("STR");
		case 24: return TEXT("SPI");
		case 25: return TEXT("DEX");
		case 26: return TEXT("STM");
		case 27: return TEXT("All Stats");
		case 28: return TEXT("Resist All");
		case 29: return TEXT("Potions %");
		case 30: return TEXT("Skill Delay -%");
		default: return nullptr;
		}
	}

	int32 SuitTypeToPutOnSlot(int32 SuitType)
	{
		switch (SuitType)
		{
		case 0:  return 0;  // SLOT_HEADGEAR
		case 1:  return 1;  // SLOT_UPPER
		case 2:  return 2;  // SLOT_LOWER
		case 3:  return 3;  // SLOT_HAND
		case 4:  return 4;  // SLOT_FOOT
		case 5:  return 5;  // SLOT_RHAND
		case 6:  return 7;  // SLOT_NECK
		case 7:  return 8;  // SLOT_WRIST
		case 8:  return 9;  // SLOT_RFINGER
		case 11: return 13; // SLOT_VEHICLE
		case 19: return 14; // SLOT_BELT
		case 20: return 15; // SLOT_EARRING
		case 21: return 16; // SLOT_ACCESSORY_R
		case 22: return 18; // SLOT_DECORATION
		case 23: return 19; // SLOT_WING
		default: return -1;
		}
	}

	const TCHAR* GetItemTypeLabel(int32 ItemType)
	{
		switch (ItemType)
		{
		case 0:  return TEXT("Equipment");
		case 1:  return TEXT("Arrow/Ammo");
		case 2:  return TEXT("Potion/Cure");
		case 3:  return TEXT("Skill Scroll");
		case 4:  return TEXT("Recall Card");
		case 5:  return TEXT("Key/Ticket");
		case 6:  return TEXT("Grindstone");
		case 7:  return TEXT("Repair/Tools");
		case 10: return TEXT("Box/Package");
		case 11: return TEXT("Material");
		case 26: return TEXT("Quest Item");
		case 35: return TEXT("Pet Card");
		case 51: return TEXT("Teleport Card");
		default: return TEXT("Item");
		}
	}

	void ParseItemTokenList(const FString& Spec, TArray<TPair<FIntPoint, int32>>& OutItems)
	{
		OutItems.Reset();
		if (Spec.IsEmpty()) return;
		TArray<FString> Parts;
		Spec.ParseIntoArray(Parts, TEXT("|"), true);
		for (const FString& Part : Parts)
		{
			FString IdStr, NumStr;
			int32 Count = 1;
			if (Part.Split(TEXT(":"), &IdStr, &NumStr))
			{
				Count = FMath::Max(1, FCString::Atoi(*NumStr));
			}
			else
			{
				IdStr = Part;
			}
			FString MStr, SStr;
			if (IdStr.Split(TEXT(","), &MStr, &SStr))
			{
				OutItems.Add(TPair<FIntPoint, int32>(FIntPoint(FCString::Atoi(*MStr), FCString::Atoi(*SStr)), Count));
			}
		}
	}

	FLinearColor GetGradeColor(int32 Grade)
	{
		if (Grade >= 15) return PwSRGB(255, 165, 60);
		if (Grade >= 11) return PwSRGB(245, 95, 185);
		if (Grade >= 9)  return PwSRGB(255, 224, 92);
		if (Grade >= 7)  return PwSRGB(95, 225, 255);
		if (Grade > 0)   return PwSRGB(165, 245, 175);
		return PwSRGB(242, 245, 250);
	}

	const TCHAR* GetRanClassLabel(int32 ClassFlags)
	{
		if (ClassFlags & (0x0001 | 0x0040)) return TEXT("หมัด (Brawler)");
		if (ClassFlags & (0x0002 | 0x0080)) return TEXT("ดาบ (Sword)");
		if (ClassFlags & (0x0004 | 0x0100)) return TEXT("ธนู (Archer)");
		if (ClassFlags & (0x0008 | 0x0200)) return TEXT("เวทย์ (Shaman)");
		if (ClassFlags & (0x0010 | 0x0020)) return TEXT("เอ็กซ์ตรีม (Extreme)");
		if (ClassFlags & (0x0400 | 0x0800)) return TEXT("ปืน (Gunner)");
		if (ClassFlags & (0x1000 | 0x2000)) return TEXT("นักฆ่า (Assassin)");
		if (ClassFlags & (0x4000 | 0x8000)) return TEXT("ทริกเกอร์ (Tricker)");
		return TEXT("นักสู้");
	}

	const TCHAR* GetPartyItemOptLabel(int32 Opt)
	{
		switch (Opt)
		{
		case 0:  return TEXT("ผู้สังหาร (Default)");
		case 1:  return TEXT("อิสระ (Free)");
		case 2:  return TEXT("หัวหน้า (Leader)");
		case 3:  return TEXT("สลับกัน (Round)");
		default: return TEXT("ผู้สังหาร (Default)");
		}
	}

	const TCHAR* GetPartyMoneyOptLabel(int32 Opt)
	{
		switch (Opt)
		{
		case 0:  return TEXT("ผู้สังหาร (Default)");
		case 1:  return TEXT("อิสระ (Free)");
		case 2:  return TEXT("หัวหน้า (Leader)");
		case 3:  return TEXT("แบ่งเท่ากัน (Equal)");
		default: return TEXT("ผู้สังหาร (Default)");
		}
	}
}

TFunction<void(ARanPlayerController*)> FRanParityWindows::PhaseBTestMockCallback;

TSharedPtr<FSlateBrush> FRanParityWindows::GetCachedIconBrush(ARanPlayerController* PC, const FString& Stem, int32 IconX, int32 IconY, float Size)
{
	if (!PC || Stem.IsEmpty()) return nullptr;
	const FString Key = FString::Printf(TEXT("%s_%d_%d_%.0f"), *Stem.ToLower(), IconX, IconY, Size);
	if (TSharedPtr<FSlateBrush>* Found = CachedIconBrushes.Find(Key))
	{
		return *Found;
	}
	TSharedPtr<FSlateBrush> Brush = PC->MakeRanIconBrush(Stem, IconX, IconY, Size);
	if (Brush.IsValid())
	{
		CachedIconBrushes.Add(Key, Brush);
	}
	return Brush;
}

TSharedPtr<FSlateBrush> FRanParityWindows::GetDialogueTopicIcon(ARanPlayerController* PC, int32 ActionType, int32 ActionNo)
{
	if (!PC) return nullptr;
	// uiinnercfg03.xml DIALOGUE_ICON_* sprites at y=488, 12x12 on interface_main.png:
	// 349=HEAL, 361=TRADE, 373=STARTPOINT, 385=STORAGE, 397=MARKET, 409=RESETPOINT, 421=BUS, 433=QUEST_START, 445=QUEST_ING, 457=TALK
	int32 AtlasX = 457;
	if (ActionType == 3)
	{
		AtlasX = 433; // QUEST_START
	}
	else if (ActionType == 4)
	{
		AtlasX = 445; // QUEST_ING
	}
	else if (ActionType == 2)
	{
		switch (ActionNo)
		{
		case 0:  // EM_STORAGE
		case 11: // EM_CLUB_STORAGE
			AtlasX = 385; break;
		case 1:  // EM_MARKET
		case 29: // EM_NPC_SHOP
		case 31: // EM_CURRENCY_SHOP
		case 33: // EM_CONTRIBUTION_SHOP
			AtlasX = 397; break;
		case 2:  // EM_CURE
		case 34: // EM_SELF_BUFF_BA_ONLY
		case 35: // EM_SELF_BUFF_FULL
		case 36: // EM_SELF_BUFF_FULL_NO_BA
			AtlasX = 349; break;
		case 3:  // EM_STARTPOINT
			AtlasX = 373; break;
		case 4:  // EM_CHAR_RESET
			AtlasX = 409; break;
		case 5:  // EM_ITEM_TRADE
		case 30: // EM_ITEM_EXCHANGE
		case 18: // EM_ITEM_MIX
		case 32: // EM_CHAOS_MACHINE
			AtlasX = 361; break;
		case 6:  // EM_BUSSTATION
			AtlasX = 421; break;
		default:
			AtlasX = 457; break;
		}
	}
	const FString Key = FString::Printf(TEXT("dlgicon_%d"), AtlasX);
	if (TSharedPtr<FSlateBrush>* Found = CachedIconBrushes.Find(Key))
	{
		return *Found;
	}
	TSharedPtr<FSlateBrush> Brush = PC->MakeRanAtlasBrush(TEXT("interface_main"), AtlasX, 488, 12, 12, 14.0f, 14.0f);
	if (Brush.IsValid())
	{
		CachedIconBrushes.Add(Key, Brush);
	}
	return Brush;
}

TSharedRef<SWidget> FRanParityWindows::MakeCompactButton(ARanPlayerController* PC, const FString& Label, FOnClicked OnClick, float Height, bool bGold)
{
	const FSlateFontInfo TinyFont = PC ? PC->GetThaiFont(8) : FCoreStyle::GetDefaultFontStyle("Regular", 8);
	const FButtonStyle* BtnStyle = PC ? (bGold ? &PC->SoftGoldButtonStyle : &PC->RanButtonStyle) : &FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
	const bool bSoftTheme = PC && (PC->GetUiThemeMode() == 1);
	const FLinearColor TextCol = bGold
		? (bSoftTheme ? PwSRGB(36, 28, 14) : PwSRGB(255, 232, 140))
		: FLinearColor::White;
	return SNew(SBox).HeightOverride(Height)
	[
		SNew(SButton)
		.ButtonStyle(BtnStyle)
		.OnClicked(OnClick)
		.ContentPadding(FMargin(6.0f, 2.0f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Font(TinyFont)
			.Text(FText::FromString(Label))
			.ColorAndOpacity(FSlateColor(TextCol))
			.Justification(ETextJustify::Center)
		]
	];
}

// ============================================================================
// Rich Item Comparison Tooltip & Skill Tooltip Builders
// ============================================================================

TSharedRef<IToolTip> FRanParityWindows::BuildItemToolTip(
	ARanPlayerController* PC,
	int32 MainID,
	int32 SubID,
	const FRanInvenItemInfo* InvenOpt,
	const FRanCrowSaleItemEntry* SaleOpt,
	const FRanPutOnItemInfo* PutOnOpt,
	int32 EquipSlotHint,
	int32 DisguiseMainHint,
	int32 DisguiseSubHint)
{
	if (!PC || MainID < 0 || SubID < 0)
	{
		return SNew(SToolTip).Text(FText::GetEmpty());
	}

	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TitleFont = PC->GetThaiFont(10);
	const FSlateFontInfo BodyFont = PC->GetThaiFont(8);

	const FString ItemName = Net ? Net->GetItemName(MainID, SubID) : TEXT("ไอเท็ม");
	FRanItemStatMeta Meta;
	const bool bHasMeta = Net && Net->GetItemStatMeta(MainID, SubID, Meta);

	TSharedPtr<FSlateBrush> IconBrush;
	int32 IconItemType = bHasMeta ? Meta.ItemType : -1;
	if (Net)
	{
		FString Stem;
		int32 IX = 0, IY = 0;
		if (Net->GetItemIconInfo(MainID, SubID, Stem, IX, IY, IconItemType))
		{
			IconBrush = GetCachedIconBrush(PC, Stem, IX, IY, 35.0f);
		}
	}

	const int32 cDmg = InvenOpt ? InvenOpt->cDAMAGE : (PutOnOpt ? PutOnOpt->cDAMAGE : (SaleOpt ? SaleOpt->cDmg : 0));
	const int32 cDef = InvenOpt ? InvenOpt->cDEFENSE : (PutOnOpt ? PutOnOpt->cDEFENSE : (SaleOpt ? SaleOpt->cDef : 0));
	const int32 MaxGrade = FMath::Max3(cDmg, cDef, bHasMeta ? Meta.Grade : 0);
	const FLinearColor NameCol = GetGradeColor(MaxGrade);

	const FString HeaderTitle = (MaxGrade > 0)
		? FString::Printf(TEXT("%s (+%d)"), *ItemName, MaxGrade)
		: ItemName;

	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);

	// Title + Icon
	Col->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
		[
			SNew(SBox).WidthOverride(36.0f).HeightOverride(36.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(40, 44, 52, 235)).Padding(FMargin(1.0f))
				[
					IconBrush.IsValid()
					? StaticCastSharedRef<SWidget>(SNew(SImage).Image(IconBrush.Get()))
					: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(20, 22, 28, 235)))
				]
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Font(TitleFont).Text(FText::FromString(HeaderTitle)).ColorAndOpacity(FSlateColor(NameCol))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Font(BodyFont)
				.Text(FText::FromString((PC && PC->IsDevToolsEnabled())
					? FString::Printf(TEXT("%s  [ID: %d,%d]"), GetItemTypeLabel(IconItemType), MainID, SubID)
					: FString(GetItemTypeLabel(IconItemType))))
				.ColorAndOpacity(FSlateColor(PwSRGB(175, 190, 210)))
			]
		]
	];

	// Disguise / Costume status (Phase B §3.6)
	const int32 DisguiseMain = InvenOpt ? InvenOpt->DisguiseMainID : (PutOnOpt ? PutOnOpt->DisguiseMainID : DisguiseMainHint);
	const int32 DisguiseSub = InvenOpt ? InvenOpt->DisguiseSubID : (PutOnOpt ? PutOnOpt->DisguiseSubID : DisguiseSubHint);
	if (DisguiseMain >= 0 && DisguiseSub >= 0)
	{
		const FString DisguiseName = Net ? Net->GetItemName(DisguiseMain, DisguiseSub) : TEXT("ชุดคอสตูม");
		Col->AddSlot().AutoHeight().Padding(0, 1, 0, 2)
		[
			SNew(STextBlock).Font(BodyFont)
			.Text(FText::FromString(FString::Printf(TEXT("ชุดคอสตูมสวมทับ: %s"), *DisguiseName)))
			.ColorAndOpacity(FSlateColor(PwSRGB(105, 238, 255)))
			.AutoWrapText(true)
		];
	}
	else if (Net && Net->IsDisguiseItem(MainID, SubID))
	{
		Col->AddSlot().AutoHeight().Padding(0, 1, 0, 2)
		[
			SNew(STextBlock).Font(BodyFont)
			.Text(FText::FromString(TEXT("ไอเท็มคอสตูม (Costume Disguise)")))
			.ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 128)))
		];
	}

	// Base stats + Grade bonuses
	if (bHasMeta)
	{
		const int32 EffAtkLow = Meta.AttackLow + cDmg * 3;
		const int32 EffAtkHigh = Meta.AttackHigh + cDmg * 3;
		const int32 EffDef = Meta.Defense + cDef * 2;
		if (EffAtkLow > 0 || EffAtkHigh > 0)
		{
			Col->AddSlot().AutoHeight()[ SNew(STextBlock).Font(BodyFont).Text(FText::FromString(FString::Printf(TEXT("Attack: %d ~ %d%s"), EffAtkLow, EffAtkHigh, cDmg > 0 ? *FString::Printf(TEXT(" (+%d)"), cDmg) : TEXT("")))).ColorAndOpacity(FSlateColor(PwSRGB(255, 220, 140))) ];
		}
		if (EffDef > 0)
		{
			Col->AddSlot().AutoHeight()[ SNew(STextBlock).Font(BodyFont).Text(FText::FromString(FString::Printf(TEXT("Defense: %d%s"), EffDef, cDef > 0 ? *FString::Printf(TEXT(" (+%d)"), cDef) : TEXT("")))).ColorAndOpacity(FSlateColor(PwSRGB(160, 225, 255))) ];
		}

		const int32 RF = Meta.ResistFire + (InvenOpt ? InvenOpt->cRESIST_FIRE : (PutOnOpt ? PutOnOpt->cRESIST_FIRE : (SaleOpt ? SaleOpt->cResF : 0)));
		const int32 RI = Meta.ResistIce + (InvenOpt ? InvenOpt->cRESIST_ICE : (PutOnOpt ? PutOnOpt->cRESIST_ICE : (SaleOpt ? SaleOpt->cResI : 0)));
		const int32 RE = Meta.ResistElec + (InvenOpt ? InvenOpt->cRESIST_ELEC : (PutOnOpt ? PutOnOpt->cRESIST_ELEC : (SaleOpt ? SaleOpt->cResE : 0)));
		const int32 RP = Meta.ResistPoison + (InvenOpt ? InvenOpt->cRESIST_POISON : (PutOnOpt ? PutOnOpt->cRESIST_POISON : (SaleOpt ? SaleOpt->cResP : 0)));
		const int32 RS = Meta.ResistSpirit + (InvenOpt ? InvenOpt->cRESIST_SPIRIT : (PutOnOpt ? PutOnOpt->cRESIST_SPIRIT : (SaleOpt ? SaleOpt->cResS : 0)));
		if (RF || RI || RE || RP || RS)
		{
			Col->AddSlot().AutoHeight()[ SNew(STextBlock).Font(BodyFont).Text(FText::FromString(FString::Printf(TEXT("Resists: F:%d I:%d E:%d P:%d S:%d"), RF, RI, RE, RP, RS))).ColorAndOpacity(FSlateColor(PwSRGB(185, 245, 195))) ];
		}
	}

	// Random Options 1..4
	const TArray<int32>* OptTypes = InvenOpt ? &InvenOpt->OptType : (PutOnOpt ? &PutOnOpt->OptType : nullptr);
	const TArray<int32>* OptVals = InvenOpt ? &InvenOpt->OptValue : (PutOnOpt ? &PutOnOpt->OptValue : nullptr);
	if (OptTypes && OptVals)
	{
		for (int32 k = 0; k < FMath::Min(OptTypes->Num(), OptVals->Num()); ++k)
		{
			const int32 OT = (*OptTypes)[k];
			const int32 OV = (*OptVals)[k];
			if (OT > 0 && OV != 0)
			{
				const TCHAR* OName = GetRanOptionLabel(OT);
				const FString OptStr = OName
					? FString::Printf(TEXT("• %s: %+d"), OName, OV)
					: FString::Printf(TEXT("• Option #%d: %+d"), OT, OV);
				Col->AddSlot().AutoHeight()[ SNew(STextBlock).Font(BodyFont).Text(FText::FromString(OptStr)).ColorAndOpacity(FSlateColor(PwSRGB(120, 240, 255))) ];
			}
		}
	}

	// Requirements
	if (bHasMeta && (Meta.ReqLevel > 0 || Meta.ReqPow > 0 || Meta.ReqDex > 0 || Meta.ReqInt > 0 || Meta.ReqStr > 0 || Meta.ReqSpi > 0 || Meta.ReqStm > 0))
	{
		const FRanCharProfile& Prof = PC->LocalCharProfile;
		FString ReqLine = TEXT("Req:");
		bool bAllMet = true;
		if (Meta.ReqLevel > 0) { ReqLine += FString::Printf(TEXT(" Lv.%d"), Meta.ReqLevel); if (Prof.Level < Meta.ReqLevel) bAllMet = false; }
		if (Meta.ReqPow > 0) { ReqLine += FString::Printf(TEXT(" POW:%d"), Meta.ReqPow); if (Prof.Pow < Meta.ReqPow) bAllMet = false; }
		if (Meta.ReqDex > 0) { ReqLine += FString::Printf(TEXT(" DEX:%d"), Meta.ReqDex); if (Prof.Dex < Meta.ReqDex) bAllMet = false; }
		if (Meta.ReqInt > 0) { ReqLine += FString::Printf(TEXT(" INT:%d"), Meta.ReqInt); if (Prof.IntStat < Meta.ReqInt) bAllMet = false; }
		if (Meta.ReqStr > 0) { ReqLine += FString::Printf(TEXT(" STR:%d"), Meta.ReqStr); if (Prof.Str < Meta.ReqStr) bAllMet = false; }
		if (Meta.ReqSpi > 0) { ReqLine += FString::Printf(TEXT(" SPI:%d"), Meta.ReqSpi); if (Prof.Spi < Meta.ReqSpi) bAllMet = false; }
		if (Meta.ReqStm > 0) { ReqLine += FString::Printf(TEXT(" STM:%d"), Meta.ReqStm); if (Prof.Sta < Meta.ReqStm) bAllMet = false; }
		Col->AddSlot().AutoHeight().Padding(0, 2, 0, 0)
		[
			SNew(STextBlock).Font(BodyFont).Text(FText::FromString(ReqLine))
			.ColorAndOpacity(FSlateColor(bAllMet ? PwSRGB(155, 245, 165) : PwSRGB(255, 125, 125)))
			.AutoWrapText(true)
		];
	}

	// Price & Flags
	if (SaleOpt && SaleOpt->Price > 0)
	{
		Col->AddSlot().AutoHeight()[ SNew(STextBlock).Font(BodyFont).Text(FText::FromString(FString::Printf(TEXT("Shop Price: %lld Gold"), SaleOpt->Price))).ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 96))) ];
	}
	else if (bHasMeta && (Meta.BuyPrice > 0 || Meta.SellPrice > 0))
	{
		Col->AddSlot().AutoHeight()[ SNew(STextBlock).Font(BodyFont).Text(FText::FromString(FString::Printf(TEXT("Buy: %lld G | Sell: %lld G"), Meta.BuyPrice, Meta.SellPrice))).ColorAndOpacity(FSlateColor(PwSRGB(235, 215, 130))) ];
	}

	if (InvenOpt)
	{
		Col->AddSlot().AutoHeight()[ SNew(STextBlock).Font(BodyFont).Text(FText::FromString(FString::Printf(TEXT("Bag (%d,%d) | Qty: %d"), InvenOpt->PosX, InvenOpt->PosY, InvenOpt->TurnNum))).ColorAndOpacity(FSlateColor(PwSRGB(180, 195, 210))) ];
	}

	// Phase E M4: Set Option Tooltip Block (GLCharLogic::SetItemOption)
	const int32 SetItemID = (InvenOpt && InvenOpt->SetItemID > 0)
		? InvenOpt->SetItemID
		: ((PutOnOpt && PutOnOpt->SetItemID > 0) ? PutOnOpt->SetItemID : 0);
	if (Net && SetItemID > 0)
	{
		FRanSetOptionEntry SetOpt;
		if (Net->GetSetOption(SetItemID, SetOpt))
		{
			const TArray<FRanPutOnItemInfo> PutOnItems = Net->GetEquippedPutOnItems();
			int32 EquippedCount = 0;
			int32 TotalParts = SetOpt.GetTotalPartsCount();
			for (int32 s = 0; s < 13; ++s)
			{
				if ((SetOpt.PartsMask & (1 << s)) != 0 && IsSetOptionSlotEquipped(PutOnItems, s, SetItemID))
				{
					++EquippedCount;
				}
			}
			if (TotalParts <= 0)
			{
				TotalParts = FMath::Max(1, SetOpt.Stages.Num() > 0 ? SetOpt.Stages.Last().PieceCount : 1);
				EquippedCount = 0;
				for (int32 p = 0; p < PutOnItems.Num(); ++p)
				{
					const FRanPutOnItemInfo& Eq = PutOnItems[p];
					if (Eq.IsValid() && Eq.SetItemID == SetItemID)
					{
						++EquippedCount;
					}
				}
			}

			const FString SetTitle = SetOpt.SetName.IsEmpty()
				? FString::Printf(TEXT("Set #%d"), SetItemID)
				: SetOpt.SetName;
			const bool bFullSet = (TotalParts > 0 && EquippedCount >= TotalParts);

			TSharedRef<SVerticalBox> SetBox = SNew(SVerticalBox);
			SetBox->AddSlot().AutoHeight().Padding(0, 0, 0, 2)
			[
				SNew(STextBlock).Font(BodyFont)
				.Text(FText::FromString(FString::Printf(TEXT("[%s] (%d/%d)"), *SetTitle, EquippedCount, TotalParts)))
				.ColorAndOpacity(FSlateColor(bFullSet ? PwSRGB(255, 214, 96) : PwSRGB(255, 132, 206)))
			];

			int32 LabelIdx = 0;
			for (int32 s = 0; s < 13; ++s)
			{
				if ((SetOpt.PartsMask & (1 << s)) == 0) continue;
				const bool bHasPart = IsSetOptionSlotEquipped(PutOnItems, s, SetItemID);
				FString PartName;
				if (SetOpt.PartsLabels.Num() == 13)
				{
					PartName = SetOpt.PartsLabels[s];
				}
				else if (SetOpt.PartsLabels.IsValidIndex(LabelIdx))
				{
					PartName = SetOpt.PartsLabels[LabelIdx];
				}
				if (PartName.IsEmpty())
				{
					PartName = FString(GetSetOptionSlotDefaultLabel(s));
				}
				++LabelIdx;
				SetBox->AddSlot().AutoHeight()
				[
					SNew(STextBlock).Font(BodyFont)
					.Text(FText::FromString(FString::Printf(TEXT("%s %s"), bHasPart ? TEXT("•") : TEXT("◦"), *PartName)))
					.ColorAndOpacity(FSlateColor(bHasPart ? PwSRGB(145, 255, 165) : PwSRGB(132, 138, 150)))
				];
			}

			if (SetOpt.Stages.Num() > 0)
			{
				for (const FRanSetOptionStage& Stage : SetOpt.Stages)
				{
					const bool bActive = (EquippedCount >= Stage.PieceCount);
					const FString ValStr = FormatSetStageValue(Stage.DisplayValue, Stage.bIsPercent);
					const FString VarLabel = Stage.VarName.IsEmpty()
						? FString::Printf(TEXT("Option#%d"), Stage.VarType)
						: Stage.VarName;
					SetBox->AddSlot().AutoHeight()
					[
						SNew(STextBlock).Font(BodyFont)
						.Text(FText::FromString(FString::Printf(TEXT("%d Set : %s +%s"), Stage.PieceCount, *VarLabel, *ValStr)))
						.ColorAndOpacity(FSlateColor(bActive ? PwSRGB(115, 238, 255) : PwSRGB(120, 126, 136)))
					];
				}
			}

			Col->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(34, 24, 42, 230)).Padding(FMargin(5.0f, 3.0f))
				[
					SetBox
				]
			];
		}
	}

	// Side-by-side comparison vs EquippedPutOnItems when hovering non-equipped equipment
	if (Net && !PutOnOpt && bHasMeta && Meta.ItemType == 0)
	{
		const int32 TargetSlot = (EquipSlotHint >= 0) ? EquipSlotHint : SuitTypeToPutOnSlot(Meta.SuitType);
		FRanPutOnItemInfo EqItem;
		if (TargetSlot >= 0 && Net->GetEquippedPutOnItem(TargetSlot, EqItem) && EqItem.IsValid())
		{
			FRanItemStatMeta EqMeta;
			Net->GetItemStatMeta(EqItem.MainID, EqItem.SubID, EqMeta);
			const FString EqName = Net->GetItemName(EqItem.MainID, EqItem.SubID);
			const int32 EqGrade = EqItem.GetMaxGrade();

			const int32 CandAtk = ((Meta.AttackLow + Meta.AttackHigh) / 2) + cDmg * 3;
			const int32 EqAtk = ((EqMeta.AttackLow + EqMeta.AttackHigh) / 2) + EqItem.cDAMAGE * 3;
			const int32 DeltaAtk = CandAtk - EqAtk;

			const int32 CandDef = Meta.Defense + cDef * 2;
			const int32 EqDef = EqMeta.Defense + EqItem.cDEFENSE * 2;
			const int32 DeltaDef = CandDef - EqDef;

			Col->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(26, 32, 44, 230)).Padding(FMargin(5.0f, 3.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(BodyFont)
						.Text(FText::FromString(FString::Printf(TEXT("[vs Equipped] %s (+%d)"), *EqName, EqGrade)))
						.ColorAndOpacity(FSlateColor(PwSRGB(195, 215, 240)))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(BodyFont)
						.Text(FText::FromString(FString::Printf(TEXT("ATK %+d  |  DEF %+d  |  Grade %+d"), DeltaAtk, DeltaDef, MaxGrade - EqGrade)))
						.ColorAndOpacity(FSlateColor((DeltaAtk + DeltaDef) >= 0 ? PwSRGB(130, 255, 160) : PwSRGB(255, 130, 130)))
					]
				]
			];
		}
	}

	const TSharedPtr<FSlateBrush> SoftTipBrush = (PC->GetUiThemeMode() == 1) ? PC->GetSoftTooltipPanelBrush() : nullptr;
	return SNew(SToolTip)
		.BorderImage(WhiteBrush)
		[
			SNew(SBorder)
			.BorderImage(SoftTipBrush.IsValid() ? SoftTipBrush.Get() : WhiteBrush)
			.BorderBackgroundColor(SoftTipBrush.IsValid() ? FLinearColor(0.92f, 0.95f, 1.0f, 0.94f) : PwSRGB(85, 92, 108, 240))
			.Padding(FMargin(SoftTipBrush.IsValid() ? 6.0f : 1.0f))
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(SoftTipBrush.IsValid() ? PwSRGB(14, 18, 28, 224) : PwSRGB(14, 17, 24, 245))
				.Padding(FMargin(8.0f, 6.0f))
				[
					SNew(SBox).MaxDesiredWidth(280.0f)[ Col ]
				]
			]
		];
}

TSharedRef<IToolTip> FRanParityWindows::BuildSkillToolTip(
	ARanPlayerController* PC,
	const FRanSkillMeta& Meta,
	int32 LearnedLevel,
	bool bLearned)
{
	if (!PC) return SNew(SToolTip).Text(FText::GetEmpty());
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TitleFont = PC->GetThaiFont(10);
	const FSlateFontInfo BodyFont = PC->GetThaiFont(8);
	const FString SkillName = Net ? Net->GetSkillName(Meta.MainID, Meta.SubID) : FString::Printf(TEXT("Skill (%d,%d)"), Meta.MainID, Meta.SubID);

	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
	Col->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Font(TitleFont)
		.Text(FText::FromString(FString::Printf(TEXT("%s %s"), *SkillName, bLearned ? *FString::Printf(TEXT("(Lv.%d / %d)"), LearnedLevel, Meta.MaxLevel) : TEXT("(Unlearned)"))))
		.ColorAndOpacity(FSlateColor(bLearned ? PwSRGB(135, 240, 255) : PwSRGB(210, 215, 225)))
	];
	Col->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Font(BodyFont)
		.Text(FText::FromString(FString::Printf(TEXT("Grade: %d  |  SP: %d  MP: %d  HP: %d  |  CD: %.1fs"), Meta.Grade, Meta.UseSp, Meta.UseMp, Meta.UseHp, Meta.CooldownSec)))
		.ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 128)))
	];
	if (Meta.LearnReqLevel > 0 || Meta.LearnReqMainID >= 0)
	{
		FString Prereq = FString::Printf(TEXT("Req: Lv.%d, SP Pt:%d"), Meta.LearnReqLevel, Meta.LearnReqSkillPoint);
		if (Meta.LearnReqMainID >= 0 && Net)
		{
			Prereq += FString::Printf(TEXT(", %s Lv.%d"), *Net->GetSkillName(Meta.LearnReqMainID, Meta.LearnReqSubID), Meta.LearnReqSkillLevel);
		}
		Col->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Font(BodyFont).Text(FText::FromString(Prereq)).ColorAndOpacity(FSlateColor(PwSRGB(175, 225, 185))).AutoWrapText(true)
		];
	}
	if (!Meta.Desc.IsEmpty())
	{
		Col->AddSlot().AutoHeight().Padding(0, 3, 0, 0)
		[
			SNew(STextBlock).Font(BodyFont).Text(FText::FromString(Meta.Desc)).ColorAndOpacity(FSlateColor(PwSRGB(220, 226, 236))).AutoWrapText(true)
		];
	}

	const TSharedPtr<FSlateBrush> SoftTipBrush = (PC->GetUiThemeMode() == 1) ? PC->GetSoftTooltipPanelBrush() : nullptr;
	return SNew(SToolTip)
		[
			SNew(SBorder)
			.BorderImage(SoftTipBrush.IsValid() ? SoftTipBrush.Get() : WhiteBrush)
			.BorderBackgroundColor(SoftTipBrush.IsValid() ? FLinearColor(0.92f, 0.95f, 1.0f, 0.94f) : PwSRGB(75, 82, 98, 240))
			.Padding(FMargin(SoftTipBrush.IsValid() ? 6.0f : 1.0f))
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(SoftTipBrush.IsValid() ? PwSRGB(14, 18, 28, 224) : PwSRGB(14, 17, 24, 245)).Padding(FMargin(8.0f, 6.0f))
				[
					SNew(SBox).MaxDesiredWidth(260.0f)[ Col ]
				]
			]
		];
}

// ============================================================================
// Build All Parity Windows & Attach to RootOverlay
// ============================================================================

void FRanParityWindows::BuildWindows(ARanPlayerController* PC, TSharedPtr<SWidget>& RootOverlayWidget)
{
	if (!PC) return;
	TSharedPtr<SOverlay> RootOverlayRef = StaticCastSharedPtr<SOverlay>(RootOverlayWidget);
	if (!RootOverlayRef.IsValid()) return;

	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo BodyFont = PC->GetThaiFont(9);
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);

	// 1. DIALOGUE_WINDOW (uiinnercfg02.xml 279x319 scaled cleanly -> 340x410)
	SAssignNew(DialogueWindowBox, SBox)
	.WidthOverride(340.0f)
	.HeightOverride(410.0f)
	[
		PC->MakeRanWindowFrame(TEXT("สนทนากับ NPC (Dialogue)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 5.0f, 8.0f, 3.0f)
			[
				SAssignNew(DialogueNpcHeaderText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("NPC")))
				.ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128)))
			]
			// DIALOGUE_BACK_BOX + DIALOGUE_QUESTION_TEXTBOX
			+ SVerticalBox::Slot().FillHeight(0.42f).Padding(6.0f, 2.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 17, 22, 235)).Padding(FMargin(8.0f, 6.0f))
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(DialogueQuestionText, STextBlock)
							.Font(BodyFont)
							.Text(FText::FromString(TEXT("สวัสดี! ต้องการให้ช่วยอะไรหรือไม่?")))
							.ColorAndOpacity(FSlateColor(PwSRGB(235, 220, 185)))
							.AutoWrapText(true)
						]
					]
				]
			]
			// DIALOGUE_ANSWER_BACK_BOX + DIALOGUE_ANSWER_TEXTBOX
			+ SVerticalBox::Slot().FillHeight(0.58f).Padding(6.0f, 4.0f, 6.0f, 6.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(16, 19, 25, 235)).Padding(FMargin(6.0f, 5.0f))
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(DialogueAnswersListBox, SVerticalBox)
						]
					]
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { CloseAllNpcShopWindows(PC); return FReply::Handled(); }))
	];

	// 2. MARKET_WINDOW (uiinnercfg02.xml 239x356 scaled -> 410x475, 3 CrowSale tabs + 6x8 grid + Buy/Sell)
	TSharedRef<SHorizontalBox> MarketTabsRow = SNew(SHorizontalBox);
	for (int32 t = 0; t < 3; ++t)
	{
		MarketTabsRow->AddSlot().FillWidth(0.333f).Padding(1.0f, 0.0f)
		[
			SAssignNew(MarketTabBorders[t], SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(t == 0 ? PwSRGB(210, 214, 220, 245) : PwSRGB(34, 38, 44, 235))
			[
				SNew(SButton)
				.ButtonStyle(&PC->SlotButtonStyle)
				.ButtonColorAndOpacity(FLinearColor(1, 1, 1, 0))
				.OnClicked(FOnClicked::CreateLambda([this, PC, t]() {
					ActiveMarketTab = t;
					SelectedMarketPosX = -1;
					SelectedMarketPosY = -1;
					RefreshMarketUI(PC);
					return FReply::Handled();
				}))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.ContentPadding(FMargin(4.0f, 3.0f))
				[
					SAssignNew(MarketTabTexts[t], STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(FString::Printf(TEXT("Tab %d"), t + 1)))
					.ColorAndOpacity(FSlateColor(t == 0 ? PwSRGB(14, 14, 18) : PwSRGB(220, 224, 230)))
				]
			]
		];
	}

	SAssignNew(MarketWindowBox, SBox)
	.WidthOverride(410.0f)
	.HeightOverride(475.0f)
	[
		PC->MakeRanWindowFrame(TEXT("ร้านค้า NPC (Market / CrowSale 6x8)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f, 6.0f, 2.0f)
			[
				SAssignNew(MarketHeaderText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("เลือกสินค้าจากตาราง 6x8")))
				.ColorAndOpacity(FSlateColor(PwSRGB(255, 226, 130)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				MarketTabsRow
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).Padding(6.0f, 4.0f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(MarketGridBox, SVerticalBox)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SAssignNew(MarketSelectedText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("คลิกเลือกสินค้าในตารางเพื่อดูราคาและสั่งซื้อ")))
				.ColorAndOpacity(FSlateColor(PwSRGB(205, 225, 245)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
				[
					MakeCompactButton(PC, TEXT("x1"), FOnClicked::CreateLambda([this, PC]() { MarketBuyQty = 1; RefreshMarketUI(PC); return FReply::Handled(); }), 20.0f)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
				[
					MakeCompactButton(PC, TEXT("x10"), FOnClicked::CreateLambda([this, PC]() { MarketBuyQty = 10; RefreshMarketUI(PC); return FReply::Handled(); }), 20.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
				[
					MakeCompactButton(PC, TEXT("ซื้อสินค้า (Buy)"), FOnClicked::CreateLambda([this, PC]() {
						if (SelectedMarketPosX < 0 || SelectedMarketPosY < 0)
						{
							PC->ShowSoftBanner(3, TEXT("กรุณาเลือกสินค้า"), TEXT("คลิกเลือกไอเท็มในตาราง 6x8 ก่อน"), 2.0f);
							return FReply::Handled();
						}
						if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							Net->SendBuyFromNpc(ActiveNpcMainID, ActiveNpcSubID, ActiveNpcGlobID, ActiveMarketTab, SelectedMarketPosX, SelectedMarketPosY, MarketBuyQty);
							UE_LOG(LogTemp, Log, TEXT("[Market] Buy NPC(%d,%d) Tab=%d Pos=(%d,%d) x%d"), ActiveNpcMainID, ActiveNpcSubID, ActiveMarketTab, SelectedMarketPosX, SelectedMarketPosY, MarketBuyQty);
							PC->PlayRanSfx(TEXT("SFX_Ran_Shop_Buy"), 0.72f);
						}
						return FReply::Handled();
					}), 22.0f, true)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).HeightOverride(22.0f)
					[
						SNew(SButton)
						.ButtonStyle(&PC->RanButtonStyle)
						.OnClicked(FOnClicked::CreateLambda([this, PC]() {
							bMarketSellMode = !bMarketSellMode;
							RefreshMarketUI(PC);
							return FReply::Handled();
						}))
						.ContentPadding(FMargin(8.0f, 2.0f))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SAssignNew(MarketSellModeBtnText, STextBlock)
							.Font(TinyFont)
							.Text(FText::FromString(TEXT("โหมดขาย: ปิด")))
							.ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SAssignNew(MarketSellBagRow, SHorizontalBox)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f, 6.0f, 6.0f)
			[
				SAssignNew(MarketGoldText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("เงินในตัว: 0 Gold")))
				.ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 96)))
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { CloseAllNpcShopWindows(PC); return FReply::Handled(); }))
	];

	// 3. NPCSHOP_WINDOW (2-col x 10-row item cards + category sidebar)
	SAssignNew(NpcShopWindowBox, SBox)
	.WidthOverride(600.0f)
	.HeightOverride(450.0f)
	[
		PC->MakeRanWindowFrame(TEXT("ร้านค้าพิเศษ NPC (Special NPC Shop)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f)
			[
				SAssignNew(NpcShopHeaderText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("NPC Shop")))
				.ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128)))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.70f).Padding(0, 0, 4, 0)
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
					[
						SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 17, 22, 235)).Padding(FMargin(4.0f))
						[
							SNew(SScrollBox)
							+ SScrollBox::Slot()
							[
								SAssignNew(NpcShopGridBox, SVerticalBox)
							]
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(0.30f)
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
					[
						SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(16, 20, 26, 235)).Padding(FMargin(4.0f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
							[
								SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("หมวดหมู่ (Category)"))).ColorAndOpacity(FSlateColor(PwSRGB(175, 220, 255)))
							]
							+ SVerticalBox::Slot().FillHeight(1.0f)
							[
								SNew(SScrollBox)
								+ SScrollBox::Slot()
								[
									SAssignNew(NpcShopCategoryBox, SVerticalBox)
								]
							]
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
				[
					MakeCompactButton(PC, TEXT("< ก่อน"), FOnClicked::CreateLambda([this, PC]() { NpcShopPage = FMath::Max(0, NpcShopPage - 1); RefreshNpcShopUI(PC); return FReply::Handled(); }), 22.0f)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
				[
					SAssignNew(NpcShopPageText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("1 / 1"))).ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
				[
					MakeCompactButton(PC, TEXT("ถัดไป >"), FOnClicked::CreateLambda([this, PC]() { NpcShopPage++; RefreshNpcShopUI(PC); return FReply::Handled(); }), 22.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SAssignNew(NpcShopGoldText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("Gold: 0"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 96)))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeCompactButton(PC, TEXT("ซื้อสินค้า (Purchase)"), FOnClicked::CreateLambda([this, PC]() {
						if (SelectedNpcShopMain < 0 || SelectedNpcShopSub < 0)
						{
							PC->ShowSoftBanner(3, TEXT("กรุณาเลือกสินค้า"), TEXT("คลิกเลือกสินค้าในรายการก่อน"), 2.0f);
							return FReply::Handled();
						}
						if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							Net->SendNpcShopPurchaseMoney(ActiveNpcMainID, ActiveNpcSubID, SelectedNpcShopMain, SelectedNpcShopSub, SelectedNpcShopOption);
							UE_LOG(LogTemp, Log, TEXT("[NpcShop] Purchase (%d,%d) ShopType=%d Category=%d"), SelectedNpcShopMain, SelectedNpcShopSub, SelectedNpcShopOption, SelectedNpcShopItemType);
						}
						return FReply::Handled();
					}), 22.0f, true)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 0.0f, 8.0f, 6.0f)
			[
				SAssignNew(NpcShopStatusText, STextBlock).Font(TinyFont).Text(FText::GetEmpty()).ColorAndOpacity(FSlateColor(PwSRGB(160, 240, 185)))
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { CloseAllNpcShopWindows(PC); return FReply::Handled(); }))
	];

	// 4. NPC_ITEM_EXCHANGE_WINDOW (5 recipes/page)
	SAssignNew(NpcExchangeWindowBox, SBox)
	.WidthOverride(480.0f)
	.HeightOverride(460.0f)
	[
		PC->MakeRanWindowFrame(TEXT("แลกเปลี่ยนไอเท็ม (NPC Item Exchange)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f)
			[
				SAssignNew(NpcExchangeHeaderText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("วัตถุดิบที่ต้องใช้ (REQ 0..4)  -->  ไอเท็มที่ได้รับ (RES)")))
				.ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128)))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(NpcExchangeListBox, SVerticalBox)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
				[
					MakeCompactButton(PC, TEXT("< ก่อน"), FOnClicked::CreateLambda([this, PC]() { NpcExchangePage = FMath::Max(0, NpcExchangePage - 1); RefreshNpcExchangeUI(PC); return FReply::Handled(); }), 22.0f)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
				[
					SAssignNew(NpcExchangePageText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("1 / 1"))).ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
				[
					MakeCompactButton(PC, TEXT("ถัดไป >"), FOnClicked::CreateLambda([this, PC]() { NpcExchangePage++; RefreshNpcExchangeUI(PC); return FReply::Handled(); }), 22.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SAssignNew(NpcExchangeStatusText, STextBlock).Font(TinyFont).Text(FText::GetEmpty()).ColorAndOpacity(FSlateColor(PwSRGB(160, 240, 185)))
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { CloseAllNpcShopWindows(PC); return FReply::Handled(); }))
	];

	// 5. Split Stack Modal (centered overlay for [I] Split Stack 3314)
	SAssignNew(SplitStackModalBox, SBox)
	.WidthOverride(260.0f)
	[
		PC->MakeRanWindowFrame(TEXT("แยกจำนวนไอเท็ม (Split Stack)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 6.0f)
			[
				SAssignNew(SplitItemLabelText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เลือกไอเท็ม"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128))).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 2.0f)
			[
				SAssignNew(SplitCountInputBox, SEditableTextBox).Font(BodyFont).Text(FText::FromString(TEXT("1")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 6.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 3, 0)
				[
					MakeCompactButton(PC, TEXT("ตกลง (Split)"), FOnClicked::CreateLambda([this, PC]() {
						const int32 SplitCnt = SplitCountInputBox.IsValid() ? FCString::Atoi(*SplitCountInputBox->GetText().ToString()) : 1;
						if (SplitPosX >= 0 && SplitPosY >= 0 && SplitCnt >= 1 && SplitCnt < SplitMaxCount)
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendInvenSplit(SplitPosX, SplitPosY, SplitCnt);
								UE_LOG(LogTemp, Log, TEXT("[Inven] Split (%d,%d) count=%d"), SplitPosX, SplitPosY, SplitCnt);
							}
						}
						bSplitModalOpen = false;
						RefreshVisibility(PC);
						return FReply::Handled();
					}), 22.0f, true)
				]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3, 0, 0, 0)
				[
					MakeCompactButton(PC, TEXT("ยกเลิก"), FOnClicked::CreateLambda([this, PC]() { bSplitModalOpen = false; RefreshVisibility(PC); return FReply::Handled(); }), 22.0f)
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { bSplitModalOpen = false; RefreshVisibility(PC); return FReply::Handled(); }))
	];

	// 6. Parity Grinding / Upgrade Window
	SAssignNew(GrindWindowBox, SBox)
	.WidthOverride(350.0f)
	.HeightOverride(380.0f)
	[
		PC->MakeRanWindowFrame(TEXT("ตีบวกอุปกรณ์ (Grinding / Upgrade)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 6.0f, 8.0f, 2.0f)
			[
				SAssignNew(GrindTargetText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("อุปกรณ์เป้าหมาย: ยังไม่ได้เลือก"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128))).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 2.0f)
			[
				SAssignNew(GrindStoneText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("หินตีบวก (Grindstone): ยังไม่ได้เลือก"))).ColorAndOpacity(FSlateColor(PwSRGB(145, 225, 255))).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().FillHeight(0.5f).Padding(6.0f, 3.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(20, 24, 34, 220)).Padding(FMargin(4.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เลือกอุปกรณ์ในกระเป๋า:"))).ColorAndOpacity(FSlateColor(PwSRGB(210, 220, 235))) ]
					+ SVerticalBox::Slot().FillHeight(1.0f)[ SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(GrindEquipListBox, SVerticalBox) ] ]
				]
			]
			+ SVerticalBox::Slot().FillHeight(0.5f).Padding(6.0f, 3.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(20, 24, 34, 220)).Padding(FMargin(4.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เลือกหินตีบวกในกระเป๋า:"))).ColorAndOpacity(FSlateColor(PwSRGB(160, 230, 255))) ]
					+ SVerticalBox::Slot().FillHeight(1.0f)[ SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(GrindStoneListBox, SVerticalBox) ] ]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 2.0f)
			[
				SAssignNew(GrindResultText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เลือกอุปกรณ์ + หินตีบวก แล้วกด 'ตีบวกอุปกรณ์'"))).ColorAndOpacity(FSlateColor(PwSRGB(220, 230, 240))).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f, 8.0f, 6.0f)
			[
				MakeCompactButton(PC, TEXT("ตีบวกอุปกรณ์ (Grind)"), FOnClicked::CreateLambda([this, PC]() {
					if (SelectedGrindStoneX >= 0 && SelectedGrindTargetX >= 0)
					{
						if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							if (Net->SendGrindItemViaHold(SelectedGrindStoneX, SelectedGrindStoneY, SelectedGrindTargetX, SelectedGrindTargetY))
							{
								if (GrindResultText.IsValid()) GrindResultText->SetText(FText::FromString(TEXT("กำลังส่งคำขอตีบวก...")));
							}
							else
							{
								PC->ShowSoftBanner(3, TEXT("Hold Mutex กำลังทำงาน"), TEXT("รอคำสั่งก่อนหน้าเสร็จสิ้นสักครู่"), 2.0f);
							}
						}
					}
					else
					{
						PC->OnUpgradeAttemptClicked();
					}
					return FReply::Handled();
				}), 24.0f, true)
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { PC->bUpgradeWindowOpen = false; PC->RefreshUIState(); return FReply::Handled(); }))
	];

	// 7. QUEST_WINDOW [T] (356x400)
	TSharedRef<SHorizontalBox> QuestTabsRow = SNew(SHorizontalBox);
	const TCHAR* QuestTabLabels[2] = { TEXT("กำลังทำ (Active)"), TEXT("สำเร็จแล้ว (Completed)") };
	for (int32 qt = 0; qt < 2; ++qt)
	{
		QuestTabsRow->AddSlot().FillWidth(0.5f).Padding(1.0f, 0.0f)
		[
			SAssignNew(QuestTabBorders[qt], SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(qt == 0 ? PwSRGB(212, 215, 220, 245) : PwSRGB(34, 38, 44, 235))
			[
				SNew(SButton)
				.ButtonStyle(&PC->SlotButtonStyle)
				.ButtonColorAndOpacity(FLinearColor(1, 1, 1, 0))
				.OnClicked(FOnClicked::CreateLambda([this, PC, qt]() { ActiveQuestTab = qt; SelectedQuestID = -1; RefreshQuestWindow(PC); return FReply::Handled(); }))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.ContentPadding(FMargin(4.0f, 3.0f))
				[
					SAssignNew(QuestTabTexts[qt], STextBlock).Font(TinyFont).Text(FText::FromString(QuestTabLabels[qt]))
					.ColorAndOpacity(FSlateColor(qt == 0 ? PwSRGB(14, 14, 18) : PwSRGB(220, 224, 230)))
				]
			]
		];
	}

	SAssignNew(QuestWindowBox, SBox)
	.WidthOverride(356.0f)
	.HeightOverride(400.0f)
	[
		PC->MakeRanWindowFrame(TEXT("ภารกิจ / เควสต์ (Quest) [T]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f, 6.0f, 2.0f)[ QuestTabsRow ]
			+ SVerticalBox::Slot().FillHeight(0.45f).Padding(6.0f, 2.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 17, 22, 235)).Padding(FMargin(4.0f))
					[
						SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(QuestListBox, SVerticalBox) ]
					]
				]
			]
			+ SVerticalBox::Slot().FillHeight(0.55f).Padding(6.0f, 2.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(16, 20, 26, 235)).Padding(FMargin(6.0f))
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)
							[
								SAssignNew(QuestDetailTitleText, STextBlock).Font(BodyFont).Text(FText::FromString(TEXT("เลือกภารกิจ"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 226, 128))).AutoWrapText(true)
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SAssignNew(QuestDetailBodyText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ยังไม่มีเควสต์ที่เลือก"))).ColorAndOpacity(FSlateColor(PwSRGB(220, 228, 238))).AutoWrapText(true)
							]
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f, 6.0f, 6.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 3, 0)
				[
					MakeCompactButton(PC, TEXT("ส่งเควสต์ (Complete)"), FOnClicked::CreateLambda([this, PC]() {
						if (SelectedQuestID >= 0)
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendQuestComplete(SelectedQuestID);
								PC->PlayRanSfx(TEXT("SFX_Ran_Quest_Done"), 0.78f);
								UE_LOG(LogTemp, Log, TEXT("[Quest] Complete Quest #%d"), SelectedQuestID);
							}
						}
						return FReply::Handled();
					}), 22.0f, true)
				]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3, 0, 0, 0)
				[
					MakeCompactButton(PC, TEXT("ยกเลิกเควสต์ (Abandon)"), FOnClicked::CreateLambda([this, PC]() {
						if (SelectedQuestID >= 0)
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendQuestAbandon(SelectedQuestID);
								UE_LOG(LogTemp, Log, TEXT("[Quest] Abandon Quest #%d"), SelectedQuestID);
							}
						}
						return FReply::Handled();
					}), 22.0f)
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { PC->bQuestWindowOpen = false; PC->RefreshUIState(); return FReply::Handled(); }))
	];

	// 8. LARGEMAP_WINDOW [M] (436x420)
	SAssignNew(WorldMapWindowBox, SBox)
	.WidthOverride(436.0f)
	.HeightOverride(420.0f)
	[
		PC->MakeRanWindowFrame(TEXT("แผนที่โลก (World Map) [M]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 3.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SAssignNew(WorldMapTitleText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("SacredGate"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128)))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SAssignNew(WorldMapCoordsText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(0, 0)"))).ColorAndOpacity(FSlateColor(PwSRGB(145, 235, 255)))
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.72f).Padding(0, 0, 4, 0)
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 235)).Padding(FMargin(1.0f))
					[
						SAssignNew(WorldMapCanvas, SRanWorldMapCanvas)
						.OnMapClicked(FOnRanWorldMapClicked::CreateLambda([this, PC](const FVector2D& NormPos, const FRanWorldMapMarker* HitMarker, bool bHasMarker) {
							if (bHasMarker && HitMarker && HitMarker->Kind == ERanWorldMapMarkerKind::Gate)
							{
								PendingWarpGateID = HitMarker->GateID;
								PendingWarpDestMain = HitMarker->DestMain;
								PendingWarpDestSub = HitMarker->DestSub;
								PendingWarpLabel = HitMarker->Label;
								if (WorldMapGateConfirmBox.IsValid()) WorldMapGateConfirmBox->SetVisibility(EVisibility::Visible);
								if (WorldMapGateConfirmText.IsValid())
								{
									WorldMapGateConfirmText->SetText(FText::FromString(FString::Printf(TEXT("วาร์ปไปยัง: %s ?"), *PendingWarpLabel)));
								}
								return;
							}
							float TargetRanX = 0.0f, TargetRanZ = 0.0f;
							if (!FRanMapProjection::InverseNormalizedToRan(CurrentMapAxis, NormPos, TargetRanX, TargetRanZ))
							{
								TargetRanX = (NormPos.X * 5000.0f) - 2500.0f;
								TargetRanZ = ((1.0f - NormPos.Y) * 5000.0f) - 2500.0f;
							}
							float CurRanY = 0.0f;
							if (APawn* P = PC->GetPawn())
							{
								CurRanY = URanNetBridgeSubsystem::UnrealPosToRanPos(P->GetActorLocation()).Y;
							}
							MoveDestRanPos = FVector(TargetRanX, CurRanY, TargetRanZ);
							bHasMoveDest = true;
							const FVector TargetUE = URanNetBridgeSubsystem::RanPosToUnrealPos(MoveDestRanPos);
							if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(PC->GetPawn()))
							{
								RC->MoveToWorldLocation(TargetUE);
							}
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendMoveTo(MoveDestRanPos, 0);
							}
							const FIntPoint Map50 = FRanMapProjection::ToMap50Readout(CurrentMapAxis, TargetRanX, TargetRanZ);
							PC->AppendChatLine(FString::Printf(TEXT("[Map] Auto-Move -> Ran(%.0f, %.0f) | /50=(%d, %d)"), TargetRanX, TargetRanZ, Map50.X, Map50.Y), 6);
							RefreshWorldMapWindow(PC, false);
						}))
					]
				]
				// Right compact Friend Status + Map Legend sidebar
				+ SHorizontalBox::Slot().FillWidth(0.28f)
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 235)).Padding(FMargin(1.0f))
					[
						SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 17, 22, 235)).Padding(FMargin(4.0f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)
							[
								SAssignNew(WorldMapLegendText, STextBlock).Font(TinyFont)
								.Text(FText::FromString(TEXT("• ฟ้า: เรา | น้ำเงิน: ปาร์ตี้\n• เขียว: NPC | ชมพู: บอส\n• เทอควอยซ์: ประตูวาร์ป")))
								.ColorAndOpacity(FSlateColor(PwSRGB(195, 210, 225))).AutoWrapText(true)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 2)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 2)
								[
									SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เพื่อน (Friends)"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 120)))
								]
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
								[
									MakeCompactButton(PC, TEXT("รีเฟรช"), FOnClicked::CreateLambda([this, PC]() {
										if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
										{
											Net->SendReqFriendList();
										}
										RefreshFriendListUI(PC);
										return FReply::Handled();
									}), 18.0f)
								]
							]
							+ SVerticalBox::Slot().FillHeight(1.0f)
							[
								SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(WorldMapFriendListBox, SVerticalBox) ]
							]
						]
					]
				]
			]
			// Gate Warp Confirmation Banner (hidden until user clicks a Gate/Bus marker)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f, 6.0f, 5.0f)
			[
				SAssignNew(WorldMapGateConfirmBox, SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(PwSRGB(22, 34, 48, 240))
				.Padding(FMargin(6.0f, 4.0f))
				.Visibility(EVisibility::Collapsed)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SAssignNew(WorldMapGateConfirmText, STextBlock).Font(TinyFont).Text(FText::GetEmpty()).ColorAndOpacity(FSlateColor(PwSRGB(140, 255, 210)))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
					[
						MakeCompactButton(PC, TEXT("ยืนยันวาร์ป"), FOnClicked::CreateLambda([this, PC]() {
							if (PendingWarpGateID >= 0)
							{
								if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
								{
									if (Net->IsFieldConnected())
									{
										Net->SendGateOut(PendingWarpGateID, 0);
									}
									else if (PendingWarpDestMain >= 0)
									{
										PC->OnSettingsWarpMapClicked(PendingWarpDestMain);
									}
								}
							}
							if (WorldMapGateConfirmBox.IsValid()) WorldMapGateConfirmBox->SetVisibility(EVisibility::Collapsed);
							return FReply::Handled();
						}), 20.0f, true)
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakeCompactButton(PC, TEXT("ยกเลิก"), FOnClicked::CreateLambda([this]() {
							PendingWarpGateID = -1;
							if (WorldMapGateConfirmBox.IsValid()) WorldMapGateConfirmBox->SetVisibility(EVisibility::Collapsed);
							return FReply::Handled();
						}), 20.0f)
					]
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { PC->ToggleLargeMapWindow(); return FReply::Handled(); }))
	];

	// 9A. ITEMBANK_WINDOW [B] (292x456) — Authentic 5x10 Icon Grid (50 slots) + Click-to-Claim Modal
	SAssignNew(ItemBankWindowBox, SBox)
	.WidthOverride(292.0f)
	.HeightOverride(456.0f)
	[
		PC->MakeRanWindowFrame(TEXT("คลังไอเท็ม (Item Bank) [B]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 6.0f, 8.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SAssignNew(ItemBankStatusText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("Item Bank (5x10)"))).ColorAndOpacity(FSlateColor(PwSRGB(180, 225, 255)))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeCompactButton(PC, TEXT("รีเฟรช"), FOnClicked::CreateLambda([this, PC]() {
						if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							Net->SendGetChargedItemFromDB();
						}
						RefreshItemBankWindow(PC);
						return FReply::Handled();
					}), 20.0f)
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).Padding(6.0f, 2.0f, 6.0f, 6.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 17, 22, 235)).Padding(FMargin(5.0f))
					[
						SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(ChargedItemListBox, SVerticalBox) ]
					]
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() {
				PC->bItemBankOpen = false;
				bItemBankConfirmOpen = false;
				PC->RefreshUIState();
				return FReply::Handled();
			}))
	];

	// 9A-Modal. Item Bank Click-to-Claim Confirmation Modal
	SAssignNew(ItemBankConfirmBox, SBox)
	.WidthOverride(300.0f)
	[
		PC->MakeRanWindowFrame(TEXT("ยืนยันรับไอเท็ม (Item Bank)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 10.0f, 10.0f, 8.0f)
			[
				SAssignNew(ItemBankConfirmText, STextBlock).Font(BodyFont)
				.Text(FText::FromString(TEXT("ต้องการรับไอเท็มเข้ากระเป๋าใช่หรือไม่?")))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
				.AutoWrapText(true)
				.Justification(ETextJustify::Center)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 2.0f, 10.0f, 10.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)
				[
					MakeCompactButton(PC, TEXT("ยืนยันรับไอเท็ม"), FOnClicked::CreateLambda([this, PC]() {
						if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							if (!PendingClaimPurKey.IsEmpty())
							{
								Net->SendChargedItemGet(PendingClaimDwID, PendingClaimPurKey);
							}
						}
						bItemBankConfirmOpen = false;
						RefreshVisibility(PC);
						return FReply::Handled();
					}), 24.0f, true)
				]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(4, 0, 0, 0)
				[
					MakeCompactButton(PC, TEXT("ยกเลิก"), FOnClicked::CreateLambda([this, PC]() {
						bItemBankConfirmOpen = false;
						RefreshVisibility(PC);
						return FReply::Handled();
					}), 24.0f)
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() {
				bItemBankConfirmOpen = false;
				RefreshVisibility(PC);
				return FReply::Handled();
			}))
	];

	// 9B. ITEMSHOP_WINDOW [U] (320x360) — Item Mall & Preview
	SAssignNew(ItemShopWindowBox, SBox)
	.WidthOverride(320.0f)
	.HeightOverride(360.0f)
	[
		PC->MakeRanWindowFrame(TEXT("ร้านค้ามอลล์ (Item Shop) [U]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 6.0f, 8.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
				[
					SAssignNew(ParityMarketSearchBox, SEditableTextBox).Font(BodyFont).HintText(FText::FromString(TEXT("ค้นหาไอเท็มในร้านค้า...")))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeCompactButton(PC, TEXT("ค้นหา"), FOnClicked::CreateLambda([this, PC]() {
						const FString Q = ParityMarketSearchBox.IsValid() ? ParityMarketSearchBox->GetText().ToString().TrimStartAndEnd() : FString();
						if (ParityMarketSearchResultText.IsValid())
						{
							ParityMarketSearchResultText->SetText(FText::FromString(Q.IsEmpty() ? TEXT("แนะนำ: Astral Bike | Phoenix Wings | Grindstone") : FString::Printf(TEXT("ค้นหา '%s': พบใน Item Shop"), *Q)));
						}
						return FReply::Handled();
					}), 22.0f)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 0.0f, 8.0f, 4.0f)
			[
				SAssignNew(ParityMarketSearchResultText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เลือกพาหนะ ปีก สัตว์เลี้ยง หรือลองชุดเกราะ 3D"))).ColorAndOpacity(FSlateColor(PwSRGB(180, 225, 255))).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 2.0f)[ MakeCompactButton(PC, TEXT("ขี่มอเตอร์ไซค์ Astral Bike [V]"), FOnClicked::CreateUObject(PC, &ARanPlayerController::OnItemMallSelectClicked, 1)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 2.0f)[ MakeCompactButton(PC, TEXT("ขี่บอร์ด Hoverboard"), FOnClicked::CreateUObject(PC, &ARanPlayerController::OnItemMallSelectClicked, 2)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 2.0f)[ MakeCompactButton(PC, TEXT("สวม/ถอด ปีกฟีนิกซ์ (Wings)"), FOnClicked::CreateUObject(PC, &ARanPlayerController::OnItemMallSelectClicked, 3)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 2.0f)[ MakeCompactButton(PC, TEXT("เรียก/เก็บ สัตว์เลี้ยง (Pet Auto-Loot) [L]"), FOnClicked::CreateUObject(PC, &ARanPlayerController::OnItemMallSelectClicked, 4)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f, 8.0f, 6.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.25f).Padding(0, 0, 2, 0)[ MakeCompactButton(PC, TEXT("Dandy"), FOnClicked::CreateUObject(PC, &ARanPlayerController::OnTryArmorPresetClicked, 3)) ]
				+ SHorizontalBox::Slot().FillWidth(0.25f).Padding(1, 0)[ MakeCompactButton(PC, TEXT("School"), FOnClicked::CreateUObject(PC, &ARanPlayerController::OnTryArmorPresetClicked, 1)) ]
				+ SHorizontalBox::Slot().FillWidth(0.25f).Padding(1, 0)[ MakeCompactButton(PC, TEXT("10Y"), FOnClicked::CreateUObject(PC, &ARanPlayerController::OnTryArmorPresetClicked, 2)) ]
				+ SHorizontalBox::Slot().FillWidth(0.25f).Padding(2, 0, 0, 0)[ MakeCompactButton(PC, TEXT("ถอด"), FOnClicked::CreateUObject(PC, &ARanPlayerController::OnTryArmorPresetClicked, 0)) ]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { PC->bItemMallOpen = false; PC->RefreshUIState(); return FReply::Handled(); }))
	];

	// 10. GAME_MENU [Esc] (280x270) — Pure Production System Menu
	SAssignNew(GameMenuWindowBox, SBox)
	.WidthOverride(280.0f)
	[
		PC->MakeRanWindowFrame(TEXT("System Menu — UEZEST v4.9.4"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 8.0f, 10.0f, 4.0f)
			[
				SAssignNew(GameMenuStatusText, STextBlock).Font(TinyFont)
				.Text(FText::FromString(TEXT("UEZEST v4.9.4")))
				.ColorAndOpacity(FSlateColor(PwSRGB(255, 226, 130)))
				.Justification(ETextJustify::Center)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 3.0f)
			[
				MakeCompactButton(PC, TEXT("กลับเข้าสู่เกม (Resume)"), FOnClicked::CreateLambda([this, PC]() {
					PC->bGameMenuOpen = false;
					PC->RefreshUIState();
					return FReply::Handled();
				}), 24.0f, true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 3.0f)
			[
				MakeCompactButton(PC, TEXT("ตั้งค่าเกม (Game Settings) [O]"), FOnClicked::CreateLambda([this, PC]() {
					PC->bGameMenuOpen = false;
					PC->OpenSettingsToTab(0);
					return FReply::Handled();
				}), 24.0f)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 3.0f)
			[
				MakeCompactButton(PC, TEXT("ตั้งค่าปุ่ม (Key Setting)"), FOnClicked::CreateLambda([this, PC]() {
					PC->bGameMenuOpen = false;
					PC->OpenSettingsToTab(3);
					return FReply::Handled();
				}), 24.0f)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 3.0f)
			[
				MakeCompactButton(PC, TEXT("ระบบเสริม (Phase G Features)"), FOnClicked::CreateLambda([this, PC]() {
					PC->bGameMenuOpen = false;
					PC->RefreshUIState();
					if (PC->PhaseGWindows.IsValid()) PC->PhaseGWindows->ToggleFeatureHub(PC);
					return FReply::Handled();
				}), 24.0f, true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 3.0f)
			[
				MakeCompactButton(PC, TEXT("คู่มือการเล่น (Help) [H]"), FOnClicked::CreateLambda([this, PC]() {
					PC->bGameMenuOpen = false;
					PC->ToggleHelpWindow();
					return FReply::Handled();
				}), 24.0f)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 3.0f)
			[
				MakeCompactButton(PC, TEXT("เลือกตัวละคร (Character Select)"), FOnClicked::CreateLambda([this, PC]() {
					PC->bGameMenuOpen = false;
					PC->OnDisconnectClicked();
					return FReply::Handled();
				}), 24.0f)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 3.0f, 10.0f, 8.0f)
			[
				MakeCompactButton(PC, TEXT("ออกจากเกม (Exit Game)"), FOnClicked::CreateLambda([]() {
					FGenericPlatformMisc::RequestExit(false);
					return FReply::Handled();
				}), 24.0f)
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { PC->bGameMenuOpen = false; PC->RefreshUIState(); return FReply::Handled(); }))
	];

	// 11. INSPECT_WINDOW (P2P View Equipment, 340x430)
	SAssignNew(InspectWindowBox, SBox)
	.WidthOverride(340.0f)
	.HeightOverride(430.0f)
	[
		PC->MakeRanWindowFrame(TEXT("ตรวจสอบอุปกรณ์ตัวละคร (Inspect)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 6.0f, 8.0f, 2.0f)
			[
				SAssignNew(InspectHeaderText, STextBlock).Font(BodyFont).Text(FText::FromString(TEXT("-"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128))).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 2.0f, 8.0f, 4.0f)
			[
				SAssignNew(InspectStatsText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("-"))).ColorAndOpacity(FSlateColor(PwSRGB(195, 220, 245))).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f, 6.0f, 6.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 17, 22, 235)).Padding(FMargin(4.0f))
					[
						SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(InspectEquipListBox, SVerticalBox) ]
					]
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { CloseInspectWindow(PC); return FReply::Handled(); }))
	];

	// 12. FRIEND_INVITE_MODAL (Accept / Decline friend add lure)
	SAssignNew(FriendInviteBox, SBox)
	.WidthOverride(320.0f)
	[
		PC->MakeRanWindowFrame(TEXT("คำขอเป็นเพื่อน (Friend Request)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 10.0f, 10.0f, 8.0f)
			[
				SAssignNew(FriendInviteText, STextBlock).Font(BodyFont)
				.Text(FText::FromString(TEXT("ผู้เล่นต้องการเพิ่มคุณเป็นเพื่อน")))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
				.AutoWrapText(true)
				.Justification(ETextJustify::Center)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 2.0f, 10.0f, 10.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)
				[
					MakeCompactButton(PC, TEXT("ยอมรับ (Accept)"), FOnClicked::CreateLambda([this, PC]() {
						if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							Net->SendFriendAddAnswer(PendingFriendRequester, true);
						}
						CloseFriendInviteModal(PC);
						return FReply::Handled();
					}), 26.0f, true)
				]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(4, 0, 0, 0)
				[
					MakeCompactButton(PC, TEXT("ปฏิเสธ (Decline)"), FOnClicked::CreateLambda([this, PC]() {
						if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							Net->SendFriendAddAnswer(PendingFriendRequester, false);
						}
						CloseFriendInviteModal(PC);
						return FReply::Handled();
					}), 26.0f)
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() {
				if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
				{
					Net->SendFriendAddAnswer(PendingFriendRequester, false);
				}
				CloseFriendInviteModal(PC);
				return FReply::Handled();
			}))
	];

	// 13. FRIEND_WINDOW [F] (320x400) — Friends / Blocked Tabs, Online + Ch.%d, Add, Whisper, Del, Block
	TSharedRef<SHorizontalBox> FriendTabsRow = SNew(SHorizontalBox);
	const TCHAR* FriendTabLabels[2] = { TEXT("รายชื่อเพื่อน"), TEXT("รายชื่อบล็อก") };
	for (int32 ft = 0; ft < 2; ++ft)
	{
		FriendTabsRow->AddSlot().FillWidth(0.5f).Padding(1.0f, 0.0f)
		[
			SAssignNew(FriendTabBorders[ft], SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(ft == 0 ? PwSRGB(212, 215, 220, 245) : PwSRGB(34, 38, 44, 235))
			[
				SNew(SButton)
				.ButtonStyle(&PC->SlotButtonStyle)
				.ButtonColorAndOpacity(FLinearColor(1, 1, 1, 0))
				.OnClicked(FOnClicked::CreateLambda([this, PC, ft]() {
					ActiveFriendTab = ft;
					SelectedFriendName.Empty();
					RefreshFriendWindow(PC);
					return FReply::Handled();
				}))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.ContentPadding(FMargin(4.0f, 3.0f))
				[
					SAssignNew(FriendTabTexts[ft], STextBlock).Font(TinyFont).Text(FText::FromString(FriendTabLabels[ft]))
					.ColorAndOpacity(FSlateColor(ft == 0 ? PwSRGB(14, 14, 18) : PwSRGB(220, 224, 230)))
				]
			]
		];
	}

	SAssignNew(FriendWindowBox, SBox)
	.WidthOverride(320.0f)
	.HeightOverride(400.0f)
	[
		PC->MakeRanWindowFrame(TEXT("เพื่อน (Friends) [F]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f, 6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)[ FriendTabsRow ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
				[
					MakeCompactButton(PC, TEXT("รีเฟรช"), FOnClicked::CreateLambda([this, PC]() {
						if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							Net->SendReqFriendList();
						}
						RefreshFriendWindow(PC);
						return FReply::Handled();
					}), 20.0f)
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 17, 22, 235)).Padding(FMargin(4.0f))
					[
						SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(FriendListBox, SVerticalBox) ]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SAssignNew(FriendStatusText, STextBlock).Font(TinyFont)
				.Text(FText::FromString(TEXT("คลิกเลือกรายชื่อเพื่อนเพื่อกระซิบ บล็อก หรือลบ")))
				.ColorAndOpacity(FSlateColor(PwSRGB(175, 210, 240)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
				[
					SAssignNew(FriendAddInputBox, SEditableTextBox).Font(TinyFont).HintText(FText::FromString(TEXT("ชื่อตัวละคร...")))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeCompactButton(PC, TEXT("เพิ่มเพื่อน"), FOnClicked::CreateLambda([this, PC]() {
						const FString TargetName = FriendAddInputBox.IsValid() ? FriendAddInputBox->GetText().ToString().TrimStartAndEnd() : FString();
						if (!TargetName.IsEmpty())
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendFriendAdd(TargetName);
							}
							if (FriendStatusText.IsValid())
							{
								FriendStatusText->SetText(FText::FromString(FString::Printf(TEXT("ส่งคำขอเป็นเพื่อนถึง '%s' แล้ว"), *TargetName)));
							}
							if (FriendAddInputBox.IsValid()) FriendAddInputBox->SetText(FText::GetEmpty());
						}
						return FReply::Handled();
					}), 22.0f, true)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f, 6.0f, 6.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.34f).Padding(0, 0, 2, 0)
				[
					MakeCompactButton(PC, TEXT("กระซิบ"), FOnClicked::CreateLambda([this, PC]() {
						if (!SelectedFriendName.IsEmpty() && ActiveFriendTab == 0)
						{
							FocusWhisperChat(PC, SelectedFriendName);
						}
						return FReply::Handled();
					}), 22.0f, true)
				]
				+ SHorizontalBox::Slot().FillWidth(0.34f).Padding(1, 0)
				[
					MakeCompactButton(PC, TEXT("บล็อก/ปลด"), FOnClicked::CreateLambda([this, PC]() {
						if (!SelectedFriendName.IsEmpty())
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								const bool bWantBlock = (ActiveFriendTab == 0);
								Net->SendFriendBlock(SelectedFriendName, bWantBlock);
							}
						}
						return FReply::Handled();
					}), 22.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(0.32f).Padding(2, 0, 0, 0)
				[
					MakeCompactButton(PC, TEXT("ลบเพื่อน"), FOnClicked::CreateLambda([this, PC]() {
						if (!SelectedFriendName.IsEmpty())
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendFriendDel(SelectedFriendName);
							}
						}
						return FReply::Handled();
					}), 22.0f)
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { CloseFriendWindow(PC); return FReply::Handled(); }))
	];

	// 14. PARTY_WINDOW [P] (390x460) — Party ID, Member List (Lv, Class, Map, HP/MP), Actions & Options
	SAssignNew(PartyWindowBox, SBox)
	.WidthOverride(390.0f)
	.HeightOverride(460.0f)
	[
		PC->MakeRanWindowFrame(TEXT("ปาร์ตี้ (Party) [P]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 5.0f, 8.0f, 2.0f)
			[
				SAssignNew(PartyHeaderText, STextBlock).Font(TinyFont)
				.Text(FText::FromString(TEXT("สถานะ: ยังไม่ได้เข้าร่วมปาร์ตี้")))
				.ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SAssignNew(PartyInviteInlineBox, SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(PwSRGB(28, 42, 62, 235))
				.Padding(FMargin(6.0f, 4.0f))
				.Visibility(EVisibility::Collapsed)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SAssignNew(PartyInviteInlineText, STextBlock).Font(TinyFont).Text(FText::GetEmpty()).ColorAndOpacity(FSlateColor(PwSRGB(145, 240, 255)))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 2, 0)
					[
						MakeCompactButton(PC, TEXT("รับ"), FOnClicked::CreateUObject(PC, &ARanPlayerController::OnPartyAcceptClicked), 18.0f, true)
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakeCompactButton(PC, TEXT("ปฏิเสธ"), FOnClicked::CreateUObject(PC, &ARanPlayerController::OnPartyDeclineClicked), 18.0f)
					]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 17, 22, 235)).Padding(FMargin(4.0f))
					[
						SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(PartyMemberListBox, SVerticalBox) ]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.24f).Padding(0, 0, 2, 0)
				[
					MakeCompactButton(PC, TEXT("กระซิบ"), FOnClicked::CreateLambda([this, PC]() {
						if (SelectedPartyMemberGaeaID > 0 && SelectedPartyMemberGaeaID != PC->CurrentGaeaID)
						{
							FString TargetMemberName;
							if (const FRanPartyMemberInfo* Found = PC->PartyMembers.Find(SelectedPartyMemberGaeaID))
							{
								TargetMemberName = Found->MemberName;
							}
							if (TargetMemberName.IsEmpty())
							{
								if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
								{
									for (const FRanPartyMemberInfo& M : Net->GetCachedPartyMembers())
									{
										if (M.GaeaID == SelectedPartyMemberGaeaID && !M.MemberName.IsEmpty())
										{
											TargetMemberName = M.MemberName;
											break;
										}
									}
								}
							}
							if (!TargetMemberName.IsEmpty())
							{
								FocusWhisperChat(PC, TargetMemberName);
							}
						}
						return FReply::Handled();
					}), 20.0f, true)
				]
				+ SHorizontalBox::Slot().FillWidth(0.28f).Padding(1, 0)
				[
					SAssignNew(PartyTransferLeaderBtnBox, SBox)
					[
						MakeCompactButton(PC, TEXT("ตั้งหัวหน้า"), FOnClicked::CreateLambda([this, PC]() {
							if (SelectedPartyMemberGaeaID > 0 && SelectedPartyMemberGaeaID != PC->CurrentGaeaID)
							{
								PC->OnPartyTransferLeaderClicked(SelectedPartyMemberGaeaID);
							}
							return FReply::Handled();
						}), 20.0f)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(0.22f).Padding(1, 0)
				[
					SAssignNew(PartyKickMemberBtnBox, SBox)
					[
						MakeCompactButton(PC, TEXT("เตะ"), FOnClicked::CreateLambda([this, PC]() {
							if (SelectedPartyMemberGaeaID > 0 && SelectedPartyMemberGaeaID != PC->CurrentGaeaID)
							{
								PC->OnPartyKickMemberClicked(SelectedPartyMemberGaeaID);
							}
							return FReply::Handled();
						}), 20.0f)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(0.26f).Padding(2, 0, 0, 0)
				[
					MakeCompactButton(PC, TEXT("ออกปาร์ตี้"), FOnClicked::CreateUObject(PC, &ARanPlayerController::OnPartyLeaveClicked), 20.0f)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 3.0f, 6.0f, 6.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(56, 62, 74, 225)).Padding(FMargin(1.0f))
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(16, 20, 28, 235)).Padding(FMargin(6.0f, 4.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)
						[
							SAssignNew(PartyOptionSummaryText, STextBlock).Font(TinyFont)
							.Text(FText::FromString(TEXT("ไอเท็ม: ผู้สังหาร | เงิน: ผู้สังหาร | สาธารณะ")))
							.ColorAndOpacity(FSlateColor(PwSRGB(175, 225, 255)))
							.AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(PartyLeaderOptionsBox, SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 1)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
								[
									SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ไอเท็ม:"))).ColorAndOpacity(FSlateColor(PwSRGB(220, 228, 240)))
								]
								+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)
								[
									SNew(SBox).HeightOverride(20.0f)
									[
										SNew(SButton).ButtonStyle(&PC->RanButtonStyle).ContentPadding(FMargin(4.0f, 1.0f))
										.OnClicked(FOnClicked::CreateLambda([this, PC]() {
											EditPartyItemOpt = (EditPartyItemOpt + 1) % 4;
											RefreshPartyWindow(PC);
											return FReply::Handled();
										}))
										.HAlign(HAlign_Center).VAlign(VAlign_Center)
										[
											SAssignNew(PartyItemOptText, STextBlock).Font(TinyFont).Text(FText::FromString(GetPartyItemOptLabel(0))).ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128)))
										]
									]
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
								[
									SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เงิน:"))).ColorAndOpacity(FSlateColor(PwSRGB(220, 228, 240)))
								]
								+ SHorizontalBox::Slot().FillWidth(0.5f)
								[
									SNew(SBox).HeightOverride(20.0f)
									[
										SNew(SButton).ButtonStyle(&PC->RanButtonStyle).ContentPadding(FMargin(4.0f, 1.0f))
										.OnClicked(FOnClicked::CreateLambda([this, PC]() {
											EditPartyMoneyOpt = (EditPartyMoneyOpt + 1) % 4;
											RefreshPartyWindow(PC);
											return FReply::Handled();
										}))
										.HAlign(HAlign_Center).VAlign(VAlign_Center)
										[
											SAssignNew(PartyMoneyOptText, STextBlock).Font(TinyFont).Text(FText::FromString(GetPartyMoneyOptLabel(0))).ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128)))
										]
									]
								]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(0, 0, 4, 0)
								[
									SNew(SBox).HeightOverride(20.0f)
									[
										SNew(SButton).ButtonStyle(&PC->RanButtonStyle).ContentPadding(FMargin(4.0f, 1.0f))
										.OnClicked(FOnClicked::CreateLambda([this, PC]() {
											bEditPartyPrivate = !bEditPartyPrivate;
											RefreshPartyWindow(PC);
											return FReply::Handled();
										}))
										.HAlign(HAlign_Center).VAlign(VAlign_Center)
										[
											SAssignNew(PartyPrivateToggleText, STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ส่วนตัว: ปิด"))).ColorAndOpacity(FSlateColor(FLinearColor::White))
										]
									]
								]
								+ SHorizontalBox::Slot().FillWidth(0.55f)
								[
									MakeCompactButton(PC, TEXT("บันทึกการตั้งค่า"), FOnClicked::CreateLambda([this, PC]() {
										if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
										{
											Net->SendPartyChangeOption(EditPartyItemOpt, EditPartyMoneyOpt, bEditPartyPrivate);
										}
										return FReply::Handled();
									}), 20.0f, true)
								]
							]
						]
					]
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { ClosePartyWindow(PC); return FReply::Handled(); }))
	];

	// 15. BUSSTATION_WINDOW (EM_BUSSTATION)
	SAssignNew(BusWindowBox, SBox)
	.WidthOverride(340.0f)
	.HeightOverride(430.0f)
	[
		PC->MakeRanWindowFrame(TEXT("สถานีรถบัส (Bus Station)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 6.0f, 8.0f, 2.0f)
			[
				SAssignNew(BusHeaderText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("เลือกสถานีปลายทาง")))
				.ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 0.0f, 8.0f, 4.0f)
			[
				SAssignNew(BusTicketText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("ตั๋วรถบัส (Bus Ticket): 0 ใบ")))
				.ColorAndOpacity(FSlateColor(PwSRGB(145, 245, 175)))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 17, 22, 235)).Padding(FMargin(5.0f))
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(BusStopListBox, SVerticalBox)
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f, 8.0f, 2.0f)
			[
				SAssignNew(BusStatusText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("เลือกสถานีปลายทางแล้วกด เดินทาง (Take Bus)")))
				.ColorAndOpacity(FSlateColor(PwSRGB(190, 205, 225)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f, 8.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.62f).Padding(0, 0, 4, 0)
				[
					MakeCompactButton(PC, TEXT("เดินทาง (Take Bus)"), FOnClicked::CreateLambda([this, PC]() {
						if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							if (CachedBusStops.IsValidIndex(SelectedBusStopIdx))
							{
								const FRanTransportStop& Stop = CachedBusStops[SelectedBusStopIdx];
								const int32 Tickets = CountBusTicketsInInventory(PC);
								const bool bSent = Net->SendBusRequest(BusNpcGlobID, Stop.LinkID);
								if (BusStatusText.IsValid())
								{
									BusStatusText->SetText(FText::FromString(bSent
										? FString::Printf(TEXT("กำลังออกเดินทางไป %s - %s (ตั๋ว %d ใบ)..."), *Stop.MapName, *Stop.StopName, Tickets)
										: TEXT("ไม่สามารถส่งคำขอขึ้นรถบัสได้ (ตรวจสอบการเชื่อมต่อ/NPC)")));
								}
							}
							else if (BusStatusText.IsValid())
							{
								BusStatusText->SetText(FText::FromString(TEXT("กรุณาเลือกสถานีปลายทางก่อนเดินทาง")));
							}
						}
						return FReply::Handled();
					}), 26.0f, true)
				]
				+ SHorizontalBox::Slot().FillWidth(0.38f)
				[
					MakeCompactButton(PC, TEXT("ปิด"), FOnClicked::CreateLambda([this, PC]() {
						CloseBusWindow(PC);
						return FReply::Handled();
					}), 26.0f, false)
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { CloseBusWindow(PC); return FReply::Handled(); }))
	];

	// 16. TAXI_WINDOW (ITEM_TAXI_CARD == 54)
	SAssignNew(TaxiWindowBox, SBox)
	.WidthOverride(360.0f)
	.HeightOverride(450.0f)
	[
		PC->MakeRanWindowFrame(TEXT("การ์ดเรียกแท็กซี่ (Taxi Service)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 6.0f, 8.0f, 2.0f)
			[
				SAssignNew(TaxiHeaderText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("เลือกจุดหมายปลายทาง")))
				.ColorAndOpacity(FSlateColor(PwSRGB(255, 228, 128)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 0.0f, 8.0f, 4.0f)
			[
				SAssignNew(TaxiFareSummaryText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("ค่าบริการพื้นฐาน: 8,000 Gold")))
				.ColorAndOpacity(FSlateColor(PwSRGB(145, 235, 255)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(68, 72, 80, 230)).Padding(FMargin(1.0f))
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 17, 22, 235)).Padding(FMargin(5.0f))
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(TaxiStopListBox, SVerticalBox)
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f, 8.0f, 2.0f)
			[
				SAssignNew(TaxiStatusText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("เลือกจุดหมายแล้วกด เรียกแท็กซี่ (Go)")))
				.ColorAndOpacity(FSlateColor(PwSRGB(190, 205, 225)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f, 8.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.62f).Padding(0, 0, 4, 0)
				[
					MakeCompactButton(PC, TEXT("เรียกแท็กซี่ (Go)"), FOnClicked::CreateLambda([this, PC]() {
						if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							if (CachedTaxiStops.IsValidIndex(SelectedTaxiStopIdx))
							{
								const FRanTransportStop& Stop = CachedTaxiStops[SelectedTaxiStopIdx];
								const FVector PlayerRanPos = PC->GetPawn()
									? URanNetBridgeSubsystem::UnrealPosToRanPos(PC->GetPawn()->GetActorLocation())
									: Net->GetLastRanWorldPos();
								const bool bSent = Net->SendTaxiRequest(TaxiInvenPosX, TaxiInvenPosY, Stop.TaxiMapIdx, Stop.TaxiStopIdx, PlayerRanPos);
								if (TaxiStatusText.IsValid())
								{
									TaxiStatusText->SetText(FText::FromString(bSent
										? FString::Printf(TEXT("กำลังเรียกแท็กซี่ไปยัง %s - %s..."), *Stop.MapName, *Stop.StopName)
										: TEXT("ไม่สามารถเรียกแท็กซี่ได้ (ตรวจสอบการเชื่อมต่อหรือการ์ดแท็กซี่)")));
								}
							}
							else if (TaxiStatusText.IsValid())
							{
								TaxiStatusText->SetText(FText::FromString(TEXT("กรุณาเลือกจุดหมายปลายทางก่อน")));
							}
						}
						return FReply::Handled();
					}), 26.0f, true)
				]
				+ SHorizontalBox::Slot().FillWidth(0.38f)
				[
					MakeCompactButton(PC, TEXT("ปิด"), FOnClicked::CreateLambda([this, PC]() {
						CloseTaxiWindow(PC);
						return FReply::Handled();
					}), 26.0f, false)
				]
			],
			true,
			FOnClicked::CreateLambda([this, PC]() { CloseTaxiWindow(PC); return FReply::Handled(); }))
	];

	// Attach all parity windows at non-overlapping slots for 1280x720 & 1920x1080
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(68.0f, 0.0f, 0.0f, 22.0f)[ DialogueWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(430.0f, 36.0f, 0.0f, 0.0f)[ MarketWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(430.0f, 36.0f, 0.0f, 0.0f)[ NpcShopWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(430.0f, 36.0f, 0.0f, 0.0f)[ NpcExchangeWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(64.0f, 0.0f, 0.0f, 22.0f)[ QuestWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(64.0f, 0.0f, 0.0f, 22.0f)[ WorldMapWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.0f, 52.0f, 16.0f, 0.0f)[ ItemBankWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.0f, 52.0f, 320.0f, 0.0f)[ ItemShopWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.0f, 0.0f, 320.0f, 22.0f)[ FriendWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(64.0f, 0.0f, 0.0f, 22.0f)[ PartyWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.0f, 0.0f, 180.0f, 0.0f)[ GrindWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ SplitStackModalBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ ItemBankConfirmBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ GameMenuWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ InspectWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ FriendInviteBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ BusWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ TaxiWindowBox.ToSharedRef() ];

	if (PC->UIPhase == 2)
	{
		if (PC->bNpcDialogOpen) RefreshDialogueUI(PC);
		if (PC->bShopOpen) RefreshMarketUI(PC);
		if (PC->bNpcShopOpen) RefreshNpcShopUI(PC);
		if (PC->bNpcExchangeOpen) RefreshNpcExchangeUI(PC);
		if (bSplitModalOpen) RefreshSplitModalUI(PC);
		if (bInspectWindowOpen) ShowInspectWindow(PC, CachedInspectInfo);
		if (bFriendWindowOpen) RefreshFriendWindow(PC);
		if (bPartyWindowOpen) RefreshPartyWindow(PC);
		if (bBusWindowOpen) RefreshBusWindow(PC);
		if (bTaxiWindowOpen) RefreshTaxiWindow(PC);
		if (PC->bItemBankOpen) RefreshItemBankWindow(PC);
		if (bFriendInviteOpen && FriendInviteText.IsValid())
		{
			FriendInviteText->SetText(FText::FromString(FString::Printf(TEXT("ผู้เล่น '%s' ต้องการเพิ่มคุณเป็นเพื่อน"), *PendingFriendRequester)));
		}
		if (PC->bGameMenuOpen && GameMenuStatusText.IsValid())
		{
			GameMenuStatusText->SetText(FText::FromString(FString::Printf(TEXT("UEZEST v4.9.4  |  %s"),
				*URanNetBridgeSubsystem::GetRanMapName(PC->CurrentMapMain, PC->CurrentMapSub))));
		}
	}
}

void FRanParityWindows::RefreshVisibility(ARanPlayerController* PC)
{
	if (!PC) return;
	const bool bInWorld = (PC->UIPhase == 2);
	if (DialogueWindowBox.IsValid()) DialogueWindowBox->SetVisibility((bInWorld && PC->bNpcDialogOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (MarketWindowBox.IsValid()) MarketWindowBox->SetVisibility((bInWorld && PC->bShopOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (NpcShopWindowBox.IsValid()) NpcShopWindowBox->SetVisibility((bInWorld && PC->bNpcShopOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (NpcExchangeWindowBox.IsValid()) NpcExchangeWindowBox->SetVisibility((bInWorld && PC->bNpcExchangeOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (QuestWindowBox.IsValid()) QuestWindowBox->SetVisibility((bInWorld && PC->bQuestWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (WorldMapWindowBox.IsValid()) WorldMapWindowBox->SetVisibility((bInWorld && PC->bLargeMapOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (!(bInWorld && PC->bLargeMapOpen))
	{
		bFriendListBuiltForMapOpen = false;
	}
	if (ItemBankWindowBox.IsValid()) ItemBankWindowBox->SetVisibility((bInWorld && PC->bItemBankOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ItemBankConfirmBox.IsValid()) ItemBankConfirmBox->SetVisibility((bInWorld && PC->bItemBankOpen && bItemBankConfirmOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ItemShopWindowBox.IsValid())
	{
		URanNetBridgeSubsystem* VisNet = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		const bool bConnectedLive = (VisNet && VisNet->IsConnected());
		const bool bAllowOfflineCheatShop = !bConnectedLive || PC->IsDevToolsEnabled();
		ItemShopWindowBox->SetVisibility((bInWorld && PC->bItemMallOpen && bAllowOfflineCheatShop) ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (GrindWindowBox.IsValid()) GrindWindowBox->SetVisibility((bInWorld && PC->bUpgradeWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (SplitStackModalBox.IsValid()) SplitStackModalBox->SetVisibility((bInWorld && PC->bInventoryOpen && bSplitModalOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (GameMenuWindowBox.IsValid()) GameMenuWindowBox->SetVisibility((bInWorld && PC->bGameMenuOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (InspectWindowBox.IsValid()) InspectWindowBox->SetVisibility((bInWorld && bInspectWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (FriendInviteBox.IsValid()) FriendInviteBox->SetVisibility((bInWorld && bFriendInviteOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (FriendWindowBox.IsValid()) FriendWindowBox->SetVisibility((bInWorld && bFriendWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (PartyWindowBox.IsValid()) PartyWindowBox->SetVisibility((bInWorld && bPartyWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (BusWindowBox.IsValid()) BusWindowBox->SetVisibility((bInWorld && bBusWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (TaxiWindowBox.IsValid()) TaxiWindowBox->SetVisibility((bInWorld && bTaxiWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
}

void FRanParityWindows::Tick(ARanPlayerController* PC, float DeltaTime)
{
	if (!PC || PC->UIPhase != 2) return;

	// Live world map coordinate readout on hover
	if (PC->bLargeMapOpen && WorldMapCanvas.IsValid() && WorldMapCoordsText.IsValid())
	{
		if (const FRanWorldMapMarker* HM = WorldMapCanvas->GetHoveredMarker())
		{
			const FIntPoint M50 = FRanMapProjection::ToMap50Readout(CurrentMapAxis, HM->RanPos.X, HM->RanPos.Z);
			WorldMapCoordsText->SetText(FText::FromString(FString::Printf(TEXT("%s (%d, %d)"), *HM->Label, M50.X, M50.Y)));
		}
		else if (WorldMapCanvas->IsHovering())
		{
			float RX = 0.0f, RZ = 0.0f;
			if (FRanMapProjection::InverseNormalizedToRan(CurrentMapAxis, WorldMapCanvas->GetHoveredNormalized(), RX, RZ))
			{
				const FIntPoint M50 = FRanMapProjection::ToMap50Readout(CurrentMapAxis, RX, RZ);
				WorldMapCoordsText->SetText(FText::FromString(FString::Printf(TEXT("Cursor: %d, %d"), M50.X, M50.Y)));
			}
		}
	}

	if (!bTestPanelsExecuted && (FParse::Param(FCommandLine::Get(), TEXT("RanTestPanels")) || FParse::Param(FCommandLine::Get(), TEXT("RanTestShopNpc"))))
	{
		TestPanelsDelay += DeltaTime;
		if (TestPanelsDelay >= 2.2f)
		{
			bTestPanelsExecuted = true;
			RunTestPanelsCommand(PC);
		}
	}
}

// ============================================================================
// DIALOGUE_WINDOW + MARKET_WINDOW + NPCSHOP_WINDOW + NPC_ITEM_EXCHANGE_WINDOW
// ============================================================================

void FRanParityWindows::OpenDialogueForNpc(ARanPlayerController* PC, const FString& NpcName, int32 NpcGlobID, int32 NpcMainID, int32 NpcSubID)
{
	if (!PC) return;
	ActiveNpcName = NpcName;
	ActiveNpcGlobID = NpcGlobID;
	ActiveNpcMainID = NpcMainID;
	ActiveNpcSubID = NpcSubID;
	ActiveTalkFile.Empty();
	ActiveDialogID = 1;

	if (ActiveNpcMainID < 0 && NpcGlobID > 0)
	{
		if (const auto* CrowEnt = PC->SpawnedCrows.Find(NpcGlobID))
		{
			ActiveNpcMainID = CrowEnt->NativeMainID;
			ActiveNpcSubID = CrowEnt->NativeSubID;
		}
	}

	if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (ActiveNpcMainID >= 0)
		{
			FRanCrowSaleMeta Meta;
			if (Net->GetCrowSaleData(ActiveNpcMainID, ActiveNpcSubID, Meta))
			{
				ActiveTalkFile = Meta.TalkFile;
			}
			const FString RegName = Net->GetCrowName(ActiveNpcMainID, ActiveNpcSubID);
			if (!RegName.IsEmpty() && !RegName.StartsWith(TEXT("NPC/Mob")))
			{
				ActiveNpcName = RegName;
			}
		}
	}

	PC->bNpcDialogOpen = true;
	RefreshDialogueUI(PC);
	PC->RefreshUIState();
}

void FRanParityWindows::RefreshDialogueUI(ARanPlayerController* PC)
{
	if (!PC) return;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);

	if (DialogueNpcHeaderText.IsValid())
	{
		DialogueNpcHeaderText->SetText(FText::FromString(PC->IsDevToolsEnabled()
			? FString::Printf(TEXT("%s  [%d, %d]"), *ActiveNpcName, ActiveNpcMainID, ActiveNpcSubID)
			: ActiveNpcName));
	}

	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	bool bHasPage = false;
	if (Net && !ActiveTalkFile.IsEmpty())
	{
		bHasPage = Net->GetNpcDialoguePage(ActiveTalkFile, ActiveDialogID, CurrentDialoguePage);
	}

	if (DialogueQuestionText.IsValid())
	{
		if (bHasPage && !CurrentDialoguePage.TalkText.IsEmpty())
		{
			DialogueQuestionText->SetText(FText::FromString(CurrentDialoguePage.TalkText.Replace(TEXT("\\n"), TEXT("\n"))));
		}
		else
		{
			DialogueQuestionText->SetText(FText::FromString(FString::Printf(TEXT("สวัสดี! ข้าคือ %s\nต้องการรับบริการด้านใด?"), *ActiveNpcName)));
		}
	}

	if (!DialogueAnswersListBox.IsValid()) return;
	DialogueAnswersListBox->ClearChildren();
	LastRenderedDialogueAnswers = 0;

	if (bHasPage && CurrentDialoguePage.Answers.Num() > 0)
	{
		for (int32 i = 0; i < CurrentDialoguePage.Answers.Num(); ++i)
		{
			const FRanNpcTalkAnswer& Ans = CurrentDialoguePage.Answers[i];
			const FString Label = Ans.AnswerText.IsEmpty() ? FString::Printf(TEXT("หัวข้อ #%d"), i + 1) : Ans.AnswerText;
			TSharedPtr<FSlateBrush> TopicIcon = GetDialogueTopicIcon(PC, Ans.ActionType, Ans.ActionNo);

			FLinearColor TextCol = PwSRGB(238, 224, 185);
			if (Ans.ActionType == 3 || Ans.ActionType == 4) TextCol = PwSRGB(125, 240, 255);
			else if (Ans.ActionType == 2 && (Ans.ActionNo == 1 || Ans.ActionNo == 29 || Ans.ActionNo == 30)) TextCol = PwSRGB(255, 224, 110);

			TSharedRef<SButton> RowBtn = SNew(SButton)
				.ButtonStyle(&PC->SlotButtonStyle)
				.OnClicked(FOnClicked::CreateLambda([this, PC, i]() {
					OnDialogueAnswerClicked(PC, i);
					return FReply::Handled();
				}))
				.ContentPadding(FMargin(5.0f, 4.0f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
					[
						SNew(SBox).WidthOverride(14.0f).HeightOverride(14.0f)
						[
							TopicIcon.IsValid()
							? StaticCastSharedRef<SWidget>(SNew(SImage).Image(TopicIcon.Get()))
							: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(TextCol))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(TinyFont).Text(FText::FromString(Label)).ColorAndOpacity(FSlateColor(TextCol)).AutoWrapText(true)
					]
				];

			if (Ans.ActionType == 3 && Net)
			{
				TArray<FString> QParts;
				ParseMultiDelimitedList(Ans.QuestStartIDs, QParts);
				if (QParts.Num() > 0)
				{
					FRanQuestMeta QMeta;
					if (Net->GetQuestMeta(FCString::Atoi(*QParts[0]), QMeta))
					{
						RowBtn->SetToolTipText(FText::FromString(FString::Printf(TEXT("[Quest] %s\nReward: %lld EXP | %lld Gold"), *QMeta.Title, QMeta.RewardExp, QMeta.RewardMoney)));
					}
				}
			}

			DialogueAnswersListBox->AddSlot().AutoHeight().Padding(0, 1)[ RowBtn ];
			LastRenderedDialogueAnswers++;
		}
	}

	// Add authentic fallback shortcuts if NPC has sale/exchange/shop data or no .ntk entries
	FRanCrowSaleMeta SaleMeta;
	const bool bHasSaleMeta = (Net && ActiveNpcMainID >= 0 && Net->GetCrowSaleData(ActiveNpcMainID, ActiveNpcSubID, SaleMeta));
	if (!bHasPage || CurrentDialoguePage.Answers.Num() == 0)
	{
		if (bHasSaleMeta && SaleMeta.CrowSaleItems.Num() > 0)
		{
			TSharedPtr<FSlateBrush> Icon = GetDialogueTopicIcon(PC, 2, 1);
			DialogueAnswersListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SButton).ButtonStyle(&PC->SlotButtonStyle).ContentPadding(FMargin(5, 4))
				.OnClicked(FOnClicked::CreateLambda([this, PC]() { OpenMarketForNpc(PC, ActiveNpcMainID, ActiveNpcSubID, ActiveNpcGlobID); return FReply::Handled(); }))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[ SNew(SBox).WidthOverride(14).HeightOverride(14)[ Icon.IsValid() ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Icon.Get())) : SNullWidget::NullWidget ] ]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เปิดร้านค้า (CrowSale Market)"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 110))) ]
				]
			];
			LastRenderedDialogueAnswers++;
		}
		if (bHasSaleMeta && SaleMeta.NpcShopItems.Num() > 0)
		{
			TSharedPtr<FSlateBrush> Icon = GetDialogueTopicIcon(PC, 2, 29);
			DialogueAnswersListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SButton).ButtonStyle(&PC->SlotButtonStyle).ContentPadding(FMargin(5, 4))
				.OnClicked(FOnClicked::CreateLambda([this, PC]() { OpenNpcShopForNpc(PC, ActiveNpcMainID, ActiveNpcSubID); return FReply::Handled(); }))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[ SNew(SBox).WidthOverride(14).HeightOverride(14)[ Icon.IsValid() ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Icon.Get())) : SNullWidget::NullWidget ] ]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เปิดร้านค้าพิเศษ (NPC Shop)"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 110))) ]
				]
			];
			LastRenderedDialogueAnswers++;
		}
		if (bHasSaleMeta && SaleMeta.ExchangeRecipes.Num() > 0)
		{
			TSharedPtr<FSlateBrush> Icon = GetDialogueTopicIcon(PC, 2, 30);
			DialogueAnswersListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SButton).ButtonStyle(&PC->SlotButtonStyle).ContentPadding(FMargin(5, 4))
				.OnClicked(FOnClicked::CreateLambda([this, PC]() { OpenExchangeForNpc(PC, ActiveNpcMainID, ActiveNpcSubID); return FReply::Handled(); }))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[ SNew(SBox).WidthOverride(14).HeightOverride(14)[ Icon.IsValid() ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Icon.Get())) : SNullWidget::NullWidget ] ]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("แลกเปลี่ยนไอเท็ม (Item Exchange)"))).ColorAndOpacity(FSlateColor(PwSRGB(140, 245, 195))) ]
				]
			];
			LastRenderedDialogueAnswers++;
		}
		if (LastRenderedDialogueAnswers == 0)
		{
			DialogueAnswersListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				MakeCompactButton(PC, TEXT("สนทนาจบ (Close)"), FOnClicked::CreateLambda([this, PC]() { CloseAllNpcShopWindows(PC); return FReply::Handled(); }), 22.0f)
			];
		}
	}
}

void FRanParityWindows::OnDialogueAnswerClicked(ARanPlayerController* PC, int32 AnswerIndex)
{
	if (!PC || !CurrentDialoguePage.Answers.IsValidIndex(AnswerIndex)) return;
	const FRanNpcTalkAnswer& Ans = CurrentDialoguePage.Answers[AnswerIndex];
	PC->PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);

	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	if (Ans.ActionType == 1) // EM_PAGE_MOVE
	{
		ActiveDialogID = Ans.ActionNo;
		RefreshDialogueUI(PC);
		return;
	}
	if (Ans.ActionType == 3) // EM_QUEST_START
	{
		if (Net)
		{
			TArray<FString> QParts;
			ParseMultiDelimitedList(Ans.QuestStartIDs, QParts);
			for (const FString& QP : QParts)
			{
				const int32 QID = FCString::Atoi(*QP);
				if (QID >= 0)
				{
					Net->SendQuestStart(ActiveNpcGlobID, Ans.GlobID, QID);
					PC->PlayRanSfx(TEXT("SFX_Ran_Quest_Accept"), 0.75f);
					UE_LOG(LogTemp, Log, TEXT("[Quest] SendQuestStart NPC=%d Talk=%d Quest=%d"), ActiveNpcGlobID, Ans.GlobID, QID);
				}
			}
		}
		if (Ans.ActionNo > 0)
		{
			ActiveDialogID = Ans.ActionNo;
			RefreshDialogueUI(PC);
		}
		return;
	}
	if (Ans.ActionType == 4) // EM_QUEST_STEP
	{
		const int32 QID = (Ans.ActionParam1 >= 0) ? Ans.ActionParam1 : Ans.QuestStepID;
		if (Net && QID >= 0)
		{
			Net->SendQuestNpcTalk(ActiveNpcGlobID, Ans.GlobID, QID);
			UE_LOG(LogTemp, Log, TEXT("[Quest] SendQuestNpcTalk NPC=%d Talk=%d Quest=%d"), ActiveNpcGlobID, Ans.GlobID, QID);
		}
		if (Ans.ActionNo > 0)
		{
			ActiveDialogID = Ans.ActionNo;
			RefreshDialogueUI(PC);
		}
		return;
	}
	if (Ans.ActionType == 2) // EM_BASIC (NpcTalk.h enum)
	{
		switch (Ans.ActionNo)
		{
		case 0: // EM_STORAGE
		case 11: // EM_CLUB_STORAGE
			PC->bNpcDialogOpen = false;
			if (PC->NpcAnimHelper.IsValid()) PC->NpcAnimHelper->RestoreNpcIdleAnimation(PC);
			PC->ToggleStorageWindow();
			return;
		case 1: // EM_MARKET
			PC->bNpcDialogOpen = false;
			OpenMarketForNpc(PC, ActiveNpcMainID, ActiveNpcSubID, ActiveNpcGlobID);
			return;
		case 29: // EM_NPC_SHOP
			PC->bNpcDialogOpen = false;
			OpenNpcShopForNpc(PC, ActiveNpcMainID, ActiveNpcSubID);
			return;
		case 13: // EM_ODDEVEN / CurrencyShop
		{
			PC->bNpcDialogOpen = false;
			if (PC->NpcAnimHelper.IsValid()) PC->NpcAnimHelper->RestoreNpcIdleAnimation(PC);
			FRanCrowSaleMeta SaleMeta;
			if (Net && PC->PhaseGWindows.IsValid() && Net->GetCrowSaleData(ActiveNpcMainID, ActiveNpcSubID, SaleMeta) && !SaleMeta.CurrencyShopFile.IsEmpty())
			{
				PC->PhaseGWindows->SetActiveNpcContext(ActiveNpcGlobID, ActiveNpcMainID, ActiveNpcSubID, SaleMeta.CurrencyShopFile);
				PC->PhaseGWindows->OpenWindowByKey(PC, TEXT("currencyshop"), true);
			}
			else
			{
				OpenMarketForNpc(PC, ActiveNpcMainID, ActiveNpcSubID, ActiveNpcGlobID);
			}
			return;
		}
		case 31: // EM_CURRENCY_SHOP
		{
			PC->bNpcDialogOpen = false;
			if (PC->NpcAnimHelper.IsValid()) PC->NpcAnimHelper->RestoreNpcIdleAnimation(PC);
			if (PC->PhaseGWindows.IsValid())
			{
				FRanCrowSaleMeta SaleMeta;
				if (Net) Net->GetCrowSaleData(ActiveNpcMainID, ActiveNpcSubID, SaleMeta);
				PC->PhaseGWindows->SetActiveNpcContext(ActiveNpcGlobID, ActiveNpcMainID, ActiveNpcSubID, SaleMeta.CurrencyShopFile);
				PC->PhaseGWindows->OpenWindowByKey(PC, TEXT("currencyshop"), true);
			}
			else
			{
				OpenNpcShopForNpc(PC, ActiveNpcMainID, ActiveNpcSubID);
			}
			return;
		}
		case 33: // EM_CONTRIBUTION_SHOP
		{
			PC->bNpcDialogOpen = false;
			if (PC->NpcAnimHelper.IsValid()) PC->NpcAnimHelper->RestoreNpcIdleAnimation(PC);
			if (PC->PhaseGWindows.IsValid())
			{
				FRanCrowSaleMeta SaleMeta;
				if (Net) Net->GetCrowSaleData(ActiveNpcMainID, ActiveNpcSubID, SaleMeta);
				PC->PhaseGWindows->SetActiveNpcContext(ActiveNpcGlobID, ActiveNpcMainID, ActiveNpcSubID, SaleMeta.ContributionShopFile);
				PC->PhaseGWindows->OpenWindowByKey(PC, TEXT("contrishop"), true);
			}
			else
			{
				OpenNpcShopForNpc(PC, ActiveNpcMainID, ActiveNpcSubID);
			}
			return;
		}
		case 18: // EM_ITEM_MIX
			PC->bNpcDialogOpen = false;
			if (PC->NpcAnimHelper.IsValid()) PC->NpcAnimHelper->RestoreNpcIdleAnimation(PC);
			if (PC->PhaseGWindows.IsValid()) PC->PhaseGWindows->OpenWindowByKey(PC, TEXT("itemmix"), true);
			return;
		case 16: // EM_ITEMSEARCH_PAGE
			PC->bNpcDialogOpen = false;
			if (PC->NpcAnimHelper.IsValid()) PC->NpcAnimHelper->RestoreNpcIdleAnimation(PC);
			if (PC->PhaseGWindows.IsValid()) PC->PhaseGWindows->OpenWindowByKey(PC, TEXT("shopsearch"), true);
			return;
		case 32: // EM_CHAOS_MACHINE
			PC->bNpcDialogOpen = false;
			if (PC->NpcAnimHelper.IsValid()) PC->NpcAnimHelper->RestoreNpcIdleAnimation(PC);
			if (PC->PhaseGWindows.IsValid())
			{
				PC->PhaseGWindows->SetActiveNpcContext(ActiveNpcGlobID, ActiveNpcMainID, ActiveNpcSubID);
				PC->PhaseGWindows->OpenWindowByKey(PC, TEXT("chaosmachine"), true);
			}
			return;
		case 34: // EM_SELF_BUFF_BA_ONLY
		case 35: // EM_SELF_BUFF_FULL
		case 36: // EM_SELF_BUFF_FULL_NO_BA
			PC->bNpcDialogOpen = false;
			if (PC->NpcAnimHelper.IsValid()) PC->NpcAnimHelper->RestoreNpcIdleAnimation(PC);
			if (PC->PhaseGWindows.IsValid())
			{
				PC->PhaseGWindows->OpenNurseSelfBuffConfirm(PC, Ans.ActionNo - 34, ActiveNpcGlobID, ActiveNpcMainID, ActiveNpcSubID);
			}
			else if (Net)
			{
				const int32 NativeID = (ActiveNpcMainID & 0xFFFF) | ((ActiveNpcSubID & 0xFFFF) << 16);
				Net->SendNurseSelfBuff(Ans.ActionNo - 34, ActiveNpcGlobID, NativeID);
			}
			return;
		case 30: // EM_ITEM_EXCHANGE
			PC->bNpcDialogOpen = false;
			OpenExchangeForNpc(PC, ActiveNpcMainID, ActiveNpcSubID);
			return;
		case 2: // EM_CURE
			PC->ShowSoftBanner(0, TEXT("ฟื้นฟูพลังชีวิต (Heal)"), ActiveNpcName, 2.2f);
			CloseAllNpcShopWindows(PC);
			return;
		case 3: // EM_STARTPOINT
			PC->ShowSoftBanner(0, TEXT("บันทึกจุดเกิดใหม่ (StartPoint)"), ActiveNpcName, 2.2f);
			CloseAllNpcShopWindows(PC);
			return;
		case 6: // EM_BUSSTATION
			PC->bNpcDialogOpen = false;
			if (PC->NpcAnimHelper.IsValid()) PC->NpcAnimHelper->RestoreNpcIdleAnimation(PC);
			OpenBusWindowForNpc(PC, ActiveTalkFile, ActiveNpcGlobID, Ans.BusFile);
			return;
		case 15: // EM_RANDOM_PAGE
		{
			TArray<FString> Pages;
			ParseMultiDelimitedList(Ans.RandomPageIDs, Pages);
			if (Pages.Num() > 0)
			{
				const int32 Pick = FCString::Atoi(*Pages[FMath::RandRange(0, Pages.Num() - 1)]);
				if (Pick > 0)
				{
					ActiveDialogID = Pick;
					RefreshDialogueUI(PC);
					return;
				}
			}
			break;
		}
		default:
			UE_LOG(LogTemp, Log, TEXT("[Dialogue] ActionType=%d ActionNo=%d (%s)"), Ans.ActionType, Ans.ActionNo, *Ans.AnswerText);
			CloseAllNpcShopWindows(PC);
			return;
		}
	}
}

void FRanParityWindows::OpenMarketForNpc(ARanPlayerController* PC, int32 NpcMainID, int32 NpcSubID, int32 NpcGlobID)
{
	if (!PC) return;
	if (NpcMainID >= 0)
	{
		ActiveNpcMainID = NpcMainID;
		ActiveNpcSubID = NpcSubID;
		ActiveNpcGlobID = NpcGlobID;
	}
	ActiveMarketTab = 0;
	SelectedMarketPosX = -1;
	SelectedMarketPosY = -1;
	MarketBuyQty = 1;
	bMarketSellMode = false;

	ActiveMarketAllItems.Reset();
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (Net && !Net->HasCrowSaleOrShop(ActiveNpcMainID, ActiveNpcSubID))
	{
		if (ActiveNpcName.IsEmpty())
		{
			ActiveNpcName = Net->GetCrowName(ActiveNpcMainID, ActiveNpcSubID);
		}
		PC->bShopOpen = false;
		PC->bNpcShopOpen = false;
		PC->bNpcExchangeOpen = false;
		if (ActiveNpcGlobID > 0)
		{
			PC->OpenNpcDialog(ActiveNpcName, ActiveNpcGlobID);
		}
		else
		{
			PC->RefreshUIState();
		}
		return;
	}
	if (Net)
	{
		ActiveMarketAllItems = Net->GetCrowSaleItems(ActiveNpcMainID, ActiveNpcSubID);
		if (ActiveNpcName.IsEmpty())
		{
			ActiveNpcName = Net->GetCrowName(ActiveNpcMainID, ActiveNpcSubID);
		}
	}

	PC->bShopOpen = true;
	PC->bNpcShopOpen = false;
	PC->bNpcExchangeOpen = false;
	RefreshMarketUI(PC);
	PC->RefreshUIState();
}

void FRanParityWindows::RefreshMarketUI(ARanPlayerController* PC)
{
	if (!PC) return;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	if (MarketHeaderText.IsValid())
	{
		const FString NpcTitle = ActiveNpcName.IsEmpty() ? TEXT("NPC Market") : ActiveNpcName;
		MarketHeaderText->SetText(FText::FromString(PC->IsDevToolsEnabled()
			? FString::Printf(TEXT("%s  [%d, %d]  •  ตาราง 6x8"), *NpcTitle, ActiveNpcMainID, ActiveNpcSubID)
			: FString::Printf(TEXT("%s  •  ตาราง 6x8"), *NpcTitle)));
	}

	// Resolve 3 CrowSale tab names & item counts
	FString TabLabels[3] = { TEXT("หมวด 1"), TEXT("หมวด 2"), TEXT("หมวด 3") };
	bool TabHasItems[3] = { false, false, false };
	for (const FRanCrowSaleItemEntry& E : ActiveMarketAllItems)
	{
		if (E.TabIdx >= 0 && E.TabIdx < 3)
		{
			TabHasItems[E.TabIdx] = true;
			if (!E.TabName.IsEmpty())
			{
				TabLabels[E.TabIdx] = E.TabName;
			}
		}
	}
	for (int32 t = 0; t < 3; ++t)
	{
		const bool bAct = (t == ActiveMarketTab);
		if (MarketTabBorders[t].IsValid())
		{
			MarketTabBorders[t]->SetBorderBackgroundColor(bAct ? PwSRGB(212, 216, 222, 245) : (TabHasItems[t] ? PwSRGB(36, 40, 48, 235) : PwSRGB(20, 22, 26, 200)));
		}
		if (MarketTabTexts[t].IsValid())
		{
			MarketTabTexts[t]->SetText(FText::FromString(TabLabels[t]));
			MarketTabTexts[t]->SetColorAndOpacity(FSlateColor(bAct ? PwSRGB(14, 14, 18) : (TabHasItems[t] ? PwSRGB(220, 226, 235) : PwSRGB(115, 120, 130))));
		}
	}

	if (MarketGridBox.IsValid())
	{
		MarketGridBox->ClearChildren();
		LastRenderedMarketItems = 0;

		// Build 6x8 grid map for ActiveMarketTab
		TMap<FIntPoint, const FRanCrowSaleItemEntry*> Grid;
		for (const FRanCrowSaleItemEntry& E : ActiveMarketAllItems)
		{
			if (E.TabIdx == ActiveMarketTab && E.PosX >= 0 && E.PosX < 6 && E.PosY >= 0 && E.PosY < 8)
			{
				Grid.Add(FIntPoint(E.PosX, E.PosY), &E);
				LastRenderedMarketItems++;
			}
		}

		for (int32 y = 0; y < 8; ++y)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 x = 0; x < 6; ++x)
			{
				const FRanCrowSaleItemEntry* const* EntryPtr = Grid.Find(FIntPoint(x, y));
				const FRanCrowSaleItemEntry* Entry = EntryPtr ? *EntryPtr : nullptr;
				const bool bSelected = (SelectedMarketPosX == x && SelectedMarketPosY == y);

				if (Entry)
				{
					TSharedPtr<FSlateBrush> Brush;
					if (Net)
					{
						FString Stem; int32 IX = 0, IY = 0, IType = 0;
						if (Net->GetItemIconInfo(Entry->MainID, Entry->SubID, Stem, IX, IY, IType))
						{
							Brush = GetCachedIconBrush(PC, Stem, IX, IY, 36.0f);
						}
					}
					const int32 Grade = FMath::Max(Entry->cDmg, Entry->cDef);

					TSharedRef<SOverlay> CellOverlay = SNew(SOverlay)
					+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
					[
						Brush.IsValid()
						? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Brush.Get()))
						: StaticCastSharedRef<SWidget>(SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("%d,%d"), Entry->MainID, Entry->SubID))).ColorAndOpacity(FSlateColor(FLinearColor::White)))
					];

					if (Grade > 0)
					{
						CellOverlay->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(2, 0)
						[
							SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("+%d"), Grade))).ColorAndOpacity(FSlateColor(GetGradeColor(Grade)))
							.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor::Black)
						];
					}
					if (Entry->TurnNum > 1)
					{
						CellOverlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(2, 0)
						[
							SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::FromInt(Entry->TurnNum))).ColorAndOpacity(FSlateColor(PwSRGB(255, 238, 120)))
							.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor::Black)
						];
					}

					TSharedRef<SButton> CellBtn = SNew(SButton)
						.ButtonStyle(&PC->SlotButtonStyle)
						.ContentPadding(FMargin(1.0f))
						.OnClicked(FOnClicked::CreateLambda([this, PC, x, y]() {
							SelectedMarketPosX = x;
							SelectedMarketPosY = y;
							RefreshMarketUI(PC);
							return FReply::Handled();
						}))
						[
							CellOverlay
						];
					CellBtn->SetToolTip(BuildItemToolTip(PC, Entry->MainID, Entry->SubID, nullptr, Entry));

					Row->AddSlot().AutoWidth().Padding(1.5f)
					[
						SNew(SBox).WidthOverride(42.0f).HeightOverride(38.0f)
						[
							SNew(SBorder).BorderImage(WhiteBrush)
							.BorderBackgroundColor(bSelected ? PwSRGB(255, 215, 80, 255) : PwSRGB(78, 84, 96, 235))
							.Padding(FMargin(bSelected ? 2.0f : 1.0f))
							[
								CellBtn
							]
						]
					];
				}
				else
				{
					Row->AddSlot().AutoWidth().Padding(1.5f)
					[
						SNew(SBox).WidthOverride(42.0f).HeightOverride(38.0f)
						[
							SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(44, 48, 56, 200)).Padding(FMargin(1.0f))
							[
								SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 16, 20, 225))
							]
						]
					];
				}
			}
			MarketGridBox->AddSlot().AutoHeight()[ Row ];
		}
	}

	if (MarketSelectedText.IsValid())
	{
		const FRanCrowSaleItemEntry* SelEntry = nullptr;
		for (const FRanCrowSaleItemEntry& E : ActiveMarketAllItems)
		{
			if (E.TabIdx == ActiveMarketTab && E.PosX == SelectedMarketPosX && E.PosY == SelectedMarketPosY)
			{
				SelEntry = &E;
				break;
			}
		}
		if (SelEntry)
		{
			const FString Name = Net ? Net->GetItemName(SelEntry->MainID, SelEntry->SubID) : FString::Printf(TEXT("Item (%d,%d)"), SelEntry->MainID, SelEntry->SubID);
			MarketSelectedText->SetText(FText::FromString(FString::Printf(TEXT("เลือก: %s | ราคา: %lld Gold | จำนวนซื้อ: x%d"), *Name, SelEntry->Price, MarketBuyQty)));
		}
		else
		{
			MarketSelectedText->SetText(FText::FromString(bMarketSellMode
				? TEXT("[โหมดขายเปิดอยู่] คลิกไอเท็มด้านล่างหรือใน [I] เพื่อขายให้ NPC")
				: FString::Printf(TEXT("สินค้าในหน้านี้: %d ชิ้น | คลิกเลือกเพื่อซื้อ (จำนวน: x%d)"), LastRenderedMarketItems, MarketBuyQty)));
		}
	}

	if (MarketSellModeBtnText.IsValid())
	{
		MarketSellModeBtnText->SetText(FText::FromString(bMarketSellMode ? TEXT("โหมดขาย: เปิด") : TEXT("โหมดขาย: ปิด")));
	}

	if (MarketSellBagRow.IsValid())
	{
		MarketSellBagRow->ClearChildren();
		TArray<const FRanInvenItemInfo*> SellCandidates;
		TSet<uint64> SeenItemKeys;
		for (const FRanInvenItemInfo& It : PC->LocalInventory)
		{
			if (It.MainID < 0 || It.SubID < 0) continue;
			if (Net)
			{
				FRanItemStatMeta StatMeta;
				if (Net->GetItemStatMeta(It.MainID, It.SubID, StatMeta) && !StatMeta.CanSell())
				{
					continue;
				}
			}
			const uint64 ItemKey = (static_cast<uint64>(static_cast<uint32>(It.MainID)) << 32) | static_cast<uint32>(It.SubID);
			if (SeenItemKeys.Contains(ItemKey)) continue;
			SeenItemKeys.Add(ItemKey);
			SellCandidates.Add(&It);
			if (SellCandidates.Num() >= 4) break;
		}
		if (SellCandidates.Num() > 0)
		{
			MarketSellBagRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ขายด่วน:"))).ColorAndOpacity(FSlateColor(PwSRGB(180, 225, 255)))
			];
			for (const FRanInvenItemInfo* Ptr : SellCandidates)
			{
				const FRanInvenItemInfo& It = *Ptr;
				const FString FullName = Net ? Net->GetItemName(It.MainID, It.SubID) : FString::Printf(TEXT("(%d,%d)"), It.MainID, It.SubID);
				const FString ShortLabel = (FullName.Len() > 14) ? (FullName.Left(13) + TEXT("…")) : FullName;
				MarketSellBagRow->AddSlot().FillWidth(1.0f).Padding(1, 0)
				[
					SNew(SBox)
					.HeightOverride(20.0f)
					.ToolTipText(FText::FromString(FString::Printf(TEXT("ขายด่วน: %s (ช่อง %d,%d)"), *FullName, It.PosX, It.PosY)))
					[
						SNew(SButton)
						.ButtonStyle(&PC->RanButtonStyle)
						.ContentPadding(FMargin(4.0f, 1.0f))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						.OnClicked(FOnClicked::CreateLambda([this, PC, PosX = It.PosX, PosY = It.PosY]() {
							if (URanNetBridgeSubsystem* NetPtr = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								NetPtr->SendSellItemToNpcWithIdViaHold(ActiveNpcMainID, ActiveNpcSubID, ActiveNpcGlobID, PosX, PosY);
							}
							return FReply::Handled();
						}))
						[
							SNew(STextBlock).Font(PC->GetThaiFont(7)).Text(FText::FromString(ShortLabel)).ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
				];
			}
		}
		else
		{
			MarketSellBagRow->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ขายด่วน: (ไม่มีไอเท็มที่ขาย NPC ได้ในกระเป๋า)"))).ColorAndOpacity(FSlateColor(PwSRGB(145, 155, 170)))
			];
		}
	}

	if (MarketGoldText.IsValid())
	{
		MarketGoldText->SetText(FText::FromString(FString::Printf(TEXT("เงินในตัว: %lld Gold"), PC->LocalMoney)));
	}
}

void FRanParityWindows::OpenNpcShopForNpc(ARanPlayerController* PC, int32 NpcMainID, int32 NpcSubID)
{
	if (!PC) return;
	if (NpcMainID >= 0)
	{
		ActiveNpcMainID = NpcMainID;
		ActiveNpcSubID = NpcSubID;
	}
	ActiveNpcShopAllItems.Reset();
	if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		ActiveNpcShopAllItems = Net->GetCrowNpcShopItems(ActiveNpcMainID, ActiveNpcSubID);
		if (ActiveNpcName.IsEmpty()) ActiveNpcName = Net->GetCrowName(ActiveNpcMainID, ActiveNpcSubID);
	}
	ActiveNpcShopType = -1;
	NpcShopPage = 0;
	SelectedNpcShopMain = -1;
	SelectedNpcShopSub = -1;
	SelectedNpcShopItemType = 0;
	SelectedNpcShopOption = 0;
	PC->bNpcShopOpen = true;
	PC->bShopOpen = false;
	PC->bNpcExchangeOpen = false;
	RefreshNpcShopUI(PC);
	PC->RefreshUIState();
}

void FRanParityWindows::RefreshNpcShopUI(ARanPlayerController* PC)
{
	if (!PC) return;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	if (NpcShopHeaderText.IsValid())
	{
		const FString NpcTitle = ActiveNpcName.IsEmpty() ? TEXT("NPC Shop") : ActiveNpcName;
		NpcShopHeaderText->SetText(FText::FromString(PC->IsDevToolsEnabled()
			? FString::Printf(TEXT("%s  [%d, %d]  •  รายการสินค้า %d ชิ้น"), *NpcTitle, ActiveNpcMainID, ActiveNpcSubID, ActiveNpcShopAllItems.Num())
			: FString::Printf(TEXT("%s  •  รายการสินค้า %d ชิ้น"), *NpcTitle, ActiveNpcShopAllItems.Num())));
	}

	// Build Category sidebar
	TArray<TPair<int32, FString>> Categories;
	TSet<int32> SeenCats;
	for (const FRanNpcShopItemEntry& Item : ActiveNpcShopAllItems)
	{
		if (!SeenCats.Contains(Item.ShopType))
		{
			SeenCats.Add(Item.ShopType);
			Categories.Add(TPair<int32, FString>(Item.ShopType, Item.CategoryName.IsEmpty() ? FString::Printf(TEXT("Type %d"), Item.ShopType) : Item.CategoryName));
		}
	}
	if (ActiveNpcShopType < 0 && Categories.Num() > 0)
	{
		ActiveNpcShopType = Categories[0].Key;
	}

	if (NpcShopCategoryBox.IsValid())
	{
		NpcShopCategoryBox->ClearChildren();
		for (const auto& Cat : Categories)
		{
			const bool bSel = (Cat.Key == ActiveNpcShopType);
			NpcShopCategoryBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				MakeCompactButton(PC, Cat.Value, FOnClicked::CreateLambda([this, PC, TypeID = Cat.Key]() {
					ActiveNpcShopType = TypeID;
					NpcShopPage = 0;
					RefreshNpcShopUI(PC);
					return FReply::Handled();
				}), 20.0f, bSel)
			];
		}
	}

	// Filter items for selected category
	TArray<const FRanNpcShopItemEntry*> Filtered;
	for (const FRanNpcShopItemEntry& Item : ActiveNpcShopAllItems)
	{
		if (ActiveNpcShopType < 0 || Item.ShopType == ActiveNpcShopType)
		{
			Filtered.Add(&Item);
		}
	}

	constexpr int32 ItemsPerPage = 20; // 2 columns x 10 rows
	const int32 MaxPages = FMath::Max(1, FMath::DivideAndRoundUp(Filtered.Num(), ItemsPerPage));
	NpcShopPage = FMath::Clamp(NpcShopPage, 0, MaxPages - 1);
	if (NpcShopPageText.IsValid())
	{
		NpcShopPageText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), NpcShopPage + 1, MaxPages)));
	}

	if (NpcShopGridBox.IsValid())
	{
		NpcShopGridBox->ClearChildren();
		LastRenderedNpcShopItems = Filtered.Num();
		const int32 StartIdx = NpcShopPage * ItemsPerPage;
		const int32 EndIdx = FMath::Min(Filtered.Num(), StartIdx + ItemsPerPage);

		for (int32 i = StartIdx; i < EndIdx; i += 2)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 c = 0; c < 2; ++c)
			{
				const int32 Idx = i + c;
				if (Idx < EndIdx)
				{
					const FRanNpcShopItemEntry* Entry = Filtered[Idx];
					const FString Name = Net ? Net->GetItemName(Entry->MainID, Entry->SubID) : FString::Printf(TEXT("Item (%d,%d)"), Entry->MainID, Entry->SubID);
					TSharedPtr<FSlateBrush> Brush;
					if (Net)
					{
						FString Stem; int32 IX = 0, IY = 0, IType = 0;
						if (Net->GetItemIconInfo(Entry->MainID, Entry->SubID, Stem, IX, IY, IType))
						{
							Brush = GetCachedIconBrush(PC, Stem, IX, IY, 34.0f);
						}
					}
					const bool bSelected = (SelectedNpcShopMain == Entry->MainID && SelectedNpcShopSub == Entry->SubID && SelectedNpcShopItemType == Entry->ShopType);

					TSharedRef<SButton> CardBtn = SNew(SButton)
						.ButtonStyle(&PC->SlotButtonStyle)
						.ContentPadding(FMargin(4.0f, 3.0f))
						.OnClicked(FOnClicked::CreateLambda([this, PC, M = Entry->MainID, S = Entry->SubID, T = Entry->ShopType, O = Entry->ShopOption]() {
							SelectedNpcShopMain = M;
							SelectedNpcShopSub = S;
							SelectedNpcShopItemType = T;
							SelectedNpcShopOption = O;
							RefreshNpcShopUI(PC);
							return FReply::Handled();
						}))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 5, 0)
							[
								SNew(SBox).WidthOverride(34.0f).HeightOverride(34.0f)
								[
									Brush.IsValid()
									? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Brush.Get()))
									: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(28, 32, 40, 235)))
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock).Font(TinyFont).Text(FText::FromString(Name)).ColorAndOpacity(FSlateColor(FLinearColor::White))
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("%lld Gold"), Entry->Price))).ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 96)))
								]
							]
						];
					CardBtn->SetToolTip(BuildItemToolTip(PC, Entry->MainID, Entry->SubID));

					Row->AddSlot().FillWidth(0.5f).Padding(2.0f)
					[
						SNew(SBorder).BorderImage(WhiteBrush)
						.BorderBackgroundColor(bSelected ? PwSRGB(255, 215, 80, 255) : PwSRGB(64, 68, 78, 220))
						.Padding(FMargin(1.0f))
						[
							CardBtn
						]
					];
				}
				else
				{
					Row->AddSlot().FillWidth(0.5f).Padding(2.0f)[ SNullWidget::NullWidget ];
				}
			}
			NpcShopGridBox->AddSlot().AutoHeight()[ Row ];
		}
	}

	if (NpcShopGoldText.IsValid())
	{
		NpcShopGoldText->SetText(FText::FromString(FString::Printf(TEXT("Gold: %lld"), PC->LocalMoney)));
	}
}

void FRanParityWindows::OpenExchangeForNpc(ARanPlayerController* PC, int32 NpcMainID, int32 NpcSubID)
{
	if (!PC) return;
	if (NpcMainID >= 0)
	{
		ActiveNpcMainID = NpcMainID;
		ActiveNpcSubID = NpcSubID;
	}
	ActiveExchangeRecipes.Reset();
	if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		ActiveExchangeRecipes = Net->GetCrowExchangeRecipes(ActiveNpcMainID, ActiveNpcSubID);
		if (ActiveNpcName.IsEmpty()) ActiveNpcName = Net->GetCrowName(ActiveNpcMainID, ActiveNpcSubID);
	}
	NpcExchangePage = 0;
	PC->bNpcExchangeOpen = true;
	PC->bShopOpen = false;
	PC->bNpcShopOpen = false;
	RefreshNpcExchangeUI(PC);
	PC->RefreshUIState();
}

void FRanParityWindows::RefreshNpcExchangeUI(ARanPlayerController* PC)
{
	if (!PC) return;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	if (NpcExchangeHeaderText.IsValid())
	{
		const FString NpcTitle = ActiveNpcName.IsEmpty() ? TEXT("NPC Exchange") : ActiveNpcName;
		NpcExchangeHeaderText->SetText(FText::FromString(PC->IsDevToolsEnabled()
			? FString::Printf(TEXT("%s  [%d, %d]  •  สูตรแลกเปลี่ยน %d รายการ"), *NpcTitle, ActiveNpcMainID, ActiveNpcSubID, ActiveExchangeRecipes.Num())
			: FString::Printf(TEXT("%s  •  สูตรแลกเปลี่ยน %d รายการ"), *NpcTitle, ActiveExchangeRecipes.Num())));
	}

	constexpr int32 PerPage = 5;
	const int32 MaxPages = FMath::Max(1, FMath::DivideAndRoundUp(ActiveExchangeRecipes.Num(), PerPage));
	NpcExchangePage = FMath::Clamp(NpcExchangePage, 0, MaxPages - 1);
	if (NpcExchangePageText.IsValid())
	{
		NpcExchangePageText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), NpcExchangePage + 1, MaxPages)));
	}

	if (!NpcExchangeListBox.IsValid()) return;
	NpcExchangeListBox->ClearChildren();
	LastRenderedExchangeRecipes = ActiveExchangeRecipes.Num();

	const int32 StartIdx = NpcExchangePage * PerPage;
	const int32 EndIdx = FMath::Min(ActiveExchangeRecipes.Num(), StartIdx + PerPage);

	for (int32 idx = StartIdx; idx < EndIdx; ++idx)
	{
		const FRanExchangeRecipeEntry& R = ActiveExchangeRecipes[idx];
		TArray<TPair<FIntPoint, int32>> Reqs;
		ParseItemTokenList(R.ReqItems, Reqs);

		TSharedRef<SHorizontalBox> ReqIconsRow = SNew(SHorizontalBox);
		bool bAllReqsMet = (PC->LocalMoney >= R.Price);
		for (int32 r = 0; r < FMath::Min(5, Reqs.Num()); ++r)
		{
			const int32 ReqM = Reqs[r].Key.X;
			const int32 ReqS = Reqs[r].Key.Y;
			const int32 ReqNeed = Reqs[r].Value;
			const int32 Owned = Net ? Net->GetCachedInventoryCountByID(ReqM, ReqS) : 0;
			const bool bEnough = (Owned >= ReqNeed);
			if (!bEnough) bAllReqsMet = false;

			TSharedPtr<FSlateBrush> ReqBrush;
			if (Net)
			{
				FString Stem; int32 IX = 0, IY = 0, IType = 0;
				if (Net->GetItemIconInfo(ReqM, ReqS, Stem, IX, IY, IType))
				{
					ReqBrush = GetCachedIconBrush(PC, Stem, IX, IY, 32.0f);
				}
			}

			TSharedRef<SBorder> ReqBox = SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(bEnough ? PwSRGB(70, 175, 95, 230) : PwSRGB(140, 58, 58, 230))
				.Padding(FMargin(1.0f))
				[
					SNew(SBox).WidthOverride(34.0f).HeightOverride(34.0f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							ReqBrush.IsValid()
							? StaticCastSharedRef<SWidget>(SNew(SImage).Image(ReqBrush.Get()))
							: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(20, 24, 30, 235)))
						]
						+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(1, 0)
						[
							SNew(STextBlock).Font(TinyFont)
							.Text(FText::FromString(FString::Printf(TEXT("%d/%d"), Owned, ReqNeed)))
							.ColorAndOpacity(FSlateColor(bEnough ? PwSRGB(140, 255, 160) : PwSRGB(255, 145, 145)))
							.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor::Black)
						]
					]
				];
			ReqBox->SetToolTip(BuildItemToolTip(PC, ReqM, ReqS));
			ReqIconsRow->AddSlot().AutoWidth().Padding(1.5f, 0.0f)[ ReqBox ];
		}

		TSharedPtr<FSlateBrush> ResBrush;
		if (Net)
		{
			FString Stem; int32 IX = 0, IY = 0, IType = 0;
			if (Net->GetItemIconInfo(R.ResMain, R.ResSub, Stem, IX, IY, IType))
			{
				ResBrush = GetCachedIconBrush(PC, Stem, IX, IY, 35.0f);
			}
		}
		const FString ResName = Net ? Net->GetItemName(R.ResMain, R.ResSub) : FString::Printf(TEXT("Item (%d,%d)"), R.ResMain, R.ResSub);

		TSharedRef<SBorder> ResBox = SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(PwSRGB(95, 125, 180, 235))
			.Padding(FMargin(1.0f))
			[
				SNew(SBox).WidthOverride(36.0f).HeightOverride(36.0f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						ResBrush.IsValid()
						? StaticCastSharedRef<SWidget>(SNew(SImage).Image(ResBrush.Get()))
						: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(22, 26, 36, 235)))
					]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(1, 0)
					[
						SNew(STextBlock).Font(TinyFont)
						.Text(FText::FromString(R.ResNum > 1 ? FString::Printf(TEXT("x%d"), R.ResNum) : TEXT("")))
						.ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 96)))
						.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor::Black)
					]
				]
			];
		ResBox->SetToolTip(BuildItemToolTip(PC, R.ResMain, R.ResSub));

		NpcExchangeListBox->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(64, 68, 78, 225)).Padding(FMargin(1.0f))
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(16, 20, 26, 235)).Padding(FMargin(5.0f, 4.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ ReqIconsRow ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5, 0)
						[
							SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("==>"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 128)))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 5, 0)[ ResBox ]
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(ResName)).ColorAndOpacity(FSlateColor(FLinearColor::White)) ]
							+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(R.Price > 0 ? FString::Printf(TEXT("Fee: %lld G"), R.Price) : TEXT("No Gold Fee"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 96))) ]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							MakeCompactButton(PC, TEXT("แลก"), FOnClicked::CreateLambda([this, PC, TradeID = R.TradeID]() {
								if (URanNetBridgeSubsystem* NetPtr = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
								{
									NetPtr->SendNpcItemExchangeTrade(ActiveNpcMainID, ActiveNpcSubID, TradeID);
									UE_LOG(LogTemp, Log, TEXT("[Exchange] TradeID=%d NPC=(%d,%d)"), TradeID, ActiveNpcMainID, ActiveNpcSubID);
								}
								return FReply::Handled();
							}), 22.0f, bAllReqsMet)
						]
					]
				]
			]
		];
	}
}

void FRanParityWindows::CloseAllNpcShopWindows(ARanPlayerController* PC)
{
	if (!PC) return;
	const bool bHadNpc = (PC->bNpcDialogOpen || PC->bShopOpen || PC->bNpcShopOpen || PC->bNpcExchangeOpen);
	PC->bNpcDialogOpen = false;
	PC->bShopOpen = false;
	PC->bNpcShopOpen = false;
	PC->bNpcExchangeOpen = false;
	bMarketSellMode = false;
	if (bHadNpc && PC->NpcAnimHelper.IsValid())
	{
		PC->NpcAnimHelper->RestoreNpcIdleAnimation(PC);
	}
	PC->RefreshUIState();
}

// ============================================================================
// Inventory Extras (Split / Grind / Sell Mode) & Upgrade [U]
// ============================================================================

void FRanParityWindows::OpenSplitModalForItem(ARanPlayerController* PC, int32 PosX, int32 PosY)
{
	if (!PC) return;
	for (const FRanInvenItemInfo& It : PC->LocalInventory)
	{
		if (It.PosX == PosX && It.PosY == PosY && It.TurnNum > 1)
		{
			SplitPosX = PosX;
			SplitPosY = PosY;
			SplitMaxCount = It.TurnNum;
			bSplitModalOpen = true;
			RefreshSplitModalUI(PC);
			RefreshVisibility(PC);
			return;
		}
	}
	PC->ShowSoftBanner(3, TEXT("ไม่สามารถแยกได้"), TEXT("กรุณาเลือกไอเท็มที่มีจำนวนมากกว่า 1 ชิ้น"), 2.0f);
}

void FRanParityWindows::RefreshSplitModalUI(ARanPlayerController* PC)
{
	if (!PC) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	FString Name = TEXT("Item");
	for (const FRanInvenItemInfo& It : PC->LocalInventory)
	{
		if (It.PosX == SplitPosX && It.PosY == SplitPosY)
		{
			Name = Net ? Net->GetItemName(It.MainID, It.SubID) : FString::Printf(TEXT("(%d,%d)"), It.MainID, It.SubID);
			break;
		}
	}
	if (SplitItemLabelText.IsValid())
	{
		SplitItemLabelText->SetText(FText::FromString(FString::Printf(TEXT("%s (มี %d ชิ้น)\nระบุจำนวนที่ต้องการแยก (1..%d):"), *Name, SplitMaxCount, FMath::Max(1, SplitMaxCount - 1))));
	}
	if (SplitCountInputBox.IsValid())
	{
		SplitCountInputBox->SetText(FText::FromString(FString::FromInt(FMath::Max(1, SplitMaxCount / 2))));
	}
}

void FRanParityWindows::RefreshInventoryExtras(ARanPlayerController* PC)
{
	if (!PC) return;
	if (PC->bUpgradeWindowOpen)
	{
		RefreshUpgradeWindow(PC);
	}
	if (PC->bShopOpen)
	{
		RefreshMarketUI(PC);
	}
	if (PC->bNpcExchangeOpen)
	{
		RefreshNpcExchangeUI(PC);
	}
}

bool FRanParityWindows::TryHandleInventoryClickInParityMode(ARanPlayerController* PC, int32 PosX, int32 PosY)
{
	if (!PC) return false;
	if (PC->bShopOpen && bMarketSellMode)
	{
		if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendSellItemToNpcWithIdViaHold(ActiveNpcMainID, ActiveNpcSubID, ActiveNpcGlobID, PosX, PosY);
			UE_LOG(LogTemp, Log, TEXT("[Market] Selling (%d,%d) to NPC(%d,%d)"), PosX, PosY, ActiveNpcMainID, ActiveNpcSubID);
		}
		return true;
	}
	return false;
}

void FRanParityWindows::RefreshUpgradeWindow(ARanPlayerController* PC)
{
	if (!PC) return;
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	if (GrindEquipListBox.IsValid()) GrindEquipListBox->ClearChildren();
	if (GrindStoneListBox.IsValid()) GrindStoneListBox->ClearChildren();

	for (const FRanInvenItemInfo& It : PC->LocalInventory)
	{
		FRanItemStatMeta Meta;
		const bool bMeta = Net && Net->GetItemStatMeta(It.MainID, It.SubID, Meta);
		const FString Name = Net ? Net->GetItemName(It.MainID, It.SubID) : FString::Printf(TEXT("Item (%d,%d)"), It.MainID, It.SubID);
		const bool bIsGrindStone = (bMeta && Meta.ItemType == 6) || Name.Contains(TEXT("Grind")) || Name.Contains(TEXT("หินตีบวก"));
		const bool bIsEquip = (bMeta && Meta.ItemType == 0);

		if (bIsEquip && GrindEquipListBox.IsValid())
		{
			const bool bSel = (SelectedGrindTargetX == It.PosX && SelectedGrindTargetY == It.PosY);
			const FString Label = FString::Printf(TEXT("%s (+%d) (%d,%d)"), *Name, It.GetMaxGrade(), It.PosX, It.PosY);
			GrindEquipListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				MakeCompactButton(PC, Label, FOnClicked::CreateLambda([this, PC, X = It.PosX, Y = It.PosY]() {
					SelectedGrindTargetX = X;
					SelectedGrindTargetY = Y;
					RefreshUpgradeWindow(PC);
					return FReply::Handled();
				}), 20.0f, bSel)
			];
		}
		else if (bIsGrindStone && GrindStoneListBox.IsValid())
		{
			const bool bSel = (SelectedGrindStoneX == It.PosX && SelectedGrindStoneY == It.PosY);
			const FString Label = FString::Printf(TEXT("%s x%d (%d,%d)"), *Name, It.TurnNum, It.PosX, It.PosY);
			GrindStoneListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				MakeCompactButton(PC, Label, FOnClicked::CreateLambda([this, PC, X = It.PosX, Y = It.PosY]() {
					SelectedGrindStoneX = X;
					SelectedGrindStoneY = Y;
					RefreshUpgradeWindow(PC);
					return FReply::Handled();
				}), 20.0f, bSel)
			];
		}
	}

	if (GrindTargetText.IsValid())
	{
		GrindTargetText->SetText(FText::FromString(SelectedGrindTargetX >= 0
			? FString::Printf(TEXT("เป้าหมาย: ช่อง (%d, %d)"), SelectedGrindTargetX, SelectedGrindTargetY)
			: TEXT("อุปกรณ์เป้าหมาย: เลือกจากรายการด้านล่าง (หรือใช้โหมดทดสอบ)")));
	}
	if (GrindStoneText.IsValid())
	{
		GrindStoneText->SetText(FText::FromString(SelectedGrindStoneX >= 0
			? FString::Printf(TEXT("หินตีบวก: ช่อง (%d, %d)"), SelectedGrindStoneX, SelectedGrindStoneY)
			: TEXT("หินตีบวก: เลือกจากรายการด้านล่าง")));
	}
}

// ============================================================================
// Skills [K] — Authentic Class 4-Tab Ranges + Prereqs + Learn/SkillUp + Drag
// ============================================================================

void FRanParityWindows::ResolveClassSkillRange(const ARanPlayerController* PC, int32& OutMinIdx, int32& OutMaxIdx, FString& OutClassLabel, const TCHAR* (&OutTabNames)[4]) const
{
	// v4.9.2: 100% authentic Juver2010 gameword.xml SKILL_TAB_TITLE_* labels verbatim!
	static const TCHAR* BrawlerTabs[4]   = { TEXT("ต่อย"), TEXT("เตะ"), TEXT("เวทย์"), TEXT("อื่นๆ") };
	static const TCHAR* SwordTabs[4]     = { TEXT("แทง"), TEXT("เวทย์"), TEXT("ฟัน"), TEXT("อื่นๆ") };
	static const TCHAR* ArcherTabs[4]    = { TEXT("ยิงถี่ๆ"), TEXT("ธนูพลัง"), TEXT("เวทย์"), TEXT("อื่นๆ") };
	static const TCHAR* ShamanTabs[4]    = { TEXT("ทวน"), TEXT("โจมตี"), TEXT("ช่วยเหลือ"), TEXT("อื่นๆ") };
	static const TCHAR* ExtremeTabs[4]   = { TEXT("หมัด"), TEXT("ดาบ"), TEXT("ธนู"), TEXT("เวทย์") };
	static const TCHAR* GunnerTabs[4]    = { TEXT("เคมี"), TEXT("ชีวะ"), TEXT("ฟิสิกส์"), TEXT("พื้นฐาน") };
	static const TCHAR* AssassinTabs[4]  = { TEXT("Eliminator"), TEXT("Infiltrator"), TEXT("Rogue"), TEXT("พื้นฐาน") };
	static const TCHAR* TrickerTabs[4]   = { TEXT("Trick"), TEXT("Taming"), TEXT("Illusion"), TEXT("Basic") };
	static const TCHAR* ShaperTabs[4]    = { TEXT("ค้อน"), TEXT("โล่"), TEXT("ร่ม"), TEXT("พื้นฐาน") };

	uint32 CF = static_cast<uint32>(PC ? PC->LocalCharProfile.ClassFlags : 0);
	if (CF == 0 && PC)
	{
		if (const FRanLobbyCharInfo* Info = PC->LobbyCharCache.Find(PC->SelectedCharId))
		{
			CF = static_cast<uint32>(Info->ClassFlags);
		}
	}

	auto CopyTabs = [&](const TCHAR* Src[4])
	{
		for (int32 i = 0; i < 4; ++i) OutTabNames[i] = Src[i];
	};

	if (CF & (0x10000u | 0x20000u))    { OutMinIdx = 61; OutMaxIdx = 64; OutClassLabel = TEXT("Shaper"); CopyTabs(ShaperTabs); return; }
	if (CF & (0x0400u | 0x0800u))      { OutMinIdx = 36; OutMaxIdx = 39; OutClassLabel = TEXT("Gunner"); CopyTabs(GunnerTabs); return; }
	if (CF & (0x1000u | 0x2000u))      { OutMinIdx = 43; OutMaxIdx = 46; OutClassLabel = TEXT("Assassin"); CopyTabs(AssassinTabs); return; }
	if (CF & (0x4000u | 0x8000u))      { OutMinIdx = 56; OutMaxIdx = 59; OutClassLabel = TEXT("Tricker"); CopyTabs(TrickerTabs); return; }
	if (CF & (0x0010u | 0x0020u))      { OutMinIdx = 30; OutMaxIdx = 33; OutClassLabel = TEXT("Extreme"); CopyTabs(ExtremeTabs); return; }
	if (CF & (0x0001u | 0x0040u))      { OutMinIdx = 0;  OutMaxIdx = 3;  OutClassLabel = TEXT("Brawler"); CopyTabs(BrawlerTabs); return; }
	if (CF & (0x0004u | 0x0100u))      { OutMinIdx = 8;  OutMaxIdx = 11; OutClassLabel = TEXT("Archer"); CopyTabs(ArcherTabs); return; }
	if (CF & (0x0008u | 0x0200u))      { OutMinIdx = 12; OutMaxIdx = 15; OutClassLabel = TEXT("Shaman"); CopyTabs(ShamanTabs); return; }
	if (CF & (0x0002u | 0x0080u))      { OutMinIdx = 4;  OutMaxIdx = 7;  OutClassLabel = TEXT("Swordsman"); CopyTabs(SwordTabs); return; }

	// Infer from LocalSkills if ClassFlags is unset (offline mode)
	if (PC && PC->LocalSkills.Num() > 0)
	{
		const int32 M = PC->LocalSkills[0].MainID;
		if (M >= 61 && M <= 64) { OutMinIdx = 61; OutMaxIdx = 64; OutClassLabel = TEXT("Shaper"); CopyTabs(ShaperTabs); return; }
		if (M >= 36 && M <= 39) { OutMinIdx = 36; OutMaxIdx = 39; OutClassLabel = TEXT("Gunner"); CopyTabs(GunnerTabs); return; }
		if (M >= 43 && M <= 46) { OutMinIdx = 43; OutMaxIdx = 46; OutClassLabel = TEXT("Assassin"); CopyTabs(AssassinTabs); return; }
		if (M >= 56 && M <= 59) { OutMinIdx = 56; OutMaxIdx = 59; OutClassLabel = TEXT("Tricker"); CopyTabs(TrickerTabs); return; }
		if (M >= 30 && M <= 33) { OutMinIdx = 30; OutMaxIdx = 33; OutClassLabel = TEXT("Extreme"); CopyTabs(ExtremeTabs); return; }
		if (M >= 12 && M <= 15) { OutMinIdx = 12; OutMaxIdx = 15; OutClassLabel = TEXT("Shaman"); CopyTabs(ShamanTabs); return; }
		if (M >= 8 && M <= 11)  { OutMinIdx = 8;  OutMaxIdx = 11; OutClassLabel = TEXT("Archer"); CopyTabs(ArcherTabs); return; }
		if (M >= 0 && M <= 3)   { OutMinIdx = 0;  OutMaxIdx = 3;  OutClassLabel = TEXT("Brawler"); CopyTabs(BrawlerTabs); return; }
	}

	OutMinIdx = 4; OutMaxIdx = 7; OutClassLabel = TEXT("Swordsman"); CopyTabs(SwordTabs);
}

bool FRanParityWindows::FindSkillBookInInventory(const ARanPlayerController* PC, int32 SkillMainID, int32 SkillSubID, int32& OutPosX, int32& OutPosY) const
{
	OutPosX = -1;
	OutPosY = -1;
	if (!PC) return false;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return false;

	for (const FRanInvenItemInfo& It : PC->LocalInventory)
	{
		FRanItemStatMeta Meta;
		if (Net->GetItemStatMeta(It.MainID, It.SubID, Meta))
		{
			if (Meta.SkillBookMainID == SkillMainID && Meta.SkillBookSubID == SkillSubID)
			{
				OutPosX = It.PosX;
				OutPosY = It.PosY;
				return true;
			}
		}
	}
	return false;
}

void FRanParityWindows::RefreshSkillWindow(ARanPlayerController* PC)
{
	if (!PC || !PC->SkillListBox.IsValid()) return;
	PC->SkillListBox->ClearChildren();
	PC->SkillWindowIconBrushes.Reset();

	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo NameFont = PC->GetThaiFont(9);
	const FSlateFontInfo SubFont = PC->GetThaiFont(8);

	int32 MinClassIdx = 4, MaxClassIdx = 7;
	FString ClassLabel;
	const TCHAR* TabNames[4] = {};
	ResolveClassSkillRange(PC, MinClassIdx, MaxClassIdx, ClassLabel, TabNames);

	for (int32 st = 0; st < 4; ++st)
	{
		if (PC->SkillTabTexts[st].IsValid())
		{
			PC->SkillTabTexts[st]->SetText(FText::FromString(TabNames[st]));
		}
	}
	if (PC->SkillPointFooterTextBlock.IsValid())
	{
		PC->SkillPointFooterTextBlock->SetText(FText::FromString(FString::Printf(TEXT("%s | แต้มสกิลคงเหลือ: %d"), *ClassLabel, PC->LocalCharProfile.SkillPoint)));
	}

	if (!Net) return;

	// Query SkillMeta.tsv (already sorted ascending by Grade, MainID, SubID)
	const TArray<FRanSkillMeta> AllClassSkills = Net->GetSkillsForClassIndexRange(MinClassIdx, MaxClassIdx);
	const int32 TargetBranchIdx = MinClassIdx + FMath::Clamp(PC->ActiveSkillTab, 0, 3);

	TMap<uint32, int32> LearnedLevelMap;
	for (const FRanSkillInfo& S : PC->LocalSkills)
	{
		const uint32 K = (static_cast<uint32>(S.MainID & 0xFFFF) << 16) | static_cast<uint32>(S.SubID & 0xFFFF);
		LearnedLevelMap.Add(K, S.Level);
	}

	TArray<FRanSkillMeta> TabSkills;
	for (const FRanSkillMeta& M : AllClassSkills)
	{
		if (M.SkillClassIdx == TargetBranchIdx)
		{
			TabSkills.Add(M);
		}
	}

	// Fallback if SkillMeta wasn't loaded for this class
	if (TabSkills.Num() == 0 && PC->LocalSkills.Num() > 0)
	{
		for (const FRanSkillInfo& S : PC->LocalSkills)
		{
			if (S.MainID == TargetBranchIdx || (S.MainID % 4) == PC->ActiveSkillTab)
			{
				FRanSkillMeta M;
				M.MainID = S.MainID;
				M.SubID = S.SubID;
				M.SkillClassIdx = S.MainID;
				TabSkills.Add(M);
			}
		}
	}

	if (TabSkills.Num() == 0)
	{
		PC->SkillListBox->AddSlot().AutoHeight().Padding(8.0f)
		[
			SNew(STextBlock).Font(NameFont).Text(FText::FromString(TEXT("ไม่มีทักษะในหมวดนี้"))).ColorAndOpacity(FSlateColor(PwSRGB(185, 192, 205)))
		];
		return;
	}

	for (int32 Row = 0; Row < TabSkills.Num(); Row += 2)
	{
		TSharedRef<SHorizontalBox> RowBox = SNew(SHorizontalBox);
		for (int32 Col = 0; Col < 2; ++Col)
		{
			const int32 Idx = Row + Col;
			if (Idx < TabSkills.Num())
			{
				const FRanSkillMeta& M = TabSkills[Idx];
				const uint32 Key = (static_cast<uint32>(M.MainID & 0xFFFF) << 16) | static_cast<uint32>(M.SubID & 0xFFFF);
				const int32* FoundLv = LearnedLevelMap.Find(Key);
				const bool bLearned = (FoundLv != nullptr);
				const int32 CurLv = bLearned ? *FoundLv : 0;
				const FString SkillName = Net->GetSkillName(M.MainID, M.SubID);

				TSharedPtr<FSlateBrush> Brush;
				FString Stem; int32 IX = 0, IY = 0;
				if (Net->GetSkillIconInfo(M.MainID, M.SubID, Stem, IX, IY))
				{
					Brush = PC->MakeRanIconBrush(Stem, IX, IY, 34.0f);
					if (Brush.IsValid()) PC->SkillWindowIconBrushes.Add(Brush);
				}

				int32 BookX = -1, BookY = -1;
				const bool bHasBook = (!bLearned && FindSkillBookInInventory(PC, M.MainID, M.SubID, BookX, BookY));

				TSharedRef<SWidget> ActionBtn = SNullWidget::NullWidget;
				if (bLearned && CurLv < M.MaxLevel)
				{
					ActionBtn = SNew(SBox).WidthOverride(22.0f).HeightOverride(22.0f)
					[
						SNew(SButton).ButtonStyle(&PC->RanButtonStyle).ContentPadding(FMargin(0.0f))
						.ToolTipText(FText::FromString(TEXT("อัปเกรดสกิล (+1)")))
						.OnClicked(FOnClicked::CreateUObject(PC, &ARanPlayerController::OnSkillUpClicked, M.MainID, M.SubID))
						[
							SNew(STextBlock).Font(SubFont).Text(FText::FromString(TEXT("+"))).ColorAndOpacity(FSlateColor(PwSRGB(255, 230, 100))).Justification(ETextJustify::Center)
						]
					];
				}
				else if (bHasBook)
				{
					ActionBtn = SNew(SBox).WidthOverride(42.0f).HeightOverride(22.0f)
					[
						SNew(SButton).ButtonStyle(&PC->SoftGoldButtonStyle).ContentPadding(FMargin(2.0f, 0.0f))
						.ToolTipText(FText::FromString(TEXT("เรียนสกิลจากตำราในกระเป๋า")))
						.OnClicked(FOnClicked::CreateLambda([PC, BookX, BookY]() {
							if (URanNetBridgeSubsystem* N = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								N->SendLearnSkill(BookX, BookY);
							}
							return FReply::Handled();
						}))
						[
							SNew(STextBlock).Font(SubFont).Text(FText::FromString(TEXT("เรียน"))).ColorAndOpacity(FSlateColor((PC->GetUiThemeMode() == 1) ? PwSRGB(36, 28, 14) : PwSRGB(255, 232, 130))).Justification(ETextJustify::Center)
						]
					];
				}

				const FString SubLine = bLearned
					? FString::Printf(TEXT("Lv.%d/%d  G%d"), CurLv, M.MaxLevel, M.Grade)
					: FString::Printf(TEXT("ยังไม่เรียน  Lv.%d  G%d"), M.LearnReqLevel, M.Grade);

				TSharedRef<SRanQuickSlotCell> Cell = SNew(SRanQuickSlotCell)
					.Controller(PC)
					.SlotKind(bLearned ? ERanQuickSlotKind::SkillBook : ERanQuickSlotKind::None)
					.MainID(bLearned ? M.MainID : -1)
					.SubID(bLearned ? M.SubID : -1)
					.ItemName(SkillName)
					.IconBrush(Brush)
					[
						SNew(SBorder).BorderImage(WhiteBrush)
						.BorderBackgroundColor(bLearned ? PwSRGB(18, 22, 28, 232) : PwSRGB(12, 13, 16, 210))
						.Padding(FMargin(4.0f, 3.0f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 5, 0)
							[
								SNew(SBox).WidthOverride(34.0f).HeightOverride(34.0f)
								[
									Brush.IsValid()
									? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Brush.Get()).ColorAndOpacity(bLearned ? FLinearColor::White : FLinearColor(0.42f, 0.44f, 0.48f, 0.65f)))
									: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(28, 30, 36, 240)))
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock).Font(NameFont).Text(FText::FromString(SkillName))
									.ColorAndOpacity(FSlateColor(bLearned ? PwSRGB(242, 245, 250) : PwSRGB(145, 152, 165)))
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock).Font(SubFont).Text(FText::FromString(SubLine))
									.ColorAndOpacity(FSlateColor(bLearned ? PwSRGB(165, 220, 255) : PwSRGB(135, 145, 160)))
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(3, 0, 0, 0)
							[
								ActionBtn
							]
						]
					];
				Cell->SetToolTip(BuildSkillToolTip(PC, M, CurLv, bLearned));

				RowBox->AddSlot().FillWidth(0.50f).Padding(2.0f)
				[
					SNew(SBorder).BorderImage(WhiteBrush)
					.BorderBackgroundColor(bLearned ? PwSRGB(72, 84, 102, 235) : PwSRGB(44, 46, 52, 210))
					.Padding(FMargin(1.0f))
					[
						Cell
					]
				];
			}
			else
			{
				RowBox->AddSlot().FillWidth(0.50f).Padding(2.0f)[ SNullWidget::NullWidget ];
			}
		}
		PC->SkillListBox->AddSlot().AutoHeight()[ RowBox ];
	}
}

// ============================================================================
// Character [C] — PutOn Tooltips, Resistances, PK/Bright/Living/Activity/Contrib
// ============================================================================

void FRanParityWindows::RefreshCharacterWindow(ARanPlayerController* PC)
{
	if (!PC) return;
	PC->UpdateCharacterRankDisplay();
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	// Sync rich hover tooltips on all equipped PutOn slots
	if (Net)
	{
		const TArray<FRanPutOnItemInfo> PutOnItems = Net->GetEquippedPutOnItems();
		for (auto& Pair : PC->EquipSlotImages)
		{
			const int32 SlotIdx = Pair.Key;
			if (!Pair.Value.IsValid()) continue;
			if (PutOnItems.IsValidIndex(SlotIdx) && PutOnItems[SlotIdx].IsValid())
			{
				const FRanPutOnItemInfo& Eq = PutOnItems[SlotIdx];
				FString Stem; int32 IX = 0, IY = 0, IType = 0;
				if (Net->GetItemIconInfo(Eq.MainID, Eq.SubID, Stem, IX, IY, IType))
				{
					TSharedPtr<FSlateBrush> Brush = PC->MakeRanIconBrush(Stem, IX, IY, 30.0f);
					if (Brush.IsValid())
					{
						PC->EquipSlotBrushes.Add(SlotIdx, Brush);
						Pair.Value->SetImage(Brush.Get());
						Pair.Value->SetVisibility(EVisibility::Visible);
					}
				}
				Pair.Value->SetToolTip(BuildItemToolTip(PC, Eq.MainID, Eq.SubID, nullptr, nullptr, &Eq, SlotIdx));
			}
			else if (!PC->LocalEquippedItems.Contains(SlotIdx))
			{
				Pair.Value->SetVisibility(EVisibility::Collapsed);
				Pair.Value->SetToolTip(TSharedPtr<IToolTip>());
			}
		}
	}

	if (!PC->CharInfoBodyTextBlock.IsValid()) return;
	const FRanCharProfile& P = PC->LocalCharProfile;

	// Compute total elemental resistances from EquippedPutOnItems + ItemStats.tsv
	int32 ResF = 0, ResI = 0, ResE = 0, ResP = 0, ResS = 0;
	if (Net)
	{
		for (const FRanPutOnItemInfo& Eq : Net->GetEquippedPutOnItems())
		{
			if (!Eq.IsValid()) continue;
			ResF += Eq.cRESIST_FIRE;
			ResI += Eq.cRESIST_ICE;
			ResE += Eq.cRESIST_ELEC;
			ResP += Eq.cRESIST_POISON;
			ResS += Eq.cRESIST_SPIRIT;
			FRanItemStatMeta Meta;
			if (Net->GetItemStatMeta(Eq.MainID, Eq.SubID, Meta))
			{
				ResF += Meta.ResistFire;
				ResI += Meta.ResistIce;
				ResE += Meta.ResistElec;
				ResP += Meta.ResistPoison;
				ResS += Meta.ResistSpirit;
			}
		}
	}

	if (PC->ActiveCharTab == 0)
	{
		int64 CharExpMax = Net ? Net->GetLocalExpMax() : P.ExpMax;
		if (Net)
		{
			const int64 TableExpMax = Net->GetExpMaxForLevel(FMath::Max(1, P.Level), (P.ClassFlags & 0x0030) != 0);
			if (!Net->IsConnected() || CharExpMax <= 0 || (CharExpMax == 100 && TableExpMax > 100))
			{
				if (TableExpMax > 0)
				{
					CharExpMax = TableExpMax;
				}
			}
		}
		const FRanCharDerivedStats Derived = Net ? Net->GetLocalDerivedCharStats() : FRanCharDerivedStats();
		const int32 ShowPow = (Derived.SumPow > 0) ? Derived.SumPow : P.Pow;
		const int32 ShowDex = (Derived.SumDex > 0) ? Derived.SumDex : P.Dex;
		const int32 ShowSpi = (Derived.SumSpi > 0) ? Derived.SumSpi : P.Spi;
		const int32 ShowStr = (Derived.SumStr > 0) ? Derived.SumStr : P.Str;
		const int32 ShowSta = (Derived.SumSta > 0) ? Derived.SumSta : P.Sta;
		const int32 ShowDmgLow = (Derived.DamageLow > 0) ? Derived.DamageLow : P.AP;
		const int32 ShowDmgHigh = (Derived.DamageHigh >= ShowDmgLow) ? Derived.DamageHigh : ShowDmgLow;
		const int32 ShowDef = (Derived.Defense > 0) ? Derived.Defense : P.DP;
		PC->CharInfoBodyTextBlock->SetText(FText::FromString(FString::Printf(
			TEXT("แต้มคงเหลือ : %d   (สกิล: %d)\n")
			TEXT("POW: %d  |  DEX: %d  |  SPI: %d\n")
			TEXT("STR: %d  |  STA: %d\n")
			TEXT("────────────────────\n")
			TEXT("โจมตี: %d~%d   ป้องกัน: %d\n")
			TEXT("แม่นยำ: %d   หลบหลีก: %d\n")
			TEXT("PA:%d  SA:%d  MA:%d\n")
			TEXT("HP:%d/%d  MP:%d/%d  SP:%d/%d  CP:%d/%d\n")
			TEXT("ต้านทาน: ไฟ %d | น้ำแข็ง %d | สายฟ้า %d | พิษ %d | จิต %d\n")
			TEXT("EXP: %lld / %lld\n")
			TEXT("เงิน: %lld Gold"),
			P.StatsPoint, P.SkillPoint,
			ShowPow, ShowDex, ShowSpi,
			ShowStr, ShowSta,
			ShowDmgLow, ShowDmgHigh, ShowDef,
			Derived.HitRate, Derived.AvoidRate,
			Derived.PA, Derived.SA, Derived.MA,
			PC->LocalVitals.HP, PC->LocalVitals.MaxHP,
			PC->LocalVitals.MP, PC->LocalVitals.MaxMP,
			PC->LocalVitals.SP, PC->LocalVitals.MaxSP,
			PC->LocalVitals.CP, PC->LocalVitals.MaxCP,
			ResF, ResI, ResE, ResP, ResS,
			PC->LocalExp, CharExpMax, PC->LocalMoney)));
	}
	else
	{
		const FString MapName = URanNetBridgeSubsystem::GetRanMapName(PC->CurrentMapMain, PC->CurrentMapSub);
		const FVector RanPos = PC->GetPawn() ? URanNetBridgeSubsystem::UnrealPosToRanPos(PC->GetPawn()->GetActorLocation()) : FVector::ZeroVector;
		PC->CharInfoBodyTextBlock->SetText(FText::FromString(FString::Printf(
			TEXT("แผนที่ : %s (%d,%d)  (%d, %d)\n")
			TEXT("ชื่อเสียง (Bright): %d   |   Living: %d\n")
			TEXT("PK Count: %d   |   Activity: %d\n")
			TEXT("Contribution: %d\n")
			TEXT("────────────────────\n")
			TEXT("ทักษะที่เรียน: %d  |  ไอเท็มกระเป๋า: %d\n")
			TEXT("ผู้เล่นใกล้เคียง: %d  |  มอน/NPC: %d"),
			*MapName, PC->CurrentMapMain, PC->CurrentMapSub, FMath::RoundToInt(RanPos.X), FMath::RoundToInt(RanPos.Z),
			P.Bright, P.Living,
			P.PKCount, P.ActivityPoint,
			P.ContributionPoint,
			PC->LocalSkills.Num(), PC->LocalInventory.Num(),
			PC->SpawnedPlayers.Num(), PC->SpawnedCrows.Num())));
	}
}

// ============================================================================
// Quest [T]
// ============================================================================

void FRanParityWindows::RefreshQuestWindow(ARanPlayerController* PC)
{
	if (!PC) return;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	for (int32 qt = 0; qt < 2; ++qt)
	{
		const bool bAct = (qt == ActiveQuestTab);
		if (QuestTabBorders[qt].IsValid()) QuestTabBorders[qt]->SetBorderBackgroundColor(bAct ? PwSRGB(212, 215, 220, 245) : PwSRGB(34, 38, 44, 235));
		if (QuestTabTexts[qt].IsValid()) QuestTabTexts[qt]->SetColorAndOpacity(FSlateColor(bAct ? PwSRGB(14, 14, 18) : PwSRGB(220, 224, 230)));
	}

	TArray<FRanQuestProgressInfo> List;
	if (Net)
	{
		List = (ActiveQuestTab == 0) ? Net->GetActiveQuests() : Net->GetCompletedQuests();
	}

	if (QuestListBox.IsValid())
	{
		QuestListBox->ClearChildren();
		if (List.Num() == 0)
		{
			QuestListBox->AddSlot().AutoHeight().Padding(4.0f)
			[
				SNew(STextBlock).Font(TinyFont)
				.Text(FText::FromString(ActiveQuestTab == 0 ? TEXT("(ยังไม่มีเควสต์ที่กำลังทำ — คุยกับ NPC เพื่อรับเควสต์)") : TEXT("(ยังไม่มีประวัติเควสต์ที่สำเร็จ)")))
				.ColorAndOpacity(FSlateColor(PwSRGB(160, 175, 195))).AutoWrapText(true)
			];
		}
		for (const FRanQuestProgressInfo& Q : List)
		{
			if (SelectedQuestID < 0) SelectedQuestID = Q.QuestID;
			FRanQuestMeta Meta;
			const bool bMeta = Net && Net->GetQuestMeta(Q.QuestID, Meta);
			const FString Title = (bMeta && !Meta.Title.IsEmpty()) ? Meta.Title : FString::Printf(TEXT("Quest #%d"), Q.QuestID);
			const bool bSel = (SelectedQuestID == Q.QuestID);
			const FString Label = FString::Printf(TEXT("%s [Step %d]%s"), *Title, Q.CurrentStep + 1, Q.bComplete ? TEXT(" (สำเร็จ)") : TEXT(""));

			QuestListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				MakeCompactButton(PC, Label, FOnClicked::CreateLambda([this, PC, QID = Q.QuestID]() {
					SelectedQuestID = QID;
					RefreshQuestWindow(PC);
					return FReply::Handled();
				}), 22.0f, bSel)
			];
		}
	}

	if (QuestDetailTitleText.IsValid() && QuestDetailBodyText.IsValid())
	{
		const FRanQuestProgressInfo* SelPtr = List.FindByPredicate([&](const FRanQuestProgressInfo& Q) { return Q.QuestID == SelectedQuestID; });
		if (SelPtr && Net)
		{
			FRanQuestMeta Meta;
			const bool bMeta = Net->GetQuestMeta(SelPtr->QuestID, Meta);
			QuestDetailTitleText->SetText(FText::FromString(bMeta && !Meta.Title.IsEmpty() ? Meta.Title : FString::Printf(TEXT("Quest #%d"), SelPtr->QuestID)));

			TArray<FString> StepTitles, StepObjs;
			Meta.StepTitles.ParseIntoArray(StepTitles, TEXT("|"), false);
			Meta.StepObjectives.ParseIntoArray(StepObjs, TEXT("|"), false);
			const FString StepTitle = StepTitles.IsValidIndex(SelPtr->CurrentStep) ? StepTitles[SelPtr->CurrentStep] : TEXT("-");
			const FString StepObj = StepObjs.IsValidIndex(SelPtr->CurrentStep) ? StepObjs[SelPtr->CurrentStep] : TEXT("-");

			const FString StatusSummary = FString::Printf(
				TEXT("คุย NPC: %s | ไอเท็ม: %s | มอนสเตอร์: %d (%s) | พื้นที่: %s"),
				SelPtr->bTalk ? TEXT("ครบ") : TEXT("รอ"),
				SelPtr->bQItem ? TEXT("ครบ") : TEXT("รอ"),
				SelPtr->NumMobKill,
				SelPtr->bMobKillAll ? TEXT("ครบ") : TEXT("กำลังทำ"),
				SelPtr->bReachZone ? TEXT("ถึงแล้ว") : TEXT("รอ"));
			QuestDetailBodyText->SetText(FText::FromString(FString::Printf(
				TEXT("%s\n\nขั้นตอน %d/%d: %s\nเป้าหมาย: %s\nสถานะ: %s\nรางวัล: %lld EXP | %lld Gold | SP+%d | Stat+%d"),
				*Meta.Desc,
				SelPtr->CurrentStep + 1, FMath::Max(1, Meta.StepCount), *StepTitle, *StepObj,
				*StatusSummary,
				Meta.RewardExp, Meta.RewardMoney, Meta.RewardSkillPoints, Meta.RewardStats)));
		}
		else
		{
			QuestDetailTitleText->SetText(FText::FromString(TEXT("ข้อมูลภารกิจ (Quest Info)")));
			QuestDetailBodyText->SetText(FText::FromString(FString::Printf(
				TEXT("คลังข้อมูล QuestRegistry.tsv: %d เควสต์\nรับเควสต์ใหม่ได้จาก NPC ที่มีไอคอนภารกิจ"),
				Net ? Net->GetQuestMetaCount() : 0)));
		}
	}
}

// ============================================================================
// World Map [M] + Friend List (3051/3058/3059)
// ============================================================================

void FRanParityWindows::RefreshWorldMapWindow(ARanPlayerController* PC, bool bForceReloadMapTex)
{
	if (!PC || !WorldMapCanvas.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	FString WldStem = PC->ActiveStreamedMapKey;
	if (Net)
	{
		if (!Net->GetMapAxisInfo(PC->CurrentMapMain, PC->CurrentMapSub, CurrentMapAxis))
		{
			CurrentMapAxis = FRanMapRegistryEntry();
		}
		if (WldStem.IsEmpty())
		{
			WldStem = Net->GetMapWldStem(PC->CurrentMapMain, PC->CurrentMapSub);
		}
	}

	const FString BaseName = !CurrentMapAxis.MinimapTex.IsEmpty()
		? FPaths::GetBaseFilename(CurrentMapAxis.MinimapTex).ToLower()
		: FString();
	const FString StemLower = WldStem.ToLower();
	const FString TexStem = !BaseName.IsEmpty() ? BaseName : FString::Printf(TEXT("minimap_%s"), *StemLower);

	if (bForceReloadMapTex || !LoadedWorldMapBrush.IsValid() || LoadedWorldMapTexStem != TexStem)
	{
		LoadedWorldMapTexStem = TexStem;
		LoadedWorldMapBrush.Reset();

		TArray<FString> CandidateStems;
		auto AddCand = [&CandidateStems](const FString& S)
		{
			if (!S.IsEmpty())
			{
				CandidateStems.AddUnique(S);
			}
		};
		AddCand(BaseName);
		AddCand(FString::Printf(TEXT("minimap_%s"), *StemLower));
		AddCand(FString::Printf(TEXT("%s_minimap_00"), *StemLower));
		AddCand(StemLower);
		if (!BaseName.IsEmpty())
		{
			AddCand(FString::Printf(TEXT("minimap_%s"), *BaseName));
		}
		if (StemLower == TEXT("clubwar_inzone"))
		{
			AddCand(TEXT("minimap_w_clubkill_in"));
		}

		UTexture2D* Tex = nullptr;
		for (const FString& Cand : CandidateStems)
		{
			Tex = PC->LoadRanUiTexture(Cand);
			if (Tex)
			{
				break;
			}
		}

		if (Tex)
		{
			const float TW = static_cast<float>(FMath::Max(Tex->GetSizeX(), 1));
			const float TH = static_cast<float>(FMath::Max(Tex->GetSizeY(), 1));
			const float U0 = (CurrentMapAxis.TexW > 1.0f) ? FMath::Clamp(CurrentMapAxis.PosL / CurrentMapAxis.TexW, 0.0f, 1.0f) : 0.0f;
			const float V0 = (CurrentMapAxis.TexH > 1.0f) ? FMath::Clamp(CurrentMapAxis.PosT / CurrentMapAxis.TexH, 0.0f, 1.0f) : 0.0f;
			const float U1 = (CurrentMapAxis.TexW > 1.0f && CurrentMapAxis.PosW > 1.0f) ? FMath::Clamp((CurrentMapAxis.PosL + CurrentMapAxis.PosW) / CurrentMapAxis.TexW, 0.0f, 1.0f) : 1.0f;
			const float V1 = (CurrentMapAxis.TexH > 1.0f && CurrentMapAxis.PosH > 1.0f) ? FMath::Clamp((CurrentMapAxis.PosT + CurrentMapAxis.PosH) / CurrentMapAxis.TexH, 0.0f, 1.0f) : 1.0f;

			LoadedWorldMapBrush = MakeShared<FSlateBrush>();
			LoadedWorldMapBrush->SetResourceObject(Tex);
			LoadedWorldMapBrush->ImageSize = FVector2D(TW, TH);
			LoadedWorldMapBrush->DrawAs = ESlateBrushDrawType::Image;
			LoadedWorldMapBrush->SetUVRegion(FBox2f(FVector2f(U0, V0), FVector2f(U1, V1)));
		}
	}

	TArray<FRanWorldMapMarker> Markers;
	if (Net)
	{
		for (const FRanCrowSpawnEntry& S : Net->GetMapSpawnsForStem(WldStem))
		{
			if (!S.bIsBoss && S.CrowType != 1) continue;
			FRanWorldMapMarker M;
			M.Kind = S.bIsBoss ? ERanWorldMapMarkerKind::Boss : ERanWorldMapMarkerKind::Npc;
			M.RanPos = S.RanPos;
			M.Label = S.Label;
			M.CrowMain = S.CrowMain;
			M.CrowSub = S.CrowSub;
			Markers.Add(M);
		}
		for (const FRanGateRegistryEntry& G : Net->GetMapGates(PC->CurrentMapMain, PC->CurrentMapSub))
		{
			FRanWorldMapMarker M;
			M.Kind = ERanWorldMapMarkerKind::Gate;
			M.RanPos = G.RanPos;
			M.Label = G.Label;
			M.GateID = G.GateID;
			M.DestMain = G.DestMain;
			M.DestSub = G.DestSub;
			Markers.Add(M);
		}
	}
	for (const auto& Pair : PC->PartyMembers)
	{
		if (const auto* RP = PC->SpawnedPlayers.Find(Pair.Key))
		{
			FRanWorldMapMarker M;
			M.Kind = ERanWorldMapMarkerKind::Party;
			M.RanPos = RP->LastRanPos;
			M.Label = Pair.Value.MemberName.IsEmpty() ? RP->DisplayName : Pair.Value.MemberName;
			Markers.Add(M);
		}
	}

	FVector PlayerRan = FVector::ZeroVector;
	float PlayerYaw = 0.0f;
	if (APawn* P = PC->GetPawn())
	{
		PlayerRan = URanNetBridgeSubsystem::UnrealPosToRanPos(P->GetActorLocation());
		PlayerYaw = P->GetActorRotation().Yaw;
	}

	WorldMapCanvas->SetMapData(CurrentMapAxis, LoadedWorldMapBrush, PlayerRan, PlayerYaw, Markers, bHasMoveDest, MoveDestRanPos);

	if (WorldMapTitleText.IsValid())
	{
		WorldMapTitleText->SetText(FText::FromString(PC->IsDevToolsEnabled()
			? FString::Printf(TEXT("%s (%d,%d) [%s]"), *URanNetBridgeSubsystem::GetRanMapName(PC->CurrentMapMain, PC->CurrentMapSub), PC->CurrentMapMain, PC->CurrentMapSub, *WldStem)
			: URanNetBridgeSubsystem::GetRanMapName(PC->CurrentMapMain, PC->CurrentMapSub)));
	}
	if (WorldMapCoordsText.IsValid() && !WorldMapCanvas->IsHovering())
	{
		const FIntPoint M50 = FRanMapProjection::ToMap50Readout(CurrentMapAxis, PlayerRan.X, PlayerRan.Z);
		WorldMapCoordsText->SetText(FText::FromString(FString::Printf(TEXT("เรา: %d, %d (Ran %.0f, %.0f)"), M50.X, M50.Y, PlayerRan.X, PlayerRan.Z)));
	}

	if (bForceReloadMapTex || !bFriendListBuiltForMapOpen)
	{
		bFriendListBuiltForMapOpen = true;
		RefreshFriendListUI(PC);
	}
}

void FRanParityWindows::RefreshFriendListUI(ARanPlayerController* PC)
{
	if (!PC || !WorldMapFriendListBox.IsValid()) return;
	WorldMapFriendListBox->ClearChildren();
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const TArray<FRanFriendInfo> Friends = Net ? Net->GetFriendList() : TArray<FRanFriendInfo>();

	if (Friends.Num() == 0)
	{
		WorldMapFriendListBox->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีรายชื่อเพื่อน)"))).ColorAndOpacity(FSlateColor(PwSRGB(145, 155, 170)))
		];
		return;
	}
	for (const FRanFriendInfo& F : Friends)
	{
		const FString Line = FString::Printf(TEXT("%s  (%s)"), *F.CharName, F.bOnline ? TEXT("ออนไลน์") : TEXT("ออฟไลน์"));
		WorldMapFriendListBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(STextBlock).Font(TinyFont).Text(FText::FromString(Line))
			.ColorAndOpacity(FSlateColor(F.bOnline ? PwSRGB(140, 255, 165) : PwSRGB(150, 155, 165)))
		];
	}
}

// ============================================================================
// Item Bank [B] (5x10 Icon Grid) + Game Menu [Esc/O]
// ============================================================================

void FRanParityWindows::RefreshItemBankWindow(ARanPlayerController* PC)
{
	if (!PC) return;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	if (!ChargedItemListBox.IsValid()) return;
	ChargedItemListBox->ClearChildren();
	const TArray<FRanChargedItemInfo> Items = Net ? Net->GetChargedItemList() : TArray<FRanChargedItemInfo>();

	if (ItemBankStatusText.IsValid())
	{
		ItemBankStatusText->SetText(FText::FromString(FString::Printf(TEXT("Item Bank: %d / 50 ช่อง"), Items.Num())));
	}

	constexpr int32 Cols = 5;
	constexpr int32 Rows = 10;
	for (int32 r = 0; r < Rows; ++r)
	{
		TSharedRef<SHorizontalBox> RowBox = SNew(SHorizontalBox);
		for (int32 c = 0; c < Cols; ++c)
		{
			const int32 SlotIdx = r * Cols + c;
			if (Items.IsValidIndex(SlotIdx))
			{
				const FRanChargedItemInfo& C = Items[SlotIdx];
				const FString Name = Net ? Net->GetItemName(C.MainID, C.SubID) : TEXT("ไอเท็ม");
				TSharedPtr<FSlateBrush> Brush;
				int32 IType = -1;
				if (Net)
				{
					FString Stem; int32 IX = 0, IY = 0;
					if (Net->GetItemIconInfo(C.MainID, C.SubID, Stem, IX, IY, IType))
					{
						Brush = GetCachedIconBrush(PC, Stem, IX, IY, 38.0f);
					}
				}
				const bool bIsDisguise = (Net && Net->IsDisguiseItem(C.MainID, C.SubID));

				TSharedRef<SRanQuickSlotCell> Cell = SNew(SRanQuickSlotCell)
					.Controller(PC)
					.SlotKind(ERanQuickSlotKind::ItemBankSlot)
					.SlotIndex(SlotIdx)
					.MainID(C.MainID)
					.SubID(C.SubID)
					.PosX(c)
					.PosY(r)
					.ItemType(IType)
					.bHasDisguise(bIsDisguise)
					.ItemName(Name)
					.IconBrush(Brush)
					.OnSlotClicked(FOnClicked::CreateLambda([this, PC, DwID = C.DwID, PurKey = C.PurKey, Name]() {
						PendingClaimDwID = DwID;
						PendingClaimPurKey = PurKey;
						PendingClaimItemName = Name;
						bItemBankConfirmOpen = true;
						if (ItemBankConfirmText.IsValid())
						{
							ItemBankConfirmText->SetText(FText::FromString(FString::Printf(TEXT("ต้องการรับ '%s' เข้ากระเป๋าใช่หรือไม่?"), *Name)));
						}
						RefreshVisibility(PC);
						return FReply::Handled();
					}))
					[
						SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(20, 24, 32, 235)).Padding(FMargin(1.0f))
						[
							Brush.IsValid()
							? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Brush.Get()))
							: StaticCastSharedRef<SWidget>(SNew(STextBlock).Font(TinyFont).Text(FText::FromString(Name.Left(4))).ColorAndOpacity(FSlateColor(FLinearColor::White)))
						]
					];
				Cell->SetToolTip(BuildItemToolTip(PC, C.MainID, C.SubID));

				RowBox->AddSlot().AutoWidth().Padding(1.5f)
				[
					SNew(SBox).WidthOverride(42.0f).HeightOverride(42.0f)
					[
						SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(85, 102, 128, 235)).Padding(FMargin(1.0f))
						[
							Cell
						]
					]
				];
			}
			else
			{
				RowBox->AddSlot().AutoWidth().Padding(1.5f)
				[
					SNew(SBox).WidthOverride(42.0f).HeightOverride(42.0f)
					[
						SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(44, 48, 56, 200)).Padding(FMargin(1.0f))
						[
							SNew(SRanQuickSlotCell)
							.Controller(PC)
							.SlotKind(ERanQuickSlotKind::ItemBankSlot)
							.SlotIndex(SlotIdx)
							.MainID(-1)
							.SubID(-1)
							.PosX(c)
							.PosY(r)
							[
								SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(14, 16, 20, 225))
							]
						]
					]
				];
			}
		}
		ChargedItemListBox->AddSlot().AutoHeight()[ RowBox ];
	}
}

void FRanParityWindows::ToggleGameMenu(ARanPlayerController* PC)
{
	if (!PC) return;
	PC->bGameMenuOpen = !PC->bGameMenuOpen;
	PC->PlayRanSfx(PC->bGameMenuOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	if (PC->bGameMenuOpen && GameMenuStatusText.IsValid())
	{
		GameMenuStatusText->SetText(FText::FromString(FString::Printf(TEXT("UEZEST v4.9.4  |  %s"),
			*URanNetBridgeSubsystem::GetRanMapName(PC->CurrentMapMain, PC->CurrentMapSub))));
	}
	PC->RefreshUIState();
}

// ============================================================================
// Dedicated FRIEND_WINDOW [F], PARTY_WINDOW [P] & FocusWhisperChat
// ============================================================================

void FRanParityWindows::ToggleFriendWindow(ARanPlayerController* PC)
{
	if (!PC) return;
	bFriendWindowOpen = !bFriendWindowOpen;
	PC->PlayRanSfx(bFriendWindowOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	if (bFriendWindowOpen)
	{
		if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendReqFriendList();
		}
		RefreshFriendWindow(PC);
	}
	PC->RefreshUIState();
}

void FRanParityWindows::CloseFriendWindow(ARanPlayerController* PC)
{
	bFriendWindowOpen = false;
	if (PC) PC->RefreshUIState();
}

void FRanParityWindows::TogglePartyWindow(ARanPlayerController* PC)
{
	if (!PC) return;
	bPartyWindowOpen = !bPartyWindowOpen;
	PC->PlayRanSfx(bPartyWindowOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	if (bPartyWindowOpen)
	{
		EditPartyItemOpt = FMath::Clamp(PC->ActivePartyGetItemRule, 0, 3);
		EditPartyMoneyOpt = FMath::Clamp(PC->ActivePartyGetMoneyRule, 0, 3);
		bEditPartyPrivate = PC->bActivePartyPrivate;
		bPartyOptSyncedFromNet = true;
		RefreshPartyWindow(PC);
	}
	PC->RefreshUIState();
}

void FRanParityWindows::ClosePartyWindow(ARanPlayerController* PC)
{
	bPartyWindowOpen = false;
	if (PC) PC->RefreshUIState();
}

void FRanParityWindows::FocusWhisperChat(ARanPlayerController* PC, const FString& TargetName)
{
	if (!PC || TargetName.IsEmpty() || !PC->ChatInputBox.IsValid()) return;
	PC->ChatInputBox->SetText(FText::FromString(FString::Printf(TEXT("/w %s "), *TargetName)));
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetKeyboardFocus(PC->ChatInputBox, EFocusCause::SetDirectly);
	}
}

void FRanParityWindows::RefreshFriendWindow(ARanPlayerController* PC)
{
	if (!PC) return;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const TArray<FRanFriendInfo> AllFriends = Net ? Net->GetFriendList() : TArray<FRanFriendInfo>();

	// Note: Juver2010 EMFRIEND_BLOCK == -1, EMFRIEND_BETRAY == 2 (shown offline in Friends tab)
	int32 NormalCount = 0;
	int32 BlockedCount = 0;
	for (const FRanFriendInfo& F : AllFriends)
	{
		if (F.CharFlag == -1) BlockedCount++;
		else NormalCount++;
	}

	const FString TabTitles[2] = {
		FString::Printf(TEXT("รายชื่อเพื่อน (%d)"), NormalCount),
		FString::Printf(TEXT("รายชื่อบล็อก (%d)"), BlockedCount)
	};
	for (int32 ft = 0; ft < 2; ++ft)
	{
		const bool bAct = (ft == ActiveFriendTab);
		if (FriendTabBorders[ft].IsValid())
		{
			FriendTabBorders[ft]->SetBorderBackgroundColor(bAct ? PwSRGB(212, 215, 220, 245) : PwSRGB(34, 38, 44, 235));
		}
		if (FriendTabTexts[ft].IsValid())
		{
			FriendTabTexts[ft]->SetText(FText::FromString(TabTitles[ft]));
			FriendTabTexts[ft]->SetColorAndOpacity(FSlateColor(bAct ? PwSRGB(14, 14, 18) : PwSRGB(220, 224, 230)));
		}
	}

	if (!FriendListBox.IsValid()) return;
	FriendListBox->ClearChildren();

	int32 ShownCount = 0;
	for (const FRanFriendInfo& F : AllFriends)
	{
		const bool bIsBlocked = (F.CharFlag == -1);
		if ((ActiveFriendTab == 0 && bIsBlocked) || (ActiveFriendTab == 1 && !bIsBlocked))
		{
			continue;
		}
		ShownCount++;
		const bool bOnlineEffective = (F.bOnline && F.CharFlag != 2 && !bIsBlocked);
		const bool bSelected = (!SelectedFriendName.IsEmpty() && SelectedFriendName == F.CharName);
		const FLinearColor DotCol = bIsBlocked
			? PwSRGB(235, 95, 95)
			: (bOnlineEffective ? PwSRGB(82, 238, 118) : PwSRGB(115, 122, 134));
		const FString StateText = bIsBlocked
			? TEXT("ถูกบล็อก")
			: (bOnlineEffective ? FString::Printf(TEXT("ออนไลน์ (Ch.%d)"), F.Channel) : TEXT("ออฟไลน์"));

		FriendListBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(bSelected ? PwSRGB(255, 212, 85, 245) : PwSRGB(54, 58, 68, 220))
			.Padding(FMargin(1.0f))
			[
				SNew(SButton)
				.ButtonStyle(&PC->SlotButtonStyle)
				.ContentPadding(FMargin(6.0f, 4.0f))
				.OnClicked(FOnClicked::CreateLambda([this, PC, Name = F.CharName]() {
					SelectedFriendName = Name;
					if (FriendStatusText.IsValid())
					{
						FriendStatusText->SetText(FText::FromString(FString::Printf(TEXT("เลือก: %s"), *Name)));
					}
					RefreshFriendWindow(PC);
					return FReply::Handled();
				}))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
					[
						SNew(SBox).WidthOverride(8.0f).HeightOverride(8.0f)
						[
							SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(DotCol)
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(TinyFont).Text(FText::FromString(F.CharName))
						.ColorAndOpacity(FSlateColor(bOnlineEffective ? FLinearColor::White : PwSRGB(160, 166, 178)))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(TinyFont).Text(FText::FromString(StateText))
						.ColorAndOpacity(FSlateColor(DotCol))
					]
				]
			]
		];
	}

	if (ShownCount == 0)
	{
		FriendListBox->AddSlot().AutoHeight().Padding(6.0f)
		[
			SNew(STextBlock).Font(TinyFont)
			.Text(FText::FromString(ActiveFriendTab == 0 ? TEXT("(ยังไม่มีรายชื่อเพื่อน)") : TEXT("(ยังไม่มีรายชื่อผู้ถูกบล็อก)")))
			.ColorAndOpacity(FSlateColor(PwSRGB(145, 155, 170)))
		];
	}
}

void FRanParityWindows::RefreshPartyWindow(ARanPlayerController* PC)
{
	if (!PC) return;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	const int32 NetPartyID = Net ? Net->GetActivePartyID() : -1;
	const int32 EffectivePartyID = (PC->ActivePartyID > 0) ? PC->ActivePartyID : NetPartyID;
	const int32 MasterID = Net ? Net->GetPartyMasterID() : 0;
	const int32 LocalGaeaID = Net ? Net->GetLocalGaeaID() : 0;
	const bool bAmIMaster = (MasterID > 0 && ((PC->CurrentGaeaID > 0 && MasterID == PC->CurrentGaeaID) || (LocalGaeaID > 0 && MasterID == LocalGaeaID)));

	TArray<FRanPartyMemberInfo> DisplayMembers;
	if (PC->PartyMembers.Num() > 0)
	{
		for (const auto& Pair : PC->PartyMembers)
		{
			DisplayMembers.Add(Pair.Value);
		}
	}
	else if (Net && Net->GetCachedPartyMembers().Num() > 0)
	{
		DisplayMembers = Net->GetCachedPartyMembers();
	}

	const bool bInParty = (EffectivePartyID > 0) || (DisplayMembers.Num() > 0);
	FString LeaderName = TEXT("-");
	for (const FRanPartyMemberInfo& M : DisplayMembers)
	{
		if (M.GaeaID == MasterID)
		{
			LeaderName = M.MemberName.IsEmpty() ? TEXT("หัวหน้าปาร์ตี้") : M.MemberName;
			break;
		}
	}

	if (PartyHeaderText.IsValid())
	{
		if (bInParty)
		{
			PartyHeaderText->SetText(FText::FromString(FString::Printf(
				TEXT("Party ID: #%d  |  สมาชิก: %d / 8  |  หัวหน้า: %s"),
				FMath::Max(1, EffectivePartyID), DisplayMembers.Num(), *LeaderName)));
		}
		else
		{
			PartyHeaderText->SetText(FText::FromString(TEXT("สถานะ: ยังไม่ได้เข้าร่วมปาร์ตี้ (คลิกขวาผู้เล่นอื่นเพื่อชวนปาร์ตี้)")));
		}
	}

	if (PartyInviteInlineBox.IsValid())
	{
		const bool bShowInv = (PC->bHasPendingPartyInvite && PC->PendingPartyMasterID > 0);
		PartyInviteInlineBox->SetVisibility(bShowInv ? EVisibility::Visible : EVisibility::Collapsed);
		if (bShowInv && PartyInviteInlineText.IsValid())
		{
			PartyInviteInlineText->SetText(FText::FromString(FString::Printf(TEXT("คำเชิญปาร์ตี้จาก: %s"), *PC->PendingPartyInviterName)));
		}
	}

	if (PartyMemberListBox.IsValid())
	{
		PartyMemberListBox->ClearChildren();
		if (DisplayMembers.Num() == 0)
		{
			PartyMemberListBox->AddSlot().AutoHeight().Padding(6.0f)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ไม่มีสมาชิกปาร์ตี้ในขณะนี้)"))).ColorAndOpacity(FSlateColor(PwSRGB(145, 155, 170)))
			];
		}
		else
		{
			for (const FRanPartyMemberInfo& M : DisplayMembers)
			{
				const bool bIsLeader = (M.GaeaID == MasterID);
				const bool bSelected = (SelectedPartyMemberGaeaID == M.GaeaID);
				const FString MemberName = M.MemberName.IsEmpty() ? FString::Printf(TEXT("สมาชิก #%d"), M.GaeaID) : M.MemberName;
				const FString ClassName = GetRanClassLabel(M.ClassFlags);
				const FString MapName = URanNetBridgeSubsystem::GetRanMapName(M.MapMainID, M.MapSubID);
				const float HpPct = FMath::Clamp(static_cast<float>(M.HP) / FMath::Max(1.0f, static_cast<float>(M.MaxHP)), 0.0f, 1.0f);
				const float MpPct = FMath::Clamp(static_cast<float>(M.MP) / FMath::Max(1.0f, static_cast<float>(M.MaxMP)), 0.0f, 1.0f);

				PartyMemberListBox->AddSlot().AutoHeight().Padding(0, 1.5f)
				[
					SNew(SBorder).BorderImage(WhiteBrush)
					.BorderBackgroundColor(bSelected ? PwSRGB(255, 212, 85, 245) : PwSRGB(54, 58, 68, 220))
					.Padding(FMargin(1.0f))
					[
						SNew(SButton)
						.ButtonStyle(&PC->SlotButtonStyle)
						.ContentPadding(FMargin(6.0f, 4.0f))
						.OnClicked(FOnClicked::CreateLambda([this, PC, GaeaID = M.GaeaID]() {
							SelectedPartyMemberGaeaID = GaeaID;
							RefreshPartyWindow(PC);
							return FReply::Handled();
						}))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
								[
									SNew(STextBlock).Font(TinyFont)
									.Text(FText::FromString(FString::Printf(TEXT("%s%s  Lv.%d  [%s]"), bIsLeader ? TEXT("★ ") : TEXT(""), *MemberName, M.Level, *ClassName)))
									.ColorAndOpacity(FSlateColor(bIsLeader ? PwSRGB(255, 228, 128) : FLinearColor::White))
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(STextBlock).Font(TinyFont).Text(FText::FromString(MapName)).ColorAndOpacity(FSlateColor(PwSRGB(145, 225, 255)))
								]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 3, 0)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(PC->GetThaiFont(7)).Text(FText::FromString(FString::Printf(TEXT("HP %d/%d"), M.HP, M.MaxHP))).ColorAndOpacity(FSlateColor(PwSRGB(255, 165, 165))) ]
									+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(5.0f)[ SNew(SProgressBar).Style(&PC->HPBarStyle).Percent(HpPct) ] ]
								]
								+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3, 0, 0, 0)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(PC->GetThaiFont(7)).Text(FText::FromString(FString::Printf(TEXT("MP %d/%d"), M.MP, M.MaxMP))).ColorAndOpacity(FSlateColor(PwSRGB(155, 205, 255))) ]
									+ SVerticalBox::Slot().AutoHeight()[ SNew(SBox).HeightOverride(5.0f)[ SNew(SProgressBar).Style(&PC->MPBarStyle).Percent(MpPct) ] ]
								]
							]
						]
					]
				];
			}
		}
	}

	if (!bPartyOptSyncedFromNet)
	{
		EditPartyItemOpt = FMath::Clamp(PC->ActivePartyGetItemRule, 0, 3);
		EditPartyMoneyOpt = FMath::Clamp(PC->ActivePartyGetMoneyRule, 0, 3);
		bEditPartyPrivate = PC->bActivePartyPrivate;
		bPartyOptSyncedFromNet = true;
	}

	if (PartyOptionSummaryText.IsValid())
	{
		PartyOptionSummaryText->SetText(FText::FromString(FString::Printf(
			TEXT("กติกาปัจจุบัน — ไอเท็ม: %s | เงิน: %s | %s"),
			GetPartyItemOptLabel(PC->ActivePartyGetItemRule),
			GetPartyMoneyOptLabel(PC->ActivePartyGetMoneyRule),
			PC->bActivePartyPrivate ? TEXT("ปาร์ตี้ส่วนตัว") : TEXT("เปิดรับสาธารณะ"))));
	}
	if (PartyItemOptText.IsValid()) PartyItemOptText->SetText(FText::FromString(GetPartyItemOptLabel(EditPartyItemOpt)));
	if (PartyMoneyOptText.IsValid()) PartyMoneyOptText->SetText(FText::FromString(GetPartyMoneyOptLabel(EditPartyMoneyOpt)));
	if (PartyPrivateToggleText.IsValid()) PartyPrivateToggleText->SetText(FText::FromString(bEditPartyPrivate ? TEXT("ส่วนตัว: เปิด") : TEXT("ส่วนตัว: ปิด")));
	const bool bCanLeaderManage = (bInParty && (bAmIMaster || MasterID == 0));
	if (PartyTransferLeaderBtnBox.IsValid())
	{
		PartyTransferLeaderBtnBox->SetVisibility(bCanLeaderManage ? EVisibility::Visible : EVisibility::Collapsed);
		PartyTransferLeaderBtnBox->SetEnabled(bCanLeaderManage);
	}
	if (PartyKickMemberBtnBox.IsValid())
	{
		PartyKickMemberBtnBox->SetVisibility(bCanLeaderManage ? EVisibility::Visible : EVisibility::Collapsed);
		PartyKickMemberBtnBox->SetEnabled(bCanLeaderManage);
	}
	if (PartyLeaderOptionsBox.IsValid())
	{
		PartyLeaderOptionsBox->SetVisibility(bInParty ? EVisibility::Visible : EVisibility::Collapsed);
		PartyLeaderOptionsBox->SetEnabled(bCanLeaderManage);
	}
}

void FRanParityWindows::ShowInspectWindow(ARanPlayerController* PC, const FRanInspectCharInfo& Info)
{
	if (!PC) return;
	CachedInspectInfo = Info;
	bInspectWindowOpen = true;

	if (InspectHeaderText.IsValid())
	{
		const FString ClubStr = Info.ClubName.IsEmpty() ? TEXT("-") : Info.ClubName;
		InspectHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("%s  (Lv.%d)  |  คลับ: %s"),
			*Info.CharName, Info.Level, *ClubStr)));
	}
	if (InspectStatsText.IsValid())
	{
		if (Info.bPrivate)
		{
			InspectStatsText->SetText(FText::FromString(TEXT("ตั้งค่าความเป็นส่วนตัว: แสดงเฉพาะอุปกรณ์ที่สวมใส่")));
		}
		else
		{
			InspectStatsText->SetText(FText::FromString(FString::Printf(
				TEXT("HP:%d  MP:%d  SP:%d  |  Attack: %d~%d  Def:%d  Hit:%d  Avoid:%d"),
				Info.HP, Info.MP, Info.SP, Info.DamageLow, Info.DamageHigh, Info.Def, Info.Hit, Info.Avoid)));
		}
	}

	if (InspectEquipListBox.IsValid())
	{
		InspectEquipListBox->ClearChildren();
		const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
		const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
		URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

		static const TCHAR* SlotLabels[20] = {
			TEXT("ศีรษะ"), TEXT("เสื้อ"), TEXT("กางเกง"), TEXT("ถุงมือ"), TEXT("รองเท้า"),
			TEXT("อาวุธหลัก"), TEXT("อาวุธรอง"), TEXT("สร้อยคอ"), TEXT("กำไล"), TEXT("แหวนซ้าย"),
			TEXT("แหวนขวา"), TEXT("อาวุธ 2 หลัก"), TEXT("อาวุธ 2 รอง"), TEXT("พาหนะ"), TEXT("เข็มขัด"),
			TEXT("ต่างหู"), TEXT("ประดับขวา"), TEXT("ประดับซ้าย"), TEXT("ตกแต่ง"), TEXT("ปีก")
		};

		int32 ShownCount = 0;
		const int32 NumSlots = FMath::Min(Info.PutOnItems.Num(), 20);
		for (int32 i = 0; i < NumSlots; ++i)
		{
			const FRanPutOnItemInfo& Item = Info.PutOnItems[i];
			if (!Item.IsValid()) continue;
			++ShownCount;
			const FString ItemName = Net ? Net->GetItemName(Item.MainID, Item.SubID) : TEXT("อุปกรณ์");
			const int32 EffGrade = FMath::Max(Item.cDAMAGE, Item.cDEFENSE);
			const FString GradeStr = (EffGrade > 0) ? FString::Printf(TEXT(" +%d"), EffGrade) : FString();
			TSharedPtr<FSlateBrush> Brush;
			if (Net)
			{
				FString Stem; int32 IX = 0, IY = 0, IType = 0;
				if (Net->GetItemIconInfo(Item.MainID, Item.SubID, Stem, IX, IY, IType))
				{
					Brush = GetCachedIconBrush(PC, Stem, IX, IY, 28.0f);
				}
			}

			TSharedRef<SBorder> Row = SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(52, 56, 66, 225)).Padding(FMargin(1.0f))
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(PwSRGB(16, 20, 26, 235)).Padding(FMargin(4.0f, 2.0f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
					[
						SNew(SBox).WidthOverride(28.0f).HeightOverride(28.0f)
						[
							Brush.IsValid() ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Brush.Get())) : SNullWidget::NullWidget
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(TinyFont)
						.Text(FText::FromString(FString::Printf(TEXT("[%s] %s%s"), SlotLabels[i], *ItemName, *GradeStr)))
						.ColorAndOpacity(FSlateColor(FLinearColor::White))
					]
				]
			];
			Row->SetToolTip(BuildItemToolTip(PC, Item.MainID, Item.SubID, nullptr, nullptr, &Item, i));
			InspectEquipListBox->AddSlot().AutoHeight().Padding(0, 1)[ Row ];
		}

		if (ShownCount == 0)
		{
			InspectEquipListBox->AddSlot().AutoHeight().Padding(6.0f)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ไม่พบอุปกรณ์ที่สวมใส่)"))).ColorAndOpacity(FSlateColor(PwSRGB(160, 175, 195)))
			];
		}
	}

	PC->RefreshUIState();
}

void FRanParityWindows::CloseInspectWindow(ARanPlayerController* PC)
{
	bInspectWindowOpen = false;
	if (PC) PC->RefreshUIState();
}

void FRanParityWindows::ShowFriendInviteModal(ARanPlayerController* PC, const FString& RequesterName)
{
	if (!PC) return;
	PendingFriendRequester = RequesterName;
	bFriendInviteOpen = true;
	if (FriendInviteText.IsValid())
	{
		FriendInviteText->SetText(FText::FromString(FString::Printf(TEXT("ผู้เล่น '%s' ต้องการเพิ่มคุณเป็นเพื่อน"), *RequesterName)));
	}
	PC->RefreshUIState();
}

void FRanParityWindows::CloseFriendInviteModal(ARanPlayerController* PC)
{
	bFriendInviteOpen = false;
	PendingFriendRequester.Empty();
	if (PC) PC->RefreshUIState();
}

// ============================================================================
// Feedback Callbacks
// ============================================================================

void FRanParityWindows::OnGrindingResult(ARanPlayerController* PC, bool bSucceeded, bool bReset, bool bTerminate, int32 AntiDisappear, int32 GrindFB)
{
	if (!PC) return;
	UE_LOG(LogTemp, Log, TEXT("[Grind] Result: Success=%d Reset=%d Terminate=%d Anti=%d FB=%d"),
		bSucceeded ? 1 : 0, bReset ? 1 : 0, bTerminate ? 1 : 0, AntiDisappear, GrindFB);
	const FString Msg = bSucceeded
		? TEXT("ตีบวกสำเร็จ!")
		: (bTerminate ? TEXT("ไอเท็มเสียหายจากการตีบวก") : (bReset ? TEXT("ระดับตีบวกรีเซ็ต") : TEXT("ตีบวกล้มเหลว")));
	if (GrindResultText.IsValid())
	{
		GrindResultText->SetText(FText::FromString(Msg));
	}
	PC->ShowSoftBanner(bSucceeded ? 0 : 1, TEXT("ผลการตีบวก (Grinding)"), Msg, 2.8f);
	PC->PlayRanSfx(bSucceeded ? TEXT("SFX_Ran_Grind_OK") : TEXT("SFX_Ran_Grind_Fail"), 0.78f);
	RefreshUpgradeWindow(PC);
}

void FRanParityWindows::OnNpcSellResult(ARanPlayerController* PC, bool bSuccess, const FString& Message)
{
	if (!PC) return;
	if (bSuccess)
	{
		PC->PlayRanSfx(TEXT("SFX_Ran_Shop_Sell"), 0.72f);
	}
	PC->ShowSoftBanner(bSuccess ? 0 : 3, TEXT("ขายไอเท็มให้ NPC"), Message, 2.4f);
	if (PC->bShopOpen) RefreshMarketUI(PC);
}

void FRanParityWindows::OnNpcShopPurchaseResult(ARanPlayerController* PC, bool bSuccess, int32 FeedbackCode, const FString& Message)
{
	if (!PC) return;
	if (bSuccess)
	{
		PC->PlayRanSfx(TEXT("SFX_Ran_Shop_Buy"), 0.72f);
	}
	if (NpcShopStatusText.IsValid()) NpcShopStatusText->SetText(FText::FromString(Message));
	PC->ShowSoftBanner(bSuccess ? 0 : 1, TEXT("NPC Shop Purchase"), Message, 2.5f);
	if (PC->bNpcShopOpen) RefreshNpcShopUI(PC);
}

void FRanParityWindows::OnNpcExchangeResult(ARanPlayerController* PC, bool bSuccess, int32 FeedbackCode, const FString& Message)
{
	if (!PC) return;
	if (NpcExchangeStatusText.IsValid()) NpcExchangeStatusText->SetText(FText::FromString(Message));
	PC->ShowSoftBanner(bSuccess ? 0 : 1, TEXT("NPC Item Exchange"), Message, 2.5f);
	if (PC->bNpcExchangeOpen) RefreshNpcExchangeUI(PC);
}

void FRanParityWindows::OnLearnSkillFeedback(ARanPlayerController* PC, int32 SkillMainID, int32 SkillSubID, int32 ItemMainID, int32 ItemSubID, int32 CheckCode)
{
	if (!PC) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (CheckCode == 0)
	{
		bool bFound = false;
		for (const FRanSkillInfo& S : PC->LocalSkills)
		{
			if (S.MainID == SkillMainID && S.SubID == SkillSubID) { bFound = true; break; }
		}
		if (!bFound)
		{
			FRanSkillInfo NewS;
			NewS.MainID = SkillMainID;
			NewS.SubID = SkillSubID;
			NewS.Level = 1;
			PC->LocalSkills.Add(NewS);
		}
		const FString LearnedName = (Net && !Net->GetSkillName(SkillMainID, SkillSubID).IsEmpty()) ? Net->GetSkillName(SkillMainID, SkillSubID) : TEXT("สกิลใหม่");
		PC->PlayRanSfx(TEXT("SFX_Ran_SkillLearn"), 0.78f);
		PC->ShowSoftBanner(0, TEXT("เรียนรู้สกิลสำเร็จ!"), LearnedName, 2.5f);
		PC->RefreshSkillWindowUI();
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[Skill] LearnSkill failed: (%d,%d) Code=%d"), SkillMainID, SkillSubID, CheckCode);
		PC->ShowSoftBanner(1, TEXT("เรียนสกิลไม่สำเร็จ"), TEXT("ไม่สามารถเรียนสกิลนี้ได้ในขณะนี้"), 2.5f);
	}
}

void FRanParityWindows::OnFriendListUpdated(ARanPlayerController* PC, const TArray<FRanFriendInfo>& Friends)
{
	bFriendListBuiltForMapOpen = true;
	RefreshFriendListUI(PC);
	RefreshFriendWindow(PC);
}

void FRanParityWindows::OnChargedItemListUpdated(ARanPlayerController* PC, const TArray<FRanChargedItemInfo>& Items)
{
	if (ItemBankStatusText.IsValid())
	{
		ItemBankStatusText->SetText(FText::FromString(FString::Printf(TEXT("Item Bank: %d / 50 ช่อง"), Items.Num())));
	}
	RefreshItemBankWindow(PC);
}

void FRanParityWindows::OnChargedItemGetFeedback(ARanPlayerController* PC, int32 FeedbackCode, int32 ItemMainID, int32 ItemSubID)
{
	if (!PC) return;
	UE_LOG(LogTemp, Log, TEXT("[ItemBank] ChargedItemGet (%d,%d) Code=%d"), ItemMainID, ItemSubID, FeedbackCode);
	bItemBankConfirmOpen = false;
	PC->ShowSoftBanner(FeedbackCode == 0 ? 0 : 1, TEXT("Item Bank"),
		FeedbackCode == 0 ? TEXT("รับไอเท็มเข้ากระเป๋าเรียบร้อยแล้ว") : TEXT("ไม่สามารถรับไอเท็มจาก Item Bank ได้"), 2.6f);
	RefreshItemBankWindow(PC);
	RefreshVisibility(PC);
}

// ============================================================================
// Paged -RanTestPanels & [Step7ParityAudit]
// ============================================================================

void FRanParityWindows::RunTestPanelsCommand(ARanPlayerController* PC)
{
	if (!PC) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	FString Page = TEXT("core1");
	FParse::Value(FCommandLine::Get(), TEXT("RanTestPanelsPage="), Page);
	Page = Page.ToLower().TrimStartAndEnd();
	if (FParse::Param(FCommandLine::Get(), TEXT("RanTestShopNpc")) && !FParse::Param(FCommandLine::Get(), TEXT("RanTestPanels")))
	{
		Page = TEXT("shop");
	}

	// Reset all windows first for clean non-overlapping page capture
	PC->bInventoryOpen = PC->bCharacterOpen = PC->bSkillWindowOpen = false;
	PC->bQuestWindowOpen = PC->bLargeMapOpen = PC->bItemMallOpen = PC->bItemBankOpen = false;
	PC->bNpcDialogOpen = PC->bShopOpen = PC->bNpcShopOpen = PC->bNpcExchangeOpen = false;
	PC->bUpgradeWindowOpen = PC->bSettingsOpen = PC->bStorageOpen = PC->bPMarketWindowOpen = PC->bGameMenuOpen = false;
	bFriendWindowOpen = bPartyWindowOpen = bItemBankConfirmOpen = false;

	if (Page == TEXT("phaseb"))
	{
		if (PhaseBTestMockCallback)
		{
			PhaseBTestMockCallback(PC);
		}
		else
		{
			bFriendWindowOpen = true;
			bPartyWindowOpen = true;
			PC->bItemBankOpen = true;
			RefreshFriendWindow(PC);
			RefreshPartyWindow(PC);
			RefreshItemBankWindow(PC);
		}
	}
	else if (Page == TEXT("core1"))
	{
		PC->bCharacterOpen = true;
		PC->bSkillWindowOpen = true;
		PC->bInventoryOpen = true;
		PC->RefreshCharacterUI();
		PC->RefreshSkillWindowUI();
		PC->RefreshInventoryUI();
	}
	else if (Page == TEXT("core2"))
	{
		PC->bQuestWindowOpen = true;
		PC->bLargeMapOpen = true;
		PC->bItemMallOpen = true;
		PC->bItemBankOpen = true;
		if (Net) Net->SendReqFriendList();
		if (Net) Net->SendGetChargedItemFromDB();
		RefreshQuestWindow(PC);
		RefreshWorldMapWindow(PC, true);
		RefreshItemBankWindow(PC);
	}
	else if (Page == TEXT("shop"))
	{
		FString ShopSub = TEXT("market");
		FParse::Value(FCommandLine::Get(), TEXT("RanTestShopSub="), ShopSub);
		ShopSub = ShopSub.ToLower().TrimStartAndEnd();

		int32 TargetMain = 8, TargetSub = 3, TargetGlob = 0;
		if (ShopSub == TEXT("npcshop")) { TargetMain = 9; TargetSub = 73; }
		else if (ShopSub == TEXT("exchange")) { TargetMain = 9; TargetSub = 70; }

		FString OverrideNpc;
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestShopNpc="), OverrideNpc))
		{
			FString MS, SS;
			if (OverrideNpc.Split(TEXT(","), &MS, &SS))
			{
				TargetMain = FCString::Atoi(*MS);
				TargetSub = FCString::Atoi(*SS);
			}
		}

		// Use spawned matching NPC if present in current map
		for (const auto& Pair : PC->SpawnedCrows)
		{
			if (Pair.Value.CrowType == 1 && Pair.Value.NativeMainID == TargetMain && Pair.Value.NativeSubID == TargetSub)
			{
				TargetGlob = Pair.Key;
				break;
			}
		}

		const FString NpcName = Net ? Net->GetCrowName(TargetMain, TargetSub) : TEXT("Echo Mart NPC");
		OpenDialogueForNpc(PC, NpcName, TargetGlob, TargetMain, TargetSub);
		if (ShopSub == TEXT("npcshop"))
		{
			OpenNpcShopForNpc(PC, TargetMain, TargetSub);
		}
		else if (ShopSub == TEXT("exchange"))
		{
			OpenExchangeForNpc(PC, TargetMain, TargetSub);
		}
		else
		{
			OpenMarketForNpc(PC, TargetMain, TargetSub, TargetGlob);
		}
	}
	else if (Page == TEXT("menu"))
	{
		PC->bSettingsOpen = false;
		PC->bGameMenuOpen = true;
		if (GameMenuStatusText.IsValid())
		{
			GameMenuStatusText->SetText(FText::FromString(FString::Printf(TEXT("UEZEST v4.9.4  |  %s"),
				*URanNetBridgeSubsystem::GetRanMapName(PC->CurrentMapMain, PC->CurrentMapSub))));
		}
	}

	PC->RefreshUIState();
	EmitStep7Audit(PC, Page);
}

void FRanParityWindows::EmitStep7Audit(ARanPlayerController* PC, const FString& ContextTag)
{
	if (!PC) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const int32 ItemStatsCnt = Net ? Net->GetItemStatsCount() : 0;
	const int32 SkillMetaCnt = Net ? Net->GetSkillMetaCount() : 0;
	const int32 QuestMetaCnt = Net ? Net->GetQuestMetaCount() : 0;
	const int32 NpcTalkCnt = Net ? Net->GetNpcTalkFileCount() : 0;
	const int32 CrowSaleCnt = Net ? Net->GetCrowSaleMetaCount() : 0;
	const int32 CrowSpawnCnt = Net ? Net->GetCrowSpawnCount() : 0;
	LastRenderedGunnerSkillCount = Net ? Net->GetSkillsForClassIndexRange(36, 39).Num() : 0;

	const FString AuditLine = FString::Printf(
		TEXT("[Step7ParityAudit] Page=%s ItemStats=%d SkillMeta=%d GunnerSkills=%d QuestMeta=%d NpcTalkFiles=%d CrowSaleMeta=%d CrowSpawns=%d DlgAnswers=%d MarketItems=%d NpcShopItems=%d ExchangeRecipes=%d OpenFlags=(I:%d C:%d K:%d T:%d M:%d B:%d F:%d P:%d Dlg:%d Mkt:%d NShop:%d Exch:%d Menu:%d)"),
		*ContextTag,
		ItemStatsCnt, SkillMetaCnt, LastRenderedGunnerSkillCount, QuestMetaCnt, NpcTalkCnt, CrowSaleCnt, CrowSpawnCnt,
		LastRenderedDialogueAnswers, LastRenderedMarketItems, LastRenderedNpcShopItems, LastRenderedExchangeRecipes,
		PC->bInventoryOpen ? 1 : 0, PC->bCharacterOpen ? 1 : 0, PC->bSkillWindowOpen ? 1 : 0,
		PC->bQuestWindowOpen ? 1 : 0, PC->bLargeMapOpen ? 1 : 0, (PC->bItemMallOpen || PC->bItemBankOpen) ? 1 : 0,
		bFriendWindowOpen ? 1 : 0, bPartyWindowOpen ? 1 : 0,
		PC->bNpcDialogOpen ? 1 : 0, PC->bShopOpen ? 1 : 0, PC->bNpcShopOpen ? 1 : 0, PC->bNpcExchangeOpen ? 1 : 0,
		PC->bGameMenuOpen ? 1 : 0);

	UE_LOG(LogTemp, Display, TEXT("%s"), *AuditLine);
	if (PC->IsStyle3AuditEnabled() || PC->IsDevToolsEnabled())
	{
		PC->AppendChatLine(AuditLine, 6);
	}
	const FString AuditLogPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanStep7Audit.txt"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(AuditLogPath), true);
	FFileHelper::SaveStringToFile(AuditLine + LINE_TERMINATOR, *AuditLogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

// ============================================================================
// Phase E (v4.7.0) M4: Bus Station UI, Taxi Card UI & Set Option Audit
// ============================================================================

int32 FRanParityWindows::CountBusTicketsInInventory(ARanPlayerController* PC) const
{
	if (!PC) return 0;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	int32 TotalTickets = 0;
	for (const FRanInvenItemInfo& Item : PC->LocalInventory)
	{
		if (Item.MainID < 0 || Item.SubID < 0 || Item.TurnNum <= 0) continue;
		int32 IType = -1;
		if (Net)
		{
			FString Stem;
			int32 IX = 0, IY = 0;
			Net->GetItemIconInfo(Item.MainID, Item.SubID, Stem, IX, IY, IType);
			if (IType != 8)
			{
				FRanItemStatMeta Meta;
				if (Net->GetItemStatMeta(Item.MainID, Item.SubID, Meta))
				{
					IType = Meta.ItemType;
				}
			}
		}
		if (IType == 8) // ITEM_TICKET
		{
			TotalTickets += Item.TurnNum;
		}
	}
	return TotalTickets;
}

void FRanParityWindows::OpenBusWindowForNpc(ARanPlayerController* PC, const FString& TalkFile, int32 NpcGlobID, const FString& ExplicitBusFile)
{
	if (!PC) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	BusNpcGlobID = (NpcGlobID > 0) ? NpcGlobID : ActiveNpcGlobID;

	FString ResolvedBusFile = ExplicitBusFile.TrimStartAndEnd();
	if (ResolvedBusFile.IsEmpty())
	{
		for (const FRanNpcTalkAnswer& Ans : CurrentDialoguePage.Answers)
		{
			if (!Ans.BusFile.TrimStartAndEnd().IsEmpty())
			{
				ResolvedBusFile = Ans.BusFile.TrimStartAndEnd();
				break;
			}
		}
	}
	if (ResolvedBusFile.IsEmpty() && Net && !TalkFile.IsEmpty())
	{
		// Scan all dialogue pages of TalkFile for any BusFile entry
		for (int32 PageID = 1; PageID <= 12; ++PageID)
		{
			FRanNpcDialoguePage Page;
			if (Net->GetNpcDialoguePage(TalkFile, PageID, Page))
			{
				for (const FRanNpcTalkAnswer& Ans : Page.Answers)
				{
					if (!Ans.BusFile.TrimStartAndEnd().IsEmpty())
					{
						ResolvedBusFile = Ans.BusFile.TrimStartAndEnd();
						break;
					}
				}
			}
			if (!ResolvedBusFile.IsEmpty()) break;
		}
	}
	if (ResolvedBusFile.IsEmpty())
	{
		ResolvedBusFile = TEXT("busstation.ini");
	}

	BusSourceFile = ResolvedBusFile;
	CachedBusStops = Net ? Net->GetBusStopsForSource(BusSourceFile) : TArray<FRanTransportStop>();
	if (CachedBusStops.Num() == 0 && Net && !BusSourceFile.Equals(TEXT("busstation.ini"), ESearchCase::IgnoreCase))
	{
		CachedBusStops = Net->GetBusStopsForSource(TEXT("busstation.ini"));
	}
	SelectedBusStopIdx = (CachedBusStops.Num() > 0) ? 0 : -1;
	bTaxiWindowOpen = false;
	bBusWindowOpen = true;
	RefreshBusWindow(PC);
	PC->RefreshUIState();
}

void FRanParityWindows::CloseBusWindow(ARanPlayerController* PC)
{
	bBusWindowOpen = false;
	if (PC)
	{
		PC->RefreshUIState();
	}
}

void FRanParityWindows::RefreshBusWindow(ARanPlayerController* PC)
{
	if (!PC) return;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	const int32 TicketCount = CountBusTicketsInInventory(PC);

	if (BusHeaderText.IsValid())
	{
		BusHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("สายรถบัส: %s (%d สถานี)"),
			BusSourceFile.IsEmpty() ? TEXT("busstation.ini") : *BusSourceFile,
			CachedBusStops.Num())));
	}
	if (BusTicketText.IsValid())
	{
		BusTicketText->SetText(FText::FromString(TicketCount > 0
			? FString::Printf(TEXT("ตั๋วรถบัส (Bus Ticket): %d ใบ (พร้อมใช้งาน)"), TicketCount)
			: TEXT("ตั๋วรถบัส (Bus Ticket): 0 ใบ (กรุณาพกตั๋วรถบัสในกระเป๋า)")));
		BusTicketText->SetColorAndOpacity(FSlateColor(TicketCount > 0 ? PwSRGB(145, 255, 165) : PwSRGB(255, 165, 120)));
	}

	if (BusStopListBox.IsValid())
	{
		BusStopListBox->ClearChildren();
		if (CachedBusStops.Num() == 0)
		{
			BusStopListBox->AddSlot().AutoHeight().Padding(6.0f)
			[
				SNew(STextBlock).Font(TinyFont)
				.Text(FText::FromString(TEXT("ไม่พบรายการสถานีรถบัสในข้อมูล")))
				.ColorAndOpacity(FSlateColor(PwSRGB(175, 185, 200)))
			];
		}
		else
		{
			for (int32 i = 0; i < CachedBusStops.Num(); ++i)
			{
				const FRanTransportStop& Stop = CachedBusStops[i];
				const bool bSelected = (i == SelectedBusStopIdx);
				const FString MapTitle = Stop.MapName.IsEmpty()
					? URanNetBridgeSubsystem::GetRanMapName(Stop.MapMain, Stop.MapSub)
					: Stop.MapName;
				const FString StopTitle = Stop.StopName.IsEmpty()
					? FString::Printf(TEXT("Stop #%d"), Stop.LinkID)
					: Stop.StopName;

				BusStopListBox->AddSlot().AutoHeight().Padding(0.0f, 1.5f)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(bSelected ? PwSRGB(205, 165, 72, 235) : PwSRGB(44, 50, 62, 225))
					.Padding(FMargin(1.0f))
					[
						SNew(SButton)
						.ButtonStyle(&PC->SlotButtonStyle)
						.ButtonColorAndOpacity(FLinearColor(1, 1, 1, 0))
						.ContentPadding(FMargin(6.0f, 4.0f))
						.OnClicked(FOnClicked::CreateLambda([this, PC, i]() {
							SelectedBusStopIdx = i;
							RefreshBusWindow(PC);
							return FReply::Handled();
						}))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
							[
								SNew(STextBlock).Font(TinyFont)
								.Text(FText::FromString(FString::Printf(TEXT("%s - %s"), *MapTitle, *StopTitle)))
								.ColorAndOpacity(FSlateColor(bSelected ? PwSRGB(255, 238, 165) : FLinearColor::White))
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(STextBlock).Font(TinyFont)
								.Text(FText::FromString(FString::Printf(TEXT("(%d, %d)"), Stop.MapMain, Stop.MapSub)))
								.ColorAndOpacity(FSlateColor(PwSRGB(160, 195, 230)))
							]
						]
					]
				];
			}
		}
	}

	if (BusStatusText.IsValid())
	{
		if (CachedBusStops.IsValidIndex(SelectedBusStopIdx))
		{
			const FRanTransportStop& Sel = CachedBusStops[SelectedBusStopIdx];
			BusStatusText->SetText(FText::FromString(FString::Printf(
				TEXT("ปลายทางที่เลือก: %s - %s [LinkID:%d]"),
				*Sel.MapName, *Sel.StopName, Sel.LinkID)));
		}
	}
}

void FRanParityWindows::OpenTaxiWindow(ARanPlayerController* PC, int32 InvenPosX, int32 InvenPosY)
{
	if (!PC) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	TaxiInvenPosX = InvenPosX;
	TaxiInvenPosY = InvenPosY;
	CachedTaxiStops = Net ? Net->GetTaxiStops() : TArray<FRanTransportStop>();
	SelectedTaxiStopIdx = (CachedTaxiStops.Num() > 0) ? 0 : -1;
	bBusWindowOpen = false;
	bTaxiWindowOpen = true;
	RefreshTaxiWindow(PC);
	PC->RefreshUIState();
}

void FRanParityWindows::CloseTaxiWindow(ARanPlayerController* PC)
{
	bTaxiWindowOpen = false;
	if (PC)
	{
		PC->RefreshUIState();
	}
}

void FRanParityWindows::RefreshTaxiWindow(ARanPlayerController* PC)
{
	if (!PC) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	const int64 BasicCharge = Net ? Net->GetTaxiBasicCharge() : 8000;

	if (TaxiHeaderText.IsValid())
	{
		TaxiHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("บริการแท็กซี่จาก %s (%d จุดหมาย)"),
			*URanNetBridgeSubsystem::GetRanMapName(PC->CurrentMapMain, PC->CurrentMapSub),
			CachedTaxiStops.Num())));
	}

	int64 SelectedCharge = BasicCharge;
	if (Net && CachedTaxiStops.IsValidIndex(SelectedTaxiStopIdx))
	{
		const FRanTransportStop& Sel = CachedTaxiStops[SelectedTaxiStopIdx];
		SelectedCharge = Net->GetCalcTaxiCharge(Sel.TaxiMapIdx, Sel.TaxiStopIdx, PC->CurrentMapMain, PC->CurrentMapSub);
	}
	if (TaxiFareSummaryText.IsValid())
	{
		const bool bCanAfford = (PC->LocalMoney >= SelectedCharge);
		TaxiFareSummaryText->SetText(FText::FromString(FString::Printf(
			TEXT("ค่าบริการรวม: %lld Gold (พื้นฐาน %lld G) | เงินของคุณ: %lld Gold"),
			SelectedCharge, BasicCharge, PC->LocalMoney)));
		TaxiFareSummaryText->SetColorAndOpacity(FSlateColor(bCanAfford ? PwSRGB(145, 235, 255) : PwSRGB(255, 130, 130)));
	}

	if (TaxiStopListBox.IsValid())
	{
		TaxiStopListBox->ClearChildren();
		if (CachedTaxiStops.Num() == 0)
		{
			TaxiStopListBox->AddSlot().AutoHeight().Padding(6.0f)
			[
				SNew(STextBlock).Font(TinyFont)
				.Text(FText::FromString(TEXT("ไม่พบรายการจุดหมายแท็กซี่ในข้อมูล")))
				.ColorAndOpacity(FSlateColor(PwSRGB(175, 185, 200)))
			];
		}
		else
		{
			for (int32 i = 0; i < CachedTaxiStops.Num(); ++i)
			{
				const FRanTransportStop& Stop = CachedTaxiStops[i];
				const bool bSelected = (i == SelectedTaxiStopIdx);
				const int64 StopCharge = Net
					? Net->GetCalcTaxiCharge(Stop.TaxiMapIdx, Stop.TaxiStopIdx, PC->CurrentMapMain, PC->CurrentMapSub)
					: (BasicCharge + Stop.Charge);
				const FString MapTitle = Stop.MapName.IsEmpty()
					? URanNetBridgeSubsystem::GetRanMapName(Stop.MapMain, Stop.MapSub)
					: Stop.MapName;
				const FString StopTitle = Stop.StopName.IsEmpty()
					? FString::Printf(TEXT("Zone #%d"), Stop.TaxiStopIdx)
					: Stop.StopName;

				TaxiStopListBox->AddSlot().AutoHeight().Padding(0.0f, 1.5f)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(bSelected ? PwSRGB(205, 165, 72, 235) : PwSRGB(44, 50, 62, 225))
					.Padding(FMargin(1.0f))
					[
						SNew(SButton)
						.ButtonStyle(&PC->SlotButtonStyle)
						.ButtonColorAndOpacity(FLinearColor(1, 1, 1, 0))
						.ContentPadding(FMargin(6.0f, 4.0f))
						.OnClicked(FOnClicked::CreateLambda([this, PC, i]() {
							SelectedTaxiStopIdx = i;
							RefreshTaxiWindow(PC);
							return FReply::Handled();
						}))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
							[
								SNew(STextBlock).Font(TinyFont)
								.Text(FText::FromString(FString::Printf(TEXT("%s - %s"), *MapTitle, *StopTitle)))
								.ColorAndOpacity(FSlateColor(bSelected ? PwSRGB(255, 238, 165) : FLinearColor::White))
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(STextBlock).Font(TinyFont)
								.Text(FText::FromString(FString::Printf(TEXT("%lld G"), StopCharge)))
								.ColorAndOpacity(FSlateColor(PwSRGB(255, 224, 110)))
							]
						]
					]
				];
			}
		}
	}

	if (TaxiStatusText.IsValid() && CachedTaxiStops.IsValidIndex(SelectedTaxiStopIdx))
	{
		const FRanTransportStop& Sel = CachedTaxiStops[SelectedTaxiStopIdx];
		TaxiStatusText->SetText(FText::FromString(FString::Printf(
			TEXT("ปลายทาง: %s - %s (%d,%d) | ค่าโดยสาร %lld G"),
			*Sel.MapName, *Sel.StopName, Sel.MapMain, Sel.MapSub, SelectedCharge)));
	}
}

void FRanParityWindows::OnBusFeedbackReceived(ARanPlayerController* PC, int32 FeedbackCode)
{
	if (BusStatusText.IsValid())
	{
		const FString Msg = (FeedbackCode == 1)
			? TEXT("ขึ้นรถบัสสำเร็จ! กำลังเดินทาง...")
			: ((FeedbackCode == 2) ? TEXT("ไม่พบตั๋วรถบัส (Bus Ticket) ในกระเป๋า") : TEXT("ไม่สามารถใช้บริการรถบัสได้"));
		BusStatusText->SetText(FText::FromString(Msg));
	}
	if (FeedbackCode == 1 && bBusWindowOpen)
	{
		CloseBusWindow(PC);
	}
}

void FRanParityWindows::OnTaxiFeedbackReceived(ARanPlayerController* PC, int32 FeedbackCode)
{
	const FString Msg = URanNetBridgeSubsystem::GetTaxiFeedbackMessage(FeedbackCode);
	if (TaxiStatusText.IsValid())
	{
		TaxiStatusText->SetText(FText::FromString(Msg));
	}
	if (FeedbackCode == 1 && bTaxiWindowOpen)
	{
		CloseTaxiWindow(PC);
	}
}

FString FRanParityWindows::BuildSetOptionTooltipAuditText(ARanPlayerController* PC, int32 SetID, int32& OutWidgetTextLen)
{
	OutWidgetTextLen = 0;
	if (!PC || SetID <= 0) return FString();
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return FString();

	FRanInvenItemInfo SyntheticItem;
	SyntheticItem.MainID = 0;
	SyntheticItem.SubID = 0;
	SyntheticItem.TurnNum = 1;
	SyntheticItem.SetItemID = SetID;

	// Find any real item referencing SetID for realistic icon/name if available
	for (const FRanInvenItemInfo& Inv : PC->LocalInventory)
	{
		if (Inv.SetItemID == SetID && Inv.MainID >= 0)
		{
			SyntheticItem = Inv;
			break;
		}
	}

	TSharedRef<IToolTip> Tip = BuildItemToolTip(PC, SyntheticItem.MainID, SyntheticItem.SubID, &SyntheticItem, nullptr, nullptr);
	FString CollectedText;
	TFunction<void(const TSharedPtr<SWidget>&)> GatherText = [&](const TSharedPtr<SWidget>& W)
	{
		if (!W.IsValid()) return;
		if (W->GetTypeAsString() == TEXT("STextBlock"))
		{
			const FString T = StaticCastSharedPtr<STextBlock>(W)->GetText().ToString();
			if (!T.IsEmpty())
			{
				if (!CollectedText.IsEmpty()) CollectedText += TEXT(" | ");
				CollectedText += T;
			}
		}
		if (FChildren* Kids = W->GetChildren())
		{
			for (int32 i = 0; i < Kids->Num(); ++i)
			{
				GatherText(Kids->GetChildAt(i));
			}
		}
	};
	GatherText(Tip->AsWidget());
	OutWidgetTextLen = CollectedText.Len();
	return CollectedText;
}
