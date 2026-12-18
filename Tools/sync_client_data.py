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
import math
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

# Baseline line-count floors (zero-regression contract across all 22 TSVs)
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
    "AudioRegistry.tsv": 827,
    "CrowChfMap.tsv": 1329,
    "GateRegistry.tsv": 15,
    "GuiXmlRegistry.tsv": 9129,
    "ItemCpsMap.tsv": 10907,
    "MapLightsRegistry.tsv": 7130,
    "MapPropsRegistry.tsv": 13598,
    "SkillHashes.tsv": 991,
    "MapEffectsRegistry.tsv": 690,
    "EffectEgpRegistry.tsv": 39466,
    "RankRegistry.tsv": 11,
    # Phase E (v4.7.0) 6 new tables
    "SkillEffectsRegistry.tsv": 800,
    "EffectCharRegistry.tsv": 493,
    "AnimCfgRegistry.tsv": 7393,
    "ExpTable.tsv": 301,
    "SetOptionRegistry.tsv": 2,
    "TransportRegistry.tsv": 120,
    # Phase F (v4.8.0) 3 new tables
    "MapSoundsRegistry.tsv": 731,
    "AttBoneRegistry.tsv": 2,
    "AnimClipRegistry.tsv": 2,
    # Phase G (v4.9.0) 24 new tables (total 56 TSVs)
    "ItemMixRegistry.tsv": 40,
    "PandoraBoxRegistry.tsv": 19,
    "ContributionShopRegistry.tsv": 69,
    "CurrencyShopRegistry.tsv": 3,
    "SkillPurchaseRegistry.tsv": 635,
    "CodexRegistry.tsv": 13,
    "ActivityRegistry.tsv": 511,
    "BattlePassMissions.tsv": 9,
    "BattlePassRewards.tsv": 11,
    "DailyLoginRegistry.tsv": 29,
    "PartyFinderRegistry.tsv": 41,
    "SearchItemList.tsv": 6001,
    "TransformSkinRegistry.tsv": 21,
    "PKComboRegistry.tsv": 21,
    "EmoticonRegistry.tsv": 74,
    "ColorTableRegistry.tsv": 51,
    "HelpRegistry.tsv": 70,
    "TipRegistry.tsv": 9,
    "ItemRestrictionRegistry.tsv": 2,
    "MapDropFilterRegistry.tsv": 16,
    "ClassConstRegistry.tsv": 17,
    "CharsetRegistry.tsv": 102,
    "ChaosMachineRegistry.tsv": 2,
    "PhaseGConfig.tsv": 17,
}

