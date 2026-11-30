# Mafia II: Definitive Edition: research notes

Target: Steam app 1030830, build id **5172789**, `pc/Mafia II Definitive Edition.exe`
SHA-256 `52598e65fc2967a88369265b93f75533fc06115f5474616c3a0203308cebe2d3` (35.6 MB), FileVersion 1.0.0.1,
`OriginalFilename` `Mafia2.exe`, company 2K Czech, Windows 11 x64. Engine: **Illusion Engine** (2K Czech /
Hangar 13), the same family as Mafia: Definitive Edition.

All work below ran against an isolated copy of the install (`<test copy>`, 14041 files, 43.92 GB,
SHA-256 verified identical to the store install). The store install
(`<game dir>`) was only ever read. Nothing was written outside the project workspace except into the test copy,
and nothing has been launched yet.

The tools take the path to that copy from the `MAFIA2DE_TEST_COPY` environment variable, so they are not tied to
one machine.

Phase 3 (understand). No co-op mod exists for this game; the Mafia II (2010) mods are abandoned and target a
different engine, so this is a build-from-zero job.

---

## 2026-11-30: SDS v19 archive format (fully derived)

**This is the single biggest blocker cleared in this session.** The earlier extractor concatenated only the
zlib-compressed blocks of an archive and silently dropped the rest, which punched a hole into the byte stream
and corrupted the one Lua chunk that spanned it.

Method: measured real archives, dumped every header field and every block header, then proved the layout with
a gap histogram (see below). Reader: `tools/mafia2de/python/sds_reader.py`.

Observed (file header, all little endian):

| offset | size | meaning |
|---|---|---|
| 0x00 | 4 | `SDS\0` magic |
| 0x04 | 4 | format version = **19** |
| 0x08 | 4 | platform tag `PC\0\0` |
| 0x0c | 4 | timestamp |
| 0x10 | 4 | offset of the type table (0x48) |
| 0x14 | 4 | offset of the block section (0x172) |
| 0x18 | 4 | offset of the XML resource index |
| 0x1c | 4 | `SlotRamRequired` (sum over the XML index) |
| 0x20 | 4 | `SlotVramRequired` (sum over the XML index) |
| 0x24 | 4 | `OtherRamRequired` (sum over the XML index) |
| 0x28 | 4 | zero |
| 0x2c | 4 | one |
| 0x40 | 4 | resource count (85 in the sample) |
| 0x48 | var | type table: u32 count, then per type `u32 index, u32 nameLen, name bytes, u32 extra` |

Observed (block section): `'UEzl'` + `u32 block_size` (0x4000 = 16 KiB) + `u8 flags`, then the blocks start
9 bytes later. Every block starts with a u32 size field followed by a u8 codec:

- codec 0 (stored), 5 byte header: `+0 u32 payload size`, `+4 u8 codec`, `+5 payload verbatim`.
- codec 1 (zlib), 37 byte header: `+0 u32 size field`, `+4 u8 codec`, `+5 u32 uncompressed size`,
  `+9 u32 0x20`, `+13 u32 flags`, `+17 u16 flags`, `+19 u8 0x0f`, `+20 u8 0x08`, `+21 u32 compressed size`,
  `+25` 12 zero bytes, `+37` the zlib payload.

Observed (the sample `pc/sds/missionscript/m12_joe_henry.sds`): 2506 blocks, 2465 zlib and 41 stored,
85 resources, the walk ends **exactly** on the XML offset (delta 0). The rebuilt stream is
`2504 x 16384 + 12964 + 0 = 41038500` bytes: the last real block is short and a zero length terminator block
closes the section.

Derived:
- The archive is **one flat byte stream**. Every block payload is a 16 KiB slice of it; stored blocks are simply
  not compressed. Concatenating all payloads in file order rebuilds the resource data.
- Proof: the gaps between consecutive zlib streams are `N x (5 + 16384) + 37` bytes for N stored blocks in
  between. The measured histogram is `[(37, 2447), (16426, 9), (32815, 2), (49204, 1), (65593, 3), (81982, 1),
  (114760, 1)]`, which matches N = 1, 2, 3, 4, 5 and 7 exactly. Any other reading (extra headers, per-resource
  padding) fails on at least one of the seven sizes.
