# RESEARCH_KNOWLEDGE.md — Mafia II: Definitive Edition Technical Findings

**Last updated:** 2026-12-04  
**Source:** Phase 3 (complete) + Phase 4 (in progress, M0 experiment run)  
**Classification:** F = confirmed Fact, H = Hypothesis, U = Unknown, D = Disproven

---

## F1. Lua VM & Standard Library

- **Lua 5.1.2 statically linked** into `pc/Mafia II Definitive Edition.exe` (x64).
- **Full standard library present** in exe's `luaL_Reg` tables (236 tables found via Ghidra):
  - Base lib: `print`, `pcall`, `xpcall`, `loadstring`, `loadfile`, `dofile`, `getfenv`, `setfenv`, `assert`, `error`, `type`, `tostring`, `tonumber`, `rawget`, `rawset`, `next`, `unpack`, `pairs`, `ipairs`, `select`, `_G`
  - `package` lib: `loadlib`, `preload`, `loaders`, `cpath`, `path`, `seeall`, `module`
  - `coroutine`, `table`, `io` (`open`, `close`, `read`, `write`, `lines`, `flush`, `input`, `output`, `popen`, `tmpfile`, `type`), `os`, `math`, `debug`, `string`
- **Custom chunk header:** `1b 4c 75 61 | 51 | 00 | 01 04 04 04 04 | 00` (signature, version 5.1, format 0, little-endian, sizeof(int)=4, sizeof(size_t)=4, sizeof(Instruction)=4, sizeof(lua_Number)=4=float, integral=0)
- **Debug info stripped** in all shipped chunks; source string empty (size_t length 0)
- **Strings in exe (string_probe.py):**
  - `luaopen_%s` at `0x019949c8`
  - `loadlib`, `LOADLIB: `, `_LOADLIB` at `0x01994928`, `0x019947d8`, `0x019947e8`
  - `package.loaders`, `package.preload` error strings at `0x019948c8`, `0x01994a08`, `0x01994a32`, `0x01994960`
  - `require` at `0x018a7370`, `package` at `0x018a7cd8`, `coroutine` at `0x018a7ce0`
- **NOT proven by this fact:** that `package.loadlib("<path>", "luaopen_X")` actually *works* in the game's script environment. What is proven is only that the `package` library and `loadlib` are registered in the exe's `luaL_Reg` tables. Whether the engine's script sandbox exposes them to game scripts, whether the DLL loader is reachable, and whether `luaopen_X` receives a live state are all **untested** — see H1.

---

## F1a. What the Shipped Game Script Environment Actually Exposes

*(Facts from the shipped script set — observed, not inferred from the exe.)*

- `io`, `os`, `print`, `pcall`, `package`, `require`, `dofile`, `load`, `coroutine` are **never used** by any shipped script (grep over 912 extracted chunks, `local/mafia2de/lua_scripts_all/`).
- Shipped scripts **do** use: `game`, `enums`, `base`, `table`, `string`, `math`, `tostring`.
- `logConsole`, `logTraceInfo`, `logVar` are defined by the shipped `gutil.lua` — so the game's logger is reachable from script, but its output goes to a **ring buffer with no reader** (see F4 note in the address table), i.e. not observable from outside the process.
- **Consequence:** the *absence* of `package`/`pcall` usage in shipped scripts is weak evidence either way — it may mean the API is unavailable, or simply that shipped scripts never needed it. Do not treat "shipped scripts don't use it" as "it's blocked".
- **Consequence for M0:** the marker must probe several channels at once (file / `print` / `logConsole` / `game.print` / `game.hud.DebugHint`) rather than assume one works.

---

## F2. Engine `require` vs Lua `package`

- **Engine `require` is archive-based:**
  - `FUN_1407b3430` ("Lua RequireFile") composes extension, opens via filesystem object, reads 0x200-byte blocks, loads with `luaL_loadbuffer`, then `lua_pcall(L,0,0,0)` — chunk executes immediately at load.
  - Strings: `/scripts/common/import.lua` (`0x18a7af8`), `%s/import.lua` (`0x18a7b18`), `Lua RequireFile failed: %s` (`0x018955e8`), `Lua RequireMemFile failed: %s` (`0x01895608`).
  - Script manager tick (`FUN_140a24830`) enumerates entire `/scripts/common/` prefix of mounted SDS tree in state 0 (retail branch), processes one entry per frame in state 1.
- **Lua `package.loadlib` is separate** — it is a *different* code path from the engine's `require`. Whether it can load native DLLs **from a patched game script** is **unproven** (H1): the `package` library is registered in the exe, but shipped scripts never use it, and the engine may restrict or sandbox it.

---

## F3. Script Lifecycle Hooks

- **Hook-name strings found in the exe:** `onCreate` at `0x018a7b48`, `onDestroy` at `0x018a7828`, and `onTick` at file offset `0x1849960`. [audit B-08]
- **Zero-occurrence result, scoped:** the searched generic names `onUpdate`, `onFrame`, `OnUpdate`, and `Update` had zero occurrences in that string search; this does not identify the callback invocation mechanism. [audit B-08]
- **Related strings:** `callbacks` (`0x018a7b28`), `persistObject` (`0x018a7b38`), `MyScript` (`0x018a7aa8`).
- **Script manager** creates globals `scripts` and `callbacks` tables.

**Interpretation limit (important):** the absence of an `onUpdate`/`onTick` *string* in the exe is **not** proof that per-frame script execution doesn't exist. Callback names can be:
- compared against constants/IDs rather than string literals,
- constructed at runtime,
- supplied by the host script as a table field (the `callbacks` global suggests exactly this),
- living in the shipped script set rather than the exe (e.g. `PoliceMan.lua` defines `onTick` — see below).

So the accurate statement is: **no per-frame hook has been identified yet** — not "per-frame hooks do not exist". Whether a per-frame mechanism exists stays **open (U1)**.

**Known tick-ish evidence in the shipped script set:**
- `PoliceMan.lua` defines `onTick` — and it is the **only** shipped script that does (1 occurrence across 912 chunks). The name appears at exe address `0x1849960` next to `/scripts/common/Police/PoliceMan.lua` and `onGameInit`.
- `game.delayed.CreateDelayedSynchroObject` — 2494 calls across shipped scripts; semantics unknown.
- `game.game.GetActivePlayer` etc. — 2316 reads of `game.game`.

**M2 implication:** the network pump and actor-2 control need *some* recurring callback. Candidate mechanisms, in order of investigation: (1) the `onTick` mechanism that `PoliceMan.lua` demonstrably uses — find how the engine invokes it; (2) `game.delayed.CreateDelayedSynchroObject`; (3) the `callbacks` table; (4) `EventType` events; (5) native hook on the game loop.

---

## F4. Threading / Job System

- **Confirmed multi-threaded:**
  - `C_JobManager::C_JobExecution` (`0x018a7f28`)
  - `C_JobWorker` (`0x018a7f48`)
  - `I_JobManagerWorker` (`0x018a7ee8`)
  - `I_JobManager::I_JobExecution` (`0x018a7f00`)
  - `Thread` (`0x018a7914`)
  - `"SDS loader thread"` at VA `0x141890828` (xref from `0x1406b3cb2`)
- **Unknown:** Which thread owns game loop? Which runs Lua VM? Can another thread safely call Lua API / Steam?

---

## F5. Exposed Script API (from lua_api_calls.json / lua_api_map.json)

**Top namespaces (read-only globals):**
| Namespace | Call count | Key functions |
|-----------|------------|---------------|
| `game` | 25564 | — |
| `enums` | 10409 | 327 distinct constants |
| `base` | 2153 | `ScriptMachine` (2135), `Trace` |
| `table` | 1733 | — |
| `tostring` | 1546 | — |
| `string` | 1226 | — |
| `math` | 1395 | — |

**`game.*` namespaces actually read (27 total):**
| Namespace | Reads | Notes |
|-----------|-------|-------|
| `entitywrapper` | 9588 | — |
| `datastore` | 2729 | Temporary story state |
| `delayed` | 2635 | **`CreateDelayedSynchroObject` (2494 calls)** |
| `game` | 2316 | `GetActivePlayer` (1406), `SaveGame`, `SetCurrentStoryId`, `GetSaveGameSyncObject`, `ChangePlayerModel`, `CreateScriptActorAction` |
| `hud` | 2191 | **Target for DebugHint/print** |
| `navigation` | 1565 | `RegisterObjectivePos/Entity/OnShop` |
| `sds` | 1189 | `GetSyncObjectForLoadSDS/UnloadSDS` |
| `quests` | 580 | `FindQuestByName` (592), `NewQuest` (210), `AddQuest` (190), `SetActiveQuest` (12) |
| `traffic` | 508 | — |
| `speech` | 344 | — |
| `radio` | 325 | — |

