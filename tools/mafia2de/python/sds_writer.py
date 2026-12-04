#!/usr/bin/env python3
"""
Rebuild an SDS v19 archive from its uncompressed resource stream.

This is the write side of sds_reader.py. It exists because the game ships
its mission logic as Lua bytecode inside the SDS archives and there is no
other way to change a script: pc/ contains no loose .lua files.

Round trip guarantee
--------------------
Writing an archive back out reproduces it *semantically*, not byte for byte:
the game inflates plain zlib, so the rebuilt blocks are valid but not
identical to the original compressor's output, which shifts the XML offset.
What is preserved exactly is everything that matters: the uncompressed
resource stream, the type table, the XML resource index and every script
record (path, identifier, size and bytes).
tools/mafia2de/python/test_sds_writer.py checks that on the real archives,
so a patch that only replaces a script cannot silently corrupt the rest of
the archive.

Layout (all little endian), see sds_reader.py for the full description:

  0x00  'SDS\\0'
  0x04  u32 format version (19)
  0x08  platform tag ('PC\\0\\0')
  0x0c  u32 timestamp
  0x10  u32 offset of the type table
  0x14  u32 offset of the block section
  0x18  u32 offset of the XML resource index
  0x1c  u32 SlotRamRequired  (sum over the XML index)
  0x20  u32 SlotVramRequired (sum over the XML index)
  0x24  u32 OtherRamRequired (sum over the XML index)
  0x28  u32 zero
  0x2c  u32 one
  0x30  16 unknown zero bytes
  0x40  u32 number of resources
  0x44  u32 header checksum (FNV-1 over header[0x10:0x44])
  0x48  type table
  ...   block section
  ...   XML resource index

  block section header: 'UEzl' + u32 block size (0x4000) + u8 version (4)

  block, codec 0 (stored), 5 byte header:
    +0  u32 payload size
    +4  u8  codec (0)
    +5  payload, verbatim

  block, codec 1 (zlib), 37 byte header:
    +0  u32 payload size + 32
    +4  u8  codec (1)
    +5  u32 uncompressed size
    +9  u32 0x20
    +13 u32 0x14000
    +17 u16 0x0001
    +19 u8  0x0f
    +20 u8  0x08
    +21 u32 compressed payload size
    +25 12 zero bytes
    +37 payload (zlib stream)

Header checksum
---------------
The engine validates the u32 at offset 0x44. It is FNV-1 (multiply then
xor) over the header bytes 0x10..0x43, i.e. everything between the header
size field and the checksum field itself:

    h = 0x811C9DC5
    for byte in header[0x10:0x44]:
        h = (h * 0x01000193) & 0xffffffff
        h ^= byte

Verified against ingame.sds (0x63554ffa), gui.sds (0x034f2b54),
game_director.sds (0x4bc09772) and the empty archive cars/desta.sds
(0x13b24490).
"""

import re
import struct
import sys
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Tuple

# so the tool also works when it is run with -I (isolated mode drops the
# script's own directory from sys.path)
sys.path.insert(0, str(Path(__file__).resolve().parent))

MAGIC = b'SDS\x00'
CODEC_STORED = 0
CODEC_ZLIB = 1
BLOCK_SIZE = 0x4000

# The block section header carries a version byte. Every shipped Mafia II DE
# archive says 4; the engine rejects archives that disagree with it.
BLOCK_SECTION_VERSION = 4

# Constants inside the 32 byte header of a zlib block. They are the same in
# every block of every shipped archive.
ZLIB_BLOCK_UNCOMPRESSED = 0x20
ZLIB_BLOCK_WINDOW = 0x14000
ZLIB_BLOCK_FLAGS = 0x0001

# FNV-1 (multiply then xor) parameters for the header checksum.
FNV_INIT = 0x811C9DC5
FNV_PRIME = 0x01000193

# The block that closes the block section is a stored block with a zero
# length. It is a terminator, not data.
TERMINATOR = b'\x00\x00\x00\x00\x00'


