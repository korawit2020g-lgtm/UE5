#!/usr/bin/env python3
r"""
UEZEST Milestone 2 (Step 2A / 2B) — Blender 5.2.2 LTS Hero Weapon Remaster

Step 2A (--benchmark-only):
  Builds SM_RanWeapon_Sword_Hero (LOD0 15,000-35,000 tris + LOD1 ~45% decimate)
  calibrated to FRanCharacterAppearance::GetWeaponGripSpec(1, Male/Female):
    - UE5 Coordinates: METRIC, scale_length=0.01 (1 unit = 1 cm), +X Forward, +Z Up
    - Grip center: (3.0, 0.0, 45.5) cm, -Z blade tip (Z=-4.5), +Z pommel (Z=55.0)
    - 2048x2048 PBR maps: T_RanWeapon_Sword_Hero_{BC,N,ORM}.png (DirectX -Y normal)
  Outputs:
    - ArtSource/hero_weapons.blend
    - Saved/BlenderExports/M2/SM_RanWeapon_Sword_Hero.{fbx,glb} (+ _LOD1)
    - Saved/BlenderExports/M2/T_RanWeapon_Sword_Hero_{BC,N,ORM}.png
    - ArtSource/Renders/M2_HeroSword_Angles.png

Usage:
  "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --python Tools\Blender\remaster_hero_weapons.py -- --benchmark-only
"""

from __future__ import annotations

import argparse
import math
import os
import sys
from typing import Iterable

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


def parse_args() -> argparse.Namespace:
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []
    parser = argparse.ArgumentParser(description="Remaster UEZEST Hero Weapons in Blender 5.2.2 LTS")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--benchmark-only", action="store_true", help="Build Hero Sword benchmark only (Step 2A)")
    mode.add_argument("--all", action="store_true", help="Build all 7 weapon archetypes (Step 2B)")
    args = parser.parse_args(argv)
    if not args.benchmark_only and not args.all:
        args.benchmark_only = True
    return args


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
# Vectorized Procedural Noise & DirectX -Y Normal Utilities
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
    """
    Bottom-up UV heightfield (row 0 = v=0 bottom, row H-1 = v=1 top) -> DirectX (-Y green) normal RGBA.
    """
    hl = np.roll(height, 1, axis=1)
    hr = np.roll(height, -1, axis=1)
    hd = np.roll(height, 1, axis=0)   # v - dv
    hu = np.roll(height, -1, axis=0)  # v + dv

    dx = (hl - hr) * strength
    dy = (hu - hd) * strength  # DirectX -Y: top-bright slope gives green < 128 on top rim, > 128 on bottom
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
# 1. Bake 2048x2048 PBR Texture Atlas for Hero Sword
# ---------------------------------------------------------------------------

def generate_hero_sword_textures(out_dir: str) -> tuple[str, str, str]:
    """
    Atlas UV layout (u, v in [0, 1], bottom-up):
      - Blade Steel + Fuller + Gold Runes: u in [0.00, 0.50], v in [0.00, 1.00]
          - u=0.25 is blade centerline (fuller groove in [0.20..0.30])
          - u in [0.02..0.18] and [0.32..0.48] are beveled cutting edges
      - Guard / Pommel Gunmetal & Brushed Gold Trim: u in [0.50, 1.00], v in [0.50, 1.00]
          - v in [0.50..0.76]: Dark forged gunmetal steel with subtle hammered grain
          - v in [0.76..1.00]: Brushed antique gold trim & engraved filigree
      - Leather Grip Wrap: u in [0.50, 1.00], v in [0.16, 0.50]
          - Deep mahogany oxblood leather (Ran T_gt_sword tribute), pebbled grain + edge stitching
      - Pommel Ruby-Amber Gem: u in [0.50, 1.00], v in [0.00, 0.16]
    """
    size = 2048
    lin = (np.arange(size, dtype=np.float32) + 0.5) / size
    uu, vv = np.meshgrid(lin, lin)

    fine = fbm_2d(uu, vv, base_period=48, octaves=4, seed=201)
    mid = fbm_2d(uu, vv, base_period=12, octaves=4, seed=202)
    grain_v = fbm_2d(uu * 4.0, vv * 0.6, base_period=32, octaves=3, seed=203)  # lengthwise brushed steel

    bc = np.zeros((size, size, 4), dtype=np.float32)
    bc[..., 3] = 1.0
    height = np.full((size, size), 0.5, dtype=np.float32)
    ao = np.ones((size, size), dtype=np.float32)
    rough = np.full((size, size), 0.25, dtype=np.float32)
    metal = np.full((size, size), 0.94, dtype=np.float32)

    # --- Quadrant A: Blade Steel (u < 0.50) ---
    blade_mask = uu < 0.50
    u_rel = np.clip((uu - 0.25) / 0.25, -1.0, 1.0)  # -1..+1 across blade width
    abs_ur = np.abs(u_rel)

    # Folded Damascus pattern
    damascus_wave = np.sin(abs_ur * 38.0 + vv * 28.0 + mid * 8.0) * 0.5 + 0.5
    damascus_contrast = 0.88 + 0.12 * damascus_wave

    # Central fuller (|u_rel| < 0.22), bevel ridge around 0.22..0.34, honed edge > 0.68
    in_fuller = 1.0 - smoothstep(0.16, 0.25, abs_ur)
    edge_honed = smoothstep(0.62, 0.92, abs_ur)

    # RAN geometric runes etched along fuller centerline (v in [0.18..0.82])
    rune_zone = (abs_ur < 0.14) & (vv > 0.16) & (vv < 0.84)
    rv = np.mod(vv * 16.0, 1.0)
    ru = np.abs(u_rel) / 0.14
    rune_bar = np.exp(-(((rv - 0.5) / 0.08) ** 2)) * (1.0 - smoothstep(0.45, 0.72, ru))
    rune_diag = np.exp(-(((np.abs(rv - 0.5) - ru * 0.35) / 0.06) ** 2)) * (1.0 - smoothstep(0.55, 0.82, ru))
    rune_spine = np.exp(-((ru / 0.18) ** 2)) * smoothstep(0.12, 0.22, rv) * (1.0 - smoothstep(0.78, 0.88, rv))
    rune_glyph = np.where(rune_zone, np.clip(np.maximum(rune_spine, np.maximum(rune_bar, rune_diag)), 0.0, 1.0), 0.0)
    rune_gold = smoothstep(0.45, 0.75, rune_glyph)

    steel_r = (0.52 + 0.26 * edge_honed - 0.24 * in_fuller) * damascus_contrast * (0.92 + 0.14 * grain_v)
    steel_g = (0.55 + 0.26 * edge_honed - 0.25 * in_fuller) * damascus_contrast * (0.92 + 0.14 * grain_v)
    steel_b = (0.61 + 0.25 * edge_honed - 0.23 * in_fuller) * damascus_contrast * (0.92 + 0.14 * grain_v)

    # Gold rune inlay in fuller
    gold_r, gold_g, gold_b = 0.92, 0.70, 0.24
    br = steel_r * (1.0 - rune_gold) + gold_r * rune_gold
    bg_c = steel_g * (1.0 - rune_gold) + gold_g * rune_gold
    bb = steel_b * (1.0 - rune_gold) + gold_b * rune_gold

    blade_h = 0.55 - 0.18 * in_fuller - 0.08 * edge_honed + 0.015 * damascus_wave + 0.01 * grain_v - 0.06 * rune_gold
    blade_ao = np.clip(0.95 - 0.32 * in_fuller - 0.15 * rune_gold + 0.06 * edge_honed, 0.45, 1.0)
    blade_rough = np.clip(0.22 - 0.07 * edge_honed + 0.09 * in_fuller + 0.05 * fine - 0.04 * rune_gold, 0.14, 0.32)
    blade_metal = np.clip(0.96 - 0.06 * in_fuller + 0.02 * rune_gold, 0.88, 0.98)

    bc[..., 0] = np.where(blade_mask, br, bc[..., 0])
    bc[..., 1] = np.where(blade_mask, bg_c, bc[..., 1])
    bc[..., 2] = np.where(blade_mask, bb, bc[..., 2])
    height = np.where(blade_mask, blade_h, height)
    ao = np.where(blade_mask, blade_ao, ao)
    rough = np.where(blade_mask, blade_rough, rough)
    metal = np.where(blade_mask, blade_metal, metal)

    # --- Quadrant B1: Dark Gunmetal Guard/Pommel Steel (u >= 0.50, 0.50 <= v < 0.76) ---
    gun_mask = (uu >= 0.50) & (vv >= 0.50) & (vv < 0.76)
    hammered = fbm_2d(uu, vv, base_period=28, octaves=3, seed=210)
    edge_trim = np.exp(-(((vv - 0.63) / 0.012) ** 2))
    gr = 0.20 + 0.09 * hammered + 0.08 * edge_trim
    gg = 0.22 + 0.09 * hammered + 0.08 * edge_trim
    gb = 0.26 + 0.10 * hammered + 0.08 * edge_trim
    bc[..., 0] = np.where(gun_mask, gr, bc[..., 0])
    bc[..., 1] = np.where(gun_mask, gg, bc[..., 1])
    bc[..., 2] = np.where(gun_mask, gb, bc[..., 2])
    height = np.where(gun_mask, 0.48 + 0.06 * hammered + 0.08 * edge_trim, height)
    ao = np.where(gun_mask, 0.72 + 0.25 * hammered, ao)
    rough = np.where(gun_mask, np.clip(0.26 + 0.06 * fine, 0.18, 0.32), rough)
    metal = np.where(gun_mask, 0.90, metal)

    # --- Quadrant B2: Brushed Gold Trim & Ferrules (u >= 0.50, v >= 0.76) ---
    gold_mask = (uu >= 0.50) & (vv >= 0.76)
    filigree = np.sin((uu - 0.5) * 90.0) * np.cos((vv - 0.76) * 90.0) * 0.5 + 0.5
    filigree_groove = smoothstep(0.72, 0.90, filigree)
    fg_r = 0.86 - 0.14 * filigree_groove + 0.06 * fine
    fg_g = 0.66 - 0.14 * filigree_groove + 0.05 * fine
    fg_b = 0.22 - 0.06 * filigree_groove + 0.03 * fine
    bc[..., 0] = np.where(gold_mask, fg_r, bc[..., 0])
    bc[..., 1] = np.where(gold_mask, fg_g, bc[..., 1])
    bc[..., 2] = np.where(gold_mask, fg_b, bc[..., 2])
    height = np.where(gold_mask, 0.62 - 0.14 * filigree_groove + 0.02 * fine, height)
    ao = np.where(gold_mask, 0.92 - 0.28 * filigree_groove, ao)
    rough = np.where(gold_mask, np.clip(0.18 + 0.08 * filigree_groove + 0.04 * fine, 0.15, 0.30), rough)
    metal = np.where(gold_mask, 0.96, metal)

    # --- Quadrant C: Stitched Dark-Mahogany Leather Grip (u >= 0.50, 0.16 <= v < 0.50) ---
    leather_mask = (uu >= 0.50) & (vv >= 0.16) & (vv < 0.50)
    pebble = fbm_2d(uu, vv, base_period=64, octaves=3, seed=220)
    wrap_phase = np.mod((vv - 0.16) * 18.0, 1.0)
    crease = np.exp(-(((wrap_phase - 0.5) / 0.08) ** 2))
    stitch = np.exp(-(((wrap_phase - 0.15) / 0.04) ** 2)) * (np.sin(uu * 240.0) > 0.35).astype(np.float32)

    lr = 0.23 + 0.08 * pebble - 0.07 * crease + 0.22 * stitch
    lg = 0.075 + 0.04 * pebble - 0.03 * crease + 0.15 * stitch
    lb = 0.045 + 0.025 * pebble - 0.02 * crease + 0.08 * stitch
    bc[..., 0] = np.where(leather_mask, lr, bc[..., 0])
    bc[..., 1] = np.where(leather_mask, lg, bc[..., 1])
    bc[..., 2] = np.where(leather_mask, lb, bc[..., 2])
    height = np.where(leather_mask, 0.50 + 0.08 * pebble - 0.16 * crease + 0.08 * stitch, height)
    ao = np.where(leather_mask, np.clip(0.88 - 0.35 * crease + 0.05 * pebble, 0.45, 1.0), ao)
    rough = np.where(leather_mask, np.clip(0.43 + 0.07 * fine + 0.06 * crease, 0.38, 0.55), rough)
    metal = np.where(leather_mask, 0.0, metal)

    # --- Quadrant D: Pommel Ruby-Amber Energy Gem (u >= 0.50, v < 0.16) ---
    gem_mask = (uu >= 0.50) & (vv < 0.16)
    gu = (uu - 0.75) / 0.25
    gv = (vv - 0.08) / 0.08
    gr_dist = np.sqrt(gu * gu + gv * gv)
    facet = np.abs(np.sin(gu * 9.0) * np.cos(gv * 9.0))
    core_glow = np.exp(-((gr_dist / 0.65) ** 2))
    bc[..., 0] = np.where(gem_mask, np.clip(0.68 + 0.30 * core_glow + 0.10 * facet, 0.0, 1.0), bc[..., 0])
    bc[..., 1] = np.where(gem_mask, np.clip(0.12 + 0.38 * core_glow + 0.08 * facet, 0.0, 1.0), bc[..., 1])
    bc[..., 2] = np.where(gem_mask, np.clip(0.06 + 0.12 * core_glow, 0.0, 1.0), bc[..., 2])
    height = np.where(gem_mask, 0.55 + 0.18 * facet, height)
    ao = np.where(gem_mask, 0.90 + 0.10 * core_glow, ao)
    rough = np.where(gem_mask, 0.09 + 0.04 * facet, rough)
    metal = np.where(gem_mask, 0.05, metal)

