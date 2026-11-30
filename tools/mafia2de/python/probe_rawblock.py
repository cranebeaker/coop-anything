#!/usr/bin/env python3
"""
Analyse the payload of a non-zlib SDS block.

Usage:
  probe_rawblock.py <archive> <offset> [--size N]

Prints byte statistics, printable runs, and tries a pure-python LZ4 block
decoder plus zlib in every plausible configuration.
"""

import argparse
import bz2
import lzma
import re
import struct
import sys
import zlib
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from probe_lz4 import lz4_block_decompress  # noqa: E402


def stats(name, data):
    if not data:
        print(f'  {name}: empty')
        return
    hist = Counter(data)
    printable = sum(1 for x in data if 32 <= x < 127)
    print(f'  {name}: {len(data)} bytes, printable {printable/len(data):.1%}, '
          f'top bytes: {hist.most_common(6)}')
    runs = re.findall(rb'[ -~]{8,}', data)
    if runs:
        print(f'    longest printable runs: '
              f'{[r[:48].decode("ascii", "replace") for r in sorted(runs, key=len, reverse=True)[:5]]}')
    else:
        print('    no printable runs >= 8')


def try_decoders(data):
    results = []

    for wbits in (15, -15, 31, 47):
        try:
            o = zlib.decompressobj(wbits)
            r = o.decompress(data)
            if o.eof:
                results.append((f'zlib(wbits={wbits})', r))
        except Exception:
            pass
    try:
        results.append(('bz2', bz2.decompress(data)))
    except Exception:
        pass
    try:
        results.append(('lzma/xz', lzma.decompress(data)))
    except Exception:
        pass
    try:
        f = lzma.LZMADecompressor(format=lzma.FORMAT_ALONE)
        results.append(('lzma-alone', f.decompress(data)))
    except Exception:
        pass
    for off in range(0, 8):
        try:
            results.append((f'lz4block+{off}', lz4_block_decompress(data[off:])))
        except Exception:
            pass
    return results


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive')
    ap.add_argument('offset', type=lambda s: int(s, 0))
    ap.add_argument('--size', type=lambda s: int(s, 0), default=None)
    args = ap.parse_args()
    d = Path(args.archive).read_bytes()

    payload = d[args.offset:]
    if args.size:
        payload = payload[:args.size]

    print(f'region @{hex(args.offset)} ({len(payload)} bytes)')
    stats('as-is', payload)
    print(f'  first 32: {payload[:32].hex(" ")}')

    # try the payload with a few leading/trailing offsets
    for extra in (0, 4, 5, 8, 12):
        cand = payload[extra:]
        print(f'-- skipping {extra} bytes')
        for name, out in try_decoders(cand):
            print(f'  {name} -> {len(out)} bytes')
            stats(name, out[:4096])

    # does it contain a Lua chunk header anywhere?
    for m in re.finditer(rb'\x1bLua', payload):
        print(f'  \\x1bLua at +{m.start()}')

    # leading u32 values
    for i in range(0, 16, 4):
        print(f'  u32 at +{i}: {struct.unpack_from("<I", payload, i)[0]}')


if __name__ == '__main__':
    sys.exit(main())
