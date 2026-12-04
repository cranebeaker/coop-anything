# The SDS archive format (Illusion Engine)

Evidence: Mafia II: Definitive Edition (2020), Steam AppID 1030830, build 5172789. The notes
are in [games/mafia-ii-definitive-edition](../games/mafia-ii-definitive-edition/NOTES.md) and
the working tools are in [tools/mafia2de](../tools/mafia2de).

**Two different formats share the name.** Check the version field before you write anything:

| Version | Game | Layout | Compression |
|---|---|---|---|
| **19** | Mafia II: Definitive Edition (2020) | flat resource stream, described below | stored or plain zlib |
| **20** | Mafia: Definitive Edition (2020) | per-resource headers with offsets | Oodle, with checksums |

Do not port a v20 reader to a v19 archive or the other way round. The v20 layout is documented
in [games/mafia-definitive-edition/NOTES.md](../games/mafia-definitive-edition/NOTES.md);
the v20 reader that ships with that game was ported from the zlib-licensed Gibbed code.

## What an archive is for

The engine keeps its assets in SDS archives under `pc/sds/`. For Mafia II DE these archives
hold the whole story layer: the mission scripts are Lua 5.1 bytecode inside them, and the
install ships **no loose `.lua` files at all**. So changing the story means rewriting an
archive. If a game ships loose scripts, prefer those: they are far easier to mod.

## Version 19 layout

All integers are little endian.

### File header

| Offset | Size | Meaning |
|---|---|---|
| 0x00 | 4 | `SDS\0` magic |
| 0x04 | 4 | format version (19) |
| 0x08 | 4 | platform tag, `PC\0\0` |
| 0x0c | 4 | timestamp |
| 0x10 | 4 | offset of the type table (0x48) |
| 0x14 | 4 | offset of the block section |
| 0x18 | 4 | offset of the XML resource index |
| 0x1c | 4 | `SlotRamRequired`, the sum over the XML index |
| 0x20 | 4 | `SlotVramRequired`, the sum over the XML index |
| 0x24 | 4 | `OtherRamRequired`, the sum over the XML index |
| 0x28 | 4 | zero in every archive measured |
| 0x2c | 4 | one in every archive measured |
| 0x40 | 4 | number of resources, equal to the number of `<ResourceInfo>` elements |
| 0x48 | var | type table |

The three RAM fields are exact sums of the like-named fields of the XML index. A rebuilt
archive has to recompute them, or the engine's memory accounting will not match the file.

### Type table

```
u32 count
count times:
    u32 index        0-based, running 0, 1, 2, ...
    u32 nameLen      length of the name in bytes
    name bytes       not NUL terminated
    u32 extra        3 for IndexBufferPool and PREFAB, 2 for VertexBufferPool, 0 elsewhere
```

The meaning of `extra` is still unknown, but it is not a per-type size and it is not free to
change: it is stored in the file. The table always ends exactly where the block section
starts, which is a cheap way to validate a parser.

### Block section

```
'UEzl' + u32 block size (0x4000 = 16 KiB) + u8 flags
```

The first block starts 9 bytes later. Every block starts with a u32 size field followed by a
u8 codec:

- **codec 0 (stored)**, 5 byte header: `+0 u32 payload size`, `+4 u8 codec`, `+5 payload`.
- **codec 1 (zlib)**, 37 byte header: `+0 u32 size field`, `+4 u8 codec`, `+5 u32 uncompressed
  size`, `+9 u32 0x20`, `+13 u32 flags`, `+17 u16 flags`, `+19 u8 0x0f`, `+20 u8 0x08`,
  `+21 u32 compressed size`, `+25` 12 zero bytes, `+37` the zlib payload.

The section ends with a 5 byte all-zero block, which is a terminator and not data.

### The resource stream

**The archive is one flat byte stream.** Each block payload is a 16 KiB slice of it; stored
blocks are simply not compressed. Concatenating every payload in file order rebuilds the
resource data.

This is the trap that costs a day. An extractor that takes only the zlib blocks and skips the
stored ones punches a hole into the stream and corrupts whatever Lua chunk spans it. The
symptom is a single script that fails to parse while all its neighbours are fine.