def generate_weapon_atlas_textures(
    out_dir: str,
    tex_stem: str,
    seed_base: int = 200,
    blade_rgb: tuple[float, float, float] = (0.54, 0.57, 0.63),
    gun_rgb: tuple[float, float, float] = (0.20, 0.22, 0.26),
    trim_rgb: tuple[float, float, float] = (0.88, 0.67, 0.22),
    leather_rgb: tuple[float, float, float] = (0.23, 0.08, 0.05),
    gem_rgb: tuple[float, float, float] = (0.88, 0.22, 0.10),
    wood_primary: bool = False,
) -> tuple[str, str, str]:
    """
    Shared 2048x2048 PBR texture atlas layout (u, v in [0, 1], bottom-up):
      - Primary Steel / Wood-Carbon (u in [0.00..0.50], v in [0.00..1.00])
      - Dark Forged Gunmetal (u in [0.50..1.00], v in [0.50..0.76])
      - Brushed Gold / Bronze Trim (u in [0.50..1.00], v in [0.76..1.00])
      - Stitched Leather Grip (u in [0.50..1.00], v in [0.16..0.50])
      - Faceted Energy Gem / Plasma Core (u in [0.50..1.00], v in [0.00..0.16])
    """
    size = 2048
    lin = (np.arange(size, dtype=np.float32) + 0.5) / size
    uu, vv = np.meshgrid(lin, lin)

    fine = fbm_2d(uu, vv, base_period=48, octaves=4, seed=seed_base + 1)
    mid = fbm_2d(uu, vv, base_period=12, octaves=4, seed=seed_base + 2)
    grain_v = fbm_2d(uu * 4.0, vv * 0.6, base_period=32, octaves=3, seed=seed_base + 3)

    bc = np.zeros((size, size, 4), dtype=np.float32)
    bc[..., 3] = 1.0
    height = np.full((size, size), 0.5, dtype=np.float32)
    ao = np.ones((size, size), dtype=np.float32)
    rough = np.full((size, size), 0.25, dtype=np.float32)
    metal = np.full((size, size), 0.94, dtype=np.float32)

    # --- Quadrant A: Primary Blade Steel or Enchanted Carbon-Wood ---
    blade_mask = uu < 0.50
    u_rel = np.clip((uu - 0.25) / 0.25, -1.0, 1.0)
    abs_ur = np.abs(u_rel)

    damascus_wave = np.sin(abs_ur * 38.0 + vv * 28.0 + mid * 8.0) * 0.5 + 0.5
    damascus_contrast = 0.88 + 0.12 * damascus_wave
    in_fuller = 1.0 - smoothstep(0.16, 0.25, abs_ur)
    edge_honed = smoothstep(0.62, 0.92, abs_ur)

    rune_zone = (abs_ur < 0.14) & (vv > 0.16) & (vv < 0.84)
    rv = np.mod(vv * 16.0, 1.0)
    ru = np.abs(u_rel) / 0.14
    rune_bar = np.exp(-(((rv - 0.5) / 0.08) ** 2)) * (1.0 - smoothstep(0.45, 0.72, ru))
    rune_diag = np.exp(-(((np.abs(rv - 0.5) - ru * 0.35) / 0.06) ** 2)) * (1.0 - smoothstep(0.55, 0.82, ru))
    rune_spine = np.exp(-((ru / 0.18) ** 2)) * smoothstep(0.12, 0.22, rv) * (1.0 - smoothstep(0.78, 0.88, rv))
    rune_glyph = np.where(rune_zone, np.clip(np.maximum(rune_spine, np.maximum(rune_bar, rune_diag)), 0.0, 1.0), 0.0)
    rune_gold = smoothstep(0.45, 0.75, rune_glyph)

    if wood_primary:
        wood_grain = np.sin(u_rel * 16.0 + mid * 5.5 + grain_v * 4.0) * 0.5 + 0.5
        steel_r = blade_rgb[0] * (0.75 + 0.45 * wood_grain)
        steel_g = blade_rgb[1] * (0.75 + 0.45 * wood_grain)
        steel_b = blade_rgb[2] * (0.75 + 0.45 * wood_grain)
        blade_h = 0.52 + 0.05 * wood_grain - 0.06 * rune_gold
        blade_ao = np.clip(0.92 - 0.18 * (1.0 - wood_grain) - 0.15 * rune_gold, 0.50, 1.0)
        blade_rough = np.clip(0.34 + 0.08 * fine - 0.12 * rune_gold, 0.18, 0.48)
        blade_metal = np.where(rune_gold > 0.35, 0.94, 0.06)
    else:
        br_base, bg_base, bb_base = blade_rgb
        steel_r = np.clip((br_base + 0.25 * edge_honed - 0.22 * in_fuller) * damascus_contrast * (0.92 + 0.14 * grain_v), 0.02, 0.96)
        steel_g = np.clip((bg_base + 0.25 * edge_honed - 0.22 * in_fuller) * damascus_contrast * (0.92 + 0.14 * grain_v), 0.02, 0.96)
        steel_b = np.clip((bb_base + 0.24 * edge_honed - 0.20 * in_fuller) * damascus_contrast * (0.92 + 0.14 * grain_v), 0.02, 0.98)
        blade_h = 0.55 - 0.18 * in_fuller - 0.08 * edge_honed + 0.015 * damascus_wave + 0.01 * grain_v - 0.06 * rune_gold
        blade_ao = np.clip(0.95 - 0.32 * in_fuller - 0.15 * rune_gold + 0.06 * edge_honed, 0.45, 1.0)
        blade_rough = np.clip(0.22 - 0.07 * edge_honed + 0.09 * in_fuller + 0.05 * fine - 0.04 * rune_gold, 0.14, 0.32)
        blade_metal = np.clip(0.96 - 0.06 * in_fuller + 0.02 * rune_gold, 0.88, 0.98)

    tr_r, tr_g, tr_b = trim_rgb
    bc[..., 0] = np.where(blade_mask, steel_r * (1.0 - rune_gold) + tr_r * rune_gold, bc[..., 0])
    bc[..., 1] = np.where(blade_mask, steel_g * (1.0 - rune_gold) + tr_g * rune_gold, bc[..., 1])
    bc[..., 2] = np.where(blade_mask, steel_b * (1.0 - rune_gold) + tr_b * rune_gold, bc[..., 2])
    height = np.where(blade_mask, blade_h, height)
    ao = np.where(blade_mask, blade_ao, ao)
    rough = np.where(blade_mask, blade_rough, rough)
    metal = np.where(blade_mask, blade_metal, metal)

    # --- Quadrant B1: Dark Gunmetal Guard / Chassis Steel ---
    gun_mask = (uu >= 0.50) & (vv >= 0.50) & (vv < 0.76)
    hammered = fbm_2d(uu, vv, base_period=28, octaves=3, seed=seed_base + 10)
    edge_trim = np.exp(-(((vv - 0.63) / 0.012) ** 2))
    gr = gun_rgb[0] + 0.09 * hammered + 0.08 * edge_trim
    gg = gun_rgb[1] + 0.09 * hammered + 0.08 * edge_trim
    gb = gun_rgb[2] + 0.10 * hammered + 0.08 * edge_trim
    bc[..., 0] = np.where(gun_mask, gr, bc[..., 0])
    bc[..., 1] = np.where(gun_mask, gg, bc[..., 1])
    bc[..., 2] = np.where(gun_mask, gb, bc[..., 2])
    height = np.where(gun_mask, 0.48 + 0.06 * hammered + 0.08 * edge_trim, height)
    ao = np.where(gun_mask, 0.72 + 0.25 * hammered, ao)
    rough = np.where(gun_mask, np.clip(0.25 + 0.06 * fine, 0.18, 0.32), rough)
    metal = np.where(gun_mask, 0.90, metal)

    # --- Quadrant B2: Brushed Gold / Bronze Trim & Ferrules ---
    gold_mask = (uu >= 0.50) & (vv >= 0.76)
    filigree = np.sin((uu - 0.5) * 90.0) * np.cos((vv - 0.76) * 90.0) * 0.5 + 0.5
    filigree_groove = smoothstep(0.72, 0.90, filigree)
    bc[..., 0] = np.where(gold_mask, tr_r - 0.14 * filigree_groove + 0.05 * fine, bc[..., 0])
    bc[..., 1] = np.where(gold_mask, tr_g - 0.14 * filigree_groove + 0.04 * fine, bc[..., 1])
    bc[..., 2] = np.where(gold_mask, tr_b - 0.06 * filigree_groove + 0.03 * fine, bc[..., 2])
    height = np.where(gold_mask, 0.62 - 0.14 * filigree_groove + 0.02 * fine, height)
    ao = np.where(gold_mask, 0.92 - 0.28 * filigree_groove, ao)
    rough = np.where(gold_mask, np.clip(0.18 + 0.08 * filigree_groove + 0.04 * fine, 0.15, 0.30), rough)
    metal = np.where(gold_mask, 0.96, metal)

    # --- Quadrant C: Stitched Leather Grip ---
    leather_mask = (uu >= 0.50) & (vv >= 0.16) & (vv < 0.50)
    pebble = fbm_2d(uu, vv, base_period=64, octaves=3, seed=seed_base + 20)
    wrap_phase = np.mod((vv - 0.16) * 18.0, 1.0)
    crease = np.exp(-(((wrap_phase - 0.5) / 0.08) ** 2))
    stitch = np.exp(-(((wrap_phase - 0.15) / 0.04) ** 2)) * (np.sin(uu * 240.0) > 0.35).astype(np.float32)

    bc[..., 0] = np.where(leather_mask, leather_rgb[0] + 0.08 * pebble - 0.06 * crease + 0.20 * stitch, bc[..., 0])
    bc[..., 1] = np.where(leather_mask, leather_rgb[1] + 0.04 * pebble - 0.03 * crease + 0.14 * stitch, bc[..., 1])
    bc[..., 2] = np.where(leather_mask, leather_rgb[2] + 0.03 * pebble - 0.02 * crease + 0.08 * stitch, bc[..., 2])
    height = np.where(leather_mask, 0.50 + 0.08 * pebble - 0.16 * crease + 0.08 * stitch, height)
    ao = np.where(leather_mask, np.clip(0.88 - 0.35 * crease + 0.05 * pebble, 0.45, 1.0), ao)
    rough = np.where(leather_mask, np.clip(0.43 + 0.07 * fine + 0.06 * crease, 0.38, 0.55), rough)
    metal = np.where(leather_mask, 0.0, metal)

    # --- Quadrant D: Faceted Energy Gem / Plasma Core ---
    gem_mask = (uu >= 0.50) & (vv < 0.16)
    gu = (uu - 0.75) / 0.25
    gv = (vv - 0.08) / 0.08
    gr_dist = np.sqrt(gu * gu + gv * gv)
    facet = np.abs(np.sin(gu * 9.0) * np.cos(gv * 9.0))
    core_glow = np.exp(-((gr_dist / 0.65) ** 2))
    bc[..., 0] = np.where(gem_mask, np.clip(gem_rgb[0] * 0.78 + 0.32 * core_glow + 0.10 * facet, 0.0, 1.0), bc[..., 0])
    bc[..., 1] = np.where(gem_mask, np.clip(gem_rgb[1] * 0.78 + 0.32 * core_glow + 0.08 * facet, 0.0, 1.0), bc[..., 1])
    bc[..., 2] = np.where(gem_mask, np.clip(gem_rgb[2] * 0.78 + 0.32 * core_glow + 0.08 * facet, 0.0, 1.0), bc[..., 2])
    height = np.where(gem_mask, 0.55 + 0.18 * facet, height)
    ao = np.where(gem_mask, 0.90 + 0.10 * core_glow, ao)
    rough = np.where(gem_mask, 0.09 + 0.04 * facet, rough)
    metal = np.where(gem_mask, 0.05, metal)

    bc_path = os.path.join(out_dir, f"{tex_stem}_BC.png")
    n_path = os.path.join(out_dir, f"{tex_stem}_N.png")
    orm_path = os.path.join(out_dir, f"{tex_stem}_ORM.png")

    save_rgba_png(f"{tex_stem}_BC", bc, bc_path, colorspace="sRGB", has_alpha=False)
    save_rgba_png(f"{tex_stem}_N", height_to_directx_normal(height, strength=4.2), n_path, colorspace="Non-Color", has_alpha=False)

    orm = np.empty((size, size, 4), dtype=np.float32)
    orm[..., 0] = np.clip(ao, 0.0, 1.0)
    orm[..., 1] = np.clip(rough, 0.0, 1.0)
    orm[..., 2] = np.clip(metal, 0.0, 1.0)
    orm[..., 3] = 1.0
    save_rgba_png(f"{tex_stem}_ORM", orm, orm_path, colorspace="Non-Color", has_alpha=False)
    return bc_path, n_path, orm_path


