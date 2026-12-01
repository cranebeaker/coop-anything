# James Bond 007: Everything or Nothing (2004)

| | |
|---|---|
| Engine | EA in-house (EAGL era). Frontend screens are chunked `.fng` packages, and string and message ids use EA's `h = h*33 + c` hash. On PC it runs through the [007eon-recomp](https://github.com/hk21x/007eon-recomp) static recompilation (MIT) of the Xbox build. |
| Versions tested | Xbox NTSC-U disc content in a 007eon-recomp build from 2026-11-05 (`EoN.exe`, `EoN.dll`, D3D12), on Windows 11. Hashes are in [NOTES.md](NOTES.md). Newer recomp releases (v1.3.2 at the time of writing) are untested. |
| Projects | Bond Co-op, version 2.12.0, network protocol 27. Closed source for now; this write-up is its public record. |
| QA level | automated |
| Last updated | 2026-12-01 |

## Where things stand

The game's existing split-screen co-op has been turned into native online co-op over a direct connection.
Players connect from the Online menu the game shipped unfinished and unreachable (`fe_online.fng`), which the
mod restores and rebuilds as the co-op lobby. In a mission each PC drops the split: the split view and the
two-player HUD layout are gone, and each player gets their own full screen and their own full-size HUD.

Two people on two PCs can play the game's own two-player **Cooperative** missions (the Multiplayer menu)
together over a network, and that part works well. One online session played all of chapter 1 with no
out-of-step moment and no crash. The mod uses deterministic input lockstep: both PCs run the whole game, and
only controller input crosses the network each frame. Players connect from an in-game lobby rebuilt from the
game's own cut "Online" screens. A two-copy harness also drives the real game through the lobby and into
missions.

**Co-op Campaign** (the story missions with two players) is unfinished. Only the first few on-foot missions
have been tested. Driving missions are skipped, and work on them is under way.

## Existing work

Nothing else found. There was no earlier co-op project for this game in this hub's directory, on GitHub, or in
the recompilation's own repository (searched 2026-11-08, rechecked 2026-12-01).

The game shipped with split-screen Cooperative, Arena, Co-op Race and Co-op Scramble. Only the **PS2** release
had online play: EA's servers at `ps2bond04.ea.com:11600`, a DirtySock lobby (a reused Tiger Woods/PGA Tour
lobby) and `BondNet` gameplay netcode inside `ACTION.ELF`. Those servers closed in January 2006. The Xbox disc,
which is what the PC recomp reads, has only the unfinished LAN screens and strings. It has no network code.

## How the game works (for co-op)

- **Host program.** 007eon-recomp turns the Xbox `default.xbe` into a native Windows program. It reads the
  player's own disc content from `assets/`. The driving levels are a second program (`EoNDriving.exe`), and the
  game switches between the two through `XLaunchNewImage`. The mod is a `version.dll` proxy beside `EoN.exe`:
  `EoN.exe` imports three `VERSION.dll` functions, and the proxy forwards all 17 to System32.
- **PS2 BondNet was pad lockstep.** Both consoles sent controller data after a seed and build-version sync
  (`NetGame_GetOpponentControllerInput`, `SIM_RunFrame`). "Cookies" forced pause and frontend to match on both
  sides (`COOKIE_SYNC_UNPAUSE` / `UNFE` / `QUIT`). A starvation timer ended a stalled session. Nothing on the
  disc sends a Bond's pose or a camera. The PC mod follows the same model.
- **Determinism on the recomp.** With identical input and an identical clock, the recompiled game is
  deterministic frame to frame. Achieving that took three changes:
  - A shared clock: the game thread reads a clock that moves exactly one frame per lockstep frame, served from
    the kernel exports `KeQueryPerformanceCounter` and `KeQueryInterruptTime`.
  - The game thread is the only one that advances the lockstep. The runtime's own port-polling thread also
    reads pad 0, and counting those reads desynced input at frame 5100.
  - Both PCs run the same game code. The cut online mode's "peer" flag swaps players 1 and 2 in about a dozen
    places, so it is never set.
