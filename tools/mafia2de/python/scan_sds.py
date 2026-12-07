#!/usr/bin/env python3
"""
Scan every SDS v19 archive of a Mafia II: Definitive Edition install.

For each archive this reports the format version, the block codecs, the
number of resources and the size of the rebuilt uncompressed stream, plus
whether the archive carries Lua 5.1 bytecode.

The format was derived by measuring real archives; see
games/mafia-ii-definitive-edition/NOTES.md. The reader itself lives in
sds_reader.py.

Note: Mafia: Definitive Edition (2020) uses SDS **v20** with Oodle
compression and per-resource checksums. That is a different format and
does not apply here - do not copy the reader from that game's notes.

Usage:
  scan_sds.py <game install dir> [output.json]

The report goes to local/mafia2de/sds_scan.json by default, which is a
directory the repository ignores, so a scan never leaves generated files in
the working tree.
"""

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from extract_lua import LUA_SIG, extract_chunks  # noqa: E402
from sds_reader import read_archive  # noqa: E402

REPO_ROOT = Path(__file__).resolve().parents[3]
DEFAULT_OUTPUT = REPO_ROOT / 'local' / 'mafia2de' / 'sds_scan.json'


def scan_directory(path: Path):
    results = {}
    for arc in sorted(path.rglob('*.sds')):
        rel = str(arc.relative_to(path)).replace('\\', '/')
        try:
            arch = read_archive(str(arc))
        except Exception as e:
            results[rel] = {'error': str(e)}
            continue
        info = arch.summary()
        info['types'] = arch.types
        try:
            chunks = extract_chunks(arch.data)
        except Exception:
            chunks = []
        info['lua_chunks'] = len(chunks)
        info['has_lua'] = bool(chunks)
        results[rel] = info
    return results


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    root = Path(sys.argv[1])
    output_file = Path(sys.argv[2]) if len(sys.argv) > 2 else DEFAULT_OUTPUT

    all_results = {}
    for subdir in ('pc/sds', 'pc/sds_retail'):
        p = root / subdir
        if p.exists():
            print(f'scanning {subdir} ...')
            all_results[subdir.replace('/', '_')] = scan_directory(p)
        else:
            print(f'not found: {p}')

    output_file.parent.mkdir(parents=True, exist_ok=True)
    with open(output_file, 'w', encoding='utf-8') as f:
        json.dump(all_results, f, indent=2, ensure_ascii=False)
    print(f'results saved to {output_file}')

    for key, data in all_results.items():
        ok = [k for k, v in data.items() if 'error' not in v]
        bad = [k for k, v in data.items() if 'error' in v]
        lua = [k for k, v in data.items() if v.get('has_lua')]
        print(f'{key}: {len(ok)} read, {len(bad)} failed, {len(lua)} with Lua')
    return 0


if __name__ == '__main__':
    sys.exit(main())
