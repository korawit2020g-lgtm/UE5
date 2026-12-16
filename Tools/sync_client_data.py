#!/usr/bin/env python3
"""
UEZEST Milestone 9A — Standalone Client Data Auto-Sync Tool (v3.9.0)

Reads read-only from --client-dir (default D:\\Juver2010\\Client_Slim_20261205) and
loads private key headers read-only at runtime from --key-dir / RAN_KEY_DIR.
Supports --check (read-only verification) and --sync (regression-guarded atomic update).

Zero external .exe or scratch-path dependencies; runs under UE5 Python 3.11.8+.
"""

from __future__ import annotations

import argparse
import ctypes
from ctypes import wintypes
from datetime import datetime, timedelta, timezone
import hashlib
import hmac
import json
import os
import re
import shutil
import struct
import sys
import tempfile
import zipfile


DEFAULT_CLIENT_DIR = r"D:\Juver2010\Client_Slim_20261205"
DEFAULT_KEY_DIR = r"D:\Juver2010\Source\_Private\KeyRotation20261101"
DEFAULT_APP_VERSION = "3.9.0"

# Baseline line-count floors (zero-regression contract across all 19 TSVs)
BASELINE_LINE_FLOORS: dict[str, int] = {
    "ItemStats.tsv": 17420,
    "SkillMeta.tsv": 992,
    "QuestRegistry.tsv": 780,
    "NpcTalkRegistry.tsv": 12302,
    "CrowSaleRegistry.tsv": 3322,
    "CrowSpawnRegistry.tsv": 966,
    "MapRegistry.tsv": 138,
    "ItemNames.tsv": 16674,
    "SkillNames.tsv": 823,
    "CrowNames.tsv": 1223,
    "ItemIcons.tsv": 17419,
    "SkillIcons.tsv": 991,
    "AudioRegistry.tsv": 88,
    "CrowChfMap.tsv": 1329,
    "GateRegistry.tsv": 15,
    "GuiXmlRegistry.tsv": 9129,
    "ItemCpsMap.tsv": 10690,
    "MapLightsRegistry.tsv": 7130,
    "SkillHashes.tsv": 991,
}

CURATED_PRESERVED_TABLES: dict[str, bool] = {
    # filename -> has_header
    "AudioRegistry.tsv": True,
    "CrowChfMap.tsv": True,
    "GuiXmlRegistry.tsv": True,
    "ItemCpsMap.tsv": True,
    "MapLightsRegistry.tsv": True,
    "SkillHashes.tsv": False,
}

# ---------------------------------------------------------------------------
# Public Substitution Tables (Lib_Engine/Common/RCryptByteArray*.h & compbyte)
# Active #else branch for RCryptByteArray2021.h
# ---------------------------------------------------------------------------

COMPBYTE_ARRAY: tuple[int, ...] = (
    0xCD, 0xF0, 0xA2, 0xE2, 0xED, 0x88, 0xE3, 0x98, 0xBC, 0x66, 0xC1, 0x7C, 0xF4, 0xDB, 0x47, 0x96,
    0xF6, 0x6C, 0x5E, 0x11, 0xAF, 0x2F, 0x40, 0x42, 0x41, 0x07, 0xDE, 0x4C, 0x8A, 0x63, 0x4D, 0x51,
    0xC0, 0x9B, 0x38, 0x27, 0x19, 0x03, 0x97, 0x65, 0x3D, 0x44, 0xAC, 0xA7, 0x18, 0xA0, 0x61, 0x13,
    0xB3, 0xB4, 0xC6, 0x21, 0x15, 0xE0, 0xC5, 0x0F, 0x78, 0xC4, 0xEF, 0x2C, 0x53, 0x26, 0x2E, 0x67,
    0x54, 0x5F, 0xD5, 0xC8, 0xAA, 0x17, 0x46, 0x95, 0xA3, 0x94, 0xFB, 0xBA, 0xD3, 0xBD, 0x64, 0x2A,
    0xBF, 0x34, 0x48, 0x35, 0x43, 0xD7, 0xF5, 0xCF, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99, 0x50,
    0x74, 0x72, 0x31, 0x04, 0x58, 0x10, 0x5A, 0x7F, 0xFF, 0xCA, 0x55, 0x37, 0xB2, 0xDD, 0xE5, 0x0A,
    0x0D, 0x69, 0xB1, 0x3A, 0x00, 0x3C, 0xEA, 0x22, 0x32, 0x8D, 0xF2, 0x9C, 0x86, 0x1C, 0xB0, 0x76,
    0x30, 0x01, 0xD2, 0x06, 0xBB, 0x77, 0xF3, 0x80, 0xE8, 0xA6, 0x05, 0xEC, 0x89, 0x49, 0xFD, 0xD9,
    0xD6, 0xD4, 0x45, 0x6F, 0x4F, 0xB8, 0x33, 0x57, 0xD8, 0x87, 0xA8, 0x9E, 0xF9, 0x5C, 0x23, 0xB6,
    0x6B, 0xEB, 0x7E, 0x1F, 0x02, 0xFE, 0x85, 0xE9, 0x12, 0xC9, 0xAE, 0x08, 0x9F, 0x52, 0x25, 0x71,
    0x09, 0x3F, 0x29, 0x68, 0x3B, 0x1A, 0xE7, 0x91, 0x59, 0x7A, 0x6E, 0x8E, 0x56, 0xA4, 0x1D, 0x1E,
    0xA9, 0x9A, 0xDF, 0x70, 0x8C, 0x4E, 0x4B, 0xDC, 0xEE, 0x36, 0x8F, 0xC3, 0x83, 0x82, 0xE4, 0x8B,
    0x79, 0x6D, 0x0C, 0xA1, 0x7D, 0x39, 0x4A, 0xBE, 0xFA, 0xAB, 0xD1, 0xC7, 0x28, 0x7B, 0xCC, 0xF7,
    0xB7, 0xAD, 0x62, 0xB9, 0xD0, 0xF8, 0xF1, 0x0E, 0x1B, 0xCB, 0xDA, 0xE6, 0x2B, 0x60, 0x16, 0xC2,
    0x81, 0x0B, 0x73, 0xA5, 0x20, 0x84, 0x5B, 0x24, 0x9D, 0x75, 0xE1, 0xCE, 0x14, 0x6A, 0x3E, 0xFC,
)