- Stored blocks are **not** Oodle, LZ4, bz2 or lzma. `probe_rawblock.py` tried zlib in every wbits mode, bz2,
  lzma, xz, lzma-alone and a hand written LZ4 block decoder at 8 offsets; none matched. There is no Oodle
  library in the install at all (`oo2core`/`oodle` file search: nothing). Mafia: Definitive Edition uses SDS v20
  with Oodle; **that format must not be copied here**, see `games/mafia-definitive-edition/NOTES.md`.
- The XML index holds one `<ResourceInfo>` per resource with `TypeName`, `SourceDataDescription` and RAM/VRAM
  requirements, but **no byte offsets**.
- The reader walks **all 2498 archives of the install without a single failure**, and 227 of them carry Lua
  bytecode. A wrong format would not survive 2498 files.
- The header's 0x1c / 0x20 / 0x24 are the sums of the XML index's `SlotRamRequired` / `SlotVramRequired` /
  `OtherRamRequired`. Verified on the sample: header 1288292 / 39532024 / 9895, XML sums 1288292 / 39532024 /
  9895, and the same equality holds for the resource count (85) on all 2498 archives.

Unknown:
- Where one resource ends and the next begins inside the flat stream, for resources that are not scripts. The
  XML has no offsets, so only the scripts (which carry their own size in front of the chunk) can be addressed
  by byte range today. See "script records" below for how that was solved for Lua.
- What the header's 0x28 (always 0) and 0x2c (always 1) mean. They are constants in every archive measured.

## 2026-11-30: script records inside the flat stream

Method: hex dumps of the bytes in front of each Lua chunk, plus a scan of the same script path across 60
archives to see what stays constant.

Observed:
- In front of every Lua chunk sits a **script record**:

  ```
  <16 byte identifier> <u16 pathLen> <path> <u32 chunkSize> <lua chunk>
  ```

  The path is not NUL terminated and its length is explicit. The chunk size is the number of bytes of the Lua
  chunk that follows.
- The **first script of a directory** is preceded by a directory record: `<u16 dirLen> <dir path> <u32 count>`.
- The 16 byte field is a **stable per-script identifier**: the same path has the same 16 bytes in every archive
  that ships it. Checked on 9 duplicate paths across 60 archives, all identical. Example:
  `/scripts/missions/M12JoeAndHenry/main/M12Messages.lua` is always
  `c56fff23654145ddd54fe180c13af1a9`.
- It is **not** a UUID (the version nibbles come out as {4,8,13,4,9,2,11,14} etc.) and **not** a digest of
  the path or of the chunk: md5, sha1, sha256, sha3-256, blake2b/blake2s and crc32 over the path, the path
  without the extension, the file name, the directory, the lowercased path, the backslash path and the path
  with a trailing NUL/newline/space were all tried and none matched.

Derived:
- The XML resource index does not need to change when a chunk changes: it carries per-resource metadata only,
  no offsets and no sizes of the resource data.

Unknown:
- The algorithm behind the 16 byte identifier. This does **not** block replacing a shipped script (its bytes
  are kept as they are), but it does block inventing a brand new script entry from scratch, because there would
  be no way to compute its identifier.

## 2026-11-30: writing archives back (the writer)

Method: `tools/mafia2de/python/sds_writer.py` and `tools/mafia2de/python/patch_script.py`, checked by
`tools/mafia2de/python/test_sds_writer.py` (31 checks, all pass).

Observed:
- An archive can be rebuilt from its uncompressed stream, its type table, its XML index and its timestamp. The
  rebuilt file is **not** byte identical to the original, because zlib does not reproduce the original
  compressor's exact output and the XML offset therefore shifts. What is preserved exactly: the uncompressed
  resource stream, the type table, the XML index and every script record (path, identifier, size, bytes).
- The game inflates plain zlib, so the rebuilt blocks are valid input for it. Not verified by running the game
  yet (the game has never been launched in this project).
- Replacing one script works end to end on a real archive: `/scripts/missions/M12JoeAndHenry/main/M12Messages.lua`
  was replaced by a chunk 11 bytes longer; afterwards the new size, the new bytes, the original 16 byte
  identifier, the path, the XML index and the other 8 scripts of the archive were all verified unchanged.

Derived:
- **A shipped mission script can be replaced.** Since `pc/` contains no loose `.lua` files at all, this is the
  only way to change the story layer, and it is now available.

