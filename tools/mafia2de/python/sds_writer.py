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
  0x40  u32 number of resources
  0x48  type table
  ...   block section
  ...   XML resource index

  block section header: 'UEzl' + u32 block size (0x4000) + u8 flags

  block, codec 0 (stored), 5 byte header:
    +0  u32 payload size
    +4  u8  codec (0)
    +5  payload, verbatim

  block, codec 1 (zlib), 37 byte header:
    +0  u32 payload size + 32
    +4  u8  codec (1)
    +5  u32 uncompressed size
    +9  u32 0x20
    +13 u32 flags
    +17 u16 flags
    +19 u8  0x0f
    +20 u8  0x08
    +21 u32 compressed payload size
    +25 12 zero bytes
    +37 payload (zlib stream)
"""

import re
import struct
import zlib
from dataclasses import dataclass
from typing import Dict, List, Optional, Tuple

MAGIC = b'SDS\x00'
CODEC_STORED = 0
CODEC_ZLIB = 1
BLOCK_SIZE = 0x4000

# The block that closes the block section is a stored block with a zero
# length. It is a terminator, not data.
TERMINATOR = b'\x00\x00\x00\x00\x00'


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
    block_section += b'\x00'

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
            block_section += struct.pack('<I', 0x20)
            block_section += struct.pack('<I', 0)
            block_section += struct.pack('<H', 0)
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

    return bytes(header) + type_table + bytes(block_section) + xml_bytes


def read_source(path: str):
    """Read an archive and return everything needed to write it back."""
    from sds_reader import read_archive

    arch = read_archive(path)
    with open(path, 'rb') as f:
        raw = f.read()
    timestamp, = struct.unpack_from('<I', raw, 0x0c)
    return arch, timestamp


def rebuild(arch, timestamp: int, stream: bytes = None) -> bytes:
    """Rebuild an archive from what read_source() returned.

    Pass stream to write a modified resource stream (for example one with a
    replaced script) instead of the archive's own.
    """
    if stream is None:
        stream = arch.data
    return write_archive(stream, arch.types, arch.xml, timestamp,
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
