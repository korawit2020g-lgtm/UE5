#!/usr/bin/env python3
"""
UEZEST v4.9.3 — Bake 20 Authentic RAN Field Drop Meshes + Fix EGP Effect Master Materials
- Reads 20 authentic .x field-drop/money models from D:\Juver2010\Client_Slim_20261205\data\object (READ-ONLY)
- Converts & exports clean Z-up FBX + PNG textures via Blender 5.2
- Imports /Game/RanChars/Drops/SM_Drop_<stem> + MI_Drop_<tex> + T_Drop_<tex> into UE 5.8
- Rebuilds /Game/RanEffects/M_RanLevelEff_Additive and /Game/RanEffects/M_RanLevelEff_Alpha with proper
  EffectTex, TintColor, Opacity, Intensity parameters and real luminance-guarded MP_OPACITY (zero black squares!)
"""

from __future__ import annotations

import json
import os
import pathlib
import shutil
import subprocess
import sys

PROJ_ROOT = pathlib.Path(r"C:\Users\admin\Documents\Unreal Projects\UEZEST")
CLIENT_ROOT = pathlib.Path(r"D:\Juver2010\Client_Slim_20261205")
BLENDER_EXE = pathlib.Path(r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe")
UE_CMD = pathlib.Path(r"C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe")
STAGE_DIR = pathlib.Path(r"C:\Users\admin\.gemini\antigravity\brain\e63c9b66-47b5-41f3-8a9e-c56baeb236e6\scratch\drop_bake_v493")

DROP_FILES = [
    "nd_cloth.x",
    "nd_amulet.x",
    "nd_item.x",
    "d_isc0001.x",
    "d_isc0002.x",
    "d_ron0001.x",
    "d_ron0002.x",
    "d_ron0004.x",
    "d_ron0005.x",
    "paper_bag.x",
    "card.x",
    "fm_scroll_fighter.x",
    "fm_scroll_knight.x",
    "fm_scroll_archer.x",
    "fm_scroll_magician.x",
    "fm_scroll_scientist.x",
    "drop_qbox01.x",
    "money_1.x",
    "money_2.x",
    "money_3.x",
]


def _det3(m: list[float] | tuple[float, ...]) -> float:
    return (
        m[0] * (m[5] * m[10] - m[6] * m[9])
        - m[1] * (m[4] * m[10] - m[6] * m[8])
        + m[2] * (m[4] * m[9] - m[5] * m[8])
    )


def prepare_manifest() -> pathlib.Path:
    sys.path.insert(0, str(PROJ_ROOT / "Tools"))
    import bake_phase_f_assets as bpf

    STAGE_DIR.mkdir(parents=True, exist_ok=True)
    idx = bpf.index_client_files(CLIENT_ROOT)
    extra_tex: dict[str, pathlib.Path] = {}
    for sub in ("textures/item", "textures/object", "textures/effect", "textures/map", "textures/char", "textures/piece"):
        d = CLIENT_ROOT / sub
        if d.is_dir():
            for p in d.rglob("*"):
                if p.is_file() and p.suffix.lower() in (".dds", ".mtf", ".tga", ".bmp", ".png"):
                    extra_tex.setdefault(p.stem.lower(), p)

    tex_dir = STAGE_DIR / "tex"
    fbx_dir = STAGE_DIR / "fbx"
    tex_dir.mkdir(parents=True, exist_ok=True)
    fbx_dir.mkdir(parents=True, exist_ok=True)

    textures: dict[str, dict] = {}
    jobs: list[dict] = []

    for fn in DROP_FILES:
        x_path = CLIENT_ROOT / "data" / "object" / fn
        stem = pathlib.Path(fn).stem.lower()
        raw = x_path.read_bytes()
        meshes = bpf.parse_xof_skin_meshes_fast(raw, {})
        mats_map = bpf.extract_xof_mesh_materials(raw)

        submeshes = []
        for m_idx, m in enumerate(meshes):
            fwm = m.get("frame_world_mat")
            verts = []
            for x, y, z in m["verts"]:
                if fwm:
                    nx = x * fwm[0] + y * fwm[4] + z * fwm[8] + fwm[12]
                    ny = x * fwm[1] + y * fwm[5] + z * fwm[9] + fwm[13]
                    nz = x * fwm[2] + y * fwm[6] + z * fwm[10] + fwm[14]
                    x, y, z = nx, ny, nz
                verts.append([x, y, z])

            mat_texs = list(m.get("mat_textures", []))
            if not mat_texs:
                mname = m.get("name", "")
                mat_texs = list(mats_map.get(mname, []))
                if not mat_texs and mats_map:
                    mat_texs = list(next(iter(mats_map.values())))

            mat_ids = m.get("mat_ids") or [0] * len(m["faces"])
            uvs = m.get("uvs") or [(0.0, 0.0)] * len(verts)
            mirrored = (fwm is not None and _det3(fwm) < 0.0)

            # Group faces by material texture, skipping shadow_c decal planes!
            filtered_faces = []
            filtered_mids = []
            used_tex_stems: list[str] = []
            remap_mid: dict[int, int] = {}

            for fi, face in enumerate(m["faces"]):
                orig_mid = mat_ids[fi] if fi < len(mat_ids) else 0
                tn = mat_texs[orig_mid] if 0 <= orig_mid < len(mat_texs) else (mat_texs[0] if mat_texs else "")
                tstem = pathlib.Path(tn).stem.lower() if tn else "default"
                if tstem.startswith("shadow_"):
                    continue
                if orig_mid not in remap_mid:
                    remap_mid[orig_mid] = len(used_tex_stems)
                    used_tex_stems.append(tstem)
                    if tn and tstem not in textures:
                        tp = bpf.resolve_tex_path(tn, idx) or extra_tex.get(tstem)
                        if tp:
                            textures[tstem] = {
                                "stem": tstem,
                                "asset_name": f"T_Drop_{bpf.sanitize_ue_name(tstem)}",
                                "src_path": str(tp),
                                "png_path": str(tex_dir / f"{bpf.sanitize_ue_name(tstem)}.png"),
                            }
                filtered_faces.append(list(face))
                filtered_mids.append(remap_mid[orig_mid])

            if not filtered_faces:
                continue

            submeshes.append({
                "name": f"{stem}_{m_idx}",
                "verts": verts,
                "faces": filtered_faces,
                "uvs": [list(u) for u in uvs],
                "mat_ids": filtered_mids,
                "tex_stems": used_tex_stems,
                "mirrored": mirrored,
            })

        jobs.append({
            "stem": stem,
            "asset_name": f"SM_Drop_{bpf.sanitize_ue_name(stem)}",
            "fbx_path": str(fbx_dir / f"SM_Drop_{bpf.sanitize_ue_name(stem)}.fbx"),
            "submeshes": submeshes,
        })

    import sync_client_data as scd
    manifest = {
        "key_dir": str(scd.DEFAULT_KEY_DIR),
        "textures": list(textures.values()),
        "jobs": jobs,
    }
    mpath = STAGE_DIR / "drop_manifest.json"
    mpath.write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(f"[PLAN OK] {len(jobs)} drop meshes, {len(textures)} unique textures -> {mpath}")
    return mpath


def run_blender_worker(manifest_path: str) -> None:
    import bpy
    import bmesh
    sys.path.insert(0, str(PROJ_ROOT / "Tools"))
    import bake_phase_c_assets as c_mod
    import rig_remaining_crows_npcs as r_mod

    manifest = json.loads(pathlib.Path(manifest_path).read_text(encoding="utf-8"))
    key_dir = pathlib.Path(manifest["key_dir"])
    tex_key = None
    legacy_tex_key = None
    try:
        tex_key = c_mod.load_binary_texture_203_key(key_dir)
        legacy_tex_key = r_mod.load_legacy_texture_203_key(str(key_dir))
    except Exception:
        pass

    # 1. Convert textures -> PNG
    for t in manifest["textures"]:
        out_png = pathlib.Path(t["png_path"])
        out_dds = out_png.with_suffix(".dds")
        src = pathlib.Path(t["src_path"])
        if not src.is_file():
            continue
        tmp_img = None
        try:
            if src.suffix.lower() == ".mtf":
                dec, _ = r_mod.decrypt_mtf_bytes(src, tex_key, legacy_tex_key)
            else:
                dec = src.read_bytes()
            head = dec[:8]
            if head.startswith(b"\x89PNG\r\n\x1a\n"):
                out_png.write_bytes(dec)
                continue
            if head.startswith(b"DDS "):
                ext = ".dds"
            elif head.startswith(b"\xff\xd8\xff"):
                ext = ".jpg"
            elif head.startswith(b"BM"):
                ext = ".bmp"
            else:
                ext = src.suffix.lower() if src.suffix.lower() != ".mtf" else ".tga"
            tmp_img = out_png.with_name("_tmp_" + out_png.stem + ext)
            tmp_img.write_bytes(dec)
            img = bpy.data.images.load(str(tmp_img), check_existing=False)
            _ = img.size[0]
            img.file_format = "PNG"
            img.filepath_raw = str(out_png)
            img.save()
            bpy.data.images.remove(img)
        except Exception as exc:
            if tmp_img is not None and tmp_img.is_file() and tmp_img.suffix.lower() == ".dds":
                shutil.copyfile(tmp_img, out_dds)
                print(f"[TexFallbackDDS] {src.name} -> {out_dds.name}")
            else:
                print(f"[TexWarn] {src.name}: {exc}")
        finally:
            if tmp_img is not None and tmp_img.exists():
                tmp_img.unlink(missing_ok=True)

    # 2. Build & export FBX for each drop mesh
    # DX -> Blender Z-up: (x, z, y) * 0.065 meters (= 6.5 cm per DX unit, authentic RAN scale!)
    DX_TO_M = 0.065
    for job in manifest["jobs"]:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        # Gather overall bounds across all submeshes to ground cleanly at Z=0 and center X/Y
        all_pts = []
        for sm in job["submeshes"]:
            for x, y, z in sm["verts"]:
                all_pts.append((x * DX_TO_M, z * DX_TO_M, y * DX_TO_M))
        if not all_pts:
            continue
        min_x = min(p[0] for p in all_pts)
        max_x = max(p[0] for p in all_pts)
        min_y = min(p[1] for p in all_pts)
        max_y = max(p[1] for p in all_pts)
        min_z = min(p[2] for p in all_pts)
        max_z = max(p[2] for p in all_pts)
        cx = 0.5 * (min_x + max_x)
        cy = 0.5 * (min_y + max_y)
        height_m = max_z - min_z
        width_m = max(max_x - min_x, max_y - min_y)
        # Clamp oversized drops (like paper_bag) to max 0.30m height / 0.42m width, and tiny flat cards to readable >= 0.16m
        extra_scale = 1.0
        if height_m > 0.30:
            extra_scale = min(extra_scale, 0.30 / height_m)
        if width_m > 0.44:
            extra_scale = min(extra_scale, 0.44 / width_m)
        if max(height_m, width_m) < 0.14 and max(height_m, width_m) > 0.001:
            extra_scale = 0.18 / max(height_m, width_m)

        # Flat card lies on ground; give slight tilt or 2cm hover so it doesn't z-fight
        z_lift = 0.015 if height_m * extra_scale < 0.01 else 0.0

        created_objs = []
        mat_cache = {}
        for sm in job["submeshes"]:
            mesh = bpy.data.meshes.new(sm["name"])
            bm = bmesh.new()
            uv_layer = bm.loops.layers.uv.new("UVMap")
            bverts = []
            for x, y, z in sm["verts"]:
                bx = (x * DX_TO_M - cx) * extra_scale
                by = (z * DX_TO_M - cy) * extra_scale
                bz = (y * DX_TO_M - min_z) * extra_scale + z_lift
                bverts.append(bm.verts.new((bx, by, bz)))
            bm.verts.ensure_lookup_table()

            # Register materials for this submesh
            for tstem in sm["tex_stems"]:
                mname = f"MI_Drop_{tstem}"
                if mname not in mat_cache:
                    mat_cache[mname] = bpy.data.materials.new(name=mname)
                mesh.materials.append(mat_cache[mname])

            uvs = sm["uvs"]
            flip = not sm["mirrored"]
            for fi, face in enumerate(sm["faces"]):
                if len(face) < 3:
                    continue
                # Fan-triangulate polygons with correct outward winding
                v0 = face[0]
                for k in range(1, len(face) - 1):
                    tri = (v0, face[k + 1], face[k]) if flip else (v0, face[k], face[k + 1])
                    try:
                        f = bm.faces.new((bverts[tri[0]], bverts[tri[1]], bverts[tri[2]]))
                        f.smooth = True
                        f.material_index = sm["mat_ids"][fi] if fi < len(sm["mat_ids"]) else 0
                        for loop, vi in zip(f.loops, tri):
                            u, v = uvs[vi] if vi < len(uvs) else (0.0, 0.0)
                            loop[uv_layer].uv = (u, 1.0 - v)
                    except ValueError:
                        pass

            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
            bm.to_mesh(mesh)
            bm.free()

            obj = bpy.data.objects.new(sm["name"], mesh)
            bpy.context.collection.objects.link(obj)
            created_objs.append(obj)

        for o in created_objs:
            o.select_set(True)
        bpy.context.view_layer.objects.active = created_objs[0]
        bpy.ops.export_scene.fbx(
            filepath=job["fbx_path"],
            use_selection=True,
            global_scale=1.0,
            apply_unit_scale=True,
            apply_scale_options="FBX_SCALE_ALL",
            axis_forward="-Y",
            axis_up="Z",
            object_types={"MESH"},
            mesh_smooth_type="FACE",
            bake_anim=False,
        )
        print(f"[FBX OK] {job['asset_name']} h={height_m*extra_scale*100:.1f}cm w={width_m*extra_scale*100:.1f}cm")


def run_ue_import_and_fix_mats(manifest_path: str) -> None:
    import unreal

    eal = unreal.EditorAssetLibrary
    atools = unreal.AssetToolsHelpers.get_asset_tools()
    mat_lib = unreal.MaterialEditingLibrary

    manifest = json.loads(pathlib.Path(manifest_path).read_text(encoding="utf-8"))

    # -----------------------------------------------------------------------
    # PART A: Import 20 Authentic RAN Drop Meshes, Textures & Materials
    # -----------------------------------------------------------------------
    tex_dest = "/Game/RanChars/Drops/Textures"
    mat_dest = "/Game/RanChars/Drops/Materials"
    mesh_dest = "/Game/RanChars/Drops"

    tex_cache = {}
    tex_tasks = []
    tex_targets = []
    for t in manifest["textures"]:
        png = pathlib.Path(t["png_path"])
        dds = png.with_suffix(".dds")
        src = png if png.is_file() else (dds if dds.is_file() else None)
        if not src:
            continue
        aname = t["asset_name"]
        obj_path = f"{tex_dest}/{aname}.{aname}"
        task = unreal.AssetImportTask()
        task.filename = str(src)
        task.destination_path = tex_dest
        task.destination_name = aname
        task.replace_existing = True
        task.automated = True
        task.save = True
        tex_tasks.append(task)
        tex_targets.append((t["stem"], obj_path))

    if tex_tasks:
        atools.import_asset_tasks(tex_tasks)
        for stem, obj_path in tex_targets:
            tex = unreal.load_asset(obj_path)
            if tex:
                tex.set_editor_property("srgb", True)
                eal.save_asset(obj_path, only_if_is_dirty=False)
                tex_cache[stem] = tex

    # Parent opaque material for StaticMesh drops
    parent_mat = unreal.load_asset("/Game/RanChars/M_RanChar_Skel.M_RanChar_Skel")
    if not parent_mat:
        parent_mat = unreal.load_asset("/Game/RanMaps/Props/M_RanProp_Opaque.M_RanProp_Opaque")
    if not parent_mat:
        parent_mat = unreal.load_asset("/Game/Maps/RanTest/Materials/M_RAN_Opaque.M_RAN_Opaque")
    parent_tex_params = [str(n) for n in mat_lib.get_texture_parameter_names(parent_mat)] if parent_mat else []
    tex_param_name = "BaseColorTex" if "BaseColorTex" in parent_tex_params else (parent_tex_params[0] if parent_tex_params else "BaseColorTex")
    mi_factory = unreal.MaterialInstanceConstantFactoryNew()
    mi_cache = {}

    for stem, tex in tex_cache.items():
        safe_stem = "".join(ch if (ch.isalnum() or ch == "_") else "_" for ch in stem)
        mi_name = f"MI_Drop_{safe_stem}"
        mi_path = f"{mat_dest}/{mi_name}.{mi_name}"
        if eal.does_asset_exist(mi_path):
            mi = unreal.load_asset(mi_path)
        else:
            mi = atools.create_asset(mi_name, mat_dest, unreal.MaterialInstanceConstant, mi_factory)
        if mi:
            mi.set_editor_property("parent", parent_mat)
            mat_lib.set_material_instance_texture_parameter_value(
                mi,
                unreal.Name(tex_param_name),
                tex,
                unreal.MaterialParameterAssociation.GLOBAL_PARAMETER,
            )
            eal.save_asset(mi_path, only_if_is_dirty=False)
            mi_cache[stem] = mi

    mesh_ok = 0
    for job in manifest["jobs"]:
        fbx = job["fbx_path"]
        if not os.path.isfile(fbx):
            continue
        aname = job["asset_name"]
        obj_path = f"{mesh_dest}/{aname}.{aname}"
        ui = unreal.FbxImportUI()
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        ui.import_mesh = True
        ui.import_materials = False
        ui.import_textures = False
        ui.import_animations = False
        ui.static_mesh_import_data.combine_meshes = True
        ui.static_mesh_import_data.auto_generate_collision = True

        task = unreal.AssetImportTask()
        task.filename = fbx
        task.destination_path = mesh_dest
        task.destination_name = aname
        task.replace_existing = True
        task.automated = True
        task.save = True
        task.options = ui
        atools.import_asset_tasks([task])

        sm = unreal.load_asset(obj_path)
        if sm and isinstance(sm, unreal.StaticMesh):
            # Assign real MI_Drop_* to every material slot
            default_stem = job["submeshes"][0]["tex_stems"][0] if (job["submeshes"] and job["submeshes"][0]["tex_stems"]) else ""
            slots = list(sm.static_materials)
            for idx_s, slot in enumerate(slots):
                sname = str(slot.material_slot_name).lower()
                matched_mi = None
                for tstem, mi in mi_cache.items():
                    if tstem in sname:
                        matched_mi = mi
                        break
                if not matched_mi and default_stem in mi_cache:
                    matched_mi = mi_cache[default_stem]
                if matched_mi:
                    sm.set_material(idx_s, matched_mi)
            eal.save_asset(obj_path, only_if_is_dirty=False)
            mesh_ok += 1

    # -----------------------------------------------------------------------
    # PART B: Fix M_RanLevelEff_Additive & M_RanLevelEff_Alpha Master Materials
    #         (Kill 100% of black-square .egp billboards in maps & skills!)
    # -----------------------------------------------------------------------
    default_eff_tex = unreal.load_asset("/Game/RanEffects/T_Eff_Flare.T_Eff_Flare")
    if not default_eff_tex:
        default_eff_tex = unreal.load_asset("/Game/RanEffects/LevelEditTex/T_Eff__eff_flare.T_Eff__eff_flare")

    mat_report = []

    def rebuild_eff_material(mat_path: str, is_additive: bool) -> None:
        mat = unreal.load_asset(mat_path)
        if not mat:
            mat_report.append(f"MISSING {mat_path}")
            return

        mat_lib.delete_all_material_expressions(mat)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE if is_additive else unreal.BlendMode.BLEND_TRANSLUCENT)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        mat.set_editor_property("two_sided", True)

        # Parameters: EffectTex, TintColor, Opacity, Intensity
        tex_node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, -100)
        tex_node.set_editor_property("parameter_name", unreal.Name("EffectTex"))
        if default_eff_tex:
            tex_node.set_editor_property("texture", default_eff_tex)

        tint_node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -700, 180)
        tint_node.set_editor_property("parameter_name", unreal.Name("TintColor"))
        tint_node.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))

        opa_param = mat_lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -700, 380)
        opa_param.set_editor_property("parameter_name", unreal.Name("Opacity"))
        opa_param.set_editor_property("default_value", 1.0)

        int_param = mat_lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -700, 500)
        int_param.set_editor_property("parameter_name", unreal.Name("Intensity"))
        int_param.set_editor_property("default_value", 1.5 if is_additive else 1.25)

        # Soft Radial Edge Mask from UV (0.5,0.5) -> 1.0 inside core, smoothly 0.0 at square edges/corners!
        # Guarantees ZERO hard square corners even on textures without dark borders!
        uv_node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -980, 560)
        center_node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant2Vector, -980, 660)
        center_node.set_editor_property("r", 0.5)
        center_node.set_editor_property("g", 0.5)

        dist_node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionDistance, -780, 600)
        mat_lib.connect_material_expressions(uv_node, "", dist_node, "A")
        mat_lib.connect_material_expressions(center_node, "", dist_node, "B")

        two_const = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -780, 720)
        two_const.set_editor_property("r", 2.0)

        dist_norm = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -640, 620)
        mat_lib.connect_material_expressions(dist_node, "", dist_norm, "A")
        mat_lib.connect_material_expressions(two_const, "", dist_norm, "B")

        one_minus_dist = mat_lib.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -500, 620)
        mat_lib.connect_material_expressions(dist_norm, "", one_minus_dist, "")

        edge_sharp = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, 720)
        edge_sharp.set_editor_property("r", 3.2)

        edge_mul = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -380, 620)
        mat_lib.connect_material_expressions(one_minus_dist, "", edge_mul, "A")
        mat_lib.connect_material_expressions(edge_sharp, "", edge_mul, "B")

        radial_mask = mat_lib.create_material_expression(mat, unreal.MaterialExpressionSaturate, -260, 620)
        mat_lib.connect_material_expressions(edge_mul, "", radial_mask, "")

        # Emissive base: EffectTex.RGB * TintColor.RGB
        mul_rgb = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, -40)
        mat_lib.connect_material_expressions(tex_node, "RGB", mul_rgb, "A")
        mat_lib.connect_material_expressions(tint_node, "RGB", mul_rgb, "B")

        # TintColor.A * Opacity
        mul_alpha = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, 240)
        mat_lib.connect_material_expressions(tint_node, "A", mul_alpha, "A")
        mat_lib.connect_material_expressions(opa_param, "", mul_alpha, "B")

        # TexAlpha * RadialEdgeMask (matches DirectX 9 SRCALPHA + eliminates hard square borders!)
        mul_texa_rad = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -240, 260)
        mat_lib.connect_material_expressions(tex_node, "A", mul_texa_rad, "A")
        mat_lib.connect_material_expressions(radial_mask, "", mul_texa_rad, "B")

        mul_full_alpha = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -120, 240)
        mat_lib.connect_material_expressions(mul_texa_rad, "", mul_full_alpha, "A")
        mat_lib.connect_material_expressions(mul_alpha, "", mul_full_alpha, "B")

        if is_additive:
            # Exact Juver2010 DX9 Additive (SRCBLEND=SRCALPHA, DESTBLEND=ONE):
            # Emissive = (EffectTex.RGB * TintColor.RGB) * (EffectTex.A * RadialMask * TintColor.A * Opacity) * Intensity
            mul_fade = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -160, 0)
            mat_lib.connect_material_expressions(mul_rgb, "", mul_fade, "A")
            mat_lib.connect_material_expressions(mul_full_alpha, "", mul_fade, "B")

            mul_int = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -20, 0)
            mat_lib.connect_material_expressions(mul_fade, "", mul_int, "A")
            mat_lib.connect_material_expressions(int_param, "", mul_int, "B")

            mat_lib.connect_material_property(mul_int, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        else:
            # Translucent Alpha:
            # Emissive = EffectTex.RGB * TintColor.RGB * Intensity
            mul_em = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -160, -40)
            mat_lib.connect_material_expressions(mul_rgb, "", mul_em, "A")
            mat_lib.connect_material_expressions(int_param, "", mul_em, "B")
            mat_lib.connect_material_property(mul_em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

            # Luminance-guarded Opacity so black-background textures with Alpha=1.0 NEVER draw black squares!
            max_gb = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMax, -460, 420)
            mat_lib.connect_material_expressions(tex_node, "G", max_gb, "A")
            mat_lib.connect_material_expressions(tex_node, "B", max_gb, "B")

            max_rgb = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMax, -340, 400)
            mat_lib.connect_material_expressions(tex_node, "R", max_rgb, "A")
            mat_lib.connect_material_expressions(max_gb, "", max_rgb, "B")

            boost_const = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -340, 500)
            boost_const.set_editor_property("r", 3.5)

            mul_luma = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -220, 420)
            mat_lib.connect_material_expressions(max_rgb, "", mul_luma, "A")
            mat_lib.connect_material_expressions(boost_const, "", mul_luma, "B")

            sat_luma = mat_lib.create_material_expression(mat, unreal.MaterialExpressionSaturate, -120, 420)
            mat_lib.connect_material_expressions(mul_luma, "", sat_luma, "")

            mul_opa_final = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, 0, 300)
            mat_lib.connect_material_expressions(mul_full_alpha, "", mul_opa_final, "A")
            mat_lib.connect_material_expressions(sat_luma, "", mul_opa_final, "B")

            mat_lib.connect_material_property(mul_opa_final, "", unreal.MaterialProperty.MP_OPACITY)

        mat_lib.recompile_material(mat)
        eal.save_asset(mat_path, only_if_is_dirty=False)

        op_node = mat_lib.get_material_property_input_node(mat, unreal.MaterialProperty.MP_OPACITY)
        em_node = mat_lib.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        mat_report.append(
            f"FIXED {mat_path}: Blend={mat.get_editor_property('blend_mode')} "
            f"Tex={list(mat_lib.get_texture_parameter_names(mat))} "
            f"Vec={list(mat_lib.get_vector_parameter_names(mat))} "
            f"Sca={list(mat_lib.get_scalar_parameter_names(mat))} "
            f"Emissive={type(em_node).__name__ if em_node else None} "
            f"Opacity={type(op_node).__name__ if op_node else None}"
        )

    rebuild_eff_material("/Game/RanEffects/M_RanLevelEff_Additive.M_RanLevelEff_Additive", True)
    rebuild_eff_material("/Game/RanEffects/M_RanLevelEff_Alpha.M_RanLevelEff_Alpha", False)

    summary = [
        f"[UE DROP IMPORT] Textures={len(tex_cache)} Materials={len(mi_cache)} StaticMeshes={mesh_ok}/{len(manifest['jobs'])}",
        *mat_report,
    ]
    out_txt = STAGE_DIR / "ue_import_report.txt"
    out_txt.write_text("\n".join(summary) + "\n", encoding="utf-8")


