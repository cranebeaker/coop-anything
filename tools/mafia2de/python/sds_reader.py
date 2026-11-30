#!/usr/bin/env python3
"""
Reader for the SDS v19 archive format used by Mafia II: Definitive Edition.

Layout (all little endian), derived by measuring real archives:

  file header
    0x00  'SDS\\0'
    0x04  u32 format version (19)
    0x08  platform tag ('PC\\0\\0')
    0x0c  u32 timestamp
    0x10  u32 offset of the type table
    0x14  u32 offset of the block section
    0x18  u32 offset of the XML resource index
    0x1c  u32 SlotRamRequired  (sum over the XML resource index)
    0x20  u32 SlotVramRequired (sum over the XML resource index)
    0x24  u32 OtherRamRequired (sum over the XML resource index)
    0x28  u32 zero
    0x2c  u32 one
    0x40  u32 number of resources
    0x48  type table: u32 count, then per type
          u32 index, u32 nameLen, name bytes, u32 extra
    0x172 block section: 'UEzl' + u32 block size (0x4000) + u8 flags

  block
    every block starts with a u32 size field followed by a u8 codec:

    codec 0 (stored), 5 byte header:
      +0  u32 payload size (0x4000)
      +4  u8  codec (0)
      +5  payload, verbatim

    codec 1 (zlib), 37 byte header:
      +0  u32 size field
      +4  u8  codec (1)
      +5  u32 uncompressed size (0x4000 for full blocks)
      +9  u32 0x20
      +13 u32 flags
      +17 u16 flags
      +19 u8  0x0f
      +20 u8  0x08
      +21 u32 compressed payload size
      +25 12 zero bytes
      +37 payload (zlib stream)

The payload of each block is a piece of the archive's uncompressed byte
stream; concatenating every payload in file order rebuilds that stream.
A stored block holds its bytes verbatim, so it must not be skipped.
"""

import struct
import zlib
from dataclasses import dataclass, field
from typing import List

MAGIC = b'SDS\x00'
CODEC_STORED = 0
CODEC_ZLIB = 1

ZLIB_MAGICS = (b'\x78\x01', b'\x78\x5e', b'\x78\x9c', b'\x78\xda')


@dataclass
class Block:
    offset: int          # file offset of the header
    codec: int
    header_len: int
    payload_offset: int
    payload_size: int
    data: bytes = b''    # uncompressed payload
    declared: int = 0    # the u32 size field from the header


@dataclass
class SdsArchive:
    path: str
    version: int = 0
    block_size: int = 0
    resource_count: int = 0
    slot_ram_required: int = 0
    slot_vram_required: int = 0
    other_ram_required: int = 0
    types: List[str] = field(default_factory=list)
    xml: str = ''
    blocks: List[Block] = field(default_factory=list)
    data: bytes = b''    # concatenation of all block payloads

    def summary(self):
        kinds = {}
        for b in self.blocks:
            kinds[b.codec] = kinds.get(b.codec, 0) + 1
        return {
            'version': self.version,
            'block_size': self.block_size,
            'blocks': len(self.blocks),
            'codecs': kinds,
            'resources': self.resource_count,
            'stream_bytes': len(self.data),
        }


def _read_types(d: bytes, offset: int):
    """Read the type table.

    Layout: u32 count, then per type

        u32 index        0-based, running 0, 1, 2, ...
        u32 nameLen      length of the name in bytes
        name bytes       not NUL terminated
        u32 extra        meaning still unknown; 3 for IndexBufferPool and
                         PREFAB, 2 for VertexBufferPool, 0 elsewhere

    Verified against archives with 1, 2, 6 and 14 types: the table always
    ends exactly where the block section ('UEzl') begins.
    """
    count, = struct.unpack_from('<I', d, offset)
    pos = offset + 4
    types = []
    for _ in range(count):
        type_index, name_len = struct.unpack_from('<II', d, pos)
        pos += 8
        name = d[pos:pos + name_len].decode('latin-1')
        pos += name_len
        extra, = struct.unpack_from('<I', d, pos)
        pos += 4
        types.append({'index': type_index, 'name': name, 'extra': extra})
    return types, pos


def read_archive(path: str) -> SdsArchive:
    with open(path, 'rb') as f:
        d = f.read()

    if d[:4] != MAGIC:
        raise ValueError(f'{path}: not an SDS archive')
    version, = struct.unpack_from('<I', d, 4)
    type_table, = struct.unpack_from('<I', d, 0x10)
    block_section, = struct.unpack_from('<I', d, 0x14)
    xml_offset, = struct.unpack_from('<I', d, 0x18)
    slot_ram, = struct.unpack_from('<I', d, 0x1c)
    slot_vram, = struct.unpack_from('<I', d, 0x20)
    other_ram, = struct.unpack_from('<I', d, 0x24)
    resource_count, = struct.unpack_from('<I', d, 0x40)

    types, _ = _read_types(d, type_table)
    xml = d[xml_offset:].decode('latin-1')

    arch = SdsArchive(path=path, version=version,
                      resource_count=resource_count, types=types, xml=xml,
                      slot_ram_required=slot_ram,
                      slot_vram_required=slot_vram,
                      other_ram_required=other_ram)

    # block section header: 'UEzl' + u32 block size + u8 flags
    block_size, = struct.unpack_from('<I', d, block_section + 4)
    arch.block_size = block_size

    pos = block_section + 9
    out = bytearray()
    while pos + 5 <= xml_offset:
        declared, = struct.unpack_from('<I', d, pos)
        codec = d[pos + 4]
        if codec == CODEC_ZLIB:
            comp_size, = struct.unpack_from('<I', d, pos + 21)
            payload_off = pos + 37
            payload = d[payload_off:payload_off + comp_size]
            if payload[:2] not in ZLIB_MAGICS:
                raise ValueError(f'{path}: zlib block at {hex(pos)} has no '
                                 f'zlib magic: {payload[:4].hex(" ")}')
            try:
                data = zlib.decompress(payload)
            except zlib.error as e:
                raise ValueError(f'{path}: zlib block at {hex(pos)}: {e}')
            blk = Block(pos, codec, 37, payload_off, comp_size, data, declared)
            stored_len = comp_size
        elif codec == CODEC_STORED:
            payload_off = pos + 5
            data = d[payload_off:payload_off + declared]
            blk = Block(pos, codec, 5, payload_off, declared, data, declared)
            stored_len = declared
        else:
            raise ValueError(f'{path}: unknown codec {codec} at {hex(pos)}')

        arch.blocks.append(blk)
        out += data
        pos = payload_off + stored_len
        if not blk.data:
            break

    arch.data = bytes(out)
    return arch


if __name__ == '__main__':
    import json
    import sys
    args = [a for a in sys.argv[1:] if not a.startswith('-')]
    if not args:
        print('usage: sds_reader.py <archive.sds> [...]')
        print(__doc__)
        sys.exit(1)
    for p in args:
        a = read_archive(p)
        print(p, json.dumps(a.summary()))
