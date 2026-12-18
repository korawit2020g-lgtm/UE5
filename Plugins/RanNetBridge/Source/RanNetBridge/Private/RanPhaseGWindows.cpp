#include "RanPhaseGWindows.h"
#include "RanGameMode.h"
#include "RanNetBridgeSubsystem.h"
#include "RanPlayerCharacter.h"
#include "RanParityWindows.h"
#include "RanRemotePlayerManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/DateTime.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	FORCEINLINE FLinearColor PgSRGB(uint8 R, uint8 G, uint8 B, uint8 A = 255)
	{
		return FLinearColor::FromSRGBColor(FColor(R, G, B, A));
	}

	TSharedRef<SWidget> MakePgPanelBg(TSharedRef<SWidget> Inner)
	{
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
		return SNew(SBorder)
			.BorderImage(White)
			.BorderBackgroundColor(PgSRGB(14, 16, 22, 235))
			.Padding(FMargin(6.0f))
			[
				Inner
			];
	}

	FString FormatDurationHMS(float SecondsF)
	{
		const int32 TotalSec = FMath::Max(0, FMath::FloorToInt(SecondsF));
		const int32 H = TotalSec / 3600;
		const int32 M = (TotalSec % 3600) / 60;
		const int32 S = TotalSec % 60;
		if (H > 0) return FString::Printf(TEXT("%02d:%02d:%02d"), H, M, S);
		return FString::Printf(TEXT("%02d:%02d"), M, S);
	}

	FString FormatPvpStateLabel(ERanPvpEventState St)
	{
		switch (St)
		{
		case ERanPvpEventState::Register: return TEXT("เปิดรับสมัคร (Register)");
		case ERanPvpEventState::Battle:   return TEXT("กำลังต่อสู้ (Battle)");
		case ERanPvpEventState::Reward:   return TEXT("แจกรางวัล (Reward)");
		default:                          return TEXT("ปิดรอบ (Ended)");
		}
	}

	FString FormatItemLabel(URanNetBridgeSubsystem* Net, int32 M, int32 S)
	{
		if (M == 65535 || M < 0) return TEXT("-");
		if (Net)
		{
			const FString Name = Net->GetItemName(M, S);
			if (!Name.IsEmpty() && !Name.StartsWith(TEXT("Item(")))
			{
				return Name;
			}
		}
		return FString::Printf(TEXT("Item(%d,%d)"), M, S);
	}

	FString NormalizeKeyName(const FString& RawKey)
	{
		return RawKey.TrimStartAndEnd().ToLower();
	}

	FORCEINLINE int32 PackSkillKey(int32 MainID, int32 SubID)
	{
		return ((MainID & 0xFFFF) << 16) | (SubID & 0xFFFF);
	}

	int32 ResolveItemTypeSafe(URanNetBridgeSubsystem* Net, int32 MainID, int32 SubID)
	{
		if (!Net || MainID < 0 || MainID == 65535) return -1;
		FRanItemStatMeta Meta;
		if (Net->GetItemStatMeta(MainID, SubID, Meta))
		{
			return Meta.ItemType;
		}
		FString Stem;
		int32 IX = 0, IY = 0, IType = -1;
		Net->GetItemIconInfo(MainID, SubID, Stem, IX, IY, IType);
		return IType;
	}
}

TSharedRef<SWidget> FRanPhaseGWindows::MakePgBtn(ARanPlayerController* PC, const FString& Label, FOnClicked OnClick, float Height, bool bAccent)
{
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	if (!PC)
	{
		return SNew(SButton).OnClicked(OnClick)[ SNew(STextBlock).Text(FText::FromString(Label)) ];
	}
	return SNew(SBox).HeightOverride(Height)
	[
		SNew(SBorder)
		.BorderImage(White)
		.BorderBackgroundColor(bAccent ? PgSRGB(198, 160, 74, 230) : PgSRGB(78, 86, 98, 220))
		.Padding(FMargin(1.0f))
		[
			SNew(SButton)
			.ButtonStyle(&PC->RanButtonStyle)
			.OnClicked(OnClick)
			.ContentPadding(FMargin(6.0f, 1.0f))
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(PC->GetThaiFont(8))
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FSlateColor(bAccent ? PgSRGB(255, 232, 148) : PgSRGB(235, 240, 248)))
				.ShadowOffset(FVector2D(1.0f, 1.0f))
				.ShadowColorAndOpacity(FLinearColor::Black)
			]
		]
	];
}

int32 FRanPhaseGWindows::CountBagItem(ARanPlayerController* PC, int32 M, int32 S)
{
	if (!PC || M < 0 || M == 65535) return 0;
	int32 Total = 0;
	for (const FRanInvenItemInfo& It : PC->LocalInventory)
	{
		if (It.MainID == M && It.SubID == S)
		{
			Total += FMath::Max(1, It.TurnNum);
		}
	}
	return Total;
}