def header_checksum(header: bytes) -> int:
    """FNV-1 (multiply then xor) over header[0x10:0x44].

    The engine validates the u32 stored at offset 0x44 of the file header;
    an archive with a wrong value crashes the game while it loads.
    """
    h = FNV_INIT
    for byte in header[0x10:0x44]:
        h = (h * FNV_PRIME) & 0xffffffff
        h ^= byte
    return h


@dataclass
class ScriptRecord:
    """One Lua script inside the uncompressed stream."""
    path: str
    guid: bytes        # the 16 byte per-script identifier
    chunk_offset: int  # offset of the Lua signature inside the stream
    chunk_size: int    # size of the Lua chunk
    path_offset: int   # offset of the path string inside the stream

    @property
    def end(self):
        return self.chunk_offset + self.chunk_size


def find_script_records(stream: bytes) -> List[ScriptRecord]:
    """Locate every Lua script record in an uncompressed SDS stream.

    A record looks like this, all little endian:

        <16 byte guid> <u16 pathLen> <path> <u32 chunkSize> <lua chunk>

    The path is not NUL terminated; its length is explicit. The chunk
    starts with the Lua signature 1b 4c 75 61.

    The first script of a directory is preceded by a directory record:

        <u16 dirLen> <dir path> <u32 script count>

    The guid is a per-script identifier, not a digest of the path: it is
    the same value for the same path in every archive that ships the
    script, but it does not match md5, sha1 or sha256 of the path.
    """
    sig = b'\x1bLua'
    out: List[ScriptRecord] = []
    pos = 0
    while True:
        i = stream.find(sig, pos)
        if i < 0:
            break
        pos = i + 4
        if i < 4:
            continue
        # the version byte must be 'Q' (5.1) or 'R' (5.2)
        if i + 4 >= len(stream) or stream[i + 4] not in (0x51, 0x52):
            continue
        size, = struct.unpack_from('<I', stream, i - 4)
        if size == 0 or size > len(stream) - i:
            continue

        # walk back over the path
        path_off = None
        path_len = None
        for length in range(4, 256):
            head = i - 4 - length - 2
            if head < 0:
                break
            declared, = struct.unpack_from('<H', stream, head)
            if declared != length:
                continue
            candidate = stream[i - 4 - length:i - 4]
            if not candidate.startswith(b'/scripts') or not candidate.endswith(b'.lua'):
                continue
            path_off = head + 2
            path_len = length
            break

        if path_off is None:
            continue

        # the guid sits in front of the u16 length field
        guid = stream[path_off - 18:path_off - 2]
        out.append(ScriptRecord(
            path=stream[path_off:path_off + path_len].decode('latin-1'),
            guid=guid,
            chunk_offset=i,
            chunk_size=size,
            path_offset=path_off,
        ))
    return out


@dataclass
class ScriptSection:
    """One Script section of the resource stream.

    Layout of the section payload (after the 8 byte section header of the
    section table):

        u16 version (2)
        u32 fieldA      - the RAM budget of the resource
        12 zero bytes
        directory records until the end of the section

    A directory record is

        u32 directory id
        u16 path length
        path
        u32 file count

    and every file is

        16 byte identifier
        u16 path length
        path
        u32 size
        the chunk itself
    """
    offset: int        # offset of the section header in the stream
    size: int          # size of the section
    field_offset: int  # offset of the fieldA value
    fieldA: int
    dirs: List[Tuple[int, str]]
    files: List[ScriptRecord]


