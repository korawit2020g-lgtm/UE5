#include "RanKeySettings.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* GRanKeySettingsIniSection = TEXT("/Script/RanNetBridge.RanKeySettings");
	const TCHAR* GRanChatMacroIniSection = TEXT("/Script/RanNetBridge.RanChatMacroSettings");

	struct FRanKeyActionMeta
	{
		ERanKeyAction Action;
		const TCHAR* IniKey;
		const TCHAR* DisplayName;
		const FKey* DefaultKey;
	};

	const FRanKeyActionMeta GRanKeyActionTable[FRanKeySettings::NumKeyActions] =
	{
		{ ERanKeyAction::SkillSlot1,           TEXT("SkillSlot1"),           TEXT("Skill Slot 1"),                   &EKeys::One },
		{ ERanKeyAction::SkillSlot2,           TEXT("SkillSlot2"),           TEXT("Skill Slot 2"),                   &EKeys::Two },
		{ ERanKeyAction::SkillSlot3,           TEXT("SkillSlot3"),           TEXT("Skill Slot 3"),                   &EKeys::Three },
		{ ERanKeyAction::SkillSlot4,           TEXT("SkillSlot4"),           TEXT("Skill Slot 4"),                   &EKeys::Four },
		{ ERanKeyAction::SkillSlot5,           TEXT("SkillSlot5"),           TEXT("Skill Slot 5"),                   &EKeys::Five },
		{ ERanKeyAction::SkillSlot6,           TEXT("SkillSlot6"),           TEXT("Skill Slot 6"),                   &EKeys::Six },
		{ ERanKeyAction::SkillSlot7,           TEXT("SkillSlot7"),           TEXT("Skill Slot 7"),                   &EKeys::Seven },
		{ ERanKeyAction::SkillSlot8,           TEXT("SkillSlot8"),           TEXT("Skill Slot 8"),                   &EKeys::Eight },
		{ ERanKeyAction::SkillSlot9,           TEXT("SkillSlot9"),           TEXT("Skill Slot 9"),                   &EKeys::Nine },
		{ ERanKeyAction::SkillSlot10,          TEXT("SkillSlot10"),          TEXT("Skill Slot 10"),                  &EKeys::Zero },

		{ ERanKeyAction::QuickSlot1,           TEXT("QuickSlot1"),           TEXT("Quick Slot 1"),                   &EKeys::Q },
		{ ERanKeyAction::QuickSlot2,           TEXT("QuickSlot2"),           TEXT("Quick Slot 2"),                   &EKeys::W },
		{ ERanKeyAction::QuickSlot3,           TEXT("QuickSlot3"),           TEXT("Quick Slot 3"),                   &EKeys::E },
		{ ERanKeyAction::QuickSlot4,           TEXT("QuickSlot4"),           TEXT("Quick Slot 4"),                   &EKeys::A },
		{ ERanKeyAction::QuickSlot5,           TEXT("QuickSlot5"),           TEXT("Quick Slot 5"),                   &EKeys::S },
		{ ERanKeyAction::QuickSlot6,           TEXT("QuickSlot6"),           TEXT("Quick Slot 6"),                   &EKeys::D },

		{ ERanKeyAction::TrayToggle,           TEXT("TrayToggle"),           TEXT("Skill Tray Toggle (สลับแถบสกิล)"), &EKeys::Y },

		{ ERanKeyAction::Window_Inventory,     TEXT("Window_Inventory"),     TEXT("Inventory (กระเป๋า)"),            &EKeys::I },
		{ ERanKeyAction::Window_Character,     TEXT("Window_Character"),     TEXT("Character Info (ข้อมูลตัวละคร)"),  &EKeys::C },
		{ ERanKeyAction::Window_Skill,         TEXT("Window_Skill"),         TEXT("Skills (หน้าต่างสกิล)"),           &EKeys::K },
		{ ERanKeyAction::Window_Party,         TEXT("Window_Party"),         TEXT("Party (ปาร์ตี้)"),                 &EKeys::P },
		{ ERanKeyAction::Window_Quest,         TEXT("Window_Quest"),         TEXT("Quest (ภารกิจ)"),                 &EKeys::T },
		{ ERanKeyAction::Window_Club,          TEXT("Window_Club"),          TEXT("Club / Guild (คลับ)"),            &EKeys::G },
		{ ERanKeyAction::Window_Friend,        TEXT("Window_Friend"),        TEXT("Friend List (เพื่อน)"),           &EKeys::F },
		{ ERanKeyAction::Window_Map,           TEXT("Window_Map"),           TEXT("Map (แผนที่)"),                   &EKeys::M },
		{ ERanKeyAction::Window_ItemBank,      TEXT("Window_ItemBank"),      TEXT("Item Bank (คลังไอเท็ม)"),         &EKeys::B },
		{ ERanKeyAction::Window_ItemShop,      TEXT("Window_ItemShop"),      TEXT("Item Shop (ร้านค้ามอลล์)"),       &EKeys::U },
		{ ERanKeyAction::Window_Help,          TEXT("Window_Help"),          TEXT("Help (วิธีเล่น / คู่มือ)"),       &EKeys::H },
		{ ERanKeyAction::Window_Pet,           TEXT("Window_Pet"),           TEXT("Pet Window (สัตว์เลี้ยง)"),       &EKeys::L },
		{ ERanKeyAction::Window_ChatMacro,     TEXT("Window_ChatMacro"),     TEXT("Chat Macro (ข้อความด่วน)"),       &EKeys::J },
		{ ERanKeyAction::Window_Vehicle,       TEXT("Window_Vehicle"),       TEXT("Vehicle Window (พาหนะ)"),         &EKeys::N },
		{ ERanKeyAction::Window_Settings,      TEXT("Window_Settings"),      TEXT("Game Settings (ตั้งค่าเกม)"),      &EKeys::O },

		{ ERanKeyAction::Action_VehicleToggle, TEXT("Action_VehicleToggle"), TEXT("Summon Vehicle (เรียก/เก็บพาหนะ)"), &EKeys::V },
		{ ERanKeyAction::Action_RunMode,       TEXT("Action_RunMode"),       TEXT("Run / Walk Mode (วิ่ง/เดิน)"),     &EKeys::R },
		{ ERanKeyAction::Action_PeaceMode,     TEXT("Action_PeaceMode"),     TEXT("Peace / Combat (โหมดต่อสู้)"),    &EKeys::X },
		{ ERanKeyAction::Action_ForcePK,       TEXT("Action_ForcePK"),       TEXT("Force PK / Booster (บังคับโจมตี)"), &EKeys::Z },
		{ ERanKeyAction::Action_Pickup,        TEXT("Action_Pickup"),        TEXT("Pickup / Basic Attack (เก็บของ)"), &EKeys::SpaceBar },
		{ ERanKeyAction::Action_CycleTarget,   TEXT("Action_CycleTarget"),   TEXT("Next Target (สลับเป้าหมาย)"),     &EKeys::Tab }
	};

	FKey GActiveKeyBindings[FRanKeySettings::NumKeyActions];
	bool GKeyBindingsLoaded = false;

	FString GChatMacros[FRanChatMacroSettings::MaxMacroCount];
	bool GChatMacrosLoaded = false;

	int32 ActionToIndex(ERanKeyAction Action)
	{
		const int32 Idx = static_cast<int32>(Action);
		return (Idx >= 0 && Idx < FRanKeySettings::NumKeyActions) ? Idx : INDEX_NONE;
	}

	void EnsureKeyBindingsLoaded()
	{
		if (!GKeyBindingsLoaded)
		{
			FRanKeySettings::Load();
		}
	}

	void EnsureChatMacrosLoaded()
	{
		if (!GChatMacrosLoaded)
		{
			FRanChatMacroSettings::Load();
		}
	}

	FString SanitizeMacroText(const FString& Raw)
	{
		FString Clean = Raw;
		Clean.ReplaceInline(TEXT("\r"), TEXT(" "));
		Clean.ReplaceInline(TEXT("\n"), TEXT(" "));
		if (Clean.Len() > FRanChatMacroSettings::MaxMacroLength)
		{
			Clean.LeftInline(FRanChatMacroSettings::MaxMacroLength);
		}
		return Clean;
	}
}