CURATED_PRESERVED_TABLES: dict[str, bool] = {
    # filename -> has_header
    "AnimClipRegistry.tsv": True,
    "AttBoneRegistry.tsv": True,
    "AudioRegistry.tsv": True,
    "CrowChfMap.tsv": True,
    "GuiXmlRegistry.tsv": True,
    "ItemCpsMap.tsv": True,
    "MapLightsRegistry.tsv": True,
    "MapPropsRegistry.tsv": True,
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
    "EFFECT_EGP_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xF4, 0xDB, 0x47, 0x96, 0xED, 0x88, 0xE3, 0x98, 0xBC, 0x66, 0xC1, 0x7C,
        0xC0, 0x9B, 0x38, 0x27, 0x18, 0xA0, 0x61, 0x13, 0x19, 0x03, 0x97, 0x65, 0x3D, 0x44, 0xAC, 0xA7,
        0xA9, 0x9A, 0xDF, 0x70, 0x83, 0x82, 0xE4, 0x8B, 0x8C, 0x4E, 0x4B, 0xDC, 0xEE, 0x36, 0x8F, 0xC3,
        0xD6, 0xD4, 0x45, 0x6F, 0xF9, 0x5C, 0x23, 0xB6, 0x4F, 0xB8, 0x33, 0x57, 0xD8, 0x87, 0xA8, 0x9E,
        0x0D, 0x69, 0xB1, 0x3A, 0x86, 0x1C, 0xB0, 0x76, 0xCD, 0x3C, 0xEA, 0x22, 0x32, 0x8D, 0xF2, 0x9C,
        0x54, 0x5F, 0xD5, 0xC8, 0xD3, 0xBD, 0x64, 0x2A, 0xAA, 0x17, 0x46, 0x95, 0xA3, 0x94, 0xFB, 0xBA,
        0xF6, 0x6C, 0x5E, 0x11, 0x8A, 0x63, 0x4D, 0x51, 0xAF, 0x2F, 0x40, 0x42, 0x41, 0x07, 0xDE, 0x4C,
        0xB7, 0xAD, 0x62, 0xB9, 0x2B, 0x60, 0x16, 0xC2, 0xD0, 0xF8, 0xF1, 0x0E, 0x1B, 0xCB, 0xDA, 0xE6,
        0x09, 0x3F, 0x29, 0x68, 0x56, 0xA4, 0x1D, 0x1E, 0x3B, 0x1A, 0xE7, 0x91, 0x59, 0x7A, 0x6E, 0x8E,
        0x81, 0x0B, 0x73, 0xA5, 0x14, 0x6A, 0x3E, 0xFC, 0x20, 0x84, 0x5B, 0x24, 0x9D, 0x75, 0xE1, 0xCE,
        0x79, 0x6D, 0x0C, 0xA1, 0x28, 0x7B, 0xCC, 0xF7, 0x7D, 0x39, 0x4A, 0xBE, 0xFA, 0xAB, 0xD1, 0xC7,
        0x30, 0x01, 0xD2, 0x06, 0x89, 0x49, 0xFD, 0xD9, 0xBB, 0x77, 0xF3, 0x80, 0xE8, 0xA6, 0x05, 0xEC,
        0xBF, 0x34, 0x48, 0x35, 0x5D, 0x93, 0x99, 0x50, 0x43, 0xD7, 0xF5, 0xCF, 0x90, 0x92, 0x2D, 0xB5,
        0x74, 0x72, 0x31, 0x04, 0xB2, 0xDD, 0xE5, 0x0A, 0x58, 0x10, 0x5A, 0x7F, 0xFF, 0xCA, 0x55, 0x37,
        0xB3, 0xB4, 0xC6, 0x21, 0x53, 0x26, 0x2E, 0x67, 0x15, 0xE0, 0xC5, 0x0F, 0x78, 0xC4, 0xEF, 0x2C,
        0x6B, 0xEB, 0x7E, 0x1F, 0x9F, 0x52, 0x25, 0x71, 0x02, 0xFE, 0x85, 0xE9, 0x12, 0xC9, 0xAE, 0x08,
    ),
    "WLD1_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xED, 0x88, 0xE3, 0x98, 0xBC, 0x66, 0xC1, 0x7C, 0xF4, 0xDB, 0x47, 0x96,
        0xF6, 0x6C, 0x5E, 0x11, 0xAF, 0x2F, 0x40, 0x42, 0x41, 0x07, 0xDE, 0x4C, 0x8A, 0x63, 0x4D, 0x51,
        0xC0, 0x9B, 0x22, 0x32, 0x8D, 0xF2, 0x9C, 0x86, 0x1C, 0xB0, 0x76, 0x30, 0x01, 0xD2, 0x06, 0xBB,
        0x77, 0xF3, 0x80, 0x7B, 0xCC, 0xF7, 0xB7, 0xAD, 0x62, 0xB9, 0xD0, 0xF8, 0xF1, 0x0E, 0x1B, 0xCB,
        0x0A, 0x0D, 0x69, 0xB1, 0x3A, 0xCD, 0x3C, 0xEA, 0x87, 0xA8, 0x9E, 0xF9, 0x5C, 0x23, 0xB6, 0x6B,
        0xEB, 0x7E, 0x1F, 0x02, 0xFE, 0x85, 0xE9, 0x12, 0xC9, 0x8E, 0x56, 0xA4, 0x1D, 0x1E, 0xA9, 0x9A,
        0xDF, 0x70, 0x8C, 0x4E, 0x4B, 0xDC, 0xEE, 0x36, 0x8F, 0xC3, 0x21, 0x15, 0xE0, 0xC5, 0x0F, 0x78,
        0xC4, 0xEF, 0x2C, 0x53, 0x26, 0x2E, 0x67, 0x54, 0x5F, 0xD5, 0xC8, 0xAE, 0x08, 0x9F, 0x52, 0x25,
        0x71, 0x09, 0x3F, 0x29, 0x68, 0x3B, 0x1A, 0xE7, 0x91, 0x59, 0x7A, 0x6E, 0x83, 0x82, 0xE4, 0x8B,
        0x79, 0x6D, 0x0C, 0xA1, 0x7D, 0x39, 0x4A, 0xBE, 0xFA, 0xAB, 0xD1, 0xC7, 0x28, 0xAA, 0x17, 0x46,
        0x95, 0xA3, 0x94, 0xFB, 0xBA, 0xD3, 0xBD, 0x64, 0x2A, 0xBF, 0x34, 0x48, 0x35, 0x43, 0x38, 0x27,
        0x19, 0x03, 0x97, 0x65, 0x3D, 0x44, 0xAC, 0xA7, 0x18, 0xA0, 0x61, 0x13, 0xB3, 0xB4, 0xC6, 0xFC,
        0xDA, 0xE6, 0x2B, 0x60, 0x16, 0xC2, 0x81, 0x0B, 0x73, 0xA5, 0x20, 0x84, 0x5B, 0x24, 0x9D, 0x75,
        0xE1, 0xCE, 0x14, 0x6A, 0x3E, 0xE8, 0xA6, 0x05, 0xEC, 0x89, 0x49, 0xFD, 0xD9, 0xD6, 0xD4, 0x45,
        0x6F, 0x4F, 0xB8, 0x33, 0x57, 0xD8, 0xD7, 0xF5, 0xCF, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99,
        0x50, 0x74, 0x72, 0x31, 0x04, 0x58, 0x10, 0x5A, 0x7F, 0xFF, 0xCA, 0x55, 0x37, 0xB2, 0xDD, 0xE5,
    ),
    "WLD1_VER_2": (
        0x00, 0xF0, 0xA2, 0xE2, 0x9D, 0x75, 0xE1, 0xCE, 0x81, 0x0B, 0x73, 0xA5, 0xD8, 0x87, 0xA8, 0x9E,
        0xA3, 0x94, 0xFB, 0xBA, 0xD6, 0xD4, 0x45, 0x6F, 0xFF, 0xCA, 0x55, 0x37, 0x30, 0x01, 0xD2, 0x06,
        0x09, 0x3F, 0x29, 0x68, 0x54, 0x5F, 0xD5, 0xC8, 0x79, 0x6D, 0x0C, 0xA1, 0xF6, 0x6C, 0x5E, 0x11,
        0x74, 0x72, 0x31, 0x04, 0xC0, 0x9B, 0x38, 0x27, 0xB7, 0xAD, 0x62, 0xB9, 0xEE, 0x36, 0x8F, 0xC3,
        0x78, 0xC4, 0xEF, 0x2C, 0x90, 0x92, 0x2D, 0xB5, 0xB3, 0xB4, 0xC6, 0x21, 0x12, 0xC9, 0xAE, 0x08,
        0xE8, 0xA6, 0x05, 0xEC, 0x3D, 0x44, 0xAC, 0xA7, 0x6B, 0xEB, 0x7E, 0x1F, 0xBF, 0x34, 0x48, 0x35,
        0x59, 0x7A, 0x6E, 0x8E, 0x32, 0x8D, 0xF2, 0x9C, 0x0D, 0x69, 0xB1, 0x3A, 0xA9, 0x9A, 0xDF, 0x70,
        0x1B, 0xCB, 0xDA, 0xE6, 0xFA, 0xAB, 0xD1, 0xC7, 0x41, 0x07, 0xDE, 0x4C, 0xBC, 0x66, 0xC1, 0x7C,
        0xED, 0x88, 0xE3, 0x98, 0x14, 0x6A, 0x3E, 0xFC, 0x20, 0x84, 0x5B, 0x24, 0xF9, 0x5C, 0x23, 0xB6,
        0xD3, 0xBD, 0x64, 0x2A, 0x4F, 0xB8, 0x33, 0x57, 0xB2, 0xDD, 0xE5, 0x0A, 0xBB, 0x77, 0xF3, 0x80,
        0x3B, 0x1A, 0xE7, 0x91, 0xAA, 0x17, 0x46, 0x95, 0x7D, 0x39, 0x4A, 0xBE, 0xAF, 0x2F, 0x40, 0x42,
        0x58, 0x10, 0x5A, 0x7F, 0x19, 0x03, 0x97, 0x65, 0xD0, 0xF8, 0xF1, 0x0E, 0x83, 0x82, 0xE4, 0x8B,
        0x53, 0x26, 0x2E, 0x67, 0x5D, 0x93, 0x99, 0x50, 0x15, 0xE0, 0xC5, 0x0F, 0x9F, 0x52, 0x25, 0x71,
        0x89, 0x49, 0xFD, 0xD9, 0x18, 0xA0, 0x61, 0x13, 0x02, 0xFE, 0x85, 0xE9, 0x43, 0xD7, 0xF5, 0xCF,
        0x56, 0xA4, 0x1D, 0x1E, 0x86, 0x1C, 0xB0, 0x76, 0xCD, 0x3C, 0xEA, 0x22, 0x8C, 0x4E, 0x4B, 0xDC,
        0x2B, 0x60, 0x16, 0xC2, 0x28, 0x7B, 0xCC, 0xF7, 0x8A, 0x63, 0x4D, 0x51, 0xF4, 0xDB, 0x47, 0x96,
    ),
    "WLD1_VER_3": (
        0x00, 0xF0, 0xA2, 0xE2, 0xF4, 0xDB, 0x47, 0x96, 0xBC, 0x66, 0xC1, 0x7C, 0xED, 0x88, 0xE3, 0x98,
        0x9D, 0x75, 0xE1, 0xCE, 0x8A, 0x63, 0x4D, 0x51, 0x41, 0x07, 0xDE, 0x4C, 0x14, 0x6A, 0x3E, 0xFC,
        0x81, 0x0B, 0x73, 0xA5, 0x28, 0x7B, 0xCC, 0xF7, 0xFA, 0xAB, 0xD1, 0xC7, 0x20, 0x84, 0x5B, 0x24,
        0xD8, 0x87, 0xA8, 0x9E, 0x2B, 0x60, 0x16, 0xC2, 0x1B, 0xCB, 0xDA, 0xE6, 0xF9, 0x5C, 0x23, 0xB6,
        0xA3, 0x94, 0xFB, 0xBA, 0x8C, 0x4E, 0x4B, 0xDC, 0xA9, 0x9A, 0xDF, 0x70, 0xD3, 0xBD, 0x64, 0x2A,
        0xD6, 0xD4, 0x45, 0x6F, 0xCD, 0x3C, 0xEA, 0x22, 0x0D, 0x69, 0xB1, 0x3A, 0x4F, 0xB8, 0x33, 0x57,
        0xFF, 0xCA, 0x55, 0x37, 0x86, 0x1C, 0xB0, 0x76, 0x32, 0x8D, 0xF2, 0x9C, 0xB2, 0xDD, 0xE5, 0x0A,
        0x30, 0x01, 0xD2, 0x06, 0x56, 0xA4, 0x1D, 0x1E, 0x59, 0x7A, 0x6E, 0x8E, 0xBB, 0x77, 0xF3, 0x80,
        0x09, 0x3F, 0x29, 0x68, 0x43, 0xD7, 0xF5, 0xCF, 0xBF, 0x34, 0x48, 0x35, 0x3B, 0x1A, 0xE7, 0x91,
        0x54, 0x5F, 0xD5, 0xC8, 0x02, 0xFE, 0x85, 0xE9, 0x6B, 0xEB, 0x7E, 0x1F, 0xAA, 0x17, 0x46, 0x95,
        0x79, 0x6D, 0x0C, 0xA1, 0x18, 0xA0, 0x61, 0x13, 0x3D, 0x44, 0xAC, 0xA7, 0x7D, 0x39, 0x4A, 0xBE,
        0xF6, 0x6C, 0x5E, 0x11, 0x89, 0x49, 0xFD, 0xD9, 0xE8, 0xA6, 0x05, 0xEC, 0xAF, 0x2F, 0x40, 0x42,
        0x74, 0x72, 0x31, 0x04, 0x9F, 0x52, 0x25, 0x71, 0x12, 0xC9, 0xAE, 0x08, 0x58, 0x10, 0x5A, 0x7F,
        0xC0, 0x9B, 0x38, 0x27, 0x15, 0xE0, 0xC5, 0x0F, 0xB3, 0xB4, 0xC6, 0x21, 0x19, 0x03, 0x97, 0x65,
        0xB7, 0xAD, 0x62, 0xB9, 0x5D, 0x93, 0x99, 0x50, 0x90, 0x92, 0x2D, 0xB5, 0xD0, 0xF8, 0xF1, 0x0E,
        0xEE, 0x36, 0x8F, 0xC3, 0x53, 0x26, 0x2E, 0x67, 0x78, 0xC4, 0xEF, 0x2C, 0x83, 0x82, 0xE4, 0x8B,
    ),
    "WLD1_VER_4": (
        0x00, 0xF0, 0xA2, 0xE2, 0x02, 0xFE, 0x85, 0xE9, 0x3B, 0x1A, 0xE7, 0x91, 0x43, 0xD7, 0xF5, 0xCF,
        0x83, 0x82, 0xE4, 0x8B, 0xBB, 0x77, 0xF3, 0x80, 0x56, 0xA4, 0x1D, 0x1E, 0xB2, 0xDD, 0xE5, 0x0A,
        0x53, 0x26, 0x2E, 0x67, 0x86, 0x1C, 0xB0, 0x76, 0x4F, 0xB8, 0x33, 0x57, 0xCD, 0x3C, 0xEA, 0x22,
        0xD0, 0xF8, 0xF1, 0x0E, 0xD3, 0xBD, 0x64, 0x2A, 0x8C, 0x4E, 0x4B, 0xDC, 0xF9, 0x5C, 0x23, 0xB6,
        0x5D, 0x93, 0x99, 0x50, 0x2B, 0x60, 0x16, 0xC2, 0x20, 0x84, 0x5B, 0x24, 0x28, 0x7B, 0xCC, 0xF7,
        0x19, 0x03, 0x97, 0x65, 0x14, 0x6A, 0x3E, 0xFC, 0x8A, 0x63, 0x4D, 0x51, 0xED, 0x88, 0xE3, 0x98,
        0x15, 0xE0, 0xC5, 0x0F, 0xF4, 0xDB, 0x47, 0x96, 0x9D, 0x75, 0xE1, 0xCE, 0x09, 0x3F, 0x29, 0x68,
        0x58, 0x10, 0x5A, 0x7F, 0x41, 0x07, 0xDE, 0x4C, 0x0D, 0x69, 0xB1, 0x3A, 0x79, 0x6D, 0x0C, 0xA1,
        0x9F, 0x52, 0x25, 0x71, 0x1B, 0xCB, 0xDA, 0xE6, 0x30, 0x01, 0xD2, 0x06, 0x3D, 0x44, 0xAC, 0xA7,
        0xAF, 0x2F, 0x40, 0x42, 0xA3, 0x94, 0xFB, 0xBA, 0x59, 0x7A, 0x6E, 0x8E, 0xF6, 0x6C, 0x5E, 0x11,
        0x89, 0x49, 0xFD, 0xD9, 0xFA, 0xAB, 0xD1, 0xC7, 0xA9, 0x9A, 0xDF, 0x70, 0xE8, 0xA6, 0x05, 0xEC,
        0x7D, 0x39, 0x4A, 0xBE, 0x81, 0x0B, 0x73, 0xA5, 0xD6, 0xD4, 0x45, 0x6F, 0x74, 0x72, 0x31, 0x04,
        0x18, 0xA0, 0x61, 0x13, 0xD8, 0x87, 0xA8, 0x9E, 0xFF, 0xCA, 0x55, 0x37, 0x12, 0xC9, 0xAE, 0x08,
        0xAA, 0x17, 0x46, 0x95, 0xBC, 0x66, 0xC1, 0x7C, 0x32, 0x8D, 0xF2, 0x9C, 0xC0, 0x9B, 0x38, 0x27,
        0xBF, 0x34, 0x48, 0x35, 0x54, 0x5F, 0xD5, 0xC8, 0x6B, 0xEB, 0x7E, 0x1F, 0xB3, 0xB4, 0xC6, 0x21,
        0xB7, 0xAD, 0x62, 0xB9, 0x90, 0x92, 0x2D, 0xB5, 0xEE, 0x36, 0x8F, 0xC3, 0x78, 0xC4, 0xEF, 0x2C,
    ),
    "2021_EFFECT_GROUP_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x12, 0xC9, 0xAE, 0x08, 0x1B, 0xCB, 0xDA, 0xE6, 0x56, 0xA4, 0x1D, 0x1E,
        0xF4, 0xDB, 0x47, 0x96, 0x3B, 0x1A, 0xE7, 0x91, 0xD0, 0xF8, 0xF1, 0x0E, 0x14, 0x6A, 0x3E, 0xFC,
        0xED, 0x88, 0xE3, 0x98, 0x02, 0xFE, 0x85, 0xE9, 0xA3, 0x94, 0xFB, 0xBA, 0x89, 0x49, 0xFD, 0xD9,
        0xBC, 0x66, 0xC1, 0x7C, 0x43, 0xD7, 0xF5, 0xCF, 0xAA, 0x17, 0x46, 0x95, 0x30, 0x01, 0xD2, 0x06,
        0xC0, 0x9B, 0x38, 0x27, 0x9F, 0x52, 0x25, 0x71, 0x2B, 0x60, 0x16, 0xC2, 0x59, 0x7A, 0x6E, 0x8E,
        0x18, 0xA0, 0x61, 0x13, 0xFF, 0xCA, 0x55, 0x37, 0xB7, 0xAD, 0x62, 0xB9, 0x28, 0x7B, 0xCC, 0xF7,
        0x19, 0x03, 0x97, 0x65, 0x6B, 0xEB, 0x7E, 0x1F, 0xD3, 0xBD, 0x64, 0x2A, 0xBB, 0x77, 0xF3, 0x80,
        0x3D, 0x44, 0xAC, 0xA7, 0xB3, 0xB4, 0xC6, 0x21, 0x54, 0x5F, 0xD5, 0xC8, 0x20, 0x84, 0x5B, 0x24,
        0xA9, 0x9A, 0xDF, 0x70, 0x78, 0xC4, 0xEF, 0x2C, 0x41, 0x07, 0xDE, 0x4C, 0x79, 0x6D, 0x0C, 0xA1,
        0x83, 0x82, 0xE4, 0x8B, 0x53, 0x26, 0x2E, 0x67, 0xAF, 0x2F, 0x40, 0x42, 0xFA, 0xAB, 0xD1, 0xC7,
        0x8C, 0x4E, 0x4B, 0xDC, 0x15, 0xE0, 0xC5, 0x0F, 0x32, 0x8D, 0xF2, 0x9C, 0xE8, 0xA6, 0x05, 0xEC,
        0xEE, 0x36, 0x8F, 0xC3, 0x74, 0x72, 0x31, 0x04, 0xCD, 0x3C, 0xEA, 0x22, 0x09, 0x3F, 0x29, 0x68,
        0xD6, 0xD4, 0x45, 0x6F, 0xBF, 0x34, 0x48, 0x35, 0x8A, 0x63, 0x4D, 0x51, 0x9D, 0x75, 0xE1, 0xCE,
        0xF9, 0x5C, 0x23, 0xB6, 0x81, 0x0B, 0x73, 0xA5, 0xF6, 0x6C, 0x5E, 0x11, 0x7D, 0x39, 0x4A, 0xBE,
        0x4F, 0xB8, 0x33, 0x57, 0x5D, 0x93, 0x99, 0x50, 0x0D, 0x69, 0xB1, 0x3A, 0xB2, 0xDD, 0xE5, 0x0A,
        0xD8, 0x87, 0xA8, 0x9E, 0x90, 0x92, 0x2D, 0xB5, 0x86, 0x1C, 0xB0, 0x76, 0x58, 0x10, 0x5A, 0x7F,
    ),
    "2021_WLD1_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x37, 0xB2, 0xDD, 0xE5, 0x87, 0xA8, 0x9E, 0xF9, 0xEC, 0x89, 0x49, 0xFD,
        0xED, 0x88, 0xE3, 0x98, 0xB3, 0xB4, 0xC6, 0xFC, 0x08, 0x9F, 0x52, 0x25, 0x68, 0x3B, 0x1A, 0xE7,
        0xBC, 0x66, 0xC1, 0x7C, 0x7F, 0xFF, 0xCA, 0x55, 0x5F, 0xD5, 0xC8, 0xAE, 0x71, 0x09, 0x3F, 0x29,
        0xF4, 0xDB, 0x47, 0x96, 0x3D, 0x44, 0xAC, 0xA7, 0xC9, 0x8E, 0x56, 0xA4, 0xE1, 0xCE, 0x14, 0x6A,
        0xF6, 0x6C, 0x5E, 0x11, 0x04, 0x58, 0x10, 0x5A, 0x26, 0x2E, 0x67, 0x54, 0x91, 0x59, 0x7A, 0x6E,
        0xAF, 0x2F, 0x40, 0x42, 0x35, 0x43, 0x38, 0x27, 0xC4, 0xEF, 0x2C, 0x53, 0x16, 0xC2, 0x81, 0x0B,
        0x41, 0x07, 0xDE, 0x4C, 0x50, 0x74, 0x72, 0x31, 0x3A, 0xCD, 0x3C, 0xEA, 0xFA, 0xAB, 0xD1, 0xC7,
        0x8A, 0x63, 0x4D, 0x51, 0xBA, 0xD3, 0xBD, 0x64, 0xE0, 0xC5, 0x0F, 0x78, 0xDA, 0xE6, 0x2B, 0x60,
        0xC0, 0x9B, 0x22, 0x32, 0xB5, 0x5D, 0x93, 0x99, 0x8F, 0xC3, 0x21, 0x15, 0x73, 0xA5, 0x20, 0x84,
        0x8D, 0xF2, 0x9C, 0x86, 0x83, 0x82, 0xE4, 0x8B, 0xFE, 0x85, 0xE9, 0x12, 0x2A, 0xBF, 0x34, 0x48,
        0x1C, 0xB0, 0x76, 0x30, 0xCF, 0x90, 0x92, 0x2D, 0x4B, 0xDC, 0xEE, 0x36, 0x18, 0xA0, 0x61, 0x13,
        0x01, 0xD2, 0x06, 0xBB, 0x28, 0xAA, 0x17, 0x46, 0xDF, 0x70, 0x8C, 0x4E, 0x5B, 0x24, 0x9D, 0x75,
        0x77, 0xF3, 0x80, 0x7B, 0x57, 0xD8, 0xD7, 0xF5, 0x5C, 0x23, 0xB6, 0x6B, 0x95, 0xA3, 0x94, 0xFB,
        0xCC, 0xF7, 0xB7, 0xAD, 0x79, 0x6D, 0x0C, 0xA1, 0x1D, 0x1E, 0xA9, 0x9A, 0x19, 0x03, 0x97, 0x65,
        0x62, 0xB9, 0xD0, 0xF8, 0x6F, 0x4F, 0xB8, 0x33, 0xEB, 0x7E, 0x1F, 0x02, 0x3E, 0xE8, 0xA6, 0x05,
        0xF1, 0x0E, 0x1B, 0xCB, 0x7D, 0x39, 0x4A, 0xBE, 0x0A, 0x0D, 0x69, 0xB1, 0xD9, 0xD6, 0xD4, 0x45,
    ),
    "SKIN_CONTAINER_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xF4, 0xDB, 0x47, 0x96, 0xAF, 0x2F, 0x40, 0x42, 0x41, 0x07, 0xDE, 0x4C,
        0xC0, 0x9B, 0x38, 0x27, 0x19, 0x03, 0x97, 0x65, 0x18, 0xA0, 0x61, 0x13, 0xBC, 0x66, 0xC1, 0x7C,
        0x7D, 0x39, 0x4A, 0xBE, 0xFA, 0xAB, 0xD1, 0xC7, 0x83, 0x82, 0xE4, 0x8B, 0xA9, 0x9A, 0xDF, 0x70,
        0x14, 0x6A, 0x3E, 0xFC, 0x8C, 0x4E, 0x4B, 0xDC, 0xD0, 0xF8, 0xF1, 0x0E, 0x28, 0x7B, 0xCC, 0xF7,
        0x12, 0xC9, 0xAE, 0x08, 0x02, 0xFE, 0x85, 0xE9, 0x09, 0x3F, 0x29, 0x68, 0x56, 0xA4, 0x1D, 0x1E,
        0x54, 0x5F, 0xD5, 0xC8, 0xAA, 0x17, 0x46, 0x95, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99, 0x50,
        0x3D, 0x44, 0xAC, 0xA7, 0x32, 0x8D, 0xF2, 0x9C, 0x78, 0xC4, 0xEF, 0x2C, 0x74, 0x72, 0x31, 0x04,
        0xF6, 0x6C, 0x5E, 0x11, 0x8A, 0x63, 0x4D, 0x51, 0xED, 0x88, 0xE3, 0x98, 0x15, 0xE0, 0xC5, 0x0F,
        0x53, 0x26, 0x2E, 0x67, 0xD3, 0xBD, 0x64, 0x2A, 0xB3, 0xB4, 0xC6, 0x21, 0x43, 0xD7, 0xF5, 0xCF,
        0xB7, 0xAD, 0x62, 0xB9, 0x79, 0x6D, 0x0C, 0xA1, 0x9D, 0x75, 0xE1, 0xCE, 0xEE, 0x36, 0x8F, 0xC3,
        0x1B, 0xCB, 0xDA, 0xE6, 0x2B, 0x60, 0x16, 0xC2, 0x81, 0x0B, 0x73, 0xA5, 0x20, 0x84, 0x5B, 0x24,
        0x6B, 0xEB, 0x7E, 0x1F, 0x9F, 0x52, 0x25, 0x71, 0x59, 0x7A, 0x6E, 0x8E, 0x3B, 0x1A, 0xE7, 0x91,
        0xF9, 0x5C, 0x23, 0xB6, 0x58, 0x10, 0x5A, 0x7F, 0xBB, 0x77, 0xF3, 0x80, 0x86, 0x1C, 0xB0, 0x76,
        0x4F, 0xB8, 0x33, 0x57, 0xD6, 0xD4, 0x45, 0x6F, 0x89, 0x49, 0xFD, 0xD9, 0xE8, 0xA6, 0x05, 0xEC,
        0xA3, 0x94, 0xFB, 0xBA, 0xB2, 0xDD, 0xE5, 0x0A, 0xBF, 0x34, 0x48, 0x35, 0xCD, 0x3C, 0xEA, 0x22,
        0x30, 0x01, 0xD2, 0x06, 0x0D, 0x69, 0xB1, 0x3A, 0xD8, 0x87, 0xA8, 0x9E, 0xFF, 0xCA, 0x55, 0x37,
    ),
    "SKIN_CONTAINER_VER_2": (
        0x00, 0xF0, 0xA2, 0xE2, 0x7D, 0x39, 0x4A, 0xBE, 0xD0, 0xF8, 0xF1, 0x0E, 0xD6, 0xD4, 0x45, 0x6F,
        0xFA, 0xAB, 0xD1, 0xC7, 0x83, 0x82, 0xE4, 0x8B, 0x2B, 0x60, 0x16, 0xC2, 0x4F, 0xB8, 0x33, 0x57,
        0xE8, 0xA6, 0x05, 0xEC, 0x30, 0x01, 0xD2, 0x06, 0x59, 0x7A, 0x6E, 0x8E, 0xB3, 0xB4, 0xC6, 0x21,
        0xF6, 0x6C, 0x5E, 0x11, 0xBC, 0x66, 0xC1, 0x7C, 0x54, 0x5F, 0xD5, 0xC8, 0x02, 0xFE, 0x85, 0xE9,
        0xAF, 0x2F, 0x40, 0x42, 0x53, 0x26, 0x2E, 0x67, 0x32, 0x8D, 0xF2, 0x9C, 0x8A, 0x63, 0x4D, 0x51,
        0x74, 0x72, 0x31, 0x04, 0xBB, 0x77, 0xF3, 0x80, 0xD8, 0x87, 0xA8, 0x9E, 0x09, 0x3F, 0x29, 0x68,
        0xB7, 0xAD, 0x62, 0xB9, 0x86, 0x1C, 0xB0, 0x76, 0x20, 0x84, 0x5B, 0x24, 0xB2, 0xDD, 0xE5, 0x0A,
        0xEE, 0x36, 0x8F, 0xC3, 0x9F, 0x52, 0x25, 0x71, 0x3D, 0x44, 0xAC, 0xA7, 0x81, 0x0B, 0x73, 0xA5,
        0xED, 0x88, 0xE3, 0x98, 0xD3, 0xBD, 0x64, 0x2A, 0x89, 0x49, 0xFD, 0xD9, 0x18, 0xA0, 0x61, 0x13,
        0x78, 0xC4, 0xEF, 0x2C, 0x9D, 0x75, 0xE1, 0xCE, 0xC0, 0x9B, 0x38, 0x27, 0xFF, 0xCA, 0x55, 0x37,
        0x15, 0xE0, 0xC5, 0x0F, 0x1B, 0xCB, 0xDA, 0xE6, 0x56, 0xA4, 0x1D, 0x1E, 0x41, 0x07, 0xDE, 0x4C,
        0x8C, 0x4E, 0x4B, 0xDC, 0x90, 0x92, 0x2D, 0xB5, 0xA3, 0x94, 0xFB, 0xBA, 0xCD, 0x3C, 0xEA, 0x22,
        0xA9, 0x9A, 0xDF, 0x70, 0x43, 0xD7, 0xF5, 0xCF, 0x14, 0x6A, 0x3E, 0xFC, 0x79, 0x6D, 0x0C, 0xA1,
        0x6B, 0xEB, 0x7E, 0x1F, 0xAA, 0x17, 0x46, 0x95, 0x3B, 0x1A, 0xE7, 0x91, 0x58, 0x10, 0x5A, 0x7F,
        0x19, 0x03, 0x97, 0x65, 0x0D, 0x69, 0xB1, 0x3A, 0x5D, 0x93, 0x99, 0x50, 0xF9, 0x5C, 0x23, 0xB6,
        0x28, 0x7B, 0xCC, 0xF7, 0xBF, 0x34, 0x48, 0x35, 0xF4, 0xDB, 0x47, 0x96, 0x12, 0xC9, 0xAE, 0x08,
    ),
    "SKIN_PIECE_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xF4, 0xDB, 0x47, 0x96, 0xAF, 0x2F, 0x40, 0x42, 0x41, 0x07, 0xDE, 0x4C,
        0x12, 0xC9, 0xAE, 0x08, 0x02, 0xFE, 0x85, 0xE9, 0x09, 0x3F, 0x29, 0x68, 0x56, 0xA4, 0x1D, 0x1E,
        0x30, 0x01, 0xD2, 0x06, 0x0D, 0x69, 0xB1, 0x3A, 0xD8, 0x87, 0xA8, 0x9E, 0xFF, 0xCA, 0x55, 0x37,
        0x7D, 0x39, 0x4A, 0xBE, 0xFA, 0xAB, 0xD1, 0xC7, 0x83, 0x82, 0xE4, 0x8B, 0xA9, 0x9A, 0xDF, 0x70,
        0xC0, 0x9B, 0x38, 0x27, 0x19, 0x03, 0x97, 0x65, 0x18, 0xA0, 0x61, 0x13, 0xBC, 0x66, 0xC1, 0x7C,
        0x4F, 0xB8, 0x33, 0x57, 0xD6, 0xD4, 0x45, 0x6F, 0x89, 0x49, 0xFD, 0xD9, 0xE8, 0xA6, 0x05, 0xEC,
        0xA3, 0x94, 0xFB, 0xBA, 0xB2, 0xDD, 0xE5, 0x0A, 0xBF, 0x34, 0x48, 0x35, 0xCD, 0x3C, 0xEA, 0x22,
        0xF9, 0x5C, 0x23, 0xB6, 0x58, 0x10, 0x5A, 0x7F, 0xBB, 0x77, 0xF3, 0x80, 0x86, 0x1C, 0xB0, 0x76,
        0xB7, 0xAD, 0x62, 0xB9, 0x79, 0x6D, 0x0C, 0xA1, 0x9D, 0x75, 0xE1, 0xCE, 0xEE, 0x36, 0x8F, 0xC3,
        0x1B, 0xCB, 0xDA, 0xE6, 0x2B, 0x60, 0x16, 0xC2, 0x81, 0x0B, 0x73, 0xA5, 0x20, 0x84, 0x5B, 0x24,
        0x6B, 0xEB, 0x7E, 0x1F, 0x9F, 0x52, 0x25, 0x71, 0x59, 0x7A, 0x6E, 0x8E, 0x3B, 0x1A, 0xE7, 0x91,
        0xF6, 0x6C, 0x5E, 0x11, 0x8A, 0x63, 0x4D, 0x51, 0xED, 0x88, 0xE3, 0x98, 0x15, 0xE0, 0xC5, 0x0F,
        0x14, 0x6A, 0x3E, 0xFC, 0x8C, 0x4E, 0x4B, 0xDC, 0xD0, 0xF8, 0xF1, 0x0E, 0x28, 0x7B, 0xCC, 0xF7,
        0x54, 0x5F, 0xD5, 0xC8, 0xAA, 0x17, 0x46, 0x95, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99, 0x50,
        0x53, 0x26, 0x2E, 0x67, 0xD3, 0xBD, 0x64, 0x2A, 0xB3, 0xB4, 0xC6, 0x21, 0x43, 0xD7, 0xF5, 0xCF,
        0x3D, 0x44, 0xAC, 0xA7, 0x32, 0x8D, 0xF2, 0x9C, 0x78, 0xC4, 0xEF, 0x2C, 0x74, 0x72, 0x31, 0x04,
    ),
    "ANI_BIN_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xBC, 0x66, 0xC1, 0x7C, 0xF4, 0xDB, 0x47, 0x96, 0xED, 0x88, 0xE3, 0x98,
        0x74, 0x72, 0x31, 0x04, 0xFF, 0xCA, 0x55, 0x37, 0xB2, 0xDD, 0xE5, 0x0A, 0x58, 0x10, 0x5A, 0x7F,
        0xD6, 0xD4, 0x45, 0x6F, 0xD8, 0x87, 0xA8, 0x9E, 0xF9, 0x5C, 0x23, 0xB6, 0x4F, 0xB8, 0x33, 0x57,
        0x6B, 0xEB, 0x7E, 0x1F, 0x12, 0xC9, 0xAE, 0x08, 0x9F, 0x52, 0x25, 0x71, 0x02, 0xFE, 0x85, 0xE9,
        0xA9, 0x9A, 0xDF, 0x70, 0xEE, 0x36, 0x8F, 0xC3, 0x83, 0x82, 0xE4, 0x8B, 0x8C, 0x4E, 0x4B, 0xDC,
        0x0D, 0x69, 0xB1, 0x3A, 0x32, 0x8D, 0xF2, 0x9C, 0x86, 0x1C, 0xB0, 0x76, 0xCD, 0x3C, 0xEA, 0x22,
        0x54, 0x5F, 0xD5, 0xC8, 0xA3, 0x94, 0xFB, 0xBA, 0xD3, 0xBD, 0x64, 0x2A, 0xAA, 0x17, 0x46, 0x95,
        0x09, 0x3F, 0x29, 0x68, 0x59, 0x7A, 0x6E, 0x8E, 0x56, 0xA4, 0x1D, 0x1E, 0x3B, 0x1A, 0xE7, 0x91,
        0xB7, 0xAD, 0x62, 0xB9, 0x1B, 0xCB, 0xDA, 0xE6, 0x2B, 0x60, 0x16, 0xC2, 0xD0, 0xF8, 0xF1, 0x0E,
        0xBF, 0x34, 0x48, 0x35, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99, 0x50, 0x43, 0xD7, 0xF5, 0xCF,
        0x30, 0x01, 0xD2, 0x06, 0xE8, 0xA6, 0x05, 0xEC, 0x89, 0x49, 0xFD, 0xD9, 0xBB, 0x77, 0xF3, 0x80,
        0x81, 0x0B, 0x73, 0xA5, 0x9D, 0x75, 0xE1, 0xCE, 0x14, 0x6A, 0x3E, 0xFC, 0x20, 0x84, 0x5B, 0x24,
        0xB3, 0xB4, 0xC6, 0x21, 0x78, 0xC4, 0xEF, 0x2C, 0x53, 0x26, 0x2E, 0x67, 0x15, 0xE0, 0xC5, 0x0F,
        0xF6, 0x6C, 0x5E, 0x11, 0x41, 0x07, 0xDE, 0x4C, 0x8A, 0x63, 0x4D, 0x51, 0xAF, 0x2F, 0x40, 0x42,
        0xC0, 0x9B, 0x38, 0x27, 0x3D, 0x44, 0xAC, 0xA7, 0x18, 0xA0, 0x61, 0x13, 0x19, 0x03, 0x97, 0x65,
        0x79, 0x6D, 0x0C, 0xA1, 0xFA, 0xAB, 0xD1, 0xC7, 0x28, 0x7B, 0xCC, 0xF7, 0x7D, 0x39, 0x4A, 0xBE,
    ),
    "2021_SKIN_PIECE_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x74, 0x72, 0x31, 0x04, 0x86, 0x1C, 0xB0, 0x76, 0xB7, 0xAD, 0x62, 0xB9,
        0xF4, 0xDB, 0x47, 0x96, 0x78, 0xC4, 0xEF, 0x2C, 0x89, 0x49, 0xFD, 0xD9, 0x9F, 0x52, 0x25, 0x71,
        0xAF, 0x2F, 0x40, 0x42, 0x32, 0x8D, 0xF2, 0x9C, 0xBB, 0x77, 0xF3, 0x80, 0x79, 0x6D, 0x0C, 0xA1,
        0x12, 0xC9, 0xAE, 0x08, 0x43, 0xD7, 0xF5, 0xCF, 0x58, 0x10, 0x5A, 0x7F, 0x9D, 0x75, 0xE1, 0xCE,
        0x02, 0xFE, 0x85, 0xE9, 0xB3, 0xB4, 0xC6, 0x21, 0x56, 0xA4, 0x1D, 0x1E, 0x53, 0x26, 0x2E, 0x67,
        0x09, 0x3F, 0x29, 0x68, 0xD3, 0xBD, 0x64, 0x2A, 0xF9, 0x5C, 0x23, 0xB6, 0xEE, 0x36, 0x8F, 0xC3,
        0x30, 0x01, 0xD2, 0x06, 0x5D, 0x93, 0x99, 0x50, 0xCD, 0x3C, 0xEA, 0x22, 0x1B, 0xCB, 0xDA, 0xE6,
        0x0D, 0x69, 0xB1, 0x3A, 0x90, 0x92, 0x2D, 0xB5, 0x18, 0xA0, 0x61, 0x13, 0x8A, 0x63, 0x4D, 0x51,
        0xD8, 0x87, 0xA8, 0x9E, 0xAA, 0x17, 0x46, 0x95, 0xBF, 0x34, 0x48, 0x35, 0x2B, 0x60, 0x16, 0xC2,
        0xFF, 0xCA, 0x55, 0x37, 0x54, 0x5F, 0xD5, 0xC8, 0xBC, 0x66, 0xC1, 0x7C, 0xF6, 0x6C, 0x5E, 0x11,
        0x7D, 0x39, 0x4A, 0xBE, 0x28, 0x7B, 0xCC, 0xF7, 0xB2, 0xDD, 0xE5, 0x0A, 0x81, 0x0B, 0x73, 0xA5,
        0xFA, 0xAB, 0xD1, 0xC7, 0xD0, 0xF8, 0xF1, 0x0E, 0x4F, 0xB8, 0x33, 0x57, 0x3B, 0x1A, 0xE7, 0x91,
        0x83, 0x82, 0xE4, 0x8B, 0x8C, 0x4E, 0x4B, 0xDC, 0xA3, 0x94, 0xFB, 0xBA, 0x20, 0x84, 0x5B, 0x24,
        0xA9, 0x9A, 0xDF, 0x70, 0x14, 0x6A, 0x3E, 0xFC, 0xD6, 0xD4, 0x45, 0x6F, 0x59, 0x7A, 0x6E, 0x8E,
        0xC0, 0x9B, 0x38, 0x27, 0x15, 0xE0, 0xC5, 0x0F, 0xE8, 0xA6, 0x05, 0xEC, 0x6B, 0xEB, 0x7E, 0x1F,
        0x19, 0x03, 0x97, 0x65, 0xED, 0x88, 0xE3, 0x98, 0x41, 0x07, 0xDE, 0x4C, 0x3D, 0x44, 0xAC, 0xA7,
    ),
    "2021_SKIN_CHAR_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xFF, 0xCA, 0x55, 0x37, 0x15, 0xE0, 0xC5, 0x0F, 0x53, 0x26, 0x2E, 0x67,
        0xF4, 0xDB, 0x47, 0x96, 0x58, 0x10, 0x5A, 0x7F, 0x02, 0xFE, 0x85, 0xE9, 0x1B, 0xCB, 0xDA, 0xE6,
        0xAF, 0x2F, 0x40, 0x42, 0xD8, 0x87, 0xA8, 0x9E, 0xED, 0x88, 0xE3, 0x98, 0xB3, 0xB4, 0xC6, 0x21,
        0x41, 0x07, 0xDE, 0x4C, 0xF9, 0x5C, 0x23, 0xB6, 0x3D, 0x44, 0xAC, 0xA7, 0x86, 0x1C, 0xB0, 0x76,
        0xC0, 0x9B, 0x38, 0x27, 0x0D, 0x69, 0xB1, 0x3A, 0x8A, 0x63, 0x4D, 0x51, 0xD3, 0xBD, 0x64, 0x2A,
        0x19, 0x03, 0x97, 0x65, 0x3B, 0x1A, 0xE7, 0x91, 0x09, 0x3F, 0x29, 0x68, 0x89, 0x49, 0xFD, 0xD9,
        0x18, 0xA0, 0x61, 0x13, 0x30, 0x01, 0xD2, 0x06, 0xF6, 0x6C, 0x5E, 0x11, 0x9F, 0x52, 0x25, 0x71,
        0xBC, 0x66, 0xC1, 0x7C, 0x43, 0xD7, 0xF5, 0xCF, 0x56, 0xA4, 0x1D, 0x1E, 0x2B, 0x60, 0x16, 0xC2,
        0x7D, 0x39, 0x4A, 0xBE, 0xCD, 0x3C, 0xEA, 0x22, 0x74, 0x72, 0x31, 0x04, 0x59, 0x7A, 0x6E, 0x8E,
        0xFA, 0xAB, 0xD1, 0xC7, 0xB7, 0xAD, 0x62, 0xB9, 0x54, 0x5F, 0xD5, 0xC8, 0xD6, 0xD4, 0x45, 0x6F,
        0x83, 0x82, 0xE4, 0x8B, 0xBF, 0x34, 0x48, 0x35, 0x78, 0xC4, 0xEF, 0x2C, 0xBB, 0x77, 0xF3, 0x80,
        0xA9, 0x9A, 0xDF, 0x70, 0x79, 0x6D, 0x0C, 0xA1, 0xAA, 0x17, 0x46, 0x95, 0x81, 0x0B, 0x73, 0xA5,
        0x14, 0x6A, 0x3E, 0xFC, 0xB2, 0xDD, 0xE5, 0x0A, 0x32, 0x8D, 0xF2, 0x9C, 0x6B, 0xEB, 0x7E, 0x1F,
        0x8C, 0x4E, 0x4B, 0xDC, 0x9D, 0x75, 0xE1, 0xCE, 0x90, 0x92, 0x2D, 0xB5, 0x4F, 0xB8, 0x33, 0x57,
        0xD0, 0xF8, 0xF1, 0x0E, 0xA3, 0x94, 0xFB, 0xBA, 0x5D, 0x93, 0x99, 0x50, 0x20, 0x84, 0x5B, 0x24,
        0x28, 0x7B, 0xCC, 0xF7, 0xEE, 0x36, 0x8F, 0xC3, 0x12, 0xC9, 0xAE, 0x08, 0xE8, 0xA6, 0x05, 0xEC,
    ),
    "2021_ANI_BIN_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x7D, 0x39, 0x4A, 0xBE, 0xD3, 0xBD, 0x64, 0x2A, 0xBF, 0x34, 0x48, 0x35,
        0xBC, 0x66, 0xC1, 0x7C, 0x28, 0x7B, 0xCC, 0xF7, 0x32, 0x8D, 0xF2, 0x9C, 0xF6, 0x6C, 0x5E, 0x11,
        0xF4, 0xDB, 0x47, 0x96, 0x53, 0x26, 0x2E, 0x67, 0xEE, 0x36, 0x8F, 0xC3, 0x8A, 0x63, 0x4D, 0x51,
        0xED, 0x88, 0xE3, 0x98, 0x15, 0xE0, 0xC5, 0x0F, 0xAA, 0x17, 0x46, 0x95, 0x2B, 0x60, 0x16, 0xC2,
        0x74, 0x72, 0x31, 0x04, 0xFA, 0xAB, 0xD1, 0xC7, 0x86, 0x1C, 0xB0, 0x76, 0x90, 0x92, 0x2D, 0xB5,
        0xFF, 0xCA, 0x55, 0x37, 0x79, 0x6D, 0x0C, 0xA1, 0x83, 0x82, 0xE4, 0x8B, 0x89, 0x49, 0xFD, 0xD9,
        0xB2, 0xDD, 0xE5, 0x0A, 0xB3, 0xB4, 0xC6, 0x21, 0x09, 0x3F, 0x29, 0x68, 0x43, 0xD7, 0xF5, 0xCF,
        0x58, 0x10, 0x5A, 0x7F, 0x78, 0xC4, 0xEF, 0x2C, 0xCD, 0x3C, 0xEA, 0x22, 0xD0, 0xF8, 0xF1, 0x0E,
        0xD6, 0xD4, 0x45, 0x6F, 0x19, 0x03, 0x97, 0x65, 0x8C, 0x4E, 0x4B, 0xDC, 0xBB, 0x77, 0xF3, 0x80,
        0xD8, 0x87, 0xA8, 0x9E, 0x18, 0xA0, 0x61, 0x13, 0x59, 0x7A, 0x6E, 0x8E, 0x5D, 0x93, 0x99, 0x50,
        0xF9, 0x5C, 0x23, 0xB6, 0x14, 0x6A, 0x3E, 0xFC, 0xA9, 0x9A, 0xDF, 0x70, 0xAF, 0x2F, 0x40, 0x42,
        0x4F, 0xB8, 0x33, 0x57, 0x20, 0x84, 0x5B, 0x24, 0x54, 0x5F, 0xD5, 0xC8, 0xE8, 0xA6, 0x05, 0xEC,
        0x6B, 0xEB, 0x7E, 0x1F, 0x3D, 0x44, 0xAC, 0xA7, 0x56, 0xA4, 0x1D, 0x1E, 0x1B, 0xCB, 0xDA, 0xE6,
        0x12, 0xC9, 0xAE, 0x08, 0xC0, 0x9B, 0x38, 0x27, 0xA3, 0x94, 0xFB, 0xBA, 0x30, 0x01, 0xD2, 0x06,
        0x9F, 0x52, 0x25, 0x71, 0x81, 0x0B, 0x73, 0xA5, 0x0D, 0x69, 0xB1, 0x3A, 0x41, 0x07, 0xDE, 0x4C,
        0x02, 0xFE, 0x85, 0xE9, 0x9D, 0x75, 0xE1, 0xCE, 0x3B, 0x1A, 0xE7, 0x91, 0xB7, 0xAD, 0x62, 0xB9,
    ),
    "2021_ATT_BONE_DATA_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xFF, 0xCA, 0x55, 0x37, 0x15, 0xE0, 0xC5, 0x0F, 0x53, 0x26, 0x2E, 0x67,
        0xF4, 0xDB, 0x47, 0x96, 0xD3, 0xBD, 0x64, 0x2A, 0xED, 0x88, 0xE3, 0x98, 0x9D, 0x75, 0xE1, 0xCE,
        0xAF, 0x2F, 0x40, 0x42, 0xD8, 0x87, 0xA8, 0x9E, 0x5D, 0x93, 0x99, 0x50, 0xF9, 0x5C, 0x23, 0xB6,
        0x41, 0x07, 0xDE, 0x4C, 0xB3, 0xB4, 0xC6, 0x21, 0x56, 0xA4, 0x1D, 0x1E, 0x59, 0x7A, 0x6E, 0x8E,
        0xC0, 0x9B, 0x38, 0x27, 0x0D, 0x69, 0xB1, 0x3A, 0x8A, 0x63, 0x4D, 0x51, 0x79, 0x6D, 0x0C, 0xA1,
        0x19, 0x03, 0x97, 0x65, 0x43, 0xD7, 0xF5, 0xCF, 0xF6, 0x6C, 0x5E, 0x11, 0xEE, 0x36, 0x8F, 0xC3,
        0x18, 0xA0, 0x61, 0x13, 0x30, 0x01, 0xD2, 0x06, 0x90, 0x92, 0x2D, 0xB5, 0x4F, 0xB8, 0x33, 0x57,
        0xBC, 0x66, 0xC1, 0x7C, 0x1B, 0xCB, 0xDA, 0xE6, 0x09, 0x3F, 0x29, 0x68, 0x89, 0x49, 0xFD, 0xD9,
        0x7D, 0x39, 0x4A, 0xBE, 0xCD, 0x3C, 0xEA, 0x22, 0x74, 0x72, 0x31, 0x04, 0xB7, 0xAD, 0x62, 0xB9,
        0xFA, 0xAB, 0xD1, 0xC7, 0x2B, 0x60, 0x16, 0xC2, 0x78, 0xC4, 0xEF, 0x2C, 0xBB, 0x77, 0xF3, 0x80,
        0x83, 0x82, 0xE4, 0x8B, 0xBF, 0x34, 0x48, 0x35, 0xAA, 0x17, 0x46, 0x95, 0x3B, 0x1A, 0xE7, 0x91,
        0xA9, 0x9A, 0xDF, 0x70, 0x81, 0x0B, 0x73, 0xA5, 0x02, 0xFE, 0x85, 0xE9, 0x9F, 0x52, 0x25, 0x71,
        0x14, 0x6A, 0x3E, 0xFC, 0xB2, 0xDD, 0xE5, 0x0A, 0x32, 0x8D, 0xF2, 0x9C, 0x58, 0x10, 0x5A, 0x7F,
        0x8C, 0x4E, 0x4B, 0xDC, 0x20, 0x84, 0x5B, 0x24, 0x3D, 0x44, 0xAC, 0xA7, 0x86, 0x1C, 0xB0, 0x76,
        0xD0, 0xF8, 0xF1, 0x0E, 0xA3, 0x94, 0xFB, 0xBA, 0x54, 0x5F, 0xD5, 0xC8, 0xD6, 0xD4, 0x45, 0x6F,
        0x28, 0x7B, 0xCC, 0xF7, 0x6B, 0xEB, 0x7E, 0x1F, 0x12, 0xC9, 0xAE, 0x08, 0xE8, 0xA6, 0x05, 0xEC,
    ),
    "2021_ATT_BONE_LINK_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xFF, 0xCA, 0x55, 0x37, 0x53, 0x26, 0x2E, 0x67, 0xB7, 0xAD, 0x62, 0xB9,
        0xF4, 0xDB, 0x47, 0x96, 0xD8, 0x87, 0xA8, 0x9E, 0x15, 0xE0, 0xC5, 0x0F, 0x43, 0xD7, 0xF5, 0xCF,
        0xAF, 0x2F, 0x40, 0x42, 0x0D, 0x69, 0xB1, 0x3A, 0x02, 0xFE, 0x85, 0xE9, 0x9D, 0x75, 0xE1, 0xCE,
        0x41, 0x07, 0xDE, 0x4C, 0x30, 0x01, 0xD2, 0x06, 0x54, 0x5F, 0xD5, 0xC8, 0x3D, 0x44, 0xAC, 0xA7,
        0xC0, 0x9B, 0x38, 0x27, 0xCD, 0x3C, 0xEA, 0x22, 0xED, 0x88, 0xE3, 0x98, 0x81, 0x0B, 0x73, 0xA5,
        0x19, 0x03, 0x97, 0x65, 0xBF, 0x34, 0x48, 0x35, 0x8A, 0x63, 0x4D, 0x51, 0x2B, 0x60, 0x16, 0xC2,
        0x18, 0xA0, 0x61, 0x13, 0xB2, 0xDD, 0xE5, 0x0A, 0xAA, 0x17, 0x46, 0x95, 0x3B, 0x1A, 0xE7, 0x91,
        0xBC, 0x66, 0xC1, 0x7C, 0xA3, 0x94, 0xFB, 0xBA, 0x56, 0xA4, 0x1D, 0x1E, 0x9F, 0x52, 0x25, 0x71,
        0x7D, 0x39, 0x4A, 0xBE, 0xE8, 0xA6, 0x05, 0xEC, 0xF6, 0x6C, 0x5E, 0x11, 0xB3, 0xB4, 0xC6, 0x21,
        0xFA, 0xAB, 0xD1, 0xC7, 0x89, 0x49, 0xFD, 0xD9, 0x74, 0x72, 0x31, 0x04, 0xEE, 0x36, 0x8F, 0xC3,
        0x83, 0x82, 0xE4, 0x8B, 0xD6, 0xD4, 0x45, 0x6F, 0x90, 0x92, 0x2D, 0xB5, 0x6B, 0xEB, 0x7E, 0x1F,
        0xA9, 0x9A, 0xDF, 0x70, 0x4F, 0xB8, 0x33, 0x57, 0x78, 0xC4, 0xEF, 0x2C, 0x1B, 0xCB, 0xDA, 0xE6,
        0x14, 0x6A, 0x3E, 0xFC, 0x86, 0x1C, 0xB0, 0x76, 0x32, 0x8D, 0xF2, 0x9C, 0x20, 0x84, 0x5B, 0x24,
        0x8C, 0x4E, 0x4B, 0xDC, 0xBB, 0x77, 0xF3, 0x80, 0x5D, 0x93, 0x99, 0x50, 0xD3, 0xBD, 0x64, 0x2A,
        0xD0, 0xF8, 0xF1, 0x0E, 0x58, 0x10, 0x5A, 0x7F, 0x12, 0xC9, 0xAE, 0x08, 0x79, 0x6D, 0x0C, 0xA1,
        0x28, 0x7B, 0xCC, 0xF7, 0x59, 0x7A, 0x6E, 0x8E, 0x09, 0x3F, 0x29, 0x68, 0xF9, 0x5C, 0x23, 0xB6,
    ),
    "2021_VEHICLE_DATA_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xFF, 0xCA, 0x55, 0x37, 0xD3, 0xBD, 0x64, 0x2A, 0xB3, 0xB4, 0xC6, 0x21,
        0xF4, 0xDB, 0x47, 0x96, 0xD8, 0x87, 0xA8, 0x9E, 0x5D, 0x93, 0x99, 0x50, 0x20, 0x84, 0x5B, 0x24,
        0xAF, 0x2F, 0x40, 0x42, 0x58, 0x10, 0x5A, 0x7F, 0x02, 0xFE, 0x85, 0xE9, 0x89, 0x49, 0xFD, 0xD9,
        0x41, 0x07, 0xDE, 0x4C, 0x9D, 0x75, 0xE1, 0xCE, 0x53, 0x26, 0x2E, 0x67, 0x43, 0xD7, 0xF5, 0xCF,
        0xC0, 0x9B, 0x38, 0x27, 0x0D, 0x69, 0xB1, 0x3A, 0x90, 0x92, 0x2D, 0xB5, 0x6B, 0xEB, 0x7E, 0x1F,
        0x19, 0x03, 0x97, 0x65, 0x30, 0x01, 0xD2, 0x06, 0xD0, 0xF8, 0xF1, 0x0E, 0x59, 0x7A, 0x6E, 0x8E,
        0x18, 0xA0, 0x61, 0x13, 0xF9, 0x5C, 0x23, 0xB6, 0x8A, 0x63, 0x4D, 0x51, 0xB7, 0xAD, 0x62, 0xB9,
        0xBC, 0x66, 0xC1, 0x7C, 0xEE, 0x36, 0x8F, 0xC3, 0xAA, 0x17, 0x46, 0x95, 0x4F, 0xB8, 0x33, 0x57,
        0x7D, 0x39, 0x4A, 0xBE, 0xCD, 0x3C, 0xEA, 0x22, 0xA9, 0x9A, 0xDF, 0x70, 0x1B, 0xCB, 0xDA, 0xE6,
        0xFA, 0xAB, 0xD1, 0xC7, 0xBF, 0x34, 0x48, 0x35, 0xF6, 0x6C, 0x5E, 0x11, 0x79, 0x6D, 0x0C, 0xA1,
        0x83, 0x82, 0xE4, 0x8B, 0x3B, 0x1A, 0xE7, 0x91, 0x54, 0x5F, 0xD5, 0xC8, 0xD6, 0xD4, 0x45, 0x6F,
        0x14, 0x6A, 0x3E, 0xFC, 0xB2, 0xDD, 0xE5, 0x0A, 0x74, 0x72, 0x31, 0x04, 0x15, 0xE0, 0xC5, 0x0F,
        0x8C, 0x4E, 0x4B, 0xDC, 0xA3, 0x94, 0xFB, 0xBA, 0x56, 0xA4, 0x1D, 0x1E, 0x81, 0x0B, 0x73, 0xA5,
        0x28, 0x7B, 0xCC, 0xF7, 0x2B, 0x60, 0x16, 0xC2, 0x78, 0xC4, 0xEF, 0x2C, 0xED, 0x88, 0xE3, 0x98,
        0x12, 0xC9, 0xAE, 0x08, 0xE8, 0xA6, 0x05, 0xEC, 0x3D, 0x44, 0xAC, 0xA7, 0x86, 0x1C, 0xB0, 0x76,
        0x09, 0x3F, 0x29, 0x68, 0x9F, 0x52, 0x25, 0x71, 0x32, 0x8D, 0xF2, 0x9C, 0xBB, 0x77, 0xF3, 0x80,
    ),
    "MAP_PIE_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x9D, 0x75, 0xE1, 0xCE, 0xFF, 0xCA, 0x55, 0x37, 0x30, 0x01, 0xD2, 0x06,
        0x89, 0x49, 0xFD, 0xD9, 0x18, 0xA0, 0x61, 0x13, 0xB7, 0xAD, 0x62, 0xB9, 0xEE, 0x36, 0x8F, 0xC3,
        0x2B, 0x60, 0x16, 0xC2, 0x28, 0x7B, 0xCC, 0xF7, 0x79, 0x6D, 0x0C, 0xA1, 0xF6, 0x6C, 0x5E, 0x11,
        0x56, 0xA4, 0x1D, 0x1E, 0x86, 0x1C, 0xB0, 0x76, 0x81, 0x0B, 0x73, 0xA5, 0xD8, 0x87, 0xA8, 0x9E,
        0xED, 0x88, 0xE3, 0x98, 0x14, 0x6A, 0x3E, 0xFC, 0x7D, 0x39, 0x4A, 0xBE, 0xAF, 0x2F, 0x40, 0x42,
        0xE8, 0xA6, 0x05, 0xEC, 0x3D, 0x44, 0xAC, 0xA7, 0xB2, 0xDD, 0xE5, 0x0A, 0xBB, 0x77, 0xF3, 0x80,
        0x1B, 0xCB, 0xDA, 0xE6, 0xFA, 0xAB, 0xD1, 0xC7, 0xD0, 0xF8, 0xF1, 0x0E, 0x83, 0x82, 0xE4, 0x8B,
        0x59, 0x7A, 0x6E, 0x8E, 0x32, 0x8D, 0xF2, 0x9C, 0x20, 0x84, 0x5B, 0x24, 0xF9, 0x5C, 0x23, 0xB6,
        0x3B, 0x1A, 0xE7, 0x91, 0xAA, 0x17, 0x46, 0x95, 0x58, 0x10, 0x5A, 0x7F, 0x19, 0x03, 0x97, 0x65,
        0xA3, 0x94, 0xFB, 0xBA, 0xD6, 0xD4, 0x45, 0x6F, 0x78, 0xC4, 0xEF, 0x2C, 0x90, 0x92, 0x2D, 0xB5,
        0x53, 0x26, 0x2E, 0x67, 0x5D, 0x93, 0x99, 0x50, 0xCD, 0x3C, 0xEA, 0x22, 0x8C, 0x4E, 0x4B, 0xDC,
        0xD3, 0xBD, 0x64, 0x2A, 0x4F, 0xB8, 0x33, 0x57, 0x02, 0xFE, 0x85, 0xE9, 0x43, 0xD7, 0xF5, 0xCF,
        0x74, 0x72, 0x31, 0x04, 0xC0, 0x9B, 0x38, 0x27, 0x41, 0x07, 0xDE, 0x4C, 0xBC, 0x66, 0xC1, 0x7C,
        0x09, 0x3F, 0x29, 0x68, 0x54, 0x5F, 0xD5, 0xC8, 0xB3, 0xB4, 0xC6, 0x21, 0x12, 0xC9, 0xAE, 0x08,
        0x0D, 0x69, 0xB1, 0x3A, 0xA9, 0x9A, 0xDF, 0x70, 0x6B, 0xEB, 0x7E, 0x1F, 0xBF, 0x34, 0x48, 0x35,
        0x8A, 0x63, 0x4D, 0x51, 0xF4, 0xDB, 0x47, 0x96, 0x15, 0xE0, 0xC5, 0x0F, 0x9F, 0x52, 0x25, 0x71,
    ),
    "MAP_PIE_VER_2": (
        0x00, 0xF0, 0xA2, 0xE2, 0x9F, 0x52, 0x25, 0x71, 0xF9, 0x5C, 0x23, 0xB6, 0x3B, 0x1A, 0xE7, 0x91,
        0x9D, 0x75, 0xE1, 0xCE, 0x15, 0xE0, 0xC5, 0x0F, 0x20, 0x84, 0x5B, 0x24, 0xAA, 0x17, 0x46, 0x95,
        0xFF, 0xCA, 0x55, 0x37, 0xF4, 0xDB, 0x47, 0x96, 0x32, 0x8D, 0xF2, 0x9C, 0x58, 0x10, 0x5A, 0x7F,
        0x30, 0x01, 0xD2, 0x06, 0x8A, 0x63, 0x4D, 0x51, 0x59, 0x7A, 0x6E, 0x8E, 0x19, 0x03, 0x97, 0x65,
        0x89, 0x49, 0xFD, 0xD9, 0xBF, 0x34, 0x48, 0x35, 0x83, 0x82, 0xE4, 0x8B, 0xA3, 0x94, 0xFB, 0xBA,
        0x18, 0xA0, 0x61, 0x13, 0x6B, 0xEB, 0x7E, 0x1F, 0xD0, 0xF8, 0xF1, 0x0E, 0xD6, 0xD4, 0x45, 0x6F,
        0xB7, 0xAD, 0x62, 0xB9, 0xA9, 0x9A, 0xDF, 0x70, 0xFA, 0xAB, 0xD1, 0xC7, 0x78, 0xC4, 0xEF, 0x2C,
        0xEE, 0x36, 0x8F, 0xC3, 0x0D, 0x69, 0xB1, 0x3A, 0x1B, 0xCB, 0xDA, 0xE6, 0x90, 0x92, 0x2D, 0xB5,
        0x2B, 0x60, 0x16, 0xC2, 0x12, 0xC9, 0xAE, 0x08, 0xBB, 0x77, 0xF3, 0x80, 0x53, 0x26, 0x2E, 0x67,
        0x28, 0x7B, 0xCC, 0xF7, 0xB3, 0xB4, 0xC6, 0x21, 0xB2, 0xDD, 0xE5, 0x0A, 0x5D, 0x93, 0x99, 0x50,
        0x79, 0x6D, 0x0C, 0xA1, 0x54, 0x5F, 0xD5, 0xC8, 0x3D, 0x44, 0xAC, 0xA7, 0xCD, 0x3C, 0xEA, 0x22,
        0xF6, 0x6C, 0x5E, 0x11, 0x09, 0x3F, 0x29, 0x68, 0xE8, 0xA6, 0x05, 0xEC, 0x8C, 0x4E, 0x4B, 0xDC,
        0x56, 0xA4, 0x1D, 0x1E, 0xBC, 0x66, 0xC1, 0x7C, 0xAF, 0x2F, 0x40, 0x42, 0xD3, 0xBD, 0x64, 0x2A,
        0x86, 0x1C, 0xB0, 0x76, 0x41, 0x07, 0xDE, 0x4C, 0x7D, 0x39, 0x4A, 0xBE, 0x4F, 0xB8, 0x33, 0x57,
        0x81, 0x0B, 0x73, 0xA5, 0xC0, 0x9B, 0x38, 0x27, 0x14, 0x6A, 0x3E, 0xFC, 0x02, 0xFE, 0x85, 0xE9,
        0xD8, 0x87, 0xA8, 0x9E, 0x74, 0x72, 0x31, 0x04, 0xED, 0x88, 0xE3, 0x98, 0x43, 0xD7, 0xF5, 0xCF,
    ),
    "MAP_PIE_VER_3": (
        0x00, 0xF0, 0xA2, 0xE2, 0x89, 0x49, 0xFD, 0xD9, 0x79, 0x6D, 0x0C, 0xA1, 0x56, 0xA4, 0x1D, 0x1E,
        0x9F, 0x52, 0x25, 0x71, 0xB7, 0xAD, 0x62, 0xB9, 0x2B, 0x60, 0x16, 0xC2, 0xAF, 0x2F, 0x40, 0x42,
        0xF9, 0x5C, 0x23, 0xB6, 0xBF, 0x34, 0x48, 0x35, 0x54, 0x5F, 0xD5, 0xC8, 0x86, 0x1C, 0xB0, 0x76,
        0x3B, 0x1A, 0xE7, 0x91, 0xA9, 0x9A, 0xDF, 0x70, 0x12, 0xC9, 0xAE, 0x08, 0x7D, 0x39, 0x4A, 0xBE,
        0x9D, 0x75, 0xE1, 0xCE, 0x83, 0x82, 0xE4, 0x8B, 0x3D, 0x44, 0xAC, 0xA7, 0x81, 0x0B, 0x73, 0xA5,
        0x15, 0xE0, 0xC5, 0x0F, 0xFA, 0xAB, 0xD1, 0xC7, 0xBB, 0x77, 0xF3, 0x80, 0x14, 0x6A, 0x3E, 0xFC,
        0x20, 0x84, 0x5B, 0x24, 0xA3, 0x94, 0xFB, 0xBA, 0xCD, 0x3C, 0xEA, 0x22, 0xD8, 0x87, 0xA8, 0x9E,
        0xAA, 0x17, 0x46, 0x95, 0x78, 0xC4, 0xEF, 0x2C, 0x53, 0x26, 0x2E, 0x67, 0xED, 0x88, 0xE3, 0x98,
        0xFF, 0xCA, 0x55, 0x37, 0x18, 0xA0, 0x61, 0x13, 0xF6, 0x6C, 0x5E, 0x11, 0x43, 0xD7, 0xF5, 0xCF,
        0xF4, 0xDB, 0x47, 0x96, 0xEE, 0x36, 0x8F, 0xC3, 0x28, 0x7B, 0xCC, 0xF7, 0x74, 0x72, 0x31, 0x04,
        0x32, 0x8D, 0xF2, 0x9C, 0x6B, 0xEB, 0x7E, 0x1F, 0x09, 0x3F, 0x29, 0x68, 0x02, 0xFE, 0x85, 0xE9,
        0x58, 0x10, 0x5A, 0x7F, 0x0D, 0x69, 0xB1, 0x3A, 0xB3, 0xB4, 0xC6, 0x21, 0xC0, 0x9B, 0x38, 0x27,
        0x30, 0x01, 0xD2, 0x06, 0xD0, 0xF8, 0xF1, 0x0E, 0xE8, 0xA6, 0x05, 0xEC, 0x4F, 0xB8, 0x33, 0x57,
        0x8A, 0x63, 0x4D, 0x51, 0x1B, 0xCB, 0xDA, 0xE6, 0xB2, 0xDD, 0xE5, 0x0A, 0x41, 0x07, 0xDE, 0x4C,
        0x59, 0x7A, 0x6E, 0x8E, 0xD6, 0xD4, 0x45, 0x6F, 0x8C, 0x4E, 0x4B, 0xDC, 0xD3, 0xBD, 0x64, 0x2A,
        0x19, 0x03, 0x97, 0x65, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99, 0x50, 0xBC, 0x66, 0xC1, 0x7C,
    ),
    "2021_PIE_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x9F, 0x52, 0x25, 0x71, 0xF9, 0x5C, 0x23, 0xB6, 0x58, 0x10, 0x5A, 0x7F,
        0x9D, 0x75, 0xE1, 0xCE, 0x15, 0xE0, 0xC5, 0x0F, 0x20, 0x84, 0x5B, 0x24, 0x3B, 0x1A, 0xE7, 0x91,
        0xFF, 0xCA, 0x55, 0x37, 0xF4, 0xDB, 0x47, 0x96, 0xE8, 0xA6, 0x05, 0xEC, 0x09, 0x3F, 0x29, 0x68,
        0x30, 0x01, 0xD2, 0x06, 0xD3, 0xBD, 0x64, 0x2A, 0xAF, 0x2F, 0x40, 0x42, 0x54, 0x5F, 0xD5, 0xC8,
        0x89, 0x49, 0xFD, 0xD9, 0xBC, 0x66, 0xC1, 0x7C, 0x32, 0x8D, 0xF2, 0x9C, 0xAA, 0x17, 0x46, 0x95,
        0x18, 0xA0, 0x61, 0x13, 0x19, 0x03, 0x97, 0x65, 0x59, 0x7A, 0x6E, 0x8E, 0x53, 0x26, 0x2E, 0x67,
        0xB7, 0xAD, 0x62, 0xB9, 0x8A, 0x63, 0x4D, 0x51, 0x3D, 0x44, 0xAC, 0xA7, 0xD6, 0xD4, 0x45, 0x6F,
        0xEE, 0x36, 0x8F, 0xC3, 0xBF, 0x34, 0x48, 0x35, 0x7D, 0x39, 0x4A, 0xBE, 0xB3, 0xB4, 0xC6, 0x21,
        0x2B, 0x60, 0x16, 0xC2, 0x6B, 0xEB, 0x7E, 0x1F, 0x83, 0x82, 0xE4, 0x8B, 0x90, 0x92, 0x2D, 0xB5,
        0x28, 0x7B, 0xCC, 0xF7, 0x8C, 0x4E, 0x4B, 0xDC, 0xD0, 0xF8, 0xF1, 0x0E, 0x4F, 0xB8, 0x33, 0x57,
        0x79, 0x6D, 0x0C, 0xA1, 0x41, 0x07, 0xDE, 0x4C, 0xB2, 0xDD, 0xE5, 0x0A, 0x74, 0x72, 0x31, 0x04,
        0xF6, 0x6C, 0x5E, 0x11, 0xA3, 0x94, 0xFB, 0xBA, 0x14, 0x6A, 0x3E, 0xFC, 0xCD, 0x3C, 0xEA, 0x22,
        0x56, 0xA4, 0x1D, 0x1E, 0xA9, 0x9A, 0xDF, 0x70, 0xFA, 0xAB, 0xD1, 0xC7, 0x02, 0xFE, 0x85, 0xE9,
        0x86, 0x1C, 0xB0, 0x76, 0x0D, 0x69, 0xB1, 0x3A, 0x1B, 0xCB, 0xDA, 0xE6, 0x43, 0xD7, 0xF5, 0xCF,
        0x81, 0x0B, 0x73, 0xA5, 0x12, 0xC9, 0xAE, 0x08, 0xBB, 0x77, 0xF3, 0x80, 0x5D, 0x93, 0x99, 0x50,
        0xD8, 0x87, 0xA8, 0x9E, 0x78, 0xC4, 0xEF, 0x2C, 0xED, 0x88, 0xE3, 0x98, 0xC0, 0x9B, 0x38, 0x27,
    ),
    "TAXI_STATION_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xED, 0x88, 0xE3, 0x98, 0xBC, 0x66, 0xC1, 0x7C, 0xF4, 0xDB, 0x47, 0x96,
        0x06, 0xBB, 0x77, 0xF3, 0x80, 0x5A, 0x7F, 0xFF, 0xCA, 0x55, 0x37, 0xB2, 0xDD, 0xE5, 0x0A, 0x0D,
        0x6A, 0x3E, 0x7B, 0xCC, 0xF7, 0xB7, 0xAD, 0x62, 0xB9, 0xD0, 0xF8, 0xF1, 0x0E, 0x1B, 0xCB, 0xDA,
        0x9E, 0xF9, 0x5C, 0x23, 0xB6, 0x6B, 0xEB, 0x7E, 0x1F, 0x02, 0xFE, 0x85, 0xE9, 0x12, 0xC9, 0xFC,
        0x1E, 0xA9, 0x9A, 0xDF, 0x70, 0x8C, 0x4E, 0x4B, 0xDC, 0xEE, 0x36, 0x8F, 0xC3, 0xAE, 0x08, 0x9F,
        0xE6, 0x2B, 0x60, 0xE8, 0xA6, 0x05, 0xEC, 0x89, 0x49, 0xFD, 0xD9, 0xD6, 0xD4, 0x45, 0x6F, 0x4F,
        0x69, 0xB1, 0x3A, 0xCD, 0x3C, 0xEA, 0xD7, 0xF5, 0xCF, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99,
        0xBD, 0x64, 0x2A, 0xBF, 0x34, 0x48, 0x35, 0x43, 0x21, 0x15, 0xE0, 0xC5, 0x0F, 0x78, 0xC4, 0xEF,
        0x6D, 0x0C, 0xA1, 0x7D, 0x39, 0x4A, 0xBE, 0xFA, 0xAB, 0xD1, 0xC7, 0x28, 0x8E, 0x56, 0xA4, 0x1D,
        0x42, 0x41, 0x07, 0xDE, 0x4C, 0x8A, 0x63, 0x4D, 0x51, 0xC0, 0x9B, 0x83, 0x82, 0xE4, 0x8B, 0x79,
        0x44, 0xAC, 0xA7, 0x18, 0xA0, 0x61, 0x13, 0xB3, 0xB4, 0xC6, 0x6C, 0x5E, 0x11, 0xAF, 0x2F, 0x40,
        0x52, 0x25, 0x71, 0x09, 0x3F, 0x29, 0x68, 0x3B, 0x1A, 0xE7, 0x91, 0x59, 0x7A, 0x6E, 0x87, 0xA8,
        0x50, 0x74, 0x72, 0x31, 0x04, 0x58, 0x10, 0xAA, 0x17, 0x46, 0x95, 0xA3, 0x94, 0xFB, 0xBA, 0xD3,
        0xB8, 0x33, 0x57, 0xD8, 0x22, 0x32, 0x8D, 0xF2, 0x9C, 0x86, 0x1C, 0xB0, 0x76, 0x30, 0x01, 0xD2,
        0xF6, 0x16, 0xC2, 0x81, 0x0B, 0x73, 0xA5, 0x20, 0x84, 0x5B, 0x24, 0x9D, 0x75, 0xE1, 0xCE, 0x14,
        0x2C, 0x53, 0x26, 0x2E, 0x67, 0x54, 0x5F, 0xD5, 0xC8, 0x38, 0x27, 0x19, 0x03, 0x97, 0x65, 0x3D,
    ),
    "2021_TAXI_STATION_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x03, 0x97, 0x65, 0x3D, 0x0F, 0x78, 0xC4, 0xEF, 0x39, 0x4A, 0xBE, 0xFA,
        0xE9, 0x12, 0xC9, 0xFC, 0xA0, 0x61, 0x13, 0xB3, 0x70, 0x8C, 0x4E, 0x4B, 0xB4, 0xC6, 0x6C, 0x5E,
        0xED, 0x88, 0xE3, 0x98, 0x04, 0x58, 0x10, 0xAA, 0x1E, 0xA9, 0x9A, 0xDF, 0x76, 0x30, 0x01, 0xD2,
        0x0E, 0x1B, 0xCB, 0xDA, 0x6D, 0x0C, 0xA1, 0x7D, 0xA6, 0x05, 0xEC, 0x89, 0x52, 0x25, 0x71, 0x09,
        0xBC, 0x66, 0xC1, 0x7C, 0xC8, 0x38, 0x27, 0x19, 0x21, 0x15, 0xE0, 0xC5, 0x51, 0xC0, 0x9B, 0x83,
        0x1F, 0x02, 0xFE, 0x85, 0xF6, 0x16, 0xC2, 0x81, 0x69, 0xB1, 0x3A, 0xCD, 0x94, 0xFB, 0xBA, 0xD3,
        0xF4, 0xDB, 0x47, 0x96, 0x1A, 0xE7, 0x91, 0x59, 0xDC, 0xEE, 0x36, 0x8F, 0x9C, 0x86, 0x1C, 0xB0,
        0x6A, 0x3E, 0x7B, 0xCC, 0x75, 0xE1, 0xCE, 0x14, 0xB5, 0x5D, 0x93, 0x99, 0x8E, 0x56, 0xA4, 0x1D,
        0x06, 0xBB, 0x77, 0xF3, 0x67, 0x54, 0x5F, 0xD5, 0x34, 0x48, 0x35, 0x43, 0xAB, 0xD1, 0xC7, 0x28,
        0xB6, 0x6B, 0xEB, 0x7E, 0x44, 0xAC, 0xA7, 0x18, 0xD4, 0x45, 0x6F, 0x4F, 0x7A, 0x6E, 0x87, 0xA8,
        0x80, 0x5A, 0x7F, 0xFF, 0x3F, 0x29, 0x68, 0x3B, 0xC3, 0xAE, 0x08, 0x9F, 0x11, 0xAF, 0x2F, 0x40,
        0xB9, 0xD0, 0xF8, 0xF1, 0x84, 0x5B, 0x24, 0x9D, 0xCF, 0x90, 0x92, 0x2D, 0x17, 0x46, 0x95, 0xA3,
        0xCA, 0x55, 0x37, 0xB2, 0x2C, 0x53, 0x26, 0x2E, 0xBD, 0x64, 0x2A, 0xBF, 0x4C, 0x8A, 0x63, 0x4D,
        0x9E, 0xF9, 0x5C, 0x23, 0x0B, 0x73, 0xA5, 0x20, 0x3C, 0xEA, 0xD7, 0xF5, 0x50, 0x74, 0x72, 0x31,
        0xDD, 0xE5, 0x0A, 0x0D, 0x82, 0xE4, 0x8B, 0x79, 0xE6, 0x2B, 0x60, 0xE8, 0x22, 0x32, 0x8D, 0xF2,
        0xF7, 0xB7, 0xAD, 0x62, 0x42, 0x41, 0x07, 0xDE, 0x49, 0xFD, 0xD9, 0xD6, 0xB8, 0x33, 0x57, 0xD8,
    ),
    "ANI_CFG_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xED, 0x88, 0xE3, 0x98, 0xBC, 0x66, 0xC1, 0x7C, 0xF4, 0xDB, 0x47, 0x96,
        0xF6, 0x6C, 0x5E, 0x11, 0xAF, 0x2F, 0x40, 0x42, 0x41, 0x07, 0xDE, 0x4C, 0x8A, 0x63, 0x4D, 0x51,
        0xEB, 0x7E, 0x1F, 0x02, 0xFE, 0x85, 0xE9, 0x12, 0xC9, 0x8E, 0x56, 0xA4, 0x1D, 0x1E, 0xA9, 0x9A,
        0x0A, 0x0D, 0x69, 0xB1, 0x3A, 0xCD, 0x3C, 0xEA, 0x87, 0xA8, 0x9E, 0xF9, 0x5C, 0x23, 0xB6, 0x6B,
        0x79, 0x6D, 0x0C, 0xA1, 0x7D, 0x39, 0x4A, 0xBE, 0xFA, 0xAB, 0xD1, 0xC7, 0x28, 0xAA, 0x17, 0x46,
        0x71, 0x09, 0x3F, 0x29, 0x68, 0x3B, 0x1A, 0xE7, 0x91, 0x59, 0x7A, 0x6E, 0x83, 0x82, 0xE4, 0x8B,
        0xE1, 0xCE, 0x14, 0x6A, 0x3E, 0xE8, 0xA6, 0x05, 0xEC, 0x89, 0x49, 0xFD, 0xD9, 0xD6, 0xD4, 0x45,
        0xDA, 0xE6, 0x2B, 0x60, 0x16, 0xC2, 0x81, 0x0B, 0x73, 0xA5, 0x20, 0x84, 0x5B, 0x24, 0x9D, 0x75,
        0xC4, 0xEF, 0x2C, 0x53, 0x26, 0x2E, 0x67, 0x54, 0x5F, 0xD5, 0xC8, 0xAE, 0x08, 0x9F, 0x52, 0x25,
        0xDF, 0x70, 0x8C, 0x4E, 0x4B, 0xDC, 0xEE, 0x36, 0x8F, 0xC3, 0x21, 0x15, 0xE0, 0xC5, 0x0F, 0x78,
        0x77, 0xF3, 0x80, 0x7B, 0xCC, 0xF7, 0xB7, 0xAD, 0x62, 0xB9, 0xD0, 0xF8, 0xF1, 0x0E, 0x1B, 0xCB,
        0xC0, 0x9B, 0x22, 0x32, 0x8D, 0xF2, 0x9C, 0x86, 0x1C, 0xB0, 0x76, 0x30, 0x01, 0xD2, 0x06, 0xBB,
        0x50, 0x74, 0x72, 0x31, 0x04, 0x58, 0x10, 0x5A, 0x7F, 0xFF, 0xCA, 0x55, 0x37, 0xB2, 0xDD, 0xE5,
        0x6F, 0x4F, 0xB8, 0x33, 0x57, 0xD8, 0xD7, 0xF5, 0xCF, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99,
        0x19, 0x03, 0x97, 0x65, 0x3D, 0x44, 0xAC, 0xA7, 0x18, 0xA0, 0x61, 0x13, 0xB3, 0xB4, 0xC6, 0xFC,
        0x95, 0xA3, 0x94, 0xFB, 0xBA, 0xD3, 0xBD, 0x64, 0x2A, 0xBF, 0x34, 0x48, 0x35, 0x43, 0x38, 0x27,
    ),
    "2021_ANI_CFG_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x35, 0x43, 0x38, 0x27, 0x26, 0x2E, 0x67, 0x54, 0xE0, 0xC5, 0x0F, 0x78,
        0xED, 0x88, 0xE3, 0x98, 0x2A, 0xBF, 0x34, 0x48, 0x91, 0x59, 0x7A, 0x6E, 0x62, 0xB9, 0xD0, 0xF8,
        0xBC, 0x66, 0xC1, 0x7C, 0x01, 0xD2, 0x06, 0xBB, 0x83, 0x82, 0xE4, 0x8B, 0x08, 0x9F, 0x52, 0x25,
        0xF4, 0xDB, 0x47, 0x96, 0x5C, 0x23, 0xB6, 0x6B, 0xC4, 0xEF, 0x2C, 0x53, 0x4B, 0xDC, 0xEE, 0x36,
        0xF6, 0x6C, 0x5E, 0x11, 0xBA, 0xD3, 0xBD, 0x64, 0x71, 0x09, 0x3F, 0x29, 0x57, 0xD8, 0xD7, 0xF5,
        0xAF, 0x2F, 0x40, 0x42, 0x95, 0xA3, 0x94, 0xFB, 0xE1, 0xCE, 0x14, 0x6A, 0x37, 0xB2, 0xDD, 0xE5,
        0x41, 0x07, 0xDE, 0x4C, 0x1C, 0xB0, 0x76, 0x30, 0x5B, 0x24, 0x9D, 0x75, 0x8F, 0xC3, 0x21, 0x15,
        0x8A, 0x63, 0x4D, 0x51, 0x1D, 0x1E, 0xA9, 0x9A, 0x68, 0x3B, 0x1A, 0xE7, 0x6F, 0x4F, 0xB8, 0x33,
        0xEB, 0x7E, 0x1F, 0x02, 0xB3, 0xB4, 0xC6, 0xFC, 0x3E, 0xE8, 0xA6, 0x05, 0x7F, 0xFF, 0xCA, 0x55,
        0xFE, 0x85, 0xE9, 0x12, 0x18, 0xA0, 0x61, 0x13, 0x73, 0xA5, 0x20, 0x84, 0x77, 0xF3, 0x80, 0x7B,
        0xC9, 0x8E, 0x56, 0xA4, 0x8D, 0xF2, 0x9C, 0x86, 0x28, 0xAA, 0x17, 0x46, 0x5F, 0xD5, 0xC8, 0xAE,
        0x0A, 0x0D, 0x69, 0xB1, 0x3D, 0x44, 0xAC, 0xA7, 0xEC, 0x89, 0x49, 0xFD, 0xCC, 0xF7, 0xB7, 0xAD,
        0x3A, 0xCD, 0x3C, 0xEA, 0x19, 0x03, 0x97, 0x65, 0x16, 0xC2, 0x81, 0x0B, 0x50, 0x74, 0x72, 0x31,
        0x87, 0xA8, 0x9E, 0xF9, 0xC0, 0x9B, 0x22, 0x32, 0xFA, 0xAB, 0xD1, 0xC7, 0xF1, 0x0E, 0x1B, 0xCB,
        0x79, 0x6D, 0x0C, 0xA1, 0xB5, 0x5D, 0x93, 0x99, 0xD9, 0xD6, 0xD4, 0x45, 0xDF, 0x70, 0x8C, 0x4E,
        0x7D, 0x39, 0x4A, 0xBE, 0xCF, 0x90, 0x92, 0x2D, 0xDA, 0xE6, 0x2B, 0x60, 0x04, 0x58, 0x10, 0x5A,
    ),
    "2021_SET_OPTION_V1": (
        0x00, 0xF0, 0x93, 0x99, 0x65, 0x3D, 0x9E, 0xF9, 0x17, 0x46, 0xD7, 0xF5, 0x27, 0x19, 0xB6, 0x6B,
        0xBE, 0xFA, 0xAB, 0xD1, 0xC2, 0x81, 0x11, 0xAF, 0x1F, 0x02, 0x68, 0x3B, 0x6F, 0x4F, 0x44, 0xAC,
        0xA2, 0xE2, 0xB5, 0x5D, 0xAD, 0x62, 0x2C, 0x53, 0xCB, 0xDA, 0x42, 0x41, 0x1E, 0xA9, 0x8D, 0xF2,
        0xA1, 0x7D, 0x8E, 0x56, 0x70, 0x8C, 0x57, 0xD8, 0x80, 0x5A, 0x72, 0x31, 0xC8, 0x38, 0xEB, 0x7E,
        0xC3, 0xAE, 0x9B, 0x83, 0x03, 0x97, 0x5C, 0x23, 0x94, 0xFB, 0x3A, 0xCD, 0x0B, 0x73, 0x6C, 0x5E,
        0x39, 0x4A, 0xC7, 0x28, 0x4E, 0x4B, 0xB8, 0x33, 0x36, 0x8F, 0x82, 0xE4, 0x34, 0x48, 0x60, 0xE8,
        0x08, 0x9F, 0x51, 0xC0, 0xF7, 0xB7, 0x26, 0x2E, 0x0E, 0x1B, 0x07, 0xDE, 0xD4, 0x45, 0xA7, 0x18,
        0x6D, 0x0C, 0xA4, 0x1D, 0x0F, 0x78, 0x1C, 0xB0, 0x06, 0xBB, 0x10, 0xAA, 0x2A, 0xBF, 0xA6, 0x05,
        0xE9, 0x12, 0x71, 0x09, 0xE0, 0xC5, 0x76, 0x30, 0x95, 0xA3, 0x3C, 0xEA, 0x24, 0x9D, 0xF4, 0xDB,
        0x37, 0xB2, 0x7A, 0x6E, 0xF6, 0x16, 0x2F, 0x40, 0xDC, 0xEE, 0x8B, 0x79, 0x6A, 0x3E, 0x5F, 0xD5,
        0xC9, 0xFC, 0x52, 0x25, 0xD9, 0xD6, 0xA0, 0x61, 0xFE, 0x85, 0x3F, 0x29, 0x9A, 0xDF, 0x22, 0x32,
        0x0A, 0x0D, 0x1A, 0xE7, 0xA5, 0x20, 0xB4, 0xC6, 0x7F, 0xFF, 0x50, 0x74, 0x84, 0x5B, 0x47, 0x96,
        0xB9, 0xD0, 0x63, 0x4D, 0x21, 0x15, 0x01, 0xD2, 0xBA, 0xD3, 0x69, 0xB1, 0xCE, 0x14, 0xBC, 0x66,
        0xCA, 0x55, 0x87, 0xA8, 0xBD, 0x64, 0xEC, 0x89, 0xE3, 0x98, 0xCF, 0x90, 0x35, 0x43, 0xE6, 0x2B,
        0xF8, 0xF1, 0x4C, 0x8A, 0x49, 0xFD, 0x13, 0xB3, 0x77, 0xF3, 0x04, 0x58, 0x75, 0xE1, 0xC1, 0x7C,
        0xDD, 0xE5, 0x91, 0x59, 0xC4, 0xEF, 0x9C, 0x86, 0xED, 0x88, 0x92, 0x2D, 0x7B, 0xCC, 0x67, 0x54,
    ),
    # Phase G (v4.9.0) tables from RCryptByteArray2021.h (#else) & RCryptByteArray.h
    "2021_ITEM_MIX_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x94, 0xFB, 0xBA, 0xD3, 0x70, 0x8C, 0x4E, 0x4B, 0xB4, 0xC6, 0x6C, 0x5E,
        0x76, 0x30, 0x01, 0xD2, 0x6A, 0x3E, 0x7B, 0xCC, 0xE6, 0x2B, 0x60, 0xE8, 0x7A, 0x6E, 0x87, 0xA8,
        0xED, 0x88, 0xE3, 0x98, 0x17, 0x46, 0x95, 0xA3, 0x39, 0x4A, 0xBE, 0xFA, 0x51, 0xC0, 0x9B, 0x83,
        0xCA, 0x55, 0x37, 0xB2, 0x67, 0x54, 0x5F, 0xD5, 0xCF, 0x90, 0x92, 0x2D, 0xB6, 0x6B, 0xEB, 0x7E,
        0xBC, 0x66, 0xC1, 0x7C, 0x04, 0x58, 0x10, 0xAA, 0xA6, 0x05, 0xEC, 0x89, 0x1A, 0xE7, 0x91, 0x59,
        0x9C, 0x86, 0x1C, 0xB0, 0xF7, 0xB7, 0xAD, 0x62, 0xD4, 0x45, 0x6F, 0x4F, 0x52, 0x25, 0x71, 0x09,
        0xF4, 0xDB, 0x47, 0x96, 0x50, 0x74, 0x72, 0x31, 0xAB, 0xD1, 0xC7, 0x28, 0x4C, 0x8A, 0x63, 0x4D,
        0x80, 0x5A, 0x7F, 0xFF, 0xC8, 0x38, 0x27, 0x19, 0xC3, 0xAE, 0x08, 0x9F, 0x44, 0xAC, 0xA7, 0x18,
        0xF6, 0x16, 0xC2, 0x81, 0x0F, 0x78, 0xC4, 0xEF, 0x69, 0xB1, 0x3A, 0xCD, 0xE9, 0x12, 0xC9, 0xFC,
        0x22, 0x32, 0x8D, 0xF2, 0xB9, 0xD0, 0xF8, 0xF1, 0x1E, 0xA9, 0x9A, 0xDF, 0x11, 0xAF, 0x2F, 0x40,
        0x0B, 0x73, 0xA5, 0x20, 0x21, 0x15, 0xE0, 0xC5, 0x8E, 0x56, 0xA4, 0x1D, 0x42, 0x41, 0x07, 0xDE,
        0x75, 0xE1, 0xCE, 0x14, 0xBD, 0x64, 0x2A, 0xBF, 0x6D, 0x0C, 0xA1, 0x7D, 0x82, 0xE4, 0x8B, 0x79,
        0x84, 0x5B, 0x24, 0x9D, 0x34, 0x48, 0x35, 0x43, 0x49, 0xFD, 0xD9, 0xD6, 0x3F, 0x29, 0x68, 0x3B,
        0xB8, 0x33, 0x57, 0xD8, 0x0E, 0x1B, 0xCB, 0xDA, 0xB5, 0x5D, 0x93, 0x99, 0x9E, 0xF9, 0x5C, 0x23,
        0x06, 0xBB, 0x77, 0xF3, 0x03, 0x97, 0x65, 0x3D, 0x3C, 0xEA, 0xD7, 0xF5, 0x1F, 0x02, 0xFE, 0x85,
        0xDD, 0xE5, 0x0A, 0x0D, 0x2C, 0x53, 0x26, 0x2E, 0xDC, 0xEE, 0x36, 0x8F, 0xA0, 0x61, 0x13, 0xB3,
    ),
    "2021_ACTIVITY_V1": (
        0x00, 0xF0, 0xA2, 0xE2, 0x8E, 0x56, 0xA4, 0x1D, 0xB5, 0x5D, 0x93, 0x99, 0x1E, 0xA9, 0x9A, 0xDF,
        0xED, 0x88, 0xE3, 0x98, 0x17, 0x46, 0x95, 0xA3, 0x69, 0xB1, 0x3A, 0xCD, 0xDC, 0xEE, 0x36, 0x8F,
        0xBC, 0x66, 0xC1, 0x7C, 0xAB, 0xD1, 0xC7, 0x28, 0x7A, 0x6E, 0x87, 0xA8, 0x67, 0x54, 0x5F, 0xD5,
        0xF4, 0xDB, 0x47, 0x96, 0x04, 0x58, 0x10, 0xAA, 0x52, 0x25, 0x71, 0x09, 0x94, 0xFB, 0xBA, 0xD3,
        0x9E, 0xF9, 0x5C, 0x23, 0x39, 0x4A, 0xBE, 0xFA, 0xE6, 0x2B, 0x60, 0xE8, 0x80, 0x5A, 0x7F, 0xFF,
        0xB6, 0x6B, 0xEB, 0x7E, 0x50, 0x74, 0x72, 0x31, 0x82, 0xE4, 0x8B, 0x79, 0x34, 0x48, 0x35, 0x43,
        0x1F, 0x02, 0xFE, 0x85, 0x6D, 0x0C, 0xA1, 0x7D, 0x49, 0xFD, 0xD9, 0xD6, 0x06, 0xBB, 0x77, 0xF3,
        0xE9, 0x12, 0xC9, 0xFC, 0x11, 0xAF, 0x2F, 0x40, 0xA6, 0x05, 0xEC, 0x89, 0xBD, 0x64, 0x2A, 0xBF,
        0xF6, 0x16, 0xC2, 0x81, 0x0E, 0x1B, 0xCB, 0xDA, 0x3F, 0x29, 0x68, 0x3B, 0xC8, 0x38, 0x27, 0x19,
        0x0B, 0x73, 0xA5, 0x20, 0xB4, 0xC6, 0x6C, 0x5E, 0x51, 0xC0, 0x9B, 0x83, 0xCA, 0x55, 0x37, 0xB2,
        0x84, 0x5B, 0x24, 0x9D, 0xB9, 0xD0, 0xF8, 0xF1, 0x1A, 0xE7, 0x91, 0x59, 0xC3, 0xAE, 0x08, 0x9F,
        0x75, 0xE1, 0xCE, 0x14, 0xA0, 0x61, 0x13, 0xB3, 0xCF, 0x90, 0x92, 0x2D, 0x70, 0x8C, 0x4E, 0x4B,
        0xB8, 0x33, 0x57, 0xD8, 0xF7, 0xB7, 0xAD, 0x62, 0xD4, 0x45, 0x6F, 0x4F, 0x03, 0x97, 0x65, 0x3D,
        0x22, 0x32, 0x8D, 0xF2, 0x44, 0xAC, 0xA7, 0x18, 0x42, 0x41, 0x07, 0xDE, 0xDD, 0xE5, 0x0A, 0x0D,
        0x9C, 0x86, 0x1C, 0xB0, 0x6A, 0x3E, 0x7B, 0xCC, 0x3C, 0xEA, 0xD7, 0xF5, 0x2C, 0x53, 0x26, 0x2E,
        0x76, 0x30, 0x01, 0xD2, 0x0F, 0x78, 0xC4, 0xEF, 0x4C, 0x8A, 0x63, 0x4D, 0x21, 0x15, 0xE0, 0xC5,
    ),
    "ACTIVITY_FILE_VER_1": (
        0x00, 0xF0, 0xA2, 0xE2, 0xED, 0x88, 0xE3, 0x98, 0xBC, 0x66, 0xC1, 0x7C, 0xF4, 0xDB, 0x47, 0x96,
        0x9E, 0xF9, 0x5C, 0x23, 0xB6, 0x6B, 0xEB, 0x7E, 0x1F, 0x02, 0xFE, 0x85, 0xE9, 0x12, 0xC9, 0xFC,
        0xF6, 0x16, 0xC2, 0x81, 0x0B, 0x73, 0xA5, 0x20, 0x84, 0x5B, 0x24, 0x9D, 0x75, 0xE1, 0xCE, 0x14,
        0xB8, 0x33, 0x57, 0xD8, 0x22, 0x32, 0x8D, 0xF2, 0x9C, 0x86, 0x1C, 0xB0, 0x76, 0x30, 0x01, 0xD2,
        0x42, 0x41, 0x07, 0xDE, 0x4C, 0x8A, 0x63, 0x4D, 0x51, 0xC0, 0x9B, 0x83, 0x82, 0xE4, 0x8B, 0x79,
        0xE6, 0x2B, 0x60, 0xE8, 0xA6, 0x05, 0xEC, 0x89, 0x49, 0xFD, 0xD9, 0xD6, 0xD4, 0x45, 0x6F, 0x4F,
        0x52, 0x25, 0x71, 0x09, 0x3F, 0x29, 0x68, 0x3B, 0x1A, 0xE7, 0x91, 0x59, 0x7A, 0x6E, 0x87, 0xA8,
        0x69, 0xB1, 0x3A, 0xCD, 0x3C, 0xEA, 0xD7, 0xF5, 0xCF, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99,
        0x1E, 0xA9, 0x9A, 0xDF, 0x70, 0x8C, 0x4E, 0x4B, 0xDC, 0xEE, 0x36, 0x8F, 0xC3, 0xAE, 0x08, 0x9F,
        0x2C, 0x53, 0x26, 0x2E, 0x67, 0x54, 0x5F, 0xD5, 0xC8, 0x38, 0x27, 0x19, 0x03, 0x97, 0x65, 0x3D,
        0xBD, 0x64, 0x2A, 0xBF, 0x34, 0x48, 0x35, 0x43, 0x21, 0x15, 0xE0, 0xC5, 0x0F, 0x78, 0xC4, 0xEF,
        0x44, 0xAC, 0xA7, 0x18, 0xA0, 0x61, 0x13, 0xB3, 0xB4, 0xC6, 0x6C, 0x5E, 0x11, 0xAF, 0x2F, 0x40,
        0x50, 0x74, 0x72, 0x31, 0x04, 0x58, 0x10, 0xAA, 0x17, 0x46, 0x95, 0xA3, 0x94, 0xFB, 0xBA, 0xD3,
        0x06, 0xBB, 0x77, 0xF3, 0x80, 0x5A, 0x7F, 0xFF, 0xCA, 0x55, 0x37, 0xB2, 0xDD, 0xE5, 0x0A, 0x0D,
        0x6A, 0x3E, 0x7B, 0xCC, 0xF7, 0xB7, 0xAD, 0x62, 0xB9, 0xD0, 0xF8, 0xF1, 0x0E, 0x1B, 0xCB, 0xDA,
        0x6D, 0x0C, 0xA1, 0x7D, 0x39, 0x4A, 0xBE, 0xFA, 0xAB, 0xD1, 0xC7, 0x28, 0x8E, 0x56, 0xA4, 0x1D,
    ),
    "BATTLEPASS": (
        0x00, 0xF0, 0xA2, 0xE2, 0xED, 0x88, 0xE3, 0x98, 0xBC, 0x66, 0xC1, 0x7C, 0xF4, 0xDB, 0x47, 0x96,
        0x9E, 0xF9, 0x5C, 0x23, 0xB6, 0x6B, 0xEB, 0x7E, 0x1F, 0x02, 0xFE, 0x85, 0xE9, 0x12, 0xC9, 0xFC,
        0xF6, 0x16, 0xC2, 0x81, 0x0B, 0x73, 0xA5, 0x20, 0x84, 0x5B, 0x24, 0x9D, 0x75, 0xE1, 0xCE, 0x14,
        0xB8, 0x33, 0x57, 0xD8, 0x22, 0x32, 0x8D, 0xF2, 0x9C, 0x86, 0x1C, 0xB0, 0x76, 0x30, 0x01, 0xD2,
        0x42, 0x41, 0x07, 0xDE, 0x4C, 0x8A, 0x63, 0x4D, 0x51, 0xC0, 0x9B, 0x83, 0x82, 0xE4, 0x8B, 0x79,
        0xE6, 0x2B, 0x60, 0xE8, 0xA6, 0x05, 0xEC, 0x89, 0x49, 0xFD, 0xD9, 0xD6, 0xD4, 0x45, 0x6F, 0x4F,
        0x52, 0x25, 0x71, 0x09, 0x3F, 0x29, 0x68, 0x3B, 0x1A, 0xE7, 0x91, 0x59, 0x7A, 0x6E, 0x87, 0xA8,
        0x69, 0xB1, 0x3A, 0xCD, 0x3C, 0xEA, 0xD7, 0xF5, 0xCF, 0x90, 0x92, 0x2D, 0xB5, 0x5D, 0x93, 0x99,
        0x1E, 0xA9, 0x9A, 0xDF, 0x70, 0x8C, 0x4E, 0x4B, 0xDC, 0xEE, 0x36, 0x8F, 0xC3, 0xAE, 0x08, 0x9F,
        0x2C, 0x53, 0x26, 0x2E, 0x67, 0x54, 0x5F, 0xD5, 0xC8, 0x38, 0x27, 0x19, 0x03, 0x97, 0x65, 0x3D,
        0xBD, 0x64, 0x2A, 0xBF, 0x34, 0x48, 0x35, 0x43, 0x21, 0x15, 0xE0, 0xC5, 0x0F, 0x78, 0xC4, 0xEF,
        0x44, 0xAC, 0xA7, 0x18, 0xA0, 0x61, 0x13, 0xB3, 0xB4, 0xC6, 0x6C, 0x5E, 0x11, 0xAF, 0x2F, 0x40,
        0x50, 0x74, 0x72, 0x31, 0x04, 0x58, 0x10, 0xAA, 0x17, 0x46, 0x95, 0xA3, 0x94, 0xFB, 0xBA, 0xD3,
        0x06, 0xBB, 0x77, 0xF3, 0x80, 0x5A, 0x7F, 0xFF, 0xCA, 0x55, 0x37, 0xB2, 0xDD, 0xE5, 0x0A, 0x0D,
        0x6A, 0x3E, 0x7B, 0xCC, 0xF7, 0xB7, 0xAD, 0x62, 0xB9, 0xD0, 0xF8, 0xF1, 0x0E, 0x1B, 0xCB, 0xDA,
        0x6D, 0x0C, 0xA1, 0x7D, 0x39, 0x4A, 0xBE, 0xFA, 0xAB, 0xD1, 0xC7, 0x28, 0x8E, 0x56, 0xA4, 0x1C,
    ),
    "2021_CLASS_CONST_V1": (
        0x00, 0xF0, 0x4B, 0xDC, 0xC6, 0x21, 0xD5, 0xC8, 0xCC, 0xF7, 0xAC, 0xA7, 0x9F, 0x52, 0xE8, 0xA6,
        0x99, 0x50, 0x8C, 0x4E, 0x3E, 0xFC, 0xDE, 0x4C, 0xAA, 0x17, 0x79, 0x6D, 0x14, 0x6A, 0x6B, 0xEB,
        0x2E, 0x67, 0xEA, 0x22, 0xF9, 0x5C, 0x09, 0x3F, 0x28, 0x7B, 0x58, 0x10, 0xB1, 0x3A, 0x4D, 0x51,
        0x9D, 0x75, 0xCD, 0x3C, 0x0D, 0x69, 0xAF, 0x2F, 0x46, 0x95, 0x45, 0x6F, 0xDF, 0x70, 0x47, 0x96,
        0xA2, 0xE2, 0xFD, 0xD9, 0x20, 0x84, 0x54, 0x5F, 0xEF, 0x2C, 0x5A, 0x7F, 0xED, 0x88, 0xBF, 0x34,
        0x5D, 0x93, 0xFF, 0xCA, 0xA9, 0x9A, 0x7D, 0x39, 0x81, 0x0B, 0xD6, 0xD4, 0xC5, 0x0F, 0x7E, 0x1F,
        0x53, 0x26, 0x30, 0x01, 0xAE, 0x08, 0x29, 0x68, 0x78, 0xC4, 0x86, 0x1C, 0xBB, 0x77, 0x8A, 0x63,
        0xE1, 0xCE, 0x61, 0x13, 0xE3, 0x98, 0xC1, 0x7C, 0x73, 0xA5, 0x33, 0x57, 0xB2, 0xDD, 0xF4, 0xDB,
        0x43, 0xD7, 0x89, 0x49, 0xB3, 0xB4, 0x32, 0x8D, 0x90, 0x92, 0x56, 0xA4, 0xD1, 0xC7, 0xF2, 0x9C,
        0x62, 0xB9, 0x55, 0x37, 0xE5, 0x0A, 0x0C, 0xA1, 0xA8, 0x9E, 0x64, 0x2A, 0x74, 0x72, 0x83, 0x82,
        0x8F, 0xC3, 0xD2, 0x06, 0x23, 0xB6, 0xE4, 0x8B, 0x2D, 0xB5, 0x97, 0x65, 0xC0, 0x9B, 0xD0, 0xF8,
        0x02, 0xFE, 0x18, 0xA0, 0x15, 0xE0, 0x3D, 0x44, 0xD8, 0x87, 0xA3, 0x94, 0xDA, 0xE6, 0x6E, 0x8E,
        0xF5, 0xCF, 0x1D, 0x1E, 0x5B, 0x24, 0xF1, 0x0E, 0x2B, 0x60, 0x19, 0x03, 0xFA, 0xAB, 0x41, 0x07,
        0xB7, 0xAD, 0x4F, 0xB8, 0xF3, 0x80, 0x5E, 0x11, 0xE7, 0x91, 0xFB, 0xBA, 0x31, 0x04, 0x40, 0x42,
        0xEE, 0x36, 0xD3, 0xBD, 0x12, 0xC9, 0x59, 0x7A, 0x16, 0xC2, 0x05, 0xEC, 0x38, 0x27, 0x4A, 0xBE,
        0x85, 0xE9, 0xB0, 0x76, 0x25, 0x71, 0x48, 0x35, 0x3B, 0x1A, 0xF6, 0x6C, 0x1B, 0xCB, 0xBC, 0x66,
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
    if mode in ("item", "skill", "crow", "lev", "mst", "ims", "asf", "codex", "bp", "classconst"):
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
        elif mode == "ims":
            if ver >= 0x0201:
                enc_type = "2021_ITEM_MIX_V1"
            elif ver >= 0x0102:
                enc_type = "OLD"
        elif mode == "asf":
            if ver >= 0x0003:
                enc_type = "2021_ACTIVITY_V1"
            elif ver >= 0x0001:
                enc_type = "ACTIVITY_FILE_VER_1"
        elif mode == "codex":
            if ver >= 0x0001:
                enc_type = "ACTIVITY_FILE_VER_1"
        elif mode == "bp":
            if ver >= 0x0001:
                enc_type = "BATTLEPASS"
        elif mode == "classconst":
            if ver >= 0x0101:
                enc_type = "2021_CLASS_CONST_V1"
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
    text = "".join(ch for ch in text if ord(ch) >= 0x20 and ord(ch) != 0x7F)
    return text.strip()


def decode_ran_bytes(raw_bytes: bytes) -> str:
    if not raw_bytes:
        return ""
    if b"\x00" in raw_bytes:
        raw_bytes = raw_bytes.split(b"\x00", 1)[0]
    for enc in ("cp874", "cp949", "cp950", "utf-8"):
        try:
            return raw_bytes.decode(enc, errors="strict")
        except UnicodeDecodeError:
            continue
    return raw_bytes.decode("cp874", errors="replace")


def decode_strtable_text(raw_bytes: bytes) -> str:
    """Decode *StrTable.txt lines with cp874 strict first (avoiding cp874->UTF-8 false positives),
    falling back to utf-8, cp949, cp950 strict, then cp874 replace."""
    lines_out: list[str] = []
    for raw_ln in raw_bytes.splitlines():
        decoded = None
        for enc in ("cp874", "utf-8", "cp949", "cp950"):
            try:
                decoded = raw_ln.decode(enc, errors="strict")
                break
            except UnicodeDecodeError:
                continue
        if decoded is None:
            decoded = raw_ln.decode("cp874", errors="replace")
        lines_out.append(decoded)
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
        "skillstrtable_.txt",
        "crowstrtable.txt",
        "mapslist.ini",
        "rank.ini",
        "exptable_pc.bin",
        "exptable_max.bin",
        "exptable_max_2nd.bin",
        "setoptiondata.sdsf",
        "setoptiongen.sgsf",
        "taxistation.tsf",
        "taxistation.ini",
        "busstation.ini",
        "busmain.ini",
        "bus3rdevent.ini",
        "busdbs.ini",
        "busextra.ini",
        "busschoolwar.ini",
        "busssryun.ini",
        "npc_bus_w_vacation.ini",
        # Phase G (v4.9.0) targets
        "searchitemlist.txt",
        "skill_purchase.ini",
        "pandorabox.ini",
        "partyfinder.ini",
        "dailylogin.ini",
        "battlepass.ini",
        "pkcombo.ini",
        "emoticon.ini",
        "colortable.ini",
        "tip.txt",
        "transformskinset.ini",
        "chaosmachine.ini",
        "default.charclass",
        "itemchar.ini",
        "itemclub.ini",
        "itemuser.ini",
        "map_drop_filter.ini",
        "param.ini",
    }

    def glogic_filter(bn: str) -> bool:
        return (
            bn in glogic_targets
            or bn.endswith(".crowsale")
            or bn.endswith(".npcshop")
            or bn.endswith(".npcex")
            or bn.endswith(".ims")
            or bn.endswith(".asf")
            or bn.endswith(".bp")
            or bn.endswith(".cpshop")
            or bn.endswith(".cshop")
            or bn.endswith(".classconst")
            or bn.endswith(".charset")
            or bn.endswith(".hlp")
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
        if bn.endswith(".ims"):
            return "ims"
        if bn == "codex.asf":
            return "codex"
        if bn.endswith(".asf"):
            return "asf"
        if bn.endswith(".bp"):
            return "bp"
        if bn.endswith(".classconst"):
            return "classconst"
        if bn in ("setoptiondata.sdsf", "setoptiongen.sgsf", "taxistation.tsf") or bn.endswith(".hlp"):
            return "raw"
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
        field_file_raw, p_icon = r_str(b1, p_icon)
        field_file = clean_tsv_field(os.path.basename(field_file_raw.strip()).lower())
        inven_file, p_icon = r_str(b1, p_icon)
        inven_dds = os.path.basename(inven_file.strip())
        if inven_dds:
            icon_rows_map[(mid, sid)] = (inven_dds, icon_x, icon_y, em_item_type)

        clean_isf_name = clean_tsv_field(str_name)
        if clean_isf_name and not re.match(r"^IN_\d+_\d+$", clean_isf_name):
            isf_names[(mid, sid)] = clean_isf_name

        suit_type = 0
        hand_flags = 0
        atk_type = 0
        atk_low = atk_high = defense = 0
        hit_rate = avoid_rate = 0
        addons_list: list[str] = []
        rf = ri = re_ = rp = rs = 0
        if 2 in blks:
            _, b2 = blks[2]
            suit_type = struct.unpack_from("<I", b2, 0)[0]
            if len(b2) >= 8:
                hand_flags = struct.unpack_from("<I", b2, 4)[0]
            atk_low, atk_high = struct.unpack_from("<HH", b2, 12)
            defense = struct.unpack_from("<h", b2, 16)[0]
            if len(b2) >= 22:
                hit_rate, avoid_rate = struct.unpack_from("<hh", b2, 18)
            rf, ri, re_, rp, rs = struct.unpack_from("<5h", b2, 22)
            if len(b2) >= 36:
                atk_type = struct.unpack_from("<I", b2, 32)[0]
            if len(b2) >= 108:
                for ai in range(4):
                    at, av = struct.unpack_from("<Ii", b2, 76 + ai * 8)
                    if 0 < at <= 17 and av != 0:
                        addons_list.append(f"{at}:{av}")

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
            str(atk_type),
            str(hand_flags),
            field_file,
            str(hit_rate),
            str(avoid_rate),
            ",".join(addons_list),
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
    effect_rows: list[list[str]] = []

    def _norm_egp_array(vals: list[str]) -> str:
        stems = [
            os.path.splitext(os.path.basename(v.strip()))[0].lower()
            for v in vals
        ]
        s0 = stems[0] if stems else ""
        diffs = [f"{i}:{st}" for i, st in enumerate(stems[1:], 1) if st and st != s0]
        if diffs:
            return f"{s0}|" + ",".join(diffs)
        return s0

    for _ in range(num):
        _sver, off = r_u32(d, off)
        mid = sid = 0
        dw_max_level = 9
        dw_grade = 0
        em_apply = em_role = em_action = 0
        w_tar_range = 0
        need_weapon_l = 25
        need_weapon_r = 25
        em_impact_side = em_impact_tar = em_impact_realm = 0
        apply_range = 0
        use_sp = use_mp = use_hp = 0
        req_arrow_lvl_s = req_bullet_lvl_s = req_charm_lvl_s = ""
        use_mp_lvl_s = use_sp_lvl_s = use_hp_lvl_s = cooldown_lvl_s = ""
        hidden_weapon = 0
        cooldown = duration = basic_lv0 = basic_lvmax = 0.0
        learn_lv = learn_skp = 0
        learn_req_mid = learn_req_sid = -1
        learn_req_sklv = 0
        req_pow = req_dex = req_int = req_str = req_spi = req_stm = 0
        icon_main = icon_sub = 0
        icon_file = ""
        desc = ""
        ext_data: dict | None = None
        transform_skin_id = -1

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
                if bsz >= 84:
                    need_weapon_l, need_weapon_r = struct.unpack_from("<II", d, off + 76)
                off += bsz
            elif bid == 2:
                p = off + 12
                lvl_data = []
                for _lv in range(9):
                    f_delay, f_life = struct.unpack_from("<ff", d, p)
                    w_apply_range = struct.unpack_from("<H", d, p + 8)[0]
                    f_basic_var = struct.unpack_from("<f", d, p + 20)[0]
                    w_use_arrow, w_use_charm, w_use_bullet = struct.unpack_from("<HHH", d, p + 24)
                    w_use_hp, w_use_mp, w_use_sp = struct.unpack_from("<HHH", d, p + 32)
                    lvl_data.append((
                        f_delay, f_life, w_apply_range, f_basic_var,
                        w_use_hp, w_use_mp, w_use_sp,
                        w_use_arrow, w_use_bullet, w_use_charm,
                    ))
                    p += 52
                max_idx = min(max(dw_max_level, 1), 9) - 1
                cooldown, duration, apply_range, basic_lv0, use_hp, use_mp, use_sp = lvl_data[0][:7]
                basic_lvmax = lvl_data[max_idx][3]
                req_arrow_lvl_s = ",".join(str(row[7]) for row in lvl_data)
                req_bullet_lvl_s = ",".join(str(row[8]) for row in lvl_data)
                req_charm_lvl_s = ",".join(str(row[9]) for row in lvl_data)
                use_mp_lvl_s = ",".join(str(row[5]) for row in lvl_data)
                use_sp_lvl_s = ",".join(str(row[6]) for row in lvl_data)
                use_hp_lvl_s = ",".join(str(row[4]) for row in lvl_data)
                cooldown_lvl_s = ",".join(
                    (f"{row[0]:.3f}".rstrip("0").rstrip(".") or "0") if row[0] else "0"
                    for row in lvl_data
                )
                p += 4 + 9 * 12
                imp_n, p = r_u32(d, p)
                p += imp_n * 76
                spec_n, p = r_u32(d, p)
                for _si in range(spec_n):
                    em_spec, _ = r_u32(d, p)
                    if em_spec == 49:  # EMSPECA_TRANSFORM
                        var1 = struct.unpack_from("<f", d, p + 4)[0]
                        transform_skin_id = int(round(var1))
                    p += 4 + 9 * 28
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
                if _bver >= 0x0203 and bsz >= 256:
                    hidden_weapon = 1 if struct.unpack_from("<I", d, p + 252)[0] != 0 else 0
                off += bsz
            elif bid == 4:
                anim_main, anim_sub, icon_nid = struct.unpack_from("<III", d, off)
                icon_main, icon_sub = icon_nid & 0xFFFF, (icon_nid >> 16) & 0xFFFF
                p = off + 12
                icon_file, p = r_str(d, p)
                desc, p = r_str(d, p)
                targ_time, targ_pos_a, targ_pos_b, delay4dmg = struct.unpack_from("<IIIf", d, p)
                p += 16
                holdout_raw, p = r_str(d, p)
                self_zones = []
                for _z in range(3):
                    zt, zp = struct.unpack_from("<II", d, p)
                    p += 8
                    z_strs = []
                    for _e in range(9):
                        zs, p = r_str(d, p)
                        z_strs.append(zs)
                    self_zones.append((zt, zp, _norm_egp_array(z_strs)))
                targ_one = d[p]
                p += 1
                targ_strs = []
                for _e in range(9):
                    ts, p = r_str(d, p)
                    targ_strs.append(ts)
                targ_egp = _norm_egp_array(targ_strs)
                targ_zones = []
                for _z in range(3):
                    zt, zp = struct.unpack_from("<II", d, p)
                    p += 8
                    z_strs = []
                    for _e in range(9):
                        zs, p = r_str(d, p)
                        z_strs.append(zs)
                    targ_zones.append((zt, zp, _norm_egp_array(z_strs)))
                body_entries = []
                for _z in range(3):
                    bt = struct.unpack_from("<I", d, p)[0]
                    p += 4
                    b_strs = []
                    for _e in range(9):
                        bs, p = r_str(d, p)
                        b_strs.append(bs)
                    body_entries.append((bt, _norm_egp_array(b_strs)))
                # GLSkillExData order: TARGBODY01 (0), TARGBODY02 (1), SELFBODY (2)
                p += 16
                off = p
                holdout_egp = os.path.splitext(os.path.basename(holdout_raw.strip()))[0].lower()
                ext_data = {
                    "anim_main": anim_main,
                    "anim_sub": anim_sub,
                    "delay": delay4dmg,
                    "targ_time": targ_time,
                    "targ_pos_a": targ_pos_a,
                    "targ_pos_b": targ_pos_b,
                    "targ_one": targ_one,
                    "targ_egp": targ_egp,
                    "self_zones": self_zones,
                    "targ_zones": targ_zones,
                    "self_body": body_entries[2],
                    "targ_body1": body_entries[0],
                    "targ_body2": body_entries[1],
                    "holdout_egp": holdout_egp,
                }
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
            str(transform_skin_id),
            str(need_weapon_l),
            str(need_weapon_r),
            req_arrow_lvl_s,
            req_bullet_lvl_s,
            req_charm_lvl_s,
            use_mp_lvl_s,
            use_sp_lvl_s,
            use_hp_lvl_s,
            cooldown_lvl_s,
            str(hidden_weapon),
        ])
        if ext_data is not None:
            delay_f = ext_data["delay"] if math.isfinite(ext_data["delay"]) else 0.0
            delay_s = f"{delay_f:.3f}".rstrip("0").rstrip(".") if delay_f else "0"
            sz1, sz2, sz3 = ext_data["self_zones"]
            tz1, tz2, tz3 = ext_data["targ_zones"]
            sb_t, sb_e = ext_data["self_body"]
            tb1_t, tb1_e = ext_data["targ_body1"]
            tb2_t, tb2_e = ext_data["targ_body2"]
            effect_rows.append([
                str(mid),
                str(sid),
                str(ext_data["anim_main"]),
                str(ext_data["anim_sub"]),
                delay_s,
                str(ext_data["targ_time"]),
                str(ext_data["targ_pos_a"]),
                str(ext_data["targ_pos_b"]),
                str(ext_data["targ_one"]),
                clean_tsv_field(ext_data["targ_egp"]),
                str(sz1[0]), str(sz1[1]), clean_tsv_field(sz1[2]),
                str(sz2[0]), str(sz2[1]), clean_tsv_field(sz2[2]),
                str(sz3[0]), str(sz3[1]), clean_tsv_field(sz3[2]),
                str(tz1[0]), str(tz1[1]), clean_tsv_field(tz1[2]),
                str(tz2[0]), str(tz2[1]), clean_tsv_field(tz2[2]),
                str(tz3[0]), str(tz3[1]), clean_tsv_field(tz3[2]),
                str(sb_t), clean_tsv_field(sb_e),
                str(tb1_t), clean_tsv_field(tb1_e),
                str(tb2_t), clean_tsv_field(tb2_e),
                clean_tsv_field(ext_data["holdout_egp"]),
            ])
    if off != len(d):
        raise RuntimeError(f"skill.ssf parse did not reach EOF: {off} != {len(d)}")
    return rows, icon_rows_map, effect_rows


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
        currency_shop = ""
        contribution_shop = ""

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
                currency_shop, p = r_str(d, p)
                contribution_shop, p = r_str(d, p)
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
            "currency_shop": os.path.basename(currency_shop.strip()),
            "contribution_shop": os.path.basename(contribution_shop.strip()),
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
        if info.get("currency_shop"):
            files.append(info["currency_shop"].lower())
        if info.get("contribution_shop"):
            files.append(info["contribution_shop"].lower())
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
        tail = ml[off : off + 35]
        off += 35
        b_use_auto_potion = 1 if len(tail) > 27 and tail[27] else 0
        b_use_auto_pilot = 1 if len(tail) > 29 and tail[29] else 0
        b_boss_map = 1 if len(tail) > 34 and tail[34] else 0
        maps[(mid, sid)] = {
            "lev_file": os.path.basename(str_file.strip()),
            "map_name": mname.strip(),
            "bgm_name": bgm.strip(),
            "used": b_used,
            "boss_map": b_boss_map,
            "use_auto_potion": b_use_auto_potion,
            "use_auto_pilot": b_use_auto_pilot,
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
        "bBossMap", "bUseAutoPotion", "bUseAutoPilot",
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
        appended.extend([
            str(ml_info.get("boss_map", 0) if ml_info else 0),
            str(ml_info.get("use_auto_potion", 0) if ml_info else 0),
            str(ml_info.get("use_auto_pilot", 0) if ml_info else 0),
        ])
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
# Phase C Parsers: MapEffectsRegistry, EffectEgpRegistry, RankRegistry
# ---------------------------------------------------------------------------

_EGP_TYPE_NAMES: dict[int, str] = {
    0x0002: "PARTICLESYS",
    0x0003: "GROUND",
    0x0004: "MESH",
    0x0005: "SEQUENCE",
    0x0006: "DECAL",
    0x0007: "CAMERA",
    0x0008: "BLURSYS",
    0x0009: "LIGHTING",
    0x0010: "MOVEROTATE",
    0x0011: "SKINMESH",
    0x0012: "WAVE",
    0x0013: "POINTLIGHT",
    0x0014: "MOVETARGET",
}


def _fmt_f(val: float, digits: int = 3) -> str:
    if not math.isfinite(val):
        return "0"
    if abs(val) < 1e-6:
        return "0"
    return f"{val:.{digits}f}".rstrip("0").rstrip(".") or "0"


def build_map_effects_registry(
    client_dir: str,
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
) -> list[list[str]]:
    map_dir = os.path.join(client_dir, "data", "map")
    wld_files = sorted(f for f in os.listdir(map_dir) if f.lower().endswith(".wld"))
    hdrs = [
        (0x0100, 329, struct.pack("<II", 0x0100, 329)),
        (0x0101, 357, struct.pack("<II", 0x0101, 357)),
        (0x0102, 357, struct.pack("<II", 0x0102, 357)),
        (0x0103, 357, struct.pack("<II", 0x0103, 357)),
        (0x0103, 365, struct.pack("<II", 0x0103, 365)),
    ]
    rows: list[list[str]] = []
    for fname in wld_files:
        wld_stem = os.path.splitext(fname)[0].lower()
        raw = open(os.path.join(map_dir, fname), "rb").read()
        cur = unwrap_envelope_loop(raw, keys, aes)
        if len(cur) < 132:
            continue
        wld_ver = struct.unpack_from("<I", cur, 128)[0]
        pay = cur[132:]
        if wld_ver >= 0x0206:
            pay = pay.translate(RCRYPT_DECRYPT_TABLES["2021_WLD1_V1"])
        elif wld_ver == 0x0205:
            pay = pay.translate(RCRYPT_DECRYPT_TABLES["WLD1_VER_4"])
        elif wld_ver == 0x0204:
            pay = pay.translate(RCRYPT_DECRYPT_TABLES["WLD1_VER_3"])
        elif wld_ver == 0x0203:
            pay = pay.translate(RCRYPT_DECRYPT_TABLES["WLD1_VER_2"])
        elif wld_ver >= 0x0200:
            pay = pay.translate(RCRYPT_DECRYPT_TABLES["WLD1_VER_1"])

        hits: list[tuple[int, int, str, str, float, float, float, float, float, float, float]] = []
        seen_off: set[int] = set()
        for dv, ds, hdr in hdrs:
            start = 0
            while True:
                i = pay.find(hdr, start)
                if i < 0:
                    break
                start = i + 1
                actual_sz = 365 if dv == 0x0103 else ds
                if i + 8 + actual_sz > len(pay) or i in seen_off:
                    continue
                val1 = 0.0
                val2 = 0.0
                if dv in (0x0100, 0x0101):
                    eff_name_raw = pay[i + 8 : i + 8 + 33]
                    egp_raw = pay[i + 8 + 33 : i + 8 + 33 + 260]
                    xform_off = i + 8 + 33 + 260
                elif dv == 0x0102:
                    egp_raw = pay[i + 8 : i + 8 + 260]
                    eff_name_raw = pay[i + 8 + 260 : i + 8 + 260 + 33]
                    xform_off = i + 8 + 260 + 33
                else:
                    val1, val2 = struct.unpack_from("<ff", pay, i + 8)
                    egp_raw = pay[i + 16 : i + 16 + 260]
                    eff_name_raw = pay[i + 16 + 260 : i + 16 + 260 + 33]
                    xform_off = i + 16 + 260 + 33

                egp_b = egp_raw.split(b"\x00", 1)[0]
                if not egp_b.lower().endswith(b".egp"):
                    continue
                try:
                    egp_str = egp_b.decode("ascii", errors="strict").strip()
                except UnicodeDecodeError:
                    continue
                egp_stem = os.path.splitext(os.path.basename(egp_str))[0].lower().lstrip("-")
                if not egp_stem:
                    continue

                if dv == 0x0100:
                    tx, ty, tz, rx, ry, rz, sx, sy, sz = struct.unpack_from("<9f", pay, xform_off)
                    yaw_deg = math.degrees(ry)
                    scale = (sx + sy + sz) / 3.0 if (sx or sy or sz) else 1.0
                else:
                    m = struct.unpack_from("<16f", pay, xform_off)
                    tx, ty, tz = m[12], m[13], m[14]
                    sx = math.sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2])
                    sy = math.sqrt(m[4] * m[4] + m[5] * m[5] + m[6] * m[6])
                    sz = math.sqrt(m[8] * m[8] + m[9] * m[9] + m[10] * m[10])
                    scale = (sx + sy + sz) / 3.0 if (sx or sy or sz) else 1.0
                    yaw_deg = math.degrees(math.atan2(m[8], m[0]))

                if not all(math.isfinite(x) for x in (tx, ty, tz, yaw_deg, scale, val1, val2)):
                    continue
                seen_off.add(i)
                eff_name = clean_tsv_field(decode_ran_bytes(eff_name_raw)) or egp_stem
                hits.append((i, dv, eff_name, egp_stem, tx, ty, tz, yaw_deg, scale, val1, val2))

        hits.sort(key=lambda item: item[0])
        for _, _, eff_name, egp_stem, tx, ty, tz, yaw_deg, scale, val1, val2 in hits:
            rows.append([
                wld_stem,
                eff_name,
                egp_stem,
                _fmt_f(tx, 3),
                _fmt_f(ty, 3),
                _fmt_f(tz, 3),
                _fmt_f(yaw_deg, 2),
                _fmt_f(scale, 3),
                _fmt_f(val1, 3),
                _fmt_f(val2, 3),
            ])
    return rows


