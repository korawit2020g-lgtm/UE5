#include "RanGameMode.h"
#include "RanCharacterAppearance.h"
#include "RanClubEmblemManager.h"
#include "RanFoliageScatterManager.h"
#include "RanGraphicsOptimizer.h"
#include "RanLevelEffectManager.h"
#include "RanMapPropManager.h"
#include "RanMapVisualsHelper.h"
#include "RanNetBridgeSubsystem.h"
#include "RanNpcAnimHelper.h"
#include "RanParityWindows.h"
#include "RanPhaseGAudit.h"
#include "RanPhaseGWindows.h"
#include "RanQuickbarSync.h"
#include "RanPlayerCharacter.h"
#include "RanRemotePlayerManager.h"
#include "RanStyle3VisualsManager.h"
#include "RanVfxAudioManager.h"
#include "RanWarAndPetHelper.h"
#include "Components/StaticMeshComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "Styling/CoreStyle.h"

namespace
{
	FLinearColor RxSRGB(uint8 R, uint8 G, uint8 B, uint8 A = 255)
	{
		return FLinearColor(R / 255.0f, G / 255.0f, B / 255.0f, A / 255.0f);
	}
}

void ARanPlayerController::BuildPhaseRXWindows(TSharedPtr<SWidget>& RootOverlayWidget)
{
	TSharedPtr<SOverlay> RootOverlayRef = StaticCastSharedPtr<SOverlay>(RootOverlayWidget);
	if (!RootOverlayRef.IsValid()) return;

	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TitleFont = GetThaiFont(11);
	const FSlateFontInfo BodyFont = GetThaiFont(9);
	const FSlateFontInfo TinyFont = GetThaiFont(8);

	auto MakeCard = [&](const FString& Title, TSharedRef<SWidget> Body, FOnClicked OnClose) -> TSharedRef<SWidget>
	{
		return MakeRanWindowFrame(Title,
			SNew(SBox).Padding(FMargin(10.0f, 8.0f))[ Body ],
			true,
			OnClose);
	};

	auto MakeRxBtn = [&](const FString& Label, FOnClicked OnClick) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
		.ButtonStyle(&RanButtonStyle)
		.OnClicked(OnClick)
		.ContentPadding(FMargin(8.0f, 4.0f))
		[
			SNew(STextBlock)
			.Font(BodyFont)
			.Text(FText::FromString(Label))
			.ColorAndOpacity(FSlateColor(FLinearColor::White))
			.Justification(ETextJustify::Center)
		];
	};

	// 1. Phase T / Step 8: Compact Tyranny War Top-Center Status Bar + Scoreboard & Pet [J] shortcuts
	const bool bSoftThemeRx = (UiThemeMode == 1 && SoftTooltipPanelBrush.IsValid());
	SAssignNew(TyrannyHudBox, SBox)
	[
		SNew(SBorder)
		.BorderImage(bSoftThemeRx ? SoftTooltipPanelBrush.Get() : WhiteBrush)
		.BorderBackgroundColor(bSoftThemeRx ? FLinearColor(0.92f, 0.95f, 1.0f, 0.92f) : RxSRGB(14, 18, 28, 210))
		.Padding(FMargin(bSoftThemeRx ? 7.0f : 0.0f, bSoftThemeRx ? 5.0f : 0.0f))
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(bSoftThemeRx ? RxSRGB(14, 18, 28, 190) : FLinearColor(0.0f, 0.0f, 0.0f, 0.0f))
			.Padding(FMargin(10.0f, 3.0f))
			[
				SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
			[
				SAssignNew(TyrannyTimerText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("Tyranny [IDLE]  30:00  |  T1:NEU  T2:NEU  T3:NEU")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 218, 110)))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeRxBtn(TEXT("War / Ranks"), FOnClicked::CreateLambda([this]() -> FReply
				{
					if (WarAndPetHelper.IsValid())
					{
						WarAndPetHelper->ToggleWarScoreboard(this);
					}
					return FReply::Handled();
				}))
			]
			]
		]
	];

	// 2..5 Replaced by Step 7 XML-Faithful Parity Windows (FRanParityWindows::BuildWindows):
	// DIALOGUE_WINDOW, MARKET_WINDOW, NPCSHOP_WINDOW, NPC_ITEM_EXCHANGE_WINDOW,
	// QUEST_WINDOW [T], LARGEMAP_WINDOW [M], ITEMBANK_WINDOW [B], GrindWindowBox [U], GAME_MENU [Esc/O].
	if (!ParityWindows.IsValid())
	{
		ParityWindows = MakeShared<FRanParityWindows>();
	}
	ParityWindows->BuildWindows(this, RootOverlayWidget);

	// 6. Step 3: Upgraded Private Market Window (ตั้งร้านตลาดปลอดภาษี & เดินดูร้านผู้เล่นอื่น)
	SAssignNew(PMarketWindowBox, SBox)
	.WidthOverride(420.0f)
	[
		MakeCard(TEXT("ตลาดปลอดภาษี • ตั้งร้าน & ซื้อขาย (Private Market)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
				[
					SAssignNew(PMarketTitleInputBox, SEditableTextBox)
					.Font(BodyFont)
					.HintText(FText::FromString(TEXT("ตั้งชื่อร้านของคุณ (ตั้งชื่อก่อนวางขายสินค้า)...")))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)
				[
					MakeRxBtn(TEXT("ตั้งชื่อร้าน"), FOnClicked::CreateLambda([this]() -> FReply
					{
						const FString Title = (PMarketTitleInputBox.IsValid() && !PMarketTitleInputBox->GetText().ToString().TrimStartAndEnd().IsEmpty())
							? PMarketTitleInputBox->GetText().ToString().TrimStartAndEnd()
							: (LocalCharProfile.CharName.IsEmpty() ? TEXT("UEZEST Market Stall") : FString::Printf(TEXT("ร้านของ %s"), *LocalCharProfile.CharName));
						if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							Net->SendPrivateMarketTitle(Title);
						}
						AppendChatLine(FString::Printf(TEXT("[Market] ตั้งชื่อร้าน '%s' — พร้อมวางขายสินค้า"), *Title), 6);
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)
				[
					MakeRxBtn(TEXT("เปิดร้าน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketOpenStallClicked))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeRxBtn(TEXT("ปิดร้าน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketCloseStallClicked))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
				[
					SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ราคาตั้งขาย (Gold):"))).ColorAndOpacity(FSlateColor(RxSRGB(255, 224, 130)))
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					SAssignNew(PMarketPriceInputBox, SEditableTextBox)
					.Font(BodyFont)
					.Text(FText::FromString(TEXT("10000")))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เลือกไอเท็มจากกระเป๋า [I] หรือคลิกด้านล่างเพื่อตั้งราคาขาย:")))
				.ColorAndOpacity(FSlateColor(RxSRGB(175, 220, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox)
				.MaxDesiredHeight(86.0f)
				.Clipping(EWidgetClipping::ClipToBounds)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(PMarketBagQuickListBox, SVerticalBox)
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ตารางสินค้าในร้านของเรา (6x4 — คลิกเพื่อถอดออก):")))
				.ColorAndOpacity(FSlateColor(RxSRGB(160, 255, 185)))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(PMarketMyStallListBox, SVerticalBox)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ร้านค้าผู้เล่นใกล้เคียง (คลิกเพื่อดูและซื้อสินค้าในตาราง 6x4):")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 210, 140)))
			]
			+ SVerticalBox::Slot().AutoHeight().MaxHeight(68.0f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(PMarketBrowseStallsBox, SVerticalBox)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)
			[
				SAssignNew(PMarketBrowseListBox, SVerticalBox)
			],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnTogglePrivateMarketClicked))
	];

	// 7. Step 3: Upgraded 2-Sided Trade Window (6x2 My Offer + 6x2 Read-Only Partner Offer)
	SAssignNew(TradeFullWindowBox, SBox)
	.WidthOverride(520.0f)
	[
		MakeCard(TEXT("แลกเปลี่ยนไอเท็ม 2 ฝั่ง (Player Trade)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 4)
			[
				SAssignNew(TradeStatusText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("สถานะ: พร้อมแลกเปลี่ยน | ฝั่งเรา: รอ | คู่ค้า: รอ")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 232, 150)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(20, 26, 36, 210)).Padding(FMargin(6.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ฝั่งของเรา (6x2 — คลิกเพื่อนำออก)"))).ColorAndOpacity(FSlateColor(RxSRGB(140, 235, 255))) ]
						+ SVerticalBox::Slot().AutoHeight()[ SAssignNew(TradeMyOfferListBox, SVerticalBox) ]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(4, 0, 0, 0)
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(28, 22, 34, 210)).Padding(FMargin(6.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ฝั่งคู่ค้า (6x2 — อ่านอย่างเดียว)"))).ColorAndOpacity(FSlateColor(RxSRGB(255, 195, 130))) ]
						+ SVerticalBox::Slot().AutoHeight()[ SAssignNew(TradePartnerOfferListBox, SVerticalBox) ]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("คลิกหรือลากไอเท็มจากกระเป๋า [I] หรือด้านล่างเพื่อเพิ่มลงช่องแลกเปลี่ยน:"))).ColorAndOpacity(FSlateColor(RxSRGB(185, 215, 240)))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox)
				.MaxDesiredHeight(92.0f)
				.Clipping(EWidgetClipping::ClipToBounds)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(TradeBagQuickListBox, SVerticalBox)
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
				[
					SAssignNew(TradeGoldInputBox, SEditableTextBox)
					.Font(BodyFont)
					.Text(FText::FromString(TEXT("0")))
					.HintText(FText::FromString(TEXT("จำนวนเงิน Gold...")))
				]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRxBtn(TEXT("ใส่เงิน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeSetGoldClicked)) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 3, 0)[ MakeRxBtn(TEXT("ล็อก (Lock)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeLockClicked)) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(3, 0, 3, 0)[ MakeRxBtn(TEXT("ตกลง (Agree)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeAgreeClicked)) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(3, 0, 0, 0)[ MakeRxBtn(TEXT("ยกเลิก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeCancelClicked)) ]
			],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeCancelClicked))
	];

	// 8. Step 3 / Phase B: Upgraded Interactive Locker / Storage Window [L] (6x8 x 5 Channels)
	TSharedRef<SHorizontalBox> LockerChannelsRow = SNew(SHorizontalBox);
	for (int32 ch = 0; ch < 5; ++ch)
	{
		LockerChannelsRow->AddSlot().FillWidth(1.0f).Padding(ch == 0 ? 0.0f : 2.0f, 0.0f, ch == 4 ? 0.0f : 2.0f, 0.0f)
		[
			SAssignNew(LockerChannelTabBorders[ch], SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(ch == 0 ? RxSRGB(40, 95, 165, 210) : RxSRGB(20, 32, 48, 160))
			.Padding(FMargin(2.0f))
			[
				SNew(SButton)
				.ButtonStyle(&RanButtonStyle)
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageChannelClicked, ch))
				.ContentPadding(FMargin(4.0f, 3.0f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SAssignNew(LockerChannelTabTexts[ch], STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(ch >= 3 ? FString::Printf(TEXT("ช่อง %d 🔒"), ch + 1) : FString::Printf(TEXT("ช่อง %d"), ch + 1)))
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
			]
		];
	}

	SAssignNew(LockerFullWindowBox, SBox)
	.WidthOverride(330.0f)
	[
		MakeCard(TEXT("คลังเก็บของ (Locker / Storage) [L]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				LockerChannelsRow
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SAssignNew(LockerCh45HintText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("ช่อง 1-3: เปิดใช้งานปกติ | ช่อง 4-5: ตามสิทธิ์พรีเมียม")))
				.ColorAndOpacity(FSlateColor(RxSRGB(180, 215, 245)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 2)
			[
				SAssignNew(LockerGoldText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("เงินในคลัง: 0 Gold | เงินในตัว: 0 Gold")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 224, 115)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
				[
					SAssignNew(LockerGoldInputBox, SEditableTextBox)
					.Font(BodyFont)
					.Text(FText::FromString(TEXT("10000")))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakeRxBtn(TEXT("ฝากเงิน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageSaveGoldClicked)) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRxBtn(TEXT("ถอนเงิน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageDrawGoldClicked)) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ตารางคลังเก็บของ 6x8 (คลิกซ้าย: หยิบ/สลับ | คลิกขวา: ถอน | ลากจาก [I] เพื่อฝาก):"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 245, 190)))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(LockerItemListBox, SVerticalBox)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ฝากด่วนจากกระเป๋า [I] (คลิกเพื่อฝาก):"))).ColorAndOpacity(FSlateColor(RxSRGB(175, 215, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight().MaxHeight(78.0f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(LockerBagQuickListBox, SVerticalBox)
				]
			],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleStorageClicked))
	];

	// 9. Step 3 / Step 8: Live Party Member HP/MP Overlay HUD (ซ้ายบน ใต้แถบสเตตัส)
	SAssignNew(PartyOverlayHudBox, SBox)
	.WidthOverride(235.0f)
	[
		SNew(SBorder)
		.BorderImage(bSoftThemeRx ? SoftTooltipPanelBrush.Get() : WhiteBrush)
		.BorderBackgroundColor(bSoftThemeRx ? FLinearColor(0.92f, 0.95f, 1.0f, 0.92f) : RxSRGB(12, 16, 24, 195))
		.Padding(FMargin(bSoftThemeRx ? 6.0f : 0.0f, bSoftThemeRx ? 5.0f : 0.0f))
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(bSoftThemeRx ? RxSRGB(12, 16, 24, 190) : FLinearColor(0.0f, 0.0f, 0.0f, 0.0f))
			.Padding(FMargin(6.0f, 4.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("สมาชิกปาร์ตี้ [P]"))).ColorAndOpacity(FSlateColor(RxSRGB(130, 235, 255)))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakeRxBtn(TEXT("ออก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPartyLeaveClicked))
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(PartyOverlayListBox, SVerticalBox)
				]
			]
		]
	];

	// 10. Step 3 / Phase B / M5: Upgraded Club / Guild Window [G] (Tab 0: ข้อมูล/สมาชิก/รองหัวหน้า, Tab 1: คลังคลับ 6x8 x 5ch + Gold)
	URanNetBridgeSubsystem* RxCfgNet = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const bool bUseClubAlliance = (RxCfgNet && RxCfgNet->GetPhaseGConfigInt(TEXT("UseClubAlliance"), 0) != 0);

	static const TCHAR* SubMasterFlagNames[6] = {
		TEXT("รับเข้าคลับ"),
		TEXT("เตะสมาชิก"),
		TEXT("แก้ประกาศ"),
		TEXT("ตั้งค่า CD"),
		TEXT("โลโก้คลับ"),
		TEXT("เข้าร่วม CDM")
	};

	TSharedRef<SHorizontalBox> ClubTopTabsRow = SNew(SHorizontalBox);
	for (int32 t = 0; t < 2; ++t)
	{
		const FString TabLabel = (t == 0) ? TEXT("ข้อมูลคลับ & สมาชิก") : TEXT("คลังคลับ (Storage)");
		ClubTopTabsRow->AddSlot().FillWidth(1.0f).Padding(t == 0 ? FMargin(0, 0, 2, 0) : FMargin(2, 0, 0, 0))
		[
			SAssignNew(ClubTabBorders[t], SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(t == 0 ? RxSRGB(44, 72, 108, 240) : RxSRGB(28, 34, 46, 220))
			.Padding(FMargin(1.0f))
			[
				SNew(SButton)
				.ButtonStyle(&SlotButtonStyle)
				.ContentPadding(FMargin(6.0f, 3.0f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubTabClicked, t))
				[
					SAssignNew(ClubTabTexts[t], STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(TabLabel))
					.ColorAndOpacity(FSlateColor(t == 0 ? RxSRGB(255, 232, 140) : FLinearColor::White))
				]
			]
		];
	}

	TSharedRef<SHorizontalBox> ClubStorageChanRow = SNew(SHorizontalBox);
	for (int32 ch = 0; ch < 5; ++ch)
	{
		ClubStorageChanRow->AddSlot().FillWidth(1.0f).Padding(1.0f, 0.0f)
		[
			SAssignNew(ClubStorageTabBorders[ch], SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(ch == 0 ? RxSRGB(46, 76, 112, 240) : RxSRGB(26, 30, 40, 220))
			.Padding(FMargin(1.0f))
			[
				SNew(SButton)
				.ButtonStyle(&SlotButtonStyle)
				.ContentPadding(FMargin(4.0f, 2.0f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubStorageChannelClicked, ch))
				[
					SAssignNew(ClubStorageTabTexts[ch], STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(FString::Printf(TEXT("คลัง %d"), ch + 1)))
					.ColorAndOpacity(FSlateColor(ch == 0 ? RxSRGB(255, 232, 140) : FLinearColor::White))
				]
			]
		];
	}

	TSharedRef<SHorizontalBox> SubFlagsRow1 = SNew(SHorizontalBox);
	TSharedRef<SHorizontalBox> SubFlagsRow2 = SNew(SHorizontalBox);
	for (int32 f = 0; f < 6; ++f)
	{
		const int32 BitMask = (1 << f);
		TSharedRef<SHorizontalBox>& TargetRow = (f < 3) ? SubFlagsRow1 : SubFlagsRow2;
		TargetRow->AddSlot().FillWidth(1.0f).Padding(1.5f)
		[
			SNew(SButton)
			.ButtonStyle(&RanButtonStyle)
			.ContentPadding(FMargin(4.0f, 2.0f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubSubMasterToggleFlagClicked, BitMask))
			[
				SAssignNew(ClubSubMasterFlagTexts[f], STextBlock)
				.Font(GetThaiFont(7))
				.Text(FText::FromString(FString::Printf(TEXT("[ ] %s"), SubMasterFlagNames[f])))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
			]
		];
	}

	TSharedRef<SVerticalBox> ClubInfoTabVBox = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
			[
				SAssignNew(ClubInviteBannerBox, SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RxSRGB(35, 65, 95, 220))
				.Padding(FMargin(6.0f, 4.0f))
				.Visibility(EVisibility::Collapsed)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SAssignNew(ClubInviteBannerText, STextBlock)
						.Font(TinyFont)
						.Text(FText::FromString(TEXT("คำเชิญเข้าคลับ")))
						.ColorAndOpacity(FSlateColor(RxSRGB(255, 230, 140)))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 2, 0)
					[
						MakeRxBtn(TEXT("ตอบรับ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubInviteAnswerClicked, true))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakeRxBtn(TEXT("ปฏิเสธ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubInviteAnswerClicked, false))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 3, 6, 0)
				[
					SAssignNew(ClubEmblemBox, SBox)
					.WidthOverride(16.0f)
					.HeightOverride(11.0f)
					.Visibility(EVisibility::Collapsed)
					[
						SAssignNew(ClubEmblemImage, SImage)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					SAssignNew(ClubHeaderText, STextBlock)
					.Font(BodyFont)
					.Text(FText::FromString(TEXT("สถานะ: ยังไม่ได้สังกัดคลับ\nหัวหน้าคลับ: - | ระดับ: 0")))
					.ColorAndOpacity(FSlateColor(RxSRGB(235, 240, 248)))
					.AutoWrapText(true)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
				[
					SAssignNew(ClubNoticeInputBox, SEditableTextBox)
					.Font(BodyFont)
					.HintText(FText::FromString(TEXT("แก้ไขประกาศประจำคลับ...")))
				]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRxBtn(TEXT("บันทึกประกาศ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubSaveNoticeClicked)) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
				[
					SAssignNew(ClubNickInputBox, SEditableTextBox)
					.Font(BodyFont)
					.HintText(FText::FromString(TEXT("ตั้งฉายาของคุณในคลับ...")))
				]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRxBtn(TEXT("เปลี่ยนฉายาของฉัน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubMemberNickSaveClicked)) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("รายชื่อสมาชิกคลับ (ยศ / สถานะ / แผนที่):"))).ColorAndOpacity(FSlateColor(RxSRGB(255, 224, 130)))
			]
			+ SVerticalBox::Slot().AutoHeight().MaxHeight(120.0f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(ClubMemberListBox, SVerticalBox)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
			[
				SAssignNew(ClubSubMasterBox, SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RxSRGB(22, 30, 44, 225))
				.Padding(FMargin(6.0f, 4.0f))
				.Visibility(EVisibility::Collapsed)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)
					[
						SAssignNew(ClubSubMasterTargetText, STextBlock)
						.Font(TinyFont)
						.Text(FText::FromString(TEXT("ตั้งค่าสิทธิ์รองหัวหน้า:")))
						.ColorAndOpacity(FSlateColor(RxSRGB(255, 226, 130)))
					]
					+ SVerticalBox::Slot().AutoHeight() [ SubFlagsRow1 ]
					+ SVerticalBox::Slot().AutoHeight() [ SubFlagsRow2 ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0).HAlign(HAlign_Right)
					[
						MakeRxBtn(TEXT("บันทึกสิทธิ์รองหัวหน้า"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubSubMasterApplyClicked))
					]
				]
			];

	if (bUseClubAlliance)
	{
		ClubInfoTabVBox->AddSlot().AutoHeight().Padding(0, 4, 0, 2)
		[
			SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("พันธมิตรคลับ (Club Alliance):"))).ColorAndOpacity(FSlateColor(RxSRGB(145, 230, 255)))
		];
		ClubInfoTabVBox->AddSlot().AutoHeight().MaxHeight(72.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(ClubAllianceListBox, SVerticalBox)
			]
		];
		ClubInfoTabVBox->AddSlot().AutoHeight().Padding(0, 3)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
			[
				SAssignNew(ClubAllianceInviteInputBox, SEditableTextBox)
				.Font(BodyFont)
				.HintText(FText::FromString(TEXT("ระบุ CharID เป้าหมาย (หรือคลิกเลือกผู้เล่นเป้าหมาย)...")))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakeRxBtn(TEXT("ชวนพันธมิตร"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubAllianceInviteClicked)) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakeRxBtn(TEXT("ออกพันธมิตร"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubAllianceSecedeClicked)) ]
			+ SHorizontalBox::Slot().AutoWidth()[ MakeRxBtn(TEXT("ยุบพันธมิตร"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubAllianceDisbandClicked)) ]
		];
	}

	ClubInfoTabVBox->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 3, 0)[ MakeRxBtn(TEXT("สร้างคลับ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubCreateClicked)) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(3, 0, 3, 0)[ MakeRxBtn(TEXT("ชวนเป้าหมาย"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubInviteClicked)) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(3, 0, 0, 0)[ MakeRxBtn(TEXT("ออกจากคลับ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubLeaveClicked)) ]
	];

	TSharedRef<SVerticalBox> ClubStorageTabVBox = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SAssignNew(ClubStorageGoldText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("เงินคลังคลับ: 0 Gold")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 224, 120)))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakeRxBtn(TEXT("รีเฟรชคลัง"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubStorageRefreshClicked))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
			[
				SAssignNew(ClubStorageGoldInputBox, SEditableTextBox)
				.Font(BodyFont)
				.HintText(FText::FromString(TEXT("จำนวนเงิน Gold...")))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakeRxBtn(TEXT("ฝากเงิน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubStorageSaveGoldClicked)) ]
			+ SHorizontalBox::Slot().AutoWidth()[ MakeRxBtn(TEXT("ถอนเงิน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubStorageDrawGoldClicked)) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4) [ ClubStorageChanRow ]
		+ SVerticalBox::Slot().AutoHeight().MaxHeight(220.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(ClubStorageItemListBox, SVerticalBox)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 2)
		[
			SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("คลิกไอเท็มในกระเป๋าเพื่อฝากเข้าคลังคลับ:"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 215, 255)))
		]
		+ SVerticalBox::Slot().AutoHeight().MaxHeight(92.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(ClubStorageBagQuickListBox, SVerticalBox)
			]
		];
	ClubStorageTabVBox->SetVisibility(EVisibility::Collapsed);

	ClubInfoTabBox = ClubInfoTabVBox;
	ClubStorageTabBox = ClubStorageTabVBox;

	TSharedRef<SVerticalBox> ClubBodyVBox = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5) [ ClubTopTabsRow ]
		+ SVerticalBox::Slot().AutoHeight() [ ClubInfoTabVBox ]
		+ SVerticalBox::Slot().AutoHeight() [ ClubStorageTabVBox ];

	SAssignNew(ClubFullWindowBox, SBox)
	.WidthOverride(500.0f)
	[
		MakeCard(TEXT("คลับ / กิลด์ (Club Management) [G]"),
			ClubBodyVBox,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnOpenSocialWindowClicked, 2))
	];

	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.0f, 4.0f, 0.0f, 0.0f)[ TyrannyHudBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(62.0f, 132.0f, 0.0f, 0.0f)[ PartyOverlayHudBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(64.0f, 0.0f, 0.0f, 0.0f)[ PMarketWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ TradeFullWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.0f, 0.0f, 64.0f, 0.0f)[ LockerFullWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.0f, 30.0f, 0.0f, 0.0f)[ ClubFullWindowBox.ToSharedRef() ];
	if (!WarAndPetHelper.IsValid())
	{
		WarAndPetHelper = MakeShared<FRanWarAndPetHelper>();
	}
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		WarAndPetHelper->BuildWarScoreboardWindow(this, TitleFont, BodyFont, TinyFont)
	];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(62.0f, 240.0f, 0.0f, 0.0f)
	[
		WarAndPetHelper->BuildPetStatusWidget(this, BodyFont, TinyFont)
	];

	// 11. Step 10B: Incoming PvP Duel / Confront Accept/Decline Banner/Dialog
	SAssignNew(DuelDialogBox, SBox)
	.WidthOverride(310.0f)
	[
		MakeRanWindowFrame(TEXT("คำท้าประลอง (PvP Duel)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 8.0f)
			[
				SAssignNew(DuelDialogTextBlock, STextBlock)
				.Font(BodyFont)
				.AutoWrapText(true)
				.Text(FText::FromString(TEXT("ผู้เล่นท้าประลอง (Duel) กับคุณ")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 226, 175)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f, 8.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)
				[
					MakeRxBtn(TEXT("ยอมรับ (Duel)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnDuelAcceptClicked))
				]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(4, 0, 0, 0)
				[
					MakeRxBtn(TEXT("ปฏิเสธ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnDuelDeclineClicked))
				]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnDuelDeclineClicked))
	];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.0f, 155.0f, 0.0f, 0.0f)
	[
		DuelDialogBox.ToSharedRef()
	];

	// 12. Phase B (v4.4.0) M2B: PMarket Price/Qty Modal, PMarket Buy Confirm Modal, Club Authority & Alliance Ask Modals
	SAssignNew(PMarketPriceModalBox, SBox)
	.WidthOverride(330.0f)
	.Visibility(EVisibility::Collapsed)
	[
		MakeCard(TEXT("ตั้งราคาและจำนวนขาย (Private Market)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
			[
				SAssignNew(PMarketPriceModalTitleText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("ระบุราคาต่อชิ้นและจำนวนที่ต้องการวางขาย:")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 226, 140)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ราคา (Gold):"))).ColorAndOpacity(FSlateColor(FLinearColor::White)) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[ SAssignNew(PMarketModalPriceInputBox, SEditableTextBox).Font(BodyFont).Text(FText::FromString(TEXT("10000"))) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("จำนวน:"))).ColorAndOpacity(FSlateColor(FLinearColor::White)) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[ SAssignNew(PMarketModalQtyInputBox, SEditableTextBox).Font(BodyFont).Text(FText::FromString(TEXT("1"))) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)[ MakeRxBtn(TEXT("วางขาย"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketRegModalConfirmClicked)) ]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(4, 0, 0, 0)[ MakeRxBtn(TEXT("ยกเลิก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketRegModalCancelClicked)) ]
			],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketRegModalCancelClicked))
	];

	SAssignNew(PMarketBuyConfirmBox, SBox)
	.WidthOverride(330.0f)
	.Visibility(EVisibility::Collapsed)
	[
		MakeCard(TEXT("ยืนยันการซื้อสินค้า (Private Market)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
			[
				SAssignNew(PMarketBuyConfirmText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("ระบุจำนวนที่ต้องการซื้อ:")))
				.ColorAndOpacity(FSlateColor(RxSRGB(180, 240, 255)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("จำนวนซื้อ:"))).ColorAndOpacity(FSlateColor(FLinearColor::White)) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[ SAssignNew(PMarketBuyQtyInputBox, SEditableTextBox).Font(BodyFont).Text(FText::FromString(TEXT("1"))) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)[ MakeRxBtn(TEXT("ยืนยันซื้อ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketBuyModalConfirmClicked)) ]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(4, 0, 0, 0)[ MakeRxBtn(TEXT("ยกเลิก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketBuyModalCancelClicked)) ]
			],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketBuyModalCancelClicked))
	];

	SAssignNew(ClubAuthorityAskModalBox, SBox)
	.WidthOverride(340.0f)
	.Visibility(EVisibility::Collapsed)
	[
		MakeCard(TEXT("รับมอบตำแหน่งหัวหน้าคลับ"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
			[
				SAssignNew(ClubAuthorityAskText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("หัวหน้าคลับขอโอนตำแหน่งหัวหน้าคลับให้กับคุณ")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 224, 130)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)[ MakeRxBtn(TEXT("ยอมรับ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubAuthorityAnswerClicked, true)) ]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(4, 0, 0, 0)[ MakeRxBtn(TEXT("ปฏิเสธ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubAuthorityAnswerClicked, false)) ]
			],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubAuthorityAnswerClicked, false))
	];

	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ PMarketPriceModalBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ PMarketBuyConfirmBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ ClubAuthorityAskModalBox.ToSharedRef() ];
	if (bUseClubAlliance)
	{
		SAssignNew(ClubAllianceAskModalBox, SBox)
		.WidthOverride(340.0f)
		.Visibility(EVisibility::Collapsed)
		[
			MakeCard(TEXT("คำเชิญเข้าร่วมพันธมิตรคลับ"),
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
				[
					SAssignNew(ClubAllianceAskText, STextBlock)
					.Font(BodyFont)
					.Text(FText::FromString(TEXT("ได้รับคำเชิญเข้าร่วมพันธมิตรคลับ")))
					.ColorAndOpacity(FSlateColor(RxSRGB(145, 235, 255)))
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)[ MakeRxBtn(TEXT("ตอบรับ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubAllianceAnswerClicked, true)) ]
					+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(4, 0, 0, 0)[ MakeRxBtn(TEXT("ปฏิเสธ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubAllianceAnswerClicked, false)) ]
				],
				FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubAllianceAnswerClicked, false))
		];
		RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ ClubAllianceAskModalBox.ToSharedRef() ];
	}

	if (!PhaseGWindows.IsValid())
	{
		PhaseGWindows = MakeShared<FRanPhaseGWindows>();
	}
	PhaseGWindows->BuildWindows(this, RootOverlayRef);
}

void ARanPlayerController::RefreshPhaseRXVisibility()
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const bool bTyrannyActive = (Net && Net->GetTyrannyState().State != 0);
	if (TyrannyHudBox.IsValid()) TyrannyHudBox->SetVisibility((UIPhase == 2 && (bTyrannyActive || IsDevToolsEnabled())) ? EVisibility::Visible : EVisibility::Collapsed);
	if (PartyOverlayHudBox.IsValid()) PartyOverlayHudBox->SetVisibility((UIPhase == 2 && PartyMembers.Num() > 0) ? EVisibility::Visible : EVisibility::Collapsed);
	if (PMarketWindowBox.IsValid()) PMarketWindowBox->SetVisibility((UIPhase == 2 && bPMarketWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (TradeFullWindowBox.IsValid()) TradeFullWindowBox->SetVisibility((UIPhase == 2 && bTradeWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (LockerFullWindowBox.IsValid()) LockerFullWindowBox->SetVisibility((UIPhase == 2 && bStorageOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ClubFullWindowBox.IsValid()) ClubFullWindowBox->SetVisibility((UIPhase == 2 && (bClubFullWindowOpen || PendingClubInviteMasterID > 0)) ? EVisibility::Visible : EVisibility::Collapsed);
	if (DuelDialogBox.IsValid()) DuelDialogBox->SetVisibility((UIPhase == 2 && PendingConfrontRequesterID > 0) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ParityWindows.IsValid()) ParityWindows->RefreshVisibility(this);
	if (WarAndPetHelper.IsValid()) WarAndPetHelper->RefreshVisibility(this);
	if (PhaseGWindows.IsValid()) PhaseGWindows->RefreshVisibility(this);
}

void ARanPlayerController::TickPhaseRXSystems(float DeltaTime)
{
	if (UIPhase != 2) return;

	if (WarAndPetHelper.IsValid())
	{
		WarAndPetHelper->Tick(this, DeltaTime);
	}

	if (PhaseGWindows.IsValid())
	{
		PhaseGWindows->Tick(this, DeltaTime);
	}
	else if (bAutoBotEnabled)
	{
		AutoBotSkillTimer -= DeltaTime;
		if (AutoBotSkillTimer <= 0.0f)
		{
			AutoBotSkillTimer = 2.4f;
			if (SelectedTargetID <= 0) TargetNearestMob();
			if (SelectedTargetID > 0)
			{
				TriggerSkillSlot(0);
			}
			PickupNearestLoot();
		}
	}

	FRanPhaseGAudit::Tick(this, DeltaTime);

	if (ParityWindows.IsValid())
	{
		ParityWindows->Tick(this, DeltaTime);
	}

	// Optional verification switches (-RanTestArmor / -RanTestFace / -RanTestHair / -RanTestWeapon / -RanTestGrade / -RanTestCloseUp)
	static bool bTestHooksRan = false;
	static float TestHookDelay = 0.0f;
	if (!bTestHooksRan)
	{
		TestHookDelay += DeltaTime;
		if (TestHookDelay >= 3.5f)
		{
			bTestHooksRan = true;
			const bool bTestFemale = FParse::Param(FCommandLine::Get(), TEXT("RanTestFemale"));
			if (bTestFemale)
			{
				if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					RC->SetGenderFemale(true);
					RC->SetCostumePreset(0);
					RC->SetFaceStyle(0);
					RC->SetHairStyle(1);
				}
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("RanTestArmor")))
			{
				if (bTestFemale)
				{
					if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
					{
						// Equip newly baked Phase D Female SKM_FArmor_Cps_* pieces (archer_mob_body torso 112,244 + peccfn_e_w shoes 112,256)
						RC->SetBodyArmorVariant(1, 112, 244);
						RC->SetBodyArmorVariant(4, 112, 256);
						UE_LOG(LogTemp, Display, TEXT("[PhaseD][FemaleCostume] Equipped Female SKM_FArmor_Cps_* (112,244 / 112,256)"));
					}
				}
				else
				{
					OnTryArmorPresetClicked(3); // Equip modular 4-piece Dandy Jacket+Pants+Gloves+Boots
				}
			}
			FString CliHeadgear;
			if (FParse::Value(FCommandLine::Get(), TEXT("RanTestHeadgear="), CliHeadgear))
			{
				CliHeadgear = CliHeadgear.TrimStartAndEnd();
				if (!CliHeadgear.IsEmpty())
				{
					if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
					{
						RC->SetHeadGearMesh(CliHeadgear);
					}
				}
			}
			for (int32 SlotIdx = 1; SlotIdx <= 4; ++SlotIdx)
			{
				FString CliSlotAsset;
				const FString FlagName = FString::Printf(TEXT("RanTestBodySlot%d="), SlotIdx);
				if (FParse::Value(FCommandLine::Get(), *FlagName, CliSlotAsset))
				{
					CliSlotAsset = CliSlotAsset.TrimStartAndEnd();
					if (!CliSlotAsset.IsEmpty())
					{
						if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
						{
							RC->SetBodyArmorMeshByPath(SlotIdx, CliSlotAsset);
						}
					}
				}
			}
			FString CliWings;
			if (FParse::Value(FCommandLine::Get(), TEXT("RanTestWings="), CliWings))
			{
				CliWings = CliWings.TrimStartAndEnd();
				if (!CliWings.IsEmpty())
				{
					if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
					{
						RC->SetWingsFromPutOn(true, CliWings);
					}
				}
			}
			FString CliVehicle;
			if (FParse::Value(FCommandLine::Get(), TEXT("RanTestVehicle="), CliVehicle))
			{
				CliVehicle = CliVehicle.TrimStartAndEnd();
				if (!CliVehicle.IsEmpty())
				{
					if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
					{
						RC->SetVehicleStateFromServer(true, 1, CliVehicle);
					}
				}
			}
			int32 TestVal = 0;
			if (FParse::Value(FCommandLine::Get(), TEXT("RanTestFace="), TestVal))
			{
				if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					RC->SetFaceStyle(TestVal);
				}
			}
			if (FParse::Value(FCommandLine::Get(), TEXT("RanTestHair="), TestVal))
			{
				if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					RC->SetHairStyle(TestVal);
				}
			}
			if (FParse::Value(FCommandLine::Get(), TEXT("RanTestWeapon="), TestVal))
			{
				if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					RC->SetWeaponType(TestVal);
					RC->SetWeaponVisible(true);
				}
			}
			FString CliCustomWeapon;
			if (FParse::Value(FCommandLine::Get(), TEXT("RanTestCustomWeapon="), CliCustomWeapon))
			{
				CliCustomWeapon = CliCustomWeapon.TrimStartAndEnd();
				if (!CliCustomWeapon.IsEmpty())
				{
					if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
					{
						RC->SetCustomWeaponMesh(CliCustomWeapon, -1);
						RC->SetWeaponVisible(true);
					}
				}
			}
			if (FParse::Value(FCommandLine::Get(), TEXT("RanTestGrade="), TestVal))
			{
				if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					RC->SetWeaponVisible(true);
					RC->SetWeaponUpgradeAura(TestVal);
				}
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("RanTestCloseUp")))
			{
				if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					RC->SetCloseUpInspectCamera();
				}
			}
		}
	}

	// Optional Step 3 verification switch (-RanTestNpcTalk): wait until an NPC crow is spawned, then trigger Talk anim & NPC dialog
	static bool bTestNpcTalkRan = false;
	if (!bTestNpcTalkRan && UIPhase == 2 && TestHookDelay >= 3.5f && SpawnedCrows.Num() > 0 && FParse::Param(FCommandLine::Get(), TEXT("RanTestNpcTalk")))
	{
		int32 BestNpcID = 0;
		float BestScore = FLT_MAX;
		FString BestNpcName;
		FVector PlayerPos = GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
		for (const auto& Pair : SpawnedCrows)
		{
			if (Pair.Value.CrowType != 1 || Pair.Value.bIsDead) continue;
			AActor* NpcActor = Pair.Value.Actor.Get();
			if (!NpcActor) continue;
			const USkeletalMeshComponent* Skel = Pair.Value.SkelMesh.Get();
			const USkeletalMesh* SM = Skel ? Skel->GetSkeletalMeshAsset() : nullptr;
			const bool bIsRiggedNpc = SM && SM->GetName().StartsWith(TEXT("SKM_Npc_"));
			const float Dist = FVector::Dist2D(PlayerPos, NpcActor->GetActorLocation());
			const float Score = bIsRiggedNpc ? Dist : (Dist + 100000.0f);
			if (Score < BestScore)
			{
				BestScore = Score;
				BestNpcID = Pair.Key;
				BestNpcName = Pair.Value.DisplayName;
			}
		}
		if (BestNpcID > 0)
		{
			bTestNpcTalkRan = true;
			const FSyncedEntity* NpcEnt = SpawnedCrows.Find(BestNpcID);
			if (NpcEnt && NpcEnt->Actor.IsValid())
			{
				if (FParse::Param(FCommandLine::Get(), TEXT("RanTestCloseUp")))
				{
					if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
					{
						const FVector NpcPos = NpcEnt->Actor->GetActorLocation();
						const FVector OffsetDir = NpcEnt->Actor->GetActorForwardVector().GetSafeNormal2D();
						const FVector StandPos = NpcPos + (OffsetDir.IsNearlyZero() ? FVector(150.0f, 0.0f, 0.0f) : OffsetDir * 150.0f);
						RC->SetActorLocation(StandPos);
						RC->SetActorRotation(FRotator(0.0f, (NpcPos - StandPos).Rotation().Yaw, 0.0f));
						RC->SetCloseUpInspectCamera();
					}
				}
				SelectTarget(1, BestNpcID, BestNpcName, NpcEnt->Actor.Get(), NpcEnt->NowHP, NpcEnt->MaxHP);
				OpenNpcDialog(BestNpcName, BestNpcID);
				UE_LOG(LogTemp, Display, TEXT("[RanTestNpcTalk] Triggered Talk on NPC #%d (%s)"), BestNpcID, *BestNpcName);
			}
		}
	}

	// Optional Step 4 verification switch (-RanTestMapSweep / -RanTestMapSweepAll):
	// Sweeps representative (or all 74) maps from MapRegistry.tsv, verifies zero fallbacks, ground snap, and auto night lamps.
	if (UIPhase == 2 && TestHookDelay >= 2.5f && FParse::Param(FCommandLine::Get(), TEXT("RanTestMapSweep")))
	{
		struct FSweepStep
		{
			int32 MainID = 0;
			int32 SubID = 0;
			FString Stem;
		};
		static bool bSweepInitialized = false;
		static bool bSweepFinished = false;
		static bool bSweepStreetLampOk = false;
		static int32 SweepLightsRegistryCount = 0;
		static int32 SweepIndoorPoleViolations = 0;
		static int32 SweepIndoorGrassViolations = 0;
		static int32 SweepMissingLevelEff = 0;
		static int32 SweepMissingProps = 0;
		static int32 SweepCursor = 0;
		static int32 SweepFallbackCount = 0;
		static int32 SweepTotalLamps = 0;
		static float SweepTimer = 0.0f;
		static TArray<FSweepStep> SweepQueue;
		static TArray<FString> SweepReportLines;

		if (!bSweepInitialized)
		{
			bSweepInitialized = true;
			SweepQueue.Reset();
			SweepReportLines.Reset();
			SweepIndoorPoleViolations = 0;
			SweepIndoorGrassViolations = 0;
			SweepMissingLevelEff = 0;
			SweepMissingProps = 0;
			SweepCursor = 0;
			SweepFallbackCount = 0;
			SweepTotalLamps = 0;
			SweepTimer = 10.0f;

			UStaticMesh* StreetLampMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RanEffects/SM_RanStreetLamp.SM_RanStreetLamp"));
			bSweepStreetLampOk = (StreetLampMesh != nullptr);
			check(StreetLampMesh != nullptr);
			if (!bSweepStreetLampOk)
			{
				const FString Err = TEXT("[RanMapSweep] ASSERT FAIL: /Game/RanEffects/SM_RanStreetLamp.SM_RanStreetLamp failed to load!");
				UE_LOG(LogTemp, Error, TEXT("%s"), *Err);
				SweepReportLines.Add(Err);
			}

			SweepLightsRegistryCount = 0;
			if (UGameInstance* GI = GetGameInstance())
			{
				if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
				{
					SweepLightsRegistryCount = Net->GetMapLightRegistryCount();
				}
			}
			check(SweepLightsRegistryCount >= 74);
			if (SweepLightsRegistryCount < 74)
			{
				const FString Err = FString::Printf(TEXT("[RanMapSweep] ASSERT FAIL: MapLightsRegistry loaded %d/74 stems!"), SweepLightsRegistryCount);
				UE_LOG(LogTemp, Error, TEXT("%s"), *Err);
				SweepReportLines.Add(Err);
			}

			TSet<FString> AddedStems;
			auto AddStep = [&](int32 M, int32 S, const TCHAR* FallbackStem)
			{
				FString ActualStem = FallbackStem;
				if (UGameInstance* GI = GetGameInstance())
				{
					if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
					{
						const FString RegStem = Net->GetMapWldStem(M, S);
						if (!RegStem.IsEmpty()) ActualStem = RegStem;
					}
				}
				const FString Key = ActualStem.ToLower();
				if (!AddedStems.Contains(Key))
				{
					AddedStems.Add(Key);
					SweepQueue.Add({ M, S, ActualStem });
				}
			};

			// Representative campus, market (Lumen water/glass), field, prison, dungeon/lab/island, tower, and war maps
			AddStep(2,   0, TEXT("w_school_01"));
			AddStep(5,   0, TEXT("w_school_02"));
			AddStep(8,   0, TEXT("w_school_03"));
			AddStep(10,  0, TEXT("w_school_04"));
			AddStep(22,  0, TEXT("mrm_tradezone_new"));
			AddStep(3,   0, TEXT("w_city_01"));
			AddStep(6,   0, TEXT("w_city_02"));
			AddStep(9,   0, TEXT("w_city_03"));
			AddStep(27,  0, TEXT("ep2_prison"));
			AddStep(33,  0, TEXT("prison_undercave_bossroom"));
			AddStep(53,  0, TEXT("2010_island"));
			AddStep(70,  0, TEXT("sps_ground"));
			AddStep(250, 0, TEXT("iaboratiory"));
			AddStep(37,  0, TEXT("ep3_boss_3lev"));
			AddStep(1,   0, TEXT("monaf_sg"));
			AddStep(211, 0, TEXT("clubwar_inzone"));

			if (FParse::Param(FCommandLine::Get(), TEXT("RanTestMapSweepAll")))
			{
				if (UGameInstance* GI = GetGameInstance())
				{
					if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
					{
						TArray<uint32> Keys;
						Net->GetMapRegistry().GetKeys(Keys);
						Keys.Sort();
						for (uint32 K : Keys)
						{
							const FRanMapRegistryEntry& Entry = Net->GetMapRegistry()[K];
							const FString Key = Entry.WldStem.ToLower();
							if (!Key.IsEmpty() && !AddedStems.Contains(Key))
							{
								AddedStems.Add(Key);
								SweepQueue.Add({ Entry.MainID, Entry.SubID, Entry.WldStem });
							}
						}
					}
				}
			}
		}

		if (!bSweepFinished && SweepQueue.Num() > 0)
		{
			const bool bAllMode = FParse::Param(FCommandLine::Get(), TEXT("RanTestMapSweepAll"));
			const float StepInterval = bAllMode ? 0.25f : 1.10f;
			SweepTimer += DeltaTime;
			if (SweepTimer >= StepInterval)
			{
				SweepTimer = 0.0f;
				if (SweepCursor < SweepQueue.Num())
				{
					const FSweepStep& Step = SweepQueue[SweepCursor];
					CurrentMapMain = Step.MainID;
					CurrentMapSub = Step.SubID;
					SwitchMapVisualGeometryByStem(Step.Stem, Step.MainID, Step.SubID);
					FRanLevelEffectManager::SpawnEffectsForActiveMap(this, Step.Stem, ActiveGraphicsQuality);
					FRanMapPropManager::SpawnPropsForActiveMap(this, Step.Stem, ActiveGraphicsQuality);
					int32 StepEffMissingTex = 0, StepEffMissingMat = 0;
					FRanLevelEffectManager::GetLastAuditDetail(StepEffMissingTex, StepEffMissingMat);
					int32 StepPropMeshes = 0, StepPropInst = 0, StepPropMissing = 0;
					FRanMapPropManager::GetLastAuditStats(StepPropMeshes, StepPropInst, StepPropMissing);
					SweepMissingLevelEff += (StepEffMissingTex + StepEffMissingMat);
					SweepMissingProps += StepPropMissing;
					TeleportPlayerToSafeGroundOnCurrentMap(Step.MainID, Step.Stem);
					RebuildActiveMapFoliage();

					const bool bLoadedOk = !bLastMapLoadUsedFallback && ActiveStreamedMapKey.Equals(Step.Stem, ESearchCase::IgnoreCase);
					if (!bLoadedOk) SweepFallbackCount++;

					const FBox Bounds = FRanMapVisualsHelper::ComputeActiveMapBounds(this);
					const double PawnZ = GetPawn() ? GetPawn()->GetActorLocation().Z : 0.0;
					const int32 LampCount = NightLampActors.Num();
					const int32 GrassCount = FRanFoliageScatterManager::GetActiveGrassInstanceCount(GetWorld());
					bool bIndoorMap = bLastNightMapIndoor;
					if (!bNightMode)
					{
						if (UGameInstance* GI = GetGameInstance())
						{
							if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
							{
								Net->IsMapIndoor(Step.Stem, bIndoorMap);
							}
						}
					}
					const int32 FixtureLights = LastNightFixtureCount;
					const int32 SupplementalPoles = LastNightPoleCount;
					if (bIndoorMap && SupplementalPoles != 0)
					{
						SweepIndoorPoleViolations++;
						UE_LOG(LogTemp, Error, TEXT("[RanMapSweep] ASSERT FAIL: Indoor map '%s' has SupplementalPoles=%d (expected 0)"),
							*Step.Stem, SupplementalPoles);
					}
					if (bIndoorMap && GrassCount != 0)
					{
						SweepIndoorGrassViolations++;
						UE_LOG(LogTemp, Error, TEXT("[RanMapSweep] ASSERT FAIL: Indoor map '%s' has GrassInstances=%d (expected 0)"),
							*Step.Stem, GrassCount);
					}
					SweepTotalLamps += LampCount;

					const FString Line = FString::Printf(
						TEXT("[RanMapSweep] [%d/%d] Map=(%d,%d) stem='%s' Loaded=%s Bounds=%s GroundZ=%.1f Type=%s FixtureLights=%d SupplementalPoles=%d Lamps=%d Grass=%d EffMissing=%d PropInst=%d PropMissing=%d"),
						SweepCursor + 1, SweepQueue.Num(), Step.MainID, Step.SubID, *Step.Stem,
						bLoadedOk ? TEXT("OK") : TEXT("FALLBACK"),
						Bounds.IsValid ? TEXT("OK") : TEXT("INVALID"),
						PawnZ,
						bIndoorMap ? TEXT("Indoor") : TEXT("Outdoor"),
						FixtureLights, SupplementalPoles, LampCount, GrassCount,
						StepEffMissingTex + StepEffMissingMat, StepPropInst, StepPropMissing);
					SweepReportLines.Add(Line);
					UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
					AppendChatLine(Line, 6);
					CurrentStatus = Line;
					RefreshVitalsHUD();
					ShowSoftBanner(2, FString::Printf(TEXT("MapSweep %d/%d"), SweepCursor + 1, SweepQueue.Num()),
						FString::Printf(TEXT("%s (%s) %s Fix=%d Pole=%d"), *Step.Stem, bLoadedOk ? TEXT("OK") : TEXT("FALLBACK"),
							bIndoorMap ? TEXT("Indoor") : TEXT("Outdoor"), FixtureLights, SupplementalPoles), 1.4f);

					SweepCursor++;
					FFileHelper::SaveStringArrayToFile(SweepReportLines, *(FPaths::ProjectSavedDir() / TEXT("Logs/RanMapSweep.txt")));
				}
				else
				{
					bSweepFinished = true;
					const FString SummaryLine = FString::Printf(
						TEXT("[RanMapSweep] COMPLETE MapsTested=%d Total=%d LoadedOK=%d FallbackCount=%d NightMode=%d LightingMood=%d StreetLampAsset=%s MapLightsRegistry=%d/74 IndoorPoleViolations=%d IndoorGrassViolations=%d MissingLevelEff=%d MissingProps=%d TotalLamps=%d"),
						SweepQueue.Num(), SweepQueue.Num(), SweepQueue.Num() - SweepFallbackCount, SweepFallbackCount, bNightMode ? 1 : 0, LightingMood,
						bSweepStreetLampOk ? TEXT("OK") : TEXT("MISSING"),
						SweepLightsRegistryCount,
						SweepIndoorPoleViolations,
						SweepIndoorGrassViolations,
						SweepMissingLevelEff,
						SweepMissingProps,
						SweepTotalLamps);
					SweepReportLines.Add(SummaryLine);
					if (!bSweepStreetLampOk || SweepLightsRegistryCount < 74 || SweepFallbackCount > 0 || SweepIndoorPoleViolations > 0 || SweepIndoorGrassViolations > 0 || SweepMissingLevelEff > 0 || SweepMissingProps > 0)
					{
						UE_LOG(LogTemp, Error, TEXT("%s"), *SummaryLine);
					}
					else
					{
						UE_LOG(LogTemp, Display, TEXT("%s"), *SummaryLine);
					}
					AppendChatLine(SummaryLine, 6);
					CurrentStatus = SummaryLine;
					RefreshVitalsHUD();
					ShowSoftBanner(0, TEXT("MapSweep Complete"), SummaryLine, 6.0f);
					FFileHelper::SaveStringArrayToFile(SweepReportLines, *(FPaths::ProjectSavedDir() / TEXT("Logs/RanMapSweep.txt")));
				}
			}
		}
	}

	// Optional Step 5 verification switch (-RanTestVfx): cycle all 10 NS_Ran_* Niagara systems, sample CRIT pop-up, UserParam override, BGM/SFX & Footstep audit
	static bool bTestVfxRan = false;
	if (!bTestVfxRan && UIPhase == 2 && TestHookDelay >= 3.0f && FParse::Param(FCommandLine::Get(), TEXT("RanTestVfx")))
	{
		bTestVfxRan = true;
		FRanVfxAudioManager::PreloadAllAssets(this);
		const int32 NiagaraLoaded = FRanVfxAudioManager::GetLoadedNiagaraCount(this);
		const int32 SfxLoaded = FRanVfxAudioManager::GetLoadedSfxCount(this);

		const FVector Origin = GetPawn() ? GetPawn()->GetActorLocation() : FVector(0.0, 0.0, 2550.0);
		const FVector TargetLoc = SelectedTargetActor.IsValid()
			? SelectedTargetActor->GetActorLocation()
			: (Origin + (GetPawn() ? GetPawn()->GetActorForwardVector() * 220.0 : FVector(220.0, 0.0, 0.0)));

		bool bUserParamOverrideOK = true;
		static const FLinearColor TestTints[10] = {
			FLinearColor(1.0f, 0.34f, 0.06f),
			FLinearColor(0.32f, 0.86f, 1.0f),
			FLinearColor(0.55f, 0.72f, 1.0f),
			FLinearColor(0.28f, 0.95f, 0.34f),
			FLinearColor(1.0f, 0.86f, 0.32f),
			FLinearColor(0.25f, 1.0f, 0.55f),
			FLinearColor(0.10f, 0.88f, 1.0f),
			FLinearColor(0.45f, 0.92f, 1.0f),
			FLinearColor(1.0f, 0.84f, 0.20f),
			FLinearColor(1.0f, 0.32f, 0.08f)
		};
		for (int32 i = 0; i < static_cast<int32>(ERanVfxArchetype::Count); ++i)
		{
			const float AngleRad = (2.0f * PI * static_cast<float>(i)) / 10.0f;
			const FVector RingPos = Origin + FVector(FMath::Cos(AngleRad) * 180.0f, FMath::Sin(AngleRad) * 180.0f, 60.0f);
			const FRotator Rot = (RingPos - Origin).Rotation();
			const float TestScale = (i == 9) ? 1.75f : 1.15f;
			UNiagaraComponent* Comp = FRanVfxAudioManager::SpawnSkillNiagara(this, static_cast<ERanVfxArchetype>(i), RingPos, Rot, TestTints[i], TestScale);
			if (Comp)
			{
				const FLinearColor ReadColor = Comp->GetOverrideParameters().GetParameterValue<FLinearColor>(FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.TintColor")));
				const float ReadScale = Comp->GetOverrideParameters().GetParameterValue<float>(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.VfxScale")));
				if (!ReadColor.Equals(TestTints[i], 0.02f) || !FMath::IsNearlyEqual(ReadScale, TestScale, 0.02f))
				{
					bUserParamOverrideOK = false;
				}
			}
			else
			{
				bUserParamOverrideOK = false;
			}
		}

		FRanVfxAudioManager::SpawnHitSpark(this, TargetLoc, true);
		SpawnFloatingText(TargetLoc, TEXT("CRIT! -9999"), FColor(255, 215, 0), 62.0f, 1.45f, 165.0f);

		const FString BgmStem = FRanVfxAudioManager::PlayMapBgm(this, CurrentMapMain, CurrentMapSub);
		PlayFootstepSfx(Origin);
		const bool bFootstepLoaded = (FRanVfxAudioManager::ResolveSoundWave(this, TEXT("SFX_Ran_Footstep_01")) != nullptr);

		int32 AudioRegCount = 0;
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				AudioRegCount = Net->GetAudioRegistryCount();
			}
		}

		const FString VfxLine = FString::Printf(
			TEXT("[Step5VfxAudit] NiagaraLoaded=%d/10 UserParamOverrideOK=%d CritPopup=CRIT!"),
			NiagaraLoaded, bUserParamOverrideOK ? 1 : 0);
		const FString AudioLine = FString::Printf(
			TEXT("[Step5AudioAudit] BgmStem=%s AudioRegistryCount=%d SfxLoaded=%d FootstepTriggered=%d"),
			*BgmStem, AudioRegCount, SfxLoaded, bFootstepLoaded ? 1 : 0);
		UE_LOG(LogTemp, Display, TEXT("%s"), *VfxLine);
		UE_LOG(LogTemp, Display, TEXT("%s"), *AudioLine);
		AppendChatLine(VfxLine, 6);
		AppendChatLine(AudioLine, 6);
		FFileHelper::SaveStringArrayToFile({ VfxLine, AudioLine }, *(FPaths::ProjectSavedDir() / TEXT("Logs/RanStep5Audit.txt")));
	}

	// Step 7: Duplicate L, V, T, U, B hotkeys removed (handled cleanly once in RanGameMode.cpp PlayerTick)
}

