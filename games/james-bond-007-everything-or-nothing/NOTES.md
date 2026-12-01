# James Bond 007: Everything or Nothing — co-op notes

Working notes for Bond Co-op. Kept in the order the playbook asks for: what was
observed, what was derived from it, what is still a guess, what is unknown.

## Phase 0: identity (recorded 2026-11-08)

| | |
|---|---|
| Game | James Bond 007: Everything or Nothing (EA, 2004), Xbox NTSC-U disc content |
| Host program | `007eon-recomp` static recompilation, run on Windows 11 build 26300 |
| `EoN.exe` | SHA-256 `1BC50E8DAEE4171097D7A65DBA1494E5477E789512D078977C5A481A16E23FE4` |
| `EoN.dll` | SHA-256 `44C191C3C83CFBEE7A8D7C31B1AB7D0240A72490CEB8117CCAD3967484C074F4` |
| `EoNDriving.exe` | SHA-256 `76C8823F95A579498E5B8A486AE76A4445C6EB8C56FB1F7E6EF7F6051BC47C0A` |
| `EoNDriving.dll` | SHA-256 `7A046A3358C78D3E2C7CA3C3D311A3EC10997EF2E8F0DC39899F268C2F4B87BE` |
| `package.stamp` | `ab310073269abe856d7b07c1b44bc6e99ab13e9ad69040138e8ef6e698f2abdf` (recomp build of 2026-11-05) |
| Renderer / settings | `settings.toml`, D3D12, windowed 1280x720, `skip_intro = true` |
| Companion program | `EoNDriving.exe` / `.dll` for the driving levels |
| Store | none; the recompilation reads the owner's own disc content from `assets/` |

The owner's real install is never touched. Two isolated copies (`test-play`,
`test-play2`) are what every test runs against, and the test harness only ever stops a
process whose image path is inside one of those two folders.

Private paths, logs and dumps stay in `local/`.

## Observed

- The frontend's `.fng` packages start `FEn\xe7` then a `PkHd` chunk; objects are
  addressed by 32-bit guid. An unedited package re-serialises byte for byte through the
  mod's parser (checked against the real files on the owner's disc).
- `frontend_spmp.fng` contains a row the PC recompilation repurposed into `Quit Game`.
  Its accept response still carries the port's own quit message id `0x0E0E0003`.
- `fe_online.fng` is the shipped, unreachable online lobby. Its four rows are
  `Load Lobby` (`0x3BE93`), `LAN Game as Host` (`0x3BE90`), `LAN Game as Peer`
  (`0x3D056`) and `Advertise Type` (`0x3D077`), with a value field `0x3D30E` beside the
  last one. English text exists for all four; the other four shipped languages do not
  have it.
- The game's code still reacts to those four buttons. All it does is set an "online"
  flag, and for the peer an additional "I am the peer" flag.
- With the peer flag set, roughly a dozen sites swap player 1 and player 2 (controller,
  profile, player record). Nothing ever sent anything over a network.
- `EoN.exe` imports `VERSION.dll` by name (`GetFileVersionInfoA`, `GetFileVersionInfoSizeA`,
  `VerQueryValueA`). System32 `version.dll` (x64) exports 17 functions at ordinals 1–17;
  `VerLanguageNameA`/`W` forward to `KERNEL32`. The add-on proxy exports the same 17 names
  and ordinals as `jmp [g_*]` thunks filled from System32 with `GetProcAddress`. Checked
  2026-11-11 with `tools/check_version_exports.py`.