def _egp_valid_movsound_at(pay: bytes, p: int) -> bool:
    if p < 0 or p + 16 > len(pay):
        return False
    mv, sv = struct.unpack_from("<HH", pay, p)
    if mv != 100 or sv not in (100, 101):
        return False
    if sv == 100:
        if p + 12 + 256 + 6 + 8 > len(pay):
            return False
        bl = struct.unpack_from("<i", pay, p + 12 + 256 + 2)[0]
        return bl in (0, 1)
    nlen = struct.unpack_from("<i", pay, p + 12)[0]
    if nlen < 0 or nlen > 260 or p + 16 + nlen + 4 + 8 > len(pay):
        return False
    bl = struct.unpack_from("<i", pay, p + 16 + nlen)[0]
    return bl in (0, 1)


def _egp_map_blend(tid: int, n_blend: int) -> int:
    if tid in (0x0004, 0x0008):  # MESH, BLURSYS (DxEffectMesh.cpp:563)
        if n_blend in (5, 6):
            return 1
        if n_blend in (1, 2, 3):
            return 2
        return 0
    # PARTICLESYS, GROUND, SEQUENCE, DECAL, LIGHTING (DxEffectGround/Sequence.cpp: 1,2,3 -> D3DBLEND_ONE)
    if n_blend in (1, 2, 3):
        return 0
    return 1


