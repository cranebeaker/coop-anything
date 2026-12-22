# Far Cry 3 (2012)

| | |
|---|---|
| Engine | Dunia (CryEngine 1 derivative), 32-bit x86, ASLR enabled |
| Versions tested | Steam, app id 220240, build id 13146413; SHA-256 of exes recorded in NOTES.md |
| Projects | Open World Co-op Mod (scubrah, Nexus 220, partial, closed); FarCry3Coop (Bantila, GitHub, prototype, MIT) |
| QA level | none |
| Last updated | 2026-12-22 |

## Where things stand

No finished story-campaign co-op mod exists for Far Cry 3. The official game ships a separate 6-mission co-op campaign (up to 4 players online), but the story campaign is single-player only and Ubisoft's online services (Storm/RendezVous) are shut down.

**FarCry3Coop** (https://github.com/Bantila/FarCry3Coop) is an active research project aiming at 4-player story-campaign co-op joined by Steam invite. It is in the research/prototype stage:

- Phase 1 reverse engineering is done (FC3.dll reversed, Storm netcode and co-op entities mapped).
- **H1 probe SUCCEEDED:** the dinput8.dll injection probe forces co-op session id `0x43521E6F` into FC3.dll globals at base+0x02891CA0/0x02891CA8; readback confirms the write sticks and the engine never overwrites it (heartbeat pokes #1–#2800+ all succeeded).
- Only **one game instance can run at a time** on one PC — two windows won't stay open simultaneously. Two-client walk test not yet run.
- Transport A (engine's Storm/RendezVous netcode via globals) is confirmed viable only as a diagnostic — the real co-op switch is `[this+0x4c]` on the mode manager and `[service+0x8c0]` on `CFCXPlaylistService`, which need a runtime trace.
- Transport B (custom netcode over the game's own Winsock/lan via `storm::echo`) is the path forward: FC3 imports the full Winsock API directly (43 functions), and `storm::echo` has a LAN/loopback matchmaking layer with `BroadcastLanDiscovery2`, `DiscoverSession`, and config vars `LanMatchmakingDiscoveryOnLoopbackEnable`, `LanMatchmakingReuseAddress`, `LanHostBroadcastPort`, `LanClientBroadcastPort`.

**Open World Co-op Mod** (Nexus mod 220) is partial, free-roam only, no story missions, closed source.

## Existing work

| Project | Scope | Networking | Evidence and limits |
|---|---|---|---|
| Open World Co-op Mod (scubrah) | Single-player map, free roam, balance tweaks | unknown | Partial, alpha at launch; no story missions; GOG LAN and Epic-to-Steam crossplay problems reported. Closed source. |
| FarCry3Coop (Bantila) | Story campaign, side activities, collectibles, 4 players | Steam relay (Spacewar AppID 480) planned; engine Storm netcode as transport A, custom netcode as fallback | Prototype; H1 probe only forces session id; no two-client test reported. MIT, scripts build test copies outside Steam. |

## How the game works (for co-op)

Sources: FarCry3Coop NOTES.md and PLAN.md (research stage, claims not independently verified).

- **Archives:** `data_win32\*.forge/*.patch/*.fat` are Dunia archives unpacked by Gibbed.Dunia (zlib license, https://github.com/gibbed/Gibbed.Dunia). FarCry3Coop carries a local patch for FC3 FAT v9 support.
- **Scripting:** Lua + Domino visual graphs. Co-op boxes mapped: `GetLocalPlayerId`, `GetPlayerInSlot`, `PlayerCount`, `CoopTeleportPlayer`, `SpawnCoopAI`.
- **Netcode:** Ubisoft Storm (sessions, LAN discovery `BroadcastLanDiscovery2`, NAT punch, host migration, 4-player `CFCXPlayerService` slot table). PC layer has `_RdV`/`_UplayPC` providers only; online services gone.
- **Command line:** `-host`, `-client`, `-coop` parser located; co-op mode id `0x43521e6f`; session fields `execLines`, `SessionType`, `NetEngineType`; spawn fields `spawnAt`/`spawnPos`/`spawnAngle`.
- **Co-op entities:** `CSpawnPointCoop`, `FCXCoop`; lobby/session infra `CLobbyService`, `CFCXGRStateLobby`.
- **Start-up dependency:** Ubisoft Connect (`bin\upc_r1_loader.dll`) re-executes the canonical install exe and drops extra arguments; a test copy cannot run its own quick-launch through it.
- **Story scripts expect one Jason:** host takes scripted parts, other players watch or are moved (FarCry3Coop PLAN.md phase 5).

## What we changed

Nothing yet. This write-up records research only; no game files were modified and no owner install was touched.

## QA

No tests have been run. QA level is `none`.

## How to play

Not playable yet. FarCry3Coop's scripts (in its repo) create a test copy outside Steam (`build_testgame.ps1`), patch DLL copies (`patch_dll.py`), rebuild `patch.dat`/`.fat` (`build_patch.ps1`), and launch host + client on one PC (`launch_105.ps1` / `launch_106.ps1`). All paths must be re-pointed from the author's drive layout before use.

## Known issues

- Ubisoft online services are shut down; the 1.06 Multiplayer menu shows a hard-coded "service is not available" dialog.
- Internet co-op needs either local replacements for Storm RendezVous/matchmaking/invite providers or a local service emulator (transport A), or custom netcode on the offline session (transport B).
- Steam Spacewar AppID 480 is planned as an internet relay through localhost (no port forwarding), not yet implemented.
- Saves may be tied to Ubisoft accounts, requiring state sync (unknown).
- Story scripts expect one Jason; split responsibility between host and joiner is unresolved.

## Next steps

1. Build Gibbed.Dunia tools (`Gibbed.FarCry3.Pack.exe`, `Gibbed.FarCry3.Unpack.exe`) from https://github.com/gibbed/Gibbed.Dunia with the local patch in FarCry3Coop `docs/gibbed-dunia-fc3.patch`.
2. Create a test copy of Far Cry 3 outside Steam (`build_testgame.ps1 -Version 1.06`), hard-linking `data_win32\` archives from the install.
3. Run the H1 dinput8.dll probe from FarCry3Coop `mod/fc3coop_probe/` on the test copy.
4. Run `launch_106.ps1 -Role host` and `-Role client` on two windows to attempt the two-client walk test (Phase 3 of FarCry3Coop PLAN.md).
5. Reverse FC3.dll further in Ghidra to isolate `execLines` consumer and decide transport A vs B.