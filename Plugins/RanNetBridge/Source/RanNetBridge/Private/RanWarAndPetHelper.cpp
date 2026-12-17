// RanWarAndPetHelper.cpp — Step 8 (v3.8.0): Auto-Loot Companion Pet, Tyranny/Club War Scoreboard & Tower HUD, -RanTestStep8 Hook

#include "RanWarAndPetHelper.h"
#include "RanCharacterAppearance.h"
#include "RanGameMode.h"
#include "RanNpcAnimHelper.h"
#include "RanPlayerCharacter.h"
#include "RanClubEmblemManager.h"
#include "RanNetBridgeSubsystem.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SNullWidget.h"
#include "Styling/CoreStyle.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"

namespace
{
	FORCEINLINE FLinearColor WpSRGB(uint8 R, uint8 G, uint8 B, uint8 A = 255)
	{
		return FLinearColor::FromSRGBColor(FColor(R, G, B, A));
	}

	FString GetSchoolShortName(int32 SchoolIdx)
	{
		switch (SchoolIdx)
		{
		case 0: return TEXT("SG");
		case 1: return TEXT("MP");
		case 2: return TEXT("PHX");
		default: return TEXT("NEU");
		}
	}

	FLinearColor GetSchoolColor(int32 SchoolIdx)
	{
		switch (SchoolIdx)
		{
		case 0: return WpSRGB(65, 185, 255);   // Sacred Gate: cyan-blue
		case 1: return WpSRGB(255, 85, 95);    // Mystic Peak: crimson-red
		case 2: return WpSRGB(255, 205, 65);   // Phoenix: gold
		default: return WpSRGB(145, 155, 170); // Neutral: slate grey
		}
	}

	FString GetTyrannyStateLabel(int32 StateIdx)
	{
		switch (StateIdx)
		{
		case 0: return TEXT("IDLE");
		case 1: return TEXT("REGISTER");
		case 2: return TEXT("BATTLE");
		case 3: return TEXT("REWARD");
		case 4: return TEXT("END");
		default: return FString::Printf(TEXT("STATE_%d"), StateIdx);
		}
	}
}