def _egp_cstr_stem(raw: bytes) -> str:
    s = raw.split(b"\x00", 1)[0].decode("ascii", errors="ignore")
    s = "".join(ch for ch in s if 0x20 <= ord(ch) < 0x7F).strip()
    if not s:
        return ""
    stem = os.path.splitext(os.path.basename(s.replace("\\", "/")))[0].lower()
    return clean_tsv_field(stem)


def _egp_extract_layer_fields(tid: int, nv: int, body: bytes) -> tuple[str, int, float, float, float, float, float, float, float, float, float, float, float]:
    # Default fields: tex_stem, blend_mode, cr, cg, cb, ca, sz_start, sz_end, rate, life, lx, ly, lz
    lx = ly = lz = 0.0
    if len(body) >= 64:
        m = struct.unpack_from("<16f", body, 0)
        if all(math.isfinite(x) for x in (m[12], m[13], m[14])):
            lx, ly, lz = m[12], m[13], m[14]

    tex_stem = ""
    blend_mode = 0
    cr, cg, cb, ca = 1.0, 1.0, 1.0, 1.0
    sz_start, sz_end = 15.0, 15.0
    rate, life = 1.0, 1.0

    # Determine property struct base offset inside body
    # Nodes with sAffineParts (36B) written in old versions:
    has_affine = (
        (tid == 0x0002 and nv <= 0x0104)
        or (tid == 0x0003 and nv <= 0x0101)
        or (tid == 0x0004 and nv <= 0x0104)
        or (tid == 0x0005 and nv <= 0x0101)
        or (tid == 0x0006 and nv <= 0x0100)
        or (tid == 0x0008 and nv <= 0x0101)
        or (tid == 0x0009 and nv <= 0x0101)
        or (tid == 0x0013 and nv <= 0x0100)
    )
    prop_off = 112 if has_affine else 76
    if prop_off + 16 > len(body):
        return tex_stem, blend_mode, cr, cg, cb, ca, sz_start, sz_end, rate, life, lx, ly, lz

    if tid == 0x0002:  # PARTICLESYS
        # Modern nv>=0x0106: PlayTime(8)+SleepTime(8) at +36..+52, dwFlag at +52
        # uParticlesPerSec, m_szTexture[256] at fixed tail-relative offsets
        tail_start = len(body) - 168  # 56 + 24 + 48 + 40 = 168 bytes after strings
        if tail_start >= prop_off:
            # Verify m_szEffFile present (nv >= 0x0106) vs absent (nv <= 0x0105)
            tex_rel = 116 if nv >= 0x0107 else (112 if nv in (0x0105, 0x0106) else 96)
            tex_off = prop_off + tex_rel
            if tex_off + 256 <= len(body):
                tex_stem = _egp_cstr_stem(body[tex_off : tex_off + 256])
            if tex_off >= prop_off + 4:
                u_pps = struct.unpack_from("<I", body, tex_off - 4)[0]
                if u_pps <= 10000:
                    rate = float(u_pps)
            if tail_start + 168 == len(body):
                sz_start, _, sz_end = struct.unpack_from("<3f", body, tail_start + 44)
                alpha_start, alpha_mid1, alpha_mid2, alpha_end = struct.unpack_from("<4f", body, tail_start + 64)
                cr, cg, cb, ca = struct.unpack_from("<4f", body, tail_start + 80)
                peak_a = max((x for x in (alpha_start, alpha_mid1, alpha_mid2, alpha_end, ca) if math.isfinite(x)), default=1.0)
                if peak_a > 0.0:
                    ca = max(ca, peak_a)
                life = struct.unpack_from("<f", body, tail_start + 136)[0]
                n_blend = struct.unpack_from("<i", body, tail_start + 160)[0]
                blend_mode = _egp_map_blend(tid, n_blend)
    elif tid == 0x0003:  # GROUND
        if len(body) >= 260:
            tex_stem = _egp_cstr_stem(body[-256:])
            n_blend = struct.unpack_from("<i", body, len(body) - 260)[0]
            blend_mode = _egp_map_blend(tid, n_blend)
            cr, cg, cb, ca = struct.unpack_from("<4f", body, len(body) - 308)
            sz_start = struct.unpack_from("<f", body, len(body) - 348)[0]
            sz_end = struct.unpack_from("<f", body, len(body) - 336)[0]
    elif tid == 0x0004:  # MESH
        tex_off = prop_off + 788
        if tex_off + 256 <= len(body):
            tex_stem = _egp_cstr_stem(body[tex_off : tex_off + 256])
            n_blend = struct.unpack_from("<i", body, tex_off + 260)[0]
            blend_mode = _egp_map_blend(tid, n_blend)
            sz_start = struct.unpack_from("<f", body, tex_off + 280)[0]
            sz_end = struct.unpack_from("<f", body, tex_off + 292)[0]
            cr, cg, cb, ca = struct.unpack_from("<4f", body, len(body) - 32)
    elif tid == 0x0005:  # SEQUENCE
        if len(body) >= 260:
            tex_stem = _egp_cstr_stem(body[-256:])
            n_blend = struct.unpack_from("<i", body, len(body) - 260)[0]
            blend_mode = _egp_map_blend(tid, n_blend)
            cr, cg, cb, ca = struct.unpack_from("<4f", body, len(body) - 332)
            sz_start = struct.unpack_from("<f", body, len(body) - 380)[0]
            sz_end = struct.unpack_from("<f", body, len(body) - 368)[0]
    elif tid == 0x0006:  # DECAL
        if len(body) >= 260:
            tex_stem = _egp_cstr_stem(body[-256:])
            n_blend = struct.unpack_from("<i", body, len(body) - 260)[0]
            blend_mode = _egp_map_blend(tid, n_blend)
            cr, cg, cb, ca = struct.unpack_from("<4f", body, len(body) - 308)
            sz_start = struct.unpack_from("<f", body, len(body) - 348)[0]
            sz_end = struct.unpack_from("<f", body, len(body) - 336)[0]
    elif tid == 0x0008:  # BLURSYS
        if len(body) >= 256:
            tex_stem = _egp_cstr_stem(body[-256:])
            n_blend = struct.unpack_from("<i", body, prop_off + 4)[0]
            blend_mode = _egp_map_blend(tid, n_blend)
            life = struct.unpack_from("<f", body, prop_off + 12)[0]
            sz_start, sz_end = struct.unpack_from("<2f", body, prop_off + 16)
            cr, cg, cb, ca = struct.unpack_from("<4f", body, len(body) - 288)
    elif tid == 0x0009:  # LIGHTING
        if len(body) >= 516:
            tex_stem = _egp_cstr_stem(body[-512:-256]) or _egp_cstr_stem(body[-256:])
            n_blend = struct.unpack_from("<i", body, len(body) - 516)[0]
            blend_mode = _egp_map_blend(tid, n_blend)
            cr, cg, cb, ca = struct.unpack_from("<4f", body, len(body) - 548)
    elif tid == 0x0011:  # SKINMESH
        if prop_off + 260 <= len(body):
            tex_stem = _egp_cstr_stem(body[prop_off + 4 : prop_off + 260])
    elif tid == 0x0013:  # POINTLIGHT
        if len(body) >= prop_off + 68:
            power_start = struct.unpack_from("<f", body, len(body) - 56)[0]
            scale_start = struct.unpack_from("<f", body, len(body) - 32)[0]
            cr, cg, cb, ca = struct.unpack_from("<4f", body, len(body) - 16)
            sz_start = scale_start
            sz_end = scale_start
            rate = power_start

    # Clamp non-finite / nonsensical floats safely
    def clamp_f(v: float, lo: float, hi: float, fallback: float) -> float:
        return max(lo, min(hi, v)) if math.isfinite(v) else fallback

    cr = clamp_f(cr, 0.0, 4.0, 1.0)
    cg = clamp_f(cg, 0.0, 4.0, 1.0)
    cb = clamp_f(cb, 0.0, 4.0, 1.0)
    ca = clamp_f(ca, 0.0, 4.0, 1.0)
    sz_start = clamp_f(sz_start, 0.0, 100000.0, 15.0)
    sz_end = clamp_f(sz_end, 0.0, 100000.0, sz_start)
    rate = clamp_f(rate, 0.0, 100000.0, 1.0)
    life = clamp_f(life, 0.0, 3600.0, 1.0)
    return tex_stem, blend_mode, cr, cg, cb, ca, sz_start, sz_end, rate, life, lx, ly, lz


