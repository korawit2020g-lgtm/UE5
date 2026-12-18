#!/usr/bin/env python3
"""
UEZEST Milestone M1 — Missing UI Icon Atlas Converter (v4.9.4)

Reads Content/RanData/ItemIcons.tsv (and SkillIcons.tsv, optionally MapRegistry.tsv)
and checks Content/RanUI/<stem>.png (the Non-UFS PNG atlases loaded by
ARanPlayerController::LoadRanUiTexture).

For every missing atlas stem:
  1. Locates the source .dds/.png/.tga/.bmp/.jpg/.mtf under --client-dir/textures
     (read-only, prioritizing textures/gui/items_icon and textures/gui).
  2. Decrypts .mtf files using BinaryTexture203 / LegacyTexture203 / 0x0100 keys
     from --key-dir (read-only).
  3. Converts non-PNG images to RGBA PNG at Content/RanUI/<stem>.png via Blender 5.2.

Supports:
  --check             Read-only audit of referenced vs present Content/RanUI/*.png
  --bake              Convert all missing atlases into Content/RanUI/<stem>.png
  --include-minimaps  Also include missing MapRegistry.tsv MinimapTex stems
"""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile


DEFAULT_CLIENT_DIR = r"D:\Juver2010\Client_Slim_20261205"
DEFAULT_KEY_DIR = r"D:\Juver2010\Source\_Private\KeyRotation20261101"
DEFAULT_BLENDER_EXE = r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe"

IMAGE_EXTS = (".png", ".dds", ".tga", ".bmp", ".jpg", ".mtf")


def project_root() -> Path:
    return Path(__file__).resolve().parent.parent


def _is_real_png(path: Path) -> bool:
    try:
        with open(path, "rb") as f:
            return f.read(8) == b"\x89PNG\r\n\x1a\n"
    except OSError:
        return False


def load_binary_texture_203_key(key_dir: str) -> bytes:
    h_path = Path(key_dir) / "BinaryAssetKeys203.generated.h"
    if not h_path.is_file():
        return b""
    txt = h_path.read_text(encoding="utf-8", errors="ignore")
    m = re.search(r"BinaryTexture203\s*\[[^\]]+\]\s*=\s*\{([^}]+)\}", txt, re.S)
    if not m:
        return b""
    return bytes(int(x, 0) & 0xFF for x in re.findall(r"0x[0-9A-Fa-f]+", m.group(1)))


def load_legacy_texture_203_key(key_dir: str) -> bytes:
    h_path = Path(key_dir) / "LegacyTexture203.generated.h"
    if not h_path.is_file():
        return b""
    txt = h_path.read_text(encoding="utf-8", errors="ignore")
    m = re.search(r"Texture203\s*\[[^\]]+\]\s*=\s*\{([^}]+)\}", txt, re.S)
    if not m:
        return b""
    return bytes(int(x, 0) & 0xFF for x in re.findall(r"0x[0-9A-Fa-f]+", m.group(1)))


def decrypt_mtf_bytes(path: Path, ktex203: bytes, klegacy203: bytes) -> tuple[bytes, str]:
    raw = path.read_bytes()
    if len(raw) < 12:
        return raw, path.suffix.lower() or ".dds"
    ver, length, ftype = struct.unpack_from("<III", raw, 0)
    exts = [".dds", ".tga", ".bmp"]
    ext = exts[ftype] if 0 <= ftype < 3 else ".dds"
    if length <= 0 or length > len(raw) - 12:
        return raw, path.suffix.lower() or ".dds"
    pay = raw[12 : 12 + length]
    if ver == 0x4D540001 and len(ktex203) == 256:
        return bytes(((b - 0xFF) & 0xFF) ^ ktex203[i % 256] for i, b in enumerate(pay)), ext
    if ver == 0x0203 and len(klegacy203) == 256:
        return bytes(((b - 0xFF) & 0xFF) ^ klegacy203[i % 256] for i, b in enumerate(pay)), ext
    if ver == 0x0100:
        return bytes(((b + 0x04) & 0xFF) ^ 0x48 for b in pay), ext
    return pay, ext