def main() -> int:
    if "--blender-worker" in sys.argv:
        idx = sys.argv.index("--blender-worker")
        run_blender_worker(sys.argv[idx + 1])
        return 0
    if "--ue-import" in sys.argv:
        idx = sys.argv.index("--ue-import")
        run_ue_import_and_fix_mats(sys.argv[idx + 1])
        return 0

    mpath = prepare_manifest()
    print("=== Running Blender 5.2 drop export ===")
    subprocess.run(
        [str(BLENDER_EXE), "-b", "--python", str(pathlib.Path(__file__).resolve()), "--", "--blender-worker", str(mpath)],
        check=True,
    )
    print("=== Running UE 5.8 import + EGP material fix ===")
    ue_driver = STAGE_DIR / "run_ue_import.py"
    ue_driver.write_text(
        f"import sys\nsys.path.insert(0, r'{PROJ_ROOT / 'Tools'}')\nimport bake_drop_and_fix_vfx as mod\nmod.run_ue_import_and_fix_mats(r'{mpath}')\n",
        encoding="utf-8",
    )
    subprocess.run(
        [
            str(UE_CMD),
            str(PROJ_ROOT / "UEZEST.uproject"),
            "-run=pythonscript",
            f"-script={ue_driver}",
            "-unattended",
            "-nop4",
            "-nosplash",
            "-nullrhi",
        ],
        check=True,
    )
    rep = STAGE_DIR / "ue_import_report.txt"
    if rep.is_file():
        print(rep.read_text(encoding="utf-8"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
