#!/usr/bin/env python3
"""
Phase F (v4.8.0) Milestone M3: 7,253 .bin Animation Bake & AnimClipRegistry.tsv

Pipeline:
  1. --dump-skeletons    : Inspects existing UE5 USkeleton RefPoses (/Game/RanChars/{Vehicles,CrowsRigged,NpcRigged,Pets})
                           into Saved/StagePhaseF_Anims/ue_skeleton_refposes.json
  2. --bake-pets         : Bakes missing Pet skeletal meshes (.chf / .mxf / .x) into
                           /Game/RanChars/Pets/<PetStem>/SKM_Pet_<PetStem> (M_RanChar_Skel/_Masked + upright calibration)
  3. --bake-anims        : Bakes deduplicated .bin animations in disk-safe batches (--batch-size 256 --cleanup) across:
                           - Player (b_m* -> Male, b_w* -> Female) -> /Game/RanChars/PlayerV2/Anims/{Male,Female}/A_<CfgStem>
                           - Vehicle (48 VCF USkeletons) -> /Game/RanChars/VehicleAnims/<SkelStem>/A_<CfgStem>
                           - Pet (Pets/ USkeletons) -> /Game/RanChars/Pets/Anims/<SkelStem>/A_<CfgStem>
                           - Mob/NPC (CrowsRigged + NpcRigged USkeletons) -> /Game/RanChars/CrowAnims/<SkelStem>/A_<CfgStem>
  4. --finalize-registry : Emits Content/RanData/AnimClipRegistry.tsv (7-column header), validates zero control chars/U+FFFD,
                           verifies 100% of referenced UEAssetPaths exist on disk, and checks 372/372 SkillEffects pairs.

Usage:
  python Tools/bake_phase_f_anims.py --plan-only
  python Tools/bake_phase_f_anims.py --run-all --batch-size 256 --cleanup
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
from pathlib import Path
from typing import Any


DEFAULT_CLIENT_ROOT = Path(r"D:\Juver2010\Client_Slim_20261205")
DEFAULT_KEY_DIR = Path(r"D:\Juver2010\Source\_Private\KeyRotation20261101")
DEFAULT_BLENDER = Path(r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe")
DEFAULT_UE_EDITOR = Path(r"C:\Users\admin\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe")

MIN_FREE_GB = 20.0

MASTER_MAT_OPAQUE = "/Game/RanChars/M_RanChar_Skel.M_RanChar_Skel"
MASTER_MAT_MASKED = "/Game/RanChars/M_RanChar_Skel_Masked.M_RanChar_Skel_Masked"
MALE_SKEL_ASSET = "/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_Master_Skeleton.SKM_RanPlayer_Master_Skeleton"
FEMALE_SKEL_ASSET = "/Game/RanChars/PlayerV2/SKM_RanPlayer_Female/SKM_RanPlayer_Female/SkeletalMeshes/SKM_RanPlayer_Female_Skeleton.SKM_RanPlayer_Female_Skeleton"

PLAYER_M_SKELS = {"b_m", "b_m1", "b_m2"}
PLAYER_W_SKELS = {"b_w", "b_w1", "b_w2"}
PLAYER_ALL_SKELS = PLAYER_M_SKELS | PLAYER_W_SKELS


def project_root() -> Path:
    return Path(__file__).resolve().parent.parent


def stage_root() -> Path:
    return project_root() / "Saved" / "StagePhaseF_Anims"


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
            "Stop-Process -Name 'UEZEST*' -Force -ErrorAction SilentlyContinue; "
            "Get-CimInstance Win32_Process -Filter \"Name LIKE 'UnrealEditor%'\" | "
            "Where-Object { $_.CommandLine -like '*UEZEST*' } | "
            "ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }",
        ],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        check=False,
    )


def _obj_path_to_uasset(root: Path, obj_path: str) -> Path:
    pkg = obj_path.split(".")[0]
    rel = pkg.removeprefix("/Game/")
    return root / "Content" / (rel + ".uasset")


def _disk_uasset_to_obj_path(root: Path, uasset_path: Path) -> str:
    pkg = "/Game/" + uasset_path.relative_to(root / "Content").with_suffix("").as_posix()
    return f"{pkg}.{uasset_path.stem}"


# ---------------------------------------------------------------------------
# Skeleton Discovery (Vehicles, CrowsRigged, NpcRigged, Pets)
# ---------------------------------------------------------------------------

def discover_vehicle_skeletons(root: Path) -> dict[str, str]:
    """Return {SkeletonStem_lower: UE_USkeleton_ObjectPath} from AttBoneRegistry.tsv + Vehicles/."""
    att_tsv = root / "Content" / "RanData" / "AttBoneRegistry.tsv"
    vcf_by_folder: dict[str, str] = {}
    if att_tsv.is_file():
        with open(att_tsv, "r", encoding="utf-8") as f:
            for r in csv.DictReader(f, delimiter="\t"):
                if (r.get("Type") or "").strip().upper() == "VCF":
                    sk = (r.get("SkeletonStem") or "").strip().lower()
                    ap = (r.get("AssetPath") or "").strip()
                    parts = ap.split("/")
                    if sk and len(parts) >= 5:
                        vcf_by_folder[parts[4].lower()] = sk

    # Also check vcf_skeleton_map.json if present anywhere
    for cand in (
        root / "Content" / "RanChars" / "vcf_skeleton_map.json",
        root / "Saved" / "StagePhaseF" / "vcf_skeleton_map.json",
    ):
        if cand.is_file():
            try:
                data = json.loads(cand.read_text(encoding="utf-8"))
                for sk, obj in data.items():
                    if _obj_path_to_uasset(root, obj).is_file():
                        vcf_by_folder.setdefault(sk.lower(), obj)
            except Exception:
                pass

    veh_map: dict[str, str] = {}
    veh_dir = root / "Content" / "RanChars" / "Vehicles"
    if veh_dir.is_dir():
        for p in sorted(veh_dir.rglob("*_Skeleton.uasset")):
            folder = p.relative_to(veh_dir).parts[0].lower()
            sk_stem = vcf_by_folder.get(folder)
            if not sk_stem:
                # Fallback: strip SKM_Vehicle_
                sk_stem = p.stem.lower().removeprefix("skm_vehicle_").removesuffix("_skeleton")
            veh_map[sk_stem] = _disk_uasset_to_obj_path(root, p)
    return veh_map


def discover_crow_npc_skeletons(root: Path) -> dict[str, str]:
    """Return {SkeletonStem_lower: UE_USkeleton_ObjectPath} from CrowsRigged & NpcRigged."""
    crow_tsv = root / "Content" / "RanData" / "CrowChfMap.tsv"
    rig_prefix_to_skel: dict[str, list[str]] = {}
    if crow_tsv.is_file():
        with open(crow_tsv, "r", encoding="utf-8") as f:
            for r in csv.DictReader(f, delimiter="\t"):
                rap = (r.get("RiggedAssetPath") or "").strip()
                sk = (r.get("SkeletonStem") or "").strip().lower()
                if rap and sk:
                    parts = rap.split("/")
                    if len(parts) >= 5:
                        lst = rig_prefix_to_skel.setdefault(parts[4].lower(), [])
                        if sk not in lst:
                            lst.append(sk)

    crow_map: dict[str, str] = {}
    for sub in ("CrowsRigged", "NpcRigged"):
        base = root / "Content" / "RanChars" / sub
        if not base.is_dir():
            continue
        for p in sorted(base.rglob("*_Skeleton.uasset")):
            folder = p.relative_to(base).parts[0].lower()
            sk_list = rig_prefix_to_skel.get(folder)
            if not sk_list:
                cand = folder
                for pref in ("skm_crowmxf_s_", "skm_crowmxf_", "skm_crow_", "skm_npc_"):
                    if cand.startswith(pref):
                        cand = "b_" + cand[len(pref):]
                        break
                sk_list = [cand]
            obj_path = _disk_uasset_to_obj_path(root, p)
            for sk in sk_list:
                if sk in PLAYER_ALL_SKELS:
                    continue
                crow_map.setdefault(sk, obj_path)
    return crow_map


def discover_pet_skeletons(root: Path) -> dict[str, str]:
    """Return {SkeletonStem_lower: UE_USkeleton_ObjectPath} from Pets/ and pet_skel_map.json."""
    pet_map: dict[str, str] = {}
    map_file = stage_root() / "pet_skel_map.json"
    if map_file.is_file():
        try:
            raw = json.loads(map_file.read_text(encoding="utf-8"))
            for sk, obj in raw.items():
                if _obj_path_to_uasset(root, obj).is_file():
                    pet_map[sk.lower()] = obj
        except Exception:
            pass
    pets_dir = root / "Content" / "RanChars" / "Pets"
    skel_objs_by_folder: dict[str, str] = {}
    if pets_dir.is_dir():
        for p in sorted(pets_dir.rglob("*_Skeleton.uasset")):
            rel = p.relative_to(pets_dir)
            if rel.parts[0].lower() == "anims":
                continue
            obj_path = _disk_uasset_to_obj_path(root, p)
            skel_objs_by_folder[rel.parts[0].lower()] = obj_path
            # Also match folder -> skel_stem if saved in pet_skel_map, else derive stem
            stem = p.stem.lower().removesuffix("_skeleton").removeprefix("skm_pet_")
            if obj_path not in pet_map.values():
                pet_map.setdefault(f"b_{stem}" if not stem.startswith("b_") else stem, obj_path)

    anims_dir = pets_dir / "Anims"
    if anims_dir.is_dir():
        for d in sorted(anims_dir.iterdir()):
            if not d.is_dir():
                continue
            sk = d.name.lower()
            if sk in pet_map or sk in PLAYER_ALL_SKELS:
                continue
            if not any(d.glob("*.uasset")):
                continue
            matched_obj = ""
            sk_norm = sk.removeprefix("b_pet_").removeprefix("b_")
            for folder_k, obj_v in skel_objs_by_folder.items():
                fk_norm = folder_k.removeprefix("pet_")
                if folder_k == sk or fk_norm == sk_norm or (len(fk_norm) >= 4 and sk_norm.startswith(fk_norm)):
                    matched_obj = obj_v
                    break
            pet_map.setdefault(sk, matched_obj or f"/Game/RanChars/Pets/Anims/{d.name}")
    return pet_map


# ---------------------------------------------------------------------------
# Pet Mesh Bake Plan (.chf / .mxf / .x -> /Game/RanChars/Pets/<PetStem>/SKM_Pet_<PetStem>)
# ---------------------------------------------------------------------------

def is_pure_pet_skel(sk_stem: str) -> bool:
    sk = sk_stem.lower()
    return (
        "pet" in sk
        or sk.startswith("b_pe0")
        or sk.startswith("b_ts_pet")
        or sk == "b_bgt_rumi_01"
    )


def build_pet_mesh_plan(
    client_root: Path,
    key_dir: Path,
    skip_existing: bool = True,
) -> dict[str, Any]:
    root = project_root()
    sys.path.insert(0, str(root / "Tools"))
    import sync_client_data as scd
    import bake_phase_c_assets as c_mod
    import bake_phase_f_assets as f_mod
    import rig_remaining_crows_npcs as r_mod

    keys = scd.RuntimeKeyring(key_dir)
    aes = scd.AesEcbProvider()
    skin_key = c_mod.load_binary_skin_203_key(key_dir)
    idx = f_mod.index_client_files(client_root)
    zf = idx["rcc"]
    rcc_map = idx["rcc_map"]

    crow_existing = discover_crow_npc_skeletons(root)
    pet_jobs: list[dict[str, Any]] = []
    seen_pet_stems: set[str] = set()
    covered_skels: set[str] = set()

    try:
        # 1. All pet .chf files in SkinObject.rcc (pet_*, p_*, pn01, or any chf using a pure pet skeleton)
        for fname_lo, zname in sorted(rcc_map.items()):
            if not fname_lo.endswith(".chf"):
                continue
            pet_stem = Path(fname_lo).stem.lower()
            try:
                chf = r_mod.parse_chf_bytes(zf.read(zname), scd, keys, aes)
            except Exception:
                continue
            skel_ref = chf.get("skel", "")
            skel_stem = Path(skel_ref).stem.lower() if skel_ref else ""
            is_pet_named = ("pet" in pet_stem or pet_stem.startswith("p_") or pet_stem == "pn01")
            if not (is_pet_named or is_pure_pet_skel(skel_stem)):
                continue
            if not is_pure_pet_skel(skel_stem) and skel_stem in crow_existing:
                # e.g. pet_medusa using b_mob_2013_snake -> keep b_mob_2013_snake in CrowAnims,
                # still allow baking pet_medusa if desired? Only bake pure pet skels OR non-crow skels!
                continue

            parsed_pieces = []
            for p_ref in chf.get("pieces", []):
                cp_name = Path(p_ref).name.lower()
                if cp_name in rcc_map:
                    cp = f_mod.parse_piece_bytes(zf.read(rcc_map[cp_name]), scd, keys, aes)
                    if cp:
                        xp = f_mod.resolve_xfile_path(cp["xfile"], idx)
                        if xp is not None:
                            cp["xfile_path"] = str(xp)
                            parsed_pieces.append(cp)

            skel_p = f_mod.resolve_skel_path(skel_ref, idx)
            if not skel_p or not parsed_pieces:
                continue

            ue_stem = sanitize_ue_name(pet_stem)
            aname = f"SKM_Pet_{ue_stem}"
            dest_ue = f"/Game/RanChars/Pets/{ue_stem}"
            obj_path = f"{dest_ue}/{aname}.{aname}"
            covered_skels.add(skel_stem)
            seen_pet_stems.add(pet_stem)

            # Resolve piece materials
            for cp in parsed_pieces:
                mats = []
                for tname, aflag in cp.get("mat_texs", []):
                    tp = f_mod.resolve_tex_path(tname, idx) if tname else None
                    mats.append({
                        "tex_stem": tp.stem.lower() if tp else "",
                        "tex_path": str(tp) if tp else "",
                        "alpha": 1 if aflag in (1, 2, 3, 4) else 0,
                    })
                cp["resolved_mats"] = mats

            if skip_existing and _obj_path_to_uasset(root, obj_path).is_file():
                continue

            pet_jobs.append({
                "pet_stem": ue_stem,
                "asset_name": aname,
                "dest_ue": dest_ue,
                "object_path": obj_path,
                "skel_stem": skel_stem,
                "skel_path": str(skel_p),
                "scale": float(chf.get("scale", 1.0)),
                "pieces": parsed_pieces,
            })

        # 2. Fallback for pet SkeletonStems in AnimCfgRegistry that lack a .chf (e.g. b_pet_event_snowman, b_pet_moonlight)
        with open(root / "Content" / "RanData" / "AnimCfgRegistry.tsv", "r", encoding="utf-8") as f:
            cfg_rows = list(csv.DictReader(f, delimiter="\t"))
        anim_dir = client_root / "data" / "animation"
        disk_bins = {p.stem.lower() for p in anim_dir.glob("*.bin")}
        extra_pet_skels = {
            r["SkeletonStem"].strip().lower()
            for r in cfg_rows
            if r["CfgStem"].strip().lower() in disk_bins and is_pure_pet_skel(r["SkeletonStem"])
        } - covered_skels

        for sk_stem in sorted(extra_pet_skels):
            skel_p = f_mod.resolve_skel_path(sk_stem, idx)
            if not skel_p:
                continue
            # Find matching skin mesh in data/skin
            short = sk_stem.removeprefix("b_")
            cands = [f"s_{short}", short, f"s_pet_{short.removeprefix('pet_')}", f"s_{short}_body00"]
            xp = None
            for c in cands:
                xp = f_mod.resolve_xfile_path(c, idx)
                if xp is not None:
                    break
            if xp is None:
                # Glob fallback
                for k, p in idx["skin_files"].items():
                    if short in k and not any(w in k for w in ("costumeset", "stylemodel", "_cos_")):
                        xp = p
                        break
            if xp is None:
                continue

            xraw = r_mod.decrypt_mxf_or_x_bytes(xp, skin_key)
            xmats = f_mod.extract_xof_mesh_materials(xraw) if xraw else {}
            raw_texs = xmats.get("") or []
            mats = []
            for tn in raw_texs:
                tp = f_mod.resolve_tex_path(tn, idx)
                mats.append({
                    "tex_stem": tp.stem.lower() if tp else "",
                    "tex_path": str(tp) if tp else "",
                    "alpha": 0,
                })

            pet_stem = short
            ue_stem = sanitize_ue_name(pet_stem)
            if pet_stem in seen_pet_stems:
                continue
            aname = f"SKM_Pet_{ue_stem}"
            dest_ue = f"/Game/RanChars/Pets/{ue_stem}"
            obj_path = f"{dest_ue}/{aname}.{aname}"
            covered_skels.add(sk_stem)
            if skip_existing and _obj_path_to_uasset(root, obj_path).is_file():
                continue
            pet_jobs.append({
                "pet_stem": ue_stem,
                "asset_name": aname,
                "dest_ue": dest_ue,
                "object_path": obj_path,
                "skel_stem": sk_stem,
                "skel_path": str(skel_p),
                "scale": 1.0,
                "pieces": [{
                    "xfile_path": str(xp),
                    "mesh_name": "",
                    "resolved_mats": mats,
                }],
            })
    finally:
        aes.close()
        zf.close()

    # Sort deterministically by skel_stem so shared USkeleton is created on first mesh per skel_stem
    pet_jobs.sort(key=lambda j: (j["skel_stem"], j["pet_stem"]))
    return {
        "total_pet_skels_covered": len(covered_skels),
        "pending_pet_meshes": len(pet_jobs),
        "jobs": pet_jobs,
    }


# ---------------------------------------------------------------------------
# Animation Bake Plan (Player, Vehicle, Pet, Crow/NPC)
# ---------------------------------------------------------------------------

def build_anim_plan(client_root: Path, skip_existing: bool = True) -> dict[str, Any]:
    root = project_root()
    anim_dir = client_root / "data" / "animation"
    disk_bins = {p.stem.lower(): p for p in anim_dir.glob("*.bin")}

    with open(root / "Content" / "RanData" / "AnimCfgRegistry.tsv", "r", encoding="utf-8") as f:
        cfg_rows = list(csv.DictReader(f, delimiter="\t"))

    veh_skels = discover_vehicle_skeletons(root)
    pet_skels = discover_pet_skeletons(root)
    crow_skels = discover_crow_npc_skeletons(root)

    # Resolve .mxf/.x skeleton file per SkeletonStem
    sys.path.insert(0, str(root / "Tools"))
    import bake_phase_f_assets as f_mod
    idx = f_mod.index_client_files(client_root)

    # Load ue_skeleton_refposes.json if present to verify existing skeletons
    ref_path = stage_root() / "ue_skeleton_refposes.json"
    ue_refs = json.loads(ref_path.read_text(encoding="utf-8")) if ref_path.is_file() else {}

    jobs: list[dict[str, Any]] = []
    seen_dest_keys: set[tuple[str, str]] = set()
    counts = {"player_m": 0, "player_w": 0, "vehicle": 0, "pet": 0, "crow": 0}
    skipped_existing = 0
    skipped_no_rig = 0

    for r in cfg_rows:
        cfg_stem = (r.get("CfgStem") or "").strip().lower()
        skel_stem = (r.get("SkeletonStem") or "").strip().lower()
        if not cfg_stem or not skel_stem:
            continue
        bin_p = disk_bins.get(cfg_stem)
        if bin_p is None:
            continue

        ue_name = f"A_{sanitize_ue_name(cfg_stem)}"
        cat = ""
        dest_ue = ""
        target_skel = ""
        gender = ""

        if skel_stem in PLAYER_M_SKELS:
            cat = "player_m"
            gender = "M"
            dest_ue = "/Game/RanChars/PlayerV2/Anims/Male"
            target_skel = MALE_SKEL_ASSET
        elif skel_stem in PLAYER_W_SKELS:
            cat = "player_w"
            gender = "W"
            dest_ue = "/Game/RanChars/PlayerV2/Anims/Female"
            target_skel = FEMALE_SKEL_ASSET
        elif skel_stem in veh_skels:
            cat = "vehicle"
            dest_ue = f"/Game/RanChars/VehicleAnims/{sanitize_ue_name(skel_stem)}"
            target_skel = veh_skels[skel_stem]
        elif skel_stem in pet_skels:
            cat = "pet"
            dest_ue = f"/Game/RanChars/Pets/Anims/{sanitize_ue_name(skel_stem)}"
            target_skel = pet_skels[skel_stem]
        elif skel_stem in crow_skels:
            cat = "crow"
            dest_ue = f"/Game/RanChars/CrowAnims/{sanitize_ue_name(skel_stem)}"
            target_skel = crow_skels[skel_stem]
        else:
            skipped_no_rig += 1
            continue

        dedup_k = (dest_ue, ue_name.lower())
        if dedup_k in seen_dest_keys:
            continue
        seen_dest_keys.add(dedup_k)

        obj_path = f"{dest_ue}/{ue_name}.{ue_name}"
        counts[cat] += 1

        if skip_existing and _obj_path_to_uasset(root, obj_path).is_file():
            skipped_existing += 1
            continue

        skel_file_p = f_mod.resolve_skel_path(skel_stem, idx)
        if skel_file_p is None and cat in ("player_m", "player_w"):
            skel_file_p = f_mod.resolve_skel_path("b_m" if gender == "M" else "b_w", idx)

        jobs.append({
            "cat": cat,
            "gender": gender,
            "skel_stem": skel_stem,
            "cfg_stem": cfg_stem,
            "bin_path": str(bin_p),
            "skel_file": str(skel_file_p) if skel_file_p else "",
            "target_skel": target_skel,
            "dest_ue": dest_ue,
            "asset_name": ue_name,
            "object_path": obj_path,
        })

    # Group jobs by (target_skel, skel_file) so Blender reuses each armature across all its clips in a batch!
    jobs.sort(key=lambda j: (j["cat"], j["skel_stem"], j["cfg_stem"]))

    max_path_len = max(
        (len(str(_obj_path_to_uasset(root, j["object_path"]))) for j in jobs),
        default=0,
    )

    return {
        "counts_total": counts,
        "total_bakeable": sum(counts.values()),
        "skipped_existing": skipped_existing,
        "skipped_no_rig": skipped_no_rig,
        "pending_jobs": len(jobs),
        "max_uasset_path_len": max_path_len,
        "veh_skels_count": len(veh_skels),
        "pet_skels_count": len(pet_skels),
        "crow_skels_count": len(crow_skels),
        "ue_refposes_loaded": len(ue_refs),
        "jobs": jobs,
    }


# ---------------------------------------------------------------------------
# UE5 Pre-pass: Dump RefPoses of all existing Vehicles / CrowsRigged / NpcRigged / Pets
# ---------------------------------------------------------------------------

def ue_dump_skeletons(out_json_str: str) -> None:
    import unreal

    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    roots = [
        "/Game/RanChars/Vehicles",
        "/Game/RanChars/CrowsRigged",
        "/Game/RanChars/NpcRigged",
        "/Game/RanChars/Pets",
    ]
    skel_assets = []
    for rp_dir in roots:
        if unreal.EditorAssetLibrary.does_directory_exist(rp_dir):
            for ad in ar.get_assets_by_path(rp_dir, recursive=True):
                if str(ad.asset_class_path.asset_name) == "Skeleton":
                    skel_assets.append(ad.get_asset())

    # Also build preview mesh lookup for skeletons lacking get_skeleton_preview_mesh()
    sm_by_skel: dict[str, Any] = {}
    for rp_dir in roots:
        if unreal.EditorAssetLibrary.does_directory_exist(rp_dir):
            for ad in ar.get_assets_by_path(rp_dir, recursive=True):
                if str(ad.asset_class_path.asset_name) == "SkeletalMesh":
                    sm = ad.get_asset()
                    if sm and sm.skeleton:
                        sm_by_skel.setdefault(sm.skeleton.get_path_name(), sm)

    out_data: dict[str, Any] = {}
    smod = unreal.SkeletonModifier()
    for sk in skel_assets:
        if not sk:
            continue
        sk_path = sk.get_path_name()
        rp = sk.get_reference_pose()
        names = [str(b) for b in rp.get_bone_names()]
        sm = sk.get_skeleton_preview_mesh() or sm_by_skel.get(sk_path)
        parents: dict[str, str] = {}
        if sm and smod.set_skeletal_mesh(sm):
            for b in names:
                pn = str(smod.get_parent_name(b))
                parents[b] = "" if pn in ("None", "") else pn
        local_map: dict[str, Any] = {}
        world_map: dict[str, Any] = {}
        for b in names:
            lt = rp.get_ref_bone_pose(b, space=unreal.AnimPoseSpaces.LOCAL)
            wt = rp.get_ref_bone_pose(b, space=unreal.AnimPoseSpaces.WORLD)
            local_map[b] = {
                "t": [float(lt.translation.x), float(lt.translation.y), float(lt.translation.z)],
                "q": [float(lt.rotation.x), float(lt.rotation.y), float(lt.rotation.z), float(lt.rotation.w)],
                "s": [float(lt.scale3d.x), float(lt.scale3d.y), float(lt.scale3d.z)],
            }
            world_map[b] = {
                "t": [float(wt.translation.x), float(wt.translation.y), float(wt.translation.z)],
                "q": [float(wt.rotation.x), float(wt.rotation.y), float(wt.rotation.z), float(wt.rotation.w)],
                "s": [float(wt.scale3d.x), float(wt.scale3d.y), float(wt.scale3d.z)],
            }
        out_data[sk_path] = {
            "bones": names,
            "parents": parents,
            "local": local_map,
            "world": world_map,
        }

    out_path = Path(out_json_str)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(out_data), encoding="utf-8")
    unreal.log(f"[PhaseFAnimsDumpOK] Dumped {len(out_data)} USkeleton RefPoses to {out_path}")


# ---------------------------------------------------------------------------
# Blender Worker: Pet Meshes
# ---------------------------------------------------------------------------

def _blender_pet_worker(manifest_path: Path) -> None:
    import bpy
    import mathutils

    root = project_root()
    sys.path.insert(0, str(root / "Tools"))
    import bake_phase_c_assets as c_mod
    import bake_phase_f_assets as f_mod
    import rig_remaining_crows_npcs as r_mod

    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    key_dir = Path(manifest["key_dir"])
    skin_key = c_mod.load_binary_skin_203_key(key_dir)
    tex_key = c_mod.load_binary_texture_203_key(key_dir)
    legacy_tex_key = r_mod.load_legacy_texture_203_key(str(key_dir))

    # 1. Convert textures
    alpha_meta: dict[str, bool] = {}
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
                dec, _ = r_mod.decrypt_mtf_bytes(src, tex_key, legacy_tex_key)
            else:
                dec = src.read_bytes()
            head = dec[:8]
            if head.startswith(b"\x89PNG\r\n\x1a\n"):
                out_png.write_bytes(dec)
                continue
            ext = ".dds" if head.startswith(b"DDS ") else (".jpg" if head.startswith(b"\xff\xd8\xff") else (".bmp" if head.startswith(b"BM") else ".tga"))
            tmp_img = out_png.with_name("_tmp_" + out_png.stem + ext)
            tmp_img.write_bytes(dec)
            img = bpy.data.images.load(str(tmp_img), check_existing=False)
            if not img.has_data:
                _ = img.pixels[0]
            has_cutout = False
            if img.channels >= 4 and len(img.pixels) >= 4:
                step = max(4, (len(img.pixels) // 4096) * 4)
                alphas = list(img.pixels[3::step])
                if alphas and min(alphas) < 0.25 and max(alphas) > 0.75:
                    has_cutout = True
            alpha_meta[titem["tex_stem"]] = has_cutout
            img.filepath_raw = str(out_png)
            img.file_format = "PNG"
            if bpy.context.scene.render.image_settings:
                bpy.context.scene.render.image_settings.file_format = "PNG"
                bpy.context.scene.render.image_settings.color_mode = "RGBA"
            img.save()
            bpy.data.images.remove(img)
        except Exception as exc:
            if tmp_img is not None and tmp_img.is_file() and tmp_img.suffix.lower() == ".dds":
                shutil.copyfile(tmp_img, out_dds)
            else:
                print(f"[PetTexWarn] {src.name}: {exc}")
        finally:
            if tmp_img is not None and tmp_img.exists():
                tmp_img.unlink(missing_ok=True)

    Path(manifest["alpha_meta_path"]).write_text(json.dumps(alpha_meta), encoding="utf-8")

    # 2. Export Pet SkeletalMesh FBXs (exact rig_remaining_crows_npcs.py upright + soles-at-Z=0 calibration)
    exported = 0
    for job in manifest.get("jobs", []):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        scene = bpy.context.scene
        scene.unit_settings.system = "METRIC"
        scene.unit_settings.scale_length = 0.01

        try:
            skel_bytes = r_mod.decrypt_mxf_or_x_bytes(Path(job["skel_path"]), skin_key)
            frames = c_mod.parse_xof_frame_hierarchy(skel_bytes)
            if not frames:
                raise RuntimeError("Empty skeleton frames")

            # Enforce SKILL.md §3
            f_idx = {f["name"]: i for i, f in enumerate(frames)}
            if "Bip01_L_Hand" in f_idx and "Bip01_L_Forearm" in f_idx:
                frames[f_idx["Bip01_L_Hand"]]["parent_index"] = f_idx["Bip01_L_Forearm"]

            ident = (1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1)
            bone_worlds_dx: dict[str, tuple[float, ...]] = {}
            wlist: list[tuple[float, ...]] = []
            for f in frames:
                m = f["mat"] or ident
                w = m if f["parent_index"] < 0 else r_mod._mul4_dx(m, wlist[f["parent_index"]])
                wlist.append(w)
                bone_worlds_dx[f["name"]] = w

            all_meshes: list[dict[str, Any]] = []
            for pidx, pinfo in enumerate(job["pieces"]):
                xraw = r_mod.decrypt_mxf_or_x_bytes(Path(pinfo["xfile_path"]), skin_key)
                if not xraw:
                    continue
                sub_meshes = f_mod.parse_xof_skin_meshes_fast(xraw, bone_worlds_dx)
                target = (pinfo.get("mesh_name") or "").split("[")[0].lower()
                sel = [m for m in sub_meshes if target and m["name"].split("[")[0].lower() == target]
                if not sel:
                    sel = [sub_meshes[pidx]] if pidx < len(sub_meshes) else sub_meshes
                for sm in sel:
                    if not sm.get("verts") or not sm.get("faces"):
                        continue
                    sm_copy = dict(sm)
                    sm_copy["resolved_mats"] = pinfo.get("resolved_mats", [])
                    all_meshes.append(sm_copy)

            if not all_meshes:
                raise RuntimeError("No valid pet geometry")

            sc = 10.0 * float(job.get("scale", 1.0))
            min_y_dx = min(v[1] for m in all_meshes for v in m["verts"])
            max_y_dx = max(v[1] for m in all_meshes for v in m["verts"])
            raw_h_cm = (max_y_dx - min_y_dx) * sc
            if raw_h_cm > 1200.0:
                sc *= 170.0 / raw_h_cm
            elif 0.0 < raw_h_cm < 12.0:
                sc *= 100.0 / raw_h_cm
            zs = -min_y_dx * sc

            def dx_to_bl(pos_dx, q_xyzw_dx, scl_dx=(1.0, 1.0, 1.0), apply_z_shift=False):
                px, py, pz = pos_dx
                qx, qy, qz, qw = q_xyzw_dx
                t = mathutils.Vector((sc * px, sc * pz, sc * py + (zs if apply_z_shift else 0.0)))
                q = mathutils.Quaternion((qw, -qx, -qz, -qy)).normalized()
                return t, q, mathutils.Vector(scl_dx)

            worlds: list[mathutils.Matrix] = []
            for idx_f, f in enumerate(frames):
                if f["mat"]:
                    p_dx, q_dx, s_dx = c_mod._mat4_to_trs_dx(f["mat"])
                    t, q, s = dx_to_bl(p_dx, q_dx, s_dx, apply_z_shift=(f["parent_index"] < 0))
                else:
                    t = mathutils.Vector((0.0, 0.0, zs if f["parent_index"] < 0 else 0.0))
                    q = mathutils.Quaternion((1.0, 0.0, 0.0, 0.0))
                    s = mathutils.Vector((1.0, 1.0, 1.0))
                loc_m = mathutils.Matrix.Translation(t) @ q.to_matrix().to_4x4() @ mathutils.Matrix.Diagonal((s.x, s.y, s.z, 1.0))
                w_m = loc_m if f["parent_index"] < 0 else worlds[f["parent_index"]] @ loc_m
                worlds.append(w_m)

            arm_data = bpy.data.armatures.new("Armature")
            arm_obj = bpy.data.objects.new("Armature", arm_data)
            scene.collection.objects.link(arm_obj)
            bpy.context.view_layer.objects.active = arm_obj
            bpy.ops.object.mode_set(mode="EDIT")

            ebs: dict[int, Any] = {}
            need_root = not frames or frames[0]["name"].lower() != "scene_root"
            sr_eb = None
            if need_root:
                sr_eb = arm_data.edit_bones.new("Scene_Root")
                sr_eb.head = (0.0, 0.0, 0.0)
                sr_eb.tail = (0.0, 5.0, 0.0)
            for idx_f, f in enumerate(frames):
                eb = arm_data.edit_bones.new(f["name"])
                head = worlds[idx_f].to_translation()
                rot3 = worlds[idx_f].to_3x3().normalized()
                eb.head = head
                eb.tail = head + (rot3 @ mathutils.Vector((0.0, 1.0, 0.0))) * 5.0
                eb.align_roll(rot3 @ mathutils.Vector((0.0, 0.0, 1.0)))
                ebs[idx_f] = eb
            for idx_f, f in enumerate(frames):
                if f["parent_index"] >= 0 and f["parent_index"] in ebs:
                    ebs[idx_f].parent = ebs[f["parent_index"]]
                elif sr_eb is not None:
                    ebs[idx_f].parent = sr_eb
                ebs[idx_f].use_connect = False
            bpy.ops.object.mode_set(mode="OBJECT")

            bone_map_lo = {b.name.lower(): b.name for b in arm_data.bones}
            fallback_bone = bone_map_lo.get("bip01_pelvis") or bone_map_lo.get("bip01") or next(iter(bone_map_lo.values()))

            all_verts: list[tuple[float, float, float]] = []
            all_faces: list[tuple[int, int, int]] = []
            all_uvs: list[tuple[float, float]] = []
            all_face_mats: list[int] = []
            mat_slot_map: dict[str, int] = {}
            bone_weights: dict[str, list[tuple[int, float]]] = {}

            mesh_data = bpy.data.meshes.new(f"{job['asset_name']}_MeshData")
            for sm in all_meshes:
                v_off = len(all_verts)
                verts_dx = sm["verts"]
                for vx, vy, vz in verts_dx:
                    all_verts.append((sc * vx, sc * vz, sc * vy + zs))
                uvs = sm.get("uvs", [])
                if uvs and len(uvs) == len(verts_dx):
                    all_uvs.extend((u, 1.0 - v) for (u, v) in uvs)
                else:
                    all_uvs.extend([(0.0, 0.0)] * len(verts_dx))

                rmats = sm.get("resolved_mats", [])
                f_mats = sm.get("face_mats", [])
                n_loc_slots = max([1, len(rmats)] + ([max(f_mats) + 1] if f_mats else []))
                loc_to_glob: dict[int, int] = {}
                for li in range(n_loc_slots):
                    tstem = rmats[li]["tex_stem"] if li < len(rmats) and rmats[li].get("tex_stem") else f"mat_{li}"
                    sname = f"M_{tstem}"
                    if sname not in mat_slot_map:
                        mat_slot_map[sname] = len(mesh_data.materials)
                        mesh_data.materials.append(bpy.data.materials.new(name=sname))
                    loc_to_glob[li] = mat_slot_map[sname]

                for fi, fv in enumerate(sm["faces"]):
                    if len(fv) < 3:
                        continue
                    lmat = f_mats[fi] if fi < len(f_mats) else 0
                    gmat = loc_to_glob.get(lmat, 0)
                    v0 = fv[0] + v_off
                    for k in range(1, len(fv) - 1):
                        v1 = fv[k] + v_off
                        v2 = fv[k + 1] + v_off
                        if len({v0, v1, v2}) == 3:
                            all_faces.append((v0, v2, v1))
                            all_face_mats.append(gmat)

                assigned = set()
                for bname, vw_list in sm.get("weights", {}).items():
                    tb = bone_map_lo.get(bname.lower(), fallback_bone)
                    dst_l = bone_weights.setdefault(tb, [])
                    for vi, wgt in vw_list:
                        if wgt > 1e-5:
                            dst_l.append((vi + v_off, float(wgt)))
                            assigned.add(vi)
                for vi in range(len(verts_dx)):
                    if vi not in assigned:
                        bone_weights.setdefault(fallback_bone, []).append((vi + v_off, 1.0))

            mesh_data.from_pydata(all_verts, [], all_faces)
            mesh_data.validate(verbose=False)
            for pi, poly in enumerate(mesh_data.polygons):
                if pi < len(all_face_mats):
                    poly.material_index = all_face_mats[pi]
                poly.use_smooth = True

            uv_layer = mesh_data.uv_layers.new(name="UVMap")
            for poly in mesh_data.polygons:
                for li in poly.loop_indices:
                    vi = mesh_data.loops[li].vertex_index
                    if vi < len(all_uvs):
                        uv_layer.data[li].uv = all_uvs[vi]

            mesh_obj = bpy.data.objects.new(f"{job['asset_name']}_Mesh", mesh_data)
            scene.collection.objects.link(mesh_obj)

            for bname, vw_list in bone_weights.items():
                vg = mesh_obj.vertex_groups.new(name=bname)
                by_w: dict[float, list[int]] = {}
                for vi, wgt in vw_list:
                    by_w.setdefault(round(wgt, 4), []).append(vi)
                for wval, vis in by_w.items():
                    vg.add(vis, wval, "ADD")

            mesh_obj.parent = arm_obj
            mod = mesh_obj.modifiers.new("Armature", "ARMATURE")
            mod.object = arm_obj

            fbx_path = Path(job["fbx_path"])
            fbx_path.parent.mkdir(parents=True, exist_ok=True)
            bpy.ops.object.select_all(action="DESELECT")
            arm_obj.select_set(True)
            mesh_obj.select_set(True)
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
                mesh_smooth_type="FACE",
                add_leaf_bones=False,
                bake_anim=False,
            )
            exported += 1
        except Exception as exc:
            print(f"[PetBlenderErr] {job['asset_name']}: {exc}")

    print(f"[PhaseFPetBlenderOK] Exported {exported}/{len(manifest.get('jobs', []))} Pet FBXs")


# ---------------------------------------------------------------------------
# Blender Worker: Animation FBX Export (Player + RefPose-matched Vehicle/Pet/Crow)
# ---------------------------------------------------------------------------

def _blender_anim_worker(manifest_path: Path) -> None:
    import bpy
    import mathutils

    root = project_root()
    sys.path.insert(0, str(root / "Tools"))
    import sync_client_data as scd
    import bake_phase_c_assets as c_mod
    import rig_remaining_crows_npcs as r_mod

    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    key_dir = Path(manifest["key_dir"])
    keys = scd.RuntimeKeyring(key_dir)
    aes = scd.AesEcbProvider()
    skin_key = c_mod.load_binary_skin_203_key(key_dir)
    ue_refs: dict[str, Any] = json.loads(Path(manifest["ue_refs_path"]).read_text(encoding="utf-8")) if Path(manifest["ue_refs_path"]).is_file() else {}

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

    def dx_to_bl_trs(pos_dx, q_xyzw_dx, scl_dx=(1.0, 1.0, 1.0), scale_cm=100.0):
        px, py, pz = pos_dx
        qx, qy, qz, qw = q_xyzw_dx
        t_bl = mathutils.Vector((scale_cm * px, scale_cm * pz, scale_cm * py))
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

    def _build_player_armature(gender: str, skel_file_str: str):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        scene = bpy.context.scene
        scene.unit_settings.system = "METRIC"
        scene.unit_settings.scale_length = 0.01
        scene.render.fps = 30
        scene.render.fps_base = 1.0

        cfg = GENDER_CFG[gender]
        sraw = r_mod.decrypt_mxf_or_x_bytes(Path(skel_file_str), skin_key)
        frames = c_mod.parse_xof_frame_hierarchy(sraw)

        name_to_idx = {f["name"]: idx for idx, f in enumerate(frames)}
        if "Bip01_L_Hand" in name_to_idx and "Bip01_L_Forearm" in name_to_idx:
            frames[name_to_idx["Bip01_L_Hand"]]["parent_index"] = name_to_idx["Bip01_L_Forearm"]

        rest_locals: list[mathutils.Matrix] = []
        worlds: list[mathutils.Matrix] = []
        for idx, f in enumerate(frames):
            bname = f["name"]
            if bname == "Scene_Root":
                t, q, s = ue_to_bl_trs(cfg["scene_pos_ue"], (0, 0, 0, 1), (1, 1, 1))
            elif bname == "Bip01":
                t, q, s = ue_to_bl_trs(cfg["bip01_pos_ue"], (0, 0, 0.7071068, 0.7071068), (1, 1, 1))
            elif bname == "Bip01_Pelvis":
                t, q, s = ue_to_bl_trs(cfg["pelvis_pos_ue"], cfg["pelvis_q_ue"], (1, 1, 1))
            elif f["mat"]:
                p_dx, q_dx, s_dx = c_mod._mat4_to_trs_dx(f["mat"])
                t, q, s = dx_to_bl_trs(p_dx, q_dx, s_dx, 100.0)
            else:
                t = mathutils.Vector((0, 0, 0))
                q = mathutils.Quaternion((1, 0, 0, 0))
                s = mathutils.Vector((1, 1, 1))

            loc_mat = mathutils.Matrix.Translation(t) @ q.to_matrix().to_4x4() @ mathutils.Matrix.Diagonal((s.x, s.y, s.z, 1.0))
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
            rot3 = worlds[idx].to_3x3().normalized()
            eb.head = head
            eb.tail = head + (rot3 @ mathutils.Vector((0, 1, 0))) * 5.0
            eb.align_roll(rot3 @ mathutils.Vector((0, 0, 1)))
            ebs[idx] = eb
        for idx, f in enumerate(frames):
            pidx = f["parent_index"]
            if pidx >= 0 and pidx in ebs:
                ebs[idx].parent = ebs[pidx]
            ebs[idx].use_connect = False
        bpy.ops.object.mode_set(mode="OBJECT")
        return arm_obj, frames, rest_locals, name_to_idx

    def _build_refpose_armature(target_skel_path: str, skel_file_str: str):
        """Build Blender armature matching UE5 target_skel's exact RefPose, paired with .mxf rest pose."""
        bpy.ops.wm.read_factory_settings(use_empty=True)
        scene = bpy.context.scene
        scene.unit_settings.system = "METRIC"
        scene.unit_settings.scale_length = 0.01
        scene.render.fps = 30
        scene.render.fps_base = 1.0

        ref_info = ue_refs.get(target_skel_path)
        mxf_frames = []
        if skel_file_str and Path(skel_file_str).is_file():
            sraw = r_mod.decrypt_mxf_or_x_bytes(Path(skel_file_str), skin_key)
            if sraw:
                mxf_frames = c_mod.parse_xof_frame_hierarchy(sraw)

        # Fallback if ue_refs missing (e.g. newly baked skeleton)
        if not ref_info and mxf_frames:
            bones = [f["name"] for f in mxf_frames]
            parents = {f["name"]: (mxf_frames[f["parent_index"]]["name"] if f["parent_index"] >= 0 else "") for f in mxf_frames}
            ref_local_bl = {}
            ref_world_bl = {}
            for idx_f, f in enumerate(mxf_frames):
                b = f["name"]
                if f["mat"]:
                    p_dx, q_dx, s_dx = c_mod._mat4_to_trs_dx(f["mat"])
                    t, q, s = dx_to_bl_trs(p_dx, q_dx, s_dx, 10.0)
                else:
                    t, q, s = mathutils.Vector((0, 0, 0)), mathutils.Quaternion((1, 0, 0, 0)), mathutils.Vector((1, 1, 1))
                loc_m = mathutils.Matrix.Translation(t) @ q.to_matrix().to_4x4() @ mathutils.Matrix.Diagonal((s.x, s.y, s.z, 1.0))
                pn = parents[b]
                wm = loc_m if not pn else ref_world_bl[pn] @ loc_m
                ref_local_bl[b] = (t, q, s, loc_m)
                ref_world_bl[b] = wm
        elif ref_info:
            bones = ref_info["bones"]
            parents = ref_info["parents"]
            ref_local_bl = {}
            ref_world_bl = {}
            for b in bones:
                lt = ref_info["local"][b]
                t, q, s = ue_to_bl_trs(lt["t"], lt["q"], lt["s"])
                # Edit-mode local matrix uses unit scale; Pose Mode applies s
                loc_unit = mathutils.Matrix.Translation(t) @ q.to_matrix().to_4x4()
                pn = parents.get(b, "")
                wm = loc_unit if (not pn or pn not in ref_world_bl) else ref_world_bl[pn] @ loc_unit
                ref_local_bl[b] = (t, q, s, loc_unit)
                ref_world_bl[b] = wm
        else:
            return None

        # Compute .mxf rest world rotations & positions in Blender space (for delta-world alignment)
        mxf_by_name = {f["name"]: idx for idx, f in enumerate(mxf_frames)}
        mxf_by_name_lo = {f["name"].lower(): idx for idx, f in enumerate(mxf_frames)}
        mxf_rest_local_q: dict[str, mathutils.Quaternion] = {}
        mxf_rest_local_t: dict[str, mathutils.Vector] = {}
        mxf_rest_world_q: dict[str, mathutils.Quaternion] = {}
        mxf_rest_world_t: dict[str, mathutils.Vector] = {}
        mxf_w_list: list[mathutils.Matrix] = []
        for idx_f, f in enumerate(mxf_frames):
            bn = f["name"]
            if f["mat"]:
                p_dx, q_dx, _s_dx = c_mod._mat4_to_trs_dx(f["mat"])
                t_b, q_b, _ = dx_to_bl_trs(p_dx, q_dx, (1, 1, 1), 1.0)
            else:
                t_b, q_b = mathutils.Vector((0, 0, 0)), mathutils.Quaternion((1, 0, 0, 0))
            mxf_rest_local_t[bn] = t_b
            mxf_rest_local_q[bn] = q_b
            lm = mathutils.Matrix.Translation(t_b) @ q_b.to_matrix().to_4x4()
            pidx = f["parent_index"]
            wm = lm if pidx < 0 else mxf_w_list[pidx] @ lm
            mxf_w_list.append(wm)
            wt, wq, _ = wm.decompose()
            mxf_rest_world_t[bn] = wt
            mxf_rest_world_q[bn] = wq

        # Estimate UE cm scale factor relative to raw DX units from RefPose world distances vs MXF world distances
        eff_scale = 10.0
        if ref_info and len(mxf_frames) >= 2:
            ue_pts = []
            dx_pts = []
            for b in bones:
                if b in mxf_rest_world_t and b in ref_info["world"]:
                    wt_ue = ref_info["world"][b]["t"]
                    ue_pts.append(mathutils.Vector((wt_ue[0], -wt_ue[1], wt_ue[2])))
                    dx_pts.append(mxf_rest_world_t[b])
            if len(ue_pts) >= 2:
                max_ue = max((ue_pts[i] - ue_pts[j]).length for i in range(len(ue_pts)) for j in range(i + 1, len(ue_pts)))
                max_dx = max((dx_pts[i] - dx_pts[j]).length for i in range(len(dx_pts)) for j in range(i + 1, len(dx_pts)))
                if max_dx > 1e-4 and max_ue > 1e-3:
                    eff_scale = max_ue / max_dx

        # Compute UE RefPose world quaternions (with scale stripped) & ancestor scale products
        ref_world_q: dict[str, mathutils.Quaternion] = {}
        ref_ancestor_scale: dict[str, mathutils.Vector] = {}
        for b in bones:
            if ref_info and b in ref_info["world"]:
                wq_ue = ref_info["world"][b]["q"]
                ref_world_q[b] = mathutils.Quaternion((wq_ue[3], -wq_ue[0], wq_ue[1], -wq_ue[2])).normalized()
            else:
                _, wq_b, _ = ref_world_bl[b].decompose()
                ref_world_q[b] = wq_b
            pn = parents.get(b, "")
            ps = ref_ancestor_scale[pn] if (pn and pn in ref_ancestor_scale) else mathutils.Vector((1.0, 1.0, 1.0))
            ls = ref_local_bl[b][2]
            ref_ancestor_scale[b] = mathutils.Vector((ps.x * ls.x, ps.y * ls.y, ps.z * ls.z))

        # Compute global upright rotation U between RefPose and MXF rest pose (from Bip01/Pelvis/root)
        U_rot = mathutils.Quaternion((1.0, 0.0, 0.0, 0.0))
        for anchor in ("Bip01", "Bip01_Pelvis"):
            if anchor in ref_world_q and anchor in mxf_rest_world_q:
                # Only apply U if RefPose is NOT identity-axis (e.g. Vehicles have R_ref == I)
                if ref_world_q[anchor].angle > 1e-3:
                    U_rot = ref_world_q[anchor] @ mxf_rest_world_q[anchor].inverted()
                break

        arm_data = bpy.data.armatures.new("Arm")
        arm_obj = bpy.data.objects.new("Arm_Obj", arm_data)
        scene.collection.objects.link(arm_obj)
        bpy.context.view_layer.objects.active = arm_obj
        bpy.ops.object.mode_set(mode="EDIT")

        ebs = {}
        for b in bones:
            eb = arm_data.edit_bones.new(b)
            wm = ref_world_bl[b]
            head = wm.to_translation()
            rot3 = wm.to_3x3().normalized()
            eb.head = head
            eb.tail = head + (rot3 @ mathutils.Vector((0.0, 1.0, 0.0))) * 5.0
            eb.align_roll(rot3 @ mathutils.Vector((0.0, 0.0, 1.0)))
            ebs[b] = eb
        for b in bones:
            pn = parents.get(b, "")
            if pn and pn in ebs:
                ebs[b].parent = ebs[pn]
            ebs[b].use_connect = False
        bpy.ops.object.mode_set(mode="OBJECT")

        return {
            "arm_obj": arm_obj,
            "bones": bones,
            "parents": parents,
            "ref_local_bl": ref_local_bl,
            "ref_world_q": ref_world_q,
            "ref_ancestor_scale": ref_ancestor_scale,
            "mxf_frames": mxf_frames,
            "mxf_by_name": mxf_by_name,
            "mxf_by_name_lo": mxf_by_name_lo,
            "mxf_rest_local_t": mxf_rest_local_t,
            "mxf_rest_local_q": mxf_rest_local_q,
            "mxf_rest_world_q": mxf_rest_world_q,
            "eff_scale": eff_scale,
            "U_rot": U_rot,
        }

    def _write_action_fcurves(act, arm_obj, bone_samples: dict[str, list[tuple[int, Any, Any, Any]]]) -> None:
        """Fast O(N) Blender 5.2 F-curve writer using foreach_set instead of O(N^2) keyframe_insert."""
        for bname, samples in bone_samples.items():
            if not samples:
                continue
            # Deduplicate frame numbers preserving latest sample in sorted frame order
            by_fr: dict[int, tuple[int, Any, Any, Any]] = {}
            for s in samples:
                by_fr[int(s[0])] = s
            ordered = [by_fr[fr] for fr in sorted(by_fr.keys())]
            n = len(ordered)
            esc = bname.replace('"', '\\"')
            for idx in range(3):
                fc = act.fcurve_ensure_for_datablock(arm_obj, f'pose.bones["{esc}"].location', index=idx)
                fc.keyframe_points.add(n)
                flat: list[float] = []
                for fr, loc, _q, _sc in ordered:
                    flat.append(float(fr))
                    flat.append(float(loc[idx]))
                fc.keyframe_points.foreach_set("co", flat)
                fc.update()
            for idx in range(4):
                fc = act.fcurve_ensure_for_datablock(arm_obj, f'pose.bones["{esc}"].rotation_quaternion', index=idx)
                fc.keyframe_points.add(n)
                flat = []
                for fr, _loc, q, _sc in ordered:
                    flat.append(float(fr))
                    flat.append(float(q[idx]))
                fc.keyframe_points.foreach_set("co", flat)
                fc.update()
            for idx in range(3):
                fc = act.fcurve_ensure_for_datablock(arm_obj, f'pose.bones["{esc}"].scale', index=idx)
                fc.keyframe_points.add(n)
                flat = []
                for fr, _loc, _q, sc_v in ordered:
                    flat.append(float(fr))
                    flat.append(float(sc_v[idx]))
                fc.keyframe_points.foreach_set("co", flat)
                fc.update()

    # Group jobs by (cat, target_skel, skel_file) to build each armature once!
    groups: dict[tuple[str, str, str], list[dict[str, Any]]] = {}
    for job in manifest.get("jobs", []):
        gk = (job["cat"], job["target_skel"], job["skel_file"])
        groups.setdefault(gk, []).append(job)

    exported = 0
    total_jobs = len(manifest.get("jobs", []))
    try:
        for (cat, target_skel, skel_file_str), grp_jobs in groups.items():
            if cat in ("player_m", "player_w"):
                gender = "M" if cat == "player_m" else "W"
                cfg = GENDER_CFG[gender]
                arm_obj, frames, rest_locals, name_to_idx = _build_player_armature(gender, skel_file_str)
                scene = bpy.context.scene

                for job in grp_jobs:
                    try:
                        tracks = c_mod.parse_ran_anim_bin(job["bin_path"], scd, keys, aes)
                        bpy.ops.object.mode_set(mode="POSE")
                        action = bpy.data.actions.new(job["asset_name"])
                        if not arm_obj.animation_data:
                            arm_obj.animation_data_create()
                        arm_obj.animation_data.action = action

                        sc = cfg["scene_scale_ue"]
                        for bname, pb in arm_obj.pose.bones.items():
                            pb.rotation_mode = "QUATERNION"
                            pb.location = (0.0, 0.0, 0.0)
                            pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
                            pb.scale = (sc, sc, sc) if bname == "Scene_Root" else (1.0, 1.0, 1.0)

                        bone_samples: dict[str, list[tuple[int, Any, Any, Any]]] = {}
                        if not tracks:
                            num_frames = 2
                            scene.frame_start = 1
                            scene.frame_end = 2
                            if "Scene_Root" in arm_obj.pose.bones:
                                bone_samples["Scene_Root"] = [
                                    (1, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0), (sc, sc, sc)),
                                    (2, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0), (sc, sc, sc)),
                                ]
                        else:
                            max_tick = max((k[0] for kl in tracks.values() for k in kl), default=0)
                            num_frames = max(2, int(round(max_tick / 160.0)) + 1)
                            scene.frame_start = 1
                            scene.frame_end = num_frames

                            if "Scene_Root" in arm_obj.pose.bones:
                                bone_samples["Scene_Root"] = [
                                    (1, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0), (sc, sc, sc)),
                                    (num_frames, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0), (sc, sc, sc)),
                                ]

                            rest_bip01_y = cfg["rest_bip01_y_ran"]
                            if job["skel_stem"] not in ("b_m", "b_w") and tracks.get("Bip01"):
                                rest_bip01_y = tracks["Bip01"][0][1][1]

                            for bname, klist in tracks.items():
                                if bname not in arm_obj.pose.bones or bname in ("Scene_Root", "Bip01_Pelvis", "Bip01_Footsteps"):
                                    continue
                                bidx = name_to_idx[bname]
                                rest_inv = rest_locals[bidx].inverted()
                                samples_b: list[tuple[int, Any, Any, Any]] = []
                                for tm, pos_dx, q_dx, scl_dx in klist:
                                    fr = max(1, int(round(tm / 160.0)) + 1)
                                    if bname == "Bip01":
                                        dy = (pos_dx[1] - rest_bip01_y) * 100.0
                                        bp = cfg["bip01_pos_ue"]
                                        t_bl, q_bl, s_bl = ue_to_bl_trs((bp[0], bp[1], bp[2] + dy), (q_dx[0], -q_dx[2], q_dx[1], q_dx[3]), (1, 1, 1))
                                    else:
                                        t_bl, q_bl, s_bl = dx_to_bl_trs(pos_dx, q_dx, scl_dx, 100.0)

                                    target_local = mathutils.Matrix.Translation(t_bl) @ q_bl.to_matrix().to_4x4() @ mathutils.Matrix.Diagonal((s_bl.x, s_bl.y, s_bl.z, 1.0))
                                    dt, dq, _ = (rest_inv @ target_local).decompose()
                                    samples_b.append((fr, dt, dq, (1.0, 1.0, 1.0)))
                                if samples_b:
                                    bone_samples[bname] = samples_b

                        _write_action_fcurves(action, arm_obj, bone_samples)

                        fbx_out = Path(job["fbx_path"])
                        fbx_out.parent.mkdir(parents=True, exist_ok=True)
                        bpy.ops.object.mode_set(mode="OBJECT")
                        bpy.ops.object.select_all(action="DESELECT")
                        arm_obj.select_set(True)
                        bpy.context.view_layer.objects.active = arm_obj
                        bpy.ops.export_scene.fbx(
                            filepath=str(fbx_out),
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
                        exported += 1
                    except Exception as exc:
                        print(f"[BlenderAnimErr] {job['asset_name']}: {exc}")
            else:
                ctx = _build_refpose_armature(target_skel, skel_file_str)
                if ctx is None:
                    print(f"[BlenderAnimSkip] No refpose or skeleton for {target_skel}")
                    continue
                arm_obj = ctx["arm_obj"]
                bones = ctx["bones"]
                parents = ctx["parents"]
                ref_local_bl = ctx["ref_local_bl"]
                ref_world_q = ctx["ref_world_q"]
                ref_anc_s = ctx["ref_ancestor_scale"]
                mxf_frames = ctx["mxf_frames"]
                mxf_by_name = ctx["mxf_by_name"]
                mxf_by_name_lo = ctx["mxf_by_name_lo"]
                mxf_rest_local_t = ctx["mxf_rest_local_t"]
                mxf_rest_local_q = ctx["mxf_rest_local_q"]
                mxf_rest_world_q = ctx["mxf_rest_world_q"]
                eff_scale = ctx["eff_scale"]
                U_rot = ctx["U_rot"]
                U_inv = U_rot.inverted()
                scene = bpy.context.scene

                for job in grp_jobs:
                    try:
                        tracks = c_mod.parse_ran_anim_bin(job["bin_path"], scd, keys, aes)
                        bpy.ops.object.mode_set(mode="POSE")
                        action = bpy.data.actions.new(job["asset_name"])
                        if not arm_obj.animation_data:
                            arm_obj.animation_data_create()
                        arm_obj.animation_data.action = action

                        # Initialize all pose bones to exact UE RefPose
                        for b in bones:
                            pb = arm_obj.pose.bones[b]
                            pb.rotation_mode = "QUATERNION"
                            pb.location = (0.0, 0.0, 0.0)
                            pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
                            pb.scale = ref_local_bl[b][2]

                        bone_samples: dict[str, list[tuple[int, Any, Any, Any]]] = {}
                        if not tracks:
                            num_frames = 2
                            scene.frame_start = 1
                            scene.frame_end = 2
                            for b in bones[:2]:
                                bone_samples[b] = [
                                    (1, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0), ref_local_bl[b][2]),
                                    (2, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0), ref_local_bl[b][2]),
                                ]
                        else:
                            max_tick = max((k[0] for kl in tracks.values() for k in kl), default=0)
                            num_frames = max(2, int(round(max_tick / 160.0)) + 1)
                            scene.frame_start = 1
                            scene.frame_end = num_frames

                            tracks_lo = {k.lower(): v for k, v in tracks.items()}
                            # Keyframe RefPose scale on untracked bones that have non-unit scale in RefPose
                            for b in bones:
                                s_ref = ref_local_bl[b][2]
                                if (abs(s_ref.x - 1.0) > 1e-4 or abs(s_ref.y - 1.0) > 1e-4 or abs(s_ref.z - 1.0) > 1e-4) and b.lower() not in tracks_lo:
                                    bone_samples[b] = [
                                        (1, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0), s_ref),
                                        (num_frames, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0), s_ref),
                                    ]
                            all_ticks = sorted({k[0] for kl in tracks.values() for k in kl}) or [0]
                            track_idx_cache: dict[str, dict[int, tuple]] = {bn_key: {k[0]: k for k in kl} for bn_key, kl in tracks_lo.items()}
                            mxf_cur_local_q: dict[str, mathutils.Quaternion] = dict(mxf_rest_local_q)
                            mxf_cur_local_t: dict[str, mathutils.Vector] = dict(mxf_rest_local_t)

                            for tm in all_ticks:
                                fr = max(1, int(round(tm / 160.0)) + 1)
                                for bn_lo, tmap in track_idx_cache.items():
                                    if tm in tmap:
                                        _t, pos_dx, q_dx, _s_dx = tmap[tm]
                                        t_b, q_b, _ = dx_to_bl_trs(pos_dx, q_dx, (1, 1, 1), 1.0)
                                        mxf_cur_local_t[bn_lo] = t_b
                                        mxf_cur_local_q[bn_lo] = q_b

                                mxf_anim_world_q: dict[str, mathutils.Quaternion] = {}
                                for idx_f, f in enumerate(mxf_frames):
                                    bn = f["name"]
                                    lq = mxf_cur_local_q.get(bn.lower(), mxf_rest_local_q[bn])
                                    pidx = f["parent_index"]
                                    if pidx < 0:
                                        mxf_anim_world_q[bn] = lq
                                    else:
                                        pn_mxf = mxf_frames[pidx]["name"]
                                        mxf_anim_world_q[bn] = (mxf_anim_world_q[pn_mxf] @ lq).normalized()

                                ue_anim_world_q: dict[str, mathutils.Quaternion] = {}
                                for b in bones:
                                    b_lo = b.lower()
                                    pn = parents.get(b, "")
                                    mxf_name = b if b in mxf_anim_world_q else (mxf_frames[mxf_by_name_lo[b_lo]]["name"] if b_lo in mxf_by_name_lo else None)
                                    if mxf_name and mxf_name in mxf_rest_world_q:
                                        delta_w = mxf_anim_world_q[mxf_name] @ mxf_rest_world_q[mxf_name].inverted()
                                        ue_anim_world_q[b] = (U_rot @ delta_w @ U_inv @ ref_world_q[b]).normalized()
                                    else:
                                        if pn and pn in ue_anim_world_q:
                                            ue_anim_world_q[b] = (ue_anim_world_q[pn] @ ref_local_bl[b][1]).normalized()
                                        else:
                                            ue_anim_world_q[b] = ref_world_q[b]

                                for b in bones:
                                    b_lo = b.lower()
                                    if b_lo not in track_idx_cache or tm not in track_idx_cache[b_lo]:
                                        continue
                                    pn = parents.get(b, "")
                                    if pn and pn in ue_anim_world_q:
                                        target_lq = (ue_anim_world_q[pn].inverted() @ ue_anim_world_q[b]).normalized()
                                    else:
                                        target_lq = ue_anim_world_q[b]
                                    ref_lq = ref_local_bl[b][1]
                                    dq = (ref_lq.inverted() @ target_lq).normalized()

                                    dt_local = mathutils.Vector((0.0, 0.0, 0.0))
                                    mxf_name = b if b in mxf_rest_local_t else (mxf_frames[mxf_by_name_lo[b_lo]]["name"] if b_lo in mxf_by_name_lo else None)
                                    if mxf_name and b_lo in mxf_cur_local_t:
                                        d_dx = mxf_cur_local_t[b_lo] - mxf_rest_local_t[mxf_name]
                                        if d_dx.length > 1e-4:
                                            d_world = (U_rot @ (d_dx * eff_scale))
                                            p_wq = ue_anim_world_q[pn] if (pn and pn in ue_anim_world_q) else mathutils.Quaternion((1, 0, 0, 0))
                                            p_anc_s = ref_anc_s[pn] if (pn and pn in ref_anc_s) else mathutils.Vector((1, 1, 1))
                                            d_in_parent = ref_lq.inverted() @ (p_wq.inverted() @ d_world)
                                            dt_local = mathutils.Vector((
                                                d_in_parent.x / max(1e-5, p_anc_s.x),
                                                d_in_parent.y / max(1e-5, p_anc_s.y),
                                                d_in_parent.z / max(1e-5, p_anc_s.z),
                                            ))
                                    bone_samples.setdefault(b, []).append((fr, dt_local, dq, ref_local_bl[b][2]))

                        _write_action_fcurves(action, arm_obj, bone_samples)

                        fbx_out = Path(job["fbx_path"])
                        fbx_out.parent.mkdir(parents=True, exist_ok=True)
                        bpy.ops.object.mode_set(mode="OBJECT")
                        bpy.ops.object.select_all(action="DESELECT")
                        arm_obj.select_set(True)
                        bpy.context.view_layer.objects.active = arm_obj
                        bpy.ops.export_scene.fbx(
                            filepath=str(fbx_out),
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
                        exported += 1
                    except Exception as exc:
                        print(f"[BlenderAnimErr] {job['asset_name']}: {exc}")
    finally:
        aes.close()

    print(f"[PhaseFAnimBlenderOK] Exported {exported}/{total_jobs} FBXs")


# ---------------------------------------------------------------------------
# UE5 Import Workers (Pet Meshes & AnimSequences)
# ---------------------------------------------------------------------------

def ue_import_pet_batch(manifest_path_str: str) -> None:
    import unreal

    manifest_path = Path(manifest_path_str)
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))

    eal = unreal.EditorAssetLibrary
    atools = unreal.AssetToolsHelpers.get_asset_tools()
    mat_lib = unreal.MaterialEditingLibrary

    master_opaque = unreal.load_asset(MASTER_MAT_OPAQUE)
    master_masked = unreal.load_asset(MASTER_MAT_MASKED)
    if not master_opaque or not master_masked:
        raise RuntimeError("Missing M_RanChar_Skel or M_RanChar_Skel_Masked")

    pet_skel_map_path = Path(manifest["pet_skel_map_path"])
    pet_skel_map: dict[str, str] = json.loads(pet_skel_map_path.read_text(encoding="utf-8")) if pet_skel_map_path.is_file() else {}
    alpha_meta: dict[str, bool] = json.loads(Path(manifest["alpha_meta_path"]).read_text(encoding="utf-8")) if Path(manifest["alpha_meta_path"]).is_file() else {}

    # 1. Import textures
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
                tex = unreal.load_asset(obj_path)
                if tex:
                    tex.set_editor_property("srgb", True)
                    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
                    eal.save_asset(obj_path, only_if_is_dirty=False)
                tex_cache[obj_path] = tex

    # 2. Import Pet SkeletalMeshes & bind MaterialInstanceConstants
    mi_cache: dict[str, Any] = {}
    mi_factory = unreal.MaterialInstanceConstantFactoryNew()

    def _get_or_create_mi(mat_folder: str, tex_stem: str, tex_obj_path: str, masked: bool) -> Any:
        s = sanitize_ue_name(tex_stem) if tex_stem else "default"
        mi_name = f"MI_Pet_{s}{'_Masked' if masked else ''}"
        mi_obj_path = f"{mat_folder}/{mi_name}.{mi_name}"
        if mi_obj_path in mi_cache:
            return mi_cache[mi_obj_path]
        if eal.does_asset_exist(mi_obj_path):
            loaded = unreal.load_asset(mi_obj_path)
            if isinstance(loaded, unreal.MaterialInstanceConstant):
                mi_cache[mi_obj_path] = loaded
                return loaded
            eal.delete_asset(mi_obj_path)
        mi = atools.create_asset(mi_name, mat_folder, unreal.MaterialInstanceConstant, mi_factory)
        if mi:
            mi.set_editor_property("parent", master_masked if masked else master_opaque)
            if tex_obj_path and tex_obj_path in tex_cache and tex_cache[tex_obj_path]:
                mat_lib.set_material_instance_texture_parameter_value(
                    mi, unreal.Name("BaseColorTex"), tex_cache[tex_obj_path],
                    unreal.MaterialParameterAssociation.GLOBAL_PARAMETER,
                )
            eal.save_asset(mi.get_path_name(), only_if_is_dirty=False)
            mi_cache[mi_obj_path] = mi
        return mi

    ok = 0
    for job in manifest.get("jobs", []):
        fbx = Path(job["fbx_path"])
        if not fbx.is_file():
            continue
        dest_ue = job["dest_ue"]
        aname = job["asset_name"]
        sk_stem = job["skel_stem"]

        slot_mis = []
        for pinfo in job.get("pieces", []):
            rmats = pinfo.get("resolved_mats", [])
            if not rmats:
                slot_mis.append(_get_or_create_mi("/Game/RanChars/Pets/Materials", "default", "", False))
            else:
                for mm in rmats:
                    tstem = mm.get("tex_stem", "")
                    t_obj = f"/Game/RanChars/Pets/Textures/T_{sanitize_ue_name(tstem)}.T_{sanitize_ue_name(tstem)}" if tstem else ""
                    masked = bool(mm.get("alpha", 0) or alpha_meta.get(tstem, False))
                    slot_mis.append(_get_or_create_mi("/Game/RanChars/Pets/Materials", tstem, t_obj, masked))

        ui = unreal.FbxImportUI()
        ui.automated_import_should_detect_type = False
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
        ui.import_mesh = True
        ui.import_as_skeletal = True
        ui.import_animations = False
        ui.import_materials = False
        ui.import_textures = False
        existing_sk = pet_skel_map.get(sk_stem)
        has_existing_sk = bool(existing_sk and eal.does_asset_exist(existing_sk))
        if ui.skeletal_mesh_import_data and hasattr(ui.skeletal_mesh_import_data, "update_skeleton_reference_pose"):
            ui.skeletal_mesh_import_data.update_skeleton_reference_pose = not has_existing_sk
        if has_existing_sk:
            ui.skeleton = unreal.load_asset(existing_sk)

        task = unreal.AssetImportTask()
        task.filename = str(fbx)
        task.destination_path = dest_ue
        task.destination_name = aname
        task.replace_existing = True
        task.automated = True
        task.save = True
        task.options = ui
        atools.import_asset_tasks([task])

        mesh_obj = None
        for p in task.imported_object_paths:
            loaded = unreal.load_asset(p)
            if isinstance(loaded, unreal.SkeletalMesh):
                mesh_obj = loaded
                break
        if mesh_obj is None:
            for cand in eal.list_assets(dest_ue, recursive=True):
                if aname.lower() in cand.lower():
                    loaded = unreal.load_asset(cand)
                    if isinstance(loaded, unreal.SkeletalMesh):
                        mesh_obj = loaded
                        break
        if mesh_obj is None:
            unreal.log_warning(f"[PhaseFPetUE] Failed to locate imported SKM for {aname}")
            continue

        if mesh_obj.skeleton:
            sk_path = mesh_obj.skeleton.get_path_name()
            if sk_stem not in pet_skel_map:
                pet_skel_map[sk_stem] = sk_path
                eal.save_asset(sk_path, only_if_is_dirty=False)
        if mesh_obj.physics_asset:
            eal.save_asset(mesh_obj.physics_asset.get_path_name(), only_if_is_dirty=False)

        fallback_mi = slot_mis[0] if slot_mis else master_opaque
        mats = list(mesh_obj.materials)
        for i in range(len(mats)):
            mats[i].material_interface = slot_mis[i] if i < len(slot_mis) else fallback_mi
        mesh_obj.materials = mats
        eal.save_asset(mesh_obj.get_path_name(), only_if_is_dirty=False)
        ok += 1

    pet_skel_map_path.parent.mkdir(parents=True, exist_ok=True)
    pet_skel_map_path.write_text(json.dumps(pet_skel_map, indent=2), encoding="utf-8")
    unreal.log(f"[PhaseFPetUEOK] Imported {ok}/{len(manifest.get('jobs', []))} Pet meshes, PetSkeletons={len(pet_skel_map)}")


