#!/usr/bin/env python3
"""
Isolate the desync in M12SeaGiftLife.lua.

Walks the chunk with a byte-accurate tracer that prints the state right
before each field is read, so the first wrong value can be spotted.
"""

import struct
import sys
from pathlib import Path

TARGET = Path(r'C:\coop-anything-main\coop-anything\local\mafia2de\lua_scripts'
              r'\scripts\missions\M12JoeAndHenry\main\M12SeaGiftLife.lua')


def main():
    d = TARGET.read_bytes()
    pos = 12

    def u8(p):
        return d[p]

    def i32(p):
        return struct.unpack_from('<i', d, p)[0]

    def u32(p):
        return struct.unpack_from('<I', d, p)[0]

    def sstr(p):
        n = u32(p)
        if n == 0:
            return None, p + 4
        raw = d[p + 4:p + 4 + n]
        return raw, p + 4 + n

    def load(p, depth):
        pad = '  ' * depth
        src, p = sstr(p)
        print(f'{pad}proto@{p} source={src!r}')
        lined = i32(p); lastlined = i32(p + 4); p += 8
        nups = u8(p); nparams = u8(p + 1); isva = u8(p + 2); maxst = u8(p + 3)
        p += 4
        print(f'{pad}  lines {lined}-{lastlined} nups={nups} params={nparams} '
              f'vararg={isva} stack={maxst}')
        n = i32(p); p += 4
        print(f'{pad}  code count = {n} (at {p - 4})')
        if n < 0 or n > 200000:
            print(f'{pad}  !! bad code count, dump around:')
            dump(p - 16, 64)
            raise SystemExit(1)
        p += 4 * n
        nk = i32(p); p += 4
        print(f'{pad}  const count = {nk}')
        if nk < 0 or nk > 200000:
            print(f'{pad}  !! bad const count, dump around:')
            dump(p - 16, 64)
            raise SystemExit(1)
        for k in range(nk):
            t = u8(p)
            tpos = p
            p += 1
            if t == 0:
                val = 'nil'
            elif t == 1:
                val = bool(u8(p)); p += 1
            elif t == 2:
                val = f'lightuserdata@{tpos} bytes={d[p:p + 8].hex()}'
                p += 8
            elif t == 3:
                val = struct.unpack_from('<f', d, p)[0]; p += 4
            elif t == 4:
                raw, p = sstr(p)
                val = f'str len={len(raw) if raw else 0} {raw[:60]!r}'
            else:
                print(f'{pad}  !! const {k}: unknown type {t} at {tpos}')
                dump(tpos - 24, 64)
                raise SystemExit(1)
            print(f'{pad}    const[{k}] type={t} {val}')
        npr = i32(p); p += 4
        print(f'{pad}  proto count = {npr}')
        if npr < 0 or npr > 200000:
            print(f'{pad}  !! bad proto count')
            dump(p - 16, 64)
            raise SystemExit(1)
        for k in range(npr):
            print(f'{pad}  -- sub proto {k}')
            p = load(p, depth + 1)
        nli = i32(p); p += 4
        print(f'{pad}  lineinfo = {nli}')
        p += 4 * nli
        nlv = i32(p); p += 4
        print(f'{pad}  locvars = {nlv}')
        for _ in range(nlv):
            _, p = sstr(p)
            p += 8
        nup = i32(p); p += 4
        print(f'{pad}  upvalue names = {nup}')
        for _ in range(nup):
            _, p = sstr(p)
        return p

    def dump(p, n):
        for i in range(p, min(p + n, len(d)), 16):
            print(f'      {i:08x}  {d[i:i + 16].hex(" ")}  '
                  f'{bytes(c if 32 <= c < 127 else 46 for c in d[i:i + 16]).decode()}')

    end = load(12, 0)
    print(f'parsed to {end} of {len(d)}')


if __name__ == '__main__':
    sys.exit(main())
