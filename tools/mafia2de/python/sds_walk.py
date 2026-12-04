#!/usr/bin/env python3
"""
Walk the block structure of an SDS archive deterministically.

The naive "scan for a zlib magic byte" approach used by extract_lua.py
misses blocks whose payload is not zlib: the scanner jumps from one zlib
stream to the next and silently drops everything in between, which shifts
every offset after the hole and corrupts the chunks that span it.

This script walks the archive using the block header instead:

    offset  size  meaning
    +0      u32   header size minus 5 (block size - 5)
    +4      18b   block flags (constant for zlib blocks)
    +22     u32   compressed payload size
    +26     11b   zero padding
    +37     ...   payload

and reports every block, whether the payload is zlib or something else.
"""

import argparse
import struct
import sys
import zlib
from pathlib import Path

HDR = 37
ZLIB_FLAGS = bytes.fromhex('0100400000200000000040010001000f08')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive')
    ap.add_argument('--verbose', action='store_true')
    args = ap.parse_args()
    d = Path(args.archive).read_bytes()

    xml_offset, = struct.unpack_from('<I', d, 0x18)
    print(f'{Path(args.archive).name}: {len(d)} bytes, xml at {hex(xml_offset)}')

    pos = 0x17b
    blocks = 0
    kinds = {}
    while pos + HDR <= xml_offset:
        hdr = d[pos:pos + HDR]
        raw_len, = struct.unpack_from('<I', hdr, 0)
        comp_size, = struct.unpack_from('<I', hdr, 22)
        flags = hdr[4:22]
        payload = d[pos + HDR:pos + HDR + comp_size]
        kind = 'zlib' if payload[:2] == b'\x78\xda' or payload[:1] == b'\x78' else 'other'
        out = None
        if kind == 'zlib':
            try:
                out = zlib.decompress(payload)
                kind = 'zlib'
            except Exception as e:
                kind = f'zlib-fail({e})'
        else:
            out = payload
        kinds[kind] = kinds.get(kind, 0) + 1
        if args.verbose or kind != 'zlib':
            print(f'  block {blocks:5d} @{hex(pos)} raw_len={raw_len} '
                  f'comp={comp_size} flags={flags.hex()} -> {kind} '
                  f'({len(out) if out is not None else 0} bytes)')
            if kind != 'zlib':
                print(f'      head: {payload[:32].hex(" ")}')
        blocks += 1
        nxt = pos + HDR + comp_size
        if nxt <= pos:
            print('  !! no forward progress, stopping')
            break
        pos = nxt

    print(f'blocks: {blocks}  kinds: {kinds}')
    print(f'walk ended at {hex(pos)} (xml at {hex(xml_offset)})')


if __name__ == '__main__':
    sys.exit(main())
