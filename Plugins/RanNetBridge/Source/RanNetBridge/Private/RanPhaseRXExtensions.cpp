#include "RanGameMode.h"
#include "RanCharacterAppearance.h"
#include "RanMapVisualsHelper.h"
#include "RanNetBridgeSubsystem.h"
#include "RanNpcAnimHelper.h"
#include "RanPlayerCharacter.h"
#include "RanRemotePlayerManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimSequence.h"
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

	// 1. Phase T: Compact Tyranny War Top-Center Status Bar
	SAssignNew(TyrannyHudBox, SBox)
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(RxSRGB(14, 18, 28, 210))
		.Padding(FMargin(10.0f, 3.0f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
			[
				SAssignNew(TyrannyTimerText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("[Tyranny War] SG 1 | MP 1 | PHX 1  •  30:00")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 218, 110)))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
			[
				MakeRxBtn(TEXT("ร่วมสงคราม"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTyrannyJoinClicked))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeRxBtn(TEXT("บอท [H]"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleAutoBotClicked))
			]
		]
	];

	// 2. Phase R: NPC Dialog Window
	SAssignNew(NpcDialogBox, SBox)
	.WidthOverride(300.0f)
	[
		MakeCard(TEXT("สนทนากับ NPC"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 8)
			[
				SAssignNew(NpcDialogTitleText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("สวัสดีนักเรียน! ต้องการรับบริการด้านใด?")))
				.ColorAndOpacity(FSlateColor(RxSRGB(232, 236, 244)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("1. เปิดร้านค้า NPC (ซื้อ/ขายไอเท็ม)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnNpcDialogAction, 1)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("2. รับ/ส่งเควสต์ประจำสถาบัน [T]"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnNpcDialogAction, 2)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("3. เปิดคลังเก็บของ (Locker/Item Bank) [L]"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnNpcDialogAction, 3)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("4. รถบัสวาร์ปไปตลาดปลอดภาษี (Market)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnNpcDialogAction, 4)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("5. ตีบวกอาวุธ / ผสมไอเท็ม [U]"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnNpcDialogAction, 5)) ],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnNpcDialogAction, 0))
	];

	// 3. Phase R: Quest Tracker Window [T]
	SAssignNew(QuestPanelBox, SBox)
	.WidthOverride(320.0f)
	[
		MakeCard(TEXT("ภารกิจ / เควสต์ [T]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 8)
			[
				SAssignNew(QuestBodyText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("[กำลังทำ] เควสต์ฝึกหัดสถาบัน Sacred Gate\n• กำจัดอันธพาลในลานโรงเรียน: 3 / 10\n• รางวัล: +5,000 EXP | +10,000 Gold\n\n[เควสต์รอง] ส่งของที่ตลาดปลอดภาษี (Market Place)")))
				.ColorAndOpacity(FSlateColor(RxSRGB(230, 236, 245)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("รับรางวัลเควสต์ / อัปเดตภารกิจ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnQuestActionClicked, 1)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("วาร์ปไปจุดทำเควสต์"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnQuestActionClicked, 2)) ],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnQuestActionClicked, 0))
	];

	// 4. Phase U: Grinding / Weapon Upgrade & Compound Window [U]
	SAssignNew(UpgradePanelBox, SBox)
	.WidthOverride(320.0f)
	[
		MakeCard(TEXT("ตีบวกอาวุธ & ผสมไอเท็ม [U]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 8)
			[
				SAssignNew(UpgradeStatusText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("อาวุธปัจจุบัน: ระดับ +0\nออร่าตีบวก: +7 ฟ้า | +9 ทอง | +11 ม่วงแดง | +15 โซลาร์\nอัตราสำเร็จ: 100% (โหมดทดสอบ UE5)")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 232, 160)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[ MakeRxBtn(TEXT("ตีบวกอาวุธ +1 ระดับ (Grind)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnUpgradeAttemptClicked)) ],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnNpcDialogAction, 10))
	];

	// 5. Phase S/U/X: Item Mall, Vehicles, Wings, Pet & Market Search Window [B]
	SAssignNew(ItemMallPanelBox, SBox)
	.WidthOverride(350.0f)
	[
		MakeCard(TEXT("Item Mall • พาหนะ • สัตว์เลี้ยง • ค้นหาตลาด [B]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 6)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
				[
					SAssignNew(MarketSearchBox, SEditableTextBox)
					.Font(BodyFont)
					.HintText(FText::FromString(TEXT("ค้นหาไอเท็มในตลาดปลอดภาษี...")))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeRxBtn(TEXT("ค้นหา"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnMarketSearchClicked))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				SAssignNew(MarketSearchResultText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("เลือกสวมใส่พาหนะ ปีก สัตว์เลี้ยง หรือกด [V] เพื่อขี่รถทันที")))
				.ColorAndOpacity(FSlateColor(RxSRGB(180, 225, 255)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("ขี่มอเตอร์ไซค์ Astral Bike 3D [V] (ความเร็ว +80%)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnItemMallSelectClicked, 1)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("ขี่บอร์ด Hoverboard 3D (ความเร็ว +80%)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnItemMallSelectClicked, 2)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("สวม/ถอด ปีกฟีนิกซ์ 3D (Phoenix Wings)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnItemMallSelectClicked, 3)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("เรียก/เก็บ สัตว์เลี้ยง 3D (เก็บของอัตโนมัติ)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnItemMallSelectClicked, 4)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("รับของขวัญจาก Item Bank (ส่งลิงก์ลงแชท)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnItemMallSelectClicked, 5)) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ลองสวมชุดเกราะ & คอสตูม 3D แยกชิ้น (SetLeaderPoseComponent):")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 224, 130)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 2, 0)[ MakeRxBtn(TEXT("ชุด Dandy"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTryArmorPresetClicked, 3)) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2, 0, 2, 0)[ MakeRxBtn(TEXT("ชุดนักเรียน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTryArmorPresetClicked, 1)) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2, 0, 2, 0)[ MakeRxBtn(TEXT("ชุด 10Y"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTryArmorPresetClicked, 2)) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0, 0, 0)[ MakeRxBtn(TEXT("ถอด"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTryArmorPresetClicked, 0)) ]
			],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnItemMallSelectClicked, 0))
	];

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
					.HintText(FText::FromString(TEXT("ตั้งชื่อร้านของคุณ (เช่น ขายอาวุธ +9 ราคาถูก)...")))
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
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เลือกไอเท็มจากกระเป๋าเพื่อวางขาย:")))
				.ColorAndOpacity(FSlateColor(RxSRGB(175, 220, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight().MaxHeight(105.0f)
			[
				SAssignNew(PMarketBagQuickListBox, SVerticalBox)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("สินค้าที่วางขายในร้านของเรา:")))
				.ColorAndOpacity(FSlateColor(RxSRGB(160, 255, 185)))
			]
			+ SVerticalBox::Slot().AutoHeight().MaxHeight(90.0f)
			[
				SAssignNew(PMarketMyStallListBox, SVerticalBox)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ร้านค้าผู้เล่นใกล้เคียง (คลิกเพื่อดูและซื้อ):")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 210, 140)))
			]
			+ SVerticalBox::Slot().AutoHeight().MaxHeight(110.0f)
			[
				SAssignNew(PMarketBrowseListBox, SVerticalBox)
			],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnTogglePrivateMarketClicked))
	];

	// 7. Step 3: Upgraded 2-Sided Trade Window (แลกเปลี่ยน 2 ฝั่ง + ใส่เงิน + ล็อก + ตกลง)
	SAssignNew(TradeFullWindowBox, SBox)
	.WidthOverride(440.0f)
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
						+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ฝั่งของเรา (My Offer)"))).ColorAndOpacity(FSlateColor(RxSRGB(140, 235, 255))) ]
						+ SVerticalBox::Slot().AutoHeight().MinHeight(64.0f)[ SAssignNew(TradeMyOfferListBox, SVerticalBox) ]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(4, 0, 0, 0)
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(28, 22, 34, 210)).Padding(FMargin(6.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ฝั่งคู่ค้า (Partner Offer)"))).ColorAndOpacity(FSlateColor(RxSRGB(255, 195, 130))) ]
						+ SVerticalBox::Slot().AutoHeight().MinHeight(64.0f)[ SAssignNew(TradePartnerOfferListBox, SVerticalBox) ]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("คลิกไอเท็มจากกระเป๋าเพื่อเพิ่มลงช่องแลกเปลี่ยน:"))).ColorAndOpacity(FSlateColor(RxSRGB(185, 215, 240)))
			]
			+ SVerticalBox::Slot().AutoHeight().MaxHeight(85.0f)
			[
				SAssignNew(TradeBagQuickListBox, SVerticalBox)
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

	// 8. Step 3: Upgraded Interactive Locker / Storage Window [L] (ฝาก-ถอนไอเท็มและเงิน)
	SAssignNew(LockerFullWindowBox, SBox)
	.WidthOverride(410.0f)
	[
		MakeCard(TEXT("คลังเก็บของ (Locker / Storage) [L]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 2, 0)[ MakeRxBtn(TEXT("คลังช่อง 1"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageChannelClicked, 0)) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2, 0, 2, 0)[ MakeRxBtn(TEXT("คลังช่อง 2"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageChannelClicked, 1)) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2, 0, 0, 0)[ MakeRxBtn(TEXT("คลังช่อง 3"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageChannelClicked, 2)) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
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
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ไอเท็มในคลัง (คลิกเพื่อถอนเข้ากระเป๋า):"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 245, 190)))
			]
			+ SVerticalBox::Slot().AutoHeight().MaxHeight(105.0f)
			[
				SAssignNew(LockerItemListBox, SVerticalBox)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ฝากไอเท็มจากกระเป๋าเข้าคลัง:"))).ColorAndOpacity(FSlateColor(RxSRGB(175, 215, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight().MaxHeight(95.0f)
			[
				SAssignNew(LockerBagQuickListBox, SVerticalBox)
			],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleStorageClicked))
	];

	// 9. Step 3: Live Party Member HP Overlay HUD (ซ้ายบน ใต้แถบสเตตัส)
	SAssignNew(PartyOverlayHudBox, SBox)
	.WidthOverride(195.0f)
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(RxSRGB(12, 16, 24, 190))
		.Padding(FMargin(6.0f, 4.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("สมาชิกปาร์ตี้ [P]"))).ColorAndOpacity(FSlateColor(RxSRGB(130, 235, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(PartyOverlayListBox, SVerticalBox)
			]
		]
	];

	// 10. Step 3: Upgraded Club / Guild Window [G] (ข้อมูลคลับ + ประกาศคลับ + รายชื่อสมาชิก)
	SAssignNew(ClubFullWindowBox, SBox)
	.WidthOverride(370.0f)
	[
		MakeCard(TEXT("คลับ / กิลด์ (Club Management) [G]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 4)
			[
				SAssignNew(ClubHeaderText, STextBlock)
				.Font(BodyFont)
				.Text(FText::FromString(TEXT("สถานะ: ยังไม่ได้สังกัดคลับ\nหัวหน้าคลับ: - | ระดับ: 0")))
				.ColorAndOpacity(FSlateColor(RxSRGB(235, 240, 248)))
				.AutoWrapText(true)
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
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("รายชื่อสมาชิกคลับ:"))).ColorAndOpacity(FSlateColor(RxSRGB(255, 224, 130)))
			]
			+ SVerticalBox::Slot().AutoHeight().MaxHeight(105.0f)
			[
				SAssignNew(ClubMemberListBox, SVerticalBox)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 3, 0)[ MakeRxBtn(TEXT("สร้างคลับ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubCreateClicked)) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(3, 0, 3, 0)[ MakeRxBtn(TEXT("ชวนเป้าหมาย"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubInviteClicked)) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(3, 0, 0, 0)[ MakeRxBtn(TEXT("ออกจากคลับ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubLeaveClicked)) ]
			],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnOpenSocialWindowClicked, 2))
	];

	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.0f, 4.0f, 0.0f, 0.0f)[ TyrannyHudBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(62.0f, 132.0f, 0.0f, 0.0f)[ PartyOverlayHudBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ NpcDialogBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(18.0f, 0.0f, 0.0f, 0.0f)[ QuestPanelBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.0f, 0.0f, 180.0f, 0.0f)[ UpgradePanelBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(180.0f, 0.0f, 0.0f, 0.0f)[ ItemMallPanelBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(64.0f, 0.0f, 0.0f, 0.0f)[ PMarketWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ TradeFullWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.0f, 0.0f, 64.0f, 0.0f)[ LockerFullWindowBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.0f, 30.0f, 0.0f, 0.0f)[ ClubFullWindowBox.ToSharedRef() ];
}

void ARanPlayerController::RefreshPhaseRXVisibility()
{
	if (TyrannyHudBox.IsValid()) TyrannyHudBox->SetVisibility(UIPhase == 2 ? EVisibility::Visible : EVisibility::Collapsed);
	if (PartyOverlayHudBox.IsValid()) PartyOverlayHudBox->SetVisibility((UIPhase == 2 && PartyMembers.Num() > 0) ? EVisibility::Visible : EVisibility::Collapsed);
	if (NpcDialogBox.IsValid()) NpcDialogBox->SetVisibility((UIPhase == 2 && bNpcDialogOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (QuestPanelBox.IsValid()) QuestPanelBox->SetVisibility((UIPhase == 2 && bQuestWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (UpgradePanelBox.IsValid()) UpgradePanelBox->SetVisibility((UIPhase == 2 && bUpgradeWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ItemMallPanelBox.IsValid()) ItemMallPanelBox->SetVisibility((UIPhase == 2 && bItemMallOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (PMarketWindowBox.IsValid()) PMarketWindowBox->SetVisibility((UIPhase == 2 && bPMarketWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (TradeFullWindowBox.IsValid()) TradeFullWindowBox->SetVisibility((UIPhase == 2 && bTradeWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (LockerFullWindowBox.IsValid()) LockerFullWindowBox->SetVisibility((UIPhase == 2 && bStorageOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ClubFullWindowBox.IsValid()) ClubFullWindowBox->SetVisibility((UIPhase == 2 && bClubFullWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
}

void ARanPlayerController::TickPhaseRXSystems(float DeltaTime)
{
	if (UIPhase != 2) return;

	// Phase T: Live Tyranny War Countdown
	TyrannyTimerSeconds -= DeltaTime;
	if (TyrannyTimerSeconds <= 0.0f) TyrannyTimerSeconds = 1800.0f;
	if (TyrannyTimerText.IsValid())
	{
		const int32 Mins = FMath::FloorToInt(TyrannyTimerSeconds / 60.0f);
		const int32 Secs = FMath::FloorToInt(FMath::Fmod(TyrannyTimerSeconds, 60.0f));
		TyrannyTimerText->SetText(FText::FromString(FString::Printf(
			TEXT("[Tyranny War] SG 1 | MP 1 | PHX 1  •  %02d:%02d%s"),
			Mins, Secs, bAutoBotEnabled ? TEXT("  [BOT ON]") : TEXT(""))));
	}

	// Phase S: Pet Auto-Loot Helper (throttled)
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		if (RanChar->IsPetActive())
		{
			static float PetLootTimer = 0.0f;
			PetLootTimer += DeltaTime;
			if (PetLootTimer >= 1.5f)
			{
				PetLootTimer = 0.0f;
				PickupNearestLoot();
			}
		}
	}

	// Phase X: Auto-Bot Assist (Auto-Target + Auto-Skill Rotation + Auto-Loot)
	if (bAutoBotEnabled)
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

	// Optional verification switches (-RanTestArmor / -RanTestPanels)
	static bool bTestHooksRan = false;
	static float TestHookDelay = 0.0f;
	if (!bTestHooksRan)
	{
		TestHookDelay += DeltaTime;
		if (TestHookDelay >= 3.5f)
		{
			bTestHooksRan = true;
			if (FParse::Param(FCommandLine::Get(), TEXT("RanTestArmor")))
			{
				OnTryArmorPresetClicked(3); // Equip modular 4-piece Dandy Jacket+Pants+Gloves+Boots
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
			if (FParse::Param(FCommandLine::Get(), TEXT("RanTestPanels")))
			{
				bPMarketWindowOpen = true;
				bStorageOpen = true;
				RefreshPhase3EconomyUI();
				RefreshUIState();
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
					TeleportPlayerToSafeGroundOnCurrentMap(Step.MainID, Step.Stem);

					const bool bLoadedOk = !bLastMapLoadUsedFallback && ActiveStreamedMapKey.Equals(Step.Stem, ESearchCase::IgnoreCase);
					if (!bLoadedOk) SweepFallbackCount++;

					const FBox Bounds = FRanMapVisualsHelper::ComputeActiveMapBounds(this);
					const double PawnZ = GetPawn() ? GetPawn()->GetActorLocation().Z : 0.0;
					const int32 LampCount = NightLampActors.Num();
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
					SweepTotalLamps += LampCount;

					const FString Line = FString::Printf(
						TEXT("[RanMapSweep] [%d/%d] Map=(%d,%d) stem='%s' Loaded=%s Bounds=%s GroundZ=%.1f Type=%s FixtureLights=%d SupplementalPoles=%d Lamps=%d"),
						SweepCursor + 1, SweepQueue.Num(), Step.MainID, Step.SubID, *Step.Stem,
						bLoadedOk ? TEXT("OK") : TEXT("FALLBACK"),
						Bounds.IsValid ? TEXT("OK") : TEXT("INVALID"),
						PawnZ,
						bIndoorMap ? TEXT("Indoor") : TEXT("Outdoor"),
						FixtureLights, SupplementalPoles, LampCount);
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
						TEXT("[RanMapSweep] COMPLETE Total=%d LoadedOK=%d FallbackCount=%d NightMode=%d StreetLampAsset=%s MapLightsRegistry=%d/74 IndoorPoleViolations=%d TotalLamps=%d"),
						SweepQueue.Num(), SweepQueue.Num() - SweepFallbackCount, SweepFallbackCount, bNightMode ? 1 : 0,
						bSweepStreetLampOk ? TEXT("OK") : TEXT("MISSING"),
						SweepLightsRegistryCount,
						SweepIndoorPoleViolations,
						SweepTotalLamps);
					SweepReportLines.Add(SummaryLine);
					if (!bSweepStreetLampOk || SweepLightsRegistryCount < 74 || SweepIndoorPoleViolations > 0)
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

	// Hotkeys for Phases R/S/U/X
	const bool bTyping = ChatInputBox.IsValid() && ChatInputBox->HasKeyboardFocus();
	if (!bTyping)
	{
		if (WasInputKeyJustPressed(EKeys::L)) ToggleStorageWindow();
		if (WasInputKeyJustPressed(EKeys::V))
		{
			if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				RanChar->ToggleVehicle(-1);
				if (UGameInstance* GI = GetGameInstance())
				{
					if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
					{
						Net->SendActiveVehicle(RanChar->IsVehicleMounted());
					}
				}
				PlayRanSfx(TEXT("SFX_Ran_Warp"), 0.55f);
				AppendChatLine(RanChar->IsVehicleMounted() ? TEXT("[Vehicle] เรียกพาหนะ 3D สำเร็จ (ส่ง ACTIVE_VEHICLE 4421)") : TEXT("[Vehicle] ลงจากพาหนะแล้ว"), 6);
			}
		}
		if (WasInputKeyJustPressed(EKeys::T)) ToggleQuestWindow();
		if (WasInputKeyJustPressed(EKeys::U)) ToggleUpgradeWindow();
		if (WasInputKeyJustPressed(EKeys::B)) ToggleItemMallWindow();
	}
}

void ARanPlayerController::OpenNpcDialog(const FString& NpcName, int32 NpcGlobID)
{
	ActiveNpcDialogName = NpcName;
	bNpcDialogOpen = true;
	if (NpcDialogTitleText.IsValid())
	{
		NpcDialogTitleText->SetText(FText::FromString(FString::Printf(TEXT("[%s]\nสวัสดีนักเรียน! ต้องการรับบริการด้านใด?"), *NpcName)));
	}
	if (NpcAnimHelper.IsValid())
	{
		const int32 TargetNpcID = (NpcGlobID > 0) ? NpcGlobID : (SelectedTargetCrowType == 1 ? SelectedTargetID : 0);
		if (TargetNpcID > 0)
		{
			NpcAnimHelper->PlayNpcTalkAnimation(this, TargetNpcID);
		}
	}
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.60f);
	RefreshUIState();
}

void ARanPlayerController::ToggleQuestWindow()
{
	bQuestWindowOpen = !bQuestWindowOpen;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	RefreshUIState();
}

void ARanPlayerController::ToggleUpgradeWindow()
{
	bUpgradeWindowOpen = !bUpgradeWindowOpen;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	RefreshUIState();
}

void ARanPlayerController::ToggleItemMallWindow()
{
	bItemMallOpen = !bItemMallOpen;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	RefreshUIState();
}

void ARanPlayerController::TriggerClassCombatVfx(int32 ClassIdx, const FVector& TargetPos)
{
	switch (FMath::Clamp(ClassIdx, 0, 4))
	{
	case 0: // Brawler -> Fiery Orange Triple Shockwave + 3D Spatial Hit SFX
		SpawnSkillVfxRing(TargetPos, FLinearColor(1.0f, 0.36f, 0.08f), 3.8f, 0.48f);
		SpawnSkillVfxRing(TargetPos + FVector(0.0f, 0.0f, 24.0f), FLinearColor(1.0f, 0.72f, 0.18f), 2.4f, 0.34f);
		SpawnSkillVfxRing(TargetPos + FVector(0.0f, 0.0f, 55.0f), FLinearColor(1.0f, 0.90f, 0.45f), 1.5f, 0.24f);
		PlayRanSfxAtLocation(TEXT("SFX_Ran_Hit"), TargetPos, 0.72f);
		break;
	case 1: // Swordsman -> Golden Blade Arc + Lightning Ring + 3D Spatial Sword SFX
		SpawnSkillVfxRing(TargetPos, FLinearColor(1.0f, 0.86f, 0.22f), 4.2f, 0.52f);
		SpawnSkillVfxRing(TargetPos + FVector(0.0f, 0.0f, 35.0f), FLinearColor(0.55f, 0.85f, 1.0f), 3.0f, 0.38f);
		SpawnSkillVfxRing(TargetPos + FVector(0.0f, 0.0f, 65.0f), FLinearColor(1.0f, 0.96f, 0.72f), 1.8f, 0.26f);
		PlayRanSfxAtLocation(TEXT("SFX_Ran_Sword"), TargetPos, 0.74f);
		break;
	case 2: // Archer -> Emerald Wind Burst + Arrow Impact Flash + 3D Spatial SFX
		SpawnSkillVfxRing(TargetPos, FLinearColor(0.18f, 0.95f, 0.48f), 3.4f, 0.45f);
		SpawnSkillVfxRing(TargetPos + FVector(0.0f, 0.0f, 22.0f), FLinearColor(0.80f, 1.0f, 0.65f), 2.1f, 0.30f);
		PlayRanSfxAtLocation(TEXT("SFX_Ran_Hit"), TargetPos, 0.68f);
		break;
	case 3: // Shaman -> Arcane Cyan-Violet Triple Nova + 3D Spatial Skill SFX
		SpawnSkillVfxRing(TargetPos, FLinearColor(0.45f, 0.35f, 1.0f), 5.2f, 0.68f);
		SpawnSkillVfxRing(TargetPos + FVector(0.0f, 0.0f, 30.0f), FLinearColor(0.20f, 0.90f, 1.0f), 3.6f, 0.52f);
		SpawnSkillVfxRing(TargetPos + FVector(0.0f, 0.0f, 70.0f), FLinearColor(0.85f, 0.65f, 1.0f), 2.2f, 0.36f);
		PlayRanSfxAtLocation(TEXT("SFX_Ran_Skill"), TargetPos, 0.78f);
		break;
	default: // Gunner -> Cyan Plasma Impact + High-Energy Core + 3D Spatial Gun SFX
		SpawnSkillVfxRing(TargetPos, FLinearColor(0.12f, 0.88f, 1.0f), 3.6f, 0.42f);
		SpawnSkillVfxRing(TargetPos + FVector(0.0f, 0.0f, 28.0f), FLinearColor(0.85f, 0.96f, 1.0f), 2.2f, 0.28f);
		PlayRanSfxAtLocation(TEXT("SFX_Ran_Gun"), TargetPos, 0.76f);
		break;
	}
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
		PlayMapBgm(22);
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
			ShowSoftBanner(0, TEXT("ภารกิจสำเร็จ!"), TEXT("ส่งแพ็กเก็ต QUEST_COMPLETE (3675) เรียบร้อย"), 3.5f);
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
		RanChar->TogglePet();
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
	ShowSoftBanner(3, TEXT("สงคราม Tyranny War!"), TEXT("ส่งคำขอลงทะเบียน TYRANNY_REGISTER (4639) ไปยังเซิร์ฟเวอร์แล้ว"), 3.5f);
	AppendChatLine(TEXT("[Tyranny] ส่งคำขอลงทะเบียนสงคราม Tyranny War (Opcode 4639)"), 6);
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
	}

	if (USkeletalMeshComponent* Skel = Crow->SkelMesh.Get())
	{
		if (USkeletalMesh* SM = Skel->GetSkeletalMeshAsset())
		{
			const TCHAR* Clip = (AttackType >= 1) ? TEXT("Skill") : TEXT("Attack");
			if (UAnimSequence* Seq = FRanNpcAnimHelper::LoadEntityClip(SM, Clip))
			{
				Skel->PlayAnimation(Seq, false);
				Skel->SetPlayRate(1.15f);
				Crow->ActionAnimTimer = 0.85f;
				Crow->bIsWalking = false;
			}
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
			SelectedCharSummaryText->SetText(FText::FromString(FString::Printf(
				TEXT("%s (Lv.%d)\nอาชีพ: %s | สถาบัน %s\nHP: %d / %d\n(คลิก 'เริ่ม' เพื่อเข้าสู่โลก RAN)"),
				*Info->CharName, Info->Level, *ClassLabel, SchoolLabel, Info->HPNow, Info->HPMax)));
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
		int32 ClassIdx = 1;
		FString WeaponCps, WeaponGear;
		bool bHasLobbyWeapon = false;
		if (Info && Info->PutOnMainIDs.Num() >= 13 && Info->PutOnSubIDs.Num() >= 13)
		{
			for (int32 WSlot : { 5, 7, 11, 6, 8, 12 })
			{
				if (Info->PutOnMainIDs[WSlot] >= 0)
				{
					bHasLobbyWeapon = true;
					if (Net && WeaponCps.IsEmpty())
					{
						WeaponCps = Net->GetItemCpsFileName(Info->PutOnMainIDs[WSlot], Info->PutOnSubIDs[WSlot]);
						WeaponGear = Net->GetItemCpsAsset(Info->PutOnMainIDs[WSlot], Info->PutOnSubIDs[WSlot]);
					}
				}
			}
		}
		if (Info)
		{
			ClassIdx = FRanCharacterAppearance::DetectWeaponArchetype(Info->ClassFlags, WeaponCps, WeaponGear);
		}
		const bool bIsFemale = Info && ((Info->ClassFlags & (0x0004 | 0x0008 | 0x0020 | 0x0040 | 0x0080 | 0x0800 | 0x2000 | 0x8000)) != 0);
		RanChar->SetGenderFemale(bIsFemale);
		RanChar->SetFaceStyle(Info ? Info->FaceIdx : 0);
		RanChar->SetHairStyle(Info ? Info->HairIdx : 0, Info ? Info->HairColor : 0);
		RanChar->SetWeaponType(ClassIdx);
		RanChar->SetWeaponVisible(bHasLobbyWeapon);

		bool bAppliedAnyArmor = false;
		if (Info && Info->PutOnMainIDs.Num() >= 13 && Info->PutOnSubIDs.Num() >= 13)
		{
			if (Info->PutOnMainIDs[0] >= 0 && Net)
			{
				const FString HeadGear = Net->GetItemCpsAsset(Info->PutOnMainIDs[0], Info->PutOnSubIDs[0]);
				if (!HeadGear.IsEmpty()) RanChar->SetHeadGearMesh(HeadGear);
			}
			for (int32 Slot : { 1, 2, 3, 4 })
			{
				if (Info->PutOnMainIDs[Slot] >= 0)
				{
					RanChar->SetBodyArmorVariant(Slot, Info->PutOnMainIDs[Slot], Info->PutOnSubIDs[Slot]);
					bAppliedAnyArmor = true;
				}
			}
			for (int32 WSlot : { 5, 7, 11, 6, 8, 12 })
			{
				if (Info->PutOnMainIDs[WSlot] >= 0 && Net)
				{
					const FString WAsset = Net->GetItemCpsAsset(Info->PutOnMainIDs[WSlot], Info->PutOnSubIDs[WSlot]);
					if (!WAsset.IsEmpty())
					{
						RanChar->SetCustomWeaponMesh(WAsset, ClassIdx);
						break;
					}
				}
			}
		}
		if (!bAppliedAnyArmor)
		{
			RanChar->SetCostumePreset(3);
		}
	}
}

void ARanPlayerController::TriggerSkillVfxForSkill(int32 SkillMainID, int32 SkillSubID, const FVector& TargetPos)
{
	FString SkillName;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			SkillName = Net->GetSkillName(SkillMainID, SkillSubID);
		}
	}
	const FString Low = SkillName.ToLower();

	const TCHAR* PrimaryTex = TEXT("/Game/RanEffects/T_Eff_Nova.T_Eff_Nova");
	const TCHAR* SecondaryTex = TEXT("/Game/RanEffects/T_Eff_Circle1.T_Eff_Circle1");
	FLinearColor PrimaryColor(0.20f, 0.85f, 1.0f);
	FLinearColor SecondaryColor(0.75f, 0.92f, 1.0f);

	if (Low.Contains(TEXT("fire")) || Low.Contains(TEXT("flame")) || Low.Contains(TEXT("burn")) || Low.Contains(TEXT("ไฟ")) || Low.Contains(TEXT("เพลิง")))
	{
		PrimaryTex = TEXT("/Game/RanEffects/T_Eff_Fire.T_Eff_Fire");
		SecondaryTex = TEXT("/Game/RanEffects/T_Eff_Flare.T_Eff_Flare");
		PrimaryColor = FLinearColor(1.0f, 0.34f, 0.06f);
		SecondaryColor = FLinearColor(1.0f, 0.78f, 0.18f);
	}
	else if (Low.Contains(TEXT("ice")) || Low.Contains(TEXT("frost")) || Low.Contains(TEXT("cold")) || Low.Contains(TEXT("น้ำแข็ง")) || Low.Contains(TEXT("เยือก")))
	{
		PrimaryTex = TEXT("/Game/RanEffects/T_Eff_Ice.T_Eff_Ice");
		SecondaryTex = TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining");
		PrimaryColor = FLinearColor(0.32f, 0.86f, 1.0f);
		SecondaryColor = FLinearColor(0.85f, 0.96f, 1.0f);
	}
	else if (Low.Contains(TEXT("light")) || Low.Contains(TEXT("elec")) || Low.Contains(TEXT("thunder")) || Low.Contains(TEXT("สายฟ้า")) || Low.Contains(TEXT("อัสนี")))
	{
		PrimaryTex = TEXT("/Game/RanEffects/T_Eff_Lightning.T_Eff_Lightning");
		SecondaryTex = TEXT("/Game/RanEffects/T_Eff_Circle2.T_Eff_Circle2");
		PrimaryColor = FLinearColor(0.55f, 0.72f, 1.0f);
		SecondaryColor = FLinearColor(1.0f, 0.98f, 0.65f);
	}
	else if (Low.Contains(TEXT("poison")) || Low.Contains(TEXT("venom")) || Low.Contains(TEXT("toxic")) || Low.Contains(TEXT("พิษ")))
	{
		PrimaryTex = TEXT("/Game/RanEffects/T_Eff_Poison.T_Eff_Poison");
		SecondaryTex = TEXT("/Game/RanEffects/T_Eff_Nova.T_Eff_Nova");
		PrimaryColor = FLinearColor(0.28f, 0.95f, 0.34f);
		SecondaryColor = FLinearColor(0.68f, 0.25f, 0.95f);
	}
	else if (Low.Contains(TEXT("heal")) || Low.Contains(TEXT("cure")) || Low.Contains(TEXT("buff")) || Low.Contains(TEXT("ฟื้น")) || Low.Contains(TEXT("รักษา")))
	{
		PrimaryTex = TEXT("/Game/RanEffects/T_Eff_Heal.T_Eff_Heal");
		SecondaryTex = TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining");
		PrimaryColor = FLinearColor(0.25f, 1.0f, 0.55f);
		SecondaryColor = FLinearColor(1.0f, 0.94f, 0.55f);
	}
	else if (Low.Contains(TEXT("gun")) || Low.Contains(TEXT("shot")) || Low.Contains(TEXT("rail")) || Low.Contains(TEXT("laser")) || Low.Contains(TEXT("ปืน")) || SkillMainID == 26 || SkillMainID == 27)
	{
		PrimaryTex = TEXT("/Game/RanEffects/T_Eff_Plasma.T_Eff_Plasma");
		SecondaryTex = TEXT("/Game/RanEffects/T_Eff_Flare.T_Eff_Flare");
		PrimaryColor = FLinearColor(0.10f, 0.88f, 1.0f);
		SecondaryColor = FLinearColor(0.90f, 0.98f, 1.0f);
	}
	else if (Low.Contains(TEXT("sword")) || Low.Contains(TEXT("slash")) || Low.Contains(TEXT("blade")) || Low.Contains(TEXT("ดาบ")))
	{
		PrimaryTex = TEXT("/Game/RanEffects/T_Eff_Slash.T_Eff_Slash");
		SecondaryTex = TEXT("/Game/RanEffects/T_Eff_Circle2.T_Eff_Circle2");
		PrimaryColor = FLinearColor(1.0f, 0.84f, 0.20f);
		SecondaryColor = FLinearColor(0.55f, 0.85f, 1.0f);
	}
	else
	{
		static const TCHAR* FallbackTex[6] = {
			TEXT("/Game/RanEffects/T_Eff_Fire.T_Eff_Fire"),
			TEXT("/Game/RanEffects/T_Eff_Ice.T_Eff_Ice"),
			TEXT("/Game/RanEffects/T_Eff_Lightning.T_Eff_Lightning"),
			TEXT("/Game/RanEffects/T_Eff_Poison.T_Eff_Poison"),
			TEXT("/Game/RanEffects/T_Eff_Heal.T_Eff_Heal"),
			TEXT("/Game/RanEffects/T_Eff_Plasma.T_Eff_Plasma")
		};
		static const FLinearColor FallbackCol[6] = {
			FLinearColor(1.0f, 0.42f, 0.12f),
			FLinearColor(0.32f, 0.86f, 1.0f),
			FLinearColor(0.62f, 0.70f, 1.0f),
			FLinearColor(0.30f, 0.95f, 0.42f),
			FLinearColor(0.95f, 0.86f, 0.30f),
			FLinearColor(0.18f, 0.88f, 1.0f)
		};
		const int32 Idx = FMath::Abs(SkillMainID * 7 + SkillSubID) % 6;
		PrimaryTex = FallbackTex[Idx];
		PrimaryColor = FallbackCol[Idx];
	}

	SpawnSkillVfxRing(TargetPos, PrimaryColor, 5.2f, 0.65f, PrimaryTex);
	SpawnSkillVfxRing(TargetPos + FVector(0.0f, 0.0f, 38.0f), SecondaryColor, 3.2f, 0.45f, SecondaryTex);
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
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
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
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	if (bClubFullWindowOpen) RefreshPhase3EconomyUI();
	RefreshUIState();
}

void ARanPlayerController::RefreshPhase3EconomyUI()
{
	const FSlateFontInfo TinyFont = GetThaiFont(8);
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;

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

	if (PMarketBagQuickListBox.IsValid())
	{
		PMarketBagQuickListBox->ClearChildren();
		const int32 MaxShow = FMath::Min(LocalInventory.Num(), 4);
		if (MaxShow == 0)
		{
			PMarketBagQuickListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีไอเท็มในกระเป๋า)"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 170, 185))) ];
		}
		for (int32 i = 0; i < MaxShow; ++i)
		{
			const FRanInvenItemInfo& It = LocalInventory[i];
			const FString IName = Net ? Net->GetItemName(It.MainID, It.SubID) : FString::Printf(TEXT("Item(%d,%d)"), It.MainID, It.SubID);
			PMarketBagQuickListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("• %s x%d"), *IName, It.TurnNum))).ColorAndOpacity(FSlateColor(FLinearColor::White)) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRowBtn(TEXT("+ วางขาย"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketRegisterBagItem, It.PosX, It.PosY)) ]
			];
		}
	}
	if (PMarketMyStallListBox.IsValid())
	{
		PMarketMyStallListBox->ClearChildren();
		if (MyStallItems.Num() == 0)
		{
			PMarketMyStallListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีสินค้าวางขาย — กด '+ วางขาย' ด้านบน)"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 175, 190))) ];
		}
		for (const FRanPMarketItemInfo& M : MyStallItems)
		{
			const FString IName = Net ? Net->GetItemName(M.MainID, M.SubID) : FString::Printf(TEXT("Item(%d,%d)"), M.MainID, M.SubID);
			PMarketMyStallListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(STextBlock).Font(TinyFont)
				.Text(FText::FromString(FString::Printf(TEXT("• %s x%d — %lld Gold"), *IName, M.TurnNum, M.Price)))
				.ColorAndOpacity(FSlateColor(RxSRGB(165, 255, 180)))
			];
		}
	}
	if (PMarketBrowseListBox.IsValid())
	{
		PMarketBrowseListBox->ClearChildren();
		if (NearbyPMarketStalls.Num() == 0 && ActiveBrowsePMarketItems.Num() == 0)
		{
			PMarketBrowseListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่พบร้านตั้งแผงของผู้เล่นอื่นในบริเวณนี้)"))).ColorAndOpacity(FSlateColor(RxSRGB(175, 180, 195))) ];
		}
		for (const auto& Pair : NearbyPMarketStalls)
		{
			PMarketBrowseListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("[ร้าน #%d] %s"), Pair.Key, *Pair.Value))).ColorAndOpacity(FSlateColor(RxSRGB(255, 224, 130))) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRowBtn(TEXT("ดูสินค้า"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketInspectSellerClicked, Pair.Key)) ]
			];
		}
		for (const FRanPMarketItemInfo& B : ActiveBrowsePMarketItems)
		{
			if (B.bSold) continue;
			const FString IName = Net ? Net->GetItemName(B.MainID, B.SubID) : FString::Printf(TEXT("Item(%d,%d)"), B.MainID, B.SubID);
			PMarketBrowseListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("  ↳ %s (%lld Gold)"), *IName, B.Price))).ColorAndOpacity(FSlateColor(FLinearColor::White)) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRowBtn(TEXT("ซื้อ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketBuyItemClicked, B.SellerGaeaID, B.SaleX, B.SaleY)) ]
			];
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
	if (TradeMyOfferListBox.IsValid())
	{
		TradeMyOfferListBox->ClearChildren();
		if (MyTradeOfferLabels.Num() == 0)
			TradeMyOfferListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีของ)"))).ColorAndOpacity(FSlateColor(RxSRGB(150, 160, 175))) ];
		for (const FString& L : MyTradeOfferLabels)
			TradeMyOfferListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("• ") + L)).ColorAndOpacity(FSlateColor(RxSRGB(155, 240, 255))) ];
	}
	if (TradePartnerOfferListBox.IsValid())
	{
		TradePartnerOfferListBox->ClearChildren();
		if (PartnerTradeOfferLabels.Num() == 0)
			TradePartnerOfferListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีของ)"))).ColorAndOpacity(FSlateColor(RxSRGB(150, 160, 175))) ];
		for (const FString& L : PartnerTradeOfferLabels)
			TradePartnerOfferListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("• ") + L)).ColorAndOpacity(FSlateColor(RxSRGB(255, 200, 140))) ];
	}
	if (TradeBagQuickListBox.IsValid())
	{
		TradeBagQuickListBox->ClearChildren();
		const int32 MaxShow = FMath::Min(LocalInventory.Num(), 3);
		for (int32 i = 0; i < MaxShow; ++i)
		{
			const FRanInvenItemInfo& It = LocalInventory[i];
			const FString IName = Net ? Net->GetItemName(It.MainID, It.SubID) : FString::Printf(TEXT("Item(%d,%d)"), It.MainID, It.SubID);
			TradeBagQuickListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("• %s x%d"), *IName, It.TurnNum))).ColorAndOpacity(FSlateColor(FLinearColor::White)) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRowBtn(TEXT("เสนอแลก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeOfferBagItemClicked, It.PosX, It.PosY)) ]
			];
		}
	}

	if (LockerGoldText.IsValid())
	{
		LockerGoldText->SetText(FText::FromString(FString::Printf(
			TEXT("คลังช่อง %d | เงินในคลัง: %lld Gold | เงินในตัว: %lld Gold"), ActiveStorageChannel + 1, StorageGoldAmount, LocalMoney)));
	}
	if (LockerItemListBox.IsValid())
	{
		LockerItemListBox->ClearChildren();
		int32 Count = 0;
		for (const FRanStorageItemInfo& S : StorageItems)
		{
			if (S.Channel != ActiveStorageChannel) continue;
			++Count;
			const FString IName = Net ? Net->GetItemName(S.MainID, S.SubID) : FString::Printf(TEXT("Item(%d,%d)"), S.MainID, S.SubID);
			LockerItemListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("• %s x%d"), *IName, S.TurnNum))).ColorAndOpacity(FSlateColor(RxSRGB(160, 250, 190))) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRowBtn(TEXT("ถอน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageWithdrawItemClicked, S.Channel, S.PosX, S.PosY)) ]
			];
		}
		if (Count == 0)
		{
			LockerItemListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีไอเท็มในคลังช่องนี้ — กดฝากจากกระเป๋าด้านล่าง)"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 175, 190))) ];
		}
	}
	if (LockerBagQuickListBox.IsValid())
	{
		LockerBagQuickListBox->ClearChildren();
		const int32 MaxShow = FMath::Min(LocalInventory.Num(), 3);
		for (int32 i = 0; i < MaxShow; ++i)
		{
			const FRanInvenItemInfo& It = LocalInventory[i];
			const FString IName = Net ? Net->GetItemName(It.MainID, It.SubID) : FString::Printf(TEXT("Item(%d,%d)"), It.MainID, It.SubID);
			LockerBagQuickListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("• %s x%d"), *IName, It.TurnNum))).ColorAndOpacity(FSlateColor(FLinearColor::White)) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRowBtn(TEXT("ฝากเข้าคลัง"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageDepositBagItemClicked, It.PosX, It.PosY)) ]
			];
		}
	}

	if (ClubHeaderText.IsValid())
	{
		if (LocalClubInfo.ClubID > 0)
		{
			ClubHeaderText->SetText(FText::FromString(FString::Printf(
				TEXT("คลับ: %s (ID #%d) | ระดับ: %d\nหัวหน้าคลับ: %s\nประกาศ: %s"),
				*LocalClubInfo.ClubName, LocalClubInfo.ClubID, LocalClubInfo.Rank,
				*LocalClubInfo.MasterName, LocalClubInfo.Notice.IsEmpty() ? TEXT("-") : *LocalClubInfo.Notice)));
		}
		else
		{
			ClubHeaderText->SetText(FText::FromString(TEXT("สถานะ: ยังไม่ได้สังกัดคลับ\nสามารถกด 'สร้างคลับ' หรือรับคำเชิญจากผู้เล่นอื่น")));
		}
	}
	if (ClubMemberListBox.IsValid())
	{
		ClubMemberListBox->ClearChildren();
		if (LocalClubInfo.MemberNames.Num() == 0)
		{
			ClubMemberListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีรายชื่อสมาชิก)"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 170, 185))) ];
		}
		for (const FString& MN : LocalClubInfo.MemberNames)
		{
			ClubMemberListBox->AddSlot().AutoHeight().Padding(0, 1)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("• ") + MN)).ColorAndOpacity(FSlateColor(FLinearColor::White)) ];
		}
	}
}