Unknown:
- Whether the game accepts a rebuilt archive. The format is self consistent, but that is not the same as the
  game loading it. Needs a run.

## 2026-11-30: how the game loads a script (Ghidra)

Method: Ghidra 12.1.4 headless (`tools/mafia2de/ghidra_scripts/DecompileTargets.java`) on a saved project
(`<ghidra project dir>/Mafia2DE_stage2.gpr`, set with the `PROJECT_DIR` environment variable), plus a
RIP-relative cross reference scan.

Observed:
- The load key is formatted as **`/scripts/%s.lua.SHP:%d`** (format string at file offset `0x01852828`,
  VA `0x141854228`, cross referenced from `0x14010a962`). `FUN_14010a8e0` builds it into a 0x61 byte buffer
  with `strncpy` of 0x60 bytes and then calls vtable slots +0xe0, +0x18 and +0x20 on the script machine
  wrapper at `lVar2+0x50`.
- `FUN_140a1ecc0` is the per-script state machine. It reads the Lua global `__scriptName`, computes a u32 id
  through vtable slot **+0x1a8**, publishes it as the Lua global `scriptId` and then calls the script's
  `onCreate`. So a script sees its own name and its own numeric id as globals.
- `FUN_140a24830` and `FUN_140a25a90` implement the `import.lua` / `require` resolution chain, against
  `/scripts/common/import.lua` and `%s/import.lua`.
- `FUN_1405dc6b0` is a standard `luaU_undump`: it checks `0x401005161754c1b` and `0x40404` and reports
  "bad header" at `0x1405dc77b` otherwise. This is the function that consumes the Lua chunks found in the
  archives.
- The Steam interface list is built by `FUN_140125fa0`: `SteamUser019`, `SteamFriends015`, `SteamUtils009`,
  `SteamMatchMaking009`, `SteamMatchMakingServers002`, stats, `SteamApps008`, **`SteamNetworking005`**,
  remote storage, screenshots, HTTP, controller, UGC, applist, music, HTML surface, inventory, video and
  parental settings. The legacy `ISteamNetworking` interface is stored at `param_1[8]` (vtable slot +0x80).
  `SteamNetworkingSockets` is **not** in this client version.
- `getScriptGuid` (`0x140391f50`) returns a **u32 `C_EntityGuid`**. It is unrelated to the 16 byte field in the
  SDS script record, despite the name.

Derived:
- The chain is: `import.lua` -> `FUN_140a27c60` -> `FUN_140a24830` -> per-script state machine
  `FUN_140a1ecc0` -> Lua globals `__scriptName` / `scriptId` -> `onCreate`.
- The game already has a P2P channel: the legacy `ISteamNetworking` API of `SteamNetworking005`, which is the
  classic Spacewar (app 480) relay transport the hub's networking playbook expects. No new Steam dependency is
  needed.

Unknown:
- How the u32 `scriptId` of the vtable slot +0x1a8 is computed.
- How to reach the statically linked Lua state from an injected DLL: the VM has no exports, so the state
  pointer has to be captured at runtime.
- The game's threading model (there is an `SDS loader thread` string at `0x141890828` <- `0x1406b3cb2`), i.e.
  whether there is a tick callback a mod can hook from another thread.

## 2026-11-30: the Lua scripts

Method: `tools/mafia2de/python/extract_lua.py` (rewritten to use `sds_reader.read_archive()`), then
`lua51_disasm.py` to disassemble and `validate_disasm.py` to check the result structurally.

Observed:
- 2498 archives under `pc/sds` (plus the language variants `pc/sds_ru`, `pc/sds_de`, ... for speech and
  script sounds). They yield 1790 bytecode blobs, **912 unique script paths** over 149 mission directories.
  227 archives carry Lua; the rest hold textures, geometry, speech and cutscene data.
- The same script path appears in several archives, but the bytes are **identical** in every copy. The only
  exception is `BruskyPressAp.lua` inside `pc/sds/shops/bruski.sds`, where a second, shorter chunk is preceded
  by the same path string - that is the path recovery heuristic misfiring, not a second version of the script.
- **All 912 chunks parse.** `validate_disasm.py` reports 43417 jump targets in range, 317164 constant
  references in range, 236908 RK constant references in range and 0 register range problems.
