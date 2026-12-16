#!/usr/bin/env python3
r"""
UEZEST Milestone 2 (Step 2A) — Blender 5.2.2 LTS 3D CharSelect Studio Pedestal

Builds SM_RanCharSelect_Pedestal:
  - UE5 Coordinates: METRIC, scale_length=0.01 (1 unit = 1 cm), +X Forward, +Z Up
  - Radius ~130 cm, top standing surface STRICTLY flush at Z = 0.0 cm (plinth Z = [-28, 0])
  - Dark polished obsidian/marble center (Roughness 0.14-0.22 for Lumen Floor Reflections)
  - Brushed-gold RAN 3-school emblem inlay + recessed beveled rune trim + 8 gold buttresses
  - Triangle budget: 3,000 - 12,000 tris
  - 2048x2048 PBR maps: T_RanCharSelect_Pedestal_{BC,N,ORM}.png (DirectX -Y normal)
  - Outputs:
      * ArtSource/charselect_pedestal.blend
      * Saved/BlenderExports/M2/SM_RanCharSelect_Pedestal.{fbx,glb}
      * Saved/BlenderExports/M2/T_RanCharSelect_Pedestal_{BC,N,ORM}.png
      * ArtSource/Renders/M2_Pedestal_Angles.png

Usage:
  "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --python Tools\Blender\make_charselect_pedestal.py
"""

from __future__ import annotations

import math
import os
import sys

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
# Procedural Noise & DirectX -Y Normal Helpers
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


def fbm_2d(u: np.ndarray, v: np.ndarray, base_period: int = 8, octaves: int = 4, seed: int = 41) -> np.ndarray:
    total = np.zeros_like(u, dtype=np.float32)
    amp = 0.5
    norm = 0.0
    period = base_period
    for i in range(octaves):
        total += amp * value_noise_2d(u, v, period, seed + i * 47)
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


# ---------------------------------------------------------------------------
# 1. 2048x2048 PBR Texture Bake: T_RanCharSelect_Pedestal_{BC,N,ORM}
# ---------------------------------------------------------------------------

