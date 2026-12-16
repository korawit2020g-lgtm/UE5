# UEZEST — Master Roadmap: 100% Real RAN Online PC Client on UE5 DX11 (`v4.3.0` – `v4.6.0`) → Mobile Cross-Play (`v5.0.0`)

## North-Star Vision
1. **Stage 1 (`v4.3.0` – `v4.6.0`) — 100% Authentic RAN Online PC Client on UE 5.8.4 (DX11 SM5 Primary + DX12 SM6 Optional):**
   - Deliver a true drop-in **RAN Online PC Client** (not a visual demo) that plays 1:1 like the original Juver2010 PC client — clean production UI with zero debug spam, authentic mouse & keyboard controls (`NSRProfile.cpp` / `InnerInterface.cpp` / `GLCharacter.cpp`), true visual icon slot grids + drag/drop `Hold Item` on every item window, working box opening (`REQ_BOXOPEN` / `REQ_RBOXOPEN`) & special item opcodes, authentic LevelEdit `.egp` (`DXLANDEFF`) map effects, fixed skeletons & animations, expanded `/data/skin`, `/data/piece`, `/textures`, and `/sounds` coverage — running smoothly & beautifully on **DirectX 11 (`PCD3D_SM5`)** by default (with DX12 Lumen Ultra selectable in Launcher).
2. **Stage 2 (`v5.0.0`) — `UEZEST Mobile` (Android / iOS Cross-Play):**
   - Reuse the 100%-complete `RanNetBridge` core, Juver2010 protocol bridge, and DX11-aligned non-Lumen PBR pipeline to ship a Mobile Touch UI + In-App Asset Patcher connecting to the same Juver2010 server.

### Mobile-Readiness Architectural Guardrails (Apply Throughout Stage 1)
- Keep all Juver2010 protocol & game logic cleanly inside `URanNetBridgeSubsystem` / core helpers — strictly separated from PC-only Mouse/Keyboard/Slate UI input layers so Stage 2 can mount Touch controls & Mobile UI cleanly without duplicating gameplay logic.
- Avoid Windows-only Win32 APIs in gameplay runtime (`RanNetBridge` must remain cross-platform UE APIs like `FSocket`, `FPaths`, `IPlatformFile`).
- Ensure the **DX11 (`SM5`)** visual path looks crisp, bright, and reflective **without requiring Hardware Lumen or Virtual Shadow Maps** (Cascade Shadow Maps + SkyLight + SSR / Reflection Captures + PBR Normal/Roughness + Niagara), directly paving the way for UE5 Mobile rendering.

---

## Stage 1 Detailed Execution Plan (`v4.3.0` – `v4.6.0`)

### Phase A (`v4.3.0`) — DX11 (`SM5`) Native Lookdev + 100% Authentic PC Mouse/Keyboard + Clean Production UI
1. **UE 5.8.4 DirectX 11 (`PCD3D_SM5`) Primary RHI + Launcher DX11/DX12 Selector:**
   - Configure `Config/DefaultEngine.ini` (`[/Script/WindowsTargetPlatform.WindowsTargetSettings]`: `DefaultGraphicsRHI=DefaultGraphicsRHI_DX11`, `D3D11TargetedShaderFormats=PCD3D_SM5`, `D3D12TargetedShaderFormats=PCD3D_SM6`).
   - Tune DX11 (`SM5`) runtime lighting, shadows (CSM), SkyLight, SSR / `ASphereReflectionCapture` / `ABoxReflectionCapture`, wet-road specular/roughness, water (`M_RanWater_Lumen` DX11-safe fallback), and ACES exposure so **DX11 looks vibrant and sharp (never dark/flat/broken)** while delivering high FPS across `Low–Epic`.
   - Expose **Graphics API selector** (`DirectX 11 (แนะนำ / เสถียร)` default vs `DirectX 12 (Lumen Ultra)`) in `UEZEST-Launcher.ps1` (`-dx11` / `-dx12`), persisted in `GameUserSettings.ini`.
   - Collect and bundle a verified **DX11 `PCD3D_SM5` PSO Cache** into `UEZEST-Windows.pak` (alongside clean DX12 fallback).