- The earlier single failure (`M12SeaGiftLife.lua`, "bad char in struct format") was not a decoder bug: it was
  the dropped-stored-block hole. It parses now, and the whole `M12JoeAndHenry` archive gives 9/9 chunks and
  0 problems.
- The bytecode is Lua 5.1 with a **custom chunk header**: `1b 4c 75 61 | 51 | 00 | 01 04 04 04 04 00` - signature,
  version 5.1, format, endianness, `sizeof(int)=4`, `sizeof(size_t)=4`, `sizeof(Instruction)=4`,
  **`sizeof(lua_Number)=4` (float)**, integral flag. Debug info is fully stripped. Constant tags:
  0 nil, 1 boolean, 2 light userdata (8 byte pointer), 3 number (4 byte float), 4 string.
- The exe contains the strings `Lua 5.1.2 Copyright (C) 1994-2007 Lua.org, PUC-Rio`, `bad header`,
  `bad format`, `bad version`, `bad code`, `chunk has too many`, `unexpected symbol`.
- Script layout: `scripts/missions/<Mission>/…`, `scripts/common/…`, `scripts/util/…`. The exe also names
  `/scripts/base/` and `/scripts/classes/`, which are **not** present in any archive.

Derived:
- The mission logic is Lua, and it is the whole story layer: `M01Sicily`, `M02Main`, `M03Main`, `M04Main`,
  `M05Main`, `M07*`, `M08*`, `M09*`, `M10Main`, `M11*`, `M12*`, `M13*`, `M14*`, `M15*`, plus `DLC_GameDirector`,
  `FRGameDirector`, `FreerideMain` and the `99_*` locations.
- A co-op mod can be written in the game's own scripting language rather than in a separate system.

## 2026-11-30: the engine's Lua API

Method: `api_paths.py` resolves full dotted access paths through a small register-level dataflow over all 912
chunks (a global is tracked per register, so `game.quests.QuestSetActive` comes out as one path, not three
unrelated strings). `api_map.py` separates globals that are only read (therefore supplied by the engine) from
globals the scripts write themselves. `find_lua_reg.py` scans the exe for `luaL_Reg` style tables.

Observed:
- The engine exposes **27 namespaces** under `game`: `entitywrapper` (12163 path hits), `datastore` (2148),
  `game` (2098), `delayed` (2407), `hud` (1662), `navigation` (1304), `sds` (1191), `quests` (1131),
  `traffic` (520), `cameramanager` (264), `speech` (222), `gfx` (221), `shop` (173), `gui` (158),
  `highlighting` (318), `radio` (325), `garage` (111), `shotmgr` (35), `detector` (41), `dlcmgr` (4),
  `phonebook` (3), `police` (6), `skipscriptscene` (44), `wardrobe` (17), `ats` (20).
- Plus `base.ScriptMachine` (1785), `base.Trace`, `ai.police` (391), `ai.relationships` (133),
  `common.ShopScripts` (913), `common.messages` (463), `common.FriendlyRules` (114) and 50 enum tables under
  `enums` (`EventType` 2086 hits, `HumanMessages` 1549, `CoverSide` 777, `PhysicsState` 598, …).
- `game`, `enums`, `base`, `common` and `ai` are only ever **read** by the scripts, never assigned, so all of
  them come from C++, not from a shipped Lua bootstrap.
- The exe holds 236 `luaL_Reg` style tables with 3270 entries and 1692 unique names; **816 of the names the
  scripts call** are found there, each with the address of its implementation. The namespace names themselves
  (`game`, `enums`, `quests`, `CommandBuffer`, `Math`) are registered by a different mechanism: the enum tables
  are laid out in `.rdata` as records of an enum type name, its value names and a run of setter function
  pointers, for example `ControlStyle` / `FREE` `LOCKED` `FRIENDLY` / three code pointers.
- The C++ classes behind the namespaces are named in the exe: `C_ScriptWrapper`, `C_ScriptWrapperGame`,
  `C_ScriptWrapperSDS`, `C_ScriptWrapperTraffic`, `C_ScriptWrapperRadio`, `C_ScriptWrapperPhoneBook`,
  `C_RelationShipsScriptWrapper`, `C_ModelHighlightingModuleScriptWrapper`, `C_NavPointManagerScriptWrapper`,
  `C_ScriptMachineWrapper`, `C_ScriptGameMachineWrapper`.
