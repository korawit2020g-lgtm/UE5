#include "RanGameMode.h"
#include "RanCharacterAppearance.h"
#include "RanClubEmblemManager.h"
#include "RanFoliageScatterManager.h"
#include "RanGraphicsOptimizer.h"
#include "RanLevelEffectManager.h"
#include "RanMapPropManager.h"
#include "RanMapVisualsHelper.h"
#include "RanNpcAnimHelper.h"
#include "RanParityWindows.h"
#include "RanPhaseGAudit.h"
#include "RanPhaseGWindows.h"
#include "RanPlayerCharacter.h"
#include "RanMinimapWidget.h"
#include "RanProceduralTextures.h"
#include "RanQuickbarSync.h"
#include "RanRemotePlayerManager.h"
#include "RanStyle3VisualsManager.h"
#include "RanVfxAudioManager.h"
#include "RanWarAndPetHelper.h"
#include "NiagaraComponent.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Engine/SkyLight.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/GameViewportClient.h"
#include "Engine/GameInstance.h"
#include "TimerManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/DecalComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "AudioDevice.h"
#include "Sound/SoundWave.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ChartCreation.h"
#include "ContentStreaming.h"
#include "UnrealClient.h"
#include "HAL/PlatformMemory.h"
#include "ImageUtils.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SButton.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"

ARanGameMode::ARanGameMode()
{
	DefaultPawnClass = ARanPlayerCharacter::StaticClass();
	PlayerControllerClass = ARanPlayerController::StaticClass();
}

void URanCombatShakeModifier::TriggerImpulse(float Intensity)
{
	RemainingTime = TotalDuration;
	Amplitude = FMath::Clamp(Intensity, 0.25f, 2.0f);
	Elapsed = 0.0f;
}

void URanCombatShakeModifier::ModifyCamera(
	float DeltaTime,
	FVector ViewLocation,
	FRotator ViewRotation,
	float FOV,
	FVector& NewViewLocation,
	FRotator& NewViewRotation,
	float& NewFOV)
{
	NewViewLocation = ViewLocation;
	NewViewRotation = ViewRotation;
	NewFOV = FOV;

	if (RemainingTime <= 0.0f)
	{
		return;
	}

	const float Decay = FMath::Clamp(RemainingTime / FMath::Max(TotalDuration, 0.01f), 0.0f, 1.0f);
	Elapsed += DeltaTime;

	const float OscPitch = FMath::Sin(Elapsed * 68.0f) * 0.72f * Decay * Amplitude;
	const float OscYaw = FMath::Cos(Elapsed * 53.0f) * 0.48f * Decay * Amplitude;
	const FVector LocOffset = (ViewRotation.Vector() * (-2.4f * Decay * Amplitude))
		+ FVector(0.0f, 0.0f, FMath::Sin(Elapsed * 76.0f) * 3.0f * Decay * Amplitude);

	NewViewLocation += LocOffset;
	NewViewRotation.Pitch += OscPitch;
	NewViewRotation.Yaw += OscYaw;
	NewFOV -= 0.50f * Decay * Amplitude;

	RemainingTime = FMath::Max(0.0f, RemainingTime - DeltaTime);
}

ARanPlayerController::ARanPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> SkelFinder(
		TEXT("/Engine/Tutorial/SubEditors/TutorialAssets/Character/TutorialTPP.TutorialTPP"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleFinder(
		TEXT("/Engine/Tutorial/SubEditors/TutorialAssets/Character/Tutorial_Idle.Tutorial_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkFinder(
		TEXT("/Engine/Tutorial/SubEditors/TutorialAssets/Character/Tutorial_Walk_Fwd.Tutorial_Walk_Fwd"));

	if (SkelFinder.Succeeded()) EntitySkeletalMesh = SkelFinder.Object;
	if (IdleFinder.Succeeded()) EntityIdleAnim = IdleFinder.Object;
	if (WalkFinder.Succeeded()) EntityWalkAnim = WalkFinder.Object;
}

// Rigged Crow / NPC helpers delegated to FRanNpcAnimHelper (Public/RanNpcAnimHelper.h)

FSlateFontInfo ARanPlayerController::GetThaiFont(int32 Size) const
{
	static const FString TahomaPath = TEXT("C:/Windows/Fonts/tahoma.ttf");
	if (FPaths::FileExists(TahomaPath))
	{
#pragma warning(push)
#pragma warning(disable: 4996)
		return FSlateFontInfo(TahomaPath, Size);
#pragma warning(pop)
	}
	return FCoreStyle::GetDefaultFontStyle("Regular", Size);
}

void ARanPlayerController::BeginPlay()
{
	Super::BeginPlay();

	bAutoTestMode = FParse::Param(FCommandLine::Get(), TEXT("RanAutoTest"));
	bool bIniNight = false;
	int32 IniLightingMood = -1;
	if (GConfig && !GGameUserSettingsIni.IsEmpty())
	{
		const TCHAR* IniSec = TEXT("/Script/RanNetBridge.RanLauncherSettings");
		GConfig->GetBool(IniSec, TEXT("bNightMode"), bIniNight, GGameUserSettingsIni);

		int32 ParsedMood = -1;
		if (GConfig->GetInt(IniSec, TEXT("LightingMood"), ParsedMood, GGameUserSettingsIni) && ParsedMood >= 0 && ParsedMood <= 2)
		{
			IniLightingMood = ParsedMood;
		}

		bool bIniMute = false;
		if (GConfig->GetBool(IniSec, TEXT("bMuteAudio"), bIniMute, GGameUserSettingsIni))
		{
			bAudioMuted = bIniMute;
		}
		bool bIniGrass = true;
		if (GConfig->GetBool(IniSec, TEXT("bGrassFoliageEnabled"), bIniGrass, GGameUserSettingsIni))
		{
			bGrassFoliageEnabled = bIniGrass;
		}
		bool bIniWetRoad = true;
		if (GConfig->GetBool(IniSec, TEXT("bWetRoadPbrEnabled"), bIniWetRoad, GGameUserSettingsIni))
		{
			bWetRoadPbrEnabled = bIniWetRoad;
		}
		bool bIniMagicCircle = true;
		if (GConfig->GetBool(IniSec, TEXT("bMagicCircleVfxEnabled"), bIniMagicCircle, GGameUserSettingsIni))
		{
			bMagicCircleVfxEnabled = bIniMagicCircle;
		}
		bool bIniVolSun = true;
		if (GConfig->GetBool(IniSec, TEXT("bVolumetricSunEnabled"), bIniVolSun, GGameUserSettingsIni))
		{
			bVolumetricSunEnabled = bIniVolSun;
		}
		bool bIniRain = false;
		if (GConfig->GetBool(IniSec, TEXT("bWeatherRainEnabled"), bIniRain, GGameUserSettingsIni))
		{
			bWeatherRainEnabled = bIniRain;
		}
		bool bIniCharRim = true;
		if (GConfig->GetBool(IniSec, TEXT("bCharRimAndDofEnabled"), bIniCharRim, GGameUserSettingsIni))
		{
			bCharRimAndDofEnabled = bIniCharRim;
		}
		bool bIniCombatShake = true;
		if (GConfig->GetBool(IniSec, TEXT("bCombatShakeEnabled"), bIniCombatShake, GGameUserSettingsIni))
		{
			bCombatShakeEnabled = bIniCombatShake;
		}
		int32 IniUiTheme = 0;
		if (GConfig->GetInt(IniSec, TEXT("UiThemeMode"), IniUiTheme, GGameUserSettingsIni))
		{
			UiThemeMode = FMath::Clamp(IniUiTheme, 0, 1);
		}
		bool bIniCloudShadows = true;
		if (GConfig->GetBool(IniSec, TEXT("bCloudShadowsEnabled"), bIniCloudShadows, GGameUserSettingsIni))
		{
			bCloudShadowsEnabled = bIniCloudShadows;
		}
		bool bIniSkillQuickCast = false;
		if (GConfig->GetBool(IniSec, TEXT("bSkillQuickCast"), bIniSkillQuickCast, GGameUserSettingsIni))
		{
			bSkillQuickCast = bIniSkillQuickCast;
		}
	}

	// Exact startup precedence: -RanTestLightingMood= > -RanNight/-RanNightMode > INI LightingMood > INI bNightMode
	int32 CliMood = -1;
	if (FParse::Value(FCommandLine::Get(), TEXT("RanTestLightingMood="), CliMood) && CliMood >= 0 && CliMood <= 2)
	{
		LightingMood = CliMood;
	}
	else if (FParse::Param(FCommandLine::Get(), TEXT("RanNight")) || FParse::Param(FCommandLine::Get(), TEXT("RanNightMode")))
	{
		LightingMood = 2;
	}
	else if (IniLightingMood >= 0 && IniLightingMood <= 2)
	{
		LightingMood = IniLightingMood;
	}
	else
	{
		LightingMood = bIniNight ? 2 : 0;
	}
	bNightMode = (LightingMood == 2);

	if (FParse::Param(FCommandLine::Get(), TEXT("RanMuteAudio")))
	{
		bAudioMuted = true;
	}
	{
		int32 CliFlag = 1;
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestGrass="), CliFlag))
		{
			bGrassFoliageEnabled = (CliFlag != 0);
		}
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestWetRoad="), CliFlag))
		{
			bWetRoadPbrEnabled = (CliFlag != 0);
		}
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestMagicCircle="), CliFlag))
		{
			bMagicCircleVfxEnabled = (CliFlag != 0);
		}
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestVolSun="), CliFlag))
		{
			bVolumetricSunEnabled = (CliFlag != 0);
		}
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestWeather="), CliFlag) || FParse::Value(FCommandLine::Get(), TEXT("RanWeatherRain="), CliFlag))
		{
			bWeatherRainEnabled = (CliFlag != 0);
		}
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestCloudShadows="), CliFlag) || FParse::Value(FCommandLine::Get(), TEXT("RanCloudShadows="), CliFlag))
		{
			bCloudShadowsEnabled = (CliFlag != 0);
		}
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestCharRim="), CliFlag) || FParse::Value(FCommandLine::Get(), TEXT("RanCharRim="), CliFlag))
		{
			bCharRimAndDofEnabled = (CliFlag != 0);
		}
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestCombatShake="), CliFlag) || FParse::Value(FCommandLine::Get(), TEXT("RanCombatShake="), CliFlag))
		{
			bCombatShakeEnabled = (CliFlag != 0);
		}
		int32 CliUiTheme = -1;
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestUiTheme="), CliUiTheme) && CliUiTheme >= 0 && CliUiTheme <= 1)
		{
			UiThemeMode = CliUiTheme;
		}
		else if (FParse::Value(FCommandLine::Get(), TEXT("RanUiTheme="), CliUiTheme) && CliUiTheme >= 0 && CliUiTheme <= 1)
		{
			UiThemeMode = CliUiTheme;
		}
	}
	FRanVfxAudioManager::LoadAudioSettings();
	if (FParse::Param(FCommandLine::Get(), TEXT("RanMuteAudio")))
	{
		FRanVfxAudioManager::SetAudioMuted(this, true);
	}
	bAudioMuted = FRanVfxAudioManager::IsAudioMuted();
	FRanKeySettings::Load();
	FRanChatMacroSettings::Load();
	if (FAudioDeviceHandle MainAudio = FAudioDevice::GetMainAudioDevice())
	{
		MainAudio->SetTransientPrimaryVolume(bAudioMuted ? 0.0f : 1.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("[RanNetBridge] LauncherSettings: LightingMood=%d bNightMode=%d bAudioMuted=%d Grass=%d WetRoad=%d MagicCircle=%d VolSun=%d Rain=%d CharRim=%d Shake=%d UiTheme=%d Clouds=%d"),
		LightingMood, bNightMode ? 1 : 0, bAudioMuted ? 1 : 0,
		bGrassFoliageEnabled ? 1 : 0, bWetRoadPbrEnabled ? 1 : 0,
		bMagicCircleVfxEnabled ? 1 : 0, bVolumetricSunEnabled ? 1 : 0,
		bWeatherRainEnabled ? 1 : 0, bCharRimAndDofEnabled ? 1 : 0,
		bCombatShakeEnabled ? 1 : 0, UiThemeMode, bCloudShadowsEnabled ? 1 : 0);
	bGraphicsTestEnabled = FParse::Param(FCommandLine::Get(), TEXT("RanTestGraphics"));
	int32 ParsedPreset = -1;
	const bool bHasCliPreset = FParse::Value(FCommandLine::Get(), TEXT("RanTestGraphicsPreset="), ParsedPreset) && ParsedPreset >= 0 && ParsedPreset <= 3;
	if (bGraphicsTestEnabled && bHasCliPreset)
	{
		bGraphicsTestHasPreset = true;
		GraphicsTestForcedPreset = ParsedPreset;
	}
	ActiveGraphicsQuality = bHasCliPreset
		? ParsedPreset
		: FRanGraphicsOptimizer::ResolveSavedGraphicsPreset(UGameUserSettings::GetGameUserSettings());

	FString CliRanUser;
	if (FParse::Value(FCommandLine::Get(), TEXT("RanUser="), CliRanUser) && !CliRanUser.TrimStartAndEnd().IsEmpty())
	{
		PendingUserId = CliRanUser.TrimStartAndEnd();
		UE_LOG(LogTemp, Display, TEXT("[RanNetBridge] CLI Override: RanUser=%s"), *PendingUserId);
	}
	FString CliRanPass;
	if (FParse::Value(FCommandLine::Get(), TEXT("RanPass="), CliRanPass) && !CliRanPass.IsEmpty())
	{
		PendingPassword = CliRanPass;
		UE_LOG(LogTemp, Display, TEXT("[RanNetBridge] CLI Override: RanPass=(set)"));
	}

	RemotePlayerManager = MakeShared<FRanRemotePlayerManager>();
	NpcAnimHelper = MakeShared<FRanNpcAnimHelper>();
	WarAndPetHelper = MakeShared<FRanWarAndPetHelper>();
	FRanClubEmblemManager::Get().EnsureInitialized();

	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);

	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->OnStatusChanged.AddDynamic(this, &ARanPlayerController::HandleStatusChanged);
			Net->OnServerListReceived.AddDynamic(this, &ARanPlayerController::HandleServerListReceived);
			Net->OnLoginResult.AddDynamic(this, &ARanPlayerController::HandleLoginResult);
			Net->OnCharacterIdsReceived.AddDynamic(this, &ARanPlayerController::HandleCharacterIdsReceived);
			Net->OnJoinedWorld.AddDynamic(this, &ARanPlayerController::HandleJoinedWorld);
			Net->OnCrowSpawned.AddDynamic(this, &ARanPlayerController::HandleCrowSpawned);
			Net->OnCrowMoved.AddDynamic(this, &ARanPlayerController::HandleCrowMoved);
			Net->OnRemotePlayerSpawned.AddDynamic(this, &ARanPlayerController::HandleRemotePlayerSpawned);
			Net->OnPlayerMoved.AddDynamic(this, &ARanPlayerController::HandlePlayerMoved);
			Net->OnChatReceived.AddDynamic(this, &ARanPlayerController::HandleChatReceived);
			Net->OnDamageFlagReceived.AddDynamic(this, &ARanPlayerController::HandleDamageFlagReceived);
			Net->OnItemPickedUp.AddDynamic(this, &ARanPlayerController::HandleItemPickedUp);
			Net->OnVitalsUpdated.AddDynamic(this, &ARanPlayerController::HandleVitalsUpdated);
			Net->OnExpUpdated.AddDynamic(this, &ARanPlayerController::HandleExpUpdated);
			Net->OnMoneyUpdated.AddDynamic(this, &ARanPlayerController::HandleMoneyUpdated);
			Net->OnRemotePlayerHPUpdated.AddDynamic(this, &ARanPlayerController::HandleRemotePlayerHPUpdated);
			Net->OnCrowDamaged.AddDynamic(this, &ARanPlayerController::HandleCrowDamaged);
			Net->OnAttackAvoided.AddDynamic(this, &ARanPlayerController::HandleAttackAvoided);
			Net->OnDropItemSpawned.AddDynamic(this, &ARanPlayerController::HandleDropItemSpawned);
			Net->OnDropMoneySpawned.AddDynamic(this, &ARanPlayerController::HandleDropMoneySpawned);
			Net->OnEntityRemoved.AddDynamic(this, &ARanPlayerController::HandleEntityRemoved);
			Net->OnSkillsReceived.AddDynamic(this, &ARanPlayerController::HandleSkillsReceived);
			Net->OnInvenItemReceived.AddDynamic(this, &ARanPlayerController::HandleInvenItemReceived);
			Net->OnDrugCountUpdated.AddDynamic(this, &ARanPlayerController::HandleDrugCountUpdated);
			Net->OnSkillBroadcast.AddDynamic(this, &ARanPlayerController::HandleSkillBroadcast);
			Net->OnSkillFeedback.AddDynamic(this, &ARanPlayerController::HandleSkillFeedback);
			Net->OnMapChanged.AddDynamic(this, &ARanPlayerController::HandleMapChanged);
			Net->OnCharProfileReceived.AddDynamic(this, &ARanPlayerController::HandleCharProfileReceived);
			Net->OnPutOnItemReceived.AddDynamic(this, &ARanPlayerController::HandlePutOnItemReceived);
			Net->OnStatUpFeedback.AddDynamic(this, &ARanPlayerController::HandleStatUpFeedback);
			Net->OnSkillUpFeedback.AddDynamic(this, &ARanPlayerController::HandleSkillUpFeedback);
			Net->OnPartyInviteReceived.AddDynamic(this, &ARanPlayerController::HandlePartyInviteReceived);
			Net->OnPartyFeedback.AddDynamic(this, &ARanPlayerController::HandlePartyFeedback);
			Net->OnTradeInviteReceived.AddDynamic(this, &ARanPlayerController::HandleTradeInviteReceived);
			Net->OnClubFeedback.AddDynamic(this, &ARanPlayerController::HandleClubFeedback);
			Net->OnCharActionFeedback.AddDynamic(this, &ARanPlayerController::HandleCharActionFeedback);
			Net->OnCrowAttacked.AddDynamic(this, &ARanPlayerController::HandleCrowAttacked);
			Net->OnLobbyCharInfoReceived.AddDynamic(this, &ARanPlayerController::HandleLobbyCharInfoReceived);
			Net->OnPartyMemberUpdated.AddDynamic(this, &ARanPlayerController::HandlePartyMemberUpdated);
			Net->OnPartyMemberRemoved.AddDynamic(this, &ARanPlayerController::HandlePartyMemberRemoved);
			Net->OnPartyDissolved.AddDynamic(this, &ARanPlayerController::HandlePartyDissolved);
			Net->OnStorageItemReceived.AddDynamic(this, &ARanPlayerController::HandleStorageItemReceived);
			Net->OnStorageMoneyUpdated.AddDynamic(this, &ARanPlayerController::HandleStorageMoneyUpdated);
			Net->OnPMarketStateChanged.AddDynamic(this, &ARanPlayerController::HandlePMarketStateChanged);
			Net->OnPMarketItemReceived.AddDynamic(this, &ARanPlayerController::HandlePMarketItemReceived);
			Net->OnTradeStateUpdated.AddDynamic(this, &ARanPlayerController::HandleTradeStateUpdated);
			Net->OnClubInfoReceived.AddDynamic(this, &ARanPlayerController::HandleClubInfoReceived);
			Net->OnRemotePlayerPutOnUpdated.AddDynamic(this, &ARanPlayerController::HandleRemotePutOnUpdated);
			Net->OnRemotePlayerPutOnReleased.AddDynamic(this, &ARanPlayerController::HandleRemotePutOnReleased);
			Net->OnRemotePlayerPutOnChanged.AddDynamic(this, &ARanPlayerController::HandleRemotePutOnChanged);
			Net->OnRemotePlayerAttacked.AddDynamic(this, &ARanPlayerController::HandleRemotePlayerAttacked);
			Net->OnRemoteVehicleChanged.AddDynamic(this, &ARanPlayerController::HandleRemoteVehicleChanged);
			Net->OnQuickbarSynced.AddDynamic(this, &ARanPlayerController::HandleQuickbarSynced);
			Net->OnQuickbarReset.AddDynamic(this, &ARanPlayerController::HandleQuickbarReset);
			Net->OnSkillQuickUpdated.AddDynamic(this, &ARanPlayerController::HandleSkillQuickUpdated);
			Net->OnActionQuickUpdated.AddDynamic(this, &ARanPlayerController::HandleActionQuickUpdated);
			Net->OnInvenItemRemoved.AddDynamic(this, &ARanPlayerController::HandleInvenItemRemoved);
			Net->OnHoldItemChanged.AddDynamic(this, &ARanPlayerController::HandleHoldItemChanged);
			Net->OnQuickbarNotice.AddDynamic(this, &ARanPlayerController::HandleQuickbarNotice);
			Net->OnPutOnItemInfoUpdated.AddDynamic(this, &ARanPlayerController::HandlePutOnItemInfoUpdated);
			Net->OnPutOnItemReleased.AddDynamic(this, &ARanPlayerController::HandlePutOnItemReleased);
			Net->OnGrindingResult.AddDynamic(this, &ARanPlayerController::HandleGrindingResult);
			Net->OnNpcSellResult.AddDynamic(this, &ARanPlayerController::HandleNpcSellResult);
			Net->OnNpcShopPurchaseResult.AddDynamic(this, &ARanPlayerController::HandleNpcShopPurchaseResult);
			Net->OnNpcExchangeResult.AddDynamic(this, &ARanPlayerController::HandleNpcExchangeResult);
			Net->OnLearnSkillFeedback.AddDynamic(this, &ARanPlayerController::HandleLearnSkillFeedback);
			Net->OnQuestProgressUpdated.AddDynamic(this, &ARanPlayerController::HandleQuestProgressUpdated);
			Net->OnQuestListUpdated.AddDynamic(this, &ARanPlayerController::HandleQuestListUpdated);
			Net->OnQuestCompleteFeedback.AddDynamic(this, &ARanPlayerController::HandleQuestCompleteFeedback);
			Net->OnQuestActionFeedback.AddDynamic(this, &ARanPlayerController::HandleQuestActionFeedback);
			Net->OnFriendListUpdated.AddDynamic(this, &ARanPlayerController::HandleFriendListUpdated);
			Net->OnChargedItemListUpdated.AddDynamic(this, &ARanPlayerController::HandleChargedItemListUpdated);
			Net->OnChargedItemGetFeedback.AddDynamic(this, &ARanPlayerController::HandleChargedItemGetFeedback);
			Net->OnStorageListUpdated.AddDynamic(this, &ARanPlayerController::HandleStorageListUpdated);
			Net->OnStorageItemRemoved.AddDynamic(this, &ARanPlayerController::HandleStorageItemRemoved);
			Net->OnStorageOpenFeedback.AddDynamic(this, &ARanPlayerController::HandleStorageOpenFeedback);
			Net->OnTradeAnswerFeedback.AddDynamic(this, &ARanPlayerController::HandleTradeAnswerFeedback);
			Net->OnTradeItemRemoved.AddDynamic(this, &ARanPlayerController::HandleTradeItemRemoved);
			Net->OnPMarketFeedback.AddDynamic(this, &ARanPlayerController::HandlePMarketFeedback);
			Net->OnPMarketItemUpdated.AddDynamic(this, &ARanPlayerController::HandlePMarketItemUpdated);
			Net->OnPartyOptionsUpdated.AddDynamic(this, &ARanPlayerController::HandlePartyOptionsUpdated);
			Net->OnPartyMasterChanged.AddDynamic(this, &ARanPlayerController::HandlePartyMasterChanged);
			Net->OnClubInviteReceived.AddDynamic(this, &ARanPlayerController::HandleClubInviteReceived);
			Net->OnClubMembersUpdated.AddDynamic(this, &ARanPlayerController::HandleClubMembersUpdated);
			Net->OnClubNoticeUpdated.AddDynamic(this, &ARanPlayerController::HandleClubNoticeUpdated);
			Net->OnClubMarkReceived.AddDynamic(this, &ARanPlayerController::HandleClubMarkReceived);
			Net->OnRemoteClubUpdated.AddDynamic(this, &ARanPlayerController::HandleRemoteClubUpdated);
			Net->OnPhaseGStateUpdated.AddDynamic(this, &ARanPlayerController::HandlePhaseGStateUpdated);
			Net->OnPKComboNotice.AddDynamic(this, &ARanPlayerController::HandlePKComboNotice);
			Net->OnEnchantNotice.AddDynamic(this, &ARanPlayerController::HandleEnchantNotice);
			Net->OnComboWhoreNotice.AddDynamic(this, &ARanPlayerController::HandleComboWhoreNotice);
			Net->OnTransformSkinChanged.AddDynamic(this, &ARanPlayerController::HandleTransformSkinChanged);
			Net->OnPhaseGFeedbackNotice.AddDynamic(this, &ARanPlayerController::HandlePhaseGFeedbackNotice);
			Net->OnLocalVehicleChanged.AddDynamic(this, &ARanPlayerController::HandleLocalVehicleChanged);
			Net->OnPetStateChanged.AddDynamic(this, &ARanPlayerController::HandlePetStateChanged);
			Net->OnPetRightOfItem.AddDynamic(this, &ARanPlayerController::HandlePetRightOfItem);
			Net->OnTyrannyStateChanged.AddDynamic(this, &ARanPlayerController::HandleTyrannyStateChanged);
			Net->OnTyrannyRegisterFeedback.AddDynamic(this, &ARanPlayerController::HandleTyrannyRegisterFeedback);
			Net->OnTyrannyTowerUpdated.AddDynamic(this, &ARanPlayerController::HandleTyrannyTowerUpdated);
			Net->OnTyrannyRankingUpdated.AddDynamic(this, &ARanPlayerController::HandleTyrannyRankingUpdated);
			Net->OnClubWarRankingUpdated.AddDynamic(this, &ARanPlayerController::HandleClubWarRankingUpdated);
			Net->OnConfrontInviteReceived.AddDynamic(this, &ARanPlayerController::HandleConfrontInviteReceived);
			Net->OnConfrontStateChanged.AddDynamic(this, &ARanPlayerController::HandleConfrontStateChanged);
			Net->OnBusFeedback.AddDynamic(this, &ARanPlayerController::HandleBusFeedback);
			Net->OnTaxiFeedback.AddDynamic(this, &ARanPlayerController::HandleTaxiFeedback);
			Net->OnInspectCharInfoReceived.AddDynamic(this, &ARanPlayerController::HandleInspectCharInfoReceived);
			Net->OnFriendAddLure.AddDynamic(this, &ARanPlayerController::HandleFriendAddLure);
			Net->OnFriendAddResult.AddDynamic(this, &ARanPlayerController::HandleFriendAddResult);
			Net->OnHoldItemUpdated.AddDynamic(this, &ARanPlayerController::HandleHoldItemUpdated);
			Net->OnBoxOpenResult.AddDynamic(this, &ARanPlayerController::HandleBoxOpenResult);
			Net->OnDisguiseResult.AddDynamic(this, &ARanPlayerController::HandleDisguiseResult);
			Net->OnResetSkillStatsResult.AddDynamic(this, &ARanPlayerController::HandleResetSkillStatsResult);
			Net->OnPetGiveFoodResult.AddDynamic(this, &ARanPlayerController::HandlePetGiveFoodResult);
			Net->OnVehicleGiveBatteryResult.AddDynamic(this, &ARanPlayerController::HandleVehicleGiveBatteryResult);
			Net->OnArmSubChanged.AddDynamic(this, &ARanPlayerController::HandleArmSubChanged);
			Net->OnSocialFeedback.AddDynamic(this, &ARanPlayerController::HandleSocialFeedback);
			Net->OnClubAuthorityAsk.AddDynamic(this, &ARanPlayerController::HandleClubAuthorityAsk);
			Net->OnClubAuthorityChanged.AddDynamic(this, &ARanPlayerController::HandleClubAuthorityChanged);
			Net->OnClubMemberNickUpdated.AddDynamic(this, &ARanPlayerController::HandleClubMemberNickUpdated);
			Net->OnClubAllianceAsk.AddDynamic(this, &ARanPlayerController::HandleClubAllianceAsk);
			Net->OnClubAlliancesUpdated.AddDynamic(this, &ARanPlayerController::HandleClubAlliancesUpdated);
			Net->OnTradeItemRegist.AddDynamic(this, &ARanPlayerController::HandleTradeItemRegist);
			Net->OnClubStorageMoneyUpdated.AddDynamic(this, &ARanPlayerController::HandleClubStorageMoneyUpdated);
			Net->OnClubStorageListUpdated.AddDynamic(this, &ARanPlayerController::HandleClubStorageListUpdated);
			Net->OnClubStorageItemReceived.AddDynamic(this, &ARanPlayerController::HandleClubStorageItemReceived);
			Net->OnClubStorageItemRemoved.AddDynamic(this, &ARanPlayerController::HandleClubStorageItemRemoved);
			Net->OnClubStorageReset.AddDynamic(this, &ARanPlayerController::HandleClubStorageReset);
			Net->OnClubSubMasterFeedback.AddDynamic(this, &ARanPlayerController::HandleClubSubMasterFeedback);
			Net->OnClubSubMasterUpdated.AddDynamic(this, &ARanPlayerController::HandleClubSubMasterUpdated);

			if (bAutoTestMode)
			{
				Net->ConnectLoginServer(TEXT("140.99.98.179"), 7001, Net->GetSyncedPatchVer(), Net->GetSyncedGameVer());
			}
		}
	}

	SkillHotbar.SetNum(10);
	PotionHotbar.SetNum(6);
	SkillQuickSlots.Init(FRanQuickbarSkillSlot(), 40);
	ActionQuickSlots.Init(FRanQuickbarActionSlot(), 6);
	bQuickbarSyncedFromServer = false;

	// Generate crisp 256x256 procedural PBR textures for clear visual distinction
	RemotePlayerTex = RanProceduralTextures::CreateCharacterArmorTexture(
		FLinearColor(0.08f, 0.72f, 0.88f), FLinearColor(0.04f, 0.25f, 0.38f), FLinearColor(0.90f, 0.96f, 1.0f));
	FriendlyNpcTex = RanProceduralTextures::CreateCharacterArmorTexture(
		FLinearColor(0.88f, 0.72f, 0.18f), FLinearColor(0.95f, 0.92f, 0.80f), FLinearColor(0.18f, 0.82f, 0.42f));
	MonsterTex = RanProceduralTextures::CreateCharacterArmorTexture(
		FLinearColor(0.75f, 0.16f, 0.12f), FLinearColor(0.16f, 0.10f, 0.10f), FLinearColor(1.0f, 0.52f, 0.12f));
	BossMonsterTex = RanProceduralTextures::CreateCharacterArmorTexture(
		FLinearColor(0.28f, 0.06f, 0.36f), FLinearColor(0.08f, 0.04f, 0.12f), FLinearColor(1.0f, 0.15f, 0.20f));
	WarpPortalTex = RanProceduralTextures::CreateWarpPortalTexture();
	LootGoldTex = RanProceduralTextures::CreateLootTexture(true);
	LootItemTex = RanProceduralTextures::CreateLootTexture(false);

	SetupNextGenEnvironment();
	FRanGraphicsOptimizer::ApplyQualityPreset(GetWorld(), ActiveGraphicsQuality, true, false);
	FRanVfxAudioManager::PreloadAllAssets(this);
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->PreloadAllRankTextures();
		}
	}
	PlayMapBgm(-1, 0); // Play authentic RAN Online intro.ogg at Login / Character Select!

	// Place pawn on the live 3D UE5 Lumen Hero Plaza (Market Center if L_RanMarket, else Sacred Gate Plaza)!
	const bool bIsMarketLevel = GetWorld() && GetWorld()->GetMapName().Contains(TEXT("L_RanMarket"));
	if (bIsMarketLevel)
	{
		bShowingMarketGeometry = true;
		ActiveStreamedMapId = 22;
		ActiveStreamedMapKey = TEXT("mrm_tradezone_new");
		CurrentMapMain = 22;
		CurrentMapSub = 0;
	}
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		if (bIsMarketLevel)
		{
			const bool bFlipMarketY = FRanMapVisualsHelper::ShouldFlipActiveMapY(this);
			RanChar->TeleportToRanPos(FVector(0.0f, 10.0f, bFlipMarketY ? -150.0f : 150.0f));
			RanChar->SetLobbyCameraMode(true, 164.0f);
		}
		else
		{
			RanChar->TeleportToRanPos(FVector(-25.0f, -150.0f, 1130.0f));
			RanChar->SetLobbyCameraMode(true, 164.0f);
		}
	}

	BuildSlateUI();
	RefreshUIState();
	RefreshVitalsHUD();
	RefreshTargetHUD();
	RefreshHotbarUI();
	if (IsDevToolsEnabled())
	{
		ShowSoftBanner(2, TEXT("ยินดีต้อนรับสู่ UEZEST"), TEXT("RAN Online Next-Gen Unreal Engine 5.8 Client"), 4.0f);
	}

	// Optional CLI switch -RanTestMarket: jump straight into Market Place (22,0) with +9 weapon aura for verification
	if (FParse::Param(FCommandLine::Get(), TEXT("RanTestMarket")))
	{
		OnOfflineExploreClicked();
		CurrentMapMain = 22; CurrentMapSub = 0;
		SwitchMapVisualGeometryByStem(TEXT("mrm_tradezone_new"), 22, 0);
		CurrentMapMain = 22; CurrentMapSub = 0;
		TeleportPlayerToSafeGroundOnCurrentMap(22, TEXT("mrm_tradezone_new"));
		SpawnWarpGatesForCurrentMap();
		if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
		{
			RanChar->SetWeaponType(1);
			RanChar->SetWeaponUpgradeAura(9);
		}
		PlayMapBgm(22, 0);
		RefreshUIState();
		FRanMapVisualsHelper::ClearNightLamps(this);
		ApplyLightingMood(LightingMood);
	}
	else if (!bAutoTestMode)
	{
		FString CliMapStem;
		FParse::Value(FCommandLine::Get(), TEXT("RanTestMapStem="), CliMapStem);
		CliMapStem = CliMapStem.TrimStartAndEnd();
		FString CliBossMesh;
		FParse::Value(FCommandLine::Get(), TEXT("RanTestBossMesh="), CliBossMesh);
		CliBossMesh = CliBossMesh.TrimStartAndEnd();
		const bool bHasPanelsOrShop = FParse::Param(FCommandLine::Get(), TEXT("RanTestPanels")) || FParse::Param(FCommandLine::Get(), TEXT("RanTestShopNpc"));
		const bool bHasM2WorldTest = FParse::Param(FCommandLine::Get(), TEXT("RanTestPhotoMode"))
			|| !CliBossMesh.IsEmpty()
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestCloseUp"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestArmor"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestWeapon"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestGrade"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestFace"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestHair"));
		int32 DummyThemeVal = -1;
		const bool bHasStyle3Test = FParse::Param(FCommandLine::Get(), TEXT("RanTestStyle3"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestStyle3Audit"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestNpcParity"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestVfx"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestLevelEffects"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestAnims"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestRanks"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestSfx"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestCpsCoverage"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestMapProps"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestFemale"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestPerfBench"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestShowSettings"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestPhaseE"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestPhaseF"))
			|| FParse::Param(FCommandLine::Get(), TEXT("RanTestPhaseG"))
			|| FParse::Value(FCommandLine::Get(), TEXT("RanTestUiTheme="), DummyThemeVal)
			|| bHasM2WorldTest
			|| !CliMapStem.IsEmpty();

		if (FParse::Param(FCommandLine::Get(), TEXT("RanTestCharSelect")))
		{
			// Offline 3D CharSelect Studio showcase when -RanTestCharSelect is invoked without -RanAutoTest
			LobbyCharCache.Empty();
			FRanLobbyCharInfo Demo1;
			Demo1.CharID = 1;
			Demo1.CharName = TEXT("SacredHero");
			Demo1.Level = 250;
			Demo1.School = 0;
			Demo1.ClassFlags = 0x0002; // Male Swordsman
			Demo1.FaceIdx = 0;
			Demo1.HairIdx = 1;
			Demo1.HPNow = 2500;
			Demo1.HPMax = 2500;
			LobbyCharCache.Add(1, Demo1);

			FRanLobbyCharInfo Demo2;
			Demo2.CharID = 2;
			Demo2.CharName = TEXT("PhoenixGirl");
			Demo2.Level = 180;
			Demo2.School = 2;
			Demo2.ClassFlags = 0x0800; // Female Gunner
			Demo2.FaceIdx = 0;
			Demo2.HairIdx = 1;
			Demo2.HPNow = 1950;
			Demo2.HPMax = 1950;
			LobbyCharCache.Add(2, Demo2);

			SelectedCharId = 1;
			HandleCharacterIdsReceived({ 1, 2 });
			if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				RanChar->SetWeaponType(1);
				RanChar->SetWeaponAniSubType(1);
				RanChar->SetWeaponVisible(true);
				RanChar->SetWeaponUpgradeAura(9);
			}
		}
		else if (bHasPanelsOrShop || bHasStyle3Test)
		{
			OnOfflineExploreClicked();
			if (!CliMapStem.IsEmpty())
			{
				int32 TargetMain = -1;
				int32 TargetSub = 0;
				if (UGameInstance* GI = GetGameInstance())
				{
					if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
					{
						for (const auto& Pair : Net->GetMapRegistry())
						{
							if (Pair.Value.WldStem.Equals(CliMapStem, ESearchCase::IgnoreCase))
							{
								TargetMain = Pair.Value.MainID;
								TargetSub = Pair.Value.SubID;
								break;
							}
						}
					}
				}
				const int32 EffMain = (TargetMain >= 0) ? TargetMain : 2;
				CurrentMapMain = EffMain;
				CurrentMapSub = TargetSub;
				SwitchMapVisualGeometryByStem(CliMapStem, TargetMain, TargetSub);
				TeleportPlayerToSafeGroundOnCurrentMap(EffMain, CliMapStem);
				SpawnWarpGatesForCurrentMap();
				PlayMapBgm(EffMain, TargetSub);
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("RanTestShowSettings")))
			{
				bSettingsOpen = true;
			}
			float ShowcaseCamYaw = 0.0f;
			float ShowcaseCamPitch = -26.0f;
			float ShowcaseCamDist = 380.0f;
			bool bUsedRoadGrassShowcase = false;

			// When -RanTestStyle3 is active on an outdoor map (and NOT NpcParity/CloseUp/Panels),
			// find a walkable open-sky road/asphalt spot adjacent to walkable grass/hills for Image #3 framing.
			const bool bWantRoadGrassShowcase = FParse::Param(FCommandLine::Get(), TEXT("RanTestStyle3"))
				&& !IsCurrentMapIndoor()
				&& !FParse::Param(FCommandLine::Get(), TEXT("RanTestNpcParity"))
				&& !FParse::Param(FCommandLine::Get(), TEXT("RanTestCloseUp"))
				&& !FParse::Param(FCommandLine::Get(), TEXT("RanTestPanels"));
			if (bWantRoadGrassShowcase)
			{
				if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					UWorld* World = GetWorld();
					const FBox MapBounds = FRanMapVisualsHelper::ComputeActiveMapBounds(this);
					if (World && MapBounds.IsValid)
					{
						auto IsIgnoredShowcaseActor = [&](const AActor* A) -> bool
						{
							if (!A || A == RanChar) return true;
							if (A->GetName().Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase)) return true;
							for (const FName& T : A->Tags)
							{
								const FString TS = T.ToString();
								if (TS.StartsWith(TEXT("PC_")) || TS.StartsWith(TEXT("CROW_")) || TS.StartsWith(TEXT("ITEM_"))
									|| TS.StartsWith(TEXT("MONEY_")) || TS.StartsWith(TEXT("GATE_"))
									|| TS == TEXT("RAN_NIGHT_LAMP") || TS == TEXT("RAN_NIGHT_POLE")
									|| TS == TEXT("RanStyle3FoliageActor") || TS == TEXT("RanStyle3MagicCircle"))
								{
									return true;
								}
							}
							return false;
						};

						auto GetMatLower = [](const FHitResult& H) -> FString
						{
							const UPrimitiveComponent* C = H.GetComponent();
							if (!C) return FString();
							int32 SecIdx = 0;
							UMaterialInterface* M = C->GetMaterialFromCollisionFaceIndex(H.FaceIndex, SecIdx);
							if (!M) M = C->GetMaterial(0);
							return M ? M->GetName().ToLower() : FString();
						};

						auto HasSkyOverhead = [&](double X, double Y, double FloorZ, bool bNegComp) -> bool
						{
							FCollisionQueryParams CParams(SCENE_QUERY_STAT(RanStyle3ShowcaseCeiling), true);
							CParams.AddIgnoredActor(RanChar);
							CParams.bReturnFaceIndex = true;
							auto CheckSeg = [&](const FVector& A, const FVector& B) -> bool
							{
								const ECollisionChannel Chs[2] = { ECC_WorldStatic, ECC_Visibility };
								for (ECollisionChannel Ch : Chs)
								{
									TArray<FHitResult> Hits;
									World->LineTraceMultiByChannel(Hits, A, B, Ch, CParams);
									for (const FHitResult& H : Hits)
									{
										if (!H.bBlockingHit || IsIgnoredShowcaseActor(H.GetActor())) continue;
										if (H.ImpactPoint.Z >= FloorZ + 120.0 && H.ImpactPoint.Z <= FloorZ + 1400.0)
										{
											const FString MatL = GetMatLower(H);
											if (MatL.Contains(TEXT("leaf")) || MatL.Contains(TEXT("foliage"))
												|| MatL.Contains(TEXT("branch")) || MatL.Contains(TEXT("tree")))
											{
												continue;
											}
											return true;
										}
									}
								}
								return false;
							};
							if (CheckSeg(FVector(X, Y, FloorZ + 120.0), FVector(X, Y, FloorZ + 2400.0))) return true;
							if (bNegComp && CheckSeg(FVector(X, Y, FloorZ + 2400.0), FVector(X, Y, FloorZ + 120.0))) return true;
							return false;
						};

						auto TraceTopOpenSurface = [&](double X, double Y, double TopZ, double BotZ,
							FVector& OutPos, FVector& OutNormal, FString& OutMat, bool& bOutNeg) -> bool
						{
							struct FCand { FVector Pos; FVector Norm; FString Mat; bool bExtra; bool bNeg; };
							TArray<FCand> Cands;
							FCollisionQueryParams Params(SCENE_QUERY_STAT(RanStyle3ShowcaseSurface), true);
							Params.AddIgnoredActor(RanChar);
							Params.bReturnFaceIndex = true;

							auto TraceDir = [&](bool bDown, ECollisionChannel Ch)
							{
								double CurZ = bDown ? TopZ : BotZ;
								const double EndZ = bDown ? BotZ : TopZ;
								for (int32 Step = 0; Step < 6; ++Step)
								{
									if (bDown ? (CurZ <= EndZ + 1.0) : (CurZ >= EndZ - 1.0)) break;
									TArray<FHitResult> Hits;
									World->LineTraceMultiByChannel(Hits, FVector(X, Y, CurZ), FVector(X, Y, EndZ), Ch, Params);
									if (Hits.Num() == 0) break;
									bool bHit = false;
									double NextZ = CurZ;
									for (const FHitResult& H : Hits)
									{
										if (!H.bBlockingHit) continue;
										bHit = true;
										NextZ = bDown ? FMath::Min(NextZ, H.ImpactPoint.Z) : FMath::Max(NextZ, H.ImpactPoint.Z);
										if (IsIgnoredShowcaseActor(H.GetActor())) continue;
										const UPrimitiveComponent* C = H.GetComponent();
										if (!C) continue;
										const bool bNeg = (C->GetComponentToWorld().GetDeterminant() < 0.0);
										const bool bOkWinding = bDown ? (!bNeg && H.ImpactNormal.Z > 0.35f) : (bNeg && H.ImpactNormal.Z < -0.35f);
										if (!bOkWinding) continue;
										const FVector EffN = (bNeg ? -FVector(H.ImpactNormal) : FVector(H.ImpactNormal)).GetSafeNormal();
										if (EffN.Z < 0.45f) continue;
										const bool bExtra = H.GetActor() && H.GetActor()->Tags.Contains(TEXT("RAN_EXTRA_MAP"));
										Cands.Add({ H.ImpactPoint, EffN, GetMatLower(H), bExtra, bNeg });
									}
									if (!bHit) break;
									CurZ = bDown ? FMath::Min(CurZ - 2.0, NextZ - 2.0) : FMath::Max(CurZ + 2.0, NextZ + 2.0);
								}
							};

							TraceDir(true, ECC_WorldStatic);
							TraceDir(false, ECC_WorldStatic);
							TraceDir(true, ECC_Visibility);
							TraceDir(false, ECC_Visibility);
							if (Cands.Num() == 0) return false;

							bool bAnyExtra = false;
							for (const FCand& C : Cands) { if (C.bExtra) { bAnyExtra = true; break; } }
							Cands.Sort([](const FCand& A, const FCand& B) { return A.Pos.Z > B.Pos.Z; });

							for (const FCand& C : Cands)
							{
								if (bAnyExtra && !C.bExtra) continue;
								if (!HasSkyOverhead(C.Pos.X, C.Pos.Y, C.Pos.Z, C.bNeg))
								{
									OutPos = C.Pos;
									OutNormal = C.Norm;
									OutMat = C.Mat;
									bOutNeg = C.bNeg;
									return true;
								}
							}
							return false;
						};

						auto IsRoadMat = [](const FString& M) -> bool
						{
							if (M.IsEmpty()) return false;
							if (M.Contains(TEXT("water")) || M.Contains(TEXT("wall")) || M.Contains(TEXT("roof"))) return false;
							return M.Contains(TEXT("road")) || M.Contains(TEXT("asph")) || M.Contains(TEXT("streetfloor"));
						};
						auto IsGrassMat = [](const FString& M) -> bool
						{
							if (M.IsEmpty()) return false;
							if (M.Contains(TEXT("road")) || M.Contains(TEXT("asph")) || M.Contains(TEXT("street"))
								|| M.Contains(TEXT("floor")) || M.Contains(TEXT("water")) || M.Contains(TEXT("wall"))
								|| M.Contains(TEXT("roof")) || M.Contains(TEXT("playground")) || M.Contains(TEXT("track"))
								|| M.Contains(TEXT("court")))
							{
								return false;
							}
							return M.Contains(TEXT("gazon")) || M.Contains(TEXT("grass")) || M.Contains(TEXT("gress"))
								|| M.Contains(TEXT("lawn")) || M.Contains(TEXT("turf")) || M.Contains(TEXT("moss"));
						};

						const FVector Anchor = RanChar->GetActorLocation();
						const double MinX = FMath::Max(MapBounds.Min.X + 250.0, Anchor.X - 12000.0);
						const double MaxX = FMath::Min(MapBounds.Max.X - 250.0, Anchor.X + 12000.0);
						const double MinY = FMath::Max(MapBounds.Min.Y + 250.0, Anchor.Y - 12000.0);
						const double MaxY = FMath::Min(MapBounds.Max.Y - 250.0, Anchor.Y + 12000.0);
						const double TopZ = MapBounds.Max.Z + 600.0;
						const double BotZ = MapBounds.Min.Z - 600.0;

						double BestScore = -1e9;
						FVector BestRoadPos = FVector::ZeroVector;
						FVector BestLookDir = FVector(1.0, 0.0, 0.0);
						FString BestRoadMat;
						bool bFoundShowcase = false;

						constexpr int32 GridN = 36;
						const double StepX = (MaxX > MinX) ? (MaxX - MinX) / static_cast<double>(GridN) : 1000.0;
						const double StepY = (MaxY > MinY) ? (MaxY - MinY) / static_cast<double>(GridN) : 1000.0;

						for (int32 gx = 0; gx <= GridN; ++gx)
						{
							for (int32 gy = 0; gy <= GridN; ++gy)
							{
								const double PX = MinX + static_cast<double>(gx) * StepX;
								const double PY = MinY + static_cast<double>(gy) * StepY;
								FVector RoadPos, RoadNorm;
								FString RoadMat;
								bool bRoadNeg = false;
								if (!TraceTopOpenSurface(PX, PY, TopZ, BotZ, RoadPos, RoadNorm, RoadMat, bRoadNeg)) continue;
								if (RoadNorm.Z < 0.85f || !IsRoadMat(RoadMat)) continue;

								int32 GrassHits = 0;
								FVector BestGrassDir = FVector::ZeroVector;
								double BestGrassSlopeBonus = 0.0;
								FVector BestRoadContDir = FVector::ZeroVector;

								for (int32 AngIdx = 0; AngIdx < 8; ++AngIdx)
								{
									const double Rad = FMath::DegreesToRadians(45.0 * AngIdx);
									const FVector Dir(FMath::Cos(Rad), FMath::Sin(Rad), 0.0);

									for (double Dist : { 580.0, 960.0 })
									{
										FVector NPos, NNorm;
										FString NMat;
										bool bNNeg = false;
										if (TraceTopOpenSurface(RoadPos.X + Dir.X * Dist, RoadPos.Y + Dir.Y * Dist, RoadPos.Z + 550.0, RoadPos.Z - 450.0, NPos, NNorm, NMat, bNNeg))
										{
											if (IsGrassMat(NMat) && FMath::Abs(NPos.Z - RoadPos.Z) <= 420.0)
											{
												GrassHits++;
												const double SlopeBonus = (NNorm.Z < 0.94f) ? 40.0 : 10.0;
												if (SlopeBonus >= BestGrassSlopeBonus)
												{
													BestGrassSlopeBonus = SlopeBonus;
													BestGrassDir = Dir;
												}
												break;
											}
										}
									}

									if (BestRoadContDir.IsNearlyZero())
									{
										FVector R2Pos, R2Norm;
										FString R2Mat;
										bool bR2Neg = false;
										if (TraceTopOpenSurface(RoadPos.X + Dir.X * 850.0, RoadPos.Y + Dir.Y * 850.0, RoadPos.Z + 350.0, RoadPos.Z - 350.0, R2Pos, R2Norm, R2Mat, bR2Neg))
										{
											if (R2Norm.Z >= 0.85f && IsRoadMat(R2Mat))
											{
												BestRoadContDir = Dir;
											}
										}
									}
								}

								if (GrassHits == 0) continue;

								const FVector CandLookDir = !BestRoadContDir.IsNearlyZero()
									? (BestRoadContDir * 0.72 + BestGrassDir * 0.28).GetSafeNormal2D()
									: BestGrassDir.GetSafeNormal2D();

								// Check camera line-of-sight behind character so wrought-iron fences/walls never block showcase view
								if (!CandLookDir.IsNearlyZero())
								{
									const FVector CamTraceStart = RoadPos + FVector(0.0, 0.0, 65.0);
									const FVector CamTraceEnd = RoadPos - CandLookDir * 320.0 + FVector(0.0, 0.0, 125.0);
									FCollisionQueryParams LosParams(SCENE_QUERY_STAT(RanStyle3ShowcaseCamLOS), true);
									LosParams.AddIgnoredActor(RanChar);
									auto IsCameraLineBlocked = [&](const FVector& A, const FVector& B) -> bool
									{
										TArray<FHitResult> LosHits;
										World->LineTraceMultiByChannel(LosHits, A, B, ECC_Visibility, LosParams);
										for (const FHitResult& LH : LosHits)
										{
											if (LH.bBlockingHit && !IsIgnoredShowcaseActor(LH.GetActor()))
											{
												return true;
											}
										}
										return false;
									};
									if (IsCameraLineBlocked(CamTraceStart, CamTraceEnd) || IsCameraLineBlocked(CamTraceEnd, CamTraceStart))
									{
										continue;
									}
								}

								const double Dist2D = FVector::Dist2D(RoadPos, Anchor);
								const double DistBandBonus = (Dist2D >= 1500.0 && Dist2D <= 12000.0) ? 50.0 : 0.0;
								const double AsphaltBonus = (RoadMat.Contains(TEXT("road")) || RoadMat.Contains(TEXT("asph"))) ? 140.0 : 0.0;
								const double RoadContBonus = BestRoadContDir.IsNearlyZero() ? 0.0 : 60.0;
								const double Score = DistBandBonus + AsphaltBonus + RoadContBonus + BestGrassSlopeBonus + static_cast<double>(GrassHits) * 12.0 - (Dist2D * 0.001);

								if (!bFoundShowcase || Score > BestScore)
								{
									bFoundShowcase = true;
									BestScore = Score;
									BestRoadPos = RoadPos;
									BestRoadMat = RoadMat;
									BestLookDir = CandLookDir;
								}
							}
						}

						const FString ShowcaseStem = ActiveStreamedMapKey.IsEmpty() ? TEXT("w_school_01") : ActiveStreamedMapKey;
						if (bFoundShowcase)
						{
							const float LookYaw = BestLookDir.IsNearlyZero() ? 0.0f : static_cast<float>(BestLookDir.Rotation().Yaw);
							const FVector TargetActorPos(BestRoadPos.X, BestRoadPos.Y, BestRoadPos.Z + 55.0);
							RanChar->SetSafeGroundLocation(TargetActorPos, true);
							RanChar->SetActorRotation(FRotator(0.0f, LookYaw, 0.0f));
							ShowcaseCamYaw = LookYaw;
							ShowcaseCamPitch = -16.0f;
							ShowcaseCamDist = 290.0f;
							bUsedRoadGrassShowcase = true;

							FRanMapVisualsHelper::ClearNightLamps(this);
							RebuildActiveMapFoliage();
							UE_LOG(LogTemp, Display, TEXT("[Style3Showcase] Map=%s FoundRoadGrass=1 Pos=(%.1f,%.1f,%.1f) Mat=%s Yaw=%.1f Score=%.1f"),
								*ShowcaseStem, TargetActorPos.X, TargetActorPos.Y, TargetActorPos.Z, *BestRoadMat, LookYaw, BestScore);
						}
						else
						{
							UE_LOG(LogTemp, Display, TEXT("[Style3Showcase] Map=%s FoundRoadGrass=0 Pos=(%.1f,%.1f,%.1f) Mat=none"),
								*ShowcaseStem, Anchor.X, Anchor.Y, Anchor.Z);
						}
					}
				}
			}

			if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				float CamYaw = ShowcaseCamYaw;
				float CamPitch = ShowcaseCamPitch;
				float CamDist = ShowcaseCamDist;
				const bool bHasYaw = FParse::Value(FCommandLine::Get(), TEXT("RanTestCameraYaw="), CamYaw);
				const bool bHasPitch = FParse::Value(FCommandLine::Get(), TEXT("RanTestCameraPitch="), CamPitch);
				const bool bHasDist = FParse::Value(FCommandLine::Get(), TEXT("RanTestCameraDist="), CamDist);
				if (bUsedRoadGrassShowcase || bHasYaw || bHasPitch || bHasDist)
				{
					RanChar->SetCameraOrbitAndDistance(CamYaw, CamPitch, CamDist);
				}
			}
			RefreshUIState();
		}
	}

	// Re-apply lighting mood & night streetlamps after bIsMarketLevel / -RanTestMarket ActiveStreamedMapKey initialization
	ApplyLightingMood(LightingMood);
	FRanGraphicsOptimizer::OptimizeWorldActorsAndCulling(GetWorld(), ActiveGraphicsQuality);
	{
		FString InitCliMapStem;
		FParse::Value(FCommandLine::Get(), TEXT("RanTestMapStem="), InitCliMapStem);
		InitCliMapStem = InitCliMapStem.TrimStartAndEnd();
		if (InitCliMapStem.IsEmpty() && !FParse::Param(FCommandLine::Get(), TEXT("RanTestMarket")))
		{
			const FString InitEffStem = bIsMarketLevel
				? TEXT("mrm_tradezone_new")
				: (ActiveStreamedMapKey.IsEmpty() ? TEXT("w_school_01") : ActiveStreamedMapKey);
			FRanLevelEffectManager::SpawnEffectsForActiveMap(this, InitEffStem, ActiveGraphicsQuality);
			FRanMapPropManager::SpawnPropsForActiveMap(this, InitEffStem, ActiveGraphicsQuality);
			FRanVfxAudioManager::SpawnMapAmbientSoundsForActiveMap(this, InitEffStem, ActiveGraphicsQuality);
		}
	}
	RefreshSettingsUI();
}

void ARanPlayerController::SetupNextGenEnvironment()
{
	UWorld* World = GetWorld();
	if (!World) return;

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// 1. Golden-hour / crisp daylight Sun (upgrade existing or spawn new)
	ADirectionalLight* SunLight = nullptr;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		SunLight = *It;
		break;
	}
	if (!SunLight)
	{
		SunLight = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(0, 0, 4000), FRotator(-38.0f, -45.0f, 0.0f), SP);
	}
	if (SunLight)
	{
		SunLight->SetActorRotation(FRotator(-38.0f, -45.0f, 0.0f));
		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(SunLight->GetLightComponent()))
		{
			DLC->SetMobility(EComponentMobility::Movable);
			DLC->SetIntensity(4.8f);
			DLC->SetUseTemperature(true);
			DLC->SetTemperature(5800.0f);
			DLC->SetAtmosphereSunLight(true);
			DLC->SetCastShadows(true);
		}
	}

	// 2. Physically-based UE5 SkyAtmosphere
	bool bHasSkyAtmo = false;
	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It) { bHasSkyAtmo = true; break; }
	if (!bHasSkyAtmo)
	{
		World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
	}

	// 3. Real-Time Capture SkyLight for rich bounced sky fill in shadows
	ASkyLight* SkyLight = nullptr;
	for (TActorIterator<ASkyLight> It(World); It; ++It) { SkyLight = *It; break; }
	if (!SkyLight)
	{
		SkyLight = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FVector(0, 0, 4200), FRotator::ZeroRotator, SP);
	}
	if (SkyLight)
	{
		if (USkyLightComponent* SLC = SkyLight->GetLightComponent())
		{
			SLC->SetMobility(EComponentMobility::Movable);
			SLC->SetRealTimeCapture(!IsCurrentMapIndoor());
			SLC->bLowerHemisphereIsBlack = false;
			SLC->LowerHemisphereColor = FLinearColor(0.10f, 0.12f, 0.16f, 1.0f);
			SLC->SetIntensity(0.24f);
			SLC->MarkRenderStateDirty();
		}
	}

	// 4. Subtle Atmospheric Exponential Height Fog + Volumetric Fog
	bool bHasFog = false;
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It) { bHasFog = true; break; }
	if (!bHasFog)
	{
		if (AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FVector(0, 0, 2200), FRotator::ZeroRotator, SP))
		{
			if (UExponentialHeightFogComponent* FC = Fog->GetComponent())
			{
				FC->SetFogDensity(0.006f);
				FC->SetFogHeightFalloff(0.18f);
				FC->SetStartDistance(2200.0f);
				FC->SetVolumetricFog(true);
			}
		}
	}

	// 5. Unbound Filmic Post-Process Volume (balanced exposure, crisp bloom, subtle vignette)
	bool bHasPPV = false;
	for (TActorIterator<APostProcessVolume> It(World); It; ++It) { bHasPPV = true; break; }
	if (!bHasPPV)
	{
		if (APostProcessVolume* PPV = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP))
		{
			PPV->bUnbound = true;
			FPostProcessSettings& S = PPV->Settings;
			S.bOverride_AutoExposureMethod = true;
			S.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
			S.bOverride_AutoExposureMinBrightness = true;
			S.bOverride_AutoExposureMaxBrightness = true;
			S.bOverride_AutoExposureBias = true;
			S.AutoExposureMinBrightness = 2.60f;
			S.AutoExposureMaxBrightness = 2.60f;
			S.AutoExposureBias = -0.34f;

			S.bOverride_BloomIntensity = true;
			S.bOverride_BloomThreshold = true;
			S.BloomIntensity = 0.35f;
			S.BloomThreshold = 1.25f;

			S.bOverride_VignetteIntensity = true;
			S.VignetteIntensity = 0.20f;

			S.bOverride_ColorSaturation = true;
			S.ColorSaturation = FVector4(1.08, 1.08, 1.08, 1.0);

			S.bOverride_FilmSlope = true;
			S.FilmSlope = 0.88f;
			S.bOverride_FilmToe = true;
			S.FilmToe = 0.55f;
			S.bOverride_FilmShoulder = true;
			S.FilmShoulder = 0.26f;
		}
	}

	ApplyLightingMood(LightingMood);
}

void ARanPlayerController::ApplyLightingMood(int32 Mood)
{
	LightingMood = FMath::Clamp(Mood, 0, 2);
	bNightMode = (LightingMood == 2);
	const bool bIsNativeSchool = (ActiveStreamedMapKey == TEXT("w_school_01"));
	FRanGraphicsOptimizer::ApplyStreamedMapLumenWorkaround(
		FRanMapVisualsHelper::GetActiveOpaqueMapScaleY(this, ActiveStreamedMapKey, bIsNativeSchool) < 0.0);
	FRanMapVisualsHelper::ApplyLightingMoodState(this, LightingMood);
	ApplyCurrentStyle3Visuals(false);
	OptimizeNightLampActors();
}

void ARanPlayerController::ApplyDayNightLighting(bool bNight)
{
	ApplyLightingMood(bNight ? 2 : 0);
}

void ARanPlayerController::EnsureCampusLampsSpawned()
{
	FRanMapVisualsHelper::SpawnNightLampsForActiveMap(this, bNightMode);
	OptimizeNightLampActors();
}

void ARanPlayerController::OptimizeNightLampActors()
{
	for (const TWeakObjectPtr<AActor>& LampPtr : NightLampActors)
	{
		if (AActor* Lamp = LampPtr.Get())
		{
			FRanGraphicsOptimizer::OptimizeActor(Lamp, ActiveGraphicsQuality);
		}
	}
}

static TSharedPtr<FPerformanceTrackingChart> GActivePerfBenchChart;

void ARanPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GActivePerfBenchChart.IsValid())
	{
		if (GEngine)
		{
			GEngine->RemovePerformanceDataConsumer(GActivePerfBenchChart);
		}
		GActivePerfBenchChart.Reset();
	}
	if (Style3ScreenshotDelegateHandle.IsValid())
	{
		UGameViewportClient::OnScreenshotCaptured().Remove(Style3ScreenshotDelegateHandle);
		Style3ScreenshotDelegateHandle.Reset();
	}
	FRanFoliageScatterManager::ClearFoliage(GetWorld());
	FRanLevelEffectManager::ClearEffectsForWorld(GetWorld());
	FRanMapPropManager::ClearPropsForWorld(GetWorld());
	FRanVfxAudioManager::ClearPoolsForWorld(GetWorld());
	FRanVfxAudioManager::ClearAllPersistentDropEgpAuras();
	RemotePlayerManager.Reset();
	if (RootOverlay.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(RootOverlay.ToSharedRef());
		RootOverlay.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

static FORCEINLINE FLinearColor RanSRGB(uint8 R, uint8 G, uint8 B, uint8 A = 255)
{
	return FLinearColor::FromSRGBColor(FColor(R, G, B, A));
}

TSharedPtr<FSlateBrush> ARanPlayerController::MakeRanAtlasBrush(const FString& FileStem, int32 PixelX, int32 PixelY, int32 PixelW, int32 PixelH, float DrawW, float DrawH)
{
	UTexture2D* Tex = LoadRanUiTexture(FileStem);
	if (!Tex) return nullptr;
	const float TexW = static_cast<float>(FMath::Max(Tex->GetSizeX(), 1));
	const float TexH = static_cast<float>(FMath::Max(Tex->GetSizeY(), 1));
	const float U0 = static_cast<float>(PixelX) / TexW;
	const float V0 = static_cast<float>(PixelY) / TexH;
	const float U1 = static_cast<float>(PixelX + PixelW) / TexW;
	const float V1 = static_cast<float>(PixelY + PixelH) / TexH;

	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(Tex);
	Brush->ImageSize = FVector2D(DrawW, DrawH);
	Brush->DrawAs = ESlateBrushDrawType::Image;
	Brush->Tiling = ESlateBrushTileType::NoTile;
	Brush->SetUVRegion(FBox2f(FVector2f(U0, V0), FVector2f(U1, V1)));
	StaticUiBrushes.Add(Brush);
	return Brush;
}

FReply ARanPlayerController::OnVirtualKeyClicked(FString KeyChar)
{
	if (KeyChar == TEXT("CAPS"))
	{
		bVirtualCapsLock = !bVirtualCapsLock;
		return FReply::Handled();
	}
	TSharedPtr<SEditableTextBox> TargetBox = PassEditBox;
	if (UserEditBox.IsValid() && UserEditBox->HasKeyboardFocus())
	{
		TargetBox = UserEditBox;
	}
	if (!TargetBox.IsValid()) return FReply::Handled();

	FString Cur = TargetBox->GetText().ToString();
	if (KeyChar == TEXT("BS"))
	{
		if (Cur.Len() > 0) Cur.LeftChopInline(1);
	}
	else if (KeyChar == TEXT("TAB"))
	{
		TargetBox = (TargetBox == UserEditBox) ? PassEditBox : UserEditBox;
		if (TargetBox.IsValid()) FSlateApplication::Get().SetKeyboardFocus(TargetBox);
		return FReply::Handled();
	}
	else
	{
		Cur += bVirtualCapsLock ? KeyChar.ToUpper() : KeyChar.ToLower();
	}
	TargetBox->SetText(FText::FromString(Cur));
	return FReply::Handled();
}

TSharedRef<SWidget> ARanPlayerController::MakeRanWindowFrame(const FString& Title, TSharedRef<SWidget> BodyContent, bool bShowCloseButton, FOnClicked OnCloseClicked) const
{
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TitleBarFont = GetThaiFont(10);

	// Authentic Juver2010 3-slice metallic silver-to-black gradient Titlebar from Interface_Main.png
	// v4.9.2: Subtle slate tint keeps bright silver highlight legible behind crisp white Thai window titles ("ทักษะ", etc.)
	TSharedRef<SWidget> TitleBg = TitleMidBrush.IsValid()
		? StaticCastSharedRef<SWidget>(
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SImage).Image(TitleLeftBrush.Get()).ColorAndOpacity(RanSRGB(148, 154, 166, 255)) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[ SNew(SImage).Image(TitleMidBrush.Get()).ColorAndOpacity(RanSRGB(148, 154, 166, 255)) ]
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SImage).Image(TitleRightBrush.Get()).ColorAndOpacity(RanSRGB(148, 154, 166, 255)) ]
		)
		: StaticCastSharedRef<SWidget>(
			SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(44, 48, 56, 245))
		);

	TSharedRef<SHorizontalBox> TitleRow = SNew(SHorizontalBox)
	+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8.0f, 0.0f)
	[
		SNew(STextBlock)
		.Font(GetThaiFont(9))
		.Text(FText::FromString(Title))
		.ColorAndOpacity(FSlateColor(RanSRGB(255, 255, 255, 255)))
		.ShadowOffset(FVector2D(1.0f, 1.0f))
		.ShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.95f))
	];

	if (bShowCloseButton)
	{
		TitleRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 3.0f, 0.0f)
		[
			SNew(SBox).WidthOverride(14.0f).HeightOverride(18.0f)
			[
				SNew(SButton)
				.ButtonStyle(&RanCloseButtonStyle)
				.OnClicked(OnCloseClicked)
				.ContentPadding(FMargin(0.0f))
			]
		];
	}

	// Branch cleanly on UiThemeMode == 1 (Soft/Modern Translucent) vs 0 (Classic RAN)
	if (UiThemeMode == 1 && SoftWindowMainBrush.IsValid())
	{
		TSharedRef<SHorizontalBox> SoftTitleRow = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).HAlign(HAlign_Center).Padding(24.0f, 0.0f, bShowCloseButton ? 4.0f : 24.0f, 0.0f)
		[
			SNew(STextBlock)
			.Font(TitleBarFont)
			.Text(FText::FromString(Title))
			.ColorAndOpacity(FSlateColor(RanSRGB(248, 250, 255, 255)))
			.ShadowOffset(FVector2D(1.0f, 1.0f))
			.ShadowColorAndOpacity(FLinearColor(0.05f, 0.08f, 0.14f, 0.90f))
			.Justification(ETextJustify::Center)
		];
		if (bShowCloseButton)
		{
			SoftTitleRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 6.0f, 0.0f)
			[
				SNew(SBox).WidthOverride(20.0f).HeightOverride(20.0f)
				[
					SNew(SButton)
					.ButtonStyle(&SoftCoralButtonStyle)
					.OnClicked(OnCloseClicked)
					.ContentPadding(FMargin(0.0f))
					.HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Font(GetThaiFont(8))
						.Text(FText::FromString(TEXT("×")))
						.ColorAndOpacity(FSlateColor(FLinearColor::White))
					]
				]
			];
		}

		return SNew(SBorder)
			.BorderImage(SoftWindowMainBrush.Get())
			.BorderBackgroundColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.96f))
			.Padding(FMargin(14.0f, 9.0f, 14.0f, 14.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 7.0f)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(RanSRGB(24, 38, 62, 205))
					.Padding(FMargin(4.0f, 2.0f))
					[
						SNew(SBox).HeightOverride(22.0f)
						[
							SoftTitleRow
						]
					]
				]
				+ SVerticalBox::Slot().FillHeight(1.0f)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(RanSRGB(14, 19, 30, 212))
					.Padding(FMargin(4.0f))
					[
						BodyContent
					]
				]
			];
	}

	// Fallback classic metallic window frame
	return SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(RanSRGB(0, 0, 0, 250))
		.Padding(FMargin(1.0f))
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(RanSRGB(96, 100, 106, 235))
			.Padding(FMargin(1.0f))
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(8, 9, 11, 212))
				.Padding(FMargin(0.0f))
				[
					SNew(SVerticalBox)
					// Real Interface_Main.png metallic gradient Titlebar (22px gives Thai vowels/tone marks crisp clearance)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(22.0f)
						[
							SNew(SOverlay)
							+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)[ TitleBg ]
							+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)[ TitleRow ]
						]
					]
					// Crisp dark separator under titlebar
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(1.0f)
						[
							SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(18, 19, 22, 245))
						]
					]
					// Window body content
					+ SVerticalBox::Slot().FillHeight(1.0f)
					[
						BodyContent
					]
				]
			]
		];
}

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4883)
#endif
void ARanPlayerController::BuildSlateUI()
{
	if (!GEngine || !GEngine->GameViewport) return;

	StaticUiBrushes.Reset();
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo TitleFont = GetThaiFont(13);
	const FSlateFontInfo BodyFont = GetThaiFont(11);
	const FSlateFontInfo SmallFont = GetThaiFont(9);
	const FSlateFontInfo TinyFont = GetThaiFont(8);

	// Load REAL Juver2010 UI Atlas Brushes from Content/RanUI/interface_main.png (512x512)
	TitleLeftBrush  = MakeRanAtlasBrush(TEXT("interface_main"), 0,   0,  7,  18, 7.0f, 20.0f);
	TitleMidBrush   = MakeRanAtlasBrush(TEXT("interface_main"), 7,   0, 208, 18, 120.0f, 20.0f);
	TitleRightBrush = MakeRanAtlasBrush(TEXT("interface_main"), 215, 0,  24, 18, 24.0f, 20.0f);

	// Load all Soft/Modern Translucent UI brushes cleanly (never Reset them) and branch on UiThemeMode == 1 vs 0
	const bool bSoftTheme = (UiThemeMode == 1);
	SoftWindowMainBrush      = MakeSoftBoxBrush(TEXT("ui_soft_window_main_translucent_1024x1024"), 0.12f, 0.14f, 0.12f, 0.08f);
	SoftTooltipPanelBrush    = MakeSoftBoxBrush(TEXT("ui_soft_panel_tooltip_translucent_1024x512"), 0.10f, 0.12f, 0.10f, 0.12f);
	SoftPlayerUnitFrameBrush = MakeSoftImageBrush(TEXT("hud_soft_player_unit_frame_1024x512"), 288.f, 108.f);
	SoftMinimapBezelBrush    = MakeSoftImageBrush(TEXT("hud_soft_minimap_frame_512x512"), 136.f, 136.f);
	if (SoftMinimapBezelBrush.IsValid())
	{
		SoftMinimapBezelBrush->TintColor = bSoftTheme
			? FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.94f))
			: FSlateColor(RanSRGB(95, 102, 114, 240));
	}
	SoftBossHpFrameBrush     = MakeSoftImageBrush(TEXT("hud_soft_boss_hp_bar_1024x256"), 312.f, 72.f);
	SoftHotbar4SlotBrush     = MakeSoftBoxBrush(TEXT("hud_soft_hotbar_4slot_1024x256"), 0.08f, 0.15f, 0.08f, 0.15f);
	SoftInputFieldBrush      = MakeSoftBoxBrush(TEXT("ui_soft_input_field_translucent_1024x256"), 0.10f, 0.22f, 0.10f, 0.22f);
	SoftDividerBrush         = MakeSoftImageBrush(TEXT("ui_soft_divider_1024x256"), 240.f, 16.f);
	SoftCheckboxCheckedBrush   = MakeSoftImageBrush(TEXT("ui_soft_checkbox_checked_256x256"), 20.f, 20.f);
	SoftCheckboxUncheckedBrush = MakeSoftImageBrush(TEXT("ui_soft_checkbox_unchecked_256x256"), 20.f, 20.f);

	SoftBannerBrushes[0] = MakeSoftImageBrush(TEXT("banner_success_1024x512"), 360.f, 140.f);
	SoftBannerBrushes[1] = MakeSoftImageBrush(TEXT("banner_fail_1024x512"),    360.f, 126.f);
	SoftBannerBrushes[2] = MakeSoftImageBrush(TEXT("banner_event_1024x512"),   360.f, 132.f);
	SoftBannerBrushes[3] = MakeSoftImageBrush(TEXT("banner_warning_1024x512"), 360.f, 134.f);

	SoftBadgeBrushes[0]  = MakeSoftImageBrush(TEXT("badge_success_check_256x256"), 36.f, 36.f);
	SoftBadgeBrushes[1]  = MakeSoftImageBrush(TEXT("badge_fail_cross_256x256"),    36.f, 36.f);
	SoftBadgeBrushes[2]  = MakeSoftImageBrush(TEXT("badge_event_reward_256x256"),  36.f, 36.f);
	SoftBadgeBrushes[3]  = MakeSoftImageBrush(TEXT("badge_warning_alert_256x256"), 36.f, 36.f);

	TSharedPtr<FSlateBrush> SoftBtnBlueBrush  = MakeSoftBoxBrush(TEXT("ui_soft_button_blue_1024x256"),  0.12f, 0.22f, 0.12f, 0.22f);
	TSharedPtr<FSlateBrush> SoftBtnGoldBrush  = MakeSoftBoxBrush(TEXT("ui_soft_button_gold_1024x256"),  0.12f, 0.22f, 0.12f, 0.22f);
	TSharedPtr<FSlateBrush> SoftBtnCoralBrush = MakeSoftBoxBrush(TEXT("ui_soft_button_coral_1024x256"), 0.12f, 0.22f, 0.12f, 0.22f);

	TSharedPtr<FSlateBrush> SoftIconSword     = MakeSoftImageBrush(TEXT("icon_soft_sword"),      44.f, 44.f);
	TSharedPtr<FSlateBrush> SoftIconBrawler   = MakeSoftImageBrush(TEXT("icon_soft_brawler"),    30.f, 30.f);
	TSharedPtr<FSlateBrush> SoftIconShaman    = MakeSoftImageBrush(TEXT("icon_soft_shaman"),     30.f, 30.f);
	TSharedPtr<FSlateBrush> SoftIconArcher    = MakeSoftImageBrush(TEXT("icon_soft_archer"),     30.f, 30.f);
	TSharedPtr<FSlateBrush> SoftIconGunner    = MakeSoftImageBrush(TEXT("icon_soft_gunner"),     30.f, 30.f);
	ClassIconBrushes[0] = MakeSoftImageBrush(TEXT("icon_soft_brawler"), 68.f, 68.f);
	ClassIconBrushes[1] = MakeSoftImageBrush(TEXT("icon_soft_sword"),   68.f, 68.f);
	ClassIconBrushes[2] = MakeSoftImageBrush(TEXT("icon_soft_archer"),  68.f, 68.f);
	ClassIconBrushes[3] = MakeSoftImageBrush(TEXT("icon_soft_shaman"),  68.f, 68.f);
	ClassIconBrushes[4] = MakeSoftImageBrush(TEXT("icon_soft_gunner"),  68.f, 68.f);
	TSharedPtr<FSlateBrush> SoftIconHpPotion  = MakeSoftImageBrush(TEXT("icon_soft_hp_potion"),  30.f, 30.f);
	TSharedPtr<FSlateBrush> SoftIconInventory = MakeSoftImageBrush(TEXT("icon_soft_inventory"),  30.f, 30.f);
	TSharedPtr<FSlateBrush> SoftIconClubGuild = MakeSoftImageBrush(TEXT("icon_soft_club_guild"), 30.f, 30.f);
	TSharedPtr<FSlateBrush> SoftIconSettings  = MakeSoftImageBrush(TEXT("icon_soft_settings"),   30.f, 30.f);

	TSharedPtr<FSlateBrush> CloseNormBrush  = MakeRanAtlasBrush(TEXT("interface_main"), 295, 21, 14, 18, 14.0f, 18.0f);
	TSharedPtr<FSlateBrush> CloseHoverBrush = MakeRanAtlasBrush(TEXT("interface_main"), 240, 0,  14, 18, 14.0f, 18.0f);
	TSharedPtr<FSlateBrush> ClosePressBrush = MakeRanAtlasBrush(TEXT("interface_main"), 276, 0,  14, 18, 14.0f, 18.0f);

	TSharedPtr<FSlateBrush> BtnNormBrush  = MakeRanAtlasBrush(TEXT("interface_main"), 296, 372, 55, 18, 55.0f, 18.0f);
	TSharedPtr<FSlateBrush> BtnHoverBrush = MakeRanAtlasBrush(TEXT("interface_main"), 240, 372, 55, 18, 55.0f, 18.0f);

	TSharedPtr<FSlateBrush> HpBgBrush   = MakeRanAtlasBrush(TEXT("interface_main"), 84, 163, 162, 14, 162.0f, 14.0f);
	TSharedPtr<FSlateBrush> MpBgBrush   = MakeRanAtlasBrush(TEXT("interface_main"), 84, 177, 162, 14, 162.0f, 14.0f);
	TSharedPtr<FSlateBrush> SpBgBrush   = MakeRanAtlasBrush(TEXT("interface_main"), 84, 191, 162, 14, 162.0f, 14.0f);
	TSharedPtr<FSlateBrush> ExpBgBrush  = MakeRanAtlasBrush(TEXT("interface_main"), 84, 205, 162, 15, 162.0f, 15.0f);
	TSharedPtr<FSlateBrush> HpFillBrush  = MakeRanAtlasBrush(TEXT("interface_main"), 84, 221, 130, 13, 130.0f, 13.0f);
	TSharedPtr<FSlateBrush> MpFillBrush  = MakeRanAtlasBrush(TEXT("interface_main"), 84, 235, 130, 13, 130.0f, 13.0f);
	TSharedPtr<FSlateBrush> SpFillBrush  = MakeRanAtlasBrush(TEXT("interface_main"), 84, 249, 130, 13, 130.0f, 13.0f);
	TSharedPtr<FSlateBrush> ExpFillBrush = MakeRanAtlasBrush(TEXT("interface_main"), 84, 263, 130, 13, 130.0f, 13.0f);

	TSharedPtr<FSlateBrush> LoginBgBrush = MakeRanAtlasBrush(TEXT("loading_001"), 0, 0, 1024, 512, 1280.0f, 720.0f);
	TSharedPtr<FSlateBrush> CharBgBrush  = MakeRanAtlasBrush(TEXT("guidance_lobby_loading_nontext"), 0, 0, 1024, 512, 1280.0f, 720.0f);

	// Clean white-brush ProgressBar style (used for Target HP bar)
	CleanBarStyle = FCoreStyle::Get().GetWidgetStyle<FProgressBarStyle>("ProgressBar");
	CleanBarStyle.BackgroundImage = *WhiteBrush;
	CleanBarStyle.BackgroundImage.TintColor = FSlateColor(RanSRGB(12, 12, 14, 240));
	CleanBarStyle.FillImage = *WhiteBrush;
	CleanBarStyle.FillImage.TintColor = FSlateColor(FLinearColor::White);

	auto MakeTextureBarStyle = [&](TSharedPtr<FSlateBrush> FillBrush, const FLinearColor& FallbackCol) -> FProgressBarStyle
	{
		FProgressBarStyle St = CleanBarStyle;
		St.BackgroundImage = *WhiteBrush;
		St.BackgroundImage.TintColor = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
		if (FillBrush.IsValid())
		{
			St.FillImage = *FillBrush;
			St.FillImage.TintColor = FSlateColor(FLinearColor::White);
		}
		else
		{
			St.FillImage = *WhiteBrush;
			St.FillImage.TintColor = FSlateColor(FallbackCol);
		}
		return St;
	};
	HPBarStyle  = MakeTextureBarStyle(HpFillBrush,  RanSRGB(220, 42, 42));
	MPBarStyle  = MakeTextureBarStyle(MpFillBrush,  RanSRGB(48, 128, 224));
	SPBarStyle  = MakeTextureBarStyle(SpFillBrush,  RanSRGB(68, 198, 78));
	EXPBarStyle = MakeTextureBarStyle(ExpFillBrush, RanSRGB(232, 168, 42));

	// Authentic RAN Client Dark Metallic Slot ButtonStyle (Interface_Main)
	SlotButtonStyle = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
	SlotButtonStyle.Normal = *WhiteBrush;
	SlotButtonStyle.Normal.TintColor = FSlateColor(RanSRGB(18, 20, 24, 232));
	SlotButtonStyle.Hovered = *WhiteBrush;
	SlotButtonStyle.Hovered.TintColor = FSlateColor(RanSRGB(56, 62, 74, 245));
	SlotButtonStyle.Pressed = *WhiteBrush;
	SlotButtonStyle.Pressed.TintColor = FSlateColor(RanSRGB(34, 38, 46, 245));
	SlotButtonStyle.NormalPadding = FMargin(0.0f);
	SlotButtonStyle.PressedPadding = FMargin(0.0f);

	auto MakeSoftButtonStyle = [&](TSharedPtr<FSlateBrush> Brush, const FLinearColor& FallbackCol) -> FButtonStyle
	{
		FButtonStyle St = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
		if (Brush.IsValid())
		{
			St.Normal = *Brush;
			St.Normal.TintColor = FSlateColor(FLinearColor::White);
			St.Hovered = *Brush;
			St.Hovered.TintColor = FSlateColor(FLinearColor(1.08f, 1.08f, 1.12f, 1.0f));
			St.Pressed = *Brush;
			St.Pressed.TintColor = FSlateColor(FLinearColor(0.86f, 0.88f, 0.92f, 1.0f));
		}
		else
		{
			St.Normal = *WhiteBrush;
			St.Normal.TintColor = FSlateColor(FallbackCol);
			St.Hovered = *WhiteBrush;
			St.Hovered.TintColor = FSlateColor(FallbackCol * 1.15f);
			St.Pressed = *WhiteBrush;
			St.Pressed.TintColor = FSlateColor(FallbackCol * 0.85f);
		}
		St.NormalPadding = FMargin(6.0f, 2.0f);
		St.PressedPadding = FMargin(6.0f, 3.0f, 6.0f, 1.0f);
		return St;
	};

	if (bSoftTheme && SoftBtnBlueBrush.IsValid())
	{
		RanButtonStyle = MakeSoftButtonStyle(SoftBtnBlueBrush, RanSRGB(78, 114, 166, 245));
		RanButtonStyle.Normal.TintColor  = FSlateColor(RanSRGB(92, 128, 178, 244));
		RanButtonStyle.Hovered.TintColor = FSlateColor(RanSRGB(118, 156, 210, 252));
		RanButtonStyle.Pressed.TintColor = FSlateColor(RanSRGB(68, 98, 144, 246));
	}
	else
	{
		// Authentic RAN Client Dark Silver-Metallic Buttons from Interface_Main.png (uioutercfg01.xml / uiinnercfg01.xml)
		RanButtonStyle = MakeSoftButtonStyle(BtnNormBrush, RanSRGB(58, 62, 68, 245));
		if (BtnHoverBrush.IsValid()) RanButtonStyle.Hovered = *BtnHoverBrush;
	}

	if (bSoftTheme && SoftBtnGoldBrush.IsValid())
	{
		SoftGoldButtonStyle = MakeSoftButtonStyle(SoftBtnGoldBrush, RanSRGB(235, 198, 112, 245));
	}
	else
	{
		SoftGoldButtonStyle = MakeSoftButtonStyle(BtnNormBrush, RanSRGB(168, 132, 48, 245));
	}

	if (bSoftTheme && SoftBtnCoralBrush.IsValid())
	{
		SoftCoralButtonStyle = MakeSoftButtonStyle(SoftBtnCoralBrush, RanSRGB(210, 88, 92, 242));
		SoftCoralButtonStyle.Normal.TintColor  = FSlateColor(RanSRGB(215, 92, 96, 242));
		SoftCoralButtonStyle.Hovered.TintColor = FSlateColor(RanSRGB(238, 112, 116, 250));
		SoftCoralButtonStyle.Pressed.TintColor = FSlateColor(RanSRGB(180, 68, 74, 246));
	}
	else
	{
		SoftCoralButtonStyle = MakeSoftButtonStyle(BtnNormBrush, RanSRGB(138, 48, 48, 245));
	}

	RanCloseButtonStyle = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
	if (CloseNormBrush.IsValid() && CloseHoverBrush.IsValid() && ClosePressBrush.IsValid())
	{
		RanCloseButtonStyle.Normal = *CloseNormBrush;
		RanCloseButtonStyle.Hovered = *CloseHoverBrush;
		RanCloseButtonStyle.Pressed = *ClosePressBrush;
	}
	RanCloseButtonStyle.NormalPadding = FMargin(0.0f);
	RanCloseButtonStyle.PressedPadding = FMargin(0.0f);

	auto MakeRanButton = [&](const FString& Label, FOnClicked OnClick, float MinHeight = 22.0f) -> TSharedRef<SWidget>
	{
		return SNew(SBox).HeightOverride(MinHeight)
		[
			SNew(SButton)
			.ButtonStyle(&RanButtonStyle)
			.OnClicked(OnClick)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(SmallFont)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FSlateColor(RanSRGB(245, 246, 248, 255)))
				.ShadowOffset(FVector2D(1.0f, 1.0f))
				.ShadowColorAndOpacity(FLinearColor::Black)
				.Justification(ETextJustify::Center)
			]
		];
	};

	// 0A. Full-Screen Real RAN Lobby & Character Select Backdrops (Replaces UE5 Checkerboard Floor!)
	SAssignNew(LoginBackdropBox, SBorder)
	.BorderImage(LoginBgBrush.IsValid() ? LoginBgBrush.Get() : WhiteBrush)
	.BorderBackgroundColor(LoginBgBrush.IsValid() ? FLinearColor::White : RanSRGB(14, 16, 20, 255));

	SAssignNew(CharSelectBackdropBox, SBorder)
	.BorderImage(CharBgBrush.IsValid() ? CharBgBrush.Get() : WhiteBrush)
	.BorderBackgroundColor(CharBgBrush.IsValid() ? FLinearColor::White : RanSRGB(10, 12, 16, 255));

	// 0B. Authentic RAN Out-of-Game JET-BLACK Letterbox Bars (Top "< เข้าสู่ระบบ >" & Bottom Copyright)
	SAssignNew(LobbyTopBarBox, SBox)
	.HeightOverride(56.0f)
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(RanSRGB(0, 0, 0, 248))
		.Padding(FMargin(0.0f))
		[
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SAssignNew(LobbyHeaderTextBlock, STextBlock)
				.Font(TitleFont)
				.Text(FText::FromString(TEXT("< เข้าสู่ระบบ >")))
				.ColorAndOpacity(FSlateColor(RanSRGB(235, 238, 242, 255)))
				.ShadowOffset(FVector2D(1.0f, 1.0f))
				.ShadowColorAndOpacity(FLinearColor::Black)
			]
			+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Bottom)
			[
				SNew(SBox).HeightOverride(1.0f)
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(78, 82, 88, 220))
				]
			]
		]
	];

	SAssignNew(LobbyBottomBarBox, SBox)
	.HeightOverride(52.0f)
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(RanSRGB(0, 0, 0, 248))
		[
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Top)
			[
				SNew(SBox).HeightOverride(1.0f)
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(78, 82, 88, 220))
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("Copyright 2002-2010 Min Communication Co., Ltd. All Rights Reserved. | UEZEST UE5 Client")))
				.ColorAndOpacity(FSlateColor(RanSRGB(195, 198, 204, 255)))
				.Justification(ETextJustify::Center)
			]
		]
	];

	// 1. Authentic RAN Login Window ("ล็อกอิน") + Virtual On-Screen Keyboard (Exact match to Set 1!)
	auto BuildVirtualKeyboard = [&]() -> TSharedRef<SWidget>
	{
		const TArray<TArray<FString>> Rows = {
			{ TEXT("a"), TEXT("b"), TEXT("c"), TEXT("d"), TEXT("e"), TEXT("f"), TEXT("g"), TEXT("1"), TEXT("2"), TEXT("3") },
			{ TEXT("h"), TEXT("i"), TEXT("j"), TEXT("k"), TEXT("l"), TEXT("m"), TEXT("n"), TEXT("4"), TEXT("5"), TEXT("6") },
			{ TEXT("o"), TEXT("p"), TEXT("q"), TEXT("r"), TEXT("s"), TEXT("t"), TEXT("u"), TEXT("7"), TEXT("8"), TEXT("9") },
			{ TEXT("v"), TEXT("w"), TEXT("x"), TEXT("y"), TEXT("z"), TEXT("BS"), TEXT("0"), TEXT("TAB"), TEXT("CAPS") }
		};
		TSharedRef<SVerticalBox> KbCol = SNew(SVerticalBox);
		for (const TArray<FString>& Row : Rows)
		{
			TSharedRef<SHorizontalBox> RowBox = SNew(SHorizontalBox);
			for (const FString& Key : Row)
			{
				const float W = (Key == TEXT("CAPS") || Key == TEXT("TAB")) ? 44.0f : 24.0f;
				const FString Display = (Key == TEXT("BS")) ? TEXT("←") : ((Key == TEXT("CAPS")) ? TEXT("Caps") : Key);
				RowBox->AddSlot().AutoWidth().Padding(1.0f)
				[
					SNew(SBox).WidthOverride(W).HeightOverride(20.0f)
					[
						SNew(SButton)
						.ButtonStyle(&RanButtonStyle)
						.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnVirtualKeyClicked, Key))
						.ContentPadding(FMargin(0.0f))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Font(TinyFont)
							.Text(FText::FromString(Display))
							.ColorAndOpacity(FSlateColor(RanSRGB(242, 244, 248, 255)))
						]
					]
				];
			}
			KbCol->AddSlot().AutoHeight().HAlign(HAlign_Center)[ RowBox ];
		}
		return SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(RanSRGB(22, 24, 28, 232))
			.Padding(FMargin(8.0f, 6.0f))
			[
				KbCol
			];
	};

	SAssignNew(LoginPanelBox, SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
	[
		SNew(SBox).WidthOverride(290.0f)
		[
			MakeRanWindowFrame(TEXT("ล็อกอิน"),
				SNew(SBox).Padding(FMargin(12.0f, 10.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
						[
							SNew(SBox).WidthOverride(56.0f)
							[
								SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เซิร์ฟเวอร์")))
								.ColorAndOpacity(FSlateColor(RanSRGB(205, 210, 218, 255)))
							]
						]
						+ SHorizontalBox::Slot().FillWidth(0.70f).Padding(0, 0, 3, 0)
						[
							SAssignNew(IpEditBox, SEditableTextBox)
							.Font(SmallFont)
							.Text(FText::FromString(TEXT("140.99.98.179")))
						]
						+ SHorizontalBox::Slot().FillWidth(0.30f)
						[
							SAssignNew(PortEditBox, SEditableTextBox)
							.Font(SmallFont)
							.Text(FText::FromString(TEXT("7001")))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
						[
							SNew(SBox).WidthOverride(56.0f)
							[
								SNew(STextBlock).Font(SmallFont).Text(FText::FromString(TEXT("UserID")))
								.ColorAndOpacity(FSlateColor(RanSRGB(240, 242, 245, 255)))
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f)
						[
							SAssignNew(UserEditBox, SEditableTextBox)
							.Font(SmallFont)
							.Text(FText::FromString(PendingUserId))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
						[
							SNew(SBox).WidthOverride(56.0f)
							[
								SNew(STextBlock).Font(SmallFont).Text(FText::FromString(TEXT("รหัสผ่าน")))
								.ColorAndOpacity(FSlateColor(RanSRGB(240, 242, 245, 255)))
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f)
						[
							SAssignNew(PassEditBox, SEditableTextBox)
							.Font(SmallFont)
							.Text(FText::FromString(PendingPassword))
							.IsPassword(true)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 4)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.50f).Padding(0, 0, 4, 0)
						[
							MakeRanButton(TEXT("ตกลง"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnLoginClicked), 22.0f)
						]
						+ SHorizontalBox::Slot().FillWidth(0.50f)
						[
							MakeRanButton(TEXT("ยกเลิก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnDisconnectClicked), 22.0f)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
					[
						SNew(SBox).HeightOverride(23.0f)
						[
							SNew(SButton)
							.ButtonStyle(&RanButtonStyle)
							.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnOfflineExploreClicked))
							.HAlign(HAlign_Center).VAlign(VAlign_Center)
							[
								SNew(STextBlock)
								.Font(TinyFont)
								.Text(FText::FromString(TEXT("ทดลองเล่นออฟไลน์ (เดินชมครบ 47 แมพ)")))
								.ColorAndOpacity(FSlateColor(RanSRGB(255, 226, 130, 255)))
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)
					[
						SAssignNew(StatusTextBlock, STextBlock)
						.Font(TinyFont)
						.Text(FText::FromString(CurrentStatus))
						.AutoWrapText(true)
						.ColorAndOpacity(FSlateColor(RanSRGB(195, 205, 220, 255)))
						.Justification(ETextJustify::Center)
					]
				]
			)
		]
	]
	+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 8.0f, 0.0f, 0.0f)
	[
		BuildVirtualKeyboard()
	];

	// 2. Authentic RAN Right-Side Vertical Character Select Panel ("เลือกตัวละคร")
	SAssignNew(CharSelectPanelBox, SBox)
	.WidthOverride(332.0f)
	.HeightOverride(568.0f)
	[
		MakeRanWindowFrame(TEXT("เลือกตัวละคร"),
			SNew(SBox).Padding(FMargin(10.0f, 8.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 8)
				[
					SAssignNew(SelectedCharSummaryText, STextBlock)
					.Font(SmallFont)
					.Text(FText::FromString(TEXT("เลือกตัวละครเพื่อเข้าสู่โลกเกม\nสถาบัน SacredGate")))
					.ColorAndOpacity(FSlateColor(RanSRGB(235, 238, 242, 255)))
					.Justification(ETextJustify::Center)
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot().FillHeight(1.0f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(CharButtonsContainer, SVerticalBox)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 5)
				[
					SNew(STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(TEXT("Ran Online Channel 0")))
					.ColorAndOpacity(FSlateColor(RanSRGB(195, 200, 210, 255)))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.50f).Padding(0, 0, 4, 0)
					[
						MakeRanButton(TEXT("ลบ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnDeleteSelectedCharClicked), 22.0f)
					]
					+ SHorizontalBox::Slot().FillWidth(0.50f)
					[
						MakeRanButton(TEXT("เริ่ม"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStartSelectedCharClicked), 22.0f)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.50f).Padding(0, 0, 4, 0)
					[
						MakeRanButton(TEXT("สร้างตัวละคร"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnOpenCharCreateClicked), 22.0f)
					]
					+ SHorizontalBox::Slot().FillWidth(0.50f)
					[
						MakeRanButton(TEXT("ยกเลิก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnDisconnectClicked), 22.0f)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 3)
				[
					SNew(STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(TEXT("การจัดการบัญชี")))
					.ColorAndOpacity(FSlateColor(RanSRGB(210, 214, 222, 255)))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.50f).Padding(0, 0, 3, 0)
					[
						MakeRanButton(TEXT("เปลี่ยนรหัสผ่าน"), FOnClicked::CreateLambda([this]() { AppendChatLine(TEXT("[บัญชี] กรุณาจัดการรหัสผ่านผ่านหน้าเว็บเซิร์ฟเวอร์"), 6); return FReply::Handled(); }), 20.0f)
					]
					+ SHorizontalBox::Slot().FillWidth(0.50f)
					[
						MakeRanButton(TEXT("เติมเงิน / พ้อย"), FOnClicked::CreateLambda([this]() { AppendChatLine(TEXT("[บัญชี] ระบบเติมเงิน / แปลงพ้อยออนไลน์พร้อมใช้งาน"), 6); return FReply::Handled(); }), 20.0f)
					]
				]
			]
		)
	];

	// 2B. Phase Q: Soft-Tone Character Creation Modal ("สร้างตัวละครใหม่")
	SAssignNew(CharCreatePanelBox, SBox)
	.WidthOverride(330.0f)
	[
		MakeRanWindowFrame(TEXT("สร้างตัวละครใหม่"),
			SNew(SBox).Padding(FMargin(12.0f, 10.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 6)
				[
					SAssignNew(NewCharSummaryText, STextBlock)
					.Font(SmallFont)
					.Text(FText::FromString(TEXT("สถาบัน: Sacred Gate | อาชีพ: ดาบ | เพศ: ชาย")))
					.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.92f, 0.48f)))
					.Justification(ETextJustify::Center)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
				[
					SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ชื่อตัวละคร:"))).ColorAndOpacity(FSlateColor(RanSRGB(220, 225, 232, 255)))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 6)
				[
					SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(18, 22, 28, 240)).Padding(FMargin(4.0f, 2.0f))
					[
						SAssignNew(NewCharNameBox, SEditableTextBox)
						.Font(SmallFont)
						.HintText(FText::FromString(TEXT("กรอกชื่อตัวละคร (เช่น HeroUE5)")))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
				[
					SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เลือกสถาบัน:"))).ColorAndOpacity(FSlateColor(RanSRGB(220, 225, 232, 255)))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 6)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.33f).Padding(0, 0, 3, 0)[ MakeRanButton(TEXT("SG"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectNewCharSchool, 0), 22.0f) ]
					+ SHorizontalBox::Slot().FillWidth(0.33f).Padding(0, 0, 3, 0)[ MakeRanButton(TEXT("MP"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectNewCharSchool, 1), 22.0f) ]
					+ SHorizontalBox::Slot().FillWidth(0.34f)[ MakeRanButton(TEXT("PHX"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectNewCharSchool, 2), 22.0f) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
				[
					SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("เลือกสายอาชีพ:"))).ColorAndOpacity(FSlateColor(RanSRGB(220, 225, 232, 255)))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 6)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.20f).Padding(0, 0, 2, 0)[ MakeRanButton(TEXT("หมัด"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectNewCharClass, 0), 22.0f) ]
					+ SHorizontalBox::Slot().FillWidth(0.20f).Padding(0, 0, 2, 0)[ MakeRanButton(TEXT("ดาบ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectNewCharClass, 1), 22.0f) ]
					+ SHorizontalBox::Slot().FillWidth(0.20f).Padding(0, 0, 2, 0)[ MakeRanButton(TEXT("ธนู"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectNewCharClass, 2), 22.0f) ]
					+ SHorizontalBox::Slot().FillWidth(0.20f).Padding(0, 0, 2, 0)[ MakeRanButton(TEXT("พระ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectNewCharClass, 3), 22.0f) ]
					+ SHorizontalBox::Slot().FillWidth(0.20f)[ MakeRanButton(TEXT("ปืน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectNewCharClass, 4), 22.0f) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 4)
				[
					MakeRanButton(TEXT("สลับเพศ (ชาย / หญิง)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleNewCharGender), 22.0f)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 4)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.22f).Padding(0, 0, 3, 0)[ MakeRanButton(TEXT("< หน้า"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStepNewCharFace, -1), 22.0f) ]
					+ SHorizontalBox::Slot().FillWidth(0.56f).VAlign(VAlign_Center)
					[
						SAssignNew(NewCharFaceLabel, STextBlock)
						.Font(TinyFont)
						.Text(FText::FromString(TEXT("ใบหน้า: 01 / 15")))
						.ColorAndOpacity(FSlateColor(RanSRGB(235, 240, 248, 255)))
						.Justification(ETextJustify::Center)
					]
					+ SHorizontalBox::Slot().FillWidth(0.22f).Padding(3, 0, 0, 0)[ MakeRanButton(TEXT("หน้า >"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStepNewCharFace, 1), 22.0f) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 8)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.22f).Padding(0, 0, 3, 0)[ MakeRanButton(TEXT("< ผม"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStepNewCharHair, -1), 22.0f) ]
					+ SHorizontalBox::Slot().FillWidth(0.56f).VAlign(VAlign_Center)
					[
						SAssignNew(NewCharHairLabel, STextBlock)
						.Font(TinyFont)
						.Text(FText::FromString(TEXT("ทรงผม: 01 / 22")))
						.ColorAndOpacity(FSlateColor(RanSRGB(235, 240, 248, 255)))
						.Justification(ETextJustify::Center)
					]
					+ SHorizontalBox::Slot().FillWidth(0.22f).Padding(3, 0, 0, 0)[ MakeRanButton(TEXT("ผม >"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnStepNewCharHair, 1), 22.0f) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.55f).Padding(0, 0, 4, 0)[ MakeRanButton(TEXT("ยืนยันสร้างตัวละคร"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnConfirmCharCreateClicked), 26.0f) ]
					+ SHorizontalBox::Slot().FillWidth(0.45f)[ MakeRanButton(TEXT("ปิด"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnCancelCharCreateClicked), 26.0f) ]
				]
			]
		)
	];

	// 3. Authentic Top-Left REAL Interface_Main.png HP/MP/SP/EXP Tubes + Horizontal Quick-Item Potion Tray (Q E R A S D)
	auto MakeRealTubeRow = [&](TSharedPtr<FSlateBrush> BgBrush, const FProgressBarStyle* BarStyle, TSharedPtr<SProgressBar>& OutBar, TSharedPtr<STextBlock>& OutText, const FString& DefaultVal) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(162.0f).HeightOverride(14.0f)
		[
			SNew(SOverlay)
			// Real metallic tube background (includes authentic "HP"/"MP"/"SP"/"EXP" label on the left!)
			+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
			[
				BgBrush.IsValid()
				? StaticCastSharedRef<SWidget>(SNew(SImage).Image(BgBrush.Get()))
				: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(14, 15, 18, 240)))
			]
			// Real glossy fill bar aligned to pixel X=31..161 (exact xml offset!)
			+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill).Padding(31.0f, 1.0f, 1.0f, 0.0f)
			[
				SAssignNew(OutBar, SProgressBar)
				.Style(BarStyle)
				.Percent(1.0f)
				.FillColorAndOpacity(FLinearColor::White)
			]
			// Crisp numeric readout on right
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SAssignNew(OutText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(DefaultVal))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
				.ShadowOffset(FVector2D(1.0f, 1.0f))
				.ShadowColorAndOpacity(FLinearColor::Black)
			]
		];
	};

	TSharedRef<SHorizontalBox> PotionTrayRow = SNew(SHorizontalBox);
	static const ERanKeyAction QuickActions[6] = {
		ERanKeyAction::QuickSlot1, ERanKeyAction::QuickSlot2, ERanKeyAction::QuickSlot3,
		ERanKeyAction::QuickSlot4, ERanKeyAction::QuickSlot5, ERanKeyAction::QuickSlot6
	};
	for (int32 i = 0; i < 6; ++i)
	{
		const FString QuickKeyLbl = FRanKeySettings::GetKeyShortLabel(QuickActions[i]);
		PotionTrayRow->AddSlot().AutoWidth().Padding(1.0f, 0.0f)
		[
			SNew(SBox).WidthOverride(36.0f).HeightOverride(36.0f)
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(78, 82, 88, 230))
				.Padding(FMargin(1.0f))
				[
					SAssignNew(PotionHotbar[i].QuickCell, SRanQuickSlotCell)
					.Controller(this)
					.SlotKind(ERanQuickSlotKind::ActionQuickSlot)
					.SlotIndex(i)
					.ToolTipText(FText::FromString(FString::Printf(TEXT("ช่องไอเท็มด่วน [%s] (คลิกซ้ายใช้งาน | คลิกขวาล้าง | ลากสลับ)"), *QuickKeyLbl)))
					[
						SNew(SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(RanSRGB(18, 20, 24, 232))
						.Padding(FMargin(0.0f))
						[
							SNew(SOverlay)
							+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(2.0f)
							[
								SNew(SBox).WidthOverride(30.0f).HeightOverride(30.0f)
								[
									SAssignNew(PotionHotbar[i].IconImage, SImage)
									.Visibility(EVisibility::Collapsed)
								]
							]
							+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(1.0f, 1.0f)
							[
								SNew(SBorder)
								.BorderImage(WhiteBrush)
								.BorderBackgroundColor(RanSRGB(10, 14, 20, 205))
								.Padding(FMargin(2.0f, 0.0f))
								[
									SAssignNew(PotionHotbar[i].KeyHintText, STextBlock)
									.Font(TinyFont)
									.Text(FText::FromString(QuickKeyLbl))
									.ColorAndOpacity(FSlateColor(RanSRGB(255, 240, 160, 255)))
									.ShadowOffset(FVector2D(1.0f, 1.0f))
									.ShadowColorAndOpacity(FLinearColor::Black)
								]
							]
							+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.0f, 0.0f, 2.0f, 0.0f)
							[
								SAssignNew(PotionHotbar[i].LabelText, STextBlock)
								.Font(TinyFont)
								.Text(FText::FromString(TEXT("")))
								.ColorAndOpacity(FSlateColor(RanSRGB(255, 242, 110, 255)))
								.ShadowOffset(FVector2D(1.0f, 1.0f))
								.ShadowColorAndOpacity(FLinearColor::Black)
							]
						]
					]
				]
			]
		];
	}
	// Right-end Swap / Page button on Q W E A S D Quick-Item Bar (disabled/hidden when server-synced!)
	PotionTrayRow->AddSlot().AutoWidth().Padding(2.0f, 0.0f, 0.0f, 0.0f)
	[
		SAssignNew(QuickBarSwapButtonBox, SBox).WidthOverride(18.0f).HeightOverride(36.0f)
		[
			SNew(SButton)
			.ButtonStyle(&RanButtonStyle)
			.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnQuickBarSwapClicked))
			.ToolTipText(FText::FromString(TEXT("สลับชุดไอเท็มด่วน Q-W-E-A-S-D")))
			.ContentPadding(FMargin(0.0f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT(">")))
				.ColorAndOpacity(FSlateColor(RanSRGB(245, 246, 250, 255)))
			]
		]
	];

	auto MakeSoftHudBar = [&](const FProgressBarStyle* BarStyle, TSharedPtr<SProgressBar>& OutBar, TSharedPtr<STextBlock>& OutText, const FString& InitLabel, float BarWidth, float BarHeight) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(BarWidth).HeightOverride(BarHeight)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(28, 34, 46, 165))
				.Padding(FMargin(1.0f))
				[
					SAssignNew(OutBar, SProgressBar)
					.Style(BarStyle)
					.Percent(1.0f)
					.FillColorAndOpacity(FLinearColor::White)
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SAssignNew(OutText, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(InitLabel))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
				.ShadowOffset(FVector2D(1.0f, 1.0f))
				.ShadowColorAndOpacity(FLinearColor::Black)
			]
		];
	};

	// 3. Soft-Tone Player Unit Frame (hud_soft_player_unit_frame_1024x512.png, tight 945x355 -> 288x108) + Frosted Potion Tray!
	SAssignNew(InWorldHudBox, SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).WidthOverride(288.0f).HeightOverride(108.0f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
					[
						(bSoftTheme && SoftPlayerUnitFrameBrush.IsValid())
						? StaticCastSharedRef<SWidget>(SNew(SImage).Image(SoftPlayerUnitFrameBrush.Get()))
						: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(24, 30, 42, 220)))
					]
					// Hero Class Icon inside rounded portrait frame (switches automatically by Character Class!)
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(18.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SBox).WidthOverride(68.0f).HeightOverride(68.0f)
						[
							SAssignNew(PlayerPortraitImg, SImage)
							.Image(ClassIconBrushes[1].IsValid() ? ClassIconBrushes[1].Get() : WhiteBrush)
						]
					]
					// Live HP / MP / SP bars aligned cleanly over the Soft-Tone tracks
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(106.0f, 22.0f, 0.0f, 0.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 7)[ MakeSoftHudBar(&HPBarStyle, HPBar, HPTextBlock, TEXT("100/100"), 158.0f, 17.0f) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 7)[ MakeSoftHudBar(&MPBarStyle, MPBar, MPTextBlock, TEXT("100/100"), 140.0f, 16.0f) ]
						+ SVerticalBox::Slot().AutoHeight()[ MakeSoftHudBar(&SPBarStyle, SPBar, SPTextBlock, TEXT("100/100"), 122.0f, 15.0f) ]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 2.0f, 0.0f, 1.0f)
			[
				SNew(SBox).WidthOverride(268.0f).HeightOverride(9.0f)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(RanSRGB(28, 34, 46, 185))
					.Padding(FMargin(1.0f))
					[
						SAssignNew(EXPBar, SProgressBar)
						.Style(&EXPBarStyle)
						.Percent(0.0f)
						.FillColorAndOpacity(FSlateColor(RanSRGB(240, 200, 72, 255)))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 3.0f, 0.0f, 0.0f)
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(10, 14, 22, 198))
				.Padding(FMargin(7.0f, 2.5f))
				[
					SAssignNew(GoldExpTextBlock, STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(TEXT("Gold: 0 | EXP: 0 / 0 (0.00%)")))
					.ColorAndOpacity(FSlateColor(RanSRGB(255, 232, 130, 255)))
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
				]
			]
		]
		// Horizontal Quick-Item Potion Tray (Q E R A S D) in Soft-Tone Frosted Glass Frame
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 18, 0, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage((bSoftTheme && SoftTooltipPanelBrush.IsValid()) ? SoftTooltipPanelBrush.Get() : WhiteBrush)
				.BorderBackgroundColor((bSoftTheme && SoftTooltipPanelBrush.IsValid()) ? FLinearColor(0.92f, 0.95f, 1.0f, 0.92f) : RanSRGB(20, 26, 38, 215))
				.Padding(FMargin(8.0f, 6.0f))
				[
					PotionTrayRow
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2.0f, 3.0f, 0.0f, 0.0f)
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(14, 18, 26, 185))
				.Padding(FMargin(6.0f, 2.0f))
				[
					SAssignNew(HudInfoTextBlock, STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(TEXT("Sacred Gate")))
					.ColorAndOpacity(FSlateColor(RanSRGB(255, 238, 155, 255)))
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
				]
			]
		]
	];

	// 4. Top-Center Soft-Tone Brushed-Silver Boss/Target HP Frame (hud_soft_boss_hp_bar_1024x256.png)
	SAssignNew(TargetFrameBox, SBox)
	.WidthOverride(320.0f)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 2)
		[
			SAssignNew(TargetNameTextBlock, STextBlock)
			.Font(SmallFont)
			.Text(FText::FromString(TEXT("Target")))
			.ColorAndOpacity(FSlateColor(RanSRGB(255, 236, 140, 255)))
			.ShadowOffset(FVector2D(1.0f, 1.0f))
			.ShadowColorAndOpacity(FLinearColor::Black)
			.Justification(ETextJustify::Center)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(TargetHPBox, SBox).WidthOverride(312.0f).HeightOverride(72.0f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
				[
					(bSoftTheme && SoftBossHpFrameBrush.IsValid())
					? StaticCastSharedRef<SWidget>(SNew(SImage).Image(SoftBossHpFrameBrush.Get()))
					: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(24, 28, 38, 225)))
				]
				+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Center).Padding(34.0f, 0.0f, 34.0f, 0.0f)
				[
					SNew(SBox).HeightOverride(18.0f)
					[
						SAssignNew(TargetHPBar, SProgressBar)
						.Style(&HPBarStyle)
						.Percent(1.0f)
						.FillColorAndOpacity(FLinearColor::White)
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SAssignNew(TargetHPTextBlock, STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(TEXT("HP: 100 / 100")))
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 2, 24, 0)
		[
			SAssignNew(TargetActionRow, SHorizontalBox)
			.Visibility(EVisibility::Collapsed)
		]
	];

	// 5. Authentic Bottom-Left RAN Chat Box (True-Black Translucent + 7 REAL Clickable Tabs!)
	TSharedRef<SHorizontalBox> ChatTabsRow = SNew(SHorizontalBox);
	const TCHAR* ChatTabNames[7] = { TEXT("ทั้งหมด"), TEXT("กระซิบ"), TEXT("ปาร์ตี้"), TEXT("คลับ"), TEXT("พันธมิตร"), TEXT("พื้นที่"), TEXT("ระบบ") };
	for (int32 t = 0; t < 7; ++t)
	{
		ChatTabsRow->AddSlot().FillWidth(1.0f).Padding(0.5f, 0.0f)
		[
			SAssignNew(ChatTabBorders[t], SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(t == 0 ? RanSRGB(210, 214, 220, 245) : RanSRGB(30, 32, 36, 230))
			.Padding(FMargin(0.0f))
			[
				SNew(SButton)
				.ButtonStyle(&SlotButtonStyle)
				.ButtonColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.0f))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnChatTabClicked, t))
				.ContentPadding(FMargin(2.0f, 2.0f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SAssignNew(ChatTabTexts[t], STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(ChatTabNames[t]))
					.ColorAndOpacity(FSlateColor(t == 0 ? RanSRGB(10, 10, 12, 255) : RanSRGB(220, 224, 230, 255)))
					.Justification(ETextJustify::Center)
				]
			]
		];
	}

	SAssignNew(ChatBoxPanel, SBox)
	.WidthOverride(408.0f)
	[
		SNew(SBorder)
		.BorderImage((bSoftTheme && SoftTooltipPanelBrush.IsValid()) ? SoftTooltipPanelBrush.Get() : WhiteBrush)
		.BorderBackgroundColor((bSoftTheme && SoftTooltipPanelBrush.IsValid()) ? FLinearColor(0.92f, 0.95f, 1.0f, 0.92f) : RanSRGB(18, 22, 32, 215))
		.Padding(FMargin(10.0f, 9.0f))
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(RanSRGB(14, 18, 28, 200))
			.Padding(FMargin(6.0f, 5.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)
				[
					SNew(SBox)
					.HeightOverride(118.0f)
					.Clipping(EWidgetClipping::ClipToBounds)
					[
						SAssignNew(ChatScrollBox, SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(ChatLinesBox, SVerticalBox)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.82f).Padding(0, 0, 4, 0)
					[
						SAssignNew(ChatInputBox, SEditableTextBox)
						.Font(SmallFont)
						.HintText(FText::FromString(TEXT("พิมพ์ข้อความแชทแล้วกด Enter...")))
						.OnTextCommitted(FOnTextCommitted::CreateUObject(this, &ARanPlayerController::OnChatTextCommitted))
					]
					+ SHorizontalBox::Slot().FillWidth(0.18f)
					[
						MakeRanButton(TEXT("ส่ง"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSendChatClicked), 22.0f)
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					ChatTabsRow
				]
			]
		]
	];

	// 6. Authentic Left-Edge Vertical Skill Bar (F1-F4 Page Switcher + 10 Slots [1-9, 0] + Full/Mini Toggle [Y/`])
	TSharedRef<SVerticalBox> VerticalSkillCol = SNew(SVerticalBox);
	VerticalSkillCol->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 2.0f)
	[
		SNew(SBox).WidthOverride(38.0f).HeightOverride(18.0f)
		[
			SNew(SButton)
			.ButtonStyle(&RanButtonStyle)
			.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnCycleSkillTrayPageClicked))
			.ToolTipText(FText::FromString(TEXT("สลับหน้าสกิล F1 / F2 / F3 / F4 (คลิกหรือกด F1-F4)")))
			.ContentPadding(FMargin(0.0f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SAssignNew(SkillTrayPageTextBlock, STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("F1")))
				.ColorAndOpacity(FSlateColor(RanSRGB(255, 232, 96, 255)))
				.ShadowOffset(FVector2D(1.0f, 1.0f))
				.ShadowColorAndOpacity(FLinearColor::Black)
			]
		]
	];
	for (int32 i = 0; i < 10; ++i)
	{
		const FString KeyLbl = (i == 9) ? TEXT("0") : FString::FromInt(i + 1);
		VerticalSkillCol->AddSlot().AutoHeight().Padding(0.0f, 1.0f)
		[
			SNew(SBox).WidthOverride(38.0f).HeightOverride(38.0f)
			[
				SAssignNew(SkillSlotBorders[i], SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(i == SelectedSkillSlot ? RanSRGB(245, 200, 65, 255) : RanSRGB(82, 86, 92, 230))
				.Padding(FMargin(1.0f))
				[
					SAssignNew(SkillHotbar[i].QuickCell, SRanQuickSlotCell)
					.Controller(this)
					.SlotKind(ERanQuickSlotKind::SkillQuickSlot)
					.SlotIndex(i)
					.ToolTipText(FText::FromString(FString::Printf(TEXT("ช่องทักษะ [%s] (คลิกซ้ายใช้ | คลิกขวาล้าง | ลากสลับ)"), *KeyLbl)))
					[
						SNew(SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(RanSRGB(18, 20, 24, 232))
						.Padding(FMargin(0.0f))
						[
							SNew(SOverlay)
							+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
							[
								SAssignNew(SkillHotbar[i].IconImage, SImage)
								.Visibility(EVisibility::Collapsed)
							]
							+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.0f, 0.0f, 2.0f, 0.0f)
							[
								SAssignNew(SkillHotbar[i].LabelText, STextBlock)
								.Font(TinyFont)
								.Text(FText::FromString(KeyLbl))
								.ColorAndOpacity(FSlateColor(RanSRGB(255, 245, 175, 255)))
								.ShadowOffset(FVector2D(1.0f, 1.0f))
								.ShadowColorAndOpacity(FLinearColor::Black)
							]
						]
					]
				]
			]
		];
	}
	VerticalSkillCol->AddSlot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
	[
		SNew(SBox).WidthOverride(38.0f).HeightOverride(16.0f)
		[
			SNew(SButton)
			.ButtonStyle(&RanButtonStyle)
			.OnClicked(FOnClicked::CreateLambda([this]() { ToggleSkillTrayMini(); return FReply::Handled(); }))
			.ToolTipText(FText::FromString(TEXT("ย่อแถบสกิล (กด Y หรือ `)")))
			.ContentPadding(FMargin(0.0f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("Mini"))).ColorAndOpacity(FSlateColor(RanSRGB(220, 230, 245, 255)))
			]
		]
	];

	SAssignNew(SkillTrayFullBox, SBox)
	.Visibility(bSkillTrayMini ? EVisibility::Collapsed : EVisibility::Visible)
	[
		VerticalSkillCol
	];

	SAssignNew(SkillTrayMiniBox, SBox)
	.Visibility(bSkillTrayMini ? EVisibility::Visible : EVisibility::Collapsed)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 2.0f)
		[
			SNew(SBox).WidthOverride(38.0f).HeightOverride(20.0f)
			[
				SNew(SButton)
				.ButtonStyle(&RanButtonStyle)
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnCycleSkillTrayPageClicked))
				.ToolTipText(FText::FromString(TEXT("สลับหน้าสกิล F1-F4")))
				.ContentPadding(FMargin(0.0f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SAssignNew(SkillTrayMiniPageTextBlock, STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("F%d"), ActiveSkillTrayPage + 1))).ColorAndOpacity(FSlateColor(RanSRGB(255, 232, 96, 255)))
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 2.0f)
		[
			SNew(SBox).WidthOverride(38.0f).HeightOverride(38.0f)
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(245, 200, 65, 255))
				.Padding(FMargin(1.0f))
				[
					SNew(SButton)
					.ButtonStyle(&SlotButtonStyle)
					.ButtonColorAndOpacity(FLinearColor(0.08f, 0.09f, 0.12f, 0.92f))
					.ContentPadding(FMargin(2.0f))
					.ToolTipText(FText::FromString(TEXT("สกิลที่ใช้งานอยู่ (คลิกเพื่อใช้ทักษะ)")))
					.OnClicked(FOnClicked::CreateLambda([this]() { TriggerSkillSlot(SelectedSkillSlot); return FReply::Handled(); }))
					[
						SAssignNew(SkillTrayMiniIconImage, SImage)
						.Visibility(EVisibility::Collapsed)
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).WidthOverride(38.0f).HeightOverride(20.0f)
			[
				SNew(SButton)
				.ButtonStyle(&RanButtonStyle)
				.OnClicked(FOnClicked::CreateLambda([this]() { ToggleSkillTrayMini(); return FReply::Handled(); }))
				.ToolTipText(FText::FromString(TEXT("ขยายแถบสกิลเต็ม (กด Y หรือ `)")))
				.ContentPadding(FMargin(0.0f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("Full"))).ColorAndOpacity(FSlateColor(RanSRGB(160, 230, 255, 255)))
				]
			]
		]
	];

	SAssignNew(HotbarPanelBox, SBorder)
	.BorderImage((bSoftTheme && SoftTooltipPanelBrush.IsValid()) ? SoftTooltipPanelBrush.Get() : WhiteBrush)
	.BorderBackgroundColor((bSoftTheme && SoftTooltipPanelBrush.IsValid()) ? FLinearColor(0.92f, 0.95f, 1.0f, 0.92f) : RanSRGB(18, 22, 32, 215))
	.Padding(FMargin(7.0f, 8.0f))
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ SkillTrayFullBox.ToSharedRef() ]
		+ SVerticalBox::Slot().AutoHeight()[ SkillTrayMiniBox.ToSharedRef() ]
	];

	// 6B. Authentic Client Bottom-Center 5 Feature Shortcut Dock (EXACT uifeature_shortcuts.xml: FeatureShortcutIcons-v2.png!)
	TSharedPtr<FSlateBrush> RealFeatBot     = MakeRanAtlasBrush(TEXT("featureshortcuticons-v2"),   0, 0, 64, 64, 32.0f, 32.0f);
	TSharedPtr<FSlateBrush> RealFeatGuild   = MakeRanAtlasBrush(TEXT("featureshortcuticons-v2"),  64, 0, 64, 64, 32.0f, 32.0f);
	TSharedPtr<FSlateBrush> RealFeatBoss    = MakeRanAtlasBrush(TEXT("featureshortcuticons-v2"), 128, 0, 64, 64, 32.0f, 32.0f);
	TSharedPtr<FSlateBrush> RealFeatPotion  = MakeRanAtlasBrush(TEXT("featureshortcuticons-v2"), 192, 0, 64, 64, 32.0f, 32.0f);
	TSharedPtr<FSlateBrush> RealFeatDungeon = MakeRanAtlasBrush(TEXT("featureshortcuticons-v2"), 256, 0, 64, 64, 32.0f, 32.0f);

	struct FFeatureShortcutDef { const TCHAR* Label; TSharedPtr<FSlateBrush> Icon; FOnClicked OnClick; };
	const FFeatureShortcutDef FeatureDefs[5] = {
		{ TEXT("บอท"),     RealFeatBot.IsValid()     ? RealFeatBot     : SoftIconSword,     FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleAutoBotClicked) },
		{ TEXT("กิลด์"),    RealFeatGuild.IsValid()   ? RealFeatGuild   : SoftIconClubGuild, FOnClicked::CreateUObject(this, &ARanPlayerController::OnOpenSocialWindowClicked, 2) },
		{ TEXT("บอส"),     RealFeatBoss.IsValid()    ? RealFeatBoss    : SoftIconShaman,    FOnClicked::CreateUObject(this, &ARanPlayerController::OnTyrannyJoinClicked) },
		{ TEXT("ยา"),      RealFeatPotion.IsValid()  ? RealFeatPotion  : SoftIconHpPotion,  FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleAutoPotionClicked) },
		{ TEXT("ดันเจี้ยน"), RealFeatDungeon.IsValid() ? RealFeatDungeon : SoftIconInventory, FOnClicked::CreateUObject(this, &ARanPlayerController::OnQuickWarpClicked) }
	};
	TSharedRef<SHorizontalBox> FeatureRow = SNew(SHorizontalBox);
	for (int32 f = 0; f < 5; ++f)
	{
		TSharedPtr<FSlateBrush> FeatBrush = FeatureDefs[f].Icon;
		FeatureRow->AddSlot().AutoWidth().Padding(2.0f, 0.0f)
		[
			SNew(SBox).WidthOverride(44.0f).HeightOverride(52.0f)
			[
				SNew(SButton)
				.ButtonStyle(&SlotButtonStyle)
				.OnClicked(FeatureDefs[f].OnClick)
				.ContentPadding(FMargin(2.0f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SBox).WidthOverride(32.0f).HeightOverride(32.0f)
						[
							FeatBrush.IsValid()
							? StaticCastSharedRef<SWidget>(SNew(SImage).Image(FeatBrush.Get()))
							: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(28, 30, 34, 245)))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 1.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock)
						.Font(TinyFont)
						.Text(FText::FromString(FeatureDefs[f].Label))
						.ColorAndOpacity(FSlateColor(RanSRGB(238, 240, 244, 255)))
						.ShadowOffset(FVector2D(1.0f, 1.0f))
						.ShadowColorAndOpacity(FLinearColor::Black)
					]
				]
			]
		];
	}

	SAssignNew(BottomFeatureBarBox, SBorder)
	.BorderImage((bSoftTheme && SoftTooltipPanelBrush.IsValid()) ? SoftTooltipPanelBrush.Get() : WhiteBrush)
	.BorderBackgroundColor((bSoftTheme && SoftTooltipPanelBrush.IsValid()) ? FLinearColor(0.92f, 0.95f, 1.0f, 0.92f) : RanSRGB(82, 86, 94, 235))
	.Padding(FMargin(bSoftTheme ? 5.0f : 1.0f))
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(bSoftTheme ? RanSRGB(14, 18, 28, 210) : RanSRGB(14, 16, 20, 235))
		.Padding(FMargin(4.0f, 3.0f))
		[
			FeatureRow
		]
	];

	// 6C. Soft-Tone Bottom-Right System Menu Bar (Soft-Tone 256x256 Icons + Soft Coral MENU Button!)
	struct FSoftMenuIconDef { TSharedPtr<FSlateBrush> Icon; FString Tip; FOnClicked OnClick; };
	const FSoftMenuIconDef MenuDefs[8] = {
		{ SoftIconInventory, FString::Printf(TEXT("ช่องเก็บของ [%s]"), *FRanKeySettings::GetKeyShortLabel(ERanKeyAction::Window_Inventory)),   FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleInventoryClicked) },
		{ SoftIconSword,     FString::Printf(TEXT("ข้อมูลตัวละคร [%s]"), *FRanKeySettings::GetKeyShortLabel(ERanKeyAction::Window_Character)), FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleCharacterClicked) },
		{ SoftIconShaman,    FString::Printf(TEXT("ทักษะ [%s]"), *FRanKeySettings::GetKeyShortLabel(ERanKeyAction::Window_Skill)),         FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleSkillClicked) },
		{ SoftIconClubGuild, FString::Printf(TEXT("ปาร์ตี้ [%s]"), *FRanKeySettings::GetKeyShortLabel(ERanKeyAction::Window_Party)),        FOnClicked::CreateUObject(this, &ARanPlayerController::OnOpenSocialWindowClicked, 1) },
		{ SoftIconBrawler,   FString::Printf(TEXT("คลับ [%s]"), *FRanKeySettings::GetKeyShortLabel(ERanKeyAction::Window_Club)),              FOnClicked::CreateUObject(this, &ARanPlayerController::OnOpenSocialWindowClicked, 2) },
		{ SoftIconArcher,    FString::Printf(TEXT("ภารกิจ [%s]"), *FRanKeySettings::GetKeyShortLabel(ERanKeyAction::Window_Quest)),        FOnClicked::CreateLambda([this]() { ToggleQuestWindow(); return FReply::Handled(); }) },
		{ SoftIconGunner,    FString::Printf(TEXT("แผนที่ใหญ่ [%s]"), *FRanKeySettings::GetKeyShortLabel(ERanKeyAction::Window_Map)),    FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleLargeMapClicked) },
		{ SoftIconSettings,  FString::Printf(TEXT("ตั้งค่าระบบ [%s]"), *FRanKeySettings::GetKeyShortLabel(ERanKeyAction::Window_Settings)),   FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleSettingsClicked) }
	};
	TSharedRef<SHorizontalBox> MenuIconsRow = SNew(SHorizontalBox);
	for (int32 m = 0; m < 8; ++m)
	{
		TSharedPtr<FSlateBrush> IconBrush = MenuDefs[m].Icon;
		MenuIconsRow->AddSlot().AutoWidth().Padding(2.0f, 0.0f)
		[
			SNew(SBox).WidthOverride(28.0f).HeightOverride(28.0f)
			[
				SAssignNew(BottomMenuButtons[m], SButton)
				.ButtonStyle(&SlotButtonStyle)
				.OnClicked(MenuDefs[m].OnClick)
				.ToolTipText(FText::FromString(MenuDefs[m].Tip))
				.ContentPadding(FMargin(0.0f))
				.HAlign(HAlign_Fill).VAlign(VAlign_Fill)
				[
					IconBrush.IsValid()
					? StaticCastSharedRef<SWidget>(SNew(SImage).Image(IconBrush.Get()))
					: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(30, 32, 36, 240)))
				]
			]
		];
	}
	MenuIconsRow->AddSlot().AutoWidth().Padding(4.0f, 0.0f, 0.0f, 0.0f)
	[
		SNew(SBox).WidthOverride(48.0f).HeightOverride(28.0f)
		[
			SNew(SButton)
			.ButtonStyle(&RanButtonStyle)
			.OnClicked(FOnClicked::CreateLambda([this]() {
				if (ParityWindows.IsValid()) ParityWindows->ToggleGameMenu(this);
				else ToggleSettingsWindow();
				return FReply::Handled();
			}))
			.ToolTipText(FText::FromString(TEXT("เมนูระบบ [Esc]")))
			.ContentPadding(FMargin(2.0f, 0.0f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(TEXT("MENU")))
				.ColorAndOpacity(FSlateColor(FLinearColor::White))
				.ShadowOffset(FVector2D(1.0f, 1.0f))
				.ShadowColorAndOpacity(FLinearColor::Black)
			]
		]
	];

	SAssignNew(BottomRightMenuBox, SBorder)
	.BorderImage((bSoftTheme && SoftTooltipPanelBrush.IsValid()) ? SoftTooltipPanelBrush.Get() : WhiteBrush)
	.BorderBackgroundColor((bSoftTheme && SoftTooltipPanelBrush.IsValid()) ? FLinearColor(0.92f, 0.95f, 1.0f, 0.92f) : RanSRGB(82, 86, 94, 235))
	.Padding(FMargin(bSoftTheme ? 5.0f : 1.0f))
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(bSoftTheme ? RanSRGB(14, 18, 28, 210) : RanSRGB(14, 16, 20, 235))
		.Padding(FMargin(4.0f, 3.0f))
		[
			MenuIconsRow
		]
	];

	// 7. Soft-Tone Top-Right Circular Frosted-Glass Minimap (hud_soft_minimap_frame_512x512.png!)
	SAssignNew(MinimapPanelBox, SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 0, 0, 2)
	[
		SAssignNew(MinimapTitleTextBlock, STextBlock)
		.Font(TinyFont)
		.Text(FText::FromString(TEXT("สถาบันSacredGate")))
		.ColorAndOpacity(FSlateColor(RanSRGB(248, 250, 255, 255)))
		.ShadowOffset(FVector2D(1.0f, 1.0f))
		.ShadowColorAndOpacity(FLinearColor::Black)
	]
	+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
	[
		SNew(SButton)
		.ButtonStyle(&SlotButtonStyle)
		.ButtonColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.0f))
		.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleLargeMapClicked))
		.ToolTipText(FText::FromString(TEXT("คลิกหรือกด [M] เพื่อเปิด/ปิดแผนที่ใหญ่ 2D")))
		.ContentPadding(FMargin(0.0f))
		[
			SNew(SBox).WidthOverride(136.0f).HeightOverride(136.0f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SAssignNew(MinimapWidget, SRanMinimapWidget)
				]
				+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
				[
					SoftMinimapBezelBrush.IsValid()
					? StaticCastSharedRef<SWidget>(SNew(SImage).Image(SoftMinimapBezelBrush.Get()).ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.92f)))
					: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
				]
			]
		]
	]
	+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 2, 0, 0)
	[
		SAssignNew(MinimapCoordsTextBlock, STextBlock)
		.Font(TinyFont)
		.Text(FText::FromString(TEXT("(0, 0) | [M] แผนที่ 2D")))
		.ColorAndOpacity(FSlateColor(RanSRGB(235, 238, 245, 255)))
		.ShadowOffset(FVector2D(1.0f, 1.0f))
		.ShadowColorAndOpacity(FLinearColor::Black)
	];

	// 7B. REAL Expanded 2D Sacred Gate Map Window (Toggle with [M] or Compass click — exact Set 3!)
	TSharedPtr<FSlateBrush> SacredGate2DMapBrush = MakeRanAtlasBrush(TEXT("minimap_w_school_01"), 0, 0, 1024, 1024, 300.0f, 300.0f);
	SAssignNew(LargeMapPanelBox, SBox)
	.WidthOverride(318.0f)
	.HeightOverride(346.0f)
	[
		MakeRanWindowFrame(TEXT("สถาบันSacredGate"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(4.0f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
				[
					SacredGate2DMapBrush.IsValid()
					? StaticCastSharedRef<SWidget>(SNew(SImage).Image(SacredGate2DMapBrush.Get()))
					: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(10, 12, 16, 240)))
				]
				// Live Glowing Player Position Pin on 2D Sacred Gate Map!
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
				[
					SAssignNew(LargeMapPlayerPin, SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(RanSRGB(0, 0, 0, 240))
					.Padding(FMargin(1.0f))
					[
						SNew(SBox).WidthOverride(9.0f).HeightOverride(9.0f)
						[
							SNew(SBorder)
							.BorderImage(WhiteBrush)
							.BorderBackgroundColor(RanSRGB(40, 245, 255, 255))
						]
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(6.0f)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(RanSRGB(0, 0, 0, 185))
					.Padding(FMargin(5.0f, 2.0f))
					[
						SAssignNew(LargeMapCoordsTextBlock, STextBlock)
						.Font(TinyFont)
						.Text(FText::FromString(TEXT("000, 000")))
						.ColorAndOpacity(FSlateColor(RanSRGB(255, 235, 110, 255)))
					]
				]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleLargeMapClicked)
		)
	];

	// 8. Authentic RAN Inventory Window ("ช่องเก็บของ" — 3 REAL Clickable Page Tabs 1/2/3 + 6x10 Grid)
	TSharedRef<SHorizontalBox> InvenTabsRow = SNew(SHorizontalBox);
	for (int32 p = 0; p < 3; ++p)
	{
		InvenTabsRow->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 8.0f, 0.0f)
		[
			SNew(SButton)
			.ButtonStyle(&SlotButtonStyle)
			.ButtonColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.0f))
			.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnInvenPageClicked, p))
			.ContentPadding(FMargin(4.0f, 1.0f))
			[
				SAssignNew(InvenPageTexts[p], STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(FString::Printf(TEXT("%s %d"), p == 0 ? TEXT("●") : TEXT("○"), p + 1)))
				.ColorAndOpacity(FSlateColor(RanSRGB(12, 12, 14, 255)))
			]
		];
	}
	InvenTabsRow->AddSlot().FillWidth(1.0f).HAlign(HAlign_Right).VAlign(VAlign_Center)
	[
		SNew(STextBlock)
		.Font(TinyFont)
		.Text(FText::FromString(TEXT("(คลิกไอเท็มเพื่อใช้)")))
		.ColorAndOpacity(FSlateColor(RanSRGB(40, 42, 48, 255)))
	];

	SAssignNew(InventoryPanelBox, SBox)
	.WidthOverride(288.0f)
	.HeightOverride(440.0f)
	[
		MakeRanWindowFrame(TEXT("ช่องเก็บของ [I]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(212, 215, 220, 245))
				.Padding(FMargin(6.0f, 2.0f))
				[
					InvenTabsRow
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6.0f, 6.0f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(InventoryListBox, SVerticalBox)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 0.0f, 6.0f, 4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.38f).Padding(0, 0, 2, 0)
				[
					SNew(SBox).HeightOverride(22.0f)
					[
						SNew(SButton)
						.ButtonStyle(&RanButtonStyle)
						.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnTogglePrivateMarketClicked))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SAssignNew(PrivateMarketBtnText, STextBlock)
							.Font(TinyFont)
							.Text(FText::FromString(TEXT("ตั้งแผงขาย")))
							.ColorAndOpacity(FSlateColor(RanSRGB(255, 226, 130, 255)))
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(0.31f).Padding(1, 0)
				[
					MakeRanButton(TEXT("แยก (Split)"), FOnClicked::CreateLambda([this]() {
						if (ParityWindows.IsValid())
						{
							for (const FRanInvenItemInfo& It : LocalInventory)
							{
								if (It.TurnNum > 1)
								{
									ParityWindows->OpenSplitModalForItem(this, It.PosX, It.PosY);
									return FReply::Handled();
								}
							}
							ShowSoftBanner(3, TEXT("ไม่พบไอเท็มซ้อนกัน"), TEXT("ต้องมีไอเท็มมากกว่า 1 ชิ้นเพื่อแยก"), 2.0f);
						}
						return FReply::Handled();
					}), 22.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(0.24f).Padding(2, 0, 0, 0)
				[
					MakeRanButton(TEXT("ตีบวก"), FOnClicked::CreateLambda([this]() { ToggleUpgradeWindow(); return FReply::Handled(); }), 22.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(0.26f).Padding(2, 0, 0, 0)
				[
					MakeRanButton(TEXT("จัดเรียง"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnInventorySortClicked), 22.0f)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6.0f, 0.0f, 6.0f, 6.0f)
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(78, 82, 88, 230))
				.Padding(FMargin(1.0f))
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(RanSRGB(14, 15, 18, 240))
					.Padding(FMargin(6.0f, 4.0f))
					[
						SAssignNew(InventoryGoldTextBlock, STextBlock)
						.Font(SmallFont)
						.Text(FText::FromString(TEXT("เงิน: 0 Gold")))
						.ColorAndOpacity(FSlateColor(RanSRGB(255, 225, 92, 255)))
					]
				]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleInventoryClicked)
		)
	];

	// 9. Authentic RAN 2-Column Character Info Window ("ข้อมูลตัวละคร" — Full 20 EMSLOT + Disguise C Badge + Weapon Set Switch)
	EquipSlotImages.Reset();
	for (int32 ei = 0; ei < 20; ++ei) EquipQuickCells[ei].Reset();
	auto MakeEquipSlot = [&](int32 RanSlotIdx, const FString& SlotLabel, TSharedPtr<FSlateBrush> SlotArt = nullptr) -> TSharedRef<SWidget>
	{
		TSharedPtr<SImage> ItemImg;
		TSharedPtr<SRanQuickSlotCell> QuickCell;
		TSharedRef<SWidget> CellInner = SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SlotArt.IsValid()
				? StaticCastSharedRef<SWidget>(SNew(SImage).Image(SlotArt.Get()))
				: StaticCastSharedRef<SWidget>(
					SNew(STextBlock)
					.Font(SlotLabel.Len() > 6 ? GetThaiFont(6) : TinyFont)
					.Text(FText::FromString(SlotLabel))
					.ColorAndOpacity(FSlateColor(RanSRGB(135, 142, 154, 255)))
					.Justification(ETextJustify::Center)
				)
			]
			+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
			[
				SAssignNew(ItemImg, SImage)
				.Visibility(EVisibility::Collapsed)
			];

		TSharedRef<SWidget> SlotWidget = SNew(SBox).WidthOverride(42.0f).HeightOverride(36.0f)
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(RanSRGB(78, 82, 88, 230))
			.Padding(FMargin(1.0f))
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(18, 20, 24, 235))
				.Padding(FMargin(0.0f))
				[
					SAssignNew(QuickCell, SRanQuickSlotCell)
					.Controller(this)
					.SlotKind(ERanQuickSlotKind::PutOnSlot)
					.SlotIndex(RanSlotIdx)
					.MainID(-1)
					.SubID(-1)
					.ItemName(SlotLabel)
					.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnEquipSlotClicked, RanSlotIdx))
					.OnSlotRightClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnEquipSlotClicked, RanSlotIdx))
					[
						CellInner
					]
				]
			]
		];
		if (RanSlotIdx >= 0 && RanSlotIdx < 20)
		{
			if (ItemImg.IsValid()) EquipSlotImages.Add(RanSlotIdx, ItemImg);
			EquipQuickCells[RanSlotIdx] = QuickCell;
		}
		return SlotWidget;
	};
	TSharedPtr<FSlateBrush> NeckSlotBrush  = MakeRanAtlasBrush(TEXT("interface_main"), 73,  121, 35, 35, 30.0f, 30.0f);
	TSharedPtr<FSlateBrush> EarSlotBrush   = MakeRanAtlasBrush(TEXT("interface_main"), 109, 121, 35, 35, 30.0f, 30.0f);
	TSharedPtr<FSlateBrush> Ring1SlotBrush = MakeRanAtlasBrush(TEXT("interface_main"), 145, 121, 35, 35, 30.0f, 30.0f);
	TSharedPtr<FSlateBrush> Ring2SlotBrush = MakeRanAtlasBrush(TEXT("interface_main"), 181, 121, 35, 35, 30.0f, 30.0f);

	TSharedRef<SHorizontalBox> CharTabsRow = SNew(SHorizontalBox);
	const TCHAR* CharTabNames[2] = { TEXT("พื้นฐาน"), TEXT("อื่นๆ") };
	for (int32 ct = 0; ct < 2; ++ct)
	{
		CharTabsRow->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 12.0f, 0.0f)
		[
			SNew(SButton)
			.ButtonStyle(&SlotButtonStyle)
			.ButtonColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.0f))
			.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnCharTabClicked, ct))
			.ContentPadding(FMargin(2.0f, 1.0f))
			[
				SAssignNew(CharTabTexts[ct], STextBlock)
				.Font(TinyFont)
				.Text(FText::FromString(FString::Printf(TEXT("%s %s"), ct == 0 ? TEXT("●") : TEXT("○"), CharTabNames[ct])))
				.ColorAndOpacity(FSlateColor(RanSRGB(12, 12, 14, 255)))
			]
		];
	}

	SAssignNew(CharacterPanelBox, SBox)
	.WidthOverride(508.0f)
	.HeightOverride(490.0f)
	.MinDesiredHeight(490.0f)
	[
		MakeRanWindowFrame(TEXT("ข้อมูลตัวละคร"),
			SNew(SBox).MinDesiredHeight(456.0f)
			[
			SNew(SHorizontalBox)
			// Left Column: Character Header + Full 20 EMSLOT Equipment Layout (8 + 4 + 8)
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 6.0f, 3.0f, 6.0f)
			[
				SNew(SBox).WidthOverride(264.0f).MinDesiredHeight(444.0f)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(RanSRGB(68, 72, 78, 225))
					.Padding(FMargin(1.0f))
					[
						SNew(SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(RanSRGB(18, 20, 24, 235))
						.Padding(FMargin(6.0f, 6.0f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 3)
							[
								SAssignNew(CharHeaderTextBlock, STextBlock)
								.Font(SmallFont)
								.Text(FText::FromString(TEXT("SacredGate")))
								.ColorAndOpacity(FSlateColor(RanSRGB(255, 226, 98, 255)))
								.Justification(ETextJustify::Center)
							]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 5)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 5, 0)
								[
									SNew(SBox).WidthOverride(20.0f).HeightOverride(20.0f)
									[
										SAssignNew(CharRankBadgeImage, SImage)
									]
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SAssignNew(CharRankTitleTextBlock, STextBlock)
									.Font(TinyFont)
									.Text(FText::FromString(TEXT("Beginner  •  MMR: 0")))
									.ColorAndOpacity(FSlateColor(RanSRGB(212, 232, 255, 255)))
								]
							]
							+ SVerticalBox::Slot().FillHeight(1.0f)
							[
								SNew(SBox).MinDesiredHeight(336.0f)
								[
								SNew(SHorizontalBox)
								// Left column: 8 armor/costume slots (0,1,2,3,4,14,18,19)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(0, TEXT("หมวก")) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(1, TEXT("เสื้อ")) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(2, TEXT("กางเกง")) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(3, TEXT("ถุงมือ")) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(4, TEXT("รองเท้า")) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(14, TEXT("เข็มขัด")) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(18, TEXT("ตกแต่ง")) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(19, TEXT("ปีก")) ]
								]
								// Center silhouette + Primary Weapons (5,6) + Switch Weapon Button + Secondary Weapons (11,12)
								+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(5.0f, 0.0f)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().FillHeight(1.0f).Padding(0, 2)
									[
										SNew(SBorder)
										.BorderImage(WhiteBrush)
										.BorderBackgroundColor(RanSRGB(32, 36, 42, 210))
										.HAlign(HAlign_Center).VAlign(VAlign_Center)
										[
											SNew(STextBlock)
											.Font(TinyFont)
											.Text(FText::FromString(TEXT("สถาบัน\nSacredGate")))
											.ColorAndOpacity(FSlateColor(RanSRGB(185, 195, 210, 255)))
											.Justification(ETextJustify::Center)
										]
									]
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 3, 0, 2)
									[
										SAssignNew(WeaponSetHighlightBorders[0], SBorder)
										.BorderImage(WhiteBrush)
										.BorderBackgroundColor(RanSRGB(245, 200, 75, 220))
										.Padding(FMargin(2.0f))
										[
											SNew(SHorizontalBox)
											+ SHorizontalBox::Slot().AutoWidth().Padding(1, 0)[ MakeEquipSlot(5, TEXT("อาวุธ")) ]
											+ SHorizontalBox::Slot().AutoWidth().Padding(1, 0)[ MakeEquipSlot(6, TEXT("รอง")) ]
										]
									]
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2)
									[
										SNew(SButton)
										.ButtonStyle(&RanButtonStyle)
										.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnSwitchWeaponSetClicked))
										.ToolTipText(FText::FromString(TEXT("สลับชุดอาวุธหลัก / อาวุธสำรอง")))
										.ContentPadding(FMargin(6.0f, 2.0f))
										[
											SAssignNew(SwitchWeaponBtnText, STextBlock)
											.Font(TinyFont)
											.Text(FText::FromString(TEXT("สลับอาวุธ (I)")))
											.ColorAndOpacity(FSlateColor(RanSRGB(255, 232, 145, 255)))
										]
									]
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2, 0, 0)
									[
										SAssignNew(WeaponSetHighlightBorders[1], SBorder)
										.BorderImage(WhiteBrush)
										.BorderBackgroundColor(RanSRGB(48, 54, 62, 180))
										.Padding(FMargin(2.0f))
										[
											SNew(SHorizontalBox)
											+ SHorizontalBox::Slot().AutoWidth().Padding(1, 0)[ MakeEquipSlot(11, TEXT("สำรอง")) ]
											+ SHorizontalBox::Slot().AutoWidth().Padding(1, 0)[ MakeEquipSlot(12, TEXT("รอง2")) ]
										]
									]
								]
								// Right column: 8 accessory/vehicle slots (7,8,9,10,13,15,16,17)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(7,  TEXT("สร้อย"), NeckSlotBrush) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(8,  TEXT("ข้อมือ")) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(9,  TEXT("แหวนขวา"), Ring1SlotBrush) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(10, TEXT("แหวนซ้าย"), Ring2SlotBrush) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(13, TEXT("รถ")) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(15, TEXT("ต่างหู"), EarSlotBrush) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(16, TEXT("ประดับขวา")) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ MakeEquipSlot(17, TEXT("ประดับซ้าย")) ]
								]
							]
							]
						]
					]
				]
			]
			// Right Column: Radio Tabs (พื้นฐาน / อื่นๆ) + Stats Table
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(3.0f, 6.0f, 6.0f, 6.0f)
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(68, 72, 78, 225))
				.Padding(FMargin(1.0f))
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(RanSRGB(14, 15, 18, 235))
					.Padding(FMargin(0.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SBorder)
							.BorderImage(WhiteBrush)
							.BorderBackgroundColor(RanSRGB(212, 215, 220, 245))
							.Padding(FMargin(8.0f, 3.0f))
							[
								CharTabsRow
							]
						]
						+ SVerticalBox::Slot().FillHeight(1.0f).Padding(8.0f, 6.0f)
						[
							SNew(SScrollBox)
							+ SScrollBox::Slot()
							[
								SAssignNew(CharInfoBodyTextBlock, STextBlock)
								.Font(TinyFont)
								.Text(FText::FromString(TEXT("กำลังโหลดข้อมูลตัวละคร...")))
								.AutoWrapText(true)
								.ColorAndOpacity(FSlateColor(RanSRGB(235, 238, 244, 255)))
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(4.0f, 2.0f, 4.0f, 5.0f)
						[
							SAssignNew(CharStatUpBar, SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(1.0f)[ SNew(SBox).HeightOverride(19.0f)[ SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(1.0f, 1.0f)).OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnStatUpClicked, 0))[ SNew(STextBlock).Font(GetThaiFont(7)).Text(FText::FromString(TEXT("+POW"))).ColorAndOpacity(FSlateColor(RanSRGB(235, 240, 248, 255))).Justification(ETextJustify::Center) ] ] ]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(1.0f)[ SNew(SBox).HeightOverride(19.0f)[ SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(1.0f, 1.0f)).OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnStatUpClicked, 3))[ SNew(STextBlock).Font(GetThaiFont(7)).Text(FText::FromString(TEXT("+DEX"))).ColorAndOpacity(FSlateColor(RanSRGB(235, 240, 248, 255))).Justification(ETextJustify::Center) ] ] ]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(1.0f)[ SNew(SBox).HeightOverride(19.0f)[ SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(1.0f, 1.0f)).OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnStatUpClicked, 2))[ SNew(STextBlock).Font(GetThaiFont(7)).Text(FText::FromString(TEXT("+SPI"))).ColorAndOpacity(FSlateColor(RanSRGB(235, 240, 248, 255))).Justification(ETextJustify::Center) ] ] ]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(1.0f)[ SNew(SBox).HeightOverride(19.0f)[ SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(1.0f, 1.0f)).OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnStatUpClicked, 1))[ SNew(STextBlock).Font(GetThaiFont(7)).Text(FText::FromString(TEXT("+STR"))).ColorAndOpacity(FSlateColor(RanSRGB(235, 240, 248, 255))).Justification(ETextJustify::Center) ] ] ]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(1.0f)[ SNew(SBox).HeightOverride(19.0f)[ SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(1.0f, 1.0f)).OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnStatUpClicked, 5))[ SNew(STextBlock).Font(GetThaiFont(7)).Text(FText::FromString(TEXT("+STA"))).ColorAndOpacity(FSlateColor(RanSRGB(235, 240, 248, 255))).Justification(ETextJustify::Center) ] ] ]
						]
					]
				]
			]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleCharacterClicked)
		)
	];

	// 9B. Authentic RAN Social / Utility Window (Party / Club / Quest / Friend — exact Set 2 style!)
	SAssignNew(SocialPanelBox, SBox)
	.WidthOverride(330.0f)
	.HeightOverride(310.0f)
	[
		MakeRanWindowFrame(TEXT("หน้าต่างระบบ"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(212, 215, 220, 245))
				.Padding(FMargin(8.0f, 3.0f))
				[
					SAssignNew(SocialTitleTextBlock, STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(TEXT("ปาร์ตี้")))
					.ColorAndOpacity(FSlateColor(RanSRGB(12, 12, 14, 255)))
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(10.0f, 8.0f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(SocialBodyTextBlock, STextBlock)
					.Font(SmallFont)
					.Text(FText::FromString(TEXT("ยังไม่ได้เข้าร่วมปาร์ตี้")))
					.AutoWrapText(true)
					.ColorAndOpacity(FSlateColor(RanSRGB(230, 235, 242, 255)))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 0.0f, 8.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SAssignNew(SocialActionsBox, SHorizontalBox)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(SBox).WidthOverride(64.0f)
					[
						MakeRanButton(TEXT("ปิด"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnCloseSocialWindowClicked), 20.0f)
					]
				]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnCloseSocialWindowClicked)
		)
	];

	// 10. Authentic RAN Skill Window ("ทักษะ" — 4 REAL Clickable Category Tabs!)
	const TCHAR* SkillTabLabels[4] = { TEXT("ทักษะหลัก"), TEXT("เวทย์"), TEXT("เสริม"), TEXT("อื่นๆ") };
	TSharedRef<SHorizontalBox> SkillTabsRow = SNew(SHorizontalBox);
	for (int32 st = 0; st < 4; ++st)
	{
		SkillTabsRow->AddSlot().FillWidth(0.25f)
		[
			SAssignNew(SkillTabBorders[st], SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(st == 0 ? RanSRGB(212, 215, 220, 245) : RanSRGB(36, 38, 42, 235))
			.Padding(FMargin(0.0f))
			[
				SNew(SButton)
				.ButtonStyle(&SlotButtonStyle)
				.ButtonColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.0f))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnSkillTabClicked, st))
				.ContentPadding(FMargin(4.0f, 3.0f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SAssignNew(SkillTabTexts[st], STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(SkillTabLabels[st]))
					.ColorAndOpacity(FSlateColor(st == 0 ? RanSRGB(12, 12, 14, 255) : RanSRGB(218, 222, 228, 255)))
					.Justification(ETextJustify::Center)
				]
			]
		];
	}

	SAssignNew(SkillPanelBox, SBox)
	.WidthOverride(408.0f)
	.HeightOverride(396.0f)
	[
		MakeRanWindowFrame(TEXT("ทักษะ"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SkillTabsRow
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(8.0f, 8.0f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(SkillListBox, SVerticalBox)
				]
			]
			// Authentic RAN Skill Points Footer (bottom-right, exact Set 3!)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(8.0f, 0.0f, 8.0f, 6.0f)
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(68, 72, 78, 225))
				.Padding(FMargin(1.0f))
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(RanSRGB(28, 30, 34, 240))
					.Padding(FMargin(10.0f, 3.0f))
					[
						SAssignNew(SkillPointFooterTextBlock, STextBlock)
						.Font(TinyFont)
						.Text(FText::FromString(TEXT("แต้มสกิลคงเหลือ: 0")))
						.ColorAndOpacity(FSlateColor(RanSRGB(240, 242, 246, 255)))
					]
				]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleSkillClicked)
		)
	];

	// 11. Soft-Tone Animated Alert Banner & Seal Badge Overlay (04_alerts_banners_badges)
	SAssignNew(SoftBannerBox, SBox)
	.WidthOverride(376.0f)
	.HeightOverride(138.0f)
	.Visibility(EVisibility::Collapsed)
	[
		SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
		[
			SAssignNew(SoftBannerBgImage, SImage)
			.Image(SoftBannerBrushes[2].IsValid() ? SoftBannerBrushes[2].Get() : WhiteBrush)
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(34.0f, 22.0f, 34.0f, 12.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SBox).WidthOverride(34.0f).HeightOverride(34.0f)
				[
					SAssignNew(SoftBannerBadgeImage, SImage)
					.Image(SoftBadgeBrushes[2].IsValid() ? SoftBadgeBrushes[2].Get() : WhiteBrush)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(SoftBannerTitleText, STextBlock)
					.Font(BodyFont)
					.Text(FText::FromString(TEXT("ยินดีต้อนรับสู่ UEZEST")))
					.ColorAndOpacity(FSlateColor(RanSRGB(34, 46, 72, 255)))
					.ShadowOffset(FVector2D(0.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.75f))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f, 0.0f, 0.0f)
				[
					SAssignNew(SoftBannerSubText, STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(TEXT("RAN Online Next-Gen UE5 Client")))
					.ColorAndOpacity(FSlateColor(RanSRGB(62, 76, 102, 255)))
				]
			]
		]
	];

	// 12. Soft-Tone 9-Frame Animated VFX Overlay (03_vfx_sequences)
	SAssignNew(SoftVfxBox, SBox)
	.WidthOverride(220.0f)
	.HeightOverride(220.0f)
	.Visibility(EVisibility::Collapsed)
	[
		SAssignNew(SoftVfxImage, SImage)
	];

	// 13. Clean 4-Tab Game Settings [O] (Graphics & Display, Audio, Visual Style, Key Setting) + Gated DevTools Tab
	auto MakeCheckboxRow = [&](const FString& Label, TSharedPtr<SImage>& OutImg, bool bInitChecked, FOnClicked OnClick) -> TSharedRef<SWidget>
	{
		TSharedPtr<FSlateBrush> InitBrush = bInitChecked ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		return SNew(SButton)
			.ButtonStyle(&SlotButtonStyle)
			.ButtonColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.0f))
			.OnClicked(OnClick)
			.ContentPadding(FMargin(4.0f, 3.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
				[
					SNew(SBox).WidthOverride(20.0f).HeightOverride(20.0f)
					[
						SAssignNew(OutImg, SImage)
						.Image(InitBrush.IsValid() ? InitBrush.Get() : WhiteBrush)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Font(SmallFont)
					.Text(FText::FromString(Label))
					.ColorAndOpacity(FSlateColor(RanSRGB(238, 244, 252, 255)))
				]
			];
	};

	BuildQuickTravelMapList();
	TSharedRef<SScrollBox> AllMapsScrollBox = SNew(SScrollBox);
	for (int32 Idx = 0; Idx < QuickTravelMaps.Num(); Idx += 2)
	{
		const FRanQuickTravelEntry& LeftEntry = QuickTravelMaps[Idx];
		const FString LeftText = (LeftEntry.MainID >= 0)
			? FString::Printf(TEXT("[%d] %s"), LeftEntry.MainID, *LeftEntry.Label)
			: LeftEntry.Label;

		TSharedRef<SHorizontalBox> RowBox = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 2, 0)
			[
				MakeRanButton(LeftText, FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWarpQuickTravelClicked, Idx), 21.0f)
			];

		if (Idx + 1 < QuickTravelMaps.Num())
		{
			const FRanQuickTravelEntry& RightEntry = QuickTravelMaps[Idx + 1];
			const FString RightText = (RightEntry.MainID >= 0)
				? FString::Printf(TEXT("[%d] %s"), RightEntry.MainID, *RightEntry.Label)
				: RightEntry.Label;
			RowBox->AddSlot().FillWidth(0.5f).Padding(2, 0, 0, 0)
			[
				MakeRanButton(RightText, FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWarpQuickTravelClicked, Idx + 1), 21.0f)
			];
		}
		else
		{
			RowBox->AddSlot().FillWidth(0.5f).Padding(2, 0, 0, 0)[ SNullWidget::NullWidget ];
		}

		AllMapsScrollBox->AddSlot().Padding(0, 1)
		[
			RowBox
		];
	}

	const bool bShowDevTab = IsDevToolsEnabled();
	const int32 TabCount = bShowDevTab ? 5 : 4;
	static const TCHAR* SettingsTabLabels[5] = {
		TEXT("กราฟิก"),
		TEXT("เสียง"),
		TEXT("ภาพ/เอฟเฟค"),
		TEXT("คีย์ลัด"),
		TEXT("DevTools")
	};
	TSharedRef<SHorizontalBox> SettingsTabsRow = SNew(SHorizontalBox);
	for (int32 st = 0; st < 5; ++st)
	{
		if (st == 4 && !bShowDevTab)
		{
			SettingsTabBorders[st].Reset();
			SettingsTabTexts[st].Reset();
			continue;
		}
		SettingsTabsRow->AddSlot().FillWidth(1.0f / static_cast<float>(TabCount)).Padding(1.0f, 0.0f)
		[
			SAssignNew(SettingsTabBorders[st], SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(ActiveSettingsTab == st ? RanSRGB(212, 215, 220, 245) : RanSRGB(36, 40, 48, 235))
			[
				SNew(SButton)
				.ButtonStyle(&SlotButtonStyle)
				.ButtonColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.0f))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsTabClicked, st))
				.ContentPadding(FMargin(3.0f, 4.0f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SAssignNew(SettingsTabTexts[st], STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(SettingsTabLabels[st]))
					.ColorAndOpacity(FSlateColor(ActiveSettingsTab == st ? RanSRGB(14, 14, 18, 255) : RanSRGB(220, 224, 230, 255)))
					.Justification(ETextJustify::Center)
				]
			]
		];
	}

	// Tab 0: Graphics & Display
	SAssignNew(SettingsTabPages[0], SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 6, 8, 2)
	[
		SNew(STextBlock).Font(TinyFont)
		.Text(FText::FromString(FString::Printf(TEXT("RHI ที่ใช้งาน: %s (เปลี่ยน DX11 / DX12 ได้ที่ Launcher)"), *FRanGraphicsOptimizer::GetActiveRHILabel())))
		.ColorAndOpacity(FSlateColor(RanSRGB(145, 225, 255, 255)))
		.AutoWrapText(true)
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
	[
		SAssignNew(GraphicsStatusTextBlock, STextBlock)
		.Font(TinyFont)
		.Text(FText::FromString(TEXT("Quality: High | 1280x720 | Windowed | VSync: Off | FPS: Max")))
		.ColorAndOpacity(FSlateColor(RanSRGB(210, 220, 235, 255)))
		.AutoWrapText(true)
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 6, 8, 2)
	[
		SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ระดับคุณภาพกราฟิก (Quality Preset):")))
		.ColorAndOpacity(FSlateColor(RanSRGB(255, 224, 140, 255)))
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.25f).Padding(0, 0, 2, 0)
		[
			SAssignNew(QualityPresetBorders[0], SBorder).Padding(FMargin(2.0f)).BorderImage(WhiteBrush)
			.BorderBackgroundColor(ActiveGraphicsQuality == 0 ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160))
			[ MakeRanButton(TEXT("Low"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsGraphicsQualityClicked, 0), 22.0f) ]
		]
		+ SHorizontalBox::Slot().FillWidth(0.25f).Padding(2, 0)
		[
			SAssignNew(QualityPresetBorders[1], SBorder).Padding(FMargin(2.0f)).BorderImage(WhiteBrush)
			.BorderBackgroundColor(ActiveGraphicsQuality == 1 ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160))
			[ MakeRanButton(TEXT("Medium"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsGraphicsQualityClicked, 1), 22.0f) ]
		]
		+ SHorizontalBox::Slot().FillWidth(0.25f).Padding(2, 0)
		[
			SAssignNew(QualityPresetBorders[2], SBorder).Padding(FMargin(2.0f)).BorderImage(WhiteBrush)
			.BorderBackgroundColor(ActiveGraphicsQuality == 2 ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160))
			[ MakeRanButton(TEXT("High"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsGraphicsQualityClicked, 2), 22.0f) ]
		]
		+ SHorizontalBox::Slot().FillWidth(0.25f).Padding(2, 0, 0, 0)
		[
			SAssignNew(QualityPresetBorders[3], SBorder).Padding(FMargin(2.0f)).BorderImage(WhiteBrush)
			.BorderBackgroundColor(ActiveGraphicsQuality == 3 ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160))
			[ MakeRanButton(TEXT("Epic"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsGraphicsQualityClicked, 3), 22.0f) ]
		]
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 6, 8, 2)
	[
		SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ความละเอียดหน้าจอ (Resolution):")))
		.ColorAndOpacity(FSlateColor(RanSRGB(255, 224, 140, 255)))
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.333f).Padding(0, 0, 2, 0)
		[ MakeRanButton(TEXT("1280x720"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsResolutionClicked, 1280, 720), 22.0f) ]
		+ SHorizontalBox::Slot().FillWidth(0.333f).Padding(2, 0)
		[ MakeRanButton(TEXT("1600x900"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsResolutionClicked, 1600, 900), 22.0f) ]
		+ SHorizontalBox::Slot().FillWidth(0.334f).Padding(2, 0, 0, 0)
		[ MakeRanButton(TEXT("1920x1080"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsResolutionClicked, 1920, 1080), 22.0f) ]
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 4, 8, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 2, 0)
		[ MakeRanButton(TEXT("Windowed / Fullscreen"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsToggleFullscreenClicked), 22.0f) ]
		+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(2, 0, 0, 0)
		[ MakeRanButton(TEXT("สลับ VSync"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsToggleVSyncClicked), 22.0f) ]
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 6, 8, 2)
	[
		SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("จำกัดเฟรมเรต (FPS Limit):")))
		.ColorAndOpacity(FSlateColor(RanSRGB(255, 224, 140, 255)))
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.333f).Padding(0, 0, 2, 0)
		[ MakeRanButton(TEXT("FPS: 60"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsFpsCapClicked, 60), 22.0f) ]
		+ SHorizontalBox::Slot().FillWidth(0.333f).Padding(2, 0)
		[ MakeRanButton(TEXT("FPS: 120"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsFpsCapClicked, 120), 22.0f) ]
		+ SHorizontalBox::Slot().FillWidth(0.334f).Padding(2, 0, 0, 0)
		[ MakeRanButton(TEXT("FPS: Max"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsFpsCapClicked, 0), 22.0f) ]
	];

	// Tab 1: Audio (Live BGM + SFX sliders + Mute All)
	SAssignNew(SettingsTabPages[1], SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(10, 10, 10, 2)
	[
		SAssignNew(BgmVolumeLabel, STextBlock).Font(SmallFont)
		.Text(FText::FromString(FString::Printf(TEXT("ระดับเสียงเพลงประกอบ (BGM): %d%%"), FMath::RoundToInt(FRanVfxAudioManager::GetBGMVolume() * 100.0f))))
		.ColorAndOpacity(FSlateColor(RanSRGB(255, 228, 140, 255)))
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(10, 2, 10, 8)
	[
		SAssignNew(BgmVolumeSlider, SSlider)
		.Value(FRanVfxAudioManager::GetBGMVolume())
		.OnValueChanged_Lambda([this](float NewVal) {
			FRanVfxAudioManager::SetBGMVolume(this, NewVal);
			if (BgmVolumeLabel.IsValid())
			{
				BgmVolumeLabel->SetText(FText::FromString(FString::Printf(TEXT("ระดับเสียงเพลงประกอบ (BGM): %d%%"), FMath::RoundToInt(FRanVfxAudioManager::GetBGMVolume() * 100.0f))));
			}
		})
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(10, 4, 10, 2)
	[
		SAssignNew(SfxVolumeLabel, STextBlock).Font(SmallFont)
		.Text(FText::FromString(FString::Printf(TEXT("ระดับเสียงเอฟเฟค (SFX): %d%%"), FMath::RoundToInt(FRanVfxAudioManager::GetSFXVolume() * 100.0f))))
		.ColorAndOpacity(FSlateColor(RanSRGB(160, 232, 255, 255)))
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(10, 2, 10, 10)
	[
		SAssignNew(SfxVolumeSlider, SSlider)
		.Value(FRanVfxAudioManager::GetSFXVolume())
		.OnValueChanged_Lambda([this](float NewVal) {
			FRanVfxAudioManager::SetSFXVolume(NewVal);
			if (SfxVolumeLabel.IsValid())
			{
				SfxVolumeLabel->SetText(FText::FromString(FString::Printf(TEXT("ระดับเสียงเอฟเฟค (SFX): %d%%"), FMath::RoundToInt(FRanVfxAudioManager::GetSFXVolume() * 100.0f))));
			}
		})
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(10, 4)
	[
		MakeCheckboxRow(TEXT("ปิดเสียงทั้งหมด (Mute All Audio)"), AudioMuteCheckboxImg, bAudioMuted,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleAudioMuteClicked))
	];

	// Tab 2: Visual Style (Style #3 & Gameplay Assists)
	SAssignNew(SettingsTabPages[2], SScrollBox)
	+ SScrollBox::Slot()
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 6, 8, 2)
		[
			SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("บรรยากาศแสง (Lighting Mood):")))
			.ColorAndOpacity(FSlateColor(RanSRGB(255, 224, 140, 255)))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.33f).Padding(0, 0, 2, 0)
			[
				SAssignNew(LightingMoodBorders[0], SBorder).Padding(FMargin(2.0f)).BorderImage(WhiteBrush)
				.BorderBackgroundColor(LightingMood == 0 ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160))
				[ MakeRanButton(TEXT("กลางวัน (Day)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectLightingMoodClicked, 0), 22.0f) ]
			]
			+ SHorizontalBox::Slot().FillWidth(0.34f).Padding(2, 0)
			[
				SAssignNew(LightingMoodBorders[1], SBorder).Padding(FMargin(2.0f)).BorderImage(WhiteBrush)
				.BorderBackgroundColor(LightingMood == 1 ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160))
				[ MakeRanButton(TEXT("ยามเย็น (Golden)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectLightingMoodClicked, 1), 22.0f) ]
			]
			+ SHorizontalBox::Slot().FillWidth(0.33f).Padding(2, 0, 0, 0)
			[
				SAssignNew(LightingMoodBorders[2], SBorder).Padding(FMargin(2.0f)).BorderImage(WhiteBrush)
				.BorderBackgroundColor(LightingMood == 2 ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160))
				[ MakeRanButton(TEXT("กลางคืน (Night)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectLightingMoodClicked, 2), 22.0f) ]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			MakeCheckboxRow(TEXT("ฝนตก & ถนนเปียกสะท้อนแสง (Weather Rain)"), WeatherRainCheckboxImg, bWeatherRainEnabled,
				FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleWeatherRainClicked))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			MakeCheckboxRow(TEXT("เมฆปริมาตร & เงาเมฆ (Volumetric Clouds)"), CloudShadowsCheckboxImg, bCloudShadowsEnabled,
				FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleCloudShadowsClicked))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			MakeCheckboxRow(TEXT("หญ้า 3D & พุ่มไม้ริมทาง (3D Grass & Foliage)"), GrassFoliageCheckboxImg, bGrassFoliageEnabled,
				FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleGrassFoliageClicked))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			MakeCheckboxRow(TEXT("ถนนเปียก & แสงสะท้อน PBR (Wet Road & Normals)"), WetRoadPbrCheckboxImg, bWetRoadPbrEnabled,
				FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleWetRoadPbrClicked))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			MakeCheckboxRow(TEXT("วงเวทเรืองแสง & ประกาย 3D (Magic Circle & Sparks)"), MagicCircleVfxCheckboxImg, bMagicCircleVfxEnabled,
				FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleMagicCircleVfxClicked))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			MakeCheckboxRow(TEXT("ลำแสงแดด & หมอกปริมาตร (Volumetric Sun Shafts)"), VolumetricSunCheckboxImg, bVolumetricSunEnabled,
				FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleVolumetricSunClicked))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			MakeCheckboxRow(TEXT("แสงขอบตัวละคร & Soft DoF (Character Rim & DoF)"), CharRimAndDofCheckboxImg, bCharRimAndDofEnabled,
				FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleCharRimAndDofClicked))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			MakeCheckboxRow(TEXT("กล้องสั่นเมื่อคริติคอล (Crit Camera Shake)"), CombatShakeCheckboxImg, bCombatShakeEnabled,
				FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleCombatShakeClicked))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			MakeCheckboxRow(TEXT("Auto-Potion อัตโนมัติ (HP < 55%)"), AutoPotCheckboxImg, bAutoPotionEnabled,
				FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleAutoPotionClicked))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			MakeRanButton(TEXT("ตั้งค่า AutoPotion ขั้นสูง (HP/MP/SP)"), FOnClicked::CreateLambda([this]() {
				if (PhaseGWindows.IsValid()) PhaseGWindows->ToggleAutoPotionWindow(this);
				return FReply::Handled();
			}), 22.0f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
		[
			MakeCheckboxRow(TEXT("โจมตีอัตโนมัติต่อเนื่อง (Auto-Attack)"), AutoAtkCheckboxImg, bAutoAttackActive,
				FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleAutoAttackSettingClicked))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 6, 8, 2)
		[
			SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ธีมหน้าต่าง UI (UI Theme — สลับใช้งานทันที):")))
			.ColorAndOpacity(FSlateColor(RanSRGB(255, 224, 140, 255)))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 2, 8, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 2, 0)
			[
				SAssignNew(UiThemeBorders[0], SBorder).Padding(FMargin(2.0f)).BorderImage(WhiteBrush)
				.BorderBackgroundColor(UiThemeMode == 0 ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160))
				[ MakeRanButton(TEXT("Classic RAN"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectUiThemeClicked, 0), 22.0f) ]
			]
			+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(2, 0, 0, 0)
			[
				SAssignNew(UiThemeBorders[1], SBorder).Padding(FMargin(2.0f)).BorderImage(WhiteBrush)
				.BorderBackgroundColor(UiThemeMode == 1 ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160))
				[ MakeRanButton(TEXT("Soft Translucent"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSelectUiThemeClicked, 1), 22.0f) ]
			]
		]
	];

	// Tab 3: Key Setting (Full FRanKeySettings editor + conflict check + Quick-Cast toggle)
	SAssignNew(SettingsTabPages[3], SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 6, 8, 2)
	[
		MakeCheckboxRow(TEXT("ร่ายสกิลทันทีเมื่อกด 1-9/0 (Quick-Cast) [ปิด = เลือกแล้วคลิกขวาตาม PC]"), SkillQuickCastCheckboxImg, bSkillQuickCast,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleSkillQuickCastClicked))
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 4, 8, 2)
	[
		SAssignNew(KeyBindingConflictText, STextBlock).Font(TinyFont)
		.Text(FText::FromString(TEXT("คลิกปุ่มคีย์ลัดด้านล่างแล้วกดปุ่มใหม่ที่ต้องการ (Esc เพื่อยกเลิก)")))
		.ColorAndOpacity(FSlateColor(RanSRGB(175, 225, 255, 255)))
		.AutoWrapText(true)
	]
	+ SVerticalBox::Slot().FillHeight(1.0f).Padding(8, 4)
	[
		SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(16, 20, 28, 210)).Padding(FMargin(4.0f))
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(KeyBindingsListBox, SVerticalBox)
			]
		]
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 2, 8, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 3, 0)
		[
			MakeRanButton(TEXT("รีเซ็ตค่าเริ่มต้น (Reset Defaults)"), FOnClicked::CreateLambda([this]() {
				bWaitingKeyCapture = false;
				FRanKeySettings::ResetDefaults();
				FRanKeySettings::Save();
				if (KeyBindingConflictText.IsValid())
				{
					KeyBindingConflictText->SetText(FText::FromString(TEXT("รีเซ็ตปุ่มลัดทั้งหมดเป็นค่าเริ่มต้นแล้ว")));
				}
				RefreshKeyBindingsUI();
				RefreshHelpWindowUI();
				RefreshHotbarUI();
				return FReply::Handled();
			}), 22.0f)
		]
		+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3, 0, 0, 0)
		[
			MakeRanButton(TEXT("บันทึก (Save)"), FOnClicked::CreateLambda([this]() {
				FRanKeySettings::Save();
				if (KeyBindingConflictText.IsValid())
				{
					KeyBindingConflictText->SetText(FText::FromString(TEXT("บันทึกการตั้งค่าปุ่มลัดเรียบร้อยแล้ว")));
				}
				RefreshHelpWindowUI();
				RefreshHotbarUI();
				return FReply::Handled();
			}), 22.0f)
		]
	];

	// Tab 4: DevTools (STRICTLY gated to IsDevToolsEnabled())
	if (bShowDevTab)
	{
		SAssignNew(SettingsTabPages[4], SScrollBox)
		+ SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 6, 8, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("DevTools: วาร์ปแผนที่หลัก 8 แห่ง:")))
				.ColorAndOpacity(FSlateColor(RanSRGB(255, 224, 140, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 3, 0)
				[ MakeRanButton(TEXT("สถาบัน Sacred Gate"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWarpMapClicked, 2), 22.0f) ]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3, 0, 0, 0)
				[ MakeRanButton(TEXT("สถาบัน Mystic Peak"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWarpMapClicked, 5), 22.0f) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 3, 0)
				[ MakeRanButton(TEXT("สถาบัน Phoenix"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWarpMapClicked, 8), 22.0f) ]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3, 0, 0, 0)
				[ MakeRanButton(TEXT("ตลาดปลอดภาษี"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWarpMapClicked, 22), 22.0f) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 3, 0)
				[ MakeRanButton(TEXT("สนาม Sacred Gate"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWarpMapClicked, 3), 22.0f) ]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3, 0, 0, 0)
				[ MakeRanButton(TEXT("สนาม Mystic Peak"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWarpMapClicked, 6), 22.0f) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 3, 0)
				[ MakeRanButton(TEXT("สนาม Phoenix"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWarpMapClicked, 9), 22.0f) ]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(3, 0, 0, 0)
				[ MakeRanButton(TEXT("คุกบอส Prison"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWarpMapClicked, 33), 22.0f) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 6, 8, 2)
			[
				SNew(STextBlock).Font(TinyFont)
				.Text(FText::FromString(FString::Printf(TEXT("DevTools: วาร์ปทุกแผนที่ (%d แผนที่ | F8 สลับ):"), QuickTravelMaps.Num())))
				.ColorAndOpacity(FSlateColor(RanSRGB(255, 210, 115, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
				[ MakeRanButton(TEXT("◀ ก่อนหน้า"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsStepQuickTravelClicked, -1), 22.0f) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).HAlign(HAlign_Center)
				[
					SAssignNew(QuickTravelCurrentText, STextBlock)
					.Font(TinyFont)
					.Text(FText::FromString(FString::Printf(TEXT("1/%d สถาบัน Sacred Gate"), QuickTravelMaps.Num())))
					.ColorAndOpacity(FSlateColor(RanSRGB(230, 240, 255, 255)))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
				[ MakeRanButton(TEXT("ถัดไป ▶"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsStepQuickTravelClicked, 1), 22.0f) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 2, 8, 4)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
				.BorderBackgroundColor(RanSRGB(16, 22, 34, 180)).Padding(FMargin(4.0f))
				[
					SNew(SBox).HeightOverride(140.0f)[ AllMapsScrollBox ]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 6, 8, 2)
			[
				SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("Weapon Aura Preview:")))
				.ColorAndOpacity(FSlateColor(RanSRGB(140, 232, 255, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.14f).Padding(0, 0, 2, 0)
				[ MakeRanButton(TEXT("+0"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWeaponAuraClicked, 0), 22.0f) ]
				+ SHorizontalBox::Slot().FillWidth(0.20f).Padding(2, 0)
				[ MakeRanButton(TEXT("+7 ฟ้า"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWeaponAuraClicked, 7), 22.0f) ]
				+ SHorizontalBox::Slot().FillWidth(0.21f).Padding(2, 0)
				[ MakeRanButton(TEXT("+9 ทอง"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWeaponAuraClicked, 9), 22.0f) ]
				+ SHorizontalBox::Slot().FillWidth(0.22f).Padding(2, 0)
				[ MakeRanButton(TEXT("+11 ม่วง"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWeaponAuraClicked, 11), 22.0f) ]
				+ SHorizontalBox::Slot().FillWidth(0.23f).Padding(2, 0, 0, 0)
				[ MakeRanButton(TEXT("+15 สุริยะ"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsWeaponAuraClicked, 15), 22.0f) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 6)
			[
				SNew(SBox).HeightOverride(22.0f)
				[
					SNew(SButton)
					.ButtonStyle(&SoftGoldButtonStyle)
					.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnSettingsTestVfxClicked))
					.HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(SmallFont).Text(FText::FromString(TEXT("ทดสอบแบนเนอร์ & เอฟเฟค Soft-Tone")))
						.ColorAndOpacity(FSlateColor(bSoftTheme ? RanSRGB(36, 30, 18, 255) : RanSRGB(255, 232, 140, 255)))
					]
				]
			]
		];
	}
	else
	{
		SettingsTabPages[4].Reset();
	}

	SAssignNew(SettingsPanelBox, SBox)
	.WidthOverride(430.0f)
	.HeightOverride(480.0f)
	[
		MakeRanWindowFrame(TEXT("ตั้งค่าเกม (Game Settings) [O]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SettingsTabsRow ]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[ SettingsTabPages[0].ToSharedRef() ]
				+ SOverlay::Slot()[ SettingsTabPages[1].ToSharedRef() ]
				+ SOverlay::Slot()[ SettingsTabPages[2].ToSharedRef() ]
				+ SOverlay::Slot()[ SettingsTabPages[3].ToSharedRef() ]
				+ SOverlay::Slot()[ SettingsTabPages[4].IsValid() ? SettingsTabPages[4].ToSharedRef() : SNullWidget::NullWidget ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4, 8, 8)
			[
				MakeRanButton(TEXT("ปิด (Close)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleSettingsClicked), 24.0f)
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleSettingsClicked)
		)
	];

	// 13d. HELP_WINDOW [H] (Controls Guide & Live Key Bindings)
	SAssignNew(HelpWindowBox, SBox)
	.WidthOverride(360.0f)
	.HeightOverride(410.0f)
	[
		MakeRanWindowFrame(TEXT("คู่มือการเล่น & คีย์ลัด (Help) [H]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(8.0f, 6.0f)
			[
				SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(16, 20, 28, 210)).Padding(FMargin(6.0f))
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(HelpWindowListBox, SVerticalBox)
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 2.0f, 8.0f, 8.0f)
			[
				MakeRanButton(TEXT("ปิด (Close)"), FOnClicked::CreateLambda([this]() { ToggleHelpWindow(); return FReply::Handled(); }), 24.0f)
			],
			true,
			FOnClicked::CreateLambda([this]() { ToggleHelpWindow(); return FReply::Handled(); })
		)
	];

	// 13e. CHATMACRO_WINDOW [J] (Alt+1 .. Alt+9 Editable Macros)
	TSharedRef<SVerticalBox> MacroRowsCol = SNew(SVerticalBox);
	for (int32 m = 0; m < 9; ++m)
	{
		MacroRowsCol->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
			[
				SNew(SBox).WidthOverride(42.0f)
				[
					SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FString::Printf(TEXT("Alt+%d"), m + 1)))
					.ColorAndOpacity(FSlateColor(RanSRGB(255, 224, 130, 255)))
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
			[
				SAssignNew(ChatMacroInputs[m], SEditableTextBox)
				.Font(TinyFont)
				.Text(FText::FromString(FRanChatMacroSettings::GetMacro(m)))
				.HintText(FText::FromString(TEXT("ข้อความมาโคร...")))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(44.0f)
				[
					MakeRanButton(TEXT("ส่ง"), FOnClicked::CreateLambda([this, m]() {
						if (ChatMacroInputs[m].IsValid())
						{
							FRanChatMacroSettings::SetMacro(m, ChatMacroInputs[m]->GetText().ToString());
							FRanChatMacroSettings::Save();
						}
						SendChatMacro(m);
						return FReply::Handled();
					}), 20.0f)
				]
			]
		];
	}

	SAssignNew(ChatMacroWindowBox, SBox)
	.WidthOverride(350.0f)
	.HeightOverride(340.0f)
	[
		MakeRanWindowFrame(TEXT("มาโครแชท (Chat Macro) [J]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(8.0f, 6.0f)
			[
				SNew(SScrollBox) + SScrollBox::Slot()[ MacroRowsCol ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 2.0f, 8.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.55f).Padding(0, 0, 4, 0)
				[
					MakeRanButton(TEXT("บันทึกมาโคร (Save)"), FOnClicked::CreateLambda([this]() {
						for (int32 m = 0; m < 9; ++m)
						{
							if (ChatMacroInputs[m].IsValid())
							{
								FRanChatMacroSettings::SetMacro(m, ChatMacroInputs[m]->GetText().ToString());
							}
						}
						FRanChatMacroSettings::Save();
						ShowSoftBanner(0, TEXT("บันทึกมาโครแชทแล้ว"), TEXT("กด Alt+1 ถึง Alt+9 เพื่อส่งข้อความด่วน"), 2.2f);
						return FReply::Handled();
					}), 24.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(4, 0, 0, 0)
				[
					MakeRanButton(TEXT("ปิด (Close)"), FOnClicked::CreateLambda([this]() { ToggleChatMacroWindow(); return FReply::Handled(); }), 24.0f)
				]
			],
			true,
			FOnClicked::CreateLambda([this]() { ToggleChatMacroWindow(); return FReply::Handled(); })
		)
	];

	// 13f. VEHICLE_WINDOW [N]
	SAssignNew(VehicleWindowBox, SBox)
	.WidthOverride(300.0f)
	[
		MakeRanWindowFrame(TEXT("พาหนะ (Vehicle) [N]"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 8.0f)
			[
				SAssignNew(VehicleInfoText, STextBlock).Font(TinyFont)
				.Text(FText::FromString(TEXT("สถานะพาหนะ: ยังไม่ได้สวมใส่")))
				.ColorAndOpacity(FSlateColor(RanSRGB(230, 238, 248, 255)))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 2.0f, 10.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.6f).Padding(0, 0, 4, 0)
				[
					MakeRanButton(TEXT("ขึ้น / ลงพาหนะ [V]"), FOnClicked::CreateLambda([this]() {
						if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
						{
							RanChar->ToggleVehicle(-1);
							if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendActiveVehicle(RanChar->IsVehicleMounted());
							}
							PlayRanSfx(TEXT("SFX_Ran_Warp"), 0.55f);
							RefreshVehicleWindowUI();
						}
						return FReply::Handled();
					}), 24.0f)
				]
				+ SHorizontalBox::Slot().FillWidth(0.4f).Padding(4, 0, 0, 0)
				[
					MakeRanButton(TEXT("ปิด"), FOnClicked::CreateLambda([this]() { ToggleVehicleWindow(); return FReply::Handled(); }), 24.0f)
				]
			],
			true,
			FOnClicked::CreateLambda([this]() { ToggleVehicleWindow(); return FReply::Handled(); })
		)
	];

	// 13g. Floating P2P Context Menu (Shift+LMB or clean RMB on player)
	SAssignNew(P2PContextMenuBox, SBox)
	.WidthOverride(176.0f)
	.Visibility(EVisibility::Collapsed)
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(RanSRGB(92, 104, 128, 245))
		.Padding(FMargin(1.0f))
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(RanSRGB(16, 20, 28, 244))
			.Padding(FMargin(6.0f, 6.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(2, 0, 2, 4)
				[
					SAssignNew(P2PContextHeaderText, STextBlock).Font(TinyFont)
					.Text(FText::FromString(TEXT("ผู้เล่น")))
					.ColorAndOpacity(FSlateColor(RanSRGB(255, 224, 128, 255)))
					.Justification(ETextJustify::Center)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1)
				[
					MakeRanButton(TEXT("แลกเปลี่ยน (Trade)"), FOnClicked::CreateLambda([this]() {
						const int32 TargetIdCopy = P2PTargetGaeaID;
						const FString TargetNmCopy = P2PTargetName;
						CloseP2PContextMenu();
						if (TargetIdCopy >= 0)
						{
							if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendTradeRequest(TargetIdCopy);
								ActiveTradePartnerGaeaID = TargetIdCopy;
								ActiveTradePartnerName = TargetNmCopy;
							}
						}
						return FReply::Handled();
					}), 21.0f)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1)
				[
					MakeRanButton(TEXT("ชวนปาร์ตี้ (Party Invite)"), FOnClicked::CreateLambda([this]() {
						const int32 TargetIdCopy = P2PTargetGaeaID;
						CloseP2PContextMenu();
						if (TargetIdCopy >= 0)
						{
							if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendPartyInvite(TargetIdCopy);
							}
						}
						return FReply::Handled();
					}), 21.0f)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1)
				[
					MakeRanButton(TEXT("กระซิบ (Whisper)"), FOnClicked::CreateLambda([this]() {
						const FString TargetNmCopy = P2PTargetName;
						CloseP2PContextMenu();
						if (!TargetNmCopy.IsEmpty() && ChatInputBox.IsValid())
						{
							ChatInputBox->SetText(FText::FromString(FString::Printf(TEXT("/w %s "), *TargetNmCopy)));
							if (FSlateApplication::IsInitialized())
							{
								FSlateApplication::Get().SetKeyboardFocus(ChatInputBox, EFocusCause::SetDirectly);
							}
						}
						return FReply::Handled();
					}), 21.0f)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1)
				[
					MakeRanButton(TEXT("ท้าประลอง (Duel)"), FOnClicked::CreateLambda([this]() {
						const int32 TargetIdCopy = P2PTargetGaeaID;
						CloseP2PContextMenu();
						if (TargetIdCopy >= 0)
						{
							if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendConfrontRequest(TargetIdCopy);
							}
						}
						return FReply::Handled();
					}), 21.0f)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1)
				[
					MakeRanButton(TEXT("ดูอุปกรณ์ (Inspect)"), FOnClicked::CreateLambda([this]() {
						const int32 TargetIdCopy = P2PTargetGaeaID;
						CloseP2PContextMenu();
						if (TargetIdCopy >= 0)
						{
							if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendInspectCharacter(static_cast<uint32>(TargetIdCopy));
							}
						}
						return FReply::Handled();
					}), 21.0f)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1)
				[
					MakeRanButton(TEXT("เพิ่มเพื่อน (Add Friend)"), FOnClicked::CreateLambda([this]() {
						const FString TargetNmCopy = P2PTargetName;
						CloseP2PContextMenu();
						if (!TargetNmCopy.IsEmpty())
						{
							if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendFriendAdd(TargetNmCopy);
								AppendChatLine(FString::Printf(TEXT("[Friend] ส่งคำขอเป็นเพื่อนไปยัง %s แล้ว"), *TargetNmCopy), 6);
							}
						}
						return FReply::Handled();
					}), 21.0f)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1)
				[
					MakeRanButton(TEXT("ชวนเข้าคลับ (Club Invite)"), FOnClicked::CreateLambda([this]() {
						const int32 TargetIdCopy = P2PTargetGaeaID;
						CloseP2PContextMenu();
						if (TargetIdCopy >= 0)
						{
							if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
							{
								Net->SendClubInvite(TargetIdCopy);
							}
						}
						return FReply::Handled();
					}), 21.0f)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)
				[
					MakeRanButton(TEXT("ยกเลิก"), FOnClicked::CreateLambda([this]() { CloseP2PContextMenu(); return FReply::Handled(); }), 20.0f)
				]
			]
		]
	];

	// 13b. Phase K: Soft-Tone [L] Storage / Locker Window (24-Slot 6x4 Grid + Request Storage)
	TSharedRef<SVerticalBox> StorageGridBox = SNew(SVerticalBox);
	for (int32 r = 0; r < 4; ++r)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 c = 0; c < 6; ++c)
		{
			const int32 SlotNum = r * 6 + c + 1;
			Row->AddSlot().AutoWidth().Padding(2.0f)
			[
				SNew(SBox).WidthOverride(38.0f).HeightOverride(38.0f)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(RanSRGB(78, 86, 102, 235))
					.Padding(FMargin(1.0f))
					[
						SNew(SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(RanSRGB(20, 24, 34, 235))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Font(TinyFont)
							.Text(FText::FromString(FString::Printf(TEXT("%d"), SlotNum)))
							.ColorAndOpacity(FSlateColor(RanSRGB(110, 120, 140, 180)))
						]
					]
				]
			];
		}
		StorageGridBox->AddSlot().AutoHeight()[ Row ];
	}

	SAssignNew(StoragePanelBox, SBox)
	.WidthOverride(280.0f)
	.HeightOverride(280.0f)
	[
		MakeRanWindowFrame(TEXT("คลังเก็บของ"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.0f).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(6.0f)
			[
				StorageGridBox
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f, 8.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.65f).Padding(0, 0, 3, 0)
				[
					SNew(SBox).HeightOverride(24.0f)
					[
						SNew(SButton)
						.ButtonStyle(&SoftGoldButtonStyle)
						.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnRequestStorageClicked))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ขอเปิดคลัง (Request Storage)")))
							.ColorAndOpacity(FSlateColor(bSoftTheme ? RanSRGB(36, 30, 18, 255) : RanSRGB(255, 232, 140, 255)))
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(0.35f).Padding(3, 0, 0, 0)
				[
					MakeRanButton(TEXT("ปิด"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleStorageClicked), 24.0f)
				]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleStorageClicked)
		)
	];

	// 13c. Phase K: Incoming Player Trade Accept/Decline Dialog
	SAssignNew(TradeDialogBox, SBox)
	.WidthOverride(310.0f)
	.HeightOverride(132.0f)
	[
		MakeRanWindowFrame(TEXT("คำขอแลกเปลี่ยน (Trade)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(10.0f, 8.0f)
			[
				SAssignNew(TradeDialogTextBlock, STextBlock)
				.Font(SmallFont)
				.AutoWrapText(true)
				.Text(FText::FromString(TEXT("ผู้เล่นขอแลกเปลี่ยนไอเท็มกับคุณ")))
				.ColorAndOpacity(FSlateColor(RanSRGB(238, 244, 252, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f, 8.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.34f).Padding(0, 0, 2, 0)
				[
					SNew(SBox).HeightOverride(24.0f)
					[
						SNew(SButton)
						.ButtonStyle(&SoftGoldButtonStyle)
						.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeAcceptClicked))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ยอมรับ")))
							.ColorAndOpacity(FSlateColor(bSoftTheme ? RanSRGB(36, 30, 18, 255) : RanSRGB(255, 232, 140, 255)))
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(0.33f).Padding(2, 0)
				[
					SNew(SBox).HeightOverride(24.0f)
					[
						SNew(SButton)
						.ButtonStyle(&SoftCoralButtonStyle)
						.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeDeclineClicked))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Font(TinyFont).Text(FText::FromString(TEXT("ปฏิเสธ")))
							.ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(0.33f).Padding(2, 0, 0, 0)
				[
					MakeRanButton(TEXT("ยกเลิก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeCancelClicked), 24.0f)
				]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeDeclineClicked)
		)
	];

	// 14. Soft-Tone Multi-Item NPC Shop Window (Buy/Sell Grid)
	struct FShopSlotDef { int32 X; int32 Y; const TCHAR* Name; };
	const FShopSlotDef ShopItems[8] = {
		{ 0, 0, TEXT("ยาฟื้น HP เล็ก") },   { 1, 0, TEXT("ยาฟื้น HP กลาง") },
		{ 2, 0, TEXT("ยาฟื้น HP ใหญ่") },  { 3, 0, TEXT("ยาฟื้น MP เล็ก") },
		{ 0, 1, TEXT("ยาฟื้น MP กลาง") },  { 1, 1, TEXT("ยาฟื้น SP") },
		{ 2, 1, TEXT("ใบวาร์ปกลับสถาบัน") }, { 3, 1, TEXT("ไอเท็มพิเศษช่อง 8") }
	};
	TSharedRef<SVerticalBox> ShopGridBox = SNew(SVerticalBox);
	for (int32 r = 0; r < 8; r += 2)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 c = 0; c < 2; ++c)
		{
			const FShopSlotDef& Def = ShopItems[r + c];
			Row->AddSlot().FillWidth(0.5f).Padding(3.0f)
			[
				SNew(SBox).HeightOverride(34.0f)
				[
					SNew(SButton)
					.ButtonStyle(&RanButtonStyle)
					.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnShopBuySlotClicked, Def.X, Def.Y, FString(Def.Name)))
					.HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Font(TinyFont)
						.Text(FText::FromString(FString::Printf(TEXT("ซื้อ: %s"), Def.Name)))
						.ColorAndOpacity(FSlateColor(FLinearColor::White))
						.ShadowOffset(FVector2D(1.0f, 1.0f))
						.ShadowColorAndOpacity(FLinearColor::Black)
					]
				]
			];
		}
		ShopGridBox->AddSlot().AutoHeight()[ Row ];
	}

	SAssignNew(ShopPanelBox, SBox)
	.WidthOverride(340.0f)
	.HeightOverride(280.0f)
	[
		MakeRanWindowFrame(TEXT("ร้านค้า NPC (Shop)"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 6, 8, 4)
			[
				SAssignNew(ShopTitleTextBlock, STextBlock)
				.Font(SmallFont)
				.Text(FText::FromString(TEXT("คลิกสินค้าที่ต้องการเพื่อซื้อจาก NPC เป้าหมาย")))
				.ColorAndOpacity(FSlateColor(RanSRGB(255, 236, 145, 255)))
			]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6, 2)
			[
				ShopGridBox
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4, 8, 8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.55f).Padding(0, 0, 4, 0)
				[
					SNew(SBox).HeightOverride(24.0f)
					[
						SNew(SButton)
						.ButtonStyle(&SoftGoldButtonStyle)
						.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnNpcQuickSellClicked))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Font(SmallFont).Text(FText::FromString(TEXT("ขายของให้ NPC"))).ColorAndOpacity(FSlateColor(bSoftTheme ? RanSRGB(36, 30, 18, 255) : RanSRGB(255, 232, 140, 255)))
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(4, 0, 0, 0)
				[
					MakeRanButton(TEXT("ปิดร้านค้า"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleShopClicked), 24.0f)
				]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleShopClicked)
		)
	];

	SAssignNew(RootOverlay, SOverlay)
	.Visibility(EVisibility::SelfHitTestInvisible)
	// Full-screen Real RAN Backdrops for Login & Character Select
	+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)[ LoginBackdropBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)[ CharSelectBackdropBox.ToSharedRef() ]
	// Out-of-game Jet-Black Letterbox Bars (Phase 0 & 1)
	+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Top)[ LobbyTopBarBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Bottom)[ LobbyBottomBarBox.ToSharedRef() ]
	// Phase 0: Centered Login + Virtual Keyboard
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ LoginPanelBox.ToSharedRef() ]
	// Phase 1: Right-Side Vertical Character Select Panel + Character Creation Modal
	+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.0f, 60.0f, 16.0f, 56.0f)[ CharSelectPanelBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ CharCreatePanelBox.ToSharedRef() ]
	// Phase 2: Soft-Tone In-Game HUD Placement
	+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(6.0f, 6.0f, 0.0f, 0.0f)[ InWorldHudBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(6.0f, 154.0f, 0.0f, 0.0f)[ HotbarPanelBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.0f, 38.0f, 0.0f, 0.0f)[ TargetFrameBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.0f, 6.0f, 10.0f, 0.0f)[ MinimapPanelBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.0f, 24.0f, 150.0f, 0.0f)[ LargeMapPanelBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(6.0f, 0.0f, 0.0f, 6.0f)[ ChatBoxPanel.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.0f, 0.0f, 0.0f, 6.0f)[ BottomFeatureBarBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.0f, 0.0f, 6.0f, 6.0f)[ BottomRightMenuBox.ToSharedRef() ]
	// Phase 2 Floating Windows (Inventory, Character Info, Skills, Social — zero-overlap core1 bounds at 1280x720 & 1920x1080)
	+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.0f, 62.0f, 16.0f, 0.0f)[ InventoryPanelBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(64.0f, 0.0f, 0.0f, 22.0f)[ CharacterPanelBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(72.0f, 0.0f, 0.0f, 22.0f)[ SkillPanelBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(120.0f, 0.0f, 0.0f, 0.0f)[ SocialPanelBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ SettingsPanelBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ HelpWindowBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ ChatMacroWindowBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ VehicleWindowBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)[ P2PContextMenuBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.0f, 0.0f, 220.0f, 0.0f)[ StoragePanelBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.0f, 155.0f, 0.0f, 0.0f)[ TradeDialogBox.ToSharedRef() ]
	// Phase D: Soft-Tone Animated Alert Banner (Upper-Center) & 9-Frame VFX Flipbook Overlay
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.0f, 78.0f, 0.0f, 0.0f)[ SoftBannerBox.ToSharedRef() ]
	+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ SoftVfxBox.ToSharedRef() ];

	// Phase B (v4.4.0) M2B: Drop / Reset / Teleport Modals + Strictly HitTestInvisible FloatingHoldItemBox
	SAssignNew(DropConfirmModalBox, SBox)
	.WidthOverride(330.0f)
	.Visibility(EVisibility::Collapsed)
	[
		MakeRanWindowFrame(TEXT("ยืนยันการทิ้งไอเท็ม"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 10.0f)
			[
				SAssignNew(DropConfirmTextBlock, STextBlock)
				.Font(SmallFont)
				.AutoWrapText(true)
				.Text(FText::FromString(TEXT("ต้องการทิ้งไอเท็มลงพื้นใช่หรือไม่?")))
				.ColorAndOpacity(FSlateColor(RanSRGB(245, 232, 185, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 4.0f, 10.0f, 10.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)[ MakeRanButton(TEXT("ตกลง (ทิ้งลงพื้น)"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnDropConfirmYesClicked), 26.0f) ]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(4, 0, 0, 0)[ MakeRanButton(TEXT("ยกเลิก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnDropConfirmNoClicked), 26.0f) ]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnDropConfirmNoClicked))
	];

	SAssignNew(ResetConfirmModalBox, SBox)
	.WidthOverride(330.0f)
	.Visibility(EVisibility::Collapsed)
	[
		MakeRanWindowFrame(TEXT("ยืนยันการใช้ไอเท็มรีเซ็ต"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 10.0f)
			[
				SAssignNew(ResetConfirmTextBlock, STextBlock)
				.Font(SmallFont)
				.AutoWrapText(true)
				.Text(FText::FromString(TEXT("ต้องการใช้งานไอเท็มรีเซ็ตสเตตัส / สกิลใช่หรือไม่?")))
				.ColorAndOpacity(FSlateColor(RanSRGB(255, 225, 165, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 4.0f, 10.0f, 10.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)[ MakeRanButton(TEXT("ยืนยันใช้งาน"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnResetConfirmYesClicked), 26.0f) ]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(4, 0, 0, 0)[ MakeRanButton(TEXT("ยกเลิก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnResetConfirmNoClicked), 26.0f) ]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnResetConfirmNoClicked))
	];

	SAssignNew(TeleportConfirmModalBox, SBox)
	.WidthOverride(330.0f)
	.Visibility(EVisibility::Collapsed)
	[
		MakeRanWindowFrame(TEXT("ยืนยันการใช้การ์ดวาร์ป"),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 10.0f)
			[
				SAssignNew(TeleportConfirmTextBlock, STextBlock)
				.Font(SmallFont)
				.AutoWrapText(true)
				.Text(FText::FromString(TEXT("ต้องการใช้การ์ดวาร์ปทันทีใช่หรือไม่?")))
				.ColorAndOpacity(FSlateColor(RanSRGB(180, 232, 255, 255)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(10.0f, 4.0f, 10.0f, 10.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)[ MakeRanButton(TEXT("วาร์ปทันที"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTeleportConfirmYesClicked), 26.0f) ]
				+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(4, 0, 0, 0)[ MakeRanButton(TEXT("ยกเลิก"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnTeleportConfirmNoClicked), 26.0f) ]
			],
			true,
			FOnClicked::CreateUObject(this, &ARanPlayerController::OnTeleportConfirmNoClicked))
	];

	SAssignNew(FloatingHoldItemBox, SBox)
	.WidthOverride(36.0f)
	.HeightOverride(36.0f)
	.Visibility(EVisibility::Collapsed)
	[
		SNew(SBorder)
		.Visibility(EVisibility::HitTestInvisible)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(RanSRGB(255, 215, 85, 240))
		.Padding(FMargin(1.0f))
		[
			SNew(SBorder)
			.Visibility(EVisibility::HitTestInvisible)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(RanSRGB(16, 20, 28, 225))
			.Padding(FMargin(0.0f))
			[
				SNew(SOverlay)
				.Visibility(EVisibility::HitTestInvisible)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SAssignNew(FloatingHoldFallbackText, STextBlock)
					.Visibility(EVisibility::HitTestInvisible)
					.Font(TinyFont)
					.Text(FText::GetEmpty())
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
				+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
				[
					SAssignNew(FloatingHoldItemImage, SImage)
					.Visibility(EVisibility::HitTestInvisible)
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(2.0f, 1.0f))
				[
					SAssignNew(FloatingHoldTurnText, STextBlock)
					.Visibility(EVisibility::HitTestInvisible)
					.Font(TinyFont)
					.Text(FText::GetEmpty())
					.ColorAndOpacity(FSlateColor(RanSRGB(255, 242, 120, 255)))
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
				]
			]
		]
	];

	// Phases R-X: Tyranny HUD, NPC Dialog, Quest [T], Upgrade [U], Item Mall / Market Search [B]
	BuildPhaseRXWindows(RootOverlay);
	FRanParityWindows::PhaseBTestMockCallback = [](ARanPlayerController* C) { if (C) C->SetupPhaseBTestMockUI(); };

	if (RootOverlay.IsValid())
	{
		TSharedRef<SOverlay> RootOv = StaticCastSharedRef<SOverlay>(RootOverlay.ToSharedRef());
		RootOv->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ DropConfirmModalBox.ToSharedRef() ];
		RootOv->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ ResetConfirmModalBox.ToSharedRef() ];
		RootOv->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[ TeleportConfirmModalBox.ToSharedRef() ];
		RootOv->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top)[ FloatingHoldItemBox.ToSharedRef() ];
	}

	// Milestone 2 (Pillar 7): Minimal Compact Photo Mode Slate Strip [F9]
	{
		auto MakePhotoBtn = [&](const FString& Label, FOnClicked OnClick, float MinW = 46.0f) -> TSharedRef<SWidget>
		{
			return SNew(SBox)
			.MinDesiredWidth(MinW)
			[
				SNew(SButton)
				.ButtonStyle(&RanButtonStyle)
				.OnClicked(OnClick)
				.ContentPadding(FMargin(7.0f, 3.0f))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Font(SmallFont)
					.Text(FText::FromString(Label))
					.ColorAndOpacity(FSlateColor(RanSRGB(245, 240, 222, 255)))
					.Justification(ETextJustify::Center)
				]
			];
		};

		SAssignNew(PhotoModePanelBox, SBox)
		.Visibility(EVisibility::Collapsed)
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(RanSRGB(212, 168, 56, 220))
			.Padding(FMargin(1.5f))
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(RanSRGB(12, 16, 24, 215))
				.Padding(FMargin(12.0f, 7.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 5.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 10.0f, 0.0f)
						[
							SNew(STextBlock)
							.Font(SmallFont)
							.Text(FText::FromString(TEXT("PHOTO MODE [F9]")))
							.ColorAndOpacity(FSlateColor(RanSRGB(242, 200, 82, 255)))
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
						[
							SAssignNew(PhotoModeStatusText, STextBlock)
							.Font(TinyFont)
							.Text(FText::FromString(TEXT("Zoom: 380cm | DoF: f/2.8 | Focal: 320cm")))
							.ColorAndOpacity(FSlateColor(RanSRGB(205, 220, 238, 255)))
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[ MakePhotoBtn(TEXT("Zoom -"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPhotoModeZoomStepClicked, 65.0f), 54.0f) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[ MakePhotoBtn(TEXT("Zoom +"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPhotoModeZoomStepClicked, -65.0f), 54.0f) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePhotoBtn(TEXT("f/1.8"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPhotoModeApertureClicked, 1.8f), 44.0f) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePhotoBtn(TEXT("f/2.8"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPhotoModeApertureClicked, 2.8f), 44.0f) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePhotoBtn(TEXT("f/5.6"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPhotoModeApertureClicked, 5.6f), 44.0f) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[ MakePhotoBtn(TEXT("DoF Off"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPhotoModeApertureClicked, 0.0f), 54.0f) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 3, 0)[ MakePhotoBtn(TEXT("Focus -"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPhotoModeFocalStepClicked, -60.0f), 56.0f) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[ MakePhotoBtn(TEXT("Focus +"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPhotoModeFocalStepClicked, 60.0f), 56.0f) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
						[
							SNew(SButton)
							.ButtonStyle(&RanButtonStyle)
							.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnPhotoModeMoodCycleClicked))
							.ContentPadding(FMargin(8.0f, 3.0f))
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							[
								SAssignNew(PhotoModeMoodBtnText, STextBlock)
								.Font(SmallFont)
								.Text(FText::FromString(TEXT("Mood [N]: Day")))
								.ColorAndOpacity(FSlateColor(RanSRGB(255, 226, 130, 255)))
							]
						]
						+ SHorizontalBox::Slot().AutoWidth()[ MakePhotoBtn(TEXT("Exit [Esc]"), FOnClicked::CreateUObject(this, &ARanPlayerController::OnPhotoModeExitClicked), 68.0f) ]
					]
				]
			]
		];

		StaticCastSharedRef<SOverlay>(RootOverlay.ToSharedRef())->AddSlot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Bottom)
			.Padding(0.0f, 0.0f, 0.0f, 14.0f)
			[
				PhotoModePanelBox.ToSharedRef()
			];
	}

	GEngine->GameViewport->AddViewportWidgetContent(RootOverlay.ToSharedRef(), 100);
	OnSettingsTabClicked(ActiveSettingsTab);
	RefreshKeyBindingsUI();
	RefreshAudioSettingsUI();
	RefreshHelpWindowUI();
	RefreshVehicleWindowUI();
}
#ifdef _MSC_VER
#pragma warning(pop)
#endif

void ARanPlayerController::RebuildSlateUI()
{
	if (!GEngine || !GEngine->GameViewport)
	{
		return;
	}

	auto ReadTextSafe = [](const TSharedPtr<SEditableTextBox>& Box, FString& OutStr, bool& bOutHad)
	{
		if (Box.IsValid())
		{
			OutStr = Box->GetText().ToString();
			bOutHad = true;
		}
	};
	auto RestoreTextSafe = [](const TSharedPtr<SEditableTextBox>& Box, const FString& Str, bool bHad)
	{
		if (bHad && Box.IsValid())
		{
			Box->SetText(FText::FromString(Str));
		}
	};

	FString SavedIp, SavedPort, SavedUser, SavedPass, SavedChatInput, SavedNewCharName;
	FString SavedPMarketTitle, SavedPMarketPrice, SavedTradeGold, SavedLockerGold, SavedClubNotice, SavedMarketSearch, SavedClubNick, SavedClubAlliance;
	bool bIp = false, bPort = false, bUser = false, bPass = false, bChat = false, bNewChar = false;
	bool bPMTitle = false, bPMPrice = false, bTradeG = false, bLockerG = false, bClubN = false, bMSearch = false, bClubNick = false, bClubAlly = false;

	ReadTextSafe(IpEditBox, SavedIp, bIp);
	ReadTextSafe(PortEditBox, SavedPort, bPort);
	ReadTextSafe(UserEditBox, SavedUser, bUser);
	ReadTextSafe(PassEditBox, SavedPass, bPass);
	ReadTextSafe(ChatInputBox, SavedChatInput, bChat);
	ReadTextSafe(NewCharNameBox, SavedNewCharName, bNewChar);
	ReadTextSafe(PMarketTitleInputBox, SavedPMarketTitle, bPMTitle);
	ReadTextSafe(PMarketPriceInputBox, SavedPMarketPrice, bPMPrice);
	ReadTextSafe(TradeGoldInputBox, SavedTradeGold, bTradeG);
	ReadTextSafe(LockerGoldInputBox, SavedLockerGold, bLockerG);
	ReadTextSafe(ClubNoticeInputBox, SavedClubNotice, bClubN);
	ReadTextSafe(MarketSearchBox, SavedMarketSearch, bMSearch);
	ReadTextSafe(ClubNickInputBox, SavedClubNick, bClubNick);
	ReadTextSafe(ClubAllianceInviteInputBox, SavedClubAlliance, bClubAlly);

	ClearHoldAndModalsUI();
	if (RootOverlay.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(RootOverlay.ToSharedRef());
		RootOverlay.Reset();
	}

	BuildSlateUI();

	RestoreTextSafe(IpEditBox, SavedIp, bIp);
	RestoreTextSafe(PortEditBox, SavedPort, bPort);
	RestoreTextSafe(UserEditBox, SavedUser, bUser);
	RestoreTextSafe(PassEditBox, SavedPass, bPass);
	RestoreTextSafe(ChatInputBox, SavedChatInput, bChat);
	RestoreTextSafe(NewCharNameBox, SavedNewCharName, bNewChar);
	RestoreTextSafe(PMarketTitleInputBox, SavedPMarketTitle, bPMTitle);
	RestoreTextSafe(PMarketPriceInputBox, SavedPMarketPrice, bPMPrice);
	RestoreTextSafe(TradeGoldInputBox, SavedTradeGold, bTradeG);
	RestoreTextSafe(LockerGoldInputBox, SavedLockerGold, bLockerG);
	RestoreTextSafe(ClubNoticeInputBox, SavedClubNotice, bClubN);
	RestoreTextSafe(MarketSearchBox, SavedMarketSearch, bMSearch);
	RestoreTextSafe(ClubNickInputBox, SavedClubNick, bClubNick);
	RestoreTextSafe(ClubAllianceInviteInputBox, SavedClubAlliance, bClubAlly);

	if (StatusTextBlock.IsValid())
	{
		StatusTextBlock->SetText(FText::FromString(CurrentStatus));
	}

	if (UIPhase == 1 && AvailableCharacterIds.Num() > 0)
	{
		HandleCharacterIdsReceived(AvailableCharacterIds);
	}
	if (bCharCreateOpen)
	{
		RefreshCharCreateUI();
	}

	RefreshUIState();
	RefreshVitalsHUD();
	RefreshTargetHUD();
	RefreshHotbarUI();
	RefreshChatDisplay();
	RefreshTabVisuals();
	RefreshSettingsUI();
	UpdateMinimap();

	if (bInventoryOpen) RefreshInventoryUI();
	if (bCharacterOpen) RefreshCharacterUI();
	if (ParityWindows.IsValid())
	{
		ParityWindows->RefreshCharacterWindow(this);
		ParityWindows->RefreshInventoryExtras(this);
	}
	if (bSkillWindowOpen) RefreshSkillWindowUI();
	if (ActiveSocialMode > 0) RefreshSocialWindowUI();
	RefreshPhase3EconomyUI();
	RefreshPartyOverlayHUD();

	if (ParityWindows.IsValid())
	{
		if (bLargeMapOpen) ParityWindows->RefreshWorldMapWindow(this, true);
		if (bQuestWindowOpen) ParityWindows->RefreshQuestWindow(this);
		if (bItemBankOpen) ParityWindows->RefreshItemBankWindow(this);
		if (bUpgradeWindowOpen) ParityWindows->RefreshUpgradeWindow(this);
	}
	if (bHelpWindowOpen) RefreshHelpWindowUI();
	if (bChatMacroWindowOpen) RefreshChatMacroUI();
	if (bVehicleWindowOpen) RefreshVehicleWindowUI();
	if (WarAndPetHelper.IsValid())
	{
		WarAndPetHelper->RefreshVisibility(this);
	}
}

void ARanPlayerController::RefreshUIState()
{
	const bool bLobby = (UIPhase == 0 || UIPhase == 1);
	// Keep 2D backdrops collapsed so the live 3D UE5 Lumen Sacred Gate Campus & RAN Character shine behind Login/Lobby UI!
	if (LoginBackdropBox.IsValid()) LoginBackdropBox->SetVisibility(EVisibility::Collapsed);
	if (CharSelectBackdropBox.IsValid()) CharSelectBackdropBox->SetVisibility(EVisibility::Collapsed);
	if (LobbyTopBarBox.IsValid()) LobbyTopBarBox->SetVisibility(bLobby ? EVisibility::Visible : EVisibility::Collapsed);
	if (LobbyBottomBarBox.IsValid()) LobbyBottomBarBox->SetVisibility(bLobby ? EVisibility::Visible : EVisibility::Collapsed);
	if (LobbyHeaderTextBlock.IsValid())
	{
		LobbyHeaderTextBlock->SetText(FText::FromString(UIPhase == 0 ? TEXT("< เข้าสู่ระบบ >") : TEXT("< เลือกตัวละคร >")));
	}

	if (LoginPanelBox.IsValid()) LoginPanelBox->SetVisibility(UIPhase == 0 ? EVisibility::Visible : EVisibility::Collapsed);
	if (CharSelectPanelBox.IsValid()) CharSelectPanelBox->SetVisibility(UIPhase == 1 ? EVisibility::Visible : EVisibility::Collapsed);
	if (CharCreatePanelBox.IsValid()) CharCreatePanelBox->SetVisibility((UIPhase == 1 && bCharCreateOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (InWorldHudBox.IsValid()) InWorldHudBox->SetVisibility(UIPhase == 2 ? EVisibility::Visible : EVisibility::Collapsed);
	if (MinimapPanelBox.IsValid()) MinimapPanelBox->SetVisibility(UIPhase == 2 ? EVisibility::Visible : EVisibility::Collapsed);
	if (LargeMapPanelBox.IsValid()) LargeMapPanelBox->SetVisibility(EVisibility::Collapsed); // Replaced by Step 7 Parity WorldMapWindowBox
	if (HotbarPanelBox.IsValid()) HotbarPanelBox->SetVisibility(UIPhase == 2 ? EVisibility::Visible : EVisibility::Collapsed);
	if (SkillTrayFullBox.IsValid()) SkillTrayFullBox->SetVisibility((UIPhase == 2 && !bSkillTrayMini) ? EVisibility::Visible : EVisibility::Collapsed);
	if (SkillTrayMiniBox.IsValid()) SkillTrayMiniBox->SetVisibility((UIPhase == 2 && bSkillTrayMini) ? EVisibility::Visible : EVisibility::Collapsed);
	if (BottomFeatureBarBox.IsValid()) BottomFeatureBarBox->SetVisibility((UIPhase == 2 && IsDevToolsEnabled()) ? EVisibility::Visible : EVisibility::Collapsed);
	if (BottomRightMenuBox.IsValid()) BottomRightMenuBox->SetVisibility(UIPhase == 2 ? EVisibility::Visible : EVisibility::Collapsed);
	if (ChatBoxPanel.IsValid()) ChatBoxPanel->SetVisibility(UIPhase == 2 ? EVisibility::Visible : EVisibility::Collapsed);
	if (InventoryPanelBox.IsValid()) InventoryPanelBox->SetVisibility((UIPhase == 2 && bInventoryOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (CharacterPanelBox.IsValid()) CharacterPanelBox->SetVisibility((UIPhase == 2 && bCharacterOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (SkillPanelBox.IsValid()) SkillPanelBox->SetVisibility((UIPhase == 2 && bSkillWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (SocialPanelBox.IsValid()) SocialPanelBox->SetVisibility((UIPhase == 2 && ActiveSocialMode > 0) ? EVisibility::Visible : EVisibility::Collapsed);
	if (SettingsPanelBox.IsValid()) SettingsPanelBox->SetVisibility((UIPhase == 2 && bSettingsOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (HelpWindowBox.IsValid()) HelpWindowBox->SetVisibility((UIPhase == 2 && bHelpWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ChatMacroWindowBox.IsValid()) ChatMacroWindowBox->SetVisibility((UIPhase == 2 && bChatMacroWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (VehicleWindowBox.IsValid()) VehicleWindowBox->SetVisibility((UIPhase == 2 && bVehicleWindowOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (P2PContextMenuBox.IsValid()) P2PContextMenuBox->SetVisibility((UIPhase == 2 && bP2PContextMenuOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ShopPanelBox.IsValid()) ShopPanelBox->SetVisibility(EVisibility::Collapsed); // Replaced by Step 7 Parity MarketWindowBox
	if (StoragePanelBox.IsValid()) StoragePanelBox->SetVisibility(EVisibility::Collapsed); // Replaced by upgraded LockerFullWindowBox
	if (TradeDialogBox.IsValid()) TradeDialogBox->SetVisibility((UIPhase == 2 && PendingTradeRequesterID > 0) ? EVisibility::Visible : EVisibility::Collapsed);
	if (SoftBannerBox.IsValid()) SoftBannerBox->SetVisibility(SoftBannerTimer > 0.0f ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (SoftVfxBox.IsValid()) SoftVfxBox->SetVisibility(ActiveSoftVfxType >= 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	if (DropConfirmModalBox.IsValid()) DropConfirmModalBox->SetVisibility((UIPhase == 2 && bDropConfirmOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ResetConfirmModalBox.IsValid()) ResetConfirmModalBox->SetVisibility((UIPhase == 2 && bResetConfirmOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (TeleportConfirmModalBox.IsValid()) TeleportConfirmModalBox->SetVisibility((UIPhase == 2 && bTeleportConfirmOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (PMarketPriceModalBox.IsValid()) PMarketPriceModalBox->SetVisibility((UIPhase == 2 && bPMarketPriceModalOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (PMarketBuyConfirmBox.IsValid()) PMarketBuyConfirmBox->SetVisibility((UIPhase == 2 && bPMarketBuyConfirmOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ClubAuthorityAskModalBox.IsValid()) ClubAuthorityAskModalBox->SetVisibility((UIPhase == 2 && bClubAuthorityAskOpen) ? EVisibility::Visible : EVisibility::Collapsed);
	if (ClubAllianceAskModalBox.IsValid()) ClubAllianceAskModalBox->SetVisibility((UIPhase == 2 && PendingClubAllianceChiefID > 0) ? EVisibility::Visible : EVisibility::Collapsed);
	RefreshFloatingHoldCursor();
	RefreshPhaseRXVisibility();
	RefreshTargetHUD();

	if (bPhotoModeActive)
	{
		if (RootOverlay.IsValid())
		{
			if (FChildren* OverlayChildren = RootOverlay->GetChildren())
			{
				for (int32 i = 0; i < OverlayChildren->Num(); ++i)
				{
					TSharedRef<SWidget> Child = OverlayChildren->GetChildAt(i);
					if (!PhotoModePanelBox.IsValid() || Child != PhotoModePanelBox.ToSharedRef())
					{
						Child->SetVisibility(EVisibility::Collapsed);
					}
				}
			}
		}
		if (PhotoModePanelBox.IsValid())
		{
			PhotoModePanelBox->SetVisibility(EVisibility::Visible);
		}
		RefreshPhotoModeUI();
	}
	else if (PhotoModePanelBox.IsValid())
	{
		PhotoModePanelBox->SetVisibility(EVisibility::Collapsed);
	}

	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		const bool bAllowDof = bCharRimAndDofEnabled && (ActiveGraphicsQuality >= 2);
		RanChar->ApplyCharacterShadowQuality(ActiveGraphicsQuality);
		RanChar->SetCharSelectStudioMode((UIPhase == 0 || UIPhase == 1), bAllowDof);
		ApplyCharSelectStudioVisualTuning(UIPhase == 0 || UIPhase == 1);
		const bool bNpcOpen = (UIPhase == 2) && !bPhotoModeActive && (bNpcDialogOpen || bShopOpen || bNpcShopOpen || bNpcExchangeOpen);
		RanChar->SetNpcDialogDofActive(bNpcOpen && bAllowDof);
	}
	RefreshLocalPlayerNameplate();
}

void ARanPlayerController::ApplyCharSelectStudioVisualTuning(bool bActive)
{
	if (!bActive) return;
	UWorld* World = GetWorld();
	if (!World) return;

	// Closer to PC lobby01: lift world lights slightly from 0.15x pitch-black void and hide/soften the enclosing black cyclorama cylinder
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			if (DLC->Intensity < 1.2f)
			{
				DLC->SetIntensity(1.35f);
				DLC->MarkRenderStateDirty();
			}
		}
	}
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (USkyLightComponent* SLC = It->GetLightComponent())
		{
			if (SLC->Intensity < 0.75f)
			{
				SLC->SetIntensity(0.85f);
				SLC->MarkRenderStateDirty();
			}
		}
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (!A || !A->Tags.Contains(TEXT("RanCharSelectStudio"))) continue;
		TInlineComponentArray<UStaticMeshComponent*> Meshes;
		A->GetComponents(Meshes);
		for (UStaticMeshComponent* SMC : Meshes)
		{
			if (!SMC) continue;
			if (SMC->GetName().Contains(TEXT("CharSelectStudioBackdrop")))
			{
				// Reveal the 3D RAN campus twilight environment behind the glowing pedestal instead of a pitch-black wall
				SMC->SetVisibility(false, true);
			}
		}
		TInlineComponentArray<UPointLightComponent*> Lights;
		A->GetComponents(Lights);
		for (UPointLightComponent* PLC : Lights)
		{
			if (!PLC) continue;
			const FString LName = PLC->GetName();
			if (LName.Contains(TEXT("CharSelectKeyLight")))
			{
				PLC->SetIntensity(26.0f);
				PLC->SetLightColor(FLinearColor(1.00f, 0.93f, 0.84f));
			}
			else if (LName.Contains(TEXT("CharSelectRimLight")))
			{
				PLC->SetIntensity(30.0f);
				PLC->SetLightColor(FLinearColor(0.45f, 0.80f, 1.00f));
			}
			else if (LName.Contains(TEXT("CharSelectFillLight")))
			{
				PLC->SetIntensity(18.0f);
				PLC->SetLightColor(FLinearColor(0.85f, 0.90f, 1.00f));
			}
		}
	}
}

void ARanPlayerController::RefreshVitalsHUD()
{
	const float HpPct = FMath::Clamp(static_cast<float>(LocalVitals.HP) / static_cast<float>(FMath::Max(LocalVitals.MaxHP, 1)), 0.0f, 1.0f);
	const float MpPct = FMath::Clamp(static_cast<float>(LocalVitals.MP) / static_cast<float>(FMath::Max(LocalVitals.MaxMP, 1)), 0.0f, 1.0f);
	const float SpPct = FMath::Clamp(static_cast<float>(LocalVitals.SP) / static_cast<float>(FMath::Max(LocalVitals.MaxSP, 1)), 0.0f, 1.0f);

	if (HPBar.IsValid()) HPBar->SetPercent(HpPct);
	if (MPBar.IsValid()) MPBar->SetPercent(MpPct);
	if (SPBar.IsValid()) SPBar->SetPercent(SpPct);

	if (HPTextBlock.IsValid()) HPTextBlock->SetText(FText::FromString(FString::Printf(TEXT("%d/%d"), LocalVitals.HP, LocalVitals.MaxHP)));
	if (MPTextBlock.IsValid()) MPTextBlock->SetText(FText::FromString(FString::Printf(TEXT("%d/%d"), LocalVitals.MP, LocalVitals.MaxMP)));
	if (SPTextBlock.IsValid()) SPTextBlock->SetText(FText::FromString(FString::Printf(TEXT("%d/%d"), LocalVitals.SP, LocalVitals.MaxSP)));

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const int64 ExpNow = (LocalExp > 0 || LocalCharProfile.ExpNow <= 0) ? LocalExp : LocalCharProfile.ExpNow;
	int64 ExpMax = Net ? Net->GetLocalExpMax() : LocalCharProfile.ExpMax;
	if (Net)
	{
		const int64 TableExpMax = Net->GetExpMaxForLevel(FMath::Max(1, LocalCharProfile.Level), (LocalCharProfile.ClassFlags & 0x0030) != 0);
		if (!Net->IsConnected() || ExpMax <= 0 || (ExpMax == 100 && TableExpMax > 100))
		{
			if (TableExpMax > 0)
			{
				ExpMax = TableExpMax;
			}
		}
	}
	const double ExpPct = (ExpMax > 0) ? FMath::Clamp(static_cast<double>(ExpNow) / static_cast<double>(ExpMax), 0.0, 1.0) : 0.0;
	LastExpBarPercent = static_cast<float>(ExpPct);
	if (EXPBar.IsValid())
	{
		EXPBar->SetPercent(LastExpBarPercent);
	}
	if (GoldExpTextBlock.IsValid())
	{
		if (ExpMax > 0)
		{
			GoldExpTextBlock->SetText(FText::FromString(FString::Printf(
				TEXT("Gold: %lld | EXP: %lld / %lld (%.2f%%)"),
				LocalMoney, ExpNow, ExpMax, ExpPct * 100.0)));
		}
		else
		{
			GoldExpTextBlock->SetText(FText::FromString(FString::Printf(
				TEXT("Gold: %lld | EXP: %lld"),
				LocalMoney, ExpNow)));
		}
	}
	if (InventoryGoldTextBlock.IsValid())
	{
		InventoryGoldTextBlock->SetText(FText::FromString(FString::Printf(TEXT("เงิน: %lld Gold | ไอเท็ม: %d ชิ้น"), LocalMoney, LocalInventory.Num())));
	}
	if (bCharacterOpen)
	{
		RefreshCharacterUI();
	}
}

void ARanPlayerController::RefreshTargetHUD()
{
	const bool bShow = (UIPhase == 2 && SelectedTargetID > 0 && SelectedTargetActor.IsValid());
	if (TargetFrameBox.IsValid())
	{
		TargetFrameBox->SetVisibility(bShow ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (!bShow) return;

	const FSyncedEntity* TarEnt = (SelectedTargetCrowType != 0) ? SpawnedCrows.Find(SelectedTargetID) : nullptr;
	const bool bIsMarker = (SelectedTargetCrowType == 8 || SelectedTargetCrowType == 9 || (TarEnt && (TarEnt->NativeCrowType == 8 || TarEnt->NativeCrowType == 9)));
	const bool bHideHP = (SelectedTargetCrowType == 1 || bIsMarker || (TarEnt && (TarEnt->bHideHPBar || TarEnt->bIsNpc)));

	if (TargetNameTextBlock.IsValid())
	{
		TargetNameTextBlock->SetText(FText::FromString(SelectedTargetName));
	}
	if (TargetHPBox.IsValid())
	{
		TargetHPBox->SetVisibility(bHideHP ? EVisibility::Collapsed : EVisibility::Visible);
	}
	const int32 SafeMax = FMath::Max(SelectedTargetMaxHP, 1);
	const float Pct = FMath::Clamp(static_cast<float>(SelectedTargetHP) / static_cast<float>(SafeMax), 0.0f, 1.0f);
	if (TargetHPBar.IsValid()) TargetHPBar->SetPercent(Pct);
	if (TargetHPTextBlock.IsValid())
	{
		TargetHPTextBlock->SetText(FText::FromString(FString::Printf(TEXT("HP: %d / %d"), SelectedTargetHP, SafeMax)));
	}
	if (TargetActionRow.IsValid())
	{
		TargetActionRow->ClearChildren();
		const FSlateFontInfo BtnFont = GetThaiFont(8);
		if (SelectedTargetCrowType == 1 && !bIsMarker) // Friendly NPC -> Open Shop/Talk or Sell
		{
			URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
			const bool bHasShop = (Net && TarEnt && Net->HasCrowSaleOrShop(TarEnt->NativeMainID, TarEnt->NativeSubID));
			if (bHasShop)
			{
				TargetActionRow->AddSlot().FillWidth(0.5f).Padding(1.0f)
				[
					SNew(SButton)
					.ButtonStyle(&RanButtonStyle)
					.ContentPadding(FMargin(4.0f, 2.0f))
					.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnToggleShopClicked))
					[
						SNew(STextBlock).Font(BtnFont).Text(FText::FromString(TEXT("เปิดร้านค้า NPC"))).ColorAndOpacity(FSlateColor(RanSRGB(245, 240, 210, 255))).Justification(ETextJustify::Center)
					]
				];
				TargetActionRow->AddSlot().FillWidth(0.5f).Padding(1.0f)
				[
					SNew(SButton)
					.ButtonStyle(&RanButtonStyle)
					.ContentPadding(FMargin(4.0f, 2.0f))
					.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnNpcQuickSellClicked))
					[
						SNew(STextBlock).Font(BtnFont).Text(FText::FromString(TEXT("ขายของให้ NPC"))).ColorAndOpacity(FSlateColor(RanSRGB(210, 245, 215, 255))).Justification(ETextJustify::Center)
					]
				];
			}
			else
			{
				TargetActionRow->AddSlot().FillWidth(1.0f).Padding(1.0f)
				[
					SNew(SButton)
					.ButtonStyle(&RanButtonStyle)
					.ContentPadding(FMargin(4.0f, 2.0f))
					.OnClicked(FOnClicked::CreateLambda([this]() {
						OpenNpcDialog(SelectedTargetName, SelectedTargetID);
						return FReply::Handled();
					}))
					[
						SNew(STextBlock).Font(BtnFont).Text(FText::FromString(TEXT("สนทนากับ NPC"))).ColorAndOpacity(FSlateColor(RanSRGB(210, 238, 255, 255))).Justification(ETextJustify::Center)
					]
				];
			}
			TargetActionRow->SetVisibility(EVisibility::Visible);
		}
		else if (SelectedTargetCrowType == 0) // Remote Player -> Party Invite + Trade Request + Duel
		{
			TargetActionRow->AddSlot().FillWidth(0.333f).Padding(1.0f)
			[
				SNew(SButton)
				.ButtonStyle(&RanButtonStyle)
				.ContentPadding(FMargin(3.0f, 2.0f))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnPartyInviteClicked))
				[
					SNew(STextBlock).Font(BtnFont).Text(FText::FromString(TEXT("ชวนปาร์ตี้"))).ColorAndOpacity(FSlateColor(RanSRGB(160, 230, 255, 255))).Justification(ETextJustify::Center)
				]
			];
			TargetActionRow->AddSlot().FillWidth(0.333f).Padding(1.0f)
			[
				SNew(SButton)
				.ButtonStyle(&RanButtonStyle)
				.ContentPadding(FMargin(3.0f, 2.0f))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnTradeRequestClicked))
				[
					SNew(STextBlock).Font(BtnFont).Text(FText::FromString(TEXT("ขอแลกเปลี่ยน"))).ColorAndOpacity(FSlateColor(RanSRGB(255, 224, 140, 255))).Justification(ETextJustify::Center)
				]
			];
			TargetActionRow->AddSlot().FillWidth(0.334f).Padding(1.0f)
			[
				SNew(SButton)
				.ButtonStyle(&RanButtonStyle)
				.ContentPadding(FMargin(3.0f, 2.0f))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnDuelRequestClicked))
				[
					SNew(STextBlock).Font(BtnFont).Text(FText::FromString(TEXT("ประลอง (Duel)"))).ColorAndOpacity(FSlateColor(RanSRGB(255, 145, 130, 255))).Justification(ETextJustify::Center)
				]
			];
			TargetActionRow->SetVisibility(EVisibility::Visible);
		}
		else
		{
			TargetActionRow->SetVisibility(EVisibility::Collapsed);
		}
	}
}

void ARanPlayerController::AppendChatLine(const FString& Line, int32 TabIndex, const FString& SenderName, int32 ChannelType)
{
	ChatEntries.Add({ TabIndex, Line, SenderName, ChannelType });
	while (ChatEntries.Num() > 80)
	{
		ChatEntries.RemoveAt(0);
	}
	RefreshChatDisplay();
}

void ARanPlayerController::FocusChatForWhisper(const FString& TargetName)
{
	if (TargetName.TrimStartAndEnd().IsEmpty()) return;
	if (ChatInputBox.IsValid())
	{
		ChatInputBox->SetText(FText::FromString(FString::Printf(TEXT("/w %s "), *TargetName.TrimStartAndEnd())));
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetKeyboardFocus(ChatInputBox, EFocusCause::SetDirectly);
		}
	}
}

FReply ARanPlayerController::OnChatSenderClicked(FString SenderName)
{
	FocusChatForWhisper(SenderName);
	return FReply::Handled();
}

void ARanPlayerController::RefreshChatDisplay()
{
	if (!ChatLinesBox.IsValid()) return;
	ChatLinesBox->ClearChildren();

	const FSlateFontInfo LineFont = GetThaiFont(9);
	TArray<FChatEntry> Filtered;
	for (const FChatEntry& E : ChatEntries)
	{
		if (ActiveChatTab == 0 || E.TabIndex == ActiveChatTab)
		{
			Filtered.Add(E);
		}
	}
	if (Filtered.Num() > 40)
	{
		Filtered.RemoveAt(0, Filtered.Num() - 40);
	}
	if (Filtered.Num() == 0)
	{
		static const TCHAR* TabNames[7] = { TEXT("ทั้งหมด"), TEXT("กระซิบ"), TEXT("ปาร์ตี้"), TEXT("คลับ"), TEXT("พันธมิตร"), TEXT("พื้นที่"), TEXT("ระบบ") };
		ChatLinesBox->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Font(LineFont)
			.Text(FText::FromString(FString::Printf(TEXT("[%s] ยังไม่มีข้อความในช่องนี้"), TabNames[FMath::Clamp(ActiveChatTab, 0, 6)])))
			.AutoWrapText(true)
			.ColorAndOpacity(FSlateColor(RanSRGB(185, 195, 210, 255)))
		];
		return;
	}

	URanNetBridgeSubsystem* ChatNet = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	for (const FChatEntry& E : Filtered)
	{
		FLinearColor MsgColor = RanSRGB(238, 243, 250, 255);
		if (E.TabIndex == 1) MsgColor = RanSRGB(255, 165, 235, 255);
		else if (E.TabIndex == 2) MsgColor = RanSRGB(125, 225, 255, 255);
		else if (E.TabIndex == 3) MsgColor = RanSRGB(155, 255, 165, 255);
		else if (E.TabIndex == 4) MsgColor = RanSRGB(255, 218, 120, 255);
		else if (E.TabIndex == 6) MsgColor = RanSRGB(210, 220, 235, 255);
		if (ChatNet && E.TabIndex > 0)
		{
			FColor TableCol;
			if (ChatNet->TryGetColorTableRGB(E.TabIndex, TableCol))
			{
				MsgColor = FLinearColor::FromSRGBColor(TableCol);
			}
		}

		if (!E.SenderName.IsEmpty())
		{
			ChatLinesBox->AddSlot().AutoHeight().Padding(0.0f, 1.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SNew(SButton)
					.ButtonStyle(&SlotButtonStyle)
					.ContentPadding(FMargin(2.0f, 0.0f))
					.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnChatSenderClicked, E.SenderName))
					.ToolTipText(FText::FromString(FString::Printf(TEXT("คลิกเพื่อกระซิบ (/w %s)"), *E.SenderName)))
					[
						SNew(STextBlock)
						.Font(LineFont)
						.Text(FText::FromString(FString::Printf(TEXT("[%s]"), *E.SenderName)))
						.ColorAndOpacity(FSlateColor(RanSRGB(125, 235, 255, 255)))
						.ShadowOffset(FVector2D(1.0f, 1.0f))
						.ShadowColorAndOpacity(FLinearColor::Black)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Top)
				[
					SNew(STextBlock)
					.Font(LineFont)
					.Text(FText::FromString(E.Line))
					.AutoWrapText(true)
					.ColorAndOpacity(FSlateColor(MsgColor))
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
				]
			];
		}
		else
		{
			ChatLinesBox->AddSlot().AutoHeight().Padding(0.0f, 1.0f)
			[
				SNew(STextBlock)
				.Font(LineFont)
				.Text(FText::FromString(E.Line))
				.AutoWrapText(true)
				.ColorAndOpacity(FSlateColor(MsgColor))
				.ShadowOffset(FVector2D(1.0f, 1.0f))
				.ShadowColorAndOpacity(FLinearColor::Black)
			];
		}
	}
	if (ChatScrollBox.IsValid())
	{
		ChatScrollBox->ScrollToEnd();
	}
}

void ARanPlayerController::RefreshTabVisuals()
{
	for (int32 t = 0; t < 7; ++t)
	{
		const bool bAct = (t == ActiveChatTab);
		if (ChatTabBorders[t].IsValid())
		{
			ChatTabBorders[t]->SetBorderBackgroundColor(bAct ? RanSRGB(210, 214, 220, 245) : RanSRGB(30, 32, 36, 230));
		}
		if (ChatTabTexts[t].IsValid())
		{
			ChatTabTexts[t]->SetColorAndOpacity(FSlateColor(bAct ? RanSRGB(10, 10, 12, 255) : RanSRGB(220, 224, 230, 255)));
		}
	}
	for (int32 st = 0; st < 4; ++st)
	{
		const bool bAct = (st == ActiveSkillTab);
		if (SkillTabBorders[st].IsValid())
		{
			SkillTabBorders[st]->SetBorderBackgroundColor(bAct ? RanSRGB(212, 215, 220, 245) : RanSRGB(36, 38, 42, 235));
		}
		if (SkillTabTexts[st].IsValid())
		{
			SkillTabTexts[st]->SetColorAndOpacity(FSlateColor(bAct ? RanSRGB(12, 12, 14, 255) : RanSRGB(218, 222, 228, 255)));
		}
	}
	for (int32 p = 0; p < 3; ++p)
	{
		if (InvenPageTexts[p].IsValid())
		{
			InvenPageTexts[p]->SetText(FText::FromString(FString::Printf(TEXT("%s %d"), p == ActiveInvenPage ? TEXT("●") : TEXT("○"), p + 1)));
		}
	}
	if (SkillTrayPageTextBlock.IsValid())
	{
		SkillTrayPageTextBlock->SetText(FText::FromString(FString::Printf(TEXT("F%d"), ActiveSkillTrayPage + 1)));
	}
	if (SkillTrayMiniPageTextBlock.IsValid())
	{
		SkillTrayMiniPageTextBlock->SetText(FText::FromString(FString::Printf(TEXT("F%d"), ActiveSkillTrayPage + 1)));
	}
}

void ARanPlayerController::SwitchSkillTrayPage(int32 NewPage)
{
	ActiveSkillTrayPage = FMath::Clamp(NewPage, 0, 3);
	if (bQuickbarSyncedFromServer)
	{
		// Authoritative server quickbar uses stride 10 (F1-F4 x 10 slots, preserving Page * 10 + 9 untouched)
		const int32 BaseIdx = ActiveSkillTrayPage * 10;
		for (int32 i = 0; i < SkillHotbar.Num(); ++i)
		{
			const int32 GlobalSlot = BaseIdx + i;
			SkillHotbar[i].IconBrush.Reset();
			if (SkillQuickSlots.IsValidIndex(GlobalSlot) && SkillQuickSlots[GlobalSlot].IsValid())
			{
				SkillHotbar[i].MainID = SkillQuickSlots[GlobalSlot].MainID;
				SkillHotbar[i].SubID = SkillQuickSlots[GlobalSlot].SubID;
				SkillHotbar[i].Level = FRanQuickbarSync::FindSkillLevel(this, SkillHotbar[i].MainID, SkillHotbar[i].SubID);
			}
			else
			{
				SkillHotbar[i].MainID = -1;
				SkillHotbar[i].SubID = -1;
				SkillHotbar[i].Level = 0;
			}
		}
	}
	else
	{
		const int32 BaseIdx = ActiveSkillTrayPage * 10;
		for (int32 i = 0; i < SkillHotbar.Num(); ++i)
		{
			const int32 SkillIdx = BaseIdx + i;
			SkillHotbar[i].IconBrush.Reset();
			if (LocalSkills.IsValidIndex(SkillIdx))
			{
				SkillHotbar[i].MainID = LocalSkills[SkillIdx].MainID;
				SkillHotbar[i].SubID = LocalSkills[SkillIdx].SubID;
				SkillHotbar[i].Level = LocalSkills[SkillIdx].Level;
			}
			else
			{
				SkillHotbar[i].MainID = -1;
				SkillHotbar[i].SubID = -1;
				SkillHotbar[i].Level = 0;
			}
		}
	}
	RefreshTabVisuals();
	RefreshHotbarUI();
}

void ARanPlayerController::ToggleLargeMapWindow()
{
	bLargeMapOpen = !bLargeMapOpen;
	if (bLargeMapOpen)
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			Net->SendReqFriendList();
		}
		if (ParityWindows.IsValid())
		{
			ParityWindows->RefreshWorldMapWindow(this, true);
		}
	}
	RefreshUIState();
}

FReply ARanPlayerController::OnToggleLargeMapClicked()
{
	ToggleLargeMapWindow();
	return FReply::Handled();
}

FReply ARanPlayerController::OnCycleSkillTrayPageClicked()
{
	SwitchSkillTrayPage((ActiveSkillTrayPage + 1) % 4);
	return FReply::Handled();
}

FReply ARanPlayerController::OnQuickBarSwapClicked()
{
	if (bQuickbarSyncedFromServer)
	{
		return FReply::Handled();
	}
	ActiveQuickBarPage = (ActiveQuickBarPage + 1) % 2;
	const int32 Offset = ActiveQuickBarPage * 6;
	for (int32 i = 0; i < PotionHotbar.Num(); ++i)
	{
		PotionHotbar[i].IconBrush.Reset();
		const int32 InvIdx = Offset + i;
		if (LocalInventory.IsValidIndex(InvIdx))
		{
			PotionHotbar[i].PosX = LocalInventory[InvIdx].PosX;
			PotionHotbar[i].PosY = LocalInventory[InvIdx].PosY;
			PotionHotbar[i].MainID = LocalInventory[InvIdx].MainID;
			PotionHotbar[i].SubID = LocalInventory[InvIdx].SubID;
			PotionHotbar[i].Count = LocalInventory[InvIdx].TurnNum;
		}
		else
		{
			PotionHotbar[i].PosX = -1;
			PotionHotbar[i].PosY = -1;
			PotionHotbar[i].MainID = -1;
			PotionHotbar[i].SubID = -1;
			PotionHotbar[i].Count = 0;
		}
	}
	RefreshHotbarUI();
	AppendChatLine(FString::Printf(TEXT("[QuickBar] สลับชุดช่องด่วน Q-W-E-A-S-D หน้า %d"), ActiveQuickBarPage + 1), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnSkillTabClicked(int32 TabIdx)
{
	ActiveSkillTab = FMath::Clamp(TabIdx, 0, 3);
	RefreshTabVisuals();
	RefreshSkillWindowUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnInvenPageClicked(int32 PageIdx)
{
	ActiveInvenPage = FMath::Clamp(PageIdx, 0, 2);
	RefreshTabVisuals();
	RefreshInventoryUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnChatTabClicked(int32 TabIdx)
{
	ActiveChatTab = FMath::Clamp(TabIdx, 0, 6);
	RefreshTabVisuals();
	RefreshChatDisplay();
	return FReply::Handled();
}

FReply ARanPlayerController::OnSkillCardCastClicked(int32 MainID, int32 SubID)
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			FVector TargetUE = FVector::ZeroVector;
			if (SelectedTargetActor.IsValid()) TargetUE = SelectedTargetActor->GetActorLocation();
			else if (APawn* P = GetPawn()) TargetUE = P->GetActorLocation();
			const FVector TargetRan = URanNetBridgeSubsystem::UnrealPosToRanPos(TargetUE);
			Net->SendUseSkill(MainID, SubID, SelectedTargetCrowType >= 0 ? SelectedTargetCrowType : 2, SelectedTargetID, TargetRan);
			if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				const FVector Dir = TargetUE - RanChar->GetActorLocation();
				if (Dir.Size2D() > 5.0f)
				{
					RanChar->SetActorRotation(FRotator(0.0f, Dir.Rotation().Yaw, 0.0f));
				}
				RanChar->TriggerSkillAnimVariant(MainID, SubID);
				TriggerSkillVfxForSkill(MainID, SubID, TargetUE, RanChar->GetActorLocation());
				if (USceneComponent* Skel = RanChar->GetMesh())
				{
					FRanVfxAudioManager::AttachOrTriggerWeaponTrail(
						Skel, FRanVfxAudioManager::GetWeaponTrailTintForClass(RanChar->GetWeaponClassIdx()), 0.52f);
				}
			}
			AppendChatLine(FString::Printf(TEXT("[Skill] ใช้ทักษะ %s (%d,%d)"), *Net->GetSkillName(MainID, SubID), MainID, SubID), 6);
		}
	}
	return FReply::Handled();
}

AActor* ARanPlayerController::SpawnStylizedHumanoid(const FVector& Location, UTexture2D* ArmorTex, const FLinearColor& FallbackColor, const FString& LabelText, const FColor& LabelColor, const FName& EntityTag, float MeshScale, bool bAddNpcDiamond, UTextRenderComponent*& OutNameplate, USkeletalMeshComponent*& OutSkelMesh, UMaterialInstanceDynamic*& OutBodyMat)
{
	OutNameplate = nullptr;
	OutSkelMesh = nullptr;
	OutBodyMat = nullptr;
	if (!GetWorld()) return nullptr;

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams);
	if (!Actor) return nullptr;

	Actor->Tags.Add(EntityTag);

	// Clickable Capsule Root (v2.9.1 exact 1:1 Client scale 0.54x -> half-height 52)
	UCapsuleComponent* HitCapsule = NewObject<UCapsuleComponent>(Actor, TEXT("HitCapsule"));
	HitCapsule->InitCapsuleSize(24.0f * MeshScale, 52.0f);
	HitCapsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitCapsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitCapsule->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Actor->SetRootComponent(HitCapsule);
	HitCapsule->RegisterComponent();
	Actor->SetActorLocationAndRotation(Location, FRotator::ZeroRotator);

	// Authentic Rigged RAN Online SkeletalMesh + Idle Animation (Varied per NPC/Mob ID — NO T-Pose!)
	const FString TagStr = EntityTag.ToString();
	const uint32 TagHash = GetTypeHash(TagStr);
	const TCHAR* RanSkelPath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Mob/SKM_RanChar_Mob/SkeletalMeshes/SKM_RanChar_Mob.SKM_RanChar_Mob");
	const TCHAR* RanIdlePath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Mob/SKM_RanChar_Mob/SkeletalMeshes/SKM_RanChar_MobAnim_Idle.SKM_RanChar_MobAnim_Idle");
	if (bAddNpcDiamond)
	{
		if ((TagHash % 2) == 0)
		{
			RanSkelPath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Npc/SKM_RanChar_Npc/SkeletalMeshes/SKM_RanChar_Npc.SKM_RanChar_Npc");
			RanIdlePath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Npc/SKM_RanChar_Npc/SkeletalMeshes/SKM_RanChar_NpcAnim_Idle.SKM_RanChar_NpcAnim_Idle");
		}
		else
		{
			RanSkelPath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Npc2/SKM_RanChar_Npc2/SkeletalMeshes/SKM_RanChar_Npc2.SKM_RanChar_Npc2");
			RanIdlePath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Npc2/SKM_RanChar_Npc2/SkeletalMeshes/SKM_RanChar_Npc2Anim_Idle.SKM_RanChar_Npc2Anim_Idle");
		}
	}
	else if (TagStr.StartsWith(TEXT("PC_")))
	{
		RanSkelPath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_RemotePC/SKM_RanChar_RemotePC/SkeletalMeshes/SKM_RanChar_RemotePC.SKM_RanChar_RemotePC");
		RanIdlePath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_RemotePC/SKM_RanChar_RemotePC/SkeletalMeshes/SKM_RanChar_RemotePCAnim_Idle.SKM_RanChar_RemotePCAnim_Idle");
	}
	else if (MeshScale > 1.15f)
	{
		RanSkelPath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Boss/SKM_RanChar_Boss/SkeletalMeshes/SKM_RanChar_Boss.SKM_RanChar_Boss");
		RanIdlePath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Boss/SKM_RanChar_Boss/SkeletalMeshes/SKM_RanChar_BossAnim_Idle.SKM_RanChar_BossAnim_Idle");
	}
	else
	{
		const uint32 MobVariant = TagHash % 3;
		if (MobVariant == 1)
		{
			RanSkelPath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Mob2/SKM_RanChar_Mob2/SkeletalMeshes/SKM_RanChar_Mob2.SKM_RanChar_Mob2");
			RanIdlePath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Mob2/SKM_RanChar_Mob2/SkeletalMeshes/SKM_RanChar_Mob2Anim_Idle.SKM_RanChar_Mob2Anim_Idle");
		}
		else if (MobVariant == 2)
		{
			RanSkelPath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Mob3/SKM_RanChar_Mob3/SkeletalMeshes/SKM_RanChar_Mob3.SKM_RanChar_Mob3");
			RanIdlePath = TEXT("/Game/RanChars/Skeletal/SKM_RanChar_Mob3/SKM_RanChar_Mob3/SkeletalMeshes/SKM_RanChar_Mob3Anim_Idle.SKM_RanChar_Mob3Anim_Idle");
		}
	}

	USkeletalMesh* LoadedRanSkel = LoadObject<USkeletalMesh>(nullptr, RanSkelPath);
	UAnimSequence* LoadedRanIdle = LoadObject<UAnimSequence>(nullptr, RanIdlePath);

	USkeletalMeshComponent* SkelComp = NewObject<USkeletalMeshComponent>(Actor, TEXT("SkeletalMesh"));
	SkelComp->SetupAttachment(HitCapsule);
	SkelComp->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f));
	SkelComp->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	SkelComp->SetRelativeScale3D(FVector(MeshScale * 0.54f));
	SkelComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkelComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	SkelComp->SetCastShadow(true);
	{
		const bool bEnableEntityShadows = (ActiveGraphicsQuality >= 1);
		FRanCharacterAppearance::ApplyContactAndCapsuleShadows(SkelComp, bEnableEntityShadows, bEnableEntityShadows, 0.25f);
	}

	if (LoadedRanSkel)
	{
		SkelComp->SetSkeletalMesh(LoadedRanSkel);
	}
	else if (EntitySkeletalMesh)
	{
		SkelComp->SetSkeletalMesh(EntitySkeletalMesh);
		if (UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			if (UMaterialInstanceDynamic* BodyMat = UMaterialInstanceDynamic::Create(BaseMat, Actor))
			{
				BodyMat->SetVectorParameterValue(TEXT("Color"), FallbackColor);
				const int32 NumMats = FMath::Max(SkelComp->GetNumMaterials(), 1);
				for (int32 i = 0; i < NumMats; ++i)
				{
					SkelComp->SetMaterial(i, BodyMat);
				}
				OutBodyMat = BodyMat;
			}
		}
	}
	SkelComp->RegisterComponent();
	if (LoadedRanSkel && LoadedRanIdle)
	{
		SkelComp->PlayAnimation(LoadedRanIdle, true);
	}
	else if (!LoadedRanSkel && EntityIdleAnim)
	{
		SkelComp->PlayAnimation(EntityIdleAnim, true);
	}
	OutSkelMesh = SkelComp;

	// Thai+English Screen-Space Slate Nameplate is attached per-entity (no floating yellow cube, no ASCII-only box glyphs!)
	(void)bAddNpcDiamond;
	OutNameplate = nullptr;

	return Actor;
}

AActor* ARanPlayerController::SpawnDroppedLootActor(const FVector& Location, bool bIsMoney, const FString& LabelText, const FName& EntityTag, UTextRenderComponent*& OutNameplate, const FString& DropMeshPath, bool bIsRareDrop)
{
	OutNameplate = nullptr;
	if (!GetWorld()) return nullptr;

	// v4.9.3: Location is already UE world coordinates (HandleDropItemSpawned/MoneySpawned snap RanPos -> Ground UEPos).
	// Do NOT call SnapPosToGround(Location) again because SnapPosToGround expects RanPos!
	const FVector GroundPos = Location;

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), GroundPos, FRotator(0.0, FMath::FRandRange(0.0, 360.0), 0.0), SpawnParams);
	if (!Actor) return nullptr;

	Actor->Tags.Add(EntityTag);

	// Load authentic 3D RAN Online field-drop mesh (/Game/RanChars/Drops/SM_Drop_*)
	UStaticMesh* Mesh = nullptr;
	if (!DropMeshPath.IsEmpty())
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, *DropMeshPath);
	}
	if (!Mesh)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, bIsMoney
			? TEXT("/Game/RanChars/Drops/SM_Drop_money_1.SM_Drop_money_1")
			: TEXT("/Game/RanChars/Drops/SM_Drop_nd_item.SM_Drop_nd_item"));
	}
	const bool bLoadedAuthenticMesh = (Mesh != nullptr);
	if (!Mesh)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, bIsMoney
			? TEXT("/Engine/BasicShapes/Cylinder.Cylinder")
			: TEXT("/Engine/BasicShapes/Cube.Cube"));
	}

	UStaticMeshComponent* LootMesh = NewObject<UStaticMeshComponent>(Actor, TEXT("LootMesh"));
	if (Mesh) LootMesh->SetStaticMesh(Mesh);
	if (bLoadedAuthenticMesh)
	{
		LootMesh->SetWorldScale3D(FVector(1.0f));
	}
	else
	{
		LootMesh->SetWorldScale3D(bIsMoney ? FVector(0.18f, 0.18f, 0.06f) : FVector(0.16f, 0.16f, 0.16f));
		if (UMaterialInstanceDynamic* Mat = RanProceduralTextures::CreateTexturedMaterial(
			Actor, bIsMoney ? LootGoldTex : LootItemTex,
			bIsMoney ? FLinearColor(0.95f, 0.78f, 0.18f) : FLinearColor(0.55f, 0.42f, 0.28f)))
		{
			LootMesh->SetMaterial(0, Mat);
		}
	}
	LootMesh->SetCastShadow(true);
	LootMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	LootMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	LootMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Actor->SetRootComponent(LootMesh);
	LootMesh->RegisterComponent();
	Actor->SetActorLocationAndRotation(GroundPos, FRotator(0.0, FMath::FRandRange(0.0, 360.0), 0.0));

	// Subtle rare/unique drop glow light matching RAN Online rare drops
	if (bIsRareDrop)
	{
		if (UPointLightComponent* RareGlow = NewObject<UPointLightComponent>(Actor, TEXT("RareDropGlow")))
		{
			RareGlow->SetupAttachment(LootMesh);
			RareGlow->SetRelativeLocation(FVector(0.0f, 0.0f, 24.0f));
			RareGlow->SetLightColor(FLinearColor(1.0f, 0.78f, 0.28f));
			RareGlow->SetIntensity(2400.0f);
			RareGlow->SetAttenuationRadius(160.0f);
			RareGlow->SetCastShadows(false);
			RareGlow->RegisterComponent();
		}
	}

	// v4.9.3: Crisp Screen-Space Thai+English Slate drop label (zero [][] boxes, authentic RAN dark pill!)
	if (UWidgetComponent* LabelWidget = NewObject<UWidgetComponent>(Actor, TEXT("LootLabelWidget")))
	{
		LabelWidget->SetupAttachment(LootMesh);
		LabelWidget->SetRelativeLocation(FVector(0.0f, 0.0f, bIsMoney ? 28.0f : 38.0f));
		LabelWidget->SetWidgetSpace(EWidgetSpace::Screen);
		LabelWidget->SetDrawAtDesiredSize(true);
		LabelWidget->SetPivot(FVector2D(0.5f, 1.0f));
		LabelWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		const FLinearColor TextCol = bIsMoney
			? FLinearColor(1.0f, 0.88f, 0.26f, 1.0f)
			: (bIsRareDrop ? FLinearColor(0.45f, 0.88f, 1.0f, 1.0f) : FLinearColor(0.96f, 0.96f, 0.96f, 1.0f));
		const FLinearColor BorderCol = bIsMoney
			? FLinearColor(0.75f, 0.58f, 0.14f, 0.85f)
			: (bIsRareDrop ? FLinearColor(0.28f, 0.65f, 0.95f, 0.85f) : FLinearColor(0.32f, 0.36f, 0.44f, 0.80f));

		LabelWidget->SetSlateWidget(
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(BorderCol)
			.Padding(FMargin(1.0f))
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.03f, 0.04f, 0.07f, 0.78f))
				.Padding(FMargin(5.0f, 1.5f))
				[
					SNew(STextBlock)
					.Font(GetThaiFont(10))
					.Text(FText::FromString(LabelText))
					.ColorAndOpacity(FSlateColor(TextCol))
					.Justification(ETextJustify::Center)
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
				]
			]
		);
		LabelWidget->RegisterComponent();
	}

	return Actor;
}

void ARanPlayerController::SpawnFloatingText(const FVector& WorldPos, const FString& Text, const FColor& Color, float WorldSize, float InDuration, float InRiseSpeed)
{
	if (!GetWorld()) return;

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Jitter(FMath::FRandRange(-20.0, 20.0), FMath::FRandRange(-20.0, 20.0), 115.0);
	AActor* Actor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), WorldPos + Jitter, FRotator::ZeroRotator, SP);
	if (!Actor) return;

	USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("FloatingRoot"));
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	Actor->SetActorLocationAndRotation(WorldPos + Jitter, FRotator::ZeroRotator);

	// Crisp Screen-Space Thai+English Floating Combat/Warp Text (zero [][] Thai boxes!)
	if (UWidgetComponent* FloatWidget = NewObject<UWidgetComponent>(Actor, TEXT("FloatingDmgWidget")))
	{
		FloatWidget->SetupAttachment(Root);
		FloatWidget->SetWidgetSpace(EWidgetSpace::Screen);
		FloatWidget->SetDrawAtDesiredSize(true);
		FloatWidget->SetPivot(FVector2D(0.5f, 0.5f));
		FloatWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		const int32 FontPx = FMath::Clamp(FMath::RoundToInt(WorldSize * 0.42f), 11, 32);
		FloatWidget->SetSlateWidget(
			SNew(STextBlock)
			.Font(GetThaiFont(FontPx))
			.Text(FText::FromString(Text))
			.ColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(Color)))
			.Justification(ETextJustify::Center)
			.ShadowOffset(FVector2D(1.5f, 1.5f))
			.ShadowColorAndOpacity(FLinearColor::Black)
		);
		FloatWidget->RegisterComponent();
	}

	FloatingDamages.Add({ Actor, InDuration, InRiseSpeed });
}

void ARanPlayerController::UpdateEntityNameplate(FSyncedEntity& Entity)
{
	// Show ONLY the clean entity name above head (no [MOB]/[NPC]/[BOSS]/[HP] brackets, matching real RAN Client!)
	if (Entity.NameplateText.IsValid())
	{
		Entity.NameplateText->SetText(FText::FromString(Entity.DisplayName));
	}
	if (UTextRenderComponent* Label = Entity.Nameplate.Get())
	{
		Label->SetText(FText::FromString(Entity.DisplayName));
	}
}

void ARanPlayerController::SelectTarget(int32 CrowType, int32 EntityID, const FString& DisplayName, AActor* TargetActor, int32 NowHP, int32 MaxHP)
{
	const bool bChangedTarget = (SelectedTargetID != EntityID || SelectedTargetCrowType != CrowType);
	SelectedTargetCrowType = CrowType;
	SelectedTargetID = EntityID;
	SelectedTargetName = DisplayName;
	SelectedTargetActor = TargetActor;
	SelectedTargetHP = NowHP;
	SelectedTargetMaxHP = FMath::Max(MaxHP, FMath::Max(NowHP, 1));
	if (bChangedTarget)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Target] %s (Type=%d ID=%d HP=%d/%d)"), *DisplayName, CrowType, EntityID, SelectedTargetHP, SelectedTargetMaxHP);
	}
	RefreshTargetHUD();
	HandleStatusChanged(CurrentStatus);
	UpdateTargetRing();
}

void ARanPlayerController::ClearTarget()
{
	SelectedTargetCrowType = -1;
	SelectedTargetID = 0;
	SelectedTargetName.Empty();
	SelectedTargetActor.Reset();
	if (AActor* Ring = TargetRingActor.Get())
	{
		Ring->SetActorHiddenInGame(true);
		FRanStyle3VisualsManager::AttachOrUpdateMagicCircle(Ring, FLinearColor::White, 1.0f, false, false, ActiveGraphicsQuality, 1.5);
	}
	RefreshTargetHUD();
}

void ARanPlayerController::UpdateTargetRing()
{
	AActor* Target = SelectedTargetActor.Get();
	if (!Target || !GetWorld())
	{
		if (AActor* Ring = TargetRingActor.Get())
		{
			Ring->SetActorHiddenInGame(true);
			FRanStyle3VisualsManager::AttachOrUpdateMagicCircle(Ring, FLinearColor::White, 1.0f, false, false, ActiveGraphicsQuality, 1.5);
		}
		return;
	}

	if (!TargetRingActor.IsValid())
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AActor* Ring = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), Target->GetActorLocation(), FRotator::ZeroRotator, SP))
		{
			Ring->Tags.AddUnique(TEXT("RanStyle3MagicCircle"));
			USceneComponent* RingRoot = NewObject<USceneComponent>(Ring, TEXT("TargetRingRoot"));
			Ring->SetRootComponent(RingRoot);
			RingRoot->RegisterComponent();
			Ring->SetActorLocationAndRotation(Target->GetActorLocation(), FRotator::ZeroRotator);

			// Authentic RAN Online Client targeting circle image (textures/effect/add_target_a.dds) tinted iconic Pink/Magenta!
			// Layer the thicker add_target_b arcs under the thin add_target_a arcs so the ring reads clearly in 3D.
			constexpr float RingPx = 210.0f;
			if (!TargetRingBrush.IsValid())
			{
				TargetRingBrush = MakeRanAtlasBrush(TEXT("add_target_a"), 0, 0, 256, 256, RingPx, RingPx);
			}
			if (!TargetRingBrushB.IsValid())
			{
				TargetRingBrushB = MakeRanAtlasBrush(TEXT("add_target_b"), 0, 0, 256, 256, RingPx, RingPx);
			}
			if (UWidgetComponent* RingWidget = NewObject<UWidgetComponent>(Ring, TEXT("TargetRingWidget")))
			{
				RingWidget->SetupAttachment(RingRoot);
				RingWidget->SetWidgetSpace(EWidgetSpace::World);
				RingWidget->SetDrawSize(FVector2D(RingPx, RingPx));
				RingWidget->SetPivot(FVector2D(0.5f, 0.5f));
				RingWidget->SetTwoSided(true);
				RingWidget->SetBlendMode(EWidgetBlendMode::Transparent);
				RingWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				RingWidget->SetCastShadow(false);
				RingWidget->SetRelativeRotation(FRotator(90.0f, 0.0f, 0.0f));
				RingWidget->SetSlateWidget(
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SAssignNew(TargetRingImageB, SImage)
						.Image(TargetRingBrushB.IsValid() ? TargetRingBrushB.Get() : FCoreStyle::Get().GetBrush("NoBrush"))
						.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.28f, 0.78f, 0.85f)))
					]
					+ SOverlay::Slot()
					[
						SAssignNew(TargetRingImage, SImage)
						.Image(TargetRingBrush.IsValid() ? TargetRingBrush.Get() : FCoreStyle::Get().GetBrush("NoBrush"))
						.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.55f, 0.88f, 1.0f)))
					]
				);
				RingWidget->RegisterComponent();
			}
			TargetRingActor = Ring;
		}
	}

	const FLinearColor RingCol = (SelectedTargetCrowType == 1)
		? FLinearColor(0.25f, 0.95f, 0.55f, 0.96f)  // Friendly NPC: Green
		: ((SelectedTargetCrowType == 0)
			? FLinearColor(0.20f, 0.88f, 1.0f, 0.96f)  // Remote PC: Cyan
			: FLinearColor(1.0f, 0.28f, 0.78f, 0.96f)); // Monster/Boss: Iconic RAN Pink

	if (TargetRingImage.IsValid())
	{
		TargetRingImage->SetColorAndOpacity(FLinearColor::LerpUsingHSV(RingCol, FLinearColor::White, 0.25f));
		if (TargetRingImageB.IsValid())
		{
			TargetRingImageB->SetColorAndOpacity(FLinearColor(RingCol.R, RingCol.G, RingCol.B, 0.85f));
		}
	}

	if (AActor* Ring = TargetRingActor.Get())
	{
		Ring->SetActorHiddenInGame(false);
		const FVector TargetLoc = Target->GetActorLocation();
		const UCapsuleComponent* TargetCap = Target->FindComponentByClass<UCapsuleComponent>();
		const double HalfH = TargetCap ? static_cast<double>(TargetCap->GetScaledCapsuleHalfHeight()) : 52.0;
		double FloorZ = TargetLoc.Z - HalfH;
		FRanRemotePlayerManager::FindWalkableFloorZ(
			GetWorld(),
			TargetLoc.X,
			TargetLoc.Y,
			TargetLoc.Z + 20.0,
			TargetLoc.Z - HalfH - 60.0,
			FloorZ,
			Target,
			FloorZ);

		Ring->SetActorLocation(FVector(TargetLoc.X, TargetLoc.Y, FloorZ + 1.5));
		const float RotYaw = GetWorld() ? FMath::Fmod(GetWorld()->GetTimeSeconds() * 75.0f, 360.0f) : 0.0f;
		Ring->SetActorRotation(FRotator(0.0f, RotYaw, 0.0f));
		FRanStyle3VisualsManager::AttachOrUpdateMagicCircle(Ring, RingCol, 0.95f, bMagicCircleVfxEnabled, false, ActiveGraphicsQuality, 1.5);
	}
}

void ARanPlayerController::PickupNearestLoot()
{
	APawn* MyPawn = GetPawn();
	if (!MyPawn) return;

	const FVector MyLoc = MyPawn->GetActorLocation();
	float BestDistSq = 1200.0f * 1200.0f; // ~2.4m in RAN scale
	int32 BestCrowType = -1;
	int32 BestGlobID = 0;
	FString BestLabel;

	auto CheckMap = [&](const TMap<int32, FDroppedLoot>& Map)
	{
		for (const auto& Pair : Map)
		{
			if (AActor* A = Pair.Value.Actor.Get())
			{
				const float DistSq = FVector::DistSquared(MyLoc, A->GetActorLocation());
				if (DistSq < BestDistSq)
				{
					BestDistSq = DistSq;
					BestCrowType = Pair.Value.CrowType;
					BestGlobID = Pair.Value.GlobID;
					BestLabel = Pair.Value.Label;
				}
			}
		}
	};

	CheckMap(SpawnedItems);
	CheckMap(SpawnedMoney);

	if (BestCrowType >= 0)
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				Net->SendPickupField(BestCrowType, BestGlobID);
				UE_LOG(LogTemp, Verbose, TEXT("[Loot] Picking up %s (Type=%d ID=%d)"), *BestLabel, BestCrowType, BestGlobID);
			}
		}
	}
}

FReply ARanPlayerController::OnLoginClicked()
{
	const FString Ip = IpEditBox.IsValid() ? IpEditBox->GetText().ToString().TrimStartAndEnd() : TEXT("140.99.98.179");
	const int32 Port = PortEditBox.IsValid() ? FCString::Atoi(*PortEditBox->GetText().ToString()) : 7001;
	PendingUserId = UserEditBox.IsValid() ? UserEditBox->GetText().ToString().TrimStartAndEnd() : TEXT("jv111");
	PendingPassword = PassEditBox.IsValid() ? PassEditBox->GetText().ToString() : TEXT("123456");

	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->ConnectLoginServer(Ip, Port, Net->GetSyncedPatchVer(), Net->GetSyncedGameVer());
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnSelectCharacterClicked(int32 CharId)
{
	// v4.9.3: Strictly clear previous character's equipment, weapon stance & skill quickbar before joining a new character!
	LocalEquippedItems.Reset();
	HandleQuickbarReset();
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->ClearAllEquipmentSlots();
		RanChar->SetWeaponAniSubType(-1);
	}
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->JoinGameWithCharacter(CharId);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnDisconnectClicked()
{
	LocalEquippedItems.Reset();
	HandleQuickbarReset();
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->ClearAllEquipmentSlots();
		RanChar->SetWeaponAniSubType(-1);
	}
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->Disconnect();
		}
	}
	ClearTarget();
	ClearPendingSkillApproach();
	bHasPendingPartyInvite = false;
	PendingPartyID = 0;
	PendingPartyMasterID = 0;
	PendingPartyInviterName.Reset();
	PendingConfrontRequesterID = 0;
	PendingTradeRequesterID = 0;
	bPhaseBMockActive = false;
	PrevKnownCharLevel = 0;
	ClearHoldAndModalsUI();
	UIPhase = 0;
	FRanFoliageScatterManager::ClearFoliage(GetWorld());
	FRanLevelEffectManager::ClearEffectsForWorld(GetWorld());
	FRanMapPropManager::ClearPropsForWorld(GetWorld());
	FRanVfxAudioManager::ClearMapAmbientSoundsForWorld(GetWorld());
	FRanVfxAudioManager::ClearAllPersistentDropEgpAuras();
	ApplyCurrentStyle3Visuals(false);
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnSendChatClicked()
{
	if (ChatInputBox.IsValid())
	{
		const FString Msg = ChatInputBox->GetText().ToString().TrimStartAndEnd();
		if (!Msg.IsEmpty())
		{
			if (UGameInstance* GI = GetGameInstance())
			{
				if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
				{
					// Phase C Emote slash commands (/sit, /rest, /dance, /wave)
					if (Msg.Equals(TEXT("/sit"), ESearchCase::IgnoreCase)
						|| Msg.Equals(TEXT("/rest"), ESearchCase::IgnoreCase)
						|| Msg.Equals(TEXT("/dance"), ESearchCase::IgnoreCase)
						|| Msg.Equals(TEXT("/wave"), ESearchCase::IgnoreCase))
					{
						const FString EmoteKey = Msg.Equals(TEXT("/dance"), ESearchCase::IgnoreCase)
							? TEXT("dance")
							: (Msg.Equals(TEXT("/wave"), ESearchCase::IgnoreCase) ? TEXT("wave") : TEXT("rest"));
						const TCHAR* EmoteThai = (EmoteKey == TEXT("dance"))
							? TEXT("เต้นรำ")
							: ((EmoteKey == TEXT("wave")) ? TEXT("โบกมือทักทาย") : TEXT("นั่งพักผ่อน"));
						if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
						{
							RanChar->PlayEmoteAnim(EmoteKey);
						}
						AppendChatLine(FString::Printf(TEXT("[Emote] %s"), EmoteThai), 6);
						ChatInputBox->SetText(FText::GetEmpty());
						return FReply::Handled();
					}
					// Support /w <PlayerName> <Message> for Private Whisper Chat!
					if (Msg.StartsWith(TEXT("/w "), ESearchCase::IgnoreCase))
					{
						FString Rest = Msg.Mid(3).TrimStart();
						FString TargetName, WhisperBody;
						if (Rest.Split(TEXT(" "), &TargetName, &WhisperBody) && !TargetName.IsEmpty() && !WhisperBody.TrimStart().IsEmpty())
						{
							WhisperBody = WhisperBody.TrimStart();
							Net->SendWhisperChat(TargetName, WhisperBody);
							AppendChatLine(FString::Printf(TEXT("[กระซิบ -> %s] %s"), *TargetName, *WhisperBody), 1);
						}
						else
						{
							AppendChatLine(TEXT("[System] ใช้รูปแบบ: /w <ชื่อผู้เล่น> <ข้อความ>"), 6);
						}
					}
					else if (ActiveChatTab == 1)
					{
						if (SelectedTargetCrowType == 0 && !SelectedTargetName.IsEmpty())
						{
							Net->SendWhisperChat(SelectedTargetName, Msg);
							AppendChatLine(FString::Printf(TEXT("[กระซิบ -> %s] %s"), *SelectedTargetName, *Msg), 1);
						}
						else
						{
							AppendChatLine(TEXT("[System] แท็บกระซิบ: พิมพ์ /w <ชื่อผู้เล่น> <ข้อความ> หรือคลิกเลือกผู้เล่นเป้าหมายก่อน"), 6);
						}
					}
					else
					{
						const FString Sender = LocalCharProfile.CharName.IsEmpty() ? PendingUserId : LocalCharProfile.CharName;
						Net->SendNormalChat(Sender, Msg);
						AppendChatLine(FString::Printf(TEXT("[Me] %s"), *Msg), 0);
						TriggerEmoticonFromChat(Msg, CurrentGaeaID);
					}
				}
			}
			ChatInputBox->SetText(FText::GetEmpty());
		}
	}
	return FReply::Handled();
}

void ARanPlayerController::OnChatTextCommitted(const FText& Text, ETextCommit::Type CommitType)
{
	if (CommitType == ETextCommit::OnEnter)
	{
		OnSendChatClicked();
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
		}
	}
}

void ARanPlayerController::HandleStatusChanged(const FString& StatusMessage)
{
	CurrentStatus = StatusMessage;
	if (StatusTextBlock.IsValid()) StatusTextBlock->SetText(FText::FromString(StatusMessage));
	if (UIPhase == 2 && HudInfoTextBlock.IsValid())
	{
		const FString MapName = URanNetBridgeSubsystem::GetRanMapName(CurrentMapMain, CurrentMapSub);
		FVector RanPos = FVector::ZeroVector;
		if (APawn* P = GetPawn())
		{
			RanPos = URanNetBridgeSubsystem::UnrealPosToRanPos(P->GetActorLocation());
		}
		if (IsDevToolsEnabled())
		{
			const FString NamePart = LocalCharProfile.CharName.IsEmpty() ? FString::Printf(TEXT("GaeaID:%d"), CurrentGaeaID) : LocalCharProfile.CharName;
			HudInfoTextBlock->SetText(FText::FromString(FString::Printf(
				TEXT("Lv.%d %s | %s (%d, %d) | PC:%d Mob:%d"),
				LocalCharProfile.Level, *NamePart, *MapName, FMath::RoundToInt(RanPos.X), FMath::RoundToInt(RanPos.Z), SpawnedPlayers.Num(), SpawnedCrows.Num())));
		}
		else
		{
			HudInfoTextBlock->SetText(FText::FromString(FString::Printf(
				TEXT("%s (%d, %d)"),
				*MapName, FMath::RoundToInt(RanPos.X), FMath::RoundToInt(RanPos.Z))));
		}
	}
	if (MinimapTitleTextBlock.IsValid())
	{
		const FString MapName = URanNetBridgeSubsystem::GetRanMapName(CurrentMapMain, CurrentMapSub);
		MinimapTitleTextBlock->SetText(FText::FromString(MapName));
	}
}

void ARanPlayerController::HandleServerListReceived(const TArray<FRanGameServerInfo>& Servers)
{
	CachedServerList = Servers;
	CurrentServerTryIndex = 0;
	if (Servers.Num() > 0)
	{
		// Wait 0.55s after LoginServer receives NET_MSG_REQ_GAME_SVR_WHITELIST so SessionServer
		// finishes broadcasting our IP to AgentServer & FieldServer before we open the Agent TCP socket.
		const FString AgentIp = Servers[0].ServerIP;
		const int32 AgentPort = Servers[0].ServicePort;
		const int32 AgentChan = Servers[0].ServerNumber;
		HandleStatusChanged(FString::Printf(TEXT("ยืนยัน Whitelist สำเร็จ — กำลังเชื่อม AgentServer %s:%d..."), *AgentIp, AgentPort));
		FTimerHandle WhitelistWaitHandle;
		GetWorldTimerManager().SetTimer(WhitelistWaitHandle, [this, AgentIp, AgentPort, AgentChan]()
		{
			if (UGameInstance* GI = GetGameInstance())
			{
				if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
				{
					Net->ConnectAgentAndLogin(AgentIp, AgentPort, PendingUserId, PendingPassword, AgentChan);
				}
			}
		}, 0.55f, false);
	}
}

void ARanPlayerController::HandleLoginResult(bool bSuccess, int32 ResultCode)
{
	if (bSuccess) return;
	if (ResultCode == -100)
	{
		// Auto-failover to next AgentServer channel (or port 7503 if only 7502 was listed!)
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				CurrentServerTryIndex++;
				if (CachedServerList.IsValidIndex(CurrentServerTryIndex))
				{
					const FRanGameServerInfo& Next = CachedServerList[CurrentServerTryIndex];
					HandleStatusChanged(FString::Printf(TEXT("Channel %d ปิดอยู่ — กำลังลองเชื่อมต่อ %s:%d..."), CurrentServerTryIndex - 1, *Next.ServerIP, Next.ServicePort));
					Net->ConnectAgentAndLogin(Next.ServerIP, Next.ServicePort, PendingUserId, PendingPassword, Next.ServerNumber);
					return;
				}
				else if (CurrentServerTryIndex == 1 && CachedServerList.Num() == 1 && CachedServerList[0].ServicePort == 7502)
				{
					HandleStatusChanged(FString::Printf(TEXT("พอร์ต 7502 ปิดการเชื่อมต่อ — กำลังลอง AgentServer สำรอง %s:7503..."), *CachedServerList[0].ServerIP));
					Net->ConnectAgentAndLogin(CachedServerList[0].ServerIP, 7503, PendingUserId, PendingPassword, 0);
					return;
				}
			}
		}
		ShowSoftBanner(3, TEXT("เซิร์ฟเวอร์เกมไม่ตอบสนอง"), TEXT("ลองกดปุ่มสีทอง 'ทดลองเล่นออฟไลน์ (47 แมพ)' เพื่อเข้าทดสอบได้ทันที"), 4.5f);
	}
	else if (ResultCode == 23)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Login] Account already online (Code=23)"));
		ShowSoftBanner(3, TEXT("ไอดีนี้กำลังออนไลน์อยู่"), TEXT("กรุณาออกจาก Client เดิม หรือใช้ปุ่ม 'ทดลองเล่นออฟไลน์'"), 4.2f);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[Login] Login failed ResultCode=%d"), ResultCode);
		ShowSoftBanner(1, TEXT("เข้าสู่ระบบไม่สำเร็จ"), TEXT("ตรวจสอบ UserID/รหัสผ่าน หรือกด 'ทดลองเล่นออฟไลน์'"), 4.0f);
	}
}

FReply ARanPlayerController::OnOfflineExploreClicked()
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->Disconnect();
		}
	}
	LocalCharProfile.CharName = PendingUserId.IsEmpty() ? TEXT("UEZEST_Hero") : PendingUserId;
	LocalCharProfile.Level = 99;
	LocalCharProfile.ClassFlags = 0x0002; // Swordsman default
	LocalCharProfile.Pow = 120;
	LocalCharProfile.Dex = 80;
	LocalCharProfile.Spi = 60;
	LocalCharProfile.Str = 90;
	LocalCharProfile.Sta = 70;
	LocalCharProfile.StatsPoint = 50;
	LocalCharProfile.SkillPoint = 30;
	LocalCharProfile.Money = 9999999;
	LocalVitals.HP = 2500; LocalVitals.MaxHP = 2500;
	LocalVitals.MP = 1200; LocalVitals.MaxMP = 1200;
	LocalVitals.SP = 800;  LocalVitals.MaxSP = 800;
	HandleJoinedWorld(1, 2, 0, FVector(-25.0f, -150.0f, 1130.0f));
	if (IsDevToolsEnabled())
	{
		ShowSoftBanner(2, TEXT("เข้าสู่โหมดออฟไลน์สำเร็จ!"), TEXT("กด [O] เพื่อเปิด DevTools, วาร์ปแมพ และปรับแต่งระบบ"), 4.5f);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnCharCardClicked(int32 CharId)
{
	if (SelectedCharId == CharId)
	{
		// Second click on already-selected card enters the world immediately
		return OnSelectCharacterClicked(CharId);
	}
	SelectedCharId = CharId;
	ApplyCharSelectPreview(CharId);
	HandleCharacterIdsReceived(AvailableCharacterIds);
	return FReply::Handled();
}

FReply ARanPlayerController::OnStartSelectedCharClicked()
{
	if (SelectedCharId > 0)
	{
		return OnSelectCharacterClicked(SelectedCharId);
	}
	if (AvailableCharacterIds.Num() > 0)
	{
		return OnSelectCharacterClicked(AvailableCharacterIds[0]);
	}
	return FReply::Handled();
}

void ARanPlayerController::RefreshCharCreateUI()
{
	static const TCHAR* SchoolNames[3] = { TEXT("Sacred Gate"), TEXT("Mystic Peak"), TEXT("Phoenix") };
	static const TCHAR* ClassNames[5] = { TEXT("หมัด"), TEXT("ดาบ"), TEXT("ธนู"), TEXT("พระ"), TEXT("ปืน") };
	const bool bIsFemale = (NewCharSexIdx == 1);
	const TCHAR* GenderName = bIsFemale ? TEXT("หญิง") : TEXT("ชาย");
	const int32 FaceCount = FRanCharacterAppearance::GetFaceCount(bIsFemale);
	const int32 HairCount = FRanCharacterAppearance::GetHairCount(bIsFemale);
	NewCharFaceIdx = FRanCharacterAppearance::NormalizeFaceIndex(bIsFemale, NewCharFaceIdx);
	NewCharHairIdx = FRanCharacterAppearance::NormalizeHairIndex(bIsFemale, NewCharHairIdx);

	if (NewCharSummaryText.IsValid())
	{
		NewCharSummaryText->SetText(FText::FromString(FString::Printf(
			TEXT("สถาบัน: %s | อาชีพ: %s | เพศ: %s"),
			SchoolNames[FMath::Clamp(NewCharSchoolIdx, 0, 2)],
			ClassNames[FMath::Clamp(NewCharClassIdx, 0, 4)],
			GenderName)));
	}
	if (NewCharFaceLabel.IsValid())
	{
		NewCharFaceLabel->SetText(FText::FromString(FString::Printf(
			TEXT("ใบหน้า: %02d / %02d"), NewCharFaceIdx + 1, FaceCount)));
	}
	if (NewCharHairLabel.IsValid())
	{
		NewCharHairLabel->SetText(FText::FromString(FString::Printf(
			TEXT("ทรงผม: #%02d (%d แบบ)"), NewCharHairIdx, HairCount)));
	}
	// Live 3D Character Preview on the Lobby stage!
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->SetGenderFemale(bIsFemale);
		RanChar->SetFaceStyle(NewCharFaceIdx);
		RanChar->SetHairStyle(NewCharHairIdx, NewCharHairColor);
		RanChar->SetWeaponType(NewCharClassIdx);
		RanChar->SetWeaponVisible(true);
	}
}

FReply ARanPlayerController::OnOpenCharCreateClicked()
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.60f);
	bCharCreateOpen = !bCharCreateOpen;
	RefreshCharCreateUI();
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnCancelCharCreateClicked()
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.60f);
	bCharCreateOpen = false;
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnSelectNewCharSchool(int32 SchoolIdx)
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	NewCharSchoolIdx = FMath::Clamp(SchoolIdx, 0, 2);
	RefreshCharCreateUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnSelectNewCharClass(int32 ClassIdx)
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	NewCharClassIdx = FMath::Clamp(ClassIdx, 0, 4);
	RefreshCharCreateUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleNewCharGender()
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	NewCharSexIdx = (NewCharSexIdx == 0) ? 1 : 0;
	const bool bIsFemale = (NewCharSexIdx == 1);
	NewCharFaceIdx = FRanCharacterAppearance::NormalizeFaceIndex(bIsFemale, NewCharFaceIdx);
	NewCharHairIdx = FRanCharacterAppearance::NormalizeHairIndex(bIsFemale, NewCharHairIdx);
	RefreshCharCreateUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnStepNewCharFace(int32 Delta)
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.50f);
	const bool bIsFemale = (NewCharSexIdx == 1);
	NewCharFaceIdx = FRanCharacterAppearance::NormalizeFaceIndex(bIsFemale, NewCharFaceIdx + Delta);
	RefreshCharCreateUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnStepNewCharHair(int32 Delta)
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.50f);
	const bool bIsFemale = (NewCharSexIdx == 1);
	const int32 MaxId = bIsFemale ? 23 : 22;
	int32 Candidate = NewCharHairIdx + Delta;
	if (Candidate < 0) Candidate = MaxId;
	else if (Candidate > MaxId) Candidate = 0;
	// Skip non-existent IDs (21 for Male, 22 for Female) cleanly in step direction
	if (!bIsFemale && Candidate == 21) Candidate += (Delta >= 0) ? 1 : -1;
	if (bIsFemale && Candidate == 22) Candidate += (Delta >= 0) ? 1 : -1;
	NewCharHairIdx = FRanCharacterAppearance::NormalizeHairIndex(bIsFemale, Candidate);
	RefreshCharCreateUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnConfirmCharCreateClicked()
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.65f);
	const FString CharName = NewCharNameBox.IsValid() ? NewCharNameBox->GetText().ToString().TrimStartAndEnd() : FString();
	if (CharName.Len() < 2)
	{
		ShowSoftBanner(1, TEXT("กรุณากรอกชื่อตัวละคร"), TEXT("ชื่อตัวละครต้องยาวอย่างน้อย 2 ตัวอักษร"), 3.0f);
		return FReply::Handled();
	}
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			// Map UE class index (0..4) + gender (0=M,1=F) to Juver2010 EMCHARINDEX
			int32 JuverIndex = NewCharClassIdx;
			if (NewCharClassIdx == 4) JuverIndex = (NewCharSexIdx == 0) ? 10 : 11; // Gunner M/W
			else if (NewCharSexIdx == 1)
			{
				if (NewCharClassIdx == 0) JuverIndex = 6;      // Brawler W
				else if (NewCharClassIdx == 1) JuverIndex = 7; // Swordsman W
				else if (NewCharClassIdx == 2) JuverIndex = 2; // Archer W
				else if (NewCharClassIdx == 3) JuverIndex = 3; // Shaman W
			}
			else
			{
				if (NewCharClassIdx == 0) JuverIndex = 0;      // Brawler M
				else if (NewCharClassIdx == 1) JuverIndex = 1; // Swordsman M
				else if (NewCharClassIdx == 2) JuverIndex = 8; // Archer M
				else if (NewCharClassIdx == 3) JuverIndex = 9; // Shaman M
			}
			Net->SendCreateCharacter(JuverIndex, NewCharSchoolIdx, NewCharSexIdx, NewCharHairIdx, NewCharFaceIdx, CharName, NewCharHairColor);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnDeleteSelectedCharClicked()
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.65f);
	if (SelectedCharId <= 0)
	{
		ShowSoftBanner(1, TEXT("ยังไม่ได้เลือกตัวละคร"), TEXT("กรุณาคลิกเลือกตัวละครที่ต้องการลบก่อน"), 3.0f);
		return FReply::Handled();
	}
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendDeleteCharacter(SelectedCharId, PendingPassword);
		}
	}
	return FReply::Handled();
}

void ARanPlayerController::HandleCharActionFeedback(bool bSuccess, const FString& Message)
{
	if (bSuccess)
	{
		bCharCreateOpen = false;
		if (NewCharNameBox.IsValid()) NewCharNameBox->SetText(FText::GetEmpty());
		PlayRanSfx(TEXT("SFX_Ran_LevelUp"), 0.70f);
		ShowSoftBanner(0, TEXT("ดำเนินการสำเร็จ"), Message, 3.5f);
	}
	else
	{
		ShowSoftBanner(1, TEXT("แจ้งเตือนระบบ"), Message, 3.8f);
	}
	RefreshUIState();
}

void ARanPlayerController::HandleCharacterIdsReceived(const TArray<int32>& CharacterIds)
{
	AvailableCharacterIds = CharacterIds;
	const bool bHoldCharSelect = FParse::Param(FCommandLine::Get(), TEXT("RanTestCharSelect"));
	if (bAutoTestMode && !bHoldCharSelect && CharacterIds.Num() > 0)
	{
		int32 PickIdx = 0;
		FParse::Value(FCommandLine::Get(), TEXT("RanTestCharIdx="), PickIdx);
		PickIdx = FMath::Clamp(PickIdx, 0, CharacterIds.Num() - 1);
		OnSelectCharacterClicked(CharacterIds[PickIdx]);
		return;
	}

	if (SelectedCharId <= 0 && CharacterIds.Num() > 0)
	{
		int32 PickIdx = 0;
		if (FParse::Value(FCommandLine::Get(), TEXT("RanTestCharIdx="), PickIdx))
		{
			PickIdx = FMath::Clamp(PickIdx, 0, CharacterIds.Num() - 1);
		}
		SelectedCharId = CharacterIds[PickIdx];
	}

	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo CardTitleFont = GetThaiFont(10);
	const FSlateFontInfo CardSubFont = GetThaiFont(8);

	if (CharButtonsContainer.IsValid())
	{
		CharButtonsContainer->ClearChildren();
		for (int32 CharId : CharacterIds)
		{
			const bool bSelected = (CharId == SelectedCharId);
			const FRanLobbyCharInfo* Info = LobbyCharCache.Find(CharId);
			const FString DisplayTitle = (Info && !Info->CharName.IsEmpty())
				? FString::Printf(TEXT("%s (Lv.%d)"), *Info->CharName, Info->Level)
				: FString::Printf(TEXT("ตัวละคร #%d"), CharId);
			FString ClassLabel = TEXT("นักสู้");
			if (Info)
			{
				if (Info->ClassFlags & (0x0001 | 0x0040)) ClassLabel = TEXT("หมัด (Brawler)");
				else if (Info->ClassFlags & (0x0002 | 0x0080)) ClassLabel = TEXT("ดาบ (Swordsman)");
				else if (Info->ClassFlags & (0x0004 | 0x0100)) ClassLabel = TEXT("ธนู (Archer)");
				else if (Info->ClassFlags & (0x0008 | 0x0200)) ClassLabel = TEXT("เวทย์ (Shaman)");
				else if (Info->ClassFlags & (0x0010 | 0x0020)) ClassLabel = TEXT("เอ็กซ์ตรีม (Extreme)");
				else if (Info->ClassFlags & (0x0400 | 0x0800)) ClassLabel = TEXT("ปืน (Gunner)");
				else if (Info->ClassFlags & (0x1000 | 0x2000)) ClassLabel = TEXT("แอสซาซิน (Assassin)");
				else if (Info->ClassFlags & (0x4000 | 0x8000)) ClassLabel = TEXT("ทริกเกอร์ (Tricker)");
			}
			const TCHAR* SchoolLabel = (Info && Info->School == 1) ? TEXT("MysticPeak") : ((Info && Info->School == 2) ? TEXT("Phoenix") : TEXT("SacredGate"));
			const FString SubTitle = Info
				? FString::Printf(TEXT("%s • สถาบัน %s"), *ClassLabel, SchoolLabel)
				: TEXT("สถาบัน SacredGate");
			CharButtonsContainer->AddSlot()
			.AutoHeight()
			.Padding(0, 3)
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(bSelected ? FLinearColor(0.92f, 0.94f, 0.98f, 0.95f) : FLinearColor(0.32f, 0.34f, 0.38f, 0.85f))
				.Padding(FMargin(1.0f))
				[
					SNew(SButton)
					.ButtonStyle(&SlotButtonStyle)
					.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnCharCardClicked, CharId))
					.ContentPadding(FMargin(8.0f, 6.0f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
						[
							SNew(SBox).WidthOverride(52.0f).HeightOverride(34.0f)
							[
								SNew(SBorder)
								.BorderImage(WhiteBrush)
								.BorderBackgroundColor(bSelected ? FLinearColor(0.35f, 0.45f, 0.58f, 0.95f) : FLinearColor(0.16f, 0.18f, 0.22f, 0.95f))
								.HAlign(HAlign_Center).VAlign(VAlign_Center)
								[
									SNew(STextBlock)
									.Font(CardTitleFont)
									.Text(FText::FromString(Info ? FString::Printf(TEXT("Lv.%d"), Info->Level) : FString::Printf(TEXT("#%d"), CharId)))
									.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.92f, 0.45f)))
								]
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock)
								.Font(CardTitleFont)
								.Text(FText::FromString(DisplayTitle))
								.ColorAndOpacity(FSlateColor(bSelected ? FLinearColor(1.0f, 0.95f, 0.55f) : FLinearColor(0.92f, 0.94f, 0.96f)))
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock)
								.Font(CardSubFont)
								.Text(FText::FromString(SubTitle))
								.ColorAndOpacity(FSlateColor(FLinearColor(0.72f, 0.76f, 0.82f)))
								.AutoWrapText(true)
							]
						]
					]
				]
			];
		}
	}
	if (SelectedCharId > 0)
	{
		ApplyCharSelectPreview(SelectedCharId);
	}
	bPhaseBMockActive = false;
	ClearHoldAndModalsUI();
	UIPhase = 1;
	FRanFoliageScatterManager::ClearFoliage(GetWorld());
	ApplyCurrentStyle3Visuals(false);
	RefreshUIState();
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->SetLobbyCameraMode(true, 164.0f);
	}
}

void ARanPlayerController::HandleJoinedWorld(int32 GaeaID, int32 MapMainID, int32 MapSubID, FVector RanWorldPos)
{
	CurrentGaeaID = GaeaID;
	CurrentMapMain = MapMainID;
	CurrentMapSub = MapSubID;
	UIPhase = 2;
	PrevLocalHP = -1;
	FRanVfxAudioManager::PreloadAllAssets(this);
	RefreshUIState();
	RefreshVitalsHUD();
	HandleStatusChanged(CurrentStatus);
	SwitchMapVisualGeometry(MapMainID, MapSubID);
	SpawnWarpGatesForCurrentMap();
	const FString JoinedMapName = URanNetBridgeSubsystem::GetRanMapName(MapMainID, MapSubID);
	UE_LOG(LogTemp, Log, TEXT("[System] Joined %s (%d,%d) GaeaID=%d"), *JoinedMapName, MapMainID, MapSubID, GaeaID);
	AppendChatLine(FString::Printf(TEXT("[System] เข้าสู่พื้นที่ %s"), *JoinedMapName));

	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->SetLobbyCameraMode(false);
		RanChar->TeleportToRanPos(RanWorldPos);
		FRanLevelEffectManager::UpdateEffectBudgetAndDistanceCulling(this, RanChar->GetActorLocation(), ActiveGraphicsQuality);
		FRanVfxAudioManager::UpdateMapAmbientSoundCulling(this, RanChar->GetActorLocation(), ActiveGraphicsQuality, 0.0f);
	}
	RefreshLocalPlayerNameplate();
	// Rebuild Style #3 foliage AFTER player teleportation so FocusCenter uses destination coordinates
	RebuildActiveMapFoliage();
	// Respawn grounded campus streetlamps & architectural night lights centered around the joined map plaza!
	FRanMapVisualsHelper::ClearNightLamps(this);
	ApplyLightingMood(LightingMood);
	ShowSoftBanner(2, FString::Printf(TEXT("เข้าสู่พื้นที่ %s"), *JoinedMapName), TEXT("คลิกซ้ายเดิน/โจมตี | คลิกขวาใช้สกิล/หมุนกล้อง | Space เก็บของ"), 3.5f);
	PlaySoftVfx(0);
	if (FParse::Param(FCommandLine::Get(), TEXT("RanTestTarget")))
	{
		AutoTestTargetTimer = 3.0f;
	}
}

static FVector RanSnapEntityToGround(UWorld* World, const FVector& InUEPos, float HalfHeight = 96.0f, const APawn* LocalPawn = nullptr)
{
	FVector Out = InUEPos;
	const double RefFloorZ = InUEPos.Z - static_cast<double>(HalfHeight);
	double FoundFloorZ = RefFloorZ;
	if (FRanRemotePlayerManager::FindWalkableFloorZ(World, InUEPos.X, InUEPos.Y, RefFloorZ + 180.0, RefFloorZ - 1200.0, RefFloorZ, LocalPawn, FoundFloorZ))
	{
		Out.Z = FoundFloorZ + static_cast<double>(HalfHeight);
		return Out;
	}
	if (FRanRemotePlayerManager::FindWalkableFloorZ(World, InUEPos.X, InUEPos.Y, RefFloorZ + 600.0, RefFloorZ - 2500.0, RefFloorZ, LocalPawn, FoundFloorZ))
	{
		Out.Z = FoundFloorZ + static_cast<double>(HalfHeight);
		return Out;
	}
	if (LocalPawn)
	{
		Out.Z = LocalPawn->GetActorLocation().Z;
	}
	return Out;
}

void ARanPlayerController::HandleCrowSpawned(const FRanCrowInfo& CrowInfo)
{
	if (SpawnedCrows.Contains(CrowInfo.GlobID)) return;

	const FVector CrowUEPos = RanSnapEntityToGround(GetWorld(), URanNetBridgeSubsystem::RanPosToUnrealPos(CrowInfo.RanPos) + FVector(0.0, 0.0, 52.0), 52.0f, GetPawn());
	FString CrowRealName = FString::Printf(TEXT("NPC/Mob (%d,%d)"), CrowInfo.NativeMainID, CrowInfo.NativeSubID);
	FString ChfAssetName;
	URanNetBridgeSubsystem* NetSubsystem = nullptr;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			NetSubsystem = Net;
			CrowRealName = Net->GetCrowName(CrowInfo.NativeMainID, CrowInfo.NativeSubID);
			ChfAssetName = Net->GetCrowChfAsset(CrowInfo.NativeMainID, CrowInfo.NativeSubID);
		}
	}
	const int32 InitHP = FMath::Max(CrowInfo.NowHP, 1);
	const int32 RegCrowType = NetSubsystem ? NetSubsystem->GetCrowTypeFromRegistry(CrowInfo.NativeMainID, CrowInfo.NativeSubID) : 0;
	const bool bIsZoneOrGateMarker =
		(RegCrowType == 8 || RegCrowType == 9) ||
		ChfAssetName.Contains(TEXT("npc_danmal")) ||
		ChfAssetName.Equals(TEXT("trans"), ESearchCase::IgnoreCase);
	bool bIsNpc = false;
	if (RegCrowType > 0)
	{
		// EMCROW: 1=NPC, 2=MOB, 5=PET, 6=SUMMON, 7=MATERIAL, 8=ZONE_NAME, 9=GATE_NAME
		bIsNpc = (RegCrowType == 1 || RegCrowType == 5 || RegCrowType == 7 || RegCrowType == 8 || RegCrowType == 9);
	}
	else
	{
		bIsNpc = bIsZoneOrGateMarker ||
			(NetSubsystem && NetSubsystem->HasCrowSaleOrShop(CrowInfo.NativeMainID, CrowInfo.NativeSubID)) ||
			ChfAssetName.StartsWith(TEXT("npc"));
	}
	const bool bIsBoss = !bIsNpc && ((InitHP >= 1500) || ChfAssetName.Contains(TEXT("boss")));
	const bool bHideHPBar = bIsZoneOrGateMarker || bIsNpc;
	const int32 EffectiveNativeCrowType = (RegCrowType > 0) ? RegCrowType : (bIsZoneOrGateMarker ? 8 : (bIsNpc ? 1 : 2));

	const FString BaseName = CrowRealName;
	const FString FullLabel = CrowRealName;
	const FName Tag(*FString::Printf(TEXT("CROW_%d"), CrowInfo.GlobID));

	UTexture2D* ChosenTex = bIsNpc ? FriendlyNpcTex.Get() : (bIsBoss ? BossMonsterTex.Get() : MonsterTex.Get());
	const FLinearColor CrowColor = bIsNpc
		? FLinearColor(0.92f, 0.78f, 0.20f)
		: (bIsBoss ? FLinearColor(0.55f, 0.10f, 0.65f) : FLinearColor(0.85f, 0.22f, 0.14f));
	const FColor NameColor = bIsNpc
		? FColor(110, 255, 130)
		: (bIsBoss ? FColor(255, 95, 220) : FColor(255, 180, 60));
	const float MeshScale = bIsBoss ? 1.28f : 1.0f;

	UTextRenderComponent* Nameplate = nullptr;
	USkeletalMeshComponent* SkelMesh = nullptr;
	UMaterialInstanceDynamic* BodyMat = nullptr;
	if (AActor* Actor = SpawnStylizedHumanoid(CrowUEPos, ChosenTex, CrowColor, FullLabel, NameColor, Tag, MeshScale, bIsNpc, Nameplate, SkelMesh, BodyMat))
	{
		// Step 3 (v3.3.0): 1:1 Authentic Crow (MainID,SubID) -> ALL 223 CrowsRigged & 100 NpcRigged skeletal meshes via CrowRigAssetMap, else Static CHF fallback
		const bool bUsedRiggedChf = FRanNpcAnimHelper::ApplyRiggedCrowOrNpcVisual(
			NetSubsystem, CrowInfo.NativeMainID, CrowInfo.NativeSubID, ChfAssetName, SkelMesh, Actor, MeshScale);

		if (!bUsedRiggedChf && !ChfAssetName.IsEmpty())
		{
			const FString MeshPath = FString::Printf(TEXT("/Game/RanChars/Crows/%s.%s"), *ChfAssetName, *ChfAssetName);
			if (UStaticMesh* RealCrowMesh = LoadObject<UStaticMesh>(nullptr, *MeshPath))
			{
				if (SkelMesh) SkelMesh->SetVisibility(false, true);
				if (UStaticMeshComponent* CrowRealComp = NewObject<UStaticMeshComponent>(Actor, TEXT("RealCrowChfMesh")))
				{
					CrowRealComp->SetupAttachment(Actor->GetRootComponent());
					CrowRealComp->SetStaticMesh(RealCrowMesh);
					CrowRealComp->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f));
					CrowRealComp->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
					CrowRealComp->SetRelativeScale3D(FVector(MeshScale * 0.54f));
					CrowRealComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					CrowRealComp->SetCastShadow(true);
					CrowRealComp->RegisterComponent();
					FRanNpcAnimHelper::NormalizeStaticCrowComponent(CrowRealComp, ChfAssetName, MeshScale);
				}
			}
		}

		// Attach crisp Screen-Space Thai+English Slate Nameplate via UWidgetComponent (zero [][] Thai boxes!)
		TSharedPtr<STextBlock> ThaiNameText;
		if (UWidgetComponent* NameWidget = NewObject<UWidgetComponent>(Actor, TEXT("ThaiNameplateWidget")))
		{
			NameWidget->SetupAttachment(Actor->GetRootComponent());
			NameWidget->SetRelativeLocation(FVector(0.0f, 0.0f, bIsBoss ? 98.0f : 68.0f));
			NameWidget->SetWidgetSpace(EWidgetSpace::Screen);
			NameWidget->SetDrawAtDesiredSize(true);
			NameWidget->SetPivot(FVector2D(0.5f, 1.0f));
			NameWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			const FSlateBrush* WBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
			NameWidget->SetSlateWidget(
				SNew(SBorder)
				.BorderImage(WBrush)
				.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f))
				.Padding(FMargin(2.0f, 1.0f))
				[
					SAssignNew(ThaiNameText, STextBlock)
					.Font(GetThaiFont(9))
					.Text(FText::FromString(FullLabel))
					.ColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(NameColor)))
					.Justification(ETextJustify::Center)
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
				]
			);
			NameWidget->RegisterComponent();
		}

		FSyncedEntity E;
		E.Actor = Actor;
		E.Nameplate = Nameplate;
		E.NameplateText = ThaiNameText;
		E.SkelMesh = SkelMesh;
		E.BodyMat = BodyMat;
		E.BaseColor = CrowColor;
		E.TargetUEPos = CrowUEPos;
		E.LastRanPos = CrowInfo.RanPos;
		E.DisplayName = BaseName;
		E.CrowType = bIsNpc ? 1 : 2;
		E.NativeCrowType = EffectiveNativeCrowType;
		E.bIsBoss = bIsBoss;
		E.bIsNpc = bIsNpc;
		E.bHideHPBar = bHideHPBar;
		E.EntityID = CrowInfo.GlobID;
		E.NativeMainID = CrowInfo.NativeMainID;
		E.NativeSubID = CrowInfo.NativeSubID;
		E.NowHP = InitHP;
		E.MaxHP = InitHP;
		SpawnedCrows.Add(CrowInfo.GlobID, E);
		if (bIsNpc)
		{
			for (int32 LampIdx = NightLampActors.Num() - 1; LampIdx >= 0; --LampIdx)
			{
				AActor* Lamp = NightLampActors[LampIdx].Get();
				if (!Lamp)
				{
					NightLampActors.RemoveAtSwap(LampIdx);
					continue;
				}
				if (Lamp->Tags.Contains(TEXT("RAN_NIGHT_POLE")) && FVector::Dist2D(Lamp->GetActorLocation(), CrowUEPos) < 250.0f)
				{
					TArray<UPointLightComponent*> LampLights;
					Lamp->GetComponents<UPointLightComponent>(LampLights);
					for (UPointLightComponent* PLC : LampLights)
					{
						NightLampLightComps.RemoveAll([PLC](const TWeakObjectPtr<UPointLightComponent>& Ptr) {
							return !Ptr.IsValid() || Ptr.Get() == PLC;
						});
					}
					Lamp->Destroy();
					NightLampActors.RemoveAtSwap(LampIdx);
					if (LastNightPoleCount > 0) --LastNightPoleCount;
				}
			}
		}
		HandleStatusChanged(CurrentStatus);
		FRanGraphicsOptimizer::OptimizeActor(Actor, ActiveGraphicsQuality);
	}
}

void ARanPlayerController::HandleCrowMoved(int32 GlobID, FVector CurPos, FVector TarPos)
{
	if (FSyncedEntity* Found = SpawnedCrows.Find(GlobID))
	{
		Found->LastRanPos = TarPos;
		Found->TargetUEPos = RanSnapEntityToGround(GetWorld(), URanNetBridgeSubsystem::RanPosToUnrealPos(TarPos) + FVector(0.0, 0.0, 52.0), 52.0f, GetPawn());
	}
}

void ARanPlayerController::HandleRemotePlayerSpawned(const FRanRemotePlayerInfo& PlayerInfo)
{
	if (!RemotePlayerManager.IsValid())
	{
		RemotePlayerManager = MakeShared<FRanRemotePlayerManager>();
	NpcAnimHelper = MakeShared<FRanNpcAnimHelper>();
	WarAndPetHelper = MakeShared<FRanWarAndPetHelper>();
	FRanClubEmblemManager::Get().EnsureInitialized();
	}
	RemotePlayerManager->SpawnOrUpdateRemotePlayer(this, PlayerInfo);
	if (const FSyncedEntity* Ent = SpawnedPlayers.Find(PlayerInfo.GaeaID))
	{
		if (AActor* RemoteActor = Ent->Actor.Get())
		{
			FRanGraphicsOptimizer::OptimizeActor(RemoteActor, ActiveGraphicsQuality);
		}
	}
}

void ARanPlayerController::HandleRemotePutOnUpdated(int32 GaeaID, int32 SlotIndex, int32 ReleaseSlot)
{
	if (RemotePlayerManager.IsValid())
	{
		RemotePlayerManager->HandlePutOnUpdated(this, GaeaID, SlotIndex, ReleaseSlot);
		if (const FSyncedEntity* Ent = SpawnedPlayers.Find(GaeaID))
		{
			if (AActor* RemoteActor = Ent->Actor.Get())
			{
				FRanGraphicsOptimizer::OptimizeActor(RemoteActor, ActiveGraphicsQuality);
			}
		}
	}
}

void ARanPlayerController::HandleRemotePutOnReleased(int32 GaeaID, int32 SlotIndex)
{
	if (RemotePlayerManager.IsValid())
	{
		RemotePlayerManager->HandlePutOnReleased(this, GaeaID, SlotIndex);
		if (const FSyncedEntity* Ent = SpawnedPlayers.Find(GaeaID))
		{
			if (AActor* RemoteActor = Ent->Actor.Get())
			{
				FRanGraphicsOptimizer::OptimizeActor(RemoteActor, ActiveGraphicsQuality);
			}
		}
	}
}

void ARanPlayerController::HandleRemotePutOnChanged(int32 GaeaID, bool bUseArmSub)
{
	if (RemotePlayerManager.IsValid())
	{
		RemotePlayerManager->HandlePutOnChanged(this, GaeaID, bUseArmSub);
		if (const FSyncedEntity* Ent = SpawnedPlayers.Find(GaeaID))
		{
			if (AActor* RemoteActor = Ent->Actor.Get())
			{
				FRanGraphicsOptimizer::OptimizeActor(RemoteActor, ActiveGraphicsQuality);
			}
		}
	}
}

void ARanPlayerController::HandleRemotePlayerAttacked(int32 AttackerGaeaID, int32 TargetCrowType, int32 TargetID, int32 AniSel)
{
	if (RemotePlayerManager.IsValid())
	{
		RemotePlayerManager->HandleRemoteAttacked(this, AttackerGaeaID, TargetCrowType, TargetID, AniSel);
	}
}

void ARanPlayerController::HandleRemoteVehicleChanged(int32 GaeaID, bool bActive)
{
	if (RemotePlayerManager.IsValid())
	{
		RemotePlayerManager->HandleVehicleChanged(this, GaeaID, bActive);
		if (const FSyncedEntity* Ent = SpawnedPlayers.Find(GaeaID))
		{
			if (AActor* RemoteActor = Ent->Actor.Get())
			{
				FRanGraphicsOptimizer::OptimizeActor(RemoteActor, ActiveGraphicsQuality);
			}
		}
	}
}

void ARanPlayerController::HandlePlayerMoved(int32 GaeaID, FVector CurPos, FVector TarPos)
{
	if (FSyncedEntity* Found = SpawnedPlayers.Find(GaeaID))
	{
		Found->TargetUEPos = FRanRemotePlayerManager::SnapPosToGround(this, TarPos, 52.0f);
	}
}

void ARanPlayerController::HandleChatReceived(int32 ChatType, const FString& SenderName, const FString& Message)
{
	int32 TabIdx = 0; // Normal / All
	if (ChatType == 4) TabIdx = 1;        // CHAT_TYPE_PRIVATE (Whisper / กระซิบ)
	else if (ChatType == 8) TabIdx = 2;   // Party / ปาร์ตี้
	else if (ChatType == 16) TabIdx = 3;  // Club / คลับ
	else if (ChatType == 32) TabIdx = 4;  // Alliance / พันธมิตร
	else if (ChatType == 128) TabIdx = 5; // Area / พื้นที่
	else if (ChatType >= 64) TabIdx = 6;  // System / ระบบ
	if (ChatType == 4)
	{
		AppendChatLine(Message, 1, SenderName, ChatType);
	}
	else
	{
		AppendChatLine(Message, TabIdx, SenderName, ChatType);
	}
	if (ChatType < 64 && !Message.IsEmpty())
	{
		int32 SourceGaeaID = -1;
		if (!SenderName.IsEmpty() && SenderName.Equals(LocalCharProfile.CharName, ESearchCase::IgnoreCase))
		{
			SourceGaeaID = CurrentGaeaID;
		}
		else if (!SenderName.IsEmpty())
		{
			for (const auto& Pair : SpawnedPlayers)
			{
				if (Pair.Value.DisplayName.Equals(SenderName, ESearchCase::IgnoreCase))
				{
					SourceGaeaID = Pair.Key;
					break;
				}
			}
		}
		if (SourceGaeaID > 0)
		{
			TriggerEmoticonFromChat(Message, SourceGaeaID);
		}
	}
}

void ARanPlayerController::HandleDamageReceived(int32 TargetCrowType, int32 TargetID, int32 Damage)
{
	HandleDamageFlagReceived(TargetCrowType, TargetID, Damage, 0);
}

void ARanPlayerController::HandleDamageFlagReceived(int32 TargetCrowType, int32 TargetID, int32 Damage, int32 DamageFlag)
{
	FVector DmgPos = FVector::ZeroVector;
	bool bHasPos = false;

	if (TargetCrowType == 0)
	{
		if (TargetID == CurrentGaeaID && GetPawn())
		{
			DmgPos = GetPawn()->GetActorLocation();
			bHasPos = true;
		}
		else if (FSyncedEntity* PC = SpawnedPlayers.Find(TargetID))
		{
			if (AActor* A = PC->Actor.Get()) { DmgPos = A->GetActorLocation(); bHasPos = true; }
			PC->NowHP = FMath::Max(0, PC->NowHP - Damage);
			UpdateEntityNameplate(*PC);
		}
	}
	else if (FSyncedEntity* Crow = SpawnedCrows.Find(TargetID))
	{
		if (AActor* A = Crow->Actor.Get()) { DmgPos = A->GetActorLocation(); bHasPos = true; }
		Crow->NowHP = FMath::Max(0, Crow->NowHP - Damage);
		ApplyEntityHitFlash(*Crow, (DamageFlag & (0x0002 | 0x0004)) != 0);
		UpdateEntityNameplate(*Crow);
		if (SelectedTargetID == TargetID && SelectedTargetCrowType == TargetCrowType)
		{
			SelectedTargetHP = Crow->NowHP;
			SelectedTargetMaxHP = Crow->MaxHP;
			RefreshTargetHUD();
		}
	}

	if (bHasPos)
	{
		const bool bCrit = (DamageFlag & (0x0002 | 0x0004)) != 0;
		const bool bBigHit = (Damage >= 200);
		if (bCrit)
		{
			SpawnFloatingText(DmgPos, FString::Printf(TEXT("CRIT! -%d"), Damage), FColor(255, 215, 0), 62.0f, 1.45f, 165.0f);
			FRanVfxAudioManager::TriggerCritCameraShake(this, 1.0f);
		}
		else
		{
			SpawnFloatingText(DmgPos, FString::Printf(TEXT("-%d"), Damage), bBigHit ? FColor(255, 215, 0) : FColor(255, 70, 70), bBigHit ? 56.0f : 44.0f);
		}
		FRanVfxAudioManager::SpawnHitSpark(this, DmgPos, bCrit);
		if (TargetCrowType == 0 && TargetID == CurrentGaeaID && Damage > 0)
		{
			PlayRanSfxAtLocation(TEXT("SFX_Ran_PC_Hurt"), DmgPos, 0.80f);
			if (ARanPlayerCharacter* LocalRan = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				LocalRan->TriggerHitRecoilAnim();
			}
		}
	}
	UE_LOG(LogTemp, Verbose, TEXT("[Combat] HIT Target #%d for %d DMG (Flag=0x%X)"), TargetID, Damage, DamageFlag);
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT DAMAGE_BRD CrowType=%d TargetID=%d Damage=%d Flag=0x%X"),
		TargetCrowType, TargetID, Damage, DamageFlag));
}

void ARanPlayerController::HandleVitalsUpdated(const FRanPlayerVitals& Vitals)
{
	if (UIPhase == 2 && PrevLocalHP > 0 && Vitals.HP == 0)
	{
		PlayRanSfx(TEXT("SFX_Ran_PC_Die"), 0.85f);
	}
	if (Vitals.HP <= 0)
	{
		if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
		{
			if (RanChar->GetActiveTransformSkinID() >= 0)
			{
				RanChar->SetTransformSkin(-1, FString());
			}
		}
	}
	PrevLocalHP = Vitals.HP;
	LocalVitals = Vitals;
	RefreshVitalsHUD();
	const float HpRatio = static_cast<float>(Vitals.HP) / static_cast<float>(FMath::Max(Vitals.MaxHP, 1));
	if (HpRatio < 0.25f && Vitals.HP > 0 && !bLowHpWarned)
	{
		bLowHpWarned = true;
		ShowSoftBanner(3, TEXT("คำเตือน: พลังชีวิต (HP) เหลือน้อย!"), TEXT("กด Q W E A S D เพื่อดื่มยาฟื้นฟูทันที"), 3.0f);
	}
	else if (HpRatio >= 0.35f)
	{
		bLowHpWarned = false;
	}
}

void ARanPlayerController::HandleExpUpdated(int64 NowExp)
{
	const int64 Delta = (LocalExp > 0) ? (NowExp - LocalExp) : 0;
	LocalExp = NowExp;
	RefreshVitalsHUD();
	if (Delta > 0)
	{
		AppendChatLine(FString::Printf(TEXT("[EXP] +%lld EXP (Total: %lld)"), Delta, NowExp));
		if (APawn* P = GetPawn())
		{
			SpawnFloatingText(P->GetActorLocation(), FString::Printf(TEXT("+%lld EXP"), Delta), FColor(120, 255, 140), 34.0f);
		}
	}
}

void ARanPlayerController::HandleMoneyUpdated(int64 TotalMoney, int64 DeltaPickup)
{
	LocalMoney = TotalMoney;
	RefreshVitalsHUD();
	if (DeltaPickup > 0)
	{
		PlayRanSfx(TEXT("SFX_Ran_Coin"), 0.78f);
		AppendChatLine(FString::Printf(TEXT("[Gold] +%lld Gold (Total: %lld)"), DeltaPickup, TotalMoney));
		if (APawn* P = GetPawn())
		{
			SpawnFloatingText(P->GetActorLocation(), FString::Printf(TEXT("+%lld Gold"), DeltaPickup), FColor(255, 225, 45), 36.0f);
		}
	}
}

void ARanPlayerController::HandleItemPickedUp(int32 ItemMainID, int32 ItemSubID)
{
	PlayRanSfx(TEXT("SFX_Ran_Loot"), 0.78f);
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			const FString ItemName = Net->GetItemName(ItemMainID, ItemSubID);
			AppendChatLine(FString::Printf(TEXT("[Loot] ได้รับ %s"), *ItemName));
		}
	}
}

void ARanPlayerController::HandleRemotePlayerHPUpdated(int32 GaeaID, int32 NowHP, int32 MaxHP)
{
	if (FSyncedEntity* PC = SpawnedPlayers.Find(GaeaID))
	{
		PC->NowHP = NowHP;
		PC->MaxHP = FMath::Max(MaxHP, 1);
		UpdateEntityNameplate(*PC);
		if (SelectedTargetCrowType == 0 && SelectedTargetID == GaeaID)
		{
			SelectedTargetHP = PC->NowHP;
			SelectedTargetMaxHP = PC->MaxHP;
			RefreshTargetHUD();
		}
	}
}

void ARanPlayerController::HandleCrowDamaged(int32 CrowGlobID, int32 Damage, int32 RemainingHP, int32 DamageFlag)
{
	if (FSyncedEntity* Crow = SpawnedCrows.Find(CrowGlobID))
	{
		const bool bCrit = (DamageFlag & (0x0002 | 0x0004)) != 0;
		Crow->NowHP = FMath::Max(0, RemainingHP);
		Crow->MaxHP = FMath::Max(Crow->MaxHP, Crow->NowHP);
		ApplyEntityHitFlash(*Crow, bCrit);
		UpdateEntityNameplate(*Crow);

		if (AActor* A = Crow->Actor.Get())
		{
			const FVector CrowLoc = A->GetActorLocation();
			if (bCrit)
			{
				SpawnFloatingText(CrowLoc, FString::Printf(TEXT("CRIT! -%d"), Damage), FColor(255, 215, 0), 62.0f, 1.45f, 165.0f);
				FRanVfxAudioManager::TriggerCritCameraShake(this, 1.0f);
			}
			else
			{
				SpawnFloatingText(CrowLoc, FString::Printf(TEXT("-%d"), Damage), FColor(255, 85, 65), 44.0f);
			}
			FRanVfxAudioManager::SpawnHitSpark(this, CrowLoc, bCrit);

			if (Crow->NowHP <= 0)
			{
				const bool bWasDead = Crow->bIsDead;
				Crow->bIsDead = true;
				if (!bWasDead)
				{
					PlayRanSfxAtLocation(Crow->bIsBoss ? TEXT("SFX_Ran_Boss_Die") : TEXT("SFX_Ran_Mob_Die"), CrowLoc, Crow->bIsBoss ? 0.90f : 0.78f);
				}
				if (USkeletalMeshComponent* Skel = Crow->SkelMesh.Get())
				{
					const float DieScale = Crow->bIsBoss ? 1.28f : 1.0f;
					FRanNpcAnimHelper::PlayEntityClip(Skel, TEXT("Die"), false, 1.0f, DieScale);
				}
			}
			else if (Damage > 0)
			{
				PlayRanSfxAtLocation(Crow->bIsBoss ? TEXT("SFX_Ran_Boss_Hit") : TEXT("SFX_Ran_Mob_Hit"), CrowLoc, Crow->bIsBoss ? 0.80f : 0.68f);
			}
		}

		if (SelectedTargetID == CrowGlobID && SelectedTargetCrowType != 0)
		{
			SelectedTargetHP = Crow->NowHP;
			SelectedTargetMaxHP = Crow->MaxHP;
			RefreshTargetHUD();
		}
	}
}

void ARanPlayerController::HandleAttackAvoided(int32 TargetCrowType, int32 TargetID)
{
	FVector Pos = FVector::ZeroVector;
	bool bHasPos = false;

	if (TargetCrowType == 0 && TargetID == CurrentGaeaID && GetPawn())
	{
		Pos = GetPawn()->GetActorLocation();
		bHasPos = true;
	}
	else if (TargetCrowType == 0)
	{
		if (FSyncedEntity* PC = SpawnedPlayers.Find(TargetID))
		{
			if (AActor* A = PC->Actor.Get()) { Pos = A->GetActorLocation(); bHasPos = true; }
		}
	}
	else if (FSyncedEntity* Crow = SpawnedCrows.Find(TargetID))
	{
		if (AActor* A = Crow->Actor.Get()) { Pos = A->GetActorLocation(); bHasPos = true; }
	}

	if (bHasPos)
	{
		SpawnFloatingText(Pos, TEXT("MISS"), FColor(210, 220, 235), 38.0f);
	}
}

void ARanPlayerController::HandleDropItemSpawned(const FRanDropItemInfo& ItemInfo)
{
	if (SpawnedItems.Contains(ItemInfo.GlobID)) return;

	// v4.9.3: Snap RanPos cleanly to walkable floor (HalfHeight=0 so bottom of SM_Drop_* sits flush on ground!)
	const FVector Pos = FRanRemotePlayerManager::SnapPosToGround(this, ItemInfo.RanPos, 0.0f);
	FString ItemName = FString::Printf(TEXT("Item (%d,%d)"), ItemInfo.NativeMainID, ItemInfo.NativeSubID);
	FString DropMeshPath;
	FString DropEgpStem;
	bool bIsRareDrop = false;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			ItemName = Net->GetItemName(ItemInfo.NativeMainID, ItemInfo.NativeSubID);
			DropMeshPath = Net->GetItemDropMeshPath(ItemInfo.NativeMainID, ItemInfo.NativeSubID, bIsRareDrop);
			DropEgpStem = Net->GetItemDropEgpStem(ItemInfo.NativeMainID, ItemInfo.NativeSubID);
		}
	}
	const FString Label = (ItemInfo.TurnNum > 1)
		? FString::Printf(TEXT("%s (%d)"), *ItemName, ItemInfo.TurnNum)
		: ItemName;
	const FName Tag(*FString::Printf(TEXT("ITEM_%d"), ItemInfo.GlobID));

	UTextRenderComponent* Nameplate = nullptr;
	if (AActor* Actor = SpawnDroppedLootActor(Pos, false, Label, Tag, Nameplate, DropMeshPath, bIsRareDrop))
	{
		SpawnedItems.Add(ItemInfo.GlobID, { Actor, Nameplate, 3, ItemInfo.GlobID, Label });
		if (!DropEgpStem.IsEmpty())
		{
			FRanVfxAudioManager::SpawnPersistentDropEgpAura(GetWorld(), ItemInfo.GlobID, DropEgpStem, Pos);
		}
		FRanGraphicsOptimizer::OptimizeActor(Actor, ActiveGraphicsQuality);
		AppendChatLine(FString::Printf(TEXT("[Drop] พบ %s (คลิกหรือกด Space เพื่อเก็บ)"), *Label));
		RefreshVitalsHUD();
	}
}

void ARanPlayerController::HandleDropMoneySpawned(const FRanDropMoneyInfo& MoneyInfo)
{
	if (SpawnedMoney.Contains(MoneyInfo.GlobID)) return;

	// v4.9.3: Snap RanPos cleanly to walkable floor (HalfHeight=0 so coin pile sits flush on ground!)
	const FVector Pos = FRanRemotePlayerManager::SnapPosToGround(this, MoneyInfo.RanPos, 0.0f);
	const FString Label = FString::Printf(TEXT("%lld Gold"), MoneyInfo.Amount);
	const FName Tag(*FString::Printf(TEXT("MONEY_%d"), MoneyInfo.GlobID));
	const FString DropMeshPath = URanNetBridgeSubsystem::GetMoneyDropMeshPath(MoneyInfo.Amount);

	UTextRenderComponent* Nameplate = nullptr;
	if (AActor* Actor = SpawnDroppedLootActor(Pos, true, Label, Tag, Nameplate, DropMeshPath, false))
	{
		SpawnedMoney.Add(MoneyInfo.GlobID, { Actor, Nameplate, 4, MoneyInfo.GlobID, Label });
		FRanGraphicsOptimizer::OptimizeActor(Actor, ActiveGraphicsQuality);
		AppendChatLine(FString::Printf(TEXT("[Drop] พบ %s (คลิกหรือกด Space เพื่อเก็บ)"), *Label));
		RefreshVitalsHUD();
	}
}

void ARanPlayerController::HandleEntityRemoved(int32 CrowType, int32 EntityID)
{
	if (CrowType == 0) // CROW_PC
	{
		if (RemotePlayerManager.IsValid())
		{
			RemotePlayerManager->RemoveRemotePlayer(EntityID);
		}
		NearbyPMarketStalls.Remove(EntityID);
		if (ActiveInspectSellerID == EntityID)
		{
			ActiveBrowsePMarketItems.Empty();
			ActiveInspectSellerID = 0;
		}
		if (FSyncedEntity* PC = SpawnedPlayers.Find(EntityID))
		{
			if (AActor* A = PC->Actor.Get()) A->Destroy();
			SpawnedPlayers.Remove(EntityID);
		}
		if (bPMarketWindowOpen)
		{
			RefreshPhase3EconomyUI();
		}
	}
	else if (CrowType == 1 || CrowType == 2) // CROW_NPC / CROW_MOB
	{
		if (FSyncedEntity* Crow = SpawnedCrows.Find(EntityID))
		{
			if (AActor* A = Crow->Actor.Get())
			{
				FRanVfxAudioManager::StopLoopingAnimAudioForActor(A);
				A->Destroy();
			}
			SpawnedCrows.Remove(EntityID);
			if (NpcAnimHelper.IsValid()) NpcAnimHelper->HandleEntityRemoved(EntityID);
		}
	}
	else if (CrowType == 3) // CROW_ITEM
	{
		FRanVfxAudioManager::RemovePersistentDropEgpAura(EntityID);
		if (FDroppedLoot* Item = SpawnedItems.Find(EntityID))
		{
			if (AActor* A = Item->Actor.Get()) A->Destroy();
			SpawnedItems.Remove(EntityID);
			RefreshVitalsHUD();
		}
	}
	else if (CrowType == 4) // CROW_MONEY
	{
		if (FDroppedLoot* Money = SpawnedMoney.Find(EntityID))
		{
			if (AActor* A = Money->Actor.Get()) A->Destroy();
			SpawnedMoney.Remove(EntityID);
			RefreshVitalsHUD();
		}
	}

	if (SelectedTargetID == EntityID && (SelectedTargetCrowType == CrowType || (SelectedTargetCrowType == 2 && CrowType == 1)))
	{
		ClearTarget();
	}
	HandleStatusChanged(CurrentStatus);
}

void ARanPlayerController::HandleSkillsReceived(const TArray<FRanSkillInfo>& Skills)
{
	LocalSkills = Skills;
	if (bQuickbarSyncedFromServer)
	{
		// Never overwrite server-synced SkillHotbar bindings; only sync skill levels from LocalSkills!
		for (FHotbarSkillSlot& S : SkillHotbar)
		{
			if (S.MainID >= 0 && S.SubID >= 0)
			{
				S.Level = FRanQuickbarSync::FindSkillLevel(this, S.MainID, S.SubID);
			}
			else
			{
				S.Level = 0;
			}
		}
		RefreshHotbarUI();
	}
	else
	{
		SwitchSkillTrayPage(ActiveSkillTrayPage);
	}
	RefreshSkillWindowUI();
	AppendChatLine(FString::Printf(TEXT("[Skills] โหลดทักษะ %d สกิล (สลับหน้า F1-F4 ได้)"), Skills.Num()), 6);
}

void ARanPlayerController::HandleInvenItemReceived(const FRanInvenItemInfo& ItemInfo)
{
	// Upsert in LocalInventory by (PosX, PosY) without duplicating
	bool bUpdated = false;
	for (FRanInvenItemInfo& Existing : LocalInventory)
	{
		if (Existing.PosX == ItemInfo.PosX && Existing.PosY == ItemInfo.PosY)
		{
			Existing = ItemInfo;
			bUpdated = true;
			break;
		}
	}
	if (!bUpdated)
	{
		LocalInventory.Add(ItemInfo);
	}
	FRanQuickbarSync::NotifyInvenItemReceived(ItemInfo.PosX, ItemInfo.PosY, ItemInfo.MainID, ItemInfo.SubID, ItemInfo.TurnNum);
	RefreshInventoryUI();

	if (bPendingHoldTradeDeposit && bTradeWindowOpen && !bMyTradeLocked)
	{
		bPendingHoldTradeDeposit = false;
		if (URanNetBridgeSubsystem* TradeNet = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			TradeNet->SendTradeInsertItem(PendingHoldTradeCell.X, PendingHoldTradeCell.Y, ItemInfo.PosX, ItemInfo.PosY);
		}
		PendingHoldTradeCell = FIntPoint(-1, -1);
	}

	if (bQuickbarSyncedFromServer)
	{
		// Authoritative server quickbar: never auto-populate PotionHotbar; recompute live (PosX, PosY) & stack totals
		FRanQuickbarSync::RecomputePotionHotbarCounts(this);
		RefreshHotbarUI();
		return;
	}

	// Legacy offline fallback (-RanTestMarket etc.): auto-populate Q/W/E/A/S/D with ITEM_CURE (2)
	bool bIsConsumableCure = false;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		FString Stem; int32 IX = 0, IY = 0, IType = -1;
		if (Net->GetItemIconInfo(ItemInfo.MainID, ItemInfo.SubID, Stem, IX, IY, IType))
		{
			bIsConsumableCure = (IType == 2); // ITEM_CURE
		}
	}
	for (int32 i = 0; i < PotionHotbar.Num(); ++i)
	{
		if (PotionHotbar[i].PosX == ItemInfo.PosX && PotionHotbar[i].PosY == ItemInfo.PosY)
		{
			PotionHotbar[i].Count = ItemInfo.TurnNum;
			RefreshHotbarUI();
			return;
		}
	}
	if (bIsConsumableCure)
	{
		for (int32 i = 0; i < PotionHotbar.Num(); ++i)
		{
			if (PotionHotbar[i].PosX < 0)
			{
				PotionHotbar[i].PosX = ItemInfo.PosX;
				PotionHotbar[i].PosY = ItemInfo.PosY;
				PotionHotbar[i].MainID = ItemInfo.MainID;
				PotionHotbar[i].SubID = ItemInfo.SubID;
				PotionHotbar[i].Count = ItemInfo.TurnNum;
				PotionHotbar[i].IconBrush.Reset();
				RefreshHotbarUI();
				return;
			}
		}
	}
}

void ARanPlayerController::HandleDrugCountUpdated(int32 PosX, int32 PosY, int32 TurnNum)
{
	for (int32 i = LocalInventory.Num() - 1; i >= 0; --i)
	{
		if (LocalInventory[i].PosX == PosX && LocalInventory[i].PosY == PosY)
		{
			if (TurnNum <= 0) LocalInventory.RemoveAt(i);
			else LocalInventory[i].TurnNum = TurnNum;
			RefreshInventoryUI();
			break;
		}
	}
	if (bQuickbarSyncedFromServer)
	{
		FRanQuickbarSync::RecomputePotionHotbarCounts(this);
		RefreshHotbarUI();
		return;
	}
	for (FPotionSlot& Slot : PotionHotbar)
	{
		if (Slot.PosX == PosX && Slot.PosY == PosY)
		{
			Slot.Count = TurnNum;
			RefreshHotbarUI();
			break;
		}
	}
}

void ARanPlayerController::HandleQuickbarSynced(int32 ActiveSkillSlot, const TArray<FRanQuickbarSkillSlot>& InSkillQuickSlots, const TArray<FRanQuickbarActionSlot>& InActionQuickSlots)
{
	SkillQuickSlots.Init(FRanQuickbarSkillSlot(), 40);
	for (int32 i = 0; i < FMath::Min(40, InSkillQuickSlots.Num()); ++i)
	{
		SkillQuickSlots[i] = InSkillQuickSlots[i];
	}

	ActionQuickSlots.Init(FRanQuickbarActionSlot(), 6);
	for (int32 i = 0; i < FMath::Min(6, InActionQuickSlots.Num()); ++i)
	{
		ActionQuickSlots[i] = InActionQuickSlots[i];
	}

	bQuickbarSyncedFromServer = true;
	ActiveSkillQuickSlot = FMath::Clamp(ActiveSkillSlot, 0, 39);
	const int32 SyncedPage = FMath::Clamp(ActiveSkillQuickSlot / 10, 0, 3);

	if (QuickBarSwapButtonBox.IsValid())
	{
		QuickBarSwapButtonBox->SetEnabled(false);
		QuickBarSwapButtonBox->SetVisibility(EVisibility::Collapsed);
	}

	for (int32 i = 0; i < PotionHotbar.Num(); ++i)
	{
		const FRanQuickbarActionSlot& Src = ActionQuickSlots.IsValidIndex(i) ? ActionQuickSlots[i] : FRanQuickbarActionSlot();
		if (Src.IsValid())
		{
			if (PotionHotbar[i].MainID != Src.MainID || PotionHotbar[i].SubID != Src.SubID)
			{
				PotionHotbar[i].IconBrush.Reset();
			}
			PotionHotbar[i].MainID = Src.MainID;
			PotionHotbar[i].SubID = Src.SubID;
		}
		else
		{
			PotionHotbar[i].MainID = -1;
			PotionHotbar[i].SubID = -1;
			PotionHotbar[i].PosX = -1;
			PotionHotbar[i].PosY = -1;
			PotionHotbar[i].Count = 0;
			PotionHotbar[i].IconBrush.Reset();
		}
	}

	FRanQuickbarSync::RecomputePotionHotbarCounts(this);
	SwitchSkillTrayPage(SyncedPage);
}

void ARanPlayerController::HandleQuickbarReset()
{
	FRanQuickbarSync::NotifyQuickbarReset();

	LocalInventory.Reset();
	LocalSkills.Reset();
	SkillQuickSlots.Init(FRanQuickbarSkillSlot(), 40);
	ActionQuickSlots.Init(FRanQuickbarActionSlot(), 6);
	bQuickbarSyncedFromServer = false;
	ActiveSkillQuickSlot = 0;
	ActiveSkillTrayPage = 0;
	ActiveQuickBarPage = 0;

	for (FHotbarSkillSlot& S : SkillHotbar)
	{
		S.MainID = -1;
		S.SubID = -1;
		S.Level = 0;
		S.CooldownRemaining = 0.0f;
		S.IconBrush.Reset();
	}
	for (FPotionSlot& P : PotionHotbar)
	{
		P.PosX = -1;
		P.PosY = -1;
		P.MainID = -1;
		P.SubID = -1;
		P.Count = 0;
		P.CooldownRemaining = 0.0f;
		P.IconBrush.Reset();
	}

	if (QuickBarSwapButtonBox.IsValid())
	{
		QuickBarSwapButtonBox->SetEnabled(true);
		QuickBarSwapButtonBox->SetVisibility(EVisibility::Visible);
	}

	RefreshTabVisuals();
	RefreshHotbarUI();
	RefreshInventoryUI();
	RefreshSkillWindowUI();
}

void ARanPlayerController::HandleSkillQuickUpdated(int32 Slot, int32 MainID, int32 SubID)
{
	if (SkillQuickSlots.IsValidIndex(Slot))
	{
		SkillQuickSlots[Slot].MainID = MainID;
		SkillQuickSlots[Slot].SubID = SubID;
	}
	if ((Slot / 10) == ActiveSkillTrayPage)
	{
		const int32 LocalSlot = Slot % 10;
		if (SkillHotbar.IsValidIndex(LocalSlot))
		{
			SkillHotbar[LocalSlot].IconBrush.Reset();
			if (MainID >= 0 && SubID >= 0)
			{
				SkillHotbar[LocalSlot].MainID = MainID;
				SkillHotbar[LocalSlot].SubID = SubID;
				SkillHotbar[LocalSlot].Level = FRanQuickbarSync::FindSkillLevel(this, MainID, SubID);
			}
			else
			{
				SkillHotbar[LocalSlot].MainID = -1;
				SkillHotbar[LocalSlot].SubID = -1;
				SkillHotbar[LocalSlot].Level = 0;
			}
			RefreshHotbarUI();
		}
	}
	FRanQuickbarSync::NotifySkillQuickUpdated(Slot, MainID, SubID);
}

void ARanPlayerController::HandleActionQuickUpdated(int32 Slot, int32 Act, int32 MainID, int32 SubID)
{
	if (ActionQuickSlots.IsValidIndex(Slot))
	{
		ActionQuickSlots[Slot].Act = Act;
		ActionQuickSlots[Slot].MainID = MainID;
		ActionQuickSlots[Slot].SubID = SubID;
	}
	if (PotionHotbar.IsValidIndex(Slot))
	{
		if (Act != 0 && MainID >= 0 && SubID >= 0)
		{
			if (PotionHotbar[Slot].MainID != MainID || PotionHotbar[Slot].SubID != SubID)
			{
				PotionHotbar[Slot].IconBrush.Reset();
			}
			PotionHotbar[Slot].MainID = MainID;
			PotionHotbar[Slot].SubID = SubID;
		}
		else
		{
			PotionHotbar[Slot].PosX = -1;
			PotionHotbar[Slot].PosY = -1;
			PotionHotbar[Slot].MainID = -1;
			PotionHotbar[Slot].SubID = -1;
			PotionHotbar[Slot].Count = 0;
			PotionHotbar[Slot].IconBrush.Reset();
		}
		FRanQuickbarSync::RecomputePotionHotbarCounts(this);
		RefreshHotbarUI();
	}
	FRanQuickbarSync::NotifyActionQuickUpdated(Slot, Act, MainID, SubID);
}

void ARanPlayerController::HandleInvenItemRemoved(int32 PosX, int32 PosY)
{
	for (int32 i = LocalInventory.Num() - 1; i >= 0; --i)
	{
		if (LocalInventory[i].PosX == PosX && LocalInventory[i].PosY == PosY)
		{
			LocalInventory.RemoveAt(i);
		}
	}
	RefreshInventoryUI();
	if (bQuickbarSyncedFromServer)
	{
		FRanQuickbarSync::RecomputePotionHotbarCounts(this);
		RefreshHotbarUI();
	}
	else
	{
		for (FPotionSlot& Slot : PotionHotbar)
		{
			if (Slot.PosX == PosX && Slot.PosY == PosY)
			{
				Slot.PosX = -1;
				Slot.PosY = -1;
				Slot.Count = 0;
			}
		}
		RefreshHotbarUI();
	}
}

void ARanPlayerController::HandleHoldItemChanged(bool bHolding, int32 MainID, int32 SubID)
{
	FRanQuickbarSync::NotifyHoldItemChanged(bHolding, MainID, SubID);
	RefreshFloatingHoldCursor();
	if (bInventoryOpen) RefreshInventoryUI();
	if (bCharacterOpen) RefreshCharacterUI();
	if (bStorageOpen || bTradeWindowOpen || bPMarketWindowOpen) RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleQuickbarNotice(const FString& Message)
{
	AppendChatLine(Message, 6);
}

void ARanPlayerController::HandleSkillBroadcast(int32 CasterCrowType, int32 CasterID, int32 SkillMainID, int32 SkillSubID, FVector TargetRanPos)
{
	const FVector VfxPos = URanNetBridgeSubsystem::RanPosToUnrealPos(TargetRanPos) + FVector(0.0, 0.0, 25.0);
	const bool bIsLocalPlayer = (CasterCrowType == 0 && CasterID == CurrentGaeaID);

	FVector CasterPos = VfxPos;
	if (bIsLocalPlayer && GetPawn())
	{
		CasterPos = GetPawn()->GetActorLocation();
	}
	else if (CasterCrowType == 0)
	{
		if (const FSyncedEntity* PC = SpawnedPlayers.Find(CasterID))
		{
			if (AActor* A = PC->Actor.Get()) CasterPos = A->GetActorLocation();
		}
	}
	else if (const FSyncedEntity* Crow = SpawnedCrows.Find(CasterID))
	{
		if (AActor* A = Crow->Actor.Get()) CasterPos = A->GetActorLocation();
	}

	if (!bIsLocalPlayer)
	{
		TriggerSkillVfxForSkill(SkillMainID, SkillSubID, VfxPos, CasterPos);
	}

	// Step 1: Trigger authentic rigged Crow or Remote PC Skill animation!
	if (CasterCrowType == 0)
	{
		if (RemotePlayerManager.IsValid())
		{
			RemotePlayerManager->HandleRemoteSkill(this, CasterID, SkillMainID, SkillSubID, TargetRanPos);
		}
	}
	else
	{
		if (FSyncedEntity* Crow = SpawnedCrows.Find(CasterID))
		{
			if (!Crow->bIsDead)
			{
				if (USkeletalMeshComponent* Skel = Crow->SkelMesh.Get())
				{
					const float CrowScale = Crow->bIsBoss ? 1.28f : 1.0f;
					if (FRanNpcAnimHelper::PlayEntityClip(Skel, TEXT("Skill"), false, 1.1f, CrowScale))
					{
						Crow->ActionAnimTimer = 0.95f;
						Crow->bIsWalking = false;
					}
				}
			}
		}
	}
}

void ARanPlayerController::HandleSkillFeedback(int32 FeedbackCode, const FString& TargetName)
{
	if (FeedbackCode != 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[Skill] Feedback code=%d Target='%s'"), FeedbackCode, *TargetName);
		AppendChatLine(TEXT("[Skill] ไม่สามารถใช้ทักษะนี้ได้ในขณะนี้"));
	}
}

void ARanPlayerController::SpawnSkillVfxRing(const FVector& WorldPos, const FLinearColor& Color, float MaxScale, float Duration, const TCHAR* ForcedTexturePath)
{
	if (!GetWorld()) return;

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Ring = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), WorldPos, FRotator::ZeroRotator, SP);
	if (!Ring) return;

	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(Ring, TEXT("SkillVfxRing"));
	if (UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
	{
		Comp->SetStaticMesh(PlaneMesh);
	}
	Comp->SetWorldScale3D(FVector(1.0f, 1.0f, 1.0f));
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (UMaterialInterface* EffMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RAN_Effect_Additive.M_RAN_Effect_Additive")))
	{
		if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(EffMat, Ring))
		{
			static const TCHAR* EffTextures[6] = {
				TEXT("/Game/RanEffects/T_Eff_Circle1.T_Eff_Circle1"),
				TEXT("/Game/RanEffects/T_Eff_Slash.T_Eff_Slash"),
				TEXT("/Game/RanEffects/T_Eff_Nova.T_Eff_Nova"),
				TEXT("/Game/RanEffects/T_Eff_Flare.T_Eff_Flare"),
				TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining"),
				TEXT("/Game/RanEffects/T_Eff_Circle2.T_Eff_Circle2")
			};
			static int32 EffIdx = 0;
			const TCHAR* TexPath = (ForcedTexturePath && ForcedTexturePath[0] != 0) ? ForcedTexturePath : EffTextures[(EffIdx++) % 6];
			if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, TexPath))
			{
				M->SetTextureParameterValue(TEXT("EffectTex"), Tex);
			}
			M->SetVectorParameterValue(TEXT("TintColor"), Color * 2.5f);
			Comp->SetMaterial(0, M);
		}
	}
	else if (UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(BaseMat, Ring))
		{
			M->SetVectorParameterValue(TEXT("Color"), Color);
			Comp->SetMaterial(0, M);
		}
	}
	Ring->SetRootComponent(Comp);
	Comp->RegisterComponent();
	Ring->SetActorLocationAndRotation(WorldPos, FRotator::ZeroRotator);

	// Capped UE5 Dynamic Skill Light Bounce Pool (max 4 concurrent, 0 on Low)
	FRanVfxAudioManager::SpawnDynamicSkillLight(GetWorld(), WorldPos + FVector(0.0, 0.0, 95.0), Color, 14000.0f, 560.0f, Duration);

	ActiveSkillVfx.Add({ Ring, 0.0f, Duration, MaxScale, 55.0f });
}

void ARanPlayerController::UpdateSkillVfx(float DeltaTime)
{
	for (int32 i = ActiveSkillVfx.Num() - 1; i >= 0; --i)
	{
		FSkillVfxRing& V = ActiveSkillVfx[i];
		V.Age += DeltaTime;
		AActor* A = V.Actor.Get();
		if (!A || V.Age >= V.Duration)
		{
			if (A) A->Destroy();
			ActiveSkillVfx.RemoveAtSwap(i);
			continue;
		}
		const float Alpha = FMath::Clamp(V.Age / V.Duration, 0.0f, 1.0f);
		const float Scale = FMath::Lerp(0.5f, V.MaxScale, Alpha);
		A->SetActorScale3D(FVector(Scale, Scale, FMath::Lerp(0.08f, 0.01f, Alpha)));
		A->AddActorWorldOffset(FVector(0.0, 0.0, V.RiseSpeed * DeltaTime));
	}
}

UTexture2D* ARanPlayerController::LoadRanUiTexture(const FString& FileStem)
{
	if (FileStem.IsEmpty()) return nullptr;
	FString CleanStem = FileStem.TrimStartAndEnd();
	CleanStem.ReplaceInline(TEXT("\\"), TEXT("/"));
	for (const TCHAR* Ext : { TEXT(".dds"), TEXT(".tga"), TEXT(".png"), TEXT(".bmp") })
	{
		if (CleanStem.EndsWith(Ext, ESearchCase::IgnoreCase))
		{
			CleanStem.LeftChopInline(FCString::Strlen(Ext));
			break;
		}
	}
	const FString Key = CleanStem.ToLower();
	if (TObjectPtr<UTexture2D>* Cached = LoadedRanUiTextures.Find(Key))
	{
		return Cached->Get();
	}

	UTexture2D* Tex = nullptr;
	const FString RanUiDir = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("RanUI"));
	const TArray<FString> FileCandidates = {
		FPaths::Combine(RanUiDir, Key + TEXT(".png")),
		FPaths::Combine(RanUiDir, CleanStem + TEXT(".png")),
		FPaths::Combine(RanUiDir, TEXT("T_Icon_") + Key + TEXT(".png")),
		FPaths::Combine(FPaths::ProjectContentDir(), TEXT("RanIcons"), Key + TEXT(".png"))
	};
	for (const FString& Path : FileCandidates)
	{
		if (FPaths::FileExists(Path))
		{
			Tex = FImageUtils::ImportFileAsTexture2D(Path);
			if (Tex) break;
		}
	}

	if (!Tex && !Key.Contains(TEXT("/")))
	{
		const TArray<FString> AssetCandidates = {
			FString::Printf(TEXT("/Game/RanUI/%s.%s"), *Key, *Key),
			FString::Printf(TEXT("/Game/RanUI/T_Icon_%s.T_Icon_%s"), *Key, *Key),
			FString::Printf(TEXT("/Game/RanIcons/%s.%s"), *Key, *Key),
			FString::Printf(TEXT("/Game/RanIcons/T_Icon_%s.T_Icon_%s"), *Key, *Key)
		};
		for (const FString& AssetPath : AssetCandidates)
		{
			Tex = LoadObject<UTexture2D>(nullptr, *AssetPath);
			if (Tex) break;
		}
	}

	LoadedRanUiTextures.Add(Key, Tex);
	return Tex;
}

TSharedPtr<FSlateBrush> ARanPlayerController::MakeRanIconBrush(const FString& FileStem, int32 IconX, int32 IconY, float DisplaySize)
{
	UTexture2D* Tex = LoadRanUiTexture(FileStem);
	if (!Tex) return nullptr;

	const int32 TexW = FMath::Max(Tex->GetSizeX(), 1);
	const int32 TexH = FMath::Max(Tex->GetSizeY(), 1);
	const float W = static_cast<float>(TexW);
	const float H = static_cast<float>(TexH);
	// RAN Online standard icon cell size is 35x35 pixels on atlas sheets
	constexpr float TilePx = 35.0f;
	const int32 MaxCols = FMath::Max(1, TexW / 35);
	const int32 MaxRows = FMath::Max(1, TexH / 35);
	const int32 SafeX = FMath::Clamp(IconX, 0, MaxCols - 1);
	const int32 SafeY = FMath::Clamp(IconY, 0, MaxRows - 1);
	const float U0 = FMath::Clamp((SafeX * TilePx) / W, 0.0f, 1.0f);
	const float V0 = FMath::Clamp((SafeY * TilePx) / H, 0.0f, 1.0f);
	const float U1 = FMath::Clamp(((SafeX + 1) * TilePx) / W, 0.0f, 1.0f);
	const float V1 = FMath::Clamp(((SafeY + 1) * TilePx) / H, 0.0f, 1.0f);

	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(Tex);
	Brush->ImageSize = FVector2D(DisplaySize, DisplaySize);
	Brush->DrawAs = ESlateBrushDrawType::Image;
	Brush->SetUVRegion(FBox2f(FVector2f(U0, V0), FVector2f(U1, V1)));
	return Brush;
}

TSharedPtr<FSlateBrush> ARanPlayerController::MakeSoftImageBrush(const FString& SoftFileName, float DrawW, float DrawH)
{
	UTexture2D* Tex = LoadRanUiTexture(FString(TEXT("soft/")) + SoftFileName);
	if (!Tex) return nullptr;

	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(Tex);
	Brush->ImageSize = FVector2D(DrawW, DrawH);
	Brush->DrawAs = ESlateBrushDrawType::Image;
	StaticUiBrushes.Add(Brush);
	return Brush;
}

TSharedPtr<FSlateBrush> ARanPlayerController::MakeSoftBoxBrush(const FString& SoftFileName, float LeftFrac, float TopFrac, float RightFrac, float BottomFrac)
{
	UTexture2D* Tex = LoadRanUiTexture(FString(TEXT("soft/")) + SoftFileName);
	if (!Tex) return nullptr;

	// Use compact UI reference ImageSize so Slate 9-slice border caps stay crisp on any widget size!
	const float Aspect = static_cast<float>(FMath::Max(Tex->GetSizeX(), 1)) / static_cast<float>(FMath::Max(Tex->GetSizeY(), 1));
	const bool bIsWindowMain = SoftFileName.Contains(TEXT("window_main"));
	const float RefH = bIsWindowMain ? 220.0f : ((Aspect > 3.0f) ? 28.0f : 96.0f);
	const float RefW = bIsWindowMain ? 220.0f : FMath::Clamp(RefH * Aspect, 64.0f, 160.0f);

	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(Tex);
	Brush->ImageSize = FVector2D(RefW, RefH);
	Brush->DrawAs = ESlateBrushDrawType::Box;
	Brush->Margin = FMargin(LeftFrac, TopFrac, RightFrac, BottomFrac);
	StaticUiBrushes.Add(Brush);
	return Brush;
}

void ARanPlayerController::RefreshHotbarUI()
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (QuickBarSwapButtonBox.IsValid())
	{
		QuickBarSwapButtonBox->SetEnabled(!bQuickbarSyncedFromServer);
		QuickBarSwapButtonBox->SetVisibility(bQuickbarSyncedFromServer ? EVisibility::Collapsed : EVisibility::Visible);
	}

	static const ERanKeyAction QuickActions[6] = {
		ERanKeyAction::QuickSlot1, ERanKeyAction::QuickSlot2, ERanKeyAction::QuickSlot3,
		ERanKeyAction::QuickSlot4, ERanKeyAction::QuickSlot5, ERanKeyAction::QuickSlot6
	};
	for (int32 i = 0; i < PotionHotbar.Num(); ++i)
	{
		FPotionSlot& P = PotionHotbar[i];
		const FString QuickKeyLbl = (i < 6) ? FRanKeySettings::GetKeyShortLabel(QuickActions[i]) : FString::FromInt(i + 1);
		if (P.KeyHintText.IsValid())
		{
			P.KeyHintText->SetText(FText::FromString(QuickKeyLbl));
		}
		FString ItemName;
		int32 ItemType = -1;
		if (P.MainID >= 0 && P.SubID >= 0 && Net)
		{
			ItemName = Net->GetItemName(P.MainID, P.SubID);
			FString Stem; int32 IX = 0, IY = 0;
			if (Net->GetItemIconInfo(P.MainID, P.SubID, Stem, IX, IY, ItemType))
			{
				if (!P.IconBrush.IsValid())
				{
					P.IconBrush = MakeRanIconBrush(Stem, IX, IY, 30.0f);
				}
			}
		}
		if (P.IconImage.IsValid())
		{
			if (P.IconBrush.IsValid() && P.MainID >= 0 && P.SubID >= 0)
			{
				P.IconImage->SetImage(P.IconBrush.Get());
				P.IconImage->SetVisibility(EVisibility::Visible);
				const bool bAvailable = (P.PosX >= 0 && P.Count > 0);
				P.IconImage->SetColorAndOpacity(bAvailable ? FLinearColor::White : FLinearColor(0.38f, 0.38f, 0.42f, 0.52f));
			}
			else
			{
				P.IconImage->SetVisibility(EVisibility::Collapsed);
			}
		}
		if (P.LabelText.IsValid())
		{
			if (P.CooldownRemaining > 0.05f)
			{
				P.LabelText->SetText(FText::FromString(FString::Printf(TEXT("%.1f"), P.CooldownRemaining)));
				P.LabelText->SetColorAndOpacity(FSlateColor(RanSRGB(255, 242, 110, 255)));
			}
			else if (P.MainID >= 0 && P.SubID >= 0)
			{
				P.LabelText->SetText(FText::FromString(FString::FromInt(FMath::Max(0, P.Count))));
				P.LabelText->SetColorAndOpacity(FSlateColor(P.Count > 0 ? RanSRGB(255, 242, 110, 255) : RanSRGB(165, 170, 180, 200)));
			}
			else
			{
				P.LabelText->SetText(FText::GetEmpty());
			}
		}
		if (P.QuickCell.IsValid())
		{
			P.QuickCell->UpdateSlotPayload(
				P.MainID,
				P.SubID,
				P.PosX,
				P.PosY,
				ItemType,
				FRanQuickbarSync::IsAllowedActionQuickItemType(ItemType),
				ItemName,
				P.IconBrush);
			const FString Tip = (P.MainID >= 0 && P.SubID >= 0)
				? FString::Printf(TEXT("[%s] %s (คงเหลือ: %d)\n[คลิกซ้าย: ใช้งาน | คลิกขวาล้าง | ลากเพื่อย้าย/สลับ]"), *QuickKeyLbl, *ItemName, FMath::Max(0, P.Count))
				: FString::Printf(TEXT("ช่องไอเท็มด่วน [%s]\n[ลากหรือคลิกขวาไอเท็มในกระเป๋าเพื่อผูก]"), *QuickKeyLbl);
			P.QuickCell->SetToolTipText(FText::FromString(Tip));
		}
	}

	static const ERanKeyAction SkillActions[10] = {
		ERanKeyAction::SkillSlot1, ERanKeyAction::SkillSlot2, ERanKeyAction::SkillSlot3,
		ERanKeyAction::SkillSlot4, ERanKeyAction::SkillSlot5, ERanKeyAction::SkillSlot6,
		ERanKeyAction::SkillSlot7, ERanKeyAction::SkillSlot8, ERanKeyAction::SkillSlot9,
		ERanKeyAction::SkillSlot10
	};
	for (int32 i = 0; i < SkillHotbar.Num(); ++i)
	{
		FHotbarSkillSlot& S = SkillHotbar[i];
		const FString KeyLbl = (i < 10) ? FRanKeySettings::GetKeyShortLabel(SkillActions[i]) : FString::FromInt(i + 1);
		FString SkillName;
		if (S.MainID >= 0 && S.SubID >= 0 && Net)
		{
			SkillName = Net->GetSkillName(S.MainID, S.SubID);
			if (!S.IconBrush.IsValid())
			{
				FString Stem; int32 IX = 0, IY = 0;
				if (Net->GetSkillIconInfo(S.MainID, S.SubID, Stem, IX, IY))
				{
					S.IconBrush = MakeRanIconBrush(Stem, IX, IY, 36.0f);
				}
			}
		}
		if (S.IconImage.IsValid())
		{
			if (S.IconBrush.IsValid() && S.MainID >= 0)
			{
				S.IconImage->SetImage(S.IconBrush.Get());
				S.IconImage->SetVisibility(EVisibility::Visible);
			}
			else
			{
				S.IconImage->SetVisibility(EVisibility::Collapsed);
			}
		}
		if (S.LabelText.IsValid())
		{
			if (S.CooldownRemaining > 0.05f)
			{
				S.LabelText->SetText(FText::FromString(FString::Printf(TEXT("%.1f"), S.CooldownRemaining)));
			}
			else
			{
				S.LabelText->SetText(FText::FromString(KeyLbl));
			}
		}
		if (i < 10 && SkillSlotBorders[i].IsValid())
		{
			SkillSlotBorders[i]->SetBorderBackgroundColor(
				(i == SelectedSkillSlot) ? RanSRGB(245, 200, 65, 255) : RanSRGB(82, 86, 92, 230));
		}
		if (S.QuickCell.IsValid())
		{
			S.QuickCell->UpdateSlotPayload(S.MainID, S.SubID, -1, -1, -1, false, SkillName, S.IconBrush);
			const FString Tip = (S.MainID >= 0 && S.SubID >= 0)
				? FString::Printf(TEXT("[%s] %s (Lv.%d)\n[คลิกซ้าย: ใช้ทักษะ | คลิกขวา: ล้างช่อง | ลากเพื่อย้าย/สลับ]"), *KeyLbl, *SkillName, S.Level)
				: FString::Printf(TEXT("ช่องทักษะ [%s]\n[ลากหรือคลิกขวาสกิลจากหน้าต่าง [%s] เพื่อผูก]"), *KeyLbl, *FRanKeySettings::GetKeyShortLabel(ERanKeyAction::Window_Skill));
			S.QuickCell->SetToolTipText(FText::FromString(Tip));
		}
	}

	if (SkillTrayMiniIconImage.IsValid())
	{
		if (SkillHotbar.IsValidIndex(SelectedSkillSlot) && SkillHotbar[SelectedSkillSlot].IconBrush.IsValid() && SkillHotbar[SelectedSkillSlot].MainID >= 0)
		{
			SkillTrayMiniIconImage->SetImage(SkillHotbar[SelectedSkillSlot].IconBrush.Get());
			SkillTrayMiniIconImage->SetVisibility(EVisibility::Visible);
		}
		else
		{
			SkillTrayMiniIconImage->SetVisibility(EVisibility::Collapsed);
		}
	}

	static const ERanKeyAction MenuActions[8] = {
		ERanKeyAction::Window_Inventory, ERanKeyAction::Window_Character, ERanKeyAction::Window_Skill,
		ERanKeyAction::Window_Party, ERanKeyAction::Window_Club, ERanKeyAction::Window_Quest,
		ERanKeyAction::Window_Map, ERanKeyAction::Window_Settings
	};
	static const TCHAR* MenuNames[8] = {
		TEXT("ช่องเก็บของ"), TEXT("ข้อมูลตัวละคร"), TEXT("ทักษะ"), TEXT("ปาร์ตี้"),
		TEXT("คลับ"), TEXT("ภารกิจ"), TEXT("แผนที่ใหญ่"), TEXT("ตั้งค่าระบบ")
	};
	for (int32 m = 0; m < 8; ++m)
	{
		if (BottomMenuButtons[m].IsValid())
		{
			BottomMenuButtons[m]->SetToolTipText(FText::FromString(FString::Printf(
				TEXT("%s [%s]"), MenuNames[m], *FRanKeySettings::GetKeyShortLabel(MenuActions[m]))));
		}
	}
}

void ARanPlayerController::UpdateHotbarCooldowns(float DeltaTime)
{
	bool bDirty = false;
	for (FHotbarSkillSlot& S : SkillHotbar)
	{
		if (S.CooldownRemaining > 0.0f)
		{
			S.CooldownRemaining = FMath::Max(0.0f, S.CooldownRemaining - DeltaTime);
			bDirty = true;
		}
	}
	for (FPotionSlot& P : PotionHotbar)
	{
		if (P.CooldownRemaining > 0.0f)
		{
			P.CooldownRemaining = FMath::Max(0.0f, P.CooldownRemaining - DeltaTime);
			bDirty = true;
		}
	}
	if (bDirty)
	{
		RefreshHotbarUI();
	}
}

void ARanPlayerController::ClearPendingSkillApproach()
{
	PendingSkillSlot = -1;
	PendingSkillMainID = -1;
	PendingSkillSubID = -1;
	PendingSkillTargetCrowType = -1;
	PendingSkillTargetID = -1;
	PendingSkillApproachTimer = 0.0f;
	PendingWeaponSwapWaitTimer = 0.0f;
}

void ARanPlayerController::TriggerSkillSlot(int32 SlotIndex)
{
	if (!SkillHotbar.IsValidIndex(SlotIndex)) return;
	FHotbarSkillSlot& S = SkillHotbar[SlotIndex];
	if (S.MainID < 0 || S.SubID < 0)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Skill] Slot [%d] is empty"), SlotIndex + 1);
		return;
	}

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	FRanSkillMeta Meta;
	const bool bHasMeta = Net->GetSkillMeta(S.MainID, S.SubID, Meta);
	const bool bSelfOrGroundTargetSkill = (bHasMeta && (Meta.TargetType == 0 || Meta.TargetType == 3 || Meta.TargetType == 4)); // TAR_SELF=0, TAR_ZONE=3, TAR_SPECIFIC=4

	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn());
	const FVector CasterPos = RanChar ? RanChar->GetActorLocation() : FVector::ZeroVector;

	int32 UseCrowType = SelectedTargetCrowType;
	int32 UseTargetID = SelectedTargetID;
	AActor* TargetActor = SelectedTargetActor.Get();
	if (bSelfOrGroundTargetSkill && (UseTargetID < 0 || !TargetActor || Meta.ImpactSide == 0))
	{
		UseCrowType = 0;
		UseTargetID = Net->GetLocalGaeaID();
		TargetActor = RanChar;
	}

	FVector TargetUE = CasterPos;
	if (TargetActor)
	{
		TargetUE = TargetActor->GetActorLocation();
	}

	float EffectiveDistRan = 0.0f;
	if (TargetActor && TargetActor != RanChar)
	{
		const FVector CasterRan = URanNetBridgeSubsystem::UnrealPosToRanPos(CasterPos);
		const FVector TargetRanPos = URanNetBridgeSubsystem::UnrealPosToRanPos(TargetUE);
		const float CenterDistRan = FVector::Dist2D(CasterRan, TargetRanPos);
		EffectiveDistRan = FMath::Max(0.0f, CenterDistRan - 14.0f);
	}

	const int32 RawLearnedLv = Net->GetLearnedSkillLevel(S.MainID, S.SubID);
	const int32 ValidateLv = Net->IsConnected() ? RawLearnedLv : FMath::Max(0, RawLearnedLv);
	const int32 LearnedLv = FMath::Max(0, RawLearnedLv);
	const ERanSkillCheckResult CheckRes = Net->ValidateSkillUse(
		S.MainID, S.SubID, UseCrowType, UseTargetID, EffectiveDistRan, ValidateLv, false);

	auto EmitSkillFail = [&](const FString& Msg)
	{
		const double Now = FPlatformTime::Seconds();
		if (Now - LastSkillErrorChatTime >= 0.85)
		{
			LastSkillErrorChatTime = Now;
			AppendChatLine(Msg, 3);
		}
	};

	if (CheckRes == ERanSkillCheckResult::NeedSwapWeapon)
	{
		const bool bAlreadyWaitingSwap = (PendingSkillSlot == SlotIndex && PendingSkillMainID == S.MainID && PendingSkillSubID == S.SubID && PendingWeaponSwapWaitTimer > 0.0f);
		if (!bAlreadyWaitingSwap)
		{
			Net->SendSlotChange();
			PendingSkillSlot = SlotIndex;
			PendingSkillMainID = S.MainID;
			PendingSkillSubID = S.SubID;
			PendingSkillTargetCrowType = UseCrowType;
			PendingSkillTargetID = UseTargetID;
			PendingWeaponSwapWaitTimer = 0.90f;
			PendingSkillApproachTimer = 8.0f;
			EmitSkillFail(TEXT("[Skill] สลับช่องอาวุธอัตโนมัติเพื่อใช้สกิล..."));
		}
		return;
	}

	if (CheckRes == ERanSkillCheckResult::OutOfRange && TargetActor && TargetActor != RanChar)
	{
		PendingSkillSlot = SlotIndex;
		PendingSkillMainID = S.MainID;
		PendingSkillSubID = S.SubID;
		PendingSkillTargetCrowType = UseCrowType;
		PendingSkillTargetID = UseTargetID;
		PendingWeaponSwapWaitTimer = 0.0f;
		PendingSkillApproachTimer = 8.0f;
		if (RanChar)
		{
			RanChar->MoveToWorldLocation(TargetUE);
		}
		return;
	}

	if (CheckRes != ERanSkillCheckResult::OK)
	{
		ClearPendingSkillApproach();
		switch (CheckRes)
		{
		case ERanSkillCheckResult::OnCooldown:
		{
			const float Rem = FMath::Max(S.CooldownRemaining, Net->GetSkillCooldownRemainingSec(S.MainID, S.SubID));
			EmitSkillFail(FString::Printf(TEXT("[Skill] สกิลยังไม่พร้อมใช้งาน (เหลือ %.1f วินาที)"), FMath::Max(0.1f, Rem)));
			break;
		}
		case ERanSkillCheckResult::NotEnoughMP:
			EmitSkillFail(TEXT("[Skill] MP ไม่เพียงพอสำหรับใช้สกิลนี้"));
			break;
		case ERanSkillCheckResult::NotEnoughSP:
			EmitSkillFail(TEXT("[Skill] SP ไม่เพียงพอสำหรับใช้สกิลนี้"));
			break;
		case ERanSkillCheckResult::NotEnoughHP:
			EmitSkillFail(TEXT("[Skill] HP ไม่เพียงพอสำหรับใช้สกิลนี้"));
			break;
		case ERanSkillCheckResult::NotEnoughAmmo:
			EmitSkillFail(TEXT("[Skill] กระสุนหรือลูกธนูไม่เพียงพอ"));
			break;
		case ERanSkillCheckResult::WrongWeapon:
			EmitSkillFail(TEXT("[Skill] อาวุธที่สวมใส่ไม่ตรงกับเงื่อนไขสกิล"));
			break;
		case ERanSkillCheckResult::NotLearned:
			EmitSkillFail(TEXT("[Skill] ยังไม่ได้เรียนรู้สกิลนี้"));
			break;
		case ERanSkillCheckResult::OutOfRange:
			EmitSkillFail(TEXT("[Skill] เป้าหมายอยู่นอกระยะสกิล"));
			break;
		case ERanSkillCheckResult::NoTarget:
		default:
			EmitSkillFail(TEXT("[Skill] กรุณาเลือกเป้าหมายก่อนใช้สกิล"));
			break;
		}
		return;
	}

	// Validated OK -> commit cooldown, stop walking, orient, gather up to 24 AoE targets, and cast
	ClearPendingSkillApproach();
	if (RanChar)
	{
		RanChar->StopClickMove();
		if (TargetActor && TargetActor != RanChar)
		{
			const FVector Dir = TargetUE - CasterPos;
			if (Dir.Size2D() > 5.0f)
			{
				RanChar->SetActorRotation(FRotator(0.0f, Dir.Rotation().Yaw, 0.0f));
			}
		}
	}

	float EffectiveCd = Net->GetSkillCooldownSec(S.MainID, S.SubID, LearnedLv);
	if (EffectiveCd <= 0.0f)
	{
		EffectiveCd = (bHasMeta && Meta.CooldownSec > 0.0f) ? Meta.CooldownSec : S.CooldownDuration;
	}
	S.CooldownDuration = EffectiveCd;
	S.CooldownRemaining = EffectiveCd;
	Net->RecordSkillCooldown(S.MainID, S.SubID, EffectiveCd);
	RefreshHotbarUI();

	const FVector TargetRan = URanNetBridgeSubsystem::UnrealPosToRanPos(TargetUE);

	// Step 5: Per-skill authentic .egp + 3D projectile/Niagara VFX + cast SFX (single dispatch; HandleSkillBroadcast dedups local PC)
	TriggerSkillVfxForSkill(S.MainID, S.SubID, TargetUE, CasterPos);
	if (RanChar)
	{
		RanChar->TriggerSkillAnimVariant(S.MainID, S.SubID);
	}

	const FString SkillName = Net->GetSkillName(S.MainID, S.SubID);
	SpawnFloatingText(TargetUE, SkillName, FColor(80, 230, 255), 30.0f);
	if (bQuickbarSyncedFromServer)
	{
		const int32 GlobalSlot = ActiveSkillTrayPage * 10 + SlotIndex;
		ActiveSkillQuickSlot = GlobalSlot;
		Net->SendSkillQuickActive(GlobalSlot);
	}

	constexpr int32 MaxSkillTargets = 23;
	TArray<FIntPoint> MainTargets;
	TArray<FIntPoint> SubTargets;
	if (bSelfOrGroundTargetSkill)
	{
		if ((bHasMeta && Meta.ImpactSide == 0) || UseTargetID < 0)
		{
			MainTargets.AddUnique(FIntPoint(0, Net->GetLocalGaeaID()));
		}
		else if (UseCrowType >= 0 && UseTargetID >= 0)
		{
			MainTargets.AddUnique(FIntPoint(UseCrowType, UseTargetID));
		}
	}
	else if (UseCrowType >= 0 && UseTargetID >= 0)
	{
		MainTargets.AddUnique(FIntPoint(UseCrowType, UseTargetID));
	}

	const int32 ApplyRange = bHasMeta ? Meta.ApplyRange : 0;
	const int32 ImpactSide = bHasMeta ? Meta.ImpactSide : 1; // 0=SIDE_OUR, 1=SIDE_ENEMY, 2=SIDE_ANYBODY
	if (ApplyRange > 0 && MainTargets.Num() < MaxSkillTargets)
	{
		const FVector CenterUE = (bHasMeta && Meta.TargetType == 0) ? CasterPos : TargetUE;
		const FVector CenterRan = URanNetBridgeSubsystem::UnrealPosToRanPos(CenterUE);
		const float MaxAoEDistRan = static_cast<float>(ApplyRange) + 14.0f;

		if (ImpactSide == 1 || ImpactSide == 2)
		{
			for (const auto& Pair : SpawnedCrows)
			{
				if (MainTargets.Num() >= MaxSkillTargets) break;
				const FSyncedEntity& E = Pair.Value;
				if (E.CrowType != 2 || E.bHideHPBar || E.NowHP <= 0) continue;
				const AActor* EntActor = E.Actor.Get();
				if (!EntActor) continue;
				const float DistRan = FVector::Dist2D(URanNetBridgeSubsystem::UnrealPosToRanPos(EntActor->GetActorLocation()), CenterRan);
				if (DistRan <= MaxAoEDistRan)
				{
					MainTargets.AddUnique(FIntPoint(E.CrowType, Pair.Key));
				}
			}
		}
		if ((ImpactSide == 0 || ImpactSide == 2) && MainTargets.Num() < MaxSkillTargets)
		{
			for (const auto& Pair : SpawnedPlayers)
			{
				if (MainTargets.Num() >= MaxSkillTargets) break;
				const FSyncedEntity& E = Pair.Value;
				if (E.NowHP <= 0) continue;
				if (ImpactSide == 2 && !IsPvPAllowedWith(Pair.Key) && Pair.Key != Net->GetLocalGaeaID()) continue;
				const AActor* EntActor = E.Actor.Get();
				if (!EntActor) continue;
				const float DistRan = FVector::Dist2D(URanNetBridgeSubsystem::UnrealPosToRanPos(EntActor->GetActorLocation()), CenterRan);
				if (DistRan <= MaxAoEDistRan)
				{
					MainTargets.AddUnique(FIntPoint(0, Pair.Key));
				}
			}
		}
	}

	Net->SendUseSkillTargets(S.MainID, S.SubID, MainTargets, SubTargets, TargetRan, TargetRan);
}

void ARanPlayerController::TriggerPotionSlot(int32 SlotIndex)
{
	if (!PotionHotbar.IsValidIndex(SlotIndex)) return;
	FPotionSlot& P = PotionHotbar[SlotIndex];
	if (P.CooldownRemaining > 0.0f) return;

	if (P.MainID < 0 || P.SubID < 0)
	{
		AppendChatLine(TEXT("[QuickBar] ช่องนี้ยังไม่ได้ผูกไอเท็ม (ลากหรือคลิกขวาไอเท็มในกระเป๋าเพื่อผูก)"), 6);
		return;
	}

	if (bQuickbarSyncedFromServer)
	{
		int32 LiveX = -1, LiveY = -1, TotalCount = 0;
		FRanQuickbarSync::ResolveInventorySlotForItem(this, P.MainID, P.SubID, LiveX, LiveY, TotalCount);
		P.PosX = LiveX;
		P.PosY = LiveY;
		P.Count = TotalCount;
	}

	if (P.PosX < 0 || P.PosY < 0 || P.Count <= 0)
	{
		RefreshHotbarUI();
		AppendChatLine(TEXT("[Potion] ไม่มีไอเท็มเหลืออยู่ในกระเป๋า"), 6);
		return;
	}

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	int32 ItemType = 2;
	if (Net)
	{
		FString Stem; int32 IX = 0, IY = 0;
		Net->GetItemIconInfo(P.MainID, P.SubID, Stem, IX, IY, ItemType);
	}

	if (ItemType == 2) // ITEM_CURE
	{
		P.CooldownRemaining = 1.0f;
		RefreshHotbarUI();
		if (APawn* MyPawn = GetPawn())
		{
			SpawnSkillVfxRing(MyPawn->GetActorLocation(), FLinearColor(0.20f, 1.0f, 0.45f), 3.2f, 0.55f);
			PlaySoftVfx(0);
			PlayRanSfx(TEXT("SFX_Ran_Potion"), 0.65f);
			SpawnFloatingText(MyPawn->GetActorLocation(), TEXT("+POTION"), FColor(100, 255, 130), 34.0f);
		}
		if (Net)
		{
			Net->SendUsePotion(P.PosX, P.PosY);
		}
	}
	else if (ItemType == 4) // ITEM_RECALL
	{
		P.CooldownRemaining = 1.0f;
		RefreshHotbarUI();
		if (APawn* MyPawn = GetPawn())
		{
			SpawnSkillVfxRing(MyPawn->GetActorLocation(), FLinearColor(0.35f, 0.78f, 1.0f), 4.0f, 0.70f);
			PlaySoftVfx(0);
		}
		if (Net)
		{
			Net->SendUseRecall(P.PosX, P.PosY);
			PlayRanSfx(TEXT("SFX_Ran_Recall"), 0.75f);
			AppendChatLine(FString::Printf(TEXT("[QuickBar] ใช้ไอเท็มวาร์ปกลับจุดเซฟ %s"), *Net->GetItemName(P.MainID, P.SubID)), 6);
		}
	}
	else if (ItemType == 51) // ITEM_TELEPORT_CARD
	{
		P.CooldownRemaining = 1.0f;
		RefreshHotbarUI();
		if (APawn* MyPawn = GetPawn())
		{
			SpawnSkillVfxRing(MyPawn->GetActorLocation(), FLinearColor(0.82f, 0.45f, 1.0f), 4.0f, 0.70f);
			PlaySoftVfx(0);
		}
		if (Net)
		{
			Net->SendUseTeleport(P.PosX, P.PosY);
			PlayRanSfx(TEXT("SFX_Ran_Teleport"), 0.75f);
			AppendChatLine(FString::Printf(TEXT("[QuickBar] ใช้การ์ดวาร์ป %s"), *Net->GetItemName(P.MainID, P.SubID)), 6);
		}
	}
	else if (ItemType == 35 || ItemType == 26) // ITEM_PET_CARD / ITEM_QITEM
	{
		P.CooldownRemaining = 0.5f;
		RefreshHotbarUI();
		AppendChatLine(TEXT("[QuickBar] ไอเท็มประเภทนี้พร้อมใช้งานในระบบ Pet/QItem"), 6);
	}
	else
	{
		AppendChatLine(FString::Printf(TEXT("[QuickBar] ไอเท็มประเภท %d ไม่รองรับการกดใช้ผ่านช่องด่วน"), ItemType), 6);
	}
}

FReply ARanPlayerController::OnSkillSlotClicked(int32 SlotIndex)
{
	TriggerSkillSlot(SlotIndex);
	return FReply::Handled();
}

FReply ARanPlayerController::OnPotionSlotClicked(int32 SlotIndex)
{
	TriggerPotionSlot(SlotIndex);
	return FReply::Handled();
}

void ARanPlayerController::ClearWorldEntities()
{
	for (auto& Pair : SpawnedCrows) { if (AActor* A = Pair.Value.Actor.Get()) A->Destroy(); }
	SpawnedCrows.Empty();
	if (NpcAnimHelper.IsValid())
	{
		NpcAnimHelper->Reset();
	}

	for (auto& Pair : SpawnedPlayers) { if (AActor* A = Pair.Value.Actor.Get()) A->Destroy(); }
	SpawnedPlayers.Empty();
	if (RemotePlayerManager.IsValid())
	{
		RemotePlayerManager->ClearAll();
	}
	NearbyPMarketStalls.Empty();
	ActiveBrowsePMarketItems.Empty();
	ActiveInspectSellerID = 0;

	for (auto& Pair : SpawnedItems) { if (AActor* A = Pair.Value.Actor.Get()) A->Destroy(); }
	SpawnedItems.Empty();

	for (auto& Pair : SpawnedMoney) { if (AActor* A = Pair.Value.Actor.Get()) A->Destroy(); }
	SpawnedMoney.Empty();

	for (FWarpGatePortal& G : SpawnedWarpGates) { if (AActor* A = G.Actor.Get()) A->Destroy(); }
	SpawnedWarpGates.Empty();

	ClearPendingSkillApproach();
	FRanVfxAudioManager::ClearAllPersistentDropEgpAuras();
	FRanVfxAudioManager::ClearPoolsForWorld(GetWorld());

	ClearTarget();
	RefreshVitalsHUD();
}

void ARanPlayerController::SpawnWarpGatesForCurrentMap()
{
	for (FWarpGatePortal& G : SpawnedWarpGates) { if (AActor* A = G.Actor.Get()) A->Destroy(); }
	SpawnedWarpGates.Empty();

	UWorld* World = GetWorld();
	if (!World) return;

	struct FGateDef { int32 ID; FVector RanPos; FString Name; };
	TArray<FGateDef> Gates;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			const TArray<FRanGateRegistryEntry> RegGates = Net->GetMapGates(CurrentMapMain, CurrentMapSub);
			for (const FRanGateRegistryEntry& RG : RegGates)
			{
				Gates.Add({ RG.GateID, RG.RanPos, RG.Label.IsEmpty() ? TEXT("ประตูวาร์ป") : RG.Label });
			}
		}
	}
	if (Gates.Num() == 0)
	{
		if (CurrentMapMain == 2 && CurrentMapSub == 0)
		{
			// Legacy fallback Sacred Gate Campus warp portals if GateRegistry.tsv has no rows
			Gates.Add({ 0, FVector(-20.0, -170.0, 1460.0), TEXT("วาร์ป: ฟิลด์ Sacred Gate") });
			Gates.Add({ 1, FVector(-340.0, -170.0, 1080.0), TEXT("วาร์ป: ตลาดปลอดภาษี / หอพัก") });
		}
		else if (CurrentMapMain == 22 || CurrentMapMain == 10)
		{
			Gates.Add({ 0, FVector(0.0, -170.0, 420.0), TEXT("วาร์ป: กลับสถาบัน Sacred Gate") });
			Gates.Add({ 1, FVector(320.0, -170.0, 180.0), TEXT("วาร์ป: สถาบัน Mystic Peak") });
			Gates.Add({ 2, FVector(-320.0, -170.0, 180.0), TEXT("วาร์ป: สถาบัน Phoenix") });
		}
		else if (CurrentMapMain == 5 || CurrentMapMain == 8)
		{
			Gates.Add({ 0, FVector(0.0, -170.0, 520.0), TEXT("วาร์ป: ออกฟิลด์ล่ามอนสเตอร์") });
			Gates.Add({ 1, FVector(280.0, -170.0, 220.0), TEXT("วาร์ป: ตลาดปลอดภาษี") });
		}
		else
		{
			Gates.Add({ 0, FVector(0.0, -170.0, 200.0), TEXT("วาร์ป: กลับสถาบัน") });
		}
	}

	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UMaterialInterface* EmissiveRingMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanMagicCircle_Emissive.M_RanMagicCircle_Emissive"));
	UMaterialInterface* DecalRingMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanMagicCircle_Decal.M_RanMagicCircle_Decal"));
	UTexture2D* RuneTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/T_RanMagicCircle_Rune.T_RanMagicCircle_Rune"));

	const bool bFlipY = FRanMapVisualsHelper::ShouldFlipActiveMapY(this);
	for (const FGateDef& Def : Gates)
	{
		FVector UEPos = URanNetBridgeSubsystem::RanPosToUnrealPos(Def.RanPos);
		if (bFlipY)
		{
			UEPos.Y = -UEPos.Y;
		}
		FHitResult FloorHit;
		FCollisionQueryParams FloorTraceParams(SCENE_QUERY_STAT(WarpGateFloorSnap), false);
		if (World->LineTraceSingleByChannel(FloorHit, UEPos + FVector(0.0f, 0.0f, 300.0f), UEPos - FVector(0.0f, 0.0f, 1500.0f), ECC_WorldStatic, FloorTraceParams))
		{
			UEPos.Z = FloorHit.ImpactPoint.Z + 2.0f;
		}
		else
		{
			UEPos.Z += 2.0f;
		}

		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Portal = World->SpawnActor<AActor>(AActor::StaticClass(), UEPos, FRotator::ZeroRotator, SP);
		if (!Portal) continue;

		Portal->Tags.Add(FName(*FString::Printf(TEXT("GATE_%d"), Def.ID)));

		// Grounded translucent floor rune plane (never blocks player ankles/capsule)
		UStaticMeshComponent* Ring = NewObject<UStaticMeshComponent>(Portal, TEXT("PortalBase"));
		if (PlaneMesh) Ring->SetStaticMesh(PlaneMesh);
		Ring->SetWorldScale3D(FVector(2.2f, 2.2f, 1.0f));
		Ring->SetCastShadow(false);
		Ring->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Ring->SetCollisionResponseToAllChannels(ECR_Ignore);
		Ring->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		if (EmissiveRingMat)
		{
			if (UMaterialInstanceDynamic* RingMID = UMaterialInstanceDynamic::Create(EmissiveRingMat, Portal))
			{
				RingMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.14f, 0.92f, 0.72f, 0.78f));
				RingMID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.14f, 0.92f, 0.72f, 0.78f));
				if (RuneTex) RingMID->SetTextureParameterValue(TEXT("Texture"), RuneTex);
				Ring->SetMaterial(0, RingMID);
			}
			else
			{
				Ring->SetMaterial(0, EmissiveRingMat);
			}
		}
		else if (UMaterialInterface* InvisMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_Ran_Invisible.M_Ran_Invisible")))
		{
			Ring->SetMaterial(0, InvisMat);
		}
		Portal->SetRootComponent(Ring);
		Ring->RegisterComponent();
		Portal->SetActorLocationAndRotation(UEPos, FRotator::ZeroRotator);

		if (DecalRingMat)
		{
			if (UDecalComponent* GateDecal = NewObject<UDecalComponent>(Portal, TEXT("PortalDecal")))
			{
				GateDecal->SetupAttachment(Ring);
				GateDecal->SetRelativeLocation(FVector(0.0f, 0.0f, 2.0f));
				GateDecal->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
				GateDecal->DecalSize = FVector(80.0f, 120.0f, 120.0f);
				if (UMaterialInstanceDynamic* DecalMID = UMaterialInstanceDynamic::Create(DecalRingMat, Portal))
				{
					DecalMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.14f, 0.95f, 0.74f, 0.85f));
					DecalMID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.14f, 0.95f, 0.74f, 0.85f));
					GateDecal->SetDecalMaterial(DecalMID);
				}
				else
				{
					GateDecal->SetDecalMaterial(DecalRingMat);
				}
				GateDecal->RegisterComponent();
			}
		}

		// v4.9.4: Crisp Screen-Space Thai+English portal label culled within 900cm
		UWidgetComponent* GateWidget = NewObject<UWidgetComponent>(Portal, TEXT("GateLabelWidget"));
		if (GateWidget)
		{
			GateWidget->SetupAttachment(Ring);
			GateWidget->SetRelativeLocation(FVector(0.0f, 0.0f, 165.0f));
			GateWidget->SetWidgetSpace(EWidgetSpace::Screen);
			GateWidget->SetDrawAtDesiredSize(true);
			GateWidget->SetPivot(FVector2D(0.5f, 1.0f));
			GateWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			GateWidget->SetSlateWidget(
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.04f, 0.09f, 0.12f, 0.78f))
				.Padding(FMargin(6.0f, 2.0f))
				[
					SNew(STextBlock)
					.Font(GetThaiFont(11))
					.Text(FText::FromString(Def.Name))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.35f, 1.0f, 0.78f, 1.0f)))
					.Justification(ETextJustify::Center)
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
				]
			);
			GateWidget->RegisterComponent();
		}

		FWarpGatePortal Entry;
		Entry.Actor = Portal;
		Entry.Label = nullptr;
		Entry.GateLabelWidget = GateWidget;
		Entry.GateID = Def.ID;
		Entry.GateName = Def.Name;
		SpawnedWarpGates.Add(MoveTemp(Entry));
		FRanGraphicsOptimizer::OptimizeActor(Portal, ActiveGraphicsQuality);
	}
	UpdateWarpGateCulling();
}

void ARanPlayerController::UpdateWarpGateCulling()
{
	APawn* P = GetPawn();
	FVector RefLoc = P ? P->GetActorLocation() : FVector::ZeroVector;
	if (!P && PlayerCameraManager)
	{
		RefLoc = PlayerCameraManager->GetCameraLocation();
	}
	for (FWarpGatePortal& G : SpawnedWarpGates)
	{
		AActor* A = G.Actor.Get();
		UWidgetComponent* W = G.GateLabelWidget.Get();
		if (!A || !W) continue;
		const float Dist2D = FVector::Dist2D(RefLoc, A->GetActorLocation());
		const bool bShow = (Dist2D <= 900.0f);
		if (W->IsVisible() != bShow || W->bHiddenInGame == bShow)
		{
			W->SetVisibility(bShow, true);
			W->SetHiddenInGame(!bShow);
		}
		if (const TSharedPtr<SWidget>& SlateW = W->GetSlateWidget())
		{
			const EVisibility DesiredVis = bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			if (SlateW->GetVisibility() != DesiredVis)
			{
				SlateW->SetVisibility(DesiredVis);
			}
		}
	}
}

void ARanPlayerController::RequestWarpGate(int32 GateID)
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendGateOut(GateID, 0);
			PlayRanSfx(TEXT("SFX_Ran_Warp"), 0.72f);
			UE_LOG(LogTemp, Log, TEXT("[Warp] Requesting Gate #%d transition..."), GateID);
		}
	}
}

FReply ARanPlayerController::OnQuickWarpClicked()
{
	RequestWarpGate(0);
	return FReply::Handled();
}

void ARanPlayerController::ToggleInventoryWindow()
{
	bInventoryOpen = !bInventoryOpen;
	PlayRanSfx(bInventoryOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	RefreshUIState();
	if (bInventoryOpen)
	{
		RefreshInventoryUI();
	}
}

FReply ARanPlayerController::OnToggleInventoryClicked()
{
	ToggleInventoryWindow();
	return FReply::Handled();
}

bool ARanPlayerController::TryPlaceOrSwapHoldInInven(int32 CellX, int32 CellY)
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net || !Net->HasHoldItem() || Net->GetHoldActionMode() != ERanHoldActionMode::None)
	{
		return false;
	}
	const FIntPoint HoldSz = Net->GetItemGridFootprint(Net->GetHoldMainID(), Net->GetHoldSubID());
	const int32 W = FMath::Clamp(HoldSz.X, 1, 6);
	const int32 H = FMath::Clamp(HoldSz.Y, 1, 10);
	const int32 PageBaseY = (CellY / 10) * 10;
	if (CellX < 0 || CellX + W > 6 || CellY < 0 || CellY + H > PageBaseY + 10)
	{
		ShowSoftBanner(3, TEXT("วางไอเท็มไม่สำเร็จ"), TEXT("พื้นที่ไม่พอสำหรับวางไอเท็มนี้"), 2.2f);
		return true;
	}

	int32 OverlapCount = 0;
	int32 OverlapOriginX = -1;
	int32 OverlapOriginY = -1;
	for (const FRanInvenItemInfo& It : LocalInventory)
	{
		const FIntPoint ItSz = Net->GetItemGridFootprint(It.MainID, It.SubID);
		const int32 IW = FMath::Max(1, ItSz.X);
		const int32 IH = FMath::Max(1, ItSz.Y);
		const bool bOverlaps = !(It.PosX + IW <= CellX || CellX + W <= It.PosX || It.PosY + IH <= CellY || CellY + H <= It.PosY);
		if (bOverlaps)
		{
			++OverlapCount;
			OverlapOriginX = It.PosX;
			OverlapOriginY = It.PosY;
			if (OverlapCount > 1)
			{
				ShowSoftBanner(3, TEXT("วางไอเท็มไม่สำเร็จ"), TEXT("พื้นที่ไม่พอสำหรับวางไอเท็มนี้"), 2.2f);
				return true;
			}
		}
	}

	if (OverlapCount == 0)
	{
		Net->SendHoldToInven(CellX, CellY);
	}
	else
	{
		Net->SendInvenExHold(OverlapOriginX, OverlapOriginY);
	}
	return true;
}

FReply ARanPlayerController::OnInventoryItemClicked(int32 PosX, int32 PosY)
{
	if (ParityWindows.IsValid() && ParityWindows->TryHandleInventoryClickInParityMode(this, PosX, PosY))
	{
		return FReply::Handled();
	}
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return FReply::Handled();

	if (bTradeWindowOpen && (!Net->HasHoldItem() || Net->GetHoldActionMode() != ERanHoldActionMode::None))
	{
		return OnTradeOfferBagItemClicked(PosX, PosY);
	}
	if (bPMarketWindowOpen && !bPrivateMarketOpen && ActiveInspectSellerID <= 0 && (!Net->HasHoldItem() || Net->GetHoldActionMode() != ERanHoldActionMode::None))
	{
		OpenPMarketRegModal(PosX, PosY);
		return FReply::Handled();
	}

	if (Net->HasHoldItem() && Net->GetHoldActionMode() == ERanHoldActionMode::None)
	{
		const FRanInvenItemInfo& Hold = Net->GetCachedHoldItem();
		int32 HoldType = -1;
		{
			FString HoldStem; int32 IX = 0, IY = 0;
			Net->GetItemIconInfo(Hold.MainID, Hold.SubID, HoldStem, IX, IY, HoldType);
		}
		if (HoldType == 6) // ITEM_GRINDING
		{
			Net->SendGrindingRequest(PosX, PosY);
			return FReply::Handled();
		}
		if (Net->IsDisguiseItem(Hold.MainID, Hold.SubID))
		{
			Net->SendInvenDisguise(PosX, PosY);
			return FReply::Handled();
		}
		if (HoldType == 13) // ITEM_CLEANSER
		{
			Net->SendInvenCleanser(PosX, PosY);
			return FReply::Handled();
		}
		if (HoldType == 36) // ITEM_PET_FOOD
		{
			const int32 ActivePetT = (Net->GetActivePetType() >= 0) ? Net->GetActivePetType() : 0;
			Net->SendPetGiveFood(PosX, PosY, ActivePetT);
			return FReply::Handled();
		}
		if (HoldType == 46) // ITEM_VEHICLE_OIL
		{
			Net->SendVehicleGiveBattery(PosX, PosY);
			return FReply::Handled();
		}
		TryPlaceOrSwapHoldInInven(PosX, PosY);
		return FReply::Handled();
	}

	if (Net->IsFieldConnected())
	{
		Net->SendInvenToHold(PosX, PosY);
		return FReply::Handled();
	}
	return OnInventoryCellRightClicked(PosX, PosY);
}

FReply ARanPlayerController::OnInventoryEmptyCellClicked(int32 PosX, int32 PosY)
{
	TryPlaceOrSwapHoldInInven(PosX, PosY);
	return FReply::Handled();
}

FReply ARanPlayerController::OnInventoryCellRightClicked(int32 PosX, int32 PosY)
{
	if (IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift))
	{
		URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		const FRanInvenItemInfo* Found = LocalInventory.FindByPredicate([&](const FRanInvenItemInfo& I) { return I.PosX == PosX && I.PosY == PosY; });
		if (Found)
		{
			int32 IType = -1;
			if (Net) { FString S; int32 IX = 0, IY = 0; Net->GetItemIconInfo(Found->MainID, Found->SubID, S, IX, IY, IType); }
			FRanQuickbarSync::HandleCellRightClick(this, ERanQuickSlotKind::InventoryItem, -1, Found->MainID, Found->SubID, PosX, PosY, IType, FRanQuickbarSync::IsAllowedActionQuickItemType(IType));
		}
		return FReply::Handled();
	}

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net || Net->HasHoldItem()) return FReply::Handled();

	FRanInvenItemInfo FoundCopy;
	const FRanInvenItemInfo* FoundItem = LocalInventory.FindByPredicate([&](const FRanInvenItemInfo& I) {
		return I.PosX == PosX && I.PosY == PosY;
	});
	if (!FoundItem && !Net->GetItemAtGridCell(LocalInventory, PosX, PosY, FoundCopy))
	{
		return FReply::Handled();
	}
	const FRanInvenItemInfo& TargetItem = FoundItem ? *FoundItem : FoundCopy;
	const int32 UseX = TargetItem.PosX;
	const int32 UseY = TargetItem.PosY;

	int32 ItemType = 2;
	{
		FString Stem; int32 IX = 0, IY = 0;
		Net->GetItemIconInfo(TargetItem.MainID, TargetItem.SubID, Stem, IX, IY, ItemType);
	}
	const FString ItemName = Net->GetItemName(TargetItem.MainID, TargetItem.SubID);

	if (ItemType == 0 || ItemType == 45) // ITEM_SUIT / ITEM_VEHICLE
	{
		int32 TargetSlot = (ItemType == 45) ? 13 : -1;
		FRanItemStatMeta Meta;
		if (TargetSlot < 0 && Net->GetItemStatMeta(TargetItem.MainID, TargetItem.SubID, Meta))
		{
			switch (Meta.SuitType)
			{
			case 0:  TargetSlot = 0; break;
			case 1:  TargetSlot = 1; break;
			case 2:  TargetSlot = 2; break;
			case 3:  TargetSlot = 3; break;
			case 4:  TargetSlot = 4; break;
			case 5:  TargetSlot = Net->IsUseArmSub() ? 11 : 5; break;
			case 6:  TargetSlot = 7; break;
			case 7:  TargetSlot = 8; break;
			case 8:  TargetSlot = LocalEquippedItems.Contains(9) && !LocalEquippedItems.Contains(10) ? 10 : 9; break;
			case 11: TargetSlot = 13; break;
			case 19: TargetSlot = 14; break;
			case 20: TargetSlot = 15; break;
			case 21: TargetSlot = LocalEquippedItems.Contains(16) && !LocalEquippedItems.Contains(17) ? 17 : 16; break;
			case 22: TargetSlot = 18; break;
			case 23: TargetSlot = 19; break;
			default: break;
			}
		}
		if (TargetSlot < 0)
		{
			TargetSlot = Net->IsUseArmSub() ? 11 : 5;
			if (ItemName.Contains(TEXT("Hat")) || ItemName.Contains(TEXT("Helm")) || ItemName.Contains(TEXT("Cap")) || ItemName.Contains(TEXT("หมวก"))) TargetSlot = 0;
			else if (ItemName.Contains(TEXT("Shirt")) || ItemName.Contains(TEXT("Suit")) || ItemName.Contains(TEXT("Coat")) || ItemName.Contains(TEXT("Jacket")) || ItemName.Contains(TEXT("เสื้อ"))) TargetSlot = 1;
			else if (ItemName.Contains(TEXT("Pant")) || ItemName.Contains(TEXT("Skirt")) || ItemName.Contains(TEXT("กางเกง"))) TargetSlot = 2;
			else if (ItemName.Contains(TEXT("Glove")) || ItemName.Contains(TEXT("ถุงมือ"))) TargetSlot = 3;
			else if (ItemName.Contains(TEXT("Shoe")) || ItemName.Contains(TEXT("Boot")) || ItemName.Contains(TEXT("รองเท้า"))) TargetSlot = 4;
			else if (ItemName.Contains(TEXT("Neck")) || ItemName.Contains(TEXT("สร้อย"))) TargetSlot = 7;
			else if (ItemName.Contains(TEXT("Ring")) || ItemName.Contains(TEXT("แหวน"))) TargetSlot = 9;
			else if (ItemName.Contains(TEXT("Ear")) || ItemName.Contains(TEXT("หู"))) TargetSlot = 15;
		}
		if (Net->IsItemRestrictedForLocalChar(TargetItem.MainID, TargetItem.SubID))
		{
			ShowSoftBanner(3, TEXT("ไม่สามารถสวมใส่ไอเท็มได้"), TEXT("ตัวละครไม่ตรงเงื่อนไขการใช้งานไอเท็มนี้"), 2.4f);
			return FReply::Handled();
		}
		Net->SendEquipInvenToSlot(UseX, UseY, TargetSlot);
		if (TargetSlot == 5 || TargetSlot == 11)
		{
			if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn())) RanChar->SetWeaponVisible(true);
		}
	}
	else if (ItemType == 2) // ITEM_CURE
	{
		Net->SendUsePotion(UseX, UseY);
		if (APawn* P = GetPawn()) SpawnSkillVfxRing(P->GetActorLocation(), FLinearColor(0.20f, 1.0f, 0.45f), 3.0f, 0.50f);
	}
	else if (ItemType == 3) // ITEM_SKILL
	{
		Net->SendLearnSkill(UseX, UseY);
		AppendChatLine(FString::Printf(TEXT("[Skill] ใช้ตำราเรียนทักษะ %s"), *ItemName), 6);
	}
	else if (ItemType == 4) // ITEM_RECALL
	{
		Net->SendUseRecall(UseX, UseY);
		PlayRanSfx(TEXT("SFX_Ran_Recall"), 0.75f);
		AppendChatLine(FString::Printf(TEXT("[Inven] ใช้ไอเท็มวาร์ปกลับจุดเซฟ %s"), *ItemName), 6);
	}
	else if (ItemType == 51) // ITEM_TELEPORT_CARD
	{
		PendingTeleportPosX = UseX;
		PendingTeleportPosY = UseY;
		bTeleportConfirmOpen = true;
		if (TeleportConfirmTextBlock.IsValid())
		{
			TeleportConfirmTextBlock->SetText(FText::FromString(FString::Printf(TEXT("ต้องการใช้การ์ดวาร์ป '%s' ทันทีใช่หรือไม่?"), *ItemName)));
		}
		RefreshUIState();
	}
	else if (ItemType == 12) // ITEM_BOX
	{
		Net->SendBoxOpen(UseX, UseY, FMath::Max(0, LocalCharProfile.Level));
	}
	else if (ItemType == 22) // ITEM_RANDOMITEM
	{
		Net->SendRandomBoxOpen(UseX, UseY, FMath::Max(0, LocalCharProfile.Level));
	}
	else if (ItemType == 9 || ItemType == 10 || ItemType == 11) // SKP / STAT / SKP+STAT RESET
	{
		PendingResetPosX = UseX;
		PendingResetPosY = UseY;
		bResetConfirmOpen = true;
		if (ResetConfirmTextBlock.IsValid())
		{
			ResetConfirmTextBlock->SetText(FText::FromString(FString::Printf(TEXT("ต้องการใช้งาน '%s' เพื่อรีเซ็ตแต้มใช่หรือไม่?"), *ItemName)));
		}
		RefreshUIState();
	}
	else if (ItemType == 19) // ITEM_STORAGE_CONNECT
	{
		Net->SendStorageOpenCard(UseX, UseY);
	}
	else if (ItemType == 35) // ITEM_PET_CARD
	{
		if (Net->IsPetActive()) Net->SendPetUnuseCard();
		else Net->SendPetUseCard(UseX, UseY, false);
	}
	else if (ItemType == 54) // ITEM_TAXI_CARD
	{
		if (ParityWindows.IsValid())
		{
			ParityWindows->OpenTaxiWindow(this, UseX, UseY);
		}
	}
	else if (ItemType == 6 || Net->IsDisguiseItem(TargetItem.MainID, TargetItem.SubID) || ItemType == 13 || ItemType == 36 || ItemType == 46)
	{
		if (Net->IsFieldConnected())
		{
			Net->SendInvenToHold(UseX, UseY);
		}
		ShowSoftBanner(2, TEXT("เลือกไอเท็มเป้าหมาย"), TEXT("คลิกไอเท็มเป้าหมายในกระเป๋า เพื่อใช้งาน"), 2.6f);
	}
	else if (FRanQuickbarSync::IsAllowedActionQuickItemType(ItemType))
	{
		Net->SendUsePotion(UseX, UseY);
	}
	return FReply::Handled();
}

void ARanPlayerController::RefreshInventoryUI()
{
	if (!InventoryListBox.IsValid()) return;
	InventoryListBox->ClearChildren();
	InventoryIconBrushes.Reset();

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FSlateFontInfo ItemFont = GetThaiFont(9);

	// Authentic RAN Online 6x10 Dark Inventory Slot Grid per Page (Page 1: Y=0..9, Page 2: Y=10..19, Page 3: Y=20..29)
	constexpr int32 ColsPerRow = 6;
	constexpr int32 RowsPerPage = 10;
	const int32 PageStartY = ActiveInvenPage * RowsPerPage;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const bool bHolding = (Net && Net->HasHoldItem() && Net->GetHoldActionMode() == ERanHoldActionMode::None);

	for (int32 r = 0; r < RowsPerPage; ++r)
	{
		TSharedRef<SHorizontalBox> RowBox = SNew(SHorizontalBox);
		for (int32 c = 0; c < ColsPerRow; ++c)
		{
			const int32 GridPosY = PageStartY + r;
			FRanInvenItemInfo CellItem;
			bool bHasItem = false;
			if (Net)
			{
				bHasItem = Net->GetItemAtGridCell(LocalInventory, c, GridPosY, CellItem);
			}
			else
			{
				for (const FRanInvenItemInfo& It : LocalInventory)
				{
					if (It.PosX == c && It.PosY == GridPosY) { CellItem = It; bHasItem = true; break; }
				}
			}

			if (bHasItem)
			{
				const bool bIsOriginCell = (CellItem.PosX == c && CellItem.PosY == GridPosY);
				const FString Name = Net ? Net->GetItemName(CellItem.MainID, CellItem.SubID) : FString::Printf(TEXT("Item (%d,%d)"), CellItem.MainID, CellItem.SubID);
				int32 IType = -1;
				TSharedPtr<FSlateBrush> Brush;
				if (Net)
				{
					FString Stem; int32 IX = 0, IY = 0;
					if (Net->GetItemIconInfo(CellItem.MainID, CellItem.SubID, Stem, IX, IY, IType))
					{
						Brush = MakeRanIconBrush(Stem, IX, IY, 38.0f);
						if (Brush.IsValid()) InventoryIconBrushes.Add(Brush);
					}
					if (!Brush.IsValid())
					{
						if (!FallbackItemIconBrush.IsValid())
						{
							FallbackItemIconBrush = MakeRanIconBrush(TEXT("box_item"), 0, 0, 38.0f);
							if (!FallbackItemIconBrush.IsValid())
							{
								FallbackItemIconBrush = MakeRanIconBrush(TEXT("card_item"), 0, 0, 38.0f);
							}
						}
						Brush = FallbackItemIconBrush;
					}
				}
				const bool bAllowedQuick = FRanQuickbarSync::IsAllowedActionQuickItemType(IType);
				const FString Tooltip = bAllowedQuick
					? FString::Printf(TEXT("%s\nจำนวน: %d\n[คลิกซ้าย: หยิบ/ใช้ | คลิกขวา: ใช้ทันที | ลาก: วางช่อง Q W E A S D]"), *Name, CellItem.TurnNum)
					: FString::Printf(TEXT("%s\nจำนวน: %d\n[คลิกซ้าย: หยิบ/สลับ | คลิกขวา: สวมใส่/ใช้งาน]"), *Name, CellItem.TurnNum);

				TSharedRef<SOverlay> SlotContent = SNew(SOverlay);
				if (bIsOriginCell && Brush.IsValid())
				{
					SlotContent->AddSlot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)[ SNew(SImage).Image(Brush.Get()) ];
				}
				else if (Brush.IsValid())
				{
					SlotContent->AddSlot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)[ SNew(SImage).Image(Brush.Get()).ColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.35f)) ];
				}
				else if (bIsOriginCell)
				{
					SlotContent->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(ItemFont).Text(FText::FromString(Name.Left(4))).ColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.96f, 1.0f)))
					];
				}

				TSharedRef<SRanQuickSlotCell> CellWidget = SNew(SRanQuickSlotCell)
					.Controller(this)
					.SlotKind(ERanQuickSlotKind::InventoryItem)
					.MainID(CellItem.MainID)
					.SubID(CellItem.SubID)
					.PosX(CellItem.PosX)
					.PosY(CellItem.PosY)
					.ItemType(IType)
					.bAllowedActionQuick(bAllowedQuick)
					.bHasDisguise(CellItem.DisguiseMainID >= 0)
					.Grade(bIsOriginCell ? CellItem.GetMaxGrade() : 0)
					.StackCount(bIsOriginCell ? CellItem.TurnNum : 1)
					.ItemName(Name)
					.IconBrush(Brush)
					.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnInventoryItemClicked, CellItem.PosX, CellItem.PosY))
					.OnSlotRightClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnInventoryCellRightClicked, CellItem.PosX, CellItem.PosY))
					[
						SNew(SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(RanSRGB(18, 20, 24, 232))
						.Padding(FMargin(0.0f))
						[
							SlotContent
						]
					];
				if (ParityWindows.IsValid())
				{
					CellWidget->SetToolTip(ParityWindows->BuildItemToolTip(this, CellItem.MainID, CellItem.SubID, &CellItem));
				}
				else
				{
					CellWidget->SetToolTipText(FText::FromString(Tooltip));
				}

				RowBox->AddSlot().AutoWidth().Padding(1.0f)
				[
					SNew(SBox).WidthOverride(42.0f).HeightOverride(42.0f)
					[
						SNew(SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(CellItem.DisguiseMainID >= 0 ? RanSRGB(65, 165, 195, 235) : RanSRGB(72, 76, 82, 230))
						.Padding(FMargin(1.0f))
						[
							CellWidget
						]
					]
				];
			}
			else
			{
				RowBox->AddSlot().AutoWidth().Padding(1.0f)
				[
					SNew(SBox).WidthOverride(42.0f).HeightOverride(42.0f)
					[
						SNew(SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(bHolding ? RanSRGB(92, 165, 225, 235) : RanSRGB(56, 60, 65, 220))
						.Padding(FMargin(1.0f))
						[
							SNew(SRanQuickSlotCell)
							.Controller(this)
							.SlotKind(ERanQuickSlotKind::InventoryItem)
							.MainID(-1)
							.SubID(-1)
							.PosX(c)
							.PosY(GridPosY)
							.OnSlotClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnInventoryEmptyCellClicked, c, GridPosY))
							.ToolTipText(bHolding
								? FText::FromString(TEXT("ช่องว่าง — คลิกซ้ายเพื่อวางไอเท็มจากมือ"))
								: FText::GetEmpty())
							[
								SNew(SBorder)
								.BorderImage(WhiteBrush)
								.BorderBackgroundColor(RanSRGB(14, 15, 17, 225))
							]
						]
					]
				];
			}
		}
		InventoryListBox->AddSlot().AutoHeight()[ RowBox ];
	}

	if (InventoryGoldTextBlock.IsValid())
	{
		const FString HoldSuffix = bHolding ? TEXT(" | [ถือไอเท็ม: คลิกช่องว่างเพื่อวาง หรือคลิกพื้นเพื่อทิ้ง]") : TEXT("");
		InventoryGoldTextBlock->SetText(FText::FromString(FString::Printf(TEXT("เงิน: %lld Gold | ไอเท็ม: %d ชิ้น%s"), LocalMoney, LocalInventory.Num(), *HoldSuffix)));
	}
	if (ParityWindows.IsValid())
	{
		ParityWindows->RefreshInventoryExtras(this);
	}
}

void ARanPlayerController::ToggleCharacterWindow()
{
	bCharacterOpen = !bCharacterOpen;
	PlayRanSfx(bCharacterOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	if (bCharacterOpen) RefreshCharacterUI();
	RefreshUIState();
}

void ARanPlayerController::HandleCharProfileReceived(const FRanCharProfile& Profile)
{
	if (PrevKnownCharLevel > 0 && Profile.Level > PrevKnownCharLevel)
	{
		PlayRanSfx(TEXT("SFX_Ran_LevelUp"), 0.85f);
	}
	PrevKnownCharLevel = Profile.Level;
	LocalCharProfile = Profile;
	LocalMoney = Profile.Money;
	LocalExp = Profile.ExpNow;
	if (SkillPointFooterTextBlock.IsValid())
	{
		SkillPointFooterTextBlock->SetText(FText::FromString(FString::Printf(TEXT("แต้มสกิลคงเหลือ: %d"), Profile.SkillPoint)));
	}
	const int32 ClassIdx = FRanCharacterAppearance::DetectWeaponArchetype(Profile.ClassFlags);
	if (PlayerPortraitImg.IsValid() && ClassIconBrushes[FMath::Clamp(FRanCharacterAppearance::GetWeaponGripSpec(ClassIdx).AnimClassIdx, 0, 4)].IsValid())
	{
		PlayerPortraitImg->SetImage(ClassIconBrushes[FMath::Clamp(FRanCharacterAppearance::GetWeaponGripSpec(ClassIdx).AnimClassIdx, 0, 4)].Get());
	}
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		// Exact Juver2010 GLCharDefine.h female bitmask:
		// ARCHER_W(0x0004) | SHAMAN_W(0x0008) | EXTREME_W(0x0020) | BRAWLER_W(0x0040) |
		// SWORDSMAN_W(0x0080) | GUNNER_W(0x0800) | ASSASSIN_W(0x2000) | TRICKER_W(0x8000)
		const bool bIsFemale = (Profile.ClassFlags & (0x0004 | 0x0008 | 0x0020 | 0x0040 | 0x0080 | 0x0800 | 0x2000 | 0x8000)) != 0;
		RanChar->SetGenderFemale(bIsFemale);
		RanChar->SetFaceStyle(Profile.FaceIdx);
		RanChar->SetHairStyle(Profile.HairIdx, Profile.HairColor);
		RanChar->SetWeaponType(ClassIdx);
		URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		const bool bUseSub = (Net && Net->IsUseArmSub());
		const bool bHasEquippedWeapon = bUseSub
			? (LocalEquippedItems.Contains(11) || LocalEquippedItems.Contains(12))
			: (LocalEquippedItems.Contains(5) || LocalEquippedItems.Contains(6));
		RanChar->SetWeaponVisible(bHasEquippedWeapon);
		// Equip clean 3D RAN modular starter outfit if male and no PUTON body slots have been applied yet
		if (!bIsFemale && !LocalEquippedItems.Contains(1) && !LocalEquippedItems.Contains(2))
		{
			RanChar->SetCostumePreset(3);
		}
	}
	RefreshVitalsHUD();
	RefreshCharacterUI();
	RefreshLocalPlayerNameplate();
	HandleStatusChanged(CurrentStatus);
	AppendChatLine(FString::Printf(TEXT("[Char] %s (Lv.%d) | POW:%d STR:%d SPI:%d DEX:%d STA:%d | แต้มสกิล:%d"),
		*Profile.CharName, Profile.Level, Profile.Pow, Profile.Str, Profile.Spi, Profile.Dex, Profile.Sta, Profile.SkillPoint), 6);
}

void ARanPlayerController::HandlePutOnItemReceived(int32 SlotIndex, int32 MainID, int32 SubID)
{
	LocalEquippedItems.Add(SlotIndex, FIntPoint(MainID, SubID));
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (TSharedPtr<SImage>* ImgPtr = EquipSlotImages.Find(SlotIndex))
	{
		if (ImgPtr->IsValid() && Net)
		{
			FString Stem; int32 IX = 0, IY = 0, IType = 0;
			if (Net->GetItemIconInfo(MainID, SubID, Stem, IX, IY, IType))
			{
				TSharedPtr<FSlateBrush> Brush = MakeRanIconBrush(Stem, IX, IY, 32.0f);
				if (Brush.IsValid())
				{
					EquipSlotBrushes.Add(SlotIndex, Brush);
					(*ImgPtr)->SetImage(Brush.Get());
					(*ImgPtr)->SetVisibility(EVisibility::Visible);
				}
			}
		}
	}

	// Update 3D modular headgear (Slot 0), body armor (1..4), active weapon mesh (RHAND=5, LHAND=6, RHAND_S=11, LHAND_S=12), vehicle (13), or wings (19)
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		// v4.9.1: Honor Costume DisguiseMainID/SubID when present on EquippedPutOnItems!
		int32 VisMainID = MainID;
		int32 VisSubID = SubID;
		if (Net)
		{
			FRanPutOnItemInfo EqInfo;
			if (Net->GetEquippedPutOnItem(SlotIndex, EqInfo) && EqInfo.DisguiseMainID >= 0 && EqInfo.DisguiseSubID >= 0)
			{
				VisMainID = EqInfo.DisguiseMainID;
				VisSubID = EqInfo.DisguiseSubID;
			}
		}
		const bool bFemaleChar = RanChar->IsFemaleCharacter();
		const FString GearAsset = Net ? Net->GetItemCpsAssetForGender(VisMainID, VisSubID, bFemaleChar) : FString();
		const FString GearCps = Net ? Net->GetItemCpsFileNameForGender(VisMainID, VisSubID, bFemaleChar) : FString();
		const FString GearToken = !GearAsset.IsEmpty() ? GearAsset : GearCps;
		const bool bUseSub = (Net && Net->IsUseArmSub());
		if (SlotIndex == 0 && !GearToken.IsEmpty())
		{
			RanChar->SetHeadGearMesh(GearToken);
		}
		else if (SlotIndex == 1 || SlotIndex == 2 || SlotIndex == 3 || SlotIndex == 4)
		{
			RanChar->SetBodyArmorVariant(SlotIndex, VisMainID, VisSubID);
		}
		else if (SlotIndex == 19)
		{
			RanChar->SetWingsFromPutOn(true, GearToken);
		}
		else if (SlotIndex == 13)
		{
			if (RanChar->IsVehicleMounted())
			{
				RanChar->SetVehicleStateFromServer(true, RanChar->GetVehicleType(), GearToken);
			}
		}
		else if (((SlotIndex == 5 || SlotIndex == 6) && !bUseSub) || ((SlotIndex == 11 || SlotIndex == 12) && bUseSub))
		{
			const FString WeapToken = (!GearCps.IsEmpty() && GearCps.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
				? GearCps
				: GearToken;
			const int32 MainWeapSlot = bUseSub ? 11 : 5;
			const int32 SubWeapSlot  = bUseSub ? 12 : 6;
			int32 CurRM = -1, CurRS = -1, CurLM = -1, CurLS = -1;
			if (const FIntPoint* P = LocalEquippedItems.Find(MainWeapSlot)) { CurRM = P->X; CurRS = P->Y; }
			if (const FIntPoint* P = LocalEquippedItems.Find(SubWeapSlot))  { CurLM = P->X; CurLS = P->Y; }

			if (SlotIndex == 6 || SlotIndex == 12)
			{
				// v4.9.3: Check whether the active main weapon (Slot 5/11, incl. Disguise) already defines a dual-hand left piece (Dual Guns, Gauntlets, Dual Blades)!
				FString MainDualLTok;
				if (Net && CurRM >= 0 && CurRS >= 0)
				{
					int32 EffRM = CurRM, EffRS = CurRS;
					FRanPutOnItemInfo MainEqInfo;
					if (Net->GetEquippedPutOnItem(MainWeapSlot, MainEqInfo) && MainEqInfo.DisguiseMainID >= 0 && MainEqInfo.DisguiseSubID >= 0)
					{
						EffRM = MainEqInfo.DisguiseMainID;
						EffRS = MainEqInfo.DisguiseSubID;
					}
					const FString MainDualLAsset = Net->GetItemCpsLeftAssetForGender(EffRM, EffRS, bFemaleChar);
					const FString MainDualLCps   = Net->GetItemCpsLeftFileNameForGender(EffRM, EffRS, bFemaleChar);
					MainDualLTok = (!MainDualLCps.IsEmpty() && MainDualLCps.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
						? MainDualLCps
						: (!MainDualLAsset.IsEmpty() ? MainDualLAsset : MainDualLCps);
				}

				// v4.9.2/v4.9.3: NEVER show a left-hand 3D weapon for Ammo items (Arrows/Bullets/Charms) — fixes Double-Bow WITHOUT erasing Dual-Hand left weapons (Dual Guns)!
				if (!Net || !Net->IsAmmoItem(MainID, SubID))
				{
					if (!WeapToken.IsEmpty())
					{
						RanChar->SetLeftWeaponVisible(true, WeapToken);
					}
					else if (!MainDualLTok.IsEmpty())
					{
						RanChar->SetLeftWeaponVisible(true, MainDualLTok);
					}
					else
					{
						RanChar->SetLeftWeaponVisible(false);
					}
				}
				else if (!MainDualLTok.IsEmpty())
				{
					RanChar->SetLeftWeaponVisible(true, MainDualLTok);
				}
				else
				{
					RanChar->SetLeftWeaponVisible(false);
				}
				if (Net && CurRM >= 0)
				{
					RanChar->SetWeaponAniSubType(Net->ComputeWeaponAniSubType(CurRM, CurRS, CurLM, CurLS));
				}
			}
			else
			{
				const int32 Archetype = FRanCharacterAppearance::DetectWeaponArchetype(LocalCharProfile.ClassFlags, GearCps, GearAsset);
				const int32 AniSub = Net ? Net->ComputeWeaponAniSubType(MainID, SubID, CurLM, CurLS) : -1;
				RanChar->SetWeaponType(Archetype);
				RanChar->SetWeaponAniSubType(AniSub);
				if (!WeapToken.IsEmpty())
				{
					RanChar->SetCustomWeaponMesh(WeapToken, Archetype);
				}
				// v4.9.2: Auto-equip dual-hand Left piece defined on Slot 5/11 (Brawler Gauntlets, Dual Guns, Dual Blades, etc.)
				const FString DualLAsset = Net ? Net->GetItemCpsLeftAssetForGender(VisMainID, VisSubID, bFemaleChar) : FString();
				const FString DualLCps = Net ? Net->GetItemCpsLeftFileNameForGender(VisMainID, VisSubID, bFemaleChar) : FString();
				const FString DualLTok = (!DualLCps.IsEmpty() && DualLCps.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
					? DualLCps
					: (!DualLAsset.IsEmpty() ? DualLAsset : DualLCps);
				if (!DualLTok.IsEmpty())
				{
					RanChar->SetLeftWeaponVisible(true, DualLTok);
				}
				else if (CurLM < 0 || (Net && Net->IsAmmoItem(CurLM, CurLS)))
				{
					RanChar->SetLeftWeaponVisible(false);
				}
				RanChar->SetWeaponVisible(true);
				int32 EffectiveGrade = RanChar->GetWeaponUpgradeGrade();
				int32 CliGrade = 0;
				if (FParse::Value(FCommandLine::Get(), TEXT("RanTestGrade="), CliGrade))
				{
					EffectiveGrade = CliGrade;
				}
				RanChar->SetWeaponUpgradeAura(EffectiveGrade);
			}
		}
	}
	if (bCharacterOpen)
	{
		RefreshCharacterUI();
	}
}

void ARanPlayerController::RefreshCharacterUI()
{
	const FString MapName = URanNetBridgeSubsystem::GetRanMapName(CurrentMapMain, CurrentMapSub);
	FVector RanPos = FVector::ZeroVector;
	if (APawn* P = GetPawn())
	{
		RanPos = URanNetBridgeSubsystem::UnrealPosToRanPos(P->GetActorLocation());
	}

	const TCHAR* SchoolNames[3] = { TEXT("SacredGate"), TEXT("MysticPeak"), TEXT("Phoenix") };
	const TCHAR* SchoolStr = SchoolNames[FMath::Clamp(LocalCharProfile.School, 0, 2)];
	const FString DisplayCharName = LocalCharProfile.CharName.IsEmpty()
		? FString::Printf(TEXT("ตัวละคร #%d"), SelectedCharId)
		: LocalCharProfile.CharName;

	if (CharHeaderTextBlock.IsValid())
	{
		CharHeaderTextBlock->SetText(FText::FromString(FString::Printf(TEXT("Lv.%d  %s\nสถาบัน %s"), LocalCharProfile.Level, *DisplayCharName, SchoolStr)));
	}
	UpdateCharacterRankDisplay();
	const TCHAR* CharTabNames[2] = { TEXT("พื้นฐาน"), TEXT("อื่นๆ") };
	for (int32 ct = 0; ct < 2; ++ct)
	{
		if (CharTabTexts[ct].IsValid())
		{
			CharTabTexts[ct]->SetText(FText::FromString(FString::Printf(TEXT("%s %s"), ct == ActiveCharTab ? TEXT("●") : TEXT("○"), CharTabNames[ct])));
		}
	}

	if (!CharInfoBodyTextBlock.IsValid()) return;
	if (ActiveCharTab == 0)
	{
		URanNetBridgeSubsystem* CharNet = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		int64 CharExpMax = CharNet ? CharNet->GetLocalExpMax() : LocalCharProfile.ExpMax;
		if (CharNet)
		{
			const int64 TableExpMax = CharNet->GetExpMaxForLevel(FMath::Max(1, LocalCharProfile.Level), (LocalCharProfile.ClassFlags & 0x0030) != 0);
			if (!CharNet->IsConnected() || CharExpMax <= 0 || (CharExpMax == 100 && TableExpMax > 100))
			{
				if (TableExpMax > 0)
				{
					CharExpMax = TableExpMax;
				}
			}
		}
		const FRanCharDerivedStats Derived = CharNet ? CharNet->GetLocalDerivedCharStats() : FRanCharDerivedStats();
		const int32 ShowPow = (Derived.SumPow > 0) ? Derived.SumPow : LocalCharProfile.Pow;
		const int32 ShowDex = (Derived.SumDex > 0) ? Derived.SumDex : LocalCharProfile.Dex;
		const int32 ShowSpi = (Derived.SumSpi > 0) ? Derived.SumSpi : LocalCharProfile.Spi;
		const int32 ShowStr = (Derived.SumStr > 0) ? Derived.SumStr : LocalCharProfile.Str;
		const int32 ShowSta = (Derived.SumSta > 0) ? Derived.SumSta : LocalCharProfile.Sta;
		const int32 ShowDmgLow = (Derived.DamageLow > 0) ? Derived.DamageLow : LocalCharProfile.AP;
		const int32 ShowDmgHigh = (Derived.DamageHigh >= ShowDmgLow) ? Derived.DamageHigh : ShowDmgLow;
		const int32 ShowDef = (Derived.Defense > 0) ? Derived.Defense : LocalCharProfile.DP;
		CharInfoBodyTextBlock->SetText(FText::FromString(FString::Printf(
			TEXT("แต้มคงเหลือ : %d   (สกิล: %d)\n")
			TEXT("POW : %d    DEX : %d    SPI : %d\n")
			TEXT("STR : %d    STA : %d\n")
			TEXT("────────────────────\n")
			TEXT("โจมตี : %d ~ %d   ป้องกัน : %d\n")
			TEXT("แม่นยำ : %d   หลบหลีก : %d\n")
			TEXT("PA : %d   SA : %d   MA : %d\n")
			TEXT("HP  : %d / %d   MP  : %d / %d\n")
			TEXT("SP  : %d / %d   CP  : %d / %d\n")
			TEXT("EXP : %lld / %lld\n")
			TEXT("เงิน : %lld Gold"),
			LocalCharProfile.StatsPoint, LocalCharProfile.SkillPoint,
			ShowPow, ShowDex, ShowSpi,
			ShowStr, ShowSta,
			ShowDmgLow, ShowDmgHigh, ShowDef,
			Derived.HitRate, Derived.AvoidRate,
			Derived.PA, Derived.SA, Derived.MA,
			LocalVitals.HP, LocalVitals.MaxHP, LocalVitals.MP, LocalVitals.MaxMP,
			LocalVitals.SP, LocalVitals.MaxSP, LocalVitals.CP, LocalVitals.MaxCP,
			LocalExp, CharExpMax, LocalMoney)));
	}
	else
	{
		CharInfoBodyTextBlock->SetText(FText::FromString(FString::Printf(
			TEXT("แผนที่ : %s (%d,%d)\n")
			TEXT("พิกัด  : (%d, %d)\n")
			TEXT("ผู้เล่นใกล้เคียง : %d\n")
			TEXT("มอน/NPC : %d\n")
			TEXT("ทักษะที่เรียน : %d สกิล\n")
			TEXT("ไอเท็มในกระเป๋า : %d ชิ้น\n")
			TEXT("────────────────────\n")
			TEXT("[F1-F4] สลับหน้าสกิล\n")
			TEXT("[1-0] เลือกสกิล  [คลิกขวา] ใช้สกิล\n")
			TEXT("[Q/W/E/A/S/D] ช่องไอเท็มด่วน\n")
			TEXT("[I] กระเป๋า  [C] ตัวละคร\n")
			TEXT("[K] ทักษะ   [M] แผนที่ 2D\n")
			TEXT("[P] ปาร์ตี้  [T] ภารกิจ\n")
			TEXT("[G] คลับ    [F] เพื่อน\n")
			TEXT("[L] คลังเก็บของ [N] พาหนะ [V] ขี่พาหนะ\n")
			TEXT("[H] คู่มือ  [Space] เก็บของ"),
			*MapName, CurrentMapMain, CurrentMapSub,
			FMath::RoundToInt(RanPos.X), FMath::RoundToInt(RanPos.Z),
			SpawnedPlayers.Num(), SpawnedCrows.Num(),
			LocalSkills.Num(), LocalInventory.Num())));
	}
	if (CharStatUpBar.IsValid())
	{
		CharStatUpBar->SetVisibility(ActiveCharTab == 0 ? EVisibility::Visible : EVisibility::Collapsed);
	}
	if (ParityWindows.IsValid())
	{
		ParityWindows->RefreshCharacterWindow(this);
	}

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const bool bUseSub = bPhaseBMockActive ? bPhaseBMockUseArmSub : (Net ? Net->IsUseArmSub() : false);
	if (WeaponSetHighlightBorders[0].IsValid())
	{
		WeaponSetHighlightBorders[0]->SetBorderBackgroundColor(bUseSub ? RanSRGB(48, 54, 62, 180) : RanSRGB(245, 200, 75, 220));
	}
	if (WeaponSetHighlightBorders[1].IsValid())
	{
		WeaponSetHighlightBorders[1]->SetBorderBackgroundColor(bUseSub ? RanSRGB(245, 200, 75, 220) : RanSRGB(48, 54, 62, 180));
	}
	if (SwitchWeaponBtnText.IsValid())
	{
		SwitchWeaponBtnText->SetText(FText::FromString(bUseSub ? TEXT("สลับอาวุธ (II)") : TEXT("สลับอาวุธ (I)")));
	}
	for (int32 s = 0; s < 20; ++s)
	{
		FRanPutOnItemInfo Eq;
		bool bValidEq = false;
		if (bPhaseBMockActive && PhaseBMockPutOnItems.IsValidIndex(s) && PhaseBMockPutOnItems[s].IsValid())
		{
			Eq = PhaseBMockPutOnItems[s];
			bValidEq = true;
		}
		else if (Net && Net->GetEquippedPutOnItem(s, Eq) && Eq.IsValid())
		{
			bValidEq = true;
		}
		else if (const FIntPoint* FallbackPt = LocalEquippedItems.Find(s))
		{
			Eq.SlotIndex = s;
			Eq.MainID = FallbackPt->X;
			Eq.SubID = FallbackPt->Y;
			bValidEq = (Eq.MainID >= 0 && Eq.SubID >= 0);
		}

		if (EquipQuickCells[s].IsValid())
		{
			if (bValidEq)
			{
				const FString IName = Net ? Net->GetItemName(Eq.MainID, Eq.SubID) : FString::Printf(TEXT("Item %d-%d"), Eq.MainID, Eq.SubID);
				TSharedPtr<FSlateBrush> Brush;
				int32 IType = 0;
				if (Net)
				{
					FString Stem; int32 IX = 0, IY = 0;
					if (Net->GetItemIconInfo(Eq.MainID, Eq.SubID, Stem, IX, IY, IType))
					{
						Brush = MakeRanIconBrush(Stem, IX, IY, 32.0f);
						if (Brush.IsValid()) EquipSlotBrushes.Add(s, Brush);
					}
				}
				if (TSharedPtr<SImage>* ImgPtr = EquipSlotImages.Find(s))
				{
					if (ImgPtr->IsValid())
					{
						if (Brush.IsValid()) (*ImgPtr)->SetImage(Brush.Get());
						(*ImgPtr)->SetVisibility(Brush.IsValid() ? EVisibility::Visible : EVisibility::Collapsed);
					}
				}
				EquipQuickCells[s]->UpdateSlotPayload(Eq.MainID, Eq.SubID, -1, -1, IType, false, IName, Brush);
				EquipQuickCells[s]->SetDisguiseBadge(Eq.DisguiseMainID >= 0);
				EquipQuickCells[s]->SetGradeBadge(Eq.GetMaxGrade());
				if (ParityWindows.IsValid())
				{
					EquipQuickCells[s]->SetToolTip(ParityWindows->BuildItemToolTip(this, Eq.MainID, Eq.SubID, nullptr, nullptr, &Eq, s, Eq.DisguiseMainID, Eq.DisguiseSubID));
				}
			}
			else
			{
				if (TSharedPtr<SImage>* ImgPtr = EquipSlotImages.Find(s))
				{
					if (ImgPtr->IsValid()) (*ImgPtr)->SetVisibility(EVisibility::Collapsed);
				}
				EquipQuickCells[s]->UpdateSlotPayload(-1, -1, -1, -1, -1, false, FString(), nullptr);
				EquipQuickCells[s]->SetDisguiseBadge(false);
				EquipQuickCells[s]->SetGradeBadge(0);
				EquipQuickCells[s]->SetToolTip(TSharedPtr<IToolTip>());
			}
		}
	}
}

FReply ARanPlayerController::OnStatUpClicked(int32 StatType)
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendStatUp(StatType);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnEquipSlotClicked(int32 SlotIndex)
{
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (!Net->IsFieldConnected()) return FReply::Handled();
		FRanPutOnItemInfo Eq;
		const bool bSlotOccupied = (Net->GetEquippedPutOnItem(SlotIndex, Eq) && Eq.IsValid()) || LocalEquippedItems.Contains(SlotIndex);
		if (Net->HasHoldItem() && Net->GetHoldActionMode() == ERanHoldActionMode::None)
		{
			const FRanInvenItemInfo& Hold = Net->GetCachedHoldItem();
			if (Net->IsItemRestrictedForLocalChar(Hold.MainID, Hold.SubID))
			{
				ShowSoftBanner(3, TEXT("ไม่สามารถสวมใส่ไอเท็มได้"), TEXT("ตัวละครไม่ตรงเงื่อนไขการใช้งานไอเท็มนี้"), 2.4f);
				return FReply::Handled();
			}
			if (bSlotOccupied) Net->SendSlotExHold(SlotIndex);
			else Net->SendHoldToSlot(SlotIndex);
		}
		else if (bSlotOccupied)
		{
			Net->SendSlotToHold(SlotIndex);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnEquipCellClicked(int32 SlotIndex)
{
	return OnEquipSlotClicked(SlotIndex);
}

FReply ARanPlayerController::OnSwitchWeaponSetClicked()
{
	if (bPhaseBMockActive)
	{
		HandleArmSubChanged(!bPhaseBMockUseArmSub);
		return FReply::Handled();
	}
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (Net->IsFieldConnected())
		{
			Net->SendSlotChange();
		}
		else
		{
			HandleArmSubChanged(!Net->IsUseArmSub());
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnSkillUpClicked(int32 MainID, int32 SubID)
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendSkillUp(MainID, SubID);
			AppendChatLine(FString::Printf(TEXT("[Skill] ขออัปเกรดสกิล %s"), *Net->GetSkillName(MainID, SubID)), 6);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnNpcQuickBuyClicked()
{
	if (SelectedTargetCrowType != 1 || SelectedTargetID <= 0) return FReply::Handled();
	const FSyncedEntity* NpcEnt = SpawnedCrows.Find(SelectedTargetID);
	if (!NpcEnt) return FReply::Handled();

	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendBuyFromNpc(NpcEnt->NativeMainID, NpcEnt->NativeSubID, SelectedTargetID, 0, 0, 0, 1);
			AppendChatLine(FString::Printf(TEXT("[Shop] ส่งคำขอซื้อสินค้าช่องแรกจาก %s"), *SelectedTargetName), 6);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnNpcQuickSellClicked()
{
	if (SelectedTargetCrowType != 1 || SelectedTargetID <= 0) return FReply::Handled();
	const FSyncedEntity* NpcEnt = SpawnedCrows.Find(SelectedTargetID);
	if (!NpcEnt) return FReply::Handled();

	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendSellToNpc(NpcEnt->NativeMainID, NpcEnt->NativeSubID, SelectedTargetID);
			AppendChatLine(FString::Printf(TEXT("[Shop] ส่งคำขอขายไอเท็มให้ %s"), *SelectedTargetName), 6);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnPartyInviteClicked()
{
	int32 TargetGaea = (SelectedTargetCrowType == 0 && SelectedTargetID > 0) ? SelectedTargetID : 0;
	if (TargetGaea == 0 && SpawnedPlayers.Num() > 0)
	{
		TargetGaea = SpawnedPlayers.CreateConstIterator()->Key;
	}
	if (TargetGaea <= 0)
	{
		AppendChatLine(TEXT("[Party] กรุณาคลิกเลือกผู้เล่นที่ต้องการชวนเข้าปาร์ตี้ก่อน"), 2);
		return FReply::Handled();
	}
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendPartyInvite(TargetGaea);
			AppendChatLine(FString::Printf(TEXT("[Party] ส่งคำเชิญปาร์ตี้ไปยังผู้เล่น #%d แล้ว"), TargetGaea), 2);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnPartyAcceptClicked()
{
	if (!bHasPendingPartyInvite || PendingPartyMasterID <= 0) return FReply::Handled();
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendPartyAnswer(0, PendingPartyID, PendingPartyMasterID);
			if (PendingPartyID > 0)
			{
				ActivePartyID = PendingPartyID;
			}
			UE_LOG(LogTemp, Log, TEXT("[Party] Accept invite from %s (PartyID=%d MasterID=%d)"),
				*PendingPartyInviterName, PendingPartyID, PendingPartyMasterID);
			AppendChatLine(FString::Printf(TEXT("[Party] ตอบรับคำเชิญปาร์ตี้จาก %s แล้ว"), *PendingPartyInviterName), 2);
			bHasPendingPartyInvite = false;
			PendingPartyID = 0;
			PendingPartyMasterID = 0;
			RefreshSocialWindowUI();
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnPartyDeclineClicked()
{
	if (!bHasPendingPartyInvite || PendingPartyMasterID <= 0) return FReply::Handled();
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendPartyAnswer(1, PendingPartyID, PendingPartyMasterID);
			AppendChatLine(FString::Printf(TEXT("[Party] ปฏิเสธคำเชิญปาร์ตี้จาก %s"), *PendingPartyInviterName), 2);
			bHasPendingPartyInvite = false;
			PendingPartyID = 0;
			PendingPartyMasterID = 0;
			RefreshSocialWindowUI();
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnPartyLeaveClicked()
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const int32 NetPartyID = Net ? Net->GetActivePartyID() : -1;
	const int32 NetMemberCount = Net ? Net->GetCachedPartyMembers().Num() : 0;
	const bool bInParty = (ActivePartyID > 0) || (NetPartyID > 0) || (PartyMembers.Num() > 0) || (NetMemberCount > 0);
	if (!bInParty || !Net) return FReply::Handled();

	const int32 LeavePartyID = (ActivePartyID > 0) ? ActivePartyID : FMath::Max(0, NetPartyID);
	Net->SendPartyLeave(LeavePartyID);
	AppendChatLine(TEXT("[Party] ออกจากปาร์ตี้แล้ว"), 2);
	ActivePartyID = 0;
	PartyMembers.Empty();
	RefreshPartyOverlayHUD();
	RefreshSocialWindowUI();
	return FReply::Handled();
}

void ARanPlayerController::HandleStatUpFeedback(int32 StatType, int32 RemainingStatPoints)
{
	LocalCharProfile.StatsPoint = RemainingStatPoints;
	static const TCHAR* StatLabels[] = { TEXT("POW"), TEXT("STR"), TEXT("SPI"), TEXT("DEX"), TEXT("INT"), TEXT("STA") };
	switch (StatType)
	{
		case 0: LocalCharProfile.Pow++; break;
		case 1: LocalCharProfile.Str++; break;
		case 2: LocalCharProfile.Spi++; break;
		case 3: LocalCharProfile.Dex++; break;
		case 4: LocalCharProfile.IntStat++; break;
		case 5: LocalCharProfile.Sta++; break;
		default: break;
	}
	const TCHAR* Name = (StatType >= 0 && StatType <= 5) ? StatLabels[StatType] : TEXT("STAT");
	AppendChatLine(FString::Printf(TEXT("[Stat] อัปเกรด %s +1 สำเร็จ! (แต้มคงเหลือ: %d)"), Name, RemainingStatPoints), 6);
	ShowSoftBanner(0, FString::Printf(TEXT("อัปเกรด %s +1 สำเร็จ!"), Name), FString::Printf(TEXT("แต้มสเตตัสคงเหลือ: %d"), RemainingStatPoints), 2.8f);
	PlaySoftVfx(1);
	PlayRanSfx(TEXT("SFX_Ran_LevelUp"), 0.75f);
	if (APawn* P = GetPawn())
	{
		SpawnFloatingText(P->GetActorLocation() + FVector(0, 0, 120), FString::Printf(TEXT("%s +1"), Name), FColor(255, 230, 80), 42.0f);
	}
	RefreshCharacterUI();
}

void ARanPlayerController::HandleSkillUpFeedback(int32 SkillMainID, int32 SkillSubID, int32 NewLevel, int32 ResultCode)
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FString SName = Net ? Net->GetSkillName(SkillMainID, SkillSubID) : FString::Printf(TEXT("Skill(%d,%d)"), SkillMainID, SkillSubID);
	if (ResultCode == 0)
	{
		for (FRanSkillInfo& S : LocalSkills)
		{
			if (S.MainID == SkillMainID && S.SubID == SkillSubID)
			{
				S.Level = NewLevel;
				break;
			}
		}
		for (FHotbarSkillSlot& Slot : SkillHotbar)
		{
			if (Slot.MainID == SkillMainID && Slot.SubID == SkillSubID)
			{
				Slot.Level = NewLevel;
			}
		}
		if (LocalCharProfile.SkillPoint > 0) LocalCharProfile.SkillPoint--;
		AppendChatLine(FString::Printf(TEXT("[Skill] อัปเกรด %s -> Lv.%d สำเร็จ!"), *SName, NewLevel), 6);
		ShowSoftBanner(0, FString::Printf(TEXT("อัปสกิล %s Lv.%d"), *SName, NewLevel), TEXT("พลังทักษะเพิ่มขึ้นแล้ว!"), 3.0f);
		PlaySoftVfx(3);
		if (APawn* P = GetPawn())
		{
			SpawnSkillVfxRing(P->GetActorLocation(), FLinearColor(1.0f, 0.85f, 0.2f), 3.6f, 0.65f);
		}
		RefreshSkillWindowUI();
		RefreshHotbarUI();
		RefreshCharacterUI();
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[Skill] SkillUp %s failed Code=%d"), *SName, ResultCode);
		AppendChatLine(FString::Printf(TEXT("[Skill] อัปเกรด %s ไม่สำเร็จ"), *SName), 6);
		ShowSoftBanner(1, TEXT("อัปเกรดสกิลไม่สำเร็จ"), SName, 2.6f);
		PlaySoftVfx(4);
	}
}

void ARanPlayerController::HandlePartyInviteReceived(int32 PartyID, int32 MasterID, const FString& InviterName)
{
	PendingPartyID = PartyID;
	PendingPartyMasterID = MasterID;
	PendingPartyInviterName = InviterName;
	bHasPendingPartyInvite = (MasterID > 0);
	AppendChatLine(FString::Printf(TEXT("[Party] %s ชวนคุณเข้าปาร์ตี้! เปิดหน้าต่าง [P] เพื่อตอบรับ/ปฏิเสธ"), *InviterName), 2);
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT PARTY_INVITE PartyID=%d MasterID=%d Inviter='%s'"), PartyID, MasterID, *InviterName));
	ShowSoftBanner(3, TEXT("ได้รับคำเชิญปาร์ตี้!"), FString::Printf(TEXT("%s ชวนคุณเข้าร่วมปาร์ตี้ (กด P)"), *InviterName), 3.6f);
	PlaySoftVfx(0);
	ActiveSocialMode = 1;
	RefreshSocialWindowUI();
	if (ParityWindows.IsValid() && ParityWindows->IsPartyWindowOpen())
	{
		ParityWindows->RefreshPartyWindow(this);
	}
	RefreshUIState();
}

void ARanPlayerController::HandlePartyFeedback(int32 AnswerCode, const FString& TargetName)
{
	if (AnswerCode == 0)
	{
		AppendChatLine(FString::Printf(TEXT("[Party] %s เข้าร่วมปาร์ตี้แล้ว!"), *TargetName), 2);
		ShowSoftBanner(0, TEXT("เข้าร่วมปาร์ตี้สำเร็จ!"), TargetName, 2.8f);
		PlaySoftVfx(3);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[Party] Invite feedback Target='%s' Code=%d"), *TargetName, AnswerCode);
		AppendChatLine(FString::Printf(TEXT("[Party] %s ไม่สามารถเข้าร่วมปาร์ตี้ได้"), *TargetName), 2);
	}
	RefreshSocialWindowUI();
	if (ParityWindows.IsValid() && ParityWindows->IsPartyWindowOpen())
	{
		ParityWindows->RefreshPartyWindow(this);
	}
}

void ARanPlayerController::ShowSoftBanner(int32 BannerType, const FString& Title, const FString& SubText, float Duration)
{
	const int32 Idx = FMath::Clamp(BannerType, 0, 3);
	if (SoftBannerBgImage.IsValid() && SoftBannerBrushes[Idx].IsValid())
	{
		SoftBannerBgImage->SetImage(SoftBannerBrushes[Idx].Get());
	}
	if (SoftBannerBadgeImage.IsValid() && SoftBadgeBrushes[Idx].IsValid())
	{
		SoftBannerBadgeImage->SetImage(SoftBadgeBrushes[Idx].Get());
	}
	if (SoftBannerTitleText.IsValid())
	{
		SoftBannerTitleText->SetText(FText::FromString(Title));
	}
	if (SoftBannerSubText.IsValid())
	{
		SoftBannerSubText->SetText(FText::FromString(SubText));
	}
	SoftBannerDuration = FMath::Max(Duration, 1.0f);
	SoftBannerTimer = SoftBannerDuration;
	if (SoftBannerBox.IsValid())
	{
		SoftBannerBox->SetVisibility(EVisibility::HitTestInvisible);
		SoftBannerBox->SetRenderOpacity(1.0f);
	}
}

void ARanPlayerController::PlaySoftVfx(int32 VfxType, const FVector& WorldPos, bool bUseWorldPos)
{
	const int32 Idx = FMath::Clamp(VfxType, 0, 4);
	static const TCHAR* SeqNames[5] = {
		TEXT("vfx_ripple_burst"),
		TEXT("vfx_levelup_gold"),
		TEXT("vfx_wind_slash"),
		TEXT("vfx_upgrade_success"),
		TEXT("vfx_upgrade_fail")
	};
	if (SoftVfxFrames[Idx].Num() == 0)
	{
		for (int32 f = 1; f <= 9; ++f)
		{
			const FString RelPath = FString::Printf(TEXT("vfx/%s/frame_%02d"), SeqNames[Idx], f);
			TSharedPtr<FSlateBrush> FrameBrush = MakeSoftImageBrush(RelPath, 220.f, 220.f);
			if (FrameBrush.IsValid())
			{
				SoftVfxFrames[Idx].Add(FrameBrush);
			}
		}
	}
	if (SoftVfxFrames[Idx].Num() == 0) return;

	ActiveSoftVfxType = Idx;
	ActiveSoftVfxElapsed = 0.0f;
	bSoftVfxUseWorldPos = bUseWorldPos;
	ActiveSoftVfxWorldPos = WorldPos;
	if (SoftVfxImage.IsValid())
	{
		SoftVfxImage->SetImage(SoftVfxFrames[Idx][0].Get());
	}
	if (SoftVfxBox.IsValid())
	{
		SoftVfxBox->SetVisibility(EVisibility::HitTestInvisible);
		SoftVfxBox->SetRenderOpacity(1.0f);
	}
}

void ARanPlayerController::UpdateSoftBannerAndVfx(float DeltaTime)
{
	if (SoftBannerTimer > 0.0f)
	{
		SoftBannerTimer -= DeltaTime;
		if (SoftBannerBox.IsValid())
		{
			if (SoftBannerTimer <= 0.0f)
			{
				SoftBannerBox->SetVisibility(EVisibility::Collapsed);
			}
			else
			{
				const float FadeOut = FMath::Clamp(SoftBannerTimer / 0.55f, 0.0f, 1.0f);
				const float Age = SoftBannerDuration - SoftBannerTimer;
				const float FadeIn = FMath::Clamp(Age / 0.25f, 0.0f, 1.0f);
				SoftBannerBox->SetRenderOpacity(FMath::Min(FadeIn, FadeOut));
			}
		}
	}

	if (ActiveSoftVfxType >= 0 && ActiveSoftVfxType < 5 && SoftVfxFrames[ActiveSoftVfxType].Num() > 0)
	{
		ActiveSoftVfxElapsed += DeltaTime;
		constexpr float FrameDuration = 1.0f / 14.0f; // 14 FPS per manifest.json
		const int32 FrameIdx = FMath::FloorToInt(ActiveSoftVfxElapsed / FrameDuration);
		if (FrameIdx >= SoftVfxFrames[ActiveSoftVfxType].Num())
		{
			ActiveSoftVfxType = -1;
			if (SoftVfxBox.IsValid()) SoftVfxBox->SetVisibility(EVisibility::Collapsed);
		}
		else if (SoftVfxImage.IsValid())
		{
			SoftVfxImage->SetImage(SoftVfxFrames[ActiveSoftVfxType][FrameIdx].Get());
			const float Remaining = (SoftVfxFrames[ActiveSoftVfxType].Num() - FrameIdx) / static_cast<float>(SoftVfxFrames[ActiveSoftVfxType].Num());
			if (SoftVfxBox.IsValid()) SoftVfxBox->SetRenderOpacity(FMath::Clamp(Remaining * 1.4f, 0.25f, 1.0f));
		}
	}
}

void ARanPlayerController::TargetNearestMob()
{
	APawn* P = GetPawn();
	if (!P) return;
	const FVector MyLoc = P->GetActorLocation();
	float BestDistSq = FLT_MAX;
	const FSyncedEntity* BestMob = nullptr;
	for (const auto& Pair : SpawnedCrows)
	{
		const FSyncedEntity& E = Pair.Value;
		if (E.CrowType != 2 || E.NowHP <= 0 || !E.Actor.IsValid()) continue;
		const float DistSq = FVector::DistSquared(MyLoc, E.Actor->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestMob = &E;
		}
	}
	if (BestMob)
	{
		SelectTarget(BestMob->CrowType, BestMob->EntityID, BestMob->DisplayName, BestMob->Actor.Get(), BestMob->NowHP, BestMob->MaxHP);
		AppendChatLine(FString::Printf(TEXT("[Target] ล็อกเป้าหมาย: %s (HP %d/%d)"), *BestMob->DisplayName, BestMob->NowHP, BestMob->MaxHP), 6);
	}
}

void ARanPlayerController::ToggleSettingsWindow()
{
	bSettingsOpen = !bSettingsOpen;
	PlayRanSfx(bSettingsOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	bWaitingKeyCapture = false;
	if (bSettingsOpen)
	{
		if (ActiveSettingsTab == 4 && !IsDevToolsEnabled())
		{
			ActiveSettingsTab = 0;
		}
		RefreshSettingsUI();
		RefreshAudioSettingsUI();
		RefreshKeyBindingsUI();
	}
	RefreshUIState();
}

void ARanPlayerController::OpenSettingsToTab(int32 TabIdx)
{
	const int32 MaxTab = IsDevToolsEnabled() ? 4 : 3;
	ActiveSettingsTab = FMath::Clamp(TabIdx, 0, MaxTab);
	bSettingsOpen = true;
	bWaitingKeyCapture = false;
	RefreshSettingsUI();
	RefreshAudioSettingsUI();
	RefreshKeyBindingsUI();
	RefreshUIState();
}

FReply ARanPlayerController::OnSettingsTabClicked(int32 TabIdx)
{
	const int32 MaxTab = IsDevToolsEnabled() ? 4 : 3;
	ActiveSettingsTab = FMath::Clamp(TabIdx, 0, MaxTab);
	bWaitingKeyCapture = false;
	RefreshSettingsUI();
	if (ActiveSettingsTab == 1) RefreshAudioSettingsUI();
	if (ActiveSettingsTab == 3) RefreshKeyBindingsUI();
	return FReply::Handled();
}

bool ARanPlayerController::IsDevToolsEnabled() const
{
	return FParse::Param(FCommandLine::Get(), TEXT("RanDevTools"));
}

bool ARanPlayerController::IsStyle3AuditEnabled() const
{
	return FParse::Param(FCommandLine::Get(), TEXT("RanTestStyle3Audit"));
}

bool ARanPlayerController::IsTextInputFocused() const
{
	if (!FSlateApplication::IsInitialized()) return false;
	TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
	if (!Focused.IsValid()) return false;
	const FString TypeStr = Focused->GetTypeAsString();
	return TypeStr.Contains(TEXT("SEditableTextBox"))
		|| TypeStr.Contains(TEXT("SEditableText"))
		|| TypeStr.Contains(TEXT("SMultiLineEditableTextBox"));
}

bool ARanPlayerController::IsCursorOverInteractiveUI() const
{
	if (!FSlateApplication::IsInitialized()) return false;
	if (FSlateApplication::Get().IsDragDropping()) return true;
	const FVector2D CursorPos = FSlateApplication::Get().GetCursorPos();
	FWidgetPath Path = FSlateApplication::Get().LocateWindowUnderMouse(
		CursorPos, FSlateApplication::Get().GetInteractiveTopLevelWindows(), false);
	for (int32 i = Path.Widgets.Num() - 1; i >= 0; --i)
	{
		const TSharedRef<SWidget>& W = Path.Widgets[i].Widget;
		const EVisibility Vis = W->GetVisibility();
		if (Vis == EVisibility::HitTestInvisible || Vis == EVisibility::SelfHitTestInvisible)
		{
			continue;
		}
		if (W->GetTypeAsString().Contains(TEXT("SViewport")))
		{
			continue;
		}
		if (RootOverlay.IsValid() && W == RootOverlay.ToSharedRef())
		{
			continue;
		}
		return true;
	}
	if (PhaseGWindows.IsValid() && PhaseGWindows->IsCursorOverWindow()) return true;
	return false;
}

bool ARanPlayerController::IsPvPAllowedWith(int32 TargetGaeaID) const
{
	if (TargetGaeaID <= 0 || TargetGaeaID == CurrentGaeaID) return false;
	if (ActiveConfrontState == 2 && ActiveConfrontPartnerID == TargetGaeaID) return true;
	if (bForcePKHeld) return true;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (Net->GetTyrannyState().State == 2)
		{
			return true;
		}
	}
	return false;
}

void ARanPlayerController::RefreshAudioSettingsUI()
{
	if (BgmVolumeSlider.IsValid()) BgmVolumeSlider->SetValue(FRanVfxAudioManager::GetBGMVolume());
	if (SfxVolumeSlider.IsValid()) SfxVolumeSlider->SetValue(FRanVfxAudioManager::GetSFXVolume());
	if (BgmVolumeLabel.IsValid())
	{
		BgmVolumeLabel->SetText(FText::FromString(FString::Printf(
			TEXT("ระดับเสียงเพลงประกอบ (BGM): %d%%"), FMath::RoundToInt(FRanVfxAudioManager::GetBGMVolume() * 100.0f))));
	}
	if (SfxVolumeLabel.IsValid())
	{
		SfxVolumeLabel->SetText(FText::FromString(FString::Printf(
			TEXT("ระดับเสียงเอฟเฟค (SFX): %d%%"), FMath::RoundToInt(FRanVfxAudioManager::GetSFXVolume() * 100.0f))));
	}
}

void ARanPlayerController::RefreshKeyBindingsUI()
{
	if (!KeyBindingsListBox.IsValid()) return;
	KeyBindingsListBox->ClearChildren();
	const FSlateFontInfo TinyFont = GetThaiFont(8);
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const TArray<FRanKeyBindingEntry> Entries = FRanKeySettings::GetAllBindings();
	for (const FRanKeyBindingEntry& Entry : Entries)
	{
		const bool bCapturingThis = (bWaitingKeyCapture && PendingCaptureAction == Entry.Action);
		const FString KeyLabel = bCapturingThis ? TEXT("กดปุ่ม...") : FRanKeySettings::GetKeyShortLabel(Entry.Action);
		KeyBindingsListBox->AddSlot().AutoHeight().Padding(0.0f, 1.5f)
		[
			SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(24, 30, 42, 220)).Padding(FMargin(6.0f, 2.5f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(TinyFont).Text(FText::FromString(FRanKeySettings::GetDisplayName(Entry.Action)))
					.ColorAndOpacity(FSlateColor(RanSRGB(230, 238, 248, 255)))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(105.0f).HeightOverride(20.0f)
					[
						SNew(SButton)
						.ButtonStyle(&RanButtonStyle)
						.ContentPadding(FMargin(4.0f, 1.0f))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						.OnClicked(FOnClicked::CreateLambda([this, Action = Entry.Action]() {
							bWaitingKeyCapture = true;
							PendingCaptureAction = Action;
							if (KeyBindingConflictText.IsValid())
							{
								KeyBindingConflictText->SetText(FText::FromString(FString::Printf(
									TEXT("กำลังรอรับปุ่มสำหรับ '%s'... (กด Esc เพื่อยกเลิก)"),
									*FRanKeySettings::GetDisplayName(Action))));
							}
							RefreshKeyBindingsUI();
							return FReply::Handled();
						}))
						[
							SNew(STextBlock).Font(TinyFont).Text(FText::FromString(KeyLabel))
							.ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
				]
			]
		];
	}
}

void ARanPlayerController::ToggleHelpWindow()
{
	if (PhaseGWindows.IsValid())
	{
		const bool bNext = !bHelpWindowOpen;
		PhaseGWindows->OpenWindowByKey(this, TEXT("help"), bNext);
		RefreshUIState();
		return;
	}
	bHelpWindowOpen = !bHelpWindowOpen;
	PlayRanSfx(bHelpWindowOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	if (bHelpWindowOpen) RefreshHelpWindowUI();
	RefreshUIState();
}

void ARanPlayerController::RefreshHelpWindowUI()
{
	if (!HelpWindowListBox.IsValid()) return;
	HelpWindowListBox->ClearChildren();
	const FSlateFontInfo TinyFont = GetThaiFont(8);
	const FSlateFontInfo HeadFont = GetThaiFont(9);

	auto AddHeader = [&](const FString& Title)
	{
		HelpWindowListBox->AddSlot().AutoHeight().Padding(0, 6, 0, 2)
		[
			SNew(STextBlock).Font(HeadFont).Text(FText::FromString(Title)).ColorAndOpacity(FSlateColor(RanSRGB(255, 224, 130, 255)))
		];
	};
	auto AddLine = [&](const FString& Line)
	{
		HelpWindowListBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(STextBlock).Font(TinyFont).Text(FText::FromString(Line)).ColorAndOpacity(FSlateColor(RanSRGB(226, 234, 245, 255))).AutoWrapText(true)
		];
	};

	AddHeader(TEXT("การควบคุมด้วยเมาส์ (RAN PC Mouse Controls)"));
	AddLine(TEXT("• คลิกซ้าย / กดค้าง: เดิน / คุย NPC / โจมตี / เก็บไอเท็ม"));
	AddLine(TEXT("• Alt + คลิกซ้าย: เก็บไอเท็มหรือเงินเท่านั้น"));
	AddLine(TEXT("• Ctrl + คลิกซ้าย: โจมตีเป้าหมายต่อเนื่อง"));
	AddLine(TEXT("• Shift + คลิกซ้าย / คลิกขวาที่ผู้เล่น: เปิดเมนู P2P"));
	AddLine(TEXT("• คลิกขวาค้าง + ลาก: หมุนมุมกล้อง  |  คลิกขวา: ใช้สกิลที่เลือก"));
	AddLine(TEXT("• ลากปุ่มกลาง / ลูกกลิ้งเมาส์: หมุนกล้องและซูมเข้า-ออก"));

	AddHeader(TEXT("คีย์ลัดระบบและหน้าต่าง (ปรับได้ในตั้งค่า [O] -> คีย์ลัด)"));
	const TArray<FRanKeyBindingEntry> Entries = FRanKeySettings::GetAllBindings();
	for (const FRanKeyBindingEntry& E : Entries)
	{
		AddLine(FString::Printf(TEXT("• [%s]  %s"), *FRanKeySettings::GetKeyShortLabel(E.Action), *FRanKeySettings::GetDisplayName(E.Action)));
	}
	AddLine(TEXT("• [F1-F4] สลับหน้าแถบสกิล  |  [Enter] พิมพ์แชท  |  [Alt+1..9] ส่งมาโคร"));
}

void ARanPlayerController::ToggleChatMacroWindow()
{
	bChatMacroWindowOpen = !bChatMacroWindowOpen;
	PlayRanSfx(bChatMacroWindowOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	if (bChatMacroWindowOpen) RefreshChatMacroUI();
	RefreshUIState();
}

void ARanPlayerController::RefreshChatMacroUI()
{
	for (int32 m = 0; m < 9; ++m)
	{
		if (ChatMacroInputs[m].IsValid())
		{
			ChatMacroInputs[m]->SetText(FText::FromString(FRanChatMacroSettings::GetMacro(m)));
		}
	}
}

void ARanPlayerController::SendChatMacro(int32 MacroIndex)
{
	const FString Text = FRanChatMacroSettings::GetMacro(MacroIndex).TrimStartAndEnd();
	if (Text.IsEmpty()) return;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		const FString Sender = LocalCharProfile.CharName.IsEmpty() ? PendingUserId : LocalCharProfile.CharName;
		Net->SendNormalChat(Sender, Text);
	}
	AppendChatLine(FString::Printf(TEXT("[Me] %s"), *Text), 0);
}

void ARanPlayerController::ToggleVehicleWindow()
{
	bVehicleWindowOpen = !bVehicleWindowOpen;
	PlayRanSfx(bVehicleWindowOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	if (bVehicleWindowOpen) RefreshVehicleWindowUI();
	RefreshUIState();
}

void ARanPlayerController::RefreshVehicleWindowUI()
{
	if (!VehicleInfoText.IsValid()) return;
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn());
	const bool bMounted = RanChar && RanChar->IsVehicleMounted();

	FString VehicleName = TEXT("ยังไม่ได้สวมใส่พาหนะ (ใช้ค่าเริ่มต้น)");
	FRanPutOnItemInfo PutOn;
	if (Net && Net->GetEquippedPutOnItem(13, PutOn) && PutOn.IsValid())
	{
		VehicleName = Net->GetItemName(PutOn.MainID, PutOn.SubID);
	}
	VehicleInfoText->SetText(FText::FromString(FString::Printf(
		TEXT("พาหนะที่สวมใส่: %s\nสถานะ: %s\n\nกด [V] เพื่อขึ้น/ลงพาหนะ\nกด [Z] ค้างขณะขี่เพื่อเร่งความเร็ว (Booster)"),
		*VehicleName,
		bMounted ? TEXT("กำลังขับขี่") : TEXT("ไม่ได้ใช้งาน"))));
}

void ARanPlayerController::ToggleSkillTrayMini()
{
	bSkillTrayMini = !bSkillTrayMini;
	RefreshUIState();
}

void ARanPlayerController::SelectActiveSkillSlot(int32 SlotIndex)
{
	if (!SkillHotbar.IsValidIndex(SlotIndex)) return;
	SelectedSkillSlot = SlotIndex;
	if (bQuickbarSyncedFromServer)
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			ActiveSkillQuickSlot = ActiveSkillTrayPage * 10 + SelectedSkillSlot;
			Net->SendSkillQuickActive(ActiveSkillQuickSlot);
		}
	}
	RefreshHotbarUI();

	const FHotbarSkillSlot& S = SkillHotbar[SelectedSkillSlot];
	if (S.MainID >= 0 && S.SubID >= 0)
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			FRanSkillMeta Meta;
			if (Net->GetSkillMeta(S.MainID, S.SubID, Meta))
			{
				// Self-buff/heal/friendly skills cast immediately; Quick-Cast casts offensive skills immediately too
				if (bSkillQuickCast || Meta.TargetType == 0 || Meta.ImpactSide == 0)
				{
					TriggerSkillSlot(SelectedSkillSlot);
				}
			}
		}
	}
}

void ARanPlayerController::ExecuteActiveSkillAtCursor()
{
	if (!SkillHotbar.IsValidIndex(SelectedSkillSlot) || SkillHotbar[SelectedSkillSlot].MainID < 0)
	{
		return;
	}
	const FHotbarSkillSlot& ActiveSlot = SkillHotbar[SelectedSkillSlot];
	bool bFriendlySkill = false;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		FRanSkillMeta Meta;
		if (Net->GetSkillMeta(ActiveSlot.MainID, ActiveSlot.SubID, Meta))
		{
			bFriendlySkill = (Meta.TargetType == 0 || Meta.ImpactSide == 0);
		}
	}

	FHitResult Hit;
	if (GetHitResultUnderCursor(ECC_Visibility, false, Hit) && Hit.bBlockingHit)
	{
		AActor* HitActor = Hit.GetActor();
		if (HitActor && HitActor->Tags.Num() > 0)
		{
			const FString TagStr = HitActor->Tags[0].ToString();
			if (TagStr.StartsWith(TEXT("CROW_")))
			{
				const int32 Id = FCString::Atoi(*TagStr.Mid(5));
				if (const FSyncedEntity* E = SpawnedCrows.Find(Id))
				{
					SelectTarget(E->CrowType, Id, E->DisplayName, HitActor, E->NowHP, E->MaxHP);
					if (E->CrowType == 1 && !bFriendlySkill)
					{
						return;
					}
				}
			}
			else if (TagStr.StartsWith(TEXT("PC_")))
			{
				const int32 Id = FCString::Atoi(*TagStr.Mid(3));
				if (const FSyncedEntity* E = SpawnedPlayers.Find(Id))
				{
					SelectTarget(0, Id, E->DisplayName, HitActor, E->NowHP, E->MaxHP);
					if (!bFriendlySkill && !IsPvPAllowedWith(Id))
					{
						return;
					}
				}
			}
		}
		else if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
		{
			const FVector Dir = Hit.ImpactPoint - RanChar->GetActorLocation();
			if (Dir.Size2D() > 5.0f)
			{
				RanChar->SetActorRotation(FRotator(0.0f, Dir.Rotation().Yaw, 0.0f));
			}
		}
	}
	if (!bFriendlySkill && SelectedTargetID > 0)
	{
		if (SelectedTargetCrowType == 1 || (SelectedTargetCrowType == 0 && !IsPvPAllowedWith(SelectedTargetID)))
		{
			return;
		}
	}
	TriggerSkillSlot(SelectedSkillSlot);
}

void ARanPlayerController::OpenP2PContextMenu(int32 TargetGaeaID, const FString& TargetName, const FVector2D& ScreenPos)
{
	P2PTargetGaeaID = TargetGaeaID;
	P2PTargetName = TargetName;
	bP2PContextMenuOpen = true;
	if (P2PContextHeaderText.IsValid())
	{
		P2PContextHeaderText->SetText(FText::FromString(TargetName.IsEmpty() ? TEXT("ผู้เล่น") : TargetName));
	}
	if (P2PContextMenuBox.IsValid())
	{
		const float DpiScale = (GEngine && GEngine->GameViewport) ? FMath::Max(GEngine->GameViewport->GetDPIScale(), 0.01f) : 1.0f;
		FVector2D ViewportPx(1280.0f, 720.0f);
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->GetViewportSize(ViewportPx);
		}
		const FVector2D ViewportLayout = ViewportPx / DpiScale;
		const FVector2D LayoutPos = ScreenPos / DpiScale;
		const float ClampedX = FMath::Clamp(LayoutPos.X, 6.0f, FMath::Max(6.0f, ViewportLayout.X - 186.0f));
		const float ClampedY = FMath::Clamp(LayoutPos.Y, 6.0f, FMath::Max(6.0f, ViewportLayout.Y - 250.0f));
		P2PContextMenuBox->SetRenderTransform(FSlateRenderTransform(FVector2D(ClampedX, ClampedY)));
	}
	RefreshUIState();
}

void ARanPlayerController::CloseP2PContextMenu()
{
	bP2PContextMenuOpen = false;
	P2PTargetGaeaID = -1;
	P2PTargetName.Empty();
	RefreshUIState();
}

void ARanPlayerController::HandleInspectCharInfoReceived(int32 FeedbackCode, const FRanInspectCharInfo& CharInfo)
{
	UE_LOG(LogTemp, Log, TEXT("[Inspect] Received CharInfo Code=%d Name=%s Private=%d"), FeedbackCode, *CharInfo.CharName, CharInfo.bPrivate ? 1 : 0);
	if (FeedbackCode == 3)
	{
		if (ParityWindows.IsValid())
		{
			ParityWindows->ShowInspectWindow(this, CharInfo);
		}
	}
	else if (FeedbackCode == 2)
	{
		ShowSoftBanner(3, TEXT("กรุณารอสักครู่"), TEXT("สามารถตรวจสอบข้อมูลผู้เล่นอีกครั้งได้ใน 5 วินาที"), 2.6f);
		AppendChatLine(TEXT("[Inspect] กรุณารอ 5 วินาทีก่อนตรวจสอบผู้เล่นอีกครั้ง"), 6);
	}
	else
	{
		ShowSoftBanner(3, TEXT("ไม่สามารถดูข้อมูลตัวละครได้"), TEXT("ผู้เล่นอยู่ไกลเกินไปหรือไม่พบเป้าหมาย"), 2.6f);
	}
}

void ARanPlayerController::HandleFriendAddLure(const FString& RequesterName)
{
	UE_LOG(LogTemp, Log, TEXT("[Friend] AddLure from '%s'"), *RequesterName);
	PendingFriendAddRequesterName = RequesterName;
	if (ParityWindows.IsValid())
	{
		ParityWindows->ShowFriendInviteModal(this, RequesterName);
	}
}

void ARanPlayerController::HandleFriendAddResult(int32 FeedbackCode, const FString& TargetName)
{
	UE_LOG(LogTemp, Log, TEXT("[Friend] AddResult Code=%d Target='%s'"), FeedbackCode, *TargetName);
	PendingFriendAddRequesterName.Reset();
	if (FeedbackCode == 1)
	{
		AppendChatLine(FString::Printf(TEXT("[Friend] เพิ่ม '%s' เป็นเพื่อนเรียบร้อยแล้ว"), *TargetName), 6);
		ShowSoftBanner(0, TEXT("เพิ่มเพื่อนสำเร็จ"), TargetName, 2.5f);
	}
	else
	{
		AppendChatLine(FString::Printf(TEXT("[Friend] ไม่สามารถเพิ่ม '%s' เป็นเพื่อนได้"), *TargetName), 6);
		ShowSoftBanner(3, TEXT("เพิ่มเพื่อนไม่สำเร็จ"), TargetName, 2.5f);
	}
}

void ARanPlayerController::RefreshSettingsUI()
{
	for (int32 st = 0; st < 5; ++st)
	{
		const bool bAct = (st == ActiveSettingsTab);
		if (SettingsTabBorders[st].IsValid())
		{
			SettingsTabBorders[st]->SetBorderBackgroundColor(bAct ? RanSRGB(212, 215, 220, 245) : RanSRGB(36, 40, 48, 235));
		}
		if (SettingsTabTexts[st].IsValid())
		{
			SettingsTabTexts[st]->SetColorAndOpacity(FSlateColor(bAct ? RanSRGB(14, 14, 18, 255) : RanSRGB(220, 224, 230, 255)));
		}
		if (SettingsTabPages[st].IsValid())
		{
			const bool bShowPage = bAct && (st < 4 || IsDevToolsEnabled());
			SettingsTabPages[st]->SetVisibility(bShowPage ? EVisibility::Visible : EVisibility::Collapsed);
		}
	}
	if (AutoPotCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bAutoPotionEnabled ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) AutoPotCheckboxImg->SetImage(B.Get());
	}
	for (int32 M = 0; M < 3; ++M)
	{
		if (LightingMoodBorders[M].IsValid())
		{
			LightingMoodBorders[M]->SetBorderBackgroundColor(
				(LightingMood == M) ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160));
		}
	}
	if (WeatherRainCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bWeatherRainEnabled ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) WeatherRainCheckboxImg->SetImage(B.Get());
	}
	if (CloudShadowsCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bCloudShadowsEnabled ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) CloudShadowsCheckboxImg->SetImage(B.Get());
	}
	if (NightModeCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bNightMode ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) NightModeCheckboxImg->SetImage(B.Get());
	}
	if (AutoAtkCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bAutoAttackActive ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) AutoAtkCheckboxImg->SetImage(B.Get());
	}
	if (AudioMuteCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bAudioMuted ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) AudioMuteCheckboxImg->SetImage(B.Get());
	}
	if (GrassFoliageCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bGrassFoliageEnabled ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) GrassFoliageCheckboxImg->SetImage(B.Get());
	}
	if (WetRoadPbrCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bWetRoadPbrEnabled ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) WetRoadPbrCheckboxImg->SetImage(B.Get());
	}
	if (MagicCircleVfxCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bMagicCircleVfxEnabled ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) MagicCircleVfxCheckboxImg->SetImage(B.Get());
	}
	if (VolumetricSunCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bVolumetricSunEnabled ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) VolumetricSunCheckboxImg->SetImage(B.Get());
	}
	if (CharRimAndDofCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bCharRimAndDofEnabled ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) CharRimAndDofCheckboxImg->SetImage(B.Get());
	}
	if (CombatShakeCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bCombatShakeEnabled ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) CombatShakeCheckboxImg->SetImage(B.Get());
	}
	if (SkillQuickCastCheckboxImg.IsValid())
	{
		TSharedPtr<FSlateBrush> B = bSkillQuickCast ? SoftCheckboxCheckedBrush : SoftCheckboxUncheckedBrush;
		if (B.IsValid()) SkillQuickCastCheckboxImg->SetImage(B.Get());
	}
	for (int32 T = 0; T < 2; ++T)
	{
		if (UiThemeBorders[T].IsValid())
		{
			UiThemeBorders[T]->SetBorderBackgroundColor(
				(UiThemeMode == T) ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160));
		}
	}
	for (int32 Q = 0; Q < 4; ++Q)
	{
		if (QualityPresetBorders[Q].IsValid())
		{
			QualityPresetBorders[Q]->SetBorderBackgroundColor(
				(ActiveGraphicsQuality == Q) ? RanSRGB(214, 168, 56, 220) : RanSRGB(24, 30, 42, 160));
		}
	}
	if (GraphicsStatusTextBlock.IsValid())
	{
		if (UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings())
		{
			static const TCHAR* QNames[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
			const int32 RawOverall = GUS->GetOverallScalabilityLevel();
			const int32 QL = (RawOverall < 0)
				? FMath::Clamp(ActiveGraphicsQuality, 0, 3)
				: FMath::Clamp(RawOverall, 0, 3);
			const FRanGraphicsStats GStats = FRanGraphicsOptimizer::GetCurrentStats(GetWorld());
			const FIntPoint Res = GUS->GetScreenResolution();
			const TCHAR* ModeStr = (GUS->GetFullscreenMode() == EWindowMode::Fullscreen) ? TEXT("Fullscreen") : TEXT("Windowed");
			const TCHAR* VSyncStr = GUS->IsVSyncEnabled() ? TEXT("On") : TEXT("Off");
			const float FpsLim = GUS->GetFrameRateLimit();
			const FString FpsStr = (FpsLim <= 0.1f) ? TEXT("Max") : FString::Printf(TEXT("%d"), FMath::RoundToInt(FpsLim));
			GraphicsStatusTextBlock->SetText(FText::FromString(FString::Printf(
				TEXT("Quality: %s (%dMB) | %dx%d | %s | VSync: %s | FPS: %s"),
				QNames[QL], GStats.StreamingPoolMB, Res.X, Res.Y, ModeStr, VSyncStr, *FpsStr)));
		}
	}
}

void ARanPlayerController::PlayRanSfx(const FString& SfxName, float Volume)
{
	FRanVfxAudioManager::PlayRanSfx(this, SfxName, Volume);
}

void ARanPlayerController::PlayRanSfxAtLocation(const FString& SfxName, const FVector& WorldLoc, float Volume)
{
	FRanVfxAudioManager::PlayRanSfxAtLocation(this, SfxName, WorldLoc, Volume);
}

void ARanPlayerController::PlayFootstepSfx(const FVector& WorldLoc)
{
	FRanVfxAudioManager::PlayFootstepSfx(this, WorldLoc, FootstepCycleIdx++);
}

void ARanPlayerController::PlayMapBgm(int32 MapMainID, int32 MapSubID)
{
	FRanVfxAudioManager::PlayMapBgm(this, MapMainID, MapSubID);
}

void ARanPlayerController::PersistLauncherSettings() const
{
	if (GConfig && !GGameUserSettingsIni.IsEmpty())
	{
		const TCHAR* IniSec = TEXT("/Script/RanNetBridge.RanLauncherSettings");
		const bool bSyncedNight = (LightingMood == 2);
		GConfig->SetBool(IniSec, TEXT("bNightMode"), bSyncedNight, GGameUserSettingsIni);
		GConfig->SetBool(IniSec, TEXT("bMuteAudio"), bAudioMuted, GGameUserSettingsIni);
		GConfig->SetBool(IniSec, TEXT("bGrassFoliageEnabled"), bGrassFoliageEnabled, GGameUserSettingsIni);
		GConfig->SetBool(IniSec, TEXT("bWetRoadPbrEnabled"), bWetRoadPbrEnabled, GGameUserSettingsIni);
		GConfig->SetBool(IniSec, TEXT("bMagicCircleVfxEnabled"), bMagicCircleVfxEnabled, GGameUserSettingsIni);
		GConfig->SetBool(IniSec, TEXT("bVolumetricSunEnabled"), bVolumetricSunEnabled, GGameUserSettingsIni);
		GConfig->SetInt(IniSec, TEXT("LightingMood"), FMath::Clamp(LightingMood, 0, 2), GGameUserSettingsIni);
		GConfig->SetBool(IniSec, TEXT("bWeatherRainEnabled"), bWeatherRainEnabled, GGameUserSettingsIni);
		GConfig->SetBool(IniSec, TEXT("bCharRimAndDofEnabled"), bCharRimAndDofEnabled, GGameUserSettingsIni);
		GConfig->SetBool(IniSec, TEXT("bCombatShakeEnabled"), bCombatShakeEnabled, GGameUserSettingsIni);
		GConfig->SetInt(IniSec, TEXT("UiThemeMode"), FMath::Clamp(UiThemeMode, 0, 1), GGameUserSettingsIni);
		GConfig->SetBool(IniSec, TEXT("bCloudShadowsEnabled"), bCloudShadowsEnabled, GGameUserSettingsIni);
		GConfig->SetBool(IniSec, TEXT("bSkillQuickCast"), bSkillQuickCast, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

FReply ARanPlayerController::OnToggleSkillQuickCastClicked()
{
	bSkillQuickCast = !bSkillQuickCast;
	PersistLauncherSettings();
	RefreshSettingsUI();
	AppendChatLine(bSkillQuickCast
		? TEXT("[Settings] เปิดใช้ Quick-Cast (กด 1-9/0 ร่ายสกิลทันที)")
		: TEXT("[Settings] ปิด Quick-Cast (เลือกสกิล 1-9/0 แล้วคลิกขวาตาม PC Classic)"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleAudioMuteClicked()
{
	const bool bNextMuted = !FRanVfxAudioManager::IsAudioMuted();
	FRanVfxAudioManager::SetAudioMuted(this, bNextMuted);
	bAudioMuted = FRanVfxAudioManager::IsAudioMuted();
	PersistLauncherSettings();
	RefreshSettingsUI();
	AppendChatLine(bAudioMuted ? TEXT("[Audio] ปิดเสียงเพลงและเอฟเฟคแล้ว") : TEXT("[Audio] เปิดเสียงเพลงและเอฟเฟคแล้ว"), 6);
	return FReply::Handled();
}

void ARanPlayerController::ToggleShopWindow()
{
	if (bShopOpen)
	{
		if (ParityWindows.IsValid())
		{
			ParityWindows->CloseAllNpcShopWindows(this);
		}
		else
		{
			bShopOpen = false;
			RefreshUIState();
		}
		return;
	}

	int32 NpcMain = -1, NpcSub = -1, NpcGlob = 0;
	FString NpcName;
	if (SelectedTargetCrowType == 1 && SelectedTargetID > 0)
	{
		if (const FSyncedEntity* NpcEnt = SpawnedCrows.Find(SelectedTargetID))
		{
			NpcMain = NpcEnt->NativeMainID;
			NpcSub = NpcEnt->NativeSubID;
			NpcGlob = SelectedTargetID;
			NpcName = NpcEnt->DisplayName;
		}
	}
	URanNetBridgeSubsystem* ShopNet = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (ShopNet && !ShopNet->HasCrowSaleOrShop(NpcMain, NpcSub))
	{
		if (NpcGlob > 0)
		{
			OpenNpcDialog(NpcName, NpcGlob);
		}
		else
		{
			ShowSoftBanner(3, TEXT("NPC นี้ไม่มีร้านค้า"), TEXT("กรุณาเลือก NPC ร้านค้าก่อนเปิดหน้าต่างซื้อขาย"), 2.2f);
		}
		return;
	}
	if (ParityWindows.IsValid())
	{
		ParityWindows->OpenMarketForNpc(this, NpcMain, NpcSub, NpcGlob);
	}
	else
	{
		bShopOpen = true;
		RefreshUIState();
	}
}

FReply ARanPlayerController::OnToggleSettingsClicked()
{
	ToggleSettingsWindow();
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleAutoPotionClicked()
{
	bAutoPotionEnabled = !bAutoPotionEnabled;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		const FRanAutoPotionState& St = Net->GetAutoPotionState();
		const float HPThresh = (St.HPThreshold > 0.0f) ? St.HPThreshold : 55.0f;
		const float MPThresh = (St.MPThreshold > 0.0f) ? St.MPThreshold : 40.0f;
		const float SPThresh = (St.SPThreshold > 0.0f) ? St.SPThreshold : 30.0f;
		Net->SendAutoPotionConfig(bAutoPotionEnabled, HPThresh, MPThresh, SPThresh);
	}
	RefreshSettingsUI();
	AppendChatLine(bAutoPotionEnabled
		? TEXT("[System] เปิดใช้งาน Auto-Potion (ดื่มยาอัตโนมัติเมื่อ HP < 55%) แล้ว")
		: TEXT("[System] ปิดใช้งาน Auto-Potion แล้ว"), 6);
	ShowSoftBanner(bAutoPotionEnabled ? 0 : 3,
		bAutoPotionEnabled ? TEXT("เปิดใช้งาน Auto-Potion") : TEXT("ปิดใช้งาน Auto-Potion"),
		TEXT("ดื่มยาฟื้นฟูอัตโนมัติเมื่อเลือดต่ำกว่า 55%"), 2.4f);
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleNightModeClicked()
{
	return OnCycleLightingMoodClicked();
}

FReply ARanPlayerController::OnCycleLightingMoodClicked()
{
	return OnSelectLightingMoodClicked((LightingMood + 1) % 3);
}

FReply ARanPlayerController::OnSelectLightingMoodClicked(int32 Mood)
{
	const int32 NextMood = FMath::Clamp(Mood, 0, 2);
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	ApplyLightingMood(NextMood);
	PersistLauncherSettings();
	RefreshSettingsUI();

	static const TCHAR* MoodLabels[3] = {
		TEXT("[Environment] เปลี่ยนบรรยากาศแสงเป็น กลางวัน (Day)"),
		TEXT("[Environment] เปลี่ยนบรรยากาศแสงเป็น ยามเย็น (Golden Hour)"),
		TEXT("[Environment] เปลี่ยนบรรยากาศแสงเป็น กลางคืน (Moonlit Night)")
	};
	AppendChatLine(MoodLabels[NextMood], 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleWeatherRainClicked()
{
	bWeatherRainEnabled = !bWeatherRainEnabled;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	ApplyCurrentStyle3Visuals(false);
	PersistLauncherSettings();
	RefreshSettingsUI();
	AppendChatLine(bWeatherRainEnabled
		? TEXT("[Style3] เปิดโหมดฝนตก & ถนนเปียกสะท้อนแสง (Weather Rain) แล้ว")
		: TEXT("[Style3] ปิดโหมดฝนตกแล้ว"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleCloudShadowsClicked()
{
	bCloudShadowsEnabled = !bCloudShadowsEnabled;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);
	ApplyCurrentStyle3Visuals(false);
	PersistLauncherSettings();
	RefreshSettingsUI();
	AppendChatLine(bCloudShadowsEnabled
		? TEXT("[Style3] เปิดเมฆปริมาตร & เงาเมฆ (Volumetric Clouds) แล้ว")
		: TEXT("[Style3] ปิดเมฆปริมาตร & เงาเมฆแล้ว"), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleAutoAttackSettingClicked()
{
	bAutoAttackActive = !bAutoAttackActive;
	if (bAutoAttackActive && SelectedTargetID <= 0) TargetNearestMob();
	RefreshSettingsUI();
	return FReply::Handled();
}

void ARanPlayerController::BuildQuickTravelMapList()
{
	QuickTravelMaps.Reset();
	auto AddMap = [this](int32 MainID, int32 SubID, const TCHAR* Stem, const TCHAR* FallbackLabel)
	{
		FRanQuickTravelEntry E;
		E.MainID = MainID;
		E.SubID = SubID;
		E.WldStem = Stem;
		if (MainID >= 0)
		{
			const FString RegName = URanNetBridgeSubsystem::GetRanMapName(MainID, SubID);
			E.Label = (!RegName.IsEmpty() && !RegName.StartsWith(TEXT("RAN Map ("))) ? RegName : FString(FallbackLabel);
		}
		else
		{
			E.Label = FallbackLabel;
		}
		QuickTravelMaps.Add(E);
	};

	// 8 Dedicated High-Detail UE5 Maps
	AddMap(2,   0, TEXT("w_school_01"),               TEXT("สถาบัน Sacred Gate"));
	AddMap(5,   0, TEXT("w_school_02"),               TEXT("สถาบัน Mystic Peak"));
	AddMap(8,   0, TEXT("w_school_03"),               TEXT("สถาบัน Phoenix"));
	AddMap(22,  0, TEXT("mrm_tradezone_new"),         TEXT("ตลาดปลอดภาษี"));
	AddMap(3,   0, TEXT("w_city_01"),                 TEXT("นอกสถาบัน S.G."));
	AddMap(6,   0, TEXT("w_city_02"),                 TEXT("นอกสถาบัน M.P."));
	AddMap(9,   0, TEXT("w_city_03"),                 TEXT("นอกสถาบัน Phoenix"));
	AddMap(33,  0, TEXT("prison_undercave_bossroom"), TEXT("ห้องทดลอง (Prison Boss)"));

	// 39 RanWorld UE5 Streamed Maps (Phase M)
	AddMap(0,   0, TEXT("innerzone_01"),              TEXT("ศูนย์การศึกษา SG"));
	AddMap(1,   0, TEXT("monaf_sg"),                  TEXT("War of Emperium"));
	AddMap(4,   0, TEXT("innerzone_21"),              TEXT("ศูนย์การศึกษา MP"));
	AddMap(7,   0, TEXT("innerzone_31"),              TEXT("ศูนย์การศึกษา Pnx"));
	AddMap(10,  0, TEXT("w_school_04"),               TEXT("สถาบัน Tiger"));
	AddMap(16,  0, TEXT("1city_sportzone"),           TEXT("ศูนย์การค้า"));
	AddMap(18,  0, TEXT("blue_zone1"),                TEXT("ท่าเรือ"));
	AddMap(25,  0, TEXT("ran_event_sibuyae"),         TEXT("โตเกียว 3 (Shibuya)"));
	AddMap(27,  0, TEXT("ep2_prison"),                TEXT("คุกเอกชน"));
	AddMap(28,  0, TEXT("ep2_lost_1city"),            TEXT("เขตวินาศภัย"));
	AddMap(29,  0, TEXT("ep2_lost_2city"),            TEXT("เขตธรณีพิบัติ"));
	AddMap(30,  0, TEXT("4school_under3boss"),        TEXT("ชั้นใต้ดิน 3 TG"));
	AddMap(31,  0, TEXT("wedding_zone"),              TEXT("โบสถ์แต่งงาน"));
	AddMap(32,  0, TEXT("ep2_prison_undercave"),      TEXT("เขตทดสอบเรือนจำ"));
	AddMap(35,  0, TEXT("ep3_boss_2lev"),             TEXT("ชั้นที่ 30"));
	AddMap(37,  0, TEXT("ep3_boss_3lev"),             TEXT("ชั้นที่ 90"));
	AddMap(38,  0, TEXT("ep3_boss_bdgside_west"),     TEXT("กำแพงด้านซ้าย"));
	AddMap(40,  0, TEXT("ep3_boss_bd_bossempty"),     TEXT("ห้องประธาน"));
	AddMap(41,  0, TEXT("ep3_boss_bd_boss"),          TEXT("ห้องประธาน 2"));
	AddMap(42,  0, TEXT("ep3_un1_bossheart"),         TEXT("ชั้นใต้ดิน (Heart)"));
	AddMap(43,  0, TEXT("ep3_ege4part"),              TEXT("ด้านใต้มิติ"));
	AddMap(44,  0, TEXT("ege_anotherpart"),           TEXT("ใจกลางมิติ"));
	AddMap(46,  0, TEXT("ep3_boss_bd_robby"),         TEXT("สำนักงานชั้น 1"));
	AddMap(47,  0, TEXT("ev_zone_gymnasium"),         TEXT("Stadium"));
	AddMap(55,  0, TEXT("2013_msmap"),                TEXT("แมพพิเศษ"));
	AddMap(58,  0, TEXT("event_city"),                TEXT("งานประมูล"));
	AddMap(63,  0, TEXT("circle_zone"),               TEXT("pbg (Circle Zone)"));
	AddMap(64,  0, TEXT("map_ms_mas1"),               TEXT("ฟรอสต์พีค"));
	AddMap(65,  0, TEXT("base_zone"),                 TEXT("B1 (Base Zone)"));
	AddMap(66,  0, TEXT("srp_ground"),                TEXT("ศูนย์วิจัย"));
	AddMap(67,  0, TEXT("LGEJ_01"),                   TEXT("พระราชวัง ชั้น 1"));
	AddMap(75,  0, TEXT("gagokaba"),                  TEXT("กิจกรรม"));
	AddMap(91,  0, TEXT("evcube"),                    TEXT("แดนแห่งเทพ"));
	AddMap(161, 0, TEXT("ev_underpark"),              TEXT("ลานจอดรถใต้ดิน 1"));
	AddMap(189, 0, TEXT("fs_main01"),                 TEXT("CaptureTheFlag"));
	AddMap(190, 0, TEXT("rvb_w_school_03"),           TEXT("School Wars"));
	AddMap(211, 0, TEXT("clubwar_inzone"),            TEXT("ห้องคอมสถาบัน SG"));
	AddMap(222, 0, TEXT("monaf_tw"),                  TEXT("กิจกรรมโรงไฟฟ้า"));
	AddMap(-1,  0, TEXT("login"),                     TEXT("Login Lobby Scene"));
}

void ARanPlayerController::TeleportPlayerToSafeGroundOnCurrentMap(int32 MapMainID, const FString& WldStem)
{
	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn());
	if (!RanChar) return;

	const FBox ActiveBounds = FRanMapVisualsHelper::ComputeActiveMapBounds(this);
	RanChar->SetActiveMapBounds(ActiveBounds);

	auto FinalizePostTeleportVisuals = [&]()
	{
		FRanMapVisualsHelper::ClearNightLamps(this);
		// Rebuild Style #3 foliage AFTER player teleportation so FocusCenter uses destination coordinates
		RebuildActiveMapFoliage();
		ApplyLightingMood(LightingMood);
	};

	if (MapMainID == 2 && (WldStem.IsEmpty() || WldStem.Equals(TEXT("w_school_01"), ESearchCase::IgnoreCase)))
	{
		RanChar->TeleportToRanPos(FVector(-25.0f, -150.0f, 1130.0f));
		FinalizePostTeleportVisuals();
		return;
	}
	if (MapMainID == 22 || WldStem.Equals(TEXT("mrm_tradezone_new"), ESearchCase::IgnoreCase))
	{
		const bool bFlipMarketY = FRanMapVisualsHelper::ShouldFlipActiveMapY(this);
		RanChar->TeleportToRanPos(FVector(0.0f, 10.0f, bFlipMarketY ? -150.0f : 150.0f));
		FinalizePostTeleportVisuals();
		return;
	}
	if (MapMainID == 5 || MapMainID == 8 || MapMainID == 3 || MapMainID == 6 || MapMainID == 9 || MapMainID == 33)
	{
		RanChar->TeleportToRanPos(FVector(0.0f, 50.0f, 0.0f));
		FinalizePostTeleportVisuals();
		return;
	}

	// For any dynamically streamed RanWorld map, line-trace onto the active Opaque StaticMesh bounds for a safe landing!
	UWorld* World = GetWorld();
	FVector ProbeCenter = ActiveBounds.IsValid ? ActiveBounds.GetCenter() : FVector(0.0f, 0.0f, 0.0f);
	double ProbeTopZ = ActiveBounds.IsValid ? (ActiveBounds.Max.Z + 1000.0) : 50000.0;
	double ProbeBotZ = ActiveBounds.IsValid ? (ActiveBounds.Min.Z - 1000.0) : -50000.0;

	if (World)
	{
		double FoundFloorZ = 0.0;
		const FVector2D Offsets[] = {
			FVector2D(ProbeCenter.X, ProbeCenter.Y),
			FVector2D(0.0, 0.0),
			FVector2D(ProbeCenter.X + 500.0, ProbeCenter.Y),
			FVector2D(ProbeCenter.X - 500.0, ProbeCenter.Y),
			FVector2D(ProbeCenter.X, ProbeCenter.Y + 500.0),
			FVector2D(ProbeCenter.X, ProbeCenter.Y - 500.0),
			FVector2D(ProbeCenter.X + 1200.0, ProbeCenter.Y + 1200.0),
			FVector2D(ProbeCenter.X - 1200.0, ProbeCenter.Y - 1200.0)
		};
		for (const FVector2D& XY : Offsets)
		{
			if (FRanRemotePlayerManager::FindWalkableFloorZ(World, XY.X, XY.Y, ProbeTopZ, ProbeBotZ, ProbeCenter.Z, RanChar, FoundFloorZ))
			{
				RanChar->SetMapMeshGroundOffsetZ(0.0);
				RanChar->SetSafeGroundLocation(FVector(XY.X, XY.Y, FoundFloorZ + 70.0), true);
				FinalizePostTeleportVisuals();
				return;
			}
		}
	}
	RanChar->SetMapMeshGroundOffsetZ(0.0);
	RanChar->SetSafeGroundLocation(FVector(ProbeCenter.X, ProbeCenter.Y, ProbeCenter.Z + 150.0), false);
	FinalizePostTeleportVisuals();
}

FReply ARanPlayerController::OnSettingsWarpQuickTravelClicked(int32 EntryIndex)
{
	if (!QuickTravelMaps.IsValidIndex(EntryIndex)) return FReply::Handled();
	QuickTravelIndex = EntryIndex;
	const FRanQuickTravelEntry& E = QuickTravelMaps[EntryIndex];
	CurrentMapMain = (E.MainID >= 0) ? E.MainID : 2;
	CurrentMapSub = E.SubID;
	SwitchMapVisualGeometryByStem(E.WldStem, E.MainID, E.SubID);
	TeleportPlayerToSafeGroundOnCurrentMap(E.MainID, E.WldStem);

	if (QuickTravelCurrentText.IsValid())
	{
		QuickTravelCurrentText->SetText(FText::FromString(FString::Printf(TEXT("%d/%d %s"), EntryIndex + 1, QuickTravelMaps.Num(), *E.Label)));
	}
	bSettingsOpen = false;
	RefreshUIState();
	HandleStatusChanged(CurrentStatus);
	ShowSoftBanner(2, E.Label, FString::Printf(TEXT("สลับฉาก UE5 Lumen (%s) เรียบร้อยแล้ว"), *E.WldStem), 3.0f);
	PlaySoftVfx(0);
	PlayRanSfx(TEXT("SFX_Ran_Warp"), 0.72f);
	return FReply::Handled();
}

FReply ARanPlayerController::OnSettingsStepQuickTravelClicked(int32 Delta)
{
	if (QuickTravelMaps.Num() == 0) return FReply::Handled();
	const int32 NextIdx = (QuickTravelIndex + Delta + QuickTravelMaps.Num()) % QuickTravelMaps.Num();
	return OnSettingsWarpQuickTravelClicked(NextIdx);
}

FReply ARanPlayerController::OnSettingsWarpMapClicked(int32 MapMainID)
{
	for (int32 i = 0; i < QuickTravelMaps.Num(); ++i)
	{
		if (QuickTravelMaps[i].MainID == MapMainID && QuickTravelMaps[i].SubID == 0)
		{
			return OnSettingsWarpQuickTravelClicked(i);
		}
	}

	CurrentMapMain = MapMainID;
	CurrentMapSub = 0;
	SwitchMapVisualGeometry(CurrentMapMain, CurrentMapSub);
	FString Stem;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Stem = Net->GetMapWldStem(MapMainID, 0);
		}
	}
	TeleportPlayerToSafeGroundOnCurrentMap(MapMainID, Stem);
	bSettingsOpen = false;
	RefreshUIState();
	HandleStatusChanged(CurrentStatus);
	ShowSoftBanner(2, URanNetBridgeSubsystem::GetRanMapName(MapMainID, 0), TEXT("สลับฉาก UE5 Lumen เรียบร้อยแล้ว"), 3.0f);
	PlaySoftVfx(0);
	PlayRanSfx(TEXT("SFX_Ran_Warp"), 0.72f);
	return FReply::Handled();
}

FReply ARanPlayerController::OnSettingsTestVfxClicked()
{
	ShowSoftBanner(0, TEXT("Soft-Tone VFX & Banner Ready!"), TEXT("เอฟเฟค 9 เฟรม + แบนเนอร์แจ้งเตือนพร้อมใช้งาน 100%"), 3.2f);
	PlaySoftVfx(1);
	return FReply::Handled();
}

FReply ARanPlayerController::OnSettingsWeaponAuraClicked(int32 Grade)
{
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->SetWeaponUpgradeAura(Grade);
	}
	const TCHAR* AuraDesc = TEXT("ไม่มีออร่า (+0)");
	if (Grade >= 15) AuraDesc = TEXT("ออร่าอาวุธ +15 (Solar Inferno Glow)");
	else if (Grade >= 11) AuraDesc = TEXT("ออร่าอาวุธ +11 (Crimson-Violet Glow)");
	else if (Grade >= 9) AuraDesc = TEXT("ออร่าอาวุธ +9 (Gold Glow)");
	else if (Grade >= 7) AuraDesc = TEXT("ออร่าอาวุธ +7 (Cyan Glow)");
	ShowSoftBanner(Grade >= 7 ? 0 : 2, FString::Printf(TEXT("Weapon Upgrade +%d"), Grade), AuraDesc, 2.6f);
	if (Grade >= 7) PlaySoftVfx(3);
	AppendChatLine(FString::Printf(TEXT("[Weapon] แสดงตัวอย่าง %s"), AuraDesc), 6);
	return FReply::Handled();
}

FReply ARanPlayerController::OnSettingsGraphicsQualityClicked(int32 QualityLevel)
{
	ActiveGraphicsQuality = FMath::Clamp(QualityLevel, 0, 3);
	FRanGraphicsOptimizer::ApplyQualityPreset(GetWorld(), ActiveGraphicsQuality, true, true);
	ApplyCurrentStyle3Visuals(true);
	FRanGraphicsOptimizer::OptimizeWorldActorsAndCulling(GetWorld(), ActiveGraphicsQuality);
	const FVector QualityViewerLoc = GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
	FRanLevelEffectManager::UpdateEffectBudgetAndDistanceCulling(this, QualityViewerLoc, ActiveGraphicsQuality);
	FRanVfxAudioManager::UpdateMapAmbientSoundCulling(this, QualityViewerLoc, ActiveGraphicsQuality, 0.0f);
	FRanMapPropManager::UpdatePropQualityBudget(GetWorld(), ActiveGraphicsQuality);
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->ApplyCharacterShadowQuality(ActiveGraphicsQuality);
	}
	if (LightingMood == 2)
	{
		LastNightLampMapKey.Empty();
		FRanMapVisualsHelper::SpawnNightLampsForActiveMap(this, true);
	}
	RefreshUIState();
	RefreshSettingsUI();
	static const TCHAR* QNames[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
	ShowSoftBanner(0, FString::Printf(TEXT("Graphics: %s"), QNames[ActiveGraphicsQuality]), TEXT("ปรับระดับคุณภาพกราฟิก UE5 เรียบร้อยแล้ว"), 2.2f);
	return FReply::Handled();
}

FReply ARanPlayerController::OnSettingsResolutionClicked(int32 Width, int32 Height)
{
	if (UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings())
	{
		GUS->SetScreenResolution(FIntPoint(Width, Height));
		GUS->ApplySettings(false);
		GUS->SaveSettings();
		FRanGraphicsOptimizer::ApplyQualityPreset(GetWorld(), ActiveGraphicsQuality, false, false);
		RefreshSettingsUI();
		ShowSoftBanner(0, FString::Printf(TEXT("Resolution: %dx%d"), Width, Height), TEXT("เปลี่ยนความละเอียดหน้าจอแล้ว"), 2.2f);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnSettingsToggleFullscreenClicked()
{
	if (UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings())
	{
		const bool bWasFull = (GUS->GetFullscreenMode() == EWindowMode::Fullscreen);
		GUS->SetFullscreenMode(bWasFull ? EWindowMode::Windowed : EWindowMode::Fullscreen);
		GUS->ApplySettings(false);
		GUS->SaveSettings();
		FRanGraphicsOptimizer::ApplyQualityPreset(GetWorld(), ActiveGraphicsQuality, false, false);
		RefreshSettingsUI();
		ShowSoftBanner(0, bWasFull ? TEXT("Windowed Mode") : TEXT("Fullscreen Mode"), TEXT("สลับโหมดหน้าจอแล้ว"), 2.0f);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnSettingsToggleVSyncClicked()
{
	if (UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings())
	{
		const bool bNewVSync = !GUS->IsVSyncEnabled();
		GUS->SetVSyncEnabled(bNewVSync);
		GUS->ApplySettings(false);
		GUS->SaveSettings();
		FRanGraphicsOptimizer::ApplyQualityPreset(GetWorld(), ActiveGraphicsQuality, false, false);
		RefreshSettingsUI();
		ShowSoftBanner(0, bNewVSync ? TEXT("VSync: ON") : TEXT("VSync: OFF"), TEXT("อัปเดตค่า VSync เรียบร้อยแล้ว"), 2.0f);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnSettingsFpsCapClicked(int32 FpsCap)
{
	if (UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings())
	{
		GUS->SetFrameRateLimit(static_cast<float>(FMath::Max(0, FpsCap)));
		GUS->ApplySettings(false);
		GUS->SaveSettings();
		FRanGraphicsOptimizer::ApplyQualityPreset(GetWorld(), ActiveGraphicsQuality, false, false);
		RefreshSettingsUI();
		const FString Label = (FpsCap <= 0) ? TEXT("FPS Cap: Max (Unlimited)") : FString::Printf(TEXT("FPS Cap: %d"), FpsCap);
		ShowSoftBanner(0, Label, TEXT("อัปเดตขีดจำกัดเฟรมเรตแล้ว"), 2.0f);
	}
	return FReply::Handled();
}

void ARanPlayerController::ToggleStorageWindow()
{
	bStorageOpen = !bStorageOpen;
	PlayRanSfx(bStorageOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	if (bStorageOpen)
	{
		OnRequestStorageClicked();
		RefreshPhase3EconomyUI();
	}
	RefreshUIState();
}

FReply ARanPlayerController::OnToggleStorageClicked()
{
	ToggleStorageWindow();
	return FReply::Handled();
}

FReply ARanPlayerController::OnRequestStorageClicked()
{
	const int32 NpcId = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : 0;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendRequestStorage(NpcId, ActiveStorageChannel);
			UE_LOG(LogTemp, Log, TEXT("[Storage] RequestStorage NPC=#%d Ch=%d"), NpcId, ActiveStorageChannel + 1);
			AppendChatLine(FString::Printf(TEXT("[Storage] ส่งคำขอเปิดคลังเก็บของช่อง %d"), ActiveStorageChannel + 1), 6);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnTogglePrivateMarketClicked()
{
	TogglePrivateMarketWindow();
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeRequestClicked()
{
	if (SelectedTargetCrowType == 0 && SelectedTargetID > 0)
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				Net->SendTradeRequest(SelectedTargetID);
				ActiveTradePartnerGaeaID = SelectedTargetID;
				ActiveTradePartnerName = SelectedTargetName;
				UE_LOG(LogTemp, Log, TEXT("[Trade] SendTradeRequest Target=%s GaeaID=%d"), *SelectedTargetName, SelectedTargetID);
				AppendChatLine(FString::Printf(TEXT("[Trade] ส่งคำขอแลกเปลี่ยนไปยัง %s"), *SelectedTargetName), 6);
				ShowSoftBanner(2, TEXT("ส่งคำขอแลกเปลี่ยนแล้ว"), SelectedTargetName, 2.4f);
			}
		}
	}
	else
	{
		ShowSoftBanner(3, TEXT("กรุณาเลือกผู้เล่นเป้าหมาย"), TEXT("คลิกผู้เล่นอื่นแล้วกด 'ขอแลกเปลี่ยน' เพื่อเริ่มส่งแพ็กเก็ต"), 2.4f);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeAcceptClicked()
{
	if (PendingTradeRequesterID > 0)
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				Net->SendTradeAnswer(PendingTradeRequesterID, 0); // EMTRADE_OK = 0; window opens on server TRADE_FB
				ActiveTradePartnerGaeaID = PendingTradeRequesterID;
				ActiveTradePartnerName = FString::Printf(TEXT("ผู้เล่น #%d"), PendingTradeRequesterID);
				if (const FSyncedEntity* Found = SpawnedPlayers.Find(PendingTradeRequesterID))
				{
					ActiveTradePartnerName = Found->DisplayName;
				}
				AppendChatLine(FString::Printf(TEXT("[Trade] ตอบรับคำขอแลกเปลี่ยนจาก %s"), *ActiveTradePartnerName), 6);
			}
		}
		PendingTradeRequesterID = 0;
		RefreshUIState();
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeDeclineClicked()
{
	if (PendingTradeRequesterID > 0)
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				Net->SendTradeAnswer(PendingTradeRequesterID, 1); // EMTRADE_CANCEL = 1
				UE_LOG(LogTemp, Log, TEXT("[Trade] Declined trade from GaeaID=%d"), PendingTradeRequesterID);
				AppendChatLine(TEXT("[Trade] ปฏิเสธคำขอแลกเปลี่ยนแล้ว"), 6);
			}
		}
		PendingTradeRequesterID = 0;
		RefreshUIState();
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnTradeCancelClicked()
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendTradeCancel();
			AppendChatLine(TEXT("[Trade] ยกเลิกการแลกเปลี่ยนแล้ว"), 6);
		}
	}
	PendingTradeRequesterID = 0;
	bTradeWindowOpen = false;
	RefreshUIState();
	return FReply::Handled();
}

void ARanPlayerController::HandleTradeInviteReceived(int32 RequesterGaeaID)
{
	PendingTradeRequesterID = RequesterGaeaID;
	FString ReqName = FString::Printf(TEXT("ผู้เล่น #%d"), RequesterGaeaID);
	if (const FSyncedEntity* Found = SpawnedPlayers.Find(RequesterGaeaID))
	{
		ReqName = Found->DisplayName;
	}
	if (TradeDialogTextBlock.IsValid())
	{
		TradeDialogTextBlock->SetText(FText::FromString(FString::Printf(TEXT("ผู้เล่น '%s' ขอแลกเปลี่ยนไอเท็มกับคุณ\nคุณต้องการยอมรับหรือไม่?"), *ReqName)));
	}
	AppendChatLine(FString::Printf(TEXT("[Trade] ได้รับคำขอแลกเปลี่ยนจาก %s"), *ReqName), 6);
	ShowSoftBanner(2, TEXT("มีคำขอแลกเปลี่ยน (Trade)"), ReqName, 3.0f);
	RefreshUIState();
}

FReply ARanPlayerController::OnDuelRequestClicked()
{
	if (SelectedTargetCrowType == 0 && SelectedTargetID > 0)
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				Net->SendConfrontRequest(SelectedTargetID);
				UE_LOG(LogTemp, Log, TEXT("[Duel] SendConfrontRequest Target=%s GaeaID=%d"), *SelectedTargetName, SelectedTargetID);
				AppendChatLine(FString::Printf(TEXT("[Duel] ส่งคำท้าประลองไปยัง %s"), *SelectedTargetName), 6);
				ShowSoftBanner(2, TEXT("ส่งคำท้าประลอง (Duel)"), SelectedTargetName, 2.4f);
			}
		}
	}
	else
	{
		ShowSoftBanner(3, TEXT("กรุณาเลือกผู้เล่นเป้าหมาย"), TEXT("คลิกผู้เล่นอื่นแล้วกด 'ประลอง (Duel)'"), 2.4f);
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnDuelAcceptClicked()
{
	if (PendingConfrontRequesterID > 0)
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				Net->SendConfrontAnswer(PendingConfrontRequesterID, true);
				UE_LOG(LogTemp, Log, TEXT("[Duel] Accepted duel from GaeaID=%d"), PendingConfrontRequesterID);
				AppendChatLine(TEXT("[Duel] ตอบรับคำท้าประลองแล้ว"), 6);
			}
		}
		PendingConfrontRequesterID = 0;
		RefreshUIState();
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnDuelDeclineClicked()
{
	if (PendingConfrontRequesterID > 0)
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				Net->SendConfrontAnswer(PendingConfrontRequesterID, false);
				UE_LOG(LogTemp, Log, TEXT("[Duel] Declined duel from GaeaID=%d"), PendingConfrontRequesterID);
				AppendChatLine(TEXT("[Duel] ปฏิเสธคำท้าประลองแล้ว"), 6);
			}
		}
		PendingConfrontRequesterID = 0;
		RefreshUIState();
	}
	return FReply::Handled();
}

void ARanPlayerController::HandleConfrontInviteReceived(int32 EmType, int32 RequesterGaeaID)
{
	(void)EmType;
	PendingConfrontRequesterID = RequesterGaeaID;
	FString ReqName = FString::Printf(TEXT("ผู้เล่น #%d"), RequesterGaeaID);
	if (const FSyncedEntity* Found = SpawnedPlayers.Find(RequesterGaeaID))
	{
		ReqName = Found->DisplayName;
	}
	if (DuelDialogTextBlock.IsValid())
	{
		DuelDialogTextBlock->SetText(FText::FromString(FString::Printf(
			TEXT("ผู้เล่น '%s' ท้าประลอง (Duel) กับคุณ\nคุณต้องการยอมรับการประลองหรือไม่?"), *ReqName)));
	}
	UE_LOG(LogTemp, Log, TEXT("[Duel] Invite from %s (GaeaID=%d)"), *ReqName, RequesterGaeaID);
	AppendChatLine(FString::Printf(TEXT("[Duel] ได้รับคำท้าประลองจาก %s"), *ReqName), 6);
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT CONFRONT_INVITE RequesterGaeaID=%d Name='%s'"), RequesterGaeaID, *ReqName));
	ShowSoftBanner(3, TEXT("คำท้าประลอง (PvP Duel)"), FString::Printf(TEXT("%s ท้าคุณประลอง!"), *ReqName), 3.4f);
	RefreshUIState();
}

void ARanPlayerController::HandleConfrontStateChanged(int32 State, int32 PartnerOrEndCode)
{
	ActiveConfrontState = State;
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT CONFRONT_STATE State=%d PartnerOrEndCode=%d"), State, PartnerOrEndCode));
	if (State == 1)
	{
		ActiveConfrontPartnerID = PartnerOrEndCode;
		PendingConfrontRequesterID = 0;
		FString PartnerName = TEXT("คู่ประลอง");
		if (const FSyncedEntity* Found = SpawnedPlayers.Find(PartnerOrEndCode)) PartnerName = Found->DisplayName;
		AppendChatLine(FString::Printf(TEXT("[Duel] เตรียมประลองกับ %s..."), *PartnerName), 6);
		ShowSoftBanner(2, TEXT("เริ่มการนับถอยหลังประลอง (Duel)"), PartnerName, 3.0f);
		RefreshUIState();
	}
	else if (State == 2)
	{
		AppendChatLine(TEXT("[Duel] FIGHT! เริ่มการประลองแล้ว!"), 6);
		ShowSoftBanner(3, TEXT("FIGHT! เริ่มประลอง!"), TEXT("โจมตีคู่ประลองได้ทันที"), 2.5f);
		PlaySoftVfx(2);
	}
	else if (State == 3)
	{
		AppendChatLine(TEXT("[Duel] จบการประลองแล้ว"), 6);
		ShowSoftBanner(PartnerOrEndCode == 1 ? 0 : 2, TEXT("จบการประลอง (Duel Ended)"),
			PartnerOrEndCode == 1 ? TEXT("ผลการประลอง: ชนะ") : TEXT("สิ้นสุดการประลอง"), 3.0f);
		ActiveConfrontPartnerID = 0;
		RefreshUIState();
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[Duel] Server Feedback Code=%d"), PartnerOrEndCode);
		if (PartnerOrEndCode == 4)
		{
			ShowSoftBanner(3, TEXT("ไม่สามารถประลองในเขตสันติ (Peace Zone)"), TEXT("กรุณาออกไปนอกสถาบัน"), 3.0f);
		}
		else if (PartnerOrEndCode != 1)
		{
			ShowSoftBanner(3, TEXT("คำท้าประลองไม่สำเร็จ"), TEXT("ไม่สามารถเริ่มประลองในขณะนี้ได้"), 2.5f);
		}
	}
}

void ARanPlayerController::HandleBusFeedback(int32 FeedbackCode)
{
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT BUS_FB Code=%d"), FeedbackCode));
	if (FeedbackCode == 1)
	{
		AppendChatLine(TEXT("[Bus] ขึ้นรถบัสสำเร็จ! กำลังวาร์ปไปยังสถานีปลายทาง..."), 6);
		ShowSoftBanner(0, TEXT("ขึ้นรถบัสสำเร็จ"), TEXT("กำลังเดินทางไปยังปลายทาง"), 2.4f);
	}
	else if (FeedbackCode == 2)
	{
		AppendChatLine(TEXT("[Bus] ไม่พบตั๋วรถบัส (Bus Ticket) ในกระเป๋า"), 6);
		ShowSoftBanner(3, TEXT("ไม่มีตั๋วรถบัส"), TEXT("กรุณาพกตั๋วรถบัสในกระเป๋าก่อนขึ้นรถ"), 2.6f);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[Bus] Feedback Code=%d"), FeedbackCode);
		AppendChatLine(TEXT("[Bus] ไม่สามารถใช้บริการรถบัสได้"), 6);
		ShowSoftBanner(3, TEXT("รถบัสไม่พร้อมให้บริการ"), TEXT("กรุณาลองใหม่อีกครั้ง"), 2.5f);
	}
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnBusFeedbackReceived(this, FeedbackCode);
	}
}

void ARanPlayerController::HandleTaxiFeedback(int32 FeedbackCode)
{
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT TAXI_FB Code=%d"), FeedbackCode));
	const FString Msg = URanNetBridgeSubsystem::GetTaxiFeedbackMessage(FeedbackCode);
	AppendChatLine(FString::Printf(TEXT("[Taxi] %s"), *Msg), 6);
	ShowSoftBanner(
		FeedbackCode == 1 ? 0 : 3,
		FeedbackCode == 1 ? TEXT("เรียกแท็กซี่สำเร็จ") : TEXT("เรียกแท็กซี่ไม่สำเร็จ"),
		Msg,
		2.5f);
	if (ParityWindows.IsValid())
	{
		ParityWindows->OnTaxiFeedbackReceived(this, FeedbackCode);
	}
}

FReply ARanPlayerController::OnClubCreateClicked()
{
	const int32 NpcId = (SelectedTargetCrowType == 1 && SelectedTargetID > 0) ? SelectedTargetID : 0;
	const FString NewClubName = LocalCharProfile.CharName.IsEmpty()
		? TEXT("UEZESTClub")
		: FString::Printf(TEXT("%sClub"), *LocalCharProfile.CharName.Left(12));
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendClubCreate(NpcId, NewClubName);
			UE_LOG(LogTemp, Log, TEXT("[Club] Create '%s' NPC=#%d"), *NewClubName, NpcId);
			AppendChatLine(FString::Printf(TEXT("[Club] ส่งคำขอสร้างคลับ '%s'"), *NewClubName), 3);
			ShowSoftBanner(2, TEXT("สร้างคลับ (Create Club)"), NewClubName, 2.4f);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubInviteClicked()
{
	if (SelectedTargetCrowType != 0 || SelectedTargetID <= 0)
	{
		ShowSoftBanner(3, TEXT("กรุณาเลือกผู้เล่นเป้าหมาย"), TEXT("คลิกผู้เล่นอื่นก่อนชวนเข้าคลับ"), 2.2f);
		return FReply::Handled();
	}
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendClubInvite(SelectedTargetID);
			AppendChatLine(FString::Printf(TEXT("[Club] ส่งคำเชิญเข้าคลับไปยัง %s"), *SelectedTargetName), 3);
			ShowSoftBanner(2, TEXT("ชวนเข้าคลับ (Club Invite)"), SelectedTargetName, 2.4f);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnClubLeaveClicked()
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendClubLeave();
			AppendChatLine(TEXT("[Club] ส่งคำขอออกจากคลับแล้ว"), 3);
			ShowSoftBanner(3, TEXT("ออกจากคลับ (Leave Club)"), TEXT("ส่งคำขอออกจากคลับไปยัง AgentServer แล้ว"), 2.4f);
		}
	}
	return FReply::Handled();
}

void ARanPlayerController::HandleClubFeedback(int32 MsgType, int32 FeedbackCode)
{
	UE_LOG(LogTemp, Log, TEXT("[Club] Feedback Msg=%d Code=%d"), MsgType, FeedbackCode);
	AppendChatLine(FeedbackCode == 0 ? TEXT("[Club] ดำเนินการคลับสำเร็จ") : TEXT("[Club] ไม่สามารถดำเนินการคลับได้"), 3);
	ShowSoftBanner(FeedbackCode == 0 ? 0 : 3, TEXT("ระบบคลับ (Club)"),
		FeedbackCode == 0 ? TEXT("อัปเดตข้อมูลคลับแล้ว") : TEXT("ไม่สามารถดำเนินการได้ในขณะนี้"), 2.5f);
	if (ActiveSocialMode == 2) RefreshSocialWindowUI();
}

FReply ARanPlayerController::OnToggleShopClicked()
{
	ToggleShopWindow();
	return FReply::Handled();
}

FReply ARanPlayerController::OnShopBuySlotClicked(int32 PosX, int32 PosY, FString ItemLabel)
{
	if (SelectedTargetCrowType != 1 || SelectedTargetID <= 0)
	{
		ShowSoftBanner(3, TEXT("กรุณาเลือก NPC ก่อน"), TEXT("คลิกที่ NPC ร้านค้าเพื่อซื้อสินค้า"), 2.4f);
		return FReply::Handled();
	}
	const FSyncedEntity* NpcEnt = SpawnedCrows.Find(SelectedTargetID);
	if (!NpcEnt) return FReply::Handled();

	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->SendBuyFromNpc(NpcEnt->NativeMainID, NpcEnt->NativeSubID, SelectedTargetID, 0, PosX, PosY, 1);
			AppendChatLine(FString::Printf(TEXT("[Shop] สั่งซื้อ %s จาก %s"), *ItemLabel, *SelectedTargetName), 6);
			ShowSoftBanner(0, FString::Printf(TEXT("สั่งซื้อ %s"), *ItemLabel), SelectedTargetName, 2.2f);
			PlaySoftVfx(0);
		}
	}
	return FReply::Handled();
}

FReply ARanPlayerController::OnCharTabClicked(int32 TabIdx)
{
	ActiveCharTab = FMath::Clamp(TabIdx, 0, 1);
	RefreshCharacterUI();
	return FReply::Handled();
}

void ARanPlayerController::ToggleSocialWindow(int32 Mode)
{
	if (Mode == 2)
	{
		ToggleClubFullWindow();
		return;
	}
	if (Mode == 1)
	{
		if (ParityWindows.IsValid()) ParityWindows->TogglePartyWindow(this);
		return;
	}
	if (Mode == 4)
	{
		if (ParityWindows.IsValid()) ParityWindows->ToggleFriendWindow(this);
		return;
	}
	if (ActiveSocialMode == Mode)
	{
		ActiveSocialMode = 0;
	}
	else
	{
		ActiveSocialMode = Mode;
		if (Mode == 4)
		{
			if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
			{
				Net->SendReqFriendList();
			}
		}
		RefreshSocialWindowUI();
	}
	RefreshUIState();
}

void ARanPlayerController::RefreshSocialWindowUI()
{
	if (!SocialTitleTextBlock.IsValid() || !SocialBodyTextBlock.IsValid()) return;
	if (SocialActionsBox.IsValid()) SocialActionsBox->ClearChildren();
	const FSlateFontInfo ActionFont = GetThaiFont(8);

	if (ActiveSocialMode == 1)
	{
		SocialTitleTextBlock->SetText(FText::FromString(TEXT("ปาร์ตี้ (Party)")));
		URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		const TArray<FRanPartyMemberInfo> NetMembers = Net ? Net->GetCachedPartyMembers() : TArray<FRanPartyMemberInfo>();
		const int32 NetPartyID = Net ? Net->GetActivePartyID() : -1;
		const int32 EffectivePartyID = (ActivePartyID > 0) ? ActivePartyID : NetPartyID;
		const bool bInParty = (EffectivePartyID > 0) || (PartyMembers.Num() > 0) || (NetMembers.Num() > 0);

		TArray<FRanPartyMemberInfo> DisplayMembers;
		if (PartyMembers.Num() > 0)
		{
			for (const auto& Pair : PartyMembers) DisplayMembers.Add(Pair.Value);
		}
		else
		{
			DisplayMembers = NetMembers;
		}
		const int32 MemberCount = FMath::Max(DisplayMembers.Num(), bInParty ? 1 : 0);

		FString Body;
		if (bInParty)
		{
			Body += FString::Printf(TEXT("สถานะ: อยู่ในปาร์ตี้ (%d คน)\n"), MemberCount);
			for (const FRanPartyMemberInfo& M : DisplayMembers)
			{
				const FString MemberName = M.MemberName.IsEmpty() ? TEXT("สมาชิก") : M.MemberName;
				Body += FString::Printf(TEXT("- %s (Lv.%d, HP %d/%d)\n"), *MemberName, M.Level, M.HP, FMath::Max(1, M.MaxHP));
			}
			Body += TEXT("\n");
		}
		else
		{
			Body += TEXT("สถานะ: ยังไม่ได้เข้าร่วมปาร์ตี้\n\n");
		}
		if (bHasPendingPartyInvite && PendingPartyMasterID > 0)
		{
			Body += FString::Printf(TEXT("★ มีคำเชิญปาร์ตี้จาก: %s (กดปุ่ม 'รับ' ด้านล่าง)\n\n"), *PendingPartyInviterName);
		}
		Body += TEXT("ผู้เล่นที่พบในบริเวณนี้:\n");
		if (SpawnedPlayers.Num() == 0) Body += TEXT("- ไม่พบผู้เล่นอื่นในระยะมองเห็น");
		else
		{
			for (const auto& Pair : SpawnedPlayers)
			{
				Body += FString::Printf(TEXT("- %s (HP %d/%d)\n"), *Pair.Value.DisplayName, Pair.Value.NowHP, Pair.Value.MaxHP);
			}
		}
		SocialBodyTextBlock->SetText(FText::FromString(Body));

		if (SocialActionsBox.IsValid())
		{
			SocialActionsBox->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
			[
				SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(6, 2))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnPartyInviteClicked))
				[
					SNew(STextBlock).Font(ActionFont).Text(FText::FromString(TEXT("ชวนปาร์ตี้"))).ColorAndOpacity(FSlateColor(RanSRGB(235, 240, 250, 255)))
				]
			];
			if (bHasPendingPartyInvite && PendingPartyMasterID > 0)
			{
				SocialActionsBox->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
				[
					SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(6, 2))
					.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnPartyAcceptClicked))
					[
						SNew(STextBlock).Font(ActionFont).Text(FText::FromString(TEXT("รับ"))).ColorAndOpacity(FSlateColor(RanSRGB(140, 255, 160, 255)))
					]
				];
				SocialActionsBox->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
				[
					SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(6, 2))
					.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnPartyDeclineClicked))
					[
						SNew(STextBlock).Font(ActionFont).Text(FText::FromString(TEXT("ปฏิเสธ"))).ColorAndOpacity(FSlateColor(RanSRGB(255, 150, 150, 255)))
					]
				];
			}
			if (bInParty)
			{
				SocialActionsBox->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
				[
					SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(6, 2))
					.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnPartyLeaveClicked))
					[
						SNew(STextBlock).Font(ActionFont).Text(FText::FromString(TEXT("ออกปาร์ตี้"))).ColorAndOpacity(FSlateColor(RanSRGB(255, 190, 130, 255)))
					]
				];
			}
		}
	}
	else if (ActiveSocialMode == 2)
	{
		SocialTitleTextBlock->SetText(FText::FromString(TEXT("คลับ (Club / Guild)")));
		SocialBodyTextBlock->SetText(FText::FromString(TEXT("ชื่อคลับ   : -\nผู้ก่อตั้ง   : -\nระดับ     : -\nสมาชิก    : 0\n\nเลือก NPC เพื่อสร้างคลับ หรือเลือกผู้เล่นเพื่อชวนเข้าคลับ")));
		if (SocialActionsBox.IsValid())
		{
			SocialActionsBox->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
			[
				SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(6, 2))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubCreateClicked))
				[
					SNew(STextBlock).Font(ActionFont).Text(FText::FromString(TEXT("สร้างคลับ"))).ColorAndOpacity(FSlateColor(RanSRGB(255, 224, 140, 255)))
				]
			];
			SocialActionsBox->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
			[
				SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(6, 2))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubInviteClicked))
				[
					SNew(STextBlock).Font(ActionFont).Text(FText::FromString(TEXT("ชวนเข้าคลับ"))).ColorAndOpacity(FSlateColor(RanSRGB(160, 230, 255, 255)))
				]
			];
			SocialActionsBox->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
			[
				SNew(SButton).ButtonStyle(&RanButtonStyle).ContentPadding(FMargin(6, 2))
				.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnClubLeaveClicked))
				[
					SNew(STextBlock).Font(ActionFont).Text(FText::FromString(TEXT("ออกจากคลับ"))).ColorAndOpacity(FSlateColor(RanSRGB(255, 165, 140, 255)))
				]
			];
		}
	}
	else if (ActiveSocialMode == 3)
	{
		SocialTitleTextBlock->SetText(FText::FromString(TEXT("ภารกิจ (Quest)")));
		SocialBodyTextBlock->SetText(FText::FromString(FString::Printf(
			TEXT("งานที่กำลังทำ:\n- สำรวจพื้นที่ %s\n- กำจัดมอนสเตอร์ในบริเวณ (%d ตัวใกล้เคียง)\n- เก็บไอเท็มดรอปด้วยปุ่ม [Space] หรือคลิกซ้าย"),
			*URanNetBridgeSubsystem::GetRanMapName(CurrentMapMain, CurrentMapSub), SpawnedCrows.Num())));
	}
	else if (ActiveSocialMode == 4)
	{
		SocialTitleTextBlock->SetText(FText::FromString(TEXT("หน้าต่างเพื่อน (Friends)")));
		URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		const TArray<FRanFriendInfo> Friends = Net ? Net->GetFriendList() : TArray<FRanFriendInfo>();
		int32 OnlineCnt = 0;
		FString Lines;
		for (const FRanFriendInfo& F : Friends)
		{
			if (F.bOnline) OnlineCnt++;
			Lines += FString::Printf(TEXT("• %s (%s CH.%d)\n"), *F.CharName, F.bOnline ? TEXT("ออนไลน์") : TEXT("ออฟไลน์"), F.Channel);
		}
		SocialBodyTextBlock->SetText(FText::FromString(FString::Printf(
			TEXT("รายชื่อเพื่อนออนไลน์: %d / %d คน\n\n%s\nใช้แท็บ [กระซิบ] หรือคลิกเพื่อนเพื่อสื่อสาร"),
			OnlineCnt, Friends.Num(), Lines.IsEmpty() ? TEXT("(ยังไม่มีรายชื่อเพื่อน)") : *Lines)));
	}
}

FReply ARanPlayerController::OnOpenSocialWindowClicked(int32 Mode)
{
	ToggleSocialWindow(Mode);
	return FReply::Handled();
}

FReply ARanPlayerController::OnCloseSocialWindowClicked()
{
	ActiveSocialMode = 0;
	RefreshUIState();
	return FReply::Handled();
}

void ARanPlayerController::ToggleSkillWindow()
{
	bSkillWindowOpen = !bSkillWindowOpen;
	PlayRanSfx(bSkillWindowOpen ? TEXT("SFX_Ran_UI_Open") : TEXT("SFX_Ran_UI_Close"), 0.55f);
	if (bSkillWindowOpen) RefreshSkillWindowUI();
	RefreshUIState();
}

void ARanPlayerController::RefreshSkillWindowUI()
{
	if (ParityWindows.IsValid())
	{
		ParityWindows->RefreshSkillWindow(this);
		return;
	}
	if (!SkillListBox.IsValid()) return;
	SkillListBox->ClearChildren();
	SkillWindowIconBrushes.Reset();

	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo NameFont = GetThaiFont(9);
	const FSlateFontInfo SubFont = GetThaiFont(8);

	if (LocalSkills.Num() == 0)
	{
		SkillListBox->AddSlot().AutoHeight().Padding(8.0f)
		[
			SNew(STextBlock)
			.Font(NameFont)
			.Text(FText::FromString(TEXT("ยังไม่มีข้อมูลทักษะจากเซิร์ฟเวอร์")))
			.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.78f, 0.82f)))
		];
		return;
	}

	// Filter skills into 4 authentic RAN Skill Tabs (by MainID branch: Tab 0..3)
	TArray<FRanSkillInfo> TabSkills;
	for (const FRanSkillInfo& S : LocalSkills)
	{
		// In RAN Online, each class has 4 consecutive MainID skill branches (e.g. 0/1/2/3 or 4/5/6/7)
		if ((S.MainID % 4) == ActiveSkillTab)
		{
			TabSkills.Add(S);
		}
	}
	if (TabSkills.Num() == 0)
	{
		SkillListBox->AddSlot().AutoHeight().Padding(8.0f)
		[
			SNew(STextBlock)
			.Font(NameFont)
			.Text(FText::FromString(TEXT("ไม่มีทักษะในหมวดนี้")))
			.ColorAndOpacity(FSlateColor(RanSRGB(185, 192, 205, 255)))
		];
		return;
	}

	// Authentic RAN 2-column Skill Card List (exact match to Set 3!)
	for (int32 Row = 0; Row < TabSkills.Num(); Row += 2)
	{
		TSharedRef<SHorizontalBox> RowBox = SNew(SHorizontalBox);
		for (int32 Col = 0; Col < 2; ++Col)
		{
			const int32 Idx = Row + Col;
			if (Idx < TabSkills.Num())
			{
				const FRanSkillInfo& S = TabSkills[Idx];
				const FString SkillName = Net ? Net->GetSkillName(S.MainID, S.SubID) : FString::Printf(TEXT("Skill (%d,%d)"), S.MainID, S.SubID);
				TSharedPtr<FSlateBrush> Brush;
				if (Net)
				{
					FString Stem; int32 IX = 0, IY = 0;
					if (Net->GetSkillIconInfo(S.MainID, S.SubID, Stem, IX, IY))
					{
						Brush = MakeRanIconBrush(Stem, IX, IY, 34.0f);
						if (Brush.IsValid()) SkillWindowIconBrushes.Add(Brush);
					}
				}

				RowBox->AddSlot().FillWidth(0.50f).Padding(2.0f)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(RanSRGB(66, 70, 76, 230))
					.Padding(FMargin(1.0f))
					[
						SNew(SRanQuickSlotCell)
						.Controller(this)
						.SlotKind(ERanQuickSlotKind::SkillBook)
						.MainID(S.MainID)
						.SubID(S.SubID)
						.ItemName(SkillName)
						.IconBrush(Brush)
						.ToolTipText(FText::FromString(FString::Printf(TEXT("%s (Lv.%d)\n[คลิกซ้าย: ใช้สกิล | คลิกขวา/ลาก: วางช่อง 1-9]"), *SkillName, S.Level)))
						[
							SNew(SBorder)
							.BorderImage(WhiteBrush)
							.BorderBackgroundColor(RanSRGB(18, 20, 24, 232))
							.Padding(FMargin(4.0f, 3.0f))
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
								[
									SNew(SBox).WidthOverride(52.0f).HeightOverride(34.0f)
									[
										Brush.IsValid()
										? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Brush.Get()))
										: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(RanSRGB(28, 30, 36, 240)))
									]
								]
								+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight()
									[
										SNew(STextBlock)
										.Font(NameFont)
										.Text(FText::FromString(SkillName))
										.ColorAndOpacity(FSlateColor(RanSRGB(242, 245, 250, 255)))
									]
									+ SVerticalBox::Slot().AutoHeight()
									[
										SNew(STextBlock)
										.Font(SubFont)
										.Text(FText::FromString(FString::Printf(TEXT("Lv.%d  [%d,%d]"), S.Level, S.MainID, S.SubID)))
										.ColorAndOpacity(FSlateColor(RanSRGB(185, 205, 225, 255)))
									]
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)
								[
									SNew(SBox).WidthOverride(22.0f).HeightOverride(22.0f)
									[
										SNew(SButton)
										.ButtonStyle(&RanButtonStyle)
										.ContentPadding(FMargin(0.0f))
										.ToolTipText(FText::FromString(TEXT("อัปเกรดสกิล (+1)")))
										.OnClicked(FOnClicked::CreateUObject(this, &ARanPlayerController::OnSkillUpClicked, S.MainID, S.SubID))
										[
											SNew(STextBlock)
											.Font(SubFont)
											.Text(FText::FromString(TEXT("+")))
											.ColorAndOpacity(FSlateColor(RanSRGB(255, 230, 100, 255)))
											.Justification(ETextJustify::Center)
										]
									]
								]
							]
						]
					]
				];
			}
			else
			{
				RowBox->AddSlot().FillWidth(0.50f).Padding(2.0f)[ SNullWidget::NullWidget ];
			}
		}
		SkillListBox->AddSlot().AutoHeight()[ RowBox ];
	}
}

FReply ARanPlayerController::OnToggleCharacterClicked()
{
	ToggleCharacterWindow();
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleSkillClicked()
{
	ToggleSkillWindow();
	return FReply::Handled();
}

FReply ARanPlayerController::OnToggleMinimapZoomClicked()
{
	if (MinimapRadiusUE < 2500.0f) MinimapRadiusUE = 6000.0f;
	else if (MinimapRadiusUE > 4500.0f) MinimapRadiusUE = 3500.0f;
	else MinimapRadiusUE = 2000.0f;
	return FReply::Handled();
}

void ARanPlayerController::SwitchMapVisualGeometry(int32 MapMainID, int32 MapSubID)
{
	FString WldStem;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			WldStem = Net->GetMapWldStem(MapMainID, MapSubID);
		}
	}
	SwitchMapVisualGeometryByStem(WldStem, MapMainID, MapSubID);
}

void ARanPlayerController::SwitchMapVisualGeometryByStem(const FString& InWldStem, int32 MapMainID, int32 MapSubID)
{
	UWorld* World = GetWorld();
	if (!World) return;

	PlayMapBgm(MapMainID, MapSubID);

	const bool bNativeMarketLevel = World->GetMapName().Contains(TEXT("L_RanMarket"));
	if (bNativeMarketLevel)
	{
		bShowingMarketGeometry = true;
		ActiveStreamedMapId = 22;
		ActiveStreamedMapKey = TEXT("mrm_tradezone_new");
		FRanLevelEffectManager::SpawnEffectsForActiveMap(this, ActiveStreamedMapKey, ActiveGraphicsQuality);
		FRanMapPropManager::SpawnPropsForActiveMap(this, ActiveStreamedMapKey, ActiveGraphicsQuality);
		FRanVfxAudioManager::SpawnMapAmbientSoundsForActiveMap(this, ActiveStreamedMapKey, ActiveGraphicsQuality);
		return;
	}

	// Determine target map key & Opaque/Alpha StaticMesh paths via FRanMapVisualsHelper (100% of MapRegistry.tsv)
	const FRanMapVisualsHelper::FMapMeshResolution Resolved = FRanMapVisualsHelper::ResolveMapMeshPaths(InWldStem, MapMainID, MapSubID);
	FString TargetKey = Resolved.TargetKey;
	FString OpaquePath = Resolved.OpaquePath;
	FString AlphaPath = Resolved.AlphaPath;
	FString AltOpaquePath = Resolved.AltOpaquePath;
	FString AltAlphaPath = Resolved.AltAlphaPath;
	bool bIsNativeSchool = Resolved.bIsNativeSchool;
	bLastMapLoadUsedFallback = false;

	if (TargetKey == ActiveStreamedMapKey)
	{
		int32 EffSpawned = 0, EffCulled = 0, EffLights = 0;
		FRanLevelEffectManager::GetLastAuditStats(EffSpawned, EffCulled, EffLights);
		if (EffSpawned == 0 && EffCulled == 0 && EffLights == 0)
		{
			FRanLevelEffectManager::SpawnEffectsForActiveMap(this, ActiveStreamedMapKey, ActiveGraphicsQuality);
		}
		int32 PropUnique = 0, PropInst = 0, PropMissing = 0;
		FRanMapPropManager::GetLastAuditStats(PropUnique, PropInst, PropMissing);
		if (PropUnique == 0 && PropInst == 0 && PropMissing == 0)
		{
			FRanMapPropManager::SpawnPropsForActiveMap(this, ActiveStreamedMapKey, ActiveGraphicsQuality);
		}
		int32 AmbDefs = 0, AmbActive = 0, AmbCulled = 0, AmbMissingWav = 0;
		FRanVfxAudioManager::GetLastAmbientSoundAuditStats(AmbDefs, AmbActive, AmbCulled, AmbMissingWav);
		if (AmbDefs == 0 && AmbActive == 0 && AmbCulled == 0 && AmbMissingWav == 0)
		{
			FRanVfxAudioManager::SpawnMapAmbientSoundsForActiveMap(this, ActiveStreamedMapKey, ActiveGraphicsQuality);
		}
		return;
	}

	// Cache original L_RanSchool01 StaticMeshActors once (skipping runtime entities/lamps/extra maps)
	if (CachedSchoolMapActors.Num() == 0)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* A = *It;
			if (!A || A == GetPawn()) continue;
			if (A->Tags.Contains(TEXT("RAN_MARKET_MAP")) || A->Tags.Contains(TEXT("RAN_EXTRA_MAP")) || A->Tags.Contains(TEXT("RAN_NIGHT_LAMP")) || A->Tags.Contains(TEXT("RAN_NIGHT_POLE"))) continue;
			if (A->GetName().Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase)) continue;
			if (UStaticMeshComponent* SMC = A->FindComponentByClass<UStaticMeshComponent>())
			{
				if (SMC->GetStaticMesh() && SMC->GetStaticMesh()->GetName().Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase)) continue;
				if (A->GetName().Contains(TEXT("StaticMeshActor")))
				{
					CachedSchoolMapActors.Add(A);
				}
			}
		}
	}

	// Pre-verify dynamic mesh exists before hiding current map so we never drop player into void
	UStaticMesh* LoadedOpaqueSM = nullptr;
	UStaticMesh* LoadedAlphaSM = nullptr;
	const bool bAlreadySpawned = (!bIsNativeSchool && SpawnedDynamicMapActors.Contains(TargetKey) && SpawnedDynamicMapActors[TargetKey].Num() > 0);
	if (!bIsNativeSchool && !bAlreadySpawned)
	{
		LoadedOpaqueSM = LoadObject<UStaticMesh>(nullptr, *OpaquePath);
		if (!LoadedOpaqueSM && !AltOpaquePath.IsEmpty())
		{
			LoadedOpaqueSM = LoadObject<UStaticMesh>(nullptr, *AltOpaquePath);
		}
		if (!AlphaPath.IsEmpty())
		{
			LoadedAlphaSM = LoadObject<UStaticMesh>(nullptr, *AlphaPath);
			if (!LoadedAlphaSM && !AltAlphaPath.IsEmpty())
			{
				LoadedAlphaSM = LoadObject<UStaticMesh>(nullptr, *AltAlphaPath);
			}
		}
		if (!LoadedOpaqueSM)
		{
			UE_LOG(LogTemp, Warning, TEXT("[RanMapStream] Mesh not found for Map (%d,%d) stem='%s' (%s); falling back to Sacred Gate."),
				MapMainID, MapSubID, *InWldStem, *OpaquePath);
			bLastMapLoadUsedFallback = true;
			TargetKey = TEXT("w_school_01");
			bIsNativeSchool = true;
			if (TargetKey == ActiveStreamedMapKey)
			{
				return;
			}
		}
	}

	// Destroy previous dynamic map actors so streamed world geometry never leaks/accumulates across sweeps
	for (auto It = SpawnedDynamicMapActors.CreateIterator(); It; ++It)
	{
		if (It.Key() != TargetKey)
		{
			for (TWeakObjectPtr<AActor>& Ptr : It.Value())
			{
				if (AActor* A = Ptr.Get())
				{
					A->Destroy();
				}
			}
			It.RemoveCurrent();
		}
	}

	if (bIsNativeSchool)
	{
		for (TWeakObjectPtr<AActor>& Ptr : CachedSchoolMapActors)
		{
			if (AActor* A = Ptr.Get())
			{
				A->SetActorHiddenInGame(false);
				A->SetActorEnableCollision(true);
			}
		}
	}
	else
	{
		for (TWeakObjectPtr<AActor>& Ptr : CachedSchoolMapActors)
		{
			if (AActor* A = Ptr.Get())
			{
				A->SetActorHiddenInGame(true);
				A->SetActorEnableCollision(false);
			}
		}

		TArray<TWeakObjectPtr<AActor>>& MapActors = SpawnedDynamicMapActors.FindOrAdd(TargetKey);
		if (MapActors.Num() == 0)
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (LoadedOpaqueSM)
			{
				if (AActor* M1 = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP))
				{
					M1->Tags.Add(TEXT("RAN_EXTRA_MAP"));
					UStaticMeshComponent* C1 = NewObject<UStaticMeshComponent>(M1, TEXT("RanExtraOpaqueComp"));
					C1->SetStaticMesh(LoadedOpaqueSM);
					C1->SetCastShadow(true);
					M1->SetRootComponent(C1);
					// Reverse UE5 Right-Handed OBJ Y-flip so Left/Right matches real Direct3D RAN Client 100%!
					M1->SetActorScale3D(FVector(1.0f, -1.0f, 1.0f));
					C1->RegisterComponent();
					C1->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
					C1->SetCollisionProfileName(TEXT("BlockAll"));
					C1->RecreatePhysicsState();
					C1->MarkRenderStateDirty();
					MapActors.Add(M1);
				}
			}
			if (LoadedAlphaSM)
			{
				if (AActor* M2 = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP))
				{
					M2->Tags.Add(TEXT("RAN_EXTRA_MAP"));
					UStaticMeshComponent* C2 = NewObject<UStaticMeshComponent>(M2, TEXT("RanExtraAlphaComp"));
					C2->SetStaticMesh(LoadedAlphaSM);
					C2->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					C2->SetCastShadow(true);
					M2->SetRootComponent(C2);
					M2->SetActorScale3D(FVector(1.0f, -1.0f, 1.0f));
					C2->RegisterComponent();
					MapActors.Add(M2);
				}
			}
		}
		else
		{
			for (int32 i = 0; i < MapActors.Num(); ++i)
			{
				if (AActor* A = MapActors[i].Get())
				{
					A->SetActorHiddenInGame(false);
					if (i == 0) A->SetActorEnableCollision(true);
				}
			}
		}
	}

	ActiveStreamedMapKey = TargetKey;
	ActiveStreamedMapId = (MapMainID >= 0) ? MapMainID : 2;
	bShowingMarketGeometry = (TargetKey == TEXT("mrm_tradezone_new"));
	FRanGraphicsOptimizer::ApplyStreamedMapLumenWorkaround(
		FRanMapVisualsHelper::GetActiveOpaqueMapScaleY(this, ActiveStreamedMapKey, bIsNativeSchool) < 0.0);
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->SetActiveMapBounds(FRanMapVisualsHelper::ComputeActiveMapBounds(this));
	}

	// Re-snap any existing remote players & crows onto the newly streamed map floor
	URanNetBridgeSubsystem* NetSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	for (auto& Pair : SpawnedPlayers)
	{
		if (AActor* A = Pair.Value.Actor.Get())
		{
			const FRanRemotePlayerInfo* RP = NetSub ? NetSub->FindRemotePlayer(Pair.Key) : nullptr;
			const FVector RanP = RP ? RP->RanPos : URanNetBridgeSubsystem::UnrealPosToRanPos(Pair.Value.TargetUEPos);
			const FVector Snapped = FRanRemotePlayerManager::SnapPosToGround(this, RanP, 52.0f);
			Pair.Value.TargetUEPos = Snapped;
			A->SetActorLocation(Snapped);
		}
	}
	for (auto& Pair : SpawnedCrows)
	{
		if (AActor* A = Pair.Value.Actor.Get())
		{
			const FVector ProbeUE = !Pair.Value.LastRanPos.IsNearlyZero(0.01)
				? (URanNetBridgeSubsystem::RanPosToUnrealPos(Pair.Value.LastRanPos) + FVector(0.0, 0.0, 52.0))
				: Pair.Value.TargetUEPos;
			const FVector Snapped = RanSnapEntityToGround(World, ProbeUE, 52.0f, GetPawn());
			Pair.Value.TargetUEPos = Snapped;
			A->SetActorLocation(Snapped);
		}
	}

	// Rebuild grounded night streetlamps to match the active map geometry!
	FRanMapVisualsHelper::ClearNightLamps(this);
	ApplyLightingMood(LightingMood);
	FRanGraphicsOptimizer::OptimizeWorldActorsAndCulling(World, ActiveGraphicsQuality);
	FRanLevelEffectManager::SpawnEffectsForActiveMap(this, ActiveStreamedMapKey, ActiveGraphicsQuality);
	FRanMapPropManager::SpawnPropsForActiveMap(this, ActiveStreamedMapKey, ActiveGraphicsQuality);
	FRanVfxAudioManager::SpawnMapAmbientSoundsForActiveMap(this, ActiveStreamedMapKey, ActiveGraphicsQuality);
}

void ARanPlayerController::HandleMapChanged(int32 NewMapMainID, int32 NewMapSubID, FVector NewRanWorldPos, int32 FeedbackCode)
{
	if (FeedbackCode != 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[Warp] Gate rejected by server (code=%d)"), FeedbackCode);
		AppendChatLine(TEXT("[Warp] กรุณาเดินเข้าใกล้ประตูวาร์ปมากขึ้นเพื่อใช้งาน"));
		return;
	}

	ClearWorldEntities();
	CurrentMapMain = NewMapMainID;
	CurrentMapSub = NewMapSubID;
	SwitchMapVisualGeometry(NewMapMainID, NewMapSubID);
	const FString MapName = URanNetBridgeSubsystem::GetRanMapName(NewMapMainID, NewMapSubID);
	UE_LOG(LogTemp, Log, TEXT("[Warp] Arrived at %s (%d,%d)"), *MapName, NewMapMainID, NewMapSubID);
	AppendChatLine(FString::Printf(TEXT("[Warp] เดินทางถึงพื้นที่ %s"), *MapName));

	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->TeleportToRanPos(NewRanWorldPos);
		FRanVfxAudioManager::UpdateMapAmbientSoundCulling(this, RanChar->GetActorLocation(), ActiveGraphicsQuality, 0.0f);
		SpawnSkillVfxRing(RanChar->GetActorLocation(), FLinearColor(1.0f, 0.85f, 0.25f), 5.5f, 0.85f);
		SpawnFloatingText(RanChar->GetActorLocation(), FString::Printf(TEXT("WARP: %s"), *MapName), FColor(255, 225, 80), 34.0f);
	}

	SpawnWarpGatesForCurrentMap();
	RebuildActiveMapFoliage();
	if (LightingMood == 2)
	{
		FRanMapVisualsHelper::ClearNightLamps(this);
	}
	ApplyLightingMood(LightingMood);
	HandleStatusChanged(CurrentStatus);
	if (bLargeMapOpen && ParityWindows.IsValid())
	{
		ParityWindows->RefreshWorldMapWindow(this, true);
	}
	FRanClubEmblemManager::Get().ResetPendingRequests();
	RefreshLocalPlayerNameplate();
	PendingConfrontRequesterID = 0;
	LogStep10QaEvent(FString::Printf(TEXT("[Step10QA] EVENT MAP_CHANGED Map=(%d,%d) Feedback=%d RanPos=(%.1f,%.1f,%.1f)"),
		NewMapMainID, NewMapSubID, FeedbackCode, NewRanWorldPos.X, NewRanWorldPos.Y, NewRanWorldPos.Z));
	ShowSoftBanner(2, FString::Printf(TEXT("เดินทางถึง %s"), *MapName), TEXT("พร้อมออกผจญภัยในพื้นที่ใหม่"), 3.2f);
	PlaySoftVfx(0);
}

void ARanPlayerController::UpdateEntityMovement(TMap<int32, FSyncedEntity>& EntityMap, float DeltaTime, float MoveSpeed)
{
	for (auto& Pair : EntityMap)
	{
		FSyncedEntity& E = Pair.Value;
		AActor* Actor = E.Actor.Get();
		if (!Actor) continue;

		const FVector Cur = Actor->GetActorLocation();
		const FVector Delta = E.TargetUEPos - Cur;
		const float Dist2D = Delta.Size2D();
		const bool bMoving = (Dist2D > 12.0f);

		if (bMoving)
		{
			const float EffectiveSpeed = (E.CrowType == 0 && RemotePlayerManager.IsValid())
				? RemotePlayerManager->GetRemoteMoveSpeed(E.EntityID)
				: MoveSpeed;
			const FVector Next = FMath::VInterpConstantTo(Cur, E.TargetUEPos, DeltaTime, EffectiveSpeed);
			Actor->SetActorLocation(Next);

			const FRotator TargetYaw(0.0f, Delta.Rotation().Yaw, 0.0f);
			Actor->SetActorRotation(FMath::RInterpTo(Actor->GetActorRotation(), TargetYaw, DeltaTime, 10.0f));
		}

		// Subtle walk-bob and hit-recoil feedback for real 3D .chf static Crow models
		if (E.SkelMesh.Get() == nullptr || !E.SkelMesh->IsVisible())
		{
			const float T = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
			const float BobZ = bMoving ? (FMath::Abs(FMath::Sin(T * 8.5f + E.EntityID)) * 8.0f) : 0.0f;
			const float RecoilPitch = (E.HitFlashTimer > 0.0f) ? (-14.0f * (E.HitFlashTimer / 0.25f)) : 0.0f;
			FRotator CurR = Actor->GetActorRotation();
			CurR.Pitch = FMath::FInterpTo(CurR.Pitch, RecoilPitch, DeltaTime, 16.0f);
			Actor->SetActorRotation(CurR);
			if (bMoving && BobZ > 0.1f)
			{
				FVector P = Actor->GetActorLocation();
				P.Z = E.TargetUEPos.Z + BobZ;
				Actor->SetActorLocation(P);
			}
		}

		// Real Skeletal Animation state switching (Walk / Idle) — respect Death & active Attack/Skill animations!
		bool bActionJustFinished = false;
		if (E.ActionAnimTimer > 0.0f)
		{
			E.ActionAnimTimer = FMath::Max(0.0f, E.ActionAnimTimer - DeltaTime);
			if (E.ActionAnimTimer <= 0.0f)
			{
				bActionJustFinished = true;
			}
		}
		if (USkeletalMeshComponent* Skel = E.SkelMesh.Get(); Skel && !E.bIsDead && E.ActionAnimTimer <= 0.0f)
		{
			auto ResolveMatchedAnim = [&](bool bWantWalk) -> UAnimSequence*
			{
				if (E.CrowType == 0 && RemotePlayerManager.IsValid())
				{
					if (UAnimSequence* PcAnim = RemotePlayerManager->ResolveRemoteAnim(E.EntityID, bWantWalk ? TEXT("Walk") : TEXT("Idle")))
					{
						return PcAnim;
					}
				}
				if (USkeletalMesh* SM = Skel->GetSkeletalMeshAsset())
				{
					const FString Name = SM->GetName();
					if (Name.StartsWith(TEXT("SKM_RanPlayer_")) || Name.StartsWith(TEXT("SKM_RanChar_"))
						|| Name.StartsWith(TEXT("SKM_Crow")) || Name.StartsWith(TEXT("SKM_Npc_")))
					{
						return FRanNpcAnimHelper::LoadEntityClip(SM, bWantWalk ? TEXT("Walk") : TEXT("Idle"));
					}
				}
				return bWantWalk ? EntityWalkAnim.Get() : EntityIdleAnim.Get();
			};

			if (bMoving && (!E.bIsWalking || bActionJustFinished))
			{
				if (E.CrowType != 0)
				{
					if (FRanNpcAnimHelper::PlayEntityClip(Skel, TEXT("Walk"), true, 1.35f, E.bIsBoss ? 1.28f : 1.0f))
					{
						E.bIsWalking = true;
					}
				}
				else if (UAnimSequence* WalkSeq = ResolveMatchedAnim(true))
				{
					Skel->PlayAnimation(WalkSeq, true);
					Skel->SetPlayRate(1.35f);
					E.bIsWalking = true;
					if (RemotePlayerManager.IsValid())
					{
						RemotePlayerManager->UpdateRemoteVehicleAnim(this, E.EntityID, E.bIsWalking, false);
					}
				}
			}
			else if (!bMoving && (E.bIsWalking || bActionJustFinished))
			{
				if (E.CrowType != 0)
				{
					if (FRanNpcAnimHelper::PlayEntityClip(Skel, TEXT("Idle"), true, 1.0f, E.bIsBoss ? 1.28f : 1.0f))
					{
						E.bIsWalking = false;
					}
				}
				else if (UAnimSequence* IdleSeq = ResolveMatchedAnim(false))
				{
					Skel->PlayAnimation(IdleSeq, true);
					Skel->SetPlayRate(1.0f);
					E.bIsWalking = false;
					if (RemotePlayerManager.IsValid())
					{
						RemotePlayerManager->UpdateRemoteVehicleAnim(this, E.EntityID, E.bIsWalking, false);
					}
				}
			}
		}

		// Hit flash visual feedback (Uniform Skeletal SetOverlayMaterial + static BodyMat fallback)
		UpdateEntityHitFlash(E, DeltaTime);
	}
}

void ARanPlayerController::TriggerCombatMicroShake(float Intensity)
{
	if (!bCombatShakeEnabled || !IsInWorldGameplay() || !PlayerCameraManager)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (LastCritShakeTime > 0.0 && (Now - LastCritShakeTime) < 0.06)
	{
		return;
	}
	LastCritShakeTime = Now;

	if (!CombatShakeModifier || !IsValid(CombatShakeModifier))
	{
		CombatShakeModifier = Cast<URanCombatShakeModifier>(
			PlayerCameraManager->AddNewCameraModifier(URanCombatShakeModifier::StaticClass()));
	}
	if (CombatShakeModifier)
	{
		CombatShakeModifier->TriggerImpulse(Intensity);
	}
}

void ARanPlayerController::ApplyEntityHitFlash(FSyncedEntity& Entity, bool bCriticalHit)
{
	Entity.HitFlashTimer = 0.22f;
	Entity.HitFlashColor = bCriticalHit
		? FLinearColor(1.0f, 0.30f, 0.06f, 1.0f)
		: FLinearColor(1.0f, 0.72f, 0.56f, 1.0f);

	if (USkeletalMeshComponent* Skel = Entity.SkelMesh.Get(); Skel && Skel->IsVisible())
	{
		if (!HitFlashOverlayBaseMat)
		{
			HitFlashOverlayBaseMat = LoadObject<UMaterialInterface>(
				nullptr, TEXT("/Game/RanEffects/M_RanHitFlash_Overlay.M_RanHitFlash_Overlay"));
		}
		if (HitFlashOverlayBaseMat)
		{
			UMaterialInstanceDynamic* MID = Entity.HitFlashMID.Get();
			if (!MID || !IsValid(MID))
			{
				MID = UMaterialInstanceDynamic::Create(HitFlashOverlayBaseMat, Skel);
				Entity.HitFlashMID = MID;
			}
			if (MID)
			{
				MID->SetScalarParameterValue(TEXT("HitFlashAlpha"), 1.0f);
				MID->SetVectorParameterValue(TEXT("HitFlashColor"), Entity.HitFlashColor);
				Skel->SetOverlayMaterial(MID);
			}
		}
	}
	else if (UMaterialInstanceDynamic* Mat = Entity.BodyMat.Get())
	{
		Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.92f, 0.92f));
	}
}

void ARanPlayerController::UpdateEntityHitFlash(FSyncedEntity& Entity, float DeltaTime)
{
	if (Entity.HitFlashTimer <= 0.0f)
	{
		return;
	}
	Entity.HitFlashTimer = FMath::Max(0.0f, Entity.HitFlashTimer - DeltaTime);
	const float Alpha = FMath::Clamp(Entity.HitFlashTimer / 0.22f, 0.0f, 1.0f);

	if (USkeletalMeshComponent* Skel = Entity.SkelMesh.Get(); Skel && Skel->IsVisible())
	{
		if (Alpha > 0.0f)
		{
			if (UMaterialInstanceDynamic* MID = Entity.HitFlashMID.Get())
			{
				MID->SetScalarParameterValue(TEXT("HitFlashAlpha"), Alpha);
				Skel->SetOverlayMaterial(MID);
			}
		}
		else
		{
			if (UMaterialInstanceDynamic* MID = Entity.HitFlashMID.Get())
			{
				MID->SetScalarParameterValue(TEXT("HitFlashAlpha"), 0.0f);
			}
			Skel->SetOverlayMaterial(nullptr);
		}
	}
	else if (UMaterialInstanceDynamic* Mat = Entity.BodyMat.Get())
	{
		Mat->SetVectorParameterValue(TEXT("Color"),
			(Entity.HitFlashTimer > 0.0f) ? FLinearColor(1.0f, 0.92f, 0.92f) : Entity.BaseColor);
	}
}

void ARanPlayerController::TickM3VfxAuditHook(float DeltaTime)
{
	if (UIPhase != 2 || bM3VfxAuditDone || !FParse::Param(FCommandLine::Get(), TEXT("RanTestVfx")))
	{
		return;
	}

	M3VfxAuditTimer += DeltaTime;

	UWorld* World = GetWorld();
	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn());
	const FVector Origin = RanChar ? RanChar->GetActorLocation() : FVector(0.0, 0.0, 2550.0);
	FVector ViewDir = RanChar ? RanChar->GetActorForwardVector().GetSafeNormal2D() : FVector(1.0, 0.0, 0.0);
	if (PlayerCameraManager)
	{
		const FVector CamFwd = PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D();
		if (!CamFwd.IsNearlyZero())
		{
			ViewDir = CamFwd;
		}
	}
	const FVector TargetLoc = SelectedTargetActor.IsValid()
		? SelectedTargetActor->GetActorLocation()
		: (Origin + ViewDir * 195.0);

	if (!bM3VfxWarmupDone && M3VfxAuditTimer >= 3.15f)
	{
		bM3VfxWarmupDone = true;
		// Pre-warm all 5 impact decal materials, weapon trail, and showcase Niagara systems
		for (int32 i = 0; i < static_cast<int32>(ERanImpactDecalType::Count); ++i)
		{
			FRanVfxAudioManager::SpawnPooledImpactDecal(
				World, Origin + ViewDir * 150.0, static_cast<ERanImpactDecalType>(i), FVector(48.0f, 115.0f, 115.0f), 4.0f);
		}
		if (RanChar)
		{
			RanChar->SetWeaponVisible(true);
			if (USceneComponent* Skel = RanChar->GetMesh())
			{
				FRanVfxAudioManager::AttachOrTriggerWeaponTrail(
					Skel, FRanVfxAudioManager::GetWeaponTrailTintForClass(RanChar->GetWeaponClassIdx()), 0.85f);
			}
		}
#if WITH_EDITOR
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
#endif
	}

#if WITH_EDITOR
	if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling() && M3VfxAuditTimer < 30.0f)
	{
		Style3CliSettleTimer = FMath::Min(Style3CliSettleTimer, 3.85f);
		return;
	}
#endif
	// Fire after Step5's 3.0s audit & shader warmup, right before TickStyle3CliHooks's 4.1s -RanTestShot capture
	if (M3VfxAuditTimer < 3.92f)
	{
		return;
	}
	Style3CliSettleTimer = FMath::Max(Style3CliSettleTimer, 3.95f);
	bM3VfxAuditDone = true;

	if (RanChar)
	{
		RanChar->SetActorRotation(FRotator(0.0f, (TargetLoc - Origin).Rotation().Yaw, 0.0f));
	}

	// 1. Trigger Weapon Trail Ribbon on local character
	bool bTrailActive = false;
	if (RanChar)
	{
		RanChar->SetWeaponVisible(true);
		RanChar->TriggerAttackAnim();
		if (USceneComponent* Skel = RanChar->GetMesh())
		{
			UNiagaraComponent* TrailComp = FRanVfxAudioManager::AttachOrTriggerWeaponTrail(
				Skel, FRanVfxAudioManager::GetWeaponTrailTintForClass(RanChar->GetWeaponClassIdx()), 0.85f);
			bTrailActive = (TrailComp != nullptr) || (FRanVfxAudioManager::GetActiveWeaponTrailCount(World) > 0);
		}
	}

	// 2. Stress Capped Dynamic Skill Light Pool (6 spawns -> max 4 concurrent, 0 on Low)
	static const FLinearColor LightCols[6] = {
		FLinearColor(1.0f, 0.35f, 0.08f),
		FLinearColor(0.32f, 0.86f, 1.0f),
		FLinearColor(0.55f, 0.72f, 1.0f),
		FLinearColor(0.28f, 0.95f, 0.34f),
		FLinearColor(1.0f, 0.84f, 0.20f),
		FLinearColor(0.95f, 0.30f, 0.55f)
	};
	for (int32 i = 0; i < 6; ++i)
	{
		const float Ang = (2.0f * PI * static_cast<float>(i)) / 6.0f;
		const FVector LightPos = Origin + FVector(FMath::Cos(Ang) * 180.0f, FMath::Sin(Ang) * 180.0f, 80.0f);
		FRanVfxAudioManager::SpawnDynamicSkillLight(World, LightPos, LightCols[i], 10000.0f, 480.0f, 1.25f);
	}
	const int32 ActiveLights = FRanVfxAudioManager::GetActiveSkillLightCount(World);

	// 3. Stress Pooled Ground Impact Decals (20 spawns -> ring buffer max 16)
	for (int32 i = 0; i < 20; ++i)
	{
		const float Ang = (2.0f * PI * static_cast<float>(i)) / 16.0f;
		const FVector DecalPos = Origin + FVector(FMath::Cos(Ang) * 200.0f, FMath::Sin(Ang) * 200.0f, 30.0f);
		FRanVfxAudioManager::SpawnPooledImpactDecal(
			World,
			DecalPos,
			static_cast<ERanImpactDecalType>(i % static_cast<int32>(ERanImpactDecalType::Count)),
			FVector(48.0f, 115.0f, 115.0f),
			4.0f);
	}
	const int32 ActiveDecals = FRanVfxAudioManager::GetActiveImpactDecalCount(World);

	// 4. Verify Uniform Skeletal Hit Flash on a rigged Crow/Mob (spawn a transient rigged Crow if none exist offline)
	bool bHitFlashApplied = false;
	FSyncedEntity* FlashTarget = nullptr;
	for (auto& Pair : SpawnedCrows)
	{
		if (Pair.Value.SkelMesh.IsValid() && Pair.Value.SkelMesh->IsVisible())
		{
			FlashTarget = &Pair.Value;
			break;
		}
	}
	if (!FlashTarget && World)
	{
		double FloorZ = Origin.Z - 52.0;
		FRanRemotePlayerManager::FindWalkableFloorZ(World, TargetLoc.X, TargetLoc.Y, Origin.Z + 350.0, Origin.Z - 550.0, FloorZ, RanChar, FloorZ);
		const FVector CrowPos(TargetLoc.X, TargetLoc.Y, FloorZ + 52.0);
		UTextRenderComponent* Nameplate = nullptr;
		USkeletalMeshComponent* SkelMesh = nullptr;
		UMaterialInstanceDynamic* BodyMat = nullptr;
		if (AActor* CrowActor = SpawnStylizedHumanoid(
			CrowPos, MonsterTex.Get(), FLinearColor(0.85f, 0.22f, 0.14f),
			TEXT("M3 HitFlash Audit Mob"), FColor(255, 180, 60), TEXT("CROW_992001"), 1.0f, false,
			Nameplate, SkelMesh, BodyMat))
		{
			CrowActor->SetActorRotation(FRotator(0.0f, (Origin - CrowPos).Rotation().Yaw, 0.0f));
			if (UGameInstance* GI = GetGameInstance())
			{
				if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
				{
					FRanNpcAnimHelper::ApplyRiggedCrowOrNpcVisual(Net, 0, 0, TEXT(""), SkelMesh, CrowActor, 1.0f);
				}
			}
			FSyncedEntity E;
			E.Actor = CrowActor;
			E.Nameplate = Nameplate;
			E.SkelMesh = SkelMesh;
			E.BodyMat = BodyMat;
			E.TargetUEPos = CrowPos;
			E.DisplayName = TEXT("M3 HitFlash Audit Mob");
			E.CrowType = 2;
			E.EntityID = 992001;
			E.NowHP = 1000;
			E.MaxHP = 1000;
			SpawnedCrows.Add(992001, E);
			FlashTarget = SpawnedCrows.Find(992001);
		}
	}
	if (FlashTarget)
	{
		ApplyEntityHitFlash(*FlashTarget, true);
		if (USkeletalMeshComponent* Skel = FlashTarget->SkelMesh.Get())
		{
			bHitFlashApplied = (Skel->GetOverlayMaterial() != nullptr);
		}
	}

	// 5. Verify Crit Micro Camera Shake (gated by bCombatShakeEnabled) & showcase multi-layer Niagara bursts for screenshot
	FRanVfxAudioManager::SpawnSkillNiagara(this, ERanVfxArchetype::SwordWave, TargetLoc + FVector(0.0, 0.0, 42.0), (TargetLoc - Origin).Rotation(), FLinearColor(1.0f, 0.84f, 0.20f), 1.35f);
	FRanVfxAudioManager::SpawnSkillNiagara(this, ERanVfxArchetype::Fire, TargetLoc + FVector(-45.0, 45.0, 32.0), FRotator::ZeroRotator, FLinearColor(1.0f, 0.34f, 0.06f), 1.25f);
	FRanVfxAudioManager::SpawnSkillNiagara(this, ERanVfxArchetype::Lightning, TargetLoc + FVector(45.0, -45.0, 48.0), FRotator::ZeroRotator, FLinearColor(0.55f, 0.72f, 1.0f), 1.25f);
	FRanVfxAudioManager::SpawnHitSpark(this, TargetLoc, true);
	const bool bCritShakeTriggered = bCombatShakeEnabled;
	FRanVfxAudioManager::TriggerCritCameraShake(this, 1.0f);

	const FString M3Line = FString::Printf(
		TEXT("[M3VfxAudit] TrailActive=%d ActiveTrails=%d SkillLights=%d/%d ImpactDecals=%d/%d HitFlashApplied=%d CritShakeTriggered=%d CombatShakeEnabled=%d"),
		bTrailActive ? 1 : 0,
		FRanVfxAudioManager::GetActiveWeaponTrailCount(World),
		ActiveLights, FRanVfxAudioManager::MaxConcurrentSkillLights,
		ActiveDecals, FRanVfxAudioManager::MaxPooledImpactDecals,
		bHitFlashApplied ? 1 : 0,
		bCritShakeTriggered ? 1 : 0,
		bCombatShakeEnabled ? 1 : 0);
	UE_LOG(LogTemp, Display, TEXT("%s"), *M3Line);
	AppendChatLine(M3Line, 6);
	FFileHelper::SaveStringArrayToFile({ M3Line }, *(FPaths::ProjectSavedDir() / TEXT("Logs/RanM3VfxAudit.txt")));
}

UTexture2D* ARanPlayerController::LoadOrGetPinnedRankTexture(const FString& AssetPath)
{
	if (AssetPath.IsEmpty())
	{
		return nullptr;
	}
	if (TStrongObjectPtr<UTexture2D>* Found = PinnedRankTextures.Find(AssetPath))
	{
		if (Found->IsValid())
		{
			return Found->Get();
		}
	}
	UTexture2D* Tex = nullptr;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Tex = Net->LoadOrGetCachedRankTexture(AssetPath);
		}
	}
	if (!Tex)
	{
		Tex = LoadObject<UTexture2D>(nullptr, *AssetPath);
	}
	if (Tex)
	{
		PinnedRankTextures.Add(AssetPath, TStrongObjectPtr<UTexture2D>(Tex));
	}
	return Tex;
}

void ARanPlayerController::UpdateCharacterRankDisplay(int32 OverrideMMR)
{
	const int32 EffectiveMMR = (OverrideMMR >= 0) ? OverrideMMR : LocalCharProfile.MMR;
	int32 RankIdx = 0;
	FString RankName = TEXT("Beginner");
	FString BadgePath = FRanCharacterAppearance::ResolveRankBadgePath(0);

	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			Net->GetRankInfoForMMR(EffectiveMMR, RankIdx, RankName, BadgePath);
		}
	}

	UTexture2D* BadgeTex = LoadOrGetPinnedRankTexture(BadgePath);
	if (!BadgeTex)
	{
		BadgeTex = LoadOrGetPinnedRankTexture(FRanCharacterAppearance::GetRankGuiMmrIconPath());
	}

	if (CharRankBadgeImage.IsValid())
	{
		if (BadgeTex)
		{
			if (!CharRankBadgeBrush.IsValid())
			{
				CharRankBadgeBrush = MakeShareable(new FSlateBrush());
			}
			CharRankBadgeBrush->SetResourceObject(BadgeTex);
			CharRankBadgeBrush->ImageSize = FVector2D(20.0f, 20.0f);
			CharRankBadgeBrush->DrawAs = ESlateBrushDrawType::Image;
			CharRankBadgeImage->SetImage(CharRankBadgeBrush.Get());
			CharRankBadgeImage->SetVisibility(EVisibility::Visible);
		}
		else
		{
			CharRankBadgeImage->SetVisibility(EVisibility::Collapsed);
		}
	}

	if (CharRankTitleTextBlock.IsValid())
	{
		CharRankTitleTextBlock->SetText(FText::FromString(FString::Printf(TEXT("%s  •  MMR: %d"), *RankName, EffectiveMMR)));
	}
}

void ARanPlayerController::TickPhaseCAuditHooks(float DeltaTime)
{
	if (UIPhase != 2 || bPhaseCAuditCompleted)
	{
		return;
	}

	const bool bTestLevelEff = FParse::Param(FCommandLine::Get(), TEXT("RanTestLevelEffects"));
	const bool bTestAnims = FParse::Param(FCommandLine::Get(), TEXT("RanTestAnims"));
	const bool bTestRanks = FParse::Param(FCommandLine::Get(), TEXT("RanTestRanks"));
	const bool bTestSfx = FParse::Param(FCommandLine::Get(), TEXT("RanTestSfx"));
	const bool bTestCpsCov = FParse::Param(FCommandLine::Get(), TEXT("RanTestCpsCoverage"));
	const bool bTestMapProps = FParse::Param(FCommandLine::Get(), TEXT("RanTestMapProps"));
	if (!bTestLevelEff && !bTestAnims && !bTestRanks && !bTestSfx && !bTestCpsCov && !bTestMapProps)
	{
		return;
	}

	PhaseCAuditTimer += DeltaTime;
	if (PhaseCAuditTimer < 1.8f)
	{
		return;
	}
	bPhaseCAuditCompleted = true;

	UGameInstance* GI = GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn());
	TArray<FString> AuditLines;
	TArray<FString> PhaseDAuditLines;

	if (bTestLevelEff)
	{
		const FString ActiveStem = ActiveStreamedMapKey.IsEmpty() ? TEXT("w_school_01") : ActiveStreamedMapKey;
		FRanLevelEffectManager::SpawnEffectsForActiveMap(this, ActiveStem, ActiveGraphicsQuality);
		if (RanChar)
		{
			FRanLevelEffectManager::UpdateEffectBudgetAndDistanceCulling(this, RanChar->GetActorLocation(), ActiveGraphicsQuality);
		}
		int32 Spawned = 0, Culled = 0, ActiveLights = 0;
		FRanLevelEffectManager::GetLastAuditStats(Spawned, Culled, ActiveLights);
		if (Spawned == 0 && Culled > 0 && RanChar && Net && !Net->IsConnected())
		{
			const TArray<FRanMapEffectPlacement> MapEffs = Net->GetMapEffectsForStem(ActiveStem);
			if (MapEffs.Num() > 0)
			{
				FVector TargetUE = URanNetBridgeSubsystem::RanPosToUnrealPos(FVector(MapEffs[0].RanX, MapEffs[0].RanY, MapEffs[0].RanZ));
				if (FRanMapVisualsHelper::ShouldFlipActiveMapY(this))
				{
					TargetUE.Y = -TargetUE.Y;
				}
				FVector MoveLoc = TargetUE + FVector(-260.0, 0.0, 90.0);
				double FloorZ = TargetUE.Z;
				if (FRanRemotePlayerManager::FindWalkableFloorZ(GetWorld(), MoveLoc.X, MoveLoc.Y, TargetUE.Z + 600.0, TargetUE.Z - 600.0, TargetUE.Z, RanChar, FloorZ))
				{
					MoveLoc.Z = FloorZ + 52.0;
				}
				RanChar->SetActorLocation(MoveLoc);
				RanChar->SetActorRotation(FRotator(0.0, (TargetUE - MoveLoc).Rotation().Yaw, 0.0));
				FRanLevelEffectManager::UpdateEffectBudgetAndDistanceCulling(this, RanChar->GetActorLocation(), ActiveGraphicsQuality);
				FRanLevelEffectManager::GetLastAuditStats(Spawned, Culled, ActiveLights);
			}
		}
		int32 MissingTex = 0, MissingMat = 0;
		FRanLevelEffectManager::GetLastAuditDetail(MissingTex, MissingMat);
		const int32 MapDefs = Net ? Net->GetMapEffectsForStem(ActiveStem).Num() : 0;
		const FString Line = FString::Printf(
			TEXT("[PhaseC][LevelEff] WldStem=%s MapDefs=%d Spawned=%d Culled=%d ActiveLights=%d MissingTex=%d MissingMat=%d Quality=%d"),
			*ActiveStem, MapDefs, Spawned, Culled, ActiveLights, MissingTex, MissingMat, ActiveGraphicsQuality);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
		AuditLines.Add(Line);
	}

	if (bTestAnims)
	{
		FString AnimSummary;
		int32 MaleClipCount = 0;
		int32 FemaleClipCount = 0;
		bool bWingsOnSpine2 = false;
		bool bEmotesOk = false;
		FString WingsSocket = TEXT("NONE");
		if (RanChar)
		{
			RanChar->AuditExpandedAnims(AnimSummary, MaleClipCount, FemaleClipCount, bWingsOnSpine2);
			TArray<UStaticMeshComponent*> StaticComps;
			RanChar->GetComponents<UStaticMeshComponent>(StaticComps);
			for (UStaticMeshComponent* SMC : StaticComps)
			{
				if (SMC && SMC->GetAttachSocketName() == TEXT("Bip01_Spine2"))
				{
					WingsSocket = TEXT("Bip01_Spine2");
					break;
				}
			}
			if (WingsSocket == TEXT("NONE") && bWingsOnSpine2)
			{
				WingsSocket = TEXT("Bip01_Spine2");
			}
			const bool bRest = RanChar->PlayEmoteAnim(TEXT("rest"));
			const bool bWave = RanChar->PlayEmoteAnim(TEXT("wave"));
			const bool bDance = RanChar->PlayEmoteAnim(TEXT("dance"));
			RanChar->TriggerHitRecoilAnim();
			RanChar->TriggerSkillAnimVariant(1, 0);
			bEmotesOk = (bRest && bWave && bDance);
		}
		int32 TotalMapped = 0;
		int32 IdleResolved = 0;
		FString CrowSummary;
		FRanNpcAnimHelper::AuditCrowRigCoverage(Net, TotalMapped, IdleResolved, CrowSummary);
		const FString Line = FString::Printf(
			TEXT("[PhaseC][Anims] MaleClips=%d FemaleClips=%d WingsSocket=%s EmoteTest=%d CrowRigAssetMap=%d IdleResolved=%d"),
			MaleClipCount, FemaleClipCount, *WingsSocket, bEmotesOk ? 1 : 0, TotalMapped, IdleResolved);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
		AuditLines.Add(Line);
	}

	if (bTestRanks)
	{
		int32 LoadedRankTextures = 0;
		for (int32 r = 0; r < 10; ++r)
		{
			if (LoadOrGetPinnedRankTexture(FRanCharacterAppearance::ResolveRankBadgePath(r)))
			{
				++LoadedRankTextures;
			}
		}
		if (LoadOrGetPinnedRankTexture(FRanCharacterAppearance::GetRankGuiMmrIconPath()))
		{
			++LoadedRankTextures;
		}
		const int32 FailedRanks = 11 - LoadedRankTextures;
		const int32 Idx0 = Net ? Net->GetRankIndexFromMMR(0) : -1;
		const int32 Idx3000 = Net ? Net->GetRankIndexFromMMR(3000) : -1;
		const int32 Idx20000 = Net ? Net->GetRankIndexFromMMR(20000) : -1;
		const bool bConnectedLive = (Net && Net->IsConnected());
		if (!bConnectedLive && LocalCharProfile.MMR <= 0)
		{
			LocalCharProfile.MMR = 12500;
		}
		LocalCharProfile.bRankName = true;
		LocalCharProfile.bRankMark = true;
		bCharacterOpen = true;
		RefreshCharacterUI();
		RefreshLocalPlayerNameplate();
		RefreshUIState();

		int32 BracketedNameplate = 0;
		if (RanChar)
		{
			TArray<UWidgetComponent*> WidgetComps;
			RanChar->GetComponents<UWidgetComponent>(WidgetComps);
			TFunction<void(const TSharedPtr<SWidget>&)> ScanSlateBrackets = [&](const TSharedPtr<SWidget>& W)
			{
				if (!W.IsValid()) return;
				if (W->GetTypeAsString() == TEXT("STextBlock"))
				{
					const FString Txt = StaticCastSharedPtr<STextBlock>(W)->GetText().ToString();
					if (Txt.Contains(TEXT("[")) || Txt.Contains(TEXT("]")))
					{
						++BracketedNameplate;
					}
				}
				if (FChildren* Kids = W->GetChildren())
				{
					for (int32 i = 0; i < Kids->Num(); ++i)
					{
						ScanSlateBrackets(Kids->GetChildAt(i));
					}
				}
			};
			for (UWidgetComponent* WC : WidgetComps)
			{
				if (WC)
				{
					ScanSlateBrackets(WC->GetSlateWidget());
				}
			}
		}

		const FString Line = FString::Printf(
			TEXT("[PhaseC][Ranks] RankTextures=%d Failed=%d Idx0=%d Idx3000=%d Idx20000=%d CharRankOpen=%d BracketedNameplate=%d MMR=%d"),
			LoadedRankTextures, FailedRanks, Idx0, Idx3000, Idx20000, bCharacterOpen ? 1 : 0, BracketedNameplate, LocalCharProfile.MMR);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
		AuditLines.Add(Line);
	}

	if (bTestSfx)
	{
		const int32 DirectLoaded = FRanVfxAudioManager::AuditAndLogSfxBank(this);
		const int32 CachedTotal = FRanVfxAudioManager::GetLoadedSfxCount(this);
		int32 FailedSfx = 0;
		if (Net)
		{
			for (const auto& Pair : Net->GetAudioRegistryMap())
			{
				if (Pair.Key.StartsWith(TEXT("bgm_")))
				{
					continue;
				}
				if (Pair.Value.IsEmpty() || LoadObject<USoundWave>(nullptr, *Pair.Value) == nullptr)
				{
					++FailedSfx;
				}
			}
		}
		const FString Line = FString::Printf(
			TEXT("[PhaseC][SFX] DirectLoaded=%d CachedTotal=%d Failed=%d"),
			DirectLoaded, CachedTotal, FailedSfx);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
		AuditLines.Add(Line);
	}

	if (bTestCpsCov)
	{
		FString CpsSummary;
		int32 TotalRows = 0, MappedRows = 0, FailedSamples = 0;
		if (Net)
		{
			Net->AuditItemCpsCoverage(CpsSummary, TotalRows, MappedRows, FailedSamples);
		}
		auto ParseCatPair = [&CpsSummary](const TCHAR* Prefix, int32& OutMapped, int32& OutTotal)
		{
			OutMapped = 0;
			OutTotal = 0;
			const int32 Pos = CpsSummary.Find(Prefix, ESearchCase::CaseSensitive);
			if (Pos != INDEX_NONE)
			{
				const FString Tail = CpsSummary.Mid(Pos + FCString::Strlen(Prefix));
				FString MappedStr, RestStr;
				if (Tail.Split(TEXT("/"), &MappedStr, &RestStr))
				{
					OutMapped = FCString::Atoi(*MappedStr);
					OutTotal = FCString::Atoi(*RestStr);
				}
			}
		};
		int32 BodyMapped = 0, BodyTotal = 0, HeadMapped = 0, HeadTotal = 0;
		int32 WeaponMapped = 0, WeaponTotal = 0, WingMapped = 0, WingTotal = 0;
		int32 VehicleMapped = 0, VehicleTotal = 0;
		ParseCatPair(TEXT("BODY="), BodyMapped, BodyTotal);
		ParseCatPair(TEXT("HEAD="), HeadMapped, HeadTotal);
		ParseCatPair(TEXT("WEAPON="), WeaponMapped, WeaponTotal);
		ParseCatPair(TEXT("WING="), WingMapped, WingTotal);
		ParseCatPair(TEXT("VEHICLE="), VehicleMapped, VehicleTotal);

		const FString Line = FString::Printf(
			TEXT("[PhaseD][CpsCoverage] TotalRows=%d MappedRows=%d BodyTotal=%d BodyMapped=%d HeadTotal=%d HeadMapped=%d WeaponTotal=%d WeaponMapped=%d WingTotal=%d WingMapped=%d VehicleTotal=%d VehicleMapped=%d Failed=%d"),
			TotalRows, MappedRows,
			BodyTotal, BodyMapped,
			HeadTotal, HeadMapped,
			WeaponTotal, WeaponMapped,
			WingTotal, WingMapped,
			VehicleTotal, VehicleMapped,
			FailedSamples);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
		UE_LOG(LogTemp, Display, TEXT("[PhaseD][CpsCoverageDetail] %s"), *CpsSummary);
		PhaseDAuditLines.Add(Line);
	}

	if (bTestMapProps)
	{
		const FString ActiveStem = ActiveStreamedMapKey.IsEmpty() ? TEXT("w_school_01") : ActiveStreamedMapKey;
		int32 UniqueMeshes = 0, Instances = 0, MissingAssets = 0;
		FRanMapPropManager::GetLastAuditStats(UniqueMeshes, Instances, MissingAssets);
		if (UniqueMeshes == 0 && Instances == 0 && MissingAssets == 0)
		{
			FRanMapPropManager::SpawnPropsForActiveMap(this, ActiveStem, ActiveGraphicsQuality);
			FRanMapPropManager::GetLastAuditStats(UniqueMeshes, Instances, MissingAssets);
		}
		const FString Line = FString::Printf(
			TEXT("[PhaseD][MapProps] WldStem=%s UniqueMeshes=%d Instances=%d MissingAssets=%d Quality=%d"),
			*ActiveStem, UniqueMeshes, Instances, MissingAssets, ActiveGraphicsQuality);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
		PhaseDAuditLines.Add(Line);
	}

	if (AuditLines.Num() > 0)
	{
		const FString AuditLogPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanPhaseCAudit.txt"));
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(AuditLogPath), true);
		FFileHelper::SaveStringArrayToFile(AuditLines, *AuditLogPath);
	}
	if (PhaseDAuditLines.Num() > 0)
	{
		const FString PhaseDLogPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanPhaseDAudit.txt"));
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(PhaseDLogPath), true);
		FFileHelper::SaveStringArrayToFile(PhaseDAuditLines, *PhaseDLogPath);
	}
}

void ARanPlayerController::TickPhaseEAuditHooks(float DeltaTime)
{
	if (UIPhase != 2 || bPhaseEAuditCompleted)
	{
		return;
	}
	if (!FParse::Param(FCommandLine::Get(), TEXT("RanTestPhaseE")))
	{
		return;
	}

	PhaseEAuditTimer += DeltaTime;
	if (PhaseEAuditTimer < 1.8f)
	{
		return;
	}
	bPhaseEAuditCompleted = true;

	UGameInstance* GI = GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	TArray<FString> PhaseELines;

	// 1. Registries audit
	const int32 SkillEffectsCnt = Net ? Net->GetSkillEffectsCount() : 0;
	const int32 EffectCharCnt = Net ? Net->GetEffectCharCount() : 0;
	const int32 AnimCfgCnt = Net ? Net->GetAnimCfgCount() : 0;
	const int32 StrikesCnt = Net ? Net->GetAnimCfgStrikeCount() : 0;
	const int32 SoundTrigsCnt = Net ? Net->GetAnimCfgSoundCount() : 0;
	const int32 ExpRowsCnt = Net ? Net->GetExpTableCount() : 0;
	const int32 SetOptionsCnt = Net ? Net->GetSetOptionCount() : 0;
	const int32 TransportCnt = Net ? Net->GetTransportStopCount() : 0;
	const int32 AudioCnt = Net ? Net->GetAudioRegistryCount() : 0;
	const FString RegLine = FString::Printf(
		TEXT("[PhaseE] Registries SkillEffects=%d EffectChar=%d AnimCfg=%d Strikes=%d SoundTrigs=%d ExpRows=%d SetOptions=%d Transport=%d Audio=%d"),
		SkillEffectsCnt, EffectCharCnt, AnimCfgCnt, StrikesCnt, SoundTrigsCnt, ExpRowsCnt, SetOptionsCnt, TransportCnt, AudioCnt);
	UE_LOG(LogTemp, Display, TEXT("%s"), *RegLine);
	PhaseELines.Add(RegLine);

	// 2. SfxBank audit
	const int32 DirectLoaded = FRanVfxAudioManager::AuditAndLogSfxBank(this);
	int32 MissingCritical = 0;
	static const TCHAR* CriticalSfxKeys[] = {
		TEXT("SFX_Ran_Click"),
		TEXT("SFX_Ran_Sword_Cast"),
		TEXT("SFX_Ran_Magic_Cast_01"),
		TEXT("SFX_Ran_LevelUp"),
		TEXT("SFX_Ran_Warp"),
		TEXT("SFX_Ran_Coin"),
		TEXT("SFX_Ran_Loot"),
		TEXT("SFX_Ran_Bow_Cast"),
		TEXT("SFX_Ran_Gun"),
		TEXT("SFX_Ran_Quest_Accept")
	};
	for (const TCHAR* Key : CriticalSfxKeys)
	{
		if (FRanVfxAudioManager::ResolveSoundWave(this, Key) == nullptr)
		{
			++MissingCritical;
		}
	}
	if (Net)
	{
		int32 WavSampled = 0;
		for (const auto& Pair : Net->GetAudioRegistryMap())
		{
			if (Pair.Key.StartsWith(TEXT("bgm_"))) continue;
			if (FRanVfxAudioManager::ResolveSoundWave(this, Pair.Key) == nullptr)
			{
				++MissingCritical;
			}
			if (++WavSampled >= 16) break;
		}
	}
	const FString SfxLine = FString::Printf(TEXT("[PhaseE] SfxBank Loaded=%d MissingCritical=%d"), DirectLoaded, MissingCritical);
	UE_LOG(LogTemp, Display, TEXT("%s"), *SfxLine);
	PhaseELines.Add(SfxLine);

	// 3. SkillVfx audit (representative skill (0,0) in Low & Epic tiers)
	int32 EgpLayerCount = 0;
	if (Net)
	{
		FRanSkillEffectsEntry SkFx;
		if (Net->GetSkillEffectsEntry(0, 0, SkFx))
		{
			auto AccumSlotLayers = [&Net, &EgpLayerCount](const FRanSkillEffectSlot& Slot, const FString& FallbackRaw = FString())
			{
				FString Stem = Slot.GetStemForElement(0);
				if (Stem.IsEmpty() && !FallbackRaw.IsEmpty())
				{
					Stem = FPaths::GetBaseFilename(FallbackRaw);
				}
				if (!Stem.IsEmpty())
				{
					EgpLayerCount += Net->GetEffectEgpLayers(Stem).Num();
				}
			};
			AccumSlotLayers(SkFx.TargSlot, SkFx.TargEgp);
			AccumSlotLayers(SkFx.SelfBodySlot, SkFx.SelfBodyEgp);
			AccumSlotLayers(SkFx.HoldoutSlot, SkFx.HoldoutEgp);
			for (const FRanSkillEffectSlot& Z : SkFx.SelfZones) AccumSlotLayers(Z);
			for (const FRanSkillEffectSlot& Z : SkFx.TargZones) AccumSlotLayers(Z);
			for (const FRanSkillEffectSlot& B : SkFx.TargBodies) AccumSlotLayers(B);
		}
	}
	const FVector Origin = GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
	const FVector TargetLoc = Origin + (GetPawn() ? GetPawn()->GetActorForwardVector() * 240.0 : FVector(240.0, 0.0, 0.0));
	const int32 SavedQuality = ActiveGraphicsQuality;
	ActiveGraphicsQuality = 0;
	FRanVfxAudioManager::TriggerSkillVfxForSkill(this, 0, 0, Origin, TargetLoc);
	ActiveGraphicsQuality = 2;
	FRanVfxAudioManager::TriggerSkillVfxForSkill(this, 0, 0, Origin, TargetLoc);
	ActiveGraphicsQuality = SavedQuality;
	const FString VfxLine = FString::Printf(TEXT("[PhaseE] SkillVfx Skill=(0,0) EgpLayers=%d"), EgpLayerCount);
	UE_LOG(LogTemp, Display, TEXT("%s"), *VfxLine);
	PhaseELines.Add(VfxLine);

	// 4. ExpSync audit
	if (LocalCharProfile.Level <= 0)
	{
		LocalCharProfile.Level = 1;
	}
	const bool bIs2nd = (LocalCharProfile.ClassFlags & 0x0030) != 0;
	int64 AuditExpMax = Net ? Net->GetLocalExpMax() : LocalCharProfile.ExpMax;
	if (Net)
	{
		const int64 TableExpMax = Net->GetExpMaxForLevel(FMath::Max(1, LocalCharProfile.Level), bIs2nd);
		if (!Net->IsConnected() || AuditExpMax <= 0 || (AuditExpMax == 100 && TableExpMax > 100))
		{
			if (TableExpMax > 0)
			{
				AuditExpMax = TableExpMax;
			}
		}
	}
	if (LocalExp <= 0 && AuditExpMax > 0)
	{
		LocalExp = AuditExpMax / 4;
	}
	RefreshVitalsHUD();
	const double AuditPct = (AuditExpMax > 0)
		? FMath::Clamp(static_cast<double>(LocalExp) / static_cast<double>(AuditExpMax), 0.0, 1.0) * 100.0
		: 0.0;
	const FString ExpLine = FString::Printf(
		TEXT("[PhaseE] ExpSync Level=%d Is2nd=%d ExpNow=%lld ExpMax=%lld Pct=%.2f BarPct=%.4f"),
		LocalCharProfile.Level, bIs2nd ? 1 : 0, LocalExp, AuditExpMax, AuditPct, LastExpBarPercent);
	UE_LOG(LogTemp, Display, TEXT("%s"), *ExpLine);
	PhaseELines.Add(ExpLine);

	// 5. SetOption audit
	FRanSetOptionEntry Set1;
	const bool bHasSet1 = Net && Net->GetSetOption(1, Set1);
	int32 TooltipLen = 0;
	if (ParityWindows.IsValid())
	{
		ParityWindows->BuildSetOptionTooltipAuditText(this, 1, TooltipLen);
	}
	const FString SetLine = FString::Printf(
		TEXT("[PhaseE] SetOption ID=1 Name=%s Stages=%d TooltipLen=%d"),
		bHasSet1 && !Set1.SetName.IsEmpty() ? *Set1.SetName : TEXT("(missing)"),
		bHasSet1 ? Set1.Stages.Num() : 0,
		TooltipLen);
	UE_LOG(LogTemp, Display, TEXT("%s"), *SetLine);
	PhaseELines.Add(SetLine);

	// 6. Transport audit (+ optional UI window open for screenshot QA)
	const TArray<FRanTransportStop> BusStops = Net ? Net->GetBusStopsForSource(TEXT("busstation.ini")) : TArray<FRanTransportStop>();
	const TArray<FRanTransportStop> TaxiStops = Net ? Net->GetTaxiStops() : TArray<FRanTransportStop>();
	const int64 BasicCharge = Net ? Net->GetTaxiBasicCharge() : 8000;
	const FString TransportLine = FString::Printf(
		TEXT("[PhaseE] Transport BusStops=%d TaxiStops=%d BasicCharge=%lld"),
		BusStops.Num(), TaxiStops.Num(), BasicCharge);
	UE_LOG(LogTemp, Display, TEXT("%s"), *TransportLine);
	PhaseELines.Add(TransportLine);

	FString PhaseEWin;
	if (FParse::Value(FCommandLine::Get(), TEXT("RanTestPhaseEWindow="), PhaseEWin))
	{
		PhaseEWin = PhaseEWin.TrimStartAndEnd().ToLower();
		if (ParityWindows.IsValid())
		{
			if (PhaseEWin == TEXT("bus"))
			{
				ParityWindows->OpenBusWindowForNpc(this, TEXT(""), 1, TEXT("busstation.ini"));
			}
			else if (PhaseEWin == TEXT("taxi"))
			{
				ParityWindows->OpenTaxiWindow(this, 0, 0);
			}
			else if (PhaseEWin == TEXT("tooltip"))
			{
				bInventoryOpen = true;
				if (LocalInventory.Num() == 0)
				{
					FRanInvenItemInfo DemoSetItem;
					DemoSetItem.MainID = 0;
					DemoSetItem.SubID = 0;
					DemoSetItem.PosX = 0;
					DemoSetItem.PosY = 0;
					DemoSetItem.TurnNum = 1;
					DemoSetItem.SetItemID = 1;
					LocalInventory.Add(DemoSetItem);
				}
				RefreshInventoryUI();
				RefreshUIState();
			}
		}
	}

	const FString PhaseELogPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanPhaseEAudit.txt"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(PhaseELogPath), true);
	FFileHelper::SaveStringArrayToFile(PhaseELines, *PhaseELogPath);

	FString ShotArg;
	const bool bHasShot = FParse::Value(FCommandLine::Get(), TEXT("RanTestShot="), ShotArg) && !ShotArg.TrimStartAndEnd().IsEmpty();
	if (!bHasShot && !bAutoTestMode && !FParse::Param(FCommandLine::Get(), TEXT("RanTestStep10")))
	{
		FGenericPlatformMisc::RequestExit(false);
	}
}

void ARanPlayerController::TickPhaseFAuditHooks(float DeltaTime)
{
	if (UIPhase != 2 || bPhaseFAuditCompleted)
	{
		return;
	}
	if (!FParse::Param(FCommandLine::Get(), TEXT("RanTestPhaseF")))
	{
		return;
	}

	PhaseFAuditTimer += DeltaTime;
	if (PhaseFAuditTimer < 1.8f)
	{
		return;
	}
	bPhaseFAuditCompleted = true;

	UGameInstance* GI = GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn());
	const FString ActiveStem = ActiveStreamedMapKey.IsEmpty() ? TEXT("w_school_01") : ActiveStreamedMapKey;

	// Ensure ambient sounds for the active/requested -RanTestMapStem are spawned & culled once before stats capture
	int32 AmbDefs = 0, AmbActive = 0, AmbCulled = 0, AmbMissingWav = 0;
	FRanVfxAudioManager::GetLastAmbientSoundAuditStats(AmbDefs, AmbActive, AmbCulled, AmbMissingWav);
	if (AmbDefs == 0 && AmbActive == 0 && AmbCulled == 0 && AmbMissingWav == 0)
	{
		FRanVfxAudioManager::SpawnMapAmbientSoundsForActiveMap(this, ActiveStem, ActiveGraphicsQuality);
	}
	const FVector ViewerLoc = RanChar ? RanChar->GetActorLocation() : FVector::ZeroVector;
	FRanVfxAudioManager::UpdateMapAmbientSoundCulling(this, ViewerLoc, ActiveGraphicsQuality, 0.0f);
	FRanVfxAudioManager::GetLastAmbientSoundAuditStats(AmbDefs, AmbActive, AmbCulled, AmbMissingWav);

	TArray<FString> PhaseFLines;

	int32 ItemCpsTotal = 0, ItemCpsMapped = 0, AttBones = 0, AnimClips = 0, MapSounds = 0, CrowTotal = 0, CrowRigged = 0;
	if (Net)
	{
		Net->AuditPhaseFCoverage(ItemCpsTotal, ItemCpsMapped, AttBones, AnimClips, MapSounds, CrowTotal, CrowRigged);
	}
	const FString CoverageLine = FString::Printf(
		TEXT("[PhaseF] Coverage ItemCpsTotal=%d ItemCpsMapped=%d AttBones=%d AnimClips=%d MapSounds=%d CrowTotal=%d CrowRigged=%d"),
		ItemCpsTotal, ItemCpsMapped, AttBones, AnimClips, MapSounds, CrowTotal, CrowRigged);
	UE_LOG(LogTemp, Display, TEXT("%s"), *CoverageLine);
	PhaseFLines.Add(CoverageLine);

	int32 AudTotal = 0, AudRigged = 0, AudStaticProp = 0, AudMissingSlim = 0, AudIdleResolved = 0;
	FString CrowSummary;
	FRanNpcAnimHelper::AuditCrowRigCoverageDetailed(Net, AudTotal, AudRigged, AudStaticProp, AudMissingSlim, AudIdleResolved, CrowSummary);
	const FString CrowAuditLine = FString::Printf(
		TEXT("[PhaseF] CrowAudit Total=%d Rigged=%d StaticProp=%d MissingSlim=%d"),
		AudTotal, AudRigged, AudStaticProp, AudMissingSlim);
	UE_LOG(LogTemp, Display, TEXT("%s"), *CrowAuditLine);
	PhaseFLines.Add(CrowAuditLine);

	const FString AmbientLine = FString::Printf(
		TEXT("[PhaseF] AmbientSounds WldStem=%s MapDefs=%d ActiveVoices=%d Culled=%d MissingWav=%d"),
		*ActiveStem, AmbDefs, AmbActive, AmbCulled, AmbMissingWav);
	UE_LOG(LogTemp, Display, TEXT("%s"), *AmbientLine);
	PhaseFLines.Add(AmbientLine);

	const FString PhaseFLogPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanPhaseFAudit.txt"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(PhaseFLogPath), true);
	FFileHelper::SaveStringArrayToFile(PhaseFLines, *PhaseFLogPath);

	FString ShotArg;
	const bool bHasShot = FParse::Value(FCommandLine::Get(), TEXT("RanTestShot="), ShotArg) && !ShotArg.TrimStartAndEnd().IsEmpty();
	if (!bHasShot && !bAutoTestMode && !FParse::Param(FCommandLine::Get(), TEXT("RanTestStep10")))
	{
		FGenericPlatformMisc::RequestExit(false);
	}
}

void ARanPlayerController::UpdateBillboardsAndLoot(float DeltaTime)
{
	if (!PlayerCameraManager) return;
	const FVector CamLoc = PlayerCameraManager->GetCameraLocation();

	auto FaceCamera = [&CamLoc](UTextRenderComponent* Label)
	{
		if (!Label) return;
		const FRotator LookRot = UKismetMathLibrary::FindLookAtRotation(Label->GetComponentLocation(), CamLoc);
		Label->SetWorldRotation(LookRot);
	};

	for (auto& Pair : SpawnedCrows) FaceCamera(Pair.Value.Nameplate.Get());
	for (auto& Pair : SpawnedPlayers) FaceCamera(Pair.Value.Nameplate.Get());

	auto FaceLootLabels = [&](TMap<int32, FDroppedLoot>& Map)
	{
		for (auto& Pair : Map)
		{
			FaceCamera(Pair.Value.Nameplate.Get());
		}
	};
	FaceLootLabels(SpawnedItems);
	FaceLootLabels(SpawnedMoney);

	for (FWarpGatePortal& G : SpawnedWarpGates)
	{
		if (AActor* A = G.Actor.Get())
		{
			A->AddActorLocalRotation(FRotator(0.0f, 35.0f * DeltaTime, 0.0f));
		}
		FaceCamera(G.Label.Get());
	}
	UpdateWarpGateCulling();
}

void ARanPlayerController::UpdateFloatingDamage(float DeltaTime)
{
	const FVector CamLoc = PlayerCameraManager ? PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	for (int32 i = FloatingDamages.Num() - 1; i >= 0; --i)
	{
		FFloatingDamageText& D = FloatingDamages[i];
		D.RemainingLife -= DeltaTime;
		AActor* A = D.Actor.Get();
		if (!A || D.RemainingLife <= 0.0f)
		{
			if (A) A->Destroy();
			FloatingDamages.RemoveAtSwap(i);
			continue;
		}
		A->AddActorWorldOffset(FVector(0.0, 0.0, D.RiseSpeed * DeltaTime));
		if (PlayerCameraManager)
		{
			A->SetActorRotation(UKismetMathLibrary::FindLookAtRotation(A->GetActorLocation(), CamLoc));
		}
	}
}

void ARanPlayerController::UpdateMinimap()
{
	if (!MinimapWidget.IsValid()) return;
	APawn* MyPawn = GetPawn();
	if (!MyPawn) return;

	const FVector MyLoc = MyPawn->GetActorLocation();
	const float MyYaw = MyPawn->GetActorRotation().Yaw;

	TArray<FRanMinimapBlip> Blips;
	Blips.Reserve(SpawnedCrows.Num() + SpawnedPlayers.Num() + SpawnedItems.Num() + SpawnedMoney.Num());

	for (const auto& Pair : SpawnedCrows)
	{
		if (AActor* A = Pair.Value.Actor.Get())
		{
			const FVector Diff = A->GetActorLocation() - MyLoc;
			FRanMinimapBlip B;
			B.RelativeOffsetUE = FVector2D(Diff.X, Diff.Y);
			B.Color = FLinearColor(0.98f, 0.52f, 0.12f, 1.0f);
			B.Size = 5.0f;
			B.bIsTarget = (SelectedTargetID == Pair.Key && SelectedTargetCrowType != 0);
			Blips.Add(B);
		}
	}
	for (const auto& Pair : SpawnedPlayers)
	{
		if (AActor* A = Pair.Value.Actor.Get())
		{
			const FVector Diff = A->GetActorLocation() - MyLoc;
			FRanMinimapBlip B;
			B.RelativeOffsetUE = FVector2D(Diff.X, Diff.Y);
			B.Color = FLinearColor(0.15f, 0.90f, 1.0f, 1.0f);
			B.Size = 6.0f;
			B.bIsTarget = (SelectedTargetID == Pair.Key && SelectedTargetCrowType == 0);
			Blips.Add(B);
		}
	}
	for (const auto& Pair : SpawnedItems)
	{
		if (AActor* A = Pair.Value.Actor.Get())
		{
			const FVector Diff = A->GetActorLocation() - MyLoc;
			Blips.Add({ FVector2D(Diff.X, Diff.Y), FLinearColor(0.80f, 0.35f, 1.0f, 1.0f), 4.0f, false });
		}
	}
	for (const auto& Pair : SpawnedMoney)
	{
		if (AActor* A = Pair.Value.Actor.Get())
		{
			const FVector Diff = A->GetActorLocation() - MyLoc;
			Blips.Add({ FVector2D(Diff.X, Diff.Y), FLinearColor(1.0f, 0.85f, 0.15f, 1.0f), 4.0f, false });
		}
	}
	for (const FWarpGatePortal& G : SpawnedWarpGates)
	{
		if (AActor* A = G.Actor.Get())
		{
			const FVector Diff = A->GetActorLocation() - MyLoc;
			Blips.Add({ FVector2D(Diff.X, Diff.Y), FLinearColor(0.15f, 1.0f, 0.65f, 1.0f), 7.0f, false });
		}
	}

	MinimapWidget->UpdateRadarData(MyYaw, MinimapRadiusUE, Blips);

	if (MinimapCoordsTextBlock.IsValid() || LargeMapCoordsTextBlock.IsValid())
	{
		const FVector RanPos = URanNetBridgeSubsystem::UnrealPosToRanPos(MyLoc);
		const int32 RX = FMath::RoundToInt(RanPos.X);
		const int32 RZ = FMath::RoundToInt(RanPos.Z);
		if (MinimapCoordsTextBlock.IsValid())
		{
			MinimapCoordsTextBlock->SetText(FText::FromString(FString::Printf(TEXT("(%d, %d) | [M] แผนที่ 2D"), RX, RZ)));
		}
		if (LargeMapCoordsTextBlock.IsValid())
		{
			LargeMapCoordsTextBlock->SetText(FText::FromString(FString::Printf(TEXT("%03d, %03d"), RX, RZ)));
		}
		if (LargeMapPlayerPin.IsValid())
		{
			// Map Sacred Gate RAN world bounds (~X: -1200..1200, Z: -400..2200) onto 300x300 2D map image
			const float NormX = FMath::Clamp((RanPos.X + 1200.0f) / 2400.0f, 0.04f, 0.96f);
			const float NormY = FMath::Clamp(1.0f - ((RanPos.Z + 400.0f) / 2600.0f), 0.04f, 0.96f);
			LargeMapPlayerPin->SetRenderTransform(FSlateRenderTransform(FVector2D(NormX * 296.0f - 5.0f, NormY * 296.0f - 5.0f)));
		}
	}
	if (bLargeMapOpen && ParityWindows.IsValid())
	{
		ParityWindows->RefreshWorldMapWindow(this, false);
	}
}

void ARanPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	UpdateSoftBannerAndVfx(DeltaTime);

	if (FParse::Param(FCommandLine::Get(), TEXT("RanTestStep10")))
	{
		TickStep10QaHook(DeltaTime);
	}

	TickM2CliHooks(DeltaTime);

	// Photo Mode [F9] & Escape exit work in both CharSelect (UIPhase==1) and InWorld (UIPhase==2)
	const bool bTypingChatEarly = ChatInputBox.IsValid() && ChatInputBox->HasKeyboardFocus();
	if ((UIPhase == 1 || UIPhase == 2) && !bTypingChatEarly)
	{
		if (WasInputKeyJustPressed(EKeys::F9))
		{
			TogglePhotoMode();
		}
		else if (bPhotoModeActive && WasInputKeyJustPressed(EKeys::Escape))
		{
			TogglePhotoMode();
			return;
		}
		if (bPhotoModeActive && UIPhase == 1)
		{
			if (WasInputKeyJustPressed(EKeys::N))
			{
				OnPhotoModeMoodCycleClicked();
			}
			if (ARanPlayerCharacter* PhotoChar = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				if (IsInputKeyDown(EKeys::RightMouseButton))
				{
					float MX = 0.0f, MY = 0.0f;
					GetMousePosition(MX, MY);
					if (bRightMouseDown)
					{
						PhotoChar->AddCameraOrbit((MX - LastMousePos.X) * 0.35f, -(MY - LastMousePos.Y) * 0.25f);
					}
					LastMousePos = FVector2D(MX, MY);
					bRightMouseDown = true;
				}
				else
				{
					bRightMouseDown = false;
				}
				if (WasInputKeyJustPressed(EKeys::MouseScrollUp)) { PhotoChar->AddCameraZoom(1.0f); RefreshPhotoModeUI(); }
				else if (WasInputKeyJustPressed(EKeys::MouseScrollDown)) { PhotoChar->AddCameraZoom(-1.0f); RefreshPhotoModeUI(); }
			}
		}
	}

	if (UIPhase != 2) return;

	RefreshFloatingHoldCursor();

	UpdateEntityMovement(SpawnedPlayers, DeltaTime, 520.0f);
	UpdateEntityMovement(SpawnedCrows, DeltaTime, 340.0f);
	UpdateBillboardsAndLoot(DeltaTime);
	UpdateFloatingDamage(DeltaTime);
	UpdateSkillVfx(DeltaTime);
	FRanVfxAudioManager::TickCombatPools(GetWorld(), DeltaTime);
	TickM3VfxAuditHook(DeltaTime);
	TickPhaseCAuditHooks(DeltaTime);
	TickPhaseEAuditHooks(DeltaTime);
	TickPhaseFAuditHooks(DeltaTime);
	UpdateHotbarCooldowns(DeltaTime);
	UpdateMinimap();
	if (AutoTestTargetTimer > 0.0f)
	{
		AutoTestTargetTimer -= DeltaTime;
		if (AutoTestTargetTimer <= 0.0f)
		{
			TargetNearestMob();
			UE_LOG(LogTemp, Display, TEXT("[RanAutoTest] Auto-selected nearest mob: ID=%d Type=%d"), SelectedTargetID, SelectedTargetCrowType);
		}
	}
	UpdateTargetRing();
	TickPhaseRXSystems(DeltaTime);
	FRanQuickbarSync::TickTestHook(this, DeltaTime);
	TickGraphicsTestHook(DeltaTime);
	TickStyle3CliHooks(DeltaTime);
	TickPerfBenchHook(DeltaTime);

	const bool bTypingText = IsTextInputFocused();
	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn());
	if (!RanChar) return;

	FRanStyle3VisualsManager::UpdateRainFollowTarget(GetWorld(), RanChar->GetActorLocation());
	FRanFoliageScatterManager::UpdateAmbientParticleAnchor(GetWorld(), RanChar->GetActorLocation());

	LevelEffectCullTimer += DeltaTime;
	if (LevelEffectCullTimer >= 0.45f)
	{
		const float CullStepDt = LevelEffectCullTimer;
		LevelEffectCullTimer = 0.0f;
		FRanLevelEffectManager::UpdateEffectBudgetAndDistanceCulling(this, RanChar->GetActorLocation(), ActiveGraphicsQuality);
		FRanVfxAudioManager::UpdateMapAmbientSoundCulling(this, RanChar->GetActorLocation(), ActiveGraphicsQuality, CullStepDt);
	}

	// Hold-to-PK / Vehicle Booster tracking
	bForcePKHeld = IsInputKeyDown(FRanKeySettings::GetKey(ERanKeyAction::Action_ForcePK));

	// Pending NPC approach & auto-open
	if (PendingInteractNpcID > 0)
	{
		PendingNpcApproachTimer -= DeltaTime;
		const FSyncedEntity* NpcEnt = SpawnedCrows.Find(PendingInteractNpcID);
		if (!NpcEnt || !NpcEnt->Actor.IsValid() || PendingNpcApproachTimer <= 0.0f)
		{
			PendingInteractNpcID = 0;
		}
		else if (FVector::Dist2D(RanChar->GetActorLocation(), NpcEnt->Actor->GetActorLocation()) <= 320.0f)
		{
			RanChar->StopClickMove();
			const FString NpcName = NpcEnt->DisplayName;
			const int32 NpcId = PendingInteractNpcID;
			PendingInteractNpcID = 0;
			OpenNpcDialog(NpcName, NpcId);
		}
	}

	// Pending Skill auto-approach / Extreme weapon-swap retry
	if (PendingSkillSlot >= 0 && PendingSkillMainID >= 0)
	{
		PendingSkillApproachTimer -= DeltaTime;
		if (PendingWeaponSwapWaitTimer > 0.0f)
		{
			PendingWeaponSwapWaitTimer = FMath::Max(0.0f, PendingWeaponSwapWaitTimer - DeltaTime);
		}
		URanNetBridgeSubsystem* SkillNet = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
		if (!SkillNet || PendingSkillApproachTimer <= 0.0f || !SkillHotbar.IsValidIndex(PendingSkillSlot) ||
			SkillHotbar[PendingSkillSlot].MainID != PendingSkillMainID || SkillHotbar[PendingSkillSlot].SubID != PendingSkillSubID)
		{
			ClearPendingSkillApproach();
		}
		else
		{
			AActor* TargetActor = SelectedTargetActor.Get();
			if (PendingSkillTargetCrowType == 2 && PendingSkillTargetID > 0)
			{
				if (const FSyncedEntity* MobEnt = SpawnedCrows.Find(PendingSkillTargetID))
				{
					TargetActor = MobEnt->Actor.Get();
				}
			}
			else if (PendingSkillTargetCrowType == 0 && PendingSkillTargetID > 0 && PendingSkillTargetID != SkillNet->GetLocalGaeaID())
			{
				if (const FSyncedEntity* PcEnt = SpawnedPlayers.Find(PendingSkillTargetID))
				{
					TargetActor = PcEnt->Actor.Get();
				}
			}

			float EffectiveDistRan = 0.0f;
			if (TargetActor && TargetActor != RanChar)
			{
				const float CenterDistRan = FVector::Dist2D(
					URanNetBridgeSubsystem::UnrealPosToRanPos(RanChar->GetActorLocation()),
					URanNetBridgeSubsystem::UnrealPosToRanPos(TargetActor->GetActorLocation()));
				EffectiveDistRan = FMath::Max(0.0f, CenterDistRan - 14.0f);
			}

			const int32 RawPendingLv = SkillNet->GetLearnedSkillLevel(PendingSkillMainID, PendingSkillSubID);
			const int32 PendingValidateLv = SkillNet->IsConnected() ? RawPendingLv : FMath::Max(0, RawPendingLv);
			const ERanSkillCheckResult PendingRes = SkillNet->ValidateSkillUse(
				PendingSkillMainID, PendingSkillSubID, PendingSkillTargetCrowType, PendingSkillTargetID, EffectiveDistRan, PendingValidateLv, false);

			if (PendingRes == ERanSkillCheckResult::OK)
			{
				const int32 CastSlot = PendingSkillSlot;
				ClearPendingSkillApproach();
				RanChar->StopClickMove();
				TriggerSkillSlot(CastSlot);
			}
			else if (PendingRes == ERanSkillCheckResult::OutOfRange && TargetActor && TargetActor != RanChar)
			{
				RanChar->MoveToWorldLocation(TargetActor->GetActorLocation());
			}
			else if (PendingRes == ERanSkillCheckResult::NeedSwapWeapon)
			{
				if (PendingWeaponSwapWaitTimer <= 0.0f)
				{
					ClearPendingSkillApproach();
				}
			}
			else
			{
				ClearPendingSkillApproach();
			}
		}
	}

	// Key-binding capture mode inside [O] Settings -> Key Setting tab
	if (bWaitingKeyCapture && bSettingsOpen && ActiveSettingsTab == 3)
	{
		if (WasInputKeyJustPressed(EKeys::Escape))
		{
			bWaitingKeyCapture = false;
			if (KeyBindingConflictText.IsValid())
			{
				KeyBindingConflictText->SetText(FText::FromString(TEXT("ยกเลิกการเปลี่ยนปุ่มแล้ว")));
			}
			RefreshKeyBindingsUI();
			return;
		}
		TArray<FKey> AllKeys;
		EKeys::GetAllKeys(AllKeys);
		for (const FKey& Candidate : AllKeys)
		{
			if (Candidate.IsMouseButton()
				|| Candidate == EKeys::LeftShift || Candidate == EKeys::RightShift
				|| Candidate == EKeys::LeftControl || Candidate == EKeys::RightControl
				|| Candidate == EKeys::LeftAlt || Candidate == EKeys::RightAlt
				|| Candidate == EKeys::LeftCommand || Candidate == EKeys::RightCommand)
			{
				continue;
			}
			if (!WasInputKeyJustPressed(Candidate)) continue;

			if (!FRanKeySettings::IsValidBindableKey(Candidate))
			{
				if (KeyBindingConflictText.IsValid())
				{
					KeyBindingConflictText->SetText(FText::FromString(TEXT("ปุ่มนี้สงวนไว้สำหรับระบบ ไม่สามารถตั้งค่าได้")));
				}
			}
			else
			{
				ERanKeyAction ConflictAct = ERanKeyAction::Window_Inventory;
				if (FRanKeySettings::HasConflict(PendingCaptureAction, Candidate, ConflictAct))
				{
					if (KeyBindingConflictText.IsValid())
					{
						KeyBindingConflictText->SetText(FText::FromString(FString::Printf(
							TEXT("ปุ่ม '%s' ซ้ำกับ '%s' — กรุณาเลือกปุ่มอื่น"),
							*Candidate.GetDisplayName().ToString(), *FRanKeySettings::GetDisplayName(ConflictAct))));
					}
				}
				else
				{
					FRanKeySettings::SetKey(PendingCaptureAction, Candidate);
					FRanKeySettings::Save();
					bWaitingKeyCapture = false;
					if (KeyBindingConflictText.IsValid())
					{
						KeyBindingConflictText->SetText(FText::FromString(FString::Printf(
							TEXT("ตั้งค่าปุ่ม '%s' -> [%s] เรียบร้อยแล้ว"),
							*FRanKeySettings::GetDisplayName(PendingCaptureAction), *FRanKeySettings::GetKeyShortLabel(PendingCaptureAction))));
					}
					RefreshKeyBindingsUI();
					RefreshHelpWindowUI();
					RefreshHotbarUI();
				}
			}
			return;
		}
		return;
	}

	const bool bAltDown = IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt);
	const bool bCtrlDown = IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl);
	const bool bShiftDown = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
	const bool bNoModifiers = (!bAltDown && !bCtrlDown && !bShiftDown);

	if (bTypingText && ChatInputBox.IsValid() && ChatInputBox->HasKeyboardFocus() && WasInputKeyJustPressed(EKeys::Escape))
	{
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
		}
		return;
	}

	if (!bTypingText)
	{
		// Enter focuses chat input box
		if (bNoModifiers && WasInputKeyJustPressed(EKeys::Enter))
		{
			if (ChatInputBox.IsValid() && FSlateApplication::IsInitialized())
			{
				FSlateApplication::Get().SetKeyboardFocus(ChatInputBox, EFocusCause::SetDirectly);
			}
		}

		// Arrow keys optional camera-relative manual steering
		const float Forward = (IsInputKeyDown(EKeys::Up) ? 1.0f : 0.0f) - (IsInputKeyDown(EKeys::Down) ? 1.0f : 0.0f);
		const float Right = (IsInputKeyDown(EKeys::Right) ? 1.0f : 0.0f) - (IsInputKeyDown(EKeys::Left) ? 1.0f : 0.0f);
		if (!FMath::IsNearlyZero(Forward) || !FMath::IsNearlyZero(Right))
		{
			bAutoAttackActive = false;
			PendingInteractNpcID = 0;
			ClearPendingSkillApproach();
			RanChar->StopClickMove();
			const FRotator CamRot = PlayerCameraManager ? PlayerCameraManager->GetCameraRotation() : FRotator::ZeroRotator;
			const FRotator YawRot(0.0f, CamRot.Yaw, 0.0f);
			RanChar->AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::X), Forward);
			RanChar->AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y), Right);
		}

		// Alt + 1..9 -> Chat Macro Send
		if (bAltDown && !bCtrlDown && !bShiftDown)
		{
			static const FKey MacroKeys[9] = {
				EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five,
				EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine
			};
			for (int32 m = 0; m < 9; ++m)
			{
				if (WasInputKeyJustPressed(MacroKeys[m]))
				{
					SendChatMacro(m);
				}
			}
		}
		else if (bNoModifiers)
		{
			// 1-9, 0 = Select Active Skill Slot (highlights slot, syncs SendSkillQuickActive, auto-casts self-buff/heal, else arms for RMB)
			static const ERanKeyAction SkillActions[10] = {
				ERanKeyAction::SkillSlot1, ERanKeyAction::SkillSlot2, ERanKeyAction::SkillSlot3,
				ERanKeyAction::SkillSlot4, ERanKeyAction::SkillSlot5, ERanKeyAction::SkillSlot6,
				ERanKeyAction::SkillSlot7, ERanKeyAction::SkillSlot8, ERanKeyAction::SkillSlot9,
				ERanKeyAction::SkillSlot10
			};
			for (int32 i = 0; i < 10; ++i)
			{
				if (WasInputKeyJustPressed(FRanKeySettings::GetKey(SkillActions[i])))
				{
					SelectActiveSkillSlot(i);
				}
			}

			// F1-F4 = Switch Skill Bar Page (4 pages x 10 slots)
			if (WasInputKeyJustPressed(EKeys::F1)) SwitchSkillTrayPage(0);
			if (WasInputKeyJustPressed(EKeys::F2)) SwitchSkillTrayPage(1);
			if (WasInputKeyJustPressed(EKeys::F3)) SwitchSkillTrayPage(2);
			if (WasInputKeyJustPressed(EKeys::F4)) SwitchSkillTrayPage(3);
		}

		if (bNoModifiers)
		{
			// Q / W / E / A / S / D = Quick Item Slots 0..5
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::QuickSlot1))) TriggerPotionSlot(0);
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::QuickSlot2))) TriggerPotionSlot(1);
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::QuickSlot3))) TriggerPotionSlot(2);
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::QuickSlot4))) TriggerPotionSlot(3);
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::QuickSlot5))) TriggerPotionSlot(4);
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::QuickSlot6))) TriggerPotionSlot(5);

			// Space = Pickup Nearest Loot; Tab = Target Nearest Mob
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Action_Pickup))) PickupNearestLoot();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Action_CycleTarget))) TargetNearestMob();
		}

		// Continuous Auto-Attack + Auto-Chase + Auto-Face ticker
		if (bAutoAttackActive)
		{
			AActor* TarActor = SelectedTargetActor.Get();
			if (SelectedTargetID <= 0 || !TarActor || SelectedTargetHP <= 0)
			{
				bAutoAttackActive = false;
			}
			else
			{
				const int32 WCls = RanChar->GetWeaponClassIdx();
				const float EngageRange = (WCls == 2 || WCls == 3 || WCls == 4) ? 520.0f : 230.0f;
				const FVector ToTarget = TarActor->GetActorLocation() - RanChar->GetActorLocation();
				const float Dist2D = ToTarget.Size2D();
				if (Dist2D > EngageRange)
				{
					RanChar->MoveToWorldLocation(TarActor->GetActorLocation());
				}
				else
				{
					RanChar->StopClickMove();
					if (Dist2D > 5.0f)
					{
						RanChar->SetActorRotation(FRotator(0.0f, ToTarget.Rotation().Yaw, 0.0f));
					}
					AutoAttackCooldown -= DeltaTime;
					if (AutoAttackCooldown <= 0.0f)
					{
						AutoAttackCooldown = 1.05f;
						RanChar->TriggerAttackAnim();
						TriggerClassCombatVfx(WCls, TarActor->GetActorLocation(), RanChar->GetActorLocation());
						if (UGameInstance* GI = GetGameInstance())
						{
							if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
							{
								Net->SendAttack(SelectedTargetCrowType, SelectedTargetID);
							}
						}
					}
				}
			}
		}

		// Full Juver2010 NSRProfile + Phase A Hotkeys routed through FRanKeySettings (no modifiers)
		if (bNoModifiers)
		{
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Inventory))) ToggleInventoryWindow();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Character))) ToggleCharacterWindow();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Skill))) ToggleSkillWindow();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Party))) ToggleSocialWindow(1);
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Quest))) ToggleQuestWindow();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Club))) ToggleSocialWindow(2);
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Friend))) ToggleSocialWindow(4);
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Map))) ToggleLargeMapWindow();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_ItemBank))) ToggleItemBankWindow();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_ItemShop))) ToggleItemMallWindow();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Help))) ToggleHelpWindow();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_ChatMacro))) ToggleChatMacroWindow();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Vehicle))) ToggleVehicleWindow();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Settings))) ToggleSettingsWindow();
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Window_Pet)))
			{
				if (WarAndPetHelper.IsValid()) WarAndPetHelper->TogglePet(this);
				else RanChar->TogglePet();
			}
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Action_RunMode)))
			{
				bRunMode = !bRunMode;
				if (!RanChar->IsVehicleMounted())
				{
					if (UCharacterMovementComponent* MC = RanChar->GetCharacterMovement())
					{
						MC->MaxWalkSpeed = bRunMode ? 520.0f : 240.0f;
					}
				}
				AppendChatLine(bRunMode ? TEXT("[การเคลื่อนที่] โหมดวิ่ง (Run)") : TEXT("[การเคลื่อนที่] โหมดเดิน (Walk)"), 6);
			}
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Action_PeaceMode)))
			{
				bPeaceMode = !bPeaceMode;
				if (bPeaceMode)
				{
					bAutoAttackActive = false;
				}
				AppendChatLine(bPeaceMode ? TEXT("[โหมดต่อสู้] โหมดสันติ (Peace)") : TEXT("[โหมดต่อสู้] โหมดต่อสู้ (Battle)"), 6);
			}
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::Action_VehicleToggle)))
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
				AppendChatLine(RanChar->IsVehicleMounted() ? TEXT("[Vehicle] เรียกพาหนะแล้ว") : TEXT("[Vehicle] เก็บพาหนะแล้ว"), 6);
				if (bVehicleWindowOpen) RefreshVehicleWindowUI();
			}
			if (WasInputKeyJustPressed(FRanKeySettings::GetKey(ERanKeyAction::TrayToggle)) || WasInputKeyJustPressed(EKeys::Tilde))
			{
				ToggleSkillTrayMini();
			}
		}

		if (WasInputKeyJustPressed(EKeys::Escape))
		{
			PendingInteractNpcID = 0;
			ClearPendingSkillApproach();
			URanNetBridgeSubsystem* EscNet = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
			const bool bFriendInvModal = ParityWindows.IsValid() && ParityWindows->IsFriendInviteOpen();
			if (bDropConfirmOpen || bResetConfirmOpen || bTeleportConfirmOpen || bPMarketPriceModalOpen || bPMarketBuyConfirmOpen || bClubAuthorityAskOpen || PendingClubAllianceChiefID > 0 || bFriendInvModal)
			{
				if (EscNet)
				{
					if (bClubAuthorityAskOpen) EscNet->SendClubAuthorityAnswer(false);
					if (PendingClubAllianceChiefID > 0) EscNet->SendClubAllianceAnswer(PendingClubAllianceChiefID, false);
					if (bFriendInvModal && !PendingFriendAddRequesterName.IsEmpty())
					{
						EscNet->SendFriendAddAnswer(PendingFriendAddRequesterName, false);
						PendingFriendAddRequesterName.Reset();
					}
				}
				if (ParityWindows.IsValid())
				{
					ParityWindows->CloseSplitModal();
					if (bFriendInvModal) ParityWindows->CloseFriendInviteModal(this);
				}
				ClearHoldAndModalsUI();
				RefreshUIState();
			}
			else if (EscNet && EscNet->HasHoldItem() && EscNet->GetHoldActionMode() == ERanHoldActionMode::None)
			{
				const FIntPoint Sz = EscNet->GetItemGridFootprint(EscNet->GetHoldMainID(), EscNet->GetHoldSubID());
				int32 FreeX = 0, FreeY = 0;
				if (EscNet->FindFirstFreeInventorySlot(FreeX, FreeY, Sz.X, Sz.Y) || FindFreeInvenCell(Sz.X, Sz.Y, FreeX, FreeY))
				{
					EscNet->SendHoldToInven(FreeX, FreeY);
				}
				else
				{
					ShowSoftBanner(3, TEXT("กระเป๋าเต็ม"), TEXT("กระเป๋าเต็ม ไม่สามารถคืนไอเท็มจากมือได้"), 2.4f);
				}
			}
			else if (bP2PContextMenuOpen)
			{
				CloseP2PContextMenu();
			}
			else
			{
				const bool bWarOpen = WarAndPetHelper.IsValid() && WarAndPetHelper->IsWarScoreboardOpen();
				const bool bInspectOpen = ParityWindows.IsValid() && ParityWindows->IsInspectWindowOpen();
				const bool bFriendWinOpen = ParityWindows.IsValid() && ParityWindows->IsFriendWindowOpen();
				const bool bPartyWinOpen = ParityWindows.IsValid() && ParityWindows->IsPartyWindowOpen();
				const bool bBusWinOpen = ParityWindows.IsValid() && ParityWindows->IsBusWindowOpen();
				const bool bTaxiWinOpen = ParityWindows.IsValid() && ParityWindows->IsTaxiWindowOpen();
				const bool bPhaseGOpen = PhaseGWindows.IsValid() && PhaseGWindows->IsAnyWindowOpen();
				if (bInventoryOpen || bCharacterOpen || bSkillWindowOpen || bLargeMapOpen || bSettingsOpen || bStorageOpen || bShopOpen || bNpcShopOpen || bNpcExchangeOpen || bNpcDialogOpen || bQuestWindowOpen || bUpgradeWindowOpen || bItemMallOpen || bItemBankOpen || bGameMenuOpen || bPMarketWindowOpen || bTradeWindowOpen || bClubFullWindowOpen || bHelpWindowOpen || bChatMacroWindowOpen || bVehicleWindowOpen || bWarOpen || bInspectOpen || bFriendWinOpen || bPartyWinOpen || bBusWinOpen || bTaxiWinOpen || bPhaseGOpen || ActiveSocialMode != 0)
				{
					const bool bWasNpcInteractionOpen = (bNpcDialogOpen || bShopOpen || bNpcShopOpen || bNpcExchangeOpen);
					const bool bWasTradeOpen = bTradeWindowOpen;
					bInventoryOpen = bCharacterOpen = bSkillWindowOpen = bLargeMapOpen = bSettingsOpen = bStorageOpen = bShopOpen = bNpcShopOpen = bNpcExchangeOpen = bNpcDialogOpen = bQuestWindowOpen = bUpgradeWindowOpen = bItemMallOpen = bItemBankOpen = bGameMenuOpen = bPMarketWindowOpen = bTradeWindowOpen = bClubFullWindowOpen = bHelpWindowOpen = bChatMacroWindowOpen = bVehicleWindowOpen = false;
					if (PhaseGWindows.IsValid())
					{
						PhaseGWindows->CloseAllWindows(this);
					}
					ActiveSocialMode = 0;
					ActiveInspectSellerID = 0;
					if (bWasTradeOpen && EscNet)
					{
						EscNet->SendTradeCancel();
					}
					if (WarAndPetHelper.IsValid())
					{
						WarAndPetHelper->SetWarScoreboardOpen(this, false);
					}
					if (ParityWindows.IsValid())
					{
						ParityWindows->CloseSplitModal();
						if (bInspectOpen) ParityWindows->CloseInspectWindow(this);
						if (bFriendWinOpen) ParityWindows->CloseFriendWindow(this);
						if (bPartyWinOpen) ParityWindows->ClosePartyWindow(this);
						if (bBusWinOpen) ParityWindows->CloseBusWindow(this);
						if (bTaxiWinOpen) ParityWindows->CloseTaxiWindow(this);
					}
					if (bWasNpcInteractionOpen && NpcAnimHelper.IsValid())
					{
						NpcAnimHelper->RestoreNpcIdleAnimation(this);
					}
					RefreshUIState();
				}
				else if (ParityWindows.IsValid())
				{
					ParityWindows->ToggleGameMenu(this);
				}
				else
				{
					ToggleSettingsWindow();
				}
			}
		}

		// Live Auto-Potion system (respects MapRegistry.bUseAutoPotion, 0.1s delay & HP/MP/SP thresholds)
		if (AutoPotionCooldown > 0.0f) AutoPotionCooldown -= DeltaTime;
		{
			URanNetBridgeSubsystem* PotNet = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
			const bool bPotStateActive = (PotNet && PotNet->GetAutoPotionState().bActive);
			const bool bPotEnabled = (PotNet && PotNet->IsFieldConnected()) ? bPotStateActive : (bPotStateActive || bAutoPotionEnabled);
			bool bMapUseAutoPot = true;
			float ThreshHP = 55.0f, ThreshMP = 40.0f, ThreshSP = 30.0f;
			if (PotNet)
			{
				const FRanAutoPotionState& PotSt = PotNet->GetAutoPotionState();
				if (PotSt.HPThreshold > 0.0f) ThreshHP = PotSt.HPThreshold;
				if (PotSt.MPThreshold > 0.0f) ThreshMP = PotSt.MPThreshold;
				if (PotSt.SPThreshold > 0.0f) ThreshSP = PotSt.SPThreshold;
				FRanMapRegistryEntry MapMeta;
				if (PotNet->GetMapAxisInfo(CurrentMapMain, CurrentMapSub, MapMeta))
				{
					bMapUseAutoPot = MapMeta.bUseAutoPotion;
				}
			}
			if (bPotEnabled && bMapUseAutoPot && AutoPotionCooldown <= 0.0f && LocalVitals.HP > 0 && LocalVitals.MaxHP > 0)
			{
				const float HpPct = (static_cast<float>(LocalVitals.HP) * 100.0f) / FMath::Max(1, LocalVitals.MaxHP);
				const float MpPct = (LocalVitals.MaxMP > 0) ? (static_cast<float>(LocalVitals.MP) * 100.0f) / LocalVitals.MaxMP : 100.0f;
				const float SpPct = (LocalVitals.MaxSP > 0) ? (static_cast<float>(LocalVitals.SP) * 100.0f) / LocalVitals.MaxSP : 100.0f;
				const bool bNeedPot = (HpPct < ThreshHP) || (MpPct < ThreshMP) || (SpPct < ThreshSP);
				if (bNeedPot && PotionHotbar.Num() > 0)
				{
					for (int32 ps = 0; ps < PotionHotbar.Num(); ++ps)
					{
						if (PotionHotbar[ps].PosX >= 0 && PotionHotbar[ps].Count > 0 && FRanQuickbarSync::IsCureItem(this, PotionHotbar[ps].MainID, PotionHotbar[ps].SubID))
						{
							AutoPotionCooldown = FMath::Max(0.1f, PotNet ? PotNet->GetPhaseGConfigFloat(TEXT("AutoPotionDelay"), 0.1f) : 0.1f);
							TriggerPotionSlot(ps);
							break;
						}
					}
				}
			}
		}

		// F8 = Quick-travel cycle through maps (DevTools only)
		if (WasInputKeyJustPressed(EKeys::F8) && IsDevToolsEnabled())
		{
			OnSettingsStepQuickTravelClicked(1);
		}
	}

	// ---- Authentic RAN PC Mouse State Machine ----
	const bool bCursorOverUI = IsCursorOverInteractiveUI();

	// 1. LMB Press -> World Pick / Move / Attack / Loot / NPC / P2P
	if (WasInputKeyJustPressed(EKeys::LeftMouseButton) && !bCursorOverUI)
	{
		if (bP2PContextMenuOpen)
		{
			CloseP2PContextMenu();
		}
		if (bAltDown)
		{
			// Alt+LMB -> Multi-hit trace loot-only mode (finds ITEM_/MONEY_ under standing PC/Mob/Gate)
			FVector RayOrigin, RayDir;
			if (DeprojectMousePositionToWorld(RayOrigin, RayDir) && GetWorld())
			{
				TArray<FHitResult> MultiHits;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(RanAltLootTrace), false);
				if (APawn* MyP = GetPawn()) Params.AddIgnoredActor(MyP);
				GetWorld()->LineTraceMultiByChannel(MultiHits, RayOrigin, RayOrigin + RayDir * 25000.0f, ECC_Visibility, Params);
				for (const FHitResult& MH : MultiHits)
				{
					AActor* LootActor = MH.GetActor();
					if (!LootActor || LootActor->Tags.Num() == 0) continue;
					const FString LootTag = LootActor->Tags[0].ToString();
					if (LootTag.StartsWith(TEXT("ITEM_")))
					{
						const int32 Id = FCString::Atoi(*LootTag.Mid(5));
						if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							Net->SendPickupField(3, Id);
							break;
						}
					}
					else if (LootTag.StartsWith(TEXT("MONEY_")))
					{
						const int32 Id = FCString::Atoi(*LootTag.Mid(6));
						if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
						{
							Net->SendPickupField(4, Id);
							break;
						}
					}
				}
			}
		}
		else
		{
			FHitResult Hit;
			if (GetHitResultUnderCursor(ECC_Visibility, false, Hit) && Hit.bBlockingHit)
			{
				AActor* HitActor = Hit.GetActor();
				bool bHandled = false;
				if (HitActor && HitActor->Tags.Num() > 0)
				{
					const FString TagStr = HitActor->Tags[0].ToString();
					if (TagStr.StartsWith(TEXT("GATE_")))
				{
					PendingInteractNpcID = 0;
					ClearPendingSkillApproach();
					const int32 GateID = FCString::Atoi(*TagStr.Mid(5));
					RequestWarpGate(GateID);
					bHandled = true;
				}
				else if (TagStr.StartsWith(TEXT("ITEM_")))
				{
					ClearPendingSkillApproach();
					const int32 Id = FCString::Atoi(*TagStr.Mid(5));
					if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
					{
						Net->SendPickupField(3, Id);
						bHandled = true;
					}
				}
				else if (TagStr.StartsWith(TEXT("MONEY_")))
				{
					ClearPendingSkillApproach();
					const int32 Id = FCString::Atoi(*TagStr.Mid(6));
					if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
					{
						Net->SendPickupField(4, Id);
						bHandled = true;
					}
				}
				else if (TagStr.StartsWith(TEXT("CROW_")))
				{
					ClearPendingSkillApproach();
					const int32 Id = FCString::Atoi(*TagStr.Mid(5));
					if (const FSyncedEntity* E = SpawnedCrows.Find(Id))
					{
						SelectTarget(E->CrowType, Id, E->DisplayName, HitActor, E->NowHP, E->MaxHP);
						if (E->NativeCrowType == 8 || E->NativeCrowType == 9)
						{
							// ZONE_NAME / GATE_NAME markers never trigger NPC dialogue or walk-to-talk
							bAutoAttackActive = false;
							PendingInteractNpcID = 0;
						}
						else if (E->CrowType == 1)
						{
							bAutoAttackActive = false;
							const float Dist2D = FVector::Dist2D(RanChar->GetActorLocation(), HitActor->GetActorLocation());
							if (Dist2D <= 320.0f)
							{
								PendingInteractNpcID = 0;
								OpenNpcDialog(E->DisplayName, Id);
							}
							else
							{
								PendingInteractNpcID = Id;
								PendingNpcApproachTimer = 3.5f;
								RanChar->MoveToWorldLocation(HitActor->GetActorLocation());
							}
						}
						else
						{
							PendingInteractNpcID = 0;
							bPeaceMode = false;
							bAutoAttackActive = true;
							const int32 WCls = RanChar->GetWeaponClassIdx();
							const float EngageRange = (WCls == 2 || WCls == 3 || WCls == 4) ? 520.0f : 230.0f;
							const FVector ToTarget = HitActor->GetActorLocation() - RanChar->GetActorLocation();
							if (ToTarget.Size2D() > EngageRange)
							{
								AutoAttackCooldown = 0.0f;
								RanChar->MoveToWorldLocation(HitActor->GetActorLocation());
							}
							else
							{
								RanChar->StopClickMove();
								RanChar->SetActorRotation(FRotator(0.0f, ToTarget.Rotation().Yaw, 0.0f));
								AutoAttackCooldown = 0.95f;
								RanChar->TriggerAttackAnim();
								TriggerClassCombatVfx(WCls, HitActor->GetActorLocation(), RanChar->GetActorLocation());
								if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
								{
									Net->SendAttack(2, Id);
								}
							}
						}
						bHandled = true;
					}
				}
				else if (TagStr.StartsWith(TEXT("PC_")))
				{
					PendingInteractNpcID = 0;
					ClearPendingSkillApproach();
					const int32 Id = FCString::Atoi(*TagStr.Mid(3));
					if (const FSyncedEntity* E = SpawnedPlayers.Find(Id))
					{
						SelectTarget(0, Id, E->DisplayName, HitActor, E->NowHP, E->MaxHP);
						if (bShiftDown)
						{
							float MX = 0.0f, MY = 0.0f;
							GetMousePosition(MX, MY);
							OpenP2PContextMenu(Id, E->DisplayName, FVector2D(MX, MY));
						}
						else if (NearbyPMarketStalls.Contains(Id))
						{
							InspectRemotePMarket(Id);
						}
						else if (IsPvPAllowedWith(Id))
						{
							bPeaceMode = false;
							bAutoAttackActive = true;
							const int32 WCls = RanChar->GetWeaponClassIdx();
							const float EngageRange = (WCls == 2 || WCls == 3 || WCls == 4) ? 520.0f : 230.0f;
							const FVector ToTarget = HitActor->GetActorLocation() - RanChar->GetActorLocation();
							if (ToTarget.Size2D() > EngageRange)
							{
								AutoAttackCooldown = 0.0f;
								RanChar->MoveToWorldLocation(HitActor->GetActorLocation());
							}
							else
							{
								RanChar->StopClickMove();
								RanChar->SetActorRotation(FRotator(0.0f, ToTarget.Rotation().Yaw, 0.0f));
								AutoAttackCooldown = 0.95f;
								RanChar->TriggerAttackAnim();
								TriggerClassCombatVfx(WCls, HitActor->GetActorLocation(), RanChar->GetActorLocation());
								if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
								{
									Net->SendAttack(0, Id);
								}
							}
						}
						bHandled = true;
					}
				}
			}

			if (!bHandled && !bShiftDown)
			{
				PendingInteractNpcID = 0;
				ClearPendingSkillApproach();
				URanNetBridgeSubsystem* DropNet = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
				if (DropNet && DropNet->HasHoldItem() && DropNet->GetHoldActionMode() == ERanHoldActionMode::None && Hit.ImpactNormal.Z > 0.35f)
				{
					const FRanInvenItemInfo& Hold = DropNet->GetCachedHoldItem();
					FRanItemStatMeta HoldMeta;
					const bool bHasMeta = DropNet->GetItemStatMeta(Hold.MainID, Hold.SubID, HoldMeta);
					if ((bHasMeta && !HoldMeta.CanDrop()) || DropNet->IsItemDropFilteredOnMap(CurrentMapMain, CurrentMapSub, Hold.MainID, Hold.SubID))
					{
						ShowSoftBanner(3, TEXT("ไม่สามารถทิ้งไอเท็มได้"), TEXT("ไอเท็มนี้ไม่อนุญาตให้ทิ้งในแผนที่นี้"), 2.4f);
					}
					else
					{
						const FVector LastRan = DropNet->GetLastRanWorldPos();
						const FVector RanClick = URanNetBridgeSubsystem::UnrealPosToRanPos(Hit.ImpactPoint);
						FVector2D DeltaXZ(RanClick.X - LastRan.X, RanClick.Z - LastRan.Z);
						if (DeltaXZ.Size() > 120.0f)
						{
							DeltaXZ = DeltaXZ.GetSafeNormal() * 120.0f;
						}
						PendingDropRanPos = FVector(LastRan.X + DeltaXZ.X, LastRan.Y, LastRan.Z + DeltaXZ.Y);
						bDropConfirmOpen = true;
						if (DropConfirmTextBlock.IsValid())
						{
							const FString ItemName = DropNet->GetItemName(Hold.MainID, Hold.SubID);
							DropConfirmTextBlock->SetText(FText::FromString(FString::Printf(TEXT("ต้องการทิ้ง %s x%d ลงพื้นใช่หรือไม่?"), *ItemName, FMath::Max(1, Hold.TurnNum))));
						}
						RefreshUIState();
					}
				}
				else if (bCtrlDown && SelectedTargetID > 0 && SelectedTargetHP > 0 && (SelectedTargetCrowType == 2 || IsPvPAllowedWith(SelectedTargetID)))
				{
					bAutoAttackActive = true;
				}
				else if (Hit.ImpactNormal.Z > 0.35f)
				{
					bAutoAttackActive = false;
					RanChar->MoveToWorldLocation(Hit.ImpactPoint);
					bLmbMoveDragging = true;
					LmbMoveSendTimer = 0.14f;
				}
			}
			}
		}
	}

	// 2. LMB Hold Continuous Move (EM_ACT_CONTINUEMOVE) — always clean up release regardless of cursor UI state
	if (!IsInputKeyDown(EKeys::LeftMouseButton))
	{
		bLmbMoveDragging = false;
	}
	else if (bLmbMoveDragging && !bCursorOverUI)
	{
		LmbMoveSendTimer -= DeltaTime;
		if (LmbMoveSendTimer <= 0.0f)
		{
			LmbMoveSendTimer = 0.14f;
			FHitResult MoveHit;
			if (GetHitResultUnderCursor(ECC_Visibility, false, MoveHit) && MoveHit.bBlockingHit && MoveHit.ImpactNormal.Z > 0.35f)
			{
				RanChar->MoveToWorldLocation(MoveHit.ImpactPoint);
			}
		}
	}

	// 3. RMB Press / 5px Drag Deadzone / Orbit / Clean Click (P2P Menu or ExecuteActiveSkillAtCursor)
	if (WasInputKeyJustPressed(EKeys::RightMouseButton) && !bCursorOverUI)
	{
		if (bP2PContextMenuOpen)
		{
			CloseP2PContextMenu();
		}
		float MX = 0.0f, MY = 0.0f;
		GetMousePosition(MX, MY);
		bRmbTracking = true;
		bRmbDragging = false;
		RmbPressPos = FVector2D(MX, MY);
		LastMousePos = RmbPressPos;
	}
	if (bRmbTracking)
	{
		if (IsInputKeyDown(EKeys::RightMouseButton))
		{
			float MX = 0.0f, MY = 0.0f;
			GetMousePosition(MX, MY);
			const FVector2D CurPos(MX, MY);
			if (!bRmbDragging && FVector2D::Distance(CurPos, RmbPressPos) >= 5.0f)
			{
				bRmbDragging = true;
			}
			if (bRmbDragging)
			{
				RanChar->AddCameraOrbit((MX - LastMousePos.X) * 0.35f, -(MY - LastMousePos.Y) * 0.25f);
			}
			LastMousePos = CurPos;
		}
		else
		{
			const bool bWasCleanClick = !bRmbDragging && !bCursorOverUI;
			bRmbTracking = false;
			bRmbDragging = false;
			if (bWasCleanClick)
			{
				FHitResult RmbHit;
				bool bOpenedMenu = false;
				if (!IsForcePKDown() && GetHitResultUnderCursor(ECC_Visibility, false, RmbHit) && RmbHit.bBlockingHit)
				{
					if (AActor* HitActor = RmbHit.GetActor())
					{
						if (HitActor->Tags.Num() > 0 && HitActor->Tags[0].ToString().StartsWith(TEXT("PC_")))
						{
							const int32 Id = FCString::Atoi(*HitActor->Tags[0].ToString().Mid(3));
							if (const FSyncedEntity* E = SpawnedPlayers.Find(Id))
							{
								SelectTarget(0, Id, E->DisplayName, HitActor, E->NowHP, E->MaxHP);
								float MX = 0.0f, MY = 0.0f;
								GetMousePosition(MX, MY);
								OpenP2PContextMenu(Id, E->DisplayName, FVector2D(MX, MY));
								bOpenedMenu = true;
							}
						}
					}
				}
				if (!bOpenedMenu)
				{
					ExecuteActiveSkillAtCursor();
				}
			}
		}
	}

	// 4. MMB Camera Orbit — always clean up release
	if (WasInputKeyJustPressed(EKeys::MiddleMouseButton) && !bCursorOverUI)
	{
		float MX = 0.0f, MY = 0.0f;
		GetMousePosition(MX, MY);
		LastMousePos = FVector2D(MX, MY);
		bMmbDragging = true;
	}
	if (!IsInputKeyDown(EKeys::MiddleMouseButton))
	{
		bMmbDragging = false;
	}
	else if (bMmbDragging)
	{
		float MX = 0.0f, MY = 0.0f;
		GetMousePosition(MX, MY);
		RanChar->AddCameraOrbit((MX - LastMousePos.X) * 0.35f, -(MY - LastMousePos.Y) * 0.25f);
		LastMousePos = FVector2D(MX, MY);
	}

	// 5. Mouse Wheel Zoom [180..1800] (skip if scrolling over interactive Slate panel)
	if (!bCursorOverUI)
	{
		if (WasInputKeyJustPressed(EKeys::MouseScrollUp))
		{
			RanChar->AddCameraZoom(1.0f);
		}
		else if (WasInputKeyJustPressed(EKeys::MouseScrollDown))
		{
			RanChar->AddCameraZoom(-1.0f);
		}
	}
}

void ARanPlayerController::ClearHoldAndModalsUI()
{
	bDropConfirmOpen = false;
	PendingDropRanPos = FVector::ZeroVector;
	bResetConfirmOpen = false;
	PendingResetPosX = -1;
	PendingResetPosY = -1;
	bTeleportConfirmOpen = false;
	PendingTeleportPosX = -1;
	PendingTeleportPosY = -1;
	bPMarketPriceModalOpen = false;
	PendingModalPMarketX = -1;
	PendingModalPMarketY = -1;
	PendingModalPMarketMaxQty = 1;
	bPMarketBuyConfirmOpen = false;
	PendingBuySellerID = 0;
	PendingBuySaleX = 0;
	PendingBuySaleY = 0;
	PendingBuyMaxQty = 1;
	PendingBuyUnitPrice = 0;
	bClubAuthorityAskOpen = false;
	PendingClubAllianceChiefID = 0;
	PendingClubAllianceChiefName.Reset();
	if (FloatingHoldItemBox.IsValid())
	{
		FloatingHoldItemBox->SetVisibility(EVisibility::Collapsed);
	}
	FloatingHoldBrushHold.Reset();
}

void ARanPlayerController::RefreshFloatingHoldCursor()
{
	if (!FloatingHoldItemBox.IsValid()) return;
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const bool bRealHold = (Net && Net->HasHoldItem() && Net->GetHoldActionMode() == ERanHoldActionMode::None);
	const bool bShowHold = (UIPhase == 2 && !bPhotoModeActive && (bRealHold || (bPhaseBMockActive && bPhaseBMockHasHold)));
	if (!bShowHold)
	{
		FloatingHoldItemBox->SetVisibility(EVisibility::Collapsed);
		return;
	}

	const FRanInvenItemInfo& Hold = bRealHold ? Net->GetCachedHoldItem() : PhaseBMockHoldItem;
	TSharedPtr<FSlateBrush> Brush;
	FString ShortLbl;
	if (Net)
	{
		FString Stem; int32 IX = 0, IY = 0, IType = 0;
		if (Net->GetItemIconInfo(Hold.MainID, Hold.SubID, Stem, IX, IY, IType))
		{
			Brush = MakeRanIconBrush(Stem, IX, IY, 34.0f);
		}
		ShortLbl = Net->GetItemName(Hold.MainID, Hold.SubID).Left(3);
	}
	FloatingHoldBrushHold = Brush;
	if (FloatingHoldItemImage.IsValid())
	{
		if (Brush.IsValid())
		{
			FloatingHoldItemImage->SetImage(Brush.Get());
			FloatingHoldItemImage->SetVisibility(EVisibility::HitTestInvisible);
		}
		else
		{
			FloatingHoldItemImage->SetVisibility(EVisibility::Collapsed);
		}
	}
	if (FloatingHoldFallbackText.IsValid())
	{
		FloatingHoldFallbackText->SetText(Brush.IsValid() ? FText::GetEmpty() : FText::FromString(ShortLbl));
	}
	if (FloatingHoldTurnText.IsValid())
	{
		FloatingHoldTurnText->SetText(Hold.TurnNum > 1 ? FText::FromString(FString::FromInt(Hold.TurnNum)) : FText::GetEmpty());
	}

	FVector2D LayoutPos(640.0f, 360.0f);
	if (FSlateApplication::IsInitialized() && !bPhaseBMockActive && RootOverlay.IsValid() && RootOverlay->GetCachedGeometry().GetLocalSize().X > 1.0f)
	{
		const FVector2D CursorScreen = FSlateApplication::Get().GetCursorPos();
		LayoutPos = RootOverlay->GetCachedGeometry().AbsoluteToLocal(CursorScreen) + FVector2D(8.0f, 8.0f);
	}
	else
	{
		float MX = 640.0f, MY = 360.0f;
		GetMousePosition(MX, MY);
		const float DpiScale = (GEngine && GEngine->GameViewport) ? FMath::Max(GEngine->GameViewport->GetDPIScale(), 0.01f) : 1.0f;
		LayoutPos = (FVector2D(MX > 1.0f ? MX : 640.0f, MY > 1.0f ? MY : 360.0f) / DpiScale) + FVector2D(8.0f, 8.0f);
	}
	FloatingHoldItemBox->SetRenderTransform(FSlateRenderTransform(LayoutPos));
	FloatingHoldItemBox->SetVisibility(EVisibility::HitTestInvisible);
}

bool ARanPlayerController::FindFreeInvenCell(int32 NeedW, int32 NeedH, int32& OutX, int32& OutY) const
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	const int32 W = FMath::Clamp(NeedW, 1, 6);
	const int32 H = FMath::Clamp(NeedH, 1, 10);
	bool Occupied[6][30] = {};
	for (const FRanInvenItemInfo& It : LocalInventory)
	{
		if (It.PosX < 0 || It.PosX >= 6 || It.PosY < 0 || It.PosY >= 30) continue;
		const FIntPoint Sz = Net ? Net->GetItemGridFootprint(It.MainID, It.SubID) : FIntPoint(1, 1);
		const int32 MaxX = FMath::Min(6, It.PosX + FMath::Max(1, Sz.X));
		const int32 MaxY = FMath::Min(30, It.PosY + FMath::Max(1, Sz.Y));
		for (int32 gx = It.PosX; gx < MaxX; ++gx)
		{
			for (int32 gy = It.PosY; gy < MaxY; ++gy)
			{
				Occupied[gx][gy] = true;
			}
		}
	}
	for (int32 Page = 0; Page < 3; ++Page)
	{
		const int32 BaseY = Page * 10;
		for (int32 r = 0; r <= 10 - H; ++r)
		{
			for (int32 c = 0; c <= 6 - W; ++c)
			{
				bool bFree = true;
				for (int32 dy = 0; dy < H && bFree; ++dy)
				{
					for (int32 dx = 0; dx < W; ++dx)
					{
						if (Occupied[c + dx][BaseY + r + dy]) { bFree = false; break; }
					}
				}
				if (bFree) { OutX = c; OutY = BaseY + r; return true; }
			}
		}
	}
	return false;
}

FReply ARanPlayerController::OnDropConfirmYesClicked()
{
	bDropConfirmOpen = false;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (Net->HasHoldItem() && Net->GetHoldActionMode() == ERanHoldActionMode::None)
		{
			const FRanInvenItemInfo& Hold = Net->GetCachedHoldItem();
			if (Net->IsItemDropFilteredOnMap(CurrentMapMain, CurrentMapSub, Hold.MainID, Hold.SubID))
			{
				ShowSoftBanner(3, TEXT("ไม่สามารถทิ้งไอเท็มได้"), TEXT("ไอเท็มนี้ไม่อนุญาตให้ทิ้งในแผนที่นี้"), 2.4f);
			}
			else
			{
				Net->SendHoldToField(PendingDropRanPos);
			}
		}
	}
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnDropConfirmNoClicked()
{
	bDropConfirmOpen = false;
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnResetConfirmYesClicked()
{
	bResetConfirmOpen = false;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (PendingResetPosX >= 0 && PendingResetPosY >= 0)
		{
			Net->SendResetSkillStats(PendingResetPosX, PendingResetPosY);
		}
	}
	PendingResetPosX = -1;
	PendingResetPosY = -1;
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnResetConfirmNoClicked()
{
	bResetConfirmOpen = false;
	PendingResetPosX = -1;
	PendingResetPosY = -1;
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnTeleportConfirmYesClicked()
{
	bTeleportConfirmOpen = false;
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		if (PendingTeleportPosX >= 0 && PendingTeleportPosY >= 0)
		{
			Net->SendUseTeleport(PendingTeleportPosX, PendingTeleportPosY);
			PlayRanSfx(TEXT("SFX_Ran_Teleport"), 0.75f);
		}
	}
	PendingTeleportPosX = -1;
	PendingTeleportPosY = -1;
	RefreshUIState();
	return FReply::Handled();
}

FReply ARanPlayerController::OnTeleportConfirmNoClicked()
{
	bTeleportConfirmOpen = false;
	PendingTeleportPosX = -1;
	PendingTeleportPosY = -1;
	RefreshUIState();
	return FReply::Handled();
}

void ARanPlayerController::HandleHoldItemUpdated(bool bHasHold, const FRanInvenItemInfo& HoldItem)
{
	(void)bHasHold;
	(void)HoldItem;
	RefreshFloatingHoldCursor();
	if (bInventoryOpen) RefreshInventoryUI();
	if (bCharacterOpen) RefreshCharacterUI();
	if (bStorageOpen || bTradeWindowOpen || bPMarketWindowOpen) RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleBoxOpenResult(bool bIsRandomBox, int32 FeedbackCode, int32 SelectedIndex)
{
	(void)SelectedIndex;
	const bool bOk = (FeedbackCode == 0 || FeedbackCode == 1);
	if (bOk)
	{
		PlayRanSfx(TEXT("SFX_Ran_Box_Open"), 0.80f);
	}
	const FString Title = bIsRandomBox ? TEXT("สุ่มกล่องไอเท็ม") : TEXT("เปิดกล่องไอเท็ม");
	ShowSoftBanner(bOk ? 0 : 3, Title, bOk ? TEXT("เปิดกล่องสำเร็จ โปรดตรวจสอบกระเป๋า [I]") : TEXT("ไม่สามารถเปิดกล่องได้ (พื้นที่ว่างไม่พอหรือเงื่อนไขไม่ครบ)"), 2.6f);
	if (bInventoryOpen) RefreshInventoryUI();
}

void ARanPlayerController::HandleDisguiseResult(bool bIsCleanser, int32 FeedbackCode)
{
	const bool bOk = (FeedbackCode == 0 || FeedbackCode == 1);
	const FString Title = bIsCleanser ? TEXT("ล้างชุดคลุม (Cleanser)") : TEXT("สวมชุดคลุม (Disguise)");
	ShowSoftBanner(bOk ? 0 : 3, Title, bOk ? TEXT("ดำเนินการเรียบร้อยแล้ว") : TEXT("ไม่สามารถดำเนินการกับไอเท็มนี้ได้"), 2.6f);
	if (bInventoryOpen) RefreshInventoryUI();
	if (bCharacterOpen) RefreshCharacterUI();
}

void ARanPlayerController::HandleResetSkillStatsResult(int32 FeedbackCode, int32 ItemNum, int32 StatsPoint)
{
	(void)ItemNum;
	if (FeedbackCode == 0 || FeedbackCode == 1)
	{
		LocalCharProfile.StatsPoint = StatsPoint;
		ShowSoftBanner(0, TEXT("รีเซ็ตสเตตัส / สกิลสำเร็จ"), FString::Printf(TEXT("แต้มคงเหลือปัจจุบัน: %d"), StatsPoint), 2.8f);
	}
	else
	{
		ShowSoftBanner(3, TEXT("รีเซ็ตไม่สำเร็จ"), TEXT("กรุณาถอดอุปกรณ์หรือตรวจสอบเงื่อนไขก่อนรีเซ็ต"), 2.6f);
	}
	if (bCharacterOpen) RefreshCharacterUI();
	if (bSkillWindowOpen) RefreshSkillWindowUI();
}

void ARanPlayerController::HandlePetGiveFoodResult(int32 FeedbackCode, int32 PetID, int32 NewFullness)
{
	(void)PetID;
	const bool bOk = (FeedbackCode == 0 || FeedbackCode == 1);
	ShowSoftBanner(bOk ? 0 : 3, TEXT("ให้อาหารสัตว์เลี้ยง"), bOk ? FString::Printf(TEXT("ความอิ่มปัจจุบัน: %d"), NewFullness) : TEXT("ไม่สามารถให้อาหารสัตว์เลี้ยงได้"), 2.4f);
	if (bInventoryOpen) RefreshInventoryUI();
}

void ARanPlayerController::HandleVehicleGiveBatteryResult(int32 FeedbackCode, int32 VehicleID, int32 NewBatteryFullness)
{
	(void)VehicleID;
	const bool bOk = (FeedbackCode == 0 || FeedbackCode == 1);
	ShowSoftBanner(bOk ? 0 : 3, TEXT("เติมพลังงานพาหนะ"), bOk ? FString::Printf(TEXT("พลังงานปัจจุบัน: %d"), NewBatteryFullness) : TEXT("ไม่สามารถเติมพลังงานพาหนะได้"), 2.4f);
	if (bInventoryOpen) RefreshInventoryUI();
	if (bVehicleWindowOpen) RefreshVehicleWindowUI();
}

void ARanPlayerController::HandleArmSubChanged(bool bUseArmSub)
{
	bPhaseBMockUseArmSub = bUseArmSub;
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		const int32 MainSlot = bUseArmSub ? 11 : 5;
		const int32 SubSlot = bUseArmSub ? 12 : 6;
		FRanPutOnItemInfo MainEq, SubEq;
		const bool bHasMain = Net && Net->GetEquippedPutOnItem(MainSlot, MainEq) && MainEq.IsValid();
		const bool bHasSub = Net && Net->GetEquippedPutOnItem(SubSlot, SubEq) && SubEq.IsValid();
		const bool bFemaleChar = RanChar->IsFemaleCharacter();
		const bool bSubIsAmmo = bHasSub && Net && Net->IsAmmoItem(SubEq.MainID, SubEq.SubID);
		bool bEquippedDualLeft = false;
		if (bHasMain)
		{
			const int32 EffM = (MainEq.DisguiseMainID >= 0 && MainEq.DisguiseSubID >= 0) ? MainEq.DisguiseMainID : MainEq.MainID;
			const int32 EffS = (MainEq.DisguiseMainID >= 0 && MainEq.DisguiseSubID >= 0) ? MainEq.DisguiseSubID : MainEq.SubID;
			const FString GearAsset = Net->GetItemCpsAssetForGender(EffM, EffS, bFemaleChar);
			const FString WeaponCps = Net->GetItemCpsFileNameForGender(EffM, EffS, bFemaleChar);
			const FString GearTok = (!WeaponCps.IsEmpty() && WeaponCps.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
				? WeaponCps
				: (!GearAsset.IsEmpty() ? GearAsset : WeaponCps);
			const int32 Archetype = FRanCharacterAppearance::DetectWeaponArchetype(LocalCharProfile.ClassFlags, WeaponCps, GearAsset);
			const int32 AniSub = Net->ComputeWeaponAniSubType(MainEq.MainID, MainEq.SubID, bHasSub ? SubEq.MainID : -1, bHasSub ? SubEq.SubID : -1);
			RanChar->SetWeaponType(Archetype);
			RanChar->SetWeaponAniSubType(AniSub);
			if (!GearTok.IsEmpty()) RanChar->SetCustomWeaponMesh(GearTok, Archetype);
			RanChar->SetWeaponVisible(true);

			const FString DualLAsset = Net->GetItemCpsLeftAssetForGender(EffM, EffS, bFemaleChar);
			const FString DualLCps = Net->GetItemCpsLeftFileNameForGender(EffM, EffS, bFemaleChar);
			const FString DualLTok = (!DualLCps.IsEmpty() && DualLCps.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
				? DualLCps
				: (!DualLAsset.IsEmpty() ? DualLAsset : DualLCps);
			if (!DualLTok.IsEmpty())
			{
				RanChar->SetLeftWeaponVisible(true, DualLTok);
				bEquippedDualLeft = true;
			}
		}
		else
		{
			RanChar->SetWeaponAniSubType(0);
			RanChar->SetWeaponVisible(false);
		}
		if (bHasSub && !bSubIsAmmo)
		{
			const int32 EffLM = (SubEq.DisguiseMainID >= 0 && SubEq.DisguiseSubID >= 0) ? SubEq.DisguiseMainID : SubEq.MainID;
			const int32 EffLS = (SubEq.DisguiseMainID >= 0 && SubEq.DisguiseSubID >= 0) ? SubEq.DisguiseSubID : SubEq.SubID;
			const FString SubAsset = Net->GetItemCpsAssetForGender(EffLM, EffLS, bFemaleChar);
			const FString SubCps = Net->GetItemCpsFileNameForGender(EffLM, EffLS, bFemaleChar);
			const FString SubTok = (!SubCps.IsEmpty() && SubCps.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
				? SubCps
				: (!SubAsset.IsEmpty() ? SubAsset : SubCps);
			RanChar->SetLeftWeaponVisible(!SubTok.IsEmpty(), SubTok);
		}
		else if (!bEquippedDualLeft)
		{
			RanChar->SetLeftWeaponVisible(false);
		}
	}
	if (bCharacterOpen) RefreshCharacterUI();
}

void ARanPlayerController::HandleSocialFeedback(const FString& Domain, int32 FeedbackCode, const FString& TargetName)
{
	UE_LOG(LogTemp, Log, TEXT("[SocialFB] Domain=%s Code=%d Target=%s"), *Domain, FeedbackCode, *TargetName);
	if (Domain.Equals(TEXT("Friend"), ESearchCase::IgnoreCase))
	{
		if (ParityWindows.IsValid()) ParityWindows->RefreshFriendWindow(this);
	}
	else if (Domain.Equals(TEXT("Party"), ESearchCase::IgnoreCase))
	{
		if (ParityWindows.IsValid()) ParityWindows->RefreshPartyWindow(this);
		RefreshPartyOverlayHUD();
	}
	else if (Domain.Contains(TEXT("Club"), ESearchCase::IgnoreCase))
	{
		RefreshPhase3EconomyUI();
	}
}

void ARanPlayerController::HandleClubAuthorityAsk()
{
	bClubAuthorityAskOpen = true;
	bClubFullWindowOpen = true;
	if (ClubAuthorityAskText.IsValid())
	{
		ClubAuthorityAskText->SetText(FText::FromString(TEXT("หัวหน้าคลับขอโอนตำแหน่งหัวหน้าคลับให้กับคุณ — ต้องการยอมรับหรือไม่?")));
	}
	RefreshUIState();
}

void ARanPlayerController::HandleClubAuthorityChanged(int32 FeedbackCode, int32 NewMasterCharID)
{
	bClubAuthorityAskOpen = false;
	if (NewMasterCharID > 0)
	{
		LocalClubInfo.MasterID = NewMasterCharID;
		for (const FRanClubMemberInfo& CM : CachedClubMembersList)
		{
			if (CM.CharID == NewMasterCharID)
			{
				LocalClubInfo.MasterName = CM.MemberName;
				break;
			}
		}
	}
	ShowSoftBanner(FeedbackCode == 0 ? 0 : 3, TEXT("ตำแหน่งหัวหน้าคลับ"), FeedbackCode == 0 ? TEXT("เปลี่ยนหัวหน้าคลับเรียบร้อยแล้ว") : TEXT("ไม่สามารถโอนตำแหน่งหัวหน้าคลับได้"), 2.6f);
	RefreshPhase3EconomyUI();
	RefreshUIState();
}

void ARanPlayerController::HandleClubMemberNickUpdated(int32 FeedbackCode, const FString& NickName)
{
	if (FeedbackCode == 0 || FeedbackCode == 1)
	{
		LocalClubInfo.NickName = NickName;
		PhaseBMockClubNick = NickName;
		ShowSoftBanner(0, TEXT("ฉายาคลับ"), FString::Printf(TEXT("อัปเดตฉายาเป็น '%s'"), *NickName), 2.4f);
	}
	else
	{
		ShowSoftBanner(3, TEXT("ฉายาคลับ"), TEXT("ไม่สามารถเปลี่ยนฉายาได้"), 2.4f);
	}
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::HandleClubAllianceAsk(int32 ChiefCharID, const FString& ChiefName)
{
	PendingClubAllianceChiefID = ChiefCharID;
	PendingClubAllianceChiefName = ChiefName;
	bClubFullWindowOpen = true;
	if (ClubAllianceAskText.IsValid())
	{
		ClubAllianceAskText->SetText(FText::FromString(FString::Printf(TEXT("คลับ '%s' ขอเข้าร่วมพันธมิตรคลับ — ต้องการยอมรับหรือไม่?"), *ChiefName)));
	}
	RefreshUIState();
}

void ARanPlayerController::HandleClubAlliancesUpdated(const TArray<FRanClubAllianceEntry>& Alliances)
{
	(void)Alliances;
	RefreshPhase3EconomyUI();
}

void ARanPlayerController::SetupPhaseBTestMockUI()
{
	bPhaseBMockActive = true;
	LocalMoney = 1234567;
	LocalCharProfile.CharName = TEXT("SacredKnight");
	LocalCharProfile.Level = 185;
	LocalCharProfile.School = 0;

	LocalInventory.Empty();
	auto AddMockBag = [&](int32 X, int32 Y, int32 M, int32 S, int32 N, int32 Grade = 0, int32 DisM = -1, int32 DisS = -1)
	{
		FRanInvenItemInfo It;
		It.PosX = X; It.PosY = Y; It.MainID = M; It.SubID = S; It.TurnNum = N;
		It.cDAMAGE = Grade; It.cDEFENSE = Grade; It.DisguiseMainID = DisM; It.DisguiseSubID = DisS;
		LocalInventory.Add(It);
	};
	AddMockBag(0, 0, 0, 0, 1, 7, 15, 2);
	AddMockBag(1, 0, 0, 3, 1, 9);
	AddMockBag(2, 0, 0, 4, 50);
	AddMockBag(3, 0, 0, 5, 25);
	AddMockBag(4, 0, 0, 6, 10);
	AddMockBag(5, 0, 0, 7, 1);
	AddMockBag(0, 1, 0, 8, 3);
	AddMockBag(1, 1, 0, 9, 1);
	AddMockBag(2, 1, 0, 10, 1);
	AddMockBag(3, 1, 0, 11, 2);
	AddMockBag(4, 1, 0, 22, 1);
	AddMockBag(5, 1, 0, 23, 5);

	PhaseBMockPutOnItems.Init(FRanPutOnItemInfo(), 20);
	auto SetMockEq = [&](int32 Slot, int32 M, int32 S, int32 Grade, int32 DisM = -1, int32 DisS = -1)
	{
		FRanPutOnItemInfo Eq;
		Eq.SlotIndex = Slot; Eq.MainID = M; Eq.SubID = S; Eq.cDAMAGE = Grade; Eq.cDEFENSE = Grade;
		Eq.DisguiseMainID = DisM; Eq.DisguiseSubID = DisS;
		PhaseBMockPutOnItems[Slot] = Eq;
	};
	SetMockEq(0, 0, 0, 5, 15, 1);
	SetMockEq(1, 0, 1, 7, 15, 2);
	SetMockEq(2, 0, 2, 6);
	SetMockEq(3, 0, 3, 5);
	SetMockEq(4, 0, 4, 5);
	SetMockEq(5, 1, 0, 9, 15, 5);
	SetMockEq(6, 1, 1, 7);
	SetMockEq(7, 2, 0, 0);
	SetMockEq(8, 2, 1, 0);
	SetMockEq(9, 2, 2, 0);
	SetMockEq(10, 2, 3, 0);
	SetMockEq(11, 1, 2, 8);
	SetMockEq(12, 1, 3, 6);
	SetMockEq(13, 45, 0, 0);
	SetMockEq(14, 2, 4, 0);
	SetMockEq(15, 2, 5, 0);
	SetMockEq(16, 2, 6, 0);
	SetMockEq(17, 2, 7, 0);
	SetMockEq(18, 15, 8, 0);
	SetMockEq(19, 15, 9, 0);
	bPhaseBMockUseArmSub = true;

	bPhaseBMockHasHold = true;
	PhaseBMockHoldItem = LocalInventory[0];
	PhaseBMockHoldItem.TurnNum = 3;

	PhaseBMockStorageItems.Empty();
	for (int32 i = 0; i < 6; ++i)
	{
		FRanStorageItemInfo St;
		St.Channel = 0; St.PosX = i; St.PosY = 0; St.MainID = i % 3; St.SubID = i; St.TurnNum = i + 1;
		PhaseBMockStorageItems.Add(St);
	}
	bPhaseBMockStorageUnlocked[0] = bPhaseBMockStorageUnlocked[1] = bPhaseBMockStorageUnlocked[2] = bPhaseBMockStorageUnlocked[3] = true;
	bPhaseBMockStorageUnlocked[4] = false;

	MyTradeOfferSlots.Empty();
	PartnerTradeOfferSlots.Empty();
	for (int32 i = 0; i < 12; ++i)
	{
		FTradeOfferSlot MS; MS.PosX = i % 6; MS.PosY = i / 6; MS.MainID = i % 4; MS.SubID = i; MS.Label = FString::Printf(TEXT("Offer #%d"), i + 1);
		MyTradeOfferSlots.Add(MS);
		FTradeOfferSlot PS = MS; PS.Label = FString::Printf(TEXT("Partner #%d"), i + 1);
		PartnerTradeOfferSlots.Add(PS);
	}
	ActiveTradePartnerName = TEXT("PhoenixAlly");
	MyTradeGold = 50000;
	PartnerTradeGold = 75000;

	MyStallItems.Empty();
	ActiveBrowsePMarketItems.Empty();
	for (int32 i = 0; i < 6; ++i)
	{
		FRanPMarketItemInfo PM;
		PM.SellerGaeaID = CurrentGaeaID; PM.SaleX = i; PM.SaleY = 0; PM.MainID = 1; PM.SubID = i; PM.TurnNum = 2; PM.Price = 25000 * (i + 1);
		MyStallItems.Add(PM);
		PM.SellerGaeaID = 2001;
		ActiveBrowsePMarketItems.Add(PM);
	}

	LocalClubInfo.ClubID = 101;
	LocalClubInfo.ClubName = TEXT("SacredVanguard");
	LocalClubInfo.MasterID = 1001;
	LocalClubInfo.MasterName = TEXT("SacredKnight");
	LocalClubInfo.Rank = 5;
	LocalClubInfo.Notice = TEXT("Welcome to Phase B Club Management!");
	PhaseBMockClubNick = TEXT("ผู้พิทักษ์ประตู");
	CachedClubMembersList.Empty();
	{
		FRanClubMemberInfo M1; M1.CharID = 1001; M1.Flags = 1; M1.MemberName = TEXT("SacredKnight"); M1.bOnline = true; M1.Channel = 1; M1.MapMain = 2; CachedClubMembersList.Add(M1);
		FRanClubMemberInfo M2; M2.CharID = 1002; M2.Flags = 2; M2.MemberName = TEXT("MysticMage"); M2.bOnline = true; M2.Channel = 1; M2.MapMain = 22; CachedClubMembersList.Add(M2);
		FRanClubMemberInfo M3; M3.CharID = 1003; M3.Flags = 0; M3.MemberName = TEXT("PhoenixBlade"); M3.bOnline = false; M3.Channel = 0; M3.MapMain = 5; CachedClubMembersList.Add(M3);
	}
	PhaseBMockAlliances.Empty();
	{
		FRanClubAllianceEntry A1; A1.ClubID = 202; A1.ClubName = TEXT("PhoenixAlliance"); PhaseBMockAlliances.Add(A1);
	}

	FString PhaseBSub;
	FParse::Value(FCommandLine::Get(), TEXT("RanTestPhaseBPanel="), PhaseBSub);
	PhaseBSub = PhaseBSub.ToLower().TrimStartAndEnd();
	bCharacterOpen = true;
	bInventoryOpen = true;
	bTradeWindowOpen = (PhaseBSub.IsEmpty() || PhaseBSub == TEXT("trade"));
	bStorageOpen = (PhaseBSub == TEXT("locker"));
	bPMarketWindowOpen = (PhaseBSub == TEXT("pmarket"));
	bClubFullWindowOpen = (PhaseBSub == TEXT("club"));
	bItemBankOpen = (PhaseBSub.IsEmpty() || PhaseBSub == TEXT("social") || PhaseBSub == TEXT("bank"));

	RefreshCharacterUI();
	RefreshInventoryUI();
	RefreshPhase3EconomyUI();
	if (ParityWindows.IsValid())
	{
		if (PhaseBSub.IsEmpty() || PhaseBSub == TEXT("social"))
		{
			if (!ParityWindows->IsFriendWindowOpen()) ParityWindows->ToggleFriendWindow(this);
			if (!ParityWindows->IsPartyWindowOpen()) ParityWindows->TogglePartyWindow(this);
		}
		ParityWindows->RefreshFriendWindow(this);
		ParityWindows->RefreshPartyWindow(this);
		if (bItemBankOpen) ParityWindows->RefreshItemBankWindow(this);
	}
	AppendChatLine(TEXT("ข้อความทดสอบระบบแชท คลิกชื่อผู้ส่งเพื่อกระซิบ"), 0, TEXT("PhoenixAlly"), 1);
	RefreshUIState();
	RefreshFloatingHoldCursor();
}

void ARanPlayerController::TickGraphicsTestHook(float DeltaTime)
{
	if (!bGraphicsTestEnabled || bGraphicsTestDone)
	{
		return;
	}

	GraphicsTestTimer += DeltaTime;
	const float InitialDelay = bAutoTestMode ? 4.0f : 2.0f;
	if (GraphicsTestTimer < InitialDelay)
	{
		return;
	}
	if (bAutoTestMode && SpawnedCrows.Num() == 0 && GraphicsTestTimer < 8.0f)
	{
		return;
	}

	auto WriteStep9AuditLine = [this](const FString& Line, bool bAddToChat = true)
	{
		const FString AuditLogPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanStep9Audit.txt"));
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(AuditLogPath), true);
		FFileHelper::SaveStringToFile(
			Line + LINE_TERMINATOR,
			*AuditLogPath,
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
			&IFileManager::Get(),
			FILEWRITE_Append);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
		if (bAddToChat)
		{
			AppendChatLine(Line, 6);
		}
	};

	int32 SyncPatch = 83;
	int32 SyncGame = 1051;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			SyncPatch = Net->GetSyncedPatchVer();
			SyncGame = Net->GetSyncedGameVer();
		}
	}

	static bool bSyncAuditLogged = false;
	if (!bSyncAuditLogged)
	{
		bSyncAuditLogged = true;
		WriteStep9AuditLine(FString::Printf(TEXT("[Step9SyncAudit] SyncedPatchVer=%d SyncedGameVer=%d"), SyncPatch, SyncGame));
	}

	auto RunPresetAudit = [&](int32 PresetLevel, bool bIsFinalStep)
	{
		ActiveGraphicsQuality = FMath::Clamp(PresetLevel, 0, 3);
		FRanGraphicsOptimizer::ApplyQualityPreset(GetWorld(), ActiveGraphicsQuality, true, bGraphicsTestHasPreset);
		const int32 CulledCount = FRanGraphicsOptimizer::OptimizeWorldActorsAndCulling(GetWorld(), ActiveGraphicsQuality);
		RefreshSettingsUI();

		const FString AuditLine = FRanGraphicsOptimizer::FormatDiagnosticsLog(GetWorld());
		WriteStep9AuditLine(AuditLine);

		bool bExemptionsOk = true;
		float LocalPawnMaxLD = 0.0f;
		float OpaqueMaxLD = -1.0f;
		float AlphaMaxLD = -1.0f;

		if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
		{
			TInlineComponentArray<UPrimitiveComponent*> PlayerPrims;
			RanChar->GetComponents(PlayerPrims);
			for (const UPrimitiveComponent* Prim : PlayerPrims)
			{
				if (Prim)
				{
					LocalPawnMaxLD = FMath::Max(LocalPawnMaxLD, Prim->LDMaxDrawDistance);
					if (Prim->LDMaxDrawDistance != 0.0f)
					{
						bExemptionsOk = false;
						WriteStep9AuditLine(FString::Printf(
							TEXT("[Step9GraphicsAudit] LocalPlayer exemption failed on %s (LDMaxDrawDistance=%.1f)"),
							*Prim->GetName(), Prim->LDMaxDrawDistance));
					}
				}
			}
		}

		if (UWorld* W = GetWorld())
		{
			for (TActorIterator<AActor> It(W); It; ++It)
			{
				AActor* A = *It;
				if (!A) continue;
				TInlineComponentArray<UStaticMeshComponent*> SMCs;
				A->GetComponents(SMCs);
				for (const UStaticMeshComponent* SMC : SMCs)
				{
					if (!SMC) continue;
					const FString CName = SMC->GetName();
					if (CName.Equals(TEXT("RanExtraOpaqueComp"), ESearchCase::IgnoreCase))
					{
						OpaqueMaxLD = (OpaqueMaxLD < 0.0f) ? SMC->LDMaxDrawDistance : FMath::Max(OpaqueMaxLD, SMC->LDMaxDrawDistance);
						if (SMC->LDMaxDrawDistance != 0.0f)
						{
							bExemptionsOk = false;
							WriteStep9AuditLine(FString::Printf(
								TEXT("[Step9GraphicsAudit] Map exemption failed on %s.%s (LDMaxDrawDistance=%.1f)"),
								*A->GetName(), *CName, SMC->LDMaxDrawDistance));
						}
					}
					else if (CName.Equals(TEXT("RanExtraAlphaComp"), ESearchCase::IgnoreCase))
					{
						AlphaMaxLD = (AlphaMaxLD < 0.0f) ? SMC->LDMaxDrawDistance : FMath::Max(AlphaMaxLD, SMC->LDMaxDrawDistance);
						if (SMC->LDMaxDrawDistance != 0.0f)
						{
							bExemptionsOk = false;
							WriteStep9AuditLine(FString::Printf(
								TEXT("[Step9GraphicsAudit] Map exemption failed on %s.%s (LDMaxDrawDistance=%.1f)"),
								*A->GetName(), *CName, SMC->LDMaxDrawDistance));
						}
					}
				}
			}
		}

		WriteStep9AuditLine(FString::Printf(
			TEXT("[Step9GraphicsAudit] Exemptions Preset=%d LocalPawnLDMax=%.1f RanExtraOpaqueLDMax=%.1f RanExtraAlphaLDMax=%.1f ExemptionsOK=%d"),
			ActiveGraphicsQuality, LocalPawnMaxLD, OpaqueMaxLD, AlphaMaxLD, bExemptionsOk ? 1 : 0));

		const FRanGraphicsStats S = FRanGraphicsOptimizer::GetCurrentStats(GetWorld());
		static const int32 ExpectedPool[4] = { 512, 1024, 1536, 2560 };
		static const float ExpectedViewDist[4] = { 0.55f, 0.75f, 1.00f, 1.25f };
		static const int32 ExpectedBias[4] = { 2, 1, 0, 0 };
		static const int32 ExpectedLumen[4] = { 0, 1, 1, 1 };
		const int32 ExpectedLumenVal = FRanGraphicsOptimizer::IsLumenSupportedByActiveRHI() ? ExpectedLumen[ActiveGraphicsQuality] : 0;
		const bool bCVarsOk = (S.StreamingPoolMB == ExpectedPool[ActiveGraphicsQuality])
			&& FMath::IsNearlyEqual(S.ViewDistanceScale, ExpectedViewDist[ActiveGraphicsQuality], 0.01f)
			&& (S.SkeletalMeshLODBias == ExpectedBias[ActiveGraphicsQuality])
			&& ((S.bLumenEnabled ? 1 : 0) == ExpectedLumenVal);

		const double EffDt = FMath::Max(0.0001, FMath::Max(static_cast<double>(DeltaTime), FApp::GetDeltaTime()));
		const double FrameMs = EffDt * 1000.0;
		const double Fps = 1.0 / EffDt;

		WriteStep9AuditLine(FString::Printf(
			TEXT("[Step9GraphicsAudit] Verify Preset=%d CVarsOK=%d ExemptionsOK=%d CulledComps=%d FrameMs=%.2f FPS=%.1f"),
			ActiveGraphicsQuality, bCVarsOk ? 1 : 0, bExemptionsOk ? 1 : 0, CulledCount, FrameMs, Fps));

		if (bIsFinalStep)
		{
			if (GraphicsStatusTextBlock.IsValid())
			{
				if (UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings())
				{
					const FIntPoint Res = GUS->GetScreenResolution();
					const TCHAR* ModeStr = (GUS->GetFullscreenMode() == EWindowMode::Fullscreen) ? TEXT("Fullscreen") : TEXT("Windowed");
					const TCHAR* VSyncStr = GUS->IsVSyncEnabled() ? TEXT("On") : TEXT("Off");
					const float FpsLim = GUS->GetFrameRateLimit();
					const FString FpsStr = (FpsLim <= 0.1f) ? TEXT("Max") : FString::Printf(TEXT("%d"), FMath::RoundToInt(FpsLim));
					GraphicsStatusTextBlock->SetText(FText::FromString(FString::Printf(
						TEXT("Quality: %s (%dMB) | %dx%d | %s | VSync: %s | FPS: %s | Audit:%s Culled=%d"),
						*S.PresetName, S.StreamingPoolMB, Res.X, Res.Y, ModeStr, VSyncStr, *FpsStr,
						(bCVarsOk && bExemptionsOk) ? TEXT("PASS") : TEXT("WARN"), CulledCount)));
				}
			}
			ShowSoftBanner(
				(bCVarsOk && bExemptionsOk) ? 0 : 3,
				FString::Printf(TEXT("Step 9 Audit: %s (%dMB)"), *S.PresetName, S.StreamingPoolMB),
				FString::Printf(TEXT("Culled=%d | Sync=%d/%d | %.1fms (%.0f FPS)"), CulledCount, SyncPatch, SyncGame, FrameMs, Fps),
				4.0f);
		}
	};

	if (bGraphicsTestHasPreset)
	{
		RunPresetAudit(GraphicsTestForcedPreset, true);
		bGraphicsTestDone = true;
		return;
	}

	const float StepThreshold = InitialDelay + (static_cast<float>(GraphicsTestCycleIndex) * 0.75f);
	if (GraphicsTestTimer >= StepThreshold)
	{
		const bool bIsFinal = (GraphicsTestCycleIndex == 3);
		RunPresetAudit(GraphicsTestCycleIndex, bIsFinal);
		GraphicsTestCycleIndex++;
		if (GraphicsTestCycleIndex > 3)
		{
			bGraphicsTestDone = true;
			const double EffDt = FMath::Max(0.0001, FMath::Max(static_cast<double>(DeltaTime), FApp::GetDeltaTime()));
			WriteStep9AuditLine(FString::Printf(
				TEXT("[Step9GraphicsAudit] CycleComplete=1 FinalPreset=%d FrameMs=%.2f FPS=%.1f"),
				ActiveGraphicsQuality, EffDt * 1000.0, 1.0 / EffDt));
		}
	}
}

void ARanPlayerController::TickPerfBenchHook(float DeltaTime)
{
	if (UIPhase != 2 || bPerfBenchDone || !FParse::Param(FCommandLine::Get(), TEXT("RanTestPerfBench")))
	{
		return;
	}

	PerfBenchTimer += DeltaTime;
	// Wait 2.0s settle (allow streaming, grass, shaders & PSOs to stabilize), then sample 2.5s
	if (PerfBenchTimer < 2.0f)
	{
		return;
	}

	if (!GActivePerfBenchChart.IsValid() && GEngine)
	{
		GActivePerfBenchChart = MakeShared<FPerformanceTrackingChart>(FDateTime::UtcNow(), TEXT("RanPerfBench"));
		GActivePerfBenchChart->StartCharting();
		GEngine->AddPerformanceDataConsumer(GActivePerfBenchChart);
	}

	const double SafeDt = FMath::Clamp(static_cast<double>(DeltaTime), 0.0005, 0.25);
	PerfBenchSampleTime += SafeDt;
	PerfBenchFrameCount++;

	if (PerfBenchSampleTime < 2.5)
	{
		return;
	}

	// If -RanTestStyle3Audit is also set, wait for Style3Audit to log first (~3.9s) so logs stay ordered
	if (FParse::Param(FCommandLine::Get(), TEXT("RanTestStyle3Audit")) && !bStyle3AuditLogged && PerfBenchTimer < 5.0f)
	{
		return;
	}

	bPerfBenchDone = true;

	double AvgFPS = static_cast<double>(PerfBenchFrameCount) / FMath::Max(0.001, PerfBenchSampleTime);
	double AvgFrameMs = (PerfBenchSampleTime / static_cast<double>(FMath::Max(1, PerfBenchFrameCount))) * 1000.0;
	double AvgGameMs = 0.0;
	double AvgRenderMs = 0.0;
	double AvgGpuMs = 0.0;
	int32 AvgDrawCalls = 0;

	if (GActivePerfBenchChart.IsValid())
	{
		GActivePerfBenchChart->StopCharting();
		if (GEngine)
		{
			GEngine->RemovePerformanceDataConsumer(GActivePerfBenchChart);
		}
		const int64 ChartFrames = GActivePerfBenchChart->GetNumFrames();
		const double ChartTime = GActivePerfBenchChart->GetTotalTime();
		if (ChartFrames > 0 && ChartTime > 0.0)
		{
			const double FCount = static_cast<double>(ChartFrames);
			AvgFPS = FCount / ChartTime;
			AvgFrameMs = (ChartTime / FCount) * 1000.0;
			AvgGameMs = (GActivePerfBenchChart->TotalFrameTime_GameThread / FCount) * 1000.0;
			AvgRenderMs = (GActivePerfBenchChart->TotalFrameTime_RenderThread / FCount) * 1000.0;
			AvgGpuMs = (GActivePerfBenchChart->TotalFrameTime_GPU / FCount) * 1000.0;
			AvgDrawCalls = FMath::RoundToInt(static_cast<double>(GActivePerfBenchChart->TotalDrawCalls) / FCount);
		}
		GActivePerfBenchChart.Reset();
	}

	if (GEngine && (AvgGameMs <= 0.0 || AvgRenderMs <= 0.0))
	{
		TArray<float> UnitTimes;
		GEngine->GetAverageUnitTimes(UnitTimes);
		// Engine::GetAverageUnitTimes returns [FrameTime, GameThreadTime, RenderThreadTime, GPUFrameTime] in ms
		if (UnitTimes.Num() >= 4)
		{
			if (AvgGameMs <= 0.0) AvgGameMs = UnitTimes[1];
			if (AvgRenderMs <= 0.0) AvgRenderMs = UnitTimes[2];
			if (AvgGpuMs <= 0.0) AvgGpuMs = UnitTimes[3];
		}
	}

	double VramMB = 0.0;
	if (IStreamingManager::HasShutdown() == false)
	{
		IRenderAssetStreamingManager& TexMgr = IStreamingManager::Get().GetTextureStreamingManager();
		const int64 PoolBytes = TexMgr.GetPoolSize();
		const int64 ReqBytes = TexMgr.GetRequiredPoolSize();
		if (ReqBytes > 0)
		{
			const int64 EffectiveBytes = (PoolBytes > 0) ? FMath::Min(PoolBytes, ReqBytes) : ReqBytes;
			VramMB = static_cast<double>(EffectiveBytes) / (1024.0 * 1024.0);
		}
	}
	if (VramMB <= 1.0)
	{
		const FPlatformMemoryStats MemStats = FPlatformMemory::GetStats();
		VramMB = static_cast<double>(MemStats.UsedPhysical) / (1024.0 * 1024.0);
	}

	const FString BenchLine = FString::Printf(
		TEXT("[PerfBench] Preset=%d FPS=%.1f FrameMs=%.2f GameMs=%.2f RenderMs=%.2f GPUMs=%.2f VRAM_MB=%.1f DrawCalls=%d"),
		ActiveGraphicsQuality, AvgFPS, AvgFrameMs, AvgGameMs, AvgRenderMs, AvgGpuMs, VramMB, AvgDrawCalls);

	UE_LOG(LogTemp, Display, TEXT("%s"), *BenchLine);
	AppendChatLine(BenchLine, 6);

	const FString BenchLogPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanPerfBench.txt"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(BenchLogPath), true);
	FFileHelper::SaveStringToFile(
		BenchLine + LINE_TERMINATOR,
		*BenchLogPath,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
		&IFileManager::Get(),
		FILEWRITE_Append);

	FString ShotArg;
	const bool bHasShot = FParse::Value(FCommandLine::Get(), TEXT("RanTestShot="), ShotArg) && !ShotArg.TrimStartAndEnd().IsEmpty();
	if (!bHasShot && !bAutoTestMode)
	{
		FGenericPlatformMisc::RequestExit(false);
	}
}

void ARanPlayerController::RefreshPhotoModeUI()
{
	ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn());
	const float CurZoom = RanChar ? RanChar->GetCameraArmLength() : 380.0f;
	const FString DofStr = (PhotoModeApertureFstop <= 0.1f)
		? TEXT("Off")
		: FString::Printf(TEXT("f/%.1f"), PhotoModeApertureFstop);

	if (PhotoModeStatusText.IsValid())
	{
		PhotoModeStatusText->SetText(FText::FromString(FString::Printf(
			TEXT("Zoom: %.0fcm | DoF: %s | Focal: %.0fcm | Drag RMB: Orbit | Wheel: Zoom"),
			CurZoom, *DofStr, PhotoModeFocalDist)));
	}
	if (PhotoModeMoodBtnText.IsValid())
	{
		const TCHAR* MoodName = (LightingMood == 1) ? TEXT("Golden Hour") : ((LightingMood == 2) ? TEXT("Night") : TEXT("Day"));
		PhotoModeMoodBtnText->SetText(FText::FromString(FString::Printf(TEXT("Mood [N]: %s"), MoodName)));
	}
}

void ARanPlayerController::TogglePhotoMode()
{
	bPhotoModeActive = !bPhotoModeActive;
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.55f);

	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		if (bPhotoModeActive)
		{
			PhotoModeFocalDist = FMath::Clamp(RanChar->GetCameraArmLength(), 95.0f, 1600.0f);
			if (PhotoModeApertureFstop <= 0.1f)
			{
				PhotoModeApertureFstop = 2.8f;
			}
			const float EffAperture = (bCharRimAndDofEnabled && ActiveGraphicsQuality >= 2) ? PhotoModeApertureFstop : 0.0f;
			RanChar->SetPhotoModeActive(true, PhotoModeFocalDist, EffAperture);
		}
		else
		{
			RanChar->SetPhotoModeActive(false);
		}
	}

	RefreshUIState();
	UE_LOG(LogTemp, Display, TEXT("[M2PhotoMode] Active=%d Focal=%.0f Aperture=%.1f Mood=%d"),
		bPhotoModeActive ? 1 : 0, PhotoModeFocalDist, PhotoModeApertureFstop, LightingMood);
}

FReply ARanPlayerController::OnPhotoModeZoomStepClicked(float DeltaZoom)
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.45f);
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		const float NewZoom = FMath::Clamp(RanChar->GetCameraArmLength() + DeltaZoom, 95.0f, 1400.0f);
		PhotoModeFocalDist = NewZoom;
		RanChar->UpdatePhotoModeCameraSettings(NewZoom, PhotoModeFocalDist, PhotoModeApertureFstop);
	}
	RefreshPhotoModeUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnPhotoModeApertureClicked(float Fstop)
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.45f);
	PhotoModeApertureFstop = (Fstop <= 0.1f) ? 0.0f : FMath::Clamp(Fstop, 1.2f, 16.0f);
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->UpdatePhotoModeCameraSettings(RanChar->GetCameraArmLength(), PhotoModeFocalDist, PhotoModeApertureFstop);
	}
	RefreshPhotoModeUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnPhotoModeFocalStepClicked(float DeltaFocal)
{
	PlayRanSfx(TEXT("SFX_Ran_Click"), 0.45f);
	PhotoModeFocalDist = FMath::Clamp(PhotoModeFocalDist + DeltaFocal, 60.0f, 3000.0f);
	if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
	{
		RanChar->UpdatePhotoModeCameraSettings(RanChar->GetCameraArmLength(), PhotoModeFocalDist, PhotoModeApertureFstop);
	}
	RefreshPhotoModeUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnPhotoModeMoodCycleClicked()
{
	OnCycleLightingMoodClicked();
	RefreshPhotoModeUI();
	return FReply::Handled();
}

FReply ARanPlayerController::OnPhotoModeExitClicked()
{
	if (bPhotoModeActive)
	{
		TogglePhotoMode();
	}
	return FReply::Handled();
}

void ARanPlayerController::TickM2CliHooks(float DeltaTime)
{
	M2CliTimer += DeltaTime;

	// 1. -RanTestBossMesh=<stem>: spawn remastered/rigged Boss right in front of local pawn
	FString BossStem;
	if (UIPhase == 2 && !bM2CliBossSpawned && M2CliTimer >= 0.35f
		&& FParse::Value(FCommandLine::Get(), TEXT("RanTestBossMesh="), BossStem))
	{
		BossStem = BossStem.TrimStartAndEnd();
		if (!BossStem.IsEmpty())
		{
			bM2CliBossSpawned = true;
			if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				const FVector PlayerPos = RanChar->GetActorLocation();
				const FVector Fwd = RanChar->GetActorForwardVector().GetSafeNormal2D();
				const FVector SpawnXY = PlayerPos + (Fwd.IsNearlyZero() ? FVector(250.0, 0.0, 0.0) : Fwd * 250.0);
				double FloorZ = PlayerPos.Z - 52.0;
				FRanRemotePlayerManager::FindWalkableFloorZ(
					GetWorld(), SpawnXY.X, SpawnXY.Y,
					PlayerPos.Z + 450.0, PlayerPos.Z - 650.0, PlayerPos.Z - 52.0,
					RanChar, FloorZ);
				const FVector BossPos(SpawnXY.X, SpawnXY.Y, FloorZ + 52.0);

				UTextRenderComponent* Nameplate = nullptr;
				USkeletalMeshComponent* SkelMesh = nullptr;
				UMaterialInstanceDynamic* BodyMat = nullptr;
				if (AActor* BossActor = SpawnStylizedHumanoid(
					BossPos, BossMonsterTex.Get(), FLinearColor(0.65f, 0.14f, 0.72f),
					BossStem, FColor(255, 95, 220), TEXT("CROW_991001"), 1.28f, false,
					Nameplate, SkelMesh, BodyMat))
				{
					BossActor->SetActorRotation(FRotator(0.0f, (PlayerPos - BossPos).Rotation().Yaw, 0.0f));
					FString MeshPath = FRanCharacterAppearance::ResolveHeroBossRigMeshPath(BossStem);
					if (MeshPath.IsEmpty())
					{
						FString CleanStem = BossStem.ToLower();
						if (!CleanStem.StartsWith(TEXT("skm_")))
						{
							const FString MxfCand = FString::Printf(
								TEXT("/Game/RanChars/CrowsRigged/SKM_CrowMxf_%s/SKM_CrowMxf_%s/SkeletalMeshes/SKM_CrowMxf_%s.%s"),
								*CleanStem, *CleanStem, *CleanStem, *(FString(TEXT("SKM_CrowMxf_")) + CleanStem));
							if (LoadObject<USkeletalMesh>(nullptr, *MxfCand))
							{
								MeshPath = MxfCand;
							}
							else
							{
								MeshPath = FString::Printf(
									TEXT("/Game/RanChars/CrowsRigged/SKM_Crow_%s/SKM_Crow_%s/SkeletalMeshes/SKM_Crow_%s.%s"),
									*CleanStem, *CleanStem, *CleanStem, *(FString(TEXT("SKM_Crow_")) + CleanStem));
							}
						}
					}

					if (SkelMesh && !MeshPath.IsEmpty())
					{
						if (USkeletalMesh* BossSkel = LoadObject<USkeletalMesh>(nullptr, *MeshPath))
						{
							SkelMesh->SetSkeletalMesh(BossSkel);
							SkelMesh->SetVisibility(true, true);
							const bool bEnableShadows = (ActiveGraphicsQuality >= 1);
							FRanCharacterAppearance::ApplyContactAndCapsuleShadows(SkelMesh, bEnableShadows, bEnableShadows, 0.25f);
							if (!FRanNpcAnimHelper::PlayEntityClip(SkelMesh, TEXT("Idle"), true, 1.0f, 1.28f))
							{
								FRanNpcAnimHelper::NormalizeRiggedComponent(SkelMesh, 1.28f, true);
							}
							const FString BossAuditLine = FString::Printf(
								TEXT("[M2BossAudit] Stem=%s Mesh=%s Scale=1.28x GroundedZ=%.1f"),
								*BossStem, *BossSkel->GetName(), BossPos.Z);
							UE_LOG(LogTemp, Display, TEXT("%s"), *BossAuditLine);
							const FString AuditLogPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanStyle3Audit.txt"));
							IFileManager::Get().MakeDirectory(*FPaths::GetPath(AuditLogPath), true);
							FFileHelper::SaveStringToFile(
								BossAuditLine + LINE_TERMINATOR,
								*AuditLogPath,
								FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
								&IFileManager::Get(),
								FILEWRITE_Append);
						}
					}

					FSyncedEntity E;
					E.Actor = BossActor;
					E.Nameplate = Nameplate;
					E.SkelMesh = SkelMesh;
					E.BodyMat = BodyMat;
					E.TargetUEPos = BossPos;
					E.DisplayName = BossStem;
					E.CrowType = 2;
					E.bIsBoss = true;
					E.EntityID = 991001;
					E.NowHP = 50000;
					E.MaxHP = 50000;
					SpawnedCrows.Add(991001, E);
				}

				float DummyDist = 0.0f;
				if (!FParse::Value(FCommandLine::Get(), TEXT("RanTestCameraDist="), DummyDist))
				{
					if (UWorld* World = GetWorld())
					{
						if (AActor* ExistingBoss = SpawnedCrows.Contains(991001) ? SpawnedCrows[991001].Actor.Get() : nullptr)
						{
							const FVector BossLoc = ExistingBoss->GetActorLocation();
							FBox BossBounds = ExistingBoss->GetComponentsBoundingBox(true);
							if (SkelMesh && SkelMesh->Bounds.BoxExtent.Z > 1.0f)
							{
								BossBounds = SkelMesh->Bounds.GetBox();
							}
							const float BossExtentZ = BossBounds.IsValid ? static_cast<float>(BossBounds.GetExtent().Z) : 95.0f;
							const float BossCenterZ = BossBounds.IsValid ? static_cast<float>(BossBounds.GetCenter().Z) : static_cast<float>(BossLoc.Z + 62.0);
							const float CamDist = FMath::Max(340.0f, BossExtentZ * 2.9f);
							const FVector BossFwd = ExistingBoss->GetActorForwardVector().GetSafeNormal2D();
							const FVector BossRight = ExistingBoss->GetActorRightVector().GetSafeNormal2D();
							const FVector CamLoc = BossLoc + (BossFwd.IsNearlyZero() ? FVector(-1.0, 0.0, 0.0) : BossFwd) * CamDist + BossRight * (CamDist * 0.24f) + FVector(0.0, 0.0, BossExtentZ * 0.32f + 16.0f);
							const FVector LookAt(BossLoc.X, BossLoc.Y, BossCenterZ);
							const FRotator CamRot = (LookAt - CamLoc).Rotation();
							FActorSpawnParameters CamSP;
							CamSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
							CamSP.ObjectFlags |= RF_Transient;
							if (ACameraActor* BossCam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), CamLoc, CamRot, CamSP))
							{
								BossCam->GetCameraComponent()->bConstrainAspectRatio = false;
								M2TestCameraActor = BossCam;
								SetViewTarget(BossCam);
							}
						}
					}
				}
			}
		}
	}

	// 1b. -RanTestGrade=<N> / -RanTestWeapon=<N>: re-apply early (0.45s so aura shaders pre-compile) and after PutOn sync (3.60s)
	if (UIPhase == 2)
	{
		int32 CliWep = -1;
		int32 CliGrade = -1;
		const bool bHasCliWep = FParse::Value(FCommandLine::Get(), TEXT("RanTestWeapon="), CliWep);
		const bool bHasCliGrade = FParse::Value(FCommandLine::Get(), TEXT("RanTestGrade="), CliGrade);
		static bool bM2EarlyWeaponApplied = false;
		if ((bHasCliWep || bHasCliGrade) && !bM2EarlyWeaponApplied && M2CliTimer >= 0.45f)
		{
			bM2EarlyWeaponApplied = true;
			if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				if (bHasCliWep)
				{
					RanChar->SetWeaponType(CliWep);
				}
				RanChar->SetWeaponVisible(true);
				if (bHasCliGrade)
				{
					RanChar->SetWeaponUpgradeAura(CliGrade);
				}
			}
		}
		if ((bHasCliWep || bHasCliGrade) && !bM2CliWeaponGradeSynced && M2CliTimer >= 3.60f)
		{
			bM2CliWeaponGradeSynced = true;
			if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
			{
				if (bHasCliWep && RanChar->GetWeaponClassIdx() != CliWep)
				{
					RanChar->SetWeaponType(CliWep);
				}
				RanChar->SetWeaponVisible(true);
				if (bHasCliGrade)
				{
					RanChar->SetWeaponUpgradeAura(CliGrade);
				}
			}
		}
	}

	// 1c. -RanTestNpcTalk + -RanTestCloseUp: frame talking NPC directly with Soft DoF so NPC Talk + DoF are clearly visible
	if (UIPhase == 2 && !bM2CliNpcCamFramed && bNpcDialogOpen && M2CliTimer >= 3.55f
		&& FParse::Param(FCommandLine::Get(), TEXT("RanTestNpcTalk"))
		&& FParse::Param(FCommandLine::Get(), TEXT("RanTestCloseUp")))
	{
		if (AActor* NpcActor = SelectedTargetActor.Get())
		{
			bM2CliNpcCamFramed = true;
			if (UWorld* World = GetWorld())
			{
				const FVector NpcPos = NpcActor->GetActorLocation();
				const FVector NpcFwd = NpcActor->GetActorForwardVector().GetSafeNormal2D();
				const FVector NpcRight = NpcActor->GetActorRightVector().GetSafeNormal2D();
				const FVector CamLoc = NpcPos + (NpcFwd.IsNearlyZero() ? FVector(155.0, 0.0, 0.0) : NpcFwd * 155.0) + NpcRight * 45.0 + FVector(0.0, 0.0, 38.0);
				const FVector LookAt = NpcPos + FVector(0.0, 0.0, 28.0);
				const FRotator CamRot = (LookAt - CamLoc).Rotation();
				FActorSpawnParameters CamSP;
				CamSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				CamSP.ObjectFlags |= RF_Transient;
				if (ACameraActor* NpcCam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), CamLoc, CamRot, CamSP))
				{
					UCameraComponent* CC = NpcCam->GetCameraComponent();
					CC->bConstrainAspectRatio = false;
					if (bCharRimAndDofEnabled && ActiveGraphicsQuality >= 2)
					{
						CC->PostProcessBlendWeight = 1.0f;
						CC->PostProcessSettings.bOverride_DepthOfFieldFstop = true;
						CC->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true;
						CC->PostProcessSettings.bOverride_DepthOfFieldSensorWidth = true;
						CC->PostProcessSettings.DepthOfFieldFstop = 2.6f;
						CC->PostProcessSettings.DepthOfFieldFocalDistance = static_cast<float>(FVector::Dist(CamLoc, LookAt));
						CC->PostProcessSettings.DepthOfFieldSensorWidth = 36.0f;
					}
					M2TestCameraActor = NpcCam;
					SetViewTarget(NpcCam);
				}
			}
		}
	}

	// 2. -RanTestPhotoMode: enter Photo Mode after RanTestCloseUp/Weapon/Armor settle (3.65s)
	if (UIPhase == 2 && !bM2CliPhotoTriggered && M2CliTimer >= 3.65f
		&& FParse::Param(FCommandLine::Get(), TEXT("RanTestPhotoMode")))
	{
		bM2CliPhotoTriggered = true;
		if (!bPhotoModeActive)
		{
			TogglePhotoMode();
		}
	}

	// 3. -RanTestCharSelect + -RanTestShot=: handle screenshot capture in UIPhase==1 (since TickStyle3CliHooks only runs in UIPhase==2)
	FString ShotArg;
	if (UIPhase == 1 && FParse::Param(FCommandLine::Get(), TEXT("RanTestCharSelect"))
		&& FParse::Value(FCommandLine::Get(), TEXT("RanTestShot="), ShotArg) && !ShotArg.TrimStartAndEnd().IsEmpty())
	{
		if (M2CliTimer >= 3.2f)
		{
			if (!bM2CharSelectShotRequested)
			{
				bM2CharSelectShotRequested = true;
				bStyle3ScreenshotCaptured = false;
				Style3ScreenshotWaitTimer = 0.0f;
				Style3PostCaptureExitDelay = 0.0f;

				FString CleanShot = ShotArg.TrimStartAndEnd();
				CleanShot.TrimQuotesInline();
				FString ShotDir;
				FParse::Value(FCommandLine::Get(), TEXT("RanTestShotDir="), ShotDir);
				ShotDir = ShotDir.TrimStartAndEnd();
				ShotDir.TrimQuotesInline();

				FString FullShotPath = !FPaths::IsRelative(CleanShot)
					? CleanShot
					: (!ShotDir.IsEmpty() ? FPaths::Combine(ShotDir, CleanShot) : FPaths::Combine(FPaths::ScreenShotDir(), CleanShot));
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
				UE_LOG(LogTemp, Display, TEXT("[M2CharSelect] ScreenshotRequested Path=%s"), *FullShotPath);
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
					FGenericPlatformMisc::RequestExit(false);
				}
			}
		}
	}
}

void ARanPlayerController::HandlePhaseGStateUpdated(const FString& Domain)
{
	if (PhaseGWindows.IsValid())
	{
		PhaseGWindows->RefreshDomain(this, FName(*Domain));
	}
	if (Domain.Equals(TEXT("autopotion"), ESearchCase::IgnoreCase))
	{
		if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
		{
			bAutoPotionEnabled = Net->GetAutoPotionState().bActive;
			RefreshSettingsUI();
		}
	}
}

void ARanPlayerController::HandlePKComboNotice(int32 ComboType, int32 ComboCountType, int32 ComboCount)
{
	(void)ComboCountType;
	FRanVfxAudioManager::PlayPKComboSound(this, ComboType, ComboCount);
	FString Label = FString::Printf(TEXT("PK COMBO x%d!"), FMath::Max(1, ComboCount));
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		FRanPKComboDef Def;
		if (Net->TryGetPKComboDef(ComboType, Def) && !Def.LabelKey.IsEmpty())
		{
			Label = Def.LabelKey.Replace(TEXT("PK_COMBO_"), TEXT("")).Replace(TEXT("_"), TEXT(" "));
		}
	}
	ShowSoftBanner(0, Label, FString::Printf(TEXT("Combo Streak: %d"), ComboCount), 3.0f);
}

void ARanPlayerController::HandleEnchantNotice(const FString& CharName, int32 ItemMainID, int32 ItemSubID, int32 Grade)
{
	FRanVfxAudioManager::PlayEnchantNoticeFeedback(this, Grade);
	FString ItemName = FString::Printf(TEXT("Item(%d,%d)"), ItemMainID, ItemSubID);
	if (URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr)
	{
		ItemName = Net->GetItemName(ItemMainID, ItemSubID);
	}
	const FString Msg = FString::Printf(TEXT("%s ตีบวก %s +%d สำเร็จ!"), *CharName, *ItemName, Grade);
	ShowSoftBanner(0, TEXT("ตีบวกระดับสูงสำเร็จ!"), Msg, 3.5f);
	AppendChatLine(FString::Printf(TEXT("[ประกาศ] %s"), *Msg), 6);
}

void ARanPlayerController::HandleComboWhoreNotice(const FString& CharName)
{
	FRanVfxAudioManager::PlayPKComboSound(this, 14, 15);
	const FString Msg = FString::Printf(TEXT("%s ทำสถิติ Combo Whore ต่อเนื่อง!"), *CharName);
	ShowSoftBanner(0, TEXT("COMBO WHORE!"), Msg, 3.5f);
	AppendChatLine(FString::Printf(TEXT("[PK] %s"), *Msg), 6);
}

void ARanPlayerController::HandleTransformSkinChanged(int32 GaeaID, bool bIsLocalPlayer, int32 SkinID)
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (bIsLocalPlayer || GaeaID == CurrentGaeaID)
	{
		if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
		{
			const FString ChfFile = (SkinID >= 0 && Net) ? Net->ResolveTransformSkinChf(SkinID) : FString();
			RanChar->SetTransformSkin(SkinID, ChfFile);
		}
	}
	else if (RemotePlayerManager.IsValid())
	{
		RemotePlayerManager->HandleTransformSkinChanged(this, GaeaID, SkinID);
	}
}

void ARanPlayerController::HandlePhaseGFeedbackNotice(const FString& Domain, int32 FeedbackCode, const FString& Message)
{
	if (!Message.IsEmpty())
	{
		ShowSoftBanner(FeedbackCode == 0 ? 0 : 2, Domain.ToUpper(), Message, 2.8f);
	}
	if (PhaseGWindows.IsValid())
	{
		PhaseGWindows->RefreshDomain(this, FName(*Domain));
	}
}

void ARanPlayerController::TriggerEmoticonFromChat(const FString& Message, int32 SourceGaeaID)
{
	if (Message.IsEmpty()) return;
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net) return;

	const FString LowerMsg = Message.ToLower();
	for (const FRanEmoticonDef& Em : Net->GetEmoticonDefs())
	{
		if (!Em.bUsed || Em.TermList.IsEmpty()) continue;
		TArray<FString> Terms;
		Em.TermList.ParseIntoArray(Terms, TEXT(","), true);
		for (const FString& RawTerm : Terms)
		{
			const FString Term = RawTerm.TrimStartAndEnd().ToLower();
			if (Term.IsEmpty() || !LowerMsg.Contains(Term)) continue;

			FString EmoteKey;
			if (Em.Motion > 0)
			{
				EmoteKey = FString::FromInt(Em.Motion);
			}
			else if (Em.ID == 1 || Em.ID == 2) EmoteKey = TEXT("wave");
			else if (Em.ID == 22 || Em.ID == 23 || Em.ID == 24 || Em.ID == 25 || Em.ID == 26) EmoteKey = TEXT("dance");
			else if (Em.ID == 29) EmoteKey = TEXT("sit");
			else if (Em.ID == 8 || Em.ID == 9) EmoteKey = TEXT("wave");
			else EmoteKey = FString::FromInt(Em.ID);

			if (SourceGaeaID > 0 && SourceGaeaID != CurrentGaeaID)
			{
				if (FSyncedEntity* RemoteEnt = SpawnedPlayers.Find(SourceGaeaID))
				{
					if (USkeletalMeshComponent* RemoteSkel = RemoteEnt->SkelMesh.Get())
					{
						if (RemotePlayerManager.IsValid())
						{
							const TCHAR* Clip = (EmoteKey == TEXT("dance")) ? TEXT("Skill") : ((EmoteKey == TEXT("sit") || EmoteKey == TEXT("rest")) ? TEXT("Idle") : TEXT("Attack"));
							if (UAnimSequence* Seq = RemotePlayerManager->ResolveRemoteAnim(SourceGaeaID, Clip))
							{
								RemoteSkel->PlayAnimation(Seq, false);
								RemoteEnt->ActionAnimTimer = FMath::Clamp(Seq->GetPlayLength(), 1.2f, 3.0f);
							}
						}
					}
				}
			}
			else
			{
				if (ARanPlayerCharacter* RanChar = Cast<ARanPlayerCharacter>(GetPawn()))
				{
					RanChar->PlayEmoteAnim(EmoteKey);
				}
			}
			return;
		}
	}
}

FReply ARanPlayerController::OnInventorySortClicked()
{
	URanNetBridgeSubsystem* Net = GetGameInstance() ? GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (Net && Net->GetPhaseGConfigInt(TEXT("use_inven_sort"), 1) != 0)
	{
		Net->SendInventorySort();
		PlayRanSfx(TEXT("SFX_Ran_Inven"), 0.65f);
	}
	return FReply::Handled();
}
