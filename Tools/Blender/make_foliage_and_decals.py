#!/usr/bin/env python3
r"""
UEZEST Milestone 1 — Blender Foliage & Street Storytelling Decal Generator

Generates:
1. Textures in Saved/BlenderExports/M1/ (strictly outside Content/):
   - T_RanFlowerCluster_BC.png (+ _N.png, _ORM.png)  [1024x1024]
   - T_RanDecal_Cracks.png (+ _N.png)               [1024x1024]
   - T_RanDecal_Leaves.png (+ _N.png, _ORM.png)     [1024x1024]
   - T_RanDecal_DrainGrate.png (+ _N.png, _ORM.png) [1024x1024]
   - T_RanDecal_Puddle.png                          [1024x1024]
2. 3D Foliage Asset SM_RanFlowerCluster_A:
   - UE5 units: METRIC, scale_length=0.01 (1 unit = 1 cm), +X Forward, +Z Up
   - Pivot at ground base Z=0, root skirt Z=-2.0 cm, ~380-460 tris LOD0
   - Vertex color Col.RGB = wind sway / AO weight (0.0 at Z<=0 -> 1.0 at tips)
   - Saved in ArtSource/foliage_pack.blend
   - Exported to Saved/BlenderExports/M1/SM_RanFlowerCluster_A.fbx & .glb
3. Multi-angle Blender EEVEE verification renders in ArtSource/Renders/:
   - M1_Foliage_Perspective.png
   - M1_Foliage_Top.png
   - M1_Foliage_Side.png
   - M1_Foliage_Decals_Preview.png

Usage:
  "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --python Tools\Blender\make_foliage_and_decals.py
"""

from __future__ import annotations

import math
import os
import sys
from typing import Callable

import bmesh
import bpy
import mathutils
import numpy as np


# ---------------------------------------------------------------------------
# Path & Scene Helpers
# ---------------------------------------------------------------------------

def resolve_project_root() -> str:
    return os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def assert_outside_content(project_root: str, path: str) -> None:
    content_dir = os.path.abspath(os.path.join(project_root, "Content"))
    target = os.path.abspath(path)
    if os.path.commonpath([target, content_dir]) == content_dir:
        raise ValueError(f"Refusing to write Blender staging artifact inside Content/: {target}")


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
    has_alpha: bool = True,
) -> bpy.types.Image:
    """
    rgba_bottom_up: float32 array of shape (H, W, 4), row 0 = bottom (UV v=0).
    """
    h, w, c = rgba_bottom_up.shape
    assert c == 4
    arr = np.clip(rgba_bottom_up, 0.0, 1.0).astype(np.float32)

    img = bpy.data.images.new(name, width=w, height=h, alpha=has_alpha)
    img.colorspace_settings.name = colorspace
    img.alpha_mode = "STRAIGHT"
    img.pixels.foreach_set(arr.ravel())
    img.filepath_raw = out_path
    img.file_format = "PNG"
    img.save()
    return img


# ---------------------------------------------------------------------------
# Fast Vectorized Noise, Color Dilation & Normal-Map Utilities (numpy)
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


def fbm_2d(u: np.ndarray, v: np.ndarray, base_period: int = 6, octaves: int = 4, seed: int = 17) -> np.ndarray:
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