2. **Clean Production HUD & Chat (Zero Debug / Dev Clutter):**
   - Remove all debug/dev output from normal gameplay UI & chat: `[Style3Audit] ...`, `GaeaID=...`, raw opcode numbers `(3503)`, `(3580)`, `4421`, `ID:.. Key:..`, `PC:0 Mob:0`, top-center offline welcome ribbon (`"ยินดีต้อนรับสู่ UEZEST / เข้าสู่โหมดออฟไลน์สำเร็จ! กด [O] เพื่อเลือกวาร์ปครบ 47 แมพ..."`), top dev bar (`Tyranny [IDLE] ... | War / Ranks | Pet [J] | บอท [H]`), bottom 5 custom dev buttons, and dev `F8` map-cycle hotkey.
   - Keep diagnostic logging strictly behind CLI test flags (`-RanTestStyle3Audit`, `-RanAutoTest`, etc.) and `UE_LOG` — never polluting live player chat or screen.
   - Move dev/test tools (if kept) behind `-RanDevTools` CLI flag only; make `[O]` / `[Esc]` Game Settings clean for real players (Graphics, Resolution, BGM/SFX Volume Sliders, KeySetting, Lighting Mood / Weather / UI Theme).
3. **100% Authentic RAN Online PC Mouse & Keyboard Controls (Reference: `D:\Juver2010\Source\Lib_Engine\Core\NSRProfile.cpp`, `Lib_ClientUI\Interface\InnerInterface.cpp`, `Lib_Client\G-Logic\GLCharacter.cpp`):**
   - **Mouse (`GLCharacter.cpp` parity):**
     - Strictly block world Left-Click / Right-Click when cursor is over any interactive Slate UI widget (zero click-through to ground!).
     - Support **LMB hold** continuous movement (`EM_ACT_CONTINUEMOVE`).
     - Support **RMB click on mob/ground = cast currently selected Active Skill** (`1–0` selects Active Skill / casts as in RAN PC); **RMB drag (past small pixel deadzone) OR MMB drag = Camera Orbit**; Mouse Wheel = Camera Zoom.
     - Support **RMB click (or Shift+Click `bODER_P2P`) on another player = Player Context Menu** (`Trade`, `Party Invite`, `Whisper`, `Duel/Confront`, `Inspect`, `Add Friend`, `Club Invite`).
   - **Keyboard (`NSRProfile.cpp` & `InnerInterface.cpp` parity):**
     - Full 10 skill slots **`1–9` and `0`** x 4 pages (`F1–F4`, plus `Y` / `` ` `` tray toggle).
     - Exact default menu shortcuts from `NSRProfile.cpp`: `Q W E A S D` = Quick Potion/Action Slots 1–6 (never WASD walk), `Space` = Loot, `Tab` = Nearest Mob, `I` = Inventory, `C` = Character, `K` = Skill, `P` = Party, `T` = Quest, `G` = Club, `F` = Friend, `M` = Map, `B` = Item Bank, `R` = Walk/Run, `H` = Help, `L` = Pet, `J` = Chat Macro, `U` = Item Shop, `X` = Attack/Peace Stance toggle, `Z` (hold `DXKEY_DOWNED`) = Force PK flag on attacks, `V` = Vehicle, `O` = Summon/Settings, `Esc` = Close top window / Game Menu.
     - Modifier keys: `Alt` hold = Loot-Only (`bONLY_ITEM`), `Ctrl` hold = Continuous Attack (`bcontinue`), `Shift` hold + Click Player = P2P interaction (`bODER_P2P`), `Alt + 1..9`, and `Enter` = focus/submit Chat cleanly.
     - Add working **KeySetting** remapping tab and **BGM / SFX Volume Sliders** in `[O]` Settings (persisted to `GameUserSettings.ini`).
4. **Phase A Gate & Release (`v4.3.0`):** Verify packaged Win64 Shipping under **both `-dx11` (primary) and `-dx12`**, inspect real screenshots (clean HUD, DX11 lighting/water/wet road/FPS), run live 2-account QA, update `Release\UEZEST_v4.3.0_Win64_Shipping.zip`, manifests, `HANDOFF.md`, and push to `origin/main`.

---

### Phase B (`v4.4.0`) — True Icon Slot Grids on Every Item Window + Item Box Opening & Missing Opcodes
1. **Replace All Text-Only Item Lists with Authentic Icon Slot Grids + `Hold Item` Drag/Drop:**
   - **Locker / Storage (`6x8` grid x 3 channels):** Real icon cells from `ItemIcons.tsv`, stack counts, tooltips, drag/drop or click-hold deposit/withdraw with `[I]` Inventory (replacing text list `LockerItemListBox`).
   - **2-Sided Trade (`6x2` My Offer + `6x2` Partner Offer):** Real icon slot grids, drag/drop from `[I]` Inventory (no 6-item cap!), gold input, Lock/Agree buttons (replacing text lists `TradeMyOfferListBox` / `TradePartnerOfferListBox` / `TradeBagQuickListBox`).
   - **Private Market (`6x4` My Stall & Remote Stall Browse):** Real icon slot grid with price prompt modal on drop/click, tooltip showing item stats & price, click-to-buy/remove (replacing text lists `PMarketMyStallListBox` / `PMarketBrowseListBox` / `PMarketBagQuickListBox`).
   - **Item Bank (`[B]`, `5x10` icon grid):** Authentic icon slot grid with tooltips and click-to-claim (replacing text rows showing `ID:/Key:`).
   - **Character `[C]` Full Equipment Slots:** Expand from 12 slots to full Juver2010 `EMSLOT` set (Head, Upper, Lower, Gloves, Shoes, Weapon, Sub-Weapon, Necklace, Bracelet, Ring1/2, Belt, Earring, Wing/Decoration, Vehicle, Costume/Disguise slots) with real icons, tooltips, and RMB/click equip-unequip.
   - **Unified `Hold Item` Cursor (`SLOT_HOLD = 20`):** Pick up item onto cursor icon, swap/stack/split inside `[I]`, drag to `[C]`/`Locker`/`Trade`/`PMarket`/`Quickbar`, drop onto ground (`REQ_HOLD_TO_FIELD`), and RMB grind stone in `[I]` onto gear directly.
2. **Missing Juver2010 Item Usage & Social Opcodes (Verified Against `D:\Juver2010\Source`):**
   - **`ITEM_BOX` (`NET_MSG_GCTRL_REQ_BOXOPEN`) & `ITEM_RANDOMBOX` (`NET_MSG_GCTRL_REQ_RBOXOPEN`):** Right-click box in `[I]` opens it on live server, handles feedback (`BOXOPEN_FB` / `RBOXOPEN_FB`), updates inventory slots cleanly!
   - **Special Usable Items:** `ITEM_DISGUISE` (costume overlay apply/remove), `ITEM_CLEANSER`, `ITEM_PET_CARD` / `ITEM_PET_FOOD`, `ITEM_VEHICLE` battery/oil, `ITEM_RESET_SKST`, `ITEM_TELEPORT_CARD` destination modal, `ITEM_SKILL` book learn (`SendLearnSkill`), and `REQ_HOLD_TO_FIELD` (drop item to ground).
   - **Social Window Parity:** Complete `[F]` Friend (Add/Del/Block/Whisper), `[P]` Party (Kick/Secede/Loot options), `[G]` Club (Member ranks/Notice/Kick/Alliance), and clickable Whisper from chat/player menu.
3. **Phase B Gate & Release (`v4.4.0`):** Live 2-account QA verifying box open, icon slot grids across Locker/Trade/PMarket/ItemBank/`[C]`, drag/drop `Hold Item`, DX11/DX12 screenshots, Shipping zip, manifests, `HANDOFF.md`, and push to `origin/main`.

---

### Phase C (`v4.5.0`) — LevelEdit `.egp` Effects (`DXLANDEFF`) + Skeleton/Animation Parity + Full SFX & Rank Icons
1. **LevelEdit `.egp` / `DXLANDEFF` World Effect Pipeline (`D:\Juver2010\Source` reference):**
   - Extend `Tools/sync_client_data.py` (or dedicated extractor) to parse `DXLANDEFF` / `SingleEff` placements from `Level.rcc` (`*.lev`) into `Content/RanData/MapEffectsRegistry.tsv` (map stem, `.egp` filename, exact world transform matrix/position/scale).
   - Unpack and parse `.egp` definitions from `data/effect/Effect.rcc` (and `.effskin` from `EffectChar.rcc`) into a structured registry (`EffectEgpRegistry.tsv`) capturing effect layers (billboard/sprite/particle/mesh, texture stem, additive/alpha blend, color tint, size, lifetime/loop) and import required missing textures from `textures/effect/`.
   - Implement `FRanLevelEffectManager` in `RanNetBridge` to spawn and clean up authentic UE5 Niagara / Emissive Billboard world effects at exact LevelEdit coordinates on map load (respecting `-Y` map transform polarity, Indoor/Outdoor visibility, and `[O]` Low–Epic culling).
2. **Skeleton, Bone & Animation Fixes + Remaining Mobs/NPCs:**
   - Audit and fix remaining bone/retargeting anomalies (secondary cloth/cape/skirt/hair bones, weapon/shield/wing/vehicle attach sockets, non-humanoid Crow/NPC orientation/heights).
   - Batch-rig remaining static Crows & NPCs (`477/1,328` unrigged rows in `CrowChfMap.tsv` where `.mxf`/`.bin` exists in `/data/skeleton`, `/data/skin`, `/data/animation`).
   - Expand player skill/emote `.bin` clip coverage so common class skills and animations play authentic motion instead of generic fallback clips.
3. **Expanded `/sounds` SFX Bank & Rank Icons:**
   - Import the core missing combat, skill, mob, box-open, and UI `.wav` SFX from `D:\Juver2010\Client_Slim_20261205\sounds` (expanding from `52/826` to full curated coverage mapped in `AudioRegistry.tsv`).
   - Import `textures/ranks/`, `textures/ranks2/`, and `gui_mmr.dds` and wire rank badges into `[C]` Character / overhead nameplates where applicable.
4. **Phase C Gate & Release (`v4.5.0`):** Verify LevelEdit `.egp` placements visually on Sacred Gate / Campus / Market / Field in DX11 Shipping screenshots, verify rigged mobs/NPCs and SFX logs, package `v4.5.0`, update manifests & `HANDOFF.md`, and push to `origin/main`.

---

### Phase D (`v4.6.0`) — Expanded `/data/skin` + `/data/piece` + `/textures` Coverage & Final PC Production Polish
1. **Batch Convert Popular Costumes, Weapons, Vehicles & Missing Map Props:**
   - Expand `/data/skin/` + `SkinObject.rcc` + `/textures/{char,Costum,sohot,item,bike}` batch conversion beyond the initial 144 armors / 7 base weapon archetypes to cover high-use `.cps` costumes, weapons, headgear, wings, and vehicle skins (`ItemCpsMap.tsv` coverage jump while maintaining fast Shipping cook & clean zip size).
   - Audit key Campus / Market / Field maps side-by-side against the original client and import any visibly missing external `.pie`/`.pie15`/`.pis`/`.x` props from `/data/piece/` & `/data/object/`.
2. **Final Production Polish & Dual-RHI (`DX11` + `DX12`) Full QA (`v4.6.0`):**
   - Full regression sweep: `74/74` maps, DX11 (`SM5`) & DX12 (`SM6`) FPS/visual comparison (`Low–Epic`), Bundled PSO Cache refresh, Launcher delta-patch check, and full 2-account live QA (`jv111` + `jv222`) covering every PC system (login, 3D CharSelect, mouse/keyboard parity, icon slot grids, box opening, combat, LevelEdit `.egp`, trade, locker, private market, party, club, warps).
   - Package `Release\UEZEST_v4.6.0_Win64_Shipping.zip`, update manifests & `HANDOFF.md`, and push to `origin/main` → **Stage 1 (100% Real RAN Online PC Client on UE5 DX11) COMPLETE!**

---

## Stage 2 (`v5.0.0`, After Stage 1 Approval) — `UEZEST Mobile` (Android / iOS Cross-Play)
1. Configure UE 5.8 Android SDK/NDK/JDK + Mobile Renderer (`Vulkan` / `GLES3.2`, ASTC textures, Mobile Quality Tier derived from Stage 1's DX11 non-Lumen lookdev).
2. Implement Touch Controls & Mobile UI (Virtual Joystick, Action/Skill Wheel, Auto-Target, Touch-friendly Slot Grids) bound directly to `URanNetBridgeSubsystem` (same Juver2010 Cross-Play server).
3. Build In-App Asset Patcher (lightweight APK/AAB + on-demand pak download) and test on Android.
