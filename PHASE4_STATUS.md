# Phase 4 status: Mafia II: Definitive Edition co-op

Emergency save, 2026-11-30. Branch `game/mafia-ii-definitive-edition`, last commit `fee8b6c`
(pushed to `iwakur4a/coop-anything`). Nothing committed after that; see "uncommitted work" below.

## Where the project stands

| Item | State |
|---|---|
| Phase 0-2 (triage, research, workspace) | done |
| Phase 3 (understand) | done: SDS v19 format, reader, writer, script patcher, Lua API map |
| Phase 4 (choose/design) | **in progress, research only** - no code written yet |
| Draft PR | https://github.com/cranebeaker/coop-anything/pull/453 (draft, checklist filled except owner review) |
| Claim issue | https://github.com/cranebeaker/coop-anything/issues/452 |
| Test copy of the game | `D:/Mafia2DE_test` (original install never touched) |

Phase 4 goal set by the owner: (1) Lua state from a DLL, (2) threading model and a safe way to
talk to the game loop, (3) creating and driving a second full character, (4) network
architecture on SteamNetworking005, (5) applicability of MafiaMP's approach, (6) bots and QA
automation. Deliverable is a technical plan with facts separated from hypotheses and the main
risks listed. **No full co-op implementation before that plan exists.**

## Confirmed facts (verified this session or in Phase 3, with the method that proves them)

### F1. The Lua C loader is present in the exe, so a native module can be loaded from Lua
Method: `local/mafia2de/phase4/strings_probe.py` over the exe's ASCII/UTF-16 strings.

Found in the exe:
- `0x019949c8 "luaopen_%s"`
- `0x01994928 "loadlib"`, `0x019947d8 "LOADLIB: "`, `0x019947e8 "_LOADLIB"`
- `0x019948c8 "'package.loaders' must be a table"`, `0x01994a08 "'package.preload' must be a table"`,
  `0x01994a32 "no field package.preload['%s']"`, `0x01994960 "'package.%s' must be a string"`
- `0x019939e8 "dofile"`, `0x01993a18 "loadfile"`, `0x018a7370 "require"`, `0x018a7cd8 "package"`,
  `0x018a7ce0 "coroutine"`

Meaning: stock Lua 5.1 `package` library with the C loader was not stripped. A Lua-side
`package.loadlib("<path>\\coop_net.dll", "luaopen_coop_net")` returns the native entry point,
and `luaopen_coop_net(lua_State *L)` receives the **live `lua_State*` as an argument**. That
removes the need to hunt for the state pointer inside the exe's data, and removes the need to
hook `luaU_undump` for it.

### F2. The engine's own `require` is separate and archive-based
`0x018955e8 "Lua RequireFile failed: %s"`, `0x01895608 "Lua RequireMemFile failed: %s"`,
`0x018a7af8 "/scripts/common/import.lua"`, `0x018a7b18 "%s/import.lua"`.
The engine resolves `require`/`import` from SDS archives, so a mod's Lua modules must either
be patched into an archive (we can do that, writer exists) or be loaded through `package.loadlib`.

### F3. Only two script lifecycle hooks exist, and no per-frame hook was found
`0x018a7b48 "onCreate"`, `0x018a7828 "onDestroy"`. No `"onUpdate"`, `"onTick"`, `"onFrame"` or
`"OnUpdate"` string anywhere in the exe.
Also relevant: `0x018a7b28 "callbacks"`, `0x018a7b38 "persistObject"`, `0x018a7aa8 "MyScript"`.

### F4. The engine has a job system, i.e. it is multi-threaded
`0x018a7ec8 "I_DbgDb::I_TypeSpecificData"`, `0x018a7f00 "I_JobManager::I_JobExecution"`,
`0x018a7ee8 "I_JobManagerWorker"`, `0x018a7f28 "C_JobManager::C_JobExecution"`,
`0x018a7f48 "C_JobWorker"`, `0x018a7914 "Thread"`.
Plus from Phase 3: the string `"SDS loader thread"` at VA `0x141890828` (xref from `0x1406b3cb2`).