def collect_required_atlas_stems(ran_data_dir: Path, include_minimaps: bool) -> dict[str, str]:
    """Return {lower_stem: source_label} for all image atlas stems referenced in RanData."""
    required: dict[str, str] = {}

    def _add_file_col(tsv_name: str, col_idx: int, has_header: bool) -> None:
        p = ran_data_dir / tsv_name
        if not p.is_file():
            return
        with open(p, "r", encoding="utf-8", errors="replace") as f:
            for line_no, ln in enumerate(f):
                if has_header and line_no == 0:
                    continue
                cols = ln.rstrip("\r\n").split("\t")
                if len(cols) <= col_idx:
                    continue
                raw_name = cols[col_idx].strip()
                if not raw_name:
                    continue
                base = os.path.basename(raw_name.replace("\\", "/"))
                stem, ext = os.path.splitext(base)
                # Skip non-image 3D model references (e.g. I_ISC0001.X)
                if ext.lower() == ".x":
                    continue
                st_lc = stem.lower()
                if st_lc and st_lc not in required:
                    required[st_lc] = f"{tsv_name}:{base}"

    _add_file_col("ItemIcons.tsv", 1, has_header=False)
    _add_file_col("SkillIcons.tsv", 1, has_header=False)
    if include_minimaps:
        _add_file_col("MapRegistry.tsv", 5, has_header=True)
    return required


def index_client_ui_textures(client_dir: Path) -> dict[str, Path]:
    """Scan client_dir/textures in ascending priority order so gui/items_icon wins."""
    tex_root = client_dir / "textures"
    found: dict[str, Path] = {}
    if not tex_root.is_dir():
        return found

    def _prio(p: Path) -> tuple[int, str]:
        rel = p.relative_to(tex_root).as_posix().lower()
        if rel.startswith("gui/items_icon/"):
            p_rank = 5
        elif rel.startswith("gui/skills_icon/") or rel.startswith("gui/icon_skill/"):
            p_rank = 4
        elif rel.startswith("gui/"):
            p_rank = 3
        elif rel.startswith("map/"):
            p_rank = 2
        elif rel.startswith("item/"):
            p_rank = 1
        else:
            p_rank = 0
        # Prefer uncompressed/lossless .png/.tga/.dds over .mtf when same folder
        ext_rank = {".mtf": 0, ".jpg": 1, ".bmp": 2, ".dds": 3, ".tga": 4, ".png": 5}.get(p.suffix.lower(), 0)
        return (p_rank * 10 + ext_rank, rel)

    candidates: list[Path] = []
    for root_str, _dirs, files in os.walk(tex_root):
        for fn in files:
            p = Path(root_str) / fn
            if p.suffix.lower() in IMAGE_EXTS:
                candidates.append(p)

    candidates.sort(key=_prio)
    for p in candidates:
        found[p.stem.lower()] = p
    return found


def run_blender_worker(job_path: str) -> int:
    import bpy

    job = json.loads(Path(job_path).read_text(encoding="utf-8"))
    ok = 0
    fail = 0
    scene = bpy.context.scene
    if scene and scene.render and scene.render.image_settings:
        scene.render.image_settings.file_format = "PNG"
        scene.render.image_settings.color_mode = "RGBA"

    for item in job.get("image_converts", []):
        src = item["src"]
        dst = item["dst"]
        try:
            img = bpy.data.images.load(src, check_existing=False)
            if not img.has_data:
                _ = img.pixels[0]
            img.filepath_raw = dst
            img.file_format = "PNG"
            img.save()
            bpy.data.images.remove(img)
            ok += 1
        except Exception as exc:
            fail += 1
            print(f"[UiIconBlenderWarn] Failed {src}: {exc}")

    print(f"[UiIconBlenderWorker] Converted={ok} Failed={fail}")
    return 0 if fail == 0 else 1


def audit_missing(
    client_dir: Path,
    ran_data_dir: Path,
    ran_ui_dir: Path,
    include_minimaps: bool,
) -> tuple[dict[str, str], dict[str, Path], list[str], list[str]]:
    required = collect_required_atlas_stems(ran_data_dir, include_minimaps)
    existing_pngs = (
        {p.stem.lower() for p in ran_ui_dir.iterdir() if p.is_file() and p.suffix.lower() == ".png"}
        if ran_ui_dir.is_dir()
        else set()
    )
    missing_stems = sorted(st for st in required if st not in existing_pngs)
    tex_index = index_client_ui_textures(client_dir)
    resolvable = [st for st in missing_stems if st in tex_index]
    unresolvable = [st for st in missing_stems if st not in tex_index]
    return required, tex_index, resolvable, unresolvable


def run_check(
    client_dir: Path,
    ran_data_dir: Path,
    ran_ui_dir: Path,
    include_minimaps: bool,
) -> int:
    required, tex_index, resolvable, unresolvable = audit_missing(
        client_dir, ran_data_dir, ran_ui_dir, include_minimaps
    )
    print(
        f"[UiIconsCheck] Referenced={len(required)} ExistingPNG={len(required) - len(resolvable) - len(unresolvable)} "
        f"MissingResolvable={len(resolvable)} MissingOnClientDisk={len(unresolvable)}"
    )
    for st in resolvable:
        print(f"  [MISSING -> CAN BAKE] {st} <- {tex_index[st]}")
    for st in unresolvable:
        print(f"  [MISSING ON CLIENT]   {st} ({required[st]})")
    return 0 if not resolvable else 1