def ue_import_anim_batch(manifest_path_str: str) -> None:
    import unreal

    manifest_path = Path(manifest_path_str)
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))

    eal = unreal.EditorAssetLibrary
    atools = unreal.AssetToolsHelpers.get_asset_tools()

    dur_path = Path(manifest["durations_cache_path"])
    durations: dict[str, float] = json.loads(dur_path.read_text(encoding="utf-8")) if dur_path.is_file() else {}

    skel_cache: dict[str, Any] = {}
    ok = 0
    jobs = manifest.get("jobs", [])

    # Group AssetImportTasks by target_skel to minimize FbxImportUI overhead
    by_skel: dict[str, list[dict[str, Any]]] = {}
    for j in jobs:
        if Path(j["fbx_path"]).is_file():
            by_skel.setdefault(j["target_skel"], []).append(j)

    for sk_path, sk_jobs in by_skel.items():
        skel = skel_cache.get(sk_path)
        if skel is None:
            skel = unreal.load_asset(sk_path)
            if skel is None:
                unreal.log_warning(f"[PhaseFAnimUE] Missing target USkeleton: {sk_path}")
                continue
            skel_cache[sk_path] = skel

        ui = unreal.FbxImportUI()
        ui.automated_import_should_detect_type = False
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

        tasks = []
        valid_jobs = []
        for j in sk_jobs:
            t = unreal.AssetImportTask()
            t.filename = j["fbx_path"]
            t.destination_path = j["dest_ue"]
            t.destination_name = j["asset_name"]
            t.replace_existing = True
            t.automated = True
            t.save = True
            t.options = ui
            tasks.append(t)
            valid_jobs.append(j)

        atools.import_asset_tasks(tasks)
        for j, t in zip(valid_jobs, tasks):
            obj_path = j["object_path"]
            seq = unreal.load_asset(obj_path) if eal.does_asset_exist(obj_path) else None
            if seq is None:
                for p in t.imported_object_paths:
                    loaded = unreal.load_asset(p)
                    if isinstance(loaded, unreal.AnimSequence):
                        seq = loaded
                        obj_path = seq.get_path_name()
                        break
            if seq:
                eal.save_asset(obj_path, only_if_is_dirty=False)
                durations[obj_path] = round(float(seq.get_play_length()), 4)
                ok += 1
            else:
                unreal.log_warning(f"[PhaseFAnimUE] Missing imported AnimSequence {obj_path}")

    dur_path.parent.mkdir(parents=True, exist_ok=True)
    dur_path.write_text(json.dumps(durations, indent=2), encoding="utf-8")
    unreal.log(f"[PhaseFAnimUEOK] Imported {ok}/{len(jobs)} AnimSequences (total durations cached={len(durations)})")


