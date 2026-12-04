#!/usr/bin/env python3
"""
Extract the Lua 5.1 scripts that ship inside the Mafia II DE SDS archives.

An SDS v19 archive stores its resources as a flat byte stream that is cut
into 16 KiB blocks. Most blocks are zlib compressed, but some are stored
verbatim (codec 0) - skipping those punches a hole into the stream and
corrupts whatever Lua chunk spans it. sds_reader.read_archive() rebuilds
the whole stream, stored blocks included.

Inside the stream the mission logic is stored as Lua 5.1 bytecode
(signature 1B 4C 75 61 51 = "\\x1bLuaQ"). Each bytecode blob is preceded by
a u32 length and, usually, by the authoring path of the script
("/scripts/missions/GameDirector/CityQuestManager.lua" and friends).

This tool locates every bytecode blob, recovers the path when one is
present and writes the chunks out for further analysis.
"""

import argparse
import json
import re
import struct
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sds_reader import read_archive  # noqa: E402

LUA_SIG = b'\x1bLua'
PATH_RE = re.compile(rb'[\x20-\x7e]{4,240}?\.lua', re.IGNORECASE)


def read_archive_blob(path: Path) -> Tuple[bytes, Dict]:
    """Return the archive's uncompressed byte stream plus a summary."""
    arch = read_archive(str(path))
    info = arch.summary()
    info['types'] = arch.types
    info['slot_ram_required'] = arch.slot_ram_required
    info['slot_vram_required'] = arch.slot_vram_required
    info['other_ram_required'] = arch.other_ram_required
    return arch.data, info


def find_path_before(blob: bytes, pos: int) -> Optional[str]:
    """Walk back from a bytecode blob looking for its authoring path."""
    window = blob[max(0, pos - 512):pos]
    matches = list(PATH_RE.finditer(window))
    if not matches:
        return None
    m = matches[-1]
    return m.group().decode('ascii', errors='replace')


def extract_chunks(blob: bytes) -> List[Dict]:
    out = []
    pos = 0
    while True:
        i = blob.find(LUA_SIG, pos)
        if i < 0:
            break
        # Lua 5.1 header: 1B 4C 75 61 <version byte> <format byte> ...
        if i + 5 > len(blob):
            break
        version_byte = blob[i + 4]
        if version_byte not in (0x51, 0x52):  # 'Q' = 5.1, 'R' = 5.2
            pos = i + 1
            continue
        # The u32 length sits immediately before the signature.
        size = None
        if i >= 4:
            cand, = struct.unpack_from('<I', blob, i - 4)
            if 16 <= cand <= len(blob) - i:
                size = cand
        if size is None:
            pos = i + 1
            continue
        code = blob[i:i + size]
        path = find_path_before(blob, i)
        out.append({
            'offset': i,
            'size': size,
            'lua_version': f'{version_byte - 0x50:.1f}',
            'path': path,
        })
        pos = i + size if size > 0 else i + 1
    return out


def main():
    ap = argparse.ArgumentParser(description='Extract Lua scripts from Mafia II DE SDS archives')
    ap.add_argument('root', help='directory with .sds archives (or a single .sds)')
    ap.add_argument('--out', default='lua_scripts', help='output directory')
    ap.add_argument('--report', default='lua_scripts.json')
    args = ap.parse_args()

    root = Path(args.root)
    if root.is_file():
        archives = [root]
        base = root.parent
    else:
        archives = sorted(root.rglob('*.sds'))
        base = root
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)

    report = {'archives': [], 'scripts': [], 'summary': {}}
    total_scripts = 0
    named = 0

    for arc in archives:
        try:
            blob, info = read_archive_blob(arc)
        except Exception as e:
            report['archives'].append({'path': str(arc), 'error': str(e)})
            continue
        chunks = extract_chunks(blob)
        info['path'] = str(arc)
        info['lua_chunks'] = len(chunks)
        report['archives'].append(info)
        total_scripts += len(chunks)

        for k, c in enumerate(chunks):
            rel = arc.relative_to(base) if base in arc.parents else Path(arc.name)
            stem = str(rel.with_suffix('')).replace('\\', '/').replace(':', '_')
            if c['path']:
                named += 1
                fname = c['path'].lstrip('/').replace('\\', '/')
                fname = fname.replace('..', '_')
                target = out_dir / fname
            else:
                target = out_dir / (stem.replace('/', '_') + f'_chunk{k}.lua')
            target.parent.mkdir(parents=True, exist_ok=True)
            data = blob[c['offset']:c['offset'] + c['size']]
            target.write_bytes(data)
            c['file'] = str(target)
            c['archive'] = str(arc)
            report['scripts'].append(c)

    report['summary'] = {
        'archives_scanned': len(archives),
        'lua_chunks': total_scripts,
        'chunks_with_path': named,
        'unique_paths': len({s['path'] for s in report['scripts'] if s['path']}),
    }
    with open(args.report, 'w', encoding='utf-8') as f:
        json.dump(report, f, indent=2, ensure_ascii=False)
    print(f"archives: {len(archives)}  lua chunks: {total_scripts}  "
          f"with path: {named}  unique paths: {report['summary']['unique_paths']}")
    print(f'output: {out_dir}')
    print(f'report: {args.report}')


if __name__ == '__main__':
    main()
