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
from sds_writer import (check_sections, find_script_records,  # noqa: E402
                        parse_script_sections, rebuild, section_table,
                        write_archive, xml_script_slot_rams, _xml_sums)
from patch_script import (_apply, _replace_chunks,  # noqa: E402
                          script_type_index)

# Point MAFIA2DE_TEST_COPY at an isolated copy of the game. The default is
# the machine this was developed on; the real-archive tests are skipped
# when it is not there.
TEST_COPY = Path(os.environ.get('MAFIA2DE_TEST_COPY', 'D:/Mafia2DE_test'))
SAMPLE = TEST_COPY / 'pc/sds/missionscript/m12_joe_henry.sds'
# the archive with the most scripts; it also carries the Police script
# that the M0 experiment patches
INGAME = Path(os.environ.get('MAFIA2DE_INGAME',
                             TEST_COPY / 'pc/sds/tables/ingame.sds'))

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
    patched_stream, _deltas = _replace_chunks(arch.data, [(target, new_chunk)])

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


def test_patch_many():
    """Replacing several scripts in one rebuild must leave the rest untouched."""
    print('multiple script replacement')
    if not SAMPLE.exists():
        print(f'  skip  {SAMPLE} not found')
        return
    arch = read_archive(str(SAMPLE))
    before = records_by_path(arch.data)
    if len(before) < 2:
        print('  skip  need at least two scripts in the sample')
        return

    targets = sorted(before)[:2]
    jobs = []
    for path in targets:
        old_chunk = chunk_of(arch.data, before[path])
        # a different stub for each one, so they cannot be swapped by accident
        jobs.append((before[path], old_chunk + b'\x00' * (len(path) % 11 + 1)))

    stream, _deltas = _replace_chunks(arch.data, jobs)

    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp) / 'patched_many.sds'
        p.write_bytes(write_archive(stream, arch.types, arch.xml, 0))
        back = read_archive(str(p))

    after = records_by_path(back.data)
    check('all scripts still present', set(before) == set(after))
    for target, new_chunk in jobs:
        path = target.path
        if path not in after:
            check(f'{path} replaced', False, 'missing')
            continue
        check(f'{path} replaced',
              chunk_of(back.data, after[path]) == new_chunk)
        check(f'{path} size field updated',
              after[path].chunk_size == len(new_chunk))
        check(f'{path} identifier preserved',
              after[path].guid == target.guid)

    others_ok = True
    for path, rec in before.items():
        if path in targets or path not in after:
            continue
        if chunk_of(back.data, after[path]) != chunk_of(arch.data, rec):
            others_ok = False
            break
    check('other scripts untouched', others_ok)
    check('xml index untouched', back.xml == arch.xml)


def test_section_table():
    """The section table has to stay consistent when a chunk changes size.

    A section's size is the byte distance to the NEXT section, so a chunk
    that grows moves every following section.  If the sizes are not
    recomputed, the engine reads the wrong bytes for every script after the
    patched one - and the game then loads garbage instead of the scripts.
    """
    print('section table survives a size change')
    if not SAMPLE.exists():
        print(f'  skip  {SAMPLE} not found')
        return
    arch = read_archive(str(SAMPLE))
    before = records_by_path(arch.data)
    if not before:
        print('  skip  no scripts in the sample')
        return

    check('original sections are consistent',
          check_sections(arch.data) == [],
          str(check_sections(arch.data)))

    target = before[sorted(before)[0]]
    old_chunk = chunk_of(arch.data, target)

    for delta in (-64, +1, +4096):
        new_chunk = old_chunk + (b'\x00' * delta if delta > 0
                                 else b'')[:max(delta, 0)]
        if delta < 0:
            new_chunk = old_chunk[:delta]
        stream, _deltas = _replace_chunks(arch.data, [(target, new_chunk)])
        problems = check_sections(stream)
        check(f'sections consistent after {delta:+d}',
              problems == [], str(problems))
        try:
            secs = section_table(stream)
            check(f'section count unchanged after {delta:+d}',
                  len(secs) == len(section_table(arch.data)))
        except ValueError as e:
            check(f'section table parseable after {delta:+d}', False, str(e))
        after = records_by_path(stream)
        check(f'script set unchanged after {delta:+d}',
              set(after) == set(before))
        others_ok = all(chunk_of(stream, after[p]) == chunk_of(arch.data, rec)
                        for p, rec in before.items()
                        if p in after and p != target.path)
        check(f'other scripts untouched after {delta:+d}', others_ok)


