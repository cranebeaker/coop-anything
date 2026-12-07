# Find The Needle: notes

Session start: 2026-12-06. Owner owns the full game (Steam) and the demo.

## Game identity (observed)
- Store: Steam, full Early Access game, app 5160800. Demo is a separate app (5165210).
- Engine: Godot Engine v4.7.2.stable.custom_build (strings in FindTheNeedle.exe).
- FindTheNeedle.exe SHA-256: 9af47c3bc47899cafe6aa130515959cec219528267d59c9605ecffb3700c019a
- Native extensions shipped: libgodotsteam (GodotSteam), libbeltcore, libterrain, steam_api64.dll.
- Renderer: D3D12 (override.cfg sets rendering_device/driver.windows="d3d12").
- OS: Windows 10/11 x64.
- Game build: 27182212 (as NEEDLE PARTY's belt code reports it). Steam build id: unknown.
- In-game version: EA V19.16 (title bar, seen later the same day). A "V15.9" string also
  appears in plain text in FindTheNeedle.pck.
  NEEDLE PARTY's code (1.3.1) loads on this build without script errors (godot.log, 2026-12-06).
- Stock override.cfg has only [rendering] settings. No mods folder in the owner's install.

## Package format (observed)
- FindTheNeedle.pck (2.1 GB) does not start with the Godot "GDPC" magic. The first 4 bytes are
  31 db 4a 40. Standard pck tools (gdsdecomp) are not expected to read it. Not tried yet.

## License (observed, NOTICE.txt in the install)
- Owners of the full game may make and share free mods. Mods must not work without the full
  game, must ship only the small parts of game files they cannot work without, must say they are
  unofficial. The developer may ask for removal.

## Existing co-op work (observed, 2026-12-06)
- NEEDLE PARTY (Luna7070), MIT, full game, 1.3.1 on 2026-11-17. github.com/Luna7070/needle-party
- AleDev11 FindTheNeedle-Coop-Mod, MIT, demo. Base of the others.
- xRangerDE Multiplayer Enhanced, demo only. Nexus mods/33.
- lionrealone find-the-needle-multiplayer, MIT, demo, launcher-based.
- Searched: this repo (directory, games/), web search, Nexus listings via search results
  (Nexus pages themselves return errors to WebFetch), GitHub repos above. Not checked: Discord,
  Reddit, repo issues (no GitHub account linked to this session).

## How the existing mods hook in (observed in NEEDLE PARTY source)
- Plain GDScript in <game dir>\mods\<name>\, loaded through autoload lines added to override.cfg.
  No decompilation needed: they learn the game's API at runtime.
- dev/mp_probe.gd dumps the game's script classes, methods, signals and vars.
- dev/mp_selftest.gd / mp_duotest.gd run two game copies (host + guest over 127.0.0.1:7790)
  and dump every synced value on both for comparison. This is the base for our QA.

## Decision (owner, 2026-12-06)
- Fork NEEDLE PARTY (MIT, keep credits) rather than build from zero.

## Work log 2026-12-06
- Copied the install to a test folder (hashes of exe, pck, libbeltcore match). Added steam_appid.txt
  there so the copy starts itself instead of Steam starting the real install.
- Each test copy gets its own APPDATA (set in a .bat), so user:// points at a test folder.
- mp_probe on this build: SaveManager API listed in the write-up. The dump holds the save key and
  service keys: kept on the owner's PC only.
- Tried to copy one owner save for mp_duotest: folder access to the saves folder was denied by the
  session's permission system. Wrote dev/mp_crewtest.gd instead (fresh pile, no save needed).
- Run 1: the guest test stalled after the host left. Cause (derived, not proven): SceneTreeTimer
  stops when the game stops time in the menu; fixed by create_timer(s, true, false, true). The run-1
  guest also logged "String formatting error: a number is required" right before closing, at the
  moment its window was closed by hand; not seen in runs 2 and 3. Unknown origin.
- Run 2: 15/15 guest checks passed, but the restored save was named after "Player 1": the host
  leaves the player list before host_left. Fixed by remembering the host's name.
- Run 3: 16/16 passed (15 guest, 1 host).
- Parse check: Godot 4.7.2 Linux (official release, SHA-512 checked) --check-only on upstream and
  fork; the fork adds no errors (the remaining ones are the game's autoloads being unknown outside
  the game).

- In-game version seen in the title bar: EA V19.16.
- NEEDLE PARTY's GitHub repo was archived on 2026-12-04 (seen when opening a PR on 2026-12-06):
  no PRs or issues possible. The guest-backup patch on 1.3.1 sits on branch guest-backups.
- Upstream-based branch (1.3.1 + backups) ran mp_backuptest: 16/16 passed, no script errors.
- mp_duotest on a copy of an owner save (slot 1, 414 machines): see the write-up. The owner copied
  the save into the test folder themselves.
- Owner saw names drawn over HUD and an "upside down" view. Names: the corner player list at a
  fixed 150 px from the top right overlaps the game HUD (screenshot). Fixed in 1.0.1 (bottom right),
  checked on screen. Upside down: the owner's screenshot was taken during mp_duotest, whose aim_at
  points the camera up at overhead belts. Not a bug.

## Unknowns
- Resolved 2026-12-06: NEEDLE PARTY 1.3.1 loads on V19.16 without script errors (godot.log), and
  mp_duotest ran on a 414-machine save (results in the write-up).
- Open: more than two players, long sessions, an automated run between two PCs.

## Work log 2026-12-07
- Owner report: two players played on two PCs over Steam relay on 2026-12-06 and 2026-12-07,
  NEEDLE CREW 1.0.1 and game EA V19.16 (latest of both). Manual play, not a scripted test.
  Some hay actions done by hand by the guest still need work; the host's actions are fine.
  Which hay actions, and what goes wrong: not recorded yet.
