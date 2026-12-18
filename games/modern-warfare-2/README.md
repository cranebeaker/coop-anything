# Call of Duty: Modern Warfare 2 (2009)

| | |
|---|---|
| Engine | IW 4.0 (closed; id Tech 3 derived) |
| Versions tested | Steam app 10180, build 25374375 (the 64-bit update of September 2026): `iw4sp.exe` x64, PE timestamp `0x6aaaa257`, SHA-256 `2F8C9CFDA1B8C0FB308FD9719577154E8222FC7654F5E8F1BF54579BCA69D805`, `version` dvar `IW4 2.0 build 14 Fri Oct 03 16:56:21 2025 win64`, Russian language set |
| Projects | [Modern Warfare 2 Enhanced](https://github.com/stxlvn/mw2_enhanced) (formerly mw2_coop; campaign co-op over the network and split screen on one PC, v1.8.0, with an optional character looks add-on, GPL-3.0-or-later since 2026-12-07, releases up to v1.7.5 MIT); COD-MOD 3.223 campaign co-op pack (32-bit, 2020, abandoned) |
| QA level | automated (two game copies on one PC, in-game scripted checks of the reworked set pieces, bots that fail every section of every campaign mission and check the restart, a bot tour of the start points of all 19 levels, split screen sessions with simulated gamepads, 8 campaign maps on each of the mod's own DirectX 11 and 12 renderers, network pairs on simulated bad links and with Steam's relay as the only path, the looks add-on on fresh and built caches; the campaign has not been played through end to end by people) |
| Last updated | 2026-12-18 |

## Where things stand

**Release 1.8.0 (2026-12-18).** Three releases since 1.7.5 ([CHANGELOG](https://github.com/stxlvn/mw2_enhanced/blob/v1.8.0/CHANGELOG.md)).
1.7.6 (2026-12-11) makes online co-op hold up on a bad link (see "Lockstep on a bad link: what got lost"), lets a gamepad play outside
the split screen too (single player, and each player's own PC online), adds a lobby row that lets a downed player get up beside his
partner when his time runs out instead of failing the mission, shows the game's own failure screen with one quote for both players,
tells two players when their files of a mission differ (see "Two games apart from the first frame had different files"), stops a loud
tone that a PC up for more than 24.9 days sent its partner (see "A moment that was never set") and starts faster. 1.7.7 (2026-12-14)
no longer drops a partner who plays through Steam's relay at every mission's end (issue 38, see "Relayed packets read on another
socket"), fixes a crash of the pad's aim assist in single player (it checked a second player, and single player has none) and keeps
Continue from loading a checkpoint that another build of the mod saved. 1.8.0 adds an optional **character looks add-on**: a fitting
room at a mission's start where each player picks a head, a body and first-person hands from every character of the game (64-bit
only; in a network game both PCs need it; see "Loading other missions' zones leaves their names in use"), and in Endgame's knife fight
the player who does not strike sees the rest through Price's eyes.

**Release 1.7.5 (2026-12-07).** Since 1.0.1 the project made ten more
releases (1.5.0 to 1.7.5; [CHANGELOG](https://github.com/stxlvn/mw2_enhanced/blob/v1.7.5/CHANGELOG.md)). The larger additions: a network co-op
watch that shows a silent partner or two games that went out of sync and brings them together at a checkpoint both PCs hold; checkpoints
as in single player with a save per playthrough; text chat, push-to-talk voice and markers for the partner; the partner's game joins
again by itself after a broken connection; updates from inside the game and a bug report zip from the pause menu; the game's own main
menu as the front door; the split screen drawn as on the Xbox 360 on every build, and PlayStation, Switch and other pads without Steam
Input; the mod's DirectX 11 / 12 renderers as fast as Direct3D 9, with FSR 3 and DLSS as temporal upscalers and shaders made before a
level starts; byte signatures so the mod finds its addresses on game builds it was not made for. 1.7.3 fixes a desync of The Gulag's
helicopter fly-in (the project's issue 34) whose cause was in the game's own code: see "A desync from an uninitialized engine value"
under QA. 1.7.4 fixes the mod's borderless full screen (see "A borderless device shows what exclusive full screen hid"), the
Special Ops lobbies, and Multiplayer on the iw4x-sp client in the game's first seconds (see "A redirect that waits for
identification leaves a window"). 1.7.5 fixes a crash when a minimized game in exclusive full screen is restored (see "An overlay
hooks whatever the slot holds after a Reset") and an online Special Ops lobby taken for a split screen one (see "A mode flag that
outlives its lobby"). After 1.7.5 the mod's license changed from MIT to GPL-3.0-or-later, with an additional permission (GPL
section 7) for NVIDIA's DLSS SDK and AMD's FidelityFX libraries; releases up to 1.7.5 stay MIT.

**Release 1.0 (v1.0.0, 2026-11-13; fixes in v1.0.1, 2026-11-13,** also on [Nexus Mods](https://www.nexusmods.com/codmw2/mods/99)**).** On the current 64-bit Steam build, two players play the
campaign together through the game's own Spec Ops co-op netcode, hosted and joined from the
game's menus (lobby, list of games on the network, address, Steam invite), or on one PC in a **split
screen** (Campaign -> Split screen: one window cut top and bottom like the Xbox 360 version, each half with its own view,
two gamepads or keyboard and gamepad; it also works with no internet connection, and in Special Ops). Reworked for two
players: S.S.D.D. (each takes his own weapons), Team Player's convoy, the Humvees of
Wolverines! (ladders and the Predator laptop too), the rope and rappel scenes (the Gulag's cellblock rope and evacuation, Just Like Old Times' opening
rappel, Escape from Favela's big jump and chopper ladder), the Only Easy Day's escape little bird, Takedown's car, The Only Easy Day's swim and stealth kill, Cliffhanger's ice climb
and snowmobiles, No Russian's elevator, cover and ending, the crash site and ISS of Second Sun,
Loose Ends' betrayal, Endgame's boat chase and the final knife fight, the Museum epilogue. Enemies fight both players; both play the
difficulty the host picks, with a lobby switch for friendly fire and checkpoints in every
level. Bots toured the start points of all 19 levels on two copies (results in
[NOTES.md](NOTES.md)) and fail every section of every campaign mission to check the restart. Two people
have played parts of the story on two PCs over the internet, from the start up to and including
No Russian; the missions after it were checked by bots only, and nobody has played the whole campaign through together yet.
Since v0.5.0 the project also got: split screen (one process, two client contexts, an own compositor), a Settings > Enhanced page in the game's menu,
a developer console, FSR 1, FSR 3 and DLSS upscalers, one 32-bit archive for the older 32-bit game and the iw4x-sp client, and, as an experiment
(off by default, 64-bit), **the mod's own Direct3D 11 and Direct3D 12 renderers** in place of the game's Direct3D 9 back end (see "What we changed").
The older COD-MOD campaign co-op pack only runs on the 32-bit build that the 2026 update
replaced, and players who tried it found it rough.

## Existing work

- **COD-MOD 3.223 campaign co-op pack** (2020). A `iw4sp.hk` DLL ("Call of Duty -
  Singleplayer Modification", built 2020-09-16) loaded by a renamed 1.0.159 exe
  (`iw4sp_codmod.exe`), plus `zone/custom/x_coop.ff` (campaign script changes),
  `a_coop_models.ff`, `z_customanim.ff` and `spdata/x_core.iwd` (menus). Distributed through a
  Steam guide with a mega.nz pack and Hamachi, host + 1 client
  ([Steam thread](https://steamcommunity.com/app/10180/discussions/0/3087772148451672664),
  2021-10, comments to 2025-11; a 2023 comment reports a mission that freezes while loading).
  The DLL source is [FreeTheTech101/cod-mod](https://github.com/FreeTheTech101/cod-mod)
  (momo5502, 223 commits, last 2014-12, no license file): `code/PatchMW2_Coop.cpp` only
  re-enables the Spec Ops co-op netcode over direct IP. The campaign logic is in `x_coop.ff`,
  author unknown. Its `trainer.gsc` differs from the game's in about 40 lines: player 2 is
  teleported to a fixed spot and gets weapons at the pit; nothing for cutscenes, restarts or
  mission end. Logs from a 2026-07 run with this pack: a crash loading The Hornet's Nest,
  whole-level restarts, missing Spec Ops end screens, lobby time-outs. It cannot run on the
  64-bit build (32-bit exe, 32-bit zones).
- **iw4x-sp** (AlterWare): singleplayer client for the 1.0.159 build; no co-op
  ([install guide](https://forum.alterware.dev/t/iw4x-singleplayer-install-guide/383)).
- **IW4x** ([iw4x/iw4x-client](https://github.com/iw4x/iw4x-client)): open-source multiplayer
  client, not the campaign.
- **Modern Warfare 2 Enhanced** ([stxlvn/mw2_enhanced](https://github.com/stxlvn/mw2_enhanced), GPL-3.0-or-later (MIT up to v1.7.5), v1.8.0, formerly mw2_coop, [Nexus Mods](https://www.nexusmods.com/codmw2/mods/99)):
  this project, for the 64-bit build (an archive for the older 32-bit game and the iw4x-sp client too).

## How the game works (for co-op)

- **The 2026 update made the game 64-bit**, content included: every zone in `zone/<language>`
  keeps the `IWffu100` header and version `0x114`, but its asset list holds 8-byte pointers.
  32-bit mods and tools (COD-MOD, iw4x-sp, widescreen fixes) stopped working. The exe is
  wrapped in SteamStub (`.bind` section holds the entry point); `.text` is not encrypted.
- **Scripts** (GSC) are plain text stored as zlib rawfiles inside the zones: scanning an
  inflated zone for `name\0` followed by a zlib stream extracts them without a full asset
  parser, on 32-bit and 64-bit zones alike.
- **The singleplayer exe carries a 2-player co-op netcode** (Spec Ops): `listen`, `connect`,
  `coopLaunch`, Steam lobby invites, `coop_*` dvars. It is **lockstep**: the client also
  compiles and runs the level scripts (`sv_running 1` on both), so every script change must be
  identical on both machines. Handshake seen on the wire: `coopConnect` → `coopAccept`
  (carries the map) → `coopAcceptAck` → bandwidth test → `coopLaunch <map>` → `coopLoaded`;
  `fast_restart` on the host sends `coopRestart` to the client.
- A Spec Ops level is a campaign map with a different level script. Loading a campaign map
  as the co-op map (`coop_mapName`) works; `maps\_load` then sets up `level.player2`, and
  `maps\_coop` brings the downed/revive system. The lobby sets `specialops 1`, which sends
  campaign scripts down their Spec Ops branches, so a mod has to make `is_specialop()` false
  for campaign maps.
- **What closes the door without a code mod:** command-line `+set`/`+exec` are ignored,
  `config.cfg` only applies `set`/`seta`/`bind`, the console does not open, console output and
  file logging are compiled out, loose GSC files are not read, a second instance quits
  (PID file `<game dir>\__iw4sp`), and `listen`/`connect` need Steam logged in plus the
  DemonWare online state. A `winmm.dll` proxy is loaded from the game folder and opens all of
  it.
- **Co-op scripts see few dvars:** in a co-op session GSC `getdvar` goes through
  `SV_GetDvarCoop`, which returns the real value only for dvars flagged with one of
  `0x20c4` and folds name and value into the co-op validation checksum. Dvars made with
  `set` or by script read as "" — including `start`, so level start points do nothing in
  co-op unless the flag is set on both machines.
- **Retail `Scr_Error` drops its message** and only longjmps out of the failing script
  thread; runtime script errors are invisible unless the function is replaced. A failing
  script can be found anyway: the VM's live code position and the callers' saved positions
  are in memory, and `Scr_GetFunctionHandle` maps function names to offsets in the program
  buffer until `Scr_EndLoadScripts` frees its table (mw2_enhanced hooks it and logs
  `file::function +offset` stacks; RVAs in NOTES.md).
- **The revive system (`maps\_coop`) assumes Spec Ops:** it reads the flag
  `special_op_terminated`, which only `maps\_specialops` creates, and kills a player who
  bleeds out (Spec Ops then fails the mission). In the campaign the flag has to exist and be
  set when the level ends.
- **Local-player builtins break lockstep:** some builtins only work on the machine's own
  player (seen: `GetPlayerIntelIsFound`); on the client the host's player is not local, so
  the script fails on one machine only. (`GetLocalPlayerProfileData( "autoAim" )` in
  S.S.D.D. ran on both machines without an error.)
- **Saves and progress:** in a co-op session the game writes no save; campaign records are
  local-player profile data. A level start point (`start` dvar) is the progress unit that both
  lockstep machines can share.
- **Next mission:** `ChangeLevel()` does nothing in co-op (its exit handler skips gameMode
  "so"), the party is inactive in a level and the client ignores a second `coopLaunch`; each
  machine has to start the next map itself the way the lobby launch does.
- **Dvars a level sets and reads back** read as "" in co-op (same getdvar filter): Team
  Player's `newintro` turned an SP-only intro back on that unlinked the player from the opening
  scene. Values a script sets are equal on both machines, so they can be made readable.
- **Turrets:** a second `turret UseBy( player )` after `EnableTurretDismount()` takes a player
  off; handing a turret from one player to the other in a single server frame crashed both
  machines, over three frames it works.
- Function addresses (RVAs) with what they do are in [NOTES.md](NOTES.md) and in
  `src/game.h` of mw2_enhanced.

## What we changed

All in [Modern Warfare 2 Enhanced](https://github.com/stxlvn/mw2_enhanced) (latest release v1.8.0 of 2026-12-18; an install archive with `winmm.dll` and the `mw2coop` folder, separate archives for the 32-bit game, DLSS and the character looks, hosting and joining in the game's menus, no `.bat` launchers; the full change list is its [CHANGELOG.md](https://github.com/stxlvn/mw2_enhanced/blob/main/CHANGELOG.md)):
- `winmm.dll` proxy that checks the build, runs console commands from a file, watches dvars
  and memory, logs co-op packets and script runtime errors.
- Script loader replacement (`Scr_AddSourceBuffer`): own scripts plus load-time patches of the
  game's script text, so the mod never ships game scripts.
- Co-op campaign framework (`_mw2coop.gsc`): campaign mode in a co-op session, player 2
  regrouped with player 1, weapon and first-person hand sync, checkpoints as level start
  points, restart at the checkpoint when both players are down or one bleeds out, mission
  end. S.S.D.D. patch: checkpoints, ammo and ending for both players. Patches to
  `maps\_coop` (revive) and `maps\_intelligence` (no intel in co-op) for the campaign.
- Saved progress: the host keeps mission and checkpoint in `mw2coop\progress.txt`;
  `mw2coop_continue` resumes there, and the host sends the client the start point in an
  out-of-band packet next to `coopLaunch`, so both machines start at the same point.
- Script errors logged with GSC call stacks; crashes logged with the faulting RVA; builtin
  method tracing for QA.
- Next mission: each DLL launches it (`mw2coop_launch_map`); test god mode (`mw2coop_god`).
- Vehicles: player 2 takes a free seat of player 1's vehicle (`_mw2coop::seat_partner_in_vehicle`,
  a named squadmate can give up his seat); Team Player turret for whoever boards first, seat
  swap by holding Use, ride end and crash for both, Shepherd's scene for both; Wolverines!
  opening and closing Humvee rides.
- Joining by address: `mw2coop_party_join` stands in for the Steam lobby step that activates
  the client's party (QA and console joins run it before `connect`; the in-game join does the same).
- QA-only helper to pair two copies on one Steam account: a shifted XUID (`!xuid_add`; the host
  ignores a `coopConnect` from its own XUID). No shipped launcher uses it.
- In-game co-op menus (the `.bat` launchers are gone): host lobby with mission select and access
  (open, Steam friends, password), a list of games on the network, join by address or Steam
  invite, an in-game Windows Firewall popup and UPnP port forwarding for the host.
- Third-person bodies: the game only has `coop_body_*` player models in the Spec Ops zones, so the
  DLL loads a level's Spec Ops zone (or one with the same uniform) with it in a co-op session.
  Loose Ends' loadout still has an unfinished Infinity Ward co-op branch that asks for ghillie
  suits no zone has (red placeholder bodies); patched to the forest uniform.
- Asset pools: Just Like Old Times plus a body zone overflowed the 1350 `loaded_sound` pool. Each
  pool is a free list (`{ head; entries[n] }`, a free entry points to the next), so the DLL links
  650 more entries in front of it before the first co-op level loads (pool sizes rva `0x3bf930`,
  pool pointers rva `0x3bfe00`, the asset alloc that raises "Exceeded limit" rva `0xeee30`).
- Set pieces since the last write-up: Takedown's car (each ducks on his own key), The Only Easy
  Day's SDVs, surfacing and stealth kill, Cliffhanger's climb (per-player icepicks and catch) and
  snowmobiles, No Russian's elevator and ending (Makarov shoots both), Second Sun's crash, ISS and
  falling helicopters, Endgame's knife fight (whoever strikes first plays it; up to v1.7.7 the other was
  stunned and watched, since v1.8.0 he sees it through Price's eyes, below), Endgame's boat (first aboard drives, the other lies at the bow across from
  Price on a body with Price's boat animations and shoots where he looks; Price keeps his side).
- Loose Ends, Shepherd's betrayal (v0.3.1-alpha): both players go through
  the ending as Roach, held on his view with no bodies or names of their own (Ghost's drag while
  fighting on his back, the LZ, the body toss, the fire). Shepherd's shot hits both; player 2's
  screen then goes black until the bodies are thrown, and both go in the one throw (only Roach's
  and Ghost's bodies are seen). COD-MOD left player 2 out of this scene.
- v0.3.1-alpha also: every mission intro (the title on black) holds both players, not just player
  1; UPnP finds the router on a PC with several network adapters (the search leaves from the
  adapter of the internet route).
- v0.4.0-beta: the test god mode was on in every lobby session since v0.3.0-alpha (it was on
  unless a dvar said "0", which only the removed `.bat` launchers set); now only when the host
  sets it. Both players play the difficulty the host picks: the popup only latches
  `g_gameskill` and `g_gameskill_player_1/2` (`devmap` applies the latch, `coopLaunch` does not),
  and the level start set each player's from his own profile (party member data), so the DLL
  hooks `profile_difficultySave` (each popup button runs it), sends the pick with `coopLaunch`,
  and `_gameskill`'s `updateGameSkill()` takes it in co-op. Recruit had no time between downs:
  the first down broke `maps\_coop`'s down handling. Downs and revives no longer reset a scene's
  threatbias and attackeraccuracy. Mission tour fixes: No Russian crew look (crew mesh on the
  co-op skeleton) and line of fire for both, Cliffhanger's ledge death, an outright death fails
  the mission, partner seats and spots (Gulag, Blackhawk, UAZ, surfacing, Second Sun starts,
  Burger Town), Exodus' laser designator to one random player, intros only on a mission's first
  start.
- v0.4.5-beta: checkpoints in every level (the section a start point begins is reached: the
  level's section functions in `handle_starts`, else the last new flag of a start point's start
  function or its section handler; forward only, never a developers' start); a lobby switch for
  friendly fire (on by default; off gives the partner's damage back in full, since
  `g_friendlyfireDamageScale 0` still leaves 1 per hit); each player's campaign records written
  to his own profile; the Predator's zoom only on the pilot's screen (a DLL thread restores
  `cg_fov` on the other machine: `setClientDvar` drops the co-op session); Team Player's seat swap
  hint; player 2's own flare in Whiskey Hotel, as COD-MOD gave him.
- v0.4.7-beta (from a two-player playtest on two PCs, see NOTES.md "Playtest 2026-10-23"): saves
  per playthrough (`mw2coop\progress\save_<n>.txt`, its players by an id in `mw2coop\player.ini`
  and their Steam IDs; a save picker in the host menu; starting with someone new asks: continue,
  add him to the playthrough, or a new game). Whoever reaches a checkpoint first, the other is
  brought to him; a checkpoint keeps where it was reached (Cliffhanger's `start_c4()` places
  nobody, a restart there put both back at the cave). Five level endings went on to the next
  mission only from the default start ("DEVELOPER: END OF SCRIPTED LEVEL"), and a co-op checkpoint
  is a start point: No Russian, The Enemy of My Enemy, Second Sun (two) and Whiskey Hotel now go
  on. Cliffhanger: the weapon sync took and gave the climbers' ice picks (player 2 fell off the
  wall); the climb plays the easy rules in co-op; any fall from the first wall goes back to the
  bottom; player 2's own spots across the gap and at the bottom were inside the rock, he uses
  player 1's now; one Soap for both catches; the helicopter ending starts when either player gets
  there (it waited for player 2 to get off his snowmobile, which nobody does); 250 health on the
  snowmobiles. A session recorder writes both players' positions, buttons, weapons, damage and
  the allies to `mw2coop.log`.
- v0.5.0-beta (see NOTES.md "v0.5.0-beta (2026-10-25)"): the scenes that were scripted for the level's player
  alone now play for two: the Gulag's cellblock rope (both rappel in turn) and the evacuation rope to the Pavelow
  (each clips on with his own use key), Just Like Old Times' opening rappel (whoever hooks up first rappels and
  kills the guard, the other rappels after him), Escape from Favela's big jump over the gap and the chopper's rope
  ladder (the first to leap starts it, the other catches the same rope), the escape little bird of The Only Easy Day.
  The playtest's reports: Cliffhanger's stealth for both, the snowmobile seen whole by the partner and the rider
  in his own body (the co-op body's mesh on Soap's skeleton, so the level's AI driving animation fits; the DLL
  makes that model in memory), the partner seeing the climber's body instead of four arms, upright ice picks in
  both hands; S.S.D.D.'s gates close once both are through (`GetEntArray` by `script_flag` finds nothing in this
  build: the triggers are now picked by class); Team Player's seat swap by either player; a Password row in the
  lobby. The Russian game gets Tektur and Fira Sans Condensed instead of one generic font. The host's packets are
  accepted only from the partner, the QA command file only if present at start, the log rotates at 5 MB.
  A 32-bit build for the older game ships as a separate experimental archive (`mw2coop-v0.5.0-beta-x86.zip`).
- S.S.D.D.: both start inside the range's sandbag bay, where COD-MOD puts its two players (v0.3.0-alpha put
  player 1 inside the bay's back wall, where he could not walk); each takes his own rifle and pistol off the
  table (another lies there until both have one; holders near it keep full ammo so they cannot
  pick it up as ammo) and his own frags. COD-MOD let only one player take the rifle.
- Enemies: the engine already lets AI pick either player (QA `targets` on Loose Ends: 151 and 129
  of 918 enemy samples on players 1 and 2). Level scripts that send enemies at `level.player`
  (spawner favourite enemy "player", player seekers, attack triggers, 16 level scripts) now pick
  the closest player still up; scenes that hide the player from enemies (`ignoreme`) and a
  level's `attackeraccuracy` / `threatbias` for the player cover both, and `setthreatbiasgroup`
  is mirrored to player 2. COD-MOD had no fix here (only `ignoreme` and health hacks). No
  Russian: straying and grenades count for either player; a blown cover kills both.
- v1.8.0, the character looks add-on (`mw2coop-looks-<version>.zip`, 64-bit only): a catalog of every head and body of the game
  (140 and 171) and the 11 first-person hands of the campaign's loadouts; the code is in the mod's `winmm.dll` and does nothing
  without the catalog. A level holds only its own mission's models, so the first mission after the install loads each source
  mission's zone once, copies what the catalog names into the add-on's own zones (`mw2coop\looks\cache`, about a minute) and
  unloads it; each later level loads those zones before it starts, so both PCs of a network game begin it with the same assets. A
  fitting room at a mission's start (the host's lobby row: off, once a session, or each mission, which adds the weapons) lets each
  player pick with his own keys or pad; the pick is taken from the commands of the lockstep frame, so both PCs dress the players
  alike, and the catalog is part of the join check. The view glides to the character's face on the head row and shows empty hands on
  the hands row; nobody can fire or switch weapons in the room. QA: room scenarios in split screen (18 room and 8 scenario checks)
  and on network pairs (22 checks on each PC, the games' state hash equal), with a fresh cache, a built one, and only one PC building.
- v1.8.0, Endgame through Price's eyes: the player who strikes Shepherd plays Soap's scene; the other is out from the strike until
  Shepherd's monologue, then, from the moment Price stands to tackle Shepherd, his view rides Price's eye tag (`tag_eye`) until the
  credits. Soap is drawn for him as a stand-in body (on his back in the sand, propped on an elbow, crawling to the revolver, then the
  scene's own Soap); the floating first-person arms with the knife and the striker's co-op body are hidden from him. A scene made for
  one player can give the second player another character's eyes instead of a witness spot. QA: network pairs on the 32-bit game
  and on iw4x-sp, 52 checks passed on each, the games' state hash equal. Open: while Price lies knocked down, that view shows
  mostly sky.

### The mod's own Direct3D 11 / 12 renderers (v1.0.0, experimental)

Findings that are useful for other games on a D3D9 engine (details in the project's `docs/native-dx-plan.md`):
- The game's own back end can be replaced function by function: the mod hooks the engine's device calls, decodes the render-state words the engine builds for its draws, and issues the same draws through a Direct3D 11 or 12 layer that only two files touch (the rest of the mod uses an `nat_*` / `nd_*` API; the Direct3D 12 copy is the same sources compiled with a symbol prefix, so both live in one DLL).
- Differences from Direct3D 9 that each cost a bug: a render target change must reset the viewport and scissor (blur and downsample passes drew into a corner: "solid colour flash"), the half-pixel offset of the viewport, alpha to coverage must not touch blended alpha-tested draws (with the game's default 2x anti-aliasing a menu's soft smoke became hard patches), depth textures that D3D9 reads as hardware shadow maps, and the engine's own 2D passes that must be drawn at the output size when the picture is upscaled.
- FSR 3 / DLSS on a native renderer need three things from the engine: the jitter in the world matrix (injected where the engine uploads its constants), a readable copy of the depth, and motion vectors (the camera's from the matrices, the moving objects' and the weapon's by a block search between the two frames); both stay ignored on DirectX 11 and lower.
- Profiling found two plain mistakes: a debug `getenv` called twice for every draw (half of the render thread with FSR 3 on) and one synchronous upload buffer plus GPU wait per mip level of every texture on Direct3D 12 (20000 per level load, 18 s); batching them through a persistent upload buffer made the Direct3D 12 load as fast as Direct3D 11. A sampling profiler of the render thread (instruction pointer every 2 ms) was enough to see both.

## QA

- `tools/qa_pair.sh <scenario>` in mw2_enhanced starts a host and a client copy, connects them,
  launches the mission and runs a scenario from `_mw2coop_qa.gsc` on both machines.
- Runs on 2026-10-20, S.S.D.D., host and client, no script errors on either machine in any
  of these:
  - `intro`: two players, campaign mode, player 2 next to player 1, same weapons, player 2
    gets the rifle with player 1 (6/6 PASS).
  - `restart`: checkpoint reached, player 2 down (not dead), both down, `coopRestart`, level
    back at the checkpoint, players up (all PASS).
  - `end` (start point `end`): mission end reached, next mission `roadkill` found and saved
    as progress.
  - `resume @continue`: host starts with `mw2coop_continue`, client with no start point;
    both start at the saved checkpoint `bullet_penetration`.
  - `end` after the transition fix: both machines load Team Player and exchange `coopLoaded`.
  - `god`: heavy damage downs neither player.
  - Wolverines! `ride`: player 2 seated in the opening Humvee, together while driving, both
    out together.
  - Team Player `rkintro`, `board`, `rideend`, `turret`: see the list above (both in Shepherd's
    scene; first to board is the gunner, the convoy waits, swap and swap back; ride end and
    crash for both; turret hand-over).
- 2026-10-21, host and client, no script errors on either machine:
  - S.S.D.D. `pickups`: rifle (player 2 takes it, another lies there, player 1 takes his, the
    drill goes on), `frag` (both take frags from the box), `pit` (pistol the same way), both in
    the sandbag bay on the floor: all PASS.
  - Endgame `boat`: 14 PASS (boarding, driver, passenger across from Price, his body's gun
    follows his view, Price keeps his side through the level's 4 position triggers, 30 s ride).
  - `spawn` with weapon and threat checks on S.S.D.D., Team Player, Cliffhanger, No Russian,
    Takedown, Wolverines!: 9/9 PASS each; Just Like Old Times loads and spawns (PASS). The other
    levels were not rerun on this build (the 2026-10-22 tour below covers their start points).
  - `look` on Loose Ends: both bodies in the forest uniform on both screens (screenshots).
- Bots press real buttons (since v0.3.1-alpha): a scenario asks for a press with
  `press( player, "activate", ms )` and that player's own machine runs the key binding
  (`mw2coop_bind +activate`), so Use or Forward reaches the server in his input like a key press.
  `+activate` and `+forward` are no console commands in this build, which is why queuing them
  did nothing before. Runs on 2026-10-21, host and client, identical results on both:
  - `buttons` on S.S.D.D. and Whiskey Hotel: each player walks forward on a Forward press, the
    server sees his Use button and not the other player's: all PASS.
  - S.S.D.D. `pickups` with real input: both take the rifle and the pistol off the tables with
    one Use press each, both walk up to the frag box with Forward and get 4 frags: all PASS.
  - Found with it: player 1's place in S.S.D.D.'s sandbag bay was inside the bay's back wall
    (Forward moved him 0 units), and the level intro (`maps\_introscreen`) held player 1 only:
    player 2 walked and took a pistol under the title. Fixed: both stand where COD-MOD puts its
    two players (player 1 on the left place by the bags, player 2 on the level's start), and
    every intro holds both players.
  - 2026-10-22: `bay` on every range start (default, `timed_ads`, `bullet_penetration`, `frag`):
    both inside the sandbags, not stuck; `introfreeze`: under the title a real Forward press moves
    neither player and both walk afterwards on S.S.D.D., Whiskey Hotel, The Hornet's Nest and
    Exodus (on Takedown, No Russian and The Only Easy Day both ride something under the title:
    not checked); `pickups` (all three starts), `buttons`, `takedown`, `oilrig`, `dcemp`, `intro`:
    all PASS.
  - 2026-10-22, Loose Ends `betrayal` (start `ending`, god mode off): the ending runs to the
    mission's end (113 s), both players at Roach's place and held all through, nobody down,
    Shepherd's shot hits both (health down to 2): all PASS; screenshots of player 2 in the drag,
    at the LZ and at the body toss.
  - Real key input (through the key bindings) runs in `buttons`, `pickups`, `introfreeze`, `bay`,
    `look` and the tour's walk check. The older set-piece scenarios (`ride`, `takedown`, `oilrig`,
    `dcemp`, `boat`, `climb` and others) still move players by script (positions, angles,
    notifies, velocity pushes); nobody has checked those set pieces with real input.
- 2026-10-22, level tour (QA `tour`, god mode on): every start point of a level in turn, both
  players up, together, not stuck, a real-input walk, player 1 sent to the two nearest triggers,
  frames from both screens. All 19 levels, 192 sections (17 levels and 179 sections in the first run,
  Whiskey Hotel and the Museum later that day); per-level results and what each FAIL
  was in [NOTES.md](NOTES.md). Run on the mod's main of that day, before v0.4.0-beta, not rerun
  on the release DLL.
- 2026-10-22, v0.4.0-beta (god mode off where it matters): `god` (default on in QA, off without
  the dvar: both downed at 2 health), `downs` (Recruit: before the fix 4 FAIL and the script
  error on both machines, after all PASS), `sceneskill` (threatbias 777 and attackeraccuracy
  0.123 kept through a down and a revive: before 4 FAIL, after all PASS), `skill` (host picks
  through `profile_difficultySave`, client profile on Regular: picks 3, 0 and 2 give the level
  and both players 3, 0 and 2 on both machines). The release DLL from the archive: `skill` with
  3 and `god` with god mode off, 0 script errors.
- 2026-10-19: `intro` ended the session at the rifle hand-out ("no viewmodel set for player
  0"); fixed by setting player 2's first-person hands.
- Earlier run (no QA script): both copies in S.S.D.D. in co-op for about 110 s, the client
  sees the host's player model with its name tag; the host plays the intro scene, the client
  does not.

- 2026-11-13, after v1.0.0 (fixes released in v1.0.1), two copies on one PC:
  - `failwalk` (new): both players walk and turn before a forced failure and again after the restart from the checkpoint; reproduces issue 22 (player 2 ignored after a restart: the server kept his old command time) and passes after the fix.
  - Re-runs of the scenarios behind three open reports on the current build, all pass: held weapons and weapon switch on the estate (issue 13), Cliffhanger stealth for player 2 (issue 14), the boat checkpoint (issue 16). The reporters have not confirmed yet.
  - Offline: the game's IWNet / Steam sign-in check no longer stops the split screen lobby, host or join (issue 21). Tried with the connection faked off in the test copy, not on a PC that is really offline.
  - A release archive of each build was extracted over a test copy and run for 100 s in a split screen session: no crash.

### A desync from an uninitialized engine value (v1.7.3)

A player's report (issue 34, 1.7.0 over Steam): The Gulag's helicopter fly-in went out of sync about 43 s in every time, the resync's
checkpoint loads failed until the game called the two permanently out of sync, and at the landing the client stayed in the
helicopter. Two copies of the 64-bit game
reproduced it: every network pair diverged at level time 42950. Found step by step, each step logged on both PCs and compared frame by
frame (the mod's `netwatch.c`, all off by default):
- The additions to the game's own state hash, per frame: the first one that differed was a script value of the drones around the camp.
- The game's random number draws, per frame: from that frame on the client drew two more, in `_mgturret::burst_fire_unmanned`.
- A QA scenario that puts script values into the hash through `GetDvar` (each turret's fire state, target, the positions of its tags):
  the same target and the same tag positions on both PCs, but the client's turret began to fire a frame earlier.
- The turrets' engine state dumped at the start of each frame: equal on both PCs up to that frame.
- The engine's aim and fire state calls hooked and logged: the aim at the target failed alike on both PCs (the point was out of range),
  and the fire state still got the aim's output angles, which the aim writes only on success. The caller's stack slot held the
  address of the turret's data, an address in the exe's data that differs in each process (the 64-bit exe has ASLR, DYNAMICBASE and
  HIGH_ENTROPY): 26560.8 degrees on the host (not on target, no fire), 1.1e-18 on the client (on target, fire).

Refuted on the way: a per-player config dvar that caps the drones (`r_gulag_lessdrones`, made the same on both PCs anyway) and the
game's framerate smoothing. The fix fills the angles at the two call sites that pass such a buffer, before the call: the gun's own angles
turned by 180 degrees, so a failed aim never counts as on target, the same in both games. Two network pairs then went through the
fly-in in sync, with the client off the helicopter on both PCs. The 32-bit exe of the same game has no ASLR, so the leftover is likely
the same on both PCs there (not checked). The method is now a pitfall in
[desync-hunting.md](../../playbook/desync-hunting.md#pitfalls).

The release smoke of 1.7.3 found a second fix that had never worked: 1.7.1 let a failed `Present` of a minimized window through, but a
minimize and restore run showed that the failure (`0x88760872`) comes in the first frame after the restore, when the window is no longer
minimized. Test a filter by making its failure happen, not only by starting the game with it.

### A borderless device shows what exclusive full screen hid (v1.7.4)

The mod's "borderless full screen" option creates the game's Direct3D 9 device windowed instead of exclusive. Two things the game
did to its full screen window had never shown: it created the window at `vid_xpos` / `vid_ypos`, its place in windowed mode, and
with `WS_EX_TOPMOST` (64-bit: the window parameters at rva `0x10d9a`, `CreateWindowExA` at `0x140011033`). Exclusive full screen
moves the window over the monitor and is minimized when it loses the focus, so neither mattered. With the borderless device the
owner saw a strip of the desktop above the game after playing in a window, and Alt+Tab showed the Windows cursor but not the
other window. The fix moves the window to the adapter monitor's corner and drops `WS_EX_TOPMOST` when the device is made windowed.
The QA launcher had hidden the first bug: it writes `vid_xpos 0` / `vid_ypos 0` into every test copy's config, so the check sets
`vid_xpos 120` / `vid_ypos 80` and restarts the renderer. The second is checked by handing the foreground to a small window the
way Alt+Tab does and reading which window is under its middle: the game on 1.7.3, the small window on 1.7.4 (64-bit and 32-bit).
When a mod turns exclusive full screen into a borderless window, check the window's place and its topmost style.

### A redirect that waits for identification leaves a window (v1.7.4)

On the iw4x-sp client the mod turns the main menu's Multiplayer into a start of IW4x. It did so only once it had identified the
game, 3 s after the game's window appeared, because its menu hooks need the identified build. A tester clicked Multiplayer in
those first seconds; the client's own action ran: `iw4x-sp.exe` starts `iw4mp.exe` next to the game with `CreateProcessA` and
quits, and Steam's `iw4mp.exe` opened Steam's multiplayer. The fix hooks the client's import of `CreateProcessA` from `DllMain`,
before the game runs, and turns a start of `iw4mp.exe` into a start of IW4x's launcher. One trap: the client loads `iw4sp.exe`
over its own image, so the PE headers at the image base in memory are the game's; the client's import table has to be read from
`iw4x-sp.exe` on disk. QA puts `+startMultiplayer` on the game's command line, which runs the action before the mod has
identified the game, with a stand-in `iw4x.exe` that writes a file when started; the test never lets the official multiplayer
start. A build of the released source started the stand-in 2.5 s before identification; the build without the hook did not, and its log ended
like the tester's. When a mod redirects a menu action, install the redirect before the first frame the player can click.

### An overlay hooks whatever the slot holds after a Reset (v1.7.5)

A tester on the 32-bit iw4x-sp client, with the borderless option off (exclusive full screen), minimized the game in split screen
for about ten minutes and restored it: a black screen, then the game closed. The log ended with the mod's "nested Present" warning
and `0xc00000fd` (stack overflow) 4 s after the device `Reset`. The mod hooks `Present` and other methods through the Direct3D 9
device and swap chain vtables, takes its hooks out around a `Reset` and, up to 1.7.4, put them back right after it. The Steam
overlay (`gameoverlayrenderer.dll`) hooks the same functions another way: a jump written into the first bytes of the function the
vtable slot points to, and about a second after a `Reset` it hooks `Present` again in whatever function the slot points to then.
That was now the mod's own hook. The overlay's saved original became the mod's hook while its older jump in d3d9's `Present` stayed,
so d3d9's `Present` -> overlay -> mod -> d3d9's `Present` went round until the stack was gone. A diagnostic build that logged the
stack and the first bytes of the hooked functions showed the overlay's frames on the stack and its `E9` jump at the start of the
mod's hook, 1 s after the `Reset`. The fix puts the mod's hooks back 4 s after a `Reset`, on top of the overlay's, as the mod
already did after a renderer restart.

The test needs a real lost device. A minimized game in exclusive full screen loses it only when another process takes the
foreground, and a script's `SetForegroundWindow` is refused by Windows' foreground lock unless a lone Alt key press comes first;
then the taskbar gets the focus and the game is restored. The 1.7.4 release crashed that way at the first restore (32-bit iw4x-sp,
split screen); builds of the fixed source went through 1 reset (32-bit) and 3 resets (64-bit) without a nested `Present` and kept
drawing the split screen. When a mod hooks Direct3D next to overlays and must re-hook after a `Reset`, wait until the overlays have
re-hooked, then hook on top.

### A mode flag that outlives its lobby (v1.7.5)

A tester pressed Special Ops' "Two players online" and got a split screen lobby; the next try worked. The mod keeps a split screen
flag while its split screen lobby is open and clears it once the lobby's party has been gone for 3 s (its menu tick runs every
250 ms). The game's own online button does not go through the mod's host path, which resets the flag, so an online lobby opened within
those 3 s was taken for a split screen one: its title, and its Start started a split screen game. The fix puts a command that ends
the leftover split screen state in front of the button's own menu script (a copy of the button's handler set with one more handler
first); the Join buttons call it too. One test opens the online lobby 0.7 s after the split screen one was left: the fixed build
opens an online lobby, and the same run with the drop taken out (a mutation) starts split screen. A second test drives the real
buttons with menu key presses (Down three times, Enter about 2.3 s after the split screen lobby closed): the 1.7.4 release marks the
lobby split screen, and the fixed 64-bit and iw4x-sp builds open the online lobby, also from the 1.7.5 release archives. When a mode
flag has a grace period, end it on every path into another mode, the game's own buttons included.

### Lockstep on a bad link: what got lost (v1.7.6)

Both PCs run the level from the same commands, and the joining player's PC waits for the host's frames. Network pairs on simulated
bad links (S.S.D.D., 40 one-frame clicks of the partner, 80 s runs) found three things that a normal link never shows:
- **Clicks.** The game packs the joining player's input so that two lost packets in a row lose what was pressed in them, and while
  his PC waits for a late host frame nothing he presses is run. Each packet now carries the input of the last four (`cl_packetdup 3`,
  `coop_maxPacketUserCmds 32`, a few kB a second), and buttons pressed during a wait are pressed right after it. A far, lossy link
  (160 to 260 ms round trip, 3% loss): 35 of 40 shots before, 40 after; bursts of loss as on bad Wi-Fi: 35 before, 40 after.
- **A jerky picture.** The waiting PC stopped, then ran everything that had piled up at once, with nothing kept in reserve. It now
  keeps two game frames (0.1 s) in reserve, up to a third of a second while the waits go on, and catches up by running a little
  faster: on the far link 63 jumps of more than 60 ms before, 1 after. Half a second of round trip with 8% loss stays unplayable;
  there it is the host that waits.
- **Settings.** The host sent the difficulty, friendly fire and other settings in one packet as the mission starts, and nobody
  answered it. When it was lost, the partner's game started without them and the two games went apart. The host now repeats it for
  7 s and the partner's game waits for it; a test switch loses the first n copies.

In a lockstep mod, a one-shot packet that nobody acknowledges is a desync waiting for a lossy link; give the test a switch that loses it.

### Two games apart from the first frame had different files (v1.7.6)

A player's report: S.S.D.D. out of sync from its first frame, every time. The mod's network watch loaded the shared checkpoint
again and again and advised a restart of the level, and neither can help. The two logs listed different objects: that player's copy
of the mission had no gates on the Pit's course, the partner's had them. On iw4x-sp the old COD-MOD pack's leftover
`spdata\x_core.iwd` replaces the objects of three missions (two gates of S.S.D.D. among them) and some weapons, and one of the two
players still had it. The mod had compared only its own files at the join. Now both PCs hash the mission's list of objects and its
scripts while it loads; when the games go apart and those differ, both players read that their files of the mission differ and no
checkpoint is loaded, and the mod keeps iw4x-sp from loading that file. When a lockstep desync starts at the first frame every time,
compare the game's content on both PCs before the netcode (now a pitfall in
[desync-hunting.md](../../playbook/desync-hunting.md#pitfalls)).

### A moment that was never set (v1.7.6)

Issue 37: a loud buzz on both PCs of a Steam game, only with the mod. The push-to-talk voice's test tone and the talk key's 200 ms
tail compared Windows' millisecond clock with a moment that was never set, 0. The clock minus 0 reads as a negative 32-bit number
while Windows has been up between 24.9 and 49.7 days, and such a PC sent its partner a 440 Hz tone every 40 ms from the session's
start until the game closed. Sleep and the shutdown of Fast Startup do not reset that clock, so many players' PCs are in that range;
the test PCs were not. A moment that was never set now counts as passed. The test moves both PCs' clocks 24.9 days ahead: the 1.7.5
code sent the tone both ways from the launch on, the fix sent nothing until the test asked for the tone. Test a mod's time
arithmetic with the clock past 2^31 ms.

### Relayed packets read on another socket (v1.7.7)

Issue 38: in a session through Steam, the partner was dropped from the host's lobby at the load of every next mission. Reproduced with
two copies whose direct packets were blocked, so that the session went through Steam's relay: the partner never reached the end of the
first mission, and the game ended his session after 10 s. The game reads more than one network socket in each frame, and the mod
handed a packet that came through Steam to whichever socket was read first after it arrived; the game throws away packets that come
on a socket other than its connection's. The host's frames went missing (that first mission ran at half speed), and at a mission's
end the host, already loading the next one, no longer sent the last frames again, so the partner waited for them in vain. Packets
through Steam now come only on the game's own socket, and after a rejoin the host's relayed packets are no longer dropped for the
first 3 s. When a mod feeds relayed packets into a game's netcode, deliver
them where the game's own read would have found them, and test the relay path with the direct one blocked (now in
[networking-steam-spacewar.md](../../playbook/networking-steam-spacewar.md#messaging-rules-learned-the-hard-way)).

### Loading other missions' zones leaves their names in use (v1.8.0)

The release check installs each archive on a fresh copy. With the 1.8.0 looks archive, both PCs of a network pair crashed on
Wolverines!, the first level, with "exceeded maximum number of script strings": the level's scripts load right after the add-on's
first build, which loads and unloads the source missions' zones. A count after each zone's unload showed why:
- While a zone is loaded, the asset database's lookups mark some of its entries in use (byte `+0x11` of the 24-byte asset entry;
  33 to 1,416 entries per zone).
- The zone's unload (`DB_UnloadXZone` with default assets created) leaves default stand-ins under those names in zone 0, and
  `DB_FreeUnusedResources` keeps the stand-ins marked in use, with the script strings of their names, until the next level's
  `DB_ReleaseXAssets`.
- About 4,300 entries and 4,700 strings stayed: about 11,600 script strings in use after the build, 6,929 before it, and the
  level's scripts loaded on top of that overflowed the table.

The fix notes which entries the database's hash chains hold before each source zone loads (64-bit: the chain heads are a
`uint16[37000]` at rva `0xa78720`) and, before the unload, clears the in-use byte of every entry added since: 6,816 strings after
the build. The script string table (rva `0x1568280`, 65,536 entries of {status and next, previous}; an entry is used when its status
has bit `0x30000`) was counted before and after each step. QA on Wolverines!: network pairs with a fresh cache, a built one and only
one PC building (each way), and the split screen: no crash, every room check passed, the games' state hashes equal. When a mod loads
another level's assets to copy from, count the engine's shared tables after it unloads them, and run the release check on a fresh
install so that the first-run work is part of it.

## How to play

See the [project's README](https://github.com/stxlvn/mw2_enhanced). Both players copy `winmm.dll` and the `mw2coop` folder from the
[v1.8.0 release](https://github.com/stxlvn/mw2_enhanced/releases/tag/v1.8.0) archive (or from [Nexus Mods](https://www.nexusmods.com/codmw2/mods/99)) into the game folder; the host picks Campaign -> co-op, the partner joins from
the list, by address or by Steam invite; on one PC: Campaign -> Split screen. For the character looks (64-bit game), both players also
unzip `mw2coop-looks-v1.8.0.zip` into the game folder.

## Known issues

The project's [README](https://github.com/stxlvn/mw2_enhanced#known-issues) keeps the full list; the ones that matter here:
- Nobody has played the whole campaign through together yet; two people played the story up to and including No Russian, the rest and the scenes added since v0.5.0 were checked by bots on two copies.
- Slow motion shows on both screens, whoever triggers it (one game clock for both PCs).
- Checkpoints: bots fail every section of every campaign mission and check that the level starts again with both players up and together (all pass); a restart goes to the level's own checkpoint, which is sometimes the section before the one you died in. Not tried by two people.
- Rarely (once in about a hundred mission loads, 32-bit build) both PCs hang right after a mission starts; the stacks point at the graphics driver, not proven.
- Split screen: tested with bots, screenshots of both halves and simulated gamepads, not with two real gamepads or by two people; Xbox pads through XInput, PlayStation, Switch and 8BitDo pads through SDL 3; no second keyboard; the second player can only pause.
- The character looks add-on: 64-bit game only; in a network game both PCs need it; the first mission after its install loads about a minute longer, once. Checked with bots, not played by people.
- Endgame through Price's eyes: while Price lies knocked down, the second player's view shows mostly sky.
- Co-op and split screen without internet (LAN, direct IP): fixed in v1.0.1 (issue 21), checked only with the sign-in faked off, not on a really offline PC.
- The mod's own DirectX 11 / 12 renderers and the upscalers are experimental: bot-checked on 8 campaign maps each, not played by people; DLSS has not run on a real card; on the tested laptop FSR 3 does not beat the plain native resolution in speed.
- Steam overlay plus Discord overlay together crash after the game recreates its graphics device (both hook the same Direct3D 9 calls); turn one off.

## Next steps

- Play the campaign through together end to end, and the newer scenes with two people.
- Split screen with two real gamepads and two people; DLSS on a real card.
- The native renderers: play missions on them, then decide whether to make one the default.
- The looks add-on on the 32-bit game; a better view for the second player while Price is down in Endgame.
- Check whether MW3 (2011) `iw5sp.exe` carries the same co-op netcode.