void FRanPhaseGWindows::BuildWindows(ARanPlayerController* PC, TSharedPtr<SOverlay> RootOverlay)
{
	if (!PC || !RootOverlay.IsValid()) return;
	CachedPC = PC;
	Windows.Empty();
	TWeakObjectPtr<ARanPlayerController> WeakPC(PC);

	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);
	const FSlateFontInfo SmallFont = PC->GetThaiFont(9);
	const FSlateFontInfo HeadFont = PC->GetThaiFont(10);

	auto RegisterWin = [&](const FString& Key, const FString& Title, float W, float H, TSharedRef<SWidget> Body,
		EHorizontalAlignment HAlign = HAlign_Center, EVerticalAlignment VAlign = VAlign_Center)
	{
		TSharedPtr<SWidget> Box = SNew(SBox)
			.WidthOverride(W)
			.HeightOverride(H)
			.Visibility(EVisibility::Collapsed)
			[
				PC->MakeRanWindowFrame(Title, Body, true, FOnClicked::CreateLambda([this, WeakPC, Key]()
				{
					if (WeakPC.IsValid()) OpenWindowByKey(WeakPC.Get(), Key, false);
					return FReply::Handled();
				}))
			];
		FWindowSlot Slot;
		Slot.Key = Key;
		Slot.RootBox = Box;
		Slot.bOpen = false;
		Windows.Add(Key, Slot);

		RootOverlay->AddSlot()
			.HAlign(HAlign)
			.VAlign(VAlign)
			.Padding(FMargin(10.0f))
			[
				Box.ToSharedRef()
			];
	};

	// 1. itemmix
	{
		TSharedRef<SHorizontalBox> CatRow = SNew(SHorizontalBox);
		auto AddCatBtn = [&](const FString& Lbl, int32 Cat)
		{
			CatRow->AddSlot().AutoWidth().Padding(2.0f, 0.0f)
			[
				MakePgBtn(PC, Lbl, FOnClicked::CreateLambda([this, WeakPC, Cat]() { if (!WeakPC.IsValid()) return FReply::Handled(); ItemMixFilterCat = Cat; RefreshItemMix(WeakPC.Get()); return FReply::Handled(); }), 20.0f)
			];
		};
		AddCatBtn(TEXT("ทั้งหมด"), -1);
		AddCatBtn(TEXT("อาวุธ"), 0);
		AddCatBtn(TEXT("เกราะ"), 1);
		AddCatBtn(TEXT("เครื่องประดับ"), 2);
		AddCatBtn(TEXT("อื่นๆ"), 3);

		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(4.0f)[ CatRow ]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(4.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.48f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(ItemMixListBox, SVerticalBox) ])
				]
				+ SHorizontalBox::Slot().FillWidth(0.52f)
				[
					MakePgPanelBg(
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().FillHeight(1.0f)
						[
							SNew(SScrollBox) + SScrollBox::Slot()
							[
								SAssignNew(ItemMixDetailText, STextBlock).Font(SmallFont).AutoWrapText(true)
								.ColorAndOpacity(FSlateColor(PgSRGB(230, 236, 245)))
								.Text(FText::FromString(TEXT("เลือกสูตรผสมไอเท็มทางซ้าย")))
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
						[
							SAssignNew(ItemMixProgressText, STextBlock).Font(TinyFont)
							.ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 130)))
							.Text(FText::FromString(TEXT("สถานะ: พร้อมผสม")))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 4.0f)
						[
							SNew(SBox).HeightOverride(10.0f)
							[
								SNew(SBorder).BorderImage(White).BorderBackgroundColor(PgSRGB(26, 30, 38, 255)).Padding(FMargin(1.0f))
								[
									SAssignNew(ItemMixProgressFill, SBorder).BorderImage(White).BorderBackgroundColor(PgSRGB(75, 195, 255, 245))
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							MakePgBtn(PC, TEXT("เริ่มผสมไอเท็ม (Compound)"), FOnClicked::CreateLambda([this, WeakPC]()
							{
								if (!WeakPC.IsValid()) return FReply::Handled();
								if (URanNetBridgeSubsystem* Net = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
								{
									if (SelectedItemMixProductID >= 0) Net->SendItemCompoundStart(SelectedItemMixProductID);
								}
								return FReply::Handled();
							}), 24.0f, true)
						]
					)
				]
			];
		RegisterWin(TEXT("itemmix"), TEXT("ระบบผสมไอเท็ม (Item Mix)"), 560.0f, 420.0f, Body);
	}

	// 2. pandora
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(PandoraHeaderText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 228, 132)))
				.Text(FText::FromString(TEXT("Pandora Box — สุ่มรับไอเท็มหายาก 10 ช่อง")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("สุ่ม Gold (50k)"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendPandoraOpenBox(false); return FReply::Handled(); }), 22.0f, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("สุ่ม EP (10)"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendPandoraOpenBox(true); return FReply::Handled(); }), 22.0f, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("เคลียร์ผล"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendPandoraClearResults(); return FReply::Handled(); }), 22.0f) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakePgBtn(PC, TEXT("สลับ: ผลสุ่ม / ตารางของ"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); bPandoraCatalogTab = !bPandoraCatalogTab; RefreshPandora(WeakPC.Get()); return FReply::Handled(); }), 22.0f) ]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(PandoraGridBox, SVerticalBox) ])
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f, 6.0f, 4.0f)
			[
				SAssignNew(PandoraStatusText, STextBlock).Font(TinyFont).ColorAndOpacity(FSlateColor(PgSRGB(190, 215, 240))).Text(FText::FromString(TEXT("พร้อมใช้งาน")))
			];
		RegisterWin(TEXT("pandora"), TEXT("กล่องแพนโดร่า (Pandora Box)"), 540.0f, 420.0f, Body);
	}

	// 3. codex
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(CodexSummaryText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(160, 235, 255)))
				.Text(FText::FromString(TEXT("สมุดสะสมไอเท็ม (Item Codex)")))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(0, 0, 4, 0)
				[
					MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(CodexListBox, SVerticalBox) ])
				]
				+ SHorizontalBox::Slot().FillWidth(0.55f)
				[
					MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(CodexSlotsBox, SVerticalBox) ])
				]
			];
		RegisterWin(TEXT("codex"), TEXT("สมุดสะสมไอเท็ม (Codex)"), 540.0f, 400.0f, Body);
	}

	// 4. activity
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(ActivityHeaderText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
				.Text(FText::FromString(TEXT("ภารกิจความสำเร็จ (Activity)")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("ทั้งหมด"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); ActivityFilterMode = 0; ActivityPage = 0; RefreshActivity(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("กำลังทำ"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); ActivityFilterMode = 1; ActivityPage = 0; RefreshActivity(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[ MakePgBtn(PC, TEXT("สำเร็จ"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); ActivityFilterMode = 2; ActivityPage = 0; RefreshActivity(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("< ก่อนหน้า"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); ActivityPage = FMath::Max(0, ActivityPage - 1); RefreshActivity(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakePgBtn(PC, TEXT("ถัดไป >"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); ++ActivityPage; RefreshActivity(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(ActivityListBox, SVerticalBox) ])
			];
		RegisterWin(TEXT("activity"), TEXT("ความสำเร็จ & ฉายา (Activity)"), 560.0f, 430.0f, Body);
	}

	// 5. battlepass
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(BattlePassHeaderText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
				.Text(FText::FromString(TEXT("Battle Pass Season")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("ภารกิจรายวัน"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); BattlePassTab = 0; RefreshBattlePass(WeakPC.Get()); return FReply::Handled(); }), 22.0f, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("รางวัล Level 1-50"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); BattlePassTab = 1; RefreshBattlePass(WeakPC.Get()); return FReply::Handled(); }), 22.0f, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("เปิด Premium"), FOnClicked::CreateLambda([WeakPC]() {
					if (!WeakPC.IsValid()) return FReply::Handled();
					if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
					{
						for (const FRanInvenItemInfo& It : WeakPC->LocalInventory)
						{
							if (ResolveItemTypeSafe(N, It.MainID, It.SubID) == 98)
							{
								N->SendBattlePassPremiumCard(It.PosX, It.PosY);
								return FReply::Handled();
							}
						}
						WeakPC->ShowSoftBanner(3, TEXT("ไม่พบบัตร Premium"), TEXT("ต้องมีไอเท็ม Battle Pass Premium Card ในกระเป๋า"), 2.4f);
					}
					return FReply::Handled();
				}), 22.0f) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakePgBtn(PC, TEXT("อัป +1 Level"), FOnClicked::CreateLambda([WeakPC]() {
					if (!WeakPC.IsValid()) return FReply::Handled();
					if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
					{
						for (const FRanInvenItemInfo& It : WeakPC->LocalInventory)
						{
							if (ResolveItemTypeSafe(N, It.MainID, It.SubID) == 99)
							{
								N->SendBattlePassLevelUpCard(It.PosX, It.PosY);
								return FReply::Handled();
							}
						}
						WeakPC->ShowSoftBanner(3, TEXT("ไม่พบบัตร +1 Level"), TEXT("ต้องมีไอเท็ม Battle Pass Level-Up Card ในกระเป๋า"), 2.4f);
					}
					return FReply::Handled();
				}), 22.0f) ]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(BattlePassContentBox, SVerticalBox) ])
			];
		RegisterWin(TEXT("battlepass"), TEXT("แบทเทิลพาส (Battle Pass)"), 560.0f, 430.0f, Body);
	}

	// 6. dailylogin
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(DailyLoginHeaderText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(145, 240, 175)))
				.Text(FText::FromString(TEXT("ล็อกอินรายวัน 28 วัน (Daily Login)")))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(DailyLoginGridBox, SVerticalBox) ])
			];
		RegisterWin(TEXT("dailylogin"), TEXT("รางวัลล็อกอิน 28 วัน (Daily Login)"), 560.0f, 420.0f, Body);
	}

	// 7. partyfinder
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SAssignNew(PartyFinderMapText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
					.Text(FText::FromString(TEXT("แผนที่: ทั้งหมด")))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
				[
					MakePgBtn(PC, TEXT("เปลี่ยนแมพ"), FOnClicked::CreateLambda([this, WeakPC]()
					{
						if (!WeakPC.IsValid()) return FReply::Handled();
						if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							const int32 NumMaps = FMath::Max(1, N->GetPartyFinderMaps().Num());
							SelectedPartyFinderMapIdx = (SelectedPartyFinderMapIdx + 1) % NumMaps;
							RefreshPartyFinder(WeakPC.Get());
						}
						return FReply::Handled();
					}), 22.0f)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
				[
					MakePgBtn(PC, TEXT("ค้นหาปาร์ตี้"), FOnClicked::CreateLambda([this, WeakPC]()
					{
						if (!WeakPC.IsValid()) return FReply::Handled();
						if (PartyFinderSearchCD > 0.0f)
						{
							if (PartyFinderStatusText.IsValid())
								PartyFinderStatusText->SetText(FText::FromString(FString::Printf(TEXT("รอคูลดาวน์ค้นหา %.0f วินาที"), PartyFinderSearchCD)));
							return FReply::Handled();
						}
						if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							const auto& Maps = N->GetPartyFinderMaps();
							const int32 MapIdx = Maps.IsValidIndex(SelectedPartyFinderMapIdx) ? Maps[SelectedPartyFinderMapIdx].Index : 0;
							if (N->SendPartyFinderSearch(MapIdx)) PartyFinderSearchCD = 10.0f;
						}
						return FReply::Handled();
					}), 22.0f, true)
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(PartyFinderListBox, SVerticalBox) ])
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SAssignNew(PartyFinderPopupBox, SBorder)
				.BorderImage(White).BorderBackgroundColor(PgSRGB(36, 46, 62, 240)).Padding(FMargin(6.0f))
				.Visibility(EVisibility::Collapsed)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SAssignNew(PartyFinderPopupText, STextBlock).Font(TinyFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 232, 160))).AutoWrapText(true)
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 2, 0)
					[
						MakePgBtn(PC, TEXT("รับเข้าปาร์ตี้"), FOnClicked::CreateLambda([WeakPC]()
						{
							if (!WeakPC.IsValid()) return FReply::Handled();
							if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								FRanPartyFinderJoinRequest Q;
								if (N->GetPendingPartyFinderQuestion(Q)) N->SendPartyFinderReply(Q.PartyID, Q.CharID, true);
							}
							return FReply::Handled();
						}), 20.0f, true)
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakePgBtn(PC, TEXT("ปฏิเสธ"), FOnClicked::CreateLambda([WeakPC]()
						{
							if (!WeakPC.IsValid()) return FReply::Handled();
							if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								FRanPartyFinderJoinRequest Q;
								if (N->GetPendingPartyFinderQuestion(Q)) N->SendPartyFinderReply(Q.PartyID, Q.CharID, false);
							}
							return FReply::Handled();
						}), 20.0f)
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f, 6.0f, 4.0f)
			[
				SAssignNew(PartyFinderStatusText, STextBlock).Font(TinyFont).ColorAndOpacity(FSlateColor(PgSRGB(185, 205, 235))).Text(FText::FromString(TEXT("กดค้นหาเพื่อดูรายการปาร์ตี้")))
			];
		RegisterWin(TEXT("partyfinder"), TEXT("ค้นหาปาร์ตี้ (Party Finder)"), 500.0f, 410.0f, Body);
	}

	// 8. shopsearch
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
				[
					SAssignNew(ShopSearchInputBox, SEditableTextBox)
					.Font(SmallFont)
					.HintText(FText::FromString(TEXT("พิมพ์ชื่อไอเท็มที่ต้องการค้นหา...")))
					.OnTextChanged(FOnTextChanged::CreateLambda([this, WeakPC](const FText&) { if (WeakPC.IsValid()) RefreshShopSearch(WeakPC.Get()); }))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakePgBtn(PC, TEXT("ค้นหาร้านค้า"), FOnClicked::CreateLambda([this, WeakPC]()
					{
						if (!WeakPC.IsValid()) return FReply::Handled();
						if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							FRanShopSearchQuery Q;
							Q.ItemName = ShopSearchInputBox.IsValid() ? ShopSearchInputBox->GetText().ToString().TrimStartAndEnd() : FString();
							N->SendShopItemSearch(Q);
						}
						return FReply::Handled();
					}), 22.0f, true)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				MakePgPanelBg(SAssignNew(ShopSearchSuggestBox, SVerticalBox))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(ShopSearchResultBox, SVerticalBox) ])
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f, 6.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SAssignNew(ShopSearchPageText, STextBlock).Font(TinyFont).ColorAndOpacity(FSlateColor(PgSRGB(210, 224, 240))).Text(FText::FromString(TEXT("หน้า 1")))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 2, 0)
				[
					MakePgBtn(PC, TEXT("< ก่อนหน้า"), FOnClicked::CreateLambda([WeakPC]()
					{
						if (!WeakPC.IsValid()) return FReply::Handled();
						if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							N->SendShopItemSearchPage(FMath::Max(0, N->GetShopSearchCurrentPage() - 1));
						return FReply::Handled();
					}), 20.0f)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakePgBtn(PC, TEXT("ถัดไป >"), FOnClicked::CreateLambda([WeakPC]()
					{
						if (!WeakPC.IsValid()) return FReply::Handled();
						if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							N->SendShopItemSearchPage(N->GetShopSearchCurrentPage() + 1);
						return FReply::Handled();
					}), 20.0f)
				]
			];
		RegisterWin(TEXT("shopsearch"), TEXT("ค้นหาไอเท็มร้านตั้งขาย (Shop Search)"), 520.0f, 420.0f, Body);
	}

	// 9. gacha
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(GachaHeaderText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
				.Text(FText::FromString(TEXT("Gacha Promise: 0 / 29")))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(GachaCouponListBox, SVerticalBox) ])
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(GachaStatusText, STextBlock).Font(TinyFont).ColorAndOpacity(FSlateColor(PgSRGB(180, 230, 255)))
				.Text(FText::FromString(TEXT("เลือกคูปองกาชาในกระเป๋าเพื่อสุ่ม")))
			];
		RegisterWin(TEXT("gacha"), TEXT("กาชาสุ่มไอเท็ม (Gacha)"), 440.0f, 360.0f, Body);
	}

	// 10. bossviewer
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SAssignNew(BossViewerStatusText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
					.Text(FText::FromString(TEXT("ติดตามเวลาเกิดบอส (27 แมพ)")))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakePgBtn(PC, TEXT("อัปเดตสถานะบอส"), FOnClicked::CreateLambda([WeakPC]()
					{
						if (!WeakPC.IsValid()) return FReply::Handled();
						if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							for (const FRanBossDetailState& B : N->GetAllBossDetails())
							{
								N->SendBossDetailRequest(B.GlobID, B.MapMain, B.MapSub, B.MobMain, B.MobSub);
							}
						}
						return FReply::Handled();
					}), 20.0f, true)
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(BossViewerListBox, SVerticalBox) ])
			];
		RegisterWin(TEXT("bossviewer"), TEXT("ตารางเกิดบอส (Boss Viewer)"), 520.0f, 430.0f, Body);
	}

	// 11. platbuff
	{
		TSharedRef<SHorizontalBox> TypeRow = SNew(SHorizontalBox);
		static const TCHAR* BuffTypeLabels[5] = {
			TEXT("Hybrid\n+10 Hit/Avd"),
			TEXT("Setter\n+80 Def/+12 Avd"),
			TEXT("Melee\n+80 Mel/+12 Hit"),
			TEXT("Missile\n+80 Sht/+12 Hit"),
			TEXT("Energy\n+130 Ene/+40 Atk")
		};
		for (int32 idx = 0; idx < 5; ++idx)
		{
			const int32 TypeId = idx + 1; // 1-based 1..5 matching RanPhaseGProtocol.cpp
			TypeRow->AddSlot().FillWidth(0.2f).Padding(1.0f, 0.0f)
			[
				SNew(SBox).MinDesiredHeight(44.0f)
				[
					MakePgBtn(PC, BuffTypeLabels[idx], FOnClicked::CreateLambda([this, WeakPC, TypeId]() { if (!WeakPC.IsValid()) return FReply::Handled(); SelectedPlatBuffType = TypeId; RefreshPlatBuff(WeakPC.Get()); return FReply::Handled(); }), 44.0f)
				]
			];
		}

		TSharedRef<SHorizontalBox> DurRow = SNew(SHorizontalBox);
		static const TCHAR* DurLabels[3] = { TEXT("7 วัน"), TEXT("15 วัน"), TEXT("30 วัน") };
		for (int32 d = 0; d < 3; ++d)
		{
			DurRow->AddSlot().FillWidth(0.33f).Padding(1.0f, 0.0f)
			[
				MakePgBtn(PC, DurLabels[d], FOnClicked::CreateLambda([this, WeakPC, d]() { if (!WeakPC.IsValid()) return FReply::Handled(); SelectedPlatBuffDuration = d; RefreshPlatBuff(WeakPC.Get()); return FReply::Handled(); }), 22.0f)
			];
		}

		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(PlatBuffHeaderText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
				.Text(FText::FromString(TEXT("Platinum Buff — 5 สาย x 3 ระยะเวลา")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)[ TypeRow ]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)[ DurRow ]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)
				[
					MakePgBtn(PC, TEXT("สลับสกุลเงิน (Gold / EP)"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); bPlatBuffUseGold = !bPlatBuffUseGold; RefreshPlatBuff(WeakPC.Get()); return FReply::Handled(); }), 24.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(0.5f)
				[
					MakePgBtn(PC, TEXT("รับ Platinum Buff"), FOnClicked::CreateLambda([this, WeakPC]()
					{
						if (!WeakPC.IsValid()) return FReply::Handled();
						if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							N->SendPlatBuffRequest(SelectedPlatBuffType, SelectedPlatBuffDuration, bPlatBuffUseGold);
						return FReply::Handled();
					}), 24.0f, true)
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(
					SAssignNew(PlatBuffStatusText, STextBlock).Font(SmallFont).AutoWrapText(true)
					.ColorAndOpacity(FSlateColor(PgSRGB(210, 232, 250)))
					.Text(FText::FromString(TEXT("ยังไม่มี Platinum Buff")))
				)
			];
		RegisterWin(TEXT("platbuff"), TEXT("บัพแพลทินัม (Platinum Buff)"), 460.0f, 350.0f, Body);
	}

	// 12. gameitemshop (LiveShop)
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(LiveShopHeaderText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
				.Text(FText::FromString(TEXT("Game Item Shop — Topup / Online Point")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("Topup Point"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); LiveShopTab = 0; RefreshLiveShop(WeakPC.Get()); return FReply::Handled(); }), 20.0f, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("Online / Vote"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); LiveShopTab = 1; RefreshLiveShop(WeakPC.Get()); return FReply::Handled(); }), 20.0f, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("ใบเสร็จ"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); LiveShopTab = 2; RefreshLiveShop(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("โหลดร้าน"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendLiveShopOpen(); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakePgBtn(PC, TEXT("กู้คืนคำสั่ง"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendLiveShopRecover(); return FReply::Handled(); }), 20.0f) ]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.56f).Padding(0, 0, 4, 0)
				[
					MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(LiveShopCatalogBox, SVerticalBox) ])
				]
				+ SHorizontalBox::Slot().FillWidth(0.44f)
				[
					MakePgPanelBg(
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().FillHeight(1.0f)[ SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(LiveShopCartBox, SVerticalBox) ] ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
							[
								MakePgBtn(PC, TEXT("ส่งของขวัญ"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); bLiveShopGift = !bLiveShopGift; RefreshLiveShop(WeakPC.Get()); return FReply::Handled(); }), 20.0f)
							]
							+ SHorizontalBox::Slot().FillWidth(1.0f)
							[
								SAssignNew(LiveShopRecipientBox, SEditableTextBox).Font(TinyFont).HintText(FText::FromString(TEXT("ชื่อผู้รับของขวัญ")))
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
						[
							SAssignNew(LiveShopQuoteText, STextBlock).Font(TinyFont).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(180, 235, 255)))
							.Text(FText::FromString(TEXT("ตะกร้า: 0/10 รายการ")))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 2, 0)
							[
								MakePgBtn(PC, TEXT("คำนวณราคา (Quote)"), FOnClicked::CreateLambda([this, WeakPC]()
								{
									if (!WeakPC.IsValid()) return FReply::Handled();
									if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
									{
										const FString Recip = LiveShopRecipientBox.IsValid() ? LiveShopRecipientBox->GetText().ToString().TrimStartAndEnd() : FString();
										N->SendLiveShopQuote(LiveShopCart, bLiveShopGift, Recip);
									}
									return FReply::Handled();
								}), 22.0f)
							]
							+ SHorizontalBox::Slot().FillWidth(0.5f)
							[
								MakePgBtn(PC, TEXT("ยืนยันซื้อ (Commit)"), FOnClicked::CreateLambda([this, WeakPC]()
								{
									if (!WeakPC.IsValid()) return FReply::Handled();
									if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
									{
										const FRanLiveShopState& St = N->GetLiveShopState();
										const FString Recip = LiveShopRecipientBox.IsValid() ? LiveShopRecipientBox->GetText().ToString().TrimStartAndEnd() : FString();
										if (St.bHasPendingQuote)
										{
											N->SendLiveShopCommit(St.PendingOrderBytes, St.bQuoteGift ? St.QuoteRecipient : Recip);
											LiveShopCart.Reset();
										}
									}
									return FReply::Handled();
								}), 22.0f, true)
							]
						]
					)
				]
			];
		RegisterWin(TEXT("gameitemshop"), TEXT("ร้านค้าไอเท็มมอลล์ (Game Item Shop)"), 620.0f, 440.0f, Body);
	}

	// 13. personallock
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(PersonalLockSlotsBox, SVerticalBox)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
					[
						SAssignNew(LockPinInputBox, SEditableTextBox).Font(SmallFont).IsPassword(true).HintText(FText::FromString(TEXT("รหัส PIN 4 หลัก")))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
					[
						SAssignNew(LockPin2InputBox, SEditableTextBox).Font(SmallFont).IsPassword(true).HintText(FText::FromString(TEXT("ยืนยัน PIN 4 หลัก (เมื่อสร้าง/เปลี่ยน)")))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
					[
						SAssignNew(LockOldPinInputBox, SEditableTextBox).Font(SmallFont).IsPassword(true).HintText(FText::FromString(TEXT("PIN เดิม (เฉพาะเปลี่ยน PIN)")))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.33f).Padding(0, 0, 2, 0)
						[
							MakePgBtn(PC, TEXT("ล็อค/ปลดล็อค"), FOnClicked::CreateLambda([this, WeakPC]()
							{
								if (!WeakPC.IsValid()) return FReply::Handled();
								if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
								{
									const FString Pin = LockPinInputBox.IsValid() ? LockPinInputBox->GetText().ToString().TrimStartAndEnd() : FString();
									if (N->GetPersonalLockState(SelectedLockSlot).bLocked) N->SendPersonalLockInputPin(SelectedLockSlot, Pin);
									else N->SendPersonalLockRequest(SelectedLockSlot);
								}
								return FReply::Handled();
							}), 22.0f, true)
						]
						+ SHorizontalBox::Slot().FillWidth(0.33f).Padding(1, 0)
						[
							MakePgBtn(PC, TEXT("สร้าง PIN"), FOnClicked::CreateLambda([this, WeakPC]()
							{
								if (!WeakPC.IsValid()) return FReply::Handled();
								if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
								{
									const FString P1 = LockPinInputBox.IsValid() ? LockPinInputBox->GetText().ToString().TrimStartAndEnd() : FString();
									const FString P2 = LockPin2InputBox.IsValid() ? LockPin2InputBox->GetText().ToString().TrimStartAndEnd() : FString();
									N->SendPersonalLockCreatePin(SelectedLockSlot, P1, P2);
								}
								return FReply::Handled();
							}), 22.0f)
						]
						+ SHorizontalBox::Slot().FillWidth(0.34f).Padding(2, 0, 0, 0)
						[
							MakePgBtn(PC, TEXT("เปลี่ยน PIN"), FOnClicked::CreateLambda([this, WeakPC]()
							{
								if (!WeakPC.IsValid()) return FReply::Handled();
								if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
								{
									const FString OldP = LockOldPinInputBox.IsValid() ? LockOldPinInputBox->GetText().ToString().TrimStartAndEnd() : FString();
									const FString P1 = LockPinInputBox.IsValid() ? LockPinInputBox->GetText().ToString().TrimStartAndEnd() : FString();
									const FString P2 = LockPin2InputBox.IsValid() ? LockPin2InputBox->GetText().ToString().TrimStartAndEnd() : FString();
									N->SendPersonalLockChangePin(SelectedLockSlot, OldP, P1, P2);
								}
								return FReply::Handled();
							}), 22.0f)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 2, 0)
						[
							MakePgBtn(PC, TEXT("รีเซ็ต PIN"), FOnClicked::CreateLambda([this, WeakPC]()
							{
								if (!WeakPC.IsValid()) return FReply::Handled();
								if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendPersonalLockResetPin(SelectedLockSlot);
								return FReply::Handled();
							}), 20.0f)
						]
						+ SHorizontalBox::Slot().FillWidth(0.5f)
						[
							MakePgBtn(PC, TEXT("กู้คืน PIN"), FOnClicked::CreateLambda([this, WeakPC]()
							{
								if (!WeakPC.IsValid()) return FReply::Handled();
								if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendPersonalLockRecoverPin(SelectedLockSlot);
								return FReply::Handled();
							}), 20.0f)
						]
					]
				)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f, 6.0f, 4.0f)
			[
				SAssignNew(PersonalLockStatusText, STextBlock).Font(TinyFont).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(210, 224, 240)))
				.Text(FText::FromString(TEXT("เลือกช่องที่ต้องการจัดการรหัส PIN 4 หลัก")))
			];
		RegisterWin(TEXT("personallock"), TEXT("รหัสล็อคส่วนตัว (Personal Lock)"), 400.0f, 360.0f, Body);
	}

	// 14. autopilot
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(AutoPilotHeaderText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
				.Text(FText::FromString(TEXT("AutoPilot AI Helper")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SAssignNew(AutoPilotConfigText, STextBlock).Font(TinyFont).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(205, 226, 245)))
				.Text(FText::FromString(TEXT("รัศมีล่า: 300 | ตามหัวหน้า: ปิด | บัพซ้ำ: ปิด")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("รัศมี -50"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); DraftAutoPilotConfig.HuntRadius = FMath::Clamp(DraftAutoPilotConfig.HuntRadius - 50.0f, 50.0f, 500.0f); RefreshAutoPilot(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("รัศมี +50"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); DraftAutoPilotConfig.HuntRadius = FMath::Clamp(DraftAutoPilotConfig.HuntRadius + 50.0f, 50.0f, 500.0f); RefreshAutoPilot(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("ตามหัวหน้า"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); DraftAutoPilotConfig.bFollowLeader = !DraftAutoPilotConfig.bFollowLeader; RefreshAutoPilot(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakePgBtn(PC, TEXT("บัพซ้ำ"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); DraftAutoPilotConfig.bAutoReskill = !DraftAutoPilotConfig.bAutoReskill; RefreshAutoPilot(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(AutoPilotSkillPickBox, SVerticalBox) ])
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f, 6.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)
				[
					MakePgBtn(PC, TEXT("เริ่ม AutoPilot"), FOnClicked::CreateLambda([this, WeakPC]()
					{
						if (!WeakPC.IsValid()) return FReply::Handled();
						DraftAutoPilotConfig.HuntRadius = FMath::Clamp(DraftAutoPilotConfig.HuntRadius, 50.0f, 500.0f);
						if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendAutoPilotConfig(true, DraftAutoPilotConfig);
						WeakPC->bAutoBotEnabled = true;
						RefreshAutoPilot(WeakPC.Get());
						return FReply::Handled();
					}), 24.0f, true)
				]
				+ SHorizontalBox::Slot().FillWidth(0.5f)
				[
					MakePgBtn(PC, TEXT("หยุด AutoPilot"), FOnClicked::CreateLambda([this, WeakPC]()
					{
						if (!WeakPC.IsValid()) return FReply::Handled();
						if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendAutoPilotConfig(false, DraftAutoPilotConfig);
						WeakPC->bAutoBotEnabled = false;
						RefreshAutoPilot(WeakPC.Get());
						return FReply::Handled();
					}), 24.0f)
				]
			];
		RegisterWin(TEXT("autopilot"), TEXT("ระบบช่วยเล่นอัตโนมัติ (AutoPilot)"), 520.0f, 420.0f, Body);
	}

	// 15. help (Full 69-node HelpRegistry tree + search + TipRegistry)
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(HelpSearchBox, SEditableTextBox).Font(SmallFont)
				.HintText(FText::FromString(TEXT("ค้นหาหัวข้อในคู่มือ (Help Search)...")))
				.OnTextChanged(FOnTextChanged::CreateLambda([this, WeakPC](const FText&) { if (WeakPC.IsValid()) RefreshHelp(WeakPC.Get()); }))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SBorder).BorderImage(White).BorderBackgroundColor(PgSRGB(28, 36, 52, 235)).Padding(FMargin(6.0f, 4.0f))
				[
					SAssignNew(HelpTipBannerText, STextBlock).Font(TinyFont).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
					.Text(FText::FromString(TEXT("Tip: ยินดีต้อนรับสู่ UEZEST")))
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.42f).Padding(0, 0, 4, 0)
				[
					MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(HelpTreeListBox, SVerticalBox) ])
				]
				+ SHorizontalBox::Slot().FillWidth(0.58f)
				[
					MakePgPanelBg(
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
							[
								SAssignNew(HelpContentTitleText, STextBlock).Font(HeadFont).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(255, 228, 132)))
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SAssignNew(HelpContentBodyText, STextBlock).Font(SmallFont).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(228, 236, 248)))
							]
						]
					)
				]
			];
		RegisterWin(TEXT("help"), TEXT("คู่มือการเล่น (Help) [H]"), 620.0f, 450.0f, Body);
	}

	// 16. pbg
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(PbgHeaderText, STextBlock).Font(SmallFont).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
				.Text(FText::FromString(TEXT("Party BattleGrounds (PBG)")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("สมัคร/ยกเลิก"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendPbgRegister(!N->GetPbgState().bRegistered); return FReply::Handled(); }), 22.0f, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("เข้าสู่สนาม"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendPbgRejoin(); return FReply::Handled(); }), 22.0f, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("คะแนน"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendPbgScoreInfoRequest(); return FReply::Handled(); }), 22.0f) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("ฟื้นคืนชีพ"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendPbgReviveRequest(); return FReply::Handled(); }), 22.0f) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakePgBtn(PC, TEXT("ออกจากสนาม"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendPbgMapExit(); return FReply::Handled(); }), 22.0f) ]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(PbgScoreListBox, SVerticalBox) ])
			];
		RegisterWin(TEXT("pbg"), TEXT("Party BattleGrounds (PBG)"), 520.0f, 400.0f, Body);
	}

	// 17. woe
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(WoeHeaderText, STextBlock).Font(SmallFont).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
				.Text(FText::FromString(TEXT("War of Emperium (monaf_sg)")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("สมัคร/ยกเลิก"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendWoeRegister(!N->GetWoeState().bRegistered); return FReply::Handled(); }), 20.0f, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("เข้าสู่สนาม"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendWoeRejoin(); return FReply::Handled(); }), 20.0f, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("สถานะหอคอย"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendWoeTowerInfoRequest(); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("ฟื้นคืนชีพ"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendWoeReviveRequest(); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakePgBtn(PC, TEXT("ออกสนาม"), FOnClicked::CreateLambda([WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendWoeMapExit(); return FReply::Handled(); }), 20.0f) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("อันดับ Guild"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); WoeRankTab = 0; if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendWoeGuildRankingRequest(-1); RefreshWoe(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePgBtn(PC, TEXT("อันดับ Player"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); WoeRankTab = 1; if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendWoePlayerRankingRequest(-1); RefreshWoe(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakePgBtn(PC, TEXT("อันดับ Resu"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); WoeRankTab = 2; if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) N->SendWoeResuRankingRequest(-1); RefreshWoe(WeakPC.Get()); return FReply::Handled(); }), 20.0f) ]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(WoeRankListBox, SVerticalBox) ])
			];
		RegisterWin(TEXT("woe"), TEXT("War of Emperium (WoE)"), 540.0f, 420.0f, Body);
	}

	// 18. contrishop
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(ContriShopHeaderText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
				.Text(FText::FromString(TEXT("ร้านค้าแต้มผลงาน (Contribution Shop)")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 2.0f)
			[
				SAssignNew(ContriShopCatBox, SVerticalBox)
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(ContriShopListBox, SVerticalBox) ])
			];
		RegisterWin(TEXT("contrishop"), TEXT("ร้านค้าแต้มผลงาน (Contribution Shop)"), 520.0f, 410.0f, Body);
	}

	// 19. currencyshop
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(CurrencyShopHeaderText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
				.Text(FText::FromString(TEXT("ร้านค้าสกุลเงินพิเศษ (Currency Shop)")))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(CurrencyShopListBox, SVerticalBox) ])
			];
		RegisterWin(TEXT("currencyshop"), TEXT("ร้านค้าสกุลเงิน (Currency Shop)"), 520.0f, 410.0f, Body);
	}

	// 20. skillpurchase
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(SkillPurchaseHeaderText, STextBlock).Font(SmallFont).ColorAndOpacity(FSlateColor(PgSRGB(160, 235, 255)))
				.Text(FText::FromString(TEXT("ซื้อทักษะพิเศษ (Skill Purchase)")))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(SkillPurchaseListBox, SVerticalBox) ])
			];
		RegisterWin(TEXT("skillpurchase"), TEXT("ซื้อทักษะ (Skill Purchase)"), 480.0f, 390.0f, Body);
	}

	// 21. chaosmachine
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(ChaosMachineHeaderText, STextBlock).Font(SmallFont).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(255, 200, 130)))
				.Text(FText::FromString(TEXT("เครื่องหลอม Chaos Machine")))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 4.0f)
			[
				MakePgPanelBg(SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(ChaosMachineListBox, SVerticalBox) ])
			];
		RegisterWin(TEXT("chaosmachine"), TEXT("Chaos Machine"), 480.0f, 390.0f, Body);
	}

	// Extra A: AutoPotion Configuration Window
	{
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 4.0f)
			[
				SAssignNew(AutoPotionStatusText, STextBlock).Font(SmallFont).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
				.Text(FText::FromString(TEXT("ตั้งค่า AutoPotion (HP / MP / SP)")))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 3.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("เปิด/ปิด AutoPot"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); bDraftAutoPotActive = !bDraftAutoPotActive; RefreshAutoPotionUI(WeakPC.Get()); return FReply::Handled(); }), 22.0f, true) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("HP -5%"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); DraftAutoPotHP = FMath::Clamp(DraftAutoPotHP - 5.0f, 5.0f, 95.0f); RefreshAutoPotionUI(WeakPC.Get()); return FReply::Handled(); }), 22.0f) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakePgBtn(PC, TEXT("HP +5%"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); DraftAutoPotHP = FMath::Clamp(DraftAutoPotHP + 5.0f, 5.0f, 95.0f); RefreshAutoPotionUI(WeakPC.Get()); return FReply::Handled(); }), 22.0f) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 3.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("MP -5%"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); DraftAutoPotMP = FMath::Clamp(DraftAutoPotMP - 5.0f, 5.0f, 95.0f); RefreshAutoPotionUI(WeakPC.Get()); return FReply::Handled(); }), 22.0f) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ MakePgBtn(PC, TEXT("MP +5%"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); DraftAutoPotMP = FMath::Clamp(DraftAutoPotMP + 5.0f, 5.0f, 95.0f); RefreshAutoPotionUI(WeakPC.Get()); return FReply::Handled(); }), 22.0f) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePgBtn(PC, TEXT("SP -5%"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); DraftAutoPotSP = FMath::Clamp(DraftAutoPotSP - 5.0f, 5.0f, 95.0f); RefreshAutoPotionUI(WeakPC.Get()); return FReply::Handled(); }), 22.0f) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakePgBtn(PC, TEXT("SP +5%"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); DraftAutoPotSP = FMath::Clamp(DraftAutoPotSP + 5.0f, 5.0f, 95.0f); RefreshAutoPotionUI(WeakPC.Get()); return FReply::Handled(); }), 22.0f) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 6.0f)
			[
				MakePgBtn(PC, TEXT("บันทึกการตั้งค่า AutoPotion"), FOnClicked::CreateLambda([this, WeakPC]()
				{
					if (!WeakPC.IsValid()) return FReply::Handled();
					WeakPC->bAutoPotionEnabled = bDraftAutoPotActive;
					if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
					{
						N->SendAutoPotionConfig(bDraftAutoPotActive, DraftAutoPotHP, DraftAutoPotMP, DraftAutoPotSP);
					}
					RefreshAutoPotionUI(WeakPC.Get());
					return FReply::Handled();
				}), 24.0f, true)
			];
		SAssignNew(AutoPotionWindowBox, SBox).WidthOverride(360.0f).Visibility(EVisibility::Collapsed)
		[
			PC->MakeRanWindowFrame(TEXT("ตั้งค่า AutoPotion"), Body, true, FOnClicked::CreateLambda([this, WeakPC]()
			{
				bAutoPotionWindowOpen = false;
				if (WeakPC.IsValid()) RefreshVisibility(WeakPC.Get());
				return FReply::Handled();
			}))
		];
		RootOverlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ AutoPotionWindowBox.ToSharedRef() ];
	}

	// Extra B: Nurse Self-Buff Confirmation Dialog (ActionNo 34/35/36)
	{
		SAssignNew(NurseConfirmBox, SBox).WidthOverride(330.0f).Visibility(EVisibility::Collapsed)
		[
			PC->MakeRanWindowFrame(TEXT("บัพจากพยาบาล (Nurse Self-Buff)"),
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(8.0f)
				[
					SAssignNew(NurseConfirmText, STextBlock).Font(SmallFont).AutoWrapText(true)
					.ColorAndOpacity(FSlateColor(PgSRGB(235, 240, 248)))
					.Text(FText::FromString(TEXT("ยืนยันการรับบัพจากพยาบาล?")))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 2.0f, 8.0f, 8.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)
					[
						MakePgBtn(PC, TEXT("รับบัพ (ยืนยัน)"), FOnClicked::CreateLambda([this, WeakPC]()
						{
							if (WeakPC.IsValid())
							{
								if (auto* N = WeakPC->GetGameInstance() ? WeakPC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
								{
									N->SendNurseSelfBuff(NurseMode, NurseGlobID, NurseNativeID);
								}
							}
							bNurseConfirmOpen = false;
							if (WeakPC.IsValid()) RefreshVisibility(WeakPC.Get());
							return FReply::Handled();
						}), 24.0f, true)
					]
					+ SHorizontalBox::Slot().FillWidth(0.5f)
					[
						MakePgBtn(PC, TEXT("ยกเลิก"), FOnClicked::CreateLambda([this, WeakPC]()
						{
							bNurseConfirmOpen = false;
							if (WeakPC.IsValid()) RefreshVisibility(WeakPC.Get());
							return FReply::Handled();
						}), 24.0f)
					]
				],
				true,
				FOnClicked::CreateLambda([this, WeakPC]() { bNurseConfirmOpen = false; if (WeakPC.IsValid()) RefreshVisibility(WeakPC.Get()); return FReply::Handled(); }))
		];
		RootOverlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ NurseConfirmBox.ToSharedRef() ];
	}

	// Extra C: Feature Hub Launcher (clean access from System Menu without HUD clutter)
	{
		struct FHubItem { const TCHAR* Key; const TCHAR* Label; };
		static const FHubItem HubItems[] = {
			{ TEXT("itemmix"),       TEXT("ผสมไอเท็ม (Mix)") },
			{ TEXT("pandora"),       TEXT("แพนโดร่า (Pandora)") },
			{ TEXT("codex"),         TEXT("สมุดสะสม (Codex)") },
			{ TEXT("activity"),      TEXT("ความสำเร็จ (Activity)") },
			{ TEXT("battlepass"),    TEXT("Battle Pass") },
			{ TEXT("dailylogin"),    TEXT("ล็อกอิน 28 วัน") },
			{ TEXT("partyfinder"),   TEXT("หาปาร์ตี้ (Party)") },
			{ TEXT("shopsearch"),    TEXT("ค้นหาร้านตั้งขาย") },
			{ TEXT("gacha"),         TEXT("กาชา (Gacha)") },
			{ TEXT("bossviewer"),    TEXT("เวลาเกิดบอส (Boss)") },
			{ TEXT("platbuff"),      TEXT("Platinum Buff") },
			{ TEXT("gameitemshop"),  TEXT("Item Shop") },
			{ TEXT("personallock"),  TEXT("ล็อคส่วนตัว (PIN)") },
			{ TEXT("autopilot"),     TEXT("AutoPilot บอท") },
			{ TEXT("autopotion"),    TEXT("AutoPotion ยา") },
			{ TEXT("pbg"),           TEXT("PBG Battleground") },
			{ TEXT("woe"),           TEXT("War of Emperium") },
			{ TEXT("contrishop"),    TEXT("ร้านแต้มผลงาน") },
			{ TEXT("currencyshop"),  TEXT("ร้านสกุลเงิน") },
			{ TEXT("skillpurchase"), TEXT("ซื้อทักษะพิเศษ") },
			{ TEXT("chaosmachine"),  TEXT("Chaos Machine") },
			{ TEXT("help"),          TEXT("คู่มือการเล่น [H]") }
		};
		TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
		const int32 NumHub = UE_ARRAY_COUNT(HubItems);
		for (int32 idx = 0; idx < NumHub; idx += 2)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 col = 0; col < 2; ++col)
			{
				const int32 i = idx + col;
				if (i < NumHub)
				{
					const FString KeyStr(HubItems[i].Key);
					const FString LblStr(HubItems[i].Label);
					Row->AddSlot().FillWidth(0.5f).Padding(2.0f)
					[
						MakePgBtn(PC, LblStr, FOnClicked::CreateLambda([this, WeakPC, KeyStr]()
						{
							bFeatureHubOpen = false;
							if (WeakPC.IsValid()) OpenWindowByKey(WeakPC.Get(), KeyStr, true);
							return FReply::Handled();
						}), 24.0f)
					];
				}
			}
			Grid->AddSlot().AutoHeight()[ Row ];
		}
		SAssignNew(FeatureHubBox, SBox).WidthOverride(420.0f).Visibility(EVisibility::Collapsed)
		[
			PC->MakeRanWindowFrame(TEXT("ระบบเสริม UEZEST (Phase G Features)"),
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(8.0f)[ Grid ],
				true,
				FOnClicked::CreateLambda([this, WeakPC]() { bFeatureHubOpen = false; if (WeakPC.IsValid()) RefreshVisibility(WeakPC.Get()); return FReply::Handled(); }))
		];
		RootOverlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ FeatureHubBox.ToSharedRef() ];
	}

	// Extra D: Authentic Active Buff Bar (Top-Right below Minimap — collapsed unless active buffs exist!)
	{
		SAssignNew(BuffBarContainerBox, SBorder)
		.BorderImage(White)
		.BorderBackgroundColor(PgSRGB(14, 18, 26, 175))
		.Padding(FMargin(4.0f, 3.0f))
		.Visibility(EVisibility::Collapsed)
		[
			SAssignNew(BuffBarRowBox, SHorizontalBox)
		];
		RootOverlay->AddSlot()
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0.0f, 204.0f, 14.0f, 0.0f))
			[
				BuffBarContainerBox.ToSharedRef()
			];
	}
}

