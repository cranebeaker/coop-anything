#!/usr/bin/env python3
"""
Identify the non-zlib blocks inside an SDS archive.

extract_lua.py scans for zlib magic bytes and concatenates whatever it
decompresses. Archives contain a few blocks whose payload is not zlib;
those get skipped, which shifts every offset after them and corrupts the
chunks that span the hole. This probe takes one such region and tries to
say what it actually is.
"""

import argparse
import bz2
import lzma
import struct
import sys
import zlib
from pathlib import Path


def ascii_ratio(b: bytes) -> float:
    if not b:
        return 0.0
    return sum(1 for x in b if 32 <= x < 127) / len(b)


def try_all(name: str, data: bytes):
    out = []

    for wbits in (15, -15, 31, 47):
        try:
            d = zlib.decompressobj(wbits)
            r = d.decompress(data)
            if d.eof:
                out.append((f'zlib(wbits={wbits})', len(r)))
        except Exception:
            pass
    try:
        out.append(('bz2', len(bz2.decompress(data))))
    except Exception:
        pass
    try:
        out.append(('lzma/xz', len(lzma.decompress(data))))
    except Exception:
        pass
    for w in (-1,):
        try:
            f = lzma.LZMADecompressor(format=lzma.FORMAT_ALONE)
            r = f.decompress(data)
            out.append((f'lzma-alone(w={w})', len(r)))
        except Exception:
            pass
    try:
        import lz4.frame
        out.append(('lz4', len(lz4.frame.decompress(data))))
    except Exception:
        pass
    try:
        import zstandard
        out.append(('zstd', len(zstandard.ZstdDecompressor().decompress(data))))
    except Exception:
        pass
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive')
    ap.add_argument('--start', type=lambda s: int(s, 0), required=True)
    ap.add_argument('--end', type=lambda s: int(s, 0), required=True)
    args = ap.parse_args()
    d = Path(args.archive).read_bytes()
    region = d[args.start:args.end]

    print(f'region {hex(args.start)}..{hex(args.end)} = {len(region)} bytes')
    print(f'ascii ratio: {ascii_ratio(region):.2%}')
    print(f'first 64: {region[:64].hex(" ")}')
    print(f'last  64: {region[-64:].hex(" ")}')

    # try the whole region and every plausible payload offset
    for off in range(0, 64):
        for name, n in try_all(f'+{off}', region[off:]):
            print(f'  offset +{off}: {name} -> {n} bytes')

    # any embedded zlib inside?
    for i in range(len(region) - 2):
        if region[i] == 0x78 and region[i + 1] in (0x01, 0x5e, 0x9c, 0xda):
            try:
                o = zlib.decompressobj()
                r = o.decompress(region[i:])
                if o.eof:
                    print(f'  embedded zlib at +{i} -> {len(r)} bytes')
            except Exception:
                pass


if __name__ == '__main__':
    sys.exit(main())
