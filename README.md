# UEZEST — RAN Online Unreal Engine 5.8.4 Native Client

Native Unreal Engine 5.8.4 (C++ / Slate / Lumen) Win64 PC client for Juver2010 RAN Online.

## Features (`v4.2.0` — "Style #3" Full AAA Next-Gen Visual Upgrade)
- **Live Juver2010 Protocol Bridge (`Plugins/RanNetBridge`)**: LoginServer (`7001`) → AgentServer (`7502`) → FieldServer (`7103`), full movement/combat/skill/PUTON/quickbar/party/club/duel/trade/storage/market/quest/grinding/Tyranny & Club War packets.
- **Full 74/74 Map Coverage & UE5 Lumen Environment**: All `MapRegistry.tsv` maps loaded (`FallbackCount=0`), `SkyAtmosphere` + `VolumetricCloud` with cloud shadows, **3-Mood Lighting (`[N]`: Day / Golden Hour / Night)**, dynamic Rain weather (`NS_Ran_Rain`), ACES Filmic post-processing, Volumetric Sunlight, `M_RanWater_Lumen` shoreline foam/caustics, and multi-layer 3D wind-swayed grass/shrubs/flowers + street decals.
- **2K/4K PBR Characters, 7 Hero Weapons & 4 Hero Bosses**: Selective 2K/4K PBR material pipeline (`M_RAN_Opaque`/`Masked` micro/macro normals & night windows, `M_RanChar_*` SSS/PBR masters), **7** remastered Blender Hero Weapons (`+7/+9/+11/+15 Solar` multi-layer auras), **4** remastered Hero Bosses, 223 rigged Crows & 100 animated NPCs, 35 Vehicle animations (`[V]`), and 10 multi-layer Niagara combat VFX + 88 AudioRegistry tracks.
- **3D Studio CharSelect, Photo Mode, Live UI Theme & Auto-Patching Launcher**:
  - 3D CharSelect Studio Showcase (`SM_RanCharSelect_Pedestal`, `M_RanStudioBackdrop`, 3-point lighting, Soft DoF).
  - `[F9]` Photo Mode (orbit, zoom, aperture DoF, lighting mood cycling).
  - Live **Classic RAN / Soft Translucent** UI theme toggle & 4-tier Scalability (`Low`–`Epic`) in `[O]` Settings & `UEZEST-Launcher.ps1` (incremental SHA-256 delta patching & bundled PSO cache).
- **Authentic RAN PC Client UI & Hotkeys**:
  - `Left-Click`: Move / Target / Attack / Pickup | `SpaceBar`: Pickup Nearest Loot | `Tab`: Target Nearest
  - `Q / W / E / A / S / D`: Quick Item/Potion Slots 1–6 | `1–9` / `F1–F4`: Skill Hotbar
  - `I` Inventory | `C` Character | `K` Skills | `P` Party | `G` Club | `F` Friend | `T` Quest | `M` Map | `V` Vehicle | `J` Pet | `B` Item Mall | `U` Upgrade | `L` Locker | `H` Auto-Bot | `N` Lighting Mood (Day/GoldenHour/Night) | `F9` Photo Mode | `O` / `Esc` Settings

## Building & Verification
1. Open `UEZEST.uproject` with **Unreal Engine 5.8.4** and Visual Studio 2022/2026 C++ toolchain (`UEZESTEditor Win64 Development` / `UEZEST Win64 Shipping`).
2. Run `UEZEST-Launcher.ps1` (`Play-UEZEST.bat`) or verify packaged builds via `Tools/verify_v420_shipping.ps1`.
3. Packaged binary releases (`UEZEST_v4.2.0_Win64_Shipping.zip`) are distributed via **GitHub Releases**.
