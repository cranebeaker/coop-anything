# Find The Needle (2026)

| | |
|---|---|
| Engine | Godot 4.7.2 (custom build), GodotSteam, native GDExtensions (libbeltcore, libterrain) |
| Versions tested | Steam full game (app 5160800), EA V19.16 (title bar), game build 27182212 (as the mod reports it), FindTheNeedle.exe SHA-256 `9af47c3bc47899cafe6aa130515959cec219528267d59c9605ecffb3700c019a`, Windows 11 x64 |
| Projects | [NEEDLE PARTY](https://github.com/Luna7070/needle-party), [NEEDLE CREW](https://github.com/Xerionty/needle-crew) (fork), demo-only: [AleDev11](https://github.com/AleDev11/FindTheNeedle-Coop-Mod), [Multiplayer Enhanced](https://www.nexusmods.com/findtheneedle/mods/33), [lionrealone](https://github.com/lionrealone/find-the-needle-multiplayer). See `data/directory.yaml`. |
| QA level | NEEDLE CREW: automated (narrow, see QA). NEEDLE PARTY: none known to us. |
| Last updated | 2026-12-07 |

## Where things stand

The full game is playable online in co-op today with NEEDLE PARTY (up to 8 players over Steam
relay, one shared haystack, factory and money). NEEDLE CREW is a fork of it with no telemetry and
guest-side backups of the shared world. NEEDLE PARTY's repo was archived on 2026-12-04, so NEEDLE
CREW is where fixes land now (1.0.1 moves the player list off the game HUD). Automated tests ran on
two copies on one PC: a fresh game (backup and restore) and a real 414-machine factory save
(machine sync). Two players also played over Steam relay on two PCs on 2026-12-06 and 2026-12-07
(by hand, NEEDLE CREW 1.0.1, V19.16). Some hay actions that guests do by hand still need work.

## Existing work

Found 2026-12-06 (web search, Nexus listings via search results, GitHub). Not checked: the game's
Discord, Reddit.

- **AleDev11, Find The Needle Co-op Multiplayer** (MIT), demo only. The base of the others.
  Nexus mods/1, last file update 2026-09-30, last repo commit 2026-11-07.
- **xRangerDE, Multiplayer Enhanced**, demo only, fork of AleDev11. Nexus mods/33.
- **lionrealone, find-the-needle-multiplayer** (MIT), demo only, launcher-based. Last commit 2026-11-11.
- **Luna7070, NEEDLE PARTY** (MIT), full game, 1.3.1 on 2026-11-17. Syncs pile, buildings,
  machines, money, tech and missions per its README. Ships an opt-out anonymous log upload to a
  Discord webhook (the address is added to release zips only, scrambled in `models/rig.dat`).
  Its update button downloads from its own GitHub releases.
  **The repo was archived (read-only) on 2026-12-04**, so it takes no more pull requests or
  issues. NEEDLE CREW carries on from it.

## How the game works (for co-op)

- `FindTheNeedle.pck` does not start with the Godot `GDPC` magic, so stock pck tools are not
  expected to read it (not tried). No decompilation is needed: mods are plain GDScript in
  `<game dir>\mods\<name>\`, loaded by an autoload line in `override.cfg`
  (`MPMod="*mods/needle_party/mp.gd"`). Game updates rewrite `override.cfg`.
- The game's script API can be dumped at runtime: NEEDLE PARTY's `dev/mp_probe.gd` writes every
  class, autoload, method, var and const to `user://mp_probe_dump.txt`. **The dump contains the
  game's save key and online-service keys: never commit a dump.**
- Saves: `SaveManager` autoload, `user://saves/slot_%d.dat`, encrypted, `FORMAT_VERSION=12`,
  `SLOT_COUNT=10000`. Useful calls: `next_free_slot()`, `slot_path(slot)`, `has_save(slot)`,
  `existing_slots()`, `write_file(path, payload)`, `slot_summary(slot)`, `begin_load(slot)`,
  `begin_new_game(slot, ignore_lock, map_id, pile_size, sandbox, tutorial, cozy)`.
- Networking in the mods: Godot high-level multiplayer over GodotSteam (Steam relay) or ENet. The
  host runs machines; guests get state. A joining guest gets the whole world as a save-shaped
  payload, writes it to a scratch slot and loads it with the game's own loader.
- `Leaderboard._check_mods()` flags modded runs; the mods also keep sessions off the leaderboards.
- License (NOTICE.txt in the install): full-game owners may make and share free mods; no game
  files in a mod beyond what it cannot work without; mods must say they are unofficial.

## What we changed (NEEDLE CREW 1.0.0, fork of NEEDLE PARTY 1.3.1)

- **No telemetry.** `mp_logs.gd` is never loaded and is removed; the release script no longer
  embeds a webhook. The update check and UPDATE NOW point at the fork's releases. Own wire
  version, so NEEDLE CREW and NEEDLE PARTY refuse each other instead of desyncing.
- **Guest backups.** Problem: only the host saves, so a host crash or quit left guests with
  nothing. Guests now serialize their synced world (the same payload the host sends on join)
  to `user://crew_backups/` every 5 minutes and when the host disconnects; newest 5 kept. No
  network traffic.
- **Restore.** F9, gear, RESTORE NEWEST CO-OP BACKUP writes the newest backup into
  `SaveManager.next_free_slot()` with the game's own writer (never over an existing save).
  Load it with LOAD GAME and host.

NEEDLE CREW 1.0.1:

- **Player list over the HUD.** Problem: NEEDLE PARTY draws the corner player list at a fixed
  150 px from the top right, which on V19.16 covers the game's HUD pill and the belts-full
  warning (owner screenshot). Fix: the list moves to the bottom right. Checked on screen.

## QA

Test: `dev/mp_crewtest.gd` in the NEEDLE CREW repo. Copy it into the installed mod as
`mods/needle_party/mp_selftest.gd`, then start two copies of the game with
`MP_SELFTEST=host` / `MP_SELFTEST=guest`, the same `MP_SYNC=<folder>`, and a separate `APPDATA`
each (so no real save is touched). It needs no player save: the host starts a fresh standard
pile. Asserts: guest loads the host's world; money, hay dug and building count match; a guest
backup holds the host's buildings and money; when the host quits, a `host_left` backup appears;
after the session ends, restore adds exactly one save slot that `slot_summary` reads as ok and
named after the host; no existing slot changes.

Last result (2026-12-06, build above, two copies on one PC over ENet 127.0.0.1), guest output
(host name replaced by `<host>`); full log in the NEEDLE CREW repo's `docs/QA.md`:

```
PASS guest_in_world after 9.0s
PASS money_matches
PASS buildings_match
PASS hay_matches
PASS backup_written
PASS backup_has_world
PASS backup_buildings
PASS backup_money
PASS host_left_backup after 11.5s
PASS session_ended
PASS restore_added_one_slot before [] after [0]
PASS restored_slot_readable
PASS restored_name_has_host <host>
PASS no_existing_save_changed
DONE fails=0
```
Host: `PASS guest_reached_world after 40.0s`. The fresh pile has 0 buildings and 0 money, so the
number checks are weak; the backup and restore checks are the point of this test.

Factory test, same day: NEEDLE PARTY's `dev/mp_duotest.gd` with NEEDLE CREW 1.0.0 on a real save
(414 machines, about 1,500 belt records) in slot 1 of each copy's own APPDATA. It builds, pours,
sells, demolishes, cuts cables and drives a radar, drone, crane and excavator, then dumps every
machine on both sides. Compared field by field (a script over the dumps, derived): all machines
on both sides (414, then 419 after the test built 5); all 11 power fields equal; 21 of 87 getter
fields differ on some machines, all moment-to-moment values (belt flow on about 10% of belts,
progress timers, fuel seconds, some alert texts). The guest wrote a periodic and a `host_left`
backup of that save. No script errors. The test aims the camera at machines, so screenshots
during it can look upside down.

Manual check, 2026-12-06 and 2026-12-07: two players on two PCs over Steam relay, NEEDLE CREW
1.0.1, game EA V19.16. Played by hand, not a scripted test, so it does not raise the QA level.
Some hay actions a guest does by hand did not come out right yet; the host's actions did.

Not covered by automated tests: Steam relay between two PCs, more than two players, long sessions.

## How to play

NEEDLE CREW: download the release zip, run `install.bat`, start the game from Steam, NEEDLE CREW
in the main menu, CREATE GAME, invite friends. Everyone needs the same version.

## Known issues

- Some hay actions a guest does by hand don't sync cleanly yet (seen in two-PC play over Steam
  relay). The host's hay actions are fine.
- NEEDLE PARTY 1.3.1 draws its player list at the top right, over the game's HUD pill and the
  belts-full warning on V19.16. NEEDLE CREW 1.0.1 moves it to the bottom right (checked on screen).
- Game updates reset `override.cfg`: run `install.bat` again.
- Restoring a backup names the save "Co-op backup (<host>)"; per-player items and positions are
  the guest's view at backup time.

## Next steps

- Fix the guest's hand hay actions, and add checks for them to `mp_crewtest.gd` so the fix is
  tested by a bot.
- An automated run of the tests between two PCs over Steam relay, then more than two players and a
  long session.
- Rerun `mp_crewtest.gd` and `mp_duotest.gd` on NEEDLE CREW 1.0.1 (both last ran on 1.0.0).
- NEEDLE PARTY is archived, so upstream PRs are not possible. The guest-backup change as a clean
  patch on 1.3.1 is on branch `guest-backups` of Xerionty/needle-crew, for anyone maintaining a
  NEEDLE PARTY fork.