void FRanPhaseGWindows::RefreshVisibility(ARanPlayerController* PC)
{
	const bool bInWorld = (PC && PC->UIPhase == 2);
	for (auto& Pair : Windows)
	{
		if (Pair.Value.RootBox.IsValid())
		{
			Pair.Value.RootBox->SetVisibility((bInWorld && Pair.Value.bOpen) ? EVisibility::Visible : EVisibility::Collapsed);
		}
	}
	if (FeatureHubBox.IsValid())
	{
		FeatureHubBox->SetVisibility((bInWorld && bFeatureHubOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (AutoPotionWindowBox.IsValid())
	{
		AutoPotionWindowBox->SetVisibility((bInWorld && bAutoPotionWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (NurseConfirmBox.IsValid())
	{
		NurseConfirmBox->SetVisibility((bInWorld && bNurseConfirmOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (!bInWorld && BuffBarContainerBox.IsValid())
	{
		BuffBarContainerBox->SetVisibility(EVisibility::Collapsed);
	}
	else if (bInWorld)
	{
		RefreshBuffBar(PC);
	}
}

bool FRanPhaseGWindows::OpenWindowByKey(ARanPlayerController* PC, const FString& WindowKey, bool bVisible)
{
	if (!PC) return false;
	const FString K = NormalizeKeyName(WindowKey);

	if (K == TEXT("autopotion"))
	{
		bAutoPotionWindowOpen = bVisible;
		if (bVisible) RefreshAutoPotionUI(PC);
		RefreshVisibility(PC);
		return true;
	}
	if (K == TEXT("launcher") || K == TEXT("featurehub"))
	{
		bFeatureHubOpen = bVisible;
		RefreshVisibility(PC);
		return true;
	}

	FWindowSlot* Slot = Windows.Find(K);
	if (!Slot) return false;

	Slot->bOpen = bVisible;
	if (K == TEXT("help"))
	{
		PC->bHelpWindowOpen = bVisible;
	}
	else if (K == TEXT("gameitemshop"))
	{
		PC->bItemMallOpen = bVisible;
	}
	if (bVisible)
	{
		PC->PlayRanSfx(TEXT("SFX_Ran_UI_Open"), 0.55f);
		if (K == TEXT("gameitemshop"))
		{
			if (auto* N = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
			{
				N->SendLiveShopOpen();
			}
		}
		else if (K == TEXT("pbg"))
		{
			if (auto* N = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
			{
				N->SendPbgScoreInfoRequest();
			}
		}
		else if (K == TEXT("woe"))
		{
			if (auto* N = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
			{
				N->SendWoeTowerInfoRequest();
			}
		}
		RefreshDomain(PC, FName(*K));
	}
	else
	{
		PC->PlayRanSfx(TEXT("SFX_Ran_UI_Close"), 0.55f);
	}
	RefreshVisibility(PC);
	return true;
}

void FRanPhaseGWindows::CloseAllWindows(ARanPlayerController* PC)
{
	for (auto& Pair : Windows)
	{
		Pair.Value.bOpen = false;
	}
	bFeatureHubOpen = false;
	bAutoPotionWindowOpen = false;
	bNurseConfirmOpen = false;
	if (PC)
	{
		PC->bHelpWindowOpen = false;
		PC->bItemMallOpen = false;
		RefreshVisibility(PC);
	}
}

bool FRanPhaseGWindows::IsAnyWindowOpen() const
{
	if (bFeatureHubOpen || bAutoPotionWindowOpen || bNurseConfirmOpen) return true;
	for (const auto& Pair : Windows)
	{
		if (Pair.Value.bOpen) return true;
	}
	return false;
}

bool FRanPhaseGWindows::IsCursorOverWindow() const
{
	if (!FSlateApplication::IsInitialized() || !IsAnyWindowOpen()) return false;
	const FVector2D Cursor = FSlateApplication::Get().GetCursorPos();
	auto CheckWidget = [&](const TSharedPtr<SWidget>& W) -> bool
	{
		if (!W.IsValid() || W->GetVisibility() == EVisibility::Collapsed || W->GetVisibility() == EVisibility::Hidden) return false;
		const FGeometry Geom = W->GetTickSpaceGeometry();
		return Geom.GetAbsoluteSize().X > 1.0f && Geom.IsUnderLocation(Cursor);
	};
	if (CheckWidget(FeatureHubBox) || CheckWidget(AutoPotionWindowBox) || CheckWidget(NurseConfirmBox)) return true;
	for (const auto& Pair : Windows)
	{
		if (Pair.Value.bOpen && CheckWidget(Pair.Value.RootBox)) return true;
	}
	return false;
}

void FRanPhaseGWindows::SetActiveNpcContext(int32 CrowGlobID, int32 CrowMainID, int32 CrowSubID, const FString& ShopFile)
{
	ActiveNpcGlobID = CrowGlobID;
	ActiveNpcMainID = CrowMainID;
	ActiveNpcSubID = CrowSubID;
	ActiveNpcShopFile = ShopFile;
}

void FRanPhaseGWindows::OpenNurseSelfBuffConfirm(ARanPlayerController* PC, int32 Mode, int32 CrowGlobID, int32 CrowMainID, int32 CrowSubID)
{
	NurseMode = FMath::Clamp(Mode, 0, 2);
	NurseGlobID = CrowGlobID;
	NurseNativeID = (CrowMainID & 0xFFFF) | ((CrowSubID & 0xFFFF) << 16);
	bNurseConfirmOpen = true;
	if (NurseConfirmText.IsValid())
	{
		const TCHAR* ModeDesc = (NurseMode == 0)
			? TEXT("รับบัพฟื้นฟูพลังพื้นฐาน (Basic Assist Only)")
			: ((NurseMode == 2) ? TEXT("รับบัพต่อสู้ชุดเต็ม (Full Buff - No BA)") : TEXT("รับบัพครบทุกชนิดจากพยาบาล (Full Buff)"));
		NurseConfirmText->SetText(FText::FromString(FString::Printf(TEXT("ต้องการ %s ใช่หรือไม่?"), ModeDesc)));
	}
	RefreshVisibility(PC);
}

void FRanPhaseGWindows::ToggleFeatureHub(ARanPlayerController* PC)
{
	bFeatureHubOpen = !bFeatureHubOpen;
	if (PC) PC->PlayRanSfx(bFeatureHubOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	RefreshVisibility(PC);
}

void FRanPhaseGWindows::ToggleAutoPotionWindow(ARanPlayerController* PC)
{
	bAutoPotionWindowOpen = !bAutoPotionWindowOpen;
	if (bAutoPotionWindowOpen && PC) RefreshAutoPotionUI(PC);
	RefreshVisibility(PC);
}

void FRanPhaseGWindows::Tick(ARanPlayerController* PC, float DeltaTime)
{
	if (!PC || PC->UIPhase != 2) return;

	if (PartyFinderSearchCD > 0.0f) PartyFinderSearchCD = FMath::Max(0.0f, PartyFinderSearchCD - DeltaTime);
	if (PartyFinderJoinCD > 0.0f) PartyFinderJoinCD = FMath::Max(0.0f, PartyFinderJoinCD - DeltaTime);

	if (const FWindowSlot* ItemMixSlot = Windows.Find(TEXT("itemmix")))
	{
		if (ItemMixSlot->bOpen)
		{
			if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
			{
				if (Net->IsItemCompoundTaskActive())
				{
					const float Ratio = FMath::Clamp(Net->GetItemCompoundTaskProgressRatio(), 0.0f, 1.0f);
					if (ItemMixProgressText.IsValid())
					{
						ItemMixProgressText->SetText(FText::FromString(FString::Printf(TEXT("กำลังผสมไอเท็ม... %.0f%%"), Ratio * 100.0f)));
					}
					if (ItemMixProgressFill.IsValid())
					{
						ItemMixProgressFill->SetRenderTransform(FSlateRenderTransform(FScale2D(FMath::Max(0.02f, Ratio), 1.0f)));
					}
				}
			}
		}
	}

	BossViewerTickAccum += DeltaTime;
	if (BossViewerTickAccum >= 1.0f)
	{
		BossViewerTickAccum = 0.0f;
		if (const FWindowSlot* BossSlot = Windows.Find(TEXT("bossviewer")))
		{
			if (BossSlot->bOpen) RefreshBossViewer(PC);
		}
		if (const FWindowSlot* DailySlot = Windows.Find(TEXT("dailylogin")))
		{
			if (DailySlot->bOpen) RefreshDailyLogin(PC);
		}
		if (const FWindowSlot* PlatSlot = Windows.Find(TEXT("platbuff")))
		{
			if (PlatSlot->bOpen) RefreshPlatBuff(PC);
		}
	}

	BuffBarRefreshAccum += DeltaTime;
	if (BuffBarRefreshAccum >= 0.5f)
	{
		BuffBarRefreshAccum = 0.0f;
		RefreshBuffBar(PC);
	}

	ExecuteAutoPilotClientTick(PC, DeltaTime);
}

void FRanPhaseGWindows::ExecuteAutoPilotClientTick(ARanPlayerController* PC, float DeltaTime)
{
	if (!PC || PC->UIPhase != 2) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const FRanAutoPilotState& ApState = Net->GetAutoPilotState();
	const bool bApActive = ApState.bActive || PC->bAutoBotEnabled;
	if (!bApActive) return;

	APawn* MyPawn = PC->GetPawn();
	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(MyPawn);
	if (!RanChar || PC->LocalVitals.HP <= 0) return;

	const FRanAutoPilotConfigData& Cfg = ApState.bActive ? ApState.Config : DraftAutoPilotConfig;
	const float RadiusUE = FMath::Clamp(Cfg.HuntRadius, 50.0f, 500.0f) * 10.0f;

	AutoPilotAttackTimer -= DeltaTime;
	AutoPilotSupportTimer -= DeltaTime;
	AutoPilotConsumableTimer -= DeltaTime;

	// Follow party leader if enabled
	if (Cfg.bFollowLeader && PC->PartyMembers.Num() > 0)
	{
		for (const auto& PM : PC->PartyMembers)
		{
			if (PM.Key != PC->CurrentGaeaID)
			{
				if (ARanPlayerController::FSyncedEntity* LeaderEnt = PC->SpawnedPlayers.Find(PM.Key))
				{
					if (AActor* LeaderActor = LeaderEnt->Actor.Get())
					{
						if (FVector::Dist2D(RanChar->GetActorLocation(), LeaderActor->GetActorLocation()) > 450.0f)
						{
							RanChar->MoveToWorldLocation(LeaderActor->GetActorLocation());
						}
					}
				}
				break;
			}
		}
	}

	// Decrement per-slot support skill cooldowns
	for (auto It = AutoPilotSupportCooldowns.CreateIterator(); It; ++It)
	{
		It.Value() -= DeltaTime;
		if (It.Value() <= 0.0f)
		{
			It.RemoveCurrent();
		}
	}

	// Support skills / Auto-Reskill: cycle through ALL configured SupportSkillKeys with per-slot cooldowns
	if (AutoPilotSupportTimer <= 0.0f && Cfg.bAutoReskill && Cfg.SupportSkillKeys.Num() > 0)
	{
		const int32 NumSup = Cfg.SupportSkillKeys.Num();
		for (int32 off = 0; off < NumSup; ++off)
		{
			const int32 Idx = (AutoPilotSupportSeqIdx + off) % NumSup;
			const int32 SupKey = Cfg.SupportSkillKeys[Idx];
			if (AutoPilotSupportCooldowns.Contains(SupKey)) continue;

			bool bTriggered = false;
			for (int32 s = 0; s < PC->SkillHotbar.Num(); ++s)
			{
				if (PackSkillKey(PC->SkillHotbar[s].MainID, PC->SkillHotbar[s].SubID) == SupKey)
				{
					PC->TriggerSkillSlot(s);
					bTriggered = true;
					break;
				}
			}
			AutoPilotSupportCooldowns.Add(SupKey, 12.0f);
			AutoPilotSupportSeqIdx = (Idx + 1) % NumSup;
			AutoPilotSupportTimer = bTriggered ? 1.5f : 0.4f;
			break;
		}
	}

	// Pet Food (ItemType 36) & Buff Card (ItemType 103) consumable bind
	if (AutoPilotConsumableTimer <= 0.0f)
	{
		AutoPilotConsumableTimer = 15.0f;
		if (Cfg.PetFoodMain != 65535 && Net->GetActivePetType() >= 0)
		{
			for (const FRanInvenItemInfo& It : PC->LocalInventory)
			{
				if (It.MainID == Cfg.PetFoodMain && It.SubID == Cfg.PetFoodSub)
				{
					Net->SendPetGiveFood(It.PosX, It.PosY, Net->GetActivePetType());
					break;
				}
			}
		}
		if (Cfg.BuffCardMain != 65535)
		{
			for (const FRanInvenItemInfo& It : PC->LocalInventory)
			{
				if (It.MainID == Cfg.BuffCardMain && It.SubID == Cfg.BuffCardSub)
				{
					Net->SendUsePotion(It.PosX, It.PosY);
					break;
				}
			}
		}
	}

	// Attack skill rotation inside HuntRadius
	if (AutoPilotAttackTimer <= 0.0f)
	{
		AutoPilotAttackTimer = 1.6f;

		int32 BestMobID = 0;
		float BestDistSq = RadiusUE * RadiusUE;
		FVector Anchor = RanChar->GetActorLocation();
		if (ApState.bHasMarker && !ApState.MarkerPos.IsNearlyZero())
		{
			Anchor = FRanRemotePlayerManager::SnapPosToGround(PC, ApState.MarkerPos, 52.0f);
		}
		for (const auto& Pair : PC->SpawnedCrows)
		{
			const ARanPlayerController::FSyncedEntity& Ent = Pair.Value;
			if (Ent.bIsNpc || Ent.bIsDead) continue;
			AActor* MobActor = Ent.Actor.Get();
			if (!MobActor) continue;
			const float D2 = FVector::DistSquared2D(Anchor, MobActor->GetActorLocation());
			if (D2 <= BestDistSq)
			{
				BestDistSq = D2;
				BestMobID = Pair.Key;
			}
		}
		if (BestMobID > 0)
		{
			if (ARanPlayerController::FSyncedEntity* MobEnt = PC->SpawnedCrows.Find(BestMobID))
			{
				PC->SelectedTargetCrowType = 2;
				PC->SelectedTargetID = BestMobID;
				PC->SelectedTargetName = MobEnt->DisplayName;
				PC->SelectedTargetActor = MobEnt->Actor;
				PC->SelectedTargetHP = MobEnt->NowHP;
				PC->SelectedTargetMaxHP = MobEnt->MaxHP;
			}
			bool bUsedConfigured = false;
			if (Cfg.AttackSkillKeys.Num() > 0)
			{
				const int32 TargetSkillKey = Cfg.AttackSkillKeys[AutoPilotSkillSeqIdx % Cfg.AttackSkillKeys.Num()];
				++AutoPilotSkillSeqIdx;
				for (int32 s = 0; s < PC->SkillHotbar.Num(); ++s)
				{
					const int32 HotKey = PackSkillKey(PC->SkillHotbar[s].MainID, PC->SkillHotbar[s].SubID);
					if (HotKey == TargetSkillKey)
					{
						PC->TriggerSkillSlot(s);
						bUsedConfigured = true;
						break;
					}
				}
			}
			if (!bUsedConfigured)
			{
				PC->TriggerSkillSlot(0);
			}
		}
		PC->PickupNearestLoot();
	}
}

void FRanPhaseGWindows::RefreshBuffBar(ARanPlayerController* PC)
{
	if (!PC || !BuffBarContainerBox.IsValid() || !BuffBarRowBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net)
	{
		BuffBarContainerBox->SetVisibility(EVisibility::Collapsed);
		return;
	}

	const TArray<FRanActiveSkillFactSlot> RawSlots = Net->GetLocalActiveBuffSlots();
	TArray<FRanActiveSkillFactSlot> Slots;
	Slots.Reserve(RawSlots.Num());
	for (const FRanActiveSkillFactSlot& S : RawSlots)
	{
		if (S.bActive && S.SkillMain >= 0 && S.SkillMain < 65535 && S.SkillSub >= 0 && S.SkillSub < 65535)
		{
			Slots.Add(S);
		}
	}
	if (Slots.Num() == 0)
	{
		BuffBarRowBox->ClearChildren();
		BuffBarContainerBox->SetVisibility(EVisibility::Collapsed);
		return;
	}

	const bool bAllowRemove = (Net->GetPhaseGConfigInt(TEXT("allow_buff_remove"), 1) != 0);
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TinyFont = PC->GetThaiFont(8);

	TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
	BuffBarRowBox->ClearChildren();
	for (const FRanActiveSkillFactSlot& Slot : Slots)
	{
		const FString SName = Net->GetSkillName(Slot.SkillMain, Slot.SkillSub);
		const FString ShortName = SName.Left(10);
		const FString TimeLbl = FormatDurationHMS(Slot.AgeSeconds);
		const int32 SM = Slot.SkillMain;
		const int32 SS = Slot.SkillSub;

		BuffBarRowBox->AddSlot().AutoWidth().Padding(2.0f, 0.0f)
		[
			SNew(SBorder)
			.BorderImage(White)
			.BorderBackgroundColor(Slot.TransformSkinID >= 0 ? PgSRGB(145, 70, 195, 225) : PgSRGB(44, 96, 155, 225))
			.Padding(FMargin(4.0f, 2.0f))
			.ToolTipText(FText::FromString(bAllowRemove
				? FString::Printf(TEXT("%s (Lv.%d)\nคลิกขวาเพื่อยกเลิกบัฟ [Remove Buff]"), *SName, Slot.SkillLevel + 1)
				: FString::Printf(TEXT("%s (Lv.%d)"), *SName, Slot.SkillLevel + 1)))
			.OnMouseButtonDown_Lambda([WeakNet, bAllowRemove, SM, SS](const FGeometry&, const FPointerEvent& MouseEvent) -> FReply
			{
				if (bAllowRemove && MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && WeakNet.IsValid())
				{
					WeakNet->SendRemoveBuff(SM, SS);
					return FReply::Handled();
				}
				return FReply::Unhandled();
			})
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(ShortName)).ColorAndOpacity(FSlateColor(PgSRGB(255, 240, 180))) ]
				+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TimeLbl)).ColorAndOpacity(FSlateColor(PgSRGB(215, 232, 248))) ]
			]
		];
	}
	BuffBarContainerBox->SetVisibility(EVisibility::Visible);
}

void FRanPhaseGWindows::RefreshAllOpenWindows(ARanPlayerController* PC)
{
	if (!PC) return;
	for (const auto& Pair : Windows)
	{
		if (Pair.Value.bOpen)
		{
			RefreshDomain(PC, FName(*Pair.Key));
		}
	}
	if (bAutoPotionWindowOpen) RefreshAutoPotionUI(PC);
	RefreshBuffBar(PC);
}

void FRanPhaseGWindows::RefreshDomain(ARanPlayerController* PC, FName Domain)
{
	if (!PC) return;
	const FString D = Domain.ToString().ToLower();
	if (D == TEXT("itemmix") || D == TEXT("compound")) { RefreshItemMix(PC); return; }
	if (D == TEXT("pandora")) { RefreshPandora(PC); return; }
	if (D == TEXT("codex")) { RefreshCodex(PC); return; }
	if (D == TEXT("activity") || D == TEXT("badge")) { RefreshActivity(PC); return; }
	if (D == TEXT("battlepass")) { RefreshBattlePass(PC); return; }
	if (D == TEXT("dailylogin")) { RefreshDailyLogin(PC); return; }
	if (D == TEXT("partyfinder")) { RefreshPartyFinder(PC); return; }
	if (D == TEXT("shopsearch")) { RefreshShopSearch(PC); return; }
	if (D == TEXT("gacha")) { RefreshGacha(PC); return; }
	if (D == TEXT("bossviewer") || D == TEXT("boss")) { RefreshBossViewer(PC); return; }
	if (D == TEXT("platbuff")) { RefreshPlatBuff(PC); return; }
	if (D == TEXT("gameitemshop") || D == TEXT("liveshop")) { RefreshLiveShop(PC); return; }
	if (D == TEXT("personallock")) { RefreshPersonalLock(PC); return; }
	if (D == TEXT("autopilot")) { RefreshAutoPilot(PC); return; }
	if (D == TEXT("autopotion")) { RefreshAutoPotionUI(PC); return; }
	if (D == TEXT("help")) { RefreshHelp(PC); return; }
	if (D == TEXT("pbg")) { RefreshPbg(PC); return; }
	if (D == TEXT("woe")) { RefreshWoe(PC); return; }
	if (D == TEXT("contrishop")) { RefreshContriShop(PC); return; }
	if (D == TEXT("currencyshop")) { RefreshCurrencyShop(PC); return; }
	if (D == TEXT("skillpurchase")) { RefreshSkillPurchase(PC); return; }
	if (D == TEXT("chaosmachine")) { RefreshChaosMachine(PC); return; }
	if (D == TEXT("buffs") || D == TEXT("skillfact")) { RefreshBuffBar(PC); return; }
	RefreshAllOpenWindows(PC);
}

void FRanPhaseGWindows::RefreshItemMix(ARanPlayerController* PC)
{
	if (!PC || !ItemMixListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	TWeakObjectPtr<ARanPlayerController> WeakPC(PC);
	ItemMixListBox->ClearChildren();
	const TArray<FRanItemMixRecipe>& Recipes = Net->GetItemMixRecipes();
	const FRanItemMixRecipe* Selected = nullptr;
	int32 Shown = 0;

	for (const FRanItemMixRecipe& R : Recipes)
	{
		if (ItemMixFilterCat >= 0 && R.Category != ItemMixFilterCat) continue;
		if (SelectedItemMixProductID < 0) SelectedItemMixProductID = R.ProductID;
		if (R.ProductID == SelectedItemMixProductID) Selected = &R;
		if (++Shown > 60) continue;

		const FString ResName = FormatItemLabel(Net, R.ResultMain, R.ResultSub);
		const int32 PID = R.ProductID;
		ItemMixListBox->AddSlot().AutoHeight().Padding(0.0f, 1.0f)
		[
			MakePgBtn(PC, FString::Printf(TEXT("[%d] %s x%d (%.0f%%)"), R.ProductID, *ResName, R.ResultNum, R.RatePct),
				FOnClicked::CreateLambda([this, WeakPC, PID]() { if (!WeakPC.IsValid()) return FReply::Handled(); SelectedItemMixProductID = PID; RefreshItemMix(WeakPC.Get()); return FReply::Handled(); }),
				21.0f, R.ProductID == SelectedItemMixProductID)
		];
	}

	if (ItemMixDetailText.IsValid())
	{
		if (Selected)
		{
			FString Info = FString::Printf(TEXT("ผลลัพธ์: %s x%d\nอัตราสำเร็จ: %.1f%% | Gold: %lld | AP: %d | Lv.%d+\n\nวัตถุดิบ (5 ช่อง):\n"),
				*FormatItemLabel(Net, Selected->ResultMain, Selected->ResultSub), Selected->ResultNum,
				Selected->RatePct, Selected->GoldCost, Selected->ActivityPointCost, Selected->ReqLevel);
			for (int32 i = 0; i < Selected->Materials.Num(); ++i)
			{
				const FRanItemMixMaterial& Mat = Selected->Materials[i];
				if (Mat.MainID == 65535 || Mat.Count <= 0) continue;
				const int32 Have = CountBagItem(PC, Mat.MainID, Mat.SubID);
				Info += FString::Printf(TEXT("• %s : %d / %d %s\n"),
					*FormatItemLabel(Net, Mat.MainID, Mat.SubID), Have, Mat.Count,
					Have >= Mat.Count ? TEXT("[ครบ]") : TEXT("[ขาด]"));
			}
			ItemMixDetailText->SetText(FText::FromString(Info));
		}
		else
		{
			ItemMixDetailText->SetText(FText::FromString(TEXT("ไม่พบสูตรในหมวดหมู่นี้")));
		}
	}
	if (ItemMixProgressText.IsValid())
	{
		const int32 FB = Net->GetItemCompoundLastStartFB();
		ItemMixProgressText->SetText(FText::FromString(Net->IsItemCompoundTaskActive()
			? TEXT("กำลังผสมไอเท็ม...")
			: FString::Printf(TEXT("สถานะ: พร้อม (LastFB=%d)"), FB)));
	}
}

void FRanPhaseGWindows::RefreshPandora(ARanPlayerController* PC)
{
	if (!PC || !PandoraGridBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const FRanPandoraBoxState& St = Net->GetPandoraBoxState();
	if (PandoraHeaderText.IsValid())
	{
		PandoraHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("Gold: %lld | EP: %d | สุ่มไปแล้ว: %d | โอกาสพิเศษ: %.1f%%"),
			PC->LocalMoney, Net->GetPhaseGCurrencies().PPoints, St.OpenCount, St.PremChance)));
	}

	TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
	PandoraGridBox->ClearChildren();
	if (!bPandoraCatalogTab)
	{
		for (int32 i = 0; i < St.Results.Num(); ++i)
		{
			const FRanPandoraBoxSlotState& Slot = St.Results[i];
			const int32 SlotIdx = (Slot.Index >= 0) ? Slot.Index : i;
			PandoraGridBox->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(230, 238, 248)))
					.Text(FText::FromString(FString::Printf(TEXT("#%d %s (%.2f%%)"), i + 1, *FormatItemLabel(Net, Slot.ItemMain, Slot.ItemSub), Slot.Rate)))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
				[
					MakePgBtn(PC, FString::Printf(TEXT("Gold %lld"), Slot.Gold), FOnClicked::CreateLambda([WeakNet, SlotIdx]() { if (WeakNet.IsValid()) WeakNet->SendPandoraBuyItem(false, SlotIdx); return FReply::Handled(); }), 20.0f)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakePgBtn(PC, FString::Printf(TEXT("EP %d"), Slot.EP), FOnClicked::CreateLambda([WeakNet, SlotIdx]() { if (WeakNet.IsValid()) WeakNet->SendPandoraBuyItem(true, SlotIdx); return FReply::Handled(); }), 20.0f, true)
				]
			];
		}
		if (St.Results.Num() == 0)
		{
			PandoraGridBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(PC->GetThaiFont(9)).Text(FText::FromString(TEXT("ยังไม่มีผลการสุ่ม กดสุ่มด้านบนเพื่อเริ่ม"))).ColorAndOpacity(FSlateColor(PgSRGB(180, 195, 215))) ];
		}
	}
	else
	{
		for (const FRanPandoraBoxCatalogEntry& Cat : Net->GetPandoraCatalog())
		{
			PandoraGridBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8))
				.ColorAndOpacity(FSlateColor(Cat.bIsRare ? PgSRGB(255, 215, 90) : PgSRGB(220, 230, 242)))
				.Text(FText::FromString(FString::Printf(TEXT("%s %s | %.2f%% | Gold %lld / EP %d"),
					Cat.bIsRare ? TEXT("[RARE]") : TEXT("•"), *FormatItemLabel(Net, Cat.ItemMain, Cat.ItemSub), Cat.ChancePct, Cat.GoldPrice, Cat.EpPrice)))
			];
		}
	}
}

