# Tony Hawk's American Wasteland (2005)

| | |
|---|---|
| Engine | Neversoft engine (the THUG2 lineage), QB (QScript) bytecode scripts in `.pak` / `.pab` archives |
| Versions tested | PC 1.01, no-CD `THAW.exe` SHA-256 `32c15de0a0f88b667128fece494395d69220d7c9ed5c2beba20dbf99e8528a8e`; the same game with reTHAWed 5.0.5.2 |
| Projects | [thaw-coop](https://github.com/LeftGamer1/thaw-coop) (story co-op, this write-up; the source is not uploaded there yet) |
| QA level | none (scripted runs of two copies on one PC, results read by hand; nobody has played it yet) |
| Last updated | 2026-12-29 |

## Where things stand

Not playable for others yet: there is no release and the source is not published. A working prototype runs on two
copies of the game on one PC. The host opens their own story, the friend joins from the main menu, both see each other
skate in the first level, and a goal is won once both have done it. It works on the plain game and with reTHAWed.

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
| Two copies on one PC hit the "disc error" screen | The file thread's events are named, so the copies wake each other's reads | Test copies make them nameless | No more error 996 in the later runs |

## QA

Scripts (private, not published) start two windowed copies with their own save folders on one PC, drive them through a
command file and print the log lines and both skaters' positions from each side. The results were read by hand: there are
no PASS/FAIL asserts, so this is not claimed as `automated`.

Last runs, 2026-12-29, on the plain game and on reTHAWed 5.0.5.2, in the Hollywood level: host, join, positions agree
within network delay, one goal needs both players. The goal was won by a script command, not by playing it. A friend with
plain THAW is refused by a reTHAWed host with a message.

## How to play

There is no release yet. Watch [thaw-coop](https://github.com/LeftGamer1/thaw-coop).

## Known issues

- Both players need the same setup: both with reTHAWed or both without it. Later reTHAWed versions are not guaranteed.
- The friend should not save during co-op: the host's progress may end up in their save.
- Cutscenes, taking a goal from an NPC, chat, teleport and name labels are not shared or present yet.

## Next steps

A session on two PCs, a real mission played through, changing levels together, and a safe save for the friend.
