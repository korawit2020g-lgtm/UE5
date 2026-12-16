---
description: Mandatory behavioral rules, PC Client parity invariants, and live-server safety constraints for UEZEST (UE 5.8.4 RAN Online client).
---

# UEZEST Project Rules

## 1. Language & Read-Only Safety
- Always respond to the user in **Thai**.
- **NEVER modify** `D:\Juver2010\Client_Slim_20261205` or `D:\Juver2010\Source` (strictly read-only reference).
- Never commit private encryption keys (`_Private*`) or large gitignored release archives (`Release/*.zip`) to Git.

## 2. Authentic RAN Online PC Client Parity (Non-Negotiable)
- **Controls & Hotkeys (100% PC Client — Reference `D:\Juver2010\Source\Lib_Engine\Core\NSRProfile.cpp`, `InnerInterface.cpp`, `GLCharacter.cpp`):**
  - **Mouse:** Block world click-through whenever the cursor is over Slate UI; LMB click/hold move (`EM_ACT_CONTINUEMOVE`), target/attack/pickup; RMB click on mob/ground = Active Skill, RMB click (or `Shift+Click`) on player = P2P Context Menu (`Trade/Party/Whisper/Duel/Inspect`), MMB drag / RMB drag = Camera Orbit; Wheel = Zoom.
  - **Quick Potion Bar (`Q W E A S D` = slots 1–6):** Strictly quick-slot items (never bind `WASD` to character movement).
  - **Skill Bar:** All 10 slots **`1–9` and `0`**, `F1–F4` switch skill pages (`Y` / `` ` `` tray toggle).
  - **System Windows & Combat Modifiers:** `I` Inventory, `C` Character, `K` Skill, `P` Party, `T` Quest, `G` Club, `F` Friend, `M` Map, `B` Item Bank, `R` Walk/Run, `H` Help, `L` Pet, `J` Chat Macro, `U` Item Shop, `X` Combat Stance, `Z` hold = Force PK, `V` Vehicle, `O`/`Esc` Settings/Game Menu, `Space` Loot, `Tab` Nearest Mob, `Alt` hold = Loot-Only, `Ctrl` hold = Continuous Attack, `Enter` = focus/send Chat. Never ship dev hotkeys like `F8` map-cycle in normal gameplay.
- **UI & Production Hygiene (XML-Faithful, Zero Debug Spam):**
  - All UI windows must follow original PC Client XML layouts; **every item container** (Inventory `[I]`, Locker `[L]`, Trade, Private Market, Item Bank `[B]`, NPC Shops, Character `[C]`) must use visual icon slot grids with `Hold Item` drag/drop — NEVER text-only lists.
  - **ZERO debug/dev strings on live gameplay screen or chat** (no `[Style3Audit]`, `GaeaID=...`, raw opcode numbers, `PC:0 Mob:0`, offline welcome banners, or dev toolbars unless explicitly enabled by CLI test flags).
  - Overhead character/entity nameplates display plain names without `[ ]` brackets (except explicit shop banners).
- **DirectX 11 (`SM5`) Primary + Mobile-Ready Architecture (`UEZEST_PC_DX11_MASTER_PLAN.md`):**
  - Target **DirectX 11 (`PCD3D_SM5`)** as the primary PC RHI (bright, crisp CSM + SSR/Reflection Captures + PBR without relying on Hardware Lumen), with **DirectX 12 (`SM6` Lumen)** selectable in Launcher.
  - Keep gameplay/protocol core (`RanNetBridgeSubsystem`) strictly cross-platform and decoupled from PC input/UI to enable Stage 2 (`v5.0.0`) Android/iOS Mobile Cross-Play without rework.
- **Character Proportions, Gender & Posture:**
  - Match exact 1:1 Client proportions (`0.54x` male / `0.52x` female), upright posture (no tilt/lean), and feet flush with ground (`BaseZ = -52.0f` matching capsule half-height `52.0f`).
  - Use the exact Juver2010 `CharClassToGender` female bitmask `(0x0004 | 0x0008 | 0x0020 | 0x0040 | 0x0080 | 0x0800 | 0x2000 | 0x8000)`.
  - Hide weapon meshes whenever unarmed.
- **World Lighting & Environment:**
  - Place night streetlamps cleanly at architectural fixtures or outer road perimeters only; never scatter poles across plazas, courtyards, stairs, NPCs, or indoor maps.
- **Visual Direction (Next-Gen PBR):**
  - Keep authentic RAN Online atmosphere and base textures recognizable while adding optional UE5 PBR upgrades (3D Foliage, Wet Road Normal/Roughness PBR, Glowing Ground Magic Circle + Niagara 3D particles) with toggles/scalability in `[O]` Settings.

## 3. Live Server (`140.99.98.179`) Testing Safety
- Wait at least **~65 seconds** between automated logins on the same account (`jv111` / `jv222`) to avoid `AgentServer Code=23`.
- Character slots on test accounts may be full (`wChaRemain == 0`: deleting a character is required before creating a new one). **NEVER delete primary test characters (`CharIdx=0/1`)** without explicit user confirmation.
- Remember Juver2010 `ServerField` caches character state in RAM and overwrites SQL on save/logout; DB edits require characters to be offline + `ServerField` restart (or GM commands).

## 4. Verification Standard
- Verify visual/UI/character/map changes using actual Shipping build screenshots and logs before reporting completion.
- Update `HANDOFF.md` when completing a milestone or adding future backlog items.
