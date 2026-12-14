#include "RanGameMode.h"
#include "RanNetBridgeSubsystem.h"
#include "RanPlayerCharacter.h"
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
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeRxBtn(TEXT("รับของขวัญจาก Item Bank (ส่งลิงก์ลงแชท)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnItemMallSelectClicked, 5)) ],
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnItemMallSelectClicked, 0))
	];

	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.0f, 4.0f, 0.0f, 0.0f)[ TyrannyHudBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ NpcDialogBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(18.0f, 0.0f, 0.0f, 0.0f)[ QuestPanelBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.0f, 0.0f, 180.0f, 0.0f)[ UpgradePanelBox.ToSharedRef() ];
	RootOverlayRef->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(180.0f, 0.0f, 0.0f, 0.0f)[ ItemMallPanelBox.ToSharedRef() ];
}

void ARanPlayerController::RefreshPhaseRXVisibility()
{
	if (TyrannyHudBox.IsValid()) TyrannyHudBox->SetVisibility(UIPhase == 2 ? EVisibility::Visible : EVisibility::Collapsed);
	if (NpcDialogBox.IsValid()) NpcDialogBox->SetVisibility((UIPhase == 2 && bNpcDialogOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (QuestPanelBox.IsValid()) QuestPanelBox->SetVisibility((UIPhase == 2 && bQuestWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (UpgradePanelBox.IsValid()) UpgradePanelBox->SetVisibility((UIPhase == 2 && bUpgradeWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ItemMallPanelBox.IsValid()) ItemMallPanelBox->SetVisibility((UIPhase == 2 && bItemMallOpen) ? EVisibility::Visible : EVisibility::Collapsed);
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

	// Hotkeys for Phases R/S/U/X
	const bool bTyping = ChatInputBox.IsValid() && ChatInputBox->HasKeyboardFocus();
	if (!bTyping)
	{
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

void ARanPlayerController::OpenNpcDialog(const FString& NpcName)
{
	ActiveNpcDialogName = NpcName;
	bNpcDialogOpen = true;
	if (NpcDialogTitleText.IsValid())
	{
		NpcDialogTitleText->SetText(FText::FromString(FString::Printf(TEXT("[%s]\nสวัสดีนักเรียน! ต้องการรับบริการด้านใด?"), *NpcName)));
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
	if (ActionIdx == 0) { bNpcDialogOpen = false; RefreshUIState(); return FReply::Handled(); }
	if (ActionIdx == 10) { bUpgradeWindowOpen = false; RefreshUIState(); return FReply::Handled(); }
	bNpcDialogOpen = false;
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
				NextGrade >= 11 ? TEXT("Crimson-Violet (+11)") : (NextGrade >= 9 ? TEXT("Gold (+9)") : (NextGrade >= 7 ? TEXT("Cyan (+7)") : TEXT("ปกติ"))))));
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
