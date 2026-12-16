#!/usr/bin/env python3
r"""
UEZEST Milestone 2 (Step 2A) — Blender 5.2.2 LTS Hero Boss Benchmark (s_gum_boss01)

Builds SKM_CrowMxf_s_gum_boss01_Hero:
  - UE5 Coordinates: METRIC, scale_length=0.01 (1 unit = 1 cm), +X Forward, +Z Up
  - Upright pose: HeadZ (~192.7 cm) > FootZ (~12.6 cm), soles flush at Z = 0.0 cm
  - Matches 55-bone hierarchy & positions of SKM_CrowMxf_s_gum_boss01_Skeleton
    (Scene_Root, Bip01*, Finger0..4, Bone01/03/05) so 5 UE5 .bin clips + 1.28x scale work seamlessly
  - LOD0 polygon budget: 60,000 - 120,000 triangles
  - 3 Material slots (M_gum_boss01, M_gum_boss_amor01, M_gum_boss_hair01):
      * Body: 4096x4096 _BC & _N (2 of <=4 4K cap), 2048x2048 _ORM
      * Armor: 2048x2048 _BC, _N, _ORM (metal plates, gold trim, glowing crimson rune cracks)
      * Hair: 2048x2048 _BC, _N, _ORM
  - Outputs:
      * ArtSource/boss_s_gum_boss01.blend
      * Saved/BlenderExports/M2/SKM_CrowMxf_s_gum_boss01_Hero.{fbx,glb}
      * Saved/BlenderExports/M2/T_Boss_Gum01_{Body,Armor,Hair}_{BC,N,ORM}.png
      * ArtSource/Renders/M2_Boss_Gum01_Angles.png

Usage:
  "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --python Tools\Blender\remaster_boss_gum01.py
"""

from __future__ import annotations

import math
import os
import sys
from typing import Any

import bmesh
import bpy
import mathutils
import numpy as np


# ---------------------------------------------------------------------------
# Path, Scene & Image Helpers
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


# ---------------------------------------------------------------------------
# Procedural Noise & DirectX -Y Normal Map Utilities
# ---------------------------------------------------------------------------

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


def fbm_2d(u: np.ndarray, v: np.ndarray, base_period: int = 8, octaves: int = 4, seed: int = 71) -> np.ndarray:
    total = np.zeros_like(u, dtype=np.float32)
    amp = 0.5
    norm = 0.0
    period = base_period
    for i in range(octaves):
        total += amp * value_noise_2d(u, v, period, seed + i * 53)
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
    dy = (hu - hd) * strength
    dz = np.ones_like(height, dtype=np.float32)

    inv_len = 1.0 / np.sqrt(dx * dx + dy * dy + dz * dz + 1e-8)
    nx = dx * inv_len
    ny = dy * inv_len
    nz = dz * inv_len

    out = np.empty((height.shape[0], height.shape[1], 4), dtype=np.float32)
    out[..., 0] = np.clip(nx * 0.5 + 0.5, 0.0, 1.0)
    out[..., 1] = np.clip(ny * 0.5 + 0.5, 0.0, 1.0)
    out[..., 2] = np.clip(nz * 0.5 + 0.5, 0.0, 1.0)
    out[..., 3] = 1.0
    return out