- The owner's PS2 disc (`007 - Everything or Nothing (USA).iso`, 3489366016 bytes, volume `BOND3`, `SYSTEM.CNF` `BOOT2=cdrom0:\SLUS_207.51;1` / `VER=1.00`)
  matches redump SLUS-20751. Online lived only on this disc, not on the Xbox xiso the PC
  port reads. The stack is Sony NETGUI (`INET.IRX`, `SMAP.IRX`, PPP/PPPoE) plus EA
  `ONLINEFE/ONLINE.ELF` (DirtySock `DRTYSCKF.IRX`, DNAS `DNAS280.IMG`, VOIP `VOIPF.IRX`)
  talking to `ps2bond04.ea.com:11600`. That ELF is a reused Tiger Woods / PGA Tour lobby
  (golf messages, `GOLFVOIP`, tournament/stroke lists). Gameplay net is `BondNet` inside
  `ACTION.ELF`: peer discovery, a seed+build-version sync packet, then both consoles send
  controller data (`NetGame_GetOpponentControllerInput`, `SIM_RunFrame`). Cookies sync
  pause, frontend and quit (`COOKIE_SYNC_UNPAUSE` / `UNFE` / `QUIT`). A starvation timer
  drops the session. LAN used `NetGame_Advertise` / `LookForAdvertisementWithTimeout`,
  which is the leftover "Advertise Type" / "LAN Game as Host|Peer" text on the Xbox disc.
  EA's servers shut in January 2006. The Xbox xiso has `fe_online.fng` and those LAN
  strings, and no BondNet, DirtySock, DNAS or `ps2bond04`. The PC port links no
  XNet/XOnline. The PS2 `ONLINE.ELF` cannot run on the recomp.
- The frontend redraws a string while its screen is open: the host's help line updated
  from "Listening..." to the address in place during a run, with no screen change.
- A and B on this pad are pressure-sensitive bytes (analog slots 0 and 1), not bits in
  the button word.