def build_effect_egp_registry(
    effect_rcc_path: str,
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
) -> list[list[str]]:
    rows: list[list[str]] = []
    with zipfile.ZipFile(effect_rcc_path, "r") as zf:
        egp_members = sorted(
            (n for n in zf.namelist() if n.lower().endswith(".egp")),
            key=lambda n: os.path.splitext(os.path.basename(n))[0].lower(),
        )
        for member in egp_members:
            egp_stem = os.path.splitext(os.path.basename(member))[0].lower()
            raw = zf.read(member)
            unw = unwrap_envelope_loop(raw, keys, aes)
            if len(unw) < 136:
                continue
            grp_ver = struct.unpack_from("<I", unw, 132)[0]
            if grp_ver < 0x0100 or grp_ver > 0x0201 or grp_ver == 0x0107:
                continue
            pay = unw[136:]
            if grp_ver >= 0x0201:
                pay = pay.translate(RCRYPT_DECRYPT_TABLES["2021_EFFECT_GROUP_V1"])
            elif grp_ver == 0x0200:
                pay = pay.translate(RCRYPT_DECRYPT_TABLES["EFFECT_EGP_VER_1"])
            if len(pay) < 44:
                continue
            dw_flag = struct.unpack_from("<I", pay, 0)[0]
            is_loop = bool((dw_flag & 0x0001000) if grp_ver <= 0x0101 else (dw_flag & 0x0010000))
            flags_str = "Loop=1" if is_loop else ""

            off = 28 if grp_ver <= 0x0101 else 40
            b_valid = struct.unpack_from("<i", pay, off)[0]
            off += 4
            if not b_valid:
                continue

            egp_layers: list[list[str]] = []
            layer_idx = 0

            def walk(cur_o: int, tid: int) -> int:
                nonlocal layer_idx
                if cur_o + 8 > len(pay):
                    raise ValueError("EOF reading node header")
                nv, ns = struct.unpack_from("<II", pay, cur_o)
                cur_o += 8
                base_end = cur_o + ns
                if not _egp_valid_movsound_at(pay, base_end):
                    matched = False
                    for delta in (4, -8, -4, 8, 12, -12):
                        if _egp_valid_movsound_at(pay, base_end + delta):
                            base_end += delta
                            matched = True
                            break
                    if not matched:
                        raise ValueError(f"MovSound misalignment in {egp_stem}")
                body = pay[cur_o:base_end]
                cur_o = base_end

                # MovSoundVER(2), SoundVER(2), MinRange(4), MaxRange(4)
                _, snd_ver = struct.unpack_from("<HH", pay, cur_o)
                cur_o += 12
                if snd_ver == 100:
                    sfx_stem = _egp_cstr_stem(pay[cur_o : cur_o + 256])
                    cur_o += 256 + 2 + 4
                else:
                    nlen = struct.unpack_from("<i", pay, cur_o)[0]
                    cur_o += 4
                    if nlen < 0 or nlen > 512 or cur_o + nlen + 4 > len(pay):
                        raise ValueError(f"Invalid SMovSound len {nlen} in {egp_stem}")
                    sfx_stem = _egp_cstr_stem(pay[cur_o : cur_o + nlen])
                    cur_o += nlen + 4

                type_name = _EGP_TYPE_NAMES.get(tid, f"UNKNOWN_0x{tid:04X}")
                if tid in (0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0008, 0x0009, 0x0011, 0x0013):
                    tex_stem, blend_mode, cr, cg, cb, ca, sz_s, sz_e, rate, life, lx, ly, lz = _egp_extract_layer_fields(tid, nv, body)
                    egp_layers.append([
                        clean_tsv_field(egp_stem),
                        str(layer_idx),
                        f"0x{tid:04X}",
                        type_name,
                        tex_stem,
                        str(blend_mode),
                        _fmt_f(cr, 3),
                        _fmt_f(cg, 3),
                        _fmt_f(cb, 3),
                        _fmt_f(ca, 3),
                        _fmt_f(sz_s, 2),
                        _fmt_f(sz_e, 2),
                        _fmt_f(rate, 2),
                        _fmt_f(life, 2),
                        _fmt_f(lx, 2),
                        _fmt_f(ly, 2),
                        _fmt_f(lz, 2),
                        sfx_stem,
                        flags_str,
                    ])
                    layer_idx += 1

                b_sib = struct.unpack_from("<i", pay, cur_o)[0]
                cur_o += 4
                if b_sib:
                    st = struct.unpack_from("<I", pay, cur_o)[0]
                    cur_o += 4
                    cur_o = walk(cur_o, st)
                b_ch = struct.unpack_from("<i", pay, cur_o)[0]
                cur_o += 4
                if b_ch:
                    ct = struct.unpack_from("<I", pay, cur_o)[0]
                    cur_o += 4
                    cur_o = walk(cur_o, ct)
                return cur_o

            try:
                root_tid = struct.unpack_from("<I", pay, off)[0]
                walk(off + 4, root_tid)
                rows.extend(egp_layers)
            except Exception:
                # Skip corrupt/legacy .egp cleanly without halting sync
                continue
    return rows


def build_rank_registry(rank_ini_path: str) -> list[list[str]]:
    raw = open(rank_ini_path, "rb").read()
    text = raw.decode("utf-8", errors="replace")
    rows: list[list[str]] = []
    for line in text.splitlines():
        s = line.strip()
        if not s or s.startswith(";"):
            continue
        parts = s.split()
        if len(parts) < 4 or not parts[0].lower().startswith("rank"):
            continue
        idx_str = parts[0][4:]
        if not idx_str.isdigit():
            continue
        idx = int(idx_str)
        min_mmr = int(parts[1])
        rank_name = clean_tsv_field(parts[2])
        badge_file = clean_tsv_field(parts[3])
        asset_path = f"/Game/RanUI/Ranks/T_RanRank_{idx + 1:02d}.T_RanRank_{idx + 1:02d}"
        alt_asset_path = f"/Game/RanUI/Ranks2/T_RanRank2_{idx + 1:02d}.T_RanRank2_{idx + 1:02d}"
        rows.append([
            str(idx),
            str(min_mmr),
            rank_name,
            badge_file,
            asset_path,
            alt_asset_path,
        ])
    rows.sort(key=lambda r: int(r[0]))
    return rows


# ---------------------------------------------------------------------------
# Phase E (v4.7.0) Builders
# ---------------------------------------------------------------------------

_EFFCHAR_TYPE_NAMES: dict[int, str] = {
    0: "SINGLE",
    1: "BLUR",
    2: "CLONEBLUR",
    3: "DUST",
    4: "SHOCK",
    5: "ATTRIBUTE",
    6: "ARROW",
    7: "SPECULAR",
    8: "LEVEL",
    9: "EMIT",
    10: "ALPHA",
    11: "NEON",
    12: "MARK",
    13: "NOALPHA",
    14: "REFLECTION2",
    15: "AMBIENT",
    16: "DOT3",
    17: "MULTITEX",
    18: "GHOSTING",
    19: "SPECULAR2",
    20: "TOON",
    21: "TEXDIFF",
    22: "PARTICLE",
    23: "BONEPOSEFF",
    24: "BONELISTEFF",
    25: "USERCOLOR",
    26: "NORMALMAP",
    27: "LINE2BONE",
    28: "AROUNDEFFECT",
}


