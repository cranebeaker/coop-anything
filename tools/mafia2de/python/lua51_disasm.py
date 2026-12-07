#!/usr/bin/env python3
"""
Disassembler / reader for the Lua bytecode the Mafia II DE mission scripts
are shipped in.

The engine ships precompiled mission logic. The chunks are *not* stock
Lua 5.1 dumps: the engine uses a modified dumper whose header records

    signature  1B 4C 75 61
    version    51
    format     00
    endianness 01
    sizeof(int)         04
    sizeof(size_t)      04   <- 32 bit size_t, unlike stock Lua 5.1 (8)
    sizeof(Instruction) 04
    sizeof(lua_Number)  04   <- single precision floats, unlike stock (8)
    integral flag       00

and whose debug information is stripped (source is NULL, lineinfo and
locvars are empty). Everything else follows lundump.c from Lua 5.1:

    source        (size_t prefixed string, length includes the trailing NUL,
                   0 means NULL)
    linedefined, lastlinedefined (int32)
    nups, numparams, is_vararg, maxstacksize (byte each)
    code[]        (int32 count, then 4 byte instructions)
    constants[]   (int32 count, then type tagged values)
    protos[]      (int32 count, then a Proto each)
    lineinfo[]    (int32 count, then int32 each)
    locvars[]     (int32 count, then string + int32 startpc + int32 endpc)
    upvalue names[] (int32 count, then strings)

Constant tags are the stock ones: 0 nil, 1 boolean, 2 light userdata,
3 number, 4 string. Because this build has no lineinfo the listing shows
the register/constant resolution instead of source lines.

Output is a readable listing with GETGLOBAL/SETGLOBAL resolved to their
names and CALL sites annotated with the callee when it is statically known.
"""

import argparse
import json
import struct
import sys
from pathlib import Path
from typing import Dict, List, Optional, Set, Tuple

# Lua 5.1 opcodes
OPNAMES = [
    'MOVE', 'LOADK', 'LOADBOOL', 'LOADNIL', 'GETUPVAL', 'GETGLOBAL',
    'GETTABLE', 'SETGLOBAL', 'SETUPVAL', 'SETTABLE', 'NEWTABLE', 'SELF',
    'ADD', 'SUB', 'MUL', 'DIV', 'MOD', 'POW', 'UNM', 'NOT', 'LEN', 'CONCAT',
    'JMP', 'EQ', 'LT', 'LE', 'TEST', 'TESTSET', 'CALL', 'TAILCALL', 'RETURN',
    'FORLOOP', 'FORPREP', 'TFORLOOP', 'SETLIST', 'CLOSE', 'CLOSURE', 'VARARG',
]
OP = {n: i for i, n in enumerate(OPNAMES)}

RK = 256  # bit 8 of a constant index selects the constant table

# Header layout of this build.
HDR_SIZE = 12
SIZE_T = 4
NUMBER_SIZE = 4

# Field sizes and offsets, straight from the official Lua 5.1.5 lopcodes.h:
#   SIZE_OP = 6, SIZE_A = 8, SIZE_C = 9, SIZE_B = 9, SIZE_Bx = SIZE_C + SIZE_B
#   POS_OP = 0, POS_A = 6, POS_C = 14, POS_B = 23, POS_Bx = 14
#   MAXARG_Bx = (1 << 18) - 1, MAXARG_sBx = MAXARG_Bx >> 1
SIZE_Bx = 18
MAXARG_Bx = (1 << SIZE_Bx) - 1
MAXARG_sBx = MAXARG_Bx >> 1


class LuaProto:
    def __init__(self):
        self.source: Optional[str] = None
        self.linedefined = 0
        self.lastlinedefined = 0
        self.nups = 0
        self.numparams = 0
        self.is_vararg = 0
        self.maxstacksize = 0
        self.code: List[int] = []
        self.constants: List = []
        self.protos: List['LuaProto'] = []
        self.lineinfo: List[int] = []
        self.locvars: List[Tuple[str, int, int]] = []
        self.upvalue_names: List[str] = []


