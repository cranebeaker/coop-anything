# Mafia II: Definitive Edition (2020)

| | |
|---|---|
| Engine | Illusion Engine (2K Czech / Hangar 13) |
| Versions tested | Steam AppID 1030830, build 5172789, FileVersion 1.0.0.1 |
| Projects | no other co-op project found; this repo's ScriptHook research prototype is in progress, see [data/directory.yaml](../../data/directory.yaml) |
| QA level | automated (research-harness scope only: archive tooling, two-instance sync prototype and a Story QA rig; no packaged suite, no playable co-op) |
| Last updated | 2027-01-01 |

## Where things stand

Nobody can play the story of Mafia II: Definitive Edition together yet: no third-party
co-op mod exists for the 2020 remake, and the prototype in this repo is a research rig, not
an installable mod. The SDS v19 script archive tooling from the early phase is unchanged and
still passing its tests. Since then the work moved to runtime and story QA:

- **Position-sync prototype (M0-M4).** Two real game instances on one PC each show the
  other player as a non-story human puppet driven over UDP; the wire protocol survived
  simulated packet loss, delay and reordering in both directions (chaos runs on the M3
  protocol; not re-run for the M4 non-story puppet). The prototype lives in `local/`
  (gitignored, not packaged), syncs positions only - no facing, animations, health, shooting,
  story state or level transitions - and is not yet something a second person can install
  and play.
- **Second full `Player` rejected (M5b/M5c, M5c.6/M6).** A second `Player` can be spawned
  from native code (S0-S9 passed in M5b.3b), but its activation and update path touches
  engine singletons and scheduler state; the independent audit concluded NO-GO. The chosen
  direction is the hybrid: the local player stays the canonical native `Player`, the remote
  player is represented by a `Human` entity (cid `0x0e`) driven as a puppet with host
  authority, with facing/animation/interpolation still to be built.
- **Runtime ScriptHook and Story QA rig (M7).** On an isolated test copy, a runtime-only
  `dxgi.dll` ScriptHook loads external Lua, walks the native EntityManager and dumps
  read-only player/entity diagnostics (`P0Dump`). The QA rig drives the original story
  chapter 1 (Sicily, Town Hall, EASY) through the real menu flow, with a passive memory
  watcher (ActorVec, per-entity lifecycles, positions, HP/death flags) and a combat bot.
- **First fight passes.** In run `83e4b912...` the bot aims and shoots; the Lua
  `ShotReaction` fires, five registered soldiers die, the subtitle "They're falling back.
  Let's move." appears, and the bot then walks to the scripted kill zone and dies as
  expected (`entity+0x148` HP 0, flags bit `0x100`).
- **HP/death offsets established (build 5172789).** `entity = *(savedObject + 8)`;
  `entity+0x148` float current HP (0 = death), `entity+0x14c` base HP, `entity+0x160` flags
  with bit `0x100` set on death, `entity+0x240` state drops to `-1`; `savedObject+0x218`
  holds world coordinates. Death is reliably detected from `entity+0x148 == 0`.
- **Open blocker.** After the player dies the game shows a "WARNING Load failed. Select
  RETRY..." modal and the engine stops ticking (ScriptHook game tick froze at 169), so the
  checkpoint reload never happens and the death/checkpoint QA stays incomplete
  (story_bot_2 and story_bot_4). This blocks mission-state sync work until understood.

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
  the C++ level; the second full `Player` path was tried and rejected in favour of a puppet.
