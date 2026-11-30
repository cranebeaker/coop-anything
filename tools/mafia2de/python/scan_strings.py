#!/usr/bin/env python3
"""
String Scanner for Mafia II DE Executable
Extracts and categorizes strings relevant to co-op development.
"""

import sys
import re
import json
import mmap
from pathlib import Path
from typing import Dict, List, Set
from dataclasses import dataclass, asdict
from collections import defaultdict


@dataclass
class StringEntry:
    address: int
    value: str
    category: str
    length: int


CATEGORIES = {
    "lua_vm": [
        "hks", "HavokScript", "luaL_Reg", "lua_State", "lua_CFunction",
        "lua_push", "lua_get", "lua_set", "lua_call", "lua_pcall",
        "luaL_newstate", "luaL_openlibs", "luaL_loadstring",
        "lua_newthread", "lua_resume", "lua_yield"
    ],
    "mission_story": [
        "SetMissionState", "QuestSetCustomState", "ObjectiveActivate",
        "RequestCheckpointSave", "RequestMissionSave", "Retry",
        "ShowMissionRestart", "ShowMissionComplete",
        "SetCurrentStoryId", "SetCurrentAct", "SetCurrentSubAct",
        "GameOver", "CityTransfer", "EnableSaveLogic",
        "QuestSetActive", "QuestSetFinished",
        "AddQuestChapter", "AddQuestObjective", "AddSecondaryObjective",
        "UpdateSimpleObjective", "UpdateRolloverDateAndImage",
        "RegisterVehicleDirect", "RegisterIconEntityDirect",
        "CreateScriptActorAction", "ZombieShotAtEntityStart",
        "ZombieShotAtEntityStop", "ModifyGameTime", "SetRespawnPosDir",
        "ShowTitleCard", "HideTitleCard", "OpenScotchTutorial",
        "AcceptMissionRestart", "GetMissionTime", "GetActivePlayer",
        "CrossedCheckPoint", "title_card_mm_"
    ],
    "save_system": [
        "SHGetFolderPathA", "CSIDL_PERSONAL", "CSIDL_APPDDATA",
        "My Games", "Mafia II Definitive Edition", "Mafia Definitive Edition",
        "Saves", "profiles", "gamesaves", ".sav", ".pf",
        "PersistentDataStorage", "MissionReplayUnlocked",
        "launchconfig.cfg", "videoconfig.cfg",
        "profile_data_storage", "SaveManager", "SaveSystem"
    ],
    "eos_network": [
        "EOS_", "eossdk", "EOS_Platform", "EOS_Auth", "EOS_P2P",
        "EOS_Connect", "EOS_Lobby", "EOS_Sessions", "EOS_Presence",
        "EOS_Friends", "EOS_Achievements", "EOS_Ecom", "EOS_Stats",
        "EOS_Platform_Create", "EOS_Platform_Release",
        "EOS_P2P_SendPacket", "EOS_P2P_ReceivePacket",
        "EOS_Auth_Login", "EOS_Auth_Logout"
    ],
    "managers_classes": [
        "C_GameDirector", "C_QuestManager", "C_MissionManager",
        "C_PlotlinesManager", "C_DialogStateManager", "C_JournalManager",
        "C_StreamingWorldState", "C_PoliceForce", "C_TrafficSystem",
        "C_AISystem", "C_SaveManager", "C_SaveSystem",
        "C_GameActivitiesSpawnSystem", "C_StreamingWorld",
        "GameDirector", "QuestManager", "MissionManager"
    ],
    "sds_archives": [
        "SDS", ".vi.compiled", ".ires.compiled", ".entity.compiled",
        ".iprofai", ".iproftime", ".gxml", "GENR",
        "sds_retail", "script/", "missions/", "mm_",
        "zlEU", "OodleLZ_Decompress", "oo2core"
    ],
    "input_window": [
        "DirectInput", "XInput", "XInputGetState", "XInputSetState",
        "XInputGetCapabilities", "GetCursorPos", "ClipCursor",
        "WM_ACTIVATE", "WM_ACTIVATEAPP", "WM_KILLFOCUS"
    ],
    "steam_online": [
        "steam_api", "SteamAPI", "SteamUser", "SteamFriends",
        "SteamNetworking", "CSteamID", "HSteamNetConnection",
        "ISteamNetworkingSockets", "SteamP2P"
    ],
    "paths_urls": [
        "http://", "https://", "my.2k.com", "api.2kcoretech",
        "sso", "telemetry", "promotions", "2k.com",
        "Hangar 13", "2K Games"
    ]
}


