#!/usr/bin/env python3
"""
Phase F (v4.8.0) Milestone M2: Full SkinObject.rcc Deduplicated Bake for UEZEST.

Bakes:
- Deduplicated unmapped ItemCpsMap.tsv rows (BODY, WEAPON, HEAD)
- New item.isf SuitType 0..22 rows referencing SkinObject.rcc (.cps/.abl/.abf/.aps/.vcf/.vps)
- All deduplicated .abf/.aps attbone accessories -> /Game/RanChars/Accessories/
- All deduplicated .vcf/.vps vehicles -> /Game/RanChars/Vehicles/ (sharing 1 USkeleton per skel_stem)
- Shared Textures (T_*) & MaterialInstances (MI_* duplicating M_RanChar_Skel / M_RanChar_Skel_Masked)

Generates/updates:
- Content/RanData/AttBoneRegistry.tsv
- Content/RanData/ItemCpsMap.tsv (preserving all existing mapped rows intact)

Strict Disk-Safe Batching:
- Stages ephemeral textures/FBX inside Saved/StagePhaseF/batch_XXXX/
- Verifies C: >= 22.0 GB free before each batch
- Runs Blender 5.2 worker once per batch, kills lingering UE processes, imports via UnrealEditor-Cmd.exe
- Cleans up each batch_XXXX/ immediately after UE import.

Usage:
  python Tools/bake_phase_f_assets.py --plan-only
  python Tools/bake_phase_f_assets.py --run-all --batch-size 160
  python Tools/bake_phase_f_assets.py --finalize-registries
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import time
import zipfile
import zlib
from pathlib import Path
from typing import Any


DEFAULT_CLIENT_ROOT = Path(r"D:\Juver2010\Client_Slim_20261205")
DEFAULT_KEY_DIR = Path(r"D:\Juver2010\Source\_Private\KeyRotation20261101")
DEFAULT_BLENDER = Path(r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe")
DEFAULT_UE_EDITOR = Path(r"C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe")

DEFAULT_STAGE_ROOT = Path(r"D:\UEZEST_StageFix") if Path(r"D:\\").exists() else (Path(__file__).resolve().parent.parent / "Saved" / "StagePhaseF")

MIN_FREE_GB = 12.0

MALE_SCALE_CM = 9.313
FEMALE_SCALE_CM = 9.686
STATIC_MESH_SCALE_CM = 18.5
VPS_SCALE_CM = 10.0

M_CLASS_IDXS = (0, 1, 4, 8, 9, 10, 12, 14)
F_CLASS_IDXS = (2, 3, 5, 6, 7, 11, 13, 15)

MASTER_MAT_OPAQUE = "/Game/RanChars/M_RanChar_Skel.M_RanChar_Skel"
MASTER_MAT_MASKED = "/Game/RanChars/M_RanChar_Skel_Masked.M_RanChar_Skel_Masked"
MALE_SKEL_ASSET = "/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_Master_Skeleton.SKM_RanPlayer_Master_Skeleton"
FEMALE_SKEL_ASSET = "/Game/RanChars/PlayerV2/SKM_RanPlayer_Female/SKM_RanPlayer_Female/SkeletalMeshes/SKM_RanPlayer_Female_Skeleton.SKM_RanPlayer_Female_Skeleton"

_STAGE_OVERRIDE: Path | None = None


def project_root() -> Path:
    return Path(__file__).resolve().parent.parent


def stage_root() -> Path:
    return _STAGE_OVERRIDE if _STAGE_OVERRIDE is not None else DEFAULT_STAGE_ROOT


def check_free_gb(path: Path) -> float:
    return shutil.disk_usage(path).free / (1024.0 ** 3)


def sanitize_ue_name(name: str) -> str:
    cleaned = re.sub(r"[^A-Za-z0-9_]+", "_", name.strip()).strip("_")
    return cleaned or "unnamed"


def kill_lingering_ue() -> None:
    if sys.platform != "win32":
        return
    subprocess.run(
        [
            "powershell",
            "-NoProfile",
            "-Command",
            "Stop-Process -Name 'UnrealEditor*' -Force -ErrorAction SilentlyContinue",
        ],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        check=False,
    )


# ---------------------------------------------------------------------------
# Binary decryption, XOF decompression, and Ran file parsers
# ---------------------------------------------------------------------------

def decompress_xof_robust(raw: bytes) -> bytes:
    """Decompress DX .x (0303bzip/0303tzip/0303bin/0303txt) including MSZIP stored-block quirk."""
    if not raw or len(raw) < 16 or raw[:4] != b"xof ":
        return raw
    fmt = raw[8:12]
    if fmt not in (b"bzip", b"tzip"):
        return raw

    out = bytearray(b"xof " + raw[4:8] + (b"bin " if fmt == b"bzip" else b"txt ") + raw[12:16])
    pos = 16
    if pos + 4 <= len(raw):
        pos += 4  # uncompressed size hint
    while pos + 2 <= len(raw):
        if raw[pos:pos + 2] != b"CK":
            if pos + 2 <= len(raw) and raw[pos + 2:pos + 4] == b"CK":
                pos += 2
            else:
                break
        pos += 2
        if pos >= len(raw):
            break
        try:
            d = zlib.decompressobj(-zlib.MAX_WBITS)
            chunk = d.decompress(raw[pos:])
            consumed = len(raw[pos:]) - len(d.unused_data)
            if consumed <= 0:
                raise zlib.error("zero consumed")
            out.extend(chunk)
            pos += consumed
        except zlib.error:
            # Handle MSZIP stored-block quirk where NLEN (~LEN) is omitted
            if pos + 3 <= len(raw) and (raw[pos] & 0x06) == 0:
                slen = struct.unpack_from("<H", raw, pos + 1)[0]
                if pos + 3 + slen <= len(raw):
                    out.extend(raw[pos + 3:pos + 3 + slen])
                    pos += 3 + slen
                    continue
            break
    return bytes(out)


def decrypt_mxf_or_x_bytes(path: Path, skin_key: bytes) -> bytes:
    """Decrypt .mxf or load loose .x reusing rig_remaining_crows_npcs.decrypt_mxf_or_x_bytes."""
    import rig_remaining_crows_npcs as r_mod
    return r_mod.decrypt_mxf_or_x_bytes(path, skin_key)


def _decode_ran_blob(raw: bytes, scd: Any, keys: Any, aes: Any) -> bytes:
    """Decrypt SkinObject.rcc piece/abl/abf/vcf/vps payloads including ((b+108)^188) fallback."""
    if not raw:
        return b""
    try:
        unw = scd.unwrap_envelope_loop(raw, keys, aes)
        if unw and len(unw) >= 16:
            return unw
    except Exception:
        pass
    # Check custom ((b + 108) ^ 188) cipher (e.g. blackcatyb_guardian_boy_demon.*)
    if len(raw) > 132:
        body = raw[128:]
        cand = bytes(((b + 108) ^ 188) & 0xFF for b in body)
        if len(cand) >= 16:
            return cand
    return raw


def _read_cstr(buf: bytes, off: int) -> tuple[str, int]:
    if off + 4 > len(buf):
        return "", off
    n = struct.unpack_from("<I", buf, off)[0]
    off += 4
    if n == 0:
        return "", off
    if n > 4096 or off + n > len(buf):
        return "", len(buf)
    s = buf[off:off + n].split(b"\x00", 1)[0].decode("latin-1", errors="replace").strip()
    return s, off + n


def _try_decode_108_188(raw: bytes) -> bytes:
    """Fallback cipher ((b + 108) ^ 188) & 0xFF (preserving 128B serial header if present)."""
    if len(raw) <= 136:
        return raw
    cand = raw[:128] + bytes(((b + 108) ^ 188) & 0xFF for b in raw[128:])
    return cand


def parse_piece_bytes(raw: bytes, scd: Any, keys: Any, aes: Any) -> dict[str, Any] | None:
    """Parse .cps / .aps / .vps bytes reusing verified rig_remaining_crows_npcs.parse_cps_bytes + ((b+108)^188) fallback."""
    if not raw:
        return None
    import rig_remaining_crows_npcs as r_mod
    try:
        info = r_mod.parse_cps_bytes(raw, scd, keys, aes)
        if info and info.get("xfile"):
            return info
    except Exception:
        pass
    # Fallback cipher ((b + 108) ^ 188)
    try:
        dec = _try_decode_108_188(raw)
        info = r_mod.parse_cps_bytes(dec, scd, keys, aes)
        if info and info.get("xfile"):
            return info
    except Exception:
        pass
    # Direct full-buffer ((b + 108) ^ 188)
    try:
        dec2 = bytes(((b + 108) ^ 188) & 0xFF for b in raw)
        info = r_mod.parse_cps_bytes(dec2, scd, keys, aes)
        if info and info.get("xfile"):
            return info
    except Exception:
        pass
    return None


def _dx_mat3_to_ue_pyr(R_dx: tuple[tuple[float, float, float], ...]) -> tuple[float, float, float]:
    """Convert a proper 3x3 DX row-vector rotation matrix into UE FRotator(Pitch, Yaw, Roll) degrees under P:(x,y,z)->(x,-z,y)."""
    def _mm(A, B):
        return tuple(tuple(sum(A[i][k] * B[k][j] for k in range(3)) for j in range(3)) for i in range(3))

    P = ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.0, -1.0, 0.0))
    P_inv = ((1.0, 0.0, 0.0), (0.0, 0.0, -1.0), (0.0, 1.0, 0.0))
    U = _mm(_mm(P_inv, R_dx), P)

    # Exact UE FRotationMatrix inverse (handles gimbal lock at Pitch = +-90 cleanly!)
    sp = max(-1.0, min(1.0, float(U[0][2])))
    pitch = math.degrees(math.asin(sp))
    if abs(abs(sp) - 1.0) > 1e-5:
        yaw = math.degrees(math.atan2(U[0][1], U[0][0]))
        roll = math.degrees(math.atan2(-U[1][2], U[2][2]))
    else:
        roll = 0.0
        yaw = math.degrees(math.atan2(-U[1][0], U[1][1]))
    return (round(pitch, 3), round(yaw, 3), round(roll, 3))


def _dx_rot_ypr_to_ue_pyr(rx_deg: float, ry_deg: float, rz_deg: float) -> tuple[float, float, float]:
    """
    Convert DX D3DXMatrixRotationYawPitchRoll(Yaw=ry, Pitch=rx, Roll=rz) degrees (row-vector Rz * Rx * Ry)
    into Unreal Engine FRotator(Pitch, Yaw, Roll) degrees under exact basis map P:(x,y,z)->(x,-z,y)
    matching both mesh baking AND B_map = R_dx_bone * P * R_ue_bone^T (verified 0.000deg error!).
    """
    rx, ry, rz = math.radians(rx_deg), math.radians(ry_deg), math.radians(rz_deg)
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)

    # Row-vector DX R = Rz * Rx * Ry
    Rx = ((1.0, 0.0, 0.0), (0.0, cx, sx), (0.0, -sx, cx))
    Ry = ((cy, 0.0, -sy), (0.0, 1.0, 0.0), (sy, 0.0, cy))
    Rz = ((cz, sz, 0.0), (-sz, cz, 0.0), (0.0, 0.0, 1.0))

    def _mm(A, B):
        return tuple(tuple(sum(A[i][k] * B[k][j] for k in range(3)) for j in range(3)) for i in range(3))

    R_aff = _mm(_mm(Rz, Rx), Ry)
    return _dx_mat3_to_ue_pyr(R_aff)


def _build_player_dummy_bone_chains(client_root: Path, key_dir: Path) -> dict[str, dict[str, tuple[str, list[float]]]]:
    """
    Precompute M_dummy_to_bip01_dx (16-float row-major DX 4x4) for every non-Bip01 dummy sub-bone
    (gum, r_gun, l_gun, whal, stick, sickle, two_sword01_dummy, two_sword02_dummy, Circle_knife, Bone36, Bone39, etc.)
    in b_m.mxf and b_w.mxf, walking up to the nearest core Bip01_* ancestor guaranteed to exist in UE5 PlayerV2.
    """
    import bake_phase_c_assets as c_mod
    import rig_remaining_crows_npcs as r_mod

    def _mm4(A: list[float], B: list[float]) -> list[float]:
        out = [0.0] * 16
        for i in range(4):
            for j in range(4):
                out[i * 4 + j] = sum(A[i * 4 + k] * B[k * 4 + j] for k in range(4))
        return out

    skin_key = c_mod.load_binary_skin_203_key(key_dir)
    ident4 = [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0]
    chains: dict[str, dict[str, tuple[str, list[float]]]] = {}
    for sk_stem in ("b_m", "b_w"):
        matches = list(client_root.rglob(f"{sk_stem}.mxf"))
        if not matches:
            continue
        raw = r_mod.decrypt_mxf_or_x_bytes(matches[0], skin_key)
        if not raw:
            continue
        frames = c_mod.parse_xof_frame_hierarchy(raw)
        sk_map: dict[str, tuple[str, list[float]]] = {}
        for idx, f in enumerate(frames):
            bn = f["name"]
            if bn.startswith("Bip01") or bn == "Scene_Root":
                continue
            cur = idx
            m_rel = list(ident4)
            ancestor = ""
            while cur >= 0:
                cname = frames[cur]["name"]
                if cname.startswith("Bip01") or cname == "Scene_Root":
                    ancestor = cname
                    break
                clm = list(frames[cur]["mat"]) if frames[cur]["mat"] else ident4
                m_rel = _mm4(m_rel, clm)
                cur = frames[cur]["parent_index"]
            if ancestor:
                sk_map[bn.lower()] = (ancestor, m_rel)
        chains[sk_stem] = sk_map
    return chains


def _compose_abl_with_dummy_bone(
    aff: dict[str, Any],
    attach_bone: str,
    skel_stem: str,
    dummy_chains: dict[str, dict[str, tuple[str, list[float]]]],
) -> tuple[str, float, tuple[float, float, float], tuple[float, float, float]]:
    """
    Compute exact (EffectiveAttachBone, EffectiveScale, DX_TransXYZ, UE_RotPYR) for an .abl entry.
    Matches Juver2010 DxAttBone::Render: M_local = S_aff * R_aff * T_aff * M_dummy_to_bip01_dx!
    """
    tx, ty, tz = aff["trans"]
    rx_deg, ry_deg, rz_deg = aff["rot"]
    sc = float(aff["scale"])

    sk_key = "b_w" if skel_stem in ("b_w", "b_w1", "b_w2") else ("b_m" if skel_stem in ("b_m", "b_m1", "b_m2") else "")
    b_lo = attach_bone.strip().lower()
    chain_entry = dummy_chains.get(sk_key, {}).get(b_lo) if (sk_key and b_lo) else None
    if not chain_entry:
        return attach_bone, sc, (tx, ty, tz), _dx_rot_ypr_to_ue_pyr(rx_deg, ry_deg, rz_deg)

    ancestor, m_dummy = chain_entry
    # Build DX row-vector M_aff = S * Rz * Rx * Ry * T
    rx, ry, rz = math.radians(rx_deg), math.radians(ry_deg), math.radians(rz_deg)
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    Rx = ((1.0, 0.0, 0.0), (0.0, cx, sx), (0.0, -sx, cx))
    Ry = ((cy, 0.0, -sy), (0.0, 1.0, 0.0), (sy, 0.0, cy))
    Rz = ((cz, sz, 0.0), (-sz, cz, 0.0), (0.0, 0.0, 1.0))

    def _mm3(A, B):
        return tuple(tuple(sum(A[i][k] * B[k][j] for k in range(3)) for j in range(3)) for i in range(3))

    def _mm4(A: list[float], B: list[float]) -> list[float]:
        out = [0.0] * 16
        for i in range(4):
            for j in range(4):
                out[i * 4 + j] = sum(A[i * 4 + k] * B[k * 4 + j] for k in range(4))
        return out

    R_aff = _mm3(_mm3(Rz, Rx), Ry)
    m_aff = [
        sc * R_aff[0][0], sc * R_aff[0][1], sc * R_aff[0][2], 0.0,
        sc * R_aff[1][0], sc * R_aff[1][1], sc * R_aff[1][2], 0.0,
        sc * R_aff[2][0], sc * R_aff[2][1], sc * R_aff[2][2], 0.0,
        tx, ty, tz, 1.0,
    ]

    # If dummy bone has a reflection (e.g. whal det=-1), make dummy basis proper right/left-handed
    # preserving r0 (bow height) and r1 (bow aim) by flipping r2 (bow side thickness symmetry axis)
    md = list(m_dummy)
    det_d = (
        md[0] * (md[5] * md[10] - md[6] * md[9])
        - md[1] * (md[4] * md[10] - md[6] * md[8])
        + md[2] * (md[4] * md[9] - md[5] * md[8])
    )
    if det_d < 0.0:
        md[8] = -md[8]
        md[9] = -md[9]
        md[10] = -md[10]

    m_tot = _mm4(m_aff, md)
    # Extract uniform scale & orthonormal rotation from upper 3x3
    s0 = math.sqrt(m_tot[0] ** 2 + m_tot[1] ** 2 + m_tot[2] ** 2)
    s1 = math.sqrt(m_tot[4] ** 2 + m_tot[5] ** 2 + m_tot[6] ** 2)
    s2 = math.sqrt(m_tot[8] ** 2 + m_tot[9] ** 2 + m_tot[10] ** 2)
    eff_scale = (s0 + s1 + s2) / 3.0 if (s0 > 1e-5 and s1 > 1e-5 and s2 > 1e-5) else sc
    R_eff = (
        (m_tot[0] / (s0 or 1.0), m_tot[1] / (s0 or 1.0), m_tot[2] / (s0 or 1.0)),
        (m_tot[4] / (s1 or 1.0), m_tot[5] / (s1 or 1.0), m_tot[6] / (s1 or 1.0)),
        (m_tot[8] / (s2 or 1.0), m_tot[9] / (s2 or 1.0), m_tot[10] / (s2 or 1.0)),
    )
    pyr = _dx_mat3_to_ue_pyr(R_eff)
    return ancestor, eff_scale, (m_tot[12], m_tot[13], m_tot[14]), pyr


def _extract_abl_aff(body: bytes, attach_bone: str) -> dict[str, Any]:
    """Extract m_affBoneTrans (vTrans, vRotate, vScale) from decrypted .abl payload."""
    default_aff = {"trans": (0.0, 0.0, 0.0), "rot": (0.0, 0.0, 0.0), "scale": 1.0}
    if len(body) < 176:
        return default_aff
    # Locate attach_bone string or end of string headers in body[136:], then scan aligned offsets for 9 finite floats
    start = 136
    if attach_bone:
        bbytes = attach_bone.encode("latin-1", errors="ignore")
        idx = body.find(bbytes, 136)
        if idx >= 136:
            start = idx + len(bbytes)
    for off in range(max(136, start), min(len(body) - 36, start + 48)):
        vals = struct.unpack_from("<9f", body, off)
        tx, ty, tz, rx, ry, rz, sx, sy, sz = vals
        if (
            all(math.isfinite(v) for v in vals)
            and 0.1 <= sx <= 10.0 and 0.1 <= sy <= 10.0 and 0.1 <= sz <= 10.0
            and abs(sx - sy) < 0.05 and abs(sy - sz) < 0.05
            and abs(tx) <= 50.0 and abs(ty) <= 50.0 and abs(tz) <= 50.0
            and abs(rx) <= 360.0 and abs(ry) <= 360.0 and abs(rz) <= 360.0
        ):
            return {"trans": (tx, ty, tz), "rot": (rx, ry, rz), "scale": (sx + sy + sz) / 3.0}
    return default_aff


def _read_exact_aff(pay: bytes, pos: int) -> dict[str, Any]:
    """Read DXAFFINEPARTS (vTrans, vRotate, vScale = 9 float32s) directly at exact stream offset."""
    default_aff = {"trans": (0.0, 0.0, 0.0), "rot": (0.0, 0.0, 0.0), "scale": 1.0}
    if pos + 36 > len(pay):
        return default_aff
    vals = struct.unpack_from("<9f", pay, pos)
    tx, ty, tz, rx, ry, rz, sx, sy, sz = vals
    if not all(math.isfinite(v) for v in vals):
        return default_aff
    sx, sy, sz = abs(sx), abs(sy), abs(sz)
    if not (0.02 <= sx <= 20.0 and 0.02 <= sy <= 20.0 and 0.02 <= sz <= 20.0):
        sx = sy = sz = 1.0
    if abs(tx) > 200.0 or abs(ty) > 200.0 or abs(tz) > 200.0:
        tx = ty = tz = 0.0
    if abs(rx) > 720.0 or abs(ry) > 720.0 or abs(rz) > 720.0:
        rx = ry = rz = 0.0
    return {"trans": (tx, ty, tz), "rot": (rx, ry, rz), "scale": (sx + sy + sz) / 3.0}


def parse_abl_bytes(raw: bytes, scd: Any, keys: Any, aes: Any) -> dict[str, Any] | None:
    """Parse .abl following exact Juver2010 DxAttBoneLinkSaveLoad.cpp binary layout (incl. decrypted m_affBoneTrans)."""
    if not raw:
        return None
    try:
        unw = scd.unwrap_envelope_loop(raw, keys, aes)
    except Exception:
        unw = raw
    if len(unw) < 140:
        return None

    ver = struct.unpack_from("<I", unw, 132)[0]
    pay = unw[136:]
    if ver >= 0x0203:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["2021_ATT_BONE_LINK_V1"])
    elif ver >= 0x0200:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["SKIN_CONTAINER_VER_1"])

    try:
        pos = 0
        if ver in (0x0203, 0x0202, 0x0201, 0x0200):
            pos += 12  # m_emPieceStrike, m_emPieceType, m_emWeaponWhereBack
            mask_piece, pos = scd.r_str(pay, pos)
            abf_file, pos = scd.r_str(pay, pos)
            skel_file, pos = scd.r_str(pay, pos)
            bone_trans, pos = scd.r_str(pay, pos)
            aff = _read_exact_aff(pay, pos)
            if abf_file:
                return {
                    "ver": ver,
                    "abf_file": abf_file,
                    "skel_file": skel_file,
                    "attach_bone": bone_trans,
                    "mask_file": mask_piece,
                    "aff": aff,
                }
        elif ver == 0x0102:
            _, pos = scd.r_u32(pay, pos)
            abf_file, pos = scd.r_str(pay, pos)
            mask_piece, pos = scd.r_str(pay, pos)
            skel_file, pos = scd.r_str(pay, pos)
            pos += 20
            bone_trans, pos = scd.r_str(pay, pos)
            pos += 4  # m_emWeaponWhereBack
            aff = _read_exact_aff(pay, pos)
            if abf_file:
                return {
                    "ver": ver,
                    "abf_file": abf_file,
                    "skel_file": skel_file,
                    "attach_bone": bone_trans,
                    "mask_file": mask_piece,
                    "aff": aff,
                }
        elif ver == 0x0101:
            _, pos = scd.r_u32(pay, pos)
            abf_file, pos = scd.r_str(pay, pos)
            mask_piece, pos = scd.r_str(pay, pos)
            skel_file, pos = scd.r_str(pay, pos)
            bone_trans, pos = scd.r_str(pay, pos)
            pos += 16  # 4 DWORDs before m_affBoneTrans
            aff = _read_exact_aff(pay, pos)
            if abf_file:
                return {
                    "ver": ver,
                    "abf_file": abf_file,
                    "skel_file": skel_file,
                    "attach_bone": bone_trans,
                    "mask_file": mask_piece,
                    "aff": aff,
                }
        elif ver == 0x0100:
            _, pos = scd.r_u32(pay, pos)
            abf_file, pos = scd.r_str(pay, pos)
            mask_piece, pos = scd.r_str(pay, pos)
            skel_file, pos = scd.r_str(pay, pos)
            bone_trans, pos = scd.r_str(pay, pos)
            pos += 12
            aff = _read_exact_aff(pay, pos)
            if abf_file:
                return {
                    "ver": ver,
                    "abf_file": abf_file,
                    "skel_file": skel_file,
                    "attach_bone": bone_trans,
                    "mask_file": mask_piece,
                    "aff": aff,
                }
    except Exception:
        pass

    # Custom 8-file layout: abf_file at off=136, dw(1), skel_file, bone_trans, dw, dw, m_affBoneTrans
    if len(unw) >= 144:
        off = 136
        abf_file, off = _read_cstr(unw, off)
        if abf_file.lower().endswith((".abf", ".aps", ".cps")):
            if off + 4 <= len(unw) and struct.unpack_from("<I", unw, off)[0] <= 4:
                off += 4
            skel_file, off = _read_cstr(unw, off)
            bone_trans, off = _read_cstr(unw, off)
            aff = _extract_abl_aff(unw, bone_trans)
            return {
                "ver": struct.unpack_from("<I", unw, 128)[0],
                "abf_file": abf_file,
                "skel_file": skel_file,
                "attach_bone": bone_trans,
                "mask_file": "",
                "aff": aff,
            }
    return None


def parse_abf_bytes(raw: bytes, scd: Any, keys: Any, aes: Any) -> dict[str, Any] | None:
    """Parse .abf reusing Phase D parser + ((b+108)^188) fallback."""
    if not raw:
        return None
    import bake_phase_d_assets as d_mod
    for blob in (raw, _try_decode_108_188(raw)):
        try:
            res = d_mod.parse_abf_bytes(blob, scd, keys, aes)
            if res and res.get("pieces"):
                return {"skel_file": res.get("skel", ""), "pieces": res["pieces"], "scale": float(res.get("scale", 1.0))}
        except Exception:
            pass
    return None


def parse_vcf_bytes(raw: bytes, scd: Any, keys: Any, aes: Any) -> dict[str, Any] | None:
    """Parse .vcf reusing Phase D parser."""
    if not raw:
        return None
    import bake_phase_d_assets as d_mod
    try:
        res = d_mod.parse_vcf_bytes(raw, scd, keys, aes)
        if res and res.get("pieces"):
            return {"skel_file": res.get("skel", ""), "pieces": res["pieces"], "scale": float(res.get("scale", 1.0))}
    except Exception:
        pass
    return None


def parse_item_isf_extended(client_root: Path, scd: Any, keys: Any, aes: Any) -> list[dict[str, Any]]:
    """Parse data/glogic/item.isf preserving BOTH Male and Female (plus Left-hand) wearing files."""
    import bake_phase_d_assets as d_mod
    items_dict = d_mod.parse_item_isf_extended(client_root, scd, keys, aes)
    out: list[dict[str, Any]] = []
    for _k, it in items_dict.items():
        wr_all = [w.strip() if w else "" for w in it.get("wear_r", [])]
        wl_all = [w.strip() if w else "" for w in it.get("wear_l", [])]
        wear_r_m = next((wr_all[i] for i in M_CLASS_IDXS if i < len(wr_all) and wr_all[i]), "")
        wear_r_f = next((wr_all[i] for i in F_CLASS_IDXS if i < len(wr_all) and wr_all[i]), "")
        wear_l_m = next((wl_all[i] for i in M_CLASS_IDXS if i < len(wl_all) and wl_all[i]), "")
        wear_l_f = next((wl_all[i] for i in F_CLASS_IDXS if i < len(wl_all) and wl_all[i]), "")
        wear_r_any = wear_r_m or wear_r_f or next((w for w in wr_all if w), "")
        wear_l_any = wear_l_m or wear_l_f or next((w for w in wl_all if w), "")
        out.append({
            "main_id": it.get("mid"),
            "sub_id": it.get("sid"),
            "name": it.get("name", ""),
            "suit_type": it.get("suit_type", -1),
            "wear_r": wear_r_any,
            "wear_l": wear_l_any,
            "wear_r_m": wear_r_m,
            "wear_r_f": wear_r_f,
            "wear_l_m": wear_l_m,
            "wear_l_f": wear_l_f,
            "wear_r_all": wr_all,
            "wear_l_all": wl_all,
        })
    return out


# ---------------------------------------------------------------------------
# XOF Tokenizer & Mesh / Skeleton Reader
# ---------------------------------------------------------------------------

def tokenize_xof_robust(text: str) -> list[str]:
    """Tokenize XOF text cleanly, ALWAYS flushing pending token on `;` and `,`."""
    tokens: list[str] = []
    cur: list[str] = []
    in_str = False
    n = len(text)
    i = 0
    while i < n:
        ch = text[i]
        if in_str:
            if ch == '"':
                tokens.append("".join(cur))
                cur.clear()
                in_str = False
            else:
                cur.append(ch)
            i += 1
            continue
        if ch in ("/", "#"):
            if ch == "#" or (i + 1 < n and text[i + 1] == "/"):
                if cur:
                    tokens.append("".join(cur))
                    cur.clear()
                nl = text.find("\n", i)
                if nl < 0:
                    break
                i = nl + 1
                continue
        if ch == '"':
            if cur:
                tokens.append("".join(cur))
                cur.clear()
            in_str = True
            i += 1
            continue
        if ch in ("{", "}"):
            if cur:
                tokens.append("".join(cur))
                cur.clear()
            tokens.append(ch)
            i += 1
            continue
        if ch in (";", ",", " ", "\t", "\r", "\n"):
            if cur:
                tokens.append("".join(cur))
                cur.clear()
            i += 1
            continue
        cur.append(ch)
        i += 1
    if cur:
        tokens.append("".join(cur))
    return tokens


def extract_xof_mesh_materials(xraw: bytes) -> dict[str, list[str]]:
    """Return {mesh_name_lower: [tex_name, ...]} from .x/.mxf file using parse_xof_skin_meshes_fast."""
    out: dict[str, list[str]] = {}
    if not xraw or len(xraw) < 16 or xraw[:4] != b"xof ":
        return out
    try:
        meshes = parse_xof_skin_meshes_fast(xraw, {})
        for m in meshes:
            key = (m.get("name") or "").split("[")[0].lower()
            texs = [t for t in m.get("mat_texs", []) if t]
            if texs:
                out[key] = texs
                if "" not in out:
                    out[""] = texs
    except Exception:
        pass
    if not out:
        m_hits = re.findall(rb"[A-Za-z0-9_\-\.]+\.(?:dds|tga|bmp|png|jpg)", xraw, flags=re.IGNORECASE)
        if m_hits:
            out[""] = [h.decode("latin-1", errors="ignore") for h in m_hits]
    return out


def parse_xof_skin_meshes_fast(xraw: bytes, bone_worlds_dx: dict[str, tuple[float, ...]]) -> list[dict[str, Any]]:
    """
    O(N) DirectX XOF (0303bin / 0303txt) skin mesh parser.
    Unpacks INTEGER_LIST/FLOAT_LIST via C-level struct.unpack_from so multi-MB car meshes parse in <0.5s.
    """
    if not xraw or len(xraw) < 16 or xraw[:4] != b"xof ":
        return []

    def _mul4(A: tuple[float, ...], B: tuple[float, ...]) -> tuple[float, ...]:
        return (
            A[0]*B[0]+A[1]*B[4]+A[2]*B[8]+A[3]*B[12],   A[0]*B[1]+A[1]*B[5]+A[2]*B[9]+A[3]*B[13],   A[0]*B[2]+A[1]*B[6]+A[2]*B[10]+A[3]*B[14],   A[0]*B[3]+A[1]*B[7]+A[2]*B[11]+A[3]*B[15],
            A[4]*B[0]+A[5]*B[4]+A[6]*B[8]+A[7]*B[12],   A[4]*B[1]+A[5]*B[5]+A[6]*B[9]+A[7]*B[13],   A[4]*B[2]+A[5]*B[6]+A[6]*B[10]+A[7]*B[14],   A[4]*B[3]+A[5]*B[7]+A[6]*B[11]+A[7]*B[15],
            A[8]*B[0]+A[9]*B[4]+A[10]*B[8]+A[11]*B[12], A[8]*B[1]+A[9]*B[5]+A[10]*B[9]+A[11]*B[13], A[8]*B[2]+A[9]*B[6]+A[10]*B[10]+A[11]*B[14], A[8]*B[3]+A[9]*B[7]+A[10]*B[11]+A[11]*B[15],
            A[12]*B[0]+A[13]*B[4]+A[14]*B[8]+A[15]*B[12],A[12]*B[1]+A[13]*B[5]+A[14]*B[9]+A[15]*B[13],A[12]*B[2]+A[13]*B[6]+A[14]*B[10]+A[15]*B[14],A[12]*B[3]+A[13]*B[7]+A[14]*B[11]+A[15]*B[15],
        )

    bworld_lo = {k.lower(): v for k, v in bone_worlds_dx.items()}
    fmt = xraw[8:12]
    meshes: list[dict[str, Any]] = []

    if fmt == b"bin ":
        # Tokenize 0303bin into compact stream without unpacking huge int/float arrays upfront
        # Stream items: ("NAME", s), ("STR", s), ("INT", i), ("ILIST", off, cnt), ("FLIST", off, cnt), ("{",), ("}",)
        stream: list[tuple] = []
        pos = 16
        n = len(xraw)
        while pos + 2 <= n:
            tok = struct.unpack_from("<H", xraw, pos)[0]
            pos += 2
            if tok == 1:  # NAME
                ln = struct.unpack_from("<I", xraw, pos)[0]
                pos += 4
                stream.append(("NAME", xraw[pos:pos + ln].decode("latin-1", errors="replace")))
                pos += ln
            elif tok == 2:  # STRING
                ln = struct.unpack_from("<I", xraw, pos)[0]
                pos += 4
                stream.append(("STR", xraw[pos:pos + ln].decode("latin-1", errors="replace")))
                pos += ln + 2  # skip term u16
            elif tok == 3:  # INTEGER
                stream.append(("INT", struct.unpack_from("<i", xraw, pos)[0]))
                pos += 4
            elif tok == 5:  # GUID
                pos += 16
            elif tok == 6:  # INTEGER_LIST
                cnt = struct.unpack_from("<I", xraw, pos)[0]
                pos += 4
                stream.append(("ILIST", pos, cnt))
                pos += cnt * 4
            elif tok == 7:  # FLOAT_LIST
                cnt = struct.unpack_from("<I", xraw, pos)[0]
                pos += 4
                stream.append(("FLIST", pos, cnt))
                pos += cnt * 4
            elif tok == 10:  # {
                stream.append(("{",))
            elif tok == 11:  # }
                stream.append(("}",))
            elif tok == 31:  # TOKEN_TEMPLATE
                stream.append(("TEMPLATE",))
            # Punctuation 12..20 and keywords 40..55 have 0 payload

        # Helper cursor for pulling ints/floats sequentially from stream items within current block
        slen = len(stream)
        cur_tuple: tuple | None = None
        cur_off = 0

        def _reset_buf() -> None:
            nonlocal cur_tuple, cur_off
            cur_tuple = None
            cur_off = 0

        def _pull_ints(idx_ref: list[int], need: int) -> list[int]:
            nonlocal cur_tuple, cur_off
            out: list[int] = []
            while len(out) < need:
                if cur_tuple is not None and cur_off < len(cur_tuple):
                    take = min(need - len(out), len(cur_tuple) - cur_off)
                    out.extend(cur_tuple[cur_off:cur_off + take])
                    cur_off += take
                    continue
                cur_tuple = None
                if idx_ref[0] >= slen:
                    break
                it = stream[idx_ref[0]]
                idx_ref[0] += 1
                if it[0] == "INT":
                    out.append(it[1])
                elif it[0] == "ILIST":
                    arr = struct.unpack_from(f"<{it[2]}i", xraw, it[1])
                    cur_tuple = arr
                    cur_off = 0
                elif it[0] in ("{", "}"):
                    idx_ref[0] -= 1
                    break
            return out

        def _pull_floats(idx_ref: list[int], need: int) -> list[float]:
            nonlocal cur_tuple, cur_off
            out: list[float] = []
            while len(out) < need:
                if cur_tuple is not None and cur_off < len(cur_tuple):
                    take = min(need - len(out), len(cur_tuple) - cur_off)
                    out.extend(cur_tuple[cur_off:cur_off + take])
                    cur_off += take
                    continue
                cur_tuple = None
                if idx_ref[0] >= slen:
                    break
                it = stream[idx_ref[0]]
                idx_ref[0] += 1
                if it[0] == "FLIST":
                    arr = struct.unpack_from(f"<{it[2]}f", xraw, it[1])
                    cur_tuple = arr
                    cur_off = 0
                elif it[0] in ("{", "}"):
                    idx_ref[0] -= 1
                    break
            return out

        def _skip_block(idx_ref: list[int]) -> None:
            depth = 1
            while idx_ref[0] < slen and depth > 0:
                t = stream[idx_ref[0]][0]
                idx_ref[0] += 1
                if t == "{":
                    depth += 1
                elif t == "}":
                    depth -= 1

        ident4 = (1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0)
        i = 0
        brace_depth = 0
        # Stack of [frame_name, brace_depth, world_mat_dx]
        frame_stack: list[list[Any]] = []
        while i < slen:
            it = stream[i]
            if it[0] == "{":
                brace_depth += 1
                i += 1
                continue
            if it[0] == "}":
                brace_depth = max(0, brace_depth - 1)
                while frame_stack and brace_depth < frame_stack[-1][1]:
                    frame_stack.pop()
                i += 1
                continue
            if it[0] == "TEMPLATE" or (it[0] == "NAME" and it[1] == "template"):
                i += 1
                while i < slen and stream[i][0] != "{":
                    i += 1
                if i < slen and stream[i][0] == "{":
                    i += 1
                    ref_t = [i]
                    _skip_block(ref_t)
                    i = ref_t[0]
                continue
            if it[0] == "NAME" and it[1] == "Frame":
                i += 1
                fname = ""
                if i < slen and stream[i][0] == "NAME":
                    fname = stream[i][1]
                    i += 1
                if i < slen and stream[i][0] == "{":
                    brace_depth += 1
                    parent_w = frame_stack[-1][2] if frame_stack else ident4
                    frame_stack.append([fname, brace_depth, parent_w])
                    i += 1
                continue
            if it[0] == "NAME" and it[1] == "FrameTransformMatrix":
                i += 1
                if i < slen and stream[i][0] == "NAME":
                    i += 1
                if i < slen and stream[i][0] == "{":
                    i += 1
                    _reset_buf()
                    ref_m = [i]
                    m16 = _pull_floats(ref_m, 16)
                    _reset_buf()
                    i = ref_m[0]
                    _skip_block(ref_m)
                    i = ref_m[0]
                    if len(m16) == 16 and frame_stack:
                        parent_w = frame_stack[-2][2] if len(frame_stack) >= 2 else ident4
                        frame_stack[-1][2] = _mul4(tuple(m16), parent_w)
                continue
            if it[0] == "NAME" and it[1] == "Mesh":
                i += 1
                mname = ""
                if i < slen and stream[i][0] == "NAME":
                    mname = stream[i][1]
                    i += 1
                # Walk UP frame_stack to find nearest non-empty Frame name (handles 3ds Max Panda anonymous child Frame!)
                enclosing_frame = next((fr[0] for fr in reversed(frame_stack) if fr[0]), "")
                if not mname and enclosing_frame:
                    mname = enclosing_frame
                mesh_frame_world = frame_stack[-1][2] if frame_stack else ident4
                mesh_ancestors = [fr[0] for fr in reversed(frame_stack) if fr[0]]
                if i < slen and stream[i][0] == "{":
                    i += 1
                    _reset_buf()
                    ref = [i]
                    nv_list = _pull_ints(ref, 1)
                    nv = nv_list[0] if nv_list else 0
                    v_floats = _pull_floats(ref, nv * 3)
                    raw_verts = [(v_floats[k * 3], v_floats[k * 3 + 1], v_floats[k * 3 + 2]) for k in range(len(v_floats) // 3)]
                    nf_list = _pull_ints(ref, 1)
                    nf = nf_list[0] if nf_list else 0
                    faces: list[tuple[int, int, int]] = []
                    face_orig_idx: list[int] = []
                    for f_i in range(nf):
                        fc = _pull_ints(ref, 1)
                        if not fc:
                            break
                        cnt_v = fc[0]
                        fv = _pull_ints(ref, cnt_v)
                        if len(fv) >= 3:
                            for t_i in range(1, len(fv) - 1):
                                faces.append((fv[0], fv[t_i], fv[t_i + 1]))
                                face_orig_idx.append(f_i)
                    i = ref[0]
                    _reset_buf()

                    uvs: list[tuple[float, float]] = []
                    raw_face_mats: list[int] = []
                    mat_texs: list[str] = []
                    weights: dict[str, list[tuple[int, float]]] = {}
                    skin_accum: list[list[float]] | None = None
                    skin_wsum: list[float] | None = None

                    depth = 1
                    while i < slen and depth > 0:
                        sit = stream[i]
                        if sit[0] == "}":
                            depth -= 1
                            i += 1
                            continue
                        if sit[0] == "{":
                            depth += 1
                            i += 1
                            continue
                        if sit[0] == "NAME":
                            sub = sit[1]
                            if sub in ("MeshTextureCoords", "MeshMaterialList", "SkinWeights", "DeclData"):
                                j = i + 1
                                if j < slen and stream[j][0] == "NAME":
                                    j += 1
                                if j < slen and stream[j][0] == "{":
                                    j += 1
                                    _reset_buf()
                                    sub_ref = [j]
                                    if sub == "MeshTextureCoords":
                                        nuv_l = _pull_ints(sub_ref, 1)
                                        nuv = nuv_l[0] if nuv_l else 0
                                        uv_fl = _pull_floats(sub_ref, nuv * 2)
                                        uvs = [(uv_fl[k * 2], uv_fl[k * 2 + 1]) for k in range(len(uv_fl) // 2)]
                                    elif sub == "DeclData":
                                        # VertexElement: Type, Method, Usage, UsageIndex (4 dwords each)
                                        ne_l = _pull_ints(sub_ref, 1)
                                        ne = ne_l[0] if ne_l else 0
                                        elems = _pull_ints(sub_ref, ne * 4)
                                        ndw_l = _pull_ints(sub_ref, 1)
                                        ndw = ndw_l[0] if ndw_l else 0
                                        type_dw = {0: 1, 1: 2, 2: 3, 3: 4, 4: 1, 5: 1, 6: 1, 7: 2, 8: 1, 9: 1, 10: 2, 11: 1, 12: 2, 13: 1, 14: 1, 15: 1, 16: 2}
                                        stride = 0
                                        uv_dw_off = -1
                                        uv_type = -1
                                        for ei in range(ne):
                                            etype, _emethod, eusage, euidx = elems[ei * 4:(ei + 1) * 4]
                                            sz = type_dw.get(etype, 1)
                                            if eusage == 5 and euidx == 0 and uv_dw_off < 0:
                                                uv_dw_off = stride
                                                uv_type = etype
                                            stride += sz
                                        if uv_dw_off >= 0 and uv_type in (1, 2, 3) and stride > 0 and ndw >= len(raw_verts) * stride:
                                            # Reinterpret remaining ndw integers directly as float32s from current ILIST cursor
                                            if cur_tuple is not None and len(cur_tuple) - cur_off >= ndw:
                                                # cur_tuple was unpacked as i32 from the ILIST; locate its exact byte offset in xraw!
                                                prev_ilist = stream[sub_ref[0] - 1]
                                                if prev_ilist[0] == "ILIST":
                                                    byte_off = prev_ilist[1] + cur_off * 4
                                                    fl_arr = struct.unpack_from(f"<{ndw}f", xraw, byte_off)
                                                    nv_eff = min(len(raw_verts), ndw // stride)
                                                    uvs = [(fl_arr[vi * stride + uv_dw_off], fl_arr[vi * stride + uv_dw_off + 1]) for vi in range(nv_eff)]
                                                    cur_off += ndw
                                            else:
                                                raw_ints = _pull_ints(sub_ref, ndw)
                                                if len(raw_ints) == ndw:
                                                    fl_arr = struct.unpack(f"<{ndw}f", struct.pack(f"<{ndw}I", *(x & 0xFFFFFFFF for x in raw_ints)))
                                                    nv_eff = min(len(raw_verts), ndw // stride)
                                                    uvs = [(fl_arr[vi * stride + uv_dw_off], fl_arr[vi * stride + uv_dw_off + 1]) for vi in range(nv_eff)]
                                    elif sub == "MeshMaterialList":
                                        hdr = _pull_ints(sub_ref, 2)
                                        n_fm = hdr[1] if len(hdr) >= 2 else 0
                                        raw_face_mats = _pull_ints(sub_ref, n_fm)
                                        # Scan child Material blocks inside MeshMaterialList for TextureFilename
                                        k = sub_ref[0]
                                        d2 = 1
                                        while k < slen and d2 > 0:
                                            t2 = stream[k]
                                            if t2[0] == "{":
                                                d2 += 1
                                            elif t2[0] == "}":
                                                d2 -= 1
                                            elif t2[0] == "NAME" and t2[1] == "TextureFilename":
                                                if k + 2 < slen and stream[k + 1][0] == "{" and stream[k + 2][0] == "STR":
                                                    mat_texs.append(stream[k + 2][1])
                                            k += 1
                                        sub_ref[0] = k - 1  # leave closing '}' for _skip_block or consume
                                    elif sub == "SkinWeights":
                                        # STR bone_name, int n_w, n_w ints, n_w floats, 16 floats
                                        bname = ""
                                        if sub_ref[0] < slen and stream[sub_ref[0]][0] == "STR":
                                            bname = stream[sub_ref[0]][1]
                                            sub_ref[0] += 1
                                        nw_l = _pull_ints(sub_ref, 1)
                                        nw = nw_l[0] if nw_l else 0
                                        vis = _pull_ints(sub_ref, nw)
                                        ws = _pull_floats(sub_ref, nw)
                                        mo_l = _pull_floats(sub_ref, 16)
                                        if bname and vis and len(ws) == len(vis):
                                            weights[bname] = list(zip(vis, ws))
                                            bw = bone_worlds_dx.get(bname) or bworld_lo.get(bname.lower())
                                            if bw is not None and len(mo_l) == 16:
                                                M = _mul4(tuple(mo_l), bw)
                                                if skin_accum is None:
                                                    skin_accum = [[0.0, 0.0, 0.0] for _ in range(len(raw_verts))]
                                                    skin_wsum = [0.0] * len(raw_verts)
                                                for vi, wv in zip(vis, ws):
                                                    if 0 <= vi < len(raw_verts) and wv > 0.0:
                                                        vx, vy, vz = raw_verts[vi]
                                                        tx = vx * M[0] + vy * M[4] + vz * M[8] + M[12]
                                                        ty = vx * M[1] + vy * M[5] + vz * M[9] + M[13]
                                                        tz = vx * M[2] + vy * M[6] + vz * M[10] + M[14]
                                                        acc = skin_accum[vi]
                                                        acc[0] += tx * wv
                                                        acc[1] += ty * wv
                                                        acc[2] += tz * wv
                                                        skin_wsum[vi] += wv
                                    _reset_buf()
                                    i = sub_ref[0]
                                    _skip_block(sub_ref)
                                    i = sub_ref[0]
                                    continue
                        i += 1

                    # Finalize skinned verts if skin_accum populated
                    verts_out = raw_verts
                    if skin_accum is not None and skin_wsum is not None:
                        verts_out = []
                        for vi, orig in enumerate(raw_verts):
                            ws_tot = skin_wsum[vi]
                            if ws_tot > 1e-6:
                                inv_w = 1.0 / ws_tot
                                acc = skin_accum[vi]
                                verts_out.append((acc[0] * inv_w, acc[1] * inv_w, acc[2] * inv_w))
                            else:
                                verts_out.append(orig)

                    face_mats_tri = [raw_face_mats[fi] if fi < len(raw_face_mats) else 0 for fi in face_orig_idx]
                    if raw_verts and faces:
                        meshes.append({
                            "name": mname,
                            "verts": verts_out,
                            "faces": faces,
                            "uvs": uvs,
                            "face_mats": face_mats_tri,
                            "mat_texs": mat_texs,
                            "weights": weights,
                            "frame_world_mat": mesh_frame_world,
                            "ancestor_frames": mesh_ancestors,
                        })
                    continue
            i += 1
        return meshes

    # Text XOF fallback (uses O(N) cursor over tokenize_xof_robust; un-flip r_mod's 1.0-v so caller sees raw DX UVs)
    import rig_remaining_crows_npcs as r_mod
    txt_meshes = r_mod.parse_xof_skin_meshes(xraw, bone_worlds_dx)
    for m in txt_meshes:
        if m.get("uvs"):
            m["uvs"] = [(u, 1.0 - v) for (u, v) in m["uvs"]]
    return txt_meshes


# ---------------------------------------------------------------------------
# Client Asset Discovery (Textures & Skin/Skeleton files)
# ---------------------------------------------------------------------------

def index_client_files(client_root: Path) -> dict[str, Any]:
    """Index data/skin, data/skeleton, data/skinobject/SkinObject.rcc, and textures/."""
    skin_dir = client_root / "data" / "skin"
    skel_dir = client_root / "data" / "skeleton"
    rcc_path = client_root / "data" / "skinobject" / "SkinObject.rcc"

    skin_files: dict[str, Path] = {}
    if skin_dir.is_dir():
        for p in skin_dir.iterdir():
            if p.is_file() and p.stat().st_size > 0 and p.suffix.lower() in (".x", ".mxf"):
                key = p.name.lower()
                skin_files[key] = p
                skin_files.setdefault(p.stem.lower() + ".x", p)
                skin_files.setdefault(p.stem.lower() + ".mxf", p)

    skel_files: dict[str, Path] = {}
    if skel_dir.is_dir():
        for p in skel_dir.iterdir():
            if p.is_file() and p.stat().st_size > 0 and p.suffix.lower() in (".x", ".mxf"):
                skel_files[p.name.lower()] = p
                skel_files.setdefault(p.stem.lower() + ".x", p)
                skel_files.setdefault(p.stem.lower() + ".mxf", p)
    # Also check data/skin for any skeletons stored there
    if skin_dir.is_dir():
        for p in skin_dir.iterdir():
            if p.is_file() and p.stat().st_size > 0 and p.suffix.lower() in (".x", ".mxf") and p.stem.lower().startswith("b_"):
                skel_files.setdefault(p.name.lower(), p)
                skel_files.setdefault(p.stem.lower() + ".x", p)
                skel_files.setdefault(p.stem.lower() + ".mxf", p)

    # Index textures — strictly prioritize textures/char (character skin/armor) BEFORE textures/item!
    tex_files: dict[str, Path] = {}
    tex_dirs = [
        client_root / "textures" / "char",
        client_root / "textures" / "Costum",
        client_root / "textures" / "afx",
        client_root / "textures" / "ajl_mod",
        client_root / "textures" / "bike",
        client_root / "textures" / "sohot",
        client_root / "textures" / "item",
        client_root / "textures" / "effect",
        client_root / "textures" / "mob",
        client_root / "textures",
        skin_dir,
    ]
    for td in tex_dirs:
        if not td.is_dir():
            continue
        for p in td.rglob("*"):
            if p.is_file() and p.stat().st_size > 0:
                ext = p.suffix.lower()
                if ext in (".dds", ".tga", ".bmp", ".png", ".jpg", ".mtf"):
                    tex_files.setdefault(p.name.lower(), p)
                    tex_files.setdefault(p.stem.lower(), p)

    rcc = zipfile.ZipFile(rcc_path, "r")
    rcc_map = {Path(n).name.lower(): n for n in rcc.namelist()}

    return {
        "skin_files": skin_files,
        "skel_files": skel_files,
        "tex_files": tex_files,
        "rcc": rcc,
        "rcc_map": rcc_map,
    }


def resolve_xfile_path(xname: str, idx: dict[str, Any]) -> Path | None:
    if not xname:
        return None
    low = Path(xname).name.lower()
    stem = Path(low).stem
    for cand in (low, stem + ".x", stem + ".mxf"):
        p = idx["skin_files"].get(cand)
        if p is not None and p.is_file() and p.stat().st_size > 0:
            return p
    return None


def resolve_skel_path(sname: str, idx: dict[str, Any]) -> Path | None:
    if not sname:
        return None
    low = Path(sname).name.lower()
    stem = Path(low).stem
    for cand in (low, stem + ".x", stem + ".mxf"):
        p = idx["skel_files"].get(cand)
        if p is not None and p.is_file() and p.stat().st_size > 0:
            return p
    return None


def resolve_tex_path(tname: str, idx: dict[str, Any]) -> Path | None:
    if not tname:
        return None
    low = Path(tname).name.lower()
    stem = Path(low).stem
    for cand in (low, stem):
        p = idx["tex_files"].get(cand)
        if p is not None and p.is_file() and p.stat().st_size > 0:
            return p
    return None


# ---------------------------------------------------------------------------
# Deduplicated Bake Plan Builder
# ---------------------------------------------------------------------------

def _tex_category_folder(cat: str) -> str:
    if cat == "BODY":
        return "/Game/RanChars/ArmorTex/Textures"
    if cat == "BODY_F":
        return "/Game/RanChars/ArmorTex/Textures"
    if cat == "BODY_PET":
        return "/Game/RanChars/Accessories/PetGear/Textures"
    if cat == "HEAD":
        return "/Game/RanChars/Gear/Textures"
    if cat == "WEAPON":
        return "/Game/RanChars/Weapons/Textures"
    if cat == "WING":
        return "/Game/RanChars/Accessories/Textures"
    if cat in ("ABF", "APS"):
        return "/Game/RanChars/Accessories/Textures"
    if cat in ("VCF", "VPS", "VEHICLE"):
        return "/Game/RanChars/Vehicles/Textures"
    return "/Game/RanChars/Gear/Textures"


def _mat_category_folder(cat: str) -> str:
    if cat in ("BODY", "BODY_F"):
        return "/Game/RanChars/ArmorTex/Materials"
    if cat == "BODY_PET":
        return "/Game/RanChars/Accessories/PetGear/Materials"
    if cat == "HEAD":
        return "/Game/RanChars/Gear/Materials"
    if cat == "WEAPON":
        return "/Game/RanChars/Weapons/Materials"
    if cat in ("WING", "ABF", "APS"):
        return "/Game/RanChars/Accessories/Materials"
    if cat in ("VCF", "VPS", "VEHICLE"):
        return "/Game/RanChars/Vehicles/Materials"
    return "/Game/RanChars/Gear/Materials"


def _mesh_ue_asset_path(kind: str, sig_stem: str) -> tuple[str, str, str]:
    """Return (dest_folder_ue, asset_name, expected_full_object_path)."""
    s = sanitize_ue_name(sig_stem)
    if kind == "BODY":
        aname = f"SKM_Armor_Cps_{s}"
        dest = f"/Game/RanChars/Armor/{aname}"
        obj = f"{dest}/{aname}/SkeletalMeshes/{aname}.{aname}"
        return dest, aname, obj
    if kind == "BODY_F":
        aname = f"SKM_FArmor_Cps_{s}"
        dest = f"/Game/RanChars/ArmorFemale/{aname}"
        obj = f"{dest}/{aname}/SkeletalMeshes/{aname}.{aname}"
        return dest, aname, obj
    if kind == "BODY_PET":
        aname = f"SKM_PetAcc_{s}"
        dest = f"/Game/RanChars/Accessories/PetGear/{aname}"
        obj = f"{dest}/{aname}/SkeletalMeshes/{aname}.{aname}"
        return dest, aname, obj
    if kind == "HEAD":
        aname = f"SM_Head_{s}"
        dest = "/Game/RanChars/Gear"
        return dest, aname, f"{dest}/{aname}.{aname}"
    if kind == "WEAPON":
        aname = f"SM_Weap_{s}"
        dest = "/Game/RanChars/Weapons/Skins"
        return dest, aname, f"{dest}/{aname}.{aname}"
    if kind == "WING":
        aname = f"SM_Wing_{s}"
        dest = "/Game/RanChars/Accessories"
        return dest, aname, f"{dest}/{aname}.{aname}"
    if kind == "ABF":
        aname = f"SM_Att_{s}"
        dest = "/Game/RanChars/Accessories"
        return dest, aname, f"{dest}/{aname}.{aname}"
    if kind == "APS":
        aname = f"SM_Aps_{s}"
        dest = "/Game/RanChars/Accessories"
        return dest, aname, f"{dest}/{aname}.{aname}"
    if kind == "VCF":
        aname = f"SKM_Vehicle_{s}"
        dest = f"/Game/RanChars/Vehicles/{s}"
        obj = f"{dest}/{aname}/SkeletalMeshes/{aname}.{aname}"
        return dest, aname, obj
    if kind == "VPS":
        aname = f"SM_Vps_{s}"
        dest = "/Game/RanChars/Vehicles/Parts"
        return dest, aname, f"{dest}/{aname}.{aname}"
    aname = f"SM_Gear_{s}"
    dest = "/Game/RanChars/Gear"
    return dest, aname, f"{dest}/{aname}.{aname}"


def _obj_path_to_uasset(root: Path, obj_path: str) -> Path:
    pkg = obj_path.split(".")[0]
    rel = pkg.removeprefix("/Game/")
    return root / "Content" / (rel + ".uasset")


def _find_existing_skm_uasset(root: Path, dest_folder_ue: str, aname: str) -> str | None:
    """Check both nested Interchange path and flat path on disk."""
    rel = dest_folder_ue.removeprefix("/Game/")
    base = root / "Content" / rel
    if not base.is_dir():
        return None
    cands = [
        base / aname / "SkeletalMeshes" / f"{aname}.uasset",
        base / f"{aname}.uasset",
    ]
    for c in cands:
        if c.is_file():
            pkg = "/Game/" + c.relative_to(root / "Content").with_suffix("").as_posix()
            return f"{pkg}.{c.stem}"
    return None


def _suit_to_category(suit: int) -> str:
    if suit == 0:
        return "HEAD"
    if suit in (1, 2, 3, 4):
        return "BODY"
    if suit == 5:
        return "WEAPON"
    if suit in (9, 10):
        return "PET_ACC"
    if suit in (11, 12, 13, 14, 15, 16, 17, 18):
        return "VEHICLE"
    return "WING"


def _is_broken_phase_f_uasset(p: Path, rebake_after_ts: float | None) -> bool:
    if rebake_after_ts is None or not p.is_file():
        return False
    try:
        return p.stat().st_mtime >= rebake_after_ts
    except OSError:
        return False


def build_bake_plan(
    client_root: Path,
    key_dir: Path,
    skip_existing: bool = True,
    rebake_after_ts: float | None = None,
    filter_stems: set[str] | None = None,
) -> dict[str, Any]:
    root = project_root()
    sys.path.insert(0, str(root / "Tools"))
    import sync_client_data as scd
    import bake_phase_c_assets as c_mod

    keys = scd.RuntimeKeyring(key_dir)
    aes = scd.AesEcbProvider()
    skin_key = c_mod.load_binary_skin_203_key(key_dir)
    idx = index_client_files(client_root)
    rcc: zipfile.ZipFile = idx["rcc"]
    rcc_map: dict[str, str] = idx["rcc_map"]

    # 1. Read existing ItemCpsMap.tsv
    cps_tsv = root / "Content" / "RanData" / "ItemCpsMap.tsv"
    existing_rows: list[dict[str, str]] = []
    existing_by_key: dict[str, dict[str, str]] = {}
    with open(cps_tsv, "r", encoding="utf-8", errors="replace") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            k = (row.get("Key") or "").strip()
            existing_rows.append(row)
            if k:
                existing_by_key[k] = row

    # 2. Scan ALL item.isf items for BOTH Male and Female (and Left-hand) wearing files!
    isf_items = parse_item_isf_extended(client_root, scd, keys, aes)
    isf_by_key: dict[str, dict[str, Any]] = {}
    new_isf_rows: list[dict[str, str]] = []
    needed_files: dict[str, str] = {}  # filename_lo -> preferred_category

    for it in isf_items:
        mid = it.get("main_id")
        sid = it.get("sub_id")
        if mid is None or sid is None:
            continue
        key_str = f"{mid},{sid}"
        suit = int(it.get("suit_type", -1))
        if not (0 <= suit <= 23):
            continue
        cat = _suit_to_category(suit)
        wr_m = Path(it.get("wear_r_m") or "").name.lower() if it.get("wear_r_m") else ""
        wr_f = Path(it.get("wear_r_f") or "").name.lower() if it.get("wear_r_f") else ""
        wl_m = Path(it.get("wear_l_m") or "").name.lower() if it.get("wear_l_m") else ""
        wl_f = Path(it.get("wear_l_f") or "").name.lower() if it.get("wear_l_f") else ""
        wr_any = wr_m or wr_f or (Path(it.get("wear_r") or "").name.lower() if it.get("wear_r") else "")
        wl_any = wl_m or wl_f or (Path(it.get("wear_l") or "").name.lower() if it.get("wear_l") else "")
        isf_by_key[key_str] = {
            "suit": suit,
            "cat": cat,
            "wr_m": wr_m,
            "wr_f": wr_f,
            "wl_m": wl_m,
            "wl_f": wl_f,
            "wr_any": wr_any,
            "wl_any": wl_any,
        }
        for cname in (wr_m, wr_f, wl_m, wl_f, wr_any, wl_any):
            if cname and cname in rcc_map:
                # Prefer BODY/HEAD/WEAPON/VEHICLE/WING over generic
                if cname not in needed_files:
                    needed_files[cname] = cat
        if key_str not in existing_by_key:
            prim = wr_m or wr_f or wr_any or wl_any
            if prim and prim in rcc_map:
                new_isf_rows.append({
                    "Key": key_str,
                    "CpsName": prim,
                    "AssetName": "",
                    "Category": cat,
                })

    # Also include every file already referenced by ItemCpsMap.tsv (needed when rebaking broken Phase F assets!)
    for r in existing_rows:
        k = (r.get("Key") or "").strip()
        cname = Path((r.get("CpsName") or "").strip()).name.lower()
        cat = isf_by_key[k]["cat"] if k in isf_by_key else (r.get("Category") or "BODY").strip().upper()
        if cname and cname in rcc_map:
            needed_files.setdefault(cname, cat)

    for fname_lo in sorted(rcc_map.keys()):
        ext = Path(fname_lo).suffix.lower()
        if ext in (".abl", ".abf", ".aps", ".vcf", ".vps"):
            if ext in (".vcf", ".vps"):
                needed_files.setdefault(fname_lo, "VEHICLE")
            else:
                needed_files.setdefault(fname_lo, "ACCESSORY")

    # 4. Parse all needed files from SkinObject.rcc and deduplicate by visual signature
    # Visual signature -> canonical bake task
    # For single piece (.cps/.aps/.vps): sig = (kind, skel_stem, xfile_stem, mesh_lo, tuple((tex_stem, alpha)...))
    # For multi piece (.abf/.vcf): sig = (kind, skel_stem, tuple(piece_sigs))
    piece_cache: dict[str, dict[str, Any] | None] = {}
    x_mat_cache: dict[str, dict[str, list[str]]] = {}

    def _parse_single_piece(fname_lo: str) -> dict[str, Any] | None:
        if fname_lo in piece_cache:
            return piece_cache[fname_lo]
        zname = rcc_map.get(fname_lo)
        if not zname:
            piece_cache[fname_lo] = None
            return None
        info = parse_piece_bytes(rcc.read(zname), scd, keys, aes)
        if not info:
            piece_cache[fname_lo] = None
            return None
        xp = resolve_xfile_path(info["xfile"], idx)
        if xp is None:
            piece_cache[fname_lo] = None
            return None
        xstem = xp.stem.lower()
        if xstem not in x_mat_cache:
            xraw = decrypt_mxf_or_x_bytes(xp, skin_key)
            x_mat_cache[xstem] = extract_xof_mesh_materials(xraw) if xraw else {}
        xmats = x_mat_cache[xstem]
        mlo = info["mesh_name"].split("[")[0].lower()
        fallback_texs = xmats.get(mlo) or xmats.get("") or []

        resolved_mats: list[dict[str, Any]] = []
        raw_mats = info["mat_texs"]
        if not raw_mats and fallback_texs:
            raw_mats = [(t, 0) for t in fallback_texs]
        for idx_m, (tname, aflag) in enumerate(raw_mats):
            eff_t = tname or (fallback_texs[idx_m] if idx_m < len(fallback_texs) else "")
            tp = resolve_tex_path(eff_t, idx) if eff_t else None
            resolved_mats.append({
                "tex_name": eff_t,
                "tex_stem": tp.stem.lower() if tp else "",
                "tex_path": str(tp) if tp else "",
                "alpha": 1 if aflag in (1, 2, 3, 4) else 0,
            })
        info["xfile_path"] = str(xp)
        info["xfile_stem"] = xstem
        info["skel_stem"] = Path(info["skel"]).stem.lower() if info["skel"] else ""
        skel_p = resolve_skel_path(info["skel"], idx) if info["skel"] else None
        info["skel_path"] = str(skel_p) if skel_p else ""
        info["resolved_mats"] = resolved_mats
        piece_cache[fname_lo] = info
        return info

    # First parse all .abl / .abf / .vcf to pull their referenced .aps/.vps/.cps pieces
    abl_records: dict[str, dict[str, Any]] = {}
    abf_records: dict[str, dict[str, Any]] = {}
    vcf_records: dict[str, dict[str, Any]] = {}

    for fname_lo in sorted(rcc_map.keys()):
        ext = Path(fname_lo).suffix.lower()
        if ext == ".abl":
            parsed = parse_abl_bytes(rcc.read(rcc_map[fname_lo]), scd, keys, aes)
            if parsed:
                abl_records[fname_lo] = parsed
        elif ext == ".abf":
            parsed = parse_abf_bytes(rcc.read(rcc_map[fname_lo]), scd, keys, aes)
            if parsed:
                abf_records[fname_lo] = parsed
        elif ext == ".vcf":
            parsed = parse_vcf_bytes(rcc.read(rcc_map[fname_lo]), scd, keys, aes)
            if parsed:
                vcf_records[fname_lo] = parsed

    # Deduplication registry: sig_key -> bake_job dict
    bake_jobs: dict[tuple, dict[str, Any]] = {}
    file_to_sig: dict[str, tuple] = {}
    skipped_missing: list[tuple[str, str]] = []

    def _piece_sig_tuple(pinfo: dict[str, Any]) -> tuple:
        return (
            pinfo["skel_stem"],
            pinfo["xfile_stem"],
            pinfo["mesh_name"].split("[")[0].lower(),
            tuple((m["tex_stem"], m["alpha"]) for m in pinfo["resolved_mats"]),
        )

    # A. Register .vcf vehicles first (ensuring 1 USkeleton per skel_stem)
    for vcf_lo, vdata in sorted(vcf_records.items()):
        sub_pieces = []
        for pname in vdata["pieces"]:
            pi = _parse_single_piece(Path(pname).name.lower())
            if pi:
                sub_pieces.append(pi)
        if not sub_pieces:
            skipped_missing.append((vcf_lo, "no_valid_pieces"))
            continue
        skel_name = vdata["skel_file"] or sub_pieces[0]["skel"]
        skel_stem = Path(skel_name).stem.lower() if skel_name else "b_vehicle"
        skel_p = resolve_skel_path(skel_name, idx)
        if skel_p is None:
            skipped_missing.append((vcf_lo, f"missing_skel:{skel_name}"))
            continue
        sig = ("VCF", skel_stem, round(float(vdata["scale"]), 3), tuple(_piece_sig_tuple(p) for p in sub_pieces))
        file_to_sig[vcf_lo] = sig
        if sig not in bake_jobs:
            veh_stem = Path(vcf_lo).stem.lower()
            dest, aname, obj = _mesh_ue_asset_path("VCF", veh_stem)
            bake_jobs[sig] = {
                "kind": "VCF",
                "sig_stem": veh_stem,
                "dest_ue": dest,
                "asset_name": aname,
                "object_path": obj,
                "skel_stem": skel_stem,
                "skel_path": str(skel_p),
                "scale": float(vdata["scale"]),
                "pieces": sub_pieces,
                "source_files": [vcf_lo],
            }
        else:
            bake_jobs[sig]["source_files"].append(vcf_lo)

    # B. Register .abf multi-piece attbones
    for abf_lo, adata in sorted(abf_records.items()):
        sub_pieces = []
        for pname in adata["pieces"]:
            pi = _parse_single_piece(Path(pname).name.lower())
            if pi:
                sub_pieces.append(pi)
        if not sub_pieces:
            skipped_missing.append((abf_lo, "no_valid_pieces"))
            continue
        skel_name = adata["skel_file"] or sub_pieces[0]["skel"]
        skel_stem = Path(skel_name).stem.lower() if skel_name else ""
        skel_p = resolve_skel_path(skel_name, idx) if skel_name else None
        sig = ("ABF", skel_stem, tuple(_piece_sig_tuple(p) for p in sub_pieces))
        file_to_sig[abf_lo] = sig
        if sig not in bake_jobs:
            abf_stem = Path(abf_lo).stem.lower()
            dest, aname, obj = _mesh_ue_asset_path("ABF", abf_stem)
            bake_jobs[sig] = {
                "kind": "ABF",
                "sig_stem": abf_stem,
                "dest_ue": dest,
                "asset_name": aname,
                "object_path": obj,
                "skel_stem": skel_stem,
                "skel_path": str(skel_p) if skel_p else "",
                "scale": 1.0,
                "pieces": sub_pieces,
                "source_files": [abf_lo],
            }
        else:
            bake_jobs[sig]["source_files"].append(abf_lo)

    # C. Register .aps, .vps, and all unmapped/item.isf .cps files
    for fname_lo, cat in sorted(needed_files.items()):
        ext = Path(fname_lo).suffix.lower()
        if ext in (".abl", ".abf", ".vcf"):
            continue
        pi = _parse_single_piece(fname_lo)
        if not pi:
            skipped_missing.append((fname_lo, "unparseable_or_missing_x"))
            continue

        # Determine UE bake kind:
        # CRITICAL v4.9.1 UNIFIED RIGGING RULE:
        # Every .cps skinned/parented to b_m.x or b_w.x (Armor, Headgear, .cps Weapons, .cps Wings!)
        # bakes as a SkeletalMesh sharing SKM_RanPlayer_Master_Skeleton (BODY) or
        # SKM_RanPlayer_Female_Skeleton (BODY_F) -> 1:1 RAN alignment via SetLeaderPoseComponent!
        skel_stem = pi["skel_stem"]
        if ext == ".vps":
            kind = "VPS"
        elif ext == ".aps":
            kind = "APS"
        elif skel_stem in ("b_w", "b_w2") and cat in ("BODY", "HEAD", "WEAPON", "WING"):
            kind = "BODY_F"
        elif skel_stem == "b_m" and cat in ("BODY", "HEAD", "WEAPON", "WING"):
            kind = "BODY"
        elif cat in ("BODY", "PET_ACC"):
            kind = "BODY_PET" if skel_stem else "HEAD"
        elif cat == "HEAD":
            kind = "HEAD"
        elif cat == "WEAPON":
            kind = "WEAPON"
        elif cat == "WING":
            kind = "WING"
        elif cat == "VEHICLE":
            kind = "VPS"
        else:
            kind = "HEAD"

        # Verify skeleton exists if skeletal bake
        if kind in ("BODY", "BODY_F", "BODY_PET") and not pi["skel_path"]:
            skipped_missing.append((fname_lo, f"missing_skel:{pi['skel']}"))
            continue

        sig = (kind,) + _piece_sig_tuple(pi)
        file_to_sig[fname_lo] = sig
        if sig not in bake_jobs:
            fstem = Path(fname_lo).stem.lower()
            dest, aname, obj = _mesh_ue_asset_path(kind, fstem)
            bake_jobs[sig] = {
                "kind": kind,
                "sig_stem": fstem,
                "dest_ue": dest,
                "asset_name": aname,
                "object_path": obj,
                "skel_stem": skel_stem,
                "skel_path": pi["skel_path"],
                "scale": 1.0,
                "pieces": [pi],
                "source_files": [fname_lo],
            }
        else:
            bake_jobs[sig]["source_files"].append(fname_lo)

    # 5. Check which bake_jobs already exist in UE Content/ (and whether they need Phase F repair rebake!)
    # Also force-rebake ALL suit_type==5 (.cps weapon) SKMs so even Phase D rigid weapons get exact frame_world_mat hand binding!
    weapon_file_set: set[str] = set()
    for _k, _meta in isf_by_key.items():
        if _meta.get("suit") == 5:
            for _wf in (_meta.get("wr_m"), _meta.get("wr_f"), _meta.get("wl_m"), _meta.get("wl_f"), _meta.get("wr_any"), _meta.get("wl_any")):
                if _wf:
                    weapon_file_set.add(_wf)

    pending_jobs: list[dict[str, Any]] = []
    already_existing = 0
    rebake_flagged = 0
    for sig, job in bake_jobs.items():
        if filter_stems:
            st_lo = job["sig_stem"].lower()
            an_lo = job["asset_name"].lower()
            src_hit = any(Path(sf).stem.lower() in filter_stems for sf in job.get("source_files", []))
            if st_lo not in filter_stems and an_lo not in filter_stems and not src_hit:
                continue
        is_weap_skm = job["kind"] in ("BODY", "BODY_F") and any(sf in weapon_file_set for sf in job.get("source_files", []))
        if job["kind"] in ("BODY", "BODY_F", "BODY_PET", "VCF"):
            found_obj = _find_existing_skm_uasset(root, job["dest_ue"], job["asset_name"])
            if found_obj:
                job["object_path"] = found_obj
                uasset_p = _obj_path_to_uasset(root, found_obj)
                if _is_broken_phase_f_uasset(uasset_p, rebake_after_ts) or (rebake_after_ts is not None and is_weap_skm):
                    job["must_rebake_mtime"] = uasset_p.stat().st_mtime
                    rebake_flagged += 1
                    pending_jobs.append(job)
                    continue
                if skip_existing and not filter_stems:
                    already_existing += 1
                    continue
                if uasset_p.is_file():
                    job["must_rebake_mtime"] = uasset_p.stat().st_mtime
        else:
            uasset_p = _obj_path_to_uasset(root, job["object_path"])
            if uasset_p.is_file():
                if _is_broken_phase_f_uasset(uasset_p, rebake_after_ts):
                    job["must_rebake_mtime"] = uasset_p.stat().st_mtime
                    rebake_flagged += 1
                    pending_jobs.append(job)
                    continue
                if skip_existing and not filter_stems:
                    already_existing += 1
                    continue
                job["must_rebake_mtime"] = uasset_p.stat().st_mtime
        pending_jobs.append(job)

    # Deterministic order: VCFs sorted by skel_stem first (so shared USkeletons are created cleanly!), then BODY_F/BODY, then rest
    kind_order = {"VCF": 0, "BODY_F": 1, "BODY": 2, "WEAPON": 3, "HEAD": 4, "WING": 5, "ABF": 6, "APS": 7, "VPS": 8, "BODY_PET": 9}
    pending_jobs.sort(key=lambda j: (kind_order.get(j["kind"], 99), j["skel_stem"], j["sig_stem"]))

    plan = {
        "total_unique_jobs": len(bake_jobs),
        "already_existing": already_existing,
        "rebake_flagged": rebake_flagged,
        "pending_jobs_count": len(pending_jobs),
        "skipped_missing_count": len(skipped_missing),
        "skipped_missing_sample": skipped_missing[:30],
        "new_isf_rows_count": len(new_isf_rows),
        "isf_by_key": isf_by_key,
        "jobs": pending_jobs,
        "all_jobs_map": {
            fn: {
                "kind": bake_jobs[sig]["kind"],
                "object_path": bake_jobs[sig]["object_path"],
                "dest_ue": bake_jobs[sig]["dest_ue"],
                "asset_name": bake_jobs[sig]["asset_name"],
                "skel_stem": bake_jobs[sig]["skel_stem"],
            }
            for fn, sig in file_to_sig.items()
        },
        "abl_records": abl_records,
        "abf_records": abf_records,
        "vcf_records": vcf_records,
        "new_isf_rows": new_isf_rows,
    }
    return plan


# ---------------------------------------------------------------------------
# Blender 5.2 Worker (Runs inside blender.exe -b --python)
# ---------------------------------------------------------------------------

def _blender_worker(manifest_path: Path) -> None:
    import bpy
    from mathutils import Matrix, Vector

    root = project_root()
    sys.path.insert(0, str(root / "Tools"))
    import bake_phase_c_assets as c_mod
    import bake_phase_d_assets as d_mod
    import rig_remaining_crows_npcs as r_mod

    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    key_dir = Path(manifest["key_dir"])
    skin_key = c_mod.load_binary_skin_203_key(key_dir)
    tex_key = c_mod.load_binary_texture_203_key(key_dir)
    legacy_tex_key = r_mod.load_legacy_texture_203_key(str(key_dir))

    tex_out_dir = Path(manifest["tex_dir"])
    fbx_out_dir = Path(manifest["fbx_dir"])
    tex_out_dir.mkdir(parents=True, exist_ok=True)
    fbx_out_dir.mkdir(parents=True, exist_ok=True)

    # 1. Convert staged textures -> PNG (or copy PNG directly / fallback DDS for UE import)
    for titem in manifest.get("textures", []):
        out_png = Path(titem["png_path"])
        out_dds = out_png.with_suffix(".dds")
        if out_png.is_file() or out_dds.is_file():
            continue
        src = Path(titem["src_path"])
        if not src.is_file():
            continue
        tmp_img = None
        try:
            if src.suffix.lower() == ".mtf":
                dec, dec_ext = r_mod.decrypt_mtf_bytes(src, tex_key, legacy_tex_key)
                head = dec[:8]
            else:
                dec = src.read_bytes()
                head = dec[:8]

            if head.startswith(b"\x89PNG\r\n\x1a\n"):
                out_png.write_bytes(dec)
                continue

            if head.startswith(b"DDS "):
                ext = ".dds"
            elif head.startswith(b"\xff\xd8\xff"):
                ext = ".jpg"
            elif head.startswith(b"BM"):
                ext = ".bmp"
            else:
                ext = src.suffix.lower() if src.suffix.lower() != ".mtf" else ".tga"

            tmp_img = out_png.with_name("_tmp_" + out_png.stem + ext)
            tmp_img.write_bytes(dec)
            img = bpy.data.images.load(str(tmp_img), check_existing=False)
            # Trigger pixel decode check before saving
            _ = img.size[0]
            img.file_format = "PNG"
            img.filepath_raw = str(out_png)
            img.save()
            bpy.data.images.remove(img)
        except Exception as exc:
            if tmp_img is not None and tmp_img.is_file() and tmp_img.suffix.lower() == ".dds":
                shutil.copyfile(tmp_img, out_dds)
                print(f"[BlenderTexFallbackDDS] {src.name} -> {out_dds.name}")
            else:
                print(f"[BlenderTexWarn] {src.name}: {exc}")
        finally:
            if tmp_img is not None and tmp_img.exists():
                tmp_img.unlink(missing_ok=True)

    def _clear_scene() -> None:
        bpy.ops.wm.read_factory_settings(use_empty=True)

    def _dx_to_bl(pt: tuple[float, float, float], sc: float, off_ue: tuple[float, float, float] = (0.0, 0.0, 0.0)) -> tuple[float, float, float]:
        # Scale in meters inside Blender (Blender 1m * FBX global_scale 1.0 + UE cm import = 100? Wait!)
        # In Phase C/D: vertices are written in cm (e.g. z=180.0) and Blender unit_settings or global_scale=0.01?
        # Look at MASTER_BONES['M']['Bip01_Head'] = ((0.1366, -1.503, 160.946), ..., 0.093048)!
        # Coordinates are in cm directly with FBX export scale = 0.01 or Scene scale 0.01 (or cm values with global_scale=0.01)!
        # Let's match rig_remaining_crows_npcs.py / bake_phase_d_assets.py exact FBX export scale:
        # In rig_remaining_crows_npcs.py: coords in cm -> Blender scene unit_settings.scale_length = 0.01, export_scene.fbx(global_scale=1.0)
        return (pt[0] * sc + off_ue[0], pt[2] * sc + off_ue[1], pt[1] * sc + off_ue[2])

    def _inv_mat4(m16: tuple[float, ...]) -> tuple[float, ...]:
        rows = [list(m16[r * 4:(r + 1) * 4]) for r in range(4)]
        mat = Matrix(rows).transposed()
        inv = mat.inverted_safe()
        t = inv.transposed()
        return tuple(float(t[r][c]) for r in range(4) for c in range(4))

    def _xform_pt(pt: tuple[float, float, float], m16: tuple[float, ...]) -> tuple[float, float, float]:
        x, y, z = pt
        return (
            x * m16[0] + y * m16[4] + z * m16[8] + m16[12],
            x * m16[1] + y * m16[5] + z * m16[9] + m16[13],
            x * m16[2] + y * m16[6] + z * m16[10] + m16[14],
        )

    skel_cache: dict[str, tuple[list[str], dict[str, str | None], dict[str, tuple[float, ...]], dict[str, tuple[float, ...]]]] = {}

    def _get_skel(sp_str: str):
        if not sp_str:
            return None
        if sp_str in skel_cache:
            return skel_cache[sp_str]
        sraw = r_mod.decrypt_mxf_or_x_bytes(Path(sp_str), skin_key)
        if not sraw:
            return None
        frames = c_mod.parse_xof_frame_hierarchy(sraw)
        if not frames:
            return None
        order: list[str] = []
        parent_map: dict[str, str | None] = {}
        local_mats: dict[str, tuple[float, ...]] = {}
        world_mats: dict[str, tuple[float, ...]] = {}
        worlds_idx: list[tuple[float, ...]] = []
        for f in frames:
            bname = f["name"]
            pidx = f["parent_index"]
            lmat = f["mat"]
            wmat = r_mod._mul4_dx(lmat, worlds_idx[pidx]) if pidx >= 0 else lmat
            worlds_idx.append(wmat)
            order.append(bname)
            parent_map[bname] = frames[pidx]["name"] if pidx >= 0 else None
            local_mats[bname] = lmat
            world_mats[bname] = wmat
        res = (order, parent_map, local_mats, world_mats)
        skel_cache[sp_str] = res
        return res

    # 2. Export Meshes -> FBX (cache parsed XOF meshes across jobs in batch!)
    xmesh_cache_global: dict[tuple[str, str], list[dict[str, Any]]] = {}
    exported = 0
    for job in manifest.get("jobs", []):
        kind = job["kind"]
        fbx_path = Path(job["fbx_path"])
        fbx_path.parent.mkdir(parents=True, exist_ok=True)
        _clear_scene()
        bpy.context.scene.unit_settings.system = "METRIC"
        bpy.context.scene.unit_settings.scale_length = 0.01

        try:
            is_skeletal = kind in ("BODY", "BODY_F", "BODY_PET", "VCF")
            if is_skeletal:
                if kind == "BODY":
                    sc = MALE_SCALE_CM
                    off_ue = d_mod.BODY_OFFSET_UE["M"]
                    mbones = d_mod.MASTER_BONES["M"]
                elif kind == "BODY_F":
                    sc = FEMALE_SCALE_CM
                    off_ue = d_mod.BODY_OFFSET_UE["F"]
                    mbones = d_mod.MASTER_BONES["F"]
                elif kind == "VCF":
                    sc = 18.5 * float(job.get("scale", 1.0))
                    off_ue = (0.0, 0.0, 0.0)
                    mbones = None
                else:  # BODY_PET
                    sc = 10.0
                    off_ue = (0.0, 0.0, 0.0)
                    mbones = None

                arm_data = bpy.data.armatures.new("ArmatureData")
                arm_obj = bpy.data.objects.new("Armature", arm_data)
                bpy.context.collection.objects.link(arm_obj)
                bpy.context.view_layer.objects.active = arm_obj
                bpy.ops.object.mode_set(mode="EDIT")

                bone_map_lo: dict[str, str] = {}
                bone_world_bl: dict[str, Vector] = {}
                scene_pos_bl = Vector((0.0, 0.0, 0.0))
                sc_root = 1.0
                skel_parent_map_lo: dict[str, str | None] = {}

                if mbones is not None:
                    # EXACT Phase D verified SKM_RanPlayer_Master / SKM_RanPlayer_Female RefPose!
                    # EditBones sit in unscaled Armature space; arm_obj carries scene_pos_bl & sc_root!
                    from mathutils import Quaternion
                    sp_ue, _, sc_root = mbones["Scene_Root"]
                    scene_pos_bl = Vector((sp_ue[0], -sp_ue[1], sp_ue[2]))
                    parent_lookup = {
                        "Scene_Root": None,
                        "Bip01": "Scene_Root",
                        "Bip01_Pelvis": "Bip01",
                        "Bip01_Spine": "Bip01_Pelvis",
                        "Bip01_Spine1": "Bip01_Spine",
                        "Bip01_Spine2": "Bip01_Spine1",
                        "Bip01_Neck": "Bip01_Spine2",
                        "Bip01_Head": "Bip01_Neck",
                        "Bip01_L_Clavicle": "Bip01_Neck",
                        "Bip01_L_UpperArm": "Bip01_L_Clavicle",
                        "Bip01_L_Forearm": "Bip01_L_UpperArm",
                        "Bip01_L_Hand": "Bip01_L_Forearm",
                        "Bip01_R_Clavicle": "Bip01_Neck",
                        "Bip01_R_UpperArm": "Bip01_R_Clavicle",
                        "Bip01_R_Forearm": "Bip01_R_UpperArm",
                        "Bip01_R_Hand": "Bip01_R_Forearm",
                        "Bip01_L_Thigh": "Bip01_Spine",
                        "Bip01_L_Calf": "Bip01_L_Thigh",
                        "Bip01_L_Foot": "Bip01_L_Calf",
                        "Bip01_R_Thigh": "Bip01_Spine",
                        "Bip01_R_Calf": "Bip01_R_Thigh",
                        "Bip01_R_Foot": "Bip01_R_Calf",
                        "Bip01_L_Finger0": "Bip01_L_Hand", "Bip01_L_Finger01": "Bip01_L_Finger0", "Bip01_L_Finger02": "Bip01_L_Finger01",
                        "Bip01_L_Finger1": "Bip01_L_Hand", "Bip01_L_Finger11": "Bip01_L_Finger1",
                        "Bip01_L_Finger2": "Bip01_L_Hand", "Bip01_L_Finger21": "Bip01_L_Finger2",
                        "Bip01_L_Finger3": "Bip01_L_Hand", "Bip01_L_Finger31": "Bip01_L_Finger3",
                        "Bip01_L_Finger4": "Bip01_L_Hand", "Bip01_L_Finger41": "Bip01_L_Finger4",
                        "Bip01_R_Finger0": "Bip01_R_Hand", "Bip01_R_Finger01": "Bip01_R_Finger0", "Bip01_R_Finger02": "Bip01_R_Finger01",
                        "Bip01_R_Finger1": "Bip01_R_Hand", "Bip01_R_Finger11": "Bip01_R_Finger1",
                        "Bip01_R_Finger2": "Bip01_R_Hand", "Bip01_R_Finger21": "Bip01_R_Finger2",
                        "Bip01_R_Finger3": "Bip01_R_Hand", "Bip01_R_Finger31": "Bip01_R_Finger3",
                        "Bip01_R_Finger4": "Bip01_R_Hand", "Bip01_R_Finger41": "Bip01_R_Finger4",
                    }
                    ebones: dict[str, Any] = {}
                    for bname, (p_ue, q_ue, _sc_b) in mbones.items():
                        if bname not in parent_lookup:
                            continue
                        t_bl = Vector((p_ue[0], -p_ue[1], p_ue[2]))
                        bone_world_bl[bname] = t_bl
                        q_bl = Quaternion((q_ue[3], -q_ue[0], q_ue[1], -q_ue[2])).normalized()
                        head = (t_bl - scene_pos_bl) / sc_root
                        rot3 = q_bl.to_matrix()
                        eb = arm_data.edit_bones.new(bname)
                        eb.head = head
                        eb.tail = head + (rot3 @ Vector((0.0, 1.0, 0.0))) * 5.0
                        eb.align_roll(rot3 @ Vector((0.0, 0.0, 1.0)))
                        ebones[bname] = eb
                        bone_map_lo[bname.lower()] = bname
                    for bname, pname in parent_lookup.items():
                        if bname in ebones and pname and pname in ebones:
                            ebones[bname].parent = ebones[pname]
                        if bname in ebones:
                            ebones[bname].use_connect = False
                    # Pre-load b_m / b_w frame hierarchy to remap helper/weapon bones (gum/whal/stick/Bone*/cloth_bone*) -> nearest core bone
                    sk_res_full = _get_skel(job.get("skel_path", ""))
                    if sk_res_full:
                        for fn_b, pn_b in sk_res_full[1].items():
                            skel_parent_map_lo[fn_b.lower()] = pn_b.lower() if pn_b else None
                else:
                    sk_res = _get_skel(job["skel_path"])
                    if not sk_res:
                        raise RuntimeError(f"Missing skeleton {job['skel_path']}")
                    order, parent_map, _local, bworld = sk_res
                    ebones = {}
                    if not order or order[0].lower() != "scene_root":
                        sr = arm_data.edit_bones.new("Scene_Root")
                        sr.head = (0.0, 0.0, 0.0)
                        sr.tail = (0.0, 5.0, 0.0)
                        ebones["Scene_Root"] = sr
                    for bname in order:
                        m = bworld.get(bname)
                        if m is None:
                            continue
                        hx, hy, hz = _dx_to_bl((m[12], m[13], m[14]), sc, off_ue)
                        eb = arm_data.edit_bones.new(bname)
                        eb.head = (hx, hy, hz)
                        eb.tail = (hx, hy + 5.0, hz)
                        ebones[bname] = eb
                        bone_map_lo[bname.lower()] = bname
                    for bname in order:
                        if bname not in ebones:
                            continue
                        pname = parent_map.get(bname)
                        if pname and pname in ebones:
                            ebones[bname].parent = ebones[pname]
                        elif "Scene_Root" in ebones and bname != "Scene_Root":
                            ebones[bname].parent = ebones["Scene_Root"]

                bpy.ops.object.mode_set(mode="OBJECT")
                if mbones is not None:
                    arm_obj.location = scene_pos_bl
                    arm_obj.scale = (sc_root, sc_root, sc_root)

                fallback_bone = bone_map_lo.get("bip01_pelvis") or bone_map_lo.get("bip01") or next(iter(bone_map_lo.values()))

                def _remap_bone(raw_bname: str) -> str:
                    cur = raw_bname.lower()
                    if cur in bone_map_lo:
                        return bone_map_lo[cur]
                    # Explicit fast-path for RAN weapon dummy bones
                    if cur in ("gum", "stick", "r_gun", "two_sword01_dummy", "two_sword01_r", "union_dummy", "circle_knife", "bone36", "bone39"):
                        return bone_map_lo.get("bip01_r_hand", fallback_bone)
                    if cur in ("whal", "l_gun", "sickle", "two_sword02_dummy", "two_sword02_l", "bone38", "bone42"):
                        return bone_map_lo.get("bip01_l_hand", fallback_bone)
                    if cur in ("bip01_l_toe0", "bip01_l_toe0nub"):
                        return bone_map_lo.get("bip01_l_foot", fallback_bone)
                    if cur in ("bip01_r_toe0", "bip01_r_toe0nub"):
                        return bone_map_lo.get("bip01_r_foot", fallback_bone)
                    if cur in ("bip01_headnub",):
                        return bone_map_lo.get("bip01_head", fallback_bone)
                    # Walk up b_m/b_w skeleton hierarchy to nearest core ancestor
                    visited_b: set[str] = set()
                    while cur and cur not in visited_b:
                        visited_b.add(cur)
                        if cur in bone_map_lo:
                            return bone_map_lo[cur]
                        cur = skel_parent_map_lo.get(cur, "")
                    return fallback_bone

                # Build mesh objects from all pieces (deduplicate sub-meshes across multi-piece jobs)
                created_objs = [arm_obj]
                seen_submeshes: set[tuple[str, int]] = set()
                off_x, off_y, off_z = off_ue
                for pidx, pinfo in enumerate(job["pieces"]):
                    sk_key = pinfo["skel_path"] or job["skel_path"]
                    sk_res = _get_skel(sk_key)
                    bworld = sk_res[3] if sk_res else {}
                    cache_k = (pinfo["xfile_path"], sk_key)
                    if cache_k not in xmesh_cache_global:
                        xraw = decrypt_mxf_or_x_bytes(Path(pinfo["xfile_path"]), skin_key)
                        xmesh_cache_global[cache_k] = parse_xof_skin_meshes_fast(xraw, bworld) if xraw else []
                    meshes = xmesh_cache_global[cache_k]
                    target = pinfo["mesh_name"].split("[")[0].lower()
                    sel_pairs = [(gi, m) for gi, m in enumerate(meshes) if m["name"].split("[")[0].lower() == target]
                    if not sel_pairs and target:
                        sel_pairs = [(gi, m) for gi, m in enumerate(meshes) if target in m["name"].split("[")[0].lower()]
                    if not sel_pairs:
                        sel_pairs = [(gi, m) for gi, m in enumerate(meshes) if (gi == pidx or len(meshes) == 1)] or list(enumerate(meshes))
                    for midx, (gi, m) in enumerate(sel_pairs):
                        sub_k = (pinfo["xfile_path"], gi)
                        if sub_k in seen_submeshes:
                            continue
                        seen_submeshes.add(sub_k)
                        verts_dx = m.get("verts", [])
                        raw_faces = m.get("faces", [])
                        if not verts_dx or not raw_faces:
                            continue

                        # Handle rigid unskinned .cps weapons/hats/accessories parented under a skeleton Frame (e.g. gum/whal/stick/Bip01_Head)!
                        weights_by_bone = dict(m.get("weights", {}))
                        flip_winding = True
                        if not weights_by_bone and mbones is not None:
                            fwm = m.get("frame_world_mat")
                            ancs = m.get("ancestor_frames", [])
                            if fwm is not None:
                                det3_fwm = (
                                    fwm[0] * (fwm[5] * fwm[10] - fwm[6] * fwm[9])
                                    - fwm[1] * (fwm[4] * fwm[10] - fwm[6] * fwm[8])
                                    + fwm[2] * (fwm[4] * fwm[9] - fwm[5] * fwm[8])
                                )
                                if det3_fwm < 0.0:
                                    flip_winding = False
                                verts_dx = [_xform_pt(v, fwm) for v in verts_dx]
                            bound_bone = None
                            for anc in ancs:
                                al = anc.lower()
                                if al in bone_map_lo or al in ("gum", "whal", "stick", "r_gun", "l_gun", "sickle", "two_sword01_dummy", "two_sword02_dummy"):
                                    bound_bone = _remap_bone(anc)
                                    break
                            if bound_bone:
                                weights_by_bone = {bound_bone: [(vi, 1.0) for vi in range(len(verts_dx))]}

                        # Exact Phase D UE->Blender coordinates & outward winding flip (v0, v2, v1)!
                        if mbones is not None:
                            verts_world_bl = [Vector((sc * vx + off_x, sc * vz - off_y, sc * vy + off_z)) for (vx, vy, vz) in verts_dx]
                            bl_verts = [((vw.x - scene_pos_bl.x) / sc_root, (vw.y - scene_pos_bl.y) / sc_root, (vw.z - scene_pos_bl.z) / sc_root) for vw in verts_world_bl]
                        else:
                            verts_world_bl = [Vector(_dx_to_bl(v, sc, off_ue)) for v in verts_dx]
                            bl_verts = [(vw.x, vw.y, vw.z) for vw in verts_world_bl]

                        # Flip DX left-handed winding -> Blender right-handed outward normals (auto-cancels if mirrored fwm det<0)!
                        flipped_faces = [
                            ((f[0], f[2], f[1]) if flip_winding else (f[0], f[1], f[2]))
                            for f in raw_faces if len(f) >= 3 and len({f[0], f[1], f[2]}) == 3
                        ]
                        valid_mat_idxs = [
                            m.get("face_mats", m.get("face_mat_ids", []))[fi]
                            if fi < len(m.get("face_mats", m.get("face_mat_ids", []))) else 0
                            for fi, f in enumerate(raw_faces)
                            if len(f) >= 3 and len({f[0], f[1], f[2]}) == 3
                        ]
                        if not flipped_faces:
                            continue

                        me = bpy.data.meshes.new(f"{job['asset_name']}_{pidx}_{midx}")
                        me.from_pydata(bl_verts, [], flipped_faces)
                        # UVs
                        uvs = m.get("uvs", [])
                        if uvs and len(uvs) == len(verts_dx):
                            uv_layer = me.uv_layers.new(name="UVMap")
                            for poly in me.polygons:
                                poly.use_smooth = True
                                for li in poly.loop_indices:
                                    vi = me.loops[li].vertex_index
                                    u, v = uvs[vi]
                                    uv_layer.data[li].uv = (u, 1.0 - v)
                        else:
                            for poly in me.polygons:
                                poly.use_smooth = True
                        # Material slots matching piece resolved_mats
                        mats_meta = pinfo.get("resolved_mats", [])
                        num_slots = max([1, len(mats_meta)] + ([max(valid_mat_idxs) + 1] if valid_mat_idxs else []))
                        for si in range(num_slots):
                            mat_name = f"Mat_{si}"
                            if si < len(mats_meta) and mats_meta[si].get("tex_stem"):
                                mat_name = f"MI_{mats_meta[si]['tex_stem']}"
                            bmat = bpy.data.materials.new(name=mat_name)
                            me.materials.append(bmat)
                        if valid_mat_idxs and len(valid_mat_idxs) == len(me.polygons):
                            for poly, mid_val in zip(me.polygons, valid_mat_idxs):
                                poly.material_index = max(0, min(mid_val, num_slots - 1))

                        me.validate(verbose=False)
                        me.update()
                        obj = bpy.data.objects.new(me.name, me)
                        bpy.context.collection.objects.link(obj)

                        # Rigid/unweighted fallback: bind to nearest core bone by centroid (Phase D lines 1409-1419)
                        if not weights_by_bone and mbones is not None and verts_world_bl:
                            cent = sum(verts_world_bl, Vector((0.0, 0.0, 0.0))) / float(len(verts_world_bl))
                            nearest_b = min(
                                (bn for bn in bone_world_bl if bn not in ("Scene_Root", "Bip01")),
                                key=lambda bn: (bone_world_bl[bn] - cent).length_squared,
                                default=fallback_bone,
                            )
                            weights_by_bone = {nearest_b: [(vi, 1.0) for vi in range(len(verts_dx))]}

                        # Accumulate remapped vertex weights cleanly
                        merged_weights: dict[str, dict[int, float]] = {}
                        assigned_verts: set[int] = set()
                        for bname, vw_list in weights_by_bone.items():
                            tbone = _remap_bone(bname)
                            bmap = merged_weights.setdefault(tbone, {})
                            for vi, w in vw_list:
                                if w > 0.0 and 0 <= vi < len(verts_dx):
                                    bmap[vi] = bmap.get(vi, 0.0) + float(w)
                                    assigned_verts.add(vi)
                        for tbone, bmap in merged_weights.items():
                            vg = obj.vertex_groups.get(tbone) or obj.vertex_groups.new(name=tbone)
                            by_w: dict[float, list[int]] = {}
                            for vi, w_val in bmap.items():
                                by_w.setdefault(round(w_val, 4), []).append(vi)
                            for w_val, vis in by_w.items():
                                vg.add(vis, w_val, "REPLACE")
                        # Guard unweighted vertices -> fallback bone
                        unassigned = [vi for vi in range(len(verts_dx)) if vi not in assigned_verts]
                        if unassigned:
                            vg = obj.vertex_groups.get(fallback_bone) or obj.vertex_groups.new(name=fallback_bone)
                            vg.add(unassigned, 1.0, "REPLACE")

                        obj.parent = arm_obj
                        mod = obj.modifiers.new("Armature", "ARMATURE")
                        mod.object = arm_obj
                        created_objs.append(obj)

                if len(created_objs) <= 1:
                    raise RuntimeError("No valid mesh geometry parsed")

                bpy.ops.object.select_all(action="DESELECT")
                for o in created_objs:
                    o.select_set(True)
                bpy.context.view_layer.objects.active = arm_obj
                bpy.ops.export_scene.fbx(
                    filepath=str(fbx_path),
                    use_selection=True,
                    object_types={"ARMATURE", "MESH"},
                    axis_forward="-Y",
                    axis_up="Z",
                    global_scale=1.0,
                    apply_unit_scale=True,
                    apply_scale_options="FBX_SCALE_NONE",
                    use_mesh_modifiers=True,
                    mesh_smooth_type="FACE",
                    add_leaf_bones=False,
                    bake_anim=False,
                )
            else:
                # StaticMesh export (HEAD, WEAPON, WING, ABF, APS, VPS) — with flipped outward winding!
                sc = VPS_SCALE_CM if kind == "VPS" else STATIC_MESH_SCALE_CM
                created_objs = []
                seen_submeshes_st: set[tuple[str, int]] = set()
                for pidx, pinfo in enumerate(job["pieces"]):
                    sk_key = pinfo["skel_path"] or job["skel_path"]
                    sk_res = _get_skel(sk_key)
                    bworld = sk_res[3] if sk_res else {}
                    cache_k = (pinfo["xfile_path"], sk_key)
                    if cache_k not in xmesh_cache_global:
                        xraw = decrypt_mxf_or_x_bytes(Path(pinfo["xfile_path"]), skin_key)
                        xmesh_cache_global[cache_k] = parse_xof_skin_meshes_fast(xraw, bworld) if xraw else []
                    meshes = xmesh_cache_global[cache_k]
                    target = pinfo["mesh_name"].split("[")[0].lower()
                    sel_pairs = [(gi, m) for gi, m in enumerate(meshes) if m["name"].split("[")[0].lower() == target]
                    if not sel_pairs and target:
                        sel_pairs = [(gi, m) for gi, m in enumerate(meshes) if target in m["name"].split("[")[0].lower()]
                    if not sel_pairs:
                        sel_pairs = [(gi, m) for gi, m in enumerate(meshes) if (gi == pidx or len(meshes) == 1)] or list(enumerate(meshes))
                    for midx, (gi, m) in enumerate(sel_pairs):
                        sub_k = (pinfo["xfile_path"], gi)
                        if sub_k in seen_submeshes_st:
                            continue
                        seen_submeshes_st.add(sub_k)
                        verts_dx = m.get("verts", [])
                        raw_faces = m.get("faces", [])
                        if not verts_dx or not raw_faces:
                            continue

                        # For HEAD/WEAPON bound to a specific player bone, localize around dominant bone if present
                        inv_m = None
                        if kind in ("HEAD", "WEAPON") and bworld and m.get("weights"):
                            best_b = max(m["weights"].items(), key=lambda kv: sum(w for _, w in kv[1]))[0]
                            bm = bworld.get(best_b)
                            if bm is not None and any(k in best_b.lower() for k in ("head", "hand", "weapon", "slot", "gum", "whal", "stick", "gun", "sickle")):
                                inv_m = _inv_mat4(bm)

                        pts = [_xform_pt(v, inv_m) for v in verts_dx] if inv_m else verts_dx
                        bl_verts = [_dx_to_bl(v, sc) for v in pts]
                        # Flip DX left-handed winding -> Blender right-handed outward normals!
                        flipped_faces = [(f[0], f[2], f[1]) for f in raw_faces if len(f) >= 3 and len({f[0], f[1], f[2]}) == 3]
                        valid_mat_idxs = [
                            m.get("face_mats", m.get("face_mat_ids", []))[fi]
                            if fi < len(m.get("face_mats", m.get("face_mat_ids", []))) else 0
                            for fi, f in enumerate(raw_faces)
                            if len(f) >= 3 and len({f[0], f[1], f[2]}) == 3
                        ]
                        if not flipped_faces:
                            continue
                        me = bpy.data.meshes.new(f"{job['asset_name']}_{pidx}_{midx}")
                        me.from_pydata(bl_verts, [], flipped_faces)
                        uvs = m.get("uvs", [])
                        if uvs and len(uvs) == len(verts_dx):
                            uv_layer = me.uv_layers.new(name="UVMap")
                            for poly in me.polygons:
                                poly.use_smooth = True
                                for li in poly.loop_indices:
                                    vi = me.loops[li].vertex_index
                                    u, v = uvs[vi]
                                    uv_layer.data[li].uv = (u, 1.0 - v)
                        else:
                            for poly in me.polygons:
                                poly.use_smooth = True
                        mats_meta = pinfo.get("resolved_mats", [])
                        num_slots = max([1, len(mats_meta)] + ([max(valid_mat_idxs) + 1] if valid_mat_idxs else []))
                        for si in range(num_slots):
                            mat_name = f"Mat_{si}"
                            if si < len(mats_meta) and mats_meta[si].get("tex_stem"):
                                mat_name = f"MI_{mats_meta[si]['tex_stem']}"
                            bmat = bpy.data.materials.new(name=mat_name)
                            me.materials.append(bmat)
                        if valid_mat_idxs and len(valid_mat_idxs) == len(me.polygons):
                            for poly, mid_val in zip(me.polygons, valid_mat_idxs):
                                poly.material_index = max(0, min(mid_val, num_slots - 1))
                        me.validate(verbose=False)
                        me.update()
                        obj = bpy.data.objects.new(me.name, me)
                        bpy.context.collection.objects.link(obj)
                        created_objs.append(obj)

                if not created_objs:
                    raise RuntimeError("No valid static geometry parsed")

                bpy.ops.object.select_all(action="DESELECT")
                for o in created_objs:
                    o.select_set(True)
                bpy.context.view_layer.objects.active = created_objs[0]
                bpy.ops.export_scene.fbx(
                    filepath=str(fbx_path),
                    use_selection=True,
                    object_types={"MESH"},
                    axis_forward="-Y",
                    axis_up="Z",
                    global_scale=1.0,
                    apply_unit_scale=True,
                    apply_scale_options="FBX_SCALE_NONE",
                    mesh_smooth_type="FACE",
                    bake_anim=False,
                )
            exported += 1
        except Exception as exc:
            print(f"[BlenderMeshErr] {job['asset_name']}: {exc}")

    print(f"[PhaseFBlenderOK] Exported {exported}/{len(manifest.get('jobs', []))} FBXs")


# ---------------------------------------------------------------------------
# UE Editor Python Import Worker (Runs inside UnrealEditor-Cmd.exe)
# ---------------------------------------------------------------------------

def ue_import_batch(manifest_path_str: str) -> None:
    import unreal

    manifest_path = Path(manifest_path_str)
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))

    eal = unreal.EditorAssetLibrary
    atools = unreal.AssetToolsHelpers.get_asset_tools()
    mat_lib = unreal.MaterialEditingLibrary

    master_opaque = unreal.load_asset(MASTER_MAT_OPAQUE)
    master_masked = unreal.load_asset(MASTER_MAT_MASKED)
    if not master_opaque or not master_masked:
        raise RuntimeError("Missing /Game/RanChars/M_RanChar_Skel or M_RanChar_Skel_Masked!")

    male_skel = unreal.load_asset(MALE_SKEL_ASSET)
    female_skel = unreal.load_asset(FEMALE_SKEL_ASSET)

    vcf_skel_map_path = Path(manifest["vcf_skel_map_path"])
    vcf_skel_map: dict[str, str] = {}
    if vcf_skel_map_path.is_file():
        vcf_skel_map = json.loads(vcf_skel_map_path.read_text(encoding="utf-8"))

    # 1. Import all PNG textures in batch
    tex_cache: dict[str, Any] = {}
    tex_tasks = []
    tex_targets = []
    for titem in manifest.get("textures", []):
        png = Path(titem["png_path"])
        dds = png.with_suffix(".dds")
        src_tex = png if png.is_file() else (dds if dds.is_file() else None)
        dest_folder = titem["ue_folder"]
        tname = titem["ue_name"]
        obj_path = f"{dest_folder}/{tname}.{tname}"
        if eal.does_asset_exist(obj_path):
            tex_cache[obj_path] = unreal.load_asset(obj_path)
            continue
        if src_tex is None:
            continue
        task = unreal.AssetImportTask()
        task.filename = str(src_tex)
        task.destination_path = dest_folder
        task.destination_name = tname
        task.replace_existing = True
        task.automated = True
        task.save = True
        tex_tasks.append(task)
        tex_targets.append(obj_path)

    if tex_tasks:
        atools.import_asset_tasks(tex_tasks)
        for obj_path in tex_targets:
            if eal.does_asset_exist(obj_path):
                tex_cache[obj_path] = unreal.load_asset(obj_path)

    # 2. Create / load MaterialInstanceConstants inheriting M_RanChar_Skel[_Masked]
    mi_cache: dict[str, Any] = {}
    mi_factory = unreal.MaterialInstanceConstantFactoryNew()

    def _get_or_create_mi(mat_folder: str, tex_stem: str, tex_obj_path: str, masked: bool) -> Any:
        s = sanitize_ue_name(tex_stem) if tex_stem else "default"
        suffix = "_Masked" if masked else ""
        mi_name = f"MI_{s}{suffix}"
        mi_obj_path = f"{mat_folder}/{mi_name}.{mi_name}"
        if mi_obj_path in mi_cache:
            return mi_cache[mi_obj_path]
        if eal.does_asset_exist(mi_obj_path):
            loaded = unreal.load_asset(mi_obj_path)
            if isinstance(loaded, unreal.MaterialInstanceConstant):
                mi_cache[mi_obj_path] = loaded
                return loaded
            eal.delete_asset(mi_obj_path)
        parent_mat = master_masked if masked else master_opaque
        mi = atools.create_asset(mi_name, mat_folder, unreal.MaterialInstanceConstant, mi_factory)
        if mi:
            mi.set_editor_property("parent", parent_mat)
            if tex_obj_path and tex_obj_path in tex_cache and tex_cache[tex_obj_path]:
                mat_lib.set_material_instance_texture_parameter_value(
                    mi,
                    unreal.Name("BaseColorTex"),
                    tex_cache[tex_obj_path],
                    unreal.MaterialParameterAssociation.GLOBAL_PARAMETER,
                )
            eal.save_asset(mi.get_path_name(), only_if_is_dirty=False)
            mi_cache[mi_obj_path] = mi
        return mi

    # 3. Import FBX meshes & assign Materials + Skeletons
    imported_count = 0
    results: dict[str, str] = {}

    for job in manifest.get("jobs", []):
        fbx = Path(job["fbx_path"])
        if not fbx.is_file():
            continue
        kind = job["kind"]
        dest_ue = job["dest_ue"]
        aname = job["asset_name"]
        is_skel = kind in ("BODY", "BODY_F", "BODY_PET", "VCF")

        # Build MI list & slot-name lookup matching material slots accurately across multi-piece meshes
        slot_mis: list[Any] = []
        slot_mi_by_name: dict[str, Any] = {}
        t_folder = _tex_category_folder(kind)
        m_folder = _mat_category_folder(kind)
        for pinfo in job.get("pieces", []):
            mats_meta = pinfo.get("resolved_mats", [])
            if not mats_meta:
                mi_def = _get_or_create_mi(m_folder, "default", "", False)
                slot_mis.append(mi_def)
            else:
                for mm in mats_meta:
                    tstem = mm.get("tex_stem", "")
                    if tstem:
                        t_ue = f"T_{sanitize_ue_name(tstem)}"
                        t_obj = f"{t_folder}/{t_ue}.{t_ue}"
                    else:
                        t_obj = ""
                    mi_cur = _get_or_create_mi(m_folder, tstem, t_obj, bool(mm.get("alpha", 0)))
                    slot_mis.append(mi_cur)
                    if tstem:
                        slot_mi_by_name[f"mi_{tstem.lower()}"] = mi_cur
                        slot_mi_by_name[f"mi_{sanitize_ue_name(tstem).lower()}"] = mi_cur

        task = unreal.AssetImportTask()
        task.filename = str(fbx)
        task.destination_path = dest_ue
        task.destination_name = aname
        task.replace_existing = True
        task.automated = True
        task.save = True

        ui = unreal.FbxImportUI()
        ui.automated_import_should_detect_type = False
        ui.import_materials = False
        ui.import_textures = False
        ui.import_animations = False

        if is_skel:
            ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
            ui.import_mesh = True
            ui.import_as_skeletal = True
            target_skel = None
            if kind == "BODY":
                target_skel = male_skel
            elif kind == "BODY_F":
                target_skel = female_skel
            elif kind == "VCF":
                sk_stem = job["skel_stem"]
                existing_sk_path = vcf_skel_map.get(sk_stem)
                if existing_sk_path and eal.does_asset_exist(existing_sk_path):
                    target_skel = unreal.load_asset(existing_sk_path)
            if target_skel is not None:
                ui.skeleton = target_skel
        else:
            ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
            ui.import_mesh = True
            ui.import_as_skeletal = False
            ui.static_mesh_import_data.combine_meshes = True

        task.options = ui
        atools.import_asset_tasks([task])

        # Resolve created mesh object
        mesh_obj = None
        for p in task.imported_object_paths:
            loaded = unreal.load_asset(p)
            if isinstance(loaded, (unreal.SkeletalMesh, unreal.StaticMesh)):
                mesh_obj = loaded
                break
        if mesh_obj is None:
            for cand in eal.list_assets(dest_ue, recursive=True):
                if aname.lower() in cand.lower():
                    loaded = unreal.load_asset(cand)
                    if isinstance(loaded, (unreal.SkeletalMesh, unreal.StaticMesh)):
                        mesh_obj = loaded
                        break

        if mesh_obj is None:
            unreal.log_warning(f"[PhaseFUE] Failed to locate imported mesh for {aname}")
            continue

        # Record shared USkeleton for VCF
        if kind == "VCF" and isinstance(mesh_obj, unreal.SkeletalMesh) and mesh_obj.skeleton:
            sk_stem = job["skel_stem"]
            if sk_stem not in vcf_skel_map:
                sk_path = mesh_obj.skeleton.get_path_name()
                vcf_skel_map[sk_stem] = sk_path
                eal.save_asset(sk_path, only_if_is_dirty=False)

        # Assign duplicated MIs to mesh material slots (prefer exact FBX slot-name match, fallback to index)
        fallback_mi = slot_mis[0] if slot_mis else master_opaque
        if isinstance(mesh_obj, unreal.SkeletalMesh):
            mats = list(mesh_obj.materials)
            for idx_s in range(len(mats)):
                sname = str(mats[idx_s].material_slot_name).strip().lower()
                sname_imp = str(getattr(mats[idx_s], "imported_material_slot_name", "")).strip().lower()
                mi = (
                    slot_mi_by_name.get(sname)
                    or slot_mi_by_name.get(sname_imp)
                    or (slot_mis[idx_s] if idx_s < len(slot_mis) else fallback_mi)
                )
                mats[idx_s].material_interface = mi
            mesh_obj.materials = mats
        elif isinstance(mesh_obj, unreal.StaticMesh):
            sm_mats = list(mesh_obj.static_materials)
            for idx_s in range(len(sm_mats)):
                sname = str(sm_mats[idx_s].material_slot_name).strip().lower()
                sname_imp = str(getattr(sm_mats[idx_s], "imported_material_slot_name", "")).strip().lower()
                mi = (
                    slot_mi_by_name.get(sname)
                    or slot_mi_by_name.get(sname_imp)
                    or (slot_mis[idx_s] if idx_s < len(slot_mis) else fallback_mi)
                )
                mesh_obj.set_material(idx_s, mi)

        eal.save_asset(mesh_obj.get_path_name(), only_if_is_dirty=False)
        results[job["asset_name"]] = mesh_obj.get_path_name()
        imported_count += 1

    vcf_skel_map_path.parent.mkdir(parents=True, exist_ok=True)
    vcf_skel_map_path.write_text(json.dumps(vcf_skel_map, indent=2), encoding="utf-8")

    out_res_path = manifest_path.with_name("ue_results.json")
    out_res_path.write_text(json.dumps(results, indent=2), encoding="utf-8")
    unreal.log(f"[PhaseFUEOK] Imported {imported_count}/{len(manifest.get('jobs', []))} meshes, VCF_Skeletons={len(vcf_skel_map)}")


# ---------------------------------------------------------------------------
# Batch Orchestrator & Registry Finalizer
# ---------------------------------------------------------------------------

def run_batched_bake(
    plan: dict[str, Any],
    client_root: Path,
    key_dir: Path,
    blender_exe: Path,
    ue_editor: Path,
    batch_size: int,
    only_batches: set[int] | None,
    cleanup: bool,
    skip_existing: bool = True,
    sample_test: bool = False,
    min_free_gb: float = MIN_FREE_GB,
) -> None:
    root = project_root()
    sroot = stage_root()
    sroot.mkdir(parents=True, exist_ok=True)
    vcf_skel_map_path = sroot / "vcf_skeleton_map.json"

    raw_jobs = plan["jobs"]
    if skip_existing:
        jobs = []
        for j in raw_jobs:
            req_mtime = j.get("must_rebake_mtime")
            if j["kind"] in ("BODY", "BODY_F", "BODY_PET", "VCF"):
                found_obj = _find_existing_skm_uasset(root, j["dest_ue"], j["asset_name"])
                if found_obj:
                    ex_p = _obj_path_to_uasset(root, found_obj)
                    if req_mtime is None:
                        continue
                    if ex_p.is_file() and ex_p.stat().st_mtime > float(req_mtime) + 1.0:
                        continue
            else:
                ex_p = _obj_path_to_uasset(root, j["object_path"])
                if ex_p.is_file():
                    if req_mtime is None:
                        continue
                    if ex_p.stat().st_mtime > float(req_mtime) + 1.0:
                        continue
            jobs.append(j)
    else:
        jobs = list(raw_jobs)

    if sample_test:
        seen_k: set[str] = set()
        sampled = []
        for j in jobs:
            if j["kind"] not in seen_k:
                seen_k.add(j["kind"])
                sampled.append(j)
        jobs = sampled
        print(f"[PhaseF SampleTest] Selected {len(jobs)} jobs: {[j['kind']+':'+j['asset_name'] for j in jobs]}")

    if not jobs:
        print("[PhaseF] Zero pending jobs to bake!")
        return

    total_batches = (len(jobs) + batch_size - 1) // batch_size
    print(f"[PhaseF] Starting batched bake: pending={len(jobs)}, batch_size={batch_size}, total_batches={total_batches}")

    for bidx in range(total_batches):
        if only_batches is not None and bidx not in only_batches:
            continue
        free_gb = check_free_gb(root)
        if free_gb < min_free_gb:
            raise RuntimeError(f"Disk guard triggered before batch {bidx}: C: free {free_gb:.2f} GB < {min_free_gb} GB")

        batch_jobs = jobs[bidx * batch_size:(bidx + 1) * batch_size]
        bdir = sroot / f"batch_{bidx:04d}"
        tex_dir = bdir / "textures"
        fbx_dir = bdir / "fbx"
        tex_dir.mkdir(parents=True, exist_ok=True)
        fbx_dir.mkdir(parents=True, exist_ok=True)

        # Deduplicate textures inside batch
        seen_tex: dict[tuple[str, str], dict[str, str]] = {}
        ue_batch_jobs: list[dict[str, Any]] = []
        for j in batch_jobs:
            t_folder = _tex_category_folder(j["kind"])
            for pinfo in j.get("pieces", []):
                for mm in pinfo.get("resolved_mats", []):
                    tstem = mm.get("tex_stem", "")
                    tpath = mm.get("tex_path", "")
                    if not tstem or not tpath:
                        continue
                    t_ue = f"T_{sanitize_ue_name(tstem)}"
                    k = (t_folder, t_ue)
                    if k not in seen_tex:
                        seen_tex[k] = {
                            "src_path": tpath,
                            "png_path": str(tex_dir / f"{t_ue}.png"),
                            "ue_folder": t_folder,
                            "ue_name": t_ue,
                        }
            j_copy = dict(j)
            j_copy["fbx_path"] = str(fbx_dir / f"{j['asset_name']}.fbx")
            ue_batch_jobs.append(j_copy)

        manifest = {
            "batch_index": bidx,
            "key_dir": str(key_dir),
            "tex_dir": str(tex_dir),
            "fbx_dir": str(fbx_dir),
            "vcf_skel_map_path": str(vcf_skel_map_path),
            "textures": list(seen_tex.values()),
            "jobs": ue_batch_jobs,
        }
        manifest_path = bdir / "batch_manifest.json"
        manifest_path.write_text(json.dumps(manifest, indent=2), encoding="utf-8")

        print(f"[Batch {bidx+1}/{total_batches}] free={free_gb:.2f}GB, meshes={len(ue_batch_jobs)}, textures={len(seen_tex)}")
        t0 = time.time()

        # 1. Blender worker
        cmd_bl = [
            str(blender_exe),
            "-b",
            "--factory-startup",
            "--python",
            str(Path(__file__).resolve()),
            "--",
            "--blender-worker",
            "--manifest",
            str(manifest_path),
        ]
        res_bl = subprocess.run(cmd_bl, check=False)
        if res_bl.returncode != 0:
            raise RuntimeError(f"Blender worker failed on batch {bidx} with rc={res_bl.returncode}")

        # 2. Remove stale nested Interchange SkeletalMeshes/ copies ONLY for jobs being re-baked in this batch
        #    so freshly imported flat dest_ue/<asset>.uasset is NEVER shadowed by an older broken Phase D nested file!
        for j in manifest["jobs"]:
            if j["kind"] in ("BODY", "BODY_F", "BODY_PET", "VCF"):
                fbx_p = Path(j["fbx_path"])
                if fbx_p.is_file():
                    rel_d = j["dest_ue"].removeprefix("/Game/")
                    nested_dir = root / "Content" / rel_d / j["asset_name"]
                    nested_uasset = nested_dir / "SkeletalMeshes" / f"{j['asset_name']}.uasset"
                    if nested_uasset.is_file():
                        shutil.rmtree(nested_dir, ignore_errors=True)

        # 3. Kill lingering UE & run UnrealEditor-Cmd.exe import
        kill_lingering_ue()
        ue_runner = bdir / "ue_run.py"
        tools_posix = (root / "Tools").as_posix()
        manifest_posix = manifest_path.as_posix()
        ue_runner.write_text(
            f"import sys\nsys.path.insert(0, r'{tools_posix}')\nimport bake_phase_f_assets\nbake_phase_f_assets.ue_import_batch(r'{manifest_posix}')\n",
            encoding="utf-8",
        )
        cmd_ue = [
            str(ue_editor),
            str(root / "UEZEST.uproject"),
            "-nullrhi",
            "-nosplash",
            "-unattended",
            "-nop4",
            "-NoZenAutoLaunch",
            f"-ExecutePythonScript={ue_runner.as_posix()}",
        ]
        res_ue = subprocess.run(cmd_ue, check=False)
        if res_ue.returncode != 0:
            raise RuntimeError(f"UnrealEditor-Cmd failed on batch {bidx} with rc={res_ue.returncode}")

        dt = time.time() - t0
        print(f"[Batch {bidx+1}/{total_batches}] Done in {dt:.1f}s, C: free={check_free_gb(root):.2f}GB")

        if cleanup:
            shutil.rmtree(bdir, ignore_errors=True)


def finalize_registries(plan: dict[str, Any]) -> None:
    """Write Content/RanData/AttBoneRegistry.tsv and update Content/RanData/ItemCpsMap.tsv from verified .uasset files on disk."""
    root = project_root()
    all_jobs_map: dict[str, dict[str, Any]] = plan["all_jobs_map"]
    abl_records: dict[str, dict[str, Any]] = plan["abl_records"]
    abf_records: dict[str, dict[str, Any]] = plan["abf_records"]
    vcf_records: dict[str, dict[str, Any]] = plan["vcf_records"]

    # Resolve verified actual UE object paths on disk
    def _verified_obj_path(fname_lo: str) -> str:
        meta = all_jobs_map.get(fname_lo)
        if not meta:
            return ""
        kind = meta["kind"]
        if kind in ("BODY", "BODY_F", "BODY_PET", "VCF"):
            found = _find_existing_skm_uasset(root, meta["dest_ue"], meta["asset_name"])
            return found or ""
        obj = meta["object_path"]
        return obj if _obj_path_to_uasset(root, obj).is_file() else ""

    # 1. Build Content/RanData/AttBoneRegistry.tsv
    att_rows: list[list[str]] = []
    # Header: Key\tType\tSourceFile\tSkeletonStem\tAttachBone\tMaskFile\tPieceFiles\tScale\tOffsetXYZ\tRotPYR\tAssetPath

    def _skel_scale_cm(skel_stem: str) -> float:
        # Exact UE WORLD cm per DX unit (character GetMesh() is 0.54x M / 0.52x F -> 5.03cm/DX),
        # matching ApplyAttBoneToAttachedMesh's (AttDef.Offset / SockScale)!
        if skel_stem == "b_m":
            return MALE_SCALE_CM * 0.54
        if skel_stem in ("b_w", "b_w2"):
            return FEMALE_SCALE_CM * 0.52
        return 5.03

    # Precompute dummy sub-bone -> Bip01_* chains from b_m.mxf / b_w.mxf (v4.9.2: exact 928 weapon ABL grips!)
    dummy_chains = _build_player_dummy_bone_chains(DEFAULT_CLIENT_ROOT, DEFAULT_KEY_DIR)
    dummy_composed_count = 0

    # ABL links -> link to baked ABF/APS
    for abl_lo, rec in sorted(abl_records.items()):
        abf_name = Path(rec["abf_file"]).name.lower() if rec["abf_file"] else ""
        asset_path = _verified_obj_path(abf_name)
        if not asset_path:
            continue
        skel_stem = Path(rec["skel_file"]).stem.lower() if rec["skel_file"] else ""
        if not skel_stem and abf_name in all_jobs_map:
            skel_stem = all_jobs_map[abf_name]["skel_stem"]
        sc_cm = _skel_scale_cm(skel_stem)
        aff = rec["aff"]
        eff_bone, eff_scale, (tx, ty, tz), (pitch, yaw, roll) = _compose_abl_with_dummy_bone(
            aff, rec["attach_bone"], skel_stem, dummy_chains
        )
        if eff_bone != rec["attach_bone"]:
            dummy_composed_count += 1
        # UE offset (cm): (tx*sc, -tz*sc, ty*sc) matching UE coords
        ox, oy, oz = round(tx * sc_cm, 3), round(-tz * sc_cm, 3), round(ty * sc_cm, 3)
        pieces_str = ";".join(abf_records[abf_name]["pieces"]) if abf_name in abf_records else abf_name
        att_rows.append([
            abl_lo,
            "ABL",
            abf_name,
            skel_stem,
            eff_bone,
            "",
            pieces_str,
            f"{eff_scale:.3f}",
            f"{ox:.3f},{oy:.3f},{oz:.3f}",
            f"{pitch:.3f},{yaw:.3f},{roll:.3f}",
            asset_path,
        ])
    print(f"[FinalizeInfo] Composed {dummy_composed_count} dummy-bone .abl weapon transforms onto core Bip01_* bones")

    # ABF multi-piece
    for abf_lo, rec in sorted(abf_records.items()):
        asset_path = _verified_obj_path(abf_lo)
        if not asset_path:
            continue
        skel_stem = Path(rec["skel_file"]).stem.lower() if rec["skel_file"] else ""
        att_rows.append([
            abf_lo,
            "ABF",
            abf_lo,
            skel_stem,
            "",
            "",
            ";".join(rec["pieces"]),
            "1.000",
            "0.000,0.000,0.000",
            "0.000,0.000,0.000",
            asset_path,
        ])

    # APS single-piece
    for fname_lo, meta in sorted(all_jobs_map.items()):
        if not fname_lo.endswith(".aps"):
            continue
        asset_path = _verified_obj_path(fname_lo)
        if not asset_path:
            continue
        att_rows.append([
            fname_lo,
            "APS",
            fname_lo,
            meta["skel_stem"],
            "",
            "",
            fname_lo,
            "1.000",
            "0.000,0.000,0.000",
            "0.000,0.000,0.000",
            asset_path,
        ])

    # VCF vehicles
    for vcf_lo, rec in sorted(vcf_records.items()):
        asset_path = _verified_obj_path(vcf_lo)
        if not asset_path:
            continue
        skel_stem = Path(rec["skel_file"]).stem.lower() if rec["skel_file"] else all_jobs_map.get(vcf_lo, {}).get("skel_stem", "")
        att_rows.append([
            vcf_lo,
            "VCF",
            vcf_lo,
            skel_stem,
            "",
            "",
            ";".join(rec["pieces"]),
            f"{rec['scale']:.3f}",
            "0.000,0.000,0.000",
            "0.000,0.000,0.000",
            asset_path,
        ])

    # VPS vehicle parts
    for fname_lo, meta in sorted(all_jobs_map.items()):
        if not fname_lo.endswith(".vps"):
            continue
        asset_path = _verified_obj_path(fname_lo)
        if not asset_path:
            continue
        att_rows.append([
            fname_lo,
            "VPS",
            fname_lo,
            meta["skel_stem"],
            "",
            "",
            fname_lo,
            "1.000",
            "0.000,0.000,0.000",
            "0.000,0.000,0.000",
            asset_path,
        ])

    att_tsv = root / "Content" / "RanData" / "AttBoneRegistry.tsv"
    with open(att_tsv, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(["Key", "Type", "SourceFile", "SkeletonStem", "AttachBone", "MaskFile", "PieceFiles", "Scale", "OffsetXYZ", "RotPYR", "AssetPath"])
        w.writerows(att_rows)

    # Index att_rows by Key for resolving .abl/.vcf rows in ItemCpsMap.tsv
    att_asset_by_key = {r[0]: r[10] for r in att_rows}

    # 2. Update Content/RanData/ItemCpsMap.tsv with 8-column per-gender + left-hand support!
    # Header: Key  CpsName  AssetName  Category  FemaleCpsName  FemaleAssetName  LeftCpsName  LeftAssetName
    isf_by_key: dict[str, dict[str, Any]] = plan.get("isf_by_key", {})

    def _resolve_file_to_asset(fname: str) -> str:
        if not fname:
            return ""
        clo = Path(fname).name.lower()
        return att_asset_by_key.get(clo) or _verified_obj_path(clo)

    cps_tsv = root / "Content" / "RanData" / "ItemCpsMap.tsv"
    out_rows: list[list[str]] = []
    seen_out_keys: set[str] = set()
    preserved_mapped = 0
    filled_unmapped = 0
    female_mapped = 0
    with open(cps_tsv, "r", encoding="utf-8", errors="replace") as f:
        reader = csv.DictReader(f, delimiter="\t")
        for row in reader:
            k = (row.get("Key") or "").strip()
            if not k or k in seen_out_keys:
                continue
            seen_out_keys.add(k)
            orig_c = (row.get("CpsName") or "").strip()
            orig_a = (row.get("AssetName") or "").strip()
            orig_cat = (row.get("Category") or "").strip()
            isf_meta = isf_by_key.get(k)

            eff_cat = isf_meta["cat"] if isf_meta else orig_cat
            # Male / primary wearing file
            prim_c = (isf_meta["wr_m"] if (isf_meta and isf_meta["wr_m"]) else "") or orig_c or (isf_meta["wr_any"] if isf_meta else "")
            prim_a = _resolve_file_to_asset(prim_c)
            if not prim_a and orig_a and (not isf_meta or not isf_meta["wr_m"] or Path(orig_c).name.lower() == isf_meta["wr_m"]):
                prim_a = orig_a
            # Female wearing file (distinct from Male when item supports Female!)
            fem_c = isf_meta["wr_f"] if isf_meta else ""
            fem_a = _resolve_file_to_asset(fem_c) if fem_c else ""
            if not fem_a and fem_c and orig_a and Path(orig_c).name.lower() == fem_c:
                fem_a = orig_a
            # Left-hand wearing file (dual weapons / arrows / shields)
            left_c = (isf_meta["wl_any"] if isf_meta else "")
            left_a = _resolve_file_to_asset(left_c) if left_c else ""

            if prim_a == orig_a and orig_a:
                preserved_mapped += 1
            elif prim_a:
                filled_unmapped += 1
            if fem_a:
                female_mapped += 1
            out_rows.append([k, prim_c, prim_a, eff_cat, fem_c, fem_a, left_c, left_a])

    appended_isf = 0
    for r in plan.get("new_isf_rows", []):
        k = r["Key"]
        if k in seen_out_keys:
            continue
        seen_out_keys.add(k)
        isf_meta = isf_by_key.get(k, {})
        prim_c = isf_meta.get("wr_m") or r["CpsName"]
        prim_a = _resolve_file_to_asset(prim_c)
        fem_c = isf_meta.get("wr_f", "")
        fem_a = _resolve_file_to_asset(fem_c) if fem_c else ""
        left_c = isf_meta.get("wl_any", "")
        left_a = _resolve_file_to_asset(left_c) if left_c else ""
        if prim_a or fem_a:
            appended_isf += 1
        if fem_a:
            female_mapped += 1
        out_rows.append([k, prim_c, prim_a, isf_meta.get("cat", r["Category"]), fem_c, fem_a, left_c, left_a])

    with open(cps_tsv, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(["Key", "CpsName", "AssetName", "Category", "FemaleCpsName", "FemaleAssetName", "LeftCpsName", "LeftAssetName"])
        w.writerows(out_rows)

    total_mapped = sum(1 for r in out_rows if r[2] or r[5])
    print(
        f"[FinalizeOK] AttBoneRegistry={len(att_rows)} rows | "
        f"ItemCpsMap: preserved={preserved_mapped}, filled={filled_unmapped}, appended_isf={appended_isf}, "
        f"female_mapped={female_mapped}, mapped={total_mapped}/{len(out_rows)}"
    )


def main() -> int:
    # Support Blender "-- --blender-worker ..." argv stripping
    argv = sys.argv[1:]
    if "--" in argv and "--blender-worker" in argv:
        argv = argv[argv.index("--") + 1:]

    ap = argparse.ArgumentParser(description="Phase F Milestone M2: Full SkinObject.rcc Deduplicated Bake")
    ap.add_argument("--client-dir", default=str(DEFAULT_CLIENT_ROOT))
    ap.add_argument("--key-dir", default=str(DEFAULT_KEY_DIR))
    ap.add_argument("--blender", default=str(DEFAULT_BLENDER))
    ap.add_argument("--ue-editor", default=str(DEFAULT_UE_EDITOR))
    ap.add_argument("--batch-size", type=int, default=160)
    ap.add_argument("--min-free-gb", type=float, default=MIN_FREE_GB)
    ap.add_argument("--stage-dir", default="")
    ap.add_argument("--rebake-after", default="", help="Rebake any existing uasset with mtime >= ISO timestamp (e.g. 2026-12-17T10:30:00)")
    ap.add_argument("--filter-stems", default="", help="Comma-separated stems to bake (canary test)")
    ap.add_argument("--only-batches", default="")
    ap.add_argument("--skip-existing", action="store_true", default=True)
    ap.add_argument("--no-skip-existing", dest="skip_existing", action="store_false")
    ap.add_argument("--no-cleanup", action="store_true")
    ap.add_argument("--plan-only", action="store_true")
    ap.add_argument("--reuse-plan", action="store_true")
    ap.add_argument("--sample-test", action="store_true")
    ap.add_argument("--run-all", action="store_true")
    ap.add_argument("--finalize-registries", action="store_true")
    ap.add_argument("--blender-worker", action="store_true")
    ap.add_argument("--manifest", default="")
    args = ap.parse_args(argv)

    global _STAGE_OVERRIDE
    if args.stage_dir.strip():
        _STAGE_OVERRIDE = Path(args.stage_dir.strip())

    if args.blender_worker:
        _blender_worker(Path(args.manifest))
        return 0

    client_root = Path(args.client_dir)
    key_dir = Path(args.key_dir)

    rebake_after_ts: float | None = None
    if args.rebake_after.strip():
        from datetime import datetime
        rebake_after_ts = datetime.fromisoformat(args.rebake_after.strip()).timestamp()
    filter_stems: set[str] | None = None
    if args.filter_stems.strip():
        filter_stems = {s.strip().lower() for s in args.filter_stems.split(",") if s.strip()}

    plan_path = stage_root() / "bake_plan.json"
    plan_path.parent.mkdir(parents=True, exist_ok=True)

    if args.reuse_plan and plan_path.is_file():
        print(f"[PhaseF] Reusing cached {plan_path}...")
        plan = json.loads(plan_path.read_text(encoding="utf-8"))
    else:
        print("[PhaseF] Building deduplicated bake plan...")
        plan = build_bake_plan(
            client_root,
            key_dir,
            skip_existing=args.skip_existing,
            rebake_after_ts=rebake_after_ts,
            filter_stems=filter_stems,
        )
        plan_path.write_text(json.dumps(plan, indent=2), encoding="utf-8")
    print(
        f"[Plan] total_unique_jobs={plan['total_unique_jobs']}, "
        f"already_existing={plan['already_existing']}, "
        f"rebake_flagged={plan.get('rebake_flagged', 0)}, "
        f"pending={plan['pending_jobs_count']}, "
        f"skipped_missing={plan['skipped_missing_count']}, "
        f"new_isf_rows={plan['new_isf_rows_count']}, "
        f"stage={stage_root()}, C: free={check_free_gb(project_root()):.2f}GB"
    )

    if args.plan_only:
        return 0

    only_batches = None
    if args.only_batches.strip():
        only_batches = {int(x.strip()) for x in args.only_batches.split(",") if x.strip()}

    if args.run_all or args.sample_test:
        run_batched_bake(
            plan=plan,
            client_root=client_root,
            key_dir=key_dir,
            blender_exe=Path(args.blender),
            ue_editor=Path(args.ue_editor),
            batch_size=args.batch_size,
            only_batches=only_batches,
            cleanup=not args.no_cleanup,
            skip_existing=args.skip_existing,
            sample_test=args.sample_test,
            min_free_gb=args.min_free_gb,
        )

    if args.finalize_registries or (args.run_all and only_batches is None and not args.sample_test):
        finalize_registries(plan)

    if args.run_all and not args.no_cleanup and only_batches is None and not args.sample_test:
        shutil.rmtree(stage_root(), ignore_errors=True)
        print(f"[CleanupOK] Removed Saved/StagePhaseF, C: free={check_free_gb(project_root()):.2f}GB")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