void FRanKeySettings::ResetDefaults()
{
	for (int32 i = 0; i < NumKeyActions; ++i)
	{
		GActiveKeyBindings[i] = *GRanKeyActionTable[i].DefaultKey;
	}
	GKeyBindingsLoaded = true;
}

void FRanKeySettings::Load()
{
	FKey TempKeys[NumKeyActions];
	for (int32 i = 0; i < NumKeyActions; ++i)
	{
		TempKeys[i] = EKeys::Invalid;
	}

	auto IsKeyUsedInTemp = [&TempKeys](const FKey& Candidate) -> bool
	{
		if (!Candidate.IsValid()) return false;
		for (int32 j = 0; j < NumKeyActions; ++j)
		{
			if (TempKeys[j] == Candidate)
			{
				return true;
			}
		}
		return false;
	};

	if (GConfig && !GGameUserSettingsIni.IsEmpty())
	{
		for (int32 i = 0; i < NumKeyActions; ++i)
		{
			FString KeyNameStr;
			if (GConfig->GetString(GRanKeySettingsIniSection, GRanKeyActionTable[i].IniKey, KeyNameStr, GGameUserSettingsIni))
			{
				KeyNameStr.TrimStartAndEndInline();
				if (!KeyNameStr.IsEmpty())
				{
					const FKey CandidateKey(*KeyNameStr);
					if (IsValidBindableKey(CandidateKey) && !IsKeyUsedInTemp(CandidateKey))
					{
						TempKeys[i] = CandidateKey;
					}
				}
			}
		}
	}

	// Fill any unset actions with their authentic RAN default if unused
	for (int32 i = 0; i < NumKeyActions; ++i)
	{
		if (!TempKeys[i].IsValid())
		{
			const FKey& DefKey = *GRanKeyActionTable[i].DefaultKey;
			if (!IsKeyUsedInTemp(DefKey))
			{
				TempKeys[i] = DefKey;
			}
		}
	}

	// Fallback pass if a hand-edited INI created a cyclic conflict with a default key
	for (int32 i = 0; i < NumKeyActions; ++i)
	{
		if (!TempKeys[i].IsValid())
		{
			for (int32 k = 0; k < NumKeyActions; ++k)
			{
				const FKey& PoolKey = *GRanKeyActionTable[k].DefaultKey;
				if (!IsKeyUsedInTemp(PoolKey))
				{
					TempKeys[i] = PoolKey;
					break;
				}
			}
		}
		GActiveKeyBindings[i] = TempKeys[i];
	}

	GKeyBindingsLoaded = true;
}

