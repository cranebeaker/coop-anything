# Shrek 2 (PC, 2004): triage notes

Working notes for the `game/shrek-2` branch. Phase 0 (triage) only; nothing built yet.
`<game dir>` = the install folder, never edited. All checks below were read-only.

## Identity (rule 5)

| | |
|---|---|
| Edition | Russian disc edition (4 CD, InstallShield), published in Russia by 1C per the owner; "Activision" in the registry |
| Store | disc (not Steam, not GOG) |
| Game version | `1.00` (uninstall registry entry), language id `1049` (Russian) |
| Main exe | `System\Game.exe`, 274,432 bytes, SHA-256 `4900AA131CF35D4951943F2D6EE831841745AF8E5D657FFDCFD7FB012CBAA2EF`, PE timestamp 2004-04-14 |
| Engine DLL | `System\Engine.dll`, 4,980,736 bytes, SHA-256 `79EB368BA102740644EB6537E1CABFE7BA58DF7BBA47DC4045653CD30A2385E3`, PE timestamp 2004-12-13 |
| Game package | `SHGame.u` 3,333,691 bytes; `KWGame.u` 1,656,207 bytes; files dated 2005-03-18 |
| Engine | Unreal Engine 2 (see below) |
| OS | Windows 11 Pro, install under `C:\Program Files (x86)\Activision\Shrek 2\` |
| Size | 463 files, 658,499,322 bytes |

The English and Russian editions may differ (Russian text sits in `*.Rus` next to `*.int`).
Treat any write-up as matching only after comparing the hashes above.

## Observations (things I saw in the install)

- 32-bit x86 binaries (machine 0x14c). `Game.exe` and `Engine.dll` carry PDB paths
  `c:\Projects\Shrek 2\Game\Engine\Lib\Release\Engine.pdb`.
- Unreal-style layout: `System\Core.dll`, `Engine.dll`, `Fire.dll`, `IpDrv.dll`, `Window.dll`,
  `WinDrv.dll`, `D3DDrv.dll`, `ALAudio.dll`, `PixoDrv.dll` (Pixomatic software renderer),
  `KWGame.dll`. UnrealScript packages `.u`, maps `.unr`, textures `.utx`, meshes `.usx`/`.ukx`,
  audio `.uax`/`.ogg`, video `.bik`.
- `Default.ini`: `DefaultGame=ShGame.ShGame`; `[Engine.GameEngine]` has `ServerPackages=` lines for
  `AmbientCreatures`, `GamePlay`, `KWGame`, `ShGame`; net rates `NetServerMaxTickRate`,
  `LanServerMaxTickRate`; `IpDrv.dll` is present. So the engine's network code is shipped.
- `Packages.md5` is present (package integrity list).
- No UnrealScript source (`.uc`) in the install; only compiled `.u`.
- Maps (29): the 11 story levels (`1_Shreks_Swamp` to `10_Castle_Siege`, `11_FGM_Battle`),
  `Book_*` storybook maps, `Beanstalk_bonus*`, `Entry`, `Credits`, `SH2_Preamble`.
- `HpMenu.int` has no multiplayer, co-op, split-screen or join strings. `HpDialog.int` hits for
  "join" are only dialogue ("joints").
- `readme.txt` (Russian, cp1251) lists 4 CD, single install; I did not find a multiplayer
  mention in the part I read (first 120 lines).

## Derived (from the observations)

- The game is built on Unreal Engine 2 (UnrealScript `.u`, `Core/Engine/Fire/IpDrv` split, `Entry.unr`).
  The exact UE2 revision is unknown.
- The engine has client/server replication code, but I have not seen a multiplayer game mode or
  menu in this build. Co-op would mean making the single-player story run on the engine's netcode.
- Gameplay is in `SHGame.u` and `KWGame.u`; decompiling them is possible with existing UE2 tools.

## Existing work (research.md, first pass)

Only a first pass by web search; GitHub code search, ModDB, Archive.org, Discord not done yet.

| Find | What it is | Co-op? | Source |
|---|---|---|---|
| Master_64 mods and tools (itch.io) | Hiver mod loader, DevKit with UE2 editor patch, MPak code library, level editor, Chaos 2, MasterToolz, Project: SMR | not mentioned; DevKit is marked obsolete, last devlog 2023-02-18 | https://master-64.itch.io , https://master-64.itch.io/shrek-2-pc-devkit |
| Shrek 2.2 | full-game mod, alpha, 186 commits on main; lists "Online P2P Multiplayer" as a **future** feature | no, planned only | https://github.com/Master-64/Shrek-2.2 |
| Shrek 2 Modding SDK and Mod Manager | loads `.dll`/`.zip` mods | not mentioned | https://kevinjpetersen.itch.io/shrek-2-mod-manager |
| Shrek 2 Remastered (Aspyr) | official remaster, announced for 2026-11-10, up to 4 players couch and online | official, **not** the 2004 game | https://gematsu.com/2026/10/dreamworks-shrek-2-remastered-announced-for-ps5-xbox-series-switch-2-switch-and-pc |

Not found by search: a co-op or multiplayer mod for the 2004 PC game. Say "not found by search",
not "does not exist".

Conflicting claims, unresolved:
- Activision press text and Wikipedia mention multiplayer for the game; GamePressure tags the PC
  version as single-player only; Co-op.gg lists PC local co-op (4 players). The page behind the
  last two blocked automated fetches (HTTP 403). Console versions are a different codebase.
  Resolve by playing/inspecting the owner's copy, not by trusting these.

## Package analysis (2026-10-30, on the copy under `local/shrek2-test`, read-only)

Method: small Python parser for the Unreal package header, name/import/export tables (scratch
script, not committed).

Observations:
- All `.u` packages: tag `0x9E2A83C1`, **package version 129, licensee 0** (UT2004-era UE2.5
  numbering; the exact engine build is still unknown).
- `Engine.u` is the stock Epic set: `GameInfo`, `PlayerController`, `PlayerReplicationInfo`,
  `GameReplicationInfo`, `SavedMove`, `AccessControl`, `Mutator`, `HUD`, `PlayerInput`, 233 classes.
- `KWGame.u` (286 classes) is the Beenox/Luxoflux framework: `KWGame`, `KWHeroController`, `KWPawn`,
  `KWCutScene`, `KWScriptedSequence`, `CompanionCorral`, `CompanionCombatManager`, `SplineManager`.
- `SHGame.u` (994 classes) is the Shrek layer: `Shrek`, `ShHeroPawn`, `ShHeroController`,
  `ShrekController`, `SHCharacter`, `SHHud`, `SHInterestManager`, `SavePointFairy`, enemies.
- **Script source is stripped.** Every `ScriptText` TextBuffer in `Engine.u` (233 of 281),
  `SHGame.u` (994 of 994), `KWGame.u` (286 of 288), `GamePlay.u` and `UWindow.u` is a 12-byte empty
  object. Only `Core.u` and a few `GUI.u` classes keep text. Compiled bytecode is present
  (2,838 functions in `SHGame.u`, 1,898 in `KWGame.u`).
- Unlike Deus Ex (UE1, [methods.md](../../playbook/methods.md)), dumping source text from the
  packages does not work here.

Derived:
- To read the game's logic we need a bytecode decompiler for UE2.5 packages (for example UE Explorer
  / UELib), or our own. Neither is installed yet.
- Co-op can be written as a **new UnrealScript package** that subclasses `ShGame`/`KWGame`
  classes and is added to `ServerPackages`, as HX does for Deus Ex. That needs the UnrealScript
  compiler (`ucc make`), which is not shipped (no `ucc.exe`); Master_64's DevKit/editor patch is
  the known way to compile for this game. Not tested.

## Decompiling the bytecode (2026-10-30)

Tool: UE Explorer 1.6.2 portable (GPL-3.0, official release
https://github.com/UE-Explorer/UE-Explorer/releases/tag/1.6.2), archive
`ue-explorer-1.6.2-net48-portable.7z`, 1,892,704 bytes, SHA-256
`085267f3192acb27c2a6a98367b2e659a202a80adda79d8562cddd3e7e8e53d9` (matches the digest GitHub
lists for the asset). Extracted to `local/tools/` (ignored). I did **not** start the UE Explorer
window (it has an auto-updater); I loaded `Eliot.UELib.dll` (UELib) from PowerShell and called
`UnrealLoader.LoadFullPackage` + `UClass.Decompile()` on the **copy** only. Output goes to
`local/shrek2-src/` (ignored; decompiled game code stays out of the hub).

Result: `Engine` 277 classes, `KWGame` 426, `SHGame` 1,146 files, `GamePlay` 275, all 0 failures
(about 150k lines). UELib reads the packages as build `Default` / `DefaultEngineBranch`.

Quality problems seen:
- Native function calls come out as `__NFUN_130__(...)`, not names, because the native table for
  this game is not loaded. Next step: load a UE2.5 native table (the `Native Tables` folder ships
  with UE Explorer) and re-run.
- Some array properties fail with "PropertyTag value size error" (default-property blocks of
  `SVehicle`, `KWGame.MessageBox`, `OptionsPage`, `MainMenuPage`, `FONT_KW_Button`). Those are
  default values, not code.

What the source says (observed):
- `KWGame.KWGame.Login()` does not spawn a pawn: it looks for an existing `KWPawn` with
  `bIsMainPlayer` already placed in the map and possesses it. A second client logging in would
  find no pawn. `PostLogin` sets the HUD and `StartLocation` from `NewPlayer.Pawn`.
- `ProcessServerTravel` appends `?GameState=` to the next URL: level changes go through the
  engine's server-travel path, and a game-flow state string rides in the URL.
- `Default.ini`: `DefaultGame=ShGame.ShGame`; `SHGame` uses `ShGame.ShrekPawn` and
  `ShGame.ShrekController`; `KWGame` uses `KWGame.KWHeroPawn` / `KWHeroController`.
- `Engine.u` keeps the stock replication blocks (`Actor`, `Controller`, `Inventory`, ...).
  **`KWGame`, `SHGame` and `GamePlay` have no `replication` block at all**, so none of the Shrek
  or Kuju gameplay classes replicates anything today.
- Only three places check `Level.NetMode`: `KWHeroController.ServerUTrace` (debug),
  `ShHeroPawn` (line ~5583, main-player check) and `SHMenuBook` (`RemoteRole=0`). The game
  was written for standalone only.

Derived:
- The engine's netcode is intact but the game never used it. Co-op needs (a) our own `GameInfo`
  subclass whose `Login` spawns a second hero pawn, (b) `replication` blocks on the hero pawn,
  controller and the actors that matter, (c) a way to compile UnrealScript (no `ucc.exe`; try the
  Master_64 DevKit, licence terms unread), or patching bytecode in the packages directly.

### Native names and compile attempts (2026-10-30)

- Loading UE Explorer's `NativesTableList_UT2004.NTL` into UELib (set `UnrealPackage.NTLPackage`
  before `InitializePackage`) turns `__NFUN_130__` into real names (`AllActors`, `Log`, `Spawn`).
  Regenerated all four packages that way; 68 of 2,124 files still hold a few unknown
  game-specific native numbers (for example 603, 2000, 265).
- `Editor.dll` in the install contains `UMakeCommandlet` and `MakeScript`, but the install has no
  `ucc.exe` or `UnrealEd`. `Game.exe` has no commandlet code (no "commandlet" string).
- Sandbox test (`local/shrek2-make`: copy of `System`, junctions to the data folders, a probe class
  in `ShrekCoop\Classes`, `EditPackages=ShrekCoop`): `Game.exe make` and a copy renamed `ucc.exe`
  both just ran as the game (no log, still running after 60 s, killed). **Result: this install
  cannot compile UnrealScript by itself.**
- Master_64's tooling is the known route: the "Level Editor [v8.0]" (841 MB on itch.io, built on
  the free UE2 Runtime level editor, "lets you compile your own modifications via UnrealScript")
  and the DevKit + Editor Patch (439 MB). The Hiver mod loader says it supports UnrealScript mods.
  None downloaded yet. Licences: no named licence, credit the author, ask before publishing.

## Level Editor, compiling and the first mod package loaded (2026-10-30)

Owner's direction: the mod will be a broad "improve the game" mod, with co-op as its foundation.
Plan the package as a base co-op layer plus separate feature modules.

Tool: Master_64 "Shrek 2 (PC) Level Editor [v8.0]" from https://master-64.itch.io/shrek-2-pc-level-editor
(free download, no named licence, credit the author and ask before publishing). Archive
`Shrek2-LevelEditor.zip`, 882,093,507 bytes, SHA-256
`703445c43a4e6ab4cc81338e941bfec66a9803a97bcb725cf1a095fe71473835` (computed by me; the page lists
no hash). Extracted to `local/tools/level-editor/` (ignored). Stock "UE2 Runtime 2226.19.03" plus
`UCC.exe`, `UnrealEd.exe`, and **UnrealScript source for the game's own packages**:
`KWGame` 289 classes, `SHGame` 994, `UWindow`, `AmbientCreatures`, `UDebugMenu`, `CBBP`,
`HackEngine`, `HackGUI`. (Same class counts as the stripped packages in the install, so it is a
rebuilt copy of the shipped logic.) Its DLLs and `.u` files are **not** the game's (hashes differ).

Observed:
- `UCC.exe make ini=UE2Runtime.ini` rebuilds `KWGame` and `SHGame` from source with
  `Success - 0 error(s), 1076 warning(s)`. Needs: delete the old `SHGame.u` first (otherwise
  "Error saving 'SHGame.u'"), and drop `EditPackages=MPak` (source not in the archive).
- A new package `ShrekCoop` (`CoopGame extends ShGame.ShGame`, overrides `PostBeginPlay` with one
  `Log`) compiled to a 963-byte `ShrekCoop.u`.
- Copied into a sandbox of the **original** game and started with
  `Game.exe 1_Shreks_Swamp?Game=ShrekCoop.CoopGame -log`, the game log shows
  `Game class is 'CoopGame'` and `ShrekCoop: CoopGame is running, NetMode=0`. So **a package built
  with the editor's compiler loads and runs in the shipped game**, subclassing the game's own
  `ShGame`.
- A/B on the intro cutscene, same 50 s: baseline (no `Game=`) reached cutscene step 60, mod run
  reached step 70, both alive and responding. The first mod run looked frozen to the owner but its
  log was cut off by my kill; the repeat run shows no difference from the baseline.
- `Game.exe` has no working `ini=`/`userini=` option (crashes at start, exit `0xC0000005`).

Pitfall found (must not repeat):
- The game keeps its settings, log and saves in `%USERPROFILE%\Documents\Shrek 2\` (`Game.ini`,
  `User.ini`, `Game.log`, `Save\`) whatever folder it is started from. My first sandbox runs used a
  `Default.ini` I had edited (`EditPackages` replaced), and that was merged into the owner's
  `Game.ini`; a renamed `ucc.exe` also created `ucc.ini` and `ucc.log` there. `Save0.usa` was not
  touched (timestamp unchanged). Rule for runs: keep the sandbox `Default.ini` identical to the
  installed one, back up that folder first (`local/shrek2-docs-backup`), and diff afterwards.
  Only `Game.log` changed in the later runs.

Next:
1. Read the decompiled `KWGame`/`SHGame` code around the player: `KWGame.Login`, `ShHeroPawn`,
   `KWHeroController`/`ShrekController`, cameras and cutscene controllers, saves.
2. Find out whether the game can host (`open <map>?listen`) and whether a second client can join.
3. Design `ShrekCoop`: second hero pawn and controller, replication on the hero pawn, cutscene
   and camera policy, level-change and save policy.

## Listen server and the first join attempt (2026-10-30)

Observed (sandbox copy of the original game, mod package `ShrekCoop`, logs under `local/`):
- `Game.exe 1_Shreks_Swamp?Game=ShrekCoop.CoopGame?listen -log` starts a **listen server**:
  `DevNet: TcpNetDriver on port 7777`, `ShrekCoop: CoopGame is running, NetMode=2`. The game's
  netcode works with the shipped binaries.
- A second `Game.exe` with `127.0.0.1:7777` connects: `HELLO`, `NETSPEED`, `LOGIN`, the server
  sends `WELCOME LEVEL=1_Shreks_Swamp` and the package list (78 `USES` lines), the client loads the
  level, spawns its player controller (`Login: Player`) and sends `JOIN`.
- **The server then rejects the client on the MD5 check** (`The client has failed one of the MD5
  tests`, host log `[INVALID PACKAGE]`, then `Spoof Attempt` and the connection closes). With the
  database as installed, the 11 code packages plus `ShrekCoop` pass; exactly one package fails:
  stock `AmbCreatureAnims.ukx` (GUID `765C249C701BA1AF491827AC56C32E43`). Reason: the shipped
  `Packages.md5` holds only 21 native-package entries, so the server only knows packages it adds at
  start-up itself.
- How start-up entries appear: the engine adds an MD5 entry for every package in
  `[Editor.EditorEngine] EditPackages` of the user `Game.ini` (11 entries with the original list,
  1 entry when the list is just `ShrekCoop`). Listing `AmbCreatureAnims` there did **not** add an
  entry for it (a `.ukx`); `ServerPackages=` entries are sent to clients but do not add entries.
- `ucc Engine.MasterMD5 -s` (the Level Editor's UCC, `Engine.MasterMD5` is the commandlet name) shows
  the database; `-a` with a hard-linked `..\MD5\1\` folder added nothing. Unsolved.

Other findings:
- A second `Game.exe` exits silently (code 0) because of a `UnrealIsRunning` mutex created by
  `Game.exe` (imports `CreateMutexA/W`). Not patched in the exe; a test-only proxy `d3d8.dll` (5
  forwarded exports, system `d3d8.dll` kept as `d3d8_real.dll`) rewrites the mutex name per process
  in its own process. Same proxy redirects `SHGetFolderPathW(CSIDL_PERSONAL)` (the game fetches it
  with `GetProcAddress` from `shfolder.dll`) to the folder in the env var `SHREK2_DOCS`, so every test
  instance has its own `Shrek 2\Game.ini`, log and saves. Built with the existing llvm-mingw
  (`i686-w64-mingw32-clang`); source kept in `local/shrek2-tools/mutexfix` (not published; only used in
  sandboxes). Verified: runs with it changed 0 files in the owner's `Documents\Shrek 2`.
- Window focus loss calls `PlayerController.SetPause` and froze the host (the shared world). `CoopGame`
  now overrides `GameInfo.SetPause` to refuse (log `pause request ignored`).
- `KWGame.Login()` returns the existing main-player controller; the second player needs a different
  path (new hero pawn). Not started.

MD5 check solved (2026-10-30):
- Disassembled the game's own `Engine.dll` (copy) with Ghidra headless; only the functions that
  reference MD5 strings were decompiled (`local/shrek2-tools/ghidra/DumpMd5.java`, output kept in
  `local/`, not published).
- `Engine.MasterMD5` takes a sub-command word first (`-a` add, `-c` create, `-s` show, ...). For `-a`,
  **the following words are file masks, not a revision number**. The commandlet lists the folders
  next to its own `System` (the parent folder of the working directory), and for each folder `X`
  applies the masks to `..\X\`. Hash and GUID of every matching package are read; new GUIDs are
  added to the database and `Packages.md5` is saved.
- Recipe that worked: copy the game's `Packages.md5` into the Level Editor's `System`, put hard
  links of the game's packages into a folder `MD5` beside that `System`, run
  `UCC.exe Engine.MasterMD5 -a *.u *.ukx *.utx *.usx *.uax *.umx *.unr` from `System`
  (157 new GUIDs, 139 from the game's packages, 18 stray ones from the editor's own `System`), copy the
  resulting `Packages.md5` into the sandbox game's `System` (21,349 bytes instead of 2,612). The
  installed game's file is untouched.
- Result: host log has **0** `[INVALID PACKAGE]`; the client is accepted by the MD5 test.
- Consequence for a release: every player's `Packages.md5` must contain the entries (a mod-supplied
  replacement file, or entries produced at start-up from `EditPackages` in `Game.ini`, which would
  edit the player's ini). Decide before shipping.

The next failure appears right after the join request, as predicted by the source:
`CoopGame0 Login found existing player/controller Shrek0 KWCutControllerII3`, `Login failed`,
`Join failure`. `KWGame.Login()` hands back the host's own controller, which the engine refuses for a
second connection.

Next:
1. Override `Login` in `CoopGame` to give the new connection its own `KWHeroController`.
   `KWHeroController.SwitchToPawn(P)` shows the game's own way to move control: unpossess the old
   controller, `Possess(P)`, `Camera.InitTarget(P, ...)`. The second player would take the companion
   (Donkey) that normally follows the player as an AI companion.
2. Camera and input per player, replication of the hero pawns and controllers, cutscene policy.

## Second player on the map (2026-10-30)

Result: the second player joins and stands on the map as **Donkey**, controlled over the network.
Verified in the host log (`CoopPlayerController0 player=TcpipConnection0 ... pawn: Donkey0`, moved to
the real start spot) and by looking at the windows (host shows Shrek with Donkey beside him).
Sources live in `local/shrek2-coop/ShrekCoop/Classes` (`CoopGame`, `CoopPlayerController`,
`CoopDebug`); build with `build.ps1`, test with `run2.ps1` (host plus client, separate settings
folders), watch with `show.ps1`. Not published yet (decide the repository first).

What it took, in order (each was a crash or a blocker, with the cause):
1. `foreach AllActors(...)` in my own function crashed the host. Walking `Level.ControllerList`
   instead works. Cause not proven; the bytecode comes from the editor's compiler.
2. `Possess` inside `Login` crashed: the client's connection is attached only after `Login`
   returns. Possession now happens in `PostLogin`.
3. The game's own hero controller (`DonkeyController`) on the joined client has no `BaseCam` camera and
   its HUD items read server-only actors: 30,000 "Accessed None" lines per minute, the window
   looked frozen. Player two now uses a stock `CoopPlayerController` (third-person chase camera) and
   `HUDType=Engine.HUD`.
4. Donkey sits at his intro-cutscene staging spot (about x=-17400); the hero is moved to the first
   `PlayerStart` of the current game state after possession.
5. Fields that differ between the editor's engine and the game's engine (for example `Pawn.Health`,
   `LevelInfo.PlayerHeroActor`) must be read as text (`GetPropertyText`) in code compiled with the
   editor, otherwise compile errors or crashes.

6. Joining during the intro and taking Donkey from his cutscene controller froze the host's intro for
   good (the sequence waits for his cue). Fixed: if `Hero.Controller` is a `KWCutController`, player
   two only watches him (`SetViewTarget`) and a one-second timer (`CoopAttach`) hands Donkey over when
   the cutscene releases him. Test t10 (join at host time 28.8 s): intro ended at 113 s, the host's Shrek
   got his pawn at 115 s, player two possessed Donkey at 113.2 s and stood at the start spot; 0 crashes in
   a 5-minute run, client log 489 lines with no spam. Nobody moved player two yet (no input), so
   movement and replication of a moving pawn are untested.

**Open problem (host crash on a late join).** If the client joins after the game has saved once, the host
crashes in `UPackageMap::Compute` (assertion `List(i).Linker` in `UnCoreNet.cpp:238`, found with Ghidra
in the game's `Core.dll`). Cause: the game's save (`SaveSlottedGame`, which sets `Level.LevelAction=2`)
makes the engine detach the level package's loader (log line `Unloading: Package 1_Shreks_Swamp`),
while the network package map built at level start still points at it. All successful joins so far
happened during the intro cutscene, before the first save. Consequences for the design: a join has to
happen before the first save of a level (lobby that waits for player two), or the map has to be
rebuilt after each save. Not solved.

Confirmed with a probe (test t14): `obj linkers` (a console command, callable from script through
`ConsoleCommand`, returns the list of open package loaders) shows the level package `1_Shreks_Swamp` at
t=3.4 s and **not any more at t=111.7 s**, right after the save (`Saving game...`, `Unloading: Package
1_Shreks_Swamp`; the listing shrank from 9453 to 9328 characters). The other probed packages (`ShGame`,
`KWGame`, `AmbientCreatures`, `ShrekCoop`, `AmbCreatureAnims`, `1_Shreks_Swamp_SM`) stay. So the save does
detach the level's loader, as suspected. In t11 to t14 the late client never got past loading its
local placeholder map, so the crash itself was not reproduced again; a repair by `obj load` was never
exercised. Two pitfalls: logging the whole 9 KB listing in one `Log` crashed the engine (log only
length and probes), and string parsing of that listing in script crashed it as well.
Decision (owner): avoid the problem by design, with a lobby where player two connects before the game
starts (see Plan).

Other notes:
- A game window that is not in the foreground does not progress: a client started in the background
  took almost three minutes to join. `show.ps1` keeps the client in front while it loads.
- Joining during the intro destroys Donkey's cutscene controller (`KWCutControllerII5`); the intro
  keeps running without him.
- The second player has no game HUD, no Shrek abilities (attack, potions) yet; the pawn is the game's
  own `Donkey`. Many game scripts look at `Level.PlayerHeroActor` (one global hero reference), for
  example enemies, crates, pickups: 80 places use `IsA('Shrek'|'Donkey'|...)`. Per-hero abilities come
  from the shared `ShHeroPawn`; `PIB` additionally can climb ladders.

## Plan (owner's decisions, 2026-10-30)

The mod is a broad "make the game better" mod with co-op as its foundation. Decisions given by the owner:

1. **Both players play the same character** (Shrek), so they have the same abilities. This replaces the
   Donkey experiment, where player two could not do everything player one can.
2. **Stronger enemies, a harder ("hardcore") game.**
3. **Money and health-recovery balance stay as they are** in the original game.
4. **Checkpoints:** solve the checkpoint problem. **Both players must pass a checkpoint** before it counts.
5. **Cutscenes:** during cutscenes the second player disappears (if he would otherwise appear in them).
6. **A new in-game menu** with the co-op settings and the lobby.
7. **Player two connects before the game starts** (in the lobby), not during or after play.
8. **Player two's character appears only after the cutscenes** (the intro included), not before. This
   refines items 5 and 7: the connection is made in the lobby, but his pawn is created or shown only
   once the opening cutscene has finished.
9. **Engine-side changes are done for modern PCs and technologies** (multi-core CPUs, fast SSDs, high
   resolutions and widescreen, current Windows), not for 2004 hardware limits. The save rework follows
   this: the old save is one synchronous 80 ms write on the game thread; on a modern machine the
   level should be serialized to memory in one short step and written to disk on a worker thread, with no
   saving screen and no freeze. How much of the 80 ms is serialization and how much is disk is unknown;
   measure it before deciding (see "Save system").
10. **Save system rework**: a checkpoint save must not stop the game, must not show the saving
   plaque, must not detach the level's loader, must leave player two out of the file, and counts only when
   both players are at the checkpoint (see "Save system: how it works today").

What follows from these decisions (derived from the findings above, not yet tested):
- Two Shreks: the second hero is a second pawn of the Shrek class (spawned, not taken from the level), with
  `Level.PlayerHeroActor` (one global hero reference used by about 80 scripts) needing a rule for who it
  points at. Story scripts that look for "the" Shrek may need per-player handling.
- The lobby also fits the **late-join crash**: the host waits in the lobby until player two is connected
  and only then starts the level, so nobody joins after the first save of a level.
- Checkpoints go through `SavePointFairy` / `SHSavePoint` and the game's save call
  (`SaveSlottedGame`); a checkpoint would need to count both players (both inside the trigger) before the
  save runs. To be read in the decompiled sources.
- "Disappears in cutscenes": hide and freeze player two's pawn while a `KWCutController` is active and
  bring him back to player one's position afterwards (the intro already shows how cutscenes take pawns).
- Harder enemies: scale health, damage and aggression of the enemy classes; money and health-pickup values
  untouched. Settings belong in the new menu.
- The menu has to be built on the game's own GUI classes (`KWGame` `MainMenuPage`, `OptionsPage` and the
  GUI package) and compiled with the editor's toolchain like the rest of the mod.

## Save system: how it works today (2026-10-30)

Sources: decompiled scripts in `local/shrek2-src`, and the game's own `Engine.dll` (copy) in Ghidra
(`FUN_10418de0` = the native save, `FUN_10419720` = the console command handler, `FUN_10422cb0` = the engine
tick; the addresses are image addresses of this build, not stable across builds).

**Who triggers a save** (all script, all on the host's hero controller):
- A checkpoint: `SHSavePoint` is touched by `Level.PlayerHeroActor` (the one global hero) -> its
  `SavePointFairy` controller goes to `HeroTouched` -> `ShHeroPawn.OnSaveGame()` -> `SHSavePoint.OnSaveGame`
  -> `ShHeroController.SaveGame()` which sets the slot, `SetSaveGameImage`, and `bQueuedToSaveGame = true`;
  then the fairy plays its magic animation and flies away. `SaveTimer` and the level-start autosave
  (`KWHeroController.OnEnginePreFirstTick`, `Level.AutoSaveAtLevelStartSlot`) call the same functions.
- `ShHeroController.SaveSlottedGame` and `KWHeroController.SaveSlottedGame` set `Level.LevelAction = 2`
  (LEVACT_Saving). `QuickSave` runs the console command `SaveGame 9`.

**What the engine does** (`FUN_10418de0(slot)`, runs synchronously inside one tick):
1. `LevelAction = Saving`; log `Saving into slot [n]: ...\Save\Save<n>.usa`.
2. Calls `PreSaveGame` then `SavePersistentData` on **every actor** of the level.
3. `GWarn->BeginSlowTask("Saving", ...)` (the engine's progress indicator).
4. `UObject::SavePackage(Level.Outer, Level, ..., filename)`: the **whole level package** is written
   (about 80 ms measured on the swamp level, `Save=79`); this resets the level package's loader.
5. Copies the per-level `Game<i>.usa` snapshot files next to it and deletes stale ones.
6. Sets a few `AMover` fields to -1, `EndSlowTask`, `LevelAction = None`, flushes the memory cache, calls
   `PostSaveGame` on every actor.

**Side effects that matter for co-op and for the owner's request**
- A hitch of the length of the save (no frames are drawn in between) and the "saving" indication:
  `ShHud.DrawLevelAction` draws the `saveimage` tile while `LevelAction == 2`, and `BeginSlowTask` shows the
  engine progress text.
- The loader of the level package is detached (the late-join crash above).
- The package contains **everything in the level**, including a second player's pawn and controller.
  On load the game restores actors from the package (`RestorePersistentData`, `PostPersistentDataRestored`),
  so a second hero stored in a save will confuse it (the "more than one hero" problem seen in other
  projects).
- Load goes through `?load=<slot>` / `ClientTravel` and `FUN_1041b480` ("Loading game").

**Rework: options**
- A. Cosmetics only (script): a HUD subclass that does not draw the saving tile. Does not remove the hitch
  or the loader problem.
- B. Native hook layer (owner agreed on 2026-10-30 to change the engine side too): a DLL loaded next to
  `Game.exe` (the sandbox already has such a proxy, `d3d8.dll`) hooks the engine's save routine and
  replaces it with a version that (1) does not show the saving indication, (2) keeps the level
  package's loader attached (or re-attaches it) so the network package map stays valid, (3) leaves out
  player two's actors, and (4) can run only when **both players** have reached the checkpoint. Also
  patches or avoids `UPackageMap::Compute` for entries without a loader.
- C. Replace the file save by a small **checkpoint record** (level, checkpoint, per-player position, health,
  inventory, the game's persistence flags) and rebuild the level state on load instead of dumping the
  level package. Biggest change, removes the hitch and the loader problem completely, needs a full
  re-implementation of what `SavePersistentData` and the package restore did.
Recommended order: B (hook, no plaque, loader kept, player two excluded, both-at-checkpoint rule), then
decide on C after measuring how big a save is in larger levels (the swamp level is small).

## Save rework, variant C: design (owner decision 2026-10-30)

Decision: no stock save at all. The game's level dump (`SavePackage` of the whole level) is replaced by a
small **checkpoint record**, and the game's save and checkpoint classes are replaced by the mod's own.
Reason given: the owner wants the game reworked, not patched, and does not want the stock functions kept.

**What already exists and can be reused (observed in the decompiled scripts)**
- The game has a **state layer**: `PersistentStore` (arrays `Keys` and `Values`, strings) in `KWGame`, native
  `CreateSlot/FindSlot`, with `SaveBool/Byte/Int/Float` and `Restore*`. Actors opt in through
  `SavePersistentData()` and `RestorePersistentData()` (plus `PrePersistentDataRestored` and
  `PostPersistentDataRestored`). Keys are `Level.ID + ActorName + "_suffix"`. Classes that implement
  it: `KWTrigger` (active flag), `KWPickup` (picked up, location), `KWMover`, `KWDecoration`, `KWGenericSpawner`,
  `BreakableObject` (destroyed), `Counter`, `RoundRobin`, `MaterialTrigger`, `PlayerStart`.
- It is used for level changes: `LevelInfo.ServerTravel` calls `SavePersistentData()` on every actor, the
  store goes into `KWWorldInfo.TempPersKeys/TempPersValues` (travel) and `PersistentStore.TravelPostAccept`
  copies it back; at every level start the engine calls `PrePersistentDataRestored`, `RestorePersistentData`
  and `PostPersistentDataRestored` (seen in the logs after `PostBeginPlay` of the game).
- The game state is a string, `KWGame.CurrentGameState` ("GSTATE000"...), set by `SetGameState`, passed on level
  changes as the URL option `?GameState=`.
- Inventory (coins, potions) lives on one shared actor, `Level.InventoryCarrierPawn` (`GetInventoryCount('Coin')`
  reads it). Only `Health` is copied by `ShHeroPawn.TravelPreAccept`. Some hero numbers are `globalconfig`
  (user ini): `bonuscoins`, `bonusHealth`, the first-strength-potion flags.
- Iterating actors works in code built with the editor (`foreach AllActors(Class'Engine.Actor', A)` counted
  1,800 actors, `Triggers` 44, no crash; the earlier host crash was probably the `return` inside a `foreach`).
  Enemies and in-progress scripted sequences are **not** in the state layer.

**Checkpoint record** (stored by the mod, small: a few hundred key/value pairs):
header (format version, time, map, game state, checkpoint name, slot), the `PersistentStore` pairs after calling
`SavePersistentData()` on every actor, the shared inventory counts, per-player data (position, rotation,
`Health`, `MaxHealth`, selected potion), the co-op settings. Not saved: enemy state (they come back as the
level starts), running cutscenes, projectiles.

**Load**: open the map with `?GameState=` and a mod option naming the record; the mod's game class fills the
`PersistentStore` from the record in `InitGame`/`PostBeginPlay`, before the engine's restore pass; after the
players exist, put them at the saved positions and restore health and inventory.

**How the stock classes are replaced without touching the game's files**: a mod `Mutator` (`CheckReplacement`
sees every actor when the level starts; the game already runs a base mutator) swaps `SHSavePoint` for the mod's
`CoopSavePoint` (touch rule: both players inside, then capture the record; no fairy sequence that freezes the
hero, no saving tile), swaps the hero controller for the mod's subclass of `ShrekController` (its
`SaveGame()` and `SaveSlottedGame()` no longer set `bQueuedToSaveGame` or `LevelAction`, so the engine's
native save is never entered), and scales enemies in place for the hardcore setting. The same mutator is the
place for the second Shrek and the cutscene hiding.

**Why this also fixes the other problems**: no `SavePackage` means the level's loader is never detached
(late-join crash gone), no `LevelAction=Saving` means no saving tile and no engine progress text, nothing
heavy runs on the game thread (a record of a few KB), and the second player is never part of a file.

**Build stages**
1. Mutator `CoopMutator` plus a log of what `CheckReplacement` sees at level start (order, count).
2. `CoopSave`: capture the record at a trigger (first by console command for testing), write it (config
   class or the game's ini mechanism), read it back and log it; measure time.
3. `CoopSavePoint` replacing `SHSavePoint`, with the both-players rule; stock hero controller swapped so the
   engine save is never reached; check that no `Saving game` appears in the log.
4. Load: option on the URL, store filling, positions, health and inventory; test: collect items, save at a
   checkpoint, quit, load, compare.
5. Autosave at level start and between levels through the same record.
Risks to check first: whether the store exists when `InitGame` runs; whether swapping the hero controller
keeps all hero code working; where to keep the files (the owner's `Documents\Shrek 2\Save` is for the stock
format; the mod should use its own folder or name).

## Save rework: stages 1 and 2 done (2026-10-30)

**Stage 1, the mutator.** `CoopGame.InitGame` adds `CoopMutator` (`AddMutator("ShrekCoop.CoopMutator")`).
`Actor.PreBeginPlay` calls `Level.Game.BaseMutator.CheckRelevance`, which reaches `CheckReplacement`. Observed
on the swamp level: it sees **all 1,800 actors** (126 classes) when the level starts, including `ShGame.Shrek`,
`ShGame.SavePointFairy`, `ShGame.ShrekController`, `ShGame.SHCompanionController`, `Engine.PlayerStart`,
`KWGame.PersistentStore` (the store exists by then), `ShGame.SHHud`, 31 `CutSceneTrigger`, 23 `Coin`, 13
`BriarPatch`. There is no `SHSavePoint` on this level; the checkpoint is a `SavePointFairy` placed directly, so the
checkpoint logic has to be read from `SavePointFairy` and its controller, not from `SHSavePoint` only.

**Stage 2, the record.** `CoopSaveData` (`PerObjectConfig`, file `ShrekCoopSave.ini`, one section per slot) and
`CoopGame.CaptureCheckpoint(slot, name)` write: map, game state, checkpoint name, time, the key/value pairs, coins,
one line per player. Verified: record written and read back (`keys=13 values=13`, map, state, stamp), no crash.
The pairs are the live `PersistentStore` plus what the ten persistent classes would write, produced by typed
`foreach` loops over `KWTrigger`, `KWPickup`, `KWMover`, `KWDecoration`, `KWGenericSpawner`, `BreakableObject`,
`Counter`, `RoundRobin`, `PlayerStart` (the keys and value strings are the game's own, so its
`RestorePersistentData` can read them back at load). `MaterialTrigger` (switch index per material) is not
written yet. Heroes and coins stay empty while a cutscene owns the players (the capture ran during the intro).
Cost: 20 captures without a file in one frame stayed under 50 ms (so about 2.5 ms each); one capture with the
file write is inside the normal frame noise of this level (the log shows 50 to 150 ms frames every few
seconds anyway). The file write is the part to move off the game thread later.

**Toolchain limits found on the way (matter for every later stage)**
- The Level Editor's UCC compiles against the *editor's* `Engine.u` and Master_64's rebuilt `KWGame`/`SHGame`,
  not against the game's. Members that exist only in the game's engine do not compile:
  `Actor.SavePersistentData`, `LevelInfo.PlayerHeroActor`, `LevelInfo.LevelAction` fields used as typed members,
  `GameInfo.PersistentStore`, `LevelInfo.InventoryCarrierPawn`. Workarounds that work: `GetPropertyText` and
  `SetPropertyText` for properties, finding objects by class (`foreach AllActors(Class'KWGame.PersistentStore', PS)`),
  and reproducing small engine-side loops in the mod's own code.
- UCC cannot be run against the game's real packages: the editor's `UCC.exe` with the game's `Core.dll` and
  `Engine.dll` dies in an assertion (`UnObjBas.h:1789`), and with the editor's DLLs the game's `Core.u` fails to
  bind native functions (`NeedSAPFont`). One import (`appSaveStringToFile`, signature differs) had to be patched
  in a copy of `UCC.exe` to even start it. A native bridge would remove this class of problem: a DLL that
  registers a native in the engine's native table can call any game function by name.
- A string longer than a few KB passed to `Log` crashed the engine, and a string-parsing loop over a 9 KB
  `ConsoleCommand("obj linkers")` result did too.
- `return` inside a `foreach` and a typed `foreach` over a class unrelated to the out variable both break
  (the first at runtime in this engine, the second at compile time).
- A tiny proxy `shfolder.dll` (source kept in `local/shrek2-tools/shfolder`) redirects the Documents folder of
  tools through `SHREK2_DOCS`; the same is done for the game by the `d3d8.dll` proxy.

## Save rework: stage 3a done, the stock save is out of the loop (2026-10-30)

**Finding: one choke point.** Every save trigger of the game ends in `ShHeroPawn.OnSaveGame()`: the fairy's
`Touch`, the fairy controller's `HeroTouched`, `SHSmartStart`, `SaveTimer`, the wanted poster, the bonus-level
timer, `SHSavePoint`, and `ShHeroController.SaveSlottedGame` (which also sets `LevelAction = 2`). That function
fills the stock save-slot UI info (`SaveInfo`, written to the ini) and then calls
`ShHeroController(Level.PlayerHeroActor.Controller).SaveGame()`, which sets `bQueuedToSaveGame = true`; the engine
turns that into the native save. Level-start autosave also goes through `SaveSlottedGame` (slot 1 here, at the
end of the intro).

**What was built.** `CoopShrekController extends ShrekController` overrides `SaveGame()` and `SaveSlottedGame()`
and calls `CoopGame.OnCheckpointRequest` instead of queuing the engine save (requests within one second are
merged). The mutator sets `Shrek.DefaultPlayerControllerClass` to the new controller, so the game's own `Login`
makes the host's controller from it (the level did not hold a placed hero controller at that time; the removal
branch in `CheckReplacement` never fired).

**Verified (host alone, 150 s, and a second run with a late client):**
- `CoopShrekController0 got player WindowsViewport0`: the host plays with the mod's controller. HUD, health bar,
  potion, coin bag, Shrek and Donkey in the frame (screenshot), the intro ends and Shrek gets his pawn.
- At the end of the intro (t=110 s) the autosave request is intercepted: `checkpoint requested by
  CoopShrekController0 (SaveSlottedGame 1)` and the record is written with `heroes=1`. **No** `Saving game`,
  `Saving into slot` or `SetSaveGameImage` line in the log, no save file written by the engine.
- The loader of the level package stays: the `obj linkers` probe shows the same list before and after the
  autosave (in the stock flow it shrank at t=111.7 s and `1_Shreks_Swamp` disappeared). So the cause of the
  host crash on a late join (`UPackageMap::Compute`) is gone. Zero `Critical` lines in both runs.
- Open: a client started late (after about 110 s of host time) connects (`NetComeGo Open`, `HELLO` arrives) but
  never finishes loading its own placeholder map (client log stops at `Initialising Karma for Level`), so the
  join itself could not be completed in that situation. Early joins still work. Cause unknown; it is on the
  client side, not in the host. The lobby design (connect before the game starts) avoids the situation.

## Save rework: stage 4a done, world state loads from the record (2026-10-30)

Load is started with the URL option `?CoopLoad=<slot>` (`CoopGame.InitGame` reads the record with
`new(None, Slot) CoopSaveData` and checks the map). The saved pairs are put into the game's `PersistentStore`
with `SaveValue` **by the mutator when it sees the store actor start** (`CheckReplacement` of
`KWGame.PersistentStore`): the store does not exist yet in the game's `PostBeginPlay`, and in the mutator's
call it exists and keeps the pairs. The game's own restore pass then reads them.

Test (host alone, no input): run 1 marked `BreakableCrate2` as destroyed (`WasDestroyed=1`), took a
checkpoint at t=20 s (`Keys=BreakableCrate2_WasDestroyed`, `Values=1`, other breakables `0`). Run 2 started with
`?CoopLoad=test`: log `load: store had 0 pairs, now 13 (record 13)`; at t=6.4 s **crates=3** (baseline run:
4), door blocks 8 and coins 23 unchanged, and the actor count is two lower. Zero `Critical`. So a level can be
re-entered from a small record without the stock level dump.

Findings and gaps:
- The record file lands in `System\ShrekCoopSave.ini` (the config name decides the folder); in a player's
  install that is the game folder. It needs a per-profile place before release.
- Not yet applied on load: the players' positions, health, coins and potions (the record has them), and the
  skip of the opening cutscene (the intro still plays after a load, because the level starts as a fresh
  level; the stock game avoids it through its `bLoadFromSaveGame` path).
- The record keys per breakable are `<Name>_WasDestroyed` without the level id (the game's own scheme): a
  second level with an object of the same name would clash. To check when other levels are tested.

## Save rework: stage 4b done, hero state loads and the intro is skipped (2026-10-30)

How the game starts the opening cutscene: the level's `PlayerStart` has an `Event` (here `Cut_NEWSwampIntro`)
that the `CutFactory` plays when the player spawns. The game's "smart start" (arriving from another level)
calls `ShHeroController.ClearPlayerStartEvents()`, which sets every `PlayerStart.Event` to `None`, and a stock
load passes `bLoadFromSaveGame = true` into `OnEnginePreFirstTick`, which also skips the level-start autosave.

`CoopShrekController` overrides `OnEnginePreFirstTick`: when the mod is loading a record (or the debug option
`?CoopSkipIntro=1` is given) it clears the `PlayerStart` events itself, passes `true` to the game's code, and
afterwards `CoopGame.ApplyHero` puts the saved hero state back (position, yaw, `Health`, coins through
`AddToInventoryCollection(CoinCollection, difference)`).

Test (host alone): run 1 with `?CoopSkipIntro=1`: no intro lines, the hero is free from t=0 (`pawn=Shrek0`,
`PlayerWalking`), the test moved him 300 units, set `Health` 37, added 25 coins and took a checkpoint
(`heroes=1 coins=25`). Run 2 with `?CoopLoad=test`: `hero Shrek0 placed at -12558.33,1234.32,-247.40 yaw 49352
health 37.000000`, `coins were 0, record 25, now 25`, `crates=3`, and no `NEWSWAMPINTRO.MAIN` step in the log
(the cutscene does not play). Zero `Critical`.

Open: only the first hero line is applied (single player); potions and the other inventory collections are
not recorded yet (only coins); `Health` is restored as text. The debug mutations (crate, hero) still run in
every session of the test build (`bMutateTest` in `CoopDebug`) and must be switched off for any real use.

## Both players and the checkpoint, the leash, the exits (2026-10-30)

Owner's rules: a checkpoint counts only when **both players have passed it**; a partner must not run away
from his friend: either he is brought back to the checkpoint, or the level change must not happen until the
second player is at that point.

**Checkpoint rule** (`CoopGame.OnCheckpointRequest`, `MarkPassed`, `AllPassed`, `Poll` from `CoopTicker`, every
half second). A request (from `OnSaveGame`, i.e. the fairy, the autosave, ...) fixes the place of the
checkpoint (the requester's position). A player has *passed* it once he has been within `CheckpointRadius`
(1500 units) of that place, at any time; leaving again does not undo it. The record is taken when every
player with a pawn has passed it. A second request at the same place is merged; a request at another place
replaces the waiting one. Verified (host plus joined client): everybody there: counts at once (`heroes=2` in
the record); partner far away: `checkpoint waits ... 1 of 2 have passed`; partner arrives later: counts.

**Leash** (`CheckLeash`, same heartbeat). Two players farther apart than `LeashDistance` (5000) for longer
than `LeashGrace` (6 s): the player who is ahead (farther from the last counted checkpoint, or from the level
start) gets the message "Wait for your partner" and is then moved to the last checkpoint if his partner is within
`LeashDistance` of it, otherwise next to his partner. Verified: `leash: ... CoopPlayerController0 is returned
to the last checkpoint at -12557.52,1233.12,-247.40` and the waiting checkpoint counted in the same second.
The "brought to his partner" branch was not exercised (the test positions were close to each other). Two players
only; a third player is not considered.

**Exits** (`RegisterExit`, `UpdateExits`). The mutator registers every `ChangeLevelTrigger` (two on the swamp
level, both to `2_Carriage_Hijack`). An exit works only while every player is within `ExitRadius` (1500) of it;
otherwise its collision is switched off, so the game's own trigger and level-change code never runs and nothing
needs to be undone (calling `ServerTravel` and cancelling it would leave the game state advanced and a fade
started). Verified: the host stood at an exit with the partner far away: nothing happened; when the partner
arrived the exit opened and, because the host was standing inside, **the trigger fired at once**:
`ProcessServerTravel: 2_Carriage_Hijack.unr`, then `LoadMap 2_Carriage_Hijack ...?Game=ShrekCoop.CoopGame?listen`
(the URL keeps the mod's game class and options) and the mod registered the exits of the new level. Not covered:
level changes that are not triggers (cutscene actions `KWACTION_ChangeLevel`, `KWCutScene` commands,
`SHMovieManager`, `bonusLevelTransferTimer`), what the joined client does after the travel, and a third player.

**Test stand**: `?CoopTest=1` (state mutations, test checkpoint, the rule/leash/exit sequence), `?CoopSkipIntro=1`,
`?CoopLoad=<slot>`. `run2.ps1` starts a host and a client; the mod writes a `status` record (`joined`) when the
client logs in, and the script restarts a client that does not join within 75 s (up to three tries): the client
sometimes hangs while loading its own placeholder map (log ends at `Initialising Karma for Level`), early or
late, about one run in three or four. Cause unknown.

**Still to do in stage 3:** the rule that both players must have reached a checkpoint before it counts
(distance of each player to the fairy's place, kept by the mutator), re-capture the coins and potions
(`coins=0` here), `MaterialTrigger` pairs, and replacing the fairy's visible "saving" sequence if it freezes
the hero (the fairy still flies in and plays its animation; nothing stops the hero in the log).

## Unknowns

- Whether this PC build has any multiplayer or split-screen mode at all.
- UE2 build number (look in `Engine.dll` `GBuildLabel` / package versions).
- Whether the Hiver loader and Master_64 SDK work on the Russian 1C edition (they target English).
- How the story levels run: loading, level transitions, save format, character switching
  (Shrek, Donkey, Puss in Boots, Fairy Godmother's Monster).
- Licenses of the Master_64 and SDK projects (itch pages: "open-source to an extent", credit
  required, contact before publishing). Check before building on them.
- Anti-cheat or online services: none seen (offline game, no launcher).

## Next steps (proposed, nothing done)

1. Owner confirms what "co-op" should mean: two local players on one screen, or online.
2. Copy the install to a test folder under `local/`, hash the copy, never run from the original.
3. Decompile `SHGame.u`/`KWGame.u` (UE2 package tools) and read the player controller, party
   switching and level-load code. Check whether a second `PlayerController` / `ViewPort` exists.
4. Check `Engine.dll` for `UViewport`/splitscreen and `IpDrv.dll` listen-server code paths.
5. Run the remaining research.md searches and open a "claim a game" issue.
6. Try launching the copy and entering `open <map>?listen` style commands only on the copy.

## Russian texture adaptation (comparison of the 1C install against the English baseline)

Method (observation): for every `UTexture` in the 12 packages that differ between the Russian install
and the English Level Editor set, the first mip's bytes (read by StorageOffset/StorageSize from the
package file) were hashed and compared per object path. Only mips[0] was compared.

Russian-adapted textures (pixel data differs), by package:

- `storybookanimTX`: 15 shared textures differ (character pages: rumple, georgie, tom, hare, goldi,
  emperor, Chicken, wolf, marge, humpty, knave, bopeep; In-Laws_1a, In-Laws_1b, Title_Page);
  RU-only: piedpiper, giant, pinocchio.
- `Shrek2_Univ_Tex.PickUps`: poster1..12_sm, herobar_tx, herocrate_tx.
- `SH_Menu.Wanted_Posters`: poster1..12 (only 3 of 15 textures are identical).
- `SH_Hud.Loading_Elements`: loading, loading_solid, saving, TimesUp.
- `EnvAnimsTx`: tour_sign, Hero_Arm, FGM_Menu, flash, Yelcab_LoPoly_TPage_tx, PaddyWagon_Tpage_tx.
- `10_Castle_Siege_Tex`: PaddyWagon_Tpage_tx, Yelcab_LoPoly_TPage_tx.
- `4_FGM_PIB_Tex`: sign_4, sign_5, FGM_Banner.
- `3_The_Hunt_Tex`: cauldron, signs (plus water_base / water_base_noleaves / water_sewer_clean,
  which differ by name between sets, probably not localization).
- `6_Hamlet_Tex`: sign_welcome2. `1_Shreks_Swamp_Tex`: sign_stayout.
  `FGM_Potion_Menu.new_drivethru`: FGM_Drvthru_Main3.
- `SH_Fonts`: the Russian set has the glyph pages SH*InkFont_Page* (13), English has `*_New` pages (9).
  The font textures must be kept as they are.

Everything else in these packages (hundreds of textures) is identical to English, so a pack of new
textures only has to keep the ~65 textures above. Guess (unverified): a pack that replaces whole
packages would overwrite them; replacing per texture by name avoids that.

## ShrekHD.zip (owner's HD texture pack, downloaded from the owner's server)

Identity: ShrekHD.zip, 706,482,733 bytes, SHA-256 `6d5bbd94d35320370d2e349794e33e0de6d11411bc2e959af0afcde85e720596`;
unpacked in `local/shrek2-hd/x/Shrek2HD` (not committed). Source Nexus page: unknown (the owner did not name it).

Observations:
- Contents: `LocalMips_0.tfc` (1.7 GB), `Shrek 2.TFCMapping`, `GameProfile.xml` (`enableCustomTFCs="true"`,
  package folders System/Animations/Maps/Sounds/Music/StaticMeshes/Textures), `GameProfile.IdRemappings.xml`,
  `ObjectDescriptors.xml`, `PackageExtensions.xml`. No readme, no installer, no exe.
- This is the "texture file cache" mod layout known from UE3 games (a `<Game>.TFCMapping` file plus `LocalMips_N.tfc`).
  Stock UE2.5 packages (version 129) have no external mip storage, so the pack needs a tool or engine patch that is
  not in the archive. How it is installed: `unknown`.
- The mapping holds 1251 texture entries by object path without the package name. Each entry lists 9 mips; for
  `signs\sign_welcome2` the top mip is 512x512 where the game has 256x256, so about 2x per axis.
- Overlap with the Russian-adapted list above (matching by name only, so unverified): present are georgie, goldi,
  emperor, marge, bopeep, Title_Page, In-Laws_1a/1b, PickUps herobar_tx / herocrate_tx, tour_sign, Hero_Arm,
  flash, the two truck atlases, sign_4, sign_5, FGM_Banner, cauldron, signs, sign_welcome2, sign_stayout,
  SH_Menu poster1/poster2. Not present: the SH_Hud loading/saving tiles, poster3..12, the *_sm posters, fonts.

## HD texture pack installed by our own tool; subtitles

Texture pack (observations, run on a copy): the pack's `LocalMips_0.tfc` holds ready mips (DXT1, DXT5 or
BGRA8) and `Shrek 2.TFCMapping` lists 1255 entries (object path without package, mip offsets and sizes). The
TFC Installer from the same author targets UE3; stock UE2.5 packages (v129) cannot reference external mips.
Our tool (private, `local/shrek2-hd/tool`) writes the HD mips into the texture exports of the `.utx` files
instead: new export bytes are appended to the package, the export table is rewritten at the end and the header
points to it. Result: 1277 textures patched in 33 packages, 25 Russian-adapted ones skipped (they stay Russian
at original size). Verified in the game: the log shows `tree_5` 1024x1024, `water_base` 2048x2048 (DXT5); on
screenshots at 1600x900 foliage and cliffs are visibly sharper than the original. At 640x480 the difference
is hard to see.

UE2 package facts used: a bool property carries its size byte when the info byte says so (size code 5); a
texture export is properties, then the mip array with a lazy-array skip pointer that is an absolute file position.

Subtitles (observation): the stock controller `KWCutTextController` draws a black bar and blue text. The mod
replaces it with its own controller (white text, name of the speaker in a soft colour, light shadow, translucent
dark band behind the lines). The game passes only the text to the HUD, not the dialog key, so the speaker is
found by the text: a table text-hash -> speaker code is built from the game's own dialog files
(`HpDialog.*`, `BumpDialog.*`, keys `pc_<speaker>_...`) and shipped as a localization file. Short lines said by
several characters are left without a name on purpose (149 of 2650 in the Russian set).

The mod was renamed to Shrek 2 Enhanced (package `Enhanced`); co-op is one of its features.

## Russian-adapted textures on the HD pack: what worked

Observation: 65 textures of the Russian install differ from the English ones. Compared per pixel at the original size:
about 20 differ only by the lettering (under 12% of the pixels), about 30 differ in the picture itself (15-50%),
8 are already drawn at twice the English size, 3 exist only in the Russian set.

What worked (private tool, run on copies): for lettering-only textures take the HD English picture, find the
English letters (by the Russian/English difference, or by the letters' own colour when the difference also
catches artwork), rebuild the background (smooth tone from the surroundings plus the grain of a quilted patch fill, so
no seams), then put the lettering on top and rebuild every mip level of the changed area.
- Lettering traced from the Russian original (crisp edges from the low-resolution glyphs; paint look on wood: warm
  off-white, grain showing through, rough edge) looks like the original and natural.
- A system font set on top looked foreign; a text in a book font on a sign that locals painted looked wrong. For such
  signs the lettering is drawn letter by letter, capitals with random size, tilt and baseline shift, rough paint edge,
  the colour of the English original.
Eight textures are done this way so far (well sign, cauldron, title page, two In-Laws pages, hero arm, two truck
atlases of one package). Open: poster sets, the ~30 pictures that differ, loading tiles.

Test harness note: the second Shrek must be placed on a floor at the host's height in sight of the host
(a ring spot over a ledge killed it by a fall of 119 units); the client of the two-process test stalled while
loading its local map with idle CPU: the main thread sat in Sleep. The cause is that the game sleeps while its window
is not the foreground window (and its connection then times out after 15 s). Windows refuses SetForegroundWindow
from a background process; faking an Alt press and attaching to the foreground thread's input queue lets it through,
and the test has to hold the client's window in front for the whole run.

## Friendly fire (setting, off by default)

The stock hero pawn refuses every hit from another hero (`ShHeroPawn.TakeDamage`: instigator is a hero -> return) and
the attack search skips pawns with `bIsAFriend` (true for heroes). The mod's pawn for player two overrides both
`TakeDamage` and `HitSHPawn`: with `FriendlyFire` > 0 (a damage scale, URL option `?FriendlyFire=0.5`) the hit goes
through with the scale and without an instigator (so the stock check does not refuse it), and `bIsAFriend` of both
Shreks is cleared. Test on a listen server with a second player: hit of 10 with the scale 0 -> health 100 -> 100;
with 0.5 -> 95. Not tested: real attacks by input (player two has no combat input yet).

## Player two's view: camera, animations, input (observations on a listen server plus one client)

- The game sleeps while its window is not the foreground window; a test harness must find the game window (the
  process's main window is its log console) and keep it in front.
- A joined client had no camera during cutscenes (it spectated its own controller). The cutscene camera of the host is
  computed by the game's `PlayerCalcView`; the server calls it every frame, moves a replicated invisible actor to that
  pose and makes it the view target of the second player, who then watches the same shots. After the cutscene the view
  goes back to his Shrek (a chase camera looking the way the host's does, a little from above: foliage has no collision
  for the camera).
- The other machine's pawn stood in the T pose: pawns of this single-player game do not send their animation state.
  Setting `Actor.bReplicateAnimations` on every pawn (done in the mutator when a pawn is created) is enough: the
  host's Shrek and the Donkey animate on the client.
- Keys reach the client (movement works). The hero's attack/pick up/throw is one server call
  (`ShHeroPawn.DoSomeAction`), sent from the client by an RPC.
- Player two is placed 125 units from the host on a floor at the host's height in sight of the host.

## Waiting for player two before the opening cutscene (option `EnhWait`)

The opening cutscene starts from the PlayerStart's event. With `?EnhWait=1` the mod takes the event off at the level
start, shows "waiting for player two" on the host's screen and sends the event 3 s after player two has joined (the host's
fire key starts the game alone). Player two's Shrek appears at once next to the host's, is hidden during the cutscene
(his camera is the host's cutscene camera) and comes back after it. Observation, one run: held at 0 s, player two
joined at 31 s, released at 47 s, the first checkpoint after the cutscene passed by both players at 157 s.
The chase camera of player two is computed by the mod (eye of his Shrek, straight back along the controller's
rotation, pulled in at geometry), the yaw after a cutscene comes from the host Shrek's facing, not from the host's
controller (its rotation is arbitrary after a cutscene).

## Level change with a client, without a fallback map or a waiting room (engine patch + script)

Observations (listen server on one PC, client on the same PC; stock `Engine.dll` of the 1C edition, sha256 79eb368b...):
- On `ServerTravel` the host closes the listening socket while it loads, the client's first join request is lost, and the
  engine neither repeats it nor keeps the old level alive: `ULevel::TickNetClient` (Engine.dll RVA 0x136e50) puts the travel
  `?closed` on the viewport when the old connection is closed, and that cancels the pending connection; the client then
  browses to the default map from `[URL] Map=` (`HP-Test.unr`, which does not exist in this game), in an endless loop.
- A second `Browse` while the old level still ticks crashes the client (`TickNetClient`, `UpdatePreNet`, `UpdateTime`): the
  old level keeps a net driver pointer that the pending connection already replaced.

What worked (all in a copy of the game, the patch is a script that checks the original bytes and never edits the input):
1. `UGameEngine::Tick` (RVA 0x122cb0): the tick of the current level is skipped while `UGameEngine+0x13c` (the pending
   level) is set; the old level stays on the screen as the last frame. The extra test sits in padding before the function.
2. `ULevel::TickNetClient`: checks that the net driver and the server connection exist, and skips the `?closed` travel
   while a pending level exists.
3. A script on the client (a viewport `Interaction`, which is ticked in every state while the old level is not) repeats
   `open <host>` every 3 s until the host answers. Result in one run: three requests, then "Welcomed by server" for the
   second level, no `?closed`, no missing-map errors, no crash; the host logged the client's login 5.5 s after its
   new level started.
Not tested: slow networks, several clients, the real cutscenes of the second level.

## Player two's mouse look and the default map (2026-10-30, not yet run in game)

Cause of "the client's camera does not move in all directions" (derived from the decompiled input classes, see
`GAME-STUDY.md` section 4): the joined client's controller is the stock Unreal `PlayerController`, whose `PlayerInput`
sends the vertical mouse to `aForward` (walk) unless free look is held, and it has no `aArrowRight`/`aArrowUp` axes that
the game binds to the arrow keys. Change: `EnhancedInput` (a `PlayerInput` within the client controller) always looks with
the mouse and reads the arrow keys; the controller declares the two axes and names the class in `InputClass`. It compiles
(0 errors, 0 warnings). **Not run in the game yet.**

The client does not see its own attack animations: derived only. The engine's `Pawn.PossessedBy` sets `RemoteRole =
ROLE_AutonomousProxy` on a networked player's pawn, `SimAnim` is replicated to every client but the native side most
likely applies it to simulated proxies only. Unknown until a run logs the client's pawn animation while it attacks.

Installer: sets `Map=Book_FrontEnd.unr` in the install's `System\Default.ini` and in the player's `Game.ini` (the engine's
fallback `HP-Test.unr` is not in the game), keeps `.enhanced-backup` copies, the uninstall restores them. Tested on a
throwaway copy: install, check, uninstall, hashes of both files equal to the originals. New parameter `-DocsDir`.

## Player two's camera, quiet tests, cutscene overlap (2026-10-30 night)

Observed (logs of the scripted client, `[SDBG] c-view`, plus window pictures):
- The joined client's controller `Rotation` was put back to a constant value on **every frame by something outside the script** (the
  yaw before `UpdateRotation` was the same each frame, with the stock one the turn lasted one frame). The controller now keeps its own view
  angles (`MyView`), turns them from `aTurn`/`aLookUp`, turns the pawn with them, takes `ClientSetRotation` from the server as the new angles,
  and the camera and the walking direction (`GetRotationForPawnMove`) use `MyView`. Result in a scripted run: the arrow key turns a full
  circle, the mouse turns and tilts (pitch limits +18000 / 49152 as in the stock controller), and after the turn the pawn walks the new way.
- With `EnhancedInput` the vertical mouse looks instead of walking (see `GAME-STUDY.md`, input).
- The client sees its own walk and its own attack animation (window pictures of a scripted run: running pose, both arms up for the attack).
  The replicated `SimAnim` stays `Idle` while the pawn walks; the walk comes from the local pawn code. The earlier report "the client does
  not see its own combat animations" was **not reproduced** with the bot (the attack runs through `ServerAction`); a run with a real keyboard
  on the owner's side is still the final check.
- Two swamp cutscene triggers (`SWAMPBOUNCY`, `SWAMPMOVE`) lay next to the spawn spot of player two. He touched both at once, the two scenes ran
  over each other, `KWCutController.UnPossess` found no pawn, and the host stayed in a frozen camera with the Donkey's subtitle on the screen
  (the owner saw this as "subtitles hung" and a looping Donkey). Fix: `EnhancedShrek.IsRelevantToTrigger` refuses `CutSceneTrigger`: only the
  host's Shrek sets off cutscenes. Verified: no scene at the spawn, no stuck subtitle.
- Hint cutscenes also repeated whenever any hero stepped on the trigger again: `ReTriggerDelay` of every `CutSceneTrigger` is raised to 40 s
  (`EnhancedMutator`). The client keeps its `CommentaryManager` actors paused (`bAmPaused`), so the lines are not said a second time out of
  step (the managers exist on every machine). Not verified by ear.

Quiet test rig (all in `local/`, nothing in the owner's install): `run3.ps1` starts the sandbox host and client on the **second monitor** and
takes no focus, mouse or keyboard from the person at the PC. `tools/quiet` is a `dinput8.dll` proxy that is only active with `SHREK2_QUIET`:
windows are created `WS_EX_NOACTIVATE` at `SHREK2_POS`, the game is told it is the foreground window, `SetCursorPos`/`ClipCursor`/`SetCapture`
are no-ops, `GetCursorPos` returns the window centre and every DirectInput device reads as idle; the script disables the windows for the
person's input. The client plays a scripted input (`bTestBot` in its `User.ini`, run through the same `EnhancedInput` code). Sound is muted
by volume 0 in the test profiles. **Do not use `-nosound`**: a cutscene waits for the end of the voice line, without sound the scene never
ends and the subtitle hangs.

## Co-op lobby, network search, UPnP, cutscene gates, HUD (2026-10-31)

Observed / done (every item was run in the sandbox copy with two game windows; the real keyboard and mouse were not used):

**Menu.** The main page of the book (`EnhancedFEPage`, opened in place of the stock page: `EnhancedHeroController.ClientOpenMenu` renames
`SHGame.ShFEGUIPage`, and a stock page that shows up through `Controller.ReplaceMenu` is swapped in the next tick) has four buttons: Single player,
Co-op mode, Settings, Exit. The six save slots moved to their own page (`EnhancedSavesPage`, the stock page with Settings and Exit hidden and a Back
button). New buttons are made with `AddComponent("GUI.GUIButton")` and need `Style = Controller.GetStyle("SHBTNOptionsStyle")` set by hand (setting only
`StyleName` after the page's `InitComponent` does nothing: the buttons come out grey). Pages open with the book's page turn
(`SHMenuBook.NextMenuPage` + state `TurnPageForward` / `TurnPageBackward`, the same call the stock Settings and Exit pages use); a guest has no
hero controller to drive the book, so his page is simply replaced. Pages of the previous level stay open across a level change (the GUI controller
belongs to the viewport): every controller closes all pages in its first tick.

**Co-op pages** (`EnhancedBookPage` base): `EnhancedLobbyPage` (nickname, find a game on the network, address + password, create a game),
`EnhancedLanPage` (the list of games found, a click joins), `EnhancedHostPage` (name, password, friendly fire; UPnP is always on),
`EnhancedRoomPage` (players, address, UPnP status, the save to load, Ready / Start). Settings the host chose are kept in `User.ini`
(`EnhancedLobbySettings`: name, password, friendly fire, nickname, the list of co-op save slots). The nickname is required before find / connect /
create and is set as the player's name after login (`ChangeName` for the host, `SetName` from the guest): the URL option `?Name=` cannot be used,
the engine takes the **first** `Name=` of the merged URL. "Create a game" loads the front-end level again as a listen server (`?listen?Lobby=host`);
the options of the old URL are merged into the new one (`EnhMenu` etc. carry over). The game answers the LAN question, the guest joins with the
password in the URL (`?Pass=`), the host refuses a wrong one in `PreLogin`. A refused or failed join leaves a one-line note in `User.ini`
(`JoinNote`) that the lobby page shows once. The start is gated: at least `LobbyMin` (2) players and every guest ready; `LobbyMax` is 2 for now.
**Planned: 2 to 4 players.** The lobby and the room are written for a count (lines, `LobbyMax`), the game itself spawns one second Shrek, one
camera mirror and a two-player leash; they need to be generalized before `LobbyMax` is raised.

**Network without a script package.** The retail game ships `IpDrv.dll` (with the natives of `UdpLink` / `TcpLink`) but **no `IpDrv.u`**. The Level
Editor has one; its class texts export with `UCC batchexport IpDrv.u Class uc <dir>` (`InternetLink`, `UdpLink`; `TcpLink` has its text in the
package file but the exporter stops on it). The mod ships its own `IpDrv.u` (three classes, 10 KB, built in a scratch copy of the editor folder with
a compile list of `Core`, `Engine`, `IpDrv`); natives bind by name. Verified: UDP broadcast search (`EnhancedLanBeacon`: question `ENH2?`, answer
`ENH2!port|name|map|players|max|build|locked`), TCP to the router (UPnP). The search asks the limited broadcast, the broadcast of this PC's /24, the
fixed ranges of Radmin VPN (26.x), Hamachi (25.x) and Tunngle (7.x), and `ExtraTargets` of `User.ini` (the installer writes the broadcast address of every
adapter of the PC there). Radmin VPN is a virtual local network, so it needs no mode of its own. `GetLocalIP` returns one address only.
**UPnP** (`EnhancedUpnp`): SSDP search (multicast, and straight to the first and last address of this PC's network, as the MW2 mod does: this PC has
several adapters and the multicast leaves by the wrong one; routers answer a search sent to them), the description file, the control URL of
`WANIPConnection`, `GetExternalIPAddress`, `AddPortMapping` (UDP 7777, lease 7200 s, a retry with lease 0 on error 725). Verified on the owner's router:
found, external address read, the port opened. **Test incident:** the first lobby test had UPnP on by default and opened port 7777 on the owner's router
without being asked; it was removed at once with `DeletePortMapping` (the router answered "no such entry" afterwards). Tests now run with
`bUpnp=False` in the test profile.

**Co-op saves.** A counted checkpoint of a co-op game (a session id travels in the URL, `?EnhSession=`) is written to the slot `coop_<id>`
(`EnhancedSaveData` now also holds the lobby title, the players' nicknames and the session) and the slot is put first in the registry
(`EnhancedLobbySettings.CoopSaves`, newest eight). The host picks a save in the room; Start travels to its map with `?EnhLoad=<slot>`. `PerObjectConfig`
writes the section as `[<slot>]`, not `[<slot> EnhancedSaveData]`. Verified: a run created `coop_c20261031110044`; a second run loaded it from the room
(13 keys, hero placed, both players in the level).

**Cutscene gates** (`EnhancedGame.GateTick`, every frame). Each `CutSceneTrigger` is registered by the mutator; its collision is switched off (so it cannot
fire by itself) and the game tests each player's position against its volume. A player who has passed waits; when every connected player (also one who has
no Shrek yet) has passed, the game calls the trigger's own `Trigger`. The player who came first may not go farther than `GateLeash` (900 units) from
the trigger: he is put back on the circle and a line on the screen asks him to wait (sent through the subtitle controller for the host, a replicated
`GateNote` for a guest). After `GateTimeout` (90 s) the scene starts anyway, so a partner who skips an optional trigger cannot trap the first player.
After a level change the guests come back a few seconds after the host: `?EnhPlayers=<n>` makes the gates wait for them. Verified with a scripted run
(`?EnhGateTest=1`): host put into a gate, no scene; host thrown 1300 units away, clamped to 892; the second player put in, the scene starts at once.
Start-of-level gate: both pass within a second of the second Shrek's spawn, the scene starts for both. Not verified: that the waiting line is visible on the
screen (the HUD route worked in the log, the pictures did not show it), play with real input.
This replaces the earlier `EnhancedShrek.IsRelevantToTrigger` workaround.

**HUD.** In the first runs of the mod the HUD (health, potions, coins) was never drawn, also in the owner's install. Two causes (details in `AUDIT.md`,
A1): the HUD class skipped the stock creation of the HUD items, and its `PostRender` override made its `Super` call bind to the engine's HUD instead of
`KWHud`, because **the mod is compiled against the Level Editor's older copies of `KWGame` / `SHGame`**. Same family of bug: reading `Pawn.Health` as a
variable crashed the client in `HUD.PostRender` (the type differs between the editor's `Engine.u` and the retail one); `GetPropertyText("Health")` works.
Rule: in this mod read and call stock members of game classes through text properties or functions that exist in both versions, and check any
override of a stock function. The guest's HUD (`EnhancedGuestHud`) draws a health bar with the stock pictures and the waiting line.

**Installer** (`dist/install.ps1`, tested on a throwaway copy: install, check, uninstall): also copies `IpDrv.u`, sets `DefaultGame=Enhanced.EnhancedGame`
next to `Map=Book_FrontEnd.unr` in the two ini files (backups), writes the `ExtraTargets` of this PC to `User.ini`, and the uninstall removes the mod's
`[Enhanced.*]` sections of `User.ini`.

Warnings in the game log: the menu level wrote ~11 000 `PlayerMove` warnings a minute (hero controller without a pawn); fixed. See `AUDIT.md`.

Open / unknown: the waiting line on screen; real keyboard and mouse in the new pages; the lobby with 3 and 4 players; at a 1280 x 720 window one picture
showed three Shrek models around the camera (not seen at 640 x 480; cause unknown); the sound desync report; Hor+ field of view, large-address-aware and
DPI-awareness flags (see `AUDIT.md`).

## Errors pass 2, death in co-op, enemy scaling, installer flags (2026-10-31, later)

Done and run (scripted two-window runs): **the waiting line is visible** ("wait for your partner", as a subtitle line, sent from the game's per-frame tick:
the HUD actor itself gets no tick, and a `PostRender` override must not be used, see the HUD entry above). **Subtitle watchdog** in `EnhancedCutText`.
**Death in co-op** (`DeathWatch`): the stock death state does nothing in a network game; player two returns after 4 s, the host's death reloads the level
from the last co-op checkpoint of the session. **Enemy scaling**: every additional player adds `EnemyHealthPerPlayer` (0.6) to the health factor and
`EnemyDamagePerPlayer` (0.25) to the damage factor of every `ShEnemy` as it is made (`3_The_Hunt_Part1`, two players: health 4 > 6.4, damage 5 > 6.25;
one player: unchanged); money and health regeneration are not touched; the player count is `max(connected, EnhPlayers)` because the guests come back after
the enemies of a level are made. **Installer**: large-address-aware flag and DPI manifest for `Game.exe` (hash-checked, restored by the uninstall,
checked on a throwaway copy: flag `0x10f` > `0x12f`, hash after uninstall equal to the original).
Remaining stock warnings (one-off, no behavior): see `AUDIT.md` section 2. Not verified: the guest's waiting line (it uses the guest HUD), real input.

## Hor+, resolutions, 4K, widescreen archive, HUD layout, up to four players, guest camera (2026-10-31, evening)

**Hor+ field of view** (`EnhancedFov`, applied in both controllers). The stock `AdjustView` pulls `FovAngle` back to `DesiredFOV` every frame, so both are
widened after the stock tick and put back before the next one: `tan(h'/2) = tan(h/2) * (aspect / (4/3))`, at most 160 degrees, from the viewport size
(`ConsoleCommand("GetCurrentRes")`, once a second). Checked at 1280 x 720: the picture is much wider, the vertical view is the 4:3 one. Switch: `bHorPlus` in `User.ini`.
The mouse sensitivity follows `DesiredFOV` in the stock input classes, so it is a little faster on a wide screen.

**Resolutions and 4K.** The video tab of the Settings page offers three resolutions (the table `DisplayModes[4]` is fixed in the class, 640x480 to 1024x768 with
Direct3D). The mod fills the three places at run time (largest the adapter supports, 1920x1080 and 1280x720; `SupportedResolution` is asked) by writing the class
defaults; the resolution of the ini stays in the box. Subclassing `Tab_Options` does not work: the Level Editor's `AddTab` has a different signature. **4K is not
verified**: in a 3840 x 2160 window on 1080p monitors the engine answers "Width 3840 is greater than MaxResWidth 1920, resetting" (it follows the desktop;
`VideoCard.ini` entries for this PC's GPUs did not change it). On a real 4K desktop the cap should be 3840. The game's bitmap fonts do not grow, so text is small at 4K.
Installer: the DPI manifest and the 4 GB flag for `Game.exe` (see above).

**The widescreen archive from the owner** (`shrek_2_Widescreen_Fix_dgVoodoo2.7z`, extracted into `local/third-party`, nothing run): it holds dgVoodoo2 2.87.3
(a Direct3D 8 to 11 wrapper: scaling, anti-aliasing, any resolution) and seven `Engine.dll` files for 16:10, 16:9, 21:9, 32:10, 32:9, 48:10, 48:9. Those
`Engine.dll` are not byte patches of the 1C one: same size, but the code is shifted and 2.8 MB differ (a rebuilt file, probably of another edition), so they cannot be
laid over the mod's patched `Engine.dll` (the level-change patch is made for the 1C build, hash-checked). The mod does the widescreen part in script instead (Hor+, HUD).
dgVoodoo2 is a separate, optional step (it would sit behind the mod's own `d3d8.dll` proxy in the test copy); not tried.

**HUD layout.** The health bar, the coin counter and the potion box are drawn by the mod for the host and the guests (`EnhancedHudKit`): one scale from the screen
height, the health group at the left edge, the coins and the potion at the right edge; the stock items for these three are taken out of the list (the hit flash of the
health bar is gone with them). The other stock items (timers, boss bar) are unchanged and still lay out by width. A guest's HUD shows his own health and the
shared coins, shamrocks (bar length) and the host's selected potion (replicated by the game every half second).

**Guest camera** (`EnhancedPlayerController.PlayerCalcView`): the stock hero camera's measures (look-at 75 above the feet, 170 behind) and its rule for the scenery
(world, terrain, actors with `bBlocksCamera`; foliage with `bChangeOpacityForCamera` also stops it because it cannot be faded), the look-at point low-pass filtered,
the distance moving steadily. An owner's video of four windows showed the guests' cameras pressed into foliage and shaking; after the change the first guest
camera at the same spot was clear in a test run. Not re-checked on the owner's side.

**Up to four players.** `LobbyMax` 4, `MaxPlayers` chosen on the Create page (2 to 4, `EnhancedLobbySettings.MaxPlayers`), the room page shows the places (the guests
read the number from `GameReplicationInfo.GoalScore`). The game keeps the guests in arrays (`GPC`, `GPawn`, ...); the functions written for one second player run for each
guest through select / run / store wrappers. The leash works for any number (anchor = the player nearest to the checkpoint, runaway = the farthest from him). Verified in a run
with a host and three guests: all three joined and got their Shrek, the gate at the start waited for all four, no critical error. The guests appear on the ring around the
host (right, left, then a free place; the start of the swamp is a ridge, so places straight behind him are slope or drop).

**Not solved (reported by the owner on video, 4 windows):** the guests' Shreks look jerky, seem to want to turn, one pose with raised arms, and "all but the host
died" (no death was logged by the game's death watch in those runs; the dying state only showed at shutdown). Measured: while a guest walks at the speed the game logs (550 units/s)
the server-side position advances unevenly (speed between 0.1 s samples 325 to 767, mean about 550, normalized by the log's time stamps): the client's move packets are
applied in bursts. Higher `NetServerMaxTickRate` / `LanServerMaxTickRate` / `MaxClientRate` did not change that. The guest's pawn is driven by the stock hero code through a
controller that is not a hero controller (animations, turning), which is the likely root of the pose and turning problems; the likely fix is a hero controller class for
the guests that works on a client (the stock one needs server-only actors) or a visual interpolation of remote pawns. An idle-animation watchdog is in (guest pawns whose
animation channel is empty get the idle loop), not confirmed on screen.

## Native engine layer, animation sync, hardware (2026-10-31, long session)

Engine-dependent problems are fixed in the engine now (owner's rule); menus, lobby, gates and HUD stay script. Source of the layer: `local/shrek2-native/enhnative.c`
(git-ignored, extends the test proxy `shfolder`/`mutexfix`), a 32-bit proxy `d3d8.dll` that forwards the five d3d8 exports and is loaded by `Game.exe` itself
(`Game.exe` imports `d3d8.dll`, so it runs before `Game.ini` is read). Build: `i686-w64-mingw32-clang -shared -O2 -o d3d8.dll enhnative.c d3d8.def -Wl,--kill-at`
(llvm-mingw). Log: `System/enhnative.log`.

**Observations (measured or read in Ghidra on this build of `Engine.dll`)**
- `Engine.dll` exports 6615 C++ symbols; it is linked incrementally, so every export is a 5-byte `jmp rel32` thunk and a hook is a patch of the rel32.
- `GNatives` (Core.dll export) is a plain table; a native written as `void __thiscall f(UObject*, FFrame&, void*)` placed in a free slot (3500 and up) is callable
  from script with `native(N) final function ...`. FFrame: code pointer at +0xc. Parameters are read with `FFrame::Step(Context, &var)`, then `Code++`.
- The engine's locomotion plays on animation channels 4-11 (`run`, `runbackward`, `StrafeLeft`, `StrafeRight`) from `APawn::TickSpecial` when
  `bPhysicsAnimUpdate` is set; it works for a guest's pawn on the host without any script.
- Only channel 0 is replicated (`SimAnim`: sequence name, loop bit, rate byte `(rate+4)*31`, frame byte, tween byte). On a client the host's Idle arrived with
  `loop = 0`, so it froze after one pass ("hangs on an animation", "cut halfway").
- A pawn's `DesiredRotation` (also `Controller.DesiredRotation`) was left stale by attacks/cutscenes and the native code turned the pawn to it every frame
  (`bRotateToDesired` is switched on again each frame): pawn and camera of a guest disagreed by up to 10000 units and jittered. Setting both to the camera yaw every
  tick (client and server), plus sending the camera yaw by `ServerSetView`, made pawn yaw equal camera yaw within 1 unit (test `an10`).
- Intermittent "the client's Shrek vanishes": the engine resets `bBehindView` on the guest's controller (`Restart`/`ClientReStart`: `bBehindView = Pawn.PointOfView()`)
  and `Pawn.bOwnerNoSee` is true, so the pawn is not drawn for its owner. Reproduced (test `vis1`, flag False for a whole run), fixed by forcing it true around
  `PlayerTick` (`vis2`: Shrek in 12 of 12 shots).
- The guest's look-up pitch of up to 99 degrees hung the chase camera under the ground; now limited to 4500 units (about 25 degrees).
- `PrePivot` is replicated (reliable) and is applied in world axes with a plus sign (bone origin = Location + PrePivot). Writing it every frame to smooth the guest
  on the host cost the host 37 -> 12 fps in the test: the smoothing is off by default (URL option `EnhSmooth`).
- The mod's subtitle drawing recomputed the word wrap on every frame: 29 fps while a subtitle was up, 110+ after. The layout is cached (recomputed for the first
  10 frames and at frame 120, because the font is not loaded in the first frames and gives too small sizes).
- Host frame time is smooth at 1 ms resolution (6-11 ms in play), so the Windows timer granularity is not a problem. Steady state with a guest is 110-125 fps on
  the test PC; slow phases are level loading and a second game process starting on the same PC.

**Hardware (done)** The layer reads CPU brand (CPUID), logical processors, RAM (`GlobalMemoryStatusEx`), display mode and the primary adapter's PCI vendor inside
`DllMain`, and GPU name and video memory from DXGI in a thread (DXGI must not run under the loader lock). On the first start it changes `Game.ini` only where
a value is still stock: `LevelOfAnisotropy` 1 -> 16 (NVIDIA/AMD, else 4), `DesiredRefreshRate` 60 -> the monitor's, `CacheSizeMegs` 32 -> 128/256 by RAM,
`MaxResWidth/Height` -> the monitor's when it is larger than 1920x1080. Backup `Game.ini.before-enhanced-tune`; `AutoTune=False` switches it off. Verified:
`get D3DDrv.D3DRenderDevice LevelOfAnisotropy` is 16 in the very first run from a stock ini. A prefetch of 370 MB of data files by 4 background threads
(`Prefetch=False` switches it off) is in; its benefit on a cold file cache is **not measured**.

**Animation sync (done, partly verified)** `Enhanced.EnhancedAnimSync` (replicated actor): the server samples channels 0-3 and 12-37 of every hero pawn
(`GetAnimParams` plus native `EnhAnimExtra` for loop and blend alpha), the clients apply them; the engine's own `SimAnim` replay is skipped for heroes by a hook on
`AActor::PlayReplicatedAnim`. Verified for Idle only (client plays the host's Idle with the server's rate and a steady frame). **Not verified:** the host's attacks,
jumps, pick-ups and face channels on a client; the guest's own animations on the host's screen.

**Unknown / open**
- Lag of a guest on the host's screen on a real network (in the two-process test the steps of the server-side position are 0-46 units a frame at 18 expected; the
  client sends moves at most about 66 times a second).
- Multithreading: the game and render loop are one thread by design; only the prefetch runs in other threads. Candidates: an asynchronous file write of the checkpoint
  record (the record costs about 2.5 ms plus the write), an asynchronous log writer (tests only). No measured need for either.
- dgVoodoo2 2.87.3 (the owner's archive, SHA-256 of the zip `6fb954be...f867f`, not checked against the author's site) was tried behind the proxy as `d3d8_real.dll`: the game crashed in `CreateDirect3D` (`Direct3DCreate8` crashes even in a stand-alone 32-bit test program, with `bestavailable`, `d3d11_fl11_0` and `d3d11_fl10_0`, on Windows 10.0.26300 with a hybrid AMD/NVIDIA laptop). Reverted; the wrapper also does not export `Direct3D8EnableMaximizedWindowedModeShim`. A multithreaded Direct3D back end would come from a different wrapper (DXVK's D3D8 layer), not tried: it needs a download.
- DXVK 3.1.1 (official release `doitsujin/dxvk` v3.1.1 of 2026-09-15, `dxvk-3.1.1.tar.gz`, SHA-256 `40565b4a724aadc4433fa4e010b4b23916d9b1f1baeee64e17186db94f54e608` checked against the GitHub asset digest; kept in `local/third-party/dxvk-3.1.1`) works: its 32-bit `d3d8.dll` is the proxy's `d3d8_real.dll`, with its `d3d9.dll` and `dxgi.dll` beside it (the original is `d3d8_real.dll.ms-original`). Measured in the test copy: 38 threads instead of 13, Vulkan on the RTX 3060 (5.85 GiB), no crash in a two-process run, picture identical; `dxvk.conf` with `d3d9.forceSwapchainMSAA = 4` and `d3d9.samplerAnisotropy = 16` gives smoother edges. The frame rate is not higher (translation costs CPU): about 120-140 fps in the open, 85-105 with a guest and two instances on one PC. **Off:** delete `d3d9.dll`, `dxgi.dll`, `dxvk.conf` from `System` and copy `d3d8_real.dll.ms-original` over `d3d8_real.dll`. The owner's installed game is untouched; the installer does not ship DXVK yet.
- Anti-aliasing (needs a D3D8 wrapper or dgVoodoo2 from the owner's archive, not tried), 4K on a real 4K desktop, the installer does not install the layer.

## Check of the guest's Shrek on the host's screen (2026-10-31, test `v2`)

Observed (one run, host plus a scripted guest, 90 s, nine pictures taken by the game's own `shot`; I looked at two of them, both at the lily pad where the guest
had jumped): the guest's Shrek stood in a normal idle pose, no T pose. The server log of his pawn (`[JIT]`, every 0.1 s) shows `bRotateToDesired=False` and
pawn yaw = controller yaw = view yaw = `DesiredRotation` in every sampled line, `bAnimLoop=True` for Idle, the idle variants (`bored1`, `lookaround1/3`), the
climb animation `stepup2` and the state `stateAttack1` (the scripted attack ran). No guest death was logged. Not checked: the guest's own window (no picture of
it in this run), a real keyboard, a real network. The earlier reports (T pose, jerky turning, "all died") were not reproduced after the native layer and the
rotation fix; they may still occur in a longer or real session.

## Co-op session flow, revive, cutscene for guests, names (2026-10-31, evening; sandbox runs, one PC)

Observed (scripted runs with up to four game windows on one PC; pictures taken by the game's own `shot`; nothing run with a real keyboard or over a network):
- **Revive.** A downed player (`stateHeroDying`) stays down; a standing player within 170 units for 1.5 s helps him up (not before 2 s down), health 10% of the full
  bar (100 per shamrock + 100). Log of a run: guest killed at 43.8 s, up at 48.2 s; host killed at 71.8 s, up at 76.2 s. The level is loaded again from the last co-op
  checkpoint only when everybody is down for 5 s. A hint goes to the downed one and to the others (host: subtitle line; guest: overlay).
- **Leaving.** The Shrek of a player who leaves falls (the controller's `Destroyed` kills the pawn); kept. When the last guest leaves, the host gets a question
  (subtitle line + keys: Enter = close and keep the progress, Esc = go on alone). Yes = a co-op save and back to the main menu. The URL of the level change must
  empty the session options (`EnhSkipIntro=` `EnhWait=` `EnhPlayers=` `EnhSession=` `EnhLoad=` ...), otherwise they are merged into the menu level's URL and the
  menu comes up as a black level with a Shrek (seen once).
- **Guests and the opening cutscene.** The guests' Shreks are not made while the opening cutscene is held or playing (`bHold`, 4 s after the release); a guest watches
  it through the host's camera. The camera did not reach the client with the engine's own `SetViewTarget` (client's view target stayed its controller for 70 s,
  a still picture); the pose and the angle of the host's camera are now replicated values of the guest's controller (`bCutView`, `CutLoc`, `CutRot`, `CutFov`) and
  followed smoothly (jumps of more than 300 units or 9000 angle units are cuts). Subtitles: Cyrillic letters are lost when a string crosses the network (the client
  got `!  !`), so notes and subtitles are sent as hexadecimal character codes (`EnhancedText`); drawn with a Windows font (Tahoma) made by native 3520 of the proxy
  library (`UCanvas::execCreateNativeFont`, the compile environment's Canvas has no such member); the HUD of a guest is not drawn in every state, so subtitle and notes
  are drawn by a viewport interaction (`EnhancedGuestOverlay`). Our notes use the host's subtitle line: they wait while a cutscene's own subtitle is up.
- **Waiting after a room start.** No "press Enter to start alone" any more: the host sees "waiting for players: N of M", the scene starts 3 s after the last one is
  back, or 90 s after the level began.
- **Names over the heads** of the other players (not over one's own Shrek), hidden behind collision geometry. A name can still show over a Shrek that is hidden by
  scenery without collision (a trunk): not solved.
- **T pose of other guests.** The animation sync took only four hero pawns and compared only the text of the record: a pawn that took over a slot with an equal
  record (all idle) was never given it. Now eight slots, only `Shrek` pawns, applied again when the pawn changes and every 2 s. Client logs of the last run: every
  Shrek on every client plays a channel 0 animation (`Idle`, `bored1`, `lookaround*`); in the pictures the others stand in a normal idle pose.
- **Place of a guest's Shrek:** a flat floor (normal Z 0.9) at the host's floor height (+-30), ground on the four sides at +-50 and half way from the host; after 40 failed
  tries the old rules. With four players the third and fourth took attempts 5 and 16 (125 and 190 units from the host).
- **Speed:** with four game processes on one PC the host runs at 20-26 fps (one guest: 110-125 fps measured earlier); this says nothing about one game per PC.

Not done / not verified: the proxy library (`d3d8.dll`) is not in the installer (the sync, the font and the hardware tuning need it); a real keyboard for the leave question
and the revive; names behind a trunk; the "pseudo lobby" the owner mentioned (which screen is meant is not known); real network; 4K.

## Cutscene animations, camera sync, speed, MSAA (2026-10-31, late evening; sandbox, four game windows on one PC)

Observed:
- **Cutscenes play their animations on channels 20 and 21** (`KWCutController.PlayCutsceneAnim`: cross-faded full-body channels, locomotion switched off through
  `bPhysicsAnimUpdate = false`). The engine replicates only channel 0 (`SimAnim`), so the scene's Donkey, Fiona and the rest were in their idle pose on a client.
  `EnhancedAnimSync` now carries the players' Shreks, every pawn driven by a `KWCutController`, and the nearest other pawns (creatures of the surroundings) up to 16
  slots (set chosen twice a second); the engine's own channel-0 replication is switched off for those pawns. Compared by pawn name and channel, host log against client log
  with the wall clocks aligned (the log clock wraps every 60 s: align by whole minutes): 89-92% of the channel samples equal within 1.2 s; the rest are one pawn
  (`DonkeyChair0`, not in the set while the others were) and two frogs. One-shot animations were restarted by the rate correction at every record (never came to
  their end): the correction is made only when the animation is started (not yet checked by eye).
- **Camera of a guest in a cutscene**: host and client camera poses logged with the wall clock: the same pose on both within one sample; cuts arrive 21-57 ms apart (one
  of six 186 ms). The angles went as a replicated `Rotator` (steps of 256 units, 1.4 degrees), now as whole numbers.
- **Speed.** Host frame rate with three guests (four game windows on one PC): DXVK 11 fps, the system's Direct3D 8 38 fps (host alone 128 and 85). GPU 3D engine load 20-45%
  in total, the processes use 5-60% of one core each: neither is the limit; with DXVK each process has 36-39 threads, with the system's Direct3D 8 11-14.
  With the mod's per-frame parts switched off (`EnhOff=sync,mirror,subs,trace,smooth`) the host with three guests runs at 41 fps instead of 38: the mod's own cost is
  small, the load is the four game processes. The test copy now runs on the system's Direct3D 8 (DXVK files kept as `*.dxvk`, `*.off`).
- **MSAA on the system's Direct3D 8 breaks `ReadPixels`** ("LockRect failed: D3DERR_INVALIDCALL" in the loading screen, `UD3DRenderDevice::ReadPixels`): a multisampled back
  buffer cannot be read there. The proxy library now asks for multisampling only when `d3d8_real.dll` is DXVK's (it looks for the text DXVK in the file).
- Test options added: `EnhOff`, `EnhSurvey` (kinds of actors of the level with RemoteRole, `[WS]` lines), `EnhHostTurn`, `EnhLeaveTest`, `EnhFps`; `run3.ps1 -GuestShots -ClientQuit`,
  `runmulti.ps1 -GuestShots`, `perf.ps1` (load samples).

Survey of the swamp level (`[WS]`, 138 kinds): not replicated (RemoteRole none) and not static: `AmbientCreatures.Gnat`/`Dragonfly` (animated, 8 and 6), `Env_Torch`, `Pollen_Ambient`,
`Small_Fire`, `Coin_Twirl` (34 effect emitters); replicated as simulated proxies: `AmbientLily` (13, animated), `BriarPatch`, `BreakableDoorBlock`, `BreakableCrate`, `BounceLili`, `frog`, `slug`.
Whether the creatures and the effects animate on a client by themselves was not compared yet (the list is the starting point for the world sync).

Not done: world synchronisation (doors, platforms, pickups, breakables, effects) and the environment animations on a client; the join points ("dead" checkpoints) for guests who connect
during the game, per level; names over the heads that are hidden by scenery without collision (idea: a sprite with a `ScriptedTexture` in the world, depth-tested); the proxy library in the installer.

## Shrek 2.2, MPak and the Shrek2-Multiplayer forks (review of 2026-11-01)

Method: GitHub API only (tree, text files, commits, issues); the 2 GB repository was not cloned. `SH22Game.u` (142 KB) and three small ini files were downloaded to a scratch folder and decompiled with UELib for reading. Nothing was copied into this project.

**Observations**
- `Master-64/Shrek-2.2` (alpha, 186 builds, last push 2025-07-03) is a full copy of the game (movies, textures, sounds, Activision's `license.txt`) plus the modder's packages. It is not a source repository. Its game binaries (`Engine.dll`, `GUI.dll`, `KWGame.dll`, `game.exe`) have the same sizes as the 1C edition; `SHGame.u` and `KWGame.u` differ (the base is the English edition), so its compiled packages cannot be loaded by the 1C edition.
- Its own code is 13 classes in `SH22Game.u` on top of the library `MPak`: a game class (`MPak.MShrek`, `MPak.MController`), difficulty modes (Relaxed with regeneration and automatic jump magnets, Classic, Knight with 3x damage taken, "I Need A Hero" with 6.4x and potion kegs/shamrocks replaced by energy bars/money bags), field of view (horizontal FOV converted), shadow detail (switches `bUseBlobShadow` / `bActorShadows` per class with console `Set`), view distance (multiplies zone fog), a fix for peasants with missing skins, an options page and a custom-adventures page. The "Online P2P Multiplayer" is still only a promise in its README.
- `Master-64/MPak` (source, no license file, header says "may be modified but not without proper credit"): `MPatcher` patches stock levels at start: pressure volumes push potions, shimmy pipes by tag, `Steed` double jump height 128 (`SetJumpVars`), PIB dies from a fall of 1000 in the factory, swinging stone / spiked ball hitboxes set to a 100x100 cylinder, projectors re-attached after a load, emitter default opacities, material types of stock materials (footsteps), actors outside the current game state destroyed, health kept across a load. `MHeroPawn` is a configurable copy of the hero (attack damage, jump counts, fall damage). `MBenchmarker` logs fps averages. Net: `RemoteRole=AutonomousProxy` for the local player, `NetPriority=3`, `NetUpdateFrequency=100`; nothing else about networking.
- `Master-64/Shrek2-Multiplayer` (7 builds, 2025-02) is a chat and menu skeleton: lobby page, chat HUD (T key, word filter), a data aggregator that sends the local hero's position every tick as text and moves ghost pawns. Its header lists the author's own open tasks (shared inventory, level transfer, saves, enemy targeting, spectating).
- Fork `Michiocre/Shrek2-Multiplayer` (branch `rewrite`, last push 2026-08-17, issues disabled): switches the transport to the author's own TCP text link and adds `RoomServer` (Node.js): a relay with room codes so players need no port forwarding; the host sends `create`, clients `connect:<name>:<room>`, the relay forwards every message.

**What may be worth taking (ideas, to be re-done and tested here; credit the author where code is reused)**
1. Level fixes: Steed/Donkey double jump height, PIB factory fall, swinging ball hitboxes, peasant skins.
2. Performance options as player settings: shadow detail and view distance.
3. Comfort options: camera auto-level off (`SaveCameraNoSnapRotation`, `CameraNoSnapRotation`), `bLookUpStairs`, `bSnapToLevel`.
4. Difficulty presets for the host (regeneration, damage multiplier).
5. Co-op chat (a T-key line with a HUD list), missing in the mod.
6. A UDP relay with room codes for players who cannot use UPnP (needs a hosted server: the owner's decision).
7. Net priorities: hero pawns and the sync actors get an explicit `NetPriority`; ours are default.

**Do not take:** the repository's game files, maps, music, movies; `MPak.u` / `Hiver.u` binaries (built against the English packages).
Sources: https://github.com/Master-64/Shrek-2.2 , https://github.com/Master-64/MPak , https://github.com/Master-64/Shrek2-Multiplayer , https://github.com/Michiocre/Shrek2-Multiplayer

## UE2/2.5 replication review and stop point (2026-11-01, late evening)

**Status: stopped by the owner to conserve usage. Not committed, not pushed, not a finished release.** The mod source has three modified files: `EnhancedAnimSync.uc`, `EnhancedGame.uc`, `EnhancedPlayerController.uc`. The same sources were mirrored to the sandbox and the final reduced patch compiled with **0 errors, 0 warnings**. No native or installer files changed.

### Comparison with established UE2 co-op

Primary reference: [Everything you ever wanted to know about replication](https://www.unrealarchive.org/wikis/unreal-wiki/Everything_you_ever_wanted_to_know_about_replication_(but_were_afraid_to_ask).html). Actual UE2.5 co-op source reviewed: [Killing Floor](https://github.com/InsultingPros/KillingFloor), especially `KFMonster.uc`, `KFPawn.uc`, `KFGameType.uc` (Tripwire code; no permissive license found). UT2004 v3369 repository: https://github.com/Deaod/UT2004 (identified, but guessed class paths were 404 and are not used as evidence).

- UE2 variable replication sends a value when it differs from what the server believes the client knows. `reliable` / `unreliable` on a variable does **not** retransmit an unchanged value after loss. Reliable RPCs are for discrete transitions; unreliable values suit continuously replaced pose/input state.
- Killing Floor follows server-authoritative AI/damage, typed replicated properties and structs, reliable discrete RPCs, native movement/animation replication, and selective relevance/update throttling.
- Shrek correctly keeps engine movement prediction and server authority. Its extra animation/world layers use strings, so they need explicit loss recovery. The old client-side two-second `ForceClock` reapplied local data but could not make the host resend a lost transition.

### Implemented in the reduced patch

1. **Animation loss recovery:** each nonempty `Data` record gets a staggered two-second `#counter` heartbeat. On the client the suffix is stripped before comparison/application, so a heartbeat-only delivery does not re-blend an unchanged pose; a genuinely missed transition differs from the last applied records and is applied. The existing epoch and 25 Hz sampling remain.
2. **Cutscene mode delivery:** `bCutView` is no longer an unreliable variable. A reliable owner RPC `ClientCutView(bool)` carries only entry/exit transitions and resets camera smoothing. Location, integer angles and FOV remain unreliable. The server tracks the last desired mode and calls the RPC only on changes.
3. **Client CPU:** `HideUnposed` checks animation channels at 10 Hz instead of every frame. Age/deletion checks and the 1.5-second unhide fallback remain.

### Measurements and rejected experiment

All runs used the isolated sandbox and redirected Documents. Baseline (`ue2base`): clean guest **42 fps**, 18.3 movement snaps/min; 3% loss + 50 ms lag + 30 ms jitter guest **29 fps**, 25.4 snaps/min. Host outflow averaged 1027 B/s clean and 1426 B/s lossy. Both clients joined and stayed alive; `owner Documents changed: 0`.

The first patch also replaced `VSize` with scripted dot-product distance calculations. Matched patched runs fell to **17 fps clean / 19 fps lossy**. This was not accepted as optimization: **all distance changes were reverted and `EnhancedWorldSync.uc` has no remaining diff**. The first patch's host outflow was 1225 B/s clean and 1596 B/s lossy; heartbeat traffic is a real cost, not free reliability.

The reduced patch (`ue2fix2`) completed only its clean run before the owner stopped testing: guest **32 fps**, **12.9 snaps/min**, frame dt p95 50 ms, host outflow 1202 B/s. Client joined and stayed alive; `owner Documents changed: 0`. This is better than the rejected 17 fps run but still below the 42 fps baseline, so **no performance improvement is claimed**. Its lossy run was terminated before producing a result.

### Cutscene check and owner-reported symptoms

`ue2cut` held the intro until the guest joined and applied the same loss/lag/jitter profile. `[CUTSYNC] mode=True` arrived, both processes stayed alive, and Documents stayed unchanged. The scene did not end during the 80-second observation, so **`mode=False` / return to gameplay was not tested**. No four-player run was made in this pass.

While watching the first patched tests, the owner reported momentary stuttering and periodic T-poses on client heroes. The distance rewrite was reverted and heartbeat-only re-blending removed afterward. **The T-pose is not confirmed fixed.** Do not claim it is fixed without a visual/client-channel regression run. A transient empty-record/last-valid-pose audit is the next animation check, not an already implemented fix.

### Resume here

1. Run the reduced patch's lossy benchmark and compare with `ue2base-bad`; investigate the remaining clean-FPS gap before calling the patch an optimization.
2. Watch client heroes and compare host/client channel logs for periodic T-poses; inspect transient empty records and selection/slot changes. Preserve the last valid pose only if the evidence supports it.
3. Run a longer held-intro test that observes both `CUTSYNC True` and `False` under loss, then a four-player smoke test.
4. Keep the current three-file diff uncommitted until those checks pass. No real Internet/human session, per-map coverage, or long-session stability was verified in this pass.

### Outcome of the review of that patch (2026-11-02)

- **Dropped:** the animation heartbeat (`#counter` suffix) and the `HideUnposed` change: no evidence they help (clean guest 42 -> 32 fps in the one run, no lossy run, runs not comparable: 247 vs 146 moving frames), and they add string work for 32 slots per tick. `EnhancedAnimSync.uc` is back to the committed version.
- **Kept:** the reliable `ClientCutView(bool)` for cutscene on/off (pose stays unreliable). Checked with 3 % loss + 50 ms lag + 30 ms jitter, held intro until the guest joined: `[CUTSYNC] mode=True` and later `mode=False` both arrived (run `cutrpc2`), host and guest alive, owner Documents unchanged. Benchmarks with this change only (one run each, prefix `ue2rpc`): clean guest 43 fps, lossy 49 fps (baseline 42 / 29), no regression.
- Not verified: a long session, four players, a real internet session. The T-pose and stutter reports are still open.

## Several heroes, openings on each machine, host waits, MPatcher fixes (2026-11-20; sandbox, up to four game copies on one PC)

Mod commit `88ba1ed` in https://github.com/stxlvn/shrek2-enhanced (pushed 2026-11-20). Owner's decisions of the day:
- each guest plays a level's opening in his own game, then joins;
- the host waits, paused, for a guest who is still watching;
- mid-level cutscenes are seen through the host's camera;
- all four MPatcher fixes are taken.

**Observations**
- Stock reads of the one hero: all 2,192 classes of `KWGame`, `SHGame`, `AmbientCreatures`, `GamePlay` and `Engine` were
  decompiled with UELib. `LevelInfo.PlayerHeroActor` is read 1,399 times in 235 classes: enemies choosing a target, traps, pits, pickups,
  save fairies, bosses (`aBoss` lives on one hero), the HUD, potions, shops, cutscenes.
- Values that maps set on the hero they place, read from the retail `.unr` files with UELib (export class names and the
  actors' properties):
  - `7_Prison_Donkey` Steed2 `fDoubleJumpHeight=128` (class default 96 from `KWPawn`);
  - `4_FGM_PIB` PIB0 `DeathIfFallDistance=1000` (768 from `ShHeroPawn`);
  - `6_Hamlet` Shrek0 `GroundWalkSpeed=200`;
  - `10_Castle_Siege` `GroundRunSpeed` Steed 300, PIB 240, ShrekHuman 157.5;
  - `1_Shreks_Swamp` Shrek0 `bCanUseJumpAttack=false`;
  - Beanstalk: Steed `DeathIfFallDistance=768`, dawn `JumpAttackMoveAhead=0`.
- No retail map places a `TelePit` (all 17 story maps and the 3 Beanstalk maps).
- A network client that opens a local map crashed twice with a GPF in `ATerrainInfo::UpdateVertices` <- `UGameEngine::PaintProgress`
  <- `LoadingScreen` <- `LoadMap`. A hop through `Book_FrontEnd` first did not prevent it. Skipping `PaintProgress` while the
  process is a network client did: runs `lc8`, `lc10`, `hv1`, `sw1` had no crash.
- Stock save and load (`SaveGame 9`, `open ?load=9`, run `sv1`):
  - Shrek saved with health 37 came back with 100.
  - The swamp's `Projector2` had `RenderInfo` `(Ptr=422239360)` before the save and `(Ptr=0)` after the load.
- `PIB.PostBeginPlay` (not simulated) makes the sword only on the server. The sword notifies of a guest's Puss on his own
  machine logged 794 `Accessed None` lines in one run.
- In run `lc9` a test guest's own opening stopped in its 3rd second: no script log after it, frames still drawn, no
  rejoin. The host waited its full 240 s. Not seen again in `lc10`, `hv1`, `sw1`.

**Derived**
- Answering `PlayerHeroActor` per reader in the VM is cheaper and safer than rewriting 235 classes. The enemy's check
  (`ShEnemyController.HitSomebody`) and its damage (`KWPawn.GiveDamageToPlayer`) read the hero with the controller and the
  pawn on one cache key in the same frame, so the damage goes to the hero that was checked.
- Guests must be spawned with the level's values of the host's hero, not with the class defaults. Values that a client
  predicts (jump heights) must also reach the guest's machine.
- `lc9` is probably the stock pause of a minimised window (`ShrekController.ShowMininized`) in the never-restored test window.
  Test guests now ignore pauses in their opening. Unproven: no such request was logged since.

**Unknowns**
- Whether a real player's alt-tab during his own opening can stall the host's wait (the 4-minute limit ends it).
- The four-player sweep of all 20 maps has not been repeated with these changes.

## Lobby in place, every book menu on one page, colours (2026-11-21; sandbox)

Mod commit `84ba79d`.

**Observations**
- `ULevel::Listen` is an export of `Engine.dll`. Called for the running menu level (new native 3543 `EnhListen`), it makes
  that level a listen server without a reload. Run `lob2`: the lobby opened in place at t=22 s, a guest joined at 30, the
  lobby closed at 53 and the guest went to his own menu, it opened again at 63.6, no crash.
- The stock settings tabs and the yes/no pages spread over both pages of the menu book, and long Russian captions ran
  past their boxes.
- `GUI.dll`'s `UGUIStyles::TextSize` measures a caption the way the game draws it. The stub package's `GUIFont.GetFont`
  differs from the game's, so measuring in script gives wrong widths.
- At 1280x720 every ink face of the game resolves to the same `SHTinyInkFont`.
- The stock inactive colour (sand at half alpha) vanishes on the parchment.

**Done**
- `EnhancedMenuFit`, an `Interaction` on each player's viewport:
  - measures each caption of the open page with native 3544 `EnhTextWidth`;
  - steps a caption that is too wide to a smaller face of the same colours: headings to smaller Shrek title faces, the
    rest at last to Tahoma (new `SAPFont` entries that the setup writes);
  - lays out the settings page and the yes/no pages on the right-hand page, for the host and the guests.
- The mod's labels use the book's brown ink, inactive controls a muted opaque ink.
- Checked with the game's own screenshots at 1280x720:
  - main menu, saves, settings (game, sound, video), co-op, network search, create game, room;
  - the pause menu, its settings and its confirmations.

**Unknowns**
- Other resolutions and aspect ratios, the guests' pause menu pages, the wanted posters page (its Back stays on the left page).

## A real two-player session over a VPN, and its fixes (2026-11-21, evening; sandbox re-runs)

Mod commit `2ba1e95`. The owner played with a friend over a VPN: a host and one guest on two PCs. They reported:
- a black screen and broken sound after Alt+Tab or minimising;
- the anisotropy list does not open;
- MSAA 8x is not applied, and the screen goes black when it is;
- the guest runs at about 10 fps at the start;
- the swamp's punching bag vanished for the host but stayed for the guest;
- the guest got stuck climbing the stump, and inside it when the host climbed the vine.

**Observations**
- The guest's PC had no native log: the layer wrote it next to `Game.exe` under Program Files, which a normal user cannot write.
- Alt+Tab with Windows 11's own Direct3D 8 in exclusive full screen (runs `at1`-`at3`) failed two ways:
  - `TestCooperativeLevel` stayed at device lost with the window in front again;
  - or the device was made again and `Present` was never called after.
- With MSAA on, `ReduceMouseLag=True` makes D3DDrv's `Present` call `ReadPixels(NULL, NULL)` every frame, a lock of the
  back buffer. The lock of a multisampled surface fails and the game ends with "LockRect failed" (`at5`-`at7`).
- The stock video page disables the renderer combo, and the anisotropy list with it (`MenuStateChange(4)` in
  `Tab_OptionsVideo.InitComponent`).
- The punching bag is `SHGame.PunchingBag`, a `KActor` with `RemoteRole` none and `bNoDelete`. On a client the map's karma
  objects have role 0 and remote role 4, so each machine simulates its own copy. The host's copy hid itself in
  `stateSpawning`; the guest's stayed.
- Twins of `bNoDelete` classes (`Env_Torch`, `Pollen_Ambient`, `Small_Fire`) can never be spawned (78 failures in the
  guest's log). The client has them from the map anyway.
- The stump (test option `?EnhClimbTest`): the server's copy of the guest's hero climbs it fine (`MountFinish` about 3.5 s,
  ends on top). The guest's own machine sticks two ways:
  - `lc13`: his game never started the climb, and the server's corrections left the hero idle in `PHYS_Projectile`;
  - `lc14`: his game started the climb and stayed in `Mounting` on top.
- The owner's log: the world paused with "the host's opening is over" at t=0.5, before the host's opening began.

**Done**
- Full screen is asked for as a borderless window over the monitor. `at4`: minimise and Alt+Tab, frames go on, no device
  change. `Borderless=False` in `Game.ini` keeps exclusive full screen.
- MSAA:
  - the per-frame `ReadPixels(NULL, NULL)` is skipped when multisampled;
  - a refused lock of a multisampled back buffer (screenshots, the menu book's page, the loading picture) is answered from
    the front buffer, but only when the game's window is alone in front on its monitor;
  - `at10`: the swamp at 8x MSAA, 100-340 fps, screenshot fine.

  Before that guard, a test window on a second monitor got the main monitor's desktop in a game screenshot. The file was
  deleted, and test profiles have MSAA off since.
- The anisotropy and AA lists are enabled again, for the guests too (`af2`: the list opens).
- The native log is `Documents\Shrek 2\enhnative.log`, new each start; the previous one is kept as `enhnative.old.log`.
  Device events are logged.
- The intro wait starts only after the host's own opening was seen: a cutscene started and ended, or none came within 8 s.
- `EnhancedWorldSync` sends the names of hidden level karma objects, and their poses while they move (10 Hz, until 1.5 s
  after the last move). The guest's copies have no physics of their own and never break by themselves. `lc16`: the guest's
  four blows on `PunchingBag3` were worked out on the server (hits left 2, 1, 0, swing, break); the guest's copy followed
  the swing and hid.
- Climb watch on both machines: physics 6 outside a climb for 0.4 s gives falling; `Mounting` or `MountFinish` for 5 s
  ends the climb on top. `lc14`: the guest's hero was put on top after 5 s and walked again.

**Unknowns**
- Why the guest's own climb never ends on his machine. The watch only repairs it.
- Sound after Alt+Tab (not checked by ear).
- The guest's 10 fps at the start: no data from that PC.
- The bag's coins on the guest's screen (no screenshot).

## A play-test bot plays both sides; guest fixes (2026-11-22; sandbox, two game copies on one PC)

Mod commit `1ef07c5`. The owner's task for the night: the agent plays the whole game with its own clone the way players do,
from the menu, level by level, and fixes what comes up.

**The rig**
- Host and guest start as `Game.exe` with no arguments. The bot is in the mod, off unless the `SHREK2_BOT` environment
  variable is set (`EnhancedPlayBot`, `EnhancedNav`, `EnhancedPlayLearn`, `EnhancedPlayRoutes`). It clicks through the menus:
  - host: co-op, name, host, create, wait for a guest, start;
  - guest: co-op, name, address, connect, Ready.
- The host's bot follows per-level steps, then the level's breadcrumbs (pickups, cutscene triggers, save points) to the
  exit. The steps are goto, touch, fight, pick, use, switch, jump, wait and exit: 970 steps for 17 maps, written from map
  dumps, decompiled cutscene scripts and a public 100% longplay (https://www.youtube.com/watch?v=9iFR6qPLDI4).
- The guest's bot walks to the host's hero.
- Walking uses a map of the level made from the engine's traces, searched with A* spread over frames. The map:
  - is a flood fill from the hero in cells of 48 units;
  - allows a walk up of 35, a jump of 55, a double jump of 130 and a drop of 500, and gap jumps checked along the arc;
  - marks ledges, and water and quicksand cells;
  - has special ways for lily pads, bounce pads, vines, and climbs the bot learned. The game's `Mount` takes a ledge only
    from some places and directions.
- A long stall is a HOP: the hero is put at the point, and the log says it is the bot's limit, never a game fact.
- Per run: each side's `Game.log` and native log, and a summary per level (steps, hops, downs, all-down, hidden/back,
  gate timeouts, exceptions, guest fps).

**Observations**
- A Shrek 2 hero walks along the camera's axes, not the controller's (`KWHeroController.GetRotationForPawnMove`,
  `bUseCameraAxesForPawnMove`). The first bot turned the controller and walked into rocks (`n2`).
- A quiet test window loses the focus right after the menu map loads. The stock game then pauses itself
  (`OnGameMinimize`), and the book's opening never goes on (`n1`). A test-only shim drops the focus-loss messages.
  Players are not affected: their window gets the focus back.
- **The guest's hero stayed hidden, still and without collision after every host cutscene**, from the mod's first commit on:
  - `EnhancedGame.GHidden` was `array<bool>`, and writes into it were lost, so `ShowSecond` never ran;
  - every night run logged "hidden" 30-269 times and "is back" 0 times;
  - this was the owner's "guest stuck inside the stump when the host climbed the vine": the vine's cutscene `SWAMPSHIMMY`
    hid him there.
- A guest crashed on joining a level with an opening, twice in about 20 direct joins (`t1` 6_Hamlet, `v1` 1_Shreks_Swamp).
  - The stack: a NULL read in `ATerrainInfo::UpdateVertices` <- `Update` <- `CheckComputeDataOnLoad` <- `ATerrainInfo::Render`.
  - Ghidra: the faulting read is `TerrainMap->Mips(0).DataArray.Data` (a G16 heightmap), right after its lazy loader's
    `Load()`. The pointer is NULL because the old level's lazy loaders are already detached.
  - The menu maps have no `TerrainInfo`. The terrain is the network level's, drawn for the first time by the loading screen
    (`PaintProgress`) on the way out of it.
  - The mod's `PaintProgress` skip failed for two reasons:
    - the host sends `ClientIntroFirst` the moment the guest is in, before the guest's `PlayerTick` has set the
      network-client flag that the skip reads (lost on 4 of 7 intro trips of `t1`);
    - the layer kept the flag as `GetTickCount() | 1` and tested `GetTickCount() - flag < 10000` unsigned. A draw in the
      same timer tick, with an even tick count, gave 0xFFFFFFFF, and the skip failed (`r2` crashed with the first fix alone).
- Calling `Super.CM(S)` from an override crashed the host (`k1`, `UObject::CallFunction+0x2a`):
  - the stub packages have `KWGame.KWPawnNative.CM`, the game's `KWGame.u` does not;
  - at load, `Game.log` says "Warning: Missing Function KWGame.KWPawnNative.CM", and the reference is NULL;
  - even an empty override imports the parent function as missing (`q1`).
- Hanging on vines and ledges (`KWPawn` state `MountHanging`) is not simulated. For a guest's hero it runs on the server
  and reads `ShimmyControlRight`/`ShimmyControlUp`, which only `ShPlayerInput` sets, on the player's own machine. The
  guest's input class never set or sent them, so a guest could not move along a vine or climb up a ledge. Found by
  reading the code.
- `KWGame.CameraTrigger.Activate` sets the camera of `KWHeroController(Level.PlayerHeroActor.Controller)`. For a guest's hero
  the layer answers with the guest, whose controller is not a `KWHeroController`: the host's log says "Main player's
  controller isn't a kwHeroController". Camera triggers per map: 4_FGM_PIB 5, 6_Hamlet_Mine 2, 7_Prison_Donkey 1.
- The guest's chase camera had one size for every hero. The stock camera takes each hero's `CameraSetStandard`:
  - Mongo 600 back, look-at offset -200,20,250;
  - Shrek 170 back, -15,15,75;
  - Donkey 130, Puss 100.

  In 10_Castle_Siege the guest's camera was inside Mongo.
- A lily pad is a mount (`AmbientLily`, `MountAction` 3), and lily and bounce pads throw a hero with `PHYS_Projectile`, the
  climb physics too.
  - `KWPawn.Mounting.BeginState` switches `bPhysicsAnimUpdate` off, the only place in the game that does. Only
    `MountFinish` and `CancelMount` switch it back on.
  - The climb watch of 2026-11-21 cut lily mounts short (19 drops in `n3`). That left the movement animation off for good:
    the T pose the owner saw.
- Gates were set on cutscene triggers whose event ends in `_OFF`, where no scene plays. Both players were held up to 90 s
  (Hunt part 1 `Cut_Hunt_ExplosiveMush_OFF`; the swamp has five such triggers).
- The level restarted when the guest was down and the host's own cutscene began (`h5`). The host has no pawn during his
  cutscene and was left out of the count, so "everybody is down" was the guest alone.
- Lifts and platforms: the owner's rule is that objects that move the hero fire when both stand on them. Found in the map
  dumps:
  - 8_Prison_PIB `Barrel_Across`, `Round_Move`;
  - 10_Castle_Siege `FlyingFountain`, bridge steps;
  - 9_Prison_Shrek `Falling_Ledge`;
  - 6_Hamlet_Mine, two stand movers.
- Stock log noise, harmless:
  - on guests, `Engine.Actor.CM:001A Accessed None`, about 3,000 lines per tour: the stock debug `CM()` reads
    `Level.PlayerHeroActor`, None on a client;
  - on the host, `ShHeroPawn.IsFighting` and `ShHeroPawn.TakeDamage` when the host's hero has no Shrek controller (his
    cutscene, Donkey's level).

**Done** (all in `1ef07c5`)
- `GHidden` is `array<byte>`, and a safety net in `ManageOne` shows a hero left hidden. `v2` (from the menu, the owner's
  case): `SWAMPSHIMMY` hid the guest at t=440, and he was back on top of the stump next to the host at t=442.
- Join crash:
  - the network-client flag is set before the trip (`ClientIntroFirst`, `PreClientTravel`);
  - the layer keeps the flag and its time apart and tests `(DWORD)(now - time) < 10000`;
  - the first loading-screen draws are logged.
- `EnhancedInput` sends the sideways and forward keys on change (`ServerShimmy`). The server sets them on its copy of the
  hero and tells the guest that his hero hangs (`bHangSrv`).
- `GuestCamTick` (10 Hz) finds the camera trigger each guest's hero stands in and sends its values (`ClientCamTrigger`).
  The chase camera uses the hero's own `CameraSetStandard`.
- Lift gates: a touch trigger standing on the mover its event moves, or a mover that starts when stood on, fires when every
  player stands on it at once, or 90 s after the first one did (`GateTimeout`).
- Gates skip `_OFF` triggers. The all-down check counts every player and needs each one in the world and down.
- The climb watch counts only a hero that stays put (under 4 units) for 1 s. `AnimWatch` on both machines switches the
  movement animation back on after 1.5 s outside a climb.

**Runs**
- Tour `t1` (13 levels x 7 min, before the crash fix): every level loaded and was played in co-op, and hidden/back were
  balanced on every level. One guest crash (6_Hamlet). Most downs are the bots' weak fighting:

  | Level | Steps | Hops | Downs | All down | Hidden/back | Gate timeouts | Exceptions | Guest fps |
  |---|---|---|---|---|---|---|---|---|
  | 3_The_Hunt_Part2 | 18 | 0 | 14 | 0 | 1/1 | 0 | 0 | 64 |
  | 3_The_Hunt_Part3 | 6 | 0 | 1 | 1 | 0/0 | 0 | 0 | 29 |
  | 3_The_Hunt_Part4 | 30 | 3 | 0 | 0 | 2/2 | 1 | 0 | 64 |
  | 4_FGM_PIB | 17 | 6 | 0 | 0 | 0/0 | 0 | 0 | 67 |
  | 5_FGM_Donkey | 10 | 0 | 1 | 0 | 0/0 | 0 | 0 | 63 |
  | 6_Hamlet | 10 | 0 | 1 | 1 | 0/0 | 0 | 2 (guest crash) | - |
  | 6_Hamlet_End | 26 | 2 | 1 | 1 | 0/0 | 0 | 0 | 60 |
  | 6_Hamlet_Mine | 26 | 3 | 1 | 0 | 1/1 | 0 | 0 | 62 |
  | 7_Prison_Donkey | 20 | 1 | 1 | 1 | 0/0 | 0 | 0 | 46 |
  | 8_Prison_PIB | 12 | 1 | 1 | 1 | 0/0 | 0 | 0 | 60 |
  | 9_Prison_Shrek | 100 | 3 | 8 | 4 | 3/3 | 0 | 0 | 64 |
  | 10_Castle_Siege | 5 | 1 | 0 | 0 | 0/0 | 1 | 0 | 62 |
  | 11_FGM_Battle | 22 | 2 | 5 | 2 | 0/0 | 0 | 0 | 51 |

- Join loop `s` (after the crash fix, 2026-11-22 09:08-09:37). The summary, with the note "(1000 = a Critical Error)"
  cut from each line:

  ```
  joinloop 2026-11-22 09:08, 2 rounds over 1_Shreks_Swamp 6_Hamlet 4_FGM_PIB 7_Prison_Donkey 8_Prison_PIB 9_Prison_Shrek 10_Castle_Siege 11_FGM_Battle
  s1-1_Shreks_Swamp : ok | intro trips 1, skips logged 1, drawn with lapsed flag 0, back-hops 5, exceptions 0, missing imports 0 | host alive=True  guest alive=True after 173 s
  s2-6_Hamlet : ok | intro trips 1, skips logged 1, drawn with lapsed flag 0, back-hops 5, exceptions 0, missing imports 0 | host alive=True  guest alive=True after 173 s
  s3-4_FGM_PIB : ok | intro trips 1, skips logged 1, drawn with lapsed flag 0, back-hops 5, exceptions 0, missing imports 0 | host alive=True  guest alive=True after 173 s
  s4-7_Prison_Donkey : ok | intro trips 1, skips logged 1, drawn with lapsed flag 0, back-hops 5, exceptions 0, missing imports 0 | host alive=True  guest alive=True after 174 s
  s5-8_Prison_PIB : ok | intro trips 1, skips logged 1, drawn with lapsed flag 0, back-hops 5, exceptions 0, missing imports 0 | host alive=True  guest alive=True after 173 s
  s6-9_Prison_Shrek : ok | intro trips 2, skips logged 2, drawn with lapsed flag 0, back-hops 10, exceptions 0, missing imports 0 | host alive=True  guest alive=True after 174 s
  s7-10_Castle_Siege : ok | intro trips 1, skips logged 1, drawn with lapsed flag 0, back-hops 5, exceptions 0, missing imports 0 | host alive=True  guest alive=True after 173 s
  s8-11_FGM_Battle : ok | intro trips 3, skips logged 3, drawn with lapsed flag 0, back-hops 15, exceptions 0, missing imports 0 | host alive=True  guest alive=True after 173 s
  ```

  The run before it (`r`) failed on 6_Hamlet: the flag had lapsed, Critical Error on the guest.
- Single checks on the final build, before the push:
  - camera triggers (7_Prison_Donkey, 4_FGM_PIB screenshots) and Mongo's camera (10_Castle_Siege screenshot);
  - lift gates in 8_Prison_PIB (two) and 6_Hamlet_Mine (`KWMover3`);
  - 61 lily hops with no T pose and no repair by the animation watch;
  - the guest's bot followed the host through the swamp for 15 minutes with 0 hops.

**Derived**
- In this engine build, writes into an `array<bool>` are lost and `array<byte>` keeps them. This is from one array
  (`GHidden`), not a test of the VM.
- After any build, a "Warning: Missing" line in any `Game.log` is a NULL reference waiting to crash. The rig counts those
  lines and "Critical:" lines per run. Never override a function whose nearest definition is in a stub-only class.
- Every stock state that runs on the server for a guest's hero and reads input fields needs those fields sent from the
  guest's machine.

**Unknowns** (not run before the push)
- The hanging keys on a real vine: no guest has hung on one in a run yet. The guest's machine still shows no hanging pose
  of his own hero, because the state runs only on the server.
- The bot on Hunt part 1's bounce pad (`BounceFungus3`).
- Why 10_Castle_Siege and 9_Prison_Shrek found 0 lift gates. The log of rejected candidates is in the build but was not run.
- The full tour has not been repeated on the final commit.
- No game run of the exact files in the setup rebuilt on 2026-11-22.
