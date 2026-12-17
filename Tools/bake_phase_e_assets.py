#!/usr/bin/env python3
"""
Phase E (v4.7.0) Asset Bake for UEZEST (Textures + SFX WAVs)
================================================================

1. --stage-only:
   - Reads Content/RanData/EffectEgpRegistry.tsv and Content/RanData/EffectCharRegistry.tsv
     for referenced TextureStems.
   - Scans Content/RanEffects/LevelEditTex/ for existing T_Eff_<stem>.uasset files.
   - Locates missing textures in <client-dir>/textures/{sohot,afx,effect}/ (effect wins),
     and converts .dds/.tga/.bmp/.png -> RGBA PNG via Blender 5.2 worker into
     Saved/StagePhaseE/textures/T_Eff_<lower_stem>.png.
   - Scans <client-dir>/sounds/sfx/*.wav (826 files) against Content/Audio/SFX/SFX_<stem>.uasset,
     copying PCM WAVs and transcoding IEEE float / non-PCM WAVs to PCM16 into
     Saved/StagePhaseE/sfx/SFX_<lower_stem>.wav.
   - Writes Saved/StagePhaseE/manifest.json.

2. --ue-import (run inside UnrealEditor-Cmd.exe -run=pythonscript):
   - Batch-imports all staged textures into /Game/RanEffects/LevelEditTex/T_Eff_<lower_stem>
     with sRGB=True and TEXTUREGROUP_EFFECTS, saving cleanly.
   - Batch-imports all staged WAVs into /Game/Audio/SFX/SFX_<lower_stem>, saving cleanly.

3. --cleanup:
   - Removes Saved/StagePhaseE/ and verifies zero PNG/WAV intermediates under Content/.

Note: D:\\Juver2010\\* is strictly read-only.
"""

from __future__ import annotations

import argparse
import csv
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import wave


DEFAULT_CLIENT_DIR = r"D:\Juver2010\Client_Slim_20261205"
DEFAULT_BLENDER_EXE = r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe"


def project_root() -> Path:
    return Path(__file__).resolve().parent.parent


def stage_dir_path(root: Path) -> Path:
    return root / "Saved" / "StagePhaseE"


def _collect_existing_uasset_stems(folder: Path) -> set[str]:
    if not folder.is_dir():
        return set()
    return {p.stem.lower() for p in folder.iterdir() if p.is_file() and p.suffix.lower() == ".uasset"}


def _collect_required_texture_stems(ran_data_dir: Path) -> set[str]:
    stems: set[str] = set()
    egp_tsv = ran_data_dir / "EffectEgpRegistry.tsv"
    if egp_tsv.is_file():
        with open(egp_tsv, "r", encoding="utf-8", errors="replace") as f:
            for row in csv.DictReader(f, delimiter="\t"):
                st = (row.get("TextureStem") or "").strip().lower()
                if st:
                    stems.add(st)

    effchar_tsv = ran_data_dir / "EffectCharRegistry.tsv"
    if effchar_tsv.is_file():
        with open(effchar_tsv, "r", encoding="utf-8", errors="replace") as f:
            for row in csv.DictReader(f, delimiter="\t"):
                raw = (row.get("TextureStem") or "").strip().lower()
                if not raw:
                    continue
                for part in raw.split(";"):
                    st = part.strip()
                    if st:
                        stems.add(st)
    return stems


def _sanitize_ue_stem(stem: str) -> str:
    cleaned = re.sub(r"[^A-Za-z0-9_\-]+", "_", stem).strip(".")
    return cleaned or "unnamed"


def _is_real_png(path: Path) -> bool:
    try:
        with open(path, "rb") as f:
            return f.read(8) == b"\x89PNG\r\n\x1a\n"
    except OSError:
        return False


