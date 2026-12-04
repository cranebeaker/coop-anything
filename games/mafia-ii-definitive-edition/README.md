# Mafia II: Definitive Edition (2020)

| | |
|---|---|
| Engine | Illusion Engine (2K Czech / Hangar 13) |
| Versions tested | Steam AppID 1030830, build 5172789, FileVersion 1.0.0.1 |
| Projects | none found; this entry is a gap, see [data/directory.yaml](../../data/directory.yaml) |
| QA level | none |
| Last updated | 2026-11-30 |

## Where things stand

Nobody can play the story of Mafia II: Definitive Edition together: no co-op mod exists for
this game, and no project for it was found in the hub's directory. The work so far is static
research plus tooling: the script archive format was reverse engineered well enough to read,
rewrite and patch the game's Lua story scripts, and the game was not modified and not launched
yet.

## Existing work

- **Friends For Life**, NexusMods, for Mafia 2 Definitive Edition. A single-player story and
  epilogue expansion, not multiplayer and not co-op. How it delivers its content is unknown:
  the page could not be opened by the search tool, so only the title and the update article
  were seen.
- **Mafia 2 Multiplayer (M2-MP)**, ModDB, last updated 2012. Free-roam multiplayer with
  dedicated servers and custom game modes, not a shared story campaign. Targets Mafia II
  (2010) and does not run on the 2020 remake.
- **Mafia2Online reborn (m2o-reborn)**, GitHub, Apache-2.0, archived, last push 2018-11. A
  rewrite of Mafia 2 Online that its own page says is not ready for players. Also targets the
  2010 game.
- **Mafia: Definitive Edition (2020)** has MafiaMP (MafiaHub, archived) and JustAddMP. Both
  target a different game, Mafia: Definitive Edition, not Mafia II. MafiaMP's licence forbids
  derivative works without permission, so no code from it was used; only the general
  architecture of an Illusion Engine co-op mod was looked at.

## How the game works (for co-op)

- **Engine and scripting.** The 64-bit executable statically links Lua 5.1.2 and exposes 27
  namespaces to the scripts under `game.*` plus `base`, `enums`, `common` and `ai`. The whole
  story layer is Lua: the engine calls a script's `onCreate`, and the script sees its own name
  and id in the globals `__scriptName` and `scriptId`.
- **Where the scripts live.** The install ships no loose `.lua` files. The scripts are Lua
  5.1 bytecode inside SDS v19 archives under `pc/sds/`. Each archive holds one flat resource
  stream cut into 16 KiB blocks, stored or zlib compressed. Every script sits in a record of
  `<16 byte identifier> <u16 pathLen> <path> <u32 chunkSize> <lua chunk>`. The XML resource
  index at the end of the archive carries per-resource metadata but no offsets, so a script
  can be replaced without touching it.
- **Netcode.** The game links `steam_api64.dll` and initialises the legacy `ISteamNetworking`
  interface (`SteamNetworking005`), which is the classic Spacewar P2P relay. No game-level
  netcode was found; the socket imports next to the save path strings look like telemetry. A
  mod has to bring its own transport, and Steam relay is already available inside the process.
- **Single-player assumption.** `game.game.GetActivePlayer` is the only way the scripts reach
  the player character, and `enums.AI_SIDE.PLAYER` and `enums.EntityType.PLAYER` are
  singletons. A second player needs either a second actor driven from a script or a change at
  the C++ level.
- **Saves and data.** Saves live under `Documents\My Games\Mafia II Definitive Edition\`. The
  game reads live data from `../EDIT` relative to `pc/`.
- **Tools and formats.** The reader, writer and script patcher for SDS v19 are in
  [tools/mafia2de](../../tools/mafia2de), with the derivation in
  [NOTES.md](NOTES.md). The format itself is written up for other games in
  [playbook/sds-archive-format.md](../../playbook/sds-archive-format.md).

## What we changed

Nothing in the game yet. No file of the install was modified; all work was done against an
isolated copy. What exists is the tooling:

- A reader for SDS v19 that walks all 2498 archives of the install without an error and
  rebuilds their resource streams.
- A writer that rebuilds an archive from a stream, and a patcher that replaces one shipped
  script inside an archive while preserving its path, its 16 byte identifier, every other
  script in the archive and the XML index.
- A disassembler and validator for the game's Lua 5.1 chunks, and a map of the engine's Lua
  API surface recovered from the shipped scripts.
- Ghidra headless scripts and a runner for the executable analysis.

## QA

- Command: `python -I tools/mafia2de/python/test_sds_writer.py`
- What it asserts: a synthetic archive survives a write and read cycle; a real archive keeps
  its stream, type table, XML index and every script record through a rebuild; replacing one
  script changes only that script; a rebuild is deterministic.
- Last run: 2026-11-30, 31 checks, all pass.
- This is a test of the archive tooling, not of co-op. The game has never been launched with
  these tools, and a rebuilt archive has never been loaded by the game, so the QA level of
  this game stays `none`.

## How to play

There is nothing to play yet. This entry is a gap.

## Known issues

- A rebuilt archive is valid for the engine's zlib inflate but is not byte identical to the
  original, because the original compressor's exact output is not reproducible. The game
  accepting a rebuilt archive is untested.
- The 16 byte identifier in front of a script record is stable per path but its algorithm is
  unknown. Replacing a shipped script keeps the existing bytes and works; inventing a brand
  new script record does not.
- How to reach the statically linked Lua state from an injected module is unknown, as is the
  game's threading model.
- The probe DLL that would hook the engine exists only as an unfinished skeleton outside this
  repository. It has never been compiled.

## Next steps

- Confirm that the game loads a rebuilt archive, using a copy of the install.
- Find the thread that owns the game loop and the safe way to hand work to it.
- Work out how a second full character is created and driven, given `GetActivePlayer`.
- Design the network layer on the legacy `ISteamNetworking` interface the game already
  initialises.
- Build the automated QA harness with bots, so no playtest needs a human.