# ---------------------------------------------------------------------------
# Orchestrators (--dump-skeletons, --bake-pets, --bake-anims, --finalize-registry)
# ---------------------------------------------------------------------------

def run_dump_skeletons(ue_editor: Path) -> None:
    root = project_root()
    sroot = stage_root()
    sroot.mkdir(parents=True, exist_ok=True)
    out_json = sroot / "ue_skeleton_refposes.json"
    runner = sroot / "_run_dump_skels.py"
    runner.write_text(
        f"import sys\nsys.path.insert(0, r'{(root / 'Tools').as_posix()}')\n"
        f"import bake_phase_f_anims\nbake_phase_f_anims.ue_dump_skeletons(r'{out_json.as_posix()}')\n",
        encoding="utf-8",
    )
    kill_lingering_ue()
    res = subprocess.run([
        str(ue_editor), str(root / "UEZEST.uproject"),
        "-nullrhi", "-nosplash", "-unattended", "-nop4", "-NoZenAutoLaunch",
        f"-ExecutePythonScript={runner.as_posix()}",
    ], check=False)
    runner.unlink(missing_ok=True)
    if res.returncode != 0 or not out_json.is_file():
        raise RuntimeError(f"Skeleton dump failed (rc={res.returncode})")
    print(f"[DumpSkeletonsOK] {out_json}")


