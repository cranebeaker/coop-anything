#!/usr/bin/env python3
"""
Try to decode an unknown SDS block payload.

Pure-python LZ4 block decoder (no package needed) plus a few offsets,
used to identify the non-zlib blocks inside Mafia II DE SDS archives.
"""

import argparse
import struct
import sys
from pathlib import Path


def lz4_block_decompress(src: bytes, max_out: int = 1 << 22) -> bytes:
    """Decode an LZ4 block (raw, no frame header)."""
    out = bytearray()
    i = 0
    n = len(src)
    while i < n:
        token = src[i]
        i += 1
        lit = token >> 4
        if lit == 15:
            while True:
                if i >= n:
                    raise ValueError('truncated literal length')
                b = src[i]
                i += 1
                lit += b
                if b != 255:
                    break
        if i + lit > n:
            raise ValueError('literal overruns input')
        out += src[i:i + lit]
        i += lit
        if i >= n:
            break
        if i + 2 > n:
            raise ValueError('truncated offset')
        off = src[i] | (src[i + 1] << 8)
        i += 2
        if off == 0:
            raise ValueError('zero offset')
        match = token & 0x0F
        if match == 15:
            while True:
                if i >= n:
                    raise ValueError('truncated match length')
                b = src[i]
                i += 1
                match += b
                if b != 255:
                    break
        match += 4
        if off > len(out):
            raise ValueError(f'offset {off} beyond output {len(out)}')
        start = len(out) - off
        for k in range(match):
            out.append(out[start + k])
        if len(out) > max_out:
            raise ValueError('output too large')
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive')
    ap.add_argument('--start', type=lambda s: int(s, 0), required=True)
    ap.add_argument('--size', type=lambda s: int(s, 0), default=None)
    args = ap.parse_args()
    d = Path(args.archive).read_bytes()
    region = d[args.start:args.end] if args.end else d[args.start:]
    if args.size:
        region = region[:args.size]

    for off in range(0, 64):
        try:
            r = lz4_block_decompress(region[off:])
            print(f'lz4 block at +{off}: OK, {len(r)} bytes')
            print('  head:', r[:48].hex(' '))
            print('  ascii:', sum(1 for x in r[:256] if 32 <= x < 127) / 256)
            break
        except Exception as e:
            pass
    else:
        print('no lz4 block decode worked')

    # also try snappy-style: length prefix + literal copy
    for off in range(0, 8):
        try:
            ln, = struct.unpack_from('<I', region, off)
            print(f'  u32 at +{off} = {ln}')
        except Exception:
            pass


if __name__ == '__main__':
    sys.exit(main())