RCRYPT_TABLES: dict[str, tuple[int, ...]] = {
    "OLD": COMPBYTE_ARRAY,
    "ITEM_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x41, 0x07, 0xDE, 0x4C, 0xBC, 0x66, 0xC1, 0x7C, 0xF6, 0x6C, 0x5E, 0x11,
        0xF4, 0xDB, 0x47, 0x96, 0xAF, 0x2F, 0x40, 0x42, 0xED, 0x88, 0xE3, 0x98, 0x19, 0x03, 0x97, 0x65,
        0xB2, 0xDD, 0xE5, 0x0A, 0x32, 0x8D, 0xF2, 0x9C, 0x58, 0x10, 0x5A, 0x7F, 0x0D, 0x69, 0xB1, 0x3A,
        0x74, 0x72, 0x31, 0x04, 0xCD, 0x3C, 0xEA, 0x22, 0xFF, 0xCA, 0x55, 0x37, 0x86, 0x1C, 0xB0, 0x76,
        0xD3, 0xBD, 0x64, 0x2A, 0x90, 0x92, 0x2D, 0xB5, 0xAA, 0x17, 0x46, 0x95, 0xBF, 0x34, 0x48, 0x35,
        0x30, 0x01, 0xD2, 0x06, 0x4F, 0xB8, 0x33, 0x57, 0xE8, 0xA6, 0x05, 0xEC, 0xF9, 0x5C, 0x23, 0xB6,
        0x8A, 0x63, 0x4D, 0x51, 0x18, 0xA0, 0x61, 0x13, 0xB3, 0xB4, 0xC6, 0x21, 0x78, 0xC4, 0xEF, 0x2C,
        0xC0, 0x9B, 0x38, 0x27, 0x15, 0xE0, 0xC5, 0x0F, 0x3D, 0x44, 0xAC, 0xA7, 0x53, 0x26, 0x2E, 0x67,
        0x83, 0x82, 0xE4, 0x8B, 0xFA, 0xAB, 0xD1, 0xC7, 0x8C, 0x4E, 0x4B, 0xDC, 0x79, 0x6D, 0x0C, 0xA1,
        0xA9, 0x9A, 0xDF, 0x70, 0x7D, 0x39, 0x4A, 0xBE, 0xEE, 0x36, 0x8F, 0xC3, 0x28, 0x7B, 0xCC, 0xF7,
        0x2B, 0x60, 0x16, 0xC2, 0x9D, 0x75, 0xE1, 0xCE, 0xD0, 0xF8, 0xF1, 0x0E, 0x81, 0x0B, 0x73, 0xA5,
        0xB7, 0xAD, 0x62, 0xB9, 0x20, 0x84, 0x5B, 0x24, 0x1B, 0xCB, 0xDA, 0xE6, 0x14, 0x6A, 0x3E, 0xFC,
        0x54, 0x5F, 0xD5, 0xC8, 0x43, 0xD7, 0xF5, 0xCF, 0xA3, 0x94, 0xFB, 0xBA, 0x5D, 0x93, 0x99, 0x50,
        0x9F, 0x52, 0x25, 0x71, 0x59, 0x7A, 0x6E, 0x8E, 0x02, 0xFE, 0x85, 0xE9, 0x09, 0x3F, 0x29, 0x68,
        0x6B, 0xEB, 0x7E, 0x1F, 0x3B, 0x1A, 0xE7, 0x91, 0x12, 0xC9, 0xAE, 0x08, 0x56, 0xA4, 0x1D, 0x1E,
        0x89, 0x49, 0xFD, 0xD9, 0xD8, 0x87, 0xA8, 0x9E, 0xBB, 0x77, 0xF3, 0x80, 0xD6, 0xD4, 0x45, 0x6F,
    ),
    "ITEM_VER_2": (
        0x00, 0xF0, 0xA2, 0xE2, 0x9F, 0x52, 0x25, 0x71, 0x8A, 0x63, 0x4D, 0x51, 0x15, 0xE0, 0xC5, 0x0F,
        0x09, 0x3F, 0x29, 0x68, 0xB3, 0xB4, 0xC6, 0x21, 0xD3, 0xBD, 0x64, 0x2A, 0x02, 0xFE, 0x85, 0xE9,
        0xA3, 0x94, 0xFB, 0xBA, 0x78, 0xC4, 0xEF, 0x2C, 0x59, 0x7A, 0x6E, 0x8E, 0x20, 0x84, 0x5B, 0x24,
        0xE8, 0xA6, 0x05, 0xEC, 0xB2, 0xDD, 0xE5, 0x0A, 0x56, 0xA4, 0x1D, 0x1E, 0x81, 0x0B, 0x73, 0xA5,
        0x89, 0x49, 0xFD, 0xD9, 0xB7, 0xAD, 0x62, 0xB9, 0x18, 0xA0, 0x61, 0x13, 0x30, 0x01, 0xD2, 0x06,
        0x86, 0x1C, 0xB0, 0x76, 0xF6, 0x6C, 0x5E, 0x11, 0x3D, 0x44, 0xAC, 0xA7, 0xAF, 0x2F, 0x40, 0x42,
        0x32, 0x8D, 0xF2, 0x9C, 0x83, 0x82, 0xE4, 0x8B, 0xD6, 0xD4, 0x45, 0x6F, 0x19, 0x03, 0x97, 0x65,
        0x4F, 0xB8, 0x33, 0x57, 0x8C, 0x4E, 0x4B, 0xDC, 0x54, 0x5F, 0xD5, 0xC8, 0xBC, 0x66, 0xC1, 0x7C,
        0xF4, 0xDB, 0x47, 0x96, 0xBF, 0x34, 0x48, 0x35, 0xA9, 0x9A, 0xDF, 0x70, 0x12, 0xC9, 0xAE, 0x08,
        0xC0, 0x9B, 0x38, 0x27, 0x43, 0xD7, 0xF5, 0xCF, 0x5D, 0x93, 0x99, 0x50, 0x90, 0x92, 0x2D, 0xB5,
        0xAA, 0x17, 0x46, 0x95, 0xF9, 0x5C, 0x23, 0xB6, 0xFA, 0xAB, 0xD1, 0xC7, 0xBB, 0x77, 0xF3, 0x80,
        0x14, 0x6A, 0x3E, 0xFC, 0xD8, 0x87, 0xA8, 0x9E, 0x28, 0x7B, 0xCC, 0xF7, 0xEE, 0x36, 0x8F, 0xC3,
        0x9D, 0x75, 0xE1, 0xCE, 0xFF, 0xCA, 0x55, 0x37, 0x2B, 0x60, 0x16, 0xC2, 0x79, 0x6D, 0x0C, 0xA1,
        0xED, 0x88, 0xE3, 0x98, 0x7D, 0x39, 0x4A, 0xBE, 0x1B, 0xCB, 0xDA, 0xE6, 0xD0, 0xF8, 0xF1, 0x0E,
        0x3B, 0x1A, 0xE7, 0x91, 0x58, 0x10, 0x5A, 0x7F, 0x53, 0x26, 0x2E, 0x67, 0xCD, 0x3C, 0xEA, 0x22,
        0x74, 0x72, 0x31, 0x04, 0x41, 0x07, 0xDE, 0x4C, 0x0D, 0x69, 0xB1, 0x3A, 0x6B, 0xEB, 0x7E, 0x1F,
    ),
    "ITEM_VER_3": (
        0x00, 0xF0, 0xA2, 0xE2, 0x6B, 0xEB, 0x7E, 0x1F, 0x74, 0x72, 0x31, 0x04, 0x0D, 0x69, 0xB1, 0x3A,
        0x41, 0x07, 0xDE, 0x4C, 0xCD, 0x3C, 0xEA, 0x22, 0x3B, 0x1A, 0xE7, 0x91, 0x53, 0x26, 0x2E, 0x67,
        0x58, 0x10, 0x5A, 0x7F, 0xD0, 0xF8, 0xF1, 0x0E, 0xED, 0x88, 0xE3, 0x98, 0x1B, 0xCB, 0xDA, 0xE6,
        0x7D, 0x39, 0x4A, 0xBE, 0x79, 0x6D, 0x0C, 0xA1, 0x9D, 0x75, 0xE1, 0xCE, 0x2B, 0x60, 0x16, 0xC2,
        0xFF, 0xCA, 0x55, 0x37, 0xEE, 0x36, 0x8F, 0xC3, 0x14, 0x6A, 0x3E, 0xFC, 0x28, 0x7B, 0xCC, 0xF7,
        0xD8, 0x87, 0xA8, 0x9E, 0xBB, 0x77, 0xF3, 0x80, 0xAA, 0x17, 0x46, 0x95, 0xFA, 0xAB, 0xD1, 0xC7,
        0xF9, 0x5C, 0x23, 0xB6, 0x90, 0x92, 0x2D, 0xB5, 0xC0, 0x9B, 0x38, 0x27, 0x5D, 0x93, 0x99, 0x50,
        0x43, 0xD7, 0xF5, 0xCF, 0x12, 0xC9, 0xAE, 0x08, 0xF4, 0xDB, 0x47, 0x96, 0xA9, 0x9A, 0xDF, 0x70,
        0xBF, 0x34, 0x48, 0x35, 0xBC, 0x66, 0xC1, 0x7C, 0x4F, 0xB8, 0x33, 0x57, 0x54, 0x5F, 0xD5, 0xC8,
        0x8C, 0x4E, 0x4B, 0xDC, 0x19, 0x03, 0x97, 0x65, 0x32, 0x8D, 0xF2, 0x9C, 0xD6, 0xD4, 0x45, 0x6F,
        0x83, 0x82, 0xE4, 0x8B, 0xAF, 0x2F, 0x40, 0x42, 0x86, 0x1C, 0xB0, 0x76, 0x3D, 0x44, 0xAC, 0xA7,
        0xF6, 0x6C, 0x5E, 0x11, 0x30, 0x01, 0xD2, 0x06, 0x89, 0x49, 0xFD, 0xD9, 0x18, 0xA0, 0x61, 0x13,
        0xB7, 0xAD, 0x62, 0xB9, 0x81, 0x0B, 0x73, 0xA5, 0xE8, 0xA6, 0x05, 0xEC, 0x56, 0xA4, 0x1D, 0x1E,
        0xB2, 0xDD, 0xE5, 0x0A, 0x20, 0x84, 0x5B, 0x24, 0xA3, 0x94, 0xFB, 0xBA, 0x59, 0x7A, 0x6E, 0x8E,
        0x78, 0xC4, 0xEF, 0x2C, 0x02, 0xFE, 0x85, 0xE9, 0x09, 0x3F, 0x29, 0x68, 0xD3, 0xBD, 0x64, 0x2A,
        0xB3, 0xB4, 0xC6, 0x21, 0x15, 0xE0, 0xC5, 0x0F, 0x9F, 0x52, 0x25, 0x71, 0x8A, 0x63, 0x4D, 0x51,
    ),
    "SKILL_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x41, 0x07, 0xDE, 0x4C, 0xBC, 0x66, 0xC1, 0x7C, 0xF6, 0x6C, 0x5E, 0x11,
        0x54, 0x5F, 0xD5, 0xC8, 0x43, 0xD7, 0xF5, 0xCF, 0xA3, 0x94, 0xFB, 0xBA, 0x5D, 0x93, 0x99, 0x50,
        0x9F, 0x52, 0x25, 0x71, 0x59, 0x7A, 0x6E, 0x8E, 0x02, 0xFE, 0x85, 0xE9, 0x09, 0x3F, 0x29, 0x68,
        0xD3, 0xBD, 0x64, 0x2A, 0x90, 0x92, 0x2D, 0xB5, 0xAA, 0x17, 0x46, 0x95, 0xBF, 0x34, 0x48, 0x35,
        0x74, 0x72, 0x31, 0x04, 0xCD, 0x3C, 0xEA, 0x22, 0xFF, 0xCA, 0x55, 0x37, 0x86, 0x1C, 0xB0, 0x76,
        0x83, 0x82, 0xE4, 0x8B, 0xFA, 0xAB, 0xD1, 0xC7, 0x8C, 0x4E, 0x4B, 0xDC, 0x79, 0x6D, 0x0C, 0xA1,
        0xA9, 0x9A, 0xDF, 0x70, 0x7D, 0x39, 0x4A, 0xBE, 0xEE, 0x36, 0x8F, 0xC3, 0x28, 0x7B, 0xCC, 0xF7,
        0x2B, 0x60, 0x16, 0xC2, 0x9D, 0x75, 0xE1, 0xCE, 0xD0, 0xF8, 0xF1, 0x0E, 0x81, 0x0B, 0x73, 0xA5,
        0xC0, 0x9B, 0x38, 0x27, 0x15, 0xE0, 0xC5, 0x0F, 0x3D, 0x44, 0xAC, 0xA7, 0x53, 0x26, 0x2E, 0x67,
        0xF4, 0xDB, 0x47, 0x96, 0xAF, 0x2F, 0x40, 0x42, 0xED, 0x88, 0xE3, 0x98, 0x19, 0x03, 0x97, 0x65,
        0xB2, 0xDD, 0xE5, 0x0A, 0x32, 0x8D, 0xF2, 0x9C, 0x58, 0x10, 0x5A, 0x7F, 0x0D, 0x69, 0xB1, 0x3A,
        0xB7, 0xAD, 0x62, 0xB9, 0x20, 0x84, 0x5B, 0x24, 0x1B, 0xCB, 0xDA, 0xE6, 0x14, 0x6A, 0x3E, 0xFC,
        0x6B, 0xEB, 0x7E, 0x1F, 0x3B, 0x1A, 0xE7, 0x91, 0x12, 0xC9, 0xAE, 0x08, 0x56, 0xA4, 0x1D, 0x1E,
        0x30, 0x01, 0xD2, 0x06, 0x4F, 0xB8, 0x33, 0x57, 0xE8, 0xA6, 0x05, 0xEC, 0xF9, 0x5C, 0x23, 0xB6,
        0x89, 0x49, 0xFD, 0xD9, 0xD8, 0x87, 0xA8, 0x9E, 0xBB, 0x77, 0xF3, 0x80, 0xD6, 0xD4, 0x45, 0x6F,
        0x8A, 0x63, 0x4D, 0x51, 0x18, 0xA0, 0x61, 0x13, 0xB3, 0xB4, 0xC6, 0x21, 0x78, 0xC4, 0xEF, 0x2C,
    ),
    "SKILL_VER_2": (
        0x00, 0xF0, 0xA2, 0xE2, 0x3B, 0x1A, 0xE7, 0x91, 0xA9, 0x9A, 0xDF, 0x70, 0xFA, 0xAB, 0xD1, 0xC7,
        0x8A, 0x63, 0x4D, 0x51, 0x59, 0x7A, 0x6E, 0x8E, 0x19, 0x03, 0x97, 0x65, 0x30, 0x01, 0xD2, 0x06,
        0xCD, 0x3C, 0xEA, 0x22, 0x79, 0x6D, 0x0C, 0xA1, 0xBC, 0x66, 0xC1, 0x7C, 0x90, 0x92, 0x2D, 0xB5,
        0xD3, 0xBD, 0x64, 0x2A, 0x02, 0xFE, 0x85, 0xE9, 0x5D, 0x93, 0x99, 0x50, 0x54, 0x5F, 0xD5, 0xC8,
        0x6B, 0xEB, 0x7E, 0x1F, 0x0D, 0x69, 0xB1, 0x3A, 0xC0, 0x9B, 0x38, 0x27, 0x14, 0x6A, 0x3E, 0xFC,
        0x09, 0x3F, 0x29, 0x68, 0xE8, 0xA6, 0x05, 0xEC, 0xBF, 0x34, 0x48, 0x35, 0x83, 0x82, 0xE4, 0x8B,
        0x41, 0x07, 0xDE, 0x4C, 0x58, 0x10, 0x5A, 0x7F, 0x8C, 0x4E, 0x4B, 0xDC, 0x43, 0xD7, 0xF5, 0xCF,
        0x9F, 0x52, 0x25, 0x71, 0xB3, 0xB4, 0xC6, 0x21, 0xF4, 0xDB, 0x47, 0x96, 0x32, 0x8D, 0xF2, 0x9C,
        0x9D, 0x75, 0xE1, 0xCE, 0xAA, 0x17, 0x46, 0x95, 0x89, 0x49, 0xFD, 0xD9, 0xA3, 0x94, 0xFB, 0xBA,
        0xB2, 0xDD, 0xE5, 0x0A, 0xF6, 0x6C, 0x5E, 0x11, 0xD8, 0x87, 0xA8, 0x9E, 0x7D, 0x39, 0x4A, 0xBE,
        0xFF, 0xCA, 0x55, 0x37, 0xF9, 0x5C, 0x23, 0xB6, 0xB7, 0xAD, 0x62, 0xB9, 0x78, 0xC4, 0xEF, 0x2C,
        0x86, 0x1C, 0xB0, 0x76, 0x4F, 0xB8, 0x33, 0x57, 0xED, 0x88, 0xE3, 0x98, 0x74, 0x72, 0x31, 0x04,
        0x1B, 0xCB, 0xDA, 0xE6, 0x28, 0x7B, 0xCC, 0xF7, 0x3D, 0x44, 0xAC, 0xA7, 0x56, 0xA4, 0x1D, 0x1E,
        0x81, 0x0B, 0x73, 0xA5, 0xAF, 0x2F, 0x40, 0x42, 0xEE, 0x36, 0x8F, 0xC3, 0xD0, 0xF8, 0xF1, 0x0E,
        0xBB, 0x77, 0xF3, 0x80, 0x12, 0xC9, 0xAE, 0x08, 0x20, 0x84, 0x5B, 0x24, 0x15, 0xE0, 0xC5, 0x0F,
        0x18, 0xA0, 0x61, 0x13, 0xD6, 0xD4, 0x45, 0x6F, 0x2B, 0x60, 0x16, 0xC2, 0x53, 0x26, 0x2E, 0x67,
    ),
    "SKILL_VER_3": (
        0x00, 0xF0, 0xA2, 0xE2, 0x53, 0x26, 0x2E, 0x67, 0x32, 0x8D, 0xF2, 0x9C, 0x9D, 0x75, 0xE1, 0xCE,
        0x3B, 0x1A, 0xE7, 0x91, 0x2B, 0x60, 0x16, 0xC2, 0xF4, 0xDB, 0x47, 0x96, 0xAA, 0x17, 0x46, 0x95,
        0xA9, 0x9A, 0xDF, 0x70, 0xD6, 0xD4, 0x45, 0x6F, 0xB3, 0xB4, 0xC6, 0x21, 0x89, 0x49, 0xFD, 0xD9,
        0xFA, 0xAB, 0xD1, 0xC7, 0x18, 0xA0, 0x61, 0x13, 0x9F, 0x52, 0x25, 0x71, 0xA3, 0x94, 0xFB, 0xBA,
        0x8A, 0x63, 0x4D, 0x51, 0x15, 0xE0, 0xC5, 0x0F, 0x43, 0xD7, 0xF5, 0xCF, 0xB2, 0xDD, 0xE5, 0x0A,
        0x59, 0x7A, 0x6E, 0x8E, 0x20, 0x84, 0x5B, 0x24, 0x8C, 0x4E, 0x4B, 0xDC, 0xF6, 0x6C, 0x5E, 0x11,
        0x19, 0x03, 0x97, 0x65, 0x12, 0xC9, 0xAE, 0x08, 0x58, 0x10, 0x5A, 0x7F, 0xD8, 0x87, 0xA8, 0x9E,
        0x30, 0x01, 0xD2, 0x06, 0xBB, 0x77, 0xF3, 0x80, 0x41, 0x07, 0xDE, 0x4C, 0x7D, 0x39, 0x4A, 0xBE,
        0xCD, 0x3C, 0xEA, 0x22, 0xD0, 0xF8, 0xF1, 0x0E, 0x83, 0x82, 0xE4, 0x8B, 0xFF, 0xCA, 0x55, 0x37,
        0x79, 0x6D, 0x0C, 0xA1, 0xEE, 0x36, 0x8F, 0xC3, 0xBF, 0x34, 0x48, 0x35, 0xF9, 0x5C, 0x23, 0xB6,
        0xBC, 0x66, 0xC1, 0x7C, 0xAF, 0x2F, 0x40, 0x42, 0xE8, 0xA6, 0x05, 0xEC, 0xB7, 0xAD, 0x62, 0xB9,
        0x90, 0x92, 0x2D, 0xB5, 0x81, 0x0B, 0x73, 0xA5, 0x09, 0x3F, 0x29, 0x68, 0x78, 0xC4, 0xEF, 0x2C,
        0xD3, 0xBD, 0x64, 0x2A, 0x56, 0xA4, 0x1D, 0x1E, 0x14, 0x6A, 0x3E, 0xFC, 0x86, 0x1C, 0xB0, 0x76,
        0x02, 0xFE, 0x85, 0xE9, 0x3D, 0x44, 0xAC, 0xA7, 0xC0, 0x9B, 0x38, 0x27, 0x4F, 0xB8, 0x33, 0x57,
        0x5D, 0x93, 0x99, 0x50, 0x28, 0x7B, 0xCC, 0xF7, 0x0D, 0x69, 0xB1, 0x3A, 0xED, 0x88, 0xE3, 0x98,
        0x54, 0x5F, 0xD5, 0xC8, 0x1B, 0xCB, 0xDA, 0xE6, 0x6B, 0xEB, 0x7E, 0x1F, 0x74, 0x72, 0x31, 0x04,
    ),
    "CROW_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x41, 0x07, 0xDE, 0x4C, 0xBC, 0x66, 0xC1, 0x7C, 0xF6, 0x6C, 0x5E, 0x11,
        0x2B, 0x60, 0x16, 0xC2, 0x9D, 0x75, 0xE1, 0xCE, 0xD0, 0xF8, 0xF1, 0x0E, 0x81, 0x0B, 0x73, 0xA5,
        0xA9, 0x9A, 0xDF, 0x70, 0x7D, 0x39, 0x4A, 0xBE, 0xEE, 0x36, 0x8F, 0xC3, 0x28, 0x7B, 0xCC, 0xF7,
        0x30, 0x01, 0xD2, 0x06, 0x4F, 0xB8, 0x33, 0x57, 0xE8, 0xA6, 0x05, 0xEC, 0xF9, 0x5C, 0x23, 0xB6,
        0x74, 0x72, 0x31, 0x04, 0xCD, 0x3C, 0xEA, 0x22, 0xFF, 0xCA, 0x55, 0x37, 0x86, 0x1C, 0xB0, 0x76,
        0x6B, 0xEB, 0x7E, 0x1F, 0x3B, 0x1A, 0xE7, 0x91, 0x12, 0xC9, 0xAE, 0x08, 0x56, 0xA4, 0x1D, 0x1E,
        0x89, 0x49, 0xFD, 0xD9, 0xD8, 0x87, 0xA8, 0x9E, 0xBB, 0x77, 0xF3, 0x80, 0xD6, 0xD4, 0x45, 0x6F,
        0xC0, 0x9B, 0x38, 0x27, 0x15, 0xE0, 0xC5, 0x0F, 0x3D, 0x44, 0xAC, 0xA7, 0x53, 0x26, 0x2E, 0x67,
        0x83, 0x82, 0xE4, 0x8B, 0xFA, 0xAB, 0xD1, 0xC7, 0x8C, 0x4E, 0x4B, 0xDC, 0x79, 0x6D, 0x0C, 0xA1,
        0xF4, 0xDB, 0x47, 0x96, 0xAF, 0x2F, 0x40, 0x42, 0xED, 0x88, 0xE3, 0x98, 0x19, 0x03, 0x97, 0x65,
        0xB2, 0xDD, 0xE5, 0x0A, 0x32, 0x8D, 0xF2, 0x9C, 0x58, 0x10, 0x5A, 0x7F, 0x0D, 0x69, 0xB1, 0x3A,
        0xD3, 0xBD, 0x64, 0x2A, 0x90, 0x92, 0x2D, 0xB5, 0xAA, 0x17, 0x46, 0x95, 0xBF, 0x34, 0x48, 0x35,
        0x54, 0x5F, 0xD5, 0xC8, 0x43, 0xD7, 0xF5, 0xCF, 0xA3, 0x94, 0xFB, 0xBA, 0x5D, 0x93, 0x99, 0x50,
        0x8A, 0x63, 0x4D, 0x51, 0x18, 0xA0, 0x61, 0x13, 0xB3, 0xB4, 0xC6, 0x21, 0x78, 0xC4, 0xEF, 0x2C,
        0xB7, 0xAD, 0x62, 0xB9, 0x20, 0x84, 0x5B, 0x24, 0x1B, 0xCB, 0xDA, 0xE6, 0x14, 0x6A, 0x3E, 0xFC,
        0x9F, 0x52, 0x25, 0x71, 0x59, 0x7A, 0x6E, 0x8E, 0x02, 0xFE, 0x85, 0xE9, 0x09, 0x3F, 0x29, 0x68,
    ),
    "CROW_VER_2": (
        0x00, 0xF0, 0xA2, 0xE2, 0x6B, 0xEB, 0x7E, 0x1F, 0x74, 0x72, 0x31, 0x04, 0x0D, 0x69, 0xB1, 0x3A,
        0xED, 0x88, 0xE3, 0x98, 0x1B, 0xCB, 0xDA, 0xE6, 0x14, 0x6A, 0x3E, 0xFC, 0x28, 0x7B, 0xCC, 0xF7,
        0xC0, 0x9B, 0x38, 0x27, 0x5D, 0x93, 0x99, 0x50, 0x4F, 0xB8, 0x33, 0x57, 0x54, 0x5F, 0xD5, 0xC8,
        0x86, 0x1C, 0xB0, 0x76, 0x3D, 0x44, 0xAC, 0xA7, 0xE8, 0xA6, 0x05, 0xEC, 0x56, 0xA4, 0x1D, 0x1E,
        0x09, 0x3F, 0x29, 0x68, 0xD3, 0xBD, 0x64, 0x2A, 0x78, 0xC4, 0xEF, 0x2C, 0x02, 0xFE, 0x85, 0xE9,
        0xB7, 0xAD, 0x62, 0xB9, 0x81, 0x0B, 0x73, 0xA5, 0x83, 0x82, 0xE4, 0x8B, 0xAF, 0x2F, 0x40, 0x42,
        0xBF, 0x34, 0x48, 0x35, 0xBC, 0x66, 0xC1, 0x7C, 0xF9, 0x5C, 0x23, 0xB6, 0x90, 0x92, 0x2D, 0xB5,
        0xFF, 0xCA, 0x55, 0x37, 0xEE, 0x36, 0x8F, 0xC3, 0x58, 0x10, 0x5A, 0x7F, 0xD0, 0xF8, 0xF1, 0x0E,
        0x41, 0x07, 0xDE, 0x4C, 0xCD, 0x3C, 0xEA, 0x22, 0x7D, 0x39, 0x4A, 0xBE, 0x79, 0x6D, 0x0C, 0xA1,
        0xD8, 0x87, 0xA8, 0x9E, 0xBB, 0x77, 0xF3, 0x80, 0x43, 0xD7, 0xF5, 0xCF, 0x12, 0xC9, 0xAE, 0x08,
        0x8C, 0x4E, 0x4B, 0xDC, 0x19, 0x03, 0x97, 0x65, 0xF6, 0x6C, 0x5E, 0x11, 0x30, 0x01, 0xD2, 0x06,
        0xB2, 0xDD, 0xE5, 0x0A, 0x20, 0x84, 0x5B, 0x24, 0xB3, 0xB4, 0xC6, 0x21, 0x15, 0xE0, 0xC5, 0x0F,
        0x9F, 0x52, 0x25, 0x71, 0x8A, 0x63, 0x4D, 0x51, 0xA3, 0x94, 0xFB, 0xBA, 0x59, 0x7A, 0x6E, 0x8E,
        0x89, 0x49, 0xFD, 0xD9, 0x18, 0xA0, 0x61, 0x13, 0x32, 0x8D, 0xF2, 0x9C, 0xD6, 0xD4, 0x45, 0x6F,
        0xF4, 0xDB, 0x47, 0x96, 0xA9, 0x9A, 0xDF, 0x70, 0xAA, 0x17, 0x46, 0x95, 0xFA, 0xAB, 0xD1, 0xC7,
        0x9D, 0x75, 0xE1, 0xCE, 0x2B, 0x60, 0x16, 0xC2, 0x3B, 0x1A, 0xE7, 0x91, 0x53, 0x26, 0x2E, 0x67,
    ),
    "CROW_VER_3": (
        0x00, 0xF0, 0xA2, 0xE2, 0x53, 0x26, 0x2E, 0x67, 0xD0, 0xF8, 0xF1, 0x0E, 0x41, 0x07, 0xDE, 0x4C,
        0x6B, 0xEB, 0x7E, 0x1F, 0x3B, 0x1A, 0xE7, 0x91, 0x58, 0x10, 0x5A, 0x7F, 0xCD, 0x3C, 0xEA, 0x22,
        0x74, 0x72, 0x31, 0x04, 0x2B, 0x60, 0x16, 0xC2, 0xEE, 0x36, 0x8F, 0xC3, 0x7D, 0x39, 0x4A, 0xBE,
        0x0D, 0x69, 0xB1, 0x3A, 0x9D, 0x75, 0xE1, 0xCE, 0xFF, 0xCA, 0x55, 0x37, 0x79, 0x6D, 0x0C, 0xA1,
        0xED, 0x88, 0xE3, 0x98, 0xFA, 0xAB, 0xD1, 0xC7, 0x90, 0x92, 0x2D, 0xB5, 0xD8, 0x87, 0xA8, 0x9E,
        0x1B, 0xCB, 0xDA, 0xE6, 0xAA, 0x17, 0x46, 0x95, 0xF9, 0x5C, 0x23, 0xB6, 0xBB, 0x77, 0xF3, 0x80,
        0x14, 0x6A, 0x3E, 0xFC, 0xA9, 0x9A, 0xDF, 0x70, 0xBC, 0x66, 0xC1, 0x7C, 0x43, 0xD7, 0xF5, 0xCF,
        0x28, 0x7B, 0xCC, 0xF7, 0xF4, 0xDB, 0x47, 0x96, 0xBF, 0x34, 0x48, 0x35, 0x12, 0xC9, 0xAE, 0x08,
        0xC0, 0x9B, 0x38, 0x27, 0xD6, 0xD4, 0x45, 0x6F, 0xAF, 0x2F, 0x40, 0x42, 0x8C, 0x4E, 0x4B, 0xDC,
        0x5D, 0x93, 0x99, 0x50, 0x32, 0x8D, 0xF2, 0x9C, 0x83, 0x82, 0xE4, 0x8B, 0x19, 0x03, 0x97, 0x65,
        0x4F, 0xB8, 0x33, 0x57, 0x18, 0xA0, 0x61, 0x13, 0x81, 0x0B, 0x73, 0xA5, 0xF6, 0x6C, 0x5E, 0x11,
        0x54, 0x5F, 0xD5, 0xC8, 0x89, 0x49, 0xFD, 0xD9, 0xB7, 0xAD, 0x62, 0xB9, 0x30, 0x01, 0xD2, 0x06,
        0x86, 0x1C, 0xB0, 0x76, 0x59, 0x7A, 0x6E, 0x8E, 0x02, 0xFE, 0x85, 0xE9, 0xB2, 0xDD, 0xE5, 0x0A,
        0x3D, 0x44, 0xAC, 0xA7, 0xA3, 0x94, 0xFB, 0xBA, 0x78, 0xC4, 0xEF, 0x2C, 0x20, 0x84, 0x5B, 0x24,
        0xE8, 0xA6, 0x05, 0xEC, 0x8A, 0x63, 0x4D, 0x51, 0xD3, 0xBD, 0x64, 0x2A, 0xB3, 0xB4, 0xC6, 0x21,
        0x56, 0xA4, 0x1D, 0x1E, 0x9F, 0x52, 0x25, 0x71, 0x09, 0x3F, 0x29, 0x68, 0x15, 0xE0, 0xC5, 0x0F,
    ),
    "LEVEL_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xED, 0x88, 0xE3, 0x98, 0xBC, 0x66, 0xC1, 0x7C, 0xF4, 0xDB, 0x47, 0x96,
        0xF6, 0x16, 0xC2, 0x81, 0x0B, 0x73, 0xA5, 0x20, 0x84, 0x5B, 0x24, 0x9D, 0x75, 0xE1, 0xCE, 0x14,
        0x6A, 0x3E, 0x7B, 0xCC, 0xF7, 0xB7, 0xAD, 0x62, 0xB9, 0xD0, 0xF8, 0xF1, 0x0E, 0x1B, 0xCB, 0xDA,
        0x50, 0x74, 0x72, 0x31, 0x04, 0x58, 0x10, 0xAA, 0x17, 0x46, 0x95, 0xA3, 0x94, 0xFB, 0xBA, 0xD3,
        0xBD, 0x64, 0x2A, 0xBF, 0x34, 0x48, 0x35, 0x43, 0x21, 0x15, 0xE0, 0xC5, 0x0F, 0x78, 0xC4, 0xEF,
        0x2C, 0x53, 0x26, 0x2E, 0x67, 0x54, 0x5F, 0xD5, 0xC8, 0x38, 0x27, 0x19, 0x03, 0x97, 0x65, 0x3D,
        0x44, 0xAC, 0xA7, 0x18, 0xA0, 0x61, 0x13, 0xB3, 0xB4, 0xC6, 0x6C, 0x5E, 0x11, 0xAF, 0x2F, 0x40,
        0x42, 0x41, 0x07, 0xDE, 0x4C, 0x8A, 0x63, 0x4D, 0x51, 0xC0, 0x9B, 0x83, 0x82, 0xE4, 0x8B, 0x79,
        0x6D, 0x0C, 0xA1, 0x7D, 0x39, 0x4A, 0xBE, 0xFA, 0xAB, 0xD1, 0xC7, 0x28, 0x8E, 0x56, 0xA4, 0x1D,
        0x1E, 0xA9, 0x9A, 0xDF, 0x70, 0x8C, 0x4E, 0x4B, 0xDC, 0xEE, 0x36, 0x8F, 0xC3, 0xAE, 0x08, 0x9F,
        0x52, 0x25, 0x71, 0x09, 0x3F, 0x29, 0x68, 0x3B, 0x1A, 0xE7, 0x91, 0x59, 0x7A, 0x6E, 0x87, 0xA8,
        0x9E, 0xF9, 0x5C, 0x23, 0xB6, 0x6B, 0xEB, 0x7E, 0x1F, 0x02, 0xFE, 0x85, 0xE9, 0x12, 0xC9, 0xFC,
        0xE6, 0x2B, 0x60, 0xE8, 0xA6, 0x05, 0xEC, 0x89, 0x49, 0xFD, 0xD9, 0xD6, 0xD4, 0x45, 0x6F, 0x4F,
        0xB8, 0x33, 0x57, 0xD8, 0x22, 0x32, 0x8D, 0xF2, 0x9C, 0x86, 0x1C, 0xB0, 0x76, 0x30, 0x01, 0xD2,
        0x06, 0xBB, 0x77, 0xF3, 0x80, 0x5A, 0x7F, 0xFF, 0xCA, 0x55, 0x37, 0xB2, 0xDD, 0xE5, 0x0A, 0x0D,
        0x69, 0xB1, 0x3A, 0xCD, 0x3C, 0xEA, 0xD7, 0xF5, 0xCF, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99,
    ),
    "LEVEL_VER_2": (
        0x00, 0xF0, 0xA2, 0xE2, 0xF4, 0xDB, 0x47, 0x96, 0x28, 0x7B, 0xCC, 0xF7, 0x12, 0xC9, 0xAE, 0x08,
        0xBF, 0x34, 0x48, 0x35, 0x5D, 0x93, 0x99, 0x50, 0xAA, 0x17, 0x46, 0x95, 0xF9, 0x5C, 0x23, 0xB6,
        0x19, 0x03, 0x97, 0x65, 0x3B, 0x1A, 0xE7, 0x91, 0x0D, 0x69, 0xB1, 0x3A, 0x58, 0x10, 0x5A, 0x7F,
        0x90, 0x92, 0x2D, 0xB5, 0x14, 0x6A, 0x3E, 0xFC, 0xA9, 0x9A, 0xDF, 0x70, 0x79, 0x6D, 0x0C, 0xA1,
        0x43, 0xD7, 0xF5, 0xCF, 0xA3, 0x94, 0xFB, 0xBA, 0x6B, 0xEB, 0x7E, 0x1F, 0xCD, 0x3C, 0xEA, 0x22,
        0x78, 0xC4, 0xEF, 0x2C, 0x56, 0xA4, 0x1D, 0x1E, 0x9D, 0x75, 0xE1, 0xCE, 0x41, 0x07, 0xDE, 0x4C,
        0x15, 0xE0, 0xC5, 0x0F, 0xC0, 0x9B, 0x38, 0x27, 0x1B, 0xCB, 0xDA, 0xE6, 0xFF, 0xCA, 0x55, 0x37,
        0x8C, 0x4E, 0x4B, 0xDC, 0x89, 0x49, 0xFD, 0xD9, 0xBB, 0x77, 0xF3, 0x80, 0x18, 0xA0, 0x61, 0x13,
        0xB7, 0xAD, 0x62, 0xB9, 0x3D, 0x44, 0xAC, 0xA7, 0x86, 0x1C, 0xB0, 0x76, 0x81, 0x0B, 0x73, 0xA5,
        0xEE, 0x36, 0x8F, 0xC3, 0x20, 0x84, 0x5B, 0x24, 0x9F, 0x52, 0x25, 0x71, 0xB2, 0xDD, 0xE5, 0x0A,
        0xED, 0x88, 0xE3, 0x98, 0xD8, 0x87, 0xA8, 0x9E, 0xD3, 0xBD, 0x64, 0x2A, 0x09, 0x3F, 0x29, 0x68,
        0x7D, 0x39, 0x4A, 0xBE, 0x32, 0x8D, 0xF2, 0x9C, 0xFA, 0xAB, 0xD1, 0xC7, 0x8A, 0x63, 0x4D, 0x51,
        0x83, 0x82, 0xE4, 0x8B, 0x54, 0x5F, 0xD5, 0xC8, 0xE8, 0xA6, 0x05, 0xEC, 0x02, 0xFE, 0x85, 0xE9,
        0x30, 0x01, 0xD2, 0x06, 0x59, 0x7A, 0x6E, 0x8E, 0xF6, 0x6C, 0x5E, 0x11, 0xB3, 0xB4, 0xC6, 0x21,
        0xBC, 0x66, 0xC1, 0x7C, 0x2B, 0x60, 0x16, 0xC2, 0xAF, 0x2F, 0x40, 0x42, 0x4F, 0xB8, 0x33, 0x57,
        0x53, 0x26, 0x2E, 0x67, 0xD0, 0xF8, 0xF1, 0x0E, 0x74, 0x72, 0x31, 0x04, 0xD6, 0xD4, 0x45, 0x6F,
    ),
    "LEVEL_VER_3": (
        0x00, 0xF0, 0xA2, 0xE2, 0xD6, 0xD4, 0x45, 0x6F, 0x18, 0xA0, 0x61, 0x13, 0xB7, 0xAD, 0x62, 0xB9,
        0xF4, 0xDB, 0x47, 0x96, 0x74, 0x72, 0x31, 0x04, 0xBB, 0x77, 0xF3, 0x80, 0x3D, 0x44, 0xAC, 0xA7,
        0x28, 0x7B, 0xCC, 0xF7, 0xD0, 0xF8, 0xF1, 0x0E, 0x89, 0x49, 0xFD, 0xD9, 0x86, 0x1C, 0xB0, 0x76,
        0x12, 0xC9, 0xAE, 0x08, 0x53, 0x26, 0x2E, 0x67, 0x8C, 0x4E, 0x4B, 0xDC, 0x81, 0x0B, 0x73, 0xA5,
        0xBF, 0x34, 0x48, 0x35, 0x4F, 0xB8, 0x33, 0x57, 0xFF, 0xCA, 0x55, 0x37, 0xEE, 0x36, 0x8F, 0xC3,
        0x5D, 0x93, 0x99, 0x50, 0xAF, 0x2F, 0x40, 0x42, 0x1B, 0xCB, 0xDA, 0xE6, 0x20, 0x84, 0x5B, 0x24,
        0xAA, 0x17, 0x46, 0x95, 0x2B, 0x60, 0x16, 0xC2, 0xC0, 0x9B, 0x38, 0x27, 0x9F, 0x52, 0x25, 0x71,
        0xF9, 0x5C, 0x23, 0xB6, 0xBC, 0x66, 0xC1, 0x7C, 0x15, 0xE0, 0xC5, 0x0F, 0xB2, 0xDD, 0xE5, 0x0A,
        0x19, 0x03, 0x97, 0x65, 0xB3, 0xB4, 0xC6, 0x21, 0x41, 0x07, 0xDE, 0x4C, 0xED, 0x88, 0xE3, 0x98,
        0x3B, 0x1A, 0xE7, 0x91, 0xF6, 0x6C, 0x5E, 0x11, 0x9D, 0x75, 0xE1, 0xCE, 0xD8, 0x87, 0xA8, 0x9E,
        0x0D, 0x69, 0xB1, 0x3A, 0x59, 0x7A, 0x6E, 0x8E, 0x56, 0xA4, 0x1D, 0x1E, 0xD3, 0xBD, 0x64, 0x2A,
        0x58, 0x10, 0x5A, 0x7F, 0x30, 0x01, 0xD2, 0x06, 0x78, 0xC4, 0xEF, 0x2C, 0x09, 0x3F, 0x29, 0x68,
        0x90, 0x92, 0x2D, 0xB5, 0x02, 0xFE, 0x85, 0xE9, 0xCD, 0x3C, 0xEA, 0x22, 0x7D, 0x39, 0x4A, 0xBE,
        0x14, 0x6A, 0x3E, 0xFC, 0xE8, 0xA6, 0x05, 0xEC, 0x6B, 0xEB, 0x7E, 0x1F, 0x32, 0x8D, 0xF2, 0x9C,
        0xA9, 0x9A, 0xDF, 0x70, 0x54, 0x5F, 0xD5, 0xC8, 0xA3, 0x94, 0xFB, 0xBA, 0xFA, 0xAB, 0xD1, 0xC7,
        0x79, 0x6D, 0x0C, 0xA1, 0x83, 0x82, 0xE4, 0x8B, 0x43, 0xD7, 0xF5, 0xCF, 0x8A, 0x63, 0x4D, 0x51,
    ),
    "NPC_TALK_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xBC, 0x66, 0xC1, 0x7C, 0xF4, 0xDB, 0x47, 0x96, 0xED, 0x88, 0xE3, 0x98,
        0xF6, 0x6C, 0x5E, 0x11, 0x41, 0x07, 0xDE, 0x4C, 0x8A, 0x63, 0x4D, 0x51, 0xAF, 0x2F, 0x40, 0x42,
        0x6B, 0xEB, 0x7E, 0x1F, 0x12, 0xC9, 0xAE, 0x08, 0x9F, 0x52, 0x25, 0x71, 0x02, 0xFE, 0x85, 0xE9,
        0x09, 0x3F, 0x29, 0x68, 0x59, 0x7A, 0x6E, 0x8E, 0x56, 0xA4, 0x1D, 0x1E, 0x3B, 0x1A, 0xE7, 0x91,
        0x30, 0x01, 0xD2, 0x06, 0xE8, 0xA6, 0x05, 0xEC, 0x89, 0x49, 0xFD, 0xD9, 0xBB, 0x77, 0xF3, 0x80,
        0xD6, 0xD4, 0x45, 0x6F, 0xD8, 0x87, 0xA8, 0x9E, 0xF9, 0x5C, 0x23, 0xB6, 0x4F, 0xB8, 0x33, 0x57,
        0x74, 0x72, 0x31, 0x04, 0xFF, 0xCA, 0x55, 0x37, 0xB2, 0xDD, 0xE5, 0x0A, 0x58, 0x10, 0x5A, 0x7F,
        0x0D, 0x69, 0xB1, 0x3A, 0x32, 0x8D, 0xF2, 0x9C, 0x86, 0x1C, 0xB0, 0x76, 0xCD, 0x3C, 0xEA, 0x22,
        0xA9, 0x9A, 0xDF, 0x70, 0xEE, 0x36, 0x8F, 0xC3, 0x83, 0x82, 0xE4, 0x8B, 0x8C, 0x4E, 0x4B, 0xDC,
        0x79, 0x6D, 0x0C, 0xA1, 0xFA, 0xAB, 0xD1, 0xC7, 0x28, 0x7B, 0xCC, 0xF7, 0x7D, 0x39, 0x4A, 0xBE,
        0xC0, 0x9B, 0x38, 0x27, 0x3D, 0x44, 0xAC, 0xA7, 0x18, 0xA0, 0x61, 0x13, 0x19, 0x03, 0x97, 0x65,
        0xB3, 0xB4, 0xC6, 0x21, 0x78, 0xC4, 0xEF, 0x2C, 0x53, 0x26, 0x2E, 0x67, 0x15, 0xE0, 0xC5, 0x0F,
        0x54, 0x5F, 0xD5, 0xC8, 0xA3, 0x94, 0xFB, 0xBA, 0xD3, 0xBD, 0x64, 0x2A, 0xAA, 0x17, 0x46, 0x95,
        0xBF, 0x34, 0x48, 0x35, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99, 0x50, 0x43, 0xD7, 0xF5, 0xCF,
        0xB7, 0xAD, 0x62, 0xB9, 0x1B, 0xCB, 0xDA, 0xE6, 0x2B, 0x60, 0x16, 0xC2, 0xD0, 0xF8, 0xF1, 0x0E,
        0x81, 0x0B, 0x73, 0xA5, 0x9D, 0x75, 0xE1, 0xCE, 0x14, 0x6A, 0x3E, 0xFC, 0x20, 0x84, 0x5B, 0x24,
    ),
    "NPC_TALK_VER_2": (
        0x00, 0xF0, 0xA2, 0xE2, 0x2B, 0x60, 0x16, 0xC2, 0xD6, 0xD4, 0x45, 0x6F, 0x53, 0x26, 0x2E, 0x67,
        0xAF, 0x2F, 0x40, 0x42, 0xD0, 0xF8, 0xF1, 0x0E, 0x4F, 0xB8, 0x33, 0x57, 0x74, 0x72, 0x31, 0x04,
        0xF6, 0x6C, 0x5E, 0x11, 0x7D, 0x39, 0x4A, 0xBE, 0xB3, 0xB4, 0xC6, 0x21, 0x32, 0x8D, 0xF2, 0x9C,
        0xE8, 0xA6, 0x05, 0xEC, 0x83, 0x82, 0xE4, 0x8B, 0x02, 0xFE, 0x85, 0xE9, 0x54, 0x5F, 0xD5, 0xC8,
        0xFA, 0xAB, 0xD1, 0xC7, 0x30, 0x01, 0xD2, 0x06, 0x8A, 0x63, 0x4D, 0x51, 0x59, 0x7A, 0x6E, 0x8E,
        0xD3, 0xBD, 0x64, 0x2A, 0xBC, 0x66, 0xC1, 0x7C, 0x09, 0x3F, 0x29, 0x68, 0xC0, 0x9B, 0x38, 0x27,
        0x9F, 0x52, 0x25, 0x71, 0x8C, 0x4E, 0x4B, 0xDC, 0xB2, 0xDD, 0xE5, 0x0A, 0x89, 0x49, 0xFD, 0xD9,
        0x86, 0x1C, 0xB0, 0x76, 0xB7, 0xAD, 0x62, 0xB9, 0x81, 0x0B, 0x73, 0xA5, 0x3D, 0x44, 0xAC, 0xA7,
        0xBB, 0x77, 0xF3, 0x80, 0xEE, 0x36, 0x8F, 0xC3, 0x18, 0xA0, 0x61, 0x13, 0x20, 0x84, 0x5B, 0x24,
        0x1B, 0xCB, 0xDA, 0xE6, 0xED, 0x88, 0xE3, 0x98, 0xFF, 0xCA, 0x55, 0x37, 0xD8, 0x87, 0xA8, 0x9E,
        0x9D, 0x75, 0xE1, 0xCE, 0xF4, 0xDB, 0x47, 0x96, 0x41, 0x07, 0xDE, 0x4C, 0xBF, 0x34, 0x48, 0x35,
        0x6B, 0xEB, 0x7E, 0x1F, 0x5D, 0x93, 0x99, 0x50, 0xCD, 0x3C, 0xEA, 0x22, 0x19, 0x03, 0x97, 0x65,
        0xA9, 0x9A, 0xDF, 0x70, 0x3B, 0x1A, 0xE7, 0x91, 0x79, 0x6D, 0x0C, 0xA1, 0x90, 0x92, 0x2D, 0xB5,
        0x0D, 0x69, 0xB1, 0x3A, 0x14, 0x6A, 0x3E, 0xFC, 0x58, 0x10, 0x5A, 0x7F, 0x43, 0xD7, 0xF5, 0xCF,
        0xAA, 0x17, 0x46, 0x95, 0xA3, 0x94, 0xFB, 0xBA, 0xF9, 0x5C, 0x23, 0xB6, 0x78, 0xC4, 0xEF, 0x2C,
        0x28, 0x7B, 0xCC, 0xF7, 0x56, 0xA4, 0x1D, 0x1E, 0x12, 0xC9, 0xAE, 0x08, 0x15, 0xE0, 0xC5, 0x0F,
    ),
    "NPC_TALK_VER_3": (
        0x00, 0xF0, 0xA2, 0xE2, 0x15, 0xE0, 0xC5, 0x0F, 0x3D, 0x44, 0xAC, 0xA7, 0xBB, 0x77, 0xF3, 0x80,
        0x2B, 0x60, 0x16, 0xC2, 0x12, 0xC9, 0xAE, 0x08, 0x81, 0x0B, 0x73, 0xA5, 0xEE, 0x36, 0x8F, 0xC3,
        0xD6, 0xD4, 0x45, 0x6F, 0x56, 0xA4, 0x1D, 0x1E, 0xB7, 0xAD, 0x62, 0xB9, 0x18, 0xA0, 0x61, 0x13,
        0x53, 0x26, 0x2E, 0x67, 0x28, 0x7B, 0xCC, 0xF7, 0x86, 0x1C, 0xB0, 0x76, 0x20, 0x84, 0x5B, 0x24,
        0xAF, 0x2F, 0x40, 0x42, 0x78, 0xC4, 0xEF, 0x2C, 0x89, 0x49, 0xFD, 0xD9, 0x1B, 0xCB, 0xDA, 0xE6,
        0xD0, 0xF8, 0xF1, 0x0E, 0xF9, 0x5C, 0x23, 0xB6, 0xB2, 0xDD, 0xE5, 0x0A, 0xED, 0x88, 0xE3, 0x98,
        0x4F, 0xB8, 0x33, 0x57, 0xA3, 0x94, 0xFB, 0xBA, 0x8C, 0x4E, 0x4B, 0xDC, 0xFF, 0xCA, 0x55, 0x37,
        0x74, 0x72, 0x31, 0x04, 0xAA, 0x17, 0x46, 0x95, 0x9F, 0x52, 0x25, 0x71, 0xD8, 0x87, 0xA8, 0x9E,
        0xF6, 0x6C, 0x5E, 0x11, 0x43, 0xD7, 0xF5, 0xCF, 0xC0, 0x9B, 0x38, 0x27, 0x9D, 0x75, 0xE1, 0xCE,
        0x7D, 0x39, 0x4A, 0xBE, 0x58, 0x10, 0x5A, 0x7F, 0x09, 0x3F, 0x29, 0x68, 0xF4, 0xDB, 0x47, 0x96,
        0xB3, 0xB4, 0xC6, 0x21, 0x14, 0x6A, 0x3E, 0xFC, 0xBC, 0x66, 0xC1, 0x7C, 0x41, 0x07, 0xDE, 0x4C,
        0x32, 0x8D, 0xF2, 0x9C, 0x0D, 0x69, 0xB1, 0x3A, 0xD3, 0xBD, 0x64, 0x2A, 0xBF, 0x34, 0x48, 0x35,
        0xE8, 0xA6, 0x05, 0xEC, 0x90, 0x92, 0x2D, 0xB5, 0x59, 0x7A, 0x6E, 0x8E, 0x6B, 0xEB, 0x7E, 0x1F,
        0x83, 0x82, 0xE4, 0x8B, 0x79, 0x6D, 0x0C, 0xA1, 0x8A, 0x63, 0x4D, 0x51, 0x5D, 0x93, 0x99, 0x50,
        0x02, 0xFE, 0x85, 0xE9, 0x3B, 0x1A, 0xE7, 0x91, 0x30, 0x01, 0xD2, 0x06, 0xCD, 0x3C, 0xEA, 0x22,
        0x54, 0x5F, 0xD5, 0xC8, 0xA9, 0x9A, 0xDF, 0x70, 0xFA, 0xAB, 0xD1, 0xC7, 0x19, 0x03, 0x97, 0x65,
    ),
    "MAPS_LIST_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xED, 0x88, 0xE3, 0x98, 0xBC, 0x66, 0xC1, 0x7C, 0xF4, 0xDB, 0x47, 0x96,
        0xE6, 0x2B, 0x60, 0xE8, 0xA6, 0x05, 0xEC, 0x89, 0x49, 0xFD, 0xD9, 0xD6, 0xD4, 0x45, 0x6F, 0x4F,
        0x06, 0xBB, 0x77, 0xF3, 0x80, 0x5A, 0x7F, 0xFF, 0xCA, 0x55, 0x37, 0xB2, 0xDD, 0xE5, 0x0A, 0x0D,
        0x52, 0x25, 0x71, 0x09, 0x3F, 0x29, 0x68, 0x3B, 0x1A, 0xE7, 0x91, 0x59, 0x7A, 0x6E, 0x87, 0xA8,
        0x69, 0xB1, 0x3A, 0xCD, 0x3C, 0xEA, 0xD7, 0xF5, 0xCF, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99,
        0x1E, 0xA9, 0x9A, 0xDF, 0x70, 0x8C, 0x4E, 0x4B, 0xDC, 0xEE, 0x36, 0x8F, 0xC3, 0xAE, 0x08, 0x9F,
        0x6D, 0x0C, 0xA1, 0x7D, 0x39, 0x4A, 0xBE, 0xFA, 0xAB, 0xD1, 0xC7, 0x28, 0x8E, 0x56, 0xA4, 0x1D,
        0x2C, 0x53, 0x26, 0x2E, 0x67, 0x54, 0x5F, 0xD5, 0xC8, 0x38, 0x27, 0x19, 0x03, 0x97, 0x65, 0x3D,
        0xBD, 0x64, 0x2A, 0xBF, 0x34, 0x48, 0x35, 0x43, 0x21, 0x15, 0xE0, 0xC5, 0x0F, 0x78, 0xC4, 0xEF,
        0x42, 0x41, 0x07, 0xDE, 0x4C, 0x8A, 0x63, 0x4D, 0x51, 0xC0, 0x9B, 0x83, 0x82, 0xE4, 0x8B, 0x79,
        0x6A, 0x3E, 0x7B, 0xCC, 0xF7, 0xB7, 0xAD, 0x62, 0xB9, 0xD0, 0xF8, 0xF1, 0x0E, 0x1B, 0xCB, 0xDA,
        0x44, 0xAC, 0xA7, 0x18, 0xA0, 0x61, 0x13, 0xB3, 0xB4, 0xC6, 0x6C, 0x5E, 0x11, 0xAF, 0x2F, 0x40,
        0xB8, 0x33, 0x57, 0xD8, 0x22, 0x32, 0x8D, 0xF2, 0x9C, 0x86, 0x1C, 0xB0, 0x76, 0x30, 0x01, 0xD2,
        0x9E, 0xF9, 0x5C, 0x23, 0xB6, 0x6B, 0xEB, 0x7E, 0x1F, 0x02, 0xFE, 0x85, 0xE9, 0x12, 0xC9, 0xFC,
        0xF6, 0x16, 0xC2, 0x81, 0x0B, 0x73, 0xA5, 0x20, 0x84, 0x5B, 0x24, 0x9D, 0x75, 0xE1, 0xCE, 0x14,
        0x50, 0x74, 0x72, 0x31, 0x04, 0x58, 0x10, 0xAA, 0x17, 0x46, 0x95, 0xA3, 0x94, 0xFB, 0xBA, 0xD3,
    ),
    "MAPS_LIST_VER_2": (
        0x00, 0xF0, 0xA2, 0xE2, 0x94, 0xFB, 0xBA, 0xD3, 0x03, 0x97, 0x65, 0x3D, 0xBD, 0x64, 0x2A, 0xBF,
        0xED, 0x88, 0xE3, 0x98, 0x17, 0x46, 0x95, 0xA3, 0xC8, 0x38, 0x27, 0x19, 0x34, 0x48, 0x35, 0x43,
        0xBC, 0x66, 0xC1, 0x7C, 0x04, 0x58, 0x10, 0xAA, 0x67, 0x54, 0x5F, 0xD5, 0x21, 0x15, 0xE0, 0xC5,
        0xF4, 0xDB, 0x47, 0x96, 0x50, 0x74, 0x72, 0x31, 0x2C, 0x53, 0x26, 0x2E, 0x0F, 0x78, 0xC4, 0xEF,
        0xE6, 0x2B, 0x60, 0xE8, 0x75, 0xE1, 0xCE, 0x14, 0x8E, 0x56, 0xA4, 0x1D, 0x42, 0x41, 0x07, 0xDE,
        0xA6, 0x05, 0xEC, 0x89, 0x84, 0x5B, 0x24, 0x9D, 0xAB, 0xD1, 0xC7, 0x28, 0x4C, 0x8A, 0x63, 0x4D,
        0x49, 0xFD, 0xD9, 0xD6, 0x0B, 0x73, 0xA5, 0x20, 0x39, 0x4A, 0xBE, 0xFA, 0x51, 0xC0, 0x9B, 0x83,
        0xD4, 0x45, 0x6F, 0x4F, 0xF6, 0x16, 0xC2, 0x81, 0x6D, 0x0C, 0xA1, 0x7D, 0x82, 0xE4, 0x8B, 0x79,
        0x06, 0xBB, 0x77, 0xF3, 0xE9, 0x12, 0xC9, 0xFC, 0xC3, 0xAE, 0x08, 0x9F, 0x6A, 0x3E, 0x7B, 0xCC,
        0x80, 0x5A, 0x7F, 0xFF, 0x1F, 0x02, 0xFE, 0x85, 0xDC, 0xEE, 0x36, 0x8F, 0xF7, 0xB7, 0xAD, 0x62,
        0xCA, 0x55, 0x37, 0xB2, 0xB6, 0x6B, 0xEB, 0x7E, 0x70, 0x8C, 0x4E, 0x4B, 0xB9, 0xD0, 0xF8, 0xF1,
        0xDD, 0xE5, 0x0A, 0x0D, 0x9E, 0xF9, 0x5C, 0x23, 0x1E, 0xA9, 0x9A, 0xDF, 0x0E, 0x1B, 0xCB, 0xDA,
        0x52, 0x25, 0x71, 0x09, 0x76, 0x30, 0x01, 0xD2, 0xB5, 0x5D, 0x93, 0x99, 0x44, 0xAC, 0xA7, 0x18,
        0x3F, 0x29, 0x68, 0x3B, 0x9C, 0x86, 0x1C, 0xB0, 0xCF, 0x90, 0x92, 0x2D, 0xA0, 0x61, 0x13, 0xB3,
        0x1A, 0xE7, 0x91, 0x59, 0x22, 0x32, 0x8D, 0xF2, 0x3C, 0xEA, 0xD7, 0xF5, 0xB4, 0xC6, 0x6C, 0x5E,
        0x7A, 0x6E, 0x87, 0xA8, 0xB8, 0x33, 0x57, 0xD8, 0x69, 0xB1, 0x3A, 0xCD, 0x11, 0xAF, 0x2F, 0x40,
    ),
    "2021_ITEM_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xD6, 0xD4, 0x45, 0x6F, 0x53, 0x26, 0x2E, 0x67, 0x83, 0x82, 0xE4, 0x8B,
        0x0D, 0x69, 0xB1, 0x3A, 0x9F, 0x52, 0x25, 0x71, 0x30, 0x01, 0xD2, 0x06, 0x81, 0x0B, 0x73, 0xA5,
        0x86, 0x1C, 0xB0, 0x76, 0x54, 0x5F, 0xD5, 0xC8, 0xD3, 0xBD, 0x64, 0x2A, 0x14, 0x6A, 0x3E, 0xFC,
        0xF4, 0xDB, 0x47, 0x96, 0x56, 0xA4, 0x1D, 0x1E, 0x78, 0xC4, 0xEF, 0x2C, 0xA9, 0x9A, 0xDF, 0x70,
        0xBC, 0x66, 0xC1, 0x7C, 0xD8, 0x87, 0xA8, 0x9E, 0x15, 0xE0, 0xC5, 0x0F, 0x8C, 0x4E, 0x4B, 0xDC,
        0x74, 0x72, 0x31, 0x04, 0x5D, 0x93, 0x99, 0x50, 0xBF, 0x34, 0x48, 0x35, 0xB7, 0xAD, 0x62, 0xB9,
        0xCD, 0x3C, 0xEA, 0x22, 0xA3, 0x94, 0xFB, 0xBA, 0xAA, 0x17, 0x46, 0x95, 0x20, 0x84, 0x5B, 0x24,
        0xF6, 0x6C, 0x5E, 0x11, 0x89, 0x49, 0xFD, 0xD9, 0xC0, 0x9B, 0x38, 0x27, 0x79, 0x6D, 0x0C, 0xA1,
        0xAF, 0x2F, 0x40, 0x42, 0x12, 0xC9, 0xAE, 0x08, 0xB3, 0xB4, 0xC6, 0x21, 0x7D, 0x39, 0x4A, 0xBE,
        0x32, 0x8D, 0xF2, 0x9C, 0x02, 0xFE, 0x85, 0xE9, 0xE8, 0xA6, 0x05, 0xEC, 0x9D, 0x75, 0xE1, 0xCE,
        0x58, 0x10, 0x5A, 0x7F, 0x59, 0x7A, 0x6E, 0x8E, 0x4F, 0xB8, 0x33, 0x57, 0xD0, 0xF8, 0xF1, 0x0E,
        0xED, 0x88, 0xE3, 0x98, 0x3B, 0x1A, 0xE7, 0x91, 0x18, 0xA0, 0x61, 0x13, 0xEE, 0x36, 0x8F, 0xC3,
        0x19, 0x03, 0x97, 0x65, 0x6B, 0xEB, 0x7E, 0x1F, 0x8A, 0x63, 0x4D, 0x51, 0x28, 0x7B, 0xCC, 0xF7,
        0xFF, 0xCA, 0x55, 0x37, 0x43, 0xD7, 0xF5, 0xCF, 0x90, 0x92, 0x2D, 0xB5, 0x1B, 0xCB, 0xDA, 0xE6,
        0xB2, 0xDD, 0xE5, 0x0A, 0x09, 0x3F, 0x29, 0x68, 0xF9, 0x5C, 0x23, 0xB6, 0x2B, 0x60, 0x16, 0xC2,
        0x41, 0x07, 0xDE, 0x4C, 0xBB, 0x77, 0xF3, 0x80, 0x3D, 0x44, 0xAC, 0xA7, 0xFA, 0xAB, 0xD1, 0xC7,
    ),
    "2021_SKILL_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x78, 0xC4, 0xEF, 0x2C, 0x81, 0x0B, 0x73, 0xA5, 0xC0, 0x9B, 0x38, 0x27,
        0xAA, 0x17, 0x46, 0x95, 0x3B, 0x1A, 0xE7, 0x91, 0xCD, 0x3C, 0xEA, 0x22, 0x1B, 0xCB, 0xDA, 0xE6,
        0x54, 0x5F, 0xD5, 0xC8, 0xD6, 0xD4, 0x45, 0x6F, 0x28, 0x7B, 0xCC, 0xF7, 0xF4, 0xDB, 0x47, 0x96,
        0x02, 0xFE, 0x85, 0xE9, 0x4F, 0xB8, 0x33, 0x57, 0xFA, 0xAB, 0xD1, 0xC7, 0x58, 0x10, 0x5A, 0x7F,
        0x43, 0xD7, 0xF5, 0xCF, 0xBB, 0x77, 0xF3, 0x80, 0xEE, 0x36, 0x8F, 0xC3, 0xAF, 0x2F, 0x40, 0x42,
        0x09, 0x3F, 0x29, 0x68, 0x30, 0x01, 0xD2, 0x06, 0x83, 0x82, 0xE4, 0x8B, 0x0D, 0x69, 0xB1, 0x3A,
        0x41, 0x07, 0xDE, 0x4C, 0xB3, 0xB4, 0xC6, 0x21, 0xD0, 0xF8, 0xF1, 0x0E, 0x15, 0xE0, 0xC5, 0x0F,
        0xBF, 0x34, 0x48, 0x35, 0x6B, 0xEB, 0x7E, 0x1F, 0x74, 0x72, 0x31, 0x04, 0x14, 0x6A, 0x3E, 0xFC,
        0xA3, 0x94, 0xFB, 0xBA, 0xD8, 0x87, 0xA8, 0x9E, 0x7D, 0x39, 0x4A, 0xBE, 0xED, 0x88, 0xE3, 0x98,
        0x59, 0x7A, 0x6E, 0x8E, 0xE8, 0xA6, 0x05, 0xEC, 0x8C, 0x4E, 0x4B, 0xDC, 0x32, 0x8D, 0xF2, 0x9C,
        0x5D, 0x93, 0x99, 0x50, 0x89, 0x49, 0xFD, 0xD9, 0xA9, 0x9A, 0xDF, 0x70, 0x19, 0x03, 0x97, 0x65,
        0x9F, 0x52, 0x25, 0x71, 0xF9, 0x5C, 0x23, 0xB6, 0x79, 0x6D, 0x0C, 0xA1, 0xB2, 0xDD, 0xE5, 0x0A,
        0xBC, 0x66, 0xC1, 0x7C, 0x18, 0xA0, 0x61, 0x13, 0x9D, 0x75, 0xE1, 0xCE, 0x3D, 0x44, 0xAC, 0xA7,
        0xD3, 0xBD, 0x64, 0x2A, 0x56, 0xA4, 0x1D, 0x1E, 0x86, 0x1C, 0xB0, 0x76, 0xB7, 0xAD, 0x62, 0xB9,
        0xF6, 0x6C, 0x5E, 0x11, 0x8A, 0x63, 0x4D, 0x51, 0x2B, 0x60, 0x16, 0xC2, 0x53, 0x26, 0x2E, 0x67,
        0x90, 0x92, 0x2D, 0xB5, 0x12, 0xC9, 0xAE, 0x08, 0xFF, 0xCA, 0x55, 0x37, 0x20, 0x84, 0x5B, 0x24,
    ),
    "2021_CROW_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x09, 0x3F, 0x29, 0x68, 0x53, 0x26, 0x2E, 0x67, 0x83, 0x82, 0xE4, 0x8B,
        0x81, 0x0B, 0x73, 0xA5, 0xB7, 0xAD, 0x62, 0xB9, 0x89, 0x49, 0xFD, 0xD9, 0x19, 0x03, 0x97, 0x65,
        0xF6, 0x6C, 0x5E, 0x11, 0x9F, 0x52, 0x25, 0x71, 0xC0, 0x9B, 0x38, 0x27, 0x79, 0x6D, 0x0C, 0xA1,
        0x28, 0x7B, 0xCC, 0xF7, 0x8A, 0x63, 0x4D, 0x51, 0x6B, 0xEB, 0x7E, 0x1F, 0x0D, 0x69, 0xB1, 0x3A,
        0x30, 0x01, 0xD2, 0x06, 0x5D, 0x93, 0x99, 0x50, 0x86, 0x1C, 0xB0, 0x76, 0xD3, 0xBD, 0x64, 0x2A,
        0x2B, 0x60, 0x16, 0xC2, 0x14, 0x6A, 0x3E, 0xFC, 0xD6, 0xD4, 0x45, 0x6F, 0xF4, 0xDB, 0x47, 0x96,
        0xBC, 0x66, 0xC1, 0x7C, 0x59, 0x7A, 0x6E, 0x8E, 0x15, 0xE0, 0xC5, 0x0F, 0x8C, 0x4E, 0x4B, 0xDC,
        0xEE, 0x36, 0x8F, 0xC3, 0x18, 0xA0, 0x61, 0x13, 0x3B, 0x1A, 0xE7, 0x91, 0x58, 0x10, 0x5A, 0x7F,
        0x4F, 0xB8, 0x33, 0x57, 0xA3, 0x94, 0xFB, 0xBA, 0xFF, 0xCA, 0x55, 0x37, 0x90, 0x92, 0x2D, 0xB5,
        0x9D, 0x75, 0xE1, 0xCE, 0x1B, 0xCB, 0xDA, 0xE6, 0xBB, 0x77, 0xF3, 0x80, 0xAF, 0x2F, 0x40, 0x42,
        0xF9, 0x5C, 0x23, 0xB6, 0x54, 0x5F, 0xD5, 0xC8, 0x74, 0x72, 0x31, 0x04, 0xBF, 0x34, 0x48, 0x35,
        0xA9, 0x9A, 0xDF, 0x70, 0x78, 0xC4, 0xEF, 0x2C, 0x56, 0xA4, 0x1D, 0x1E, 0xB2, 0xDD, 0xE5, 0x0A,
        0x41, 0x07, 0xDE, 0x4C, 0x02, 0xFE, 0x85, 0xE9, 0x3D, 0x44, 0xAC, 0xA7, 0xFA, 0xAB, 0xD1, 0xC7,
        0xD0, 0xF8, 0xF1, 0x0E, 0x20, 0x84, 0x5B, 0x24, 0xD8, 0x87, 0xA8, 0x9E, 0xED, 0x88, 0xE3, 0x98,
        0xE8, 0xA6, 0x05, 0xEC, 0x43, 0xD7, 0xF5, 0xCF, 0xCD, 0x3C, 0xEA, 0x22, 0xAA, 0x17, 0x46, 0x95,
        0x7D, 0x39, 0x4A, 0xBE, 0xB3, 0xB4, 0xC6, 0x21, 0x12, 0xC9, 0xAE, 0x08, 0x32, 0x8D, 0xF2, 0x9C,
    ),
    "2021_LEVEL_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xB5, 0x5D, 0x93, 0x99, 0x51, 0xC0, 0x9B, 0x83, 0x39, 0x4A, 0xBE, 0xFA,
        0x17, 0x46, 0x95, 0xA3, 0xA6, 0x05, 0xEC, 0x89, 0xBD, 0x64, 0x2A, 0xBF, 0xE9, 0x12, 0xC9, 0xFC,
        0xED, 0x88, 0xE3, 0x98, 0xCF, 0x90, 0x92, 0x2D, 0x82, 0xE4, 0x8B, 0x79, 0x6D, 0x0C, 0xA1, 0x7D,
        0x94, 0xFB, 0xBA, 0xD3, 0xE6, 0x2B, 0x60, 0xE8, 0x34, 0x48, 0x35, 0x43, 0x1F, 0x02, 0xFE, 0x85,
        0xBC, 0x66, 0xC1, 0x7C, 0x3C, 0xEA, 0xD7, 0xF5, 0x42, 0x41, 0x07, 0xDE, 0x8E, 0x56, 0xA4, 0x1D,
        0x50, 0x74, 0x72, 0x31, 0xD4, 0x45, 0x6F, 0x4F, 0x21, 0x15, 0xE0, 0xC5, 0xB6, 0x6B, 0xEB, 0x7E,
        0xF4, 0xDB, 0x47, 0x96, 0x69, 0xB1, 0x3A, 0xCD, 0x4C, 0x8A, 0x63, 0x4D, 0xAB, 0xD1, 0xC7, 0x28,
        0x04, 0x58, 0x10, 0xAA, 0x49, 0xFD, 0xD9, 0xD6, 0x0F, 0x78, 0xC4, 0xEF, 0x9E, 0xF9, 0x5C, 0x23,
        0xF6, 0x16, 0xC2, 0x81, 0xDD, 0xE5, 0x0A, 0x0D, 0xB4, 0xC6, 0x6C, 0x5E, 0x70, 0x8C, 0x4E, 0x4B,
        0xB9, 0xD0, 0xF8, 0xF1, 0x22, 0x32, 0x8D, 0xF2, 0x2C, 0x53, 0x26, 0x2E, 0x7A, 0x6E, 0x87, 0xA8,
        0x0B, 0x73, 0xA5, 0x20, 0xCA, 0x55, 0x37, 0xB2, 0x11, 0xAF, 0x2F, 0x40, 0x1E, 0xA9, 0x9A, 0xDF,
        0x0E, 0x1B, 0xCB, 0xDA, 0xB8, 0x33, 0x57, 0xD8, 0x67, 0x54, 0x5F, 0xD5, 0x1A, 0xE7, 0x91, 0x59,
        0x84, 0x5B, 0x24, 0x9D, 0x80, 0x5A, 0x7F, 0xFF, 0x44, 0xAC, 0xA7, 0x18, 0xC3, 0xAE, 0x08, 0x9F,
        0x6A, 0x3E, 0x7B, 0xCC, 0x76, 0x30, 0x01, 0xD2, 0xC8, 0x38, 0x27, 0x19, 0x3F, 0x29, 0x68, 0x3B,
        0x75, 0xE1, 0xCE, 0x14, 0x06, 0xBB, 0x77, 0xF3, 0xA0, 0x61, 0x13, 0xB3, 0xDC, 0xEE, 0x36, 0x8F,
        0xF7, 0xB7, 0xAD, 0x62, 0x9C, 0x86, 0x1C, 0xB0, 0x03, 0x97, 0x65, 0x3D, 0x52, 0x25, 0x71, 0x09,
    ),
    "2021_NPC_TALK_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x20, 0x84, 0x5B, 0x24, 0xCD, 0x3C, 0xEA, 0x22, 0xA9, 0x9A, 0xDF, 0x70,
        0x3B, 0x1A, 0xE7, 0x91, 0x54, 0x5F, 0xD5, 0xC8, 0x30, 0x01, 0xD2, 0x06, 0x15, 0xE0, 0xC5, 0x0F,
        0x8A, 0x63, 0x4D, 0x51, 0x1B, 0xCB, 0xDA, 0xE6, 0xFF, 0xCA, 0x55, 0x37, 0x28, 0x7B, 0xCC, 0xF7,
        0x09, 0x3F, 0x29, 0x68, 0xAA, 0x17, 0x46, 0x95, 0xBB, 0x77, 0xF3, 0x80, 0xB3, 0xB4, 0xC6, 0x21,
        0xAF, 0x2F, 0x40, 0x42, 0xB7, 0xAD, 0x62, 0xB9, 0x74, 0x72, 0x31, 0x04, 0x7D, 0x39, 0x4A, 0xBE,
        0x6B, 0xEB, 0x7E, 0x1F, 0x43, 0xD7, 0xF5, 0xCF, 0x4F, 0xB8, 0x33, 0x57, 0xC0, 0x9B, 0x38, 0x27,
        0xBC, 0x66, 0xC1, 0x7C, 0x14, 0x6A, 0x3E, 0xFC, 0x86, 0x1C, 0xB0, 0x76, 0xEE, 0x36, 0x8F, 0xC3,
        0x02, 0xFE, 0x85, 0xE9, 0xBF, 0x34, 0x48, 0x35, 0xD6, 0xD4, 0x45, 0x6F, 0x19, 0x03, 0x97, 0x65,
        0xF4, 0xDB, 0x47, 0x96, 0x9D, 0x75, 0xE1, 0xCE, 0x32, 0x8D, 0xF2, 0x9C, 0x83, 0x82, 0xE4, 0x8B,
        0x56, 0xA4, 0x1D, 0x1E, 0xA3, 0x94, 0xFB, 0xBA, 0xE8, 0xA6, 0x05, 0xEC, 0x53, 0x26, 0x2E, 0x67,
        0xF6, 0x6C, 0x5E, 0x11, 0xD0, 0xF8, 0xF1, 0x0E, 0x58, 0x10, 0x5A, 0x7F, 0x79, 0x6D, 0x0C, 0xA1,
        0x59, 0x7A, 0x6E, 0x8E, 0xD3, 0xBD, 0x64, 0x2A, 0x89, 0x49, 0xFD, 0xD9, 0x78, 0xC4, 0xEF, 0x2C,
        0x41, 0x07, 0xDE, 0x4C, 0x2B, 0x60, 0x16, 0xC2, 0xB2, 0xDD, 0xE5, 0x0A, 0xFA, 0xAB, 0xD1, 0xC7,
        0x12, 0xC9, 0xAE, 0x08, 0x5D, 0x93, 0x99, 0x50, 0xF9, 0x5C, 0x23, 0xB6, 0x3D, 0x44, 0xAC, 0xA7,
        0xED, 0x88, 0xE3, 0x98, 0x81, 0x0B, 0x73, 0xA5, 0x0D, 0x69, 0xB1, 0x3A, 0x8C, 0x4E, 0x4B, 0xDC,
        0x9F, 0x52, 0x25, 0x71, 0x90, 0x92, 0x2D, 0xB5, 0xD8, 0x87, 0xA8, 0x9E, 0x18, 0xA0, 0x61, 0x13,
    ),
    "2021_MAPS_LIST_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x94, 0xFB, 0xBA, 0xD3, 0x69, 0xB1, 0x3A, 0xCD, 0xB8, 0x33, 0x57, 0xD8,
        0xDD, 0xE5, 0x0A, 0x0D, 0x9C, 0x86, 0x1C, 0xB0, 0xAB, 0xD1, 0xC7, 0x28, 0x0E, 0x1B, 0xCB, 0xDA,
        0xED, 0x88, 0xE3, 0x98, 0xE9, 0x12, 0xC9, 0xFC, 0xBD, 0x64, 0x2A, 0xBF, 0x0F, 0x78, 0xC4, 0xEF,
        0x7A, 0x6E, 0x87, 0xA8, 0xB9, 0xD0, 0xF8, 0xF1, 0x6D, 0x0C, 0xA1, 0x7D, 0x44, 0xAC, 0xA7, 0x18,
        0xBC, 0x66, 0xC1, 0x7C, 0x17, 0x46, 0x95, 0xA3, 0x3C, 0xEA, 0xD7, 0xF5, 0xF7, 0xB7, 0xAD, 0x62,
        0x80, 0x5A, 0x7F, 0xFF, 0x76, 0x30, 0x01, 0xD2, 0x8E, 0x56, 0xA4, 0x1D, 0x34, 0x48, 0x35, 0x43,
        0xF4, 0xDB, 0x47, 0x96, 0x1F, 0x02, 0xFE, 0x85, 0xC8, 0x38, 0x27, 0x19, 0x42, 0x41, 0x07, 0xDE,
        0x1A, 0xE7, 0x91, 0x59, 0xF6, 0x16, 0xC2, 0x81, 0xC3, 0xAE, 0x08, 0x9F, 0x51, 0xC0, 0x9B, 0x83,
        0xE6, 0x2B, 0x60, 0xE8, 0x04, 0x58, 0x10, 0xAA, 0xCF, 0x90, 0x92, 0x2D, 0x11, 0xAF, 0x2F, 0x40,
        0x06, 0xBB, 0x77, 0xF3, 0x75, 0xE1, 0xCE, 0x14, 0xB5, 0x5D, 0x93, 0x99, 0x6A, 0x3E, 0x7B, 0xCC,
        0xA6, 0x05, 0xEC, 0x89, 0xB6, 0x6B, 0xEB, 0x7E, 0x67, 0x54, 0x5F, 0xD5, 0x03, 0x97, 0x65, 0x3D,
        0x3F, 0x29, 0x68, 0x3B, 0x22, 0x32, 0x8D, 0xF2, 0x39, 0x4A, 0xBE, 0xFA, 0x21, 0x15, 0xE0, 0xC5,
        0x49, 0xFD, 0xD9, 0xD6, 0x50, 0x74, 0x72, 0x31, 0x1E, 0xA9, 0x9A, 0xDF, 0xB4, 0xC6, 0x6C, 0x5E,
        0xCA, 0x55, 0x37, 0xB2, 0x84, 0x5B, 0x24, 0x9D, 0x70, 0x8C, 0x4E, 0x4B, 0x82, 0xE4, 0x8B, 0x79,
        0xD4, 0x45, 0x6F, 0x4F, 0x9E, 0xF9, 0x5C, 0x23, 0x2C, 0x53, 0x26, 0x2E, 0x4C, 0x8A, 0x63, 0x4D,
        0x52, 0x25, 0x71, 0x09, 0x0B, 0x73, 0xA5, 0x20, 0xDC, 0xEE, 0x36, 0x8F, 0xA0, 0x61, 0x13, 0xB3,
    ),
}


