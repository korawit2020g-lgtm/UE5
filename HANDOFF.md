# UEZEST — Agent Handoff Guide (v2.9.1)

## Quick Context
- **Project:** `C:\Users\admin\Documents\Unreal Projects\UEZEST\UEZEST.uproject`
- **Engine:** Unreal Engine **5.8.4** (`C:\Users\admin\Epic Games\UE_5.8`)
- **GitHub Repo:** `https://github.com/korawit2020g-lgtm/UE5.git` (branch `main`)
- **Live Juver2010 Server:** `140.99.98.179:7001` (Login) / `7502` (Agent) / `7103` (Field), Ver Patch=`83`, Game=`1051`, test account `jv111`/`123456` (`Gnngng` Lv.49 Female Gunner & `หมัดมวย` Lv.250 Male Brawler).
- **Read-Only Reference Client:** `D:\Juver2010\Client_Slim_20261205` and `D:\Juver2010\Source` — **NEVER MODIFY THESE FOLDERS!**

## Current Completed State (`v2.9.1`)
1. **Exact 1:1 Client Proportions (`0.54x` Male / `0.52x` Female), Zero Sunken Feet, Exact Juver2010 Female Detection & Fixed `Bip01_L_Hand` Skeleton:**
   - **Fixed `Bip01_L_Hand` parent bug in `npc_teacher_fs.mxf` (`Scene_Root` → `Bip01_L_Forearm`):** Re-baked `SKM_RanPlayer_Master` (21 male weapon `.bin` clips) and all 12 skin-retargeted modular armor pieces (`scratch\bake_v291_fix.py`) so the left hand follows `Bip01_L_Forearm` with 0.0 mm stretch (`uezest_v291_male_closeup.png`).
   - **Fixed sunken feet (`BaseZ`):** Corrected `ARanPlayerCharacter::Tick()` `BaseZ` from `-96.0f` to `-52.0f` (matching Capsule HalfHeight `52.0f`), so shoes/boots rest flush on top of floors/tiles (`uezest_v291_male_closeup.png`).
   - **Exact 1:1 RAN Client Scale (`0.54x` Male / `0.52x` Female):** Derived mathematically from `19.34 RAN units * 5.0 cm/RAN = 96.7 cm` (`96.7 / 180 = 0.537`) across local player, remote PCs, weapons (`0.46x`), headgear (`0.50x`), and Crows (`HalfHeight = 52.0f`). Unarmed characters hide `EquippedWeaponMesh` until a real PUTON weapon is equipped.
   - **Exact Juver2010 `CharClassToGender` Female Bitmask:** Fixed to `(0x0004 | 0x0008 | 0x0020 | 0x0040 | 0x0080 | 0x0800 | 0x2000 | 0x8000)` (`GLCC_ARCHER_W | SHAMAN_W | EXTREME_W | BRAWLER_W | SWORDSMAN_W | GUNNER_W | ASSASSIN_W | TRICKER_W`) so all female classes load `SKM_RanPlayer_Female` + 21 authentic female `a_w_XX_*` `.bin` clips.
   - **Cleaned Top-Left `Q W E A S D` Quick-Potion Bar:** Filtered auto-populate strictly to `EMITEM_TYPE::ITEM_CURE (2)` (no random gift boxes/equipment), sized icons to `30x30`, added high-contrast dark hotkey badges behind `Q W E A S D`, crisp `>` swap button, and dark readable backdrop behind `HudInfoTextBlock`.
2. **Exact Multi-Bone Skin-Retargeted 3D Modular Body Armor (`SetLeaderPoseComponent`) — Zero Arm Stretch & Zero Checkerboard:**
   - All 12 100%-textured modular armor skeletal meshes use exact multi-bone skin retargeting onto the fixed `SKM_RanPlayer_Master` skeleton (`Bip01_L_Hand -> Bip01_L_Forearm`), and covered base-body slots are hidden via native `USkinnedMeshComponent::ShowMaterialSection(..., false, 0)` (zero `WorldGridMaterial` checkerboard).
   - **Verified up close on screen (`uezest_v291_male_closeup.png`):** crisp leather Dandy Jacket, Pants, Gloves, and Boots with natural left/right hands, shoes resting flush on stone ground, and exact `0.54x` Client proportions.
