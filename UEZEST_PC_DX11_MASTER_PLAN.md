# UEZEST — Master Roadmap: 100% Real RAN Online PC Client on UE5 DX11 (`v4.3.0` – `v4.9.0`) → Mobile Cross-Play (`v5.0.0`)

## North-Star Vision
1. **Stage 1 (`v4.3.0` – `v4.9.0`) — 100% Authentic RAN Online PC Client on UE 5.8.4 (DX11 `PCD3D_SM5` Primary + DX12 `PCD3D_SM6` Optional, Full `.rcc` & Deep Parity):**
   - **Completed Baseline (`v4.3.0` – `v4.6.0`):** Delivered a drop-in **RAN Online PC Client** running on **DirectX 11 (`PCD3D_SM5`)** by default (with DX12 Lumen Ultra selectable in Launcher), zero debug clutter in HUD/chat, 100% authentic PC mouse & keyboard controls (`NSRProfile.cpp` / `InnerInterface.cpp` / `GLCharacter.cpp`), visual icon slot grids + unified `Hold Item` across all item windows, 20-slot `[C]`, box/consumable opcodes, LevelEdit `DXLANDEFF` world effects (`39,465` `.egp` layers), `1,048/1,328` rigged Crows/NPCs, `68` `PlayerV2` clips, Rank/MMR badges, `4,587` `ItemCpsMap` rows, `140` `.pie`/`.pis` props (`13,597` HISM placements), and a `74/74` Dual-RHI sweep at `179.5 FPS` (`DX11` 1080p High).
   - **Remaining Execution Plan (`v4.7.0` – `v4.9.0`):** Achieve **100% Full `.rcc` Coverage & Deep Parity** across all client archives in `D:\Juver2010\Client_Slim_20261205\data\` (`Effect.rcc` skill `.egp` VFX + `textures\effect\`, `EffectChar.rcc`, `Animation.rcc` `StrikeFrame`/`Sound Trigger`, `sounds\sfx\wavtable.sg` + `826` `.wav` SFX, `exptable_pc.bin`, `SetOption*`, all `8` `Bus*.ini` & `taxistation.tsf`/`.ini`, full `SkinObject.rcc`, remaining `7,253` `.bin` + loose `.x` clips/skins/skeletons, `280` unrigged Crow/NPC rows, `Level.rcc` `DxSoundMan` ambient sounds, remaining `GLogic.rcc` core tables, and live-server-verified `140.99.98.179` Juver2010 subsystems).
2. **Stage 2 (`v5.0.0`) — `UEZEST Mobile` (Android / iOS Cross-Play):**
   - Reuse the 100%-complete cross-platform `RanNetBridge` core, Juver2010 protocol bridge, and DX11-aligned non-Lumen PBR pipeline to ship Touch Controls, Mobile HUD/UI, `Vulkan`/`GLES3.2` + `ASTC` rendering, and an In-App Asset Patcher (`<= 200 MB` APK/AAB + on-demand pak) connecting to the same live Juver2010 server (`140.99.98.179:7001/7502/7103`).

### Mobile-Readiness Architectural Guardrails (Apply Throughout Stage 1)
- **Strict Protocol / Input Decoupling:** Keep all Juver2010 protocol & game logic cleanly inside `URanNetBridgeSubsystem` and core helpers — strictly separated from PC-only Mouse/Keyboard/Slate UI input layers (`RanGameMode.*`, `RanParityWindows.*`) so Stage 2 can mount Touch controls & Mobile UI cleanly without duplicating gameplay logic.
- **Zero Win32-Only Runtime APIs:** `RanNetBridge` must remain 100% cross-platform using UE APIs (`FSocket`, `FPaths`, `IPlatformFile`) with zero `<windows.h>`, `WinHttp`, `WinSock`, `bcrypt`, `ShellExecute`, `CreateProcess`, `HWND`, or `FWindowsPlatform` runtime calls, and editor-only dependencies isolated inside `if (Target.bBuildEditor)` in `RanNetBridge.Build.cs`.
- **DX11 Non-Lumen / Non-VSM PBR Lookdev:** Keep `DefaultEngine.ini` aligned with `r.DynamicGlobalIlluminationMethod=0`, `r.ReflectionMethod=2`, `r.Shadow.Virtual.Enable=0` (Cascade Shadow Maps + SkyLight + SSR / Reflection Captures + PBR Normal/Roughness + Niagara), directly paving the way for Mobile `Vulkan` / `GLES3.2` + `ASTC` without lighting rework.

---

## Completed Baseline Summary (`v4.3.0` – `v4.6.0`)

| Version | Phase | Key Delivered Milestones & Verified Metrics | Release Archive & SHA-256 |
|---|---|---|---|
| **`v4.3.0`** | **Phase A** | • **DX11 Primary + Selector:** `DefaultGraphicsRHI_DX11` (`PCD3D_SM5`, CSM/SSR/SkyLight/ReflectionCaptures) + Launcher `"DirectX 11 (แนะนำ / เสถียร)"` vs `"DirectX 12 (Lumen Ultra)"` (`-dx11`/`-dx12`) + bundled `UEZEST_PCD3D_SM5.stable.upipelinecache` (`72,396 B`, `168` PSOs).<br>• **Zero Debug Clutter:** Stripped dev/debug strings from HUD & chat behind `-RanDevTools`/`-RanTestStyle3Audit`; added `[Esc]` menu, 4-tab `[O]` Settings (incl. BGM/SFX sliders & conflict-checked `Key Setting`), `[H]`/`[J]`/`[N]`/`[U]`/`[B]`/`[Y]`.<br>• **100% PC Controls:** Blocked Slate click-through (`IsCursorOverInteractiveUI()`), LMB hold walk, RMB skill cast / Player Context Menu (`Shift+Click` `bODER_P2P`), MMB/RMB-drag orbit, `Q W E A S D` quick slots, `1–9, 0` x `F1–F4`, `Alt`/`Ctrl`/`Z` modifiers, `Inspect` (`4971`/`4974`) & `FriendAdd` (`3052`–`3055`). | `Release\UEZEST_v4.3.0_Win64_Shipping.zip`<br>`2,117,675,177 B` (`1.97 GiB`, `975` entries)<br>`SHA256`: `7040cecf3295fb59388bbadc90c4068401b38fe0e851ad85005421393ec4de4d` |
| **`v4.4.0`** | **Phase B** | • **Visual Icon Slot Grids:** Replaced all text-only item lists with `ItemIcons.tsv` `SRanQuickSlotCell` grids on Locker `[L]` (`6x8` x `5` channels), 2-sided Trade (`6x2` + `6x2`), Private Market (`6x4`, preserving `"ตั้งชื่อร้าน"` `3702` vs `"เปิดร้าน"` `3708`), and Item Bank `[B]` (`5x10`).<br>• **20-Slot `[C]` & `HoldItem`:** Expanded `[C]` to all `20` `EMSLOT` slots (`0..19` + `"สลับอาวุธ"` `3318`/`3315` + `"C"` Disguise badge); added cursor-tracking `FloatingHoldItemBox` (`SLOT_HOLD=20`) + `REQ_HOLD_TO_FIELD` (`3308`).<br>• **Item & Social Opcodes:** Added `ITEM_BOX` (`3497`/`3498`), `ITEM_RANDOMITEM` (`3586`/`3587`), Disguise/Cleanser/Reset/PetFood/VehicleOil/SkillBook/Recall/Teleport, full `[F]`/`[P]`/`[G]` social parity + clickable chat `/w` (`13/13` QA + `3/3` Static + `2/2` Cross-Run Parity PASS; building on `v4.0.0`'s `287` `GATE_OUT` portals with `"[E] วาร์ป: <DestMapName>"`). | `Release\UEZEST_v4.4.0_Win64_Shipping.zip`<br>`2,117,780,802 B` (`1.97 GiB`, `975` entries)<br>`SHA256`: `1210276948e3c7d012014e392b4941a3535376418980c95456dc89d231febb09` |
| **`v4.5.0`** | **Phase C** | • **LevelEdit `DXLANDEFF` Effects:** Extracted `689` map effect placements (`MapEffectsRegistry.tsv`) + `39,465` `.egp` layers (`EffectEgpRegistry.tsv`) + `31/31` `LevelEditTex` rendered via `FRanLevelEffectManager`.<br>• **Rigging & `PlayerV2` Clips:** Fixed Wings (`Bip01_Spine2`) & Vehicle bone parity; batch-rigged `109` Crows/NPCs (`1,048/1,328` rigged in `CrowChfMap.tsv`); expanded `PlayerV2` to `68/68` Male & Female clips.<br>• **SFX & Rank/MMR Badges:** Expanded SFX bank (`144` direct-loaded / `146` cached, `280` IoStore SFX assets); bound `ranks`/`ranks2`/`gui_mmr.dds` (`11` rank textures) into `[C]` & overhead nameplates. Verified at `205.7 FPS` (`DX11` 1080p High), Gate 1 `15/15`, Gate 2 PASS. | `Release\UEZEST_v4.5.0_Win64_Shipping.zip`<br>`2,169,487,447 B` (`2.02 GiB`, `999` entries)<br>`SHA256`: `e8b25fedea0180fb7f00755abf77ac0472a82c7a91f289fa245f83f78199a858` |
| **`v4.6.0`** | **Phase D (Current)** | • **Expanded Skin & Props:** `ItemCpsMap.tsv` expanded to `10,906` rows (`4,587` mapped: `HEAD=502/524`, `BODY=2236/7986` incl. `172` `Scene_Root`-calibrated Male+Female rigs, `WEAPON=1571/2118`, `WING=111/111`, `VEHICLE=167/167`); imported `140` `.pie`/`.pis` map props (`MapPropsRegistry.tsv`: **`13,597` HISM placements** across `35` maps, `239` `MI_Prop_*` `ISM=True`).<br>• **Full Verification:** `74/74` Dual-RHI (`DX11` & `DX12`) sweep (`LoadedOK=74`, `FallbackCount=0`, `MissingLevelEff=0`, `MissingProps=0`), **`179.5 FPS`** (`DX11` 1080p High, `5.57 ms`, `942.6 MB` VRAM, `1,123` draw calls), Gate 1 `29/29`, `5/5` Static/Delta-Patch, `5/5` Cross-Run Parity, and 2-Account Live QA (`jv111` + `jv222`) PASS. | `Release\UEZEST_v4.6.0_Win64_Shipping.zip`<br>`2,260,308,813 B` (`2.10 GiB`, `1,000` entries)<br>`SHA256`: `7aeb1d708e97969fc921c4fdde7bd4101a38a39899b5fff9db7e689c6adeca69`<br>(`patch_manifest.json`: `1,000` files, `2,474,396,657 B`) |

---

## Complete `.rcc` & Reference Client Coverage Audit (`D:\Juver2010\Client_Slim_20261205`)

### 1. All 10 `.rcc` Archives in `D:\Juver2010\Client_Slim_20261205\data\` (`33,514` Encrypted Entries)

| # | Archive Path (relative to `Client_Slim_20261205\`) | Size (Bytes / MB) | File Count | Extension Breakdown | UEZEST Status / Target Phase |
|---|---|---|---|---|---|
| 1 | `data\animation\Animation.rcc` | `10,513,411 B` (`10.03 MB`) | `7,392` | `.cfg`: `7,392` (`10` w/ `STRIKE*`, `2,528` w/ `SOUND`/`WAV` triggers) | **`v4.7.0`** — parse `StrikeFrame` & `Sound Trigger` metadata into C++ runtime |
| 2 | `data\effect\Effect.rcc` | `40,586,844 B` (`38.71 MB`) | `5,946` | `.egp`: `5,946` (`5,851` parsed into `39,465` layers in `EffectEgpRegistry.tsv`; `95` empty/header-only `.egp` skipped) | **`v4.5.0`** (Map `DXLANDEFF`) → **`v4.7.0`** (Skill `.egp` in `RanVfxAudioManager.cpp`) |
| 3 | `data\effect\char\EffectChar.rcc` | `342,202 B` (`0.33 MB`) | `243` | `.effskin_a`: `190`, `.effskin`: `53` | **`v4.7.0`** — character/body/weapon-grade skin effects |
| 4 | `data\glogic\GLogic.rcc` | `33,346,541 B` (`31.80 MB`) | `329` | `.crowsale`: `117`, `.charset`: `101`, `.ini`: `32`, `.npcex`: `21`, `.classconst`: `16`, `.npcshop`: `10`, `.bin`: `8`, `.txt`: `6`, `.cpshop`: `3`, `.asf`: `2`, `.cshop`: `2`, `.bp`: `1`, `.mnsf`: `1`, `.charclass`: `1`, `.isf`: `1`, `.ims`: `1`, `.mst`: `1`, `.hlp`: `1`, `.sdsf`: `1`, `.sgsf`: `1`, `.ssf`: `1`, `.tsf`: `1` | Core TSVs done (`v3.7–v4.0`); `exptable_pc.bin`, `SetOption*`, `Bus*`/`taxi*` in **`v4.7.0`**; remaining core tables & live-enabled subsystems in **`v4.9.0`** |
| 5 | `data\glogic\level\Level.rcc` | `53,022,304 B` (`50.57 MB`) | `305` | `.lev`: `305` | Portals/Lights/Effects/Props done (`v4.0–v4.6`); **`v4.8.0`** — `DxSoundMan` ambient point sounds |
| 6 | `data\glogic\npctalk\NpcTalk.rcc` | `4,340,047 B` (`4.14 MB`) | `371` | `.ntk`: `371` | **Done** (`v3.7.0` → `NpcTalkRegistry.tsv`, `12,301` rows) |
| 7 | `data\glogic\quest\Quest.rcc` | `1,753,880 B` (`1.67 MB`) | `921` | `.qst`: `920`, `quest.lst`: `1` | **Done** (`v3.7.0` → `QuestRegistry.tsv`, `779` quests) |
| 8 | `data\glogicserver\GLogicServer.rcc` | `501,342 B` (`0.48 MB`) | `572` | `.genitem`: `572` | **SERVER-ONLY (NOT needed in UEZEST client)** |
| 9 | `data\map\Map.rcc` | `133,260 B` (`0.13 MB`) | `342` | `.mmp`: `342` | **Done** (`v3.7.0` → `MapRegistry.tsv` minimap UV bounds) |
| 10 | `data\skinobject\SkinObject.rcc` | `37,565,167 B` (`35.82 MB`) | `17,093` | `.cps`: `12,744`, `.abl`: `1,657`, `.chf`: `885`, `.abf`: `752`, `.aps`: `749`, `.vps`: `205`, `.vcf`: `101` | Partial in `v4.6.0` (`4,587` mapped in `ItemCpsMap.tsv`); **`v4.8.0`** — remaining `.cps`/`.abl`/`.chf`/`.abf`/`.aps`/`.vps`/`.vcf` |

### 2. Loose Asset Folders, Audio, Textures & Client Data Audits

| Asset / Table | Audited Metric / Breakdown | UEZEST Status / Target Phase |
|---|---|---|
| `sounds\sfx\wavtable.sg` | `56,942 B`; `1,264` `.wav` tokens (`907` unique EUC-KR+ASCII / `786` ASCII-unique), **`647` disk `.wav` matches** | **`v4.7.0`** — map SFX lookup IDs/names to full disk `.wav` bank |
| `sounds\sfx\` | **`826` `.wav` files** (`1` `wavtable.sg`) | Currently `280` IoStore SFX assets (`146` cached in `v4.5.0`); expand to full **`826`** in **`v4.7.0`** |
| `sounds\bgm\` | **`23` `.ogg` files** | **Done** (`23/23` imported in `v3.5.0`) |
| `textures\effect\` | **`1,545` files** | `31` `LevelEditTex` imported in `v4.5.0`; **`v4.7.0`** imports remaining skill/char effect textures |
| `data\skeleton\` (loose) | `746` total: **`34` `.x`**, `711` `.mxf`, `1` `.lst` | **`v4.8.0`** — audit & convert remaining `34` `.x` skeletons |
| `data\skin\` (loose) | `4,126` total: **`116` `.x`**, `3,989` `.mxf`, `10` `.nor`, `8` `.enm`, `2` `.xgn`, `1` `.lst` | **`v4.8.0`** — convert remaining `116` `.x` skins + `SkinObject.rcc` |
| `data\animation\` (loose) | `7,274` total: **`7,253` `.bin`** (`959` `a_m_*`, `943` `a_w_*`, `~180` vehicle [`167–180`], `~472` pet [`472–494`], `~4,690–4,700` mob/npc), **`18` `.x`**, `1` `.chf`, `1` `.vps`, `1` `Animation.rcc` | **`v4.8.0`** — batch-import remaining skill/pet/vehicle/mob `.bin` + `18` `.x` clips |
| `data\piece\` & `data\object\` (loose) | `data\piece\`: `1,358` (`732` `.pie15`, `424` `.pis`, `202` `.pie`); `data\object\`: `827` (`683` `.x`, `144` `.mxf`) | `140` missing props imported in `v4.6.0` (`MapPropsRegistry.tsv` `13,597` placements) |
| `Content\RanData\CrowChfMap.tsv` | `1,328` data rows (`1,329` lines w/ header): **`1,048` rigged**, **`280` unrigged** | **`v4.8.0`** — rig remaining `280` Crow/NPC rows |
| `Content\RanData\EffectEgpRegistry.tsv` | `39,465` layer rows (`39,466` lines w/ header) across `5,851` unique `.egp` stems | Generated in `v4.5.0`; **`v4.7.0`** reuses for skill `.egp` playback |
| `skill.ssf` `sEXT_DATA` (`991` skills) | **`779/991`** skills reference `.egp` (`887` unique `.egp` stems; `779/991` w/ target/zone/holdout `.egp` fields [`806` incl. `strSELFBODY`/`strTARGBODY01..02`]): `strSELFZONE01`=`486`, `strSELFZONE02`=`128`, `strSELFZONE03`=`1`, `strTARG`=`292` (`strTARGET` alias), `strTARGZONE01`=`659`, `strTARGZONE02`=`349`, `strTARGZONE03`=`2`, `strSELFBODY`=`3`, `strTARGBODY01/02`=`0/2`, `strHOLDOUT`=`20` | **`v4.7.0`** — extract `sEXT_DATA` `.egp` columns into `SkillEffectsRegistry.tsv` (or extend `SkillMeta.tsv`) & wire into `RanVfxAudioManager.cpp` |
| `exptable_pc.bin` | **`300`** level EXP thresholds (`59`, `68`, `79`, ..., `100`) | **`v4.7.0`** — wire exact EXP% bar calculation (`RanNetBridgeSubsystem`) |
| `SetOptionData.sdsf` & `SetOptionGen.sgsf` | `SetOptionData.sdsf` (`277 B`, `ver=0x100`, `1` set `"The Black Dragons"`); `SetOptionGen.sgsf` (`175 B`, `ver=0x100`, `1` gen `"Black Dragon"`) | **`v4.7.0`** — parse & display Set Option piece counts/bonuses in item tooltips |
| `Bus*.ini` (`8` files) & `taxistation.tsf`/`.ini` | `Busmain.ini` (`47` lines / `44` stops), `busstation.ini` (`54` lines / `51` stops), `BusSchoolWar.ini` (`4` lines / `1` stop), `Bus3rdEvent.ini` (`7` lines / `4` stops), `BusDBS.ini` (`4` lines / `1` stop), `BusExtra.ini` (`4` lines / `1` stop), `BussSryun.ini` (`5` active lines [`8` total] / `2` `Statin_Info` stops), `NPC_Bus_W_Vacation.ini` (`4` lines / `1` stop); `taxistation.tsf` (`2,776 B`, `ver=0x200`, BasicCharge=`8,000`, **`42` station entries**); `taxistation.ini` (`49` total / `42` active lines, **`38` `STATION` rows**, indices `0..37`) | **`v4.7.0`** — replace stub bus/taxi lists with full `Bus*.ini` + `taxistation.tsf` destination UI |

---

## Remaining Stage 1 Execution Plan (`v4.7.0` – `v4.9.0`: Full `.rcc` & Deep Parity)

### Phase E (`v4.7.0`) — Real Skill `.egp` VFX, `EffectChar.rcc`, `Animation.rcc` Frame Triggers, `wavtable.sg`, `exptable_pc.bin`, `SetOption*` & Full Bus/Taxi
1. **Real Skill `.egp` VFX (`Effect.rcc` + `skill.ssf` `sEXT_DATA` + `textures/effect/`):**
   - Extend `Tools/sync_client_data.py` to export `skill.ssf` `sEXT_DATA` `.egp` filenames (`strSELFZONE01`=`486`, `strSELFZONE02`=`128`, `strSELFZONE03`=`1`, `strTARG`=`292` / `strTARGET` alias, `strTARGZONE01`=`659`, `strTARGZONE02`=`349`, `strTARGZONE03`=`2`, `strSELFBODY`=`3`, `strTARGBODY01/02`=`0/2`, `strHOLDOUT`=`20`) covering **`779/991`** skills w/ target/zone/holdout `.egp` fields (`887` unique `.egp` stems; `806` incl. `strSELFBODY`/`strTARGBODY01..02`) into `Content/RanData/SkillEffectsRegistry.tsv` (or extended `SkillMeta.tsv`).
   - Reuse `EffectEgpRegistry.tsv` (`39,465` parsed layers across `5,851` stems from `Effect.rcc` `5,946` `.egp`) and batch-import the remaining missing textures from `textures\effect\` (`1,545` files total).
   - Wire real per-skill `.egp` layer playback (`SELFZONE`/`TARGZONE`/`SELFBODY`/`TARGBODY`/`TARG`/`HOLDOUT`) into `RanVfxAudioManager.cpp` (replacing the 10 generic `NS_Ran_*` archetype fallbacks while keeping Niagara parameter pooling and `[O]` Low–Epic scaling).
2. **`EffectChar.rcc` (`190` `.effskin_a` + `53` `.effskin`) Character/Body/Weapon Effects:**
   - Parse `data\effect\char\EffectChar.rcc` (`243` files, `342,202 B`) into `Content/RanData/EffectCharRegistry.tsv` and bind authentic character/body/weapon-grade skin effects in `RanCharacterAppearance.*` and `RanVfxAudioManager.*`.
3. **`Animation.rcc` (`7,392` `.cfg`) `StrikeFrame` & `Sound Trigger` Runtime Wiring:**
   - Parse all `7,392` `.cfg` files from `data\animation\Animation.rcc` (`10` w/ `STRIKE*` hit frames and `2,528` w/ `SOUND`/`WAV` triggers) into `Content/RanData/AnimCfgRegistry.tsv`.
   - Wire `StrikeFrame` & `Sound Trigger` timeline callbacks into runtime C++ (`RanVfxAudioManager.*`, `RanPlayerCharacter.*`, `RanRemotePlayerManager.*`, `RanNpcAnimHelper.*`) so hit impacts and swing/cast SFX fire at authentic keyframe timings.
4. **`sounds\sfx\wavtable.sg` + Full `826` `.wav` SFX Bank:**
   - Parse `sounds\sfx\wavtable.sg` (`56,942 B`; `1,264` `.wav` tokens [`907` unique EUC-KR+ASCII / `786` ASCII-unique], `647` disk `.wav` matches) and batch-import all **`826` `.wav` files** from `sounds\sfx\` (expanding from `280` IoStore SFX assets / `146` cached) into `AudioRegistry.tsv` + `RanVfxAudioManager.*`.
5. **`exptable_pc.bin`, `SetOptionData.sdsf` / `SetOptionGen.sgsf` & Full `Bus*.ini` / `taxistation.tsf`:**
   - **`exptable_pc.bin` (`300` levels):** Export exact 300-level thresholds (`59`, `68`, `79`, ..., `100`) into `Content/RanData/ExpTable.tsv` and wire exact EXP% bar calculation in `RanNetBridgeSubsystem.*` + HUD.
   - **`SetOptionData.sdsf` + `SetOptionGen.sgsf`:** Parse `SetOptionData.sdsf` (`277 B`, `ver=0x100`, `"The Black Dragons"`) and `SetOptionGen.sgsf` (`175 B`, `ver=0x100`, `"Black Dragon"`) into `Content/RanData/SetOptionRegistry.tsv` and render active/inactive Set Option bonuses inside item tooltips (`RanParityWindows.*` / `RanQuickbarSync.*`).
   - **All `8` `Bus*.ini` & `taxistation.tsf`/`.ini`:** Parse `Busmain.ini` (`47` lines / `44` stops), `busstation.ini` (`54` lines / `51` stops), `BusSchoolWar.ini` (`4` lines / `1` stop), `Bus3rdEvent.ini` (`7` lines / `4` stops), `BusDBS.ini` (`4` lines / `1` stop), `BusExtra.ini` (`4` lines / `1` stop), `BussSryun.ini` (`5` active lines [`8` total] / `2` `Statin_Info` stops), `NPC_Bus_W_Vacation.ini` (`4` lines / `1` stop), `taxistation.tsf` (`2,776 B`, `ver=0x200`, BasicCharge=`8,000`, `42` entries), and `taxistation.ini` (`49` total / `42` active lines, **`38` `STATION` rows**, indices `0..37`) into `Content/RanData/TransportRegistry.tsv`, replacing stub bus/taxi lists in `RanNetBridgeSubsystem.*` & `RanParityWindows.*`.
6. **Phase E Gate & Release (`v4.7.0`):**
   - Run `Tools/sync_client_data.py --check`, verify skill `.egp` VFX, `EffectChar`, `StrikeFrame`/SFX timing, `wavtable.sg` playback, exact EXP%, SetOption tooltips, and full Bus/Taxi destinations across `DX11` (`SM5` primary) & `DX12` (`SM6`) Shipping screenshots.
   - Execute 2-account live QA (`jv111` + `jv222` on `140.99.98.179`), package `Release\UEZEST_v4.7.0_Win64_Shipping.zip`, regenerate `Release\patch_manifest.json` & `Release\release_manifest.json`, update `HANDOFF.md`, prune stale verify/temp files on `C:`, and push to `origin/main`.

---

### Phase F (`v4.8.0`) — Full `SkinObject.rcc`, Remaining `.bin`/`.x` Clips & Skins, `280` Unrigged Crows/NPCs & `Level.rcc` Ambient Sounds
1. **Full `SkinObject.rcc` (`17,093` Files) Batch Conversion:**
   - Expand beyond `v4.6.0`'s `4,587` `ItemCpsMap.tsv` rows to convert all remaining `data\skinobject\SkinObject.rcc` assets (`37,565,167 B`): **`12,744` `.cps`**, **`1,657` `.abl`** (bone attachment matrices), **`885` `.chf`**, **`752` `.abf` / `749` `.aps`** (animated attbones), and **`205` `.vps` / `101` `.vcf`** (distinct 3D vehicles).
   - Maintain UE5 Shipping SkeletalMesh material duplication (`M_RanChar_Skel` / `M_RanChar_Skel_Masked`) and `Scene_Root` upright calibration via `Tools/bake_phase_f_assets.py` (or dedicated commandlet), `ItemCpsMap.tsv`, `RanCharacterAppearance.*`, `RanPlayerCharacter.*`, and `RanRemotePlayerManager.*`.
2. **Remaining `7,253` `.bin` Clips & Loose `.x` Assets (`data/skeleton`, `data/skin`, `data/animation`):**
   - Batch-import all remaining `.bin` animation clips (`7,253` `.bin`: **`959` `a_m_*`**, **`943` `a_w_*`**, **`~180` vehicle** [`167–180`], **`~472` pet** [`472–494`], and **`~4,700` mob/npc** [`~4,690–4,700`]) so every player class skill, emote, vehicle, pet, and mob/NPC plays its native motion.
   - Audit and convert remaining loose `.x` files: **`34` `.x`** in `data\skeleton\`, **`116` `.x`** in `data\skin\`, and **`18` `.x`** in `data\animation\`.
3. **Remaining `280` Unrigged Crow/NPC Rows (`CrowChfMap.tsv`):**
   - Extend `Tools/rig_remaining_crows_npcs.py` and `RanNpcAnimHelper.*` to rig the remaining **`280` unrigged rows** (`1,048/1,328` currently rigged), reaching complete rigged/prop-aware coverage while keeping explicit static exclusions (e.g., `SM_Crow_trans`).
4. **`DxSoundMan` Ambient Point Sounds from `Level.rcc` (`305` `.lev`):**
   - Extract `DxSoundMan` spatial ambient sound emitters from `data\glogic\level\Level.rcc` (`305` `.lev`, `53,022,304 B`) into `Content/RanData/MapSoundsRegistry.tsv` and manage distance-culled ambient `UAudioComponent`s in `RanVfxAudioManager.*`.
5. **Phase F Gate & Release (`v4.8.0`):**
   - Run full `74/74` Dual-RHI (`DX11` & `DX12`) sweep verifying zero missing skins/clips/rigs, ambient sound streaming, and VRAM/cook size ceilings; run 2-account live QA (`jv111` + `jv222`).
   - Package `Release\UEZEST_v4.8.0_Win64_Shipping.zip`, regenerate `Release\patch_manifest.json` & `Release\release_manifest.json`, update `HANDOFF.md`, prune stale verify/temp artifacts on `C:`, and push to `origin/main`.

---

### Phase G (`v4.9.0`) — Core `GLogic.rcc` Tables & Live-Server-Verified (`140.99.98.179`) Juver2010 Subsystems (Stage 1 Complete)
1. **Core Remaining `GLogic.rcc` (`329` Files) Tables:**
   - Extract and wire: **`16` `.classconst`** (`class0..F`, `bTextClassConst = 0`), **`101` `.charset`** (`class00..2F`, `pet_01..28`, `Summon_01..04`, `Vehicle_01..10/v2_01`), `default.charclass`, `ran_help.hlp` (`174` lines → `[H]` Help Window), `tip.txt` (`8` lines → loading/HUD tips), `emoticon.ini` (`73` entries → chat emoticons), `colortable.ini` (`76` lines → chat/name color table), `Rank.ini` (`10` ranks), and `pkcombo.ini` (**`20` msgs / `20` wavs** `pk_combo_00_first_blood.wav` .. `pk_combo_19_combo_whore.wav` — all `20` present in `sounds\sfx\`, `bComboWhoreNotice = 1`, `PK_COMBO_ENABLE = 1`).
2. **Live-Server-Enabled (`140.99.98.179`) Juver2010 Subsystems (`IN-SCOPE`):**
   - Verified directly against live `140.99.98.179:7001/7502/7103`, decrypted `param.ini` (`RPARAM`), `D:\Juver2010\Source`, `crow.mnsf`, `NpcTalkRegistry.tsv`, and `CrowSpawnRegistry.tsv`:

| Subsystem / File(s) in `GLogic.rcc` | Audited Records / Size | Live-Server & Source Evidence (`140.99.98.179`) | `v4.9.0` Implementation Target |
|---|---|---|---|
| **Item Mix / Product** (`ItemMix.ims` + `ItemMix.ini`) | `ItemMix.ims` (`4,231 B`, `ver=0x201`, **`39` recipes**); `ItemMix.ini` (`83` active lines) | `bProduct=1`, `bProductIcon=1`; `GLItemMixMan::LoadFile("ItemMix.ims")`; `EM_BASIC[18]` (`EM_ITEM_MIX`) | Recipe browser, slot crafting UI & protocol (`RanNetBridgeSubsystem`, `RanParityWindows`) |
| **Pandora's Box** (`pandorabox.ini`) | `24` active lines (`GOLD_VALUE=50000`, `EP_VALUE=10`, **`18` `BOX_ITEMS`**) | `bFeaturePandora=1`; `CPandoraBoxWindow` | Pandora UI modal, spin/open protocol & rewards |
| **Skill Transform Skin Set** (`transformskinset.ini`) | `21` active lines (**`20` skins**, `SKIN = 0..19`) | `GLTransformSkinSet::load_file("TransformSkinSet.ini")` loaded unconditionally | Transform mesh/appearance swap during transform buffs |
| **Contribution & Currency Shops** (`3` `.cpshop` + `2` `.cshop`) | `npc_contri_01.cpshop` (`100` lines), `npc_contri_02_burner.cpshop` (`36` lines), `npc_contri_ep9.cpshop` (`21` lines); `npc_eventlday.cshop` (`5` lines), `sample.cshop` (`4` active / `7` total lines) | Crow `(9,88)` (`free_npc.ntk`, `npc_contri_01.cpshop`, `EM_BASIC[33]`) spawned in `mrm_tradezone_new`; `(9,73)` binds `npc_eventlday.cshop` (`EM_CURRENCY_SHOP=31`) | Icon slot grids + Contribution/Currency cost tooltips & purchase opcodes |
| **Skill Purchase** (`skill_purchase.ini`) | **`634`** `SKILL` cost entries | `GLSkillPurchase::LoadFile("skill_purchase.ini")` loaded unconditionally | Remote/direct skill purchase UI & cost sync |
| **Student Record: Codex** (`Codex.asf`) | `1,470 B`, `ver=0x1`, **`12` entries** | `bStudentRecord=1`, `bFeatureCodex=1`; Crow `(9,72)` `Codex Grinder` (`codex_helper.ntk`) | Student Record Codex tab + registration & stat bonus sync |
| **Student Record: Activity** (`activity.asf`) | `70,542 B`, `ver=0x3`, **`510` entries** | `bStudentRecord=1`, `bActivity=1`; `StudentRecordWindow.cpp` | Student Record Activity tab + progress/title tracking |
| **Student Record: Battle Pass** (`battlepass.bp` + `battlepass.ini`) | `battlepass.bp` (`1,064 B`, `ver=0x1`, **`8` missions**); `battlepass.ini` (**`10` `LEVEL_REWARD` rows**) | `bStudentRecord=1`, `bFeatureBattlePass=1`; `StudentRecordWindow.cpp` | Student Record Battle Pass missions, tier progress & reward claim |
| **Student Record: Daily Login** (`dailylogin.ini`) | **`28`** `DAY_REWARD` entries | `bStudentRecord=1`, `bFeatureDailyLogin=1`, `fDailyLoginTimeMax=900.0f` | Student Record Daily Login 28-day reward calendar & claim |
| **Party Finder** (`PartyFinder.ini`) | **`40`** `MAP` entries (`0..39`) | `bUsePartyFinder=1`, `fPartyFinderSearchDelay=10.0f`, `fPartyFinderJoinDelay=5.0f` | Party Finder search/join window & cooldown timers |
| **Shop Item Search** (`SearchItemList.txt`) | **`6,410`** item names | `CShopItemSearchWindow`; Crow `(47,11)` (`npc_0_checkit.ntk` `"ครูแนะแนว"`, `EM_BASIC[16]`) spawned in `mrm_tradezone_new` & `2013_msmap` | Searchable item index + Private Market finder & navigation |
| **Other Enabled `param.ini` Systems** (`Gacha`, `BossViewer`, `PlatBuff`, `GameItemShop`, `PersonalLock`, `PartyBattleGrounds`, `PVPWoeWar`, `AutoPotion`/`AutoPilot`, `Nurse` Self-Buff, `itemchar/club/user.ini`, `map_drop_filter.ini`) | `param.ini` flags `= 1`; Crow `(51,32)` `Nurse Trainee` (`EM_BASIC[35..36]`, **`27` spawns across `7` maps** in `CrowSpawnRegistry.tsv`) | `bFeatureGacha=1`, `bFeatureBossViewer=1`, `bFeaturePlatBuff=1`, `bGameItemShop=1`, `bUsePersonalLock=1`, `bEventPartyBattleGrounds=1`, `bPVPWoeWar=1`, `bWoeGVG=1`, `bUseAutoPotion=1`, `bUseAutoPilot=1` | Protocol & UI wiring for all server-backed live features |
| **Chaos Machine (Conditional)** (`ChaosMachine.ini`) | `1` `DATA=` entry (`[1,1][750000000][100]...`) | Loaded in `GLogicData.cpp` & `npc_chaos_machine.ntk` (`EM_BASIC[32]`) exists, **but `0` Crows bind it and `0` spawns exist in `CrowSpawnRegistry.tsv`** | **Low-priority / Conditional:** wire only if live GM spawns NPC |

3. **Explicitly Excluded / Server-Disabled Features (Out of `v4.9.0` Scope):**

| Subsystem / File(s) | Audited Evidence | Reason for Exclusion |
|---|---|---|
| **Post / Mail System** (`Post.ini`) | `param.ini`: **`bUsePost = 0`** (`NSRParamLoad.cpp:439`) | Explicitly disabled on `140.99.98.179` |
| **Reborn System** (`Reborn.ini`) | `param.ini`: **`bRBSystem = 0`** (`GLogicData.cpp:968`) | Explicitly disabled on `140.99.98.179` |
| **Legacy Attendance Book** (`attendance.ini`) | `attendance.ini`: **`bUse = 0`** (`4` rewards; `GLogicDataLoad.cpp:1613`) | Disabled & replaced by `bFeatureDailyLogin = 1` (`dailylogin.ini`) |
| **Disabled PvP / Social / VIP / HUD Flags** | `param.ini`: `bEventCaptureTheFlag = 0`, `bEventSchoolWars = 0`, `bEventClubDeathMatch = 0`, `bVIPSystem = 0`, `bUseClubAlliance = 0`, `bUseRecoveryEXP = 0`, `bFeatureDisplayCP = 0` | Explicitly disabled on `140.99.98.179` (`TYRANNY` `bEventTyranny = 1` already implemented in `v3.8.0`; `bFeatureDisplayCP=0` only hides HUD CP text while NPC `cpshop`/`cshop` remain active) |
| **Legacy Social Share (`sns.ini`)** | `0` references in `D:\Juver2010\Source` (deprecated 2011 Facebook/Twitter API keys) | Obsolete / unused |
| **Server Drop Gen (`GLogicServer.rcc`)** | `572` `.genitem` files | **Server-only** (`FieldServer`), never used by game client |

4. **Phase G Gate & Release (`v4.9.0` → Stage 1 Complete):**
   - Verify all core `GLogic.rcc` tables and live-server-enabled Juver2010 features in Dual-RHI (`DX11` & `DX12`) Shipping builds + 2-account live QA (`jv111` + `jv222`, testing ItemMix, Pandora, Shops, Codex/Activity/BattlePass/DailyLogin, PartyFinder, and `"ครูแนะแนว"` Shop Item Search).
   - Package `Release\UEZEST_v4.9.0_Win64_Shipping.zip`, regenerate `Release\patch_manifest.json` & `Release\release_manifest.json`, update `HANDOFF.md`, prune stale disk artifacts on `C:`, and push to `origin/main` → **Stage 1 (`v4.3.0 – v4.9.0`: 100% Real RAN Online PC Client + Full `.rcc` & Deep Parity) COMPLETE!**

---

## Stage 2 (`v5.0.0`, After Stage 1 Completion) — `UEZEST Mobile` (Android / iOS Cross-Play)

### M1: Toolchain Setup & Cross-Platform `RanNetBridge` Hardening
- **Mobile Toolchain Provisioning:** Resolve `Saved\Logs\AutoSDKInfo.txt` currently reporting `Android` and `iOS` as `INVALID` on the Windows build host:
  - **Android:** Install Android Studio, Android SDK, JDK `17`/`21`, and UE 5.8.4-supported Android NDK (**`r27c` – `r29`**).
  - **iOS:** Configure macOS remote build host with Xcode **`26.1.1`** AutoSDK + Apple provisioning/signing.
- **`RanNetBridge` Portability & Input Decoupling:**
  - Verify zero Win32 runtime APIs remain (`RanNetBridge.Build.cs` already isolates editor modules inside `if (Target.bBuildEditor)`), and clean up the **`34` residual `DWORD` comment/legacy lines** in `RanNetBridgeSubsystem.cpp` (standardizing on `uint32` so Clang Android/iOS compiles cleanly).
  - Decouple PC mouse/keyboard/Slate window logic in `RanGameMode.*` and `RanParityWindows.*` cleanly from `URanNetBridgeSubsystem` so Mobile Touch UI binds directly to the same protocol/state layer.

### M2: Mobile Renderer (`Vulkan` / `GLES3.2`), `ASTC` & Memory Budgets
- **Mobile RHI & Texture Compression:** Configure Android/iOS `Vulkan` primary + `GLES3.2` fallback, with **`ASTC`** texture compression across UI, character skins, props, and world textures.
- **DX11-Derived Non-Lumen Mobile Scalability:** Derive Mobile `Low`–`Epic` quality tiers directly from Stage 1's DX11 non-Lumen/non-VSM pipeline (`r.DynamicGlobalIlluminationMethod=0`, `r.ReflectionMethod=2`, `r.Shadow.Virtual.Enable=0`) — preserving vibrant lighting and PBR materials without lighting rework.
- **4–8 GB Device Memory & VRAM Budgets:** Enforce per-tier SkeletalMesh `OverrideMinLOD`, HISM prop/foliage cull distances, pooled Niagara skill `.egp` emitters, and streamed `.ogg`/`.wav` audio caps to stay safely within 4–8 GB mobile memory budgets.

### M3: Touch Controls & Mobile HUD/UI
- **Authentic Touch Input Mapping:**
  - Left-thumb **Virtual Joystick** driving movement (`EM_ACT_CONTINUEMOVE` / destination sync) alongside tap-to-move/tap-to-target parity.
  - **Target / Auto-Target** (`Tab` equivalent) and **Auto-Loot** (`Space` equivalent) dedicated thumb buttons.
  - **Touch Skill Wheel (`1–9, 0` × `F1–F4` pages)** and **Quick Potion Bar (`Q W E A S D` 6-slot strip)** with cooldown overlays and tap-to-cast / hold-for-tooltip behavior.
  - **Camera Gestures:** Pinch-to-zoom and drag-to-orbit camera controls with strict UI hit-test blocking (zero world click-through).
- **Touch-Friendly Slot Grids & Modals:** Adapt `[I]` Inventory, `[C]` 20-slot Equipment, `[L]` Locker, Trade, Private Market, NPC Shops, and Student Record windows with larger tap targets, drag-or-tap `Hold Item` transfer, and responsive Safe-Zone scaling bound directly to `URanNetBridgeSubsystem`.

### M4: In-App Asset Patcher & Live Cross-Play QA (`v5.0.0`)
- **Lightweight APK/AAB + On-Demand Pak Patcher:**
  - Ship a lightweight base APK/AAB (**`<= 200 MB`**) containing core engine/code/UI/boot assets.
  - Implement an **In-App Asset Patcher** reusing Stage 1's `Release/patch_manifest.json` SHA-256 delta-patch architecture (incremental `.pak`/`.ucas`/`.utoc` chunk downloads, `.tmp` atomic writes, HTTP `206` Range resume, path-traversal protection, and pre-mount SHA-256 verification).
- **Live 2-Account PC + Mobile Cross-Play QA:**
  - Connect a packaged Mobile client (`jv222`) alongside a Windows DX11 PC client (`jv111`) on live `140.99.98.179:7001/7502/7103`, verifying shared movement, combat, skill `.egp` VFX, trade, party, private market, and chat parity.

---

## Standing Technical, Packaging, QA & Disk-Hygiene Guardrails

1. **Primary RHI & Cross-Platform `RanNetBridge`:**
   - PC targets **DirectX 11 (`PCD3D_SM5`)** primary + **DirectX 12 (`PCD3D_SM6`)** optional in `UEZEST-Launcher.ps1`.
   - `RanNetBridge` must never use Win32-only runtime APIs (`<windows.h>`, `WinHttp`, `WinSock`, `bcrypt`, `ShellExecute`, `CreateProcess`, `HWND`, `FWindowsPlatform`), keeping Stage 2 Android/iOS builds clean.
2. **UE 5.8.4 Packaging & Material Rules (`SKILL.md`):**
   - Stop any running `UEZEST*` or `UnrealEditor*` processes before overwriting cooked assets or running UAT.
   - **NEVER pass `-SkipCookingEditorContent`** (omitting it prevents `/Landmass/Landscape/BlueprintBrushes` cook errors).
   - **Always delete `Build\Windows\FileOpenOrder\*`** prior to UAT `-stage -pak -archive` (prevents `OrderFile..ctor` `ArgumentOutOfRangeException`).
   - Exclude `.pdb` and `Saved/` from distribution zips; always regenerate `Release\patch_manifest.json` via `Tools\generate_patch_manifest.py` and update `Release\release_manifest.json`.
   - **NEVER construct a brand-new `UMaterial` from scratch in Editor Python for SkeletalMeshes** — always duplicate `/Game/RanChars/M_RanChar_Skel` or `M_RanChar_Skel_Masked`.
3. **Live 2-Account Server QA (`140.99.98.179:7001/7502/7103`):**
   - Use test accounts `jv111`/`123456` and `jv222`/`123456` (`PatchVer=83`, `GameVer=1051`).
   - Wait at least **~65 seconds** between automated logins on the same account to avoid `AgentServer Code=23`.
   - **NEVER delete primary test characters (`CharIdx=0/1`)** without explicit user confirmation.
   - Verify visual/UI/map/online changes against actual Shipping screenshots and runtime logs before reporting completion.
4. **Inter-Phase Disk Hygiene (`C:` Drive Monitoring):**
   - `C:` currently has **`~36.6–37.85 GB` free** (`UEZEST\` footprint: `Content/ 4.46 GB`, `Intermediate/ 4.45 GB`, `Packaged_Shipping/ 2.53 GB`, `Release/ 2.11 GB`, `Binaries/ 1.12 GB`, `Saved/ 1.09 GB`, `Plugins/ 0.55 GB`).
   - Between phases, **retain ONLY the single latest verified release zip in `Release\`**, delete stale verify screenshots/logs (`Saved\Logs\`, `Saved\StagedBuilds\`, temp staging folders), and prune redundant `Packaged_Shipping\` directories after zip verification if `C:` drops below `25 GB`.
5. **Strictly Read-Only Reference Directories:**
   - **NEVER modify, rename, or delete** any file inside `D:\Juver2010\Client_Slim_20261205` or `D:\Juver2010\Source`.