def _downsample_mean_2d(arr: np.ndarray, target_h: int, target_w: int) -> np.ndarray:
    h, w = arr.shape[:2]
    fh = max(1, h // target_h)
    fw = max(1, w // target_w)
    if fh == 1 and fw == 1:
        return arr.copy()
    sub = arr[: target_h * fh, : target_w * fw]
    if arr.ndim == 2:
        return sub.reshape(target_h, fh, target_w, fw).mean(axis=(1, 3)).astype(np.float32)
    return sub.reshape(target_h, fh, target_w, fw, arr.shape[2]).mean(axis=(1, 3)).astype(np.float32)


# ---------------------------------------------------------------------------
# 1. Generate Boss 2K/4K PBR Texture Sets
#    Strict 4K cap check: only Body_BC and Body_N are 4096x4096 (2 <= 4 cap!)
# ---------------------------------------------------------------------------

def generate_boss_textures(out_dir: str) -> dict[str, tuple[str, str, str]]:
    paths: dict[str, tuple[str, str, str]] = {}

    # ------------------------------------------------------------------
    # Set A: Body (M_gum_boss01) -> 4096x4096 BC & N, 2048x2048 ORM
    #   UV regions (u, v in [0, 1]):
    #     - Skin/Muscles/Torso: u in [0.00, 0.50], v in [0.35, 1.00]
    #     - Face with Crimson Eyes & Brow: u in [0.00, 0.50], v in [0.00, 0.35]
    #     - Dark Hakama Cloth Weave + Battle Fray: u in [0.50, 1.00], v in [0.20, 1.00]
    #     - Crimson Waist Cord: u in [0.50, 1.00], v in [0.00, 0.20]
    # ------------------------------------------------------------------
    sz_b = 4096
    lin_b = (np.arange(sz_b, dtype=np.float32) + 0.5) / sz_b
    uu, vv = np.meshgrid(lin_b, lin_b)

    pore = fbm_2d(uu, vv, base_period=64, octaves=3, seed=401)
    skin_var = fbm_2d(uu, vv, base_period=12, octaves=4, seed=402)
    weave_u = np.sin(uu * 920.0) * 0.5 + 0.5
    weave_v = np.sin(vv * 920.0) * 0.5 + 0.5
    cloth_weave = weave_u * 0.5 + weave_v * 0.5

    bc_b = np.zeros((sz_b, sz_b, 4), dtype=np.float32)
    bc_b[..., 3] = 1.0
    h_b = np.full((sz_b, sz_b), 0.5, dtype=np.float32)
    ao_b = np.ones((sz_b, sz_b), dtype=np.float32)
    r_b = np.full((sz_b, sz_b), 0.52, dtype=np.float32)
    m_b = np.zeros((sz_b, sz_b), dtype=np.float32)

    # Skin/Torso (warm bronze martial artist skin + diagonal chest scar + subtle pectoral/ab contour)
    skin_mask = (uu < 0.50) & (vv >= 0.35)
    scar_d = np.abs((uu - 0.25) * 0.85 - (vv - 0.68) * 1.15)
    scar_len = (uu > 0.14) & (uu < 0.36) & (vv > 0.55) & (vv < 0.82)
    scar_mask = np.where(scar_len, np.exp(-((scar_d / 0.0075) ** 2)), 0.0)
    scar_stitch = np.where(scar_len, np.exp(-((scar_d / 0.022) ** 2)) * (np.sin((uu + vv) * 260.0) > 0.65).astype(np.float32), 0.0)

    # Subtle front torso muscle contour (centered at u=0.25)
    tu = (uu - 0.25) / 0.12
    tv = (vv - 0.37) / 0.61  # 0=waist .. 1=neck
    pec_crevice = np.exp(-(((tv - 0.64) / 0.022) ** 2)) * smoothstep(1.1, 0.2, np.abs(tu)) * 0.14
    linea_alba = np.exp(-((tu / 0.09) ** 2)) * smoothstep(0.10, 0.22, tv) * smoothstep(0.75, 0.60, tv) * 0.12
    ab_segs = np.exp(-(((np.sin(tv * 28.0)) / 0.22) ** 2)) * smoothstep(0.65, 0.20, np.abs(tu)) * smoothstep(0.14, 0.24, tv) * smoothstep(0.62, 0.50, tv) * 0.09
    muscle_shade = pec_crevice + linea_alba + ab_segs

    sk_r = 0.68 + 0.08 * skin_var - 0.18 * scar_mask + 0.08 * scar_stitch - muscle_shade * 0.65
    sk_g = 0.47 + 0.07 * skin_var - 0.24 * scar_mask + 0.05 * scar_stitch - muscle_shade * 0.55
    sk_b = 0.35 + 0.06 * skin_var - 0.20 * scar_mask + 0.04 * scar_stitch - muscle_shade * 0.45

    bc_b[..., 0] = np.where(skin_mask, np.clip(sk_r, 0.0, 1.0), bc_b[..., 0])
    bc_b[..., 1] = np.where(skin_mask, np.clip(sk_g, 0.0, 1.0), bc_b[..., 1])
    bc_b[..., 2] = np.where(skin_mask, np.clip(sk_b, 0.0, 1.0), bc_b[..., 2])
    h_b = np.where(skin_mask, 0.52 + 0.03 * pore - 0.22 * scar_mask + 0.10 * scar_stitch - 0.16 * muscle_shade, h_b)
    ao_b = np.where(skin_mask, np.clip(0.92 - 0.35 * scar_mask + 0.06 * skin_var - 0.45 * muscle_shade, 0.45, 1.0), ao_b)
    r_b = np.where(skin_mask, 0.48 + 0.08 * pore - 0.08 * scar_mask, r_b)

    # Face UV region (u in [0..0.50], v in [0..0.35]) with fierce almond crimson eyes, angled brows, nose shadow & crisp mouth
    face_mask = (uu < 0.50) & (vv < 0.35)
    fu = (uu - 0.25) / 0.14  # -1..+1 across front face width
    fv = (vv - 0.175) / 0.14  # -1..+1 vertically
    # Narrower fierce almond eyes (horizontally wider, vertically sharper)
    eye_l = np.sqrt(((fu - 0.32) / 0.14) ** 2 + ((fv + 0.01) / 0.052) ** 2)
    eye_r = np.sqrt(((fu + 0.32) / 0.14) ** 2 + ((fv + 0.01) / 0.052) ** 2)
    sclera = smoothstep(1.02, 0.72, np.minimum(eye_l, eye_r))
    # Upper eyelid heavy fierce shadow
    lid_l = smoothstep(0.03, -0.02, fv + 0.01 - 0.032 * (1.0 - ((fu - 0.32) / 0.15) ** 2)) * smoothstep(0.20, 0.12, np.abs(fu - 0.32))
    lid_r = smoothstep(0.03, -0.02, fv + 0.01 - 0.032 * (1.0 - ((fu + 0.32) / 0.15) ** 2)) * smoothstep(0.20, 0.12, np.abs(fu + 0.32))
    eyelids = np.clip(np.maximum(lid_l, lid_r), 0.0, 1.0)
    iris_l = np.sqrt(((fu - 0.31) / 0.058) ** 2 + ((fv + 0.015) / 0.052) ** 2)
    iris_r = np.sqrt(((fu + 0.31) / 0.058) ** 2 + ((fv + 0.015) / 0.052) ** 2)
    iris = smoothstep(1.02, 0.78, np.minimum(iris_l, iris_r)) * sclera
    pupil = smoothstep(0.45, 0.22, np.minimum(iris_l, iris_r)) * sclera

    # Separate angled fierce brows with clear glabella gap (|fu| in [0.10 .. 0.48])
    brow_y_l = 0.08 + 0.09 * np.clip((fu - 0.12) / 0.34, 0.0, 1.0)
    brow_y_r = 0.08 + 0.09 * np.clip((-fu - 0.12) / 0.34, 0.0, 1.0)
    brow_l = np.exp(-(((fv - brow_y_l) / 0.024) ** 2)) * smoothstep(0.09, 0.14, fu) * smoothstep(0.50, 0.42, fu)
    brow_r = np.exp(-(((fv - brow_y_r) / 0.024) ** 2)) * smoothstep(0.09, 0.14, -fu) * smoothstep(0.50, 0.42, -fu)
    brows = np.clip(np.maximum(brow_l, brow_r), 0.0, 1.0)
    nose_sh = np.exp(-((fu / 0.075) ** 2)) * smoothstep(0.08, -0.10, fv) * smoothstep(-0.34, -0.20, fv) * 0.12
    lip = np.exp(-(((fv + 0.48) / 0.022) ** 2)) * smoothstep(0.22, 0.12, np.abs(fu))
    jaw_shade = smoothstep(-0.38, -0.95, fv) * 0.16

    fc_r = 0.68 + 0.06 * skin_var - 0.18 * lip - 0.52 * brows - jaw_shade - nose_sh
    fc_g = 0.47 + 0.05 * skin_var - 0.22 * lip - 0.38 * brows - jaw_shade * 0.9 - nose_sh * 0.9
    fc_b = 0.36 + 0.05 * skin_var - 0.18 * lip - 0.28 * brows - jaw_shade * 0.8 - nose_sh * 0.8
    # Sclera & glowing crimson iris
    fc_r = fc_r * (1.0 - sclera) + 0.92 * sclera
    fc_g = fc_g * (1.0 - sclera) + 0.88 * sclera
    fc_b = fc_b * (1.0 - sclera) + 0.86 * sclera
    fc_r = fc_r * (1.0 - iris) + (0.96 - 0.86 * pupil) * iris
    fc_g = fc_g * (1.0 - iris) + (0.10 - 0.08 * pupil) * iris
    fc_b = fc_b * (1.0 - iris) + (0.08 - 0.06 * pupil) * iris
    # Crisp dark upper lash line on sclera top
    lash_line = np.clip(sclera * (1.0 - eyelids) * 0.75, 0.0, 1.0)
    fc_r *= (1.0 - lash_line * 0.65)
    fc_g *= (1.0 - lash_line * 0.75)
    fc_b *= (1.0 - lash_line * 0.75)

    bc_b[..., 0] = np.where(face_mask, np.clip(fc_r, 0.0, 1.0), bc_b[..., 0])
    bc_b[..., 1] = np.where(face_mask, np.clip(fc_g, 0.0, 1.0), bc_b[..., 1])
    bc_b[..., 2] = np.where(face_mask, np.clip(fc_b, 0.0, 1.0), bc_b[..., 2])
    h_b = np.where(face_mask, 0.52 + 0.02 * pore + 0.04 * brows - 0.06 * sclera, h_b)
    ao_b = np.where(face_mask, 0.90 - 0.18 * sclera, ao_b)
    r_b = np.where(face_mask, np.where(sclera > 0.3, 0.06, 0.48 + 0.06 * pore), r_b)

    # Dark Indigo-Charcoal Hakama Cloth Weave (u >= 0.50, v >= 0.20)
    cloth_mask = (uu >= 0.50) & (vv >= 0.20)
    fray_wave = np.sin(uu * 72.0) * 0.03 + 0.02 * skin_var
    hem_wear = smoothstep(0.28, 0.21, vv + fray_wave)
    cl_r = 0.045 + 0.035 * skin_var + 0.025 * cloth_weave + 0.14 * hem_wear
    cl_g = 0.050 + 0.035 * skin_var + 0.025 * cloth_weave + 0.14 * hem_wear
    cl_b = 0.082 + 0.045 * skin_var + 0.030 * cloth_weave + 0.15 * hem_wear

    bc_b[..., 0] = np.where(cloth_mask, cl_r, bc_b[..., 0])
    bc_b[..., 1] = np.where(cloth_mask, cl_g, bc_b[..., 1])
    bc_b[..., 2] = np.where(cloth_mask, cl_b, bc_b[..., 2])
    h_b = np.where(cloth_mask, 0.48 + 0.08 * cloth_weave + 0.04 * skin_var, h_b)
    ao_b = np.where(cloth_mask, 0.72 + 0.22 * cloth_weave, ao_b)
    r_b = np.where(cloth_mask, 0.80 + 0.10 * cloth_weave, r_b)

    # Crimson Waist Cord (u >= 0.50, v < 0.20)
    cord_mask = (uu >= 0.50) & (vv < 0.20)
    twist = np.sin((uu * 90.0 + vv * 45.0)) * 0.5 + 0.5
    bc_b[..., 0] = np.where(cord_mask, 0.62 + 0.20 * twist, bc_b[..., 0])
    bc_b[..., 1] = np.where(cord_mask, 0.07 + 0.05 * twist, bc_b[..., 1])
    bc_b[..., 2] = np.where(cord_mask, 0.06 + 0.04 * twist, bc_b[..., 2])
    h_b = np.where(cord_mask, 0.48 + 0.16 * twist, h_b)
    ao_b = np.where(cord_mask, 0.75 + 0.22 * twist, ao_b)
    r_b = np.where(cord_mask, 0.64 + 0.12 * (1.0 - twist), r_b)

    body_bc_p = os.path.join(out_dir, "T_Boss_Gum01_Body_BC.png")
    body_n_p = os.path.join(out_dir, "T_Boss_Gum01_Body_N.png")
    body_orm_p = os.path.join(out_dir, "T_Boss_Gum01_Body_ORM.png")

    save_rgba_png("T_Boss_Gum01_Body_BC", bc_b, body_bc_p, colorspace="sRGB", has_alpha=False)
    save_rgba_png("T_Boss_Gum01_Body_N", height_to_directx_normal(h_b, strength=3.4), body_n_p, colorspace="Non-Color", has_alpha=False)
    orm_b_full = np.empty((sz_b, sz_b, 4), dtype=np.float32)
    orm_b_full[..., 0] = np.clip(ao_b, 0.0, 1.0)
    orm_b_full[..., 1] = np.clip(r_b, 0.0, 1.0)
    orm_b_full[..., 2] = np.clip(m_b, 0.0, 1.0)
    orm_b_full[..., 3] = 1.0
    orm_b_2k = _downsample_mean_2d(orm_b_full, 2048, 2048)
    save_rgba_png("T_Boss_Gum01_Body_ORM", orm_b_2k, body_orm_p, colorspace="Non-Color", has_alpha=False)
    paths["body"] = (body_bc_p, body_n_p, body_orm_p)

    # Free 4K intermediates
    del bc_b, h_b, ao_b, r_b, m_b, orm_b_full, orm_b_2k

    # ------------------------------------------------------------------
    # Set B: Armor (M_gum_boss_amor01) -> 2048x2048 BC, N, ORM
    #   UV regions:
    #     - Forged Dark Steel Armor + Glowing Crimson Rune Cracks: u in [0.00, 0.55], v in [0.00, 1.00]
    #     - Brushed Crimson-Gold Trim & Chainmail: u in [0.55, 1.00], v in [0.50, 1.00]
    #     - Dark Leather Straps & Gauntlet Sigil: u in [0.55, 1.00], v in [0.00, 0.50]
    # ------------------------------------------------------------------
    sz_a = 2048
    lin_a = (np.arange(sz_a, dtype=np.float32) + 0.5) / sz_a
    uu_a, vv_a = np.meshgrid(lin_a, lin_a)

    hammer = fbm_2d(uu_a, vv_a, base_period=18, octaves=4, seed=410)
    crack_n = fbm_2d(uu_a, vv_a, base_period=9, octaves=4, seed=411)
    fine_a = fbm_2d(uu_a, vv_a, base_period=48, octaves=3, seed=412)

    bc_a = np.zeros((sz_a, sz_a, 4), dtype=np.float32)
    bc_a[..., 3] = 1.0
    h_a = np.full((sz_a, sz_a), 0.5, dtype=np.float32)
    ao_a = np.ones((sz_a, sz_a), dtype=np.float32)
    r_a = np.full((sz_a, sz_a), 0.30, dtype=np.float32)
    m_a = np.full((sz_a, sz_a), 0.90, dtype=np.float32)

    # Forged Dark Steel + Glowing Crimson Magma/Rune Cracks (u < 0.55)
    steel_m = uu_a < 0.55
    crack_band = np.abs(crack_n - 0.50)
    glow_crack = np.exp(-((crack_band / 0.018) ** 2)) * smoothstep(0.04, 0.14, np.sin(uu_a * 14.0 + vv_a * 12.0) * 0.5 + 0.5)
    glow_core = np.exp(-((crack_band / 0.007) ** 2)) * glow_crack

    st_r = 0.13 + 0.09 * hammer + 0.85 * glow_crack + 0.15 * glow_core
    st_g = 0.14 + 0.09 * hammer + 0.18 * glow_crack + 0.45 * glow_core
    st_b = 0.18 + 0.10 * hammer + 0.06 * glow_crack + 0.10 * glow_core

    bc_a[..., 0] = np.where(steel_m, np.clip(st_r, 0.0, 1.0), bc_a[..., 0])
    bc_a[..., 1] = np.where(steel_m, np.clip(st_g, 0.0, 1.0), bc_a[..., 1])
    bc_a[..., 2] = np.where(steel_m, np.clip(st_b, 0.0, 1.0), bc_a[..., 2])
    h_a = np.where(steel_m, 0.52 + 0.06 * hammer - 0.22 * glow_crack, h_a)
    ao_a = np.where(steel_m, np.clip(0.86 + 0.12 * hammer - 0.35 * glow_crack, 0.40, 1.0), ao_a)
    r_a = np.where(steel_m, np.clip(0.24 + 0.12 * fine_a - 0.06 * glow_crack, 0.15, 0.42), r_a)
    m_a = np.where(steel_m, np.where(glow_crack > 0.35, 0.15, 0.92), m_a)

    # Crimson-Gold Trim & Chainmail (u >= 0.55, v >= 0.50)
    trim_m = (uu_a >= 0.55) & (vv_a >= 0.50)
    is_chain = trim_m & (vv_a < 0.74)
    chain_rings = np.sin(uu_a * 280.0) * np.sin(vv_a * 280.0) * 0.5 + 0.5
    gold_trim = trim_m & (vv_a >= 0.74)

    bc_a[..., 0] = np.where(is_chain, 0.38 + 0.25 * chain_rings, bc_a[..., 0])
    bc_a[..., 1] = np.where(is_chain, 0.40 + 0.25 * chain_rings, bc_a[..., 1])
    bc_a[..., 2] = np.where(is_chain, 0.45 + 0.26 * chain_rings, bc_a[..., 2])
    h_a = np.where(is_chain, 0.38 + 0.26 * chain_rings, h_a)
    ao_a = np.where(is_chain, 0.52 + 0.45 * chain_rings, ao_a)
    r_a = np.where(is_chain, 0.26 + 0.10 * (1.0 - chain_rings), r_a)
    m_a = np.where(is_chain, 0.94, m_a)

    # Crimson-anodized & gold trim (v >= 0.74)
    trim_band = smoothstep(0.86, 0.88, vv_a)
    bc_a[..., 0] = np.where(gold_trim, np.where(trim_band > 0.5, 0.85, 0.58) + 0.06 * fine_a, bc_a[..., 0])
    bc_a[..., 1] = np.where(gold_trim, np.where(trim_band > 0.5, 0.64, 0.10) + 0.05 * fine_a, bc_a[..., 1])
    bc_a[..., 2] = np.where(gold_trim, np.where(trim_band > 0.5, 0.20, 0.10) + 0.03 * fine_a, bc_a[..., 2])
    h_a = np.where(gold_trim, 0.58 + 0.04 * fine_a, h_a)
    r_a = np.where(gold_trim, 0.22 + 0.06 * fine_a, r_a)
    m_a = np.where(gold_trim, 0.94, m_a)

    # Dark Gauntlet Leather & Red Rune Sigil (u >= 0.55, v < 0.50)
    gaunt_m = (uu_a >= 0.55) & (vv_a < 0.50)
    gu = (uu_a - 0.775) / 0.225
    gv = (vv_a - 0.25) / 0.25
    gr = np.sqrt(gu * gu + gv * gv)
    sigil_ring = np.exp(-(((gr - 0.42) / 0.055) ** 2)) + np.exp(-(((gr - 0.14) / 0.055) ** 2))
    sigil_arcs = np.exp(-(((np.abs(gu) - 0.28) / 0.045) ** 2)) * smoothstep(0.55, 0.35, np.abs(gv))
    sigil = np.clip(np.maximum(sigil_ring, sigil_arcs), 0.0, 1.0)

    bc_a[..., 0] = np.where(gaunt_m, 0.14 + 0.05 * fine_a + 0.72 * sigil, bc_a[..., 0])
    bc_a[..., 1] = np.where(gaunt_m, 0.15 + 0.05 * fine_a + 0.04 * sigil, bc_a[..., 1])
    bc_a[..., 2] = np.where(gaunt_m, 0.18 + 0.06 * fine_a + 0.03 * sigil, bc_a[..., 2])
    h_a = np.where(gaunt_m, 0.50 + 0.05 * fine_a + 0.06 * sigil, h_a)
    ao_a = np.where(gaunt_m, 0.78 + 0.15 * fine_a, ao_a)
    r_a = np.where(gaunt_m, 0.36 + 0.08 * fine_a - 0.10 * sigil, r_a)
    m_a = np.where(gaunt_m, 0.15 + 0.45 * sigil, m_a)

    armor_bc_p = os.path.join(out_dir, "T_Boss_Gum01_Armor_BC.png")
    armor_n_p = os.path.join(out_dir, "T_Boss_Gum01_Armor_N.png")
    armor_orm_p = os.path.join(out_dir, "T_Boss_Gum01_Armor_ORM.png")

    save_rgba_png("T_Boss_Gum01_Armor_BC", bc_a, armor_bc_p, colorspace="sRGB", has_alpha=False)
    save_rgba_png("T_Boss_Gum01_Armor_N", height_to_directx_normal(h_a, strength=4.2), armor_n_p, colorspace="Non-Color", has_alpha=False)
    orm_a = np.empty((sz_a, sz_a, 4), dtype=np.float32)
    orm_a[..., 0] = np.clip(ao_a, 0.0, 1.0)
    orm_a[..., 1] = np.clip(r_a, 0.0, 1.0)
    orm_a[..., 2] = np.clip(m_a, 0.0, 1.0)
    orm_a[..., 3] = 1.0
    save_rgba_png("T_Boss_Gum01_Armor_ORM", orm_a, armor_orm_p, colorspace="Non-Color", has_alpha=False)
    paths["armor"] = (armor_bc_p, armor_n_p, armor_orm_p)

    # ------------------------------------------------------------------
    # Set C: Hair (M_gum_boss_hair01) -> 2048x2048 BC, N, ORM
    # ------------------------------------------------------------------
    strand = fbm_2d(uu_a * 8.0, vv_a * 0.5, base_period=32, octaves=4, seed=420)
    strand_hi = np.sin(uu_a * 240.0 + strand * 5.0) * 0.5 + 0.5
    tip_grad = smoothstep(0.0, 0.85, vv_a)

    bc_h = np.zeros((sz_a, sz_a, 4), dtype=np.float32)
    bc_h[..., 0] = np.clip(0.10 + 0.14 * strand + 0.07 * strand_hi + 0.04 * tip_grad, 0.0, 1.0)
    bc_h[..., 1] = np.clip(0.055 + 0.08 * strand + 0.04 * strand_hi + 0.025 * tip_grad, 0.0, 1.0)
    bc_h[..., 2] = np.clip(0.030 + 0.045 * strand + 0.02 * strand_hi + 0.015 * tip_grad, 0.0, 1.0)
    bc_h[..., 3] = 1.0

    h_h = 0.45 + 0.22 * strand + 0.12 * strand_hi
    orm_h = np.empty((sz_a, sz_a, 4), dtype=np.float32)
    orm_h[..., 0] = np.clip(0.62 + 0.35 * tip_grad, 0.0, 1.0)
    orm_h[..., 1] = np.clip(0.38 + 0.12 * (1.0 - strand_hi), 0.0, 1.0)
    orm_h[..., 2] = 0.0
    orm_h[..., 3] = 1.0

    hair_bc_p = os.path.join(out_dir, "T_Boss_Gum01_Hair_BC.png")
    hair_n_p = os.path.join(out_dir, "T_Boss_Gum01_Hair_N.png")
    hair_orm_p = os.path.join(out_dir, "T_Boss_Gum01_Hair_ORM.png")
    save_rgba_png("T_Boss_Gum01_Hair_BC", bc_h, hair_bc_p, colorspace="sRGB", has_alpha=False)
    save_rgba_png("T_Boss_Gum01_Hair_N", height_to_directx_normal(h_h, strength=3.6), hair_n_p, colorspace="Non-Color", has_alpha=False)
    save_rgba_png("T_Boss_Gum01_Hair_ORM", orm_h, hair_orm_p, colorspace="Non-Color", has_alpha=False)
    paths["hair"] = (hair_bc_p, hair_n_p, hair_orm_p)

    return paths


# ---------------------------------------------------------------------------
# 2. Exact 55-Bone Armature Matching SKM_CrowMxf_s_gum_boss01_Skeleton
#    Derived 1:1 from Saved/BlenderExports/M2/s_gum_boss01_refskel.json (crow_mxf)
#    UE5 Coordinates: +X Left, +Y Forward, +Z Up
#    Blender Coordinates (axis_forward="X", axis_up="Z"): +X Left, -Y Forward, +Z Up
# ---------------------------------------------------------------------------

# (name, parent_index, location_ue_cm, rotation_xyzw_ue, scale_ue)
CROW_MXF_BONES: list[tuple[str, int, tuple[float, float, float], tuple[float, float, float, float], tuple[float, float, float]]] = [
    ("Scene_Root", -1, (0.18369331314963783, 15.12487195733058, 205.02406300534605), (0.0, 0.0, 0.0, 1.0), (0.11600602236159638, 0.11600602236159638, 0.11600602236159638)),
    ("Bip01", 0, (0.17573234163708146, 0.8034536867651543, 140.4430389404297), (0.0, 0.0, 0.7071063004234607, 0.7071072619493076), (0.9999998893671087, 0.9999998893671388, 0.9999999999999998)),
    ("Bip01_Pelvis", 1, (-84.28508407166898, -1.1134902605844987, -876.3565713660599), (-0.499999313349119, 0.5000000123008299, -0.4999999876981449, -0.5000006866509631), (0.8509803807117344, 0.8509803005931783, 0.8509802865620785)),
    ("Bip01_Spine", 2, (120.01203200096988, 0.0772217543352327, 0.00016205564747906465), (-2.080465874882949e-06, 6.738005229323107e-07, 0.00039815903794587033, -0.9999999207322959), (0.9999999653803225, 1.0000000595240464, 0.9999999999999256)),
    ("Bip01_Spine1", 3, (97.04599380492826, 0.13180375089215657, -3.0198066269804258e-12), (3.9353828355792597e-16, 1.1102230246251565e-16, 2.4283580788569958e-14, -1.0), (0.9999999653765944, 1.0000000000000002, 1.000000034623407)),
    ("Bip01_Spine2", 4, (165.50792394241736, 0.17385293194565055, -3.9784158190059316e-07), (2.006548385780072e-09, -1.679636982276911e-07, -0.05967712366858134, -0.9982177322160817), (0.9999999997575628, 0.9999999408970232, 1.0000000346233766)),
    ("Bip01_Neck", 5, (25.5111444449863, 0.010448768189297297, 3.329553521780326e-07), (2.212599756190592e-10, 2.8123499890009285e-07, 0.10098708569974083, -0.9948877366425792), (1.0000000728242477, 1.0000000727344462, 0.9999999060968563)),
    ("Bip01_Head", 6, (306.2636016699578, 39.14128492066451, -0.0001075086217383614), (-4.879910364685714e-10, -5.3518708520439175e-08, -0.0158668863338548, -0.9998741130352691), (1.000000028095334, 0.9999998609230253, 0.9999999271758054)),
    ("Bip01_L_Clavicle", 6, (190.41874225919244, 39.04929685654146, 82.6040349101639), (-0.6420394293594031, -0.08491389949144107, -0.7595215768073796, 0.06084385905776574), (0.999999986250048, 0.9999998911096399, 0.9999997669380368)),
    ("Bip01_L_UpperArm", 8, (132.99249946396452, 4.2367315788993665e-05, 2.3435183749143107e-05), (-0.06130927151882197, -0.09224047468150877, 0.021094287760776775, 0.9936236204319152), (1.0000000766118526, 1.0000000394895383, 1.0000002081449733)),
    ("Bip01_L_Forearm", 9, (303.1555832160115, -4.042037066165349e-06, -0.00016929106330110244), (-2.2402387221822367e-10, 4.1261999345015945e-10, 0.09657825017372576, 0.9953253948299426), (0.9999999315635105, 1.0000000503731574, 0.9999999058438027)),
    ("Bip01_L_Hand", 10, (313.0749088008549, 1.5246535012281015e-05, 0.00010192711634715579), (0.7037590528491058, -0.06581765455171223, 0.06576524824828246, 0.7043196461870725), (0.9999999037428228, 1.0000000154473716, 0.9999998917692114)),
    ("Bip01_L_Finger0", 11, (4.52129451651011, -13.407821390340402, -37.36536681503537), (-0.5559662879420688, 0.3132156542700772, 0.04045465263075947, 0.7688698600365399), (1.000000066336854, 0.9999999343095171, 0.9999999356546483)),
    ("Bip01_L_Finger01", 12, (74.08485044316092, -4.776631059577596e-05, 2.6179496970257787e-05), (1.170574986247841e-08, -1.7056208459487188e-09, -0.07647620198279731, 0.9970714069364774), (1.0000000783235548, 1.0000000641391538, 0.9999999964617533)),
    ("Bip01_L_Finger02", 13, (53.9770761981047, -2.7024810878018002e-05, -0.00018467087095075385), (-9.015447506588448e-09, 5.928836293439543e-09, -0.06817967829628283, 0.9976730584051147), (0.9999999366517942, 0.9999998905906509, 1.0000000054716534)),
    ("Bip01_L_Finger1", 11, (113.47574109474348, -8.003231301256442, -39.146077353316144), (0.0019740847566123553, 0.01920073269947853, -0.08198958831286826, 0.9964462565846005), (1.0000002069152232, 1.0000001035231185, 1.000000063272532)),
    ("Bip01_L_Finger11", 15, (44.68564909533903, 6.005658335084263e-05, -2.449853226949017e-05), (-1.828869503756047e-10, 4.169841971712883e-10, -0.0945614516953529, 0.9955190263642717), (0.9999999883614419, 0.9999999497798034, 0.9999999984977458)),
    ("Bip01_L_Finger12", 16, (39.13433627401703, 3.844582359135984e-05, -3.1725751270528235e-05), (-2.400495204609581e-08, 2.1183834682941823e-08, -0.05774821156125913, 0.9983311795498901), (1.0000000561270377, 0.9999999717482473, 0.9999999431611686)),
    ("Bip01_L_Finger2", 11, (114.7604154276248, -3.7416847693123145, -10.053895441856397), (0.0021221829959265684, 0.015410854434514062, -0.11163822011321743, 0.993627148237649), (1.0000000125783592, 1.0000001713803943, 0.9999999833901757)),
    ("Bip01_L_Finger21", 18, (45.65681554969334, 0.00011212774424507188, 2.576844977397741e-05), (2.525922024147753e-08, 8.749819764564126e-09, -0.08549164989295469, 0.9963388870251827), (1.0000001608115094, 0.9999999796905921, 0.9999999419737227)),
    ("Bip01_L_Finger22", 19, (42.601336066330035, -0.0002592890655961355, -1.460016498811001e-05), (7.294056864580458e-10, 1.9887662962639333e-08, -0.07461480556442249, 0.9972124301223803), (0.9999997397094835, 0.9999999235723857, 1.0000000201915356)),
    ("Bip01_L_Finger3", 11, (113.49717075144561, -7.284674276213288, 18.936297708003735), (0.0009250645888077417, 0.009611490660567322, -0.08746184239802014, 0.996121071771465), (1.0000000113049223, 1.0000000527393775, 1.0000000731301426)),
    ("Bip01_L_Finger31", 21, (43.04284565419643, -0.0003503070466592817, 1.499445012598244e-05), (6.780335215159085e-08, 2.1593177738921113e-08, -0.12726001717557286, 0.9918693906097054), (1.0000000013061363, 0.9999997655460316, 1.0000001508641414)),
    ("Bip01_L_Finger32", 22, (39.13426164510349, 9.720086069364697e-07, 6.459025172489419e-05), (-5.073067029838247e-08, 1.8638847295009836e-08, -0.0793884972860336, 0.9968437522995581), (1.0000000023700402, 0.9999997825912608, 1.000000127894943)),
    ("Bip01_L_Finger4", 11, (108.18496627678513, -13.629465947579966, 45.00915232751446), (0.002737526696248094, -0.02450588382321351, -0.09494297131835969, 0.9951772705417219), (0.999999991893393, 1.0000000460913148, 0.9999999105580695)),
    ("Bip01_L_Finger41", 24, (32.611783842946984, -0.00013136095233790002, -3.8183880946007775e-06), (-1.9827059811669545e-08, 3.507975691180443e-08, -0.09370684573792816, 0.9955998327952084), (1.0000000442104695, 1.0000000912514615, 0.999999993429329)),
    ("Bip01_L_Finger42", 25, (28.851247913060618, 5.848049831058688e-05, 3.556712435681675e-05), (6.270895365652342e-08, 4.157588985673894e-08, -0.10236994423884288, 0.9947463970864789), (0.9999998961614706, 1.0000000058258236, 0.9999999939547373)),
    ("Bip01_R_Clavicle", 6, (190.41888493078858, 39.048851264993644, -82.60426902096647), (-0.642039258579058, -0.08491179837925406, 0.7595218135214294, -0.06084563849918758), (1.0000000707827785, 0.9999998412532779, 0.9999999539611538)),
    ("Bip01_R_UpperArm", 27, (132.9925181207706, -4.455452766727319e-05, 0.0002399569385858058), (-0.06130928058912599, -0.09224047661393586, -0.02109437673520871, -0.9936236178039605), (0.9999999933541318, 1.0000000859138285, 1.000000023273318)),
    ("Bip01_R_Forearm", 28, (303.15562345661755, -1.2621085787589692e-05, -2.1712288855724182e-06), (-1.5602990346841078e-10, -2.1911879033590484e-09, -0.09657826506368043, -0.9953253933851429), (0.9999998322072612, 1.0000000505116142, 0.9999999998821839)),
    ("Bip01_R_Hand", 29, (313.0749330117295, -1.109591944992161e-05, -9.269683154400354e-05), (0.7037590615967959, -0.06581763328795191, -0.06576526307126061, -0.7043196380493291), (1.0000000025222158, 1.000000028848383, 0.9999998931378539)),
    ("Bip01_R_Finger0", 30, (4.5211737538423336, -13.407740144035607, 37.36533567968152), (-0.5559663064185941, 0.3132156574847228, -0.04045466099986378, -0.7688698449263469), (0.999999951192147, 1.0000000278868835, 0.9999999547117768)),
    ("Bip01_R_Finger01", 31, (74.08465294554993, -0.00011477706869378324, 3.086423916442982e-06), (8.672399132159113e-09, 1.4063919889784056e-09, 0.07647626029902824, -0.9970714024635725), (0.9999998744679027, 1.0000001373933598, 1.00000000376226)),
    ("Bip01_R_Finger02", 32, (53.97715958536011, -8.307104648608288e-06, -2.614696832381469e-05), (5.307793260467263e-09, 3.5800020135867686e-09, 0.0681796231048684, -0.9976730621768226), (0.9999998936591336, 0.9999999234832787, 1.0000000059910545)),
    ("Bip01_R_Finger1", 30, (113.47543406458982, -8.003296174632268, 39.14611241252608), (0.001974068177941213, 0.01920072426240272, 0.08198955966562657, -0.9964462591371724), (0.9999999792005952, 1.0000000096116282, 0.9999999525333647)),
    ("Bip01_R_Finger11", 34, (44.68570900305515, 6.780329542266372e-05, -3.0750818780234113e-06), (-2.075574928595003e-08, 4.9199341753403125e-09, 0.09456147121372975, -0.9955190245102775), (1.000000190416932, 0.9999999666940003, 1.0000000828669997)),
    ("Bip01_R_Finger12", 35, (39.13424200553983, 1.2587267406161118e-05, 6.552589546515719e-05), (1.112902980882069e-08, 4.687782738030388e-08, 0.05774823367220151, -0.9983311782708875), (0.9999999426582815, 0.9999999951221394, 1.0000001099859168)),
    ("Bip01_R_Finger2", 30, (114.76019078010822, -3.741794573489443, 10.053916171500887), (0.0021221272488350933, 0.0154108562303998, 0.11163820421101171, -0.9936271501155383), (0.9999999967950359, 0.999999983297177, 0.9999998945251046)),
    ("Bip01_R_Finger21", 37, (45.65673936981067, 9.433934771152508e-05, 2.564890273504261e-05), (3.3225397433334074e-08, 3.689596988175336e-08, 0.08549163497597867, -0.9963388883051447), (0.9999999974597998, 1.000000148539116, 0.9999999377360652)),
    ("Bip01_R_Finger22", 38, (42.60147222141697, 8.370837143445442e-05, 2.235179117349162e-05), (1.3420588529378111e-08, 2.0815852042055386e-08, 0.07461480267210482, -0.9972124303387933), (0.9999999613418001, 1.0000000088485752, 0.9999998345059986)),
    ("Bip01_R_Finger3", 30, (113.49700956888941, -7.284821492749671, -18.936252927790065), (0.0009250637514952587, 0.009611493828353274, 0.08746182125809746, -0.9961210735978131), (0.9999998351748881, 0.9999999595529856, 0.9999999224775299)),
    ("Bip01_R_Finger31", 40, (43.042791446004536, -0.00021622792232278698, -5.7469364733719885e-05), (-1.6039291561575908e-09, 1.9190598816217624e-08, 0.12726002598084862, -0.9918693894799625), (1.0000001220259624, 0.9999999193768571, 1.0000000000882339)),
    ("Bip01_R_Finger32", 41, (39.13411410176657, 2.474282752018553e-05, 2.5130649916604852e-05), (3.010318833096549e-08, 5.417594779733027e-08, 0.0793885088086995, -0.9968437513818941), (0.9999999371080586, 0.9999999956093215, 1.0000000749621147)),
    ("Bip01_R_Finger4", 30, (108.18449012464609, -13.629448181528048, -45.009118232585976), (0.002737522111778745, -0.02450590803860847, 0.09494295245571682, -0.9951772717575912), (1.0000000178798336, 1.0000000460888026, 0.9999999639212381)),
    ("Bip01_R_Finger41", 43, (32.61208476994213, -0.0002285454506534279, 4.511511662030898e-05), (-4.557213745259858e-08, 1.7305346515159026e-08, 0.09370685435289268, -0.9955998319843588), (1.0000001312116749, 0.9999998555194819, 0.9999998483119515)),
    ("Bip01_R_Finger42", 44, (28.851143426222947, 0.00013144441304291377, 4.5213139543420766e-05), (2.0042054127422663e-08, 2.8318610963140596e-08, 0.10236995870364501, -0.9947463955978997), (1.0000000067442696, 1.000000068161917, 1.0000001395535345)),
    ("Bip01_L_Thigh", 3, (-120.01194338360293, -0.1725284487731349, 111.16040384069592), (-0.006498819794230893, 0.9998839267226458, -0.0013012033378556297, -0.013718793418460551), (1.0000000812795042, 1.0000000072048503, 0.9999999309958488)),
    ("Bip01_L_Calf", 46, (536.5428110803483, 1.681840129386103e-05, -5.385820411873965e-05), (-4.849918924798582e-09, -7.301322546560132e-08, -0.09983342933232416, -0.9950041640052281), (1.0000000544318446, 0.9999998763006811, 0.999999716901808)),
    ("Bip01_L_Foot", 47, (558.607272573962, 2.4113492069766096e-05, 3.9735978685229156e-05), (-0.002657531316286281, -0.013521617172072339, -0.0937518542311111, 0.9955002226140302), (1.0000002019695533, 1.0000000545959813, 1.0000000514232599)),
    ("Bip01_R_Thigh", 3, (-120.0119678849795, -0.17314666386480937, -111.16041879937146), (0.006498859539935632, -0.9998839303118197, -0.0012983430596136076, -0.013718783990129598), (1.0000000807619982, 0.9999999201100767, 0.999999938706657)),
    ("Bip01_R_Calf", 49, (536.5427535916194, -1.413173770226095e-05, 3.888705935040093e-05), (8.549799333790187e-09, 1.3874484838805046e-08, -0.09983342770439393, -0.9950041641685683), (1.0000000529604507, 1.0000001775158232, 0.9999998221879925)),
    ("Bip01_R_Foot", 50, (558.6073068815879, 5.158890459266985e-05, 2.163650592024169e-05), (-0.0026574568961603927, -0.013521570173205544, 0.09375184940666924, -0.995500223905412), (1.0000000968227825, 0.9999998440251557, 1.000000042012376)),
    ("Bone03", 3, (14.08811582827525, -24.514091530753756, -157.8267696717222), (0.7013746566047816, -0.08984896898357911, 0.0904076001999495, 0.7013039424323799), (-0.9999999328253056, 0.9999999674497114, 3.1928137989107137)),
    ("Bone01", 3, (14.087997581594358, -24.513647024889764, 159.3239922706802), (-0.09040748111682635, 0.7013029341525269, -0.7013756644159336, -0.08984909166082446), (0.9999997506521688, 0.9999997852765514, 3.1928137989107346)),
    ("Bone05", 3, (-19.9790819731275, -136.37123302037602, -1.5146254779541124), (0.04706745622695632, -0.9988917131321216, 5.468692757075454e-07, -9.080705909436658e-09), (0.9999998944198876, 0.9999999301414763, 3.3775062360216968)),
]


def compute_crow_mxf_blender_transforms() -> list[dict[str, Any]]:
    """Convert UE5 crow_mxf bone transforms to Blender FBX local & world matrices."""
    out: list[dict[str, Any]] = []
    for idx, (bname, parent_idx, loc_ue, rot_xyzw, scale_ue) in enumerate(CROW_MXF_BONES):
        lx, ly, lz = loc_ue
        qx, qy, qz, qw = rot_xyzw
        sx, sy, sz = scale_ue

        # UE5 (X, Y, Z) <-> FBX/Blender (X, -Y, Z)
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
                "name": bname,
                "parent_index": parent_idx,
                "parent_name": None if parent_idx < 0 else CROW_MXF_BONES[parent_idx][0],
                "t_fbx": tuple(t_fbx),
                "r_fbx_deg": r_fbx_deg,
                "s_fbx": tuple(s_fbx),
                "loc_bl": loc_mat,
                "world_bl": world_mat,
            }
        )
    return out