**`base.*` fields:**
- `ScriptMachine` (2135) — `CreateSyncObject` (2295)
- `Trace`, `CommandBuffer`, `DelayBuffer`

**`enums.*` — 327 constants:** `EventType`, `HumanMessages`, `HintArea`, `HintColor`, `FightHint`, `PhysicsState`, `AI_TYPE`, `AI_Aggressivity`, `ControlStyle` (FREE/LOCKED/FRIENDLY), `ObjectiveStates`, `QuestStates`, `EntityType` (PLAYER singleton), `AI_SIDE` (PLAYER singleton), etc.

---

## F6. Player Wrapper (`game.game.GetActivePlayer` → entitywrapper)

**Methods (from API map):**
- `SetControlStyle` / `SetControlStyleStr` — switches control mode; `enums.ControlStyle.FREE`/`LOCKED`/`FRIENDLY` — **same mechanism engine uses for scripted actor control in cutscenes**
- `SetPos`, `MoveTo`, `MoveEnt`, `LookAt`, `TurnAt`, `ShootAt`, `GetPos`, `GetGuid`, `GetOwner`
- `LockControls`, `SetPhysState`, `SetStealthMove`
- `GetInOutCar`, `RegisterFollower`, `DoTalkAI`, `Inventory*`
- `ChangePlayerModel` (90 calls)

**Implication for 2nd player:** NPC actor + `SetControlStyle(FREE)` + scripted `MoveTo`/`LookAt` = "puppet" approach. No player locomotion/aiming replication — compromise for M3.

---

## F7. Steam & Networking

- **`steam_api64.dll` v4.28.51.07** in `pc/`, imported by exe
- **`SteamNetworking005` requested** at `0x1401260d2` — legacy `ISteamNetworking` P2P:
  - `CreateP2PSession`, `SendP2PPacket`, `AcceptP2PSessionWithUser`, `ReadP2PPacket`, `CloseP2PSessionWithUser`
- **`SteamNetworkingSockets` NOT requested** — not available
- **`ISteamMatchMaking009`** likely available (lobby creation) — not yet verified in exe strings
- **`WS2_32` / `WSOCK32` imported** — appears to be telemetry (`RADTelemetryIP`, `localhost` near save strings), not game netcode
- **`VERSION.dll`, `DINPUT8.dll` imported** — classic proxy-DLL insertion points

---

## F8. SDS v19 Archive Format (Fully Derived)

**File header (0x48 bytes):**
```
0x00  "SDS\0"
0x04  version (19)
0x08  platform "PC\0\0"   ← a TAG, not a size. 0x4350 == 'P','C',0,0
0x0c  timestamp
0x10  type-table offset (0x48)
0x14  block-section offset
0x18  XML trailer offset
0x1c  SlotRamRequired sum (ALL 147 resources) = 1126667 (ingame)
0x20  SlotVramRequired sum = 0 (ingame)
0x24  OtherRamRequired sum = 69107 (ingame)
0x28  0
0x2c  1
0x30  16 zero bytes
0x40  resource count
0x44  **FNV-1 checksum** over header[0x10:0x44] (multiply-then-xor, init 0x811C9DC5, prime 0x01000193)
```

**Verified checksums:** ingame `0x63554ffa`, gui `0x034f2b54`, gamedirector `0x4bc09772`, cars/desta `0x13b24490`

**There is NO total-stream-length field in the header** (see F13) — this is a hard-won negative result.

**Type table is PER ARCHIVE:**
- gui: `7 = Script` (types: 0 IndexBufferPool, 1 VertexBufferPool, 2 Texture, 3 FrameResource, 4 Table, 5 FrameNameTable, 6 MemFile, 7 Script, 8 Sound, 9 XML, 10 Cutscene, 11 Mipmap)
- ingame: `3 = Script` (types: 0 Table, 1 NAV_HPD_DATA, 2 MemFile, 3 Script, 4 SoundTable, 5 XML)
- gamedirector: `4 = Script`

**Block section:** `'UEzl'` + u32 blockSize (0x4000) + u8 version (4). Zlib blocks: 32-byte header (`78 da` payload), raw length `0x20`, window `0x14000`, flags `0x0001`, `0x0F`, `0x08`, deflated length, 12 zeros. Terminator: u32 0 + u8 0.

**Resource stream grammar:** Sequence of `u32 typeIndex | u32 sectionSize` where `sectionSize` = byte distance to NEXT section. gui.sds = 88 sections.

**Script section layout (including the 8-byte section header; offsets are relative to the section start, so version sits at payload+8 and `fieldA` at payload+10):** [audit B-09]
```
u32 typeIndex       ← +0
u32 sectionSize     ← +4 (byte distance to the NEXT section)
u16 version (2)     ← payload+8
u32 fieldA          ← payload+10 (== XML SlotRamRequired)
12 zero bytes       ← always zero in every shipped archive checked
directory records until section end
  u32 dirId
  u16 dirPathLen
  dirPath
  u32 fileCount
  per file:
    guid (16 bytes)
    u16 pathLen
    path
    u32 size
    chunk data
```
**NO extra flag byte between GUID and pathLen** — this was a critical bug in early parser.

**XML index:** `<ResourceInfo>` elements with `<TypeName>Script</TypeName>`, `<SlotRamRequired>`, `<SlotVramRequired>`, `<OtherRamRequired>`. **Order of Script resources in XML matches order of Script sections in stream** (verified across all 3 archives). Header 0x1c/0x20/0x24 = sum of ALL 147 resources' RAM/VRAM/Other.

**fieldA semantics (FORMULA CONFIRMED 2026-12-04):**
```
b      = (sum of XML <SlotRamRequired> of all resources BEFORE this one) mod 4
off    = b
for each chunk: off = align4(off) + chunkSize      # align4(x) = (x+3)//4*4
fieldA = off - b
```
A fresh Phase 4 recheck matched **561/564** Script sections in the workspace as found; all three mismatches are in the installed, modified `pad1` archive (stored/predicted: sec8 54119/54118, sec9 55361/55364, sec10 3825/3824), while every pristine section checked matches. [audit 4.1.1] The same value lives in two places: `fieldA` (u32 at Script-section payload+10) and `<SlotRamRequired>` of the matching `<ResourceInfo>` in the XML index. Header 0x1c = sum of all `<SlotRamRequired>`. The arithmetic formula is confirmed offline; the interpretation that the engine lays all resources into ONE runtime RAM arena in XML-index order, or consumes that layout as described, remains a **hypothesis**, not a measured engine mechanism. [audit B-13][audit 4.1.5] `fieldA` is documented here as a declared RAM value, not as a proven runtime arena allocation and not as a Lua-heap measurement. [audit B-13]

**The old patcher rule `fieldA += delta` is WRONG.** Growth of a chunk shifts paddings at the boundaries *and* changes `ram_before` (hence `b`, hence paddings) of every LATER Script resource in the same archive, so the declared values of later sections become stale. Correct rule: recompute the whole chain forward in section order.

**Alignment absorbs small growths.** A +1 byte chunk growth inside a Script section does NOT change the section's correct `fieldA` (54118 stays 54118) because the 4-byte padding at a chunk boundary shrinks by one. Therefore `fieldA += delta` produces a **stale** value even for a +1 growth. `nilconst4` (+4) and `nilconst8` (+8) are genuinely consistent with the formula (54122 / 54126) and still crash, so fieldA staleness alone does not explain the crash.

**Script GUID:** 16 bytes, stable per path. None of the tested digest constructions — md5 / sha1 / sha256 / sha3-256 / blake2b / blake2s / crc32 over the path or over the chunk — matched in 180 (guid, hash) pairs over all 30 script files of pristine `ingame.sds`. That disproves the tested constructions only; whether preserving the identifier is sufficient at runtime, or how the engine derives or uses it, remains **UNVERIFIED**. [audit B-27]

---

## F9. Mafia: Definitive Edition (2020) — Different Game

