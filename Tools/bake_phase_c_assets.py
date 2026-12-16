#!/usr/bin/env python3
"""
UEZEST Phase C (v4.5.0) — Curated Asset & PlayerV2 Animation Bake Pipeline (M1A)

Bakes in two clean stages (with automatic cleanup of Saved/BlenderExports/PhaseC/Bake):
  1. Stage (--stage-only, Python + Blender 5.2.2 LTS):
     - ~25 unique used LevelEdit textures (from MapEffectsRegistry x EffectEgpRegistry) -> RGBA PNG
     - Rank textures (ranks/rank1..10.png, ranks2/rank1..10.png, gui_mmr.dds) -> RGBA PNG
     - Curated ~99 new SFX WAVs (<= 25 MB total) from sounds/sfx/
     - Expanded PlayerV2 .bin clips (47 Male + 47 Female) -> 1:1 cm Blender FBX (SKILL.md §3)
  2. UE5 Import (--ue-import, inside UnrealEditor-Cmd.exe):
     - /Game/RanEffects/LevelEditTex/T_Eff_<Stem> (sRGB, TEXTUREGROUP_Effects)
     - /Game/RanEffects/M_RanLevelEff_Additive & M_RanLevelEff_Alpha (duplicated from M_RanNiagara_Sprite)
     - /Game/RanUI/Ranks/T_RanRank_01..10, /Game/RanUI/Ranks2/T_RanRank2_01..10, /Game/RanUI/Ranks/T_RanGui_MMR
     - /Game/Audio/SFX/<LogicalKey> + updated Content/RanData/AudioRegistry.tsv
     - /Game/RanChars/PlayerV2/.../<MeshStem><Pref>_<Suffix> (import_mesh=False onto existing skeletons)

Usage:
  python Tools/bake_phase_c_assets.py                # full stage + UE5 import + cleanup
  python Tools/bake_phase_c_assets.py --stage-only   # stage textures, WAVs, FBXs only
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
from pathlib import Path

DEFAULT_CLIENT_DIR = r"D:\Juver2010\Client_Slim_20261205"
DEFAULT_KEY_DIR = r"D:\Juver2010\Source\_Private\KeyRotation20261101"
DEFAULT_BLENDER = r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe"
DEFAULT_UE_CMD = r"C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"


def project_root() -> Path:
    return Path(__file__).resolve().parent.parent


# ---------------------------------------------------------------------------
# Curated Asset Manifests
# ---------------------------------------------------------------------------

def build_player_v2_clip_specs(anim_dir: Path) -> list[dict]:
    """Build paired Male/Female PlayerV2 animation clip bake specs."""
    existing = {p.name.lower(): p for p in anim_dir.glob("*.bin")}

    def pick_first(*cands: str) -> str | None:
        for c in cands:
            if c.lower() in existing:
                return c.lower()
        return None

    specs: list[dict] = []

    # 1. Existing 5 archetypes: Run, Hit, Attack2, Attack3, Skill2, Skill3
    archetypes = [
        ("Brawler", "01", "fs"),
        ("Sword", "02", "ss"),
        ("Bow", "06", "as"),
        ("Staff", "10", "dw"),
        ("Gun", "18", "sc"),
    ]
    # Verified paired skill clips (exist for both a_m_ and a_w_)
    skill_fallbacks = {
        "fs": ("3punch", "backchigi", "bekhojang", "chilsung"),
        "ss": ("banwal", "chunsang", "balwha", "bangsul"),
        "as": ("bowstring", "drillshot", "energyarrow", "hyperbow"),
        "dw": ("amhangl", "amjang", "amsoo", "hwandok"),
        "sc": ("bombshot", "chaosflame", "darkexplo", "deathshadow"),
    }

    for gender, p_char, mesh_stem in [("M", "m", "SKM_RanPlayer_Master"), ("W", "w", "SKM_RanPlayer_Female")]:
        for pref, code, sk_pref in archetypes:
            clip_map = {
                "Run": pick_first(f"a_{p_char}_{code}_run.bin", f"a_{p_char}_01_run.bin"),
                "Hit": pick_first(f"a_{p_char}_{code}_strock.bin", f"a_{p_char}_01_strock.bin"),
                "Attack2": pick_first(f"a_{p_char}_{code}_att02.bin", f"a_{p_char}_11_att02.bin" if code == "10" else f"a_{p_char}_03_att02.bin", f"a_{p_char}_02_att02.bin", f"a_{p_char}_01_att02.bin"),
                "Attack3": pick_first(f"a_{p_char}_{code}_att03.bin", f"a_{p_char}_11_att03.bin" if code == "10" else f"a_{p_char}_03_att03.bin", f"a_{p_char}_04_att03.bin", f"a_{p_char}_02_att03.bin", f"a_{p_char}_01_att03.bin"),
            }
            # Find 2 distinct skill bins
            sk_cands = [f"a_{p_char}_{sk_pref}_{sn}.bin" for sn in skill_fallbacks[sk_pref] if f"a_{p_char}_{sk_pref}_{sn}.bin" in existing]
            if len(sk_cands) < 2:
                sk_cands = sorted(f for f in existing if f.startswith(f"a_{p_char}_{sk_pref}_"))
            if len(sk_cands) >= 1:
                clip_map["Skill2"] = sk_cands[0]
            if len(sk_cands) >= 2:
                clip_map["Skill3"] = sk_cands[1]

            for suffix, bin_name in clip_map.items():
                if bin_name:
                    specs.append({
                        "gender": gender,
                        "mesh_stem": mesh_stem,
                        "asset_name": f"{mesh_stem}{pref}_{suffix}",
                        "bin_file": str(anim_dir / bin_name),
                        "loop": suffix in ("Idle", "Walk", "Run"),
                    })

        # 2. Scythe (code 20 + 01_sc + ts skills)
        scythe_map = {
            "Idle": pick_first(f"a_{p_char}_20_stay.bin", f"a_{p_char}_01_sc_stay.bin"),
            "Walk": pick_first(f"a_{p_char}_20_walk.bin", f"a_{p_char}_01_sc_walk.bin"),
            "Run": pick_first(f"a_{p_char}_20_run.bin"),
            "Attack": pick_first(f"a_{p_char}_20_att01.bin", f"a_{p_char}_01_sc_att01.bin"),
            "Attack2": pick_first(f"a_{p_char}_20_att02.bin", f"a_{p_char}_01_sc_att02.bin"),
            "Hit": pick_first(f"a_{p_char}_20_strock.bin"),
        }
        ts_cands = sorted(f for f in existing if f.startswith(f"a_{p_char}_ts_"))
        if ts_cands:
            scythe_map["Skill"] = ts_cands[0]
        for suffix, bin_name in scythe_map.items():
            if bin_name:
                specs.append({
                    "gender": gender,
                    "mesh_stem": mesh_stem,
                    "asset_name": f"{mesh_stem}Scythe_{suffix}",
                    "bin_file": str(anim_dir / bin_name),
                    "loop": suffix in ("Idle", "Walk", "Run"),
                })

        # 3. Dagger (code 04 + ts skills)
        dagger_map = {
            "Idle": pick_first(f"a_{p_char}_04_stay.bin"),
            "Walk": pick_first(f"a_{p_char}_04_walk.bin"),
            "Run": pick_first(f"a_{p_char}_04_run.bin"),
            "Attack": pick_first(f"a_{p_char}_04_att01.bin"),
            "Attack2": pick_first(f"a_{p_char}_04_att02.bin"),
            "Hit": pick_first(f"a_{p_char}_04_strock.bin"),
        }
        if len(ts_cands) >= 2:
            dagger_map["Skill"] = ts_cands[1]
        elif ts_cands:
            dagger_map["Skill"] = ts_cands[0]
        for suffix, bin_name in dagger_map.items():
            if bin_name:
                specs.append({
                    "gender": gender,
                    "mesh_stem": mesh_stem,
                    "asset_name": f"{mesh_stem}Dagger_{suffix}",
                    "bin_file": str(anim_dir / bin_name),
                    "loop": suffix in ("Idle", "Walk", "Run"),
                })

        # 4. Social Emotes
        emote_map = {
            "Emote_Rest": pick_first(f"a_{p_char}_01_stemina.bin", f"a_{p_char}_00_stemina.bin"),
            "Emote_Wave": pick_first(f"a_{p_char}_wave_hiphop.bin", f"a_{p_char}_backflip.bin"),
            "Emote_Dance": pick_first(f"a_{p_char}_cabal_dance.bin", f"a_{p_char}_breakdance_freeze.bin", f"a_{p_char}_tut_dance.bin"),
        }
        for suffix, bin_name in emote_map.items():
            if bin_name:
                specs.append({
                    "gender": gender,
                    "mesh_stem": mesh_stem,
                    "asset_name": f"{mesh_stem}{suffix}",
                    "bin_file": str(anim_dir / bin_name),
                    "loop": suffix in ("Emote_Rest", "Emote_Dance"),
                })

    return specs


def select_curated_sfx_manifest(client_dir: Path, audio_tsv_path: Path) -> list[dict]:
    """Select ~95 curated new SFX WAVs (<= 25 MB total) without duplicating existing AudioRegistry rows."""
    existing_rows = []
    existing_files = set()
    existing_keys = set()
    if audio_tsv_path.exists():
        with open(audio_tsv_path, "r", encoding="utf-8") as f:
            for r in csv.DictReader(f, delimiter="\t"):
                existing_rows.append(r)
                existing_keys.add(r["LogicalKey"].lower())
                src = r.get("SourceFile", "")
                if src.startswith("sounds/"):
                    existing_files.add(Path(src).name.lower())

    sfx_dir = client_dir / "sounds" / "sfx"
    wavs = {p.name.lower(): p for p in sfx_dir.glob("*.wav")}

    selected: list[dict] = []
    used_files = set(existing_files)
    total_bytes = 0
    max_bytes = 24 * 1024 * 1024  # strict <= 25 MB headroom

    def add_sfx(logical_key: str, filename: str) -> bool:
        nonlocal total_bytes
        fn = filename.lower()
        if fn not in wavs or fn in used_files or logical_key.lower() in existing_keys:
            return False
        sz = wavs[fn].stat().st_size
        if total_bytes + sz > max_bytes:
            return False
        used_files.add(fn)
        existing_keys.add(logical_key.lower())
        total_bytes += sz
        selected.append({
            "LogicalKey": logical_key,
            "Category": "SFX",
            "AssetPath": f"/Game/Audio/SFX/{logical_key}.{logical_key}",
            "SourceFile": f"sounds/sfx/{wavs[fn].name}",
            "SrcFull": str(wavs[fn]),
            "Bytes": sz,
        })
        return True

    # 1. PK Combo 06..13
    for idx, suffix in [
        (6, "dominating"), (7, "mega_kill"), (8, "unstoppable"), (9, "wicked_sick"),
        (10, "monster_kill"), (11, "god_like"), (12, "holy_shit"), (13, "ownage"),
    ]:
        fn = f"pk_combo_{idx:02d}_{suffix}.wav"
        add_sfx(f"SFX_Ran_pk_combo_{idx:02d}_{suffix}", fn)

    # 2. Level EGP sound (world_fire)
    add_sfx("SFX_Ran_06000485", "06000485.wav")

    # 3. Deterministic curated picks by prefix (<= 400 KB each)
    def pick_from_prefix(pref: str, count: int) -> list[Path]:
        cands = [
            p for nm, p in wavs.items()
            if nm.startswith(pref) and nm not in used_files and 1024 <= p.stat().st_size <= 400 * 1024
        ]
        cands.sort(key=lambda p: (p.stat().st_size, p.name))
        return cands[:count]

    semantic_groups = [
        ("050", [
            "SFX_Ran_UI_Open", "SFX_Ran_UI_Close", "SFX_Ran_Box_Open", "SFX_Ran_Grind_OK",
            "SFX_Ran_Grind_Fail", "SFX_Ran_Trade_OK", "SFX_Ran_Quest_Accept", "SFX_Ran_Quest_Done",
            "SFX_Ran_Equip", "SFX_Ran_Unequip", "SFX_Ran_SkillLearn", "SFX_Ran_UI_Tab",
            "SFX_Ran_UI_Hover", "SFX_Ran_UI_Error", "SFX_Ran_Shop_Buy", "SFX_Ran_Shop_Sell",
        ]),
        ("000", [
            "SFX_Ran_Vehicle_Mount", "SFX_Ran_Vehicle_Dismount", "SFX_Ran_Vehicle_Boost", "SFX_Ran_Vehicle_Step",
            "SFX_Ran_Sword_Swing_02", "SFX_Ran_Bow_Release_02", "SFX_Ran_Gun_Reload", "SFX_Ran_Item_Drop",
            "SFX_Ran_Shield_Block", "SFX_Ran_Door_Open", "SFX_Ran_Item_Repair", "SFX_Ran_Storage_Open",
        ]),
        ("020", [
            "SFX_Ran_Scythe_Cast", "SFX_Ran_Scythe_Hit", "SFX_Ran_Dagger_Cast", "SFX_Ran_Dagger_Hit",
            "SFX_Ran_Brawler_Skill_01", "SFX_Ran_Brawler_Skill_02", "SFX_Ran_Sword_Skill_01", "SFX_Ran_Sword_Skill_02",
            "SFX_Ran_Bow_Skill_01", "SFX_Ran_Bow_Skill_02", "SFX_Ran_Staff_Skill_01", "SFX_Ran_Staff_Skill_02",
            "SFX_Ran_Gun_Skill_01", "SFX_Ran_Gun_Skill_02", "SFX_Ran_Scythe_Skill_01", "SFX_Ran_Dagger_Skill_01",
            "SFX_Ran_Dash", "SFX_Ran_Jump",
        ]),
        ("060", [
            "SFX_Ran_Elem_Buff", "SFX_Ran_Elem_Laser", "SFX_Ran_Elem_SwordWave", "SFX_Ran_Teleport",
            "SFX_Ran_Elem_Dark", "SFX_Ran_Elem_Earth", "SFX_Ran_Elem_Wind", "SFX_Ran_Aura_On",
            "SFX_Ran_Debuff", "SFX_Ran_Stun", "SFX_Ran_Resurrect", "SFX_Ran_Recall",
            "SFX_Ran_Magic_Cast_01", "SFX_Ran_Magic_Cast_02", "SFX_Ran_Magic_Hit_01", "SFX_Ran_Magic_Hit_02",
        ]),
        ("010", [
            "SFX_Ran_Mob_Attack_01", "SFX_Ran_Mob_Attack_02", "SFX_Ran_Mob_Attack_03", "SFX_Ran_Mob_Attack_04",
            "SFX_Ran_Mob_Step", "SFX_Ran_Mob_Aggro_01", "SFX_Ran_Mob_Aggro_02", "SFX_Ran_Mob_Hit_02",
            "SFX_Ran_Mob_Hit_03", "SFX_Ran_Mob_Die_02", "SFX_Ran_Mob_Die_03", "SFX_Ran_Mob_Cast_01",
        ]),
        ("040", [
            "SFX_Ran_Boss_Attack", "SFX_Ran_Boss_Skill_01", "SFX_Ran_Boss_Roar", "SFX_Ran_Boss_Step",
        ]),
    ]

    for pref, keys_list in semantic_groups:
        cands = pick_from_prefix(pref, len(keys_list))
        for kname, wav_p in zip(keys_list, cands):
            add_sfx(kname, wav_p.name)

    return selected


# ---------------------------------------------------------------------------
# Ran .bin Animation Decoder (SAnimContainer)
# ---------------------------------------------------------------------------

def _decomp_quat(dw1: int, dw2: int) -> tuple[float, float, float, float]:
    """Return (x, y, z, w) matching SAnimation.cpp::DecompressionQuaternion."""
    x = ((dw1 >> 16) - 32767) / 32768.0
    y = ((dw1 & 0xFFFF) - 32767) / 32768.0
    z = ((dw2 >> 16) - 32767) / 32768.0
    w = (dw2 & 0xFFFF) / 65535.0
    n = math.sqrt(x * x + y * y + z * z + w * w)
    if n > 1e-8:
        x /= n; y /= n; z /= n; w /= n
    else:
        x, y, z, w = 0.0, 0.0, 0.0, 1.0
    return (x, y, z, w)


def _mat4_to_trs_dx(m: tuple[float, ...]) -> tuple[tuple[float, float, float], tuple[float, float, float, float], tuple[float, float, float]]:
    """Decompose row-major D3DXMATRIX into (pos, q_xyzw, scale)."""
    tx, ty, tz = m[12], m[13], m[14]
    sx = math.sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]) or 1.0
    sy = math.sqrt(m[4] * m[4] + m[5] * m[5] + m[6] * m[6]) or 1.0
    sz = math.sqrt(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]) or 1.0
    # Rotation matrix rows (transposed for column-major formula -> transpose)
    r00, r01, r02 = m[0] / sx, m[4] / sy, m[8] / sz
    r10, r11, r12 = m[1] / sx, m[5] / sy, m[9] / sz
    r20, r21, r22 = m[2] / sx, m[6] / sy, m[10] / sz
    tr = r00 + r11 + r22
    if tr > 0.0:
        s = math.sqrt(tr + 1.0) * 2.0
        qw = 0.25 * s
        qx = (r21 - r12) / s
        qy = (r02 - r20) / s
        qz = (r10 - r01) / s
    elif r00 > r11 and r00 > r22:
        s = math.sqrt(1.0 + r00 - r11 - r22) * 2.0
        qw = (r21 - r12) / s
        qx = 0.25 * s
        qy = (r01 + r10) / s
        qz = (r02 + r20) / s
    elif r11 > r22:
        s = math.sqrt(1.0 + r11 - r00 - r22) * 2.0
        qw = (r02 - r20) / s
        qx = (r01 + r10) / s
        qy = 0.25 * s
        qz = (r12 + r21) / s
    else:
        s = math.sqrt(1.0 + r22 - r00 - r11) * 2.0
        qw = (r10 - r01) / s
        qx = (r02 + r20) / s
        qy = (r12 + r21) / s
        qz = 0.25 * s
    return (tx, ty, tz), (qx, qy, qz, qw), (sx, sy, sz)


def parse_ran_anim_bin(bin_path: str, scd, keys, aes) -> dict[str, list[tuple]]:
    """Decode Ran .bin animation into {bone_name: [(time_ticks, pos_xyz, quat_xyzw, scale_xyz), ...]}."""
    raw = Path(bin_path).read_bytes()
    unw = scd.unwrap_envelope_loop(raw, keys, aes)
    if len(unw) < 136:
        raise ValueError(f"Short .bin file: {bin_path}")
    fv = struct.unpack_from("<I", unw, 128)[0]
    pay = unw[132:]
    if fv >= 0x0201:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["2021_ANI_BIN_V1"])
    elif fv >= 0x0200:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["ANI_BIN_VER_1"])

    o = 0
    anim_list: dict[str, list[tuple]] = {}
    upbody_list: dict[str, list[tuple]] = {}

    def _read_mat_keys(cur_o: int, c_mat: int) -> tuple[int, list[tuple]]:
        mat_keys = []
        if c_mat == 0:
            return cur_o, mat_keys
        # SMatrixKey is 80B aligned (4B tm + 12B pad + 64B D3DXMATRIXA16) or 68B packed
        use_80 = (cur_o + c_mat * 80 <= len(pay))
        if use_80 and cur_o + 80 <= len(pay):
            # Sanity check: matrix elements at +16 vs +4
            m_test = struct.unpack_from("<16f", pay, cur_o + 16)
            if not all(abs(x) < 1e6 for x in m_test):
                use_80 = False
        stride = 80 if use_80 else 68
        mat_off = 16 if use_80 else 4
        for _ in range(c_mat):
            tm = struct.unpack_from("<I", pay, cur_o)[0]
            m16 = struct.unpack_from("<16f", pay, cur_o + mat_off)
            cur_o += stride
            p, q, s = _mat4_to_trs_dx(m16)
            mat_keys.append((tm, p, q, s))
        return cur_o, mat_keys

    def read_list(cur_o: int, out_dict: dict[str, list[tuple]]) -> int:
        if cur_o + 4 > len(pay):
            return cur_o
        n_ani = struct.unpack_from("<I", pay, cur_o)[0]
        cur_o += 4
        for _ in range(n_ani):
            if cur_o + 4 > len(pay):
                break
            aver = struct.unpack_from("<I", pay, cur_o)[0]
            cur_o += 4

            rot_keys = []
            pos_keys = []
            scl_keys = []
            qpos_keys = []
            mat_keys = []
            bname = ""

            if aver in (0x0100, 0x0101):
                c_pos = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                pos_keys = [struct.unpack_from("<I3f", pay, cur_o + k * 16) for k in range(c_pos)]
                cur_o += c_pos * 16
                c_rot = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                rot_keys = [struct.unpack_from("<I4f", pay, cur_o + k * 20) for k in range(c_rot)]
                cur_o += c_rot * 20
                c_scl = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                scl_keys = [struct.unpack_from("<I3f", pay, cur_o + k * 16) for k in range(c_scl)]
                cur_o += c_scl * 16
                c_mat = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                cur_o, mat_keys = _read_mat_keys(cur_o, c_mat)
                if aver == 0x0101:
                    c_qpos = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                    for _ in range(c_qpos):
                        tm, sx, sy, sz, px, py, pz, dw1, dw2 = struct.unpack_from("<I6f2I", pay, cur_o)
                        cur_o += 36
                        qpos_keys.append((tm, (px, py, pz), _decomp_quat(dw1, dw2), (sx, sy, sz)))
                blen = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                bname = pay[cur_o : cur_o + blen].split(b"\x00", 1)[0].decode("ascii", errors="ignore")
                cur_o += blen
            elif aver in (0x0102, 0x0103):
                blen = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                if blen > 256 or cur_o + blen > len(pay):
                    break
                bname = pay[cur_o : cur_o + blen].split(b"\x00", 1)[0].decode("ascii", errors="ignore")
                cur_o += blen
                if aver == 0x0103:
                    c_rot = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                    rot_keys = [struct.unpack_from("<I4f", pay, cur_o + k * 20) for k in range(c_rot)]
                    cur_o += c_rot * 20
                    cur_o += 4  # dwGarbage
                    c_pos = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                    pos_keys = [struct.unpack_from("<I3f", pay, cur_o + k * 16) for k in range(c_pos)]
                    cur_o += c_pos * 16
                    c_qpos = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                    for _ in range(c_qpos):
                        tm, sx, sy, sz, px, py, pz, dw1, dw2 = struct.unpack_from("<I6f2I", pay, cur_o)
                        cur_o += 36
                        qpos_keys.append((tm, (px, py, pz), _decomp_quat(dw1, dw2), (sx, sy, sz)))
                    c_mat = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                    cur_o, mat_keys = _read_mat_keys(cur_o, c_mat)
                    cur_o += 4  # dwGarbage2
                    c_scl = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                    scl_keys = [struct.unpack_from("<I3f", pay, cur_o + k * 16) for k in range(c_scl)]
                    cur_o += c_scl * 16
                else:
                    c_rot = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                    rot_keys = [struct.unpack_from("<I4f", pay, cur_o + k * 20) for k in range(c_rot)]
                    cur_o += c_rot * 20
                    c_pos = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                    pos_keys = [struct.unpack_from("<I3f", pay, cur_o + k * 16) for k in range(c_pos)]
                    cur_o += c_pos * 16
                    cur_o += 4  # dwGarbageValue
                    c_qpos = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                    for _ in range(c_qpos):
                        tm, sx, sy, sz, px, py, pz, dw1, dw2 = struct.unpack_from("<I6f2I", pay, cur_o)
                        cur_o += 36
                        qpos_keys.append((tm, (px, py, pz), _decomp_quat(dw1, dw2), (sx, sy, sz)))
                    cur_o += 4  # dwGarbageValue
                    c_mat = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                    cur_o, mat_keys = _read_mat_keys(cur_o, c_mat)
                    c_scl = struct.unpack_from("<I", pay, cur_o)[0]; cur_o += 4
                    scl_keys = [struct.unpack_from("<I3f", pay, cur_o + k * 16) for k in range(c_scl)]
                    cur_o += c_scl * 16
            else:
                raise ValueError(f"Unsupported SAnimation version 0x{aver:x} in {bin_path}")

            if not bname:
                continue
            if qpos_keys:
                out_dict[bname] = qpos_keys
            elif mat_keys:
                out_dict[bname] = mat_keys
            elif pos_keys or rot_keys:
                # Merge separate pos/rot/scl keys by timestamp
                times = sorted({k[0] for k in pos_keys} | {k[0] for k in rot_keys} | {k[0] for k in scl_keys})
                pos_map = {k[0]: (k[1], k[2], k[3]) for k in pos_keys}
                rot_map = {k[0]: (k[1], k[2], k[3], k[4]) for k in rot_keys}
                scl_map = {k[0]: (k[1], k[2], k[3]) for k in scl_keys}
                last_p = pos_keys[0][1:4] if pos_keys else (0.0, 0.0, 0.0)
                last_q = rot_keys[0][1:5] if rot_keys else (0.0, 0.0, 0.0, 1.0)
                last_s = scl_keys[0][1:4] if scl_keys else (1.0, 1.0, 1.0)
                merged = []
                for tm in times:
                    last_p = pos_map.get(tm, last_p)
                    last_q = rot_map.get(tm, last_q)
                    last_s = scl_map.get(tm, last_s)
                    merged.append((tm, last_p, last_q, last_s))
                out_dict[bname] = merged
        return cur_o

    if fv == 0x0100:
        o = read_list(o, anim_list)
    elif fv == 0x0101:
        o = read_list(o, anim_list)
        o = read_list(o, upbody_list)
    elif fv == 0x0103:
        o = read_list(o, upbody_list)
        o += 4  # dwGarbageValue
        o = read_list(o, anim_list)
    elif fv == 0x0104:
        o = read_list(o, anim_list)
        o = read_list(o, upbody_list)
        o = read_list(o, upbody_list)
    else:
        # 0x0102, 0x0200, 0x0201
        o = read_list(o, upbody_list)
        o = read_list(o, anim_list)

    tracks: dict[str, list[tuple]] = dict(upbody_list)
    tracks.update(anim_list)  # Full-body m_listAnimation authoritative
    return tracks


# ---------------------------------------------------------------------------
# Skeleton MXF Reader (xof 0303bin / 0303txt)
# ---------------------------------------------------------------------------

def load_binary_skin_203_key(key_dir: str) -> bytes:
    h_path = Path(key_dir) / "BinaryAssetKeys203.generated.h"
    txt = h_path.read_text(encoding="utf-8", errors="ignore")
    m = re.search(r"BinarySkin203\s*\[[^\]]+\]\s*=\s*\{([^}]+)\}", txt, re.S)
    if not m:
        raise RuntimeError(f"BinarySkin203 not found in {h_path}")
    return bytes(int(x, 0) & 0xFF for x in re.findall(r"0x[0-9A-Fa-f]+", m.group(1)))


def load_binary_texture_203_key(key_dir: str) -> bytes:
    h_path = Path(key_dir) / "BinaryAssetKeys203.generated.h"
    txt = h_path.read_text(encoding="utf-8", errors="ignore")
    m = re.search(r"BinaryTexture203\s*\[[^\]]+\]\s*=\s*\{([^}]+)\}", txt, re.S)
    if not m:
        raise RuntimeError(f"BinaryTexture203 not found in {h_path}")
    return bytes(int(x, 0) & 0xFF for x in re.findall(r"0x[0-9A-Fa-f]+", m.group(1)))


def _decompress_xof_if_zip(data: bytes) -> bytes:
    if len(data) >= 24 and data[:12] in (b"xof 0303bzip", b"xof 0303tzip"):
        import zlib
        kind = b"xof 0303bin " if data[:12] == b"xof 0303bzip" else b"xof 0303txt "
        out = bytearray(kind + data[12:16])
        pos = 20  # skip 16B header + 4B total uncompressed size
        prev_chunk = b""
        while pos + 4 <= len(data):
            _uncomp_sz, comp_sz = struct.unpack_from("<HH", data, pos)
            pos += 4
            if comp_sz < 2 or pos + comp_sz > len(data):
                break
            chunk = data[pos : pos + comp_sz]
            pos += comp_sz
            if chunk[:2] == b"CK":
                dec_obj = zlib.decompressobj(-15, zdict=prev_chunk[-32768:])
                plain = dec_obj.decompress(chunk[2:]) + dec_obj.flush()
                out.extend(plain)
                prev_chunk = plain
        return bytes(out)
    return data


def decrypt_mxf_bytes(path: Path, key203: bytes, scd=None) -> bytes:
    raw = path.read_bytes()
    if len(raw) >= 12:
        ver, length, _ = struct.unpack_from("<III", raw, 0)
        if 0 < length == len(raw) - 12:
            pay = raw[12:]
            if ver == 0x4D580001:
                return _decompress_xof_if_zip(bytes(((b - 0xFF) & 0xFF) ^ key203[i % 256] for i, b in enumerate(pay)))
            if ver == 0x0100:
                return _decompress_xof_if_zip(bytes(((b + 0x04) & 0xFF) ^ 0x48 for b in pay))
            # v2..v4 fallback if needed
            return _decompress_xof_if_zip(pay)
    return _decompress_xof_if_zip(raw)


def parse_xof_frame_hierarchy(x_bytes: bytes) -> list[dict]:
    """Parse Frame hierarchy + primary FrameTransformMatrix from xof 0303bin or 0303txt."""
    if x_bytes[:16].startswith(b"xof 0303bin"):
        o = 16
        toks = []
        nbytes = len(x_bytes)
        while o + 2 <= nbytes:
            tok = struct.unpack_from("<H", x_bytes, o)[0]; o += 2
            if tok == 1:
                ln = struct.unpack_from("<I", x_bytes, o)[0]; o += 4
                toks.append(("NAME", x_bytes[o : o + ln].decode("ascii", errors="ignore"))); o += ln
            elif tok == 2:
                ln = struct.unpack_from("<I", x_bytes, o)[0]; o += 4
                toks.append(("STRING", x_bytes[o : o + ln].decode("latin1", errors="ignore"))); o += ln + 2
            elif tok == 3:
                o += 4
                toks.append(("INT", 0))
            elif tok == 5:
                o += 16
                toks.append(("GUID", None))
            elif tok == 6:
                cnt = struct.unpack_from("<I", x_bytes, o)[0]; o += 4 + cnt * 4
                toks.append(("ILIST", cnt))
            elif tok == 7:
                cnt = struct.unpack_from("<I", x_bytes, o)[0]
                vals = struct.unpack_from(f"<{cnt}f", x_bytes, o + 4)
                o += 4 + cnt * 4
                toks.append(("FLIST", vals))
            elif tok == 10:
                toks.append(("{", "{"))
            elif tok == 11:
                toks.append(("}", "}"))
            elif tok == 31:
                toks.append(("KW", 31))
            elif 40 <= tok <= 55:
                toks.append(("KW", tok))
        frames: list[dict] = []
        stack: list[tuple[str, int]] = []  # (kind, frame_idx)
        i = 0
        nt = len(toks)
        while i < nt:
            t = toks[i]
            if t == ("NAME", "Frame") and i + 2 < nt and toks[i + 1][0] == "NAME" and toks[i + 2][0] == "{":
                fname = toks[i + 1][1]
                parent_idx = next((idx for kind, idx in reversed(stack) if kind == "Frame" and idx >= 0), -1)
                fidx = len(frames)
                frames.append({"name": fname, "parent_index": parent_idx, "mat": None})
                stack.append(("Frame", fidx))
                i += 3
                continue
            elif t == ("NAME", "Frame") and i + 1 < nt and toks[i + 1][0] == "{":
                stack.append(("AnonFrame", -1))
                i += 2
                continue
            elif t == ("NAME", "FrameTransformMatrix") and i + 1 < nt and toks[i + 1][0] == "{":
                # Only assign if direct parent on stack is a named Frame whose mat is still None
                if stack and stack[-1][0] == "Frame":
                    fidx = stack[-1][1]
                    if frames[fidx]["mat"] is None:
                        j = i + 2
                        while j < nt and toks[j][0] != "FLIST":
                            j += 1
                        if j < nt:
                            frames[fidx]["mat"] = toks[j][1][:16]
                stack.append(("FTM", -1))
                i += 2
                continue
            elif t[0] == "{":
                stack.append(("OTHER", -1))
            elif t[0] == "}":
                if stack:
                    stack.pop()
            i += 1
        return frames

    # Text .x fallback
    txt = x_bytes.decode("latin1", errors="ignore")
    # Strip comments
    txt = re.sub(r"//[^\n]*|#[^\n]*", "", txt)
    tokens = re.findall(r"FrameTransformMatrix|Frame|[{}]|[-+]?\d*\.?\d+(?:[eE][-+]?\d+)?|[A-Za-z_][A-Za-z0-9_.\-]*", txt)
    frames = []
    stack = []
    i = 0
    nt = len(tokens)
    while i < nt:
        tok = tokens[i]
        if tok == "Frame" and i + 2 < nt and tokens[i + 1] not in ("{", "}") and tokens[i + 2] == "{":
            fname = tokens[i + 1]
            parent_idx = next((idx for kind, idx in reversed(stack) if kind == "Frame" and idx >= 0), -1)
            fidx = len(frames)
            frames.append({"name": fname, "parent_index": parent_idx, "mat": None})
            stack.append(("Frame", fidx))
            i += 3
            continue
        elif tok == "Frame" and i + 1 < nt and tokens[i + 1] == "{":
            stack.append(("AnonFrame", -1))
            i += 2
            continue
        elif tok == "FrameTransformMatrix" and i + 1 < nt and tokens[i + 1] == "{":
            if stack and stack[-1][0] == "Frame":
                fidx = stack[-1][1]
                if frames[fidx]["mat"] is None:
                    vals = []
                    j = i + 2
                    while j < nt and len(vals) < 16 and tokens[j] != "}":
                        try:
                            vals.append(float(tokens[j]))
                        except ValueError:
                            pass
                        j += 1
                    if len(vals) == 16:
                        frames[fidx]["mat"] = tuple(vals)
            stack.append(("FTM", -1))
            i += 2
            continue
        elif tok == "{":
            stack.append(("OTHER", -1))
        elif tok == "}":
            if stack:
                stack.pop()
        i += 1
    return frames


# ---------------------------------------------------------------------------
# Stage Phase (Python + Blender 5.2.2 LTS)
# ---------------------------------------------------------------------------

def stage_all(args) -> dict:
    root = project_root()
    sys.path.insert(0, str(root / "Tools"))
    import sync_client_data as scd

    client = Path(args.client_dir)
    ran_data = root / "Content" / "RanData"
    stage_dir = root / "Saved" / "BlenderExports" / "PhaseC" / "Bake"
    if stage_dir.exists():
        shutil.rmtree(stage_dir, ignore_errors=True)
    tex_eff_src_dir = stage_dir / "RawEffTex"
    tex_eff_png_dir = stage_dir / "LevelEditTex"
    tex_rank_png_dir = stage_dir / "Ranks"
    sfx_stage_dir = stage_dir / "SFX"
    anim_stage_dir = stage_dir / "PlayerV2Anims"
    for d in (tex_eff_src_dir, tex_eff_png_dir, tex_rank_png_dir, sfx_stage_dir, anim_stage_dir):
        d.mkdir(parents=True, exist_ok=True)

    # 1. Collect ~25 unique used Effect textures (MapEffectsRegistry x EffectEgpRegistry)
    with open(ran_data / "MapEffectsRegistry.tsv", "r", encoding="utf-8") as f:
        used_egp = {r["EgpStem"].strip().lower() for r in csv.DictReader(f, delimiter="\t") if r.get("EgpStem")}
    used_tex_stems: set[str] = set()
    with open(ran_data / "EffectEgpRegistry.tsv", "r", encoding="utf-8") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            if r["EgpStem"].strip().lower() in used_egp and r.get("TextureStem"):
                used_tex_stems.add(r["TextureStem"].strip().lower())

    eff_files: dict[str, Path] = {}
    for p in (client / "textures").rglob("*"):
        if p.is_file():
            eff_files.setdefault(p.stem.lower(), p)
    for p in (client / "textures" / "effect").iterdir():
        if p.is_file():
            eff_files[p.stem.lower()] = p
    eff_convert_list = []
    for st in sorted(used_tex_stems):
        if st in eff_files:
            src_p = eff_files[st]
            eff_convert_list.append({
                "src": str(src_p),
                "dst": str(tex_eff_png_dir / f"T_Eff_{st}.png"),
                "stem": st,
            })

    # 2. Rank textures + gui_mmr.dds
    rank_convert_list = []
    for i in range(1, 11):
        r1 = client / "textures" / "ranks" / f"rank{i}.png"
        if r1.exists():
            shutil.copy2(r1, tex_rank_png_dir / f"T_RanRank_{i:02d}.png")
        r2 = client / "textures" / "ranks2" / f"rank{i}.png"
        if r2.exists():
            shutil.copy2(r2, tex_rank_png_dir / f"T_RanRank2_{i:02d}.png")
    mmr_dds = client / "textures" / "gui_mmr.dds"
    if mmr_dds.exists():
        rank_convert_list.append({
            "src": str(mmr_dds),
            "dst": str(tex_rank_png_dir / "T_RanGui_MMR.png"),
            "stem": "gui_mmr",
        })

    # 3. Curated SFX WAVs
    sfx_manifest = select_curated_sfx_manifest(client, ran_data / "AudioRegistry.tsv")
    for item in sfx_manifest:
        dst_wav = sfx_stage_dir / f"{item['LogicalKey']}.wav"
        shutil.copy2(item["SrcFull"], dst_wav)
        item["StagedWav"] = str(dst_wav)

    # 4. Decode PlayerV2 skeletons (b_m.mxf, b_w.mxf) & 94 .bin animations into JSON spec for Blender worker
    keys = scd.RuntimeKeyring(args.key_dir)
    aes = scd.AesEcbProvider()
    key203 = load_binary_skin_203_key(args.key_dir)
    try:
        bm_x = decrypt_mxf_bytes(client / "data" / "skeleton" / "b_m.mxf", key203)
        bw_x = decrypt_mxf_bytes(client / "data" / "skeleton" / "b_w.mxf", key203)
        skel_frames = {
            "M": parse_xof_frame_hierarchy(bm_x),
            "W": parse_xof_frame_hierarchy(bw_x),
        }

        clip_specs = build_player_v2_clip_specs(client / "data" / "animation")
        for spec in clip_specs:
            tracks = parse_ran_anim_bin(spec["bin_file"], scd, keys, aes)
            fbx_out = anim_stage_dir / f"{spec['asset_name']}.fbx"
            spec["fbx_path"] = str(fbx_out)
            spec["tracks"] = tracks
    finally:
        aes.close()

    job = {
        "image_converts": eff_convert_list + rank_convert_list,
        "skel_frames": skel_frames,
        "clip_specs": clip_specs,
    }
    job_path = stage_dir / "blender_job.json"
    job_path.write_text(json.dumps(job), encoding="utf-8")

    # Launch Blender 5.2.2 LTS once to convert images + export all 94 PlayerV2 anim FBXs!
    cmd = [
        args.blender,
        "--background",
        "--python", str(Path(__file__).resolve()),
        "--",
        "--blender-worker",
        str(job_path),
    ]
    print(f"[BakeStage] Running Blender 5.2.2 LTS for {len(job['image_converts'])} textures + {len(clip_specs)} PlayerV2 anim FBXs...")
    res = subprocess.run(cmd, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"Blender worker failed with exit code {res.returncode}")

    manifest = {
        "eff_textures": [
            {"stem": x["stem"], "png": x["dst"], "asset_name": f"T_Eff_{x['stem']}"}
            for x in eff_convert_list if os.path.isfile(x["dst"])
        ],
        "rank_textures": [
            {"png": str(tex_rank_png_dir / f"T_RanRank_{i:02d}.png"), "dest": "/Game/RanUI/Ranks", "asset_name": f"T_RanRank_{i:02d}"}
            for i in range(1, 11) if (tex_rank_png_dir / f"T_RanRank_{i:02d}.png").exists()
        ] + [
            {"png": str(tex_rank_png_dir / f"T_RanRank2_{i:02d}.png"), "dest": "/Game/RanUI/Ranks2", "asset_name": f"T_RanRank2_{i:02d}"}
            for i in range(1, 11) if (tex_rank_png_dir / f"T_RanRank2_{i:02d}.png").exists()
        ] + ([
            {"png": str(tex_rank_png_dir / "T_RanGui_MMR.png"), "dest": "/Game/RanUI/Ranks", "asset_name": "T_RanGui_MMR"}
        ] if (tex_rank_png_dir / "T_RanGui_MMR.png").exists() else []),
        "sfx": sfx_manifest,
        "player_anims": [
            {
                "gender": s["gender"],
                "mesh_stem": s["mesh_stem"],
                "asset_name": s["asset_name"],
                "fbx_path": s["fbx_path"],
                "loop": s["loop"],
            }
            for s in clip_specs if os.path.isfile(s["fbx_path"])
        ],
    }
    manifest_path = stage_dir / "ue_import_manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    sfx_mb = sum(x["Bytes"] for x in sfx_manifest) / (1024 * 1024)
    print(f"[BakeStage OK] EffTex={len(manifest['eff_textures'])} RankTex={len(manifest['rank_textures'])} SFX={len(manifest['sfx'])} ({sfx_mb:.2f} MB) PlayerAnims={len(manifest['player_anims'])}")
    return manifest


# ---------------------------------------------------------------------------
# Blender Worker (runs inside Blender 5.2.2 LTS)
# ---------------------------------------------------------------------------

def run_blender_worker(job_path: str) -> None:
    import bpy
    import mathutils

    job = json.loads(Path(job_path).read_text(encoding="utf-8"))

    # 1. Convert DDS/TGA/BMP -> RGBA PNG cleanly
    for item in job["image_converts"]:
        src = item["src"]
        dst = item["dst"]
        try:
            img = bpy.data.images.load(src, check_existing=False)
            if not img.has_data:
                _ = img.pixels[0]
            img.filepath_raw = dst
            img.file_format = "PNG"
            if bpy.context.scene.render.image_settings:
                bpy.context.scene.render.image_settings.file_format = "PNG"
                bpy.context.scene.render.image_settings.color_mode = "RGBA"
            img.save()
            bpy.data.images.remove(img)
        except Exception as e:
            print(f"[BlenderTexWarn] Failed {src}: {e}")

    # 2. Export PlayerV2 animation FBXs matching SKM_RanPlayer_Master & SKM_RanPlayer_Female
    # Exact verified Scene_Root & Bip01 / Bip01_Pelvis calibration from existing PlayerV2 assets
    GENDER_CFG = {
        "M": {
            "scene_pos_ue": (0.086, 8.818, 170.572),
            "scene_scale_ue": 0.0930,
            "bip01_pos_ue": (1.729, -3.085, 102.101),
            "pelvis_pos_ue": (-151.732, 5.325, -828.253),
            "pelvis_q_ue": (0.5, -0.5, 0.5, 0.5),
            "rest_bip01_y_ran": 9.5918,
        },
        "W": {
            "scene_pos_ue": (0.000, 8.739, 167.036),
            "scene_scale_ue": 0.0968,
            "bip01_pos_ue": (14.858, -2.037, 94.241),
            "pelvis_pos_ue": (-67.187, 14.781, -842.624),
            "pelvis_q_ue": (0.5, -0.5, 0.5, 0.5),
            "rest_bip01_y_ran": 8.7664,
        },
    }

    def dx_to_bl_trs(pos_dx, q_xyzw_dx, scl_dx=(1.0, 1.0, 1.0)):
        px, py, pz = pos_dx
        qx, qy, qz, qw = q_xyzw_dx
        # UE5 = (100*px, -100*pz, 100*py), q_ue = (qx, -qz, qy, qw)
        # Blender (axis_forward='X', axis_up='Z') flips Y: (x, -y, z) -> (100*px, 100*pz, 100*py), q_bl = (qw, -qx, -qz, -qy)
        t_bl = mathutils.Vector((100.0 * px, 100.0 * pz, 100.0 * py))
        q_bl = mathutils.Quaternion((qw, -qx, -qz, -qy)).normalized()
        s_bl = mathutils.Vector(scl_dx)
        return t_bl, q_bl, s_bl

    def ue_to_bl_trs(pos_ue, q_xyzw_ue, scl_ue=(1.0, 1.0, 1.0)):
        lx, ly, lz = pos_ue
        qx, qy, qz, qw = q_xyzw_ue
        t_bl = mathutils.Vector((lx, -ly, lz))
        q_bl = mathutils.Quaternion((qw, -qx, qy, -qz)).normalized()
        s_bl = mathutils.Vector(scl_ue)
        return t_bl, q_bl, s_bl

    # Cache built armatures per gender
    def build_armature(gender: str):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        scene = bpy.context.scene
        scene.unit_settings.system = "METRIC"
        scene.unit_settings.scale_length = 0.01
        scene.render.fps = 30
        scene.render.fps_base = 1.0

        cfg = GENDER_CFG[gender]
        frames = job["skel_frames"][gender]

        # Ensure SKILL.md §3 hierarchy invariants
        name_to_idx = {f["name"]: idx for idx, f in enumerate(frames)}
        if "Bip01_L_Hand" in name_to_idx and "Bip01_L_Forearm" in name_to_idx:
            frames[name_to_idx["Bip01_L_Hand"]]["parent_index"] = name_to_idx["Bip01_L_Forearm"]

        # Compute local blender matrix for each bone in skeleton
        rest_locals: list[mathutils.Matrix] = []
        worlds: list[mathutils.Matrix] = []
        for idx, f in enumerate(frames):
            bname = f["name"]
            if bname == "Scene_Root":
                t, q, s = ue_to_bl_trs(cfg["scene_pos_ue"], (0, 0, 0, 1), (1, 1, 1))
            elif bname == "Bip01":
                t, q, s = ue_to_bl_trs(cfg["bip01_pos_ue"], (0, 0, 0.7071068, 0.7071068), (1, 1, 1))
            elif bname == "Bip01_Pelvis":
                # Female upright Bip01_Pelvis q=(-0.5,-0.5,+0.5,+0.5) / UE5 (0.5,-0.5,0.5,0.5)
                t, q, s = ue_to_bl_trs(cfg["pelvis_pos_ue"], cfg["pelvis_q_ue"], (1, 1, 1))
            elif f["mat"]:
                p_dx, q_dx, s_dx = _mat4_to_trs_dx(f["mat"])
                t, q, s = dx_to_bl_trs(p_dx, q_dx, s_dx)
            else:
                t = mathutils.Vector((0, 0, 0))
                q = mathutils.Quaternion((1, 0, 0, 0))
                s = mathutils.Vector((1, 1, 1))

            loc_mat = (
                mathutils.Matrix.Translation(t)
                @ q.to_matrix().to_4x4()
                @ mathutils.Matrix.Diagonal((s.x, s.y, s.z, 1.0))
            )
            pidx = f["parent_index"]
            w_mat = loc_mat if pidx < 0 else worlds[pidx] @ loc_mat
            rest_locals.append(loc_mat)
            worlds.append(w_mat)

        arm_data = bpy.data.armatures.new(f"Arm_{gender}")
        arm_obj = bpy.data.objects.new(f"Arm_{gender}_Obj", arm_data)
        scene.collection.objects.link(arm_obj)
        bpy.context.view_layer.objects.active = arm_obj
        bpy.ops.object.mode_set(mode="EDIT")

        ebs = {}
        for idx, f in enumerate(frames):
            eb = arm_data.edit_bones.new(f["name"])
            head = worlds[idx].to_translation()
            eb.head = head
            # Orient +Y bone axis along worlds[idx] +Y so eb.bone.matrix_local == worlds[idx]
            rot3 = worlds[idx].to_3x3().normalized()
            y_axis = rot3 @ mathutils.Vector((0, 1, 0))
            z_axis = rot3 @ mathutils.Vector((0, 0, 1))
            eb.tail = head + y_axis * 5.0
            eb.align_roll(z_axis)
            ebs[idx] = eb

        for idx, f in enumerate(frames):
            pidx = f["parent_index"]
            if pidx >= 0 and pidx in ebs:
                ebs[idx].parent = ebs[pidx]
            ebs[idx].use_connect = False

        bpy.ops.object.mode_set(mode="OBJECT")
        return arm_obj, frames, rest_locals

    clips_by_gender = {"M": [], "W": []}
    for spec in job["clip_specs"]:
        clips_by_gender[spec["gender"]].append(spec)

    for gender in ("M", "W"):
        if not clips_by_gender[gender]:
            continue
        arm_obj, frames, rest_locals = build_armature(gender)
        cfg = GENDER_CFG[gender]
        name_to_idx = {f["name"]: idx for idx, f in enumerate(frames)}
        scene = bpy.context.scene

        for spec in clips_by_gender[gender]:
            tracks = spec["tracks"]
            if not tracks:
                continue
            bpy.ops.object.mode_set(mode="POSE")
            action = bpy.data.actions.new(spec["asset_name"])
            if not arm_obj.animation_data:
                arm_obj.animation_data_create()
            arm_obj.animation_data.action = action

            max_tick = max((k[0] for kl in tracks.values() for k in kl), default=0)
            num_frames = max(1, int(round(max_tick / 160.0)) + 1)
            scene.frame_start = 1
            scene.frame_end = num_frames

            # Ensure Scene_Root and Bip01_Pelvis remain strictly upright & calibrated
            sc = cfg["scene_scale_ue"]
            for bname, pb in arm_obj.pose.bones.items():
                pb.rotation_mode = "QUATERNION"
                pb.location = (0.0, 0.0, 0.0)
                pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
                pb.scale = (sc, sc, sc) if bname == "Scene_Root" else (1.0, 1.0, 1.0)
                if bname == "Scene_Root":
                    for fr in (1, num_frames):
                        pb.keyframe_insert(data_path="location", frame=fr)
                        pb.keyframe_insert(data_path="rotation_quaternion", frame=fr)
                        pb.keyframe_insert(data_path="scale", frame=fr)

            for bname, klist in tracks.items():
                if bname not in arm_obj.pose.bones or bname in ("Scene_Root", "Bip01_Pelvis", "Bip01_Footsteps"):
                    continue
                pb = arm_obj.pose.bones[bname]
                bidx = name_to_idx[bname]
                rest_inv = rest_locals[bidx].inverted()

                for tm, pos_dx, q_dx, scl_dx in klist:
                    fr = max(1, int(round(tm / 160.0)) + 1)
                    if bname == "Bip01":
                        # Drive yaw/orientation + vertical offset relative to rest_bip01_y_ran
                        dy = (pos_dx[1] - cfg["rest_bip01_y_ran"]) * 100.0
                        bp = cfg["bip01_pos_ue"]
                        t_bl, q_bl, s_bl = ue_to_bl_trs((bp[0], bp[1], bp[2] + dy), (q_dx[0], -q_dx[2], q_dx[1], q_dx[3]), (1, 1, 1))
                    else:
                        t_bl, q_bl, s_bl = dx_to_bl_trs(pos_dx, q_dx, scl_dx)

                    target_local = (
                        mathutils.Matrix.Translation(t_bl)
                        @ q_bl.to_matrix().to_4x4()
                        @ mathutils.Matrix.Diagonal((s_bl.x, s_bl.y, s_bl.z, 1.0))
                    )
                    delta = rest_inv @ target_local
                    dt, dq, ds = delta.decompose()
                    pb.location = dt
                    pb.rotation_quaternion = dq
                    pb.scale = (1.0, 1.0, 1.0)
                    pb.keyframe_insert(data_path="location", frame=fr)
                    pb.keyframe_insert(data_path="rotation_quaternion", frame=fr)
                    pb.keyframe_insert(data_path="scale", frame=fr)

            bpy.ops.object.mode_set(mode="OBJECT")
            bpy.ops.object.select_all(action="DESELECT")
            arm_obj.select_set(True)
            bpy.context.view_layer.objects.active = arm_obj

            bpy.ops.export_scene.fbx(
                filepath=spec["fbx_path"],
                use_selection=True,
                object_types={"ARMATURE"},
                global_scale=1.0,
                apply_unit_scale=True,
                apply_scale_options="FBX_SCALE_NONE",
                axis_forward="-Y",
                axis_up="Z",
                add_leaf_bones=False,
                bake_anim=True,
                bake_anim_use_all_actions=False,
                bake_anim_use_nla_strips=False,
                bake_anim_force_startend_keying=True,
                bake_anim_step=1.0,
                bake_anim_simplify_factor=0.0,
            )
            bpy.data.actions.remove(action)


# ---------------------------------------------------------------------------
# UE5 Python Import Phase (runs inside UnrealEditor-Cmd.exe)
# ---------------------------------------------------------------------------

def ue_import_all() -> None:
    import unreal

    root = project_root()
    stage_dir = root / "Saved" / "BlenderExports" / "PhaseC" / "Bake"
    manifest_path = stage_dir / "ue_import_manifest.json"
    if not manifest_path.exists():
        raise FileNotFoundError(f"Missing stage manifest: {manifest_path}")
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    eal = unreal.EditorAssetLibrary

    def import_texture(png_path: str, dest_dir: str, asset_name: str, lod_group) -> int:
        task = unreal.AssetImportTask()
        task.filename = png_path
        task.destination_path = dest_dir
        task.destination_name = asset_name
        task.replace_existing = True
        task.automated = True
        task.save = True
        asset_tools.import_asset_tasks([task])
        obj_path = f"{dest_dir}/{asset_name}.{asset_name}"
        tex = unreal.load_asset(obj_path)
        if tex:
            tex.set_editor_property("srgb", True)
            tex.set_editor_property("lod_group", lod_group)
            eal.save_asset(obj_path, only_if_is_dirty=False)
            return 1
        return 0

    # 1. LevelEdit textures
    eff_ok = 0
    for item in manifest["eff_textures"]:
        eff_ok += import_texture(item["png"], "/Game/RanEffects/LevelEditTex", item["asset_name"], unreal.TextureGroup.TEXTUREGROUP_EFFECTS)

    # 2. LevelEdit Master Materials (duplicate /Game/RanEffects/M_RanNiagara_Sprite — NEVER MaterialFactoryNew!)
    src_mat = "/Game/RanEffects/M_RanNiagara_Sprite.M_RanNiagara_Sprite"
    mat_specs = [
        ("/Game/RanEffects/M_RanLevelEff_Additive", unreal.BlendMode.BLEND_ADDITIVE),
        ("/Game/RanEffects/M_RanLevelEff_Alpha", unreal.BlendMode.BLEND_TRANSLUCENT),
    ]
    mat_ok = 0
    for dst_pkg, blend in mat_specs:
        dst_obj = f"{dst_pkg}.{dst_pkg.split('/')[-1]}"
        if eal.does_asset_exist(dst_obj):
            eal.delete_asset(dst_obj)
        dup = eal.duplicate_asset(src_mat, dst_obj)
        if dup:
            dup.set_editor_property("blend_mode", blend)
            dup.set_editor_property("two_sided", True)
            unreal.MaterialEditingLibrary.recompile_material(dup)
            eal.save_asset(dst_obj, only_if_is_dirty=False)
            mat_ok += 1

    # 3. Rank & MMR UI textures
    rank_ok = 0
    for item in manifest["rank_textures"]:
        rank_ok += import_texture(item["png"], item["dest"], item["asset_name"], unreal.TextureGroup.TEXTUREGROUP_UI)

    # 4. Curated SFX WAVs + AudioRegistry.tsv update
    sfx_ok = 0
    audio_tsv = root / "Content" / "RanData" / "AudioRegistry.tsv"
    existing_rows = []
    existing_keys = set()
    if audio_tsv.exists():
        with open(audio_tsv, "r", encoding="utf-8") as f:
            for r in csv.DictReader(f, delimiter="\t"):
                existing_rows.append(r)
                existing_keys.add(r["LogicalKey"].lower())

    for item in manifest["sfx"]:
        task = unreal.AssetImportTask()
        task.filename = item["StagedWav"]
        task.destination_path = "/Game/Audio/SFX"
        task.destination_name = item["LogicalKey"]
        task.replace_existing = True
        task.automated = True
        task.save = True
        asset_tools.import_asset_tasks([task])
        obj_path = item["AssetPath"]
        if eal.does_asset_exist(obj_path):
            eal.save_asset(obj_path, only_if_is_dirty=False)
            sfx_ok += 1
            if item["LogicalKey"].lower() not in existing_keys:
                existing_rows.append({
                    "LogicalKey": item["LogicalKey"],
                    "Category": "SFX",
                    "AssetPath": item["AssetPath"],
                    "SourceFile": item["SourceFile"],
                })
                existing_keys.add(item["LogicalKey"].lower())

    # Atomic write AudioRegistry.tsv
    tmp_tsv = audio_tsv.with_suffix(".tsv.tmp")
    with open(tmp_tsv, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(["LogicalKey", "Category", "AssetPath", "SourceFile"])
        for r in existing_rows:
            w.writerow([r["LogicalKey"], r["Category"], r["AssetPath"], r["SourceFile"]])
    os.replace(tmp_tsv, audio_tsv)

    # 5. Expanded PlayerV2 animation clips (import_mesh = False onto existing skeletons)
    skel_map = {
        "M": unreal.load_asset("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_Master_Skeleton.SKM_RanPlayer_Master_Skeleton"),
        "W": unreal.load_asset("/Game/RanChars/PlayerV2/SKM_RanPlayer_Female/SKM_RanPlayer_Female/SkeletalMeshes/SKM_RanPlayer_Female_Skeleton.SKM_RanPlayer_Female_Skeleton"),
    }
    dest_map = {
        "M": "/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes",
        "W": "/Game/RanChars/PlayerV2/SKM_RanPlayer_Female/SKM_RanPlayer_Female/SkeletalMeshes",
    }
    anim_ok = 0
    for item in manifest["player_anims"]:
        skel = skel_map[item["gender"]]
        dest_dir = dest_map[item["gender"]]
        ui = unreal.FbxImportUI()
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
        ui.import_mesh = False
        ui.import_animations = True
        ui.import_materials = False
        ui.import_textures = False
        ui.skeleton = skel
        if ui.anim_sequence_import_data:
            if hasattr(ui.anim_sequence_import_data, "use_default_sample_rate"):
                ui.anim_sequence_import_data.use_default_sample_rate = False
            if hasattr(ui.anim_sequence_import_data, "custom_sample_rate"):
                ui.anim_sequence_import_data.custom_sample_rate = 30

        task = unreal.AssetImportTask()
        task.filename = item["fbx_path"]
        task.destination_path = dest_dir
        task.destination_name = item["asset_name"]
        task.replace_existing = True
        task.automated = True
        task.save = True
        task.options = ui
        asset_tools.import_asset_tasks([task])

        obj_path = f"{dest_dir}/{item['asset_name']}.{item['asset_name']}"
        seq = unreal.load_asset(obj_path)
        if seq:
            eal.save_asset(obj_path, only_if_is_dirty=False)
            anim_ok += 1

    print(f"[BakeUEImport OK] EffTex={eff_ok}/{len(manifest['eff_textures'])} Masters={mat_ok}/2 RankTex={rank_ok}/{len(manifest['rank_textures'])} SFX={sfx_ok}/{len(manifest['sfx'])} PlayerAnims={anim_ok}/{len(manifest['player_anims'])} AudioRows={len(existing_rows)}")


def main() -> int:
    # Handle Blender worker dispatch (--blender-worker <job.json>)
    if "--blender-worker" in sys.argv:
        idx = sys.argv.index("--blender-worker")
        run_blender_worker(sys.argv[idx + 1])
        return 0

    # Handle direct invocation inside UnrealEditor-Cmd Python
    if "unreal" in sys.modules or "--ue-import" in sys.argv:
        ue_import_all()
        return 0

    parser = argparse.ArgumentParser(description="UEZEST Phase C Asset Bake Pipeline")
    parser.add_argument("--client-dir", default=DEFAULT_CLIENT_DIR)
    parser.add_argument("--key-dir", default=DEFAULT_KEY_DIR)
    parser.add_argument("--blender", default=DEFAULT_BLENDER)
    parser.add_argument("--ue-editor", default=DEFAULT_UE_CMD)
    parser.add_argument("--stage-only", action="store_true")
    parser.add_argument("--keep-staging", action="store_true")
    args = parser.parse_args()

    stage_all(args)
    if args.stage_only:
        return 0

    root = project_root()
    uproj = root / "UEZEST.uproject"
    # Stop lingering UE processes before launching UnrealEditor-Cmd.exe
    subprocess.run(["powershell", "-NoProfile", "-Command", "Stop-Process -Name 'UEZEST*','UnrealEditor*' -Force -ErrorAction SilentlyContinue"], check=False)
    ue_cmd = [
        args.ue_editor,
        str(uproj),
        "-nullrhi", "-nosplash", "-unattended", "-nop4",
        f"-ExecutePythonScript={Path(__file__).resolve().as_posix()}",
    ]
    print("[BakeUEImport] Launching UnrealEditor-Cmd.exe...")
    res = subprocess.run(ue_cmd, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"UnrealEditor-Cmd.exe failed with exit code {res.returncode}")

    if not args.keep_staging:
        shutil.rmtree(root / "Saved" / "BlenderExports" / "PhaseC" / "Bake", ignore_errors=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
