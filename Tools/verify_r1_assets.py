"""
UEZEST v4.1.0 Read-Only R1-R4 Asset Verification Script.
Run via UE 5.8 Python commandlet:
  UnrealEditor-Cmd.exe UEZEST.uproject -run=pythonscript -script="Tools/verify_r1_assets.py" -nop4 -unattended -nosplash -NullRHI
Exits 0 on PASS (0 failures), non-zero on any failure.
"""

import csv
import json
import math
import os
import struct
import sys
import tempfile
import unreal


NON_HUMANOID_TOKENS = (
    "mobiletruck",
    "cart",
    "sm_crow_trans",
    "s_trap",
    "dice_machine",
    "20_3dprint",
    "sum_machine",
    "tombs",
    "tree",
)


def is_non_humanoid(name: str) -> bool:
    low = name.lower()
    return low == "trans" or any(tok in low for tok in NON_HUMANOID_TOKENS)


def compose_local_to_parent(local_xf: unreal.Transform, parent_comp_xf: unreal.Transform) -> unreal.Transform:
    # In UE: Child * Parent = unreal.MathLibrary.compose_transforms(Child, Parent)
    return unreal.MathLibrary.compose_transforms(local_xf, parent_comp_xf)


def get_comp_bone_pos(anim: unreal.AnimSequence, bone_name: str, frame: int = 0) -> unreal.Vector | None:
    bn = unreal.Name(bone_name)
    if not unreal.AnimationLibrary.does_bone_name_exist(anim, bn):
        return None
    path = unreal.AnimationLibrary.find_bone_path_to_root(anim, bn)
    comp = unreal.Transform(location=[0.0, 0.0, 0.0], rotation=[0.0, 0.0, 0.0], scale=[1.0, 1.0, 1.0])
    for ancestor in reversed(list(path)):
        local_xf = unreal.AnimationLibrary.get_bone_pose_for_frame(anim, ancestor, frame, False)
        comp = compose_local_to_parent(local_xf, comp)
    return comp.translation


TERRAIN_TOKENS = (
    "gazon",
    "grass",
    "gress",
    "dirt",
    "hill",
    "sand",
    "rock",
    "cliff",
    "terrain",
    "ground",
    "moss",
)


def measure_gltf_split_normals(
    gltf_path: str,
    mat_names: list[str] | None = None,
    terrain_only: bool = False,
) -> tuple[int, int, float]:
    """Parse .gltf + .bin exported via UE GLTFExporter and compute split-normal ratio per welded position."""
    with open(gltf_path, "r", encoding="utf-8") as f:
        gltf = json.load(f)

    base_dir = os.path.dirname(gltf_path)
    buffers: list[bytes] = []
    for buf in gltf.get("buffers", []):
        bin_path = os.path.join(base_dir, buf["uri"])
        with open(bin_path, "rb") as bf:
            buffers.append(bf.read())

    accessors = gltf.get("accessors", [])
    buffer_views = gltf.get("bufferViews", [])

    def read_vec3_accessor(acc_idx: int) -> list[tuple[float, float, float]]:
        acc = accessors[acc_idx]
        bv = buffer_views[acc["bufferView"]]
        buf_data = buffers[bv["buffer"]]
        base_off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        stride = bv.get("byteStride", 12)
        count = acc["count"]
        out: list[tuple[float, float, float]] = []
        for i in range(count):
            off = base_off + i * stride
            out.append(struct.unpack_from("<fff", buf_data, off))
        return out

    pos_normals: dict[tuple[int, int, int], list[tuple[float, float, float]]] = {}
    for mesh in gltf.get("meshes", []):
        for p_idx, prim in enumerate(mesh.get("primitives", [])):
            if terrain_only and mat_names is not None:
                mname = mat_names[p_idx].lower() if p_idx < len(mat_names) else ""
                if not any(tok in mname for tok in TERRAIN_TOKENS):
                    continue
            attrs = prim.get("attributes", {})
            if "POSITION" not in attrs or "NORMAL" not in attrs:
                continue
            positions = read_vec3_accessor(attrs["POSITION"])
            normals = read_vec3_accessor(attrs["NORMAL"])
            for (px, py, pz), (nx, ny, nz) in zip(positions, normals):
                ln = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
                # glTF positions are in meters; 0.05cm = 0.0005m -> round to 2000ths of a meter
                key = (round(px * 2000), round(py * 2000), round(pz * 2000))
                pos_normals.setdefault(key, []).append((nx / ln, ny / ln, nz / ln))

    if not pos_normals:
        return (0, 0, 0.0 if terrain_only else 100.0)
    split_count = 0
    for key, nlist in pos_normals.items():
        if len(nlist) <= 1:
            continue
        nx0, ny0, nz0 = nlist[0]
        if any((nx0 * nx + ny0 * ny + nz0 * nz) < 0.96 for (nx, ny, nz) in nlist[1:]):
            split_count += 1
    total = len(pos_normals)
    return (split_count, total, (100.0 * split_count / total) if total else 0.0)


