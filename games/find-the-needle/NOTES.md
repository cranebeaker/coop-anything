# Find The Needle: notes

Session start: 2026-12-06. Owner owns the full game (Steam) and the demo.

## Game identity (observed)
- Store: Steam, full Early Access game, app 5160800. Demo is a separate app (5165210).
- Engine: Godot Engine v4.7.2.stable.custom_build (strings in FindTheNeedle.exe).
- FindTheNeedle.exe SHA-256: 9af47c3bc47899cafe6aa130515959cec219528267d59c9605ecffb3700c019a
- Native extensions shipped: libgodotsteam (GodotSteam), libbeltcore, libterrain, steam_api64.dll.
- Renderer: D3D12 (override.cfg sets rendering_device/driver.windows="d3d12").
- OS: Windows 10/11 x64.
- Steam build id: unknown (appmanifest not read yet).
- In-game version: unknown. A "V15.9" string appears in plain text in FindTheNeedle.pck.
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

## Unknowns
- Whether NEEDLE PARTY 1.3.1 runs on the owner's build (V15.9 string vs "1.3.0 works with V16.4").
- What our fork should do differently: not decided yet.
