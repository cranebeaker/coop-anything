# Tony Hawk's American Wasteland: working notes

## Game identity

- Tony Hawk's American Wasteland, PC, 1.01 data, no-CD exe. `THAW.exe` 3,600,384 bytes, SHA-256
  `32c15de0a0f88b667128fece494395d69220d7c9ed5c2beba20dbf99e8528a8e`.
- reTHAWed 5.0.5.2. `reTHAWed.exe` SHA-256 `4dcb53ead19ac700acce59a65c4004bbdc53401ae1ca6b091264c40687e7508f`,
  `rthw.dll` SHA-256 `89f3482ebe220408ab98e3416064076af543730687ae15e9f93b6c83f68c53ff`.

## Observed (read from the files)

- The code of `reTHAWed.exe` is byte-identical to `THAW.exe` 1.01; only headers, resources and the GameSpy host names
  differ. All of reTHAWed's logic is in `rthw.dll` (loaded through its `binkw32.dll`) and its own scripts.
- The game imports `DINPUT8.dll`, so a proxy `dinput8.dll` next to the exe is loaded.
- Single player starts a local server and joins it (`StartServer`, `JoinServer`), as in THUG2.
- Scripts are section-based `.qb` in `.pak/.pab` archives. `tools/pak.py` unpacks, `tools/qbdump.py` decompiles,
  `tools/qbc.py` compiles.
- The server's port is 5150 (`SpawnServer` 0x4A6BC0).
- Registering a symbol that exists replaces it: a script loaded later overrides the game's.

## Derived (static analysis, addresses in src/game.h)

- `NodeAr::Init` registers the script functions once (call at 0x5A0C04). We hook that call: reTHAWed's own patches
  should be in place by then.
- Every frame: `UpdateGameFlow`, called at 0x57FBBC.
- `InNetGame` (0x4A48C0) decides whether story objects, pedestrians and goals exist. We answer "no" in co-op at the
  call sites listed in `src/main.cpp`, and to the scripts.
- `handle_join_request` lets a joiner play only while the game mode is NetLobby (0x548225); otherwise it observes.
  `ok_to_join` (0x4A65D0) refuses players outside NetLobby too (reason 3, "game in progress"). Both answer "lobby" for
  the co-op host.
- `server_add_new_players` uses the GameSpy match object (`[0x751DB8]+0x10`) without a null check (0x55110D). We never
  create one, so the mod adds the check.
- WM_ACTIVATE (0x543D51) clears the "window is active" byte 0x8A35D5; the main loop then blocks in `GetMessage`. In a
  window the mod keeps the byte set (`run_in_background`).
- The file thread's events are named (`io_event`, `queue_event`), so two games on one PC wake each other's reads and
  end in the "disc error" screen (error 996). With `multi_instance=1` the mod makes them nameless.
- A won goal of the loaded level stays in its CGoal; `CGoalManager::LevelUnload` (0x5613F0) writes it to the manager's
  params. A save calls it in the middle of a level, and so do we before sending the career.
- `igc_playing` is 1 during a story scene and `is_changing_levels` is 1 during a load. Leaving the level in either
  state breaks the game, so hosting and joining wait for both.

## Unknown

- Goals picked at random (cash, graffiti) may differ between the two players: what happens when only one has the goal.
- Why reTHAWed crashed once in `Nx::Pak::process` when two copies sharing one data folder were started together (a
  guess: both open the same files). Started one after the other they are fine.
- What the zone streaming does when the players are in different zones.

## Test log

2026-12-29, two windows on one PC, level Z_HO (Hollywood), goals won by script command, not by playing.

| Check | Plain THAW | reTHAWed 5.0.5.2 |
| --- | --- | --- |
| Host from a running story, after the scene | works | works |
| Friend joins from the menu, both see each other move | works | works |
| Friend leaves and joins again | not tested | works |
| A goal counts only after both did it | works | works |
| The friend gets the goals the host won before | works | not tested |
| Friend joins during the main menu's demo movie | works after the movie | not tested |
| Runs without the focus and minimised | works | works |
| One side with reTHAWed, the other without | refused | refused |

Not tested: two PCs, playing a real mission through, changing levels together, saving, long sessions.
