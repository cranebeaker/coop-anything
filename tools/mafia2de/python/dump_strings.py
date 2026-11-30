#!/usr/bin/env python3
"""
Dump printable strings from a binary around a given offset or matching a
pattern, with a hex context.

Used to see what the engine says around its script-loading strings.
"""

import argparse
import re
import sys
from pathlib import Path

STR_RE = re.compile(rb'[\x20-\x7e]{4,}')


def strings(data, lo=0, hi=None):
    hi = len(data) if hi is None else hi
    for m in STR_RE.finditer(data, lo, hi):
        yield m.start(), m.group()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('binary')
    ap.add_argument('--around', type=lambda s: int(s, 0), default=None,
                    help='dump strings within +/- N bytes of this offset')
    ap.add_argument('--window', type=lambda s: int(s, 0), default=0x400)
    ap.add_argument('--grep', default=None, help='only strings matching this regex')
    ap.add_argument('--min-len', type=int, default=4)
    args = ap.parse_args()

    d = Path(args.binary).read_bytes()

    if args.around is not None:
        lo = max(0, args.around - args.window)
        hi = min(len(d), args.around + args.window)
        print(f'--- window {hex(lo)}..{hex(hi)}')
        for off, s in strings(d, lo, hi):
            if len(s) < args.min_len:
                continue
            print(f'  {off:08x}  {s.decode("ascii", "replace")}')
        return

    pat = re.compile(args.grep.encode(), re.IGNORECASE) if args.grep else None
    n = 0
    for off, s in strings(d):
        if len(s) < args.min_len:
            continue
        if pat and not pat.search(s):
            continue
        print(f'  {off:08x}  {s.decode("ascii", "replace")}')
        n += 1
    print(f'--- {n} matches')


if __name__ == '__main__':
    sys.exit(main())