void FRanPhaseGWindows::RefreshCodex(ARanPlayerController* PC)
{
	if (!PC || !CodexListBox.IsValid() || !CodexSlotsBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const TArray<FRanCodexDef>& Defs = Net->GetCodexDefs();
	const TArray<FRanCodexProgressState> ProgList = Net->GetCodexProgressList();
	TMap<int32, FRanCodexProgressState> ProgMap;
	int32 TotalReward = 0;
	int32 DoneCount = 0;
	for (const FRanCodexProgressState& P : ProgList)
	{
		ProgMap.Add(P.CodexID, P);
		if (P.bCompleted) ++DoneCount;
	}

	TWeakObjectPtr<ARanPlayerController> WeakPC(PC);
	TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
	CodexListBox->ClearChildren();
	const FRanCodexDef* SelDef = nullptr;
	for (const FRanCodexDef& D : Defs)
	{
		const FRanCodexProgressState* P = ProgMap.Find(D.CodexID);
		if (P && P->bCompleted) TotalReward += D.RewardVal;
		if (SelectedCodexID < 0) SelectedCodexID = D.CodexID;
		if (D.CodexID == SelectedCodexID) SelDef = &D;

		const int32 CID = D.CodexID;
		CodexListBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			MakePgBtn(PC, FString::Printf(TEXT("%s (+%d) %s"), *D.Title, D.RewardVal, (P && P->bCompleted) ? TEXT("[ครบ]") : TEXT("")),
				FOnClicked::CreateLambda([this, WeakPC, CID]() { if (!WeakPC.IsValid()) return FReply::Handled(); SelectedCodexID = CID; RefreshCodex(WeakPC.Get()); return FReply::Handled(); }),
				21.0f, D.CodexID == SelectedCodexID)
		];
	}
	if (CodexSummaryText.IsValid())
	{
		CodexSummaryText->SetText(FText::FromString(FString::Printf(TEXT("สะสมสำเร็จ: %d / %d เล่ม | โบนัสพลังรวม: +%d"), DoneCount, Defs.Num(), TotalReward)));
	}

	CodexSlotsBox->ClearChildren();
	if (SelDef)
	{
		const FRanCodexProgressState* SelProg = ProgMap.Find(SelDef->CodexID);
		CodexSlotsBox->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(STextBlock).Font(PC->GetThaiFont(9)).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
			.Text(FText::FromString(FString::Printf(TEXT("%s (รางวัล +%d)"), *SelDef->Title, SelDef->RewardVal)))
		];
		for (int32 s = 0; s < SelDef->Slots.Num(); ++s)
		{
			const FRanCodexItemSlotDef& SlotDef = SelDef->Slots[s];
			if (SlotDef.ItemMain == 65535) continue;
			const bool bDone = (SelProg && SelProg->SlotItemDone.IsValidIndex(s) && SelProg->SlotItemDone[s] > 0);
			const int32 CID = SelDef->CodexID;
			CodexSlotsBox->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(PC->GetThaiFont(8))
					.ColorAndOpacity(FSlateColor(bDone ? PgSRGB(140, 240, 165) : PgSRGB(225, 232, 242)))
					.Text(FText::FromString(FString::Printf(TEXT("ช่อง %d: %s +%d x%d %s"), s + 1, *FormatItemLabel(Net, SlotDef.ItemMain, SlotDef.ItemSub), SlotDef.Grade, SlotDef.Qty, bDone ? TEXT("[แล้ว]") : TEXT(""))))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakePgBtn(PC, TEXT("ลงทะเบียน"), FOnClicked::CreateLambda([WeakNet, SlotDef, CID]()
					{
						if (WeakNet.IsValid()) WeakNet->SendRegisterCodex(SlotDef.ItemMain, SlotDef.ItemSub, CID, SlotDef.Grade, SlotDef.Qty);
						return FReply::Handled();
					}), 20.0f, !bDone)
				]
			];
		}
	}
}

