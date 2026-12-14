# UEZEST — Agent Handoff Guide (v2.8.0)

## Quick Context
- **Project:** `C:\Users\admin\Documents\Unreal Projects\UEZEST\UEZEST.uproject`
- **Engine:** Unreal Engine **5.8.4** (`C:\Users\admin\Epic Games\UE_5.8`)
- **GitHub Repo:** `https://github.com/korawit2020g-lgtm/UE5.git` (branch `main`)
- **Live Juver2010 Server:** `140.99.98.179:7001` (Login) / `7502` (Agent) / `7103` (Field), Ver Patch=`83`, Game=`1051`, test account `jv111`/`123456` (`Gnngng` Lv.49 Gunner Male & `หมัดมวย` Lv.250 Brawler Male).
- **Read-Only Reference Client:** `D:\Juver2010\Client_Slim_20261205` and `D:\Juver2010\Source` — **NEVER MODIFY THESE FOLDERS!**

## Current Completed State (`v2.8.0`)
1. **100% Live Online Login & Real 3D Character Select (Step 4):**
   - `RanNetBridgeSubsystem.cpp` implements `dmk14` IP Whitelist (`1748`) → Agent → `NET_MSG_REQ_CHA_BINFO` (`2353`) → `NET_MSG_LOBBY_CHAR_SEL` (`2441`, `SCHARINFO_LOBBY`) → Field.
   - **Verified on screen (`uezest_v280_verify5_charsel.png`):** CharSelect displays real Thai & English character names, levels, classes, schools, and HP (`Gnngng Lv.49 Gunner`, `หมัดมวย Lv.250 Brawler`) while previewing the 3D hero wearing their class weapon, per-weapon `.bin` idle stance, and modular 3D body armor.
2. **12 Verified Rigged Skeletal Crows + Real Combat/Death Animations & Ground Snapping (Step 1):**
   - 12 rigged Crow skeletal types in `/Game/RanChars/CrowsRigged/`, each baked with its OWN authentic `.bin` clips (`Idle`, `Walk`, `Attack`, `Skill`, `Die`) using the fixed `SAnimContainer` v`0x0103` (`dwGarbageValue`) parser (`scratch\bake_step1_rigs.py`) and 100% bound `M_RanChar_Skel` textures:
     - `SKM_CrowMxf_s_mob_ssireum` (Kneels Fields — lifted & ground-snapped), `SKM_CrowMxf_s_mob_mask` (Didi/Geek), `SKM_CrowMxf_s_mob_boxer` (Youngster Fu / Fu), `SKM_CrowMxf_s_mob_boxer_rd` (**Master Fu** — no longer T-posing!), `SKM_CrowMxf_s_mob_henchman`, `SKM_CrowMxf_s_mob_gips`, `SKM_CrowMxf_s_mob_skinhead`, `SKM_Crow_mob_ch_01` (Little Vulgarian), `SKM_Crow_mob_ch_02` (Vulgarian), `SKM_Crow_mob_mm_01` (Punk Head), `SKM_Crow_mob_gg_01` (Little Hime), `SKM_Crow_mob_gg_02` (Hime).
   - Live C++ playback wired for `RAN_MSG_GCTRL_CROW_ATTACK` (`3613`) / `RAN_MSG_GCTRL_CROW_SKILL` (`3616`) → `Attack`/`Skill` clips with `ActionAnimTimer`, plus `Die` clip on `HandleCrowDamaged` (`HP <= 0`) with `bIsDead` lock.
   - `RanSnapEntityToGround()` downward line-trace snaps spawned/moving Crows & PCs to actual UE5 terrain height (`uezest_v280_verify2.png`, `uezest_v280_verify4_panels.png`).
3. **True Per-Piece 3D Modular Body Armor & Costumes via `SetLeaderPoseComponent` (Step 2):**
   - 12 100%-textured modular skeletal armor meshes in `/Game/RanChars/Armor/` (4 Upper jackets, 2 Lower pants, 2 Gloves, 2 Shoes/Boots, 2 Full Costumes: School Uniform & 10Y Suit) exported in exact aligned `b_m.x` skeleton space (`scratch\bake_step2_armor_and_step4_anims.py`).
   - `ARanPlayerCharacter` has 5 dedicated `USkeletalMeshComponent` armor slots (`ArmorUpperMesh`, `ArmorLowerMesh`, `ArmorHandMesh`, `ArmorFootMesh`, `ArmorCostumeMesh`) driven by `SetLeaderPoseComponent(GetMesh())` with automatic `M_Ran_Invisible` masking of covered base-body slots (`Slot 0=Legs`, `Slot 1=Torso`, `Slot 4=Hands`) — **zero clipping verified live on screen (`uezest_v280_verify2.png`, `uezest_v280_verify5_charsel.png`)**.
   - Wired to live `PUTON` slots `1, 2, 3, 4, 14` (plus Headgear `0` and Weapons `5/6/7/8/11/12`), Remote PCs (`HandleRemotePlayerSpawned`), and quick try-on presets in Item Mall `[B]`.
