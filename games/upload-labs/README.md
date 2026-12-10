# Upload Labs (2025)

| | |
|---|---|
| Engine | Godot 4.7.2 (GDScript, binary-token export, PCK embedded in the exe), GodotSteam 4.16, Godot Mod Loader 7.0.1 built in |
| Versions tested | Steam 3606890, game 3.0.16, build 26834449, exe SHA-256 `6f42ce830a13691b7d60c2c63fe5b02c4d491067b7cbeb84621896af5c331909` |
| Projects | [Upload Labs Together](https://steamcommunity.com/sharedfiles/filedetails/?id=3854088494) (Steam Workshop; directory entry "Upload Labs") |
| QA level | automated |
| Last updated | 2026-12-11 |

## Where things stand

Upload Labs Together 0.3.1 lets up to four players share one lab. Everyone builds on the same desktop of nodes and
cables and spends one economy. It is proven by two-copy headless lab tours (a mutant per check) and has been played by two people on two
accounts; that playtest found six bugs, all fixed.

## Existing work

No earlier co-op attempt was found (Steam Workshop, GitHub, the Taj's Mods site, web search, 2026-12-10). The
modding scene is QoL mods on the game's built-in Godot Mod Loader, distributed through the Steam Workshop
([Taj's Mods](https://tajsmods.github.io/), "Upload Labs+").

## How the game works (for co-op)

- **No netcode.** Steam is used only for achievements and DLC; GodotSteam still exposes lobbies and
  `ISteamNetworkingMessages`, which the mod uses.
- **Reading the scripts:** the PCK sits in a `pck` PE section with the trailer `<u64 size>GDPC` (format 4, not
  encrypted). Scripts are tokenizer buffer **v101** (zstd). Its layout is a header of identifier, constant, line and
  token counts, then XOR-0xB6 UTF-32 identifiers, Variant constants and line/column maps, and finally **8 bytes per
  token** (u32 token with bit 0x80, then u32 line). Older (v100) buffers mixed 1- and 4-byte tokens. A
  ~100-line Python reader is enough to read it.
- **State:** autoload `Globals` holds currencies, upgrades, research, research queue, perks and levels. Mutators
  `add_upgrade`, `add_research`, `queue_research`, `unqueue_research`, `add_perk` and `add_*_levels` are called from
  UI panels and from nodes.
- **Desktop:** `Desktop.windows` holds the nodes; connectors are keyed by input resource id. `window.export()` is
  the copy/paste config and `window.save()` adds counts.
- **Tick:** `SecTimer` -> `Signals.tick` -> `Globals.tick(0.05)`.
- **Save:** `Data.get_save_as_file()` is a ConfigFile with `desktop_data` + `globals`. Loading is
  `Data.loading = data` then `change_scene_to_file("res://boot.tscn")`, the same as the game's slot load.
- **Undo:** `EditHistory` models a layout (window name -> position, input -> output + bend points), which is a
  ready-made sync model.
- **Mods:** script extensions work on autoloads, because the Mod Loader autoloads come first; `extends
  "res://scripts/globals.gd"` overrides cleanly. `--mods-path=<dir>` loads mods from any folder (good for labs).

## What we changed

- **World transfer:** the host sends `get_save_as_file().encode_to_text()` (zstd, chunked); the guest loads it the
  way the game loads a slot.
- **Guest save guard:** `Data.save_routine()` is a no-op for guests; leaving reloads slot 0.
- **Desktop sync:** layout plus config hash every 0.25 s. The guest sends diffs with a sequence number and does not
  reconcile until the host acks it. The host pushes `window.save()` only for windows a peer hasn't seen in that
  config. Window types whose config changes by itself are marked volatile.
- **Bug found in the lab:** new windows open with `scale = 0` and a centred pivot, so `Control.global_position` is
  wrong for 0.2 s and the guest echoed bogus moves. Sync now uses the local `position`, the same one the save uses.
- **Progression:** guest `Globals` mutators are gated (only host-replayed calls run). The host broadcasts every
  top-level mutator call. A levels snapshot every 5 s heals drift.
- **Purchases:** guest panel presses go to the host's own panel handler.
- **Bug found in the lab:** upgrade panels are built only when the Upgrades menu first opens, so the host builds
  them on demand.

## QA

- `scripts/run-tour.ps1`: two hidden `--headless` copies with their own `APPDATA`, loopback TCP. It checks join,
  host edits, guest edits (nodes and cables), values, gate, purchase, apply, cursor, the save guard and leave/restore.
- `scripts/mutants.ps1`: 10 mutants, one per check.
- `scripts/run-single.ps1 -Tour smoke|steam`: install from the game's `mods` folder; real Steam lobby create/tag/leave.
- 2026-12-11 (0.3.1): the p0 tour passes every check, including research, achievements, tokens, notes, node
  upgrades, live drag and cables, smooth cursors. Earlier, 2026-12-10 (0.2.0): tour `core` 14/14 and tour `p0` 16/16 PASS, 20/20 mutants caught. One-copy smoke (game
  `mods` folder), version-mismatch install and Steam lobby tours PASS.

- **0.2.0, guest presses on the host:** achievement and request claims, token-shop boosts and services, rest
  speed. For services the guest confirms the prompt on their own screen and only `apply()` is forwarded;
  forwarding the button press would open the confirm dialog on the host's screen.
- **0.2.0, host-only randomness:** guests never reach their own effect cycle (`effect_timer` clamped), and the host
  broadcasts `Globals.effects` after each cycle. Read the values when sending, not when scheduling: other cycle
  handlers run in between. Crypto markets don't tick on guests and get `current_value` and history from the host.
  Wandering spawn timers stop on guests.
- **0.2.0, reboots:** guests can't load, wipe or portal-reset inside the host's lab (`main._on_reboot`,
  `local_save_slots`, `settings_tab`, `account_tab`). A host reboot (new Desktop instance) re-sends the world.

- **0.2.2-0.3.1, from the two-player playtest:**
  - The tutorial stepped back on the host because the game checks "Bin selected" against the local selection only;
    the shared tutorial now only moves forward, with a watchdog for a missing Bin.
  - Guest edits were held while the guest held a cable, delaying new nodes; host changes were held the same way.
  - Node upgrade levels live in a `Component` child, outside `export()`; they are forwarded and hashed.
  - The research screens have ONE info panel retargeted on click; the host points it at the guest's research before
    pressing.
  - Settings edits on notes and groups are applied in place instead of re-creating the node.
- **Script extensions on an inherited base** (`wandering_object.gd`) did not reach subclasses the game had already
  loaded; hook the leaf scripts (`wandering_token.gd`, `wandering_portal.gd`) instead.

## How to play

Subscribe on the Workshop, or put the release ZIP in `<Upload Labs>\mods\` without unzipping. That is the official guide's zipped route; its
loose-folder route (`mods-unpacked` next to the exe) loads nothing on 3.0.16, because the loader only reads
`res://mods-unpacked` inside the pack. The Mod Loader doesn't enforce `compatible_game_version`. Press F7 and choose Host, then Invite friends
(Steam), or Join by IP (TCP 27310).

## Known issues

Guests' hacking and coding tabs have no effect yet. Large late-game labs (hundreds of nodes) are untested.

## Next steps

Two-account Steam playtest; forwarding the remaining guest actions; a large late-game lab (values message size,
volatile node types).
