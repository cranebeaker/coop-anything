# Metro 2033 Redux (2014)

| | |
|---|---|
| Engine | 4A Engine |
| Versions tested | Steam (app 286690), Next-Gen update, Windows 11 x64. The tests run `metro.exe` without SteamStub, SHA-256 `097df1a2be592e652e5f082bb7ecbcf4043d159034f65d2ec6ed34b7efb96f31`; the file Steam installs is `7c35095f27beab83b31914029eca0da07991bba8630ec12ba97eec43ffc60c38` |
| Projects | [metro2033redux-coop](https://github.com/realblastex/metro2033redux-coop) (MIT), directory entry "Metro 2033 Redux"; the axp fork of an early version has a directory entry of its own |
| QA level | automated (smoke test and scripted sessions with two copies, see QA) |
| Last updated | 2026-12-26 |

## Where things stand

An early test build for two players that covers the whole story. Both games load in step, show the same scenes and the same
enemies, and each player has their own guns, rounds, mask and money. It installs as one DLL (`dinput8.dll`) next to
`metro.exe`. A lobby in the style of the game's menu uses Steam invites and Steam's relay, so nobody opens a port; a list of
games on the local network and a direct address work too.

All of it was tested with two copies of the game on one PC, the Steam part against a stand-in for Steam. Still open: real
Steam accounts, two PCs, and a playthrough by two people. There is no release; the zip is built from source.

## Existing work

- No other co-op campaign mod was found (see the "Metro 2033" gap entry: Metro: Terminus archived, Metro 2033 H Hour dead).
- [MetroDeveloper](https://github.com/tsnest/MetroDeveloper): developer tools for Redux with a `multiplayer_fix` for the
  engine's leftover multiplayer. It predates the Next-Gen update and disables itself there, but its notes pointed at the
  leftover netcode.
- The axp fork (`player2-loot-rejoin`) started from the November 2026 prototype and goes its own way, for example with a
  player who goes down and gets up again.

## How the game works (for co-op)

- `metro.exe` still holds 4A's own network mode: ENet on UDP 1000, console commands `server` and `connect <ip>`. A client
  receives the host's quick save and loads the level from it.
- The engine networks players and active creatures: place, movement and a motion number. Doors, items, vehicles, effects and
  scripts are not in it, and neither is most of what a creature's body does.
- A story level has one `player`, linked to no network slot. The host can clone it with the engine's own spawn event, which
  also reaches the other game.
- The flag that says "multiplayer" also switches rules: 223 functions read it in 248 places, and many of them play deathmatch.
- The story lives in graphs of script blocks (triggers, actions, links between them), about 145 of which take the player's
  hands or camera. "The player" in them is always the game's own one.
- Steam's exe is protected by SteamStub: take an unpacked copy for the analysis. A DLL can still come in as `dinput8.dll` and
  wait until the code is decrypted.
- Addresses and structures, labelled verified, derived or unknown:
  [docs/FINDINGS.md](https://github.com/realblastex/metro2033redux-coop/blob/main/docs/FINDINGS.md).

## What we changed

| problem | cause | fix | proof |
|---|---|---|---|
| the joiner has no body, and the host crashes when somebody connects | nothing spawns a player in a story level; the engine writes the new slot past the end of its list | the host clones its player through the engine's spawn event; the list is grown first | both have a body and see each other in all 27 levels |
| levels start at different times, scenes run apart | each game loads for itself and runs its own copy of the scripts | a pause of our own until both have loaded; only the host runs the scripts and sends every action, with its age for those who join late | clocks within 0.3 s of each other, the same scene on both screens |
| no third gun, dropped guns vanish, shops are free | deathmatch rules behind the multiplayer flag | every place that reads it was looked at; 39 of the 248 now read a byte that is always 0; the flag stays set for the network code | guns, slots, rounds, prices and the way a player starts and stops as in the story, for both |
| running monsters are 1.7 m, at worst 14 m off | the engine sends about seven creatures every 66 ms | every 33 ms, up to 1024 bytes | 0.5 m and 160 ms behind in a fight with 41 creatures |
| more than half of the host's world updates get lost while a script sends a lot | in ENet a reliable packet cancels the unreliable ones queued before it on the same channel, and a lost one holds the others up | the world update gets ENet channel 1, which the engine leaves unused | at 60 ms each way and 2 % loss the joiner's newest state is older than 150 ms for at most 0.1 % of the time, before up to 3 % |
| the joiner waits 25 s for the world on a line with 120 ms | 4A starts ENet with a round trip of 50 ms, takes a slower line for a jam and throttles down to one packet per round trip | open the throttle and never step it down | 440 KB in 2 s instead of 21 to 25 s, at 2 % loss |
| people and monsters take other poses, lie elsewhere, or stand still in a scene | the engine sends no script motions, no body states, no falling things | messages for these; both games work out the same random variant from the creature's id and the host's clock | in a fight of 45 creatures another body state for at most 1 % of the time over a line with 120 ms and 2 % loss; bodies on the ground 0 to 7 cm apart |
| people and monsters die another way in each game | each game picks the motion by its own bone and speed, and the animation graph throws dice below that | the host names the motion, and the graph's choice follows an order that both games know | 44 of 46 deaths by the same motion, bodies limp 0.02 to 0.16 s apart (median) |
| monsters pass the joiner by | scripts lock them onto "the player", and the triggers for "somebody is close" wait at the host only | the lock moves to the nearer player, the triggers wait at both, and "the player" of a monster's script is its prey | in four levels nobody passed the nearer player by; a sleeping librarian wakes for the joiner too |
| the joiner dies in one burst, or chokes where the host breathes | 21 blocks of a player's own scripts run once, when the level starts, before the joiner has a body | the mod runs them for every new body and copies the state of the gas script from the host's | the host's and the joiner's own scripts wait for the same things |
| doors, wheels, shops and traps work for the host only | the scripts ask whether the user is "the player" | whoever starts such a script owns it: hands, camera and keys run in the owner's game, the rest on the host, and the links between both are sent | the joiner pushes doors open, turns wheels, buys, plants the bomb, and fights free from nosalises, demons, watchmen and traps |
| gifts, prices and looks of the story count for the host only | "the player" gives, pays, takes and looks in each game for itself | the mod remembers who used, paid or looked: what the story hands out goes to both, what one buys, finds or pays is that player's alone | armory gifts, revolver, flamethrower, filters and money in six levels, shops and beggars paid by the joiner |
| the joiner loses its things at every death and level change | a new body is a copy of the host's | the host keeps a list of what the joiner carries and gives it to the new body, also from a checkpoint | 20 kinds of things with their counts the same after a respawn, a rejoin, a reload and a level change |
| who joins late sees lamps shine that are off, and no smoke or dust | no save holds scenery: in single player too it is back in its first state after loading | the host writes what differs from the level's start into the joiner's save | about 4,500 lamps, effects and running sounds in 8 levels the same after a rejoin, one lamp excepted |
| a knife thrown by one player crashes the other's game | it starts at the thrower's first-person hands, and only a game's own player has a model of them | it leaves the other player's hand as it leaves a soldier's | knives and dynamite from either player and sticky bombs from the joiner end in the same spot and go off within 0.1 s of each other |
| riders hang a metre behind on trains and lifts | vehicles are not networked, and a place in the world is old by the time it arrives | each game moves its own vehicle by the same inputs; a rider's place is sent relative to it | 0.01 m (median) on handcar, trolley, railcar, train and lifts |
| the host's death ends the session | loading a save right after hosting crashes | load the main menu's map in between, then the checkpoint, host again; the joiner waits and comes back by itself | seven deaths in a row in the same two processes, about 20 s each |
| a level change crashes or loses the joiner | the client's own way loads the level without a network | keep the connection, wait for "level ready", then join again in the same process | all 27 levels one after the other in one session |
| saves made while hosting can't be loaded | the format depends on the multiplayer flag, and the joiner's body is in them | clear the flag while the save is written, leave the body out | they load in single player too |
| nobody can join over the internet without an open port | ENet on plain UDP | the exe's imports `WSASendTo` and `WSARecvFrom` are replaced: packets for 240.0.0.n become Steam messages to player n of the lobby | whole sessions over the stand-in for Steam with 60 ms each way and 2 % loss |

## QA

- Two copies of the game on one PC, driven by console commands, a simulated gamepad and waits on log lines. Commands and setup
  are in the project's README, "Test with two copies on one PC".
- `scripts/smoke_test.ps1` starts both, plays, and checks 11 facts from the logs, 15 with `-Respawn`: both alive, no crash, the
  joiner's body in both games, equal places, no errors, the host's tasks on the joiner's map, and with `-Respawn` that shots at the
  other player do nothing and that a killed joiner gets a new body. `-Steam` runs it through the lobby, an invite and the stand-in.
- `lan_test.exe` and `steam_test.exe` check the LAN list and the Steam layer without the game.
- 2026-12-26, commit `257c236`: all four runs of the smoke test passed (11 of 11 checks by address, 15 of 15 with `-Respawn`, 11 of
  11 from a chapter save, 11 of 11 with `-Steam`). All 27 levels, each with both games alive and no error line: 0 of 422 guns
  different, 0 of 2,132 things usable in one game only, 4 of 9,545 lamps different (a smoker's lighter and a welder's flame, which
  flicker), 496 of 533 animated creatures with every bone within 5 cm of the host's, 25 more than 15 cm off, and 5 of 1,275 creatures in
  a body state that the host's had not had in the last half second.
- Read-only tools compare the memory of both games, entity by entity: place, motion, body state, bones, guns with their rounds,
  lamps, items. They ran in all 27 levels, reached one after the other by the story's own level changes.
- Special cases by script: the host dies (in a scene, next to enemies, right after a level change), its game is killed and started
  again, the joiner dies in a grab or on a moving train, leaves and comes back, a third player is turned away.

## How to play

Build the zip with `scripts/package.ps1`. Both players extract it into the game folder and start the game from Steam. F7 opens
the co-op menu. Guide: [docs/PLAYING.md](https://github.com/realblastex/metro2033redux-coop/blob/main/docs/PLAYING.md).

## Known issues

- Not tested: real Steam accounts, two PCs, more than two players.
- All 27 levels start and were sampled, none was played from start to end by two people.
- The story follows the host: a scene that begins when somebody walks into a place waits for the host.
- A mounted gun seats both players when one of them takes it.
- No slow motion in co-op.
- The mod uses fixed addresses of one `metro.exe` and stays off with any other.

## Next steps

A test with two Steam accounts on two PCs, then a playthrough by two people, level by level. What was not measured yet is listed
in section 14 of the project's FINDINGS.