def _d3dcolor_to_rgba_str(val: int) -> str:
    a = ((val >> 24) & 0xFF) / 255.0
    r = ((val >> 16) & 0xFF) / 255.0
    g = ((val >> 8) & 0xFF) / 255.0
    b = (val & 0xFF) / 255.0
    return f"{_fmt_f(r, 3)},{_fmt_f(g, 3)},{_fmt_f(b, 3)},{_fmt_f(a, 3)}"


def _d3dxcolor_to_rgba_str(buf: bytes, off: int) -> str:
    if off + 16 > len(buf):
        return "1,1,1,1"
    r, g, b, a = struct.unpack_from("<4f", buf, off)
    if not all(math.isfinite(x) for x in (r, g, b, a)):
        return "1,1,1,1"
    r = max(0.0, min(4.0, r))
    g = max(0.0, min(4.0, g))
    b = max(0.0, min(4.0, b))
    a = max(0.0, min(4.0, a))
    return f"{_fmt_f(r, 3)},{_fmt_f(g, 3)},{_fmt_f(b, 3)},{_fmt_f(a, 3)}"


def _extract_effchar_layer(buf: bytes) -> tuple[int, str, str, str, str, str, str]:
    tid, ver, psz = struct.unpack_from("<III", buf, 0)
    prop = buf[12:]
    type_name = _EFFCHAR_TYPE_NAMES.get(tid, f"UNKNOWN_{tid}")
    egp_refs: list[str] = []
    tex_stems: list[str] = []
    seen_egp: set[str] = set()
    seen_tex: set[str] = set()

    for m in re.finditer(rb"([A-Za-z0-9_\-\.]+)\.(egp|dds|tga|bmp|png)\x00", prop, re.IGNORECASE):
        raw_name = m.group(0)[:-1].decode("ascii", errors="ignore").strip()
        stem = os.path.splitext(os.path.basename(raw_name))[0].lower()
        ext = m.group(2).decode("ascii", errors="ignore").lower()
        if not stem:
            continue
        if ext == "egp":
            if stem not in seen_egp:
                seen_egp.add(stem)
                egp_refs.append(stem)
        else:
            if stem not in seen_tex:
                seen_tex.add(stem)
                tex_stems.append(stem)

    dw_flag = 0
    color_rgba = "1,1,1,1"
    intensity = "1"

    if tid == 0:  # SINGLE
        if ver in (0x101, 0x102, 0x103):
            dw_flag = 0
        elif ver == 0x104 and len(prop) >= 8:
            dw_flag = struct.unpack_from("<I", prop, 4)[0]
        elif len(prop) >= 4:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
        if ver in (0x102, 0x103) and len(prop) >= 264 + 64 + 16:
            sc = struct.unpack_from("<f", prop, 340)[0]
            if math.isfinite(sc) and 0.0 < sc < 100.0:
                intensity = _fmt_f(sc, 3)
        elif ver >= 0x106 and len(prop) >= 24:
            sc = struct.unpack_from("<f", prop, 20)[0]
            if math.isfinite(sc) and 0.0 < sc < 100.0:
                intensity = _fmt_f(sc, 3)
    elif tid == 1:  # BLUR
        if len(prop) >= 4:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
        if ver == 0x104 and len(prop) >= 72:
            color_rgba = _d3dcolor_to_rgba_str(struct.unpack_from("<I", prop, 64)[0])
        elif ver >= 0x105 and len(prop) >= 16:
            color_rgba = _d3dcolor_to_rgba_str(struct.unpack_from("<I", prop, 12)[0])
    elif tid == 4:  # SHOCK
        if len(prop) >= 24:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
            full_t = struct.unpack_from("<f", prop, 4)[0]
            color_rgba = _d3dxcolor_to_rgba_str(prop, 8)
            if math.isfinite(full_t) and 0.0 < full_t < 100.0:
                intensity = _fmt_f(full_t, 3)
    elif tid == 6:  # ARROW
        if len(prop) >= 4:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
        if ver == 0x100 and len(prop) >= 40:
            color_rgba = _d3dcolor_to_rgba_str(struct.unpack_from("<I", prop, 36)[0])
        elif ver >= 0x101 and len(prop) >= 64:
            color_rgba = _d3dcolor_to_rgba_str(struct.unpack_from("<I", prop, 60)[0])
    elif tid == 8:  # LEVEL
        if len(prop) >= 24:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
            if ver == 0x101:
                color_rgba = _d3dxcolor_to_rgba_str(prop, 8)
            elif ver in (0x102, 0x103):
                color_rgba = _d3dxcolor_to_rgba_str(prop, 12)
            elif ver in (0x104, 0x105) and len(prop) >= 32:
                pwr = struct.unpack_from("<f", prop, 12)[0]
                if math.isfinite(pwr) and 0.0 <= pwr <= 1000.0:
                    intensity = _fmt_f(pwr, 3)
                color_rgba = _d3dxcolor_to_rgba_str(prop, 16)
            elif ver >= 0x106 and len(prop) >= 292:
                pwr = struct.unpack_from("<f", prop, 12)[0]
                if math.isfinite(pwr) and 0.0 <= pwr <= 1000.0:
                    intensity = _fmt_f(pwr, 3)
                color_rgba = _d3dxcolor_to_rgba_str(prop, 16 + 260)
    elif tid == 10:  # ALPHA
        if len(prop) >= 4:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
        if ver >= 0x102 and len(prop) >= 20:
            f_alpha = struct.unpack_from("<f", prop, 16)[0]
            if math.isfinite(f_alpha) and 0.0 <= f_alpha <= 10.0:
                intensity = _fmt_f(f_alpha, 3)
    elif tid == 11:  # NEON
        if len(prop) >= 4:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
        if ver in (0x102, 0x103, 0x104, 0x105) and len(prop) >= 12:
            color_rgba = _d3dcolor_to_rgba_str(struct.unpack_from("<I", prop, 8)[0])
        elif ver >= 0x106 and len(prop) >= 272:
            color_rgba = _d3dcolor_to_rgba_str(struct.unpack_from("<I", prop, 268)[0])
    elif tid == 13:  # NOALPHA
        if len(prop) >= 4:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
    elif tid == 14:  # REFLECTION2
        if len(prop) >= 24:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
            if ver == 0x101:
                color_rgba = _d3dxcolor_to_rgba_str(prop, 8)
            elif ver in (0x102, 0x103, 0x104) and len(prop) >= 28:
                color_rgba = _d3dxcolor_to_rgba_str(prop, 12)
            else:
                color_rgba = _d3dxcolor_to_rgba_str(prop, 4)
    elif tid == 15:  # AMBIENT
        if len(prop) >= 32:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
            f_src = struct.unpack_from("<f", prop, 12)[0]
            if math.isfinite(f_src) and 0.0 <= f_src <= 10.0:
                intensity = _fmt_f(f_src, 3)
            color_rgba = _d3dxcolor_to_rgba_str(prop, 16)
    elif tid == 17:  # MULTITEX
        if len(prop) >= 4:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
        if ver in (0x100, 0x101, 0x102) and len(prop) >= 28:
            color_rgba = _d3dxcolor_to_rgba_str(prop, 12)
        elif ver in (0x103, 0x104, 0x105) and len(prop) >= 32:
            color_rgba = _d3dxcolor_to_rgba_str(prop, 16)
        elif ver >= 0x106 and len(prop) >= 812:
            color_rgba = _d3dxcolor_to_rgba_str(prop, 796)
    elif tid == 18:  # GHOSTING
        if len(prop) >= 28:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
            color_rgba = _d3dcolor_to_rgba_str(struct.unpack_from("<I", prop, 24)[0])
            alpha_max = struct.unpack_from("<I", prop, 8)[0]
            if alpha_max <= 255:
                intensity = _fmt_f(alpha_max / 255.0, 3)
    elif tid == 21:  # TEXDIFF
        if len(prop) >= 44:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
            n_int = struct.unpack_from("<I", prop, 40)[0]
            if n_int <= 10:
                intensity = str(max(1, n_int + 1))
    elif tid == 24:  # BONELISTEFF
        if len(prop) >= 12:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
            color_rgba = _d3dcolor_to_rgba_str(struct.unpack_from("<I", prop, 8)[0])
    elif tid == 25:  # USERCOLOR
        if len(prop) >= 20:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
            color_rgba = _d3dxcolor_to_rgba_str(prop, 4)
    elif tid == 27:  # LINE2BONE
        if len(prop) >= 16:
            dw_flag = struct.unpack_from("<I", prop, 0)[0]
            color_rgba = _d3dcolor_to_rgba_str(struct.unpack_from("<I", prop, 12)[0])

    return (
        tid,
        type_name,
        ";".join(egp_refs),
        ";".join(tex_stems),
        color_rgba,
        intensity,
        f"0x{dw_flag:X}" if dw_flag else "0",
    )


def _parse_effchar_file_layers(cur: bytes, try_array_first: bool) -> list[tuple[int, bytes]] | None:
    def _run(is_arr: bool) -> list[tuple[int, bytes]] | None:
        p = 132
        out: list[tuple[int, bytes]] = []
        if is_arr:
            if p + 4 > len(cur):
                return None
            cnt_pieces = struct.unpack_from("<I", cur, p)[0]
            p += 4
            if cnt_pieces > 64:
                return None
            for _ in range(cnt_pieces):
                if p + 4 > len(cur):
                    return None
                has_p = struct.unpack_from("<i", cur, p)[0]
                p += 4
                if has_p not in (0, 1):
                    return None
                if has_p:
                    if p + 8 > len(cur):
                        return None
                    piece_type, n_eff = struct.unpack_from("<II", cur, p)
                    p += 8
                    if piece_type > 64 or n_eff > 64:
                        return None
                    for _ in range(n_eff):
                        if p + 4 > len(cur):
                            return None
                        bsz = struct.unpack_from("<I", cur, p)[0]
                        p += 4
                        if bsz < 12 or p + bsz > len(cur):
                            return None
                        out.append((piece_type, cur[p : p + bsz]))
                        p += bsz
        else:
            if p + 8 > len(cur):
                return None
            piece_type, n_eff = struct.unpack_from("<II", cur, p)
            p += 8
            if piece_type > 26 or n_eff < 1 or n_eff > 16:
                return None
            for _ in range(n_eff):
                if p + 4 > len(cur):
                    return None
                bsz = struct.unpack_from("<I", cur, p)[0]
                p += 4
                if bsz < 12 or p + bsz > len(cur):
                    return None
                out.append((piece_type, cur[p : p + bsz]))
                p += bsz
        return out if p == len(cur) else None

    if try_array_first:
        res = _run(True)
        return res if res is not None else _run(False)
    res = _run(False)
    return res if res is not None else _run(True)


def build_effect_char_registry(
    effect_char_rcc_path: str,
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
) -> list[list[str]]:
    rows: list[list[str]] = []
    with zipfile.ZipFile(effect_char_rcc_path, "r") as zf:
        members = sorted(
            zf.namelist(),
            key=lambda n: os.path.basename(n).lower(),
        )
        for nm in members:
            bn = os.path.basename(nm).lower()
            if not (bn.endswith(".effskin_a") or bn.endswith(".effskin")):
                continue
            cur = unwrap_envelope_loop(zf.read(nm), keys, aes)
            if len(cur) < 140:
                continue
            is_arr_pref = bn.endswith(".effskin_a")
            layers = _parse_effchar_file_layers(cur, is_arr_pref)
            if layers is None:
                raise RuntimeError(f"Failed exact EOF parse for EffectChar entry '{nm}'")
            # Determine if parsed as array by checking header rule
            d0, d1 = struct.unpack_from("<II", cur, 132)
            is_array = 0 if (d0 <= 26 and 1 <= d1 <= 16 and _parse_effchar_file_layers(cur, False) is not None) else 1
            for layer_idx, (piece_type, buf) in enumerate(layers):
                tid, tname, egp_ref, tex_stem, col_rgba, intensity, flags = _extract_effchar_layer(buf)
                rows.append([
                    clean_tsv_field(bn),
                    str(is_array),
                    str(piece_type),
                    str(layer_idx),
                    str(tid),
                    tname,
                    clean_tsv_field(egp_ref),
                    clean_tsv_field(tex_stem),
                    col_rgba,
                    intensity,
                    flags,
                ])
    return rows


def build_anim_cfg_registry(
    animation_rcc_path: str,
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
) -> list[list[str]]:
    inv_1 = RCRYPT_DECRYPT_TABLES["ANI_CFG_VER_1"]
    inv_2021 = RCRYPT_DECRYPT_TABLES["2021_ANI_CFG_V1"]

    def _snd_102(b: bytes, o: int) -> list[str]:
        cnt = struct.unpack_from("<i", b, o)[0]
        out: list[str] = []
        for i in range(max(0, min(cnt, 6))):
            fn = decode_ran_bytes(b[o + 4 + i * 32 : o + 4 + (i + 1) * 32]).strip()
            lp = struct.unpack_from("<i", b, o + 208 + i * 4)[0]
            fr = struct.unpack_from("<H", b, o + 244 + i * 2)[0]
            if fn:
                ws = os.path.splitext(os.path.basename(fn))[0].lower()
                out.append(f"{ws}:{fr}:{1 if lp else 0}")
        return out

    def _snd_103(b: bytes, o: int) -> list[str]:
        cnt = struct.unpack_from("<i", b, o)[0]
        out: list[str] = []
        for i in range(max(0, min(cnt, 10))):
            fn = decode_ran_bytes(b[o + 4 + i * 32 : o + 4 + (i + 1) * 32]).strip()
            lp = struct.unpack_from("<i", b, o + 344 + i * 4)[0]
            fr = struct.unpack_from("<H", b, o + 404 + i * 2)[0]
            if fn:
                ws = os.path.splitext(os.path.basename(fn))[0].lower()
                out.append(f"{ws}:{fr}:{1 if lp else 0}")
        return out

    def _snd_cur(b: bytes, o: int) -> list[str]:
        cnt = struct.unpack_from("<i", b, o)[0]
        out: list[str] = []
        for i in range(max(0, min(cnt, 10))):
            fn = decode_ran_bytes(b[o + 4 + i * 32 : o + 4 + (i + 1) * 32]).strip()
            lp = struct.unpack_from("<i", b, o + 324 + i * 4)[0]
            fr = struct.unpack_from("<H", b, o + 364 + i * 2)[0]
            if fn:
                ws = os.path.splitext(os.path.basename(fn))[0].lower()
                out.append(f"{ws}:{fr}:{1 if lp else 0}")
        return out

    rows: list[list[str]] = []
    with zipfile.ZipFile(animation_rcc_path, "r") as zf:
        members = sorted(
            (n for n in zf.namelist() if n.lower().endswith(".cfg")),
            key=lambda n: os.path.splitext(os.path.basename(n))[0].lower(),
        )
        for nm in members:
            cfg_stem = os.path.splitext(os.path.basename(nm))[0].lower()
            cur = unwrap_envelope_loop(zf.read(nm), keys, aes)
            if len(cur) < 136:
                continue
            ver = struct.unpack_from("<I", cur, 128)[0]
            b = cur[132:]
            if ver == 0x200:
                b = b.translate(inv_1)
            elif ver >= 0x201:
                b = b.translate(inv_2021)

            skel_raw = ""
            dw_flag = stime = etime = unit_time = main_t = sub_t = 0
            strikes: list[str] = []
            sounds: list[str] = []

            if ver in (0x101, 0x102, 0x103, 0x104, 0x105, 0x106, 0x107):
                skel_raw = decode_ran_bytes(b[128:256]).strip()
                dw_flag, stime, etime, _etime_orig, unit_time, main_t, sub_t = struct.unpack_from("<7I", b, 256)
                if ver in (0x104, 0x105, 0x106, 0x107):
                    w_sc = struct.unpack_from("<H", b, 302)[0]
                    for i in range(min(w_sc, 9)):
                        pc, ef, fr = struct.unpack_from("<IiI", b, 304 + i * 12)
                        strikes.append(f"{pc}:{ef}:{fr}")
                if ver == 0x102:
                    sounds = _snd_102(b, 304)
                elif ver == 0x103:
                    sounds = _snd_103(b, 304)
                elif ver in (0x104, 0x105):
                    sounds = _snd_103(b, 412)
                elif ver in (0x106, 0x107):
                    sounds = _snd_cur(b, 412)
            elif ver in (0x108, 0x109, 0x110, 0x200, 0x201):
                skel_raw = decode_ran_bytes(b[128:256]).strip()
                dw_flag, unit_time, stime, etime, _etime_orig, main_t, sub_t = struct.unpack_from("<7I", b, 256)
                w_sc = struct.unpack_from("<H", b, 284)[0]
                for i in range(min(w_sc, 9)):
                    pc, ef, fr = struct.unpack_from("<IiI", b, 286 + i * 12)
                    strikes.append(f"{pc}:{ef}:{fr}")
                if len(b) >= 388:
                    sounds = _snd_cur(b, len(b) - 388)
            elif ver in (0x111, 0x112, 0x114, 0x115):
                q = 0
                _, q = r_str(b, q)
                _, q = r_str(b, q)
                _, q = r_str(b, q)
                skel_raw, q = r_str(b, q)
                dw_flag, stime, etime, _etime_orig, unit_time, main_t, sub_t = struct.unpack_from("<7I", b, q)
                q += 28
                q += 18  # wDivCount + wDivFrame[8]
                w_sc = struct.unpack_from("<H", b, q)[0]
                q += 2
                for i in range(min(w_sc, 9)):
                    pc, ef, fr = struct.unpack_from("<IiI", b, q + i * 12)
                    strikes.append(f"{pc}:{ef}:{fr}")
                q += 108
                sounds = _snd_cur(b, q)

            skel_stem = os.path.splitext(os.path.basename(skel_raw))[0].lower()
            rows.append([
                clean_tsv_field(cfg_stem),
                clean_tsv_field(skel_stem),
                str(main_t),
                str(sub_t),
                str(dw_flag),
                str(unit_time),
                str(stime),
                str(etime),
                ";".join(strikes),
                ";".join(sounds),
            ])
    return rows


def build_crow_chf_map_with_skeleton(
    existing_chf_map_path: str,
    skin_object_rcc_path: str,
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
    crows: dict[tuple[int, int], dict] | None = None,
) -> tuple[list[str], list[list[str]]]:
    chf_skel: dict[str, str] = {}
    with zipfile.ZipFile(skin_object_rcc_path, "r") as zf:
        for nm in zf.namelist():
            if not nm.lower().endswith(".chf"):
                continue
            cur = unwrap_envelope_loop(zf.read(nm), keys, aes)
            if len(cur) < 140:
                continue
            ver = struct.unpack_from("<I", cur, 132)[0]
            body = cur[136:]
            if ver == 0x200:
                body = body.translate(RCRYPT_DECRYPT_TABLES["SKIN_CONTAINER_VER_1"])
            elif ver == 0x201:
                body = body.translate(RCRYPT_DECRYPT_TABLES["SKIN_CONTAINER_VER_2"])
            elif ver >= 0x202:
                body = body.translate(RCRYPT_DECRYPT_TABLES["2021_SKIN_CHAR_V1"])
            skel_raw = ""
            if ver >= 0x200:
                skel_raw, _ = r_str(body, 0)
            else:
                q = 4 if ver in (0x101, 0x102) else 0
                npieces, q = r_u32(body, q)
                for _ in range(npieces):
                    has_p, q = r_u32(body, q)
                    if has_p:
                        _, q = r_str(body, q)
                if ver == 0x100:
                    skel_raw = decode_ran_bytes(body[q : q + 260])
                else:
                    skel_raw, _ = r_str(body, q)
            stem = os.path.splitext(os.path.basename(nm))[0].lower()
            chf_skel[stem] = clean_tsv_field(os.path.splitext(os.path.basename(skel_raw.strip()))[0].lower())

    lines = open(existing_chf_map_path, "r", encoding="utf-8", errors="replace").read().splitlines()
    if not lines:
        raise RuntimeError(f"Missing or empty {existing_chf_map_path}")
    in_header = lines[0].split("\t")[:4]
    header = in_header + ["SkeletonStem", "CrowType"]
    rows: list[list[str]] = []
    for ln in lines[1:]:
        if not ln.strip():
            continue
        cols = ln.split("\t")
        if len(cols) < 4:
            continue
        base4 = cols[:4]
        chf_stem = base4[1].strip().lower()
        existing_skel = cols[4].strip() if len(cols) >= 5 else ""
        skel_stem = chf_skel.get(chf_stem, "") or existing_skel
        crow_type = "2"
        if crows and "," in base4[0]:
            try:
                m_s, s_s = base4[0].split(",", 1)
                ci = crows.get((int(m_s.strip()), int(s_s.strip())))
                if ci is not None:
                    crow_type = str(int(ci.get("em_crow", 2)))
            except ValueError:
                pass
        elif len(cols) >= 6 and cols[5].strip():
            crow_type = cols[5].strip()
        rows.append(base4 + [skel_stem, crow_type])
    return header, rows


