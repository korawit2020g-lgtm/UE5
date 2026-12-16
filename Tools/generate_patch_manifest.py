#!/usr/bin/env python3
"""
UEZEST Milestone 10A — Patch Manifest Generator (v4.0.0)

Generates Release/patch_manifest.json with deterministic sorted POSIX relative
paths, exact byte sizes, and lowercase SHA-256 hashes (1 MiB chunked reads)
for incremental auto-patching from Packaged_Shipping/.

Runnable with UE5 Python 3.11.8 or system Python 3.11+.
"""

from __future__ import annotations

import argparse
from datetime import datetime, timedelta, timezone
import hashlib
import json
import os
import re
import sys
import tempfile


CHUNK_SIZE = 1024 * 1024  # 1 MiB
BKK_TZ = timezone(timedelta(hours=7))


def sha256_file_chunked(path: str) -> tuple[int, str]:
    """Return (size_bytes, lowercase_sha256_hex) using 1 MiB chunked reads."""
    h = hashlib.sha256()
    total = 0
    with open(path, "rb") as f:
        while True:
            chunk = f.read(CHUNK_SIZE)
            if not chunk:
                break
            total += len(chunk)
            h.update(chunk)
    return total, h.hexdigest().lower()


def read_default_version(project_dir: str) -> str:
    ver_json = os.path.join(project_dir, "version.json")
    if os.path.isfile(ver_json):
        try:
            with open(ver_json, "r", encoding="utf-8") as f:
                data = json.load(f)
            ver = str(data.get("version", "")).strip()
            if ver:
                return ver
        except Exception:
            pass

    ini_path = os.path.join(project_dir, "Config", "DefaultGame.ini")
    if os.path.isfile(ini_path):
        try:
            with open(ini_path, "r", encoding="utf-8") as f:
                text = f.read()
            m = re.search(r"^\s*ProjectVersion\s*=\s*([0-9]+\.[0-9]+\.[0-9]+)", text, re.MULTILINE)
            if m:
                return m.group(1)
        except Exception:
            pass

    return "4.0.0"


def read_default_sync_versions(project_dir: str, source_dir: str) -> tuple[int, int]:
    candidates = [
        os.path.join(source_dir, "Windows", "UEZEST", "Content", "RanData", "client_sync_meta.json"),
        os.path.join(project_dir, "Content", "RanData", "client_sync_meta.json"),
    ]
    for meta_path in candidates:
        if os.path.isfile(meta_path):
            try:
                with open(meta_path, "r", encoding="utf-8") as f:
                    data = json.load(f)
                patch_ver = int(data.get("patchVer", 83))
                game_ver = int(data.get("gameVer", 1051))
                return patch_ver, game_ver
            except Exception:
                pass
    return 83, 1051


def is_excluded(rel_posix: str, include_pdb: bool) -> bool:
    rel_lower = rel_posix.lower()
    basename_lower = rel_lower.rsplit("/", 1)[-1]

    if rel_lower == "windows/uezest/saved" or rel_lower.startswith("windows/uezest/saved/"):
        return True
    if rel_lower == "windows/ue.projectstore":
        return True
    if rel_lower == "windows/manifest_debugfiles_win64.txt":
        return True
    if basename_lower == "release_manifest.json":
        return True
    if rel_lower.endswith(".tmp"):
        return True
    if (not include_pdb) and rel_lower.endswith(".pdb"):
        return True
    return False


def collect_shippable_files(source_dir: str, include_pdb: bool) -> list[str]:
    if not os.path.isdir(source_dir):
        raise FileNotFoundError(f"Source directory does not exist: {source_dir}")

    rel_paths: list[str] = []
    source_abs = os.path.abspath(source_dir)
    for root, dirs, files in os.walk(source_abs):
        # Prune Windows/UEZEST/Saved early for speed
        rel_dir = os.path.relpath(root, source_abs).replace("\\", "/")
        if rel_dir == ".":
            rel_dir = ""
        pruned_dirs: list[str] = []
        for d in sorted(dirs):
            sub_posix = f"{rel_dir}/{d}" if rel_dir else d
            if sub_posix.lower() == "windows/uezest/saved":
                continue
            pruned_dirs.append(d)
        dirs[:] = pruned_dirs

        for fname in sorted(files):
            rel_posix = f"{rel_dir}/{fname}" if rel_dir else fname
            if is_excluded(rel_posix, include_pdb=include_pdb):
                continue
            rel_paths.append(rel_posix)

    rel_paths.sort()
    return rel_paths


