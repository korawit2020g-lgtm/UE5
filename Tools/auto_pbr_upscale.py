#!/usr/bin/env python3
r"""
UEZEST Milestone 0 — Blender 5.2.2 LTS Selective 2K/4K Auto-PBR Pipeline

Runs strictly inside Blender Python (`bpy.data.images` + `numpy 2.3.4`; NO PIL / NO cv2).
Reads diffuse PNG/TGA/DDS/BMP textures, performs edge-preserving Lanczos-3 upscale +
subtle luminance-only unsharp mask (preserving original RAN color palette & alpha),
computes UE5 DirectX -Y tangent-space normal maps (_N, flat = (128, 128, 255)),
and computes category-preset packed _ORM maps (R=AO, G=Roughness, B=Metallic).

Usage:
  "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --python Tools\auto_pbr_upscale.py -- --manifest Tools\pbr_target_manifest.json --dry-run
  "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --python Tools\auto_pbr_upscale.py -- --manifest Tools\pbr_target_manifest.json --sample-test Saved/AutoPbrTest
  "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --python Tools\auto_pbr_upscale.py -- --manifest Tools\pbr_target_manifest.json --input-dir Saved/AutoPbrInput --output-dir Saved/AutoPbrOutput
"""

from __future__ import annotations

import argparse
import json
import math
import os
import sys
import time
from typing import Any

import bpy
import numpy as np


SUPPORTED_EXTS = (".png", ".tga", ".dds", ".bmp")


def resolve_project_root() -> str:
    return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def parse_args() -> argparse.Namespace:
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []

    project_root = resolve_project_root()
    parser = argparse.ArgumentParser(
        description="UEZEST Auto-PBR 2K/4K Upscaler & Normal/ORM Generator (Blender bpy + numpy)"
    )
    parser.add_argument(
        "--manifest",
        default=os.path.join(project_root, "Tools", "pbr_target_manifest.json"),
        help="Path to pbr_target_manifest.json",
    )
    parser.add_argument(
        "--input-dir",
        default=os.path.join(project_root, "Saved", "AutoPbrInput"),
        help="Input directory containing source PNG/TGA/DDS/BMP textures (default: Saved/AutoPbrInput)",
    )
    parser.add_argument(
        "--output-dir",
        default=os.path.join(project_root, "Saved", "AutoPbrOutput"),
        help="Output directory for _BC.png, _N.png, _ORM.png (default: Saved/AutoPbrOutput)",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Validate manifest caps, presets, and input discovery without writing textures",
    )
    parser.add_argument(
        "--sample-test",
        default=None,
        metavar="OUTPUT_DIR",
        help="Generate synthetic test textures, run full 2K _BC/_N/_ORM pipeline, and validate outputs",
    )
    parser.add_argument("--category", default=None, help="Filter targets by category preset")
    parser.add_argument("--stem", default=None, help="Filter targets by exact stem")
    parser.add_argument("--limit", type=int, default=0, help="Process at most N targets (0 = all)")
    parser.add_argument("--overwrite", action="store_true", help="Overwrite existing output PNGs")
    return parser.parse_args(argv)


def load_and_validate_manifest(manifest_path: str) -> dict[str, Any]:
    with open(manifest_path, "r", encoding="utf-8") as f:
        manifest = json.load(f)

    caps = manifest.get("caps", {})
    max_world = int(caps.get("max_world_textures", 64))
    max_hero = int(caps.get("max_hero_textures", 48))
    default_max = int(caps.get("default_max_size", 2048))
    boss_max = int(caps.get("boss_max_size", 4096))
    max_4k_boss = int(caps.get("max_4k_boss_textures", 4))

    presets = manifest.get("presets", {})
    required_presets = {
        "road_wet",
        "stone",
        "grass",
        "wood",
        "fabric",
        "leather",
        "metal",
        "face_skin",
        "hair",
        "weapon",
        "boss",
    }
    missing_presets = sorted(required_presets - set(presets.keys()))
    if missing_presets:
        raise ValueError(f"Manifest missing required category presets: {missing_presets}")

    targets = manifest.get("targets", {})
    world_targets = targets.get("world", [])
    hero_targets = targets.get("hero", [])

    if len(world_targets) > max_world:
        raise ValueError(f"World texture count {len(world_targets)} exceeds cap {max_world}")
    if len(hero_targets) > max_hero:
        raise ValueError(f"Hero texture count {len(hero_targets)} exceeds cap {max_hero}")

    seen_stems: set[str] = set()
    count_4k = 0
    for group_name, entries in (("world", world_targets), ("hero", hero_targets)):
        for entry in entries:
            stem = str(entry.get("stem", "")).strip()
            cat = str(entry.get("category", "")).strip()
            max_size = int(entry.get("max_size", default_max))
            if not stem:
                raise ValueError(f"Empty stem in {group_name} targets")
            if stem.lower() in seen_stems:
                raise ValueError(f"Duplicate stem in manifest: {stem}")
            seen_stems.add(stem.lower())
            if cat not in presets:
                raise ValueError(f"Target {stem} references unknown preset category '{cat}'")
            if max_size > boss_max or (cat != "boss" and max_size > default_max):
                raise ValueError(
                    f"Target {stem} ({cat}) max_size={max_size} exceeds allowed cap "
                    f"(default={default_max}, boss={boss_max})"
                )
            if max_size > default_max:
                count_4k += 1

    if count_4k > max_4k_boss:
        raise ValueError(f"4K boss texture count {count_4k} exceeds cap {max_4k_boss}")

    return manifest