- **AppID 1030840** (vs 1030830), build 16502642
- **HavokScript** (not Lua), SDS v20 + Oodle + checksums
- **Steam linked statically** — no `steam_api64.dll`
- **MafiaMP** (MafiaHub OSS) — clause 5 forbids derivative works without permission
- **MafiaCoop / JustAddMP** — no licence = all rights reserved
- **Transferable IDEAS only:** host-owned story, Chapter Replay late join, save-block snapshot resync, per-instance Documents redirect via SHGetFolderPathA hook, mock Steam DLL for bot tests, virtual XInput for bots
- **NOT transferable:** code, netcode (MafiaMP = dedicated server + UDP), SDS v20/Oodle, HavokScript

---

## F10. M0 In-Game Results — the patched archive loads, then the engine breaks

**Historical session record (December 2026):** the rows below came from runs in `D:\Mafia2DE_test` with `drive2.py`; their run directories and screenshots were later deleted at the owner's request, so these rows cannot be independently re-verified today and are not fresh proof. [audit B-24]

| # | Archive | SHA-256 (16) | File size | Uncompressed stream | Verdict |
|---|---------|--------------|-----------|---------------------|---------|
| 1 | Steam original (control) | `f785015d6cd767db` | 842 537 | 3 138 844 | ✅ alive after the 20 s gameplay wait; driver closed it |
| 2 | Rebuild only (no content change) | `7cdc37ce34d2a523` | 843 043 | 3 138 844 | ✅ alive after the 20 s gameplay wait; driver closed it |
| 3 | Same-size edit (`onTick`→`onTicK`) | `323cea21e4d72c57` | 843 043 | 3 138 844 | ✅ alive after the 20 s gameplay wait; driver closed it |
| 4 | No-op probe spliced | `b4235376fef7f34c` | 843 054 | 3 138 935 (+91) | ❌ **exit 2147483651 = `0x80000003`** during the 20 s wait |
| 5 | Full marker spliced | `570d0db3281b7d07` | 844 457 | 3 145 467 (+6 623) | ❌ **exit 2147483651 = `0x80000003`** during the 20 s wait |
| 6 | Older marker build | `186bf26c3799035f` | 844 468 | — | ❌ **exit 2147483651**; OS Application Error 02.12.2026 23:21:44 local, fault offset `0xdb6178` |

- **The exit code is OS-provided:** `2147483651` = `0x80000003` = NTSTATUS `STATUS_BREAKPOINT`. The "crashed" verdicts are therefore OS-attested, not inferred. (`drive2.py` detects the exit via `proc.poll()` and prints `proc.returncode`; it never reads the Windows event log.)
- **`3221225477` = `0xC0000005` = `STATUS_ACCESS_VIOLATION`** — a different fault, used by the GUI family (F11).
- **Historical "archive accepted" record.** The session transcript reports that in each of the five bisection runs the driver reached step 6 and took `gameplay.png`, and that the crash happened during step 7 (`wait 20s`). With the visual evidence deleted, treat this as a historical session record, not an independently reproduced result. [audit B-24]
- **Marker execution was never observed or proven.** No `m0_*.txt` report was found in the test install; absence of a report does not prove that the marker never executed. **M0 is NOT achieved.** [audit B-06]
- **Local timezone = UTC+2** (established by correlating a transcript UTC timestamp with an installed-file mtime). The single OS Application Error event (02.12.2026 23:21:44 local = 21:21:44 UTC = 02.12) belongs to run #6, **not** to the 03.12 runs; on 03.12 WER wrote no separate Application Error entries.
- **Correction to an earlier reading of the session transcript:** the absence of `07_gameplay.png` in `m0_v2`/`m0_noop` proves nothing — that filename comes from an older `drive2.py`; the current driver writes `gameplay.png`, present in all five runs.

### F10a. The definitive 17-variant axis table (2026-12-04)

All runs: `python -I drive2.py --steps ui_steps.json --label axis_<name> --clean-reports --seconds 30`, test copy only. Installed into `D:/Mafia2DE_test/pc/sds/tables/ingame.sds`.

| variant | size | stream diff | stream | xml | hdr fieldA | verdict |
|---------|------|-------------|--------|-----|------------|---------|
| hdrslotram1000 | 3138844 | 0B/+0 | same | same | differs | OK | survived |
| nilconst1 | 3138845 | 1450578B/+1 | differs | differs | differs | sec8:54119!=54118 | **CRASH 0x80000003** |
| nilconst1_sdsload | 3138845 | 1424242B/+1 | differs | differs | differs | sec9:55362!=55361 | **CRASH 0x80000003** |
| nilconst1_stale | 3138845 | 1450577B/+1 | differs | same | differs | OK | **CRASH 0x80000003** |
| nilconst1_vars | 3138845 | 1446349B/+1 | differs | differs | differs | sec9:55361!=55364 | **CRASH 0x80000003** |
| nilconst2 | 3138846 | 1529325B/+2 | differs | differs | differs | sec8:54120!=54118 | **CRASH 0x80000003** |
| nilconst4 | 3138848 | 1441620B/+4 | differs | differs | differs | OK | **CRASH 0x80000003** |
| nilconst8 | 3138852 | 1578526B/+8 | differs | differs | differs | OK | **CRASH 0x80000003** |
| **pad1** | **3138845** | **1447257B/+1** | **differs** | **differs** | **differs** | **sec8:54119!=54118** | **CRASH 0x80000003** |
| **pm_broken** | **3138844** | **2B/+0** | **differs** | **same** | **differs** | **OK** | **survived** |
| ramoff1000 | 3138844 | 2B/+0 | differs | differs | differs | sec8:55118!=54118 | **CRASH 0x80000003** |
| ramoff_other | 3138844 | 0B/+0 | same | differs | differs | sec8:54118!=54117 | survived |
| tail1 | 3138845 | 1B/+1 | differs | same | differs | OK | **CRASH 0x80000003** |
| tail4 | 3138848 | 1B/+4 | differs | same | differs | OK | **CRASH 0x80000003** |
| tail8 | 3138852 | 1B/+8 | differs | same | differs | OK | **CRASH 0x80000003** |
| vramoff1 | 3138844 | 0B/+0 | same | differs | differs | OK | survived |
| xmltext | 3138844 | 0B/+0 | same | differs | differs | OK | survived |

**Variant SHA-256 prefixes and file sizes:**
```
ingame.hdrslotram1000.sds      843043 0dd10fdd7362a141
ingame.nilconst1.sds           843076 d44457d4a1c9a44a
ingame.nilconst1_sdsload.sds   843079 9317285ec84f42e9
ingame.nilconst1_stale.sds     843076 7dd2a4c2051660ba
ingame.nilconst1_vars.sds      843077 6d8ae982d2a94e23
ingame.nilconst2.sds           843073 b00f81fea502afea
ingame.nilconst4.sds           843061 5e4adc453f5c688f
ingame.nilconst8.sds           843091 3719bc4cae137eb7
ingame.pad1.sds                843076 e1fab153d844fd02
ingame.pm_broken.sds           843042 ffea206de1f3ac17
ingame.ramoff1000.sds          843043 dfc4e50d75da1baa
ingame.ramoff_other.sds        843043 e106ecaadacc1dee
ingame.tail1.sds               843042 2787382e839a0aff
ingame.tail4.sds               843042 3d92bf0e423180df
ingame.tail8.sds               843045 e902b4a0fcba6ea8
ingame.vramoff1.sds            843043 b17c1b0a879ce3e5
ingame.xmltext.sds             843043 38a008424ac40447
```

**Observed correlations over the 17 tested axis variants, with the two earlier controls noted where included (not a causal rule):** [audit B-04]
- Every tested variant whose uncompressed stream LENGTH changed crashed: `tail1/4/8`, `nilconst1/2/4/8`, `pad1`, `nilconst1_*`. [audit B-05]
- Direct changes to a Script section's stored fieldA crashed in the tested rows: `nilconst1/2` stale by +1/+2, `nilconst1_vars` sec9 +3, `nilconst1_sdsload` sec9 +1, `ramoff1000` +1000 (with its length unchanged). [audit B-05]
- One length-preserving, invalid-`ncode` edit survived: `pm_broken` (ncode corrupted to 0x00100000, same length). This shows only that this particular invalid corruption survived; it does not show that runtime Lua rejection is harmless or that valid chunk structure/content changes are safe, which remain untested. [audit B-12]
- The tested zero-stream-byte-change rows survived (`ramoff_other`, `hdrslotram1000`, `vramoff1`, `xmltext`, `samesize`, `rebuild`).
- `nilconst4`/`nilconst8` are **formula-consistent** (fieldA = 54122 / 54126) and **still crash** → fieldA staleness alone does not explain the crash.
- No `m0_*.txt` report was produced in the crashing variants; marker execution was not observed or proven. [audit B-06]
- All 12 axis crashes stopped before the Chapter-1/gameplay steps in the preserved run logs, whereas the historical original-M0 record places the crash after gameplay; equal exit codes do not prove one fault. [audit B-02][audit B-03]

