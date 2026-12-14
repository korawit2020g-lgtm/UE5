# UEZEST — Agent Handoff Guide (v2.7.2)

## Quick Context
- **Project:** `C:\Users\admin\Documents\Unreal Projects\UEZEST\UEZEST.uproject`
- **Engine:** Unreal Engine **5.8.4** (`C:\Users\admin\Epic Games\UE_5.8`)
- **GitHub Repo:** `https://github.com/korawit2020g-lgtm/UE5.git` (branch `main`)
- **Live Juver2010 Server:** `140.99.98.179:7001` (Login) / `7502` (Agent) / `7103` (Field), Ver Patch=`83`, Game=`1051`, test account `jv111`/`123456` (`Gnngng` Lv.49 Gunner Male).
- **Read-Only Reference Client:** `D:\Juver2010\Client_Slim_20261205` and `D:\Juver2010\Source` — **NEVER MODIFY THESE FOLDERS!**

## Current Completed State (`v2.7.2`)
1. **100% Live Online Login:** `RanNetBridgeSubsystem.cpp` implements `dmk14` IP Whitelist (`1748` raw packet) → Agent → Field.
2. **347 Real `.chf` Crow/NPC/Boss/Vehicle 3D Models + 3 verified rigged skeletal Crows:**
   - Static `.chf` models in `/Game/RanChars/Crows/` (`1,249 / 1,328` Crows mapped 1:1 via `Content/RanData/CrowChfMap.tsv`; 101 humanoid models relaxed from T-Pose).
   - **Verified on screen (v2.7.2):** rigged skeletal Crows with each mob's OWN `.bin` clips (Idle/Walk/Attack/Skill/Die) and bound textures in `/Game/RanChars/CrowsRigged/`:
     - `SKM_CrowMxf_s_mob_ssireum` (Kneels Fields 11,0) — keeps root translation tracks (removing them sinks it underground).
     - `SKM_CrowMxf_s_mob_mask` (Didi 6,0 / Geek 6,1) and `SKM_CrowMxf_s_mob_boxer` (Fu 10,1) — root translation tracks REMOVED (with them the root floats ~10 m up).
     - Source GLBs: `scratch\rigged_crows_glb_v3\`; import + texture binding script: `scratch\import_rig_v3_ue5.py` (binds `/Game/RanChars/Crows/TEX_T_<slot>` via `M_RanChar_Skel` / `BaseColorTex`).
   - C++ uses a rig only for `SM_CrowMxf_*` chf assets (`RanRigNameFromChfAsset`) and loads clips named `<Mesh>Idle` or `<Mesh>Anim_Idle` (`RanLoadRigClip`).
   - **Disabled:** the 6 older v2.7.0 rigs (`SKM_Crow_mob_ch_01/ch_02/mm_01/gg_01/gg_02/boss_scarface`). Their clips move the root by tens to hundreds of metres, they never played animation (clip-name mismatch) and several have no texture. Those Crows fall back to static `.chf` models.
3. **`PUTON` Modular Equipment & `+7 / +9 / +11` Upgrade Auras:**
   - `48` modular `.cps` weapons/headgear in `/Game/RanChars/Gear/` (`ItemCpsMap.tsv`, `10,689` items) swap live on PUTON slots 0 (head) and 7/8/11/12 (weapons), with 3D emissive aura shells (`M_Aura_Plus7_Cyan`, `M_Aura_Plus9_Gold`, `M_Aura_Plus11_Crimson`).
   - **Body armor (Upper/Lower/Gloves/Shoes/Costume) is NOT implemented.** `SetBodyArmorVariant()` is a logging stub. (v2.7.0 swapped the whole character to a hash-picked NPC/Mob model; that was wrong and was removed in v2.7.1.)
4. **Authentic RAN Online PC Client UI, Controls & Combat:**
   - Clean name-only Thai+English Screen-Space Slate nameplates (`UWidgetComponent`, `Tahoma.ttf`, no `[]`, no boxes) + Thai Screen-Space floating combat text.
   - Real Client `textures/effect/add_target_a.dds` + `add_target_b.dds` (`Content/RanUI/add_target_a.png`, `add_target_b.png`) layered, rotating target ring (Pink=Mob, Green=NPC, Cyan=PC). Verified visible on screen in v2.7.1.
   - Auto-Face + Auto-Chase combat range (Melee `230 cm`, Ranged `520 cm`), Left-Click Mob to attack / Friendly NPC to open Dialog.
   - Exact Juver2010 `NSRProfile.cpp` + `InnerInterface.cpp` PC Client hotkeys: `Q/W/E/A/S/D` Quick Potions 1–6, `1–9` Skills, `F1–F4` Skill Pages, `` ` ``/`Y` Skill Tray, `SpaceBar` Pickup, `Tab` Target, `I/C/K/P/T/G/F/M/B/R/H/L/X/Z/U/J/O/N/V/Esc/F9`.
   - 3D Spatial Combat Audio (`PlayRanSfxAtLocation`) + Triple-Layer Per-Class Skill VFX.
