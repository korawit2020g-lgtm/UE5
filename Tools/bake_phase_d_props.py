#!/usr/bin/env python3
"""
Bake Phase D Missing Map Props (.pie / .pie15 / .pis) & Emit MapPropsRegistry.tsv
for UEZEST v4.6.0.

Pipeline:
  1. --stage-only : Parses ALL 76 .wld files (both DxReplaceContainer .pis and
                    DxPieceManager LoadWLD_OLD + LoadWLD_STABLE .pie/.pie15,
                    skipping .chf DXLANDSKINOBJ). Filters to pieces whose
                    textures are genuinely missing from UEZEST's SharedTextures /
                    map Textures, extracts top ~80-160 missing piece meshes and
                    textures, and exports StaticMesh FBXs + PNGs via Blender 5.2.2 LTS.
  2. --ue-import  : Runs inside UnrealEditor-Cmd.exe (-ExecutePythonScript), imports
                    /Game/RanMaps/Props/SM_Piece_<stem>, /Textures/T_Prop_<tex>,
                    and MaterialInstanceConstants from M_RAN_Opaque / M_RAN_Masked
                    (BaseColorTex), decomposes D3DXMATRIX via unreal.Matrix.rotator(),
                    and writes Content/RanData/MapPropsRegistry.tsv.
  3. --cleanup    : Removes Saved/BlenderExports/PhaseD/Props staging files.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

DEFAULT_CLIENT_ROOT = Path(r"D:\Juver2010\Client_Slim_20261205")
DEFAULT_BLENDER = Path(r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe")
DEFAULT_KEY_DIR = Path(r"D:\Juver2010\Source\_Private\KeyRotation20261101")

MAP_MAT_OPAQUE = "/Game/Maps/RanTest/Materials/M_RAN_Opaque.M_RAN_Opaque"
MAP_MAT_MASKED = "/Game/Maps/RanTest/Materials/M_RAN_Masked.M_RAN_Masked"
PROP_MAT_OPAQUE = "/Game/RanMaps/Props/M_RanProp_Opaque"
PROP_MAT_MASKED = "/Game/RanMaps/Props/M_RanProp_Masked"

# Matches URanNetBridgeSubsystem::RanPosToUnrealPos default MapScale=500.0 -> Factor=5.0 cm/RanUnit
MAP_PROP_SCALE_CM = 5.0


def project_root() -> Path:
    return Path(__file__).resolve().parent.parent


def sanitize_ue_name(name: str) -> str:
    s = re.sub(r"[^A-Za-z0-9_]", "_", name.strip())
    s = re.sub(r"_+", "_", s).strip("_")
    return s or "unnamed"


def decrypt_wld_bytes(raw: bytes, scd, keys, aes) -> tuple[int, bytes]:
    unw = scd.unwrap_envelope_loop(raw, keys, aes)
    wld_ver = struct.unpack_from("<I", unw, 128)[0]
    pay = unw[132:]
    if wld_ver >= 0x0206:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["2021_WLD1_V1"])
    elif wld_ver == 0x0205:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["WLD1_VER_4"])
    elif wld_ver == 0x0204:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["WLD1_VER_3"])
    elif wld_ver == 0x0203:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["WLD1_VER_2"])
    elif wld_ver >= 0x0200:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["WLD1_VER_1"])
    return wld_ver, pay


def decrypt_pie_bytes(raw: bytes, scd, keys, aes) -> tuple[int, bytes, int, bool]:
    unw = scd.unwrap_envelope_loop(raw, keys, aes)
    v128, v132 = struct.unpack_from("<II", unw, 128)
    if v128 == 0 and 0x0100 <= v132 <= 0x0300:
        ver = v132
        hdr_sz = struct.unpack_from("<I", unw, 136)[0]
        pay = unw[140:]
        if ver >= 0x0204:
            pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["2021_PIE_V1"])
        elif ver == 0x0203:
            pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["MAP_PIE_VER_3"])
        elif ver == 0x0202:
            pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["MAP_PIE_VER_2"])
        elif ver in (0x0200, 0x0201):
            pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["MAP_PIE_VER_1"])
        return ver, pay, hdr_sz, True
    return 0, unw[132:], 0, False


def r_cstr_z(buf: bytes, pos: int) -> tuple[str, int]:
    n = struct.unpack_from("<I", buf, pos)[0]
    pos += 4
    if n > 8192 or pos + n > len(buf):
        raise ValueError(f"bad str len {n} at {pos}")
    raw = buf[pos:pos + n]
    pos += n
    return raw.split(b"\x00", 1)[0].decode("ascii", errors="ignore"), pos


# ---------------------------------------------------------------------------
# WLD Placement Parsers (DxReplaceContainer + DxPieceManager OLD & STABLE)
# ---------------------------------------------------------------------------

def _parse_replace_container_at(pay: bytes, b_exist_pos: int) -> list[tuple[str, tuple[float, ...]]]:
    pos = b_exist_pos
    b_ex = struct.unpack_from("<I", pay, pos)[0]; pos += 4
    if b_ex != 1:
        raise ValueError("not 1")
    out = []
    while b_ex:
        _f_cur = struct.unpack_from("<f", pay, pos)[0]; pos += 4
        b_fn = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        fn = ""
        if b_fn:
            fn, pos = r_cstr_z(pay, pos)
        b_fr1 = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        if b_fr1:
            b_fr2 = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            if b_fr2:
                _fr_name, pos = r_cstr_z(pay, pos)
        mat = struct.unpack_from("<16f", pay, pos); pos += 64
        if fn and fn.lower().endswith((".pis", ".pie", ".pie15")):
            out.append((fn, mat))
        b_ex = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        if b_ex not in (0, 1):
            raise ValueError(f"bad loop b_ex {b_ex}")
    return out


def find_replace_container(pay: bytes) -> list[tuple[str, tuple[float, ...]]]:
    for m in re.finditer(rb"([A-Za-z0-9_\-\.\(\) ]+\.pis)\x00?", pay[:min(len(pay), 350000)], re.IGNORECASE):
        st = m.start()
        if st < 12:
            continue
        slen = struct.unpack_from("<I", pay, st - 4)[0]
        if slen not in (len(m.group(1)), len(m.group(1)) + 1):
            continue
        for back in (16, 12):
            off = st - back
            if off >= 0:
                try:
                    res = _parse_replace_container_at(pay, off)
                    if res:
                        return res
                except Exception:
                    pass
    return []


def _parse_piece_st_block(buf: bytes, pos: int) -> tuple[str, tuple[float, ...], int]:
    dw_ver, dw_size = struct.unpack_from("<II", buf, pos)
    pos += 8
    end = pos + dw_size
    if end > len(buf) or dw_size > 10000:
        raise ValueError("bad piece block")
    if dw_ver == 0x0200:
        pos += 24
        mat = struct.unpack_from("<16f", buf, pos); pos += 64
        p_name, pos = r_cstr_z(buf, pos)
        return p_name, mat, end
    if dw_ver in (0x0110, 0x0109, 0x0105, 0x0104, 0x0103, 0x0102, 0x0101, 0x0100):
        p_name, pos = r_cstr_z(buf, pos)
        pos += 24
        mat = struct.unpack_from("<16f", buf, pos)
        return p_name, mat, end
    raise ValueError(f"unknown piece ver {hex(dw_ver)}")


def _parse_piece_node_stable(buf: bytes, pos: int, out_mats: list[tuple[float, ...]]) -> int:
    dw_ver = struct.unpack_from("<I", buf, pos)[0]; pos += 4
    if dw_ver == 0x0100:
        _dw_sz = struct.unpack_from("<I", buf, pos)[0]; pos += 4
    pos += 24
    n_cnt = struct.unpack_from("<i", buf, pos)[0]; pos += 4
    if n_cnt < 0 or n_cnt > 50000:
        raise ValueError("bad cnt")
    for _ in range(n_cnt):
        _, mat, pos = _parse_piece_st_block(buf, pos)
        out_mats.append(mat)
    b_left = struct.unpack_from("<I", buf, pos)[0]; pos += 4
    if b_left:
        pos = _parse_piece_node_stable(buf, pos, out_mats)
    b_right = struct.unpack_from("<I", buf, pos)[0]; pos += 4
    if b_right:
        pos = _parse_piece_node_stable(buf, pos, out_mats)
    return pos


def _parse_piece_node_old(buf: bytes, pos: int, out_mats: list[tuple[float, ...]]) -> int:
    pos += 24
    n_cnt = struct.unpack_from("<i", buf, pos)[0]; pos += 4
    if n_cnt < 0 or n_cnt > 50000:
        raise ValueError("bad old cnt")
    for _ in range(n_cnt):
        pos += 24
        mat = struct.unpack_from("<16f", buf, pos); pos += 64
        out_mats.append(mat)
    b_left = struct.unpack_from("<I", buf, pos)[0]; pos += 4
    if b_left:
        pos = _parse_piece_node_old(buf, pos, out_mats)
    b_right = struct.unpack_from("<I", buf, pos)[0]; pos += 4
    if b_right:
        pos = _parse_piece_node_old(buf, pos, out_mats)
    return pos


def _try_parse_old_pm(pay: bytes, pos: int) -> list[tuple[str, tuple[float, ...]]]:
    dw_size = struct.unpack_from("<I", pay, pos)[0]; pos += 4
    if not (1 <= dw_size <= 2000):
        raise ValueError("bad old pm count")
    out = []
    for _ in range(dw_size):
        name, pos = r_cstr_z(pay, pos)
        if not name.lower().endswith((".pis", ".pie", ".pie15", ".chf")):
            raise ValueError("bad old name")
        _pnum = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        b_ex = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        if b_ex not in (0, 1):
            raise ValueError("bad b_ex")
        mats = []
        if b_ex:
            pos = _parse_piece_node_old(pay, pos, mats)
        if not name.lower().endswith(".chf"):
            for m in mats:
                out.append((name, m))
    return out


def _try_parse_stable_pm(pay: bytes, pm_start: int) -> list[tuple[str, tuple[float, ...]]]:
    pm_ver, pm_sz = struct.unpack_from("<II", pay, pm_start)
    if pm_ver not in (0x0100, 0x0101, 0x0102, 0x0103, 0x0104, 0x0200):
        raise ValueError("bad pm_ver")
    pos = pm_start + 8
    pm_end = pos + pm_sz
    if pm_end > len(pay) or pm_sz < 4:
        raise ValueError("bad pm_sz")
    out = []
    if pm_ver == 0x0200:
        pos += 8
        dw_num = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        for _ in range(dw_num):
            name, pos = r_cstr_z(pay, pos)
            _av, aabb_sz = struct.unpack_from("<II", pay, pos); pos += 8
            aabb_end = pos + aabb_sz
            _pnum = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            b_lm = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            if b_lm:
                lm_sz = struct.unpack_from("<I", pay, pos)[0]; pos += 4 + lm_sz
            b_tree = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            mats = []
            if b_tree:
                pos = _parse_piece_node_stable(pay, pos, mats)
            pos = aabb_end
            if not name.lower().endswith(".chf"):
                for m in mats:
                    out.append((name, m))
        if pos + 4 <= pm_end:
            b_multi = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            if b_multi:
                _mv, _msz = struct.unpack_from("<II", pay, pos); pos += 8
                m_num = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                for _ in range(m_num):
                    p_name, mat, pos = _parse_piece_st_block(pay, pos)
                    if p_name and not p_name.lower().endswith(".chf"):
                        out.append((p_name, mat))
    elif pm_ver in (0x0102, 0x0103, 0x0104):
        pos += 4
        b_multi = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        if b_multi:
            _mv, _msz = struct.unpack_from("<II", pay, pos); pos += 8
            m_num = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            for _ in range(m_num):
                p_name, mat, pos = _parse_piece_st_block(pay, pos)
                if p_name and not p_name.lower().endswith(".chf"):
                    out.append((p_name, mat))
    else:
        if pm_ver == 0x0101:
            pos += 4
        dw_num = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        for _ in range(dw_num):
            name, pos = r_cstr_z(pay, pos)
            _av, aabb_sz = struct.unpack_from("<II", pay, pos); pos += 8
            aabb_end = pos + aabb_sz
            _pnum = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            b_lm = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            if b_lm:
                lm_sz = struct.unpack_from("<I", pay, pos)[0]; pos += 4 + lm_sz
            b_tree = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            mats = []
            if b_tree:
                pos = _parse_piece_node_stable(pay, pos, mats)
            pos = aabb_end
            if not name.lower().endswith(".chf"):
                for m in mats:
                    out.append((name, m))
    return out


def find_and_parse_piece_manager(wld_ver: int, pay: bytes) -> list[tuple[str, tuple[float, ...]]]:
    if wld_ver < 0x0110:
        return []
    for m in re.finditer(rb"([A-Za-z0-9_\-\.\(\) ]+\.(?:pis|pie15|pie))\x00?", pay, re.IGNORECASE):
        st = m.start()
        if st < 20:
            continue
        slen = struct.unpack_from("<I", pay, st - 4)[0]
        if slen not in (len(m.group(1)), len(m.group(1)) + 1):
            continue
        if wld_ver <= 0x0116:
            try:
                return _try_parse_old_pm(pay, st - 8)
            except Exception:
                continue
        else:
            for back in (20, 16, 12):
                try:
                    return _try_parse_stable_pm(pay, st - back)
                except Exception:
                    pass
            for off in range(max(0, st - 160), st - 8):
                v = struct.unpack_from("<I", pay, off)[0]
                if v in (0x0200, 0x0104, 0x0103, 0x0102):
                    try:
                        res = _try_parse_stable_pm(pay, off)
                        if res:
                            return res
                    except Exception:
                        pass
    return []


# ---------------------------------------------------------------------------
# Piece Mesh Extractors (.pis DXREPLACEPIECE + .pie/.pie15 DxPieceEdit)
# ---------------------------------------------------------------------------

def _fvf_vertex_size_and_offsets(fvf: int) -> tuple[int, int, int]:
    off = 0
    if (fvf & 0x00E) == 0x002:
        off += 12
    elif (fvf & 0x00E) == 0x004:
        off += 16
    elif (fvf & 0x00E) in (0x006, 0x008, 0x00A, 0x00C):
        off += 12 + 4 * (((fvf & 0x00E) - 0x004) // 2)
    else:
        off += 12
    if fvf & 0x010:
        off += 12
    if fvf & 0x020:
        off += 4
    if fvf & 0x040:
        off += 4
    if fvf & 0x080:
        off += 4
    uv0_off = off
    tex_cnt = (fvf & 0xF00) >> 8
    for t in range(tex_cnt):
        sz_bits = (fvf >> (16 + t * 2)) & 0x3
        nf = 2 if sz_bits == 0 else (3 if sz_bits == 1 else (4 if sz_bits == 2 else 1))
        off += 4 * nf
    return off, 0, uv0_off


def _xf(v, m):
    return (
        v[0] * m[0] + v[1] * m[4] + v[2] * m[8] + m[12],
        v[0] * m[1] + v[1] * m[5] + v[2] * m[9] + m[13],
        v[0] * m[2] + v[1] * m[6] + v[2] * m[10] + m[14],
    )


def parse_pis_meshes(buf: bytes) -> list[dict]:
    pos = 24
    b_ex = struct.unpack_from("<I", buf, pos)[0]; pos += 4
    if not b_ex:
        return []
    out_meshes: list[dict] = []

    def skip_aabb_node(p: int) -> int:
        p += 28
        bl = struct.unpack_from("<I", buf, p)[0]; p += 4
        if bl:
            p = skip_aabb_node(p)
        br = struct.unpack_from("<I", buf, p)[0]; p += 4
        if br:
            p = skip_aabb_node(p)
        return p

    def read_dx_meshes(p: int, xf_mat) -> int:
        c_mat = struct.unpack_from("<I", buf, p)[0]; p += 4
        mat_names = [""] * max(1, c_mat)
        mat_flags = [False] * max(1, c_mat)
        if c_mat > 0:
            p += 68 * c_mat
            for i in range(c_mat):
                mtrl_type, _sub = struct.unpack_from("<II", buf, p); p += 8
                mat_flags[i] = (mtrl_type != 0)
            b_tex = struct.unpack_from("<I", buf, p)[0]; p += 4
            if b_tex:
                for i in range(c_mat):
                    s, p = r_cstr_z(buf, p)
                    mat_names[i] = s
        b_nm = struct.unpack_from("<I", buf, p)[0]; p += 4
        if b_nm:
            _, p = r_cstr_z(buf, p)
        fvf, n_v = struct.unpack_from("<II", buf, p); p += 8
        stride, pos_off, uv0_off = _fvf_vertex_size_and_offsets(fvf)
        vb = buf[p:p + n_v * stride]; p += n_v * stride
        n_f = struct.unpack_from("<I", buf, p)[0]; p += 4
        ib = buf[p:p + n_f * 6]; p += n_f * 6
        n_att = struct.unpack_from("<I", buf, p)[0]; p += 4
        attribs = []
        for _ in range(n_att):
            attribs.append(struct.unpack_from("<5I", buf, p)); p += 20
        b_aabb = struct.unpack_from("<I", buf, p)[0]; p += 4
        if b_aabb:
            p = skip_aabb_node(p)
        verts = [_xf(struct.unpack_from("<3f", vb, i * stride + pos_off), xf_mat) for i in range(n_v)]
        uvs = [struct.unpack_from("<2f", vb, i * stride + uv0_off) if uv0_off + 8 <= stride else (0.0, 0.0) for i in range(n_v)]
        f_attr = [0] * n_f
        for aid, fs, fc, _vs, _vc in attribs:
            for fi in range(fs, min(n_f, fs + fc)):
                f_attr[fi] = aid
        faces = [struct.unpack_from("<3H", ib, fi * 6) for fi in range(n_f)]
        face_mats = [f_attr[fi] for fi in range(n_f)]
        if verts and faces:
            out_meshes.append({
                "verts": verts,
                "uvs": uvs,
                "faces": faces,
                "face_mats": face_mats,
                "mat_texs": mat_names,
                "mat_masked": mat_flags,
            })
        b_next = struct.unpack_from("<I", buf, p)[0]; p += 4
        if b_next:
            p = read_dx_meshes(p, xf_mat)
        return p

    def walk_frame(p: int) -> int:
        p += 24 + 64 + 64
        mat_comb = struct.unpack_from("<16f", buf, p); p += 64
        b_name = struct.unpack_from("<I", buf, p)[0]; p += 4
        if b_name:
            _, p = r_cstr_z(buf, p)
        b_mesh = struct.unpack_from("<I", buf, p)[0]; p += 4
        if b_mesh:
            p = read_dx_meshes(p, mat_comb)
        # Effects counts; if 0 we can continue cleanly to sibling/child
        cnt1 = struct.unpack_from("<I", buf, p)[0]; p += 4
        if cnt1:
            return p
        cnt2 = struct.unpack_from("<I", buf, p)[0]; p += 4
        if cnt2:
            return p
        b_sib = struct.unpack_from("<I", buf, p)[0]; p += 4
        if b_sib:
            p = walk_frame(p)
        b_ch = struct.unpack_from("<I", buf, p)[0]; p += 4
        if b_ch:
            p = walk_frame(p)
        return p

    try:
        walk_frame(pos)
    except Exception:
        pass
    return out_meshes


def parse_pie_meshes(pay: bytes, hdr_sz: int) -> list[dict]:
    def _parse_obj_orig(pos: int, out_geom: list) -> int:
        dw_ver, dw_sz = struct.unpack_from("<II", pay, pos); pos += 8
        end = pos + dw_sz
        if dw_ver in (0x0200, 0x0102, 0x0101, 0x0100):
            pos += 24
            _dyn = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            b_ex = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            if b_ex:
                sub_ver = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                if sub_ver < 0x10000:
                    fvf = sub_ver
                    n_v, n_f = struct.unpack_from("<II", pay, pos); pos += 8
                else:
                    fvf, n_v, n_f, _lt = struct.unpack_from("<IIII", pay, pos); pos += 16
                stride, pos_off, uv0_off = _fvf_vertex_size_and_offsets(fvf)
                vb = pay[pos:pos + n_v * stride]; pos += n_v * stride
                ib = pay[pos:pos + n_f * 6]; pos += n_f * 6
                verts = [struct.unpack_from("<3f", vb, i * stride + pos_off) for i in range(n_v)]
                uvs = [struct.unpack_from("<2f", vb, i * stride + uv0_off) if uv0_off + 8 <= stride else (0.0, 0.0) for i in range(n_v)]
                faces = [struct.unpack_from("<3H", ib, fi * 6) for fi in range(n_f)]
                out_geom.append((verts, uvs, faces))
        return end

    def _parse_obj_lm(pos: int, out_geom: list) -> int:
        dw_ver, dw_sz = struct.unpack_from("<II", pay, pos); pos += 8
        end = pos + dw_sz
        if dw_ver in (0x0200, 0x0101):
            pos += 24
            b_ex = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            if b_ex:
                fvf, n_v, n_f = struct.unpack_from("<III", pay, pos); pos += 12
                stride, pos_off, uv0_off = _fvf_vertex_size_and_offsets(fvf)
                vb = pay[pos:pos + n_v * stride]; pos += n_v * stride
                ib = pay[pos:pos + n_f * 6]; pos += n_f * 6
                verts = [struct.unpack_from("<3f", vb, i * stride + pos_off) for i in range(n_v)]
                uvs = [struct.unpack_from("<2f", vb, i * stride + uv0_off) if uv0_off + 8 <= stride else (0.0, 0.0) for i in range(n_v)]
                faces = [struct.unpack_from("<3H", ib, fi * 6) for fi in range(n_f)]
                out_geom.append((verts, uvs, faces))
        return end

    def _walk_oct(pos: int, tree_type: int, out_geom: list, is_old_orig: bool = False) -> int:
        b_use = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        if not b_use:
            return pos
        if tree_type == 0:
            if is_old_orig:
                pos += 24
                dyn_sz = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                m_cur = pos
                b_ex = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                if b_ex:
                    sub_ver = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                    if sub_ver < 0x10000:
                        fvf = sub_ver
                        n_v, n_f = struct.unpack_from("<II", pay, pos); pos += 8
                    else:
                        fvf, n_v, n_f, _lt = struct.unpack_from("<IIII", pay, pos); pos += 16
                    stride, pos_off, uv0_off = _fvf_vertex_size_and_offsets(fvf)
                    vb = pay[pos:pos + n_v * stride]; pos += n_v * stride
                    ib = pay[pos:pos + n_f * 6]; pos += n_f * 6
                    verts = [struct.unpack_from("<3f", vb, i * stride + pos_off) for i in range(n_v)]
                    uvs = [struct.unpack_from("<2f", vb, i * stride + uv0_off) if uv0_off + 8 <= stride else (0.0, 0.0) for i in range(n_v)]
                    faces = [struct.unpack_from("<3H", ib, fi * 6) for fi in range(n_f)]
                    out_geom.append((verts, uvs, faces))
                pos = m_cur + dyn_sz
            else:
                pos = _parse_obj_orig(pos, out_geom)
        else:
            pos = _parse_obj_lm(pos, out_geom)
        pos = _walk_oct(pos, tree_type, out_geom, is_old_orig)
        pos = _walk_oct(pos, tree_type, out_geom, is_old_orig)
        return pos

    def _parse_aabb_oct(pos: int, is_lm: bool) -> tuple[list, int]:
        dw_ver, dw_sz = struct.unpack_from("<II", pay, pos); pos += 8
        end = pos + dw_sz
        out_geom = []
        if not is_lm:
            pos += 24
            b_ex = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            if b_ex:
                _walk_oct(pos, 0, out_geom, is_old_orig=(dw_ver == 0x0100))
        else:
            if dw_ver == 0x0200:
                pos += 28
                for _ in range(4):
                    _, pos = r_cstr_z(pay, pos)
                b1 = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                if b1:
                    pos = _walk_oct(pos, 1, out_geom)
                b2 = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                if b2:
                    pos = _walk_oct(pos, 2, out_geom)
            elif dw_ver in (0x0104, 0x0103, 0x0101):
                b_ex = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                if b_ex:
                    pos += 28
                    for _ in range(2 if dw_ver == 0x0104 else 4):
                        _, pos = r_cstr_z(pay, pos)
                    if dw_ver == 0x0101:
                        _walk_oct(pos, 1, out_geom)
                    else:
                        b1 = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                        if b1:
                            pos = _walk_oct(pos, 1, out_geom)
                        b2 = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                        if b2:
                            pos = _walk_oct(pos, 2, out_geom)
        return out_geom, end

    def _parse_stm(pos: int, default_masked: bool) -> tuple[str, bool, list, int]:
        dw_ver, dw_sz = struct.unpack_from("<II", pay, pos); pos += 8
        after_hdr = pos + dw_sz
        if dw_ver == 0x0101:
            tname, _ = r_cstr_z(pay, pos + 4)
        else:
            tname, _ = r_cstr_z(pay, pos)
        pos = after_hdr
        b_ex = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        geom = []
        if b_ex:
            if dw_ver <= 0x0103:
                geom, pos = _parse_aabb_oct(pos, is_lm=False)
            else:
                tt = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                geom, pos = _parse_aabb_oct(pos, is_lm=(tt != 0))
        return tname, default_masked, geom, pos

    def _parse_stmm(pos: int) -> tuple[str, bool, list, int]:
        _dw_ver, dw_sz = struct.unpack_from("<II", pay, pos); pos += 8
        hdr_end = pos + dw_sz
        _mn, p2 = r_cstr_z(pay, pos)
        tname, p2 = r_cstr_z(pay, p2)
        dw_flag = struct.unpack_from("<I", pay, p2)[0]
        pos = hdr_end
        b_in = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        geom = []
        if b_in:
            geom, pos = _parse_aabb_oct(pos, is_lm=True)
        return tname, bool(dw_flag & 0x1), geom, pos

    pos = hdr_sz
    b_sa = struct.unpack_from("<I", pay, pos)[0]; pos += 4
    if not b_sa:
        return []
    sa_ver, _sa_sz = struct.unpack_from("<II", pay, pos); pos += 8
    meshes: list[dict] = []
    if sa_ver in (0x0100, 0x0101):
        b_sm = struct.unpack_from("<I", pay, pos)[0]; pos += 4
    else:
        b_ani = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        if b_ani:
            b_ah = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            if b_ah:
                return []
            b_fa = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            if b_fa:
                _fv, fsz = struct.unpack_from("<II", pay, pos); pos += 8 + fsz
            _bd = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        b_sm = struct.unpack_from("<I", pay, pos)[0]; pos += 4

    if b_sm:
        sm_ver, sm_sz = struct.unpack_from("<II", pay, pos); pos += 8 + sm_sz
        for idx in range(5):
            cnt = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            for _ in range(cnt):
                _k, pos = r_cstr_z(pay, pos)
                if sm_ver in (0x0104, 0x0105):
                    _dwk = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                tname, masked, geom, pos = _parse_stm(pos, default_masked=(idx != 0))
                for vs, uvs, fs in geom:
                    if vs and fs:
                        meshes.append({"verts": vs, "uvs": uvs, "faces": fs, "face_mats": [0]*len(fs), "mat_texs": [tname], "mat_masked": [masked]})

    if sa_ver >= 0x0103 and pos + 4 <= len(pay):
        b_smm = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        if b_smm:
            _smmv, smm_sz = struct.unpack_from("<II", pay, pos); pos += 8 + smm_sz
            cnt = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            for _ in range(cnt):
                _k, pos = r_cstr_z(pay, pos)
                tname, masked, geom, pos = _parse_stmm(pos)
                for vs, uvs, fs in geom:
                    if vs and fs:
                        meshes.append({"verts": vs, "uvs": uvs, "faces": fs, "face_mats": [0]*len(fs), "mat_texs": [tname], "mat_masked": [masked]})

    if sa_ver >= 0x0104 and pos + 4 <= len(pay):
        b_mm = struct.unpack_from("<I", pay, pos)[0]; pos += 4
        if b_mm:
            _mmv, _mmsz = struct.unpack_from("<II", pay, pos); pos += 8
            mm_num = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            for _ in range(mm_num):
                _sv, _ssz = struct.unpack_from("<II", pay, pos); pos += 8
                _smmv, smm_sz = struct.unpack_from("<II", pay, pos); pos += 8 + smm_sz
                cnt = struct.unpack_from("<I", pay, pos)[0]; pos += 4
                for _ in range(cnt):
                    _k, pos = r_cstr_z(pay, pos)
                    tname, masked, geom, pos = _parse_stmm(pos)
                    for vs, uvs, fs in geom:
                        if vs and fs:
                            meshes.append({"verts": vs, "uvs": uvs, "faces": fs, "face_mats": [0]*len(fs), "mat_texs": [tname], "mat_masked": [masked]})
    return meshes


# ---------------------------------------------------------------------------
# Stage Pipeline
# ---------------------------------------------------------------------------

def _det3(m) -> float:
    return (
        m[0] * (m[5] * m[10] - m[6] * m[9])
        - m[1] * (m[4] * m[10] - m[6] * m[8])
        + m[2] * (m[4] * m[9] - m[5] * m[8])
    )


def _decompose_dx_matrix_to_ue_basis(mat: tuple[float, ...]) -> dict:
    ran_x, ran_y, ran_z = mat[12], mat[13], mat[14]
    def norm(v):
        l = math.sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2])
        if l < 1e-6:
            return (1.0, 0.0, 0.0), 1.0
        return (v[0]/l, v[1]/l, v[2]/l), l
    r0, sx = norm((mat[0], mat[1], mat[2]))
    r1, sy = norm((mat[4], mat[5], mat[6]))
    r2, sz = norm((mat[8], mat[9], mat[10]))
    if _det3(mat) < 0:
        r0 = (-r0[0], -r0[1], -r0[2])
    # Map DX basis (r0, r1, r2) -> UE right-handed rotation rows (ax, ay, az) matching (dx_x, -dx_z, dx_y)
    ax = [r0[0], -r0[2], r0[1]]
    ay = [-r2[0], r2[2], -r2[1]]
    az = [r1[0], -r1[2], r1[1]]
    return {
        "ran": [ran_x, ran_y, ran_z],
        "scale": [sx, sz, sy],
        "ue_axes": [ax, ay, az],
    }


def stage_props(args: argparse.Namespace) -> None:
    root = project_root()
    sys.path.insert(0, str(root / "Tools"))
    import sync_client_data as scd
    import bake_phase_c_assets as bpa
    import rig_remaining_crows_npcs as rrc

    client_root = Path(args.client_root)
    key_dir = str(args.key_dir)
    keys = scd.RuntimeKeyring(key_dir)
    aes = scd.AesEcbProvider()
    ktex203 = bpa.load_binary_texture_203_key(key_dir)
    kltex203 = rrc.load_legacy_texture_203_key(key_dir)

    stage_dir = root / "Saved" / "BlenderExports" / "PhaseD" / "Props"
    if stage_dir.exists() and args.clean_stage:
        shutil.rmtree(stage_dir, ignore_errors=True)
    fbx_dir = stage_dir / "fbx"
    tex_dir = stage_dir / "tex"
    fbx_dir.mkdir(parents=True, exist_ok=True)
    tex_dir.mkdir(parents=True, exist_ok=True)

    # Index existing UE5 map textures (SharedTextures + RanFieldSG + map Textures)
    known_ue_tex: set[str] = set()
    maps_root = root / "Content" / "Maps"
    if maps_root.exists():
        for p in maps_root.rglob("*.uasset"):
            if "SharedTextures" in p.parts or "Textures" in p.parts:
                nm = p.stem.lower()
                known_ue_tex.add(nm)
                if nm.startswith(("t_", "m_")):
                    known_ue_tex.add(nm[2:])

    # Index client Textures/**
    tex_files: dict[str, Path] = {}
    tex_stems: dict[str, Path] = {}
    for p in (client_root / "Textures").rglob("*"):
        if p.is_file():
            tex_files[p.name.lower()] = p
            tex_stems.setdefault(p.stem.lower(), p)

    # Index client data/piece
    piece_files: dict[str, Path] = {}
    for p in (client_root / "data" / "piece").rglob("*"):
        if p.is_file() and p.suffix.lower() in (".pie", ".pie15", ".pis"):
            piece_files[p.name.lower()] = p

    # Parse all 76 WLD files
    wld_files = sorted((client_root / "data" / "map").glob("*.wld"))
    wld_placements: dict[str, list[tuple[str, tuple[float, ...]]]] = {}
    piece_counts: dict[str, int] = {}
    for wp in wld_files:
        wver, pay = decrypt_wld_bytes(wp.read_bytes(), scd, keys, aes)
        rc = find_replace_container(pay)
        pm = find_and_parse_piece_manager(wver, pay)
        comb = rc + pm
        if not comb:
            continue
        stem_lo = wp.stem.lower()
        # Deduplicate placements
        seen_pl = set()
        dedup = []
        for fn, mat in comb:
            fn_lo = os.path.basename(fn.strip()).lower()
            if fn_lo not in piece_files:
                continue
            sig = (fn_lo, round(mat[12], 2), round(mat[13], 2), round(mat[14], 2), round(mat[0], 3), round(mat[5], 3))
            if sig in seen_pl:
                continue
            seen_pl.add(sig)
            dedup.append((fn_lo, mat))
            piece_counts[fn_lo] = piece_counts.get(fn_lo, 0) + 1
        if dedup:
            wld_placements[stem_lo] = dedup

    # Filter to genuinely missing-texture pieces & parse geometry
    tex_converts: dict[str, dict] = {}

    def resolve_tex(tref: str) -> tuple[str, str | None]:
        if not tref:
            return "prop_default", None
        bn = Path(tref).name.lower()
        st = Path(tref).stem.lower()
        src_p = tex_files.get(bn) or tex_stems.get(st)
        if not src_p:
            for ext in (".mtf", ".dds", ".tga", ".bmp", ".jpg", ".png"):
                src_p = tex_files.get(f"{st}{ext}")
                if src_p:
                    break
        if not src_p or not src_p.is_file():
            return sanitize_ue_name(st), None
        clean_st = sanitize_ue_name(st)
        png_p = tex_dir / f"{clean_st}.png"
        if clean_st not in tex_converts:
            src_img = src_p
            if src_p.suffix.lower() == ".mtf":
                try:
                    dds_bytes, real_ext = rrc.decrypt_mtf_bytes(src_p, ktex203, kltex203)
                    real_ext = real_ext if real_ext.startswith(".") else f".{real_ext}"
                    dds_p = tex_dir / f"{clean_st}{real_ext}"
                    dds_p.write_bytes(dds_bytes)
                    src_img = dds_p
                except Exception:
                    return clean_st, None
            tex_converts[clean_st] = {
                "tex_stem": clean_st,
                "src_path": str(src_img),
                "png_path": str(png_p),
            }
        return clean_st, str(png_p)

    prop_jobs: list[dict] = []
    selected_pieces: dict[str, dict] = {}
    lim = args.limit if args.limit > 0 else 140
    for pn_lo, cnt in sorted(piece_counts.items(), key=lambda x: (-x[1], x[0])):
        if len(prop_jobs) >= lim:
            break
        sp = piece_files[pn_lo]
        try:
            ver, pay, hdr_sz, is_pie = decrypt_pie_bytes(sp.read_bytes(), scd, keys, aes)
            meshes = parse_pie_meshes(pay, hdr_sz) if is_pie else parse_pis_meshes(pay)
        except Exception:
            continue
        if not meshes:
            continue
        # Missing filter: at least 1 texture is missing from UE5 map textures, and at least 1 texture resolves from Client
        raw_tex_stems = {Path(t).stem.lower() for m in meshes for t in m["mat_texs"] if t}
        if not raw_tex_stems or all(ts in known_ue_tex for ts in raw_tex_stems):
            continue
        # Resolve materials
        valid_tex = False
        for m in meshes:
            rmats = []
            for ti, tref in enumerate(m["mat_texs"]):
                ts, png_p = resolve_tex(tref)
                if png_p:
                    valid_tex = True
                rmats.append({
                    "tex_stem": ts,
                    "png_path": png_p,
                    "masked": bool(m["mat_masked"][ti]) if ti < len(m["mat_masked"]) else False,
                })
            m["resolved_mats"] = rmats
        if not valid_tex:
            continue
        stem_clean = sanitize_ue_name(Path(pn_lo).stem)
        ue_name = f"SM_Piece_{stem_clean}"
        if ue_name in {j["ue_name"] for j in prop_jobs}:
            continue
        fbx_p = str(fbx_dir / f"{ue_name}.fbx")
        any_masked = any(rm["masked"] for m in meshes for rm in m["resolved_mats"])
        prop_jobs.append({
            "piece_file": pn_lo,
            "ue_name": ue_name,
            "fbx_path": fbx_p,
            "is_masked": any_masked,
            "meshes": meshes,
        })
        selected_pieces[pn_lo] = {
            "ue_name": ue_name,
            "is_masked": any_masked,
        }

    # Build slim placement list for selected pieces
    manifest_placements: list[dict] = []
    for wld_stem, pls in sorted(wld_placements.items()):
        for pn_lo, mat in pls:
            if pn_lo not in selected_pieces:
                continue
            dec = _decompose_dx_matrix_to_ue_basis(mat)
            manifest_placements.append({
                "wld": wld_stem,
                "piece_file": pn_lo,
                "ue_name": selected_pieces[pn_lo]["ue_name"],
                "ran": dec["ran"],
                "scale": dec["scale"],
                "ue_axes": dec["ue_axes"],
            })

    bjob = {
        "tex_converts": list(tex_converts.values()),
        "prop_jobs": prop_jobs,
    }
    bjob_path = stage_dir / "blender_props_job.json"
    bjob_path.write_text(json.dumps(bjob), encoding="utf-8")

    print(
        f"[PropsStage] Maps={len(wld_placements)} SelectedProps={len(prop_jobs)} "
        f"Placements={len(manifest_placements)} Textures={len(tex_converts)}"
    )

    cmd = [
        str(args.blender), "--background",
        "--python", str(Path(__file__).resolve()),
        "--", "--blender-worker", str(bjob_path),
    ]
    res = subprocess.run(cmd, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"Blender Props worker failed with exit code {res.returncode}")

    alpha_meta_path = stage_dir / "tex_alpha_meta.json"
    alpha_meta = json.loads(alpha_meta_path.read_text(encoding="utf-8")) if alpha_meta_path.exists() else {}

    ue_props = []
    for pj in prop_jobs:
        slots = []
        seen = set()
        any_masked = pj["is_masked"]
        for m in pj["meshes"]:
            for rm in m["resolved_mats"]:
                ts = rm["tex_stem"]
                sn = f"M_{ts}"
                is_m = bool(rm["masked"] or alpha_meta.get(ts, False))
                if is_m:
                    any_masked = True
                if sn not in seen:
                    seen.add(sn)
                    png_p = rm["png_path"] if (rm["png_path"] and os.path.isfile(rm["png_path"])) else None
                    slots.append({
                        "slot_name": sn,
                        "tex_stem": ts,
                        "tex_name": f"T_Prop_{ts}",
                        "mi_name": f"MI_Prop_{ts}",
                        "png_path": png_p,
                        "masked": is_m,
                    })
        ue_props.append({
            "piece_file": pj["piece_file"],
            "ue_name": pj["ue_name"],
            "fbx_path": pj["fbx_path"],
            "is_masked": any_masked,
            "mat_slots": slots,
        })

    manifest = {
        "props": ue_props,
        "placements": manifest_placements,
    }
    (stage_dir / "ue_props_manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
    print(f"[PropsStage OK] Props={len(ue_props)} Placements={len(manifest_placements)}")


# ---------------------------------------------------------------------------
# Blender 5.2.2 LTS Worker
# ---------------------------------------------------------------------------

def run_blender_worker(job_path: str) -> None:
    import bpy

    job = json.loads(Path(job_path).read_text(encoding="utf-8"))
    stage_dir = Path(job_path).parent

    alpha_meta: dict[str, bool] = {}
    for tc in job["tex_converts"]:
        src = tc["src_path"]
        dst = tc["png_path"]
        ts = tc["tex_stem"]
        if os.path.isfile(dst):
            alpha_meta[ts] = False
            continue
        try:
            img = bpy.data.images.load(src, check_existing=False)
            has_cutout = False
            if img.channels >= 4 and len(img.pixels) >= 4:
                px = img.pixels
                step = max(1, len(px) // 4096) * 4
                for i in range(3, len(px), step):
                    if px[i] < 0.85:
                        has_cutout = True
                        break
            alpha_meta[ts] = has_cutout
            img.filepath_raw = dst
            img.file_format = "PNG"
            img.save()
            bpy.data.images.remove(img)
        except Exception as e:
            print(f"[PropsTexWarn] {src}: {e}")
            alpha_meta[ts] = False

    (stage_dir / "tex_alpha_meta.json").write_text(json.dumps(alpha_meta), encoding="utf-8")

    sc = MAP_PROP_SCALE_CM
    for pj in job["prop_jobs"]:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        scene = bpy.context.scene
        scene.unit_settings.system = "METRIC"
        scene.unit_settings.scale_length = 0.01

        all_verts: list[tuple[float, float, float]] = []
        all_faces: list[tuple[int, ...]] = []
        all_uvs: list[tuple[float, float]] = []
        all_face_mats: list[int] = []
        mat_slot_map: dict[str, int] = {}

        md = bpy.data.meshes.new(f"{pj['ue_name']}_Data")
        for m in pj["meshes"]:
            v_off = len(all_verts)
            for vx, vy, vz in m["verts"]:
                # Matches RanPosToUnrealPos (RanX, -RanZ, RanY) after FBX axis_forward='-Y'
                all_verts.append((sc * vx, sc * vz, sc * vy))
            all_uvs.extend(m["uvs"])
            local_to_global: dict[int, int] = {}
            for li, rm in enumerate(m["resolved_mats"]):
                sn = f"M_{rm['tex_stem']}"
                if sn not in mat_slot_map:
                    mat_slot_map[sn] = len(md.materials)
                    md.materials.append(bpy.data.materials.new(name=sn))
                local_to_global[li] = mat_slot_map[sn]
            for fi, fverts in enumerate(m["faces"]):
                if len(fverts) < 3:
                    continue
                lmat = m["face_mats"][fi] if fi < len(m["face_mats"]) else 0
                gmat = local_to_global.get(lmat, 0)
                v0, v1, v2 = fverts[0] + v_off, fverts[1] + v_off, fverts[2] + v_off
                if len({v0, v1, v2}) == 3:
                    all_faces.append((v0, v2, v1))
                    all_face_mats.append(gmat)

        md.from_pydata(all_verts, [], all_faces)
        if md.polygons:
            uv_layer = md.uv_layers.new(name="UVMap")
            for poly, gmat in zip(md.polygons, all_face_mats):
                poly.material_index = gmat
                poly.use_smooth = True
                for li in poly.loop_indices:
                    vi = md.loops[li].vertex_index
                    if vi < len(all_uvs):
                        u, v = all_uvs[vi]
                        uv_layer.data[li].uv = (u, 1.0 - v)
        md.validate(verbose=False)
        md.update()
        obj = bpy.data.objects.new(pj["ue_name"], md)
        scene.collection.objects.link(obj)
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.export_scene.fbx(
            filepath=pj["fbx_path"],
            use_selection=True,
            object_types={"MESH"},
            global_scale=1.0,
            apply_unit_scale=True,
            apply_scale_options="FBX_SCALE_NONE",
            axis_forward="-Y",
            axis_up="Z",
            mesh_smooth_type="FACE",
        )


# ---------------------------------------------------------------------------
# UE5 Python Import Phase
# ---------------------------------------------------------------------------

def ue_import_props() -> None:
    import unreal

    root = project_root()
    stage_dir = root / "Saved" / "BlenderExports" / "PhaseD" / "Props"
    manifest_path = stage_dir / "ue_props_manifest.json"

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    eal = unreal.EditorAssetLibrary
    mel = unreal.MaterialEditingLibrary

    def ensure_hism_prop_master(src_pkg: str, dst_pkg: str):
        if not eal.does_asset_exist(dst_pkg):
            eal.duplicate_asset(src_pkg, dst_pkg)
        mat = unreal.load_asset(dst_pkg)
        if not mat:
            raise RuntimeError(f"Missing prop master material: {dst_pkg}")
        if not mat.get_editor_property("used_with_instanced_static_meshes"):
            mat.set_editor_property("used_with_instanced_static_meshes", True)
            mel.recompile_material(mat)
            eal.save_asset(dst_pkg, only_if_is_dirty=False)
        elif not eal.does_asset_exist(dst_pkg):
            eal.save_asset(dst_pkg, only_if_is_dirty=False)
        return mat

    m_opaque_src = unreal.load_asset(MAP_MAT_OPAQUE)
    m_masked_src = unreal.load_asset(MAP_MAT_MASKED)
    if not m_opaque_src or not m_masked_src:
        raise RuntimeError("Missing M_RAN_Opaque or M_RAN_Masked master material!")
    m_opaque = ensure_hism_prop_master("/Game/Maps/RanTest/Materials/M_RAN_Opaque", PROP_MAT_OPAQUE)
    m_masked = ensure_hism_prop_master("/Game/Maps/RanTest/Materials/M_RAN_Masked", PROP_MAT_MASKED)
    mi_factory = unreal.MaterialInstanceConstantFactoryNew()

    ue_props_dir = "/Game/RanMaps/Props"
    ue_tex_dir = "/Game/RanMaps/Props/Textures"

    if not manifest_path.is_file():
        # Repair + audit existing MI_Prop_* and SM_Piece_* in /Game/RanMaps/Props
        all_assets = eal.list_assets(ue_props_dir, recursive=False)
        mi_updated = 0
        sm_updated = 0
        bad_slots = 0
        null_tex = 0
        for ap in all_assets:
            obj = eal.load_asset(ap)
            if isinstance(obj, unreal.MaterialInstanceConstant):
                par = obj.get_editor_property("parent")
                par_name = par.get_name() if par else ""
                target_par = m_masked if "masked" in par_name.lower() else m_opaque
                if par != target_par:
                    mel.set_material_instance_parent(obj, target_par)
                    eal.save_asset(ap, only_if_is_dirty=False)
                    mi_updated += 1
        for ap in all_assets:
            obj = eal.load_asset(ap)
            if isinstance(obj, unreal.StaticMesh):
                mats = list(obj.static_materials)
                changed = False
                for idx, slot in enumerate(mats):
                    mi = slot.material_interface
                    sname = str(slot.material_slot_name)
                    if not isinstance(mi, unreal.MaterialInstanceConstant):
                        # Resolve MI_Prop_<tex> from slot_name M_<tex>
                        tex_stem = sname[2:] if sname.startswith("M_") else sname
                        cand = f"{ue_props_dir}/MI_Prop_{tex_stem}.MI_Prop_{tex_stem}"
                        mi = unreal.load_asset(cand) if eal.does_asset_exist(cand) else None
                    if isinstance(mi, unreal.MaterialInstanceConstant):
                        obj.set_material(idx, mi)
                        changed = True
                        tv = mel.get_material_instance_texture_parameter_value(mi, unreal.Name("BaseColorTex"))
                        if tv is None:
                            null_tex += 1
                            unreal.log_warning(f"[PropsRepair] Null BaseColorTex on {obj.get_name()} slot[{idx}] {sname}")
                    else:
                        bad_slots += 1
                        unreal.log_error(f"[PropsRepair] Missing MIC on {obj.get_name()} slot[{idx}] {sname}")
                if changed:
                    eal.save_asset(ap, only_if_is_dirty=False)
                    sm_updated += 1
        unreal.log(
            f"[PropsRepair OK] MasterISM=({m_opaque.get_editor_property('used_with_instanced_static_meshes')},"
            f"{m_masked.get_editor_property('used_with_instanced_static_meshes')}) "
            f"MIUpdated={mi_updated} SMUpdated={sm_updated} BadSlots={bad_slots} NullTex={null_tex}"
        )
        return

    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))

    tex_cache: dict[str, object] = {}
    mi_cache: dict[str, object] = {}
    imported_props: dict[str, bool] = {}  # ue_name -> is_masked

    ok_cnt = 0
    fail_cnt = 0
    for pj in manifest["props"]:
        fbx = pj["fbx_path"]
        if not os.path.isfile(fbx):
            fail_cnt += 1
            continue
        ui = unreal.FbxImportUI()
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        ui.import_mesh = True
        ui.import_as_skeletal = False
        ui.import_materials = False
        ui.import_textures = False
        if ui.static_mesh_import_data:
            ui.static_mesh_import_data.combine_meshes = True

        task = unreal.AssetImportTask()
        task.filename = fbx
        task.destination_path = ue_props_dir
        task.destination_name = pj["ue_name"]
        task.replace_existing = True
        task.automated = True
        task.save = True
        task.options = ui
        asset_tools.import_asset_tasks([task])

        sm_obj = f"{ue_props_dir}/{pj['ue_name']}.{pj['ue_name']}"
        sm = unreal.load_asset(sm_obj)
        if not sm:
            fail_cnt += 1
            continue

        slot_mis: dict[str, object] = {}
        for ms in pj["mat_slots"]:
            t_obj = f"{ue_tex_dir}/{ms['tex_name']}.{ms['tex_name']}"
            tex = tex_cache.get(t_obj)
            if tex is None:
                if not eal.does_asset_exist(t_obj) and ms["png_path"] and os.path.isfile(ms["png_path"]):
                    tt = unreal.AssetImportTask()
                    tt.filename = ms["png_path"]
                    tt.destination_path = ue_tex_dir
                    tt.destination_name = ms["tex_name"]
                    tt.replace_existing = True
                    tt.automated = True
                    tt.save = True
                    asset_tools.import_asset_tasks([tt])
                tex = unreal.load_asset(t_obj) if eal.does_asset_exist(t_obj) else None
                if tex:
                    tex.set_editor_property("srgb", True)
                    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
                    eal.save_asset(t_obj, only_if_is_dirty=False)
                    tex_cache[t_obj] = tex

            mi_obj = f"{ue_props_dir}/{ms['mi_name']}.{ms['mi_name']}"
            mi = mi_cache.get(mi_obj)
            if mi is None:
                if not eal.does_asset_exist(mi_obj):
                    mi = asset_tools.create_asset(ms["mi_name"], ue_props_dir, unreal.MaterialInstanceConstant, mi_factory)
                else:
                    mi = unreal.load_asset(mi_obj)
                if mi:
                    mi.set_editor_property("parent", m_masked if ms["masked"] else m_opaque)
                    if tex:
                        mel.set_material_instance_texture_parameter_value(
                            mi, unreal.Name("BaseColorTex"), tex, unreal.MaterialParameterAssociation.GLOBAL_PARAMETER
                        )
                    eal.save_asset(mi_obj, only_if_is_dirty=False)
                    mi_cache[mi_obj] = mi
            if mi:
                slot_mis[ms["slot_name"]] = mi

        if slot_mis:
            mats = list(sm.static_materials)
            for idx, m in enumerate(mats):
                sname = str(m.material_slot_name)
                mi = slot_mis.get(sname) or next(iter(slot_mis.values()), None)
                if mi:
                    sm.set_material(idx, mi)
        # Verify every slot has a valid MIC with BaseColorTex
        for idx, m in enumerate(sm.static_materials):
            mi = m.material_interface
            if not isinstance(mi, unreal.MaterialInstanceConstant):
                unreal.log_error(f"[PropsUE] Non-MIC slot on {sm.get_name()} slot[{idx}] {m.material_slot_name}")
            elif mel.get_material_instance_texture_parameter_value(mi, unreal.Name("BaseColorTex")) is None:
                unreal.log_warning(f"[PropsUE] Null BaseColorTex on {sm.get_name()} slot[{idx}] {m.material_slot_name}")
        eal.save_asset(sm_obj, only_if_is_dirty=False)
        imported_props[pj["ue_name"]] = bool(pj["is_masked"])
        ok_cnt += 1

    # Emit Content/RanData/MapPropsRegistry.tsv using unreal.Matrix.rotator()
    rows = ["WldStem\tPropAsset\tRanX\tRanY\tRanZ\tPitchDeg\tYawDeg\tRollDeg\tScaleX\tScaleY\tScaleZ\tIsMasked"]
    maps_set = set()
    for pl in manifest["placements"]:
        ue_name = pl["ue_name"]
        if ue_name not in imported_props:
            continue
        ax, ay, az = pl["ue_axes"]
        umat = unreal.Matrix(
            [ax[0], ax[1], ax[2], 0.0],
            [ay[0], ay[1], ay[2], 0.0],
            [az[0], az[1], az[2], 0.0],
            [0.0, 0.0, 0.0, 1.0],
        )
        rot = umat.rotator()
        rx, ry, rz = pl["ran"]
        sx, sy, sz = pl["scale"]
        is_m = 1 if imported_props[ue_name] else 0
        maps_set.add(pl["wld"])
        rows.append(
            f"{pl['wld']}\t{ue_name}\t{rx:.4f}\t{ry:.4f}\t{rz:.4f}\t"
            f"{rot.pitch:.4f}\t{rot.yaw:.4f}\t{rot.roll:.4f}\t"
            f"{sx:.4f}\t{sy:.4f}\t{sz:.4f}\t{is_m}"
        )

    out_tsv = root / "Content" / "RanData" / "MapPropsRegistry.tsv"
    out_tsv.write_text("\n".join(rows) + "\n", encoding="utf-8")
    unreal.log(
        f"[PropsUE OK] Imported={ok_cnt} (fail={fail_cnt}) Maps={len(maps_set)} Instances={len(rows) - 1} -> {out_tsv}"
    )


def main() -> None:
    if "--blender-worker" in sys.argv:
        idx = sys.argv.index("--blender-worker")
        run_blender_worker(sys.argv[idx + 1])
        return

    try:
        import unreal  # noqa: F401
        ue_import_props()
        return
    except ImportError:
        pass

    parser = argparse.ArgumentParser(description="Bake Phase D Missing Map Props")
    parser.add_argument("--client-root", type=Path, default=DEFAULT_CLIENT_ROOT)
    parser.add_argument("--key-dir", type=Path, default=DEFAULT_KEY_DIR)
    parser.add_argument("--blender", type=Path, default=DEFAULT_BLENDER)
    parser.add_argument("--stage-only", action="store_true")
    parser.add_argument("--cleanup", action="store_true")
    parser.add_argument("--clean-stage", action="store_true")
    parser.add_argument("--limit", type=int, default=140)
    args = parser.parse_args()

    if args.cleanup:
        stage_dir = project_root() / "Saved" / "BlenderExports" / "PhaseD" / "Props"
        if stage_dir.exists():
            shutil.rmtree(stage_dir, ignore_errors=True)
            print(f"[Props] Cleaned {stage_dir}")
        return

    if args.stage_only:
        stage_props(args)


if __name__ == "__main__":
    main()