Proof that there is no per-resource padding: the gaps between consecutive zlib streams are
`N x (5 + 16384) + 37` bytes for N stored blocks in between. Measured on the
`m12_joe_henry.sds` sample, the histogram was `[(37, 2447), (16426, 9), (32815, 2), (49204, 1),
(65593, 3), (81982, 1), (114760, 1)]`, which matches N = 1, 2, 3, 4, 5 and 7 exactly. Any other
reading fails on at least one of those seven sizes.

### XML resource index

The index sits at the end of the file and is plain XML:

```xml
<?xml version="1.0" encoding="utf-8" standalone="yes" ?>
<xml>
    <ResourceInfo>
        <CustomDebugInfo/>
        <TypeName>IndexBufferPool</TypeName>
        <SourceDataDescription>not available</SourceDataDescription>
        <SlotRamRequired __type='Int'>0</SlotRamRequired>
        <SlotVramRequired __type='Int'>179936</SlotVramRequired>
        <OtherRamRequired __type='Int'>0</OtherRamRequired>
        <OtherVramRequired __type='Int'>0</OtherVramRequired>
    </ResourceInfo>
    ...
</xml>
```

It carries per-resource metadata and **no byte offsets**. That is why a script can be
replaced without touching the index, and also why the boundaries between non-script resources
are unknown: only the scripts carry their own length.

## Script records

Inside the stream, each Lua script sits in a record:

```
<16 byte identifier> <u16 pathLen> <path> <u32 chunkSize> <lua chunk>
```

The path is not NUL terminated and its length is explicit. The first script of a directory is
preceded by a directory record:

```
<u16 dirLen> <dir path> <u32 script count>
```

The Lua chunk starts with `1b 4c 75 61` and a version byte: `0x51` is Lua 5.1, `0x52` is 5.2.
Mafia II DE uses a custom header after that, `51 00 01 04 04 04 04 00`: version 5.1, format,
endianness, `sizeof(int)=4`, `sizeof(size_t)=4`, `sizeof(Instruction)=4`, **`sizeof(lua_Number)=4`,
so numbers are floats**, integral flag. Debug info is stripped.

The 16 byte identifier is stable per path: the same script has the same bytes in every archive
that ships it. It is **not** a UUID and **not** a digest of the path or of the chunk. md5,
sha1, sha256, sha3-256, blake2b, blake2s and crc32 over the path, the path without the
extension, the file name, the directory, the lowercased path, the backslash path and the path
with a trailing NUL, newline or space were all tried and none matched.

That matters for what a mod can do. Replacing a shipped script keeps the existing identifier
bytes and works. **Inventing a new script record does not**, because there is no way to
compute an identifier for it.

## Writing an archive back

The reader and writer are in [tools/mafia2de/python](../tools/mafia2de/python):
`sds_reader.py`, `sds_writer.py`, `patch_script.py`, with a regression suite in
`test_sds_writer.py` (`python -I tools/mafia2de/python/test_sds_writer.py`).

A rebuilt archive is **not** byte identical to the original. The original compressor's exact
zlib output is not reproducible, so the blocks differ and the XML offset shifts. What is
preserved exactly is everything that matters: the uncompressed resource stream, the type
table, the XML index and every script record (path, identifier, size, bytes). The game
inflates plain zlib, so a rebuilt archive is valid input for it, but **loading a rebuilt
archive in the game has not been tested yet** on this game.

## What the engine does with it

The engine loads a script by a key of the form `/scripts/%s.lua.SHP:%d`, where `%d` is a u32
script id. The per-script state machine reads the Lua global `__scriptName`, computes that id
through a vtable slot, publishes it as the Lua global `scriptId`, and then calls the script's
`onCreate`. The `import.lua` / `require` chain resolves `/scripts/common/import.lua` and
`%s/import.lua`.

So a script can see its own name and id, which is what a co-op mod needs to decide who is the
host and who is a client, per mission script.

## Lessons for the next game

- Check the version field first; v19 and v20 share a name and nothing else.
- A stored block is not a block you may skip. Include stored blocks or the stream breaks.
- Keep observations, derivations and guesses apart. The `extra` field of the type table and
  the script identifier are still unexplained, and the notes say so.
- Prove a format on every file of the install, not on one sample. All 2498 Mafia II DE
  archives parse with the reader described here, and 227 of them carry Lua bytecode.
- A format that no existing tool writes is the real blocker for a co-op mod, not the network
  code. Get the format right first: it decides whether the story layer can be touched at all.