4. **Upgraded Interactive Economy & Social Systems (Step 3):**
   - Built in `RanPhaseRXExtensions.cpp` (preserving MSVC C4883 cleanliness) and wired to exact Juver2010 opcodes in `RanNetBridgeSubsystem`:
     - **Private Market (`ตลาดปลอดภาษี`):** Stall title, price input, live bag item listing (`PMARKET_REGITEM` `3704`), Open/Close stall (`3708`/`3711`), nearby stall browser & buy (`PMARKET_OPEN_BRD` `3710`, `ITEM_INFO` `3716`, `BUY` `3714`). Verified live with real server inventory items (`uezest_v280_verify4_panels.png`).
     - **2-Sided Trade (`TradeFullWindowBox`):** My Offer vs Partner Offer lists, bag item picker (`TRADE_ITEM_REGIST` `3488`), Gold offer (`3492`), Lock (`4699`), Agree (`3485`), Cancel (`3495`).
     - **Interactive Locker/Storage (`[L]`):** 3 Channels, live Storage & Character Gold display, Deposit/Withdraw Gold (`3454`/`3455`) & Items (`3449`/`3447`). Verified live on screen (`uezest_v280_verify4_panels.png`).
     - **Party HP Overlay HUD (`[P]`) & Upgraded Club Window (`[G]`):** Live Party member HP progress bars (`PARTY_MBR_DETAIL`/`PARTY_MBR_POINT` `3473`/`3475`), Club info, editable Club Notice (`CLUB_NOTICE_REQ` `3822`), and member list.
5. **Unified Master Player + 21 Per-Weapon Authentic `.bin` Animations & 12 Elemental Skill VFX Textures (Step 4):**
   - `/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/` provides all 5 weapon classes' authentic `.bin` clips (`Brawler a_m_15`, `Sword a_m_02`, `Bow a_m_06`, `Staff a_m_08`, `Gun a_m_19` + `Die a_m_01`) switched dynamically in `SetWeaponType(ClassIdx)`.
   - `/Game/RanEffects/` added to `DirectoriesToAlwaysCook` with 12 RAN effect textures (`Fire`, `Ice`, `Lightning`, `Poison`, `Heal`, `Plasma`, `Slash`, `Nova`, `Circle1/2`, `Flare`, `Shining`) driven per-skill by `TriggerSkillVfxForSkill()`.
6. **Packaged Shipping Build, Launcher & Release (`v2.8.0`):**
   - Playable exe: `Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe` (`Play-UEZEST.bat`)
   - Auto-updating Launcher: `UEZEST-Launcher.ps1` (checks GitHub `Release/release_manifest.json`).
   - Release archive: `Release\UEZEST_v2.8.0_Win64_Shipping.zip` (`959.50 MB`, SHA256 `B31D9EA2A714639179040E66BD8960D36BC0A6053B34D372C4DB81502358C554`).

## Honest Remaining Caveats
- Out of 347 total `.chf` Crow models, the 12 core campus/field mob types are rigged with authentic `.bin` animations; remaining dungeon/late-game mobs still use static `.chf` models (can be expanded anytime using `scratch\bake_step1_rigs.py`).
- Multi-player interactive flows (2-player Trade completion, Party HP updates from a 2nd online client, Club Notice/Member broadcast) are wired to exact Juver2010 opcodes and rendered cleanly in UI, and need a 2nd simultaneous online account to exercise end-to-end server round-trips.
- Logging in twice within ~60 seconds returns AgentServer `Code=23`; wait ~65 s between automated logins.
- Verification CLI flags available on Shipping exe: `-RanAutoTest`, `-RanTestTarget`, `-RanTestArmor`, `-RanTestPanels`, `-RanTestCharSelect`.