def _build_decrypt_table(enc: tuple[int, ...]) -> bytes:
    dec = bytearray(256)
    for i, b in enumerate(enc):
        dec[b] = i
    return bytes(dec)


RCRYPT_DECRYPT_TABLES: dict[str, bytes] = {k: _build_decrypt_table(v) for k, v in RCRYPT_TABLES.items()}
COMPBYTE_DECODE_TABLE: bytes = RCRYPT_DECRYPT_TABLES["OLD"]

# CRijndael legacy versions 1..10 (Rijndael.cpp:1095-1123; v11 loaded from --key-dir/TextKeys.generated.h)
RIJNDAEL_LEGACY_KEYS: dict[int, bytes] = {
    1: b"fjiw239rnisf9342",
    2: b"0in123joydn11ps9",
    3: b"skrkrhtlvdj!@#wpfrmfjgrpgo!@#$qk",
    4: b"als!zjabsl@zpdltus#chlrkd^vmfaj*",
    5: b"als!zjabsl@zpdltfrmfjgrpgo!@#$qk",
    6: b"astrp!zabzjsfrmfpdogl@!@#$qljgkl",
    7: b"ljgklgl@orms!adzabfp#$q@fztrp!js",
    8: b"ljgkp!jsabfpormslgl@#$q@fztr!adz",
    9: b"#$q@fztr!adzporljgkp!jsabfmslgl@",
    10: bytes.fromhex("23247140667a74722161647a706f726c6a676b70214b6f6e676f756368616e40"),
}

