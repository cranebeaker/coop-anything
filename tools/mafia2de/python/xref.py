#!/usr/bin/env python3
"""
Find code cross-references to a string inside the executable.

Given an ASCII string (or a file offset), scan the executable sections for
the RIP-relative disp32 that points at it and report the referencing
instruction.

In x86-64 the disp32 of a RIP-relative operand is always the last field
of the instruction, so the cheap filter is: for every 4 byte position p,
check whether p + 4 + disp32(p) equals the target address. Only the few
surviving positions are then verified with a real disassembly, which keeps
the scan over a 24 MB .text section fast.

Usage:
  xref.py <binary> --string "SteamNetworking005"
  xref.py <binary> --at 0x186af50 [--context 3]
"""

import argparse
import re
import struct
import sys
from pathlib import Path

import capstone
import pefile

MD = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
MD.detail = True
MD.skipdata = True


def find_string(data, needle):
    pat = needle.encode('latin-1') + b'\x00'
    return [m.start() for m in re.finditer(re.escape(pat), data)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('binary')
    ap.add_argument('--string', default=None)
    ap.add_argument('--at', type=lambda s: int(s, 0), default=None)
    ap.add_argument('--context', type=int, default=0,
                    help='print N instructions around each hit')
    ap.add_argument('--max-hits', type=int, default=200)
    args = ap.parse_args()

    pe = pefile.PE(args.binary)
    data = bytes(pe.__data__)
    base = pe.OPTIONAL_HEADER.ImageBase

    if args.string:
        offsets = find_string(data, args.string)
        if not offsets:
            print('string not found')
            return 1
    else:
        offsets = [args.at]

    targets = {}
    for o in offsets:
        rva = pe.get_rva_from_offset(o)
        if rva is None:
            continue
        txt = data[o:o + 96].split(b'\x00')[0].decode('latin-1', 'replace')
        targets[rva + base] = (o, txt)
    for va, (off, txt) in targets.items():
        print(f'target {hex(va)} (file {hex(off)}): {txt}')

    hits = 0
    seen = set()
    for s in pe.sections:
        if not (s.Characteristics & 0x20000000):
            continue
        raw = s.PointerToRawData
        size = s.SizeOfRawData
        va0 = base + s.VirtualAddress
        blob = data[raw:raw + size]

        # cheap filter: p is the offset of the disp32 field
        cand = []
        for p in range(0, size - 4):
            disp = struct.unpack_from('<i', blob, p)[0]
            end_va = va0 + p + 4
            if end_va + disp in targets:
                cand.append(p)

        # verify: the instruction must start at most 15 bytes before the
        # disp32 field and end exactly at it
        for p in cand:
            for start in range(max(0, p - 14), p + 1):
                for ins in MD.disasm(blob[start:start + 15], va0 + start):
                    if ins.address + ins.size != va0 + p + 4:
                        break
                    if ins.id == 0:
                        break
                    ok = False
                    for op in ins.operands:
                        if (op.type == capstone.x86.X86_OP_MEM
                                and op.mem.base == capstone.x86.X86_REG_RIP
                                and ins.address + ins.size + op.mem.disp
                                in targets):
                            ok = True
                    if ok:
                        if ins.address in seen:
                            break
                        seen.add(ins.address)
                        hits += 1
                        if hits > args.max_hits:
                            print('  ... too many hits, stopping')
                            print(f'\n--- {hits} xrefs')
                            return 0
                        print(f'\n  xref {hex(ins.address)}  {ins.mnemonic} '
                              f'{ins.op_str}   -> '
                              f'{hex(ins.address + ins.size + [op.mem.disp for op in ins.operands if op.type == capstone.x86.X86_OP_MEM and op.mem.base == capstone.x86.X86_REG_RIP][0])}')
                        if args.context:
                            lo = max(0, start - 64)
                            ctx = list(MD.disasm(blob[lo:start + 15], va0 + lo))
                            for j, ci in enumerate(ctx):
                                mark = '>>' if ci.address == ins.address else '  '
                                print(f'    {mark} {ci.address:016x}  '
                                      f'{ci.mnemonic:8} {ci.op_str}')
                    break

    print(f'\n--- {hits} xrefs')
    return 0


if __name__ == '__main__':
    sys.exit(main())