- **There is exactly one active player.** `game.game.GetActivePlayer` is the only way the scripts reach the
  player character, and `enums.AI_SIDE.PLAYER` / `enums.EntityType.PLAYER` are singletons.
- The engine already has synchronisation primitives, but they are about **streaming**, not networking:
  `base.ScriptMachine.CreateSyncObject` (1146 hits), `game.delayed.CreateDelayedSynchroObject` (2405),
  `game.sds.GetSyncObjectForLoadSDS` (194) and `GetSyncObjectForUnloadSDS` (11), plus
  `game.game.GetSaveGameSyncObject` (151).

Derived:
- The story layer is reachable from Lua, so a co-op mod can drive quests, objectives, HUD, dialogue and
  traffic from inside the game's own VM instead of only by patching C++.
- The single-player assumption is baked into the API (`GetActivePlayer`), so a second player needs either a
  second actor driven by a script or a C++ level change. This is the central design question for phase 4.

## 2026-11-30: executable and injection surface

Method: `scan_pe.py`, `find_lua_reg.py`, `xref.py` (fast RIP-relative cross reference scanner) and
`disasm_at.py`, all against the test copy's exe.

Observed:
- The exe is **PE32+ / x64**, image base `0x140000000`. Sections: `.text` (0x1826400 raw), `BINK`, `.rdata`,
  `.data`, `.pdata`, `BINKCONS`, `BINKDATA`, `_RDATA`, `.rsrc`.
- It imports **25 DLLs** and none of them is a Lua library. `Lua_ReleaseDLL.dll`, `Lua_DebugDLL.dll`,
  `opcode_ReleaseDLL.dll`, `libcgc.dll`, `XBOXLibsWrapper_Release.dll`, `PhysXCore.dll` are all **x86 (PE32)**
  leftovers from the 2010 SDK that ship with the `EDIT/` folder and are not used by the 64 bit exe. The Lua VM
  is compiled into the exe itself; `luaU_undump` is at `0x1405dc77b` (cross reference of the `bad header`
  string).
- The Lua VM bootstrap sets the module search path at `0x14162ca40`, calling `setpath` at `0x14162cc40` with
  the defaults `.\?.lua;!\lua\?.lua;!\lua\?\init.lua;!\?.lua;!\?\init.lua` (path) and
  `.\?.dll;!\?.dll;!\loadall.dll` (cpath), and the environment variable names `LUA_PATH` and `LUA_CPATH`.
  In Lua 5.1.5 `LUA_EXECDIR` is `"!"` on Windows and `setprogdir` replaces every `!` with the directory of the
  executable, so the effective search path is `<exedir>\lua\?.lua`, `<exedir>\?.lua` and the `init.lua`
  variants, plus the current directory first.
- The exe's own script paths are `/scripts/missions/%s/`, `/scripts/`, `/scripts/base/`, `/scripts/util/`,
  `/scripts/classes/`, `/scripts/common/import.lua` and `%s/import.lua`.
- **The game links Steam.** `steam_api64.dll` (client 4.28.51.07) is in the import table with
  `SteamAPI_Init`, `SteamInternal_CreateInterface` and friends. The engine asks for `SteamNetworking005` at
  `0x1401260d2` inside a `SteamInternal_CreateInterface` loop.
- `WS2_32.dll` and `WSOCK32.dll` are imported with a full socket stack (`socket`, `bind`, `listen`, `accept`,
  `connect`, `send`, `recv`, `recvfrom`, `select`, `gethostbyname`, `getaddrinfo`, `WSAIoctl`).
- The exe imports `VERSION.dll` and `DINPUT8.dll`, the usual proxy DLL targets.
- The game reads its live data from `../EDIT` (relative to `pc/`), which holds `config/UprezzedWithRes.csv`,
  `tables/gameparams.bin`, `tables/StreamMapa.bin`, `tables/FrameProps.bin`, `maps`, `materials` and
  `sdsconfig.bin`.