def parse_script_sections(stream: bytes, script_type: int) -> List[ScriptSection]:
    """Parse every Script section of an uncompressed resource stream."""
    out = []
    for off, t, size in section_table(stream):
        if t != script_type:
            continue
        p = off + 8
        p += 2                                   # version
        field_offset = p
        fieldA, = struct.unpack_from('<I', stream, p)
        p += 4
        p += 12                                  # reserved
        end = off + size
        dirs = []
        files = []
        while p < end:
            dir_id, = struct.unpack_from('<I', stream, p)
            p += 4
            plen, = struct.unpack_from('<H', stream, p)
            p += 2
            dirs.append((dir_id, stream[p:p + plen].decode('latin-1')))
            p += plen
            count, = struct.unpack_from('<I', stream, p)
            p += 4
            for _ in range(count):
                guid = stream[p:p + 16]
                p += 16
                flen, = struct.unpack_from('<H', stream, p)
                p += 2
                path = stream[p:p + flen].decode('latin-1')
                p += flen
                fsize, = struct.unpack_from('<I', stream, p)
                p += 4
                files.append(ScriptRecord(path=path, guid=guid,
                                          chunk_offset=p, chunk_size=fsize,
                                          path_offset=p - flen - 4))
                p += fsize
        if p != end:
            raise ValueError(f'Script section at {off} is broken: the file '
                             f'records end at {p}, the section ends at {end}')
        out.append(ScriptSection(offset=off, size=size,
                                  field_offset=field_offset, fieldA=fieldA,
                                  dirs=dirs, files=files))
    return out


def set_section_field(stream: bytearray, section: ScriptSection,
                      value: int) -> None:
    """Write a new fieldA into a Script section."""
    struct.pack_into('<I', stream, section.field_offset, value)


def xml_script_slot_rams(xml: str) -> List[int]:
    """The SlotRamRequired of every Script resource in the XML index.

    The order is the order of the <ResourceInfo> elements, which is the
    order in which the engine sees the resources.
    """
    out = []
    for m in re.finditer(r'<ResourceInfo>(.*?)</ResourceInfo>', xml, re.S):
        block = m.group(1)
        if '<TypeName>Script</TypeName>' not in block:
            continue
        ram = re.search(r'<SlotRamRequired[^>]*>(\d+)</SlotRamRequired>', block)
        out.append(int(ram.group(1)) if ram else 0)
    return out


def set_xml_script_slot_ram(xml: str, index: int, value: int) -> str:
    """Set the SlotRamRequired of the index-th Script resource in the XML."""
    seen = -1
    out = []
    pos = 0
    for m in re.finditer(r'<ResourceInfo>.*?</ResourceInfo>', xml, re.S):
        block = m.group(0)
        if '<TypeName>Script</TypeName>' in block:
            seen += 1
            if seen == index:
                new_block, n = re.subn(
                    r'(<SlotRamRequired[^>]*>)\d+(</SlotRamRequired>)',
                    lambda mm: mm.group(1) + str(value) + mm.group(2),
                    block, count=1)
                if n != 1:
                    raise ValueError(f'Script resource {index} has no '
                                     f'SlotRamRequired')
                out.append(xml[pos:m.start()])
                out.append(new_block)
                pos = m.end()
                break
        # every other resource is copied verbatim, block included
        out.append(xml[pos:m.end()])
        pos = m.end()
    if seen < index:
        raise ValueError(f'no Script resource {index} in the XML index')
    out.append(xml[pos:])
    return ''.join(out)


def section_table(stream: bytes) -> List[Tuple[int, int, int]]:
    """Parse the section table at the start of an uncompressed stream.

    Every section begins with

        <u32 typeIndex> <u32 size>

    where `size` is the byte distance to the NEXT section; the last section
    ends at the end of the stream.  The engine walks exactly this table, so
    a patch that changes the length of a section has to update that
    section's size field - otherwise every following section is read at
    the wrong offset.

    Returns a list of (offset, typeIndex, size) tuples.  Raises
    ValueError when the table does not cover the stream exactly, which
    means the archive is already broken.
    """
    out: List[Tuple[int, int, int]] = []
    off = 0
    while off + 8 <= len(stream):
        t, size = struct.unpack_from('<II', stream, off)
        if t > 64 or size < 8 or off + size > len(stream):
            raise ValueError(f'broken section table at offset {off}: '
                             f'type {t}, size {size}')
        out.append((off, t, size))
        off += size
        if off == len(stream):
            break
    if off != len(stream):
        raise ValueError(f'section table covers {off} of {len(stream)} bytes')
    return out