RIJNDAEL_XOR_006: tuple[int, ...] = (
    0x00, 0xF0, 0xF4, 0xDB, 0x89, 0x49, 0x18, 0xA0, 0x32, 0x8D, 0x0D, 0x69, 0x56, 0xA4, 0x86, 0x1C,
    0x41, 0x07, 0xBC, 0x66, 0x1B, 0xCB, 0xFA, 0xAB, 0xCD, 0x3C, 0x8C, 0x4E, 0xBF, 0x34, 0x59, 0x7A,
    0xFB, 0xBA, 0x45, 0x6F, 0x90, 0x92, 0x9D, 0x75, 0xF6, 0x6C, 0x74, 0x72, 0x0C, 0xA1, 0x5E, 0x11,
    0xE3, 0x98, 0x3E, 0xFC, 0xB1, 0x3A, 0xDF, 0x70, 0x2E, 0x67, 0x99, 0x50, 0x4A, 0xBE, 0x40, 0x42,
    0x16, 0xC2, 0xCC, 0xF7, 0xEA, 0x22, 0x4B, 0xDC, 0x5A, 0x7F, 0x97, 0x65, 0x85, 0xE9, 0xF5, 0xCF,
    0xDA, 0xE6, 0xD1, 0xC7, 0xE5, 0x0A, 0xF3, 0x80, 0xEE, 0x36, 0x78, 0xC4, 0x7E, 0x1F, 0x48, 0x35,
    0x29, 0x68, 0xD5, 0xC8, 0x55, 0x37, 0xD2, 0x06, 0xBB, 0x77, 0x3B, 0x1A, 0xC0, 0x9B, 0xB7, 0xAD,
    0x20, 0x84, 0xF9, 0x5C, 0x12, 0xC9, 0xE8, 0xA6, 0x30, 0x01, 0x09, 0x3F, 0x19, 0x03, 0xD0, 0xF8,
    0x02, 0xFE, 0x43, 0xD7, 0x2B, 0x60, 0x28, 0x7B, 0x3D, 0x44, 0x6B, 0xEB, 0xED, 0x88, 0x14, 0x6A,
    0x83, 0x82, 0x53, 0x26, 0xA9, 0x9A, 0xFF, 0xCA, 0xEF, 0x2C, 0x2D, 0xB5, 0xA3, 0x94, 0xD6, 0xD4,
    0xA2, 0xE2, 0xE1, 0xCE, 0x62, 0xB9, 0x8F, 0xC3, 0x05, 0xEC, 0xAC, 0xA7, 0xDE, 0x4C, 0xC1, 0x7C,
    0x64, 0x2A, 0x33, 0x57, 0xF1, 0x0E, 0xE4, 0x8B, 0xFD, 0xD9, 0x61, 0x13, 0x4D, 0x51, 0x47, 0x96,
    0x1D, 0x1E, 0xB0, 0x76, 0xC5, 0x0F, 0x25, 0x71, 0xE7, 0x91, 0x46, 0x95, 0x5B, 0x24, 0x23, 0xB6,
    0x6E, 0x8E, 0xF2, 0x9C, 0xC6, 0x21, 0xAE, 0x08, 0x81, 0x0B, 0xD8, 0x87, 0x73, 0xA5, 0xA8, 0x9E,
    0x31, 0x04, 0x38, 0x27, 0x54, 0x5F, 0x79, 0x6D, 0xAF, 0x2F, 0x58, 0x10, 0xD3, 0xBD, 0x4F, 0xB8,
    0xB2, 0xDD, 0xB3, 0xB4, 0xAA, 0x17, 0x7D, 0x39, 0x15, 0xE0, 0x9F, 0x52, 0x8A, 0x63, 0x5D, 0x93,
)

RIJNDAEL_XOR_007: tuple[int, ...] = (
    0x00, 0xF0, 0x5D, 0x93, 0x15, 0xE0, 0xAA, 0x17, 0xB2, 0xDD, 0xD3, 0xBD, 0xAF, 0x2F, 0x54, 0x5F,
    0xF4, 0xDB, 0x8A, 0x63, 0x31, 0x04, 0x73, 0xA5, 0x81, 0x0B, 0xC6, 0x21, 0x6E, 0x8E, 0x5B, 0x24,
    0x89, 0x49, 0xE7, 0x91, 0xC5, 0x0F, 0x1D, 0x1E, 0x4D, 0x51, 0xFD, 0xD9, 0xF1, 0x0E, 0x64, 0x2A,
    0x18, 0xA0, 0xDE, 0x4C, 0x05, 0xEC, 0x62, 0xB9, 0xA2, 0xE2, 0xA3, 0x94, 0xEF, 0x2C, 0xA9, 0x9A,
    0x32, 0x8D, 0x83, 0x82, 0xED, 0x88, 0x3D, 0x44, 0x2B, 0x60, 0x02, 0xFE, 0x19, 0x03, 0x30, 0x01,
    0x0D, 0x69, 0x12, 0xC9, 0x20, 0x84, 0xC0, 0x9B, 0xBB, 0x77, 0x55, 0x37, 0x29, 0x68, 0x7E, 0x1F,
    0x56, 0xA4, 0xEE, 0x36, 0xE5, 0x0A, 0xDA, 0xE6, 0x85, 0xE9, 0x5A, 0x7F, 0xEA, 0x22, 0x16, 0xC2,
    0x86, 0x1C, 0x4A, 0xBE, 0x2E, 0x67, 0xB1, 0x3A, 0xE3, 0x98, 0x0C, 0xA1, 0xF6, 0x6C, 0x90, 0x92,
    0x41, 0x07, 0xFB, 0xBA, 0xBF, 0x34, 0xCD, 0x3C, 0x1B, 0xCB, 0x9F, 0x52, 0x7D, 0x39, 0xB3, 0xB4,
    0xBC, 0x66, 0x4F, 0xB8, 0x79, 0x6D, 0xA8, 0x9E, 0xAE, 0x08, 0x23, 0xB6, 0x25, 0x71, 0x47, 0x96,
    0xE4, 0x8B, 0xC1, 0x7C, 0x8F, 0xC3, 0xD6, 0xD4, 0xFF, 0xCA, 0x14, 0x6A, 0x28, 0x7B, 0xD0, 0xF8,
    0xFA, 0xAB, 0xE8, 0xA6, 0xB7, 0xAD, 0xD2, 0x06, 0x48, 0x35, 0xF3, 0x80, 0xF5, 0xCF, 0x4B, 0xDC,
    0x40, 0x42, 0xDF, 0x70, 0x5E, 0x11, 0x9D, 0x75, 0x59, 0x7A, 0x58, 0x10, 0xD8, 0x87, 0x46, 0x95,
    0x8C, 0x4E, 0x61, 0x13, 0xAC, 0xA7, 0x2D, 0xB5, 0x6B, 0xEB, 0x09, 0x3F, 0x3B, 0x1A, 0x78, 0xC4,
    0x97, 0x65, 0x99, 0x50, 0x74, 0x72, 0x53, 0x26, 0xE1, 0xCE, 0x33, 0x57, 0xB0, 0x76, 0xF2, 0x9C,
    0x38, 0x27, 0x45, 0x6F, 0x3E, 0xFC, 0xCC, 0xF7, 0xD1, 0xC7, 0xD5, 0xC8, 0xF9, 0x5C, 0x43, 0xD7,
)

RIJNDAEL_XOR_008: tuple[int, ...] = (
    0x00, 0xF0, 0x5D, 0x93, 0xF5, 0xCF, 0x4B, 0xDC, 0x1B, 0xCB, 0x9F, 0x52, 0xC5, 0x0F, 0x1D, 0x1E,
    0xF9, 0x5C, 0x43, 0xD7, 0x2B, 0x60, 0x02, 0xFE, 0xEA, 0x22, 0x16, 0xC2, 0xE1, 0xCE, 0x33, 0x57,
    0xF6, 0x6C, 0x90, 0x92, 0x3B, 0x1A, 0x78, 0xC4, 0x31, 0x04, 0x73, 0xA5, 0xAC, 0xA7, 0x2D, 0xB5,
    0xBF, 0x34, 0xCD, 0x3C, 0x32, 0x8D, 0x83, 0x82, 0x38, 0x27, 0x45, 0x6F, 0x0D, 0x69, 0x12, 0xC9,
    0x15, 0xE0, 0xAA, 0x17, 0x6B, 0xEB, 0x09, 0x3F, 0xB0, 0x76, 0xF2, 0x9C, 0x20, 0x84, 0xC0, 0x9B,
    0xD1, 0xC7, 0xD5, 0xC8, 0xED, 0x88, 0x3D, 0x44, 0x89, 0x49, 0xE7, 0x91, 0x8C, 0x4E, 0x61, 0x13,
    0x6E, 0x8E, 0x5B, 0x24, 0xB7, 0xAD, 0xD2, 0x06, 0xBC, 0x66, 0x4F, 0xB8, 0x18, 0xA0, 0xDE, 0x4C,
    0xE4, 0x8B, 0xC1, 0x7C, 0xEF, 0x2C, 0xA9, 0x9A, 0xBB, 0x77, 0x55, 0x37, 0x48, 0x35, 0xF3, 0x80,
    0xB2, 0xDD, 0xD3, 0xBD, 0x28, 0x7B, 0xD0, 0xF8, 0xAE, 0x08, 0x23, 0xB6, 0x4D, 0x51, 0xFD, 0xD9,
    0xD8, 0x87, 0x46, 0x95, 0x56, 0xA4, 0xEE, 0x36, 0x86, 0x1C, 0x4A, 0xBE, 0xFA, 0xAB, 0xE8, 0xA6,
    0xE3, 0x98, 0x0C, 0xA1, 0x5E, 0x11, 0x9D, 0x75, 0x2E, 0x67, 0xB1, 0x3A, 0x74, 0x72, 0x53, 0x26,
    0x41, 0x07, 0xFB, 0xBA, 0xA2, 0xE2, 0xA3, 0x94, 0x8F, 0xC3, 0xD6, 0xD4, 0xF1, 0x0E, 0x64, 0x2A,
    0xAF, 0x2F, 0x54, 0x5F, 0x59, 0x7A, 0x58, 0x10, 0x40, 0x42, 0xDF, 0x70, 0x85, 0xE9, 0x5A, 0x7F,
    0x25, 0x71, 0x47, 0x96, 0x19, 0x03, 0x30, 0x01, 0x81, 0x0B, 0xC6, 0x21, 0x7D, 0x39, 0xB3, 0xB4,
    0x29, 0x68, 0x7E, 0x1F, 0x97, 0x65, 0x99, 0x50, 0x3E, 0xFC, 0xCC, 0xF7, 0xE5, 0x0A, 0xDA, 0xE6,
    0xFF, 0xCA, 0x14, 0x6A, 0x05, 0xEC, 0x62, 0xB9, 0xF4, 0xDB, 0x8A, 0x63, 0x79, 0x6D, 0xA8, 0x9E,
)

RIJNDAEL_XOR_009: tuple[int, ...] = (
    0x00, 0xF0, 0x5D, 0x93, 0xF5, 0xCF, 0x4B, 0xDC, 0x1B, 0xCB, 0x9F, 0x52, 0xC5, 0x0F, 0x1D, 0x1E,
    0xFF, 0xCA, 0x14, 0x6A, 0x05, 0xEC, 0x62, 0xB9, 0xF4, 0xDB, 0x8A, 0x63, 0x79, 0x6D, 0xA8, 0x9E,
    0xF9, 0x5C, 0x43, 0xD7, 0x2B, 0x60, 0x02, 0xFE, 0xEA, 0x22, 0x16, 0xC2, 0xE1, 0xCE, 0x33, 0x57,
    0x29, 0x68, 0x7E, 0x1F, 0x97, 0x65, 0x99, 0x50, 0x3E, 0xFC, 0xCC, 0xF7, 0xE5, 0x0A, 0xDA, 0xE6,
    0xF6, 0x6C, 0x90, 0x92, 0x3B, 0x1A, 0x78, 0xC4, 0x31, 0x04, 0x73, 0xA5, 0xAC, 0xA7, 0x2D, 0xB5,
    0x25, 0x71, 0x47, 0x96, 0x19, 0x03, 0x30, 0x01, 0x81, 0x0B, 0xC6, 0x21, 0x7D, 0x39, 0xB3, 0xB4,
    0xBF, 0x34, 0xCD, 0x3C, 0x32, 0x8D, 0x83, 0x82, 0x38, 0x27, 0x45, 0x6F, 0x0D, 0x69, 0x12, 0xC9,
    0xAF, 0x2F, 0x54, 0x5F, 0x59, 0x7A, 0x58, 0x10, 0x40, 0x42, 0xDF, 0x70, 0x85, 0xE9, 0x5A, 0x7F,
    0x15, 0xE0, 0xAA, 0x17, 0x6B, 0xEB, 0x09, 0x3F, 0xB0, 0x76, 0xF2, 0x9C, 0x20, 0x84, 0xC0, 0x9B,
    0x41, 0x07, 0xFB, 0xBA, 0xA2, 0xE2, 0xA3, 0x94, 0x8F, 0xC3, 0xD6, 0xD4, 0xF1, 0x0E, 0x64, 0x2A,
    0xD1, 0xC7, 0xD5, 0xC8, 0xED, 0x88, 0x3D, 0x44, 0x89, 0x49, 0xE7, 0x91, 0x8C, 0x4E, 0x61, 0x13,
    0xE3, 0x98, 0x0C, 0xA1, 0x5E, 0x11, 0x9D, 0x75, 0x2E, 0x67, 0xB1, 0x3A, 0x74, 0x72, 0x53, 0x26,
    0x6E, 0x8E, 0x5B, 0x24, 0xB7, 0xAD, 0xD2, 0x06, 0xBC, 0x66, 0x4F, 0xB8, 0x18, 0xA0, 0xDE, 0x4C,
    0xD8, 0x87, 0x46, 0x95, 0x56, 0xA4, 0xEE, 0x36, 0x86, 0x1C, 0x4A, 0xBE, 0xFA, 0xAB, 0xE8, 0xA6,
    0xE4, 0x8B, 0xC1, 0x7C, 0xEF, 0x2C, 0xA9, 0x9A, 0xBB, 0x77, 0x55, 0x37, 0x48, 0x35, 0xF3, 0x80,
    0xB2, 0xDD, 0xD3, 0xBD, 0x28, 0x7B, 0xD0, 0xF8, 0xAE, 0x08, 0x23, 0xB6, 0x4D, 0x51, 0xFD, 0xD9,
)

RIJNDAEL_XOR_010: tuple[int, ...] = (
    0xA2, 0xE2, 0xA3, 0x94, 0x5E, 0x11, 0x9D, 0x75, 0x56, 0xA4, 0xEE, 0x36, 0x28, 0x7B, 0xD0, 0xF8,
    0xAF, 0x2F, 0x54, 0x5F, 0x25, 0x71, 0x47, 0x96, 0x29, 0x68, 0x7E, 0x1F, 0xFF, 0xCA, 0x14, 0x6A,
    0xF9, 0x5C, 0x43, 0xD7, 0x2B, 0x60, 0x02, 0xFE, 0xEA, 0x22, 0x16, 0xC2, 0xE1, 0xCE, 0x33, 0x57,
    0x29, 0x68, 0x7E, 0x1F, 0x97, 0x65, 0x99, 0x50, 0x3E, 0xFC, 0xCC, 0xF7, 0xE5, 0x0A, 0xDA, 0xE6,
    0x41, 0x07, 0xFB, 0xBA, 0xA2, 0xE2, 0xA3, 0x94, 0x8F, 0xC3, 0xD6, 0xD4, 0xF1, 0x0E, 0x64, 0x2A,
    0x25, 0x71, 0x47, 0x96, 0x19, 0x03, 0x30, 0x01, 0x81, 0x0B, 0xC6, 0x21, 0x7D, 0x39, 0xB3, 0xB4,
    0xBF, 0x34, 0xCD, 0x3C, 0x32, 0x8D, 0x83, 0x82, 0x38, 0x27, 0x45, 0x6F, 0x0D, 0x69, 0x12, 0xC9,
    0xAF, 0x2F, 0x54, 0x5F, 0x59, 0x7A, 0x58, 0x10, 0x40, 0x42, 0xDF, 0x70, 0x85, 0xE9, 0x5A, 0x7F,
    0x15, 0xE0, 0xAA, 0x17, 0x6B, 0xEB, 0x09, 0x3F, 0xB0, 0x76, 0xF2, 0x9C, 0x20, 0x84, 0xC0, 0x9B,
    0xFF, 0xCA, 0x14, 0x6A, 0x05, 0xEC, 0x62, 0xB9, 0xF4, 0xDB, 0x8A, 0x63, 0x79, 0x6D, 0xA8, 0x9E,
    0xD1, 0xC7, 0xD5, 0xC8, 0xED, 0x88, 0x3D, 0x44, 0x89, 0x49, 0xE7, 0x91, 0x8C, 0x4E, 0x61, 0x13,
    0xE3, 0x98, 0x0C, 0xA1, 0x5E, 0x11, 0x9D, 0x75, 0x2E, 0x67, 0xB1, 0x3A, 0x74, 0x72, 0x53, 0x26,
    0x6E, 0x8E, 0x5B, 0x24, 0xB7, 0xAD, 0xD2, 0x06, 0xBC, 0x66, 0x4F, 0xB8, 0x18, 0xA0, 0xDE, 0x4C,
    0xD8, 0x87, 0x46, 0x95, 0x56, 0xA4, 0xEE, 0x36, 0x86, 0x1C, 0x4A, 0xBE, 0xFA, 0xAB, 0xE8, 0xA6,
    0xE4, 0x8B, 0xC1, 0x7C, 0xEF, 0x2C, 0xA9, 0x9A, 0xBB, 0x77, 0x55, 0x37, 0x48, 0x35, 0xF3, 0x80,
    0xB2, 0xDD, 0xD3, 0xBD, 0x28, 0x7B, 0xD0, 0xF8, 0xAE, 0x08, 0x23, 0xB6, 0x4D, 0x51, 0xFD, 0xD9,
)

# ---------------------------------------------------------------------------
# AES-ECB Backend (Windows bcrypt.dll with Pure-Python Fallback)
# ---------------------------------------------------------------------------