def categorize_string(s: str) -> str:
    """Return first matching category or 'other'."""
    s_lower = s.lower()
    for cat, keywords in CATEGORIES.items():
        for kw in keywords:
            if kw.lower() in s_lower:
                return cat
    return "other"


def extract_strings(data: bytes, base_addr: int, min_len: int = 4) -> List[StringEntry]:
    """Extract ASCII/UTF-8 strings from binary data."""
    strings = []
    i = 0
    while i < len(data):
        # Look for printable sequence
        if 32 <= data[i] <= 126:
            start = i
            while i < len(data) and 32 <= data[i] <= 126:
                i += 1
            length = i - start
            if length >= min_len:
                try:
                    value = data[start:i].decode('ascii')
                    cat = categorize_string(value)
                    strings.append(StringEntry(
                        address=base_addr + start,
                        value=value,
                        category=cat,
                        length=length
                    ))
                except UnicodeDecodeError:
                    pass
        else:
            i += 1
    return strings


def extract_unicode_strings(data: bytes, base_addr: int, min_len: int = 4) -> List[StringEntry]:
    """Extract UTF-16LE strings."""
    strings = []
    i = 0
    while i < len(data) - 1:
        if data[i] != 0 and data[i + 1] == 0 and 32 <= data[i] <= 126:
            start = i
            while i < len(data) - 1 and data[i] != 0 and data[i + 1] == 0:
                i += 2
            length = (i - start) // 2
            if length >= min_len:
                try:
                    value = data[start:i].decode('utf-16le')
                    cat = categorize_string(value)
                    strings.append(StringEntry(
                        address=base_addr + start,
                        value=value,
                        category=cat,
                        length=length
                    ))
                except UnicodeDecodeError:
                    pass
        else:
            i += 1
    return strings


def get_image_base(exe_path: Path) -> int:
    """Read PE image base."""
    with open(exe_path, 'rb') as f:
        data = f.read(0x200)
    pe_offset = struct.unpack('<I', data[0x3C:0x40])[0]
    if pe_offset + 0x38 < len(data):
        return struct.unpack('<Q', data[pe_offset + 0x30:pe_offset + 0x38])[0]
    return 0x140000000  # Default 64-bit base


import struct


def main():
    if len(sys.argv) < 2:
        print("Usage: scan_strings.py <exe_path> [output.json] [min_len]")
        sys.exit(1)

    exe_path = Path(sys.argv[1])
    output_file = sys.argv[2] if len(sys.argv) > 2 else "strings_scan.json"
    min_len = int(sys.argv[3]) if len(sys.argv) > 3 else 4

    print(f"Loading {exe_path}...")
    image_base = get_image_base(exe_path)
    print(f"Image base: 0x{image_base:X}")

    with open(exe_path, 'rb') as f:
        with mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as mm:
            data = mm.read()

    print(f"File size: {len(data):,} bytes")
    print("Extracting ASCII strings...")
    ascii_strings = extract_strings(data, image_base, min_len)
    print(f"  Found {len(ascii_strings)} ASCII strings")

    print("Extracting Unicode strings...")
    unicode_strings = extract_unicode_strings(data, image_base, min_len)
    print(f"  Found {len(unicode_strings)} Unicode strings")

    all_strings = ascii_strings + unicode_strings

    # Categorize
    by_category = defaultdict(list)
    for s in all_strings:
        by_category[s.category].append(asdict(s))

    # Deduplicate by value
    seen = set()
    unique = []
    for s in all_strings:
        key = (s.value, s.category)
        if key not in seen:
            seen.add(key)
            unique.append(s)

    # Sort by category then address
    unique.sort(key=lambda x: (x.category, x.address))

    # Build results
    results = {
        "exe": str(exe_path),
        "image_base": hex(image_base),
        "file_size": len(data),
        "total_strings": len(all_strings),
        "unique_strings": len(unique),
        "categories": {cat: len(lst) for cat, lst in by_category.items()},
        "strings": [asdict(s) for s in unique]
    }

    # Save
    with open(output_file, 'w', encoding='utf-8') as f:
        json.dump(results, f, indent=2, ensure_ascii=False)

    print(f"\nResults saved to {output_file}")
    print("\nCategory breakdown:")
    for cat, count in sorted(results["categories"].items(), key=lambda x: -x[1]):
        print(f"  {cat}: {count}")

    # Print interesting finds
    for cat in ["lua_vm", "mission_story", "save_system", "eos_network", "managers_classes"]:
        if cat in by_category:
            print(f"\n=== {cat} ({len(by_category[cat])}) ===")
            for s in by_category[cat][:20]:
                print(f"  0x{s['address']:X}: {s['value'][:120]}")


if __name__ == "__main__":
    main()