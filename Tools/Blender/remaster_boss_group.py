#!/usr/bin/env python3
r"""
UEZEST Milestone 2 (Step 2B) — Blender 5.2.2 LTS Hero Boss Group Remaster

Builds 3 Hero Boss SkeletalMeshes calibrated 1:1 to Saved/BlenderExports/M2/boss_group_refskels.json:
  1. SKM_CrowMxf_s_mob_boss_goldloaner_Hero  (9 bones, 2048x2048 T_Boss_Goldloaner_Body_*, LOD0 60k-120k tris)
  2. SKM_CrowMxf_s_mob_event_jokerboss_Hero  (40 bones A-pose, 2048x2048 T_Boss_Joker_{Body,Cane}_*, LOD0 60k-120k tris)
  3. SKM_Crow_mob_boss_scarface_Hero         (9 bones, 2048x2048 T_Boss_Scarface_Body_*, LOD0 60k-120k tris)

Usage:
  "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --python Tools\Blender\remaster_boss_group.py
"""

from __future__ import annotations

import json
import math
import os
import sys
from typing import Any

import bmesh
import bpy
import mathutils
import numpy as np


# ---------------------------------------------------------------------------
# Path, Scene, Texture & Normal Utilities
# ---------------------------------------------------------------------------

def resolve_project_root() -> str:
    return os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def assert_outside_content(project_root: str, path: str) -> None:
    content_dir = os.path.abspath(os.path.join(project_root, "Content"))
    target = os.path.abspath(path)
    if os.path.commonpath([target, content_dir]) == content_dir:
        raise ValueError(f"Refusing to write Blender artifact inside Content/: {target}")


def configure_ue5_scene() -> bpy.types.Scene:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01  # 1 Blender unit = 1 cm
    scene.unit_settings.length_unit = "CENTIMETERS"
    return scene


def save_rgba_png(
    name: str,
    rgba_bottom_up: np.ndarray,
    out_path: str,
    colorspace: str = "sRGB",
    has_alpha: bool = False,
) -> bpy.types.Image:
    h, w, c = rgba_bottom_up.shape
    assert c == 4
    arr = np.clip(np.rint(rgba_bottom_up * 255.0), 0.0, 255.0).astype(np.float32) / 255.0
    if not has_alpha:
        arr[..., 3] = 1.0
    img = bpy.data.images.new(name, width=w, height=h, alpha=has_alpha)
    img.colorspace_settings.name = colorspace
    img.alpha_mode = "STRAIGHT"
    img.pixels.foreach_set(np.ascontiguousarray(arr).ravel())
    img.filepath_raw = out_path
    img.file_format = "PNG"
    img.save()
    return img


def value_noise_2d(u: np.ndarray, v: np.ndarray, period: int, seed: int) -> np.ndarray:
    x = u * period
    y = v * period
    x0 = np.floor(x).astype(np.int64)
    y0 = np.floor(y).astype(np.int64)
    fx = x - x0
    fy = y - y0
    sx = fx * fx * (3.0 - 2.0 * fx)
    sy = fy * fy * (3.0 - 2.0 * fy)

    ix0 = np.mod(x0, period)
    iy0 = np.mod(y0, period)
    ix1 = np.mod(ix0 + 1, period)
    iy1 = np.mod(iy0 + 1, period)

    def h(ix: np.ndarray, iy: np.ndarray) -> np.ndarray:
        n = (ix * 374761393 + iy * 668265263 + seed * 1442695041) & 0xFFFFFFFF
        n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
        n = (n ^ (n >> 16)) & 0x00FFFFFF
        return n.astype(np.float32) / float(0x01000000)

    n00 = h(ix0, iy0)
    n10 = h(ix1, iy0)
    n01 = h(ix0, iy1)
    n11 = h(ix1, iy1)
    nx0 = n00 * (1.0 - sx) + n10 * sx
    nx1 = n01 * (1.0 - sx) + n11 * sx
    return (nx0 * (1.0 - sy) + nx1 * sy).astype(np.float32)


def fbm_2d(u: np.ndarray, v: np.ndarray, base_period: int = 8, octaves: int = 4, seed: int = 11) -> np.ndarray:
    total = np.zeros_like(u, dtype=np.float32)
    amp = 0.5
    norm = 0.0
    period = base_period
    for i in range(octaves):
        total += amp * value_noise_2d(u, v, period, seed + i * 37)
        norm += amp
        amp *= 0.5
        period *= 2
    return total / max(norm, 1e-6)


