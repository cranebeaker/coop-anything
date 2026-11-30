#!/usr/bin/env python3
"""
Replace one Lua script inside an SDS v19 archive.

The game ships its mission logic as Lua bytecode inside the SDS archives
and pc/ has no loose .lua files, so replacing a script means rewriting
the archive. This tool does that safely:

  - it finds the script by its authoring path
  - it swaps the chunk and fixes the length field in front of it
  - it rebuilds the archive with sds_writer

The XML resource index is not touched: it carries no offsets, only
per-resource metadata (type, source name, RAM/VRAM requirements), so
changing a chunk's bytes cannot invalidate it.

Usage:
  patch_script.py <archive.sds> <script-path> <new-chunk.lua>
  patch_script.py <archive.sds> --list
"""

import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from sds_reader import read_archive            # noqa: E402
from sds_writer import (find_script_records, read_source,  # noqa: E402
                        rebuild)


def list_scripts(archive_path: str):
    arch = read_archive(archive_path)
    records = find_script_records(arch.data)
    print(f'{archive_path}: {len(records)} scripts')
    for r in records:
        print(f'  {r.chunk_offset:>10}  {r.chunk_size:>8}  {r.guid.hex()}  {r.path}')
    return arch, records


def patch(archive_path: str, script_path: str, new_chunk_path: str,
          out_path: str = None):
    arch, timestamp = read_source(archive_path)
    records = find_script_records(arch.data)

    target = None
    for r in records:
        if r.path == script_path or r.path.endswith(script_path):
            target = r
            break
    if target is None:
        raise SystemExit(f'script not found: {script_path}')

    new_chunk = Path(new_chunk_path).read_bytes()
    if new_chunk[:4] != b'\x1bLua':
        raise SystemExit(f'{new_chunk_path}: not a Lua chunk '
                         f'(signature {new_chunk[:4].hex()})')

    stream = arch.data
    old_size = target.chunk_size
    delta = len(new_chunk) - old_size

    # the size field sits directly in front of the Lua signature
    size_offset = target.chunk_offset - 4
    head = stream[:size_offset]
    tail = stream[target.end:]

    patched = (head
               + struct.pack('<I', len(new_chunk))
               + new_chunk
               + tail)

    # the guid and the path stay exactly where they were, so the script
    # keeps its identity; only the chunk and its length change
    rebuilt = rebuild(arch, timestamp, patched)

    out_path = out_path or archive_path
    Path(out_path).write_bytes(rebuilt)
    print(f'patched {script_path}')
    print(f'  old size {old_size}, new size {len(new_chunk)}, delta {delta:+d}')
    print(f'  written {out_path} ({len(rebuilt)} bytes)')
    return out_path


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive')
    ap.add_argument('script_path', nargs='?')
    ap.add_argument('chunk', nargs='?')
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--out')
    args = ap.parse_args()

    if args.list or not args.script_path:
        list_scripts(args.archive)
        return 0

    patch(args.archive, args.script_path, args.chunk, args.out)
    return 0


if __name__ == '__main__':
    sys.exit(main())
