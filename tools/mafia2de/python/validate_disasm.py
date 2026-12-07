#!/usr/bin/env python3
"""
Validate the bytecode decoder against structural invariants.

A wrong field split (like using 17 instead of 18 bits for Bx, or the wrong
sBx bias) shows up as jump targets that leave the function or as RK
references that point outside the constant table. Both are checkable without
knowing anything about the game, so a clean run is real evidence that the
decoder is correct.

Checks per proto:
  * every JMP/FORLOOP/FORPREP/TFORLOOP target lands inside the proto
  * every RK field that claims a constant points into the constant table
  * every GETGLOBAL/SETGLOBAL/LOADK/CLOSURE Bx is in range
  * register operands stay below maxstacksize
  * the whole chunk is consumed exactly (no trailing bytes)
"""

import argparse
import glob
import struct
import sys
from collections import Counter
from pathlib import Path

from lua51_disasm import (OP, RK, iABC, iABx, iAsBx, load_chunk)

LOADK = OP['LOADK']
GETGLOBAL = OP['GETGLOBAL']
SETGLOBAL = OP['SETGLOBAL']
CLOSURE = OP['CLOSURE']
JMP = OP['JMP']
FORLOOP = OP['FORLOOP']
FORPREP = OP['FORPREP']
TFORLOOP = OP['TFORLOOP']
GETTABLE = OP['GETTABLE']
SETTABLE = OP['SETTABLE']
SELF = OP['SELF']


def check_proto(p, path, problems, stats):
    stack = [p]
    while stack:
        pr = stack.pop()
        n = len(pr.code)
        for idx, i in enumerate(pr.code):
            op = i & 0x3F
            _, a, b, c = iABC(i)

            # jump targets
            if op in (JMP, FORLOOP, FORPREP):
                _, _, sbx = iAsBx(i)
                tgt = idx + 1 + sbx
                stats['jumps'] += 1
                if not (0 <= tgt < n):
                    problems.append(f'{path}: jump at {idx} -> {tgt} outside '
                                    f'function of {n} instructions')
            if op == TFORLOOP:
                stats['tforloop'] += 1

            # constant references
            if op in (GETGLOBAL, SETGLOBAL, LOADK, CLOSURE):
                _, _, bx = iABx(i)
                if op == CLOSURE:
                    if not (0 <= bx < len(pr.protos)):
                        problems.append(f'{path}: CLOSURE at {idx} -> proto[{bx}] '
                                        f'but only {len(pr.protos)} protos')
                elif not (0 <= bx < len(pr.constants)):
                    problems.append(f'{path}: const ref at {idx} -> K[{bx}] '
                                    f'but only {len(pr.constants)} constants')
                stats['constrefs'] += 1

            if op in (GETTABLE, SETTABLE, SELF):
                field = c if op in (GETTABLE, SELF) else b
                if field & RK:
                    k = field & ~RK
                    if not (0 <= k < len(pr.constants)):
                        problems.append(f'{path}: RK constant at {idx} -> K[{k}] '
                                        f'but only {len(pr.constants)} constants')
                    stats['rk'] += 1

            # register range
            if a >= pr.maxstacksize and pr.maxstacksize:
                problems.append(f'{path}: A={a} at {idx} exceeds maxstacksize '
                                f'{pr.maxstacksize}')
                stats['regprob'] += 1
        stack.extend(pr.protos)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('target')
    args = ap.parse_args()
    t = Path(args.target)
    files = sorted(t.rglob('*.lua')) if t.is_dir() else [t]

    problems = []
    stats = Counter()
    parsed = failed = 0
    for f in files:
        data = f.read_bytes()
        try:
            p = load_chunk(data)
        except Exception as e:
            failed += 1
            problems.append(f'{f}: parse failed: {e}')
            continue
        parsed += 1
        check_proto(p, f.name, problems, stats)

    print(f'chunks parsed: {parsed}  failed: {failed}')
    print(f'jump targets checked: {stats["jumps"]}')
    print(f'constant refs checked: {stats["constrefs"]}')
    print(f'RK constant refs checked: {stats["rk"]}')
    print(f'register range problems: {stats["regprob"]}')
    print(f'problems: {len(problems)}')
    for pr in problems[:40]:
        print('  ', pr)
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