void ARanPlayerController::OpenNpcDialog(const FString& NpcName, int32 NpcGlobID)
{
	ActiveNpcDialogName = NpcName;
	const int32 TargetNpcID = (NpcGlobID > 0) ? NpcGlobID : (SelectedTargetCrowType == 1 ? SelectedTargetID : 0);
	int32 NpcMainID = -1;
	int32 NpcSubID = -1;
	if (const FSyncedEntity* CrowEnt = SpawnedCrows.Find(TargetNpcID))
	{
		NpcMainID = CrowEnt->NativeMainID;
		NpcSubID = CrowEnt->NativeSubID;
	}
	if (ParityWindows.IsValid())
	{
		ParityWindows->OpenDialogueForNpc(this, NpcName, TargetNpcID, NpcMainID, NpcSubID);
	}
	else
	{
		bNpcDialogOpen = true;
		RefreshUIState();
	}
	if (NpcAnimHelper.IsValid() && TargetNpcID > 0)
	{
		NpcAnimHelper->PlayNpcTalkAnimation(this, TargetNpcID);
	}
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.60f);
}

void ARanPlayerController::ToggleQuestWindow()
{
	bQuestWindowOpen = !bQuestWindowOpen;
	if (bQuestWindowOpen && ParityWindows.IsValid())
	{
		ParityWindows->RefreshQuestWindow(this);
	}
	PlayRanSfx(bQuestWindowOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	RefreshUIState();
}

void ARanPlayerController::ToggleUpgradeWindow()
{
	bUpgradeWindowOpen = !bUpgradeWindowOpen;
	if (bUpgradeWindowOpen && ParityWindows.IsValid())
	{
		ParityWindows->RefreshUpgradeWindow(this);
	}
	PlayRanSfx(bUpgradeWindowOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	RefreshUIState();
}

void ARanPlayerController::ToggleItemMallWindow()
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const bool bConnectedLive = (Net && Net->IsConnected());
	bItemMallOpen = !bItemMallOpen;
	if (bConnectedLive && !IsDevToolsEnabled() && PhaseGWindows.IsValid())
	{
		PhaseGWindows->OpenWindowByKey(this, TEXT("gameitemshop"), bItemMallOpen);
		RefreshUIState();
		return;
	}
	PlayRanSfx(bItemMallOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	RefreshUIState();
}

void ARanPlayerController::ToggleItemBankWindow()
{
	bItemBankOpen = !bItemBankOpen;
	if (bItemBankOpen)
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendGetChargedItemFromDB();
		}
		if (ParityWindows.IsValid())
		{
			ParityWindows->RefreshItemBankWindow(this);
		}
	}
	PlayRanSfx(bItemBankOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	RefreshUIState();
}

void ARanPlayerController::TriggerClassCombatVfx(int32 ClassIdx, const FVector& TargetPos, const FVector& CasterPos)
{
	const FVector EffectiveCasterPos = CasterPos.IsNearlyZero()
		? (GetPawn() ? GetPawn()->GetActorLocation() : TargetPos)
		: CasterPos;
	FRanVfxAudioManager::TriggerClassCombatVfx(this, ClassIdx, EffectiveCasterPos, TargetPos);
}

FReply ARanPlayerController::OnNpcDialogAction(int32 ActionIdx)
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.60f);
	if (ActionIdx == 0)
	{
		bNpcDialogOpen = false;
		if (NpcAnimHelper.IsValid()) NpcAnimHelper->RestoreNpcIdleAnimation(this);
		RefreshUIState();
		return FReply::Handled();
	}
	if (ActionIdx == 10) { bUpgradeWindowOpen = false; RefreshUIState(); return FReply::Handled(); }
	bNpcDialogOpen = false;
	if (NpcAnimHelper.IsValid()) NpcAnimHelper->RestoreNpcIdleAnimation(this);
	if (ActionIdx == 1) ToggleShopWindow();
	else if (ActionIdx == 2) ToggleQuestWindow();
	else if (ActionIdx == 3) ToggleStorageWindow();
	else if (ActionIdx == 4)
	{
		CurrentMapMain = 22; CurrentMapSub = 0;
		SwitchMapVisualGeometryByStem(TEXT("mrm_tradezone_new"), 22, 0);
		PlayMapBgm(22, 0);
		PlayRanSfx(TEXT("SFX_Ran_Warp"), 0.75f);
		ShowSoftBanner(0, TEXT("รถบัสวาร์ปถึงตลาดปลอดภาษีแล้ว"), TEXT("Market Place (22,0)"), 3.0f);
	}
	else if (ActionIdx == 5) ToggleUpgradeWindow();
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnQuestActionClicked(int32 QuestIdx)
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.60f);
	if (QuestIdx == 0) { bQuestWindowOpen = false; RefreshUIState(); return FReply::Handled(); }
	if (QuestIdx == 1)
	{
		ActiveQuestProgress = FMath::Min(10, ActiveQuestProgress + 1);
		if (QuestBodyText.IsValid())
		{
			QuestBodyText->SetText(FText::FromString(FString::Printf(
				TEXT("[กำลังทำ] เควสต์ฝึกหัดสถาบัน Sacred Gate\n• กำจัดอันธพาลในลานโรงเรียน: %d / 10\n• รางวัล: +5,000 EXP | +10,000 Gold\n\n[สถานะ] %s"),
				ActiveQuestProgress, ActiveQuestProgress >= 10 ? TEXT("สำเร็จ! รับรางวัลเรียบร้อยแล้ว") : TEXT("กำลังดำเนินการ"))));
		}
		if (ActiveQuestProgress >= 10)
		{
			if (UGameInstance* GI = GetGameInstance())
			{
				if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
				{
					Net->SendQuestAction(1, true);
				}
			}
			PlayRanSfx(TEXT("SFX_Ran_LevelUp"), 0.75f);
			ShowSoftBanner(0, TEXT("ภารกิจสำเร็จ!"), TEXT("สำเร็จภารกิจเรียบร้อยแล้ว"), 3.5f);
		}
	}
	else if (QuestIdx == 2)
	{
		bQuestWindowOpen = false;
		ShowSoftBanner(0, TEXT("นำทางไปยังจุดทำเควสต์"), TEXT("มุ่งหน้าสู่ลานฝึก Sacred Gate"), 2.8f);
		RefreshUIState();
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnUpgradeAttemptClicked()
{
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				Net->SendGrindingRequest(0, 0);
			}
		}
		const int32 NextGrade = FMath::Min(15, RanChar->GetWeaponUpgradeGrade() + 1);
		RanChar->SetWeaponUpgradeAura(NextGrade);
		PlayRanSfx(TEXT("SFX_Ran_LevelUp"), 0.75f);
		SpawnSkillVfxRing(RanChar->GetActorLocation(), FLinearColor(1.0f, 0.85f, 0.15f), 4.2f, 0.70f);
		if (UpgradeStatusText.IsValid())
		{
			UpgradeStatusText->SetText(FText::FromString(FString::Printf(
				TEXT("ตีบวกสำเร็จ! อาวุธปัจจุบัน: +%d\nออร่าตีบวก: %s\nกดตีบวกต่อได้ถึง +15"),
				NextGrade,
				NextGrade >= 15 ? TEXT("Solar (+15)") : (NextGrade >= 11 ? TEXT("Crimson-Violet (+11)") : (NextGrade >= 9 ? TEXT("Gold (+9)") : (NextGrade >= 7 ? TEXT("Cyan (+7)") : TEXT("ปกติ")))))));
		}
		AppendChatLine(FString::Printf(TEXT("[Grind] ตีบวกอาวุธสำเร็จ! เลื่อนระดับเป็น +%d"), NextGrade), 6);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnItemMallSelectClicked(int32 ProductIdx)
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.60f);
	if (ProductIdx == 0) { bItemMallOpen = false; RefreshUIState(); return FReply::Handled(); }
	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn());
	if (!RanChar) return FReply::Handled();

	if (ProductIdx == 1)
	{
		RanChar->ToggleVehicle(0);
		AppendChatLine(TEXT("[Item Mall] เรียก Astral Bike 3D สำเร็จ!"), 6);
	}
	else if (ProductIdx == 2)
	{
		RanChar->ToggleVehicle(1);
		AppendChatLine(TEXT("[Item Mall] เรียก Hoverboard 3D สำเร็จ!"), 6);
	}
	else if (ProductIdx == 3)
	{
		RanChar->ToggleWings();
		AppendChatLine(RanChar->IsWingsEquipped() ? TEXT("[Item Mall] สวมใส่ปีกฟีนิกซ์ 3D แล้ว") : TEXT("[Item Mall] ถอดปีกออกแล้ว"), 6);
	}
	else if (ProductIdx == 4)
	{
		if (WarAndPetHelper.IsValid())
		{
			WarAndPetHelper->TogglePet(this);
		}
		else
		{
			RanChar->TogglePet();
		}
		AppendChatLine(RanChar->IsPetActive() ? TEXT("[Pet] เรียกสัตว์เลี้ยง 3D (เปิดเก็บของอัตโนมัติ)") : TEXT("[Pet] เก็บสัตว์เลี้ยงแล้ว"), 6);
	}
	else if (ProductIdx == 5)
	{
		PlayRanSfx(TEXT("SFX_Ran_Loot"), 0.70f);
		AppendChatLine(TEXT("[Item Bank] ได้รับลิงก์ไอเท็ม: <+11 Astral Railgun [Epic]> (คลิกดูสเตตัสได้ในกระเป๋า)"), 0);
		ShowSoftBanner(0, TEXT("รับของขวัญจาก Item Bank สำเร็จ"), TEXT("+11 Astral Railgun [Epic]"), 3.2f);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnTyrannyJoinClicked()
{
	PlayRanSfx(TEXT("SFX_Ran_Warp"), 0.75f);
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendTyrannyRegister(SelectedCharId, LocalCharProfile.Level);
		}
	}
	ShowSoftBanner(3, TEXT("สงคราม Tyranny War!"), TEXT("ส่งคำขอลงทะเบียนเข้าร่วมสงคราม Tyranny War ไปยังเซิร์ฟเวอร์แล้ว"), 3.5f);
	AppendChatLine(TEXT("[Tyranny] ส่งคำขอลงทะเบียนสงคราม Tyranny War แล้ว"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleAutoBotClicked()
{
	bAutoBotEnabled = !bAutoBotEnabled;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.65f);
	ShowSoftBanner(0, bAutoBotEnabled ? TEXT("เปิดระบบบอทช่วยเล่น [BOT ON]") : TEXT("ปิดระบบบอทช่วยเล่น"),
		bAutoBotEnabled ? TEXT("โจมตีอัตโนมัติ + ใช้สกิล + เก็บไอเท็มอัตโนมัติ") : TEXT("กลับสู่การควบคุมด้วยตนเอง"), 2.8f);
	return FReply::Handled();
}

FReply ARanPlayerController::OnMarketSearchClicked()
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	const FString Query = MarketSearchBox.IsValid() ? MarketSearchBox->GetText().ToString().TrimStartAndEnd() : FString();
	if (MarketSearchResultText.IsValid())
	{
		if (Query.IsEmpty())
		{
			MarketSearchResultText->SetText(FText::FromString(TEXT("พบ 3 ร้านค้าแนะนำ: Astral Bike (+10) | Phoenix Wings | หินตีบวก Fine")));
		}
		else
		{
			MarketSearchResultText->SetText(FText::FromString(FString::Printf(
				TEXT("ผลค้นหา '%s': พบในตลาดปลอดภาษี ช่อง #17 และ #42 (คลิกวาร์ปไปตลาดเพื่อซื้อ)"), *Query)));
		}
	}
	return FReply::Handled();
}

// ============================================================================
// Step 1, 2, 3 & 4 Runtime Handlers & Interactive Economy/Social/VFX Systems
// ============================================================================

void ARanPlayerController::HandleCrowAttacked(int32 CrowGlobID, int32 TargetCrowType, int32 TargetID, int32 AttackType)
{
	FSyncedEntity* Crow = SpawnedCrows.Find(CrowGlobID);
	if (!Crow || Crow->bIsDead) return;

	if (AActor* CrowActor = Crow->Actor.Get())
	{
		FVector TargetLoc = FVector::ZeroVector;
		bool bHasTarget = false;
		if (TargetCrowType == 0 && TargetID == CurrentGaeaID && GetPawn())
		{
			TargetLoc = GetPawn()->GetActorLocation();
			bHasTarget = true;
		}
		else if (TargetCrowType == 0)
		{
			if (FSyncedEntity* PC = SpawnedPlayers.Find(TargetID))
			{
				if (AActor* PA = PC->Actor.Get()) { TargetLoc = PA->GetActorLocation(); bHasTarget = true; }
			}
		}
		if (bHasTarget)
		{
			const FVector Dir = TargetLoc - CrowActor->GetActorLocation();
			if (Dir.Size2D() > 5.0f)
			{
				CrowActor->SetActorRotation(FRotator(0.0f, Dir.Rotation().Yaw, 0.0f));
			}
		}
		PlayRanSfxAtLocation(Crow->bIsBoss ? TEXT("SFX_Ran_Boss_Hit") : TEXT("SFX_Ran_Mob_Hit"), CrowActor->GetActorLocation(), Crow->bIsBoss ? 0.82f : 0.68f);
	}

	if (USkeletalMeshComponent* Skel = Crow->SkelMesh.Get())
	{
		const TCHAR* Clip = (AttackType >= 1) ? TEXT("Skill") : TEXT("Attack");
		const float CrowScale = Crow->bIsBoss ? 1.28f : 1.0f;
		if (FRanNpcAnimHelper::PlayEntityClip(Skel, Clip, false, 1.15f, CrowScale))
		{
			Crow->ActionAnimTimer = 0.85f;
			Crow->bIsWalking = false;
		}
	}
}

void ARanPlayerController::HandleLobbyCharInfoReceived(const FRanLobbyCharInfo& LobbyChar)
{
	LobbyCharCache.Add(LobbyChar.CharID, LobbyChar);
	if (UIPhase == 1 && AvailableCharacterIds.Num() > 0)
	{
		HandleCharacterIdsReceived(AvailableCharacterIds);
	}
}