- Saves live under `<Documents>\My Games\Mafia II Definitive Edition\` (strings `\My Games`,
  `\Mafia II Definitive Edition`, `\Saves`, `/gamesaves`, `../pc/saves`, `gamesaves`, `/saves`, `../pc/Data`).

Derived:
- **A mod can ship pure Lua.** The engine's `package.path` and `package.cpath` consult `LUA_PATH` and
  `LUA_CPATH` first, so setting those environment variables when launching the game points `require` at a mod
  folder without touching the game directory. `package.preload` is available as well.
- **A mod can also use Steam from inside the game process.** `steam_api64.dll` is already loaded, so an
  injected module can call `SteamInternal_CreateInterface` itself. The `SteamNetworking005` interface (the
  legacy `ISteamNetworking` P2P API, `CreateP2PSession` / `SendP2PPacket` / `AcceptP2PPacket`) is the one the
  engine asks for, and it is the classic Spacewar (app 480) relay transport the hub's networking playbook
  expects. `SteamNetworkingSockets` is **not** in this client version.
- The socket imports may well be telemetry only (there is a `RADTelemetryIP` / `localhost` pair next to the
  save path strings). If the game has no game level netcode, the transport has to be added by the mod.

Guess:
- `version.dll` next to the exe is a working injection point, since `VERSION.dll` is not a KnownDLL and the
  exe imports it. Not tested yet.

Unknown:
- The game's threading model, i.e. whether there is a tick callback a mod can hook from another thread.
- Whether the Lua state can be reached from an injected DLL without patching the exe's import table: the VM is
  statically linked, so there are no exports to hook and the state pointer has to be captured at runtime.

(How the engine loads a mission script, and how to replace one, were resolved later the same day; see
"script records inside the flat stream" and "how the game loads a script" above.)

## 2026-11-30: state of the injection probe (work in progress, not built)

Observed:
- A first skeleton of the probe DLL (`version.dll` proxy) was written earlier in this session. It is **not in
  the repository** and **has never been compiled**. It lives in `local/mafia2de/probe_dll_wip/` of the working
  copy, which the repository ignores.
- It does not build as it stands: the CMake source list names three translation units (`lua_hooks.cpp`,
  `eos_hooks.cpp`, `filesystem_redirect.cpp`) that were never written, the forwarding of the 21 `version.dll`
  exports is incomplete (only 3 are forwarded by hand), and it wants MinHook v1.3.3 and spdlog v1.13.0 fetched
  from GitHub at configure time.

Unknown:
- Whether the exe's `version.dll` import can be proxied that way at all. `version.dll` is not a KnownDLL, so the
  proxy should win the load order, but the game has never been launched with the probe in place.
- How to reach the statically linked Lua state from the DLL. The VM has no exports, so the state pointer has to
  be captured at runtime, most likely by detouring `luaU_undump` (`FUN_1405dc6b0`) or the script state machine
  (`FUN_140a1ecc0`) and reading the state out of the arguments.
- The game's threading model (the `SDS loader thread` string at `0x141890828` <- `0x1406b3cb2`), i.e. whether
  there is a tick callback a mod can hook from another thread. This decides whether the network thread can push
  state into the game safely.

## Tools built in this session (all under `tools/mafia2de/python`)

- `sds_reader.py` - SDS v19 reader, the format above.
- `sds_writer.py` - SDS v19 writer: rebuild an archive, and locate the script records in the stream.
- `patch_script.py` - replace one shipped script inside an archive.
- `test_sds_writer.py` - regression suite for the reader and writer (31 checks).
- `extract_lua.py` - pulls the Lua bytecode out of an archive or a whole tree.
- `lua51_disasm.py`, `validate_disasm.py` - Lua 5.1 bytecode reader, disassembler and structural checker.
- `api_map.py`, `api_paths.py` - engine API surface recovered from the shipped scripts.
- `find_lua_reg.py` - `luaL_Reg` table scanner for the exe.
- `xref.py`, `disasm_at.py`, `dump_strings.py` - cross reference and disassembly helpers.
- `check_blocks.py`, `dump_gaps.py`, `dump_blockhdr.py`, `dump_sds_meta.py`, `scan_sections.py`,
  `probe_rawblock.py`, `probe_lz4.py` - the measurement scripts used to derive the format.
- `tools/mafia2de/launcher/launcher.py` - starts the game from the test copy with the redirected folders and
  the probe environment, and writes bot script **templates** (all timings marked `unknown`, because the game
  has never been run under it) to `local/mafia2de/bots/`.
- `tools/mafia2de/ghidra_scripts/` - the Ghidra headless scripts and the runner.
