# UEZEST — Agent Handoff Guide (v2.7.0)

## Quick Context
- **Project:** `C:\Users\admin\Documents\Unreal Projects\UEZEST\UEZEST.uproject`
- **Engine:** Unreal Engine **5.8.4** (`C:\Users\admin\Epic Games\UE_5.8`)
- **GitHub Repo:** `https://github.com/korawit2020g-lgtm/UE5.git` (branch `main`)
- **Live Juver2010 Server:** `140.99.98.179:7001` (Login) / `7502` (Agent) / `7103` (Field), Ver Patch=`83`, Game=`1051`, test account `jv111`/`123456` (`Gnngng` Lv.49 Gunner Male).
- **Read-Only Reference Client:** `D:\Juver2010\Client_Slim_20261205` and `D:\Juver2010\Source` — **NEVER MODIFY THESE FOLDERS!**

## Current Completed State (`v2.7.0`)
1. **100% Live Online Login:** `RanNetBridgeSubsystem.cpp` implements `dmk14` IP Whitelist (`1748` raw packet) → Agent → Field.
2. **347 Real `.chf` Crow/NPC/Boss/Vehicle 3D Models + 6 Rigged Skeletal `.chf` Mobs:**
   - Static `.chf` models in `/Game/RanChars/Crows/` (`1,249 / 1,328` Crows mapped 1:1 via `Content/RanData/CrowChfMap.tsv`; 101 humanoid models relaxed from T-Pose).
   - 6 Rigged Skeletal `.chf` Mobs with real `.bin` Idle/Walk/Attack animations in `/Game/RanChars/CrowsRigged/` (`SKM_Crow_mob_ch_01`, `mob_ch_02`, `mob_mm_01`, `mob_gg_01`, `mob_gg_02`, `mob_boss_scarface`).
3. **Full `PUTON` Modular Equipment & `+7 / +9 / +11` Upgrade Auras:**
   - `48` modular `.cps` weapons/headgear in `/Game/RanChars/Gear/` (`ItemCpsMap.tsv`, `10,689` items), `SetBodyArmorVariant()` for Upper/Lower/Costume slots, and 3D emissive aura shells (`M_Aura_Plus7_Cyan`, `M_Aura_Plus9_Gold`, `M_Aura_Plus11_Crimson`).
4. **Authentic RAN Online PC Client UI, Controls & Combat:**
   - Clean name-only Thai+English Screen-Space Slate nameplates (`UWidgetComponent`, `Tahoma.ttf`, no `[]`, no boxes) + Thai Screen-Space floating combat text.
   - Real Client `textures/effect/add_target_a.dds` (`Content/RanUI/add_target_a.png`) rotating target ring (Pink=Mob, Green=NPC, Cyan=PC).
   - Auto-Face + Auto-Chase combat range (Melee `230 cm`, Ranged `520 cm`), Left-Click Mob to attack / Friendly NPC to open Dialog.
   - Exact Juver2010 `NSRProfile.cpp` + `InnerInterface.cpp` PC Client hotkeys: `Q/W/E/A/S/D` Quick Potions 1–6, `1–9` Skills, `F1–F4` Skill Pages, `` ` ``/`Y` Skill Tray, `SpaceBar` Pickup, `Tab` Target, `I/C/K/P/T/G/F/M/B/R/H/L/X/Z/U/J/O/N/V/Esc/F9`.
   - 3D Spatial Combat Audio (`PlayRanSfxAtLocation`) + Triple-Layer Per-Class Skill VFX.
5. **All 47 Maps Cleaned (`M_Ran_Invisible`):**
   - Removed all pitch-black `RAN___untextured___0` / `black_jpg` / `m_black` / `m_default` collision/occluder boxes across Sacred Gate (`SM_w_school_01_Tex`) and all 47 maps, and replaced water floors with `M_RanWater_Clear`.
6. **Packaged Shipping Build, Launcher & Release (`v2.7.0`):**
   - Playable exe: `Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe` (`Play-UEZEST.bat`)
   - Auto-updating Launcher: `UEZEST-Launcher.ps1` (checks GitHub `Release/release_manifest.json`).
   - Release archive: `Release\UEZEST_v2.7.0_Win64_Shipping.zip` (`935.89 MB`) + `Release\release_manifest.json`.

## Build & Verification Rules
- **MSVC C4883:** Keep new UI widgets in `Plugins/RanNetBridge/Source/RanNetBridge/Private/RanPhaseRXExtensions.cpp` (avoid growing `BuildSlateUI` in `RanGameMode.cpp`).
- **UAT Packaging:** Cook with `-cook -skipstage`, delete `Build\Windows\FileOpenOrder\*.log`, then run `-skipcook -stage -pak -archive`, delete `Packaged_Shipping\Windows\ue.projectstore`, and keep `Content\RanUI\add_target_a.png` in `Packaged_Shipping\Windows\UEZEST\Content\RanUI\`.
- **Screenshots:** Always capture via `PrintWindow($hwnd, $hdc, 2)`. Run `-windowed -ResX=1280 -ResY=720 -RanAutoTest` to verify live online login automatically.