void ARanPlayerController::ApplyCharSelectPreview(int32 CharId)
{
	const FRanLobbyCharInfo* Info = LobbyCharCache.Find(CharId);
	if (SelectedCharSummaryText.IsValid())
	{
		if (Info && !Info->CharName.IsEmpty())
		{
			FString ClassLabel = TEXT("Swordsman");
			if (Info->ClassFlags & (0x0001 | 0x0040)) ClassLabel = TEXT("Brawler (หมัด)");
			else if (Info->ClassFlags & (0x0002 | 0x0080)) ClassLabel = TEXT("Swordsman (ดาบ)");
			else if (Info->ClassFlags & (0x0004 | 0x0100)) ClassLabel = TEXT("Archer (ธนู)");
			else if (Info->ClassFlags & (0x0008 | 0x0200)) ClassLabel = TEXT("Shaman (เวทย์)");
			else if (Info->ClassFlags & (0x0010 | 0x0020)) ClassLabel = TEXT("Extreme (เอ็กซ์ตรีม)");
			else if (Info->ClassFlags & (0x0400 | 0x0800)) ClassLabel = TEXT("Gunner (ปืน)");
			else if (Info->ClassFlags & (0x1000 | 0x2000)) ClassLabel = TEXT("Assassin (แอสซาซิน)");
			else if (Info->ClassFlags & (0x4000 | 0x8000)) ClassLabel = TEXT("Tricker (ทริกเกอร์)");
			const TCHAR* SchoolLabel = (Info->School == 1) ? TEXT("MysticPeak") : ((Info->School == 2) ? TEXT("Phoenix") : TEXT("SacredGate"));
			const FString HpOrStatLine = (Info->HPNow > 0)
				? FString::Printf(TEXT("HP: %d / %d"), Info->HPNow, FMath::Max(Info->HPNow, Info->HPMax))
				: FString::Printf(TEXT("Lv.%d  |  MaxHP: %d"), FMath::Max(1, Info->Level), FMath::Max(100, Info->HPMax));
			SelectedCharSummaryText->SetText(FText::FromString(FString::Printf(
				TEXT("%s (Lv.%d)\nอาชีพ: %s | สถาบัน %s\n%s\n(คลิก 'เริ่ม' เพื่อเข้าสู่โลก RAN)"),
				*Info->CharName, Info->Level, *ClassLabel, SchoolLabel, *HpOrStatLine)));
		}
		else
		{
			SelectedCharSummaryText->SetText(FText::FromString(FString::Printf(
				TEXT("ตัวละคร ID #%d\nสถาบัน SacredGate\n(คลิก 'เริ่ม' หรือคลิกซ้ำเพื่อเข้าเกม)"), CharId)));
		}
	}

	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		const bool bIsFemale = Info && ((Info->ClassFlags & (0x0004 | 0x0008 | 0x0020 | 0x0040 | 0x0080 | 0x0800 | 0x2000 | 0x8000)) != 0);

		// Helper: read effective slot from LobbyCharInfo (disguise already resolved into PutOnMainIDs/SubIDs by SCHARINFO_LOBBY parser)
		auto GetEffectiveLobbySlot = [Info](int32 SlotIdx, int32& OutM, int32& OutS) -> bool
		{
			OutM = -1; OutS = -1;
			if (!Info) return false;
			if (Info->PutOnMainIDs.IsValidIndex(SlotIdx) && Info->PutOnSubIDs.IsValidIndex(SlotIdx)
				&& Info->PutOnMainIDs[SlotIdx] >= 0 && Info->PutOnSubIDs[SlotIdx] >= 0)
			{
				OutM = Info->PutOnMainIDs[SlotIdx];
				OutS = Info->PutOnSubIDs[SlotIdx];
				return true;
			}
			return false;
		};

		int32 ClassIdx = 1;
		FString WeaponCps, WeaponGear;
		bool bHasLobbyWeapon = false;
		int32 RWeaponM = -1, RWeaponS = -1;
		int32 LWeaponM = -1, LWeaponS = -1;
		for (int32 WSlot : { 5, 11 })
		{
			int32 WM = -1, WS = -1;
			if (GetEffectiveLobbySlot(WSlot, WM, WS))
			{
				bHasLobbyWeapon = true;
				RWeaponM = WM; RWeaponS = WS;
				if (Net)
				{
					WeaponCps = Net->GetItemCpsFileNameForGender(WM, WS, bIsFemale);
					WeaponGear = Net->GetItemCpsAssetForGender(WM, WS, bIsFemale);
				}
				break;
			}
		}
		for (int32 WSlot : { 6, 12 })
		{
			int32 WM = -1, WS = -1;
			if (GetEffectiveLobbySlot(WSlot, WM, WS))
			{
				bHasLobbyWeapon = true;
				LWeaponM = WM; LWeaponS = WS;
				if (Net && WeaponCps.IsEmpty())
				{
					WeaponCps = Net->GetItemCpsFileNameForGender(WM, WS, bIsFemale);
					WeaponGear = Net->GetItemCpsAssetForGender(WM, WS, bIsFemale);
				}
				break;
			}
		}
		if (Info)
		{
			ClassIdx = FRanCharacterAppearance::DetectWeaponArchetype(Info->ClassFlags, WeaponCps, WeaponGear);
		}

		// v4.9.1 + v4.9.2: ALWAYS clear all previous character slots & compute exact Juver2010 CHECK_ANISUB weapon stance!
		RanChar->SetGenderFemale(bIsFemale);
		RanChar->ClearAllEquipmentSlots();
		RanChar->SetFaceStyle(Info ? Info->FaceIdx : 0);
		RanChar->SetHairStyle(Info ? Info->HairIdx : 0, Info ? Info->HairColor : 0);
		const int32 LobbyAniSub = (Net && RWeaponM >= 0)
			? Net->ComputeWeaponAniSubType(RWeaponM, RWeaponS, LWeaponM, LWeaponS)
			: 0;
		if (Info)
		{
			UE_LOG(LogTemp, Display, TEXT("[CharSelectPreview] Name=%s Female=%d ClassFlags=0x%X R=(%d,%d) L=(%d,%d) AniSub=%d"),
				*Info->CharName, bIsFemale ? 1 : 0, Info->ClassFlags, RWeaponM, RWeaponS, LWeaponM, LWeaponS, LobbyAniSub);
		}
		RanChar->SetWeaponType(ClassIdx);
		RanChar->SetWeaponAniSubType(LobbyAniSub);
		RanChar->SetWeaponVisible(bHasLobbyWeapon);

		bool bAppliedAnyArmor = false;
		if (Info && Info->PutOnMainIDs.Num() >= 13 && Info->PutOnSubIDs.Num() >= 13)
		{
			int32 HeadM = -1, HeadS = -1;
			if (GetEffectiveLobbySlot(0, HeadM, HeadS) && Net)
			{
				const FString HeadGear = Net->GetItemCpsAssetForGender(HeadM, HeadS, bIsFemale);
				const FString HeadCps = Net->GetItemCpsFileNameForGender(HeadM, HeadS, bIsFemale);
				RanChar->SetHeadGearMesh(!HeadGear.IsEmpty() ? HeadGear : HeadCps);
			}
			for (int32 Slot : { 1, 2, 3, 4 })
			{
				int32 AM = -1, AS = -1;
				if (GetEffectiveLobbySlot(Slot, AM, AS))
				{
					RanChar->SetBodyArmorVariant(Slot, AM, AS);
					bAppliedAnyArmor = true;
				}
			}
			bool bEquippedLeftDual = false;
			if (RWeaponM >= 0 && Net)
			{
				const FString WAsset = Net->GetItemCpsAssetForGender(RWeaponM, RWeaponS, bIsFemale);
				const FString WCps = Net->GetItemCpsFileNameForGender(RWeaponM, RWeaponS, bIsFemale);
				// Prefer .abl filename when item uses AttBoneLink so ResolveAttBoneForSlot loads exact composed Bip01_* grip!
				const FString WToken = (!WCps.IsEmpty() && WCps.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
					? WCps
					: (!WAsset.IsEmpty() ? WAsset : WCps);
				if (!WToken.IsEmpty())
				{
					RanChar->SetCustomWeaponMesh(WToken, ClassIdx);
				}
				// v4.9.2: Auto-equip dual-hand Left piece defined on Slot 5 (Brawler Gauntlets, Dual Guns, Dual Blades, Dual Spears, Shurikens!)
				const FString DualLAsset = Net->GetItemCpsLeftAssetForGender(RWeaponM, RWeaponS, bIsFemale);
				const FString DualLCps = Net->GetItemCpsLeftFileNameForGender(RWeaponM, RWeaponS, bIsFemale);
				const FString DualLTok = (!DualLCps.IsEmpty() && DualLCps.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
					? DualLCps
					: (!DualLAsset.IsEmpty() ? DualLAsset : DualLCps);
				if (!DualLTok.IsEmpty())
				{
					RanChar->SetLeftWeaponVisible(true, DualLTok);
					bEquippedLeftDual = true;
				}
			}
			if (LWeaponM >= 0 && Net && !Net->IsAmmoItem(LWeaponM, LWeaponS))
			{
				const FString LAsset = Net->GetItemCpsAssetForGender(LWeaponM, LWeaponS, bIsFemale);
				const FString LCps = Net->GetItemCpsFileNameForGender(LWeaponM, LWeaponS, bIsFemale);
				const FString LToken = (!LCps.IsEmpty() && LCps.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
					? LCps
					: (!LAsset.IsEmpty() ? LAsset : LCps);
				if (!LToken.IsEmpty())
				{
					RanChar->SetLeftWeaponVisible(true, LToken);
					bEquippedLeftDual = true;
				}
			}
			if (!bEquippedLeftDual && RWeaponM >= 0)
			{
				// Ensure no stale Hero off-hand weapon remains visible on single-hand/bow/ammo-offhand characters
				RanChar->SetLeftWeaponVisible(false);
			}
			int32 WingM = -1, WingS = -1;
			if (GetEffectiveLobbySlot(19, WingM, WingS) && Net)
			{
				const FString WingAsset = Net->GetItemCpsAssetForGender(WingM, WingS, bIsFemale);
				const FString WingCps = Net->GetItemCpsFileNameForGender(WingM, WingS, bIsFemale);
				RanChar->SetWingsFromPutOn(true, !WingAsset.IsEmpty() ? WingAsset : WingCps);
			}
			else
			{
				RanChar->SetWingsFromPutOn(false);
			}
			int32 VehM = -1, VehS = -1;
			if (RanChar->IsVehicleMounted() && GetEffectiveLobbySlot(13, VehM, VehS) && Net)
			{
				const FString VehAsset = Net->GetItemCpsAssetForGender(VehM, VehS, bIsFemale);
				RanChar->SetVehicleStateFromServer(true, RanChar->GetVehicleType(), VehAsset);
			}
		}
		else
		{
			RanChar->SetWingsFromPutOn(false);
		}
		if (!bAppliedAnyArmor)
		{
			RanChar->SetCostumePreset(3);
		}
	}
}

void ARanPlayerController::TriggerSkillVfxForSkill(int32 SkillMainID, int32 SkillSubID, const FVector& TargetPos, const FVector& CasterPos)
{
	const FVector EffectiveCasterPos = CasterPos.IsNearlyZero()
		? (GetPawn() ? GetPawn()->GetActorLocation() : TargetPos)
		: CasterPos;
	FRanVfxAudioManager::TriggerSkillVfxForSkill(this, SkillMainID, SkillSubID, EffectiveCasterPos, TargetPos);
}

FReply ARanPlayerController::OnTryArmorPresetClicked(int32 PresetIdx)
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.60f);
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->SetCostumePreset(PresetIdx);
		static const TCHAR* Names[4] = { TEXT("ถอดชุดแฟชั่น (Base Body)"), TEXT("ชุดนักเรียน RAN (School Uniform)"), TEXT("ชุด 10th Anniversary Suit"), TEXT("ชุดแยกชิ้น 4 ชิ้น (Dandy Jacket + Pants + Gloves + Boots)") };
		const TCHAR* Label = Names[FMath::Clamp(PresetIdx, 0, 3)];
		AppendChatLine(FString::Printf(TEXT("[Armor 3D] สวมใส่: %s (SetLeaderPoseComponent)"), Label), 6);
		ShowSoftBanner(0, TEXT("เปลี่ยนชุด 3D สำเร็จ!"), Label, 2.4f);
	}
	return FReply::Handled();
}

void ARanPlayerController::TogglePrivateMarketWindow()
{
	bPMarketWindowOpen = !bPMarketWindowOpen;
	if (!bPMarketWindowOpen)
	{
		ActiveInspectSellerID = 0;
	}
	PlayRanSfx(bPMarketWindowOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	if (bPMarketWindowOpen) RefreshPhase3EconomyUI();
	RefreshUIState();
}

void ARanPlayerController::ToggleTradeWindow(bool bOpen)
{
	bTradeWindowOpen = bOpen;
	if (bTradeWindowOpen) RefreshPhase3EconomyUI();
	RefreshUIState();
}

void ARanPlayerController::ToggleClubFullWindow()
{
	bClubFullWindowOpen = !bClubFullWindowOpen;
	PlayRanSfx(bClubFullWindowOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	if (bClubFullWindowOpen)
	{
		if (ActiveClubTab == 1)
		{
			if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
			{
				Net->SendClubGetStorage();
			}
		}
		RefreshPhase3EconomyUI();
	}
	RefreshUIState();
}

void ARanPlayerController::RefreshPhase3EconomyUI()
{
	const FSlateFontInfo TinyFont = GetThaiFont(8);
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	LockerGridBrushes.Reset();
	TradeGridBrushes.Reset();
	PMarketGridBrushes.Reset();
	ClubStorageGridBrushes.Reset();

	auto MakeRowBtn = [&](const FString& Label, FOnClicked OnClick) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
		.ButtonStyle(&RanButtonStyle)
		.OnClicked(OnClick)
		.ContentPadding(FMargin(6.0f, 2.0f))
		[
			SNew(STextBlock).Font(TinyFont).Text(FText::FromString(Label)).ColorAndOpacity(FSlateColor(FLinearColor::White))
		];
	};

	auto MakeGridIconInner = [&](int32 MainID, int32 SubID, TArray<TSharedPtr<FSlateBrush>>& OutBrushes, const FString& FallbackName, bool bDimmed) -> TPair<TSharedRef<SWidget>, TSharedPtr<FSlateBrush>>
	{
		TSharedPtr<FSlateBrush> Brush;
		if (Net && MainID >= 0 && SubID >= 0)
		{
			FString Stem; int32 IX = 0, IY = 0, IType = -1;
			if (Net->GetItemIconInfo(MainID, SubID, Stem, IX, IY, IType))
			{
				Brush = MakeRanIconBrush(Stem, IX, IY, 34.0f);
				if (Brush.IsValid()) OutBrushes.Add(Brush);
			}
		}
		TSharedRef<SOverlay> Inner = SNew(SOverlay);
		if (Brush.IsValid())
		{
			Inner->AddSlot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
			[
				SNew(SImage).Image(Brush.Get()).ColorAndOpacity(bDimmed ? FLinearColor(1.0f, 1.0f, 1.0f, 0.35f) : FLinearColor::White)
			];
		}
		else if (!bDimmed)
		{
			if (!FallbackItemIconBrush.IsValid())
			{
				for (const TCHAR* FallStem : { TEXT("box_item"), TEXT("card_item"), TEXT("potions_s"), TEXT("potion01") })
				{
					TSharedPtr<FSlateBrush> FB = MakeRanIconBrush(FallStem, 0, 0, 34.0f);
					if (FB.IsValid())
					{
						FallbackItemIconBrush = FB;
						StaticUiBrushes.Add(FB);
						break;
					}
				}
			}
			if (FallbackItemIconBrush.IsValid())
			{
				Inner->AddSlot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
				[
					SNew(SImage).Image(FallbackItemIconBrush.Get()).ColorAndOpacity(FLinearColor(0.85f, 0.88f, 0.94f, 0.92f))
				];
			}
			else
			{
				Inner->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FallbackName.Left(3))).ColorAndOpacity(FSlateColor(FLinearColor::White))
				];
			}
		}
		return TPair<TSharedRef<SWidget>, TSharedPtr<FSlateBrush>>(
			SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(16, 18, 22, 232)).Padding(FMargin(0.0f))[ Inner ],
			Brush);
	};

	// Uncapped Bag Quick-Pick Grids (no 6/8-item cap!)
	if (PMarketBagQuickListBox.IsValid())
	{
		PMarketBagQuickListBox->ClearChildren();
		if (LocalInventory.Num() == 0)
		{
			PMarketBagQuickListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีไอเท็มในกระเป๋า)"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 170, 185))) ];
		}
		for (int32 i = 0; i < LocalInventory.Num(); i += 8)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 k = i; k < FMath::Min(i + 8, LocalInventory.Num()); ++k)
			{
				const FRanInvenItemInfo& It = LocalInventory[k];
				const FString IName = Net ? Net->GetItemName(It.MainID, It.SubID) : FString::Printf(TEXT("Item %d"), It.MainID);
				auto IconRes = MakeGridIconInner(It.MainID, It.SubID, PMarketGridBrushes, IName, false);
				TSharedRef<SRanQuickSlotCell> Cell = SNew(SRanQuickSlotCell)
					.Controller(this)
					.SlotKind(ERanQuickSlotKind::InventoryItem)
					.MainID(It.MainID).SubID(It.SubID).PosX(It.PosX).PosY(It.PosY)
					.bHasDisguise(It.DisguiseMainID >= 0).Grade(It.GetMaxGrade()).StackCount(It.TurnNum)
					.ItemName(IName).IconBrush(IconRes.Value)
					.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketRegisterBagItem, It.PosX, It.PosY))
					[
						IconRes.Key
					];
				if (ParityWindows.IsValid()) Cell->SetToolTip(ParityWindows->BuildItemToolTip(this, It.MainID, It.SubID, &It));
				Row->AddSlot().AutoWidth().Padding(1.0f)[ SNew(SBox).WidthOverride(36.0f).HeightOverride(36.0f)[ SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(68, 72, 80, 220)).Padding(FMargin(1.0f))[ Cell ] ] ];
			}
			PMarketBagQuickListBox->AddSlot().AutoHeight()[ Row ];
		}
	}

	// Private Market My Stall 6x4 Grid
	if (PMarketMyStallListBox.IsValid())
	{
		PMarketMyStallListBox->ClearChildren();
		for (int32 r = 0; r < 4; ++r)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 c = 0; c < 6; ++c)
			{
				const FRanPMarketItemInfo* Found = nullptr;
				bool bIsOrigin = false;
				for (const FRanPMarketItemInfo& M : MyStallItems)
				{
					if (M.bSold || M.TurnNum <= 0) continue;
					const FIntPoint Sz = Net ? Net->GetItemGridFootprint(M.MainID, M.SubID) : FIntPoint(1, 1);
					if (c >= M.SaleX && c < M.SaleX + FMath::Max(1, Sz.X) && r >= M.SaleY && r < M.SaleY + FMath::Max(1, Sz.Y))
					{
						Found = &M;
						bIsOrigin = (c == M.SaleX && r == M.SaleY);
						break;
					}
				}
				TSharedRef<SWidget> CellWidget = SNullWidget::NullWidget;
				if (Found)
				{
					const FString IName = Net ? Net->GetItemName(Found->MainID, Found->SubID) : FString::Printf(TEXT("Item %d"), Found->MainID);
					auto IconRes = MakeGridIconInner(Found->MainID, Found->SubID, PMarketGridBrushes, IName, !bIsOrigin);
					TSharedRef<SRanQuickSlotCell> Cell = SNew(SRanQuickSlotCell)
						.Controller(this)
						.SlotKind(ERanQuickSlotKind::PMarketMySlot)
						.MainID(Found->MainID).SubID(Found->SubID).PosX(Found->SaleX).PosY(Found->SaleY)
						.bHasDisguise(Found->DisguiseMainID >= 0)
						.Grade(bIsOrigin ? FMath::Max(Found->cDAMAGE, Found->cDEFENSE) : 0)
						.StackCount(bIsOrigin ? Found->TurnNum : 1)
						.ItemName(IName).IconBrush(IconRes.Value)
						.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketMyCellClicked, Found->SaleX, Found->SaleY))
						[
							IconRes.Key
						];
					if (ParityWindows.IsValid())
					{
						FRanInvenItemInfo TmpInven;
						TmpInven.MainID = Found->MainID; TmpInven.SubID = Found->SubID;
						TmpInven.PosX = Found->SaleX; TmpInven.PosY = Found->SaleY;
						TmpInven.TurnNum = Found->TurnNum;
						TmpInven.DisguiseMainID = Found->DisguiseMainID; TmpInven.DisguiseSubID = Found->DisguiseSubID;
						TmpInven.cDAMAGE = Found->cDAMAGE; TmpInven.cDEFENSE = Found->cDEFENSE;
						TmpInven.cRESIST_FIRE = Found->cRESIST_FIRE; TmpInven.cRESIST_ICE = Found->cRESIST_ICE;
						TmpInven.cRESIST_ELEC = Found->cRESIST_ELEC; TmpInven.cRESIST_POISON = Found->cRESIST_POISON;
						TmpInven.cRESIST_SPIRIT = Found->cRESIST_SPIRIT;
						TmpInven.OptType = Found->OptType; TmpInven.OptValue = Found->OptValue;
						TmpInven.SetItemID = Found->SetItemID;
						FRanCrowSaleItemEntry TmpSale;
						TmpSale.Price = Found->Price;
						Cell->SetToolTip(ParityWindows->BuildItemToolTip(this, Found->MainID, Found->SubID, &TmpInven, &TmpSale));
					}
					else
					{
						Cell->SetToolTipText(FText::FromString(FString::Printf(TEXT("%s x%d\nราคา: %lld Gold\n[คลิกเพื่อถอดสินค้า]"), *IName, Found->TurnNum, Found->Price)));
					}
					CellWidget = Cell;
				}
				else
				{
					CellWidget = SNew(SRanQuickSlotCell)
						.Controller(this)
						.SlotKind(ERanQuickSlotKind::PMarketMySlot)
						.MainID(-1).SubID(-1).PosX(c).PosY(r)
						[
							SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(14, 15, 18, 225))
						];
				}
				Row->AddSlot().AutoWidth().Padding(1.0f)
				[
					SNew(SBox).WidthOverride(38.0f).HeightOverride(38.0f)
					[
						SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(Found ? RxSRGB(90, 175, 115, 225) : RxSRGB(54, 58, 66, 210)).Padding(FMargin(1.0f))[ CellWidget ]
					]
				];
			}
			PMarketMyStallListBox->AddSlot().AutoHeight()[ Row ];
		}
	}

	if (PMarketBrowseStallsBox.IsValid())
	{
		PMarketBrowseStallsBox->ClearChildren();
		if (NearbyPMarketStalls.Num() == 0)
		{
			PMarketBrowseStallsBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่พบร้านตั้งแผงของผู้เล่นอื่นในบริเวณนี้)"))).ColorAndOpacity(FSlateColor(RxSRGB(175, 180, 195))) ];
		}
		for (const auto& Pair : NearbyPMarketStalls)
		{
			PMarketBrowseStallsBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(Pair.Value)).ColorAndOpacity(FSlateColor(RxSRGB(255, 224, 130))) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRowBtn(TEXT("ดูสินค้า"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketInspectSellerClicked, Pair.Key)) ]
			];
		}
	}

	// Private Market Browse 6x4 Grid
	if (PMarketBrowseListBox.IsValid())
	{
		PMarketBrowseListBox->ClearChildren();
		for (int32 r = 0; r < 4; ++r)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 c = 0; c < 6; ++c)
			{
				const FRanPMarketItemInfo* Found = nullptr;
				bool bIsOrigin = false;
				for (const FRanPMarketItemInfo& B : ActiveBrowsePMarketItems)
				{
					if (B.bSold || B.TurnNum <= 0) continue;
					const FIntPoint Sz = Net ? Net->GetItemGridFootprint(B.MainID, B.SubID) : FIntPoint(1, 1);
					if (c >= B.SaleX && c < B.SaleX + FMath::Max(1, Sz.X) && r >= B.SaleY && r < B.SaleY + FMath::Max(1, Sz.Y))
					{
						Found = &B;
						bIsOrigin = (c == B.SaleX && r == B.SaleY);
						break;
					}
				}
				TSharedRef<SWidget> CellWidget = SNullWidget::NullWidget;
				if (Found)
				{
					const FString IName = Net ? Net->GetItemName(Found->MainID, Found->SubID) : FString::Printf(TEXT("Item %d"), Found->MainID);
					auto IconRes = MakeGridIconInner(Found->MainID, Found->SubID, PMarketGridBrushes, IName, !bIsOrigin);
					TSharedRef<SRanQuickSlotCell> Cell = SNew(SRanQuickSlotCell)
						.Controller(this)
						.SlotKind(ERanQuickSlotKind::PMarketBrowseSlot)
						.MainID(Found->MainID).SubID(Found->SubID).PosX(Found->SaleX).PosY(Found->SaleY)
						.bHasDisguise(Found->DisguiseMainID >= 0)
						.Grade(bIsOrigin ? FMath::Max(Found->cDAMAGE, Found->cDEFENSE) : 0)
						.StackCount(bIsOrigin ? Found->TurnNum : 1)
						.ItemName(IName).IconBrush(IconRes.Value)
						.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketBrowseCellClicked, Found->SellerGaeaID, Found->SaleX, Found->SaleY))
						[
							IconRes.Key
						];
					if (ParityWindows.IsValid())
					{
						FRanInvenItemInfo TmpInven;
						TmpInven.MainID = Found->MainID; TmpInven.SubID = Found->SubID;
						TmpInven.PosX = Found->SaleX; TmpInven.PosY = Found->SaleY;
						TmpInven.TurnNum = Found->TurnNum;
						TmpInven.DisguiseMainID = Found->DisguiseMainID; TmpInven.DisguiseSubID = Found->DisguiseSubID;
						TmpInven.cDAMAGE = Found->cDAMAGE; TmpInven.cDEFENSE = Found->cDEFENSE;
						TmpInven.cRESIST_FIRE = Found->cRESIST_FIRE; TmpInven.cRESIST_ICE = Found->cRESIST_ICE;
						TmpInven.cRESIST_ELEC = Found->cRESIST_ELEC; TmpInven.cRESIST_POISON = Found->cRESIST_POISON;
						TmpInven.cRESIST_SPIRIT = Found->cRESIST_SPIRIT;
						TmpInven.OptType = Found->OptType; TmpInven.OptValue = Found->OptValue;
						TmpInven.SetItemID = Found->SetItemID;
						FRanCrowSaleItemEntry TmpSale;
						TmpSale.Price = Found->Price;
						Cell->SetToolTip(ParityWindows->BuildItemToolTip(this, Found->MainID, Found->SubID, &TmpInven, &TmpSale));
					}
					else
					{
						Cell->SetToolTipText(FText::FromString(FString::Printf(TEXT("%s x%d\nราคาต่อชิ้น: %lld Gold\n[คลิกเพื่อซื้อ]"), *IName, Found->TurnNum, Found->Price)));
					}
					CellWidget = Cell;
				}
				else
				{
					CellWidget = SNew(SRanQuickSlotCell)
						.Controller(this)
						.SlotKind(ERanQuickSlotKind::PMarketBrowseSlot)
						.MainID(-1).SubID(-1).PosX(c).PosY(r)
						[
							SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(14, 15, 18, 225))
						];
				}
				Row->AddSlot().AutoWidth().Padding(1.0f)
				[
					SNew(SBox).WidthOverride(38.0f).HeightOverride(38.0f)
					[
						SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(Found ? RxSRGB(210, 165, 85, 225) : RxSRGB(54, 58, 66, 210)).Padding(FMargin(1.0f))[ CellWidget ]
					]
				];
			}
			PMarketBrowseListBox->AddSlot().AutoHeight()[ Row ];
		}
	}

	if (TradeStatusText.IsValid())
	{
		TradeStatusText->SetText(FText::FromString(FString::Printf(
			TEXT("คู่ค้า: %s | เรา: %s%s (%lld G) | คู่ค้า: %s%s (%lld G)"),
			ActiveTradePartnerName.IsEmpty() ? TEXT("-") : *ActiveTradePartnerName,
			bMyTradeLocked ? TEXT("[ล็อก]") : TEXT("[รอ]"), bMyTradeAgreed ? TEXT("[ตกลง]") : TEXT(""), MyTradeGold,
			bPartnerTradeLocked ? TEXT("[ล็อก]") : TEXT("[รอ]"), bPartnerTradeAgreed ? TEXT("[ตกลง]") : TEXT(""), PartnerTradeGold)));
	}
	// Trade 6x2 My Offer & 6x2 Partner Offer Grids
	auto BuildTrade6x2Grid = [&](const TSharedPtr<SVerticalBox>& Box, const TArray<FTradeOfferSlot>& Slots, bool bMine)
	{
		if (!Box.IsValid()) return;
		Box->ClearChildren();
		for (int32 r = 0; r < 2; ++r)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 c = 0; c < 6; ++c)
			{
				const FTradeOfferSlot* Found = nullptr;
				bool bIsOrigin = false;
				for (const FTradeOfferSlot& S : Slots)
				{
					if (c >= S.PosX && c < S.PosX + FMath::Max(1, S.SizeX) && r >= S.PosY && r < S.PosY + FMath::Max(1, S.SizeY))
					{
						Found = &S;
						bIsOrigin = (c == S.PosX && r == S.PosY);
						break;
					}
				}
				TSharedRef<SWidget> CellWidget = SNullWidget::NullWidget;
				if (Found)
				{
					auto IconRes = MakeGridIconInner(Found->MainID, Found->SubID, TradeGridBrushes, Found->Label, !bIsOrigin);
					TSharedRef<SRanQuickSlotCell> Cell = SNew(SRanQuickSlotCell)
						.Controller(this)
						.SlotKind(bMine ? ERanQuickSlotKind::TradeMyOffer : ERanQuickSlotKind::TradePartnerOffer)
						.MainID(Found->MainID).SubID(Found->SubID).PosX(Found->PosX).PosY(Found->PosY)
						.bHasDisguise(Found->DisguiseMainID >= 0)
						.Grade(bIsOrigin ? Found->Grade : 0)
						.StackCount(bIsOrigin ? Found->TurnNum : 1)
						.ItemName(Found->Label).IconBrush(IconRes.Value)
						.OnSlotClicked(bMine ? FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeMyCellClicked, Found->PosX, Found->PosY) : FOnClicked())
						[
							IconRes.Key
						];
					if (ParityWindows.IsValid())
					{
						FRanInvenItemInfo TmpInven;
						TmpInven.MainID = Found->MainID; TmpInven.SubID = Found->SubID;
						TmpInven.TurnNum = FMath::Max(1, Found->TurnNum);
						TmpInven.DisguiseMainID = Found->DisguiseMainID; TmpInven.DisguiseSubID = Found->DisguiseSubID;
						TmpInven.cDAMAGE = Found->Damage; TmpInven.cDEFENSE = Found->Defense;
						TmpInven.cRESIST_FIRE = Found->ResistFire; TmpInven.cRESIST_ICE = Found->ResistIce;
						TmpInven.cRESIST_ELEC = Found->ResistElec; TmpInven.cRESIST_POISON = Found->ResistPoison;
						TmpInven.cRESIST_SPIRIT = Found->ResistSpirit;
						TmpInven.OptType = Found->OptType; TmpInven.OptValue = Found->OptValue;
						TmpInven.SetItemID = Found->SetItemID;
						Cell->SetToolTip(ParityWindows->BuildItemToolTip(this, Found->MainID, Found->SubID, &TmpInven));
					}
					else if (bMine)
					{
						Cell->SetToolTipText(FText::FromString(FString::Printf(TEXT("%s\n[คลิกเพื่อนำออก]"), *Found->Label)));
					}
					else
					{
						Cell->SetToolTipText(FText::FromString(Found->Label));
					}
					CellWidget = Cell;
				}
				else
				{
					CellWidget = SNew(SRanQuickSlotCell)
						.Controller(this)
						.SlotKind(bMine ? ERanQuickSlotKind::TradeMyOffer : ERanQuickSlotKind::TradePartnerOffer)
						.MainID(-1).SubID(-1).PosX(c).PosY(r)
						.OnSlotClicked(bMine ? FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeMyEmptyCellClicked, c, r) : FOnClicked())
						[
							SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(14, 15, 18, 225))
						];
				}
				Row->AddSlot().AutoWidth().Padding(1.0f)
				[
					SNew(SBox).WidthOverride(36.0f).HeightOverride(36.0f)
					[
						SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(Found ? (bMine ? RxSRGB(85, 185, 225, 220) : RxSRGB(220, 150, 95, 220)) : RxSRGB(54, 58, 66, 200)).Padding(FMargin(1.0f))[ CellWidget ]
					]
				];
			}
			Box->AddSlot().AutoHeight()[ Row ];
		}
	};
	BuildTrade6x2Grid(TradeMyOfferListBox, MyTradeOfferSlots, true);
	BuildTrade6x2Grid(TradePartnerOfferListBox, PartnerTradeOfferSlots, false);

	if (TradeBagQuickListBox.IsValid())
	{
		TradeBagQuickListBox->ClearChildren();
		for (int32 i = 0; i < LocalInventory.Num(); i += 10)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 k = i; k < FMath::Min(i + 10, LocalInventory.Num()); ++k)
			{
				const FRanInvenItemInfo& It = LocalInventory[k];
				const FString IName = Net ? Net->GetItemName(It.MainID, It.SubID) : FString::Printf(TEXT("Item %d"), It.MainID);
				auto IconRes = MakeGridIconInner(It.MainID, It.SubID, TradeGridBrushes, IName, false);
				TSharedRef<SRanQuickSlotCell> Cell = SNew(SRanQuickSlotCell)
					.Controller(this)
					.SlotKind(ERanQuickSlotKind::InventoryItem)
					.MainID(It.MainID).SubID(It.SubID).PosX(It.PosX).PosY(It.PosY)
					.bHasDisguise(It.DisguiseMainID >= 0).Grade(It.GetMaxGrade()).StackCount(It.TurnNum)
					.ItemName(IName).IconBrush(IconRes.Value)
					.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeOfferBagItemClicked, It.PosX, It.PosY))
					[
						IconRes.Key
					];
				if (ParityWindows.IsValid()) Cell->SetToolTip(ParityWindows->BuildItemToolTip(this, It.MainID, It.SubID, &It));
				Row->AddSlot().AutoWidth().Padding(1.0f)[ SNew(SBox).WidthOverride(36.0f).HeightOverride(36.0f)[ SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(68, 72, 80, 220)).Padding(FMargin(1.0f))[ Cell ] ] ];
			}
			TradeBagQuickListBox->AddSlot().AutoHeight()[ Row ];
		}
	}

	// Locker [L] 5 Channels + 6x8 Icon Grid
	for (int32 c = 0; c < 5; ++c)
	{
		const bool bUnlocked = bPhaseBMockActive ? bPhaseBMockStorageUnlocked[c] : (Net ? Net->IsStorageChannelUnlocked(c) : (c < 3));
		if (LockerChannelTabBorders[c].IsValid())
		{
			LockerChannelTabBorders[c]->SetBorderBackgroundColor(
				(c == ActiveStorageChannel) ? RxSRGB(40, 95, 165, 220) : (bUnlocked ? RxSRGB(20, 32, 48, 165) : RxSRGB(45, 22, 26, 175)));
		}
		if (LockerChannelTabTexts[c].IsValid())
		{
			LockerChannelTabTexts[c]->SetText(FText::FromString(bUnlocked ? FString::Printf(TEXT("ช่อง %d"), c + 1) : FString::Printf(TEXT("ช่อง %d 🔒"), c + 1)));
		}
	}
	if (LockerCh45HintText.IsValid())
	{
		const bool bCurUnlocked = bPhaseBMockActive ? bPhaseBMockStorageUnlocked[ActiveStorageChannel] : (Net ? Net->IsStorageChannelUnlocked(ActiveStorageChannel) : (ActiveStorageChannel < 3));
		LockerCh45HintText->SetText(FText::FromString(bCurUnlocked
			? FString::Printf(TEXT("คลังช่อง %d: เปิดใช้งานอยู่"), ActiveStorageChannel + 1)
			: FString::Printf(TEXT("คลังช่อง %d: ถูกล็อก (ต้องใช้บัตรขยายคลัง)"), ActiveStorageChannel + 1)));
	}
	const int64 EffectiveStorageGold = Net ? Net->GetCachedStorageMoney() : StorageGoldAmount;
	StorageGoldAmount = EffectiveStorageGold;
	if (LockerGoldText.IsValid())
	{
		LockerGoldText->SetText(FText::FromString(FString::Printf(
			TEXT("คลังช่อง %d | เงินในคลัง: %lld Gold | เงินในตัว: %lld Gold"), ActiveStorageChannel + 1, EffectiveStorageGold, LocalMoney)));
	}
	if (LockerItemListBox.IsValid())
	{
		LockerItemListBox->ClearChildren();
		const TArray<FRanStorageItemInfo> ChannelItems = bPhaseBMockActive
			? PhaseBMockStorageItems
			: (Net ? Net->GetCachedStorageItems(ActiveStorageChannel) : StorageItems);

		for (int32 r = 0; r < 8; ++r)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 c = 0; c < 6; ++c)
			{
				const FRanStorageItemInfo* Found = nullptr;
				bool bIsOrigin = false;
				for (const FRanStorageItemInfo& S : ChannelItems)
				{
					if (S.Channel != ActiveStorageChannel) continue;
					const FIntPoint Sz = Net ? Net->GetItemGridFootprint(S.MainID, S.SubID) : FIntPoint(1, 1);
					if (c >= S.PosX && c < S.PosX + FMath::Max(1, Sz.X) && r >= S.PosY && r < S.PosY + FMath::Max(1, Sz.Y))
					{
						Found = &S;
						bIsOrigin = (c == S.PosX && r == S.PosY);
						break;
					}
				}
				TSharedRef<SWidget> CellWidget = SNullWidget::NullWidget;
				if (Found)
				{
					const FString IName = Net ? Net->GetItemName(Found->MainID, Found->SubID) : FString::Printf(TEXT("Item %d"), Found->MainID);
					auto IconRes = MakeGridIconInner(Found->MainID, Found->SubID, LockerGridBrushes, IName, !bIsOrigin);
					TSharedRef<SRanQuickSlotCell> Cell = SNew(SRanQuickSlotCell)
						.Controller(this)
						.SlotKind(ERanQuickSlotKind::StorageItem)
						.SlotIndex(ActiveStorageChannel)
						.MainID(Found->MainID).SubID(Found->SubID).PosX(Found->PosX).PosY(Found->PosY)
						.bHasDisguise(Found->DisguiseMainID >= 0)
						.Grade(bIsOrigin ? FMath::Max(Found->cDAMAGE, Found->cDEFENSE) : 0)
						.StackCount(bIsOrigin ? Found->TurnNum : 1)
						.ItemName(IName).IconBrush(IconRes.Value)
						.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageCellClicked, Found->PosX, Found->PosY))
						.OnSlotRightClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageWithdrawItemClicked, ActiveStorageChannel, Found->PosX, Found->PosY))
						[
							IconRes.Key
						];
					if (ParityWindows.IsValid())
					{
						FRanInvenItemInfo TmpInven;
						TmpInven.MainID = Found->MainID; TmpInven.SubID = Found->SubID;
						TmpInven.PosX = Found->PosX; TmpInven.PosY = Found->PosY;
						TmpInven.TurnNum = Found->TurnNum;
						TmpInven.DisguiseMainID = Found->DisguiseMainID; TmpInven.DisguiseSubID = Found->DisguiseSubID;
						TmpInven.cDAMAGE = Found->cDAMAGE; TmpInven.cDEFENSE = Found->cDEFENSE;
						TmpInven.cRESIST_FIRE = Found->cRESIST_FIRE; TmpInven.cRESIST_ICE = Found->cRESIST_ICE;
						TmpInven.cRESIST_ELEC = Found->cRESIST_ELEC; TmpInven.cRESIST_POISON = Found->cRESIST_POISON;
						TmpInven.cRESIST_SPIRIT = Found->cRESIST_SPIRIT;
						TmpInven.OptType = Found->OptType; TmpInven.OptValue = Found->OptValue;
						TmpInven.SetItemID = Found->SetItemID;
						Cell->SetToolTip(ParityWindows->BuildItemToolTip(this, Found->MainID, Found->SubID, &TmpInven));
					}
					else
					{
						Cell->SetToolTipText(FText::FromString(FString::Printf(TEXT("%s x%d\n[คลิกซ้าย: หยิบ/สลับ (Hold) | คลิกขวา: ถอนเข้ากระเป๋า]"), *IName, Found->TurnNum)));
					}
					CellWidget = Cell;
				}
				else
				{
					CellWidget = SNew(SRanQuickSlotCell)
						.Controller(this)
						.SlotKind(ERanQuickSlotKind::StorageItem)
						.SlotIndex(ActiveStorageChannel)
						.MainID(-1).SubID(-1).PosX(c).PosY(r)
						.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageCellClicked, c, r))
						[
							SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(14, 15, 18, 225))
						];
				}
				Row->AddSlot().AutoWidth().Padding(1.0f)
				[
					SNew(SBox).WidthOverride(38.0f).HeightOverride(38.0f)
					[
						SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(Found ? RxSRGB(75, 130, 95, 225) : RxSRGB(54, 58, 66, 200)).Padding(FMargin(1.0f))[ CellWidget ]
					]
				];
			}
			LockerItemListBox->AddSlot().AutoHeight()[ Row ];
		}
	}
	if (LockerBagQuickListBox.IsValid())
	{
		LockerBagQuickListBox->ClearChildren();
		for (int32 i = 0; i < LocalInventory.Num(); i += 6)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 k = i; k < FMath::Min(i + 6, LocalInventory.Num()); ++k)
			{
				const FRanInvenItemInfo& It = LocalInventory[k];
				const FString IName = Net ? Net->GetItemName(It.MainID, It.SubID) : FString::Printf(TEXT("Item %d"), It.MainID);
				auto IconRes = MakeGridIconInner(It.MainID, It.SubID, LockerGridBrushes, IName, false);
				TSharedRef<SRanQuickSlotCell> Cell = SNew(SRanQuickSlotCell)
					.Controller(this)
					.SlotKind(ERanQuickSlotKind::InventoryItem)
					.MainID(It.MainID).SubID(It.SubID).PosX(It.PosX).PosY(It.PosY)
					.bHasDisguise(It.DisguiseMainID >= 0).Grade(It.GetMaxGrade()).StackCount(It.TurnNum)
					.ItemName(IName).IconBrush(IconRes.Value)
					.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageDepositBagItemClicked, It.PosX, It.PosY))
					[
						IconRes.Key
					];
				if (ParityWindows.IsValid()) Cell->SetToolTip(ParityWindows->BuildItemToolTip(this, It.MainID, It.SubID, &It));
				Row->AddSlot().AutoWidth().Padding(1.0f)[ SNew(SBox).WidthOverride(36.0f).HeightOverride(36.0f)[ SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(68, 72, 80, 220)).Padding(FMargin(1.0f))[ Cell ] ] ];
			}
			LockerBagQuickListBox->AddSlot().AutoHeight()[ Row ];
		}
	}

	if (ClubInviteBannerBox.IsValid())
	{
		if (PendingClubInviteMasterID > 0)
		{
			if (ClubInviteBannerText.IsValid())
			{
				ClubInviteBannerText->SetText(FText::FromString(FString::Printf(
					TEXT("คำเชิญเข้าคลับ '%s' จาก %s"),
					*PendingClubInviteName, *PendingClubInviteMasterName)));
			}
			ClubInviteBannerBox->SetVisibility(EVisibility::Visible);
		}
		else
		{
			ClubInviteBannerBox->SetVisibility(EVisibility::Collapsed);
		}
	}

	if (Net && Net->GetActiveClubInfo().ClubID > 0 && LocalClubInfo.ClubID <= 0)
	{
		LocalClubInfo = Net->GetActiveClubInfo();
	}
	ClubEmblemBrushHold = (LocalClubInfo.ClubID > 0)
		? FRanClubEmblemManager::Get().GetOrRequestEmblemBrush(LocalClubInfo.ClubID, LocalClubInfo.MarkVer, Net)
		: nullptr;
	if (ClubEmblemImage.IsValid() && ClubEmblemBox.IsValid())
	{
		if (ClubEmblemBrushHold.IsValid())
		{
			ClubEmblemImage->SetImage(ClubEmblemBrushHold.Get());
			ClubEmblemBox->SetVisibility(EVisibility::Visible);
		}
		else
		{
			ClubEmblemBox->SetVisibility(EVisibility::Collapsed);
		}
	}

	const FString MyClubNick = !PhaseBMockClubNick.IsEmpty() ? PhaseBMockClubNick : (Net ? Net->GetClubMyNickName() : LocalClubInfo.NickName);
	if (ClubHeaderText.IsValid())
	{
		if (LocalClubInfo.ClubID > 0)
		{
			const FString HeaderLine = FString::Printf(TEXT("คลับ: %s | ระดับ: %d | ฉายาของฉัน: %s\nหัวหน้าคลับ: %s\nประกาศ: %s"),
				*LocalClubInfo.ClubName, LocalClubInfo.Rank, MyClubNick.IsEmpty() ? TEXT("-") : *MyClubNick,
				*LocalClubInfo.MasterName, LocalClubInfo.Notice.IsEmpty() ? TEXT("-") : *LocalClubInfo.Notice);
			ClubHeaderText->SetText(FText::FromString(HeaderLine));
		}
		else
		{
			ClubHeaderText->SetText(FText::FromString(TEXT("สถานะ: ยังไม่ได้สังกัดคลับ\nสามารถกด 'สร้างคลับ' หรือรับคำเชิญจากผู้เล่นอื่น")));
		}
	}

	if (ClubMemberListBox.IsValid())
	{
		ClubMemberListBox->ClearChildren();
		const TArray<FRanClubMemberInfo> Members = bPhaseBMockActive ? CachedClubMembersList : (Net && Net->GetCachedClubMembers().Num() > 0 ? Net->GetCachedClubMembers() : CachedClubMembersList);
		int32 MyClubCharID = bPhaseBMockActive ? 1001 : 0;
		bool bAmIMaster = (LocalClubInfo.MasterName == LocalCharProfile.CharName && !LocalCharProfile.CharName.IsEmpty());
		bool bAmISubMaster = false;
		for (const FRanClubMemberInfo& CM : Members)
		{
			if (CM.MemberName == LocalCharProfile.CharName)
			{
				MyClubCharID = CM.CharID;
				if (CM.CharID == LocalClubInfo.MasterID || (CM.Flags & 0x01) != 0) bAmIMaster = true;
				if ((CM.Flags & 0x02) != 0) bAmISubMaster = true;
			}
		}

		if (Members.Num() > 0)
		{
			for (const FRanClubMemberInfo& CM : Members)
			{
				const bool bIsLeader = (CM.CharID == LocalClubInfo.MasterID);
				const bool bIsSub = (!bIsLeader && (CM.Flags & 0x02) != 0);
				const FString RoleTag = bIsLeader ? TEXT("[Master]") : (bIsSub ? TEXT("[Sub]") : TEXT("[Member]"));
				const FString MapLabel = (CM.MapMain >= 0) ? URanNetBridgeSubsystem::GetRanMapName(CM.MapMain, FMath::Max(0, CM.MapSub)) : TEXT("-");
				const FString StatusStr = CM.bOnline
					? FString::Printf(TEXT("ออนไลน์ (%s Ch.%d)"), *MapLabel, FMath::Max(1, CM.Channel))
					: TEXT("ออฟไลน์");

				TSharedRef<SHorizontalBox> MemberRow = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(TinyFont)
						.Text(FText::FromString(FString::Printf(TEXT("• %s %s — %s"), *RoleTag, *CM.MemberName, *StatusStr)))
						.ColorAndOpacity(FSlateColor(bIsLeader ? RxSRGB(255, 224, 120) : (CM.bOnline ? FLinearColor::White : RxSRGB(145, 152, 165))))
					];

				if (CM.CharID != MyClubCharID && CM.CharID > 0)
				{
					if (bAmIMaster && !bIsLeader)
					{
						MemberRow->AddSlot().AutoWidth().Padding(2, 0)
						[
							MakeRowBtn(TEXT("ตั้งรอง"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubSubMasterSelectMemberClicked, CM.CharID, CM.Flags))
						];
					}
					if (bAmIMaster)
					{
						MemberRow->AddSlot().AutoWidth().Padding(2, 0)
						[
							MakeRowBtn(TEXT("โอนหัวหน้า"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubAuthorityReqClicked, CM.CharID))
						];
					}
					if ((bAmIMaster || bAmISubMaster) && !bIsLeader)
					{
						MemberRow->AddSlot().AutoWidth().Padding(2, 0)
						[
							MakeRowBtn(TEXT("เตะ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubMemberKickClicked, CM.CharID))
						];
					}
				}
				ClubMemberListBox->AddSlot().AutoHeight().Padding(0, 1)[ MemberRow ];
			}
		}
		else if (LocalClubInfo.MemberNames.Num() > 0)
		{
			for (const FString& MN : LocalClubInfo.MemberNames)
			{
				ClubMemberListBox->AddSlot().AutoHeight().Padding(0, 1)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("• ") + MN)).ColorAndOpacity(FSlateColor(FLinearColor::White)) ];
			}
		}
		else
		{
			ClubMemberListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีรายชื่อสมาชิก)"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 170, 185))) ];
		}

		if (ClubSubMasterBox.IsValid())
		{
			const bool bShowSubEditor = (bAmIMaster && SelectedClubSubMasterCharID > 0 && LocalClubInfo.ClubID > 0);
			ClubSubMasterBox->SetVisibility(bShowSubEditor ? EVisibility::Visible : EVisibility::Collapsed);
			if (bShowSubEditor)
			{
				FString TargetMemberName = FString::Printf(TEXT("CharID #%d"), SelectedClubSubMasterCharID);
				for (const FRanClubMemberInfo& CM : Members)
				{
					if (CM.CharID == SelectedClubSubMasterCharID && !CM.MemberName.IsEmpty())
					{
						TargetMemberName = CM.MemberName;
						break;
					}
				}
				if (ClubSubMasterTargetText.IsValid())
				{
					ClubSubMasterTargetText->SetText(FText::FromString(FString::Printf(
						TEXT("ตั้งค่าสิทธิ์รองหัวหน้า: %s (Flags=0x%02X)"), *TargetMemberName, PendingClubSubMasterFlags)));
				}
				static const TCHAR* SubFlagLabels[6] = {
					TEXT("รับเข้าคลับ"), TEXT("เตะสมาชิก"), TEXT("แก้ประกาศ"),
					TEXT("ตั้งค่า CD"), TEXT("โลโก้คลับ"), TEXT("เข้าร่วม CDM")
				};
				for (int32 f = 0; f < 6; ++f)
				{
					if (ClubSubMasterFlagTexts[f].IsValid())
					{
						const bool bHasFlag = ((PendingClubSubMasterFlags & (1 << f)) != 0);
						ClubSubMasterFlagTexts[f]->SetText(FText::FromString(FString::Printf(
							TEXT("%s %s"), bHasFlag ? TEXT("[✓]") : TEXT("[ ]"), SubFlagLabels[f])));
						ClubSubMasterFlagTexts[f]->SetColorAndOpacity(FSlateColor(bHasFlag ? RxSRGB(155, 255, 175) : FLinearColor::White));
					}
				}
			}
		}
	}

	for (int32 t = 0; t < 2; ++t)
	{
		const bool bSel = (ActiveClubTab == t);
		if (ClubTabBorders[t].IsValid()) ClubTabBorders[t]->SetBorderBackgroundColor(bSel ? RxSRGB(44, 72, 108, 240) : RxSRGB(28, 34, 46, 220));
		if (ClubTabTexts[t].IsValid()) ClubTabTexts[t]->SetColorAndOpacity(FSlateColor(bSel ? RxSRGB(255, 232, 140) : FLinearColor::White));
	}
	if (ClubInfoTabBox.IsValid()) ClubInfoTabBox->SetVisibility(ActiveClubTab == 0 ? EVisibility::Visible : EVisibility::Collapsed);
	if (ClubStorageTabBox.IsValid()) ClubStorageTabBox->SetVisibility(ActiveClubTab == 1 ? EVisibility::Visible : EVisibility::Collapsed);

	for (int32 ch = 0; ch < 5; ++ch)
	{
		const bool bSel = (ActiveClubStorageChannel == ch);
		if (ClubStorageTabBorders[ch].IsValid()) ClubStorageTabBorders[ch]->SetBorderBackgroundColor(bSel ? RxSRGB(46, 76, 112, 240) : RxSRGB(26, 30, 40, 220));
		if (ClubStorageTabTexts[ch].IsValid()) ClubStorageTabTexts[ch]->SetColorAndOpacity(FSlateColor(bSel ? RxSRGB(255, 232, 140) : FLinearColor::White));
	}

	if (ClubStorageGoldText.IsValid())
	{
		const int64 ClubGold = Net ? Net->GetCachedClubStorageMoney() : 0;
		ClubStorageGoldText->SetText(FText::FromString(FString::Printf(TEXT("เงินคลังคลับ: %lld Gold"), ClubGold)));
	}

	if (ClubStorageItemListBox.IsValid())
	{
		ClubStorageItemListBox->ClearChildren();
		const TArray<FRanStorageItemInfo> ClubItems = Net ? Net->GetCachedClubStorageItems(ActiveClubStorageChannel) : TArray<FRanStorageItemInfo>();
		constexpr int32 Cols = 6;
		constexpr int32 Rows = 8;
		constexpr float CellSz = 36.0f;
		for (int32 r = 0; r < Rows; ++r)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 c = 0; c < Cols; ++c)
			{
				const FRanStorageItemInfo* Found = nullptr;
				bool bIsOrigin = false;
				for (const FRanStorageItemInfo& S : ClubItems)
				{
					if (S.Channel != ActiveClubStorageChannel) continue;
					const FIntPoint Sz = Net ? Net->GetItemGridFootprint(S.MainID, S.SubID) : FIntPoint(1, 1);
					if (c >= S.PosX && c < S.PosX + FMath::Max(1, Sz.X) && r >= S.PosY && r < S.PosY + FMath::Max(1, Sz.Y))
					{
						Found = &S;
						bIsOrigin = (c == S.PosX && r == S.PosY);
						break;
					}
				}

				TSharedRef<SWidget> CellWidget = SNullWidget::NullWidget;
				if (Found)
				{
					const FString IName = Net ? Net->GetItemName(Found->MainID, Found->SubID) : FString::Printf(TEXT("(%d,%d)"), Found->MainID, Found->SubID);
					auto IconRes = MakeGridIconInner(Found->MainID, Found->SubID, ClubStorageGridBrushes, IName, !bIsOrigin);
					TSharedRef<SRanQuickSlotCell> SlotW = SNew(SRanQuickSlotCell)
						.Controller(this)
						.SlotKind(ERanQuickSlotKind::StorageItem)
						.SlotIndex(ActiveClubStorageChannel)
						.MainID(Found->MainID).SubID(Found->SubID)
						.PosX(Found->PosX).PosY(Found->PosY)
						.bHasDisguise(Found->DisguiseMainID >= 0)
						.Grade(bIsOrigin ? FMath::Max(Found->cDAMAGE, Found->cDEFENSE) : 0)
						.StackCount(bIsOrigin ? Found->TurnNum : 1)
						.ItemName(IName).IconBrush(IconRes.Value)
						.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubStorageCellClicked, Found->PosX, Found->PosY))
						.OnSlotRightClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubStorageCellRightClicked, ActiveClubStorageChannel, Found->PosX, Found->PosY))
						[
							IconRes.Key
						];
					if (ParityWindows.IsValid())
					{
						FRanInvenItemInfo TmpInven;
						TmpInven.MainID = Found->MainID; TmpInven.SubID = Found->SubID;
						TmpInven.PosX = Found->PosX; TmpInven.PosY = Found->PosY;
						TmpInven.TurnNum = Found->TurnNum;
						TmpInven.DisguiseMainID = Found->DisguiseMainID; TmpInven.DisguiseSubID = Found->DisguiseSubID;
						TmpInven.cDAMAGE = Found->cDAMAGE; TmpInven.cDEFENSE = Found->cDEFENSE;
						TmpInven.cRESIST_FIRE = Found->cRESIST_FIRE; TmpInven.cRESIST_ICE = Found->cRESIST_ICE;
						TmpInven.cRESIST_ELEC = Found->cRESIST_ELEC; TmpInven.cRESIST_POISON = Found->cRESIST_POISON;
						TmpInven.cRESIST_SPIRIT = Found->cRESIST_SPIRIT;
						TmpInven.OptType = Found->OptType; TmpInven.OptValue = Found->OptValue;
						TmpInven.SetItemID = Found->SetItemID;
						SlotW->SetToolTip(ParityWindows->BuildItemToolTip(this, Found->MainID, Found->SubID, &TmpInven));
					}
					else
					{
						SlotW->SetToolTipText(FText::FromString(FString::Printf(TEXT("%s x%d\n[คลิกซ้าย: หยิบ/สลับ | คลิกขวา: หยิบเข้า Hold]"), *IName, Found->TurnNum)));
					}
					CellWidget = SlotW;
				}
				else
				{
					CellWidget = SNew(SRanQuickSlotCell)
						.Controller(this)
						.SlotKind(ERanQuickSlotKind::StorageItem)
						.SlotIndex(ActiveClubStorageChannel)
						.MainID(-1).SubID(-1).PosX(c).PosY(r)
						.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubStorageCellClicked, c, r))
						[
							SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(14, 15, 18, 225))
						];
				}
				Row->AddSlot().AutoWidth().Padding(1.0f)
				[
					SNew(SBox).WidthOverride(CellSz).HeightOverride(CellSz)
					[
						SNew(SBorder).BorderImage(WhiteBrush)
						.BorderBackgroundColor(Found ? RxSRGB(70, 120, 155, 225) : RxSRGB(54, 58, 66, 200))
						.Padding(FMargin(1.0f))[ CellWidget ]
					]
				];
			}
			ClubStorageItemListBox->AddSlot().AutoHeight()[ Row ];
		}
	}

	if (ClubStorageBagQuickListBox.IsValid())
	{
		ClubStorageBagQuickListBox->ClearChildren();
		if (LocalInventory.Num() == 0)
		{
			ClubStorageBagQuickListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีไอเท็มในกระเป๋า)"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 170, 185))) ];
		}
		for (int32 i = 0; i < LocalInventory.Num(); i += 8)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 k = i; k < FMath::Min(i + 8, LocalInventory.Num()); ++k)
			{
				const FRanInvenItemInfo& BagIt = LocalInventory[k];
				const FString IName = Net ? Net->GetItemName(BagIt.MainID, BagIt.SubID) : FString::Printf(TEXT("(%d,%d)"), BagIt.MainID, BagIt.SubID);
				auto IconRes = MakeGridIconInner(BagIt.MainID, BagIt.SubID, ClubStorageGridBrushes, IName, false);
				TSharedRef<SRanQuickSlotCell> BagSlotW = SNew(SRanQuickSlotCell)
					.Controller(this)
					.SlotKind(ERanQuickSlotKind::InventoryItem)
					.SlotIndex(k)
					.MainID(BagIt.MainID).SubID(BagIt.SubID)
					.PosX(BagIt.PosX).PosY(BagIt.PosY)
					.bHasDisguise(BagIt.DisguiseMainID >= 0).Grade(BagIt.GetMaxGrade())
					.StackCount(BagIt.TurnNum).ItemName(IName).IconBrush(IconRes.Value)
					.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubStorageDepositBagItemClicked, BagIt.PosX, BagIt.PosY))
					[
						IconRes.Key
					];
				if (ParityWindows.IsValid())
				{
					BagSlotW->SetToolTip(ParityWindows->BuildItemToolTip(this, BagIt.MainID, BagIt.SubID, &BagIt));
				}
				Row->AddSlot().AutoWidth().Padding(1.0f)
				[
					SNew(SBox).WidthOverride(34.0f).HeightOverride(34.0f)
					[
						SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(54, 58, 66, 200)).Padding(FMargin(1.0f))[ BagSlotW ]
					]
				];
			}
			ClubStorageBagQuickListBox->AddSlot().AutoHeight()[ Row ];
		}
	}

	if (ClubAllianceListBox.IsValid())
	{
		ClubAllianceListBox->ClearChildren();
		const TArray<FRanClubAllianceEntry> Alliances = bPhaseBMockActive ? PhaseBMockAlliances : (Net ? Net->GetCachedClubAlliances() : TArray<FRanClubAllianceEntry>());
		if (Alliances.Num() == 0)
		{
			ClubAllianceListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีคลับพันธมิตร)"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 170, 185))) ];
		}
		for (const FRanClubAllianceEntry& A : Alliances)
		{
			ClubAllianceListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("• %s"), *A.ClubName))).ColorAndOpacity(FSlateColor(RxSRGB(155, 235, 255))) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRowBtn(TEXT("เตะพันธมิตร"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubAllianceKickClicked, A.ClubID)) ]
			];
		}
	}
}