def load_image_top_down_rgba(filepath: str) -> tuple[np.ndarray, bool]:
    """
    Load PNG/TGA/DDS/BMP via bpy.data.images.load and return:
      (top_down float32 array shape (H, W, 4) in [0, 1], has_meaningful_alpha)
    Blender stores pixels bottom-to-top, so we flip vertically on load.
    """
    img = bpy.data.images.load(filepath, check_existing=False)
    try:
        w, h = int(img.size[0]), int(img.size[1])
        if w <= 0 or h <= 0:
            raise ValueError(f"Invalid image dimensions ({w}x{h}) for {filepath}")
        buf = np.empty(w * h * 4, dtype=np.float32)
        img.pixels.foreach_get(buf)
        rgba_bottom_up = buf.reshape((h, w, 4))
        rgba_top_down = np.flipud(rgba_bottom_up).copy()
        rgba_top_down = np.clip(rgba_top_down, 0.0, 1.0)
        has_alpha = bool(np.any(rgba_top_down[..., 3] < 0.996))
        return rgba_top_down, has_alpha
    finally:
        bpy.data.images.remove(img, do_unlink=True)


def save_image_top_down(
    filepath: str,
    rgba_top_down: np.ndarray,
    colorspace: str,
    keep_alpha: bool,
) -> None:
    """
    Save top-down float32 (H, W, 3|4) array to PNG via bpy.data.images.new + .save().
    Uses .save() (raw image buffer, bypassing AgX/Filmic scene view transforms).
    """
    os.makedirs(os.path.dirname(os.path.abspath(filepath)), exist_ok=True)
    h, w = int(rgba_top_down.shape[0]), int(rgba_top_down.shape[1])

    if rgba_top_down.shape[2] == 3:
        rgba = np.ones((h, w, 4), dtype=np.float32)
        rgba[..., :3] = rgba_top_down
    else:
        rgba = rgba_top_down

    # Quantize cleanly to 8-bit grid in [0, 1] so Blender PNG output is deterministic
    rgba_q = np.clip(np.rint(rgba * 255.0), 0.0, 255.0).astype(np.float32) / 255.0
    if not keep_alpha:
        rgba_q[..., 3] = 1.0

    rgba_bottom_up = np.ascontiguousarray(np.flipud(rgba_q))

    img = bpy.data.images.new(
        name=f"AutoPBR_{os.path.basename(filepath)}",
        width=w,
        height=h,
        alpha=keep_alpha,
        float_buffer=False,
    )
    try:
        img.colorspace_settings.name = colorspace
        img.pixels.foreach_set(rgba_bottom_up.ravel())
        img.filepath_raw = filepath
        img.file_format = "PNG"
        img.save()
    finally:
        bpy.data.images.remove(img, do_unlink=True)


def _lanczos3_weights(src_len: int, dst_len: int, tileable: bool) -> tuple[np.ndarray, np.ndarray]:
    """Compute separable 1D Lanczos-3 (a=3) sample indices and normalized weights."""
    a = 3
    scale = src_len / float(dst_len)
    # Match pixel centers cleanly
    centers = (np.arange(dst_len, dtype=np.float64) + 0.5) * scale - 0.5
    base = np.floor(centers).astype(np.int64)
    offsets = np.arange(-a + 1, a + 1, dtype=np.int64)  # 6 taps: -2..3
    raw_idx = base[:, None] + offsets[None, :]
    dist = centers[:, None] - raw_idx.astype(np.float64)

    # Support downscaling gracefully if src_len > dst_len
    filter_scale = 1.0 if scale <= 1.0 else (1.0 / scale)
    x = dist * filter_scale

    # sinc(x) * sinc(x/a)
    px = np.pi * x
    px_a = px / float(a)
    with np.errstate(divide="ignore", invalid="ignore"):
        sinc_x = np.where(np.abs(x) < 1e-8, 1.0, np.sin(px) / px)
        sinc_xa = np.where(np.abs(x) < 1e-8, 1.0, np.sin(px_a) / px_a)
    w = np.where(np.abs(x) < float(a), sinc_x * sinc_xa, 0.0)
    w_sum = w.sum(axis=1, keepdims=True)
    w = np.where(w_sum != 0.0, w / w_sum, 1.0 / len(offsets))

    if tileable:
        idx = np.mod(raw_idx, src_len)
    else:
        idx = np.clip(raw_idx, 0, src_len - 1)
    return idx.astype(np.int64), w.astype(np.float32)