def smoothstep(edge0: np.ndarray | float, edge1: np.ndarray | float, x: np.ndarray | float) -> np.ndarray | float:
    denom = edge1 - edge0
    safe_denom = np.where(np.abs(denom) < 1e-6, np.where(denom >= 0.0, 1e-6, -1e-6), denom)
    t = np.clip((x - edge0) / safe_denom, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def dilate_rgb_beyond_alpha(rgba: np.ndarray, alpha_thresh: float = 0.05, passes: int = 16) -> np.ndarray:
    """
    Extends valid foreground RGB into transparent background pixels so UE5 mipmapping
    produces zero dark/white fringe halos around alpha-masked leaves and petals.
    """
    out = rgba.copy()
    rgb = out[..., :3]
    valid = out[..., 3] > alpha_thresh

    for _ in range(passes):
        if np.all(valid):
            break
        accum = np.zeros_like(rgb)
        weight = np.zeros(valid.shape, dtype=np.float32)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dx == 0 and dy == 0:
                    continue
                shifted_v = np.roll(np.roll(valid, dy, axis=0), dx, axis=1)
                shifted_c = np.roll(np.roll(rgb, dy, axis=0), dx, axis=1)
                # Prevent wraparound from opposite border
                if dy == 1:
                    shifted_v[0, :] = False
                elif dy == -1:
                    shifted_v[-1, :] = False
                if dx == 1:
                    shifted_v[:, 0] = False
                elif dx == -1:
                    shifted_v[:, -1] = False
                w_val = 1.0 if (dx == 0 or dy == 0) else 0.7071
                mask_f = shifted_v.astype(np.float32) * w_val
                accum += shifted_c * mask_f[..., None]
                weight += mask_f
        fill = (~valid) & (weight > 0.0)
        if not np.any(fill):
            break
        rgb[fill] = accum[fill] / weight[fill, None]
        valid = valid | fill

    out[..., :3] = rgb
    return out


def height_to_directx_normal(height: np.ndarray, strength: float = 4.0) -> np.ndarray:
    """
    Converts a 2D height field (H, W) into a DirectX (-Y green) tangent-space normal RGBA array.
    """
    hl = np.roll(height, 1, axis=1)
    hr = np.roll(height, -1, axis=1)
    hd = np.roll(height, 1, axis=0)   # v - dv (bottom)
    hu = np.roll(height, -1, axis=0)  # v + dv (top)

    dx = (hl - hr) * strength
    # DirectX normal map: +G points down (-V), so (hd - hu) -> inverted vs OpenGL
    dy = (hu - hd) * strength
    dz = np.ones_like(height, dtype=np.float32)

    inv_len = 1.0 / np.sqrt(dx * dx + dy * dy + dz * dz + 1e-8)
    nx = dx * inv_len
    ny = dy * inv_len
    nz = dz * inv_len

    out = np.zeros((height.shape[0], height.shape[1], 4), dtype=np.float32)
    out[..., 0] = nx * 0.5 + 0.5
    out[..., 1] = ny * 0.5 + 0.5
    out[..., 2] = nz * 0.5 + 0.5
    out[..., 3] = 1.0
    return out


def composite_over(dst: np.ndarray, src_rgb: np.ndarray, src_a: np.ndarray, src_h: np.ndarray | None = None, dst_h: np.ndarray | None = None) -> None:
    """In-place straight-alpha Porter-Duff 'over' compositing into dst (H,W,4)."""
    a = np.clip(src_a, 0.0, 1.0)
    da = dst[..., 3]
    out_a = a + da * (1.0 - a)
    safe_a = np.maximum(out_a, 1e-6)
    dst[..., :3] = (src_rgb * a[..., None] + dst[..., :3] * (da * (1.0 - a))[..., None]) / safe_a[..., None]
    dst[..., 3] = out_a
    if src_h is not None and dst_h is not None:
        dst_h[:] = src_h * a + dst_h * (1.0 - a)


# ---------------------------------------------------------------------------
# 1. Texture Bake: T_RanFlowerCluster_BC / _N / _ORM (1024x1024)
# ---------------------------------------------------------------------------

def draw_clover_leaflet(
    uu: np.ndarray,
    vv: np.ndarray,
    cx: float,
    cy: float,
    angle: float,
    size: float,
    tone_shift: float,
    dst: np.ndarray,
    dst_h: np.ndarray,
) -> None:
    """Draws a crisp 3-leaflet clover rosette with pale-sage chevron marks + stem."""
    cos_a = math.cos(angle)
    sin_a = math.sin(angle)
    dx = uu - cx
    dy = vv - cy
    lx = dx * cos_a + dy * sin_a
    ly = -dx * sin_a + dy * cos_a

    # Short petiole stem downward
    stem_t = np.clip(-ly / (size * 1.45), 0.0, 1.0)
    stem_mask = (ly <= 0.01 * size) & (ly >= -size * 1.45)
    stem_half_w = size * (0.065 + 0.02 * stem_t)
    stem_dist = np.abs(lx - 0.08 * size * np.sin(stem_t * 2.5))
    stem_a = np.where(stem_mask, smoothstep(stem_half_w + 0.0025, stem_half_w - 0.0025, stem_dist), 0.0)
    stem_rgb = np.zeros((uu.shape[0], uu.shape[1], 3), dtype=np.float32)
    stem_rgb[..., 0] = 0.16 * tone_shift
    stem_rgb[..., 1] = 0.34 * tone_shift
    stem_rgb[..., 2] = 0.09 * tone_shift
    composite_over(dst, stem_rgb, stem_a, np.full_like(uu, 0.25), dst_h)

    # 3 heart/obovate leaflets arranged at -115, 0, +115 deg
    for idx, leaf_ang in enumerate((-2.02, 0.0, 2.02)):
        la = angle + leaf_ang
        ca, sa = math.cos(la), math.sin(la)
        # Shift center outward along leaflet axis
        ox = cx + math.sin(-la) * (size * 0.44)
        oy = cy + math.cos(-la) * (size * 0.44)
        px = (uu - ox) * ca + (vv - oy) * sa
        py = -(uu - ox) * sa + (vv - oy) * ca

        # Obovate / slightly heart-shaped clover leaflet
        nx = px / (size * 0.46)
        ny = py / (size * 0.46)
        # Taper base, round lobe tip with slight notch
        width_scale = 0.78 + 0.34 * np.clip(ny * 0.5 + 0.5, 0.0, 1.0)
        notch = 0.12 * np.exp(-((nx * 3.8) ** 2)) * smoothstep(0.25, 0.95, ny)
        r = np.sqrt((nx / np.maximum(width_scale, 0.35)) ** 2 + (ny + notch) ** 2)

        leaf_a = smoothstep(1.03, 0.94, r)
        # Pale crescent chevron inside each clover leaflet
        chev_r = np.sqrt((nx * 1.12) ** 2 + ((ny + 0.12) * 1.35) ** 2)
        chevron = np.exp(-(((chev_r - 0.52) / 0.12) ** 2)) * smoothstep(-0.35, 0.25, ny)
        # Midrib vein
        midrib = np.exp(-((nx / 0.07) ** 2)) * smoothstep(-0.8, 0.75, ny)

        shade = (0.86 + 0.22 * smoothstep(-0.6, 0.7, ny)) * (0.94 + 0.06 * ((idx % 2) * 2 - 1)) * tone_shift
        base_r = 0.13 * shade
        base_g = 0.38 * shade
        base_b = 0.10 * shade

        # Add chevron highlight + soft sunlit tip
        tip_glow = smoothstep(0.3, 0.95, r) * 0.04
        rgb = np.zeros((uu.shape[0], uu.shape[1], 3), dtype=np.float32)
        rgb[..., 0] = np.clip(base_r + 0.22 * chevron + 0.07 * midrib + tip_glow, 0.0, 1.0)
        rgb[..., 1] = np.clip(base_g + 0.24 * chevron + 0.11 * midrib + tip_glow * 1.5, 0.0, 1.0)
        rgb[..., 2] = np.clip(base_b + 0.15 * chevron + 0.03 * midrib, 0.0, 1.0)

        h_field = 0.40 + 0.25 * (1.0 - np.clip(r, 0.0, 1.0)) + 0.06 * midrib
        composite_over(dst, rgb, leaf_a, h_field, dst_h)


def draw_grass_blade(
    uu: np.ndarray,
    vv: np.ndarray,
    base_x: float,
    base_y: float,
    tip_x: float,
    tip_y: float,
    base_half_w: float,
    curve: float,
    base_col: tuple[float, float, float],
    tip_col: tuple[float, float, float],
    dst: np.ndarray,
    dst_h: np.ndarray,
) -> None:
    dy = max(tip_y - base_y, 1e-4)
    t = np.clip((vv - base_y) / dy, 0.0, 1.0)
    in_y = (vv >= base_y - 0.003) & (vv <= tip_y + 0.003)
    center_x = base_x + (tip_x - base_x) * (0.45 * t + 0.55 * t * t) + curve * np.sin(t * math.pi)
    half_w = base_half_w * np.power(np.maximum(1.0 - t, 0.0), 0.72)
    dist = np.abs(uu - center_x)
    alpha = np.where(in_y, smoothstep(half_w + 0.0028, half_w - 0.0022, dist), 0.0)

    vein = 0.88 + 0.18 * (1.0 - np.clip(dist / np.maximum(half_w, 1e-4), 0.0, 1.0))
    rgb = np.zeros((uu.shape[0], uu.shape[1], 3), dtype=np.float32)
    t_pow = np.power(t, 0.85)
    for ch in range(3):
        rgb[..., ch] = (base_col[ch] * (1.0 - t_pow) + tip_col[ch] * t_pow) * vein
    h_field = 0.30 + 0.20 * (1.0 - np.clip(dist / np.maximum(half_w, 1e-4), 0.0, 1.0)) + 0.15 * t
    composite_over(dst, rgb, alpha, h_field, dst_h)


def draw_blossom_sprite(
    uu: np.ndarray,
    vv: np.ndarray,
    cx: float,
    cy: float,
    radius: float,
    style: str,
    noise: np.ndarray,
    dst: np.ndarray,
    dst_h: np.ndarray,
) -> None:
    dx = uu - cx
    dy = vv - cy
    r = np.sqrt(dx * dx + dy * dy) / max(radius, 1e-5)
    theta = np.arctan2(dy, dx)

    if style == "daisy":
        n_petals = 11
        ang_mod = np.cos(theta * n_petals)
        petal_len = 0.80 + 0.22 * np.power(np.clip(ang_mod, 0.0, 1.0), 0.65)
        # Sharp cleft between petals
        petal_cleft = smoothstep(-0.55, 0.25, ang_mod)
        edge_r = petal_len * (0.42 + 0.58 * petal_cleft)
        petal_a = smoothstep(edge_r + 0.03, edge_r - 0.02, r)

        # Crisp ivory-white petals with cool cream crease & radial veins
        vein = 0.94 + 0.06 * np.cos(theta * n_petals * 2.0)
        petal_rgb = np.zeros((uu.shape[0], uu.shape[1], 3), dtype=np.float32)
        throat = smoothstep(0.18, 0.55, r)
        petal_rgb[..., 0] = np.clip((0.92 + 0.07 * throat) * vein + 0.02 * noise, 0.0, 1.0)
        petal_rgb[..., 1] = np.clip((0.90 + 0.08 * throat) * vein + 0.02 * noise, 0.0, 1.0)
        petal_rgb[..., 2] = np.clip((0.83 + 0.13 * throat) * vein + 0.02 * noise, 0.0, 1.0)
        composite_over(dst, petal_rgb, petal_a, 0.55 + 0.20 * smoothstep(0.2, 0.9, r), dst_h)

        # Golden pollen center disc with micro bumps
        disc_r = 0.28 + 0.015 * np.sin(theta * 17.0)
        disc_a = smoothstep(disc_r + 0.025, disc_r - 0.015, r)
        pollen_bump = 0.82 + 0.24 * noise + 0.10 * np.sin(r * 45.0) * np.cos(theta * 14.0)
        disc_rgb = np.zeros_like(petal_rgb)
        disc_rgb[..., 0] = np.clip(0.95 * pollen_bump, 0.0, 1.0)
        disc_rgb[..., 1] = np.clip(0.70 * pollen_bump * (1.0 - 0.25 * smoothstep(0.16, 0.28, r)), 0.0, 1.0)
        disc_rgb[..., 2] = np.clip(0.12 * pollen_bump, 0.0, 1.0)
        composite_over(dst, disc_rgb, disc_a, 0.85 + 0.12 * noise, dst_h)

    elif style == "sakura":
        n_petals = 5
        # Shift phase by +pi/10 so top petal points upright
        th = theta - math.pi * 0.5
        sector = (np.mod(th + math.pi / n_petals, 2.0 * math.pi / n_petals) - math.pi / n_petals)
        norm_sec = np.abs(sector) / (math.pi / n_petals)  # 0 at petal center, 1 at cleft
        # Classic sakura notched petal tip!
        notch = 0.17 * np.exp(-((norm_sec / 0.16) ** 2))
        petal_shape = 1.02 - 0.36 * (norm_sec ** 2.2) - notch
        cleft = smoothstep(0.98, 0.82, norm_sec)
        edge_r = petal_shape * (0.24 + 0.76 * cleft)
        petal_a = smoothstep(edge_r + 0.028, edge_r - 0.018, r)

        # Gradient: rich sakura rose throat -> soft blush-pink -> warm ivory-pink edge
        throat = smoothstep(0.12, 0.82, r)
        vein = 0.95 + 0.05 * np.cos(norm_sec * 18.0)
        petal_rgb = np.zeros((uu.shape[0], uu.shape[1], 3), dtype=np.float32)
        petal_rgb[..., 0] = np.clip((0.94 + 0.05 * throat) * vein, 0.0, 1.0)
        petal_rgb[..., 1] = np.clip((0.46 + 0.42 * throat) * vein + 0.03 * noise, 0.0, 1.0)
        petal_rgb[..., 2] = np.clip((0.62 + 0.30 * throat) * vein + 0.03 * noise, 0.0, 1.0)
        composite_over(dst, petal_rgb, petal_a, 0.58 + 0.22 * throat, dst_h)

        # Deep rose center & radiating stamen tips
        rays = np.power(np.clip(np.cos(theta * 15.0 + 0.4), 0.0, 1.0), 8.0)
        stamen_a = rays * smoothstep(0.06, 0.10, r) * smoothstep(0.32, 0.24, r)
        anther_a = rays * smoothstep(0.24, 0.27, r) * smoothstep(0.34, 0.30, r)
        center_a = smoothstep(0.16, 0.11, r)

        center_rgb = np.zeros_like(petal_rgb)
        center_rgb[..., 0] = 0.78
        center_rgb[..., 1] = 0.20
        center_rgb[..., 2] = 0.36
        composite_over(dst, center_rgb, np.maximum(center_a, stamen_a * 0.85), np.full_like(uu, 0.78), dst_h)

        anther_rgb = np.zeros_like(petal_rgb)
        anther_rgb[..., 0] = 0.98
        anther_rgb[..., 1] = 0.82
        anther_rgb[..., 2] = 0.28
        composite_over(dst, anther_rgb, anther_a, np.full_like(uu, 0.88), dst_h)

    else:  # "buttercup"
        n_petals = 6
        th = theta + 0.25
        ang_cos = np.cos(th * n_petals)
        cleft = smoothstep(-0.72, 0.15, ang_cos)
        edge_r = (0.86 + 0.14 * np.clip(ang_cos, 0.0, 1.0)) * (0.34 + 0.66 * cleft)
        petal_a = smoothstep(edge_r + 0.025, edge_r - 0.018, r)

        throat = smoothstep(0.15, 0.85, r)
        vein = 0.94 + 0.06 * np.cos(th * n_petals * 3.0)
        petal_rgb = np.zeros((uu.shape[0], uu.shape[1], 3), dtype=np.float32)
        petal_rgb[..., 0] = np.clip((0.95 + 0.04 * throat) * vein, 0.0, 1.0)
        petal_rgb[..., 1] = np.clip((0.68 + 0.24 * throat) * vein + 0.02 * noise, 0.0, 1.0)
        petal_rgb[..., 2] = np.clip((0.08 + 0.16 * throat) * vein, 0.0, 1.0)
        composite_over(dst, petal_rgb, petal_a, 0.56 + 0.22 * throat, dst_h)

        disc_a = smoothstep(0.24, 0.18, r)
        disc_rgb = np.zeros_like(petal_rgb)
        disc_rgb[..., 0] = np.clip(0.84 + 0.12 * noise, 0.0, 1.0)
        disc_rgb[..., 1] = np.clip(0.42 + 0.14 * noise, 0.0, 1.0)
        disc_rgb[..., 2] = 0.06
        composite_over(dst, disc_rgb, disc_a, 0.82 + 0.12 * noise, dst_h)


def generate_flower_cluster_textures(out_dir: str) -> tuple[str, str, str]:
    size = 1024
    v_lin = (np.arange(size, dtype=np.float32) + 0.5) / size
    u_lin = (np.arange(size, dtype=np.float32) + 0.5) / size
    uu, vv = np.meshgrid(u_lin, v_lin)

    micro = fbm_2d(uu, vv, base_period=16, octaves=4, seed=401)
    rgba = np.zeros((size, size, 4), dtype=np.float32)
    height = np.zeros((size, size), dtype=np.float32)

    # Dedicated clean vertical botanical stem strip at u in [0.005, 0.015], v in [0.02, 0.54]
    # Guarantees 100% solid visible flower stems with zero alpha clipping near tips
    stem_strip = (uu >= 0.005) & (uu <= 0.015) & (vv >= 0.02) & (vv <= 0.54)
    stem_t = np.clip((vv - 0.02) / 0.52, 0.0, 1.0)
    stem_a = np.where(stem_strip, 1.0, 0.0)
    stem_rgb = np.zeros((size, size, 3), dtype=np.float32)
    stem_rgb[..., 0] = 0.12 + 0.16 * stem_t
    stem_rgb[..., 1] = 0.27 + 0.25 * stem_t
    stem_rgb[..., 2] = 0.06 + 0.07 * stem_t
    composite_over(rgba, stem_rgb, stem_a, 0.35 + 0.10 * stem_t, height)

    # --- Bottom-half 3 foliage regions (v in [0.02, 0.54]) ---
    # Region A (u in [0.02..0.33]) - tapered tight root tuft at bottom v=0.02
    blades_a = [
        (0.13, 0.02, 0.04, 0.42, 0.011, -0.016, (0.11, 0.24, 0.06), (0.30, 0.52, 0.14)),
        (0.15, 0.02, 0.11, 0.51, 0.012, 0.010, (0.12, 0.26, 0.07), (0.34, 0.58, 0.16)),
        (0.18, 0.02, 0.21, 0.48, 0.012, -0.012, (0.13, 0.27, 0.07), (0.38, 0.60, 0.17)),
        (0.20, 0.02, 0.29, 0.40, 0.011, 0.017, (0.11, 0.24, 0.06), (0.32, 0.54, 0.15)),
        (0.17, 0.02, 0.16, 0.53, 0.008, 0.005, (0.14, 0.29, 0.08), (0.35, 0.58, 0.16)),
    ]
    for b in blades_a:
        draw_grass_blade(uu, vv, *b, rgba, height)
    draw_clover_leaflet(uu, vv, 0.10, 0.20, 0.35, 0.072, 0.94, rgba, height)
    draw_clover_leaflet(uu, vv, 0.23, 0.24, -0.45, 0.078, 1.02, rgba, height)
    draw_clover_leaflet(uu, vv, 0.16, 0.37, 0.15, 0.068, 1.08, rgba, height)

    # Region B (u in [0.35..0.66])
    blades_b = [
        (0.46, 0.02, 0.38, 0.44, 0.011, -0.014, (0.12, 0.25, 0.06), (0.33, 0.56, 0.15)),
        (0.48, 0.02, 0.44, 0.52, 0.012, 0.012, (0.13, 0.27, 0.07), (0.38, 0.61, 0.17)),
        (0.51, 0.02, 0.56, 0.50, 0.012, -0.010, (0.12, 0.26, 0.07), (0.35, 0.59, 0.16)),
        (0.53, 0.02, 0.63, 0.41, 0.011, 0.016, (0.11, 0.24, 0.06), (0.31, 0.53, 0.14)),
        (0.50, 0.02, 0.51, 0.53, 0.008, -0.004, (0.14, 0.28, 0.08), (0.36, 0.59, 0.16)),
    ]
    for b in blades_b:
        draw_grass_blade(uu, vv, *b, rgba, height)
    draw_clover_leaflet(uu, vv, 0.43, 0.24, -0.25, 0.076, 1.04, rgba, height)
    draw_clover_leaflet(uu, vv, 0.56, 0.21, 0.48, 0.074, 0.96, rgba, height)
    draw_clover_leaflet(uu, vv, 0.50, 0.37, -0.10, 0.068, 1.10, rgba, height)

    # Region C (u in [0.68..0.98]) — lush grass clump + clover base
    blades_c = [
        (0.79, 0.02, 0.70, 0.38, 0.011, -0.016, (0.11, 0.23, 0.06), (0.29, 0.50, 0.13)),
        (0.81, 0.02, 0.76, 0.49, 0.012, 0.012, (0.13, 0.27, 0.07), (0.36, 0.58, 0.16)),
        (0.83, 0.02, 0.82, 0.53, 0.013, -0.008, (0.14, 0.29, 0.08), (0.40, 0.62, 0.18)),
        (0.85, 0.02, 0.90, 0.50, 0.012, 0.010, (0.13, 0.27, 0.07), (0.37, 0.59, 0.17)),
        (0.87, 0.02, 0.96, 0.40, 0.011, 0.017, (0.11, 0.24, 0.06), (0.31, 0.52, 0.14)),
    ]
    for b in blades_c:
        draw_grass_blade(uu, vv, *b, rgba, height)
    draw_clover_leaflet(uu, vv, 0.77, 0.18, 0.22, 0.068, 0.98, rgba, height)
    draw_clover_leaflet(uu, vv, 0.89, 0.21, -0.38, 0.070, 1.03, rgba, height)

    # Apply subtle micro-variation across foliage base
    foliage_zone = vv < 0.56
    rgba[..., :3] = np.where(
        foliage_zone[..., None],
        np.clip(rgba[..., :3] * (0.92 + 0.16 * micro[..., None]), 0.0, 1.0),
        rgba[..., :3],
    )

    # --- Top-half 3 crisp blossom sprites (v in [0.59, 0.97]) ---
    draw_blossom_sprite(uu, vv, 0.175, 0.78, 0.145, "daisy", micro, rgba, height)
    draw_blossom_sprite(uu, vv, 0.500, 0.78, 0.145, "sakura", micro, rgba, height)
    draw_blossom_sprite(uu, vv, 0.825, 0.78, 0.145, "buttercup", micro, rgba, height)

    # Color dilation so mipmaps never produce dark/white alpha halos
    rgba = dilate_rgb_beyond_alpha(rgba, alpha_thresh=0.08, passes=18)

    bc_path = os.path.join(out_dir, "T_RanFlowerCluster_BC.png")
    save_rgba_png("T_RanFlowerCluster_BC", rgba, bc_path, colorspace="sRGB", has_alpha=True)

    # Normal map
    norm_rgba = height_to_directx_normal(height, strength=4.5)
    # Flatten normals outside silhouette
    fg = smoothstep(0.05, 0.35, rgba[..., 3])
    norm_rgba[..., 0] = 0.5 + (norm_rgba[..., 0] - 0.5) * fg
    norm_rgba[..., 1] = 0.5 + (norm_rgba[..., 1] - 0.5) * fg
    norm_rgba[..., 2] = 1.0 - (1.0 - norm_rgba[..., 2]) * fg
    n_path = os.path.join(out_dir, "T_RanFlowerCluster_N.png")
    save_rgba_png("T_RanFlowerCluster_N", norm_rgba, n_path, colorspace="Non-Color", has_alpha=False)

    # ORM map: R=AO, G=Roughness, B=Metallic (0.0)
    orm = np.zeros((size, size, 4), dtype=np.float32)
    is_flower = vv >= 0.56
    ao = np.where(is_flower, 0.75 + 0.25 * height, 0.50 + 0.50 * smoothstep(0.02, 0.32, vv))
    rough = np.where(is_flower, 0.46 + 0.12 * micro, 0.54 + 0.14 * micro)
    orm[..., 0] = np.clip(ao, 0.0, 1.0)
    orm[..., 1] = np.clip(rough, 0.0, 1.0)
    orm[..., 2] = 0.0
    orm[..., 3] = 1.0
    orm_path = os.path.join(out_dir, "T_RanFlowerCluster_ORM.png")
    save_rgba_png("T_RanFlowerCluster_ORM", orm, orm_path, colorspace="Non-Color", has_alpha=False)

    return bc_path, n_path, orm_path


# ---------------------------------------------------------------------------
# 2. Street Storytelling Decal Textures (1024x1024)
# ---------------------------------------------------------------------------

def segment_distance_grid(uu: np.ndarray, vv: np.ndarray, p0: tuple[float, float], p1: tuple[float, float]) -> np.ndarray:
    vx = p1[0] - p0[0]
    vy = p1[1] - p0[1]
    len_sq = vx * vx + vy * vy + 1e-12
    t = np.clip(((uu - p0[0]) * vx + (vv - p0[1]) * vy) / len_sq, 0.0, 1.0)
    px = p0[0] + t * vx
    py = p0[1] + t * vy
    return np.sqrt((uu - px) ** 2 + (vv - py) ** 2)


def generate_decal_cracks(out_dir: str) -> tuple[str, str]:
    size = 1024
    lin = (np.arange(size, dtype=np.float32) + 0.5) / size
    uu, vv = np.meshgrid(lin, lin)

    warp_x = (fbm_2d(uu, vv, base_period=8, octaves=4, seed=101) - 0.5) * 0.045
    warp_y = (fbm_2d(uu, vv, base_period=8, octaves=4, seed=202) - 0.5) * 0.045
    wu = uu + warp_x
    wv = vv + warp_y

    rng = np.random.default_rng(4201)
    min_dist = np.full_like(uu, 10.0)

    def add_jagged_crack(pts: list[tuple[float, float]], width_scale: float) -> None:
        nonlocal min_dist
        for i in range(len(pts) - 1):
            d = segment_distance_grid(wu, wv, pts[i], pts[i + 1]) / width_scale
            min_dist = np.minimum(min_dist, d)

    # Main diagonal & branching street cracks staying strictly inside [0.10, 0.90]
    main_branches = [
        ([(0.50, 0.50), (0.40, 0.58), (0.31, 0.63), (0.21, 0.72), (0.14, 0.77)], 1.0),
        ([(0.50, 0.50), (0.61, 0.44), (0.71, 0.39), (0.81, 0.30), (0.87, 0.24)], 1.0),
        ([(0.50, 0.50), (0.56, 0.60), (0.63, 0.71), (0.72, 0.80)], 0.85),
        ([(0.50, 0.50), (0.42, 0.39), (0.35, 0.28), (0.26, 0.19)], 0.80),
        # Secondary hairline forks
        ([(0.40, 0.58), (0.43, 0.69), (0.46, 0.79)], 0.62),
        ([(0.61, 0.44), (0.60, 0.32), (0.56, 0.20)], 0.60),
        ([(0.31, 0.63), (0.22, 0.58), (0.15, 0.52)], 0.55),
        ([(0.71, 0.39), (0.80, 0.46), (0.86, 0.53)], 0.55),
        ([(0.56, 0.60), (0.67, 0.60), (0.77, 0.63)], 0.52),
    ]
    for pts, wscale in main_branches:
        # Subdivide slightly with tiny jitter for natural asphalt fracture look
        sub: list[tuple[float, float]] = [pts[0]]
        for k in range(len(pts) - 1):
            p0, p1 = pts[k], pts[k + 1]
            mx = 0.5 * (p0[0] + p1[0]) + float(rng.uniform(-0.016, 0.016))
            my = 0.5 * (p0[1] + p1[1]) + float(rng.uniform(-0.016, 0.016))
            sub.append((mx, my))
            sub.append(p1)
        add_jagged_crack(sub, wscale)

    grain = fbm_2d(uu, vv, base_period=32, octaves=3, seed=303)
    # Radial border fade so alpha reaches exact 0 well before canvas edges
    rad = np.sqrt((uu - 0.5) ** 2 + (vv - 0.5) ** 2)
    border_fade = smoothstep(0.46, 0.30, rad)

    core_crack = smoothstep(0.0065, 0.0018, min_dist)
    spall_halo = smoothstep(0.022 + 0.008 * grain, 0.004, min_dist)

    rgba = np.zeros((size, size, 4), dtype=np.float32)
    # Dark asphalt crevice inside, weathered dusty concrete/asphalt edge outside
    rgba[..., 0] = np.clip(0.16 * (1.0 - core_crack) + 0.03 * core_crack + 0.04 * grain, 0.0, 1.0)
    rgba[..., 1] = np.clip(0.16 * (1.0 - core_crack) + 0.03 * core_crack + 0.04 * grain, 0.0, 1.0)
    rgba[..., 2] = np.clip(0.17 * (1.0 - core_crack) + 0.035 * core_crack + 0.04 * grain, 0.0, 1.0)
    rgba[..., 3] = np.clip((core_crack * 0.96 + spall_halo * 0.38) * border_fade, 0.0, 1.0)

    rgba = dilate_rgb_beyond_alpha(rgba, alpha_thresh=0.03, passes=12)

    bc_path = os.path.join(out_dir, "T_RanDecal_Cracks.png")
    save_rgba_png("T_RanDecal_Cracks", rgba, bc_path, colorspace="sRGB", has_alpha=True)

    height = 0.65 - 0.55 * core_crack * border_fade + 0.08 * spall_halo * grain * border_fade
    norm = height_to_directx_normal(height, strength=5.0)
    n_path = os.path.join(out_dir, "T_RanDecal_Cracks_N.png")
    save_rgba_png("T_RanDecal_Cracks_N", norm, n_path, colorspace="Non-Color", has_alpha=False)
    return bc_path, n_path


def generate_decal_leaves(out_dir: str) -> tuple[str, str, str]:
    size = 1024
    lin = (np.arange(size, dtype=np.float32) + 0.5) / size
    uu, vv = np.meshgrid(lin, lin)
    micro = fbm_2d(uu, vv, base_period=24, octaves=3, seed=505)

    rgba = np.zeros((size, size, 4), dtype=np.float32)
    height = np.zeros((size, size), dtype=np.float32)

    rng = np.random.default_rng(4202)
    # 38 scattered fallen sakura petals & autumn leaves in natural wind-drift cluster
    palette = [
        # (tip_rgb, base_rgb, is_sakura_petal)
        ((0.96, 0.68, 0.78), (0.86, 0.42, 0.58), True),
        ((0.98, 0.80, 0.86), (0.90, 0.54, 0.68), True),
        ((0.88, 0.54, 0.14), (0.62, 0.28, 0.06), False),
        ((0.93, 0.68, 0.18), (0.72, 0.42, 0.08), False),
        ((0.76, 0.34, 0.12), (0.48, 0.18, 0.06), False),
    ]

    for i in range(40):
        # Loose diagonal curb drift, staying strictly within [0.12, 0.88]
        t = float(rng.uniform(0.0, 1.0))
        cx = 0.18 + 0.64 * t + float(rng.normal(0.0, 0.09))
        cy = 0.24 + 0.52 * (1.0 - 0.65 * t) + float(rng.normal(0.0, 0.10))
        cx = float(np.clip(cx, 0.12, 0.88))
        cy = float(np.clip(cy, 0.12, 0.88))
        ang = float(rng.uniform(-math.pi, math.pi))
        scale = float(rng.uniform(0.026, 0.048))
        col_tip, col_base, is_petal = palette[int(rng.integers(0, len(palette)))]

        ca, sa = math.cos(ang), math.sin(ang)
        lx = ((uu - cx) * ca + (vv - cy) * sa) / scale
        ly = (-(uu - cx) * sa + (vv - cy) * ca) / scale

        if is_petal:
            # Notched sakura petal
            notch = 0.18 * np.exp(-((ly * 4.0) ** 2)) * smoothstep(0.2, 0.9, lx)
            w = 0.56 * (0.65 + 0.45 * smoothstep(-0.8, 0.4, lx))
            r = np.sqrt((lx + notch) ** 2 + (ly / np.maximum(w, 0.2)) ** 2)
        else:
            # Curved botanical ovate autumn leaf (no diamond corners)
            ly_curved = ly - 0.10 * (lx ** 2)
            belly = np.power(np.clip(1.0 - (lx ** 2), 0.0, 1.0), 0.62)
            asym = 0.82 + 0.32 * smoothstep(-0.7, 0.4, lx)
            w = 0.54 * belly * asym
            r = np.sqrt((lx / 1.08) ** 2 + (ly_curved / np.maximum(w, 0.08)) ** 2)

        leaf_a = smoothstep(1.02, 0.88, r)
        vein_y = ly if is_petal else (ly - 0.10 * (lx ** 2))
        vein = np.exp(-((vein_y / 0.055) ** 2)) * smoothstep(-0.85, 0.80, lx)
        grad = smoothstep(-0.8, 0.8, lx)

        # Soft ambient contact shadow under each leaf
        sh_r = np.sqrt(((lx + 0.08) / 1.12) ** 2 + ((vein_y + 0.08) / 0.64) ** 2)
        sh_a = smoothstep(1.15, 0.60, sh_r) * 0.28
        sh_rgb = np.zeros((size, size, 3), dtype=np.float32)
        sh_rgb[..., 0] = 0.04
        sh_rgb[..., 1] = 0.03
        sh_rgb[..., 2] = 0.03
        composite_over(rgba, sh_rgb, sh_a * (1.0 - leaf_a * 0.5), None, None)

        rgb = np.zeros((size, size, 3), dtype=np.float32)
        for ch in range(3):
            c_val = col_base[ch] * (1.0 - grad) + col_tip[ch] * grad
            rgb[..., ch] = np.clip(c_val * (0.90 + 0.18 * micro) - 0.08 * vein, 0.0, 1.0)
        h_field = 0.45 + 0.25 * (1.0 - np.clip(r, 0.0, 1.0)) + 0.05 * vein
        composite_over(rgba, rgb, leaf_a, h_field, height)

    rgba = dilate_rgb_beyond_alpha(rgba, alpha_thresh=0.05, passes=14)
    bc_path = os.path.join(out_dir, "T_RanDecal_Leaves.png")
    save_rgba_png("T_RanDecal_Leaves", rgba, bc_path, colorspace="sRGB", has_alpha=True)

    norm = height_to_directx_normal(height, strength=3.5)
    n_path = os.path.join(out_dir, "T_RanDecal_Leaves_N.png")
    save_rgba_png("T_RanDecal_Leaves_N", norm, n_path, colorspace="Non-Color", has_alpha=False)

    orm = np.zeros((size, size, 4), dtype=np.float32)
    orm[..., 0] = np.clip(0.65 + 0.35 * height, 0.0, 1.0)
    orm[..., 1] = np.clip(0.55 + 0.15 * micro, 0.0, 1.0)
    orm[..., 2] = 0.0
    orm[..., 3] = 1.0
    orm_path = os.path.join(out_dir, "T_RanDecal_Leaves_ORM.png")
    save_rgba_png("T_RanDecal_Leaves_ORM", orm, orm_path, colorspace="Non-Color", has_alpha=False)
    return bc_path, n_path, orm_path


def generate_decal_drain_grate(out_dir: str) -> tuple[str, str, str]:
    size = 1024
    lin = (np.arange(size, dtype=np.float32) + 0.5) / size
    uu, vv = np.meshgrid(lin, lin)
    grime = fbm_2d(uu, vv, base_period=14, octaves=4, seed=606)
    pitting = fbm_2d(uu, vv, base_period=48, octaves=3, seed=707)

    # Signed distance to rounded rectangle helper
    def rounded_box_sdf(x: np.ndarray, y: np.ndarray, hx: float, hy: float, r: float) -> np.ndarray:
        qx = np.abs(x) - (hx - r)
        qy = np.abs(y) - (hy - r)
        outside = np.sqrt(np.maximum(qx, 0.0) ** 2 + np.maximum(qy, 0.0) ** 2)
        inside = np.minimum(np.maximum(qx, qy), 0.0)
        return outside + inside - r

    cx = uu - 0.5
    cy = vv - 0.5

    # Outer concrete seating collar + cast iron frame
    collar_sdf = rounded_box_sdf(cx, cy, 0.40, 0.29, 0.025)
    frame_sdf = rounded_box_sdf(cx, cy, 0.355, 0.245, 0.016)
    inner_sdf = rounded_box_sdf(cx, cy, 0.305, 0.195, 0.010)

    collar_mask = smoothstep(0.012, -0.008, collar_sdf)
    frame_mask = smoothstep(0.005, -0.004, frame_sdf)
    basin_mask = smoothstep(0.003, -0.003, inner_sdf)

    # 11 transverse iron grate bars + central longitudinal spine bar
    n_bars = 11
    bar_period = (np.abs(cx) / 0.305) * (n_bars * 0.5)
    bar_frac = np.abs(bar_period - np.round(bar_period))  # 0 at bar center, 0.5 at slot center
    trans_bar = smoothstep(0.24, 0.18, bar_frac)
    spine_bar = smoothstep(0.018, 0.012, np.abs(cy))
    grate_bars = np.maximum(trans_bar, spine_bar) * basin_mask

    # Solid iron = outer frame (excluding basin) OR grate bars inside basin
    iron_mask = np.clip(frame_mask * (1.0 - basin_mask) + grate_bars, 0.0, 1.0)
    slot_mask = np.clip(basin_mask * (1.0 - grate_bars), 0.0, 1.0)

    # 4 corner mounting bolt recesses on outer frame
    bolt_mask = np.zeros_like(uu)
    for bx in (-0.330, 0.330):
        for by in (-0.220, 0.220):
            bd = np.sqrt((cx - bx) ** 2 + (cy - by) ** 2)
            bolt_mask = np.maximum(bolt_mask, smoothstep(0.014, 0.008, bd))

    # Height field for crisp chamfered DirectX normal map
    frame_bevel = smoothstep(0.005, -0.014, frame_sdf) * (1.0 - smoothstep(-0.004, 0.005, inner_sdf) * 0.25)
    bar_bevel = np.maximum(
        smoothstep(0.24, 0.13, bar_frac),
        smoothstep(0.018, 0.008, np.abs(cy)),
    ) * basin_mask
    height = (
        0.25 * collar_mask
        + 0.45 * frame_bevel
        + 0.42 * bar_bevel
        - 0.45 * slot_mask
        - 0.12 * bolt_mask
        + 0.03 * pitting * iron_mask
    )

    # Colors: weathered concrete rim, dark cast iron with subtle rust & worn metallic edge highlights
    concrete_rgb = np.zeros((size, size, 3), dtype=np.float32)
    concrete_rgb[..., 0] = 0.24 + 0.08 * grime
    concrete_rgb[..., 1] = 0.24 + 0.08 * grime
    concrete_rgb[..., 2] = 0.25 + 0.07 * grime

    rust = smoothstep(0.55, 0.80, grime) * 0.55
    iron_rgb = np.zeros((size, size, 3), dtype=np.float32)
    edge_wear = smoothstep(0.14, 0.24, bar_frac) * grate_bars + smoothstep(-0.014, -0.002, frame_sdf) * frame_mask
    top_sheen = (grate_bars + frame_mask * (1.0 - basin_mask)) * 0.10
    iron_rgb[..., 0] = np.clip(0.15 + top_sheen + 0.10 * rust + 0.13 * edge_wear + 0.04 * pitting, 0.0, 1.0)
    iron_rgb[..., 1] = np.clip(0.155 + top_sheen + 0.05 * rust + 0.13 * edge_wear + 0.04 * pitting, 0.0, 1.0)
    iron_rgb[..., 2] = np.clip(0.165 + top_sheen + 0.02 * rust + 0.14 * edge_wear + 0.04 * pitting, 0.0, 1.0)

    slot_rgb = np.zeros_like(iron_rgb)
    slot_rgb[..., 0] = 0.018
    slot_rgb[..., 1] = 0.020
    slot_rgb[..., 2] = 0.024

    rgba = np.zeros((size, size, 4), dtype=np.float32)
    # Soft outer fade on concrete collar
    outer_alpha = smoothstep(0.028, -0.005, collar_sdf)
    rgb = (
        concrete_rgb * (collar_mask * (1.0 - frame_mask))[..., None]
        + iron_rgb * iron_mask[..., None]
        + slot_rgb * slot_mask[..., None]
    )
    rgba[..., :3] = np.clip(rgb, 0.0, 1.0)
    rgba[..., 3] = np.clip(np.maximum(frame_mask, outer_alpha * 0.85), 0.0, 1.0)
    rgba = dilate_rgb_beyond_alpha(rgba, alpha_thresh=0.05, passes=10)

    bc_path = os.path.join(out_dir, "T_RanDecal_DrainGrate.png")
    save_rgba_png("T_RanDecal_DrainGrate", rgba, bc_path, colorspace="sRGB", has_alpha=True)

    norm = height_to_directx_normal(height, strength=6.5)
    n_path = os.path.join(out_dir, "T_RanDecal_DrainGrate_N.png")
    save_rgba_png("T_RanDecal_DrainGrate_N", norm, n_path, colorspace="Non-Color", has_alpha=False)

    orm = np.zeros((size, size, 4), dtype=np.float32)
    orm[..., 0] = np.clip(1.0 - 0.82 * slot_mask - 0.25 * bolt_mask, 0.10, 1.0)  # AO
    orm[..., 1] = np.clip(0.84 * (1.0 - iron_mask) + (0.38 + 0.30 * grime) * iron_mask, 0.15, 0.95)  # Roughness
    orm[..., 2] = np.clip(0.82 * iron_mask * (1.0 - 0.45 * rust), 0.0, 1.0)  # Metallic
    orm[..., 3] = 1.0
    orm_path = os.path.join(out_dir, "T_RanDecal_DrainGrate_ORM.png")
    save_rgba_png("T_RanDecal_DrainGrate_ORM", orm, orm_path, colorspace="Non-Color", has_alpha=False)

    return bc_path, n_path, orm_path


def generate_decal_puddle(out_dir: str) -> str:
    size = 1024
    lin = (np.arange(size, dtype=np.float32) + 0.5) / size
    uu, vv = np.meshgrid(lin, lin)

    # Multi-lobe domain-warped organic puddle shape strictly contained within r < 0.44
    wx = (fbm_2d(uu, vv, base_period=5, octaves=4, seed=811) - 0.5) * 0.12
    wy = (fbm_2d(uu, vv, base_period=5, octaves=4, seed=812) - 0.5) * 0.12
    wuu = uu + wx
    wvv = vv + wy
    lobes = [
        (0.49, 0.51, 0.25, 0.17, 0.30),
        (0.62, 0.46, 0.17, 0.12, -0.35),
        (0.36, 0.44, 0.15, 0.12, 0.65),
        (0.52, 0.63, 0.13, 0.10, -0.15),
    ]
    lobe_field = np.zeros_like(uu)
    for lx, ly, rx, ry, rot in lobes:
        ca, sa = math.cos(rot), math.sin(rot)
        dx = (wuu - lx) * ca + (wvv - ly) * sa
        dy = -(wuu - lx) * sa + (wvv - ly) * ca
        d = np.sqrt((dx / rx) ** 2 + (dy / ry) ** 2)
        lobe_field = np.maximum(lobe_field, np.clip(1.0 - d, 0.0, 1.0))

    warp = fbm_2d(uu, vv, base_period=6, octaves=4, seed=808)
    ripples = fbm_2d(uu, vv, base_period=18, octaves=3, seed=909)
    rad = np.sqrt((uu - 0.5) ** 2 + (vv - 0.5) ** 2)
    border_guard = smoothstep(0.46, 0.30, rad)

    organic = (lobe_field * 0.78 + (warp - 0.40) * 0.32) * border_guard
    puddle_core = smoothstep(0.24, 0.37, organic)
    damp_rim = smoothstep(0.12, 0.29, organic)
    ripple_mod = 0.5 + (ripples - 0.5) * 0.22 * puddle_core

    rgba = np.zeros((size, size, 4), dtype=np.float32)
    # Clean dark wet asphalt RGB + organic alpha mask (and ripple variation)
    wet_tint = 0.05 + 0.04 * (1.0 - puddle_core) + 0.03 * (ripple_mod - 0.5)
    rgba[..., 0] = np.clip(wet_tint, 0.0, 1.0)
    rgba[..., 1] = np.clip(wet_tint * 1.05, 0.0, 1.0)
    rgba[..., 2] = np.clip(wet_tint * 1.18, 0.0, 1.0)
    rgba[..., 3] = np.clip(puddle_core * 0.88 + damp_rim * 0.28, 0.0, 1.0)

    out_path = os.path.join(out_dir, "T_RanDecal_Puddle.png")
    save_rgba_png("T_RanDecal_Puddle", rgba, out_path, colorspace="sRGB", has_alpha=True)
    return out_path


# ---------------------------------------------------------------------------
# 3. 3D Mesh Creation: SM_RanFlowerCluster_A
# ---------------------------------------------------------------------------

def build_flower_cluster_mesh(
    bc_tex_path: str,
    n_tex_path: str,
    orm_tex_path: str,
) -> tuple[bpy.types.Object, int]:
    """
    Creates SM_RanFlowerCluster_A in UE5 cm scale (+X Forward, +Z Up):
    - Pivot at (0, 0, 0), root skirt at Z = -2.0 cm, tips at Z ~ 33.5 cm
    - 150-800 tris budget (targeting ~420 tris)
    - Smooth upward foliage normals
    - Vertex Color 'Col' with R=G=B=wind_weight (0.0 for Z<=0 -> 1.0 at max Z)
    """
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    col_layer = bm.loops.layers.color.new("Col")

    max_height_cm = 34.0

    def wind_weight_for_z(z_cm: float) -> float:
        if z_cm <= 0.5:
            return 0.0
        t = max(0.0, min(1.0, (z_cm - 0.5) / (max_height_cm - 0.5)))
        return t ** 1.15

    def add_quad(
        v0: bmesh.types.BMVert,
        v1: bmesh.types.BMVert,
        v2: bmesh.types.BMVert,
        v3: bmesh.types.BMVert,
        uv0: tuple[float, float],
        uv1: tuple[float, float],
        uv2: tuple[float, float],
        uv3: tuple[float, float],
        w_override: float | None = None,
    ) -> None:
        face = bm.faces.new((v0, v1, v2, v3))
        face.smooth = True
        uvs = (uv0, uv1, uv2, uv3)
        for loop, uv in zip(face.loops, uvs):
            loop[uv_layer].uv = uv
            w = w_override if w_override is not None else wind_weight_for_z(loop.vert.co.z)
            loop[col_layer] = (w, w, w, 1.0)

    # --- A. 11 curved cambered clover/grass cushion cards (3 high x 2 wide = 12 tris each -> 132 tris) ---
    uv_regions = [
        (0.03, 0.32, 0.02, 0.53),  # Region A
        (0.36, 0.65, 0.02, 0.53),  # Region B
        (0.69, 0.97, 0.02, 0.53),  # Region C
    ]

    for c in range(11):
        ang = (c / 11.0) * math.pi + (0.16 if c % 2 else -0.09)
        dir_v = mathutils.Vector((math.cos(ang), math.sin(ang), 0.0))
        perp_v = mathutils.Vector((-dir_v.y, dir_v.x, 0.0))

        rad_off = 2.5 + 3.2 * math.sin(c * 1.9)
        off_ang = ang * 2.1 + 0.5
        center = mathutils.Vector((math.cos(off_ang) * rad_off, math.sin(off_ang) * rad_off, 0.0))

        half_w = 17.5 + 2.8 * math.cos(c * 1.3)
        height = 20.5 + 4.5 * abs(math.sin(c * 1.7))
        arch_out = 6.2 + 2.5 * math.cos(c * 2.1)
        camber = 2.8

        u0, u1, v0, v1 = uv_regions[c % 3]
        um = 0.5 * (u0 + u1)

        z_levels = [-2.0, height * 0.34, height * 0.68, height]
        rows: list[list[bmesh.types.BMVert]] = []
        v_coords = [v0, v0 + (v1 - v0) * 0.35, v0 + (v1 - v0) * 0.68, v1]

        for r_idx, z_val in enumerate(z_levels):
            t_h = max(0.0, z_val / height)
            # Taper root skirt inward (0.48 at Z=-2) so cluster emerges from a tight soil tuft
            root_taper = 0.48 + 0.52 * min(1.0, t_h / 0.34)
            w_scale = root_taper * (1.0 - 0.14 * (t_h ** 1.3))
            bend = perp_v * (arch_out * (t_h ** 1.45))
            row_verts = []
            for s_idx, sx in enumerate((-1.0, 0.0, 1.0)):
                camber_off = perp_v * (camber * (1.0 - abs(sx)))
                pos = center + dir_v * (sx * half_w * w_scale) + bend + camber_off + mathutils.Vector((0.0, 0.0, z_val))
                row_verts.append(bm.verts.new(pos))
            rows.append(row_verts)

        u_cols = [u0, um, u1]
        for r_idx in range(3):
            for s_idx in range(2):
                add_quad(
                    rows[r_idx][s_idx],
                    rows[r_idx][s_idx + 1],
                    rows[r_idx + 1][s_idx + 1],
                    rows[r_idx + 1][s_idx],
                    (u_cols[s_idx], v_coords[r_idx]),
                    (u_cols[s_idx + 1], v_coords[r_idx]),
                    (u_cols[s_idx + 1], v_coords[r_idx + 1]),
                    (u_cols[s_idx], v_coords[r_idx + 1]),
                )

    # --- B. 8 outward-splayed low clover rosettes (2x1 quads = 4 tris each -> 32 tris) ---
    for s in range(8):
        ang = (s / 8.0) * (2.0 * math.pi) + 0.25
        out_v = mathutils.Vector((math.cos(ang), math.sin(ang), 0.0))
        side_v = mathutils.Vector((-out_v.y, out_v.x, 0.0))
        u0, u1, v0, v1 = uv_regions[(s + 1) % 2]  # clover-rich A or B
        inner_r = 1.0 if (s % 2 == 0) else 4.0
        outer_r = 21.0 if (s % 2 == 0) else 25.0
        top_z = 11.5 if (s % 2 == 0) else 9.0

        p_bl = out_v * inner_r - side_v * 9.0 + mathutils.Vector((0.0, 0.0, -2.0))
        p_br = out_v * inner_r + side_v * 9.0 + mathutils.Vector((0.0, 0.0, -2.0))
        p_ml = out_v * (0.5 * (inner_r + outer_r)) - side_v * 12.5 + mathutils.Vector((0.0, 0.0, top_z * 0.62))
        p_mr = out_v * (0.5 * (inner_r + outer_r)) + side_v * 12.5 + mathutils.Vector((0.0, 0.0, top_z * 0.62))
        p_tl = out_v * outer_r - side_v * 10.5 + mathutils.Vector((0.0, 0.0, top_z))
        p_tr = out_v * outer_r + side_v * 10.5 + mathutils.Vector((0.0, 0.0, top_z))

        v_bl, v_br = bm.verts.new(p_bl), bm.verts.new(p_br)
        v_ml, v_mr = bm.verts.new(p_ml), bm.verts.new(p_mr)
        v_tl, v_tr = bm.verts.new(p_tl), bm.verts.new(p_tr)
        vm = v0 + (v1 - v0) * 0.5
        add_quad(v_bl, v_br, v_mr, v_ml, (u0, v0), (u1, v0), (u1, vm), (u0, vm))
        add_quad(v_ml, v_mr, v_tr, v_tl, (u0, vm), (u1, vm), (u1, v1), (u0, v1))

    # --- C. 14 Wildflower Stems + 3D Cupped Blossom Heads (14 * 14 = 196 tris; total ~360 tris) ---
    blossom_uvs = [
        (0.03, 0.32, 0.59, 0.97),  # White Daisy
        (0.35, 0.65, 0.59, 0.97),  # Sakura Pink
        (0.68, 0.97, 0.59, 0.97),  # Buttercup Yellow
    ]
    stem_u0, stem_u1, stem_v0, stem_v1 = 0.007, 0.013, 0.03, 0.52

    flower_specs = [
        (12,  2.0, 10.5, 32.5, 5.8, 1),   # tall sakura
        (42,  3.5, 17.5, 22.5, 5.2, 2),   # buttercup outer
        (78,  2.5, 13.5, 29.0, 6.0, 0),   # white daisy
        (110, 3.0, 18.0, 24.5, 5.4, 1),   # sakura outer
        (145, 2.0,  9.5, 34.0, 5.6, 0),   # tall white daisy
        (175, 1.5,  5.0, 28.5, 5.5, 2),   # inner buttercup
        (205, 3.2, 16.0, 26.0, 5.8, 1),   # sakura mid
        (235, 3.8, 19.5, 20.5, 5.0, 0),   # white daisy outer
        (265, 2.5, 12.5, 30.5, 5.8, 2),   # buttercup tall
        (298, 3.0, 15.0, 27.5, 5.6, 1),   # sakura mid
        (332, 3.5, 18.5, 23.0, 5.2, 0),   # white daisy outer
        (352, 1.5,  4.0, 31.0, 5.4, 1),   # center-high sakura
        (95,  1.5,  4.5, 25.5, 5.0, 2),   # center-mid buttercup
        (250, 2.0,  8.5, 23.5, 5.0, 0),   # inner-low daisy
    ]

    for ang_deg, base_r, tip_r, tip_z, head_rad, b_type in flower_specs:
        ang = math.radians(ang_deg)
        rad_dir = mathutils.Vector((math.cos(ang), math.sin(ang), 0.0))
        tan_dir = mathutils.Vector((-rad_dir.y, rad_dir.x, 0.0))

        base_pt = rad_dir * base_r + mathutils.Vector((0.0, 0.0, -2.0))
        mid_pt = rad_dir * (base_r + (tip_r - base_r) * 0.45) + mathutils.Vector((0.0, 0.0, tip_z * 0.52))
        head_pt = rad_dir * tip_r + mathutils.Vector((0.0, 0.0, tip_z))

        # Slim delicate crossed botanical stem (6 tris)
        sw = 0.40
        s0_l = bm.verts.new(base_pt - tan_dir * sw)
        s0_r = bm.verts.new(base_pt + tan_dir * sw)
        s1_l = bm.verts.new(mid_pt - tan_dir * (sw * 0.78))
        s1_r = bm.verts.new(mid_pt + tan_dir * (sw * 0.78))
        s2_l = bm.verts.new(head_pt - tan_dir * (sw * 0.55))
        s2_r = bm.verts.new(head_pt + tan_dir * (sw * 0.55))
        sv_m = 0.5 * (stem_v0 + stem_v1)
        add_quad(s0_l, s0_r, s1_r, s1_l, (stem_u0, stem_v0), (stem_u1, stem_v0), (stem_u1, sv_m), (stem_u0, sv_m))
        add_quad(s1_l, s1_r, s2_r, s2_l, (stem_u0, sv_m), (stem_u1, sv_m), (stem_u1, stem_v1), (stem_u0, stem_v1))

        f0_l = bm.verts.new(base_pt - rad_dir * (sw * 0.75))
        f0_r = bm.verts.new(base_pt + rad_dir * (sw * 0.75))
        f2_l = bm.verts.new(head_pt - rad_dir * (sw * 0.50))
        f2_r = bm.verts.new(head_pt + rad_dir * (sw * 0.50))
        add_quad(f0_l, f0_r, f2_r, f2_l, (stem_u0, stem_v0), (stem_u1, stem_v0), (stem_u1, stem_v1), (stem_u0, stem_v1))

        # 3D Blossom Cup (9 vertices -> 4 cupped quads = 8 tris + 1 angled cross-petal quad?
        # Wait: 4 cupped quads around center vertex gives awesome 3D cup depth AND preserves exact UVs!)
        # Tilt flower normal gently outward away from cluster center so blossoms face camera & sky
        up_axis = (mathutils.Vector((0.0, 0.0, 1.0)) * 0.86 + rad_dir * 0.36).normalized()
        u_axis = tan_dir.normalized()
        v_axis = up_axis.cross(u_axis).normalized()

        bu0, bu1, bv0, bv1 = blossom_uvs[b_type]
        bum = 0.5 * (bu0 + bu1)
        bvm = 0.5 * (bv0 + bv1)
        cup_depth = head_rad * 0.28  # outer rim lifted into gentle 3D cup

        # 3x3 grid mapped to blossom UV cell (4 quads = 8 tris per 3D flower cup!)
        grid_verts: list[list[bmesh.types.BMVert]] = []
        grid_uvs: list[list[tuple[float, float]]] = []
        u_vals = (bu0, bum, bu1)
        v_vals = (bv0, bvm, bv1)

        for gy, sy in enumerate((-1.0, 0.0, 1.0)):
            row_v = []
            row_uv = []
            for gx, sx in enumerate((-1.0, 0.0, 1.0)):
                dist_norm = math.sqrt(sx * sx + sy * sy) / math.sqrt(2.0)
                lift = cup_depth * (dist_norm ** 1.4)
                pos = head_pt + u_axis * (sx * head_rad) + v_axis * (sy * head_rad) + up_axis * lift
                row_v.append(bm.verts.new(pos))
                row_uv.append((u_vals[gx], v_vals[gy]))
            grid_verts.append(row_v)
            grid_uvs.append(row_uv)

        head_w = wind_weight_for_z(head_pt.z)
        for gy in range(2):
            for gx in range(2):
                add_quad(
                    grid_verts[gy][gx],
                    grid_verts[gy][gx + 1],
                    grid_verts[gy + 1][gx + 1],
                    grid_verts[gy + 1][gx],
                    grid_uvs[gy][gx],
                    grid_uvs[gy][gx + 1],
                    grid_uvs[gy + 1][gx + 1],
                    grid_uvs[gy + 1][gx],
                    w_override=head_w,
                )

    # Triangulate cleanly for deterministic LOD0 triangle count
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    tri_count = len(bm.faces)

    mesh = bpy.data.meshes.new("SM_RanFlowerCluster_A_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    # Smooth upward-biased foliage normals via custom split normals so lighting is cohesive
    loop_normals = []
    for poly in mesh.polygons:
        for li in poly.loop_indices:
            v_co = mesh.vertices[mesh.loops[li].vertex_index].co
            rad = mathutils.Vector((v_co.x, v_co.y, 0.0))
            if rad.length > 1e-4:
                rad.normalize()
            n = (mathutils.Vector((0.0, 0.0, 0.78)) + rad * 0.22).normalized()
            loop_normals.append(tuple(n))
    mesh.normals_split_custom_set(loop_normals)

    obj = bpy.data.objects.new("SM_RanFlowerCluster_A", mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = (0.0, 0.0, 0.0)
    obj.rotation_euler = (0.0, 0.0, 0.0)
    obj.scale = (1.0, 1.0, 1.0)

    # Material using generated textures
    mat = bpy.data.materials.new(name="M_RanFlowerCluster_A")
    mat.use_nodes = True
    mat.blend_method = "CLIP"
    mat.alpha_threshold = 0.35
    mat.surface_render_method = "DITHERED"

    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    tex_bc = nt.nodes.new("ShaderNodeTexImage")
    tex_bc.image = bpy.data.images.load(bc_tex_path, check_existing=True)
    tex_bc.image.colorspace_settings.name = "sRGB"
    tex_bc.location = (-450, 200)

    tex_orm = nt.nodes.new("ShaderNodeTexImage")
    tex_orm.image = bpy.data.images.load(orm_tex_path, check_existing=True)
    tex_orm.image.colorspace_settings.name = "Non-Color"
    tex_orm.location = (-450, -100)

    sep_orm = nt.nodes.new("ShaderNodeSeparateColor")
    sep_orm.location = (-200, -100)

    tex_n = nt.nodes.new("ShaderNodeTexImage")
    tex_n.image = bpy.data.images.load(n_tex_path, check_existing=True)
    tex_n.image.colorspace_settings.name = "Non-Color"
    tex_n.location = (-450, -380)

    norm_map = nt.nodes.new("ShaderNodeNormalMap")
    norm_map.location = (-200, -380)

    nt.links.new(tex_bc.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(tex_bc.outputs["Alpha"], bsdf.inputs["Alpha"])
    nt.links.new(tex_orm.outputs["Color"], sep_orm.inputs["Color"])
    nt.links.new(sep_orm.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sep_orm.outputs["Blue"], bsdf.inputs["Metallic"])
    nt.links.new(tex_n.outputs["Color"], norm_map.inputs["Color"])
    nt.links.new(norm_map.outputs["Normal"], bsdf.inputs["Normal"])
    if "Subsurface Weight" in bsdf.inputs:
        bsdf.inputs["Subsurface Weight"].default_value = 0.25

    obj.data.materials.append(mat)
    return obj, tri_count


# ---------------------------------------------------------------------------
# 4. Export & Verification Helpers
# ---------------------------------------------------------------------------

def export_foliage_mesh(obj: bpy.types.Object, out_dir: str) -> tuple[str, str]:
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)

    fbx_path = os.path.join(out_dir, "SM_RanFlowerCluster_A.fbx")
    glb_path = os.path.join(out_dir, "SM_RanFlowerCluster_A.glb")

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
        colors_type="LINEAR",
        prioritize_active_color=True,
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


# ---------------------------------------------------------------------------
# 5. Multi-Angle Blender EEVEE Preview Renders
# ---------------------------------------------------------------------------

def setup_render_studio(scene: bpy.types.Scene) -> list[bpy.types.Object]:
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 1280
    scene.render.resolution_y = 960
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"

    # Bright meadow sky world
    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.38, 0.48, 0.62, 1.0)
        bg.inputs["Strength"].default_value = 0.85

    studio_objs: list[bpy.types.Object] = []

    # Sun Key Light
    sun_data = bpy.data.lights.new("StudioKeySun", type="SUN")
    sun_data.energy = 3.2
    sun_data.color = (1.0, 0.96, 0.88)
    sun_obj = bpy.data.objects.new("StudioKeySun", sun_data)
    scene.collection.objects.link(sun_obj)
    sun_obj.rotation_euler = (math.radians(42), math.radians(-18), math.radians(38))
    studio_objs.append(sun_obj)

    # Cool Fill Light
    fill_data = bpy.data.lights.new("StudioFillArea", type="AREA")
    fill_data.energy = 1400.0
    fill_data.size = 120.0
    fill_data.color = (0.72, 0.86, 1.0)
    fill_obj = bpy.data.objects.new("StudioFillArea", fill_data)
    scene.collection.objects.link(fill_obj)
    fill_obj.location = (-75.0, 75.0, 65.0)
    studio_objs.append(fill_obj)

    # Ground disc at Z=0 (slightly translucent dark meadow soil so -2 cm root skirt vs Z=0 is clear)
    bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=55.0, depth=1.0, location=(0.0, 0.0, -0.5))
    ground = bpy.context.active_object
    ground.name = "StudioGroundPlane_Ref"
    gmat = bpy.data.materials.new("M_StudioGroundRef")
    gmat.use_nodes = True
    gbsdf = gmat.node_tree.nodes.get("Principled BSDF")
    gbsdf.inputs["Base Color"].default_value = (0.11, 0.14, 0.09, 1.0)
    gbsdf.inputs["Roughness"].default_value = 0.85
    ground.data.materials.append(gmat)
    studio_objs.append(ground)

    return studio_objs


def render_from_camera(
    scene: bpy.types.Scene,
    loc: tuple[float, float, float],
    target: tuple[float, float, float],
    lens: float,
    out_path: str,
) -> None:
    cam_data = bpy.data.cameras.new("PreviewCam")
    cam_data.lens = lens
    cam_obj = bpy.data.objects.new("PreviewCam", cam_data)
    scene.collection.objects.link(cam_obj)
    cam_obj.location = loc
    direction = mathutils.Vector(target) - mathutils.Vector(loc)
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam_obj
    scene.render.filepath = out_path
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(cam_obj, do_unlink=True)
    bpy.data.cameras.remove(cam_data, do_unlink=True)


def render_decals_contact_sheet(
    scene: bpy.types.Scene,
    decal_paths: dict[str, str],
    out_path: str,
) -> None:
    """
    Renders all 4 street decals placed over an asphalt pavement slab in Blender EEVEE
    so alpha falloff, zero-border cleanliness, and normal/color quality are verified.
    """
    bpy.ops.mesh.primitive_plane_add(size=220.0, location=(0.0, 0.0, -0.1))
    asphalt = bpy.context.active_object
    asphalt.name = "TempAsphaltPreview"
    amat = bpy.data.materials.new("M_TempAsphalt")
    amat.use_nodes = True
    absdf = amat.node_tree.nodes.get("Principled BSDF")
    absdf.inputs["Base Color"].default_value = (0.14, 0.145, 0.155, 1.0)
    absdf.inputs["Roughness"].default_value = 0.72
    asphalt.data.materials.append(amat)

    quads: list[bpy.types.Object] = [asphalt]
    placements = [
        ("cracks", (-44.0, 44.0, 0.15)),
        ("leaves", (44.0, 44.0, 0.15)),
        ("drain", (-44.0, -44.0, 0.15)),
        ("puddle", (44.0, -44.0, 0.15)),
    ]

    for key, pos in placements:
        bpy.ops.mesh.primitive_plane_add(size=76.0, location=pos)
        q = bpy.context.active_object
        q.name = f"TempDecal_{key}"
        dmat = bpy.data.materials.new(f"M_TempDecal_{key}")
        dmat.use_nodes = True
        dmat.blend_method = "BLEND"
        dmat.surface_render_method = "BLENDED"
        nt = dmat.node_tree
        bsdf = nt.nodes.get("Principled BSDF")

        bc_img = bpy.data.images.load(decal_paths[key], check_existing=True)
        tex_bc = nt.nodes.new("ShaderNodeTexImage")
        tex_bc.image = bc_img
        bc_img.colorspace_settings.name = "sRGB"
        nt.links.new(tex_bc.outputs["Color"], bsdf.inputs["Base Color"])
        nt.links.new(tex_bc.outputs["Alpha"], bsdf.inputs["Alpha"])
        if key == "puddle":
            bsdf.inputs["Roughness"].default_value = 0.04
            bsdf.inputs["Specular IOR Level"].default_value = 0.85

        n_key = f"{key}_n"
        if n_key in decal_paths:
            tex_n = nt.nodes.new("ShaderNodeTexImage")
            tex_n.image = bpy.data.images.load(decal_paths[n_key], check_existing=True)
            tex_n.image.colorspace_settings.name = "Non-Color"
            nmap = nt.nodes.new("ShaderNodeNormalMap")
            nt.links.new(tex_n.outputs["Color"], nmap.inputs["Color"])
            nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])

        orm_key = f"{key}_orm"
        if orm_key in decal_paths:
            tex_orm = nt.nodes.new("ShaderNodeTexImage")
            tex_orm.image = bpy.data.images.load(decal_paths[orm_key], check_existing=True)
            tex_orm.image.colorspace_settings.name = "Non-Color"
            sep = nt.nodes.new("ShaderNodeSeparateColor")
            nt.links.new(tex_orm.outputs["Color"], sep.inputs["Color"])
            nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
            nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])

        q.data.materials.append(dmat)
        quads.append(q)

    render_from_camera(scene, (0.0, -2.0, 260.0), (0.0, 0.0, 0.0), 42.0, out_path)

    for obj in quads:
        bpy.data.objects.remove(obj, do_unlink=True)