- **Follow-camera carry-over.** The follow camera stores motion that no packet shares: its turn speed (`+0xCC`),
  its height speed (`+0xC8`), and its swing back behind Bond (`+0xB8`..`+0xC4`). The game also ignores the
  sticks for the first two seconds of a mission. Leftover values from the menus were enough to split the two
  PCs before anyone moved. The mod clears those fields on both PCs at the mission count-in.
- **Frontend.** Menu screens are `.fng` packages parsed in memory, and an unedited package re-serialises byte for
  byte. The mod rewrites packages on load:
  - `frontend_spmp.fng`: the hidden `Online` row comes back.
  - `fe_online.fng`: the cut LAN lobby becomes the co-op lobby.
  - `mp_selectgameplay.fng`: a Co-op Campaign row is added, copied from the Arena row.
- **From split screen to one screen per PC.** Two-player levels draw two views through the view layout
  (`sub_000F6320`), and the HUD manager keeps one rectangle per player at `+0xA8`. Each rectangle is 16
  bytes: x and y offset, width and height around the 640x480 centre. The split values are
  `-160,0,320,480` and `160,0,320,480`. Every frame, before drawing, the mod:
  - draws this PC's player full screen;
  - gives that player's HUD the whole screen (`0,0,640,480`);
  - moves the other player's HUD out of view.

  The other player's view is still drawn first, full screen and hidden under this PC's own. Both PCs then
  run the same drawing work, which matters because some animation advances while drawing. Skipping it
  split the lockstep.
- **Story missions with two players.** The story mode is mode 0 at `0x2FC9BC`, with a player count at
  `0x2FCA28`. Both are USA addresses in `EoN.dll`. A level load creates one camera and one player per count
  through the current mode's factory. Story rules give everyone the same start point, so the mod places
  player 2 next to player 1 and copies player 1's equipment record. Enemies already loop over the player
  manager's count. Story scripts mostly address player 0, so doorway lines and cutscene triggers wait until both
  Bonds are near them.
- **Saves.** Each copy reads saves from its own `hdd` folder. On connect, the joining PC copies the host's save
  partition into a separate co-op save folder, and both games restart from it. Co-op Campaign saves go to their
  own save name ("Co-op games"), so story saves are never touched.

## What we changed

| Problem | Cause | Fix | Test |
|---|---|---|---|
| No network play at all | Never implemented on Xbox/PC | Input lockstep over UDP: every packet carries 8 frames of input, input delay adapts between 1 and 8 frames from measured round-trip time and jitter, and a reliable control channel carries everything else | `test_lock`, `test_link`, `tools/test_link.py` |
| The same input still drifted apart | Each PC moved the game by its own real frame time | Shared lockstep clock through the recomp's kernel time exports | `test_flight`, sync log compare |
| Input desynced at frame 5100 | The runtime's port thread also read pad 0 | Only the game thread advances the lockstep | `test_pad` |
| Each online player saw half a screen and both HUDs | The co-op levels are built for split screen | This PC's player gets the full screen and a full-size HUD, and the other HUD is moved off screen; the other view is drawn hidden so both PCs do the same work | `test_view` |
| Connecting needed an overlay | The mod drew its own UI | The game's cut LAN lobby (`fe_online.fng`) rebuilt as the co-op lobby: Host, LAN find, Join Address | `test_fng` against the real menu files |
| The joining player could steer mission select | Both pads reached the menus | Only the host's pad drives the menus; the friend's pad still works on profile and character screens and in the mission | `test_ctrl`, `test_flow` |
| The two PCs played from different saves | Each copy reads its own `hdd` folder | Host save copied to a co-op save folder, then a linked restart from frame 0 | `test_save`, `test_save_cycle` |
| Player 1's camera split at mission load | Follow-camera motion left over from the menus | Turn, height and swing fields cleared at the count-in | `test_sync` |
| Pause or menus split between PCs | Nothing forced the two screens to match | Per-frame screen cookies judged on the frame each PC played; host is truth; a split gets "soft sync" and drops after 180 frames | `test_sync`, `test_flow` |
| A stalled friend froze the window | The game cannot run a frame without the other player's input | Extra wait time before dropping, the window keeps answering Windows, and a banner shows the seconds left | `test_link` |
| Two copies on one PC joined through Radmin | LAN find ranked Radmin first | Closest path that answers wins (this PC, then home network, then Radmin) | `test_link.py` find |
| Play over the internet needed a VPN | No relay | STUN finds the public address; UDP hole punch from both sides (works when the router keeps one port per socket) | `test_link.py` punch |
| Story missions are single-player | Story mode spawns one player | Co-op Campaign row; two players in story levels with both Bonds gating scripts; only the host's A/Start skips movies | `test_story`, `test_roster` |
| The copyright screen held for 6 s even with Skip Intro | `legal_screen.fng` runs its own 6000 ms script | That one script's time shortened to one frame | `test_intro` |