void ARanPlayerController::RefreshPartyOverlayHUD()
{
	if (!PartyOverlayListBox.IsValid()) return;
	PartyOverlayListBox->ClearChildren();
	const FSlateFontInfo TinyFont = GetThaiFont(8);
	for (const auto& Pair : PartyMembers)
	{
		const FRanPartyMemberInfo& M = Pair.Value;
		const float HpPct = FMath::Clamp(static_cast<float>(M.HP) / FMath::Max(1.0f, static_cast<float>(M.MaxHP)), 0.0f, 1.0f);
		const FString Label = M.MemberName.IsEmpty() ? FString::Printf(TEXT("ผู้เล่น #%d (Lv.%d)"), M.GaeaID, M.Level) : FString::Printf(TEXT("%s (Lv.%d)"), *M.MemberName, M.Level);
		PartyOverlayListBox->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("%s  %d/%d"), *Label, M.HP, M.MaxHP))).ColorAndOpacity(FSlateColor(FLinearColor::White))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)
			[
				SNew(SBox).HeightOverride(7.0f)
				[
					SNew(SProgressBar).Style(&HPBarStyle).Percent(HpPct)
				]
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
}

void ARanPlayerController::HandlePartyMemberRemoved(int32 MemberGaeaID)
{
	PartyMembers.Remove(MemberGaeaID);
	RefreshPartyOverlayHUD();
}

