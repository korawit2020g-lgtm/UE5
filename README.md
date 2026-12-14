# UEZEST — RAN Online Unreal Engine 5.8.4 Native Client

Native Unreal Engine 5.8.4 (C++ / Slate / Lumen) Win64 PC client for Juver2010 RAN Online.

## Features (`v2.4.0`)
- **Live Juver2010 Protocol Bridge (`Plugins/RanNetBridge`)**: LoginServer (`7001`, `dmk14` IP Whitelist) → AgentServer (`7502`) → FieldServer (`7103`), real movement/combat/skill/PUTON/chat/party/club/trade/storage/quest/grinding/Tyranny War packets.
- **1:1 Crow `.chf` Pipeline**: `Content/RanData/CrowChfMap.tsv` (`1,249 / 1,328` Crows mapped 1:1) with 347 imported 3D `.chf` models (101 humanoid models converted from T-Pose to relaxed standing stance).
- **Modular `.cps` Gear & `+7 / +9 / +11` Upgrade Auras**: `Content/RanData/ItemCpsMap.tsv` (`10,689` items) with live `PUTON` weapon/headgear swapping and 3D emissive aura shells.
- **Authentic RAN PC Client UI & Hotkeys**:
  - `Left-Click`: Move / Target / Attack / Pickup | `SpaceBar`: Pickup Nearest Loot | `Tab`: Target Nearest
  - `Q / W / E / A / S / D`: Quick Item/Potion Slots 1–6
  - `1–9`: Skill Hotbar | `F1–F4`: Switch Skill Tray Pages
  - `I` Inventory | `C` Character | `K` Skills | `P` Party | `G` Club | `F` Friend | `T` Quest | `M` Map | `V` Vehicle | `B` Item Mall | `U` Upgrade | `L` Locker | `H` Auto-Bot | `N` Day/Night | `O` / `Esc` Settings
- **Screen-Space Thai+English Nameplates**: Clean name-only floating labels using Tahoma (`UWidgetComponent`).

## Building
1. Open `UEZEST.uproject` with **Unreal Engine 5.8.4** and Visual Studio 2022/2026 C++ toolchain.
2. Build `UEZESTEditor Win64 Development` or package `UEZEST Win64 Shipping`.
3. Packaged binary releases (`UEZEST_v2.4.0_Win64_Shipping.zip`) are distributed via **GitHub Releases**.