- `MPS23_WAITING` ("Waiting for other players.") exists in all five shipped languages.
- "Disconnect from online." survives in the string table with no button left to show it.
- Co-op Race ("Cooperate against the clock") and Co-op Scramble ("Compete for the best
  score") are present and unhidden in the Multiplayer menu.
- A two-copy run on 2026-11-08 connected over a Radmin VPN address with nothing typed,
  copied the host's save, restarted both copies in step, and recorded 280 of 280
  in-step checks through a mission.

## Derived

- Because only input crosses the link, both copies must execute identical code. The cut
  online mode's peer flag therefore cannot be used: it is the one thing that would make
  the two copies differ. The screens, text and sounds are safe to reuse; the messages
  are not.
- The leftover "advertise type" value field sits horizontally where the first row's
  words are. Writing the host address into it is what put "none yet" on top of
  "Join Address" (seen in a screenshot from the owner on 2026-11-08). Moving the field
  off screen and showing the address in the row's help line avoids the collision.

## Guesses (not acted on)

- The "online" flag on its own, set identically on both copies, might be harmless and is
  checked in about 30 places. One of them skips the "two controllers needed" check. The
  rest are unread. Most of that code probably expects network data that never arrives.

## Unknown

- Whether Co-op Race and Co-op Scramble behave over the link.
- Whether the game's own "controller unplugged" pause can be made to resume without the
  controller actually returning, which decides whether it can carry the
  "connection lost" message.
- Whether two players behind separate home routers can reach each other without a VPN.

## Decisions the owner has made

- **2026-11-08: the mod keeps its own networking.** Melty now steers new multiplayer
  mashups onto Melty Net (rooms on Melty's servers, each player sending their character's
  snapshot and drawing the others as puppets). That model cannot express this mod: both
  PCs run the whole game in lockstep and exchange only controller input, and there are no
  puppets to draw. Asked, the owner chose to keep the build as it is. The release carries
  the older style of multiplayer wiring, which Melty accepts: it reads the host's address
  out of the mod's log, and now also tells the mod to host or join at launch, so a friend
  pressing Join lands in the session with nothing typed.
- **2026-11-08: the typed-address row is finished.** The owner reviewed it in a test run
  and asked for no further changes to it.
- **2026-11-08: no address is kept on a player's PC (1.6.0).** The owner asked that nothing
  about their address be in the build or saved anywhere. The package never held one (only
  `127.0.0.1` and the `26.12.34.56` in the on-screen help). What did persist was removed:
  `coop.ini` no longer stores `ip` or `last_host` and clears what an earlier build wrote the
  first time it starts; `sync.log` records the port and not the address; the connection log
  describes the other PC by port rather than address; and `melty.log` starts over each time
  the game does, except on a restart-to-get-in-step, which keeps the session readable.
  One line survives by necessity: `eon-coop: lobby open at <this PC's address>`, which is
  what Melty's `multiplayer.connect.address` reads on the host's own PC to hand a friend the
  way in. Removing it would cost one-click joining. Two addresses the player sees but which
  are never written down: the lobby's "Listening..." status and "Last host:", the latter now
  remembered only for as long as the game is running.

## Session log

### 2026-11-08 — lobby moved into the game's own screens
Main menu `Online` row restored; `fe_online.fng` rewired to host, find, type an address
and disconnect. Status shown in the game's help line. Two flaws found in the first
in-game run and fixed: a help line that ran off the panel, and the leftover value field
writing a stray "1" over two rows.

### 2026-11-08 — stale build found
The owner reported the last host's address drawing on top of the `Join Address` row. The
two running copies were on a build from 10:54; the fix had been compiled at 13:51 but
never reached them, because the mod's DLL cannot be replaced while the game holds it
open. Both the symptom and the fix are real; the running copies were simply behind.
Lesson recorded in `playbook/lessons.md` candidate list: a test copy must refuse to start,
or shout, when its mod build is older than the one on disk.

### 2026-11-09 — post-mission session flow (1.9.8)
Lockstep already leaves a mission together (results, save, chapter select on the same
frame; seen 2026-11-09 03:40). What was missing was a named event so both logs can say
whether that happened in step, and a clean reset of the per-mission split marker and
any correction under way.

Observed in the code, not yet in a live pair:
- `end_of_mission_scoring*.fng` during a mission is complete; a front-end screen
  (`frontend_*`, `boot_frontend`, `fe_online`, chapter select, character select) during
  a mission is left; `boot_coop_ingame*` from the menus or after a mission is start.
- `mp_waiting` and `mp_profile_saveyn` are not leaves: the load wait and the post-mission
  Y/N must not look like a quit.
- Chapter select after complete is not an event. The host picking the next chapter keeps
  the UDP socket and the lockstep ring; the next `boot_coop_ingame` is a fresh start and
  the existing load gate holds the pair until both are in.

Derived: nothing here moves a game to a screen on a packet. A teleport would arrive on
a different frame on each PC. "Clear input buffers" is the sync log's split marker and
recovery, not the frame ring.

Still unknown until a two-PC run after a real mission: whether both copies load the
scoring screen on the same lockstep frame, and whether a quit from the pause menu always
lands on a front-end package the detector knows.

### 2026-11-09 — live networks, closest path (1.9.9)
A two-copy run on one PC (debug log from the owner) found the host on this PC first,
then preferred the Radmin path and joined that address. The friend's hello therefore
arrived on the same 26.x address a remote friend would use, and the log called both
the same. Find also probed link-local, and help text still mentioned a made-up example
address. coop.ini was already writing addresses empty; the bug was ranking, not a
saved file.

Derived: a reply from this PC's own unicast (loopback, house, or this PC's own Radmin)
is two copies on this machine. Rank that as this PC, then home, then Radmin. A winner
on this PC joins 127.0.0.1. Find only broadcasts on adapters that are up, and skips
link-local. The host still prints one `lobby open at` line for a remote friend
(Radmin if it is up, else home). The debug log lists every live adapter and names the
path the friend actually arrived on.

### 2026-11-10 — player 1's camera is already wrong on the host at mission load
Host and friend sync logs from the same sessions, compared at the mission's first traced
frames (the "after the load's count-in" trace), with the shared pad identical on both PCs
and this PC's mouse at (0, 0):

| session | host P1 camera, first frame | then | friend P1 camera |
|---|---|---|---|
| 18:37 | yaw 89.948 pitch 10.000 | steady | steady |
| 20:24 | yaw 90.832 pitch 10.000 | slow drift | steady |
| 19:22 | yaw -95.686 pitch 10.000 | yaw jumps every frame | steady |
| 20:34 | yaw 147.296 pitch 10.000 | yaw jumps, pitch falls past -10 | steady |
| 21:16 | yaw -179.820 pitch 10.000 | yaw jumps, pitch eases 10 → 79.8 | yaw 90.000 pitch 10.000, still |