def _bilinear_bounds_1d(src: np.ndarray, dst_len: int, axis: int, tileable: bool) -> tuple[np.ndarray, np.ndarray]:
    """Return local min/max from the 2 nearest taps along `axis` to suppress Lanczos ringing."""
    src_len = src.shape[axis]
    scale = src_len / float(dst_len)
    centers = (np.arange(dst_len, dtype=np.float64) + 0.5) * scale - 0.5
    i0 = np.floor(centers).astype(np.int64)
    i1 = i0 + 1
    if tileable:
        i0 = np.mod(i0, src_len)
        i1 = np.mod(i1, src_len)
    else:
        i0 = np.clip(i0, 0, src_len - 1)
        i1 = np.clip(i1, 0, src_len - 1)
    a0 = np.take(src, i0, axis=axis)
    a1 = np.take(src, i1, axis=axis)
    return np.minimum(a0, a1), np.maximum(a0, a1)


def resize_lanczos3_edge_preserving(
    rgba: np.ndarray,
    target_w: int,
    target_h: int,
    tileable: bool = False,
) -> np.ndarray:
    """
    Chunked separable Lanczos-3 resize with local min/max anti-ringing clamp
    to preserve crisp edges and original RAN color palette & alpha.
    """
    src_h, src_w, _ = rgba.shape
    if src_w == target_w and src_h == target_h:
        return rgba.copy()

    # Horizontal pass (src_h, src_w, 4) -> (src_h, target_w, 4)
    idx_x, w_x = _lanczos3_weights(src_w, target_w, tileable=tileable)
    horiz = np.empty((src_h, target_w, 4), dtype=np.float32)
    h_min = np.empty((src_h, target_w, 4), dtype=np.float32)
    h_max = np.empty((src_h, target_w, 4), dtype=np.float32)

    chunk = 256
    for y0 in range(0, src_h, chunk):
        y1 = min(y0 + chunk, src_h)
        sl = rgba[y0:y1, :, :]  # (c, src_w, 4)
        gathered = sl[:, idx_x, :]  # (c, target_w, 6, 4)
        out_x = np.sum(gathered * w_x[None, :, :, None], axis=2)
        lo_x, hi_x = _bilinear_bounds_1d(sl, target_w, axis=1, tileable=tileable)
        # Allow tiny 3% overshoot for crispness without ringing halos
        margin_x = 0.03 * (hi_x - lo_x)
        horiz[y0:y1] = np.clip(out_x, np.maximum(0.0, lo_x - margin_x), np.minimum(1.0, hi_x + margin_x))
        h_min[y0:y1] = lo_x
        h_max[y0:y1] = hi_x

    # Vertical pass (src_h, target_w, 4) -> (target_h, target_w, 4)
    idx_y, w_y = _lanczos3_weights(src_h, target_h, tileable=tileable)
    out = np.empty((target_h, target_w, 4), dtype=np.float32)

    for y0 in range(0, target_h, chunk):
        y1 = min(y0 + chunk, target_h)
        iy = idx_y[y0:y1]  # (c, 6)
        wy = w_y[y0:y1]    # (c, 6)
        gathered = horiz[iy, :, :]  # (c, 6, target_w, 4)
        out_y = np.sum(gathered * wy[:, :, None, None], axis=1)

        scale_y = src_h / float(target_h)
        centers = (np.arange(y0, y1, dtype=np.float64) + 0.5) * scale_y - 0.5
        b0 = np.floor(centers).astype(np.int64)
        b1 = b0 + 1
        if tileable:
            b0 = np.mod(b0, src_h)
            b1 = np.mod(b1, src_h)
        else:
            b0 = np.clip(b0, 0, src_h - 1)
            b1 = np.clip(b1, 0, src_h - 1)
        lo_y = np.minimum(h_min[b0], h_min[b1])
        hi_y = np.maximum(h_max[b0], h_max[b1])
        margin_y = 0.03 * (hi_y - lo_y)
        out[y0:y1] = np.clip(out_y, np.maximum(0.0, lo_y - margin_y), np.minimum(1.0, hi_y + margin_y))

    return np.clip(out, 0.0, 1.0)


def _pad_2d(arr: np.ndarray, pad: int, tileable: bool) -> np.ndarray:
    mode = "wrap" if tileable else "edge"
    return np.pad(arr, ((pad, pad), (pad, pad)), mode=mode)


def _gaussian_blur_5x5(gray: np.ndarray, tileable: bool) -> np.ndarray:
    """Separable 5-tap binomial Gaussian blur [1, 4, 6, 4, 1] / 16."""
    k = np.array([1.0, 4.0, 6.0, 4.0, 1.0], dtype=np.float32) / 16.0
    p = _pad_2d(gray, 2, tileable=tileable)
    # Horizontal
    hx = (
        k[0] * p[:, 0:-4]
        + k[1] * p[:, 1:-3]
        + k[2] * p[:, 2:-2]
        + k[3] * p[:, 3:-1]
        + k[4] * p[:, 4:]
    )
    # Vertical
    vy = (
        k[0] * hx[0:-4, :]
        + k[1] * hx[1:-3, :]
        + k[2] * hx[2:-2, :]
        + k[3] * hx[3:-1, :]
        + k[4] * hx[4:, :]
    )
    return vy