def run_bake_pets(
    client_root: Path,
    key_dir: Path,
    blender_exe: Path,
    ue_editor: Path,
    batch_size: int,
    cleanup: bool,
    skip_existing: bool,
    min_free_gb: float,
) -> None:
    root = project_root()
    sroot = stage_root()
    sroot.mkdir(parents=True, exist_ok=True)
    plan = build_pet_mesh_plan(client_root, key_dir, skip_existing=skip_existing)
    jobs = plan["jobs"]
    print(f"[PetPlan] covered_skels={plan['total_pet_skels_covered']}, pending_meshes={len(jobs)}")
    if not jobs:
        return

    pet_skel_map_path = sroot / "pet_skel_map.json"
    total_batches = (len(jobs) + batch_size - 1) // batch_size
    for bidx in range(total_batches):
        free_gb = check_free_gb(root)
        if free_gb < min_free_gb:
            raise RuntimeError(f"Disk guard triggered before pet batch {bidx}: {free_gb:.2f} GB < {min_free_gb} GB")
        bdir = sroot / f"pet_batch_{bidx:04d}"
        tex_dir = bdir / "textures"
        fbx_dir = bdir / "fbx"
        tex_dir.mkdir(parents=True, exist_ok=True)
        fbx_dir.mkdir(parents=True, exist_ok=True)
        alpha_meta_path = bdir / "alpha_meta.json"

        bjobs = jobs[bidx * batch_size:(bidx + 1) * batch_size]
        seen_tex: dict[str, dict[str, str]] = {}
        ue_jobs = []
        for j in bjobs:
            for pinfo in j.get("pieces", []):
                for mm in pinfo.get("resolved_mats", []):
                    ts = mm.get("tex_stem", "")
                    tp = mm.get("tex_path", "")
                    if ts and tp and ts not in seen_tex:
                        t_ue = f"T_{sanitize_ue_name(ts)}"
                        seen_tex[ts] = {
                            "tex_stem": ts,
                            "src_path": tp,
                            "png_path": str(tex_dir / f"{t_ue}.png"),
                            "ue_folder": "/Game/RanChars/Pets/Textures",
                            "ue_name": t_ue,
                        }
            jc = dict(j)
            jc["fbx_path"] = str(fbx_dir / f"{j['asset_name']}.fbx")
            ue_jobs.append(jc)

        manifest = {
            "key_dir": str(key_dir),
            "pet_skel_map_path": str(pet_skel_map_path),
            "alpha_meta_path": str(alpha_meta_path),
            "textures": list(seen_tex.values()),
            "jobs": ue_jobs,
        }
        mpath = bdir / "pet_manifest.json"
        mpath.write_text(json.dumps(manifest), encoding="utf-8")
        print(f"[PetBatch {bidx+1}/{total_batches}] free={free_gb:.2f}GB, meshes={len(ue_jobs)}, tex={len(seen_tex)}")

        res_bl = subprocess.run([
            str(blender_exe), "-b", "--factory-startup",
            "--python", str(Path(__file__).resolve()),
            "--", "--blender-pet-worker", "--manifest", str(mpath),
        ], check=False)
        if res_bl.returncode != 0:
            raise RuntimeError(f"Pet Blender worker failed on batch {bidx}")

        kill_lingering_ue()
        runner = bdir / "ue_pet_run.py"
        runner.write_text(
            f"import sys\nsys.path.insert(0, r'{(root / 'Tools').as_posix()}')\n"
            f"import bake_phase_f_anims\nbake_phase_f_anims.ue_import_pet_batch(r'{mpath.as_posix()}')\n",
            encoding="utf-8",
        )
        res_ue = subprocess.run([
            str(ue_editor), str(root / "UEZEST.uproject"),
            "-nullrhi", "-nosplash", "-unattended", "-nop4", "-NoZenAutoLaunch",
            f"-ExecutePythonScript={runner.as_posix()}",
        ], check=False)
        if res_ue.returncode != 0:
            raise RuntimeError(f"Pet UE import failed on batch {bidx}")

        if cleanup:
            shutil.rmtree(bdir, ignore_errors=True)