def _scan_client_effect_textures(client_dir: Path) -> dict[str, Path]:
    found: dict[str, Path] = {}
    # Priority order: sohot < afx < effect (effect overrides)
    for sub in ("sohot", "afx", "effect"):
        d = client_dir / "textures" / sub
        if not d.is_dir():
            continue
        for p in sorted(d.iterdir(), key=lambda x: x.name.lower()):
            if p.is_file() and p.suffix.lower() in (".dds", ".tga", ".bmp", ".png"):
                found[p.stem.lower()] = p
    return found


def _stage_wav_as_pcm16(src_wav: Path, dst_wav: Path) -> str:
    data = src_wav.read_bytes()
    if len(data) < 44 or data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError(f"Not a RIFF/WAVE file: {src_wav}")

    pos = 12
    fmt_tag = None
    channels = 0
    sample_rate = 0
    bits_per_sample = 0
    pcm_data = b""

    while pos + 8 <= len(data):
        cid = data[pos : pos + 4]
        csz = struct.unpack_from("<I", data, pos + 4)[0]
        pos += 8
        chunk = data[pos : pos + csz]
        pos += csz + (csz & 1)
        if cid == b"fmt " and len(chunk) >= 16:
            fmt_tag, channels, sample_rate, _br, _ba, bits_per_sample = struct.unpack_from("<HHIIHH", chunk, 0)
        elif cid == b"data":
            pcm_data = chunk

    if fmt_tag is None or not pcm_data:
        raise ValueError(f"Missing fmt/data chunk in {src_wav}")

    if fmt_tag == 1 and bits_per_sample in (8, 16, 24):
        shutil.copy2(src_wav, dst_wav)
        return f"pcm{bits_per_sample}"

    if fmt_tag == 3 and bits_per_sample == 32:
        # IEEE 754 float32 -> int16 PCM
        num_samples = len(pcm_data) // 4
        floats = struct.unpack_from(f"<{num_samples}f", pcm_data, 0)
        ints = bytearray(num_samples * 2)
        for i, fv in enumerate(floats):
            if fv != fv:
                iv = 0
            else:
                clamped = -1.0 if fv < -1.0 else (1.0 if fv > 1.0 else fv)
                iv = int(round(clamped * 32767.0))
                if iv > 32767:
                    iv = 32767
                elif iv < -32768:
                    iv = -32768
            struct.pack_into("<h", ints, i * 2, iv)
        with wave.open(str(dst_wav), "wb") as wf:
            wf.setnchannels(channels)
            wf.setsampwidth(2)
            wf.setframerate(sample_rate)
            wf.writeframes(bytes(ints))
        return "ieee_float->pcm16"

    raise ValueError(f"Unsupported WAV fmt_tag={fmt_tag}, bps={bits_per_sample} in {src_wav}")