5. **All 47 Maps Cleaned (`M_Ran_Invisible`):**
   - Removed all pitch-black `RAN___untextured___0` / `black_jpg` / `m_black` / `m_default` collision/occluder boxes across Sacred Gate (`SM_w_school_01_Tex`) and all 47 maps, and replaced water floors with `M_RanWater_Clear`.
6. **Packaged Shipping Build, Launcher & Release (`v2.7.2`):**
   - Playable exe: `Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe` (`Play-UEZEST.bat`)
   - Auto-updating Launcher: `UEZEST-Launcher.ps1` (checks GitHub `Release/release_manifest.json`).
   - Release archive: `Release\UEZEST_v2.7.2_Win64_Shipping.zip` + `Release\release_manifest.json`.

## Known Gaps (be honest about these — do not report them as done)
- Per-piece body armor / costume meshes (needs body-part `.cps` exported as skeletal meshes on the player skeleton + `SetLeaderPoseComponent`).
- Only 3 Crow types are rigged (Kneels Fields, Didi/Geek, Fu); the rest are static meshes (no walk/attack animation, only a bob/recoil fake). Rigging recipe per mob: decrypt its `.chf` from `SkinObject.rcc` to find its skeleton `b_mob_*.x` and clips `a_mob_*_{stay,walk,att01,att02,die}.bin`; the stock `parse_ran_bin_anim.py` mis-reads AnimContainer v0x0103 (an extra u32 between the two lists).
- Kneels Fields may sit slightly low in the ground in its crouch; not measured yet.
- Logging in twice within ~1 minute returns AgentServer `Code=23` (server still holds the previous session). Wait ~60 s between automated test launches.
- Private Market / Trade / Locker / Party / Club windows are basic panels; they were NOT upgraded in v2.7.0 beyond a button style change.

## Build & Verification Rules
- **MSVC C4883:** Keep new UI widgets in `Plugins/RanNetBridge/Source/RanNetBridge/Private/RanPhaseRXExtensions.cpp` (avoid growing `BuildSlateUI` in `RanGameMode.cpp`).
- **UAT Packaging:** Cook with `-cook -skipstage`, delete `Build\Windows\FileOpenOrder\*.log`, then run `-skipcook -stage -pak -archive`, delete `Packaged_Shipping\Windows\ue.projectstore`, and keep `Content\RanUI\add_target_a.png` in `Packaged_Shipping\Windows\UEZEST\Content\RanUI\`.
- **Screenshots:** Always capture via `PrintWindow($hwnd, $hdc, 2)`. Run `-windowed -ResX=1280 -ResY=720 -RanAutoTest` to verify live online login automatically. Add `-RanTestTarget` to auto-select the nearest mob ~3 s after joining (selection only, no attack packet) so target ring / target HUD can be checked in the screenshot.
- **Verify before claiming:** only report a visual feature as done after it is visible in a captured screenshot.
