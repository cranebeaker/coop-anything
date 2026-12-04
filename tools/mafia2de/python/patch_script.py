#!/usr/bin/env python3
"""
Replace one Lua script inside an SDS v19 archive.

The game ships its mission logic as Lua bytecode inside the SDS archives
and pc/ has no loose .lua files, so replacing a script means rewriting
the archive. This tool does that safely:

  - it finds the script by its authoring path
  - it swaps the chunk and fixes the length field in front of it
  - it repairs the SDS section table
  - it updates the RAM budget of the Script section and of the matching
    XML resource, because that budget is the size of the chunk plus a
    small constant
  - it rebuilds the archive with sds_writer

What has to be kept in sync
---------------------------
A Script section of the resource stream carries a u32 "fieldA" that is the
RAM budget of the resource.  In every shipped archive fieldA is exactly the
SlotRamRequired of the matching <ResourceInfo> in the XML index, and it is
the sum of the chunk sizes in the section plus a small constant (0 to 31
bytes depending on the archive).  A chunk that grows therefore has to grow
fieldA and the XML SlotRamRequired by the same amount, and the file header
sums (0x1c/0x20/0x24) have to follow - write_archive() recomputes them
from the XML, so editing the XML is enough.

The XML index carries no offsets, so it does not need to change when a
chunk only changes its bytes; it does need to change when a chunk changes
its size.

Usage:
  patch_script.py <archive.sds> <script-path> <new-chunk.lua>
  patch_script.py <archive.sds> --patch-many <spec-file>
  patch_script.py <archive.sds> --list

The spec file lists one "<script-path> <chunk-file>" pair per line.
"""

import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from sds_reader import read_archive            # noqa: E402
from sds_writer import (apply_size_deltas, find_script_records,  # noqa: E402
                        parse_script_sections, read_source, rebuild,
                        section_table, set_xml_script_slot_ram,
                        xml_script_slot_rams)


def list_scripts(archive_path: str):
    arch = read_archive(archive_path)
    records = find_script_records(arch.data)
    print(f'{archive_path}: {len(records)} scripts')
    for r in records:
        print(f'  {r.chunk_offset:>10}  {r.chunk_size:>8}  {r.guid.hex()}  {r.path}')
    return arch, records


def script_type_index(arch) -> int:
    """The type index of the Script resource type of an archive.

    It is not the same in every archive: gui.sds has 7, ingame.sds has 3
    and game_director.sds has 4.
    """
    for t in arch.types:
        if t['name'] == 'Script':
            return t['index']
    raise SystemExit(f'{arch.path}: no Script type in the type table')


def _replace_chunks(stream: bytes, jobs, script_type: int = None):
    """Replace script chunks and repair the SDS section table.

    `jobs` is a list of (record, new_chunk) pairs.  Every replacement keeps
    the script's path and identifier and only changes the chunk and the
    length field in front of it.

    The size of a section in the resource stream is the byte distance to the
    NEXT section, so a chunk that grows moves every following section and
    invalidates their size fields.  The engine then reads the wrong bytes
    for every script after the patched one, which is why the section table
    has to be recomputed whenever a chunk changes size.

    The order is back to front, so the offsets of the pending jobs stay
    valid while the stream is being rebuilt.

    When script_type is given, the RAM budget (fieldA) of every affected
    Script section is grown or shrunk by the same amount as the chunk.

    Returns (new_stream, {section_index: delta}).
    """
    sections = section_table(stream)
    script_sections = (parse_script_sections(stream, script_type)
                       if script_type is not None else [])

    jobs = sorted(jobs, key=lambda j: j[0].chunk_offset, reverse=True)
    out = bytearray(stream)
    # (offset in the ORIGINAL stream where the replacement ends, size delta)
    deltas = []
    # section index -> total size delta of the chunks in that section
    field_deltas = {}
    for target, new_chunk in jobs:
        size_offset = target.chunk_offset - 4
        old_size = target.chunk_size
        out[size_offset:target.end] = (struct.pack('<I', len(new_chunk))
                                       + new_chunk)
        delta = len(new_chunk) - old_size
        deltas.append((target.end, delta))
        print(f'patched {target.path}: {old_size} -> {len(new_chunk)} '
              f'bytes ({delta:+d})')
        if script_sections:
            si = _section_of(script_sections, target.chunk_offset)
            if si is None:
                raise SystemExit(f'{target.path} is not inside a Script section')
            field_deltas[si] = field_deltas.get(si, 0) + delta

    apply_size_deltas(out, sections, deltas)

    # the fieldA of a section moves when a chunk in an EARLIER section
    # changed the size; the shift is the same one the section table uses
    def shift(pos: int) -> int:
        return sum(d for o, d in deltas if o <= pos)

    for si, delta in field_deltas.items():
        sec = script_sections[si]
        new_off = sec.field_offset + shift(sec.field_offset)
        struct.pack_into('<I', out, new_off, sec.fieldA + delta)
        print(f'  Script section {si} ({sec.dirs}): RAM budget '
              f'{sec.fieldA} -> {sec.fieldA + delta} ({delta:+d})')

    return bytes(out), field_deltas