## QA

- `tools\build.bat --no-install` builds the add-on and runs every offline check:
  - 22 C++ test programs: the menu editor against the real menu files, lockstep, pads, the clock, the save copy,
    session flow, the sync log, the load gate, the story and roster tables, and the export forwarding.
  - A loopback link test of host, join, find, punch and dropped connections.
  - 27 Python unit tests.
- `python -I tools\game_lobby_test.py` starts two real game copies on one PC, drives them with an in-game test
  controller through the lobby, and prints `RESULT: PASS` / `FAIL`. `tools\campaign_run.py` does the same into a
  Co-op Campaign mission and takes screenshots.
- Every session writes a sync log and an in-step check every 30 frames. The check is an FNV-1a hash of both
  Bonds' position, facing, health, flags, action, vehicle physics and follow cameras. `tools\sync_compare.py`
  compares the host's and friend's logs.
- Last suite run: 2026-12-01, all passing. Last recorded two-copy mission run: 280 of 280 checks in step
  (2026-11-08).
- Played online, reported by the owner: all of the Cooperative mode's chapter 1 in one session, with no
  out-of-step moment and no crash. Co-op Campaign: only its first few on-foot missions have been played.

## How to play

The mod is not publicly released yet. Once it is, both players need their own copy of the game running on
007eon-recomp, with the add-on's `version.dll` next to `EoN.exe`. To connect:

1. One player picks `Online` → `LAN Game as Host`.
2. The other picks `Online` → `LAN Game as Peer`, which finds the host on the local network or a Radmin VPN
   network without typing anything. `Join Address` takes a typed address for play over the internet.
3. The host then picks `Multiplayer` → `Cooperative` or `Co-op Campaign`.

Default port: UDP 27015.

## Known issues

- Players behind strict home routers (a different public port per destination) cannot hole-punch. They need a
  VPN such as Radmin until a relay exists.
- Co-op Campaign is unfinished. Only its first few on-foot missions have been tested, so later story
  missions may split or break, and it skips the driving missions.
- Cooperative chapters after chapter 1 have not been played through online yet.
- Co-op Race and Co-op Scramble use the same link but have not been played over it.
- Both PCs must run the same add-on build. An older build is refused at connect.

## Next steps

- Play the rest of the Cooperative chapters online.
- Test Co-op Campaign past its first few on-foot missions.
- Driving missions in Co-op Campaign. The session already survives the switch to `EoNDriving.exe` (a hand-off
  file written next to the port's `launch.bin`). Driving lockstep is being built. The test runs from
  2026-11-27 and 2026-11-28 froze and then split in the driving program.
- Play Co-op Race and Co-op Scramble over the link.
- A relay for routers that cannot be hole-punched.
- Check newer 007eon-recomp releases. The USA guest addresses above come from the 2026-11-05 build.
