# Mafia II: Definitive Edition (2020)

| | |
|---|---|
| Engine | Illusion Engine (2K Czech / Hangar 13) |
| Versions tested | Steam AppID 1030830, build 5172789, FileVersion 1.0.0.1 |
| Projects | none found from others; this repo's own ScriptHook prototype is in progress, see [data/directory.yaml](../../data/directory.yaml) |
| QA level | automated (position-sync prototype scope only; assertions read from run logs, no packaged suite yet) |
| Last updated | 2026-12-08 |

## Where things stand

Nobody can play the story of Mafia II: Definitive Edition together yet: no co-op mod exists
for this game, and no project for it was found in the hub's directory. This repo now has a
working **position-sync prototype**: two real game instances on one PC each show the other
player as a non-story human puppet driven over UDP, and the wire protocol survived simulated
packet loss, delay and reordering in both directions (chaos runs on the M3 protocol; not yet
re-run for the M4 non-story puppet). The prototype lives in `local/` (gitignored, not packaged), syncs
positions only — no facing, animations, health, shooting, story state or level transitions —
and is not yet something a second person can install and play. The SDS v19 script archive
tooling from the earlier phase is unchanged and still passing its tests.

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
  game reads live data from `../EDIT` relative to `pc/`; a copied install without its own `EDIT`
  directory exits during early initialisation, and the game's single-instance check is the
  `Mafia2 Launcher Super Mutex` mutex.
- **Native entities (build 5172789 only).** The native EntityManager (global at exe+0x1caf788)
  can be walked from an injected DLL: 4096 buckets, class-id byte at entity+0x24, `0x0e` = human,
  `0x10` = player. Any live entity can be wrapped into its script wrapper through the engine's
  own CreateWrapper (exe+0x10cdc90) and pushed to Lua. A non-story ambient human accepts SetPos
  and holds it without ScriptControl; story NPCs get reclaimed by their mission script.
- **Tools and formats.** The reader, writer and script patcher for SDS v19 are in
  [tools/mafia2de](../../tools/mafia2de), with the derivation in
  [NOTES.md](NOTES.md). The format itself is written up for other games in
  [playbook/sds-archive-format.md](../../playbook/sds-archive-format.md).

## What we changed

No shipped game file is modified: the original install and saves were never touched, and the
test copy's protected files (exe, `ingame.sds`) are hash-checked unchanged after every run. The
mod is runtime-only so far: a `dxgi.dll` ScriptHook plus an isolated `version.dll` redirect
profile inside the test copy. What exists:

- A reader for SDS v19 that walks all 2498 archives of the install without an error and
  rebuilds their resource streams.
- A writer that rebuilds an archive from a stream, and a patcher that replaces one shipped
  script inside an archive while preserving its path, its 16 byte identifier, every other
  script in the archive and the XML index.
- A disassembler and validator for the game's Lua 5.1 chunks, and a map of the engine's Lua
  API surface recovered from the shipped scripts.
- Ghidra headless scripts and a runner for the executable analysis.
- A native ScriptHook (source in `tools/mafia2de/mafia2de_script_hook`) that runs an external
  Lua tick script in the live game state and exposes native entity access to Lua
  (`coopProbeEntities`, `coopWrapSample`, `coopWrapEntity`).
- A two-instance prototype harness (in `local/`, gitignored): isolated per-instance profiles,
  a renamed single-instance mutex, a scripted menu-to-gameplay UI drive, a UDP relay pair that
  plugs into the hub's chaos relay for loss/lag/reorder, and marker-log oracles. Milestones
  M0-M4 — external Lua, story puppet, UDP transport, bidirectional sync, non-story puppet with
  clean host-stop and self-healing recapture — are confirmed; run IDs and hashes are in
  [NOTES.md](NOTES.md) and `local/mafia2de/m0/hook_m0_20261206/M4E_RESULTS_20261207.md`.

## QA

- Archive tooling: `python -I tools/mafia2de/python/test_sds_writer.py` — a synthetic archive
  survives a write/read cycle; a real archive keeps its stream, type table, XML index and every
  script record through a rebuild; replacing one script changes only that script; a rebuild is
  deterministic. Last run 2026-11-30, 31 checks, all pass.
- Co-op prototype: the harness in `local/mafia2de/m0/hook_m0_20261206/` starts two real game
  instances (`dual_menu_test.py --stage coop --udp`), drives both to Chapter 1 gameplay, moves
  the host player in a circle and asserts from marker logs that each side's puppet position
  equals the remote player position +2.0 x with advancing remote ticks. Puppet loss ->
  blacklist -> recapture and host-stop (puppet stays, no mission reclaim, no cascade) are
  asserted the same way. Last runs 2026-12-07/08: solo and dual clean, UI 14/14 on every run,
  original profile and protected hashes unchanged. Chaos `bad_wifi` and `hell` passed in both
  directions for the M3 wire protocol; they were not re-run for the M4 non-story puppet.
- Scope: `automated` for position sync only. No test yet covers animations, health, story
  state, saves or transitions, and no co-op mission has ever been finished, so
  `verified-playthrough` does not apply. Assertions are evaluated from run logs; there is no
  packaged one-command PASS/FAIL suite yet.

## How to play

There is nothing to install yet: the prototype is not packaged and has no host/join flow for
two PCs. For players this entry remains a gap.

## Known issues

- The puppet is a 2 Hz SetPos teleport at remote+2.0 x: no facing, no locomotion animation, no
  interpolation. Ambient AI can resume walking after minutes; the harness drops and re-captures
  the puppet (self-healing), which is a workaround, not animation control.
- The `ScriptControl(bool, string)` wrapper exists, but the string argument's semantics are
  unknown; it is not used.
- No health, death, shooting, story/quest, save or level-transition sync. After the host stops,
  the remote puppet simply freezes; there is no disconnect/reconnect flow. UDP records have no
  checksum, so a bit-flipped position could apply for one tick.
- The game-thread Lua tick is only available for roughly the first 135 ticks; afterwards a
  watcher-thread fallback runs the sync (empirically stable in every run so far, not proven
  race-free). A client whose window loses focus can pause.
- A rebuilt archive is valid for the engine's zlib inflate but is not byte identical to the
  original, because the original compressor's exact output is not reproducible. ScriptHook made
  the SDS patch path unnecessary for the prototype, so runtime acceptance of rebuilt archives
  remains untested.
- The 16 byte identifier in front of a script record is stable per path but its algorithm is
  unknown. Replacing a shipped script keeps the existing bytes and works; inventing a brand new
  script record does not.

## Next steps

- Complete the puppet stage of the hub build order (Stage 2): facing, locomotion animation,
  interpolation, with [tools/animcheck](../../tools/animcheck) oracles. This milestone waits
  for the owner's decision.
- Then authority and combat (Stage 3), story/quest state (Stage 4), transitions and saves
  (Stage 5).
- Turn the harness into a one-command suite with PASS/FAIL output and mutation checks.
- Package host/join for two PCs (direct IP or the legacy `ISteamNetworking` relay the game
  already initialises) only once the prototype is a game two people can actually play.