void ARanPlayerController::RefreshPartyOverlayHUD()
{
	if (!PartyOverlayListBox.IsValid()) return;
	PartyOverlayListBox->ClearChildren();
	const FSlateFontInfo TinyFont = GetThaiFont(8);
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (Net && Net->GetActivePartyID() > 0)
	{
		ActivePartyID = Net->GetActivePartyID();
	}
	const int32 MasterID = Net ? Net->GetPartyMasterID() : 0;
	const bool bAmIMaster = (MasterID > 0 && MasterID == CurrentGaeaID);

	TArray<FRanPartyMemberInfo> DisplayMembers;
	if (Net && Net->GetCachedPartyMembers().Num() > 0)
	{
		DisplayMembers = Net->GetCachedPartyMembers();
		PartyMembers.Empty();
		for (const FRanPartyMemberInfo& M : DisplayMembers)
		{
			PartyMembers.Add(M.GaeaID, M);
		}
	}
	else
	{
		for (const auto& Pair : PartyMembers)
		{
			DisplayMembers.Add(Pair.Value);
		}
	}

	for (const FRanPartyMemberInfo& M : DisplayMembers)
	{
		const float HpPct = FMath::Clamp(static_cast<float>(M.HP) / FMath::Max(1.0f, static_cast<float>(M.MaxHP)), 0.0f, 1.0f);
		const float MpPct = FMath::Clamp(static_cast<float>(M.MP) / FMath::Max(1.0f, static_cast<float>(M.MaxMP)), 0.0f, 1.0f);
		const bool bIsLeader = (M.GaeaID == MasterID);
		const FString Label = M.MemberName.IsEmpty()
			? FString::Printf(TEXT("%sผู้เล่น #%d (Lv.%d)"), bIsLeader ? TEXT("★ ") : TEXT(""), M.GaeaID, M.Level)
			: FString::Printf(TEXT("%s%s (Lv.%d)"), bIsLeader ? TEXT("★ ") : TEXT(""), *M.MemberName, M.Level);

		TSharedRef<SHorizontalBox> RowHeader = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(TinyFont)
				.Text(FText::FromString(FString::Printf(TEXT("%s  HP %d/%d"), *Label, M.HP, M.MaxHP)))
				.ColorAndOpacity(FSlateColor(bIsLeader ? RxSRGB(255, 224, 120) : FLinearColor::White))
			];

		if (bAmIMaster && M.GaeaID != CurrentGaeaID)
		{
			RowHeader->AddSlot().AutoWidth().Padding(2, 0)
			[
				SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(4, 1))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnPartyTransferLeaderClicked, M.GaeaID))
				[
					SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ตั้งหัวหน้า"))).ColorAndOpacity(FSlateColor(RxSRGB(255, 224, 120)))
				]
			];
			RowHeader->AddSlot().AutoWidth()
			[
				SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(4, 1))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnPartyKickMemberClicked, M.GaeaID))
				[
					SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เตะ"))).ColorAndOpacity(FSlateColor(RxSRGB(255, 145, 145)))
				]
			];
		}

		PartyOverlayListBox->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ RowHeader ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)
			[
				SNew(SBox).HeightOverride(6.0f)[ SNew(SProgressBar).Style(&HPBarStyle).Percent(HpPct) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)
			[
				SNew(SBox).HeightOverride(4.0f)[ SNew(SProgressBar).Style(&MPBarStyle).Percent(MpPct) ]
			]
		];
	}
	RefreshPhaseRXVisibility();
}

void ARanPlayerController::HandlePartyMemberUpdated(const FRanPartyMemberInfo& Member)
{
	FRanPartyMemberInfo& Entry = PartyMembers.FindOrAdd(Member.GaeaID);
	Entry.GaeaID = Member.GaeaID;
	if (!Member.MemberName.IsEmpty()) Entry.MemberName = Member.MemberName;
	if (Member.Level > 0) Entry.Level = Member.Level;
	Entry.HP = Member.HP;
	Entry.MaxHP = FMath::Max(1, Member.MaxHP);
	Entry.MP = Member.MP;
	Entry.MaxMP = FMath::Max(1, Member.MaxMP);
	RefreshPartyOverlayHUD();
	if (ActiveSocialMode == 1) RefreshSocialWindowUI();
	if (ParityWindows.IsValid() && ParityWindows->IsPartyWindowOpen()) ParityWindows->RefreshPartyWindow(this);
}

void ARanPlayerController::HandlePartyMemberRemoved(int32 MemberGaeaID)
{
	PartyMembers.Remove(MemberGaeaID);
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (MemberGaeaID == CurrentGaeaID || (Net && MemberGaeaID == static_cast<int32>(Net->GetLocalGaeaID())))
	{
		PartyMembers.Empty();
		ActivePartyID = 0;
		bHasPendingPartyInvite = false;
		PendingPartyID = 0;
		PendingPartyMasterID = 0;
	}
	RefreshPartyOverlayHUD();
	if (ActiveSocialMode == 1) RefreshSocialWindowUI();
	if (ParityWindows.IsValid() && ParityWindows->IsPartyWindowOpen()) ParityWindows->RefreshPartyWindow(this);
}

void ARanPlayerController::HandlePartyDissolved()
{
	PartyMembers.Empty();
	ActivePartyID = 0;
	bHasPendingPartyInvite = false;
	PendingPartyID = 0;
	PendingPartyMasterID = 0;
	RefreshPartyOverlayHUD();
	if (ActiveSocialMode == 1) RefreshSocialWindowUI();
	if (ParityWindows.IsValid() && ParityWindows->IsPartyWindowOpen()) ParityWindows->RefreshPartyWindow(this);
}

