# UEZEST ArtSource Directory (Outside `Content/`)

> **STRICT HYGIENE RULE:** `ArtSource/` lives at the project root **strictly outside `Content/`**.
> Never move or copy `.blend` source files or preview renders into `Content/`. Files under `ArtSource/` are **never cooked** into UE5 `.pak`/`.utoc`/`.ucas` archives and are **never included** in `Release/patch_manifest.json` or `Packaged_Shipping/`.

---

## Purpose

`ArtSource/` stores high-resolution authoring files for UEZEST `v4.2.0` ("Style #3") created or remastered in **Blender 5.2.2 LTS** before exporting game-ready `.glb`/`.fbx` meshes and textures into UE5:

- **Blender source scenes (`.blend`):**
  - `ArtSource/foliage_pack.blend` — 3D grass, roadside shrubs, and flower clusters (`SM_RanFlowerCluster_A`)
  - `ArtSource/charselect_pedestal.blend` — 3D Character Select reflective studio pedestal (`SM_RanCharSelect_Pedestal`)
  - `ArtSource/Weapons/weapon_<archetype>.blend` — Remastered hero weapon archetypes (`sword`, `glove`, `bow`, `staff`, `gun`, `scythe`, `dagger`)
  - `ArtSource/Bosses/boss_<stem>.blend` — Remastered boss meshes (`s_gum_boss01`, `s_mob_boss_goldloaner`, `s_mob_event_jokerboss`, `mob_boss_scarface`)
- **Multi-angle Blender verification renders (`ArtSource/Renders/`):**
  - `ArtSource/Renders/<asset_stem>_<angle>.png` (e.g., `weapon_sword_front.png`, `weapon_sword_3q.png`, `weapon_sword_grip.png`, `boss_s_gum_boss01_front.png`, `boss_s_gum_boss01_side.png`, `boss_s_gum_boss01_back.png`)

---

## Naming & Export Conventions

1. **UE5 Scale & Axis Standard (Mandatory for all `.blend` scenes):**
   - `Unit System`: `METRIC`
   - `Unit Scale`: `0.01` (`1 Blender unit = 1 cm` in Unreal Engine 5)
   - `Length Unit`: `CENTIMETERS`
   - `Axes`: `+X` Forward, `+Z` Up (apply all object scale/rotation transforms before export so `scale == (1, 1, 1)`)
2. **Naming Conventions:**
   - Source `.blend`: lowercase `snake_case` matching target stem (`weapon_sword.blend`, `boss_s_gum_boss01.blend`, `foliage_pack.blend`).
   - Renders: `ArtSource/Renders/<asset_stem>_<view>.png` (`front`, `back`, `side`, `3q`, `closeup`).
   - Intermediate Auto-PBR textures stay under `Saved/AutoPbrInput/` and `Saved/AutoPbrOutput/` (gitignored) until imported into `/Game/RanEffects/PBR/Upscaled/` via `RanV420AssetBake`.
3. **Pipeline Verification:**
   - Run Blender 5.2.2 LTS verification before authoring or baking:
     ```powershell
     & "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --python Tools\Blender\verify_blender_pipeline.py
     ```