class Reader:
    def __init__(self, data: bytes):
        self.d = data
        self.p = 0

    def byte(self) -> int:
        v = self.d[self.p]
        self.p += 1
        return v

    def int(self) -> int:
        v, = struct.unpack_from('<i', self.d, self.p)
        self.p += 4
        return v

    def number(self) -> float:
        v, = struct.unpack_from('<f', self.d, self.p)
        self.p += NUMBER_SIZE
        return v

    def size_t(self) -> int:
        v, = struct.unpack_from('<I', self.d, self.p)
        self.p += SIZE_T
        return v

    def string(self) -> Optional[str]:
        """A size_t prefixed string; the length includes the trailing NUL.

        A length of zero means NULL (no bytes follow).
        """
        n = self.size_t()
        if n == 0:
            return None
        raw = self.d[self.p:self.p + n]
        self.p += n
        if raw.endswith(b'\x00'):
            raw = raw[:-1]
        return raw.decode('latin-1', errors='replace')

    def eof(self) -> bool:
        return self.p >= len(self.d)


def load_proto(r: Reader) -> LuaProto:
    p = LuaProto()
    p.source = r.string()
    p.linedefined = r.int()
    p.lastlinedefined = r.int()
    p.nups = r.byte()
    p.numparams = r.byte()
    p.is_vararg = r.byte()
    p.maxstacksize = r.byte()

    n = r.int()
    p.code = list(struct.unpack_from(f'<{n}I', r.d, r.p)) if n else []
    r.p += 4 * n

    n = r.int()
    for _ in range(n):
        t = r.byte()
        if t == 0:          # nil
            p.constants.append(None)
        elif t == 1:        # boolean
            p.constants.append(bool(r.byte()))
        elif t == 2:        # light userdata
            ptr, = struct.unpack_from('<Q', r.d, r.p)
            r.p += 8
            p.constants.append(f'<lightuserdata 0x{ptr:x}>')
        elif t == 3:        # number
            p.constants.append(r.number())
        elif t == 4:        # string
            p.constants.append(r.string())
        else:
            raise ValueError(f'unknown constant type {t} at {r.p}')

    n = r.int()
    for _ in range(n):
        p.protos.append(load_proto(r))

    n = r.int()
    if n:
        p.lineinfo = list(struct.unpack_from(f'<{n}i', r.d, r.p))
        r.p += 4 * n
    else:
        p.lineinfo = []

    n = r.int()
    for _ in range(n):
        name = r.string()
        startpc = r.int()
        endpc = r.int()
        p.locvars.append((name, startpc, endpc))

    n = r.int()
    for _ in range(n):
        p.upvalue_names.append(r.string())
    return p


def load_chunk(data: bytes) -> LuaProto:
    if data[:4] != b'\x1bLua':
        raise ValueError('not a Lua chunk')
    version = data[4]
    if version != 0x51:
        raise ValueError(f'unsupported Lua version byte 0x{version:02x} (expected 0x51)')
    if data[5] != 0:
        raise ValueError(f'unsupported chunk format {data[5]}')
    # sanity check the size fields this build advertises
    if data[8] != SIZE_T or data[10] != NUMBER_SIZE:
        raise ValueError(f'unexpected header sizes: size_t={data[8]} number={data[10]}')
    r = Reader(data[HDR_SIZE:])
    return load_proto(r)


def iABC(i: int) -> Tuple[int, int, int, int]:
    op = i & 0x3F
    a = (i >> 6) & 0xFF
    c = (i >> 14) & 0x1FF
    b = (i >> 23) & 0x1FF
    return op, a, b, c


def iABx(i: int) -> Tuple[int, int, int]:
    """iABx: opcode (6 bits), A (8 bits), Bx (18 bits)."""
    op = i & 0x3F
    a = (i >> 6) & 0xFF
    bx = (i >> 14) & 0x3FFFF
    return op, a, bx


def iAsBx(i: int) -> Tuple[int, int, int]:
    """iAsBx: opcode (6 bits), A (8 bits), sBx (signed 18 bit offset).

    GETARG_sBx(i) == GETARG_Bx(i) - MAXARG_sBx, with MAXARG_sBx == 131071.
    """
    op = i & 0x3F
    a = (i >> 6) & 0xFF
    sbx = ((i >> 14) & 0x3FFFF) - MAXARG_sBx
    return op, a, sbx