void ARanPlayerController::HandleStorageItemReceived(const FRanStorageItemInfo& StorageItem)
{
	bool bUpdated = false;
	for (FRanStorageItemInfo& Existing : StorageItems)
	{
		if (Existing.Channel == StorageItem.Channel && Existing.PosX == StorageItem.PosX && Existing.PosY == StorageItem.PosY)
		{
			Existing = StorageItem;
			bUpdated = true;
			break;
		}
	}
	if (!bUpdated) StorageItems.Add(StorageItem);
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleStorageMoneyUpdated(int64 StorageGold)
{
	StorageGoldAmount = StorageGold;
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleStorageListUpdated(int32 Channel, const TArray<FRanStorageItemInfo>& Items)
{
	StorageItems.RemoveAll([Channel](const FRanStorageItemInfo& Entry) { return Entry.Channel == Channel; });
	StorageItems.Append(Items);
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleStorageItemRemoved(int32 Channel, int32 PosX, int32 PosY)
{
	StorageItems.RemoveAll([Channel, PosX, PosY](const FRanStorageItemInfo& Entry)
	{
		return Entry.Channel == Channel && Entry.PosX == PosX && Entry.PosY == PosY;
	});
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleStorageOpenFeedback(int32 FeedbackCode, int32 PosX, int32 PosY)
{
	if (FeedbackCode == 0 || FeedbackCode == 1)
	{
		bStorageOpen = true;
		RefreshPhase3EconomyUI();
		RefreshUIState();
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[Locker] StorageOpenFeedback Code=%d"), FeedbackCode);
		ShowSoftBanner(3, TEXT("คลังเก็บของ (Locker)"), TEXT("ไม่สามารถเปิดคลังเก็บของได้ในขณะนี้"), 2.5f);
	}
}

void ARanPlayerController::HandlePMarketStateChanged(int32 SellerGaeaID, bool bOpen, const FString& StallTitle)
{
	if (bOpen)
	{
		NearbyPMarketStalls.Add(SellerGaeaID, StallTitle.IsEmpty() ? TEXT("ร้านตั้งแผง") : StallTitle);
	}
	else
	{
		NearbyPMarketStalls.Remove(SellerGaeaID);
		if (ActiveInspectSellerID == SellerGaeaID)
		{
			ActiveBrowsePMarketItems.Empty();
			ActiveInspectSellerID = 0;
		}
		if (SellerGaeaID == CurrentGaeaID)
		{
			bPrivateMarketOpen = false;
			MyStallItems.Empty();
		}
	}
	if (RemotePlayerManager.IsValid())
	{
		RemotePlayerManager->HandlePMarketStateChanged(this, SellerGaeaID, bOpen, StallTitle);
	}
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandlePMarketItemReceived(const FRanPMarketItemInfo& MarketItem)
{
	bool bUpdated = false;
	for (FRanPMarketItemInfo& Existing : ActiveBrowsePMarketItems)
	{
		if (Existing.SellerGaeaID == MarketItem.SellerGaeaID && Existing.SaleX == MarketItem.SaleX && Existing.SaleY == MarketItem.SaleY)
		{
			Existing = MarketItem;
			bUpdated = true;
			break;
		}
	}
	if (!bUpdated)
	{
		ActiveBrowsePMarketItems.Add(MarketItem);
	}
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandlePMarketFeedback(int32 MsgType, int32 FeedbackCode, const FString& Info)
{
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT PMARKET_FB MsgType=%d FeedbackCode=%d Info='%s'"), MsgType, FeedbackCode, *Info));
	constexpr int32 PMarketRegItemFb = 3705;
	constexpr int32 PMarketDisItemFb = 3707;
	constexpr int32 PMarketOpenFb = 3709;
	constexpr int32 PMarketBuyFb = 3715;
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (MsgType == PMarketOpenFb)
	{
		bPrivateMarketOpen = (FeedbackCode == 1);
		if (bPrivateMarketOpen)
		{
			ShowSoftBanner(0, TEXT("เปิดร้านตลาดปลอดภาษีแล้ว"), Info, 2.4f);
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("[Market] OpenStall failed FB=%d"), FeedbackCode);
			ShowSoftBanner(3, TEXT("ไม่สามารถเปิดร้านได้"), TEXT("กรุณาตรวจสอบตำแหน่งหรือสถานะร้านค้า"), 2.5f);
		}
	}
	else if (MsgType == PMarketRegItemFb)
	{
		if (FeedbackCode == 1)
		{
			FString XStr, YStr;
			int32 SaleX = 0, SaleY = 0;
			if (Info.Split(TEXT(","), &XStr, &YStr))
			{
				SaleX = FCString::Atoi(*XStr);
				SaleY = FCString::Atoi(*YStr);
			}
			for (const FRanInvenItemInfo& It : LocalInventory)
			{
				if (It.PosX == PendingPMarketInvenX && It.PosY == PendingPMarketInvenY)
				{
					FRanPMarketItemInfo M;
					M.SellerGaeaID = CurrentGaeaID;
					M.SaleX = SaleX;
					M.SaleY = SaleY;
					M.InvenPosX = PendingPMarketInvenX;
					M.InvenPosY = PendingPMarketInvenY;
					M.MainID = It.MainID;
					M.SubID = It.SubID;
					M.TurnNum = FMath::Clamp(PendingPMarketQty, 1, FMath::Max(1, It.TurnNum));
					M.Price = PendingPMarketPrice;
					M.DisguiseMainID = It.DisguiseMainID;
					M.DisguiseSubID = It.DisguiseSubID;
					M.cDAMAGE = It.cDAMAGE;
					M.cDEFENSE = It.cDEFENSE;
					M.cRESIST_FIRE = It.cRESIST_FIRE;
					M.cRESIST_ICE = It.cRESIST_ICE;
					M.cRESIST_ELEC = It.cRESIST_ELEC;
					M.cRESIST_POISON = It.cRESIST_POISON;
					M.cRESIST_SPIRIT = It.cRESIST_SPIRIT;
					M.OptType = It.OptType;
					M.OptValue = It.OptValue;
					M.SetItemID = It.SetItemID;
					MyStallItems.Add(M);
					break;
				}
			}
			AppendChatLine(FString::Printf(TEXT("[Market] วางขายสินค้าเรียบร้อยที่ช่อง (%d,%d)"), SaleX, SaleY), 6);
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("[Market] RegItem failed Feedback=%d"), FeedbackCode);
			ShowSoftBanner(3, TEXT("วางขายสินค้าไม่สำเร็จ"), TEXT("ไม่สามารถวางขายไอเท็มนี้ได้"), 2.3f);
		}
	}
	else if (MsgType == PMarketDisItemFb)
	{
		FString XStr, YStr;
		if (Info.Split(TEXT(","), &XStr, &YStr))
		{
			const int32 SaleX = FCString::Atoi(*XStr);
			const int32 SaleY = FCString::Atoi(*YStr);
			MyStallItems.RemoveAll([SaleX, SaleY](const FRanPMarketItemInfo& Entry)
			{
				return Entry.SaleX == SaleX && Entry.SaleY == SaleY;
			});
			AppendChatLine(FString::Printf(TEXT("[Market] ถอดสินค้าออกจากช่อง (%d,%d) แล้ว"), SaleX, SaleY), 6);
		}
	}
	else if (MsgType == PMarketBuyFb)
	{
		const bool bOk = (FeedbackCode == 1);
		UE_LOG(LogTemp, Log, TEXT("[Market] BuyFb Ok=%d FB=%d Info=%s"), bOk ? 1 : 0, FeedbackCode, *Info);
		ShowSoftBanner(bOk ? 0 : 3, TEXT("ซื้อสินค้าตลาดปลอดภาษี"),
			bOk ? FString::Printf(TEXT("ซื้อสำเร็จ (%s)"), *Info) : TEXT("ไม่สามารถซื้อสินค้าได้"), 2.5f);
	}
	(void)Net;
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandlePMarketItemUpdated(int32 SellerGaeaID, int32 SaleX, int32 SaleY, int32 RemainNum, bool bSold)
{
	auto UpdateArray = [&](TArray<FRanPMarketItemInfo>& Arr)
	{
		for (int32 i = Arr.Num() - 1; i >= 0; --i)
		{
			if (Arr[i].SaleX == SaleX && Arr[i].SaleY == SaleY && (Arr[i].SellerGaeaID == SellerGaeaID || Arr[i].SellerGaeaID == 0))
			{
				Arr[i].TurnNum = RemainNum;
				Arr[i].bSold = bSold || (RemainNum <= 0);
				if (Arr[i].bSold)
				{
					Arr.RemoveAt(i);
				}
			}
		}
	};
	if (SellerGaeaID == CurrentGaeaID)
	{
		UpdateArray(MyStallItems);
	}
	if (SellerGaeaID == ActiveInspectSellerID)
	{
		UpdateArray(ActiveBrowsePMarketItems);
	}
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::InspectRemotePMarket(int32 SellerGaeaID)
{
	bPMarketWindowOpen = true;
	OnPMarketInspectSellerClicked(SellerGaeaID);
	RefreshUIState();
}

void ARanPlayerController::HandleTradeAnswerFeedback(int32 TargetGaeaID, int32 FeedbackCode)
{
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT TRADE_FB TargetGaeaID=%d FeedbackCode=%d"), TargetGaeaID, FeedbackCode));
	if (FeedbackCode == 0) // EMTRADE_OK
	{
		ActiveTradePartnerGaeaID = TargetGaeaID;
		if (const FSyncedEntity* Found = SpawnedPlayers.Find(TargetGaeaID))
		{
			ActiveTradePartnerName = Found->DisplayName;
		}
		else if (ActiveTradePartnerName.IsEmpty())
		{
			ActiveTradePartnerName = FString::Printf(TEXT("ผู้เล่น #%d"), TargetGaeaID);
		}
		MyTradeOfferSlots.Empty();
		PartnerTradeOfferSlots.Empty();
		MyTradeOfferLabels.Empty();
		PartnerTradeOfferLabels.Empty();
		MyTradeGold = 0;
		PartnerTradeGold = 0;
		bMyTradeLocked = false;
		bPartnerTradeLocked = false;
		bMyTradeAgreed = false;
		bPartnerTradeAgreed = false;
		ToggleTradeWindow(true);
		ShowSoftBanner(0, TEXT("เริ่มการแลกเปลี่ยน 2 ฝั่ง"), ActiveTradePartnerName, 2.2f);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[Trade] TradeAnswerFeedback failed Feedback=%d"), FeedbackCode);
		ToggleTradeWindow(false);
		ShowSoftBanner(3, TEXT("การแลกเปลี่ยนถูกปฏิเสธ/ไม่สำเร็จ"), TEXT("อีกฝ่ายปฏิเสธหรือไม่สามารถแลกเปลี่ยนได้"), 2.5f);
	}
}

void ARanPlayerController::HandleTradeItemRemoved(int32 OwnerGaeaID, int32 TradePosX, int32 TradePosY)
{
	auto RemoveSlot = [TradePosX, TradePosY](TArray<FTradeOfferSlot>& Slots)
	{
		Slots.RemoveAll([TradePosX, TradePosY](const FTradeOfferSlot& S)
		{
			return S.PosX == TradePosX && S.PosY == TradePosY;
		});
	};
	if (OwnerGaeaID == CurrentGaeaID)
	{
		RemoveSlot(MyTradeOfferSlots);
	}
	else
	{
		RemoveSlot(PartnerTradeOfferSlots);
	}
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleTradeStateUpdated(int32 EventType, int64 Value, int32 Param1, int32 Param2)
{
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT TRADE_STATE EventType=%d Value=%lld Param1=%d Param2=%d"), EventType, Value, Param1, Param2));
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (EventType == 1)
	{
		if (Param1 == CurrentGaeaID) MyTradeGold = Value;
		else PartnerTradeGold = Value;
	}
	else if (EventType == 2)
	{
		const bool bLocked = (Value != 0);
		if (Param1 == CurrentGaeaID) bMyTradeLocked = bLocked;
		else bPartnerTradeLocked = bLocked;
	}
	else if (EventType == 3)
	{
		const bool bAgreed = (Value != 0);
		if (Param1 == CurrentGaeaID) bMyTradeAgreed = bAgreed;
		else bPartnerTradeAgreed = bAgreed;
	}
	else if (EventType == 4)
	{
		PlayRanSfx(TEXT("SFX_Ran_Trade_OK"), 0.80f);
		ShowSoftBanner(0, TEXT("แลกเปลี่ยนสำเร็จ!"), TEXT("ได้รับไอเท็มและเงินเรียบร้อยแล้ว"), 3.0f);
		ToggleTradeWindow(false);
		MyTradeOfferSlots.Empty();
		PartnerTradeOfferSlots.Empty();
		MyTradeOfferLabels.Empty();
		PartnerTradeOfferLabels.Empty();
		MyTradeGold = 0;
		PartnerTradeGold = 0;
		bMyTradeLocked = bPartnerTradeLocked = bMyTradeAgreed = bPartnerTradeAgreed = false;
		return;
	}
	else if (EventType == 5)
	{
		ShowSoftBanner(3, TEXT("ยกเลิกการแลกเปลี่ยน"), TEXT("คู่ค้ายกเลิกการแลกเปลี่ยนแล้ว"), 2.5f);
		ToggleTradeWindow(false);
		MyTradeOfferSlots.Empty();
		PartnerTradeOfferSlots.Empty();
		MyTradeGold = 0;
		PartnerTradeGold = 0;
		bMyTradeLocked = bPartnerTradeLocked = bMyTradeAgreed = bPartnerTradeAgreed = false;
		return;
	}
	else if (EventType == 6)
	{
		const int32 OwnerGaeaID = static_cast<int32>((Value >> 32) & 0xFFFFFFFFLL);
		const int32 TX = static_cast<int32>((Value >> 16) & 0xFFFFLL);
		const int32 TY = static_cast<int32>(Value & 0xFFFFLL);
		const FString IName = Net ? Net->GetItemName(Param1, Param2) : FString::Printf(TEXT("Item(%d,%d)"), Param1, Param2);

		const FIntPoint Footprint = Net ? Net->GetItemGridFootprint(Param1, Param2) : FIntPoint(1, 1);
		FTradeOfferSlot Slot;
		Slot.PosX = TX;
		Slot.PosY = TY;
		Slot.SizeX = FMath::Max(1, Footprint.X);
		Slot.SizeY = FMath::Max(1, Footprint.Y);
		Slot.MainID = Param1;
		Slot.SubID = Param2;
		Slot.Label = IName;
		if (Net)
		{
			const FRanInvenItemInfo& Reg = Net->GetLastTradeRegistItem();
			if (Reg.MainID == Param1 && Reg.SubID == Param2)
			{
				Slot.TurnNum = FMath::Max(1, Reg.TurnNum);
				Slot.Grade = Reg.GetMaxGrade();
				Slot.DisguiseMainID = Reg.DisguiseMainID;
				Slot.DisguiseSubID = Reg.DisguiseSubID;
				Slot.Damage = Reg.cDAMAGE;
				Slot.Defense = Reg.cDEFENSE;
				Slot.ResistFire = Reg.cRESIST_FIRE;
				Slot.ResistIce = Reg.cRESIST_ICE;
				Slot.ResistElec = Reg.cRESIST_ELEC;
				Slot.ResistPoison = Reg.cRESIST_POISON;
				Slot.ResistSpirit = Reg.cRESIST_SPIRIT;
				Slot.OptType = Reg.OptType;
				Slot.OptValue = Reg.OptValue;
				Slot.SetItemID = Reg.SetItemID;
			}
		}

		TArray<FTradeOfferSlot>& TargetArr = (OwnerGaeaID == CurrentGaeaID) ? MyTradeOfferSlots : PartnerTradeOfferSlots;
		TargetArr.RemoveAll([TX, TY](const FTradeOfferSlot& Existing) { return Existing.PosX == TX && Existing.PosY == TY; });
		TargetArr.Add(Slot);
	}
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleTradeItemRegist(int32 OwnerGaeaID, bool bIsMine, const FRanInvenItemInfo& TradeItem)
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FString IName = Net ? Net->GetItemName(TradeItem.MainID, TradeItem.SubID) : FString::Printf(TEXT("Item(%d,%d)"), TradeItem.MainID, TradeItem.SubID);
	const FIntPoint Footprint = Net ? Net->GetItemGridFootprint(TradeItem.MainID, TradeItem.SubID) : FIntPoint(1, 1);

	FTradeOfferSlot Slot;
	Slot.PosX = TradeItem.PosX;
	Slot.PosY = TradeItem.PosY;
	Slot.SizeX = FMath::Max(1, Footprint.X);
	Slot.SizeY = FMath::Max(1, Footprint.Y);
	Slot.MainID = TradeItem.MainID;
	Slot.SubID = TradeItem.SubID;
	Slot.TurnNum = FMath::Max(1, TradeItem.TurnNum);
	Slot.Grade = TradeItem.GetMaxGrade();
	Slot.DisguiseMainID = TradeItem.DisguiseMainID;
	Slot.DisguiseSubID = TradeItem.DisguiseSubID;
	Slot.Damage = TradeItem.cDAMAGE;
	Slot.Defense = TradeItem.cDEFENSE;
	Slot.ResistFire = TradeItem.cRESIST_FIRE;
	Slot.ResistIce = TradeItem.cRESIST_ICE;
	Slot.ResistElec = TradeItem.cRESIST_ELEC;
	Slot.ResistPoison = TradeItem.cRESIST_POISON;
	Slot.ResistSpirit = TradeItem.cRESIST_SPIRIT;
	Slot.OptType = TradeItem.OptType;
	Slot.OptValue = TradeItem.OptValue;
	Slot.SetItemID = TradeItem.SetItemID;
	Slot.Label = IName;

	TArray<FTradeOfferSlot>& TargetArr = (bIsMine || OwnerGaeaID == CurrentGaeaID) ? MyTradeOfferSlots : PartnerTradeOfferSlots;
	TargetArr.RemoveAll([&](const FTradeOfferSlot& Existing) { return Existing.PosX == Slot.PosX && Existing.PosY == Slot.PosY; });
	TargetArr.Add(Slot);
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleClubInfoReceived(const FRanClubInfo& ClubInfo)
{
	LocalClubInfo = ClubInfo;
	if (ClubNoticeInputBox.IsValid() && !ClubInfo.Notice.IsEmpty())
	{
		ClubNoticeInputBox->SetText(FText::FromString(ClubInfo.Notice));
	}
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (ClubInfo.ClubID > 0)
		{
			FRanClubEmblemManager::Get().GetOrRequestEmblemBrush(ClubInfo.ClubID, ClubInfo.MarkVer, Net);
		}
	}
	RefreshLocalPlayerNameplate();
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandlePartyOptionsUpdated(int32 PartyID, int32 GetItemRule, int32 GetMoneyRule, bool bPrivateParty)
{
	ActivePartyID = PartyID;
	ActivePartyGetItemRule = GetItemRule;
	ActivePartyGetMoneyRule = GetMoneyRule;
	bActivePartyPrivate = bPrivateParty;
	RefreshPartyOverlayHUD();
	if (ParityWindows.IsValid() && ParityWindows->IsPartyWindowOpen()) ParityWindows->RefreshPartyWindow(this);
}

void ARanPlayerController::HandlePartyMasterChanged(int32 PartyID, int32 NewMasterID)
{
	ActivePartyID = PartyID;
	FString MasterLabel = TEXT("สมาชิกปาร์ตี้");
	if (const FRanPartyMemberInfo* Found = PartyMembers.Find(NewMasterID))
	{
		if (!Found->MemberName.IsEmpty())
		{
			MasterLabel = Found->MemberName;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[Party] New Master: %s (GaeaID=%d)"), *MasterLabel, NewMasterID);
	AppendChatLine(FString::Printf(TEXT("[Party] หัวหน้าปาร์ตี้คนใหม่: %s"), *MasterLabel), 2);
	RefreshPartyOverlayHUD();
	if (ParityWindows.IsValid() && ParityWindows->IsPartyWindowOpen()) ParityWindows->RefreshPartyWindow(this);
}

void ARanPlayerController::HandleClubInviteReceived(int32 MasterGaeaID, const FString& ClubName, const FString& MasterName)
{
	PendingClubInviteMasterID = MasterGaeaID;
	PendingClubInviteName = ClubName;
	PendingClubInviteMasterName = MasterName;
	bClubFullWindowOpen = true;
	AppendChatLine(FString::Printf(TEXT("[Club] ได้รับคำเชิญเข้าคลับ '%s' จาก %s"), *ClubName, *MasterName), 3);
	ShowSoftBanner(2, TEXT("คำเชิญเข้าคลับ (Club Invite)"), FString::Printf(TEXT("%s (%s)"), *ClubName, *MasterName), 3.0f);
	RefreshPhase3EconomyUI();
	RefreshUIState();
}

void ARanPlayerController::HandleClubMembersUpdated(const TArray<FRanClubMemberInfo>& Members)
{
	CachedClubMembersList = Members;
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleClubNoticeUpdated(int32 FeedbackCode, const FString& Notice)
{
	if (FeedbackCode == 0 || FeedbackCode == 1)
	{
		LocalClubInfo.Notice = Notice;
		if (ClubNoticeInputBox.IsValid())
		{
			ClubNoticeInputBox->SetText(FText::FromString(Notice));
		}
		AppendChatLine(FString::Printf(TEXT("[Club] ประกาศคลับอัปเดตแล้ว: %s"), *Notice), 3);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[Club] Notice update failed Feedback=%d"), FeedbackCode);
		ShowSoftBanner(3, TEXT("แก้ไขประกาศคลับไม่สำเร็จ"), TEXT("คุณไม่มีสิทธิ์หรือข้อความไม่ถูกต้อง"), 2.5f);
	}
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleClubMarkReceived(int32 ClubID, int32 MarkVer, const TArray<uint8>& MarkPixelsBGRA)
{
	if (FRanClubEmblemManager::Get().OnClubMarkReceived(ClubID, MarkVer, MarkPixelsBGRA))
	{
		if (RemotePlayerManager.IsValid())
		{
			RemotePlayerManager->RefreshClubEmblems(this, ClubID);
		}
		RefreshLocalPlayerNameplate();
		RefreshPhase3EconomyUI();
	}
}

void ARanPlayerController::HandleRemoteClubUpdated(int32 GaeaID, int32 ClubID, int32 MarkVer, const FString& NickName)
{
	if (RemotePlayerManager.IsValid())
	{
		RemotePlayerManager->HandleRemoteClubUpdated(this, GaeaID, ClubID, MarkVer, NickName);
	}
	if (GaeaID == CurrentGaeaID)
	{
		LocalClubInfo.ClubID = ClubID;
		LocalClubInfo.MarkVer = MarkVer;
		RefreshLocalPlayerNameplate();
		RefreshPhase3EconomyUI();
	}
}

void ARanPlayerController::HandleLocalVehicleChanged(bool bActive, int32 InVehicleType, int32 FeedbackCode)
{
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		FString VehAsset;
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			FRanPutOnItemInfo VehEq;
			if (Net->GetEquippedPutOnItem(13, VehEq) && VehEq.IsValid())
			{
				VehAsset = Net->GetItemCpsAsset(VehEq.MainID, VehEq.SubID);
			}
		}
		RanChar->SetVehicleStateFromServer(bActive, InVehicleType, VehAsset);
	}
	if (FeedbackCode > 1)
	{
		UE_LOG(LogTemp, Log, TEXT("[Vehicle] Server FB=%d (Active=%d Type=%d)"), FeedbackCode, bActive ? 1 : 0, InVehicleType);
		AppendChatLine(TEXT("[Vehicle] ไม่สามารถใช้งานพาหนะในพื้นที่นี้ได้"), 6);
	}
}

void ARanPlayerController::HandlePetStateChanged(bool bActive, int32 PetGUID, int32 PetID, int32 PetType, int32 FeedbackCode)
{
	if (WarAndPetHelper.IsValid())
	{
		WarAndPetHelper->HandlePetStateChanged(this, bActive, PetGUID, PetID, PetType, FeedbackCode);
	}
}

void ARanPlayerController::HandlePetRightOfItem(int32 FeedbackCode, bool bIsSkillB)
{
	if (WarAndPetHelper.IsValid())
	{
		WarAndPetHelper->HandlePetRightOfItem(this, FeedbackCode, bIsSkillB);
	}
}

void ARanPlayerController::HandleTyrannyStateChanged(const FRanTyrannyStateInfo& StateInfo)
{
	if (WarAndPetHelper.IsValid())
	{
		WarAndPetHelper->HandleTyrannyStateChanged(this, StateInfo);
	}
}

void ARanPlayerController::HandleTyrannyRegisterFeedback(int32 MsgType, int32 FeedbackCode)
{
	if (WarAndPetHelper.IsValid())
	{
		WarAndPetHelper->HandleTyrannyRegisterFeedback(this, MsgType, FeedbackCode);
	}
}

void ARanPlayerController::HandleTyrannyTowerUpdated(int32 TowerIndex, int32 OwnerSchool, int32 OwnerClubID)
{
	if (WarAndPetHelper.IsValid())
	{
		WarAndPetHelper->HandleTyrannyTowerUpdated(this, TowerIndex, OwnerSchool, OwnerClubID);
	}
}

void ARanPlayerController::HandleTyrannyRankingUpdated()
{
	if (WarAndPetHelper.IsValid())
	{
		WarAndPetHelper->HandleTyrannyRankingUpdated(this);
	}
}

void ARanPlayerController::HandleClubWarRankingUpdated()
{
	if (WarAndPetHelper.IsValid())
	{
		WarAndPetHelper->HandleClubWarRankingUpdated(this);
	}
}

void ARanPlayerController::RefreshLocalPlayerNameplate()
{
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		const FRanClubInfo Club = (Net && Net->GetActiveClubInfo().ClubID > 0) ? Net->GetActiveClubInfo() : LocalClubInfo;
		RanChar->UpdateLocalNameplate(
			LocalCharProfile.CharName,
			Club.ClubID,
			Club.MarkVer,
			Net,
			UIPhase == 2,
			LocalCharProfile.MMR,
			LocalCharProfile.bRankName,
			LocalCharProfile.bRankMark);
	}
}

FReply ARanPlayerController::OnPMarketRegisterFirstBagItem()
{
	if (LocalInventory.Num() > 0) return OnPMarketRegisterBagItem(LocalInventory[0].PosX, LocalInventory[0].PosY);
	return FReply::Handled();
}

void ARanPlayerController::OpenPMarketRegModal(int32 PosX, int32 PosY)
{
	if (bPrivateMarketOpen)
	{
		ShowSoftBanner(3, TEXT("ร้านกำลังเปิดอยู่"), TEXT("กรุณาปิดร้านก่อนวางขายสินค้าเพิ่มเติม"), 2.2f);
		return;
	}
	PendingModalPMarketX = PosX;
	PendingModalPMarketY = PosY;
	PendingModalPMarketMaxQty = 1;
	FString IName = TEXT("ไอเท็ม");
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		for (const FRanInvenItemInfo& It : LocalInventory)
		{
			if (It.PosX == PosX && It.PosY == PosY)
			{
				PendingModalPMarketMaxQty = FMath::Max(1, It.TurnNum);
				IName = Net->GetItemName(It.MainID, It.SubID);
				break;
			}
		}
	}
	bPMarketPriceModalOpen = true;
	if (PMarketPriceModalTitleText.IsValid())
	{
		PMarketPriceModalTitleText->SetText(FText::FromString(FString::Printf(TEXT("วางขาย '%s' (มี %d ชิ้น)"), *IName, PendingModalPMarketMaxQty)));
	}
	if (PMarketModalPriceInputBox.IsValid()) PMarketModalPriceInputBox->SetText(FText::FromString(TEXT("10000")));
	if (PMarketModalQtyInputBox.IsValid()) PMarketModalQtyInputBox->SetText(FText::FromString(TEXT("1")));
	RefreshUIState();
}

FReply ARanPlayerController::OnPMarketRegModalConfirmClicked()
{
	const int64 Price = PMarketModalPriceInputBox.IsValid() ? FCString::Atoi64(*PMarketModalPriceInputBox->GetText().ToString()) : 0;
	const int32 Qty = PMarketModalQtyInputBox.IsValid() ? FCString::Atoi(*PMarketModalQtyInputBox->GetText().ToString()) : 1;
	if (Price <= 0 || Qty < 1 || Qty > PendingModalPMarketMaxQty)
	{
		ShowSoftBanner(3, TEXT("ข้อมูลไม่ถูกต้อง"), FString::Printf(TEXT("ราคาต้อง > 0 และจำนวนต้องอยู่ระหว่าง 1..%d"), PendingModalPMarketMaxQty), 2.4f);
		return FReply::Handled();
	}
	bPMarketPriceModalOpen = false;
	PendingPMarketInvenX = PendingModalPMarketX;
	PendingPMarketInvenY = PendingModalPMarketY;
	PendingPMarketPrice = Price;
	PendingPMarketQty = Qty;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendPrivateMarketRegItem(PendingModalPMarketX, PendingModalPMarketY, Price, Qty);
	}
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnPMarketRegModalCancelClicked()
{
	bPMarketPriceModalOpen = false;
	RefreshUIState();
	return FReply::Handled();
}

void ARanPlayerController::OpenPMarketBuyModal(int32 SellerGaeaID, int32 SaleX, int32 SaleY)
{
	for (const FRanPMarketItemInfo& B : ActiveBrowsePMarketItems)
	{
		if (B.SellerGaeaID == SellerGaeaID && B.SaleX == SaleX && B.SaleY == SaleY && !B.bSold && B.TurnNum > 0)
		{
			PendingBuySellerID = SellerGaeaID;
			PendingBuySaleX = SaleX;
			PendingBuySaleY = SaleY;
			PendingBuyMaxQty = B.TurnNum;
			PendingBuyUnitPrice = B.Price;
			bPMarketBuyConfirmOpen = true;
			URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
			const FString IName = Net ? Net->GetItemName(B.MainID, B.SubID) : TEXT("สินค้า");
			if (PMarketBuyConfirmText.IsValid())
			{
				PMarketBuyConfirmText->SetText(FText::FromString(FString::Printf(
					TEXT("ซื้อ '%s'\nราคา: %lld Gold / ชิ้น (คงเหลือ %d ชิ้น)"), *IName, B.Price, B.TurnNum)));
			}
			if (PMarketBuyQtyInputBox.IsValid()) PMarketBuyQtyInputBox->SetText(FText::FromString(TEXT("1")));
			RefreshUIState();
			return;
		}
	}
}

FReply ARanPlayerController::OnPMarketBuyModalConfirmClicked()
{
	const int32 Qty = PMarketBuyQtyInputBox.IsValid() ? FCString::Atoi(*PMarketBuyQtyInputBox->GetText().ToString()) : 1;
	const int64 TotalCost = static_cast<int64>(Qty) * PendingBuyUnitPrice;
	if (Qty < 1 || Qty > PendingBuyMaxQty)
	{
		ShowSoftBanner(3, TEXT("จำนวนไม่ถูกต้อง"), FString::Printf(TEXT("ระบุจำนวนระหว่าง 1..%d"), PendingBuyMaxQty), 2.3f);
		return FReply::Handled();
	}
	if (LocalMoney < TotalCost)
	{
		ShowSoftBanner(3, TEXT("เงินไม่เพียงพอ"), FString::Printf(TEXT("ต้องการ %lld Gold (มี %lld Gold)"), TotalCost, LocalMoney), 2.5f);
		return FReply::Handled();
	}
	bPMarketBuyConfirmOpen = false;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendPrivateMarketBuy(PendingBuySellerID, PendingBuySaleX, PendingBuySaleY, Qty);
	}
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnPMarketBuyModalCancelClicked()
{
	bPMarketBuyConfirmOpen = false;
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnPMarketMyCellClicked(int32 SaleX, int32 SaleY)
{
	if (bPrivateMarketOpen)
	{
		ShowSoftBanner(3, TEXT("ร้านกำลังเปิดอยู่"), TEXT("กรุณาปิดร้านก่อนถอดสินค้า"), 2.0f);
		return FReply::Handled();
	}
	return OnPMarketDisItemClicked(SaleX, SaleY);
}

FReply ARanPlayerController::OnPMarketBrowseCellClicked(int32 SellerGaeaID, int32 SaleX, int32 SaleY)
{
	OpenPMarketBuyModal(SellerGaeaID, SaleX, SaleY);
	return FReply::Handled();
}

FReply ARanPlayerController::OnPMarketRegisterBagItem(int32 PosX, int32 PosY)
{
	if (!bAutoTestMode && !FParse::Param(FCommandLine::Get(), TEXT("RanTestStep10")))
	{
		OpenPMarketRegModal(PosX, PosY);
		return FReply::Handled();
	}
	const int64 Price = PMarketPriceInputBox.IsValid() ? FMath::Max<int64>(1, FCString::Atoi64(*PMarketPriceInputBox->GetText().ToString())) : 10000;
	PendingPMarketInvenX = PosX;
	PendingPMarketInvenY = PosY;
	PendingPMarketPrice = Price;
	PendingPMarketQty = 1;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendPrivateMarketRegItem(PosX, PosY, Price, 1);
	}
	AppendChatLine(FString::Printf(TEXT("[Market] ส่งคำขอวางขายไอเท็มราคา %lld Gold..."), Price), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnPMarketDisItemClicked(int32 SaleX, int32 SaleY)
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendPrivateMarketDisItem(SaleX, SaleY);
	}
	AppendChatLine(FString::Printf(TEXT("[Market] ส่งคำขอถอดสินค้าช่อง (%d,%d)..."), SaleX, SaleY), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnPMarketOpenStallClicked()
{
	const FString Title = (PMarketTitleInputBox.IsValid() && !PMarketTitleInputBox->GetText().ToString().TrimStartAndEnd().IsEmpty())
		? PMarketTitleInputBox->GetText().ToString().TrimStartAndEnd()
		: (LocalCharProfile.CharName.IsEmpty() ? TEXT("UEZEST Market Stall") : FString::Printf(TEXT("ร้านของ %s"), *LocalCharProfile.CharName));
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendPrivateMarketOpen(Title);
	}
	AppendChatLine(FString::Printf(TEXT("[Market] ส่งคำขอเปิดร้าน '%s' รอการยืนยันจากเซิร์ฟเวอร์..."), *Title), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnPMarketCloseStallClicked()
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendPrivateMarketClose();
	}
	bPrivateMarketOpen = false;
	MyStallItems.Empty();
	ShowSoftBanner(2, TEXT("ปิดร้านตั้งแผงแล้ว"), TEXT("กลับสู่โหมดปกติ"), 2.2f);
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnPMarketInspectSellerClicked(int32 SellerGaeaID)
{
	ActiveInspectSellerID = SellerGaeaID;
	ActiveBrowsePMarketItems.Empty();
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendPrivateMarketRequestItems(SellerGaeaID);
	}
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnPMarketBuyItemClicked(int32 SellerGaeaID, int32 SaleX, int32 SaleY, int32 Num)
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendPrivateMarketBuy(SellerGaeaID, SaleX, SaleY, FMath::Max(1, Num));
	}
	AppendChatLine(FString::Printf(TEXT("[Market] ส่งคำสั่งซื้อสินค้าจากร้าน #%d ช่อง (%d,%d)"), SellerGaeaID, SaleX, SaleY), 6);
	return FReply::Handled();
}

bool ARanPlayerController::FindFreeTradeGridSlot(int32 SizeX, int32 SizeY, int32& OutX, int32& OutY) const
{
	constexpr int32 TradeGridW = 6; // EMTRADE_INVEN_X
	constexpr int32 TradeGridH = 2; // EMTRADE_INVEN_Y
	const int32 W = FMath::Max(1, SizeX);
	const int32 H = FMath::Max(1, SizeY);

	bool Occupied[TradeGridW][TradeGridH] = {};
	for (const FTradeOfferSlot& S : MyTradeOfferSlots)
	{
		for (int32 dx = 0; dx < FMath::Max(1, S.SizeX); ++dx)
		{
			for (int32 dy = 0; dy < FMath::Max(1, S.SizeY); ++dy)
			{
				const int32 X = S.PosX + dx;
				const int32 Y = S.PosY + dy;
				if (X >= 0 && X < TradeGridW && Y >= 0 && Y < TradeGridH)
				{
					Occupied[X][Y] = true;
				}
			}
		}
	}

	for (int32 y = 0; y <= TradeGridH - H; ++y)
	{
		for (int32 x = 0; x <= TradeGridW - W; ++x)
		{
			bool bFree = true;
			for (int32 dy = 0; dy < H && bFree; ++dy)
			{
				for (int32 dx = 0; dx < W; ++dx)
				{
					if (Occupied[x + dx][y + dy])
					{
						bFree = false;
						break;
					}
				}
			}
			if (bFree)
			{
				OutX = x;
				OutY = y;
				return true;
			}
		}
	}
	return false;
}

FReply ARanPlayerController::OnTradeOfferBagItemClicked(int32 PosX, int32 PosY)
{
	if (bMyTradeLocked)
	{
		ShowSoftBanner(3, TEXT("ล็อกรายการแล้ว"), TEXT("ไม่สามารถเพิ่มไอเท็มหลังจากกดล็อกแล้ว"), 2.2f);
		return FReply::Handled();
	}
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	int32 NeedW = 1;
	int32 NeedH = 1;
	if (Net)
	{
		for (const FRanInvenItemInfo& It : LocalInventory)
		{
			if (It.PosX == PosX && It.PosY == PosY)
			{
				const FIntPoint Footprint = Net->GetItemGridFootprint(It.MainID, It.SubID);
				NeedW = FMath::Max(1, Footprint.X);
				NeedH = FMath::Max(1, Footprint.Y);
				break;
			}
		}
	}
	int32 TX = 0, TY = 0;
	if (!FindFreeTradeGridSlot(NeedW, NeedH, TX, TY))
	{
		ShowSoftBanner(3, TEXT("ช่องแลกเปลี่ยนเต็ม"), FString::Printf(TEXT("ไม่พบช่องว่างขนาด %dx%d ในตาราง 6x2"), NeedW, NeedH), 2.2f);
		return FReply::Handled();
	}
	if (Net)
	{
		Net->SendTradeInsertItem(TX, TY, PosX, PosY);
	}
	AppendChatLine(TEXT("[Trade] ส่งคำขอเพิ่มไอเท็มลงช่องแลกเปลี่ยนแล้ว"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeMyCellClicked(int32 CellX, int32 CellY)
{
	if (bMyTradeLocked)
	{
		ShowSoftBanner(3, TEXT("ล็อกรายการแล้ว"), TEXT("ไม่สามารถถอดไอเท็มหลังจากกดล็อกแล้ว"), 2.2f);
		return FReply::Handled();
	}
	return OnTradeRemoveMyItemClicked(CellX, CellY);
}

FReply ARanPlayerController::OnTradeMyEmptyCellClicked(int32 CellX, int32 CellY)
{
	if (bMyTradeLocked)
	{
		ShowSoftBanner(3, TEXT("ล็อกรายการแล้ว"), TEXT("ไม่สามารถเพิ่มไอเท็มหลังจากกดล็อกแล้ว"), 2.2f);
		return FReply::Handled();
	}
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (Net->HasHoldItem() && Net->GetHoldActionMode() == ERanHoldActionMode::None)
		{
			const FIntPoint Sz = Net->GetItemGridFootprint(Net->GetHoldMainID(), Net->GetHoldSubID());
			int32 FreeX = 0, FreeY = 0;
			if (Net->FindFirstFreeInventorySlot(FreeX, FreeY, Sz.X, Sz.Y) || FindFreeInvenCell(Sz.X, Sz.Y, FreeX, FreeY))
			{
				bPendingHoldTradeDeposit = true;
				PendingHoldTradeCell = FIntPoint(CellX, CellY);
				Net->SendHoldToInven(FreeX, FreeY);
			}
			else
			{
				ShowSoftBanner(3, TEXT("กระเป๋าเต็ม"), TEXT("กระเป๋าเต็ม ไม่สามารถคืนไอเท็มจากมือเพื่อเสนอแลกเปลี่ยนได้"), 2.4f);
			}
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeRemoveMyItemClicked(int32 TradePosX, int32 TradePosY)
{
	if (bMyTradeLocked)
	{
		ShowSoftBanner(3, TEXT("ล็อกรายการแล้ว"), TEXT("ไม่สามารถถอดไอเท็มหลังจากกดล็อกแล้ว"), 2.2f);
		return FReply::Handled();
	}
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendTradeRemoveItem(TradePosX, TradePosY);
	}
	AppendChatLine(TEXT("[Trade] ส่งคำขอถอนไอเท็มออกจากช่องแลกเปลี่ยนแล้ว"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeSetGoldClicked()
{
	if (bMyTradeLocked)
	{
		ShowSoftBanner(3, TEXT("ล็อกรายการแล้ว"), TEXT("ไม่สามารถแก้ไขจำนวนเงินหลังจากกดล็อกแล้ว"), 2.2f);
		return FReply::Handled();
	}
	const int64 OfferGold = TradeGoldInputBox.IsValid() ? FCString::Atoi64(*TradeGoldInputBox->GetText().ToString()) : 0;
	if (OfferGold < 0 || OfferGold > LocalMoney)
	{
		ShowSoftBanner(3, TEXT("จำนวนเงินไม่ถูกต้อง"), FString::Printf(TEXT("กรุณาระบุเงินระหว่าง 0..%lld Gold"), LocalMoney), 2.4f);
		return FReply::Handled();
	}
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendTradeMoney(OfferGold);
	}
	AppendChatLine(FString::Printf(TEXT("[Trade] ส่งคำขอเสนอเงินแลกเปลี่ยน %lld Gold"), OfferGold), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeLockClicked()
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendTradeLock();
	}
	AppendChatLine(TEXT("[Trade] ล็อกรายการแลกเปลี่ยนแล้ว รออีกฝ่ายยืนยัน..."), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeAgreeClicked()
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendTradeAgree();
	}
	AppendChatLine(TEXT("[Trade] ตกลงแลกเปลี่ยนแล้ว รอการยืนยันจากอีกฝ่าย..."), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnStorageChannelClicked(int32 ChannelIdx)
{
	ActiveStorageChannel = FMath::Clamp(ChannelIdx, 0, 4);
	OnRequestStorageClicked();
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnStorageCellClicked(int32 CellX, int32 CellY)
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return FReply::Handled();
	if (!Net->IsStorageChannelUnlocked(ActiveStorageChannel) && !(bPhaseBMockActive && bPhaseBMockStorageUnlocked[ActiveStorageChannel]))
	{
		ShowSoftBanner(3, TEXT("คลังช่องนี้ยังไม่ปลดล็อก"), TEXT("กรุณาใช้บัตรขยายคลังเพื่อปลดล็อกช่อง 4-5"), 2.3f);
		return FReply::Handled();
	}
	const int32 NpcId = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : 0;
	const TArray<FRanStorageItemInfo> ChannelItems = Net->GetCachedStorageItems(ActiveStorageChannel);
	int32 FoundX = -1, FoundY = -1;
	for (const FRanStorageItemInfo& S : ChannelItems)
	{
		if (S.Channel != ActiveStorageChannel) continue;
		const FIntPoint Sz = Net->GetItemGridFootprint(S.MainID, S.SubID);
		if (CellX >= S.PosX && CellX < S.PosX + FMath::Max(1, Sz.X) && CellY >= S.PosY && CellY < S.PosY + FMath::Max(1, Sz.Y))
		{
			FoundX = S.PosX; FoundY = S.PosY;
			break;
		}
	}
	if (Net->HasHoldItem() && Net->GetHoldActionMode() == ERanHoldActionMode::None)
	{
		if (FoundX >= 0 && FoundY >= 0)
		{
			Net->SendStorageExHold(ActiveStorageChannel, FoundX, FoundY, NpcId);
		}
		else
		{
			Net->SendHoldToStorage(ActiveStorageChannel, CellX, CellY, NpcId);
		}
	}
	else if (FoundX >= 0 && FoundY >= 0)
	{
		Net->SendStorageToHold(ActiveStorageChannel, FoundX, FoundY, NpcId);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnStorageDepositBagItemClicked(int32 PosX, int32 PosY)
{
	const int32 NpcId = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : 0;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (!Net->IsStorageChannelUnlocked(ActiveStorageChannel) && !(bPhaseBMockActive && bPhaseBMockStorageUnlocked[ActiveStorageChannel]))
		{
			ShowSoftBanner(3, TEXT("คลังช่องนี้ยังไม่ปลดล็อก"), TEXT("กรุณาใช้บัตรขยายคลังเพื่อปลดล็อกช่อง 4-5"), 2.3f);
			return FReply::Handled();
		}
		Net->SendStorageDepositItem(ActiveStorageChannel, PosX, PosY, NpcId);
	}
	AppendChatLine(FString::Printf(TEXT("[Storage] ส่งคำขอฝากไอเท็ม (%d,%d) เข้าคลังช่อง %d"), PosX, PosY, ActiveStorageChannel + 1), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnStorageWithdrawItemClicked(int32 Channel, int32 PosX, int32 PosY)
{
	const int32 NpcId = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : 0;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendStorageWithdrawItem(Channel, PosX, PosY, NpcId);
	}
	AppendChatLine(FString::Printf(TEXT("[Storage] ส่งคำขอถอนไอเท็ม (%d,%d) จากคลังช่อง %d"), PosX, PosY, Channel + 1), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnStorageSaveGoldClicked()
{
	const int64 Amt = LockerGoldInputBox.IsValid() ? FMath::Max<int64>(0, FCString::Atoi64(*LockerGoldInputBox->GetText().ToString())) : 0;
	const int32 NpcId = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : 0;
	if (Amt > 0)
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendStorageSaveMoney(Amt, NpcId);
		}
		AppendChatLine(FString::Printf(TEXT("[Storage] ส่งคำขอฝากเงิน %lld Gold เข้าคลัง"), Amt), 6);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnStorageDrawGoldClicked()
{
	const int64 Amt = LockerGoldInputBox.IsValid() ? FMath::Max<int64>(0, FCString::Atoi64(*LockerGoldInputBox->GetText().ToString())) : 0;
	const int32 NpcId = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : 0;
	if (Amt > 0)
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendStorageDrawMoney(Amt, NpcId);
		}
		AppendChatLine(FString::Printf(TEXT("[Storage] ส่งคำขอถอนเงิน %lld Gold จากคลัง"), Amt), 6);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnPartyKickMemberClicked(int32 TargetGaeaID)
{
	if (ActivePartyID > 0)
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendPartyLeave(ActivePartyID, TargetGaeaID);
			FString TargetName = TEXT("สมาชิก");
			if (const FRanPartyMemberInfo* Found = PartyMembers.Find(TargetGaeaID))
			{
				if (!Found->MemberName.IsEmpty()) { TargetName = Found->MemberName; }
			}
			UE_LOG(LogTemp, Log, TEXT("[Party] Kick member GaeaID=%d (%s)"), TargetGaeaID, *TargetName);
			AppendChatLine(FString::Printf(TEXT("[Party] ส่งคำขอเชิญ %s ออกจากปาร์ตี้"), *TargetName), 2);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnPartyTransferLeaderClicked(int32 TargetGaeaID)
{
	if (ActivePartyID > 0)
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendPartyTransferLeader(ActivePartyID, TargetGaeaID);
			FString TargetName = TEXT("สมาชิก");
			if (const FRanPartyMemberInfo* Found = PartyMembers.Find(TargetGaeaID))
			{
				if (!Found->MemberName.IsEmpty()) { TargetName = Found->MemberName; }
			}
			UE_LOG(LogTemp, Log, TEXT("[Party] Transfer leader to GaeaID=%d (%s)"), TargetGaeaID, *TargetName);
			AppendChatLine(FString::Printf(TEXT("[Party] ส่งคำขอโอนตำแหน่งหัวหน้าปาร์ตี้ให้ %s"), *TargetName), 2);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubSaveNoticeClicked()
{
	const FString Notice = ClubNoticeInputBox.IsValid() ? ClubNoticeInputBox->GetText().ToString().TrimStartAndEnd() : FString();
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubNotice(Notice);
	}
	AppendChatLine(FString::Printf(TEXT("[Club] ส่งคำขออัปเดตประกาศคลับ: %s (รอเซิร์ฟเวอร์ยืนยัน)..."), *Notice), 3);
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubInviteAnswerClicked(bool bAccept)
{
	if (PendingClubInviteMasterID > 0)
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendClubInviteAnswer(PendingClubInviteMasterID, bAccept);
		}
		AppendChatLine(FString::Printf(TEXT("[Club] %sคำเชิญเข้าคลับ '%s'"), bAccept ? TEXT("ตอบรับ") : TEXT("ปฏิเสธ"), *PendingClubInviteName), 3);
		PendingClubInviteMasterID = 0;
		PendingClubInviteName.Reset();
		PendingClubInviteMasterName.Reset();
		RefreshPhase3EconomyUI();
		RefreshUIState();
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubMemberKickClicked(int32 MemberCharID)
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubMemberDel(MemberCharID);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubTabClicked(int32 TabIdx)
{
	ActiveClubTab = FMath::Clamp(TabIdx, 0, 1);
	if (ActiveClubTab == 1)
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendClubGetStorage();
		}
	}
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubStorageChannelClicked(int32 ChannelIdx)
{
	ActiveClubStorageChannel = FMath::Clamp(ChannelIdx, 0, 4);
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubStorageCellClicked(int32 CellX, int32 CellY)
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return FReply::Handled();

	const TArray<FRanStorageItemInfo> Items = Net->GetCachedClubStorageItems(ActiveClubStorageChannel);
	int32 FoundX = -1, FoundY = -1;
	for (const FRanStorageItemInfo& S : Items)
	{
		if (S.Channel != ActiveClubStorageChannel) continue;
		const FIntPoint Sz = Net->GetItemGridFootprint(S.MainID, S.SubID);
		if (CellX >= S.PosX && CellX < S.PosX + FMath::Max(1, Sz.X) && CellY >= S.PosY && CellY < S.PosY + FMath::Max(1, Sz.Y))
		{
			FoundX = S.PosX;
			FoundY = S.PosY;
			break;
		}
	}

	if (Net->HasHoldItem())
	{
		if (FoundX >= 0 && FoundY >= 0)
		{
			Net->SendClubStorageExHold(ActiveClubStorageChannel, FoundX, FoundY);
		}
		else
		{
			Net->SendClubHoldToStorage(ActiveClubStorageChannel, CellX, CellY);
		}
	}
	else if (FoundX >= 0 && FoundY >= 0)
	{
		Net->SendClubStorageToHold(ActiveClubStorageChannel, FoundX, FoundY);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubStorageCellRightClicked(int32 Channel, int32 PosX, int32 PosY)
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (!Net->HasHoldItem())
		{
			Net->SendClubStorageToHold(Channel, PosX, PosY);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubStorageDepositBagItemClicked(int32 PosX, int32 PosY)
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return FReply::Handled();

	if (Net->HasHoldItem())
	{
		ShowSoftBanner(3, TEXT("มือกำลังถือไอเท็มอยู่"), TEXT("กรุณาวางไอเท็มที่ถืออยู่ลงช่องก่อนฝากไอเท็มจากกระเป๋า"), 2.2f);
		return FReply::Handled();
	}

	int32 ItemMainID = -1, ItemSubID = -1;
	for (const FRanInvenItemInfo& BagIt : LocalInventory)
	{
		if (BagIt.PosX == PosX && BagIt.PosY == PosY)
		{
			ItemMainID = BagIt.MainID;
			ItemSubID = BagIt.SubID;
			break;
		}
	}
	const FIntPoint DepositSz = (ItemMainID >= 0 && ItemSubID >= 0) ? Net->GetItemGridFootprint(ItemMainID, ItemSubID) : FIntPoint(1, 1);
	const int32 DepositW = FMath::Max(1, DepositSz.X);
	const int32 DepositH = FMath::Max(1, DepositSz.Y);

	const TArray<FRanStorageItemInfo> Items = Net->GetCachedClubStorageItems(ActiveClubStorageChannel);
	int32 EmptyX = -1, EmptyY = -1;
	for (int32 r = 0; r <= 8 - DepositH && EmptyX < 0; ++r)
	{
		for (int32 c = 0; c <= 6 - DepositW; ++c)
		{
			bool bOccupied = false;
			for (const FRanStorageItemInfo& S : Items)
			{
				if (S.Channel != ActiveClubStorageChannel) continue;
				const FIntPoint Sz = Net->GetItemGridFootprint(S.MainID, S.SubID);
				const int32 SW = FMath::Max(1, Sz.X);
				const int32 SH = FMath::Max(1, Sz.Y);
				const bool bOverlapX = (c < S.PosX + SW) && (c + DepositW > S.PosX);
				const bool bOverlapY = (r < S.PosY + SH) && (r + DepositH > S.PosY);
				if (bOverlapX && bOverlapY)
				{
					bOccupied = true;
					break;
				}
			}
			if (!bOccupied)
			{
				EmptyX = c;
				EmptyY = r;
				break;
			}
		}
	}
	if (EmptyX < 0 || EmptyY < 0)
	{
		ShowSoftBanner(3, TEXT("คลังคลับเต็ม"), FString::Printf(TEXT("คลังคลับช่อง %d ไม่มีพื้นที่ว่าง (%dx%d)"), ActiveClubStorageChannel + 1, DepositW, DepositH), 2.2f);
		return FReply::Handled();
	}

	if (Net->SendInvenToHold(PosX, PosY))
	{
		Net->SendClubHoldToStorage(ActiveClubStorageChannel, EmptyX, EmptyY);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubStorageSaveGoldClicked()
{
	const int64 Amt = ClubStorageGoldInputBox.IsValid() ? FMath::Max<int64>(0, FCString::Atoi64(*ClubStorageGoldInputBox->GetText().ToString())) : 0;
	if (Amt <= 0)
	{
		ShowSoftBanner(3, TEXT("ระบุจำนวนเงิน"), TEXT("กรุณากรอกจำนวน Gold ที่ต้องการฝากเข้าคลังคลับ"), 2.0f);
		return FReply::Handled();
	}
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubStorageSaveMoney(Amt);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubStorageDrawGoldClicked()
{
	const int64 Amt = ClubStorageGoldInputBox.IsValid() ? FMath::Max<int64>(0, FCString::Atoi64(*ClubStorageGoldInputBox->GetText().ToString())) : 0;
	if (Amt <= 0)
	{
		ShowSoftBanner(3, TEXT("ระบุจำนวนเงิน"), TEXT("กรุณากรอกจำนวน Gold ที่ต้องการถอนจากคลังคลับ"), 2.0f);
		return FReply::Handled();
	}
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubStorageDrawMoney(Amt);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubStorageRefreshClicked()
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubGetStorage();
	}
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubSubMasterSelectMemberClicked(int32 MemberCharID, int32 CurrentFlags)
{
	SelectedClubSubMasterCharID = MemberCharID;
	PendingClubSubMasterFlags = CurrentFlags;
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubSubMasterToggleFlagClicked(int32 FlagBit)
{
	PendingClubSubMasterFlags ^= FlagBit;
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubSubMasterApplyClicked()
{
	if (SelectedClubSubMasterCharID <= 0) return FReply::Handled();
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubSubMaster(SelectedClubSubMasterCharID, PendingClubSubMasterFlags);
	}
	return FReply::Handled();
}

void ARanPlayerController::HandleClubStorageMoneyUpdated(int64 Money)
{
	if (bClubFullWindowOpen) RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleClubStorageListUpdated(int32 Channel, const TArray<FRanStorageItemInfo>& Items)
{
	if (bClubFullWindowOpen) RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleClubStorageItemReceived(const FRanStorageItemInfo& Item)
{
	if (bClubFullWindowOpen) RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleClubStorageItemRemoved(int32 Channel, int32 PosX, int32 PosY)
{
	if (bClubFullWindowOpen) RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleClubStorageReset()
{
	if (bClubFullWindowOpen) RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleClubSubMasterFeedback(int32 FeedbackCode, int32 MemberCharID, int32 AuthorityFlags)
{
	if (FeedbackCode == 0 || FeedbackCode == 1)
	{
		AppendChatLine(FString::Printf(TEXT("[Club] อัปเดตสิทธิ์รองหัวหน้าคลับสำเร็จ (CharID=%d, Flags=0x%02X)"), MemberCharID, AuthorityFlags), 6);
		if (bClubFullWindowOpen) RefreshPhase3EconomyUI();
	}
	else
	{
		AppendChatLine(FString::Printf(TEXT("[Club] ตั้งค่าสิทธิ์รองหัวหน้าคลับไม่สำเร็จ (Code=%d)"), FeedbackCode), 3);
	}
}

void ARanPlayerController::HandleClubSubMasterUpdated(int32 MemberCharID, int32 AuthorityFlags, int32 CDCertifier)
{
	for (FRanClubMemberInfo& CM : CachedClubMembersList)
	{
		if (CM.CharID == MemberCharID)
		{
			CM.Flags = AuthorityFlags;
		}
	}
	if (SelectedClubSubMasterCharID == MemberCharID)
	{
		PendingClubSubMasterFlags = AuthorityFlags;
	}
	if (bClubFullWindowOpen) RefreshPhase3EconomyUI();
}

FReply ARanPlayerController::OnClubAuthorityReqClicked(int32 MemberCharID)
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubAuthorityReq(MemberCharID);
		ShowSoftBanner(2, TEXT("โอนตำแหน่งหัวหน้าคลับ"), TEXT("ส่งคำขอโอนตำแหน่งหัวหน้าคลับแล้ว รอการตอบรับ"), 2.5f);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubAuthorityAnswerClicked(bool bOK)
{
	bClubAuthorityAskOpen = false;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubAuthorityAnswer(bOK);
	}
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubMemberNickSaveClicked()
{
	const FString Nick = ClubNickInputBox.IsValid() ? ClubNickInputBox->GetText().ToString().TrimStartAndEnd() : FString();
	if (Nick.IsEmpty())
	{
		ShowSoftBanner(3, TEXT("กรุณากรอกฉายา"), TEXT("พิมพ์ฉายาที่ต้องการก่อนกดบันทึก"), 2.0f);
		return FReply::Handled();
	}
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubMemberNick(Nick);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubAllianceInviteClicked()
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	int32 TargetID = ClubAllianceInviteInputBox.IsValid() ? FCString::Atoi(*ClubAllianceInviteInputBox->GetText().ToString().TrimStartAndEnd()) : 0;
	if (TargetID <= 0 && Net && SelectedTargetCrowType == 0 && SelectedTargetID > 0)
	{
		FString TargetPlayerName = SelectedTargetName;
		if (const FRanRemotePlayerInfo* Remote = Net->FindRemotePlayer(SelectedTargetID))
		{
			if (!Remote->PlayerName.IsEmpty()) TargetPlayerName = Remote->PlayerName;
		}
		for (const FRanFriendInfo& F : Net->GetFriendList())
		{
			if (!TargetPlayerName.IsEmpty() && F.CharName == TargetPlayerName && F.CharID > 0)
			{
				TargetID = F.CharID;
				break;
			}
		}
	}
	if (TargetID <= 0)
	{
		ShowSoftBanner(3, TEXT("กรุณาระบุ CharID เป้าหมาย"), TEXT("พิมพ์ CharID หัวหน้าคลับอื่นในช่องด้านซ้าย (หรือต้องเป็นเพื่อนเพื่อดึง CharID)"), 2.6f);
		return FReply::Handled();
	}
	if (Net)
	{
		Net->SendClubAllianceReq(TargetID);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubAllianceAnswerClicked(bool bOK)
{
	const int32 ChiefID = PendingClubAllianceChiefID;
	PendingClubAllianceChiefID = 0;
	PendingClubAllianceChiefName.Reset();
	if (ChiefID > 0)
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendClubAllianceAnswer(ChiefID, bOK);
		}
	}
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubAllianceKickClicked(int32 DelClubID)
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubAllianceDel(DelClubID);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubAllianceSecedeClicked()
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubAllianceSec();
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubAllianceDisbandClicked()
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubAllianceDis();
	}
	return FReply::Handled();
}

// ============================================================================
// Step 7 Delegate Handlers -> FRanParityWindows
// ============================================================================

void ARanPlayerController::HandlePutOnItemInfoUpdated(int32 SlotIndex, const FRanPutOnItemInfo& ItemInfo)
{
	if (ItemInfo.IsValid())
	{
		const int32 EffMainID = (ItemInfo.DisguiseMainID >= 0) ? ItemInfo.DisguiseMainID : ItemInfo.MainID;
		const int32 EffSubID  = (ItemInfo.DisguiseMainID >= 0) ? ItemInfo.DisguiseSubID  : ItemInfo.SubID;
		HandlePutOnItemReceived(SlotIndex, EffMainID, EffSubID);
		if (UIPhase == 2 && (bCharacterOpen || bInventoryOpen))
		{
			PlayRanSfx(TEXT("SFX_Ran_Equip"), 0.72f);
		}
	}
	else
	{
		HandlePutOnItemReleased(SlotIndex);
		return;
	}
	RefreshCharacterUI();
}

void ARanPlayerController::HandlePutOnItemReleased(int32 SlotIndex)
{
	if (SlotIndex >= 0 && SlotIndex < 20)
	{
		const bool bWasEquipped = (LocalEquippedItems.Remove(SlotIndex) > 0);
		if (bWasEquipped && UIPhase == 2)
		{
			PlayRanSfx(TEXT("SFX_Ran_Unequip"), 0.70f);
		}
		if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
		{
			URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
			const bool bUseSub = (Net && Net->IsUseArmSub());
			const int32 MainWeapSlot = bUseSub ? 11 : 5;
			if (SlotIndex == MainWeapSlot)
			{
				RanChar->SetWeaponVisible(false);
				if (!LocalEquippedItems.Contains(MainWeapSlot))
				{
					RanChar->SetWeaponAniSubType(0);
				}
			}
			else if (SlotIndex == (bUseSub ? 12 : 6))
			{
				RanChar->SetLeftWeaponVisible(false);
			}
			else if (SlotIndex == 0)
			{
				RanChar->SetHeadGearMesh(TEXT(""));
			}
			else if (SlotIndex >= 1 && SlotIndex <= 4)
			{
				RanChar->ClearBodyArmorSlot(SlotIndex);
			}
			else if (SlotIndex == 13)
			{
				RanChar->SetVehicleStateFromServer(false, -1);
			}
			else if (SlotIndex == 19)
			{
				RanChar->SetWingsFromPutOn(false);
			}
		}
		RefreshCharacterUI();
	}
}

void ARanPlayerController::HandleGrindingResult(bool bSucceeded, bool bReset, bool bTerminate, int32 AntiDisappear, int32 GrindFB)
{
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnGrindingResult(this, bSucceeded, bReset, bTerminate, AntiDisappear, GrindFB);
	}
	RefreshInventoryUI();
}

void ARanPlayerController::HandleNpcSellResult(bool bSuccess, const FString& Message)
{
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT NPC_SELL Success=%d Msg='%s' Gold=%lld"), bSuccess ? 1 : 0, *Message, LocalMoney));
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnNpcSellResult(this, bSuccess, Message);
	}
	AppendChatLine(FString::Printf(TEXT("[Sell] %s"), *Message), 6);
}

void ARanPlayerController::HandleNpcShopPurchaseResult(bool bSuccess, int32 FeedbackCode, const FString& Message)
{
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT NPCSHOP_BUY Success=%d Code=%d Msg='%s' Gold=%lld"), bSuccess ? 1 : 0, FeedbackCode, *Message, LocalMoney));
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnNpcShopPurchaseResult(this, bSuccess, FeedbackCode, Message);
	}
	AppendChatLine(FString::Printf(TEXT("[NpcShop] %s"), *Message), 6);
}

void ARanPlayerController::HandleNpcExchangeResult(bool bSuccess, int32 FeedbackCode, const FString& Message)
{
	UE_LOG(LogTemp, Log, TEXT("[Exchange] %s (Code=%d)"), *Message, FeedbackCode);
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnNpcExchangeResult(this, bSuccess, FeedbackCode, Message);
	}
	AppendChatLine(FString::Printf(TEXT("[Exchange] %s"), *Message), 6);
}

void ARanPlayerController::HandleLearnSkillFeedback(int32 SkillMainID, int32 SkillSubID, int32 ItemMainID, int32 ItemSubID, int32 CheckCode)
{
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnLearnSkillFeedback(this, SkillMainID, SkillSubID, ItemMainID, ItemSubID, CheckCode);
	}
}

void ARanPlayerController::HandleQuestProgressUpdated(const FRanQuestProgressInfo& QuestInfo)
{
	if (ParityWindows.IsValid())
	{
		ParityWindows->RefreshQuestWindow(this);
	}
}

void ARanPlayerController::HandleQuestListUpdated()
{
	if (ParityWindows.IsValid())
	{
		ParityWindows->RefreshQuestWindow(this);
	}
}

void ARanPlayerController::HandleQuestCompleteFeedback(int32 QuestID, int32 FeedbackCode)
{
	UE_LOG(LogTemp, Log, TEXT("[Quest] CompleteFeedback Quest=#%d Code=%d"), QuestID, FeedbackCode);
	if (FeedbackCode == 1)
	{
		PlayRanSfx(TEXT("SFX_Ran_Quest_Done"), 0.78f);
	}
	ShowSoftBanner(FeedbackCode == 1 ? 0 : 1, TEXT("ส่งภารกิจ (Quest Complete)"),
		FeedbackCode == 1 ? TEXT("สำเร็จภารกิจเรียบร้อยแล้ว") : TEXT("ไม่สามารถส่งภารกิจได้"), 2.8f);
	if (ParityWindows.IsValid())
	{
		ParityWindows->RefreshQuestWindow(this);
	}
}

void ARanPlayerController::HandleQuestActionFeedback(int32 MsgType, int32 QuestID, int32 FeedbackCode)
{
	UE_LOG(LogTemp, Log, TEXT("[Quest] Msg=%d Quest=#%d Code=%d"), MsgType, QuestID, FeedbackCode);
	if (ParityWindows.IsValid())
	{
		ParityWindows->RefreshQuestWindow(this);
	}
}

void ARanPlayerController::HandleFriendListUpdated(const TArray<FRanFriendInfo>& Friends)
{
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnFriendListUpdated(this, Friends);
	}
	if (ActiveSocialMode == 4)
	{
		RefreshSocialWindowUI();
	}
}

void ARanPlayerController::HandleChargedItemListUpdated(const TArray<FRanChargedItemInfo>& Items)
{
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnChargedItemListUpdated(this, Items);
	}
}

void ARanPlayerController::HandleChargedItemGetFeedback(int32 FeedbackCode, int32 ItemMainID, int32 ItemSubID)
{
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnChargedItemGetFeedback(this, FeedbackCode, ItemMainID, ItemSubID);
	}
}

// ============================================================================
// Step 10B: Deterministic 2-Account Live QA Driver (-RanTestStep10 -RanQaRole=host|guest)
// Strictly NO-OP unless -RanTestStep10 is present on the command line.
// ============================================================================

void ARanPlayerController::LogStep10QaEvent(const FString& EventLine) const
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("RanTestStep10")))
	{
		return;
	}
	FString QaRole = TEXT("host");
	FParse::Value(FCommandLine::Get(), TEXT("RanQaRole="), QaRole);
	QaRole = QaRole.TrimStartAndEnd().ToLower();
	if (QaRole.IsEmpty()) QaRole = TEXT("host");

	const FString LogsDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"));
	const FString AuditPath = FPaths::Combine(LogsDir, FString::Printf(TEXT("RanStep10Audit_%s.txt"), *QaRole));
	IFileManager::Get().MakeDirectory(*LogsDir, true);
	FFileHelper::SaveStringToFile(
		EventLine + LINE_TERMINATOR,
		*AuditPath,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
		&IFileManager::Get(),
		FILEWRITE_Append);
	UE_LOG(LogTemp, Display, TEXT("%s"), *EventLine);
}

void ARanPlayerController::TickStep10QaHook(float DeltaTime)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("RanTestStep10")))
	{
		return;
	}

	static float PollAccum = 0.0f;
	PollAccum += DeltaTime;
	if (PollAccum < 0.25f)
	{
		return;
	}
	PollAccum = 0.0f;

	FString QaRole = TEXT("host");
	FParse::Value(FCommandLine::Get(), TEXT("RanQaRole="), QaRole);
	QaRole = QaRole.TrimStartAndEnd().ToLower();
	if (QaRole.IsEmpty()) QaRole = TEXT("host");

	const FString LogsDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"));
	const FString CmdPath = FPaths::Combine(LogsDir, FString::Printf(TEXT("RanStep10Cmd_%s.txt"), *QaRole));
	const FString ProcPath = FPaths::Combine(LogsDir, FString::Printf(TEXT("RanStep10Cmd_%s.proc.tmp"), *QaRole));
	const FString AuditPath = FPaths::Combine(LogsDir, FString::Printf(TEXT("RanStep10Audit_%s.txt"), *QaRole));

	auto Audit = [&](const FString& Line)
	{
		IFileManager::Get().MakeDirectory(*LogsDir, true);
		FFileHelper::SaveStringToFile(
			Line + LINE_TERMINATOR,
			*AuditPath,
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
			&IFileManager::Get(),
			FILEWRITE_Append);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
	};

	static bool bLoggedReady = false;
	if (!bLoggedReady && UIPhase == 2)
	{
		bLoggedReady = true;
		Audit(FString::Printf(TEXT("[Step10QA] DRIVER_READY Role=%s Map=(%d,%d) GaeaID=%d CharName=%s"),
			*QaRole, CurrentMapMain, CurrentMapSub, CurrentGaeaID, *LocalCharProfile.CharName));
	}

	IFileManager& FM = IFileManager::Get();
	if (!FM.FileExists(*CmdPath))
	{
		return;
	}

	// Atomically move to .proc.tmp before reading so concurrent writers never race with truncation
	if (!FM.Move(*ProcPath, *CmdPath, true, true))
	{
		return;
	}

	FString RawText;
	FFileHelper::LoadFileToString(RawText, *ProcPath);
	FM.Delete(*ProcPath, false, true);

	TArray<FString> Lines;
	RawText.ParseIntoArrayLines(Lines, true);
	if (Lines.Num() == 0)
	{
		return;
	}

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

	auto ResolveNearestNpc = [&](int32 OptMain, int32 OptSub, const FString& ModeHint) -> int32
	{
		const FVector MyLoc = GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
		int32 BestID = 0;
		float BestScore = FLT_MAX;
		for (const auto& Pair : SpawnedCrows)
		{
			const FSyncedEntity& E = Pair.Value;
			if (E.CrowType != 1 || E.bIsDead) continue;
			if (OptMain >= 0 && (E.NativeMainID != OptMain || (OptSub >= 0 && E.NativeSubID != OptSub)))
			{
				continue;
			}
			float Score = E.Actor.IsValid() ? FVector::Dist2D(MyLoc, E.Actor->GetActorLocation()) : 50000.0f;
			if (OptMain < 0 && Net && !ModeHint.IsEmpty())
			{
				bool bMatchesMode = false;
				if (ModeHint == TEXT("market")) bMatchesMode = (Net->GetCrowSaleItems(E.NativeMainID, E.NativeSubID).Num() > 0);
				else if (ModeHint == TEXT("npcshop")) bMatchesMode = (Net->GetCrowNpcShopItems(E.NativeMainID, E.NativeSubID).Num() > 0);
				else if (ModeHint == TEXT("exchange")) bMatchesMode = (Net->GetCrowExchangeRecipes(E.NativeMainID, E.NativeSubID).Num() > 0);
				else if (ModeHint == TEXT("dialogue"))
				{
					FRanCrowSaleMeta Meta;
					bMatchesMode = Net->GetCrowSaleData(E.NativeMainID, E.NativeSubID, Meta) && !Meta.TalkFile.IsEmpty();
				}
				if (!bMatchesMode) Score += 1000000.0f;
			}
			if (Score < BestScore)
			{
				BestScore = Score;
				BestID = Pair.Key;
			}
		}
		return BestID;
	};

	auto CloseAllPanels = [&]()
	{
		bInventoryOpen = bCharacterOpen = bSkillWindowOpen = bLargeMapOpen = bSettingsOpen = bStorageOpen = false;
		bShopOpen = bNpcShopOpen = bNpcExchangeOpen = bNpcDialogOpen = bQuestWindowOpen = bUpgradeWindowOpen = false;
		bItemMallOpen = bItemBankOpen = bGameMenuOpen = bPMarketWindowOpen = bTradeWindowOpen = bClubFullWindowOpen = false;
		ActiveSocialMode = 0;
		if (WarAndPetHelper.IsValid())
		{
			WarAndPetHelper->SetWarScoreboardOpen(this, false);
		}
		if (ParityWindows.IsValid())
		{
			ParityWindows->CloseAllNpcShopWindows(this);
			ParityWindows->CloseSplitModal();
			ParityWindows->CloseBusWindow(this);
			ParityWindows->CloseTaxiWindow(this);
		}
		if (PhaseGWindows.IsValid())
		{
			PhaseGWindows->CloseAllWindows(this);
		}
		if (UIPhase != 2 && CurrentGaeaID > 0)
		{
			UIPhase = 2;
		}
		RefreshUIState();
	};

	for (const FString& RawLine : Lines)
	{
		const FString CmdLine = RawLine.TrimStartAndEnd();
		if (CmdLine.IsEmpty() || CmdLine.StartsWith(TEXT("#")))
		{
			continue;
		}

		FString Cmd, Args;
		if (!CmdLine.Split(TEXT(" "), &Cmd, &Args))
		{
			Cmd = CmdLine;
			Args.Reset();
		}
		Cmd = Cmd.ToUpper();
		Args = Args.TrimStartAndEnd();

		if (Cmd == TEXT("STATUS"))
		{
			const FVector RanPos = Net ? Net->GetLastRanWorldPos() : FVector::ZeroVector;
			const int32 PartyID = Net ? FMath::Max(0, Net->GetActivePartyID()) : ActivePartyID;
			const int32 ClubID = Net ? Net->GetActiveClubInfo().ClubID : LocalClubInfo.ClubID;
			const int32 ConfState = Net ? Net->GetConfrontState() : ActiveConfrontState;
			const int32 WarOpen = (WarAndPetHelper.IsValid() && WarAndPetHelper->IsWarScoreboardOpen()) ? 1 : 0;
			Audit(FString::Printf(
				TEXT("[Step10QA] CMD_OK STATUS Role=%s UIPhase=%d Map=(%d,%d) GaeaID=%d CharName=%s RanPos=(%.1f,%.1f,%.1f) HP=%d/%d MP=%d/%d Gold=%lld InvenCount=%d RemotePCs=%d Crows=%d PartyID=%d ClubID=%d bPMarketOpen=%d bTradeOpen=%d ConfrontState=%d OpenFlags=(I:%d C:%d K:%d T:%d M:%d B:%d L:%d G:%d P:%d Dlg:%d Mkt:%d NShop:%d Exch:%d PMkt:%d Trd:%d War:%d Menu:%d)"),
				*QaRole, UIPhase, CurrentMapMain, CurrentMapSub, CurrentGaeaID, *LocalCharProfile.CharName,
				RanPos.X, RanPos.Y, RanPos.Z,
				LocalVitals.HP, LocalVitals.MaxHP, LocalVitals.MP, LocalVitals.MaxMP,
				LocalMoney, LocalInventory.Num(), SpawnedPlayers.Num(), SpawnedCrows.Num(),
				PartyID, ClubID, bPrivateMarketOpen ? 1 : 0, bTradeWindowOpen ? 1 : 0, ConfState,
				bInventoryOpen ? 1 : 0, bCharacterOpen ? 1 : 0, bSkillWindowOpen ? 1 : 0,
				bQuestWindowOpen ? 1 : 0, bLargeMapOpen ? 1 : 0, (bItemMallOpen || bItemBankOpen) ? 1 : 0,
				bStorageOpen ? 1 : 0, bClubFullWindowOpen ? 1 : 0, (ActiveSocialMode == 1) ? 1 : 0,
				bNpcDialogOpen ? 1 : 0, bShopOpen ? 1 : 0, bNpcShopOpen ? 1 : 0, bNpcExchangeOpen ? 1 : 0,
				bPMarketWindowOpen ? 1 : 0, bTradeWindowOpen ? 1 : 0, WarOpen, bGameMenuOpen ? 1 : 0));
		}
		else if (Cmd == TEXT("MOVE_RAN"))
		{
			TArray<FString> Toks;
			Args.ParseIntoArrayWS(Toks);
			if (Toks.Num() >= 3)
			{
				const FVector RanPos(FCString::Atof(*Toks[0]), FCString::Atof(*Toks[1]), FCString::Atof(*Toks[2]));
				if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					const FVector UEPos = URanNetBridgeSubsystem::RanPosToUnrealPos(RanPos, RanChar->MapOrigin, RanChar->MapScale);
					RanChar->MoveToWorldLocation(UEPos);
					if (Net) Net->SendMoveTo(RanPos, 0);
					Audit(FString::Printf(TEXT("[Step10QA] CMD_OK MOVE_RAN Role=%s Ran=(%.1f,%.1f,%.1f) UE=(%.1f,%.1f,%.1f)"),
						*QaRole, RanPos.X, RanPos.Y, RanPos.Z, UEPos.X, UEPos.Y, UEPos.Z));
				}
				else
				{
					Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR MOVE_RAN Role=%s Reason=NoPawn"), *QaRole));
				}
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR MOVE_RAN Role=%s Reason=BadArgs('%s')"), *QaRole, *Args));
			}
		}
		else if (Cmd == TEXT("TARGET_MOB"))
		{
			TargetNearestMob();
			if (SelectedTargetCrowType == 2 && SelectedTargetID > 0)
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK TARGET_MOB Role=%s ID=%d Name='%s' HP=%d/%d"),
					*QaRole, SelectedTargetID, *SelectedTargetName, SelectedTargetHP, SelectedTargetMaxHP));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR TARGET_MOB Role=%s Reason=NoMobFound Crows=%d"), *QaRole, SpawnedCrows.Num()));
			}
		}
		else if (Cmd == TEXT("TARGET_NPC"))
		{
			TArray<FString> Toks;
			Args.ParseIntoArrayWS(Toks);
			const int32 OptM = (Toks.Num() >= 1) ? FCString::Atoi(*Toks[0]) : -1;
			const int32 OptS = (Toks.Num() >= 2) ? FCString::Atoi(*Toks[1]) : -1;
			const int32 NpcID = ResolveNearestNpc(OptM, OptS, FString());
			if (const FSyncedEntity* NpcEnt = (NpcID > 0) ? SpawnedCrows.Find(NpcID) : nullptr)
			{
				SelectTarget(1, NpcID, NpcEnt->DisplayName, NpcEnt->Actor.Get(), NpcEnt->NowHP, NpcEnt->MaxHP);
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK TARGET_NPC Role=%s ID=%d Native=(%d,%d) Name='%s'"),
					*QaRole, NpcID, NpcEnt->NativeMainID, NpcEnt->NativeSubID, *NpcEnt->DisplayName));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR TARGET_NPC Role=%s Reason=NotFound(%d,%d)"), *QaRole, OptM, OptS));
			}
		}
		else if (Cmd == TEXT("TARGET_PC"))
		{
			int32 FoundID = 0;
			const int32 ReqId = Args.IsNumeric() ? FCString::Atoi(*Args) : 0;
			for (const auto& Pair : SpawnedPlayers)
			{
				if (Pair.Key == CurrentGaeaID) continue;
				if (Args.IsEmpty())
				{
					FoundID = Pair.Key;
					break;
				}
				if ((ReqId > 0 && Pair.Key == ReqId) || Pair.Value.DisplayName.Contains(Args, ESearchCase::IgnoreCase))
				{
					FoundID = Pair.Key;
					break;
				}
			}
			if (const FSyncedEntity* PcEnt = (FoundID > 0) ? SpawnedPlayers.Find(FoundID) : nullptr)
			{
				SelectTarget(0, FoundID, PcEnt->DisplayName, PcEnt->Actor.Get(), PcEnt->NowHP, PcEnt->MaxHP);
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK TARGET_PC Role=%s GaeaID=%d Name='%s' HP=%d/%d"),
					*QaRole, FoundID, *PcEnt->DisplayName, PcEnt->NowHP, PcEnt->MaxHP));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR TARGET_PC Role=%s Reason=NotFound('%s') RemotePCs=%d"),
					*QaRole, *Args, SpawnedPlayers.Num()));
			}
		}
		else if (Cmd == TEXT("ATTACK_TARGET"))
		{
			if (Net && SelectedTargetID > 0 && SelectedTargetCrowType >= 0)
			{
				if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					RC->TriggerAttackAnim();
					if (AActor* T = SelectedTargetActor.Get())
					{
						TriggerClassCombatVfx(RC->GetWeaponClassIdx(), T->GetActorLocation(), RC->GetActorLocation());
					}
				}
				const bool bSent = Net->SendAttack(SelectedTargetCrowType, SelectedTargetID);
				Audit(FString::Printf(TEXT("[Step10QA] %s ATTACK_TARGET Role=%s CrowType=%d TargetID=%d"),
					bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, SelectedTargetCrowType, SelectedTargetID));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR ATTACK_TARGET Role=%s Reason=NoTarget"), *QaRole));
			}
		}
		else if (Cmd == TEXT("USE_SKILL"))
		{
			const int32 Slot = Args.IsEmpty() ? 0 : FCString::Atoi(*Args);
			if (SkillHotbar.IsValidIndex(Slot))
			{
				SkillHotbar[Slot].CooldownRemaining = 0.0f;
				TriggerSkillSlot(Slot);
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK USE_SKILL Role=%s Slot=%d Skill=(%d,%d) Target=(%d,%d)"),
					*QaRole, Slot, SkillHotbar[Slot].MainID, SkillHotbar[Slot].SubID, SelectedTargetCrowType, SelectedTargetID));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR USE_SKILL Role=%s Reason=InvalidSlot(%d)"), *QaRole, Slot));
			}
		}
		else if (Cmd == TEXT("PICKUP_NEAREST"))
		{
			const int32 DropCount = SpawnedItems.Num() + SpawnedMoney.Num();
			PickupNearestLoot();
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK PICKUP_NEAREST Role=%s NearbyDrops=%d"), *QaRole, DropCount));
		}
		else if (Cmd == TEXT("OPEN_SHOP"))
		{
			const FString Mode = Args.IsEmpty() ? TEXT("dialogue") : Args.ToLower();
			int32 NpcID = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : 0;
			int32 NpcMain = -1, NpcSub = -1;
			if (const FSyncedEntity* SelNpc = (NpcID > 0) ? SpawnedCrows.Find(NpcID) : nullptr)
			{
				NpcMain = SelNpc->NativeMainID;
				NpcSub = SelNpc->NativeSubID;
			}
			else
			{
				NpcID = ResolveNearestNpc(-1, -1, Mode);
				if (const FSyncedEntity* NearNpc = (NpcID > 0) ? SpawnedCrows.Find(NpcID) : nullptr)
				{
					NpcMain = NearNpc->NativeMainID;
					NpcSub = NearNpc->NativeSubID;
					SelectTarget(1, NpcID, NearNpc->DisplayName, NearNpc->Actor.Get(), NearNpc->NowHP, NearNpc->MaxHP);
				}
			}

			if (NpcID > 0 && ParityWindows.IsValid())
			{
				const FString NpcName = SelectedTargetName;
				const bool bHasCrowShop = (Net && Net->HasCrowSaleOrShop(NpcMain, NpcSub));
				if (Mode == TEXT("dialogue") || ((Mode == TEXT("market") || Mode == TEXT("npcshop") || Mode == TEXT("exchange")) && !bHasCrowShop))
				{
					OpenNpcDialog(NpcName, NpcID);
				}
				else if (Mode == TEXT("market"))
				{
					ParityWindows->OpenMarketForNpc(this, NpcMain, NpcSub, NpcID);
				}
				else if (Mode == TEXT("npcshop"))
				{
					ParityWindows->OpenNpcShopForNpc(this, NpcMain, NpcSub);
				}
				else if (Mode == TEXT("exchange"))
				{
					ParityWindows->OpenExchangeForNpc(this, NpcMain, NpcSub);
				}
				else
				{
					Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR OPEN_SHOP Role=%s UnknownMode='%s'"), *QaRole, *Mode));
					continue;
				}
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK OPEN_SHOP Role=%s Mode=%s NpcGlob=%d Native=(%d,%d)"),
					*QaRole, *Mode, NpcID, NpcMain, NpcSub));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR OPEN_SHOP Role=%s Reason=NoNpc Mode=%s"), *QaRole, *Mode));
			}
		}
		else if (Cmd == TEXT("SHOP_BUY"))
		{
			TArray<FString> Toks;
			Args.ParseIntoArrayWS(Toks);
			const int32 Tab = (Toks.Num() >= 1) ? FCString::Atoi(*Toks[0]) : 0;
			const int32 X = (Toks.Num() >= 2) ? FCString::Atoi(*Toks[1]) : 0;
			const int32 Y = (Toks.Num() >= 3) ? FCString::Atoi(*Toks[2]) : 0;
			int32 NpcID = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : ResolveNearestNpc(-1, -1, bNpcShopOpen ? TEXT("npcshop") : TEXT("market"));
			const FSyncedEntity* NpcEnt = (NpcID > 0) ? SpawnedCrows.Find(NpcID) : nullptr;
			if (Net && NpcEnt)
			{
				bool bSent = false;
				if (bNpcShopOpen)
				{
					const TArray<FRanNpcShopItemEntry> ShopItems = Net->GetCrowNpcShopItems(NpcEnt->NativeMainID, NpcEnt->NativeSubID);
					int32 ItemM = X, ItemS = Y, UseShopType = Tab;
					int32 MatchIdx = 0;
					for (const FRanNpcShopItemEntry& SE : ShopItems)
					{
						if (Tab < 0 || SE.ShopType == Tab)
						{
							if (SE.MainID == X && SE.SubID == Y)
							{
								ItemM = SE.MainID; ItemS = SE.SubID; UseShopType = SE.ShopType;
								break;
							}
							if (MatchIdx == X)
							{
								ItemM = SE.MainID; ItemS = SE.SubID; UseShopType = SE.ShopType;
							}
							MatchIdx++;
						}
					}
					bSent = Net->SendNpcShopPurchaseMoney(NpcEnt->NativeMainID, NpcEnt->NativeSubID, ItemM, ItemS, UseShopType);
					Audit(FString::Printf(TEXT("[Step10QA] %s SHOP_BUY Role=%s Kind=NpcShop Npc=(%d,%d) Item=(%d,%d) ShopType=%d Gold=%lld"),
						bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, NpcEnt->NativeMainID, NpcEnt->NativeSubID, ItemM, ItemS, UseShopType, LocalMoney));
				}
				else
				{
					bSent = Net->SendBuyFromNpc(NpcEnt->NativeMainID, NpcEnt->NativeSubID, NpcID, Tab, X, Y, 1);
					Audit(FString::Printf(TEXT("[Step10QA] %s SHOP_BUY Role=%s Kind=Market Npc=(%d,%d) Glob=%d Tab=%d Slot=(%d,%d) Gold=%lld"),
						bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, NpcEnt->NativeMainID, NpcEnt->NativeSubID, NpcID, Tab, X, Y, LocalMoney));
				}
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR SHOP_BUY Role=%s Reason=NoNpc"), *QaRole));
			}
		}
		else if (Cmd == TEXT("SHOP_SELL_FIRST"))
		{
			int32 NpcID = 0;
			if (Net && SelectedTargetCrowType == 1 && SelectedTargetID > 0)
			{
				if (const FSyncedEntity* SelEnt = SpawnedCrows.Find(SelectedTargetID))
				{
					if (Net->GetCrowSaleItems(SelEnt->NativeMainID, SelEnt->NativeSubID).Num() > 0)
					{
						NpcID = SelectedTargetID;
					}
				}
			}
			if (NpcID <= 0)
			{
				NpcID = ResolveNearestNpc(-1, -1, TEXT("market"));
				if (const FSyncedEntity* MarketEnt = (NpcID > 0) ? SpawnedCrows.Find(NpcID) : nullptr)
				{
					SelectTarget(1, NpcID, MarketEnt->DisplayName, MarketEnt->Actor.Get(), MarketEnt->NowHP, MarketEnt->MaxHP);
				}
			}
			const FSyncedEntity* NpcEnt = (NpcID > 0) ? SpawnedCrows.Find(NpcID) : nullptr;
			if (Net && NpcEnt && LocalInventory.Num() > 0)
			{
				const FRanInvenItemInfo& It = LocalInventory[0];
				const bool bSent = Net->SendSellItemToNpcWithIdViaHold(NpcEnt->NativeMainID, NpcEnt->NativeSubID, NpcID, It.PosX, It.PosY);
				Audit(FString::Printf(TEXT("[Step10QA] %s SHOP_SELL_FIRST Role=%s Npc=(%d,%d) Glob=%d BagPos=(%d,%d) Item=(%d,%d) Gold=%lld"),
					bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, NpcEnt->NativeMainID, NpcEnt->NativeSubID, NpcID, It.PosX, It.PosY, It.MainID, It.SubID, LocalMoney));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR SHOP_SELL_FIRST Role=%s Reason=NoMarketNpcOrEmptyBag"), *QaRole));
			}
		}
		else if (Cmd == TEXT("CLOSE_PANELS"))
		{
			CloseAllPanels();
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK CLOSE_PANELS Role=%s"), *QaRole));
		}
		else if (Cmd == TEXT("DUEL_REQ"))
		{
			if (SelectedTargetCrowType != 0 || SelectedTargetID <= 0)
			{
				for (const auto& Pair : SpawnedPlayers)
				{
					if (Pair.Key != CurrentGaeaID)
					{
						SelectTarget(0, Pair.Key, Pair.Value.DisplayName, Pair.Value.Actor.Get(), Pair.Value.NowHP, Pair.Value.MaxHP);
						break;
					}
				}
			}
			if (SelectedTargetCrowType == 0 && SelectedTargetID > 0)
			{
				OnDuelRequestClicked();
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK DUEL_REQ Role=%s TargetGaeaID=%d"), *QaRole, SelectedTargetID));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR DUEL_REQ Role=%s Reason=NoTargetPC"), *QaRole));
			}
		}
		else if (Cmd == TEXT("DUEL_ACCEPT"))
		{
			const int32 ReqID = (PendingConfrontRequesterID > 0) ? PendingConfrontRequesterID : (Net ? Net->GetPendingConfrontRequesterGaeaID() : 0);
			if (ReqID > 0)
			{
				PendingConfrontRequesterID = ReqID;
				OnDuelAcceptClicked();
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK DUEL_ACCEPT Role=%s RequesterGaeaID=%d"), *QaRole, ReqID));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR DUEL_ACCEPT Role=%s Reason=NoPendingInvite"), *QaRole));
			}
		}
		else if (Cmd == TEXT("TRADE_REQ"))
		{
			if (SelectedTargetCrowType != 0 || SelectedTargetID <= 0)
			{
				for (const auto& Pair : SpawnedPlayers)
				{
					if (Pair.Key != CurrentGaeaID)
					{
						SelectTarget(0, Pair.Key, Pair.Value.DisplayName, Pair.Value.Actor.Get(), Pair.Value.NowHP, Pair.Value.MaxHP);
						break;
					}
				}
			}
			if (SelectedTargetCrowType == 0 && SelectedTargetID > 0)
			{
				OnTradeRequestClicked();
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK TRADE_REQ Role=%s TargetGaeaID=%d"), *QaRole, SelectedTargetID));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR TRADE_REQ Role=%s Reason=NoTargetPC"), *QaRole));
			}
		}
		else if (Cmd == TEXT("TRADE_ACCEPT"))
		{
			if (PendingTradeRequesterID > 0)
			{
				const int32 ReqID = PendingTradeRequesterID;
				OnTradeAcceptClicked();
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK TRADE_ACCEPT Role=%s RequesterGaeaID=%d"), *QaRole, ReqID));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR TRADE_ACCEPT Role=%s Reason=NoPendingTrade"), *QaRole));
			}
		}
		else if (Cmd == TEXT("TRADE_OFFER_ITEM"))
		{
			int32 PickX = -1, PickY = -1, PickM = -1, PickS = -1;
			if (Net)
			{
				for (const FRanInvenItemInfo& It : LocalInventory)
				{
					if (It.MainID < 0 || It.SubID < 0 || It.TurnNum <= 0) continue;
					FRanItemStatMeta Stat;
					if (Net->GetItemStatMeta(It.MainID, It.SubID, Stat) && !Stat.CanTrade())
					{
						continue;
					}
					if (Net->GetItemGridFootprint(It.MainID, It.SubID) != FIntPoint(1, 1))
					{
						continue;
					}
					PickX = It.PosX; PickY = It.PosY; PickM = It.MainID; PickS = It.SubID;
					break;
				}
			}
			if (PickX >= 0 && PickY >= 0)
			{
				OnTradeOfferBagItemClicked(PickX, PickY);
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK TRADE_OFFER_ITEM Role=%s BagPos=(%d,%d) Item=(%d,%d)"),
					*QaRole, PickX, PickY, PickM, PickS));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR TRADE_OFFER_ITEM Role=%s Reason=NoTradeable1x1Item"), *QaRole));
			}
		}
		else if (Cmd == TEXT("TRADE_GOLD"))
		{
			const int64 Amt = FMath::Max<int64>(0, FCString::Atoi64(*Args));
			if (TradeGoldInputBox.IsValid())
			{
				TradeGoldInputBox->SetText(FText::FromString(FString::Printf(TEXT("%lld"), Amt)));
			}
			if (Net)
			{
				const bool bSent = Net->SendTradeMoney(Amt);
				Audit(FString::Printf(TEXT("[Step10QA] %s TRADE_GOLD Role=%s Amount=%lld"),
					bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, Amt));
			}
		}
		else if (Cmd == TEXT("TRADE_LOCK"))
		{
			OnTradeLockClicked();
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK TRADE_LOCK Role=%s"), *QaRole));
		}
		else if (Cmd == TEXT("TRADE_AGREE"))
		{
			OnTradeAgreeClicked();
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK TRADE_AGREE Role=%s"), *QaRole));
		}
		else if (Cmd == TEXT("PARTY_INVITE"))
		{
			OnPartyInviteClicked();
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK PARTY_INVITE Role=%s TargetID=%d"), *QaRole, SelectedTargetID));
		}
		else if (Cmd == TEXT("PARTY_ACCEPT"))
		{
			if (bHasPendingPartyInvite && PendingPartyMasterID > 0)
			{
				const int32 PID = PendingPartyID;
				const int32 MID = PendingPartyMasterID;
				OnPartyAcceptClicked();
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK PARTY_ACCEPT Role=%s PartyID=%d MasterID=%d"), *QaRole, PID, MID));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR PARTY_ACCEPT Role=%s Reason=NoPendingParty"), *QaRole));
			}
		}
		else if (Cmd == TEXT("PARTY_LEAVE"))
		{
			OnPartyLeaveClicked();
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK PARTY_LEAVE Role=%s"), *QaRole));
		}
		else if (Cmd == TEXT("CLUB_OPEN"))
		{
			bClubFullWindowOpen = true;
			RefreshPhase3EconomyUI();
			RefreshUIState();
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK CLUB_OPEN Role=%s ClubID=%d MarkVer=%d"),
				*QaRole, LocalClubInfo.ClubID, LocalClubInfo.MarkVer));
		}
		else if (Cmd == TEXT("CLUB_CREATE"))
		{
			const int32 NpcID = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : ResolveNearestNpc(-1, -1, FString());
			const FString ClubName = Args.IsEmpty() ? TEXT("UEZESTQaClub") : Args;
			if (Net)
			{
				const bool bSent = Net->SendClubCreate(NpcID, ClubName);
				Audit(FString::Printf(TEXT("[Step10QA] %s CLUB_CREATE Role=%s NpcGlob=%d Name='%s'"),
					bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, NpcID, *ClubName));
			}
		}
		else if (Cmd == TEXT("CLUB_INVITE"))
		{
			OnClubInviteClicked();
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK CLUB_INVITE Role=%s TargetID=%d"), *QaRole, SelectedTargetID));
		}
		else if (Cmd == TEXT("CLUB_ACCEPT"))
		{
			if (PendingClubInviteMasterID > 0)
			{
				const int32 MasterID = PendingClubInviteMasterID;
				OnClubInviteAnswerClicked(true);
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK CLUB_ACCEPT Role=%s MasterGaeaID=%d"), *QaRole, MasterID));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR CLUB_ACCEPT Role=%s Reason=NoPendingClubInvite"), *QaRole));
			}
		}
		else if (Cmd == TEXT("PMARKET_TITLE"))
		{
			const FString Title = Args.IsEmpty() ? TEXT("UEZEST QA Shop") : Args;
			if (PMarketTitleInputBox.IsValid())
			{
				PMarketTitleInputBox->SetText(FText::FromString(Title));
			}
			const bool bSent = Net ? Net->SendPrivateMarketTitle(Title) : false;
			Audit(FString::Printf(TEXT("[Step10QA] %s PMARKET_TITLE Role=%s Title='%s'"),
				bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, *Title));
		}
		else if (Cmd == TEXT("PMARKET_REG_FIRST"))
		{
			const int64 Price = FMath::Max<int64>(1, Args.IsEmpty() ? 10000 : FCString::Atoi64(*Args));
			if (PMarketPriceInputBox.IsValid())
			{
				PMarketPriceInputBox->SetText(FText::FromString(FString::Printf(TEXT("%lld"), Price)));
			}
			int32 RegX = -1, RegY = -1, RegM = -1, RegS = -1;
			for (const FRanInvenItemInfo& It : LocalInventory)
			{
				if (It.MainID < 0 || It.SubID < 0 || It.TurnNum <= 0) continue;
				if (Net)
				{
					FRanItemStatMeta Stat;
					if (Net->GetItemStatMeta(It.MainID, It.SubID, Stat))
					{
						if (Stat.ItemType == 21 || !Stat.CanTrade()) continue; // skip Private Market permit & untradeable items
					}
				}
				RegX = It.PosX; RegY = It.PosY; RegM = It.MainID; RegS = It.SubID;
				break;
			}
			if (RegX >= 0 && RegY >= 0)
			{
				OnPMarketRegisterBagItem(RegX, RegY);
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK PMARKET_REG_FIRST Role=%s BagPos=(%d,%d) Item=(%d,%d) Price=%lld"),
					*QaRole, RegX, RegY, RegM, RegS, Price));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR PMARKET_REG_FIRST Role=%s Reason=NoTradeableItem"), *QaRole));
			}
		}
		else if (Cmd == TEXT("PMARKET_OPEN"))
		{
			OnPMarketOpenStallClicked();
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK PMARKET_OPEN Role=%s"), *QaRole));
		}
		else if (Cmd == TEXT("PMARKET_INSPECT"))
		{
			int32 SellerID = Args.IsEmpty() ? 0 : FCString::Atoi(*Args);
			if (SellerID <= 0 && SelectedTargetCrowType == 0 && SelectedTargetID > 0)
			{
				SellerID = SelectedTargetID;
			}
			if (SellerID <= 0 && NearbyPMarketStalls.Num() > 0)
			{
				SellerID = NearbyPMarketStalls.CreateConstIterator()->Key;
			}
			if (SellerID <= 0 && Net)
			{
				for (const auto& Pair : Net->GetRemotePlayers())
				{
					if (Pair.Value.bPrivateMarketOpen)
					{
						SellerID = Pair.Key;
						break;
					}
				}
			}
			if (SellerID > 0)
			{
				InspectRemotePMarket(SellerID);
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK PMARKET_INSPECT Role=%s SellerGaeaID=%d"), *QaRole, SellerID));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR PMARKET_INSPECT Role=%s Reason=NoSellerFound"), *QaRole));
			}
		}
		else if (Cmd == TEXT("PMARKET_BUY_FIRST"))
		{
			bool bBought = false;
			for (const FRanPMarketItemInfo& B : ActiveBrowsePMarketItems)
			{
				if (!B.bSold && B.TurnNum > 0)
				{
					OnPMarketBuyItemClicked(B.SellerGaeaID, B.SaleX, B.SaleY, 1);
					Audit(FString::Printf(TEXT("[Step10QA] CMD_OK PMARKET_BUY_FIRST Role=%s Seller=%d Sale=(%d,%d) Item=(%d,%d) Price=%lld"),
						*QaRole, B.SellerGaeaID, B.SaleX, B.SaleY, B.MainID, B.SubID, B.Price));
					bBought = true;
					break;
				}
			}
			if (!bBought)
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR PMARKET_BUY_FIRST Role=%s Reason=NoBrowseItems Count=%d"),
					*QaRole, ActiveBrowsePMarketItems.Num()));
			}
		}
		else if (Cmd == TEXT("PMARKET_CLOSE"))
		{
			OnPMarketCloseStallClicked();
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK PMARKET_CLOSE Role=%s"), *QaRole));
		}
		else if (Cmd == TEXT("WARP_GATE"))
		{
			const int32 GateID = FCString::Atoi(*Args);
			if (GateID >= 0)
			{
				RequestWarpGate(GateID);
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK WARP_GATE Role=%s GateID=%d FromMap=(%d,%d)"),
					*QaRole, GateID, CurrentMapMain, CurrentMapSub));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR WARP_GATE Role=%s Reason=InvalidGate(%s)"), *QaRole, *Args));
			}
		}
		else if (Cmd == TEXT("BUS_TAKE"))
		{
			TArray<FString> Toks;
			Args.ParseIntoArrayWS(Toks);
			const int32 StationID = (Toks.Num() >= 1) ? FCString::Atoi(*Toks[0]) : 0;
			int32 NpcID = (Toks.Num() >= 2) ? FCString::Atoi(*Toks[1]) : 0;
			if (NpcID <= 0 && SelectedTargetCrowType == 1 && SelectedTargetID > 0)
			{
				NpcID = SelectedTargetID;
			}
			if (NpcID <= 0)
			{
				NpcID = ResolveNearestNpc(-1, -1, TEXT("dialogue"));
			}
			if (Net && NpcID > 0)
			{
				const bool bSent = Net->SendBusRequest(NpcID, StationID);
				Audit(FString::Printf(TEXT("[Step10QA] %s BUS_TAKE Role=%s NpcGlob=%d StationID=%d"),
					bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, NpcID, StationID));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR BUS_TAKE Role=%s Reason=NoNpc"), *QaRole));
			}
		}
		else if (Cmd == TEXT("USE_RECALL"))
		{
			int32 RecX = -1, RecY = -1;
			if (Net)
			{
				for (const FRanInvenItemInfo& It : LocalInventory)
				{
					if (It.MainID < 0 || It.SubID < 0 || It.TurnNum <= 0) continue;
					FString Stem; int32 IX = 0, IY = 0, IType = -1;
					Net->GetItemIconInfo(It.MainID, It.SubID, Stem, IX, IY, IType);
					if (IType != 4)
					{
						FRanItemStatMeta Stat;
						if (Net->GetItemStatMeta(It.MainID, It.SubID, Stat)) IType = Stat.ItemType;
					}
					if (IType == 4)
					{
						RecX = It.PosX; RecY = It.PosY;
						break;
					}
				}
			}
			if (Net && RecX >= 0 && RecY >= 0)
			{
				const bool bSent = Net->SendUseRecall(RecX, RecY);
				Audit(FString::Printf(TEXT("[Step10QA] %s USE_RECALL Role=%s BagPos=(%d,%d)"),
					bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, RecX, RecY));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR USE_RECALL Role=%s Reason=NoRecallItem"), *QaRole));
			}
		}
		else if (Cmd == TEXT("UI_SHOW"))
		{
			FString Panel = Args.ToLower().TrimStartAndEnd();
			Panel.ReplaceInline(TEXT("["), TEXT(""));
			Panel.ReplaceInline(TEXT("]"), TEXT(""));

			if (Panel == TEXT("i") || Panel == TEXT("inven") || Panel == TEXT("inventory"))
			{
				bInventoryOpen = true;
				RefreshInventoryUI();
			}
			else if (Panel == TEXT("k") || Panel == TEXT("skill") || Panel == TEXT("skills"))
			{
				bSkillWindowOpen = true;
				RefreshSkillWindowUI();
			}
			else if (Panel == TEXT("c") || Panel == TEXT("char") || Panel == TEXT("character"))
			{
				bCharacterOpen = true;
				RefreshCharacterUI();
			}
			else if (Panel == TEXT("t") || Panel == TEXT("quest"))
			{
				bQuestWindowOpen = true;
				if (ParityWindows.IsValid()) ParityWindows->RefreshQuestWindow(this);
			}
			else if (Panel == TEXT("m") || Panel == TEXT("map") || Panel == TEXT("worldmap"))
			{
				bLargeMapOpen = true;
				if (ParityWindows.IsValid()) ParityWindows->RefreshWorldMapWindow(this, true);
			}
			else if (Panel == TEXT("b") || Panel == TEXT("bank") || Panel == TEXT("itembank"))
			{
				bItemBankOpen = true;
				if (Net) Net->SendGetChargedItemFromDB();
				if (ParityWindows.IsValid()) ParityWindows->RefreshItemBankWindow(this);
			}
			else if (Panel == TEXT("u") || Panel == TEXT("mall") || Panel == TEXT("itemshop") || Panel == TEXT("liveshop"))
			{
				bItemMallOpen = true;
				if (Net && Net->IsConnected() && !IsDevToolsEnabled() && PhaseGWindows.IsValid())
				{
					PhaseGWindows->OpenWindowByKey(this, TEXT("gameitemshop"), true);
				}
			}
			else if (Panel == TEXT("l") || Panel == TEXT("locker") || Panel == TEXT("storage"))
			{
				bStorageOpen = true;
				OnRequestStorageClicked();
				RefreshPhase3EconomyUI();
			}
			else if (Panel == TEXT("g") || Panel == TEXT("club") || Panel == TEXT("guild"))
			{
				bClubFullWindowOpen = true;
				RefreshPhase3EconomyUI();
			}
			else if (Panel == TEXT("p") || Panel == TEXT("party"))
			{
				ActiveSocialMode = 1;
				RefreshSocialWindowUI();
			}
			else if (Panel == TEXT("pmarket") || Panel == TEXT("stall"))
			{
				bPMarketWindowOpen = true;
				RefreshPhase3EconomyUI();
			}
			else if (Panel == TEXT("trade"))
			{
				bTradeWindowOpen = true;
				RefreshPhase3EconomyUI();
			}
			else if (Panel == TEXT("war") || Panel == TEXT("tyranny"))
			{
				if (WarAndPetHelper.IsValid())
				{
					WarAndPetHelper->SetWarScoreboardOpen(this, true);
				}
			}
			else if (Panel == TEXT("o") || Panel == TEXT("settings"))
			{
				bSettingsOpen = true;
				RefreshSettingsUI();
			}
			else if (Panel == TEXT("menu") || Panel == TEXT("escmenu") || Panel == TEXT("gamemenu"))
			{
				bGameMenuOpen = true;
				bSettingsOpen = false;
			}
			else if (Panel == TEXT("charselect"))
			{
				UIPhase = 1;
				if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					RC->SetLobbyCameraMode(true, 148.0f);
				}
			}
			else if (Panel == TEXT("bus") || Panel == TEXT("busstation"))
			{
				if (ParityWindows.IsValid()) ParityWindows->OpenBusWindowForNpc(this, TEXT(""), 1, TEXT("busstation.ini"));
			}
			else if (Panel == TEXT("taxi"))
			{
				if (ParityWindows.IsValid()) ParityWindows->OpenTaxiWindow(this, 0, 0);
			}
			else if (Panel == TEXT("world") || Panel == TEXT("hud"))
			{
				UIPhase = 2;
				if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					RC->SetLobbyCameraMode(false);
				}
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR UI_SHOW Role=%s UnknownPanel='%s'"), *QaRole, *Args));
				continue;
			}
			RefreshUIState();
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK UI_SHOW Role=%s Panel=%s UIPhase=%d"), *QaRole, *Panel, UIPhase));
		}
		else if (Cmd == TEXT("BUS_OPEN"))
		{
			const FString BusSrc = Args.TrimStartAndEnd().IsEmpty() ? TEXT("busstation.ini") : Args.TrimStartAndEnd();
			int32 NpcID = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : ResolveNearestNpc(-1, -1, TEXT("dialogue"));
			if (ParityWindows.IsValid())
			{
				ParityWindows->OpenBusWindowForNpc(this, TEXT(""), NpcID, BusSrc);
				const int32 StopCount = Net ? Net->GetBusStopsForSource(BusSrc).Num() : 0;
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK BUS_OPEN Role=%s Source=%s NpcGlob=%d Stops=%d"), *QaRole, *BusSrc, NpcID, StopCount));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR BUS_OPEN Role=%s Reason=NoParityWindows"), *QaRole));
			}
		}
		else if (Cmd == TEXT("TAXI_OPEN"))
		{
			int32 CardX = -1, CardY = -1;
			if (Net)
			{
				for (const FRanInvenItemInfo& It : LocalInventory)
				{
					if (It.MainID < 0 || It.SubID < 0 || It.TurnNum <= 0) continue;
					FString Stem; int32 IX = 0, IY = 0, IType = -1;
					Net->GetItemIconInfo(It.MainID, It.SubID, Stem, IX, IY, IType);
					if (IType != 54)
					{
						FRanItemStatMeta Stat;
						if (Net->GetItemStatMeta(It.MainID, It.SubID, Stat)) IType = Stat.ItemType;
					}
					if (IType == 54)
					{
						CardX = It.PosX;
						CardY = It.PosY;
						break;
					}
				}
			}
			if (ParityWindows.IsValid())
			{
				ParityWindows->OpenTaxiWindow(this, CardX, CardY);
				const int32 StopCount = Net ? Net->GetTaxiStops().Num() : 0;
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK TAXI_OPEN Role=%s BagPos=(%d,%d) Stops=%d"), *QaRole, CardX, CardY, StopCount));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR TAXI_OPEN Role=%s Reason=NoParityWindows"), *QaRole));
			}
		}
		else if (Cmd == TEXT("TAXI_TAKE"))
		{
			TArray<FString> Toks;
			Args.ParseIntoArrayWS(Toks);
			const int32 StopListIdx = (Toks.Num() >= 1) ? FMath::Max(0, FCString::Atoi(*Toks[0])) : 0;
			int32 CardX = -1, CardY = -1;
			if (Net)
			{
				for (const FRanInvenItemInfo& It : LocalInventory)
				{
					if (It.MainID < 0 || It.SubID < 0 || It.TurnNum <= 0) continue;
					FString Stem; int32 IX = 0, IY = 0, IType = -1;
					Net->GetItemIconInfo(It.MainID, It.SubID, Stem, IX, IY, IType);
					if (IType != 54)
					{
						FRanItemStatMeta Stat;
						if (Net->GetItemStatMeta(It.MainID, It.SubID, Stat)) IType = Stat.ItemType;
					}
					if (IType == 54)
					{
						CardX = It.PosX;
						CardY = It.PosY;
						break;
					}
				}
			}
			const TArray<FRanTransportStop> TaxiStops = Net ? Net->GetTaxiStops() : TArray<FRanTransportStop>();
			int32 SelMapIdx = (Toks.Num() >= 2) ? FCString::Atoi(*Toks[1]) : -1;
			int32 SelStopIdx = (Toks.Num() >= 3) ? FCString::Atoi(*Toks[2]) : -1;
			if ((SelMapIdx < 0 || SelStopIdx < 0) && TaxiStops.IsValidIndex(StopListIdx))
			{
				SelMapIdx = TaxiStops[StopListIdx].TaxiMapIdx;
				SelStopIdx = TaxiStops[StopListIdx].TaxiStopIdx;
			}
			if (Net && CardX >= 0 && CardY >= 0 && SelMapIdx >= 0 && SelStopIdx >= 0)
			{
				const FVector RanPos = GetPawn()
					? URanNetBridgeSubsystem::UnrealPosToRanPos(GetPawn()->GetActorLocation())
					: Net->GetLastRanWorldPos();
				const bool bSent = Net->SendTaxiRequest(CardX, CardY, SelMapIdx, SelStopIdx, RanPos);
				Audit(FString::Printf(TEXT("[Step10QA] %s TAXI_TAKE Role=%s BagPos=(%d,%d) MapIdx=%d StopIdx=%d"),
					bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, CardX, CardY, SelMapIdx, SelStopIdx));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR TAXI_TAKE Role=%s Reason=%s"),
					*QaRole, (CardX < 0 || CardY < 0) ? TEXT("NoTaxiCard") : TEXT("NoStop")));
			}
		}
		else if (Cmd == TEXT("SET_OPTION_AUDIT"))
		{
			const int32 SetID = Args.TrimStartAndEnd().IsEmpty() ? 1 : FMath::Max(1, FCString::Atoi(*Args.TrimStartAndEnd()));
			FRanSetOptionEntry SetOpt;
			const bool bFound = Net && Net->GetSetOption(SetID, SetOpt);
			int32 TooltipLen = 0;
			if (ParityWindows.IsValid())
			{
				ParityWindows->BuildSetOptionTooltipAuditText(this, SetID, TooltipLen);
			}
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK SET_OPTION_AUDIT Role=%s SetID=%d Found=%d Name=%s Stages=%d TooltipLen=%d"),
				*QaRole, SetID, bFound ? 1 : 0, bFound ? *SetOpt.SetName : TEXT("none"), bFound ? SetOpt.Stages.Num() : 0, TooltipLen));
		}
		else if (Cmd == TEXT("PHASEE_AUDIT"))
		{
			bPhaseEAuditCompleted = false;
			PhaseEAuditTimer = 10.0f;
			const int32 SkFx = Net ? Net->GetSkillEffectsCount() : 0;
			const int32 EffCh = Net ? Net->GetEffectCharCount() : 0;
			const int32 AnimC = Net ? Net->GetAnimCfgCount() : 0;
			const int32 ExpRows = Net ? Net->GetExpTableCount() : 0;
			const int32 SetOpts = Net ? Net->GetSetOptionCount() : 0;
			const int32 Trans = Net ? Net->GetTransportStopCount() : 0;
			const int32 Aud = Net ? Net->GetAudioRegistryCount() : 0;
			const int64 ExpMax = Net ? Net->GetLocalExpMax() : LocalCharProfile.ExpMax;
			int32 TooltipLen = 0;
			if (ParityWindows.IsValid())
			{
				ParityWindows->BuildSetOptionTooltipAuditText(this, 1, TooltipLen);
			}
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK PHASEE_AUDIT Role=%s SkillFx=%d EffChar=%d AnimCfg=%d ExpRows=%d SetOpts=%d Trans=%d Audio=%d ExpNow=%lld ExpMax=%lld BarPct=%.4f TooltipLen=%d"),
				*QaRole, SkFx, EffCh, AnimC, ExpRows, SetOpts, Trans, Aud, LocalExp, ExpMax, LastExpBarPercent, TooltipLen));
		}
		else if (Cmd == TEXT("PHASEF_AUDIT"))
		{
			bPhaseFAuditCompleted = false;
			PhaseFAuditTimer = 10.0f;
			int32 ItemCpsTotal = 0, ItemCpsMapped = 0, AttBones = 0, AnimClips = 0, MapSounds = 0, CrowTotal = 0, CrowRigged = 0;
			if (Net)
			{
				Net->AuditPhaseFCoverage(ItemCpsTotal, ItemCpsMapped, AttBones, AnimClips, MapSounds, CrowTotal, CrowRigged);
			}
			int32 AmbDefs = 0, AmbActive = 0, AmbCulled = 0, AmbMissingWav = 0;
			FRanVfxAudioManager::GetLastAmbientSoundAuditStats(AmbDefs, AmbActive, AmbCulled, AmbMissingWav);
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK PHASEF_AUDIT Role=%s ItemCpsMapped=%d AttBones=%d AnimClips=%d MapSounds=%d CrowRigged=%d AmbientDefs=%d"),
				*QaRole, ItemCpsMapped, AttBones, AnimClips, MapSounds, CrowRigged, AmbDefs));
		}
		else if (Cmd == TEXT("SET_CAMERA"))
		{
			TArray<FString> Toks;
			Args.ParseIntoArrayWS(Toks);
			if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				const float Yaw = (Toks.Num() >= 1) ? FCString::Atof(*Toks[0]) : 0.0f;
				const float Pitch = (Toks.Num() >= 2) ? FCString::Atof(*Toks[1]) : -24.0f;
				const float Arm = (Toks.Num() >= 3) ? FCString::Atof(*Toks[2]) : 360.0f;
				RC->SetCameraOrbitAndDistance(Yaw, Pitch, Arm);
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK SET_CAMERA Role=%s Yaw=%.1f Pitch=%.1f Arm=%.1f"), *QaRole, Yaw, Pitch, Arm));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR SET_CAMERA Role=%s Reason=NoPawn"), *QaRole));
			}
		}
		else if (Cmd == TEXT("TOGGLE_VEHICLE"))
		{
			const bool bWantActive = Args.IsEmpty() ? true : (FCString::Atoi(*Args) != 0);
			bool bSent = false;
			if (Net && Net->IsFieldConnected())
			{
				bSent = Net->SendActiveVehicle(bWantActive);
			}
			if (ARanPlayerCharacter* RC = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				if (!bSent)
				{
					RC->ToggleVehicle(0);
				}
			}
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK TOGGLE_VEHICLE Role=%s Active=%d SentNet=%d"), *QaRole, bWantActive ? 1 : 0, bSent ? 1 : 0));
		}
		else if (Cmd == TEXT("USE_PET_CARD"))
		{
			int32 PetX = -1, PetY = -1, PetM = -1, PetS = -1;
			if (Net)
			{
				for (const FRanInvenItemInfo& It : LocalInventory)
				{
					if (It.MainID < 0 || It.SubID < 0 || It.TurnNum <= 0) continue;
					FRanItemStatMeta Stat;
					int32 IType = -1;
					if (Net->GetItemStatMeta(It.MainID, It.SubID, Stat)) IType = Stat.ItemType;
					if (IType == 27) // ITEM_PET_CARD
					{
						PetX = It.PosX; PetY = It.PosY; PetM = It.MainID; PetS = It.SubID;
						break;
					}
				}
			}
			if (Net && PetX >= 0 && PetY >= 0)
			{
				const bool bSent = Net->SendPetUseCard(PetX, PetY, false);
				Audit(FString::Printf(TEXT("[Step10QA] %s USE_PET_CARD Role=%s BagPos=(%d,%d) Item=(%d,%d)"),
					bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, PetX, PetY, PetM, PetS));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR USE_PET_CARD Role=%s Reason=NoPetCardInBag"), *QaRole));
			}
		}
		else if (Cmd == TEXT("CHAT_SEND"))
		{
			if (!Args.IsEmpty() && ChatInputBox.IsValid())
			{
				ChatInputBox->SetText(FText::FromString(Args));
				OnSendChatClicked();
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK CHAT_SEND Role=%s Msg='%s'"), *QaRole, *Args));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR CHAT_SEND Role=%s Reason=EmptyOrNoBox"), *QaRole));
			}
		}
		else if (Cmd == TEXT("EQUIP_BAG_VEHICLE"))
		{
			int32 VX = -1, VY = -1, VM = -1, VS = -1;
			if (Net)
			{
				for (const FRanInvenItemInfo& It : LocalInventory)
				{
					if (It.MainID < 0 || It.SubID < 0 || It.TurnNum <= 0) continue;
					FRanItemStatMeta Stat;
					if (Net->GetItemStatMeta(It.MainID, It.SubID, Stat) && Stat.ItemType == 30) // ITEM_VEHICLE
					{
						VX = It.PosX; VY = It.PosY; VM = It.MainID; VS = It.SubID;
						break;
					}
				}
			}
			if (Net && VX >= 0 && VY >= 0)
			{
				const bool bSent = Net->SendInvenToHold(VX, VY) && Net->SendHoldToSlot(13);
				Audit(FString::Printf(TEXT("[Step10QA] %s EQUIP_BAG_VEHICLE Role=%s BagPos=(%d,%d) Item=(%d,%d)"),
					bSent ? TEXT("CMD_OK") : TEXT("CMD_ERR"), *QaRole, VX, VY, VM, VS));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR EQUIP_BAG_VEHICLE Role=%s Reason=NoVehicleInBag"), *QaRole));
			}
		}
		else if (Cmd == TEXT("DROP_STATUS"))
		{
			Audit(FString::Printf(TEXT("[Step10QA] CMD_OK DROP_STATUS Role=%s Items=%d Money=%d"), *QaRole, SpawnedItems.Num(), SpawnedMoney.Num()));
		}
		else if (Cmd == TEXT("USE_LEARNED_SKILL"))
		{
			// Find first learned active skill that passes ValidateSkillUse for current equipped weapon
			int32 CastM = -1, CastS = -1;
			if (Net)
			{
				for (const FRanSkillInfo& LS : Net->GetCachedLearnedSkills())
				{
					if (Net->ValidateSkillUse(LS.MainID, LS.SubID, SelectedTargetCrowType, SelectedTargetID, 10.0f, LS.Level, true) == ERanSkillCheckResult::OK)
					{
						CastM = LS.MainID;
						CastS = LS.SubID;
						break;
					}
				}
			}
			if (CastM >= 0 && SkillHotbar.Num() > 0)
			{
				SkillHotbar[0].MainID = CastM;
				SkillHotbar[0].SubID = CastS;
				SkillHotbar[0].CooldownRemaining = 0.0f;
				TriggerSkillSlot(0);
				Audit(FString::Printf(TEXT("[Step10QA] CMD_OK USE_LEARNED_SKILL Role=%s Skill=(%d,%d) Target=(%d,%d)"),
					*QaRole, CastM, CastS, SelectedTargetCrowType, SelectedTargetID));
			}
			else
			{
				Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR USE_LEARNED_SKILL Role=%s Reason=NoMatchingLearnedSkill Count=%d"),
					*QaRole, Net ? Net->GetCachedLearnedSkills().Num() : 0));
			}
		}
		else if (FRanPhaseGAudit::HandleStep10Command(this, CmdLine, QaRole, Audit))
		{
			// Handled by Phase G audit module
		}
		else
		{
			Audit(FString::Printf(TEXT("[Step10QA] CMD_ERR UNKNOWN Role=%s Raw='%s'"), *QaRole, *CmdLine));
		}
	}
}