CROW_MXF_TRANSFORMS = compute_crow_mxf_blender_transforms()
BONE_SPECS: list[tuple[str, str | None, tuple[float, float, float], tuple[float, float, float]]] = []
for _idx, _binfo in enumerate(CROW_MXF_TRANSFORMS):
    _head = _binfo["world_bl"].to_translation()
    _children = [c for c in CROW_MXF_TRANSFORMS if c["parent_index"] == _idx]
    _tail = None
    for _ch in _children:
        _diff = _ch["world_bl"].to_translation() - _head
        if _diff.length >= 2.0 and ("Finger" not in _binfo["name"] or _binfo["name"][-1].isdigit()):
            _tail = _head + _diff
            break
    if _tail is None:
        _x_axis = _binfo["world_bl"].to_3x3() @ mathutils.Vector((1.0, 0.0, 0.0))
        if _x_axis.length > 1e-6:
            _tail = _head + _x_axis.normalized() * 6.0
        else:
            _tail = _head + mathutils.Vector((0.0, 0.0, 6.0))
    BONE_SPECS.append((_binfo["name"], _binfo["parent_name"], tuple(_head), tuple(_tail)))


def create_boss_armature() -> bpy.types.Object:
    arm_data = bpy.data.armatures.new("SKM_CrowMxf_s_gum_boss01_Armature")
    arm_obj = bpy.data.objects.new("Armature", arm_data)
    bpy.context.scene.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")

    edit_bones: dict[str, bpy.types.EditBone] = {}
    for bname, parent_name, head_pt, tail_pt in BONE_SPECS:
        eb = arm_data.edit_bones.new(bname)
        eb.head = mathutils.Vector(head_pt)
        eb.tail = mathutils.Vector(tail_pt)
        if (eb.tail - eb.head).length < 0.5:
            eb.tail = eb.head + mathutils.Vector((0.0, 0.0, 4.0))
        if parent_name and parent_name in edit_bones:
            eb.parent = edit_bones[parent_name]
            eb.use_connect = False
        edit_bones[bname] = eb

    bpy.ops.object.mode_set(mode="OBJECT")
    assert len(arm_data.bones) == 55, f"Expected 55 bones, got {len(arm_data.bones)}"
    return arm_obj


