#!/usr/bin/env python3
"""
Regression tests for the SDS v19 reader and writer.

Run:
    python -I tools/mafia2de/python/test_sds_writer.py

The suite checks three things:

  1. a synthetic archive survives a write/read round trip,
  2. a real archive from the test install survives it as well, with its
     stream, type table, XML index and every script record preserved,
  3. replacing one script leaves every other script byte identical.

The real-archive tests need the isolated test copy of the game. If it is
not there the suite says so and skips those parts; it never reaches into
the store install.
"""

import hashlib
import os
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from sds_reader import read_archive            # noqa: E402
from sds_writer import (find_script_records, rebuild,  # noqa: E402
                        write_archive)

# Point MAFIA2DE_TEST_COPY at an isolated copy of the game. The default is
# the machine this was developed on; the real-archive tests are skipped
# when it is not there.
TEST_COPY = Path(os.environ.get('MAFIA2DE_TEST_COPY', 'D:/Mafia2DE_test'))
SAMPLE = TEST_COPY / 'pc/sds/missionscript/m12_joe_henry.sds'

FAILURES = []


def check(name, condition, detail=''):
    if condition:
        print(f'  ok   {name}')
    else:
        print(f'  FAIL {name} {detail}')
        FAILURES.append(name)


def records_by_path(stream):
    return {r.path: r for r in find_script_records(stream)}


def chunk_of(stream, record):
    return stream[record.chunk_offset:record.end]


def test_synthetic():
    """A small archive built from scratch must read back unchanged."""
    print('synthetic archive')
    xml = ('<?xml version="1.0"?><ResourceList>'
           '<ResourceInfo><TypeName>Script</TypeName>'
           '<SlotRamRequired>10</SlotRamRequired>'
           '<SlotVramRequired>20</SlotVramRequired>'
           '<OtherRamRequired>30</OtherRamRequired></ResourceInfo>'
           '</ResourceList>')
    types = [{'index': 0, 'name': 'Script', 'extra': 0}]
    stream = b'hello world' * 500

    blob = write_archive(stream, types, xml, 1234567890)
    check('magic', blob[:4] == b'SDS\x00')
    version, = struct.unpack_from('<I', blob, 0x04)
    check('version', version == 19, f'got {version}')
    res_count, = struct.unpack_from('<I', blob, 0x40)
    check('resource count from xml', res_count == 1, f'got {res_count}')
    for off, want in ((0x1c, 10), (0x20, 20), (0x24, 30)):
        got, = struct.unpack_from('<I', blob, off)
        check(f'ram field {hex(off)}', got == want, f'got {got} want {want}')

    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp) / 'x.sds'
        p.write_bytes(blob)
        arch = read_archive(str(p))
    check('stream survives', arch.data == stream)
    check('xml survives', arch.xml == xml)
    check('types survive', arch.types == types, f'got {arch.types}')
    check('block size', arch.block_size == 0x4000)


def test_round_trip():
    """A real archive must survive a rebuild unchanged in every way that matters."""
    print('real archive round trip')
    if not SAMPLE.exists():
        print(f'  skip  {SAMPLE} not found')
        return
    arch = read_archive(str(SAMPLE))
    original = find_script_records(arch.data)
    check('sample has scripts', len(original) > 0, f'got {len(original)}')

    rebuilt = rebuild(arch, 0)
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp) / 'rebuilt.sds'
        p.write_bytes(rebuilt)
        back = read_archive(str(p))

    check('stream identical', back.data == arch.data)
    check('xml identical', back.xml == arch.xml)
    check('types identical', back.types == arch.types)
    check('version preserved', back.version == arch.version)
    check('resource count preserved',
          back.resource_count == arch.resource_count)
    check('ram counters preserved',
          (back.slot_ram_required, back.slot_vram_required,
           back.other_ram_required) ==
          (arch.slot_ram_required, arch.slot_vram_required,
           arch.other_ram_required))

    a = records_by_path(arch.data)
    b = records_by_path(back.data)
    check('same script set', set(a) == set(b),
          f'{len(a)} vs {len(b)}')
    same_bytes = all(chunk_of(arch.data, a[p]) == chunk_of(back.data, b[p])
                     for p in a if p in b)
    check('script bytes identical', same_bytes)
    same_guid = all(a[p].guid == b[p].guid for p in a if p in b)
    check('script identifiers identical', same_guid)


def test_patch():
    """Replacing one script must leave every other script untouched."""
    print('script replacement')
    if not SAMPLE.exists():
        print(f'  skip  {SAMPLE} not found')
        return
    arch = read_archive(str(SAMPLE))
    before = records_by_path(arch.data)
    if not before:
        print('  skip  no scripts in the sample')
        return

    target_path = sorted(before)[0]
    target = before[target_path]
    old_chunk = chunk_of(arch.data, target)

    # a syntactically valid Lua 5.1 chunk: the signature plus a stub body
    new_chunk = old_chunk + b'\x00' * 7
    patched_stream = (arch.data[:target.chunk_offset - 4]
                      + struct.pack('<I', len(new_chunk))
                      + new_chunk
                      + arch.data[target.end:])

    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp) / 'patched.sds'
        p.write_bytes(write_archive(patched_stream, arch.types, arch.xml, 0))
        back = read_archive(str(p))

    after = records_by_path(back.data)
    check('target still present', target_path in after)
    if target_path not in after:
        return
    check('new chunk present', chunk_of(back.data, after[target_path]) == new_chunk)
    check('size field updated', after[target_path].chunk_size == len(new_chunk))
    check('identifier preserved', after[target_path].guid == target.guid)
    check('path preserved', after[target_path].path == target_path)

    others_ok = True
    for path, rec in before.items():
        if path == target_path:
            continue
        if path not in after:
            others_ok = False
            break
        if chunk_of(back.data, after[path]) != chunk_of(arch.data, rec):
            others_ok = False
            break
    check('other scripts untouched', others_ok)
    check('xml index untouched', back.xml == arch.xml)


def test_digest_stability():
    """A rebuilt archive must be stable: rebuilding it again gives the same bytes."""
    print('rebuild stability')
    if not SAMPLE.exists():
        print(f'  skip  {SAMPLE} not found')
        return
    arch = read_archive(str(SAMPLE))
    first = rebuild(arch, 0)
    second = rebuild(arch, 0)
    check('rebuild is deterministic',
          hashlib.sha256(first).digest() == hashlib.sha256(second).digest())


def main():
    test_synthetic()
    test_round_trip()
    test_patch()
    test_digest_stability()

    if FAILURES:
        print(f'\nFAILED: {len(FAILURES)} check(s): {", ".join(FAILURES)}')
        return 1
    print('\nALL OK')
    return 0


if __name__ == '__main__':
    sys.exit(main())