def const_of(p: LuaProto, idx: int):
    """Resolve an RK encoded field (BITRK set -> constant, else register)."""
    if idx & RK:
        return p.constants[idx & ~RK]
    return f'R[{idx}]'


def show(v) -> str:
    """Format an RK value: strings get quotes, registers stay bare."""
    if isinstance(v, str) and v.startswith('R[') and v.endswith(']'):
        return v
    return repr(v)


def const_idx(p: LuaProto, idx: int):
    """Resolve a plain constant index (GETGLOBAL, SETGLOBAL, LOADK).

    Those opcodes use the full Bx field, so there is no RK bit here.
    """
    if 0 <= idx < len(p.constants):
        return p.constants[idx]
    return f'K[{idx}]'


def describe(p: LuaProto) -> str:
    return const_of(p, 0) if False else ''


def disasm(p: LuaProto, out: List[str], indent: int = 0):
    pad = '  ' * indent
    out.append(f"{pad}-- function lines {p.linedefined}-{p.lastlinedefined} "
               f"params={p.numparams} vararg={p.is_vararg} stack={p.maxstacksize}")
    strings = [c for c in p.constants if isinstance(c, str)]
    if strings:
        out.append(f"{pad}-- string constants: " + ', '.join(repr(s) for s in strings[:60]))
    for idx, i in enumerate(p.code):
        op, a, b, c = iABC(i)
        name = OPNAMES[op] if op < len(OPNAMES) else f'OP{op}'
        extra = ''
        if name == 'GETGLOBAL':
            _, _, bx = iABx(i)
            extra = f'  ; R{a} = _G[{const_idx(p, bx)!r}]'
        elif name == 'SETGLOBAL':
            _, _, bx = iABx(i)
            extra = f'  ; _G[{const_idx(p, bx)!r}] = R{a}'
        elif name == 'LOADK':
            _, _, bx = iABx(i)
            extra = f'  ; R{a} = {const_idx(p, bx)!r}'
        elif name == 'GETTABLE':
            extra = f'  ; R{a} = R{b}[{show(const_of(p, c))}]'
        elif name == 'SETTABLE':
            # R(A)[RK(B)] := RK(C)  -- the value is RK encoded too.
            extra = f'  ; R{a}[{show(const_of(p, b))}] = {show(const_of(p, c))}'
        elif name == 'GETUPVAL':
            extra = f'  ; R{a} = upval[{b}]'
        elif name == 'SETUPVAL':
            extra = f'  ; upval[{b}] = R{a}'
        elif name == 'SELF':
            # R(A+1) := R(B); R(A) := R(B)[RK(C)]
            extra = f'  ; R{a} = R{b}[{show(const_of(p, c))}], R{a + 1} = R{b}'
        elif name == 'CALL':
            # R(A)(R(A+1), ..., R(A+B-1)); B == 0 means "up to top"
            nargs = f'{b - 1}' if b else 'var'
            nres = f'{c - 1}' if c else 'multret'
            extra = f'  ; R{a}({nargs} args) -> {nres} results'
        elif name == 'TAILCALL':
            nargs = f'{b - 1}' if b else 'var'
            extra = f'  ; R{a}({nargs} args) tailcall'
        elif name == 'RETURN':
            nres = f'{b - 1}' if b else 'var'
            extra = f'  ; return R{a}..{nres}'
        elif name == 'CLOSURE':
            _, _, bx = iABx(i)
            extra = f'  ; R{a} = closure(proto[{bx}])'
        elif name == 'JMP':
            _, _, sbx = iAsBx(i)
            extra = f'  ; -> {idx + 1 + sbx}'
        elif name in ('FORLOOP', 'FORPREP'):
            _, _, sbx = iAsBx(i)
            extra = f'  ; -> {idx + 1 + sbx}'
        elif name == 'NEWTABLE':
            extra = f'  ; {{}} array={b} hash={c}'
        elif name == 'LOADNIL':
            extra = f'  ; R{a}..R{b} = nil'
        elif name == 'CONCAT':
            extra = f'  ; R{a} = R{b} .. R{c}'
        elif name in ('ADD', 'SUB', 'MUL', 'DIV', 'MOD', 'POW'):
            sym = {'ADD': '+', 'SUB': '-', 'MUL': '*',
                   'DIV': '/', 'MOD': '%', 'POW': '^'}[name]
            extra = f'  ; R{a} = {show(const_of(p, b))} {sym} {show(const_of(p, c))}'
        elif name == 'UNM':
            extra = f'  ; R{a} = -R{b}'
        elif name == 'NOT':
            extra = f'  ; R{a} = not R{b}'
        elif name == 'LEN':
            extra = f'  ; R{a} = #R{b}'
        elif name == 'EQ':
            extra = f'  ; if R{a} == R{b} then pc++'
        elif name == 'LT':
            extra = f'  ; if R{a} < R{b} then pc++'
        elif name == 'LE':
            extra = f'  ; if R{a} <= R{b} then pc++'
        elif name == 'TEST':
            extra = f'  ; if not (R{a} <=> {c}) then pc++'
        elif name == 'TESTSET':
            extra = f'  ; if (R{b} <=> {c}) then R{a} = R{b} else pc++'
        elif name == 'SETLIST':
            extra = f'  ; R{a}[{(c - 1) * 50 + 1}..] = R{a + 1}..R{a + b}'
        elif name == 'TFORLOOP':
            extra = f'  ; R{a + 3}.. = R{a}(R{a + 1}, R{a + 2})'
        elif name == 'VARARG':
            extra = f'  ; R{a}..R{a + b - 1} = ...'
        elif name == 'MOVE':
            extra = f'  ; R{a} = R{b}'
        elif name == 'CLOSE':
            extra = f'  ; close upvalues >= R{a}'
        out.append(f"{pad}{idx:4d} {name:10} {a} {b} {c}{extra}")

    for idx, sub in enumerate(p.protos):
        out.append(f'{pad}-- proto[{idx}]')
        disasm(sub, out, indent + 1)


