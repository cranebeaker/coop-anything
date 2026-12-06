# Star Wars: Republic Commando (2005)

| | |
|---|---|
| Engine | Unreal Engine 2.5 (exact licensee revision unknown) |
| Versions tested | GOG, build id 51174617978515800, English. `SWRepublicCommando.exe` SHA-256 `DE95EA1E228DB221CB4479F0239C2C836CAF6E5DFE41E1266655B71A684F8644`, `Engine.dll` SHA-256 `F8B3FC9D62414828A1C31D8B5F3B2BCB951F7C0F142FDF2A9846C98D7B5D35A5`, Windows 11 |
| Projects | "Republic Commando Split-Screen" by Alphamega Zulu (script package `SWRCCoop.u` 0.4.14 plus a `dinput8.dll` helper; public page: unknown, see Existing work). "Delta Squad Split-Screen" (`DeltaSquad.u` plus `DeltaPads.dll`), a remix built on it, not released yet. The older online projects are in [DIRECTORY.md](../../DIRECTORY.md) under "Star Wars Republic Commando". |
| QA level | none (the owner played test sessions; no scripted test exists yet) |
| Last updated | 2026-12-05 |

## Where things stand

Two people can play the campaign on one PC in split screen with SWRCCoop: Player 2 gets a second
commando, a controller and the lower half of the screen. The Delta Squad remix fixes how each
player looks from the other half (body turn, look up and down, where shots leave the gun) and adds
partner revive and controller remapping. Only the owner's own sessions on the first level
(`Geo_01a`) and the first Assault Ship level (`RAS_01A`) tested it; nobody has played the campaign through.

## Existing work

| Project | What it is | Co-op | Last activity | Source |
|---|---|---|---|---|
| Republic Commando Split-Screen 0.4.14 (Alphamega Zulu) | `SWRCCoop.u` and a `dinput8.dll` that drives menus and pads | 2 players, one PC, split screen, story levels | 2026-11 (file dates in the 0.4.14 zip) | Melty mod page, URL unknown |
| Delta Squad Split-Screen (remix of the above) | `DeltaSquad.u` (subclasses SWRCCoop's manager) and `DeltaPads.dll` (PlayStation pad to XInput, button layout, an `Engine.dll` patch) | same, plus the fixes below | 2026-12 | not public yet |
| GuestCoop, Republic Commando Coop Mod | online/LAN projects | see [DIRECTORY.md](../../DIRECTORY.md) | 2019 | ModDB, Nexus |

## How the game works (for co-op)

- UnrealScript packages in `GameData/System` (`Engine.u`, `CTGame.u`, `CTCharacters.u` and others) decompile to
  readable classes. Script packages build with `UCC make` from an SDK copy; the game's own soldiers share their
  skeletal mesh with the player.
- The game shipped multiplayer, so it has replication, but the split-screen route stays in one process: a second
  `PlayerController` with its own input viewport and pawn, drawn by the same renderer.
- Script cannot assign properties RC marks "static" (flag `0x00200000`, for example `Pawn.AimSpeed`). The compiler
  rejects it, `SetPropertyText` skips it, and the console `set` command refuses non-config properties on Actor classes.
  Such values change only in native code.
- The body's look up and down is an aim bone that `APawn::UpdateSkeletalAiming` turns toward `DesiredRotation`.
  See "Look up and down lag" below for why it lags at high frame rates.

## What we changed

Each item was checked in the owner's own sessions with log lines or recorded video, not with a scripted test.

- **Body turn.** Seen from the other half, a player's body lagged behind fast turns, because the native code only
  sets `DesiredRotation` and physics turns the body at `RotationRate.Yaw`. The remix turns the body toward the view
  each frame and holds the game's own turn rate at 0 while it does.
- **Look up and down lag** ([lesson 102](../../playbook/lessons.md)). The aim bone turned at `AimSpeed * dt^2`
  radians per frame, because DeltaTime is applied twice. At ~250 fps the body pitched about 0.18 degrees per frame,
  so it trailed the view by seconds. `DeltaPads.dll` patches the two reads of `AimSpeed` in
  `UpdateSkeletalAiming` (bytes checked first) to return `20 / dt` for player bodies only. A frame-by-frame log of
  view pitch, `DesiredRotation` and the gun bone confirmed the cause; the owner confirmed the fix in play.
- **Shots seen from the other half.** Each player's real shot is hidden from the other half (`bOnlyOwnerSee`), and a
  look-only copy (no collision, no damage) leaves the third-person barrel (`weaponAttach_R` + `MuzzleOffset`, the game's
  own muzzle-flash formula). The copy starts as far ahead of the barrel as the real bolt is ahead of the eye, plus half
  the bolt's glow length, so the glow doesn't reach back through the gun.
- **A second bolt on Player 1's half** ([lesson 103](../../playbook/lessons.md)). Player 2 fires after the manager's
  `Tick`, so its real first-person bolt was drawn on Player 1's half for one frame before being hidden. An
  `Interaction` attached to Player 1's viewport hides fresh bolts in `PreRender`, before anything is drawn.
- **Night vision in split screen** ([lesson 104](../../playbook/lessons.md)). The original mod switches Boss's helmet
  light off while Player 2's half is drawn. That left meshes black in Player 2's half where Boss looked, and the first
  fixes made walls go dark on every shot, lit Player 2's half from Boss's light, or made Player 2's walls flicker as
  Boss moved. `DeltaPads.dll` now patches the helper so Boss's light only goes to brightness 0 there (it keeps its place
  in each object's light list), gives Player 2's light its priority only while Player 2's half is drawn, and patches
  `Engine.dll` so a helmet light always takes one of an object's 4 real light places. Checked in the owner's sessions
  with recorded video after each step, until all four cases were gone.
- **Stale muzzle flash.** Boss's third-person muzzle flash was sometimes read 50 to 80 units from the barrel, at the
  hip. The copy now uses the flash only when it is within 25 units of the bone barrel.
- **Controllers.** `DeltaPads.dll` makes DualSense and DualShock 4 pads (HID) look like XInput pads, applies a button
  layout from the mod's ini, and lets a player rebind a button by selecting an action and pressing the new button.

## QA

No scripted test yet. Checks so far:

- The `DeltaPads.dll` patch stubs and the button capture logic were unit-tested outside the game (registers,
  flags and return values with a fake engine frame).
- In the game: log lines written by the mod (per-frame aim traces, per-shot start points, per-bolt positions over its
  first frames) and the owner's recorded videos, read frame by frame with OpenCV.

## How to play

Not released yet. When it is, the package will go into `<game dir>\GameData\System`.

## Known issues

- None recorded beyond the untested areas in Next steps. Only the first level and the first Assault Ship level have been played.

## Next steps

- A scripted test: two bots on `Geo_01a` firing and turning, checking the shot copies and body pitch from the logs.
- Play the whole campaign in split screen and list what breaks (squad orders, cutscenes, saves).
- Find the public page of the original split-screen mod and add it to `data/directory.yaml`.
