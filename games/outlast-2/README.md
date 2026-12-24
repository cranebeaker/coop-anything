# Outlast 2 (2017)

| | |
|---|---|
| Engine | Unreal Engine 3 (custom UE3.5, 64-bit DirectX 11) |
| Versions tested | Steam buildid 2601375 (12 Mar 2018 update), SHA-256 `F7993204F4A865AAE46473A7B5AF59D6D0F1F8DD134158157CD95AA726554107` |
| Projects | (none found for Outlast 2; documented gap). Sibling project: [OpenOL](https://github.com/ShyKiss/OpenOL) for Outlast 1 |
| QA level | none |
| Last updated | 2026-12-24 |

## Where things stand

Outlast 2 does not currently have a playable co-op mod; it is documented here as an active gap. While the game shipped strictly as single-player, its binary retains Unreal Engine 3 replication structures and native network driver classes (`UNetDriver`, `TcpNetDriver`).

A proxy `dinput8.dll` in `games/outlast-2/src/` hooks `UObject::ProcessEvent` (RVA `0x76FB0`) and intercepts live calls in an isolated copy of the game. The engine's name table, object table and reflection data have been read in the running process, which gives the memory offsets of the player's position, rotation, velocity and health. It boots straight into a level, finds the player object (`OLHero`), and reads position and speed that match real movement. In a test it also moved the player by writing the speed. Two copies of the game on one PC connect, and each shows the other player as a second Blake who stands, walks, runs and crouches (NOTES §16). Doors can be opened, closed and locked by the mod, but doors, items, enemies, deaths and story progress are not shared yet.

## Existing work

- **Outlast 2 Co-op Mods:** None found. Exhaustive searches across Nexus Mods, GitHub, ModDB, and Reddit show no community multiplayer projects were previously created for Outlast 2.
- **O2menu (Pyraciste):** A single-player trainer / cheat menu on Nexus Mods using `O2Inject.exe` to inject a DLL into `Outlast2.exe` at runtime, proving in-process hooking and memory manipulation feasible.
- **OpenOL & OpenOL-Relay (ShyKiss):** For the original *Outlast* (UE3 32/64-bit), ShyKiss developed a modified client and UDP relay server architecture that synchronized player puppets, doors, enemy attacks, and items, and maintained room snapshot saves.
- **The Outlast Trials (Red Barrels):** Official standalone 4-player co-op horror title released in 2023–2024 built on Unreal Engine 4.

## How the game works (for co-op)

- **Engine & Scripts:** Outlast 2 runs on a heavily customized Unreal Engine 3 (build.properties says 17517, the cooked packages 17518) in 64-bit. Game logic is compiled into UnrealScript bytecode inside `.upk` packages located in `OLGame\CookedPCConsole` (`OLGame.upk`, `Engine.upk`, `GameFramework.upk`, `IpDrv.upk`).
- **Netcode:** The binary `Outlast2.exe` compiles UE3's `UNetDriver`, `UNetConnection`, `UPackageMap`, `UChannel`, and `IpDrv.TcpNetDriver`, but game maps and Kismet sequence triggers were cooked without network replication flags.
- **Characters & Mechanics:**
  - Blake Langermann (`OLHero`) possesses unique mechanics: directional microphone sound meter, camcorder night vision and zoom, stamina, dynamic sliding, crawling, swimming/underwater diving, and bandages/bleeding.
  - Companions and enemies run custom AI behavior trees (`OLBot`, `OLEnemyPawn`).
- **Level Transitions & Saves:**
  - Levels are loaded via streaming sublevels (`PersistentMaps` such as `School_Persistent`, `Crash_Persistent`, `VSlice1_Persistent`).
  - Checkpoints are managed by `X_Checkpoints.upk` and `.sav` files, stored through Steam cloud storage or in `SaveData`.

## What we changed

The proxy DLL and hook are built and deployed to the isolated copy (`local/installs/instance1`) by `src/build.bat`. The owner's install is untouched. Runs before 2026-12-24 used the game's default config folder in Documents, which is shared between copies (NOTES §15.2).

The networking stack is also in place in `games/outlast-2/src/`, compiled into the DLL and driven by the game: sync protocol (`coop_protocol.h`), UDP transport (`coop_net.c`), relay session table (`coop_session.c`), the host/client relay pump (`coop_relay.c`) and remote-puppet interpolation (`coop_interp.c`). Host-authoritative: clients send their pawn state, the host relays it, owns slot assignment (slot 0 is the host, plus up to 7 clients) and answers late joins with a snapshot; remote puppets are played back through a 100 ms jitter buffer.

## QA

In the game (isolated copy):

- `ProcessEvent` hook: live calls intercepted, over 1,000,000 in one run, no crash (NOTES §9).
- Reflection: `GNames[0] == "None"`, and all 157 `Actor` properties fit the class size (NOTES §13).
- Main menu, 75 s: `OLHero` found and read every 2 s, no crash (NOTES §14).
- Crash site level: loads by command line; position and velocity match a test hop (151 against 149 units/s, NOTES §14.0).
- Two copies, host and client on 127.0.0.1, 29 s: each spawns the other; the host shows the client's hero walking and crouching (NOTES §16.4). Running was tested on one copy.
- Door: opened, closed, locked and unlocked by the mod in the village level (NOTES §16.5).
- Saves: Steam cloud saves are turned off in the DLL; the profile is written inside the copy (NOTES §15.2). No `.sav` seen yet.
- Not tested: player input, reaching a checkpoint, two PCs, level changes, death or enemies with a second player.

Offline, `tests/run.bat`: **PASS, 90 groups** (2026-12-24)

- Protocol 5, UDP loopback 4, session 5, relay 16 (real host and clients over loopback), interpolation 10, host and client with fake games 11 (with the password), world events, enemies and hits over a bad network 16, revive rules 18, and over the bad network 2, settings file 3.
- Covers malformed and hostile packets, late join, rejoin, full session, dead host, slot reuse, host hitches, loss, reordering and clock wraparound.

## How to play

Not yet playable. Official co-op gameplay in the Outlast universe is available in *The Outlast Trials*.

## Known issues

- Single-player campaign design: Scripted sequences and jump scares assume exactly one protagonist and camera perspective.
- Doors, story flags and checkpoints have a tested network path but no game code yet (NOTES §7.12). Neither have enemies and hits (§7.14). The password keeps strangers out but does not encrypt or sign the traffic (NOTES §7.13).
- Level streaming triggers and Kismet sequences require a host-authoritative sync layer to prevent sequence breaking.

## Next steps

1. Share doors, story flags and checkpoints.
2. Enemies that react to both players, run by the host.
3. Death, respawn, level changes and saving with a second player present.
