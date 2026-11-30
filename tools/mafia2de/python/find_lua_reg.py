#!/usr/bin/env python3
"""
Locate the Lua C API registration tables (luaL_Reg arrays) inside the
Mafia II DE executable.

A luaL_Reg array in a 64 bit binary looks like

    struct { const char *name; lua_CFunction func; } luaL_Reg[];

so in .rdata we should find runs of 16 byte slots where every even slot
points at a printable ASCII string and every odd slot points into the
executable code. Finding those runs tells us both the API surface and the
address of each implementation, which is what a hook needs.
"""

import argparse
import json
import re
import struct
import sys
from pathlib import Path

import pefile

STR_RE = re.compile(rb'[\x20-\x7e]{2,}\x00')


def collect_strings(pe):
    """Map VA -> (text, file offset) for every printable ASCII string."""
    out = {}
    image_base = pe.OPTIONAL_HEADER.ImageBase
    data = bytearray(pe.__data__)
    for m in STR_RE.finditer(bytes(data)):
        text = m.group()[:-1].decode('ascii', 'replace')
        rva = pe.get_rva_from_offset(m.start())
        if rva is None:
            continue
        out[rva + image_base] = (text, m.start())
    return out, image_base


def code_ranges(pe):
    """Executable VA ranges."""
    base = pe.OPTIONAL_HEADER.ImageBase
    ranges = []
    for s in pe.sections:
        name = s.Name.rstrip(b'\x00').decode('ascii', 'replace')
        if s.Characteristics & 0x20000000:   # IMAGE_SCN_MEM_EXECUTE
            ranges.append((s.VirtualAddress + base,
                           s.VirtualAddress + s.Misc_VirtualSize + base,
                           name))
    return ranges


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('binary')
    ap.add_argument('--out', default='lua_reg_tables.json')
    ap.add_argument('--min-entries', type=int, default=3)
    ap.add_argument('--dump', default=None,
                    help='print the entries of this table (index)')
    args = ap.parse_args()

    pe = pefile.PE(args.binary, fast_load=False)
    strings, image_base = collect_strings(pe)
    code = code_ranges(pe)
    data = bytes(pe.__data__)

    def in_code(rva):
        return any(lo <= rva < hi for lo, hi, _ in code)

    tables = []
    for s in pe.sections:
        if not (s.Characteristics & 0x40000000):   # IMAGE_SCN_MEM_READ
            continue
        if s.Characteristics & 0x20000000:
            continue
        start = s.PointerToRawData
        end = start + s.SizeOfRawData
        off = start
        while off + 16 <= end:
            rva_slot = pe.get_rva_from_offset(off)
            if rva_slot is None:
                break
            name_va, fn_va = struct.unpack_from('<QQ', data, off)
            # a slot is a candidate if the name pointer lands on a string
            nm = strings.get(name_va)
            if nm is None or not in_code(fn_va):
                off += 8
                continue
            # extend the run
            entries = []
            o = off
            while o + 16 <= end:
                nv, fv = struct.unpack_from('<QQ', data, o)
                n = strings.get(nv)
                if n is None or not in_code(fv):
                    break
                entries.append({
                    'name': n[0],
                    'name_va': nv,
                    'fn_va': fv,
                })
                o += 16
            if len(entries) >= args.min_entries:
                tables.append({
                    'index': len(tables),
                    'section': s.Name.rstrip(b'\x00').decode('ascii', 'replace'),
                    'rva': pe.get_rva_from_offset(off),
                    'va': pe.get_rva_from_offset(off) + image_base,
                    'file_offset': off,
                    'entries': entries,
                })
            off = o if o > off else off + 8

    total = sum(len(t['entries']) for t in tables)
    print(f'image base: {hex(image_base)}')
    print(f'tables: {len(tables)}  entries: {total}')

    Path(args.out).write_text(json.dumps({
        'binary': str(args.binary),
        'image_base': image_base,
        'tables': tables,
    }, indent=2, ensure_ascii=False), encoding='utf-8')
    print(f'out: {args.out}')

    if args.dump is not None:
        t = tables[int(args.dump)]
        print(f"--- table #{t['index']} @ {hex(t['va'])} ({len(t['entries'])} entries)")
        for e in t['entries']:
            print(f"  {e['fn_va']:016x}  {e['name']}")


if __name__ == '__main__':
    sys.exit(main())