class _PureAes:
    """Minimal FIPS-197 AES-128/256 ECB fallback when bcrypt.dll is unavailable."""

    SBOX = (
        0x63, 0x7C, 0x77, 0x7B, 0xF2, 0x6B, 0x6F, 0xC5, 0x30, 0x01, 0x67, 0x2B, 0xFE, 0xD7, 0xAB, 0x76,
        0xCA, 0x82, 0xC9, 0x7D, 0xFA, 0x59, 0x47, 0xF0, 0xAD, 0xD4, 0xA2, 0xAF, 0x9C, 0xA4, 0x72, 0xC0,
        0xB7, 0xFD, 0x93, 0x26, 0x36, 0x3F, 0xF7, 0xCC, 0x34, 0xA5, 0xE5, 0xF1, 0x71, 0xD8, 0x31, 0x15,
        0x04, 0xC7, 0x23, 0xC3, 0x18, 0x96, 0x05, 0x9A, 0x07, 0x12, 0x80, 0xE2, 0xEB, 0x27, 0xB2, 0x75,
        0x09, 0x83, 0x2C, 0x1A, 0x1B, 0x6E, 0x5A, 0xA0, 0x52, 0x3B, 0xD6, 0xB3, 0x29, 0xE3, 0x2F, 0x84,
        0x53, 0xD1, 0x00, 0xED, 0x20, 0xFC, 0xB1, 0x5B, 0x6A, 0xCB, 0xBE, 0x39, 0x4A, 0x4C, 0x58, 0xCF,
        0xD0, 0xEF, 0xAA, 0xFB, 0x43, 0x4D, 0x33, 0x85, 0x45, 0xF9, 0x02, 0x7F, 0x50, 0x3C, 0x9F, 0xA8,
        0x51, 0xA3, 0x40, 0x8F, 0x92, 0x9D, 0x38, 0xF5, 0xBC, 0xB6, 0xDA, 0x21, 0x10, 0xFF, 0xF3, 0xD2,
        0xCD, 0x0C, 0x13, 0xEC, 0x5F, 0x97, 0x44, 0x17, 0xC4, 0xA7, 0x7E, 0x3D, 0x64, 0x5D, 0x19, 0x73,
        0x60, 0x81, 0x4F, 0xDC, 0x22, 0x2A, 0x90, 0x88, 0x46, 0xEE, 0xB8, 0x14, 0xDE, 0x5E, 0x0B, 0xDB,
        0xE0, 0x32, 0x3A, 0x0A, 0x49, 0x06, 0x24, 0x5C, 0xC2, 0xD3, 0xAC, 0x62, 0x91, 0x95, 0xE4, 0x79,
        0xE7, 0xC8, 0x37, 0x6D, 0x8D, 0xD5, 0x4E, 0xA9, 0x6C, 0x56, 0xF4, 0xEA, 0x65, 0x7A, 0xAE, 0x08,
        0xBA, 0x78, 0x25, 0x2E, 0x1C, 0xA6, 0xB4, 0xC6, 0xE8, 0xDD, 0x74, 0x1F, 0x4B, 0xBD, 0x8B, 0x8A,
        0x70, 0x3E, 0xB5, 0x66, 0x48, 0x03, 0xF6, 0x0E, 0x61, 0x35, 0x57, 0xB9, 0x86, 0xC1, 0x1D, 0x9E,
        0xE1, 0xF8, 0x98, 0x11, 0x69, 0xD9, 0x8E, 0x94, 0x9B, 0x1E, 0x87, 0xE9, 0xCE, 0x55, 0x28, 0xDF,
        0x8C, 0xA1, 0x89, 0x0D, 0xBF, 0xE6, 0x42, 0x68, 0x41, 0x99, 0x2D, 0x0F, 0xB0, 0x54, 0xBB, 0x16,
    )
    INV_SBOX = tuple(sorted(range(256), key=SBOX.__getitem__))
    RCON = (0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1B, 0x36)

    @staticmethod
    def _xtime(a: int) -> int:
        return ((a << 1) ^ 0x1B) & 0xFF if (a & 0x80) else (a << 1)

    @classmethod
    def _gmul(cls, a: int, b: int) -> int:
        p = 0
        for _ in range(8):
            if b & 1:
                p ^= a
            a = cls._xtime(a)
            b >>= 1
        return p

    @classmethod
    def _expand_key(cls, key: bytes) -> list[list[int]]:
        nk = len(key) // 4
        nr = {4: 10, 6: 12, 8: 14}[nk]
        w = [list(key[4 * i : 4 * i + 4]) for i in range(nk)]
        for i in range(nk, 4 * (nr + 1)):
            temp = list(w[i - 1])
            if i % nk == 0:
                temp = [cls.SBOX[temp[1]] ^ cls.RCON[i // nk - 1], cls.SBOX[temp[2]], cls.SBOX[temp[3]], cls.SBOX[temp[0]]]
            elif nk > 6 and i % nk == 4:
                temp = [cls.SBOX[b] for b in temp]
            w.append([w[i - nk][j] ^ temp[j] for j in range(4)])
        return [sum(w[4 * r : 4 * r + 4], []) for r in range(nr + 1)]

    @classmethod
    def encrypt_ecb(cls, key: bytes, data: bytes) -> bytes:
        rkeys = cls._expand_key(key)
        nr = len(rkeys) - 1
        out = bytearray(len(data))
        for off in range(0, len(data), 16):
            s = [data[off + i] ^ rkeys[0][i] for i in range(16)]
            for r in range(1, nr + 1):
                s = [cls.SBOX[b] for b in s]
                s = [
                    s[0], s[5], s[10], s[15],
                    s[4], s[9], s[14], s[3],
                    s[8], s[13], s[2], s[7],
                    s[12], s[1], s[6], s[11],
                ]
                if r < nr:
                    ns = [0] * 16
                    for c in range(4):
                        i0 = 4 * c
                        a0, a1, a2, a3 = s[i0], s[i0 + 1], s[i0 + 2], s[i0 + 3]
                        ns[i0] = cls._gmul(a0, 2) ^ cls._gmul(a1, 3) ^ a2 ^ a3
                        ns[i0 + 1] = a0 ^ cls._gmul(a1, 2) ^ cls._gmul(a2, 3) ^ a3
                        ns[i0 + 2] = a0 ^ a1 ^ cls._gmul(a2, 2) ^ cls._gmul(a3, 3)
                        ns[i0 + 3] = cls._gmul(a0, 3) ^ a1 ^ a2 ^ cls._gmul(a3, 2)
                    s = ns
                rk = rkeys[r]
                for i in range(16):
                    s[i] ^= rk[i]
            out[off : off + 16] = bytes(s)
        return bytes(out)

    @classmethod
    def decrypt_ecb(cls, key: bytes, data: bytes) -> bytes:
        rkeys = cls._expand_key(key)
        nr = len(rkeys) - 1
        out = bytearray(len(data))
        for off in range(0, len(data), 16):
            s = [data[off + i] ^ rkeys[nr][i] for i in range(16)]
            for r in range(nr - 1, -1, -1):
                s = [
                    s[0], s[13], s[10], s[7],
                    s[4], s[1], s[14], s[11],
                    s[8], s[5], s[2], s[15],
                    s[12], s[9], s[6], s[3],
                ]
                s = [cls.INV_SBOX[b] for b in s]
                rk = rkeys[r]
                for i in range(16):
                    s[i] ^= rk[i]
                if r > 0:
                    ns = [0] * 16
                    for c in range(4):
                        i0 = 4 * c
                        a0, a1, a2, a3 = s[i0], s[i0 + 1], s[i0 + 2], s[i0 + 3]
                        ns[i0] = cls._gmul(a0, 14) ^ cls._gmul(a1, 11) ^ cls._gmul(a2, 13) ^ cls._gmul(a3, 9)
                        ns[i0 + 1] = cls._gmul(a0, 9) ^ cls._gmul(a1, 14) ^ cls._gmul(a2, 11) ^ cls._gmul(a3, 13)
                        ns[i0 + 2] = cls._gmul(a0, 13) ^ cls._gmul(a1, 9) ^ cls._gmul(a2, 14) ^ cls._gmul(a3, 11)
                        ns[i0 + 3] = cls._gmul(a0, 11) ^ cls._gmul(a1, 13) ^ cls._gmul(a2, 9) ^ cls._gmul(a3, 14)
                    s = ns
            out[off : off + 16] = bytes(s)
        return bytes(out)


class AesEcbProvider:
    """Windows bcrypt.dll AES-ECB provider with pure-Python fallback."""

    def __init__(self) -> None:
        self._bcrypt = None
        self._alg = wintypes.HANDLE()
        self._obj_len = 0
        if os.name == "nt":
            try:
                bc = ctypes.WinDLL("bcrypt.dll")
                bc.BCryptOpenAlgorithmProvider.argtypes = [
                    ctypes.POINTER(wintypes.HANDLE),
                    wintypes.LPCWSTR,
                    wintypes.LPCWSTR,
                    wintypes.ULONG,
                ]
                bc.BCryptOpenAlgorithmProvider.restype = ctypes.c_long
                bc.BCryptSetProperty.argtypes = [
                    wintypes.HANDLE,
                    wintypes.LPCWSTR,
                    ctypes.c_void_p,
                    wintypes.ULONG,
                    wintypes.ULONG,
                ]
                bc.BCryptSetProperty.restype = ctypes.c_long
                bc.BCryptGetProperty.argtypes = [
                    wintypes.HANDLE,
                    wintypes.LPCWSTR,
                    ctypes.c_void_p,
                    wintypes.ULONG,
                    ctypes.POINTER(wintypes.ULONG),
                    wintypes.ULONG,
                ]
                bc.BCryptGetProperty.restype = ctypes.c_long
                bc.BCryptGenerateSymmetricKey.argtypes = [
                    wintypes.HANDLE,
                    ctypes.POINTER(wintypes.HANDLE),
                    ctypes.c_void_p,
                    wintypes.ULONG,
                    ctypes.c_void_p,
                    wintypes.ULONG,
                    wintypes.ULONG,
                ]
                bc.BCryptGenerateSymmetricKey.restype = ctypes.c_long
                bc.BCryptEncrypt.argtypes = [
                    wintypes.HANDLE,
                    ctypes.c_void_p,
                    wintypes.ULONG,
                    ctypes.c_void_p,
                    ctypes.c_void_p,
                    wintypes.ULONG,
                    ctypes.c_void_p,
                    wintypes.ULONG,
                    ctypes.POINTER(wintypes.ULONG),
                    wintypes.ULONG,
                ]
                bc.BCryptEncrypt.restype = ctypes.c_long
                bc.BCryptDecrypt.argtypes = [
                    wintypes.HANDLE,
                    ctypes.c_void_p,
                    wintypes.ULONG,
                    ctypes.c_void_p,
                    ctypes.c_void_p,
                    wintypes.ULONG,
                    ctypes.c_void_p,
                    wintypes.ULONG,
                    ctypes.POINTER(wintypes.ULONG),
                    wintypes.ULONG,
                ]
                bc.BCryptDecrypt.restype = ctypes.c_long
                bc.BCryptDestroyKey.argtypes = [wintypes.HANDLE]
                bc.BCryptDestroyKey.restype = ctypes.c_long
                bc.BCryptCloseAlgorithmProvider.argtypes = [wintypes.HANDLE, wintypes.ULONG]
                bc.BCryptCloseAlgorithmProvider.restype = ctypes.c_long

                h_alg = wintypes.HANDLE()
                st = bc.BCryptOpenAlgorithmProvider(ctypes.byref(h_alg), "AES", None, 0)
                if st >= 0:
                    mode_buf = ctypes.create_unicode_buffer("ChainingModeECB")
                    st = bc.BCryptSetProperty(
                        h_alg,
                        "ChainingMode",
                        ctypes.byref(mode_buf),
                        ctypes.sizeof(mode_buf),
                        0,
                    )
                    if st >= 0:
                        obj_len = wintypes.ULONG(0)
                        res = wintypes.ULONG(0)
                        st = bc.BCryptGetProperty(
                            h_alg,
                            "ObjectLength",
                            ctypes.byref(obj_len),
                            ctypes.sizeof(obj_len),
                            ctypes.byref(res),
                            0,
                        )
                        if st >= 0 and obj_len.value > 0:
                            self._bcrypt = bc
                            self._alg = h_alg
                            self._obj_len = obj_len.value
                        else:
                            bc.BCryptCloseAlgorithmProvider(h_alg, 0)
                    else:
                        bc.BCryptCloseAlgorithmProvider(h_alg, 0)
            except Exception:
                self._bcrypt = None

    def close(self) -> None:
        if self._bcrypt is not None and self._alg:
            try:
                self._bcrypt.BCryptCloseAlgorithmProvider(self._alg, 0)
            except Exception:
                pass
            self._alg = wintypes.HANDLE()

    def _transform_ecb(self, key: bytes, data: bytes, encrypt: bool) -> bytes:
        if not data:
            return b""
        if len(data) % 16 != 0:
            raise ValueError(f"AES-ECB input size must be multiple of 16, got {len(data)}")
        if self._bcrypt is None:
            return _PureAes.encrypt_ecb(key, data) if encrypt else _PureAes.decrypt_ecb(key, data)

        bc = self._bcrypt
        key_obj = (ctypes.c_ubyte * self._obj_len)()
        key_buf = (ctypes.c_ubyte * len(key)).from_buffer_copy(key)
        h_key = wintypes.HANDLE()
        st = bc.BCryptGenerateSymmetricKey(
            self._alg,
            ctypes.byref(h_key),
            key_obj,
            self._obj_len,
            key_buf,
            len(key),
            0,
        )
        if st < 0:
            raise RuntimeError(f"BCryptGenerateSymmetricKey failed: 0x{st & 0xFFFFFFFF:08X}")
        try:
            in_buf = (ctypes.c_ubyte * len(data)).from_buffer_copy(data)
            out_buf = (ctypes.c_ubyte * len(data))()
            written = wintypes.ULONG(0)
            fn = bc.BCryptEncrypt if encrypt else bc.BCryptDecrypt
            st = fn(
                h_key,
                in_buf,
                len(data),
                None,
                None,
                0,
                out_buf,
                len(data),
                ctypes.byref(written),
                0,
            )
            if st < 0 or written.value != len(data):
                raise RuntimeError(f"BCrypt AES-ECB failed: 0x{st & 0xFFFFFFFF:08X}")
            return bytes(out_buf)
        finally:
            bc.BCryptDestroyKey(h_key)

    def encrypt_ecb(self, key: bytes, data: bytes) -> bytes:
        return self._transform_ecb(key, data, True)

    def decrypt_ecb(self, key: bytes, data: bytes) -> bytes:
        return self._transform_ecb(key, data, False)


# ---------------------------------------------------------------------------
# Runtime Key Loader (--key-dir / RAN_KEY_DIR)
# ---------------------------------------------------------------------------


def _parse_c_byte_array(header_text: str, symbol_name: str, expected_len: int, file_path: str) -> bytes:
    m = re.search(
        rf"\b{re.escape(symbol_name)}\s*\[\s*{expected_len}\s*\]\s*=\s*\{{([^}}]+)\}}",
        header_text,
        re.DOTALL,
    )
    if not m:
        raise RuntimeError(
            f"Could not find {symbol_name}[{expected_len}] in '{file_path}'. "
            "Verify --key-dir or RAN_KEY_DIR points to a valid KeyRotation directory."
        )
    tokens = [tok.strip() for tok in m.group(1).split(",") if tok.strip()]
    vals = [int(tok, 0) & 0xFF for tok in tokens]
    if len(vals) != expected_len:
        raise RuntimeError(
            f"{symbol_name} in '{file_path}' has {len(vals)} bytes, expected {expected_len}."
        )
    return bytes(vals)


class RuntimeKeyring:
    """Keys loaded strictly read-only at runtime from --key-dir / RAN_KEY_DIR."""

    def __init__(self, key_dir: str) -> None:
        if not key_dir or not os.path.isdir(key_dir):
            raise RuntimeError(
                f"Key directory does not exist: '{key_dir}'. "
                "Provide a valid directory via --key-dir <path> or set environment variable RAN_KEY_DIR."
            )

        env_path = os.path.join(key_dir, "EnvelopeKeys.generated.h")
        id_path = os.path.join(key_dir, "KeysetIdentity.generated.h")
        txt_path = os.path.join(key_dir, "TextKeys.generated.h")
        for p in (env_path, id_path, txt_path):
            if not os.path.isfile(p):
                raise RuntimeError(
                    f"Missing required key header '{p}'. "
                    "Verify --key-dir <path> or RAN_KEY_DIR contains EnvelopeKeys.generated.h, "
                    "KeysetIdentity.generated.h, and TextKeys.generated.h."
                )

        try:
            env_txt = open(env_path, "r", encoding="utf-8").read()
            id_txt = open(id_path, "r", encoding="utf-8").read()
            txt_txt = open(txt_path, "r", encoding="utf-8").read()
        except OSError as exc:
            raise RuntimeError(
                f"Failed reading key headers from --key-dir '{key_dir}' (or RAN_KEY_DIR): {exc}"
            ) from exc

        self.encryption_key = _parse_c_byte_array(env_txt, "EncryptionKey", 32, env_path)
        self.authentication_key = _parse_c_byte_array(env_txt, "AuthenticationKey", 32, env_path)
        self.keyset_id = _parse_c_byte_array(id_txt, "KeysetId", 16, id_path)
        self.normal_text_11 = _parse_c_byte_array(txt_txt, "NormalText11", 32, txt_path)


# ---------------------------------------------------------------------------
# Decryption Primitives (AssetKeyEnvelope, CRijndael, RCryptByte, compbyte)
# ---------------------------------------------------------------------------

ENVELOPE_MAGIC = b"RANKEY26"
ENVELOPE_HEADER_BYTES = 128
ENVELOPE_VALID_FAMILIES = (3, 1, 2)  # RccEntry=3, Serial=1, Xml=2


def unwrap_envelope_loop(data: bytes, keys: RuntimeKeyring, aes: AesEcbProvider) -> bytes:
    cur = data
    while len(cur) >= ENVELOPE_HEADER_BYTES and cur[:8] == ENVELOPE_MAGIC:
        magic, version, family, header_bytes, flags, key_id, nonce, payload_bytes, auth_tag, reserved = struct.unpack_from(
            "<8sIIII16s16sQ32s32s", cur, 0
        )
        if (
            magic != ENVELOPE_MAGIC
            or version != 1
            or family not in ENVELOPE_VALID_FAMILIES
            or header_bytes != ENVELOPE_HEADER_BYTES
            or flags != 0
            or key_id != keys.keyset_id
            or payload_bytes != len(cur) - ENVELOPE_HEADER_BYTES
            or reserved != b"\x00" * 32
        ):
            raise RuntimeError(
                f"Invalid AssetKeyEnvelope header (ver={version}, fam={family}, hdr={header_bytes}, "
                f"flags={flags}, payload={payload_bytes}, actual={len(cur) - ENVELOPE_HEADER_BYTES})"
            )

        payload = cur[ENVELOPE_HEADER_BYTES:]
        auth_header = cur[:64] + (b"\x00" * 32) + cur[96:128]
        mac = hmac.new(keys.authentication_key, auth_header + payload, hashlib.sha256).digest()
        if not hmac.compare_digest(mac, auth_tag):
            raise RuntimeError("AssetKeyEnvelope HMAC-SHA256 verification failed")

        if payload_bytes == 0:
            cur = b""
            continue

        blocks = (payload_bytes + 15) // 16
        counter_blocks = bytearray(blocks * 16)
        ctr = bytearray(nonce)
        for blk in range(blocks):
            counter_blocks[blk * 16 : (blk + 1) * 16] = ctr
            for i in range(15, -1, -1):
                ctr[i] = (ctr[i] + 1) & 0xFF
                if ctr[i] != 0:
                    break
        keystream = aes.encrypt_ecb(keys.encryption_key, bytes(counter_blocks))
        # Fast XOR via int.from_bytes
        p_int = int.from_bytes(payload, "little")
        k_int = int.from_bytes(keystream[:payload_bytes], "little")
        cur = (p_int ^ k_int).to_bytes(payload_bytes, "little")
    return cur


def _rijndael_derive_key(n_version: int, keys: RuntimeKeyring) -> bytes:
    if n_version == 11:
        raw = keys.normal_text_11
    elif 1 <= n_version <= 10:
        raw = RIJNDAEL_LEGACY_KEYS[n_version]
    else:
        raise RuntimeError(f"Unsupported CRijndael version {n_version}")

    keydec = bytearray(raw)
    if n_version == 5:
        for i in range(len(keydec)):
            b = keydec[i] ^ 0x21
            b = (b + (0x21 ^ 0x10)) & 0xFF
            keydec[i] = b
    elif n_version == 6:
        for i in range(len(keydec)):
            b = keydec[i] ^ RIJNDAEL_XOR_006[i % 256]
            b = (b + 0xFF) & 0xFF
            keydec[i] = b ^ 0x67
    elif n_version == 7:
        for i in range(len(keydec)):
            b = keydec[i] ^ RIJNDAEL_XOR_007[i % 256]
            b = (b + 0xFF) & 0xFF
            keydec[i] = b ^ 0x41
    elif n_version == 8:
        for i in range(len(keydec)):
            b = keydec[i] ^ RIJNDAEL_XOR_008[i % 256]
            b = (b + 0xFF) & 0xFF
            keydec[i] = b ^ 0x41
    elif n_version == 9:
        for i in range(len(keydec)):
            b = keydec[i] ^ RIJNDAEL_XOR_009[i % 256]
            b = (b + 0xFF) & 0xFF
            keydec[i] = b ^ 0x33
    elif n_version == 10:
        for i in range(len(keydec)):
            b = keydec[i] ^ RIJNDAEL_XOR_010[i % 256]
            b = (b + 0xFF) & 0xFF
            keydec[i] = b ^ 0x33
    return bytes(keydec)


def decrypt_strmem(raw_bytes: bytes, keys: RuntimeKeyring, aes: AesEcbProvider) -> bytes:
    cur = unwrap_envelope_loop(raw_bytes, keys, aes)
    if len(cur) < 4:
        return cur
    n_version = struct.unpack_from("<i", cur, 0)[0]
    body = cur[4:]
    if 1 <= n_version <= 11 and len(body) % 16 == 0:
        if not body:
            return b""
        key = _rijndael_derive_key(n_version, keys)
        dec = aes.decrypt_ecb(key, body)
        return dec.rstrip(b"\x00")
    if n_version == -1:
        return body.translate(COMPBYTE_DECODE_TABLE)
    return cur


def decrypt_rcrypt_data(raw_bytes: bytes, mode: str, keys: RuntimeKeyring, aes: AesEcbProvider) -> bytes:
    cur = unwrap_envelope_loop(raw_bytes, keys, aes)
    if mode == "raw":
        return cur
    if mode in ("item", "skill", "crow", "lev", "mst"):
        if len(cur) <= 132:
            return cur
        ver = struct.unpack_from("<I", cur, 128)[0]
        enc_type = None
        if mode == "item":
            if ver >= 0x0203:
                enc_type = "2021_ITEM_V1"
            elif ver >= 0x0202:
                enc_type = "ITEM_VER_3"
            elif ver >= 0x0201:
                enc_type = "ITEM_VER_2"
            elif ver >= 0x0200:
                enc_type = "ITEM_VER_1"
            elif ver >= 0x0100:
                enc_type = "OLD"
        elif mode == "skill":
            if ver >= 0x0203:
                enc_type = "2021_SKILL_V1"
            elif ver >= 0x0202:
                enc_type = "SKILL_VER_3"
            elif ver >= 0x0201:
                enc_type = "SKILL_VER_2"
            elif ver >= 0x0200:
                enc_type = "SKILL_VER_1"
            elif ver >= 0x0101:
                enc_type = "OLD"
        elif mode == "crow":
            if ver >= 0x0203:
                enc_type = "2021_CROW_V1"
            elif ver >= 0x0202:
                enc_type = "CROW_VER_3"
            elif ver >= 0x0201:
                enc_type = "CROW_VER_2"
            elif ver >= 0x0200:
                enc_type = "CROW_VER_1"
            elif ver >= 0x0102:
                enc_type = "OLD"
        elif mode == "lev":
            if ver >= 0x0203:
                enc_type = "2021_LEVEL_V1"
            elif ver >= 0x0202:
                enc_type = "LEVEL_VER_3"
            elif ver >= 0x0201:
                enc_type = "LEVEL_VER_2"
            elif ver >= 0x0200:
                enc_type = "LEVEL_VER_1"
            elif ver >= 0x0100:
                enc_type = "OLD"
        elif mode == "mst":
            if ver >= 0x0202:
                enc_type = "2021_MAPS_LIST_V1"
            elif ver >= 0x0201:
                enc_type = "MAPS_LIST_VER_2"
            elif ver >= 0x0200:
                enc_type = "MAPS_LIST_VER_1"
            elif ver >= 0x0100:
                enc_type = "OLD"
        if enc_type is None:
            return cur
        return cur[:132] + cur[132:].translate(RCRYPT_DECRYPT_TABLES[enc_type])

    if mode == "ntk":
        if len(cur) <= 134:
            return cur
        w_ver = struct.unpack_from("<H", cur, 132)[0]
        enc_type = None
        if w_ver >= 0x0207:
            enc_type = "2021_NPC_TALK_V1"
        elif w_ver >= 0x0205:
            enc_type = "NPC_TALK_VER_3"
        elif w_ver >= 0x0204:
            enc_type = "NPC_TALK_VER_2"
        elif w_ver >= 0x0200:
            enc_type = "NPC_TALK_VER_1"
        if enc_type is None:
            return cur
        return cur[:134] + cur[134:].translate(RCRYPT_DECRYPT_TABLES[enc_type])

    if mode == "qst":
        if len(cur) <= 132:
            return cur
        return cur[:132] + cur[132:].translate(RCRYPT_DECRYPT_TABLES["OLD"])

    if mode == "mmp":
        if b"MINIMAPNAME" not in cur:
            return bytes((((b - 23) & 0xFF) ^ 19) for b in cur)
        return cur

    if mode == "strmem":
        return decrypt_strmem(cur, keys, aes)

    raise ValueError(f"Unknown decryption mode: {mode}")


# ---------------------------------------------------------------------------
# Binary / Text Helpers
# ---------------------------------------------------------------------------


def clean_tsv_field(s: object) -> str:
    if s is None:
        return ""
    text = str(s)
    text = text.replace("\r\n", "\\n").replace("\r", "\\n").replace("\n", "\\n")
    text = text.replace("\t", " ")
    return text.strip()


def decode_ran_bytes(raw_bytes: bytes) -> str:
    if not raw_bytes:
        return ""
    if b"\x00" in raw_bytes:
        raw_bytes = raw_bytes.split(b"\x00", 1)[0]
    try:
        return raw_bytes.decode("cp874", errors="strict")
    except UnicodeDecodeError:
        try:
            return raw_bytes.decode("cp949", errors="strict")
        except UnicodeDecodeError:
            return raw_bytes.decode("cp874", errors="replace")


def decode_strtable_text(raw_bytes: bytes) -> str:
    """Decode *StrTable.txt lines with cp874 strict first (avoiding cp874->UTF-8 false positives),
    falling back to utf-8 strict for mixed Korean/UTF-8 lines, then cp874 replace."""
    lines_out: list[str] = []
    for raw_ln in raw_bytes.splitlines():
        try:
            lines_out.append(raw_ln.decode("cp874", errors="strict"))
        except UnicodeDecodeError:
            try:
                lines_out.append(raw_ln.decode("utf-8", errors="strict"))
            except UnicodeDecodeError:
                lines_out.append(raw_ln.decode("cp874", errors="replace"))
    return "\n".join(lines_out)


def decode_zip_member_name(zinfo: zipfile.ZipInfo) -> str:
    if (zinfo.flag_bits & 0x800) != 0:
        return zinfo.filename
    try:
        return zinfo.filename.encode("cp437").decode("cp874")
    except Exception:
        return zinfo.filename


def r_u32(b: bytes, o: int) -> tuple[int, int]:
    return struct.unpack_from("<I", b, o)[0], o + 4


def r_i32(b: bytes, o: int) -> tuple[int, int]:
    return struct.unpack_from("<i", b, o)[0], o + 4


def r_u16(b: bytes, o: int) -> tuple[int, int]:
    return struct.unpack_from("<H", b, o)[0], o + 2


def r_f32(b: bytes, o: int) -> tuple[float, int]:
    return struct.unpack_from("<f", b, o)[0], o + 4


def r_str(b: bytes, o: int) -> tuple[str, int]:
    n, o = r_u32(b, o)
    if n > 2_000_000:
        raise ValueError(f"Unreasonable string length {n} at offset {o - 4}")
    return decode_ran_bytes(b[o : o + n]), o + n


# ---------------------------------------------------------------------------
# Archive Staging & Decryption into Ephemeral Temp Dir
# ---------------------------------------------------------------------------


def extract_and_decrypt_archives(
    client_dir: str,
    temp_dir: str,
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
) -> dict[str, dict[str, tuple[str, str]]]:
    data_dir = os.path.join(client_dir, "data")
    rcc_specs = {
        "glogic": os.path.join(data_dir, "glogic", "GLogic.rcc"),
        "npctalk": os.path.join(data_dir, "glogic", "npctalk", "NpcTalk.rcc"),
        "quest": os.path.join(data_dir, "glogic", "quest", "Quest.rcc"),
        "map": os.path.join(data_dir, "map", "Map.rcc"),
        "level": os.path.join(data_dir, "glogic", "level", "Level.rcc"),
    }
    for cat, p in rcc_specs.items():
        if not os.path.isfile(p):
            raise FileNotFoundError(f"Missing required client archive ({cat}): {p}")

    dec_dir = os.path.join(temp_dir, "dec")
    os.makedirs(dec_dir, exist_ok=True)
    extracted_map: dict[str, dict[str, tuple[str, str]]] = {}

    def process_zip(rcc_path: str, category: str, filter_fn, mode_fn) -> None:
        cat_dec = os.path.join(dec_dir, category)
        os.makedirs(cat_dec, exist_ok=True)
        idx = 0
        with zipfile.ZipFile(rcc_path, "r") as zf:
            for zinfo in zf.infolist():
                if zinfo.is_dir():
                    continue
                orig_rel = decode_zip_member_name(zinfo).replace("\\", "/")
                base_name = os.path.basename(orig_rel)
                bn_lc = base_name.lower()
                if not filter_fn(bn_lc):
                    continue
                mode = mode_fn(bn_lc)
                ext = os.path.splitext(base_name)[1].lower()
                safe_name = f"f_{idx:05d}{ext}"
                idx += 1
                out_p = os.path.join(cat_dec, safe_name)
                with zf.open(zinfo, "r") as src:
                    raw_bytes = src.read()
                dec_bytes = decrypt_rcrypt_data(raw_bytes, mode, keys, aes)
                with open(out_p, "wb") as dst:
                    dst.write(dec_bytes)
                extracted_map.setdefault(category, {})[bn_lc] = (base_name, out_p)

    glogic_targets = {
        "item.isf",
        "skill.ssf",
        "crow.mnsf",
        "mapslist.mst",
        "itemstrtable.txt",
        "skillstrtable.txt",
        "crowstrtable.txt",
        "mapslist.ini",
    }

    def glogic_filter(bn: str) -> bool:
        return (
            bn in glogic_targets
            or bn.endswith(".crowsale")
            or bn.endswith(".npcshop")
            or bn.endswith(".npcex")
        )

    def glogic_mode(bn: str) -> str:
        if bn == "item.isf":
            return "item"
        if bn == "skill.ssf":
            return "skill"
        if bn == "crow.mnsf":
            return "crow"
        if bn == "mapslist.mst":
            return "mst"
        return "strmem"

    process_zip(rcc_specs["glogic"], "glogic", glogic_filter, glogic_mode)
    process_zip(rcc_specs["npctalk"], "npctalk", lambda bn: bn.endswith(".ntk"), lambda bn: "ntk")
    process_zip(
        rcc_specs["quest"],
        "quest",
        lambda bn: bn == "quest.lst" or bn.endswith(".qst"),
        lambda bn: "raw" if bn == "quest.lst" else "qst",
    )
    process_zip(rcc_specs["map"], "map", lambda bn: bn.endswith(".mmp"), lambda bn: "mmp")
    process_zip(rcc_specs["level"], "level", lambda bn: bn.endswith(".lev"), lambda bn: "lev")

    return extracted_map


# ---------------------------------------------------------------------------
# Parsers (matching existing Content/RanData/*.tsv schemas verbatim)
# ---------------------------------------------------------------------------


def parse_cver_bin(client_dir: str) -> tuple[int, int, str, int]:
    cver_path = os.path.join(client_dir, "cVer.bin")
    if not os.path.isfile(cver_path):
        raise FileNotFoundError(f"Missing cVer.bin at {cver_path}")
    data = open(cver_path, "rb").read()
    if len(data) < 8:
        raise RuntimeError(f"Invalid cVer.bin size {len(data)} bytes (expected >= 8)")
    patch_ver, game_ver = struct.unpack_from("<II", data, 0)
    sha256 = hashlib.sha256(data).hexdigest()
    return patch_ver, game_ver, sha256, len(data)


def parse_item_isf(path: str):
    d = open(path, "rb").read()
    off = 128
    _ver, off = r_u32(d, off)
    num, off = r_u32(d, off)
    items: dict[tuple[int, int], dict] = {}
    rows: list[list[str]] = []
    icon_rows_map: dict[tuple[int, int], tuple[str, int, int, int]] = {}
    isf_names: dict[tuple[int, int], str] = {}

    grindable_suits = {0, 1, 2, 3, 4, 5, 11, 19}

    for _ in range(num):
        _iver, off = r_u32(d, off)
        blks: dict[int, tuple[int, bytes]] = {}
        while True:
            bid, off = r_u32(d, off)
            if bid == 0xEDEDEDED:
                break
            sub_v, off = r_u32(d, off)
            bsz, off = r_u32(d, off)
            blks[bid] = (sub_v, d[off : off + bsz])
            off += bsz

        b1v, b1 = blks[1]
        p = 0
        nid, p = r_u32(b1, p)
        mid, sid = nid & 0xFFFF, (nid >> 16) & 0xFFFF
        _gid, p = r_u32(b1, p)
        em_level, p = r_u32(b1, p)
        em_item_type, p = r_u32(b1, p)
        str_name, p = r_str(b1, p)
        _f_exp_mult, p = r_f32(b1, p)
        _w_grade_atk, p = r_u16(b1, p)
        _w_grade_def, p = r_u16(b1, p)
        dw_flags, p = r_u32(b1, p)
        dw_buy_price, p = r_u32(b1, p)
        dw_sell_price, p = r_u32(b1, p)
        p += 8
        p += 10
        dw_req_char_class, p = r_u32(b1, p)
        _dw_req_school, p = r_u32(b1, p)
        w_pow, w_str, w_spi, w_dex, w_int, w_sta = struct.unpack_from("<6H", b1, p)
        p += 12
        w_req_level_dw, p = r_u16(b1, p)

        # Extract icon coords & inventory dds filename for ItemIcons.tsv
        p_icon = p
        p_icon += 6   # wReqLevelUP(2), wReqPA(2), wReqSA(2)
        p_icon += 12  # emReqBright(4), dwCoolTime(4), emCoolType(4)
        if b1v < 0x0122 or b1v >= 0x0200:
            p_icon += 4  # wInvenSizeX(2), wInvenSizeY(2)
        icon_nid, p_icon = r_u32(b1, p_icon)
        icon_x = icon_nid & 0xFFFF
        icon_y = (icon_nid >> 16) & 0xFFFF
        _field_file, p_icon = r_str(b1, p_icon)
        inven_file, p_icon = r_str(b1, p_icon)
        inven_dds = os.path.basename(inven_file.strip())
        if inven_dds:
            icon_rows_map[(mid, sid)] = (inven_dds, icon_x, icon_y, em_item_type)

        clean_isf_name = clean_tsv_field(str_name)
        if clean_isf_name and not re.match(r"^IN_\d+_\d+$", clean_isf_name):
            isf_names[(mid, sid)] = clean_isf_name

        suit_type = 0
        atk_low = atk_high = defense = 0
        rf = ri = re_ = rp = rs = 0
        if 2 in blks:
            _, b2 = blks[2]
            suit_type = struct.unpack_from("<I", b2, 0)[0]
            atk_low, atk_high = struct.unpack_from("<HH", b2, 12)
            defense = struct.unpack_from("<h", b2, 16)[0]
            rf, ri, re_, rp, rs = struct.unpack_from("<5h", b2, 22)

        max_pile = 1
        if 3 in blks:
            _, b3 = blks[3]
            b_instance = struct.unpack_from("<i", b3, 4)[0]
            w_pile_num = struct.unpack_from("<H", b3, 20)[0]
            if b_instance and w_pile_num > 0:
                max_pile = w_pile_num
            elif w_pile_num > 1:
                max_pile = w_pile_num

        sb_mid = -1
        sb_sid = -1
        if 4 in blks and em_item_type == 3:
            _, b4 = blks[4]
            m_id, s_id = struct.unpack_from("<HH", b4, 0)
            if m_id != 0xFFFF and s_id != 0xFFFF:
                sb_mid, sb_sid = m_id, s_id

        box_items = []
        if 7 in blks and em_item_type == 12:
            _, b7 = blks[7]
            for slot_i in range(20):
                amt, bm, bs = struct.unpack_from("<IHH", b7, slot_i * 8)
                if bm != 0xFFFF and bs != 0xFFFF and amt > 0:
                    box_items.append(f"{bm},{bs}:{amt}")

        flags_mask = 0
        if dw_flags & 0x01:
            flags_mask |= 0x01
        if dw_flags & 0x02:
            flags_mask |= 0x02
        if dw_flags & 0x04:
            flags_mask |= 0x04
        if dw_flags & 0x10:
            flags_mask |= 0x08
        if em_item_type == 0 and (dw_flags & 0x10) == 0 and suit_type in grindable_suits:
            flags_mask |= 0x10

        req_class_signed = struct.unpack("<i", struct.pack("<I", dw_req_char_class))[0]
        turn_num = 1
        weight = 0

        items[(mid, sid)] = {
            "buy_price": dw_buy_price,
            "sell_price": dw_sell_price,
            "item_type": em_item_type,
            "suit_type": suit_type,
        }
        rows.append([
            str(mid),
            str(sid),
            str(em_item_type),
            str(suit_type),
            str(em_level),
            str(req_class_signed),
            str(w_req_level_dw),
            str(w_pow),
            str(w_dex),
            str(w_int),
            str(w_str),
            str(w_spi),
            str(w_sta),
            str(atk_low),
            str(atk_high),
            str(defense),
            str(rf),
            str(ri),
            str(re_),
            str(rp),
            str(rs),
            str(dw_buy_price),
            str(dw_sell_price),
            str(turn_num),
            str(max_pile),
            str(weight),
            str(flags_mask),
            str(sb_mid),
            str(sb_sid),
            "|".join(box_items),
        ])
    if off != len(d):
        raise RuntimeError(f"item.isf parse did not reach EOF: {off} != {len(d)}")
    return items, rows, icon_rows_map, isf_names


def parse_skill_ssf(path: str):
    d = open(path, "rb").read()
    off = 128
    _ver, off = r_u32(d, off)
    num, off = r_u32(d, off)
    rows: list[list[str]] = []
    icon_rows_map: dict[tuple[int, int], tuple[str, int, int]] = {}

    for _ in range(num):
        _sver, off = r_u32(d, off)
        mid = sid = 0
        dw_max_level = 9
        dw_grade = 0
        em_apply = em_role = em_action = 0
        w_tar_range = 0
        em_impact_side = em_impact_tar = em_impact_realm = 0
        apply_range = 0
        use_sp = use_mp = use_hp = 0
        cooldown = duration = basic_lv0 = basic_lvmax = 0.0
        learn_lv = learn_skp = 0
        learn_req_mid = learn_req_sid = -1
        learn_req_sklv = 0
        req_pow = req_dex = req_int = req_str = req_spi = req_stm = 0
        icon_main = icon_sub = 0
        icon_file = ""
        desc = ""

        while True:
            bid, off = r_u32(d, off)
            if bid == 0xEDEDEDED:
                break
            _bver, off = r_u32(d, off)
            bsz, off = r_u32(d, off)
            if bid == 1:
                (
                    nid,
                    dw_max_level,
                    dw_grade,
                    em_apply,
                    em_role,
                    em_action,
                    w_tar_range,
                    em_impact_side,
                    em_impact_tar,
                    em_impact_realm,
                ) = struct.unpack_from("<I36xIIIIIH2xIII", d, off)
                mid, sid = nid & 0xFFFF, (nid >> 16) & 0xFFFF
                off += bsz
            elif bid == 2:
                p = off + 12
                lvl_data = []
                for _lv in range(9):
                    f_delay, f_life = struct.unpack_from("<ff", d, p)
                    w_apply_range = struct.unpack_from("<H", d, p + 8)[0]
                    f_basic_var = struct.unpack_from("<f", d, p + 20)[0]
                    w_use_hp, w_use_mp, w_use_sp = struct.unpack_from("<HHH", d, p + 32)
                    lvl_data.append((f_delay, f_life, w_apply_range, f_basic_var, w_use_hp, w_use_mp, w_use_sp))
                    p += 52
                max_idx = min(max(dw_max_level, 1), 9) - 1
                cooldown, duration, apply_range, basic_lv0, use_hp, use_mp, use_sp = lvl_data[0]
                basic_lvmax = lvl_data[max_idx][3]
                p += 4 + 9 * 12
                imp_n, p = r_u32(d, p)
                p += imp_n * 76
                spec_n, p = r_u32(d, p)
                p += spec_n * (4 + 9 * 28)
                p += 4
                off = p
            elif bid == 3:
                p = off
                req_nid = struct.unpack_from("<I", d, p + 8)[0]
                rm, rs = req_nid & 0xFFFF, (req_nid >> 16) & 0xFFFF
                if rm != 0xFFFF and rs != 0xFFFF:
                    learn_req_mid, learn_req_sid = rm, rs
                learn_lv = struct.unpack_from("<I", d, p + 12)[0]
                req_pow, req_str, req_spi, req_dex, req_int, req_stm = struct.unpack_from("<6H", d, p + 16)
                learn_skp, learn_req_sklv = struct.unpack_from("<II", d, p + 28)
                off += bsz
            elif bid == 4:
                p = off + 8
                icon_nid = struct.unpack_from("<I", d, p)[0]
                icon_main, icon_sub = icon_nid & 0xFFFF, (icon_nid >> 16) & 0xFFFF
                p += 4
                icon_file, p = r_str(d, p)
                desc, p = r_str(d, p)
                p += 16
                _, p = r_str(d, p)
                for _z in range(3):
                    p += 8
                    for _e in range(9):
                        _, p = r_str(d, p)
                p += 1
                for _e in range(9):
                    _, p = r_str(d, p)
                for _z in range(3):
                    p += 8
                    for _e in range(9):
                        _, p = r_str(d, p)
                for _z in range(3):
                    p += 4
                    for _e in range(9):
                        _, p = r_str(d, p)
                p += 16
                off = p
            elif bid == 5:
                p = off + 4
                _, p = r_str(d, p)
                p += 4
                for _ in range(16):
                    _, p = r_str(d, p)
                p += 9 * 23
                off = p
            else:
                raise ValueError(f"Unknown skill block id {bid}")

        icon_dds = os.path.basename(icon_file.strip())
        if icon_dds:
            icon_rows_map[(mid, sid)] = (icon_dds, icon_main, icon_sub)

        skill_class_idx = mid
        rows.append([
            str(mid),
            str(sid),
            str(skill_class_idx),
            str(em_role),
            str(dw_grade),
            str(dw_max_level),
            str(em_action),
            str(em_impact_tar),
            str(w_tar_range),
            str(apply_range),
            str(em_impact_side),
            str(learn_lv),
            str(learn_skp),
            str(learn_req_mid),
            str(learn_req_sid),
            str(learn_req_sklv),
            str(req_pow),
            str(req_dex),
            str(req_int),
            str(req_str),
            str(req_spi),
            str(req_stm),
            str(use_sp),
            str(use_mp),
            str(use_hp),
            f"{cooldown:.3f}".rstrip("0").rstrip(".") if cooldown else "0",
            f"{duration:.3f}".rstrip("0").rstrip(".") if duration else "0",
            f"{basic_lv0:.3f}".rstrip("0").rstrip(".") if basic_lv0 else "0",
            f"{basic_lvmax:.3f}".rstrip("0").rstrip(".") if basic_lvmax else "0",
            str(icon_main),
            str(icon_sub),
            clean_tsv_field(desc),
        ])
    if off != len(d):
        raise RuntimeError(f"skill.ssf parse did not reach EOF: {off} != {len(d)}")
    return rows, icon_rows_map


def parse_crow_mnsf(path: str, crow_names_merged: dict[tuple[int, int], str]):
    d = open(path, "rb").read()
    off = 128
    _ver, off = r_u32(d, off)
    _cver, off = r_u32(d, off)
    num, off = r_u32(d, off)
    crows: dict[tuple[int, int], dict] = {}
    mnsf_names: dict[tuple[int, int], str] = {}

    for _ in range(num):
        _cv, off = r_u32(d, off)
        cm = cs = 0
        em_crow = 2
        w_level = 1
        dw_hp = 0
        sz_name = ""
        talk_file = ""
        sale_files = ["", "", ""]
        shop_file = ""
        exchange_file = ""

        while True:
            bid, off = r_u32(d, off)
            if bid == 0xEDEDEDED:
                break
            _dver, off = r_u32(d, off)
            dsz, off = r_u32(d, off)
            if bid == 1:
                nid, em_crow = struct.unpack_from("<II", d, off)
                cm, cs = nid & 0xFFFF, (nid >> 16) & 0xFFFF
                sz_name = decode_ran_bytes(d[off + 16 : off + 49])
                w_level = struct.unpack_from("<H", d, off + 50)[0]
                dw_hp = struct.unpack_from("<I", d, off + 52)[0]
                off += dsz
            elif bid == 2:
                p = off + 26
                _, p = r_str(d, p)
                talk_file, p = r_str(d, p)
                p += 4
                for _e in range(3):
                    _, p = r_str(d, p)
                for si in range(3):
                    sf, p = r_str(d, p)
                    sale_files[si] = sf.strip()
                shop_file, p = r_str(d, p)
                p += 20
                pnum, p = r_u32(d, p)
                p += pnum * 12
                exchange_file, p = r_str(d, p)
                _, p = r_str(d, p)
                _, p = r_str(d, p)
                off += dsz
            elif bid == 3:
                off += 12
                for _s in range(12):
                    _, off = r_str(d, off)
                off += 6
            elif bid in (4, 5):
                off += dsz
            elif bid == 6:
                off += 12
                for _s in range(4):
                    _, off = r_str(d, off)
            else:
                raise ValueError(f"Unknown crow block id {bid}")

        clean_mnsf_name = clean_tsv_field(sz_name)
        if clean_mnsf_name and not re.match(r"^CN_\d+_\d+$", clean_mnsf_name):
            mnsf_names[(cm, cs)] = clean_mnsf_name
        disp_name = crow_names_merged.get((cm, cs)) or sz_name
        crows[(cm, cs)] = {
            "em_crow": em_crow,
            "level": w_level,
            "hp": dw_hp,
            "name": disp_name,
            "talk_file": os.path.basename(talk_file.strip()),
            "sale_files": [os.path.basename(x) for x in sale_files if x.strip()],
            "shop_file": os.path.basename(shop_file.strip()),
            "exchange_file": os.path.basename(exchange_file.strip()),
        }
    if off != len(d):
        raise RuntimeError(f"crow.mnsf parse did not reach EOF: {off} != {len(d)}")
    return crows, mnsf_names


def parse_ntk_files(ntk_map: dict[str, tuple[str, str]]):
    bool_cnt_map = {
        0x0013: 16,
        0x0202: 20,
        0x0203: 21,
        0x0204: 22,
        0x0205: 22,
        0x0206: 23,
        0x0207: 23,
        0x0208: 24,
        0x0209: 25,
        0x0210: 28,
    }
    flag_map_0013 = [0, 1, 2, 3, 4, 6, 7, 8, 11, 12, 13, 14, 15, 16, 17, 18]

    def parse_cond(b: bytes, o: int) -> int:
        wv, o = r_u16(b, o)
        if wv in (0x0007, 0x0008):
            o += 56
            for idx in range(5):
                cnt, o = r_i32(b, o)
                o += cnt * (8 if idx == 2 else 4)
            return o
        if wv in (0x0009, 0x0010, 0x0011, 0x0012):
            o += 57
            for idx in range(5):
                cnt, o = r_i32(b, o)
                o += cnt * (4 if idx in (0, 3, 4) else 8)
            if wv >= 0x0010:
                cnt, o = r_i32(b, o)
                o += cnt * 8
            if wv >= 0x0011:
                o += 4
            if wv >= 0x0012:
                o += 4
            return o
        raise ValueError(f"Unsupported SNpcTalkCondition ver {hex(wv)}")

    def fmt_items(pairs) -> str:
        out = []
        for dw_id, num in pairs:
            if dw_id != 0xFFFFFFFF:
                m, s = dw_id & 0xFFFF, (dw_id >> 16) & 0xFFFF
                out.append(f"{m},{s}:{num}")
        return "|".join(out)

    rows: list[list[str]] = []
    quest_start_talk_files: dict[int, set[str]] = {}

    for lc_name, (orig_name, fp) in sorted(ntk_map.items()):
        b = open(fp, "rb").read()
        off = 132
        wv, off = r_u16(b, off)
        if wv not in bool_cnt_map:
            raise ValueError(f"Unsupported CNpcDialogueSet ver {hex(wv)} in {orig_name}")
        bcnt = bool_cnt_map[wv]
        flags_mask = 0
        for fi in range(bcnt):
            if b[off + fi]:
                bit = flag_map_0013[fi] if wv == 0x0013 else fi
                flags_mask |= 1 << bit
        off += bcnt

        dcnt, off = r_i32(b, off)
        dialogues = {}
        for _d in range(dcnt):
            _dv, off = r_u16(b, off)
            dnid, off = r_u32(b, off)
            csz, off = r_u32(b, off)
            cases = []
            for _c in range(csz):
                cv, off = r_u16(b, off)
                if cv == 2:
                    ex, off = r_i32(b, off)
                    if ex:
                        off = parse_cond(b, off)
                    basic_talk, off = r_str(b, off)
                elif cv == 3:
                    basic_talk, off = r_str(b, off)
                    ex, off = r_i32(b, off)
                    if ex:
                        off = parse_cond(b, off)
                else:
                    raise ValueError(f"Unsupported CNpcDialogueCase ver {hex(cv)} in {orig_name}")

                talks = {}
                ex, off = r_i32(b, off)
                if ex:
                    _tv, off = r_u16(b, off)
                    tcnt, off = r_i32(b, off)
                    for _t in range(tcnt):
                        tkv, off = r_u16(b, off)
                        ans_id, off = r_u32(b, off)
                        ans_text, off = r_str(b, off)
                        act_type, off = r_i32(b, off)
                        act_no, off = r_u32(b, off)

                        need_items = []
                        res_items = []
                        qstart_ids = []
                        rand_pages = []
                        if tkv == 0x0007:
                            for _ni in range(5):
                                dw_id, off = r_u32(b, off)
                                need_items.append((dw_id, 1))
                            for _qi in range(5):
                                qid, off = r_u32(b, off)
                                if qid != 0xFFFFFFFF:
                                    qstart_ids.append(qid)
                            for _rp in range(5):
                                rpid, off = r_u32(b, off)
                                if rpid != 0xFFFFFFFF:
                                    rand_pages.append(rpid)
                            _rand_time, off = r_u32(b, off)
                            param1, off = r_u32(b, off)
                            param2, off = r_u32(b, off)
                            if param2 != 0xFFFFFFFF:
                                res_items.append((param2, 1))
                            bus_file, off = r_str(b, off)
                        else:
                            param1, off = r_u32(b, off)
                            param2, off = r_u32(b, off)
                            if tkv in (0x0200, 0x0201):
                                for _ni in range(5):
                                    dw_id, w_num = struct.unpack_from("<IH", b, off)
                                    need_items.append((dw_id, w_num))
                                    off += 8
                                for _ri in range(5):
                                    dw_id, w_num = struct.unpack_from("<IH", b, off)
                                    res_items.append((dw_id, w_num))
                                    off += 8
                            elif tkv == 0x0009:
                                n1, off = r_u32(b, off)
                                for _ni in range(n1):
                                    dw_id, w_num = struct.unpack_from("<IH", b, off)
                                    need_items.append((dw_id, w_num))
                                    off += 8
                                n2, off = r_u32(b, off)
                                for _ri in range(n2):
                                    dw_id, w_num = struct.unpack_from("<IH", b, off)
                                    res_items.append((dw_id, w_num))
                                    off += 8
                            elif tkv == 0x0008:
                                for _ni in range(5):
                                    dw_id, off = r_u32(b, off)
                                    need_items.append((dw_id, 1))
                                if param2 != 0xFFFFFFFF:
                                    res_items.append((param2, 1))
                            else:
                                raise ValueError(f"Unsupported SNpcTalk ver {hex(tkv)} in {orig_name}")

                            for _qi in range(5):
                                qid, off = r_u32(b, off)
                                if qid != 0xFFFFFFFF:
                                    qstart_ids.append(qid)
                            for _rp in range(5):
                                rpid, off = r_u32(b, off)
                                if rpid != 0xFFFFFFFF:
                                    rand_pages.append(rpid)
                            _rand_time, off = r_u32(b, off)
                            bus_file, off = r_str(b, off)
                            if tkv == 0x0009:
                                off += 4
                        ex2, off = r_i32(b, off)
                        if ex2:
                            off = parse_cond(b, off)
                        if tkv >= 0x0201:
                            off += 4

                        for qid in qstart_ids:
                            quest_start_talk_files.setdefault(qid, set()).add(lc_name)
                        if act_type == 3 and param1 != 0xFFFFFFFF:
                            quest_start_talk_files.setdefault(param1, set()).add(lc_name)

                        qstep_id = -1
                        if act_type == 4 and param1 != 0xFFFFFFFF:
                            qstep_id = param1

                        talks[ans_id] = {
                            "ans_id": ans_id,
                            "ans_text": ans_text,
                            "act_type": act_type,
                            "act_no": act_no,
                            "param1": struct.unpack("<i", struct.pack("<I", param1))[0],
                            "param2": struct.unpack("<i", struct.pack("<I", param2))[0],
                            "bus_file": os.path.basename(bus_file.strip()),
                            "need_items": fmt_items(need_items),
                            "res_items": fmt_items(res_items),
                            "qstart_ids": "|".join(str(x) for x in qstart_ids),
                            "qstep_id": qstep_id,
                            "rand_pages": "|".join(str(x) for x in rand_pages),
                        }
                cases.append((basic_talk, talks))
            dialogues[dnid] = cases

        if off != len(b):
            raise RuntimeError(f"ntk parse {orig_name} did not reach EOF: {off} != {len(b)}")

        glob_id = 0
        for dnid in sorted(dialogues.keys()):
            cases = dialogues[dnid]
            emitted_any_row_for_dlg = False
            for basic_talk, talks in cases:
                for ans_id in sorted(talks.keys()):
                    t = talks[ans_id]
                    rows.append([
                        lc_name,
                        str(flags_mask),
                        str(dnid),
                        clean_tsv_field(basic_talk),
                        str(ans_id),
                        str(glob_id),
                        str(t["act_type"]),
                        str(t["act_no"]),
                        str(t["param1"]),
                        str(t["param2"]),
                        clean_tsv_field(t["bus_file"]),
                        t["need_items"],
                        t["res_items"],
                        t["qstart_ids"],
                        str(t["qstep_id"]),
                        t["rand_pages"],
                        clean_tsv_field(t["ans_text"]),
                    ])
                    glob_id += 1
                    emitted_any_row_for_dlg = True
            if not emitted_any_row_for_dlg and cases:
                basic_talk = cases[0][0]
                rows.append([
                    lc_name,
                    str(flags_mask),
                    str(dnid),
                    clean_tsv_field(basic_talk),
                    "0",
                    "-1",
                    "0",
                    "0",
                    "-1",
                    "-1",
                    "",
                    "",
                    "",
                    "",
                    "-1",
                    "",
                    "",
                ])
    return rows, quest_start_talk_files


def parse_crowsale_files(glogic_map: dict[str, tuple[str, str]], items_by_id: dict) -> list[list[str]]:
    rows: list[list[str]] = []
    for lc_name, (_orig_name, fp) in sorted(glogic_map.items()):
        if not lc_name.endswith(".crowsale"):
            continue
        text = open(fp, "r", encoding="cp874", errors="replace").read()
        tab_name = ""
        for raw_ln in text.splitlines():
            ln = raw_ln.split("//", 1)[0].strip()
            if not ln:
                continue
            if ln.startswith("szSaleType"):
                parts = ln.split(None, 1)
                if len(parts) == 2:
                    tab_name = parts[1].strip()
            elif ln.startswith("cInventory"):
                nums = [int(x) for x in re.findall(r"-?\d+", ln)]
                if len(nums) >= 12:
                    pos_x, pos_y = nums[0], nums[1]
                    mid, sid, turn = nums[2], nums[3], nums[4]
                    cdmg, cdef = nums[5], nums[6]
                    rf, ri, re_, rp, rs = nums[7], nums[8], nums[9], nums[10], nums[11]
                    npc_sell = nums[12] if len(nums) >= 13 else 0
                elif len(nums) >= 10:
                    pos_x, pos_y = 0, 0
                    mid, sid, turn = nums[0], nums[1], nums[2]
                    cdmg, cdef = nums[3], nums[4]
                    rf, ri, re_, rp, rs = nums[5], nums[6], nums[7], nums[8], nums[9]
                    npc_sell = nums[10] if len(nums) >= 11 else 0
                else:
                    continue
                price = items_by_id.get((mid, sid), {}).get("buy_price", 0)
                rows.append([
                    "-1",
                    "-1",
                    "CROWSALE",
                    lc_name,
                    "0",
                    clean_tsv_field(tab_name),
                    str(pos_x),
                    str(pos_y),
                    str(mid),
                    str(sid),
                    str(max(turn, 1)),
                    str(cdmg),
                    str(cdef),
                    str(rf),
                    str(ri),
                    str(re_),
                    str(rp),
                    str(rs),
                    str(npc_sell),
                    str(price),
                    "",
                    "0",
                ])
    return rows


def parse_npcshop_files(glogic_map: dict[str, tuple[str, str]], items_by_id: dict) -> list[list[str]]:
    rows: list[list[str]] = []
    for lc_name, (_orig_name, fp) in sorted(glogic_map.items()):
        if not lc_name.endswith(".npcshop"):
            continue
        text = open(fp, "r", encoding="cp874", errors="replace").read()
        shop_types: dict[int, str] = {}
        shop_option = 0
        for raw_ln in text.splitlines():
            ln = raw_ln.split(";", 1)[0].strip()
            if not ln:
                continue
            if ln.startswith("SHOP_OPTION") and "=" in ln:
                rhs = ln.split("=", 1)[1].strip()
                try:
                    shop_option = int(rhs)
                except ValueError:
                    pass
            elif ln.startswith("SHOP_TYPE") and "=" in ln:
                rhs = ln.split("=", 1)[1].strip()
                if "," in rhs:
                    tid_s, tname = rhs.split(",", 1)
                    try:
                        shop_types[int(tid_s.strip())] = tname.strip()
                    except ValueError:
                        pass
            elif ln.startswith("SHOP_ITEM") and "=" in ln:
                rhs = ln.split("=", 1)[1].strip()
                nums = [int(x) for x in re.findall(r"-?\d+", rhs)]
                if len(nums) >= 10:
                    wtype, mid, sid = nums[0], nums[1], nums[2]
                    cdmg, cdef = nums[3], nums[4]
                    rf, ri, re_, rp, rs = nums[5], nums[6], nums[7], nums[8], nums[9]
                    cat_name = shop_types.get(wtype, f"Tab {wtype}")
                    price = items_by_id.get((mid, sid), {}).get("buy_price", 0)
                    rows.append([
                        "-1",
                        "-1",
                        "NPCSHOP",
                        lc_name,
                        str(wtype),
                        clean_tsv_field(cat_name),
                        "0",
                        "0",
                        str(mid),
                        str(sid),
                        "1",
                        str(cdmg),
                        str(cdef),
                        str(rf),
                        str(ri),
                        str(re_),
                        str(rp),
                        str(rs),
                        "0",
                        str(price),
                        "",
                        str(shop_option),
                    ])
    return rows


def parse_npcex_files(glogic_map: dict[str, tuple[str, str]], items_by_id: dict) -> list[list[str]]:
    rows: list[list[str]] = []
    for lc_name, (_orig_name, fp) in sorted(glogic_map.items()):
        if not lc_name.endswith(".npcex"):
            continue
        text = open(fp, "r", encoding="cp874", errors="replace").read()
        for raw_ln in text.splitlines():
            ln = raw_ln.split(";", 1)[0].strip()
            if not ln:
                continue
            if ln.startswith("NPC_EXCHANGE_ITEM") and "=" in ln:
                rhs = ln.split("=", 1)[1].strip()
                nums = [int(x) for x in re.findall(r"-?\d+", rhs)]
                if len(nums) >= 27:
                    trade_id = nums[0]
                    res_m, res_s, res_n = nums[1], nums[2], max(nums[3], 1)
                    cdmg, cdef = nums[4], nums[5]
                    rf, ri, re_, rp, rs = nums[6], nums[7], nums[8], nums[9], nums[10]
                    reqs = []
                    for r_i in range(5):
                        rm, rs_, rn = nums[12 + r_i * 3], nums[13 + r_i * 3], nums[14 + r_i * 3]
                        if rm != 65535 and rs_ != 65535 and rn > 0:
                            reqs.append(f"{rm},{rs_}:{rn}")
                    price = items_by_id.get((res_m, res_s), {}).get("buy_price", 0)
                    rows.append([
                        "-1",
                        "-1",
                        "EXCHANGE",
                        lc_name,
                        str(trade_id),
                        "",
                        "0",
                        "0",
                        str(res_m),
                        str(res_s),
                        str(res_n),
                        str(cdmg),
                        str(cdef),
                        str(rf),
                        str(ri),
                        str(re_),
                        str(rp),
                        str(rs),
                        "0",
                        str(price),
                        "|".join(reqs),
                        "0",
                    ])
    return rows


def build_crow_meta_rows(crows: dict) -> tuple[list[list[str]], dict[str, list[tuple[int, int]]]]:
    rows: list[list[str]] = []
    talk_to_crows: dict[str, list[tuple[int, int]]] = {}
    for (cm, cs), info in sorted(crows.items()):
        files = []
        if info["talk_file"]:
            tf_lc = info["talk_file"].lower()
            files.append(tf_lc)
            talk_to_crows.setdefault(tf_lc, []).append((cm, cs))
        for sf in info["sale_files"]:
            files.append(sf.lower())
        if info["shop_file"]:
            files.append(info["shop_file"].lower())
        if info["exchange_file"]:
            files.append(info["exchange_file"].lower())
        if files:
            rows.append([
                str(cm),
                str(cs),
                "CROW_META",
                "|".join(files),
                "0",
                clean_tsv_field(info["name"]),
                "0",
                "0",
                "0",
                "0",
                "0",
                "0",
                "0",
                "0",
                "0",
                "0",
                "0",
                "0",
                "0",
                "0",
                "",
                "0",
            ])
    return rows, talk_to_crows


def parse_mapslist_mst(path: str) -> dict[tuple[int, int], dict]:
    ml = open(path, "rb").read()
    off = 128
    _mver, off = r_u32(ml, off)
    mnum, off = r_u32(ml, off)
    maps: dict[tuple[int, int], dict] = {}
    for _ in range(mnum):
        _nv, off = r_u32(ml, off)
        b_used = ml[off]
        off += 1
        str_file, off = r_str(ml, off)
        mid, sid, _fsid = struct.unpack_from("<HHI", ml, off)
        off += 8
        off += 11
        mname, off = r_str(ml, off)
        bgm, off = r_str(ml, off)
        _limg, off = r_str(ml, off)
        off += 35
        maps[(mid, sid)] = {
            "lev_file": os.path.basename(str_file.strip()),
            "map_name": mname.strip(),
            "bgm_name": bgm.strip(),
            "used": b_used,
        }
    if off != len(ml):
        raise RuntimeError(f"mapslist.mst parse did not reach EOF: {off} != {len(ml)}")
    return maps


def parse_mmp_file(path: str):
    text = open(path, "r", encoding="cp874", errors="replace").read()
    tex = ""
    sx = stx = sy = sty = 0
    tw = th = 0.0
    pl = pt = pw = ph = 0.0
    for raw_ln in text.splitlines():
        ln = raw_ln.replace(",", " ").strip()
        if not ln or ln.startswith("//") or ln.startswith(";"):
            continue
        toks = ln.split()
        key = toks[0].upper()
        if key == "MINIMAPNAME" and len(toks) >= 2:
            tex = os.path.basename(toks[1].strip())
        elif key == "MAPSIZE_X" and len(toks) >= 3:
            sx, stx = int(float(toks[1])), int(float(toks[2]))
        elif key == "MAPSIZE_Y" and len(toks) >= 3:
            sy, sty = int(float(toks[1])), int(float(toks[2]))
        elif key == "TEXTURE_SIZE" and len(toks) >= 3:
            tw, th = float(toks[1]), float(toks[2])
        elif key == "TEXTURE_POS" and len(toks) >= 5:
            pl, pt, pw, ph = float(toks[1]), float(toks[2]), float(toks[3]), float(toks[4])
    if not tex or sx <= 0 or sy <= 0 or tw <= 0 or th <= 0:
        return None
    return (tex, sx, stx, sy, sty, tw, th, pl, pt, pw, ph)


def resolve_lev_wld_stem(lev_path: str, fallback_lev_file: str) -> str:
    """Resolve WldStem from SLEVEL_HEAD block in .lev (fallback to .lev stem)."""
    try:
        b = open(lev_path, "rb").read()
        o = 128
        _lv, o = r_u32(b, o)
        hv, o = r_u32(b, o)
        _hsz, o = r_u32(b, o)
        if hv == 0x0101:
            wld_file, _ = r_str(b, o)
        else:
            _map_name, o2 = r_str(b, o)
            wld_file, _ = r_str(b, o2)
        stem = os.path.splitext(os.path.basename(wld_file.strip()))[0]
        if stem:
            return stem
    except Exception:
        pass
    return os.path.splitext(os.path.basename(fallback_lev_file))[0]


def build_map_registry_and_parse_spawns(
    existing_mr_path: str,
    mapslist: dict[tuple[int, int], dict],
    map_dec_map: dict[str, tuple[str, str]],
    level_dec_map: dict[str, tuple[str, str]],
    crows: dict,
):
    if not os.path.isfile(existing_mr_path):
        raise FileNotFoundError(f"Missing existing MapRegistry.tsv at {existing_mr_path}")

    with open(existing_mr_path, "r", encoding="utf-8") as f:
        lines = [ln.rstrip("\r\n") for ln in f if ln.strip()]

    header = [
        "MainID", "SubID", "WldStem", "DisplayName", "BgmName",
        "MinimapTex", "MapSizeX", "MapStartX", "MapSizeY", "MapStartY",
        "TexW", "TexH", "PosL", "PosT", "PosW", "PosH",
    ]
    map_rows: list[list[str]] = []
    seen_map_keys: set[tuple[int, int]] = set()
    lev_processed: set[tuple[str, str]] = set()
    spawn_rows: list[list[str]] = []
    crow_to_maps: dict[tuple[int, int], list[tuple[int, int]]] = {}

    def process_map_row(mid: int, sid: int, base_cols: list[str]) -> None:
        wld_stem = base_cols[2].strip()
        wld_lc = wld_stem.lower()
        ml_info = mapslist.get((mid, sid))
        lev_stem = os.path.splitext(ml_info["lev_file"])[0].lower() if ml_info else ""
        mmp_entry = map_dec_map.get(lev_stem + ".mmp") or map_dec_map.get(wld_lc + ".mmp")
        axis = parse_mmp_file(mmp_entry[1]) if mmp_entry else None
        if axis:
            tex, sx, stx, sy, sty, tw, th, pl, pt, pw, ph = axis
            appended = [
                clean_tsv_field(tex),
                str(sx),
                str(stx),
                str(sy),
                str(sty),
                f"{tw:g}",
                f"{th:g}",
                f"{pl:g}",
                f"{pt:g}",
                f"{pw:g}",
                f"{ph:g}",
            ]
        else:
            appended = ["", "0", "0", "0", "0", "0", "0", "0", "0", "0", "0"]
        map_rows.append(base_cols + appended)

        if ml_info:
            lev_key = ml_info["lev_file"].lower()
            if (wld_lc, lev_key) not in lev_processed and lev_key in level_dec_map:
                lev_processed.add((wld_lc, lev_key))
                _, lev_path = level_dec_map[lev_key]
                b = open(lev_path, "rb").read()
                o = 128
                lv, o = r_u32(b, o)
                _hv, o = r_u32(b, o)
                hsz, o = r_u32(b, o)
                o += hsz
                _rv, o = r_u32(b, o)
                rsz, o = r_u32(b, o)
                o += rsz
                if lv == 0x103:
                    for _ in range(2):
                        _, o = r_u32(b, o)
                        bsz, o = r_u32(b, o)
                        o += bsz
                    gsz, o = r_u32(b, o)
                    o += gsz
                _mob_bsz, o = r_u32(b, o)
                _mv, o = r_u32(b, o)
                _msz, o = r_u32(b, o)
                b_exist = struct.unpack_from("<i", b, o)[0]
                o += 4
                seen_spawns = set()
                while b_exist:
                    sv, o = r_u32(b, o)
                    ssz, o = r_u32(b, o)
                    end = o + ssz
                    is_leader = 0
                    if sv == 0x102:
                        cm, cs = struct.unpack_from("<HH", b, o + 65)
                        regen = struct.unpack_from("<f", b, o + 69)[0]
                        rx, ry, rz = struct.unpack_from("<fff", b, o + 73)
                    else:
                        cm, cs = struct.unpack_from("<HH", b, o)
                        regen = struct.unpack_from("<f", b, o + 76)[0]
                        rx, ry, rz = struct.unpack_from("<fff", b, o + 88)
                        p = o + 124
                        ex, p = r_u32(b, p)
                        while ex:
                            _, p = r_u32(b, p)
                            dsz2, p = r_u32(b, p)
                            p += dsz2
                            ex, p = r_u32(b, p)
                        if sv == 0x107:
                            p += 4
                        is_leader = 1 if struct.unpack_from("<i", b, p)[0] else 0

                    ci = crows.get((cm, cs))
                    if ci:
                        crow_type = ci["em_crow"]
                        hp = ci["hp"]
                        lvl = ci["level"]
                        label = ci["name"]
                    else:
                        crow_type = 2
                        hp = 0
                        lvl = 1
                        label = f"Crow {cm},{cs}"

                    if crow_type == 1:
                        crow_to_maps.setdefault((cm, cs), []).append((mid, sid))

                    is_boss = 0
                    if crow_type == 2:
                        if (
                            is_leader
                            or (regen >= 600.0 and hp >= 1000 and lvl >= 10)
                            or (hp >= 200000 and lvl >= 50 and regen >= 60.0)
                        ):
                            is_boss = 1

                    if crow_type in (1, 7) or is_boss == 1:
                        dedup_key = (wld_lc, cm, cs, round(rx, 1), round(ry, 1), round(rz, 1))
                        if dedup_key not in seen_spawns:
                            seen_spawns.add(dedup_key)
                            spawn_rows.append([
                                wld_lc,
                                str(cm),
                                str(cs),
                                str(crow_type),
                                str(is_boss),
                                f"{rx:.2f}",
                                f"{ry:.2f}",
                                f"{rz:.2f}",
                                f"{regen:.1f}",
                                clean_tsv_field(label),
                            ])

                    o = end
                    if o + 4 > len(b):
                        break
                    b_exist = struct.unpack_from("<i", b, o)[0]
                    o += 4

    # 1. Preserve existing MapRegistry cols 0..4 and refresh cols 5..15
    for ln in lines[1:]:
        cols = ln.split("\t")
        base_cols = cols[:5]
        while len(base_cols) < 5:
            base_cols.append("")
        mid, sid = int(base_cols[0]), int(base_cols[1])
        seen_map_keys.add((mid, sid))
        process_map_row(mid, sid, base_cols)

    # 2. Append any new (MainID, SubID) entries added in mapslist.mst
    for (mid, sid), ml_info in sorted(mapslist.items()):
        if (mid, sid) in seen_map_keys:
            continue
        if not ml_info.get("used", 1):
            continue
        lev_file = ml_info["lev_file"]
        lev_entry = level_dec_map.get(lev_file.lower())
        wld_stem = (
            resolve_lev_wld_stem(lev_entry[1], lev_file)
            if lev_entry
            else os.path.splitext(lev_file)[0]
        )
        bgm_stem = os.path.splitext(os.path.basename(ml_info.get("bgm_name", "")))[0]
        disp_name = clean_tsv_field(ml_info.get("map_name", "")) or wld_stem
        base_cols = [str(mid), str(sid), clean_tsv_field(wld_stem), disp_name, clean_tsv_field(bgm_stem)]
        process_map_row(mid, sid, base_cols)

    return header, map_rows, spawn_rows, crow_to_maps


def parse_lev_landgates(
    lev_path: str,
    mid: int,
    sid: int,
    map_display_names: dict[tuple[int, int], str],
) -> list[tuple[int, int, int, float, float, float, int, int, str]]:
    """Extract valid GATE_OUT DxLandGate portals from a .lev binary file."""
    b = open(lev_path, "rb").read()
    o = 128
    lv, o = r_u32(b, o)
    _hv, o = r_u32(b, o)
    hsz, o = r_u32(b, o)
    o += hsz
    _rv, o = r_u32(b, o)
    rsz, o = r_u32(b, o)
    o += rsz

    if lv == 0x103:
        for _ in range(2):
            _, o = r_u32(b, o)
            bsz, o = r_u32(b, o)
            o += bsz
    elif lv == 0x104:
        _, o = r_u32(b, o)
        esz, o = r_u32(b, o)
        o += esz
        for _ in range(2):
            _, o = r_u32(b, o)
            bsz, o = r_u32(b, o)
            o += bsz
    elif lv >= 0x105:
        mob_bsz, o = r_u32(b, o)
        o += mob_bsz
    else:
        return []

    if o + 4 > len(b):
        return []
    gate_bsz, o = r_u32(b, o)
    gate_end = min(len(b), o + gate_bsz)

    gates: list[tuple[int, int, int, float, float, float, int, int, str]] = []
    while o + 4 <= gate_end:
        b_ex = struct.unpack_from("<i", b, o)[0]
        o += 4
        if not b_ex:
            continue
        if o + 8 > gate_end:
            break
        gv, gsz = struct.unpack_from("<II", b, o)
        o += 8
        gstart = o

        if gv == 0x0200:
            prop_sz = 800
            gate_id, flags, start_pnum = struct.unpack_from("<III", b, gstart + 132)
            to_maps = [struct.unpack_from("<HH", b, gstart + 696 + i * 4) for i in range(8)]
            to_map_num = struct.unpack_from("<I", b, gstart + 760)[0]
            vmin = struct.unpack_from("<fff", b, gstart + 776)
            vmax = struct.unpack_from("<fff", b, gstart + 788)
        elif gv == 0x0103:
            prop_sz = 796
            gate_id, flags, start_pnum = struct.unpack_from("<III", b, gstart + 132)
            to_maps = [struct.unpack_from("<HH", b, gstart + 696 + i * 4) for i in range(8)]
            to_map_num = struct.unpack_from("<I", b, gstart + 760)[0]
            vmin = struct.unpack_from("<fff", b, gstart + 772)
            vmax = struct.unpack_from("<fff", b, gstart + 784)
        elif gv == 0x0102:
            prop_sz = 184
            gate_id, flags, start_pnum = struct.unpack_from("<III", b, gstart + 132)
            to_maps = [struct.unpack_from("<HH", b, gstart + 144)]
            to_map_num = 1
            vmin = struct.unpack_from("<fff", b, gstart + 160)
            vmax = struct.unpack_from("<fff", b, gstart + 172)
        elif gv == 0x0101:
            prop_sz = 120
            gate_id, flags, start_pnum = struct.unpack_from("<III", b, gstart + 68)
            to_maps = [struct.unpack_from("<HH", b, gstart + 80)]
            to_map_num = 1
            vmin = struct.unpack_from("<fff", b, gstart + 96)
            vmax = struct.unpack_from("<fff", b, gstart + 108)
        elif gv == 0x0100:
            prop_sz = 120
            flags, gate_id = struct.unpack_from("<II", b, gstart + 68)
            to_maps = [struct.unpack_from("<HH", b, gstart + 76)]
            vmax = struct.unpack_from("<fff", b, gstart + 92)
            vmin = struct.unpack_from("<fff", b, gstart + 104)
            start_pnum = struct.unpack_from("<I", b, gstart + 116)[0]
            to_map_num = 1
        else:
            o = gstart + gsz
            continue

        # DxLandGate::Save adds sizeof(DWORD) (+4) to dwSize without writing it;
        # real payload ends at gstart + prop_sz + 12 * start_pnum (== gstart + gsz - 4).
        o = gstart + prop_sz + 12 * start_pnum

        if (flags & 0x0002) == 0:
            continue

        dest_main, dest_sub = to_maps[0]
        if (dest_main == 0xFFFF or dest_sub == 0xFFFF) and to_map_num > 1:
            for idx in range(min(to_map_num, len(to_maps))):
                dm, ds = to_maps[idx]
                if dm != 0xFFFF and ds != 0xFFFF:
                    dest_main, dest_sub = dm, ds
                    break

        if dest_main == 0xFFFF or dest_sub == 0xFFFF:
            continue
        if (dest_main, dest_sub) not in map_display_names:
            continue

        cx = (vmin[0] + vmax[0]) * 0.5
        cy = (vmin[1] + vmax[1]) * 0.5
        cz = (vmin[2] + vmax[2]) * 0.5
        dest_name = clean_tsv_field(map_display_names[(dest_main, dest_sub)])
        label = f"[E] วาร์ป: {dest_name}"
        gates.append((mid, sid, int(gate_id), cx, cy, cz, int(dest_main), int(dest_sub), label))

    return gates


def build_gate_registry_rows(
    map_rows: list[list[str]],
    mapslist: dict[tuple[int, int], dict],
    level_dec_map: dict[str, tuple[str, str]],
) -> list[list[str]]:
    map_display_names: dict[tuple[int, int], str] = {}
    for row in map_rows:
        if len(row) >= 4:
            m_id, s_id = int(row[0]), int(row[1])
            d_name = clean_tsv_field(row[3]) or clean_tsv_field(row[2])
            map_display_names[(m_id, s_id)] = d_name
    for (m_id, s_id), info in mapslist.items():
        if info.get("used", 1) and (m_id, s_id) not in map_display_names:
            map_display_names[(m_id, s_id)] = clean_tsv_field(info.get("map_name", "")) or f"Map {m_id},{s_id}"

    all_gates: list[tuple[int, int, int, float, float, float, int, int, str]] = []
    seen_keys: set[tuple[int, int, int]] = set()
    for (m_id, s_id), info in sorted(mapslist.items()):
        if not info.get("used", 1):
            continue
        lev_key = info["lev_file"].lower()
        if lev_key not in level_dec_map:
            continue
        _, lev_path = level_dec_map[lev_key]
        for g in parse_lev_landgates(lev_path, m_id, s_id, map_display_names):
            g_key = (g[0], g[1], g[2])
            if g_key in seen_keys:
                continue
            seen_keys.add(g_key)
            all_gates.append(g)

    all_gates.sort(key=lambda x: (x[0], x[1], x[2]))
    return [
        [
            str(mid),
            str(sid),
            str(gid),
            f"{cx:.1f}",
            f"{cy:.1f}",
            f"{cz:.1f}",
            str(dm),
            str(ds),
            clean_tsv_field(lbl),
        ]
        for (mid, sid, gid, cx, cy, cz, dm, ds, lbl) in all_gates
    ]


def parse_quests(
    quest_map: dict[str, tuple[str, str]],
    quest_start_talk_files: dict[int, set[str]],
    talk_to_crows: dict[str, list[tuple[int, int]]],
    crow_to_maps: dict[tuple[int, int], list[tuple[int, int]]],
) -> list[list[str]]:
    _, lst_path = quest_map["quest.lst"]
    qlines = open(lst_path, "r", encoding="cp874", errors="replace").read().splitlines()
    q_entries = []
    for ln in qlines:
        s = ln.strip()
        if s.startswith("QUEST\t") or s.startswith("QUEST "):
            parts = s.split("\t")
            if len(parts) < 3:
                parts = s.split()
            qid = int(parts[1])
            qf = parts[2].split("//", 1)[0].strip()
            q_entries.append((qid, qf))

    rows: list[list[str]] = []
    for qid, qf in q_entries:
        entry = quest_map.get(qf.lower())
        if not entry:
            raise FileNotFoundError(f"Missing quest file {qf} in Quest.rcc")
        orig_name, fp = entry
        b = open(fp, "rb").read()
        off = 132
        _ver, off = r_u32(b, off)
        _editv, off = r_u32(b, off)
        title, off = r_str(b, off)
        comment, off = r_str(b, off)
        flags, off = r_u32(b, off)
        _area, off = r_u32(b, off)

        sv, off = r_u32(b, off)
        ssz, off = r_u32(b, off)
        start_map_m = -1
        start_map_s = -1
        if sv >= 0x3:
            sm_id = struct.unpack_from("<I", b, off + 16)[0]
            cand_m, cand_s = sm_id & 0xFFFF, (sm_id >> 16) & 0xFFFF
            if cand_m != 0xFFFF and cand_s != 0xFFFF:
                start_map_m, start_map_s = cand_m, cand_s
        off += ssz

        _begin_party, off = r_u32(b, off)
        _begin_money, off = r_u32(b, off)
        limit_time, off = r_u32(b, off)
        _b_non_die = b[off]
        off += 1
        limit_party, off = r_u32(b, off)

        nstep, off = r_u32(b, off)
        step_titles = []
        step_objs = []
        for _si in range(nstep):
            _stv, off = r_u32(b, off)
            st_title, off = r_str(b, off)
            st_comment, off = r_str(b, off)
            mob_nid, mob_num = struct.unpack_from("<II", b, off)
            off += 8
            obj_mobkill, off = r_str(b, off)
            _gv, off = r_u32(b, off)
            gn, off = r_u32(b, off)
            for _ in range(gn):
                _igv, off = r_u32(b, off)
                off += 10
                mn, off = r_u32(b, off)
                off += mn * 4
            obj_mobgen, off = r_str(b, off)
            npc_talk, off = r_u32(b, off)
            obj_npctalk, off = r_str(b, off)
            reach_map_id, off = r_u32(b, off)
            off += 6
            obj_reach, off = r_str(b, off)
            off += 2
            guard_npc_id, off = r_u32(b, off)
            obj_guard, off = r_str(b, off)
            def_map_id, off = r_u32(b, off)
            off += 10
            obj_def, off = r_str(b, off)
            gqn, off = r_u32(b, off)
            off += gqn * 80
            rqn, off = r_u32(b, off)
            off += rqn * 4
            off += 12
            off += 4
            _, off = r_str(b, off)
            off += 9
            _, off = r_str(b, off)
            off += 13
            _, off = r_str(b, off)
            off += 8
            _, off = r_str(b, off)
            off += 1

            step_titles.append(clean_tsv_field(st_title))
            objs = []
            if mob_nid != 0xFFFFFFFF and mob_num > 0:
                objs.append(f"{clean_tsv_field(obj_mobkill)} ({mob_num})")
            if gn > 0 and obj_mobgen:
                objs.append(clean_tsv_field(obj_mobgen))
            if npc_talk != 0xFFFFFFFF and obj_npctalk:
                objs.append(clean_tsv_field(obj_npctalk))
            if reach_map_id != 0xFFFFFFFF and obj_reach and obj_reach != "Reach Zone":
                objs.append(clean_tsv_field(obj_reach))
            if guard_npc_id != 0xFFFFFFFF and obj_guard and obj_guard != "Guard NPC":
                objs.append(clean_tsv_field(obj_guard))
            if def_map_id != 0xFFFFFFFF and obj_def and obj_def != "Defense Zone":
                objs.append(clean_tsv_field(obj_def))
            step_objs.append("; ".join(x for x in objs if x) or clean_tsv_field(st_comment))

        gift_money, _gift_contrib = struct.unpack_from("<II", b, off)
        off += 8
        gift_exp = struct.unpack_from("<q", b, off)[0]
        off += 8
        gift_skp, gift_statp = struct.unpack_from("<II", b, off)
        off += 8
        off += 16
        gin, off = r_u32(b, off)
        reward_items = []
        for _gi in range(gin):
            im, is_ = struct.unpack_from("<HH", b, off)
            turn = struct.unpack_from("<H", b, off + 32)[0]
            if im != 0xFFFF and is_ != 0xFFFF:
                reward_items.append(f"{im},{is_}:{max(turn, 1)}")
            off += 80
        gsk, off = r_u32(b, off)
        off += gsk * 4
        use_pe = b[off]
        off += 1
        if use_pe:
            off += 16 + 36
        _av, off = r_u32(b, off)
        _asz, off = r_u32(b, off)
        off += 25 + 2
        if off != len(b):
            raise RuntimeError(f"Quest {qf} did not reach EOF: {off} != {len(b)}")

        start_npc_m = -1
        start_npc_s = -1
        for tf_lc in sorted(quest_start_talk_files.get(qid, ())):
            c_list = talk_to_crows.get(tf_lc, [])
            if c_list:
                start_npc_m, start_npc_s = c_list[0]
                if start_map_m < 0:
                    m_list = crow_to_maps.get((start_npc_m, start_npc_s), [])
                    if m_list:
                        start_map_m, start_map_s = m_list[0]
                break

        b_repeat = 1 if (flags & 0x0001) else 0
        b_giveup = 1 if (flags & 0x0008) else 0

        rows.append([
            str(qid),
            clean_tsv_field(orig_name),
            clean_tsv_field(title),
            clean_tsv_field(comment),
            str(limit_time),
            str(limit_party),
            str(b_repeat),
            str(b_giveup),
            str(start_map_m),
            str(start_map_s),
            str(start_npc_m),
            str(start_npc_s),
            str(nstep),
            "|".join(step_titles),
            "|".join(step_objs),
            str(gift_exp),
            str(gift_money),
            str(gift_skp),
            str(gift_statp),
            "|".join(reward_items),
        ])
    return rows


# ---------------------------------------------------------------------------
# String Table & Icon Table Mergers (Non-Destructive)
# ---------------------------------------------------------------------------


def load_existing_key_tsv(path: str) -> list[tuple[tuple[int, int], list[str]]]:
    entries: list[tuple[tuple[int, int], list[str]]] = []
    if not os.path.isfile(path):
        return entries
    with open(path, "r", encoding="utf-8") as f:
        for ln in f:
            raw = ln.rstrip("\r\n")
            if not raw:
                continue
            cols = raw.split("\t")
            if "," not in cols[0]:
                continue
            m_s, s_s = cols[0].split(",", 1)
            try:
                key = (int(m_s.strip()), int(s_s.strip()))
            except ValueError:
                continue
            entries.append((key, cols[1:]))
    return entries


def parse_strtable(path: str, prefix: str) -> dict[tuple[int, int], str]:
    raw_bytes = open(path, "rb").read()
    text = decode_strtable_text(raw_bytes)
    pat = re.compile(rf"^{re.escape(prefix)}_(\d+)_(\d+)$")
    out: dict[tuple[int, int], str] = {}
    for raw_ln in text.splitlines():
        ln = raw_ln.split("//", 1)[0].rstrip("\r\n")
        if not ln.strip():
            continue
        parts = ln.split("\t", 1)
        if len(parts) < 2:
            continue
        k_str = parts[0].strip()
        m = pat.match(k_str)
        if not m:
            continue
        val = clean_tsv_field(parts[1])
        if not val:
            continue
        mid, sid = int(m.group(1)), int(m.group(2))
        out[(mid, sid)] = val
    return out


def merge_names_tsv(
    existing_path: str,
    strtable_names: dict[tuple[int, int], str],
    fallback_names: dict[tuple[int, int], str] | None = None,
) -> list[list[str]]:
    """
    Non-destructively merge existing *Names.tsv with *StrTable.txt (+ optional binary fallback).
    Preserves existing valid Thai/English names whenever a new source is blank/placeholder,
    and updates/appends non-blank entries without ever dropping existing keys.
    """
    existing = load_existing_key_tsv(existing_path)
    merged: dict[tuple[int, int], str] = {}
    for key, rest in existing:
        if rest:
            val = clean_tsv_field(rest[0])
            if val:
                merged[key] = val

    if fallback_names:
        for key, val in fallback_names.items():
            cval = clean_tsv_field(val)
            if cval and key not in merged:
                merged[key] = cval

    for key, val in strtable_names.items():
        cval = clean_tsv_field(val)
        if not cval:
            continue
        # Only overwrite if existing is empty or new strtable value is non-blank
        # Wait: if existing already has a valid name and strtable also has a valid name,
        # strtable is authoritative for synced updates unless strtable is blank.
        merged[key] = cval

    return [[f"{k[0]},{k[1]}", merged[k]] for k in sorted(merged.keys())]


def merge_item_icons_tsv(
    existing_path: str,
    extracted_icons: dict[tuple[int, int], tuple[str, int, int, int]],
) -> list[list[str]]:
    existing = load_existing_key_tsv(existing_path)
    merged: dict[tuple[int, int], list[str]] = {}
    for key, rest in existing:
        if len(rest) >= 4:
            merged[key] = [rest[0], rest[1], rest[2], rest[3]]

    for key, (dds, ix, iy, itype) in extracted_icons.items():
        if dds:
            merged[key] = [clean_tsv_field(dds), str(ix), str(iy), str(itype)]

    return [[f"{k[0]},{k[1]}"] + merged[k] for k in sorted(merged.keys())]


def merge_skill_icons_tsv(
    existing_path: str,
    extracted_icons: dict[tuple[int, int], tuple[str, int, int]],
) -> list[list[str]]:
    existing = load_existing_key_tsv(existing_path)
    merged: dict[tuple[int, int], list[str]] = {}
    for key, rest in existing:
        if len(rest) >= 3:
            merged[key] = [rest[0], rest[1], rest[2]]

    for key, (dds, ix, iy) in extracted_icons.items():
        if dds:
            merged[key] = [clean_tsv_field(dds), str(ix), str(iy)]

    return [[f"{k[0]},{k[1]}"] + merged[k] for k in sorted(merged.keys())]


# ---------------------------------------------------------------------------
# Serialization, Hashing, DefaultGame.ini, & Regression Guard
# ---------------------------------------------------------------------------


def serialize_tsv(headers: list[str] | None, rows: list[list[str]], filename: str) -> bytes:
    lines: list[str] = []
    if headers is not None:
        ncols = len(headers)
        lines.append("\t".join(headers))
    else:
        ncols = len(rows[0]) if rows else 0

    for r in rows:
        if ncols and len(r) != ncols:
            raise ValueError(f"{filename}: row has {len(r)} cols, expected {ncols}: {r}")
        lines.append("\t".join(r))
    return ("\n".join(lines) + "\n").encode("utf-8")


def count_text_lines(raw_bytes: bytes) -> int:
    if not raw_bytes:
        return 0
    return len(raw_bytes.decode("utf-8").splitlines())


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: str) -> tuple[str, int]:
    h = hashlib.sha256()
    total = 0
    with open(path, "rb") as f:
        while True:
            chunk = f.read(1024 * 1024)
            if not chunk:
                break
            h.update(chunk)
            total += len(chunk)
    return h.hexdigest(), total


def atomic_write_bytes(path: str, data: bytes) -> None:
    parent = os.path.dirname(os.path.abspath(path))
    os.makedirs(parent, exist_ok=True)
    fd, tmp_path = tempfile.mkstemp(prefix=".sync_tmp_", dir=parent)
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
        os.replace(tmp_path, path)
    except Exception:
        try:
            os.unlink(tmp_path)
        except OSError:
            pass
        raise


def get_project_version_from_ini(ini_text: str) -> str | None:
    m = re.search(r"(?m)^ProjectVersion=(.*)$", ini_text)
    return m.group(1).strip() if m else None


def resolve_app_version(existing_ini_text: str, explicit_app_version: str | None) -> str:
    if explicit_app_version:
        return explicit_app_version.strip()
    cur = get_project_version_from_ini(existing_ini_text)
    if cur:
        parts = cur.split(".")
        if len(parts) >= 5 and all(p.isdigit() for p in parts[:3]):
            return ".".join(parts[:3])
        if len(parts) == 3 and all(p.isdigit() for p in parts):
            # If previously 0.1.0 unversioned placeholder, default to 3.9.0 per spec
            if cur != "0.1.0":
                return cur
    return DEFAULT_APP_VERSION


def update_project_version_in_ini(ini_text: str, new_version: str) -> str:
    if re.search(r"(?m)^ProjectVersion=.*$", ini_text):
        return re.sub(r"(?m)^ProjectVersion=.*$", f"ProjectVersion={new_version}", ini_text, count=1)
    # Fallback: insert under [/Script/EngineSettings.GeneralProjectSettings]
    marker = "[/Script/EngineSettings.GeneralProjectSettings]"
    if marker in ini_text:
        return ini_text.replace(marker, f"{marker}\nProjectVersion={new_version}", 1)
    return f"{marker}\nProjectVersion={new_version}\n\n" + ini_text


# ---------------------------------------------------------------------------
# Main Orchestration (--check / --sync)
# ---------------------------------------------------------------------------


def build_all_tables(
    client_dir: str,
    ran_data_dir: str,
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
) -> tuple[int, int, dict[str, bytes], dict[str, dict]]:
    patch_ver, game_ver, cver_sha, cver_bytes = parse_cver_bin(client_dir)

    archives_meta: dict[str, dict] = {
        "cVer.bin": {"sha256": cver_sha, "bytes": cver_bytes},
    }
    archive_rel_paths = {
        "GLogic.rcc": os.path.join("data", "glogic", "GLogic.rcc"),
        "NpcTalk.rcc": os.path.join("data", "glogic", "npctalk", "NpcTalk.rcc"),
        "Quest.rcc": os.path.join("data", "glogic", "quest", "Quest.rcc"),
        "Map.rcc": os.path.join("data", "map", "Map.rcc"),
        "Level.rcc": os.path.join("data", "glogic", "level", "Level.rcc"),
    }
    for name, rel in archive_rel_paths.items():
        full_p = os.path.join(client_dir, rel)
        if not os.path.isfile(full_p):
            raise FileNotFoundError(f"Missing client archive: {full_p}")
        ash, abytes = sha256_file(full_p)
        archives_meta[name] = {"sha256": ash, "bytes": abytes}

    temp_dir = tempfile.mkdtemp(prefix="uezest_sync_")
    try:
        emap = extract_and_decrypt_archives(client_dir, temp_dir, keys, aes)

        items_by_id, item_rows, item_icons_extracted, item_isf_names = parse_item_isf(
            emap["glogic"]["item.isf"][1]
        )
        skill_rows, skill_icons_extracted = parse_skill_ssf(emap["glogic"]["skill.ssf"][1])

        item_strtable = parse_strtable(emap["glogic"]["itemstrtable.txt"][1], "IN")
        skill_strtable = parse_strtable(emap["glogic"]["skillstrtable.txt"][1], "SN")
        crow_strtable = parse_strtable(emap["glogic"]["crowstrtable.txt"][1], "CN")

        item_names_rows = merge_names_tsv(
            os.path.join(ran_data_dir, "ItemNames.tsv"), item_strtable, item_isf_names
        )
        skill_names_rows = merge_names_tsv(
            os.path.join(ran_data_dir, "SkillNames.tsv"), skill_strtable
        )
        # First pass of CrowNames using existing + strtable; then also incorporate crow.mnsf names if new
        existing_crow_names = {
            k: clean_tsv_field(v[0])
            for k, v in load_existing_key_tsv(os.path.join(ran_data_dir, "CrowNames.tsv"))
            if v and clean_tsv_field(v[0])
        }
        merged_crow_lookup = dict(existing_crow_names)
        merged_crow_lookup.update(crow_strtable)

        crows, crow_mnsf_names = parse_crow_mnsf(
            emap["glogic"]["crow.mnsf"][1], merged_crow_lookup
        )
        crow_names_rows = merge_names_tsv(
            os.path.join(ran_data_dir, "CrowNames.tsv"), crow_strtable, crow_mnsf_names
        )

        item_icons_rows = merge_item_icons_tsv(
            os.path.join(ran_data_dir, "ItemIcons.tsv"), item_icons_extracted
        )
        skill_icons_rows = merge_skill_icons_tsv(
            os.path.join(ran_data_dir, "SkillIcons.tsv"), skill_icons_extracted
        )

        ntk_rows, quest_start_talk_files = parse_ntk_files(emap["npctalk"])
        meta_rows, talk_to_crows = build_crow_meta_rows(crows)
        sale_rows = parse_crowsale_files(emap["glogic"], items_by_id)
        shop_rows = parse_npcshop_files(emap["glogic"], items_by_id)
        ex_rows = parse_npcex_files(emap["glogic"], items_by_id)

        mapslist = parse_mapslist_mst(emap["glogic"]["mapslist.mst"][1])
        mr_header, map_rows, spawn_rows, crow_to_maps = build_map_registry_and_parse_spawns(
            os.path.join(ran_data_dir, "MapRegistry.tsv"),
            mapslist,
            emap["map"],
            emap["level"],
            crows,
        )
        gate_rows = build_gate_registry_rows(map_rows, mapslist, emap["level"])
        quest_rows = parse_quests(emap["quest"], quest_start_talk_files, talk_to_crows, crow_to_maps)

        generated: dict[str, bytes] = {
            "ItemStats.tsv": serialize_tsv(
                [
                    "MainID", "SubID", "ItemType", "SuitType", "Grade", "ReqClassFlags",
                    "ReqLevel", "ReqPow", "ReqDex", "ReqInt", "ReqStr", "ReqSpi", "ReqStm",
                    "AttackLow", "AttackHigh", "Defense",
                    "ResistFire", "ResistIce", "ResistElec", "ResistPoison", "ResistSpirit",
                    "BuyPrice", "SellPrice", "TurnNum", "MaxPile", "Weight", "FlagsMask",
                    "SkillBookMainID", "SkillBookSubID", "BoxItems",
                ],
                item_rows,
                "ItemStats.tsv",
            ),
            "SkillMeta.tsv": serialize_tsv(
                [
                    "MainID", "SubID", "SkillClassIdx", "RoleType", "Grade", "MaxLevel",
                    "ActionType", "TargetType", "TargetRange", "ApplyRange", "ImpactSide",
                    "LearnReqLevel", "LearnReqSkillPoint", "LearnReqMainID", "LearnReqSubID",
                    "LearnReqSkillLevel", "LearnReqPow", "LearnReqDex", "LearnReqInt",
                    "LearnReqStr", "LearnReqSpi", "LearnReqStm",
                    "UseSp", "UseMp", "UseHp", "CooldownSec", "DurationSec",
                    "BasicValLv0", "BasicValLvMax", "IconMain", "IconSub", "Desc",
                ],
                skill_rows,
                "SkillMeta.tsv",
            ),
            "QuestRegistry.tsv": serialize_tsv(
                [
                    "QuestID", "QuestFile", "Title", "Desc", "LimitTime", "LimitParty",
                    "Repeat", "GiveUp", "StartMapMain", "StartMapSub", "StartNpcMain", "StartNpcSub",
                    "StepCount", "StepTitles", "StepObjectives",
                    "RewardExp", "RewardMoney", "RewardSkillPoints", "RewardStats", "RewardItems",
                ],
                quest_rows,
                "QuestRegistry.tsv",
            ),
            "NpcTalkRegistry.tsv": serialize_tsv(
                [
                    "TalkFile", "BasicFlagsMask", "DialogID", "TalkText", "AnswerIdx",
                    "GlobID", "ActionType", "ActionNo", "ActionParam1", "ActionParam2",
                    "BusFile", "NeedItems", "ResultItems", "QuestStartIDs", "QuestStepID",
                    "RandomPageIDs", "AnswerText",
                ],
                ntk_rows,
                "NpcTalkRegistry.tsv",
            ),
            "CrowSaleRegistry.tsv": serialize_tsv(
                [
                    "CrowMain", "CrowSub", "Kind", "SaleFile", "TabIdx", "TabName",
                    "PosX", "PosY", "ResMain", "ResSub", "ResNum",
                    "cDmg", "cDef", "cResF", "cResI", "cResE", "cResP", "cResS",
                    "NpcSellValue", "Price", "ReqItems", "ShopOption",
                ],
                meta_rows + sale_rows + shop_rows + ex_rows,
                "CrowSaleRegistry.tsv",
            ),
            "CrowSpawnRegistry.tsv": serialize_tsv(
                [
                    "WldStem", "CrowMain", "CrowSub", "CrowType", "IsBoss",
                    "RanX", "RanY", "RanZ", "RegenSec", "Label",
                ],
                spawn_rows,
                "CrowSpawnRegistry.tsv",
            ),
            "MapRegistry.tsv": serialize_tsv(mr_header, map_rows, "MapRegistry.tsv"),
            "GateRegistry.tsv": serialize_tsv(
                [
                    "MapMain", "MapSub", "GateID", "RanX", "RanY", "RanZ",
                    "DestMain", "DestSub", "Label",
                ],
                gate_rows,
                "GateRegistry.tsv",
            ),
            "ItemNames.tsv": serialize_tsv(None, item_names_rows, "ItemNames.tsv"),
            "SkillNames.tsv": serialize_tsv(None, skill_names_rows, "SkillNames.tsv"),
            "CrowNames.tsv": serialize_tsv(None, crow_names_rows, "CrowNames.tsv"),
            "ItemIcons.tsv": serialize_tsv(None, item_icons_rows, "ItemIcons.tsv"),
            "SkillIcons.tsv": serialize_tsv(None, skill_icons_rows, "SkillIcons.tsv"),
        }
        return patch_ver, game_ver, generated, archives_meta
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


def collect_table_stats(
    ran_data_dir: str,
    generated: dict[str, bytes],
) -> tuple[dict[str, dict], list[str]]:
    """Return (tables_meta, regression_errors) for all 19 TSVs."""
    tables_meta: dict[str, dict] = {}
    errors: list[str] = []

    for filename, floor in BASELINE_LINE_FLOORS.items():
        if filename in generated:
            raw = generated[filename]
            has_header = filename not in (
                "ItemNames.tsv",
                "SkillNames.tsv",
                "CrowNames.tsv",
                "ItemIcons.tsv",
                "SkillIcons.tsv",
            )
        else:
            p = os.path.join(ran_data_dir, filename)
            if not os.path.isfile(p):
                errors.append(f"Missing preserved table: {p}")
                continue
            raw = open(p, "rb").read()
            has_header = CURATED_PRESERVED_TABLES[filename]

        line_count = count_text_lines(raw)
        row_count = max(0, line_count - 1) if has_header else line_count
        if line_count < floor:
            errors.append(
                f"Regression in {filename}: {line_count} lines < baseline floor {floor}"
            )
        tables_meta[filename] = {
            "rows": row_count,
            "lines": line_count,
            "sha256": sha256_bytes(raw),
        }
    return tables_meta, errors


def run_check(
    client_dir: str,
    project_dir: str,
    key_dir: str,
) -> int:
    ran_data_dir = os.path.join(project_dir, "Content", "RanData")
    ini_path = os.path.join(project_dir, "Config", "DefaultGame.ini")
    meta_path = os.path.join(ran_data_dir, "client_sync_meta.json")

    keys = RuntimeKeyring(key_dir)
    aes = AesEcbProvider()
    try:
        patch_ver, game_ver, generated, archives_meta = build_all_tables(
            client_dir, ran_data_dir, keys, aes
        )
    finally:
        aes.close()

    tables_meta, reg_errors = collect_table_stats(ran_data_dir, generated)
    diffs: list[str] = list(reg_errors)

    # Compare generated TSVs against on-disk TSVs
    for filename, expected_bytes in generated.items():
        disk_path = os.path.join(ran_data_dir, filename)
        if not os.path.isfile(disk_path):
            diffs.append(f"Missing on-disk table: {disk_path}")
            continue
        disk_bytes = open(disk_path, "rb").read()
        exp_lines = count_text_lines(expected_bytes)
        dsk_lines = count_text_lines(disk_bytes)
        if sha256_bytes(disk_bytes) != sha256_bytes(expected_bytes):
            diffs.append(
                f"Table mismatch: {filename} (disk lines={dsk_lines} sha={sha256_bytes(disk_bytes)[:12]}, "
                f"expected lines={exp_lines} sha={sha256_bytes(expected_bytes)[:12]})"
            )

    # Validate DefaultGame.ini ProjectVersion ends with .<PatchVer>.<GameVer>
    if not os.path.isfile(ini_path):
        diffs.append(f"Missing Config/DefaultGame.ini: {ini_path}")
    else:
        ini_text = open(ini_path, "r", encoding="utf-8", newline="").read()
        proj_ver = get_project_version_from_ini(ini_text)
        expected_suffix = f".{patch_ver}.{game_ver}"
        if not proj_ver or not proj_ver.endswith(expected_suffix):
            diffs.append(
                f"DefaultGame.ini ProjectVersion='{proj_ver}' does not end with '{expected_suffix}'"
            )

    # Validate client_sync_meta.json
    if not os.path.isfile(meta_path):
        diffs.append(f"Missing metadata file: {meta_path}")
    else:
        try:
            meta = json.load(open(meta_path, "r", encoding="utf-8"))
        except Exception as exc:
            diffs.append(f"Invalid JSON in {meta_path}: {exc}")
            meta = None
        if meta is not None:
            if meta.get("patchVer") != patch_ver or meta.get("gameVer") != game_ver:
                diffs.append(
                    f"Metadata version mismatch: meta=({meta.get('patchVer')},{meta.get('gameVer')}) "
                    f"!= client=({patch_ver},{game_ver})"
                )
            meta_archives = meta.get("archives", {})
            for aname, ainfo in archives_meta.items():
                if meta_archives.get(aname) != ainfo:
                    diffs.append(f"Metadata archive mismatch for {aname}")
            meta_tables = meta.get("tables", {})
            for tname, tinfo in tables_meta.items():
                if meta_tables.get(tname) != tinfo:
                    diffs.append(f"Metadata table mismatch for {tname}")

    if diffs:
        print(f"[CHECK FAILED] PatchVer={patch_ver} GameVer={game_ver}")
        for d in diffs:
            print(f"  - {d}")
        return 1

    print(
        f"[CHECK OK] PatchVer={patch_ver} GameVer={game_ver} | "
        f"{len(tables_meta)}/19 TSVs verified (zero regressions, all hashes match)"
    )
    return 0


def run_sync(
    client_dir: str,
    project_dir: str,
    key_dir: str,
    app_version: str | None,
    force: bool,
) -> int:
    ran_data_dir = os.path.join(project_dir, "Content", "RanData")
    ini_path = os.path.join(project_dir, "Config", "DefaultGame.ini")
    meta_path = os.path.join(ran_data_dir, "client_sync_meta.json")

    keys = RuntimeKeyring(key_dir)
    aes = AesEcbProvider()
    try:
        patch_ver, game_ver, generated, archives_meta = build_all_tables(
            client_dir, ran_data_dir, keys, aes
        )
    finally:
        aes.close()

    tables_meta, reg_errors = collect_table_stats(ran_data_dir, generated)
    if reg_errors and not force:
        print("[SYNC ABORTED] Baseline line-count floor check failed (use --force to override):")
        for err in reg_errors:
            print(f"  - {err}")
        return 1

    # Atomic writes for regenerated/merged TSVs (curated TSVs are never touched)
    for filename, raw_bytes in generated.items():
        target_path = os.path.join(ran_data_dir, filename)
        atomic_write_bytes(target_path, raw_bytes)

    # Update DefaultGame.ini ProjectVersion only
    if not os.path.isfile(ini_path):
        raise FileNotFoundError(f"Missing Config/DefaultGame.ini: {ini_path}")
    ini_raw = open(ini_path, "r", encoding="utf-8", newline="").read()
    resolved_app_ver = resolve_app_version(ini_raw, app_version)
    new_proj_ver = f"{resolved_app_ver}.{patch_ver}.{game_ver}"
    new_ini_text = update_project_version_in_ini(ini_raw, new_proj_ver)
    atomic_write_bytes(ini_path, new_ini_text.encode("utf-8"))

    # Write Content/RanData/client_sync_meta.json
    bkk_tz = timezone(timedelta(hours=7))
    synced_at = datetime.now(bkk_tz).isoformat(timespec="seconds")
    meta_obj = {
        "schemaVersion": 1,
        "patchVer": patch_ver,
        "gameVer": game_ver,
        "clientDir": os.path.normpath(client_dir),
        "syncedAt": synced_at,
        "archives": archives_meta,
        "tables": tables_meta,
    }
    meta_bytes = (json.dumps(meta_obj, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    atomic_write_bytes(meta_path, meta_bytes)

    print(
        f"[SYNC OK] PatchVer={patch_ver} GameVer={game_ver} ProjectVersion={new_proj_ver} | "
        f"Updated {len(generated)} TSVs + client_sync_meta.json (19/19 TSVs verified)"
    )
    for fname in BASELINE_LINE_FLOORS:
        info = tables_meta[fname]
        tag = "CURATED" if fname in CURATED_PRESERVED_TABLES else "SYNCED "
        print(f"  {tag} {fname:<24} lines={info['lines']:<6} rows={info['rows']:<6} sha256={info['sha256'][:12]}")
    return 0


def main() -> int:
    default_project_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    default_key_dir = os.environ.get("RAN_KEY_DIR") or DEFAULT_KEY_DIR

    parser = argparse.ArgumentParser(
        description="UEZEST Standalone Client Data Auto-Sync Tool (Milestone 9A)"
    )
    mode_group = parser.add_mutually_exclusive_group(required=True)
    mode_group.add_argument("--check", action="store_true", help="Verify client data vs UEZEST RanData without modifying files")
    mode_group.add_argument("--sync", action="store_true", help="Decrypt, merge, validate, and atomically update RanData & ProjectVersion")
    parser.add_argument("--client-dir", default=DEFAULT_CLIENT_DIR, help="Read-only path to Juver2010 client root")
    parser.add_argument("--project-dir", default=default_project_dir, help="Path to UEZEST project root")
    parser.add_argument("--key-dir", default=default_key_dir, help="Read-only path to KeyRotation header directory (or set RAN_KEY_DIR)")
    parser.add_argument("--app-version", default=None, help="App version prefix X.Y.Z for DefaultGame.ini ProjectVersion")
    parser.add_argument("--force", action="store_true", help="Bypass baseline line-count floor guard during --sync")
    args = parser.parse_args()

    try:
        if args.check:
            return run_check(args.client_dir, args.project_dir, args.key_dir)
        return run_sync(args.client_dir, args.project_dir, args.key_dir, args.app_version, args.force)
    except Exception as exc:
        print(f"[ERROR] {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