def generate_pedestal_textures(out_dir: str) -> tuple[str, str, str]:
    """
    Atlas UV layout (u, v in [0, 1]):
      - Top Circular Deck (Polished Obsidian Marble + Inlaid Gold RAN Emblem + Rune Ring):
          u in [0.02, 0.62], v in [0.20, 0.98] -> polar disc centered at (0.32, 0.59), radius 0.29
          * R_norm in [0.00..0.72]: Polished obsidian/marble floor (Roughness 0.14-0.21 for Lumen Reflections)
            with brushed-gold 3-School RAN geometric emblem + concentric gold hairlines
          * R_norm in [0.72..0.92]: Recessed rune channel with gold/amber rune glyphs
          * R_norm in [0.92..1.00]: Beveled obsidian-gold rim
      - Stepped Octagonal Stone Plinth Side Walls:
          u in [0.64, 0.98], v in [0.46, 0.98] -> dark slate/basalt carved stone with chamfer seams
      - Brushed Gold Buttresses & Trim Caps:
          u in [0.64, 0.98], v in [0.02, 0.44] -> directional brushed champagne/royal gold (Metal 0.94, Rough 0.20-0.28)
    """
    size = 2048
    lin = (np.arange(size, dtype=np.float32) + 0.5) / size
    uu, vv = np.meshgrid(lin, lin)

    fbm_low = fbm_2d(uu, vv, base_period=6, octaves=4, seed=301)
    fbm_fine = fbm_2d(uu, vv, base_period=32, octaves=4, seed=302)
    brush = fbm_2d(uu * 6.0, vv * 0.8, base_period=24, octaves=3, seed=303)

    bc = np.zeros((size, size, 4), dtype=np.float32)
    bc[..., 3] = 1.0
    height = np.full((size, size), 0.50, dtype=np.float32)
    ao = np.ones((size, size), dtype=np.float32)
    rough = np.full((size, size), 0.22, dtype=np.float32)
    metal = np.zeros((size, size), dtype=np.float32)

    # --- A. Top Disc (centered at u=0.32, v=0.59, radius=0.29) ---
    cx, cy, rad_disc = 0.32, 0.59, 0.29
    dx = (uu - cx) / rad_disc
    dy = (vv - cy) / rad_disc
    r = np.sqrt(dx * dx + dy * dy)
    theta = np.arctan2(dy, dx)

    # Dark obsidian marble with subtle warm-gold & slate veins
    vein_warp = np.sin(dx * 5.2 + dy * 4.4 + fbm_low * 7.5)
    vein_thin = np.exp(-((np.abs(vein_warp) / 0.08) ** 2))
    vein_gold = np.exp(-((np.abs(np.sin(dx * 3.1 - dy * 6.0 + fbm_low * 6.0)) / 0.035) ** 2)) * 0.35

    obs_r = 0.032 + 0.028 * fbm_low + 0.045 * vein_thin + 0.22 * vein_gold
    obs_g = 0.036 + 0.030 * fbm_low + 0.050 * vein_thin + 0.16 * vein_gold
    obs_b = 0.048 + 0.038 * fbm_low + 0.062 * vein_thin + 0.06 * vein_gold

    # Inlaid Brushed-Gold RAN Emblem:
    # 1) Outer/Inner emblem concentric rings at r=0.52, r=0.64, r=0.73, r=0.90
    ring1 = np.exp(-(((r - 0.52) / 0.012) ** 2))
    ring2 = np.exp(-(((r - 0.64) / 0.016) ** 2))
    ring3 = np.exp(-(((r - 0.74) / 0.014) ** 2))
    ring4 = np.exp(-(((r - 0.90) / 0.016) ** 2))

    # 2) 3-School Emblem Triad Star (120 deg symmetry) + 8-point Cardinal Compass
    tri_star = np.power(np.clip(np.cos(theta * 3.0), 0.0, 1.0), 10.0) * smoothstep(0.10, 0.16, r) * (1.0 - smoothstep(0.46, 0.52, r))
    oct_rays = np.power(np.clip(np.cos(theta * 8.0), 0.0, 1.0), 16.0) * smoothstep(0.52, 0.55, r) * (1.0 - smoothstep(0.71, 0.74, r))
    center_med = np.exp(-(((r - 0.14) / 0.015) ** 2)) + (1.0 - smoothstep(0.05, 0.08, r))

    # 3) Engraved Runes inside recessed band r in [0.76..0.88] (24 rune blocks around perimeter)
    ang_cell = np.mod((theta + math.pi) / (2.0 * math.pi) * 24.0, 1.0)
    in_rune_band = (r >= 0.77) & (r <= 0.87)
    r_mid = (r - 0.77) / 0.10  # 0..1
    glyph_v = np.exp(-(((ang_cell - 0.5) / 0.09) ** 2)) * smoothstep(0.15, 0.25, r_mid) * (1.0 - smoothstep(0.75, 0.85, r_mid))
    glyph_h = np.exp(-(((r_mid - 0.5) / 0.11) ** 2)) * smoothstep(0.18, 0.28, ang_cell) * (1.0 - smoothstep(0.72, 0.82, ang_cell))
    glyph_d = np.exp(-(((np.abs(ang_cell - 0.5) - (r_mid - 0.5) * 0.6) / 0.08) ** 2)) * smoothstep(0.20, 0.30, r_mid) * (1.0 - smoothstep(0.70, 0.80, r_mid))
    rune_mask = np.where(in_rune_band, np.clip(np.maximum(glyph_v, np.maximum(glyph_h, glyph_d)), 0.0, 1.0), 0.0)

    gold_inlay = np.clip(
        np.maximum.reduce([ring1, ring2, ring3, ring4, tri_star, oct_rays, center_med, rune_mask * 0.92]),
        0.0,
        1.0,
    )
    gold_inlay = smoothstep(0.25, 0.65, gold_inlay)

    gold_r = 0.86 + 0.08 * brush
    gold_g = 0.67 + 0.06 * brush
    gold_b = 0.23 + 0.03 * brush

    disc_mask = (uu <= 0.63) & (vv >= 0.18)
    bc[..., 0] = np.where(disc_mask, obs_r * (1.0 - gold_inlay) + gold_r * gold_inlay, bc[..., 0])
    bc[..., 1] = np.where(disc_mask, obs_g * (1.0 - gold_inlay) + gold_g * gold_inlay, bc[..., 1])
    bc[..., 2] = np.where(disc_mask, obs_b * (1.0 - gold_inlay) + gold_b * gold_inlay, bc[..., 2])

    # Crisp micro-recessed rune groove + slightly proud gold inlay
    recess_channel = smoothstep(0.74, 0.77, r) * (1.0 - smoothstep(0.87, 0.90, r))
    disc_h = 0.52 - 0.12 * recess_channel + 0.05 * gold_inlay + 0.008 * fbm_fine
    disc_ao = np.clip(0.96 - 0.28 * recess_channel + 0.08 * gold_inlay, 0.52, 1.0)
    # LOW ROUGHNESS 0.14 - 0.21 on polished obsidian center for crisp Lumen Floor Reflections!
    disc_rough = np.where(
        gold_inlay > 0.4,
        np.clip(0.20 + 0.05 * brush, 0.16, 0.28),
        np.clip(0.15 + 0.04 * fbm_fine + 0.10 * recess_channel, 0.14, 0.26),
    )
    disc_metal = np.where(gold_inlay > 0.4, 0.94, 0.0)

    height = np.where(disc_mask, disc_h, height)
    ao = np.where(disc_mask, disc_ao, ao)
    rough = np.where(disc_mask, disc_rough, rough)
    metal = np.where(disc_mask, disc_metal, metal)

    # --- B. Octagonal Basalt / Carved Dark Stone Plinth (u >= 0.63, v >= 0.46) ---
    stone_mask = (uu >= 0.63) & (vv >= 0.46)
    seam_v = np.exp(-(((np.mod(uu * 12.0, 1.0) - 0.5) / 0.04) ** 2))
    seam_h = np.exp(-(((np.mod(vv * 8.0, 1.0) - 0.5) / 0.05) ** 2))
    stone_seam = np.maximum(seam_v, seam_h) * 0.55

    sr = 0.065 + 0.045 * fbm_low + 0.02 * fbm_fine - 0.03 * stone_seam
    sg = 0.072 + 0.048 * fbm_low + 0.02 * fbm_fine - 0.03 * stone_seam
    sb = 0.090 + 0.056 * fbm_low + 0.02 * fbm_fine - 0.03 * stone_seam

    bc[..., 0] = np.where(stone_mask, sr, bc[..., 0])
    bc[..., 1] = np.where(stone_mask, sg, bc[..., 1])
    bc[..., 2] = np.where(stone_mask, sb, bc[..., 2])
    height = np.where(stone_mask, 0.52 + 0.07 * fbm_low + 0.03 * fbm_fine - 0.14 * stone_seam, height)
    ao = np.where(stone_mask, np.clip(0.88 - 0.35 * stone_seam + 0.08 * fbm_low, 0.45, 1.0), ao)
    rough = np.where(stone_mask, np.clip(0.42 + 0.14 * fbm_fine + 0.10 * stone_seam, 0.32, 0.68), rough)
    metal = np.where(stone_mask, 0.0, metal)

    # --- C. Brushed Gold Buttresses & Outer Trim (remaining UV space) ---
    gold_mask = ~(disc_mask | stone_mask)
    trim_band = np.exp(-(((np.mod(vv * 10.0, 1.0) - 0.5) / 0.07) ** 2))
    gr = 0.85 + 0.09 * brush - 0.14 * trim_band
    gg = 0.65 + 0.08 * brush - 0.14 * trim_band
    gb = 0.21 + 0.04 * brush - 0.06 * trim_band

    bc[..., 0] = np.where(gold_mask, gr, bc[..., 0])
    bc[..., 1] = np.where(gold_mask, gg, bc[..., 1])
    bc[..., 2] = np.where(gold_mask, gb, bc[..., 2])
    height = np.where(gold_mask, 0.58 + 0.03 * brush - 0.10 * trim_band, height)
    ao = np.where(gold_mask, np.clip(0.92 - 0.24 * trim_band, 0.55, 1.0), ao)
    rough = np.where(gold_mask, np.clip(0.21 + 0.06 * brush + 0.05 * trim_band, 0.18, 0.30), rough)
    metal = np.where(gold_mask, 0.95, metal)

    bc_path = os.path.join(out_dir, "T_RanCharSelect_Pedestal_BC.png")
    n_path = os.path.join(out_dir, "T_RanCharSelect_Pedestal_N.png")
    orm_path = os.path.join(out_dir, "T_RanCharSelect_Pedestal_ORM.png")

    save_rgba_png("T_RanCharSelect_Pedestal_BC", bc, bc_path, colorspace="sRGB", has_alpha=False)
    save_rgba_png("T_RanCharSelect_Pedestal_N", height_to_directx_normal(height, strength=3.8), n_path, colorspace="Non-Color", has_alpha=False)

    orm = np.empty((size, size, 4), dtype=np.float32)
    orm[..., 0] = np.clip(ao, 0.0, 1.0)
    orm[..., 1] = np.clip(rough, 0.0, 1.0)
    orm[..., 2] = np.clip(metal, 0.0, 1.0)
    orm[..., 3] = 1.0
    save_rgba_png("T_RanCharSelect_Pedestal_ORM", orm, orm_path, colorspace="Non-Color", has_alpha=False)

    return bc_path, n_path, orm_path


