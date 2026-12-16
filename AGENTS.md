---
description: Mandatory behavioral rules, PC Client parity invariants, and live-server safety constraints for UEZEST (UE 5.8.4 RAN Online client).
---

# UEZEST Project Rules

## 1. Language & Read-Only Safety
- Always respond to the user in **Thai**.
- **NEVER modify** `D:\Juver2010\Client_Slim_20261205` or `D:\Juver2010\Source` (strictly read-only reference).
- Never commit private encryption keys (`_Private*`) or large gitignored release archives (`Release/*.zip`) to Git.

## 2. Authentic RAN Online PC Client Parity (Non-Negotiable)
- **Controls & Hotkeys (100% PC Client):**
  - Move / Target / Attack / Loot: Left-click, `Space` (pickup nearest), `Tab` (target nearest), Arrow keys (`↑↓←→`) optional move.
  - Quick Potion Bar (`Q W E A S D` = slots 1–6): Strictly `ITEM_CURE` items only; NEVER bind `WASD` to character movement.
  - Skill Bar: `1–9` use skill, `F1–F4` switch skill pages.
  - System Windows: `I` Inventory, `C` Character, `K` Skill, `P` Party, `G` Club/Guild, `F` Friend, `T` Quest, `M` 2D Map, `V` Vehicle, `B` Item Mall/Bank, `U` Upgrade, `L` Locker, `H` Bot, `N` Day/Night, `O`/`Esc` Settings/Close.
- **UI & NPC Windows (XML-Faithful):**
  - All UI windows must follow original PC Client XML layouts.
  - NPC Dialogue and Shop windows (`CrowSale`, `NPCSHOP`, `Exchange`) must render as proper multi-tab icon grid windows with talk/topic sections — NEVER flat text bars.
  - Overhead character/entity nameplates display plain names without `[ ]` brackets (except explicit shop banners).
- **Character Proportions, Gender & Posture:**
  - Match exact 1:1 Client proportions (`0.54x` male / `0.52x` female), upright posture (no tilt/lean), and feet flush with ground (`BaseZ = -52.0f` matching capsule half-height `52.0f`).
  - Use the exact Juver2010 `CharClassToGender` female bitmask `(0x0004 | 0x0008 | 0x0020 | 0x0040 | 0x0080 | 0x0800 | 0x2000 | 0x8000)`.
  - Hide weapon meshes whenever unarmed.
- **World Lighting & Environment:**
  - Place night streetlamps cleanly at architectural fixtures or outer road perimeters only; never scatter poles across plazas, courtyards, stairs, NPCs, or indoor maps.
- **Visual Direction (`v4.1.0+` Next-Gen PBR):**
  - Keep authentic RAN Online atmosphere and base textures recognizable while adding optional UE5 PBR upgrades (3D Foliage, Wet Road Normal/Roughness PBR, Glowing Ground Magic Circle + Niagara 3D particles) with toggles/scalability in `[O]` Settings.

## 3. Live Server (`140.99.98.179`) Testing Safety
- Wait at least **~65 seconds** between automated logins on the same account (`jv111` / `jv222`) to avoid `AgentServer Code=23`.
- Character slots on test accounts may be full (`wChaRemain == 0`: deleting a character is required before creating a new one). **NEVER delete primary test characters (`CharIdx=0/1`)** without explicit user confirmation.
- Remember Juver2010 `ServerField` caches character state in RAM and overwrites SQL on save/logout; DB edits require characters to be offline + `ServerField` restart (or GM commands).

## 4. Verification Standard
- Verify visual/UI/character/map changes using actual Shipping build screenshots and logs before reporting completion.
- Update `HANDOFF.md` when completing a milestone or adding future backlog items.
