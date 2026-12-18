#!/usr/bin/env python3
"""Rig remaining unmapped Crows & NPCs from Ran archives into UE5 CrowsRigged / NpcRigged.

Pipeline:
  1. Reads Content/RanData/CrowChfMap.tsv for unmapped ChfStem rows.
  2. Excludes static props and missing-skeleton/animation entries cleanly.
  3. Extracts .chf -> .cps -> .mxf/.x skeleton & skin meshes, .bin animations, and .mtf/.dds/.tga textures.
  4. Runs Blender 5.2.2 LTS worker (SKILL.md §3 hierarchy, LBS bind pose, soles at Z=0) to export FBXs + RGBA PNGs.
  5. Runs UE5 Python (UnrealEditor-Cmd.exe -nullrhi) to import SkeletalMesh, textures, MaterialInstanceConstant
     from M_RanChar_Skel / M_RanChar_Skel_Masked (with BaseColorTex), AnimSequences, and updates CrowChfMap.tsv.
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
import zipfile
from pathlib import Path

DEFAULT_CLIENT_DIR = r"D:\Juver2010\Client_Slim_20261205"
DEFAULT_KEY_DIR = r"D:\Juver2010\Source\_Private\KeyRotation20261101"
DEFAULT_BLENDER = r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe"
DEFAULT_UE_CMD = r"C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"

STATIC_PROP_EXACT = {
    "emperium_crystal", "gbox", "gbox_02", "gloveyard", "goally_farm",
    "ldg_box", "millerworks_smith", "mob_goldingot", "mob_ng_02", "mob_tf_01",
    "muhantrap_blue", "muhantrap_red", "npc_accountmachine", "npc_cart",
    "npc_dice_machine", "npc_flag_blue", "npc_flag_red", "npc_hangar",
    "npc_mobiletruck", "npc_post", "object_break_stones", "skill_skeleton",
    "tombs", "tradbur", "trans", "trap", "trap_2", "tree", "tree_01",
    "tree_mob2008", "trickboom", "trickrboom", "trickvisibleboom",
}

STATIC_PROP_PREFIXES = (
    "object_", "prop_", "etc_", "gate_", "door_", "get_", "event_photo_",
    "muhantrap_", "npc_flag_", "trick",
)


MISSING_FROM_SLIM_CLIENT = {
    "20060707event", "npc_gj_2", "npc_gj_3", "npc_gj_4",
}


def decompress_xof_robust(data: bytes) -> bytes:
    """Decompress xof 0303bzip/tzip including MSZIP stored-block quirk (omitted NLEN)."""
    if len(data) < 24 or data[:12] not in (b"xof 0303bzip", b"xof 0303tzip"):
        return data
    import zlib
    kind = b"xof 0303bin " if data[:12] == b"xof 0303bzip" else b"xof 0303txt "
    out = bytearray(kind + data[12:16])
    pos = 20
    hist = bytearray()
    while pos + 4 <= len(data):
        u_sz, c_sz = struct.unpack_from("<HH", data, pos)
        pos += 4
        if c_sz < 2 or pos + c_sz > len(data):
            break
        chunk = data[pos : pos + c_sz]
        pos += c_sz
        if chunk[:2] == b"CK":
            payload = chunk[2:]
            d = zlib.decompressobj(-15, zdict=bytes(hist[-32768:]))
            try:
                plain = d.decompress(payload) + d.flush()
            except zlib.error:
                d2 = zlib.decompressobj(-15, zdict=bytes(hist[-32768:]))
                buf = bytearray()
                i = 0
                while i < len(payload):
                    try:
                        buf.extend(d2.decompress(payload[i : i + 1]))
                        i += 1
                    except zlib.error:
                        break
                need = u_sz - len(buf)
                if 0 < need <= len(payload) and len(payload) >= need + 2:
                    stored_len = struct.unpack_from("<H", payload, len(payload) - need - 2)[0]
                    if stored_len == need:
                        buf.extend(payload[-need:])
                plain = bytes(buf)
            out.extend(plain)
            hist.extend(plain)
            if len(hist) > 65536:
                del hist[:-32768]
    return bytes(out)


def decrypt_mxf_or_x_bytes(path: Path, key203: bytes) -> bytes:
    if not path.is_file() or path.stat().st_size == 0:
        return b""
    raw = path.read_bytes()
    if len(raw) >= 12:
        ver, length, _ = struct.unpack_from("<III", raw, 0)
        if 0 < length == len(raw) - 12:
            pay = raw[12:]
            if ver == 0x4D580001:
                return decompress_xof_robust(bytes(((b - 0xFF) & 0xFF) ^ key203[i % 256] for i, b in enumerate(pay)))
            if ver == 0x0100:
                return decompress_xof_robust(bytes(((b + 0x04) & 0xFF) ^ 0x48 for b in pay))
            return decompress_xof_robust(pay)
    return decompress_xof_robust(raw)


def project_root() -> Path:
    return Path(__file__).resolve().parent.parent


# ---------------------------------------------------------------------------
# .mtf Texture Decryption (MemoryTexture.cpp)
# ---------------------------------------------------------------------------

def load_legacy_texture_203_key(key_dir: str) -> bytes:
    h_path = Path(key_dir) / "LegacyTexture203.generated.h"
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


# ---------------------------------------------------------------------------
# .chf (DxSkinCharData) & .cps (DxSkinPiece) Parsers
# ---------------------------------------------------------------------------

def parse_chf_bytes(raw: bytes, scd, keys, aes) -> dict:
    unw = scd.unwrap_envelope_loop(raw, keys, aes)
    fv = struct.unpack_from("<I", unw, 132)[0]
    pay = unw[136:]
    if fv >= 0x0202:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["2021_SKIN_CHAR_V1"])
    elif fv == 0x0201:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["SKIN_CONTAINER_VER_2"])
    elif fv == 0x0200:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["SKIN_CONTAINER_VER_1"])

    o = 0
    scale = 1.0
    skel = ""
    pieces: list[str] = []
    anims: list[str] = []

    if fv == 0x0100:
        npieces, o = scd.r_u32(pay, o)
        for _ in range(npieces):
            use, o = scd.r_u32(pay, o)
            if use:
                p, o = scd.r_str(pay, o)
                if p:
                    pieces.append(p)
        skel = scd.decode_ran_bytes(pay[o : o + 128])
        o += 128
    else:
        if fv >= 0x0200:
            skel, o = scd.r_str(pay, o)
        elif 0x0101 <= fv <= 0x0103:
            scale, o = scd.r_f32(pay, o)
        npieces, o = scd.r_u32(pay, o)
        for _ in range(npieces):
            use, o = scd.r_u32(pay, o)
            if use:
                p, o = scd.r_str(pay, o)
                if p:
                    pieces.append(p)
        if fv < 0x0200:
            skel, o = scd.r_str(pay, o)

    nani, o = scd.r_u32(pay, o)
    for _ in range(nani):
        a, o = scd.r_str(pay, o)
        if a:
            anims.append(a)
    if fv >= 0x0104 and o + 4 <= len(pay):
        scale, o = scd.r_f32(pay, o)
    if not (0.05 <= scale <= 20.0):
        scale = 1.0

    return {"ver": fv, "skel": skel, "pieces": pieces, "anims": anims, "scale": scale}


def _read_smaterial_piece(pay: bytes, o: int, scd) -> tuple[str, int, int]:
    """Read SMATERIAL_PIECE (DxSkinPieceMaterial.cpp). Returns (tex_name, flags, next_o)."""
    if o + 8 > len(pay):
        return "", 0, len(pay)
    dw_ver, o = scd.r_u32(pay, o)
    dw_bsize, o = scd.r_u32(pay, o)
    block_end = min(len(pay), o + dw_bsize)
    tex_name = ""
    flags = 0
    try:
        if dw_ver == 0x0100:
            tex_name, _o = scd.r_str(pay, o)
            flags, _o = scd.r_u32(pay, _o)
        elif dw_ver == 0x0101:
            flags, _o = scd.r_u32(pay, o)
            _zb, _o = scd.r_u32(pay, _o)
            tex_name, _o = scd.r_str(pay, _o)
        elif dw_ver == 0x0102:
            flags, _o = scd.r_u32(pay, o)
            _zb, _o = scd.r_u32(pay, _o)
            _u1, _o = scd.r_u32(pay, _o)
            tex_name, _o = scd.r_str(pay, _o)
        elif dw_ver == 0x0104:
            # 3xDWORD + 3xVEC3 + 2xVEC2 = 12 + 36 + 16 = 64 bytes
            _o = o + 64
            tex_name, _o = scd.r_str(pay, _o)
        elif dw_ver in (0x0103, 0x0105, 0x0200):
            flags, _o = scd.r_u32(pay, o)
            _zb, _o = scd.r_u32(pay, _o)
            tex_name, _o = scd.r_str(pay, _o)
    except Exception:
        pass
    return tex_name, flags, block_end


def parse_cps_bytes(raw: bytes, scd, keys, aes) -> dict:
    unw = scd.unwrap_envelope_loop(raw, keys, aes)
    fv = struct.unpack_from("<I", unw, 132)[0]
    pay = unw[136:]
    if 0x0203 <= fv <= 0x02FF:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["2021_SKIN_PIECE_V1"])
    elif fv >= 0x0200:
        pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["SKIN_PIECE_VER_1"])

    o = 0
    _dw_ref, o = scd.r_u32(pay, o)
    s1, o = scd.r_str(pay, o)
    s2, o = scd.r_str(pay, o)

    # Prior to 0x0108, xfile came before skeleton; >=0x0108 put skeleton first
    if fv <= 0x0107:
        xfile, skel = s1, s2
    else:
        skel, xfile = s1, s2
    # Heuristic safety check if prefix makes role obvious
    if s1.lower().startswith("s_") and s2.lower().startswith("b_"):
        xfile, skel = s1, s2
    elif s1.lower().startswith("b_") and s2.lower().startswith("s_"):
        skel, xfile = s1, s2

    if 0x0101 <= fv <= 0x0105:
        _em_type, o = scd.r_u32(pay, o)
    elif 0x0106 <= fv <= 0x0107:
        _em_type, o = scd.r_u32(pay, o)
        _wpn_back, o = scd.r_u32(pay, o)
    mesh_name, o = scd.r_str(pay, o)
    if 0x0112 <= fv <= 0x0115:
        _w0112, o = scd.r_u32(pay, o)

    mat_texs: list[tuple[str, int]] = []
    if o + 4 <= len(pay):
        n_mat, o = scd.r_u32(pay, o)
        if 0 < n_mat <= 64:
            for _ in range(n_mat):
                tname, tflags, o = _read_smaterial_piece(pay, o, scd)
                mat_texs.append((tname, tflags))

    return {
        "ver": fv,
        "skel": skel,
        "xfile": xfile,
        "mesh_name": mesh_name,
        "mat_texs": mat_texs,
    }


# ---------------------------------------------------------------------------
# Binary / Text DirectX .x Skin Mesh Parser (xof 0303bin / 0303txt)
# ---------------------------------------------------------------------------

def _tokenize_xof(x_bytes: bytes) -> list[tuple[str, object]]:
    if x_bytes[:16].startswith(b"xof 0303bin"):
        d = x_bytes[16:]
        out: list[tuple[str, object]] = []
        pos = 0
        n = len(d)
        while pos + 2 <= n:
            tok = struct.unpack_from("<H", d, pos)[0]
            pos += 2
            if tok == 1:
                c = struct.unpack_from("<I", d, pos)[0]; pos += 4
                out.append(("NAME", d[pos : pos + c].decode("ascii", errors="ignore")))
                pos += c
            elif tok == 2:
                c = struct.unpack_from("<I", d, pos)[0]; pos += 4
                out.append(("STRING", d[pos : pos + c].decode("ascii", errors="ignore")))
                pos += c
            elif tok == 3:
                out.append(("INT", struct.unpack_from("<i", d, pos)[0]))
                pos += 4
            elif tok == 5:
                pos += 16  # GUID
            elif tok == 6:
                c = struct.unpack_from("<I", d, pos)[0]; pos += 4
                out.append(("INT_LIST", struct.unpack_from(f"<{c}i", d, pos)))
                pos += 4 * c
            elif tok == 7:
                c = struct.unpack_from("<I", d, pos)[0]; pos += 4
                out.append(("FLOAT_LIST", struct.unpack_from(f"<{c}f", d, pos)))
                pos += 4 * c
            elif tok == 10:
                out.append(("{", "{"))
            elif tok == 11:
                out.append(("}", "}"))
        return out

    # Text .x fallback
    txt = x_bytes.decode("latin1", errors="ignore")
    txt = re.sub(r"//[^\n]*|#[^\n]*", "", txt)
    raw_toks = re.findall(
        r'"[^"]*"|[{}]|;|[-+]?\d*\.?\d+(?:[eE][-+]?\d+)?|[A-Za-z_][A-Za-z0-9_.\-\[\]]*',
        txt,
    )
    out = []
    num_buf: list[float] = []
    int_buf: list[int] = []
    def flush_nums():
        nonlocal num_buf, int_buf
        if int_buf and not num_buf:
            out.append(("INT_LIST", tuple(int_buf)))
        elif num_buf:
            out.append(("FLOAT_LIST", tuple(num_buf)))
        num_buf = []
        int_buf = []

    for rt in raw_toks:
        if rt == ";":
            flush_nums()
        elif rt in ("{", "}"):
            flush_nums()
            out.append((rt, rt))
        elif rt.startswith('"') and rt.endswith('"'):
            flush_nums()
            out.append(("STRING", rt[1:-1]))
        elif re.fullmatch(r"[-+]?\d+", rt):
            val = int(rt)
            if num_buf:
                num_buf.append(float(val))
            else:
                int_buf.append(val)
        elif re.fullmatch(r"[-+]?\d*\.?\d+(?:[eE][-+]?\d+)?", rt):
            if int_buf:
                num_buf.extend(float(x) for x in int_buf)
                int_buf = []
            num_buf.append(float(rt))
        else:
            flush_nums()
            out.append(("NAME", rt))
    flush_nums()
    return out


class _TokCursor:
    def __init__(self, toks: list[tuple[str, object]], start: int, end: int):
        self.toks = toks
        self.pos = start
        self.end = end
        self.int_q: list[int] = []
        self.flt_q: list[float] = []

    def next_ints(self, count: int) -> list[int]:
        while len(self.int_q) < count and self.pos < self.end:
            k, v = self.toks[self.pos]
            if k == "INT":
                self.int_q.append(int(v))
                self.pos += 1
            elif k == "INT_LIST":
                self.int_q.extend(v)
                self.pos += 1
            elif k == "FLOAT_LIST" and v and all(float(x).is_integer() for x in v):
                self.int_q.extend(int(x) for x in v)
                self.pos += 1
            else:
                break
        res = self.int_q[:count]
        self.int_q = self.int_q[count:]
        return res

    def next_floats(self, count: int) -> list[float]:
        # Drain any integer buffer if floats are requested in text .x
        if self.int_q and not self.flt_q:
            self.flt_q.extend(float(x) for x in self.int_q)
            self.int_q = []
        while len(self.flt_q) < count and self.pos < self.end:
            k, v = self.toks[self.pos]
            if k == "FLOAT_LIST":
                self.flt_q.extend(v)
                self.pos += 1
            elif k == "INT_LIST":
                self.flt_q.extend(float(x) for x in v)
                self.pos += 1
            elif k == "INT":
                self.flt_q.append(float(v))
                self.pos += 1
            else:
                break
        res = self.flt_q[:count]
        self.flt_q = self.flt_q[count:]
        return res


def _find_matching_brace(toks: list[tuple[str, object]], open_idx: int) -> int:
    depth = 0
    for k in range(open_idx, len(toks)):
        if toks[k][0] == "{":
            depth += 1
        elif toks[k][0] == "}":
            depth -= 1
            if depth == 0:
                return k
    return len(toks) - 1


def _mul4_dx(A, B):
    return tuple(sum(A[4 * r + k] * B[4 * k + c] for k in range(4)) for r in range(4) for c in range(4))


def parse_xof_skin_meshes(x_bytes: bytes, bone_worlds_dx: dict[str, tuple[float, ...]], target_mesh_name: str = "") -> list[dict]:
    """Parse Mesh blocks from s_*.mxf/.x and transform vertices to DX skeleton bind pose via SkinWeights."""
    toks = _tokenize_xof(x_bytes)
    n = len(toks)
    meshes: list[dict] = []

    # Pre-scan top-level Material <name> { ... TextureFilename { STRING } }
    named_materials: dict[str, str] = {}
    ti = 0
    while ti < n:
        if toks[ti] == ("NAME", "template") and ti + 2 < n:
            tj = ti + 1
            while tj < n and toks[tj][0] != "{":
                tj += 1
            if tj < n:
                ti = _find_matching_brace(toks, tj) + 1
                continue
        if toks[ti] == ("NAME", "Material") and ti + 2 < n and toks[ti + 1][0] == "NAME" and toks[ti + 2][0] == "{":
            m_name = str(toks[ti + 1][1])
            mend = _find_matching_brace(toks, ti + 2)
            tname = ""
            for tp in range(ti + 3, mend):
                if toks[tp] == ("NAME", "TextureFilename"):
                    for sp in range(tp + 1, min(mend, tp + 6)):
                        if toks[sp][0] == "STRING":
                            tname = str(toks[sp][1])
                            break
            named_materials[m_name] = tname
            ti = mend + 1
            continue
        ti += 1

    # Track enclosing FrameTransformMatrix per Frame scope
    frame_stack: list[tuple[str, tuple[float, ...]]] = []
    i = 0
    while i < n:
        kind, val = toks[i]
        if kind == "NAME" and val == "template":
            # Skip template declaration
            j = i + 1
            while j < n and toks[j][0] != "{":
                j += 1
            if j < n:
                i = _find_matching_brace(toks, j) + 1
                continue
        elif kind == "NAME" and val == "Frame":
            fname = ""
            j = i + 1
            if j < n and toks[j][0] == "NAME":
                fname = str(toks[j][1])
                j += 1
            if j < n and toks[j][0] == "{":
                parent_w = frame_stack[-1][1] if frame_stack else (1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1)
                frame_stack.append((fname, parent_w))
                i = j + 1
                continue
        elif kind == "NAME" and val == "FrameTransformMatrix" and i + 1 < n and toks[i + 1][0] == "{":
            close_idx = _find_matching_brace(toks, i + 1)
            cur = _TokCursor(toks, i + 2, close_idx)
            m16 = cur.next_floats(16)
            if len(m16) == 16 and frame_stack:
                fname, _ = frame_stack[-1]
                parent_w = frame_stack[-2][1] if len(frame_stack) >= 2 else (1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1)
                frame_stack[-1] = (fname, _mul4_dx(tuple(m16), parent_w))
            i = close_idx + 1
            continue
        elif kind == "NAME" and val == "Mesh":
            mname = ""
            j = i + 1
            if j < n and toks[j][0] == "NAME":
                mname = str(toks[j][1])
                j += 1
            if j < n and toks[j][0] == "{":
                close_idx = _find_matching_brace(toks, j)
                cur = _TokCursor(toks, j + 1, close_idx)
                nv_l = cur.next_ints(1)
                if not nv_l or nv_l[0] <= 0:
                    i = close_idx + 1
                    continue
                nv = nv_l[0]
                vflat = cur.next_floats(nv * 3)
                verts = [(vflat[3 * k], vflat[3 * k + 1], vflat[3 * k + 2]) for k in range(nv)]
                nf_l = cur.next_ints(1)
                nf = nf_l[0] if nf_l else 0
                faces: list[tuple[int, ...]] = []
                for _ in range(nf):
                    cnt_l = cur.next_ints(1)
                    if not cnt_l:
                        break
                    fc = cnt_l[0]
                    fverts = tuple(cur.next_ints(fc))
                    if len(fverts) == fc:
                        faces.append(fverts)

                uvs: list[tuple[float, float]] = [(0.0, 0.0)] * nv
                has_mesh_tex_coords = False
                face_mats: list[int] = [0] * len(faces)
                mat_texs: list[str] = []
                skin_weights: list[tuple[str, list[int], list[float], tuple[float, ...]]] = []

                # Parse child blocks inside Mesh { ... }
                k = cur.pos
                while k < close_idx:
                    ck, cv = toks[k]
                    if ck == "NAME" and k + 1 < close_idx and toks[k + 1][0] in ("{", "NAME"):
                        op = k + 1 if toks[k + 1][0] == "{" else k + 2
                        if op < close_idx and toks[op][0] == "{":
                            sub_end = _find_matching_brace(toks, op)
                            if cv == "MeshTextureCoords":
                                sc = _TokCursor(toks, op + 1, sub_end)
                                nuv_l = sc.next_ints(1)
                                nuv = nuv_l[0] if nuv_l else 0
                                uv_flat = sc.next_floats(nuv * 2)
                                for ui in range(min(nv, nuv)):
                                    uvs[ui] = (uv_flat[2 * ui], 1.0 - uv_flat[2 * ui + 1])
                                has_mesh_tex_coords = True
                            elif cv == "DeclData" and not has_mesh_tex_coords:
                                sc = _TokCursor(toks, op + 1, sub_end)
                                ne_l = sc.next_ints(1)
                                if ne_l and 0 < ne_l[0] <= 16:
                                    ne = ne_l[0]
                                    elems = [sc.next_ints(4) for _ in range(ne)]
                                    ndw_l = sc.next_ints(1)
                                    ndw = ndw_l[0] if ndw_l else 0
                                    dw_data = sc.next_ints(ndw)
                                    sz_map = {0:1, 1:2, 2:3, 3:4, 4:1, 5:1, 6:1, 7:2, 8:1, 9:1, 10:2}
                                    stride = 0
                                    uv_off = None
                                    for el in elems:
                                        if len(el) == 4:
                                            typ, _mth, usg, ui_idx = el
                                            if usg == 5 and ui_idx == 0 and typ == 1 and uv_off is None:
                                                uv_off = stride
                                            stride += sz_map.get(typ, 1)
                                    if uv_off is not None and stride > 0 and len(dw_data) >= nv * stride:
                                        for vi in range(nv):
                                            base = vi * stride + uv_off
                                            u_val, v_val = struct.unpack("<2f", struct.pack("<2I", dw_data[base] & 0xFFFFFFFF, dw_data[base + 1] & 0xFFFFFFFF))
                                            uvs[vi] = (u_val, 1.0 - v_val)
                            elif cv == "MeshMaterialList":
                                sc = _TokCursor(toks, op + 1, sub_end)
                                nm_l = sc.next_ints(2)
                                if len(nm_l) == 2:
                                    n_mats, n_fidx = nm_l
                                    fidx_list = sc.next_ints(n_fidx)
                                    for fi in range(min(len(faces), len(fidx_list))):
                                        face_mats[fi] = fidx_list[fi]
                                    # Extract inline Material { ... } OR reference { MatName }
                                    mp = sc.pos
                                    while mp < sub_end:
                                        if toks[mp] == ("NAME", "Material"):
                                            mop = mp + 1 if toks[mp + 1][0] == "{" else mp + 2
                                            if mop < sub_end and toks[mop][0] == "{":
                                                mend = _find_matching_brace(toks, mop)
                                                tname = ""
                                                for tp in range(mop + 1, mend):
                                                    if toks[tp] == ("NAME", "TextureFilename"):
                                                        for sp in range(tp + 1, min(mend, tp + 6)):
                                                            if toks[sp][0] == "STRING":
                                                                tname = str(toks[sp][1])
                                                                break
                                                mat_texs.append(tname)
                                                mp = mend + 1
                                                continue
                                        elif toks[mp][0] == "{" and mp + 2 < sub_end and toks[mp + 1][0] == "NAME" and toks[mp + 2][0] == "}":
                                            ref_name = str(toks[mp + 1][1])
                                            mat_texs.append(named_materials.get(ref_name, ""))
                                            mp += 3
                                            continue
                                        mp += 1
                            elif cv == "SkinWeights":
                                sc = _TokCursor(toks, op + 1, sub_end)
                                if sc.pos < sub_end and toks[sc.pos][0] == "STRING":
                                    bname = str(toks[sc.pos][1])
                                    sc.pos += 1
                                    nw_l = sc.next_ints(1)
                                    nw = nw_l[0] if nw_l else 0
                                    vidxs = sc.next_ints(nw)
                                    wgts = sc.next_floats(nw)
                                    mo = tuple(sc.next_floats(16))
                                    if nw > 0 and len(vidxs) == nw and len(wgts) == nw and len(mo) == 16:
                                        skin_weights.append((bname, vidxs, wgts, mo))
                            k = sub_end + 1
                            continue
                    k += 1

                # Transform vertices to skeleton DX bind pose via SkinWeights LBS,
                # binding unskinned submeshes (e.g. red_gun[Mesh]) or missing-bone vertices
                # to their nearest ancestor Frame bone (weight 1.0) so rigid weapons animate with hands.
                bworld_lo = {k.lower(): k for k in bone_worlds_dx}
                frame_world = frame_stack[-1][1] if frame_stack else (1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1)

                parent_bone = ""
                for fn, _fw in reversed(frame_stack):
                    if not fn:
                        continue
                    cand = bworld_lo.get(fn.lower())
                    if cand and cand.lower() != "scene_root":
                        parent_bone = cand
                        break
                if not parent_bone:
                    anc_str = " ".join(fn.lower() for fn, _ in frame_stack if fn)
                    if any(tok in anc_str for tok in ("r_hand", "prop1", "gum", "r_gun", "stick", "rightarm")):
                        parent_bone = bworld_lo.get("bip01_r_hand") or bworld_lo.get("bip001_r_hand") or ""
                    elif any(tok in anc_str for tok in ("l_hand", "prop2", "whal", "l_gun", "sickle", "leftarm")):
                        parent_bone = bworld_lo.get("bip01_l_hand") or bworld_lo.get("bip001_l_hand") or ""
                    elif "head" in anc_str:
                        parent_bone = bworld_lo.get("bip01_head") or bworld_lo.get("bip001_head") or ""
                if not parent_bone and bone_worlds_dx:
                    parent_bone = (
                        bworld_lo.get("bip01_pelvis")
                        or bworld_lo.get("bip001_pelvis")
                        or bworld_lo.get("bip01")
                        or bworld_lo.get("bip001")
                        or next((b for b in bone_worlds_dx if b.lower() != "scene_root"), "")
                        or next(iter(bone_worlds_dx), "")
                    )

                acc = [[0.0, 0.0, 0.0, 0.0] for _ in range(nv)]
                vert_weights: dict[str, list[tuple[int, float]]] = {}
                for bname, vidxs, wgts, mo in skin_weights:
                    resolved_b = bworld_lo.get(bname.lower())
                    if resolved_b is not None:
                        bw = bone_worlds_dx[resolved_b]
                        vert_weights.setdefault(resolved_b, []).extend(zip(vidxs, wgts))
                        M = _mul4_dx(mo, bw)
                    elif parent_bone and parent_bone in bone_worlds_dx:
                        # Fallback: bind missing-bone SkinWeights to ancestor Frame bone using inverse bind bone_worlds_dx[parent_bone]
                        bw = bone_worlds_dx[parent_bone]
                        vert_weights.setdefault(parent_bone, []).extend(zip(vidxs, wgts))
                        M = _mul4_dx(mo, bw)
                    else:
                        M = None
                    if M is not None:
                        for vi, wgt in zip(vidxs, wgts):
                            if 0 <= vi < nv and wgt > 0.0:
                                vx, vy, vz = verts[vi]
                                acc[vi][0] += wgt * (vx * M[0] + vy * M[4] + vz * M[8] + M[12])
                                acc[vi][1] += wgt * (vx * M[1] + vy * M[5] + vz * M[9] + M[13])
                                acc[vi][2] += wgt * (vx * M[2] + vy * M[6] + vz * M[10] + M[14])
                                acc[vi][3] += wgt

                bind_verts: list[tuple[float, float, float]] = []
                unweighted_vis: list[int] = []
                for vi in range(nv):
                    if acc[vi][3] > 1e-4:
                        inv_w = 1.0 / acc[vi][3]
                        bind_verts.append((acc[vi][0] * inv_w, acc[vi][1] * inv_w, acc[vi][2] * inv_w))
                    else:
                        vx, vy, vz = verts[vi]
                        M = frame_world
                        bind_verts.append((
                            vx * M[0] + vy * M[4] + vz * M[8] + M[12],
                            vx * M[1] + vy * M[5] + vz * M[9] + M[13],
                            vx * M[2] + vy * M[6] + vz * M[10] + M[14],
                        ))
                        unweighted_vis.append(vi)

                if unweighted_vis and parent_bone:
                    vert_weights.setdefault(parent_bone, []).extend((vi, 1.0) for vi in unweighted_vis)

                det3_fw = (
                    frame_world[0] * (frame_world[5] * frame_world[10] - frame_world[6] * frame_world[9])
                    - frame_world[1] * (frame_world[4] * frame_world[10] - frame_world[6] * frame_world[8])
                    + frame_world[2] * (frame_world[4] * frame_world[9] - frame_world[5] * frame_world[8])
                )
                is_rigid_mirrored = (len(unweighted_vis) == nv) and (det3_fw < 0.0)

                mesh_tag = mname or next((fn for fn, _ in reversed(frame_stack) if fn), "")
                meshes.append({
                    "name": mesh_tag,
                    "verts": bind_verts,
                    "faces": faces,
                    "uvs": uvs,
                    "face_mats": face_mats,
                    "mat_texs": mat_texs,
                    "weights": vert_weights,
                    "flip_winding": not is_rigid_mirrored,
                })
                i = close_idx + 1
                continue
        elif kind == "}":
            if frame_stack:
                frame_stack.pop()
        i += 1

    if target_mesh_name and len(meshes) > 1:
        tgt_lo = target_mesh_name.lower().replace("[mesh]", "")
        exact = [m for m in meshes if m["name"].lower().replace("[mesh]", "") == tgt_lo]
        if exact:
            return exact
        matched = [m for m in meshes if tgt_lo in m["name"].lower()]
        if matched:
            return matched
    return meshes


# ---------------------------------------------------------------------------
# Animation Slot Mapper
# ---------------------------------------------------------------------------

def pick_crow_anim_slots(ani_files: list[str], is_npc: bool, bin_lookup: dict[str, tuple[str, object]]) -> dict[str, tuple[str, object]]:
    """Map .chf m_vecANIFILE entries into UE5 slot suffixes: Idle, Walk, Attack, Skill, Die, Talk."""
    bins: list[tuple[str, tuple[str, object]]] = []
    seen_stems = set()
    for af in ani_files:
        stem = Path(af).stem.lower()
        bname = f"{stem}.bin"
        if bname in bin_lookup and stem not in seen_stems:
            seen_stems.add(stem)
            bins.append((stem, bin_lookup[bname]))

    if not bins:
        return {}

    def pick_matching(*substrs: str, exclude_used: set[str] | None = None) -> tuple[str, tuple[str, object]] | None:
        for sub in substrs:
            for stem, loc in bins:
                if exclude_used and stem in exclude_used:
                    continue
                if sub in stem:
                    return stem, loc
        return None

    slots: dict[str, tuple[str, object]] = {}
    used: set[str] = set()

    idle = pick_matching("stay", "idle", "wait", "stand", "safezone") or bins[0]
    slots["Idle"] = idle[1]
    used.add(idle[0])

    walk = pick_matching("walk", "run", "move", exclude_used=used)
    if walk:
        slots["Walk"] = walk[1]
        used.add(walk[0])

    if is_npc:
        talk = pick_matching("talk", "fun", "gesture", "wave", "social", exclude_used=used)
        if talk:
            slots["Talk"] = talk[1]
            used.add(talk[0])

    atk = pick_matching("att01", "attack", "att", exclude_used=used)
    if atk:
        slots["Attack"] = atk[1]
        used.add(atk[0])

    skill = pick_matching("skill", "special", "magic", "att02", "att03", exclude_used=used)
    if skill:
        slots["Skill"] = skill[1]
        used.add(skill[0])

    die = pick_matching("die", "dead", "death", exclude_used=used)
    if die:
        slots["Die"] = die[1]
        used.add(die[0])

    return slots


# ---------------------------------------------------------------------------
# Stage Phase (Python + Blender 5.2.2 LTS)
# ---------------------------------------------------------------------------

def stage_all(args) -> dict:
    root = project_root()
    sys.path.insert(0, str(root / "Tools"))
    import sync_client_data as scd
    import bake_phase_c_assets as bpa

    client = Path(args.client_dir)
    tsv_path = root / "Content" / "RanData" / "CrowChfMap.tsv"
    stage_dir = root / "Saved" / "StagePhaseF" / "Crows"
    if stage_dir.exists():
        shutil.rmtree(stage_dir, ignore_errors=True)
    fbx_dir = stage_dir / "FBX"
    tex_raw_dir = stage_dir / "RawTex"
    tex_png_dir = stage_dir / "PngTex"
    for d in (fbx_dir, tex_raw_dir, tex_png_dir):
        d.mkdir(parents=True, exist_ok=True)

    rows = list(csv.DictReader(open(tsv_path, "r", encoding="utf-8"), delimiter="\t"))
    unmapped_stems: dict[str, str] = {}
    rebake_targets: dict[str, dict[str, str]] = {}
    if not getattr(args, "rebake_crowmxf", False):
        for r in rows:
            if not r["RiggedAssetPath"].strip():
                st = r["ChfStem"].strip()
                unmapped_stems.setdefault(st.lower(), st)
        if args.stems:
            wanted = {x.strip().lower() for x in args.stems.split(",") if x.strip()}
            unmapped_stems = {k: v for k, v in unmapped_stems.items() if k in wanted}

    zf_so = zipfile.ZipFile(client / "data" / "skinobject" / "SkinObject.rcc", "r")
    so_map = {
        Path(scd.decode_zip_member_name(zi).replace("\\", "/")).name.lower(): zi
        for zi in zf_so.infolist() if not zi.is_dir()
    }
    zf_an = zipfile.ZipFile(client / "data" / "animation" / "Animation.rcc", "r")
    an_rcc_map = {
        Path(scd.decode_zip_member_name(zi).replace("\\", "/")).name.lower(): zi
        for zi in zf_an.infolist() if not zi.is_dir()
    }

    bin_lookup: dict[str, tuple[str, object]] = {}
    for bn, zi in an_rcc_map.items():
        if bn.endswith(".bin"):
            bin_lookup[bn] = ("rcc", zi)
    for p in (client / "data" / "animation").glob("*.bin"):
        bin_lookup[p.name.lower()] = ("file", str(p))

    skel_files = {p.name.lower(): p for p in (client / "data" / "skeleton").iterdir() if p.is_file()}
    skel_stems = {p.stem.lower(): p for p in (client / "data" / "skeleton").iterdir() if p.is_file()}
    skin_files = {p.name.lower(): p for p in (client / "data" / "skin").iterdir() if p.is_file()}
    skin_stems = {p.stem.lower(): p for p in (client / "data" / "skin").iterdir() if p.is_file()}

    # Build texture lookup (prefer mob/char/ajl_mod/Costum)
    tex_stem_map: dict[str, Path] = {}
    for p in (client / "textures").rglob("*"):
        if p.is_file() and p.suffix.lower() in (".mtf", ".dds", ".tga", ".bmp", ".png"):
            tex_stem_map.setdefault(p.stem.lower(), p)
    for sub in ("Costum", "ajl_mod", "char", "mob"):
        sub_dir = client / "textures" / sub
        if sub_dir.exists():
            for p in sub_dir.rglob("*"):
                if p.is_file() and p.suffix.lower() in (".mtf", ".dds", ".tga", ".bmp", ".png"):
                    tex_stem_map[p.stem.lower()] = p

    keys = scd.RuntimeKeyring(args.key_dir)
    aes = scd.AesEcbProvider()
    kskin203 = bpa.load_binary_skin_203_key(args.key_dir)
    ktex203 = bpa.load_binary_texture_203_key(args.key_dir)
    kleg203 = load_legacy_texture_203_key(args.key_dir)

    rig_jobs: list[dict] = []
    tex_converts: dict[str, dict] = {}
    skipped_static: list[str] = []
    skipped_missing: list[tuple[str, str]] = []

    def resolve_tex_convert(tex_ref: str) -> str | None:
        if not tex_ref:
            return None
        stem = Path(tex_ref).stem.lower()
        if not stem:
            return None
        if stem in tex_converts:
            return tex_converts[stem]["png_path"]
        src_p = tex_stem_map.get(stem)
        if not src_p:
            return None
        png_path = str(tex_png_dir / f"T_{stem}.png")
        if src_p.suffix.lower() == ".mtf":
            dec_bytes, ext = decrypt_mtf_bytes(src_p, ktex203, kleg203)
            raw_out = tex_raw_dir / f"{stem}{ext}"
            raw_out.write_bytes(dec_bytes)
            conv_src = str(raw_out)
        else:
            conv_src = str(src_p)
        tex_converts[stem] = {"stem": stem, "src": conv_src, "png_path": png_path}
        return png_path

    def parse_bin_source(loc: tuple[str, object]) -> dict:
        kind, ref = loc
        if kind == "file":
            return bpa.parse_ran_anim_bin(str(ref), scd, keys, aes)
        raw = zf_an.read(ref)
        tmp_bin = stage_dir / "_tmp_anim.bin"
        tmp_bin.write_bytes(raw)
        try:
            return bpa.parse_ran_anim_bin(str(tmp_bin), scd, keys, aes)
        finally:
            tmp_bin.unlink(missing_ok=True)

    sorted_keys = sorted(unmapped_stems.keys())
    if getattr(args, "rebake_crowmxf", False):
        # Discover SKM_CrowMxf_* directories on disk and map each to its .chf stem
        mxf_to_chf: dict[str, str] = {}
        for r in rows:
            rp = (r.get("RiggedAssetPath") or "").strip()
            cs = (r.get("ChfStem") or "").strip().lower()
            if "SKM_CrowMxf_" in rp and cs:
                parts = rp.split("/")
                if len(parts) >= 5:
                    mxf_to_chf.setdefault(parts[4].lower(), cs)

        # Build fallback xfile_stem -> chf_stem index from SkinObject.rcc for any SKM_CrowMxf_* not in CrowChfMap.tsv
        chf_by_xstem: dict[str, str] = {}
        all_chf_stems: set[str] = set()
        for fn_lo, zi in so_map.items():
            if fn_lo.endswith(".chf"):
                c_stem = Path(fn_lo).stem
                all_chf_stems.add(c_stem)
                if c_stem not in mxf_to_chf.values():
                    try:
                        c_parsed = parse_chf_bytes(zf_so.read(zi), scd, keys, aes)
                        for p_ref in c_parsed["pieces"]:
                            cp_lo = Path(p_ref).name.lower()
                            if cp_lo.endswith(".cps") and cp_lo in so_map:
                                cp_p = parse_cps_bytes(zf_so.read(so_map[cp_lo]), scd, keys, aes)
                                chf_by_xstem.setdefault(Path(cp_p["xfile"]).stem.lower(), c_stem)
                    except Exception:
                        pass

        wanted = {x.strip().lower() for x in args.stems.split(",") if x.strip()} if args.stems else set()
        crows_dir = root / "Content" / "RanChars" / "CrowsRigged"
        for d in sorted(crows_dir.iterdir()):
            if not d.is_dir() or not d.name.startswith("SKM_CrowMxf_"):
                continue
            skm_name = d.name
            skm_lo = skm_name.lower()
            mxf_stem = skm_lo[len("skm_crowmxf_"):]
            chf_stem = mxf_to_chf.get(skm_lo) or chf_by_xstem.get(mxf_stem) or (mxf_stem[2:] if mxf_stem.startswith("s_") and mxf_stem[2:] in all_chf_stems else "")
            if not chf_stem:
                continue
            if wanted and (skm_lo not in wanted and chf_stem not in wanted and mxf_stem not in wanted):
                continue

            # If --stems not given and not --rebake-all-crowmxf, auto-select only affected models
            # (unskinned submeshes OR SkinWeights bone missing from existing *_Skeleton.uasset).
            if not wanted and not getattr(args, "rebake_all_crowmxf", False):
                skel_uasset = d / skm_name / "SkeletalMeshes" / f"{skm_name}_Skeleton.uasset"
                skel_raw = skel_uasset.read_bytes() if skel_uasset.is_file() else b""
                needs_fix = False
                chf_zi = so_map.get(f"{chf_stem}.chf")
                if chf_zi:
                    try:
                        c_parsed = parse_chf_bytes(zf_so.read(chf_zi), scd, keys, aes)
                        for p_ref in c_parsed["pieces"]:
                            cp_lo = Path(p_ref).name.lower()
                            if cp_lo.endswith(".cps") and cp_lo in so_map:
                                cp_p = parse_cps_bytes(zf_so.read(so_map[cp_lo]), scd, keys, aes)
                                sp = skin_files.get(Path(cp_p["xfile"]).name.lower()) or skin_stems.get(Path(cp_p["xfile"]).stem.lower())
                                if sp and sp.is_file():
                                    sbytes = decrypt_mxf_or_x_bytes(sp, kskin203)
                                    for sm in parse_xof_skin_meshes(sbytes, {}, cp_p["mesh_name"]):
                                        w = sm.get("weights", {})
                                        if not w:
                                            needs_fix = True
                                            break
                                        if skel_raw and any(bn.encode("ascii", errors="ignore") not in skel_raw for bn in w.keys()):
                                            needs_fix = True
                                            break
                            if needs_fix:
                                break
                    except Exception:
                        pass
                if not needs_fix:
                    continue

            rebake_targets[skm_lo] = {"skm_name": skm_name, "chf_stem": chf_stem}
            unmapped_stems[skm_lo] = chf_stem
        sorted_keys = sorted(rebake_targets.keys())

    if args.limit and args.limit > 0:
        sorted_keys = sorted_keys[: args.limit]

    try:
        for job_key in sorted_keys:
            orig_stem = unmapped_stems[job_key]
            stem_lo = orig_stem.lower()
            rebake_meta = rebake_targets.get(job_key)
            if not rebake_meta and (stem_lo in STATIC_PROP_EXACT or stem_lo.startswith(STATIC_PROP_PREFIXES)):
                skipped_static.append(orig_stem)
                continue
            if stem_lo in MISSING_FROM_SLIM_CLIENT:
                skipped_missing.append((orig_stem, "MissingFromSlimClient"))
                continue
            chf_name = f"{stem_lo}.chf"
            if chf_name not in so_map:
                skipped_missing.append((orig_stem, "no_chf"))
                continue

            chf = parse_chf_bytes(zf_so.read(so_map[chf_name]), scd, keys, aes)
            is_npc = (False if rebake_meta else (stem_lo.startswith("npc_") or ("npc" in stem_lo)))

            # Resolve .cps pieces
            parsed_pieces = []
            for p_ref in chf["pieces"]:
                cp_name = Path(p_ref).name.lower()
                if not cp_name.endswith(".cps") or cp_name not in so_map:
                    continue
                try:
                    cp = parse_cps_bytes(zf_so.read(so_map[cp_name]), scd, keys, aes)
                    parsed_pieces.append(cp)
                except Exception:
                    continue

            if not parsed_pieces:
                skipped_missing.append((orig_stem, "no_valid_cps"))
                continue

            # Resolve skeleton
            skel_ref = chf["skel"] or parsed_pieces[0]["skel"]
            skel_name = Path(skel_ref).name.lower()
            skel_stem = Path(skel_ref).stem.lower()
            skel_path = skel_files.get(skel_name) or skel_stems.get(skel_stem)
            if not skel_path:
                skipped_missing.append((orig_stem, f"missing_skel:{skel_ref}"))
                continue

            skel_bytes = decrypt_mxf_or_x_bytes(skel_path, kskin203)
            frames = bpa.parse_xof_frame_hierarchy(skel_bytes)
            if len(frames) < 3:
                skipped_static.append(f"{orig_stem}(<3_bones)")
                continue

            # Enforce SKILL.md §3
            f_idx = {f["name"]: idx for idx, f in enumerate(frames)}
            if "Bip01_L_Hand" in f_idx and "Bip01_L_Forearm" in f_idx:
                frames[f_idx["Bip01_L_Hand"]]["parent_index"] = f_idx["Bip01_L_Forearm"]

            bone_worlds_dx: dict[str, tuple[float, ...]] = {}
            wlist: list[tuple[float, ...]] = []
            ident = (1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1)
            for f in frames:
                m = f["mat"] or ident
                w = m if f["parent_index"] < 0 else _mul4_dx(m, wlist[f["parent_index"]])
                wlist.append(w)
                bone_worlds_dx[f["name"]] = w

            # Parse skin meshes across pieces (deduplicate skin+mesh across multi-piece .cps)
            all_meshes: list[dict] = []
            seen_piece_meshes: set[tuple[str, str]] = set()
            for cp in parsed_pieces:
                xf_name = Path(cp["xfile"]).name.lower()
                xf_stem = Path(cp["xfile"]).stem.lower()
                skin_path = skin_files.get(xf_name) or skin_stems.get(xf_stem)
                if not skin_path or skin_path.stat().st_size == 0:
                    continue
                pm_key = (skin_path.name.lower(), (cp["mesh_name"] or "").lower())
                if pm_key in seen_piece_meshes:
                    continue
                seen_piece_meshes.add(pm_key)
                try:
                    skin_bytes = decrypt_mxf_or_x_bytes(skin_path, kskin203)
                    if not skin_bytes:
                        continue
                    sub_meshes = parse_xof_skin_meshes(skin_bytes, bone_worlds_dx, cp["mesh_name"])
                except Exception as e:
                    print(f"[CrowPieceWarn] {orig_stem}/{skin_path.name}: {e}")
                    continue
                for sm in sub_meshes:
                    # Keep only material indices actually used by faces
                    used_mat_idxs = sorted(set(sm["face_mats"])) if sm["face_mats"] else [0]
                    remap = {old_i: new_i for new_i, old_i in enumerate(used_mat_idxs)}
                    sm["face_mats"] = [remap.get(fm, 0) for fm in sm["face_mats"]]
                    resolved_mats = []
                    for mi in used_mat_idxs:
                        tref = ""
                        flags = 0
                        if mi < len(cp["mat_texs"]) and cp["mat_texs"][mi][0]:
                            tref, flags = cp["mat_texs"][mi]
                        elif mi < len(sm["mat_texs"]) and sm["mat_texs"][mi]:
                            tref = sm["mat_texs"][mi]
                        t_stem = Path(tref).stem.lower() if tref else f"mat_{mi}"
                        png_p = resolve_tex_convert(tref)
                        resolved_mats.append({
                            "tex_stem": t_stem,
                            "png_path": png_p,
                            "flags": flags,
                        })
                    sm["resolved_mats"] = resolved_mats
                    all_meshes.append(sm)

            if not all_meshes or sum(len(m["verts"]) for m in all_meshes) == 0:
                skipped_missing.append((orig_stem, "no_valid_skin_mesh"))
                continue

            # Resolve .bin animations (with single-clip rest-pose & b_m/b_w2 human fallback)
            anim_slots = pick_crow_anim_slots(chf["anims"], is_npc, bin_lookup)
            if not anim_slots:
                if skel_stem == "b_m":
                    fb = [("Idle", "a_m_01_stay.bin"), ("Walk", "a_m_01_walk.bin"), ("Attack", "a_m_01_att01.bin"), ("Die", "a_m_01_die.bin")]
                    anim_slots = {s: bin_lookup[b] for s, b in fb if b in bin_lookup}
                elif skel_stem in ("b_w", "b_w2"):
                    fb = [("Idle", "a_w2_0_stay.bin"), ("Walk", "a_w2_0_walk.bin"), ("Talk", "a_w2_0_stamina.bin"), ("Attack", "a_w2_0_att01.bin")]
                    anim_slots = {s: bin_lookup[b] for s, b in fb if b in bin_lookup}

            parsed_anims: dict[str, dict] = {}
            had_bin_entry = bool(anim_slots)
            for slot_suffix, loc in anim_slots.items():
                try:
                    tracks = parse_bin_source(loc)
                    if tracks:
                        parsed_anims[slot_suffix] = tracks
                    elif slot_suffix == "Idle":
                        # Valid 0-track static .bin (e.g. a_mob_wdm_stay01, a_npc_twbn, a_npc_twst)
                        parsed_anims["Idle"] = {"_rest_pose_idle": []}
                except Exception:
                    continue
            if not parsed_anims:
                if had_bin_entry:
                    parsed_anims["Idle"] = {"_rest_pose_idle": []}
                else:
                    skipped_missing.append((orig_stem, "no_bin_anims"))
                    continue

            # Compute scale_cm & soles Z-shift across all mesh vertices
            scale_cm = 10.0 * chf["scale"]
            min_y_dx = min(v[1] for m in all_meshes for v in m["verts"])
            max_y_dx = max(v[1] for m in all_meshes for v in m["verts"])
            raw_h_cm = (max_y_dx - min_y_dx) * scale_cm
            # Guard extreme export units (e.g. mm/100x exported skeletons)
            if raw_h_cm > 1200.0:
                scale_cm *= 170.0 / raw_h_cm
            elif 0.0 < raw_h_cm < 12.0:
                scale_cm *= 100.0 / raw_h_cm
            z_shift_cm = -min_y_dx * scale_cm

            cat_dir = "NpcRigged" if is_npc else "CrowsRigged"
            asset_prefix = rebake_meta["skm_name"] if rebake_meta else (f"SKM_Npc_{orig_stem}" if is_npc else f"SKM_Crow_{orig_stem}")
            stem_fbx_dir = fbx_dir / asset_prefix
            stem_fbx_dir.mkdir(parents=True, exist_ok=True)
            skm_fbx = str(stem_fbx_dir / f"{asset_prefix}.fbx")
            anim_fbxs = [
                {
                    "suffix": suffix,
                    "asset_name": f"{asset_prefix}{suffix}",  # NO underscore before suffix!
                    "fbx_path": str(stem_fbx_dir / f"{asset_prefix}{suffix}.fbx"),
                    "loop": suffix in ("Idle", "Walk", "Talk"),
                    "tracks": tracks,
                }
                for suffix, tracks in parsed_anims.items()
            ]

            rig_jobs.append({
                "chf_stem_lo": stem_lo,
                "chf_stem": orig_stem,
                "is_npc": is_npc,
                "rebake_existing": bool(rebake_meta),
                "cat_dir": cat_dir,
                "asset_prefix": asset_prefix,
                "ue_base_dir": f"/Game/RanChars/{cat_dir}/{asset_prefix}",
                "ue_skel_dir": f"/Game/RanChars/{cat_dir}/{asset_prefix}/{asset_prefix}/SkeletalMeshes",
                "rigged_asset_path": f"/Game/RanChars/{cat_dir}/{asset_prefix}/{asset_prefix}/SkeletalMeshes/{asset_prefix}.{asset_prefix}",
                "scale_cm": scale_cm,
                "z_shift_cm": z_shift_cm,
                "frames": frames,
                "meshes": all_meshes,
                "skm_fbx": skm_fbx,
                "anim_fbxs": anim_fbxs,
            })
    finally:
        aes.close()
        zf_so.close()
        zf_an.close()

    job = {
        "tex_converts": list(tex_converts.values()),
        "rig_jobs": rig_jobs,
    }
    job_path = stage_dir / "blender_crows_job.json"
    job_path.write_text(json.dumps(job), encoding="utf-8")

    n_crows = sum(1 for r in rig_jobs if not r["is_npc"])
    n_npcs = sum(1 for r in rig_jobs if r["is_npc"])
    print(f"[CrowStage] Staged {len(rig_jobs)} riggable stems (Crows={n_crows}, NPCs={n_npcs}), Textures={len(tex_converts)}, SkippedStatic={len(skipped_static)}, SkippedMissing={len(skipped_missing)}")
    if skipped_missing:
        print("[CrowStage SkippedMissing]", skipped_missing[:20])

    # Run Blender 5.2.2 LTS worker
    cmd = [
        args.blender, "--background",
        "--python", str(Path(__file__).resolve()),
        "--", "--blender-worker", str(job_path),
    ]
    res = subprocess.run(cmd, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"Blender worker failed with exit code {res.returncode}")

    # Load texture alpha metadata produced by Blender worker
    alpha_meta_path = stage_dir / "tex_alpha_meta.json"
    alpha_meta = json.loads(alpha_meta_path.read_text(encoding="utf-8")) if alpha_meta_path.exists() else {}

    # Write slim UE import manifest (strip heavy geometry/track lists)
    ue_jobs = []
    for r in rig_jobs:
        # Collect unique material slots in order
        mat_slots = []
        seen_slot_keys = set()
        for sm in r["meshes"]:
            for m in sm["resolved_mats"]:
                t_stem = m["tex_stem"]
                slot_name = f"M_{t_stem}"
                if slot_name not in seen_slot_keys:
                    seen_slot_keys.add(slot_name)
                    png_p = m["png_path"] if (m["png_path"] and os.path.isfile(m["png_path"])) else None
                    is_masked = bool(alpha_meta.get(t_stem, False) or (m["flags"] & 0x1))
                    mat_slots.append({
                        "slot_name": slot_name,
                        "tex_stem": t_stem,
                        "png_path": png_p,
                        "masked": is_masked,
                    })
        ue_jobs.append({
            "chf_stem_lo": r["chf_stem_lo"],
            "chf_stem": r["chf_stem"],
            "is_npc": r["is_npc"],
            "rebake_existing": r.get("rebake_existing", False),
            "asset_prefix": r["asset_prefix"],
            "ue_base_dir": r["ue_base_dir"],
            "ue_skel_dir": r["ue_skel_dir"],
            "rigged_asset_path": r["rigged_asset_path"],
            "skm_fbx": r["skm_fbx"],
            "mat_slots": mat_slots,
            "anim_fbxs": [
                {"asset_name": a["asset_name"], "fbx_path": a["fbx_path"], "loop": a["loop"]}
                for a in r["anim_fbxs"] if os.path.isfile(a["fbx_path"])
            ],
        })

    manifest = {
        "ue_jobs": ue_jobs,
        "skipped_static": skipped_static,
        "skipped_missing": skipped_missing,
    }
    (stage_dir / "ue_crows_manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(f"[CrowStage OK] Ready for UE import: Stems={len(ue_jobs)} Anims={sum(len(u['anim_fbxs']) for u in ue_jobs)}")
    return manifest


# ---------------------------------------------------------------------------
# Blender 5.2.2 LTS Worker
# ---------------------------------------------------------------------------

def run_blender_worker(job_path: str) -> None:
    import bpy
    import mathutils

    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import bake_phase_c_assets as bpa

    job = json.loads(Path(job_path).read_text(encoding="utf-8"))
    stage_dir = Path(job_path).parent

    # 1. Convert DDS/TGA/BMP -> RGBA PNG and detect meaningful cutout alpha
    alpha_meta: dict[str, bool] = {}
    for tc in job["tex_converts"]:
        src, dst, stem = tc["src"], tc["png_path"], tc["stem"]
        try:
            img = bpy.data.images.load(src, check_existing=False)
            if not img.has_data:
                _ = img.pixels[0]
            # Sample alpha channel (stride 16 pixels for speed)
            has_cutout = False
            if img.channels >= 4 and len(img.pixels) >= 4:
                alphas = list(img.pixels[3::max(4, (len(img.pixels) // 4096) * 4)])
                if alphas:
                    lo_a = min(alphas)
                    hi_a = max(alphas)
                    if lo_a < 0.25 and hi_a > 0.75:
                        has_cutout = True
            alpha_meta[stem] = has_cutout
            img.filepath_raw = dst
            img.file_format = "PNG"
            if bpy.context.scene.render.image_settings:
                bpy.context.scene.render.image_settings.file_format = "PNG"
                bpy.context.scene.render.image_settings.color_mode = "RGBA"
            img.save()
            bpy.data.images.remove(img)
        except Exception as e:
            print(f"[CrowTexWarn] {src}: {e}")
    (stage_dir / "tex_alpha_meta.json").write_text(json.dumps(alpha_meta), encoding="utf-8")

    # 2. Export SkeletalMesh + AnimSequence FBXs per Crow/NPC
    for r in job["rig_jobs"]:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        scene = bpy.context.scene
        scene.unit_settings.system = "METRIC"
        scene.unit_settings.scale_length = 0.01
        scene.render.fps = 30
        scene.render.fps_base = 1.0

        sc = r["scale_cm"]
        zs = r["z_shift_cm"]
        frames = r["frames"]

        def dx_to_bl(pos_dx, q_xyzw_dx, scl_dx=(1.0, 1.0, 1.0), apply_z_shift=False):
            px, py, pz = pos_dx
            qx, qy, qz, qw = q_xyzw_dx
            t = mathutils.Vector((sc * px, sc * pz, sc * py + (zs if apply_z_shift else 0.0)))
            q = mathutils.Quaternion((qw, -qx, -qz, -qy)).normalized()
            s = mathutils.Vector(scl_dx)
            return t, q, s

        rest_locals: list[mathutils.Matrix] = []
        worlds: list[mathutils.Matrix] = []
        for idx, f in enumerate(frames):
            if f["mat"]:
                p_dx, q_dx, s_dx = bpa._mat4_to_trs_dx(f["mat"])
                t, q, s = dx_to_bl(p_dx, q_dx, s_dx, apply_z_shift=(f["parent_index"] < 0))
            else:
                t = mathutils.Vector((0.0, 0.0, zs if f["parent_index"] < 0 else 0.0))
                q = mathutils.Quaternion((1.0, 0.0, 0.0, 0.0))
                s = mathutils.Vector((1.0, 1.0, 1.0))
            loc_m = mathutils.Matrix.Translation(t) @ q.to_matrix().to_4x4() @ mathutils.Matrix.Diagonal((s.x, s.y, s.z, 1.0))
            w_m = loc_m if f["parent_index"] < 0 else worlds[f["parent_index"]] @ loc_m
            rest_locals.append(loc_m)
            worlds.append(w_m)

        arm_data = bpy.data.armatures.new(f"{r['asset_prefix']}_Arm")
        arm_obj = bpy.data.objects.new(r["asset_prefix"], arm_data)
        scene.collection.objects.link(arm_obj)
        bpy.context.view_layer.objects.active = arm_obj
        bpy.ops.object.mode_set(mode="EDIT")

        ebs = {}
        for idx, f in enumerate(frames):
            eb = arm_data.edit_bones.new(f["name"])
            head = worlds[idx].to_translation()
            rot3 = worlds[idx].to_3x3().normalized()
            eb.head = head
            eb.tail = head + (rot3 @ mathutils.Vector((0.0, 1.0, 0.0))) * 5.0
            eb.align_roll(rot3 @ mathutils.Vector((0.0, 0.0, 1.0)))
            ebs[idx] = eb
        for idx, f in enumerate(frames):
            if f["parent_index"] >= 0 and f["parent_index"] in ebs:
                ebs[idx].parent = ebs[f["parent_index"]]
            ebs[idx].use_connect = False
        bpy.ops.object.mode_set(mode="OBJECT")

        # Build combined Mesh object
        all_verts: list[tuple[float, float, float]] = []
        all_faces: list[tuple[int, ...]] = []
        all_uvs: list[tuple[float, float]] = []
        all_face_mat_idxs: list[int] = []
        mat_slot_map: dict[str, int] = {}
        bone_vert_weights: dict[str, list[tuple[int, float]]] = {}

        mesh_data = bpy.data.meshes.new(f"{r['asset_prefix']}_MeshData")
        for sm in r["meshes"]:
            v_off = len(all_verts)
            for vx, vy, vz in sm["verts"]:
                all_verts.append((sc * vx, sc * vz, sc * vy + zs))
            all_uvs.extend(sm["uvs"])

            local_to_global_mat: dict[int, int] = {}
            for li, rm in enumerate(sm["resolved_mats"]):
                slot_name = f"M_{rm['tex_stem']}"
                if slot_name not in mat_slot_map:
                    mat_slot_map[slot_name] = len(mesh_data.materials)
                    bmat = bpy.data.materials.new(name=slot_name)
                    mesh_data.materials.append(bmat)
                local_to_global_mat[li] = mat_slot_map[slot_name]

            for fi, fverts in enumerate(sm["faces"]):
                if len(fverts) < 3:
                    continue
                lmat = sm["face_mats"][fi] if fi < len(sm["face_mats"]) else 0
                gmat = local_to_global_mat.get(lmat, 0)
                flip_w = sm.get("flip_winding", True)
                # Fan triangulate + flip winding for DX -> Blender handedness (auto-cancels for mirrored rigid frames)
                v0 = fverts[0] + v_off
                for k in range(1, len(fverts) - 1):
                    v1 = fverts[k] + v_off
                    v2 = fverts[k + 1] + v_off
                    if len({v0, v1, v2}) == 3:
                        all_faces.append((v0, v2, v1) if flip_w else (v0, v1, v2))
                        all_face_mat_idxs.append(gmat)

            for bname, vw_list in sm["weights"].items():
                dst_l = bone_vert_weights.setdefault(bname, [])
                for vi, wgt in vw_list:
                    dst_l.append((vi + v_off, wgt))

        mesh_data.from_pydata(all_verts, [], all_faces)
        mesh_data.validate(verbose=False)
        for pi, poly in enumerate(mesh_data.polygons):
            if pi < len(all_face_mat_idxs):
                poly.material_index = all_face_mat_idxs[pi]
            poly.use_smooth = True

        uv_layer = mesh_data.uv_layers.new(name="UVMap")
        for poly in mesh_data.polygons:
            for li in poly.loop_indices:
                vi = mesh_data.loops[li].vertex_index
                if vi < len(all_uvs):
                    uv_layer.data[li].uv = all_uvs[vi]

        mesh_obj = bpy.data.objects.new(f"{r['asset_prefix']}_Mesh", mesh_data)
        scene.collection.objects.link(mesh_obj)

        for bname, vw_list in bone_vert_weights.items():
            if bname in arm_data.bones:
                vg = mesh_obj.vertex_groups.new(name=bname)
                for vi, wgt in vw_list:
                    if wgt > 1e-5:
                        vg.add([vi], wgt, "ADD")

        mesh_obj.parent = arm_obj
        mod = mesh_obj.modifiers.new(name="Armature", type="ARMATURE")
        mod.object = arm_obj

        # Export SkeletalMesh FBX (no animation)
        bpy.ops.object.select_all(action="DESELECT")
        arm_obj.select_set(True)
        mesh_obj.select_set(True)
        bpy.context.view_layer.objects.active = arm_obj
        bpy.ops.export_scene.fbx(
            filepath=r["skm_fbx"],
            use_selection=True,
            object_types={"ARMATURE", "MESH"},
            mesh_smooth_type="FACE",
            global_scale=1.0,
            apply_unit_scale=True,
            apply_scale_options="FBX_SCALE_NONE",
            axis_forward="-Y",
            axis_up="Z",
            add_leaf_bones=False,
            bake_anim=False,
        )

        # Export Animation FBXs (ARMATURE only)
        name_to_idx = {f["name"]: idx for idx, f in enumerate(frames)}
        for a in r["anim_fbxs"]:
            tracks = a["tracks"]
            if not tracks:
                continue
            bpy.ops.object.mode_set(mode="POSE")
            action = bpy.data.actions.new(a["asset_name"])
            if not arm_obj.animation_data:
                arm_obj.animation_data_create()
            arm_obj.animation_data.action = action

            if "_rest_pose_idle" in tracks:
                num_frames = 2
                scene.frame_start = 1
                scene.frame_end = 2
                for pb in arm_obj.pose.bones.values():
                    pb.rotation_mode = "QUATERNION"
                    pb.location = (0.0, 0.0, 0.0)
                    pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
                    pb.scale = (1.0, 1.0, 1.0)
                if frames and frames[0]["name"] in arm_obj.pose.bones:
                    pb0 = arm_obj.pose.bones[frames[0]["name"]]
                    for fr in (1, 2):
                        pb0.keyframe_insert(data_path="location", frame=fr)
                        pb0.keyframe_insert(data_path="rotation_quaternion", frame=fr)
                        pb0.keyframe_insert(data_path="scale", frame=fr)
            else:
                max_tick = max((k[0] for kl in tracks.values() for k in kl), default=0)
                num_frames = max(1, int(round(max_tick / 160.0)) + 1)
                scene.frame_start = 1
                scene.frame_end = num_frames

                for pb in arm_obj.pose.bones.values():
                    pb.rotation_mode = "QUATERNION"
                    pb.location = (0.0, 0.0, 0.0)
                    pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
                    pb.scale = (1.0, 1.0, 1.0)

                for bname, klist in tracks.items():
                    if bname not in arm_obj.pose.bones or bname == "Bip01_Footsteps":
                        continue
                    pb = arm_obj.pose.bones[bname]
                    bidx = name_to_idx[bname]
                    is_root = (frames[bidx]["parent_index"] < 0)
                    rest_inv = rest_locals[bidx].inverted()

                    for tm, pos_dx, q_dx, scl_dx in klist:
                        fr = max(1, int(round(tm / 160.0)) + 1)
                        t_bl, q_bl, s_bl = dx_to_bl(pos_dx, q_dx, scl_dx, apply_z_shift=is_root)
                        tgt = (
                            mathutils.Matrix.Translation(t_bl)
                            @ q_bl.to_matrix().to_4x4()
                            @ mathutils.Matrix.Diagonal((s_bl.x, s_bl.y, s_bl.z, 1.0))
                        )
                        dt, dq, ds = (rest_inv @ tgt).decompose()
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
                filepath=a["fbx_path"],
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
# UE5 Python Import Phase
# ---------------------------------------------------------------------------

def ue_import_all() -> None:
    import unreal

    root = project_root()
    stage_dir = root / "Saved" / "StagePhaseF" / "Crows"
    manifest_path = stage_dir / "ue_crows_manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    eal = unreal.EditorAssetLibrary
    mel = unreal.MaterialEditingLibrary

    m_opaque = unreal.load_asset("/Game/RanChars/M_RanChar_Skel.M_RanChar_Skel")
    m_masked = unreal.load_asset("/Game/RanChars/M_RanChar_Skel_Masked.M_RanChar_Skel_Masked")
    if not m_opaque or not m_masked:
        raise RuntimeError("Missing M_RanChar_Skel or M_RanChar_Skel_Masked master material!")
    mi_factory = unreal.MaterialInstanceConstantFactoryNew()

    imported_stems: dict[str, str] = {}
    skm_ok = 0
    anim_ok = 0
    mi_ok = 0

    only_missing_skm = os.environ.get("CROW_ONLY_MISSING_SKM") == "1"
    for item in manifest["ue_jobs"]:
        if only_missing_skm and (
            eal.does_asset_exist(item["rigged_asset_path"])
            or item["chf_stem_lo"] in ("pet_dinosaur", "pet_leopard")
        ):
            skm_ok += 1
            continue

        # 1. Import SkeletalMesh FBX
        dest_skel_dir = item["ue_skel_dir"]
        full_skel_obj = None
        if item.get("rebake_existing"):
            ar = unreal.AssetRegistryHelpers.get_asset_registry()
            skel_pkg = f"{item['ue_skel_dir']}/{item['asset_prefix']}_Skeleton"
            skel_obj = f"{skel_pkg}.{item['asset_prefix']}_Skeleton"
            old_skel = unreal.load_asset(skel_obj) if eal.does_asset_exist(skel_obj) else None
            if old_skel:
                try:
                    old_skel.set_skeleton_preview_mesh(None)
                    eal.save_asset(skel_obj, only_if_is_dirty=False)
                except Exception:
                    pass
            # Delete local PhysicsAsset, local AnimSequences, and old SKM in dependency order
            for suffix_del in ("_PhysicsAsset", "Idle", "Walk", "Talk", "Attack", "Skill", "Die", ""):
                del_obj = f"{item['ue_skel_dir']}/{item['asset_prefix']}{suffix_del}.{item['asset_prefix']}{suffix_del}"
                if eal.does_asset_exist(del_obj):
                    eal.delete_asset(del_obj)
            # Check if _Skeleton still has external referencers (e.g. CrowAnims/*)
            refs = ar.get_referencers(skel_pkg, unreal.AssetRegistryDependencyOptions()) or []
            ext_refs = [
                str(r) for r in refs
                if not str(r).startswith(item["ue_skel_dir"] + "/")
            ]
            if ext_refs or eal.does_asset_exist(f"{item['ue_skel_dir']}/Full/{item['asset_prefix']}_Skeleton.{item['asset_prefix']}_Skeleton"):
                # Preserve shared _Skeleton for CrowAnims; keep full-bone _Skeleton in /Full and bind SKM in ue_skel_dir to it
                full_dir = f"{item['ue_skel_dir']}/Full"
                full_skel_obj = f"{full_dir}/{item['asset_prefix']}_Skeleton.{item['asset_prefix']}_Skeleton"
                if not eal.does_asset_exist(full_skel_obj):
                    full_ui = unreal.FbxImportUI()
                    full_ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
                    full_ui.import_mesh = True
                    full_ui.import_as_skeletal = True
                    full_ui.import_animations = False
                    full_ui.import_materials = False
                    full_ui.import_textures = False
                    if full_ui.skeletal_mesh_import_data:
                        if hasattr(full_ui.skeletal_mesh_import_data, "import_morph_targets"):
                            full_ui.skeletal_mesh_import_data.import_morph_targets = False
                        if hasattr(full_ui.skeletal_mesh_import_data, "update_skeleton_reference_pose"):
                            full_ui.skeletal_mesh_import_data.update_skeleton_reference_pose = True
                    ft = unreal.AssetImportTask()
                    ft.filename = item["skm_fbx"]
                    ft.destination_path = full_dir
                    ft.destination_name = item["asset_prefix"]
                    ft.replace_existing = True
                    ft.automated = True
                    ft.save = True
                    ft.options = full_ui
                    asset_tools.import_asset_tasks([ft])
                    f_skel = unreal.load_asset(full_skel_obj) if eal.does_asset_exist(full_skel_obj) else None
                    if f_skel:
                        try:
                            f_skel.set_skeleton_preview_mesh(None)
                            eal.save_asset(full_skel_obj, only_if_is_dirty=False)
                        except Exception:
                            pass
                    full_skm_obj = f"{full_dir}/{item['asset_prefix']}.{item['asset_prefix']}"
                    if eal.does_asset_exist(full_skm_obj):
                        eal.delete_asset(full_skm_obj)
            else:
                if eal.does_asset_exist(skel_obj):
                    eal.delete_asset(skel_obj)

        ui = unreal.FbxImportUI()
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
        ui.import_mesh = True
        ui.import_as_skeletal = True
        ui.import_animations = False
        ui.import_materials = False
        ui.import_textures = False
        if full_skel_obj and eal.does_asset_exist(full_skel_obj):
            ui.skeleton = unreal.load_asset(full_skel_obj)
        if ui.skeletal_mesh_import_data:
            if hasattr(ui.skeletal_mesh_import_data, "import_morph_targets"):
                ui.skeletal_mesh_import_data.import_morph_targets = False
            if hasattr(ui.skeletal_mesh_import_data, "update_skeleton_reference_pose"):
                ui.skeletal_mesh_import_data.update_skeleton_reference_pose = True

        task = unreal.AssetImportTask()
        task.filename = item["skm_fbx"]
        task.destination_path = dest_skel_dir
        task.destination_name = item["asset_prefix"]
        task.replace_existing = True
        task.automated = True
        task.save = True
        task.options = ui
        asset_tools.import_asset_tasks([task])

        skm = unreal.load_asset(item["rigged_asset_path"])
        if not skm:
            print(f"[CrowUEWarn] Failed SKM import for {item['asset_prefix']}")
            continue

        # 2. Import textures + create MaterialInstanceConstants (from M_RanChar_Skel / _Masked)
        slot_mis: dict[str, object] = {}
        for ms in item["mat_slots"]:
            tex = None
            if ms["png_path"]:
                t_name = f"T_{ms['tex_stem']}"
                t_obj = f"{item['ue_base_dir']}/{t_name}.{t_name}"
                t_existed = eal.does_asset_exist(t_obj)
                if not t_existed:
                    tt = unreal.AssetImportTask()
                    tt.filename = ms["png_path"]
                    tt.destination_path = item["ue_base_dir"]
                    tt.destination_name = t_name
                    tt.replace_existing = True
                    tt.automated = True
                    tt.save = True
                    asset_tools.import_asset_tasks([tt])
                    tex = unreal.load_asset(t_obj)
                    if tex:
                        tex.set_editor_property("srgb", True)
                        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
                        eal.save_asset(t_obj, only_if_is_dirty=False)
                else:
                    tex = unreal.load_asset(t_obj)

            mi_name = f"MI_Rig_{ms['tex_stem']}"
            mi_obj = f"{item['ue_base_dir']}/{mi_name}.{mi_name}"
            mi_existed = eal.does_asset_exist(mi_obj)
            mi = unreal.load_asset(mi_obj)
            if not mi:
                mi = asset_tools.create_asset(mi_name, item["ue_base_dir"], unreal.MaterialInstanceConstant, mi_factory)
                if mi:
                    parent_mat = m_masked if ms["masked"] else m_opaque
                    mi.set_editor_property("parent", parent_mat)
                    if tex:
                        mel.set_material_instance_texture_parameter_value(mi, "BaseColorTex", tex)
                    eal.save_asset(mi_obj, only_if_is_dirty=False)
            elif not mi_existed:
                eal.save_asset(mi_obj, only_if_is_dirty=False)
            if mi:
                slot_mis[ms["slot_name"]] = mi
                mi_ok += 1

        # Bind MaterialInstanceConstants onto SkeletalMesh slots
        mats_prop = list(skm.materials)
        changed = False
        for idx, smat in enumerate(mats_prop):
            sname = str(smat.material_slot_name)
            # Exact or prefix match
            mi_match = slot_mis.get(sname)
            if not mi_match and idx < len(item["mat_slots"]):
                mi_match = slot_mis.get(item["mat_slots"][idx]["slot_name"])
            if mi_match:
                smat.material_interface = mi_match
                changed = True
        if changed:
            skm.materials = mats_prop
        eal.save_asset(item["rigged_asset_path"], only_if_is_dirty=False)

        skel = skm.skeleton
        if skel:
            eal.save_asset(skel.get_path_name(), only_if_is_dirty=False)
        phys = skm.physics_asset
        if phys:
            eal.save_asset(phys.get_path_name(), only_if_is_dirty=False)

        # 3. Import AnimSequences onto skel
        for a in item["anim_fbxs"]:
            aui = unreal.FbxImportUI()
            aui.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
            aui.import_mesh = False
            aui.import_animations = True
            aui.import_materials = False
            aui.import_textures = False
            aui.skeleton = skel
            if aui.anim_sequence_import_data:
                if hasattr(aui.anim_sequence_import_data, "use_default_sample_rate"):
                    aui.anim_sequence_import_data.use_default_sample_rate = False
                if hasattr(aui.anim_sequence_import_data, "custom_sample_rate"):
                    aui.anim_sequence_import_data.custom_sample_rate = 30

            atask = unreal.AssetImportTask()
            atask.filename = a["fbx_path"]
            atask.destination_path = item["ue_skel_dir"]
            atask.destination_name = a["asset_name"]
            atask.replace_existing = True
            atask.automated = True
            atask.save = True
            atask.options = aui
            asset_tools.import_asset_tasks([atask])

            a_obj = f"{item['ue_skel_dir']}/{a['asset_name']}.{a['asset_name']}"
            if eal.does_asset_exist(a_obj):
                eal.save_asset(a_obj, only_if_is_dirty=False)
                anim_ok += 1

        imported_stems[item["chf_stem_lo"]] = item["rigged_asset_path"]
        skm_ok += 1

    # 4. Update CrowChfMap.tsv preserving all existing mapped rows AND 5th column SkeletonStem
    tsv_path = root / "Content" / "RanData" / "CrowChfMap.tsv"
    with open(tsv_path, "r", encoding="utf-8") as f:
        reader = csv.DictReader(f, delimiter="\t")
        fieldnames = list(reader.fieldnames or ["Key", "ChfStem", "AssetName", "RiggedAssetPath", "SkeletonStem"])
        rows = list(reader)
    if "SkeletonStem" not in fieldnames:
        fieldnames.append("SkeletonStem")

    updated_rows = 0
    for r in rows:
        if not (r.get("RiggedAssetPath") or "").strip():
            lo = r["ChfStem"].strip().lower()
            if lo in imported_stems:
                r["RiggedAssetPath"] = imported_stems[lo]
                updated_rows += 1

    if updated_rows > 0:
        tmp_tsv = tsv_path.with_suffix(".tsv.tmp")
        with open(tmp_tsv, "w", encoding="utf-8", newline="") as f:
            w = csv.writer(f, delimiter="\t", lineterminator="\n")
            w.writerow(fieldnames)
            for r in rows:
                w.writerow([r.get(col, "") for col in fieldnames])
        os.replace(tmp_tsv, tsv_path)

    total_mapped = sum(1 for r in rows if (r.get("RiggedAssetPath") or "").strip())
    static_rows = sum(
        1 for r in rows
        if not (r.get("RiggedAssetPath") or "").strip()
        and (r["ChfStem"].strip().lower() in STATIC_PROP_EXACT or r["ChfStem"].strip().lower().startswith(STATIC_PROP_PREFIXES))
    )
    missing_rows = sum(
        1 for r in rows
        if not (r.get("RiggedAssetPath") or "").strip()
        and r["ChfStem"].strip().lower() in MISSING_FROM_SLIM_CLIENT
    )
    print(
        f"[CrowUEImport OK] SKMs={skm_ok}/{len(manifest['ue_jobs'])} MIs={mi_ok} Anims={anim_ok} "
        f"NewlyMappedRows={updated_rows} TotalRigged={total_mapped}/{len(rows)} "
        f"StaticProp={static_rows} MissingFromSlimClient={missing_rows}"
    )


def main() -> int:
    if "--blender-worker" in sys.argv:
        idx = sys.argv.index("--blender-worker")
        run_blender_worker(sys.argv[idx + 1])
        return 0

    if "unreal" in sys.modules or "--ue-import" in sys.argv:
        ue_import_all()
        return 0

    parser = argparse.ArgumentParser(description="UEZEST Phase C Remaining Crows & NPCs Rigging Pipeline")
    parser.add_argument("--client-dir", default=DEFAULT_CLIENT_DIR)
    parser.add_argument("--key-dir", default=DEFAULT_KEY_DIR)
    parser.add_argument("--blender", default=DEFAULT_BLENDER)
    parser.add_argument("--ue-editor", default=DEFAULT_UE_CMD)
    parser.add_argument("--limit", type=int, default=0)
    parser.add_argument("--stems", default="")
    parser.add_argument("--rebake-crowmxf", action="store_true", help="Re-bake affected SKM_CrowMxf_* assets in-place with rigid weapon bone binding & full skeleton")
    parser.add_argument("--rebake-all-crowmxf", action="store_true", help="With --rebake-crowmxf, re-bake all 204 SKM_CrowMxf_* assets instead of only detected broken ones")
    parser.add_argument("--stage-only", action="store_true")
    parser.add_argument("--keep-staging", action="store_true")
    args = parser.parse_args()

    stage_all(args)
    if args.stage_only:
        return 0

    root = project_root()
    uproj = root / "UEZEST.uproject"
    subprocess.run(["powershell", "-NoProfile", "-Command", "Stop-Process -Name 'UnrealEditor*' -Force -ErrorAction SilentlyContinue"], check=False)
    ue_cmd = [
        args.ue_editor,
        uproj.as_posix(),
        "-nullrhi", "-nosplash", "-unattended", "-nop4",
        f"-ExecutePythonScript={Path(__file__).resolve().as_posix()}",
    ]
    print("[CrowUEImport] Launching UnrealEditor-Cmd.exe...")
    res = subprocess.run(ue_cmd, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"UnrealEditor-Cmd.exe failed with exit code {res.returncode}")

    if not args.keep_staging:
        shutil.rmtree(root / "Saved" / "StagePhaseF" / "Crows", ignore_errors=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
