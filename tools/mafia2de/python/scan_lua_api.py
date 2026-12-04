#!/usr/bin/env python3
"""
Static Lua API mapper for Mafia II Definitive Edition binaries.

The retail binaries are stripped, so the symbol table is useless. What is
not stripped is the *string* table, and the game registers its Lua bindings
through luaL_Reg arrays:

    struct luaL_Reg { const char *name; lua_CFunction func; };

In a 64-bit image an entry is 16 bytes: an RVA pointing at an ASCII name and
an RVA pointing at a function in an executable section. Scanning the data
sections for those pairs recovers the whole Lua API together with the
address of each implementation.

Also reported:
  * every string constant that looks like a game Lua API name
  * the RVA of each, plus the function that references it
  * vtable-like runs of code pointers in the data sections
"""

import argparse
import json
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path
from typing import Dict, List, Optional, Tuple

import pefile

ASCII_RE = re.compile(rb'[\x20-\x7e]{2,256}\x00')

# Names known from the Mafia I DE API, used to score a candidate table.
KNOWN_API = [
    'SetMissionState', 'QuestSetCustomState', 'ObjectiveActivate',
    'RequestCheckpointSave', 'RequestMissionSave', 'ShowMissionRestart',
    'ShowMissionComplete', 'SetCurrentStoryId', 'SetCurrentAct',
    'GameOver', 'CityTransfer', 'EnableSaveLogic', 'QuestSetActive',
    'QuestSetFinished', 'AddQuestChapter', 'AddQuestObjective',
    'ModifyGameTime', 'SetRespawnPosDir', 'ShowTitleCard',
    'AcceptMissionRestart', 'GetMissionTime', 'GetActivePlayer',
    'CrossedCheckPoint', 'LuaLog', 'Log', 'print',
]


class Binary:
    def __init__(self, path: Path):
        self.path = path
        self.pe = pefile.PE(str(path), fast_load=False)
        self.image_base = self.pe.OPTIONAL_HEADER.ImageBase
        self.sections = []
        for s in self.pe.sections:
            name = s.Name.rstrip(b'\x00').decode('ascii', errors='replace')
            self.sections.append({
                'name': name,
                'rva': s.VirtualAddress,
                'vsize': s.Misc_VirtualSize,
                'raw_size': s.SizeOfRawData,
                'data': s.get_data(),
                'exec': bool(s.Characteristics & 0x20000000),
                'write': bool(s.Characteristics & 0x80000000),
            })

    # -- address helpers --------------------------------------------------
    def rva_to_offset(self, rva: int) -> Optional[int]:
        for s in self.pe.sections:
            if s.VirtualAddress <= rva < s.VirtualAddress + max(s.Misc_VirtualSize, s.SizeOfRawData):
                return s.PointerToRawData + (rva - s.VirtualAddress)
        return None

    def offset_to_rva(self, off: int) -> Optional[int]:
        for s in self.pe.sections:
            if s.PointerToRawData <= off < s.PointerToRawData + s.SizeOfRawData:
                return s.VirtualAddress + (off - s.PointerToRawData)
        return None

    def section_of(self, rva: int) -> Optional[dict]:
        for s in self.sections:
            if s['rva'] <= rva < s['rva'] + max(s['vsize'], s['raw_size']):
                return s
        return None

    def is_code(self, rva: int) -> bool:
        s = self.section_of(rva)
        return bool(s and s['exec'])

    def read_at_rva(self, rva: int, size: int) -> Optional[bytes]:
        s = self.section_of(rva)
        if not s:
            return None
        off = rva - s['rva']
        if off < 0 or off + size > len(s['data']):
            return None
        return s['data'][off:off + size]

    def cstring_at_rva(self, rva: int, max_len: int = 128) -> Optional[str]:
        raw = self.read_at_rva(rva, max_len)
        if not raw:
            return None
        end = raw.find(b'\x00')
        if end < 0:
            return None
        text = raw[:end]
        if not text:
            return None
        if not all(32 <= b <= 126 for b in text):
            return None
        return text.decode('ascii')

    # -- string table -----------------------------------------------------
    def strings(self) -> List[Tuple[int, str]]:
        """(rva, text) for every ASCII string in the image."""
        out = []
        for s in self.sections:
            for m in ASCII_RE.finditer(s['data']):
                text = m.group()[:-1].decode('ascii', errors='replace')
                if len(text) < 2:
                    continue
                out.append((s['rva'] + m.start(), text))
        return out

    def read_u64(self, rva: int) -> Optional[int]:
        raw = self.read_at_rva(rva, 8)
        if raw is None or len(raw) < 8:
            return None
        return struct.unpack('<Q', raw)[0]

    def read_u32(self, rva: int) -> Optional[int]:
        raw = self.read_at_rva(rva, 4)
        if raw is None or len(raw) < 4:
            return None
        return struct.unpack('<I', raw)[0]