def test_ram_budget():
    """A chunk that changes size has to change the RAM budget with it.

    The RAM budget of a Script resource is stored twice: as fieldA in the
    Script section of the resource stream and as SlotRamRequired in the
    XML index, and the file header sums the XML up.  A patch that only
    replaces the chunk leaves the two out of sync, and the engine then
    reserves the wrong amount of memory for the resource.
    """
    print('RAM budget follows the chunk size')
    if not INGAME.exists():
        print(f'  skip  {INGAME} not found')
        return
    arch = read_archive(str(INGAME))
    stype = script_type_index(arch)
    sections = parse_script_sections(arch.data, stype)
    rams = xml_script_slot_rams(arch.xml)
    check('script sections found', len(sections) > 0, f'got {len(sections)}')
    check('script resources found', len(rams) > 0, f'got {len(rams)}')
    check('one XML resource per section', len(sections) == len(rams),
          f'{len(sections)} sections, {len(rams)} resources')
    if len(sections) == len(rams):
        check('fieldA equals the XML RAM budget',
              all(s.fieldA == r for s, r in zip(sections, rams)),
              str([(s.fieldA, r) for s, r in zip(sections, rams)]))

    before = records_by_path(arch.data)
    target = before['/scripts/common/Police/PoliceMan.lua']
    old_chunk = chunk_of(arch.data, target)
    section = next((i for i, s in enumerate(sections)
                    if any(f.path == target.path for f in s.files)), None)
    if section is None:
        check('target inside a script section', False, target.path)
        return

    rebuilt = _apply(arch, 0, [(target, old_chunk + b'\x00' * 11)])
    with tempfile.TemporaryDirectory() as tmp:
        p = Path(tmp) / 'patched.sds'
        p.write_bytes(rebuilt)
        back = read_archive(str(p))

    check('sections consistent', check_sections(back.data) == [],
          str(check_sections(back.data)))
    new_sections = parse_script_sections(back.data, stype)
    new_rams = xml_script_slot_rams(back.xml)
    check('fieldA grew by the chunk size',
          new_sections[section].fieldA == sections[section].fieldA + 11,
          f'{sections[section].fieldA} -> {new_sections[section].fieldA}')
    check('xml RAM budget grew by the chunk size',
          new_rams[section] == rams[section] + 11,
          f'{rams[section]} -> {new_rams[section]}')
    check('fieldA still equals the XML RAM budget',
          all(s.fieldA == r for s, r in zip(new_sections, new_rams)))
    check('header RAM sum follows the XML',
          back.slot_ram_required == _xml_sums(back.xml)[0],
          f'{back.slot_ram_required} vs {_xml_sums(back.xml)[0]}')
    check('header RAM sum grew by the chunk size',
          back.slot_ram_required == arch.slot_ram_required + 11,
          f'{arch.slot_ram_required} -> {back.slot_ram_required}')

    after = records_by_path(back.data)
    check('script set unchanged', set(after) == set(before))
    check('target chunk replaced',
          len(chunk_of(back.data, after[target.path])) == len(old_chunk) + 11)
    check('other scripts untouched',
          all(chunk_of(back.data, after[p]) == chunk_of(arch.data, rec)
              for p, rec in before.items()
              if p in after and p != target.path))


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
    test_patch_many()
    test_section_table()
    test_ram_budget()
    test_digest_stability()

    if FAILURES:
        print(f'\nFAILED: {len(FAILURES)} check(s): {", ".join(FAILURES)}')
        return 1
    print('\nALL OK')
    return 0


if __name__ == '__main__':
    sys.exit(main())
