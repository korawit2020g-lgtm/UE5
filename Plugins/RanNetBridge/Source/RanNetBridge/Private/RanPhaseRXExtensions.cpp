#include "RanGameMode.h"
#include "RanCharacterAppearance.h"
#include "RanClubEmblemManager.h"
#include "RanMapVisualsHelper.h"
#include "RanNetBridgeSubsystem.h"
#include "RanNpcAnimHelper.h"
#include "RanParityWindows.h"
#include "RanPlayerCharacter.h"
#include "RanRemotePlayerManager.h"
#include "RanVfxAudioManager.h"
#include "RanWarAndPetHelper.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Images/SImage.h"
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

	// 1. Phase T / Step 8: Compact Tyranny War Top-Center Status Bar + Scoreboard & Pet [J] shortcuts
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
				.Text(FText::FromString(TEXT("Tyranny [IDLE]  30:00  |  T1:NEU  T2:NEU  T3:NEU")))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 218, 110)))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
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
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
			[
				MakeRxBtn(TEXT("Pet [J]"), FOnClicked::CreateLambda([this]() -> FReply
				{
					if (WarAndPetHelper.IsValid())
					{
						WarAndPetHelper->TogglePet(this);
					}
					return FReply::Handled();
				}))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeRxBtn(TEXT("บอท [H]"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleAutoBotClicked))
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
						AppendChatLine(FString::Printf(TEXT("[Market] ตั้งชื่อร้าน '%s' (3702) — พร้อมวางขายสินค้า"), *Title), 6);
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
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 2, 0)
				[
					SAssignNew(LockerChannelTabBorders[0], SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(40, 95, 165, 210)).Padding(FMargin(2.0f))
					[ MakeRxBtn(TEXT("คลังช่อง 1"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageChannelClicked, 0)) ]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2, 0, 2, 0)
				[
					SAssignNew(LockerChannelTabBorders[1], SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(20, 32, 48, 160)).Padding(FMargin(2.0f))
					[ MakeRxBtn(TEXT("คลังช่อง 2"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageChannelClicked, 1)) ]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2, 0, 0, 0)
				[
					SAssignNew(LockerChannelTabBorders[2], SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RxSRGB(20, 32, 48, 160)).Padding(FMargin(2.0f))
					[ MakeRxBtn(TEXT("คลังช่อง 3"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStorageChannelClicked, 2)) ]
				]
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

	// 9. Step 3 / Step 8: Live Party Member HP/MP Overlay HUD (ซ้ายบน ใต้แถบสเตตัส)
	SAssignNew(PartyOverlayHudBox, SBox)
	.WidthOverride(235.0f)
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(RxSRGB(12, 16, 24, 195))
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
	];

	// 10. Step 3 / Step 8: Upgraded Club / Guild Window [G] (Emblem 16x11 + ประกาศ + สมาชิก + คำเชิญ)
	SAssignNew(ClubFullWindowBox, SBox)
	.WidthOverride(390.0f)
	[
		MakeCard(TEXT("คลับ / กิลด์ (Club Management) [G]"),
			SNew(SVerticalBox)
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
}

void ARanPlayerController::RefreshPhaseRXVisibility()
{
	if (TyrannyHudBox.IsValid()) TyrannyHudBox->SetVisibility(UIPhase == 2 ? EVisibility::Visible : EVisibility::Collapsed);
	if (PartyOverlayHudBox.IsValid()) PartyOverlayHudBox->SetVisibility((UIPhase == 2 && PartyMembers.Num() > 0) ? EVisibility::Visible : EVisibility::Collapsed);
	if (PMarketWindowBox.IsValid()) PMarketWindowBox->SetVisibility((UIPhase == 2 && bPMarketWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (TradeFullWindowBox.IsValid()) TradeFullWindowBox->SetVisibility((UIPhase == 2 && bTradeWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (LockerFullWindowBox.IsValid()) LockerFullWindowBox->SetVisibility((UIPhase == 2 && bStorageOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ClubFullWindowBox.IsValid()) ClubFullWindowBox->SetVisibility((UIPhase == 2 && (bClubFullWindowOpen || PendingClubInviteMasterID > 0)) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ParityWindows.IsValid()) ParityWindows->RefreshVisibility(this);
	if (WarAndPetHelper.IsValid()) WarAndPetHelper->RefreshVisibility(this);
}

void ARanPlayerController::TickPhaseRXSystems(float DeltaTime)
{
	if (UIPhase != 2) return;

	if (WarAndPetHelper.IsValid())
	{
		WarAndPetHelper->Tick(this, DeltaTime);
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
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	RefreshUIState();
}

void ARanPlayerController::ToggleUpgradeWindow()
{
	bUpgradeWindowOpen = !bUpgradeWindowOpen;
	if (bUpgradeWindowOpen && ParityWindows.IsValid())
	{
		ParityWindows->RefreshUpgradeWindow(this);
	}
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	RefreshUIState();
}

void ARanPlayerController::ToggleItemMallWindow()
{
	bItemMallOpen = !bItemMallOpen;
	bItemBankOpen = bItemMallOpen;
	if (bItemMallOpen)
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
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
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
		PlayRanSfxAtLocation(Crow->bIsBoss ? TEXT("SFX_Ran_Boss_Hit") : TEXT("SFX_Ran_Mob_Hit"), CrowActor->GetActorLocation(), Crow->bIsBoss ? 0.82f : 0.68f);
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
		const int32 MaxShow = FMath::Min(LocalInventory.Num(), 8);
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
			PMarketMyStallListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(bPrivateMarketOpen ? TEXT("(ร้านเปิดอยู่ — ยังไม่มีสินค้า)") : TEXT("(ยังไม่มีสินค้าวางขาย — กด '+ วางขาย' ด้านบน)"))).ColorAndOpacity(FSlateColor(RxSRGB(160, 175, 190))) ];
		}
		for (const FRanPMarketItemInfo& M : MyStallItems)
		{
			const FString IName = Net ? Net->GetItemName(M.MainID, M.SubID) : FString::Printf(TEXT("Item(%d,%d)"), M.MainID, M.SubID);
			PMarketMyStallListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(TinyFont)
					.Text(FText::FromString(FString::Printf(TEXT("• [%d,%d] %s x%d — %lld Gold"), M.SaleX, M.SaleY, *IName, M.TurnNum, M.Price)))
					.ColorAndOpacity(FSlateColor(RxSRGB(165, 255, 180)))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeRowBtn(TEXT("ถอด (DisItem)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketDisItemClicked, M.SaleX, M.SaleY))
				]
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
			if (B.bSold || B.TurnNum <= 0) continue;
			const FString IName = Net ? Net->GetItemName(B.MainID, B.SubID) : FString::Printf(TEXT("Item(%d,%d)"), B.MainID, B.SubID);
			PMarketBrowseListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("  ↳ [%d,%d] %s x%d (%lld Gold)"), B.SaleX, B.SaleY, *IName, B.TurnNum, B.Price))).ColorAndOpacity(FSlateColor(FLinearColor::White)) ]
				+ SHorizontalBox::Slot().AutoWidth()[ MakeRowBtn(TEXT("ซื้อ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPMarketBuyItemClicked, B.SellerGaeaID, B.SaleX, B.SaleY, 1)) ]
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
		if (MyTradeOfferSlots.Num() == 0)
		{
			TradeMyOfferListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีของ)"))).ColorAndOpacity(FSlateColor(RxSRGB(150, 160, 175))) ];
		}
		for (const FTradeOfferSlot& S : MyTradeOfferSlots)
		{
			TradeMyOfferListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(TinyFont)
					.Text(FText::FromString(FString::Printf(TEXT("• (%d,%d) %s"), S.PosX, S.PosY, *S.Label)))
					.ColorAndOpacity(FSlateColor(RxSRGB(155, 240, 255)))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeRowBtn(TEXT("นำออก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeRemoveMyItemClicked, S.PosX, S.PosY))
				]
			];
		}
	}
	if (TradePartnerOfferListBox.IsValid())
	{
		TradePartnerOfferListBox->ClearChildren();
		if (PartnerTradeOfferSlots.Num() == 0)
		{
			TradePartnerOfferListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("(ยังไม่มีของ)"))).ColorAndOpacity(FSlateColor(RxSRGB(150, 160, 175))) ];
		}
		for (const FTradeOfferSlot& S : PartnerTradeOfferSlots)
		{
			TradePartnerOfferListBox->AddSlot().AutoHeight()
			[
				SNew(STextBlock).Font(TinyFont)
				.Text(FText::FromString(FString::Printf(TEXT("• (%d,%d) %s"), S.PosX, S.PosY, *S.Label)))
				.ColorAndOpacity(FSlateColor(RxSRGB(255, 200, 140)))
			];
		}
	}
	if (TradeBagQuickListBox.IsValid())
	{
		TradeBagQuickListBox->ClearChildren();
		const int32 MaxShow = FMath::Min(LocalInventory.Num(), 6);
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

	for (int32 c = 0; c < 3; ++c)
	{
		if (LockerChannelTabBorders[c].IsValid())
		{
			LockerChannelTabBorders[c]->SetBorderBackgroundColor(
				(c == ActiveStorageChannel) ? RxSRGB(40, 95, 165, 220) : RxSRGB(20, 32, 48, 165));
		}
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
		const TArray<FRanStorageItemInfo> ChannelItems = Net ? Net->GetCachedStorageItems(ActiveStorageChannel) : StorageItems;
		int32 Count = 0;
		for (const FRanStorageItemInfo& S : ChannelItems)
		{
			if (S.Channel != ActiveStorageChannel) continue;
			++Count;
			const FString IName = Net ? Net->GetItemName(S.MainID, S.SubID) : FString::Printf(TEXT("Item(%d,%d)"), S.MainID, S.SubID);
			LockerItemListBox->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("• (%d,%d) %s x%d"), S.PosX, S.PosY, *IName, S.TurnNum))).ColorAndOpacity(FSlateColor(RxSRGB(160, 250, 190))) ]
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
		const int32 MaxShow = FMath::Min(LocalInventory.Num(), 6);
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

	if (ClubHeaderText.IsValid())
	{
		if (LocalClubInfo.ClubID > 0)
		{
			ClubHeaderText->SetText(FText::FromString(FString::Printf(
				TEXT("คลับ: %s (ID #%d, Ver:%d) | ระดับ: %d\nหัวหน้าคลับ: %s\nประกาศ: %s"),
				*LocalClubInfo.ClubName, LocalClubInfo.ClubID, LocalClubInfo.MarkVer, LocalClubInfo.Rank,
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
		const TArray<FRanClubMemberInfo> Members = Net ? Net->GetCachedClubMembers() : CachedClubMembersList;
		if (Members.Num() > 0)
		{
			for (const FRanClubMemberInfo& CM : Members)
			{
				const bool bIsLeader = (CM.CharID == LocalClubInfo.MasterID);
				ClubMemberListBox->AddSlot().AutoHeight().Padding(0, 1)
				[
					SNew(STextBlock).Font(TinyFont)
					.Text(FText::FromString(FString::Printf(TEXT("• %s%s (Flags:0x%X)"),
						bIsLeader ? TEXT("[Master] ") : TEXT(""), *CM.MemberName, CM.Flags)))
					.ColorAndOpacity(FSlateColor(bIsLeader ? RxSRGB(255, 224, 120) : FLinearColor::White))
				];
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
		ShowSoftBanner(3, TEXT("คลังเก็บของ (Locker)"), FString::Printf(TEXT("เซิร์ฟเวอร์ตอบกลับ Code=%d"), FeedbackCode), 2.5f);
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
			ShowSoftBanner(3, TEXT("ไม่สามารถเปิดร้านได้"), FString::Printf(TEXT("Server FB=%d"), FeedbackCode), 2.5f);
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
					M.TurnNum = 1;
					M.Price = PendingPMarketPrice;
					MyStallItems.Add(M);
					break;
				}
			}
			AppendChatLine(FString::Printf(TEXT("[Market] วางขายสินค้าเรียบร้อยที่ช่อง (%d,%d)"), SaleX, SaleY), 6);
		}
		else
		{
			ShowSoftBanner(3, TEXT("วางขายสินค้าไม่สำเร็จ"), FString::Printf(TEXT("Feedback=%d"), FeedbackCode), 2.3f);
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
		ShowSoftBanner(bOk ? 0 : 3, TEXT("ซื้อสินค้าตลาดปลอดภาษี"),
			bOk ? FString::Printf(TEXT("ซื้อสำเร็จ (%s)"), *Info) : FString::Printf(TEXT("ไม่สำเร็จ FB=%d"), FeedbackCode), 2.5f);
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
		ToggleTradeWindow(false);
		ShowSoftBanner(3, TEXT("การแลกเปลี่ยนถูกปฏิเสธ/ไม่สำเร็จ"), FString::Printf(TEXT("Feedback=%d"), FeedbackCode), 2.5f);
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

		TArray<FTradeOfferSlot>& TargetArr = (OwnerGaeaID == CurrentGaeaID) ? MyTradeOfferSlots : PartnerTradeOfferSlots;
		TargetArr.RemoveAll([TX, TY](const FTradeOfferSlot& Existing) { return Existing.PosX == TX && Existing.PosY == TY; });
		TargetArr.Add(Slot);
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
}

void ARanPlayerController::HandlePartyMasterChanged(int32 PartyID, int32 NewMasterID)
{
	ActivePartyID = PartyID;
	AppendChatLine(FString::Printf(TEXT("[Party] หัวหน้าปาร์ตี้คนใหม่: GaeaID=%d"), NewMasterID), 2);
	RefreshPartyOverlayHUD();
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
		ShowSoftBanner(3, TEXT("แก้ไขประกาศคลับไม่สำเร็จ"), FString::Printf(TEXT("Feedback=%d"), FeedbackCode), 2.5f);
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
		RanChar->SetVehicleStateFromServer(bActive, InVehicleType);
	}
	if (FeedbackCode > 1)
	{
		AppendChatLine(FString::Printf(TEXT("[Vehicle] Server FB=%d (Active=%d Type=%d)"), FeedbackCode, bActive ? 1 : 0, InVehicleType), 6);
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
		RanChar->UpdateLocalNameplate(LocalCharProfile.CharName, Club.ClubID, Club.MarkVer, Net, UIPhase == 2);
	}
}

FReply ARanPlayerController::OnPMarketRegisterFirstBagItem()
{
	if (LocalInventory.Num() > 0) return OnPMarketRegisterBagItem(LocalInventory[0].PosX, LocalInventory[0].PosY);
	return FReply::Handled();
}

FReply ARanPlayerController::OnPMarketRegisterBagItem(int32 PosX, int32 PosY)
{
	const int64 Price = PMarketPriceInputBox.IsValid() ? FMath::Max<int64>(1, FCString::Atoi64(*PMarketPriceInputBox->GetText().ToString())) : 10000;
	PendingPMarketInvenX = PosX;
	PendingPMarketInvenY = PosY;
	PendingPMarketPrice = Price;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendPrivateMarketRegItem(PosX, PosY, Price, 1);
	}
	AppendChatLine(FString::Printf(TEXT("[Market] ส่งคำขอวางขายไอเท็ม (%d,%d) ราคา %lld Gold..."), PosX, PosY, Price), 6);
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
	AppendChatLine(FString::Printf(TEXT("[Trade] ส่งคำขอเสนอไอเท็ม (%d,%d) [%dx%d] -> ช่อง (%d,%d)..."), PosX, PosY, NeedW, NeedH, TX, TY), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeRemoveMyItemClicked(int32 TradePosX, int32 TradePosY)
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendTradeRemoveItem(TradePosX, TradePosY);
	}
	AppendChatLine(FString::Printf(TEXT("[Trade] ส่งคำขอถอนไอเท็มออกจากช่อง (%d,%d)..."), TradePosX, TradePosY), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeSetGoldClicked()
{
	const int64 OfferGold = TradeGoldInputBox.IsValid() ? FMath::Max<int64>(0, FCString::Atoi64(*TradeGoldInputBox->GetText().ToString())) : 0;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendTradeMoney(OfferGold);
	}
	AppendChatLine(FString::Printf(TEXT("[Trade] ส่งคำขอเสนอเงินแลกเปลี่ยน %lld Gold..."), OfferGold), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeLockClicked()
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendTradeLock();
	}
	AppendChatLine(TEXT("[Trade] ส่งคำขอล็อกรายการแลกเปลี่ยน (TRADE_LOCK 4699) รอเซิร์ฟเวอร์ยืนยัน..."), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeAgreeClicked()
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		Net->SendTradeAgree();
	}
	AppendChatLine(TEXT("[Trade] ส่งคำขอตกลงแลกเปลี่ยน (TRADE_AGREE 3485) รอเซิร์ฟเวอร์ยืนยัน..."), 6);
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
	const int32 NpcId = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : 0;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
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
			AppendChatLine(FString::Printf(TEXT("[Party] ส่งคำขอเตะสมาชิก GaeaID=%d ออกจากปาร์ตี้"), TargetGaeaID), 2);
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
			AppendChatLine(FString::Printf(TEXT("[Party] ส่งคำขอโอนตำแหน่งหัวหน้าปาร์ตี้ให้ GaeaID=%d"), TargetGaeaID), 2);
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

// ============================================================================
// Step 7 Delegate Handlers -> FRanParityWindows
// ============================================================================

void ARanPlayerController::HandlePutOnItemInfoUpdated(int32 SlotIndex, const FRanPutOnItemInfo& ItemInfo)
{
	if (ItemInfo.IsValid())
	{
		HandlePutOnItemReceived(SlotIndex, ItemInfo.MainID, ItemInfo.SubID);
	}
	else
	{
		LocalEquippedItems.Remove(SlotIndex);
	}
	if (ParityWindows.IsValid())
	{
		ParityWindows->RefreshCharacterWindow(this);
	}
}

void ARanPlayerController::HandlePutOnItemReleased(int32 SlotIndex)
{
	if (SlotIndex >= 0 && SlotIndex < 20)
	{
		LocalEquippedItems.Remove(SlotIndex);
		if (ParityWindows.IsValid())
		{
			ParityWindows->RefreshCharacterWindow(this);
		}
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
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnNpcSellResult(this, bSuccess, Message);
	}
	AppendChatLine(FString::Printf(TEXT("[Sell] %s"), *Message), 6);
}

void ARanPlayerController::HandleNpcShopPurchaseResult(bool bSuccess, int32 FeedbackCode, const FString& Message)
{
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnNpcShopPurchaseResult(this, bSuccess, FeedbackCode, Message);
	}
	AppendChatLine(FString::Printf(TEXT("[NpcShop] %s (Code=%d)"), *Message, FeedbackCode), 6);
}

void ARanPlayerController::HandleNpcExchangeResult(bool bSuccess, int32 FeedbackCode, const FString& Message)
{
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnNpcExchangeResult(this, bSuccess, FeedbackCode, Message);
	}
	AppendChatLine(FString::Printf(TEXT("[Exchange] %s (Code=%d)"), *Message, FeedbackCode), 6);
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
	ShowSoftBanner(FeedbackCode == 1 ? 0 : 1, TEXT("ส่งภารกิจ (Quest Complete)"),
		FString::Printf(TEXT("Quest #%d Code=%d"), QuestID, FeedbackCode), 2.8f);
	if (ParityWindows.IsValid())
	{
		ParityWindows->RefreshQuestWindow(this);
	}
}

void ARanPlayerController::HandleQuestActionFeedback(int32 MsgType, int32 QuestID, int32 FeedbackCode)
{
	AppendChatLine(FString::Printf(TEXT("[Quest] Msg=%d Quest=#%d Code=%d"), MsgType, QuestID, FeedbackCode), 6);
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