# ---------------------------------------------------------------------------
# Main Pipeline
# ---------------------------------------------------------------------------

def main() -> int:
    project_root = resolve_project_root()
    export_dir = os.path.join(project_root, "Saved", "BlenderExports", "M1")
    art_dir = os.path.join(project_root, "ArtSource")
    render_dir = os.path.join(art_dir, "Renders")

    for d in (export_dir, art_dir, render_dir):
        assert_outside_content(project_root, d)
        os.makedirs(d, exist_ok=True)

    scene = configure_ue5_scene()
    print(f"[M1] Blender={bpy.app.version_string} | numpy={np.__version__}")
    print(f"[M1] Scene units: {scene.unit_settings.system} scale={scene.unit_settings.scale_length} (1u=1cm)")

    # 1. Generate Foliage & Decal Textures
    flower_bc, flower_n, flower_orm = generate_flower_cluster_textures(export_dir)
    cracks_bc, cracks_n = generate_decal_cracks(export_dir)
    leaves_bc, leaves_n, leaves_orm = generate_decal_leaves(export_dir)
    drain_bc, drain_n, drain_orm = generate_decal_drain_grate(export_dir)
    puddle_bc = generate_decal_puddle(export_dir)

    # 2. Build SM_RanFlowerCluster_A mesh
    flower_obj, tri_count = build_flower_cluster_mesh(flower_bc, flower_n, flower_orm)
    zs = [v.co.z for v in flower_obj.data.vertices]
    xs = [v.co.x for v in flower_obj.data.vertices]
    ys = [v.co.y for v in flower_obj.data.vertices]
    print(
        f"[M1] SM_RanFlowerCluster_A: tris={tri_count} "
        f"bounds_cm=([{min(xs):.2f},{max(xs):.2f}], [{min(ys):.2f},{max(ys):.2f}], [{min(zs):.2f},{max(zs):.2f}])"
    )
    assert 150 <= tri_count <= 800, f"Triangle count out of LOD0 budget (150-800): {tri_count}"
    assert min(zs) <= -1.9, f"Expected root skirt at -2cm, got min_z={min(zs)}"

    # Verify vertex color wind weights
    col_attr = flower_obj.data.color_attributes.get("Col")
    assert col_attr is not None, "Missing Col vertex color attribute"
    col_r = [c.color[0] for c in col_attr.data]
    print(f"[M1] VertexColor.R wind weight range: min={min(col_r):.3f}, max={max(col_r):.3f}")
    assert min(col_r) == 0.0 and max(col_r) > 0.85

    # 3. Export FBX + GLB
    fbx_path, glb_path = export_foliage_mesh(flower_obj, export_dir)
    print(f"[M1] Exported FBX: {fbx_path} ({os.path.getsize(fbx_path)} bytes)")
    print(f"[M1] Exported GLB: {glb_path} ({os.path.getsize(glb_path)} bytes)")

    # 4. Studio setup + Multi-angle Renders
    studio_objs = setup_render_studio(scene)
    persp_png = os.path.join(render_dir, "M1_Foliage_Perspective.png")
    top_png = os.path.join(render_dir, "M1_Foliage_Top.png")
    side_png = os.path.join(render_dir, "M1_Foliage_Side.png")
    decals_png = os.path.join(render_dir, "M1_Foliage_Decals_Preview.png")

    render_from_camera(scene, (68.0, -56.0, 44.0), (0.0, 0.0, 14.0), 50.0, persp_png)
    render_from_camera(scene, (0.0, -0.1, 118.0), (0.0, 0.0, 8.0), 50.0, top_png)

    # Hide ground disc momentarily for side view so -2 cm root skirt is clearly visible
    ground_obj = bpy.data.objects.get("StudioGroundPlane_Ref")
    if ground_obj:
        ground_obj.hide_render = True
    render_from_camera(scene, (86.0, 0.0, 15.0), (0.0, 0.0, 15.0), 52.0, side_png)

    # Keep ground disc hidden while rendering the 4-panel decal preview sheet
    flower_obj.hide_render = True
    render_decals_contact_sheet(
        scene,
        {
            "cracks": cracks_bc,
            "cracks_n": cracks_n,
            "leaves": leaves_bc,
            "leaves_n": leaves_n,
            "leaves_orm": leaves_orm,
            "drain": drain_bc,
            "drain_n": drain_n,
            "drain_orm": drain_orm,
            "puddle": puddle_bc,
        },
        decals_png,
    )
    flower_obj.hide_render = False
    if ground_obj:
        ground_obj.hide_render = False

    # 5. Save ArtSource/foliage_pack.blend cleanly
    blend_path = os.path.join(art_dir, "foliage_pack.blend")
    bpy.ops.wm.save_as_mainfile(filepath=blend_path)
    print(f"[M1] Saved blend: {blend_path} ({os.path.getsize(blend_path)} bytes)")
    print("M1_BLENDER_FOLIAGE_DECALS_OK")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        import traceback
        traceback.print_exc()
        sys.exit(1)