def check_sections(stream: bytes) -> List[str]:
    """Return a list of complaints about the section table (empty = fine)."""
    try:
        secs = section_table(stream)
    except ValueError as e:
        return [str(e)]
    problems = []
    for i, (off, t, size) in enumerate(secs):
        nxt = secs[i + 1][0] if i + 1 < len(secs) else len(stream)
        if nxt - off != size:
            problems.append(f'section at {off} declares {size} bytes '
                            f'but the next one is {nxt - off} bytes away')
    return problems


def apply_size_deltas(stream: bytearray,
                      sections: List[Tuple[int, int, int]],
                      deltas: List[Tuple[int, int]]) -> bytearray:
    """Rewrite the section table after the stream changed length.

    `sections` is the section table of the ORIGINAL stream, as returned by
    section_table().  `deltas` is a list of (old_offset, delta) pairs
    describing how much the stream grew or shrank at each position of the
    original stream.

    Only the section that contains a change grows: the distance to the next
    section is unchanged for every section after it, because both its own
    offset and the next one moved by the same amount.  The last section
    grows as well, because the end of the stream moved.

    The size fields are u32 values of fixed width, so writing them does not
    move anything.
    """
    def shift(pos: int) -> int:
        # a replacement of the region [start, end) moves everything from
        # `end` onwards, so a section header sitting exactly at `end` has to
        # move as well
        return sum(d for o, d in deltas if o <= pos)

    new_offsets = [off + shift(off) for off, _t, _s in sections]
    for i, (off, _t, _size) in enumerate(sections):
        nxt = new_offsets[i + 1] if i + 1 < len(sections) else len(stream)
        struct.pack_into('<I', stream, new_offsets[i] + 4, nxt - new_offsets[i])
    return stream


def _xml_sums(xml: str) -> Tuple[int, int, int]:
    """Sum SlotRamRequired, SlotVramRequired and OtherRamRequired."""
    def total(tag: str) -> int:
        return sum(int(v) for v in re.findall(
            r'<' + tag + r'[^>]*>(\d+)</' + tag + r'>', xml))

    return total('SlotRamRequired'), total('SlotVramRequired'), total('OtherRamRequired')


def _type_table_bytes(types: List[Dict]) -> bytes:
    """Serialize the type table.

    Layout: u32 count, then per type
    u32 index, u32 nameLen, name bytes, u32 extra.
    """
    out = bytearray(struct.pack('<I', len(types)))
    for t in types:
        name = t['name'].encode('latin-1')
        out += struct.pack('<II', t['index'], len(name))
        out += name
        out += struct.pack('<I', t['extra'])
    return bytes(out)


def _compress_block(data: bytes) -> bytes:
    """Compress one block the way the game does.

    The original files use zlib level 9 with the default strategy, but the
    exact byte output of the original compressor is not reproducible, so
    any valid zlib stream will do: the game decompresses with plain
    zlib inflate.
    """
    comp = zlib.compress(data, 9)
    return comp


