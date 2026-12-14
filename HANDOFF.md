# UEZEST — Agent Handoff Guide (v3.0.1)

## Quick Context
- **Project:** `C:\Users\admin\Documents\Unreal Projects\UEZEST\UEZEST.uproject`
- **Engine:** Unreal Engine **5.8.4** (`C:\Users\admin\Epic Games\UE_5.8`)
- **GitHub Repo:** `https://github.com/korawit2020g-lgtm/UE5.git` (branch `main`)
- **Live Juver2010 Server:** `140.99.98.179:7001` (Login) / `7502` (Agent) / `7103` (Field), Ver Patch=`83`, Game=`1051`, test account `jv111`/`123456` (`Gnngng` Lv.49 Female Gunner & `หมัดมวย` Lv.250 Male Brawler).
- **Read-Only Reference Client:** `D:\Juver2010\Client_Slim_20261205` and `D:\Juver2010\Source` — **NEVER MODIFY THESE FOLDERS!**

## Current Completed State (`v3.0.1`)
1. **Brand-New Upright Playable Female Master (`SKM_RanPlayer_Female`) + 11 Modular Female 3D Armor Sets (`SKM_FArmor_*`) + Two-Sided Alpha-Masked Hair (`M_RanChar_Skel_Masked`):**
   - Straightened `Bip01` bind rotation on `SKM_RanPlayer_Female` + all 11 Female armor GLBs (`scratch\bake_v301_female_upright.py`) from `npc_teacher_as.mxf`'s 11.5° tilt to exact upright (`Bip01_Pelvis local q=(-0.5,-0.5,+0.5,+0.5)`), reducing `a_w_19_stay` lean from `+10.7°` to `+0.5°` (`uezest_v301_female_upright.png`).
   - Replaced NPC teacher female model (`npc_teacher_as.mxf` with baked bow/hood) with a clean composite playable RAN Female (`scratch\bake_v300_female_and_mobs.py`): anime face (`w1_face00`), two-sided alpha-masked hair (`w_hair01_a`), Cute Sailor School Uniform (`w_cuteschoollook`), female hands (`w_cos_hand01`), and all 21 authentic female `a_w_XX_*` `.bin` weapon clips.
   - Solved 3ds Max generic `Bone01..Bone99` cross-file collision in `map_to_master_bone()` (only matching canonical `Bip01*` bones directly and retargeting secondary cloth/skirt bones via per-submesh `ref_mat`) — verified pleated skirt sits cleanly at exact waist-to-shoe bounds (`Y=[0.00..+1.09]`).
   - Created `/Game/RanChars/M_RanChar_Skel_Masked` duplicated from `M_RanChar_Skel` (`bUsedWithSkeletalMesh=True`, `BLEND_MASKED`, `TwoSided=True`, `Alpha -> OpacityMask`) — zero checkerboard in Shipping builds!
   - Added 11 skin-retargeted Modular Female 3D armor/costume pieces in `/Game/RanChars/ArmorFemale/` (Dandy Upper/Hand/Foot, Gray Jacket, Vest School, Bad School, Cute School Skirt, Bad School Skirt, Party Skirt, Party Costume, 10Y Suit) + smart slot-name `RanSetBaseBodyRegionVisible()` supporting both Male (5-slot) and Female (10-slot) base bodies.
   - **Visually verified up close on screen (`uezest_v300_female_verified.png`):** crisp anime female face, silver braided alpha-masked hair, pleated school skirt, white knee-high boots resting flush on the ground, natural hands, and exact `0.52x` Client proportions!