- **Saves and data.** Saves live under `Documents\My Games\Mafia II Definitive Edition\`. The
  game reads live data from `../EDIT` relative to `pc/`; a copied install without its own `EDIT`
  directory exits during early initialisation, and the game's single-instance check is the
  `Mafia2 Launcher Super Mutex` mutex. Entering the original story from a test copy also
  mutates the base profile/save files under `dlcs\cnt_betrayal_of_jimmy\sds_en\gui\`, so every
  run archives and restores them and checks nine protected hashes.
- **Native entities (build 5172789 only).** The native EntityManager (global at exe+0x1caf788)
  can be walked from an injected DLL: 4096 buckets, class-id byte at entity+0x24, `0x0e` = human,
  `0x10` = player. Any live entity can be wrapped into its script wrapper through the engine's
  own CreateWrapper (exe+0x10cdc90) and pushed to Lua. A non-story ambient human accepts SetPos
  and holds it without ScriptControl; story NPCs get reclaimed by their mission script. Health
  and state fields are readable from the same entity wrappers (see the offsets above).
- **Tools and formats.** The reader, writer and script patcher for SDS v19 are in
  [tools/mafia2de](../../tools/mafia2de), with the derivation in
  [NOTES.md](NOTES.md). The format itself is written up for other games in
  [playbook/sds-archive-format.md](../../playbook/sds-archive-format.md).

## What we changed

No shipped game file is modified: the original install and real saves were never touched, and
the test copy's protected files (exe, `ingame.sds`, base saves) are hash-checked against a
pristine backup after every run. The mod is runtime-only so far: a `dxgi.dll` ScriptHook plus
an isolated `version.dll` redirect profile inside the test copy. What exists:

- A reader for SDS v19 that walks all 2498 archives of the install without an error and
  rebuilds their resource streams.
- A writer that rebuilds an archive from a stream, and a patcher that replaces one shipped
  script inside an archive while preserving its path, its 16 byte identifier, every other
  script in the archive and the XML index.
- A disassembler and validator for the game's Lua 5.1 chunks, and a map of the engine's Lua
  API surface recovered from the shipped scripts.
- Ghidra headless scripts and a runner for the executable analysis.
- A native ScriptHook (source in `tools/mafia2de/mafia2de_script_hook`) that runs an external
  Lua tick script in the live game state, exposes native entity access to Lua
  (`coopProbeEntities`, `coopWrapSample`, `coopWrapEntity`), and carries read-only P0
  diagnostics (`coopP0Dump`): live player state, EntityManager census, ActorVec, entity
  dumps, plus an opt-in VEH/minidump crash capture. Source diff through 2026-12-28 is in
  [NOTES.md](NOTES.md); the last built binary is the P0Dump4 build.
- A two-instance prototype harness and the Story QA rig (in `local/`, gitignored): isolated
  per-instance profiles, a renamed single-instance mutex, a scripted menu-to-gameplay UI
  drive, UDP sync over the hub's chaos relay, a passive process-memory watcher, a combat bot,
  and the save archive/restore guard. Milestones M0-M7 and their run IDs/hashes are in
  [NOTES.md](NOTES.md).

## QA

- Archive tooling: `python -I tools/mafia2de/python/test_sds_writer.py` - a synthetic archive
  survives a write/read cycle; a real archive keeps its stream, type table, XML index and every
  script record through a rebuild; replacing one script changes only that script; a rebuild is
  deterministic. 31 checks, all pass (last run 2027-01-01).
- ScriptHook / runner offline tests: `offline/hook_runner_tests37.json` passed 2026-12-28 (in
  `local/`, not packaged); earlier runner test suites passed through the M5-M7 iterations.
- Story QA rig (in `local/`, not packaged; isolated test copy, nine protected hashes checked
  before and after every run):
  - Story Stand v2 (`f5bcab40...`): 45 entity lifecycles observed (1 player + 44 humans),
    9 deaths, `dump_failures=0`.
  - story_bot_2 (`0786ceab...`): combat PASS and player death observed; reload failed with the
    "Load failed" modal.
  - story_bot_4 (`83e4b912...`): combat PASS (shot marker, five registered deaths, subtitle
    "They're falling back. Let's move."), death detection PASS, reload timeout FAIL (engine
    ticks frozen at 169), guard post 9/9 and base saves restored pristine.
  - story_bot_3 (`0719a25a...`): invalid run - a leftover skip step raced the fight; the route
    was fixed afterwards (three ESC/Enter skips reduced to two).
- Position-sync prototype: dual-instance runs on 2026-12-07/08 asserted puppet position equals
  remote player position +2.0 x with advancing remote ticks, puppet loss -> blacklist ->
  recapture and clean host-stop; UI 14/14, protected hashes unchanged. Chaos `bad_wifi` and
  `hell` passed in both directions for the M3 protocol.
- Scope: `automated` for these research-harness assertions only. No test covers the full
  co-op loop (animations, health sync, mission state, saves or transitions), no co-op mission
  has been finished, no playable mod exists, and there is no packaged one-command PASS/FAIL
  suite yet; `verified-playthrough` does not apply.

## How to play

There is nothing to install yet: the prototype is not packaged and has no host/join flow for
two players. For players this entry remains a gap.

## Known issues

- The only playable part is the M4 position-sync prototype: a 2 Hz SetPos teleport of a
  non-story ambient human at remote+2.0 x, no facing, no locomotion animation, no
  interpolation. Ambient AI can resume walking after minutes; the harness drops and re-captures
  the puppet (self-healing), which is a workaround, not animation control.
- The second full `Player` approach is rejected (engine singletons and scheduler update path).
  The hybrid remote-character design (Human cid `0x0e` puppet with host authority) is chosen
  but not implemented.
- Story death/checkpoint reload is blocked: after the scripted player death the game shows
  "WARNING Load failed. Select RETRY to repeat load operation or CANCEL to return to menu."
  and the engine stops ticking, so Enter/RETRY is ignored and the checkpoint never reloads.
- Game exit crashes with `0xC0000005` at exe+0x154036e (`rep movsb` in the teardown path). The
  same crash reproduced in a baseline run with no `dxgi.dll` or Lua scripts (E1), so it is not
  caused by the hooks; it is unresolved.
- The `ScriptControl(bool, string)` wrapper exists, but the string argument's semantics are
  unknown; it is not used.
- No health, death, shooting, story/quest, save or level-transition sync between two clients;
  the prototype's UDP records have no checksum, and chaos tests were not re-run for M4.
- The game-thread Lua tick is only available for roughly the first 135 ticks; afterwards a
  watcher-thread fallback runs the sync (empirically stable in every run so far, not proven
  race-free). A client whose window loses focus can pause.
- P0Dump4's in-process VEH crash capture is opt-in and was not shown to produce a dump on the
  teardown crash (P0Dump3 produced none); the WER dump was analysed out of process instead.
- A rebuilt archive is valid for the engine's zlib inflate but is not byte identical to the
  original, because the original compressor's exact output is not reproducible. ScriptHook made
  the SDS patch path unnecessary for the prototype, so runtime acceptance of rebuilt archives
  remains untested.
- The 16 byte identifier in front of a script record is stable per path but its algorithm is
  unknown. Replacing a shipped script keeps the existing bytes and works; inventing a brand new
  script record does not.

## Next steps

- Unblock the story death/checkpoint path: find out why "Load failed" appears and the engine
  tick stops after the scripted death, and get the checkpoint reload working.
- Then Story Co-op: sync world state from the mission scripts (enemy list and deaths, player
  and enemy HP/death flags, objective/stage), with the host authoritative for the world and
  each client authoritative for its own player, followed by the hybrid second character
  (facing, locomotion animation, interpolation), combat authority, and transitions.
- Package host/join for two PCs (direct IP or the legacy `ISteamNetworking` relay the game
  already initialises) only once the prototype is a game two people can actually play.
- Turn the QA harness into a one-command PASS/FAIL suite with mutation checks.
- Investigate the teardown exit crash separately so runs can shut down cleanly.