def _gaussian_blur_wide(gray: np.ndarray, tileable: bool, passes: int = 3) -> np.ndarray:
    out = gray
    for _ in range(passes):
        out = _gaussian_blur_5x5(out, tileable=tileable)
    return out


def compute_luminance(rgb: np.ndarray) -> np.ndarray:
    return (0.2126 * rgb[..., 0] + 0.7152 * rgb[..., 1] + 0.0722 * rgb[..., 2]).astype(np.float32)


def apply_luminance_unsharp_mask(
    rgba: np.ndarray,
    amount: float,
    tileable: bool,
) -> np.ndarray:
    """
    Edge-preserving subtle unsharp mask operating on luminance only so the original
    RAN hue and color palette are strictly preserved (zero color shift).
    """
    if amount <= 0.0:
        return rgba.copy()

    out = rgba.copy()
    rgb = out[..., :3]
    luma = compute_luminance(rgb)
    blur = _gaussian_blur_5x5(luma, tileable=tileable)
    detail = luma - blur

    # Suppress noise amplification on ultra-flat regions (thresholded soft mask)
    abs_d = np.abs(detail)
    edge_weight = np.clip((abs_d - 0.004) / 0.025, 0.0, 1.0)
    delta = detail * (amount * edge_weight)

    # Apply luminance delta proportionally to preserve chromaticity
    scale = np.where(luma > 1e-4, (luma + delta) / np.maximum(luma, 1e-4), 1.0)
    scale = np.clip(scale, 0.80, 1.25)
    out[..., :3] = np.clip(rgb * scale[..., None], 0.0, 1.0)
    return out


def _sobel_gradients(gray: np.ndarray, tileable: bool) -> tuple[np.ndarray, np.ndarray]:
    """
    Return (dx, dy_down) on a top-down 2D image using 3x3 Sobel kernel.
      dx > 0 means right pixel is brighter/higher than left pixel.
      dy_down > 0 means bottom pixel is brighter/higher than top pixel.
    """
    p = _pad_2d(gray, 1, tileable=tileable)
    tl, tc, tr = p[0:-2, 0:-2], p[0:-2, 1:-1], p[0:-2, 2:]
    ml, _mc, mr = p[1:-1, 0:-2], p[1:-1, 1:-1], p[1:-1, 2:]
    bl, bc, br = p[2:, 0:-2], p[2:, 1:-1], p[2:, 2:]

    dx = ((tr + 2.0 * mr + br) - (tl + 2.0 * ml + bl)) * (1.0 / 8.0)
    dy_down = ((bl + 2.0 * bc + br) - (tl + 2.0 * tc + tr)) * (1.0 / 8.0)
    return dx.astype(np.float32), dy_down.astype(np.float32)


def compute_directx_normal_map(
    bc_rgb: np.ndarray,
    normal_strength: float,
    tileable: bool,
) -> np.ndarray:
    """
    Compute tangent-space DirectX (-Y) normal map from BaseColor luminance:
      - Resolution-aware multi-scale Sobel (1x fine + 4x mid + 16x macro) so 2K/4K
        upscaled textures retain strong, natural bevels without single-pixel noise.
      - DirectX -Y convention:
          nx = -dx * strength
          ny = -dy_down * strength   (OpenGL +Y green channel inverted for UE5 DirectX -Y)
          nz = 1.0
      - Flat surface (dx=0, dy=0) encodes to exact (128, 128, 255).
    """
    h, w, _ = bc_rgb.shape
    luma = compute_luminance(bc_rgb)
    res_scale = max(1.0, max(h, w) / 512.0)

    dx_fine, dy_fine = _sobel_gradients(luma, tileable=tileable)
    dx_fine *= res_scale
    dy_fine *= res_scale

    if min(h, w) >= 64:
        luma_mid = _downsample_mean_2d(luma, 4)
        dx_m, dy_m = _sobel_gradients(luma_mid, tileable=tileable)
        dx_mid = _upsample_bilinear_2d(dx_m, h, w, tileable=tileable) * (res_scale * 0.65)
        dy_mid = _upsample_bilinear_2d(dy_m, h, w, tileable=tileable) * (res_scale * 0.65)

        luma_macro = _downsample_mean_2d(luma, 16)
        dx_M, dy_M = _sobel_gradients(luma_macro, tileable=tileable)
        dx_macro = _upsample_bilinear_2d(dx_M, h, w, tileable=tileable) * (res_scale * 0.45)
        dy_macro = _upsample_bilinear_2d(dy_M, h, w, tileable=tileable) * (res_scale * 0.45)

        dx = 0.40 * dx_fine + 0.40 * dx_mid + 0.20 * dx_macro
        dy_down = 0.40 * dy_fine + 0.40 * dy_mid + 0.20 * dy_macro
    else:
        dx = dx_fine
        dy_down = dy_fine

    gain = float(normal_strength) * 1.8
    nx = -dx * gain
    ny = -dy_down * gain  # DirectX -Y green inversion
    nz = np.ones_like(nx, dtype=np.float32)

    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz)
    nx *= inv_len
    ny *= inv_len
    nz *= inv_len

    normal_rgb = np.empty(bc_rgb.shape, dtype=np.float32)
    normal_rgb[..., 0] = np.clip(nx * 0.5 + 0.5, 0.0, 1.0)
    normal_rgb[..., 1] = np.clip(ny * 0.5 + 0.5, 0.0, 1.0)
    normal_rgb[..., 2] = np.clip(nz * 0.5 + 0.5, 0.0, 1.0)
    return normal_rgb