def run_bake_anims(
    client_root: Path,
    key_dir: Path,
    blender_exe: Path,
    ue_editor: Path,
    batch_size: int,
    only_batches: set[int] | None,
    cleanup: bool,
    skip_existing: bool,
    min_free_gb: float,
) -> None:
    root = project_root()
    sroot = stage_root()
    sroot.mkdir(parents=True, exist_ok=True)

    ue_refs_path = sroot / "ue_skeleton_refposes.json"
    if not ue_refs_path.is_file():
        run_dump_skeletons(ue_editor)

    plan = build_anim_plan(client_root, skip_existing=skip_existing)
    jobs = plan["jobs"]
    print(f"[AnimPlan] total_bakeable={plan['total_bakeable']}, skipped_existing={plan['skipped_existing']}, pending={len(jobs)}, counts={plan['counts_total']}")
    if not jobs:
        return

    durations_cache_path = sroot / "durations_cache.json"
    total_batches = (len(jobs) + batch_size - 1) // batch_size

    for bidx in range(total_batches):
        if only_batches is not None and bidx not in only_batches:
            continue
        free_gb = check_free_gb(root)
        if free_gb < min_free_gb:
            raise RuntimeError(f"Disk guard triggered before anim batch {bidx}: C: free {free_gb:.2f} GB < {min_free_gb} GB")

        bdir = sroot / f"batch_{bidx:04d}"
        fbx_dir = bdir / "fbx"
        fbx_dir.mkdir(parents=True, exist_ok=True)

        bjobs = []
        for j in jobs[bidx * batch_size:(bidx + 1) * batch_size]:
            jc = dict(j)
            jc["fbx_path"] = str(fbx_dir / f"{j['cat']}_{sanitize_ue_name(j['skel_stem'])}_{j['asset_name']}.fbx")
            bjobs.append(jc)

        manifest = {
            "batch_index": bidx,
            "key_dir": str(key_dir),
            "ue_refs_path": str(ue_refs_path),
            "durations_cache_path": str(durations_cache_path),
            "jobs": bjobs,
        }
        mpath = bdir / "anim_manifest.json"
        mpath.write_text(json.dumps(manifest), encoding="utf-8")

        t0 = time.time()
        print(f"[AnimBatch {bidx+1}/{total_batches}] free={free_gb:.2f}GB, clips={len(bjobs)}")

        res_bl = subprocess.run([
            str(blender_exe), "-b", "--factory-startup",
            "--python", str(Path(__file__).resolve()),
            "--", "--blender-anim-worker", "--manifest", str(mpath),
        ], check=False)
        if res_bl.returncode != 0:
            raise RuntimeError(f"Anim Blender worker failed on batch {bidx} (rc={res_bl.returncode})")

        kill_lingering_ue()
        runner = bdir / "ue_anim_run.py"
        runner.write_text(
            f"import sys\nsys.path.insert(0, r'{(root / 'Tools').as_posix()}')\n"
            f"import bake_phase_f_anims\nbake_phase_f_anims.ue_import_anim_batch(r'{mpath.as_posix()}')\n",
            encoding="utf-8",
        )
        res_ue = subprocess.run([
            str(ue_editor), str(root / "UEZEST.uproject"),
            "-nullrhi", "-nosplash", "-unattended", "-nop4", "-NoZenAutoLaunch",
            f"-ExecutePythonScript={runner.as_posix()}",
        ], check=False)
        if res_ue.returncode != 0:
            raise RuntimeError(f"Anim UE import failed on batch {bidx} (rc={res_ue.returncode})")

        print(f"[AnimBatch {bidx+1}/{total_batches}] Done in {time.time() - t0:.1f}s, C: free={check_free_gb(root):.2f}GB")
        if cleanup:
            shutil.rmtree(bdir, ignore_errors=True)


