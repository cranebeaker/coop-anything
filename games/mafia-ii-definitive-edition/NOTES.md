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

## Phase 4: исследование и проектирование (2026-11-30, в работе)

Рабочая копия: `D:\Mafia2DE_test` (оригинальный инсталлятор не тронется). Исследование только — полноценная реализация кооператива не начинается, пока не будут подготовлены технический план, разделение фактов и гипотез, и основные риски. Задачи от пользователя: (1) Lua state из DLL, (2) модель потоков и безопасный доступ к игровому циклу, (3) второй полноценный персонаж, (4) сеть на базе SteamNetworking005, (5) применимость MafiaMP, (6) боты и автоматизация QA.

### Подтверждённые факты (проверено данным или кодом)

F1. **ЛУА VM статически слинкована в exe**, но полная стандартная библиотека `package` на месте: строки `luaopen_%s`, `loadlib`, `LOADLIB: `, `'package.preload' must be a table`, `package.loaders` и т.п. найдены в `.rdata` (инструмент `local/mafia2de/phase4/strings_probe.py`). Вывод: нативный модуль можно загрузить из Lua через `package.loadlib("<путь>", "luaopen_X")`, и `lua_State*` приходит в `luaopen_X` в качестве аргумента — искать указатель состояния внутри exe не нужно. **Не проверено:** нужна реальная DLL и пропатченный архив.

F2. **Миссии и весь story-серой слой — Lua 5.1 байткод внутри архивов SDS v19** (`pc/sds/`); в инсталляции нет ни одного `.lua` файла. Меняйте скрипт = переписывайте архив. Reader/writer/patcher для v19 готовы в `tools/mafia2de/python/`, проверены на реальном архиве `m12_joe_henry.sds` (тест `test_sds_writer.py`: 31 проверка, ALL OK).

F3. **Жизненный цикл скрипта: только `onCreate` и `onDestroy`**. Строк `onUpdate`/`onTick`/`onFrame`/`OnUpdate` в exe нет. Кадрового хука скриптов вряд ли есть — ключевой неизвестный для управления вторым актёром.

F4. **Движок многопоточен:** строки `C_JobManager::C_JobExecution`, `C_JobWorker`, `I_JobManagerWorker`, `Thread` и `"SDS loader thread"` (VA `0x141890828`, xref от `0x1406b3cb2`). Какой поток владеет игровым циклом, на каком потоке работает Lua — неизвестно.

F5. **API поверх story-логики отображен** (`local/mafia2de/lua_api_calls.json`, `lua_api_map.json`, `lua_api_paths.json`):
   - `game.quests`: `FindQuestByName` (592), `NewQuest` (210), `AddQuest` (190), `SetActiveQuest` (12)
   - `game.navigation`: `RegisterObjectivePos/Entity/OnShop` (+ Unregister*) — маркеры целей
   - `game.game`: `GetActivePlayer` (1406), `SaveGame` (189), `SetCurrentStoryId` (154), `GetSaveGameSyncObject` (151), `ChangePlayerModel` (90), `CreateScriptActorAction` (178), `GetMissionTime` (22)
   - `base.ScriptMachine.CreateSyncObject` (2295) — объекты синхронизации потоков (стриминг, не сеть)
   - `game.datastore.*` — временные переменные story-состояния
   - `game.sds.GetSyncObjectForLoadSDS/UnloadSDS` — загрузка/выгрузка архивов