def build_exp_table(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    def _read_ints(key: str) -> list[int]:
        if key not in glogic_map:
            raise FileNotFoundError(f"Missing {key} in GLogic.rcc")
        raw = open(glogic_map[key][1], "rb").read()
        txt = raw.decode("utf-8", errors="replace")
        vals: list[int] = []
        for ln in txt.splitlines():
            s = ln.strip()
            if not s or s.startswith(";"):
                continue
            vals.append(int(s))
        return vals

    exp_max = _read_ints("exptable_max.bin")
    exp_max_2nd = _read_ints("exptable_max_2nd.bin")
    exp_pc = _read_ints("exptable_pc.bin")
    if len(exp_max) < 260 or len(exp_max_2nd) < 260 or len(exp_pc) < 300:
        raise RuntimeError(
            f"Unexpected EXP table lengths: max={len(exp_max)}, max2nd={len(exp_max_2nd)}, pc={len(exp_pc)}"
        )

    rows: list[list[str]] = []
    for lvl in range(300):
        idx = min(lvl, 259)
        rows.append([
            str(lvl),
            str(exp_max[idx]),
            str(exp_max_2nd[idx]),
            str(exp_pc[lvl]),
        ])
    return rows


_SET_OPTION_SLOT_LABELS = [
    "Hats", "Top", "Bottom", "Gloves", "Shoes", "Weapon",
    "Necklace", "Bracelet", "Ring", "Belt", "Earring", "Accessory", "Decoration",
]
_SET_OPTION_VAR_NAMES = [
    "None", "Hit Rate", "Avoid Rate", "Attack", "Defense",
    "Maximum HP", "Maximum MP", "Maximum SP",
    "Stats POW", "Stats STR", "Stats SPI", "Stats DEX", "Stats INT", "Stats STM",
    "Melee", "Missile", "Energy", "Max CP",
    "HP Recover", "MP Recover", "SP Recover", "HP+MP+SP Recover",
    "Movement Speed", "Attack Speed", "Critical Rate", "CrushingBlow Rate",
]
_SET_OPTION_PERCENT = {18, 19, 20, 21, 22, 23, 24, 25}


def build_set_option_registry(
    glogic_map: dict[str, tuple[str, str]],
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
) -> list[list[str]]:
    def _decrypt_set_file(key: str) -> bytes:
        raw = open(glogic_map[key][1], "rb").read()
        cur = unwrap_envelope_loop(raw, keys, aes)
        ver = struct.unpack_from("<I", cur, 128)[0]
        if ver >= 0x100:
            return cur[132:].translate(RCRYPT_DECRYPT_TABLES["2021_SET_OPTION_V1"])
        return cur[132:].translate(RCRYPT_DECRYPT_TABLES["OLD"])

    gen_map: dict[int, list[str]] = {}
    if "setoptiongen.sgsf" in glogic_map:
        gb = _decrypt_set_file("setoptiongen.sgsf")
        q = 0
        gnum, q = r_u32(gb, q)
        for _ in range(gnum):
            _ver, q = r_u32(gb, q)
            _sz, q = r_u32(gb, q)
            gname, q = r_str(gb, q)
            _fchance, q = r_f32(gb, q)
            n2, q = r_u32(gb, q)
            for _ in range(n2):
                gid, q = r_u16(gb, q)
                gch, q = r_f32(gb, q)
                gen_map.setdefault(gid, []).append(f"{clean_tsv_field(gname)}:{_fmt_f(gch, 2)}")

    db = _decrypt_set_file("setoptiondata.sdsf")
    q = 0
    num, q = r_u32(db, q)
    rows: list[list[str]] = []
    for _ in range(num):
        _ver, q = r_u32(db, q)
        _sz, q = r_u32(db, q)
        set_id, q = r_u16(db, q)
        set_name, q = r_str(db, q)
        parts = list(db[q : q + 13])
        q += 13
        parts_mask = 0
        parts_labels: list[str] = []
        for idx, used in enumerate(parts):
            if used:
                parts_mask |= (1 << idx)
                parts_labels.append(_SET_OPTION_SLOT_LABELS[idx])
        stages_spec: list[str] = []
        for n in range(12):
            vtype, fval = struct.unpack_from("<If", db, q + n * 8)
            if vtype > 0:
                is_pct = 1 if vtype in _SET_OPTION_PERCENT else 0
                disp_val = fval * 100.0 if is_pct else fval
                vname = _SET_OPTION_VAR_NAMES[vtype] if vtype < len(_SET_OPTION_VAR_NAMES) else f"Var{vtype}"
                stages_spec.append(f"{n + 2}:{vtype}:{vname}:{_fmt_f(disp_val, 3)}:{is_pct}")
        q += 96
        rows.append([
            str(set_id),
            clean_tsv_field(set_name),
            f"0x{parts_mask:04X}",
            ",".join(parts_labels),
            ";".join(stages_spec),
            ";".join(gen_map.get(set_id, [])),
        ])
    rows.sort(key=lambda r: int(r[0]))
    return rows


def build_transport_registry(
    glogic_map: dict[str, tuple[str, str]],
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
) -> list[list[str]]:
    rows: list[list[str]] = []

    bus_cp874 = {"busstation.ini", "busmain.ini"}
    bus_files = sorted(k for k in glogic_map if k.endswith(".ini") and "bus" in k)
    for bkey in bus_files:
        orig_name, path = glogic_map[bkey]
        enc = "cp874" if bkey in bus_cp874 else "cp949"
        txt = open(path, "rb").read().decode(enc, errors="replace")
        src_lc = orig_name.lower()
        for raw_ln in txt.splitlines():
            s = raw_ln.strip()
            if not s or s.startswith(";") or s.startswith("["):
                continue
            if bkey == "busstation.ini":
                if not s.upper().startswith("STATION"):
                    continue
                rhs = s.split("=", 1)[1].strip()
                fields = re.findall(r"\[([^\]]*)\]", rhs)
                if len(fields) < 6:
                    continue
                used = int(fields[0].strip() or "0")
                if not used:
                    continue
                link_id = int(fields[1].strip() or "0")
                mp = [x.strip() for x in fields[2].split(",")]
                map_m = int(mp[0]) if len(mp) >= 1 and mp[0] else 0
                map_s = int(mp[1]) if len(mp) >= 2 and mp[1] else 0
                gate_id = int(fields[3].strip() or "0")
                map_name = clean_tsv_field(fields[4])
                stop_name = clean_tsv_field(fields[5])
                rows.append([
                    "BUS", src_lc, str(link_id), "-1", "-1",
                    str(map_m), str(map_s), str(gate_id), "0",
                    "0", "0", "0", "0", "0", map_name, stop_name,
                ])
            else:
                if not s.lower().startswith("statin_info"):
                    continue
                rhs = s.split("=", 1)[1].strip()
                parts = [p.strip() for p in rhs.split(",", 5)]
                if len(parts) < 6:
                    continue
                map_m = int(parts[0])
                map_s = int(parts[1])
                prob = int(parts[2])
                link_id = int(parts[3])
                map_name = clean_tsv_field(parts[4])
                stop_name = clean_tsv_field(parts[5])
                rows.append([
                    "BUS", src_lc, str(link_id), "-1", "-1",
                    str(map_m), str(map_s), "0", "0",
                    "0", "0", "0", "0", str(prob), map_name, stop_name,
                ])

    if "taxistation.tsf" in glogic_map:
        raw = open(glogic_map["taxistation.tsf"][1], "rb").read()
        cur = unwrap_envelope_loop(raw, keys, aes)
        ver = struct.unpack_from("<I", cur, 128)[0]
        tbl = RCRYPT_DECRYPT_TABLES["TAXI_STATION_VER_1"] if ver <= 0x200 else RCRYPT_DECRYPT_TABLES["2021_TAXI_STATION_V1"]
        b = cur[132:].translate(tbl)
        q = 0
        basic_charge, q = r_u32(b, q)
        cnt, q = r_u32(b, q)
        taxi_map_order: list[int] = []
        taxi_stops_by_map: dict[int, list[tuple]] = {}
        for _ in range(cnt):
            _sver, q = r_u32(b, q)
            link_id, q = r_u32(b, q)
            bused = b[q]
            q += 1
            dw_map, q = r_u32(b, q)
            px, q = r_u16(b, q)
            py, q = r_u16(b, q)
            dw_npc, q = r_u32(b, q)
            charge, q = r_u32(b, q)
            map_name, q = r_str(b, q)
            stop_name, q = r_str(b, q)
            if bused:
                if dw_map not in taxi_stops_by_map:
                    taxi_map_order.append(dw_map)
                    taxi_stops_by_map[dw_map] = []
                taxi_stops_by_map[dw_map].append((
                    link_id,
                    dw_map & 0xFFFF,
                    (dw_map >> 16) & 0xFFFF,
                    px,
                    py,
                    dw_npc & 0xFFFF,
                    (dw_npc >> 16) & 0xFFFF,
                    charge,
                    clean_tsv_field(map_name),
                    clean_tsv_field(stop_name),
                ))
        for map_idx, dw_map in enumerate(taxi_map_order):
            for stop_idx, st in enumerate(taxi_stops_by_map[dw_map]):
                link_id, mm, ms, px, py, nm, ns, chg, mname, sname = st
                rows.append([
                    "TAXI", "taxistation.tsf", str(link_id), str(map_idx), str(stop_idx),
                    str(mm), str(ms), str(px), str(py),
                    str(nm), str(ns), str(basic_charge), str(chg), "0", mname, sname,
                ])
    return rows


def build_audio_registry(
    existing_audio_tsv_path: str,
    wavtable_sg_path: str,
    sfx_dir: str,
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
) -> tuple[list[str], list[list[str]]]:
    disk_wavs: dict[str, str] = {}
    if os.path.isdir(sfx_dir):
        for fn in os.listdir(sfx_dir):
            if fn.lower().endswith(".wav"):
                stem = os.path.splitext(fn)[0].lower()
                disk_wavs[stem] = fn

    wt_by_stem: dict[str, tuple[int, int]] = {}
    wt_by_id: dict[int, tuple[int, str]] = {}
    if os.path.isfile(wavtable_sg_path):
        wt_cur = unwrap_envelope_loop(open(wavtable_sg_path, "rb").read(), keys, aes)
        if len(wt_cur) >= 144:
            wt_count = struct.unpack_from("<I", wt_cur, 136)[0]
            p = 144
            for i in range(wt_count):
                wid, p = r_u16(wt_cur, p)
                cat_id, p = r_u32(wt_cur, p)
                wav_fn, p = r_str(wt_cur, p)
                _dt, p = r_str(wt_cur, p)
                _desc, p = r_str(wt_cur, p)
                _orig, p = r_str(wt_cur, p)
                if i < wt_count - 1:
                    p += 6
                wstem = os.path.splitext(os.path.basename(wav_fn.strip()))[0].lower()
                if wstem:
                    wt_by_stem.setdefault(wstem, (wid, cat_id))
                    wt_by_id[wid] = (cat_id, wstem)

    curated_rows: list[list[str]] = []
    seen_keys: set[str] = set()
    if os.path.isfile(existing_audio_tsv_path):
        lines = open(existing_audio_tsv_path, "r", encoding="utf-8", errors="replace").read().splitlines()
        for ln in lines[1:]:
            if not ln.strip():
                continue
            cols = ln.split("\t")
            if len(cols) < 4:
                continue
            lkey, cat, apath, src_f = cols[0].strip(), cols[1].strip(), cols[2].strip(), cols[3].strip()
            # Filter out auto-generated canonical/wavtable keys for deterministic idempotency
            if lkey.startswith("SFX_") and lkey[4:].lower() in disk_wavs:
                continue
            if lkey.startswith("SFX_WT_") and lkey[7:].isdigit():
                continue
            if lkey in seen_keys:
                continue
            seen_keys.add(lkey)
            src_stem = os.path.splitext(os.path.basename(src_f))[0].lower() if src_f.lower().endswith(".wav") else ""
            wt_info = wt_by_stem.get(src_stem)
            wid_s = str(wt_info[0]) if wt_info else ""
            cid_s = str(wt_info[1]) if wt_info else ""
            curated_rows.append([lkey, cat, apath, src_f, wid_s, cid_s])

    canon_rows: list[list[str]] = []
    for stem in sorted(disk_wavs):
        fn = disk_wavs[stem]
        lkey = f"SFX_{stem}"
        if lkey in seen_keys:
            continue
        seen_keys.add(lkey)
        apath = f"/Game/Audio/SFX/{lkey}.{lkey}"
        wt_info = wt_by_stem.get(stem)
        wid_s = str(wt_info[0]) if wt_info else ""
        cid_s = str(wt_info[1]) if wt_info else ""
        canon_rows.append([lkey, "SFX", apath, f"sounds/sfx/{fn}", wid_s, cid_s])

    wt_rows: list[list[str]] = []
    for wid in sorted(wt_by_id):
        cat_id, wstem = wt_by_id[wid]
        if wstem not in disk_wavs:
            continue
        lkey = f"SFX_WT_{wid}"
        if lkey in seen_keys:
            continue
        seen_keys.add(lkey)
        sfx_asset = f"SFX_{wstem}"
        wt_rows.append([
            lkey,
            "SFX",
            f"/Game/Audio/SFX/{sfx_asset}.{sfx_asset}",
            f"sounds/sfx/{disk_wavs[wstem]}",
            str(wid),
            str(cat_id),
        ])

    header = ["LogicalKey", "Category", "AssetPath", "SourceFile", "WavID", "CategoryID"]
    return header, curated_rows + canon_rows + wt_rows


# ---------------------------------------------------------------------------
# Phase F (v4.8.0) Builders
# ---------------------------------------------------------------------------

MAP_SOUNDS_HEADERS: list[str] = [
    "WldStem",
    "SoundName",
    "WavStem",
    "MinRange",
    "MaxRange",
    "Volume",
    "LoopTime",
    "Loop",
    "RanX",
    "RanY",
    "RanZ",
]


def _strip_ctrl_chars(text: str) -> str:
    return "".join(ch for ch in text if ord(ch) >= 0x20 and ord(ch) != 0x7F).replace("\ufffd", "")


def build_map_sounds_registry(
    client_dir: str,
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
) -> list[list[str]]:
    map_dir = os.path.join(client_dir, "data", "map")
    if not os.path.isdir(map_dir):
        raise FileNotFoundError(f"Missing client map directory: {map_dir}")
    wld_files = sorted(f for f in os.listdir(map_dir) if f.lower().endswith(".wld"))
    hdr_pats = [
        struct.pack("<HHH", 100, vver, snd_ver)
        for vver in (100, 101, 102)
        for snd_ver in (100, 101)
    ]

    rows: list[list[str]] = []
    for fname in wld_files:
        wld_stem = os.path.splitext(fname)[0].lower()
        raw = open(os.path.join(map_dir, fname), "rb").read()
        cur = unwrap_envelope_loop(raw, keys, aes)
        if len(cur) < 132:
            continue
        wld_ver = struct.unpack_from("<I", cur, 128)[0]
        pay = cur[132:]
        if wld_ver >= 0x0206:
            pay = pay.translate(RCRYPT_DECRYPT_TABLES["2021_WLD1_V1"])
        elif wld_ver == 0x0205:
            pay = pay.translate(RCRYPT_DECRYPT_TABLES["WLD1_VER_4"])
        elif wld_ver == 0x0204:
            pay = pay.translate(RCRYPT_DECRYPT_TABLES["WLD1_VER_3"])
        elif wld_ver == 0x0203:
            pay = pay.translate(RCRYPT_DECRYPT_TABLES["WLD1_VER_2"])
        elif wld_ver >= 0x0200:
            pay = pay.translate(RCRYPT_DECRYPT_TABLES["WLD1_VER_1"])

        n = len(pay)
        matched_entries: list[list[str]] | None = None
        for pat in hdr_pats:
            start = 0
            while True:
                pos = pay.find(pat, start)
                if pos < 0:
                    break
                start = pos + 1
                if pos < 30 or pos + 8 > n:
                    continue
                b_exist = struct.unpack_from("<I", pay, pos - 4)[0]
                dm_ver = struct.unpack_from("<H", pay, pos - 30)[0]
                if b_exist != 1 or dm_ver not in (100, 101):
                    continue
                sver, vver, snd_ver, cnt = struct.unpack_from("<HHHH", pay, pos)
                if sver != 100 or not (1 <= cnt <= 500):
                    continue

                p = pos + 8
                ok = True
                entries: list[list[str]] = []
                for _ in range(cnt):
                    if p + 256 + 24 > n:
                        ok = False
                        break
                    sname_raw = pay[p : p + 256]
                    if b"\x00" not in sname_raw:
                        ok = False
                        break
                    p += 256
                    vx, vy, vz, min_r, max_r, loop_t = struct.unpack_from("<6f", pay, p)
                    p += 24
                    if not all(math.isfinite(x) for x in (vx, vy, vz, min_r, max_r, loop_t)):
                        ok = False
                        break
                    if min_r < 0.0 or max_r < 0.0 or max_r > 1e6 or loop_t < 0.0 or loop_t > 1e5:
                        ok = False
                        break

                    vol = 1.0
                    if vver == 101:
                        if p + 4 > n:
                            ok = False
                            break
                        lvol = struct.unpack_from("<i", pay, p)[0]
                        p += 4
                        vol = max(0.05, min(1.0, math.pow(10.0, lvol / 2000.0)))

                    if snd_ver == 100:
                        if p + 256 + 6 > n:
                            ok = False
                            break
                        wav_raw = pay[p : p + 256]
                        if b"\x00" not in wav_raw:
                            ok = False
                            break
                        p += 256
                        _wbuf, bloop = struct.unpack_from("<Hi", pay, p)
                        p += 6
                    else:
                        if p + 4 > n:
                            ok = False
                            break
                        nlen = struct.unpack_from("<i", pay, p)[0]
                        p += 4
                        if nlen <= 0 or nlen > 260 or p + nlen + 4 > n:
                            ok = False
                            break
                        wav_raw = pay[p : p + nlen]
                        p += nlen
                        bloop = struct.unpack_from("<i", pay, p)[0]
                        p += 4

                    if bloop not in (0, 1):
                        ok = False
                        break

                    wav_dec = decode_ran_bytes(wav_raw).strip()
                    if not wav_dec or ".wav" not in wav_dec.lower():
                        ok = False
                        break
                    wav_stem = _strip_ctrl_chars(
                        clean_tsv_field(os.path.splitext(os.path.basename(wav_dec.replace("\\", "/")))[0].lower())
                    )
                    if not wav_stem:
                        ok = False
                        break
                    sound_name = _strip_ctrl_chars(clean_tsv_field(decode_ran_bytes(sname_raw)))

                    entries.append([
                        wld_stem,
                        sound_name,
                        wav_stem,
                        _fmt_f(min_r, 3),
                        _fmt_f(max_r, 3),
                        _fmt_f(vol, 4),
                        _fmt_f(loop_t, 3),
                        "1" if bloop else "0",
                        _fmt_f(vx, 3),
                        _fmt_f(vy, 3),
                        _fmt_f(vz, 3),
                    ])

                if not ok:
                    continue
                if p + 4 <= n:
                    tail_b_exist = struct.unpack_from("<I", pay, p)[0]
                    if tail_b_exist not in (0, 1):
                        continue
                matched_entries = entries
                break
            if matched_entries is not None:
                break

        if matched_entries:
            rows.extend(matched_entries)
    return rows


# ---------------------------------------------------------------------------
# Phase G (v4.9.0) Builders (24 new TSVs)
# ---------------------------------------------------------------------------

def clean_g_field(s: object) -> str:
    return _strip_ctrl_chars(clean_tsv_field(s))


def _r_ran_str(b: bytes, o: int) -> tuple[str, int]:
    n, o = r_u32(b, o)
    raw = b[o : o + n]
    nul = raw.find(0)
    if nul != -1:
        raw = raw[:nul]
    return decode_ran_bytes(raw), o + n


def _strip_ran_comments(text: str) -> str:
    lines: list[str] = []
    for line in text.splitlines():
        s = line.strip()
        if not s or s.startswith("//") or s.startswith(";"):
            continue
        idx = s.find("//")
        if idx > 0 and s[idx - 1] != ":":
            s = s[:idx].strip()
        if s:
            lines.append(s)
    return "\n".join(lines)


def _parse_ini_sections(text: str) -> tuple[dict[str, list[tuple[str, str]]], dict[str, dict[str, list[str]]]]:
    ordered: dict[str, list[tuple[str, str]]] = {}
    by_key: dict[str, dict[str, list[str]]] = {}
    cur_sec = ""
    for line in _strip_ran_comments(text).splitlines():
        if line.startswith("[") and line.endswith("]"):
            cur_sec = line[1:-1].strip().upper()
            ordered.setdefault(cur_sec, [])
            by_key.setdefault(cur_sec, {})
            continue
        if "=" in line:
            k, v = line.split("=", 1)
            key = k.strip().upper()
            val = v.strip()
            ordered.setdefault(cur_sec, []).append((key, val))
            by_key.setdefault(cur_sec, {}).setdefault(key, []).append(val)
    return ordered, by_key


def _split_ini_tokens(val: str) -> list[str]:
    return [tok.strip() for tok in re.split(r"[\[\],\t]+", val.strip()) if tok.strip()]


def _parse_gltex_flags(text: str) -> dict[str, list[list[str]]]:
    flags: dict[str, list[list[str]]] = {}
    for line in _strip_ran_comments(text).splitlines():
        toks = [t for t in re.split(r'[\t ,{}\[\]()|"]+', line) if t != ""]
        if toks:
            flags.setdefault(toks[0].upper(), []).append(toks[1:])
    return flags


def _decode_sid_u32(dw_id: int) -> tuple[int, int]:
    if dw_id == 0xFFFFFFFF:
        return -1, -1
    return dw_id & 0xFFFF, (dw_id >> 16) & 0xFFFF


def build_item_mix_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("itemmix.ims")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        data = f.read()
    count, off = r_u32(data, 132)
    rows: list[list[str]] = []
    for _ in range(count):
        dw_ver, off = r_u32(data, off)
        dw_key, off = r_u32(data, off)
        mats: list[str] = []
        for _mi in range(5):
            mm, ms, mn = struct.unpack_from("<HHB", data, off)
            off += 5
            if mm != 0xFFFF and ms != 0xFFFF and mn > 0:
                mats.append(f"{mm}:{ms}:{mn}")
        rm, rs, rn = struct.unpack_from("<HHB", data, off)
        off += 5
        dw_rate, dw_price, f_time = struct.unpack_from("<IIf", data, off)
        off += 12
        if dw_ver >= 0x0200:
            dw_data1, dw_data2 = struct.unpack_from("<II", data, off)
            off += 8
            off += 2  # nData1, nData2
            w_level_req, w_category = struct.unpack_from("<HH", data, off)
            off += 4
            off += 6  # wData1, wData2, wData3
        else:
            dw_data1, dw_data2, w_level_req, w_category = 0, 0, 0, 0
        if dw_ver >= 0x0201:
            off += 4 + 7 + 4  # bUseStat + 7 stats + bGenerateRandomValue
        if dw_ver >= 0x0202:
            _play_time_req, ll_play_point_use = struct.unpack_from("<qq", data, off)
            off += 16
        else:
            ll_play_point_use = 0
        if dw_ver >= 0x0203:
            dw_contri_use, off = r_u32(data, off)
        else:
            dw_contri_use = 0
        ap_cost = ll_play_point_use if ll_play_point_use != 0 else dw_data1
        class_flags = str(dw_data2) if dw_data2 != 0 else "-1"
        rows.append([
            str(dw_key),
            str(w_category),
            str(rm if rm != 0xFFFF else -1),
            str(rs if rs != 0xFFFF else -1),
            str(rn),
            str(dw_price),
            str(ap_cost),
            str(dw_rate),
            _fmt_f(f_time, 3),
            str(w_level_req),
            class_flags,
            str(dw_contri_use),
            ";".join(mats),
        ])
    return rows


def _clean_float_literal(s: str) -> str:
    t = s.strip()
    if re.fullmatch(r"[+-]?(?:\d+\.?\d*|\.\d+)[fF]", t):
        return t[:-1]
    return t


def build_pandora_box_registry(glogic_map: dict[str, tuple[str, str]]) -> tuple[list[list[str]], dict[str, str]]:
    entry = glogic_map.get("pandorabox.ini")
    if not entry:
        return [], {}
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    _, by_key = _parse_ini_sections(text)
    setting = by_key.get("PANDORA_SETTING", {})
    gold_val = setting.get("GOLD_VALUE", ["0"])[0].strip()
    ep_val = setting.get("EP_VALUE", ["0"])[0].strip()
    prem_chance_s = _clean_float_literal(setting.get("PREM_CHANCE", ["0"])[0])
    req_delay = _clean_float_literal(setting.get("REQ_DELAY", ["0"])[0])
    try:
        prem_chance = float(prem_chance_s)
    except ValueError:
        prem_chance = 0.0
    cfg = {
        "PandoraGoldValue": gold_val,
        "PandoraEpValue": ep_val,
        "PandoraReqDelay": req_delay,
        "PandoraPremChance": prem_chance_s,
    }
    rows: list[list[str]] = []
    for idx, val in enumerate(by_key.get("PANDORA", {}).get("BOX_ITEMS", [])):
        toks = _split_ini_tokens(val)
        if len(toks) < 5:
            continue
        chance_s = _clean_float_literal(toks[2])
        try:
            chance_f = float(chance_s)
        except ValueError:
            chance_f = 999.0
        if chance_f <= 1.0:
            is_rare = "2"
        elif prem_chance > 0.0 and chance_f <= prem_chance:
            is_rare = "1"
        else:
            is_rare = "0"
        rows.append([
            str(idx),
            toks[0],
            toks[1],
            clean_g_field(chance_s),
            toks[3],
            toks[4],
            is_rare,
        ])
    return rows, cfg


def build_contribution_shop_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    rows: list[list[str]] = []
    for fname in sorted(k for k in glogic_map if k.endswith(".cpshop")):
        orig_name, path = glogic_map[fname]
        with open(path, "rb") as f:
            text = decode_ran_bytes(f.read())
        _, by_key = _parse_ini_sections(text)
        shop_title = clean_g_field(by_key.get("SHOP_BASIC", {}).get("SHOP_TITLE", [""])[0])
        cat_names: dict[str, str] = {}
        for val in by_key.get("SHOP_TYPE_LIST", {}).get("SHOP_TYPE", []):
            toks = _split_ini_tokens(val)
            if len(toks) >= 2:
                cat_names[toks[0]] = clean_g_field(toks[1])
            elif len(toks) == 1:
                cat_names[toks[0]] = ""
        for val in by_key.get("SHOP_ITEM_LIST", {}).get("SHOP_ITEM", []):
            toks = _split_ini_tokens(val)
            if len(toks) < 13:
                continue
            cat_id = toks[0]
            rows.append([
                orig_name,
                shop_title,
                cat_id,
                cat_names.get(cat_id, ""),
                toks[1],
                toks[2],
                toks[3],
                toks[4],
                toks[5],
                toks[6],
                toks[7],
                toks[8],
                toks[9],
                toks[10],
                toks[11],
            ])
    return rows


def build_currency_shop_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    rows: list[list[str]] = []
    for fname in sorted(k for k in glogic_map if k.endswith(".cshop")):
        orig_name, path = glogic_map[fname]
        with open(path, "rb") as f:
            text = decode_ran_bytes(f.read())
        _, by_key = _parse_ini_sections(text)
        shop_title = clean_g_field(by_key.get("BASIC", {}).get("TITLE", [""])[0])
        for val in by_key.get("ITEM_LIST", {}).get("ITEM", []):
            toks = _split_ini_tokens(val)
            if len(toks) < 13:
                continue
            rows.append([
                orig_name,
                shop_title,
                toks[0],
                toks[1],
                toks[2],
                toks[3],
                toks[4],
                toks[5],
                toks[6],
                toks[7],
                toks[8],
                toks[9],
                toks[10],
                toks[11],
                toks[12],
            ])
    return rows


def build_skill_purchase_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("skill_purchase.ini")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    _, by_key = _parse_ini_sections(text)
    rows: list[list[str]] = []
    for val in by_key.get("SKILL_LIST", {}).get("SKILL", []):
        toks = _split_ini_tokens(val)
        if len(toks) >= 3:
            rows.append([toks[0], toks[1], toks[2]])
    return rows


def build_codex_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("codex.asf")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        data = f.read()
    count, off = r_u32(data, 132)
    rows: list[list[str]] = []
    for _ in range(count):
        dw_ver, off = r_u32(data, off)
        dw_codex_id, off = r_u32(data, off)
        title, off = _r_ran_str(data, off)
        badge, off = _r_ran_str(data, off)
        _desc, off = _r_ran_str(data, off)
        em_type, off = r_u32(data, off)
        em_notify, off = r_u32(data, off)
        dw_reward_point, off = r_u32(data, off)
        b_reward_badge, off = r_u32(data, off)
        _w_progress_level, off = r_u16(data, off)
        items: list[tuple[int, int, int]] = []
        for _si in range(5):
            sid_raw, off = r_u32(data, off)
            raw_qty, off = r_u16(data, off)
            im, isub = _decode_sid_u32(sid_raw)
            qty = 0 if sid_raw == 0xFFFFFFFF else (1 if raw_qty == 0 else raw_qty)
            items.append((im, isub, qty))
        off += 4 + 2 + 4 + 2 + 4  # dwQBoxType, wQBoxProgress, dwQuestID, wQuestProgress, dwCodexProgress
        grades = [0, 0, 0, 0, 0]
        if dw_ver >= 0x0010:
            for gi in range(5):
                grades[gi], off = r_u16(data, off)
        row = [
            str(dw_codex_id),
            str(em_type),
            clean_g_field(title),
            clean_g_field(badge if b_reward_badge else badge),
            str(dw_reward_point),
            str(em_notify),
        ]
        for idx in range(5):
            im, isub, qty = items[idx]
            row.extend([str(im), str(isub), str(grades[idx]), str(qty)])
        rows.append(row)
    return rows


def build_activity_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("activity.asf")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        data = f.read()
    count, off = r_u32(data, 132)
    rows: list[list[str]] = []
    for _ in range(count):
        dw_ver, off = r_u32(data, off)
        dw_act_id, off = r_u32(data, off)
        title, off = _r_ran_str(data, off)
        badge, off = _r_ran_str(data, off)
        desc, off = _r_ran_str(data, off)
        em_type, off = r_u32(data, off)
        em_notify, off = r_u32(data, off)
        dw_reward_point, off = r_u32(data, off)
        b_reward_badge, off = r_u32(data, off)
        w_prog_lvl, off = r_u16(data, off)
        sid_mob, off = r_u32(data, off)
        w_mob, off = r_u16(data, off)
        sid_mk, off = r_u32(data, off)
        w_mk, off = r_u16(data, off)
        sid_mr, off = r_u32(data, off)
        w_mr, off = r_u16(data, off)
        sid_ig, off = r_u32(data, off)
        w_ig, off = r_u16(data, off)
        sid_iu, off = r_u32(data, off)
        w_iu, off = r_u16(data, off)
        dw_qbox_type, off = r_u32(data, off)
        w_qbox_prog, off = r_u16(data, off)
        dw_quest_id, off = r_u32(data, off)
        w_quest_prog, off = r_u16(data, off)
        if dw_ver >= 0x0009:
            dw_act_prog, off = r_u32(data, off)
        else:
            dw_act_prog = 0

        obj_m, obj_s, prog_max = -1, -1, 0
        if em_type == 0:
            prog_max = w_prog_lvl
        elif em_type == 1:
            obj_m, obj_s = _decode_sid_u32(sid_mob)
            prog_max = w_mob
        elif em_type == 2:
            obj_m, obj_s = _decode_sid_u32(sid_mk)
            prog_max = w_mk
        elif em_type == 3:
            obj_m, obj_s = _decode_sid_u32(sid_mr)
            prog_max = w_mr
        elif em_type == 4:
            obj_m, obj_s = _decode_sid_u32(sid_ig)
            prog_max = w_ig
        elif em_type == 5:
            obj_m, obj_s = _decode_sid_u32(sid_iu)
            prog_max = w_iu
        elif em_type == 7:
            obj_m, obj_s = _decode_sid_u32(dw_quest_id)
            prog_max = w_quest_prog
        elif em_type == 8:
            prog_max = dw_act_prog
        elif em_type == 9:
            obj_m, obj_s = _decode_sid_u32(dw_qbox_type)
            prog_max = w_qbox_prog

        rows.append([
            str(dw_act_id),
            str(em_notify),
            str(em_type),
            str(obj_m),
            str(obj_s),
            str(prog_max),
            str(dw_reward_point),
            clean_g_field(badge if b_reward_badge else ""),
            clean_g_field(title),
            clean_g_field(desc),
        ])
    return rows


def build_battlepass_missions(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("battlepass.bp")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        data = f.read()
    count, off = r_u32(data, 132)
    rows: list[list[str]] = []
    for _ in range(count):
        _dw_ver, off = r_u32(data, off)
        mission_id, off = r_u32(data, off)
        title, off = _r_ran_str(data, off)
        _desc, off = _r_ran_str(data, off)
        em_type, off = r_u32(data, off)
        reward_exp, off = r_u32(data, off)
        sid_mob, off = r_u32(data, off)
        w_mob, off = r_u16(data, off)
        sid_mk, off = r_u32(data, off)
        w_mk, off = r_u16(data, off)
        sid_mr, off = r_u32(data, off)
        w_mr, off = r_u16(data, off)
        sid_ig, off = r_u32(data, off)
        w_ig, off = r_u16(data, off)
        sid_iu, off = r_u32(data, off)
        w_iu, off = r_u16(data, off)
        w_trade, off = r_u16(data, off)
        w_whisper, off = r_u16(data, off)
        w_pmarket, off = r_u16(data, off)
        w_playtime, off = r_u16(data, off)
        w_gold, off = r_u16(data, off)
        w_contri, off = r_u16(data, off)

        tm, ts, prog = -1, -1, 0
        if em_type == 0:
            tm, ts = _decode_sid_u32(sid_mob)
            prog = w_mob
        elif em_type == 1:
            tm, ts = _decode_sid_u32(sid_mk)
            prog = w_mk
        elif em_type == 2:
            tm, ts = _decode_sid_u32(sid_mr)
            prog = w_mr
        elif em_type == 3:
            tm, ts = _decode_sid_u32(sid_ig)
            prog = w_ig
        elif em_type == 4:
            tm, ts = _decode_sid_u32(sid_iu)
            prog = w_iu
        elif em_type == 5:
            prog = w_trade
        elif em_type == 6:
            prog = w_whisper
        elif em_type == 7:
            prog = w_pmarket
        elif em_type == 8:
            prog = w_playtime
        elif em_type == 9:
            prog = w_gold
        elif em_type == 10:
            prog = w_contri

        rows.append([
            str(mission_id),
            str(em_type),
            str(tm),
            str(ts),
            str(prog),
            str(reward_exp),
            clean_g_field(title),
        ])
    return rows


def build_battlepass_rewards(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("battlepass.ini")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    _, by_key = _parse_ini_sections(text)
    rows: list[list[str]] = []
    for val in by_key.get("BATTLEPASS_LEVEL_REWARD", {}).get("LEVEL_REWARD", []):
        toks = _split_ini_tokens(val)
        if len(toks) >= 5:
            rows.append(toks[:5])
    return rows


def build_daily_login_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("dailylogin.ini")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    _, by_key = _parse_ini_sections(text)
    rows: list[list[str]] = []
    for val in by_key.get("DAILYLOGIN_REWARD", {}).get("DAY_REWARD", []):
        toks = _split_ini_tokens(val)
        if len(toks) >= 3:
            rows.append(toks[:3])
    return rows


def build_party_finder_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("partyfinder.ini")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    _, by_key = _parse_ini_sections(text)
    rows: list[list[str]] = []
    for val in by_key.get("PARTY_FINDER", {}).get("MAP", []):
        toks = _split_ini_tokens(val)
        if len(toks) >= 4:
            rows.append([toks[0], toks[1], toks[2], clean_g_field(toks[3])])
    return rows


def build_search_item_list(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("searchitemlist.txt")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_strtable_text(f.read())
    names = list(dict.fromkeys(clean_g_field(line.strip()) for line in text.splitlines() if line.strip()))
    return [[n] for n in names if n]


def build_transform_skin_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("transformskinset.ini")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    _, by_key = _parse_ini_sections(text)
    rows: list[list[str]] = []
    for val in by_key.get("TRANSFORM_SKIN_SET", {}).get("SKIN", []):
        toks = _split_ini_tokens(val)
        if len(toks) >= 2:
            rows.append([toks[0], clean_g_field(toks[1])])
    return rows


def build_pk_combo_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("pkcombo.ini")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    ordered, _ = _parse_ini_sections(text)
    texts = [v for _, v in ordered.get("PK_COMBO_SOUND_TEXT", [])]
    files = [v for _, v in ordered.get("PK_COMBO_SOUND_FILE", [])]
    n = min(len(texts), len(files))
    rows: list[list[str]] = []
    for i in range(n):
        rows.append([str(i), clean_g_field(texts[i]), clean_g_field(files[i])])
    return rows


def build_emoticon_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("emoticon.ini")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    _, by_key = _parse_ini_sections(text)
    rows: list[list[str]] = []
    sec_names = sorted(s for s in by_key if s.startswith("EMOTICON_"))
    for sec in sec_names:
        kv = by_key[sec]
        eid = kv.get("ID", [""])[0]
        if not eid:
            continue
        used_raw = kv.get("USED", ["0"])[0].strip().lower()
        used = "1" if used_raw in ("1", "true", "yes") else "0"
        motion = clean_g_field(kv.get("MOTION", [""])[0].strip())
        terms_raw = kv.get("TERMLIST", [""])[0]
        terms = [clean_g_field(t.strip()) for t in re.split(r"[\t ,{}()\[\]|]+", terms_raw) if t.strip()]
        rows.append([eid, used, motion, ",".join(terms)])
    return rows


def build_color_table_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("colortable.ini")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    flags = _parse_gltex_flags(text)
    rows: list[list[str]] = []
    idx = 0
    for key in ("CTD_RGB", "CTR_RGB"):
        for toks in flags.get(key, []):
            if len(toks) >= 3:
                rows.append([str(idx), toks[0], toks[1], toks[2]])
                idx += 1
    return rows


def build_help_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("ran_help.hlp")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        data = f.read()
    _w_ver, off = r_u16(data, 132)
    top_count, off = r_u32(data, off)
    rows: list[list[str]] = []

    def _walk(parent_idx: int, depth: int, cur_off: int) -> int:
        node_idx = len(rows)
        t_len, cur_off = r_u32(data, cur_off)
        t_raw = data[cur_off : cur_off + t_len]
        cur_off += t_len
        c_len, cur_off = r_u32(data, cur_off)
        c_raw = data[cur_off : cur_off + c_len]
        cur_off += c_len
        child_cnt, cur_off = r_u32(data, cur_off)
        title = clean_g_field(decode_ran_bytes(t_raw.rstrip(b"\x00")))
        content = clean_g_field(decode_ran_bytes(c_raw.rstrip(b"\x00")))
        rows.append([str(node_idx), str(parent_idx), str(depth), title, content])
        for _ in range(child_cnt):
            cur_off = _walk(node_idx, depth + 1, cur_off)
        return cur_off

    for _ in range(top_count):
        off = _walk(-1, 0, off)
    return rows


def build_tip_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("tip.txt")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    tips = [clean_g_field(part.strip()) for part in text.split(";") if part.strip()]
    return [[str(i), tip] for i, tip in enumerate(tips) if tip]


def build_item_restriction_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    rows: list[list[str]] = []
    specs = [
        ("itemuser.ini", "USER", "ITEM_USER"),
        ("itemchar.ini", "CHAR", "ITEM_CHAR"),
        ("itemclub.ini", "CLUB", "ITEM_CLUB"),
    ]
    for fname, scope, section in specs:
        entry = glogic_map.get(fname)
        if not entry:
            continue
        with open(entry[1], "rb") as f:
            text = decode_ran_bytes(f.read())
        _, by_key = _parse_ini_sections(text)
        for val in by_key.get(section, {}).get("ITEM", []):
            toks = _split_ini_tokens(val)
            if len(toks) >= 3:
                rows.append([scope, toks[0], toks[1], toks[2]])
    return rows


def build_map_drop_filter_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("map_drop_filter.ini")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    _, by_key = _parse_ini_sections(text)
    rows: list[list[str]] = []
    for val in by_key.get("LIST", {}).get("DATA", []):
        toks = _split_ini_tokens(val)
        if len(toks) >= 4:
            rows.append(toks[:4])
    return rows


def build_class_const_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    rows: list[list[str]] = []
    for cls_idx in range(16):
        fname = f"class{cls_idx:X}.classconst".lower()
        entry = glogic_map.get(fname)
        if not entry:
            continue
        with open(entry[1], "rb") as f:
            data = f.read()
        off = 132
        f19 = struct.unpack_from("<19f", data, off)
        off += 76
        w4 = struct.unpack_from("<4H", data, off)
        off += 8
        f4 = struct.unpack_from("<4f", data, off)
        off += 16
        b6 = struct.unpack_from("<6H", data, off)
        off += 12
        l6 = struct.unpack_from("<6f", data, off)
        off += 24
        _dw_head, off = r_u32(data, off)
        _dw_head_sel, off = r_u32(data, off)
        for _ in range(20):
            _, off = _r_ran_str(data, off)
        _dw_hair, off = r_u32(data, off)
        _dw_hair_sel, off = r_u32(data, off)
        for _ in range(20):
            _, off = _r_ran_str(data, off)
        cls_effect, off = _r_ran_str(data, off)

        row = [str(cls_idx)]
        row.extend(_fmt_f(v, 4) for v in f19)
        row.extend(str(v) for v in w4)
        row.extend(_fmt_f(v, 4) for v in f4)
        row.append(",".join(str(v) for v in b6))
        row.append(",".join(_fmt_f(v, 4) for v in l6))
        row.append(clean_g_field(cls_effect))
        rows.append(row)
    return rows


def build_charset_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    rows: list[list[str]] = []
    for fname in sorted(k for k in glogic_map if k.endswith(".charset")):
        orig_name, path = glogic_map[fname]
        stem = os.path.splitext(orig_name)[0]
        with open(path, "rb") as f:
            text = decode_ran_bytes(f.read())
        flags = _parse_gltex_flags(text)

        def _f1(k: str, default: str = "0") -> str:
            vals = flags.get(k.upper())
            return vals[0][0] if vals and vals[0] else default

        start_map = flags.get("SSTARTMAPID", [])
        sm_m = start_map[0][0] if start_map and len(start_map[0]) >= 2 else "-1"
        sm_s = start_map[0][1] if start_map and len(start_map[0]) >= 2 else "-1"
        vpos_l = flags.get("VSTARTPOS", [])
        if vpos_l and len(vpos_l[0]) >= 3:
            vpos = ",".join(vpos_l[0][:3])
        else:
            vpos = "0,0,0"

        rows.append([
            clean_g_field(stem),
            _f1("EMTRIBE"),
            _f1("EMCLASS"),
            _f1("WSCHOOL"),
            _f1("WSEX"),
            _f1("WHAIR"),
            _f1("WHAIRCOLOR"),
            _f1("WFACE"),
            sm_m,
            sm_s,
            _f1("DWSTARTGATE"),
            vpos,
        ])
    return rows


def build_chaos_machine_registry(glogic_map: dict[str, tuple[str, str]]) -> list[list[str]]:
    entry = glogic_map.get("chaosmachine.ini")
    if not entry:
        return []
    with open(entry[1], "rb") as f:
        text = decode_ran_bytes(f.read())
    _, by_key = _parse_ini_sections(text)
    rows: list[list[str]] = []
    for val in by_key.get("CONFIG", {}).get("DATA", []):
        toks = _split_ini_tokens(val)
        if len(toks) >= 14:
            rows.append(toks[:14])
    return rows


def build_phase_g_config(
    client_dir: str,
    keys: RuntimeKeyring,
    aes: AesEcbProvider,
    glogic_map: dict[str, tuple[str, str]],
    pandora_cfg: dict[str, str],
) -> list[list[str]]:
    cfg: list[tuple[str, str]] = []
    seen: set[str] = set()

    def _put(k: str, v: str) -> None:
        if k not in seen:
            seen.add(k)
            cfg.append((k, clean_g_field(v)))

    # 1. Pandora [PANDORA_SETTING]
    for k in ("PandoraGoldValue", "PandoraEpValue", "PandoraReqDelay", "PandoraPremChance"):
        _put(k, pandora_cfg.get(k, "0"))

    # 2. default.charclass
    dc_entry = glogic_map.get("default.charclass")
    if dc_entry:
        with open(dc_entry[1], "rb") as f:
            dc_flags = _parse_gltex_flags(decode_ran_bytes(f.read()))
        gacha = dc_flags.get("NIDGACHAITEM", [["-1", "-1"]])[0]
        _put("GachaItemMain", gacha[0] if len(gacha) >= 2 else "-1")
        _put("GachaItemSub", gacha[1] if len(gacha) >= 2 else "-1")
        _put("GachaMaxPoint", dc_flags.get("WGACHAMAXPOINT", [["0"]])[0][0])
        _put("SelfBuffPayBA", dc_flags.get("WSELFBUFFPAYBA", [["0"]])[0][0])
        _put("SelfBuffPayFull", dc_flags.get("WSELFBUFFPAYFULL", [["0"]])[0][0])
        gold_costs = dc_flags.get("LLGOLDDURATIONCOST", [[]])[0]
        point_costs = dc_flags.get("DWPOINTDURATIONCOST", [[]])[0]
        _put("PlatBuffGoldCosts", ",".join(gold_costs[:8]) if gold_costs else "0")
        _put("PlatBuffPointCosts", ",".join(point_costs[:8]) if point_costs else "0")
        ba_only = dc_flags.get("SELFBUFF_BA_ONLY", [["-1", "-1", "0"]])[0]
        _put("SelfBuffBAOnly", ",".join(ba_only[:3]))
        for i in range(6):
            k = f"SELFBUFF_FULLBUFF_{i:02d}"
            vals = dc_flags.get(k, [])
            if vals:
                _put(f"SelfBuffFull{i:02d}", ",".join(vals[0][:3]))
        for i in range(5):
            k = f"SELFBUFF_FULLBUFF_NO_BA_{i:02d}"
            vals = dc_flags.get(k, [])
            if vals:
                _put(f"SelfBuffFullNoBA{i:02d}", ",".join(vals[0][:3]))

    # 3. <client_dir>/param.ini (CRijndael encrypted)
    param_path = os.path.join(client_dir, "param.ini")
    if os.path.isfile(param_path):
        with open(param_path, "rb") as f:
            param_bytes = decrypt_strmem(f.read(), keys, aes)
        _, param_kv = _parse_ini_sections(decode_ran_bytes(param_bytes))
        gf = param_kv.get("GAME_FEATURE", {})

        def _gf(ini_key: str, default: str = "0") -> str:
            vals = gf.get(ini_key.upper())
            return _clean_float_literal(vals[0]) if vals else default

        param_map = [
            ("DailyLoginTimeMax", "fDailyLoginTimeMax", "0"),
            ("AutoPilotRangeMax", "fAutoPilotRangeMax", "0"),
            ("AutoPotionDelay", "fAutoPotionDelay", "0"),
            ("PartyFinderSearchDelay", "fPartyFinderSearchDelay", "0"),
            ("PartyFinderJoinDelay", "fPartyFinderJoinDelay", "0"),
            ("CurrencyShopDelay", "fCurrencyShopPurchaseDelayTime", "0"),
            ("EnchantNoticeMinLevel", "wEnchantNoticeMinLevel", "0"),
            ("PersonalLockCoolDownTime", "fPersonalLockCoolDownTime", "0"),
            ("PersonalLockMaxAttempt", "wPersonalLockMaxAttempt", "0"),
            ("dwGlobalRankingClass", "dwGlobalRankingClass", "0"),
        ]
        for out_k, ini_k, dflt in param_map:
            _put(out_k, _gf(ini_k, dflt))

        flag_keys = [
            "bProduct",
            "bActivity",
            "bFeatureCodex",
            "bFeatureBattlePass",
            "bFeatureDailyLogin",
            "bFeaturePandora",
            "bFeatureGacha",
            "bFeatureBossViewer",
            "bFeaturePlatBuff",
            "bGameItemShop",
            "bUsePersonalLock",
            "bUsePartyFinder",
            "bEventPartyBattleGrounds",
            "bPVPWoeWar",
            "bWoeGVG",
            "bViewCharInfo",
            "bUseAutoPotion",
            "bUseAutoPilot",
            "bComboWhoreNotice",
            "bUseHelpWindow",
            "use_inven_sort",
            "allow_buff_remove",
            "bMaxRvPreviewEnable",
            "bDiscardItemQuestion",
            "bEnchantNotice",
        ]
        for fk in flag_keys:
            _put(fk, _gf(fk, "0"))

    return [[k, v] for k, v in cfg]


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
        "Effect.rcc": os.path.join("data", "effect", "Effect.rcc"),
        "EffectChar.rcc": os.path.join("data", "effect", "char", "EffectChar.rcc"),
        "Animation.rcc": os.path.join("data", "animation", "Animation.rcc"),
        "SkinObject.rcc": os.path.join("data", "skinobject", "SkinObject.rcc"),
        "wavtable.sg": os.path.join("sounds", "sfx", "wavtable.sg"),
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
        skill_rows, skill_icons_extracted, skill_effect_rows = parse_skill_ssf(
            emap["glogic"]["skill.ssf"][1]
        )

        item_strtable = parse_strtable(emap["glogic"]["itemstrtable.txt"][1], "IN")
        skill_strtable_primary = parse_strtable(emap["glogic"]["skillstrtable.txt"][1], "SN")
        skill_strtable_extra = (
            parse_strtable(emap["glogic"]["skillstrtable_.txt"][1], "SN")
            if "skillstrtable_.txt" in emap["glogic"]
            else {}
        )
        skill_strtable = dict(skill_strtable_extra)
        skill_strtable.update(skill_strtable_primary)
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
        map_effect_rows = build_map_effects_registry(client_dir, keys, aes)
        egp_rows = build_effect_egp_registry(
            os.path.join(client_dir, "data", "effect", "Effect.rcc"), keys, aes
        )
        rank_rows = build_rank_registry(emap["glogic"]["rank.ini"][1])
        effect_char_rows = build_effect_char_registry(
            os.path.join(client_dir, "data", "effect", "char", "EffectChar.rcc"), keys, aes
        )
        anim_cfg_rows = build_anim_cfg_registry(
            os.path.join(client_dir, "data", "animation", "Animation.rcc"), keys, aes
        )
        chf_header, chf_rows = build_crow_chf_map_with_skeleton(
            os.path.join(ran_data_dir, "CrowChfMap.tsv"),
            os.path.join(client_dir, "data", "skinobject", "SkinObject.rcc"),
            keys,
            aes,
            crows,
        )
        exp_rows = build_exp_table(emap["glogic"])
        set_option_rows = build_set_option_registry(emap["glogic"], keys, aes)
        transport_rows = build_transport_registry(emap["glogic"], keys, aes)
        audio_header, audio_rows = build_audio_registry(
            os.path.join(ran_data_dir, "AudioRegistry.tsv"),
            os.path.join(client_dir, "sounds", "sfx", "wavtable.sg"),
            os.path.join(client_dir, "sounds", "sfx"),
            keys,
            aes,
        )
        map_sound_rows = build_map_sounds_registry(client_dir, keys, aes)
        gl_map = emap["glogic"]
        item_mix_rows = build_item_mix_registry(gl_map)
        pandora_rows, pandora_cfg = build_pandora_box_registry(gl_map)
        contrib_shop_rows = build_contribution_shop_registry(gl_map)
        currency_shop_rows = build_currency_shop_registry(gl_map)
        skill_purchase_rows = build_skill_purchase_registry(gl_map)
        codex_rows = build_codex_registry(gl_map)
        activity_rows = build_activity_registry(gl_map)
        bp_mission_rows = build_battlepass_missions(gl_map)
        bp_reward_rows = build_battlepass_rewards(gl_map)
        daily_login_rows = build_daily_login_registry(gl_map)
        party_finder_rows = build_party_finder_registry(gl_map)
        search_item_rows = build_search_item_list(gl_map)
        transform_skin_rows = build_transform_skin_registry(gl_map)
        pk_combo_rows = build_pk_combo_registry(gl_map)
        emoticon_rows = build_emoticon_registry(gl_map)
        color_table_rows = build_color_table_registry(gl_map)
        help_rows = build_help_registry(gl_map)
        tip_rows = build_tip_registry(gl_map)
        item_restr_rows = build_item_restriction_registry(gl_map)
        map_drop_filter_rows = build_map_drop_filter_registry(gl_map)
        class_const_rows = build_class_const_registry(gl_map)
        charset_rows = build_charset_registry(gl_map)
        chaos_machine_rows = build_chaos_machine_registry(gl_map)
        phase_g_config_rows = build_phase_g_config(client_dir, keys, aes, gl_map, pandora_cfg)

        generated: dict[str, bytes] = {
            "ItemStats.tsv": serialize_tsv(
                [
                    "MainID", "SubID", "ItemType", "SuitType", "Grade", "ReqClassFlags",
                    "ReqLevel", "ReqPow", "ReqDex", "ReqInt", "ReqStr", "ReqSpi", "ReqStm",
                    "AttackLow", "AttackHigh", "Defense",
                    "ResistFire", "ResistIce", "ResistElec", "ResistPoison", "ResistSpirit",
                    "BuyPrice", "SellPrice", "TurnNum", "MaxPile", "Weight", "FlagsMask",
                    "SkillBookMainID", "SkillBookSubID", "BoxItems",
                    "AttackType", "HandFlags", "FieldFile",
                    "HitRate", "AvoidRate", "Addons",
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
                    "BasicValLv0", "BasicValLvMax", "IconMain", "IconSub", "Desc", "TransformSkinID",
                    "NeedWeaponL", "NeedWeaponR", "ReqArrow", "ReqBullet", "ReqCharm",
                    "UseMpLvl", "UseSpLvl", "UseHpLvl", "CooldownLvl", "HiddenWeapon",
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
            "MapEffectsRegistry.tsv": serialize_tsv(
                [
                    "WldStem", "EffectName", "EgpStem", "RanX", "RanY", "RanZ",
                    "YawDeg", "Scale", "Val1", "Val2",
                ],
                map_effect_rows,
                "MapEffectsRegistry.tsv",
            ),
            "EffectEgpRegistry.tsv": serialize_tsv(
                [
                    "EgpStem", "LayerIdx", "TypeID", "TypeName", "TextureStem", "BlendMode",
                    "ColorR", "ColorG", "ColorB", "ColorA", "SizeStart", "SizeEnd",
                    "Rate", "LifeTime", "LocalX", "LocalY", "LocalZ", "SfxStem", "Flags",
                ],
                egp_rows,
                "EffectEgpRegistry.tsv",
            ),
            "RankRegistry.tsv": serialize_tsv(
                [
                    "RankIndex", "MinMMR", "RankName", "BadgeFile", "AssetPath", "AltAssetPath",
                ],
                rank_rows,
                "RankRegistry.tsv",
            ),
            "SkillEffectsRegistry.tsv": serialize_tsv(
                [
                    "MainID", "SubID", "AnimMain", "AnimSub", "Delay4Damage",
                    "TargTime", "TargPosA", "TargPosB", "TargOne", "TargEgp",
                    "SelfZone1Time", "SelfZone1Pos", "SelfZone1Egp",
                    "SelfZone2Time", "SelfZone2Pos", "SelfZone2Egp",
                    "SelfZone3Time", "SelfZone3Pos", "SelfZone3Egp",
                    "TargZone1Time", "TargZone1Pos", "TargZone1Egp",
                    "TargZone2Time", "TargZone2Pos", "TargZone2Egp",
                    "TargZone3Time", "TargZone3Pos", "TargZone3Egp",
                    "SelfBodyTime", "SelfBodyEgp",
                    "TargBody1Time", "TargBody1Egp",
                    "TargBody2Time", "TargBody2Egp",
                    "HoldoutEgp",
                ],
                skill_effect_rows,
                "SkillEffectsRegistry.tsv",
            ),
            "EffectCharRegistry.tsv": serialize_tsv(
                [
                    "FileName", "IsArray", "PieceType", "LayerIdx",
                    "EffTypeID", "EffTypeName", "EgpRef", "TextureStem",
                    "ColorRGBA", "Intensity", "Flags",
                ],
                effect_char_rows,
                "EffectCharRegistry.tsv",
            ),
            "AnimCfgRegistry.tsv": serialize_tsv(
                [
                    "CfgStem", "SkeletonStem", "MainType", "SubType",
                    "Flag", "UnitTime", "STime", "ETime",
                    "StrikeEvents", "SoundEvents",
                ],
                anim_cfg_rows,
                "AnimCfgRegistry.tsv",
            ),
            "CrowChfMap.tsv": serialize_tsv(chf_header, chf_rows, "CrowChfMap.tsv"),
            "ExpTable.tsv": serialize_tsv(
                ["Level", "ExpMax", "ExpMax2nd", "ExpPcBase"],
                exp_rows,
                "ExpTable.tsv",
            ),
            "SetOptionRegistry.tsv": serialize_tsv(
                ["SetID", "SetName", "PartsMask", "PartsLabels", "StagesSpec", "GenSources"],
                set_option_rows,
                "SetOptionRegistry.tsv",
            ),
            "TransportRegistry.tsv": serialize_tsv(
                [
                    "Kind", "SourceFile", "LinkID", "TaxiMapIdx", "TaxiStopIdx",
                    "MapMain", "MapSub", "PosX", "PosY", "NpcMain", "NpcSub",
                    "BasicCharge", "Charge", "Prob", "MapName", "StopName",
                ],
                transport_rows,
                "TransportRegistry.tsv",
            ),
            "AudioRegistry.tsv": serialize_tsv(audio_header, audio_rows, "AudioRegistry.tsv"),
            "MapSoundsRegistry.tsv": serialize_tsv(
                MAP_SOUNDS_HEADERS,
                map_sound_rows,
                "MapSoundsRegistry.tsv",
            ),
            "ItemMixRegistry.tsv": serialize_tsv(
                [
                    "ProductID", "Category", "ResultMain", "ResultSub", "ResultNum",
                    "GoldCost", "ActivityPointCost", "RatePct", "DurationSec",
                    "ReqLevel", "ReqClassFlags", "ReqContri", "MatsSpec",
                ],
                item_mix_rows,
                "ItemMixRegistry.tsv",
            ),
            "PandoraBoxRegistry.tsv": serialize_tsv(
                ["Index", "ItemMain", "ItemSub", "ChancePct", "GoldPrice", "EpPrice", "IsRare"],
                pandora_rows,
                "PandoraBoxRegistry.tsv",
            ),
            "ContributionShopRegistry.tsv": serialize_tsv(
                [
                    "ShopFile", "ShopTitle", "CategoryID", "CategoryName",
                    "ItemMain", "ItemSub", "Damage", "Defense",
                    "ResFire", "ResIce", "ResElec", "ResPoison", "ResSpirit",
                    "GenRV", "ContributionPrice",
                ],
                contrib_shop_rows,
                "ContributionShopRegistry.tsv",
            ),
            "CurrencyShopRegistry.tsv": serialize_tsv(
                [
                    "ShopFile", "ShopTitle", "ItemMain", "ItemSub",
                    "Damage", "Defense", "ResFire", "ResIce", "ResElec",
                    "ResPoison", "ResSpirit", "GenRV",
                    "MoneyPrice", "GamePointPrice", "WarChipPrice",
                ],
                currency_shop_rows,
                "CurrencyShopRegistry.tsv",
            ),
            "SkillPurchaseRegistry.tsv": serialize_tsv(
                ["SkillMain", "SkillSub", "Cost"],
                skill_purchase_rows,
                "SkillPurchaseRegistry.tsv",
            ),
            "CodexRegistry.tsv": serialize_tsv(
                [
                    "CodexID", "Category", "Title", "Badge", "RewardVal", "NotifyType",
                    "Item1Main", "Item1Sub", "Item1Grade", "Item1Qty",
                    "Item2Main", "Item2Sub", "Item2Grade", "Item2Qty",
                    "Item3Main", "Item3Sub", "Item3Grade", "Item3Qty",
                    "Item4Main", "Item4Sub", "Item4Grade", "Item4Qty",
                    "Item5Main", "Item5Sub", "Item5Grade", "Item5Qty",
                ],
                codex_rows,
                "CodexRegistry.tsv",
            ),
            "ActivityRegistry.tsv": serialize_tsv(
                [
                    "ActivityID", "NotifyType", "ObjectType", "ObjectIDMain",
                    "ObjectIDSub", "ProgressMax", "RewardPoint", "RewardBadge",
                    "Title", "Desc",
                ],
                activity_rows,
                "ActivityRegistry.tsv",
            ),
            "BattlePassMissions.tsv": serialize_tsv(
                ["MissionID", "Type", "TargetMain", "TargetSub", "ProgressMax", "RewardExp", "Title"],
                bp_mission_rows,
                "BattlePassMissions.tsv",
            ),
            "BattlePassRewards.tsv": serialize_tsv(
                ["Level", "NormalMain", "NormalSub", "PremiumMain", "PremiumSub"],
                bp_reward_rows,
                "BattlePassRewards.tsv",
            ),
            "DailyLoginRegistry.tsv": serialize_tsv(
                ["Day", "RewardMain", "RewardSub"],
                daily_login_rows,
                "DailyLoginRegistry.tsv",
            ),
            "PartyFinderRegistry.tsv": serialize_tsv(
                ["Index", "MapMain", "MapSub", "MapLabel"],
                party_finder_rows,
                "PartyFinderRegistry.tsv",
            ),
            "SearchItemList.tsv": serialize_tsv(
                ["ItemName"],
                search_item_rows,
                "SearchItemList.tsv",
            ),
            "TransformSkinRegistry.tsv": serialize_tsv(
                ["SkinID", "ChfFile"],
                transform_skin_rows,
                "TransformSkinRegistry.tsv",
            ),
            "PKComboRegistry.tsv": serialize_tsv(
                ["ComboIndex", "LabelKey", "SoundFile"],
                pk_combo_rows,
                "PKComboRegistry.tsv",
            ),
            "EmoticonRegistry.tsv": serialize_tsv(
                ["ID", "Used", "Motion", "TermList"],
                emoticon_rows,
                "EmoticonRegistry.tsv",
            ),
            "ColorTableRegistry.tsv": serialize_tsv(
                ["Index", "R", "G", "B"],
                color_table_rows,
                "ColorTableRegistry.tsv",
            ),
            "HelpRegistry.tsv": serialize_tsv(
                ["NodeIndex", "ParentIndex", "Depth", "Title", "Content"],
                help_rows,
                "HelpRegistry.tsv",
            ),
            "TipRegistry.tsv": serialize_tsv(
                ["TipIndex", "Text"],
                tip_rows,
                "TipRegistry.tsv",
            ),
            "ItemRestrictionRegistry.tsv": serialize_tsv(
                ["Scope", "ItemMain", "ItemSub", "TargetID"],
                item_restr_rows,
                "ItemRestrictionRegistry.tsv",
            ),
            "MapDropFilterRegistry.tsv": serialize_tsv(
                ["MapMain", "MapSub", "ItemMain", "ItemSub"],
                map_drop_filter_rows,
                "MapDropFilterRegistry.tsv",
            ),
            "ClassConstRegistry.tsv": serialize_tsv(
                [
                    "ClassIdx", "fWALKVELO", "fRUNVELO",
                    "fHP_STR", "fMP_SPI", "fSP_STA",
                    "fHIT_DEX", "fAVOID_DEX", "fDEFENSE_DEX",
                    "fPA_POW", "fPA_DEX", "fSA_POW", "fSA_DEX",
                    "fMA_DEX", "fMA_SPI", "fMA_INT",
                    "fCONV_AP", "fCONV_DP", "fCONV_PA", "fCONV_SA",
                    "wBEGIN_AP", "wBEGIN_DP", "wBEGIN_PA", "wBEGIN_SA",
                    "fLVLUP_AP", "fLVLUP_DP", "fLVLUP_PA", "fLVLUP_SA",
                    "BeginStats", "LvlUpStats", "ClassEffect",
                ],
                class_const_rows,
                "ClassConstRegistry.tsv",
            ),
            "CharsetRegistry.tsv": serialize_tsv(
                [
                    "CharsetStem", "emTribe", "emClass", "wSchool", "wSex",
                    "wHair", "wHairColor", "wFace",
                    "sStartMapMain", "sStartMapSub", "dwStartGate", "vStartPos",
                ],
                charset_rows,
                "CharsetRegistry.tsv",
            ),
            "ChaosMachineRegistry.tsv": serialize_tsv(
                [
                    "ReqGroupID", "ResultGroupID", "Cost", "ChancePct",
                    "Mat1Main", "Mat1Sub", "Mat1Num",
                    "Mat2Main", "Mat2Sub", "Mat2Num",
                    "Mat3Main", "Mat3Sub", "Mat3Num",
                    "ConsumeMainItem",
                ],
                chaos_machine_rows,
                "ChaosMachineRegistry.tsv",
            ),
            "PhaseGConfig.tsv": serialize_tsv(
                ["Key", "Value"],
                phase_g_config_rows,
                "PhaseGConfig.tsv",
            ),
        }
        return patch_ver, game_ver, generated, archives_meta
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)


def collect_table_stats(
    ran_data_dir: str,
    generated: dict[str, bytes],
) -> tuple[dict[str, dict], list[str]]:
    """Return (tables_meta, regression_errors) for all registered TSVs."""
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
        f"{len(tables_meta)}/{len(BASELINE_LINE_FLOORS)} TSVs verified (zero regressions, all hashes match)"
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
        f"Updated {len(generated)} TSVs + client_sync_meta.json ({len(tables_meta)}/{len(BASELINE_LINE_FLOORS)} TSVs verified)"
    )
    for fname in BASELINE_LINE_FLOORS:
        info = tables_meta[fname]
        tag = "CURATED" if fname in CURATED_PRESERVED_TABLES else "SYNCED "
        print(f"  {tag} {fname:<24} lines={info['lines']:<6} rows={info['rows']:<6} sha256={info['sha256'][:12]}")
    return 0


def run_map_sounds_only(
    client_dir: str,
    project_dir: str,
    key_dir: str,
) -> int:
    ran_data_dir = os.path.join(project_dir, "Content", "RanData")
    out_path = os.path.join(ran_data_dir, "MapSoundsRegistry.tsv")

    keys = RuntimeKeyring(key_dir)
    aes = AesEcbProvider()
    try:
        rows = build_map_sounds_registry(client_dir, keys, aes)
    finally:
        aes.close()

    raw_bytes = serialize_tsv(MAP_SOUNDS_HEADERS, rows, "MapSoundsRegistry.tsv")
    line_count = count_text_lines(raw_bytes)
    floor = BASELINE_LINE_FLOORS["MapSoundsRegistry.tsv"]
    if line_count < floor:
        raise RuntimeError(f"MapSoundsRegistry.tsv regression: {line_count} lines < {floor}")
    atomic_write_bytes(out_path, raw_bytes)
    unique_maps = len({r[0] for r in rows})
    unique_wavs = len({r[2] for r in rows})
    print(
        f"[MAP_SOUNDS OK] Wrote {out_path} | lines={line_count} rows={len(rows)} "
        f"maps={unique_maps} wavs={unique_wavs} sha256={sha256_bytes(raw_bytes)[:12]}"
    )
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
    mode_group.add_argument("--map-sounds-only", action="store_true", help="Extract and write Content/RanData/MapSoundsRegistry.tsv standalone")
    parser.add_argument("--client-dir", default=DEFAULT_CLIENT_DIR, help="Read-only path to Juver2010 client root")
    parser.add_argument("--project-dir", default=default_project_dir, help="Path to UEZEST project root")
    parser.add_argument("--key-dir", default=default_key_dir, help="Read-only path to KeyRotation header directory (or set RAN_KEY_DIR)")
    parser.add_argument("--app-version", default=None, help="App version prefix X.Y.Z for DefaultGame.ini ProjectVersion")
    parser.add_argument("--force", action="store_true", help="Bypass baseline line-count floor guard during --sync")
    args = parser.parse_args()

    try:
        if args.check:
            return run_check(args.client_dir, args.project_dir, args.key_dir)
        if args.map_sounds_only:
            return run_map_sounds_only(args.client_dir, args.project_dir, args.key_dir)
        return run_sync(args.client_dir, args.project_dir, args.key_dir, args.app_version, args.force)
    except Exception as exc:
        print(f"[ERROR] {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