def export_asset_to_gltf(asset: unreal.Object, tmp_dir: str) -> str | None:
    sub_dir = os.path.join(tmp_dir, asset.get_name())
    os.makedirs(sub_dir, exist_ok=True)
    out_path = os.path.join(sub_dir, f"{asset.get_name()}.gltf")
    opts = unreal.GLTFExportOptions()
    opts.bake_material_inputs = unreal.GLTFMaterialBakeMode.DISABLED
    msgs = unreal.GLTFExporter.export_to_gltf(asset, out_path, opts, set())
    if msgs and len(msgs.errors) > 0:
        return None
    return out_path if os.path.exists(out_path) else None


def main() -> int:
    failures: list[str] = []
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    skel_sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)

    with tempfile.TemporaryDirectory(prefix="uezest_r1_verify_") as tmp_dir:
        # -----------------------------------------------------------------
        # 1. R1-3: Character Faces & Hair Smooth Normals (< 10% split normals)
        # -----------------------------------------------------------------
        face_paths = [
            "/Game/RanChars/Faces/SKM_M_Face_00/SKM_M_Face_00/SkeletalMeshes/SKM_M_Face_00",
            "/Game/RanChars/Faces/SKM_W_Face_00/SKM_W_Face_00/SkeletalMeshes/SKM_W_Face_00",
        ]
        for fp in face_paths:
            skm = unreal.load_asset(fp)
            if not skm:
                failures.append(f"R1-3 missing face mesh: {fp}")
                continue
            bs = skel_sub.get_lod_build_settings(skm, 0)
            if bs.recompute_normals:
                failures.append(f"R1-3 {skm.get_name()} still has recompute_normals=True")
            gltf_file = export_asset_to_gltf(skm, tmp_dir)
            if not gltf_file:
                failures.append(f"R1-3 failed to export {skm.get_name()} for normal check")
            else:
                split_c, total_c, pct = measure_gltf_split_normals(gltf_file)
                unreal.log(f"[Verify R1-3] {skm.get_name()}: split_norm_pos={split_c}/{total_c} ({pct:.1f}%)")
                if pct >= 10.0:
                    failures.append(f"R1-3 {skm.get_name()} split_norm_pos={pct:.1f}% >= 10%")

        # -----------------------------------------------------------------
        # 2. R1-2: Map StaticMesh Smooth Normals
        # -----------------------------------------------------------------
        key_map_meshes = [
            "/Game/Maps/RanTest/w_school_01_tex/SM_w_school_01_Tex",
            "/Game/Maps/RanFieldSG/SM_RanFieldSG_Opaque",
        ]
        # Also locate SM_w_school_04_Opaque wherever it lives under /Game/Maps
        for ad in ar.get_assets_by_path("/Game/Maps", recursive=True):
            if str(ad.asset_name) == "SM_w_school_04_Opaque":
                key_map_meshes.append(str(ad.package_name))
                break

        for mp in key_map_meshes:
            sm = unreal.load_asset(mp)
            if not sm:
                failures.append(f"R1-2 missing map mesh: {mp}")
                continue
            if sm_sub is not None:
                bs = sm_sub.get_lod_build_settings(sm, 0)
                if bs.recompute_normals:
                    failures.append(f"R1-2 {sm.get_name()} still has recompute_normals=True")
                if not bs.recompute_tangents or not bs.use_mikk_t_space:
                    failures.append(f"R1-2 {sm.get_name()} missing recompute_tangents/use_mikk_t_space")
            mat_names = [
                sm.get_material(i).get_name() if sm.get_material(i) else ""
                for i in range(sm.get_num_sections(0))
            ]
            gltf_file = export_asset_to_gltf(sm, tmp_dir)
            if gltf_file:
                t_split, t_total, t_pct = measure_gltf_split_normals(gltf_file, mat_names=mat_names, terrain_only=True)
                a_split, a_total, a_pct = measure_gltf_split_normals(gltf_file, mat_names=mat_names, terrain_only=False)
                unreal.log(
                    f"[Verify R1-2] {sm.get_name()}: terrain_split={t_split}/{t_total} ({t_pct:.1f}%), "
                    f"overall_split={a_split}/{a_total} ({a_pct:.1f}%)"
                )
                if t_total > 0 and t_pct >= 60.0:
                    failures.append(f"R1-2 {sm.get_name()} terrain split_norm_pos={t_pct:.1f}% >= 60%")
            else:
                failures.append(f"R1-2 failed to export {sm.get_name()} for normal verification")

        # -----------------------------------------------------------------
        # 3. R1-1: Rigged NPCs & Mobs Uprightness Across All Clips
        # -----------------------------------------------------------------
        rig_dirs = ["/Game/RanChars/NpcRigged", "/Game/RanChars/CrowsRigged"]
        checked_anims = 0
        for rdir in rig_dirs:
            assets = ar.get_assets_by_path(rdir, recursive=True)
            for ad in assets:
                if str(ad.asset_class_path.asset_name) != "AnimSequence":
                    continue
                anim_name = str(ad.asset_name)
                if anim_name.lower().endswith("die"):
                    continue
                if is_non_humanoid(anim_name):
                    continue
                anim = unreal.load_asset(str(ad.package_name))
                if not anim:
                    continue
                head_pos = (
                    get_comp_bone_pos(anim, "Bip01_Head")
                    or get_comp_bone_pos(anim, "Bip01_Neck")
                    or get_comp_bone_pos(anim, "Bip01_Spine2")
                )
                l_foot = get_comp_bone_pos(anim, "Bip01_L_Foot") or get_comp_bone_pos(anim, "Bip01_L_Calf")
                r_foot = get_comp_bone_pos(anim, "Bip01_R_Foot") or get_comp_bone_pos(anim, "Bip01_R_Calf")
                if not head_pos or (not l_foot and not r_foot):
                    continue
                checked_anims += 1
                foot_z = (
                    0.5 * (l_foot.z + r_foot.z)
                    if (l_foot and r_foot)
                    else (l_foot.z if l_foot else r_foot.z)
                )
                dz = head_pos.z - foot_z
                if dz <= 30.0:
                    failures.append(f"R1-1 rigged anim {ad.package_name} not upright: HeadZ-FootZ={dz:.1f}cm")

        unreal.log(f"[Verify R1-1] Checked {checked_anims} non-Die rigged NPC/Mob animation clips.")

        # -----------------------------------------------------------------
        # 4. R1-1: Static SM_Crow*npc* & Unrigged CrowChfMap.tsv NPC Rows + SM_Crow_trans
        # -----------------------------------------------------------------
        proj_dir = unreal.Paths.project_dir()
        tsv_path = os.path.join(proj_dir, "Content", "RanData", "CrowChfMap.tsv")
        unrigged_npcs: set[str] = set()
        if os.path.exists(tsv_path):
            with open(tsv_path, "r", encoding="utf-8", errors="ignore") as f:
                reader = csv.reader(f, delimiter="\t")
                next(reader, None)
                for row in reader:
                    if len(row) >= 3:
                        chf = row[1].strip()
                        asset = row[2].strip()
                        rig = row[3].strip() if len(row) >= 4 else ""
                        if not rig and asset and ("npc" in chf.lower() or "npc" in asset.lower()):
                            unrigged_npcs.add(asset)

        checked_static_npcs = 0
        for ad in ar.get_assets_by_path("/Game/RanChars/Crows", recursive=True):
            if str(ad.asset_class_path.asset_name) != "StaticMesh":
                continue
            name = str(ad.asset_name)
            if name.lower() == "sm_crow_trans":
                sm = unreal.load_asset(str(ad.package_name))
                if sm:
                    b = sm.get_bounds()
                    max_xy = max(b.box_extent.x * 2.0, b.box_extent.y * 2.0)
                    if max_xy > 260.0:
                        failures.append(f"R1-1 SM_Crow_trans still oversized XY={max_xy:.1f}cm")
                continue
            if is_non_humanoid(name):
                continue
            if "npc" not in name.lower() and name not in unrigged_npcs:
                continue
            sm = unreal.load_asset(str(ad.package_name))
            if not sm:
                continue
            checked_static_npcs += 1
            b = sm.get_bounds()
            sx, sy, sz = b.box_extent.x * 2.0, b.box_extent.y * 2.0, b.box_extent.z * 2.0
            min_z = b.origin.z - b.box_extent.z
            if sz < max(sx, sy) * 0.55 or sz < 80.0 or sz > 250.0 or abs(min_z) > 15.0:
                failures.append(
                    f"R1-1 static NPC {name} abnormal geometry: size=({sx:.1f},{sy:.1f},{sz:.1f}) minZ={min_z:.1f}"
                )
        unreal.log(f"[Verify R1-1] Checked {checked_static_npcs} static SM_Crow*npc* meshes.")

        # -----------------------------------------------------------------
        # 5. R1-3 & R3 Materials + R2-R4 /Game/RanEffects/* Assets
        # -----------------------------------------------------------------
        for skel_mat_path in ("/Game/RanChars/M_RanChar_Skel", "/Game/RanChars/M_RanChar_Skel_Masked"):
            mat = unreal.load_asset(skel_mat_path)
            if not mat:
                failures.append(f"Missing material {skel_mat_path}")
                continue
            scalars = set(str(s) for s in unreal.MaterialEditingLibrary.get_scalar_parameter_names(mat))
            if "CharRoughness" not in scalars or "CharSpecular" not in scalars:
                failures.append(f"R1-3 {skel_mat_path} missing CharRoughness/CharSpecular")
            if not mat.get_editor_property("used_with_skeletal_mesh"):
                failures.append(f"R1-3 {skel_mat_path} missing used_with_skeletal_mesh=True")

        foliage_mat = unreal.load_asset("/Game/RanEffects/Foliage/M_RanFoliage_Wind")
        if foliage_mat:
            if not foliage_mat.get_editor_property("used_with_instanced_static_meshes"):
                failures.append("R2 M_RanFoliage_Wind missing used_with_instanced_static_meshes=True")

        emissive_mat = unreal.load_asset("/Game/RanEffects/M_RanMagicCircle_Emissive")
        if emissive_mat:
            if emissive_mat.get_editor_property("blend_mode") != unreal.BlendMode.BLEND_ADDITIVE:
                failures.append("R4 M_RanMagicCircle_Emissive blend_mode != BLEND_ADDITIVE")

        decal_mat = unreal.load_asset("/Game/RanEffects/M_RanMagicCircle_Decal")
        if decal_mat:
            if decal_mat.get_editor_property("material_domain") != unreal.MaterialDomain.MD_DEFERRED_DECAL:
                failures.append("R4 M_RanMagicCircle_Decal material_domain != MD_DEFERRED_DECAL")
            if decal_mat.get_editor_property("blend_mode") != unreal.BlendMode.BLEND_TRANSLUCENT:
                failures.append("R4 M_RanMagicCircle_Decal blend_mode != BLEND_TRANSLUCENT")

        sparks_sys = unreal.load_asset("/Game/RanEffects/Niagara/NS_Ran_MagicCircleSparks")
        if sparks_sys:
            warmup = float(sparks_sys.get_editor_property("warmup_time"))
            if warmup < 1.0:
                failures.append(f"R4 NS_Ran_MagicCircleSparks warmup_time={warmup:.2f} < 1.0")

        # Verify T_RanMagicCircle_Rune has both crisp RGB and Alpha channels via TGA export
        rune_tex = unreal.load_asset("/Game/RanEffects/T_RanMagicCircle_Rune")
        if rune_tex:
            with tempfile.TemporaryDirectory(prefix="verify_rune_") as tga_dir:
                tga_path = os.path.join(tga_dir, "T_RanMagicCircle_Rune.tga")
                task = unreal.AssetExportTask()
                task.set_editor_property("object", rune_tex)
                task.set_editor_property("filename", tga_path)
                task.set_editor_property("automated", True)
                task.set_editor_property("prompt", False)
                task.set_editor_property("replace_identical", True)
                if hasattr(unreal, "TextureExporterTGA"):
                    task.set_editor_property("exporter", unreal.TextureExporterTGA())
                unreal.Exporter.run_asset_export_task(task)
                if not os.path.exists(tga_path):
                    unreal.AssetToolsHelpers.get_asset_tools().export_assets(
                        ["/Game/RanEffects/T_RanMagicCircle_Rune"], tga_dir
                    )
                    for root, _, files in os.walk(tga_dir):
                        for fn in files:
                            if fn.lower().endswith(".tga"):
                                tga_path = os.path.join(root, fn)
                                break
                if not os.path.exists(tga_path):
                    failures.append("R4 T_RanMagicCircle_Rune failed TGA export for channel verification")
                else:
                    with open(tga_path, "rb") as tf:
                        data = tf.read()
                    if len(data) < 18:
                        failures.append("R4 T_RanMagicCircle_Rune.tga truncated")
                    else:
                        id_len = data[0]
                        img_type = data[2]
                        bpp = data[16]
                        width = int.from_bytes(data[12:14], "little")
                        height = int.from_bytes(data[14:16], "little")
                        if bpp != 32:
                            failures.append(f"R4 T_RanMagicCircle_Rune.tga bpp={bpp} != 32 (missing alpha channel)")
                        elif img_type == 2 and len(data) >= 18 + id_len + width * height * 4:
                            px = memoryview(data)[18 + id_len : 18 + id_len + width * height * 4]
                            alphas = px[3::4]
                            reds = px[2::4]
                            min_a, max_a = min(alphas), max(alphas)
                            min_r, max_r = min(reds), max(reds)
                            unreal.log(
                                f"[Verify R4] T_RanMagicCircle_Rune.tga {width}x{height} bpp={bpp}: R=[{min_r},{max_r}] A=[{min_a},{max_a}]"
                            )
                            if max_a < 200 or min_a > 15 or max_r < 200 or min_r > 15:
                                failures.append(
                                    f"R4 T_RanMagicCircle_Rune abnormal RGB/Alpha contrast: R=[{min_r},{max_r}] A=[{min_a},{max_a}]"
                                )
                        else:
                            unreal.log(
                                f"[Verify R4] T_RanMagicCircle_Rune.tga exported {width}x{height} type={img_type} bpp={bpp}."
                            )

        # Verify R1-4 untextured NPC materials fixed (M_sc_npc_changgo, M_sc_npc_che, etc.)
        for npc_mi_path in ("/Game/RanChars/Crows/M_sc_npc_changgo", "/Game/RanChars/Crows/M_sc_npc_che"):
            mi = unreal.load_asset(npc_mi_path)
            if not mi:
                failures.append(f"R1-4 missing NPC material {npc_mi_path}")
                continue
            parent = mi.get_editor_property("parent")
            if not parent or "M_RanChar_Skel" not in str(parent.get_name()):
                failures.append(f"R1-4 {npc_mi_path} parent != M_RanChar_Skel")
            base_tex = unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(mi, "BaseColorTex")
            if not base_tex:
                failures.append(f"R1-4 {npc_mi_path} BaseColorTex is None")

        untextured_npc_mis = []
        for ad in ar.get_assets_by_path("/Game/RanChars/Crows", recursive=True):
            if str(ad.asset_class_path.asset_name) != "MaterialInstanceConstant":
                continue
            if "npc" not in str(ad.asset_name).lower():
                continue
            mi = unreal.load_asset(str(ad.package_name))
            if not mi:
                continue
            parent = mi.get_editor_property("parent")
            if parent and "PhongSurfaceMaterial" in str(parent.get_name()):
                tex_vals = mi.get_editor_property("texture_parameter_values")
                if not tex_vals or len(tex_vals) == 0:
                    untextured_npc_mis.append(str(ad.asset_name))
        if untextured_npc_mis:
            failures.append(f"R1-4 untextured PhongSurfaceMaterial NPC MIs remain: {untextured_npc_mis}")

        # Verify R3 playground MIs have SurfaceWetness == 0.0 (dry sand/dirt)
        checked_playground = 0
        for ad in ar.get_assets_by_path("/Game/Maps", recursive=True):
            if str(ad.asset_class_path.asset_name) != "MaterialInstanceConstant":
                continue
            if "playground" not in str(ad.asset_name).lower():
                continue
            mi = unreal.load_asset(str(ad.package_name))
            if not mi:
                continue
            parent = mi.get_editor_property("parent")
            if not parent or ("M_RAN_Opaque" not in str(parent.get_name()) and "M_RAN_Masked" not in str(parent.get_name())):
                continue
            checked_playground += 1
            wetness = float(unreal.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(mi, "SurfaceWetness"))
            if wetness > 0.01:
                failures.append(f"R3 playground MI {ad.asset_name} has SurfaceWetness={wetness:.2f} > 0.0")
        unreal.log(f"[Verify R3] Checked {checked_playground} playground MI_* instances (SurfaceWetness == 0.0).")

        niagara_sprite_mat = unreal.load_asset("/Game/RanEffects/M_RanNiagara_Sprite")
        if niagara_sprite_mat:
            if not niagara_sprite_mat.get_editor_property("used_with_niagara_sprites"):
                failures.append("R4 M_RanNiagara_Sprite missing used_with_niagara_sprites=True")

        opaque_mat = unreal.load_asset("/Game/Maps/RanTest/Materials/M_RAN_Opaque")
        if not opaque_mat:
            failures.append("Missing /Game/Maps/RanTest/Materials/M_RAN_Opaque")
        else:
            tex_params = set(str(t) for t in unreal.MaterialEditingLibrary.get_texture_parameter_names(opaque_mat))
            scalar_params = set(str(s) for s in unreal.MaterialEditingLibrary.get_scalar_parameter_names(opaque_mat))
            if "BaseColorTex" not in tex_params:
                failures.append("R3 M_RAN_Opaque lost BaseColorTex parameter!")
            for req_sp in ("SurfaceWetness", "NormalStrength", "BaseRoughness", "UseStoneNormal"):
                if req_sp not in scalar_params:
                    failures.append(f"R3 M_RAN_Opaque missing scalar parameter {req_sp}")

        required_effects = [
            "/Game/RanEffects/MPC_RanVisuals",
            "/Game/RanEffects/Foliage/T_RanFoliage_Alpha",
            "/Game/RanEffects/Foliage/M_RanFoliage_Wind",
            "/Game/RanEffects/Foliage/SM_RanGrassCluster_A",
            "/Game/RanEffects/Foliage/SM_RanRoadsideShrub_A",
            "/Game/RanEffects/PBR/T_RanAsphalt_N",
            "/Game/RanEffects/PBR/T_RanStone_N",
            "/Game/RanEffects/PBR/T_RanPuddleMask",
            "/Game/RanEffects/T_RanMagicCircle_Rune",
            "/Game/RanEffects/M_RanMagicCircle_Emissive",
            "/Game/RanEffects/M_RanMagicCircle_Decal",
            "/Game/RanEffects/Niagara/NS_Ran_MagicCircleSparks",
        ]
        for ap in required_effects:
            asset = unreal.load_asset(ap)
            if not asset:
                failures.append(f"R2-R4 missing baked asset: {ap}")

        mpc = unreal.load_asset("/Game/RanEffects/MPC_RanVisuals")
        if mpc:
            mpc_names = set(str(p.get_editor_property("parameter_name")) for p in mpc.get_editor_property("scalar_parameters"))
            for req_mpc in (
                "WetRoadEnabled",
                "NormalDetailStrength",
                "GrassWindStrength",
                "MagicCircleGlowIntensity",
                "QualityTier",
            ):
                if req_mpc not in mpc_names:
                    failures.append(f"MPC_RanVisuals missing scalar {req_mpc}")

    if failures:
        for err in failures:
            unreal.log_error(f"[VERIFY_R1_ASSETS FAIL] {err}")
        unreal.log_error(f"[VERIFY_R1_ASSETS] FAILED with {len(failures)} error(s).")
        raise RuntimeError(f"verify_r1_assets failed with {len(failures)} error(s)")

    unreal.log("[VERIFY_R1_ASSETS] PASS (0 failures).")
    return 0


if __name__ == "__main__":
    main()
