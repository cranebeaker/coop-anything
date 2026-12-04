# Call of Duty 4: Modern Warfare (2007)

| | |
|---|---|
| Engine | IW 3.0 (closed; id Tech 3 derived), 32-bit, GSC scripts |
| Versions tested | Steam app 7940, build 2737681, English. `iw3sp.exe` 3,035,136 bytes, SHA-256 `7aec4e2e3fa9ed188809d09fc08149c9024f6208e2f296149ffd0fc90757a2ed` (SteamStub-wrapped, PE timestamp 2007-11-15). Co-op runs on [IW3SP-MOD](https://gitea.com/JerryALT/iw3sp_mod) v4.1.5: its `iw3sp_mod.exe` (3,248,640 bytes, SHA-256 `eded51ac28c261fcb0e8c66d0294847323f53e3c6d8f2d2a21750d535f1daa6b`, no SteamStub) with the mod's own `game.dll`. Release zip v4.1.5 SHA-256 `94f07553b3b2b037dc424aa6bd439ca098a4bce833111a29ce06d3ae02774ec7`. Windows 11. |
| Projects | [Call of Duty 4: Modern Warfare Enhanced](https://github.com/stxlvn/cod4_enhanced) (cod4_enhanced, GPL-3.0, alpha); [cod4-coop-campaign](https://github.com/simowment/cod4-coop-campaign) (alpha, no licence); [CudCampaign](https://github.com/vicking20/cudcampaign) (early test build, GPL-3.0, built on KisakCOD) |
| QA level | automated (bot pairs on two game copies on one PC: a survey of all 21 missions from their start, scripted checks of the reworked scenes, checkpoints, reloads, resync; never played between two real PCs) |
| Last updated | 2026-11-30 |

## Where things stand

**Early alpha, no release yet; test builds of the newest code are the rolling [nightly](https://github.com/stxlvn/cod4_enhanced/releases/tag/nightly) pre-release** (built by GitHub Actions on every code change, tested only by compiling it), or build from source. Two players play the campaign together
in lockstep: both PCs run the whole level and only the players' input crosses the network, the way MW2's Spec Ops co-op
works, so the world, the AI and the scripted scenes are the same on both screens. Hosting and joining go through the game's
menus (a lobby, a list of games on the network, an address). Every mission loads and runs for two with the state hash equal on
every tick (21 of 21 in the last survey); missions with their scenes reworked for two so far: F.N.G., Crew Expendable,
The Coup, Blackout, Charlie Don't Surf, The Bog, Hunted, Death from Above, Shock and Awe, All Ghillied Up,
Ultimatum, All In and Game Over (details below). In the other missions the scripted scenes still follow player 1. Checkpoints
are taken for both players, live apart from single-player saves, and a session can continue from the last one. All of it ran
in automated tests with two copies on one PC; the first report from players on two real PCs came in on 2026-12-03
(issue 1, see QA).

## Existing work

- **Call of Duty 4: Modern Warfare Enhanced** (cod4_enhanced, [github.com/stxlvn/cod4_enhanced](https://github.com/stxlvn/cod4_enhanced),
  GPL-3.0, started 2026-11-24, last push 2026-11-30, made with Co-op Anything). A fork of IW3SP-MOD's `game.dll` (C++, IW4x
  layout) that adds a second player to the single-player server and a lockstep session; the co-op scripts and load-time
  patches of the game's GSC live in the same repo. Sister project of [Modern Warfare 2 Enhanced](../modern-warfare-2/README.md),
  whose design it follows.
- **cod4-coop-campaign** ([github.com/simowment/cod4-coop-campaign](https://github.com/simowment/cod4-coop-campaign), created
  2026-11-07, release v0.2.11 on 2026-11-21, one author, **no licence**: read only). 2-4 players, **dual simulation**: each PC
  runs the whole campaign, a `d3d9.dll` proxy syncs events over UDP (host relay, reliable ordered events, 20 Hz poses) and
  wires the compiled-out GSC file builtins as a script bridge; one GSC module per mission decides shared and personal moments;
  puppets, down and revive, checkpoints from the host, kills synced by ID; a PowerShell launcher with join codes and UPnP
  (UDP 28970), AI bots, custom skins. Its README lists the limits of the design: AI simulated separately on each PC (positions
  drift), remote gunfire cosmetic. Targets the retail 1.0 `iw3sp.exe` (3,017,216 bytes), not IW3SP-MOD, so its address table
  does not apply to the build above (the code addresses differ by 0x390-0x5a0).
- **CudCampaign** ([github.com/vicking20/cudcampaign](https://github.com/vicking20/cudcampaign), GPL-3.0, release 0.3.4 on
  2026-10-09). A patch to KisakCOD's single-player exe: the host runs the campaign and every guest replays the host's inputs, up
  to 32 players over a LAN, a virtual LAN or a small relay; join mid-mission, respawn beside a partner, a wave mode. Its own
  README calls it an early test build that can desync or disconnect over the internet. Its build script clones
  `github.com/SwagSoftware/KisakCOD`, which is no longer reachable (next item), so building it from source needs another copy
  of KisakCOD at the pinned commit (inferred from the script, not tried).
- **KisakCOD** (`github.com/SwagSoftware/KisakCOD`), the source reconstruction of CoD4: **blocked on GitHub since 2026-11-13**
  by an Activision DMCA notice ([github/dmca 2026-11-12](https://github.com/github/dmca/blob/master/2026/11/2026-11-12-activision-publishing.md)).
  cod4_enhanced names it as a reference used while reading the engine (function names, PM_LASTSTAND in MP's pmove, the cgame's
  entity drawing); its repo mentions KisakCOD only in the credits and in three code comments.
- **IW3SP-MOD** ([gitea.com/JerryALT/iw3sp_mod](https://gitea.com/JerryALT/iw3sp_mod), GPL-3.0): a single-player client mod
  (raised asset limits, gamepad, mods menu, GSC extensions, ImGui), no co-op. It ships its own `iw3sp_mod.exe` plus
  `game.dll`; its in-game updater would replace a forked `game.dll`, so cod4_enhanced does not register it.
- The hub had nothing on CoD4 before this write-up (directory, `games/`, issues and PRs checked 2026-11-24 and 2026-11-30).

## How the game works (for co-op)

Observed on IW3SP-MOD 4.1.5's `iw3sp_mod.exe` unless marked otherwise.

- **No multiplayer base in single player.** The SP server is single-client: `client_t` has `frames[1]`, `netchan_t` only an
  outgoing sequence, snapshots go from server to client in memory. Unlike MW2 (Spec Ops: a two-client SP server with its own
  netcode) there is nothing to switch on; the MP exe has netcode but no actor AI, so the campaign cannot move there.
- **A second client fits into the SP server** with a handful of patches: `svs.clients` and `level.clients` moved to arrays of
  two, `level.maxclients` and the entity count raised, the second client connected after `ClientConnect(0)` and spawned at a
  free spot near player 1. Savegames then need the client index checks widened (`WriteField1: client out of range`).
- **Lockstep on top** (the IW4 Spec Ops design re-implemented): the host sends frames of both players' usercmds and reliable
  commands; both PCs step the server only with a frame in hand, compare a state hash every tick, run a load barrier per level
  life and wait for a stalled PC. Anything that ran on a real-time clock had to move to simulation time: the death reload
  (`g_deathDelay`), the mission-failed reload, the level exit, the briefing (`pregame` menu, which pauses `SV_Frame`).
  `g_gameskill` is read only and comes from the host's launch message.
- **The SP cgame draws nothing for `ET_PLAYER`** (the case returns at once), so the other player's body is a script model with
  the allies' character models and the AI's animations, moved every server frame; the native snapshot code hides each PC's own
  body from itself.
- **Server commands go to client 0 only.** 19 player-targeted senders are inlined with a "client 0 only" branch, and the SP
  client reads client 0's reliable buffer whatever player it shows: player 2 never got weapon switches, offhand changes, prints
  or menu notifications, and the partner's client ran player 1's. Fixed by routing the marked senders per PC; configstrings and
  the level's sound commands stay on client 0.
- **Scripts.** GSC text loaded from the fastfiles; a hook on the asset lookup in the script loader changes the text before it
  compiles, in a co-op session only (the text has CRLF line ends). Many scripts assume `level.player` and
  `getent("player","classname")`; most fixes are per-player versions of the level's own functions. The script variable pools
  are fixed (child pool 65536 entries, `ushort` indices): One Shot, One Kill ran out while compiling with the co-op modules
  until the debug, createfx menu and arcade mode scripts were replaced by empty stubs in co-op.
- **Replacing whole functions.** IW3SP-MOD has a GSC builtin `ReplaceFunc(<function>, <function>)` (IW4x style: the VM
  runs the second wherever the first is entered) and replaces 17 game functions with it in its own `scripts/<map>/*.gsc`
  `main()`. A replacement made from a GSC `main()` survives a death reload (observed), but a savegame loaded into a new level
  runs no `main()`: the compiled scripts come back with the save, and not one script is read from the fastfiles (observed:
  `coop_resume` read 0 scripts through the script loader hook and the co-op scripts ran). cod4_enhanced therefore registers
  its replacements from native code by name (`Scr_GetFunctionHandle` + `scrVarPub->programBuffer`) after every compile of a
  level's scripts, the savegame path included.
- **Saves.** `G_WriteGame` builds `save\<name>.svg` under `players/profiles/<profile>/` (one format string, one caller);
  autosaves go to `save\autosave\`. The last save's name is the archived dvar `sv_lastSaveGame`, which the main menu's "Resume
  game" (`loadgame_continue`) loads. The save list in the menus is not recursive, so a `save\coop` folder never shows in single
  player's list. The game's own checkpoint checks (`_autosave.gsc`: health, ammo, threat, player state) look at `level.player`
  only.

Address map (IW3SP-MOD 4.1.5 `iw3sp_mod.exe`, Ghidra), for the next agent:

| What | Address |
|---|---|
| `svs.clients` (imm patch) / `level.clients` | 0x5C6A6C / 0x4B9922, 0x4B9928, 0x4B994A |
| `G_InitActors` call (maxclients) / entity count | 0x4B9967 / 0x4B99D2 |
| `ClientConnect(0)` call / `ClientSpawn` in `G_LoadLevel` / spawn point call | 0x5C6647 / 0x4BA53A / 0x4A62C1 |
| Death reload: dead-client check / arm / real-time timer | 0x4A3D1B / 0x4A6050 / 0xE19878 |
| `GScr_MissionFailed` (reload arm call) / `level.missionFailed` | 0x4D3080 (0x4D30CB) / 0xE19904 |
| `GScr_ChangeLevel` / level exit Cbuf (tail JMPs) | 0x4D2ED0 / 0x4B9DC0 |
| Briefing: menu type (5 = pregame) / `UI_PlayerStart` | 0x1E209B4 / 0x565330 |
| `player_die` / `G_Damage` (12 stack args) | 0x4ADF60 / 0x4AE5E0 |
| `SV_GameSendServerCommand` | 0x5C7F00 |
| Script text hook (asset lookup in the script loader) | 0x54A653 |
| Script variable allocators (parent 32768 / child 65536) | 0x54E940 / 0x54EA10 |
| Save name format push / profile path builder / `FS_Rename` | 0x4FAE0D / 0x532A40 / 0x577C30 |
| Load: save name copy / `G_LoadGame` / menu save list | 0x5C4CB0 / 0x4FB3C0 / 0x5661C0 |
| Savegame client index checks / `G_SaveMainState` client loop | 0x4C327C, 0x4C36B6 / 0x4C4BC6 |
| IW3SP-MOD's "the player" pointer (`g_clients`) | 0xE0DA00 |

## What we changed

cod4_enhanced, in the order it was built (code in `src/Components/Modules/Coop/` and `cod4coop/scripts/maps/_coop*.gsc`):

- **Session and lockstep**: a second player on each PC, frames of usercmds and reliable commands, hash every tick, load barrier,
  "waiting for the other player", the next level for both, the host's difficulty for both. Test: pair runs from the first day
  (30 % packet loss both ways: 886 ticks, hash bad 0).
- **Menus in MW2 Enhanced's layout**: "Two-player online" and "Join a game" on the main menu, a lobby with Ready and Start, back
  to the lobby with a reason when a session ends.
- **Bodies** with stances, movement, firing, reloads, throws, ladders, mantling, jumps and deaths; **nicknames** over the head.
- **Last stand and revive** in the IW4 Spec Ops style (pistol, bleed-out by difficulty, hold Use next to the partner); health
  regen and the start kit for player 2.
- **Engine fixes for two**: player 2 fires triggers, room in the actor pool for the second sentient, per-player HUD, hints,
  vision sets and saved dvars, entities shown on one PC only, the enemies' threat bias groups for both, the server commands
  above. Bots measured that the AI shoots both players (7 hits on player 1, 13 on player 2 in 40 s on War Pig, `bog_b`).
- **Missions reworked for two** (rules taken from MW2: every scene gets its version for each player, waits always have a time
  limit): Gaz's range with two stations and a watermelon each; Crew Expendable's container, explosion, slow run, helicopter
  jump and fast-rope; The Coup (the partner is a captive too and watches through the host's camera); Death from Above with two
  gunners, one per gun; stealth in Blackout, All Ghillied Up and Ultimatum judged per player; the dog takedown for both;
  Charlie Don't Surf's ride and rope; The Bog (a Javelin each, the rush punishment hits whoever ran ahead, the ZPU's C4
  detonator is the planter's and does nothing while the other player is in the blast, the final building's guns pick the
  nearer player, the tank briefing waits for both, then brings the late one after 30 s); Blackout and All In with a rope each;
  Hunted (the partner flies in on a seat of their own; after the crash Price pulls player 1 up and Gaz pulls player 2 up,
  Price's animation on a second anim origin; a second G36C at the crash site; every "is the player seen?" test of the quiet
  parts looks at both players; the enemies the game sends after player 1 go after the nearer player; the cellar door and the
  AC-130 strike zones per player); Shock and Awe's Sea Knight; Game Over's truck and bridge.
- **Checkpoints and saves for two** (MW2 Enhanced's design): the game's own checkpoint, taken on both PCs in the same frame, only
  when every player passes the health, ammo, threat and player checks and nobody is down; co-op saves in
  `save\coop\` (format string patched while a session loads), single player's `sv_lastSaveGame` kept aside and put back, so a
  session never overwrites a single-player save and "Resume game" keeps loading the player's own game. Each commit records a
  tag (`<map>_<time>`) in `save\coop\progress.txt`; "From the checkpoint: <mission>" in the host's menu (console `coop_resume`)
  makes both PCs load their own copy when the tags match, and Start stays closed when they do not. A desync makes both PCs load
  the last common checkpoint (same tag, at most twice per checkpoint, 15 s apart).
- **Checkpoints, second pass** (2026-11-30, commit f5f1020):
  - The saves at a level's start count as checkpoints now. One is the engine's own, `sv_saveOnStartMap`, which `G_WriteGame`
    logs as "Start Level Save". The other is a "levelstart" autosave that many levels make a few seconds in. Neither was
    recorded before, so after a level change "continue" led back into the previous mission.
  - Each checkpoint records the hash of the co-op scripts it was taken with. The game refuses a save made with other
    scripts, so after a mod update the host's menu offers "Mission from the start: <mission>" instead.
  - The scripts hand each player's body to `game.dll` through dvars, and those are not in a save. The body's loop now sets
    them again every frame (below).
- **A save for each playthrough** (2026-11-30, commit 938338c; MW2 Enhanced's design):
  - Each playthrough keeps its own folder, `save\coop\<key>`: its saves, autosaves and `progress.txt`. The key is 8 random hex
    digits the host makes at Start, and `coopLaunch` carries it, so both PCs keep their copies under the same name. Playing
    with another partner never overwrites a playthrough. `progress.txt` also lists the partners who played it.
  - The game has no player ids (no Steam here). The partner's lobby ping lists the playthroughs it holds, each as the key and
    the tag of its last checkpoint. The host continues a playthrough from its checkpoint only when both PCs hold the same key
    and tag; otherwise Start reads "your partner did not play this save" (or "has another checkpoint").
  - Host menu: "From the checkpoint: <mission>" is the newest playthrough. When the partner's list shows that the partner never
    played it, the lobby moves to the newest playthrough the partner holds. "Pick a save..." lists the newest four as
    "<mission> - <partners>", and a pick stays. New campaign, Continue and Mission select start a new playthrough.
  - After a session ends (lost connection, a player who left), the host's lobby stays on that playthrough, from its last
    checkpoint.
  - Checkpoints from before this change sit in `save\coop` itself and show up as one more playthrough. A console `coop_host`
    without a key saves there too.
- **Bugs the tests found** (all fixed and re-tested):
  - After every death reload, resync or level change no client command of either PC ran (weapon switches, grenades, key
    presses for scenes) until the new level's command numbers passed the old ones: the client's reliable numbers start again
    with each level life, the "newest executed" counter did not. Test: 10 of 10 commands after a death reload, 6 of 6 after a
    level change.
  - A second desync in one session was never reported (the "first bad tick" was kept across level lives).
  - The ambient sound triggers ran for `level.player` whoever touched them: player 2 in one raised a script error that stopped
    every script (developer 1).
  - The per-player checkpoint check divided by player 2's `maxhealth` 0 on a dev start that saves at once.
  - One Shot, One Kill never loaded in co-op (script variables, above).
  - A crash on a level change while the partner's name tag was shown.
  - After "continue from the checkpoint" in a new game process, each player saw their own body's model around the camera and no
    nickname over the partner (Shock and Awe): the body dvars were unset after the load. In The Bog they were set; why is unknown.
  - The level's start saves were never recorded as checkpoints (above). The script function patched for it, `_autosave.gsc`
    `beginningOfLevelSave`, has no caller.
- **Script patches as data** (reviewers found GSC inside C++ string literals hard to read): the text patches moved from a C++
  table into one file per game script, `cod4coop/patches/<script>.patch` (`@find` / `@find all` / `@with` / `@end`, format in
  the repo's [patches README](https://github.com/stxlvn/cod4_enhanced/blob/main/cod4coop/patches/README.md)). The logic of
  the long patches moved into the co-op modules, so most patches are one line calling a module function. Six patches that
  took over a whole game function became `@replace <function> <maps\module::function>` (above). Four rules still run in code
  on every script: the player lookup, attacker checks, threat bias groups and the developer script stubs.
  `tools/qa/check_patches.py` checks the patch files without the game: the format, and that every co-op function a patch
  calls exists (CI runs this). Given the game's scripts dumped by a test run, it also checks every anchor. The session
  handshake compares a hash of the co-op scripts and patch files (line ends left out: a Windows git checkout has CRLF, the
  archives LF), so a partner with other files is refused with a message.

## QA

- **Harness**: the mod's `CoopQA` module runs a script of console lines in the game (`wait`, `waitlevel`, `waitdvar`, `waitmenu`,
  `logdvar`, `coopqaset` = a dvar set on both PCs through the frames, bot modes for player 2, teleports and probes per mission).
  A PowerShell runner (`tools/qa/` in the repo) makes the test copies from the Steam install, starts one or two of them side by
  side (windowed, ports 28960 and 28961), collects `coop.log` and `console.log`, prints every `SCRIPT ERROR` line, checks that
  the real install was not written to and lists the save files per copy. The step files of every test are in `qa/`
  (282 files); [qa/README.md](https://github.com/stxlvn/cod4_enhanced/blob/main/qa/README.md) says how to set it up and run it.
- **Survey of all 21 missions** (each from its start on two copies, frames and player distances at 5, 20 and 45 s), last run
  2026-11-30 on commit 5217b73 (`game.dll` SHA-256 `f0b2aae9...8fc6`): 21 of 21 loaded and ran, no script errors on either PC,
  state hash bad 0 in every run (893 to 935 ticks compared), the real install untouched, the profile's single-player saves
  unchanged over the 21 co-op missions. Earlier the same survey passed on 6c2b7bc and 33916ba.
- **Scene and system tests**, latest results: `save_down` (checkpoint waits while player 2 is down, commits after the revive,
  the death reload loads it on both), `arm_reload` (Charlie Don't Surf's checkpoint after the ride, both on the ground after
  the reload), `resume1/2` and `lobby_resume` (continue from the console and from the lobby), `lobby_nocp` (different tags keep
  Start closed), `resync` and `resync2` (two forced desyncs in one session, two loads of the last common checkpoint),
  `reload_cmds` and `level_cmds` (client commands after a reload and a level change), `solo_save1/2` (single player's last
  save survives a co-op session, "Resume game" loads it), The Bog's `bog_rush`, `bog_zpu`, `bog_bldg`, `bog_end`. All PASS.
- **The script patch rework** (2026-11-30, commit c0ee253, patches as data and `@replace`, above). The 85-pair run used the
  build before the last three fixes. The tests those fixes touch were re-run on the final code: `rf_*`, `rad_se`,
  `sniper_load`, the One Shot, One Kill survey, `save_down`, and `wrong_files` with CRLF line ends on one PC.
  - Before and after the move, every script the game compiled was dumped over the 21-mission survey, old build against
    new: 90 of 90 patched scripts byte-identical.
  - Then the full regression ran: the survey and every scene test, 85 pairs. All exited 0 on both PCs, with no script
    errors and state hash bad 0.
  - It found one real regression. One Shot, One Kill's co-op radiation module was no longer loaded once its patch became an
    `@replace`. Fixed, and re-run with a new test, `rad_se`.
  - New tests, all PASS:
    - `rf_native`: an `@replace` holds in a new level and after a death reload.
    - `rf_resume`: it holds after "continue from the checkpoint" into a new level.
    - `wrong_files`: a partner whose copy has one patch file changed is refused with a message.
  - The lobby tests passed again.
  - `check_patches.py` on the game's 594 scripts: 179 of 179 anchors found exactly once, 7 replacements, PASS.
- **Checkpoints, second pass** (2026-11-30, commit f5f1020; all exit 0 on both PCs, state hash bad 0):
  - `resume_view` logs the body dvars right after a load and takes a frame on each PC. Before the fix, on Shock and Awe the
    dvars were unset and both frames showed the player's own body. After it they are set from the first simulated frame
    and the frames are clean.
  - `lobby_old` and `coop_resume` with a checkpoint from older scripts start that mission from its beginning, with no load
    error. `lobby_resume` and `lobby_nocp` still work.
  - Surveys record both start saves, with the same tags on both PCs. `level_cmds` moves the checkpoint to Crew Expendable's
    start, and continuing from that save works.
  - Also re-run: five more surveys, `cs_rope`, `save_down`, `arm_reload`, `rf_resume`.
- **Playthroughs** (2026-11-30; every pair exit 0 on both PCs, state hash bad 0, no script errors). The runner moves the
  partner's save folders aside to stand in for another partner.
  - `pt_new`: New campaign makes a key that both PCs use. The level-start checkpoints are recorded in it on both PCs, each
    naming the other player as a member.
  - `pt_other`: the partner has no co-op saves at all. Start is closed with "your partner did not play this save". A new
    campaign then makes a second playthrough. The first playthrough's files on the host are byte-identical afterwards.
  - `pt_back`: the first partner again. The lobby moves from the newest playthrough, which this partner does not hold, to
    the one it does, and both PCs load it.
  - `pt_pick`: a pick from the list stays after the partner joins, and both PCs load it. The first run picked the checkpoint
    from before playthroughs, in `save\coop` itself.
  - `pt_pick` again with 10 newer playthroughs on the partner's PC: the picked one is older than the 8 the ping lists, and
    Start still opens.
  - `back_cut` and `back_hquit`: after each session end the lobby stays on the session's playthrough, and the next Start
    loads its checkpoint on both PCs.
  - `lobby_old` with the newest playthrough's checkpoint from older scripts: "Mission from the start", and the lobby stays
    on that playthrough because the partner has played it. The first run moved to another playthrough that could be loaded,
    so the rule became "move only when the partner never played it".
- **Hunted** (2026-12-04, commit a144350; every pair exit 0 on both PCs, the partner's state hash bad 0, no script errors).
  - `hunted_intro`: the partner rides the Blackhawk on a seat of their own. The seat was picked from frames of four
    candidates: one was outside the cabin, one faced the door frame, one was inside Price. After the crash, Gaz reaches the
    partner 3.5 s after Price reaches player 1 and pulls them up. The spot beside player 1 was moved to the flat side
    after the first frames showed the partner lying in a bush. A second G36C lies at the crash site.
  - `hunted_action`: a dev start puts the partner 56 units from player 1; the partner's single shot in a quiet part sets
    the level's "player interruption" (the game listened to player 1 only).
  - `hunted_spot`: the field helicopter's spotlight finds the partner standing under it while player 1 lies prone.
  - `hunted_cellar`, `hunted_stinger` and `hunted_ac130` again: unchanged.
- **The first report from two real PCs** (cod4_enhanced issue 1, 2026-12-03). Four problems were reported:
  - Every mission was greyed out in the co-op mission select. The pages kept single player's unlocks, and the test profiles
    had Act I unlocked. Fixed in commit fba5701; `levels_open_one` sets the progress to zero first, and every act and
    mission is open.
  - The partner's targets were not covered with plywood. The second station was built from other targets of the level, and
    the map has its plywood and concrete target bases only at the first station. Fixed in commit ab61f63 (and the commits
    before it): the second station is now a copy of the first.
    - The targets, the plywood and the aim targets are brush models of the map. A script cannot spawn a
      `script_brushmodel`, which is a map-only class (KisakCOD `g_spawn.cpp`). A new script method, `coopclonebrushmodel`,
      does what the game's own `spawn()` does but gives the new entity the source's brush model index.
    - The copies are made in the level's `main` before the level lays the originals down, and moved the way the level
      moves the originals. The plywood copy keeps the original's `script_noteworthy`, so the level's own functions move
      both sheets.
    - The concrete bases are static models of the map, which no script sees. They were found by reading the world
      asset in game (`coop_smodels`, layout from KisakCOD) and placed again as script models.
    - The map's decorative bases in the second lane are hidden by setting their cull distance to 0, which affects
      drawing only.
    - `kh_cover` shows the targets raised on their bases at both stations and both sheets up. Player 2's burst through
      the sheet counts, and the copies are back after a checkpoint load.
    - `kh_range` and `kh_end` run again.
  - After F.N.G. the game was stuck on "Waiting for the other player". One cause found and fixed in fba5701. F.N.G.'s
    difficulty popup ran on the host's PC only. Cargoship's scripts then read 3 on the host and 1 on the partner. The
    partner got the host's difficulty only from the resent launch message, 1.5 s after the level's scripts had read it.
    - `kh_end` plays both ship runs, the debrief and the popup, picks Veteran, and goes on to cargoship. g_gameskill and
      level.gameskill are 3 on both PCs, and the hash stays equal.
    - `skill_cmd` checks that the commands still work outside a session. The first hook broke them; the lesson is below.
  - After re-hosting, the lobby was out of sync. Not reproduced; the reporter's logs are asked for.
  - `lobby`, `lobby_pw`, `lobby_resume`, `resume_view`, `save_down` and `rf_resume` passed again.
- Not covered: two real PCs over a real network (only loopback on one PC), a full campaign played through, the per-player hints
  in The Bog.

## How to play

Testers: take the [nightly](https://github.com/stxlvn/cod4_enhanced/releases/tag/nightly) archive (the mod alone, or `-full` with IW3SP-MOD 4.1.5) and copy it into a copy of the Steam game, or install IW3SP-MOD v4.1.5 into a copy of the Steam game, build cod4_enhanced (`tools\premake5.exe vs2022`,
then MSBuild `build\iw3sp_dev.sln` Release|Win32), copy `game.dll` and the `cod4coop` folder over it, start `iw3sp_mod.exe` on
both PCs. Host: main menu, "Two-player online", pick the mission. Partner: "Join a game", pick the host's game or type the
address (UDP 28960).

## Known issues

- Played between two real PCs only by one pair of testers so far (issue 1); NAT, latency and real packet loss are not
  tested by the bots.
- In the missions not yet reworked, scripted scenes follow player 1.
- The ambient sound follows player 1 on both PCs.
- In The Bog the grenade launcher and C4 hints show to player 1 only.
- Arcade mode is not available in co-op.
- An update that changes the co-op scripts or patches makes the older co-op checkpoints unloadable (the game refuses a save
  "saved with different script files"): the host's menu then offers that mission from its start. Single-player saves are not
  affected.
- Old playthroughs are never deleted by the mod (each holds a few MB of saves per mission played); "Pick a save..." shows the
  newest four.

## Next steps

- A session between two real PCs.
- The rest of the scene plan, next Death from Above's remaining parts (counters, fails, radio per player).
- Ambient sound per PC; per-player hints.
- Lessons that came out of this game: [playbook/lessons.md](../../playbook/lessons.md) items 102 to 114.