TSharedRef<SWidget> FRanWarAndPetHelper::BuildPetStatusWidget(
	ARanPlayerController* PC,
	const FSlateFontInfo& BodyFont,
	const FSlateFontInfo& SmallFont)
{
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	auto MakeBtn = [&](const FString& Label, FOnClicked OnClick, bool bSmall = true) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(&PC->RanButtonStyle)
			.OnClicked(OnClick)
			.ContentPadding(FMargin(6.0f, 2.0f))
			[
				SNew(STextBlock)
				.Font(bSmall ? SmallFont : BodyFont)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
			];
	};

	SAssignNew(PetStatusBox, SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(WpSRGB(14, 24, 38, 228))
		.Padding(FMargin(8.0f, 6.0f))
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SAssignNew(PetStatusHeaderText, STextBlock)
					.Font(BodyFont)
					.Text(FText::FromString(TEXT("Companion Pet [L]: OFF")))
					.ColorAndOpacity(FSlateColor(WpSRGB(255, 215, 120)))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
				[
					MakeBtn(TEXT("Summon/Dismiss [L]"), FOnClicked::CreateLambda([this, PC]() -> FReply
					{
						TogglePet(PC);
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
				[
					MakeBtn(TEXT("Auto-Loot"), FOnClicked::CreateLambda([this, PC]() -> FReply
					{
						TogglePetAutoLoot(PC);
						return FReply::Handled();
					}))
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(PetStatusDetailText, STextBlock)
				.Font(SmallFont)
				.Text(FText::FromString(TEXT("Auto-Loot: ON (0.35s) | SkillA: Ready | SkillB: Off")))
				.ColorAndOpacity(FSlateColor(WpSRGB(185, 220, 245)))
			]
		];

	return PetStatusBox.ToSharedRef();
}

TSharedRef<SWidget> FRanWarAndPetHelper::BuildWarScoreboardWindow(
	ARanPlayerController* PC,
	const FSlateFontInfo& TitleFont,
	const FSlateFontInfo& BodyFont,
	const FSlateFontInfo& SmallFont)
{
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));

	auto MakeActionBtn = [&](const FString& Label, FOnClicked OnClick) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(&PC->RanButtonStyle)
			.OnClicked(OnClick)
			.ContentPadding(FMargin(8.0f, 4.0f))
			[
				SNew(STextBlock)
				.Font(SmallFont)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
			];
	};

	auto MakeTabBtn = [&](int32 TabIdx, const FString& Label) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(&PC->RanButtonStyle)
			.OnClicked_Lambda([this, PC, TabIdx]() -> FReply
			{
				SetActiveWarTab(PC, TabIdx);
				return FReply::Handled();
			})
			.ContentPadding(FMargin(4.0f, 3.0f))
			[
				SAssignNew(WarTabBorders[TabIdx], SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(TabIdx == 0 ? WpSRGB(40, 95, 165, 210) : WpSRGB(20, 32, 48, 170))
				.Padding(FMargin(6.0f, 2.0f))
				[
					SNew(STextBlock)
					.Font(SmallFont)
					.Text(FText::FromString(Label))
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
			];
	};

	// Compact 3-tower row for top-center HUD (also updated live)
	SAssignNew(WarScoreboardBox, SBox)
		.WidthOverride(640.0f)
		.HeightOverride(480.0f)
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(WpSRGB(14, 20, 32, 240))
			.Padding(FMargin(10.0f))
			[
				SNew(SVerticalBox)
				// Title bar
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Font(TitleFont)
						.Text(FText::FromString(TEXT("Tyranny War & Club War Scoreboard")))
						.ColorAndOpacity(FSlateColor(WpSRGB(255, 218, 115)))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton)
						.ButtonStyle(&PC->RanCloseButtonStyle)
						.OnClicked_Lambda([this, PC]() -> FReply
						{
							SetWarScoreboardOpen(PC, false);
							return FReply::Handled();
						})
						.ContentPadding(FMargin(8.0f, 2.0f))
						[
							SNew(STextBlock).Font(BodyFont).Text(FText::FromString(TEXT("X"))).ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
				]
				// State summary
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
				[
					SAssignNew(WarHeaderSummaryText, STextBlock)
					.Font(BodyFont)
					.Text(FText::FromString(TEXT("Tyranny Status: IDLE | Timer: 00:00 | Registered: No")))
					.ColorAndOpacity(FSlateColor(WpSRGB(210, 230, 250)))
				]
				// 3-Tower capture HUD
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
					[
						SAssignNew(WarTowerPills[0], SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(WpSRGB(35, 45, 60, 220))
						.Padding(FMargin(6.0f, 4.0f))
						[
							SAssignNew(WarTowerTexts[0], STextBlock)
							.Font(SmallFont)
							.Text(FText::FromString(TEXT("Tower 1 (North): NEU")))
							.ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2, 0)
					[
						SAssignNew(WarTowerPills[1], SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(WpSRGB(35, 45, 60, 220))
						.Padding(FMargin(6.0f, 4.0f))
						[
							SAssignNew(WarTowerTexts[1], STextBlock)
							.Font(SmallFont)
							.Text(FText::FromString(TEXT("Tower 2 (Center): NEU")))
							.ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(4, 0, 0, 0)
					[
						SAssignNew(WarTowerPills[2], SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(WpSRGB(35, 45, 60, 220))
						.Padding(FMargin(6.0f, 4.0f))
						[
							SAssignNew(WarTowerTexts[2], STextBlock)
							.Font(SmallFont)
							.Text(FText::FromString(TEXT("Tower 3 (South): NEU")))
							.ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
				]
				// Action buttons row
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
					[
						MakeActionBtn(TEXT("Register / Cancel"), FOnClicked::CreateLambda([this, PC]() -> FReply
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								const FRanTyrannyStateInfo S = Net->GetTyrannyState();
								Net->SendTyrannyRegister(PC->LocalCharProfile.CharID, PC->LocalCharProfile.Level, !S.bRegistered);
								PC->AppendChatLine(FString::Printf(TEXT("[Tyranny] Sending %s request..."), S.bRegistered ? TEXT("Unregister") : TEXT("Register")));
							}
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
					[
						MakeActionBtn(TEXT("Late Join"), FOnClicked::CreateLambda([PC]() -> FReply
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendTyrannyLateJoin(PC->LocalCharProfile.CharID, PC->LocalCharProfile.Level);
								PC->AppendChatLine(TEXT("[Tyranny] Sending Late Join request..."));
							}
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
					[
						MakeActionBtn(TEXT("Rejoin"), FOnClicked::CreateLambda([PC]() -> FReply
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendTyrannyRejoin();
							}
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
					[
						MakeActionBtn(TEXT("Exit Map"), FOnClicked::CreateLambda([PC]() -> FReply
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendTyrannyMapExit();
							}
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
					[
						MakeActionBtn(TEXT("Revive"), FOnClicked::CreateLambda([PC]() -> FReply
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendTyrannyRevive();
							}
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakeActionBtn(TEXT("Refresh"), FOnClicked::CreateLambda([this, PC]() -> FReply
						{
							if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendTyrannyTowerInfoReq();
								Net->SendTyrannyRankingReq();
								Net->SendTyrannyClubRankingReq();
								Net->SendClubWarRankingReq();
								Net->SendClubWarClubRankingReq();
							}
							RefreshWarScoreboardUI(PC);
							return FReply::Handled();
						}))
					]
				]
				// Tabs row
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakeTabBtn(0, TEXT("Tyranny Player")) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakeTabBtn(1, TEXT("Tyranny Club")) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakeTabBtn(2, TEXT("ClubWar Player")) ]
					+ SHorizontalBox::Slot().AutoWidth()[ MakeTabBtn(3, TEXT("ClubWar Club")) ]
				]
				// Scrollable rank list
				+ SVerticalBox::Slot().FillHeight(1.0f)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(WpSRGB(10, 14, 24, 210))
					.Padding(FMargin(6.0f))
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(WarRankListBox, SVerticalBox)
						]
					]
				]
			]
		];

	return WarScoreboardBox.ToSharedRef();
}

void FRanWarAndPetHelper::RefreshVisibility(ARanPlayerController* PC)
{
	const bool bInWorld = (PC && PC->UIPhase == 2);
	if (WarScoreboardBox.IsValid())
	{
		WarScoreboardBox->SetVisibility((bInWorld && bWarScoreboardOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (PetStatusBox.IsValid())
	{
		PetStatusBox->SetVisibility((bInWorld && (bPetHudVisible || bServerPetActive)) ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

void FRanWarAndPetHelper::SetWarScoreboardOpen(ARanPlayerController* PC, bool bOpen)
{
	bWarScoreboardOpen = bOpen;
	if (bWarScoreboardOpen && PC)
	{
		if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendTyrannyTowerInfoReq();
			Net->SendTyrannyRankingReq();
			Net->SendTyrannyClubRankingReq();
			Net->SendClubWarRankingReq();
			Net->SendClubWarClubRankingReq();
		}
		RefreshWarScoreboardUI(PC);
	}
	RefreshVisibility(PC);
}

void FRanWarAndPetHelper::ToggleWarScoreboard(ARanPlayerController* PC)
{
	SetWarScoreboardOpen(PC, !bWarScoreboardOpen);
}

void FRanWarAndPetHelper::SetActiveWarTab(ARanPlayerController* PC, int32 TabIdx)
{
	ActiveWarTab = FMath::Clamp(TabIdx, 0, 3);
	for (int32 i = 0; i < 4; ++i)
	{
		if (WarTabBorders[i].IsValid())
		{
			WarTabBorders[i]->SetBorderBackgroundColor(
				(i == ActiveWarTab) ? WpSRGB(40, 95, 165, 220) : WpSRGB(20, 32, 48, 175));
		}
	}
	RefreshWarScoreboardUI(PC);
}

void FRanWarAndPetHelper::RefreshTyrannyBannerUI(ARanPlayerController* PC)
{
	if (!PC) return;

	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (Net)
	{
		CachedTyrannyState = Net->GetTyrannyState();
		TArray<int32> Schools = Net->GetTyrannyTowerSchools();
		TArray<int32> Clubs = Net->GetTyrannyTowerClubs();
		for (int32 i = 0; i < 3; ++i)
		{
			if (Schools.IsValidIndex(i)) TowerSchools[i] = Schools[i];
			if (Clubs.IsValidIndex(i)) TowerClubs[i] = Clubs[i];
		}
	}

	const float RawTimer = (CachedTyrannyState.RemainTimeSec > 0.0f)
		? CachedTyrannyState.RemainTimeSec
		: (CachedTyrannyState.NextStartRemainTimeSec > 0.0f ? CachedTyrannyState.NextStartRemainTimeSec : PC->TyrannyTimerSeconds);
	const int32 TotalSec = FMath::Max(0, FMath::RoundToInt(RawTimer));
	const int32 Min = TotalSec / 60;
	const int32 Sec = TotalSec % 60;

	if (PC->TyrannyTimerText.IsValid())
	{
		PC->TyrannyTimerText->SetText(FText::FromString(FString::Printf(
			TEXT("Tyranny [%s]  %02d:%02d  |  T1:%s  T2:%s  T3:%s"),
			*GetTyrannyStateLabel(CachedTyrannyState.State),
			Min, Sec,
			*GetSchoolShortName(TowerSchools[0]),
			*GetSchoolShortName(TowerSchools[1]),
			*GetSchoolShortName(TowerSchools[2]))));
	}
}

void FRanWarAndPetHelper::RefreshWarScoreboardUI(ARanPlayerController* PC)
{
	if (!PC) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (Net)
	{
		CachedTyrannyState = Net->GetTyrannyState();
		TArray<int32> Schools = Net->GetTyrannyTowerSchools();
		TArray<int32> Clubs = Net->GetTyrannyTowerClubs();
		for (int32 i = 0; i < 3; ++i)
		{
			if (Schools.IsValidIndex(i)) TowerSchools[i] = Schools[i];
			if (Clubs.IsValidIndex(i)) TowerClubs[i] = Clubs[i];
		}
	}

	if (WarHeaderSummaryText.IsValid())
	{
		const float RemSec = (CachedTyrannyState.RemainTimeSec > 0.0f)
			? CachedTyrannyState.RemainTimeSec
			: CachedTyrannyState.NextStartRemainTimeSec;
		const int32 TotalSec = FMath::Max(0, FMath::RoundToInt(RemSec));
		WarHeaderSummaryText->SetText(FText::FromString(FString::Printf(
			TEXT("Status: %s | Remain: %02d:%02d | Registered: %s | Winner: %s"),
			*GetTyrannyStateLabel(CachedTyrannyState.State),
			TotalSec / 60, TotalSec % 60,
			CachedTyrannyState.bRegistered ? TEXT("YES") : TEXT("No"),
			*GetSchoolShortName(CachedTyrannyState.SchoolWinner))));
	}

	const TCHAR* TowerLabels[3] = { TEXT("Tower 1 (N)"), TEXT("Tower 2 (C)"), TEXT("Tower 3 (S)") };
	for (int32 i = 0; i < 3; ++i)
	{
		const int32 Sch = TowerSchools[i];
		const int32 ClubID = TowerClubs[i];
		const FLinearColor Col = GetSchoolColor(Sch);
		if (WarTowerPills[i].IsValid())
		{
			WarTowerPills[i]->SetBorderBackgroundColor(FLinearColor(Col.R * 0.35f, Col.G * 0.35f, Col.B * 0.35f, 0.90f));
		}
		if (WarTowerTexts[i].IsValid())
		{
			FString Label = FString::Printf(TEXT("%s: %s"), TowerLabels[i], *GetSchoolShortName(Sch));
			if (ClubID > 0)
			{
				Label += FString::Printf(TEXT(" (C#%d)"), ClubID);
			}
			WarTowerTexts[i]->SetText(FText::FromString(Label));
			WarTowerTexts[i]->SetColorAndOpacity(FSlateColor(Col));
		}
	}

	if (!WarRankListBox.IsValid())
	{
		return;
	}
	WarRankListBox->ClearChildren();
	const FSlateFontInfo SmallFont = PC->GetThaiFont(9);

	auto AddRow = [&](const FString& Line, const FLinearColor& Color)
	{
		WarRankListBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(STextBlock)
			.Font(SmallFont)
			.Text(FText::FromString(Line))
			.ColorAndOpacity(FSlateColor(Color))
		];
	};

	if (!Net)
	{
		AddRow(TEXT("(Offline — connect to server for live Tyranny/ClubWar rankings)"), WpSRGB(175, 185, 200));
		return;
	}

	if (ActiveWarTab == 0)
	{
		AddRow(TEXT("Rank | Name                 | School | K / D   | Damage   | Heal     | Points"), WpSRGB(255, 220, 120));
		const TArray<FRanTyrannyPlayerRankEntry> Rows = Net->GetTyrannyPlayerRankings();
		if (Rows.Num() == 0) AddRow(TEXT("(No Tyranny player rankings received yet)"), WpSRGB(160, 175, 195));
		for (const FRanTyrannyPlayerRankEntry& R : Rows)
		{
			AddRow(FString::Printf(TEXT("#%-3d | %-20s | %-6s | %2d/%-4d | %-8d | %-8d | %d"),
				R.Rank, *R.CharName, *GetSchoolShortName(R.School),
				R.ScoreKill, R.ScoreDeath, R.ScoreDamage, R.ScoreHeal, R.TotalPoint),
				GetSchoolColor(R.School));
		}
	}
	else if (ActiveWarTab == 1)
	{
		AddRow(TEXT("Rank | ClubID | Club Name                  | Kills | Deaths | Points"), WpSRGB(255, 220, 120));
		const TArray<FRanWarClubRankEntry> Rows = Net->GetTyrannyClubRankings();
		if (Rows.Num() == 0) AddRow(TEXT("(No Tyranny club rankings received yet)"), WpSRGB(160, 175, 195));
		for (const FRanWarClubRankEntry& R : Rows)
		{
			AddRow(FString::Printf(TEXT("#%-3d | %-6d | %-26s | %-5d | %-6d | %d"),
				R.Rank, R.ClubID, *R.ClubName, R.Kills, R.Deaths, R.Points),
				FLinearColor::White);
		}
	}
	else if (ActiveWarTab == 2)
	{
		AddRow(TEXT("Rank | Name                 | School | Kills | Deaths | Points"), WpSRGB(255, 220, 120));
		const TArray<FRanWarPlayerRankEntry> Rows = Net->GetClubWarPlayerRankings();
		if (Rows.Num() == 0) AddRow(TEXT("(No Club War player rankings received yet)"), WpSRGB(160, 175, 195));
		for (const FRanWarPlayerRankEntry& R : Rows)
		{
			AddRow(FString::Printf(TEXT("#%-3d | %-20s | %-6s | %-5d | %-6d | %d"),
				R.Rank, *R.CharName, *GetSchoolShortName(R.School), R.Kills, R.Deaths, R.Points),
				GetSchoolColor(R.School));
		}
	}
	else
	{
		AddRow(TEXT("Rank | ClubID | Club Name                  | Kills | Deaths | Points"), WpSRGB(255, 220, 120));
		const TArray<FRanWarClubRankEntry> Rows = Net->GetClubWarClubRankings();
		if (Rows.Num() == 0) AddRow(TEXT("(No Club War club rankings received yet)"), WpSRGB(160, 175, 195));
		for (const FRanWarClubRankEntry& R : Rows)
		{
			AddRow(FString::Printf(TEXT("#%-3d | %-6d | %-26s | %-5d | %-6d | %d"),
				R.Rank, R.ClubID, *R.ClubName, R.Kills, R.Deaths, R.Points),
				FLinearColor::White);
		}
	}
}

void FRanWarAndPetHelper::RefreshPetStatusUI(ARanPlayerController* PC)
{
	if (!PC) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(PC->GetPawn());
	const bool bLocalVisual = RanChar && RanChar->IsPetActive();
	const bool bNetActive = Net && Net->IsPetActive();
	const bool bActive = bNetActive || bLocalVisual;

	if (PetStatusHeaderText.IsValid())
	{
		if (bNetActive)
		{
			if (PC && PC->IsDevToolsEnabled())
			{
				PetStatusHeaderText->SetText(FText::FromString(FString::Printf(
					TEXT("Companion Pet [L]: ACTIVE (GUID:%d Type:%d)"),
					Net->GetActivePetGUID(), Net->GetActivePetType())));
			}
			else
			{
				PetStatusHeaderText->SetText(FText::FromString(TEXT("Companion Pet [L]: ACTIVE")));
			}
		}
		else if (bLocalVisual)
		{
			PetStatusHeaderText->SetText(FText::FromString(TEXT("Companion Pet [L]: ACTIVE (Local)")));
		}
		else
		{
			PetStatusHeaderText->SetText(FText::FromString(TEXT("Companion Pet [L]: OFF")));
		}
	}

	if (PetStatusDetailText.IsValid())
	{
		PetStatusDetailText->SetText(FText::FromString(FString::Printf(
			TEXT("Auto-Loot: %s (0.35s) | SkillA:%s | SkillB:%s"),
			(bActive && bPetAutoLootEnabled) ? TEXT("ACTIVE") : (bPetAutoLootEnabled ? TEXT("Armed") : TEXT("Paused")),
			bPetRightOfItemA ? TEXT("ON") : TEXT("Off"),
			bPetRightOfItemB ? TEXT("ON") : TEXT("Off"))));
	}
}

void FRanWarAndPetHelper::TogglePet(ARanPlayerController* PC)
{
	if (!PC) return;
	URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(PC->GetPawn());

	bPetHudVisible = !bPetHudVisible;

	if (Net && Net->IsConnected())
	{
		if (Net->IsPetActive())
		{
			Net->SendPetUnuseCard(Net->GetActivePetGUID(), Net->GetActivePetID());
			bPetHudVisible = false;
			PC->AppendChatLine(TEXT("[Pet] Dismissing companion pet..."));
		}
		else
		{
			// Find a Pet Card (EXITEM_PET_CARD == 35) in inventory
			bool bSentCard = false;
			for (const FRanInvenItemInfo& Item : PC->LocalInventory)
			{
				FRanItemStatMeta Meta;
				const bool bHasMeta = Net->GetItemStatMeta(Item.MainID, Item.SubID, Meta);
				const FString Name = Net->GetItemName(Item.MainID, Item.SubID);
				if ((bHasMeta && Meta.ItemType == 35) || Name.Contains(TEXT("Pet Card"), ESearchCase::IgnoreCase))
				{
					Net->SendPetUseCard(Item.PosX, Item.PosY, false);
					bSentCard = true;
					bPetHudVisible = true;
					PC->AppendChatLine(FString::Printf(TEXT("[Pet] Activating %s (%d,%d)..."), *Name, Item.PosX, Item.PosY));
					break;
				}
			}
			if (!bSentCard && RanChar)
			{
				// Fallback: toggle local companion actor + Pet HUD for offline/preview
				RanChar->TogglePet();
				PC->AppendChatLine(TEXT("[Pet] No Pet Card in bag — toggled local companion pet."));
			}
		}
	}
	else if (RanChar)
	{
		RanChar->TogglePet();
		bPetHudVisible = RanChar->IsPetActive();
	}

	RefreshPetStatusUI(PC);
	RefreshVisibility(PC);
}

void FRanWarAndPetHelper::TogglePetAutoLoot(ARanPlayerController* PC)
{
	if (!PC) return;
	bPetAutoLootEnabled = !bPetAutoLootEnabled;
	if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (Net->IsConnected())
		{
			Net->SendPetGetRightOfItemA(bPetAutoLootEnabled);
		}
	}
	PC->AppendChatLine(FString::Printf(TEXT("[Pet] Auto-Loot %s."), bPetAutoLootEnabled ? TEXT("ENABLED") : TEXT("PAUSED")));
	RefreshPetStatusUI(PC);
}

FString FRanWarAndPetHelper::ResolvePetStemForServer(
	URanNetBridgeSubsystem* Net,
	int32 PetID,
	int32 PetType,
	FString& OutSkeletonStem) const
{
	(void)PetID; // v4.9.2: NEVER decode DB m_dwPetID into ItemCpsMap(0, PetID) — that spawned a katana sword!
	OutSkeletonStem.Empty();
	if (!Net)
	{
		return FString();
	}

	// Priority 1: Exact m_sPetID (ActivePetMainID, ActivePetSubID) from SNETPET_REQ_USEPETCARD_FB / SDROPPET
	// Matches Juver2010 GLPetClient::SkinLoad -> GLCrowDataMan::GetCrowData(m_sPetID)!
	const int32 PetMainID = Net->GetActivePetMainID();
	const int32 PetSubID  = Net->GetActivePetSubID();
	if (PetMainID >= 0 && PetSubID >= 0)
	{
		const FString DirectRig = Net->GetCrowRigAssetPath(PetMainID, PetSubID);
		if (!DirectRig.IsEmpty())
		{
			const FString ResolvedRig = FRanCharacterAppearance::ResolvePetMeshPath(DirectRig);
			if (!ResolvedRig.IsEmpty() && !ResolvedRig.Contains(TEXT("SM_RanPet_Cat")))
			{
				OutSkeletonStem = Net->GetCrowSkeletonStem(PetMainID, PetSubID);
				return DirectRig;
			}
		}
	}

	// Priority 2: Rigged Pet Crow at (64, PetType) in CrowChfMap.tsv!
	if (PetType >= 0)
	{
		OutSkeletonStem = Net->GetCrowSkeletonStem(64, PetType);
		const FString CrowRigPath = Net->GetCrowRigAssetPath(64, PetType);
		if (!CrowRigPath.IsEmpty())
		{
			const FString ResolvedRig = FRanCharacterAppearance::ResolvePetMeshPath(CrowRigPath);
			if (!ResolvedRig.IsEmpty() && !ResolvedRig.Contains(TEXT("SM_RanPet_Cat")))
			{
				return CrowRigPath;
			}
		}
	}

	// Priority 3: Pet CHF stem candidates under /Game/RanChars/Pets/ and /Game/RanChars/CrowsRigged/
	TArray<FString> StemCandidates;
	auto AddCandidate = [&StemCandidates](const FString& InRaw)
	{
		FString S = InRaw.TrimStartAndEnd();
		if (S.IsEmpty())
		{
			return;
		}
		StemCandidates.AddUnique(S);
		if (S.StartsWith(TEXT("SM_CrowMxf_s_"), ESearchCase::IgnoreCase))
		{
			StemCandidates.AddUnique(S.Mid(13));
		}
		else if (S.StartsWith(TEXT("SM_CrowMxf_"), ESearchCase::IgnoreCase))
		{
			StemCandidates.AddUnique(S.Mid(11));
		}
		else if (S.StartsWith(TEXT("SM_Crow_"), ESearchCase::IgnoreCase))
		{
			StemCandidates.AddUnique(S.Mid(8));
		}
	};

	if (PetMainID >= 0 && PetSubID >= 0)
	{
		AddCandidate(Net->GetCrowChfAsset(PetMainID, PetSubID));
	}
	if (PetType >= 0)
	{
		AddCandidate(Net->GetCrowChfAsset(64, PetType));
		StemCandidates.AddUnique(FString::Printf(TEXT("pet_%02d"), PetType + 1));
		StemCandidates.AddUnique(FString::Printf(TEXT("pet_%03d"), PetType));
	}

	for (const FString& Cand : StemCandidates)
	{
		const FString Resolved = FRanCharacterAppearance::ResolvePetMeshPath(Cand);
		if (!Resolved.IsEmpty() && !Resolved.Contains(TEXT("SM_RanPet_Cat")))
		{
			if (OutSkeletonStem.IsEmpty())
			{
				OutSkeletonStem = Net->GetCrowSkeletonStemByChf(Cand);
			}
			return Cand;
		}
	}

	// Safe fallback: Cute 3D Cat Pet (NEVER a sword or weapon!)
	return TEXT("/Game/RanChars/Accessories/SM_RanPet_Cat.SM_RanPet_Cat");
}

void FRanWarAndPetHelper::HandlePetStateChanged(ARanPlayerController* PC, bool bActive, int32 PetGUID, int32 PetID, int32 PetType, int32 FeedbackCode)
{
	bServerPetActive = bActive;
	if (bActive)
	{
		bPetHudVisible = true;
	}
	else
	{
		PetLootWalkTimer = 0.0f;
	}
	if (PC)
	{
		URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		if (bActive)
		{
			ActivePetStem = ResolvePetStemForServer(Net, PetID, PetType, ActivePetSkeletonStem);
		}
		else
		{
			ActivePetStem.Empty();
			ActivePetSkeletonStem.Empty();
		}

		if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(PC->GetPawn()))
		{
			if (bActive && !ActivePetStem.IsEmpty())
			{
				RanChar->SetPetVisualFromServer(true, PetType, ActivePetStem, Net);
			}
			else
			{
				RanChar->SetPetActiveFromServer(bActive, PetType);
			}
		}
		if (Net && bActive && bPetAutoLootEnabled)
		{
			Net->SendPetGetRightOfItemA(true);
		}
		UE_LOG(LogTemp, Log, TEXT("[Pet] Server state: %s (GUID=%d ID=%d Type=%d FB=%d Stem=%s)"),
			bActive ? TEXT("ACTIVE") : TEXT("INACTIVE"), PetGUID, PetID, PetType, FeedbackCode, *ActivePetStem);
		PC->AppendChatLine(bActive ? TEXT("[Pet] เรียกสัตว์เลี้ยงคู่ใจแล้ว") : TEXT("[Pet] เก็บสัตว์เลี้ยงแล้ว"));
		RefreshPetStatusUI(PC);
		RefreshVisibility(PC);
	}
}

void FRanWarAndPetHelper::HandlePetRightOfItem(ARanPlayerController* PC, int32 FeedbackCode, bool bIsSkillB)
{
	const bool bEnabled = (FeedbackCode == 0 || FeedbackCode == 1);
	if (bIsSkillB)
	{
		bPetRightOfItemB = bEnabled;
	}
	else
	{
		bPetRightOfItemA = bEnabled;
	}
	if (PC)
	{
		UE_LOG(LogTemp, Log, TEXT("[Pet] RightOfItem (%s) FB=%d"),
			bIsSkillB ? TEXT("SkillB") : TEXT("SkillA"), FeedbackCode);
		RefreshPetStatusUI(PC);
	}
}

void FRanWarAndPetHelper::HandleTyrannyStateChanged(ARanPlayerController* PC, const FRanTyrannyStateInfo& StateInfo)
{
	CachedTyrannyState = StateInfo;
	if (PC)
	{
		if (StateInfo.RemainTimeSec > 0.0f)
		{
			PC->TyrannyTimerSeconds = StateInfo.RemainTimeSec;
		}
		else if (StateInfo.NextStartRemainTimeSec > 0.0f)
		{
			PC->TyrannyTimerSeconds = StateInfo.NextStartRemainTimeSec;
		}

		if (StateInfo.State == 1 || StateInfo.State == 2)
		{
			if (URanNetBridgeSubsystem* Net = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
			{
				Net->SendTyrannyTowerInfoReq();
			}
		}
		RefreshTyrannyBannerUI(PC);
		RefreshWarScoreboardUI(PC);
	}
}

void FRanWarAndPetHelper::HandleTyrannyRegisterFeedback(ARanPlayerController* PC, int32 MsgType, int32 FeedbackCode)
{
	if (!PC) return;
	UE_LOG(LogTemp, Log, TEXT("[Tyranny] Msg %d Feedback=%d"), MsgType, FeedbackCode);
	const bool bOk = (FeedbackCode == 0 || FeedbackCode == 1);
	const FString Msg = bOk ? TEXT("ดำเนินการลงทะเบียนสงคราม Tyranny War เรียบร้อยแล้ว") : TEXT("ไม่สามารถลงทะเบียนสงคราม Tyranny War ได้ในขณะนี้");
	PC->AppendChatLine(FString::Printf(TEXT("[Tyranny] %s"), *Msg));
	PC->ShowSoftBanner(bOk ? 2 : 3, TEXT("Tyranny War"), Msg, 2.5f);
	RefreshWarScoreboardUI(PC);
}

void FRanWarAndPetHelper::HandleTyrannyTowerUpdated(ARanPlayerController* PC, int32 TowerIndex, int32 OwnerSchool, int32 OwnerClubID)
{
	if (TowerIndex >= 0 && TowerIndex < 3)
	{
		TowerSchools[TowerIndex] = OwnerSchool;
		TowerClubs[TowerIndex] = OwnerClubID;
	}
	RefreshTyrannyBannerUI(PC);
	RefreshWarScoreboardUI(PC);
}

void FRanWarAndPetHelper::HandleTyrannyRankingUpdated(ARanPlayerController* PC)
{
	RefreshWarScoreboardUI(PC);
}

void FRanWarAndPetHelper::HandleClubWarRankingUpdated(ARanPlayerController* PC)
{
	RefreshWarScoreboardUI(PC);
}

void FRanWarAndPetHelper::Tick(ARanPlayerController* PC, float DeltaSeconds)
{
	if (!PC || PC->UIPhase != 2)
	{
		return;
	}

	if (CachedTyrannyState.RemainTimeSec > 0.0f)
	{
		CachedTyrannyState.RemainTimeSec = FMath::Max(0.0f, CachedTyrannyState.RemainTimeSec - DeltaSeconds);
	}
	else if (CachedTyrannyState.NextStartRemainTimeSec > 0.0f)
	{
		CachedTyrannyState.NextStartRemainTimeSec = FMath::Max(0.0f, CachedTyrannyState.NextStartRemainTimeSec - DeltaSeconds);
	}
	RefreshTyrannyBannerUI(PC);

	TickPetAutoLoot(PC, DeltaSeconds);
	TickStep8TestHook(PC, DeltaSeconds);
}

void FRanWarAndPetHelper::TickPetAutoLoot(ARanPlayerController* PC, float DeltaSeconds)
{
	URanNetBridgeSubsystem* Net = PC ? (PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr) : nullptr;
	ARanPlayerCharacter* RanChar = PC ? Cast<ARanPlayerCharacter>(PC->GetPawn()) : nullptr;

	if (PetLootWalkTimer > 0.0f)
	{
		PetLootWalkTimer = FMath::Max(0.0f, PetLootWalkTimer - DeltaSeconds);
		if (PetLootWalkTimer <= 0.0f && RanChar && RanChar->IsUsingSkeletalPet() && RanChar->GetVelocity().Size2D() <= 25.0f)
		{
			if (USkeletalMeshComponent* PetSkel = RanChar->GetPetSkelMesh())
			{
				if (Net && !ActivePetSkeletonStem.IsEmpty())
				{
					if (UAnimSequence* IdleSeq = FRanNpcAnimHelper::LoadEntityClipFromRegistry(Net, PetSkel->GetSkeletalMeshAsset(), ActivePetSkeletonStem, TEXT("Idle")))
					{
						PetSkel->PlayAnimation(IdleSeq, true);
					}
				}
			}
		}
	}

	if (!bPetAutoLootEnabled)
	{
		return;
	}

	PetAutoLootTimer += DeltaSeconds;
	if (PetAutoLootTimer < 0.35f)
	{
		return;
	}
	PetAutoLootTimer = 0.0f;

	const bool bNetPet = Net && Net->IsConnected() && Net->IsPetActive();
	const bool bLocalPet = RanChar && RanChar->IsPetActive();
	if (bNetPet && RanChar && !bLocalPet)
	{
		const int32 NetPetType = Net->GetActivePetType();
		const int32 NetPetID = Net->GetActivePetID();
		ActivePetStem = ResolvePetStemForServer(Net, NetPetID, NetPetType, ActivePetSkeletonStem);
		if (!ActivePetStem.IsEmpty())
		{
			RanChar->SetPetVisualFromServer(true, NetPetType, ActivePetStem, Net);
		}
		else
		{
			RanChar->SetPetActiveFromServer(true, NetPetType);
		}
	}
	if (!bNetPet && !(bLocalPet && Net && Net->IsConnected()))
	{
		return;
	}

	APawn* MyPawn = PC->GetPawn();
	if (!MyPawn)
	{
		return;
	}

	const FVector MyLoc = MyPawn->GetActorLocation();
	const double NowSec = FPlatformTime::Seconds();

	// Prune expired drop cooldowns
	for (auto It = RecentlyLootedDropTimeSec.CreateIterator(); It; ++It)
	{
		if ((NowSec - It.Value()) > 1.5)
		{
			It.RemoveCurrent();
		}
	}

	float BestDistSq = 1800.0f * 1800.0f;
	int32 BestCrowType = -1;
	int32 BestGlobID = 0;
	FVector BestDropLoc = MyLoc;

	auto ScanDrops = [&](const TMap<int32, ARanPlayerController::FDroppedLoot>& Map)
	{
		for (const auto& Pair : Map)
		{
			if (RecentlyLootedDropTimeSec.Contains(Pair.Value.GlobID))
			{
				continue;
			}
			if (AActor* DropActor = Pair.Value.Actor.Get())
			{
				const float DistSq = FVector::DistSquared(MyLoc, DropActor->GetActorLocation());
				if (DistSq < BestDistSq)
				{
					BestDistSq = DistSq;
					BestCrowType = Pair.Value.CrowType;
					BestGlobID = Pair.Value.GlobID;
					BestDropLoc = DropActor->GetActorLocation();
				}
			}
		}
	};

	ScanDrops(PC->SpawnedItems);
	ScanDrops(PC->SpawnedMoney);

	const FVector CurRanPos = URanNetBridgeSubsystem::UnrealPosToRanPos(MyLoc);
	if (BestCrowType >= 0)
	{
		const FVector TarRanPos = URanNetBridgeSubsystem::UnrealPosToRanPos(BestDropLoc);
		Net->SendPetGoto(CurRanPos, TarRanPos, 0);
		Net->SendPickupField(BestCrowType, BestGlobID, true); // bPet = true
		RecentlyLootedDropTimeSec.Add(BestGlobID, NowSec);

		PetLootWalkTimer = 1.25f;
		if (RanChar && RanChar->IsUsingSkeletalPet() && !ActivePetSkeletonStem.IsEmpty())
		{
			if (USkeletalMeshComponent* PetSkel = RanChar->GetPetSkelMesh())
			{
				if (UAnimSequence* WalkSeq = FRanNpcAnimHelper::LoadEntityClipFromRegistry(Net, PetSkel->GetSkeletalMeshAsset(), ActivePetSkeletonStem, TEXT("Walk")))
				{
					PetSkel->PlayAnimation(WalkSeq, true);
				}
			}
		}
	}
	else if ((NowSec - LastPetReturnMoveSec) >= 3.0)
	{
		LastPetReturnMoveSec = NowSec;
		Net->SendPetGoto(CurRanPos, CurRanPos, 0);
	}
}

void FRanWarAndPetHelper::TickStep8TestHook(ARanPlayerController* PC, float DeltaSeconds)
{
	if (!bStep8HookEvaluated)
	{
		bStep8HookEvaluated = true;
		if (!FParse::Param(FCommandLine::Get(), TEXT("RanTestStep8")))
		{
			bStep8AuditWritten = true;
			return;
		}
	}

	if (bStep8AuditWritten)
	{
		return;
	}

	Step8WaitTimer += DeltaSeconds;
	if (Step8WaitTimer < 1.5f)
	{
		return;
	}
	bStep8AuditWritten = true;

	// Optional requested showcase state for PrintWindow capture
	FString ShowMode;
	if (FParse::Value(FCommandLine::Get(), TEXT("-RanTestStep8Show="), ShowMode))
	{
		ShowMode.TrimStartAndEndInline();
		if (ShowMode.Equals(TEXT("war"), ESearchCase::IgnoreCase))
		{
			SetWarScoreboardOpen(PC, true);
		}
		else if (ShowMode.Equals(TEXT("locker"), ESearchCase::IgnoreCase))
		{
			PC->ToggleStorageWindow();
		}
		else if (ShowMode.Equals(TEXT("club"), ESearchCase::IgnoreCase))
		{
			PC->ToggleSocialWindow(2);
		}
		else if (ShowMode.Equals(TEXT("vehicle"), ESearchCase::IgnoreCase))
		{
			if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(PC->GetPawn()))
			{
				if (!RanChar->IsVehicleMounted())
				{
					RanChar->ToggleVehicle();
				}
			}
		}
		else if (ShowMode.Equals(TEXT("pet"), ESearchCase::IgnoreCase))
		{
			TogglePet(PC);
		}
	}

	RunStep8Audit(PC);
}

void FRanWarAndPetHelper::RunStep8Audit(ARanPlayerController* PC)
{
	FRanClubEmblemManager& EmblemMgr = FRanClubEmblemManager::Get();
	EmblemMgr.EnsureInitialized();

	FString VehicleAudit = TEXT("NoPawn");
	if (PC)
	{
		if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(PC->GetPawn()))
		{
			RanChar->AuditVehicleAnims(VehicleAudit);
		}
	}

	URanNetBridgeSubsystem* Net = (PC && PC->GetGameInstance())
		? PC->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;

	const int32 StorageCount = Net ? Net->GetCachedStorageItems(-1).Num() : 0;
	const int32 PartyCount = Net ? Net->GetCachedPartyMembers().Num() : 0;
	const int32 ClubMemberCount = Net ? Net->GetCachedClubMembers().Num() : 0;
	const FRanTyrannyStateInfo WarState = Net ? Net->GetTyrannyState() : CachedTyrannyState;
	const bool bPetOn = Net ? Net->IsPetActive() : bServerPetActive;

	const FString AuditReport = FString::Printf(
		TEXT("[Step8Audit] ClubTex(Ver=%d Srv=%d AtlasEntries=%d Dds=%d CachedBrushes=%d) | VehicleAnims(%s) | LockerItems=%d | Party=%d | ClubMembers=%d | Tyranny(State=%d Reg=%d T=[%d,%d,%d]) | PetActive=%d"),
		EmblemMgr.GetAtlasVersion(),
		EmblemMgr.GetAtlasServerCount(),
		EmblemMgr.GetAtlasEntryCount(),
		EmblemMgr.GetLoadedDdsCount(),
		EmblemMgr.GetCachedBrushCount(),
		*VehicleAudit,
		StorageCount,
		PartyCount,
		ClubMemberCount,
		WarState.State,
		WarState.bRegistered ? 1 : 0,
		TowerSchools[0], TowerSchools[1], TowerSchools[2],
		bPetOn ? 1 : 0);

	UE_LOG(LogTemp, Log, TEXT("%s"), *AuditReport);
	if (PC && (PC->IsStyle3AuditEnabled() || PC->IsDevToolsEnabled()))
	{
		PC->AppendChatLine(AuditReport);
	}

	const FString OutPath = FPaths::ProjectSavedDir() / TEXT("Logs/RanStep8Audit.txt");
	FFileHelper::SaveStringToFile(AuditReport + LINE_TERMINATOR, *OutPath);
}