Player 2's camera reads exactly 90.000 / follow 0.000 on both PCs in every one of these,
including the broken ones. So the mission spawns both cameras at 90 and the friend keeps
that; on the host, player 1's camera alone is already elsewhere on the first frame it
exists, and then its heading is a different value every frame while its height eases
smoothly to the clamp (79.8 ≈ the port's 70 limit plus its correction).

Not the mouse: the trace records (0, 0) throughout. Not the PC port's mouse camera: both
PCs logged "PC port mouse play: … 0 the port's (0 of them in step)" for the whole session,
so the overrides held and the game's own camera code ran on both.

Derived: the recovery work in 2.4.0–2.4.2 (snap caps, pole guards, delayed look copying)
treats what happens after this. The split itself is player 1's follow camera being set up
wrong on the host at mission load, before any input, and only in some sessions — a smooth
heading on the host at 18:37 and 20:24, random at 19:22, 20:34 and 21:16.

Checked further the same evening: on **both** PCs it is player 1's camera that is live and
player 2's that sits at 90.000 / follow 0.000 and never moves, even while the friend's
right stick is held off centre for 115 straight frames. So the two PCs are not each
driving their own player's camera; both drive player 1's, and player 2's camera object is
simply unused. Host and friend player 1 cameras are therefore the right pair to compare,
and both of them end up pinned at the follow camera's 70 degree height limit — the friend
about 18 frames after the host, in a single frame, which is the mod's own camera recovery
copying the host's ruined pose across. Bond then walks off that camera and the position
recovery teleports player 2 further each check.

Derived: the follow camera carries motion that no packet shares — the orbit's turn speed
(+0xCC) and height speed (+0xC8), which ease on after the stick is let go, and the swing
back behind Bond (+0xB8 angle left, +0xBC the recentre button's, +0xC0 timer, +0xC4 flag).
The game's own camera update ignores the sticks for about two seconds from a mission's
start (its own rule, state 0x3BD within 2 s of the mode's +0x1B0), which the trace confirms:
"P1 sticks not read" on every frame of the 120 frame window. So whatever each PC holds in
those fields at the count-in runs that PC's camera unopposed, and the two PCs hold
different things.

### 2026-11-10 — mission count-in settles the follow cameras (2.5.0)
`sync_camera_settle` clears both follow cameras' turn speed, height speed and swing fields
at the mission count-in, from the same place the trace is armed in `version_proxy.cpp`:
both PCs reach it on the same lockstep frame, so both start a mission from the same still
camera. Where the camera points is left exactly as the mission spawned it; only the motion
it carries is zeroed. TRACE lines now also print each follow camera's two speeds and its
swing, so the next pair of logs shows the fields directly instead of their effect.

Protocol 22: a copy that does not clear them would run its camera away from one that does,
so both PCs must be on 2.5.0.

### 2026-11-11 — live recovery held (2.5.1)
The 21:16 session's teleporting was the friend's recovery applying, not the
camera split itself. 2.5.1 keeps the count-in camera settle and still writes
every RECOVERY / CAMERA filter line, but `liveRecoverApply` is 0: the friend's
PC does not lerp, snap or turn anyone. Protocol 23, so a 2.5.0 copy will not
connect. The next two-PC play shows whether the camera settle is enough, and
if not, what parts first, without throwing the friend around.

Still unknown: where the unequal speeds come from in the first place (they are leftovers
from before the mission, and only some sessions had them bad — 18:37 and 20:24 started
clean, 19:22, 20:34 and 21:16 did not). Clearing them at the count-in makes that moot for
play, but the next logs' new "spin" figures will say what was in them.

### 2026-11-11 — PS2 online disc scanned
The PS2 USA ISO is SLUS-20751. Online is EA DirtySock (`ps2bond04.ea.com:11600`) plus
BondNet in `ACTION.ELF` (both consoles send pads after a seed/version sync). Not
GameSpy. The Xbox xiso the PC port uses has the LAN Host/Peer screens and no BondNet.
The PS2 `ONLINE.ELF` cannot be dropped into the recomp. The add-on already uses the
same session idea on those leftover LAN screens.

### 2026-11-11 — BondNet in-step extras vs ours
ACTION.ELF BondNet is still pad lockstep (`SIM_RunFrame` / `SIM_UpdateClient`,
seed+build sync packet, controller disconnect at `CurSeq`). The extras that
kept two PS2s in step are a clean shared start, forced pause/menu match, and
stall-then-drop. INIT/SYNC/FINAL cookies: "calculated balance from %d (ours) /
%d (peer) as %d", then "Received FINAL, resetting buffers". Pause/quit/frontend
are `COOKIE_SYNC_QUIT` / `COOKIE_SYNC_UNPAUSE` (`FORCED UnPause`) /
`COOKIE_SYNC_UNFE` (`FORCED UnFrontEnd`) at SimSeq. Starvation: extra timeout
grace, then "Online Error:Desync" and disconnect. GameSpot 2004: hitchy
frame-rate on a hiccup, then a few seconds waiting to reconnect. No Bond-pose
or camera packet on the disc. Our analogues: host save copy, linked restart,
protocol refuse, load gate, adaptive delay 1–4, jitter 2–3, camera settle at
count-in. 2.5.1 `liveRecoverApply` 0 matches BondNet leaving poses alone.
Leftover follow-camera at mission start is PC-port menu leftover plus mouse
look (`001D1C70`); two DualShocks on vsync-locked 59.94 Hz never carried that
in. Keep pad lockstep. Do not load `ONLINE.ELF`. Next proof is both PCs on
2.5.1 in a mission.

### 2026-11-11 — BondNet extras shipped (2.6.0)
Protocol 24. Three extras on the same pad lockstep, matching BondNet's
in-step helpers: extra timeout grace (`starveAllow` 2 waits of 2 s after
`lockWaitMs`, then drop), per-frame pause/play/frontend cookies with a
one-shot Start on the friend when pause disagrees (host cookie is truth;
frontend vs mission for 90 frames ends the session), and a count-in
`net_link_lock_final` that clears the remote pad ring and restarts input
delay from the frame-count gap. Host save is still the shared seed. Live
recovery still held. Mixed 2.5.1 / 2.6.0 refuse. Both PCs must be on 2.6.0.

### 2026-11-12 to 2026-11-16 — screen cookies on the played frame, the camera in the hash (2.7.0 to 2.11.0)
Protocol 25 (2.7.0). 2.6.0 keyed each frame's pause/play/frontend cookie to the pad being *sent*, which is
the frame plus that PC's own input delay. Each PC picks its own delay, so around every pause the two
cookies for one frame were seen up to three frames apart. The friend then got a Start it should not have
had. Now the cookie is judged on the frame each PC *played*. It is sent only when the screen changes, and
again every 60 played frames.

A screen split first gets "soft sync": both PCs send neutral pads under a banner while the slower game
catches up. The session drops only after 180 judged frames. Every mission count-in is now a GO barrier:
each PC clears its buffers, sends GO, and plays nothing until the other's GO arrives.

Protocol 26 (2.11.0). The state hash covers each follow camera's drawn place (x y z) as well as its turn
and pitch. A camera pushed on one PC alone is then a split before anyone walks (seen on link 84199F6F at
frame 33875). Facing corrections are written to every copy the game keeps: `+0x64`, `+0xF4`, `+0x1F4`,
`+0x7B4`, the matrix rows, `+0x1180`, `+0x12B0`, and the heading the update turns from (`+0x10B4` /
`+0x10B8`).

Input delay is raised only when a pad was late in the network, not when the other PC was behind.

### 2026-11-17 — co-op character roster
Observed: the co-op character carousel is filled from an unlock table at `[0x31DE74]`, keyed by mode and
unlock points. Co-op mode carries Suggs, Lotus, Regina and Feng, plus Mya, Serena and Miss Nagai behind
points. A mission must only ever be asked to load a character it actually carries. Details are in
`coop_roster.h` of the mod.

### 2026-11-17 to 2026-11-18 — Co-op Campaign (story missions)
Traced from the recomp's generated code (USA `EoN.dll` guest addresses).

Observed:
- The session block is at `0x2FC8E0`, with 4 slots of 0x34 bytes. The mode is at `0x2FC9BC` (0 story,
  2 co-op, 3 Arena). The player count is at `0x2FCA28`.
- A level load (`sub_000203B0`) makes one camera and one player per count through the mode's factory
  (`sub_0015B5C0`). The story factory gives every player Bond's body.
- Story rules (`vt+0x20`) return one start point for everyone. Co-op rules use per-player starts of type 4.
- Enemies loop over the player manager's own count, so a second story player is seen by AI. 11 sites read
  player 0 only.
- Story scripts (`EnvControlPlayerInput`, player number default 0) reach player 0 unless written otherwise.
- The unlimited P99 and MP5K ammo on Ground Zero is the level's own weapon data (bit `0x800`), not a co-op
  bug.

First two-window play (2026-11-18): the menu row, Mission Select, two Bonds 112 units apart, and player 2
with player 1's equipment all worked. The pair split at frame 8028, when player 1's follow camera moved on
the friend only. The cause was draw order: the host drew player 2's view and then player 1's, while the
friend drew them the other way round. Some animation advances while drawing (`sub_000EAC30`), so draw order
changed simulation.

Fix: both PCs draw in the natural order. The other player's view still runs, but its full-screen
`SetViewport` is made 1x1. The multiplayer chase-camera constants (`[0x31BC30]`, `[0x31BC08]`) are used in a
two-player story level.

Protocol 27 (2.12.0):
- Campaign saves use their own save name ("Co-op games"), so XAPI gives them their own folder and the
  player's story saves are untouched.
- Doorway lines and cutscene triggers wait for both Bonds (within 350 units).
- Only the host's A or Start skips a story movie.
- Mission openings show player 1's scripted camera and move player 2 with player 1's scripted start.

### 2026-11-24 to 2026-11-28 — driving missions (in progress)
Driving levels run in a second program, `EoNDriving.exe`. The game's `XLaunchNewImage` ends the process. The
recomp writes `hdd<N>\launch.bin` and starts the other program with `--relaunched --handover=<old pid>`, so
everything the add-on holds in memory is lost at the switch.

- **Milestone 0:** the add-on in `EoNDriving.exe` only watched, and logged the scheduler tick (`0x3165E0`) and
  game state.
- **Milestone 1:** each PC writes a hand-off file beside `launch.bin`, with its side of the link, the link id
  and the campaign state, but no address. The new program takes the file only when the pid and a token from
  the environment match, and deletes it as it reads it.
- **Milestones 2 and 3:** driving lockstep. Active play is state `+0x5F0 == 1` and mode `0x3165D0 == 1`. The
  control map is at `0x320E08` (0 car, 1 tank, 2 rail tank, 3 heli). Driver and gunner seats are merged from
  the two pads on the shared tick.
- Status: the test runs from 2026-11-27 and 2026-11-28 froze and then split in the driving program. Co-op
  Campaign keeps driving missions closed in the meantime.

### 2026-12-01 — offline suite
`tools\build.bat --no-install` passed: all 22 C++ test programs, the loopback link tests (host, join, find,
punch, drops) and 27 Python unit tests.
### 2026-12-01 — owner's play report
Observed by the owner, playing online:
- **Cooperative (Multiplayer menu):** one online session played all of chapter 1 with no out-of-step
  moment and no crash.
- **Co-op Campaign:** unfinished. Only the first few on-foot story missions have been played. Later
  story missions and the driving missions are untested.
### Split screen to one screen per PC (summary, from the mod's source)
The mod is the game's own two-player split-screen co-op, turned into native online co-op over a direct
connection. Connecting uses the Online menu the game shipped unfinished and unreachable (`fe_online.fng`),
restored from the main menu and rebuilt as the co-op lobby.

In a two-player level, each PC drops the split:
- **The view.** This PC's player is drawn full screen through the view layout (`sub_000F6320`), with no split.
- **The HUD.** The HUD manager (`+0x94` player count, then 16-byte rectangles from `+0xA8`, split values
  `-160,0,320,480` / `160,0,320,480`) gets `0,0,640,480` for this PC's player. The other player's rectangle
  is moved off screen. This is written every frame before the HUD draws.
- **The other player's view.** It is still drawn first, full screen, hidden under this PC's own picture.
  Skipping it left player 1's follow camera pushed on the friend's PC only (2026-11-14, frames 1729 and
  12170, with inputs and clock equal), because drawing advances some animation.