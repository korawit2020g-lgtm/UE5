#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "RanKeySettings.generated.h"

/**
 * Authentic RAN Online PC Client configurable key actions (NSRProfile parity).
 */
UENUM(BlueprintType)
enum class ERanKeyAction : uint8
{
	SkillSlot1 = 0,
	SkillSlot2,
	SkillSlot3,
	SkillSlot4,
	SkillSlot5,
	SkillSlot6,
	SkillSlot7,
	SkillSlot8,
	SkillSlot9,
	SkillSlot10,

	QuickSlot1,
	QuickSlot2,
	QuickSlot3,
	QuickSlot4,
	QuickSlot5,
	QuickSlot6,

	TrayToggle,

	Window_Inventory,
	Window_Character,
	Window_Skill,
	Window_Party,
	Window_Quest,
	Window_Club,
	Window_Friend,
	Window_Map,
	Window_ItemBank,
	Window_ItemShop,
	Window_Help,
	Window_Pet,
	Window_ChatMacro,
	Window_Vehicle,
	Window_Settings,

	Action_VehicleToggle,
	Action_RunMode,
	Action_PeaceMode,
	Action_ForcePK,
	Action_Pickup,
	Action_CycleTarget,

	Count UMETA(Hidden)
};

USTRUCT(BlueprintType)
struct RANNETBRIDGE_API FRanKeyBindingEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "RanKeySettings")
	ERanKeyAction Action = ERanKeyAction::SkillSlot1;

	UPROPERTY(BlueprintReadOnly, Category = "RanKeySettings")
	FKey Key;

	UPROPERTY(BlueprintReadOnly, Category = "RanKeySettings")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "RanKeySettings")
	FString ShortLabel;
};

/**
 * Persistent RAN Online PC keybinding settings stored under [/Script/RanNetBridge.RanKeySettings]
 * in GGameUserSettingsIni (strictly cross-platform InputCore + GConfig, zero Win32 APIs).
 */
class RANNETBRIDGE_API FRanKeySettings
{
public:
	static constexpr int32 NumKeyActions = static_cast<int32>(ERanKeyAction::Count);

	static void Load();
	static void Save();
	static void ResetDefaults();

	static FKey GetKey(ERanKeyAction Action);
	static FKey GetDefaultKey(ERanKeyAction Action);
	static bool SetKey(ERanKeyAction Action, const FKey& NewKey);
	static bool HasConflict(ERanKeyAction Action, const FKey& CandidateKey, ERanKeyAction& OutConflictAction);
	static bool IsValidBindableKey(const FKey& Key);

	static FString GetDisplayName(ERanKeyAction Action);
	static FString GetKeyShortLabel(ERanKeyAction Action);
	static FString FormatKeyShortLabel(const FKey& Key);

	static TArray<FRanKeyBindingEntry> GetAllBindings();
	static bool FindActionForKey(const FKey& Key, ERanKeyAction& OutAction);
};

/**
 * Persistent RAN Online Chat Macro strings (Macro0..Macro8 for Alt+1..Alt+9, max 120 chars each)
 * stored under [/Script/RanNetBridge.RanChatMacroSettings] in GGameUserSettingsIni.
 */
class RANNETBRIDGE_API FRanChatMacroSettings
{
public:
	static constexpr int32 MaxMacroCount = 9;
	static constexpr int32 MaxMacroLength = 120;

	static void Load();
	static void Save();
	static void ResetDefaults();

	static FString GetMacro(int32 Index);
	static void SetMacro(int32 Index, const FString& Text);
	static TArray<FString> GetAllMacros();
};