# ---------------------------------------------------------------------------
# 2. Pedestal Geometry (Radius ~130 cm, Top Flush at Z = 0.0 cm, 3k-12k tris)
# ---------------------------------------------------------------------------

def create_pedestal_material(bc_path: str, n_path: str, orm_path: str) -> bpy.types.Material:
    mat = bpy.data.materials.new(name="MI_RanCharSelect_Pedestal")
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


def build_pedestal_mesh(bc_path: str, n_path: str, orm_path: str) -> tuple[bpy.types.Object, int]:
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    def add_quad(v0, v1, v2, v3, uv0, uv1, uv2, uv3, smooth=True):
        try:
            f = bm.faces.new((v0, v1, v2, v3))
        except ValueError:
            return
        f.smooth = smooth
        for loop, uv in zip(f.loops, (uv0, uv1, uv2, uv3)):
            loop[uv_layer].uv = uv

    def add_tri(v0, v1, v2, uv0, uv1, uv2, smooth=True):
        try:
            f = bm.faces.new((v0, v1, v2))
        except ValueError:
            return
        f.smooth = smooth
        for loop, uv in zip(f.loops, (uv0, uv1, uv2)):
            loop[uv_layer].uv = uv

    # ------------------------------------------------------------------
    # A. Top Circular Obsidian + Emblem Deck + Recessed Rune Channel
    #    Top surface STRICTLY at Z = 0.0 cm for R in [0 .. 98 cm]
    # ------------------------------------------------------------------
    n_seg = 96  # Crisp circular smoothness -> ~6,500 tris total without Subsurf!
    cx, cy, rad_uv = 0.32, 0.59, 0.29
    r_max_disc = 104.0

    def disc_uv(x: float, y: float) -> tuple[float, float]:
        return (cx + (x / r_max_disc) * rad_uv, cy + (y / r_max_disc) * rad_uv)

    # Radial profile (radius_cm, z_cm):
    #   0.0 -> 78.0: flat Z = 0.00 (polished mirror floor for Lumen reflections)
    #   78.0 -> 80.5: crisp chamfer down to -0.65 (rune channel inner wall)
    #   80.5 -> 93.5: flat recessed rune channel Z = -0.65
    #   93.5 -> 96.0: chamfer back up to Z = 0.00 (outer trim lip)
    #   96.0 -> 102.0: top gold-obsidian collar lip Z = 0.00
    #  102.0 -> 104.0: chamfered outer drop to Z = -1.8
    top_profile = [
        (0.0, 0.0),
        (12.0, 0.0),
        (26.0, 0.0),
        (42.0, 0.0),
        (56.0, 0.0),
        (68.0, 0.0),
        (78.0, 0.0),
        (79.2, -0.32),
        (80.5, -0.65),
        (87.0, -0.65),
        (93.5, -0.65),
        (94.8, -0.32),
        (96.0, 0.0),
        (99.0, 0.0),
        (102.0, 0.0),
        (104.0, -1.8),
    ]

    center_v = bm.verts.new((0.0, 0.0, 0.0))
    rings_v: list[list[bmesh.types.BMVert]] = []
    for rad, zv in top_profile[1:]:
        ring = []
        for s in range(n_seg):
            ang = (s / n_seg) * 2.0 * math.pi
            ring.append(bm.verts.new((math.cos(ang) * rad, math.sin(ang) * rad, zv)))
        rings_v.append(ring)

    # Center fan
    for s in range(n_seg):
        sn = (s + 1) % n_seg
        v1 = rings_v[0][s]
        v2 = rings_v[0][sn]
        add_tri(center_v, v1, v2, disc_uv(0.0, 0.0), disc_uv(v1.co.x, v1.co.y), disc_uv(v2.co.x, v2.co.y), smooth=True)

    # Concentric top rings
    for r_idx in range(len(rings_v) - 1):
        for s in range(n_seg):
            sn = (s + 1) % n_seg
            a, b = rings_v[r_idx][s], rings_v[r_idx][sn]
            c, d = rings_v[r_idx + 1][sn], rings_v[r_idx + 1][s]
            add_quad(a, b, c, d, disc_uv(a.co.x, a.co.y), disc_uv(b.co.x, b.co.y), disc_uv(c.co.x, c.co.y), disc_uv(d.co.x, d.co.y), smooth=True)

    # ------------------------------------------------------------------
    # B. Raised Beveled Gold Trim Ring at R = 96.5 .. 101.5 (Z = 0.0 .. +0.25?
    #    Keep max Z = 0.0 cm strictly so character never clips!)
    # ------------------------------------------------------------------
    # Add 24 beveled gold stud/rune dividers around R=98.8 at Z = [-0.65 .. 0.0]
    for ib in range(24):
        ang = (ib / 24.0) * 2.0 * math.pi
        rad_v = mathutils.Vector((math.cos(ang), math.sin(ang), 0.0))
        tan_v = mathutils.Vector((-math.sin(ang), math.cos(ang), 0.0))
        r_in, r_out = 79.5, 94.5
        hw = 0.55
        z_bot, z_top = -0.68, -0.05
        p00 = rad_v * r_in - tan_v * hw + mathutils.Vector((0.0, 0.0, z_bot))
        p01 = rad_v * r_in + tan_v * hw + mathutils.Vector((0.0, 0.0, z_bot))
        p10 = rad_v * r_out - tan_v * hw + mathutils.Vector((0.0, 0.0, z_bot))
        p11 = rad_v * r_out + tan_v * hw + mathutils.Vector((0.0, 0.0, z_bot))
        q00 = rad_v * (r_in + 0.6) - tan_v * (hw * 0.7) + mathutils.Vector((0.0, 0.0, z_top))
        q01 = rad_v * (r_in + 0.6) + tan_v * (hw * 0.7) + mathutils.Vector((0.0, 0.0, z_top))
        q10 = rad_v * (r_out - 0.6) - tan_v * (hw * 0.7) + mathutils.Vector((0.0, 0.0, z_top))
        q11 = rad_v * (r_out - 0.6) + tan_v * (hw * 0.7) + mathutils.Vector((0.0, 0.0, z_top))

        bp = [bm.verts.new(p) for p in (p00, p01, p11, p10)]
        tp = [bm.verts.new(p) for p in (q00, q01, q11, q10)]
        guv = ((0.66, 0.06), (0.96, 0.06), (0.96, 0.40), (0.66, 0.40))
        add_quad(tp[0], tp[1], tp[2], tp[3], *guv)
        for k in range(4):
            kn = (k + 1) % 4
            add_quad(bp[k], bp[kn], tp[kn], tp[k], *guv)

    # ------------------------------------------------------------------
    # C. Stepped Octagonal Stone Plinth (R = 102 .. 130 cm, Z = -1.8 .. -28.0 cm)
    # ------------------------------------------------------------------
    # Use 64 segments morphed softly toward an octagon on the outer plinth so edges stay crisp!
    plinth_profile = [
        (104.0, -1.8, 0.15),   # circular collar transition
        (110.0, -2.5, 0.55),   # upper cornice top chamfer
        (114.0, -4.5, 0.78),   # upper cornice face
        (114.0, -10.5, 0.85),  # upper plinth vertical wall
        (111.5, -12.0, 0.85),  # recessed waist groove
        (122.0, -14.0, 0.95),  # lower step ledge top
        (126.0, -16.5, 1.00),  # lower step chamfer
        (130.0, -25.0, 1.00),  # outer flared skirt (radius 130 cm!)
        (130.0, -28.0, 1.00),  # base foot
    ]

    plinth_rings: list[list[bmesh.types.BMVert]] = []
    for rad, zv, oct_blend in plinth_profile:
        ring = []
        for s in range(n_seg):
            ang = (s / n_seg) * 2.0 * math.pi + (math.pi / 8.0)
            # Octagonal modulation: 1 / cos(theta_mod)
            sec = ((ang % (math.pi / 4.0)) - (math.pi / 8.0))
            oct_factor = 1.0 / max(math.cos(sec), 0.72)
            # Blend from circle (1.0) to clean chamfered octagon (oct_factor * 0.923)
            r_eff = rad * ((1.0 - oct_blend) + oct_blend * (oct_factor * 0.92388))
            ring.append(bm.verts.new((math.cos(ang) * r_eff, math.sin(ang) * r_eff, zv)))
        plinth_rings.append(ring)

    # Stone UV region: u in [0.65, 0.96], v in [0.48, 0.96]
    for r_idx in range(len(plinth_rings) - 1):
        va = 0.48 + 0.48 * (r_idx / max(len(plinth_rings) - 1, 1))
        vb = 0.48 + 0.48 * ((r_idx + 1) / max(len(plinth_rings) - 1, 1))
        for s in range(n_seg):
            sn = (s + 1) % n_seg
            ua = 0.65 + 0.31 * ((s % 8) / 8.0)
            ub = 0.65 + 0.31 * (((s % 8) + 1) / 8.0)
            add_quad(
                plinth_rings[r_idx][s],
                plinth_rings[r_idx + 1][s],
                plinth_rings[r_idx + 1][sn],
                plinth_rings[r_idx][sn],
                (ua, va), (ua, vb), (ub, vb), (ub, va),
                smooth=False,
            )

    # Bottom cap at Z = -28.0
    bot_center = bm.verts.new((0.0, 0.0, -28.0))
    for s in range(n_seg):
        sn = (s + 1) % n_seg
        add_tri(bot_center, plinth_rings[-1][sn], plinth_rings[-1][s], (0.80, 0.72), (0.82, 0.72), (0.78, 0.72), smooth=False)

    # ------------------------------------------------------------------
    # D. 8 Sculpted Brushed-Gold Corner Buttresses (R=101..127, Z=-27.5..-0.2)
    # ------------------------------------------------------------------
    for ib in range(8):
        ang = ib * (math.pi / 4.0) + (math.pi / 8.0)
        rad_v = mathutils.Vector((math.cos(ang), math.sin(ang), 0.0))
        tan_v = mathutils.Vector((-math.sin(ang), math.cos(ang), 0.0))

        but_prof = [
            (99.5, 126.5, -27.5, 7.2),
            (100.0, 124.0, -20.0, 6.6),
            (100.0, 118.5, -13.0, 5.8),
            (100.0, 113.0, -5.0, 5.0),
            (98.5, 106.5, -0.25, 4.2),
        ]
        b_rings: list[list[bmesh.types.BMVert]] = []
        for r_in, r_out, zv, hw in but_prof:
            pts = [
                rad_v * r_in - tan_v * hw + mathutils.Vector((0.0, 0.0, zv)),
                rad_v * r_out - tan_v * (hw * 0.72) + mathutils.Vector((0.0, 0.0, zv)),
                rad_v * r_out + tan_v * (hw * 0.72) + mathutils.Vector((0.0, 0.0, zv)),
                rad_v * r_in + tan_v * hw + mathutils.Vector((0.0, 0.0, zv)),
            ]
            b_rings.append([bm.verts.new(p) for p in pts])

        for ri in range(len(b_rings) - 1):
            va = 0.04 + 0.38 * (ri / (len(b_rings) - 1))
            vb = 0.04 + 0.38 * ((ri + 1) / (len(b_rings) - 1))
            for k in range(4):
                kn = (k + 1) % 4
                ua = 0.65 + 0.31 * (k / 4.0)
                ub = 0.65 + 0.31 * ((k + 1) / 4.0)
                add_quad(b_rings[ri][k], b_rings[ri][kn], b_rings[ri + 1][kn], b_rings[ri + 1][k], (ua, va), (ub, va), (ub, vb), (ua, vb), smooth=True)
        # Top cap of buttress (flush below Z=0)
        add_quad(b_rings[-1][0], b_rings[-1][1], b_rings[-1][2], b_rings[-1][3], (0.66, 0.06), (0.94, 0.06), (0.94, 0.40), (0.66, 0.40), smooth=True)

    # Bevel sharp edges lightly on the buttresses & plinth steps for crisp specular edge highlights!
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bmesh.ops.triangulate(bm, faces=bm.faces[:])

    mesh = bpy.data.meshes.new("SM_RanCharSelect_Pedestal_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_RanCharSelect_Pedestal", mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = (0.0, 0.0, 0.0)
    obj.rotation_euler = (0.0, 0.0, 0.0)
    obj.scale = (1.0, 1.0, 1.0)

    mat = create_pedestal_material(bc_path, n_path, orm_path)
    obj.data.materials.append(mat)

    tris = len(obj.data.polygons)
    return obj, tris


# ---------------------------------------------------------------------------
# 3. Export & Multi-Angle Studio Renders (with Z=0 Reflection Pillar Check)
# ---------------------------------------------------------------------------

def export_pedestal(obj: bpy.types.Object, out_dir: str) -> tuple[str, str]:
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)

    fbx_path = os.path.join(out_dir, "SM_RanCharSelect_Pedestal.fbx")
    glb_path = os.path.join(out_dir, "SM_RanCharSelect_Pedestal.glb")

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
        path_mode="COPY",
        embed_textures=False,
    )
    bpy.ops.export_scene.gltf(
        filepath=glb_path,
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_yup=True,
    )
    return fbx_path, glb_path


