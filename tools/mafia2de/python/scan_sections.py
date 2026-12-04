#!/usr/bin/env python3
"""
Scan an SDS archive for section markers and per-block layout.

Checks whether the block stream is one continuous sequence (header+payload
repeated) and where the non-zlib "stored" blocks sit, so we can tell if the
archive stores several resources interleaved or one flat byte stream.
"""

import argparse
import struct
import sys
from collections import Counter
from pathlib import Path


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive')
    args = ap.parse_args()
    d = Path(args.archive).read_bytes()

    for marker in (b'SDS\x00', b'UEzl', b'<?xml'):
        offs = []
        i = d.find(marker)
        while i != -1 and len(offs) < 20:
            offs.append(hex(i))
            i = d.find(marker, i + 1)
        total = d.count(marker)
        print(f'{marker!r}: {total} occurrences, first: {offs}')

    xml_offset, = struct.unpack_from('<I', d, 0x18)
    print(f'xml offset from header: {hex(xml_offset)}')

    # Walk the block stream using the derived layout:
    #   zlib block: [u32 A][17-byte CONST][u32 comp][12 zeros][payload]
    #   stored    : [u32 size][u8 codec=0][payload]
    pos = 0x17b
    kinds = Counter()
    stored = []
    n = 0
    while pos + 5 <= xml_offset and n < 20000:
        a, = struct.unpack_from('<I', d, pos)
        codec = d[pos + 4]
        if codec == 1:
            comp, = struct.unpack_from('<I', d, pos + 33)
            payload_off = pos + 37
            payload = d[payload_off:payload_off + comp]
            if payload[:2] not in (b'\x78\x01', b'\x78\x5e', b'\x78\x9c', b'\x78\xda'):
                print(f'  !! block {n} @{hex(pos)} codec=1 but no zlib magic')
                break
            kinds['zlib'] += 1
            pos = payload_off + comp
        elif codec == 0:
            kinds['stored'] += 1
            stored.append((n, pos, a))
            pos = pos + 5 + a
        else:
            print(f'  !! block {n} @{hex(pos)} unknown codec {codec} '
                  f'(A={a}) next bytes: {d[pos:pos+24].hex(" ")}')
            break
        n += 1

    print(f'blocks walked: {n} kinds: {dict(kinds)}')
    print(f'walk ended at {hex(pos)}, xml at {hex(xml_offset)}')
    for (bn, bp, sz) in stored:
        print(f'  stored block #{bn} @{hex(bp)} size={sz} '
              f'head={d[bp+5:bp+5+16].hex(" ")}')


if __name__ == '__main__':
    sys.exit(main())