# ---------------------------------------------------------------------------
# 3. Sculpted High-Detail Boss Mesh Builder (60,000 - 120,000 Tris)
# ---------------------------------------------------------------------------

def make_pbr_mat(name: str, bc_path: str, n_path: str, orm_path: str, emis_strength: float = 0.0) -> bpy.types.Material:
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


class BossMeshBuilder:
    """Builds multi-material skinned mesh into bmesh with per-vertex bone weights."""

    def __init__(self) -> None:
        self.bm = bmesh.new()
        self.uv_layer = self.bm.loops.layers.uv.new("UVMap")
        self.deform_layer = self.bm.verts.layers.deform.new("SkinWeights")
        self.bone_to_idx: dict[str, int] = {b[0]: idx for idx, b in enumerate(BONE_SPECS)}

    def add_vert(self, pos: tuple[float, float, float] | mathutils.Vector, weights: dict[str, float]) -> bmesh.types.BMVert:
        # Rotate legacy (+X_old Front, +Y_old Left, +Z_old Up) to crow_mxf Blender space:
        #   X_bl = +Y_old + 0.18   (UE5 +X Left)
        #   Y_bl = -X_old - 5.38   (UE5 +Y Front = -Y_bl)
        #   Z_bl =  Z_old * 0.988  (soles stay Z=0, Head=190.37, Pelvis=119.65)
        px = float(pos[1]) + 0.18
        py = -float(pos[0]) - 5.38
        pz = float(pos[2]) * 0.988
        v = self.bm.verts.new((px, py, pz))
        total = sum(max(0.0, w) for w in weights.values())
        if total <= 1e-6:
            v[self.deform_layer][self.bone_to_idx["Bip01_Pelvis"]] = 1.0
        else:
            # Keep top 4 influences normalized
            items = sorted(((b, w) for b, w in weights.items() if w > 1e-4 and b in self.bone_to_idx), key=lambda x: -x[1])[:4]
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
        rings: list[tuple[list[mathutils.Vector], dict[str, float]]],
        u_range: tuple[float, float],
        v_range: tuple[float, float],
        mat_idx: int,
        cap_start: bool = True,
        cap_end: bool = True,
        u_shift_half: bool = False,
    ) -> None:
        """
        If u_shift_half=True, index j=0 (ang=0, +X front) maps to center of u_range (0.5*(u0+u1)),
        and the UV seam sits cleanly on the back (-X, j=n_p//2)!
        """
        n_r = len(rings)
        n_p = len(rings[0][0])
        v_rings: list[list[bmesh.types.BMVert]] = []
        for pts, w in rings:
            v_rings.append([self.add_vert(p, w) for p in pts])

        u0, u1 = u_range
        v0, v1 = v_range
        for i in range(n_r - 1):
            va = v0 + (v1 - v0) * (i / max(n_r - 1, 1))
            vb = v0 + (v1 - v0) * ((i + 1) / max(n_r - 1, 1))
            for j in range(n_p):
                jn = (j + 1) % n_p
                if u_shift_half:
                    # j in [0..n_p/2) -> +X front to +Y left -> u in [0.5..1.0]
                    # j in [n_p/2..n_p) -> -X back to -Y right -> u in [0.0..0.5]
                    half = n_p // 2
                    if j < half:
                        fa = 0.5 + (j / float(n_p))
                        fb = 0.5 + ((j + 1) / float(n_p))
                    else:
                        fa = (j - half) / float(n_p)
                        fb = (j + 1 - half) / float(n_p)
                    ua = u0 + (u1 - u0) * fa
                    ub = u0 + (u1 - u0) * fb
                else:
                    ua = u0 + (u1 - u0) * (j / n_p)
                    ub = u0 + (u1 - u0) * ((j + 1) / n_p)
                self.add_quad(
                    v_rings[i][j], v_rings[i][jn], v_rings[i + 1][jn], v_rings[i + 1][j],
                    ((ua, va), (ub, va), (ub, vb), (ua, vb)),
                    mat_idx,
                )

        if cap_start:
            c = sum(rings[0][0], mathutils.Vector((0.0, 0.0, 0.0))) / n_p
            cv = self.add_vert(c, rings[0][1])
            um = 0.5 * (u0 + u1)
            for j in range(n_p):
                jn = (j + 1) % n_p
                self.add_tri(cv, v_rings[0][jn], v_rings[0][j], ((um, v0), (um + 0.05, v0), (um - 0.05, v0)), mat_idx)

        if cap_end:
            c = sum(rings[-1][0], mathutils.Vector((0.0, 0.0, 0.0))) / n_p
            cv = self.add_vert(c, rings[-1][1])
            um = 0.5 * (u0 + u1)
            for j in range(n_p):
                jn = (j + 1) % n_p
                self.add_tri(cv, v_rings[-1][j], v_rings[-1][jn], ((um, v1), (um - 0.05, v1), (um + 0.05, v1)), mat_idx)

    def add_curved_plate(
        self,
        grid_pts: list[list[mathutils.Vector]],
        weights: dict[str, float],
        thickness: float,
        u_range: tuple[float, float],
        v_range: tuple[float, float],
        mat_idx: int,
    ) -> None:
        """Extrudes a curved 2D surface grid into a beveled double-sided armor plate."""
        nr = len(grid_pts)
        nc = len(grid_pts[0])

        # Compute approximate surface normals
        normals: list[list[mathutils.Vector]] = []
        for r in range(nr):
            row_n = []
            for c in range(nc):
                p = grid_pts[r][c]
                pr = grid_pts[min(r + 1, nr - 1)][c] - grid_pts[max(r - 1, 0)][c]
                pc = grid_pts[r][min(c + 1, nc - 1)] - grid_pts[r][max(c - 1, 0)]
                n = pr.cross(pc)
                if n.length < 1e-6:
                    n = mathutils.Vector((1.0, 0.0, 0.0))
                else:
                    n.normalize()
                row_n.append(n)
            normals.append(row_n)

        front_v: list[list[bmesh.types.BMVert]] = []
        back_v: list[list[bmesh.types.BMVert]] = []
        for r in range(nr):
            fr_row, bk_row = [], []
            for c in range(nc):
                p = grid_pts[r][c]
                n = normals[r][c]
                # Taper thickness subtly at rim
                edge_t = 1.0 - 0.35 * (1.0 if (r in (0, nr - 1) or c in (0, nc - 1)) else 0.0)
                fr_row.append(self.add_vert(p + n * (0.5 * thickness * edge_t), weights))
                bk_row.append(self.add_vert(p - n * (0.5 * thickness * edge_t), weights))
            front_v.append(fr_row)
            back_v.append(bk_row)

        u0, u1 = u_range
        v0, v1 = v_range
        for r in range(nr - 1):
            va = v0 + (v1 - v0) * (r / (nr - 1))
            vb = v0 + (v1 - v0) * ((r + 1) / (nr - 1))
            for c in range(nc - 1):
                ua = u0 + (u1 - u0) * (c / (nc - 1))
                ub = u0 + (u1 - u0) * ((c + 1) / (nc - 1))
                self.add_quad(front_v[r][c], front_v[r][c + 1], front_v[r + 1][c + 1], front_v[r + 1][c], ((ua, va), (ub, va), (ub, vb), (ua, vb)), mat_idx)
                self.add_quad(back_v[r][c], back_v[r + 1][c], back_v[r + 1][c + 1], back_v[r][c + 1], ((ua, va), (ua, vb), (ub, vb), (ub, va)), mat_idx)

        # Stitch perimeter rim cleanly
        for c in range(nc - 1):
            self.add_quad(front_v[0][c], back_v[0][c], back_v[0][c + 1], front_v[0][c + 1], ((u0, v0), (u0, v0), (u1, v0), (u1, v0)), mat_idx)
            self.add_quad(front_v[-1][c], front_v[-1][c + 1], back_v[-1][c + 1], back_v[-1][c], ((u0, v1), (u1, v1), (u1, v1), (u0, v1)), mat_idx)
        for r in range(nr - 1):
            self.add_quad(front_v[r][0], front_v[r + 1][0], back_v[r + 1][0], back_v[r][0], ((u0, v0), (u0, v1), (u0, v1), (u0, v0)), mat_idx)
            self.add_quad(front_v[r][-1], back_v[r][-1], back_v[r + 1][-1], front_v[r + 1][-1], ((u1, v0), (u1, v0), (u1, v1), (u1, v1)), mat_idx)


