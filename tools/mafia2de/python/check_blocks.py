#!/usr/bin/env python3
"""
Check an SDS v19 archive for consistency between the header counters, the
block walk and the block sizes.

Answers three questions:
  * does the block walk end exactly on the XML index?
  * do the header's RAM/VRAM counters match the sums in the XML index?
  * which blocks are not a full 16 KiB, and what do they contain?
"""

import argparse
import json
import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sds_reader import read_archive  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('archive')
    args = ap.parse_args()

    arch = read_archive(args.archive)
    sizes = Counter(len(b.data) for b in arch.blocks)
    print(json.dumps(arch.summary()))
    print(f'header SlotRamRequired   : {arch.slot_ram_required}')
    print(f'header SlotVramRequired  : {arch.slot_vram_required}')
    print(f'header OtherRamRequired  : {arch.other_ram_required}')
    print(f'blocks walked            : {len(arch.blocks)}')
    print(f'sum of payload sizes     : {sum(len(b.data) for b in arch.blocks)}')
    print(f'payload size histogram   : {sizes.most_common(10)}')

    last = arch.blocks[-1]
    print(f'last block: offset={hex(last.offset)} codec={last.codec} '
          f'payload={len(last.data)} declared={last.declared}')

    # what is right after the last block?
    with open(args.archive, 'rb') as f:
        d = f.read()
    end = last.payload_offset + (
        last.payload_size if last.codec == 1 else last.declared)
    xml_offset, = struct.unpack_from('<I', d, 0x18)
    print(f'walk ends at {hex(end)}, xml at {hex(xml_offset)}, '
          f'delta={xml_offset - end}')
    if end != xml_offset:
        print(f'bytes between: {d[end:min(end + 64, xml_offset)].hex(" ")}')

    # short blocks
    for b in arch.blocks:
        if len(b.data) != arch.block_size:
            print(f'  short block #{arch.blocks.index(b)} @{hex(b.offset)} '
                  f'codec={b.codec} size={len(b.data)} declared={b.declared} '
                  f'head={b.data[:16].hex(" ")}')


if __name__ == '__main__':
    sys.exit(main())
