# UEZEST — Agent Handoff Guide (v2.4.0)

## Quick Context
- **Project:** `C:\Users\admin\Documents\Unreal Projects\UEZEST\UEZEST.uproject`
- **Engine:** Unreal Engine **5.8.4** (`C:\Users\admin\Epic Games\UE_5.8`)
- **GitHub Repo:** `https://github.com/korawit2020g-lgtm/UE5.git` (branch `main`)
- **Live Juver2010 Server:** `140.99.98.179:7001` (Login) / `7502` (Agent) / `7103` (Field), Ver Patch=`83`, Game=`1051`, test account `jv111`/`123456` (`Gnngng` Lv.49 Gunner Male).
- **Read-Only Reference Client:** `D:\Juver2010\Client_Slim_20261205` and `D:\Juver2010\Source` — **NEVER MODIFY THESE FOLDERS!**

## Current Completed State (`v2.4.0`)
1. **100% Live Online Login:** `RanNetBridgeSubsystem.cpp` implements `dmk14` IP Whitelist (`1748` raw packet) -> Agent -> Field.
2. **347 Real `.chf` Crow/NPC/Boss/Vehicle 3D Models:** Imported in `/Game/RanChars/Crows/`, mapped 1:1 via `Content/RanData/CrowChfMap.tsv` (`1,249 / 1,328` Crows). 101 humanoid `.chf` models relaxed from T-Pose.
3. **48 Modular `.cps` Gear/Weapon Meshes + 3D Upgrade Auras:** Imported in `/Game/RanChars/Gear/`, mapped via `Content/RanData/ItemCpsMap.tsv` (`10,689` items), wired to `PUTON` in `RanGameMode.cpp` + `RanPlayerCharacter.cpp` with emissive aura shells (`M_Aura_Plus7_Cyan`, `M_Aura_Plus9_Gold`, `M_Aura_Plus11_Crimson`).
4. **Authentic RAN Online PC Client UI & Hotkeys:**
   - Clean name-only Thai+English Screen-Space Slate nameplates (`UWidgetComponent`, Tahoma.ttf, no `[]` brackets, no dark box).
   - Exact Juver2010 `NSRProfile.cpp` + `InnerInterface.cpp` PC Client hotkeys: `Left-Click` Move/Target/Attack, `SpaceBar` Pickup, `Tab` Target Nearest, `Q/W/E/A/S/D` Quick Potions 1–6, `1–9` Skills, `F1–F4` Skill Pages, `` ` ``/`Y` Skill Tray, `I` Inven, `C` Char, `K` Skill, `P` Party, `T` Quest, `G` Club, `F` Friend, `M` Map, `B` ItemBank/Mall, `R` Run/Walk, `H` Help/AutoBot, `L` Pet, `X` AttackMode, `Z` PKMode, `U` Upgrade/Shop, `J` Locker, `O` Settings, `N`/`V` Vehicle, `Esc` Close/Settings, `F9` Day/Night.
5. **Packaged Shipping Build & Release:**
   - Playable exe: `Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe` (`Play-UEZEST.bat`)
   - Release archive: `Release\UEZEST_v2.4.0_Win64_Shipping.zip` (`935.54 MB`) + `Release\release_manifest.json`

## Build & Verification Rules
- **MSVC C4883:** Keep new UI widgets in `Plugins/RanNetBridge/Source/RanNetBridge/Private/RanPhaseRXExtensions.cpp` (avoid growing `BuildSlateUI` in `RanGameMode.cpp`).
- **UAT Packaging:** Always cook with `-cook -skipstage`, delete `Build\Windows\FileOpenOrder\*.log`, then run `-skipcook -stage -pak -archive`, and delete `Packaged_Shipping\Windows\ue.projectstore`.
- **Screenshots:** Capture via `PrintWindow($hwnd, $hdc, 2)`. Run `-windowed -ResX=1280 -ResY=720 -RanAutoTest` to verify live online login automatically.

## Next Planned Phases (`v2.5.0`)
1. **Fix pitch-black dragon-gate plaza section on Sacred Gate (`SM_w_school_01_Tex`)** + audit textures on other main maps (Market, 3 Schools, Fields).
2. **Per-weapon `.bin` combat/skill animations + per-skill `Effect.rcc` / Niagara VFX** + improved `.chf` mob animations.
3. **Full live server wiring for Private Market, Trade, Storage/Locker, Party, and Club UI windows.**
4. **Wire `UEZEST-Launcher.ps1` auto-updater to GitHub Releases + package `UEZEST_v2.5.0_Win64_Shipping.zip`.**