def scan_lua_reg_tables(binary: Binary, min_entries: int = 3) -> List[dict]:
    """Find luaL_Reg tables in the writable/read-only data sections."""
    tables = []
    seen = set()

    for sec in binary.sections:
        if sec['exec']:
            continue
        data = sec['data']
        base = sec['rva']
        n = len(data)
        # Entries are 16 bytes and 8-byte aligned in practice.
        off = 0
        while off + 16 <= n:
            name_rva = struct.unpack_from('<Q', data, off)[0]
            func_rva = struct.unpack_from('<Q', data, off + 8)[0]
            if not (binary.image_base <= name_rva < binary.image_base + 0x10000000):
                off += 8
                continue
            if not (binary.image_base <= func_rva < binary.image_base + 0x10000000):
                off += 8
                continue
            name_rva -= binary.image_base
            func_rva -= binary.image_base
            if not binary.is_code(func_rva):
                off += 8
                continue
            name = binary.cstring_at_rva(name_rva)
            if not name or not name[0].isalpha():
                off += 8
                continue

            # Extend the table forward until the {NULL,NULL} terminator.
            entries = []
            pos = off
            terminated = False
            while pos + 16 <= n:
                a = struct.unpack_from('<Q', data, pos)[0]
                b = struct.unpack_from('<Q', data, pos + 8)[0]
                if a == 0 and b == 0:
                    terminated = True
                    break
                if not (binary.image_base <= a < binary.image_base + 0x10000000):
                    break
                if not (binary.image_base <= b < binary.image_base + 0x10000000):
                    break
                ar = a - binary.image_base
                br = b - binary.image_base
                if not binary.is_code(br):
                    break
                nm = binary.cstring_at_rva(ar)
                if not nm:
                    break
                entries.append({'name': nm, 'name_rva': hex(ar),
                                'func_rva': hex(br), 'func_va': hex(binary.image_base + br)})
                pos += 16
                if len(entries) > 512:
                    break
            if terminated and len(entries) >= min_entries:
                table_rva = base + off
                if table_rva in seen:
                    continue
                seen.add(table_rva)
                known = [e for e in entries if e['name'] in KNOWN_API]
                tables.append({
                    'table_rva': hex(table_rva),
                    'table_va': hex(binary.image_base + table_rva),
                    'section': sec['name'],
                    'entry_count': len(entries),
                    'known_api_hits': len(known),
                    'entries': entries,
                })
                # Skip the whole table so that shifted views of the same
                # table are not reported again.
                off = pos
                continue
            off += 8
    tables.sort(key=lambda t: (-t['known_api_hits'], -t['entry_count']))
    return tables