def generate_hero_sword_textures(out_dir: str) -> tuple[str, str, str]:
    return generate_weapon_atlas_textures(
        out_dir=out_dir,
        tex_stem="T_RanWeapon_Sword_Hero",
        seed_base=200,
        blade_rgb=(0.54, 0.57, 0.62),
        gun_rgb=(0.20, 0.22, 0.26),
        trim_rgb=(0.88, 0.67, 0.22),
        leather_rgb=(0.23, 0.075, 0.045),
        gem_rgb=(0.88, 0.20, 0.08),
        wood_primary=False,
    )


# ---------------------------------------------------------------------------
# 2. Hero Weapon Geometry Builders (Exact GetWeaponGripSpec Alignment)
# ---------------------------------------------------------------------------

def create_weapon_material(mat_name: str, bc_path: str, n_path: str, orm_path: str) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=mat_name)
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


def _assign_uv_quad(
    bm: bmesh.types.BMesh,
    uv_layer: bmesh.types.BMLayerItem,
    verts: tuple[bmesh.types.BMVert, bmesh.types.BMVert, bmesh.types.BMVert, bmesh.types.BMVert],
    uvs: tuple[tuple[float, float], tuple[float, float], tuple[float, float], tuple[float, float]],
) -> bmesh.types.BMFace | None:
    try:
        face = bm.faces.new(verts)
    except ValueError:
        return None
    face.smooth = True
    for loop, uv in zip(face.loops, uvs):
        loop[uv_layer].uv = uv
    return face


def _assign_uv_tri(
    bm: bmesh.types.BMesh,
    uv_layer: bmesh.types.BMLayerItem,
    verts: tuple[bmesh.types.BMVert, bmesh.types.BMVert, bmesh.types.BMVert],
    uvs: tuple[tuple[float, float], tuple[float, float], tuple[float, float]],
) -> bmesh.types.BMFace | None:
    try:
        face = bm.faces.new(verts)
    except ValueError:
        return None
    face.smooth = True
    for loop, uv in zip(face.loops, uvs):
        loop[uv_layer].uv = uv
    return face


def _add_lofted_ring_tube(
    bm: bmesh.types.BMesh,
    uv_layer: bmesh.types.BMLayerItem,
    rings: list[list[mathutils.Vector]],
    u_range: tuple[float, float],
    v_range: tuple[float, float],
    cap_start: bool = True,
    cap_end: bool = True,
) -> None:
    """Lofts closed rings of equal length with crisp UVs and optional end caps."""
    n_rings = len(rings)
    n_pts = len(rings[0])
    vert_rings: list[list[bmesh.types.BMVert]] = []
    for r in rings:
        vert_rings.append([bm.verts.new(p) for p in r])

    u0, u1 = u_range
    v0, v1 = v_range
    for i in range(n_rings - 1):
        va = v0 + (v1 - v0) * (i / max(n_rings - 1, 1))
        vb = v0 + (v1 - v0) * ((i + 1) / max(n_rings - 1, 1))
        for j in range(n_pts):
            jn = (j + 1) % n_pts
            ua = u0 + (u1 - u0) * (j / n_pts)
            ub = u0 + (u1 - u0) * ((j + 1) / n_pts)
            _assign_uv_quad(
                bm,
                uv_layer,
                (vert_rings[i][j], vert_rings[i][jn], vert_rings[i + 1][jn], vert_rings[i + 1][j]),
                ((ua, va), (ub, va), (ub, vb), (ua, vb)),
            )

    if cap_start:
        c_pos = sum(rings[0], mathutils.Vector((0.0, 0.0, 0.0))) / n_pts
        cv = bm.verts.new(c_pos)
        um = 0.5 * (u0 + u1)
        for j in range(n_pts):
            jn = (j + 1) % n_pts
            _assign_uv_tri(
                bm,
                uv_layer,
                (cv, vert_rings[0][jn], vert_rings[0][j]),
                ((um, v0), (u1, v0), (u0, v0)),
            )

    if cap_end:
        c_pos = sum(rings[-1], mathutils.Vector((0.0, 0.0, 0.0))) / n_pts
        cv = bm.verts.new(c_pos)
        um = 0.5 * (u0 + u1)
        for j in range(n_pts):
            jn = (j + 1) % n_pts
            _assign_uv_tri(
                bm,
                uv_layer,
                (cv, vert_rings[-1][j], vert_rings[-1][jn]),
                ((um, v1), (u0, v1), (u1, v1)),
            )


def _finalize_weapon_object(
    bm: bmesh.types.BMesh,
    stem: str,
    mat_name: str,
    bc_path: str,
    n_path: str,
    orm_path: str,
) -> tuple[bpy.types.Object, bpy.types.Object, int, int]:
    """Finalizes mesh, enforces 15,000-35,000 LOD0 tri budget, and builds ~45% LOD1."""
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bmesh.ops.triangulate(bm, faces=bm.faces[:])

    mesh = bpy.data.meshes.new(f"{stem}_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(stem, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = (0.0, 0.0, 0.0)
    obj.rotation_euler = (0.0, 0.0, 0.0)
    obj.scale = (1.0, 1.0, 1.0)
    obj.data.materials.append(create_weapon_material(mat_name, bc_path, n_path, orm_path))

    lod0_tris = len(obj.data.polygons)
    if lod0_tris < 15000:
        sub = obj.modifiers.new("LOD0DetailSubsurf", type="SUBSURF")
        sub.levels = 1
        sub.render_levels = 1
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.modifier_apply(modifier=sub.name)
        bm2 = bmesh.new()
        bm2.from_mesh(obj.data)
        bmesh.ops.triangulate(bm2, faces=bm2.faces[:])
        bm2.to_mesh(obj.data)
        bm2.free()
        lod0_tris = len(obj.data.polygons)

    if lod0_tris > 35000:
        dec0 = obj.modifiers.new("LOD0CapDecimate", type="DECIMATE")
        dec0.ratio = 28000.0 / float(lod0_tris)
        dec0.use_collapse_triangulate = True
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.modifier_apply(modifier=dec0.name)
        lod0_tris = len(obj.data.polygons)

    lod1_mesh = obj.data.copy()
    lod1_mesh.name = f"{stem}_LOD1_Mesh"
    lod1_obj = bpy.data.objects.new(f"{stem}_LOD1", lod1_mesh)
    bpy.context.scene.collection.objects.link(lod1_obj)
    lod1_obj.location = (0.0, 0.0, 0.0)
    dec = lod1_obj.modifiers.new("LOD1Decimate", type="DECIMATE")
    dec.ratio = 0.45
    dec.use_collapse_triangulate = True
    bpy.context.view_layer.objects.active = lod1_obj
    bpy.ops.object.modifier_apply(modifier=dec.name)
    lod1_tris = len(lod1_obj.data.polygons)
    return obj, lod1_obj, lod0_tris, lod1_tris


def _add_uv_sphere(
    bm: bmesh.types.BMesh,
    uv_layer: bmesh.types.BMLayerItem,
    center: tuple[float, float, float],
    radii: tuple[float, float, float],
    n_u: int,
    n_v: int,
    u_range: tuple[float, float],
    v_range: tuple[float, float],
) -> None:
    cx, cy, cz = center
    rx, ry, rz = radii
    rings: list[list[mathutils.Vector]] = []
    for iv in range(1, n_v):
        phi = (iv / n_v) * math.pi
        sp, cp = math.sin(phi), math.cos(phi)
        ring = []
        for iu in range(n_u):
            th = (iu / n_u) * 2.0 * math.pi
            ring.append(mathutils.Vector((cx + math.cos(th) * sp * rx, cy + math.sin(th) * sp * ry, cz + cp * rz)))
        rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, rings, u_range, v_range, cap_start=True, cap_end=True)