3. **23 Verified Rigged Skeletal Crows & Bosses + Real `Attack/Skill/Die` Playback & Ground Snapping:**
   - Fixed `SAnimation` v`0x0100` parser (80-byte aligned `SMatrixKey`: 4B `dwTime` + 12B `D3DXMATRIXA16` pad + 64B matrix) in `scratch\bake_step1_rigs.py` alongside the v`0x0103` `dwGarbageValue` fix.
   - Expanded rigged Crows from 12 → **23 types** in `/Game/RanChars/CrowsRigged/`, all 100% textured with 5 clips (`Idle/Walk/Attack/Skill/Die`):
     - `Kneels Fields`, `Didi/Geek`, `Fu`, `Master Fu`, `Little Vulgarian`, `Vulgarian`, `Punk Head`, `Broom's Head`, `Broom's Head Master`, `Little Hime`, `Hime`, `Hime Leader`, `Ardee Boy`, `Henchman/Ops`, `Gibbs`, `Skinhead`, `Drunkard`, `Flame Halogen`, `Shadow Crow`, `Blood Hunter/Bat`, `Blood Drinker`, `Dark Swordsman`, `Dark Swordsman Jr.`.
   - Wired `CROW_ATTACK` (`3613`) / `CROW_SKILL` (`3616`) / `Die` playback + `RanSnapEntityToGround()` terrain line-tracing.
4. **Full Live Economy, Social & 3D CharSelect Systems (v2.8.0+):**
   - Live 3D Character Select (`NET_MSG_REQ_CHA_BINFO` `2353` → `SCHARINFO_LOBBY` `2441`) displaying real Thai/English names, levels, classes, schools, HP, and live 3D weapon/armor preview (`uezest_v280_verify5_charsel.png`).
   - Upgraded interactive Private Market, 2-sided Trade, 3-channel Locker/Storage (`[L]`), Party HP HUD (`[P]`), and Club Notice/Member panel (`[G]`) in `RanPhaseRXExtensions.cpp`.
   - 12 authentic elemental RAN skill VFX textures cooked via `/Game/RanEffects`.
5. **Packaged Shipping Build, Launcher & Release (`v2.9.1`):**
   - Playable exe: `Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe` (`Play-UEZEST.bat`)
   - Auto-updating Launcher: `UEZEST-Launcher.ps1` (checks GitHub `Release/release_manifest.json`).
   - Release archive: `Release\UEZEST_v2.9.1_Win64_Shipping.zip` + `Release\release_manifest.json`.

## Honest Remaining Caveats
- Modular per-piece `s_w_*` female armor swapping is not baked yet (`SKM_RanPlayer_Female` currently renders her textured default female student combat outfit cleanly while male characters have the 12 modular `s_m_*` armor/costume pieces).
- Out of 347 total `.chf` Crow models, the 23 primary campus/field/boss types are rigged with authentic `.bin` clips; remaining exotic/late-game dungeon mobs use static `.chf` meshes (expandable with `scratch\bake_step1_rigs.py`).
- Multi-player interactive round-trips (2-player Trade completion, live 2nd-player Party HP updates, Club Notice/Member broadcast) require 2 simultaneous online accounts to test end-to-end.
- Verification CLI flags on Shipping exe: `-RanAutoTest`, `-RanTestCharIdx=0|1`, `-RanTestTarget`, `-RanTestArmor`, `-RanTestCloseUp`, `-RanTestPanels`, `-RanTestCharSelect`. Wait ~65s between automated logins (`AgentServer Code=23`).
