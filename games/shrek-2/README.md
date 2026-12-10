# Shrek 2 (2004)

| | |
|---|---|
| Engine | Unreal Engine 2 (KnowWonder build; exact revision unknown) |
| Versions tested | Russian 1C disc edition, version 1.00: `Game.exe` SHA-256 `4900AA131CF35D4951943F2D6EE831841745AF8E5D657FFDCFD7FB012CBAA2EF`, `Engine.dll` SHA-256 `79EB368BA102740644EB6537E1CABFE7BA58DF7BBA47DC4045653CD30A2385E3`, Windows 11 |
| Projects | [Shrek 2 Enhanced](https://github.com/stxlvn/shrek2-enhanced) (MIT, this write-up); [Shrek2-Multiplayer](https://github.com/Master-64/Shrek2-Multiplayer) and its fork [Michiocre/Shrek2-Multiplayer](https://github.com/Michiocre/Shrek2-Multiplayer) (prototype). Directory entries: "Shrek 2" in [DIRECTORY.md](../../DIRECTORY.md) |
| QA level | automated |
| Last updated | 2026-11-29 (mod commit `1ef07c5` of 2026-11-22) |

## Where things stand

Up to four players can play the story levels of the 2004 PC game together in the host's world, over LAN, a direct
address or UPnP. On 2026-11-21 the owner and a friend played over a VPN on two PCs. Most bugs they found are fixed in
`2ba1e95` and `1ef07c5`; the guest's low frame rate at the start and the sound after Alt+Tab are still unchecked. Since 2026-11-22 a play-test bot plays both sides from the main menu, like players, and walks the
levels on a map it makes from the engine's traces. It found the worst guest bug so far: the guest's hero stayed hidden
after every host cutscene. Nobody has played the whole story through together yet, and long sessions over the Internet
are barely tested. There is no public release: the sources are on GitHub (commit `1ef07c5`, 2026-11-22), and the setup is
built locally from them but was not run in game.

Shrek 2 Enhanced works only on the Russian 1C edition: its setup checks the hash of `Engine.dll`, and the 1C script
packages differ from the English ones.

## Existing work

| Project | What it is | Co-op | Last activity | Source |
|---|---|---|---|---|
| Shrek 2 Enhanced | script package `Enhanced.u` plus an engine layer (`d3d8.dll` proxy) and a setup | 2-4 players, story levels, host's world | 2026-11 | https://github.com/stxlvn/shrek2-enhanced |
| Shrek2-Multiplayer (Master_64) | a chat and menu skeleton on the MPak library: lobby page, T-key chat, the local hero's position sent as text every tick to ghost pawns | players visible only; its header lists shared inventory, level transfer, saves and enemy targeting as open tasks | 2025-02 | https://github.com/Master-64/Shrek2-Multiplayer |
| Michiocre/Shrek2-Multiplayer (branch `rewrite`) | the same with the author's own TCP text link and a Node.js relay with room codes (`RoomServer`) | as above, no port forwarding | 2026-08 | https://github.com/Michiocre/Shrek2-Multiplayer |
| Shrek 2.2 (Master_64) | full-game mod on the English edition; MPak library with `MPatcher` level fixes | "Online P2P Multiplayer" listed as a future feature only | 2025-07 | https://github.com/Master-64/Shrek-2.2 , https://github.com/Master-64/MPak |
| Shrek 2 Remastered (Aspyr) | official remaster with couch and online play | official, a different game | announced for 2026-11-10 | see [NOTES.md](NOTES.md), "Existing work" |

Details of the review (what MPak and the forks contain, what was worth taking) are in [NOTES.md](NOTES.md),
"Shrek 2.2, MPak and the Shrek2-Multiplayer forks".

## How the game works (for co-op)

- Unreal Engine 2 with its replication and `IpDrv.dll` shipped, but no multiplayer mode or menu. A listen server starts
  with `<map>?listen` once a three-place patch of `Engine.dll`'s network start is applied ([NOTES.md](NOTES.md), "Level
  change with a client").
- Gameplay is UnrealScript in `KWGame.u` and `SHGame.u`. UELib decompiles every class (2,192 classes in the five script
  packages). The Shrek 2 Level Editor supplies `UCC.exe` and stub packages that a mod compiles against. Its classes are older
  than the game's: `PlayerController.ClientHearSound` has 6 parameters there and 7 in the game, `Actor.PlayMusic` differs,
  and `Actor` lacks `PreSaveGame`/`PostLoadGame`. A mod must not call `Super` on, or override, what the stubs declare differently.
  A function the stubs have and the game lacks shows up at load as "Warning: Missing Function ..." in `Game.log`; the
  reference is NULL, and calling it crashes (`Super.CM` of `KWPawnNative`).
- In this build, writes into a script `array<bool>` were lost; `array<byte>` keeps them.
- **One hero everywhere.** The scripts read `LevelInfo.PlayerHeroActor` 1,399 times in 235 classes. Enemies, traps,
  pickups, save fairies, bosses, the HUD, cutscenes and camera triggers all see only the host's hero.
- Some hero states run only on the server. Hanging on vines and ledges (`MountHanging`) reads `ShimmyControlRight`/`Up`,
  which only the stock input class sets, on the player's own machine. A hero walks along the camera's axes, not the
  controller's.
- Level karma objects (the swamp's punching bags) are not replicated: each machine simulates its own copy.
- **Per-level values on placed actors.** A map sets values on the hero it places (read from the retail maps with UELib):
  - `7_Prison_Donkey` Steed: double jump 128 (class default 96);
  - `4_FGM_PIB` Puss: dies from falls over 1000 (default 768);
  - `6_Hamlet` Shrek: walk speed 200;
  - `10_Castle_Siege`: run speeds 300 / 240 / 157.5;
  - `1_Shreks_Swamp`: no jump attack.

  A hero spawned from the class does not get these values.
- **Cutscenes** are `KWCutScene` scripts that possess the cast with `KWCutController` and drive the host's camera. A level's
  opening starts from the `PlayerStart` event.
- **Saves:** save fairies call the stock `SaveGame`. A stock load loses each hero's health (it comes back as 100) and the
  link of placed projectors to the renderer (`RenderInfo` is transient), as MPatcher found.
- **Loading:** a network client that leaves the network level for a local map crashes while painting the loading screen
  (`UGameEngine::PaintProgress`). The level's terrain is drawn there for the first time, and its heightmap data is
  already gone: a NULL read in `ATerrainInfo::UpdateVertices`.
- **Rendering:** with Windows' own Direct3D 8, exclusive full screen never recovers after Alt+Tab. With MSAA on,
  `ReduceMouseLag`'s per-frame back-buffer lock fails and ends the game.

## What we changed

All in [Shrek 2 Enhanced](https://github.com/stxlvn/shrek2-enhanced). Earlier work (lobby in the book menu, LAN search,
UPnP, co-op checkpoints and saves, gates before cutscenes, leash, death and revive, enemy scaling, Hor+ field of view, HUD,
animation sync, setup with rollback) is described in [NOTES.md](NOTES.md).

Added 2026-11-21 and 2026-11-22 (commits `84ba79d`, `2ba1e95`, `1ef07c5`; details and runs in [NOTES.md](NOTES.md)):

| Problem | Cause | Fix | Check |
|---|---|---|---|
| The guest's hero stayed hidden, still and without collision after every host cutscene (since the first commit; reported as "stuck inside the stump") | the hidden flags were an `array<bool>`, whose writes were lost | `array<byte>`, plus a safety net that shows a hero left hidden | tour `t1`: hidden and back balanced on all 13 levels. `v2`: hidden by the vine's cutscene at t=440, back next to the host at 442 |
| Guest crashed joining a level with an opening (2 in about 20 joins) | the host sent the guest to his opening before the guest had set the flag for the loading-screen skip; the layer's flag test also wrapped round in the same timer tick | the flag is set before the trip; flag and time are kept apart | join loop `s`: 8 levels, 11 intro trips, 11 skips, 0 crashes (summary in NOTES) |
| Black screen after Alt+Tab (real session) | exclusive full screen on Windows' Direct3D 8 | borderless window over the monitor (`Borderless=False` keeps the old mode) | `at4`: minimise and Alt+Tab, no device change |
| MSAA did nothing, or ended the game | MSAA was off; the per-frame lock fails on multisampled buffers | lock skipped; real reads answered from the front buffer, only when the game is alone on its monitor | `at10`: 8x MSAA, screenshot fine |
| Punching bag gone for the host but there for the guest | karma objects are not replicated | the host sends hidden karma objects and their poses while they move | `lc16`: the guest broke the bag in 4 blows, his copy swung and hid |
| Guest stuck in a climb, T pose after lily pads | the guest's own climb sometimes never ends; a lily pad is a mount that turns the movement animation off | climb watch on both machines (only for a hero that stays put); the animation is switched back on | `lc14`: put on top after 5 s. 61 lily hops, no T pose |
| A guest could not move along a vine or climb a ledge | hanging runs on the server, and the guest's keys never reached it | the keys are sent on change | **not run** on a real vine |
| Guest's camera ignored camera triggers, and was inside Mongo | triggers set only the host's camera; one camera size for every hero | the server sends each guest the trigger he stands in; the camera takes the hero's own size | screenshots in 7_Prison_Donkey, 4_FGM_PIB, 10_Castle_Siege |
| Lifts and platforms started under one player | stock | they start when every player stands on them, or 90 s after the first | 8_Prison_PIB (2 lifts), 6_Hamlet_Mine (1). 0 found in 10_Castle_Siege and 9_Prison_Shrek (cause unknown) |
| Held 90 s at triggers that play no scene; level restarted when the guest was down during the host's cutscene | gates on `_OFF` triggers; the host had no pawn and was not counted | skip `_OFF`; everybody must be in the world and down | not re-run |
| Creating a game reloaded the menu; book menus spread over two pages | stock | `ULevel::Listen` on the running menu level; captions measured and laid out on one page | `lob2`; game screenshots of every main and pause menu page at 1280x720 |

Added 2026-11-20:

| Problem | Cause | Fix | Check |
|---|---|---|---|
| Enemies, traps, pickups and bosses ignored the guests | one global hero (above) | engine-layer hook of the VM opcode that reads object variables (`GNatives[0x01]`) answers each reader. Owners get their player's hero, a hero's own code gets itself. An event about an actor (`Touch`, `Bump`, `HitSHPawn`, ...) gets that actor for 3 s. Other actors get the nearest usable hero (1.5 s hysteresis). Host-only functions and classes get the host. | 4-player swamp run: 3 guests spawned and moved, about 1,900 swapped reads per 20 s, no deaths |
| Guests saw the opening wrongly | the host's cutscene was mirrored | each guest plays the level's opening alone as a single-player game (`?EnhIntroOnly`), then joins with `?EnhIntroDone`. He appears where the host's hero stands after the opening. | run `lc8`: opening 115 s on the guest, joined, spawned 125 units from the host |
| Guest client crashed after its opening | the `PaintProgress` crash (above) | the engine layer skips `PaintProgress` while the process is a network client | `lc8`, `lc10`, `hv1`, `sw1`: no crash |
| Host played on while a guest watched | the owner's rule | the host pauses the world (`Level.Pauser`) with a note until every guest sent to an opening is back, or 4 minutes pass | `lc10` (24 s), `hv1` (14 s), `sw1` (11 s) |
| Guest heroes missed the level's values | spawned from the class | the guest copies them from the host's hero (same class); the guest's machine gets the jump heights for prediction | `hv1`: guest Puss got fall distance 1000 |
| Music, boss bar and timers only on the host | played locally | music changes are relayed (ALAudio hooks); boss bar, game and potion timers are drawn on the guest HUD | swamp and boss runs |
| MPatcher fixes | see [NOTES.md](NOTES.md) | Steed double jump 128, Puss falls up to 1000, swinging balls hit with a 100 x 100 cylinder, health and projectors restored after a stock load (credited to Master_64) | `sv1`: health 37 came back as 100 and was restored to 37; projector `RenderInfo` was 0 after the load and is attached again. `tw1`, `tw2`, `hv1` logged the changed values. |
| 794 `Accessed None` lines per run on a guest | Puss's sword exists only on the server | the sword notifies skip when there is no sword | `sw1`: 0 |

## QA

The rig runs host and guests as separate game copies of a sandbox install on one PC:
- quiet windows on a second monitor that never take focus;
- My Documents redirected by a proxy DLL, with a check that the real `Documents\Shrek 2` did not change;
- scripted input on the guests;
- the game's own screenshots;
- a log check per run: who joined, who got a pawn, deaths, leash, mod warnings, crashes, T-pose repairs, cutscenes.

Since 2026-11-22 a play-test bot in the mod plays both sides (`EnhancedPlayBot`, `EnhancedNav`; off unless the `SHREK2_BOT`
environment variable is set):
- host and guest start as `Game.exe` with no arguments, and the bot clicks through the menus, the lobby and Ready;
- the host's bot follows written steps per level (970 steps for 17 maps), then the level's pickups and triggers to the
  exit;
- the guest's bot walks to the host on its own map of the level, made from the engine's traces;
- a stall the bot cannot solve is a logged HOP (the hero is put at the point), counted as the bot's limit, never as a
  game result.

The rig scripts live in the owner's workspace, not in a public repository. The bot and the test window shim
(`tools/quiet`) are in the mod's repository, and so is the installer test (`tests/test_installer.ps1`).

Runs of 2026-11-21 and 2026-11-22 (sandbox, Russian 1C edition; two copies on one PC unless noted):

| Run | Level | Result |
|---|---|---|
| `lob2` | menu | lobby opened in place, a guest joined, closed and opened again, no crash |
| `at4`, `at10`, `af2` | swamp, one copy, full screen | Alt+Tab without a device loss; 8x MSAA, 100-340 fps; the anisotropy list opens |
| `lc14`, `lc16` | swamp | stuck climb repaired after 5 s; the guest broke the punching bag, his copy followed |
| `n3`, `n5` | from the main menu | menu, lobby, Ready, the guest's own opening, join: fine on levels 1 and 2. In `n5` the bots finished level 2 in co-op |
| `h1`-`h6` | 3_The_Hunt_Part1 | found the hidden-guest bug and the restart during the host's cutscene (both fixed) |
| tour `t1` | 13 levels x 7 min | every level loaded and was played in co-op; hidden/back balanced everywhere; **one guest crash** (6_Hamlet, fixed afterwards) |
| join loop `r` | 5 levels with an opening | **failed** on 6_Hamlet (guest crash, the second cause) |
| join loop `s` | 8 levels with an opening | 8/8 ok, 11 intro trips, 11 loading screens skipped, 0 Critical errors, 0 missing imports |
| single checks | 7_Prison_Donkey, 4_FGM_PIB, 10_Castle_Siege, 8_Prison_PIB, 6_Hamlet_Mine, swamp | camera triggers and Mongo's camera (screenshots); 3 lift gates; 61 lily hops without a T pose; the guest's bot followed the host for 15 min with 0 hops |
| installer test | scratch game copy | PASSED: 68 checks on 2026-11-21 (without the HD pack), passed again on 2026-11-22 |

The tour and the join loops ran on builds from before the last camera, lift and lily fixes. The full tour has not been
repeated on `1ef07c5`, and the setup built from it was not run in game.

Runs of 2026-11-20 (sandbox, Russian 1C edition):

| Run | Players | Level | Result |
|---|---|---|---|
| `lv1` | 4 | 1_Shreks_Swamp | 3 guests joined and moved, hook active, only stock `Accessed None` warnings |
| `lc8` | 2 | 1_Shreks_Swamp | guest's own opening, rejoin at the obstacle course, no crash |
| `lc9` | 2 | 1_Shreks_Swamp | **failed**: the guest's own opening stopped in its 3rd second (cause not proven), the host waited the full 240 s |
| `lc10` | 2 | 1_Shreks_Swamp | pause 24 s with the note, guest next to the host |
| `sv1` | 1 | 1_Shreks_Swamp | stock save and load: both stock bugs shown and fixed |
| `tw1`, `tw2` | 1 | 8_Prison_PIB, 3_The_Hunt_Part2 | Steed, Puss and swing-stone values changed |
| `hv1` | 2 | 7_Prison_Donkey | level values copied to the guest, pause 14 s |
| `sw1` | 2 | 4_FGM_PIB | 0 sword warnings (794 before) |
| installer test | - | scratch game copy | PASSED, 58 checks (without the HD pack) |

The earlier 4-player sweep of all 20 maps (`runlevels.ps1`) has not been repeated since these changes.

## How to play

No public release yet. Build from the sources ([README of the mod](https://github.com/stxlvn/shrek2-enhanced#building)).
The setup installs into the 1C edition and backs up every file it changes. Host and join from the book menu. For a bug
report, send `Documents\Shrek 2\Game.log` and `Documents\Shrek 2\enhnative.log` from both PCs.

## Known issues

- Guests cannot use potions, the shops or the wanted posters: in the stock code they belong to the host's hero controller.
- Mid-level cutscenes are seen through the host's camera. The swamp's in-level movie plays only on the host.
- A guest hanging on a vine or a ledge: his keys are sent to the server now, but this has not been run on a real vine. His
  own screen shows no hanging pose, because the state runs only on the server.
- A guest's own climb sometimes never ends on his machine (cause not found). The climb watch puts him on top after 5 s.
- No lift gates were found in 10_Castle_Siege and 9_Prison_Shrek, so their lifts still start under one player.
- Menus were checked at 1280x720 only. The guests' pause menu pages were not checked.
- Sound after Alt+Tab was not checked by ear. In the real session the guest ran at about 10 fps at the start (no data yet).
- In one test run a guest's own opening stopped and the host waited 4 minutes before going on (`lc9`, not seen again).
- Guests' logs have about 3,000 stock `Actor.CM Accessed None` lines per tour. They are harmless.
- Play over the Internet (one real session, over a VPN) and long sessions are barely tested.

## Next steps

- Run the setup built from `1ef07c5` in game, then make the first public release.
- Repeat the bot tour and the four-player sweep of all 20 maps on `1ef07c5`, and check what was not run: a guest on a real vine, the Hunt's bounce pad, and why two
  levels found no lifts.
- Potions, shop and posters for guests (needs a hero controller for guests).
- The swamp's in-level movie for guests.
- A guest playing the Steed (client-side jump sync) has not been exercised.
- A relay with room codes for players without UPnP (idea from the Michiocre fork; needs a hosted server).