def _section_of(script_sections, offset: int):
    """The index of the Script section that contains the given offset."""
    for i, sec in enumerate(script_sections):
        if sec.offset <= offset < sec.offset + sec.size:
            return i
    return None


def _update_xml(arch, xml: str, field_deltas: dict) -> str:
    """Grow or shrink the XML RAM budget of the patched Script resources.

    The Script resources appear in the XML index in the same relative order
    as the Script sections appear in the resource stream, so the n-th
    Script section belongs to the n-th Script <ResourceInfo>.  The
    correspondence is verified before anything is changed: fieldA of a
    section has to equal the SlotRamRequired of its resource.
    """
    if not field_deltas:
        return xml

    rams = xml_script_slot_rams(xml)
    sections = parse_script_sections(arch.data, script_type_index(arch))
    if len(rams) != len(sections):
        raise SystemExit(f'{arch.path}: {len(sections)} Script sections but '
                         f'{len(rams)} Script resources in the XML index; '
                         'the mapping is unknown, refusing to patch')
    for i, sec in enumerate(sections):
        if sec.fieldA != rams[i]:
            raise SystemExit(f'{arch.path}: Script section {i} has RAM '
                             f'budget {sec.fieldA} but its XML resource says '
                             f'{rams[i]}; the mapping is unknown, refusing '
                             'to patch')

    out = xml
    for i in sorted(field_deltas):
        delta = field_deltas[i]
        new_ram = rams[i] + delta
        print(f'  XML resource {i}: SlotRamRequired {rams[i]} -> {new_ram} '
              f'({delta:+d})')
        out = set_xml_script_slot_ram(out, i, new_ram)
    return out


def _apply(arch, timestamp, jobs):
    """Patch chunks, fix the section table and the RAM budgets, rebuild."""
    stype = script_type_index(arch)
    stream, field_deltas = _replace_chunks(arch.data, jobs, script_type=stype)
    xml = _update_xml(arch, arch.xml, field_deltas)
    # the guid and the path stay exactly where they were, so the script
    # keeps its identity; only the chunk and its length change
    return rebuild(arch, timestamp, stream, xml=xml)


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

    rebuilt = _apply(arch, timestamp, [(target, new_chunk)])

    out_path = out_path or archive_path
    Path(out_path).write_bytes(rebuilt)
    print(f'patched {script_path}')
    print(f'  written {out_path} ({len(rebuilt)} bytes)')
    return out_path


def patch_many(archive_path: str, spec_path: str, out_path: str = None):
    """Replace several scripts in one rebuild of the archive."""
    arch, timestamp = read_source(archive_path)
    records = find_script_records(arch.data)

    pairs = []
    with open(spec_path, 'r', encoding='utf-8') as f:
        for lineno, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            parts = line.split()
            if len(parts) != 2:
                raise SystemExit(f'{spec_path}:{lineno}: expected '
                                 f'"<script-path> <chunk-file>"')
            script_path, chunk_file = parts
            pairs.append((script_path, chunk_file))

    # resolve every script first, before the stream is touched
    jobs = []
    for script_path, chunk_file in pairs:
        target = None
        for r in records:
            if r.path == script_path or r.path.endswith(script_path):
                target = r
                break
        if target is None:
            raise SystemExit(f'script not found: {script_path}')
        new_chunk = Path(chunk_file).read_bytes()
        if new_chunk[:4] != b'\x1bLua':
            raise SystemExit(f'{chunk_file}: not a Lua chunk '
                             f'(signature {new_chunk[:4].hex()})')
        jobs.append((target, new_chunk))

    rebuilt = _apply(arch, timestamp, jobs)

    out_path = out_path or archive_path
    Path(out_path).write_bytes(rebuilt)
    print(f'  {len(jobs)} script(s) patched, written {out_path} '
          f'({len(rebuilt)} bytes)')
    return out_path


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive')
    ap.add_argument('script_path', nargs='?')
    ap.add_argument('chunk', nargs='?')
    ap.add_argument('--patch-many', metavar='SPEC',
                    help='file with "<script-path> <chunk-file>" lines')
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--out')
    args = ap.parse_args()

    if args.patch_many:
        patch_many(args.archive, args.patch_many, args.out)
        return 0

    if args.list or not args.script_path:
        list_scripts(args.archive)
        return 0

    patch(args.archive, args.script_path, args.chunk, args.out)
    return 0


if __name__ == '__main__':
    sys.exit(main())