void FRanKeySettings::Save()
{
	EnsureKeyBindingsLoaded();

	if (GConfig && !GGameUserSettingsIni.IsEmpty())
	{
		for (int32 i = 0; i < NumKeyActions; ++i)
		{
			const FKey& BoundKey = GActiveKeyBindings[i].IsValid()
				? GActiveKeyBindings[i]
				: *GRanKeyActionTable[i].DefaultKey;
			GConfig->SetString(
				GRanKeySettingsIniSection,
				GRanKeyActionTable[i].IniKey,
				*BoundKey.GetFName().ToString(),
				GGameUserSettingsIni);
		}
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

FKey FRanKeySettings::GetDefaultKey(ERanKeyAction Action)
{
	const int32 Idx = ActionToIndex(Action);
	if (Idx == INDEX_NONE)
	{
		return EKeys::Invalid;
	}
	return *GRanKeyActionTable[Idx].DefaultKey;
}

FKey FRanKeySettings::GetKey(ERanKeyAction Action)
{
	EnsureKeyBindingsLoaded();
	const int32 Idx = ActionToIndex(Action);
	if (Idx == INDEX_NONE)
	{
		return EKeys::Invalid;
	}
	return GActiveKeyBindings[Idx].IsValid() ? GActiveKeyBindings[Idx] : *GRanKeyActionTable[Idx].DefaultKey;
}

bool FRanKeySettings::IsValidBindableKey(const FKey& Key)
{
	if (!Key.IsValid())
	{
		return false;
	}
	if (Key.IsMouseButton() || Key.IsAnalog() || Key.IsGamepadKey() || Key.IsTouch() || Key.IsModifierKey())
	{
		return false;
	}
	if (Key == EKeys::Escape || Key == EKeys::Enter || Key == EKeys::Tilde ||
		Key == EKeys::F1 || Key == EKeys::F2 || Key == EKeys::F3 || Key == EKeys::F4 ||
		Key == EKeys::CapsLock || Key == EKeys::NumLock || Key == EKeys::ScrollLock)
	{
		return false;
	}
	return true;
}

bool FRanKeySettings::HasConflict(ERanKeyAction Action, const FKey& CandidateKey, ERanKeyAction& OutConflictAction)
{
	EnsureKeyBindingsLoaded();
	if (!CandidateKey.IsValid())
	{
		return false;
	}

	const int32 SelfIdx = ActionToIndex(Action);
	for (int32 i = 0; i < NumKeyActions; ++i)
	{
		if (i == SelfIdx) continue;
		if (GActiveKeyBindings[i] == CandidateKey)
		{
			OutConflictAction = GRanKeyActionTable[i].Action;
			return true;
		}
	}
	return false;
}

bool FRanKeySettings::SetKey(ERanKeyAction Action, const FKey& NewKey)
{
	EnsureKeyBindingsLoaded();
	const int32 Idx = ActionToIndex(Action);
	if (Idx == INDEX_NONE || !IsValidBindableKey(NewKey))
	{
		return false;
	}

	ERanKeyAction ConflictAction = ERanKeyAction::SkillSlot1;
	if (HasConflict(Action, NewKey, ConflictAction))
	{
		return false;
	}

	GActiveKeyBindings[Idx] = NewKey;
	return true;
}

FString FRanKeySettings::GetDisplayName(ERanKeyAction Action)
{
	const int32 Idx = ActionToIndex(Action);
	if (Idx == INDEX_NONE)
	{
		return FString();
	}
	return FString(GRanKeyActionTable[Idx].DisplayName);
}

FString FRanKeySettings::FormatKeyShortLabel(const FKey& Key)
{
	if (!Key.IsValid())
	{
		return TEXT("None");
	}
	if (Key == EKeys::Zero) return TEXT("0");
	if (Key == EKeys::One) return TEXT("1");
	if (Key == EKeys::Two) return TEXT("2");
	if (Key == EKeys::Three) return TEXT("3");
	if (Key == EKeys::Four) return TEXT("4");
	if (Key == EKeys::Five) return TEXT("5");
	if (Key == EKeys::Six) return TEXT("6");
	if (Key == EKeys::Seven) return TEXT("7");
	if (Key == EKeys::Eight) return TEXT("8");
	if (Key == EKeys::Nine) return TEXT("9");
	if (Key == EKeys::SpaceBar) return TEXT("Space");
	if (Key == EKeys::Tab) return TEXT("Tab");
	if (Key == EKeys::BackSpace) return TEXT("BkSp");
	if (Key == EKeys::Tilde) return TEXT("`");
	if (Key == EKeys::LeftBracket) return TEXT("[");
	if (Key == EKeys::RightBracket) return TEXT("]");
	if (Key == EKeys::Semicolon) return TEXT(";");
	if (Key == EKeys::Apostrophe) return TEXT("'");
	if (Key == EKeys::Comma) return TEXT(",");
	if (Key == EKeys::Period) return TEXT(".");
	if (Key == EKeys::Slash) return TEXT("/");
	if (Key == EKeys::Backslash) return TEXT("\\");
	if (Key == EKeys::Hyphen) return TEXT("-");
	if (Key == EKeys::Equals) return TEXT("=");
	if (Key == EKeys::NumPadZero) return TEXT("Num0");
	if (Key == EKeys::NumPadOne) return TEXT("Num1");
	if (Key == EKeys::NumPadTwo) return TEXT("Num2");
	if (Key == EKeys::NumPadThree) return TEXT("Num3");
	if (Key == EKeys::NumPadFour) return TEXT("Num4");
	if (Key == EKeys::NumPadFive) return TEXT("Num5");
	if (Key == EKeys::NumPadSix) return TEXT("Num6");
	if (Key == EKeys::NumPadSeven) return TEXT("Num7");
	if (Key == EKeys::NumPadEight) return TEXT("Num8");
	if (Key == EKeys::NumPadNine) return TEXT("Num9");

	return Key.GetDisplayName(false).ToString();
}

FString FRanKeySettings::GetKeyShortLabel(ERanKeyAction Action)
{
	return FormatKeyShortLabel(GetKey(Action));
}

TArray<FRanKeyBindingEntry> FRanKeySettings::GetAllBindings()
{
	EnsureKeyBindingsLoaded();
	TArray<FRanKeyBindingEntry> Out;
	Out.Reserve(NumKeyActions);
	for (int32 i = 0; i < NumKeyActions; ++i)
	{
		FRanKeyBindingEntry Entry;
		Entry.Action = GRanKeyActionTable[i].Action;
		Entry.Key = GActiveKeyBindings[i].IsValid() ? GActiveKeyBindings[i] : *GRanKeyActionTable[i].DefaultKey;
		Entry.DisplayName = GRanKeyActionTable[i].DisplayName;
		Entry.ShortLabel = FormatKeyShortLabel(Entry.Key);
		Out.Add(MoveTemp(Entry));
	}
	return Out;
}

bool FRanKeySettings::FindActionForKey(const FKey& Key, ERanKeyAction& OutAction)
{
	EnsureKeyBindingsLoaded();
	if (!Key.IsValid())
	{
		return false;
	}
	for (int32 i = 0; i < NumKeyActions; ++i)
	{
		if (GActiveKeyBindings[i] == Key)
		{
			OutAction = GRanKeyActionTable[i].Action;
			return true;
		}
	}
	return false;
}

void FRanChatMacroSettings::ResetDefaults()
{
	for (int32 i = 0; i < MaxMacroCount; ++i)
	{
		GChatMacros[i].Reset();
	}
	GChatMacrosLoaded = true;
}

void FRanChatMacroSettings::Load()
{
	ResetDefaults();

	if (GConfig && !GGameUserSettingsIni.IsEmpty())
	{
		for (int32 i = 0; i < MaxMacroCount; ++i)
		{
			const FString IniKey = FString::Printf(TEXT("Macro%d"), i);
			FString Loaded;
			if (GConfig->GetString(GRanChatMacroIniSection, *IniKey, Loaded, GGameUserSettingsIni))
			{
				GChatMacros[i] = SanitizeMacroText(Loaded);
			}
		}
	}

	GChatMacrosLoaded = true;
}

void FRanChatMacroSettings::Save()
{
	EnsureChatMacrosLoaded();

	if (GConfig && !GGameUserSettingsIni.IsEmpty())
	{
		for (int32 i = 0; i < MaxMacroCount; ++i)
		{
			const FString IniKey = FString::Printf(TEXT("Macro%d"), i);
			GConfig->SetString(GRanChatMacroIniSection, *IniKey, *SanitizeMacroText(GChatMacros[i]), GGameUserSettingsIni);
		}
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

FString FRanChatMacroSettings::GetMacro(int32 Index)
{
	EnsureChatMacrosLoaded();
	if (Index < 0 || Index >= MaxMacroCount)
	{
		return FString();
	}
	return GChatMacros[Index];
}

void FRanChatMacroSettings::SetMacro(int32 Index, const FString& Text)
{
	EnsureChatMacrosLoaded();
	if (Index < 0 || Index >= MaxMacroCount)
	{
		return;
	}
	GChatMacros[Index] = SanitizeMacroText(Text);
}

TArray<FString> FRanChatMacroSettings::GetAllMacros()
{
	EnsureChatMacrosLoaded();
	TArray<FString> Out;
	Out.Reserve(MaxMacroCount);
	for (int32 i = 0; i < MaxMacroCount; ++i)
	{
		Out.Add(GChatMacros[i]);
	}
	return Out;
}
