# Call of Duty 4: Modern Warfare (2007)

| | |
|---|---|
| Engine | IW 3.0 (closed; id Tech 3 derived), 32-bit, GSC scripts |
| Versions tested | Steam app 7940, build 2737681, English at first and the Russian language set since 2026-11-25. `iw3sp.exe` 3,035,136 bytes, SHA-256 `7aec4e2e3fa9ed188809d09fc08149c9024f6208e2f296149ffd0fc90757a2ed` (SteamStub-wrapped, PE timestamp 2007-11-15). Co-op runs on [IW3SP-MOD](https://gitea.com/JerryALT/iw3sp_mod) v4.1.5: its `iw3sp_mod.exe` (3,248,640 bytes, SHA-256 `eded51ac28c261fcb0e8c66d0294847323f53e3c6d8f2d2a21750d535f1daa6b`, no SteamStub) with the mod's own `game.dll`. Release zip v4.1.5 SHA-256 `94f07553b3b2b037dc424aa6bd439ca098a4bce833111a29ce06d3ae02774ec7`. Windows 11; up to The Bog under GE-Proton 11-19 (2026-12-24, see QA). |
| Projects | [Call of Duty 4: Modern Warfare Enhanced](https://github.com/stxlvn/cod4_enhanced) (cod4_enhanced, GPL-3.0, [v0.1.6-beta](https://github.com/stxlvn/cod4_enhanced/releases/tag/v0.1.6-beta)); [cod4-coop-campaign](https://github.com/simowment/cod4-coop-campaign) (alpha, no licence); [CudCampaign](https://github.com/vicking20/cudcampaign) (early test build, GPL-3.0, built on KisakCOD) |
| QA level | automated (bot pairs on two game copies on one PC; on two real PCs a few missions, the newest on 0.1.3-beta) |
| Last updated | 2026-12-25 |

## Where things stand

**Newest release: 0.1.6-beta (2026-12-25)**; the first, 0.1.0-beta, came out on 2026-12-10. Two players play the campaign
together, over the network or in split screen on one PC. Both PCs run the whole level in lockstep and only the players'
input crosses the network, the way MW2's Spec Ops co-op works, so the world, the AI and the scripted scenes are the same on
both screens. All 21 missions load for two and have their scenes reworked; some scripted scenes may still follow player 1.
Everything was tested by bots. On two real PCs only a few missions were played (the newest evening on 0.1.3-beta), and nobody
is known to have finished the campaign with it.

0.1.1-beta fixed what the first players of 0.1.0-beta ran into (split screen above all). 0.1.2-beta added a developer
console and made the Russian game's text sharp. 0.1.3-beta fixes what an evening on two real PCs showed (player 2 pulled back
and his shots shown twice, an entity flood in Crew Expendable, F.N.G.'s range for two) and what a review of the whole mod
found. 0.1.4-beta fixes what the next evening showed (the AC-130 gunners hurting each other, the Stinger not firing, spots in
War Pig where player 2 got stuck, a T-pose, a downed player's shaking view) and gives each PC its own player's ambience.
0.1.5-beta lets each player choose a character and starting weapons in a fitting room, adds a first way through Steam without an
open port, makes both PCs agree on the checkpoint they reload, says in the chat what happened to the network game, and takes
"Waiting for the other player..." off the screen where nobody waits. 0.1.6-beta gives each player their own key hints, partner
markers and gamepad options, seats player 2 inside the truck in Game Over, and repairs two faults every release before it had: a
game that is not in English failed on its first mission at the very first start, and the options marked with `*` never took effect.
It also has a first script for Linux, and its archives are the first ones built and signed on GitHub. Neither 0.1.5-beta nor
0.1.6-beta is known to have been played on two real PCs, and the Steam way was tested with one account only. Both players need the
same version.

## Existing work

- **Call of Duty 4: Modern Warfare Enhanced** (cod4_enhanced, [github.com/stxlvn/cod4_enhanced](https://github.com/stxlvn/cod4_enhanced),
  GPL-3.0, started 2026-11-24, made with Co-op Anything). A fork of IW3SP-MOD's `game.dll` (C++, IW4x layout) that adds a second
  player to the single-player server and a lockstep session; the co-op scripts and load-time patches of the game's GSC live in
  the same repo. Sister project of [Modern Warfare 2 Enhanced](../modern-warfare-2/README.md), whose design it follows.
- **cod4-coop-campaign** ([github.com/simowment/cod4-coop-campaign](https://github.com/simowment/cod4-coop-campaign), created
  2026-11-07, release v0.2.12 on 2026-12-07, one author, **no licence**: read only). 2-4 players, **dual simulation**: each PC
  runs the whole campaign, a `d3d9.dll` proxy syncs events over UDP (host relay, reliable ordered events, 20 Hz poses) and
  wires the compiled-out GSC file builtins as a script bridge; one GSC module per mission decides shared and personal moments;
  puppets, down and revive, checkpoints from the host, kills synced by ID; a PowerShell launcher with join codes and UPnP
  (UDP 28970), AI bots, custom skins and emotes. Its README lists the limits of the design: AI simulated separately on each PC
  (positions drift), remote gunfire cosmetic. Targets the retail 1.0 `iw3sp.exe` (3,017,216 bytes), not IW3SP-MOD, so its
  address table does not apply to the build above (the code addresses differ by 0x390-0x5a0).
- **CudCampaign** ([github.com/vicking20/cudcampaign](https://github.com/vicking20/cudcampaign), GPL-3.0, release 0.3.4 on
  2026-10-09). A patch to KisakCOD's single-player exe: the host runs the campaign and every guest replays the host's inputs, up
  to 32 players over a LAN, a virtual LAN or a small relay; join mid-mission, respawn beside a partner, a wave mode. Its own
  README calls it an early test build that can desync or disconnect over the internet. Its build script clones
  `github.com/SwagSoftware/KisakCOD`, which is no longer reachable (next item), so building it from source needs another copy
  of KisakCOD at the pinned commit (inferred from the script, not tried).
- **KisakCOD** (`github.com/SwagSoftware/KisakCOD`), the source reconstruction of CoD4: **blocked on GitHub since 2026-11-13**
  by an Activision DMCA notice ([github/dmca 2026-11-12](https://github.com/github/dmca/blob/master/2026/11/2026-11-12-activision-publishing.md)).
  cod4_enhanced names it in its credits as a reference used while reading the engine.
- **IW3SP-MOD** ([gitea.com/JerryALT/iw3sp_mod](https://gitea.com/JerryALT/iw3sp_mod), GPL-3.0): a single-player client mod
  (raised asset limits, gamepad, mods menu, GSC extensions, ImGui), no co-op. It ships its own `iw3sp_mod.exe` plus
  `game.dll`; its in-game updater would replace a forked `game.dll`, so cod4_enhanced does not register it.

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
- **IW3SP-MOD replaces some of the game's script functions itself** when a level starts (its own `scripts/<map>/*.gsc`). A patch
  of the game's copy then does nothing, with no error: on Heat the minigun and the hints had to be patched in IW3SP-MOD's
  copies. If a patch "does not work", check which copy runs.
- **Characters of other levels.** Each mission's zone holds only its own characters, as assets a running level cannot use: a script
  can only set a model that was precached, a source zone brings a whole second world with it, and the game has 32 zone slots.
  What it takes to wear them anyway is under "Choose your character" below.
- **128 bones an entity.** The game adds up the bones of an entity's body, every attached model and the weapon, and ends the
  level over 128. 28 of the 61 bodies found have their head in them (82 to 105 bones); a second head of 50 to 64 on top of one is
  a crash.
- **A linked entity falls off its parent, with no message,** as soon as the bone it is linked to leaves the parent's models, for
  example when a head is taken off to put on another one.
- **Direct3D is created once before the player's config is read**: `Sys_DetectVideoCard` asks for the card's name. A DLL or a hook that
  sets itself up at the first `Direct3DCreate9` sees every saved setting at its default (observed; see "The game itself" below).
- **A menu holds 256 items.** With one more the game says "unknown menu keyword {" in its console log only and drops the whole menu.
  cod4_enhanced gives the parser an array of 512.
- **Two ways to set a dvar by name.** One is for string dvars only: into a bool or an int it writes the text's address, which reads as
  "on", with no error. The other goes by the dvar's type. The config file is written at a frame's end, so a change made in the same
  frame as `quit` is lost.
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
| `CG_CreateNextSnap` (its `DObjTransfer` call) | 0x42B1C0 (0x42B66C) |
| `clients[0].skelTimeStamp` (bone cache) / client DObj map | 0x86954C / 0xFC2C30 |
| First-person weapon models / their handles | 0x6F7C88 / 0xFC3D30 |
| `RB_SwapBuffers` (its `Present` call) / `SV_MapRestart` / ragdoll bodies | 0x5FF450 (0x5FF464) / 0x5C4B20 / 0xFC6398 |
| Server command runs the prepared frame (inlined `SV_WaitServer`) / frame stepper | 0x5314C0, 0x5305DC / 0x5C8360 |
| `ai_corpseCount` read by `G_RunFrame` (pointer) | 0x4BB284 (0xDCF778) |
| Model lighting sizes, per view (`R_InitModelLightingGlobals`) | 0x616281 |
| Effects' buffer (`R_InitRenderBuffers`) / its vertex count in the two draw calls | 0x5DA700 / 0x624661, 0x624738 |
| Effect pieces, where `FxSystem::elems` is set / saved (`FX_Save`) | 0x4713F7, 0x462ACC / 0x47480 bytes |
| Own images' hash table / its place search | 0x1D35F58 / 0x600A40 |
| `DB_BeginRecoverLostDevice` / the loader's wait | 0x45B180 / 0x45B630 |
| Text glow: the loop over the copies / the table of their shifts | 0x5FE9C6 / 0x6C2B34 |
| `R_HW_SetSamplerState` / the table that decodes sampler codes | 0x618B10 / 0x1DA84F0 |
| `DB_LoadXAssets` / `DB_AddXAsset` / `DB_LinkXAssetEntry` | 0x45B990 / 0x45B5F0 / 0x45B2A0 |
| Zone table (0xA0 each) / zone count / the asset list being loaded / its current entry | 0xAC3000 / 0x9438F4 / 0x8F8CF4 / 0x8F8E48 |
| `Load_Texture` (its one call) / `SND_SetData` call in `Load_MssSound` | 0x600F90 (0x44C13E) / 0x44AC72 |
| `G_ModelIndex` / `level.initializing` | 0x4ECEA0 / 0xE18E40 |
| Holding a level: script time in `G_RunFrame` / think loop's entity call / `ClientThink_real` call | 0x4BB077 / 0x4BB1C8 / 0x4A3D81 |
| `G_SpawnEntitiesFromString` call / the map's entity string | 0x4B9A55 / 0xF7896C |
| Start picture's file name (`Sys_CreateSplashWindow`) | 0x595EC4 |
| `Sys_DetectVideoCard`'s `Direct3DCreate9` call (before the config) | 0x594DB2 |
| Set a dvar by name: string dvars only / by the dvar's type | 0x589720 / 0x589790 |
| Menu items: the parser's array / its two uses / its limit | 0x12A461C / 0x572788, 0x574FEE / 0x572FE6 |
| `R_SetFilmInfo` (its last jump) / `R_UpdateColorManipulation` | 0x5D30D0 (0x5D31E4) / 0x5D2EF0 |
| Sun shadow map: creation / clears / viewport / scissor | 0x615770 / 0x5DA5D1, 0x5DA5F7 / 0x6392EB, 0x639310 / 0x639190 |

## What we changed

Code in `src/Components/Modules/Coop/` and `cod4coop/scripts/maps/_coop*.gsc` of cod4_enhanced.

### The session

- **Lockstep**: a second player on each PC, frames of usercmds and reliable commands, a state hash every tick, a load barrier,
  "waiting for the other player", the next level for both, the host's difficulty for both. A desync makes both PCs load the last
  checkpoint both hold.
- **Menus in MW2 Enhanced's layout**: "Two-player online" and "Join a game" on the main menu, a lobby with Ready and Start, an
  optional password, a list of games on the network.
- **Bad connections.** Three faults came out of runs through a relay that adds delay, loss and a thin line:
  - Clicks were lost (2 of 40 shots ran on the worst profile). Each PC now counts its presses, and the host adds the missing ones
    to the frames: 40 of 40.
  - Resending everything every 30 ms used 170 kB/s at a 190 ms round trip. Deltas and fewer resends: about 24 kB/s. At
    1 Mbit/s and 90 ms the game ran at 63 % speed before and 100 % after.
  - The partner's picture stood still 69 to 70 % of the time, then jumped. A cushion that grows with the waits: 7 %.
- **Player 2 pulled back** (0.1.3-beta). On two real PCs the partner's own moves snapped back and his shots showed twice. Two
  causes, both measured in bot pairs through the relay:
  - The engine makes one command per picture and keeps the last 64. At 800 frames a second that is 80 ms, less than the round
    trip, so the partner's prediction lost its own moves. Commands are now merged into one per 16 ms of game time.
  - Each PC draws the other player a little ahead of the last frame, so a player who walked into the other collided with a body
    that was not where the server had it (the host's prediction was 4.7 units off). Now each player's commands meet the other's
    body where that player's PC drew it, for those commands only; both players stay solid. Host misses of its own prediction
    went from 10 and 3 per run to 0, the partner's to about half. What is left: a soldier's push (the server pushes, the
    prediction cannot know). The misses counted in rides were false: a player linked to a vehicle is not predicted, and the
    counter skips him since 0.1.4-beta. A ride through the worst relay profile showed no step back mid-ride.
  - Merging commands lost a Stinger shot (0.1.4-beta): the press went into the next command, which already asked for the next
    weapon, so the game put the launcher away instead of firing. Commands with another weapon or offhand byte are no longer
    merged: both players fired in all 7 test runs after, 12 of about 26 runs missed a shot before.
  - A stall of the link stopped the game; now it slows to half speed for up to 300 ms instead.
- **Rejoin.** When the link breaks or a game error stops the mission, both PCs land in the lobby and go on from the last
  checkpoint after 5 seconds. A game that crashed asks at its next start, within 30 minutes, whether to go on.
- **The host's pause menu** (0.1.1-beta). "Last Checkpoint" and "Restart Level" ran on the PC where they were clicked only, and
  any server command on the partner's PC, the pause menu's difficulty row too, stopped the game for both. The host's restart now
  goes through the frames; the partner's only shows a line.
- **A new partner gets the host's checkpoint** (0.1.1-beta): the lobby offers to send the save file (3.1 MB, 0.74 MB packed, checked
  by SHA-256). The game loads a save as raw memory, so the receiving player has to agree first.
- **Getting connected**: a Windows Firewall check with a fix popup, UPnP port forwarding while hosting, co-op messages taken only
  from the partner's address.
- **Through Steam** (0.1.5-beta, first version). The game of 2007 has no Steam code, so the mod loads Valve's 32-bit `steam_api.dll`
  itself (flat exports, no SDK header; pinned as in [the Spacewar page](../../playbook/networking-steam-spacewar.md)) and runs as app
  480, only once a co-op menu is used. A Steam friend is an address of 240.0.0.0/5 made from the account number, and only the four
  places that send or receive a packet know about Steam; the lobby, the session, the save transfer and the voice do not. Joining
  asks the network and the friends who are in the app, lists a host that answers both ways once by its real address, and marks
  a row found through Steam only with `[Steam]`. Sessions are accepted from Steam friends only.
- **Who gets in** (0.1.5-beta). The join compared a protocol number and the script files, so two builds with other native code
  joined each other: now the build's version goes with it and the refusal names the host's. The host's Start makes a 64-bit key
  that only the lobby's player gets, as any PC with the mod could take the partner's place before. A partner whose router gives them
  another port in the middle of a game is followed there by the session's id. Six wrong passwords in a minute silence an address
  for the rest of it. A setting both simulations read (`coop_net_rewind`) is the host's for both.
- **Both PCs reload the same checkpoint** (0.1.5-beta). After a failed mission each PC loaded the last checkpoint it had. Now each
  says through the frames, shortly before the reload, which one it holds; if they differ, both start the level again. A
  checkpoint that leads straight into the failure (the same level time twice, within 2 s of the load) loaded for ever; it
  starts the level again now, in split screen too.
- **What happened, in words** (0.1.5-beta). Out of sync, loading the common checkpoint, back in sync, a silent partner: chat lines
  on both PCs. Both PCs hash the mission's entities and scripts as it loads and say so when their files differ, as a reload cannot
  cure that (MW2 Enhanced's rule).
- **What differed, in the log** (0.1.5-beta). A state hash says that two games drifted apart, not where. Each PC keeps 320 ticks of a
  short record of every entity (number, type, class, origin, health) and the random seed; at the first differing tick the two are
  compared over the network and both logs name the entities and their values. Beside it every value a script reads from a console
  variable goes into a sum in each frame: a variable that differs between the PCs is named before an entity differs.
- **"Waiting for the other player..."** (0.1.5-beta). The line was drawn when no tick had run for half a second, and at once from the
  end of a briefing to the first tick of every level life; this PC's own long frame showed it too. Now only the time in which this
  PC drew frames without a tick counts, and the line comes after a second of it.
- **Talking**: markers (tap Z, hold for a wheel; its "On me" brings a partner who is far away or stuck to your side), a marker for
  where the partner is, text chat, push-to-talk voice, a "Report a bug" row that zips both PCs' logs.

### Two players in a one-player campaign

- **Bodies** with stances, movement, firing, muzzle flash, reloads, throws, ladders, mantling, jumps and deaths; nicknames over
  the head. **Last stand and revive** in the IW4 Spec Ops style; a lobby row lets a player who is not revived come back after 45
  seconds instead of failing the mission.
- **The downed and revived view** (0.1.4-beta). A downed player's screen shook up and down with every snapshot, 20 times a second:
  the snapshot sends 26 bits of the movement flags and the mod's downed flag was bit 27, so his own client predicted a crouch and
  lifted the eye between snapshots. As in IW4, eye height
  target 22 now marks a downed player, and the snapshot carries it. Getting up, the eye went through the game's prone-to-crouch
  table (22, down to 11, then up), and the stance is the client's own input: his commands still said prone until his PC had the
  "stand" event. Online the partner's prediction ran about 170 ms of such commands and lay him down again. The eye now goes
  straight to standing height, and the stance buttons of a revived player's commands are left out for 1 s of command time from
  the revive (set at the same tick on both PCs). Measured: 0 frames down in one process, at a wall, on a slope and in the pair.
- **Seats in helicopters** (0.1.1-beta). The partner's body stood through the cabin or outside it. Each player now sees
  a double of the partner in a rider's pose, linked to the vehicle.
- **The seat in Game Over** (0.1.6-beta). Until then player 2 sat 36 units to the right of player 1's seat, and the truck's side is about
  15 units away: the body stood on the road beside the truck, in every release. The seat had been judged from the players' own
  views, where nothing looks wrong. Now it is the free half of the rear bench, measured in the truck's own axes with a camera outside, and
  the bodies are linked to the seat, so they lean with the truck. Both bodies ran on the spot as well: the run animation is picked from the
  steps of the body's origin, and those were the truck's. A player linked to anything now stands.
- **Hints for each player** (0.1.6-beta), as in MW2 Enhanced. A hint ("Press ... to ...") was on both screens and went away when player 1
  did it. Now each player has their own, with their own keys, until they do it themselves. The game's break tests read `level.player` and
  never wait, so for the length of that one call the player asked about is `level.player`. What concerns one player (a planted charge, a
  carried pilot) is shown to that player only. One trap: the loop that takes a hint away can be stopped by the scene that ends, and the
  hint then stays for good; each has an end of its own now.
- **Everything the scripts ask of "the player"** is answered per player: triggers, AI targets and threat groups, flashbangs and
  blast shock, ammo boxes, claymores, night vision, hints, vision sets. One trap: a zone that sets a flag and a zone that clears
  it, with a player in each, flipped the flag every frame (260 spawned entities a second until the game ran out). Crew
  Expendable's effect zones did the same on two real PCs (0.1.3-beta), so every level script was searched for zones that set
  one thing to different values: color triggers in nearly every mission, fog, vision, minimap floors, reinforcement zones.
  A zone now takes a shared state over only when no other living player stands in a zone that gave the state in force, and
  the log names the entity classes that grow by 150 in a second.
- **Kill loops let go of a downed player** (0.1.3-beta). Scripts that kill the player in a zone (Hunted's AC-130, War Pig's T-72,
  the Mi-28 wreck, the Bog's and the Ambush's MGs) kept hitting a downed player, undid a revive a second later, or were
  disarmed after one victim. Each hits only a player who is up and inside, and stays armed for the other.
- **Each PC its own ambience** (0.1.4-beta). The game plays its random ambient sounds (wind, distant gunfire, jets) from an entity
  linked to `level.player`, and sets the zone's reverb and EQ on him, so the partner's PC heard player 1's, 2952 units away in the
  test. Both PCs still run all of the ambience logic for every player, with the same random numbers; only the output is split:
  each player's sound entity is left out of the other PC's snapshots, and the reverb and EQ commands for a player are made on his
  own PC only. An ambient trigger changes the zone of the player who touches it. The game restarted the ambience every frame
  while the player stood in a one-zone trigger (no ambient sound there, 20 reverb commands a second); a zone he is in already
  now changes nothing.
- **Fixes from the 0.1.3-beta evening** (0.1.4-beta). The two AC-130 gunners sit at one tag, and a shell passes only its own
  gunner, so each was hit by the other's: the players are left out of collision there (128 status checks at full health after,
  downs before). A player who cannot take an 8-unit step in any direction for 2 s is moved to the nearest free spot, as in MW2
  Enhanced (tested by putting player 2 inside War Pig's tank). F.N.G.'s timed round left one target of player 2's station up
  for good; it is now lowered as after every other round. A player crouched with a pistol out stood in the T-pose on the other
  PC: the body script took that still pose for a crouch move at speed 0 and divided by it, which a player's game (no developer
  mode) skips, leaving every animation weight at 0. A check now logs any body found in its bind pose.
- **Missions reworked for two**, all 21; the mod's [README](https://github.com/stxlvn/cod4_enhanced/blob/v0.1.6-beta/README.md#missions)
  has the table. The rules came from MW2: each player gets his own version of a scene (a rope, a Javelin, an AC-130 gun, a
  firing range each), one-person jobs go to whoever takes them (the minigun, carrying MacMillan, the abort codes), and every wait
  for the other player has a time limit, after which the late one is brought along.
- **Choose your character** (0.1.5-beta), after MW2 Enhanced's looks add-on: heads, bodies and first-person hands (108 models), and
  two starting weapons from the mission's own. What it took on this engine:
  - *No game data in the download.* A catalog names the models and the mission each is taken from. At the first mission the mod
    loads 12 missions' zones one after the other, registers nothing of them, and writes the wanted models with what they need into
    small zones of its own, on the player's PC (about 40 MB in all). Reading stops at the last wanted model of a zone, and the
    catalog takes each model from the zone where it lies least deep: 2.4 s of reading instead of 6 on the test PC.
  - *Wearing one.* The models are loaded with the level into slots that were precached under names of the mod's own; a choice puts
    the donor's model into the free slot of a pair and the body moves over to it.
  - *The fitting room.* Both players stand before their own character while the level is held: the script time stands and only
    the players think, on both PCs alike, and the choices are made of the players' own movement keys in the frames, so nothing
    leaves the lockstep. A mission that starts in a vehicle opens the room at its first checkpoint on foot.
  - *Not in* F.N.G., The Coup, Death from Above, Mile High Club and Game Over.
- **"Need ammo"** (0.1.5-beta) on the marker wheel: a partner with a magazine to spare gives one with Use.
- **Copying a piece of a map.** F.N.G.'s second firing range needed the first one's plywood and targets, which are brush models a
  script cannot spawn. A new script method makes a copy of the entity in native code (`coopclonebrushmodel`).

### Checkpoints and saves

- The game's own checkpoint, taken on both PCs in the same frame, only when every player passes the health, ammo, threat and
  player checks and nobody is down. The saves a level makes at its start count too.
- **A save for each playthrough**: `save\coop\<key>`, the key is 8 random hex digits the host makes at Start. The game has no
  player ids here (no Steam), so the partner's lobby ping lists the playthroughs it holds (key and last checkpoint's tag), and the
  host continues one only when both PCs hold the same.
- Single player's `sv_lastSaveGame` is kept aside and put back, so "Resume game" keeps loading the player's own game.
- A save made with other co-op scripts cannot be loaded by the game: the menu then offers that mission from its start.
- A change of the picture or sound settings in a mission saves, restarts and loads again through a save of the engine's own
  (`internal/vid_restart`). The co-op redirect of saves moved that one too, and the game ended at the title screen; names that
  start with `internal/` now stay where the game looks for them.

### Split screen on one PC

Built the way MW2 Enhanced does it: **two client contexts in one process.** CoD4's PC renderer still has the console's path for
several views in one frame, so the frame is handed off twice. Around player 2's frame the mod swaps the client state (`cgs`, `cg`,
`cg_entities`, `clients[0]`, `clientConnections[0]`) for his copy, and builds his snapshot from the server itself. His input comes
from a second gamepad or a second keyboard and mouse (raw input). Each player has his own weapons, HUD, difficulty, aim assist and
vibration.

Most bugs came from something both contexts share:

| What was seen | Cause | Fix |
|---|---|---|
| Characters jerk in both halves | Player 2's snapshot set the shared animations again (about 830 times a second), after player 1's frame had stepped them | an entity player 1's snapshot took over in this server frame is skipped in player 2's |
| Palm trees, tanks and dying soldiers stretch across the screen | the memory for bones is swapped, the "these bones are fresh" stamp was not: one view read the other's bones. 4 to 5 of 20 ragdolls torn apart | raise the stamp at both swaps: 0 of 102 |
| Player 2's body is a streak, or gone | the second context freed models the first one still drew | an entity still in use on the server keeps its model |
| One player's run pose moves both guns | one set of first-person weapon models | a set for each |
| A half turns black, white or pink | D3D9 clips a clear to the viewport, which was the other half's | set the half's viewport first |
| Trees, a block of flats missing from the bottom half ("Too many visible static models") | the model lighting texture had room for one view | 256x512x4 instead of 256x256x4 |
| A pickup seems to change both players' guns | the second context used player 1's selected weapon | his own, chosen by his own context and sent with his input |
| Enemies and weapons vanish in crowded places, shots come from nobody | the model lighting cache for moving models had room for one view ("model light cache alloc failed"); one view's cell links hid entities in the other | 2048 places instead of 1024; links kept per view |
| Shadows turn with the other player's view | the hook that clears only one half did so to the shadow maps too, and part of each stayed as the other view had drawn it | clear a target that is not the picture whole |
| Player 2 stands without a weapon in the mission after another one | the first server frames of the new level ran player 2's last input of the old one, whose time was far ahead | the second context is let go at the level's start |
| No name over the partner's head and no markers in the bottom half while a mission's title lines are up; any added log line cures it | the compiler kept a saved copy in SSE registers over a `call` in an `__asm` block, and the game's function destroyed them | name the registers as lost in that block; a script finds such places in the built DLL (26 of 1219 calls before, 0 of 1211 after) |
| Sounds that go on (engines, fires) near one player stop and start in every frame | a sound frame ran after each view, and a sound only the other view keeps up counted as ended in it | one sound frame for each frame of the engine |
| Player 2 looks around while a scene holds both, and turns at full speed while shell-shocked | the hold and the slowdown were applied to player 1's input only | the same for player 2's |
| Smoke trails and tracers vanish in big fights | one view's effects fill a buffer of 24576 indices (without split screen too) | 65536 indices; 4096 effect pieces instead of 2048, packed back to 2048 for a save |

0.1.6-beta also puts the two views as boxes in opposite corners if the players want it, gives player 2's gamepad southpaw sticks and the
tactical layout, and lets both players place markers (each half shows its own player's).

### The game itself

- **Discord's overlay hook is kept out.** Discord puts `DiscordHook.dll` into the game even with its overlay switched off, and on
  an NVIDIA card it raced the texture loader after a settings change: a freeze or a crash in 3 of 4 runs, 0 of 7 with the DLL
  kept out.
- Borderless full screen, a window that fits the screen, [dxwrapper](https://github.com/elishacloud/dxwrapper) for brightness in a
  window, SDL 3 for gamepads other than Xbox pads, `cg_weaponFov`, fonts for the Russian game, a watchdog that writes the threads'
  stacks when the game hangs.
- **Three hangs of the original game or of IW3SP-MOD** (0.1.1-beta): at the 157th reset of the graphics device (each Alt+Tab in full
  screen puts the engine's 13 own images into a hash table of 2048 places again, and the search for a free place never ends), at
  two resets within 25 ms while a level loads, and at the exit after a gamepad was first turned on (IW3SP-MOD wrote a string
  literal straight into a dvar; the engine frees it as its own memory).
- **Updates from the game** (0.1.1-beta): it asks GitHub for the newest release at its start and installs it if the player agrees.
- **Hooks checked against the exe** (0.1.3-beta). Aftermath crashed at its start since 0.1.0-beta: a hook put a CALL over the
  tail jump of a function whose epilogue had already run, so the rest of the function ran on the caller's stack frame. Another
  hook took over a call site an IW3SP-MOD module had hooked first, and IW3SP-MOD's toasts and developer menu stopped. A script
  (`tools/qa/check_hooks.py`) now reads every hook in the source and checks it against the exe's bytes.
- **A developer console** (0.1.2-beta), carried over from Modern Warfare 2 Enhanced: a window over the picture with
  autocomplete, search and sliders for the values. The host's `sv_cheats 1` goes through the frames, so it takes effect on
  both PCs at the same tick. The mod now wraps `Present` at the engine's own call of it: the Steam overlay patches the
  function in the swap chain's table after a device reset.
- **The Russian game's text** (0.1.2-beta) was blurred, because the game's texture filter mixed the font's texture with a
  smaller copy of itself; the text has a filter of its own now. The glow behind the text in missions is four more copies of
  each letter, moved by two of the font's own pixels. In the mod's finer fonts that was too little and showed as hard-edged
  ghosts; the move is scaled to the font now, and compared with screenshots of the English game.

- **The menus** (0.1.5-beta). The main menu of a profile without a last save drew "Resume Game" over "New Game"; the first screen
  asked for START on a keyboard and Enter did nothing once the mouse had moved; IW3SP-MOD's update button opened a window that
  waited for ever and is gone. In a `.menu` file `!( a && b )` negates only `a`, and a name without its `#define` eats the next
  script command, both without an error: `tools/qa/check_menus.py` looks for them.
- Also in 0.1.5-beta: the intro films are skipped, menus and HUD keep to a 16:9 strip on wider screens, the drawn letters are kept
  for the next start (about 230 ms less before the menu), "ENHANCED" in the logo and a start picture of the mod's own.

- **Options that never worked** (0.1.6-beta). The rows marked with `*` (dxwrapper, anisotropic filtering, frame rate limit and others) had
  their default values in every release up to 0.1.5-beta: dxwrapper was loaded at the first `Direct3DCreate9`, before the config is read.
  The tests had looked at the rows on the page. That first call now gets the system's Direct3D, and a test changes an option, starts the
  game again and reads the value in the second game's log.
- **The very first start on a game that is not in English** (0.1.6-beta). IW3SP-MOD worked out the language's number from its own default
  (English) and only then took over the game's language, so the first mission ended with "Could not load default asset ...
  vidsubtitles.csv". The second start was right, and every test copy was past its second start; a new copy under Linux showed it.
- **A start that fails does not fail for ever** (0.1.6-beta, MW2 Enhanced's rule). A small file says "starting" before the renderer comes up
  and is gone after 120 frames and 5 seconds. If the next start finds it, the options that can do harm go off, after a second failure in a
  row dxwrapper and SDL's gamepads too, and the main menu names them.
- **The mouse** (0.1.6-beta). Remote Desktop, virtual machines and tablets send places on the screen, not steps, and the raw input code took
  them for steps. And what the mouse moved while another window was in front came all at once on the way back.
- **Two video cards** (0.1.6-beta): if Windows gave the game the slower one and has no choice stored for it, the main menu asks once and writes
  Windows' own per-game setting. `coop_fps` in the console measures the average, the slowest 1 % and 0.1 % of the frames.
- **Linux and Steam Deck, first version** (0.1.6-beta): a [script](https://github.com/stxlvn/cod4_enhanced/blob/v0.1.6-beta/README.md#linux)
  installs, updates and removes the mod; the game runs in Proton. Under Wine the mod leaves the Windows Firewall alone.
- **Signed archives** (0.1.6-beta): GitHub builds and attests them, [how](../../playbook/shipping-to-players.md#let-the-build-server-build-and-sign-the-release).

### Script patches as data

No script of the game is in the repo. The changes live in one file per game script, `cod4coop/patches/<script>.patch` (`@find` /
`@with` / `@end`, and `@replace <function> <module::function>`;
[format](https://github.com/stxlvn/cod4_enhanced/blob/v0.1.6-beta/cod4coop/patches/README.md)), applied in memory in a co-op session
only. `tools/qa/check_patches.py` checks the format and that every called function exists (CI runs it), and, on a PC with the game,
that every anchor is found. The handshake compares a hash of these files, so a partner with other files is refused with a message.

## QA

- **Harness**: the mod's `CoopQA` module runs a script of console lines in the game (waits, dvars set on both PCs through the frames,
  bot modes for player 2, teleports and probes per mission). A PowerShell runner (`tools/qa/`) makes test copies from the Steam
  install, starts one or two side by side (windowed, UDP 28960 and 28961), collects the logs, prints every script error and checks
  that the real install was not written to. 716 step files in `qa/`;
  [qa/README.md](https://github.com/stxlvn/cod4_enhanced/blob/v0.1.6-beta/qa/README.md) says how to run them.
- **0.1.6-beta itself**, from the archives GitHub built (2026-12-25), one copy brought there by its own update from 0.1.5-beta, the other
  unpacked; every run with clean exits, no script error, the pairs with hash bad 0, the frames looked at: the very first start of the
  Russian game, without the mod's settings file, up to The Bog; 0.1.5-beta's co-op checkpoint, whose mission started from the beginning
  (`resume2`); the ride in Game Over (`ride_seat`; hash ok 855, and `jeep_bridge`; 706); `waittext` (470); the fitting room
  (`looks_session`; 177); `restart_menu` (1275); different checkpoints (`ckptdiff`; 493); a silent partner (`silent`; 441); hints per player
  (`hints_nvg`; 549); a join through the stand-in for Steam (271); `movenet` through a mobile link's delay (669); in split screen
  `split_pad1`, markers and the boxes; the main menu. A 0.1.5-beta partner was refused with both versions named. Six missions from their start
  in pairs (The Bog, F.N.G., Blackout, Shock and Awe, One Shot, One Kill, Game Over; 896 to 935). After the release a copy of 0.1.5-beta updated
  itself from GitHub.
- **All 21 missions over the network on 2026-12-24**, on the build of the evening before the release: no script error, hash bad 0, every
  frame looked at. The fixes for the mouse and for the first start came after it; the six missions above are the ones repeated since.
- **Under Linux** (2026-12-24): two starts in GE-Proton 11-19 in a WSL2 machine without a video card (Xvfb, the processor draws, a few
  frames a second). The first ended with the first-start fault above; with that fixed, the briefing with Russian subtitles, The Bog's first
  scene, exit 0. The install script put 0.1.6-beta from GitHub into a made-up
  Steam library. Steam itself on Linux, a Steam Deck, a gamepad and a network game there were not tried.
- **All 21 missions over the network on 0.1.5-beta, each from its start**, about the first 45 seconds of each (2026-12-23). All
  loaded, no script error on either PC, hash bad 0 everywhere, clean exits. The first pass ran on the archives before the last
  fix (a text on the screen), and in 12 missions it stood in the new fitting room and tested nothing; those 12 ran again on the
  final archives with the room off (893 to 934 ticks compared each, 0 differed). **All 21 in split screen**: 2026-12-10, all
  loaded, not repeated since.
- **0.1.5-beta itself**, from the archives unpacked into the two test copies (2026-12-23), every run with clean exits, the pairs
  with hash bad 0: the published 0.1.4-beta updated itself to them from a local server; the fitting room in a session
  (`looks_session`; hash ok 185); `restart_menu` (1275); a co-op checkpoint made and continued (`resume1`, `resume2`; 382); the
  waiting line only at a 2.5 s cut, never at a start, a restart or a 0.7 s cut (`waittext`; 468); a partner silent for 6 s
  (`silent`; 442); `movenet` through a mobile link's delay (669); in split screen `split_pad1`; the main menu. On the archives
  before the last fix also: 0.1.4-beta's co-op checkpoint, whose mission started from the beginning, the scripts having changed
  (`resume2`; 385); two PCs with different checkpoints (`ckptdiff`; 473); a join through the stand-in for Steam (262); in split
  screen `split_next_mission` and the choice of weapons. `clicksnet` through the worst profile stayed in step (474), but a bot
  shot a friendly, so that run failed its mission and does not count as passed. After the release a copy of 0.1.4-beta updated
  itself from GitHub.
- **What 0.1.5-beta added, on the builds before it** (2026-12-21 to 23), each with a run that can fail: the join refuses another
  version, a PC without the session's key and other script files; a partner whose port changes is followed, and with that switched
  off the session times out; without the checkpoint question each PC loads its own; a checkpoint 0.8 s before a failure starts the
  level again at the third failure; an entity moved by 16 units on one PC is named with its values in both logs.
- **Steam**: pairs with a stand-in inside the mod and every direct packet dropped (hash bad 0; a stranger's account is
  ignored), and one run with one real account: up as app 480 without a `steam_appid.txt`, the relay network ready within 6.7 s, a
  packet to the own account back in 0.4 s. A session between two accounts has not been tried.
- **0.1.4-beta itself**, from the archives unpacked into the two test copies (2026-12-14), every run with clean exits: the
  published 0.1.3-beta made a co-op checkpoint (`resume1`), updated itself to the new archives from a local server (the new text
  folder and script arrived), and 0.1.4-beta started that mission from its beginning, the scripts having changed (`resume2`; hash
  ok 390, bad 0); `restart_menu` (1285, 0); the ambience pair (`amb`; 1490, 0; the partner's ambient sounds at its own player);
  `movenet` through a mobile link's delay (665, 0) and `clicksnet` through the worst profile (537, 0, round trip 437 ms); in split
  screen `split_pad1` and `split_next_mission`. After the release a copy of 0.1.3-beta updated itself from GitHub.
- **0.1.3-beta**, from the archives unpacked into the two test copies (2026-12-12), every run with clean exits: the
  published 0.1.2-beta made a co-op checkpoint (`resume1`), updated itself to the new archives from a local server, and 0.1.3-beta
  started that mission from its beginning as it should, the scripts having changed (`resume2`; hash ok 390, bad 0); 0.1.3-beta's
  own updater installed it once more; `restart_menu` (hash ok 1287, bad 0); movement through a relay with a mobile link's delay
  (`movenet`; 665, 0) and clicks through the worst profile (`clicksnet`; 534, 0); in split screen `split_pad1` and
  `split_next_mission`. After the release a copy of 0.1.2-beta updated itself from GitHub. Before the release, each script fix
  ran in a pair against the old lines too, which failed it (the Ambush's second victim, for one).
- **0.1.2-beta**, from the archives unpacked into the two test copies (2026-12-11), every run with clean exits: the
  host's checkpoint and level restart from the pause menu (`restart_menu`; hash ok 1284, bad 0); the console, with the
  cheats switched on for both (`console`; hash ok 499, bad 0); in split screen, player 1's gamepad (`split_pad1`) and the
  mission after another one (`split_next_mission`). A co-op checkpoint made with 0.1.1-beta loaded (`resume1` there, then
  `resume2`; hash ok 396, bad 0), and a copy of 0.1.1-beta updated itself to this release from GitHub. The archives
  downloaded from GitHub have the hashes of the ones tested.
- **0.1.1-beta**, from its archives unpacked into the two test copies (2026-12-11), every run with clean exits: the host's
  checkpoint and level restart from the pause menu (`restart_menu`; hash ok 1287, bad 0); lobby, start, back to the lobby, second
  start (`back_hquit`; hash ok 62, bad 0); Shock and Awe's gunner and the swap of seats (`airlift_gun`; hash ok 473, bad 0); in split
  screen, player 1's gamepad (`split_pad1`) and the mission after another one (`split_next_mission`). The archives downloaded from
  GitHub have the hashes of the ones tested, and a test copy that called itself 0.1.0-beta found the release there, installed it
  and started again.
- **What 0.1.1-beta fixed, on the builds before it**: four sessions in one process, each on the host's mission (`rehost`); bodies left
  by the dead, with different settings on the two PCs (`corpses`; hash ok 952, bad 0); the host's save sent to a new partner, also
  through a relay with 100 ms, 5 % loss and 250 kB/s, and refused when one bit was flipped (`savegive`, `savebad`); 450 device
  resets in a row (`lost2`); rides in the helicopters (hash bad 0). With the fixes taken out again, `rehost` loaded the wrong mission
  and `corpses` differed at the first wave, so both tests can fail.
- **0.1.0-beta**, from its archives unpacked into the two test copies (2026-12-10): a lobby with a password, a start, back to
  the lobby and a second start (`back_hquit`; hash ok 65, bad 0); War Pig's last scene (`bogb_finale`; hash ok 236, bad 0); a hit
  costs each split-screen player by his own difficulty (`split_skill`; 12 and 52 for the same hit); the shipped firewall script ran.
  After the lobby fix of the same evening: `lobby_pw` (wrong password, right password, leave, join again, start; hash ok 115, bad 0).
- **Bad connections** (a UDP relay between the copies): `clicksnet` 40 of 40 on the worst profile and on a LAN profile; `lag_cs` as
  above; no desync.
- **Breaks and crashes**: `broke_cut` (the cable out for 14 s), a killed process on either side, a host that leaves: each ends in the
  same mission again, or stops when a player says so.
- **Older tests, not repeated on a release**: saves, resync after a forced desync, reloads, playthroughs with a stand-in for another
  partner, and the scene tests of each mission. The mod's commit messages say what each run showed.
- **From two real PCs**: an evening on 0.1.3-beta (2026-12-12; the host's log and the players' words): the AC-130 gunners were
  hurt by each other's shells (they sit at one tag), the Stinger sometimes showed its effect without a shot, player 2 got stuck
  in spots in War Pig until he died, stood in a T-pose, F.N.G.'s last target of his stayed up, and the partner's log was empty after
  the next start. All fixed and tested by bots in 0.1.4-beta (the stuck spots by a watch that frees any stuck player, as the spots
  themselves are not known). "Waiting for the other player" all the time on the partner's PC was not reproduced then (that PC's own
  wait count was low); on 2026-12-23 the line turned out to show at every level start and every stop of half a second, which 0.1.5-beta
  ends, but whether that was the whole report is unknown. Not reproduced: player 2 thrown back in rides. Before that, an evening over a VPN on 0.1.2-beta and the nightly after it (2026-12-11; the host's logs): no log
  file on the partner's PC (its game folder takes no files; the log falls back to `%LOCALAPPDATA%`), player 2 pulled back and
  his shots shown twice at about 740 to 800 frames a second, F.N.G.'s second range (his hits seemed to go to player 1's targets, which
  stood half behind his), and "G_Spawn: no free entities" in Crew Expendable, reproduced from the host's checkpoint. All fixed and
  tested by bots in 0.1.3-beta. The next day player 2 was still pulled back on the nightly, less; 0.1.3-beta's fix for that was
  tested by bots only. Before that, one report (the project's issue 1, 2026-12-03). Fixed and tested by bots: every mission greyed out on a
  fresh profile, no plywood at the second firing range, and different missions after re-hosting (0.1.1-beta). Not reproduced as
  reported: the game stuck on "Waiting for the other player"; two causes that fit were found and fixed (F.N.G.'s difficulty popup
  on the host's PC only, and a click in the partner's pause menu).
- **From split screen on one PC**: one player's six reports on 0.1.0-beta, the source of most split-screen fixes in 0.1.1-beta. All six
  are fixed in runs by bots; no word from that player yet.

## How to play

1. Both players: Call of Duty 4 1.0 (Steam). Make a copy of the game folder.
2. Copy everything from `cod4_enhanced-0.1.6-beta-full.zip` ([release](https://github.com/stxlvn/cod4_enhanced/releases/tag/v0.1.6-beta);
   it holds IW3SP-MOD 4.1.5) into it and start `iw3sp_mod.exe`.
3. Host: "Two-player online". Partner: "Join a game". UDP 28960 must reach the host; a shared VPN works too. With Steam running on
   both PCs a friend's lobby should show up without either (`[Steam]`; not yet tried by two players). One PC: "Split screen".

The rolling [nightly](https://github.com/stxlvn/cod4_enhanced/releases/tag/nightly) is the newest code, tested only by compiling it.

## Known issues

- Not tried for real yet: a PlayStation pad, two keyboards and mice in split screen, voice, the Windows Firewall fix, UPnP. The
  fixes for Alt+Tab and for player 1's gamepad were tested by the bots only, not by hand.
- Through Steam: no session between two accounts yet. While it is used, the player's Steam status says Spacewar.
- 0.1.6-beta does not play with older versions, and co-op checkpoints of 0.1.5-beta start their mission from the beginning.
  0.1.1-beta to 0.1.5-beta offer the update themselves (tested from 0.1.5-beta); 0.1.0-beta has no updater, so its players install
  0.1.6-beta by hand.
- Up to 0.1.5-beta, on a game that is not in English, the first mission of the very first start fails ("vidsubtitles.csv"): start the
  game again, or take 0.1.6-beta.
- Linux: see QA above for the little that was tried.
- Online, the console command `spdevmap` with the mission that already runs leaves both PCs waiting for each other. The pause
  menu's "Restart Level" works.
- Player 2 may still be moved a little when a soldier pushes him.
- From the 0.1.3-beta evening, not reproduced by the bots: player 2 thrown back in rides. "Waiting for the other player" should be
  much rarer since 0.1.5-beta, but on a bad connection the game still has to wait.
- Online, a revived partner's view rises in one small step: his own player runs ahead of the level by the round trip.
- Not tried in a real game: player 2 alone shooting down the Mi-28 in One Shot, One Kill, Heat's mortars, Hunted's dog putting a
  player down, the radiation after a revive.
- The console and the new text were tried in a window only, up to 1920x1080; not in exclusive full screen.
- Some scripted scenes may still follow player 1 only.
- Split screen: both players use the same key bindings, and the ambient sounds are player 1's (from the code; not tested).
- The ambient track itself (the level's background loop) is one for both PCs. Arcade mode is not available in co-op.
- On a very bad connection the partner sees the world up to a third of a second late.
- An update that changes the co-op scripts makes older co-op checkpoints start their mission from the beginning.

## Next steps

- A campaign played through by two people on two PCs, and the bugs it finds.
- A session through Steam between two accounts on two PCs.
- The scenes that still follow player 1.
- Lessons that came out of this game: [playbook/lessons.md](../../playbook/lessons.md) items 109 to 153.
