#!/usr/bin/env python3
"""
Build a map of the engine's Lua API surface from the shipped mission scripts.

The scripts tell us which globals the engine provides: a name that is only
ever READ (GETGLOBAL) but never written (SETGLOBAL) has to come from the
engine, because nothing in the script set defines it.

For every such name we report:
  * how many chunks and how many call sites reference it
  * the scripts that use it
  * the table it is reached through (the GETTABLE key that follows it)

The result is the list of engine entry points a co-op mod can call.
"""

import argparse
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lua51_disasm import (  # noqa: E402
    OPNAMES, const_idx, const_of, iABC, iABx, load_chunk,
)


def scan(proto, reads, writes, tables, member_calls):
    """Walk one proto, recording global reads/writes and table accesses."""
    code = proto.code
    for n, i in enumerate(code):
        op = i & 0x3F
        name = OPNAMES[op] if op < len(OPNAMES) else ''
        if name == 'GETGLOBAL':
            _, _, bx = iABx(i)
            v = const_idx(proto, bx)
            if isinstance(v, str):
                reads[v] += 1
                # what is fetched from it right after?
                for j in range(n + 1, min(n + 6, len(code))):
                    op2 = code[j] & 0x3F
                    name2 = OPNAMES[op2] if op2 < len(OPNAMES) else ''
                    if name2 in ('GETTABLE', 'SELF'):
                        _, _, _, c = iABC(code[j])
                        key = const_of(proto, c)
                        if isinstance(key, str):
                            tables[key] += 1
                            member_calls[v].add(key)
                        break
                    if name2 in ('GETGLOBAL', 'CALL', 'SETGLOBAL'):
                        break
        elif name == 'SETGLOBAL':
            _, _, bx = iABx(i)
            v = const_idx(proto, bx)
            if isinstance(v, str):
                writes[v] += 1
        elif name in ('GETTABLE', 'SELF'):
            _, _, _, c = iABC(i)
            key = const_of(proto, c)
            if isinstance(key, str):
                tables[key] += 1
    for sub in proto.protos:
        scan(sub, reads, writes, tables, member_calls)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('target', help='directory of .lua chunks')
    ap.add_argument('--out', default='lua_api_map.json')
    ap.add_argument('--min-chunks', type=int, default=1)
    args = ap.parse_args()

    files = sorted(Path(args.target).rglob('*.lua'))
    reads = Counter()
    writes = Counter()
    tables = Counter()
    member_calls = defaultdict(set)
    per_chunk = defaultdict(set)
    failed = []

    for f in files:
        try:
            proto = load_chunk(f.read_bytes())
        except Exception as e:
            failed.append({'file': str(f), 'error': str(e)})
            continue
        r, w = Counter(), Counter()
        scan(proto, r, w, tables, member_calls)
        reads.update(r)
        writes.update(w)
        for k in r:
            per_chunk[k].add(str(f))

    read_only = sorted(k for k in reads
                       if writes[k] == 0 and len(per_chunk[k]) >= args.min_chunks)
    read_write = sorted(k for k in reads if writes[k] > 0)

    out = {
        'chunks_scanned': len(files) - len(failed),
        'failed': failed,
        'read_only_globals': {
            k: {
                'reads': reads[k],
                'chunks': len(per_chunk[k]),
                'members': sorted(member_calls.get(k, ())),
            } for k in read_only
        },
        'read_write_globals': {
            k: {'reads': reads[k], 'writes': writes[k],
                'chunks': len(per_chunk[k])}
            for k in read_write
        },
        'table_keys': {k: tables[k] for k in sorted(tables)},
    }
    Path(args.out).write_text(json.dumps(out, indent=2, ensure_ascii=False),
                              encoding='utf-8')
    print(f'chunks: {len(files) - len(failed)}  failed: {len(failed)}')
    print(f'read-only globals (engine-provided): {len(read_only)}')
    print(f'read-write globals (script-defined): {len(read_write)}')
    print(f'distinct table keys: {len(tables)}')
    print(f'out: {args.out}')


if __name__ == '__main__':
    sys.exit(main())