def setup_studio(scene: bpy.types.Scene) -> list[bpy.types.Object]:
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 960
    scene.render.resolution_y = 720
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    if hasattr(scene.eevee, "use_raytracing"):
        scene.eevee.use_raytracing = True

    world = bpy.data.worlds.new("PedestalStudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.06, 0.08, 0.12, 1.0)
        bg.inputs["Strength"].default_value = 0.75

    studio_objs: list[bpy.types.Object] = []

    # 3-Point Studio Lighting matching UE5 CharSelect Showcase
    key = bpy.data.lights.new("CharSelectWarmKey", type="AREA")
    key.energy = 85000.0
    key.size = 140.0
    key.color = (1.0, 0.90, 0.75)
    key_obj = bpy.data.objects.new("CharSelectWarmKey", key)
    scene.collection.objects.link(key_obj)
    key_obj.location = (180.0, -140.0, 210.0)
    key_obj.rotation_euler = (mathutils.Vector((0.0, 0.0, 0.0)) - key_obj.location).to_track_quat("-Z", "Y").to_euler()
    studio_objs.append(key_obj)

    rim = bpy.data.lights.new("CharSelectCoolRim", type="AREA")
    rim.energy = 70000.0
    rim.size = 120.0
    rim.color = (0.45, 0.78, 1.0)
    rim_obj = bpy.data.objects.new("CharSelectCoolRim", rim)
    scene.collection.objects.link(rim_obj)
    rim_obj.location = (-170.0, 160.0, 150.0)
    rim_obj.rotation_euler = (mathutils.Vector((0.0, 0.0, 0.0)) - rim_obj.location).to_track_quat("-Z", "Y").to_euler()
    studio_objs.append(rim_obj)

    fill = bpy.data.lights.new("CharSelectFill", type="AREA")
    fill.energy = 28000.0
    fill.size = 180.0
    fill.color = (0.85, 0.90, 1.0)
    fill_obj = bpy.data.objects.new("CharSelectFill", fill)
    scene.collection.objects.link(fill_obj)
    fill_obj.location = (0.0, -210.0, 95.0)
    fill_obj.rotation_euler = (mathutils.Vector((0.0, 0.0, 0.0)) - fill_obj.location).to_track_quat("-Z", "Y").to_euler()
    studio_objs.append(fill_obj)

    return studio_objs


def render_pedestal_sheet(scene: bpy.types.Scene, tmp_dir: str, out_path: str) -> None:
    # Add a temporary emissive/gold silhouette stand-in at Z=0..100 for the 1st panel reflection check
    bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=12.0, depth=96.0, location=(0.0, 0.0, 48.0))
    ref_stand = bpy.context.active_object
    ref_stand.name = "TempCharReflectionRef"
    rmat = bpy.data.materials.new("M_TempRef")
    rmat.use_nodes = True
    rbsdf = rmat.node_tree.nodes.get("Principled BSDF")
    rbsdf.inputs["Base Color"].default_value = (0.20, 0.65, 1.0, 1.0)
    if "Emission Color" in rbsdf.inputs:
        rbsdf.inputs["Emission Color"].default_value = (0.20, 0.65, 1.0, 1.0)
        rbsdf.inputs["Emission Strength"].default_value = 3.0
    ref_stand.data.materials.append(rmat)

    views = [
        ((240.0, -220.0, 115.0), (0.0, 0.0, 12.0), 42.0, True),   # Top-Left: 3/4 with Z=0 reflection check
        ((0.0, -0.1, 340.0), (0.0, 0.0, 0.0), 46.0, False),       # Top-Right: Top-Down Emblem & Rune Ring
        ((280.0, 0.0, 16.0), (0.0, 0.0, -10.0), 45.0, False),     # Bottom-Left: Low Side Flush Z=0 Profile
        ((130.0, -95.0, 52.0), (65.0, -45.0, -8.0), 50.0, False), # Bottom-Right: Close-up Buttress & Rune Trim
    ]

    panels: list[np.ndarray] = []
    for idx, (loc, target, lens, show_ref) in enumerate(views):
        ref_stand.hide_render = not show_ref
        cam_data = bpy.data.cameras.new(f"PedCam_{idx}")
        cam_data.lens = lens
        cam_obj = bpy.data.objects.new(f"PedCam_{idx}", cam_data)
        scene.collection.objects.link(cam_obj)
        cam_obj.location = loc
        cam_obj.rotation_euler = (mathutils.Vector(target) - mathutils.Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        scene.camera = cam_obj

        tmp_png = os.path.join(tmp_dir, f"_ped_view_{idx}.png")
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

    bpy.data.objects.remove(ref_stand, do_unlink=True)

    ph, pw, _ = panels[0].shape
    sheet = np.zeros((ph * 2, pw * 2, 4), dtype=np.float32)
    sheet[ph : 2 * ph, 0:pw] = panels[0]
    sheet[ph : 2 * ph, pw : 2 * pw] = panels[1]
    sheet[0:ph, 0:pw] = panels[2]
    sheet[0:ph, pw : 2 * pw] = panels[3]
    sheet[ph - 1 : ph + 1, :, :3] = 0.28
    sheet[:, pw - 1 : pw + 1, :3] = 0.28
    sheet[..., 3] = 1.0
    save_rgba_png("M2_Pedestal_Angles", sheet, out_path, colorspace="sRGB", has_alpha=False)


def main() -> int:
    project_root = resolve_project_root()
    export_dir = os.path.join(project_root, "Saved", "BlenderExports", "M2")
    art_dir = os.path.join(project_root, "ArtSource")
    render_dir = os.path.join(art_dir, "Renders")

    for d in (export_dir, art_dir, render_dir):
        assert_outside_content(project_root, d)
        os.makedirs(d, exist_ok=True)

    scene = configure_ue5_scene()
    print(f"[M2 Pedestal] Blender={bpy.app.version_string} | numpy={np.__version__}")

    bc_path, n_path, orm_path = generate_pedestal_textures(export_dir)
    ped_obj, tris = build_pedestal_mesh(bc_path, n_path, orm_path)

    xs = [v.co.x for v in ped_obj.data.vertices]
    ys = [v.co.y for v in ped_obj.data.vertices]
    zs = [v.co.z for v in ped_obj.data.vertices]
    print(
        f"[M2 Pedestal] tris={tris} | "
        f"bounds_cm=([{min(xs):.2f},{max(xs):.2f}], [{min(ys):.2f},{max(ys):.2f}], [{min(zs):.2f},{max(zs):.2f}])"
    )
    assert 3000 <= tris <= 12000, f"Pedestal tris {tris} outside 3,000-12,000 budget!"
    assert abs(max(zs)) < 1e-4, f"Expected top surface flush at Z=0.0, got max(Z)={max(zs)}"

    fbx_path, glb_path = export_pedestal(ped_obj, export_dir)
    print(f"[M2 Export] {fbx_path} ({os.path.getsize(fbx_path)} B), {glb_path} ({os.path.getsize(glb_path)} B)")

    setup_studio(scene)
    angles_png = os.path.join(render_dir, "M2_Pedestal_Angles.png")
    render_pedestal_sheet(scene, export_dir, angles_png)
    print(f"[M2 Render] {angles_png} ({os.path.getsize(angles_png)} B)")

    blend_path = os.path.join(art_dir, "charselect_pedestal.blend")
    bpy.ops.wm.save_as_mainfile(filepath=blend_path)
    print(f"[M2 Blend] {blend_path} ({os.path.getsize(blend_path)} B)")
    print("M2_CHARSELECT_PEDESTAL_OK")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception:
        import traceback
        traceback.print_exc()
        sys.exit(1)