// ============================================================================
// Milestone M4 (v4.1.0 Style #3): Settings Toggles, Visuals Sync & CLI Hooks
// ============================================================================

namespace
{
	void WriteStyle3AuditFileLine(const FString& Line, bool bResetFirstTime)
	{
		static bool bClearedThisRun = false;
		const FString AuditPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanStyle3Audit.txt"));
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(AuditPath), true);
		const uint32 WriteFlags = (bResetFirstTime && !bClearedThisRun) ? FILEWRITE_None : FILEWRITE_Append;
		bClearedThisRun = true;
		FFileHelper::SaveStringToFile(
			Line + LINE_TERMINATOR,
			*AuditPath,
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
			&IFileManager::Get(),
			WriteFlags);
	}
}

bool ARanPlayerController::IsCurrentMapIndoor() const
{
	const FString ActiveStem = ActiveStreamedMapKey.IsEmpty() ? TEXT("w_school_01") : ActiveStreamedMapKey;
	bool bKnownIndoor = false;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			if (Net->IsMapIndoor(ActiveStem, bKnownIndoor))
			{
				return bKnownIndoor;
			}
		}
	}
	return bLastNightMapIndoor;
}

void ARanPlayerController::ApplyCurrentStyle3Visuals(bool bUpdateFoliage)
{
	UWorld* World = GetWorld();
	const bool bIndoor = IsCurrentMapIndoor();

	FRanStyle3Settings Settings;
	Settings.bGrassFoliageEnabled = bGrassFoliageEnabled;
	Settings.bWetRoadPbrEnabled = bWetRoadPbrEnabled;
	Settings.bMagicCircleVfxEnabled = bMagicCircleVfxEnabled;
	Settings.bVolumetricSunEnabled = bVolumetricSunEnabled;
	Settings.QualityPreset = FMath::Clamp(ActiveGraphicsQuality, 0, 3);
	Settings.LightingMood = FMath::Clamp(LightingMood, 0, 2);
	Settings.bNightMode = (Settings.LightingMood == 2);
	Settings.bIsIndoorMap = bIndoor;
	Settings.bWeatherRainEnabled = bWeatherRainEnabled;
	Settings.bCharRimAndDofEnabled = bCharRimAndDofEnabled;
	Settings.bCloudShadowsEnabled = bCloudShadowsEnabled;
	Settings.bAudioMuted = bAudioMuted;

	FRanStyle3VisualsManager::ApplyStyle3Visuals(World, Settings);

	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->SetStyle3MagicCircleState(bMagicCircleVfxEnabled, Settings.QualityPreset, UIPhase == 2);
	}

	if (TargetRingActor.IsValid() && SelectedTargetActor.IsValid())
	{
		UpdateTargetRing();
	}

	if (bUpdateFoliage && World)
	{
		const bool bShowGrass = !bIndoor && bGrassFoliageEnabled;
		const bool bShowDecals = !bIndoor && bWetRoadPbrEnabled;
		const bool bShowAmbient = !bIndoor && (bVolumetricSunEnabled || bGrassFoliageEnabled);

		if (bIndoor)
		{
			FRanFoliageScatterManager::UpdateFoliageVisibilityAndPreset(World, Settings.QualityPreset, false, false, false);
		}
		else if (bShowGrass && FRanFoliageScatterManager::GetActiveGrassInstanceCount(World) == 0)
		{
			RebuildActiveMapFoliage();
		}
		else
		{
			FRanFoliageScatterManager::UpdateFoliageVisibilityAndPreset(World, Settings.QualityPreset, bShowGrass, bShowDecals, bShowAmbient);
		}
	}
}

