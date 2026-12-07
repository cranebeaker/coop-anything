#!/usr/bin/env python3
"""
Look for evidence of how the Mafia II DE executable loads Lua chunks.

The retail 64 bit executable links Lua 5.1.2 statically (the usual Lua
copyright banner and the stock lundump error strings are present), but the
symbol table is stripped. This script reports:

  * every ASCII/UTF-16 string that looks like a script or archive path
  * the positions of the stock Lua lundump/lparser error strings
  * the position of the Lua 5.1 opcode name table (if present)

so that the loader can be located by cross referencing later.
"""

import os
import re
import sys
from pathlib import Path

ASCII_RE = re.compile(rb'[\x20-\x7e]{5,160}')
UTF16_RE = re.compile(rb'(?:[\x20-\x7e]\x00){5,80}')

LUA_STRINGS = [
    b'bad header', b'bad format', b'bad version', b'bad code',
    b'Lua 5.1.2 Copyright', b'Lua 5.1', b'_VERSION',
    b'truncated precompiled chunk', b'not a binary chunk',
    b'chunk has too many', b'bad argument to', b'unexpected symbol',
]

OPNAMES = [
    b'MOVE', b'LOADK', b'LOADBOOL', b'LOADNIL', b'GETUPVAL', b'GETGLOBAL',
    b'GETTABLE', b'SETGLOBAL', b'SETUPVAL', b'SETTABLE', b'NEWTABLE', b'SELF',
    b'ADD', b'SUB', b'MUL', b'DIV', b'MOD', b'POW', b'UNM', b'NOT', b'LEN',
    b'CONCAT', b'JMP', b'EQ', b'LT', b'LE', b'TEST', b'TESTSET', b'CALL',
    b'TAILCALL', b'RETURN', b'FORLOOP', b'FORPREP', b'TFORLOOP', b'SETLIST',
    b'CLOSE', b'CLOSURE', b'VARARG',
]


def path_like(t: str) -> bool:
    low = t.lower()
    if not any(k in low for k in ('sds', 'lua', 'script')):
        return False
    if '\\' in t or '/' in t:
        return True
    return low.endswith(('.sds', '.lua'))


def main():
    default_exe = (Path(os.environ.get('MAFIA2DE_TEST_COPY', r'D:\Mafia2DE_test'))
                   / 'pc' / 'Mafia II Definitive Edition.exe')
    target = Path(sys.argv[1] if len(sys.argv) > 1 else default_exe)
    data = target.read_bytes()
    print(f'{target.name}: {len(data)} bytes')

    print('\n== Lua VM strings ==')
    for s in LUA_STRINGS:
        idx = data.find(s)
        print(f'  {s.decode():<32} {hex(idx) if idx >= 0 else "-"}')

    print('\n== opcode name table ==')
    # stock Lua keeps a const char* luaP_opnames[]; look for the strings
    # close together, which is where the dumper/VM keeps them.
    first = data.find(b'MOVE\x00LOADK')
    print(f'  MOVE\\0LOADK at {hex(first) if first >= 0 else "-"}')
    if first >= 0:
        for i, name in enumerate(OPNAMES):
            if first + 1 and data[first + i * 8:first + i * 8 + len(name)] == name:
                pass
        # print the raw window
        for off in range(first, first + 8 * len(OPNAMES), 16):
            chunk = data[off:off + 16]
            print('   ', hex(off), chunk)

    print('\n== path-like strings ==')
    seen = set()
    for m in ASCII_RE.finditer(data):
        t = m.group().decode('ascii', errors='replace')
        if path_like(t) and t not in seen:
            seen.add(t)
            print(f'  {hex(m.start())} {t!r}')
    for m in UTF16_RE.finditer(data):
        t = m.group().decode('utf-16-le', errors='replace')
        if path_like(t) and t not in seen:
            seen.add(t)
            print(f'  {hex(m.start())} (utf16) {t!r}')


if __name__ == '__main__':
    main()