void FRanPhaseGWindows::RefreshActivity(ARanPlayerController* PC)
{
	if (!PC || !ActivityListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const TArray<FRanActivityDef>& Defs = Net->GetActivityDefs();
	TMap<int32, FRanActivityProgressState> ProgMap;
	for (const FRanActivityProgressState& P : Net->GetActivityProgressList())
	{
		ProgMap.Add(P.ActivityID, P);
	}

	TArray<const FRanActivityDef*> Filtered;
	for (const FRanActivityDef& D : Defs)
	{
		const FRanActivityProgressState* P = ProgMap.Find(D.ActivityID);
		const bool bDone = (P && P->bCompleted);
		if (ActivityFilterMode == 1 && bDone) continue;
		if (ActivityFilterMode == 2 && !bDone) continue;
		Filtered.Add(&D);
	}

	const int32 PerPage = 20;
	const int32 MaxPage = FMath::Max(0, (Filtered.Num() - 1) / PerPage);
	ActivityPage = FMath::Clamp(ActivityPage, 0, MaxPage);

	if (ActivityHeaderText.IsValid())
	{
		ActivityHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("Activity Points: %d | ฉายาปัจจุบัน: %s | หน้า %d/%d (%d รายการ)"),
			Net->GetPhaseGCurrencies().ActivityPoint,
			Net->GetLocalActiveBadge().IsEmpty() ? TEXT("-") : *Net->GetLocalActiveBadge(),
			ActivityPage + 1, MaxPage + 1, Filtered.Num())));
	}

	TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
	ActivityListBox->ClearChildren();
	const int32 StartIdx = ActivityPage * PerPage;
	const int32 EndIdx = FMath::Min(Filtered.Num(), StartIdx + PerPage);
	for (int32 i = StartIdx; i < EndIdx; ++i)
	{
		const FRanActivityDef* D = Filtered[i];
		const FRanActivityProgressState* P = ProgMap.Find(D->ActivityID);
		const int32 NowP = P ? P->ProgressNow : 0;
		const int32 MaxP = FMath::Max(1, D->ProgressMax);
		const bool bDone = (P && P->bCompleted);
		const int32 ActID = D->ActivityID;

		ActivityListBox->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).AutoWrapText(true)
				.ColorAndOpacity(FSlateColor(bDone ? PgSRGB(145, 240, 170) : PgSRGB(225, 232, 242)))
				.Text(FText::FromString(FString::Printf(TEXT("[%d] %s (%d/%d) +%d AP %s"), D->ActivityID, *D->Title, NowP, MaxP, D->RewardPoint, D->RewardBadge.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("[%s]"), *D->RewardBadge))))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				D->RewardBadge.IsEmpty()
				? StaticCastSharedRef<SWidget>(SNew(SBox))
				: MakePgBtn(PC, TEXT("ใช้ฉายา"), FOnClicked::CreateLambda([WeakNet, ActID]() { if (WeakNet.IsValid()) WeakNet->SendCharacterBadgeChange(ActID); return FReply::Handled(); }), 20.0f, bDone)
			]
		];
	}
}