def scan_vtables(binary: Binary, min_methods: int = 4) -> List[dict]:
    """Find runs of code pointers in data sections (C++ vtables)."""
    out = []
    for sec in binary.sections:
        if sec['exec']:
            continue
        data = sec['data']
        base = sec['rva']
        n = len(data)
        pos = 0
        while pos + 8 <= n:
            ptr = struct.unpack_from('<Q', data, pos)[0]
            if not (binary.image_base <= ptr < binary.image_base + 0x10000000):
                pos += 8
                continue
            if not binary.is_code(ptr - binary.image_base):
                pos += 8
                continue
            methods = []
            p = pos
            while p + 8 <= n:
                q = struct.unpack_from('<Q', data, p)[0]
                if not (binary.image_base <= q < binary.image_base + 0x10000000):
                    break
                r = q - binary.image_base
                if not binary.is_code(r):
                    break
                methods.append(hex(r))
                p += 8
                if len(methods) > 256:
                    break
            if len(methods) >= min_methods:
                out.append({
                    'vtable_rva': hex(base + pos),
                    'section': sec['name'],
                    'method_count': len(methods),
                    'methods': methods,
                })
                pos = p
            else:
                pos += 8
    return out


def find_known_api_strings(binary: Binary) -> List[dict]:
    """Locate the known API names as plain strings and report their RVA."""
    hits = []
    wanted = set(KNOWN_API)
    for rva, text in binary.strings():
        if text in wanted:
            hits.append({'name': text, 'rva': hex(rva), 'va': hex(binary.image_base + rva)})
    return hits


def scan_data_references(binary: Binary) -> List[dict]:
    """For every 8-byte pointer in a data section, report what it points to.

    This is the raw material for correlating string constants with the code
    that uses them without a full decompiler.
    """
    refs = []
    for sec in binary.sections:
        if sec['exec']:
            continue
        data = sec['data']
        base = sec['rva']
        for off in range(0, len(data) - 8, 8):
            ptr = struct.unpack_from('<Q', data, off)[0]
            if not (binary.image_base <= ptr < binary.image_base + 0x10000000):
                continue
            rva = ptr - binary.image_base
            text = binary.cstring_at_rva(rva)
            if text and 2 <= len(text) <= 96 and all(32 <= ord(c) <= 126 for c in text):
                refs.append({
                    'slot_rva': hex(base + off),
                    'target_rva': hex(rva),
                    'is_code': binary.is_code(rva),
                    'text': text,
                })
    return refs


def main():
    ap = argparse.ArgumentParser(description='Mafia II DE Lua API mapper')
    ap.add_argument('binary', nargs='+')
    ap.add_argument('--out', default='lua_api.json')
    ap.add_argument('--min-entries', type=int, default=3)
    args = ap.parse_args()

    report = {'binaries': []}
    for bpath in args.binary:
        p = Path(bpath)
        if not p.exists():
            print(f'missing: {p}')
            continue
        print(f'== {p.name}')
        b = Binary(p)
        tables = scan_lua_reg_tables(b, args.min_entries)
        vt = scan_vtables(b)
        known = find_known_api_strings(b)
        print(f'   luaL_Reg candidates: {len(tables)}')
        for t in tables[:10]:
            print(f'      {t["table_rva"]} entries={t["entry_count"]} '
                  f'known_api={t["known_api_hits"]}')
            for e in t['entries'][:12]:
                print(f'         {e["name"]:<40} {e["func_va"]}')
        print(f'   vtables: {len(vt)}')
        print(f'   known API name strings: {len(known)}')
        for k in known[:40]:
            print(f'      {k["name"]:<40} {k["va"]}')
        report['binaries'].append({
            'path': str(p),
            'image_base': hex(b.image_base),
            'sections': [{k: v for k, v in s.items() if k != 'data'} for s in b.sections],
            'lua_reg_tables': tables,
            'vtables': vt,
            'known_api_strings': known,
        })

    with open(args.out, 'w', encoding='utf-8') as f:
        json.dump(report, f, indent=2, ensure_ascii=False)
    print(f'report: {args.out}')


if __name__ == '__main__':
    main()