void ARanPlayerController::HandlePartyDissolved()
{
	PartyMembers.Empty();
	ActivePartyID = 0;
	RefreshPartyOverlayHUD();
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
	}
	if (RemotePlayerManager.IsValid())
	{
		RemotePlayerManager->HandlePMarketStateChanged(this, SellerGaeaID, bOpen, StallTitle);
	}
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandlePMarketItemReceived(const FRanPMarketItemInfo& MarketItem)
{
	ActiveBrowsePMarketItems.Add(MarketItem);
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleTradeStateUpdated(int32 EventType, int64 Value, int32 Param1, int32 Param2)
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (EventType == 1) PartnerTradeGold = Value;
	else if (EventType == 2) bPartnerTradeLocked = true;
	else if (EventType == 3) bPartnerTradeAgreed = true;
	else if (EventType == 4)
	{
		ShowSoftBanner(0, TEXT("แลกเปลี่ยนสำเร็จ!"), TEXT("ได้รับไอเท็มและเงินเรียบร้อยแล้ว"), 3.0f);
		ToggleTradeWindow(false);
		MyTradeOfferLabels.Empty(); PartnerTradeOfferLabels.Empty();
		MyTradeGold = 0; PartnerTradeGold = 0; bMyTradeLocked = bPartnerTradeLocked = bMyTradeAgreed = bPartnerTradeAgreed = false;
		return;
	}
	else if (EventType == 5)
	{
		ShowSoftBanner(3, TEXT("ยกเลิกการแลกเปลี่ยน"), TEXT("คู่ค้ายกเลิกการแลกเปลี่ยนแล้ว"), 2.5f);
		ToggleTradeWindow(false);
		return;
	}
	else if (EventType == 6)
	{
		const FString IName = Net ? Net->GetItemName(Param1, Param2) : FString::Printf(TEXT("Item(%d,%d)"), Param1, Param2);
		PartnerTradeOfferLabels.Add(IName);
	}
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleClubInfoReceived(const FRanClubInfo& ClubInfo)
{
	LocalClubInfo = ClubInfo;
	if (ClubNoticeInputBox.IsValid() && !ClubInfo.Notice.IsEmpty())
	{
		ClubNoticeInputBox->SetText(FText::FromString(ClubInfo.Notice));
	}
	RefreshPhase3EconomyUI();
}

FReply ARanPlayerController::OnPMarketRegisterFirstBagItem()
{
	if (LocalInventory.Num() > 0) return OnPMarketRegisterBagItem(LocalInventory[0].PosX, LocalInventory[0].PosY);
	return FReply::Handled();
}

FReply ARanPlayerController::OnPMarketRegisterBagItem(int32 PosX, int32 PosY)
{
	const int64 Price = PMarketPriceInputBox.IsValid() ? FMath::Max<int64>(1, FCString::Atoi64(*PMarketPriceInputBox->GetText().ToString())) : 10000;
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (Net) Net->SendPrivateMarketRegItem(PosX, PosY, Price, 1);

	for (const FRanInvenItemInfo& It : LocalInventory)
	{
		if (It.PosX == PosX && It.PosY == PosY)
		{
			FRanPMarketItemInfo M;
			M.MainID = It.MainID; M.SubID = It.SubID; M.TurnNum = 1; M.Price = Price;
			MyStallItems.Add(M);
			break;
		}
	}
	AppendChatLine(FString::Printf(TEXT("[Market] ลงทะเบียนไอเท็ม (%d,%d) ราคา %lld Gold"), PosX, PosY, Price), 6);
	RefreshPhase3EconomyUI();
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
	bPrivateMarketOpen = true;
	ShowSoftBanner(0, TEXT("เปิดร้านตลาดปลอดภาษีแล้ว"), Title, 2.6f);
	AppendChatLine(FString::Printf(TEXT("[Market] เปิดร้าน: %s"), *Title), 6);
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

FReply ARanPlayerController::OnPMarketBuyItemClicked(int32 SellerGaeaID, int32 SaleX, int32 SaleY)
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendPrivateMarketBuy(SellerGaeaID, SaleX, SaleY, 1);
	}
	AppendChatLine(FString::Printf(TEXT("[Market] ส่งคำสั่งซื้อสินค้าจากร้าน #%d ช่อง (%d,%d)"), SellerGaeaID, SaleX, SaleY), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeOfferBagItemClicked(int32 PosX, int32 PosY)
{
	const int32 SlotIdx = MyTradeOfferLabels.Num();
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (Net) Net->SendTradeInsertItem(SlotIdx % 6, SlotIdx / 6, PosX, PosY);
	for (const FRanInvenItemInfo& It : LocalInventory)
	{
		if (It.PosX == PosX && It.PosY == PosY)
		{
			MyTradeOfferLabels.Add(Net ? Net->GetItemName(It.MainID, It.SubID) : FString::Printf(TEXT("Item(%d,%d)"), It.MainID, It.SubID));
			break;
		}
	}
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeSetGoldClicked()
{
	MyTradeGold = TradeGoldInputBox.IsValid() ? FMath::Max<int64>(0, FCString::Atoi64(*TradeGoldInputBox->GetText().ToString())) : 0;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendTradeMoney(MyTradeGold);
	}
	AppendChatLine(FString::Printf(TEXT("[Trade] เสนอเงินแลกเปลี่ยน %lld Gold"), MyTradeGold), 6);
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeLockClicked()
{
	bMyTradeLocked = true;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendTradeLock();
	}
	AppendChatLine(TEXT("[Trade] ล็อกรายการแลกเปลี่ยนแล้ว (TRADE_LOCK 4699)"), 6);
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeAgreeClicked()
{
	bMyTradeAgreed = true;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendTradeAgree();
	}
	AppendChatLine(TEXT("[Trade] กดตกลงแลกเปลี่ยนแล้ว (TRADE_AGREE 3485)"), 6);
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnStorageChannelClicked(int32 ChannelIdx)
{
	ActiveStorageChannel = FMath::Clamp(ChannelIdx, 0, 2);
	OnRequestStorageClicked();
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnStorageDepositBagItemClicked(int32 PosX, int32 PosY)
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendStorageDepositItem(ActiveStorageChannel, PosX, PosY);
	}
	AppendChatLine(FString::Printf(TEXT("[Storage] ส่งคำขอฝากไอเท็ม (%d,%d) เข้าคลังช่อง %d"), PosX, PosY, ActiveStorageChannel + 1), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnStorageWithdrawItemClicked(int32 Channel, int32 PosX, int32 PosY)
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendStorageWithdrawItem(Channel, PosX, PosY);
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

FReply ARanPlayerController::OnClubSaveNoticeClicked()
{
	const FString Notice = ClubNoticeInputBox.IsValid() ? ClubNoticeInputBox->GetText().ToString().TrimStartAndEnd() : FString();
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendClubNotice(Notice);
	}
	LocalClubInfo.Notice = Notice;
	AppendChatLine(FString::Printf(TEXT("[Club] อัปเดตประกาศคลับ: %s"), *Notice), 3);
	RefreshPhase3EconomyUI();
	return FReply::Handled();
}