void FRanPhaseGWindows::RefreshBattlePass(ARanPlayerController* PC)
{
	if (!PC || !BattlePassContentBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const FRanBattlePassState& St = Net->GetBattlePassState();
	if (BattlePassHeaderText.IsValid())
	{
		BattlePassHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("Battle Pass Level: %d / 50 | EXP: %d | สถานะ: %s"),
			St.Level, St.Exp, St.bPremium ? TEXT("PREMIUM") : TEXT("Normal"))));
	}

	BattlePassContentBox->ClearChildren();
	if (BattlePassTab == 0)
	{
		for (const FRanBattlePassMissionDef& M : Net->GetBattlePassMissionDefs())
		{
			const FRanBattlePassMissionState* MS = St.Missions.Find(M.MissionID);
			const int32 Now = MS ? MS->ProgressNow : 0;
			const bool bDone = (MS && MS->bCompleted);
			BattlePassContentBox->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).AutoWrapText(true)
				.ColorAndOpacity(FSlateColor(bDone ? PgSRGB(145, 240, 175) : PgSRGB(225, 232, 242)))
				.Text(FText::FromString(FString::Printf(TEXT("• %s (%d/%d) +%d EXP %s"), *M.Title, Now, FMath::Max(1, M.ProgressMax), M.RewardExp, bDone ? TEXT("[สำเร็จ]") : TEXT(""))))
			];
		}
	}
	else
	{
		TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
		for (const FRanBattlePassRewardDef& R : Net->GetBattlePassRewardDefs())
		{
			const FRanBattlePassRewardState* RS = St.Rewards.Find(R.Level);
			const bool bNormClaimed = (RS && RS->bNormalClaimed);
			const bool bPremClaimed = (RS && RS->bPremiumClaimed);
			const int32 Lvl = R.Level;
			BattlePassContentBox->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(230, 236, 245)))
					.Text(FText::FromString(FString::Printf(TEXT("Lv.%d | Normal: %s | Prem: %s"), Lvl, *FormatItemLabel(Net, R.NormalMain, R.NormalSub), *FormatItemLabel(Net, R.PremiumMain, R.PremiumSub))))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
				[
					MakePgBtn(PC, bNormClaimed ? TEXT("รับแล้ว") : TEXT("รับ Normal"), FOnClicked::CreateLambda([WeakNet, Lvl]() { if (WeakNet.IsValid()) WeakNet->SendBattlePassRewardClaim(Lvl, false); return FReply::Handled(); }), 20.0f, !bNormClaimed && St.Level >= Lvl)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakePgBtn(PC, bPremClaimed ? TEXT("รับแล้ว") : TEXT("รับ Prem"), FOnClicked::CreateLambda([WeakNet, Lvl]() { if (WeakNet.IsValid()) WeakNet->SendBattlePassRewardClaim(Lvl, true); return FReply::Handled(); }), 20.0f, !bPremClaimed && St.bPremium && St.Level >= Lvl)
				]
			];
		}
	}
}

void FRanPhaseGWindows::RefreshDailyLogin(ARanPlayerController* PC)
{
	if (!PC || !DailyLoginGridBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const FRanDailyLoginState& St = Net->GetDailyLoginState();
	if (DailyLoginHeaderText.IsValid())
	{
		DailyLoginHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("เช็คอินต่อเนื่อง: %d วัน | เวลาปลดล็อคถัดไป: %s (900s ออนไลน์)"),
			St.StreakCounter, *FormatDurationHMS(St.RemainSeconds))));
	}

	TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
	DailyLoginGridBox->ClearChildren();
	const TArray<FRanDailyLoginDayDef>& DayDefs = Net->GetDailyLoginDayDefs();
	for (int32 i = 0; i < DayDefs.Num(); i += 4)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 c = 0; c < 4; ++c)
		{
			const int32 Idx = i + c;
			if (Idx < DayDefs.Num())
			{
				const FRanDailyLoginDayDef& D = DayDefs[Idx];
				const FRanDailyLoginDayState* DS = St.Days.Find(D.Day);
				const bool bClaimed = (DS && DS->bRewardClaimed);
				const int32 DayNum = D.Day;
				Row->AddSlot().FillWidth(0.25f).Padding(2.0f)
				[
					MakePgBtn(PC, FString::Printf(TEXT("Day %d\n%s"), DayNum, bClaimed ? TEXT("[รับแล้ว]") : *FormatItemLabel(Net, D.RewardMain, D.RewardSub).Left(12)),
						FOnClicked::CreateLambda([WeakNet, DayNum]() { if (WeakNet.IsValid()) WeakNet->SendDailyLoginRewardClaim(DayNum); return FReply::Handled(); }), 34.0f, !bClaimed && DayNum <= St.StreakCounter + 1)
				];
			}
		}
		DailyLoginGridBox->AddSlot().AutoHeight()[ Row ];
	}
}

void FRanPhaseGWindows::RefreshPartyFinder(ARanPlayerController* PC)
{
	if (!PC || !PartyFinderListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	if (PartyFinderMapText.IsValid())
	{
		const auto& Maps = Net->GetPartyFinderMaps();
		const FString MapLbl = Maps.IsValidIndex(SelectedPartyFinderMapIdx) ? Maps[SelectedPartyFinderMapIdx].MapLabel : TEXT("ทั้งหมด");
		PartyFinderMapText->SetText(FText::FromString(FString::Printf(TEXT("แผนที่: %s"), *MapLbl)));
	}

	TWeakObjectPtr<ARanPlayerController> WeakPC(PC);
	TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
	PartyFinderListBox->ClearChildren();
	for (const FRanPartyFinderEntry& E : Net->GetPartyFinderResults())
	{
		const int32 PID = E.PartyID;
		PartyFinderListBox->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(228, 236, 248)))
				.Text(FText::FromString(FString::Printf(TEXT("หัวหน้า: %s | แมพ: %s | สมาชิก: %d/8"), *E.LeaderName, *E.MapName, E.PartyMembers)))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakePgBtn(PC, TEXT("ขอเข้าร่วม"), FOnClicked::CreateLambda([this, WeakPC, WeakNet, PID]()
				{
					if (!WeakPC.IsValid() || !WeakNet.IsValid()) return FReply::Handled();
					if (PartyFinderJoinCD > 0.0f)
					{
						if (PartyFinderStatusText.IsValid())
							PartyFinderStatusText->SetText(FText::FromString(FString::Printf(TEXT("รอคูลดาวน์สมัคร %.0f วินาที"), PartyFinderJoinCD)));
						return FReply::Handled();
					}
					if (WeakNet->SendPartyFinderJoin(PID, WeakPC->LocalCharProfile.Level)) PartyFinderJoinCD = 5.0f;
					return FReply::Handled();
				}), 20.0f, true)
			]
		];
	}

	FRanPartyFinderJoinRequest PendingQ;
	if (PartyFinderPopupBox.IsValid())
	{
		if (Net->GetPendingPartyFinderQuestion(PendingQ))
		{
			if (PartyFinderPopupText.IsValid())
			{
				PartyFinderPopupText->SetText(FText::FromString(FString::Printf(TEXT("%s (Lv.%d) ขอเข้าร่วมปาร์ตี้"), *PendingQ.Name, PendingQ.Level)));
			}
			PartyFinderPopupBox->SetVisibility(EVisibility::Visible);
		}
		else
		{
			PartyFinderPopupBox->SetVisibility(EVisibility::Collapsed);
		}
	}
}

void FRanPhaseGWindows::RefreshShopSearch(ARanPlayerController* PC)
{
	if (!PC || !ShopSearchResultBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	if (ShopSearchSuggestBox.IsValid())
	{
		TWeakObjectPtr<ARanPlayerController> WeakPC(PC);
		ShopSearchSuggestBox->ClearChildren();
		const FString Filter = ShopSearchInputBox.IsValid() ? ShopSearchInputBox->GetText().ToString().TrimStartAndEnd() : FString();
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		int32 Shown = 0;
		for (const FString& Name : Net->GetSearchItemNames())
		{
			if (!Filter.IsEmpty() && !Name.Contains(Filter)) continue;
			if (++Shown > 4) break;
			Row->AddSlot().AutoWidth().Padding(2, 0)
			[
				MakePgBtn(PC, Name.Left(14), FOnClicked::CreateLambda([this, WeakPC, Name]()
				{
					if (!WeakPC.IsValid()) return FReply::Handled();
					if (ShopSearchInputBox.IsValid()) ShopSearchInputBox->SetText(FText::FromString(Name));
					RefreshShopSearch(WeakPC.Get());
					return FReply::Handled();
				}), 19.0f)
			];
		}
		ShopSearchSuggestBox->AddSlot().AutoHeight()[ Row ];
	}

	ShopSearchResultBox->ClearChildren();
	const TArray<FRanShopSearchResultEntry>& Results = Net->GetShopSearchResults();
	for (const FRanShopSearchResultEntry& R : Results)
	{
		ShopSearchResultBox->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(STextBlock).Font(PC->GetThaiFont(8)).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(230, 238, 248)))
			.Text(FText::FromString(FString::Printf(TEXT("• %s | ร้าน: %s | ราคา: %lld Gold (%.0f, %.0f)"),
				*FormatItemLabel(Net, R.ItemMain, R.ItemSub), *R.ShopName, R.Price, R.ShopPos.X, R.ShopPos.Y)))
		];
	}
	if (ShopSearchPageText.IsValid())
	{
		ShopSearchPageText->SetText(FText::FromString(FString::Printf(TEXT("หน้า %d | ทั้งหมด %d รายการ"), Net->GetShopSearchCurrentPage() + 1, Net->GetShopSearchTotalCount())));
	}
}

void FRanPhaseGWindows::RefreshGacha(ARanPlayerController* PC)
{
	if (!PC || !GachaCouponListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	if (GachaHeaderText.IsValid())
	{
		GachaHeaderText->SetText(FText::FromString(FString::Printf(TEXT("Gacha Promise: %d / 29 | ผลล่าสุด: #%d (FB=%d)"),
			Net->GetPhaseGCurrencies().GachaPromisePoint, Net->GetActiveGachaLastSelectedIndex(), Net->GetActiveGachaLastFeedback())));
	}

	TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
	GachaCouponListBox->ClearChildren();
	int32 FoundBoxes = 0;
	for (const FRanInvenItemInfo& It : PC->LocalInventory)
	{
		FString Stem; int32 IX = 0, IY = 0, IType = -1;
		Net->GetItemIconInfo(It.MainID, It.SubID, Stem, IX, IY, IType);
		if (IType == 22 || IType == 12 || It.MainID == 104)
		{
			++FoundBoxes;
			const int32 IM = It.MainID;
			const int32 IS = It.SubID;
			GachaCouponListBox->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(230, 238, 248)))
					.Text(FText::FromString(FString::Printf(TEXT("%s (จำนวน: %d)"), *FormatItemLabel(Net, IM, IS), FMath::Max(1, It.TurnNum))))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakePgBtn(PC, TEXT("สุ่มกาชา (Roll)"), FOnClicked::CreateLambda([WeakNet, IM, IS]() { if (WeakNet.IsValid()) WeakNet->SendOpenGacha(IM, IS); return FReply::Handled(); }), 20.0f, true)
				]
			];
		}
	}
	if (FoundBoxes == 0)
	{
		GachaCouponListBox->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(185, 200, 220)))
			.Text(FText::FromString(TEXT("ไม่พบคูปองกาชาในกระเป๋า")))
		];
	}
}

void FRanPhaseGWindows::RefreshBossViewer(ARanPlayerController* PC)
{
	if (!PC || !BossViewerListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	BossViewerListBox->ClearChildren();
	const TArray<FRanBossDetailState> Bosses = Net->GetAllBossDetails();
	for (const FRanBossDetailState& B : Bosses)
	{
		FString StatusBadge = TEXT("Unknown");
		FLinearColor BadgeCol = PgSRGB(175, 185, 200);
		if (B.Status == ERanBossViewStatus::Alive || B.bIsAlive)
		{
			StatusBadge = TEXT("Alive");
			BadgeCol = PgSRGB(120, 245, 145);
		}
		else if (B.Status == ERanBossViewStatus::Countdown)
		{
			StatusBadge = FormatDurationHMS(FMath::Max(0.0f, B.TimerSeconds));
			BadgeCol = PgSRGB(255, 212, 95);
		}
		else if (B.Status == ERanBossViewStatus::Conditional)
		{
			StatusBadge = TEXT("Conditional");
			BadgeCol = PgSRGB(130, 205, 255);
		}
		BossViewerListBox->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(228, 236, 248)))
				.Text(FText::FromString(FString::Printf(TEXT("Map(%d,%d) Mob(%d,%d)"), B.MapMain, B.MapSub, B.MobMain, B.MobSub)))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(BadgeCol))
				.Text(FText::FromString(FString::Printf(TEXT("[%s]"), *StatusBadge)))
			]
		];
	}
}

