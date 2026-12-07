#!/usr/bin/env python3
"""
Resolve full dotted access paths used by the shipped Lua scripts.

A tiny register-level dataflow: we track which dotted path each register
currently holds, so `game.quests.QuestSetActive` is recovered as a single
path instead of a bag of unrelated string constants.

The result is the effective call surface of the engine: every path whose
root global is never written by the scripts must be provided by the engine
itself, which makes this the reference list for a co-op mod.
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


def scan(proto, paths, calls, cur=None):
    """Track dotted paths per register for one proto."""
    if cur is None:
        cur = {}
    code = proto.code
    for n, i in enumerate(code):
        op = i & 0x3F
        name = OPNAMES[op] if op < len(OPNAMES) else ''
        if name == 'GETGLOBAL':
            _, a, bx = iABx(i)
            v = const_idx(proto, bx)
            if isinstance(v, str):
                cur[a] = v
                paths[v] += 1
            else:
                cur.pop(a, None)
        elif name == 'SETGLOBAL':
            _, _, bx = iABx(i)
            v = const_idx(proto, bx)
            if isinstance(v, str):
                cur = {k: p for k, p in cur.items() if p != v}
        elif name in ('GETTABLE', 'SELF'):
            _, a, b, c = iABC(i)
            key = const_of(proto, c)
            base = cur.get(b)
            if base and isinstance(key, str):
                path = f'{base}.{key}'
                if name == 'GETTABLE':
                    cur[a] = path
                else:
                    # SELF: R(A+1) := R(B); R(A) := R(B)[RK(C)]
                    cur[a] = path
                    cur[a + 1] = base
                paths[path] += 1
                if name == 'SELF':
                    calls[path] += 1
            else:
                cur.pop(a, None)
                if name == 'SELF':
                    cur.pop(a + 1, None)
        elif name in ('MOVE', 'LOADK', 'LOADNIL'):
            _, a, b, _ = iABC(i)
            if name == 'MOVE':
                cur[a] = cur.get(b)
            else:
                cur.pop(a, None)
        elif name == 'CALL':
            _, a, _, _ = iABC(i)
            # the callee sits in R(A)
            path = cur.get(a)
            if path:
                calls[path] += 1

    for sub in proto.protos:
        scan(sub, paths, calls, {})


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('target', help='directory of .lua chunks')
    ap.add_argument('--out', default='lua_api_paths.json')
    ap.add_argument('--calls-out', default='lua_api_calls.json')
    args = ap.parse_args()

    files = sorted(Path(args.target).rglob('*.lua'))
    paths = Counter()
    calls = Counter()
    writes = Counter()
    failed = []

    for f in files:
        try:
            proto = load_chunk(f.read_bytes())
        except Exception as e:
            failed.append({'file': str(f), 'error': str(e)})
            continue
        # collect the globals the scripts define themselves
        def collect_writes(p):
            for i in p.code:
                op = i & 0x3F
                if (OPNAMES[op] if op < len(OPNAMES) else '') == 'SETGLOBAL':
                    _, _, bx = iABx(i)
                    v = const_idx(p, bx)
                    if isinstance(v, str):
                        writes[v] += 1
            for s in p.protos:
                collect_writes(s)
        collect_writes(proto)
        scan(proto, paths, calls)

    roots_engine = {r for r in paths if writes[r] == 0}

    def dump(counter):
        return {k: v for k, v in sorted(counter.items()) if k.split('.')[0] in roots_engine}

    Path(args.out).write_text(json.dumps({
        'chunks': len(files) - len(failed),
        'failed': failed,
        'engine_roots': sorted(roots_engine),
        'paths': dump(paths),
    }, indent=2, ensure_ascii=False), encoding='utf-8')
    Path(args.calls_out).write_text(json.dumps(
        dict(sorted(dump(calls).items(), key=lambda kv: -kv[1])),
        indent=2, ensure_ascii=False), encoding='utf-8')

    print(f'chunks: {len(files) - len(failed)}  failed: {len(failed)}')
    print(f'distinct paths: {len(paths)}  engine-rooted: {len(dump(paths))}')
    print(f'call sites (engine-rooted): {len(dump(calls))}')
    print(f'out: {args.out}  {args.calls_out}')


if __name__ == '__main__':
    sys.exit(main())
