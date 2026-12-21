# GORN 2 (2025)

| | |
|---|---|
| Engine | Unity 6000.3.23, IL2CPP (global-metadata v39), MelonLoader 0.7.3 |
| Versions tested | Steam v1.11.0 #146, build id 26327679, `GORN2.exe` SHA-256 `BE04E30A16E46FB0E97A8231202C5D9A011E73D9143BAA315C992EE9E7D8A8AF` |
| Projects | [GornCoop](https://github.com/dobrodeetel/gorn2-coop) (directory entry "GORN 2 / GornCoop") |
| QA level | automated |
| Last updated | 2026-12-21 |

## Where things stand

GornCoop 0.8.0 is an asymmetric local party mode: one player in VR plays as usual, and up to four players on
gamepads take over arena gladiators in the same game process, each with their own part of the monitor window
(split screen). It covers the Hub's custom-game arenas, not the story campaign. Bots test it in a VM with
SteamVR's null headset. One person played it on a Quest 2 up to 0.7.0 (two pads, one over Parsec).

## Existing work

- No other co-op project found (hub directory and web search, 2026-12-09). The game is single-player only.
- Official mod kit (July 2025): Unity Addressables content on mod.io (weapons, enemies, levels), no scripting.
  https://github.com/CortopiaStudios/GORN2-Mod-Kit

## How the game works (for co-op)

Details and sources in [NOTES.md](NOTES.md). Short version:

- Gameplay logic is built from Cortopia "Reactivity" components: global variables (`FloatGlobalVariable`,
  `BoolGlobalVariable`, counters) and node trees (sequences, `WaitForTrue`, `SetFloatValue`). Most behaviour
  can be driven by writing these variables from a MelonLoader mod.
- Arena gladiators (`Rokibe(Clone)`) are physics ragdolls with an AI that writes a turn request and move speed
  and fires attacks through a counter (`AttackTrigger`). A gamepad player takes over one gladiator by switching
  its AI off and writing the same variables; the animator (`Controller`) has full-body specials
  (`AttackType` 6 spin, 7 jump attack, 12 stomp).
- Turning a gladiator's root transform directly makes its physics body take an impact and die; steer through
  the AI's turn request instead.
- The headset player's dying time is `PlayerDeathTime` (default 16). It is not seconds: the dying screen effect
  runs at 16 / DeathTime speed. Measured: 16 → 24-27 s, 11 → 16.9 s, 6 → 10.9 s. The game slows time while dying.
- Extra cameras (one per gamepad player) render into the monitor window only; the headset view is untouched.

## What we changed

GornCoop versions 0.2.0-0.8.0 (changelog in NOTES.md):

- Gamepad players take over gladiators from the arena gates; respawn after death; the headset player's
  death ends the match.
- Headset player's body shown on the monitor; coloured name plates and rings for each player.
- F8 menu (keyboard or pad) for arena, waves, respawn, screens, speeds; F7 split-screen page with 11 fixed layouts
  and a live preview; duplicate pads (one physical pad seen as XInput plus HID) are filtered out.
- 0.8.0: one attack per press (the game's AI queued every press), spin / jump attack / kick with cooldowns,
  target lock that turns the gladiator to the target, faster player gladiators, headset dying 1 s shorter per
  rescue down to 3 s.

## QA

Tests are in the mod repo (`tests/`). They drive the game through the hub's bridge (`tools/bridge`):
- `party_test.py`: 3 bots join, separate teams, survive the gates, move by stick, no walking without stick,
  attack button, free-for-all kill, death counted and respawn, next arena keeps all players.
  4 runs on 2026-12-15: 12/12, 12/12, 12/12, 11/12. The failed check was a bot that did not get a kill in time.
- `moves_test.py`: one attack per mash, a new attack after the swing, spin turns more than 300°, spin cooldown,
  jump attack leaves the ground, kick, target lock picks, faces and cycles targets.
  4 runs on 2026-12-15: 31/32. One spin was measured at 287°.
- `hit_vr.py`: headset dying length against the setting (calibration runs listed in NOTES.md).

## How to play

Download the zip from https://github.com/dobrodeetel/gorn2-coop/releases, run `Install.bat` (it installs
MelonLoader 0.7.3 checked by SHA-256 and the mod), start the game in VR, press F8 at the monitor, start a fight.
Connected gamepads join by themselves (also mid-fight; F7 sets which pads play). Controls are in the zip's README-RU.txt and the repo README.

## Known issues

- With target lock the gladiator turns smoothly and can lag behind a fast target by 20-30°.
- Spin and jump attack can carry a gladiator into the lava or pit in the middle of some arenas.
- Gladiators sometimes die from a 90-damage spine hit with no source. Seen at any animation speed, cause unknown.
- The 0.8.0 controls have not been played by a person yet.

## Next steps

- Aim the arm with the right stick (GORN 1 style); left-hand punch as its own button (clip `AttackPunchLeft` exists).
- Find the source of the 90-damage self hits.
- Online play for the gamepad players (today they need the PC or a streaming tool such as Parsec).