def run_bake(
    client_dir: Path,
    ran_data_dir: Path,
    ran_ui_dir: Path,
    key_dir: str,
    blender_exe: Path,
    include_minimaps: bool,
) -> int:
    required, tex_index, resolvable, unresolvable = audit_missing(
        client_dir, ran_data_dir, ran_ui_dir, include_minimaps
    )
    if not resolvable:
        print(
            f"[UiIconsBake OK] All {len(required) - len(unresolvable)}/{len(required)} "
            f"resolvable UI icon atlases already exist in {ran_ui_dir}"
        )
        return 0

    ran_ui_dir.mkdir(parents=True, exist_ok=True)
    ktex203 = load_binary_texture_203_key(key_dir)
    klegacy203 = load_legacy_texture_203_key(key_dir)

    tmp_dir = Path(tempfile.mkdtemp(prefix="uezest_ui_icons_"))
    try:
        converts: list[dict[str, str]] = []
        direct_copied = 0
        for st in resolvable:
            src = tex_index[st]
            dst_png = ran_ui_dir / f"{st}.png"
            if src.suffix.lower() == ".png" and _is_real_png(src):
                shutil.copy2(src, dst_png)
                direct_copied += 1
            elif src.suffix.lower() == ".mtf":
                dec_bytes, dec_ext = decrypt_mtf_bytes(src, ktex203, klegacy203)
                dec_tmp = tmp_dir / f"{st}{dec_ext}"
                dec_tmp.write_bytes(dec_bytes)
                if dec_ext == ".png" and _is_real_png(dec_tmp):
                    shutil.copy2(dec_tmp, dst_png)
                    direct_copied += 1
                else:
                    converts.append({"src": str(dec_tmp), "dst": str(dst_png)})
            else:
                converts.append({"src": str(src), "dst": str(dst_png)})

        if converts:
            if not blender_exe.is_file():
                raise FileNotFoundError(f"Blender executable not found at {blender_exe}")
            job_path = tmp_dir / "ui_icon_job.json"
            job_path.write_text(json.dumps({"image_converts": converts}, indent=2), encoding="utf-8")
            cmd = [
                str(blender_exe),
                "--background",
                "--factory-startup",
                "--python",
                str(Path(__file__).resolve()),
                "--",
                "--blender-worker",
                str(job_path),
            ]
            print(f"[UiIconsBake] Converting {len(converts)} atlases via Blender...")
            proc = subprocess.run(cmd, check=False)
            if proc.returncode != 0:
                raise RuntimeError(f"Blender worker failed with exit code {proc.returncode}")

        still_missing = [st for st in resolvable if not (ran_ui_dir / f"{st}.png").is_file()]
        print(
            f"[UiIconsBake OK] DirectCopied={direct_copied} Converted={len(converts) - len(still_missing)} "
            f"StillMissing={len(still_missing)} UnresolvableOnClient={len(unresolvable)}"
        )
        if still_missing:
            print(f"  Failed stems: {still_missing}")
            return 1
        return 0
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


def main() -> int:
    argv = sys.argv[1:]
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]

    parser = argparse.ArgumentParser(description="UEZEST Missing UI Icon Atlas Converter")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--check", action="store_true", help="Audit missing Content/RanUI/*.png atlases")
    mode.add_argument("--bake", action="store_true", help="Convert missing atlases into Content/RanUI/*.png")
    mode.add_argument("--blender-worker", default="", help="Internal Blender worker entrypoint")
    parser.add_argument("--client-dir", default=DEFAULT_CLIENT_DIR)
    parser.add_argument("--key-dir", default=DEFAULT_KEY_DIR)
    parser.add_argument("--blender-exe", default=DEFAULT_BLENDER_EXE)
    parser.add_argument("--include-minimaps", action="store_true", help="Also check/bake MapRegistry.tsv MinimapTex")
    args, _ = parser.parse_known_args(argv)

    if args.blender_worker:
        return run_blender_worker(args.blender_worker)

    root = project_root()
    ran_data_dir = root / "Content" / "RanData"
    ran_ui_dir = root / "Content" / "RanUI"
    if args.check:
        return run_check(Path(args.client_dir), ran_data_dir, ran_ui_dir, args.include_minimaps)
    if args.bake:
        return run_bake(
            Path(args.client_dir),
            ran_data_dir,
            ran_ui_dir,
            args.key_dir,
            Path(args.blender_exe),
            args.include_minimaps,
        )
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