### F5. The engine exposes a debug/reflection layer to scripts
`0x018a7860 "Registry"`, `0x018a7878 "Introspect"`, `0x018a7888 "mapTableKeys"`,
`0x018a78d8 "getObjectInfo"`, `0x018a7930 "getTableInfo"`, `0x018a79c8 "getFunctionInfo"`,
`0x018a7718 "func"`. These are reachable from Lua and can introspect engine objects.

### F6. Phase 3 facts that still hold
- SDS v19 fully derived; reader parses all 2498 archives; writer + script patcher proven on
  `m12_joe_henry.sds` by `tools/mafia2de/python/test_sds_writer.py` (31 checks, all pass).
- Install ships **no loose `.lua` files**; the story layer is Lua 5.1 bytecode inside archives.
- The engine links `steam_api64.dll` and asks for `SteamNetworking005` at `0x1401260d2`;
  `SteamNetworkingSockets` is absent. `ISteamNetworking` is the legacy P2P interface.
- `game.game.GetActivePlayer` is the only way scripts reach the player actor; `AI_SIDE.PLAYER`
  and `EntityType.PLAYER` are singletons.
- 27 `game.*` namespaces, plus `base`, `enums`, `common`, `ai`. 816 of the names the scripts
  call were located in `luaL_Reg` tables in the exe with their implementation addresses.
- Lua chunk header is custom: `1b 4c 75 61 | 51 | 00 | 01 04 04 04 04 00` (`lua_Number` is a
  4-byte float), debug info stripped.

## Hypotheses (not yet proven, do not write them down as facts)

- H1. A native module loaded via `package.loadlib` from a patched mission script gets a usable
  `lua_State*` and can call back into Lua. Untested: needs a compiled DLL and a patched archive.
- H2. The game thread can be reached by handing work to a Lua callback that the engine invokes
  per frame. **Unproven and currently unsupported**: no per-frame hook found (F3). Options to
  look for: a `callbacks` table, `game.delayed`, `EventType` events, or a per-frame function
  that the scripts themselves define under a different name.
- H3. A second character can be a real actor driven by a script, if the API surface has an
  actor-spawn call. Not yet searched: the api_map has not been grepped for spawn/create actor
  names.
- H4. `package.cpath` at runtime includes a writable directory, so the DLL can be found without
  `package.loadlib` with an absolute path. Phase 3 saw the defaults
  `.\?.dll;!\?.dll;!\loadall.dll`; the game also calls `setpath` itself, so whether it honours
  `LUA_CPATH` is unresolved.

## Disproven / ruled out

- D1. "The state pointer must be recovered by hooking `luaU_undump` or a vtable slot" - not
  disproven, but **not needed** if F1 holds: the C loader hands the state to `luaopen_*`.
- D2. "There is no way to get native code into the VM without patching the import table" -
  disproven by F1/F2 (the C loader is present).

## Unresolved questions (the actual Phase 4 work list)

1. How does a script get a per-frame / event-driven callback? (F3 says the obvious names are
   absent; need to search the shipped bytecode for how frame logic is written.)
2. Does the engine's `require` fall back to `package.loaders` for names it cannot find in an
   archive? If yes, `require("coop_net")` would just work from a patched script.
3. What is `package.cpath` at runtime, and does the engine honour `LUA_CPATH`/`LUA_PATH`?
4. Which API creates a second actor? Search `lua_api_map.json` for spawn/create/actor names and
   check the matching `luaL_Reg` entries in the exe.
5. Which thread owns the game loop, and which thread runs Lua? Where is `C_JobWorker` used and
   is the Lua VM confined to one thread?
6. Does `steam_api64.dll` export `SteamAPI_SteamNetworking_v009`? (needs `dumpbin`/pefile on
   `D:/Mafia2DE_test/pc/steam_api64.dll`)
7. What exactly does MafiaMP do for Mafia: Definitive Edition? Architecture only - its licence
   forbids derivative works, so no code may be copied.

## Exact commands and paths to resume with

