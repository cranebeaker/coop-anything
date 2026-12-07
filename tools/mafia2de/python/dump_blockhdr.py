#!/usr/bin/env python3
"""
Print the bytes that precede every zlib stream in an SDS archive.

The archive interleaves two kinds of block, so the raw bytes before each
zlib payload show what the reader has to recognise.
"""

import argparse
import struct
import sys
import zlib
from pathlib import Path

CONST = bytes.fromhex('0100400000200000000040010001000f08')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive')
    ap.add_argument('--count', type=int, default=20)
    args = ap.parse_args()
    d = Path(args.archive).read_bytes()

    streams = []
    i = 0
    while i < len(d) - 1:
        if d[i] == 0x78 and d[i + 1] in (0x01, 0x5e, 0x9c, 0xda):
            try:
                o = zlib.decompressobj()
                out = o.decompress(d[i:])
                if o.eof and len(out) >= 16:
                    end = len(d) - len(o.unused_data)
                    streams.append((i, end, len(out)))
                    i = end
                    continue
            except Exception:
                pass
        i += 1

    print(f'{len(streams)} zlib streams')
    for k, (s, e, n) in enumerate(streams[:args.count]):
        pre = d[max(0, s - 40):s]
        mark = 'CONST' if CONST in pre else '-----'
        print(f'#{k} start={hex(s)} end={hex(e)} out={n} {mark}')
        print(f'   pre40: {pre.hex(" ")}')
        u32s = struct.unpack_from('<10I', d, s - 40)
        print(f'   u32s : {" ".join(hex(x) for x in u32s)}')

    # any block whose pre-40 lacks the CONST?
    print('\n--- streams whose preceding 37 bytes do NOT contain the CONST pattern')
    shown = 0
    for k, (s, e, n) in enumerate(streams):
        pre = d[s - 37:s]
        if CONST not in pre:
            shown += 1
            if shown <= 12:
                print(f'  #{k} @{hex(s)} pre37: {pre.hex(" ")}')
    print(f'  total: {shown}')


if __name__ == '__main__':
    sys.exit(main())