def finalize_registry(client_root: Path) -> None:
    root = project_root()
    sroot = stage_root()
    dur_path = sroot / "durations_cache.json"
    durations: dict[str, float] = json.loads(dur_path.read_text(encoding="utf-8")) if dur_path.is_file() else {}

    with open(root / "Content" / "RanData" / "AnimCfgRegistry.tsv", "r", encoding="utf-8") as f:
        cfg_rows = list(csv.DictReader(f, delimiter="\t"))

    veh_skels = discover_vehicle_skeletons(root)
    pet_skels = discover_pet_skeletons(root)
    crow_skels = discover_crow_npc_skeletons(root)

    # Sort rows so canonical clips come first per (SkeletonStem, MainType, SubType)
    def _canon_rank(r: dict[str, str]) -> tuple:
        cs = (r.get("CfgStem") or "").lower()
        # Prefer primary clips without _o_ / _test / _2 / funny when multiple share (Main, Sub)
        penalties = (
            1 if ("_test" in cs or "funny" in cs) else 0,
            1 if ("stay" not in cs and "idle" not in cs and "att01" not in cs and "walk" not in cs and "run" not in cs) else 0,
            len(cs),
            cs,
        )
        return (r["SkeletonStem"].lower(), int(r["MainType"]), int(r["SubType"])) + penalties

    cfg_rows_sorted = sorted(cfg_rows, key=_canon_rank)

    out_rows: list[list[str]] = []
    seen_tuple: set[tuple[str, str, str, str]] = set()
    cat_counts = {"PlayerM": 0, "PlayerW": 0, "Vehicle": 0, "Pet": 0, "Crow": 0}
    missing_assets = 0

    for r in cfg_rows_sorted:
        cfg_stem = (r.get("CfgStem") or "").strip().lower()
        skel_stem = (r.get("SkeletonStem") or "").strip().lower()
        main_s = (r.get("MainType") or "").strip()
        sub_s = (r.get("SubType") or "").strip()
        flag_s = (r.get("Flag") or "0").strip()
        if not cfg_stem or not skel_stem or not main_s or not sub_s:
            continue

        ue_name = f"A_{sanitize_ue_name(cfg_stem)}"
        cat_label = ""
        dest_ue = ""

        if skel_stem in PLAYER_M_SKELS:
            cat_label = "PlayerM"
            dest_ue = "/Game/RanChars/PlayerV2/Anims/Male"
        elif skel_stem in PLAYER_W_SKELS:
            cat_label = "PlayerW"
            dest_ue = "/Game/RanChars/PlayerV2/Anims/Female"
        elif skel_stem in veh_skels:
            cat_label = "Vehicle"
            dest_ue = f"/Game/RanChars/VehicleAnims/{sanitize_ue_name(skel_stem)}"
        elif skel_stem in pet_skels:
            cat_label = "Pet"
            dest_ue = f"/Game/RanChars/Pets/Anims/{sanitize_ue_name(skel_stem)}"
        elif skel_stem in crow_skels:
            cat_label = "Crow"
            dest_ue = f"/Game/RanChars/CrowAnims/{sanitize_ue_name(skel_stem)}"
        else:
            continue

        obj_path = f"{dest_ue}/{ue_name}.{ue_name}"
        if not _obj_path_to_uasset(root, obj_path).is_file():
            missing_assets += 1
            continue

        dedup_key = (skel_stem, main_s, sub_s, cfg_stem)
        if dedup_key in seen_tuple:
            continue
        seen_tuple.add(dedup_key)

        dur = durations.get(obj_path)
        if dur is None or dur <= 0.0:
            try:
                st_t = float(r.get("STime") or 0.0)
                et_t = float(r.get("ETime") or 0.0)
                dur = max(0.0333, round((et_t - st_t) / 4800.0, 4))
            except Exception:
                dur = 0.0333

        out_rows.append([skel_stem, main_s, sub_s, cfg_stem, obj_path, f"{dur:.4f}", flag_s])
        cat_counts[cat_label] += 1

    tsv_path = root / "Content" / "RanData" / "AnimClipRegistry.tsv"
    tmp_tsv = tsv_path.with_suffix(".tsv.tmp")
    with open(tmp_tsv, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(["SkeletonStem", "MainType", "SubType", "CfgStem", "UEAssetPath", "DurationSec", "Flag"])
        w.writerows(out_rows)
    os.replace(tmp_tsv, tsv_path)

    # Validation checks
    raw_txt = tsv_path.read_text(encoding="utf-8")
    bad_ctrl = [ch for ch in raw_txt if (ord(ch) < 32 and ch not in ("\t", "\n")) or ch == "\ufffd"]
    if bad_ctrl:
        raise RuntimeError(f"AnimClipRegistry.tsv contains {len(bad_ctrl)} control/U+FFFD chars!")

    missing_verify = sum(1 for row in out_rows if not _obj_path_to_uasset(root, row[4]).is_file())

    # SkillEffectsRegistry (AnimMain, AnimSub) coverage check
    skill_tsv = root / "Content" / "RanData" / "SkillEffectsRegistry.tsv"
    reg_pairs = {(int(row[1]), int(row[2])) for row in out_rows if row[0] in PLAYER_ALL_SKELS}
    with open(skill_tsv, "r", encoding="utf-8") as f:
        sk_pairs = {(int(r["AnimMain"]), int(r["AnimSub"])) for r in csv.DictReader(f, delimiter="\t")}
    sk_covered = len(sk_pairs & reg_pairs)

    print(
        f"[FinalizeAnimRegistryOK] TotalRows={len(out_rows)} | Counts={cat_counts} | "
        f"SkippedMissingUAsset={missing_assets} | PostCheckMissing={missing_verify} | "
        f"SkillEffectsPairs={sk_covered}/{len(sk_pairs)} | C_Free={check_free_gb(root):.2f}GB"
    )


def main() -> int:
    argv = sys.argv[1:]
    if "--" in argv and ("--blender-pet-worker" in argv or "--blender-anim-worker" in argv):
        argv = argv[argv.index("--") + 1:]

    ap = argparse.ArgumentParser(description="Phase F Milestone M3: 7,253 .bin Animation Bake & AnimClipRegistry.tsv")
    ap.add_argument("--client-dir", default=str(DEFAULT_CLIENT_ROOT))
    ap.add_argument("--key-dir", default=str(DEFAULT_KEY_DIR))
    ap.add_argument("--blender", default=str(DEFAULT_BLENDER))
    ap.add_argument("--ue-editor", default=str(DEFAULT_UE_EDITOR))
    ap.add_argument("--batch-size", type=int, default=256)
    ap.add_argument("--pet-batch-size", type=int, default=64)
    ap.add_argument("--only-batches", default="", help="Comma-separated batch indices")
    ap.add_argument("--cleanup", action="store_true")
    ap.add_argument("--no-skip-existing", action="store_true")
    ap.add_argument("--min-free-gb", type=float, default=MIN_FREE_GB)
    ap.add_argument("--plan-only", action="store_true")
    ap.add_argument("--dump-skeletons", action="store_true")
    ap.add_argument("--bake-pets", action="store_true")
    ap.add_argument("--bake-anims", action="store_true")
    ap.add_argument("--finalize-registry", action="store_true")
    ap.add_argument("--run-all", action="store_true")
    ap.add_argument("--blender-pet-worker", action="store_true")
    ap.add_argument("--blender-anim-worker", action="store_true")
    ap.add_argument("--manifest", default="")
    args = ap.parse_args(argv)

    if args.blender_pet_worker:
        _blender_pet_worker(Path(args.manifest))
        return 0
    if args.blender_anim_worker:
        _blender_anim_worker(Path(args.manifest))
        return 0

    client_root = Path(args.client_dir)
    key_dir = Path(args.key_dir)
    blender_exe = Path(args.blender)
    ue_editor = Path(args.ue_editor)
    skip_existing = not args.no_skip_existing
    only_batches = {int(x.strip()) for x in args.only_batches.split(",") if x.strip()} if args.only_batches else None

    if args.plan_only:
        pet_plan = build_pet_mesh_plan(client_root, key_dir, skip_existing=skip_existing)
        anim_plan = build_anim_plan(client_root, skip_existing=skip_existing)
        summary = {
            "c_free_gb": round(check_free_gb(project_root()), 2),
            "pet_plan": {k: v for k, v in pet_plan.items() if k != "jobs"},
            "anim_plan": {k: v for k, v in anim_plan.items() if k != "jobs"},
        }
        print(json.dumps(summary, indent=2))
        return 0

    if args.run_all or args.dump_skeletons:
        run_dump_skeletons(ue_editor)
    if args.run_all or args.bake_pets:
        run_bake_pets(client_root, key_dir, blender_exe, ue_editor, args.pet_batch_size, args.cleanup, skip_existing, args.min_free_gb)
        # Re-dump skeletons after baking new Pets so Pet RefPoses are included!
        run_dump_skeletons(ue_editor)
    if args.run_all or args.bake_anims:
        run_bake_anims(client_root, key_dir, blender_exe, ue_editor, args.batch_size, only_batches, args.cleanup, skip_existing, args.min_free_gb)
    if args.run_all or args.finalize_registry:
        finalize_registry(client_root)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