def spine_weights(z: float) -> dict[str, float]:
    if z < 130.0:
        t = np.clip((z - 118.0) / 12.0, 0.0, 1.0)
        return {"Bip01_Pelvis": 1.0 - t, "Bip01_Spine": t}
    if z < 143.0:
        t = (z - 130.0) / 13.0
        return {"Bip01_Spine": 1.0 - t, "Bip01_Spine1": t}
    if z < 160.0:
        t = (z - 143.0) / 17.0
        return {"Bip01_Spine1": 1.0 - t, "Bip01_Spine2": t}
    if z < 181.0:
        t = (z - 160.0) / 21.0
        return {"Bip01_Spine2": 1.0 - t, "Bip01_Neck": t}
    t = np.clip((z - 181.0) / 11.0, 0.0, 1.0)
    return {"Bip01_Neck": 1.0 - t, "Bip01_Head": t}


def build_boss_geometry(tex_paths: dict[str, tuple[str, str, str]], arm_obj: bpy.types.Object) -> tuple[bpy.types.Object, int]:
    b = BossMeshBuilder()

    # Material indices: 0=M_gum_boss01 (Body/Hakama), 1=M_gum_boss_amor01 (Armor), 2=M_gum_boss_hair01 (Hair)
    MAT_BODY = 0
    MAT_ARMOR = 1
    MAT_HAIR = 2

    # ------------------------------------------------------------------
    # 1. Sculpted Muscular Torso & Neck (Z = 118 .. 193 cm)
    # ------------------------------------------------------------------
    n_tor_z = 64
    n_tor_seg = 56
    torso_rings = []
    for iz in range(n_tor_z + 1):
        t = iz / n_tor_z
        zv = 118.0 + t * 75.0
        if t < 0.25:
            rx = 12.2 - 1.0 * (t / 0.25)
            ry = 17.8 - 1.4 * (t / 0.25)
        elif t < 0.72:
            ct = (t - 0.25) / 0.47
            rx = 11.2 + 5.0 * math.sin(ct * math.pi * 0.75)
            ry = 16.4 + 11.2 * (ct ** 0.75)
        elif t < 0.85:
            nt = (t - 0.72) / 0.13
            rx = 14.8 * (1.0 - 0.52 * nt)
            ry = 27.6 * (1.0 - 0.68 * nt)
        else:
            ht = (t - 0.85) / 0.15
            rx = 7.1 + 0.4 * math.sin(ht * math.pi)
            ry = 8.8 - 0.6 * ht

        ring = []
        for ip in range(n_tor_seg):
            ang = (ip / n_tor_seg) * 2.0 * math.pi  # 0=+X front, pi/2=+Y left, -pi/2=-Y right
            ca, sa = math.cos(ang), math.sin(ang)
            chest_bump = 1.8 * max(0.0, ca) * math.exp(-(((t - 0.66) / 0.11) ** 2)) * (0.3 + 0.7 * abs(sa))
            abs_bump = 0.85 * max(0.0, ca) * (math.sin(t * 42.0) * 0.5 + 0.5) * math.exp(-(((t - 0.36) / 0.18) ** 2)) * (1.0 - abs(sa) * 0.7)
            spine_furrow = -1.1 * max(0.0, -ca) * math.exp(-((sa / 0.25) ** 2)) * (1.0 - abs(t - 0.55) * 1.4)
            px = ca * rx + chest_bump + abs_bump - spine_furrow
            py = sa * ry
            ring.append(mathutils.Vector((px, py, zv)))
        torso_rings.append((ring, spine_weights(zv)))
    b.loft_tube(torso_rings, (0.02, 0.48), (0.37, 0.98), MAT_BODY, cap_start=True, cap_end=True, u_shift_half=True)

    # ------------------------------------------------------------------
    # 2. Sculpted Head (Tapered V-Jawline, Chin, Cheekbones, Brow Ridge, Nose)
    #    Z = 188 .. 219 cm -> u_shift_half=True puts +X front face dead center in [0.11..0.39]
    # ------------------------------------------------------------------
    n_hz = 40
    n_hp = 44
    head_rings = []
    for iz in range(n_hz + 1):
        t = iz / n_hz
        zv = 188.0 + t * 31.0
        if t < 0.14:
            # Neck-to-chin undercut
            nt = t / 0.14
            rx = 5.4 + 2.8 * (nt ** 1.2)
            ry = 6.0 + 1.2 * nt
            x_shift = 1.2 + 2.2 * (nt ** 1.3)
        elif t < 0.56:
            mt = (t - 0.14) / 0.42
            rx = 8.2 + 2.4 * math.sin(mt * math.pi * 0.78)
            ry = 7.2 + 2.2 * (mt ** 0.7)
            x_shift = 3.4 - 1.8 * mt
        else:
            ct = (t - 0.56) / 0.44
            rx = 10.4 * math.cos(ct * math.pi * 0.48)
            ry = 9.2 * math.cos(ct * math.pi * 0.48)
            x_shift = 1.6 * (1.0 - ct)

        ring = []
        for ip in range(n_hp):
            ang = (ip / n_hp) * 2.0 * math.pi
            ca, sa = math.cos(ang), math.sin(ang)
            # Taper front jaw cleanly into V-chin (t in [0.12..0.34])
            chin_v = (1.0 - 0.28 * (abs(sa) ** 1.4)) if (t < 0.36 and ca > 0.0) else 1.0
            nose = 2.4 * max(0.0, ca) * math.exp(-((sa / 0.14) ** 2)) * math.exp(-(((t - 0.40) / 0.10) ** 2))
            brow = 1.3 * max(0.0, ca) * math.exp(-(((t - 0.55) / 0.05) ** 2)) * (1.0 - abs(sa) * 0.35)
            eye_socket = -1.0 * max(0.0, ca) * math.exp(-(((abs(sa) - 0.33) / 0.13) ** 2)) * math.exp(-(((t - 0.48) / 0.05) ** 2))
            ring.append(mathutils.Vector((x_shift + ca * rx * chin_v + nose + brow + eye_socket, sa * ry * chin_v, zv)))
        head_rings.append((ring, {"Bip01_Head": 1.0}))
    b.loft_tube(head_rings, (0.02, 0.48), (0.02, 0.33), MAT_BODY, cap_start=True, cap_end=True, u_shift_half=True)

    # ------------------------------------------------------------------
    # 3. Arms, Muscular Shoulders, Forearms, Hands & 5 Sculpted Fingers (Both Sides)
    # ------------------------------------------------------------------
    for side in (1.0, -1.0):  # +1=Left (+Y), -1=Right (-Y)
        pref = "Bip01_L_" if side > 0 else "Bip01_R_"

        def arm_w(y_abs: float) -> dict[str, float]:
            if y_abs < 22.0:
                t = np.clip((y_abs - 12.0) / 10.0, 0.0, 1.0)
                return {pref + "Clavicle": 1.0 - t, pref + "UpperArm": t}
            if y_abs < 52.0:
                t = (y_abs - 22.0) / 30.0
                return {pref + "UpperArm": 1.0 - t, pref + "Forearm": t}
            if y_abs < 83.0:
                t = (y_abs - 52.0) / 31.0
                return {pref + "Forearm": 1.0 - t, pref + "Hand": t}
            return {pref + "Hand": 1.0}

        # Arm tube from shoulder (Y=14) to wrist (Y=84)
        arm_rings = []
        n_arm_y = 40
        n_arm_p = 28
        for iy in range(n_arm_y + 1):
            at = iy / n_arm_y
            y_abs = 14.0 + at * 70.0
            # Centerline matches b_gum_boss01 arm curve
            x_c = -2.94 + 6.02 * max(0.0, (y_abs - 51.5) / 31.0)
            z_c = 179.0 + 1.1 * at
            # Deltoid swell (at ~0.18), bicep/tricep (at ~0.42), elbow (at ~0.55), forearm muscle (at ~0.72), wrist (1.0)
            rad_z = (
                7.2 * math.exp(-(((at - 0.14) / 0.14) ** 2))
                + 5.6 * math.exp(-(((at - 0.40) / 0.16) ** 2))
                + 4.7 * math.exp(-(((at - 0.72) / 0.18) ** 2))
                + 3.2
            ) * 0.72
            rad_x = rad_z * 1.08
            ring = []
            for ip in range(n_arm_p):
                ang = (ip / n_arm_p) * 2.0 * math.pi
                ring.append(mathutils.Vector((x_c + math.cos(ang) * rad_x, side * y_abs, z_c + math.sin(ang) * rad_z)))
            arm_rings.append((ring, arm_w(y_abs)))
        # Upper arm skin (y < 52), Forearm armored sleeve (y >= 52)
        b.loft_tube(arm_rings[:24], (0.04, 0.46), (0.40, 0.94), MAT_BODY, cap_start=True, cap_end=False)
        b.loft_tube(arm_rings[23:], (0.56, 0.98), (0.02, 0.48), MAT_ARMOR, cap_start=False, cap_end=True)

        # Gauntlet Palm + 5 Sculpted Articulated Fingers (matching Finger0..4 bones!)
        palm_rings = []
        for ipm in range(8):
            pt = ipm / 7.0
            y_abs = 83.0 + pt * 11.5
            x_c = 3.08 + 0.6 * pt
            z_c = 180.0 - 0.8 * pt
            rx = 5.4 - 0.6 * pt
            rz = 2.1 - 0.4 * pt
            ring = []
            for k in range(20):
                ang = (k / 20.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((x_c + math.cos(ang) * rx, side * y_abs, z_c + math.sin(ang) * rz)))
            palm_rings.append((ring, {pref + "Hand": 1.0}))
        b.loft_tube(palm_rings, (0.56, 0.98), (0.02, 0.48), MAT_ARMOR, cap_start=True, cap_end=True)

        # 5 Fingers (Thumb Finger0, Index..Pinky Finger1..4)
        finger_defs = [
            ("Finger0", (7.2, side * 84.0, 178.8), (16.2, side * 92.0, 173.8), 1.15),
            ("Finger1", (6.9, side * 93.8, 179.5), (6.9, side * 106.0, 177.6), 0.95),
            ("Finger2", (4.0, side * 94.0, 179.8), (4.0, side * 106.8, 177.9), 0.98),
            ("Finger3", (1.2, side * 93.8, 179.5), (1.2, side * 105.6, 177.6), 0.92),
            ("Finger4", (-1.5, side * 93.0, 178.9), (-1.5, side * 102.0, 177.0), 0.82),
        ]
        for fname, p_start, p_end, f_rad in finger_defs:
            ps = mathutils.Vector(p_start)
            pe = mathutils.Vector(p_end)
            f_dir = (pe - ps).normalized()
            up_v = mathutils.Vector((0.0, 0.0, 1.0))
            u_ax = f_dir.cross(up_v).normalized()
            v_ax = u_ax.cross(f_dir).normalized()
            f_rings = []
            for iseg in range(10):
                ft = iseg / 9.0
                c_pt = ps.lerp(pe, ft)
                r_f = f_rad * (1.0 - 0.35 * ft)
                b_name = pref + (fname if ft < 0.35 else (fname + "1" if ft < 0.70 else fname + "2"))
                ring = []
                for k in range(12):
                    ka = (k / 12.0) * 2.0 * math.pi
                    ring.append(c_pt + u_ax * (math.cos(ka) * r_f) + v_ax * (math.sin(ka) * r_f))
                f_rings.append((ring, {b_name: 1.0}))
            b.loft_tube(f_rings, (0.58, 0.95), (0.04, 0.45), MAT_ARMOR, cap_start=True, cap_end=True)

    # ------------------------------------------------------------------
    # 4. Pleated Dark Hakama / Gi Trousers + Crimson Cord + Barefoot Legs & Toes (Z = 0 .. 124)
    # ------------------------------------------------------------------
    for side in (1.0, -1.0):
        pref = "Bip01_L_" if side > 0 else "Bip01_R_"

        def leg_w(z: float) -> dict[str, float]:
            if z > 68.0:
                t = np.clip((z - 68.0) / 53.0, 0.0, 1.0)
                return {pref + "Thigh": 1.0 - t * 0.15, "Bip01_Pelvis": t * 0.15}
            if z > 13.0:
                t = (z - 13.0) / 55.0
                return {pref + "Calf": 1.0 - t, pref + "Thigh": t}
            return {pref + "Foot": 1.0}

        # Baggy pleated Hakama leg (Z = 34 .. 123 cm)
        hak_rings = []
        n_hz_leg = 36
        n_hp_leg = 36
        for iz in range(n_hz_leg + 1):
            lt = iz / n_hz_leg
            zv = 34.0 + lt * 89.0
            y_c = side * (13.8 - 2.6 * lt)
            x_c = 0.6 * math.sin(lt * math.pi)
            rad_x = 13.8 - 2.8 * (1.0 - lt) + 1.5 * math.sin(lt * math.pi)
            rad_y = 12.8 - 2.2 * (1.0 - lt) + 1.2 * math.sin(lt * math.pi)
            ring = []
            for ip in range(n_hp_leg):
                ang = (ip / n_hp_leg) * 2.0 * math.pi
                # 7 crisp vertical pleated cloth folds
                pleat = 1.45 * math.cos(7.0 * ang + lt * 1.2) * (1.0 - 0.5 * lt)
                ring.append(mathutils.Vector((x_c + math.cos(ang) * (rad_x + pleat), y_c + math.sin(ang) * (rad_y + pleat), zv)))
            hak_rings.append((ring, leg_w(zv)))
        b.loft_tube(hak_rings, (0.52, 0.98), (0.22, 0.98), MAT_BODY, cap_start=True, cap_end=True)

        # Bare Lower Shin & Ankle (Z = 8 .. 40 cm)
        shin_rings = []
        for iz in range(18):
            st = iz / 17.0
            zv = 8.0 + st * 32.0
            y_c = side * 14.1
            x_c = -9.5 + 7.5 * st
            r_sh = 4.6 + 2.4 * math.sin(st * math.pi * 0.8)
            ring = []
            for ip in range(24):
                ang = (ip / 24.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((x_c + math.cos(ang) * (r_sh * 1.15), y_c + math.sin(ang) * r_sh, zv)))
            shin_rings.append((ring, leg_w(zv)))
        b.loft_tube(shin_rings, (0.04, 0.46), (0.40, 0.94), MAT_BODY, cap_start=True, cap_end=True)

        # Barefoot Sole Flush at Z = 0.0 cm + 5 Toes
        foot_rings = []
        for ift in range(12):
            ft = ift / 11.0
            x_p = -11.5 + ft * 22.0
            y_c = side * 14.1
            z_bot = 0.0  # Strictly flush on Z = 0.0!
            z_top = 8.5 * (1.0 - 0.58 * (ft ** 1.1))
            half_y = 4.4 + 1.2 * math.sin(ft * math.pi * 0.8)
            ring = []
            for ip in range(20):
                ang = (ip / 20.0) * 2.0 * math.pi
                sa = math.sin(ang)
                ca = math.cos(ang)
                # Flat sole bottom (sa < 0 clamps to z_bot = 0.0)
                zv = z_bot if sa < 0.0 else (z_bot + sa * z_top)
                ring.append(mathutils.Vector((x_p, y_c + ca * half_y, zv)))
            foot_rings.append((ring, {pref + "Foot": 1.0}))
        b.loft_tube(foot_rings, (0.04, 0.46), (0.40, 0.94), MAT_BODY, cap_start=True, cap_end=True)

        # 5 Sculpted Toes flush at Z = 0.0
        for itoe in range(5):
            ty = side * (10.5 + itoe * 1.8)
            tlen = 4.6 - itoe * 0.5
            trad = 0.95 - itoe * 0.10
            toe_rings = []
            for iseg in range(6):
                tt = iseg / 5.0
                xp = 10.2 + tt * tlen
                r_eff = trad * (1.0 - 0.35 * tt)
                ring = []
                for k in range(12):
                    ka = (k / 12.0) * 2.0 * math.pi
                    zv = max(0.0, r_eff + math.sin(ka) * r_eff)
                    ring.append(mathutils.Vector((xp, ty + math.cos(ka) * r_eff, zv)))
                toe_rings.append((ring, {pref + "Foot": 1.0}))
            b.loft_tube(toe_rings, (0.04, 0.46), (0.40, 0.94), MAT_BODY, cap_start=True, cap_end=True)

    # Crimson Waist Belt & Knotted Sash Cord (Z = 116 .. 125)
    belt_rings = []
    for iz in range(10):
        bt = iz / 9.0
        zv = 117.0 + bt * 7.0
        bulge = 1.0 + 0.06 * math.sin(bt * math.pi)
        ring = []
        for ip in range(44):
            ang = (ip / 44.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((math.cos(ang) * 14.2 * bulge, math.sin(ang) * 19.2 * bulge, zv)))
        belt_rings.append((ring, {"Bip01_Pelvis": 1.0}))
    b.loft_tube(belt_rings, (0.52, 0.98), (0.02, 0.18), MAT_BODY, cap_start=True, cap_end=True)

    # 2 Hanging Front Crimson Sash Cord Tails
    for c_sign in (-1.0, 1.0):
        cord_rings = []
        for ic in range(14):
            ct = ic / 13.0
            xp = 14.5 + ct * 2.2
            yp = c_sign * (2.2 + ct * 2.8)
            zp = 119.0 - ct * 24.0
            rc = 1.15 * (1.0 - 0.3 * ct)
            ring = []
            for k in range(12):
                ka = (k / 12.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((xp + math.cos(ka) * rc, yp + math.sin(ka) * rc, zp)))
            cord_rings.append((ring, {"Bip01_Pelvis": 1.0 - ct * 0.5, "Bone05": ct * 0.5}))
        b.loft_tube(cord_rings, (0.52, 0.98), (0.02, 0.18), MAT_BODY, cap_start=True, cap_end=True)

    # ------------------------------------------------------------------
    # 5. Hero Boss Armor Plates (M_gum_boss_amor01):
    #    - Multi-tier Demon-General Shoulder Pauldrons
    #    - Horned Brow Crown (framing face cleanly)
    #    - Armored Collar + Chainmail Straps
    #    - Forearm Vambraces & Elbow Guards
    #    - 3 Waist Tassets (Bone01 Left, Bone03 Right, Bone05 Back)
    #    - Armored Shin Greaves
    # ------------------------------------------------------------------
    # A) Multi-Tier Layered Shoulder Pauldrons (seated directly on shoulders, zero floating spikes!)
    for side in (1.0, -1.0):
        pref = "Bip01_L_" if side > 0 else "Bip01_R_"
        pw = {pref + "Clavicle": 0.4, pref + "UpperArm": 0.6}
        for tier in range(3):
            y_in = 13.0 + tier * 7.2
            y_out = 26.5 + tier * 8.0
            z_top = 188.5 - tier * 2.8
            grid = []
            nr, nc = 14, 18
            for r in range(nr):
                rt = r / (nr - 1)
                y_p = side * (y_in + (y_out - y_in) * rt)
                # Arch cleanly over the deltoid (arm centerline at Z~179.5, radius~7.5 -> top Z~187)
                z_arch = z_top - 6.5 * (rt ** 1.35) + (1.6 * math.sin(rt * math.pi) if tier == 0 else 0.0)
                row = []
                for c in range(nc):
                    ct = -1.0 + 2.0 * (c / (nc - 1))  # -1 back .. +1 front
                    ang = ct * math.pi * 0.46
                    rad_arc = 10.6 + tier * 0.7 - 1.8 * rt
                    xp = -2.2 + math.sin(ang) * rad_arc
                    zp = z_arch - (1.0 - math.cos(ang)) * rad_arc * 0.78
                    row.append(mathutils.Vector((xp, y_p, zp)))
                grid.append(row)
            b.add_curved_plate(grid, pw, thickness=1.65, u_range=(0.02, 0.52), v_range=(0.05, 0.95), mat_idx=MAT_ARMOR)

        # Pauldron Spike Finial seated solidly into top tier (dark forged steel + crack texture)
        sp_rings = []
        for isp in range(10):
            st = isp / 9.0
            c_pt = mathutils.Vector((-2.2, side * (20.0 + st * 7.5), 185.0 + st * 15.5))
            r_sp = 2.8 * (1.0 - 0.88 * st)
            ring = []
            for k in range(16):
                ka = (k / 16.0) * 2.0 * math.pi
                ring.append(c_pt + mathutils.Vector((math.cos(ka) * r_sp, math.sin(ka) * r_sp, 0.0)))
            sp_rings.append((ring, pw))
        b.loft_tube(sp_rings, (0.04, 0.52), (0.04, 0.96), MAT_ARMOR, cap_start=True, cap_end=True)

        # Forearm Armored Vambrace + Elbow Spike Guard
        vam_rings = []
        for iv in range(14):
            vt = iv / 13.0
            y_abs = 53.0 + vt * 28.0
            x_c = -2.5 + 5.4 * vt
            z_c = 179.5 + 0.6 * vt
            r_v = 5.4 - 1.2 * vt + 0.6 * math.sin(vt * math.pi)
            ring = []
            for k in range(20):
                ka = (k / 20.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((x_c + math.cos(ka) * r_v * 1.1, side * y_abs, z_c + math.sin(ka) * r_v)))
            vam_rings.append((ring, {pref + "Forearm": 1.0}))
        b.loft_tube(vam_rings, (0.04, 0.52), (0.04, 0.96), MAT_ARMOR, cap_start=True, cap_end=True)

        # Armored Shin Greaves (Z = 14 .. 44 cm, protecting front/sides of calves)
        greave_grid = []
        for r in range(14):
            rt = r / 13.0
            zv = 14.0 + rt * 30.0
            x_c = -7.2 + 5.8 * rt
            y_c = side * 14.1
            rad_g = 5.8 + 1.8 * math.sin(rt * math.pi * 0.75)
            row = []
            for c in range(16):
                ct = -1.0 + 2.0 * (c / 15.0)
                ang = ct * math.pi * 0.65
                row.append(mathutils.Vector((x_c + math.cos(ang) * rad_g, y_c + math.sin(ang) * rad_g, zv)))
            greave_grid.append(row)
        b.add_curved_plate(greave_grid, {pref + "Calf": 1.0}, thickness=1.25, u_range=(0.04, 0.52), v_range=(0.04, 0.94), mat_idx=MAT_ARMOR)

    # B) Horned Demon-General Brow Crown (Head bone, leaving eyes & face unobstructed)
    crown_grid = []
    for r in range(8):
        rt = r / 7.0
        zv = 207.5 + rt * 5.2
        row = []
        for c in range(24):
            ang = (-0.75 + 1.50 * (c / 23.0)) * math.pi
            rad_c = 10.6 + 0.5 * math.sin(rt * math.pi)
            # Central V-peak crest on forehead
            z_crest = -2.2 * math.exp(-((ang / 0.25) ** 2)) * (1.0 - rt)
            row.append(mathutils.Vector((1.2 + math.cos(ang) * rad_c, math.sin(ang) * (rad_c * 0.92), zv + z_crest)))
        crown_grid.append(row)
    b.add_curved_plate(crown_grid, {"Bip01_Head": 1.0}, thickness=1.1, u_range=(0.58, 0.96), v_range=(0.76, 0.96), mat_idx=MAT_ARMOR)

    # Swept Side Horns on Brow Crown
    for side in (1.0, -1.0):
        horn_rings = []
        for ih in range(14):
            ht = ih / 13.0
            xp = 4.0 + 5.5 * math.sin(ht * math.pi * 0.7) - 3.5 * (ht ** 2)
            yp = side * (9.2 + 8.5 * ht)
            zp = 209.5 + 14.5 * (ht ** 1.35)
            rh = 2.2 * (1.0 - 0.85 * ht)
            ring = []
            for k in range(14):
                ka = (k / 14.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((xp + math.cos(ka) * rh, yp, zp + math.sin(ka) * rh)))
            horn_rings.append((ring, {"Bip01_Head": 1.0}))
        b.loft_tube(horn_rings, (0.04, 0.52), (0.04, 0.96), MAT_ARMOR, cap_start=True, cap_end=True)

    # C) Armored Collar Gorget seated cleanly at base of neck / collarbone (Z = 174..181)
    gorget_grid = []
    for r in range(8):
        rt = r / 7.0
        zv = 174.5 + rt * 6.5
        rad_g = 11.4 - 3.2 * rt
        row = []
        for c in range(28):
            ang = (-0.92 + 1.84 * (c / 27.0)) * math.pi  # slight V-notch in front, seamless around sides/back
            v_dip = -1.6 * math.exp(-((ang / 0.30) ** 2)) * (1.0 - rt * 0.5)
            row.append(mathutils.Vector((0.2 + math.cos(ang) * rad_g * 0.95, math.sin(ang) * rad_g * 1.18, zv + v_dip)))
        gorget_grid.append(row)
    b.add_curved_plate(gorget_grid, {"Bip01_Neck": 0.65, "Bip01_Spine2": 0.35}, thickness=1.1, u_range=(0.56, 0.98), v_range=(0.52, 0.72), mat_idx=MAT_ARMOR)

    # D) 3 Segmented Waist Armor Tassets (weighted to Bone01 Left, Bone03 Right, Bone05 Back!)
    #    Flared cleanly OUTSIDE the pleated hakama pants (R ~ 21..29 cm)!
    tasset_specs = [
        ("Bone01", (math.pi * 0.25, math.pi * 0.75), 22.5),    # Left (+Y)
        ("Bone03", (-math.pi * 0.75, -math.pi * 0.25), 22.5),  # Right (-Y)
        ("Bone05", (math.pi * 0.78, math.pi * 1.22), 20.5),    # Back (-X)
    ]
    for bname, (a0, a1), r_waist in tasset_specs:
        for lame in range(3):
            z_hi = 122.0 - lame * 9.5
            z_lo = z_hi - 11.5
            grid = []
            for r in range(10):
                rt = r / 9.0
                zv = z_hi + (z_lo - z_hi) * rt
                rad_out = r_waist + lame * 1.4 + rt * 5.8
                row = []
                for c in range(16):
                    ct = c / 15.0
                    ang = a0 + (a1 - a0) * ct
                    row.append(mathutils.Vector((math.cos(ang) * (rad_out * 0.82), math.sin(ang) * rad_out, zv)))
                grid.append(row)
            b.add_curved_plate(grid, {bname: 0.80, "Bip01_Pelvis": 0.20}, thickness=1.35, u_range=(0.04, 0.52), v_range=(0.04, 0.96), mat_idx=MAT_ARMOR)

    # ------------------------------------------------------------------
    # 6. Sculpted Spiky Layered Hair (M_gum_boss_hair01)
    #    46 tapered multi-ridge sculpted strands sweeping back & framing brow
    # ------------------------------------------------------------------
    # Base hair cap on skull
    cap_rings = []
    for iz in range(10):
        t = iz / 9.0
        zv = 204.0 + t * 16.5
        rad = 10.6 * math.cos(t * math.pi * 0.45)
        ring = []
        for ip in range(28):
            ang = (ip / 28.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((0.8 + math.cos(ang) * rad, math.sin(ang) * rad * 0.94, zv)))
        cap_rings.append((ring, {"Bip01_Head": 1.0}))
    b.loft_tube(cap_rings, (0.05, 0.95), (0.05, 0.95), MAT_HAIR, cap_start=True, cap_end=True)

    # 44 sculpted sweeping anime-warrior hair locks framing brow, temples, sides & nape
    for idx in range(44):
        frac = idx / 44.0
        az = frac * 2.0 * math.pi
        tier = idx % 3
        elev = 0.20 + 0.32 * tier
        root_r = 9.2
        root = mathutils.Vector((
            0.8 + math.cos(az) * root_r * math.cos(elev),
            math.sin(az) * root_r * 0.92 * math.cos(elev),
            208.5 + math.sin(elev) * 10.5,
        ))
        # Sweeping backward & downward (never horizontal needles; bangs frame sides of brow!)
        is_front = math.cos(az) > 0.45
        if is_front:
            # Side-swept spiky bangs parting around temples, keeping eyes unobstructed
            out_dir = mathutils.Vector((0.35, math.sin(az) * 0.95 + (0.35 if math.sin(az) >= 0 else -0.35), -0.55)).normalized()
            lock_len = 11.0 + (idx % 3) * 2.2
        else:
            out_dir = mathutils.Vector((math.cos(az) * 0.45 - 0.55, math.sin(az) * 0.80, 0.15 - 0.35 * (1.0 - tier * 0.5))).normalized()
            lock_len = 14.5 + (idx % 4) * 2.8
        lock_w = 3.6 - tier * 0.45

        up_ref = mathutils.Vector((0.0, 0.0, 1.0)) if abs(out_dir.z) < 0.9 else mathutils.Vector((1.0, 0.0, 0.0))
        u_ax = out_dir.cross(up_ref).normalized()
        v_ax = u_ax.cross(out_dir).normalized()

        l_rings = []
        for iseg in range(10):
            lt = iseg / 9.0
            # Natural gravity drape downward toward tip
            arch = mathutils.Vector((0.0, 0.0, -5.2 * (lt ** 1.55)))
            c_pt = root + out_dir * (lock_len * lt) + arch
            rw = lock_w * (1.0 - 0.88 * (lt ** 1.15))
            rt = (lock_w * 0.42) * (1.0 - 0.88 * (lt ** 1.15))
            ring = []
            for k in range(10):
                ka = (k / 10.0) * 2.0 * math.pi
                ring.append(c_pt + u_ax * (math.cos(ka) * rw) + v_ax * (math.sin(ka) * rt))
            l_rings.append((ring, {"Bip01_Head": 1.0}))
        b.loft_tube(l_rings, (0.05, 0.95), (0.05, 0.95), MAT_HAIR, cap_start=True, cap_end=True)

    # ------------------------------------------------------------------
    # Finalize Mesh, Apply Materials & Subdivide to 60,000 - 120,000 Tris
    # ------------------------------------------------------------------
    bmesh.ops.recalc_face_normals(b.bm, faces=b.bm.faces[:])
    bmesh.ops.triangulate(b.bm, faces=b.bm.faces[:])

    mesh = bpy.data.meshes.new("SKM_CrowMxf_s_gum_boss01_Hero_Mesh")
    b.bm.to_mesh(mesh)
    b.bm.free()

    obj = bpy.data.objects.new("SKM_CrowMxf_s_gum_boss01_Hero", mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = (0.0, 0.0, 0.0)
    obj.rotation_euler = (0.0, 0.0, 0.0)
    obj.scale = (1.0, 1.0, 1.0)

    # Create vertex groups matching armature bones in exact order
    for bname, *_ in BONE_SPECS:
        obj.vertex_groups.new(name=bname)

    # Attach 3 materials matching SKM_CrowMxf_s_gum_boss01 slots
    mat_body = make_pbr_mat("M_gum_boss01", *tex_paths["body"])
    mat_armor = make_pbr_mat("M_gum_boss_amor01", *tex_paths["armor"])
    mat_hair = make_pbr_mat("M_gum_boss_hair01", *tex_paths["hair"])
    obj.data.materials.append(mat_body)
    obj.data.materials.append(mat_armor)
    obj.data.materials.append(mat_hair)

    # Parent to Armature with Armature modifier
    obj.parent = arm_obj

    base_tris = len(obj.data.polygons)
    print(f"[M2 Boss] Base tris before budget adjustment: {base_tris}")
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
        print(f"[M2 Boss] After 1x Subsurf tris={cur_tris}")
        if cur_tris > 115000:
            ratio = 88000.0 / float(cur_tris)
            dec = obj.modifiers.new("BossBudgetDecimate", type="DECIMATE")
            dec.ratio = ratio
            dec.use_collapse_triangulate = True
            bpy.context.view_layer.objects.active = obj
            bpy.ops.object.modifier_apply(modifier=dec.name)

    arm_mod = obj.modifiers.new("Armature", type="ARMATURE")
    arm_mod.object = arm_obj
    arm_mod.use_vertex_groups = True

    final_tris = len(obj.data.polygons)
    return obj, final_tris


# ---------------------------------------------------------------------------
# 4. Export & Multi-Angle Verification Renders
# ---------------------------------------------------------------------------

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


def patch_fbx_to_exact_crow_mxf(fbx_path: str) -> None:
    """Patch exported binary FBX Model/BindPose/Cluster matrices to match crow_mxf 1:1."""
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

    bone_names = {b["name"] for b in CROW_MXF_TRANSFORMS}
    bone_by_name = {b["name"]: b for b in CROW_MXF_TRANSFORMS}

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
            elif mname == "Armature" and obj.props[2] == b"Null":
                arm_id = mid
            elif obj.props[2] == b"Mesh":
                mesh_id = mid
        elif obj.id == b"Pose":
            pose_elem = obj
        elif obj.id == b"Deformer" and obj.props[2] == b"Cluster":
            cluster_by_id[int(obj.props[0])] = obj

    assert len(model_id_by_name) == 55, f"Expected 55 LimbNode models in FBX, found {len(model_id_by_name)}"
    assert arm_id is not None and mesh_id is not None and pose_elem is not None

    # Map bone Model ID -> Cluster ID via Connections (C: "OO", child=bone_id, parent=cluster_id)
    cluster_for_bone_id: dict[int, int] = {}
    for c in conns_elem.elems:
        if c.id == b"C" and len(c.props) >= 3 and c.props[0] == b"OO":
            child_id = int(c.props[1])
            parent_id = int(c.props[2])
            if parent_id in cluster_by_id and child_id in model_elem_by_id:
                cluster_for_bone_id[child_id] = parent_id

    # Read M_arm and M_mesh from BindPose PoseNodes
    pose_nodes_by_id: dict[int, Any] = {}
    for pn in find_children(pose_elem, b"PoseNode"):
        nid = int(find_children(pn, b"Node")[0].props[0])
        pose_nodes_by_id[nid] = pn

    def array_to_mat4(arr) -> mathutils.Matrix:
        return mathutils.Matrix((arr[0:4], arr[4:8], arr[8:12], arr[12:16])).transposed()

    m_arm = array_to_mat4(find_children(pose_nodes_by_id[arm_id], b"Matrix")[0].props[0])
    m_mesh = array_to_mat4(find_children(pose_nodes_by_id[mesh_id], b"Matrix")[0].props[0])
    m_arm_arr = list(fbx_utils.matrix4_to_array(m_arm))

    for binfo in CROW_MXF_TRANSFORMS:
        bname = binfo["name"]
        mid = model_id_by_name[bname]
        model_obj = model_elem_by_id[mid]

        # 1. Patch Model Properties70 Lcl Translation / Rotation / Scaling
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

        # 2. Patch BindPose PoseNode Matrix = M_arm @ W_bl
        w_fbx = m_arm @ binfo["world_bl"]
        w_fbx_arr = list(fbx_utils.matrix4_to_array(w_fbx))
        if mid in pose_nodes_by_id:
            mat_elem = find_children(pose_nodes_by_id[mid], b"Matrix")[0]
            mat_elem.props[0] = w_fbx_arr

        # 3. Patch Deformer Cluster Transform / TransformLink / TransformAssociateModel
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


def verify_fbx_matches_crow_mxf(fbx_path: str) -> None:
    """Round-trip parse exported FBX and verify all 55 bones, BindPose & Clusters match crow_mxf 1:1."""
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
            elif name == "Armature" and obj.props[2] == b"Null":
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

    for binfo, (bname, _parent_idx, loc_ue, rot_xyzw_ue, scale_ue) in zip(CROW_MXF_TRANSFORMS, CROW_MXF_BONES):
        props = models[bname]
        t = props["Lcl Translation"]
        r = props["Lcl Rotation"]
        s = props["Lcl Scaling"]

        loc_err = (mathutils.Vector((t[0], -t[1], t[2])) - mathutils.Vector(loc_ue)).length
        q_fbx = mathutils.Euler((math.radians(r[0]), math.radians(r[1]), math.radians(r[2])), "XYZ").to_quaternion()
        q_pred = mathutils.Quaternion((q_fbx.w, -q_fbx.x, q_fbx.y, -q_fbx.z)).normalized()
        ux, uy, uz, uw = rot_xyzw_ue
        q_ue = mathutils.Quaternion((uw, ux, uy, uz)).normalized()
        rot_err = 1.0 - min(1.0, abs(q_pred.dot(q_ue)))
        scl_err = (mathutils.Vector(s) - mathutils.Vector(scale_ue)).length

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
            # In bind pose, tl_mat @ tr_mat == m_mesh!
            prod = tl_mat @ tr_mat
            cl_diff = sum(abs(prod[row][col] - m_mesh[row][col]) for row in range(4) for col in range(4))
            max_cl_err = max(max_cl_err, cl_diff)

        max_loc_err = max(max_loc_err, loc_err)
        max_rot_err = max(max_rot_err, rot_err)
        max_scl_err = max(max_scl_err, scl_err)

    print(
        f"[M2 VerifyFBX] 55/55 crow_mxf bones verified: "
        f"max_loc_err={max_loc_err:.3e} cm, max_rot_err={max_rot_err:.3e}, "
        f"max_scl_err={max_scl_err:.3e}, max_pose_err={max_pose_err:.3e}, max_cl_err={max_cl_err:.3e}"
    )
    assert max_loc_err < 1e-4, f"Location mismatch: {max_loc_err}"
    assert max_rot_err < 1e-6, f"Rotation mismatch: {max_rot_err}"
    assert max_scl_err < 1e-5, f"Scale mismatch: {max_scl_err}"
    assert max_pose_err < 1e-3, f"BindPose mismatch: {max_pose_err}"
    assert max_cl_err < 1e-3, f"Cluster Transform/TransformLink mismatch: {max_cl_err}"


def export_boss(arm_obj: bpy.types.Object, mesh_obj: bpy.types.Object, out_dir: str) -> tuple[str, str]:
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    mesh_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj

    fbx_path = os.path.join(out_dir, "SKM_CrowMxf_s_gum_boss01_Hero.fbx")
    glb_path = os.path.join(out_dir, "SKM_CrowMxf_s_gum_boss01_Hero.glb")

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
    patch_fbx_to_exact_crow_mxf(fbx_path)
    verify_fbx_matches_crow_mxf(fbx_path)

    bpy.ops.export_scene.gltf(
        filepath=glb_path,
        export_format="GLB",
        use_selection=True,
        export_apply=False,
        export_yup=True,
        export_skins=True,
    )
    return fbx_path, glb_path


def setup_studio(scene: bpy.types.Scene) -> list[bpy.types.Object]:
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 960
    scene.render.resolution_y = 720
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"

    world = bpy.data.worlds.new("BossStudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.09, 0.11, 0.16, 1.0)
        bg.inputs["Strength"].default_value = 0.85

    studio_objs: list[bpy.types.Object] = []

    key = bpy.data.lights.new("BossKeyLight", type="AREA")
    key.energy = 160000.0
    key.size = 180.0
    key.color = (1.0, 0.93, 0.84)
    key_obj = bpy.data.objects.new("BossKeyLight", key)
    scene.collection.objects.link(key_obj)
    key_obj.location = (180.0, -260.0, 260.0)
    key_obj.rotation_euler = (mathutils.Vector((0.0, -5.0, 115.0)) - key_obj.location).to_track_quat("-Z", "Y").to_euler()
    studio_objs.append(key_obj)

    rim = bpy.data.lights.new("BossRimLight", type="AREA")
    rim.energy = 140000.0
    rim.size = 160.0
    rim.color = (0.95, 0.38, 0.35)  # Subtle crimson-amber rim fitting boss
    rim_obj = bpy.data.objects.new("BossRimLight", rim)
    scene.collection.objects.link(rim_obj)
    rim_obj.location = (-210.0, 220.0, 220.0)
    rim_obj.rotation_euler = (mathutils.Vector((0.0, -5.0, 115.0)) - rim_obj.location).to_track_quat("-Z", "Y").to_euler()
    studio_objs.append(rim_obj)

    fill = bpy.data.lights.new("BossFillLight", type="AREA")
    fill.energy = 75000.0
    fill.size = 240.0
    fill.color = (0.78, 0.86, 1.0)
    fill_obj = bpy.data.objects.new("BossFillLight", fill)
    scene.collection.objects.link(fill_obj)
    fill_obj.location = (-160.0, -240.0, 130.0)
    fill_obj.rotation_euler = (mathutils.Vector((0.0, -5.0, 115.0)) - fill_obj.location).to_track_quat("-Z", "Y").to_euler()
    studio_objs.append(fill_obj)

    # Reference ground disc at Z=0
    bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=120.0, depth=2.0, location=(0.0, 0.0, -1.0))
    ground = bpy.context.active_object
    ground.name = "BossStudioGroundRef"
    gmat = bpy.data.materials.new("M_BossStudioGround")
    gmat.use_nodes = True
    gbsdf = gmat.node_tree.nodes.get("Principled BSDF")
    gbsdf.inputs["Base Color"].default_value = (0.05, 0.06, 0.08, 1.0)
    gbsdf.inputs["Roughness"].default_value = 0.25
    ground.data.materials.append(gmat)
    studio_objs.append(ground)

    return studio_objs


def render_boss_sheet(scene: bpy.types.Scene, tmp_dir: str, out_path: str) -> None:
    views = [
        ((0.33, -395.0, 120.0), (0.33, -5.0, 110.0), 36.0),     # Top-Left: Full Front (-Y_bl / +Y_ue facing camera, head-to-toe)
        ((270.0, -310.0, 162.0), (0.33, -5.0, 110.0), 38.0),    # Top-Right: 3/4 Hero Perspective (head-to-toe)
        ((-55.0, 375.0, 130.0), (0.33, -5.0, 112.0), 36.0),     # Bottom-Left: Back/Side Armor & Tassets
        ((48.0, -108.0, 196.0), (0.33, -5.0, 186.0), 48.0),     # Bottom-Right: Close-up Face/Eyes/Crown/Pauldrons
    ]

    panels: list[np.ndarray] = []
    for idx, (loc, target, lens) in enumerate(views):
        cam_data = bpy.data.cameras.new(f"BossCam_{idx}")
        cam_data.lens = lens
        cam_obj = bpy.data.objects.new(f"BossCam_{idx}", cam_data)
        scene.collection.objects.link(cam_obj)
        cam_obj.location = loc
        cam_obj.rotation_euler = (mathutils.Vector(target) - mathutils.Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        scene.camera = cam_obj

        tmp_png = os.path.join(tmp_dir, f"_boss_view_{idx}.png")
        scene.render.filepath = tmp_png
        bpy.ops.render.render(write_still=True)

        img = bpy.data.images.load(tmp_png, check_existing=False)
        w, h = int(img.size[0]), int(img.size[1])
        buf = np.empty(w * h * 4, dtype=np.float32)
        img.pixels.foreach_get(buf)
        panels.append(buf.reshape((h, w, 4)))
        bpy.data.images.remove(img, do_unlink=True)
        bpy.data.objects.remove(cam_obj, do_unlink=True)
        bpy.data.cameras.remove(cam_data, do_unlink=True)
        if os.path.exists(tmp_png):
            os.remove(tmp_png)

    ph, pw, _ = panels[0].shape
    sheet = np.zeros((ph * 2, pw * 2, 4), dtype=np.float32)
    sheet[ph : 2 * ph, 0:pw] = panels[0]
    sheet[ph : 2 * ph, pw : 2 * pw] = panels[1]
    sheet[0:ph, 0:pw] = panels[2]
    sheet[0:ph, pw : 2 * pw] = panels[3]
    sheet[ph - 1 : ph + 1, :, :3] = 0.28
    sheet[:, pw - 1 : pw + 1, :3] = 0.28
    sheet[..., 3] = 1.0
    save_rgba_png("M2_Boss_Gum01_Angles", sheet, out_path, colorspace="sRGB", has_alpha=False)


def main() -> int:
    project_root = resolve_project_root()
    export_dir = os.path.join(project_root, "Saved", "BlenderExports", "M2")
    art_dir = os.path.join(project_root, "ArtSource")
    render_dir = os.path.join(art_dir, "Renders")

    for d in (export_dir, art_dir, render_dir):
        assert_outside_content(project_root, d)
        os.makedirs(d, exist_ok=True)

    scene = configure_ue5_scene()
    print(f"[M2 Boss] Blender={bpy.app.version_string} | numpy={np.__version__}")

    tex_paths = generate_boss_textures(export_dir)
    arm_obj = create_boss_armature()
    boss_obj, tris = build_boss_geometry(tex_paths, arm_obj)

    xs = [v.co.x for v in boss_obj.data.vertices]
    ys = [v.co.y for v in boss_obj.data.vertices]
    zs = [v.co.z for v in boss_obj.data.vertices]
    head_z = arm_obj.data.bones["Bip01_Head"].head_local.z
    foot_z = arm_obj.data.bones["Bip01_L_Foot"].head_local.z
    print(
        f"[M2 Boss] SKM_CrowMxf_s_gum_boss01_Hero: tris={tris} | bones={len(arm_obj.data.bones)} | "
        f"HeadZ={head_z:.2f} > FootZ={foot_z:.2f} (dz={head_z-foot_z:.2f} cm) | "
        f"bounds_cm=([{min(xs):.2f},{max(xs):.2f}], [{min(ys):.2f},{max(ys):.2f}], [{min(zs):.2f},{max(zs):.2f}])"
    )
    assert 60000 <= tris <= 120000, f"Boss tris {tris} outside 60,000-120,000 budget!"
    assert head_z > foot_z + 100.0, f"Expected upright boss HeadZ > FootZ, got {head_z} vs {foot_z}"
    assert abs(min(zs)) < 0.5, f"Expected soles near Z=0, got min(Z)={min(zs)}"

    fbx_path, glb_path = export_boss(arm_obj, boss_obj, export_dir)
    print(f"[M2 Export] {fbx_path} ({os.path.getsize(fbx_path)} B), {glb_path} ({os.path.getsize(glb_path)} B)")

    setup_studio(scene)
    angles_png = os.path.join(render_dir, "M2_Boss_Gum01_Angles.png")
    render_boss_sheet(scene, export_dir, angles_png)
    print(f"[M2 Render] {angles_png} ({os.path.getsize(angles_png)} B)")

    blend_path = os.path.join(art_dir, "boss_s_gum_boss01.blend")
    bpy.ops.wm.save_as_mainfile(filepath=blend_path)
    print(f"[M2 Blend] {blend_path} ({os.path.getsize(blend_path)} B)")
    print("M2_BOSS_GUM01_OK")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception:
        import traceback
        traceback.print_exc()
        sys.exit(1)
