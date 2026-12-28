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
- The server's port is the literal at 0x4A6C05 (`push 141Eh`); every game's single-player server takes it too. The mod
  writes `port` from `coop.ini` there.
- A script started by a script dies in the level's cleanup; one started from the program (`CoopSpawn`) does not.
- `change_level` on the host: the friend takes their level down first (`coop_client_prepare_level`), before the engine's
  change message. Done any later, the textures are gone while the panel still draws them.
- The friend's own scripts ask for player 0, which is the host in the friend's game: `GetPlayer` (0x4A0200) answers the
  local skater to script and goal code.
- The skater comes from the profile `custom_story`; after a start from the menu the current one is `custom_classic`.
  The mod switches the profile before the join, so the model on this screen has to be rebuilt (`coop_level_runs`).
- The join request is a single packet: `ReattemptJoinServer` repeats it every 3 seconds until there is an answer.
- Taking a level down in the middle of a scene crashes (its people are gone): the scene is skipped first.
- The scene player (`igc_player_run`) has no guard against a second scene: two `igc_anchor` elements, and a crash at
  0x4094CD when both are taken down. Losing a bike lesson and taking it again at once is enough. `PlayIGCScene` now waits
  for the scene before it. Observed: the build without the wait crashes in that test, the build with it does not.
- `EnqueueMessageToServer` (0x43D0D0) is called by skater sounds with no client left once the host is gone: ignored then.
- `CTriggerComponent::TripTrigger` (0x475070) uses the node under the skater without a null check. Observed once: the
  friend crashed there right after a level change and a teleport. The mod ignores a missing node; the crash was not
  reproduced on purpose.
- The bike is a "special item" object that only the rider's game makes. The friend's game makes its own
  (`coop_friend_bike`) and plays the animation names it is sent. It uses the simple `CatSkater` animation tree: the
  skater's own tree has nodes that read a local skater's physics and crash without them (0x620510).
- The game keeps either `unloadable_anims` (skateboard) or `bmx_anims` in the UnloadableAnim heap. With the wrong one
  the friend stands with the arms out. In co-op both are loaded: 2.9 MB of the heap's 15 MB on PC.
- Gamepads (plain THAW): 0x6B4C60 fills an original-Xbox pad state, port 1 is the first player. XInput is merged there.
- Screen (plain THAW): 0x5340D0 creates the device (called at 0x53525C), 0x5352BB places the window, `SetScreen`
  sets the aspect (0x4ED8B0) and the view angle (0x4EDC90). The scripts know 4:3 with 72 degrees and 16:9 with 88.18:
  both are the same height of view, so any other shape follows from it.

## Unknown

- Goals picked at random (cash, graffiti) may differ between the two players: what happens when only one has the goal.
- Why reTHAWed crashed once in `Nx::Pak::process` when two copies sharing one data folder were started together (a
  guess: both open the same files). Started one after the other they are fine.
- Why the first story scene sometimes stays on a line for good (its voice seems never to finish). Seen a few times while a
  second copy was starting on the same PC; a skip gets past it. Not checked without the mod.
- What the zone streaming does when the players are in different zones for long.

## Test log

2026-12-29, one PC, two windowed copies over 127.0.0.1, driven by scripts that check the log, positions, scene state,
faults and error windows. Goals were won by a script command, not by playing. Skips were sent as commands too.

| Test | Plain THAW 1.01 | reTHAWed 5.0.5.2 |
|---|---|---|
| Main menu: friend connects, host starts a new story, each picks a skater | PASS | PASS |
| Main menu: host continues a story | PASS | PASS |
| Goal starts for both, counts when both are done | PASS | PASS |
| Level change together; teleports and riding right after it | PASS | PASS |
| Save in co-op, own story back afterwards | PASS | PASS |
| BMX: both ride; the rider, the bike and the poses are right on the other screen (pictures) | PASS | PASS |
| Teleport, watching, chat | PASS | PASS |
| Host's game killed: the friend goes on | PASS | PASS |
| Friend or host leaves | PASS | PASS |
| Both see the right skater looks | PASS | PASS |
| Goal scene right after a fall | PASS | PASS |
| Two scenes at once | PASS | PASS |
| Borderless and windowed mode | PASS (earlier build) | not used there |

Not tested: two PCs, real lag, long sessions, missions played by hand from start to end, exclusive full screen, a real
gamepad (only injected input), player collision, a refused join, the pause menu.
