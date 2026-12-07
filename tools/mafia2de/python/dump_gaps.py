#!/usr/bin/env python3
"""
Map the gaps between zlib streams inside an SDS archive.

Scans for every zlib stream, records exact start/end (zlib tells us where it
stopped), then prints the raw bytes of every gap so its structure can be
identified by hand.
"""

import argparse
import struct
import sys
import zlib
from pathlib import Path


def hexdump(d: bytes, start: int, length: int, label: str):
    print(f'--- {label} @{hex(start)} ({length} bytes)')
    for i in range(start, min(start + length, len(d)), 16):
        chunk = d[i:i + 16]
        txt = bytes(c if 32 <= c < 127 else 46 for c in chunk).decode()
        print(f'  {i:08x}  {chunk.hex(" "):<48}  {txt}')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive')
    ap.add_argument('--max-gaps', type=int, default=100)
    ap.add_argument('--dump-len', type=int, default=96)
    args = ap.parse_args()
    d = Path(args.archive).read_bytes()

    xml_offset, = struct.unpack_from('<I', d, 0x18)
    print(f'{Path(args.archive).name}: {len(d)} bytes, xml at {hex(xml_offset)}')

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

    print(f'zlib streams: {len(streams)}')

    gaps = []
    for k in range(len(streams) - 1):
        s, e, n = streams[k]
        ns = streams[k + 1][0]
        gaps.append((e, ns - e, k, n))
    if streams:
        gaps.append((streams[0][0], streams[0][0], -1, 0))

    from collections import Counter
    hist = Counter(g[1] for g in gaps if g[0] != g[1])
    print('gap size histogram:', sorted(hist.items()))

    # decompressed sizes
    sz = Counter(s[2] for s in streams)
    print('decompressed size histogram:', sz.most_common(10))

    shown = 0
    for (gstart, glen, k, prevn) in gaps:
        if glen == 0 or glen == 37:
            continue
        if shown >= args.max_gaps:
            break
        shown += 1
        hexdump(d, gstart, args.dump_len, f'gap after stream {k} (decompressed {prevn})')
        # also the tail of the previous stream and the head of the next one
        hexdump(d, streams[k][1] - 48, 48, f'  tail of stream {k}')

    # what is right before the first stream?
    hexdump(d, 0, 0x200, 'file head')


if __name__ == '__main__':
    sys.exit(main())