void FRanPhaseGWindows::RefreshPlatBuff(ARanPlayerController* PC)
{
	if (!PC || !PlatBuffStatusText.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const FRanPlatBuffState& St = Net->GetPlatBuffState();
	const int64 NowUnix = FDateTime::UtcNow().ToUnixTimestamp();
	const int64 RemainSec = St.bUsing ? FMath::Max<int64>(0, St.ExpiryUnixTime - NowUnix) : 0;

	static const TCHAR* TypeNames[5] = {
		TEXT("Hybrid (+10 Hit/Avd)"),
		TEXT("Setter (+80 Def/+12 Avd)"),
		TEXT("Melee (+80 Mel/+12 Hit)"),
		TEXT("Missile (+80 Sht/+12 Hit)"),
		TEXT("Energy (+130 Ene/+40 Atk)")
	};
	static const TCHAR* DurNames[3] = { TEXT("7 วัน"), TEXT("15 วัน"), TEXT("30 วัน") };
	static const TCHAR* GoldCosts[3] = { TEXT("3M"), TEXT("7M"), TEXT("14M") };
	static const int32 EpCosts[3] = { 300, 700, 1400 };
	const int32 ClampedType = FMath::Clamp(SelectedPlatBuffType, 1, 5);
	const int32 ClampedDur = FMath::Clamp(SelectedPlatBuffDuration, 0, 2);

	if (PlatBuffHeaderText.IsValid())
	{
		PlatBuffHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("เลือก: %s | %s | ราคา: %s Gold / %d EP (%s)"),
			TypeNames[ClampedType - 1], DurNames[ClampedDur],
			GoldCosts[ClampedDur], EpCosts[ClampedDur],
			bPlatBuffUseGold ? TEXT("Gold") : TEXT("EP"))));
	}
	PlatBuffStatusText->SetText(FText::FromString(FString::Printf(
		TEXT("สถานะ: %s | คงเหลือ: %s\nโบนัสปัจจุบัน -> ATK:%d DEF:%d Shoot:%d Melee:%d Energy:%d Hit:%d Avoid:%d"),
		St.bUsing ? TEXT("กำลังทำงาน") : TEXT("ปิดใช้งาน"),
		*FormatDurationHMS(static_cast<float>(RemainSec)),
		St.Attack, St.Defense, St.Shooting, St.Melee, St.Energy, St.Hitrate, St.Avoidrate)));
}

void FRanPhaseGWindows::RefreshLiveShop(ARanPlayerController* PC)
{
	if (!PC || !LiveShopCatalogBox.IsValid() || !LiveShopCartBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const FRanLiveShopState& St = Net->GetLiveShopState();
	if (LiveShopHeaderText.IsValid())
	{
		LiveShopHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("Topup Point: %d | Online Point: %d | สินค้า: %d"),
			St.TopupBalance, St.OnlineBalance, St.Catalog.Num())));
	}

	TWeakObjectPtr<ARanPlayerController> WeakPC(PC);
	LiveShopCatalogBox->ClearChildren();
	if (LiveShopTab == 2)
	{
		for (const FRanLiveShopReceiptEntry& Rec : St.Receipts)
		{
			LiveShopCatalogBox->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(210, 232, 248)))
				.Text(FText::FromString(FString::Printf(TEXT("Order %s | Units:%d | Topup:%d | Online:%d | %s"),
					*Rec.OrderHex.Left(10), Rec.Units, Rec.TopupCost, Rec.OnlineCost, *Rec.CommittedUTC)))
			];
		}
	}
	else
	{
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
		int32 ShownCount = 0;
		for (const FRanLiveShopProduct& P : St.Catalog)
		{
			// Juver2010 GLGameItemShopDef.h: GAME_ITEM_SHOP_TYPE_POINT=1 (Topup), GAME_ITEM_SHOP_TYPE_VOTE=2 (Online/Vote)
			const bool bIsOnlineVote = (P.ShopType == 2);
			if ((LiveShopTab == 0 && bIsOnlineVote) || (LiveShopTab == 1 && !bIsOnlineVote)) continue;
			++ShownCount;
			const int32 PIdx = P.Index;
			TSharedPtr<FSlateBrush> IconBrush;
			if (PC->ParityWindows.IsValid())
			{
				FString Stem;
				int32 IX = 0, IY = 0, IType = -1;
				if (Net->GetItemIconInfo(P.ItemMain, P.ItemSub, Stem, IX, IY, IType))
				{
					IconBrush = PC->ParityWindows->GetCachedIconBrush(PC, Stem, IX, IY, 26.0f);
				}
			}
			LiveShopCatalogBox->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(SBorder)
				.BorderImage(White)
				.BorderBackgroundColor(PgSRGB(28, 32, 40, 210))
				.Padding(FMargin(4.0f, 3.0f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
					[
						SNew(SBox).WidthOverride(28.0f).HeightOverride(28.0f)
						[
							SNew(SBorder)
							.BorderImage(White)
							.BorderBackgroundColor(PgSRGB(44, 48, 58, 240))
							.Padding(FMargin(1.0f))
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							[
								IconBrush.IsValid()
									? StaticCastSharedRef<SWidget>(SNew(SImage).Image(IconBrush.Get()))
									: StaticCastSharedRef<SWidget>(SNew(STextBlock).Font(PC->GetThaiFont(7)).Text(FText::FromString(TEXT("?"))))
							]
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(0, 0, 6, 0)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(238, 242, 250)))
							.Text(FText::FromString(FormatItemLabel(Net, P.ItemMain, P.ItemSub)))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(PC->GetThaiFont(7)).ColorAndOpacity(FSlateColor(PgSRGB(255, 214, 118)))
							.Text(FText::FromString(FString::Printf(TEXT("ราคา: %d %s | คงเหลือ: %d"),
								P.Price, bIsOnlineVote ? TEXT("Online Pt") : TEXT("Topup Pt"), P.Stock)))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						MakePgBtn(PC, TEXT("+ ตะกร้า"), FOnClicked::CreateLambda([this, WeakPC, PIdx]()
						{
							if (!WeakPC.IsValid()) return FReply::Handled();
							for (FRanLiveShopCartItem& CI : LiveShopCart)
							{
								if (CI.Index == PIdx) { ++CI.Quantity; RefreshLiveShop(WeakPC.Get()); return FReply::Handled(); }
							}
							if (LiveShopCart.Num() < 10)
							{
								FRanLiveShopCartItem NewItem;
								NewItem.Index = PIdx;
								NewItem.Quantity = 1;
								LiveShopCart.Add(NewItem);
							}
							RefreshLiveShop(WeakPC.Get());
							return FReply::Handled();
						}), 22.0f, true)
					]
				]
			];
		}
		if (ShownCount == 0)
		{
			LiveShopCatalogBox->AddSlot().AutoHeight().Padding(4, 8)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).AutoWrapText(true).ColorAndOpacity(FSlateColor(PgSRGB(175, 185, 200)))
				.Text(FText::FromString(St.Catalog.Num() > 0
					? FString::Printf(TEXT("ไม่มีสินค้าในหมวดนี้ (พบสินค้าทั้งหมด %d รายการ — ลองสลับแท็บ Topup / Online)"), St.Catalog.Num())
					: TEXT("ยังไม่มีรายการสินค้า — กดปุ่ม 'โหลดร้าน' เพื่อดึงข้อมูลจากเซิร์ฟเวอร์")))
			];
		}
	}

	LiveShopCartBox->ClearChildren();
	for (int32 i = 0; i < LiveShopCart.Num(); ++i)
	{
		const FRanLiveShopCartItem& CI = LiveShopCart[i];
		LiveShopCartBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(235, 240, 248)))
				.Text(FText::FromString(FString::Printf(TEXT("รายการ #%d x%d"), CI.Index, CI.Quantity)))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakePgBtn(PC, TEXT("ลบ"), FOnClicked::CreateLambda([this, WeakPC, i]() { if (!WeakPC.IsValid()) return FReply::Handled(); if (LiveShopCart.IsValidIndex(i)) LiveShopCart.RemoveAt(i); RefreshLiveShop(WeakPC.Get()); return FReply::Handled(); }), 18.0f)
			]
		];
	}
	if (LiveShopQuoteText.IsValid())
	{
		LiveShopQuoteText->SetText(FText::FromString(FString::Printf(
			TEXT("ตะกร้า %d/10 | %s | Quote: Topup %d / Online %d"),
			LiveShopCart.Num(), bLiveShopGift ? TEXT("โหมดส่งของขวัญ") : TEXT("ซื้อให้ตัวเอง"),
			St.QuoteTopupCost, St.QuoteOnlineCost)));
	}
}

void FRanPhaseGWindows::RefreshPersonalLock(ARanPlayerController* PC)
{
	if (!PC || !PersonalLockSlotsBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	TWeakObjectPtr<ARanPlayerController> WeakPC(PC);
	PersonalLockSlotsBox->ClearChildren();
	static const ERanPersonalLockSlot Slots[3] = { ERanPersonalLockSlot::Equip, ERanPersonalLockSlot::Inven, ERanPersonalLockSlot::Locker };
	static const TCHAR* Names[3] = { TEXT("อุปกรณ์ (Equip)"), TEXT("กระเป๋า (Inven)"), TEXT("คลัง (Locker)") };
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (int32 i = 0; i < 3; ++i)
	{
		const ERanPersonalLockSlot S = Slots[i];
		const FRanPersonalLockSlotState St = Net->GetPersonalLockState(S);
		Row->AddSlot().FillWidth(0.33f).Padding(2.0f)
		[
			MakePgBtn(PC, FString::Printf(TEXT("%s\n%s"), Names[i], St.bLocked ? TEXT("[Locked]") : TEXT("[Unlocked]")),
				FOnClicked::CreateLambda([this, WeakPC, S]() { if (!WeakPC.IsValid()) return FReply::Handled(); SelectedLockSlot = S; RefreshPersonalLock(WeakPC.Get()); return FReply::Handled(); }),
				34.0f, SelectedLockSlot == S)
		];
	}
	PersonalLockSlotsBox->AddSlot().AutoHeight()[ Row ];

	const FRanPersonalLockSlotState CurSt = Net->GetPersonalLockState(SelectedLockSlot);
	if (PersonalLockStatusText.IsValid())
	{
		PersonalLockStatusText->SetText(FText::FromString(FString::Printf(
			TEXT("สถานะ: %s | ผิดพลาด: %d | กู้คืน PIN: %s"),
			CurSt.bLocked ? TEXT("ล็อคอยู่") : TEXT("ปลดล็อค"),
			CurSt.ErrorCount,
			CurSt.RecoveredPin.IsEmpty() ? TEXT("-") : *CurSt.RecoveredPin)));
	}
}

void FRanPhaseGWindows::RefreshAutoPilot(ARanPlayerController* PC)
{
	if (!PC || !AutoPilotSkillPickBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const FRanAutoPilotState& St = Net->GetAutoPilotState();
	if (!bAutoPilotConfigSynced)
	{
		DraftAutoPilotConfig = St.Config;
		DraftAutoPilotConfig.HuntRadius = FMath::Clamp(DraftAutoPilotConfig.HuntRadius <= 1.0f ? 300.0f : DraftAutoPilotConfig.HuntRadius, 50.0f, 500.0f);
		bAutoPilotConfigSynced = true;
	}

	if (AutoPilotHeaderText.IsValid())
	{
		AutoPilotHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("สถานะ AutoPilot: %s | เวลาคงเหลือ: %s"),
			(St.bActive || PC->bAutoBotEnabled) ? TEXT("กำลังทำงาน (ON)") : TEXT("หยุดทำงาน (OFF)"),
			*FormatDurationHMS(static_cast<float>(St.RemainingSeconds)))));
	}
	if (AutoPilotConfigText.IsValid())
	{
		AutoPilotConfigText->SetText(FText::FromString(FString::Printf(
			TEXT("รัศมีล่า: %.0f (สูงสุด 500) | ตามหัวหน้า: %s | บัพซ้ำ: %s | สกิลโจมตี %d/40 | สกิลเสริม %d/40"),
			DraftAutoPilotConfig.HuntRadius,
			DraftAutoPilotConfig.bFollowLeader ? TEXT("เปิด") : TEXT("ปิด"),
			DraftAutoPilotConfig.bAutoReskill ? TEXT("เปิด") : TEXT("ปิด"),
			DraftAutoPilotConfig.AttackSkillKeys.Num(),
			DraftAutoPilotConfig.SupportSkillKeys.Num())));
	}

	TWeakObjectPtr<ARanPlayerController> WeakPC(PC);
	AutoPilotSkillPickBox->ClearChildren();
	for (const FRanSkillInfo& Sk : PC->LocalSkills)
	{
		const int32 Key = PackSkillKey(Sk.MainID, Sk.SubID);
		const bool bAtk = DraftAutoPilotConfig.AttackSkillKeys.Contains(Key);
		const bool bSup = DraftAutoPilotConfig.SupportSkillKeys.Contains(Key);
		AutoPilotSkillPickBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(225, 232, 242)))
				.Text(FText::FromString(FString::Printf(TEXT("%s (Lv.%d)"), *Net->GetSkillName(Sk.MainID, Sk.SubID), Sk.Level + 1)))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
			[
				MakePgBtn(PC, bAtk ? TEXT("Atk [ON]") : TEXT("+ Atk"), FOnClicked::CreateLambda([this, WeakPC, Key]()
				{
					if (!WeakPC.IsValid()) return FReply::Handled();
					if (DraftAutoPilotConfig.AttackSkillKeys.Contains(Key)) DraftAutoPilotConfig.AttackSkillKeys.Remove(Key);
					else if (DraftAutoPilotConfig.AttackSkillKeys.Num() < 40) DraftAutoPilotConfig.AttackSkillKeys.Add(Key);
					RefreshAutoPilot(WeakPC.Get());
					return FReply::Handled();
				}), 19.0f, bAtk)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakePgBtn(PC, bSup ? TEXT("Sup [ON]") : TEXT("+ Sup"), FOnClicked::CreateLambda([this, WeakPC, Key]()
				{
					if (!WeakPC.IsValid()) return FReply::Handled();
					if (DraftAutoPilotConfig.SupportSkillKeys.Contains(Key)) DraftAutoPilotConfig.SupportSkillKeys.Remove(Key);
					else if (DraftAutoPilotConfig.SupportSkillKeys.Num() < 40) DraftAutoPilotConfig.SupportSkillKeys.Add(Key);
					RefreshAutoPilot(WeakPC.Get());
					return FReply::Handled();
				}), 19.0f, bSup)
			]
		];
	}

	// Pet Food (ItemType == 36) & Buff Card (ItemType == 103) Bag Bindings
	AutoPilotSkillPickBox->AddSlot().AutoHeight().Padding(0, 6, 0, 2)
	[
		SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
		.Text(FText::FromString(FString::Printf(TEXT("ผูกอาหารสัตว์เลี้ยง (%d,%d) & การ์ดบัพ (%d,%d) จากกระเป๋า:"),
			DraftAutoPilotConfig.PetFoodMain, DraftAutoPilotConfig.PetFoodSub,
			DraftAutoPilotConfig.BuffCardMain, DraftAutoPilotConfig.BuffCardSub)))
	];
	for (const FRanInvenItemInfo& It : PC->LocalInventory)
	{
		const int32 IType = ResolveItemTypeSafe(Net, It.MainID, It.SubID);
		if (IType != 36 && IType != 103) continue;
		const int32 IM = It.MainID, IS = It.SubID, IX = It.PosX, IY = It.PosY;
		const bool bIsPetFood = (IType == 36);
		const bool bBound = bIsPetFood
			? (DraftAutoPilotConfig.PetFoodMain == IM && DraftAutoPilotConfig.PetFoodSub == IS)
			: (DraftAutoPilotConfig.BuffCardMain == IM && DraftAutoPilotConfig.BuffCardSub == IS);
		AutoPilotSkillPickBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(210, 232, 248)))
				.Text(FText::FromString(FString::Printf(TEXT("[%s] %s (%d,%d)"), bIsPetFood ? TEXT("PetFood") : TEXT("BuffCard"), *FormatItemLabel(Net, IM, IS), IX, IY)))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakePgBtn(PC, bBound ? TEXT("ผูกแล้ว [ON]") : TEXT("ผูกใช้งาน"), FOnClicked::CreateLambda([this, WeakPC, bIsPetFood, IM, IS, IX, IY]()
				{
					if (!WeakPC.IsValid()) return FReply::Handled();
					if (bIsPetFood)
					{
						DraftAutoPilotConfig.PetFoodMain = IM; DraftAutoPilotConfig.PetFoodSub = IS;
						DraftAutoPilotConfig.PetFoodX = IX; DraftAutoPilotConfig.PetFoodY = IY;
					}
					else
					{
						DraftAutoPilotConfig.BuffCardMain = IM; DraftAutoPilotConfig.BuffCardSub = IS;
						DraftAutoPilotConfig.BuffCardX = IX; DraftAutoPilotConfig.BuffCardY = IY;
					}
					RefreshAutoPilot(WeakPC.Get());
					return FReply::Handled();
				}), 19.0f, bBound)
			]
		];
	}
}