def normalize_base_url(base_url: str) -> str:
    cleaned = base_url.strip()
    if not cleaned:
        raise ValueError("--base-url must not be empty")
    lower = cleaned.lower()
    if "github.com/" in lower and "/releases/download/" in lower:
        raise ValueError(
            "Invalid --base-url: GitHub Releases flattens '/' in asset names and caps at 1,000 assets. "
            "Use a directory-preserving HTTP patch root (e.g. http://140.99.98.179:8080/uezest/v4.0.0/)."
        )
    if not cleaned.endswith("/"):
        cleaned += "/"
    return cleaned


def atomic_write_json(output_path: str, payload: dict) -> None:
    out_abs = os.path.abspath(output_path)
    out_dir = os.path.dirname(out_abs)
    os.makedirs(out_dir, exist_ok=True)
    raw = (json.dumps(payload, indent=2, ensure_ascii=False) + "\n").encode("utf-8")

    fd, tmp_path = tempfile.mkstemp(prefix=".patch_manifest_", suffix=".tmp", dir=out_dir)
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(raw)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp_path, out_abs)
    except Exception:
        try:
            if os.path.exists(tmp_path):
                os.remove(tmp_path)
        except OSError:
            pass
        raise


def main() -> int:
    project_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    default_source = os.path.join(project_dir, "Packaged_Shipping")
    default_output = os.path.join(project_dir, "Release", "patch_manifest.json")
    default_version = read_default_version(project_dir)

    parser = argparse.ArgumentParser(
        description="Generate UEZEST incremental SHA-256 patch_manifest.json from Packaged_Shipping/"
    )
    parser.add_argument("--source-dir", default=default_source, help="Packaged build directory (default: Packaged_Shipping)")
    parser.add_argument("--output", default=default_output, help="Output manifest JSON path (default: Release/patch_manifest.json)")
    parser.add_argument("--version", default=default_version, help="Client version string X.Y.Z")
    parser.add_argument("--patch-ver", type=int, default=None, help="RAN cVer.bin patchVer (default from client_sync_meta.json)")
    parser.add_argument("--game-ver", type=int, default=None, help="RAN cVer.bin gameVer (default from client_sync_meta.json)")
    parser.add_argument("--base-url", default=None, help="Directory-preserving HTTP patch root URL")
    parser.add_argument("--include-pdb", action="store_true", help="Include *.pdb symbol files (excluded by default)")

    args = parser.parse_args()

    source_dir = os.path.abspath(args.source_dir)
    output_path = os.path.abspath(args.output)
    version = str(args.version).strip()
    def_patch_ver, def_game_ver = read_default_sync_versions(project_dir, source_dir)
    patch_ver = def_patch_ver if args.patch_ver is None else int(args.patch_ver)
    game_ver = def_game_ver if args.game_ver is None else int(args.game_ver)
    base_url_raw = args.base_url if args.base_url is not None else f"http://140.99.98.179:8080/uezest/v{version}/"
    base_url = normalize_base_url(base_url_raw)

    rel_paths = collect_shippable_files(source_dir, include_pdb=args.include_pdb)
    entries: list[dict] = []
    total_bytes = 0

    for rel_posix in rel_paths:
        abs_file = os.path.join(source_dir, rel_posix.replace("/", os.sep))
        size_bytes, sha256_hex = sha256_file_chunked(abs_file)
        total_bytes += size_bytes
        entries.append(
            {
                "path": rel_posix,
                "sizeBytes": size_bytes,
                "sha256": sha256_hex,
                "url": rel_posix,
            }
        )

    manifest = {
        "schemaVersion": 1,
        "version": version,
        "patchVer": patch_ver,
        "gameVer": game_ver,
        "generatedAt": datetime.now(BKK_TZ).isoformat(timespec="seconds"),
        "patchBaseUrl": base_url,
        "totalFiles": len(entries),
        "totalBytes": total_bytes,
        "files": entries,
    }

    atomic_write_json(output_path, manifest)

    total_mb = total_bytes / (1024.0 * 1024.0)
    print(
        f"[PATCH MANIFEST OK] version={version} patchVer={patch_ver} gameVer={game_ver} "
        f"totalFiles={len(entries)} totalBytes={total_bytes} ({total_mb:.2f} MB) "
        f"baseUrl={base_url} output={output_path}"
    )
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(f"[PATCH MANIFEST ERROR] {exc}", file=sys.stderr)
        sys.exit(1)
