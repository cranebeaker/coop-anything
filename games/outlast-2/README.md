# Outlast 2 (2017)

| | |
|---|---|
| Engine | Unreal Engine 3 (custom UE3.5, 64-bit DirectX 11) |
| Versions tested | Steam buildid 2601375 (12 Mar 2018 update), SHA-256 `F7993204F4A865AAE46473A7B5AF59D6D0F1F8DD134158157CD95AA726554107` |
| Projects | This one, built from zero (no release yet). Sibling project: [OpenOL](https://github.com/ShyKiss/OpenOL) for Outlast 1 |
| QA level | automated (two to four game copies on one PC) |
| Last updated | 2026-12-24 |

## Where things stand

Two to four copies of the game on one PC play together in automatic tests. Two people played an earlier version once; their main complaint was cutscenes, which are shared since then. Nobody has played the current build yet.

A proxy `dinput8.dll` in `src/` hooks the game and shows each other player as another Blake. What works:

- **Shared world:** animations, doors, story flags, checkpoints, key items, and enemies, which the host runs for everyone.
- **Cutscenes:** the 56 scenes that concern everybody start for all at the same time. Most wait until everybody is within 6 m. Chases and falls start at once and bring the others along. Players do not see each other during a scene.
- **Reviving:** a player who would die goes down instead, and a friend can get them up.
- **Joining:** from the CO-OP page in the main menu, before the host starts or later. Whoever joins is moved to the host's checkpoint and saves to a separate folder.
- **Host controls**, in the pause menu under CO-OP: bring everyone or one friend, go to a friend, restart the checkpoint or load the one before or after it, start a waiting cutscene, revive everyone, No Damage, give supplies.

Everyone needs the same version of the mod (network protocol 8); the host turns other versions away. Up to 8 can play, but more than four have only been tested offline.

Details are in [NOTES.md](NOTES.md) §16; the player guide is [player/README.md](player/README.md).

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

The proxy DLL is built into an isolated copy (`local/installs/instance1`) by `src/build.bat`. The owner's install is untouched.

The networking stack is also in place in `games/outlast-2/src/`, compiled into the DLL and driven by the game: sync protocol (`coop_protocol.h`), UDP transport (`coop_net.c`), relay session table (`coop_session.c`), the host/client relay pump (`coop_relay.c`) and remote-puppet interpolation (`coop_interp.c`). Host-authoritative: clients send their pawn state, the host relays it, owns slot assignment (slot 0 is the host, plus up to 7 clients) and answers late joins with a snapshot; remote puppets are played back through a 100 ms jitter buffer.

## QA

In the game: two copies as host and client on one PC, both without a visible window (`tests/run_test_client.ps1 -Pair -Test NAME`). The bad Wi-Fi column is from an earlier build, 2026-12-24; `pair`, `world`, `scene`, `admin` passed it again on the final build.

| Test | Checks | Clean, final round | Bad Wi-Fi, earlier build |
|---|---|---|---|
| `pair` | each sees the other walk and crouch | pass | pass, 12 min, no drop, flat memory |
| `anims` | falling, landing, limping, crawling, camcorder | pass | pass |
| `revive` | down, revived, letting go, both down | pass | pass |
| `life` | death, respawn, checkpoint, other chapter, quitting | pass | one miss: quitting showed after 2 s, not at once |
| `world`, `wdeath` | doors, story, key, checkpoints, late join; the same after deaths | pass | pass |
| `wwipe`, `wback` | everybody dead at once; the host goes back a checkpoint | pass | pass |
| `menu`, `menupair` | the CO-OP menu by key presses; hosting and joining from it | pass | not run |
| `menustart` | by keys only: host, New Game on the CO-OP page, back out, start; the guests are taken along; back out of Load Game; quit to the menu while hosting and start again | pass | not run |
| `mainmenu` | host starts a new game from the main menu, the guest follows | pass | not run |
| `scene` | each shared cutscene (`-Scene ID`, all 68 ways in are in `tests/scenes.tsv`): waits or pulls, starts in all copies together, takes the camera, hides the friend, gives control back | pass, each of the 68 at least once on a build of 2026-12-24; not all on the last one | pass, final build |
| `admin` | the host gives every command once | pass | pass, final build |
| `menuadmin` | the host controls by key presses in the pause menu; a guest does not get them | pass | not run |
| `saves` | who joins saves to `SaveCoop` | pass 3 of 4; the miss was a forced jump into the next chapter, where the copy stood still | not run |
| `enemy` | an enemy hunts, hits, spares a downed player | pass | pass |
| `enemymap` | level loads with enemies followed | pass | not run |
| `revlag`, `revgone` | connection cut, or chapter changed, while down | - | pass, final build |

Also: 21 starts at Burnt Forest without a crash after a workaround for a crash of the game itself (NOTES §16.14), and one session installed by the real setup script with a password.

Offline, `tests/run.bat`: **PASS, 140 groups** in 14 programs. `tests/setup_test.ps1`: pass, on fake game folders.

The tests jump to a checkpoint or a scene. There has been no playthrough from start to finish.

Not tested: the current build with real players, on two PCs or over the internet, a plain Steam install, sound, more than four copies in the game (eight only offline), other enemy types or several enemies, the parts between the tested places, a gamepad in the CO-OP menu, Copy Invite and Paste Invite through the real clipboard.

With four copies (one host, three guests; `-MoreInstalls`), on the final build: `pair`, `revive`, three shared cutscenes. `world` missed one check in one of four copies: it looks after about 1 s for a checkpoint that is followed after 1.5 s since this version. `wwipe` passed in all four copies, but the launcher ended the run early. `menustart` and `life` passed on an earlier build only.

## How to play

There is no download yet. Build it and follow [player/README.md](player/README.md).

## Known issues

- Windows Defender flagged the DLL as `Trojan:Win32/Bearfoos.A!ml`, a machine-learning guess about an unsigned DLL that hooks a game.
- Quitting during a loading movie crashed the game twice out of two tries; not checked without the mod.
- Once, a level loaded without the player in it. Not seen since; cause unknown (NOTES §16.7).
- Enemies cannot grab or play a killing scene on the player who joined. An enemy that exists only on the host is not shown.
- A new chapter pulls the other players along, after a shared cutscene that is still running.
- Cutscenes: button mashes go at each player's own pace, so one can be done before the others. Levers, deaths, climbs and camera tutorials stay with the player who does them.
- A cutscene waits without limit for a player who just stands elsewhere, until the host brings them or chooses Start Cutscene Now. If the level of a scene has not loaded for a player within 15 seconds, that player misses the scene.
- No Damage does not stop bottomless pits or deaths the story orders.
- Some moves look simpler on the other player (NOTES §16.8), and their face is a stand-in.
- The password keeps strangers out but does not encrypt the traffic (NOTES §7.13).

## Next steps

1. The current build with real players on two PCs, start to finish.
2. Several enemies at once and other enemy types; grabs on the player who joined.
3. A signed release.