2. **Exact 1:1 Client Proportions (`0.54x` Male / `0.52x` Female), Zero Arm Stretch, Zero Sunken Feet & Clean `Q W E A S D` Bar:**
   - Fixed `Bip01_L_Hand` parent (`Scene_Root` → `Bip01_L_Forearm`) in `SKM_RanPlayer_Master` and all 12 male armor pieces + single-mesh Male School Uniform (`SKM_Armor_Costume_School`).
   - Fixed `BaseZ = -52.0f` matching Capsule HalfHeight `52.0f`, exact Juver2010 `CharClassToGender` female bitmask `(0x0004 | 0x0008 | 0x0020 | 0x0040 | 0x0080 | 0x0800 | 0x2000 | 0x8000)` across both live world and 3D CharSelect (`ApplyCharSelectPreview`), unarmed weapon hiding, and `ITEM_CURE`-only `Q W E A S D` potion bar.
3. **48 Verified Rigged Skeletal Crows & Bosses (`+25 NEW` in v3.0.0) + Real `Attack/Skill/Die` Playback & Ground Snapping:**
   - Expanded rigged Crows from 23 → **48 types** in `/Game/RanChars/CrowsRigged/` (all 100% textured with 5 `.bin` clips each: `Idle/Walk/Attack/Skill/Die`), adding 25 iconic field, campus, prison, and boss mobs (`s_gum_boss01`, `s_mob_1d_03`, `s_mob_2d_01`, `s_mob_3d_01`, `s_mob_ark`, `s_mob_bd_01`, `s_mob_beno`, `s_mob_bg_01`, `s_mob_bi_01`, `s_mob_bl_01/02`, `s_mob_bo_01`, `s_mob_bp_01`, `s_mob_by_01/02/03`, `s_mob_bz_01`, `s_mob_cannon`, `s_mob_cat`, `s_mob_cd_01`, `s_mob_ce_01`, `s_mob_cg_01/02`, `s_mob_chain`).
4. **Full Live Economy, Social & 3D CharSelect Systems (v2.8.0+):**
   - Live 3D Character Select (`NET_MSG_REQ_CHA_BINFO` `2353` → `SCHARINFO_LOBBY` `2441`) displaying real Thai/English names, levels, classes, schools, HP, and live 3D weapon/armor preview (`uezest_v280_verify5_charsel.png`).
   - Upgraded interactive Private Market, 2-sided Trade, 3-channel Locker/Storage (`[L]`), Party HP HUD (`[P]`), and Club Notice/Member panel (`[G]`) in `RanPhaseRXExtensions.cpp`.
   - 12 authentic elemental RAN skill VFX textures cooked via `/Game/RanEffects`.
5. **Packaged Shipping Build, Launcher & Release (`v3.0.1`):**
   - Playable exe: `Packaged_Shipping\Windows\UEZEST\Binaries\Win64\UEZEST-Win64-Shipping.exe` (`Play-UEZEST.bat`)
   - Auto-updating Launcher: `UEZEST-Launcher.ps1` (checks GitHub `Release/release_manifest.json`).
   - Release archive: `Release\UEZEST_v3.0.1_Win64_Shipping.zip` + `Release\release_manifest.json`.

## Honest Remaining Caveats
- Out of 347 total `.chf` Crow models, the 48 primary campus/field/boss types are rigged with authentic `.bin` clips; remaining late-game/exotic dungeon mobs use static `.chf` meshes (expandable with `scratch\bake_step1_rigs.py`).
- Multi-player interactive round-trips (2-player Trade completion, live 2nd-player Party HP updates, Club Notice/Member broadcast) require 2 simultaneous online accounts to test end-to-end.
- Remote PC spawn packets (`NET_MSG_GCTRL_DROP_PC`) currently use Male `SKM_RanPlayer_Master` with modular armor until `FRanRemotePlayerInfo` parses `m_emClass` from `SDROP_CHAR` for remote gender switching.
- Verification CLI flags on Shipping exe: `-RanAutoTest`, `-RanTestCharIdx=0|1`, `-RanTestTarget`, `-RanTestArmor`, `-RanTestCloseUp`, `-RanTestPanels`, `-RanTestCharSelect`. Wait ~65s between automated logins (`AgentServer Code=23`).
