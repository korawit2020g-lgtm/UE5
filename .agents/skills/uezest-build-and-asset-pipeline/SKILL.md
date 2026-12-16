---
name: uezest-build-and-asset-pipeline
description: >-
  Technical runbook for building, packaging, rigging, material authoring, data syncing,
  and automated QA testing of the UEZEST (UE 5.8.4 RAN Online) project. Use when compiling
  or packaging UEZEST Win64 Shipping, importing/rigging RAN .mxf/.bin/.cps assets,
  creating SkeletalMesh materials, syncing client data TSVs, or running automated Shipping QA.
---

# UEZEST Build, Asset & QA Runbook (UE 5.8.4)

## 1. UE 5.8.4 Win64 Shipping Packaging Rules
1. **Close lingering processes first:** Stop any running `UEZEST*` or `UnrealEditor*` processes before overwriting cooked assets or running UAT (prevents Windows `Error Code 32` file locks; prefer `replace_existing=True` over `delete_directory` in Editor Python scripts).
2. **NEVER pass `-SkipCookingEditorContent`:** Omitting it prevents `/Landmass/Landscape/BlueprintBrushes` cook errors referencing `/Engine/EditorMaterials`.
3. **Clear `FileOpenOrder` before staging/paking:** Always delete `Build\Windows\FileOpenOrder\*` prior to UAT `-stage -pak -archive`; otherwise UAT `OrderFile..ctor` throws `ArgumentOutOfRangeException`.
4. **Shipping manifest & archive hygiene:** Exclude `.pdb` and `Saved/` from distribution zips and run `Tools\generate_patch_manifest.py` to keep `Release\patch_manifest.json` deterministic.

## 2. UE5 Shipping SkeletalMesh Material Rule
- **NEVER construct a brand-new `UMaterial` from scratch in Editor Python for SkeletalMeshes** — Shipping builds will strip/miss `bUsedWithSkeletalMesh` shaders and fall back to gray `WorldGridMaterial` checkerboard.
- **ALWAYS duplicate an existing Skeletal-enabled master material**, such as `/Game/RanChars/M_RanChar_Skel` (or `/Game/RanChars/M_RanChar_Skel_Masked` for `BLEND_MASKED` + `TwoSided=True` hair/alpha parts), and create `UMaterialInstanceConstant` overrides from it.

## 3. RAN `.mxf` / `.bin` Rigging & Retargeting Pitfalls
- **`Bip01_L_Hand` parent bug (`npc_teacher_fs.mxf`):** Verify `Bip01_L_Hand` is parented to `Bip01_L_Forearm` (not `Scene_Root`) to prevent stretched left-arm artifacts.
- **Female upright bind pose (`npc_teacher_as.mxf`):** Straighten `Bip01` world rotation to pure upright (`Bip01_Pelvis local q=(-0.5,-0.5,+0.5,+0.5)`) so `.bin` clips lacking a `Bip01_Pelvis` track do not lean `+11.5°` sideways.
- **Generic `Bone01..Bone99` collisions:** 3ds Max bone names collide across separate `.mxf` pieces (e.g., hair vs. skirt). In retargeting (`map_to_master_bone`), match ONLY canonical `Bip01*` bones directly by name and compute per-submesh `piece_ibm_gl` + `ref_mat` for secondary cloth/skirt bones.

## 4. Client Data Sync & Verification Commands
- **Check client data parity (read-only):**
  `& "C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe" Tools\sync_client_data.py --check`
  (Verifies `cVer.bin` `PatchVer`/`GameVer` and all `19/19` `Content\RanData\*.tsv` files; pass `--key-dir` / `RAN_KEY_DIR` when running `--sync`.)
- **Verify Launcher patch state (headless):**
  `powershell -ExecutionPolicy Bypass -File UEZEST-Launcher.ps1 -NoGui -CheckOnly`
- **Common Shipping QA CLI flags (`UEZEST-Win64-Shipping.exe`):**
  - Login & accounts: `-RanAutoTest -RanUser=<id> -RanPass=<pw> -RanTestCharIdx=0|1 -RanMuteAudio`
  - Visual/UI audits: `-RanTestCloseUp`, `-RanTestArmor`, `-RanTestFace=<n>`, `-RanTestHair=<n>`, `-RanTestWeapon=<0..6>`, `-RanTestGrade=<0|7|9|11|15>`, `-RanTestNpcTalk`, `-RanTestVfx`, `-RanTestMarket`, `-RanNightMode`, `-RanTestMapSweepAll`, `-RanTestPanels -RanTestPanelsPage=core1|core2|shop|menu`, `-RanTestStep10 -RanQaRole=host|guest`.