---

## F11. GUI-archive crash family (HARNESS ARTEFACT — RESOLVED 2026-12-04)

| Archive | Outcome |
|---------|---------|
| `gui/nopatch`, `gui/same` | ✅ survived 75 s (liveness only) |
| `gui/pad`, `gui/pad1`, `gui/pad100`, `gui/pad1000`, `gui/pad2000` | ❌ crash after ~7.5–8.5 s, exit `3221225477` (`0xC0000005` ACCESS_VIOLATION) |
| `M0GUI`, `Gv_read`, `Gv_io` (gui) | ❌ crash, `0xC0000005` |
| `M0FULL` (ingame) | ⚠️ **INVALID** — see the correction below |
| `v_read`, `v_fenv`, `v_pairs`, `v_io` (ingame) | ⚠️ **INVALID** — see the correction below |

**Resolution (offline re-verification):** Every archive recorded as crashing has a **broken section table** (`check_sections` → "broken section table at offset 871835"). Every surviving one is intact. This offline broken-table correlation is confirmed; the historical runtime crash/survive outcomes in the table were not re-run and no GUI run logs survive, so they stand as history, not fresh proof. [audit 4.4.2] There is no second engine crash family on this evidence — the GUI rows are a harness artefact. Do not attribute one to the other.

> ### ⚠️ CORRECTION (2026-12-03, offline re-verification) — the "survived 90 s" rows are void
>
> The six ingame rows that were recorded as "✅ survived 90 s" (`M0MIN`, `M0FULL`, `v_read`,
> `v_fenv`, `v_pairs`, `v_io`) **do not mean what they say**. Verified offline:
>
> 1. **The archives themselves are broken.** Every one of them has a **broken section table**
>    (`check_sections` → "broken section table at offset 871835") and an **invalid
>    `SdsLoad.lua` chunk** — the last byte of the chunk was flipped (`0x00`→`0x58`, the low
>    byte of the trailing proto's `upvalue_names` count, 0→88), so the game's own Lua rejects
>    it (rc=8).
> 2. **They patched the wrong script.** `out/manifest_M0MIN.json` shows the patch was applied to
>    `/scripts/common/SdsLoad/SdsLoad.lua`, **not** `PoliceMan.lua`. So they say nothing about
>    the PoliceMan axis.
> 3. **"Survived" only ever meant "the process was still alive".** `exp_marker.py` does not
>    click, does not steer and sends stdout to DEVNULL; `launch_and_wait.py` prints
>    "b) archive accepted: yes" under the condition `crashed is None and elapsed > 30` and then
>    *terminates* the still-running game at the timeout. `out/launch_and_wait.log` ends with
>    "c) marker report: absent". **No marker report was ever produced by any of them, so
>    gameplay was never proven to be reached.**
>
> The only runs recorded as reaching gameplay are the historical `drive2.py` bisection runs in F10 (visual evidence since deleted — historical session record, not independently reproduced). [audit B-24] Treat the GUI rows as "process alive at timeout" only.

---

## F12. Crash Forensics — the engine's Human2-config assertion

Derived offline from the exe with `pefile` + `capstone` (`local/mafia2de/m0/out/probe_assert*.py`). **No game runs were needed.**

- **Crashing function:** VA `0x140db6160`, PE `.pdata` bounds `0x140db6160..0x140db61a2`. The `int3` is at **RVA `0xdb6178`**.
- **What it does:** reads a byte at `[this+0x68]`, loads the runtime global `0x14313a4c0` (BSS — zero in the file image, filled at runtime), compares the two via callee `0x140dad310`; `test al,al; jne ok` → on mismatch executes `int3`.
- **The callee** compares against these config paths:
  - `/config/human2config.xml`
  - `/config/human2controlstyles.xml`
  - `/config/human2scriptdamages.xml`
  - `/config/human2animstyles.xml`
  → the assert lives in the **Human2 config subsystem**, and the global is a "current config name/kind" set up earlier at runtime.
- **The success path** fetches a manager through `0x1406ec830` (a global-pointer getter: `mov rax, [rip+…]; ret`), calls its vtable slot `+0xe0`, and reports `"Human2Config"` through `0x140730e90` (a list-walking reporter).
- **`"Human2Config"` is a resource/config name on the SUCCESS path, not an error message.** An earlier reading of the branch polarity got this backwards and has been corrected.
- **The method has ZERO direct call sites** — the `call rel32` scan over `.text` finds none, because it is reached only through the vtable. Direct-call scanning alone is therefore blind to this class of callee.
- **Vtable location:** RVA `0x3272c40` (file offset `0x1d75040`), entry index **8**. ⚠️ **This exe's dispatch table stores 32-bit RVAs, not 64-bit VAs** — searching the file for the 8-byte VA `0x140db6160` returns nothing; searching for the 4-byte RVA `0xdb6160` finds it. Do not repeat the 8-byte search.
- **8 rip-relative references to the global `0x14313a4c0`** exist in the exe (at `0x14006a3a4`, `0x140d889bb`, `0x140d89361`, `0x140d893bf`, `0x140d90285`, `0x140da3d90`, `0x140db6168`, `0x14181feb0`) — the setter of that global is among them and is **not yet identified**.

**Still unexplained (U8):** why does patching `ingame.sds` lead the engine into a Human2-config type check, and why does it fire only ~20 s after gameplay starts. **F14a narrows it:** the four Human2 configs are resources #13–#16 of the *same* archive, *after* the patched resource #8 — so the assert most likely means "the archive load was aborted before the configs were registered", not "the config subsystem itself broke". The missing piece is why resource #8 cannot be loaded once it grows.

---

## F13. Negative Results — what the archive format does NOT contain

Proven by targeted probes; each of these is a hypothesis that is now **disproven**.

- **No total-stream-length field in the SDS header.** Header offset `0x08` = `0x4350` is the platform tag `PC\0\0`, **not** a size. There is no field anywhere in the 0x48-byte header that stores the uncompressed stream length.
- **The XML carries no size / CRC / hash fields at all.** The full 57 014-byte XML was dumped: 147 `<ResourceInfo>` blocks; tag histogram `ResourceInfo / CustomDebugInfo / TypeName / SourceDataDescription / SlotRamRequired / SlotVramRequired / OtherRamRequired / OtherVramRequired` = **147 each**; the scripted search for `<Size>`, `<UncompressedSize>`, `<Length>`, `<CRC>`, `<Hash>`, `<Checksum>`, `<FileSize>` found **nothing**. A `<ResourceInfo>` for a Script resource carries only `TypeName`, `SourceDataDescription` ("not available") and the three RAM/VRAM numbers.
- **The 16-byte script GUID matches none of the tested digest constructions.** It is stable per path; md5 / sha1 / sha256 / sha3-256 / blake2b / blake2s / crc32 over either the path or the chunk: 180 (guid,hash) pairs, 0 matches. This disproves the tested constructions only — how the engine derives or uses the identifier, and whether preserving it suffices after mutation, is **UNVERIFIED** [audit B-27].
- **The 12 reserved bytes after `fieldA` in a Script section header are zero in every shipped archive.**
- **`fieldA == XML SlotRamRequired` holds exactly** in every checked archive (the three pristine backups: 242 sections, 0 mismatches — F15), and `fieldA ≈ sum(chunk sizes) + small per-file overhead`. [audit 4.2.1]
- **Block-count hypothesis DISPROVEN.** Across all five bisection archives the compressed-block count is **192**, the section count is **147**, the type table is byte-identical (SHA `58c9a07d034507fd`, length 119) and the type-index sequence is byte-identical (SHA `ed10fefa8d52b6cf`). **Only the uncompressed stream length differs** (3 138 844 → 3 138 935 → 3 145 467). Growth does **not** add a 193rd block. Source: `out/probe_blocks.py`.

**Consequence:** the checked structure excludes a stale length field, a stale checksum and a stale block count. A "stale GUID" explanation is neither supported nor excluded — no tested digest construction matched, but the engine's derivation/use of the identifier is unknown [audit B-27]. The remaining live candidates are (a) chunk *structure* (new nested prototype / extra instructions / extra constant) and (b) something the engine computes from the resource at runtime.

---

## F14. New offline results (2026-12-03/04) — the Human2 configs live in the archive we patch

All of it derived offline from the exe, the archives and the game's own Lua DLL. **No game runs were needed and none were made.**

### F14a. Where the four Human2 configs come from

`out/probe_config_sections.py` dumps every XML resource of `ingame.sds`:

| section | stream offset | size | path |
|---|---|---|---|
| 12 | 1 094 303 | 94 421 | `/config/AI/speech_slots/speech_slots` |
| **13** | 1 188 724 | 13 221 | **`/config/human2animstyles`** |
| **14** | 1 201 945 | 73 756 | **`/config/human2config`** |
| **15** | 1 275 701 | 23 129 | **`/config/human2controlstyles`** |
| **16** | 1 298 830 | 58 695 | **`/config/human2scriptdamages`** |

These are the four paths the assert's callee probes (as `…​.xml`). **They are resources #13–#16 of
`ingame.sds` — the same archive we patch, and *after* the patched resource #8 in stream order.**

→ **Working hypothesis, folded into H9 (formerly labelled G1):** if loading resource #8 aborts the archive load, the Human2 configs are never registered, and the first human of the checked type hits the `int3` at `0xdb6178`. This is a hypothesis, not an established causal chain, and it does not establish that the marker never executed or that the police scripts were never loaded. [audit B-29][audit B-06]

### F14b. The XML diff between the survivors and the crashers is ONE integer

`out/probe_variant_xml.py`, block-by-block over the 147 `<ResourceInfo>` blocks:

- ORIG / rebuild / same-size: XML byte-identical (sha1 `be177fdb4865`).
- noop / old-marker / full-marker: the XML differs from ORIG **only** in block 8's
  `<SlotRamRequired>` — 54118 → **54209 / 60002 / 60741**. Header `0x1c` grows by the same delta.

### F14c. RAM-tag strings do have code references; runtime consumption remains unknown

The six RAM-tag strings have rip-relative LEA references: TypeName at `0x140735b49`, SourceDataDescription at `0x140735b67`, SlotRamRequired at `0x140735b80`, SlotVramRequired at `0x140735b96`, OtherRamRequired at `0x140735bac`, and OtherVramRequired at `0x140735bc2`. Their string addresses quoted earlier (for example `0x1890920`) are **RVAs**, not VAs. [audit 4.7.6] The references feed helper functions at `0x140735bf0` and `0x140735c80`; the old "zero rip-relative references / almost certainly inert" inference is refuted. [audit 4.7.6]

The zero-8-byte-VA-pointer-table observation alone does not establish inertness. No runtime consumer of the values was identified in the audit, and H10/H11 remain open hypotheses. [audit 4.7.6]

### F14d. The real Lua heap was measured — `fieldA` is NOT the Lua heap size

> **Correction (2026-12-04):** the earlier title of this section, "the RAM-arena hypothesis is
> dead", was **wrong as stated**. The offline formula reproduces the declared `fieldA` values
> (F8/F14e); the *runtime* claim that the engine lays all resources into one arena in XML-index
> order remains a **hypothesis**. [audit B-13] What the measurement below disproves is the
> narrower claim that "`fieldA` must equal the Lua heap usage of the section".

`local/mafia2de/m0/luamem.c` loads the chunks into the **game's own** `Lua_ReleaseDLL.dll` with a
counting allocator (`lua_newstate` + `lua_setallocf`/`lua_getallocf` round-trip verified):

| section / chunk | chunk bytes | Lua heap |
|---|---|---|
| police section (10 scripts) | 54 107 | **48 766** (`fieldA` = 54 118 → 11 % headroom) |
| `PoliceMan.lua` original | 4 394 | 5 005 |
| `PoliceMan.lua` noop splice | 4 485 | 5 005 |
| `PoliceMan.lua` full splice | 11 017 | 9 968 (ratio 0.90) |

The no-op spliced chunk is **4 485 = 4 394 + 91** bytes; the full splice is **11 017** bytes. [audit B-11]

**All four chunks load and run cleanly in the game's Lua** (`luaL_loadbuffer` ok, `pcall` rc=0).
→ *"fieldA does not cover the Lua heap"* is **disproven**; *"the chunk is malformed"* is
**disproven**. The crash is not a Lua-heap problem and not a bad-chunk problem.

### F14e. `fieldA` formula confirmed; no tested GUID digest construction matched

`out/probe_fieldA.py` parsed every Script section of all **227 archives that ship Lua** (272
sections) in a historical run; that run was not repeated during this audit. [audit B-27]

- `fieldA - sum(chunk)` takes values **0…85** (`fieldA == sum(chunk)` in 89/272 sections);
  `fieldA == size`, `size-26`, `size-18` and "end of last chunk − payload start" are **0/272**.
  The exact formula is **now known** (see F8).
- The 16-byte identifier: across the examined archives the historical run reported no path whose content differs while the id stays the same, and no path whose content matches while the id differs. This is evidence about the examined comparison sets and tested constructions only; it does not prove that reusing the GUID is sufficient at runtime or that the engine never content-derives it. [audit B-27]

### F14f. The "never run" experiment archives are broken — do not run them as-is

- `expA_same_size.sds` differs from ORIG in **exactly one byte**: the last byte of the
  `SdsLoad.lua` chunk (section 9, byte 32937) `0x00`→`0x58` — the low byte of the trailing
  proto's `upvalue_names` count (0→88). The chunk no longer parses; the game's Lua rejects it
  (rc=8).
- `expB_pad16.sds` / `expB_pad5721.sds` padded the stream without repairing the section table →
  `check_sections`: "broken section table at offset 871835".

**They must be rebuilt before they can serve as the missing rung.**

---

## F15. Per-section RAM field at payload+10 (CONFIRMED 2026-12-04)

**EVERY section (not just Script) carries its own declared RAM at payload+10, and it equals the XML `<SlotRamRequired>`.** u16 at payload+8 is a per-type version. Verified:

- ingame.sds: 147 sections → 0 mismatches, versions {Table:2, NAV_HPD_DATA:0, MemFile:2, Script:2, SoundTable:2, XML:3}
- gui.sds: 88 sections → 0 mismatches, versions {IndexBufferPool:2, VertexBufferPool:2, Texture:2, FrameResource:28, Table:2, FrameNameTable:3, MemFile:2, Script:2, Sound:5, XML:3, Cutscene:3, Mipmap:2}
- game_director.sds: 7 sections → 0 mismatches, versions {FrameResource:28, FrameNameTable:3, Actors:4, MemFile:2, Script:2}

Measured per-section declared RAM vs section length (ingame.sds): sec0 Table 370394/363940, sec1 NAV_HPD_DATA 7816/7778, sec2-7 MemFile 13217/13150, 643/579, 5638/5567, 5975/5911, 4753/4691, 352229/352166, sec8 Script 54740/54118, sec9 Script 56430/55361, sec10 Script 4024/3825, sec11 SoundTable 218444/259581, sec12+ XML → declared RAM 0.

---

## F16. sdsconfig.bin structure (FULLY PARSED 2026-12-04)

1618 bytes at `pc/sds/sdsconfig.bin`. Header (12 bytes) is **plaintext**: magic `psds`, u32 version = 2, u32 = **668** (offset within the decoded body where the binary tail begins — NOT the name count). Body (1606 bytes) is **XOR-0xFF encoded**: **55 NUL-terminated names** (`default`, `city`, `shop`, `game_script`, `player`, `police_char`, `car_univers`, `base_anim`, `weapons`, `char_univers`, `gui`, `sky`, `tables`, `default_sound`, `particles`, `city_univers`, `city_ground`, `generate`, `mapa`, `sound_city`, `script_sounds`, `anims_city`, `city_crash`, `small`, `generic_speech_normal`, `generic_speech_gangster`, `generic_speech_various`, `generic_speech_story`, `director_lua`, `generic_speech_police`, `text`, `ingame`, `ingame_gui`, `dabing`, `h_char`, `2x1h_char`, `2h_char_in_one`, `pedestrians`, `10x1l_char`, `l_char`, `2x5l_char_in_one`, `5l_char_in_one`, `5x1l_char_and_1x5l_char_in_one`, `cars`, `11x1car`, `car`, `5x1car_and_2x3car_in_one`, `3car_in_one`, `scripts`, `script_2x1mission_script`, `mission_script`, `script`, `script_big_mission_script`, `big_mission_script`, `big_script`) occupying body offsets 0..667, then a **938-byte binary tail** of 3-byte-ish records separated by 0xFF. **No sizes anywhere in it.**

---

## F17. Other config files (no sizes)

- `pc/sds/DataCL.txt` = `DataCL192488` (12 bytes)
- `pc/sds_XX/sds_list.txt` — 491 lines of resource names (e.g. `fmv\dlc_ja_2207.xml`) in **br/jp/kr/latam/pl/sc/tc**, and **744 lines** in **cz/de/fr/it/ru/spa**. [audit 4.7.2]
- `pc/sds_XX/dabing_resources.xml` — 941 600 bytes, lists source paths under `c:\p4v\buildmachine_luciano_rye_development\mafia2\edit\sounds\dabing\script\...`.
- **`sds_en` has neither `sds_list.txt` nor `dabing_resources.xml`; these files were checked only in the locales named above.** [audit 4.7.2]
- **No sizes in any of them.**

---

## F18. The exe contains NO occurrence of 3 138 844 in LE or BE u32 form

Searched the entire `Mafia II Definitive Edition.exe` for both byte orders of the uncompressed stream length (3 138 844) and the file size (842 537): **3 138 844 → 0 hits LE and BE; 842 537 → 1 LE hit at file offset 0x777c3, 0 BE — uninvestigated, labelled unknown per stop-order.**

---

## F19. Marker-report provenance = luamem32 (game writes no log)

The `m0_*.txt` files that `drive2.py` polls come from the **offline `luamem32.exe` harness**, NOT from the game. The game writes NO log file — `%USERPROFILE%\Documents\My Games\Mafia II Definitive Edition\` contains only `Data/profiles/<steamid>/settings.xml`, `Data/vfs.bin`, `Saves/<steamid>/profile.dat`, `Saves/<steamid>/sav1.dat`, `Saves/<steamid>/sav100.dat`, `Saves/last.dat`. No `m0_*.txt` anywhere in the test install.

---

## F20. Checked crash-output probes were negative; the VEH mechanism is UNVERIFIED

The historical trace summary records only CREATE_PROCESS / LOAD_DLL / CREATE_THREAD events and then EXIT_DEBUG_EVENT, with **no EXCEPTION_DEBUG_EVENT recorded**. The configured WER LocalDumps directory was also empty when checked. [audit 4.5.5] These observations do not by themselves establish that an engine VEH swallowed the breakpoint, that the engine handled the exception, or that every debugger approach is a dead end; that mechanism remains **UNVERIFIED**. [audit 4.5.5]

---

## H1–H11: Hypotheses (Not Proven)

| ID | Hypothesis | Status | Blocker |
|----|------------|--------|---------|
| H1 | `package.loadlib` from a patched game script loads a native DLL and `luaopen_X` receives a usable `lua_State*` | **Unproven hypothesis** — `package`/`loadlib` exist in the exe's `luaL_Reg` tables, but shipped scripts never use them and the script sandbox may restrict them | Needs compiled DLL + patched archive + M0 |
| H2 | `game.delayed.CreateDelayedSynchroObject` gives per-frame callback | 2494 calls, semantics unknown | Need Ghidra + bytecode trace |
| H3 | 2nd character = NPC + `SetControlStyle(FREE)` + scripted control | Plausible from API | Quality unknown; no player locomotion |
| H4 | Real 2nd player needs C++ actor creation + input hook | Deep RE required | Not M0/M1 goal |
| H5 | Legacy `ISteamNetworking` works polling-mode (no callbacks) | Untested | Need DLL export check |
| H6 | `SteamMatchMaking009` lobby works under our AppID | Untested | Need to verify interface creation |
| H7 | `LUA_PATH`/`LUA_CPATH` honoured at runtime (`setpath` in exe) | Untested | Need runtime probe |
| **H8** | **The crash is caused by the *structure* of the spliced chunk (new nested prototype / extra instructions / extra constant), not by the archive growing** | **WEAKENED but NOT disproven (2026-12-04).** `pm_broken` (ncode corrupted, same length, chunk no longer parses) **survives** → a chunk the game's Lua *rejects* is harmless. But `pm_broken` is not a *valid* restructured chunk — it is an unparseable one, and the engine may simply skip it. A valid re-dump with a different proto tree at **identical** stream length is still untested. **Hypothesis, not fact** | Needs a **valid** length-preserving structural variant (`expA`/`expB` are broken, F14f) |
| **H9** | **The crash is caused by the archive *growing* (resource #8 can no longer be loaded, which aborts the archive load, so the Human2 config resources #13–#16 are never registered)** | **SHARPENED, still NOT proven (2026-12-04).** The 17-run axis table narrows the trigger to *uncompressed stream length changing* OR *a Script section's stored fieldA changing* — but `nilconst4`/`nilconst8` are formula-consistent and still crash, and `ramoff1000` crashes with **no** length change, so "growth" alone does not explain it. **Hypothesis, not fact** | Needs a length-preserving *and* fieldA-preserving content change, plus a shrink test |
| **H10** | **The engine stores or derives an expected uncompressed stream length (3 138 844) and any deviation aborts the archive load** | **Hypothesis, explicitly NOT confirmed (2026-12-04).** Supported: every length-changing variant crashed, including `tail1/4/8` (append at the stream tail, no Script section touched). Contradicted: the exe contains **no** occurrence of 3 138 844 in LE or BE u32 form (F18) — so the value is not hardcoded there. Where else it could live is **unknown** | Needs the shrink test and/or a Ghidra hunt for the length comparison |
| **H11** | **The engine compares each Script section's stored `fieldA` against a value it recomputes, and a mismatch aborts the load** | **Hypothesis, explicitly NOT confirmed (2026-12-04).** Supported: `ramoff1000` changed only sec8's stored fieldA (2 stream bytes, same length) and **crashed**; `ramoff_other` changed only the XML slot of block 0 and **survived**. Contradicted: `nilconst4`/`nilconst8` are formula-consistent and still crash; `nilconst1_stale` has a stale fieldA and crashes for a different reason. **Hypothesis, not fact** | Needs the shrink test and/or a Ghidra hunt for the fieldA comparison |

### A discriminating experiment is still missing (2026-12-04); the proposal below is not decisive as specified [audit B-16]

**Audit correction [audit B-16]:** the grow-one-chunk/shrink-another compensation variant below changes two chunks at once, so a crash could not be attributed to a single axis, and the runbooks' "Variant C" (rename + compensation) is already length-neutral. Treat the text below as the historical proposal, not a validated experiment design. A replacement must be planned later with one explicit structural axis and a valid same-length control; none is designed here.

One variant was proposed to separate "the engine checks the **length**" from "the engine checks the
**fieldA**" from "the engine checks the **content**":

> **A variant whose uncompressed stream length stays exactly 3 138 844 and whose stored fieldA
> values stay exactly as the formula gives, but whose chunk *content* changes** — e.g. grow one
> chunk by N bytes and shrink another chunk in the **same** Script section by N bytes (keeping
> it valid Lua), with the fieldA chain recomputed **forward** and XML/header sums updated.

- If it **survives** → the trigger is length/fieldA, not content. The M0 marker can then be
  built as a same-size content swap.
- If it **crashes** → content is also part of the trigger, and the whole "length" framing is wrong.

A **shrink** variant (stream −N instead of +N) is the cheap companion test: it separates
"the length must *equal* 3 138 844" from "the length must *not grow*".

---

## U1–U13: Unresolved Questions

1. **Per-frame callback?** The searched generic names `onUpdate`, `onFrame`, `OnUpdate`, and `Update` had zero hits in the checked exe string search; `onTick` does occur at exe file offset `0x1849960`, and `PoliceMan.lua` defines it, but the invocation mechanism is unknown (delayed objects? `callbacks` table? events?). [audit B-08]
2. **`require` fallback to `package.loaders`?** If engine `require` fails on archive, does it try Lua loaders?
3. **Runtime `package.cpath` / `LUA_CPATH`?** Does game honour env vars?
4. **Actor creation from script?** Search `lua_api_map.json` for spawn/create/actor — not yet done.
5. **Thread ownership?** Game loop thread? Lua VM thread? `C_JobWorker` usage?
6. **Steam exports?** Does `steam_api64.dll` export `SteamAPI_SteamNetworking_v009`?
7. **MafiaMP architecture details?** Only public docs — no code access (licence).
8. **Why does a patched `ingame.sds` reach the Human2-config type check at all, ~20 s into gameplay?** The 8 rip-relative references to the global `0x14313a4c0` are known; the code that *sets* it is not identified. Also unknown: what exactly `[this+0x68]` holds and how it is supposed to match the global.
9. **Length vs. structure vs. content.** A **valid** length-preserving structural change has never been run (`pm_broken` is length-preserving but *invalid*). Unknown whether a same-size **content** change with a recomputed fieldA chain survives. A discriminating experiment is still missing, but the previously proposed "Variant C" (rename + compensation) is **NOT** decisive as specified — the rename is already length-neutral and compensation adds a second axis; a replacement with one explicit structural axis and a valid same-length control must be planned later [audit B-16].
10. **Shrink vs. grow.** All observed stream-length changes in the axis set were growth; `ramoff1000` crashed **without** a length change, so this question concerns the length axis specifically. Whether a *shrinking* stream crashes is still unknown, and the proposed test would help distinguish "exact length" from "growth is fatal". [audit B-05][audit B-15]
11. **Where does the expected uncompressed stream length live, if anywhere?** Not in the SDS header (F13), not in the XML (F13), not in `sdsconfig.bin` (F16), not in `pc/sds/DataCL.txt` / `sds_list.txt` / `dabing_resources.xml` (F17), and **not as a u32 in the exe** (F18). Unknown.
12. **Where does the expected `fieldA` live, if anywhere?** The formula reproduces it from the XML slots of the *preceding* resources, but the engine might compute it differently — the 14 localized copies of `dlc_betrayal_director.sds` have byte-identical chunks but different `fieldA` (78673/78674/78675/78676) because their other resources' localized MemFile tables differ. `dir_id` varies 1:1 with `fieldA` (390 distinct dirIds, none with two different fieldA), but **no hash over 16 candidate strings reproduces it** — it is a build-time artefact. Unknown.
13. **The single unexplained u32 in the exe.** One LE hit for 842 537 at file offset `0x777c3`; 0 hits for 3 138 844 in either byte order. Unexplained, deliberately **not chased** (stop-order 2026-12-04).

---

## Verified Experiment Results

### Round-trip Test (38/38 chunks)
- Read chunk → rebuild unchanged → compare: **structural equivalence confirmed** (byte-identical impossible due to source string length encoding; parsed length consumes exactly declared size — invariant holds).

### Offline Marker Test (10 environment modes listed below; historical result, not rerun during this audit) [audit B-10]
- Spliced `PoliceMan` chunk (9 injected instructions: `CLOSURE`/`GETGLOBAL`/`TEST`/`JMP`/`MOVE`/`CALL` ×2) executed in:
  - `default`, `sandbox`, `noio`, `empty`, `proven`, `provenbare`, `provenpcall`, `provenio`, `provenall`, `gameG`
- **All modes: rc=0, "call: ok"** (no crash)
- **Report file written** in modes with `io`: `provenio`, `provenall`, `gameG`, `default`
- **Both injected branches proven:** no-pcall path (`provenio`) and pcall path (`provenall`)

### Archive Verification (`verify_policeman.py`)
- Version/timestamp preserved ✓
- Section table consistent, same count ✓
- 30 script records, GUID/path preserved ✓
- Target chunk byte-identical, size field updated ✓
- Other 29 scripts byte-identical ✓
- Chunk loads via `lua51_disasm.load_chunk` ✓
- fieldA == XML SlotRamRequired per section (3/3) ✓
- fieldA grew by chunk delta (5884 bytes) ✓
- Header 0x1c/0x20/0x24 == XML sums ✓
- **RESULT: ALL OK**

### Test Suite (`test_sds_writer.py`)
- 6 test functions, 31 checks: **ALL TESTS PASSED**
- `test_round_trip`, `test_patch`, `test_patch_many`, `test_section_table`, `test_ram_budget`, `test_digest_stability`

### In-game Bisection (F10) — **historical session record**
- 5 archives (control, rebuild-only, same-size, no-op, full marker) were driven to gameplay with `drive2.py` according to the preserved session record; the screenshots/run directories have since been deleted, so this is not a freshly reproduced result. [audit B-24]
- Historical outcome: **3 survive, 2 crash with `0x80000003`**, with the crash recorded *after* gameplay in those original-M0 runs; this timing must not be generalized to the later axis crashes. [audit B-24][audit B-02]
- **Marker execution was never observed or proven** — no report file was produced in any run. [audit B-06]

### Axis experiment (17 variants, 2026-12-04) — **the sharpened picture**
- 17 variants covering stream-length, fieldA, XML, header, chunk-structure axes.
- Outcome: **5 survive, 12 crash with `0x80000003`**; with the two earlier historical controls included, the count is 7/12. [audit B-03]
- **Observed correlation, not mechanism:** every tested stream-length change and every direct stored-fieldA change crashed; the tested length-preserving content-only rows survived. All 12 axis crashes stopped before the gameplay steps, unlike the historical original-M0 post-gameplay record. [audit B-02]
- **pm_broken** (ncode corrupted, same length) **survived** — this establishes only the outcome for that one invalid-`ncode` corruption; runtime Lua rejection was not observed and valid structure/content changes remain untested. [audit B-12]
- **nilconst4/8** (formula-consistent fieldA, stream grows) **crash** — fieldA staleness alone doesn't explain it.
- **ramoff_other/hdrslotram1000/vramoff1/xmltext** (0 stream bytes changed) **survive**.
- **Marker execution was not observed or proven** in any crashing variant; no marker report was produced. [audit B-06]

### Crash-Forensics Probes (offline, no game runs)
- `probe_assert.py` → located the failing function via PE `.pdata`; found **0 direct call sites** (reached only via vtable).
- `probe_assert2.py` → identified the compared global, the callee, and the "assertion message" candidate. **Correction:** the candidate string is on the *success* path.
- `probe_assert3.py` → confirmed the global lives in BSS (zeroed at load, filled at runtime).
- `probe_assert4.py` → found the vtable entry (RVA `0x3272c40`, slot 8) and the four `/config/human2*.xml` paths.

### Negative Probes (F13)
- `probe_xml.py` → full 57 014-byte XML dumped; **no size/CRC/hash fields** anywhere.
- `probe_blocks.py` → block count 192, section count 147, type table and type-index sequence **identical across all five archives**; only the stream length differs.

---

## UI Navigation (Confirmed Working)

**Screen resolution:** 1920×1080 (full-res screenshots). Downscaled view in image viewer = ~890×500.

**Sequence (drive2.py + ui_steps.json):**
1. **Splash** "Press any key" — **click dismisses** (DirectInput mouse); `space` key does NOT work
2. **Main menu** — "THE STORY" at ~(770, 320) — click works
3. **Chapter select** — Chapter 1 at ~(480, 500) — click works
4. **Load screen** → **Gameplay** (Chapter 1 start)

**Key finding:** `/scripts/common/` scripts (including `PoliceMan.lua`) only load when **game session starts** (after entering gameplay), NOT at main menu. This is why M0 marker must be checked after Chapter 1 loads.

### The driver was rewritten by the owner — how input actually works

The current `drive2.py` (owner-rewritten, 263 lines) uses **`SendInput` with `KEYEVENTF_SCANCODE`**, because the game reads **hardware scancodes** via DirectInput, not virtual keys. The earlier `keybd_event(vk, …)` approach was **silently dropped by the game**. `KEYEVENTF_EXTENDEDKEY` is needed for the arrow keys.

**Two Windows caveats worth remembering:**
- **UIPI:** if the game runs elevated and the driver does not, Windows silently drops synthetic input.
- **Crash detection is `proc.poll() is not None` only** — the driver prints `the game exited with {proc.returncode}` and never reads the Windows event log. `2147483651` (`0x80000003`) and `3221225477` (`0xC0000005`) are therefore the primary crash evidence.

`KEYS` map in the current driver: `esc 0x01`, `enter 0x1C`, `space 0x39`, `w 0x11`, `s 0x1F`, `up 0x48`, `down 0x50`, `left 0x4B`, `right 0x4D`.

### The two run tools do different things — don't mix them up

| Tool | What it does | Does it navigate menus? |
|------|--------------|------------------------|
| `launch_and_wait.py <seconds>` | Launches the exe, deletes a stale marker report first, focuses the window at t=15s, then **only watches**: process liveness + presence of `D:\Mafia2DE_test\m0_M0_ingame_policeman.txt`. Captures stdout/stderr to `out/run_stdout.txt` / `out/run_stderr.txt`. | **No.** It never clicks anything. The game stays on the splash screen, so `/scripts/common/` never loads and the marker can never fire. Its "b) archive accepted" verdict is therefore only meaningful as "process stayed alive", not "reached gameplay". |
| `drive2.py --steps ui_steps.json --label <label> [--clean-reports] [--seconds N]` | Launches the exe, then **performs the menu navigation** described by `ui_steps.json` (waits / focus / move / click / key / screenshot / crop), checks for marker reports after every step, and keeps the game alive `--seconds` after the last step before terminating it. Captures stdout/stderr into `<label>/stdout.txt` / `<label>/stderr.txt`. | **Yes.** This is the tool that reaches gameplay. |

**Consequence for M0:** the marker can only be proven by `drive2.py`. `launch_and_wait.py` is useful as a *liveness* check (does the patched archive crash the game on load?) but it cannot prove marker execution, because it leaves the game on the splash screen.

### Test install archive inventory (re-verified 2026-12-04)

| File | SHA-256 (16) | Original vs test |
|------|--------------|-----------------|
| `pc/sds/tables/ingame.sds` | `e1fab153d844fd02` | **DIFF** — the **pad1 CRASHING variant** is currently installed (`ingame.pad1.sds`) |
| `pc/sds/gui/gui.sds` | `b2eb527ccc520b41` | SAME |
| `pc/sds/missionscript/game_director.sds` | `107fd30d9651122c` | SAME |

Original install `pc/sds/tables/ingame.sds` = `f785015d6cd767db`, 842 537 B — **unchanged**.

---

## Key Addresses & Offsets (From Phase 3/4 String Probes)

| Address | String / Function |
|---------|-------------------|
| `0x140a24830` | Script manager tick (3-state machine) |
| `0x140a20bf0` | `FUN_140a20bf0` — enumerates `/scripts/common/` prefix |
| `0x1407b3430` | "Lua RequireFile" — loads & executes chunk |
| `0x1405cb440` | `luaL_loadbuffer` |
| `0x1405cb600` | `lua_pcall(L,0,0,0)` |
| `0x1404593c0` | Only caller of script manager tick |
| `0x1405dc6b0` | `luaU_undump` — the game's own Lua chunk loader |
| `0x141c588e0` | Dev flag for `/scripts/common/import.lua` read |
| `0x141cd6ea8` | Script manager object pointer |
| `0x1430d7660` | Engine logger ring buffer (0x1400 bytes, NO reader) |
| `0x140db6160` | **M0 crash function** (`.pdata` bounds `0x140db6160..0x140db61a2`); `int3` at RVA `0xdb6178` |
| `0x140dad310` | Callee of the crash check — compares against the four `/config/human2*.xml` paths |
| `0x14313a4c0` | Runtime global (BSS) the check compares against — "current Human2 config kind" |
| `0x1406ec830` | Global-pointer getter (`mov rax,[rip+…]; ret`) used on the success path |
| `0x140730e90` | List-walking reporter — reports `"Human2Config"` on the success path |
| `0x3272c40` (RVA) | Vtable holding the crash method — **slot 8**, stores 32-bit RVAs |
| `0x1418e2f20` | String `"Human2Config"` (success path) |
| `0x18a7af8` | Context: `MyScript`, `import.lua`, `callbacks`, `persistObject`, `onCreate`, `onDestroy`, `/scripts/missions/`, `/scripts/common/nogame/`, `/scripts/common/`, `CommandBuffer`, `DelayBuffer`, `__scriptName`, `cmission`, `onLoadGameFinished`, `Main Game Script Machine`, `Translocator Script Machine`, `Game Script Machine %d`, `CBCommands` |
| `0x18e9758` | Context: `onMenuDeactivated`, `onMenuActivated`, `onQueryCallCost`, `/scripts/common/phonecalls.lua`, `C_TelephoneSpeechManager` |
| `0x1849960` | Context: `scripts`, `/scripts/common/Police/PoliceMan.lua`, `onGameInit`, `AddPoliceman`, `RemovePoliceman` |
| `0x18721d8` | Context: `/scripts/missions/`, `/scripts/common/nogame/`, `/scripts/common/`, `CommandBuffer`, `DelayBuffer`, `__scriptName`, `/scripts/`, `cmission`, `onLoadGameFinished`, `Main Game Script Machine`, `Translocator Script Machine`, `Game Script Machine %d`, `CBCommands`, `script`, `endFunc`, `commands`, `scriptId` |

---

## File Evidence Locations

| Finding | Evidence File |
|---------|---------------|
| SDS v19 format, reader, writer | `tools/mafia2de/python/sds_reader.py`, `sds_writer.py` |
| Script patcher with RAM budget sync | `tools/mafia2de/python/patch_script.py` |
| Test suite (31 checks) | `tools/mafia2de/python/test_sds_writer.py` |
| Phase 4 technical plan | `games/mafia-ii-definitive-edition/NOTES.md` |
| String probe results | `local/mafia2de/phase4/strings_probe.py` |
| API JSON caches | `local/mafia2de/lua_api_*.json` |
| M0 patched archive (full marker) | `local/mafia2de/m0/out/ingame.policeman.patched.sds` |
| M0 no-op archive | `local/mafia2de/m0/out/ingame.noop.sds` |
| M0 same-size archive | `local/mafia2de/m0/out/ingame.samesize.sds` |
| M0 rebuild-only archive | `local/mafia2de/m0/out/_rebuild_ingame.sds` |
| Size-preserving structural variants (unrun, **BROKEN — must be rebuilt, see F14f**) | `local/mafia2de/m0/out/expA_same_size.sds`, `expB_pad16.sds`, `expB_pad5721.sds` |
| Lua heap measurement (game's own DLL, counting allocator) | `local/mafia2de/m0/luamem.c`, `build_luamem.bat` |
| `fieldA` / GUID probes over all 227 Lua archives | `local/mafia2de/m0/out/probe_fieldA.py` |
| XML-resource dump of `ingame.sds` | `local/mafia2de/m0/out/probe_config_sections.py` |
| XML/header diff between variants | `local/mafia2de/m0/out/probe_variant_xml.py` |
| M0 verification | `local/mafia2de/m0/verify_policeman.py` |
| M0 marker source | `local/mafia2de/m0/marker_source.lua` |
| UI driver (navigates menus) | `local/mafia2de/m0/drive2.py` |
| UI steps | `local/mafia2de/m0/ui_steps.json` |
| Liveness watcher (does NOT navigate) | `local/mafia2de/m0/launch_and_wait.py` |
| Crash-function disassembly | `local/mafia2de/m0/out/probe_assert.py` … `probe_assert4.py` |
| Negative probes (XML, block counts) | `local/mafia2de/m0/out/probe_xml.py`, `probe_blocks.py` |
| Ghidra scripts | `tools/mafia2de/ghidra_scripts/*.java` |
| Axis variants (17) | `local/mafia2de/m0/out/axis/ingame.*.sds` |
| Axis results table generator | `local/mafia2de/m0/out/axis/_axis_table.py` |

---

## Glossary of Terms

| Term | Meaning |
|------|---------|
| **chunk** | Lua 5.1 bytecode block (compiled prototype) |
| **SDS v19** | Game's custom archive format (zlib blocks, XML index, RAM budgets) |
| **Script section** | Resource stream section of type `Script` containing directory of Lua chunks |
| **fieldA** | u32 in Script section = declared RAM budget (= XML `SlotRamRequired`; offline equality confirmed over 242 checked sections, runtime consumption unknown) [audit 4.2.1][audit 4.1.5] |
| **SlotRamRequired** | XML tag per resource = declared RAM budget; whether the engine consumes it at runtime is unknown [audit 4.1.5] |
| **marker** | Diagnostic Lua prototype spliced into shipped chunk to probe environment |
| **spliced chunk** | Original chunk + injected `CLOSURE`/`CALL` prefix (9 instructions) |
| **no-op probe** | A splice that changes chunk structure without doing anything observable — used to test whether *structure* alone triggers the crash |
| **same-size edit** | A one-byte content change inside a chunk that leaves length and structure untouched — the control that survived |
| **STATUS_BREAKPOINT** | NTSTATUS `0x80000003` — the engine's own `int3`/`__debugbreak`; surfaces as process exit code `2147483651` |
| **STATUS_ACCESS_VIOLATION** | NTSTATUS `0xC0000005`; surfaces as process exit code `3221225477` |
| **puppet actor** | NPC controlled via `SetControlStyle(FREE)` + scripted `MoveTo`/`LookAt` |
| **Chapter Replay** | Late-join mechanism: host sends checkpoint, client restarts chapter |
| **save-block snapshot** | Resync mechanism: serialize quests/plotlines/journal/dialog/streaming world |