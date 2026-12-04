#!/usr/bin/env python3
"""
Disassemble a window of code from the executable.

Usage:
  disasm_at.py <binary> 0x14162ca40 --count 40
  disasm_at.py <binary> 0x14162ca40 --count 40 --before 40
"""

import argparse
import sys

import capstone
import pefile

MD = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
MD.detail = True
MD.skipdata = True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('binary')
    ap.add_argument('address', type=lambda s: int(s, 0))
    ap.add_argument('--count', type=int, default=40)
    ap.add_argument('--before', type=int, default=0)
    args = ap.parse_args()

    pe = pefile.PE(args.binary)
    data = bytes(pe.__data__)
    base = pe.OPTIONAL_HEADER.ImageBase

    rva = args.address - base
    off = pe.get_offset_from_rva(rva)
    start = max(0, off - args.before * 8)
    blob = data[start:start + 4096]

    n = 0
    for ins in MD.disasm(blob, base + pe.get_rva_from_offset(start)):
        if ins.address >= args.address:
            n += 1
        if ins.address >= args.address and n > args.count:
            break
        if ins.address < args.address and n == 0 and args.before == 0:
            continue
        mark = '>>' if ins.address == args.address else '  '
        print(f'{mark} {ins.address:016x}  {ins.mnemonic:8} {ins.op_str}')


if __name__ == '__main__':
    sys.exit(main())
