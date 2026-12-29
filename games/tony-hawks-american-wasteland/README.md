# Tony Hawk's American Wasteland (2005)

| | |
|---|---|
| Engine | Neversoft engine (the THUG2 lineage), QB (QScript) bytecode scripts in `.pak` / `.pab` archives |
| Versions tested | PC 1.01, no-CD `THAW.exe` SHA-256 `32c15de0a0f88b667128fece494395d69220d7c9ed5c2beba20dbf99e8528a8e`; the same game with reTHAWed 5.0.5.2 |
| Projects | [thaw-coop](https://github.com/LeftGamer1/thaw-coop) (story co-op, this write-up) |
| QA level | automated (scripted runs of two copies on one PC with PASS/FAIL checks; no two-PC session yet) |
| Last updated | 2026-12-29 |

## Where things stand

The first release, v1.0, is out. The host starts or continues a story, the friend joins from the main
menu or before the host starts, and each picks their own skater in a new story. Goals and scenes start for both, a goal
is won once both have done it, and both change level together. Name labels, chat, teleport, watching the friend, BMX and
saving are in. It works on the plain game and with reTHAWed, and there also in reTHAWed's Tony Hawk's Underground 2 story
(only a few of its chapters were tested). Tested so far only with two copies on one PC.

## Existing work

Searched 2026-12-29 (web and GitHub repository search in English, this repo's directory, issues and PRs): no story
co-op project was found. The reTHAWed Discord was not checked.

- [reTHAWed](https://rethawed.com): a large mod for the PC version. Its site and listings describe online play; no story
  co-op was found described.
- [thug2-coop](https://github.com/LeftGamer1/thug2-coop): the same idea for the previous game, by the same author
  ([write-up](../tony-hawks-underground-2/README.md)). This mod started from its design.

## How the game works (for co-op)

- **Single player is already a network game**, as in THUG2: a local server plus one client (`StartServer`,
  `JoinServer`). In LAN mode a second game can join it (UDP 5150), and the game then syncs positions itself.
- **reTHAWed does not change the exe's code.** `reTHAWed.exe` has the same code as `THAW.exe` 1.01; its logic is in
  `rthw.dll` and its own scripts. One DLL with one set of addresses therefore serves both.
- **`InNetGame` decides what a level holds.** Story objects, pedestrians and goals are left out in a net game.
- **Scripts loaded later replace the game's** symbols of the same name, so a DLL can add its own `.qb` at run time.
- **A won goal of the loaded level lives in its goal object.** `CGoalManager::LevelUnload` writes it to the manager's
  params, which is what a save holds.

## What we changed

The mod is a `dinput8.dll` proxy (C++17, MinGW i686) with its script compiled in. Addresses are in [NOTES.md](NOTES.md).

| Problem | Root cause | Fix | Checked by |
|---|---|---|---|
| The friend was refused by a host in the story | `ok_to_join` lets players in only while the mode is NetLobby ("game in progress") | It answers "lobby" for the co-op host | The friend joins; both sides report two players |
| The host crashed when the friend came in | `server_add_new_players` uses the GameSpy match object without a null check, and a co-op host has none | The null check is added | Same run, no fault |
| The host crashed when co-op was opened during a scene | The level cleanup removes people the scene's scripts still use | Hosting waits for `igc_playing` to clear | Host opened during the first scene |
| The friend had a black screen after the menu's demo movie | The menu reloads after the movie, on top of the join | Joining waits for `is_changing_levels` to clear | Join sent during the movie |
| The friend did not get goals the host had just won | They were still in the goal objects, not in the params that are sent | `LevelUnload` is called before sending, as a save does | The same three goals won on both sides |
| Goals went to whoever was first | Each game wins its own goals | `WinGoal` waits until both players have done the goal | Host, then friend: won on both only after the second |
| The game froze without the focus | `WM_ACTIVATE` clears a flag and the main loop then blocks in `GetMessage` | In a window the flag stays set | CPU time and log while unfocused and minimised |
| The host crashed when two scenes started at once | The scene player has no guard, and both scenes make and destroy the same screen element | A scene waits for the one before it | A lost lesson taken again at once: crashes the old build, not the new one |
| A friend on a BMX had no bike and stood with the arms out | The bike is an object only the rider's game makes, and only one of the two animation packs is in memory | The other game makes a bike too, and both packs are loaded | Pictures from the other screen |
| The friend crashed on a level change | The old textures were freed while the panel still drew them | The friend takes the level down before the host's change message | Level change test, both versions |
| In cutscenes of the THUG2 story the friend's skater was a bald head without a body | A cutscene's player object copies the model of skater 0, which on the friend's side is the host's skater | The local skater's id goes there instead, chained behind reTHAWed's hook on the same call | Pictures of the same scenes before and after |
| The friend stayed in THAW's story when the host played reTHAWed's THUG2 one | The career message holds the state of every story, but not which one is current | The story's id is sent along | Same chapter, goals and points read on both sides |
| The friend crashed when leaving during a chapter's opening scene | `Obj_MoveToNode` uses the node without a null check, and the level was already unloaded | A missing node means no move | Crashed 3 of 3 before, 2 of 2 runs clean after |
| Two copies on one PC hit the "disc error" screen | The file thread's events are named, so the copies wake each other's reads | Test copies make them nameless | No more error 996 in the later runs |

## QA

Scripts (private, not published) start two windowed copies with their own save folders on one PC and drive them through
a command file. They check the log, both skaters' positions from each side, scene state, faults and error windows, and
print PASS or FAIL. Runs of 2026-12-29 cover, on the plain game and on reTHAWed 5.0.5.2: a new story from the menu,
continuing one, a goal for both, changing level, saving, BMX, teleport and chat, leaving, and the host's game being
killed. With reTHAWed they also cover its THUG2 story: joining, cutscenes, a shared goal, the next chapter and the friend's
save. The table is in [NOTES.md](NOTES.md).

Goals were won by a script command, not by playing. Not tested: two PCs, real lag, long sessions, a real gamepad, most
chapters of the THUG2 story (0, 1, 4 and 5 were opened).

## How to play

Both players unpack `thaw-coop.zip` from the [releases](https://github.com/LeftGamer1/thaw-coop/releases) into the game
folder and edit `coop.ini`. The steps and the ports are in the mod's README.

## Known issues

- Both players need the same setup: both with reTHAWed or both without it. Later reTHAWed versions are not guaranteed.
- World objects and traffic are each player's own.
- Goals picked at random (cash, graffiti) may differ between the players.
- In the THUG2 story each player watches or skips the big cutscenes on their own.
- A story scene sometimes stays on a line for good; a skip gets past it.

## Next steps

A session on two PCs and missions played by hand.