def run_stage_only(client_dir: Path, blender_exe: Path) -> int:
    root = project_root()
    ran_data_dir = root / "Content" / "RanData"
    stage_dir = stage_dir_path(root)
    tex_stage_dir = stage_dir / "textures"
    sfx_stage_dir = stage_dir / "sfx"
    tex_stage_dir.mkdir(parents=True, exist_ok=True)
    sfx_stage_dir.mkdir(parents=True, exist_ok=True)

    # 1. Stage missing textures
    existing_tex = _collect_existing_uasset_stems(root / "Content" / "RanEffects" / "LevelEditTex")
    req_stems = _collect_required_texture_stems(ran_data_dir)
    disk_tex = _scan_client_effect_textures(client_dir)

    converts: list[dict] = []
    tex_manifest: list[dict] = []
    missing_from_disk = 0
    already_imported_tex = 0

    for stem in sorted(req_stems):
        safe_stem = _sanitize_ue_stem(stem)
        asset_name = f"T_Eff_{safe_stem}"
        if asset_name.lower() in existing_tex:
            already_imported_tex += 1
            continue
        src = disk_tex.get(stem)
        if not src:
            missing_from_disk += 1
            continue
        dst = tex_stage_dir / f"{asset_name}.png"
        if src.suffix.lower() == ".png" and _is_real_png(src):
            shutil.copy2(src, dst)
        else:
            converts.append({"src": str(src), "dst": str(dst)})
        tex_manifest.append({
            "stem": stem,
            "asset_name": asset_name,
            "png": str(dst),
            "src": str(src),
        })

    if converts:
        if not blender_exe.is_file():
            raise FileNotFoundError(f"Blender executable not found at {blender_exe}")
        job_path = stage_dir / "blender_tex_job.json"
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
        print(f"[StagePhaseE] Converting {len(converts)} textures via Blender...")
        proc = subprocess.run(cmd, check=False)
        if proc.returncode != 0:
            raise RuntimeError(f"Blender worker failed with exit code {proc.returncode}")

    tex_manifest = [x for x in tex_manifest if Path(x["png"]).is_file()]

    # 2. Stage missing SFX WAVs
    existing_sfx = _collect_existing_uasset_stems(root / "Content" / "Audio" / "SFX")
    sfx_src_dir = client_dir / "sounds" / "sfx"
    sfx_manifest: list[dict] = []
    already_imported_sfx = 0
    transcoded_sfx = 0

    for p in sorted(sfx_src_dir.iterdir(), key=lambda x: x.name.lower()):
        if not (p.is_file() and p.suffix.lower() == ".wav"):
            continue
        stem = p.stem.lower()
        asset_name = f"SFX_{_sanitize_ue_stem(stem)}"
        if asset_name.lower() in existing_sfx:
            already_imported_sfx += 1
            continue
        dst = sfx_stage_dir / f"{asset_name}.wav"
        mode = _stage_wav_as_pcm16(p, dst)
        if "->" in mode:
            transcoded_sfx += 1
        sfx_manifest.append({
            "stem": stem,
            "asset_name": asset_name,
            "wav": str(dst),
            "src": str(p),
            "mode": mode,
        })

    manifest = {
        "textures": tex_manifest,
        "sfx": sfx_manifest,
        "stats": {
            "required_texture_stems": len(req_stems),
            "already_imported_tex": already_imported_tex,
            "missing_from_disk_tex": missing_from_disk,
            "staged_tex": len(tex_manifest),
            "already_imported_sfx": already_imported_sfx,
            "staged_sfx": len(sfx_manifest),
            "transcoded_sfx": transcoded_sfx,
        },
    }
    manifest_path = stage_dir / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(
        f"[StagePhaseE OK] StagedTex={len(tex_manifest)} (Existing={already_imported_tex}, MissingOnDisk={missing_from_disk}) "
        f"| StagedSFX={len(sfx_manifest)} (Existing={already_imported_sfx}, Transcoded={transcoded_sfx})"
    )
    return 0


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
            print(f"[BlenderTexWarn] Failed {src}: {exc}")

    print(f"[BlenderWorker OK] Converted={ok} Failed={fail}")
    return 0