def build_hero_glove_mesh(bc_path: str, n_path: str, orm_path: str) -> tuple[bpy.types.Object, bpy.types.Object, int, int]:
    """
    Archetype 0: Brawler / Glove (WorldScale=0.42, Grip=(0,0,0), +X oriented).
    Forearm bracer (-X), knuckle fist cage centered at (0,0,0), 3 curved Damascus claw blades (+X).
    """
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # 1) Forearm bracer cuff (X in [-30 .. -4]) + leather wrist strap
    cuff_rings = []
    for ix in range(34):
        t = ix / 33.0
        xp = -30.0 + 26.0 * t
        flare = 1.0 + 0.18 * ((1.0 - t) ** 1.5) + 0.08 * math.sin(t * math.pi * 3.0)
        ry = 11.4 * flare
        rz = 10.6 * flare
        ring = []
        for ip in range(36):
            ang = (ip / 36.0) * 2.0 * math.pi
            cham = 0.90 + 0.10 * math.cos(6.0 * ang)
            # Dorsal armor ridge at +Z
            ridge = 1.8 * max(0.0, math.sin(ang)) ** 3
            ring.append(mathutils.Vector((xp, math.cos(ang) * ry * cham, math.sin(ang) * rz * cham + ridge)))
        cuff_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, cuff_rings, (0.52, 0.96), (0.52, 0.74), cap_start=True, cap_end=True)

    # Gold trim ribs along forearm cuff
    for rx in (-28.5, -18.0, -6.5):
        rib_rings = []
        for ir in range(6):
            rt = ir / 5.0
            xp = rx + (rt - 0.5) * 2.4
            bump = 1.0 + 0.08 * math.sin(rt * math.pi)
            ring = []
            for ip in range(36):
                ang = (ip / 36.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((xp, math.cos(ang) * 12.6 * bump, math.sin(ang) * 11.8 * bump + 1.5 * max(0.0, math.sin(ang)) ** 3)))
            rib_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, rib_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    # 2) Knuckle fist armor shell & leather inner wrap centered at (0, 0, 0)
    fist_rings = []
    for ix in range(28):
        t = ix / 27.0
        xp = -6.0 + 21.0 * t
        env = math.sin(t * math.pi) ** 0.45
        ry = 11.5 * (0.78 + 0.25 * env)
        rz = 10.0 * (0.76 + 0.26 * env)
        ring = []
        for ip in range(36):
            ang = (ip / 36.0) * 2.0 * math.pi
            sa = math.sin(ang)
            ca = math.cos(ang)
            # Flattened bottom palm clearance, armored top knuckle plate
            z_off = (sa * rz * (1.15 if sa > 0 else 0.75)) + 1.6 * max(0.0, sa) ** 2
            ring.append(mathutils.Vector((xp, ca * ry, z_off)))
        fist_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, fist_rings, (0.52, 0.96), (0.18, 0.48), cap_start=True, cap_end=True)

    # Dorsal knuckle guard armor plate + 4 spiked knuckle studs + crimson wrist core gem
    plate_rings = []
    for ix in range(20):
        t = ix / 19.0
        xp = -5.0 + 20.0 * t
        w = 11.8 * (0.92 + 0.12 * math.sin(t * math.pi))
        zc = 8.4 + 2.2 * math.sin(t * math.pi)
        ring = []
        for ip in range(24):
            ang = (ip / 24.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((xp, math.cos(ang) * w, zc + math.sin(ang) * 2.4)))
        plate_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, plate_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    for ky in (-7.8, -2.6, 2.6, 7.8):
        stud_rings = []
        for ik in range(10):
            kt = ik / 9.0
            r = 2.0 * (1.0 - 0.85 * kt)
            ring = []
            for ip in range(14):
                ang = (ip / 14.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((12.5 + kt * 5.2, ky + math.cos(ang) * r, 8.8 + kt * 3.0 + math.sin(ang) * r)))
            stud_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, stud_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    _add_uv_sphere(bm, uv_layer, (-15.0, 0.0, 12.2), (4.6, 3.6, 2.2), 24, 14, (0.54, 0.96), (0.02, 0.14))

    # 3) Three Swept Damascus Talon Blades extending toward +X (X in [11 .. 54])
    for cy, blen, z_arc in ((-7.2, 40.0, 0.90), (0.0, 44.0, 1.0), (7.2, 40.0, 0.90)):
        claw_rings = []
        n_cl = 44
        for ic in range(n_cl + 1):
            ct = ic / n_cl
            xp = 11.0 + blen * ct
            # Wicked downward hook curve toward claw tip
            zc = 6.2 - 8.5 * (ct ** 1.75) * z_arc + 1.8 * math.sin(ct * math.pi)
            h_blade = (3.4 * (1.0 - 0.88 * (ct ** 1.25))) if ct > 0.08 else 3.4 * (0.7 + 0.3 * ct / 0.08)
            w_blade = 1.05 * (1.0 - 0.82 * ct)
            ring = [
                mathutils.Vector((xp, cy, zc + h_blade)),
                mathutils.Vector((xp, cy + w_blade * 0.55, zc + h_blade * 0.45)),
                mathutils.Vector((xp, cy + w_blade, zc)),
                mathutils.Vector((xp, cy + w_blade * 0.45, zc - h_blade * 0.55)),
                mathutils.Vector((xp, cy, zc - h_blade * 1.15)),
                mathutils.Vector((xp, cy - w_blade * 0.45, zc - h_blade * 0.55)),
                mathutils.Vector((xp, cy - w_blade, zc)),
                mathutils.Vector((xp, cy - w_blade * 0.55, zc + h_blade * 0.45)),
            ]
            claw_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, claw_rings, (0.04, 0.46), (0.04, 0.96), cap_start=True, cap_end=True)

    return _finalize_weapon_object(bm, "SM_RanWeapon_Glove_Hero", "MI_RanWeapon_Glove_Hero", bc_path, n_path, orm_path)


def build_hero_bow_mesh(bc_path: str, n_path: str, orm_path: str) -> tuple[bpy.types.Object, bpy.types.Object, int, int]:
    """
    Archetype 2: Archer / Bow (WorldScale=0.46, Grip=(0,0,0), +Y oriented).
    Riser grip centered at (0,0,0), upper/lower recurve limbs along +-Y, gold fins, bowstring.
    """
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # 1) Leather riser grip (Y in [-16 .. +16]) + sight window bridge (+X)
    grip_rings = []
    for iy in range(28):
        t = iy / 27.0
        yp = -16.0 + 32.0 * t
        env = 1.0 + 0.14 * math.cos((t - 0.5) * math.pi * 2.0)
        ring = []
        for ip in range(28):
            ang = (ip / 28.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((math.cos(ang) * 3.6 * env, yp, math.sin(ang) * 3.0 * env)))
        grip_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, grip_rings, (0.52, 0.96), (0.18, 0.48), cap_start=True, cap_end=True)

    # Sight arch + gold arrow rest frame (+X side of riser)
    arch_rings = []
    for ia in range(26):
        t = ia / 25.0
        yp = -22.0 + 44.0 * t
        xp = 2.0 + 8.5 * math.sin(t * math.pi)
        ring = []
        for ip in range(18):
            ang = (ip / 18.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((xp + math.cos(ang) * 1.45, yp, math.sin(ang) * 1.85)))
        arch_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, arch_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)
    _add_uv_sphere(bm, uv_layer, (10.5, 0.0, 0.0), (2.2, 3.0, 2.2), 18, 12, (0.54, 0.96), (0.02, 0.14))

    # 2) Upper & Lower Recurve Limbs (Y in [+-15 .. +-135])
    for sy in (-1.0, 1.0):
        limb_rings = []
        n_l = 72
        for il in range(n_l + 1):
            t = il / n_l
            yp = sy * (15.0 + 119.0 * t)
            # Graceful S-recurve sweep back (-X) then forward (+X) at nock tip
            xp = -33.0 * math.sin(t * math.pi * 0.72) + 14.0 * max(0.0, t - 0.65) ** 1.4 * 5.0 - 2.0
            w_z = 5.4 * (1.0 - 0.62 * (t ** 0.85)) + 1.4 * math.exp(-(((t - 0.45) / 0.12) ** 2))
            t_x = 2.5 * (1.0 - 0.58 * t)
            ring = []
            for ip in range(24):
                ang = (ip / 24.0) * 2.0 * math.pi
                cham = 0.88 + 0.12 * math.cos(4.0 * ang)
                ring.append(mathutils.Vector((xp + math.cos(ang) * t_x * cham, yp, math.sin(ang) * w_z * cham)))
            limb_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, limb_rings, (0.04, 0.46), (0.04, 0.96), cap_start=True, cap_end=True)

        # Brushed-gold limb armor guards & wing tips
        for t0, t1, flare_x in ((0.02, 0.22, 2.2), (0.76, 0.98, 4.5)):
            fin_rings = []
            for jf in range(18):
                ft = jf / 17.0
                t = t0 + (t1 - t0) * ft
                yp = sy * (15.0 + 119.0 * t)
                xp = -33.0 * math.sin(t * math.pi * 0.72) + 14.0 * max(0.0, t - 0.65) ** 1.4 * 5.0 - 2.0 + flare_x * math.sin(ft * math.pi)
                w_z = 6.0 * (1.0 - 0.55 * t)
                ring = []
                for ip in range(18):
                    ang = (ip / 18.0) * 2.0 * math.pi
                    ring.append(mathutils.Vector((xp + math.cos(ang) * 2.6, yp, math.sin(ang) * w_z)))
                fin_rings.append(ring)
            _add_lofted_ring_tube(bm, uv_layer, fin_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    # 3) Taut Luminous Bowstring connecting upper & lower recurve nocks
    nock_x = -14.2
    str_rings = []
    for iseg in range(36):
        t = iseg / 35.0
        yp = -132.5 + 265.0 * t
        ring = []
        for ip in range(12):
            ang = (ip / 12.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((nock_x + math.cos(ang) * 0.62, yp, math.sin(ang) * 0.62)))
        str_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, str_rings, (0.54, 0.96), (0.02, 0.14), cap_start=True, cap_end=True)

    return _finalize_weapon_object(bm, "SM_RanWeapon_Bow_Hero", "MI_RanWeapon_Bow_Hero", bc_path, n_path, orm_path)


def build_hero_staff_mesh(bc_path: str, n_path: str, orm_path: str) -> tuple[bpy.types.Object, bpy.types.Object, int, int]:
    """
    Archetype 3: Shaman / Staff (WorldScale=0.48, Grip=(0,0,0), +Y oriented).
    Fluted arcane shaft along Y, grip at (0,0,0), twin-horn gold finial + floating orb at +Y.
    """
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # 1) Main shaft (Y in [-125 .. +134])
    shaft_rings = []
    for iy in range(64):
        t = iy / 63.0
        yp = -125.0 + 259.0 * t
        r_base = 2.85 + 0.55 * (t ** 1.3)
        ring = []
        for ip in range(28):
            ang = (ip / 28.0) * 2.0 * math.pi
            flute = 1.0 + 0.06 * math.cos(8.0 * ang)
            ring.append(mathutils.Vector((math.cos(ang) * r_base * flute, yp, math.sin(ang) * r_base * flute)))
        shaft_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, shaft_rings, (0.04, 0.46), (0.04, 0.96), cap_start=True, cap_end=True)

    # 2) Stitched leather grip centered at (0, 0, 0) (Y in [-20 .. +20]) + gold grip collars
    grip_rings = []
    for iy in range(24):
        t = iy / 23.0
        yp = -20.0 + 40.0 * t
        ring = []
        for ip in range(24):
            ang = (ip / 24.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((math.cos(ang) * 3.25, yp, math.sin(ang) * 3.25)))
        grip_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, grip_rings, (0.52, 0.96), (0.18, 0.48), cap_start=True, cap_end=True)

    for cy, r_col in ((-126.0, 4.4), (-21.0, 4.0), (21.0, 4.0), (134.0, 6.2)):
        col_rings = []
        for ic in range(10):
            ct = ic / 9.0
            yp = cy + (ct - 0.5) * 6.0
            rad = r_col * (0.90 + 0.22 * math.sin(ct * math.pi))
            ring = []
            for ip in range(24):
                ang = (ip / 24.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((math.cos(ang) * rad, yp, math.sin(ang) * rad)))
            col_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, col_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    # Butt spike finial (Y in [-146 .. -126])
    butt_rings = []
    for ib in range(16):
        bt = ib / 15.0
        yp = -126.0 - 20.0 * bt
        rad = 4.2 * (1.0 - 0.92 * (bt ** 1.1))
        ring = []
        for ip in range(20):
            ang = (ip / 20.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((math.cos(ang) * rad, yp, math.sin(ang) * rad)))
        butt_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, butt_rings, (0.52, 0.96), (0.52, 0.74), cap_start=True, cap_end=True)

    # 3) Twin Sweeping Crescent Gold Horns framing the Arcane Orb (Y in [+134 .. +196])
    for sx in (-1.0, 1.0):
        horn_rings = []
        for ih in range(34):
            ht = ih / 33.0
            yp = 134.0 + 58.0 * ht
            xp = sx * (5.0 + 18.0 * math.sin(ht * math.pi * 0.85))
            rad = 4.2 * (1.0 - 0.78 * (ht ** 1.15))
            ring = []
            for ip in range(20):
                ang = (ip / 20.0) * 2.0 * math.pi
                cham = 0.86 + 0.14 * math.cos(4.0 * ang)
                ring.append(mathutils.Vector((xp + math.cos(ang) * rad * cham, yp, math.sin(ang) * rad * cham)))
            horn_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, horn_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    # Floating faceted sapphire-violet arcane orb (Y = +166) + orbiting rune halo ring
    _add_uv_sphere(bm, uv_layer, (0.0, 166.0, 0.0), (10.5, 11.2, 10.5), 32, 18, (0.54, 0.96), (0.02, 0.14))
    halo_rings = []
    for ih in range(41):
        ang_h = (ih / 40.0) * 2.0 * math.pi
        cx_h = math.cos(ang_h) * 14.2
        cy_h = 166.0 + math.sin(ang_h) * 14.2
        cz_h = math.sin(ang_h) * 4.5
        n_rad = mathutils.Vector((math.cos(ang_h), math.sin(ang_h), 0.3)).normalized()
        up = mathutils.Vector((0.0, 0.0, 1.0))
        binorm = n_rad.cross(up).normalized()
        u_ax = binorm.cross(n_rad).normalized()
        ring = []
        for ip in range(12):
            ap = (ip / 12.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((cx_h, cy_h, cz_h)) + n_rad * (math.cos(ap) * 1.45) + u_ax * (math.sin(ap) * 1.45))
        halo_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, halo_rings, (0.52, 0.96), (0.78, 0.96), cap_start=False, cap_end=False)

    return _finalize_weapon_object(bm, "SM_RanWeapon_Staff_Hero", "MI_RanWeapon_Staff_Hero", bc_path, n_path, orm_path)


