# Trails in the Sky 1st Chapter (2025)

| | |
|---|---|
| Engine | Falcom's in-house engine (FDK), Direct3D 11, x86-64 |
| Versions tested | Steam app 3375780, build id 26315989, `sora_1st.exe` SHA-256 `ec33364e88a1b3a47b329fba5c11ea01a08296e1dc8bc73375b1b9a8250a4513`; Linux, GE-Proton11-14, early game only |
| Projects | [trails-seat-router](https://github.com/ehiser95/trails-seat-router) (MIT, prototype); directory entry "Seat router prototype" |
| QA level | none (see QA for what was actually run) |
| Last updated | 2026-12-18 |

## Where things stand

A prototype lets two players on one PC each control one party member's battle turns with their own
controller: Estelle on controller 1, Joshua on controller 2. The other controller is ignored during a turn.
It was tested in two real fights at the start of the game and with scripted pad input. Playing over the
internet is **not** built: the plan is Steam Remote Play, which has not been tried. Nobody can install this yet.

## Existing work

No co-op project for this game was found (six web searches on 2026-12-18; Nexus, the Trails Research Group
docs and the Falcom Mod Compendium list single-player mods only). Discord, Reddit, YouTube, ModDB and
archive.org were **not** searched. A closed PR on this hub (PR 201, "Trails in the Sky FC co-op mod") concerns a
different game (Sky FC, 2004); its linked repo returned 404 on 2026-12-18. Details and links: [NOTES.md](NOTES.md).

## How the game works (for co-op)

- Data lives in `pac/steam/*.pac` (FPAC archives, 33 GB). `script_en` and `table_en` hold uncompressed `#scp`
  scripts and tables. [tools/fpac/fpac.py](../../tools/fpac/fpac.py) lists and extracts them (read-only).
- Battle scripts only hold event hooks (`BattleStart`, `BattleCommandBegin`, ...) and call a native API; turn order
  and the command menus are native code in the exe. Script edits alone cannot change who controls a turn.
- Gamepad input is read in one place: a per-frame loop over XInput slots 0 to 3 calling `XINPUT1_4` ordinal 2
  (imported by ordinal). A proxy `XInput1_4.dll` next to the exe sees every read. The game takes its input from
  slots 0 and 1 (with two controllers it also reacts to slot 2, which Proton filled with a copy of controller 1).
- The function at RVA 0x5e2f0 runs once per command phase for party members and enemies. The acting character is
  `*(*(ctl+0x328)+0x1d38)`; its stats start with the id (0 Estelle, 1 Joshua, 60000 and up enemies).
- Addresses are for this build only; the proxy checks the function's first 18 bytes and refuses to hook otherwise.
- Not decoded: the save format, the field/map code, networking inside the game (there is none seen), the keyboard
  and mouse path, parties larger than two.

## What we changed

A proxy `XInput1_4.dll` ([source](https://github.com/ehiser95/trails-seat-router), no game files in it) that, with a `router_on` file present:
1. Hooks the command-begin function and records which character acts.
2. Gives the game, in slots 0 and 1, the state of the pad that owns that character (Estelle pad 0, Joshua pad 1).
   Enemy turns, the field and menus use pad 0. If the owning pad is missing, pad 0 keeps control.
3. Reports slots 2 and 3 as not connected so no other pad leaks in.
4. Drops the ownership when the acting character's battle objects change (battle over; heuristic).

Bugs found and fixed on the way: slot 1 was not overridden on pad 0's turns, and a mirrored slot 2 was not hidden
(both showed up as "both controllers work for both characters"; see NOTES.md).

## QA

- Scripted at the title screen (no human input): with a forced acting character, a simulated press on the host pad
  was blocked and a simulated press on seat 1's pad reached the game; with no actor the host passed through.
  The suite is trigger files in the test copy; there is no command to run yet.
- Owner-observed, one session each, two real controllers, early-game fight from the first save: before the fix,
  both controllers worked for both characters; after the fix, only the controller that owns the turn worked, and
  controller 1 had the field controls back after the fight. Log lines match the report.
- Input record and replay of a pad stream at the DLL level worked (30 of 30 button changes, within 7 ms). Replaying the
  same inputs did **not** reproduce the same field outcome (a replayed walk missed the enemies of the recording), so
  input-only replication between PCs is not a safe design for this game.
- Not run: remote players, parties of more than two, shops and other menus outside battle, a full chapter, Windows.

## How to play

Not available as a release. The source and build steps are in the [repo](https://github.com/ehiser95/trails-seat-router). The prototype needs the owner's own copy of the game,
`WINEDLLOVERRIDES="XInput1_4=n,b"` under Proton, and was only run from a copy of the install.

## Known issues

- Nothing works over the internet yet; both players must hold a controller connected to the same PC.
- Only tested for the first two characters at the start of the game.
- Menus outside battle (shops, equipment) have no owner; pad 0 controls them.
- A Steam update that changes `sora_1st.exe` will stop the hook from installing (by design) until the offsets are redone.
- The way the router decides a battle is over is a guess; it dropped control correctly in the two fights tested.

## Next steps

1. Try Steam Remote Play Together with a friend: does the guest's controller show up in slot 1, and is the latency acceptable?
2. Find a real "command phase ended" signal; handle three or more controllable characters later in the game.
3. Replace the trigger-file test hooks with a proper bot, run it many times, then raise the QA level.
4. A launcher and installer for Windows and Linux/Proton (pinned and hash-checked).