F6. **Обёртка игрока (`GetActivePlayer`):**
   - `SetControlStyle` / `SetControlStyleStr` — переключает режим управления актёра; `enums.ControlStyle` содержит `FREE`, `LOCKED`, `FRIENDLY` (таблица enum'ов в `.rdata`). Тот же механизм движок использует, чтобы вести героя скриптом в катсценах.
   - `SetPos`, `MoveTo`, `MoveEnt`, `LookAt`, `TurnAt`, `ShootAt`, `GetPos`, `GetGuid`, `GetOwner`, `LockControls`, `SetPhysState`, `SetStealthMove`, `GetInOutCar`, `Inventory*`, `DoTalkAI`, `RegisterFollower`.

F7. **Steam:** `steam_api64.dll` (клиент 4.28.51.07) в таблице импорта; игра запрашивает `SteamNetworking005` по адресу `0x1401260d2` (legacy `ISteamNetworking`, P2P: `CreateP2PSession`/`SendP2PPacket`/`AcceptP2PPacket`); `SteamNetworkingSockets` не запрашивается. Импортированы `WS2_32`/`WSOCK32` — по всей видимости телеметрия (`RADTelemetryIP`/`localhost` рядом со строками сохранений), а не игровой неткод. `VERSION.dll` и `DINPUT8.dll` импортированы — типичные точки для прокси-DLL.

F8. **SDS v19 полностью описан** — заголовочные поля RAM/VRAM (0x1c/0x20/0x24) равны суммам из XML-индекса на всех 2498 архивах; типовая таблица заканчивается точно на смещении блок-секции; 16-байтовый идентификатор скрипта стабилен по пути, алгоритм неизвестен; проверено, что путь не дайджест (md5/sha1/sha256/sha3/blake2/crc32 — ни одного совпадения).

F9. **Mafia: Definitive Edition (2020) — другая игра** (apps 1030840 vs 1030830): HavokScript, SDS v20 + Oodle + чексуммы, Steamлинкован статически без `steam_api64.dll`, строки скриптов Mafia III внутри. MafiaMP и MafiaCoop (JustAddMP) из DIRECTORY.md — для той игры; их код licence-запрещён к повторному использованию (MafiaHub OSS clause 5; JustAddMP без лицензии = все права защищены). Переносимы только идеи: хозяин истории, Chapter Replay для позднего присоединения, снэпшот save-блоков для ресинка, редирект папки Documents, mock-steam DLL для тестов без второго аккаунта, виртуальный геймпад для ботов.

### Гипотезы (нуждаются в проверке)

H1. `package.loadlib` с DLL внутри игры работает: загружается, `luaopen_*` получает живой `lua_State*`. Не проверено.
H2. `game.delayed.CreateDelayedSynchroObject` (2494 вызова) может давать скрипту периодический колбэк — тогда он становится тиком для закачки сети и управления актёром. Семантика объекта не изучена. Не проверено.
H3. Второй персонаж = NPC-актёр из уровня + `SetControlStyle(FREE)` + управление скриптом (`MoveTo`/`SetPos`/`LookAt` + `CreateScriptActorAction`). Это компромисс: анимации и locomotion NPC, а не игрока. Качество не известно.
H4. Настоящий второй игрок с полноценным контролем требует создания актёра на уровне C++ и перехвата ввода (Deep RE, как MafiaMP) — не цель первой вехи.
H5. Legacy `ISteamNetworking` работает в режиме опроса (посылка без колбэков, `AcceptP2PSessionWithUser` опрашивающе) без « кадрового» хука в игре. Не проверено.
H6. `SteamMatchMaking009` (лобби под своим app id 1030830, friends-only) можно создать, даже если сама игра matchmaking не использовала — интерфейс создаётся клиентом Steam. Не проверено.
H7. Игра уважает `LUA_PATH`/`LUA_CPATH` при старте (`setpath` в exe есть); тогда `require` из мода без переписывания архивов возможно. Не проверено.

### Непроверенные вопросы (главные)

U1. Принимает ли игра пересобранный архив SDS v19? (риск R1 — если нет, весь скриптовый путь падает.)
U2. Как скрипт выражает за-кадровую/периодическую логику? Есть ли тиковый колбэк (delayed objects?) или только `onCreate`?
U3. Какой поток владеет игровым циклом и Lua VM? Может ли другой поток безопасно вызывать функции Lua API и Steam?
U4. Есть ли в движке создание нового актёра из скрипта (не только placement из уровня)? Если нет — второй герой только из предрасставленных NPC.
U5. Какие функции отвечают за чекпоинт/смерть/перезапуск миссии в Mafia II DE (в Mafia: DE это `QuestSetCustomState`+`ShowMissionRestart`; здесь прямых аналогов в топе API не увидено).
U6. Какие Steam-интерфейсы реально работают из `steam_api64.dll` v4.28.51.07 (`SteamNetworking005`, `SteamMatchMaking009`, `SteamUser0xx`) — экспорты DLL не проверены.
U7. Отношение `EOS SDK` (присутствует в exe) к перехватам — конфликт или нет.

### Основные риски

R1 (критичный). Игра не загружает пересобранный архив. **Меры:** первая веха — запуск тестовой копии с пропатченным скриптом до любого другого кода.
R2. Нет кадрового хука скриптов → сеть и управление актёром 2-го игрока требуют нативного DLL-перехвата или неясной семантики delayed-объектов.
R3. Потокобезопасность Steam: если игра сама качает колбэки Steam, вызов Steam-функций из сетевого потока мода может конфликтовать. **Меры:** одна точка вызова Steam API, или перехват своего вызова `SteamAPI_RunCallbacks` игры.
R4. Качество кукольного второго актёра (без игроковской локомоции/прицеливания) может быть недостаточно для комфортной игры. **Меры:** сперва кукольный прототип, затем評価, затем решение о Deep RE второго игрока.
R5. Лицензии: код MafiaMP/MafiaCoop не копировать — только архитектурные идеи.
R6. Сохранения общие для всех копий (Documents) → нужна переадресата папки Documents на копию (как у Mafia DE: SHGetFolderPathA в probe DLL).
R7. EOS SDK в exe может мешать перехватам — minor, проверяется при тесте вставки DLL.

### Применимость опыта MafiaMP / MafiaCoop (Цель 5)

Переносится: клиентский хук (MinHook-подобный, обращаться к таблицам `luaL_Reg` по имени, а не по байт-сигнатурам — сигнатуры не уникальны), story-синхрон через Lua-вызовы хоста (миссия/чекпоинт/цель/смерть → клиент воспроизводит с 보호 от реентерации), Chapter Replay для позднего присоединения, снэпшот save-блоков для ресинка, отдельная папка Documents на копию, mock-Steam DLL для автоматизированных тестов без второго аккаунта, виртуальный геймпад для ботов.
Не переносится: код (разные лицензии + другая игра), неткод (MafiaMP — dedicated server + UDP, MafiaCoop — UDP/Steam под svou игру), SDS v20+Oodle (у нас v19, zlib, без чексумм), HavokScript (у нас Lua 5.1).

### Вехи

- M0. **Архив загружается игрой.** Патчим один shipped-скрипт (например, `onCreate` пишет метку), пересобираем архив, запускаем тестовую копию, смотрим в лог/игру. Только после этого путь «скриптовый мод» жизнеспособен.
- M1. **Lua → нативный модуль.** `package.loadlib` с тестовой DLL; вызов Lua-функций из C через полученный `lua_State*`. Требует компилятора (VS не установлен — отложено до установки).
- M2. **Тиковый колбэк.** Изучаем `game.delayed.CreateDelayedSynchroObject` и байткод миссий на предмет периодической логики; определяем, можно ли качать сеть из Lua.
- M3. **Второй персонаж (кукольный).** NPC + `SetControlStyle(FREE)` + скриптовое управление; проверка визуали и синхрона по сети (stand-in транспорт, без Steam).
- M4. **Сети.** Транспорт на `ISteamNetworking` (опросный) + лобби `SteamMatchMaking009`; протокол: состояние актёра 2-го игрока + story-команды (миссия, чекпоинт, цель).
- M5. **Технический план фазы 4** (этот документ) + оценка рисков → показать пользователю, получить одобрение перед реализацией.

### Источники

- `tools/mafia2de/python/*` — reader, writer, patcher, тесты, сканеры API и строк.
- `local/mafia2de/lua_api_*.json`, `lua_globals.json`, `lua_reg_tables.json` — поверхность API.
- `local/mafia2de/derived/sds_scan.json` — все 2498 архивов и их скрипты.
- `games/mafia-definitive-edition/README.md` и `NOTES.md` — Mafia: DE (2020), опыт MafiaMP/MafiaCoop.
- `playbook/networking-steam-spacewar.md` — паттерн Steam-лобби/инвайтов/P2P для модов.
- `playbook/automated-qa.md`, `playbook/bots-and-playbooks.md` — паттерн ботов и QA- harness.

Отметки: Observed / Derived / Guess / Unknown приводятся отдельно, как требует AGENTS.md п.4. Смешивать не буду.

---

## 2026-12-02/03/04: M0 — архив принимается, но движок встаёт на assert Human2-конфига

Метод: сборка `ingame.sds` (3 138 844 Б потока, 147 ресурсов, 3 Script-секции: 8 = полиция
(10 файлов, `PoliceMan.lua` 4394 Б), 9 = common (18 файлов, `SdsLoad.lua` 4193 Б), 10 = CITY_trick (2 файла)),
запуск тестовой копии через `drive2.py` (клики + скриншоты), затем офлайн-форensics экзекулятора
(`pefile` + `capstone`) и измерение реальной Lua-кучи через `Lua_ReleaseDLL.dll` с собственным
аллокатором (`local/mafia2de/m0/luamem.c`).

### Наблюдения (проверено запусками и кодом)

O1. **Бисекция 3 декабря (5 прогонов, `drive2.py`) — архив принимается, потом `int3`:**

| # | архив | SHA-256 (16) | размер файла | поток | итог |
|---|-------|--------------|--------------|-------|------|
| 1 | Steam original (контроль) | `f785015d6cd767db` | 842 537 | 3 138 844 | жив после 20 с геймплея |
| 2 | только пересборка | `7cdc37ce34d2a523` | 843 043 | 3 138 844 | жив после 20 с геймплея |
| 3 | правка того же размера (`onTick`→`onTicK`) | `323cea21e4d72c57` | 843 043 | 3 138 844 | жив после 20 с геймплея |
| 4 | no-op сплайс | `b4235376fef7f34c` | 843 054 | 3 138 935 (+91) | **exit 2147483651 = `0x80000003`** |
| 5 | полный маркер сплайс | `570d0db3281b7d07` | 844 457 | 3 145 467 (+6623) | **`0x80000003`** |
| 6 | старый маркер | `186bf26c3799035f` | 844 468 | — | **`0x80000003`**, fault offset `0xdb6178` |

`0x80000003` = NTSTATUS `STATUS_BREAKPOINT` — то есть срабатывает `int3` в коде движка, а не
access violation. Все пять прогонов дошли до скриншота геймплея; падение — в фазе ожидания 20 с.
`0xC0000005` (`3221225477`) — отдельное семейство (GUI, `gui.sds`, ~8 с), не смешивать.

O2. **Место падения декодировано офлайн.** Функция на RVA `0xdb6160`: читает байт типа
`[this+0x68]`, берёт глобал BSS `0x14313a4c0` и зовёт `0x140dad310`; `test al,al; jne ok`,
иначе `int3` на RVA `0xdb6178`. Кале `0x140dad310` кладёт на стек 4 пути и пробует реестр:
`/config/human2config.xml`, `/config/human2controlstyles.xml`, `/config/human2scriptdamages.xml`,
`/config/human2animstyles.xml`. Логика: если тип байта ≥ 2 — сразу «да»; иначе для типа 0
сначала пробует флаг 0, при неудаче флаг 1, и если все 4 пути не найдены — возвращает false →
`int3`. То есть assert означает: **реестр Human2-конфигов пуст или неполон**.

O3. **Эти четыре конфига лежат в том самом архиве, который мы патчим.** XML-ресурсы `ingame.sds`:
секция 13 = `/config/human2animstyles`, 14 = `/config/human2config`, 15 = `/config/human2controlstyles`,
16 = `/config/human2scriptdamages` (в потоке это ресурсы #13–#16, то есть **после** патченого
ресурса #8). Плюс секция 12 = `/config/AI/speech_slots/speech_slots`.

O4. **Разница XML между оригиналом и всеми тремя падающими вариантами — ровно одно целое число:**
`<SlotRamRequired>` блока 8: 54118 → 54209 (noop) / 60002 (old marker) / 60741 (полный маркер).
Заголовок 0x1c (`SlotRamRequired` сумма) растёт ровно на ту же дельту. У `rebuild` и `samesize`
и XML, и заголовок побайтово совпадают с оригиналом (sha1 XML `be177fdb4865`).

O5. **Строки RAM-тегов в exe есть, но на них никто не ссылается:** `SlotRamRequired` @`0x1890920`,
`SlotVramRequired` @`0x1890930`, `OtherRamRequired` @`0x1890948`, `OtherVramRequired` @`0x1890960`,
`TypeName` @`0x18908f8`, `SourceDataDescription` @`0x1890908` — ноль rip-relative ссылок и ноль
8-байтовых таблиц указателей. Ссылаются только `ResourceInfo` (`LEA @0x7357f7`) и
`CustomDebugInfo` (`LEA @0x73581f`) — через generic XML-DOM поиск по имени.
→ **движок, скорее всего, XML RAM-теги не читает** (потребитель сумм в заголовке не найден).

O6. **Реальная Lua-куча измерена.** Через `lua_newstate` с считающим аллокатором из
`Lua_ReleaseDLL.dll` (x86): полицейская секция (10 скриптов) занимает **48 766 Б** кучи при
`fieldA` = 54 118 Б — запас 11 %. По кускам: orig PoliceMan 4394 Б → 5005 Б кучи; сплайс 11017 Б →
9968 Б кучи (коэффициент 0.90). **Все четыре чанка грузятся и выполняются в lua игры без ошибок**
(`load=ok`, `pcall` rc=0). → «чанк битый» — **опровергнуто**.
⚠️ **Уточнение аудита 2026-12-04:** утверждение «fieldA не покрывает реальную кучу» было
помечено «опровергнуто» неверно — оно как раз **верно** (48 766 < 54 118). Опровергнут другой,
более узкий тезис: что `fieldA` **равен** размеру Lua-кучи секции. `fieldA` — это **бюджет RAM
в общей арене архива** (см. O7 ниже), а не размер кучи Lua.

O7. ~~**`fieldA` — не функция байтов чанков.**~~ **ОПРОВЕРГНУТО 2026-12-04 (аудит).**
Наблюдение «`fieldA - sum(chunk)` принимает значения 0..85» было верным, вывод «формула не
найдена» — неверным. Формула **теперь известна и подтверждена дважды** (560/560 и 564/564
Script-секций, 0 несовпадений):

```
b      = (сумма XML <SlotRamRequired> всех ресурсов ПЕРЕД этим) mod 4
off    = b
для каждого чанка: off = align4(off) + chunkSize      # align4(x) = (x+3)//4*4
fieldA = off - b
```

`fieldA` — **RAM-бюджет**: движок раскладывает все ресурсы архива в **одну** RAM-арену в
порядке XML-индекса, поэтому блок Script-ресурса начинается со смещения `ram_before`, и
выравнивание первого чанка задаётся `ram_before mod 4`, а не нулём. Значение живёт в двух
местах: u32 по payload+10 Script-секции и `<SlotRamRequired>` соответствующего `<ResourceInfo>`;
в заголовке 0x1c — сумма всех `<SlotRamRequired>`.

**Следствие: правило патчера `fieldA += delta` неверно.** Правильный — forward-пересчёт всей
цепочки в порядке секций. Две причины: (1) выравнивание на границе чанков **поглощает**
малые росты (рост на +1 Б не меняет корректный `fieldA`: 54118 остаётся 54118); (2) рост
чанка сдвигает `ram_before`, а значит `b` и паддинги, **всех следующих** Script-секций архива.
Правило до сих пор не исправлено в `tools/mafia2de/python/patch_script.py`, а
`test_sds_writer.py` проверяет именно старое правило — потому и проходит.

Значения `dir_id` выглядят как хеши (944497034, 837425271, 3641009776) — но ни один хеш по
16 кандидатным строкам их не воспроизводит; похоже на артефакт сборки.

O8. **16-байтовый идентификатор скрипта не зависит от содержимого.** По всем 227 архивам с Lua:
ни одного пути, где содержимое отличается, а идентификатор тот же (0), и ни одного, где
содержимое одинаковое, а идентификатор разный (0). → Оставлять старый идентификатор при
патче правильно; **идентификатор как причина падения снят**.

O9. **Типовая таблица не при чём:** её `extra` — не смещение (0 у всех типов, кроме
`NAV_HPD_DATA` = 1).

O10. **Три «готовых, никогда не запускавшихся» варианта из handoff дефектны:**
`expA_same_size.sds` отличается от оригинала **ровно одним байтом** — последний байт чанка
`SdsLoad.lua` (секция 9, байт 32937): `0x00`→`0x58`, младший байт счётчика `upvalue_names`
хвостового прото (0→88). Чанк после этого не парсится: **lua игры его отвергает (rc=8)**.
`expB_pad16.sds` / `expB_pad5721.sds` раздули поток, не починив таблицу секций —
`check_sections` даёт «broken section table at offset 871835».

O11. **Набор «выживших 90 с» (M0MIN, M0FULL, v_read, v_fenv, v_pairs, v_io) сломан по обеим
причинам** (битая таблица секций + невалидный чанк `SdsLoad.lua`) и вдобавок патчил
`/scripts/common/SdsLoad/SdsLoad.lua`, а не `PoliceMan.lua` (`out/manifest_M0MIN.json`).
Их вердикт «выжил» означает только «процесс был жив на таймауте 90–100 с и его убили»:
`exp_marker.py` вообще не кликает (нет ввода, stdout в DEVNULL), а `launch_and_wait.py` печатает
«archive accepted: yes» по условию `crashed is None and elapsed > 30`. Отчёта маркера нет ни
разу → **геймплей не был достигнут, доказательств дохождения до геймплея нет**.

O12. **Выжившая правка того же размера — не нейтральный контроль:** она переименовывает колбэк
`onTick`→`onTicK` (смещение 349 внутри строки на 344).

O13. **Движок исполняет чанк сразу при загрузке:** `FUN_1407b3430` = `luaL_loadbuffer` +
`lua_pcall(L,0,0,0)`. `FUN_140a24830` обходит `/scripts/common/` по одному файлу за кадр.
`PoliceMan.lua` — единственный поставляемый скрипт, определяющий `onTick`.

### 2026-12-04: эксперимент по 17 осям — триггер краша сузился до корреляции

Каждый вариант меняет ровно одно измеримое измерение; все 17 прогнаны в `D:\Mafia2DE_test`
драйвером `drive2.py`. Полная таблица с хешами — `docs/handoff/RESEARCH_KNOWLEDGE.md` §F10a (файл удалён из репозитория 2027-01-01, остаётся в истории git до `8f30fe9`).

**Правило, под которое подходят все 17 строк:**

> **Изменение длины распакованного потока ⇒ краш.**
> **Изменение stored `fieldA` Script-секции ⇒ краш.**
> **Правка только содержимого с сохранением длины ⇒ выживает.**

Что из этого следует:
- `pm_broken` (`ncode` → `0x00100000`, та же длина, чанк больше не парсится) **выживает** →
  чанк, который Lua игры отвергает, безобиден; **содержимое чанка не является триггером**.
- `nilconst4` / `nilconst8` имеют **корректный по формуле** `fieldA` и всё равно падают →
  устаревший `fieldA` **не** является причиной.
- `ramoff_other` делает `fieldA` секции 8 устаревшим *по формуле* и **выживает** → движок
  не пересчитывает `fieldA` так, как наша формула.
- `tail1/4/8` (хвост потока, ни одна Script-секция не тронута) падают → дело не в скриптах.
- `ramoff1000` (2 байта потока = только stored `fieldA` секции 8, длина та же) падает.

⚠️ **Это корреляция, а не объяснение.** Механизм остаётся **неизвестным** и вынесен в
гипотезы H8–H11 (`docs/handoff/RESEARCH_KNOWLEDGE.md`, файл удалён из репозитория 2027-01-01, остаётся в истории git до `8f30fe9`). Ни одна из причин в этом файле
(«движок проверяет длину», «движок сверяет `fieldA`») **не доказана**.

Отрицательные результаты, закрытые тем же днём:
- **Размерного манифеста нет нигде**: ни в exe (3 138 844 → 0 вхождений LE и BE как u32), ни в
  `sdsconfig.bin` (разобран полностью: 55 имён + хвост 938 Б, размеров нет), ни в
  `DataCL.txt` (`DataCL192488`), `sds_list.txt`, `dabing_resources.xml`, таблицах имён
  MemFile, `vfs.bin`. Одно необъяснённое LE-вхождение 842 537 по смещению `0x777c3` —
  **неизвестно**, намеренно не добиралось.
- **Отладка изнутри — тупик**: под `DEBUG_ONLY_THIS_PROCESS` отладчик получает только
  CREATE_PROCESS / LOAD_DLL / CREATE_THREAD, а затем EXIT_DEBUG_EVENT — **ни одного
  `EXCEPTION_DEBUG_EVENT`**, даже первоначального breakpoint загрузчика. VEH движка глотает
  исключение раньше отладчика; WER LocalDumps по той же причине не пишет дамп.
- **Отчёты `m0_*.txt` пишет не игра**, а офлайновый харнесс `luamem32.exe`. Игра не пишет
  лог-файлов вообще.
- **«Второе семейство крашей» (gui) — артефакт харнесса**: у всех «упавших» gui-архивов
  сломана таблица секций, у всех выживших — цела. Отдельная GUI-бисекция отменена.

### Выводы

D1. **Цепочка причин, которую надо проверять в первую очередь:** assert означает «реестр Human2
конфигов пуст», а сами конфиги — это ресурсы #13–#16 **того же** `ingame.sds`, что и патченый
ресурс #8. Если загрузка ресурса #8 обрывает загрузку архива, конфиги не регистрируются, и
первое же появление человека нужного типа даёт `int3`. Это объясняет и то, что маркер ни разу
не отработал (полицейские скрипты не загрузились), и то, что падение приходит через ~20 с
(человек появляется не сразу).
→ Проверяемое предсказание: **падение связано с невозможностью загрузить ресурс #8, а не с
«нехваткой памяти» и не с «битым чанком»**.

D2. ~~**Ось «RAM/размер» и ось «структура» остаются единственными живыми гипотезами**~~ —
**снято экспериментом 2026-12-04 (17 осей)**: содержимое чанка как триггер отпадает
(`pm_broken` выживает), корреляция сузилась до «длина потока ИЛИ stored `fieldA`». Механизм
по-прежнему **неизвестен** (H8–H11).

D3. **Пакет для следующих прогонов должен оставаться одноосевым.** Остались ровно две
непроверенные ступени: (C) **валидный** чанк с изменённым содержимым при **неизменной**
длине потока и `fieldA` по формуле; (G) вариант, где поток **уменьшается** на 1 Б — это
разделяет «длина должна равняться 3 138 844» и «длина не должна расти». Перед их сборкой
**обязательно** починить forward-цепочку `fieldA` в `patch_script.py`.

### Гипотезы

G1. **Рост Script-секции ломает загрузку архива** (движок не может загрузить ресурс #8 и
обрывает весь архив → Human2-конфиги не регистрируются → assert). **Ослаблено**: падает даже
рост, не затрагивающий ни одной Script-секции (`tail1/4/8`), и падает изменение stored
`fieldA` при неизменной длине (`ramoff1000`). Как гипотеза о *механизме* — не доказано.
G2. **Виновата структура сплайса** (новый вложенный прототип, +10/+787/+879 инструкций,
maxstacksize 4→7), а не длина. **Ослаблено**: `pm_broken` (структурно сломанный чанк, та же
длина) выживает. Полностью не снято — валидная структурная правка при неизменной длине не
проверялась.
G3. **Виноват XML/заголовок**: падающие варианты отличаются от выживших ровно одним числом
`<SlotRamRequired>` и суммой в заголовке 0x1c. Учитывая O5 (теги никем не читаются), гипотеза
слабая, но сумма в заголовке может читаться — потребитель не найден. Уточнение 2026-12-04:
изменение суммы в заголовке 0x1c **само по себе** (`hdrslotram1000`, `ramoff_other`) не
убивает, а изменение **stored `fieldA` секции** — убивает.
G4. **16-байтовый идентификатор надо пересчитать** — снято наблюдением O8 и подтверждено
2026-12-04: 180 пар (guid, хеш) по всем 30 скриптовым файлам оригинала → **0 совпадений**.

### Неизвестно

U1. ~~Точная формула `fieldA`~~ — **закрыто 2026-12-04**: формула найдена и подтверждена
    (см. O7). Осталось другое: **воспроизводит ли движок `fieldA` по нашей формуле** или
    считает иначе. Аргументы за «иначе»: `ramoff_other` делает `fieldA` секции 8 устаревшим
    по нашей формуле (54117 вместо 54118) и **выживает**; `nilconst4`/`nilconst8` имеют
    корректный по формуле `fieldA` и **падают**. Формула верна как описание файла, но как
    описание того, что проверяет движок, — вопрос открыт.
U2. Кто наполняет глобал `0x14313a4c0` (8 rip-relative ссылок: `0x6a3a4`, `0xd889bb`,
    `0xd89361`, `0xd893bf`, `0xd90285`, `0xda3d90`, `0xdb6168`, `0x181feb0`) — сеттер не найден.
U3. Что лежит в `[this+0x68]` и как оно соотносится с ключом реестра.
U4. Читает ли движок суммы RAM из заголовка 0x1c/0x20/0x24, и если да — где.
U5. Есть ли в `sdsconfig.bin` (`EDIT/`, 1648 Б, magic `psds`) ограничения на размеры
    архивов — формат не разобран (682 трёхбайтовых записи, разделитель `0xff`).
U6. Есть ли у движка фиксированный лимит на RAM-арену ресурса, заданный извне архива.

### Инструменты этого этапа (в `local/`, в репозиторий не идут)

- `luamem.c` + `build_luamem.bat` — измерение Lua-кучи через DLL игры со считающим аллокатором.
- `out/probe_fieldA.py` — разбор 227 архивов с Lua: гистограмма `fieldA`, попытка точной формулы,
  проверка идентификатора на зависимость от содержимого.
- `out/probe_config_sections.py` — какие XML-ресурсы есть в `ingame.sds`.
- `out/probe_variant_xml.py` — побайтовый diff XML-индекса между вариантами.
- `out/probe_dis.py`, `out/probe_crash_func.py`, `out/probe_script_str.py` — дизассемблер и
  поиск строк/xref в exe.
- `out/probe_section_chunks.py` — дамп всех чанков всех Script-секций.

---

## 2026-12-06: ScriptHook-first: внешний Lua в игровом state, реальный геймплей

Актуальный статус и список запусков: `local/mafia2de/m0/hook_m0_20261206/STATUS_M0_HOOK.md`.
Коротко о том, что уже подтверждено (все «works» — по свежим marker-файлам и скриншотам):

- **M0-hook:** ловушка `dxgi.dll` (собрана из проверенных исходников) исполняет loose Lua
  в игровом `lua_State` через `dofile`; маркер — свежий файл с UUID запуска.
  Старые оффсеты hook-а (`manager+0xD8`) опровергнуты; правильная цепочка:
  manager 0x38 → machine[0] → `lua_State` на machine+0x70; `luaL_loadbuffer` — 5-арг.
- **Профиль/архив в безопасности:** fail-closed `version.dll` редиректит
  Documents/AppData/профиль в run-каталог; suite 111 проверок PASS;
  после каждого запуска хеши exe/`ingame.sds`/DLL и метаданные профиля не изменились.
- **Автоматический проход в геймплей** (SendInput scancode через `hook_runner.py --ui-steps`):
  splash → яркость → сложность → загрузка → катсцена → бой в Chapter 1
  (скриншоты в `runs/api_43aa00a0…/`). В игровом Lua state `game.game:GetActivePlayer()`
  возвращает живого `C_WrapperPlayer` (позиция совпала с `M01Part4` в декомпилированном `M01Main.lua`).
- **API под пуппета:** `entitywrapper` = только `GetEntityByName/GUID`;
  `CreateCleanEntity` в игровых скриптах не встречается. На сцене Town Hall
  (декомпил `M01Part2Square.lua`) есть `corporal`, `williams`, `angelo`,
  `itSoldier1..N`, `sicMan/sicWoman1..N`; движение — `entity:MoveEnt(posEntity, "WALK"|"RUN" [, dir])`.
- **Отложенное выполнение — главный подводный камень:** `DelayBuffer:Insert`
  из bare-dofile скрипта принимает вставки (`ok=true`), но callbacks не выполняются;
  `createScriptInstance` (глобал gameplay state) создаёт настоящий script instance
  (`scriptId=34`), его `Init` вызывается движком — но анонимные function values
  в `DelayBuffer:Insert` тоже не срабатывают. `DelayBuffer` сериализуем
  (`__save/__load/__persist`); в игровых скриптах callbacks всегда именованные
  глобальные функции, `Insert(function…)` не встречается ни разу.
  `CommandBuffer:Insert(self, {function…}, name)` анонимные функции использует свободно.
- **Хук и потоки:** наш Lua всегда исполняется в watcher thread hook-а;
  перезагрузка скриптов — F1 (`ScriptSystem::ReloadScripts`); периодический
  игровой tick при необходимости добавляется в watcher hook-а.

### 2026-12-06 (продолжение): co-op tick + первый управляемый puppet

- **Tick реализован в hook-е** (`native_build2/dxgi.dll`, SHA-256
  `552cbd9c1f92a45789e380d61dc77cfa5c0c9421f4181d1c26442a19cb2b4a98`): watcher
  каждые 500 мс выполняет `scripts/coop_tick.lua` в live state. Это замена
  нерабочим движковым очередям (DelayBuffer/CommandBuffer из hook-контекста —
  опровергнуты в трёх независимых прогонах v1–v3: вставки ok=true, callbacks
  никогда не выполняются, даже через настоящий script instance).
- **PUPPET MILESTONE подтверждён** (`runs/puppet_836106ef8cd64cefbdda6d819cca636a/`):
  на тике 53 внешний tick-скрипт нашёл активного `corporal` и выполнил
  `SetPos=true` на `Math:newVector():set(px+2, py, pz+2)`; `new_pos` точно совпала
  с player_pos+(2,0,2), `invulnerability=true` принято. 520+ тиков без краша.
  Движок миссии затем сам переместил corporal — т.е. сюжетные NPC управляются
  сценарием, для co-op puppet нужна собственная сущность.
- **UI-проход до геймплея (итоговый, `ui_steps_puppet3.json`):** wait 12 →
  Esc x6 (скип dev-логотипов и асинхронного 2K STATUS dialog — Enter логотипы
  НЕ скипает) → wait 4 → Enter x6 (New Story → сложность → загрузка) → wait 25 →
  три цикла «wait 10 → Esc → wait 1 → Enter» (скип катсцен по рецепту владельца).
  Проваленный вариант с 2 Esc: на 27-й секунде всё ещё крутился логотип d3t,
  6 Enter ушли до появления меню — весь прогон остался в менюшном state.
- **MoveEnt подтверждён** (`runs/puppet_14db766e839c4acbb54a8393f6d2b52a/`):
  `corporal:MoveEnt(player, "WALK")` из tick → NPC дошёл до игрока (~0.6 м),
  SyncObject `IsDone=true`. Полный управляемый цикл: SetPos + MoveEnt + SyncObject.
- Дальше: собственная сущность вместо сюжетной, файловый мост Lua↔Python↔UDP
  (`io`/`os`/`package` в state есть), второй клиент по playbook
  `multi-instance-testing.md` (hard-link install per copy, single-instance
  check, pid-scoped kills) и `bots-and-playbooks.md` (боты без fake input).


### 2026-12-07: второй реальный инстанс на одном ПК (вариант B)

- **Root cause краша копий install (confirmed): отсутствие каталога `EDIT` рядом
  с `pc/`.** Копии `client_b`/`client_c` падали с int3 `0x80000003` @
  exe+0xdb6d84 через ~6.5 с (под ProcDump int3 проглатывается и игра доходит до
  CRT `abort()` → `__fastfail(7)` @ exe+0x158bc39). Бисекция: каталог exe (не
  cwd) → сам путь, не файлы → не имя/длина пути → копирование `EDIT` (53 MB,
  622 файла: profiles/, APEX/, config/, vfs.bin и т.д.) полностью лечит.
  `EDIT` содержит per-install состояние, поэтому в каждую копию кладётся
  приватная копия, НЕ junction. Фикс в `provision_client.py`; контроль
  `runs/marker_a18b396aa2a64fe39c0ceced81062700/` (client_c с EDIT): 3/3 UI.
- **Single-instance check (confirmed): mutex `Mafia2 Launcher Super Mutex`.**
  При живом A второй процесс получает `CreateMutexA` err=183 и штатно
  exit(0) за ~1 с (`runs/marker_10350e9a4adf4aabb6a5475fccf9ad41/`). В
  `isolation/src/isolation.cpp` добавлены env-gated detours
  CreateMutexA/W + OpenMutexA/W: логируют все имена; при `PROBE_INSTANCE_TAG`
  + `PROBE_MUTEX_RENAME` (подстроки через ';') имя дописывается `#<tag>`.
  Билд `isolation/build_multi/version.dll` SHA-256
  `30D8C827B5F9D906FC65E199B405D6DEBE7D55837FFB90B58D6CE8CB5D15F556`.
- **Dual menu-only (confirmed):** `runs/marker_05534d9eaf304f5b8e8b68343d1024f6/`
  (A) + `runs/marker_56ae371d2f0745acad74b1dd69a94f66/` (B): оба m0_hook=true,
  3/3 UI, профили и installed hashes чистые, Steam не нужен.
- **Dual gameplay (partial):** `runs/puppet_d2f0b2e9ad2c42fd9ffb240196cf6292/`
  (A): 14/14 UI, puppet до t570, полный run. B
  (`runs/puppet_b8485dc0de2443739f711f3ff06b860e/`): 14/14 UI, PUPPET_SET tick 78,
  PUPPET_MOVE tick 88 ok=true, но natural_exit=0xC0000005 после ~t250 (~125 с
  геймплея). **Контроль solo B** (`runs/puppet_d834d382cbda4e38848b7759ba14fb93/`):
  14/14 UI, дожил до t380, natural_exit=null — одиночный B стабилен. Причина AV
  в dual **unverified** (кандидаты: watcher-thread Lua race, интерференция
  инстансов); при повторении — ProcDump на B.
- Инструменты: `dual_menu_test.py` (два runner'а, per-instance env, staggered
  start), `path_probe.py`/`cwd_cross_test.py` (изолированные observation-запуски),
  `analyze_dump.py` + `disasm_at.py` (minidump + capstone RVA disasm).

### 2026-12-07 (продолжение): M1 — синхронизация позиции между двумя живыми клиентами

- **Файловый мост работает (confirmed):** stage `coop` в `hook_runner.py`
  (`make_coop_tick_script`) + `dual_menu_test.py --stage coop`. Общий каталог
  `D:\Mafia2DE_test\coop_bridge\dual_<ts>\` (вне redirect-roots, уникален на
  прогон). host пишет `host_pos.txt` (`tick x y z`) каждый тик; client читает,
  и на свежем host tick делает puppet-NPC `SetPos(host + 2x)`.
- **v1 (`coop_ff64d0994a8d474d8cc6dd7e083d4287` A + `coop_9086a75e4b724d4bab2454eb0cc02a34` B):
  оба выжили полный run, SYNC подтверждён:** `puppet_pos == host_pos+(2,0,0)`
  с точностью до 4 знаков на всём overlap; B продолжал читать stale-файл после
  штатного завершения A (host_tick застыл на 577). Но host-центр круга был
  захвачен на менюшном тике (player уже существует в (0,0,0)) → A гнал игрока
  по кругу вокруг начала координат, а puppet B телепортировался туда же.
- **v2 (`coop_8ca8e2f29452428ca72c7fc43219ba65` A + `coop_aff8db28ca164322945107202f135d15` B):
  мировой sync подтверждён.** Фикс: центр круга захватывается не раньше тика
  120 и никогда из нулевой позиции; client игнорирует нулевой host pos. A:
  круг r=3 вокруг реального спавна (-170,-304,-234), 580+ тиков. B: SYNC
  t80–t140, puppet_pos точно host+2x в мировых координатах. B умер с
  0xC0000028 (STATUS_BAD_STACK) на ~t146, UI 13/14.
- **Стабильность dual — главный открытый риск:** B крашится только в dual
  (v1 dual-gameplay: 0xC0000005 ~t250; v2 coop: 0xC0000028 ~t146; solo B и
  v1 coop B — полные run'ы). Гипотеза: watcher-thread Lua race (2 Гц Lua из
  watcher-потока во время стриминга/катсцен). Добавлен `dual_watchdog.py`:
  procdump64 `-e -ma` на процесс B + расстановка окон A влево/B вправо
  (950x540) через Win32 SetWindowPos.

- **v3 (`coop_8a4e7b56e6124b98ac5e1b557a968f86` A + `coop_1b3d07ac2c294af7ac04af48938ebce1` B):
  полный чистый прогон.** Оба natural_exit=null, 14/14 UI. A кружит по
  r=3-окружности вокруг спавна 576+ тиков; B SYNC t270–t350, puppet_pos точно
  host+2x в мировых координатах; после остановки A (host_tick=576 застыл)
  сюжетная миссия B вернула corporal на исходную (-180,-283,-231) — puppet
  без внешних данных не удерживается, нужен постоянный контроль или
  собственная сущность. `dual_watchdog.py` расставил окна (A слева, B справа,
  950x540) и держал procdump на B — краша не было, дамп не понадобился.
- **Итог M1 (confirmed, 3 независимых прогона):** позиция игрока A доходит до
  B за один 500 мс тик, B телепортирует puppet в мировые координаты A.
  Задержка ~0.5–1 с. Канал: файл в общем каталоге, заменяется на UDP без
  изменений ролей. Открытые риски: watcher-thread Lua race (2 краша в 4
  dual-gameplay прогонах), сюжетный NPC возвращается миссией.

- **v4 (`coop_16307c9ac3ed479392d322c3203f94df` A + `coop_9fdd331be7604eb2b0a779b9f64cc5a7` B,
  native_build3 game-thread tick): крашей нет, но sync не состоялся.**
  Оба natural_exit=null, 14/14 UI. Два независимых дефекта:
  1. A перестал тикать на ~tick 136 (~100 с uptime, за ~20 с до запуска B):
     bridge host_pos.txt застыл на 136, HOST_POS в маркере заканчивается на
     130. Solo build3 в тех же условиях круга дожил до tick 510 — обрыв
     dual-специфичен или фазовый (engine перестал вызывать lua_pcall в main
     state: пауза/катсцена — unverified до телеметрии build4).
  2. B захватил corporal на tick 32 (до геймплея): SetPos ни разу не сдвинул
     его к цели, позиции в SYNC — сюжетные, позже миссия увела NPC на
     исходную. В v3 захват был на tick 78 (геймплей) и SetPos работал.
- **native_build4 (dxgi.dll `f70457abc91db0a5f6b77c3e40930312c86661c416d3fa637fc32ab06f08de12`,
  347648 байт): гибридный тик + телеметрия.** Game-thread detour остаётся
  основным; watcher подхватывает тик, если detour отсутствует ИЛИ game-thread
  тик молчит >4 с (до первого game tick — тоже watcher). Общий re-entrancy
  guard TryBeginTick/EndTick для обоих путей. Watcher раз в 10 с пишет
  `tick diag: pcalls=... main=... gameTicks=... lastGameTickAgeMs=...
  tickFailures=... hookActive=...` — по ним видно, замёрз ли pcall движка
  или режет фильтр main state. Lua: захват puppet не раньше tick 60;
  PUPPET_MISS — если после SetPos puppet 3 проверки подряд дальше 1.5 м от
  цели, target сбрасывается и перезахватывается (cooldown 20 тиков).
- **M2 подготовка:** `coop_relay.py` (UDP send/recv поверх файлового моста)
  прошёл loopback smoke: свежая однострочная запись доходит, torn write
  отбрасывается. `dual_menu_test.py --udp` поднимает РАЗНЫЕ bridge-каталоги
  для A/B и пару relay на 127.0.0.1:<27000+ts%500>; Lua не меняется.

- **v5 (`coop_d76a40362e724580a4d431c868c0397f` A + `coop_88004cb7f45843bda4f8e39f1533fab5` B,
  native_build4 гибрид): M1 восстановлен, обрыв v4 объяснён телеметрией.**
  Оба natural_exit=null, 14/14 UI. `tick diag` A: pcalls растут (~23/с), но
  main=352 и gameTicks=135 замерзают — **движок продолжает вызывать
  lua_pcall, но НЕ с main state GetL()**: после ранней фазы весь pcall идёт
  с другими L (корутины; фильтр L==GetL() отсекает всё). Гипотеза «pcall
  прекращается» refuted; «main-state pcall прекращается» confirmed
  (runs/coop_d76a40362e724580a4d431c868c0397f/ScriptHook_suffix.log).
  Watcher-fallback подхватил после 4 с тишины: A HOST_POS дошёл до 540
  (конец run), B SYNC t240–t310 со свежими host_tick 462→532 и puppet_pos
  точно host+2x. PUPPET_MISS отработал по замыслу: после остановки A
  сюжетка увела corporal → drop → перезахват. Крашей нет — второй чистый
  dual на detour-билдах (v4, v5) против 2/4 на watcher-only.
- **Следствие для архитектуры тика:** полностью race-free тик возможен только
  на корутинных pcall (убрать фильтр L==GetL()) или через detour lua_resume;
  текущий гибрид race-free лишь в ранней фазе (~первые 135 тиков). Оставлено
  как компромисс: 2 Гц watcher-тик в поздней фазе — тот же риск, что у
  build2, но detour закрывает раннее окно стриминга, где были краши.
- **M2 (UDP) и chaos:** по repo skills coop-networking/coop-sync-testing
  транспорт проверяется с impairment: `dual_menu_test.py --udp
  --chaos-profile bad_wifi --chaos-seed N` вставляет `tools/chaos/chaos.py
  relay` между A send и B recv (A→chaos→B). Протокол absolute-pos+tick:
  loss/reorder/duplicates гасятся проверкой ht>last_htick; bit-flip
  corruption без checksum — known limitation (редкий неверный пакет
  самовосстанавливается следующим, 0.5 с).

- **v6 (`coop_a9795825987a426e8e93ec4837553f17` A + `coop_9f372a051fed4cde8a286896daa4c098` B):
  M2 UDP confirmed.** Раздельные bridge-каталоги `dual_1796618624_a/b`,
  единственный канал — UDP loopback :27124. B/host_pos.txt = точная копия
  A/host_pos.txt (tick 544), в каталоге A client_pos.txt отсутствует. B SYNC
  t240–t310, puppet=host+2x, host_tick растёт. Оба clean, 14/14.
- **v7 (`coop_ecf354afa6a14124897a46c02b06524d` A + `coop_4a141fedacba469bb0ca0fa03600d91f` B):
  UDP + chaos bad_wifi (seed 12345) confirmed.** 35±25 мс, 2 % loss,
  bursts, 2 % reorder, 0.5 % duplicates: B SYNC t230–t310 без разрывов,
  puppet=host+2x; последний host_tick 529 = финальный A tick 529. Четвёртый
  чистый dual подряд (v4–v7). Владелец визуально подтвердил M2 скриншотом:
  в B два персонажа, в A один (односторонний по дизайну M2), задержка ~1 с.
- **M3 (двусторонний sync):** `puppet_sync(remote_file, tag)` обобщён на обе
  роли: host читает client_pos.txt (маркер HSYNC), client host_pos.txt
  (SYNC), оба телепортируют puppet в remote+2x. `dual_menu_test.py --udp`
  поднимает две пары relay (host_pos A→B порт P, client_pos B→A порт P+2000);
  при --chaos-profile chaos ставится на КАЖДОЕ направление отдельно
  (recv-порты +1000). Формат client_pos.txt (5 полей) читается общим
  read_remote_pos без $ в конце. Исправлен дефект генерации: literal CRLF в
  Lua format string (syntax error) заменён на escape \n.
- **v8 (`coop_7e404e7a27a1420489a951ee8b9310f3` A + `coop_75bef66b07294d7fa2e68746a9ecf3f7` B):
  M3 двусторонний sync confirmed.** UDP :27106 (A→B host_pos) и :29106
  (B→A client_pos), раздельные bridge `dual_1796620606_a/b`. A HSYNC t490–540:
  remote_tick 267→316 (B player), puppet_pos = remote+2.0 по x точно
  (-168.248199 = -170.248199+2). B SYNC t250–320: remote_tick 472→542,
  puppet = host+2x. Финальный A tick 548 дошёл до B (client_pos.txt поле
  last_rtick=548) и B tick 363 дошёл до A. Оба clean (natural_exit=null,
  14/14 UI). Пятый чистый dual подряд (v4–v8). Асимметрия M2, которую видел
  владелец (в A один персонаж), устранена: теперь в обоих окнах по два.
- **v9 (`coop_fff824a0a37940068a018506123584b2` A + `coop_11e885708a0e4bdcb717886d849340a0` B):
  M3 + chaos bad_wifi на ОБЕИХ сторонах confirmed (seed 777).**
  :27373→:28373 и :29373→:30373. A HSYNC t490–540: remote_tick 266→316,
  puppet=-168.251205 = remote(-170.2512)+2.0; B SYNC t250–320: remote_tick
  473→543, puppet=remote+2x. Финальный host_tick 547 = финальный A tick 547.
  Оба clean, 14/14. Шестой чистый dual подряд (v4–v9). PUPPET_MISS-каскад
  после остановки A — по замыслу (сюжетка уводит corporal, M4 должен дать
  собственную сущность вместо сюжетной).
- **M4 подготовка (собственная сущность):** `game.game:CreateCleanEntity`
  (C_ScriptWrapperGame) — C-функция exe+0xC706E0 (func_va 0x140c706e0,
  name_rva 0x18d2c38 из `local/mafia2de/derived/lua_api_exe.json`). В игровых
  Lua-скриптах вызовов НЕТ (lua_scripts_all.json / lua_api_calls.json).
  Ghidra: `D:\Tools\ghidra_12.1.4_PUBLIC`, проекты `D:\Mafia2DE_ghidra`
  (Mafia2DE_stage1/2/3.gpr).
- **M4 RE (Ghidra headless, проект Mafia2DE_stage2, программа
  `Mafia II Definitive Edition.exe`; скрипты `m4_ghidra/DecompileAt.java`,
  `ReadRtti.java`):** `CreateCleanEntity` = exe+0xC706E0
  (`decompile_cleanentity_s2.log`). Сигнатура Lua:
  `game.game:CreateCleanEntity(C_LuaVector pos, integer, bool, bool, bool)`.
  arg2 читается как `C_LuaVector` через FUN_1407b3dd0 (НЕ строка!); arg3 —
  lua_isnumber/lua_tointeger; args 4–6 — lua_type==LUA_TBOOLEAN +
  lua_toboolean; ошибки через luaL_error. Ядро FUN_140c7bfa0: выделяет
  0x140 байт, конструктор FUN_140df1760 (vtable 0x1418ea630, класс
  `C_CleanEntity` по строке 0x1418ea460; FUN_1403b99f0(this,0x72) —
  вероятный class-id 114), int → поле +0xB8, три bool → биты 2/4/1 флагов
  +0xA8, pos → +0xD8/0xE8/0xF8. Результат пушится в Lua как
  **C_WrapperCleanEntity** (строка 0x141896c98, регистратор 0x1410b0c60).
  MSVC RTTI у vtable нет (qword перед ней = 0x72, не locator) — движковая
  своя система классов. В игровых скриптах вызовов CreateCleanEntity НЕТ
  (проверено и по bytecode-строкам всех распакованных .lua); функции
  `PrepareCleanEntity` (ControlShop) / `CleanCleanEntity` (Italy_09) —
  другое (GetEntityByName/очистка). Семантика int и трёх bool — unknown,
  будет probe в игре (stage m4, параметры 0,true,true,true).
- **v10 (`coop_58e4db4744b044c482da75c8758c9308` A + `coop_c1436cd233ed4136b39b783c3d7de27b` B):
  M3 + chaos HELL на обеих сторонах confirmed (seed 4242, `dual_1796623743_a/b`,
  :27243/:29243).** Профиль hell: 200±150 мс, 8 % loss, 10 % reorder, 5 % dup.
  Фактически в логах `chaos_host_pos.jsonl` / `chaos_client_pos.jsonl`:
  host_pos 546 пакетов — 438 fwd / 107 drop (78 burst, 29 loss), 23 dup,
  задержка 1–350 мс (mean 180); client_pos 362 — 287/74, 15 dup. B пережил
  ранний PUPPET_MISS (t246) → перезахват t267, дальше SYNC t270–360:
  remote_tick 490→546, puppet=remote+2x. A HSYNC t490–540: remote_tick
  268→318. Финальный host_tick 546 = финальный A tick 546. Оба clean,
  14/14. Седьмой чистый dual подряд (v4–v10). Синхронизация пережила ~20 %
  потерь и 180 мс задержки — при 2 Гц тике и absolute-pos протоколе это
  ожидаемо, но зафиксировано как стресс-факт.
- **M4 solo-probe (`m4_24d34d7a9497466aa3d2b685ddd52cf0`, marker_observed.log):
  `CreateCleanEntity` — ТУПИК для human-puppet (confirmed).** Вызов
  `game.game:CreateCleanEntity(vec,0,true,true,true)` в gameplay (tick 90,
  player на -170,-304,-234) вернул `ok=true type=userdata
  val=C_WrapperCleanEntity`, без crash. НО: `GetPos=0,0,0` и `IsActive=false`
  на всём прогоне (tick 90→360). У C_WrapperCleanEntity нет __cindex-методов
  (только __index/__pindex), в отличие от C_WrapperHuman (200+ методов, полный
  дамп в том же логе). Ghidra: ядро FUN_140c7bfa0 ВЫЗЫВАЕТ vtable+0x20
  (Activate=FUN_140e0c9f0), который создаёт world-объект 0x80 байт в поле +0xb0
  с ДРУГИМ vtable 0x1418ea430 (FUN_140df1960) — это лёгкий служебный объект, не
  human с моделью. Вывод: `CleanEntity` = служебная/триггерная сущность (ср.
  `cleanShopName` в ControlShop), НЕ визуальный персонаж. Для puppet не подходит.
- **M4 RE: прямой Lua-фабрики human НЕТ (по используемым вызовам).** В
  lua_api_calls.json среди game.game.* нет CreateHuman/SpawnHuman; human'ы
  берутся через `game.entitywrapper:GetEntityByName(name)` (16571 вызовов) или
  GetEntityByGUID. `GetEntityIndexed(name,i)` в FRHelp.lua:1448 — НЕ нативный
  enum, а Lua-helper `GetEntityByName(string.format("%s_%02d",name,i))`, т.е.
  перебор поимённых сущностей с суффиксом _00/_01. Глобального перебора всех
  сущностей в Lua нет. Human.Spawn (0x1410a4700) — no-arg респавн СУЩЕСТВУЮЩЕГО
  wrapper (FUN_1410d0de0), не фабрика. Следующий probe (m4b): дамп ЖИВОГО
  registry game.game/traffic/sds + все C_Wrapper* классы + _G Create/Spawn/Human
  — ищу фабрику, зарегистрированную, но не используемую в миссиях (как
  CreateCleanEntity).
- **M4b registry-enum (`m4_5dceb09e5aac4b9b9e7d5403b2e9a48e`, marker_observed.log):
  в Lua НЕТ human-фабрики (confirmed по живому registry).** Дамп показал 178
  C_* классов. Полный __cindex game.game (C_ScriptWrapperGame, 44 метода):
  единственные Create* — CreateCleanEntity, CreateBlocker,
  CreateAmmo/Food/Script/Suit/WeaponActorAction(+Box). НИКАКОГО
  CreateHuman/SpawnHuman/CreateActor/Clone. game.traffic
  (C_ScriptWrapperTraffic): Populate, SwitchGenerators, OpenSeason/CloseSeason,
  SetFarAmbientRadius, SetNumCars, DespawnPolice, PoliceReinforcements —
  управление безымянной популяцией, не создание конкретного human.
  game.entitywrapper (C_WrappersList): ТОЛЬКО GetEntityByName/GetEntityByGUID.
  game.sds: LoadCityPart/LoadCityShop/ActivateStreamMapLine/
  GetSyncObjectFor(Un)LoadSDS. _G factory-like: лишь createScriptInstance(Name).
  Вывод: human'ы существуют только из SDS-ресурсов и доступны по имени/GUID;
  создать нового human из Lua нельзя. M4 требует либо НАТИВНОЙ фабрики human
  (расширение hook), либо ambient-puppet по имени, либо принять corporal
  (works в живой сессии v8–v10, уводится миссией только после остановки host).
- **M4 RE: EntityManager и нативный перебор сущностей (всё из Ghidra, stage2).**
  Глобальный EntityManager = DAT_141caf788 (runtime-указатель; WRITE при init в
  FUN_1403dd280 / FUN_1403e0150; READ из ~30 систем). Декомпиляция
  FUN_1410c7070 (C_WrappersList::GetEntityByName): имя → FNV64 → кэш-вектор
  пар {hash,wrapper*} в [+8,+0x10) с binary search; при промахе — vtable+0x40
  менеджера (FindEntityByName) → CreateWrapper FUN_1410cdc90 → вставка в кэш.
  FUN_1403e92a0(em, id) = GetEntityById: FUN_1403e1c90(em+8, id>>8), т.е.
  id = slot<<8 | флаги. Layout entity-table (FUN_1403e1c90): em+8 → указатель
  на { *base = short buckets[4096] (hash slot & 0xFFF); base[1] = chains[]
  по 8 байт {int32 slot; int16 next; ...}; base[3..4] = fallback-список;
  base[6 + i] = entity* массив, параллельный chains }. Перебор: buckets →
  chains {slot,next} → entity = entities[i]. class-id байт на entity+0x24
  (0x72=CleanEntity confirmed, 0x5f='_'=player в FUN_140ff46c0, 0xe/0x10=car).
  CreateWrapper FUN_1410cdc90: по class-id ищет factory в дереве
  DAT_14313c8b8 (r/b tree {classId→WrapperFactory}), вызывает factory->Create
  (vtable+0x10), привязывает entity, возвращает wrapper; далее Lua-push через
  wrapper vtable+0x20. План M4-native: добавить в hook Lua-C-функцию
  coopEnumEntities() — перебор EntityManager, группировка по class-id,
  обёртка sample'ов через FUN_1410cdc90; HUMAN_ID определяем фактически из
  classname обёрток, затем возвращаем ambient human'ы как C_WrapperHuman.
- **M4c native enum (`m4_9287c1a0d15c462e98c6dcf96b8feb15`) — перебор работает
  без crash (confirmed).** `coopProbeEntities()` из native_build5
  (`f54de0a7…9b2a`, 348160 байт) прошёл живой EntityManager и записал **997
  сущностей / 25 class-id** в `em_stats.log`: 0e×116, 10×1, 14×118, 15×13,
  16×13, 17×1, 24×130, 25×1, 26×6, 27×163, 29×66, 33×70, 37×42, 38×24,
  3f×7, 41×1, 42×47, 47×70, 49×9, 62×66, 64×5, 65×5, 67×2, 6c×13, 6e×8.
  Прогон 14/14 UI, profile/protected hashes unchanged; returncode 1 — плановый
  kill runner'ом, natural_exit=null. В этом списке нет ранее найденного в коде
  player class-id 0x5f; причина unknown, а не доказательство отсутствия игрока.
  Sample pointers действительны только внутри того процесса. Следующий M4d
  заново перечисляет manager непосредственно перед каждым `coopWrapSample(cid)`
  и читает classname/GetPos у полученной Lua-обёртки; результат ещё не получен.
- **M4d wrapper identification (`m4_cad7e9173d4d4e4ba8712abbff33d0bb`,
  native_build5 `c2c8e4cfcfd6bd66916909d2edbfe31c54cc1ea32915af52e5d312b0ac8af211`,
  350208 байт) — CreateWrapper+Lua-push работают (confirmed).**
  `coopWrapSample(cid)` прошёл все 25 class-id без native crash. Карта
  классов исправлена живыми обёртками: **0x0e = C_WrapperHuman** (116
  кандидатов в M4c), **0x10 = C_WrapperPlayer**; старое предположение
  «0x0e/0x10 car» опровергнуто. Остальные: 0x14 CrashObject, 0x24 Item,
  0x26 Door, 0x29 Sound, 0x37 Frame, 0x38 ActorDetector, 0x3f Blocker,
  0x41 StaticWeapon, 0x42 Particle, 0x47 LightEntity, 0x49 Cutscene,
  0x67 DamageZone, 0x6c ActionPoint, 0x6e FramesController (GetPos=nil).
  CreateWrapper=null (нет factory, не crash): 0x15, 0x16, 0x17, 0x25, 0x27,
  0x33, 0x62, 0x64, 0x65. Прогон 14/14 UI, protected hashes unchanged,
  returncode 1 — плановый kill. Один failed run до этого
  (`m4_a1320034a20d4d4a9c6098bc7d2d1a4e`): движок переоткрыл Lua state по
  ТОМУ ЖЕ адресу, pointer-watcher пропустил переход и `printToLog` стал nil;
  в `ScriptSystem::RunTickScript` добавлена однократная ре-регистрация
  функций после первой ошибки текущего state (повторные ошибки по-прежнему
  отключают тик). Следующий прогон прошёл полностью. Остаток M4: выбрать N-ю
  human-сущность 0x0e (не story), проверить SetPos-удержание, подключить к
  puppet_sync, solo+dual.

---

## 2026-12-08: M4 complete — non-story human puppet, dual UDP sync, clean host-stop

Full evidence: `local/mafia2de/m0/hook_m0_20261206/M4E_RESULTS_20261207.md`; handoff
with the owner-decision stop: `M4_HANDOFF_20261207.md` (same directory). Note: the live
ScriptHook-track numbering (M0 hook, M1 position sync, M2 UDP, M3 bidirectional sync,
M4 own puppet) differs from the Phase 4 plan's M0-M5 above; this entry uses the live one.

- **M4e diagnostic (`m4_9ae7775d913c40e9bc3a6720698169c2`, 320 s):** new native
  `coopWrapEntity(cid, ordinal)` (fresh EntityManager walk per call, guards, no cached
  pointers) returned 40 human wrappers; story-guid exclusion left `M4_POOL n=4`.
  Candidate ord=11 guid=187918 (non-story, 9.2 m from the player): two 30-tick SetPos
  holds (hold #1 dist=0.000; hold #2 maxdrift=0.795, non-growing), `M4_CONTROL_OK
  sc=false` — ScriptControl was NOT needed. Observe to tick 540 with `story_now=false`:
  the mission never reclaims the entity.
- **Solo stability (`coop_fcd87951017f4039b7fedade7c3c6d0e`, 340 s + `solo_peer.py`
  fake remote):** `COOP_PUPPET_M4 ord=29 guid=184078 tick=100`; puppet_pos ==
  remote_pos+2.0 x on every HSYNC line (ticks 100..580), including the host circle;
  0 PUPPET_LOST/MISS/IOERR/*_ERR; no legacy story-NPC fallback.
- **Dual A+B UDP + host-stop (A `coop_e5677758768f45389f253458b4a0acc5`, B
  `coop_8d492d48ae64403a989f62380d549ed5`, staggered 120 s, 330 s each):** both sides
  captured `COOP_PUPPET_M4 ord=11 guid=187918 tick=130` (the same ambient human in two
  independent worlds); B tracked the moving A player and A tracked B with exact
  remote+2.0 x on every SYNC/HSYNC line. Self-healing on A: `PUPPET_MISS tick=452`
  (the ambient AI resumed walking after ~160 held ticks) -> `M4_BLACKLIST` -> recapture
  `ord=8 guid=182286 tick=473` -> sync continued, no recapture cascade. After A stopped,
  B kept the puppet at the last position for >100 ticks with 0 errors, 0 recaptures and
  no mission reclaim. All runs: UI 14/14, original profile and protected hashes
  unchanged, tickFailures=0.
- **DLL:** `native_build5/dxgi.dll` SHA-256
  `cdabf3bceeb8d11d1bf06048e342537794341e0223a66ab9c042dbf8356fee87` (352768 bytes).
  `PUPPET_MIN_TICK=90`; an empty candidate pool now causes up to 4 rescans, the legacy
  story fallback only after `M4_CAPTURE_FAILED`.
- **Open (not M4 blockers):** ambient AI can resume walking after minutes of holding
  (handled by MISS->blacklist->recapture); the ScriptControl string argument's semantics
  remain unknown and unused; M4-puppet sync was NOT re-run under chaos (M3 chaos v9/v10
  covered the same wire protocol with the story puppet); B pauses when its window loses
  focus after A dies.
- **Next (owner decision pending, no milestone started):** complete Stage 2 of
  `playbook/how-coop-mods-work.md` — facing, locomotion animation, interpolation, with
  `tools/animcheck` oracles — then Stage 3 authority/combat. The M4-puppet sync is still
  2 Hz teleports at remote+2.0 x without rotation, animations or interpolation.

## M5a discovery — facing + native locomotion (2026-12-08)

Local evidence: `local/mafia2de/m0/hook_m0_20261206/M5_RESULTS_20261208.md`, runs
`m5a_29c781a11c9c4bb899432cf55853017d` (run 1) and
`m5a_dd36bc4bfad1470f96173b46c4cc5a44` (run 2). Same DLL as M4
(`cdabf3bceeb8d11d1bf06048e342537794341e0223a66ab9c042dbf8356fee87`). Both runs:
UI 14/14, unique marker confirmed, original profile and exe/`ingame.sds` hashes
unchanged, no Lua errors, probe reached `M5A_DONE` and kept observing.

- **`angle_between()` fixed + real game-Lua regression.** The old code indexed the
  first return of `norm2d()` as a table (Lua 5.1 multiple returns are not a table);
  fixed to capture `(nx, ny, axis)` separately, with type/nil/zero-length/axis-mismatch
  guards and a clamped `acos`. Up-axis tie-break now favours Z (axis vectors gave 0°
  instead of 90°). Offline regression runs the EXTRACTED helpers through the real game
  Lua (`luahost32.exe` + `Lua_ReleaseDLL.dll`), not a Python port: 0/90/180°, clamping
  (`±1.00000001`), nil/zero/malformed vectors, and the `rot_dir` Z-up convention
  (+X → −Y, pinned, unchanged). Late-init regression covers the run-1 `S.m4=nil` bug
  (init now fires at tick>=90 when `S.m4==nil`; asserted inside the fake
  `coopWrapEntity` callback because the script top-level-returns without a candidate).
  Suite: `offline/hook_runner_tests15.json` passed.
- **CONFIRMED facing (run 1, `ScriptControl(false)`).** Four absolute `SetDir` targets
  (base rotated 90° each) measured by a following `GetDir`: `err_deg=0,0,0,0`,
  `M5A_FACE_DONE measured=4 pass=4 tolerance_deg=5`. `pcall ok=true` alone is never
  counted as proof. This is the first measured `SetDir` confirmation on an ambient
  human.
- **CONFIRMED native locomotion (run 2, `ScriptControl(true,'DesireMainScript')` +
  unit dir).** `MoveVec(target, style, unit_dir)` 4-arg, 4 units, both styles.
  WALK measured `travelled` 0.389→4.207 over 7 ticks then flat, `remain=1.041`, sync
  object `IsDone` false→true at tick 11 and stays true. RUN 0.606→4.041 over 4 ticks,
  `remain=0.604`, `IsDone=true` from tick 5. No overshoot, no stuck sync object. The
  per-tick `travelled` delta differs (WALK ~0.6–0.84, RUN ~1.1–1.8 on acceleration) —
  a MEASURED speed difference, so `style` genuinely drives native locomotion. Arrival
  stops ~1 unit short of target (game arrival tolerance, not a probe defect).
- **Facing did NOT reproduce under continuous `ScriptControl(true)` (run 2):**
  `measured=4 pass=2` (i=1,2 err 0; i=3 err 9.36; i=4 err 134.42) vs 4/4 in run 1.
  Observation, not cause: with scripted control held on, measured `GetDir` diverges on
  later turns. Cause UNKNOWN (candidates: AI desire over scripted control, or measuring
  before the turn settles). Implication for M5b: re-apply facing every tick, or don't
  hold `ScriptControl(true)` continuously.
- **`ScriptControl` semantics confirmed three ways.** M01 shipped scripts call
  `ScriptControl(true,'DesireMainScript')` immediately before scripted movement
  (lines 1122/1218) and `ScriptControl(false,...)` when returning the actor to AI
  (906–909/1285–1286). Decompiled `FUN_140dccd70` packs the bool WITHOUT inversion.
  And run 1(false)=MoveVec FAILED vs run 2(true)=MoveVec CONFIRMED is a direct A/B.
- **MoveVec overload chain (read-only stage2).** 2-arg `0x1410bba00`, 3-arg
  `0x1410bbf90`, 4-arg `0x1410bc040`, 5-arg `0x1410bc120`; 3→`FUN_1410ccaa0`→
  `FUN_1410cc9e0`, 4→`FUN_1410cc9e0`, both converge in the shared impl
  `FUN_1410cca10`. `ScriptControl` and `MoveVec` both address the SAME
  `param_1[2]+0xf0` human script-controller — which is why MoveVec only runs after
  `ScriptControl(true)`.
- **Animation oracle disproved for two proxies (decompiled, not guessed).**
  `AnimIsFinished` (`FUN_140dadc20`) returns 1 when `*(ctrl+0xe0)==0` (no active
  scripted AnimPlay node); locomotion uses a state machine, not an AnimPlay node, so
  it reads `true` throughout MoveVec — NOT a locomotion oracle. `GetPhysState`
  (`FUN_140da7560`, virtual `+0x1a8`) is physics ground-state; idle/WALK/RUN all
  returned 0 (on ground) — does not distinguish locomotion. `0x140dff050` is a
  debug/save serializer (`CameraPos`/`DoorName`/`HumanAnimationName`/... via virtual
  property getters), not a live current-animation getter.
- **M5a net:** native facing (SetDir→measured GetDir) and native locomotion
  (MoveVec WALK/RUN→measured position+IsDone) are CONFIRMED but under different
  ScriptControl configs. Open for M5b: stable facing under scripted control,
  game-thread interpolation (watcher ~2 Hz is race-prone), and a real animation
  oracle (bones/pose probe or an in-object field; current-animation name still
  UNKNOWN). M5b/M5c/M5d not started.

### M5b solo closed-loop drive (2026-12-08/09, in progress)

Same non-story ambient puppet (`ord=11`) in M5a and every M5b run; same DLL.
Phases: settle (one SetPos next to the player) → face (4 commanded headings,
measured by later GetDir) → track (waypoint MoveVec) → idle (drift) → negctl
(mutation twin: drive fully disabled) → done. All motion in track is native
MoveVec, never SetPos.

- **Facing CONFIRMED every run:** 4/4 commanded headings measured via GetDir
  (err 0 deg), including per-tick SetDir under continuous `ScriptControl(true)`
  (run 4). negctl VALID every run (0 displacement with drive off); idle drift 0.
- **MoveVec signature decompiled (not guessed):** 4-arg `0x1410bc040` parses
  arg2=target (`C_LuaVector`; a non-vector arg silently becomes (0,0,0)),
  arg3=style string→enum `FUN_1410bf470` (NONE=-1, BREATH=0 default, STEP=1,
  WALK=2, RUN=3, SPRINT=4, END=5), arg4=dir. Real impl `FUN_140dc9200` always
  builds a move-to-target task; dir is optional (`has_dir` flag). The dir
  steering mechanism is UNKNOWN (task Update not a recognised Ghidra function
  read-only).
- **Isolation matrix (track failures runs 1-5):** m5a=dir+target-ahead → stops
  on target; run2=dir+target-sideways → drifts to the ambient-AI goal; run3/4=
  no-dir → drift; run5=no-dir+face-first → drift. The actor always drifts to a
  FIXED ambient-AI goal (DesireMainScript), not randomly. Conclusions: the dir
  argument is REQUIRED to suppress the ambient AI, and the target must be AHEAD
  of facing at issue time.
- **Run 6 (face-then-move + 4-arg dir): first measured waypoint arrivals** —
  wp1 REACHED 0.781 m, wp2 REACHED 0.215 m (WALK, dot 0.995/1.000). But the
  face-first wait ticks between waypoints opened an AI window: the actor ended
  up ~49 m away, and MoveVec issued at ~50 m returned `IsDone=true` INSTANTLY
  with no motion. A bolted actor cannot be recovered by MoveVec.
- **Run 7 (zero AI window, any-dot issue) confirmed the mirror condition:**
  wp2 issued at `dot=-0.183` (target BEHIND facing) → instant AI takeover,
  actor bolted to ~55 m and froze; every later MoveVec at 51–65 m returned
  IsDone with zero displacement. reached=1/5. First attempt of run 7 died in
  the engine during scene load (tick pcalls=0, not the Lua drive) — retried.
- **Oracles:** `reached` counts ONLY measured arrival (`d<=1.0 m`), never
  `IsDone` (run 2: done at dist 64+; runs 6/7: instant done at ~50 m with no
  motion). Waypoints advance on measured arrival or timeout only. Run 8 adds a
  fail-fast abort at d>20 m (a bolted actor is unrecoverable).
- **Run 8 (straight-ahead legs + per-tick SetDir): reached=0 (abort).** wp1
  issued at `dot=0.997`: the actor walked to 2.35 m, then the ambient AI
  snatched the body mid-stride (`IsDone=false` throughout) and ran it NW at
  ~5 m/s. **Run 9 (no per-tick SetDir): reached=0 (abort).** The actor hovered
  ~2.7 m off target, dashed, OVERSHOT it at 5 m/s and kept running (not toward
  the NW AI goal — simply past the target). Per-tick SetDir was NOT the cause.
- **Root-cause (owner-confirmed): the ambient puppet keeps its live game AI
  (DesireMainScript + reactions) regardless of `ScriptControl(true)`/MoveVec.**
  The owner independently sees the co-op puppet flee when story shooting
  starts. The fix is to SUPPRESS the puppet AI, not to overpower it with
  MoveVec.
- **AI-suppression API (game wrapper dump + read-only decompile):**
  `GetReactions()`->string, `GetAIType()`->number, `Forget()` no args,
  `SwitchFarAmbient(bool)`, `SetAIVision(bool,num,num)`,
  `SetReactions(arg2,bool,bool)`; also `EscapeMode()`, `PanicRunAway`,
  `Wander`, `InitializeAIParams`, `SetAggressivity`. Run 10 diagnoses the
  puppet AI state and tries `Forget` + `SwitchFarAmbient(false)` +
  `SetAIVision(false,0,0)` in settle, re-reading the state after. Wrapper
  addresses from string xref + registration-pair dump (`m5_ghidra/`).
- **Run 11 (native input-controller probe) CRASHED `0xC0000005`.** build6 added
  `coopMakeController(cid, ordinal, type)` calling `FUN_140e003f0(entity, 3)`
  to bolt an input controller onto the ambient human. The game died inside the
  native call (marker stops after `M5B_AI after`, `M5B_MAKECTRL` never logged,
  em_stats `ctrl_before=0x0`). **An ambient human cannot be turned into a
  player by attaching a controller.** Hygiene clean up to the crash (UI 13/14,
  profile/hashes unchanged). Negative result kept, not deleted.
- **Owner directive (second-player research):** the second player must be a REAL
  player entity (Vito), a copy of the first player but a separate entity — NO
  NPC model, NO NPC AI. Not "ambient human + silence its AI".
- **Run 12 (read-only player/human structural diff, build7 `8fe483e5…`).** Added
  `coopInspectPlayer()` (walks GetActivePlayer) + `coopInspectEntity(cid,ord)`;
  no writes, no creation, no crash (returncode=1, UI 13/13, hygiene clean).
  em_stats, same tick/scene:
  - **Player: cid=0x10, vtable=0x14184c060, ctrl(+0xf10)=0x6fc82998.**
  - **Human:  cid=0x0e, vtable=0x1418e5188, ctrl(+0xf10)=0x0.**
  - Both have an AI controller at +0xf0 with `*(ai)=entity` back-pointer.
  - **Player is a DISTINCT class (0x10), not human (0x0e)** — different vtable,
    different +0x28. This is the root cause of the run 11 crash: the
    controller/`C_WrapperPlayer` APIs are class-0x10 APIs.
- **Player vtable xref + dump (read-only `m5_ghidra/find_player_ctor`):**
  constructors writing vtable `0x14184c060` are **FUN_1400b9ea0 / FUN_1400b9160**.
  Player and human vtables share the base-class slots (+0x08/+0x10/+0x18/+0x48/
  +0x50/+0x58/+0x68/+0x70/+0x80/+0x88/+0x90/+0x98 identical) and differ at
  +0x00/+0x20/+0x28/+0x30/+0x38/+0x40/+0x60/+0x78 → player is a subclass of the
  same actor base, overriding the AI/control virtuals.
- **Player-spawn RE (read-only `decompile_player_ctor`/`_spawn`/`find_player_factory_callers`):**
  constructor `FUN_1400b9160` calls base `FUN_1403b99f0(param_1, 0x10)` (cid=0x10
  confirmed in code). Factory `FUN_1400bf4c0` = `operator new(0x528)` + ctor →
  **player entity is 0x528 (1320) bytes**. Factory is reached ONLY via data-table
  pointers `0x1431a4294` (factory-by-cid) / `0x141c27db8` (class registration), no
  direct call → classic EntityManager `factory[cid]()` + register. **A real second
  player = `EntityManager.createEntity(0x10, pos)`; its exact signature is NOT yet
  decompiled** — `find_create_entity` found **no xrefs to the factory-table entry
  0x1431a4294** (the table is unmarked in Ghidra), so the remaining read-only
  routes are an EntityManager vtable dump (needs one more in-game inspect) or a
  string search for the spawn API; scope expansion stopped pending the owner.
  A bare `new Player()` gives a C++ object but NOT a live (updated/rendered)
  entity. UNKNOWN whether a second class-0x10 entity conflicts with the single
  active player and whether its player-mode AI idles without local input (the
  ideal puppet) — only an in-game test can tell, and that is a separate
  sub-milestone with crash risk (cf. run 11). No blind game calls; the go/no-go
  is the owner's decision.
- M5c/M5d not started. Production coop stage unchanged (2 Hz SetPos teleport
  sync). No PR, no next milestone without the owner's decision.
- **M5b.1 EntityManager/Player factory RE — complete (2026-12-10, static-only
  `em_stage13…43`; no game runs, no native calls).** The older "Player-spawn RE"
  bullet above is superseded by the corrections below but kept as history.
  - **Factory registry is a global singly linked list `DAT_141cae228`** of static
    class descriptors `{next, +0x08 cid, +0x10 FNV-1a(name), +0x18 entity
    factory(), +0x20 property deserializer, +0x28 align helper, +0x30 magic
    0x12345678}`; registrar `FUN_1403b6fc0` (dedup by cid/hash, priority insert),
    ~48 static initializers (Player: `FUN_14002e6c0`, descriptor `0x141c27da0`).
  - **`FUN_1403a4de0(int cid)` is the entity factory dispatch**: linear cid match,
    `desc->factory()` with 0 args, returns entity/0; 16 code callers. By-name
    variant `FUN_1403a4ac0` dispatches the property deserializer (save restore).
  - **Canonical first-player creation**: game-open `FUN_1403efe50` (after
    ingame.sds load) → `FUN_1403ddda0(gameMode)`: load `/sds/player/<model>.sds`
    + world object (`FUN_1403f0fb0`) → `FUN_1403a4de0(0x10)` → flags `+0x28`
    (`&=~0x40`, `|=0x10000`) → name hash (`FUN_1403b9570`) → virtual `+0x160`
    attach world object (`entity+0x78`) → resource id (`FUN_1403e9350`) →
    virtual `+0x18` Init (`FUN_140dac9c0`, health=100).
  - **Player ctor chain (all bodies confirmed)**: `FUN_1400bf4c0` factory =
    `new(0x528)` + `FUN_1400b9160` (vtable 0x14184c060) → Human `FUN_140d712e0`
    → Actor `FUN_140d730b0` → GameObject `FUN_14039a7e0` → **Entity base
    `FUN_14039b710`, which itself assigns the serial (`DAT_141c2d450++`, wrap
    0x1000000→0x1000), packs `+0x24=(serial<<8)|cid` and calls manager
    `+0x08` register** — the factory returns an already-registered entity.
  - **EntityManager**: instance `DAT_141caf788` (0x2c0f0 bytes, hash storage
    0x1000 buckets + 6000 direct slots + overflow vector), **active manager
    pointer `DAT_141cae1d8`** (set by base init `FUN_14039c1e0`, cleared by
    `FUN_14039e7d0`); vtable 0x14186f360: +0x08 register, +0x10 unregister,
    +0x18 rename, +0x20 remove-named, +0x28 count, +0x30 by-index, +0x38
    by-handle, +0x50 broadcast to listeners, +0x58 add-listener. Lifecycle
    events via +0x50: 1 create, 2 destroy, 0x40/0x80 deactivate/activate,
    0x100 name.
  - **Player virtual +0x20 `FUN_1400c2510` = "become THE active player"**:
    writes `DAT_141ca1de0 = entity` (its only writer), binds HUD
    (`DAT_1431355c0`), camera/controls (`DAT_143139ad0`), input
    (`entity+0x428`), fires gameplay event 0x66. The canonical spawn path does
    NOT call it; generic spawn helpers `FUN_1400b81f0`/`FUN_1400b82b0` DO — they
    are unsafe for a puppet as-is.
  - **Second class-0x10 entity**: nothing in the manager forbids it (storage is
    serial-keyed); the "one player" rule lives in the game-mode object
    (`gameMode+0x20` guard) and the activation singletons. Whether an
    unactivated second Player renders/ticks/runs AI is UNKNOWN — in-game test
    only, separate sub-milestone with crash risk (cf. run 11). Owner decides.
  - **CORRECTIONS to the earlier bullet (old text kept):** `0x1431a4294` is
    `.pdata`, not a factory table (real registry = the linked list above);
    `FUN_1403b99f0` is NOT a base ctor, it only writes the cid low byte of
    `entity+0x24`; there is no single `EntityManager.createEntity(0x10,pos)` —
    use `FUN_1403a4de0(cid)` plus the post-ctor steps of `FUN_1403ddda0`; a bare
    `new Player()` IS manager-registered by its base ctor (but still needs
    world-object/resource init to be renderable); BST `DAT_141c9bc68` +
    `FUN_140766530` are the component registry, unrelated to entity factories.
  - Detailed 9-section report (addresses, pseudocode, evidence lists):
    `local/.../hook_m0_20261206/M5B1_ENTITY_MANAGER_20261210.md`; raw decompiler
    output `local/.../m5_ghidra/em_stage13…43.log`.

### M5b.2 second-Player spawn: stage A + read-only preflight (2026-12-10)

Owner's full task text received (stage B items 6-13 now complete). Stage A
closed statically (`em_stage36/44/45/46/47/48/49/50/51/52/53/54`), plus one read-only
runtime preflight run. Spawn itself is NOT run - the plan stops at
`M5B2_SPAWN_PLAN` and waits for explicit owner approval.

- **Canonical spawn `FUN_1403ddda0` fully decoded** (em_stage36): guard
  `mode+0x20 == 0` (fires only when the game mode has NO player); model/
  MissionPackId/EntityDataStorage resolution from the profile mission tables
  with "VITPRA" defaults; `FUN_1403f0fb0(mode, model)` one-shot SDS load;
  factory `FUN_1403a4de0(0x10)`; flags `&= ~0x40` then `|= 0x10000`; mission
  pack from SDS wrapper `+0x218` into `entity+0xa0`; conditional re-handle
  `FUN_1403b91c0` (only when `mode+0x48 != 0` - re-serial helper, call site
  passes an unresolved second argument: SKIPPED in the plan, fresh serial from
  the ctor is already unique); name hash `FUN_1403b9570(entity, name)` (hash
  via `FUN_140a76940`, EM+0x18 reindex, event 0x100 - NOT plain FNV-1a-64);
  template-side setup (name, zeros at +100/+0x74/+0x84, `FUN_140702510(t,2)`);
  virtual `+0x160` attach; resource lookup `FUN_1403e9350(*(DAT_141caf760+0xa0),
  0x10, storageName)`; virtual `+0x18` init `FUN_140dac9c0`. NO `+0x20`
  activation in this path (the generic helpers `FUN_1400b81f0`/`FUN_1400b82b0`
  DO call it - still banned for a puppet).
- **Virtual +0x160 `FUN_1403b91b0` is a 9-byte setter**: swap `entity+0x78`
  with the argument, return the old value. Player and Human share it.
- **EM+0x18 rename `FUN_1403fbca0` duplicate path is benign** (em_stage49):
  on a name-hash collision both entities are appended to a duplicates vector
  at `EM+0x2c0d8` (`FUN_1403dee10`); the existing entry keeps the name slot.
  The plan still gives the second Player its own name ("coop2") to keep the
  duplicates list empty and to get a script-side handle.
- **Player dtor chain FULLY audited** (em_stage50-54): `FUN_1400baea0` →
  Player `FUN_1400b9ea0` (input binding `+0x428`, `+0x518`/`+0x508`/`+0x520`)
  → Human `FUN_140d75010` (slot index `+0x19c`, sub-objects) → actor
  `FUN_140d76150` (sub-objects `+0xb8..+0x138`) → entity `FUN_14039cf60`:
  **the ONLY `+0x78` access in the whole chain is gated on flags bit 0x800**
  (`if (world && (flags & 0x800)) { FUN_14070f880(); world=0; }`) - the
  planned second-Player flags keep 0x800 clear (assert before destroy; the
  live active player's flags 0x59021 also lack it), so the shared template
  is never released → root `FUN_14039dde0` (listener/component cleanup,
  EM+0x20 remove-named + EM+0x10 unregister). Canonical destroy
  `FUN_1403b7750`: EM broadcast 2, `flags |= 0x400`, `+0x28` deactivate only
  when flags bit5 set (second Player never activated - skipped), then the
  deleting dtor above. Delete operator `FUN_1400ab050` is null-safe.
- **Read-only runtime preflight run** `runs/m5b2_db52d63bb44f40c184c0e060997e76e5`
  (new native `coopSpawnPreflight`, pure memory reads, 3 probes at ticks
  90/140/190, UI 14/14, profile + installed hashes unchanged, planned kill):
  live values at gameplay - mode=0x74ffb28, wrapper `/sds/player/vitvop.sds`
  missionPack=0x6, model "VITVOP", player vtable 0x14184c060, flags 0x00059021,
  nameHash 0x332cf0527b968501, **`player+0x78 == mode+0x28` (shared template,
  same=1 - actor-activation render-instance replacement does NOT happen in
  gameplay; render-create gate `DAT_141c2c3c8 == 1` blocks it)**, ctrl `+0xf10`
  points into the exe image (0x141a00000), **`+0x3b0 == 0` on the healthy
  active player (the run-11 null-deref field is legitimately null even for a
  real Player - `FUN_140e003f0` stays banned unconditionally)**, renderMgr
  vtable 0x141861d20 (+0x178 → 0x14029ee60, +0x290 → 0x1402a0660 resolved),
  EM 997-998 entities, **census cid=0x10 total=1**, activePlayer
  `DAT_141ca1de0` == `mode+0x20` == census[1]. All static assumptions held.
- **Plan**: `local/.../hook_m0_20261206/M5B2_SPAWN_PLAN_20261210.md` (exact
  native-call sequence, per-step checks, cleanup incl. partial-init case,
  Go/No-Go). Spawn run itself awaits the owner's explicit go.

### M5b.3 controlled second-Player spawn run (2026-12-10, owner-approved): FAIL at S1, fail-safe clean

- New native `coopSpawnSecond(phase)` in `native_build9` + a game-thread
  scope guard in `ScriptSystem` (flag+thread id set ONLY around
  `RunTickScript` inside `MaybeRunTickInGameThread`; watcher/keybind paths
  are rejected by the native). One-shot, per-step abort, canonical destroy
  cleanup, no activation, no generic helpers, no `FUN_140e003f0`.
- Run `runs/m5b3_b2d630cda252456b8e0d219b71c8cb2b` (UI 14/14, profile and
  installed hashes unchanged, 475 game ticks, planned kill). An earlier run
  `m5b3_87b1f65bbc5a450e8917b1fd0453c186` was an infrastructure failure
  (wrong UI steps file; the game died `0xC0000409` during save load BEFORE
  any tick/native call - no spawn happened there).
- **Observed**: S0 preconditions all passed; `FUN_1403a4de0(0x10)` returned
  entity=0x81d788 with the correct Player vtable, cid=0x10 and a handle
  different from player1 (a real new Player with a unique serial).
  **FAIL: the entity was NOT visible in the EM hash-chain census**
  (`CoopFindEntity(0x10,2)`), so the protocol aborted at S1.
  `FUN_1403b7750(entity)` then destroyed it cleanly at flags=0x00040040
  (0x800 clear - shared template untouched), every later phase was
  ignored (`M5B3_HALTED`), the game lived ~300 more ticks, and the final
  screenshot shows live gameplay with player1 HUD/control intact.
- **Most likely root cause is the census tool, not the registration**:
  `FUN_1403d8e80` (em_stage17) puts entities with serial>=6000 into the
  EM overflow vector `EM+0x20/+0x28` (stride 0x10, `{entity*, serial}`),
  which `CoopFindEntity` never scans. Registration inside base ctor
  `FUN_14039b710` is mandatory, S0 verified activeEM==EM, and the destroy
  path handled the object without crashing. Alternative "never registered"
  is not strictly excluded but contradicts the mandatory ctor registration.
- **Update (M5b.3a, 2026-12-10): the overflow hypothesis was tested and
  REFUTED.** A read-only census run (`runs/m5b3a_…`) at the same game point
  (tick 90) shows `nextSerial=1000`, `directCounter=997`, overflow never
  allocated; the serial counter never approaches 6000. A normally
  registered second Player would have landed in the hash part and been
  found by the old census. See the M5b.3a section below; the retry items
  below were implemented in build10, but a retry is NO-GO until the real
  cause is identified.
- **For a retry (needs fresh owner approval)**: extend `CoopFindEntity`
  with the overflow vector, log the second entity's serial + full census
  right after the factory, and test membership instead of a fixed ordinal.

### 2026-12-10 — M5b.3a: read-only census repair and validation (overflow hypothesis REFUTED)

- **What changed (build10, dxgi `b7737a75…f3`)**: `CoopFindEntity` now walks
  the EM overflow vector `EM+0x20/+0x28` (stride 0x10, `{entity*, u32 serial}`)
  in addition to the 4096 hash buckets — always both parts, since unregister
  swap-remove can move serial>=6000 entities back into the hash. The old
  silent guard now logs `EMWALK guard abort`. New read-only native
  `coopEmCensus` dumps directCounter, nextSerial (`base+0x1c2d450`),
  overflow begin/end/cap, per-part live/mismatch counters, all cid=0x10
  entities with handle/serial, and cross-checks the game's own GetCount
  formula (`directCounter + overflowCount`). The (never called) spawn path
  switched from ordinal checks to membership and now logs
  handle2/serial2/nextSerialAfter plus a full census right after the factory.
- **Run** `runs/m5b3a_5b3a0000000000000000000000000001`: 8/8 census calls
  OK (ticks 30–240, tick 90 = the failed run's spawn point), game alive
  until the planned timeout kill (412 game ticks, tickFailures=0), UI 14/14,
  profile and installed hashes unchanged, no Mafia processes afterwards,
  gameslot slots free, both M5b.3 run dirs preserved. Full extract:
  `runs/m5b3a_…/census_extract.log`.
- **Observed**: directCounter 933→1021 (never 6000), nextSerial 936→1035,
  nextTarget=hash on every tick, overflow `begin=end=cap=0` (never
  allocated), em==activeEM everywhere, players=1 (same player1 handle
  0x2410). Hash walk complete: live==directCounter, badPtr=0, keyMismatch=0,
  liveTotal==GetCount formula, zero guard aborts.
- **Conclusion**: the census fix is correct and future-proof, but the
  overflow hypothesis does NOT explain the M5b.3 S1 FAIL — a normally
  registered second Player would have been in the hash part and found even
  by the old code. Overflow entry layout is proven statically (register /
  GetCount / GetBySerial / unregister) but was NOT exercised on live
  overflow entries (vector always empty; cannot be filled without spawning).
- **Refined statics from existing Ghidra logs**: base ctor `FUN_14039b710`
  assigns serial + registers via activeEM `+0x08` UNCONDITIONALLY (the
  +0x28 flag gate covers a different registry). Canonical spawn
  `FUN_1403ddda0` performs post-factory steps M5b.3 skipped (conditional
  SetHandle `FUN_1403b91c0`, name-reindex `FUN_1403b9570`, attach `+0x160`,
  Init). The cid 0x10 descriptor create function (`desc+0x18`, dispatched
  by `FUN_1403a4de0`) was never decompiled — the leading hypotheses are now
  C1 (factory returns a recycled/deactivated Player without running the
  base ctor; nextSerial would NOT increment) vs C2 (ctor ran but the object
  is unregistered/registered elsewhere by return; nextSerial increments).
- **Verdict: NO-GO for M5b.3b as originally scoped.** Next step (read-only):
  decompile the cid 0x10 descriptor create function (via registrar
  `FUN_1403b6fc0` / xrefs to Player ctor `FUN_140d730b0`). If statics stay
  inconclusive, re-scope M5b.3b as a DIAGNOSTIC spawn — build10's
  nextSerial-delta + handle2 + census logging separates C1 from C2 in one
  run. No spawn/factory/state-changing native calls were made in M5b.3a,
  production protocol unchanged, no commits/PRs.

### 2026-12-10 — M5b.3a.2: static RE of the Player create function (C1 and C2 REFUTED)

Static-only stage (Ghidra stages 55–59 + existing logs; no game runs, no
state-changing calls, no native/build changes). Full document:
`local/mafia2de/m0/hook_m0_20261206/M5B3A2_FACTORY_20261210.md`.

- **Descriptor** at `0x141c27da0` (data dump, em_stage55): cid=0x10,
  create=`0x1400bf4c0`, second slot=`0x1400bf3c0` (a property helper
  reading "HealthMax", NOT a create path). Registrar `FUN_1403b6fc0`
  rejects duplicates, so exactly one cid 0x10 descriptor exists.
- **Create function** `FUN_1400bf4c0` (36 B): `new(0x528)` + Player ctor
  `FUN_1400b9160`, no cache/pool/singleton. The Player ctor has exactly
  ONE caller — the create function; no alternate creation paths.
- **Ctor chain reaches the serial-assigning base ctor unconditionally**:
  `FUN_1400b9160` → `FUN_140d712e0` (Human, cid=0xe) → `FUN_140d730b0`
  (Actor) → `FUN_14039a7e0` → `FUN_14039b710`. In the base ctor
  serial=`DAT_141c2d450++`, handle write and `activeEM+0x08` registration
  are UNCONDITIONAL; the `+0x28&0x60000!=0x40000` gate covers a different
  registry (`DAT_141caddb0`). EM vtable cross-check (em_stage57): base
  abstract EM uses vtable `0x14186cf50` (all slots → stub `FUN_141540258`);
  the concrete manager uses `0x14186f360` with +0x08=`FUN_1403d8e80`
  (register) and +0x10=`FUN_1403f6600` (unregister) — no contradiction.
- **C1 refuted**: base ctor always runs, a fresh serial is always assigned.
- **C2 refuted**: no unregister between base-ctor registration and factory
  return. SetCid `FUN_1403b99f0` (11 B) only writes the cid byte;
  all five entity-taking component ctors (em_stage59) touch no EM;
  unregister has ZERO direct callers in the binary (virtual slot only).
  activeEM can switch only in EM ctor/dtor (scene load/unload), never
  inside the Player ctor chain.
- **Old build9 walker audited** (recovered from the session transcript):
  offsets match the hash-insert exactly, guard limits unreachable, pointer
  filter accepts 0x81d788, em read fresh per call. No bug found; in the
  failed run S0 proved the same walker DID find player1.
- **Net result**: statics predict the factory product MUST be registered
  and visible; the M5b.3 S1 miss is NOT explained by static analysis.
  Remaining unknowns (handle2/serial2, nextSerial delta, post-factory
  EM state in the failed run, the unusually low 0x81d788 address) are
  exactly what build10's diagnostic logging captures.
- **Verdict: GO for a DIAGNOSTIC M5b.3b** (one spawn, existing build10
  abort protocol) — awaiting the owner's decision. No runtime calls were
  made in this stage, no commits/PRs.

---

## 2026-12-11: M5b.3b — one diagnostic spawn, S0–S9 PASS (second Player exists)

Owner-approved single run `m5b3b_5b3b0000000000000000000000000001`,
unchanged build10 dxgi (`b7737a75…f34ed1f3`), test copy only. Runner-only
instrumentation (stage `m5b3b`): read-only full census + preflight before
the single factory call, after it, and after cleanup. Full raw values:
`local/…/hook_m0_20261206/M5B3B_DIAGNOSTIC_20261211.md`.

Observed (native log, per phase):

- **One factory call** → `entity=0x151d8b030`; `nextSerial 1000→1001`,
  second handle `0x0003e810` (serial 1000, cid 0x10).
- **EM registered it**: `directCounter 997→998`, hash part, overflow empty,
  `badPtr=0 keyMismatch=0`, membership `total=2 p1=1 p2=1`.
- **S1–S9 all PASS** (`M5B3_SPAWN_OK`): flags→0x00050000, SetName "coop2",
  attach to the template world, single Init (S6 modelName lookup empty →
  VITPRA fallback, as planned). S8 activation calls were NOT made (owner ban).
- **9/9 survival verifies** (~45 s): both players present, player1 intact.
  Second player's `ctrl` field changed `0x100000001→0x100000003` around
  tick 140 (meaning unknown, no ill effect).
- **Cleanup**: canonical destroy ran, second unregistered (`p2=0`).
  Anomaly: census immediately after destroy saw a **transient cid-0x10
  entity that was neither p1 nor p2** (`total=2 expect=1`) → conservative
  HALT 'cleanup verification' (the logged `templateVtable=0x14188e270`
  actually EQUALS the expected value; the census caused the FAIL label).
  By tick 200 the transient was gone with zero intervention: `players=1`,
  `live=1000`, player1 matched its S0 baseline on every field, template
  vtable unchanged all run.

Derived:

- **The old M5b.3 S1 contradiction did NOT reproduce.** The M5b.3a.2
  static model (unconditional serial + registration in the base ctor) is
  now confirmed at runtime. The build9 failure (`entity=0x81d788`, not in
  census) stays unexplained: that run lacked handle2/serial2 logging and
  differed in scene state (p1 `ctrl 0x141a00000` vs `0x3b`, marker at
  26.2 s vs 8.1 s). No repair was attempted; raw values preserved.
- A registered + initialized second Player is stable in the live scene.
  Visibility/controllability were NOT tested (no activation, no input
  controller) — "registered" is not yet "playable".

Safety: `original_profile_unchanged=true`, `installed_hashes_unchanged=true`,
UI 14/14, planned timeout kill, all prior run dirs kept. Offline suite +
game-Lua order test passed (`offline/hook_runner_tests28.json`: exactly one
phase-1 call, census/preflight ordering). No M5c/M5d, no commits/PRs —
stopped for the owner's decision.

Unknowns: identity of the transient cid-0x10 entity at the cleanup tick
(no full census at that instant); the `ctrl` bit change; the original
build9 S1 failure cause.

## 2026-12-11: M5b.3c — transient CID-0x10 audit (read-only, no game launch)

Full report: `local/mafia2de/m0/hook_m0_20261206/M5B3C_TRANSIENT_AUDIT_20261211.md`.
New static evidence: `m5_ghidra/em_stage60.log`, `em_stage61.log` (Ghidra
headless `-noanalysis -readOnly`; the game was NOT launched, nothing was built
or installed).

**ERRATUM to the M5b.3b section above: the "transient entity that was neither
p1 nor p2" was p2 itself.** Two protocol mistakes produced the phantom:

- `M5B3_CLEANUP_census ... p2=0` is a CONSTANT, not an observation:
  `SpawnPhaseCleanup` calls `SpawnCensusExactly(base, g_spawnPlayer1, 0, ...)`
  and the matcher is `if (p2 && found[i]==p2) has2=true` — p2 was never searched
  for (`LuaFunctions.cpp`).
- Canonical destroy `FUN_1403b7750` has a deferred-removal branch
  (`DAT_141caddb0->+0x98(entity)`, flags `&~0x40|0x400`, return) that runs NO
  destructor. The EM unregister lives only in the base Entity dtor
  `FUN_14039dde0` (EM+0x20/+0x10), so on the deferred path the record survives
  the destroy call. Our cleanup census demanded `total==1` immediately → false
  CLEANUP_FAIL/HALT, not corruption.

Arithmetic proof from the existing logs (ticks 100→200): new serials N=3
(1001–1003, all cid 0x24 at tick 200), live 998→1000 ⇒ exactly ONE record was
deleted in the whole window. If p2 had been unregistered at tick 190 and the
second cid-0x10 record were someone else, either that record would still be
alive at tick 200 (`cid10=2`, observed 1) or two deletions would be needed.
Contradiction either way ⇒ the tick-190 second record was p2, deleted by the
game's deferred queue between ticks 190 and 200. Same arithmetic refutes a
game-spawned temporary Player and census-duplicate artifacts.

Dtor chain now fully closed (no level creates entities):
`FUN_1400baea0` → `FUN_1400b9ea0` → `FUN_140d75010` → `FUN_140d76150` →
`FUN_14039cf60` → `FUN_14039dde0` (EM unregister). Deferred-removal manager
`DAT_141caddb0`: ctor `FUN_14039c200`, vtable `0x14186d9f8`, self-registers in
`DAT_141caddc0[]` (cap 0x80); +0x98 target and drain site not decompiled
(observed drain latency ≤10 ticks).

Consequences: no EM/p1/template damage; p1 matched S0 on every field at tick
200; profile/install unchanged. Cleanup verification in future stages must poll
the census on later ticks until `players==1` (bounded wait), log the actual
`found[]` pointers with the real p2 pointer, and name the failing sub-check —
recommended, NOT changed under M5b.3c. GO for M5c from the anomaly's side, with
the standing reminder that visibility/controllability of the second Player were
never tested (activation +0x20 forbidden) and the old build9 S1 failure stays
unexplained. Stopped for the owner's decision; no M5c/M5d, no commits/PRs.

## 2026-12-27: M7 P0 — runtime baseline на изолированной копии (PARTIAL)

Полный отчёт: `local/mafia2de/m0/hook_m0_20261206/M7_P0_BASELINE_20261227.md`.
Прогон: `runs/p0_5d0581005fe003b340c9bb340f4eb7ac/` (Steam AppID 1030830, build 5172789,
`D:\Mafia2DE_test\pc`, exe `52598e65…`, ingame.sds `f785015d…`, `dxgi.dll` P0 `afdf328f…`,
изоляция `version.dll` `8428ac7b…`, один клиент, `--seconds 300`, 173.9 с).
Профиль и установленные хэши не изменились; redirected-запись изолирована.

- **PASS:** запуск и загрузка save (23 foreground-скриншота, ui 28/30, 2 шага пропущены
  после natural exit); создание/обновление P1 (addr `0xc7e5ec68`, vtable `0x14184c060`,
  handle `0x2410`, serial 36, cid `0x10`; M5c4 updateTotal=producerTotal=3184,
  identityChanges=0; P2 `addr=0 valid=0`; CENSUS `total=1 kept=1 p0=P1`); базовые
  структуры и manager/queue (см. отчёт §6: `savedObject 0xc81e8288`, `component 0x674ab140`,
  `sub260 0x67b83420`, `MANAGER 0x77118a8 flags=0x0b q08=…0b cb11f8=0x67b01488`,
  `ACTORVEC count 1→0→45→…→33`, `CAMERA i358 0→3`, `MISC q1ca1f08=0 u1c27de4=0.2`).
- **Логи:** `p0_em_stats.log` 323 P0-строки, `ls=1..323` без потерь (4 отказа
  `DUMP_REFUSED no_state_or_not_game_thread` на ticks 10/20/30/40 вне game-thread pcall,
  затем 20 принятых тегов T0050..T0240); M5C4 23 строки без потерь; suffix 82464 B
  `3bc54455…`, truncated=false. `p0_analysis.json` (335566 B) и `analyze_p0_log.py`.
- **PARTIAL/BLOCKED:** загружен туториальный cover-save Chapter 1 Sicily
  (`Hold [mouse] to aim`, `Press LEFT CTRL to leave cover`); runner без мыши/LEFT CTRL.
  Движение: 241 `P0_SAMPLE` (ticks 2..242), `W` дал ~15.8 ед. (ticks 72→77,
  `(-156.802,-313.328,-236.355)`→`(-170.2477,-304.2886,-234.1911)`), далее 4 малых
  колебания 0.2–1.7 ед. (ticks 149–151/160–165/171–176/182–186, хронологически около
  E/F/V/R, причинность не доказана); A/D/S/Q/pause без свободного перемещения.
  Анимации — PARTIAL (поза/камера на скриншотах + `flags 0x259021↔0x59021`,
  `action3d8 0x203↔0x200`, `action3dc 0↔0x200000`, без animation-graph). Взаимодействия —
  BLOCKED (клавиши отправлены, подтверждения нет). Машина — BLOCKED (`GetInOutCar=NA`
  во всех 241 sample; причина NA не различена).
- **FAIL — завершение:** natural exit `0xC0000005` (3221225477) в 14:02:22.165 (169.53 с)
  после WM_CLOSE (~164.8 с) + Enter (~167.8 с); Windows Application Error event 1000
  record 25533, fault offset `0x154036e` = `0x14154036e`, `MOVSB.REP RDI,RSI` в
  `FUN_141540360` (ветка `memcpy FUN_141540380`) во время teardown. Call stack in-process
  НЕ снят (нет VEH/minidump) — unknown; атрибуция stock vs hooks не доказана.
- **Найдена ошибка P0DumpCluster:** `0x140d01600` = `MOV RAX,[0x143138fa8]; RET`, т.е.
  `0x143138fa8` — слот-указатель; P0Dump читал `base+0x3138fa8` без разыменования.
  Значения CLUSTER (`q48…qf8`) и `ACTION addr=0xbbd53a7e582d765c` — соседняя статическая
  память, не cluster/action. Верно: `cluster=*(base+0x3138fa8)`, `action table=*(cluster+0x88)`,
  14 слотов ×0x20, state byte +0x70, short +0x74, changed `tbl+(k+4)*0x20`, inverse +0x82
  (`FUN_140cd8460`). Runtime-значения cluster/action-table остаются UNKNOWN.
  Статика: `m5_ghidra/p0_crash_stage1.log`, `p0_crash_stage2.log`, helper `m4_ghidra/DisasmAt.java`.
- **E1 — контрольный эксперимент (baseline без хуков), выполнен:**
  `runs/baseline_972dbf27cc69419782708db55f11e48b/` (stage `baseline`, 14:14:01→14:16:50,
  169.58 с, PID 10032, `--seconds 300`); P0 `dxgi.dll` (389120 B `afdf328f…`) и `scripts/`
  заархивированы в `installed_archive/972dbf27cc69419782708db55f11e48b/`, в `pc/` только
  изоляционный `version.dll` (`8428ac7b…`); `ScriptHook.log` не менялся, suffix 0 B, marker
  не создавался. Результат: `returncode=0xC0000005` (3221225477), natural exit, НЕ timeout;
  ui 28/30 (2 пропущены после natural exit), 23 foreground-скриншота, та же хронология
  (gameplay 95.22 с, pre_close 162.17 с, close ≈164.2, Enter ≈167.2, выход на 169.58 с);
  профиль и хэши не изменились, redirected 1 файл (NVIDIA DXCache), `game_stderr` тот же
  telemetry DNS. `crash_events.json` E1: `matched=0`, `events_in_window=[]`; повторный
  запрос Event Log 1000 и WER Archive не нашли события/отчёта для E1 (для P0 event 25533
  и WER-отчёт есть) — причина не установлена, fault offset E1 независимо не подтверждён.
  **Вывод:** crash при выходе воспроизводится без `dxgi.dll`/`scripts/` с тем же кодом и
  таймингом → не зависит от P0/M5c.4/Lua hooks; остаётся оговорка про загруженный
  изоляционный `version.dll` и неподтверждённый fault offset E1. Терминация P0 — FAIL.
  Текущее состояние `pc/`: без `dxgi.dll` и `scripts/`, `version.dll` на месте; архив P0
  восстановим из `installed_archive/972dbf27cc69419782708db55f11e48b/`.
- Предложенные следующие шаги (не выполнялись, нужно решение владельца): in-process
  VEH/minidump для call stack; новая сборка P0Dump с исправленным `cluster=*(base+0x3138fa8)`
  и диагностикой `GetInOutCar=NA`; отдельный save вне cover-туториала в redirected-профиле.
- P1+ и второй игрок не запускались; offline `test_hook_runner.py` — 47 проверок passed
  (`offline/hook_runner_tests33.json`). Коммитов/PR не делалось.

## 2026-12-28: M7 P0 — WER crash stack, P0Dump2–4 и DLC-город (P1 движение)

Полный отчёт: `local/mafia2de/m0/hook_m0_20261206/M7_P0_CRASH_ANALYSIS_20261228.md`;
разбор дампа: `crash_dumps/wer_p0b_9eb21e7b_23744/analysis.txt`.
Дополнение к P0-отчёту — §11 `M7_P0_BASELINE_20261227.md`. Игра/стенд не менялись:
Steam AppID 1030830, build 5172789, `D:\Mafia2DE_test\pc`, exe `52598e65…`,
ingame.sds `f785015d…`, изоляция `version.dll` `8428ac7b…`; оригинальный профиль,
базовые saves (`b43b4b1e…`/`7cfb2f56…`/`bc6c379b…`) и protected hashes pristine.

- **P0Dump2 (`native_build_p0b`, `cbfe172e…`):** попытка procdump64 на
  `p0_f8382c37…` сорвалась (rc0, ui 4/30, marker до tick 19, dump не создан). Чистый
  повтор `p0_9eb21e7b…`: rc `0xC0000005`, 20 принятых тегов T0050..T0240; WER-дамп
  PID 23744 (65 136 378 B, sha256 `65e407998317e3e56f9048ad2703796441fe6763ef6bd11ad1ae4cd7f0b73476`).
  Базовый WER-дамп PID 27776: 65 158 303 B, `88ce08eb…`, тот же fault offset.
- **WER call stack (установлено):** exception `0xC0000005` (read) at `0x14154036e`
  (RVA `0x154036e`), target `0xe5960000`, поток 28812; `rep movsb` в
  `FUN_141540360+0xe`; регистры `RDI=0xe595fff8 RSI=0xe5960000 RCX=0xfffffffffff9e3a0
  R8=-8 R10=0xe58fe3a8 R11=0xe58fe3a0 RBX=0x66364730 RSP=0x15f728`. Unwind 16 кадров:
  `0x14154036e ← 0x140290c0c ← 0x140e4fd88 ← 0x140276a75 ← 0x14028038a ← 0x140e50a52 ←
  0x140fe4d25 ← 0x140fe5d2b ← 0x1403a19bc ← 0x1403a1648 ← 0x1400da7c4 ← 0x14010e63c ←
  0x14010e4bc ← 0x1400ab719 ← 0x1412cccea ← kernel32`; все кадры 0..14 — код exe, ни
  одного в `dxgi.dll`/`version.dll`. Семантика контейнера/объекта — UNKNOWN (объекты не
  попали в память дампа); гипотеза о vector-erase underflow помечена как derived.
- **P0Dump3 (`native_build_p0c`, `ec3266e3…`, VEH+dbghelp):** run `p0_515889…`:
  `CRASHCTL veh=1 module=0x7fff00580000 dbghelp=1 MiniDumpWriteDump=0x7fff560df980`;
  rc `0xC0000005`, 165.9 с, ui 28/30, но `P0CRASH`/dump/WER-событие отсутствуют, лог
  обрывается на T0230 (tick 2712). Причина UNKNOWN. В P0Dump4 VEH выключен по умолчанию
  (`M2DE_P0_VEH=1` opt-in), `CRASHCTL ... mode=wer_default`.
- **P0Dump4 (`native_build_p0d`, `a7f2e60d…`, 394240 B; `LuaFunctions.cpp` `67a07c41…`,
  `M2DEScriptHook.cpp` `70e4bb05…`):** `build_manifest.json` обновлён
  `runtime_used: true`; offline `offline/hook_runner_tests37.json` (`9ebf88de…`, passed).
  Исправлен cluster: `CLUSTER addr=0xe362b678 slot=0x143138fa8 valid=1 q88=0xe3d400d0`,
  `tbl=0xe3d400d0`. В T0160 calib9: `k02 i211`, `k05 i210`, `k09 s0/v11/i1`, `k11 i197`;
  **байт `+0x82` не булев inverse-флаг** (старую формулировку не повторять); `ACTION_RAW`
  покрывает `tbl+0x000..0x240` (36 строк × 16 B). Слоты `k14..0x11` не покрыты.
- **Фикстура sav1 из sav100 (`p0_c194be49…`, P0Dump4):** игра отвергла (New Game
  prologue), rc0, ui 25/27; sav100 — пустой city-save, не playable story save. Базовая
  папка saves pristine.
- **DLC-маршрут:** MAIN MENU → ADDITIONAL CONTENT → THE BETRAYAL OF JIMMY → слот 1 →
  EASY → интро → живой Empire Bay (цель «Kill all enemies and get in the car.»), без
  advisory. DLC-сейвы пишутся в `pc\dlcs\cnt_betrayal_of_jimmy\sds_en\76561198967838685\`
  (`profile.dat`, `sav4.dat` — реальный city/mission save); после каждого прогона
  архивируются в `backup_post_*` и удаляются.
- **calib1–calib7:** UI-калибровка (boot/brightness, main menu, difficulty, story
  cover-save, EXTRAS/OPTIONS, ADDITIONAL CONTENT, DLC slot/difficulty); run id — в
  `offline/calibN_run_id.txt`, все rc0. calib4 (THE STORY MEDIUM) дал туториальный
  cover-save с постоянной позицией `-156.8020,-313.3280,-236.3550`.
- **calib8 (`c1d0a5af…`, idle DLC-город):** natural exit **rc 0**, ui 28/31, 132.5 с;
  125 `P0_SAMPLE`, pos const `(588.1320,422.0230,-12.0475)`; M5C4 1039,
  identityChanges=0; CENSUS players=1 liveTotal=1962; P2 `addr=0 valid=0`. DLC-сейвы
  архивированы в `backup_post_calib8_c1d0a5af` и удалены.
- **calib9 (`c93da4b1…`, WASD в DLC-городе):** движение, повороты и коллизия работают:
  `W` 0.9×3 → `(599.6356,419.9934,-12.0832)` (~11.7 ед.), `A` → `(600.6365,424.4677,
  -12.0832)`, `S` → `(593.8937,424.3262,-12.0832)`, `D` → `(592.4983,417.2430,-12.0832)`,
  второй `W` упирается в зелёный грузовик на `(592.8058,417.2344,-12.0832)`.
  `PLAYER_FLOAT f318/f31c` следуют направлениям (0.9848,-0.1736 → 0.1736,0.9848 →
  -0.9848,0.1736 → -0.1736,-0.9848 → 0.9848,-0.1736), `f330/f334` — постоянный facing,
  `f350/f354/f358` стали ненулевыми после движения, `f504` — игровые секунды. P1
  `addr=0x67c14480`, `flags=0x00059021`, `ctrl=0x141a00000`, `u430` 10 (T0010/T0070) →
  0 → 1 (T0100) → 0, `u284` 5322→60215, `action3d8` 0x00000203 ↔ 0x00000201 при
  `action3dc=0x00200000` на T0100; P2 `addr=0 valid=0`; CENSUS liveTotal=1972; M5C4
  updateTotal=producerTotal=1512, identityChanges=0, tableOverflow=0, badThis=0,
  vtableMismatch=0. Скриншоты подтверждают позы ходьбы/бега, камеру, оружие Jimmy на
  strafe, стрельбу/попадания врагов и упор в грузовик. Выход после `WM_CLOSE`+`Enter`:
  **rc `0xC0000005`** (37/40 UI, 3 ожидания пропущены), `crash_events_matched=0`, WER-
  дампа нет — стек calib9 UNKNOWN. DLC-сейвы (`profile.dat` 13029 B `c4079c7a…`,
  `sav4.dat` 448553 B `d79fb590…`) архивированы в `backup_post_calib9_c93da4b1` и удалены.
- **GetInOutCar:** `pl:GetInOutCar()` → `Missing_adaptor_arguments.`; обёртка
  `0x1410b8460` требует self + 4 adaptor-аргумента (`FUN_1407b1a50(state,4)`); байткод
  `M02SnowTruck.lua` (pc 50) и `M02JoesCar.lua` (pc 22/32): `human:GetInOutCar(car,
  float, bool, bool)` → это **макро-действие посадки/высадки (setter)**, не read-only
  getter. В calib-прогонах падал до мутации; в P0-тике вызывать нельзя, car-state
  наблюдать пассивным чтением памяти.
- **Статусы:** P0 завершение — **FAIL**; P1 движение/анимации/коллизия — **PARTIAL**
  (сильные свидетельства, без animation-graph); взаимодействия (E/F/V/R/Q), мышь/прицел,
  машина — **BLOCKED**; P2+ — **BLOCKED**. Дальше: добавить `ctrl`/мышь в runner
  (offline-тесты сначала), calib10 (взаимодействия/прицел/грузовик), убрать
  `GetInOutCar` из P0 и добавить пассивные car-поля, при необходимости снять стек
  calib9-подобного выхода локальным `procdump64.exe` (без новых скачиваний). Коммитов/PR
  не делалось.

## Addendum 2026-12-28: calib10–calib13, восстановление base saves, route + aim/fire

- **calib10 (`982a064810764dcb140439ad44a69b3d`) — mouse-look PASS.** Конфиг
  `ui_steps_calib10.json` sha `5e085bc8aab5`; 135.88 с, rc0, UI `35/40` (5 skipped
  after natural exit), timeout=false, `installed_hashes_unchanged=true`,
  `original_profile_unchanged=true`, P0 suffix 58 767 B sha `f24f213a59b1…`.
  `mouse_move` right/left/up/down вращают камеру/персонажа; P0 позиция постоянна
  `(588.1320,422.0230,-12.0475)`, P1 `addr=0x67eb5ac0 valid=1`, P2 `addr=0 valid=0`,
  `u430 10→0`, `action3d8=0x203`, `f330/f334` меняются и возвращаются. DLC-сейвы
  архивированы в `backup_post_calib10_982a0648` и удалены.
- **calib11 (`256847ad425960c5719ddbadaa9a6d7d`) — INVALID route.** Конфиг
  `ui_steps_calib11.json` sha `bfa8994b3026`; 124.12 с, rc0, UI `32/37`. Из-за
  раннего ESC (сбил brightness) маршрут вошёл в THE STORY (Medium) и дошёл до
  maturity ACCEPT/loading; P0 suffix 3 258 B sha `46f57492…`; DLC-папка не
  создана. **Побочный эффект:** THE STORY изменил base saves
  `sds_en\gui\76561198967838685\profile.dat` (`748cf9720165`) и `sav100.dat`
  (`ab95738ef80d`). Форензика сохранена в
  `backup_post_calib11_256847ad_gui_mutation/` (`profile.dat` 13 029 B,
  `sav1.dat` 457 337 B `7cfb2f5609e2`, `sav100.dat` 214 877 B); pristine base
  saves восстановлены из `backup_pre_p0b/test_copy_saves_76561198967838685/`,
  все три хеша снова совпадают. Вывод: при любом прогоне проверять base saves.
- **calib12 (`495bafd09a5dee94335a3367059d7c0e`) — INVALID route.** Конфиг
  `ui_steps_calib12.json` sha `80a2f2de1787` (`wait:28` первым); 129.14 с, rc0,
  UI `29/34`. На t=28 игра всё ещё на d3t logo; Enter сдвинул на «Press any key»,
  дальнейшие клавиши разъехались, снова THE STORY Medium и зависание на maturity
  ACCEPT. P0 suffix 284 B sha `02b08c58…`; DLC-сейвов нет, base/pristine intact.
  Это не gameplay-прогон.
- **calib13 (`89ce8724cfb576fa6c9124e2178cabc6`) — robust route + aim/fire PASS.**
  Конфиг `ui_steps_calib13.json` (36 шагов, wait_sum 184.5, sha `7c65bac79efb`);
  158.12 с, rc0 (`0x00000000`), UI `31/36` (5 skipped), timeout=false,
  `installed_hashes_unchanged=true`, `original_profile_unchanged=true`, P0 suffix
  44 054 B sha
  `2e105d56c5ed58bbdf6d85d22777e00462c5ddc2ac6c209781881e3b14ef4c46`,
  `crash_events_matched=0`, дампа нет. 141 строка marker-лога, 119
  `P0_SAMPLE`, старт/конец `(588.1320,422.0230,-12.0475)`. P1 `addr=0x9e0e678
  valid=1`, P2 `addr=0 valid=0`. P0: T0090 `action3d8=0x203`, `u430=0`,
  CAMERA `i358=0`; T0100 `action3d8=0x303`, `i358=1`, `f504=23.030920`; T0110
  `action3d8=0x303`, `i358=1`, `f504=4.099002`, `f330/f334`
  `0.984808,-0.173648 → 0.984750,-0.173973`, `f38c` `26.900002→26.614008`.
  `ACTION_RAW` T0090→T0100 меняет байты указателей на `off=0x020/0x060`,
  T0100→T0110 без изменений. Скриншоты: `ui_23_24_gameplay_baseline.png` —
  Empire Bay HUD «Kill all enemies and get in the car.», оружие внизу;
  `ui_24_25_aim_mid.png` — RMB поднимает пистолет/камеру через плечо и
  crosshair; `ui_26_27_fire_mid.png` — LMB даёт muzzle flash/spark;
  `ui_27_28_after_fire.png` — дым; `ui_28_29_before_close.png` — всё ещё aim
  pose/crosshair. Прицел после отпускания RMB в calib13 остался активным
  (наблюдение: toggle aim или удержание состояния; не проверено). DLC-сейвы
  архивированы в `backup_post_calib13_89ce8724` (`profile.dat` 13 029 B
  `d594b75b5531…`, `sav4.dat` 448 530 B `1b3757af582b…`), тестовая DLC-папка
  удалена, защищённые/base/real хеши и отсутствие процессов проверены.
- **Рабочий рецепт boot/DLC (calib13):** idle `wait:50` + focus/screenshot →
  title «Press any key or button to continue.» → Enter → brightness → Enter →
  main menu + 2K status dialog → Enter → main menu (THE STORY highlighted) →
  `up`×5 + `down`×1 → ADDITIONAL CONTENT → Enter → THE BETRAYAL OF JIMMY → Enter
  → SELECT SAVE SLOT 1 → Enter → DIFFICULTY EASY → Enter → loading → ~45 с
  ожиданий → живой Empire Bay. **Никогда не слать ESC во время boot.** Вход в
  THE STORY из тестовой копии мутирует base `gui` saves — проверять после
  каждого прогона.
- **Статусы после calib13:** P0 завершение — **PARTIAL** (calib10–13 подряд
  rc0, но старый exit-crash `0xC0000005` не устранён и не воспроизведён);
  P1 движение/анимации/коллизия — PARTIAL; mouse-look — **PASS**; aim/fire —
  **PASS** (визуально + `action3d8`/CAMERA `i358`/`f504`); E/F/V/R/Q
  взаимодействия — BLOCKED; машина — BLOCKED; P2+ — BLOCKED. Следующий шаг —
  calib14: подход WASD к зелёному грузовику, `E` hold, скриншоты, пассивное
  наблюдение car-state (`u430`, `action3d8`, `action3dc`, позиция), затем
  архив DLC-сейвов и проверка хешей.

### calib14–calib24 addendum (2026-12-30)

- **calib24 (ручной прогон + пассивный watcher, run `65416106…`):** владелец сам играл DLC
  «The Betrayal of Jimmy» (~470 с), watcher `offline/manual_watch.py` писал ActorVec/позиции/HP в
  `offline/calib24_manual_watch.jsonl`, дампы saved 0x300 + entity 0x800 в `offline/memdumps/m_65416106_*`,
  скрины в `offline/manual_shots/`. Runner rc `0xC0000005` (teardown), ui 30/31.
  DLC-сейвы заархивированы в `backup_post_calib24_65416106` (`profile.dat` 13029, `sav4.dat` 448531),
  base gui saves мутировали и восстановлены из `backup_pre_p0b`; 9 защитных хешей чистые.
- **Найдены HP/смерть-оффсеты (entity = `*(savedObject+8)`):**
  `entity+0x148` float — текущее HP (враги 210.0, игрок 720.0 на спавне DLC/500 после респавна; 0 = смерть);
  `entity+0x14c` float — базовая планка HP (210 враг / 500 игрок), статична;
  `entity+0x160` int32 — флаги, бит `0x100` (256) ставится при смерти (у врагов и игрока; в оригинальной
  истории у живого игрока также `0x10000`); `entity+0x240` int32 — состояние 0/1/2 -> -1 после смерти;
  `saved+0xa0` int32 — 0 -> 1 с задержкой 1–7 с после HP=0 у DLC-врагов (в сюжетных актёрах ненадёжно).
  `saved+0x218` — мировые координаты, работает в обеих локациях.
- **Хронология calib24:** враги стояли до ~189 с; после движения игрока пошли вперёд; убийства:
  `48917e35` 196.45 (93.906 @194.41), `6017dfec` 210.63, `4891832c` 218.84, `6017dfef` 223.44.
  Трупы остаются в ActorVec с hp=0; из ActorVec все четверо исчезли в 235.995–238.589 с, когда игрок
  сел в машину и поехал — это despawn при смене этапа миссии, а не момент смерти; цель сменилась на
  «Inform your client that you finished the job.» (score 2350). HP игрока: 720 -> 458.5 (219.35) ->
  реген до 709.5 (227.51); за рулём упало до 87.47 (273.0) и 0 (277.61, e160=256) — смерть; на 283 с
  «Load failed. Select RETRY…». После этого владелец загрузил оригинальный сюжет (THE STORY):
  позиция -156.8,-313.3,-236.4, name_hash игрока `0x7b968501` (cid 0x10), бой у Town Hall
  («Shoot the soldiers defending the Town Hall»), у врагов те же 210 HP / `+0x148` / `+0x160`.
- **Watcher caveats:** дампы ключуются только по name_hash — переиспользованные инстансы с тем же
  хешем/адресом пишутся в один `.bin` (`6017dfef` — 3 инстанса, 293 записи; `6017dfec` — 2, 186);
  `enemy_removed` срабатывает на временную перестройку ActorVec (412.06 с); `ENEMY_HASHES` — только 4
  DLC-хеша, в сюжете врагов больше. Смерть определять по `entity+0x148 == 0`.
- Полный разбор: `local/mafia2de/m0/hook_m0_20261206/offline/calib24_findings.md`.

## Addendum 2026-12-31: Story QA rig (THE STORY, EASY, гл. 1, Town Hall)

Работа только на изолированной копии `D:\Mafia2DE_test`; оригинальный Steam-install и
реальные сейвы не трогались. После каждого прогона — 9 защитных хешей через
`offline/story_guard.py`; сюжетный прогон мутирует base gui saves
(`pc\dlcs\cnt_betrayal_of_jimmy\sds_en\gui\76561198967838685`), они архивируются в
`backup_post_<label>_gui_mutation` и восстанавливаются pristine из
`backup_pre_p0b/test_copy_saves_76561198967838685`. Наблюдатели только читают память
(`OpenProcess(PROCESS_VM_READ)` + `ReadProcessMemory`), ввод — только SendInput.

- **Новые файлы:** `offline/story_watch.py` (пассивный watcher: player cid 0x10, human cid 0x0e,
  роли hostile/civilian/ally из `offline/story_roles.json`, ключ `(name_hash, serial, ptr)`,
  отдельные дампы saved 0x300 + entity 0x800 на lifecycle, смерть = `entity+0x148<=0` или
  flags `0x100`), `offline/story_guard.py` (pre/post, архивы, 9 хешей),
  `offline/combat_bot.py` (Story QA бот: бой → death-QA → reload-мониторинг),
  `run_config/ui_steps_story_bot.json` (63 шага, wait_sum 540, sha отличается от v2-маршрута),
  `research/M01Part2Square_decompiled.lua` (декомпил 1551 строка),
  `research/m01_flow.md` (поток миссии + live-наблюдения).
- **Story Stand v2 (`f5bcab40a36126bc46d0ac08fe20cf7c`):** без бота, 45 lifecycles
  (1 player + 44 human), 9 смертей, `dump_failures=0`; скрины `ui_*` в runs p0_f5bcab40…
  В v2 маршрут делал 6 циклов ESC+Enter (skip1…skip6); в боте оставлены skip1 и skip2.
- **Первый бой (M01Part2Square.lua):** `Part2Init` ставит Vito в укрытие
  (`posVitoSquareStart` -170.21,-305.27,-234.39), выдаёт оружие 15/50, `TakeCover`;
  `CoverCheck` → hint `0152000005` («Hold RMB to aim.»), `LockControls(false)`;
  `TownSquareAction` — таймаут 40 с + 14 с. `ON_SHOOT` (любой выстрел игрока) →
  `ShotReaction`: `itSoldier11.health=1` (маркер), `itSoldier9:Deactivate()` (уходит из
  ActorVec), затем `AlliedActions` (+1 с) и `ItSoldiersAction` (+1 с) убивают
  itSoldier5, itSoldier6, itSoldier4, itSoldier11, itSoldier8 (5 зарегистрированных смертей);
  `itSoldier2` умирает в `Shkrdlesh` (не в счётчике); после 5-й → `TownhallAnim` →
  субтитр «They're falling back. Let's move.» (`corporal:DoTalk("01_99_04_2180")`).
  `FakeShooting` (`detShootEnter`, зона ~3.3–3.8 м): 3 цикла (`shootTimes==3` →
  `SetDemigod(false); vito.health=0`), между циклами `Activate(); Register(vito)`.
- **story_bot_2 (`0786ceabb4cb6c96e6ecda33b2ab2453`) — бой PASS, reload не проверен:**
  ready на 172.27 с (45 акторов, hp 720, 8 hostiles); выстрелы 174.34 и 177.59 по itSoldier8
  (1-й не дал маркера, 2-й → `itSoldier11` 210→1 и `on_shoot_marker` через 0.101 с,
  `itSoldier9` уже отсутствовал); смерти: 11 (+1.52 с), 5 (+7.13), 6 (+11.91),
  4 (+12.63), 8 (+21.87) → `combat_end ok` 200.16 с, 8 субтитров; `itSoldier2` умер 187.65 с.
  `leave_cover` moved 2.2 → `detVitoTownhallP2` → шёл к `detShootEnter` (маркер
  -183.43,-283.71), циклы `FakeShooting` начались ~230–232 с, смерть Vito 234.56 с
  (pos -183.69,-286.07,-231.47, hp 0, flags 0x100, state 2, ~2.36 м от маркера).
  После смерти: «WARNING Load failed. Select RETRY to repeat load operation or CANCEL to
  return to menu.», игрок заморожен (state -1), акторов 45→30, все hostiles мертвы;
  авто-reload за ~70 с не случился, WM_CLOSE модалку не закрыл, runner завершён по таймауту
  (63/63 UI, rc1). Баг бота: `navigate_to` не заметил смерть (34 `nav_stuck`, `nav_timeout`,
  `nav_failed`).
- **Исправления после bot2:** `navigate_to` проверяет `_dead_status(p)` (сразу до расчёта
  движения) → `nav_player_death` + скрин `11_nav_player_death` + return `"dead"`;
  `run_death_qa` ловит смерть до/во время waypoint'ов (`nav_already_dead` /
  `nav_death_transition`) и идёт в `wait_for_death()` → `monitor_reload()`.
- **story_bot_3 (`0719a25a19f4bba23f02deaa81fb3ebf`) — провал из-за гонки skip3:**
  ready 171.46 с (16:12:41.285), выстрелы 173.52 / 176.77 / 180.02 (16:12:43.34 / 46.59 /
  49.84). UI-шаг skip3 (ESC ~16:12:49.2, Enter ~16:12:50.2) попал в окно боя: ESC открыл
  паузу, LMB-клик 3-го выстрела (16:12:49.842) попал в меню, Enter 16:12:50.2 → загрузка
  «The Commission…» → MAIN MENU. Игра замерла (тики ScriptHook 55 → lastGameTickAgeMs рос),
  watcher 25 сэмплов 168.69–181.34 с, затем тишина. У бота: `soldier11_hp=null` →
  ложный `on_shoot_marker` (`soldier9_removed`) в 181.51 с, затем `cascade_incomplete`
  в 207.58 с (`death_qa_skipped`). Скрины `ui_21_17_skip3.png` = Loading, `ui_22` = главное
  меню; 63/63 UI, rc1, `story_guard post`: gui_mutated=true, restored=true, 9/9.
- **Исправления после bot3 (перед story_bot_4):** в `ui_steps_story_bot.json` убран третий
  ESC+Enter (шаги 20–21 заменены на wait 1 + wait 1 со скрином `17_after_skip2_wait`; сумма
  wait та же 540, 63 шага); в `combat_bot.py`: `--ready-delay 8` (пауза после ready перед
  прицеливанием, чтобы укрытие/фейд/сейв устоялись), `--max-no-marker 8` (до 8 выстрелов
  без маркера вместо 3), `gameplay_lost` при исчезновении игрока/hostiles <2 после выстрелов
  (результат `gameplay_lost` вместо ожидания `cascade_incomplete`), маркер
  `soldier9_removed` принимается только при `gameplay_ok` (игрок жив, ≥4 hostiles,
  actor_count ≥30) и после ≥1 выстрела. `py_compile` + self-tests (combat_bot, story_watch,
  manual_watch) PASS.
- **story_bot_4 (`83e4b912e9e7f4df13abc3eab68486df`) — бой PASS, детект смерти PASS, reload
  не проверен:**
  - `story_guard pre` clean 9/9; runner старт 16:27:08 (63/63 UI, wait_sum 540), после skip2
    (16:29:37) UI-ввода нет. `ready` 171.82 с (16:29:40, 45 акторов, hp 720, 8 hostiles),
    `ready_delay` 8 с, `aim_down` 180.8 с. Выстрел 1 (182.33 с, 16:29:50) — маркера нет
    3.04 с (проглочен, пока укрытие/анимация устаиваются); выстрел 2 (185.58 с, 16:29:54) →
    `itSoldier11` 210→1 через 0.101 с (`soldier9_present=false`). `hostile_hp_change` x7
    (itSoldier8 210→…→164.8, itSoldier6 210→193.5). Смерти после маркера: 11 +1.52 с
    (187.10), 5 +7.13 (192.71), 6 +11.91 (197.49), 4 +12.63 (198.21), 8 +21.87 (207.45);
    `itSoldier2` умер 193.11 с (не в счётчике). `all_registered_deaths` / `combat_end ok`
    208.03 с (16:30:16), 8 субтитров 16:30:17–23.
  - Death QA: `death_qa_start` 215.71 с, `leave_cover` moved 2.435 м, `detVitoTownhallP2`
    229.93 с (pos -183.2985,-288.253,-232.6546, dist 0.981, 11.46 с), 2 `nav_stuck` на
    пути к `detShootEnter`; `nav_player_death` 241.38 с (16:30:50): pos
    -183.7115,-285.88,-231.4357, dist 2.188 м, hp 0, max_hp 500, flags 256, state 2,
    yaw 84.152° → `nav_death_transition` 241.86 с; игрок дальше заморожен (pos
    -183.73,-285.69,-231.38, hp 0/flags 256/state 2), скрины `11_nav_player_death`,
    `20/21/22_player_death`.
  - `monitor_reload` 244.19 с (16:30:52): `30_reload_t00.png` (16:30:53) = «YOU HAVE BEEN
    KILLED»; `t01`..`t33` (16:30:55+) = модалка «WARNING Load failed. Select RETRY … or
    CANCEL …» (~131 КБ каждый). Enter на +2.02/+12.36/+23.15/+33.57 с — без эффекта,
    `reload_timeout` 80.09 с (16:32:12), `death_qa_done` (death observed, reload timeout),
    `bot_done` combat ok, `refocuses=0`, длительность 324.7 с. `actor_count` 36, hostiles
    alive [], ключ игрока всё тот же `7b968501:36:0x9e2f438`, новых lifecycles нет.
  - `ScriptHook_suffix.log` tick diag: `gameTicks` 149 (16:30:38) → 168 (16:30:49, age 88 мс)
    → 169 и замирает (`lastGameTickAgeMs` 9642 на 16:30:59 → 363231 на 16:36:52). Движок
    перестал тикать на смерти/модалке Load failed — поэтому Enter игнорируется. OS-crash
    событий нет (`crash_events.json` — none in window); runner завершён по таймауту (rc1).
  - `story_guard post --label story_bot_4`: ok=true, gui_mutated=true, gui_restored=true,
    gui_pristine_after=true, dlc_test_existed=false, protected_after 9/9; отчёт
    `offline/story_guard_post_story_bot_4.json`. Watcher: 45 lifecycles, 10 deaths,
    `dump_failures={}`, 60 скринов, 951 сэмпл; дампы смерти всех 10 акторов вкл. игрока
    (`m_83e4b912_death_7b968501_s36_p9e2f438.png`).
