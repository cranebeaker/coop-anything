# Metro 2033 Redux (2014)

| | |
|---|---|
| Engine | 4A Engine |
| Versions tested | Steam (app 286690), Epic Games Store and GOG (with a stand-in for GOG's own library), Next-Gen update, Windows 11 x64. The tests run `metro.exe` without SteamStub, SHA-256 `097df1a2be592e652e5f082bb7ecbcf4043d159034f65d2ec6ed34b7efb96f31`; the file Steam installs is `7c35095f27beab83b31914029eca0da07991bba8630ec12ba97eec43ffc60c38`, Epic's and GOG's is `506e96bef28d0f8f64e682ae0a7d64d8c7164e367154fc5ad4c8cc02871b8cf7` |
| Projects | [metro2033redux-coop](https://github.com/realblastex/metro2033redux-coop) (GPL-3.0 or later; MIT up to v0.2.0), directory entry "Metro 2033 Redux"; the axp fork of an early version and [metronet](https://github.com/int3re/METRO-2033-REDUX-COOP), a mod for the GOG version, have directory entries of their own |
| QA level | automated (smoke test and scripted sessions with two and three copies, see QA) |
| Last updated | 2026-12-31 |

## Where things stand

An early build for two or three players that covers the whole story. All games load the next level at the same time, show the same scenes and the same enemies,
and each player has their own guns, rounds, mask, money and loot. Either player leads: the story hears whoever comes first, and a
level ends when both are at its end. When one dies, both go back to the last checkpoint. If the host picks REVIVE, that player goes
down instead, and another one can help them up. NEW GAME together asks for a difficulty and play style, which hold for all, and
co-op has saves of its own. There is a text chat. It installs as one DLL (`dinput8.dll`) next to
`metro.exe`. A lobby in the style of the game's menu uses Steam invites and Steam's relay, so nobody opens a port; a list of
games on the local network and a direct address work too. Those two are the way for the game from Epic Games and from GOG, also
together with friends who have it on Steam.

Two people on two PCs have played it over Steam twice: a few minutes of the prologue on 2026-12-26 (v0.1.0), and 21 minutes from the
prologue to the exhibition on 2026-12-30 (a test build, v0.5.5), without an error or a lost connection. What they saw go wrong is
fixed since: loot for the first one only, people out of step, hands that stood in the air at wheels and doors, places where nobody
could crouch. Everything else was tested with two and three copies of the game on one PC, Steam against a stand-in for it. Still open:
three people on three PCs, and a playthrough. The newest build is
[v0.6.1](https://github.com/realblastex/metro2033redux-coop/releases/tag/v0.6.1).

Discord and Epic Games show friends what is played, with nothing to set up. Steam's friends list takes such a line only from a game's
publisher; the text stands under "View game info" there. The co-op menu switches each of them off.

The mod also mends the game for a single player: a borderless mode, a field of view, a mouse without smoothing, and the hotkeys of
Windows and other programs, which the game swallows.

## Existing work

- [metronet](https://github.com/int3re/METRO-2033-REDUX-COOP) (MIT, 0.5.6 of 2026-12-08): a co-op mod for the GOG version, for two or
  three players, on the same leftover netcode. It credits our early prototype. Its author reports a session of the prologue over Steam.
  It does not support the Steam version. Ours runs on all three. We have read its pages, not tried it.
- No further co-op campaign mod was found (see the "Metro 2033" gap entry: Metro: Terminus archived, Metro 2033 H Hour dead).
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
- Metro: Last Light Redux (app 287390, Next-Gen update) is the same program. Without SteamStub all seven sections of its `metro.exe`
  equal those of 2033 Redux byte for byte, so every address holds for both. The exe picks its game at the start by the levels it finds
  (derived). Levels and scripts are its own. Our mod has not been tried there.
- 4A had a co-op of its own in mind: the settings of both games name a mode for two (`game_type_coop_rush`) and one for four
  (`game_type_coop_def`), and the exe has blocks such as `triggers/player/revive`. The levels for them are not in the files (derived,
  none of it was run).
- Steam's exe is protected by SteamStub: take an unpacked copy for the analysis. A DLL can still come in as `dinput8.dll` and
  wait until the code is decrypted.
- The Epic Games Store and GOG sell the same program without SteamStub: every other section of its `metro.exe` equals Steam's byte for byte,
  and the two files are the same. The exe picks its store (Steam, Epic, GOG's Galaxy) at the start by the DLL that it finds (derived). Outside Steam the saves are
  plain files in `Documents\4A Games\Metro 2033`: what Steam's cloud holds, with a CRC-32 behind it.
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
| who comes first takes the loot, and the other one runs short | the engine has each thing once | each takes their own: at the first touch the host puts a copy in the same place, box or pocket, and each game hides what is the other player's; what a player drops exists once | either player first: 23 loose things of 14 sorts and all that a dead man and a box had; the same after a checkpoint, a death, a rejoin and a level change |
| the joiner loses its things at every death and level change | a new body is a copy of the host's | the host keeps a list of what the joiner carries and gives it to the new body, also from a checkpoint | 20 kinds of things with their counts the same after a respawn, a rejoin, a reload and a level change |
| who joins late sees lamps shine that are off, and no smoke or dust | no save holds scenery: in single player too it is back in its first state after loading | the host writes what differs from the level's start into the joiner's save | about 4,500 lamps, effects and running sounds in 8 levels the same after a rejoin, one lamp excepted |
| a knife thrown by one player crashes the other's game | it starts at the thrower's first-person hands, and only a game's own player has a model of them | it leaves the other player's hand as it leaves a soldier's | knives and dynamite from either player and sticky bombs from the joiner end in the same spot and go off within 0.1 s of each other |
| riders hang a metre behind on trains and lifts | vehicles are not networked, and a place in the world is old by the time it arrives | each game moves its own vehicle by the same inputs; a rider's place is sent relative to it | 0.01 m (median) on handcar, trolley, railcar, train and lifts |
| more than half of the soldiers' shots are missing in the joiner's game, and the rest fly elsewhere | a copy's gun makes bursts and pauses of its own, only some of its states pass the order on, and a copy has no enemy to aim at | the copy fires what the host's soldier has fired, at the enemy the host names; what copies hit is not sent back | 483 of 483 shots in one fight, before 39 to 74 %; 1 to 4 degrees apart (median) |
| trains, lifts and a whole car chase run apart | they are plain motions of scenery, and each game winds them on by its own clock, which every long frame holds up | the host tells the second of each long motion once a second, that of railcars five times; the joiner's game catches up smoothly | 4 to 18 ms over the whole jeep ride; trolleys 0.02 to 0.18 m, before 1 to 1.8 m |
| a mounted gun seats both players, nobody sees the other one turn or fire it, and the hands hang beside the grips | its script hangs "the player" on it in each game, and the gun is not networked | the script belongs to whoever takes the gun, and where the story puts both on one gun each game runs it for its own player; where it points and every bullet are sent, also for soldiers at such guns, and so are the player's hands | the same aim and the same shots in both games with either player and with soldiers; hands 0 to 3 cm off the grips, up to 10 cm while the gun turns fast |
| a ride with a turret is lost in seconds, and shots at the pursuers' vehicles do nothing | hits travel through the network's queue. What comes out skips the engine's check for weak hits, so one bullet also counted for all that the armour hangs on; and the queue took hits on creatures and loose things only | what a hit hands on goes neither through the queue nor past the check, and the queue takes hits on everything | with nobody shooting back the ride is lost after 10 s as in single player, before after 6.7 s; the first vehicle's count of 65 hits is used up in 12 s of the joiner's fire, before it stayed at 60 |
| both press the use key at one thing in the same moment, and it is dead for both | a script needs a frame or more to get hold of a player, and until then the thing looks free | who comes first has it for a second | 30 rounds at a mounted gun, the presses 0 to 110 ms apart: exactly one got it each time |
| the other player's arms hang down while they turn a wheel or change a filter | scripts show such work with a first-person model that only the player's own game has | the places of those hands and of every finger joint are sent 30 times a second, and the arms of the body are put there | 3 cm off on average at two wheels and a switchboard, 0 to 8 cm with filter, watch, lighter, map and charger |
| the joiner's guns change their keys after a death or level change | a new body puts each gun into the first free slot of its kind | the host tells the old slot of each gun and which one was in hand | the same keys after a respawn, a checkpoint and a level change |
| a death ends the session, or leaves one player behind | loading a save right after hosting crashes, and a joiner that dies in its own game only is alive for the host | each game tells the other, then both go back to the last checkpoint: the main menu's map in between, the checkpoint, host again, and the joiner comes back by itself. Who dies twice in a row within 15 s of play gets a new body beside the host, or a deadly checkpoint would go round for ever | both play again 13 s after a death; four deaths in a row, and six that only the joiner's game had seen |
| one mistake sends both back to the checkpoint | the story knows nothing between alive and dead | REVIVE, if the host picks it: the one function that decides a death puts the player on the ground instead, nobody attacks them, and the other one holds the use key beside them for 4 s. After 30 s, or when both are down, it is the checkpoint. Bad air, water, pits and scenes kill as before | either player down and helped up, nobody comes, both down, down at a mounted gun, the joiner down on a ladder, a checkpoint meanwhile |
| a level change crashes or loses the joiner | the client's own way loads the level without a network | keep the connection, wait for "level ready", then join again in the same process | all 27 levels one after the other in one session |
| saves made while hosting can't be loaded | the format depends on the multiplayer flag, and the joiner's body is in them | clear the flag while the save is written, leave the body out | they load in single player too |
| what the joiner has used is dead after a checkpoint | a save holds the links between script blocks, and the mod's own ones stood in their place | the engine's links are put back while a save is written | a checkpoint with either player at a mounted gun, then a death: the gun works for both again |
| who joins late sees people hang where they were seconds before | the engine works off all "detach" of a frame before its "attach", and a joiner gets both in one frame | a detach takes the waiting attach of the same thing out of the queue | the last level: Miller and the car's gun are where the host has them, before 10 m off |
| the other player and everybody else move in uneven steps, worst over Wi-Fi | the engine gives a state the time it came at, less half the round trip, and shows what was 50 ms ago | the host's game clock travels at the end of each packet, and a state is shown by that, moved by the delay that nearly all packets keep; long frames of the own game are taken out, pauses are not | steps more than 2 cm off: 16 to 41 a minute on a good line, before 105 to 206; 48 to 89 on a bad one, before 528 to 949 |
| the man on the handcar pumps beside his lever | his motion and the lever's loop start when their own messages arrive, and stay 0.25 to 0.38 s apart | the host tells such pairs, and the lever follows the partner's own copy of the man | 0.00 s apart, hands 2 to 8 cm off as in the host's game, before up to 58 cm |
| the partner waits 5 to 12 s longer at every level change | the engine tells a client about the next level only when the host's load is over | the host says the name first, the partner's game loads the level by itself behind the loading screen and joins as soon as the host is in | 1.7 s from the host's key until both play, before 2.4 s, with all files in memory |
| a third player has no guns in a guest's game, stands with the head in a ceiling, or leaves one guest in the old level | everything that was "the partner" is one of two now: what guests tell about themselves goes to the host only, and what is made anew for a late joiner disturbs the other guest | one number per person for the whole session; the host passes on what guests say; a late joiner's things are made for that one alone; every wait is for all | three games through all 27 levels, see QA |
| a guest who comes straight back crashes | the order to remove their old body waits in a queue while the host's game is held, and the world that they get still has that body in it, whose numbers are given away again | what carries the engine's own mark "on its way out" is left out of that world | leaves and comes back while the host is in the pause menu, and at a full game: one body each, no error |
| nobody can join over the internet without an open port | ENet on plain UDP | the exe's imports `WSASendTo` and `WSARecvFrom` are replaced: packets for 240.0.0.n become Steam messages to player n of the lobby | whole sessions over the stand-in for Steam with 60 ms each way and 2 % loss |

## QA

- Two copies of the game on one PC, driven by console commands, a simulated gamepad and waits on log lines. Commands and setup
  are in the project's [docs/DEVELOPING.md](https://github.com/realblastex/metro2033redux-coop/blob/main/docs/DEVELOPING.md).
- `scripts/smoke_test.ps1` starts both, plays, and checks 11 facts from the logs: both alive, no crash, the joiner's body in both
  games, equal places, no errors, the host's tasks on the joiner's map. With `-Death` it is 15: shots at the other player do nothing,
  and the joiner's death takes both back to the checkpoint. With `-Revive` it is 17: the joiner goes down and is helped up, goes down
  again, nobody comes, and both are back at the checkpoint. `-Steam` runs it through the lobby, an invite and the stand-in.
- `lan_test.exe`, `steam_test.exe`, `presence_test.exe` and `limbs_test.exe` check the LAN list, the clock, the Steam layer, what Discord and Epic get and
  the arms of the other player's body without the game.
- 2026-12-27, commit `f65f609`: all four runs of the smoke test passed (11 of 11 checks by address, 15 of 15 with `-Death`, 11 of 11
  from a chapter save, 11 of 11 with `-Steam`). All 27 levels, each with both games alive and no error line: 0 of 416 guns different, 0
  of 2,136 things usable in one game only, 4 of 9,545 lamps different (two parts of a welder's flame, which flickers, and two lamps), 532
  of 546 animated creatures with every bone within 5 cm of the host's, 8 more than 15 cm off, and 9 of 1,275 creatures in a body state
  that the host's had not had in the last half second.
- 2026-12-28, the release `v0.2.1` (`bd51b2a`), with REVIVE and the fix for two presses in one moment: all four runs passed again (17 of
  17 checks with `-Revive`, 15 of 15 with `-Death`, 11 of 11 from a chapter save and with `-Steam`). All 27 levels, both games alive and
  no error line: 0 of 426 guns and 2 of 9,545 lamps different, 527 of 552 animated creatures with every bone within 5 cm of the
  host's, 8 more than 15 cm off, and 3 of 1,277 creatures in a body state that the host's had not had in the last half second.
- 2026-12-29, the release `v0.5.0` (`3bb3abe`), in which either player leads the story: all four runs passed. All 27 levels, both games alive
  and no error line: 0 of 426 guns and 1 of 9,545 lamps different, 519 of 527 animated creatures with every bone within 5 cm of the host's, and
  4 of 1,274 creatures in a body state that the host's had not had in the last half second.
- 2026-12-30, the release `v0.5.1` (`2510645`), a hotfix: all four runs passed. All 27 levels, both games
  alive and no error line: 0 of 426 guns and 5 of 9,545 lamps different (ones that flicker), 522 of 530 animated creatures with every bone
  within 5 cm of the host's, and 4 of 1,275 creatures in a body state that the host's had not had in the last half second. It also plays
  together with `v0.5.0`, whichever of the two hosts.
  Epic's program, in a copy of the game, hosted and joined together with a copy of Steam's version: 15 of 15 checks with `-Death`, NEW GAME and LAST
  CHECKPOINT from the menu, a level change and a death. Not tested: a start by Epic's own launcher, and two copies of Epic's version.
- 2026-12-31, the release `v0.6.0` (`1f74702`), with a third player, a text chat and all games loading together: all four runs
  passed. All 27 levels with two players, both games alive and no error line: 0 of 426 guns and 3 of 9,545 lamps different, 519 of
  526 animated creatures with every bone within 5 cm of the host's, and 8 of 1,274 creatures in a body state that the host's had
  not had in the last half second. The same 27 levels with three copies: all three alive, no error line. The first of these rounds
  had found that the third player can see the second without their guns when both arrive in the same second; that was repaired,
  and the whole round ran again.
  The versions of Epic Games and GOG, in copies of the game, as host, as guest and for a new player, together with a copy of
  Steam's. Not tested: three people on three PCs, and GOG's version with GOG's own library.
- 2026-12-31, the release `v0.6.1` (`93d9f5f`), which mends the worst of what four reviewers found in `v0.6.0` after it was out: all four runs passed. All 27
  levels with two players, both games alive and no error line: 0 of 446 guns and 1 of 9,545 lamps different, 521 of 528 animated creatures
  within 5 cm, 9 of 1,274 in another body state. Three copies, two in a lobby and the third joined through the PC's own network
  address; a third game that hangs while a level loads; a friend who leaves the lobby after the start; together with `v0.6.0`.
- A script that follows the story with both players has played all 27 levels, eight of them to their real end, the others for 5 to 10 minutes each.
- Read-only tools compare the memory of both games, entity by entity: place, motion, body state, bones, guns with their rounds,
  lamps, items. They ran in all 27 levels, reached one after the other by the story's own level changes.
- Special cases by script: the host dies (in a scene, next to enemies, right after a level change), its game is killed and started
  again, the joiner dies in a grab or on a moving train, leaves and comes back, a player too many is turned away.

## How to play

All players download the zip from the [release](https://github.com/realblastex/metro2033redux-coop/releases/latest), extract it
into the game folder and start the game as always. All need the same version. F7 opens the co-op menu. Guide:
[docs/PLAYING.md](https://github.com/realblastex/metro2033redux-coop/blob/main/docs/PLAYING.md).

## Known issues

- Two people have played it for 21 minutes. Three have played it as three copies on one PC only.
- Nobody has played the whole story yet. The script mentioned above has eight of the 27 levels behind it from start to end.
- With three players and REVIVE only one can be down at a time. A fourth player is turned away.
- The other player's head hung down on a picture of the real session. The cause is not known, it never came again; the log notes it.
- No slow motion in co-op. The other player's night vision goggles, map and lighter are not drawn.
- REVIVE was not tested over a real Steam connection.
- `v0.6.0` and `v0.6.1` connect to each other, not to older versions.
- Lobbies and invites need the game from Steam. The game from Epic Games or GOG plays over the local network or by address. When two of
  three are in a Steam lobby, the third joins by address once the level runs. The host needs `v0.6.1` for that: in `v0.6.0` nobody on another
  PC got in, and our tests, with all copies on one PC, could not see it (lesson 184).
- The mod uses fixed addresses of one `metro.exe` and stays off with any other.

## Next steps

A session of three people, a longer one of two, and a playthrough, level by level. What was not measured yet is listed in section 14 of the project's
FINDINGS.