def smoothstep(e0: float, e1: float, x: np.ndarray) -> np.ndarray:
    denom = e1 - e0
    if abs(denom) < 1e-6:
        denom = 1e-6 if denom >= 0.0 else -1e-6
    t = np.clip((x - e0) / denom, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def height_to_directx_normal(height: np.ndarray, strength: float = 4.0) -> np.ndarray:
    hl = np.roll(height, 1, axis=1)
    hr = np.roll(height, -1, axis=1)
    hd = np.roll(height, 1, axis=0)
    hu = np.roll(height, -1, axis=0)
    dx = (hl - hr) * strength
    dy = (hu - hd) * strength  # DirectX -Y
    dz = np.ones_like(height, dtype=np.float32)
    inv_len = 1.0 / np.sqrt(dx * dx + dy * dy + dz * dz + 1e-8)
    out = np.empty((height.shape[0], height.shape[1], 4), dtype=np.float32)
    out[..., 0] = np.clip((dx * inv_len) * 0.5 + 0.5, 0.0, 1.0)
    out[..., 1] = np.clip((dy * inv_len) * 0.5 + 0.5, 0.0, 1.0)
    out[..., 2] = np.clip((dz * inv_len) * 0.5 + 0.5, 0.0, 1.0)
    out[..., 3] = 1.0
    return out


def make_pbr_mat(name: str, bc_path: str, n_path: str, orm_path: str) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")

    t_bc = nt.nodes.new("ShaderNodeTexImage")
    t_bc.image = bpy.data.images.load(bc_path, check_existing=True)
    t_bc.image.colorspace_settings.name = "sRGB"
    t_bc.location = (-520, 260)

    t_orm = nt.nodes.new("ShaderNodeTexImage")
    t_orm.image = bpy.data.images.load(orm_path, check_existing=True)
    t_orm.image.colorspace_settings.name = "Non-Color"
    t_orm.location = (-520, -40)

    sep = nt.nodes.new("ShaderNodeSeparateColor")
    sep.location = (-250, -40)

    t_n = nt.nodes.new("ShaderNodeTexImage")
    t_n.image = bpy.data.images.load(n_path, check_existing=True)
    t_n.image.colorspace_settings.name = "Non-Color"
    t_n.location = (-520, -340)

    nmap = nt.nodes.new("ShaderNodeNormalMap")
    nmap.location = (-250, -340)

    nt.links.new(t_bc.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(t_orm.outputs["Color"], sep.inputs["Color"])
    nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
    nt.links.new(t_n.outputs["Color"], nmap.inputs["Color"])
    nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


# ---------------------------------------------------------------------------
# 1. 2048x2048 PBR Texture Atlases (Under 4K Cap)
# ---------------------------------------------------------------------------

def generate_boss_atlas_2k(
    out_dir: str,
    tex_stem: str,
    seed_base: int,
    mode: str,
) -> tuple[str, str, str]:
    """
    2048x2048 UV Atlas (u, v in [0, 1], bottom-up):
      - v in [0.64..1.00]: Skin / Mask / Scarred Face (u<0.5) & Glowing Eyes/Gems (u>=0.5)
      - v in [0.30..0.64]: Primary Armor / Coat / Motley Cloth
      - v in [0.00..0.30]: Trimmed Metal / Gold / Studs / Leather Boots
    """
    sz = 2048
    lin = (np.arange(sz, dtype=np.float32) + 0.5) / sz
    uu, vv = np.meshgrid(lin, lin)

    fine = fbm_2d(uu, vv, base_period=48, octaves=4, seed=seed_base + 1)
    mid = fbm_2d(uu, vv, base_period=12, octaves=4, seed=seed_base + 2)
    pores = fbm_2d(uu, vv, base_period=96, octaves=3, seed=seed_base + 3)

    bc = np.zeros((sz, sz, 4), dtype=np.float32)
    bc[..., 3] = 1.0
    h = np.full((sz, sz), 0.5, dtype=np.float32)
    ao = np.ones((sz, sz), dtype=np.float32)
    rough = np.full((sz, sz), 0.45, dtype=np.float32)
    metal = np.zeros((sz, sz), dtype=np.float32)

    # --- Top Band: Face / Mask / Eyes (v >= 0.64) ---
    top_skin = (vv >= 0.64) & (uu < 0.50)
    top_gem = (vv >= 0.64) & (uu >= 0.50)

    if mode == "goldloaner":
        # Gilded golden war-mask & dark obsidian visor skin
        brushed = fbm_2d(uu * 2.0, vv * 0.5, base_period=28, octaves=3, seed=seed_base + 10)
        bc[..., 0] = np.where(top_skin, 0.85 + 0.10 * brushed, bc[..., 0])
        bc[..., 1] = np.where(top_skin, 0.64 + 0.08 * brushed, bc[..., 1])
        bc[..., 2] = np.where(top_skin, 0.18 + 0.04 * brushed, bc[..., 2])
        h = np.where(top_skin, 0.54 + 0.06 * brushed, h)
        rough = np.where(top_skin, 0.22 + 0.05 * fine, rough)
        metal = np.where(top_skin, 0.94, metal)
        eye_rgb = (1.0, 0.55, 0.08)
    elif mode == "joker":
        # Porcelain white mask with crimson-violet harlequin diamond eye-paint & grin
        cheek_paint = np.exp(-((((uu - 0.25) / 0.16) ** 2) + (((vv - 0.80) / 0.06) ** 2)))
        bc[..., 0] = np.where(top_skin, 0.88 - 0.14 * cheek_paint + 0.04 * fine, bc[..., 0])
        bc[..., 1] = np.where(top_skin, 0.86 - 0.68 * cheek_paint + 0.04 * fine, bc[..., 1])
        bc[..., 2] = np.where(top_skin, 0.88 - 0.45 * cheek_paint + 0.04 * fine, bc[..., 2])
        h = np.where(top_skin, 0.52 + 0.04 * pores, h)
        rough = np.where(top_skin, 0.34 + 0.08 * fine, rough)
        metal = np.where(top_skin, 0.04, metal)
        eye_rgb = (0.15, 0.96, 0.42)
    else:  # scarface
        # Battle-hardened warm bronze-olive skin with deep diagonal crimson scars
        scar1 = np.exp(-((((uu - 0.18) * 1.4 + (vv - 0.82) * 2.2) / 0.032) ** 2))
        scar2 = np.exp(-((((uu - 0.30) * 1.8 - (vv - 0.78) * 2.0) / 0.025) ** 2))
        scar = np.clip(scar1 + scar2, 0.0, 1.0)
        bc[..., 0] = np.where(top_skin, np.clip(0.56 + 0.07 * mid + 0.16 * scar, 0.0, 1.0), bc[..., 0])
        bc[..., 1] = np.where(top_skin, np.clip(0.38 + 0.05 * mid - 0.22 * scar, 0.0, 1.0), bc[..., 1])
        bc[..., 2] = np.where(top_skin, np.clip(0.30 + 0.04 * mid - 0.16 * scar, 0.0, 1.0), bc[..., 2])
        h = np.where(top_skin, 0.52 + 0.04 * pores - 0.26 * scar, h)
        ao = np.where(top_skin, 0.90 - 0.35 * scar, ao)
        rough = np.where(top_skin, 0.46 - 0.06 * scar + 0.06 * fine, rough)
        metal = np.where(top_skin, 0.0, metal)
        eye_rgb = (0.98, 0.26, 0.10)

    # Eyes / Gems / Molten Core (top_gem)
    gu = (uu - 0.75) / 0.25
    gv = (vv - 0.82) / 0.18
    glow = np.exp(-((gu * gu + gv * gv) / 0.45))
    bc[..., 0] = np.where(top_gem, np.clip(eye_rgb[0] * (0.72 + 0.42 * glow), 0.0, 1.0), bc[..., 0])
    bc[..., 1] = np.where(top_gem, np.clip(eye_rgb[1] * (0.72 + 0.42 * glow), 0.0, 1.0), bc[..., 1])
    bc[..., 2] = np.where(top_gem, np.clip(eye_rgb[2] * (0.72 + 0.42 * glow), 0.0, 1.0), bc[..., 2])
    h = np.where(top_gem, 0.62 + 0.12 * glow, h)
    rough = np.where(top_gem, 0.08 + 0.04 * fine, rough)
    metal = np.where(top_gem, 0.10, metal)

    # --- Middle Band: Primary Coat / Armor / Motley (0.30 <= v < 0.64) ---
    mid_band = (vv >= 0.30) & (vv < 0.64)
    if mode == "goldloaner":
        # Obsidian imperial armor with crisp brushed-gold geometric trim bands & subtle hammered steel
        band1 = np.exp(-((((vv - 0.30) / 0.34 - 0.12) / 0.018) ** 2)) + np.exp(-((((vv - 0.30) / 0.34 - 0.88) / 0.018) ** 2))
        band2 = np.exp(-((((vv - 0.30) / 0.34 - 0.50) / 0.014) ** 2)) * smoothstep(0.35, 0.65, np.abs(uu - 0.5))
        vein = np.clip(np.maximum(band1, band2), 0.0, 1.0)
        bc[..., 0] = np.where(mid_band, 0.11 + 0.78 * vein + 0.04 * fine, bc[..., 0])
        bc[..., 1] = np.where(mid_band, 0.10 + 0.56 * vein + 0.04 * fine, bc[..., 1])
        bc[..., 2] = np.where(mid_band, 0.13 + 0.08 * vein + 0.04 * fine, bc[..., 2])
        h = np.where(mid_band, 0.48 + 0.18 * vein + 0.03 * fine, h)
        ao = np.where(mid_band, 0.82 + 0.14 * vein, ao)
        rough = np.where(mid_band, np.clip(0.24 - 0.06 * vein + 0.04 * fine, 0.16, 0.34), rough)
        metal = np.where(mid_band, 0.90 + 0.06 * vein, metal)
    elif mode == "joker":
        # Crimson & deep midnight-violet harlequin diamond velvet with gold piping
        du = np.mod((uu + vv * 0.85) * 10.0, 1.0) - 0.5
        dv = np.mod((uu - vv * 0.85) * 10.0, 1.0) - 0.5
        diam = ((du * dv) > 0.0).astype(np.float32)
        seam = np.exp(-((np.minimum(np.abs(du), np.abs(dv)) / 0.03) ** 2))
        r_m = np.where(diam > 0.5, 0.52, 0.10) * (1.0 - seam) + 0.88 * seam
        g_m = np.where(diam > 0.5, 0.05, 0.07) * (1.0 - seam) + 0.68 * seam
        b_m = np.where(diam > 0.5, 0.16, 0.26) * (1.0 - seam) + 0.20 * seam
        bc[..., 0] = np.where(mid_band, r_m + 0.05 * fine, bc[..., 0])
        bc[..., 1] = np.where(mid_band, g_m + 0.03 * fine, bc[..., 1])
        bc[..., 2] = np.where(mid_band, b_m + 0.05 * fine, bc[..., 2])
        h = np.where(mid_band, 0.50 + 0.08 * seam + 0.04 * fine, h)
        ao = np.where(mid_band, 0.86 - 0.18 * seam, ao)
        rough = np.where(mid_band, np.where(seam > 0.4, 0.24, 0.62 + 0.08 * fine), rough)
        metal = np.where(mid_band, np.where(seam > 0.4, 0.92, 0.02), metal)
    else:  # scarface
        # Heavy pebbled obsidian-leather brawler trenchcoat + brass rivet grid
        pebble = fbm_2d(uu, vv, base_period=72, octaves=3, seed=seed_base + 22)
        bc[..., 0] = np.where(mid_band, 0.09 + 0.06 * pebble + 0.03 * mid, bc[..., 0])
        bc[..., 1] = np.where(mid_band, 0.075 + 0.045 * pebble + 0.025 * mid, bc[..., 1])
        bc[..., 2] = np.where(mid_band, 0.08 + 0.04 * pebble + 0.025 * mid, bc[..., 2])
        h = np.where(mid_band, 0.48 + 0.10 * pebble, h)
        ao = np.where(mid_band, 0.80 + 0.18 * pebble, ao)
        rough = np.where(mid_band, 0.42 + 0.10 * fine, rough)
        metal = np.where(mid_band, 0.04, metal)

    # --- Bottom Band: Trim Gold / Steel / Boots / Belt (v < 0.30) ---
    bot_band = vv < 0.30
    bot_gold = bot_band & (uu >= 0.50)
    bot_dark = bot_band & (uu < 0.50)

    brush_g = fbm_2d(uu * 4.0, vv * 0.8, base_period=32, octaves=3, seed=seed_base + 30)
    grv = np.exp(-(((vv - 0.15) / 0.012) ** 2))
    if mode == "scarface":
        t_rgb = (0.76, 0.68, 0.46)  # Antique tarnished brass/steel chains & knuckles
    else:
        t_rgb = (0.92, 0.70, 0.22)  # Brushed 24k gold

    bc[..., 0] = np.where(bot_gold, t_rgb[0] * (0.92 + 0.14 * brush_g) - 0.08 * grv, bc[..., 0])
    bc[..., 1] = np.where(bot_gold, t_rgb[1] * (0.92 + 0.14 * brush_g) - 0.08 * grv, bc[..., 1])
    bc[..., 2] = np.where(bot_gold, t_rgb[2] * (0.92 + 0.14 * brush_g) - 0.04 * grv, bc[..., 2])
    h = np.where(bot_gold, 0.58 - 0.10 * grv + 0.02 * brush_g, h)
    ao = np.where(bot_gold, 0.92 - 0.20 * grv, ao)
    rough = np.where(bot_gold, np.clip(0.18 + 0.05 * brush_g + 0.04 * grv, 0.15, 0.28), rough)
    metal = np.where(bot_gold, 0.95, metal)

    # Dark gunmetal / armored leather boots
    bc[..., 0] = np.where(bot_dark, 0.11 + 0.05 * fine, bc[..., 0])
    bc[..., 1] = np.where(bot_dark, 0.11 + 0.05 * fine, bc[..., 1])
    bc[..., 2] = np.where(bot_dark, 0.13 + 0.06 * fine, bc[..., 2])
    h = np.where(bot_dark, 0.48 + 0.08 * fine, h)
    ao = np.where(bot_dark, 0.76 + 0.20 * mid, ao)
    rough = np.where(bot_dark, 0.36 + 0.08 * fine, rough)
    metal = np.where(bot_dark, 0.35 if mode != "goldloaner" else 0.85, metal)

    bc_p = os.path.join(out_dir, f"{tex_stem}_BC.png")
    n_p = os.path.join(out_dir, f"{tex_stem}_N.png")
    orm_p = os.path.join(out_dir, f"{tex_stem}_ORM.png")

    save_rgba_png(f"{tex_stem}_BC", bc, bc_p, colorspace="sRGB", has_alpha=False)
    save_rgba_png(f"{tex_stem}_N", height_to_directx_normal(h, strength=4.2), n_p, colorspace="Non-Color", has_alpha=False)

    orm = np.empty((sz, sz, 4), dtype=np.float32)
    orm[..., 0] = np.clip(ao, 0.0, 1.0)
    orm[..., 1] = np.clip(rough, 0.0, 1.0)
    orm[..., 2] = np.clip(metal, 0.0, 1.0)
    orm[..., 3] = 1.0
    save_rgba_png(f"{tex_stem}_ORM", orm, orm_p, colorspace="Non-Color", has_alpha=False)
    return bc_p, n_p, orm_p


# ---------------------------------------------------------------------------
# 2. Exact RefSkeleton Builder & Binary FBX 1:1 Patch / Verifier
# ---------------------------------------------------------------------------

def compute_ref_blender_transforms(bones_json: list[dict[str, Any]]) -> list[dict[str, Any]]:
    out: list[dict[str, Any]] = []
    for idx, b in enumerate(bones_json):
        lx, ly, lz = b["location"]
        qx, qy, qz, qw = b["rotation_xyzw"]
        sx, sy, sz = b["scale"]
        parent_idx = int(b["parent_index"])

        t_fbx = mathutils.Vector((lx, -ly, lz))
        q_fbx = mathutils.Quaternion((qw, -qx, qy, -qz)).normalized()
        r_fbx_deg = tuple(math.degrees(a) for a in q_fbx.to_euler("XYZ"))
        s_fbx = mathutils.Vector((sx, sy, sz))

        loc_mat = (
            mathutils.Matrix.Translation(t_fbx)
            @ q_fbx.to_matrix().to_4x4()
            @ mathutils.Matrix.Diagonal((sx, sy, sz, 1.0))
        )
        world_mat = loc_mat if parent_idx < 0 else out[parent_idx]["world_bl"] @ loc_mat
        out.append(
            {
                "index": idx,
                "name": b["name"],
                "parent_index": parent_idx,
                "parent_name": None if parent_idx < 0 else bones_json[parent_idx]["name"],
                "location_ue": tuple(b["location"]),
                "rotation_xyzw_ue": tuple(b["rotation_xyzw"]),
                "scale_ue": tuple(b["scale"]),
                "t_fbx": tuple(t_fbx),
                "r_fbx_deg": r_fbx_deg,
                "s_fbx": tuple(s_fbx),
                "loc_bl": loc_mat,
                "world_bl": world_mat,
            }
        )
    return out


def create_armature_from_ref(arm_name: str, ref_transforms: list[dict[str, Any]]) -> bpy.types.Object:
    arm_data = bpy.data.armatures.new(arm_name)
    arm_obj = bpy.data.objects.new(f"{arm_name}_Armature", arm_data)
    bpy.context.scene.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")

    edit_bones: dict[str, bpy.types.EditBone] = {}
    for idx, binfo in enumerate(ref_transforms):
        eb = arm_data.edit_bones.new(binfo["name"])
        head = binfo["world_bl"].to_translation()
        children = [c for c in ref_transforms if c["parent_index"] == idx]
        tail = None
        for ch in children:
            diff = ch["world_bl"].to_translation() - head
            if diff.length >= 2.0:
                tail = head + diff
                break
        if tail is None:
            x_axis = binfo["world_bl"].to_3x3() @ mathutils.Vector((1.0, 0.0, 0.0))
            tail = head + (x_axis.normalized() * 6.0 if x_axis.length > 1e-6 else mathutils.Vector((0.0, 0.0, 6.0)))
        eb.head = head
        eb.tail = tail
        if (eb.tail - eb.head).length < 0.5:
            eb.tail = eb.head + mathutils.Vector((0.0, 0.0, 4.0))
        pname = binfo["parent_name"]
        if pname and pname in edit_bones:
            eb.parent = edit_bones[pname]
            eb.use_connect = False
        edit_bones[binfo["name"]] = eb

    bpy.ops.object.mode_set(mode="OBJECT")
    assert len(arm_data.bones) == len(ref_transforms)
    return arm_obj


def _fbx_elem_to_wrapper(elem, wrapper_cls, data_types_mod):
    w = wrapper_cls(elem.id)
    for val, tcode in zip(elem.props, elem.props_type):
        if tcode == data_types_mod.BOOL:
            w.add_bool(bool(val))
        elif tcode == data_types_mod.CHAR:
            w.add_char(val)
        elif tcode == data_types_mod.INT8:
            w.add_int8(int(val))
        elif tcode == data_types_mod.INT16:
            w.add_int16(int(val))
        elif tcode == data_types_mod.INT32:
            w.add_int32(int(val))
        elif tcode == data_types_mod.INT64:
            w.add_int64(int(val))
        elif tcode == data_types_mod.FLOAT32:
            w.add_float32(float(val))
        elif tcode == data_types_mod.FLOAT64:
            w.add_float64(float(val))
        elif tcode == data_types_mod.BYTES:
            w.add_bytes(val)
        elif tcode == data_types_mod.STRING:
            w.add_string(val)
        elif tcode == data_types_mod.INT32_ARRAY:
            w.add_int32_array(val)
        elif tcode == data_types_mod.INT64_ARRAY:
            w.add_int64_array(val)
        elif tcode == data_types_mod.FLOAT32_ARRAY:
            w.add_float32_array(val)
        elif tcode == data_types_mod.FLOAT64_ARRAY:
            w.add_float64_array(val)
        elif tcode == data_types_mod.BOOL_ARRAY:
            w.add_bool_array(val)
        elif tcode == data_types_mod.BYTE_ARRAY:
            w.add_byte_array(val)
        else:
            raise ValueError(f"Unsupported FBX prop type code: {tcode}")
    for child in elem.elems:
        w.elems.append(_fbx_elem_to_wrapper(child, wrapper_cls, data_types_mod))
    return w


def patch_fbx_to_exact_ref(fbx_path: str, arm_name: str, ref_transforms: list[dict[str, Any]]) -> None:
    addons_core = os.path.join(os.path.dirname(bpy.utils.resource_path("LOCAL")), "scripts", "addons_core")
    if addons_core not in sys.path:
        sys.path.insert(0, addons_core)
    from io_scene_fbx import data_types, encode_bin, fbx_utils, parse_fbx

    root, fbx_version = parse_fbx.parse(fbx_path)
    fbx_elem = parse_fbx.FBXElem

    def find_children(e, tag: bytes):
        return [c for c in e.elems if c.id == tag]

    objs_elem = find_children(root, b"Objects")[0]
    conns_elem = find_children(root, b"Connections")[0]
    bone_names = {b["name"] for b in ref_transforms}

    model_id_by_name: dict[str, int] = {}
    model_elem_by_id: dict[int, Any] = {}
    arm_id: int | None = None
    mesh_id: int | None = None
    pose_elem = None
    cluster_by_id: dict[int, Any] = {}

    for obj in objs_elem.elems:
        if obj.id == b"Model":
            mname = obj.props[1].split(b"\x00")[0].decode("utf-8", "ignore")
            mid = int(obj.props[0])
            model_elem_by_id[mid] = obj
            if mname in bone_names and obj.props[2] == b"LimbNode":
                model_id_by_name[mname] = mid
            elif mname == arm_name and obj.props[2] == b"Null":
                arm_id = mid
            elif obj.props[2] == b"Mesh":
                mesh_id = mid
        elif obj.id == b"Pose":
            pose_elem = obj
        elif obj.id == b"Deformer" and obj.props[2] == b"Cluster":
            cluster_by_id[int(obj.props[0])] = obj

    assert len(model_id_by_name) == len(ref_transforms), f"Expected {len(ref_transforms)} bones, found {len(model_id_by_name)}"
    assert arm_id is not None and mesh_id is not None and pose_elem is not None

    cluster_for_bone_id: dict[int, int] = {}
    for c in conns_elem.elems:
        if c.id == b"C" and len(c.props) >= 3 and c.props[0] == b"OO":
            ch, pa = int(c.props[1]), int(c.props[2])
            if pa in cluster_by_id and ch in model_elem_by_id:
                cluster_for_bone_id[ch] = pa

    pose_nodes_by_id: dict[int, Any] = {}
    for pn in find_children(pose_elem, b"PoseNode"):
        nid = int(find_children(pn, b"Node")[0].props[0])
        pose_nodes_by_id[nid] = pn

    def array_to_mat4(arr) -> mathutils.Matrix:
        return mathutils.Matrix((arr[0:4], arr[4:8], arr[8:12], arr[12:16])).transposed()

    m_arm = array_to_mat4(find_children(pose_nodes_by_id[arm_id], b"Matrix")[0].props[0])
    m_mesh = array_to_mat4(find_children(pose_nodes_by_id[mesh_id], b"Matrix")[0].props[0])
    m_arm_arr = list(fbx_utils.matrix4_to_array(m_arm))

    for binfo in ref_transforms:
        mid = model_id_by_name[binfo["name"]]
        model_obj = model_elem_by_id[mid]

        p70 = find_children(model_obj, b"Properties70")[0]
        filtered_props = [
            p for p in p70.elems
            if not (p.id == b"P" and p.props and p.props[0] in (b"Lcl Translation", b"Lcl Rotation", b"Lcl Scaling", b"PreRotation", b"PostRotation"))
        ]
        new_trs = [
            fbx_elem(b"P", [b"Lcl Translation", b"Lcl Translation", b"", b"A", *binfo["t_fbx"]], bytearray(b"SSSSDDD"), []),
            fbx_elem(b"P", [b"Lcl Rotation", b"Lcl Rotation", b"", b"A", *binfo["r_fbx_deg"]], bytearray(b"SSSSDDD"), []),
            fbx_elem(b"P", [b"Lcl Scaling", b"Lcl Scaling", b"", b"A", *binfo["s_fbx"]], bytearray(b"SSSSDDD"), []),
        ]
        p70.elems[:] = new_trs + filtered_props

        w_fbx = m_arm @ binfo["world_bl"]
        w_fbx_arr = list(fbx_utils.matrix4_to_array(w_fbx))
        if mid in pose_nodes_by_id:
            find_children(pose_nodes_by_id[mid], b"Matrix")[0].props[0] = w_fbx_arr

        cid = cluster_for_bone_id.get(mid)
        if cid is not None:
            cl = cluster_by_id[cid]
            tr_arr = list(fbx_utils.matrix4_to_array(w_fbx.inverted_safe() @ m_mesh))
            find_children(cl, b"Transform")[0].props[0] = tr_arr
            find_children(cl, b"TransformLink")[0].props[0] = w_fbx_arr
            for assoc in find_children(cl, b"TransformAssociateModel"):
                assoc.props[0] = m_arm_arr

    wrapped = _fbx_elem_to_wrapper(root, encode_bin.FBXElem, data_types)
    encode_bin.write(fbx_path, wrapped, fbx_version)


def verify_fbx_matches_ref(fbx_path: str, arm_name: str, ref_transforms: list[dict[str, Any]]) -> None:
    addons_core = os.path.join(os.path.dirname(bpy.utils.resource_path("LOCAL")), "scripts", "addons_core")
    if addons_core not in sys.path:
        sys.path.insert(0, addons_core)
    from io_scene_fbx import parse_fbx

    root, _ = parse_fbx.parse(fbx_path)
    objs = [e for e in root.elems if e.id == b"Objects"][0]
    conns = [e for e in root.elems if e.id == b"Connections"][0]

    models: dict[str, dict[str, list[float]]] = {}
    model_id_by_name: dict[str, int] = {}
    arm_id: int | None = None
    mesh_id: int | None = None
    pose_elem = None
    clusters_by_id: dict[int, Any] = {}

    for obj in objs.elems:
        if obj.id == b"Model":
            name = obj.props[1].split(b"\x00")[0].decode("utf-8", "ignore")
            mid = int(obj.props[0])
            if obj.props[2] == b"LimbNode":
                model_id_by_name[name] = mid
                p70 = [c for c in obj.elems if c.id == b"Properties70"][0]
                models[name] = {p.props[0].decode(): list(p.props[4:]) for p in p70.elems if p.id == b"P"}
            elif name == arm_name and obj.props[2] == b"Null":
                arm_id = mid
            elif obj.props[2] == b"Mesh":
                mesh_id = mid
        elif obj.id == b"Pose":
            pose_elem = obj
        elif obj.id == b"Deformer" and obj.props[2] == b"Cluster":
            clusters_by_id[int(obj.props[0])] = obj

    pose_mats: dict[int, mathutils.Matrix] = {}
    for pn in [c for c in pose_elem.elems if c.id == b"PoseNode"]:
        nid = int([c for c in pn.elems if c.id == b"Node"][0].props[0])
        arr = [c for c in pn.elems if c.id == b"Matrix"][0].props[0]
        pose_mats[nid] = mathutils.Matrix((arr[0:4], arr[4:8], arr[8:12], arr[12:16])).transposed()

    cluster_for_bone_id: dict[int, int] = {}
    for c in conns.elems:
        if c.id == b"C" and len(c.props) >= 3 and c.props[0] == b"OO":
            ch, pa = int(c.props[1]), int(c.props[2])
            if pa in clusters_by_id and ch in model_id_by_name.values():
                cluster_for_bone_id[ch] = pa

    m_arm = pose_mats[arm_id]
    m_mesh = pose_mats[mesh_id]

    max_loc_err = 0.0
    max_rot_err = 0.0
    max_scl_err = 0.0
    max_pose_err = 0.0
    max_cl_err = 0.0

    for binfo in ref_transforms:
        bname = binfo["name"]
        props = models[bname]
        t, r, s = props["Lcl Translation"], props["Lcl Rotation"], props["Lcl Scaling"]

        loc_err = (mathutils.Vector((t[0], -t[1], t[2])) - mathutils.Vector(binfo["location_ue"])).length
        q_fbx = mathutils.Euler((math.radians(r[0]), math.radians(r[1]), math.radians(r[2])), "XYZ").to_quaternion()
        q_pred = mathutils.Quaternion((q_fbx.w, -q_fbx.x, q_fbx.y, -q_fbx.z)).normalized()
        ux, uy, uz, uw = binfo["rotation_xyzw_ue"]
        q_ue = mathutils.Quaternion((uw, ux, uy, uz)).normalized()
        rot_err = 1.0 - min(1.0, abs(q_pred.dot(q_ue)))
        scl_err = (mathutils.Vector(s) - mathutils.Vector(binfo["scale_ue"])).length

        mid = model_id_by_name[bname]
        w_fbx_expected = m_arm @ binfo["world_bl"]
        pose_diff = sum(abs(pose_mats[mid][row][col] - w_fbx_expected[row][col]) for row in range(4) for col in range(4))
        max_pose_err = max(max_pose_err, pose_diff)

        if mid in cluster_for_bone_id:
            cl = clusters_by_id[cluster_for_bone_id[mid]]
            tr_arr = [c for c in cl.elems if c.id == b"Transform"][0].props[0]
            tl_arr = [c for c in cl.elems if c.id == b"TransformLink"][0].props[0]
            tr_mat = mathutils.Matrix((tr_arr[0:4], tr_arr[4:8], tr_arr[8:12], tr_arr[12:16])).transposed()
            tl_mat = mathutils.Matrix((tl_arr[0:4], tl_arr[4:8], tl_arr[8:12], tl_arr[12:16])).transposed()
            prod = tl_mat @ tr_mat
            cl_diff = sum(abs(prod[row][col] - m_mesh[row][col]) for row in range(4) for col in range(4))
            max_cl_err = max(max_cl_err, cl_diff)

        max_loc_err = max(max_loc_err, loc_err)
        max_rot_err = max(max_rot_err, rot_err)
        max_scl_err = max(max_scl_err, scl_err)

    print(
        f"[M2 VerifyFBX] {os.path.basename(fbx_path)}: {len(ref_transforms)}/{len(ref_transforms)} bones verified: "
        f"max_loc_err={max_loc_err:.3e} cm, max_rot_err={max_rot_err:.3e}, "
        f"max_scl_err={max_scl_err:.3e}, max_pose_err={max_pose_err:.3e}, max_cl_err={max_cl_err:.3e}"
    )
    assert max_loc_err < 1e-4
    assert max_rot_err < 1e-6
    assert max_scl_err < 1e-5
    assert max_pose_err < 1e-3
    assert max_cl_err < 1e-3


# ---------------------------------------------------------------------------
# 3. Sculpted High-Detail Boss Mesh Builder Helper
# ---------------------------------------------------------------------------

class RiggedMeshBuilder:
    def __init__(self, ref_transforms: list[dict[str, Any]], fallback_bone: str) -> None:
        self.bm = bmesh.new()
        self.uv_layer = self.bm.loops.layers.uv.new("UVMap")
        self.deform_layer = self.bm.verts.layers.deform.new("SkinWeights")
        self.bone_to_idx: dict[str, int] = {b["name"]: b["index"] for b in ref_transforms}
        self.fallback_bone = fallback_bone

    def add_vert(self, pos: tuple[float, float, float] | mathutils.Vector, weights: dict[str, float]) -> bmesh.types.BMVert:
        v = self.bm.verts.new(pos)
        items = sorted(((b, w) for b, w in weights.items() if w > 1e-4 and b in self.bone_to_idx), key=lambda x: -x[1])[:4]
        if not items:
            v[self.deform_layer][self.bone_to_idx[self.fallback_bone]] = 1.0
        else:
            s = sum(w for _, w in items) or 1.0
            for b, w in items:
                v[self.deform_layer][self.bone_to_idx[b]] = w / s
        return v

    def add_quad(self, v0, v1, v2, v3, uvs, mat_idx: int) -> None:
        try:
            f = self.bm.faces.new((v0, v1, v2, v3))
        except ValueError:
            return
        f.smooth = True
        f.material_index = mat_idx
        for loop, uv in zip(f.loops, uvs):
            loop[self.uv_layer].uv = uv

    def add_tri(self, v0, v1, v2, uvs, mat_idx: int) -> None:
        try:
            f = self.bm.faces.new((v0, v1, v2))
        except ValueError:
            return
        f.smooth = True
        f.material_index = mat_idx
        for loop, uv in zip(f.loops, uvs):
            loop[self.uv_layer].uv = uv

    def loft_tube(
        self,
        rings_with_w: list[tuple[list[mathutils.Vector], dict[str, float]]],
        u_range: tuple[float, float],
        v_range: tuple[float, float],
        mat_idx: int,
        cap_start: bool = True,
        cap_end: bool = True,
    ) -> None:
        n_rings = len(rings_with_w)
        n_pts = len(rings_with_w[0][0])
        v_rings: list[list[bmesh.types.BMVert]] = []
        for pts, w in rings_with_w:
            v_rings.append([self.add_vert(p, w) for p in pts])

        u0, u1 = u_range
        v0, v1 = v_range
        for i in range(n_rings - 1):
            va = v0 + (v1 - v0) * (i / max(n_rings - 1, 1))
            vb = v0 + (v1 - v0) * ((i + 1) / max(n_rings - 1, 1))
            for j in range(n_pts):
                jn = (j + 1) % n_pts
                ua = u0 + (u1 - u0) * (j / n_pts)
                ub = u0 + (u1 - u0) * ((j + 1) / n_pts)
                self.add_quad(
                    v_rings[i][j], v_rings[i][jn], v_rings[i + 1][jn], v_rings[i + 1][j],
                    ((ua, va), (ub, va), (ub, vb), (ua, vb)), mat_idx,
                )

        if cap_start:
            pts0, w0 = rings_with_w[0]
            c_pos = sum(pts0, mathutils.Vector((0.0, 0.0, 0.0))) / n_pts
            cv = self.add_vert(c_pos, w0)
            um = 0.5 * (u0 + u1)
            for j in range(n_pts):
                jn = (j + 1) % n_pts
                self.add_tri(cv, v_rings[0][jn], v_rings[0][j], ((um, v0), (u1, v0), (u0, v0)), mat_idx)

        if cap_end:
            pts1, w1 = rings_with_w[-1]
            c_pos = sum(pts1, mathutils.Vector((0.0, 0.0, 0.0))) / n_pts
            cv = self.add_vert(c_pos, w1)
            um = 0.5 * (u0 + u1)
            for j in range(n_pts):
                jn = (j + 1) % n_pts
                self.add_tri(cv, v_rings[-1][j], v_rings[-1][jn], ((um, v1), (u0, v1), (u1, v1)), mat_idx)

    def add_sphere(
        self,
        center: tuple[float, float, float] | mathutils.Vector,
        radii: tuple[float, float, float],
        weights: dict[str, float],
        u_range: tuple[float, float],
        v_range: tuple[float, float],
        mat_idx: int,
        n_u: int = 20,
        n_v: int = 12,
    ) -> None:
        cx, cy, cz = center
        rx, ry, rz = radii
        rings = []
        for iv in range(1, n_v):
            phi = (iv / n_v) * math.pi
            sp, cp = math.sin(phi), math.cos(phi)
            ring = [
                mathutils.Vector((cx + math.cos((iu / n_u) * 2.0 * math.pi) * sp * rx,
                                  cy + math.sin((iu / n_u) * 2.0 * math.pi) * sp * ry,
                                  cz + cp * rz))
                for iu in range(n_u)
            ]
            rings.append((ring, weights))
        self.loft_tube(rings, u_range, v_range, mat_idx, cap_start=True, cap_end=True)

    def add_limb_chain(
        self,
        nodes: list[tuple[mathutils.Vector, float, float, dict[str, float]]],
        u_range: tuple[float, float],
        v_range: tuple[float, float],
        mat_idx: int,
        n_seg: int = 20,
        steps_per_span: int = 6,
    ) -> None:
        """Lofts a smooth multi-joint cylindrical/elliptical limb along exact 3D points."""
        rings = []
        for idx in range(len(nodes) - 1):
            p0, rx0, ry0, w0 = nodes[idx]
            p1, rx1, ry1, w1 = nodes[idx + 1]
            tangent = (p1 - p0).normalized()
            up_ref = mathutils.Vector((0.0, -1.0, 0.0)) if abs(tangent.y) < 0.85 else mathutils.Vector((0.0, 0.0, 1.0))
            u_ax = tangent.cross(up_ref).normalized()
            v_ax = u_ax.cross(tangent).normalized()

            k_start = 0 if idx == 0 else 1
            for k in range(k_start, steps_per_span + 1):
                t = k / steps_per_span
                pt = p0.lerp(p1, t)
                rx = rx0 + (rx1 - rx0) * t
                ry = ry0 + (ry1 - ry0) * t
                # Blend weights cleanly around joints
                w_mix: dict[str, float] = {}
                for bk, bv in w0.items():
                    w_mix[bk] = w_mix.get(bk, 0.0) + bv * (1.0 - t)
                for bk, bv in w1.items():
                    w_mix[bk] = w_mix.get(bk, 0.0) + bv * t
                ring = [
                    pt + u_ax * (math.cos((ip / n_seg) * 2.0 * math.pi) * rx) + v_ax * (math.sin((ip / n_seg) * 2.0 * math.pi) * ry)
                    for ip in range(n_seg)
                ]
                rings.append((ring, w_mix))
        self.loft_tube(rings, u_range, v_range, mat_idx, cap_start=True, cap_end=True)


def finalize_boss_mesh(
    b: RiggedMeshBuilder,
    mesh_name: str,
    obj_name: str,
    arm_obj: bpy.types.Object,
    ref_transforms: list[dict[str, Any]],
    materials: list[bpy.types.Material],
) -> tuple[bpy.types.Object, int]:
    bmesh.ops.recalc_face_normals(b.bm, faces=b.bm.faces[:])
    bmesh.ops.triangulate(b.bm, faces=b.bm.faces[:])

    mesh = bpy.data.meshes.new(mesh_name)
    b.bm.to_mesh(mesh)
    b.bm.free()

    obj = bpy.data.objects.new(obj_name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = (0.0, 0.0, 0.0)
    obj.rotation_euler = (0.0, 0.0, 0.0)
    obj.scale = (1.0, 1.0, 1.0)

    for binfo in ref_transforms:
        obj.vertex_groups.new(name=binfo["name"])
    for mat in materials:
        obj.data.materials.append(mat)
    obj.parent = arm_obj

    base_tris = len(obj.data.polygons)
    if base_tris < 60000:
        sub = obj.modifiers.new("BossDetailSubsurf", type="SUBSURF")
        sub.levels = 1
        sub.render_levels = 1
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.modifier_apply(modifier=sub.name)

        bm2 = bmesh.new()
        bm2.from_mesh(obj.data)
        bmesh.ops.triangulate(bm2, faces=bm2.faces[:])
        bm2.to_mesh(obj.data)
        bm2.free()

        cur_tris = len(obj.data.polygons)
        if cur_tris > 115000:
            dec = obj.modifiers.new("BossBudgetDecimate", type="DECIMATE")
            dec.ratio = 86000.0 / float(cur_tris)
            dec.use_collapse_triangulate = True
            bpy.context.view_layer.objects.active = obj
            bpy.ops.object.modifier_apply(modifier=dec.name)
    elif base_tris > 120000:
        dec = obj.modifiers.new("BossBudgetDecimate", type="DECIMATE")
        dec.ratio = 86000.0 / float(base_tris)
        dec.use_collapse_triangulate = True
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.modifier_apply(modifier=dec.name)

    arm_mod = obj.modifiers.new("Armature", type="ARMATURE")
    arm_mod.object = arm_obj
    arm_mod.use_vertex_groups = True

    return obj, len(obj.data.polygons)


# ---------------------------------------------------------------------------
# 4A. Boss 1: s_mob_boss_goldloaner (Gold-Armored Enforcer Boss, 9 bones)
# ---------------------------------------------------------------------------

def build_goldloaner_boss(ref_transforms: list[dict[str, Any]], tex_body: tuple[str, str, str]) -> tuple[bpy.types.Object, bpy.types.Object, int]:
    arm_obj = create_armature_from_ref("SKM_CrowMxf_s_mob_boss_goldloaner_Hero", ref_transforms)
    b = RiggedMeshBuilder(ref_transforms, fallback_bone="Bip001")
    w_root = {"Bip001": 1.0}
    w_upper = {"Bip001": 0.85, "Bip001_Pelvis": 0.15}

    # UV Regions in 2K atlas:
    #   Armor (obsidian+gold filigree): u=(0.04..0.96), v=(0.33..0.61)
    #   Gold mask/trim:                 u=(0.54..0.96), v=(0.03..0.27)
    #   Mask Face:                      u=(0.04..0.46), v=(0.67..0.97)
    #   Glowing Molten Eyes/Core:       u=(0.54..0.96), v=(0.67..0.97)
    #   Dark Boots/Pants:               u=(0.04..0.46), v=(0.03..0.27)
    UV_ARMOR = ((0.04, 0.96), (0.33, 0.61))
    UV_GOLD = ((0.54, 0.96), (0.03, 0.27))
    UV_FACE = ((0.04, 0.46), (0.67, 0.97))
    UV_GLOW = ((0.54, 0.96), (0.67, 0.97))
    UV_DARK = ((0.04, 0.46), (0.03, 0.27))

    # 1) Massive armored torso (Z = 104 .. 184, facing -Y_bl)
    torso_spec = [
        (104.0, 28.0, 20.0, -2.0, w_root),
        (118.0, 32.0, 22.0, -3.0, w_root),
        (134.0, 34.0, 23.0, -4.0, w_upper),
        (152.0, 42.0, 27.0, -5.0, w_upper),
        (170.0, 44.0, 28.0, -5.0, w_upper),
        (184.0, 26.0, 19.0, -4.0, w_upper),
    ]
    t_rings = []
    for zv, rx, ry, yc, ww in torso_spec:
        ring = []
        for ip in range(36):
            ang = (ip / 36.0) * 2.0 * math.pi
            cham = 0.90 + 0.10 * math.cos(4.0 * ang)
            chest_bulge = 1.15 if math.sin(ang) < -0.2 else 1.0
            ring.append(mathutils.Vector((math.cos(ang) * rx * cham, yc + math.sin(ang) * ry * cham * chest_bulge, zv)))
        t_rings.append((ring, ww))
    b.loft_tube(t_rings, *UV_ARMOR, 0)

    # Golden vault belt + molten chest core emblem
    belt_rings = []
    for iz in range(8):
        zv = 112.0 + (iz / 7.0) * 14.0
        bump = 1.0 + 0.08 * math.sin((iz / 7.0) * math.pi)
        ring = [mathutils.Vector((math.cos((ip / 32.0) * 2.0 * math.pi) * 34.5 * bump, -3.0 + math.sin((ip / 32.0) * 2.0 * math.pi) * 24.5 * bump, zv)) for ip in range(32)]
        belt_rings.append((ring, w_root))
    b.loft_tube(belt_rings, *UV_GOLD, 0)
    b.add_sphere((0.0, -28.0, 119.0), (8.5, 4.0, 7.5), w_root, *UV_GLOW, 0)
    b.add_sphere((0.0, -33.5, 160.0), (8.0, 4.5, 8.0), w_upper, *UV_GLOW, 0)

    # 2) Gilded Horned War-Helm, Armored Gorget & Visor Crest (Z = 176 .. 220)
    gorget_rings = []
    for iz in range(8):
        t = iz / 7.0
        zv = 176.0 + 12.0 * t
        rx = 26.0 - 8.5 * t
        ry = 20.0 - 4.0 * t
        ring = [mathutils.Vector((math.cos((ip / 32.0) * 2.0 * math.pi) * rx, -4.0 + math.sin((ip / 32.0) * 2.0 * math.pi) * ry, zv)) for ip in range(32)]
        gorget_rings.append((ring, w_upper))
    b.loft_tube(gorget_rings, *UV_GOLD, 0)

    helm_spec = [
        (184.0, 15.5, 16.5),
        (192.0, 16.8, 18.0),
        (202.0, 17.5, 18.8),
        (212.0, 16.0, 17.0),
        (219.0, 10.5, 11.5),
        (222.0, 4.0, 4.5),
    ]
    h_rings = []
    for zv, rx, ry in helm_spec:
        ring = []
        for ip in range(32):
            ang = (ip / 32.0) * 2.0 * math.pi
            # Sharp armored faceplate V-ridge on front (-Y_bl)
            v_nose = 2.6 * max(0.0, -math.sin(ang)) ** 3
            ring.append(mathutils.Vector((math.cos(ang) * rx, -4.0 + math.sin(ang) * ry - v_nose, zv)))
        h_rings.append((ring, w_upper))
    b.loft_tube(h_rings, *UV_FACE, 0)

    # Dark Visor Slit & Brow Crest across face
    visor_rings = []
    for iz in range(6):
        zv = 198.5 + (iz / 5.0) * 6.5
        ring = [mathutils.Vector((math.cos(math.radians(-145.0 + (ip / 15.0) * 110.0)) * 18.2, -5.2 + math.sin(math.radians(-145.0 + (ip / 15.0) * 110.0)) * 18.5, zv)) for ip in range(16)]
        visor_rings.append((ring, w_upper))
    b.loft_tube(visor_rings, *UV_DARK, 0)

    for sx in (-6.2, 6.2):
        b.add_sphere((sx, -22.2, 201.5), (3.2, 2.0, 1.5), w_upper, *UV_GLOW, 0, 14, 8)
        # Sweeping Imperial Gold Horns
        horn_rings = []
        for ih in range(16):
            ht = ih / 15.0
            cx = sx * (2.2 + 2.8 * ht)
            cy = -4.0 - 8.0 * math.sin(ht * math.pi * 0.6)
            cz = 207.0 + 18.0 * (ht ** 1.2)
            r = 4.6 * (1.0 - 0.85 * ht)
            ring = [mathutils.Vector((cx + math.cos((ip / 14.0) * 2.0 * math.pi) * r, cy + math.sin((ip / 14.0) * 2.0 * math.pi) * r, cz)) for ip in range(14)]
            horn_rings.append((ring, w_upper))
        b.loft_tube(horn_rings, *UV_GOLD, 0)

    # 3) Huge Cathedral Shoulder Pauldrons & Spikes + Heavy Armored Arms (A-pose)
    for side in (-1.0, 1.0):
        # Pauldron dome
        b.add_sphere((side * 52.0, -5.0, 174.0), (22.0, 22.0, 16.0), w_upper, *UV_GOLD, 0, 24, 14)
        # Pauldron double spikes
        for sp_off, sp_h in ((0.0, 26.0), (14.0, 18.0)):
            sp_rings = []
            for ik in range(10):
                kt = ik / 9.0
                r = 4.5 * (1.0 - 0.90 * kt)
                cx = side * (48.0 + sp_off + 10.0 * kt)
                cz = 186.0 + sp_h * kt
                ring = [mathutils.Vector((cx + math.cos((ip / 12.0) * 2.0 * math.pi) * r, -5.0 + math.sin((ip / 12.0) * 2.0 * math.pi) * r, cz)) for ip in range(12)]
                sp_rings.append((ring, w_upper))
            b.loft_tube(sp_rings, *UV_GOLD, 0)

        # Muscular armored arm -> massive gauntlet
        arm_nodes = [
            (mathutils.Vector((side * 44.0, -5.0, 168.0)), 13.0, 12.0, w_upper),
            (mathutils.Vector((side * 68.0, -7.0, 134.0)), 12.5, 11.5, w_upper),
            (mathutils.Vector((side * 86.0, -14.0, 102.0)), 14.5, 13.5, w_root),
        ]
        b.add_limb_chain(arm_nodes, *UV_ARMOR, 0, n_seg=22, steps_per_span=8)
        b.add_sphere((side * 88.0, -15.0, 96.0), (13.0, 13.0, 14.0), w_root, *UV_GOLD, 0, 18, 12)

    # Massive Gilded Bullion War-Mace in Right Hand (X=-88, Y=-24, Z=40..135)
    mace_rings = []
    for im in range(28):
        mt = im / 27.0
        zp = 32.0 + 105.0 * mt
        rad = 4.0 if mt < 0.65 else (14.5 * math.sin(((mt - 0.65) / 0.35) * math.pi * 0.85) + 4.5)
        ring = [mathutils.Vector((-88.0 + math.cos((ip / 24.0) * 2.0 * math.pi) * rad, -22.0 + math.sin((ip / 24.0) * 2.0 * math.pi) * rad, zp)) for ip in range(24)]
        mace_rings.append((ring, w_root))
    b.loft_tube(mace_rings, *UV_GOLD, 0)

    # 4) Armored War-Skirt Tassets & Heavy Boots (soles flush Z = 0.0)
    for idx_t in range(6):
        ang_t = (idx_t / 6.0) * 2.0 * math.pi
        tx = math.cos(ang_t) * 32.0
        ty = -3.0 + math.sin(ang_t) * 24.0
        tas_rings = []
        for it in range(10):
            tt = it / 9.0
            xp = tx * (1.0 + 0.25 * tt)
            yp = ty * (1.0 + 0.25 * tt)
            zp = 114.0 - 38.0 * tt
            ring = [
                mathutils.Vector((xp + math.cos((ip / 12.0) * 2.0 * math.pi) * 11.0, yp + math.sin((ip / 12.0) * 2.0 * math.pi) * 5.0, zp))
                for ip in range(12)
            ]
            tas_rings.append((ring, w_root))
        b.loft_tube(tas_rings, *UV_ARMOR, 0)

    for side in (-1.0, 1.0):
        leg_nodes = [
            (mathutils.Vector((side * 20.0, -3.0, 110.0)), 14.5, 15.5, w_root),
            (mathutils.Vector((side * 24.0, -4.0, 58.0)), 13.5, 14.0, w_root),
            (mathutils.Vector((side * 26.0, -1.0, 16.0)), 12.0, 13.0, w_root),
        ]
        b.add_limb_chain(leg_nodes, *UV_DARK, 0, n_seg=22, steps_per_span=8)
        # Heavy Armored Boot sole flush at Z = 0.0
        boot_rings = []
        for iz, zp, yc, rx, ry in ((0, 0.0, -10.0, 13.5, 22.0), (1, 10.0, -9.0, 13.0, 20.5), (2, 22.0, -3.0, 13.5, 14.5)):
            ring = [mathutils.Vector((side * 26.0 + math.cos((ip / 20.0) * 2.0 * math.pi) * rx, yc + math.sin((ip / 20.0) * 2.0 * math.pi) * ry, zp)) for ip in range(20)]
            boot_rings.append((ring, w_root))
        b.loft_tube(boot_rings, *UV_GOLD, 0)

    mat_body = make_pbr_mat("M_mob_boss_goldloaner", *tex_body)
    obj, tris = finalize_boss_mesh(
        b, "SKM_CrowMxf_s_mob_boss_goldloaner_Hero_Mesh", "SKM_CrowMxf_s_mob_boss_goldloaner_Hero",
        arm_obj, ref_transforms, [mat_body],
    )
    return arm_obj, obj, tris


# ---------------------------------------------------------------------------
# 4B. Boss 2: s_mob_event_jokerboss (40-bone A-pose Joker + Scepter/Cane)
# ---------------------------------------------------------------------------

def build_joker_boss(
    ref_transforms: list[dict[str, Any]],
    tex_body: tuple[str, str, str],
    tex_cane: tuple[str, str, str],
) -> tuple[bpy.types.Object, bpy.types.Object, int]:
    arm_obj = create_armature_from_ref("SKM_CrowMxf_s_mob_event_jokerboss_Hero", ref_transforms)
    b = RiggedMeshBuilder(ref_transforms, fallback_bone="Bip001_Pelvis")
    MAT_BODY, MAT_CANE = 0, 1

    # Convert UE5 bone world positions -> Blender (X, -Y, Z)
    jpos: dict[str, mathutils.Vector] = {bi["name"]: bi["world_bl"].to_translation() for bi in ref_transforms}

    UV_COAT = ((0.04, 0.96), (0.33, 0.61))
    UV_GOLD = ((0.54, 0.96), (0.03, 0.27))
    UV_MASK = ((0.04, 0.46), (0.67, 0.97))
    UV_EYES = ((0.54, 0.96), (0.67, 0.97))
    UV_DARK = ((0.04, 0.46), (0.03, 0.27))

    # 1) Agile Harlequin Torso (Pelvis Z=115.6 .. Neck Z=180.3, centered at Y_bl ~ -10)
    torso_spec = [
        (114.0, 15.5, 11.5, -10.8, {"Bip001_Pelvis": 1.0}),
        (127.0, 14.0, 10.5, -11.2, {"Bip001_Spine": 1.0}),
        (152.0, 18.5, 13.0, -9.9, {"Bip001_Spine1": 1.0}),
        (174.0, 20.0, 13.5, -8.5, {"Bip001_Spine1": 0.7, "Bip001_Neck": 0.3}),
        (182.0, 8.5, 8.0, -8.1, {"Bip001_Neck": 1.0}),
    ]
    t_rings = []
    for zv, rx, ry, yc, ww in torso_spec:
        ring = [mathutils.Vector((math.cos((ip / 28.0) * 2.0 * math.pi) * rx, yc + math.sin((ip / 28.0) * 2.0 * math.pi) * ry, zv)) for ip in range(28)]
        t_rings.append((ring, ww))
    b.loft_tube(t_rings, *UV_COAT, MAT_BODY)

    # Pleated Jester Ruff Collar + Neck Column + Hip Sash (eliminating any neck/hip gap!)
    neck_rings = []
    for iz in range(8):
        t = iz / 7.0
        zv = 178.0 + 18.0 * t
        yc = -8.1 + 1.0 * t
        ring = [mathutils.Vector((math.cos((ip / 20.0) * 2.0 * math.pi) * 6.5, yc + math.sin((ip / 20.0) * 2.0 * math.pi) * 6.8, zv)) for ip in range(20)]
        neck_rings.append((ring, {"Bip001_Neck": 1.0 - t, "Bip001_Head": t}))
    b.loft_tube(neck_rings, *UV_MASK, MAT_BODY)

    sash_rings = []
    for iz in range(7):
        t = iz / 6.0
        zv = 108.0 + 11.0 * t
        rad_x = 17.5 - 2.0 * t
        rad_y = 13.0 - 1.5 * t
        ring = [mathutils.Vector((math.cos((ip / 28.0) * 2.0 * math.pi) * rad_x, -10.8 + math.sin((ip / 28.0) * 2.0 * math.pi) * rad_y, zv)) for ip in range(28)]
        sash_rings.append((ring, {"Bip001_Pelvis": 1.0}))
    b.loft_tube(sash_rings, *UV_GOLD, MAT_BODY)

    ruff_rings = []
    for iz in range(8):
        t = iz / 7.0
        zv = 177.0 + 7.5 * t
        r_base = 10.0 + 10.5 * math.sin(t * math.pi)
        ring = []
        for ip in range(32):
            ang = (ip / 32.0) * 2.0 * math.pi
            pleat = 1.0 + 0.18 * math.sin(12.0 * ang)
            ring.append(mathutils.Vector((math.cos(ang) * r_base * pleat, -8.1 + math.sin(ang) * r_base * pleat, zv)))
        ruff_rings.append((ring, {"Bip001_Neck": 0.65, "Bip001_Spine1": 0.35}))
    b.loft_tube(ruff_rings, *UV_GOLD, MAT_BODY)

    # 2) Sweeping Coattail / Cape weighted to Bone001 -> Bone002 (back at +Y_bl)
    p_b1 = jpos["Bone001"]
    p_b2 = jpos["Bone002"]
    cape_rings = []
    for ic in range(16):
        ct = ic / 15.0
        cp = p_b1.lerp(p_b2, ct * 1.35)
        w_cape = {"Bone001": 1.0 - ct, "Bone002": ct}
        width = 14.0 + 10.0 * ct
        ring = []
        for ip in range(18):
            ang = (ip / 18.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((cp.x + math.cos(ang) * width, cp.y + math.sin(ang) * 2.6, cp.z)))
        cape_rings.append((ring, w_cape))
    b.loft_tube(cape_rings, *UV_COAT, MAT_BODY)

    # 3) Porcelain-White Jester Head (Bip001_Head at Z=195) & Twin-Horned Jester Cap (Bone003/004/004_mirrored_)
    h_pos = jpos["Bip001_Head"]
    b.add_sphere((h_pos.x, h_pos.y, h_pos.z + 4.5), (10.5, 11.5, 13.5), {"Bip001_Head": 1.0}, *UV_MASK, MAT_BODY, 26, 16)
    # Wicked glowing eyes + pointed jester nose + wide crimson grin
    for sx in (-3.8, 3.8):
        b.add_sphere((h_pos.x + sx, h_pos.y - 10.8, h_pos.z + 6.0), (2.2, 1.5, 1.4), {"Bip001_Head": 1.0}, *UV_EYES, MAT_BODY, 12, 8)
    b.add_sphere((h_pos.x, h_pos.y - 12.2, h_pos.z + 3.2), (1.8, 2.5, 1.6), {"Bip001_Head": 1.0}, *UV_DARK, MAT_BODY, 12, 8)
    grin_rings = []
    for ig in range(11):
        gt = -1.0 + 2.0 * (ig / 10.0)
        gx = h_pos.x + gt * 6.5
        gz = h_pos.z - 2.2 + 2.4 * (gt * gt)
        gy = h_pos.y - math.sqrt(max(1.0, 11.5 * 11.5 - (gt * 6.5) ** 2)) + 0.3
        ring = [mathutils.Vector((gx, gy + math.cos((ip / 8.0) * 2.0 * math.pi) * 1.1, gz + math.sin((ip / 8.0) * 2.0 * math.pi) * 1.1)) for ip in range(8)]
        grin_rings.append((ring, {"Bip001_Head": 1.0}))
    b.loft_tube(grin_rings, *UV_EYES, MAT_BODY)

    # Twin Jester Horns curving out and down with golden bells at tips
    for sx, bname in ((1.0, "Bone004"), (-1.0, "Bone004_mirrored_")):
        horn_rings = []
        for ih in range(18):
            ht = ih / 17.0
            cx = sx * (3.0 + 20.0 * ht)
            cy = h_pos.y + 4.0 * ht
            cz = h_pos.z + 15.0 + 14.0 * math.sin(ht * math.pi * 0.72) - 18.0 * (ht ** 2.2)
            rad = 6.5 * (1.0 - 0.72 * ht)
            w_h = {"Bip001_Head": 0.4, bname: 0.6}
            ring = [mathutils.Vector((cx + math.cos((ip / 16.0) * 2.0 * math.pi) * rad, cy + math.sin((ip / 16.0) * 2.0 * math.pi) * rad, cz)) for ip in range(16)]
            horn_rings.append((ring, w_h))
        b.loft_tube(horn_rings, *UV_COAT, MAT_BODY)
        # Golden Jester Bell at horn tip
        b.add_sphere((sx * 23.0, h_pos.y + 4.0, h_pos.z + 11.0), (3.4, 3.4, 3.4), {bname: 1.0}, *UV_GOLD, MAT_BODY, 14, 10)
    # Central crown crest (Bone003)
    b.add_sphere((0.0, h_pos.y + 2.0, h_pos.z + 17.5), (5.5, 7.5, 6.0), {"Bone003": 0.65, "Bip001_Head": 0.35}, *UV_GOLD, MAT_BODY, 16, 10)

    # 4) Exact A-Pose Arms + 3 Fingers per hand
    for side in ("L", "R"):
        arm_nodes = [
            (jpos[f"Bip001_{side}_Clavicle"], 7.5, 7.5, {f"Bip001_{side}_Clavicle": 1.0}),
            (jpos[f"Bip001_{side}_UpperArm"], 7.2, 7.2, {f"Bip001_{side}_UpperArm": 1.0}),
            (jpos[f"Bip001_{side}_Forearm"], 5.8, 5.8, {f"Bip001_{side}_Forearm": 1.0}),
            (jpos[f"Bip001_{side}_Hand"], 4.4, 4.4, {f"Bip001_{side}_Hand": 1.0}),
        ]
        b.add_limb_chain(arm_nodes, *UV_COAT, MAT_BODY, n_seg=18, steps_per_span=6)
        b.add_sphere(jpos[f"Bip001_{side}_Hand"], (4.6, 5.0, 4.2), {f"Bip001_{side}_Hand": 1.0}, *UV_GOLD, MAT_BODY, 14, 10)
        for fi in range(3):
            f_nodes = [
                (jpos[f"Bip001_{side}_Finger{fi}"], 1.4, 1.4, {f"Bip001_{side}_Finger{fi}": 1.0}),
                (jpos[f"Bip001_{side}_Finger{fi}1"], 1.1, 1.1, {f"Bip001_{side}_Finger{fi}1": 1.0}),
            ]
            b.add_limb_chain(f_nodes, *UV_DARK, MAT_BODY, n_seg=10, steps_per_span=3)

    # 5) Exact Legs & Curled Jester Boots (Thigh -> Calf -> Foot -> Toe0, flush Z = 0.0, overlapping ankle cuff)
    for side in ("L", "R"):
        pf = jpos[f"Bip001_{side}_Foot"]
        pt = jpos[f"Bip001_{side}_Toe0"]
        leg_nodes = [
            (jpos[f"Bip001_{side}_Thigh"], 9.2, 9.2, {f"Bip001_{side}_Thigh": 1.0}),
            (jpos[f"Bip001_{side}_Calf"], 6.8, 6.8, {f"Bip001_{side}_Calf": 1.0}),
            (mathutils.Vector((pf.x, pf.y, pf.z - 3.5)), 5.8, 5.8, {f"Bip001_{side}_Foot": 1.0}),
        ]
        b.add_limb_chain(leg_nodes, *UV_COAT, MAT_BODY, n_seg=20, steps_per_span=7)
        boot_nodes = [
            (mathutils.Vector((pf.x, pf.y, 13.5)), 6.2, 6.2, {f"Bip001_{side}_Foot": 0.65, f"Bip001_{side}_Calf": 0.35}),
            (mathutils.Vector((pf.x, pf.y, 4.5)), 5.8, 4.5, {f"Bip001_{side}_Foot": 1.0}),
            (mathutils.Vector((pt.x, pt.y, 3.8)), 5.2, 3.8, {f"Bip001_{side}_Toe0": 1.0}),
            (mathutils.Vector((pt.x, pt.y - 8.0, 9.5)), 2.2, 2.2, {f"Bip001_{side}_Toe0": 1.0}),
        ]
        b.add_limb_chain(boot_nodes, *UV_DARK, MAT_BODY, n_seg=16, steps_per_span=5)

    # 6) Ornate Gold & Ruby Jester Scepter/Cane in Right Hand (M_mob_event_jokerboss_cane_01)
    rh = jpos["Bip001_R_Hand"]
    cane_w = {"Bip001_R_Hand": 1.0}
    cane_rings = []
    for ic in range(28):
        ct = ic / 27.0
        zp = 15.0 + 138.0 * ct
        rad = 1.9 + 0.4 * math.sin(ct * math.pi * 6.0)
        ring = [mathutils.Vector((rh.x + math.cos((ip / 16.0) * 2.0 * math.pi) * rad, rh.y - 3.5 + math.sin((ip / 16.0) * 2.0 * math.pi) * rad, zp)) for ip in range(16)]
        cane_rings.append((ring, cane_w))
    b.loft_tube(cane_rings, *UV_DARK, MAT_CANE)
    b.add_sphere((rh.x, rh.y - 3.5, 158.0), (5.2, 5.2, 5.8), cane_w, *UV_EYES, MAT_CANE, 18, 12)
    b.add_sphere((rh.x, rh.y - 3.5, 150.0), (4.6, 4.6, 3.2), cane_w, *UV_GOLD, MAT_CANE, 16, 10)

    mat_body = make_pbr_mat("M_mob_event_jokerboss_01", *tex_body)
    mat_cane = make_pbr_mat("M_mob_event_jokerboss_cane_01", *tex_cane)
    obj, tris = finalize_boss_mesh(
        b, "SKM_CrowMxf_s_mob_event_jokerboss_Hero_Mesh", "SKM_CrowMxf_s_mob_event_jokerboss_Hero",
        arm_obj, ref_transforms, [mat_body, mat_cane],
    )
    return arm_obj, obj, tris


# ---------------------------------------------------------------------------
# 4C. Boss 3: mob_boss_scarface (Street-Warlord Brawler Boss, 9 bones)
# ---------------------------------------------------------------------------

def build_scarface_boss(ref_transforms: list[dict[str, Any]], tex_body: tuple[str, str, str]) -> tuple[bpy.types.Object, bpy.types.Object, int]:
    arm_obj = create_armature_from_ref("SKM_Crow_mob_boss_scarface_Hero", ref_transforms)
    b = RiggedMeshBuilder(ref_transforms, fallback_bone="Bip001")
    w_root = {"Bip001": 1.0}
    w_upper = {"Bip001": 0.85, "Bip001_Pelvis": 0.15}

    UV_COAT = ((0.04, 0.96), (0.33, 0.61))
    UV_BRASS = ((0.54, 0.96), (0.03, 0.27))
    UV_SKIN = ((0.04, 0.46), (0.67, 0.97))
    UV_EYES = ((0.54, 0.96), (0.67, 0.97))
    UV_DARK = ((0.04, 0.46), (0.03, 0.27))

    # 1) Muscular Scarred Chest + Open Leather Trenchcoat (Z = 82 .. 176)
    chest_spec = [
        (106.0, 20.0, 14.0, -2.0, w_root),
        (118.0, 21.0, 14.5, -2.2, w_root),
        (130.0, 22.5, 15.5, -2.5, w_upper),
        (146.0, 26.0, 17.5, -3.5, w_upper),
        (158.0, 27.5, 18.2, -3.6, w_upper),
        (168.0, 28.0, 18.0, -3.5, w_upper),
        (178.0, 12.0, 11.0, -2.5, w_upper),
    ]
    c_rings = []
    for zv, rx, ry, yc, ww in chest_spec:
        ring = []
        for ip in range(44):
            ang = (ip / 44.0) * 2.0 * math.pi
            pec = 1.12 if (142.0 <= zv <= 168.0 and math.sin(ang) < -0.25) else 1.0
            ring.append(mathutils.Vector((math.cos(ang) * rx, yc + math.sin(ang) * ry * pec, zv)))
        c_rings.append((ring, ww))
    b.loft_tube(c_rings, *UV_SKIN, 0)

    # Open Street-Warlord Leather Longcoat Shell (back & sides wrapping open chest, Z = 64 .. 176)
    coat_rings = []
    for iz in range(24):
        t = iz / 23.0
        zv = 64.0 + 112.0 * t
        rad_x = 29.5 + 4.0 * math.sin(t * math.pi) - 6.0 * (1.0 - t) * 0.2
        rad_y = 20.5 + 2.0 * math.sin(t * math.pi)
        ring = []
        for ip in range(36):
            ang = math.radians(-50.0 + (ip / 35.0) * 280.0)
            ring.append(mathutils.Vector((math.cos(ang) * rad_x, -2.0 + math.sin(ang) * rad_y, zv)))
        coat_rings.append((ring, w_upper if t > 0.4 else w_root))
    b.loft_tube(coat_rings, *UV_COAT, 0, cap_start=False, cap_end=False)

    # Solid Muscular Neck + Closed Coat Shoulder Yoke + Folded Lapels
    neck_rings = []
    for iz in range(10):
        t = iz / 9.0
        zv = 166.0 + 22.0 * t
        rx = 11.0 - 2.2 * t
        ry = 10.5 - 1.5 * t
        ring = [mathutils.Vector((math.cos((ip / 24.0) * 2.0 * math.pi) * rx, -3.0 + math.sin((ip / 24.0) * 2.0 * math.pi) * ry, zv)) for ip in range(24)]
        neck_rings.append((ring, w_upper))
    b.loft_tube(neck_rings, *UV_SKIN, 0)

    # Tailored coat shoulder yoke capping the open trenchcoat cleanly (Z = 164 .. 176)
    yoke_rings = []
    for iz in range(8):
        t = iz / 7.0
        zv = 164.0 + 12.0 * t
        rx = 31.0 - 11.0 * t
        ry = 21.0 - 6.0 * t
        ring = [mathutils.Vector((math.cos((ip / 32.0) * 2.0 * math.pi) * rx, -2.2 + math.sin((ip / 32.0) * 2.0 * math.pi) * ry, zv)) for ip in range(32)]
        yoke_rings.append((ring, w_upper))
    b.loft_tube(yoke_rings, *UV_COAT, 0)

    # Raised trenchcoat high collar + brass studs down lapels + tactical belt + skull buckle
    collar_rings = []
    for iz in range(8):
        t = iz / 7.0
        zv = 172.0 + 11.0 * t
        ring = [mathutils.Vector((math.cos(math.radians(-25.0 + (ip / 23.0) * 230.0)) * (14.5 + 3.5 * t), -2.5 + math.sin(math.radians(-25.0 + (ip / 23.0) * 230.0)) * (13.0 + 2.5 * t), zv)) for ip in range(24)]
        collar_rings.append((ring, w_upper))
    b.loft_tube(collar_rings, *UV_COAT, 0, cap_start=False, cap_end=False)

    belt_rings = []
    for iz in range(6):
        zv = 104.0 + (iz / 5.0) * 9.0
        ring = [mathutils.Vector((math.cos((ip / 32.0) * 2.0 * math.pi) * 22.0, -2.0 + math.sin((ip / 32.0) * 2.0 * math.pi) * 16.0, zv)) for ip in range(32)]
        belt_rings.append((ring, w_root))
    b.loft_tube(belt_rings, *UV_DARK, 0)

    for sz in (118.0, 130.0, 142.0, 154.0, 166.0):
        for sx in (-17.5, 17.5):
            b.add_sphere((sx, -16.5, sz), (1.8, 1.8, 1.8), w_upper, *UV_BRASS, 0, 12, 8)

    # Gold/Brass Medallion Chain + Studded Belt Buckle
    b.add_sphere((0.0, -21.0, 152.0), (4.8, 2.2, 5.2), w_upper, *UV_BRASS, 0, 18, 12)
    b.add_sphere((0.0, -18.5, 108.5), (6.5, 3.0, 5.0), w_root, *UV_BRASS, 0, 18, 12)

    # 2) Scarface Head, Jaw, Nose, Brow & Swept Spiky Warlord Hair (Z = 178 .. 216)
    b.add_sphere((0.0, -3.0, 194.0), (11.5, 12.8, 14.8), w_upper, *UV_SKIN, 0, 30, 18)
    b.add_sphere((0.0, -14.8, 193.5), (2.2, 2.8, 2.5), w_upper, *UV_SKIN, 0, 12, 8)  # nose
    b.add_sphere((0.0, -14.5, 187.5), (4.5, 2.0, 1.2), w_upper, *UV_DARK, 0, 12, 8)  # grim mouth
    for sx in (-4.2, 4.2):
        b.add_sphere((sx, -15.2, 196.8), (2.2, 1.5, 1.3), w_upper, *UV_EYES, 0, 14, 8)

    # Swept-back layered spiky warlord hair locks (no cone!)
    b.add_sphere((0.0, -1.5, 201.5), (12.0, 13.0, 8.5), w_upper, *UV_DARK, 0, 22, 12)
    for ih in range(14):
        ang_h = math.radians(-50.0 + (ih / 13.0) * 280.0)
        root_h = mathutils.Vector((math.cos(ang_h) * 9.5, -2.0 + math.sin(ang_h) * 10.5, 205.0))
        dir_h = mathutils.Vector((math.cos(ang_h) * 0.45, math.sin(ang_h) * 0.55 + 0.55, 0.45)).normalized()
        up_r = mathutils.Vector((1.0, 0.0, 0.0)) if abs(dir_h.z) > 0.85 else mathutils.Vector((0.0, 0.0, 1.0))
        u_h = dir_h.cross(up_r).normalized()
        v_h = u_h.cross(dir_h).normalized()
        l_rings = []
        for il in range(7):
            lt = il / 6.0
            c_pt = root_h + dir_h * (14.0 * lt)
            rw = 3.2 * (1.0 - 0.85 * lt)
            l_rings.append(([c_pt + u_h * (math.cos((ip / 10.0) * 2.0 * math.pi) * rw) + v_h * (math.sin((ip / 10.0) * 2.0 * math.pi) * rw * 0.5) for ip in range(10)], w_upper))
        b.loft_tube(l_rings, *UV_DARK, 0)

    # 3) Muscular Brawler Arms & Brass-Knuckle Spiked Gauntlets (A-pose)
    for side in (-1.0, 1.0):
        b.add_sphere((side * 32.0, -3.5, 166.0), (12.0, 12.0, 10.5), w_upper, *UV_COAT, 0, 22, 14)
        arm_nodes = [
            (mathutils.Vector((side * 28.0, -3.5, 164.0)), 9.5, 9.0, w_upper),
            (mathutils.Vector((side * 44.0, -6.0, 132.0)), 8.5, 8.0, w_upper),
            (mathutils.Vector((side * 54.0, -12.0, 102.0)), 8.2, 7.8, w_root),
        ]
        b.add_limb_chain(arm_nodes, *UV_COAT, 0, n_seg=24, steps_per_span=8)
        b.add_sphere((side * 55.0, -13.0, 96.0), (8.2, 8.2, 9.0), w_root, *UV_BRASS, 0, 18, 12)
        for kn in (-3.0, 0.0, 3.0):
            b.add_sphere((side * 58.0, -18.5 + kn, 93.0), (2.2, 2.2, 2.6), w_root, *UV_BRASS, 0, 12, 8)

    # 4) Combat Trousers & Heavy Boots (soles flush Z = 0.0)
    for side in (-1.0, 1.0):
        leg_nodes = [
            (mathutils.Vector((side * 13.5, -2.5, 106.0)), 11.5, 12.0, w_root),
            (mathutils.Vector((side * 15.5, -3.0, 56.0)), 9.5, 10.0, w_root),
            (mathutils.Vector((side * 17.0, -1.0, 14.0)), 8.5, 9.5, w_root),
        ]
        b.add_limb_chain(leg_nodes, *UV_DARK, 0, n_seg=24, steps_per_span=9)
        boot_rings = []
        for zp, yc, rx, ry in ((0.0, -7.5, 9.5, 16.5), (5.0, -7.0, 9.4, 16.0), (10.0, -6.5, 9.2, 15.5), (20.0, -1.5, 9.5, 11.0)):
            ring = [mathutils.Vector((side * 17.0 + math.cos((ip / 24.0) * 2.0 * math.pi) * rx, yc + math.sin((ip / 24.0) * 2.0 * math.pi) * ry, zp)) for ip in range(24)]
            boot_rings.append((ring, w_root))
        b.loft_tube(boot_rings, *UV_DARK, 0)

    mat_body = make_pbr_mat("M_mob_boss_scarface", *tex_body)
    obj, tris = finalize_boss_mesh(
        b, "SKM_Crow_mob_boss_scarface_Hero_Mesh", "SKM_Crow_mob_boss_scarface_Hero",
        arm_obj, ref_transforms, [mat_body],
    )
    return arm_obj, obj, tris


# ---------------------------------------------------------------------------
# 5. Export, 6-Panel Studio Render & Save
# ---------------------------------------------------------------------------

def export_boss_skm(
    arm_obj: bpy.types.Object,
    mesh_obj: bpy.types.Object,
    out_dir: str,
    stem: str,
    ref_transforms: list[dict[str, Any]],
) -> tuple[str, str]:
    # UE5 Interchange/FBX strips only an armature container named exactly "Armature";
    # any other name becomes an extra root bone and breaks Skeleton merging.
    orig_arm_name = arm_obj.name
    for o in bpy.data.objects:
        if o != arm_obj and o.name == "Armature":
            o.name = "Armature_Prev"
    arm_obj.name = "Armature"
    assert arm_obj.name == "Armature", f"Failed to reserve exact Armature name, got {arm_obj.name}"

    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    mesh_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj

    fbx_path = os.path.join(out_dir, f"{stem}.fbx")
    glb_path = os.path.join(out_dir, f"{stem}.glb")

    bpy.ops.export_scene.fbx(
        filepath=fbx_path,
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="X",
        axis_up="Z",
        mesh_smooth_type="FACE",
        use_triangles=True,
        add_leaf_bones=False,
        bake_anim=False,
        path_mode="COPY",
        embed_textures=False,
    )
    patch_fbx_to_exact_ref(fbx_path, arm_obj.name, ref_transforms)
    verify_fbx_matches_ref(fbx_path, arm_obj.name, ref_transforms)

    bpy.ops.export_scene.gltf(
        filepath=glb_path,
        export_format="GLB",
        use_selection=True,
        export_apply=False,
        export_yup=True,
        export_skins=True,
    )
    arm_obj.name = orig_arm_name
    return fbx_path, glb_path


def render_boss_group_sheet(
    scene: bpy.types.Scene,
    boss_entries: list[tuple[bpy.types.Object, tuple[float, float, float], tuple[float, float, float], tuple[float, float, float], tuple[float, float, float]]],
    tmp_dir: str,
    out_png: str,
) -> None:
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 960
    scene.render.resolution_y = 720
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"

    world = bpy.data.worlds.new("BossGroupWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.09, 0.11, 0.15, 1.0)
        bg.inputs["Strength"].default_value = 0.90

    sun_key = bpy.data.lights.new("GroupKeySun", type="SUN")
    sun_key.energy = 2.6
    sun_key.color = (1.0, 0.95, 0.88)
    sun_obj = bpy.data.objects.new("GroupKeySun", sun_key)
    scene.collection.objects.link(sun_obj)
    sun_obj.rotation_euler = mathutils.Euler((math.radians(52.0), math.radians(15.0), math.radians(-35.0)), "XYZ")

    rim_sun = bpy.data.lights.new("GroupRimSun", type="SUN")
    rim_sun.energy = 1.8
    rim_sun.color = (0.65, 0.82, 1.0)
    rim_obj = bpy.data.objects.new("GroupRimSun", rim_sun)
    scene.collection.objects.link(rim_obj)
    rim_obj.rotation_euler = mathutils.Euler((math.radians(-40.0), math.radians(10.0), math.radians(145.0)), "XYZ")

    bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=140.0, depth=2.0, location=(0.0, 0.0, -1.0))
    ground = bpy.context.active_object
    ground.name = "BossGroupGround"
    gmat = bpy.data.materials.new("M_BossGroupGround")
    gmat.use_nodes = True
    gmat.node_tree.nodes.get("Principled BSDF").inputs["Base Color"].default_value = (0.05, 0.06, 0.08, 1.0)
    gmat.node_tree.nodes.get("Principled BSDF").inputs["Roughness"].default_value = 0.25
    ground.data.materials.append(gmat)

    all_objs = [e[0] for e in boss_entries]
    top_panels: list[np.ndarray] = []
    bot_panels: list[np.ndarray] = []

    def shoot(loc: tuple[float, float, float], target: tuple[float, float, float], lens: float, tag: str) -> np.ndarray:
        cam_data = bpy.data.cameras.new(f"BGC_{tag}")
        cam_data.lens = lens
        cam_obj = bpy.data.objects.new(f"BGC_{tag}", cam_data)
        scene.collection.objects.link(cam_obj)
        cam_obj.location = loc
        cam_obj.rotation_euler = (mathutils.Vector(target) - mathutils.Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        scene.camera = cam_obj
        tmp = os.path.join(tmp_dir, f"_bg_{tag}.png")
        scene.render.filepath = tmp
        bpy.ops.render.render(write_still=True)
        img = bpy.data.images.load(tmp, check_existing=False)
        w, h = int(img.size[0]), int(img.size[1])
        buf = np.empty(w * h * 4, dtype=np.float32)
        img.pixels.foreach_get(buf)
        bpy.data.images.remove(img, do_unlink=True)
        bpy.data.objects.remove(cam_obj, do_unlink=True)
        bpy.data.cameras.remove(cam_data, do_unlink=True)
        if os.path.exists(tmp):
            os.remove(tmp)
        return buf.reshape((h, w, 4))

    for idx, (m_obj, loc_full, tgt_full, loc_cu, tgt_cu) in enumerate(boss_entries):
        for o in all_objs:
            o.hide_render = (o != m_obj)
        top_panels.append(shoot(loc_full, tgt_full, 36.0, f"f{idx}"))
        bot_panels.append(shoot(loc_cu, tgt_cu, 46.0, f"c{idx}"))

    for o in all_objs:
        o.hide_render = False

    ph, pw, _ = top_panels[0].shape
    sheet = np.zeros((ph * 2, pw * 3, 4), dtype=np.float32)
    for col in range(3):
        sheet[ph : 2 * ph, col * pw : (col + 1) * pw] = top_panels[col]
        sheet[0:ph, col * pw : (col + 1) * pw] = bot_panels[col]
    sheet[ph - 1 : ph + 1, :, :3] = 0.28
    sheet[:, pw - 1 : pw + 1, :3] = 0.28
    sheet[:, 2 * pw - 1 : 2 * pw + 1, :3] = 0.28
    sheet[..., 3] = 1.0
    save_rgba_png("M2_BossGroup_All3", sheet, out_png, colorspace="sRGB", has_alpha=False)


def main() -> int:
    project_root = resolve_project_root()
    export_dir = os.path.join(project_root, "Saved", "BlenderExports", "M2")
    art_dir = os.path.join(project_root, "ArtSource")
    render_dir = os.path.join(art_dir, "Renders")
    ref_json_path = os.path.join(export_dir, "boss_group_refskels.json")

    for d in (export_dir, art_dir, render_dir):
        assert_outside_content(project_root, d)
        os.makedirs(d, exist_ok=True)
    assert os.path.isfile(ref_json_path), f"Missing {ref_json_path}"

    with open(ref_json_path, "r", encoding="utf-8") as f:
        ref_data = json.load(f)

    scene = configure_ue5_scene()
    print(f"[M2 BossGroup] Blender={bpy.app.version_string} | numpy={np.__version__}")

    # 1. Goldloaner
    tex_gl = generate_boss_atlas_2k(export_dir, "T_Boss_Goldloaner_Body", 410, "goldloaner")
    ref_gl = compute_ref_blender_transforms(ref_data["s_mob_boss_goldloaner"]["bones"])
    arm_gl, obj_gl, tris_gl = build_goldloaner_boss(ref_gl, tex_gl)
    assert 60000 <= tris_gl <= 120000, f"Goldloaner tris {tris_gl} outside 60k-120k!"
    fbx_gl, glb_gl = export_boss_skm(arm_gl, obj_gl, export_dir, "SKM_CrowMxf_s_mob_boss_goldloaner_Hero", ref_gl)
    print(f"[M2 Goldloaner] tris={tris_gl} bones={len(ref_gl)} -> {fbx_gl} ({os.path.getsize(fbx_gl)} B)")

    # 2. Jokerboss
    tex_jk_body = generate_boss_atlas_2k(export_dir, "T_Boss_Joker_Body", 420, "joker")
    tex_jk_cane = generate_boss_atlas_2k(export_dir, "T_Boss_Joker_Cane", 425, "goldloaner")
    ref_jk = compute_ref_blender_transforms(ref_data["s_mob_event_jokerboss"]["bones"])
    arm_jk, obj_jk, tris_jk = build_joker_boss(ref_jk, tex_jk_body, tex_jk_cane)
    assert 60000 <= tris_jk <= 120000, f"Joker tris {tris_jk} outside 60k-120k!"
    fbx_jk, glb_jk = export_boss_skm(arm_jk, obj_jk, export_dir, "SKM_CrowMxf_s_mob_event_jokerboss_Hero", ref_jk)
    print(f"[M2 Joker] tris={tris_jk} bones={len(ref_jk)} -> {fbx_jk} ({os.path.getsize(fbx_jk)} B)")

    # 3. Scarface
    tex_sf = generate_boss_atlas_2k(export_dir, "T_Boss_Scarface_Body", 430, "scarface")
    ref_sf = compute_ref_blender_transforms(ref_data["mob_boss_scarface"]["bones"])
    arm_sf, obj_sf, tris_sf = build_scarface_boss(ref_sf, tex_sf)
    assert 60000 <= tris_sf <= 120000, f"Scarface tris {tris_sf} outside 60k-120k!"
    fbx_sf, glb_sf = export_boss_skm(arm_sf, obj_sf, export_dir, "SKM_Crow_mob_boss_scarface_Hero", ref_sf)
    print(f"[M2 Scarface] tris={tris_sf} bones={len(ref_sf)} -> {fbx_sf} ({os.path.getsize(fbx_sf)} B)")

    # Render 3x2 sheet (Full Front 3/4 + Close-up for each boss)
    all3_png = os.path.join(render_dir, "M2_BossGroup_All3.png")
    render_boss_group_sheet(
        scene,
        [
            (obj_gl, (220.0, -340.0, 145.0), (0.0, -5.0, 112.0), (55.0, -110.0, 198.0), (0.0, -6.0, 184.0)),
            (obj_jk, (180.0, -310.0, 140.0), (0.0, -8.0, 108.0), (45.0, -95.0, 195.0), (0.0, -8.0, 184.0)),
            (obj_sf, (180.0, -310.0, 140.0), (0.0, -3.0, 108.0), (42.0, -95.0, 194.0), (0.0, -4.0, 182.0)),
        ],
        export_dir,
        all3_png,
    )
    print(f"[M2 Render] {all3_png} ({os.path.getsize(all3_png)} B)")

    blend_path = os.path.join(art_dir, "boss_group.blend")
    bpy.ops.wm.save_as_mainfile(filepath=blend_path)
    print(f"[M2 Blend] {blend_path} ({os.path.getsize(blend_path)} B)")
    print("M2_BOSS_GROUP_OK")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception:
        import traceback
        traceback.print_exc()
        sys.exit(1)