def build_hero_gun_mesh(bc_path: str, n_path: str, orm_path: str) -> tuple[bpy.types.Object, bpy.types.Object, int, int]:
    """
    Archetype 4: Gunner / Gun (WorldScale=0.46, Grip=(0,0,0), +Y oriented).
    Pistol grip centered at (0,0,0) down toward -Z, heavy rotary receiver & twin-rail barrel along +Y.
    """
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # 1) Ergonomic Pistol Grip centered at (0, 0, 0) (Z in [-18 .. +4])
    grip_rings = []
    for iz in range(22):
        t = iz / 21.0
        zp = -18.0 + 22.0 * t
        yp = -5.5 * (1.0 - t)
        rx = 3.8 * (1.05 - 0.12 * t)
        ry = 6.2 * (1.10 - 0.14 * t)
        ring = []
        for ip in range(24):
            ang = (ip / 24.0) * 2.0 * math.pi
            cham = 0.88 + 0.12 * math.cos(4.0 * ang)
            ring.append(mathutils.Vector((math.cos(ang) * rx * cham, yp + math.sin(ang) * ry * cham, zp)))
        grip_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, grip_rings, (0.52, 0.96), (0.18, 0.48), cap_start=True, cap_end=True)

    # Trigger guard + trigger blade
    tg_rings = []
    for it in range(18):
        ang_t = math.pi * 0.25 + (it / 17.0) * math.pi * 1.15
        yp = 7.5 + math.sin(ang_t) * 7.5
        zp = 1.5 - math.cos(ang_t) * 6.5
        ring = []
        for ip in range(12):
            ap = (ip / 12.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((math.cos(ap) * 1.3, yp + math.sin(ap) * 1.2, zp)))
        tg_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, tg_rings, (0.52, 0.96), (0.52, 0.74), cap_start=True, cap_end=True)

    # 2) Heavy Receiver Chassis (Y in [-18 .. +32], Z in [+3 .. +19])
    rec_rings = []
    for iy in range(36):
        t = iy / 35.0
        yp = -18.0 + 50.0 * t
        hx = 5.4 + 0.8 * math.sin(t * math.pi)
        hz = 7.5 + 1.2 * math.sin(t * math.pi * 0.7)
        zc = 11.2
        ring = []
        for ip in range(28):
            ang = (ip / 28.0) * 2.0 * math.pi
            cham = 0.85 + 0.15 * math.cos(4.0 * ang)
            ring.append(mathutils.Vector((math.cos(ang) * hx * cham, yp, zc + math.sin(ang) * hz * cham)))
        rec_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, rec_rings, (0.52, 0.96), (0.52, 0.74), cap_start=True, cap_end=True)

    # Gold fluted rotary plasma cylinder + glowing side plasma coils
    cyl_rings = []
    for iy in range(18):
        t = iy / 17.0
        yp = 2.0 + 18.0 * t
        ring = []
        for ip in range(36):
            ang = (ip / 36.0) * 2.0 * math.pi
            flute = 1.0 + 0.10 * math.cos(6.0 * ang)
            ring.append(mathutils.Vector((math.cos(ang) * 6.5 * flute, yp, 12.0 + math.sin(ang) * 6.5 * flute)))
        cyl_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, cyl_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    for sx in (-6.2, 6.2):
        _add_uv_sphere(bm, uv_layer, (sx, 11.0, 12.0), (1.4, 7.5, 2.2), 20, 12, (0.54, 0.96), (0.02, 0.14))

    # 3) Long Twin-Rail Barrel Shroud & Hex Barrel along +Y (Y in [+30 .. +84])
    brl_rings = []
    for iy in range(40):
        t = iy / 39.0
        yp = 30.0 + 54.0 * t
        hx = 3.8 * (1.0 - 0.12 * t)
        hz = 4.6 * (1.0 - 0.15 * t)
        ring = []
        for ip in range(28):
            ang = (ip / 28.0) * 2.0 * math.pi
            cham = 0.86 + 0.14 * math.cos(6.0 * ang)
            ring.append(mathutils.Vector((math.cos(ang) * hx * cham, yp, 12.8 + math.sin(ang) * hz * cham)))
        brl_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, brl_rings, (0.04, 0.46), (0.04, 0.96), cap_start=True, cap_end=True)

    # Upper sight rail + muzzle brake collar (Y = +76..+85)
    for z_rail, yp0, yp1, rx, rz in ((18.2, -10.0, 72.0, 2.2, 1.5), (12.8, 76.0, 85.0, 4.6, 5.4)):
        r_rings = []
        for iy in range(14):
            t = iy / 13.0
            yp = yp0 + (yp1 - yp0) * t
            ring = []
            for ip in range(20):
                ang = (ip / 20.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((math.cos(ang) * rx, yp, z_rail + math.sin(ang) * rz)))
            r_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, r_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    return _finalize_weapon_object(bm, "SM_RanWeapon_Gun_Hero", "MI_RanWeapon_Gun_Hero", bc_path, n_path, orm_path)


def build_hero_scythe_mesh(bc_path: str, n_path: str, orm_path: str) -> tuple[bpy.types.Object, bpy.types.Object, int, int]:
    """
    Archetype 5: Scythe (WorldScale=0.46, Grip=(16.40, 0.0, 48.0), +Z oriented).
    Straight polearm shaft at X=16.40, Y=0.0 along Z=[-126..+166], crescent hook blade toward -X.
    """
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    sx = 16.40

    # 1) Main Polearm Shaft (Z in [-126 .. +166])
    shaft_rings = []
    for iz in range(60):
        t = iz / 59.0
        zp = -126.0 + 292.0 * t
        rad = 3.05 + 0.55 * (t ** 1.2)
        ring = []
        for ip in range(24):
            ang = (ip / 24.0) * 2.0 * math.pi
            flute = 1.0 + 0.06 * math.cos(8.0 * ang)
            ring.append(mathutils.Vector((sx + math.cos(ang) * rad * flute, math.sin(ang) * rad * flute, zp)))
        shaft_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, shaft_rings, (0.52, 0.96), (0.52, 0.74), cap_start=True, cap_end=True)

    # Leather Grip centered at (16.40, 0.0, 48.0) (Z in [26 .. 70])
    grip_rings = []
    for iz in range(24):
        t = iz / 23.0
        zp = 26.0 + 44.0 * t
        ring = []
        for ip in range(24):
            ang = (ip / 24.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((sx + math.cos(ang) * 3.55, math.sin(ang) * 3.55, zp)))
        grip_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, grip_rings, (0.52, 0.96), (0.18, 0.48), cap_start=True, cap_end=True)

    # Gold collars + spiked butt finial
    for cz, rad_c in ((-126.0, 4.6), (25.0, 4.3), (71.0, 4.3), (154.0, 7.0)):
        col_rings = []
        for ic in range(10):
            ct = ic / 9.0
            zp = cz + (ct - 0.5) * 6.5
            r = rad_c * (0.9 + 0.22 * math.sin(ct * math.pi))
            ring = []
            for ip in range(24):
                ang = (ip / 24.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((sx + math.cos(ang) * r, math.sin(ang) * r, zp)))
            col_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, col_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)
    _add_uv_sphere(bm, uv_layer, (sx, 0.0, 155.0), (5.5, 6.2, 5.5), 22, 14, (0.54, 0.96), (0.02, 0.14))

    # 2) Sweeping Crescent Damascus Scythe Blade hooking from (16.40, 0, 156) out to (-66, 0, 96)
    blade_rings = []
    n_b = 76
    for ib in range(n_b + 1):
        t = ib / n_b
        xp = sx - 83.0 * (t ** 0.95)
        zp = 158.0 + 10.0 * math.sin(t * math.pi * 0.65) - 66.0 * (t ** 2.15)
        tangent = mathutils.Vector((-83.0 * 0.95 * max(t, 0.02) ** -0.05, 0.0, 10.0 * 0.65 * math.pi * math.cos(t * math.pi * 0.65) - 66.0 * 2.15 * (t ** 1.15))).normalized()
        inward = mathutils.Vector((tangent.z, 0.0, -tangent.x)).normalized()
        # Ensure inward points toward blade belly (-Z / +X interior)
        if inward.z > 0:
            inward = -inward
        chord = 15.5 * math.sin((1.0 - t * 0.92) * math.pi * 0.55) * (1.0 - 0.85 * (t ** 2.4))
        thick = 1.85 * (1.0 - 0.82 * t)
        # 12-pt hollow-ground scythe blade cross-section
        pts_local = [
            (0.45, 0.0), (0.32, thick), (0.12, thick * 0.72), (-0.18, thick * 0.52), (-0.42, thick * 0.24), (-0.55, 0.0),
            (-0.42, -thick * 0.24), (-0.18, -thick * 0.52), (0.12, -thick * 0.72), (0.32, -thick),
        ]
        c_pt = mathutils.Vector((xp, 0.0, zp))
        ring = [c_pt - inward * (c_f * chord) + mathutils.Vector((0.0, y_v, 0.0)) for (c_f, y_v) in pts_local]
        blade_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, blade_rings, (0.04, 0.46), (0.04, 0.96), cap_start=True, cap_end=True)

    # Dorsal gold counter-spike on back of polehead (X in [16.40 .. 34])
    cs_rings = []
    for ic in range(14):
        ct = ic / 13.0
        xp = sx + 18.0 * ct
        zp = 156.0 + 7.5 * (ct ** 1.3)
        r = 3.2 * (1.0 - 0.88 * ct)
        ring = []
        for ip in range(14):
            ang = (ip / 14.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((xp, math.cos(ang) * r * 0.65, zp + math.sin(ang) * r)))
        cs_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, cs_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    return _finalize_weapon_object(bm, "SM_RanWeapon_Scythe_Hero", "MI_RanWeapon_Scythe_Hero", bc_path, n_path, orm_path)