def run_ue_import() -> int:
    import unreal

    root = project_root()
    manifest_path = stage_dir_path(root) / "manifest.json"
    if not manifest_path.is_file():
        raise FileNotFoundError(f"Missing manifest: {manifest_path}")
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    eal = unreal.EditorAssetLibrary

    # 1. Batch-import Effect textures into /Game/RanEffects/LevelEditTex
    tex_items = manifest.get("textures", [])
    tex_ok = 0
    batch_size = 64
    for i in range(0, len(tex_items), batch_size):
        batch = tex_items[i : i + batch_size]
        tasks = []
        for item in batch:
            t = unreal.AssetImportTask()
            t.filename = item["png"]
            t.destination_path = "/Game/RanEffects/LevelEditTex"
            t.destination_name = item["asset_name"]
            t.replace_existing = True
            t.automated = True
            t.save = False
            tasks.append(t)
        asset_tools.import_asset_tasks(tasks)
        for item in batch:
            obj_path = f"/Game/RanEffects/LevelEditTex/{item['asset_name']}.{item['asset_name']}"
            tex = unreal.load_asset(obj_path)
            if tex:
                tex.set_editor_property("srgb", True)
                tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_EFFECTS)
                eal.save_asset(obj_path, only_if_is_dirty=False)
                tex_ok += 1
        print(f"[UEImportTex] Progress {min(i + batch_size, len(tex_items))}/{len(tex_items)} (ok={tex_ok})")

    # 2. Batch-import SFX WAVs into /Game/Audio/SFX
    sfx_items = manifest.get("sfx", [])
    sfx_ok = 0
    for i in range(0, len(sfx_items), batch_size):
        batch = sfx_items[i : i + batch_size]
        tasks = []
        for item in batch:
            t = unreal.AssetImportTask()
            t.filename = item["wav"]
            t.destination_path = "/Game/Audio/SFX"
            t.destination_name = item["asset_name"]
            t.replace_existing = True
            t.automated = True
            t.save = True
            tasks.append(t)
        asset_tools.import_asset_tasks(tasks)
        for item in batch:
            obj_path = f"/Game/Audio/SFX/{item['asset_name']}.{item['asset_name']}"
            if eal.does_asset_exist(obj_path):
                eal.save_asset(obj_path, only_if_is_dirty=False)
                sfx_ok += 1
        print(f"[UEImportSFX] Progress {min(i + batch_size, len(sfx_items))}/{len(sfx_items)} (ok={sfx_ok})")

    print(f"[UEImportPhaseE OK] Textures={tex_ok}/{len(tex_items)} SFX={sfx_ok}/{len(sfx_items)}")
    return 0 if (tex_ok == len(tex_items) and sfx_ok == len(sfx_items)) else 1


def run_cleanup() -> int:
    root = project_root()
    sdir = stage_dir_path(root)
    if sdir.is_dir():
        shutil.rmtree(sdir)
        print(f"[CleanupPhaseE OK] Removed {sdir}")
    else:
        print(f"[CleanupPhaseE OK] Already clean: {sdir}")

    # Verify zero stray .png/.wav intermediates inside Phase E target Content folders
    stray = []
    for rel_sub in (("RanEffects", "LevelEditTex"), ("Audio", "SFX")):
        target_dir = root / "Content" / rel_sub[0] / rel_sub[1]
        if not target_dir.is_dir():
            continue
        for p in target_dir.rglob("*"):
            if p.is_file() and p.suffix.lower() in (".png", ".wav", ".dds", ".tga", ".bmp"):
                stray.append(str(p))
    if stray:
        print(f"[CleanupPhaseE WARN] Found {len(stray)} non-uasset files in Phase E folders: {stray[:5]}")
        return 1
    print("[CleanupPhaseE OK] Zero stray raw texture/wav files under Content/RanEffects/LevelEditTex & Content/Audio/SFX")
    return 0


def main() -> int:
    argv = sys.argv[1:]
    if "--" in argv:
        # Blender passes script args after "--"
        idx = argv.index("--")
        argv = argv[idx + 1 :]

    parser = argparse.ArgumentParser(description="UEZEST Phase E Asset Bake Tool")
    parser.add_argument("--stage-only", action="store_true")
    parser.add_argument("--ue-import", action="store_true")
    parser.add_argument("--cleanup", action="store_true")
    parser.add_argument("--blender-worker", default="")
    parser.add_argument("--client-dir", default=DEFAULT_CLIENT_DIR)
    parser.add_argument("--blender-exe", default=DEFAULT_BLENDER_EXE)
    args, _ = parser.parse_known_args(argv)

    if args.blender_worker:
        return run_blender_worker(args.blender_worker)
    if args.ue_import or ("unreal" in sys.modules and not args.stage_only and not args.cleanup):
        return run_ue_import()
    if args.stage_only:
        return run_stage_only(Path(args.client_dir), Path(args.blender_exe))
    if args.cleanup:
        return run_cleanup()

    parser.print_help()
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