def _downsample_mean_2d(arr: np.ndarray, factor: int) -> np.ndarray:
    """Fast area-average downsample by integer factor (crops remainder cleanly if needed)."""
    h, w = arr.shape
    h_c = (h // factor) * factor
    w_c = (w // factor) * factor
    if h_c == 0 or w_c == 0:
        return arr.copy()
    sub = arr[:h_c, :w_c]
    return sub.reshape(h_c // factor, factor, w_c // factor, factor).mean(axis=(1, 3)).astype(np.float32)


def _upsample_bilinear_2d(arr: np.ndarray, target_h: int, target_w: int, tileable: bool) -> np.ndarray:
    """Fast pure-numpy bilinear upsample for 2D scalar fields (AO/macro masks)."""
    src_h, src_w = arr.shape
    if src_h == target_h and src_w == target_w:
        return arr.copy()
    x_pos = (np.arange(target_w, dtype=np.float32) + 0.5) * (src_w / float(target_w)) - 0.5
    y_pos = (np.arange(target_h, dtype=np.float32) + 0.5) * (src_h / float(target_h)) - 0.5

    x0 = np.floor(x_pos).astype(np.int64)
    y0 = np.floor(y_pos).astype(np.int64)
    fx = (x_pos - x0.astype(np.float32))[None, :]
    fy = (y_pos - y0.astype(np.float32))[:, None]

    if tileable:
        x1 = np.mod(x0 + 1, src_w)
        x0 = np.mod(x0, src_w)
        y1 = np.mod(y0 + 1, src_h)
        y0 = np.mod(y0, src_h)
    else:
        x1 = np.clip(x0 + 1, 0, src_w - 1)
        x0 = np.clip(x0, 0, src_w - 1)
        y1 = np.clip(y0 + 1, 0, src_h - 1)
        y0 = np.clip(y0, 0, src_h - 1)

    top = arr[y0[:, None], x0[None, :]] * (1.0 - fx) + arr[y0[:, None], x1[None, :]] * fx
    bot = arr[y1[:, None], x0[None, :]] * (1.0 - fx) + arr[y1[:, None], x1[None, :]] * fx
    return (top * (1.0 - fy) + bot * fy).astype(np.float32)


def compute_orm_map(
    bc_rgb: np.ndarray,
    preset: dict[str, Any],
    tileable: bool,
) -> np.ndarray:
    """
    Compute packed _ORM texture:
      R = Ambient Occlusion (AO)
      G = Roughness
      B = Metallic
    """
    h, w, _ = bc_rgb.shape
    luma = compute_luminance(bc_rgb)

    # Multi-scale local mean (mid-scale 4x + macro-scale 16x) so 2K/4K textures get true crevice AO
    ds_mid = _gaussian_blur_wide(_downsample_mean_2d(luma, 4), tileable=tileable, passes=2)
    ds_macro = _gaussian_blur_wide(_downsample_mean_2d(luma, 16), tileable=tileable, passes=3)
    mean_mid = _upsample_bilinear_2d(ds_mid, h, w, tileable=tileable)
    mean_macro = _upsample_bilinear_2d(ds_macro, h, w, tileable=tileable)
    local_mean = 0.55 * mean_mid + 0.45 * mean_macro

    fine_blur = _gaussian_blur_5x5(luma, tileable=tileable)
    detail_energy = np.clip(np.abs(luma - fine_blur) * 12.0, 0.0, 1.0)

    # R = AO: crevices darker than multi-scale neighborhood receive occlusion within [ao_min, 1.0]
    ao_min = float(preset.get("ao_min", 0.5))
    ao_strength = float(preset.get("ao_strength", 0.5))
    crevice = np.clip((local_mean - luma) * 5.0, 0.0, 1.0)
    ao = 1.0 - ao_strength * crevice
    ao = np.clip(ao, ao_min, 1.0)

    # G = Roughness: base +/- range driven by worn brights & crevice roughness
    r_base = float(preset.get("roughness_base", 0.5))
    r_range = float(preset.get("roughness_range", 0.2))
    # Brighter / smoother regions slightly lower roughness; crevices & micro-detail slightly rougher
    roughness = r_base + r_range * (0.35 * (0.5 - luma) + 0.40 * detail_energy + 0.25 * crevice)
    roughness = np.clip(roughness, 0.04, 0.98)

    # B = Metallic: driven by preset metallic_base + low-saturation specular highlight cue
    m_base = float(preset.get("metallic_base", 0.0))
    m_thresh = float(preset.get("metallic_threshold", 1.0))
    if m_base <= 0.001:
        metallic = np.zeros_like(luma, dtype=np.float32)
    else:
        max_c = np.max(bc_rgb, axis=-1)
        min_c = np.min(bc_rgb, axis=-1)
        sat = np.where(max_c > 1e-4, (max_c - min_c) / np.maximum(max_c, 1e-4), 0.0)
        # Neutral/metallic trims & specular metal highlights score higher
        metal_cue = np.clip((luma * 0.7 + (1.0 - sat) * 0.3 - (m_thresh - 0.3)) * 2.5, 0.0, 1.0)
        metallic = np.clip(m_base * (0.35 + 0.65 * metal_cue), 0.0, 1.0)

    orm = np.empty(bc_rgb.shape, dtype=np.float32)
    orm[..., 0] = ao
    orm[..., 1] = roughness
    orm[..., 2] = metallic
    return orm


def compute_target_dimensions(src_w: int, src_h: int, max_size: int) -> tuple[int, int]:
    """Scale preserving aspect ratio up/down so longest side == min(max_size, target), clamped to max_size."""
    long_side = max(src_w, src_h)
    if long_side <= 0:
        return max_size, max_size
    if src_w == src_h:
        return max_size, max_size
    scale = max_size / float(long_side)
    dst_w = max(4, int(round(src_w * scale)))
    dst_h = max(4, int(round(src_h * scale)))
    return min(dst_w, max_size), min(dst_h, max_size)


def process_texture_array(
    src_rgba: np.ndarray,
    has_alpha: bool,
    preset: dict[str, Any],
    max_size: int,
    tileable_override: bool | None = None,
) -> tuple[np.ndarray, np.ndarray, np.ndarray, bool]:
    src_h, src_w, _ = src_rgba.shape
    tileable = bool(preset.get("tileable", False)) if tileable_override is None else tileable_override
    dst_w, dst_h = compute_target_dimensions(src_w, src_h, max_size=max_size)

    upscaled = resize_lanczos3_edge_preserving(src_rgba, dst_w, dst_h, tileable=tileable)
    bc_rgba = apply_luminance_unsharp_mask(
        upscaled,
        amount=float(preset.get("sharpen_amount", 0.25)),
        tileable=tileable,
    )
    normal_rgb = compute_directx_normal_map(
        bc_rgba[..., :3],
        normal_strength=float(preset.get("normal_strength", 2.0)),
        tileable=tileable,
    )
    orm_rgb = compute_orm_map(bc_rgba[..., :3], preset=preset, tileable=tileable)
    return bc_rgba, normal_rgb, orm_rgb, has_alpha


def discover_input_files(input_dir: str) -> dict[str, str]:
    """Index supported PNG/TGA/DDS/BMP files under input_dir by lowercase stem."""
    found: dict[str, str] = {}
    if not os.path.isdir(input_dir):
        return found
    for root, _dirs, files in os.walk(input_dir):
        for fname in sorted(files):
            stem, ext = os.path.splitext(fname)
            if ext.lower() in SUPPORTED_EXTS:
                key = stem.lower()
                if key not in found:
                    found[key] = os.path.join(root, fname)
    return found


def collect_target_entries(manifest: dict[str, Any], args: argparse.Namespace) -> list[dict[str, Any]]:
    targets = manifest.get("targets", {})
    default_max = int(manifest.get("caps", {}).get("default_max_size", 2048))
    combined: list[dict[str, Any]] = []
    for group_name in ("world", "hero"):
        for item in targets.get(group_name, []):
            entry = dict(item)
            entry["group"] = group_name
            entry.setdefault("max_size", default_max)
            combined.append(entry)

    if args.category:
        cat_filter = args.category.strip().lower()
        combined = [e for e in combined if str(e.get("category", "")).lower() == cat_filter]
    if args.stem:
        stem_filter = args.stem.strip().lower()
        combined = [e for e in combined if str(e.get("stem", "")).lower() == stem_filter]
    if args.limit and args.limit > 0:
        combined = combined[: args.limit]
    return combined


def generate_synthetic_sample(category: str, size: int = 512) -> np.ndarray:
    """Create a deterministic synthetic 512x512 RGBA texture with clear beveled/groove structure."""
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    u = xx / float(size)
    v = yy / float(size)
    rgba = np.ones((size, size, 4), dtype=np.float32)

    if category == "road_wet":
        base = 0.22 + 0.05 * np.sin(u * 40.0) * np.cos(v * 40.0)
        # Raised stone curb strip near center-left
        bump = np.exp(-(((u - 0.5) ** 2 + (v - 0.5) ** 2) / 0.015)) * 0.25
        rgba[..., 0] = np.clip(base + bump, 0.0, 1.0)
        rgba[..., 1] = np.clip(base + bump + 0.01, 0.0, 1.0)
        rgba[..., 2] = np.clip(base + bump + 0.03, 0.0, 1.0)
    elif category == "stone":
        # Classic mortar grid + raised stone tiles
        gx = np.abs(np.sin(u * math.pi * 4.0))
        gy = np.abs(np.sin(v * math.pi * 4.0))
        tile = np.clip(np.minimum(gx, gy) * 3.0, 0.0, 1.0)
        rgba[..., 0] = 0.35 + 0.32 * tile
        rgba[..., 1] = 0.33 + 0.30 * tile
        rgba[..., 2] = 0.30 + 0.27 * tile
    elif category == "weapon":
        # Metallic blade gradient + edge bevel
        blade = np.clip(1.0 - np.abs(u - 0.5) * 4.0, 0.0, 1.0)
        rgba[..., 0] = 0.28 + 0.56 * blade
        rgba[..., 1] = 0.30 + 0.56 * blade
        rgba[..., 2] = 0.35 + 0.58 * blade
    elif category == "face_skin":
        # Soft warm skin tone with subtle alpha test off
        shade = 0.72 + 0.12 * np.exp(-(((u - 0.5) ** 2 + (v - 0.45) ** 2) / 0.08))
        rgba[..., 0] = np.clip(shade * 0.96, 0.0, 1.0)
        rgba[..., 1] = np.clip(shade * 0.78, 0.0, 1.0)
        rgba[..., 2] = np.clip(shade * 0.68, 0.0, 1.0)
    else:
        checker = (((xx // 32) + (yy // 32)) % 2).astype(np.float32)
        rgba[..., 0] = 0.30 + 0.40 * checker
        rgba[..., 1] = 0.25 + 0.35 * checker
        rgba[..., 2] = 0.40 + 0.30 * (1.0 - checker)

    return rgba


def verify_sample_outputs(out_dir: str, presets: dict[str, Any]) -> None:
    """Verify DirectX -Y orientation, flat normal (128, 128, 255), 2K resolution, and ORM channels."""
    # 1. Exact mathematical test on a synthetic raised bump for DirectX -Y & flat normal
    test_sz = 128
    yy, xx = np.mgrid[0:test_sz, 0:test_sz].astype(np.float32)
    u = xx / float(test_sz)
    v = yy / float(test_sz)
    # Raised bright circular bump in center, completely flat corners
    bump = np.clip(1.0 - np.sqrt((u - 0.5) ** 2 + (v - 0.5) ** 2) * 5.0, 0.0, 1.0)
    bump_rgb = np.repeat(bump[..., None], 3, axis=2)
    n_test = compute_directx_normal_map(bump_rgb, normal_strength=2.5, tileable=False)

    flat_px = np.rint(n_test[4, 4] * 255.0).astype(np.int32)
    if not np.array_equal(flat_px, np.array([128, 128, 255], dtype=np.int32)):
        raise AssertionError(f"Expected neutral flat normal (128, 128, 255), got {flat_px.tolist()}")

    # On a raised bump, top rim (v ~ 0.36, row ~ 46) faces UP -> DirectX -Y green < 128;
    # bottom rim (v ~ 0.64, row ~ 82) faces DOWN -> DirectX -Y green > 128.
    top_g = float(n_test[46, 64, 1] * 255.0)
    bot_g = float(n_test[82, 64, 1] * 255.0)
    if not (top_g < 120.0 and bot_g > 136.0):
        raise AssertionError(f"DirectX -Y normal check failed: top_G={top_g:.1f}, bot_G={bot_g:.1f}")
    print(f"[CHECK OK] DirectX -Y Normal math: flat={flat_px.tolist()} top_G={top_g:.1f} (<128) bot_G={bot_g:.1f} (>128)")

    # 2. Sample 2K pipeline outputs on representative manifest items
    sample_specs = [
        ("road_wet", "T_asphalt01", 2048),
        ("stone", "T_stonefloor01", 2048),
        ("weapon", "T_gt_sword", 2048),
        ("face_skin", "TEX_T_m_newface00", 2048),
    ]
    for category, stem, target_size in sample_specs:
        src = generate_synthetic_sample(category, size=512)
        src_path = os.path.join(out_dir, "_sample_inputs", f"{stem}.png")
        save_image_top_down(src_path, src, colorspace="sRGB", keep_alpha=False)

        loaded, has_alpha = load_image_top_down_rgba(src_path)
        bc_rgba, n_rgb, orm_rgb, keep_a = process_texture_array(
            loaded, has_alpha=has_alpha, preset=presets[category], max_size=target_size
        )

        cat_dir = os.path.join(out_dir, category)
        p_bc = os.path.join(cat_dir, f"{stem}_BC.png")
        p_n = os.path.join(cat_dir, f"{stem}_N.png")
        p_orm = os.path.join(cat_dir, f"{stem}_ORM.png")

        save_image_top_down(p_bc, bc_rgba, colorspace="sRGB", keep_alpha=keep_a)
        save_image_top_down(p_n, n_rgb, colorspace="Non-Color", keep_alpha=False)
        save_image_top_down(p_orm, orm_rgb, colorspace="Non-Color", keep_alpha=False)

        # Reload via bpy.data.images.load to verify disk artifacts
        for label, path in (("BC", p_bc), ("N", p_n), ("ORM", p_orm)):
            arr, _ = load_image_top_down_rgba(path)
            h, w, _ = arr.shape
            if (w, h) != (target_size, target_size):
                raise AssertionError(f"{path} expected {target_size}x{target_size}, got {w}x{h}")
            if label == "N":
                z_mean = float(np.mean(arr[..., 2]) * 255.0)
                if z_mean < 200.0:
                    raise AssertionError(f"{path} abnormal Z mean {z_mean:.1f}")
            if label == "ORM":
                ao_m = float(np.mean(arr[..., 0]))
                r_m = float(np.mean(arr[..., 1]))
                m_m = float(np.mean(arr[..., 2]))
                print(
                    f"[SAMPLE OK] {category}/{stem}: {w}x{h} | "
                    f"ORM_mean=(AO={ao_m:.2f}, R={r_m:.2f}, M={m_m:.2f}) | "
                    f"files=({os.path.basename(p_bc)}, {os.path.basename(p_n)}, {os.path.basename(p_orm)})"
                )


def main() -> int:
    args = parse_args()
    project_root = resolve_project_root()
    content_dir = os.path.abspath(os.path.join(project_root, "Content"))

    manifest_path = os.path.abspath(args.manifest)
    manifest = load_and_validate_manifest(manifest_path)

    caps = manifest["caps"]
    presets = manifest["presets"]
    world_list = manifest["targets"]["world"]
    hero_list = manifest["targets"]["hero"]
    entries = collect_target_entries(manifest, args)
    count_4k = sum(1 for e in world_list + hero_list if int(e.get("max_size", 2048)) > 2048)

    print(
        f"[MANIFEST OK] world={len(world_list)}/{caps['max_world_textures']} "
        f"hero={len(hero_list)}/{caps['max_hero_textures']} "
        f"4k_boss={count_4k}/{caps['max_4k_boss_textures']} "
        f"filtered_entries={len(entries)}"
    )

    if args.dry_run:
        input_index = discover_input_files(os.path.abspath(args.input_dir))
        matched = sum(1 for e in entries if e["stem"].lower() in input_index)
        print(
            f"[DRY-RUN OK] input_dir={os.path.abspath(args.input_dir)} "
            f"discovered_inputs={len(input_index)} matched_manifest_targets={matched}/{len(entries)} "
            f"output_dir={os.path.abspath(args.output_dir)}"
        )
        return 0

    if args.sample_test is not None:
        sample_dir = os.path.abspath(args.sample_test)
        if os.path.commonpath([sample_dir, content_dir]) == content_dir:
            raise ValueError(f"Refusing to write sample-test outputs inside Content/: {sample_dir}")
        t0 = time.time()
        verify_sample_outputs(sample_dir, presets=presets)
        print(f"AUTO_PBR_SAMPLE_TEST_OK elapsed={time.time() - t0:.2f}s out={sample_dir}")
        return 0

    input_dir = os.path.abspath(args.input_dir)
    output_dir = os.path.abspath(args.output_dir)
    if os.path.commonpath([output_dir, content_dir]) == content_dir:
        raise ValueError(f"Refusing to write AutoPBR outputs inside Content/: {output_dir}")

    input_index = discover_input_files(input_dir)
    if not input_index:
        print(f"[AUTO-PBR WARN] No PNG/TGA/DDS/BMP inputs found in {input_dir}; 0 textures processed.")
        return 0

    processed = 0
    skipped_missing = 0
    skipped_existing = 0
    t_start = time.time()

    for entry in entries:
        stem = entry["stem"]
        cat = entry["category"]
        max_size = int(entry.get("max_size", caps.get("default_max_size", 2048)))
        preset = presets[cat]
        src_path = input_index.get(stem.lower())
        if not src_path:
            skipped_missing += 1
            continue

        cat_dir = os.path.join(output_dir, cat)
        p_bc = os.path.join(cat_dir, f"{stem}_BC.png")
        p_n = os.path.join(cat_dir, f"{stem}_N.png")
        p_orm = os.path.join(cat_dir, f"{stem}_ORM.png")

        if (not args.overwrite) and all(os.path.isfile(p) for p in (p_bc, p_n, p_orm)):
            skipped_existing += 1
            continue

        src_rgba, has_alpha = load_image_top_down_rgba(src_path)
        bc_rgba, n_rgb, orm_rgb, keep_a = process_texture_array(
            src_rgba, has_alpha=has_alpha, preset=preset, max_size=max_size
        )
        save_image_top_down(p_bc, bc_rgba, colorspace="sRGB", keep_alpha=keep_a)
        save_image_top_down(p_n, n_rgb, colorspace="Non-Color", keep_alpha=False)
        save_image_top_down(p_orm, orm_rgb, colorspace="Non-Color", keep_alpha=False)
        processed += 1
        print(f"[PROCESSED] {cat}/{stem} ({src_rgba.shape[1]}x{src_rgba.shape[0]} -> {bc_rgba.shape[1]}x{bc_rgba.shape[0]})")

    print(
        f"[AUTO-PBR OK] processed={processed} skipped_existing={skipped_existing} "
        f"skipped_missing={skipped_missing} elapsed={time.time() - t_start:.2f}s"
    )
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(f"[AUTO-PBR ERROR] {exc}", file=sys.stderr)
        sys.exit(1)