def build_hero_dagger_mesh(bc_path: str, n_path: str, orm_path: str) -> tuple[bpy.types.Object, bpy.types.Object, int, int]:
    """
    Archetype 6: Dagger (WorldScale=0.44, Grip=(0,0,8.0), +Z oriented, Z=0..58, handle Z=8..14).
    """
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # 1) Pommel & Jade Gem (Z in [0.0 .. 5.4])
    pom_rings = []
    for iz in range(14):
        t = iz / 13.0
        zp = 0.2 + 5.2 * t
        rad = 1.2 + 1.9 * math.sin(t * math.pi * 0.85)
        ring = []
        for ip in range(24):
            ang = (ip / 24.0) * 2.0 * math.pi
            cham = 0.88 + 0.12 * math.cos(4.0 * ang)
            ring.append(mathutils.Vector((math.cos(ang) * rad * cham, math.sin(ang) * rad * 0.80 * cham, zp)))
        pom_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, pom_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)
    _add_uv_sphere(bm, uv_layer, (0.0, 0.0, 1.3), (1.35, 1.15, 1.3), 18, 12, (0.54, 0.96), (0.02, 0.14))

    # 2) Leather-wrapped Assassin Grip centered around Z=8..14 (Z in [5.4 .. 15.8])
    grip_rings = []
    for iz in range(28):
        t = iz / 27.0
        zp = 5.4 + 10.4 * t
        swell = 1.0 + 0.12 * math.sin(t * math.pi) + 0.06 * math.sin(t * math.pi * 10.0)
        ring = []
        for ip in range(24):
            ang = (ip / 24.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((math.cos(ang) * 1.65 * swell, math.sin(ang) * 1.25 * swell, zp)))
        grip_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, grip_rings, (0.52, 0.96), (0.18, 0.48), cap_start=True, cap_end=True)

    # 3) Swept Twin-Fang Crossguard (Z in [15.5 .. 20.0], X in [-6.8 .. +6.8])
    guard_rings = []
    for ix in range(32):
        sx = -1.0 + 2.0 * (ix / 31.0)
        xp = sx * 6.8
        zp = 17.6 + 1.8 * (abs(sx) ** 1.45) - 0.4 * math.exp(-((abs(sx) / 0.22) ** 2))
        hz = 1.45 - 0.65 * abs(sx)
        hy = 1.75 - 0.80 * abs(sx)
        ring = []
        for ip in range(22):
            ang = (ip / 22.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((xp, math.cos(ang) * hy, zp + math.sin(ang) * hz)))
        guard_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, guard_rings, (0.52, 0.96), (0.52, 0.74), cap_start=True, cap_end=True)

    # 4) Recurve Serrated Assassin Blade (Z in [19.2 .. 58.0])
    blade_rings = []
    n_bz = 96
    for iz in range(n_bz + 1):
        t = iz / n_bz
        zp = 19.2 + 38.8 * t
        # Recurve S-bellied dagger profile tapering to needle tip at Z=58.0
        w = 3.2 * (1.0 - 0.96 * (t ** 1.35)) + 0.55 * math.sin(t * math.pi * 1.5)
        w = max(0.08, w)
        notch = 0.28 * max(0.0, math.sin((t - 0.12) * 58.0)) if 0.12 < t < 0.34 else 0.0
        w_eff = max(0.06, w - notch)
        thick = 0.82 * (1.0 - 0.85 * (t ** 1.25))
        fuller = thick * (0.48 if 0.12 < t < 0.78 else 0.95)
        ring = [
            mathutils.Vector((w_eff, 0.0, zp)),
            mathutils.Vector((w_eff * 0.50, thick * 0.68, zp)),
            mathutils.Vector((w_eff * 0.26, thick, zp)),
            mathutils.Vector((0.0, fuller, zp)),
            mathutils.Vector((-w_eff * 0.26, thick, zp)),
            mathutils.Vector((-w_eff * 0.50, thick * 0.68, zp)),
            mathutils.Vector((-w_eff, 0.0, zp)),
            mathutils.Vector((-w_eff * 0.50, -thick * 0.68, zp)),
            mathutils.Vector((-w_eff * 0.26, -thick, zp)),
            mathutils.Vector((0.0, -fuller, zp)),
            mathutils.Vector((w_eff * 0.26, -thick, zp)),
            mathutils.Vector((w_eff * 0.50, -thick * 0.68, zp)),
        ]
        blade_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, blade_rings, (0.04, 0.46), (0.04, 0.96), cap_start=True, cap_end=True)

    return _finalize_weapon_object(bm, "SM_RanWeapon_Dagger_Hero", "MI_RanWeapon_Dagger_Hero", bc_path, n_path, orm_path)


