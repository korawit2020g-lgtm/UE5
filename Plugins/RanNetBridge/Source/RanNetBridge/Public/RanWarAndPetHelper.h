// RanWarAndPetHelper.h — Step 8 (v3.8.0): Auto-Loot Companion Pet, Tyranny/Club War Scoreboard & Tower HUD, -RanTestStep8 Hook

#pragma once

#include "CoreMinimal.h"
#include "RanNetBridgeSubsystem.h"

class ARanPlayerController;
class SWidget;
class SVerticalBox;
class STextBlock;
class SBorder;
struct FSlateFontInfo;

/**
 * Helper owned by ARanPlayerController (friend access) implementing:
 *  1) Companion Pet [J] toggle, server card state sync (4033..4036), and 0.35s auto-loot tick (4054 + bPet=true pickup).
 *  2) Tyranny War & Club War interactive Scoreboard + 3-Tower capture HUD (SG / MP / PHX),
 *     Register/LateJoin/Rejoin/MapExit/Revive, and Tyranny/ClubWar player & club rankings.
 *  3) -RanTestStep8 CLI verification hook auditing Vehicle Anims, Club_Tex.dec atlas count, and live economy/war state.
 */
class RANNETBRIDGE_API FRanWarAndPetHelper
{
public:
	TSharedRef<SWidget> BuildWarScoreboardWindow(
		ARanPlayerController* PC,
		const FSlateFontInfo& TitleFont,
		const FSlateFontInfo& BodyFont,
		const FSlateFontInfo& SmallFont);

	TSharedRef<SWidget> BuildPetStatusWidget(
		ARanPlayerController* PC,
		const FSlateFontInfo& BodyFont,
		const FSlateFontInfo& SmallFont);

	void RefreshVisibility(ARanPlayerController* PC);
	void RefreshWarScoreboardUI(ARanPlayerController* PC);
	void RefreshTyrannyBannerUI(ARanPlayerController* PC);
	void RefreshPetStatusUI(ARanPlayerController* PC);

	void ToggleWarScoreboard(ARanPlayerController* PC);
	bool IsWarScoreboardOpen() const { return bWarScoreboardOpen; }
	void SetWarScoreboardOpen(ARanPlayerController* PC, bool bOpen);
	void SetActiveWarTab(ARanPlayerController* PC, int32 TabIdx);

	void TogglePet(ARanPlayerController* PC);
	void TogglePetAutoLoot(ARanPlayerController* PC);

	void Tick(ARanPlayerController* PC, float DeltaSeconds);

	// Network delegate handlers forwarded from ARanPlayerController
	void HandlePetStateChanged(ARanPlayerController* PC, bool bActive, int32 PetGUID, int32 PetID, int32 PetType, int32 FeedbackCode);
	void HandlePetRightOfItem(ARanPlayerController* PC, int32 FeedbackCode, bool bIsSkillB);
	void HandleTyrannyStateChanged(ARanPlayerController* PC, const FRanTyrannyStateInfo& StateInfo);
	void HandleTyrannyRegisterFeedback(ARanPlayerController* PC, int32 MsgType, int32 FeedbackCode);
	void HandleTyrannyTowerUpdated(ARanPlayerController* PC, int32 TowerIndex, int32 OwnerSchool, int32 OwnerClubID);
	void HandleTyrannyRankingUpdated(ARanPlayerController* PC);
	void HandleClubWarRankingUpdated(ARanPlayerController* PC);

	// Step 8 CLI Verification Hook (-RanTestStep8)
	void RunStep8Audit(ARanPlayerController* PC);

private:
	void TickPetAutoLoot(ARanPlayerController* PC, float DeltaSeconds);
	void TickStep8TestHook(ARanPlayerController* PC, float DeltaSeconds);
	FString ResolvePetStemForServer(URanNetBridgeSubsystem* Net, int32 PetID, int32 PetType, FString& OutSkeletonStem) const;

	// Pet state
	bool bPetHudVisible = false;
	bool bPetAutoLootEnabled = true;
	bool bServerPetActive = false;
	bool bPetRightOfItemA = true;
	bool bPetRightOfItemB = false;
	float PetAutoLootTimer = 0.0f;
	float PetLootWalkTimer = 0.0f;
	double LastPetReturnMoveSec = 0.0;
	FString ActivePetStem;
	FString ActivePetSkeletonStem;
	TMap<int32, double> RecentlyLootedDropTimeSec;

	// Tyranny & Club War UI & local state
	bool bWarScoreboardOpen = false;
	int32 ActiveWarTab = 0; // 0=Tyranny Player, 1=Tyranny Club, 2=ClubWar Player, 3=ClubWar Club
	int32 TowerSchools[3] = { -1, -1, -1 };
	int32 TowerClubs[3] = { 0, 0, 0 };
	FRanTyrannyStateInfo CachedTyrannyState;

	// Step 8 test hook state
	bool bStep8HookEvaluated = false;
	bool bStep8AuditWritten = false;
	float Step8WaitTimer = 0.0f;

	// Slate widgets
	TSharedPtr<SWidget> WarScoreboardBox;
	TSharedPtr<STextBlock> WarHeaderSummaryText;
	TSharedPtr<SBorder> WarTowerPills[3];
	TSharedPtr<STextBlock> WarTowerTexts[3];
	TSharedPtr<SBorder> HudTowerPills[3];
	TSharedPtr<STextBlock> HudTowerTexts[3];
	TSharedPtr<SBorder> WarTabBorders[4];
	TSharedPtr<SVerticalBox> WarRankListBox;

	TSharedPtr<SWidget> PetStatusBox;
	TSharedPtr<STextBlock> PetStatusHeaderText;
	TSharedPtr<STextBlock> PetStatusDetailText;
};