def write_archive(
    stream: bytes,
    types: List[Dict],
    xml: str,
    timestamp: int,
    platform: bytes = b'PC\x00\x00',
    version: int = 19,
    resource_count: Optional[int] = None,
) -> bytes:
    """Build a complete SDS archive from an uncompressed resource stream."""
    header = bytearray(0x48)
    header[0:4] = MAGIC
    struct.pack_into('<I', header, 0x04, version)
    header[0x08:0x0c] = platform
    struct.pack_into('<I', header, 0x0c, timestamp)
    struct.pack_into('<I', header, 0x28, 0)
    struct.pack_into('<I', header, 0x2c, 1)

    type_table = _type_table_bytes(types)
    struct.pack_into('<I', header, 0x10, 0x48)
    struct.pack_into('<I', header, 0x14, 0x48 + len(type_table))

    # the XML index goes at the very end of the file
    xml_bytes = xml.encode('latin-1')
    slot_ram, slot_vram, other_ram = _xml_sums(xml)
    struct.pack_into('<I', header, 0x1c, slot_ram)
    struct.pack_into('<I', header, 0x20, slot_vram)
    struct.pack_into('<I', header, 0x24, other_ram)
    if resource_count is None:
        resource_count = xml.count('<ResourceInfo>')
    struct.pack_into('<I', header, 0x40, resource_count)

    # block section
    block_section = bytearray(b'UEzl')
    block_section += struct.pack('<I', BLOCK_SIZE)
    block_section += bytes([BLOCK_SECTION_VERSION])

    pos = 0
    n = 0
    while pos < len(stream):
        chunk = stream[pos:pos + BLOCK_SIZE]
        comp = _compress_block(chunk)
        if len(comp) >= len(chunk):
            # stored, cheaper than a block that grew
            block_section += struct.pack('<I', len(chunk))
            block_section += bytes([CODEC_STORED])
            block_section += chunk
        else:
            block_section += struct.pack('<I', len(comp) + 32)
            block_section += bytes([CODEC_ZLIB])
            block_section += struct.pack('<I', len(chunk))
            block_section += struct.pack('<I', ZLIB_BLOCK_UNCOMPRESSED)
            block_section += struct.pack('<I', ZLIB_BLOCK_WINDOW)
            block_section += struct.pack('<H', ZLIB_BLOCK_FLAGS)
            block_section += bytes([0x0f, 0x08])
            block_section += struct.pack('<I', len(comp))
            block_section += b'\x00' * 12
            block_section += comp
        pos += BLOCK_SIZE
        n += 1

    # terminator block
    block_section += TERMINATOR

    xml_offset = 0x48 + len(type_table) + len(block_section)
    struct.pack_into('<I', header, 0x18, xml_offset)

    # the checksum covers the header bytes that are already final, but the
    # XML offset is only known now, so it has to be computed last
    struct.pack_into('<I', header, 0x44, header_checksum(bytes(header)))

    return bytes(header) + type_table + bytes(block_section) + xml_bytes


def read_source(path: str):
    """Read an archive and return everything needed to write it back."""
    from sds_reader import read_archive

    arch = read_archive(path)
    with open(path, 'rb') as f:
        raw = f.read()
    timestamp, = struct.unpack_from('<I', raw, 0x0c)
    return arch, timestamp


def rebuild(arch, timestamp: int, stream: bytes = None, xml: str = None) -> bytes:
    """Rebuild an archive from what read_source() returned.

    Pass stream to write a modified resource stream (for example one with a
    replaced script) instead of the archive's own.  Pass xml to write a
    modified resource index; the RAM/VRAM sums in the file header are then
    recomputed from it, so the header stays consistent by construction.
    """
    if stream is None:
        stream = arch.data
    if xml is None:
        xml = arch.xml
    return write_archive(stream, arch.types, xml, timestamp,
                         version=arch.version)


def main():
    import argparse
    import sys
    from pathlib import Path

    ap = argparse.ArgumentParser(description='Rebuild an SDS v19 archive')
    ap.add_argument('archive')
    ap.add_argument('--out', help='write here instead of overwriting')
    ap.add_argument('--check', action='store_true',
                    help='report whether the rebuild matches the original')
    args = ap.parse_args()

    arch, timestamp = read_source(args.archive)
    rebuilt = rebuild(arch, timestamp)
    with open(args.archive, 'rb') as f:
        original = f.read()

    same = rebuilt == original
    print(f'{args.archive}')
    print(f'  original  {len(original)} bytes')
    print(f'  rebuilt   {len(rebuilt)} bytes')
    print(f'  byte identical: {same}')

    if args.out:
        Path(args.out).write_bytes(rebuilt)
        print(f'  written: {args.out}')


if __name__ == '__main__':
    main()