def build_hero_sword_mesh(bc_path: str, n_path: str, orm_path: str) -> tuple[bpy.types.Object, bpy.types.Object, int, int]:
    """
    Constructs SM_RanWeapon_Sword_Hero (LOD0 15k-35k tris) & LOD1 (~45% decimate).
    Exact grip alignment:
      Grip center = (X=3.0, Y=0.0, Z=45.5) cm
      Blade tip   = (X=3.0, Y=0.0, Z=-4.5) cm (-Z blade tip!)
      Pommel tip  = (X=3.0, Y=0.0, Z=55.0) cm
    """
    cx = 3.0  # Exact RightGripPointCm.X / LeftGripPointCm.X
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # ------------------------------------------------------------------
    # A. Sculpted Double-Edged Blade with Fuller, Bevels & Notched Ricasso
    #    Z from -4.5 (tip) to +37.5 (guard seat)
    # ------------------------------------------------------------------
    n_blade_z = 160
    z_tip = -4.5
    z_base = 37.5

    # Cross-section profile points (18 points around closed loop) -> smooth high-res fuller + hollow bevels
    # Param s in [-1..+1] across X width, Y thickness
    def blade_profile(z_val: float) -> list[tuple[float, float, float]]:
        t = (z_val - z_tip) / (z_base - z_tip)  # 0 at tip -> 1 at guard
        # Blade width envelope: sharp spear tip -> flared mid-lower belly -> wide ricasso
        if t < 0.14:
            w = 2.65 * math.pow(t / 0.14, 0.68)
        elif t < 0.78:
            w = 2.65 + 0.55 * math.sin(((t - 0.14) / 0.64) * math.pi * 0.65)
        else:
            # Ricasso flare near guard (homage to m_gt_sword notched base)
            rt = (t - 0.78) / 0.22
            w = 3.12 + 0.95 * (rt ** 1.3)

        # Spine thickness tapers cleanly toward tip
        thick = 0.24 + 0.52 * math.pow(t, 0.55)
        # Subtle serrated notches on ricasso (-X and +X edges in t in [0.80..0.95])
        notch = 0.0
        if 0.80 < t < 0.95:
            notch = 0.32 * max(0.0, math.sin((t - 0.80) * 62.0))

        # Fuller depth (active for t in [0.20..0.90])
        fuller_env = 0.0
        if 0.18 < t < 0.92:
            fuller_env = math.sin(((t - 0.18) / 0.74) * math.pi) ** 0.45

        w_eff = max(0.03, w - notch)
        fuller_y = thick * (1.0 - 0.52 * fuller_env)
        ridge_y = thick * 1.04
        bevel_y = thick * 0.52

        # 16-point symmetrical cross section around perimeter (CCW looking from +Z)
        x_fracs = [
            1.00, 0.74, 0.42, 0.24, 0.00, -0.24, -0.42, -0.74,
            -1.00, -0.74, -0.42, -0.24, 0.00, 0.24, 0.42, 0.74,
        ]
        y_vals = [
            0.0, bevel_y, ridge_y, fuller_y, fuller_y * 0.92, fuller_y, ridge_y, bevel_y,
            0.0, -bevel_y, -ridge_y, -fuller_y, -fuller_y * 0.92, -fuller_y, -ridge_y, -bevel_y,
        ]
        # Slight asymmetric forward-sweep on +X edge at ricasso (RAN m_gt_sword tribute)
        asym = 0.25 * max(0.0, (t - 0.78) / 0.22)
        pts = []
        for xf, yv in zip(x_fracs, y_vals):
            x_pt = cx + xf * w_eff + (asym if xf > 0.5 else 0.0)
            pts.append((x_pt, yv, xf))
        return pts

    blade_rings: list[list[bmesh.types.BMVert]] = []
    blade_xfracs: list[list[float]] = []
    for iz in range(n_blade_z + 1):
        frac = iz / n_blade_z
        # Cluster more slices near tip and ricasso for razor smoothness
        warped = frac ** 1.05
        zv = z_tip + (z_base - z_tip) * warped
        prof = blade_profile(zv)
        ring_v = [bm.verts.new((px, py, zv)) for (px, py, _) in prof]
        blade_rings.append(ring_v)
        blade_xfracs.append([xf for (_, _, xf) in prof])

    # Blade tip apex cap at Z = -4.5
    tip_apex = bm.verts.new((cx, 0.0, z_tip - 0.35))
    for j in range(16):
        jn = (j + 1) % 16
        ua = 0.25 + 0.23 * blade_xfracs[0][j]
        ub = 0.25 + 0.23 * blade_xfracs[0][jn]
        _assign_uv_tri(bm, uv_layer, (tip_apex, blade_rings[0][jn], blade_rings[0][j]), ((0.25, 0.02), (ub, 0.04), (ua, 0.04)))

    for iz in range(n_blade_z):
        va = 0.04 + 0.92 * (iz / n_blade_z)
        vb = 0.04 + 0.92 * ((iz + 1) / n_blade_z)
        for j in range(16):
            jn = (j + 1) % 16
            ua = 0.25 + 0.23 * blade_xfracs[iz][j]
            ub = 0.25 + 0.23 * blade_xfracs[iz][jn]
            _assign_uv_quad(
                bm,
                uv_layer,
                (blade_rings[iz][j], blade_rings[iz][jn], blade_rings[iz + 1][jn], blade_rings[iz + 1][j]),
                ((ua, va), (ub, va), (ub, vb), (ua, vb)),
            )

    # Raised 3D Diamond-Rune Spine Inlays inside fuller (sharp geometric silhouette)
    for side_y in (-1.0, 1.0):
        for r_idx in range(6):
            rz0 = 15.0 + r_idx * 3.3
            rz1 = rz0 + 1.5
            ring_bot = []
            ring_top = []
            for k in range(8):
                ang = (k / 8.0) * 2.0 * math.pi
                # Diamond-octagonal cross section
                px = cx + math.cos(ang) * (0.34 if k % 2 == 0 else 0.18)
                pz = 0.5 * (rz0 + rz1) + math.sin(ang) * (0.85 if k % 2 == 0 else 0.45)
                py = side_y * (0.42 + 0.08 * (1.0 - abs(math.cos(ang)) * 0.4))
                ring_bot.append(mathutils.Vector((px, side_y * 0.24, pz)))
                ring_top.append(mathutils.Vector((px, py, pz)))
            _add_lofted_ring_tube(bm, uv_layer, [ring_bot, ring_top], (0.52, 0.96), (0.78, 0.96), cap_start=False, cap_end=True)

    # ------------------------------------------------------------------
    # B. Swept Winged Crossguard (Z = 36.8 .. 40.8, centered at X = 3.0)
    # ------------------------------------------------------------------
    # 1) Central Guard Block + Beveled Collar (gunmetal steel)
    n_gx = 56
    n_prof = 32
    guard_rings: list[list[mathutils.Vector]] = []
    for ix in range(n_gx + 1):
        sx = -1.0 + 2.0 * (ix / n_gx)  # -1..+1
        x_pos = cx + sx * 7.2
        abs_sx = abs(sx)
        # Swept-wing gull-curve downward toward blade tip at ends, raised center crest
        z_center = 38.8 - 1.35 * (abs_sx ** 1.55) + 0.45 * math.exp(-((abs_sx / 0.22) ** 2))
        half_z = 1.45 - 0.68 * (abs_sx ** 1.15) + 0.40 * math.exp(-((abs_sx / 0.20) ** 2))
        half_y = 1.55 - 0.72 * (abs_sx ** 1.2) + 0.32 * math.exp(-((abs_sx / 0.22) ** 2))
        ring = []
        for ip in range(n_prof):
            ang = (ip / n_prof) * 2.0 * math.pi
            # Chamfered octagonal cross-section
            cy_c = math.cos(ang)
            cz_c = math.sin(ang)
            sharp = 0.86 + 0.14 * math.cos(4.0 * ang)
            py = cy_c * half_y * sharp
            pz = z_center + cz_c * half_z * sharp
            ring.append(mathutils.Vector((x_pos, py, pz)))
        guard_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, guard_rings, (0.52, 0.96), (0.52, 0.74), cap_start=True, cap_end=True)

    # 2) Brushed-Gold Guard Edge Flanges & Wing Finials (both sides + center bezel)
    for sx_sign in (-1.0, 1.0):
        wing_rings = []
        for iw in range(18):
            wt = iw / 17.0
            x_p = cx + sx_sign * (2.2 + wt * 5.6)
            z_p = 38.8 - 1.45 * (wt ** 1.35) + 0.55 * math.sin(wt * math.pi)
            rad_y = 0.95 * (1.0 - 0.58 * wt)
            rad_z = 0.85 * (1.0 - 0.50 * wt)
            ring = []
            for ip in range(16):
                ang = (ip / 16.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((x_p, math.cos(ang) * rad_y, z_p + math.sin(ang) * rad_z)))
            wing_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, wing_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    # Central Gold Medallion Bezel on front/back of guard (proud of guard block)
    for y_dir in (-1.0, 1.0):
        med_rings = []
        for ir in range(5):
            rt = ir / 4.0
            r_rad = 1.24 - 0.30 * rt
            y_off = y_dir * (1.76 + 0.32 * math.sin(rt * math.pi * 0.75))
            ring = []
            for ip in range(24):
                ang = (ip / 24.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((cx + math.cos(ang) * r_rad, y_off, 38.9 + math.sin(ang) * r_rad * 1.15)))
            med_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, med_rings, (0.52, 0.96), (0.78, 0.96), cap_start=False, cap_end=True)

    # ------------------------------------------------------------------
    # C. Leather-Wrapped Ergonomic Grip (Z = 40.5 .. 50.5, center Z = 45.5)
    #    Oval radius: rx=0.92 cm, ry=0.68 cm -> fits Male/Female palms cleanly
    # ------------------------------------------------------------------
    grip_rings = []
    n_grip_z = 56
    n_grip_seg = 40
    for iz in range(n_grip_z + 1):
        gt = iz / n_grip_z
        zv = 40.5 + gt * 10.0
        # Slight palm swell at Z = 45.5 (gt = 0.5)
        swell = 1.0 + 0.10 * math.sin(gt * math.pi)
        rx = 0.90 * swell
        ry = 0.66 * swell
        ring = []
        for ip in range(n_grip_seg):
            ang = (ip / n_grip_seg) * 2.0 * math.pi
            # Subtle helical wrap undulation baked into geometry + separate raised wrap bands below
            helical = 0.04 * math.sin(gt * 11.0 * math.pi * 2.0 + ang)
            ring.append(mathutils.Vector((cx + math.cos(ang) * (rx + helical), math.sin(ang) * (ry + helical), zv)))
        grip_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, grip_rings, (0.52, 0.96), (0.18, 0.48), cap_start=True, cap_end=True)

    # 11 Individual Raised Helical Leather Wrap Rib Rings (high-detail silhouette!)
    for iw in range(11):
        z_band = 41.35 + iw * 0.83
        band_rings = []
        for ib in range(7):
            bt = ib / 6.0
            zb = z_band - 0.34 + bt * 0.68
            gt = (zb - 40.5) / 10.0
            swell = 1.0 + 0.10 * math.sin(np.clip(gt, 0.0, 1.0) * math.pi)
            bulge = 0.085 * math.sin(bt * math.pi)
            ring = []
            for ip in range(40):
                ang = (ip / 40.0) * 2.0 * math.pi
                z_tilt = zb + 0.18 * math.sin(ang)
                ring.append(mathutils.Vector((
                    cx + math.cos(ang) * (0.91 * swell + bulge),
                    math.sin(ang) * (0.67 * swell + bulge),
                    z_tilt,
                )))
            band_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, band_rings, (0.52, 0.96), (0.20, 0.46), cap_start=True, cap_end=True)

    # Gold Upper & Lower Grip Ferrule Collars (Z = 40.2..41.1 and 49.9..50.8)
    for z0, z1 in ((40.15, 41.15), (49.85, 50.85)):
        fer_rings = []
        for iz in range(7):
            ft = iz / 6.0
            zv = z0 + (z1 - z0) * ft
            flare = 1.0 + 0.16 * abs(ft - 0.5) * 2.0 + 0.06 * math.sin(ft * math.pi * 3.0)
            ring = []
            for ip in range(28):
                ang = (ip / 28.0) * 2.0 * math.pi
                ring.append(mathutils.Vector((cx + math.cos(ang) * 1.05 * flare, math.sin(ang) * 0.78 * flare, zv)))
            fer_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, fer_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    # ------------------------------------------------------------------
    # D. Faceted Pommel Collar + 4 Claw Prongs + Octahedral Ruby Gem (Z = 50.8 .. 55.0)
    # ------------------------------------------------------------------
    pom_rings = []
    pom_profile = [
        (50.8, 1.05, 0.80),
        (51.4, 1.48, 1.08),
        (52.2, 1.85, 1.32),
        (53.0, 1.68, 1.20),
        (53.5, 1.25, 0.92),
    ]
    for zv, rx, ry in pom_profile:
        ring = []
        for ip in range(24):
            ang = (ip / 24.0) * 2.0 * math.pi
            facet_r = 0.94 + 0.06 * math.cos(8.0 * ang)
            ring.append(mathutils.Vector((cx + math.cos(ang) * rx * facet_r, math.sin(ang) * ry * facet_r, zv)))
        pom_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, pom_rings, (0.52, 0.96), (0.52, 0.74), cap_start=True, cap_end=True)

    # 4 Gold Claw Prongs clasping the pommel gem
    for iprong in range(4):
        p_ang = iprong * (math.pi * 0.5) + math.pi * 0.25
        dir_xy = mathutils.Vector((math.cos(p_ang), math.sin(p_ang) * 0.78, 0.0))
        tan_xy = mathutils.Vector((-math.sin(p_ang), math.cos(p_ang) * 0.78, 0.0)).normalized()
        prong_rings = []
        for iseg in range(8):
            st = iseg / 7.0
            rad_out = 1.45 - 0.55 * (st ** 1.4)
            zv = 52.0 + st * 2.45
            thick_p = 0.22 * (1.0 - 0.45 * st)
            center_pt = mathutils.Vector((cx, 0.0, zv)) + dir_xy * rad_out
            ring = []
            for k in range(10):
                ka = (k / 10.0) * 2.0 * math.pi
                off = dir_xy.normalized() * (math.cos(ka) * thick_p) + tan_xy * (math.sin(ka) * thick_p)
                ring.append(center_pt + off)
            prong_rings.append(ring)
        _add_lofted_ring_tube(bm, uv_layer, prong_rings, (0.52, 0.96), (0.78, 0.96), cap_start=True, cap_end=True)

    # Cut Faceted Ruby-Amber Gem (Z = 52.7 .. 55.0)
    gem_rings = []
    gem_prof = [
        (52.7, 0.15, 0.12),
        (53.3, 0.92, 0.74),
        (53.9, 1.05, 0.84),
        (54.5, 0.78, 0.62),
        (55.0, 0.14, 0.11),
    ]
    for zv, rx, ry in gem_prof:
        ring = []
        for ip in range(16):
            ang = (ip / 16.0) * 2.0 * math.pi
            ring.append(mathutils.Vector((cx + math.cos(ang) * rx, math.sin(ang) * ry, zv)))
        gem_rings.append(ring)
    _add_lofted_ring_tube(bm, uv_layer, gem_rings, (0.54, 0.96), (0.02, 0.14), cap_start=True, cap_end=True)

    # Add Subdivision Surface (1 level) via bmesh subdivide or clean bevel/subsurf to hit crisp 18k-28k LOD0 tris!
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bmesh.ops.triangulate(bm, faces=bm.faces[:])

    mesh = bpy.data.meshes.new("SM_RanWeapon_Sword_Hero_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_RanWeapon_Sword_Hero", mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = (0.0, 0.0, 0.0)
    obj.rotation_euler = (0.0, 0.0, 0.0)
    obj.scale = (1.0, 1.0, 1.0)

    mat = create_weapon_material("MI_RanWeapon_Sword_Hero", bc_path, n_path, orm_path)
    obj.data.materials.append(mat)

    # Keep LOD0 cleanly inside 15,000 - 35,000 tris (subdivide quads BEFORE triangulate if ever needed)
    lod0_tris = len(obj.data.polygons)

    # Build LOD1 (~45% triangle count via Decimate)
    lod1_mesh = obj.data.copy()
    lod1_mesh.name = "SM_RanWeapon_Sword_Hero_LOD1_Mesh"
    lod1_obj = bpy.data.objects.new("SM_RanWeapon_Sword_Hero_LOD1", lod1_mesh)
    bpy.context.scene.collection.objects.link(lod1_obj)
    lod1_obj.location = (0.0, 0.0, 0.0)
    dec = lod1_obj.modifiers.new("LOD1Decimate", type="DECIMATE")
    dec.ratio = 0.45
    dec.use_collapse_triangulate = True
    bpy.context.view_layer.objects.active = lod1_obj
    bpy.ops.object.modifier_apply(modifier=dec.name)
    lod1_tris = len(lod1_obj.data.polygons)

    return obj, lod1_obj, lod0_tris, lod1_tris


# ---------------------------------------------------------------------------
# 3. Export & Multi-Angle Studio Render Verification
# ---------------------------------------------------------------------------

def export_weapon(obj: bpy.types.Object, out_dir: str, stem: str) -> tuple[str, str]:
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)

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

    world = bpy.data.worlds.new("HeroWeaponStudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.10, 0.12, 0.16, 1.0)
        bg.inputs["Strength"].default_value = 0.85

    studio_objs: list[bpy.types.Object] = []

    # Warm Key Light
    key = bpy.data.lights.new("KeyArea", type="AREA")
    key.energy = 16000.0
    key.size = 65.0
    key.color = (1.0, 0.94, 0.85)
    key_obj = bpy.data.objects.new("KeyArea", key)
    scene.collection.objects.link(key_obj)
    key_obj.location = (55.0, -55.0, 52.0)
    key_obj.rotation_euler = (mathutils.Vector((3.0, 0.0, 26.0)) - key_obj.location).to_track_quat("-Z", "Y").to_euler()
    studio_objs.append(key_obj)

    # Cool Rim Light
    rim = bpy.data.lights.new("RimArea", type="AREA")
    rim.energy = 14000.0
    rim.size = 55.0
    rim.color = (0.55, 0.80, 1.0)
    rim_obj = bpy.data.objects.new("RimArea", rim)
    scene.collection.objects.link(rim_obj)
    rim_obj.location = (-45.0, 55.0, 42.0)
    rim_obj.rotation_euler = (mathutils.Vector((3.0, 0.0, 26.0)) - rim_obj.location).to_track_quat("-Z", "Y").to_euler()
    studio_objs.append(rim_obj)

    # Soft Front Fill
    fill = bpy.data.lights.new("FillArea", type="AREA")
    fill.energy = 6000.0
    fill.size = 80.0
    fill.color = (0.88, 0.92, 1.0)
    fill_obj = bpy.data.objects.new("FillArea", fill)
    scene.collection.objects.link(fill_obj)
    fill_obj.location = (5.0, -70.0, 20.0)
    fill_obj.rotation_euler = (mathutils.Vector((3.0, 0.0, 26.0)) - fill_obj.location).to_track_quat("-Z", "Y").to_euler()
    studio_objs.append(fill_obj)

    return studio_objs


def render_4panel_sheet(
    scene: bpy.types.Scene,
    views: list[tuple[tuple[float, float, float], tuple[float, float, float], float]],
    tmp_dir: str,
    out_sheet_path: str,
) -> None:
    panel_arrays: list[np.ndarray] = []
    for idx, (loc, target, lens) in enumerate(views):
        cam_data = bpy.data.cameras.new(f"Cam_{idx}")
        cam_data.lens = lens
        cam_obj = bpy.data.objects.new(f"Cam_{idx}", cam_data)
        scene.collection.objects.link(cam_obj)
        cam_obj.location = loc
        cam_obj.rotation_euler = (mathutils.Vector(target) - mathutils.Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        scene.camera = cam_obj

        tmp_png = os.path.join(tmp_dir, f"_sword_view_{idx}.png")
        scene.render.filepath = tmp_png
        bpy.ops.render.render(write_still=True)

        img = bpy.data.images.load(tmp_png, check_existing=False)
        w, h = int(img.size[0]), int(img.size[1])
        buf = np.empty(w * h * 4, dtype=np.float32)
        img.pixels.foreach_get(buf)
        panel_arrays.append(buf.reshape((h, w, 4)))
        bpy.data.images.remove(img, do_unlink=True)
        bpy.data.objects.remove(cam_obj, do_unlink=True)
        bpy.data.cameras.remove(cam_data, do_unlink=True)
        if os.path.exists(tmp_png):
            os.remove(tmp_png)

    ph, pw, _ = panel_arrays[0].shape
    sheet = np.zeros((ph * 2, pw * 2, 4), dtype=np.float32)
    # Bottom-up coordinates: top-left = [ph:2*ph, 0:pw], top-right = [ph:2*ph, pw:2*pw],
    # bottom-left = [0:ph, 0:pw], bottom-right = [0:ph, pw:2*pw]
    sheet[ph : 2 * ph, 0:pw] = panel_arrays[0]
    sheet[ph : 2 * ph, pw : 2 * pw] = panel_arrays[1]
    sheet[0:ph, 0:pw] = panel_arrays[2]
    sheet[0:ph, pw : 2 * pw] = panel_arrays[3]
    # Thin 2px divider border
    sheet[ph - 1 : ph + 1, :, :3] = 0.28
    sheet[:, pw - 1 : pw + 1, :3] = 0.28
    sheet[..., 3] = 1.0
    save_rgba_png("M2_HeroSword_Angles", sheet, out_sheet_path, colorspace="sRGB", has_alpha=False)

def render_6panel_sheet(
    scene: bpy.types.Scene,
    items: list[tuple[bpy.types.Object, tuple[float, float, float], tuple[float, float, float], float]],
    all_objs: list[bpy.types.Object],
    tmp_dir: str,
    out_sheet_path: str,
) -> None:
    """Renders a 3x2 studio verification sheet (2880x1440) for the 6 Step-2B Hero Weapons."""
    sun_data = bpy.data.lights.new("All6SunKey", type="SUN")
    sun_data.energy = 2.4
    sun_data.color = (1.0, 0.96, 0.90)
    sun_obj = bpy.data.objects.new("All6SunKey", sun_data)
    scene.collection.objects.link(sun_obj)
    sun_obj.rotation_euler = mathutils.Euler((math.radians(48.0), math.radians(18.0), math.radians(-38.0)), "XYZ")

    rim_sun = bpy.data.lights.new("All6SunRim", type="SUN")
    rim_sun.energy = 1.6
    rim_sun.color = (0.65, 0.85, 1.0)
    rim_obj = bpy.data.objects.new("All6SunRim", rim_sun)
    scene.collection.objects.link(rim_obj)
    rim_obj.rotation_euler = mathutils.Euler((math.radians(-42.0), math.radians(15.0), math.radians(142.0)), "XYZ")

    panel_arrays: list[np.ndarray] = []
    for idx, (target_obj, cam_loc, cam_target, lens) in enumerate(items):
        for o in all_objs:
            o.hide_render = (o != target_obj)
        cam_data = bpy.data.cameras.new(f"All6Cam_{idx}")
        cam_data.lens = lens
        cam_obj = bpy.data.objects.new(f"All6Cam_{idx}", cam_data)
        scene.collection.objects.link(cam_obj)
        cam_obj.location = cam_loc
        cam_obj.rotation_euler = (mathutils.Vector(cam_target) - mathutils.Vector(cam_loc)).to_track_quat("-Z", "Y").to_euler()
        scene.camera = cam_obj

        tmp_png = os.path.join(tmp_dir, f"_all6_view_{idx}.png")
        scene.render.filepath = tmp_png
        bpy.ops.render.render(write_still=True)

        img = bpy.data.images.load(tmp_png, check_existing=False)
        w, h = int(img.size[0]), int(img.size[1])
        buf = np.empty(w * h * 4, dtype=np.float32)
        img.pixels.foreach_get(buf)
        panel_arrays.append(buf.reshape((h, w, 4)))
        bpy.data.images.remove(img, do_unlink=True)
        bpy.data.objects.remove(cam_obj, do_unlink=True)
        bpy.data.cameras.remove(cam_data, do_unlink=True)
        if os.path.exists(tmp_png):
            os.remove(tmp_png)

    ph, pw, _ = panel_arrays[0].shape
    sheet = np.zeros((ph * 2, pw * 3, 4), dtype=np.float32)
    # Top row: panels 0, 1, 2 ; Bottom row: panels 3, 4, 5 (bottom-up image array)
    for col in range(3):
        sheet[ph : 2 * ph, col * pw : (col + 1) * pw] = panel_arrays[col]
        sheet[0:ph, col * pw : (col + 1) * pw] = panel_arrays[3 + col]
    sheet[ph - 1 : ph + 1, :, :3] = 0.28
    sheet[:, pw - 1 : pw + 1, :3] = 0.28
    sheet[:, 2 * pw - 1 : 2 * pw + 1, :3] = 0.28
    sheet[..., 3] = 1.0
    save_rgba_png("M2_HeroWeapons_All6", sheet, out_sheet_path, colorspace="sRGB", has_alpha=False)
    bpy.data.objects.remove(sun_obj, do_unlink=True)
    bpy.data.lights.remove(sun_data, do_unlink=True)
    bpy.data.objects.remove(rim_obj, do_unlink=True)
    bpy.data.lights.remove(rim_sun, do_unlink=True)


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main() -> int:
    args = parse_args()
    project_root = resolve_project_root()
    export_dir = os.path.join(project_root, "Saved", "BlenderExports", "M2")
    art_dir = os.path.join(project_root, "ArtSource")
    render_dir = os.path.join(art_dir, "Renders")

    for d in (export_dir, art_dir, render_dir):
        assert_outside_content(project_root, d)
        os.makedirs(d, exist_ok=True)

    scene = configure_ue5_scene()
    print(f"[M2 HeroWeapons] Blender={bpy.app.version_string} | numpy={np.__version__} | benchmark_only={args.benchmark_only}")

    # Step 2A: Hero Sword Benchmark
    bc_path, n_path, orm_path = generate_hero_sword_textures(export_dir)
    sword_obj, sword_lod1, lod0_tris, lod1_tris = build_hero_sword_mesh(bc_path, n_path, orm_path)

    zs = [v.co.z for v in sword_obj.data.vertices]
    xs = [v.co.x for v in sword_obj.data.vertices]
    ys = [v.co.y for v in sword_obj.data.vertices]
    print(
        f"[M2 HeroSword] LOD0_tris={lod0_tris} LOD1_tris={lod1_tris} ({100.0*lod1_tris/max(lod0_tris,1):.1f}%) | "
        f"bounds_cm=([{min(xs):.2f},{max(xs):.2f}], [{min(ys):.2f},{max(ys):.2f}], [{min(zs):.2f},{max(zs):.2f}]) | "
        f"GripOrigin=(3.0, 0.0, 45.5)"
    )
    assert 15000 <= lod0_tris <= 35000, f"LOD0 tris {lod0_tris} outside 15,000-35,000 budget!"

    fbx0, glb0 = export_weapon(sword_obj, export_dir, "SM_RanWeapon_Sword_Hero")
    fbx1, glb1 = export_weapon(sword_lod1, export_dir, "SM_RanWeapon_Sword_Hero_LOD1")
    print(f"[M2 Export] {fbx0} ({os.path.getsize(fbx0)} B), {glb0} ({os.path.getsize(glb0)} B)")
    print(f"[M2 Export] {fbx1} ({os.path.getsize(fbx1)} B), {glb1} ({os.path.getsize(glb1)} B)")

    sword_lod1.hide_render = True
    sword_lod1.hide_viewport = True

    studio_objs = setup_studio(scene)
    if args.benchmark_only:
        angles_png = os.path.join(render_dir, "M2_HeroSword_Angles.png")
        views = [
            ((3.0, -112.0, 25.5), (3.0, 0.0, 25.0), 36.0),
            ((78.0, -82.0, 42.0), (3.0, 0.0, 25.5), 38.0),
            ((112.0, 6.0, 25.5), (3.0, 0.0, 25.0), 36.0),
            ((24.0, -28.0, 48.0), (3.0, 0.0, 46.5), 48.0),
        ]
        render_4panel_sheet(scene, views, export_dir, angles_png)
        print(f"[M2 Render] {angles_png} ({os.path.getsize(angles_png)} B)")

    if args.all:
        specs = [
            ("Glove", 210, (0.52, 0.56, 0.62), (0.18, 0.20, 0.25), (0.90, 0.66, 0.22), (0.24, 0.07, 0.045), (0.95, 0.16, 0.10), False, build_hero_glove_mesh, (0.0, 0.0, 0.0), (55.0, -95.0, 48.0), (10.0, 0.0, 2.0), 38.0),
            ("Bow", 220, (0.16, 0.22, 0.18), (0.14, 0.16, 0.19), (0.90, 0.72, 0.26), (0.20, 0.10, 0.05), (0.18, 0.92, 0.52), True, build_hero_bow_mesh, (0.0, 0.0, 0.0), (260.0, -110.0, 120.0), (-12.0, 0.0, 0.0), 35.0),
            ("Staff", 230, (0.18, 0.14, 0.22), (0.16, 0.17, 0.22), (0.92, 0.70, 0.24), (0.18, 0.07, 0.12), (0.36, 0.58, 1.00), True, build_hero_staff_mesh, (0.0, 0.0, 0.0), (320.0, -120.0, 150.0), (0.0, 25.0, 0.0), 34.0),
            ("Gun", 240, (0.24, 0.28, 0.34), (0.14, 0.16, 0.20), (0.86, 0.62, 0.22), (0.16, 0.10, 0.06), (1.00, 0.62, 0.12), False, build_hero_gun_mesh, (0.0, 0.0, 0.0), (105.0, -55.0, 42.0), (0.0, 32.0, 4.0), 38.0),
            ("Scythe", 250, (0.48, 0.52, 0.58), (0.14, 0.15, 0.19), (0.88, 0.58, 0.18), (0.20, 0.05, 0.05), (0.95, 0.14, 0.18), False, build_hero_scythe_mesh, (16.4, 0.0, 48.0), (95.0, -455.0, 128.0), (-16.0, 0.0, 24.0), 32.0),
            ("Dagger", 260, (0.50, 0.56, 0.58), (0.16, 0.18, 0.21), (0.84, 0.68, 0.24), (0.15, 0.08, 0.05), (0.16, 0.88, 0.42), False, build_hero_dagger_mesh, (0.0, 0.0, 8.0), (38.0, -78.0, 34.0), (0.0, 0.0, 29.0), 38.0),
        ]

        all_lod0_objs: list[bpy.types.Object] = [sword_obj]
        render_items: list[tuple[bpy.types.Object, tuple[float, float, float], tuple[float, float, float], float]] = []

        for name, seed, b_rgb, g_rgb, t_rgb, l_rgb, gem_rgb, w_mode, builder_fn, grip, cam_loc, cam_tgt, lens in specs:
            stem = f"SM_RanWeapon_{name}_Hero"
            tex_stem = f"T_RanWeapon_{name}_Hero"
            t_bc, t_n, t_orm = generate_weapon_atlas_textures(
                out_dir=export_dir,
                tex_stem=tex_stem,
                seed_base=seed,
                blade_rgb=b_rgb,
                gun_rgb=g_rgb,
                trim_rgb=t_rgb,
                leather_rgb=l_rgb,
                gem_rgb=gem_rgb,
                wood_primary=w_mode,
            )
            w_obj, w_lod1, w_tris0, w_tris1 = builder_fn(t_bc, t_n, t_orm)
            w_xs = [v.co.x for v in w_obj.data.vertices]
            w_ys = [v.co.y for v in w_obj.data.vertices]
            w_zs = [v.co.z for v in w_obj.data.vertices]
            print(
                f"[M2 Hero{name}] LOD0_tris={w_tris0} LOD1_tris={w_tris1} ({100.0*w_tris1/max(w_tris0,1):.1f}%) | "
                f"bounds_cm=([{min(w_xs):.2f},{max(w_xs):.2f}], [{min(w_ys):.2f},{max(w_ys):.2f}], [{min(w_zs):.2f},{max(w_zs):.2f}]) | "
                f"GripOrigin={grip}"
            )
            assert 15000 <= w_tris0 <= 35000, f"{stem} LOD0 tris {w_tris0} outside 15,000-35,000 budget!"

            f0, g0 = export_weapon(w_obj, export_dir, stem)
            f1, g1 = export_weapon(w_lod1, export_dir, f"{stem}_LOD1")
            print(f"[M2 Export] {f0} ({os.path.getsize(f0)} B), {g0} ({os.path.getsize(g0)} B)")
            print(f"[M2 Export] {f1} ({os.path.getsize(f1)} B), {g1} ({os.path.getsize(g1)} B)")

            w_lod1.hide_render = True
            w_lod1.hide_viewport = True
            all_lod0_objs.append(w_obj)
            render_items.append((w_obj, cam_loc, cam_tgt, lens))

        all6_png = os.path.join(render_dir, "M2_HeroWeapons_All6.png")
        render_6panel_sheet(scene, render_items, all_lod0_objs, export_dir, all6_png)
        for o in all_lod0_objs:
            o.hide_render = False
        print(f"[M2 Render] {all6_png} ({os.path.getsize(all6_png)} B)")

    blend_path = os.path.join(art_dir, "hero_weapons.blend")
    bpy.ops.wm.save_as_mainfile(filepath=blend_path)
    print(f"[M2 Blend] {blend_path} ({os.path.getsize(blend_path)} B)")
    print("M2_HERO_WEAPONS_ALL7_OK" if args.all else "M2_HERO_SWORD_BENCHMARK_OK")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        import traceback
        traceback.print_exc()
        sys.exit(1)
