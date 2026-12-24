# Freedom Fighters (2003)

| | |
|---|---|
| Engine | IO Interactive in-house engine (Hitman 2 era, before Glacier), Win32, Direct3D 8 |
| Versions tested | Steam, app 1347780, buildid 6153020, `Freedom.Exe` SHA-256 `B05CA73C44474320E1B7321C24BE66270F1DE2A0686B063B6CB18E9ED21DE9C9`, Windows 11 |
| Projects | [Freedom Fighters Split Screen](https://github.com/lumirgahe-wm/freedom-fighters-splitscreen) (this work, MIT), directory entry "Freedom Fighters Split Screen" |
| QA level | community-reports |
| Last updated | 2026-12-23 |

## Where things stand

Two players can play the whole campaign on one PC, split screen (player 1 on top, player 2 below), with a
gamepad or keyboard and mouse each. The owner played it from the first map to the credits over several sessions
and builds. Release v0.2.1 ships as a setup program. It works only with the Steam build above. Rare crashes while
drawing two views are caught and skipped, but their cause is not known.

## Existing work

- [jackedhawk-117/freedom-fighters-re](https://github.com/jackedhawk-117/freedom-fighters-re): reverse-engineering
  notes. It reports the PC exe still holds the console multiplayer code, but turning the lobby back on alone gives no
  playable match. Its addresses are for a different exe than the Steam build tested here.
- No other co-op mod was found (web search on GitHub, ModDB, Nexus and Steam forums, 2026-10-16; Reddit not checked).

## How the game works (for co-op)

- The PC exe keeps most of the console split-screen deathmatch code: views, cameras, a second on-screen display
  (`ObjectDrawOSD2`, `HitmanGround2`). The campaign never uses it, and there is no network code worth reviving.
- One hero object per level. A second hero can be made by duplicating the first between frames, then giving it its
  own follow camera, control map and HUD object. The full recipe, with addresses, is in [NOTES.md](NOTES.md),
  section "MILESTONE: split screen".
- Levels are scripted per mission (`ZFFCareTaker_*` objects, trigger boxes, damage boxes with their own lists of
  hurtable objects). Many scripts assume one hero, so each needs player 2 added or the wait changed to "both
  players".
- Saves and settings live in `%APPDATA%\IO Interactive\Freedom Fighters\`. The test builds redirect that folder so
  the real saves stay untouched.
- The game refuses to run from a `\steamapps\` path in test builds of the mod; the players' build runs from there.

## What we changed

The mod is a proxy `eax.dll` (the game's own is kept as `eax_orig.dll`). Main parts, each tested in the game:

- **Second hero, view, camera, controls and HUD** (as above). Player 2 gets a copy of player 1's inventory at each
  level start, and their own squad: fighters recruited by player 2 follow player 2.
- **Revive**: a downed player can be revived by the other; a player revived inside a damage zone (water) appears
  beside the partner.
- **Level scripts fixed for two heroes**: damage boxes, the C01A stairs (blow up only when both players are down),
  the C01A tutorial waits (the owner is testing this one; it is off in the release), sewer fighters in C08,
  player 2 in Chris' cutscenes and the base map menus.
- **C01A stairs blast**: the tutorial takes health from player 1 only (`ZFFCareTaker_C01A` calls `0x0058b9c0` at `0x005b9eda`, found with a hardware write watch on his health). The mod gives player 2 the same share of his own health. Test: both 1500 -> 300.
- **Pause from player 1's pad** with player 2 on the keyboard: when player 2 was out, the Esc the pad sends reached nobody. Player 1 gets the keyboard actions for 400 ms after his menu button. Tested with player 2 alive and out.
- **Crash guards**: a draw-list piece that crashed with two views (C04 maps) is skipped; a velocity guard stops a
  runaway that flung player 2 out of C08E.
- **Options**: pause-menu page for friendly fire and "machine gun keeps the binoculars' zoom"; main-menu page to pick
  each player's device and the mod's language (English or Spanish).
- **Full screen CPU**: the game waits for the next frame in a busy loop (end of `0x00421d20`). The mod sleeps 1 ms
  while more than 2.5 ms remain. Measured: 6.2 % → 0.8 % CPU at 61.6 fps, full screen 1920x1080.
- **Flag choice**: the US flag textures (`FF_C06A_Flag_01a`, `FF_Mfa_Flag_03a_0001`) can be replaced by Colombia,
  Argentina, Spain, Mexico or Peru. The flags are drawn by the mod and shaded with the player's own texture, so no
  game art ships.
- **Setup program** (C#, .NET 4): finds the Steam game, checks the exe hash, installs, updates and uninstalls, writes
  the chosen flag and language. It refuses other versions (the 2003 CD exe differs at every hooked address) and
  changes nothing.

## QA

- Scripted test runs drive one real game copy through a command file (load a level, make player 2, move, fire,
  switch items, read state back from the mod's log) and take screenshots. They run in a copy of the install with
  the saves redirected. The tools are local and not yet in the mod's repo.
- Setup tests: 24 checks on fake Steam folders (install, update, uninstall, wrong exe, non-Steam copy), all passing
  on 2026-12-23. A player-style run of setup 0.2.0 (install, update, start the game, uninstall) passed the same day; the 24 checks passed again on the v0.2.1 setup.
- Human play: the owner played the campaign to the credits (C09A, 2026-12-20) across several builds, with real
  pads. This is why the level is `community-reports` and not `automated`: there is no suite that plays the
  campaign on its own.

## How to play

Download the setup from the
[v0.2.1 release](https://github.com/lumirgahe-wm/freedom-fighters-splitscreen/releases/tag/v0.2.1), run it, pick the
game folder, flag and language. Start the game as usual and choose 2 PLAYERS / SPLIT SCREEN in the main menu. Guides:
[English](https://github.com/lumirgahe-wm/freedom-fighters-splitscreen/blob/main/docs/GUIDE.md),
[Spanish](https://github.com/lumirgahe-wm/freedom-fighters-splitscreen/blob/main/docs/GUIA.md).

## Known issues

- Only the Steam version works.
- With two views the game sometimes crashed while drawing. The mod skips the broken piece now, but the cause is not
  known. A crash report is saved in the game's `crash` folder.
- The "VIEW MAP" text shows only in player 1's half.
- The setup is not signed, so Windows SmartScreen warns before it runs.

## Next steps

- Find the root cause of the two-view draw crashes (dumps and the draw-list guard's log are in the notes).
- Put the scripted test tools in the mod's repo and turn them into a suite that plays levels on its own.
- Online co-op: a plan exists in the notes (nothing built).