void ARanPlayerController::RebuildActiveMapFoliage()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FString ActiveStem = ActiveStreamedMapKey.IsEmpty() ? TEXT("w_school_01") : ActiveStreamedMapKey;
	const bool bIndoor = IsCurrentMapIndoor();
	if (bIndoor)
	{
		FRanFoliageScatterManager::ClearFoliage(World);
		return;
	}

	const FBox MapBounds = FRanMapVisualsHelper::ComputeActiveMapBounds(this);
	const FVector FocusCenter = GetPawn()
		? GetPawn()->GetActorLocation()
		: (MapBounds.IsValid ? MapBounds.GetCenter() : FVector::ZeroVector);

	FRanFoliageScatterManager::RebuildFoliageForMap(
		World,
		ActiveStem,
		bIndoor,
		ActiveGraphicsQuality,
		bGrassFoliageEnabled,
		MapBounds,
		FocusCenter,
		bWetRoadPbrEnabled,
		(bVolumetricSunEnabled || bGrassFoliageEnabled));
}

FReply ARanPlayerController::OnToggleGrassFoliageClicked()
{
	bGrassFoliageEnabled = !bGrassFoliageEnabled;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	ApplyCurrentStyle3Visuals(true);
	PersistLauncherSettings();
	RefreshSettingsUI();
	AppendChatLine(bGrassFoliageEnabled ? TEXT("[Style3] เปิดหญ้า 3D & พุ่มไม้ริมทางแล้ว") : TEXT("[Style3] ปิดหญ้า 3D แล้ว"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleWetRoadPbrClicked()
{
	bWetRoadPbrEnabled = !bWetRoadPbrEnabled;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	ApplyCurrentStyle3Visuals(false);
	PersistLauncherSettings();
	RefreshSettingsUI();
	AppendChatLine(bWetRoadPbrEnabled ? TEXT("[Style3] เปิดถนนเปียก & Normal PBR แล้ว") : TEXT("[Style3] ปิดถนนเปียก PBR แล้ว"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleMagicCircleVfxClicked()
{
	bMagicCircleVfxEnabled = !bMagicCircleVfxEnabled;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	ApplyCurrentStyle3Visuals(false);
	PersistLauncherSettings();
	RefreshSettingsUI();
	AppendChatLine(bMagicCircleVfxEnabled ? TEXT("[Style3] เปิดวงเวทเรืองแสง & ประกาย 3D แล้ว") : TEXT("[Style3] ปิดวงเวทเรืองแสงแล้ว"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleVolumetricSunClicked()
{
	bVolumetricSunEnabled = !bVolumetricSunEnabled;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	ApplyCurrentStyle3Visuals(false);
	PersistLauncherSettings();
	RefreshSettingsUI();
	AppendChatLine(bVolumetricSunEnabled ? TEXT("[Style3] เปิดลำแสงแดด & หมอกปริมาตรแล้ว") : TEXT("[Style3] ปิดลำแสงแดดแล้ว"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleCharRimAndDofClicked()
{
	bCharRimAndDofEnabled = !bCharRimAndDofEnabled;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	ApplyCurrentStyle3Visuals(false);
	RefreshUIState();
	PersistLauncherSettings();
	RefreshSettingsUI();
	AppendChatLine(bCharRimAndDofEnabled
		? TEXT("[Style3] เปิดแสงขอบตัวละคร & Soft DoF แล้ว")
		: TEXT("[Style3] ปิดแสงขอบตัวละคร & Soft DoF แล้ว"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleCombatShakeClicked()
{
	bCombatShakeEnabled = !bCombatShakeEnabled;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	PersistLauncherSettings();
	RefreshSettingsUI();
	AppendChatLine(bCombatShakeEnabled
		? TEXT("[Combat] เปิดกล้องสั่นเมื่อโจมตีคริติคอล (Crit Camera Shake) แล้ว")
		: TEXT("[Combat] ปิดกล้องสั่นเมื่อโจมตีคริติคอลแล้ว"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnSelectUiThemeClicked(int32 ThemeMode)
{
	const int32 NextTheme = FMath::Clamp(ThemeMode, 0, 1);
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	UiThemeMode = NextTheme;
	PersistLauncherSettings();
	RebuildSlateUI();
	UE_LOG(LogTemp, Display, TEXT("[M4UiTheme] UiTheme=%d"), UiThemeMode);
	AppendChatLine(UiThemeMode == 1
		? TEXT("[UI] เปลี่ยนธีม UI เป็น Soft / Modern Translucent (ใช้งานทันที)")
		: TEXT("[UI] เปลี่ยนธีม UI เป็น Classic RAN (ใช้งานทันที)"), 6);
	return FReply::Handled();
}

void ARanPlayerController::SpawnNpcParityTestActors()
{
	UWorld* World = GetWorld();
	APawn* MyPawn = GetPawn();
	if (!World || !MyPawn || SpawnedCrows.Num() > 0)
	{
		return;
	}

	struct FNpcParitySpec
	{
		int32 MainID;
		int32 SubID;
		const TCHAR* Stem;
	};
	static const FNpcParitySpec Specs[] =
	{
		{ 8,  13, TEXT("npc_cleaner") },
		{ 9,  70, TEXT("npc_ce_01")   },
		{ 14,  4, TEXT("npc_hr_01")   },
		{ 8,  10, TEXT("npc_danmal")  },
		{ 8,   1, TEXT("npc_wm")      },
		{ 9,   0, TEXT("npc_st")      }
	};

	const FVector PlayerLoc = MyPawn->GetActorLocation();
	FVector CamFwd = FVector(1.0, 0.0, 0.0);
	if (PlayerCameraManager)
	{
		CamFwd = FRotator(0.0f, PlayerCameraManager->GetCameraRotation().Yaw, 0.0f).Vector().GetSafeNormal2D();
	}
	else if (!MyPawn->GetActorForwardVector().GetSafeNormal2D().IsNearlyZero())
	{
		CamFwd = MyPawn->GetActorForwardVector().GetSafeNormal2D();
	}
	if (CamFwd.IsNearlyZero())
	{
		CamFwd = FVector(1.0, 0.0, 0.0);
	}
	const FVector CamRight = FVector::CrossProduct(FVector::UpVector, CamFwd).GetSafeNormal2D();
	const float FacePlayerYaw = (-CamFwd).Rotation().Yaw;

	for (int32 i = 0; i < UE_ARRAY_COUNT(Specs); ++i)
	{
		const double FwdDist = (i < 3) ? 240.0 : 335.0;
		const double RightDist = static_cast<double>((i % 3) - 1) * 105.0;
		const FVector CandidateXY = PlayerLoc + CamFwd * FwdDist + CamRight * RightDist;

		double FloorZ = PlayerLoc.Z - 52.0;
		FRanRemotePlayerManager::FindWalkableFloorZ(
			World,
			CandidateXY.X,
			CandidateXY.Y,
			PlayerLoc.Z + 450.0,
			PlayerLoc.Z - 650.0,
			PlayerLoc.Z - 52.0,
			MyPawn,
			FloorZ);

		FRanCrowInfo CrowInfo;
		CrowInfo.GlobID = 990001 + i;
		CrowInfo.NativeMainID = Specs[i].MainID;
		CrowInfo.NativeSubID = Specs[i].SubID;
		CrowInfo.RanPos = URanNetBridgeSubsystem::UnrealPosToRanPos(FVector(CandidateXY.X, CandidateXY.Y, FloorZ));
		CrowInfo.NowHP = 1000;
		CrowInfo.NowMP = 100;
		HandleCrowSpawned(CrowInfo);

		if (FSyncedEntity* Ent = SpawnedCrows.Find(CrowInfo.GlobID))
		{
			if (AActor* NpcActor = Ent->Actor.Get())
			{
				const FVector GroundedPos(CandidateXY.X, CandidateXY.Y, FloorZ + 52.0);
				Ent->TargetUEPos = GroundedPos;
				NpcActor->SetActorLocation(GroundedPos);
				NpcActor->SetActorRotation(FRotator(0.0f, FacePlayerYaw, 0.0f));

				float SpineUpZ = 1.0f;
				float HeightUE = 96.0f;
				FString MeshName = Specs[i].Stem;
				if (USkeletalMeshComponent* Skel = Ent->SkelMesh.Get(); Skel && Skel->IsVisible() && Skel->GetSkeletalMeshAsset())
				{
					MeshName = Skel->GetSkeletalMeshAsset()->GetName();
					if (Skel->GetBoneIndex(TEXT("Bip01_Head")) != INDEX_NONE && Skel->GetBoneIndex(TEXT("Bip01_L_Foot")) != INDEX_NONE)
					{
						const FVector HeadW = Skel->GetBoneLocation(TEXT("Bip01_Head"), EBoneSpaces::WorldSpace);
						const FVector FootW = Skel->GetBoneLocation(TEXT("Bip01_L_Foot"), EBoneSpaces::WorldSpace);
						const FVector Delta = HeadW - FootW;
						SpineUpZ = Delta.GetSafeNormal().Z;
						HeightUE = Delta.Size();
					}
					else
					{
						HeightUE = Skel->Bounds.BoxExtent.Z * 2.0f;
					}
				}
				else
				{
					TInlineComponentArray<UStaticMeshComponent*> StatComps;
					NpcActor->GetComponents(StatComps);
					for (const UStaticMeshComponent* SC : StatComps)
					{
						if (SC && SC->GetName().Equals(TEXT("RealCrowChfMesh")) && SC->GetStaticMesh())
						{
							MeshName = SC->GetStaticMesh()->GetName();
							HeightUE = SC->Bounds.BoxExtent.Z * 2.0f;
							break;
						}
					}
				}

				const FString ParityLine = FString::Printf(
					TEXT("[NpcParityAudit] Stem=%s ID=(%d,%d) Mesh=%s WorldZ=%.1f SpineUpZ=%.3f HeightUE=%.1f"),
					Specs[i].Stem, Specs[i].MainID, Specs[i].SubID, *MeshName, GroundedPos.Z, SpineUpZ, HeightUE);
				UE_LOG(LogTemp, Display, TEXT("%s"), *ParityLine);
				WriteStyle3AuditFileLine(ParityLine, true);
			}
		}
	}
}

void ARanPlayerController::OnStyle3ScreenshotCaptured(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	bool bSaved = false;
	if (!Style3PendingShotPath.IsEmpty() && Width > 0 && Height > 0 && Colors.Num() >= Width * Height)
	{
		TArray<FColor> OpaqueColors;
		OpaqueColors.SetNumUninitialized(Width * Height);
		for (int32 i = 0; i < Width * Height; ++i)
		{
			FColor C = Colors[i];
			C.A = 255;
			OpaqueColors[i] = C;
		}
		TArray64<uint8> PngBytes;
		FImageUtils::PNGCompressImageArray(Width, Height, MakeArrayView(OpaqueColors.GetData(), OpaqueColors.Num()), PngBytes);
		if (PngBytes.Num() > 0)
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Style3PendingShotPath), true);
			bSaved = FFileHelper::SaveArrayToFile(PngBytes, *Style3PendingShotPath);
		}
	}
	bStyle3ScreenshotCaptured = true;
	const FString Line = FString::Printf(TEXT("[Style3Audit] ScreenshotCaptured Width=%d Height=%d Saved=%d Path=%s"),
		Width, Height, bSaved ? 1 : 0, *Style3PendingShotPath);
	UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
	WriteStyle3AuditFileLine(Line, false);
}

void ARanPlayerController::TickStyle3CliHooks(float DeltaTime)
{
	const bool bHasStyle3 = FParse::Param(FCommandLine::Get(), TEXT("RanTestStyle3"));
	const bool bHasAudit = FParse::Param(FCommandLine::Get(), TEXT("RanTestStyle3Audit"));
	const bool bHasNpcParity = FParse::Param(FCommandLine::Get(), TEXT("RanTestNpcParity"));
	const bool bHasShowSettings = FParse::Param(FCommandLine::Get(), TEXT("RanTestShowSettings"));
	int32 CliTestUiTheme = -1;
	const bool bHasTestUiTheme = FParse::Value(FCommandLine::Get(), TEXT("RanTestUiTheme="), CliTestUiTheme) && CliTestUiTheme >= 0 && CliTestUiTheme <= 1;
	FString ShotArg;
	const bool bHasShot = FParse::Value(FCommandLine::Get(), TEXT("RanTestShot="), ShotArg) && !ShotArg.TrimStartAndEnd().IsEmpty();

	if (!bHasStyle3 && !bHasAudit && !bHasNpcParity && !bHasShot && !bHasShowSettings && !bHasTestUiTheme)
	{
		return;
	}

	if (UIPhase != 2)
	{
		return;
	}

	Style3CliSettleTimer += DeltaTime;

	if (bHasNpcParity && !bStyle3CliNpcSpawned && Style3CliSettleTimer >= 0.25f)
	{
		bStyle3CliNpcSpawned = true;
		SpawnNpcParityTestActors();
	}

	if (bHasTestUiTheme && !bUiThemeCliApplied && Style3CliSettleTimer >= 3.65f)
	{
		bUiThemeCliApplied = true;
		UiThemeMode = FMath::Clamp(CliTestUiTheme, 0, 1);
		RebuildSlateUI();
		UE_LOG(LogTemp, Display, TEXT("[M4UiTheme] UiTheme=%d"), UiThemeMode);
		WriteStyle3AuditFileLine(FString::Printf(TEXT("[M4UiTheme] UiTheme=%d"), UiThemeMode), false);
	}

	if (!bStyle3CliInitialized && Style3CliSettleTimer >= 3.8f)
	{
		bStyle3CliInitialized = true;

		FString PanelsPage;
		FParse::Value(FCommandLine::Get(), TEXT("RanTestPanelsPage="), PanelsPage);
		PanelsPage = PanelsPage.TrimStartAndEnd().ToLower();
		const bool bWantSettingsOpen = FParse::Param(FCommandLine::Get(), TEXT("RanTestShowSettings"));
		if (bWantSettingsOpen)
		{
			bGameMenuOpen = false;
			bSettingsOpen = true;
			RefreshSettingsUI();
			RefreshUIState();
		}
		else if (FParse::Param(FCommandLine::Get(), TEXT("RanTestPanels")) && PanelsPage == TEXT("menu"))
		{
			bSettingsOpen = false;
			bGameMenuOpen = true;
			RefreshUIState();
		}
		if (PanelsPage == TEXT("skill"))
		{
			ToggleSkillWindow();
		}
		int32 TestPetType = -1;
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestPet="), TestPetType) && TestPetType >= 0)
		{
			if (WarAndPetHelper.IsValid())
			{
				// Simulate real server SNETPET_REQ_USEPETCARD_FB with DB PetID=1 (previously spawned katana sword!) and PetType=TestPetType
				WarAndPetHelper->HandlePetStateChanged(this, true, 9001, 1, TestPetType, 0);
			}
		}

		// v4.9.3 QA hook: spawn authentic dropped items & gold beside player to visually verify drop meshes + Thai Slate labels
		if (FParse::Param(FCommandLine::Get(), TEXT("RanTestDropSample")) && GetPawn())
		{
			const FVector P = GetPawn()->GetActorLocation();
			auto SpawnSampleItem = [&](int32 FakeGlobID, int32 MID, int32 SID, int32 Qty, const FVector& Offset)
			{
				FRanDropItemInfo Info;
				Info.GlobID = FakeGlobID;
				Info.NativeMainID = MID;
				Info.NativeSubID = SID;
				Info.TurnNum = Qty;
				Info.RanPos = URanNetBridgeSubsystem::UnrealPosToRanPos(P + Offset);
				HandleDropItemSpawned(Info);
			};
			// (0,23)=nd_item / potion or bag, (1,20)=nd_cloth, (11,0)=d_ron0001, (71,0)=d_isc0001 + Money 5000
			SpawnSampleItem(99001, 20, 0, 1, FVector(95.0, -75.0, 0.0));    // SP/HP Potion (Thai name!)
			SpawnSampleItem(99002, 1, 20, 1, FVector(120.0, -10.0, 0.0));   // Cloth drop (nd_cloth)
			SpawnSampleItem(99003, 11, 0, 3, FVector(110.0, 65.0, 0.0));    // Grind stone (d_ron0001)
			FRanDropMoneyInfo MInfo;
			MInfo.GlobID = 99004;
			MInfo.Amount = 5000;
			MInfo.RanPos = URanNetBridgeSubsystem::UnrealPosToRanPos(P + FVector(65.0, 115.0, 0.0));
			HandleDropMoneySpawned(MInfo);
		}

		ApplyCurrentStyle3Visuals(false);
	}

	// v4.9.3 QA hook: trigger live skill animation + 3D projectile + .egp VFX right before capture (~3.92s)
	{
		static bool bRanTestSkillFired = false;
		FString SkillArg;
		if (!bRanTestSkillFired && Style3CliSettleTimer >= 3.92f && FParse::Value(FCommandLine::Get(), TEXT("RanTestSkillVfx="), SkillArg))
		{
			bRanTestSkillFired = true;
			FString LeftS, RightS;
			int32 SkM = 36, SkS = 14;
			if (SkillArg.Split(TEXT(","), &LeftS, &RightS))
			{
				SkM = FCString::Atoi(*LeftS.TrimStartAndEnd());
				SkS = FCString::Atoi(*RightS.TrimStartAndEnd());
			}
			if (ARanPlayerCharacter* LocalRan = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				const FVector CasterLoc = LocalRan->GetActorLocation();
				FVector TargetLoc = CasterLoc + LocalRan->GetActorForwardVector() * 320.0;
				// Prefer nearest live mob in range so VFX fires cleanly at a real target!
				float BestD2 = 700.0f * 700.0f;
				for (const auto& Pair : SpawnedCrows)
				{
					if (Pair.Value.CrowType == 2 && !Pair.Value.bIsDead && Pair.Value.Actor.IsValid())
					{
						const FVector MLoc = Pair.Value.Actor->GetActorLocation();
						const float D2 = static_cast<float>(FVector::DistSquared2D(CasterLoc, MLoc));
						if (D2 > 80.0f * 80.0f && D2 < BestD2)
						{
							BestD2 = D2;
							TargetLoc = MLoc;
						}
					}
				}
				const FVector AimDir = TargetLoc - CasterLoc;
				if (AimDir.Size2D() > 5.0f)
				{
					LocalRan->SetActorRotation(FRotator(0.0f, AimDir.Rotation().Yaw, 0.0f));
				}
				LocalRan->TriggerSkillAnimVariant(SkM, SkS);
				TriggerSkillVfxForSkill(SkM, SkS, TargetLoc, CasterLoc);
			}
		}
	}

	if (bHasAudit && !bStyle3AuditLogged && Style3CliSettleTimer >= 3.9f)
	{
		bStyle3AuditLogged = true;
		const FString ActiveStem = ActiveStreamedMapKey.IsEmpty() ? TEXT("w_school_01") : ActiveStreamedMapKey;
		const bool bIndoor = IsCurrentMapIndoor();
		const int32 GrassCount = FRanFoliageScatterManager::GetActiveGrassInstanceCount(GetWorld());
		const int32 FlowerCount = FRanFoliageScatterManager::GetActiveFlowerInstanceCount(GetWorld());
		const int32 DecalCount = FRanFoliageScatterManager::GetActiveDecalCount(GetWorld());
		const FRanStyle3VisualState S = FRanStyle3VisualsManager::QueryCurrentVisualState(GetWorld(), GetPawn());
		const bool bWaterLumenOk = (LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanWater_Lumen.M_RanWater_Lumen")) != nullptr);

		const FString AuditLine = FString::Printf(
			TEXT("[Style3Audit] MapStem=%s IsIndoor=%d Preset=%d GrassInstances=%d FlowerInstances=%d WetRoadEnabled=%d MagicCircleActive=%d MagicCircleGlowIntensity=%.2f SparksRate=%.2f VolSunShafts=%d VolFog=%.1f GrassToggle=%d WetRoadToggle=%d MagicCircleToggle=%d VolSunToggle=%d Night=%d LightingMood=%d WeatherRain=%d VolClouds=%d CharRim=%d NpcDof=%d CombatShake=%d UiTheme=%d Decals=%d WaterLumen=%d"),
			*ActiveStem,
			bIndoor ? 1 : 0,
			S.Preset,
			GrassCount,
			FlowerCount,
			(S.WetRoadEnabled > 0.5f) ? 1 : 0,
			S.bMagicCircleActive ? 1 : 0,
			S.MagicCircleGlowIntensity,
			S.SparksSpawnRateScale,
			S.bLightShaftsActive ? 1 : 0,
			S.VolumetricFogDistance,
			bGrassFoliageEnabled ? 1 : 0,
			bWetRoadPbrEnabled ? 1 : 0,
			bMagicCircleVfxEnabled ? 1 : 0,
			bVolumetricSunEnabled ? 1 : 0,
			(S.LightingMood == 2) ? 1 : 0,
			S.LightingMood,
			S.bWeatherRainActive ? 1 : 0,
			S.bVolumetricCloudsActive ? 1 : 0,
			S.bCharRimActive ? 1 : 0,
			(bCharRimAndDofEnabled && S.Preset >= 2) ? 1 : 0,
			bCombatShakeEnabled ? 1 : 0,
			UiThemeMode,
			DecalCount,
			bWaterLumenOk ? 1 : 0);

		WriteStyle3AuditFileLine(AuditLine, true);
		UE_LOG(LogTemp, Display, TEXT("%s"), *AuditLine);
		if (IsStyle3AuditEnabled())
		{
			AppendChatLine(AuditLine, 6);
		}
	}

	if (bHasShot && Style3CliSettleTimer >= 4.1f)
	{
		if (!bStyle3ScreenshotRequested)
		{
			bStyle3ScreenshotRequested = true;
			Style3ScreenshotWaitTimer = 0.0f;
			Style3PostCaptureExitDelay = 0.0f;

			FString CleanShot = ShotArg.TrimStartAndEnd();
			CleanShot.TrimQuotesInline();
			FString ShotDir;
			FParse::Value(FCommandLine::Get(), TEXT("RanTestShotDir="), ShotDir);
			ShotDir = ShotDir.TrimStartAndEnd();
			ShotDir.TrimQuotesInline();

			FString FullShotPath;
			if (!FPaths::IsRelative(CleanShot))
			{
				FullShotPath = CleanShot;
			}
			else if (!ShotDir.IsEmpty())
			{
				FullShotPath = FPaths::Combine(ShotDir, CleanShot);
			}
			else
			{
				FullShotPath = FPaths::Combine(FPaths::ScreenShotDir(), CleanShot);
			}
			if (FPaths::GetExtension(FullShotPath).IsEmpty())
			{
				FullShotPath += TEXT(".png");
			}
			Style3PendingShotPath = FullShotPath;
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(FullShotPath), true);

			if (Style3ScreenshotDelegateHandle.IsValid())
			{
				UGameViewportClient::OnScreenshotCaptured().Remove(Style3ScreenshotDelegateHandle);
				Style3ScreenshotDelegateHandle.Reset();
			}
			Style3ScreenshotDelegateHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(
				this, &ARanPlayerController::OnStyle3ScreenshotCaptured);

			FScreenshotRequest::RequestScreenshot(FullShotPath, true, false);
			const FString ReqLine = FString::Printf(TEXT("[Style3Audit] ScreenshotRequested Path=%s"), *FullShotPath);
			UE_LOG(LogTemp, Display, TEXT("%s"), *ReqLine);
			WriteStyle3AuditFileLine(ReqLine, false);
		}
		else if (bStyle3ScreenshotCaptured)
		{
			Style3PostCaptureExitDelay += DeltaTime;
			if (Style3PostCaptureExitDelay >= 0.25f)
			{
				if (Style3ScreenshotDelegateHandle.IsValid())
				{
					UGameViewportClient::OnScreenshotCaptured().Remove(Style3ScreenshotDelegateHandle);
					Style3ScreenshotDelegateHandle.Reset();
				}
				FGenericPlatformMisc::RequestExit(false);
			}
		}
		else
		{
			Style3ScreenshotWaitTimer += DeltaTime;
			if (Style3ScreenshotWaitTimer >= 6.0f)
			{
				if (Style3ScreenshotDelegateHandle.IsValid())
				{
					UGameViewportClient::OnScreenshotCaptured().Remove(Style3ScreenshotDelegateHandle);
					Style3ScreenshotDelegateHandle.Reset();
				}
				const FString TimeoutLine = TEXT("[Style3Audit] ScreenshotWaitTimeout=6.0s Exiting");
				UE_LOG(LogTemp, Warning, TEXT("%s"), *TimeoutLine);
				WriteStyle3AuditFileLine(TimeoutLine, false);
				FGenericPlatformMisc::RequestExit(false);
			}
		}
	}
}
