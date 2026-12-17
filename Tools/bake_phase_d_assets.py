#!/usr/bin/env python3
"""
Bake Phase D Character Equipment & Accessories (HEAD, BODY, WEAPON, WING, VEHICLE)
for UEZEST v4.6.0.

Pipeline:
  1. --stage-only  : Reads Client_Slim_20261205 archives (GLogic.rcc/item.isf,
                     SkinObject.rcc, data/skin, data/skeleton, Textures/**),
                     extracts/decrypts curated meshes & textures, launches
                     Blender 5.2.2 LTS to export StaticMesh/SkeletalMesh FBXs +
                     RGBA PNGs, and emits Saved/BlenderExports/PhaseD/Assets/ue_phase_d_manifest.json.
  2. --ue-import   : Runs inside UnrealEditor-Cmd.exe (-ExecutePythonScript),
                     imports StaticMeshes, SkeletalMeshes (sharing existing
                     SKM_RanPlayer_Master_Skeleton / SKM_RanPlayer_Female_Skeleton),
                     Texture2Ds, and MaterialInstanceConstants (from M_RanChar_Skel /
                     M_RanChar_Skel_Masked with BaseColorTex), then updates
                     Content/RanData/ItemCpsMap.tsv cleanly.
  3. --cleanup     : Deletes Saved/BlenderExports/PhaseD/Assets staging files.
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
import zipfile
from pathlib import Path

DEFAULT_CLIENT_ROOT = Path(r"D:\Juver2010\Client_Slim_20261205")
DEFAULT_BLENDER = Path(r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe")
DEFAULT_KEY_DIR = Path(r"D:\Juver2010\Source\_Private\KeyRotation20261101")

MALE_SKEL_ASSET = "/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_Master_Skeleton.SKM_RanPlayer_Master_Skeleton"
FEMALE_SKEL_ASSET = "/Game/RanChars/PlayerV2/SKM_RanPlayer_Female/SKM_RanPlayer_Female/SkeletalMeshes/SKM_RanPlayer_Female_Skeleton.SKM_RanPlayer_Female_Skeleton"
MASTER_MAT_OPAQUE = "/Game/RanChars/M_RanChar_Skel.M_RanChar_Skel"
MASTER_MAT_MASKED = "/Game/RanChars/M_RanChar_Skel_Masked.M_RanChar_Skel_Masked"

# Measured in UE5 from SKM_RanPlayer_Master / SKM_RanPlayer_Female vs b_m / b_w DX skeletons
MALE_SCALE_CM = 9.313
FEMALE_SCALE_CM = 9.686

CORE_PLAYER_BONES = {
    "scene_root", "bip01", "bip01_pelvis", "bip01_spine", "bip01_spine1", "bip01_spine2",
    "bip01_neck", "bip01_head", "bip01_l_clavicle", "bip01_l_upperarm",
    "bip01_l_forearm", "bip01_l_hand", "bip01_r_clavicle", "bip01_r_upperarm",
    "bip01_r_forearm", "bip01_r_hand", "bip01_l_thigh", "bip01_l_calf",
    "bip01_l_foot", "bip01_r_thigh", "bip01_r_calf",
    "bip01_r_foot", "bip01_l_finger0", "bip01_l_finger01", "bip01_l_finger02",
    "bip01_l_finger1", "bip01_l_finger11", "bip01_l_finger2", "bip01_l_finger21",
    "bip01_l_finger3", "bip01_l_finger31", "bip01_l_finger4", "bip01_l_finger41",
    "bip01_r_finger0", "bip01_r_finger01", "bip01_r_finger02",
    "bip01_r_finger1", "bip01_r_finger11", "bip01_r_finger2", "bip01_r_finger21",
    "bip01_r_finger3", "bip01_r_finger31", "bip01_r_finger4", "bip01_r_finger41",
}
MASTER_BONES_SET = CORE_PLAYER_BONES | {"bone34", "bone36", "bone38", "bone40", "bone42"}
FEMALE_BONES_SET = CORE_PLAYER_BONES | {"bone06", "bone09", "bone11", "bone15", "gum", "bone01", "bone02", "bone03", "bone04"}

BODY_OFFSET_UE = {
    "M": (0.140, 2.570, 0.040),
    "F": (0.000, 4.075, 0.000),
}

# Exact 44-bone UE5 Component-Space RefPose from SKM_RanPlayer_Master & SKM_RanPlayer_Female
# Format: bone -> (pos_ue, q_xyzw_ue, scene_scale)
MASTER_BONES = {
    'M': {
        'Scene_Root': ((0.086079, 8.81761, 170.571661), (0.0, 0.0, 0.0, 1.0), 0.093048),
        'Bip01': ((0.246939, 8.53052, 180.071933), (0.03164, -0.030026, 0.724684, 0.6877), 0.093048),
        'Bip01_Pelvis': ((0.136663, 1.166948, 102.067857), (-0.707106, 1e-06, -0.707107, -1e-06), 0.093048),
        'Bip01_Spine': ((0.136663, 1.158248, 111.730811), (0.706983, -0.013201, 0.706984, -0.013202), 0.093048),
        'Bip01_Spine1': ((0.136663, 0.741903, 122.66239), (-0.706603, 0.02668, -0.706603, 0.026681), 0.093048),
        'Bip01_Spine2': ((0.136662, -0.026667, 132.604783), (0.705966, -0.040149, 0.705966, -0.04015), 0.093048),
        'Bip01_Neck': ((0.136658, -2.40151, 153.364068), (-0.705879, -0.041645, -0.705879, -0.041644), 0.093048),
        'Bip01_Head': ((0.136659, -1.503753, 160.946217), (0.706631, 0.025936, 0.706631, 0.025935), 0.093048),
        'Bip01_L_Clavicle': ((3.78841, -2.395479, 153.363356), (-0.056682, -0.131088, -0.007507, -0.989721), 0.093048),
        'Bip01_L_UpperArm': ((17.30019, -1.979567, 149.743998), (-0.0, -0.003673, -1e-06, -0.999993), 0.093048),
        'Bip01_L_Forearm': ((40.960864, -1.979534, 149.570198), (-4.8e-05, -0.003672, -0.013122, -0.999907), 0.093048),
        'Bip01_L_Hand': ((67.906608, -1.272157, 149.372263), (-0.706423, 0.025826, -0.044325, -0.705928), 0.093048),
        'Bip01_R_Clavicle': ((-3.515095, -2.395467, 153.363358), (0.007508, 0.989721, 0.056682, 0.131088), 0.093048),
        'Bip01_R_UpperArm': ((-17.02687, -1.979516, 149.744), (-2e-06, -0.999993, 0.0, -0.003673), 0.093048),
        'Bip01_R_Forearm': ((-40.687547, -1.979412, 149.5702), (0.013124, 0.999907, 4.8e-05, 0.003672), 0.093048),
        'Bip01_R_Hand': ((-67.633283, -1.271956, 149.372267), (-0.044326, -0.705928, -0.706423, 0.025825), 0.093048),
        'Bip01_L_Thigh': ((9.121908, 1.166939, 102.067856), (-0.708674, 0.003843, 0.705515, -0.003782), 0.093048),
        'Bip01_L_Calf': ((9.311116, 0.710191, 59.716502), (0.707373, -0.0431, -0.704222, 0.042865), 0.093048),
        'Bip01_L_Foot': ((9.531474, -5.329074, 10.317066), (0.707107, -0.0, -0.707107, -0.0), 0.093048),
        'Bip01_R_Thigh': ((-8.84858, 1.166966, 102.067862), (0.705515, -0.003784, -0.708674, 0.003842), 0.093048),
        'Bip01_R_Calf': ((-9.037797, 0.710218, 59.7165), (-0.704222, 0.042866, 0.707373, -0.043099), 0.093048),
        'Bip01_R_Foot': ((-9.258183, -5.329046, 10.317062), (0.707107, -0.0, -0.707107, -0.0), 0.093048),
        'Bip01_L_Finger0': ((74.50565, 2.754955, 148.827635), (-0.305061, -0.074847, -0.265979, -0.911367), 0.093048),
        'Bip01_L_Finger01': ((77.539831, 4.654506, 148.920214), (-0.300653, -0.090953, -0.217171, -0.924214), 0.093048),
        'Bip01_L_Finger02': ((80.728808, 6.29036, 148.785568), (-0.292726, -0.113912, -0.145108, -0.938232), 0.093048),
        'Bip01_L_Finger1': ((79.006294, 2.033417, 150.436742), (-0.706844, -0.021628, 0.003072, -0.707032), 0.093048),
        'Bip01_L_Finger11': ((83.748973, 2.157946, 150.270935), (-0.703982, -0.067128, 0.048622, -0.705365), 0.093048),
        'Bip01_L_Finger2': ((79.048781, -0.527344, 150.546542), (-0.706674, -0.026599, 0.008044, -0.706993), 0.093048),
        'Bip01_L_Finger21': ((83.751582, -0.40385, 150.315828), (-0.704497, -0.061485, 0.042969, -0.705732), 0.093048),
        'Bip01_L_Finger3': ((79.056906, -3.061713, 150.49209), (-0.705589, -0.047337, 0.028799, -0.706452), 0.093048),
        'Bip01_L_Finger31': ((83.917417, -2.934022, 149.966242), (-0.705589, -0.047337, 0.028799, -0.706452), 0.093048),
        'Bip01_L_Finger4': ((78.294277, -5.256563, 149.717769), (-0.70522, 0.030075, 0.011416, -0.708259), 0.093048),
        'Bip01_L_Finger41': ((82.448458, -5.500432, 149.828086), (-0.705163, -0.031384, 0.072982, -0.704581), 0.093048),
        'Bip01_R_Finger0': ((-74.232322, 2.755179, 148.827636), (0.265981, 0.911367, 0.305061, 0.074847), 0.093048),
        'Bip01_R_Finger01': ((-77.266498, 4.654756, 148.92021), (-0.217172, -0.924214, -0.300653, -0.090954), 0.093048),
        'Bip01_R_Finger02': ((-80.455466, 6.290622, 148.785565), (0.14511, 0.938232, 0.292726, 0.113913), 0.093048),
        'Bip01_R_Finger1': ((-78.732947, 2.033654, 150.436735), (-0.003071, 0.707032, 0.706844, 0.021629), 0.093048),
        'Bip01_R_Finger11': ((-83.475636, 2.158199, 150.270936), (0.048621, -0.705365, -0.703982, -0.067129), 0.093048),
        'Bip01_R_Finger2': ((-78.775458, -0.527107, 150.546545), (-0.008043, 0.706993, 0.706674, 0.0266), 0.093048),
        'Bip01_R_Finger21': ((-83.478269, -0.4036, 150.315828), (0.042968, -0.705732, -0.704497, -0.061486), 0.093048),
        'Bip01_R_Finger3': ((-78.78359, -3.061477, 150.492097), (-0.028798, 0.706452, 0.705589, 0.047338), 0.093048),
        'Bip01_R_Finger31': ((-83.6441, -2.933769, 149.966249), (0.028798, -0.706452, -0.705589, -0.047338), 0.093048),
        'Bip01_R_Finger4': ((-78.020972, -5.256329, 149.71777), (-0.011414, 0.708259, 0.70522, -0.030074), 0.093048),
        'Bip01_R_Finger41': ((-82.175159, -5.500185, 149.828082), (0.072981, -0.704581, -0.705163, -0.031385), 0.093048),
    },
    'F': {
        'Scene_Root': ((0.0, 8.739286, 167.035596), (0.0, 0.0, 0.0, 1.0), 0.096831),
        'Bip01': ((1.438729, 8.542047, 176.161051), (0.0, 0.0, 0.707107, 0.707107), 0.096831),
        'Bip01_Pelvis': ((0.007437, 2.036277, 94.568875), (-0.707106, 1e-06, -0.707107, -1e-06), 0.096831),
        'Bip01_Spine': ((0.007437, 2.027825, 103.712361), (0.706813, -0.020391, 0.706813, -0.020392), 0.096831),
        'Bip01_Spine1': ((0.007436, 1.405659, 114.331876), (-0.705914, 0.041046, -0.705915, 0.041047), 0.096831),
        'Bip01_Spine2': ((0.007434, 0.094237, 125.448332), (0.704412, -0.061667, 0.704413, -0.061668), 0.096831),
        'Bip01_Neck': ((0.007421, -0.20618, 127.146752), (-0.640938, -0.029422, -0.766221, -0.035173), 0.096831),
        'Bip01_Head': ((0.007432, -3.000434, 152.857884), (0.704942, 0.055287, 0.704942, 0.055286), 0.096831),
        'Bip01_L_Clavicle': ((2.790376, -3.000423, 142.987655), (-0.08736, -0.07492, -0.006588, -0.993334), 0.096831),
        'Bip01_L_UpperArm': ((13.010109, -2.729825, 141.461049), (0.0, 0.017743, 1e-06, -0.999843), 0.096831),
        'Bip01_L_Forearm': ((34.024996, -2.729856, 142.207146), (0.000159, 0.017743, -0.008962, -0.999802), 0.096831),
        'Bip01_L_Hand': ((56.178671, -2.332432, 142.993688), (-0.705839, 0.03283, -0.045471, -0.706149), 0.096831),
        'Bip01_R_Clavicle': ((-2.775514, -3.000415, 142.98766), (0.00659, 0.993334, 0.087359, 0.07492), 0.096831),
        'Bip01_R_UpperArm': ((-12.995246, -2.729785, 141.461041), (-1e-06, -0.99982, -0.0, 0.018961), 0.096831),
        'Bip01_R_Forearm': ((-34.008258, -2.729751, 142.25833), (0.008963, 0.99978, -0.00017, -0.01896), 0.096831),
        'Bip01_R_Hand': ((-56.159938, -2.332259, 143.098829), (-0.046332, -0.706108, -0.705783, 0.033689), 0.096831),
        'Bip01_L_Thigh': ((7.958722, 2.03627, 94.568881), (-0.718829, 0.011841, 0.694994, -0.011297), 0.096831),
        'Bip01_L_Calf': ((9.297698, 0.735451, 54.863916), (0.717306, -0.04825, -0.693529, 0.046499), 0.096831),
        'Bip01_L_Foot': ((10.750196, -5.083285, 11.764144), (-0.706794, 0.021048, 0.70676, 0.022142), 0.096831),
        'Bip01_R_Thigh': ((-7.943849, 2.036293, 94.568866), (0.696605, -0.011272, -0.717268, 0.011865), 0.096831),
        'Bip01_R_Calf': ((-9.104567, 0.735539, 54.858304), (-0.695139, 0.046556, 0.715746, -0.048195), 0.096831),
        'Bip01_R_Foot': ((-10.36294, -5.083125, 11.752424), (0.70676, 0.022141, -0.706794, 0.021046), 0.096831),
        'Bip01_L_Finger0': ((56.64952, -2.010099, 143.004381), (-0.063067, -0.090233, -0.240798, -0.964312), 0.096831),
        'Bip01_L_Finger01': ((63.419005, 2.300144, 142.710433), (-0.059209, -0.09281, -0.199954, -0.973601), 0.096831),
        'Bip01_L_Finger02': ((66.653207, 3.734329, 142.147841), (-0.059209, -0.09281, -0.199954, -0.973601), 0.096831),
        'Bip01_L_Finger1': ((66.172621, -0.110042, 143.623593), (-0.694873, -0.087279, -0.042486, -0.712552), 0.096831),
        'Bip01_L_Finger11': ((69.996051, 0.598566, 143.368982), (-0.697739, -0.060214, -0.07014, -0.710363), 0.096831),
        'Bip01_L_Finger2': ((66.318274, -1.76738, 143.711143), (-0.711703, 0.034671, 0.054988, -0.699466), 0.096831),
        'Bip01_L_Finger21': ((70.799524, -2.338079, 143.576624), (-0.711703, 0.034671, 0.054987, -0.699466), 0.096831),
        'Bip01_L_Finger3': ((66.046762, -3.708299, 143.771183), (-0.714052, 0.082852, 0.123134, -0.684181), 0.096831),
        'Bip01_L_Finger31': ((69.691523, -4.801804, 143.532964), (-0.714052, 0.082852, 0.123134, -0.684181), 0.096831),
        'Bip01_L_Finger4': ((65.41915, -5.257249, 143.188738), (-0.668339, 0.150876, 0.180612, -0.705648), 0.096831),
        'Bip01_L_Finger41': ((67.906593, -6.534407, 143.109044), (-0.668339, 0.150876, 0.180612, -0.705648), 0.096831),
        'Bip01_R_Finger0': ((-56.630761, -2.009923, 143.110659), (0.401575, 0.897594, 0.036205, 0.178189), 0.096831),
        'Bip01_R_Finger01': ((-63.400922, 2.300337, 142.833219), (-0.200028, -0.973713, -0.058965, -0.091625), 0.096831),
        'Bip01_R_Finger02': ((-66.636475, 3.734537, 142.278496), (0.200028, 0.973713, 0.058965, 0.091625), 0.096831),
        'Bip01_R_Finger1': ((-66.152324, -0.109839, 143.753074), (0.043333, 0.712657, 0.69482, 0.086412), 0.096831),
        'Bip01_R_Finger11': ((-69.976364, 0.598782, 143.507772), (-0.07099, -0.710435, -0.697653, -0.059349), 0.096831),
        'Bip01_R_Finger2': ((-66.297766, -1.767174, 143.840974), (-0.05412, 0.699423, 0.71177, -0.035521), 0.096831),
        'Bip01_R_Finger21': ((-70.779425, -2.337875, 143.717322), (0.054121, -0.699423, -0.71177, 0.035521), 0.096831),
        'Bip01_R_Finger3': ((-66.026117, -3.708094, 143.900352), (-0.122264, 0.68408, 0.714201, -0.083684), 0.096831),
        'Bip01_R_Finger31': ((-69.671529, -4.80162, 143.670972), (0.122265, -0.68408, -0.714201, 0.083684), 0.096831),
        'Bip01_R_Finger4': ((-65.399924, -5.257044, 143.31639), (-0.179796, 0.705464, 0.668559, -0.151734), 0.096831),
        'Bip01_R_Finger41': ((-67.887562, -6.534194, 143.242745), (0.179796, -0.705464, -0.668559, 0.151734), 0.096831),
    },
}

BODY_PRIORITY_KEYWORDS = (
    "cos", "sohot", "vip", "school", "uniform", "suit", "wedding",
    "angel", "devil", "ninja", "samurai", "bikini", "maid", "butler",
    "police", "hospital", "santa", "hallow", "aion", "tera", "cabal",
    "bgt", "sbx", "natoy", "cfn", "bdn", "sdn",
)


def project_root() -> Path:
    return Path(__file__).resolve().parent.parent


def sanitize_ue_name(name: str) -> str:
    s = re.sub(r"[^A-Za-z0-9_]", "_", name.strip())
    s = re.sub(r"_+", "_", s).strip("_")
    return s or "unnamed"


def r_bool_str(buf: bytes, pos: int, scd) -> tuple[bool, str, int]:
    if pos + 4 > len(buf):
        return False, "", pos
    flag = struct.unpack_from("<I", buf, pos)[0]
    pos += 4
    s = ""
    if flag and pos + 4 <= len(buf):
        s, pos = scd.r_str(buf, pos)
    return bool(flag), s, pos


def parse_abl_bytes(raw: bytes, scd, keys, aes) -> dict | None:
    try:
        unw = scd.unwrap_envelope_loop(raw, keys, aes)
        if len(unw) < 140:
            return None
        ver = struct.unpack_from("<I", unw, 132)[0]
        pay = unw[136:]
        if ver >= 0x0203:
            pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["2021_ATT_BONE_LINK_V1"])
        elif ver >= 0x0200:
            pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["SKIN_CONTAINER_VER_1"])
        pos = 0
        if ver in (0x0203, 0x0202, 0x0201, 0x0200):
            pos += 12
            mask_piece, pos = scd.r_str(pay, pos)
            abf_file, pos = scd.r_str(pay, pos)
            skel_file, pos = scd.r_str(pay, pos)
            bone_trans, pos = scd.r_str(pay, pos)
            return {"ver": ver, "abf": abf_file, "skel": skel_file, "bone": bone_trans, "mask": mask_piece}
        if ver == 0x0102:
            _, pos = scd.r_u32(pay, pos)
            abf_file, pos = scd.r_str(pay, pos)
            mask_piece, pos = scd.r_str(pay, pos)
            skel_file, pos = scd.r_str(pay, pos)
            pos += 20
            bone_trans, pos = scd.r_str(pay, pos)
            return {"ver": ver, "abf": abf_file, "skel": skel_file, "bone": bone_trans, "mask": mask_piece}
        if ver in (0x0101, 0x0100):
            _, pos = scd.r_u32(pay, pos)
            abf_file, pos = scd.r_str(pay, pos)
            mask_piece, pos = scd.r_str(pay, pos)
            skel_file, pos = scd.r_str(pay, pos)
            bone_trans, pos = scd.r_str(pay, pos)
            return {"ver": ver, "abf": abf_file, "skel": skel_file, "bone": bone_trans, "mask": mask_piece}
    except Exception:
        return None
    return None


def parse_abf_bytes(raw: bytes, scd, keys, aes) -> dict | None:
    try:
        unw = scd.unwrap_envelope_loop(raw, keys, aes)
        if len(unw) < 140:
            return None
        ver = struct.unpack_from("<I", unw, 132)[0]
        pay = unw[136:]
        if ver >= 0x0201:
            pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["2021_ATT_BONE_DATA_V1"])
        elif ver >= 0x0200:
            pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["SKIN_CONTAINER_VER_1"])
        pos = 0
        if ver in (0x0201, 0x0200):
            skel, pos = scd.r_str(pay, pos)
            cnt = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            pieces = []
            for _ in range(cnt):
                used, fn, pos = r_bool_str(pay, pos, scd)
                if used and fn:
                    pieces.append(fn)
            ani_cnt = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            for _ in range(ani_cnt):
                _, pos = scd.r_str(pay, pos)
            scale = struct.unpack_from("<f", pay, pos)[0] if pos + 4 <= len(pay) else 1.0
            if not (0.05 <= scale <= 20.0):
                scale = 1.0
            return {"ver": ver, "skel": skel, "pieces": pieces, "scale": scale}
        if ver in (0x0102, 0x0101, 0x0100):
            cnt = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            pieces = []
            for _ in range(cnt):
                used, fn, pos = r_bool_str(pay, pos, scd)
                if used and fn:
                    pieces.append(fn)
            skel, pos = scd.r_str(pay, pos)
            return {"ver": ver, "skel": skel, "pieces": pieces, "scale": 1.0}
    except Exception:
        return None
    return None


def parse_vcf_bytes(raw: bytes, scd, keys, aes) -> dict | None:
    try:
        unw = scd.unwrap_envelope_loop(raw, keys, aes)
        if len(unw) < 140:
            return None
        ver = struct.unpack_from("<I", unw, 132)[0]
        pay = unw[136:]
        if ver >= 0x0201:
            pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["2021_VEHICLE_DATA_V1"])
        elif ver >= 0x0200:
            pay = pay.translate(scd.RCRYPT_DECRYPT_TABLES["SKIN_CONTAINER_VER_1"])
        pos = 0
        if ver in (0x0201, 0x0200):
            skel, pos = scd.r_str(pay, pos)
            cnt = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            pieces = []
            for _ in range(cnt):
                used, fn, pos = r_bool_str(pay, pos, scd)
                if used and fn:
                    pieces.append(fn)
            ani_cnt = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            for _ in range(ani_cnt):
                _, pos = scd.r_str(pay, pos)
            scale = struct.unpack_from("<f", pay, pos)[0] if pos + 4 <= len(pay) else 1.0
            if not (0.05 <= scale <= 20.0):
                scale = 1.0
            return {"ver": ver, "skel": skel, "pieces": pieces, "scale": scale}
        if ver in (0x0103, 0x0102, 0x0101, 0x0100):
            cnt = struct.unpack_from("<I", pay, pos)[0]; pos += 4
            pieces = []
            for _ in range(cnt):
                used, fn, pos = r_bool_str(pay, pos, scd)
                if used and fn:
                    pieces.append(fn)
            skel, pos = scd.r_str(pay, pos)
            return {"ver": ver, "skel": skel, "pieces": pieces, "scale": 1.0}
    except Exception:
        return None
    return None


def parse_item_isf_extended(client_root: Path, scd, keys, aes) -> dict[str, dict]:
    glogic_zf = zipfile.ZipFile(client_root / "data" / "glogic" / "GLogic.rcc", "r")
    item_raw = None
    for n in glogic_zf.namelist():
        if os.path.basename(n).lower() == "item.isf":
            item_raw = glogic_zf.read(n)
            break
    glogic_zf.close()
    if not item_raw:
        raise RuntimeError("Missing item.isf in GLogic.rcc")

    d = scd.decrypt_rcrypt_data(item_raw, "item", keys, aes)
    off = 128
    _ver, off = scd.r_u32(d, off)
    num, off = scd.r_u32(d, off)
    out: dict[str, dict] = {}
    for _ in range(num):
        _iver, off = scd.r_u32(d, off)
        blks: dict[int, tuple[int, bytes]] = {}
        while True:
            bid, off = scd.r_u32(d, off)
            if bid == 0xEDEDEDED:
                break
            sub_v, off = scd.r_u32(d, off)
            bsz, off = scd.r_u32(d, off)
            blks[bid] = (sub_v, d[off:off + bsz])
            off += bsz
        if 1 not in blks:
            continue
        b1v, b1 = blks[1]
        p = 0
        nid, p = scd.r_u32(b1, p)
        mid, sid = nid & 0xFFFF, (nid >> 16) & 0xFFFF
        p += 4  # _gid
        _em_level, p = scd.r_u32(b1, p)
        em_item_type, p = scd.r_u32(b1, p)
        str_name, p = scd.r_str(b1, p)
        p += 4 + 2 + 2 + 4 + 4 + 4 + 8 + 10 + 4 + 4 + 12 + 2 + 6 + 12
        if b1v < 0x0122 or b1v >= 0x0200:
            p += 4
        _icon_nid, p = scd.r_u32(b1, p)
        _field, p = scd.r_str(b1, p)
        _inven, p = scd.r_str(b1, p)
        _s1, p = scd.r_str(b1, p)
        _s2, p = scd.r_str(b1, p)
        _s3, p = scd.r_str(b1, p)
        wear_r = []
        for _ in range(16):
            s, p = scd.r_str(b1, p)
            wear_r.append(s)
        wear_l = []
        for _ in range(16):
            s, p = scd.r_str(b1, p)
            wear_l.append(s)
        suit_type = -1
        att_type = -1
        if 2 in blks:
            _, b2 = blks[2]
            suit_type = struct.unpack_from("<I", b2, 0)[0]
            att_type = struct.unpack_from("<I", b2, 4)[0]
        out[f"{mid},{sid}"] = {
            "mid": mid,
            "sid": sid,
            "name": str_name,
            "item_type": em_item_type,
            "suit_type": suit_type,
            "att_type": att_type,
            "wear_r": wear_r,
            "wear_l": wear_l,
        }
    return out


def infer_weapon_archetype(stem_lo: str, item_names: list[str]) -> str:
    txt = stem_lo + " " + " ".join(n.lower() for n in item_names)
    if any(k in txt for k in ("scythe", "spear", "lance", "halberd", "polearm", "_sc_")):
        return "scythe"
    if any(k in txt for k in ("dagger", "knife", "shuriken", "kunai", "_dg")):
        return "dagger"
    if any(k in txt for k in ("gun", "pistol", "rifle", "rail", "cannon", "shotgun", "revolver", "blaster")):
        return "gun"
    if any(k in txt for k in ("staff", "wand", "rod", "stick", "cane", "book")):
        return "staff"
    if any(k in txt for k in ("bow", "whal", "crossbow", "arrow")):
        return "bow"
    if any(k in txt for k in ("glove", "fist", "knuckle", "claw", "gaunt", "hand", "wrist")):
        return "glove"
    if any(k in txt for k in ("sword", "blade", "katana", "sabre", "saber", "axe", "twoh", "_gs")):
        return "sword"
    return "sword"


def is_likely_body_not_weapon(stem_lo: str) -> bool:
    return stem_lo.endswith(("_body", "_leg", "_foot", "_face", "_hair", "_head"))


def strip_gender_tag(fn_lo: str) -> str:
    s = Path(fn_lo).stem.lower()
    s = re.sub(r"^(m|w)_", "", s)
    s = re.sub(r"_(m|w)(?=_|$)", "", s)
    return sanitize_ue_name(s)


def stage_assets(args: argparse.Namespace) -> None:
    root = project_root()
    tools_dir = root / "Tools"
    sys.path.insert(0, str(tools_dir))
    import sync_client_data as scd
    import bake_phase_c_assets as bpa
    import rig_remaining_crows_npcs as rrc

    client_root = Path(args.client_root)
    key_dir = str(args.key_dir)
    keys = scd.RuntimeKeyring(key_dir)
    aes = scd.AesEcbProvider()
    kskin203 = bpa.load_binary_skin_203_key(key_dir)
    ktex203 = bpa.load_binary_texture_203_key(key_dir)
    kltex203 = rrc.load_legacy_texture_203_key(key_dir)

    stage_dir = root / "Saved" / "BlenderExports" / "PhaseD" / "Assets"
    if stage_dir.exists() and args.clean_stage:
        shutil.rmtree(stage_dir, ignore_errors=True)
    fbx_dir = stage_dir / "fbx"
    tex_dir = stage_dir / "tex"
    fbx_dir.mkdir(parents=True, exist_ok=True)
    tex_dir.mkdir(parents=True, exist_ok=True)

    # Index SkinObject.rcc, data/skin, data/skeleton, Textures/**
    skin_zf = zipfile.ZipFile(client_root / "data" / "skinobject" / "SkinObject.rcc", "r")
    skin_idx = {os.path.basename(n).lower(): n for n in skin_zf.namelist() if not n.endswith("/")}

    skin_files: dict[str, Path] = {}
    skin_stems: dict[str, Path] = {}
    for p in (client_root / "data" / "skin").rglob("*"):
        if p.is_file():
            skin_files[p.name.lower()] = p
            skin_stems.setdefault(p.stem.lower(), p)

    skel_files: dict[str, Path] = {}
    skel_stems: dict[str, Path] = {}
    for p in (client_root / "data" / "skeleton").rglob("*"):
        if p.is_file():
            skel_files[p.name.lower()] = p
            skel_stems.setdefault(p.stem.lower(), p)

    tex_files: dict[str, Path] = {}
    tex_stems: dict[str, Path] = {}
    for p in (client_root / "Textures").rglob("*"):
        if p.is_file():
            tex_files[p.name.lower()] = p
            tex_stems.setdefault(p.stem.lower(), p)

    # Existing Armor / ArmorFemale dirs in UE5 Content
    existing_armor_m: set[str] = set()
    armor_m_dir = root / "Content" / "RanChars" / "Armor"
    if armor_m_dir.exists():
        for d in armor_m_dir.iterdir():
            if d.is_dir() and d.name.startswith("SKM_Armor_Cps_"):
                existing_armor_m.add(d.name[len("SKM_Armor_Cps_"):].lower())
    existing_armor_f: set[str] = set()
    armor_f_dir = root / "Content" / "RanChars" / "ArmorFemale"
    if armor_f_dir.exists():
        for d in armor_f_dir.iterdir():
            if d.is_dir() and d.name.startswith("SKM_FArmor_Cps_"):
                existing_armor_f.add(d.name[len("SKM_FArmor_Cps_"):].lower())

    # Read ItemCpsMap.tsv and item.isf
    isf = parse_item_isf_extended(client_root, scd, keys, aes)
    tsv_path = root / "Content" / "RanData" / "ItemCpsMap.tsv"
    tsv_rows: list[tuple[str, str, str, str]] = []
    with open(tsv_path, "r", encoding="utf-8") as f:
        f.readline()
        for line in f:
            cols = line.rstrip("\n").split("\t")
            if len(cols) >= 4:
                tsv_rows.append((cols[0], cols[1], cols[2], cols[3]))

    # Skeleton cache
    skel_cache: dict[str, tuple[list[dict], dict[str, tuple[float, ...]]]] = {}

    def get_skel(skel_ref: str) -> tuple[list[dict], dict[str, tuple[float, ...]]] | None:
        sk_name = Path(skel_ref).name.lower() if skel_ref else ""
        sk_stem = Path(skel_ref).stem.lower() if skel_ref else ""
        if sk_stem in skel_cache:
            return skel_cache[sk_stem]
        p = skel_files.get(sk_name) or skel_stems.get(sk_stem)
        if not p:
            return None
        try:
            frames = bpa.parse_xof_frame_hierarchy(bpa.decrypt_mxf_bytes(p, kskin203))
        except Exception:
            return None
        if not frames:
            return None
        f_idx = {f["name"]: i for i, f in enumerate(frames)}
        if "Bip01_L_Hand" in f_idx and "Bip01_L_Forearm" in f_idx:
            frames[f_idx["Bip01_L_Hand"]]["parent_index"] = f_idx["Bip01_L_Forearm"]
        ident = (1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1)
        bw: dict[str, tuple[float, ...]] = {}
        wl: list[tuple[float, ...]] = []
        for f in frames:
            m = f["mat"] or ident
            w = m if f["parent_index"] < 0 else rrc._mul4_dx(m, wl[f["parent_index"]])
            wl.append(w)
            bw[f["name"]] = w
        skel_cache[sk_stem] = (frames, bw)
        return skel_cache[sk_stem]

    tex_converts: dict[str, dict] = {}

    def resolve_tex_convert(tref: str) -> tuple[str, str | None]:
        if not tref:
            return "mat_0", None
        bn = Path(tref).name.lower()
        st = Path(tref).stem.lower()
        src_p = tex_files.get(bn) or tex_stems.get(st)
        if not src_p:
            for ext in (".mtf", ".dds", ".tga"):
                src_p = tex_files.get(f"{st}{ext}")
                if src_p:
                    break
        if not src_p or not src_p.is_file():
            return sanitize_ue_name(st), None
        clean_st = sanitize_ue_name(st)
        png_p = tex_dir / f"{clean_st}.png"
        if clean_st not in tex_converts:
            ext_lo = src_p.suffix.lower()
            src_img = src_p
            if ext_lo == ".mtf":
                try:
                    dds_bytes, real_ext = rrc.decrypt_mtf_bytes(src_p, ktex203, kltex203)
                    real_ext = real_ext if real_ext.startswith(".") else f".{real_ext}"
                    dds_p = tex_dir / f"{clean_st}{real_ext}"
                    dds_p.write_bytes(dds_bytes)
                    src_img = dds_p
                except Exception as e:
                    print(f"[TexDecWarn] {src_p.name}: {e}")
                    return clean_st, None
            tex_converts[clean_st] = {
                "tex_stem": clean_st,
                "src_path": str(src_img),
                "png_path": str(png_p),
            }
        return clean_st, str(png_p)

    skin_mesh_cache: dict[tuple[str, str], list[dict]] = {}

    def extract_piece_meshes(piece_fn: str, default_skel: str = "b_m.x") -> tuple[str, list[dict], list[dict]] | None:
        pk = piece_fn.lower()
        if pk not in skin_idx:
            return None
        try:
            cp = rrc.parse_cps_bytes(skin_zf.read(skin_idx[pk]), scd, keys, aes)
        except Exception:
            return None
        skel_ref = cp["skel"] or default_skel
        sk_res = get_skel(skel_ref)
        if not sk_res:
            sk_res = get_skel("b_m.x")
        if not sk_res:
            return None
        frames, bw = sk_res
        xf_name = Path(cp["xfile"]).name.lower()
        xf_stem = Path(cp["xfile"]).stem.lower()
        skin_p = skin_files.get(xf_name) or skin_stems.get(xf_stem)
        if not skin_p:
            return None
        cache_k = (str(skin_p), Path(skel_ref).stem.lower())
        if cache_k not in skin_mesh_cache:
            if skin_p.stat().st_size > 2_000_000:
                print(f"  [SKIP >2MB] {skin_p.name} ({skin_p.stat().st_size // 1024}KB, {piece_fn})", flush=True)
                skin_mesh_cache[cache_k] = []
            else:
                print(f"  [MXF] {skin_p.name} ({piece_fn})", flush=True)
                try:
                    skin_bytes = bpa.decrypt_mxf_bytes(skin_p, kskin203)
                    skin_mesh_cache[cache_k] = rrc.parse_xof_skin_meshes(skin_bytes, bw, "")
                except Exception:
                    skin_mesh_cache[cache_k] = []
        all_in_mxf = skin_mesh_cache[cache_k]
        target_mn = (cp["mesh_name"] or "").strip()
        if target_mn:
            sub_meshes = [dict(m) for m in all_in_mxf if m["name"] == target_mn]
            if not sub_meshes:
                t_base = target_mn.replace("[Mesh]", "").lower()
                sub_meshes = [dict(m) for m in all_in_mxf if m["name"].lower() == t_base]
        else:
            sub_meshes = [dict(m) for m in all_in_mxf]
        if not sub_meshes:
            return None
        for sm in sub_meshes:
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
                t_stem, png_p = resolve_tex_convert(tref)
                resolved_mats.append({"tex_stem": t_stem, "png_path": png_p, "flags": flags})
            sm["resolved_mats"] = resolved_mats
        return Path(skel_ref).stem.lower(), frames, sub_meshes

    cats_wanted = set(c.strip().upper() for c in args.only_categories.split(",") if c.strip())

    # 1. HEAD (all 106 unique unmapped .cps in SkinObject.rcc)
    head_jobs: list[dict] = []
    head_cps_to_asset: dict[str, str] = {}
    if "HEAD" in cats_wanted:
        head_stems = sorted({Path(c).stem.lower() for _, c, a, cat in tsv_rows if cat == "HEAD" and c and not a and f"{Path(c).stem.lower()}.cps" in skin_idx})
        if args.limit_head > 0:
            head_stems = head_stems[:args.limit_head]
        for st in head_stems:
            res = extract_piece_meshes(f"{st}.cps")
            if not res:
                continue
            sk_stem, frames, sub_meshes = res
            _, bw = get_skel(sk_stem) or (frames, {})
            w_head = None
            for bn, bm in bw.items():
                if bn.lower() == "bip01_head":
                    w_head = bm
                    break
            if w_head is None:
                continue
            is_female = sk_stem.startswith(("b_w", "b_f")) or st.startswith(("w_", "cfn")) and "_w" in st
            scale_cm = (FEMALE_SCALE_CM if is_female else MALE_SCALE_CM) * 2.0  # *2.0 because WorldScale3D=0.50
            ue_name = f"SM_Head_{sanitize_ue_name(st)}"
            fbx_p = str(fbx_dir / f"{ue_name}.fbx")
            head_jobs.append({
                "category": "HEAD",
                "cps_stem": st,
                "ue_name": ue_name,
                "ue_dir": "/Game/RanChars/Gear",
                "fbx_path": fbx_p,
                "scale_cm": scale_cm,
                "head_mat_dx": list(w_head),
                "meshes": sub_meshes,
            })
            head_cps_to_asset[st] = ue_name

    # 2. BODY (map existing 144 stems + curate ~170 new Male & Female costumes/sets)
    body_jobs: list[dict] = []
    body_cps_to_asset: dict[str, tuple[str, str]] = {}  # stem -> (ue_asset_name, skel_gender M/F)
    if "BODY" in cats_wanted:
        body_row_counts: dict[str, int] = {}
        body_orig_names: dict[str, str] = {}
        for _, c, a, cat in tsv_rows:
            if cat == "BODY" and c:
                st = Path(c).stem.lower()
                body_row_counts[st] = body_row_counts.get(st, 0) + 1
                body_orig_names[st] = Path(c).stem
                if st in existing_armor_m:
                    body_cps_to_asset[st] = (f"SKM_Armor_Cps_{body_orig_names[st]}", "M")
                elif st in existing_armor_f:
                    body_cps_to_asset[st] = (f"SKM_FArmor_Cps_{body_orig_names[st]}", "F")

        # Rank unmapped BODY candidates
        unmapped_body = [
            st for st in body_row_counts
            if st not in existing_armor_m and st not in existing_armor_f and f"{st}.cps" in skin_idx
        ]
        male_cands: list[tuple[int, str]] = []
        female_cands: list[tuple[int, str]] = []
        for st in unmapped_body:
            if len(st) > 22:
                continue
            # Quick inspect .cps header for b_m vs b_w
            try:
                cp = rrc.parse_cps_bytes(skin_zf.read(skin_idx[f"{st}.cps"]), scd, keys, aes)
            except Exception:
                continue
            sk_lo = Path(cp["skel"]).stem.lower()
            if sk_lo not in ("b_m", "b_w"):
                continue
            kw_bonus = sum(50 for kw in BODY_PRIORITY_KEYWORDS if kw in st)
            if any(k in st for k in ("_body", "suit", "costume", "dress", "uniform")):
                kw_bonus += 80
            if any(k in st for k in ("_fist", "_hand", "_glove")):
                kw_bonus -= 40
            score = kw_bonus + body_row_counts[st]
            if sk_lo == "b_m":
                male_cands.append((score, st))
            else:
                female_cands.append((score, st))
        male_cands.sort(key=lambda x: (-x[0], x[1]))
        female_cands.sort(key=lambda x: (-x[0], x[1]))

        rebake_f_stems: list[str] = []
        if getattr(args, "rebake_female_stems", ""):
            raw_arg = args.rebake_female_stems.strip()
            if os.path.isfile(raw_arg):
                rebake_f_stems = [x.strip().lower() for x in Path(raw_arg).read_text(encoding="utf-8-sig").splitlines() if x.strip()]
            else:
                rebake_f_stems = [x.strip().lower() for x in raw_arg.split(",") if x.strip()]

        rebake_b_stems: list[str] = []
        if getattr(args, "rebake_body_stems", ""):
            raw_arg = args.rebake_body_stems.strip()
            if os.path.isfile(raw_arg):
                rebake_b_stems = [x.strip().lower() for x in Path(raw_arg).read_text(encoding="utf-8-sig").splitlines() if x.strip()]
            else:
                rebake_b_stems = [x.strip().lower() for x in raw_arg.split(",") if x.strip()]

        if rebake_b_stems:
            cand_pairs = (([(0, st) for st in rebake_b_stems], len(rebake_b_stems)),)
        elif rebake_f_stems:
            cand_pairs = (([], 0), ([(0, st) for st in rebake_f_stems], len(rebake_f_stems)))
        else:
            lim = args.limit_body if args.limit_body > 0 else 170
            half = lim // 2
            cand_pairs = ((male_cands, half), (female_cands, lim - half))
        for cand_list, target_cnt in cand_pairs:
            added_cnt = 0
            for _, st in cand_list:
                if added_cnt >= target_cnt:
                    break
                res = extract_piece_meshes(f"{st}.cps")
                if not res:
                    continue
                sk_stem, frames, sub_meshes = res
                is_female = (sk_stem == "b_w")
                orig_st = sanitize_ue_name(body_orig_names.get(st, st))
                if is_female:
                    ue_name = f"SKM_FArmor_Cps_{orig_st}"
                    ue_base = f"/Game/RanChars/ArmorFemale/{ue_name}"
                    ue_skel_dir = f"{ue_base}/{ue_name}/SkeletalMeshes"
                    target_skel = FEMALE_SKEL_ASSET
                    scale_cm = FEMALE_SCALE_CM
                    gender = "F"
                else:
                    ue_name = f"SKM_Armor_Cps_{orig_st}"
                    ue_base = f"/Game/RanChars/Armor/{ue_name}"
                    ue_skel_dir = f"{ue_base}/{ue_name}/SkeletalMeshes"
                    target_skel = MALE_SKEL_ASSET
                    scale_cm = MALE_SCALE_CM
                    gender = "M"
                fbx_p = str(fbx_dir / f"{ue_name}.fbx")
                body_jobs.append({
                    "category": "BODY",
                    "cps_stem": st,
                    "ue_name": ue_name,
                    "ue_base": ue_base,
                    "ue_skel_dir": ue_skel_dir,
                    "target_skel": target_skel,
                    "is_female": is_female,
                    "scale_cm": scale_cm,
                    "fbx_path": fbx_p,
                    "frames": frames,
                    "meshes": sub_meshes,
                })
                body_cps_to_asset[st] = (ue_name, gender)
                added_cnt += 1

    # 3. WEAPON (~170 curated unmapped weapons across archetypes)
    weapon_jobs: list[dict] = []
    weapon_cps_to_asset: dict[str, str] = {}
    if "WEAPON" in cats_wanted:
        weap_items: dict[str, list[str]] = {}
        weap_counts: dict[str, int] = {}
        for k, c, a, cat in tsv_rows:
            if cat == "WEAPON" and not a and c:
                st = Path(c).stem.lower()
                if f"{st}.cps" not in skin_idx or is_likely_body_not_weapon(st):
                    continue
                weap_counts[st] = weap_counts.get(st, 0) + 1
                nm = isf.get(k, {}).get("name", "")
                if nm:
                    weap_items.setdefault(st, []).append(nm)
        # Round-robin across archetypes so all archetypes get covered
        by_arch: dict[str, list[tuple[int, str]]] = {}
        for st, cnt in weap_counts.items():
            arch = infer_weapon_archetype(st, weap_items.get(st, []))
            by_arch.setdefault(arch, []).append((cnt, st))
        for arch in by_arch:
            by_arch[arch].sort(key=lambda x: (-x[0], x[1]))
        lim = args.limit_weapon if args.limit_weapon > 0 else 170
        idx_map = {a: 0 for a in by_arch}
        arch_order = sorted(by_arch.keys())
        while len(weapon_jobs) < lim:
            added = False
            for arch in arch_order:
                if len(weapon_jobs) >= lim:
                    break
                while idx_map[arch] < len(by_arch[arch]):
                    _, st = by_arch[arch][idx_map[arch]]
                    idx_map[arch] += 1
                    res = extract_piece_meshes(f"{st}.cps")
                    if not res:
                        continue
                    sk_stem, frames, sub_meshes = res
                    _, bw = get_skel(sk_stem) or (frames, {})
                    w_cnt = {}
                    for sm in sub_meshes:
                        for bname, vl in sm.get("weights", {}).items():
                            w_cnt[bname] = w_cnt.get(bname, 0) + len(vl)
                    dom_bone = max(w_cnt.items(), key=lambda x: x[1])[0] if w_cnt else ""
                    bone_dx = bw.get(dom_bone) or bw.get("Bip01_R_Hand") or bw.get("Bip01_L_Hand")
                    ue_name = f"SM_Weap_{sanitize_ue_name(st)}"
                    fbx_p = str(fbx_dir / f"{ue_name}.fbx")
                    weapon_jobs.append({
                        "category": "WEAPON",
                        "cps_stem": st,
                        "archetype": arch,
                        "ue_name": ue_name,
                        "ue_dir": "/Game/RanChars/Weapons/Skins",
                        "fbx_path": fbx_p,
                        "scale_cm": 20.0,
                        "hand_mat_dx": list(bone_dx) if bone_dx else None,
                        "meshes": sub_meshes,
                    })
                    weapon_cps_to_asset[st] = ue_name
                    added = True
                    break
            if not added:
                break

    # 4. WING (~14-16 distinct real textured wings/capes, mapping all 111 SuitType==23 rows)
    wing_jobs: list[dict] = []
    wing_item_map: dict[str, tuple[str, str]] = {}  # "mid,sid" -> (cps_name, asset_name)
    if "WING" in cats_wanted:
        wing_rows = [(k, v) for k, v in isf.items() if v["suit_type"] == 23]
        cape_rows = [
            (k, v) for k, v in isf.items()
            if v["suit_type"] != 23 and any(t in " ".join(v["wear_r"] + v["wear_l"]).lower() for t in ("wing", "cape", "guardian"))
        ]
        # Group files by gender-stripped visual group, preferring real 3D textured wings/capes
        group_to_rep: dict[str, str] = {}
        file_to_group: dict[str, str] = {}
        for _, v in wing_rows + cape_rows:
            for wf in v["wear_r"] + v["wear_l"]:
                if not wf:
                    continue
                wfl = wf.lower()
                grp = strip_gender_tag(wfl)
                file_to_group[wfl] = grp
                if grp not in group_to_rep or wfl.endswith(".cps"):
                    group_to_rep[grp] = wfl

        # Also check extra real wing .aps/.cps directly in SkinObject.rcc if needed
        for sk_fn in sorted(skin_idx):
            if sk_fn.endswith(".aps") and any(t in sk_fn for t in ("bgt_aion_wing_", "angel_wings_", "belt_wingcostume", "ajl_cos_sesshomaru_cape", "backpack_mir4_")):
                grp = strip_gender_tag(sk_fn)
                if grp not in group_to_rep:
                    group_to_rep[grp] = sk_fn

        def wing_group_priority(g: str) -> tuple[int, str]:
            rep = group_to_rep[g]
            if any(bad in g for bad in ("admin_badge", "guild_leader", "streamer_badge", "aura_eff_")):
                return (3, g)
            if "guardian" in g or "wing" in g:
                return (0, g)
            if "cape" in g or "emblem" in g:
                return (1, g)
            return (2, g)

        lim = args.limit_wing if args.limit_wing > 0 else 16
        sorted_groups = sorted(group_to_rep.keys(), key=wing_group_priority)
        grp_to_asset: dict[str, str] = {}
        for grp in sorted_groups:
            if len(wing_jobs) >= lim:
                break
            rep = group_to_rep[grp]
            if rep not in skin_idx:
                continue
            pieces_meshes: list[dict] = []
            skel_ref = "b_m.x"
            scale_mult = 1.0
            if rep.endswith((".cps", ".aps")):
                r = extract_piece_meshes(rep)
                if r:
                    skel_ref, _, pieces_meshes = r
            elif rep.endswith(".abl"):
                abl = parse_abl_bytes(skin_zf.read(skin_idx[rep]), scd, keys, aes)
                if abl and abl["abf"].lower() in skin_idx:
                    abf = parse_abf_bytes(skin_zf.read(skin_idx[abl["abf"].lower()]), scd, keys, aes)
                    if abf:
                        scale_mult = abf["scale"]
                        for pf in abf["pieces"]:
                            r = extract_piece_meshes(pf, default_skel=abf["skel"] or "b_m.x")
                            if r:
                                skel_ref = r[0]
                                pieces_meshes.extend(r[2])
            if not pieces_meshes:
                continue
            # Filter out dummy particle-box proxies (effect_bob / Box01 with no textures)
            total_verts = sum(len(m["verts"]) for m in pieces_meshes)
            has_real_tex = any(rm["png_path"] for m in pieces_meshes for rm in m["resolved_mats"])
            if total_verts < 40 and not has_real_tex:
                continue
            if not has_real_tex:
                continue
            _, bw = get_skel(skel_ref) or ([], {})
            spine2_dx = bw.get("Bip01_Spine2") or bw.get("Bip01_Pelvis")
            ue_name = f"SM_Wing_{grp}"
            wing_jobs.append({
                "category": "WING",
                "cps_stem": grp,
                "ue_name": ue_name,
                "ue_dir": "/Game/RanChars/Accessories",
                "fbx_path": str(fbx_dir / f"{ue_name}.fbx"),
                "scale_cm": 20.0 * scale_mult,
                "anchor_dx": [spine2_dx[12], spine2_dx[13], spine2_dx[14]] if spine2_dx else [0.0, 0.0, 0.0],
                "meshes": pieces_meshes,
            })
            grp_to_asset[grp] = ue_name

        fallback_wing = next(iter(grp_to_asset.values()), "SM_RanWings_Phoenix")
        for k, v in wing_rows:
            non_empty = [w for w in v["wear_r"] + v["wear_l"] if w]
            rep_w = non_empty[0] if non_empty else ""
            grp = file_to_group.get(rep_w.lower(), "") if rep_w else ""
            asset = grp_to_asset.get(grp, fallback_wing)
            wing_item_map[k] = (rep_w or "SM_RanWings_Phoenix", asset)

    # 5. VEHICLE (~16 distinct vehicles from item.isf ItemType == 45, mapping all 167 rows)
    veh_jobs: list[dict] = []
    veh_item_map: dict[str, tuple[str, str]] = {}
    if "VEHICLE" in cats_wanted:
        veh_rows = [(k, v) for k, v in isf.items() if v["item_type"] == 45]
        # Prefer distinct vehicle types / top counts
        rep_counts: dict[str, int] = {}
        for _, v in veh_rows:
            non_empty = [w.lower() for w in v["wear_r"] + v["wear_l"] if w]
            if non_empty:
                rep_counts[non_empty[0]] = rep_counts.get(non_empty[0], 0) + 1
        # Deduplicate color variants by base prefix so we get varied hulls
        veh_lim = args.limit_vehicle if args.limit_vehicle > 0 else 16
        seen_hull: set[str] = set()
        ordered_veh_cands: list[str] = []
        for wf, _ in sorted(rep_counts.items(), key=lambda x: (-x[1], x[0])):
            if wf not in skin_idx:
                continue
            hull_key = "_".join(Path(wf).stem.lower().split("_")[:3])
            if hull_key in seen_hull and len(rep_counts) > 20:
                continue
            seen_hull.add(hull_key)
            ordered_veh_cands.append(wf)
        for wf, _ in sorted(rep_counts.items(), key=lambda x: (-x[1], x[0])):
            if wf in skin_idx and wf not in ordered_veh_cands:
                ordered_veh_cands.append(wf)

        veh_file_to_asset: dict[str, str] = {}
        for wf in ordered_veh_cands:
            if len(veh_jobs) >= veh_lim:
                break
            pieces_meshes: list[dict] = []
            scale_mult = 1.0
            if wf.endswith(".vcf"):
                vcf = parse_vcf_bytes(skin_zf.read(skin_idx[wf]), scd, keys, aes)
                if vcf:
                    scale_mult = vcf["scale"]
                    for pf in vcf["pieces"]:
                        r = extract_piece_meshes(pf, default_skel=vcf["skel"] or "b_m.x")
                        if r:
                            pieces_meshes.extend(r[2])
            elif wf.endswith(".cps"):
                r = extract_piece_meshes(wf)
                if r:
                    pieces_meshes.extend(r[2])
            if not pieces_meshes:
                continue
            stem_clean = sanitize_ue_name(Path(wf).stem)
            ue_name = f"SM_Vehicle_{stem_clean}"
            veh_jobs.append({
                "category": "VEHICLE",
                "cps_stem": Path(wf).stem.lower(),
                "ue_name": ue_name,
                "ue_dir": "/Game/RanChars/Accessories",
                "fbx_path": str(fbx_dir / f"{ue_name}.fbx"),
                "scale_cm": 20.0 * scale_mult,
                "meshes": pieces_meshes,
            })
            veh_file_to_asset[wf] = ue_name

        fallback_veh = next(iter(veh_file_to_asset.values()), "SM_RanVehicle_Bike")
        for k, v in veh_rows:
            non_empty = [w for w in v["wear_r"] + v["wear_l"] if w]
            rep_w = non_empty[0] if non_empty else ""
            asset = veh_file_to_asset.get(rep_w.lower(), "")
            if not asset and rep_w:
                # Match by hull prefix if color variant wasn't in top 16
                hull_key = "_".join(Path(rep_w).stem.lower().split("_")[:3])
                for vf, va in veh_file_to_asset.items():
                    if Path(vf).stem.lower().startswith(hull_key):
                        asset = va
                        break
            if not asset:
                asset = fallback_veh
            veh_item_map[k] = (rep_w or "Vehicle_skeleton_Bike.vcf", asset)

    skin_zf.close()

    # Emit Blender job & invoke Blender 5.2.2 LTS
    bjob = {
        "tex_converts": list(tex_converts.values()),
        "static_jobs": head_jobs + weapon_jobs + wing_jobs + veh_jobs,
        "body_jobs": body_jobs,
    }
    bjob_path = stage_dir / "blender_phase_d_job.json"
    bjob_path.write_text(json.dumps(bjob), encoding="utf-8")

    print(
        f"[PhaseDStage] HEAD={len(head_jobs)} BODY_new={len(body_jobs)} (existing={len(existing_armor_m)+len(existing_armor_f)}) "
        f"WEAPON={len(weapon_jobs)} WING={len(wing_jobs)} VEHICLE={len(veh_jobs)} Textures={len(tex_converts)}"
    )

    cmd = [
        str(args.blender), "--background",
        "--python", str(Path(__file__).resolve()),
        "--", "--blender-worker", str(bjob_path),
    ]
    res = subprocess.run(cmd, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"Blender Phase D worker failed with exit code {res.returncode}")

    alpha_meta_path = stage_dir / "tex_alpha_meta.json"
    alpha_meta = json.loads(alpha_meta_path.read_text(encoding="utf-8")) if alpha_meta_path.exists() else {}

    def build_mat_slots(meshes: list[dict], tex_ue_dir: str, mi_prefix: str) -> list[dict]:
        slots = []
        seen = set()
        for sm in meshes:
            for m in sm["resolved_mats"]:
                ts = m["tex_stem"]
                slot_name = f"M_{ts}"
                if slot_name not in seen:
                    seen.add(slot_name)
                    png_p = m["png_path"] if (m["png_path"] and os.path.isfile(m["png_path"])) else None
                    slots.append({
                        "slot_name": slot_name,
                        "tex_stem": ts,
                        "tex_ue_dir": tex_ue_dir,
                        "tex_name": f"T_{ts}",
                        "mi_name": f"{mi_prefix}_{ts}",
                        "png_path": png_p,
                        "masked": bool(alpha_meta.get(ts, False) or (m["flags"] & 0x1)),
                    })
        return slots

    ue_static = []
    for sj in bjob["static_jobs"]:
        cat = sj["category"]
        if cat in ("HEAD", "WEAPON"):
            tex_dir_ue = "/Game/RanChars/Gear/Textures"
            mi_pref = "MI_Gear"
        else:
            tex_dir_ue = "/Game/RanChars/Accessories/Textures"
            mi_pref = "MI_Acc"
        ue_static.append({
            "category": cat,
            "cps_stem": sj["cps_stem"],
            "ue_name": sj["ue_name"],
            "ue_dir": sj["ue_dir"],
            "fbx_path": sj["fbx_path"],
            "mat_slots": build_mat_slots(sj["meshes"], tex_dir_ue, mi_pref),
        })

    ue_body = []
    for bj in body_jobs:
        ue_body.append({
            "cps_stem": bj["cps_stem"],
            "ue_name": bj["ue_name"],
            "ue_base": bj["ue_base"],
            "ue_skel_dir": bj["ue_skel_dir"],
            "target_skel": bj["target_skel"],
            "fbx_path": bj["fbx_path"],
            "mat_slots": build_mat_slots(bj["meshes"], bj["ue_base"], f"MI_{bj['ue_name']}"),
        })

    manifest = {
        "skip_tsv_update": bool(getattr(args, "rebake_female_stems", "") or getattr(args, "rebake_body_stems", "")),
        "static_assets": ue_static,
        "body_assets": ue_body,
        "item_mappings": {
            "head": head_cps_to_asset,
            "body": {k: v[0] for k, v in body_cps_to_asset.items()},
            "weapon": weapon_cps_to_asset,
            "wing": wing_item_map,
            "vehicle": veh_item_map,
        },
    }
    (stage_dir / "ue_phase_d_manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(f"[PhaseDStage OK] Static={len(ue_static)} Body={len(ue_body)} -> {stage_dir / 'ue_phase_d_manifest.json'}")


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

    # 1. Convert textures via Blender image API + detect alpha cutout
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
                min_a = 1.0
                for i in range(3, len(px), step):
                    if px[i] < min_a:
                        min_a = px[i]
                    if min_a < 0.85:
                        has_cutout = True
                        break
            alpha_meta[ts] = has_cutout
            img.filepath_raw = dst
            img.file_format = "PNG"
            img.save()
            bpy.data.images.remove(img)
        except Exception as e:
            print(f"[PhaseDTexWarn] {src}: {e}")
            alpha_meta[ts] = False

    (stage_dir / "tex_alpha_meta.json").write_text(json.dumps(alpha_meta), encoding="utf-8")

    def reset_scene():
        bpy.ops.wm.read_factory_settings(use_empty=True)
        sc = bpy.context.scene
        sc.unit_settings.system = "METRIC"
        sc.unit_settings.scale_length = 0.01
        return sc

    def create_mesh_object(name: str, verts_bl: list[tuple[float, float, float]], meshes: list[dict], v_offsets: list[int], obj_data_name: str):
        all_faces: list[tuple[int, ...]] = []
        all_uvs: list[tuple[float, float]] = []
        all_face_mat_idxs: list[int] = []
        mat_slot_map: dict[str, int] = {}

        md = bpy.data.meshes.new(obj_data_name)
        for mi_m, sm in enumerate(meshes):
            v_off = v_offsets[mi_m]
            all_uvs.extend(sm["uvs"])
            local_to_global: dict[int, int] = {}
            for li, rm in enumerate(sm["resolved_mats"]):
                sn = f"M_{rm['tex_stem']}"
                if sn not in mat_slot_map:
                    mat_slot_map[sn] = len(md.materials)
                    md.materials.append(bpy.data.materials.new(name=sn))
                local_to_global[li] = mat_slot_map[sn]
            for fi, fverts in enumerate(sm["faces"]):
                if len(fverts) < 3:
                    continue
                lmat = sm["face_mats"][fi] if fi < len(sm["face_mats"]) else 0
                gmat = local_to_global.get(lmat, 0)
                v0 = fverts[0] + v_off
                for k in range(1, len(fverts) - 1):
                    v1 = fverts[k] + v_off
                    v2 = fverts[k + 1] + v_off
                    if len({v0, v1, v2}) == 3:
                        all_faces.append((v0, v2, v1))
                        all_face_mat_idxs.append(gmat)

        md.from_pydata(verts_bl, [], all_faces)
        if md.polygons:
            uv_layer = md.uv_layers.new(name="UVMap")
            for poly, gmat in zip(md.polygons, all_face_mat_idxs):
                poly.material_index = gmat
                poly.use_smooth = True
                for li in poly.loop_indices:
                    vi = md.loops[li].vertex_index
                    if vi < len(all_uvs):
                        u, v = all_uvs[vi]
                        uv_layer.data[li].uv = (u, 1.0 - v)
        md.validate(verbose=False)
        md.update()
        obj = bpy.data.objects.new(name, md)
        bpy.context.scene.collection.objects.link(obj)
        return obj

    # 2. Static meshes (HEAD, WEAPON, WING, VEHICLE)
    for sj in job["static_jobs"]:
        reset_scene()
        cat = sj["category"]
        sc = sj["scale_cm"]
        verts_bl: list[tuple[float, float, float]] = []
        v_offsets: list[int] = []

        if cat == "HEAD":
            hm = sj["head_mat_dx"]
            hx, hy, hz = hm[12], hm[13], hm[14]
            rx = (hm[0], hm[1], hm[2])
            ry = (hm[4], hm[5], hm[6])
            rz = (hm[8], hm[9], hm[10])
            for sm in sj["meshes"]:
                v_offsets.append(len(verts_bl))
                for vx, vy, vz in sm["verts"]:
                    dx, dy, dz = vx - hx, vy - hy, vz - hz
                    lx = dx * rx[0] + dy * rx[1] + dz * rx[2]
                    ly = dx * ry[0] + dy * ry[1] + dz * ry[2]
                    lz = dx * rz[0] + dy * rz[1] + dz * rz[2]
                    verts_bl.append((sc * lx, sc * lz, sc * ly))
        elif cat == "WEAPON":
            # Transform relative to hand bone DX pos (or bbox center), align primary extent along archetype axis
            raw_pts = [v for sm in sj["meshes"] for v in sm["verts"]]
            if not raw_pts:
                continue
            hm = sj.get("hand_mat_dx")
            if hm:
                ox, oy, oz = hm[12], hm[13], hm[14]
            else:
                ox = 0.5 * (min(v[0] for v in raw_pts) + max(v[0] for v in raw_pts))
                oy = 0.5 * (min(v[1] for v in raw_pts) + max(v[1] for v in raw_pts))
                oz = 0.5 * (min(v[2] for v in raw_pts) + max(v[2] for v in raw_pts))
            # Convert to Blender axis (x, z, y) around hand origin
            pts_bl = [(sc * (v[0] - ox), sc * (v[2] - oz), sc * (v[1] - oy)) for v in raw_pts]
            ex = max(p[0] for p in pts_bl) - min(p[0] for p in pts_bl)
            ey = max(p[1] for p in pts_bl) - min(p[1] for p in pts_bl)
            ez = max(p[2] for p in pts_bl) - min(p[2] for p in pts_bl)
            arch = sj.get("archetype", "sword")
            want_axis = "Z" if arch in ("sword", "dagger", "scythe") else ("X" if arch == "glove" else "Y")
            max_axis = max(("X", ex), ("Y", ey), ("Z", ez), key=lambda t: t[1])[0]

            # Pure orthogonal rotation preserving determinant = +1 so outward normals never invert
            def rot_weap(x: float, y: float, z: float) -> tuple[float, float, float]:
                if max_axis == want_axis:
                    return (x, y, z)
                if max_axis == "Y" and want_axis == "Z":
                    return (x, -z, y)
                if max_axis == "X" and want_axis == "Z":
                    return (-z, y, x)
                if max_axis == "Z" and want_axis == "Y":
                    return (x, z, -y)
                if max_axis == "X" and want_axis == "Y":
                    return (-y, x, z)
                if max_axis == "Y" and want_axis == "X":
                    return (y, -x, z)
                if max_axis == "Z" and want_axis == "X":
                    return (z, y, -x)
                return (x, y, z)

            r_pts = [rot_weap(*p) for p in pts_bl]
            # Shift grip end near origin matching SM_Gear_* conventions
            min_z = min(p[2] for p in r_pts)
            cx = 0.5 * (min(p[0] for p in r_pts) + max(p[0] for p in r_pts))
            cy = 0.5 * (min(p[1] for p in r_pts) + max(p[1] for p in r_pts))
            cz = 0.5 * (min(p[2] for p in r_pts) + max(p[2] for p in r_pts))
            shift_z = -min_z if want_axis == "Z" else -cz
            for sm in sj["meshes"]:
                v_offsets.append(len(verts_bl))
                for vx, vy, vz in sm["verts"]:
                    rx, ry, rz = rot_weap(sc * (vx - ox), sc * (vz - oz), sc * (vy - oy))
                    verts_bl.append((rx - cx, ry - cy, rz + shift_z))
        elif cat == "WING":
            ax, ay, az = sj["anchor_dx"]
            # In Blender before rotation: wingspan is along X (dx X), front/back along Y (dx Z), up along Z (dx Y).
            # SM_RanWings_Phoenix has wingspan along Y! Rotate -90 around Z: (x, y, z) -> (y, -x, z) (det=+1).
            pts_tmp = [(sc * (v[2] - az), -sc * (v[0] - ax), sc * (v[1] - ay)) for sm in sj["meshes"] for v in sm["verts"]]
            min_z = min(p[2] for p in pts_tmp) if pts_tmp else 0.0
            for sm in sj["meshes"]:
                v_offsets.append(len(verts_bl))
                for vx, vy, vz in sm["verts"]:
                    verts_bl.append((sc * (vz - az), -sc * (vx - ax), sc * (vy - ay) - min_z))
        else:  # VEHICLE
            pts_tmp = [(sc * v[0], sc * v[2], sc * v[1]) for sm in sj["meshes"] for v in sm["verts"]]
            if not pts_tmp:
                continue
            cx = 0.5 * (min(p[0] for p in pts_tmp) + max(p[0] for p in pts_tmp))
            cy = 0.5 * (min(p[1] for p in pts_tmp) + max(p[1] for p in pts_tmp))
            min_z = min(p[2] for p in pts_tmp)
            # Ensure length is along Y (matching SM_RanVehicle_Bike)
            ex = max(p[0] for p in pts_tmp) - min(p[0] for p in pts_tmp)
            ey = max(p[1] for p in pts_tmp) - min(p[1] for p in pts_tmp)
            swap_xy = ex > ey
            for sm in sj["meshes"]:
                v_offsets.append(len(verts_bl))
                for vx, vy, vz in sm["verts"]:
                    px, py, pz = sc * vx - cx, sc * vz - cy, sc * vy - min_z
                    if swap_xy:
                        px, py = -py, px
                    verts_bl.append((px, py, pz))

        obj = create_mesh_object(sj["ue_name"], verts_bl, sj["meshes"], v_offsets, f"{sj['ue_name']}_Data")
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.export_scene.fbx(
            filepath=sj["fbx_path"],
            use_selection=True,
            object_types={"MESH"},
            global_scale=1.0,
            apply_unit_scale=True,
            apply_scale_options="FBX_SCALE_NONE",
            axis_forward="-Y",
            axis_up="Z",
            mesh_smooth_type="FACE",
        )

    # 3. Skeletal BODY armor meshes (SKM_Armor_Cps_* / SKM_FArmor_Cps_*)
    for bj in job["body_jobs"]:
        scene = reset_scene()
        sc = bj["scale_cm"]
        frames = bj["frames"]
        is_female = bj["is_female"]
        gkey = "F" if is_female else "M"
        mb = MASTER_BONES[gkey]
        off_x, off_y, off_z = BODY_OFFSET_UE[gkey]
        sp_ue, _, sc_root = mb["Scene_Root"]
        scene_pos_bl = mathutils.Vector((sp_ue[0], -sp_ue[1], sp_ue[2]))

        # Map non-core helper bones to nearest allowed player bone ancestor
        f_by_name = {f["name"]: i for i, f in enumerate(frames)}
        bone_remap: dict[str, str] = {}
        for f in frames:
            cur_i = f_by_name[f["name"]]
            mapped = "Bip01_Pelvis"
            visited = set()
            while cur_i >= 0 and cur_i not in visited:
                visited.add(cur_i)
                cn = frames[cur_i]["name"]
                if cn in mb:
                    mapped = cn
                    break
                cur_i = frames[cur_i]["parent_index"]
            bone_remap[f["name"]] = mapped

        # Build armature matching SKM_RanPlayer_Master / SKM_RanPlayer_Female RefPose bit-for-bit
        # EditBones sit in unscaled local space of Armature (arm_obj carries scene_pos_bl & sc_root)
        arm_data = bpy.data.armatures.new("ArmatureData")
        arm_obj = bpy.data.objects.new("Armature", arm_data)
        scene.collection.objects.link(arm_obj)
        bpy.context.view_layer.objects.active = arm_obj
        bpy.ops.object.mode_set(mode="EDIT")
        ebs = {}
        bone_world_bl: dict[str, mathutils.Vector] = {}
        for idx, f in enumerate(frames):
            bn = f["name"]
            if bn not in mb:
                continue
            p_ue, q_ue, _ = mb[bn]
            t_bl = mathutils.Vector((p_ue[0], -p_ue[1], p_ue[2]))
            bone_world_bl[bn] = t_bl
            q_bl = mathutils.Quaternion((q_ue[3], -q_ue[0], q_ue[1], -q_ue[2])).normalized()
            head = (t_bl - scene_pos_bl) / sc_root
            rot3 = q_bl.to_matrix()
            eb = arm_data.edit_bones.new(bn)
            eb.head = head
            eb.tail = head + (rot3 @ mathutils.Vector((0.0, 1.0, 0.0))) * 5.0
            eb.align_roll(rot3 @ mathutils.Vector((0.0, 0.0, 1.0)))
            ebs[idx] = eb
        for idx, eb in ebs.items():
            p_idx = frames[idx]["parent_index"]
            while p_idx >= 0 and p_idx not in ebs:
                p_idx = frames[p_idx]["parent_index"]
            if p_idx >= 0 and p_idx in ebs:
                eb.parent = ebs[p_idx]
            eb.use_connect = False
        bpy.ops.object.mode_set(mode="OBJECT")
        arm_obj.location = scene_pos_bl
        arm_obj.scale = (sc_root, sc_root, sc_root)

        verts_bl: list[tuple[float, float, float]] = []
        verts_world_bl: list[mathutils.Vector] = []
        v_offsets: list[int] = []
        bone_vert_weights: dict[str, dict[int, float]] = {}
        for sm in bj["meshes"]:
            v_off = len(verts_bl)
            v_offsets.append(v_off)
            for vx, vy, vz in sm["verts"]:
                # UE5 pos = (sc*vx + off_x, -(sc*vz) + off_y, sc*vy + off_z) -> BL = (ue_x, -ue_y, ue_z)
                v_w = mathutils.Vector((sc * vx + off_x, sc * vz - off_y, sc * vy + off_z))
                verts_world_bl.append(v_w)
                v_loc = (v_w - scene_pos_bl) / sc_root
                verts_bl.append((v_loc.x, v_loc.y, v_loc.z))
            for bname, vw_list in sm["weights"].items():
                target_b = bone_remap.get(bname, bname)
                bmap = bone_vert_weights.setdefault(target_b, {})
                for vi, wgt in vw_list:
                    gvi = vi + v_off
                    bmap[gvi] = bmap.get(gvi, 0.0) + wgt

        # Rigid/unweighted CPS accessories (e.g. bdn0033_u_w): bind to nearest core bone by centroid
        if not bone_vert_weights and verts_world_bl:
            cx = sum(v.x for v in verts_world_bl) / len(verts_world_bl)
            cy = sum(v.y for v in verts_world_bl) / len(verts_world_bl)
            cz = sum(v.z for v in verts_world_bl) / len(verts_world_bl)
            cent = mathutils.Vector((cx, cy, cz))
            nearest_b = min(
                (bn for bn in bone_world_bl if bn not in ("Scene_Root", "Bip01")),
                key=lambda bn: (bone_world_bl[bn] - cent).length_squared,
                default="Bip01_Pelvis",
            )
            bone_vert_weights[nearest_b] = {vi: 1.0 for vi in range(len(verts_bl))}

        mesh_obj = create_mesh_object(bj["ue_name"], verts_bl, bj["meshes"], v_offsets, f"{bj['ue_name']}_Data")
        for bname, bmap in bone_vert_weights.items():
            vg = mesh_obj.vertex_groups.get(bname) or mesh_obj.vertex_groups.new(name=bname)
            for vi, wgt in bmap.items():
                if wgt > 0.0:
                    vg.add([vi], wgt, "REPLACE")
        mod = mesh_obj.modifiers.new(name="Armature", type="ARMATURE")
        mod.object = arm_obj
        mesh_obj.parent = arm_obj

        bpy.ops.object.select_all(action="DESELECT")
        arm_obj.select_set(True)
        mesh_obj.select_set(True)
        bpy.context.view_layer.objects.active = arm_obj
        bpy.ops.export_scene.fbx(
            filepath=bj["fbx_path"],
            use_selection=True,
            object_types={"ARMATURE", "MESH"},
            global_scale=1.0,
            apply_unit_scale=True,
            apply_scale_options="FBX_SCALE_NONE",
            axis_forward="-Y",
            axis_up="Z",
            add_leaf_bones=False,
            mesh_smooth_type="FACE",
            bake_anim=False,
        )


# ---------------------------------------------------------------------------
# UE5 Python Import Phase
# ---------------------------------------------------------------------------

def ue_import_all() -> None:
    import unreal

    root = project_root()
    stage_dir = root / "Saved" / "BlenderExports" / "PhaseD" / "Assets"
    manifest = json.loads((stage_dir / "ue_phase_d_manifest.json").read_text(encoding="utf-8"))

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    eal = unreal.EditorAssetLibrary
    mel = unreal.MaterialEditingLibrary

    m_opaque = unreal.load_asset(MASTER_MAT_OPAQUE)
    m_masked = unreal.load_asset(MASTER_MAT_MASKED)
    if not m_opaque or not m_masked:
        raise RuntimeError("Missing M_RanChar_Skel or M_RanChar_Skel_Masked master material!")
    mi_factory = unreal.MaterialInstanceConstantFactoryNew()

    tex_cache: dict[str, object] = {}
    mi_cache: dict[str, object] = {}

    def ensure_material_slots(mat_slots: list[dict]) -> dict[str, object]:
        slot_mis: dict[str, object] = {}
        for ms in mat_slots:
            t_obj = f"{ms['tex_ue_dir']}/{ms['tex_name']}.{ms['tex_name']}"
            tex = tex_cache.get(t_obj)
            if tex is None:
                if not eal.does_asset_exist(t_obj) and ms["png_path"] and os.path.isfile(ms["png_path"]):
                    tt = unreal.AssetImportTask()
                    tt.filename = ms["png_path"]
                    tt.destination_path = ms["tex_ue_dir"]
                    tt.destination_name = ms["tex_name"]
                    tt.replace_existing = True
                    tt.automated = True
                    tt.save = True
                    asset_tools.import_asset_tasks([tt])
                tex = unreal.load_asset(t_obj) if eal.does_asset_exist(t_obj) else None
                if tex:
                    tex.set_editor_property("srgb", True)
                    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
                    eal.save_asset(t_obj, only_if_is_dirty=False)
                    tex_cache[t_obj] = tex

            mi_obj = f"{ms['tex_ue_dir']}/{ms['mi_name']}.{ms['mi_name']}"
            mi = mi_cache.get(mi_obj)
            if mi is None:
                if not eal.does_asset_exist(mi_obj):
                    mi = asset_tools.create_asset(ms["mi_name"], ms["tex_ue_dir"], unreal.MaterialInstanceConstant, mi_factory)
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
        return slot_mis

    static_ok = 0
    static_fail = 0
    for sj in manifest["static_assets"]:
        fbx = sj["fbx_path"]
        if not os.path.isfile(fbx):
            static_fail += 1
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
        task.destination_path = sj["ue_dir"]
        task.destination_name = sj["ue_name"]
        task.replace_existing = True
        task.automated = True
        task.save = True
        task.options = ui
        asset_tools.import_asset_tasks([task])

        sm_obj = f"{sj['ue_dir']}/{sj['ue_name']}.{sj['ue_name']}"
        sm = unreal.load_asset(sm_obj)
        if not sm:
            static_fail += 1
            continue
        slot_mis = ensure_material_slots(sj["mat_slots"])
        if slot_mis:
            mats = list(sm.static_materials)
            for idx, m in enumerate(mats):
                sname = str(m.material_slot_name)
                mi = slot_mis.get(sname) or next(iter(slot_mis.values()), None)
                if mi:
                    m.material_interface = mi
                    mats[idx] = m
            sm.static_materials = mats
        eal.save_asset(sm_obj, only_if_is_dirty=False)
        static_ok += 1

    body_ok = 0
    body_fail = 0
    for bj in manifest["body_assets"]:
        fbx = bj["fbx_path"]
        if not os.path.isfile(fbx):
            body_fail += 1
            continue
        skel_obj = unreal.load_asset(bj["target_skel"])
        if not skel_obj:
            raise RuntimeError(f"Missing target skeleton: {bj['target_skel']}")
        ui = unreal.FbxImportUI()
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
        ui.import_mesh = True
        ui.import_as_skeletal = True
        ui.import_animations = False
        ui.import_materials = False
        ui.import_textures = False
        ui.skeleton = skel_obj
        if ui.skeletal_mesh_import_data:
            if hasattr(ui.skeletal_mesh_import_data, "import_morph_targets"):
                ui.skeletal_mesh_import_data.import_morph_targets = False
            if hasattr(ui.skeletal_mesh_import_data, "update_skeleton_reference_pose"):
                ui.skeletal_mesh_import_data.update_skeleton_reference_pose = False

        task = unreal.AssetImportTask()
        task.filename = fbx
        task.destination_path = bj["ue_skel_dir"]
        task.destination_name = bj["ue_name"]
        task.replace_existing = True
        task.automated = True
        task.save = True
        task.options = ui
        asset_tools.import_asset_tasks([task])

        skm_obj = f"{bj['ue_skel_dir']}/{bj['ue_name']}.{bj['ue_name']}"
        skm = unreal.load_asset(skm_obj)
        if not skm:
            body_fail += 1
            continue
        slot_mis = ensure_material_slots(bj["mat_slots"])
        if slot_mis:
            mats = list(skm.materials)
            for idx, m in enumerate(mats):
                sname = str(m.material_slot_name)
                mi = slot_mis.get(sname) or next(iter(slot_mis.values()), None)
                if mi:
                    m.material_interface = mi
                    mats[idx] = m
            skm.materials = mats
        eal.save_asset(skm_obj, only_if_is_dirty=False)
        body_ok += 1

    if manifest.get("skip_tsv_update"):
        unreal.log(
            f"[PhaseDUE OK] StaticImported={static_ok} (fail={static_fail}) BodyImported={body_ok} (fail={body_fail}) "
            f"(skip_tsv_update=True)"
        )
        return

    # Update Content/RanData/ItemCpsMap.tsv ONLY for verified assets on disk
    def verified_head(name: str) -> bool:
        return bool(name and eal.does_asset_exist(f"/Game/RanChars/Gear/{name}.{name}"))

    def verified_weap(name: str) -> bool:
        return bool(name and eal.does_asset_exist(f"/Game/RanChars/Weapons/Skins/{name}.{name}"))

    def verified_acc(name: str) -> bool:
        return bool(name and eal.does_asset_exist(f"/Game/RanChars/Accessories/{name}.{name}"))

    def verified_body(name: str) -> bool:
        if not name:
            return False
        if name.startswith("SKM_FArmor_Cps_"):
            return bool(eal.does_asset_exist(f"/Game/RanChars/ArmorFemale/{name}/{name}/SkeletalMeshes/{name}.{name}"))
        return bool(eal.does_asset_exist(f"/Game/RanChars/Armor/{name}/{name}/SkeletalMeshes/{name}.{name}"))

    mp = manifest["item_mappings"]
    head_map = {k: v for k, v in mp["head"].items() if verified_head(v)}
    body_map = {k: v for k, v in mp["body"].items() if verified_body(v)}
    weap_map = {k: v for k, v in mp["weapon"].items() if verified_weap(v)}
    wing_map = {k: (cps, asset) for k, (cps, asset) in mp["wing"].items() if verified_acc(asset)}
    veh_map = {k: (cps, asset) for k, (cps, asset) in mp["vehicle"].items() if verified_acc(asset)}

    tsv_path = root / "Content" / "RanData" / "ItemCpsMap.tsv"
    lines = tsv_path.read_text(encoding="utf-8").splitlines()
    hdr = lines[0]
    out_rows: list[list[str]] = []
    existing_keys: set[str] = set()
    updated = {"HEAD": 0, "BODY": 0, "WEAPON": 0, "WING": 0, "VEHICLE": 0}

    for line in lines[1:]:
        cols = line.split("\t")
        if len(cols) < 4:
            continue
        k, cps_fn, asset_name, cat = cols[0], cols[1], cols[2], cols[3]
        existing_keys.add(k)
        st = Path(cps_fn).stem.lower() if cps_fn else ""
        if k in wing_map:
            cps_fn, asset_name = wing_map[k]
            cat = "WING"
            updated["WING"] += 1
        elif k in veh_map:
            cps_fn, asset_name = veh_map[k]
            cat = "VEHICLE"
            updated["VEHICLE"] += 1
        elif not asset_name:
            if cat == "HEAD" and st in head_map:
                asset_name = head_map[st]
                updated["HEAD"] += 1
            elif cat == "BODY" and st in body_map:
                asset_name = body_map[st]
                updated["BODY"] += 1
            elif cat == "WEAPON" and st in weap_map:
                asset_name = weap_map[st]
                updated["WEAPON"] += 1
        out_rows.append([k, cps_fn, asset_name, cat])

    for k, (cps_fn, asset_name) in sorted(wing_map.items()):
        if k not in existing_keys:
            out_rows.append([k, cps_fn, asset_name, "WING"])
            existing_keys.add(k)
            updated["WING"] += 1
    for k, (cps_fn, asset_name) in sorted(veh_map.items()):
        if k not in existing_keys:
            out_rows.append([k, cps_fn, asset_name, "VEHICLE"])
            existing_keys.add(k)
            updated["VEHICLE"] += 1

    tsv_path.write_text(
        "\n".join([hdr] + ["\t".join(r) for r in out_rows]) + "\n",
        encoding="utf-8",
    )
    unreal.log(
        f"[PhaseDUE OK] StaticImported={static_ok} (fail={static_fail}) BodyImported={body_ok} (fail={body_fail}) "
        f"TotalRows={len(out_rows)} Updated={updated}"
    )


def main() -> None:
    if "--blender-worker" in sys.argv:
        idx = sys.argv.index("--blender-worker")
        run_blender_worker(sys.argv[idx + 1])
        return

    try:
        import unreal  # noqa: F401
        ue_import_all()
        return
    except ImportError:
        pass

    parser = argparse.ArgumentParser(description="Bake Phase D Equipment & Accessories")
    parser.add_argument("--client-root", type=Path, default=DEFAULT_CLIENT_ROOT)
    parser.add_argument("--key-dir", type=Path, default=DEFAULT_KEY_DIR)
    parser.add_argument("--blender", type=Path, default=DEFAULT_BLENDER)
    parser.add_argument("--stage-only", action="store_true")
    parser.add_argument("--ue-import", action="store_true")
    parser.add_argument("--cleanup", action="store_true")
    parser.add_argument("--clean-stage", action="store_true")
    parser.add_argument("--only-categories", type=str, default="HEAD,BODY,WEAPON,WING,VEHICLE")
    parser.add_argument("--limit-head", type=int, default=0)
    parser.add_argument("--limit-body", type=int, default=170)
    parser.add_argument("--limit-weapon", type=int, default=170)
    parser.add_argument("--limit-wing", type=int, default=16)
    parser.add_argument("--limit-vehicle", type=int, default=16)
    parser.add_argument("--rebake-female-stems", type=str, default="")
    parser.add_argument("--rebake-body-stems", type=str, default="")
    args = parser.parse_args()

    if args.cleanup:
        stage_dir = project_root() / "Saved" / "BlenderExports" / "PhaseD" / "Assets"
        if stage_dir.exists():
            shutil.rmtree(stage_dir, ignore_errors=True)
            print(f"[PhaseD] Cleaned {stage_dir}")
        return

    if args.stage_only:
        stage_assets(args)


if __name__ == "__main__":
    main()
