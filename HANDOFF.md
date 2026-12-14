# UEZEST — Agent Handoff Guide (v2.9.0)

## Quick Context
- **Project:** `C:\Users\admin\Documents\Unreal Projects\UEZEST\UEZEST.uproject`
- **Engine:** Unreal Engine **5.8.4** (`C:\Users\admin\Epic Games\UE_5.8`)
- **GitHub Repo:** `https://github.com/korawit2020g-lgtm/UE5.git` (branch `main`)
- **Live Juver2010 Server:** `140.99.98.179:7001` (Login) / `7502` (Agent) / `7103` (Field), Ver Patch=`83`, Game=`1051`, test account `jv111`/`123456` (`Gnngng` Lv.49 Female Gunner & `หมัดมวย` Lv.250 Male Brawler).
- **Read-Only Reference Client:** `D:\Juver2010\Client_Slim_20261205` and `D:\Juver2010\Source` — **NEVER MODIFY THESE FOLDERS!**

## Current Completed State (`v2.9.0`)
1. **Authentic Client Proportions (`0.74x` Scale) + Male & Female Master Players (`42` Per-Weapon `.bin` Clips):**
   - Calibrated `ARanPlayerCharacter`, Remote PCs, Weapons, Headgear, Capsules (`radius 30, half-height 70`), and Crows to authentic RAN Online Client proportions (`0.74x`, ~133 cm) matching Sacred Gate archways, fences, and monuments (`uezest_v290_closeup.png`, `uezest_v290_male_closeup.png`).
   - **Male (`SKM_RanPlayer_Master`, `a_m_XX`) & Female (`SKM_RanPlayer_Female`, `a_w_XX`)** auto-selected from `ClassFlags` (21 per-weapon `.bin` clips per gender covering Brawler `15`, Sword `02`, Bow `06`, Staff `08`, Gun `19` + Die `01`). Verified live on screen (`Gnngng` Female Gunner in `uezest_v290_closeup.png`, `หมัดมวย` Male Brawler in `uezest_v290_male_closeup.png`).
2. **Exact Multi-Bone Skin-Retargeted 3D Modular Body Armor (`SetLeaderPoseComponent`) — Zero Arm Stretch & Zero Checkerboard:**
   - Re-baked all 12 100%-textured modular armor skeletal meshes (`scratch\bake_v290_all.py`) using exact multi-bone skin retargeting (`sum w_i * master_world_gl[b_i] * IBM_piece_gl[b_i] * v_piece`) — fixed stretched left hand (`SKM_Armor_Hand_Acc01`) to millimeter-exact hand bounds (`Y=[1.46..1.52], Z=[-0.07..+0.08]`).
   - Replaced `M_Ran_Invisible` skeletal material override (which triggered UE5 Shipping `WorldGridMaterial` gray checkerboard) with native `USkinnedMeshComponent::ShowMaterialSection(MatSlot, 0, false, 0)` on both local player and remote PCs.
   - **Verified up close on screen (`uezest_v290_male_closeup.png`):** crisp glossy leather Dandy Jacket, Pants, Gloves, and Boots with zero arm stretch and zero checkerboard.
3. **23 Verified Rigged Skeletal Crows & Bosses + Real `Attack/Skill/Die` Playback & Ground Snapping:**
   - Fixed `SAnimation` v`0x0100` parser (80-byte aligned `SMatrixKey`: 4B `dwTime` + 12B `D3DXMATRIXA16` pad + 64B matrix) in `scratch\bake_step1_rigs.py` alongside the v`0x0103` `dwGarbageValue` fix.
   - Expanded rigged Crows from 12 → **23 types** in `/Game/RanChars/CrowsRigged/`, all 100% textured with 5 clips (`Idle/Walk/Attack/Skill/Die`):
     - `Kneels Fields`, `Didi/Geek`, `Fu`, `Master Fu`, `Little Vulgarian`, `Vulgarian`, `Punk Head`, `Broom's Head`, `Broom's Head Master`, `Little Hime`, `Hime`, `Hime Leader`, `Ardee Boy`, `Henchman/Ops`, `Gibbs`, `Skinhead`, `Drunkard`, `Flame Halogen`, `Shadow Crow`, `Blood Hunter/Bat`, `Blood Drinker`, `Dark Swordsman`, `Dark Swordsman Jr.`.
   - Wired `CROW_ATTACK` (`3613`) / `CROW_SKILL` (`3616`) / `Die` playback + `RanSnapEntityToGround()` terrain line-tracing.
4. **Full Live Economy, Social & 3D CharSelect Systems (v2.8.0+):**
   - Live 3D Character Select (`NET_MSG_REQ_CHA_BINFO` `2353` → `SCHARINFO_LOBBY` `2441`) displaying real Thai/English names, levels, classes, schools, HP, and live 3D weapon/armor preview (`uezest_v280_verify5_charsel.png`).
   - Upgraded interactive Private Market, 2-sided Trade, 3-channel Locker/Storage (`[L]`), Party HP HUD (`[P]`), and Club Notice/Member panel (`[G]`) in `RanPhaseRXExtensions.cpp`.
   - 12 authentic elemental RAN skill VFX textures cooked via `/Game/RanEffects`.
5. **Packaged Shipping Build, Launcher & Release (`v2.9.0`):**
   - Playable exe: `Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe` (`Play-UEZEST.bat`)
   - Auto-updating Launcher: `UEZEST-Launcher.ps1` (checks GitHub `Release/release_manifest.json`).
   - Release archive: `Release\UEZEST_v2.9.0_Win64_Shipping.zip` + `Release\release_manifest.json`.

## Honest Remaining Caveats
- Modular per-piece `s_w_*` female armor swapping is not baked yet (`SKM_RanPlayer_Female` currently renders her textured default female student combat outfit cleanly while male characters have the 12 modular `s_m_*` armor/costume pieces).
- Out of 347 total `.chf` Crow models, the 23 primary campus/field/boss types are rigged with authentic `.bin` clips; remaining exotic/late-game dungeon mobs use static `.chf` meshes (expandable with `scratch\bake_step1_rigs.py`).
- Multi-player interactive round-trips (2-player Trade completion, live 2nd-player Party HP updates, Club Notice/Member broadcast) require 2 simultaneous online accounts to test end-to-end.
- Verification CLI flags on Shipping exe: `-RanAutoTest`, `-RanTestCharIdx=0|1`, `-RanTestTarget`, `-RanTestArmor`, `-RanTestCloseUp`, `-RanTestPanels`, `-RanTestCharSelect`. Wait ~65s between automated logins (`AgentServer Code=23`).
