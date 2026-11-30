#!/usr/bin/env python3
"""
Dump the metadata part of an SDS archive: the header fields, the type
table, the block table and the XML resource index.

This is what tells us how the archive maps resources to blocks, which the
naive "concatenate every zlib stream" approach cannot do.
"""

import argparse
import struct
import sys
from pathlib import Path


def hexdump(d, start, length, label):
    print(f'--- {label} @{hex(start)}')
    for i in range(start, min(start + length, len(d)), 16):
        chunk = d[i:i + 16]
        txt = bytes(c if 32 <= c < 127 else 46 for c in chunk).decode()
        print(f'  {i:08x}  {chunk.hex(" "):<48}  {txt}')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive')
    ap.add_argument('--xml-len', type=int, default=4096)
    args = ap.parse_args()
    d = Path(args.archive).read_bytes()

    print(f'file: {Path(args.archive).name}  size: {len(d)} ({hex(len(d))})')
    print(f'magic: {d[:4]!r}')
    version, = struct.unpack_from('<I', d, 4)
    print(f'version: {version}')
    print(f'platform: {d[8:12]!r}')
    for off in range(0x0c, 0x48, 4):
        v, = struct.unpack_from('<I', d, off)
        print(f'  u32 @{hex(off)}: {v} ({hex(v)})')

    type_table, = struct.unpack_from('<I', d, 0x10)
    block_table, = struct.unpack_from('<I', d, 0x14)
    xml_offset, = struct.unpack_from('<I', d, 0x18)
    print(f'\ntype table @{hex(type_table)}')
    print(f'block table @{hex(block_table)}')
    print(f'xml @{hex(xml_offset)}')

    hexdump(d, block_table, 0x100, 'block table region')

    # XML index
    print(f'\n--- xml index ({len(d) - xml_offset} bytes available)')
    tail = d[xml_offset:]
    print(tail[:args.xml_len].decode('latin-1'))


if __name__ == '__main__':
    sys.exit(main())