void FRanPhaseGWindows::RefreshHelp(ARanPlayerController* PC)
{
	if (!PC || !HelpTreeListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	if (HelpTipBannerText.IsValid())
	{
		const TArray<FString>& Tips = Net->GetGameTips();
		if (Tips.Num() > 0)
		{
			const int32 TipIdx = FMath::Abs(SelectedHelpNodeIdx) % Tips.Num();
			HelpTipBannerText->SetText(FText::FromString(FString::Printf(TEXT("Tip: %s"), *Tips[TipIdx])));
		}
	}

	const TArray<FRanHelpNodeDef>& Nodes = Net->GetHelpNodes();
	const FString Filter = HelpSearchBox.IsValid() ? HelpSearchBox->GetText().ToString().TrimStartAndEnd() : FString();

	TWeakObjectPtr<ARanPlayerController> WeakPC(PC);
	HelpTreeListBox->ClearChildren();
	const FRanHelpNodeDef* SelectedNode = nullptr;
	for (const FRanHelpNodeDef& N : Nodes)
	{
		if (N.NodeIndex == SelectedHelpNodeIdx) SelectedNode = &N;
		if (!Filter.IsEmpty())
		{
			if (!N.Title.Contains(Filter) && !N.Content.Contains(Filter)) continue;
		}
		else if (N.ParentIndex >= 0 && !ExpandedHelpNodes.Contains(N.ParentIndex))
		{
			continue;
		}

		const FString Indent = FString::ChrN(FMath::Clamp(N.Depth, 0, 4) * 2, TEXT(' '));
		const int32 NodeIdx = N.NodeIndex;
		HelpTreeListBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			MakePgBtn(PC, FString::Printf(TEXT("%s• %s"), *Indent, *N.Title), FOnClicked::CreateLambda([this, WeakPC, NodeIdx]()
			{
				if (!WeakPC.IsValid()) return FReply::Handled();
				SelectedHelpNodeIdx = NodeIdx;
				if (ExpandedHelpNodes.Contains(NodeIdx)) ExpandedHelpNodes.Remove(NodeIdx);
				else ExpandedHelpNodes.Add(NodeIdx);
				RefreshHelp(WeakPC.Get());
				return FReply::Handled();
			}), 20.0f, N.NodeIndex == SelectedHelpNodeIdx)
		];
	}

	if (!SelectedNode && Nodes.Num() > 0) SelectedNode = &Nodes[0];
	if (SelectedNode)
	{
		if (HelpContentTitleText.IsValid()) HelpContentTitleText->SetText(FText::FromString(SelectedNode->Title));
		if (HelpContentBodyText.IsValid()) HelpContentBodyText->SetText(FText::FromString(SelectedNode->Content.IsEmpty() ? TEXT("(เลือกหัวข้อย่อยด้านซ้ายเพื่ออ่านรายละเอียด)") : SelectedNode->Content));
	}
}

void FRanPhaseGWindows::RefreshPbg(ARanPlayerController* PC)
{
	if (!PC || !PbgScoreListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const FRanPbgState& St = Net->GetPbgState();
	if (PbgHeaderText.IsValid())
	{
		PbgHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("สถานะ: %s | คงเหลือ: %s | สมัคร: %s | คิว: %s (%d)"),
			*FormatPvpStateLabel(St.State), *FormatDurationHMS(St.RemainSeconds),
			St.bRegistered ? TEXT("ลงทะเบียนแล้ว") : TEXT("ยังไม่สมัคร"),
			St.bQueued ? TEXT("กำลังรอ") : TEXT("-"), St.QueueNum)));
	}

	PbgScoreListBox->ClearChildren();
	for (const FRanPbgPlayerScoreEntry& R : St.Rankings)
	{
		PbgScoreListBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(228, 236, 248)))
			.Text(FText::FromString(FString::Printf(TEXT("#%d %s | K:%d D:%d H:%d R:%d | Score:%d"),
				R.Rank, *R.CharName, R.Kills, R.Deaths, R.Heal, R.Resu, R.TotalScore)))
		];
	}
}

void FRanPhaseGWindows::RefreshWoe(ARanPlayerController* PC)
{
	if (!PC || !WoeRankListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const FRanWoeState& St = Net->GetWoeState();
	if (WoeHeaderText.IsValid())
	{
		WoeHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("WoE (monaf_sg): %s | คงเหลือ: %s | ผู้ยึดหอ: %s (หัวหน้า: %s)"),
			*FormatPvpStateLabel(St.State), *FormatDurationHMS(St.RemainSeconds),
			St.TowerClubName.IsEmpty() ? TEXT("-") : *St.TowerClubName,
			St.TowerLeaderName.IsEmpty() ? TEXT("-") : *St.TowerLeaderName)));
	}

	WoeRankListBox->ClearChildren();
	if (WoeRankTab == 0)
	{
		for (const FRanWoeGuildRankEntry& G : St.GuildRankings)
		{
			WoeRankListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(228, 236, 248)))
				.Text(FText::FromString(FString::Printf(TEXT("#%d %s (หัวหน้า %s) | K:%d D:%d"), G.ClubRanking, *G.ClubName, *G.LeaderName, G.Kills, G.Deaths)))
			];
		}
	}
	else if (WoeRankTab == 1)
	{
		for (const FRanWoePlayerRankEntry& P : St.PlayerRankings)
		{
			WoeRankListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(228, 236, 248)))
				.Text(FText::FromString(FString::Printf(TEXT("#%d %s | K:%d D:%d Hits:%d"), P.Ranking, *P.Name, P.Kills, P.Deaths, P.HitCount)))
			];
		}
	}
	else
	{
		for (const FRanWoeResuRankEntry& R : St.ResuRankings)
		{
			WoeRankListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(228, 236, 248)))
				.Text(FText::FromString(FString::Printf(TEXT("#%d %s | ชุบชีวิต:%d"), R.Ranking, *R.Name, R.ResuNum)))
			];
		}
	}
}

void FRanPhaseGWindows::RefreshContriShop(ARanPlayerController* PC)
{
	if (!PC || !ContriShopListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	if (ContriShopHeaderText.IsValid())
	{
		ContriShopHeaderText->SetText(FText::FromString(FString::Printf(TEXT("แต้มผลงานของคุณ: %d"), Net->GetPhaseGCurrencies().ContributionPoint)));
	}

	TWeakObjectPtr<ARanPlayerController> WeakPC(PC);
	TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
	const TArray<FRanContributionShopItem> Items = Net->GetContributionShopItems(ActiveNpcShopFile);
	if (ContriShopCatBox.IsValid())
	{
		ContriShopCatBox->ClearChildren();
		TArray<int32> SeenCats;
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		Row->AddSlot().AutoWidth().Padding(2, 0)[ MakePgBtn(PC, TEXT("ทั้งหมด"), FOnClicked::CreateLambda([this, WeakPC]() { if (!WeakPC.IsValid()) return FReply::Handled(); SelectedContriCatID = -1; RefreshContriShop(WeakPC.Get()); return FReply::Handled(); }), 19.0f, SelectedContriCatID < 0) ];
		for (const FRanContributionShopItem& It : Items)
		{
			if (!SeenCats.Contains(It.CategoryID) && SeenCats.Num() < 6)
			{
				SeenCats.Add(It.CategoryID);
				const int32 CID = It.CategoryID;
				Row->AddSlot().AutoWidth().Padding(2, 0)
				[
					MakePgBtn(PC, It.CategoryName.IsEmpty() ? FString::Printf(TEXT("หมวด %d"), CID) : It.CategoryName,
						FOnClicked::CreateLambda([this, WeakPC, CID]() { if (!WeakPC.IsValid()) return FReply::Handled(); SelectedContriCatID = CID; RefreshContriShop(WeakPC.Get()); return FReply::Handled(); }), 19.0f, SelectedContriCatID == CID)
				];
			}
		}
		ContriShopCatBox->AddSlot().AutoHeight()[ Row ];
	}

	ContriShopListBox->ClearChildren();
	for (const FRanContributionShopItem& It : Items)
	{
		if (SelectedContriCatID >= 0 && It.CategoryID != SelectedContriCatID) continue;
		const int32 IM = It.ItemMain, IS = It.ItemSub;
		ContriShopListBox->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(228, 236, 248)))
				.Text(FText::FromString(FString::Printf(TEXT("%s (ATK+%d DEF+%d) — %d แต้มผลงาน"), *FormatItemLabel(Net, IM, IS), It.Damage, It.Defense, It.ContributionPrice)))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakePgBtn(PC, TEXT("แลกซื้อ"), FOnClicked::CreateLambda([this, WeakNet, IM, IS]() { if (WeakNet.IsValid()) WeakNet->SendContributionShopPurchase(ActiveNpcMainID, ActiveNpcSubID, IM, IS); return FReply::Handled(); }), 20.0f, true)
			]
		];
	}
}

void FRanPhaseGWindows::RefreshCurrencyShop(ARanPlayerController* PC)
{
	if (!PC || !CurrencyShopListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const FRanPhaseGAccountCurrencies& Cur = Net->GetPhaseGCurrencies();
	if (CurrencyShopHeaderText.IsValid())
	{
		CurrencyShopHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("Gold: %lld | GamePoint: %d | WarChip: %d"), PC->LocalMoney, Cur.GamePoints, Cur.WarChips)));
	}

	TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
	CurrencyShopListBox->ClearChildren();
	for (const FRanCurrencyShopItem& It : Net->GetCurrencyShopItems(ActiveNpcShopFile))
	{
		const int32 IM = It.ItemMain, IS = It.ItemSub;
		CurrencyShopListBox->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(228, 236, 248)))
				.Text(FText::FromString(FString::Printf(TEXT("%s | Gold:%lld GP:%d WC:%d"), *FormatItemLabel(Net, IM, IS), It.MoneyPrice, It.GamePointPrice, It.WarChipPrice)))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakePgBtn(PC, TEXT("ซื้อ"), FOnClicked::CreateLambda([this, WeakNet, IM, IS]() { if (WeakNet.IsValid()) WeakNet->SendCurrencyShopPurchase(ActiveNpcMainID, ActiveNpcSubID, IM, IS); return FReply::Handled(); }), 20.0f, true)
			]
		];
	}
}

void FRanPhaseGWindows::RefreshSkillPurchase(ARanPlayerController* PC)
{
	if (!PC || !SkillPurchaseListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	if (SkillPurchaseHeaderText.IsValid())
	{
		SkillPurchaseHeaderText->SetText(FText::FromString(FString::Printf(TEXT("Skill Point คงเหลือ: %d | Gold: %lld"), PC->LocalCharProfile.SkillPoint, PC->LocalMoney)));
	}

	TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
	SkillPurchaseListBox->ClearChildren();
	for (const FRanSkillPurchaseEntry& E : Net->GetSkillPurchaseEntries())
	{
		const int32 SM = E.SkillMain, SS = E.SkillSub;
		SkillPurchaseListBox->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(228, 236, 248)))
				.Text(FText::FromString(FString::Printf(TEXT("%s (%d,%d) — ราคา: %lld"), *Net->GetSkillName(SM, SS), SM, SS, E.Cost)))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakePgBtn(PC, TEXT("ซื้อสกิล"), FOnClicked::CreateLambda([WeakNet, SM, SS]() { if (WeakNet.IsValid()) WeakNet->SendPurchaseSkill(SM, SS); return FReply::Handled(); }), 20.0f, true)
			]
		];
	}
}

void FRanPhaseGWindows::RefreshChaosMachine(ARanPlayerController* PC)
{
	if (!PC || !ChaosMachineListBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	if (ChaosMachineHeaderText.IsValid())
	{
		ChaosMachineHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("เลือกไอเท็มในกระเป๋า: (%d, %d) | Gold: %lld"), SelectedChaosInvenX, SelectedChaosInvenY, PC->LocalMoney)));
	}

	TWeakObjectPtr<ARanPlayerController> WeakPC(PC);
	TWeakObjectPtr<URanNetBridgeSubsystem> WeakNet(Net);
	ChaosMachineListBox->ClearChildren();
	ChaosMachineListBox->AddSlot().AutoHeight().Padding(0, 2)
	[
		SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(160, 230, 255)))
		.Text(FText::FromString(TEXT("1. เลือกไอเท็มจากกระเป๋า:")))
	];
	int32 BagShown = 0;
	for (const FRanInvenItemInfo& It : PC->LocalInventory)
	{
		if (++BagShown > 10) break;
		const int32 IX = It.PosX, IY = It.PosY;
		ChaosMachineListBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			MakePgBtn(PC, FString::Printf(TEXT("(%d,%d) %s"), IX, IY, *FormatItemLabel(Net, It.MainID, It.SubID)),
				FOnClicked::CreateLambda([this, WeakPC, IX, IY]() { if (!WeakPC.IsValid()) return FReply::Handled(); SelectedChaosInvenX = IX; SelectedChaosInvenY = IY; RefreshChaosMachine(WeakPC.Get()); return FReply::Handled(); }),
				19.0f, SelectedChaosInvenX == IX && SelectedChaosInvenY == IY)
		];
	}
	ChaosMachineListBox->AddSlot().AutoHeight().Padding(0, 6, 0, 2)
	[
		SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(255, 224, 132)))
		.Text(FText::FromString(TEXT("2. สูตร Chaos Machine:")))
	];
	for (const FRanChaosMachineDef& Def : Net->GetChaosMachineDefs())
	{
		ChaosMachineListBox->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(PC->GetThaiFont(8)).ColorAndOpacity(FSlateColor(PgSRGB(235, 220, 180)))
				.Text(FText::FromString(FString::Printf(TEXT("Group %d -> %d | อัตรา %.1f%% | Gold %lld"), Def.ReqGroupID, Def.ResultGroupID, Def.ChancePct, Def.Cost)))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakePgBtn(PC, TEXT("หลอม Chaos"), FOnClicked::CreateLambda([this, WeakPC, WeakNet]()
				{
					if (!WeakPC.IsValid() || !WeakNet.IsValid()) return FReply::Handled();
					int32 PX = SelectedChaosInvenX;
					int32 PY = SelectedChaosInvenY;
					if (PX < 0 && WeakPC->LocalInventory.Num() > 0)
					{
						PX = WeakPC->LocalInventory[0].PosX;
						PY = WeakPC->LocalInventory[0].PosY;
					}
					if (PX >= 0) WeakNet->SendChaosMachine(PX, PY, ActiveNpcGlobID);
					return FReply::Handled();
				}), 20.0f, true)
			]
		];
	}
}

void FRanPhaseGWindows::RefreshAutoPotionUI(ARanPlayerController* PC)
{
	if (!PC || !AutoPotionStatusText.IsValid()) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	bool bMapAllow = true;
	if (Net)
	{
		const FRanAutoPotionState& St = Net->GetAutoPotionState();
		if (!bDraftAutoPotSynced)
		{
			bDraftAutoPotActive = St.bActive || PC->bAutoPotionEnabled;
			DraftAutoPotHP = (St.HPThreshold > 0.0f) ? St.HPThreshold : 55.0f;
			DraftAutoPotMP = (St.MPThreshold > 0.0f) ? St.MPThreshold : 40.0f;
			DraftAutoPotSP = (St.SPThreshold > 0.0f) ? St.SPThreshold : 30.0f;
			bDraftAutoPotSynced = true;
		}
		FRanMapRegistryEntry MapMeta;
		if (Net->GetMapAxisInfo(PC->CurrentMapMain, PC->CurrentMapSub, MapMeta))
		{
			bMapAllow = MapMeta.bUseAutoPotion;
		}
	}
	AutoPotionStatusText->SetText(FText::FromString(FString::Printf(
		TEXT("สถานะ: %s\nHP < %.0f%% | MP < %.0f%% | SP < %.0f%%\n%s"),
		bDraftAutoPotActive ? TEXT("เปิดใช้งาน (ON)") : TEXT("ปิดใช้งาน (OFF)"),
		DraftAutoPotHP, DraftAutoPotMP, DraftAutoPotSP,
		bMapAllow ? TEXT("แผนที่นี้รองรับ AutoPotion (0.1s delay)") : TEXT("[คำเตือน] แผนที่นี้ห้ามใช้ AutoPotion"))));
}