def collect_api(p: LuaProto, acc: Set[str]) -> None:
    """Collect every global name referenced by the chunk."""
    for i in p.code:
        op = i & 0x3F
        name = OPNAMES[op] if op < len(OPNAMES) else ''
        if name in ('GETGLOBAL', 'SETGLOBAL'):
            _, _, bx = iABx(i)
            v = const_idx(p, bx)
            if isinstance(v, str):
                acc.add(v)
        elif name == 'GETTABLE':
            _, _, _, c = iABC(i)
            v = const_of(p, c)
            if isinstance(v, str):
                acc.add(v)
    for sub in p.protos:
        collect_api(sub, acc)


def main():
    ap = argparse.ArgumentParser(description='Read the Mafia II DE Lua bytecode')
    ap.add_argument('target', help='.lua chunk or directory of chunks')
    ap.add_argument('--api-only', action='store_true')
    ap.add_argument('--out', help='write the listing here')
    ap.add_argument('--api-out', help='json list of referenced globals')
    args = ap.parse_args()

    target = Path(args.target)
    files = sorted(target.rglob('*.lua')) if target.is_dir() else [target]

    api: Set[str] = set()
    listings = []
    failed = 0
    for f in files:
        try:
            proto = load_chunk(f.read_bytes())
        except Exception as e:
            failed += 1
            print(f'{f}: {e}', file=sys.stderr)
            continue
        collect_api(proto, api)
        if not args.api_only:
            out: List[str] = []
            disasm(proto, out)
            listings.append((f, '\n'.join(out)))

    if args.api_only:
        for a in sorted(api):
            print(a)
    else:
        text = '\n\n'.join(f'===== {f} =====\n{t}' for f, t in listings)
        if args.out:
            Path(args.out).write_text(text, encoding='utf-8')
            print(f'listing: {args.out} ({len(listings)} chunks)')
        else:
            print(text)

    if args.api_out:
        with open(args.api_out, 'w', encoding='utf-8') as fh:
            json.dump(sorted(api), fh, indent=2)
        print(f'api: {args.api_out} ({len(api)} names)')

    if failed:
        print(f'failed: {failed} chunk(s)', file=sys.stderr)


if __name__ == '__main__':
    main()