```bash
cd /c/coop-anything-main/coop-anything

# string probes (tools written this session, in local/, gitignored)
python -I local/mafia2de/phase4/strings_probe.py "D:/Mafia2DE_test/pc/Mafia II Definitive Edition.exe" <keyword> [<keyword> ...]
python -I local/mafia2de/phase4/strings_range.py "D:/Mafia2DE_test/pc/Mafia II Definitive Edition.exe" <start_hex> <end_hex>

# api surface (JSON caches already exist under local/mafia2de/)
#   lua_api_map.json  {chunks_scanned, failed, read_only_globals, read_write_globals, table_keys}
#   lua_api_paths.json, lua_api_calls.json, lua_globals.json, lua_reg_tables.json
#   lua_scripts_all/  912 extracted bytecode chunks, lua_scripts/ 223 of them
#   sds_scan.json      every archive, its types and scripts

# Phase 3 tooling (in the repo)
python -I tools/mafia2de/python/test_sds_writer.py      # 31 checks, prints ALL OK
python -I tools/mafia2de/python/extract_lua.py D:/Mafia2DE_test/pc/sds --out local/mafia2de/lua_scripts_all
python -I tools/build_directory.py --check              # OK: 588 entries

# Ghidra (headless, project already saved)
D:/Tools/ghidra_12.1.4_PUBLIC ; project D:/Mafia2DE_ghidra/Mafia2DE_stage2.gpr
bash tools/mafia2de/ghidra_scripts/run_ghidra.sh
```

## Uncommitted work (nothing lost)

| Path | Status |
|---|---|
| `local/mafia2de/phase4/strings_probe.py` | new, gitignored, works |
| `local/mafia2de/phase4/strings_range.py` | new, gitignored, works |
| `local/mafia2de/pr_body.md` | new, gitignored, the exact body of PR #453 |
| `PHASE4_STATUS.md` (this file) | new, **untracked, not committed** |
| `Оплата/` | the owner's own untracked folder, deliberately untouched |

`local/` is gitignored, so the two probe scripts will not leak into a PR. `PHASE4_STATUS.md` is
untracked on purpose: it is an owner-facing scratch file, not hub documentation. The hub-facing
record of this phase belongs in `games/mafia-ii-definitive-edition/NOTES.md`, which should be
updated as the research continues (AGENTS.md rule 3: notes as you go).

## Progress since the save

Done this session:
- `local/mafia2de/phase4/map_search.py` written (unused — Grep used directly on the JSON instead).
- Grep of `lua_api_calls.json`: full story-surface enumerated — `game.quests` (Find/New/Add/SetActiveQuest), `game.navigation` (*ObjectivePos/Entity/OnShop), `game.game` (GetActivePlayer, SaveGame, SetCurrentStoryId, GetSaveGameSyncObject, ChangePlayerModel, CreateScriptActorAction), `game.delayed.CreateDelayedSynchroObject` (2494 hits), `game.hud.*`, `game.gui.*`.
- Player wrapper methods enumerated: `SetControlStyle`/`SetControlStyleStr` (enums.ControlStyle: FREE/LOCKED/FRIENDLY), `SetPos`, `MoveTo`, `MoveEnt`, `LookAt`, `TurnAt`, `ShootAt`, `LockControls`, `SetPhysState`, `SetStealthMove`, `GetInOutCar`, `RegisterFollower`, `DoTalkAI`, `Inventory*`.
- `games/mafia-definitive-edition/README.md` read — Mafia: DE (2020) is a different game (HavokScript, SDS v20+Oodle, static Steam); MafiaMP/MafiaCoop ideas (host-owned story, Chapter Replay late join, save-block snapshot resync, per-instance Documents redirect, mock Steam DLL, virtual XInput bots) are transferable; code is not.
- Phase 4 technical plan written into `games/mafia-ii-definitive-edition/NOTES.md` (sections: facts F1-F9, hypotheses H1-H7, unresolved questions U1-U7, risks R1-R7, MafiaMP applicability, milestones M0-M5). In Russian, facts/hypotheses/unknowns kept separate per AGENTS.md rule 4.

Tree state: clean except untracked `PHASE4_STATUS.md` and `Оплата/` (owner's, untouched). Nothing else changed since the summary.
