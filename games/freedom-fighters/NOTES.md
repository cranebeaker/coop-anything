# Freedom Fighters — working notes

## Identity (tested build)

- Store: Steam, app 1347780, buildid 6153020
- Freedom.Exe SHA-256 `B05CA73C44474320E1B7321C24BE66270F1DE2A0686B063B6CB18E9ED21DE9C9`, no version resource
- Engine: IO Interactive in-house engine (Hitman 2 era, before Glacier), Win32, Direct3D 8
- OS tested: Windows 11

## 2026-12-17 — Triage

### Observations (read-only look at the install)

- Install root holds only `Freedom.Exe`, `Launcher.exe`, `eax.dll`, `steam_api.dll`,
  `steam_appid.txt`, `streams.wav` and `Scenes/`.
- `Scenes/` has `AllLevels/`, `Cutscenes/`, `Singleplayer/` (C01A … C09RB) and a few
  ZIP/WHD/WAV pairs. No `Multiplayer/` scene folder in the Steam install.
- Strings in `Freedom.Exe` include `MultiplayerKOTH.cpp`, `MultiplayerStat.cpp`,
  `ZWINDOW_MultiplayerKOTH`, `Menu/Multiplayer`, `Multiplayer\Koth_`,
  `MultiPlayer\Demo_01\Loader`, `DirectPlayDll`; the exe imports `WS2_32.dll`.
- Engine module names appear only as strings (`sdl_engine.dll`, `RenderD3D.dll`,
  `SoundEngine.dll`, `scriptinterfaces.dll`), no such DLL files ship.
- The PDB path names a VS2015 `Win32-Steam` build: the Steam release is a 2020 rebuild,
  not the 2003 binary.
- `DIRECTORY.md` lists the game as a gap; it cites jackedhawk-117/freedom-fighters-re,
  which reports multiplayer code still in the PC exe but no playable match from
  re-enabling the lobby. Not yet read by me.
- Same-family games in the directory: Hitman: Blood Money (hbm-coop, OrfeasZ),
  Hitman 3 (hitman-coop). Both are later Glacier, not the same engine version.

### Derived

- Engine is statically linked into one exe: hooking means patching / DLL-injecting
  into `Freedom.Exe`, no engine DLL to proxy.
- The original game's King of the Hill mode (PC version had it) left netcode and UI in
  the exe, but the KOTH maps seem not to ship on Steam.

### Unknowns

- Whether the KOTH netcode is reachable or stubbed in the Steam build.
- Whether the 2003 retail/GOG exe differs (more intact MP) — not checked.
- `gh` CLI not installed on this PC, so open issues/PRs on the hub were not searched.

### Inconsistency to report (hub)

- `DIRECTORY.md` lists Hitman: Blood Money both as a mod (hbm-coop, line ~266) and as a
  gap with "no playable co-op mod found" (line ~606). Not fixed yet.

## 2026-12-17 — Comparison with jackedhawk-117/freedom-fighters-re

Source: https://github.com/jackedhawk-117/freedom-fighters-re, README on `main`, read
2026-12-17 (3 commits, README only, no tools). Labels below follow the README's own
observed/inferred split; I re-checked only what is marked "re-checked".

### Contradiction: different exe

- README analysed `Freedom.Exe` original SHA-256
  `d1525e1855bf15701ec84d20db52c72c1ff099afc5fb70ba954a9d403691a86c` (plus a patched copy
  `6bf3c3e4…ed473`), store not stated, "consistent with the 2020 re-release", run under Wine.
- Ours: `B05CA73C…1DE9C9` (Steam buildid 6153020). **Hashes differ**, so per AGENTS.md
  rule 5 its addresses (0x0056d270, 0x005a3710, 0x005a4750, 0x0058e720, …) must not be
  used on our build without re-finding them. Cause unknown (other Steam build? GOG?).

### Where the two analyses agree (re-checked on our exe, file offsets, read-only grep)

| Claim | README | Ours |
|---|---|---|
| MP code still compiled in | observed | agree: `MP_GameController.cpp` @0x2adcee, `MP_NumberOfPlayers` @0x28e8ec, `MP_Player%iActive` @0x2a6fa0, `MP_Player%iTeam` @0x2a6fb4, `UseMultiTap` @0x2a6c28 |
| KOTH map path built in code | `Multiplayer\Koth_02\Loader` | agree: `Multiplayer\Koth_` @0x2ac9cc, also `MultiPlayer\Demo_01\Loader` @0x2ac9e8 (not in README) |
| No `Multiplayer/` scene folder | observed | agree (Scenes has AllLevels, Cutscenes, Singleplayer only) |
| Slot names for players 2–4 in exe | "numbered later-slot variants" | agree: `HitmanGround2/3/4` @0x28e8bc–0x28e8dc, `MainCamera2/3/4` @0x2ab4a8–0x2ab4c0 |
| Lobby reachable from menus | "probably not", untested | not checked |
| Engine | "Glacier" | we called it pre-Glacier IOI engine; naming difference only, not a finding |

### New from the README (not yet verified by us)

- Config is read from `%APPDATA%\IO Interactive\Freedom Fighters\Freedom.ini`
  (`Key value`), not the game-folder copy; `-dbg_ini` prints it; `EnableConsole 1` +
  `EnableCheats 1` open a backtick console. No console command spawns a second hero or
  starts MP. Not verified on our build.
- Viewport setup function handles 2/3/4 players (split screen), i.e. KOTH was local
  split screen ("MultiTap"); README says nothing about DirectPlay/network code.
  Our earlier note of the `DirectPlayDll` string and `WS2_32.dll` import is not in the README.

### README open question 1 (second-player objects in campaign scenes)

Partly answered below: scenes declare `MainCamera2..4` but no `HitmanGround2..4` / `Hero1`.

## 2026-12-17 — C01A mission files, extraction and findings

Method (all on copies in `local/ff/`, game install untouched, nothing in the exe changed):
copied `Scenes/Singleplayer/C01A/*` (hashes of copy == original), `unzip` (standard
ZIP, deflate), then inflated `.GMS`/`.ZGF` with a 15-line Node script
(`local/ff/tools/inflate_glacier.js`, Node `zlib.inflateRawSync`).

### Observations

- C01A ships `FF-C01A_MAIN.{ZIP,WHD,WAV}` + `Loader.ZIP`. ZIP SHA-256 on our build:
  MAIN `6192c3cb…cc76`, Loader `9a4bf999…ac25`. Entries dated 2003-08-26.
- `FF-C01A_MAIN.ZIP` holds 13 files: ZGF, SUP, BUF, GMS, TEX, SND, ANM, LOC, OCT, SGP,
  RMC, RMI, PRM (README lists only ZGF, GMS, TEX, SND, LOC, OCT, PRM). `Loader.ZIP`: same minus ANM.
- **GMS and ZGF are compressed:** `u32 unpacked size, u32 file size, u8 0x00`, then raw
  deflate from offset 9. Inflated size matched the header exactly for all four files
  (MAIN.GMS 969,360; MAIN.ZGF 737,836; Loader.GMS 62,288; Loader.ZGF 279,680). The other
  types were searched as stored.
- Decompressed `FF-C01A_MAIN.GMS` has, at offset 968,256, a comma-separated scene
  property list: `…CameraFOV,CameraControlList,MainCamera,MainCamera2,MainCamera3,MainCamera4,HitmanGround,CameraFogBegin,…`
- **`MainCamera2/3/4` are declared, `HitmanGround2/3/4` are not.** `HitmanGround2`,
  `Hero1`/`Hero2`, `Player2` appear in no C01A scene file. Only one camera class name
  (`zDZCAMERA_FFCamera1`) and one `ZCAMERA_MainCameraControl`.
- Same check across all 26 `FF-*_MAIN` campaign GMS files: every one declares
  `MainCamera2..4`, none declares `HitmanGround2..4` or `Hero1..`. In C02A, C02B and C04D
  the list order differs (`MainCamera2..4` after `ItemsGroup`). FF-Intro, FF-StartUp,
  StartLoader and ErrorMessages declare none.
- Leftover MP content in C01A data (stored files):
  - `.LOC` (strings, both MAIN and Loader): `KOTHMap01` "GREENWICH VILLAGE",
    `KOTHMap02` "BROOKLYN…", `KOTH1..3Descriptor` (e.g. "FORT JAY"), `Player1..4` "PLAYER 1..4",
    `Multiplayer` ×3. (`cooped` is dialogue: "We were getting cooped up in there", not co-op.)
  - `.SND`: `MultiPlayer` ×43, announcer cues `MP_Spawn_01..06_M1`, `MP_NoAction_*`,
    `MP_Win_Soviet`, `MP_Win_American`, `MP_Flag_Soviet`, `MP_Startup`.
  - `.BUF`: `MP_Timer`, `MP_Score`, `MP_Kills`, `MP_Soviet`, `MP_FF`.
  - `.TEX`: `MP_SU_01a`.

### Derived

- The scene property schema reserves cameras for up to 4 players in every campaign
  level, but the levels only fill a single hero slot (`HitmanGround`). A second player
  needs either the code to create a second hero at runtime or patched scene data. Whether
  `MainCamera2..4` are bound to real objects or left empty is not known: only the name
  list was read, not the values.
- KOTH UI text, announcer audio and HUD strings ship in the campaign banks (probably
  a shared global bank), so the MP HUD/sounds may still load; only the KOTH maps are missing.
- `MP_Gives_Tonfa`, `MP_Beating_Jones`, `MP_Recruit` (ANM/ZGF) look like campaign
  animation or event names where `MP` is not "multiplayer" (guess; unverified).

### Unknowns

- Values bound to `MainCamera2..4` in the GMS (needs the GMS property table format).
- Whether the exe creates `HitmanGround2` at runtime when `MP_NumberOfPlayers > 1`, or
  expects it in the scene (needs xrefs to @0x28e8bc in Ghidra, our build).
- Formats of SUP, SGP, RMC, RMI, OCT, PRM, BUF beyond string search.
- Which exe the README used (store/build).

### Next steps (proposed, not done)

1. Ghidra on a copy of our exe: xrefs to `HitmanGround2` and `MainCamera2`, and re-find
   the README's lobby/viewport functions by their strings.
2. Map the GMS property table enough to read the `MainCamera2` value.
3. Verify the `Freedom.ini` console route on a copied test install.

## 2026-12-17 — Can the original multiplayer come back? Options for 2-player campaign co-op

Method: static, read-only, on a copy (`local/ff/exe/Freedom.Exe`, hash == original).
No disassembler installed (no Ghidra/objdump/capstone), so I wrote small Node scanners in
`local/ff/tools/` (`pe.js`: sections, imports, string xrefs by `push imm32`/`mov r,imm32`,
`E8/E9` callers; `rtti.js`: MSVC RTTI → vtable → constructor; `classinfo.js`). Function
starts are guessed from `CC` padding, so treat every "fn0x…" below as approximate.
Addresses are VAs in our build (image base 0x400000).

### Observations

- **Our function addresses match the README's** despite the different exe hash:
  MP controller 0x005a3710, viewport setup 0x005a4750, player/camera binding 0x0058e720
  are identical; README's lobby "start match" 0x0056d270 vs our 0x0056d280 (our start
  guess is coarse). Same code layout, so the README's labels very likely apply.
- **No network game code.** WS2_32 imports (ordinals) 3,4,9,11,19,23,51,52,57,115,116
  = closesocket, connect, htons, inet_addr, send, socket, gethostbyaddr, gethostbyname,
  gethostname, WSAStartup, WSACleanup. No recv/recvfrom/sendto/bind/listen/accept. All
  uses sit in 0x00424d90–0x004258xx, whose strings are `ZSysComWintel::DataToDebug`
  (`172.16.0.4`, IOI LAN debug output), `Send crash log?`, `mail.ioi.dk`, `mail from:`,
  `rcpt to:` (SMTP crash mailer). `DirectPlayDll` (0x006781cc) is only one key in the
  engine ini parser (next to `ColorDepth`, `DrawDll`, `DisableTextures`); no DirectPlay import.
- **MP = local split screen for 2–4 players**, all code present:
  - `MP_NumberOfPlayers` used by 7 functions incl. 0x005a3710, 0x005a4750, 0x005a86c0.
  - `MP_Player0..3{Active,Slot,Team,Skin,Charisma}`, `MP_Map`, `MP_KOTHGameType`,
    `MP_KOTHLimit` read in MP controller 0x005a3710 (called from 0x00580a18 and 0x005a3f2f).
  - `HitmanGround2/3/4` and `MainCamera2/3/4` referenced from 0x0058e720/0x0058e99b,
    0x005d3520/0x005d3d90 and others; `UseMultiTap` from KOTH window and 0x0057a900.
  - `MP_CheckInsideHill`, `MP_IF: Unable to find KILLER TEAM` (game rules/HUD).
- **The KOTH menu is built at boot.** RTTI: `CMultiplayerKOTH` vtable 0x006a7ef8, ctor
  0x0056c810, called from 0x00560863 inside 0x00560580, a straight-line function that
  constructs every menu (also `CBootMenu` ctor 0x00565840, `CMultiplayerStat` 0x0056db70)
  and registers each through a virtual call `[ecx+0x34]`. 0x00560580 is called once
  (0x0041d08c). The KOTH window's init (vfunc 2, 0x0056cd90) loads resource
  `rMULTIPLAYERKOTH`; that string has no other reference. `rMULTIPLAYERSTAT` is also
  loaded from 0x005a44bf (MP controller area), i.e. the end-of-match screen is wired in.
- Lobby map list: `KOTHMap01..03` (0x0056d840); paths `Multiplayer\Koth_` (0x0059c620),
  `*KOTH_02*`, `*KOTH_03*` (0x0059c0d0), `MultiPlayer\Demo_01\Loader` (0x0059c7e3).
  None of these scenes ship (Scenes has AllLevels/ErrorMessages, Cutscenes, Singleplayer, root banks only).
- Menu banks (`FF-StartUp`, `StartLoader`, `FF-Intro`, `Loader`; GMS/ZGF inflated) do not
  mention `MultiplayerKOTH`, `rMULTIPLAYERKOTH`, `Menu/Multiplayer` or `MP_NumberOfPlayers`.
  `FF-StartUp.LOC` has the label `Multiplayer` → "MULTIPLAYER" and "AMERICANS WIN!"
  texts; `FF-StartUp.SND` lists 46 `Streams/Dialog/MultiPlayer/...` cues (announcer
  `God_MP_*`, `FF_MP_*`, `Soviet_MP_*`).
- Input: imports `XInputGetState` (XInput 9.1.0) and `DirectInput8Create`.

### Derived

- "Recover the original multiplayer" means local split-screen King of the Hill, not
  online play: the PC exe never had netcode to revive.
- Code, menu window, HUD texts and announcer cues are present; the **KOTH maps are
  missing**. Reviving the mode needs (a) a way into the lobby (menu patch or console/
  script call) and (b) a map. Original KOTH maps exist only in other releases (unknown which
  ones; console data formats may differ) and cannot be redistributed. Making new maps
  needs IOI's level tools, which are not public (unknown if any community tool exists).
  → Playing KOTH on a campaign map (point `MP_Map`/loader at a C0x scene) is the only
  cheap path to test; success unknown.
- **Campaign co-op can reuse the split-screen engine path** instead of building it: viewport
  layout for 2 players (0x005a4750), extra camera slots already declared in every campaign
  scene (`MainCamera2..4`), player-slot binding by name (0x0058e720 → `HitmanGround2`,
  `MainCamera2`), per-player input (`UseMultiTap`, XInput). The missing piece is a second
  hero object (`HitmanGround2`) in campaign scenes.

### Options for 2-player local campaign co-op (ranked)

1. **Split screen through the MP code path (recommended to try first).** Set
   `MP_NumberOfPlayers=2` for a campaign level, spawn or clone a second hero at load
   (DLL injected into a copied exe; data patch of the GMS as an alternative), and let
   0x0058e720/0x005a4750 bind `HitmanGround2`/`MainCamera2` and split the screen. Risks:
   campaign scripts assume one `Hero` (objectives, cutscenes, recruit/charisma, saves);
   unknown how much MP code checks `MP_*` mode flags.
2. **Player 2 possesses a squad member.** FF already has recruitable AI squad mates; give
   one of them player-2 input and a second camera (same viewport code). Avoids spawning a
   new hero; campaign logic keeps one hero. Risk: squad AI fights the controller; needs
   the character control code mapped.
3. **Two game instances synced (Couchlink/LAN).** Each copy runs the campaign, a mod
   syncs the second hero as a puppet. Most work (full world sync, no netcode to build on);
   only if 1 and 2 fail.

### Unknowns

- Whether any runtime path (menu button, console, script) opens the KOTH lobby.
- Whether `MP_NumberOfPlayers` is an ini key, a script global or both (the README says
  the console's `globals`/`zdefines` exist; not checked).
- What 0x0058e720 does when `HitmanGround2` is missing from the scene (crash, skip, spawn).
- Which other releases ship KOTH maps, and their format.

### Next steps (need the owner's OK where marked)

1. **[OK needed: install]** Ghidra (Java 21 is already present) to decompile 0x005a3710,
   0x005a4750, 0x0058e720, 0x00560580 and the menu navigation. My byte scanners can't follow
   control flow.
2. **[OK needed: run game]** Copy the install to a test folder, start it with
   `@"<test ini>" -SKIP_LAUNCHER` so `Freedom.ini` (console + cheats) lives in the workspace
   rather than `%APPDATA%`, then read `globals`/`zdefines` for `MP_*`.
3. Then the first experiment: C01A with `MP_NumberOfPlayers 2`, and see what happens.

## 2026-12-17 — First runtime test (copied install), tooling

Owner approved: install Ghidra, run a copy of the game.

- Ghidra 12.2 (`ghidra_12.2_PUBLIC_20261016.zip`, official GitHub release, SHA-256
  `2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67` matched the release
  page), unpacked under `local/tools/`. **Does not run: Ghidra 12.2 needs JDK 25** (`application.java.min=25` in `Ghidra/application.properties`); only Temurin JDK 21.0.12 is installed. Headless analysis not done yet.
- Test install: full copy of the Steam folder in `local/ff/test/FF` (exe hash matches).
- Save safety: the game resolves `%USERDIR%` = `%APPDATA%\IO Interactive\Freedom Fighters\`
  via `SHGetKnownFolderPath` (string 0x006785ac, fn ~0x00421080; `Profiles` refs near
  0x006630f0), so a copied install still shares the owner's profiles. Backed up the folder
  and its hashes before running; hashes compared after the run: **no change**.

### Observations (run 1, ~2 min)

- Launched `Freedom.Exe @"<test>\Freedom.ini" -SKIP_LAUNCHER` directly (not via Steam,
  `steam_appid.txt` present): runs from the copy, no restart through Steam.
- **The `@"path"` argument works**: window came up at the ini's `Window 1`,
  `Resolution 1280x720`, `StartUpperPos 40 40` (window rect 38,38 1284x724). So the test
  ini can live in the workspace; `%APPDATA%\…\freedom.ini` was not written.
- `EnableConsole 1` shows the console log on screen: `PUSH SCENE SCENES\FF-INTRO.GMS`,
  `PUSH SCENE STARTLOADER`, `PUSH SCENE FF-STARTUP`, `FAILING TO GET LOCALE RESOURCE BRIEFING`,
  DirectSound EAX errors (harmless so far).
- **Main menu: GAME MENU → SINGLE PLAYER, OPTIONS, QUIT GAME, CREDITS. No MULTIPLAYER entry.**
- Input by `PostMessage(WM_KEYDOWN/WM_CHAR)` to the game window reaches the menu
  (Esc skipped intros, Enter selected items), so the game reads window messages, not only
  DirectInput. That allows driving it without the foreground window.
- Mistake: I typed a console command while the console was closed. The keys drove the menu
  into a "LOAD GAME – Load complete" screen. Profiles hashes unchanged afterwards, game
  stopped. Lesson: don't send menu keys blind; check a screenshot first and find the console key.
- Screenshots: `PrintWindow(hwnd, PW_RENDERFULLCONTENT)` captures the D3D8 window even
  when it is behind other windows. `CopyFromScreen` captured whatever was on top instead.

### Tools (local, to be cleaned up for the hub)

- `local/ff/tools/ffctl.ps1`: post keys/text to the game window, screenshot it.
- `local/ff/ghidra/scripts/DecompileList.java`: headless decompile of given addresses + callers.

## 2026-12-17 — Ghidra decompilation of the MP path (our build)

Tooling: Ghidra 12.2 needs JDK 25; owner approved a portable Temurin JDK 25.0.5.1+2
(`OpenJDK25U-jdk_x64_windows_hotspot_25.0.5.1_2.zip`, SHA-256
`849d380ab0a64d9098e7d3a2de28beb73841c3b255c8284f019ccd8748c5eb5b`, matched Adoptium's
published checksum), unpacked in `local/tools/`, set via `JAVA_HOME_OVERRIDE` in Ghidra's
`support/launch.properties` (original kept as `.orig`). Headless auto-analysis: 89 s.
Output: `local/ff/ghidra/out/*.c`. Engine accessors below are vtable calls on the globals
object `(*(DAT_0070039c+0x9b))->vf[0x134]()` / `vf[0x138]()`: `+0x88` get int, `+0x90`
get bool, `+0x60`/`+0x5c`/`+0x68` set.

### Observations (decompiled code)

- **0x005a3710 = `CMPGameController` constructor** (RTTI vtable name). Sets the global
  MP flag `*(DAT_0070039c+0x1b5d)=1`. If the global `Multiplayer` bool is unset it writes
  defaults: `MP_NumberOfPlayers=2`, P0 active slot 0 team 3 skin `Hero1\Ground` charisma 8,
  P1 active slot 1 team 4 skin `Hero4\Ground`, P2/P3 inactive, `MP_Map 0`, `MP_KOTHGameType 1`,
  `MP_KOTHLimit 3.0`. Registers messages `MSG_MP_MAPCONTROL/TIMEREND/POINT/KILL/BUNKERCONTROL/
  SPAWN/REQUESTSPAWN` and global `GameController_Rout`. Callers: 0x00580a18 (inside the
  huge 0x00580000 class factory) and 0x005a3ee0. So the controller is a scene object type
  that a KOTH scene instantiates; nothing in the campaign creates it.
- **0x0058e720 = hero init (virtual, vtable entry 0x006ac1b4).** The hero has a player
  index at `this[0x1a1]` (+0x684). It **publishes itself** as global `HitmanGround`/
  `HitmanGround2..4` by index, and reads its camera from global `MainCamera`/`MainCamera2..4`
  into `+0x676`. Index 1 also sets `ObjectHero`. It stores itself in the hero table
  `*(DAT_007003b8+0x2c39+idx*4)`. In MP mode (flag 0x1b5d) it picks spawn `*Hero` (team 3)
  or `*HeroSoviet` and the skin from the per-player table.
  → `HitmanGround2` is **not** a scene object; any hero instance with index 2 creates it.
- **0x005a4750 = MP viewport setup (vtable 0x006af024).** Reads `MP_NumberOfPlayers`;
  layouts at 0x006ed0d0 (2p), 0x006ed110 (3p), 0x006ed150 (4p); any other value → `int3`.
  2-player layout is a **horizontal split**: slot 0 = (x0, y0, w1, h0.5), slot 1 = (x0, y0.5, w1, h0.5).
  For each of 4 players it reads globals from the table at 0x006ed190 (stride 0x1c):
  `MP_PlayerNActive`, `MP_PlayerNSlot`, `MP_PlayerNTeam`, `MainCamera(N)`, `GroupNContent`,
  `MP_PlayerNSkin`, `HeroN`. With a camera present it gets the camera's `MainCameraControl`,
  sets the render viewport (renderer at `DAT_0070039c+0x190f`, vf 0xa0/0xd8/0xdc,
  FUN_0064dde0), logs `Slot: %d, SViewPort %d,%d,%d,%d`, binds camera↔hero via
  `(DAT_0070039c+0x1a9f)->vf[0xf8](i, cam, hero)`, then shows `ObjectDrawOSD`/`ObjectDrawOSD2..4`
  (per-player HUD) and finally `EndScreenCam`.
- **0x0057a760 (menu/input init, vtable 0x006a9dc8): per-player controllers.** In MP
  (`+0x103f` set) for i in 0..3: if `MP_PlayeriActive`, controller slot i is assigned to
  player i; otherwise input manager `DAT_007003a0->vf[0x24]` disables it. In single player it uses
  `ActiveControllerChosen`. 0x0057a8e0 reads `UseMultiTap` into `+0x664`.
- Campaign scenes (C01A, C05A, C09A checked) contain **none** of `Hero0`, `Hero1`,
  `Group0Content`, `ObjectDrawOSD*`, `EndScreenCam`, `GameController_Rout`; they do contain
  `MainCamera2`, `ZCamHelper`, `MainCameraControl`.

### Derived (answers)

1. **Original multiplayer:** split-screen KOTH needs a scene that supplies a
   `CMPGameController`, `Hero0..3`, `MainCamera..4`, `Group*Content`, `ObjectDrawOSD*`,
   `EndScreenCam`, `*Hero`/`*HeroSoviet` spawns and hill/bunker objects. Those come from
   the KOTH maps, which the Steam release does not ship. **Not recoverable from the Steam
   files alone.** Possible only with KOTH scene data from another release (unknown which
   ones, unknown compatibility, not redistributable), and the menu entry is gone too.
2. **Campaign co-op (2 players, local):** the engine has every runtime piece: N heroes by
   index (self-registering globals + hero table), per-player camera binding, split viewports
   with a ready 2-player layout, per-player HUD and per-controller input in MP mode. What a
   campaign scene lacks is only the second set of *objects*: a hero instance with index 2,
   a second camera with `MainCameraControl`, per-player HUD. A DLL mod can create or clone
   those at level load and then reuse 0x005a4750-style viewport setup, without building
   rendering or input from scratch.
3. Turning on the global MP flag (0x1b5d) in the campaign would also switch the hero init to
   MP spawns/skins and the menus to MP behaviour, so the mod should create the pieces itself
   and keep MP mode **off** (to be verified).

### Unknowns

- How to create a hero/camera object at runtime: the factory at 0x00580000 (class id →
  constructor) and the scene loader are the next functions to map.
- Whether a second hero runs AI/brain logic (squad, charisma) that assumes one player.
- Whether campaign scripts break with two `HitmanGround*` (objectives use `Hero`/`ObjectHero`).
- Console toggle key (not found yet; backtick on a US layout per the README).

### Next steps

1. Map the object factory 0x00580000 and the hero class (vtable around 0x006ac1b4): constructor,
   size, the field at +0x684, and how a scene instantiates it.
2. Build a minimal injected DLL (proxy or loader) for the **test copy only**: at C01A load,
   clone the hero, set index 2, create camera 2, split the viewport. First goal: two views, one
   controlled by pad 2.
3. Save safety before any campaign run: the game writes profiles/saves to `%APPDATA%`; the
   mod must redirect `%USERDIR%` (hook 0x00421080 / `SHGetKnownFolderPath`) to the test folder.

## 2026-12-17 — Step 1: hero class, object creation, exports (Ghidra, our build)

Query tool: `local/ff/ghidra/scripts/Query.java` + `q.sh` (read-only re-run on the
analyzed project: `sym:`, `vt:`, `dec:`, `callers:`, `strref:a+b+c`). Note: `.bat` argument
parsing splits on `,` and breaks on `|`, so the regex alternation is written with `+`.

### Observations

- **The exe exports 341 symbols** (export dir RVA 0x2dd340): 102 `ZGEOMCLASSINFO` and
  230 `ZROUTCLASSINFO` globals, e.g.
  `?ZFFHERO_ClassInfo@@3VZGEOMCLASSINFO@@A` 0x6ecfb8,
  `?ZCAMERA_ClassInfo@@3VZGEOMCLASSINFO@@A` 0x6e5024,
  `?ZCAMERA_MainCameraControl_ClassInfo@@3VZROUTCLASSINFO@@A` 0x6e8e10,
  `?ZFFActor_ClassInfo@@3VZGEOMCLASSINFO@@A` 0x6ed09c,
  `?ZGEOM_GeomSpawn_ClassInfo@@3VZROUTCLASSINFO@@A` 0x6e650c,
  plus engine entry points `RunEngine` 0x424d70, `CreateScriptEngine` 0x5f3410,
  `CreateScriptInterfaces` 0x5002d0, `CreateD3DDll` 0x607c20, `CreateProjectIf` 0x551060,
  `Create` 0x533cc0, `NotifyDestroy` 0x5f3430, `EditPrint` 0x424d50 (the former engine DLL
  entry points, now linked in). Full list: `local/ff/exports.txt`.
  → A mod DLL can find class infos with `GetProcAddress(GetModuleHandle(NULL), "...")`.
- **Hero class `ZFFHERO`** (RTTI): vtable 0x006ac060; constructor 0x0058ab50
  (`this, a, b, name?`; calls base 0x00480a40, registers ~30 messages such as
  `EnableCamera`, `DisableCamera`, `HeroTakingDamage`, `FFHero_ActorRecruited`,
  `StoreHitmanGlobalValues`); destructor 0x0058b5a0. Object size **0xf62** bytes
  (alloc in create function 0x0058bbc0). Class info 0x6ecfb8: create fn at +0x1f
  (= 0x0058bbc0), label `"ZPlayer"` at +0x2b (static init 0x004197a0).
  Hero init (vtable slot 85, +0x154) = 0x0058e720, see previous section.
  `ClassInit2` 0x005d00e0 (camera helper side) uses the same index for `CrossHair`/
  `CrossHair2..4` and warns `ZFFHERO::ClassInit2() ... No Main camera !!!` if the camera
  global is empty.
- **Player index `+0x684` has no direct writer** in the code (byte scan for
  `mov [r+0x684],…` found none), so it is set by the generic property/scene loader
  (unknown which property name), or defaults to 0/1.
- **Generic object creation:** `ZGeomBuffer` vtable 0x0068e2e4 (24 entries); slot 1
  = 0x00495f10 `CreateGeom(name, classinfo, id, arg)`: refuses when creation is locked
  (`ERROR: Creating Geom %s when geom creation is locked!!!`) or when called inside a
  constructor (`… savegame & probably alot more won't work`), allocates an id via slot 3
  if `id == 0`, then calls `classinfo->create` (+0x1f) through 0x004cbe20. It is the only
  caller of that path. ZGeomBuffer ctor sites: 0x004958e0, 0x004954f0.
  `ZGeomBuffer` is **not** the engine object at `*(DAT_0070039c+0x9b)` (that one has
  >77 vtable slots: globals get/set +0x134/+0x138, msg register +0x114, ptr→id +0x4c,
  id→ptr +0x58).
- Class infos are referenced in code only by their static initialisers: everything is
  created from scene data, by class.
- Hero spawn helpers exist: `SpawnPointList`, `SpawnPointList2..4` chosen by team 3..6
  (0x00592350); `Msg_SpawnAtPosDir`, `msg_mp_spawn`, `msg_spawnandstorm` handled in
  0x0054fd60 (actor side).

### Derived

- Plan for creating player 2 in a mod DLL (to verify at runtime): after the level has loaded
  (never inside a constructor), call `ZGeomBuffer::CreateGeom("HeroP2", &ZFFHERO_ClassInfo,
  0, …)`, set `hero[+0x684] = 2`, make sure global `MainCamera2` points to a camera
  (create `ZCAMERA` + `MainCameraControl`, or copy player 1's), then run the hero init
  (vtable slot 85) so it publishes `HitmanGround2` and binds the camera.
- The hero needs its model, animations and items from scene data. A bare `CreateGeom` may
  give an empty hero; cloning the existing `Hero` geom (its resources are loaded) is likely
  safer. Unknown how cloning works in this engine.

### Unknowns

- Where the `ZGeomBuffer` instance lives (global pointer) and the exact meaning of
  `CreateGeom` args 3–4.
- Which property sets `+0x684`, and the default for the campaign hero (1 or 0).
- Whether a runtime-created hero gets a model/animations without scene data.

### Next steps

1. Runtime probe (needs a DLL in the test copy): a tiny read-only DLL that logs, after level
   load, the campaign hero's `+0x684`, the values of globals `MainCamera`, `MainCamera2`,
   `HitmanGround`, and finds the `ZGeomBuffer` instance by its vtable. No game state changes.
2. Then the first write experiment: create the second hero.

## 2026-12-17 — ffprobe (eax.dll proxy): review, hardening, build. Game NOT run.

Source: `local/ff/mod/probe/ffprobe.c`, `build.bat`; output `local/ff/mod/probe/build/eax.dll`.
Built with the installed VS 18 Community MSVC 14.51.36231 (x86) + Windows SDK 10.0.26100;
nothing downloaded (MinGW not needed).

### Facts checked before writing the save redirection (Ghidra, our build)

- `SHGetKnownFolderPath` is called from exactly one place: thunk 0x0063364e ← 0x00421080,
  with GUID at 0x006c15ec = `{3EB685DB-65F9-4CF6-A03A-E3EF65729F3D}` (FOLDERID_RoamingAppData).
- 0x00421080 converts the path with `GetShortPathNameW`, which fails for a folder that does
  not exist; on failure the game logs `ERROR: Could not get roaming app data path` /
  `…short version…` and **falls back to `"\"` (drive root, string 0x0067856c)**. So the redirect
  target must exist before the game asks.
- `%USERDIR%` (`Keyboard.cfg`, profiles) expands from that result (0x0042c9a0 via a getter).
- `GetEnvironmentVariableA` (only user 0x0041dd90) reads `_NT_SYMBOL_PATH`,
  `_NT_ALTERNATE_SYMBOL_PATH`, `SYSTEMROOT` for the crash handler: not a save path.

### Hardening done

- Exe identity: SHA-256 of the running `Freedom.Exe` file (own FIPS 180-4 code, no bcrypt in
  DllMain; self-test with the NIST "abc" vector) must equal `b05ca73c…1de9c9`, plus in-memory
  spot checks (strings `MainCamera2`, `HitmanGround2`, ZFFHERO vtable slot 85, ZGeomBuffer
  slot 1). Any failure → log + `TerminateProcess` before the game's entry point runs.
- Refuses to run from any path containing `\steamapps\`.
- Creates `<exe dir>\userdata\IO Interactive\Freedom Fighters`, checks it exists and that
  `GetShortPathNameW` works, then patches the IAT slot 0x0067617c in memory only, verifies
  the old value was the real shell32 function and the new value is the hook. Any failure →
  terminate. Only `FOLDERID_RoamingAppData` is redirected; every redirect is logged.
- Probe thread: read-only, every read inside `__try/__except`, logs with date-time and thread id,
  logs on change or every ~30 s: engine/game pointers, MP flag, hero table [0..4] with vtable,
  index (+0x684) and camera id (+0x676), and the ZGeomBuffer instance (scan of .data).
- Logging via `CreateFileW/WriteFile` (append), static CRT (`/MT`), no user32/shell32/CRT DLL imports.

### Build checks (dumpbin)

- `14C machine (x86)`, DLL, DYNAMIC_BASE|NX_COMPAT. Dependencies: `KERNEL32.dll`, `ole32.dll` only.
- Exports 1–7 forwarded to `eax_orig.*` with the same names and ordinals as the original
  `eax.dll` (SHA-256 `e56ee2d6…768e1c`, x86, 2001-12-11). LNK4222 warnings for ordinals on
  `Dll*` exports are expected (kept to match the original).
- Lesson: MSVC `.def` forwarders (`name=eax_orig.name @1`) gave LNK2001 here; `#pragma
  comment(linker, "/export:name=eax_orig.name,@1")` works.

### Tests run (without the game)

- Test host (`selftest/host.exe`, loads the DLL): DLL logged host SHA-256 `30802b2c…499311`,
  equal to `Get-FileHash`; logged the mismatch and terminated the host with exit 0xFF;
  `userdata` was not created. → hash code correct, fail-safe works.
- Same host under a fake `…\steamapps\common\x\` folder: terminated with 0xFF, "running inside a
  Steam library".
- Not testable without the game: the IAT patch, redirect and probe on the real exe.

### Before the first controlled run

1. Deploy into the test copy only: rename `local/ff/test/FF/eax.dll` → `eax_orig.dll` (kept,
   not deleted), copy `build/eax.dll` in. Record hashes of both.
2. Re-hash `%APPDATA%\IO Interactive\Freedom Fighters` against the backup before and after.
3. Run, check `ffprobe.log` first: hash ok, redirect installed, then `SHGetKnownFolderPath
   … -> …\userdata` must appear before any menu; stop the game if not.
4. Reach C01A with screenshot-checked input, read the probe log, stop the game.

## 2026-12-18 — First controlled runs with ffprobe (owner approved deploy + run)

Deployed in the test copy only (`eax.dll` → `eax_orig.dll`, probe as `eax.dll`).

### Observations

- **Run 1: stopped by the fail-safe** (`in-memory build check failed`, exit 0xFF) before the
  game's entry point. Cause: `Freedom.Exe` is `DYNAMIC_BASE` (DllCharacteristics 0x8140, has
  `.reloc`), and the probe used fixed addresses. **Every address in these notes is for image
  base 0x00400000; at runtime add `GetModuleHandle(NULL) - 0x400000`.**
- Fixed (`g_delta`), rebuilt: probe SHA-256 `02d7a668…7b1a64`. **Run 2: base 0x00a40000, all checks
  passed**, redirect active, first `SHGetKnownFolderPath` call ~5 s after start (5 calls in total).
- The game wrote its new profile to `<test copy>\userdata\…\Profiles\FREEDOM FIGHTER.dat`.
  Hashes of the real `%APPDATA%` folder equal the backup before, during and after.
- With an empty profile folder the intro did not skip with Esc or Enter (about 90 s). Enter on
  SINGLE PLAYER then went straight into the first level, with no profile or difficulty screen seen.
- In the level (hero on screen, wrench, HUD): MP flag 0; hero table has only slot **[1]**,
  a `ZFFHERO`, **index +0x684 = 1**, camera id +0x676 = 0x40068740. Slots 0, 2, 3, 4 empty.
- **ZGeomBuffer instance = `*(*(engine+0x9b)+8)`**, engine = `*(0x0070039c)`. From 0x0048df00
  (`enginedatabase.cpp`, stores the new object at `this+8`); checked live with a read-only
  external reader (`local/ff/tools/ffread.ps1`): its vtable is 0x0068e2e4. The probe's
  `.data` scan logs "not found" because no pointer to it was found in `.data`.

### Derived

- The level is C01A (first campaign level; scene name not read from memory).
- Slot/index 2 is free in the campaign, as the second-hero plan needs.

### Not checked

- Live values of the globals `MainCamera`, `MainCamera2`, `HitmanGround`.
- `CreateGeom` args 3–4; whether a hero made at runtime gets model and animations.

### Next step (writes game memory: needs the owner's OK)

Decompile `CreateGeom` callers/args, then try creating a `ZFFHERO` with index 2 in the test copy,
from the game's main thread.

## 2026-12-18 — Second hero: how to duplicate one (decompiled), DLL built, NOT tried yet

Owner approved creating a second hero in the test copy (writes game memory).

### Observations (decompiled code)

- **The engine can duplicate geoms.** `ZGEOM` vtable `+0x1b8` (0x0045dcd0) =
  `Duplicate(parent, propertyBlock, name, className, withChildren)`; 0 for name/class = same as the
  source. `ZFFHERO` inherits it. It creates the child on the parent (`+0x294`) and copies base data
  (`+0x1b4` → 0x004da440) and attributes (`+0x1d0`). Cutscenes use it (0x004b4990), then call
  `+0x1c8`, which runs init `+0x154`, events 1 and 2, then init2 `+0x158`.
- With `propertyBlock = 0` the property loader (`+0x1cc`, hero: 0x00590620) does not run. That loader
  **reads the player index `+0x684` from scene data, then forces it to 1 when `Multiplayer` is
  false**, and allocates a 0x18-byte team object into `+0x54` (ctor 0x0059d330). This answers the
  earlier "which property sets +0x684" question. A mod must do both by hand.
- `+0x74` sets the LOCAL matrix/position; `+0x80` reads the world one. Base geom: matrix at +0,
  position at +0x24, parent at +0x50, object at +0x54.
- Init2 (0x0058df40) sends `CamFollowGeom` to the hero's camera, so giving player 2 the
  `MainCamera` of player 1 before init would probably steal that camera (derived).

### Built

- `local/ff/mod/coop1/` (`coop_part.c` + `gen.js`, derived from ffprobe): same protections,
  `PeekMessageA` IAT hook to run on the main thread, commands `dup` and `dump` via `ffcmd.txt`,
  and an access-violation logger. It loads and the hook installs; **`dup` has not been run**.
- `local/ff/tools/ffrun.ps1` (guarded launch), `fffocus.ps1` (do not send input while the game
  has focus).

### Test problem / correction

- Someone used the mouse/keyboard in the game window during this run (physical input seen, game
  quit to the menu without input from the agent), so the run was stopped before `dup`.
- The same may have happened in the earlier run: "Enter on SINGLE PLAYER went straight into the
  level" is therefore **not reliable**. The memory readings there are unaffected.

### Next step

With nobody touching the game: load C01A, write `dup` to `ffcmd.txt`, read `ffprobe.log`.

## 2026-12-18 — MILESTONE: second hero alive in the campaign (test copy)

Tested in one place only: the sewer base ("Soviet Domination, Summer 2003",
`AllLevels/FFHeroSetupStage02.zip`), several runs, the last one ~30 s with two heroes.

### Observations (last run)

- Two Chris models on screen, 100 units apart, hero table slots 1 and 2, 200/200 health each, own
  camera and HUD object each, no exception logged.
- Holding W for 1.5 s moved hero 1 by ~454 units (with walk animation); hero 2 did not move.
- After the duplication the screen follows **hero 2**, not hero 1.
- Real `%APPDATA%` saves unchanged, checked after the runs.

### Recipe (command `dup2`, main thread, between frames)

1. Ref lock: `engine+0x9b7` = 1 makes 0x004ce870 assert. If set, unlock with engine vtable `+0x14`
   and relock with `+0x10` afterwards (the engine does the same at 0x004abdf6).
2. Camera: duplicate `Camera01` (`ZFFCameraClass`) under its parent, init (`+0x1c8`), set global
   `MainCamera2` (globals object = db vtable `+0x138`; set = `+0x60(name, id, 0x10)`; get =
   `+0x88(name, &out)`; object to id = db `+0x4c(obj)`; id to object = db `+0x58(id)`). Without a camera
   the hero crashes at 0x005cdbc0 (`ZCamHelper`).
3. Hero: duplicate the **group** `Hero` (ZGROUP: `AmmoPistol` + `Ground`=ZFFHERO) with children.
   Duplicating only `Ground` puts both heroes in one group, at the same position.
4. HUD: hero `+0x852` is the per-player `ZGameOSD` (event on group `GameOSD`), from the table
   `ffgame+0x2c2d+4*(index-1)`; null for player 2 and needed in many places. `ZGameOSD` has no copy
   method (vtable +0x10 = debug break 0x006368b0); the mod supplies one (copy +0x85, set index
   +0x22db = 1, register in the table).
5. Hero fields: index `+0x684` = 2, team object `+0x54`, refs `+0x84e`/`+0x60e`; move the group; init
   the group with `+0x1c8`; then call the hero's init2 (`+0x158`) by hand, the group init skipped it.
6. `ZGameOSD` per-frame method (+0x3c, 0x00599040) is skipped for player 2 (no HUD windows yet).

Events on the hero, all copied: `CInventory`, `ZCamHelper`, `ZActionControlMap`, one `ZEventBase`.
Earlier note "`ffgame+0x2c2d` = per-player input" (probe field `input=`) was wrong: it is the HUD.

### Driving the game without focus

- Posted window messages do NOT reach the game; it reads the keyboard with buffered DirectInput
  (foreground only). **Earlier notes that PostMessage works are wrong**, those inputs were
  probably physical.
- The DLL injects keys in-process: hooks `DirectInput8Create` → `GetDeviceData`, and while a key is
  pending sets `engine+0x1b44` ("window active") and keyboard object `+0xc`/`+0x1b1`.
- Losing "active" pauses the level; holding a harmless key (ScrollLock) keeps it running.
- `local/ff/tools/ffauto.ps1` launches the test copy and reaches the level alone;
  `ffcmd.ps1` sends `key`, `tree`, `events`, `dump`, `dup2`.

### Not tested

Player 2 control, split view, P2 HUD, combat, AI reaction, death, recruits, level change, saving with
two heroes, other levels, long sessions.

### Next steps

1. Screen: give the view back to camera 1, then two viewports (MP setup 0x005a4750, layout 0x006ed0d0).
2. Input: route a second pad to hero 2's `ZActionControlMap`.

## 2026-12-18 (later) — MILESTONE: split screen, player 2 playable, one HUD each (test copy)

Still only tested in the sewer base, with a **simulated** pad (no real gamepad was connected).

### Observations

- Split screen, player 1 on top, player 2 below, each with its own camera and HUD (health, a second bar,
  weapon and ammo, crosshair, inventory wheel).
- Player 2 walks, turns, jumps (height 13.7 → 146.9 → 13.7), crouches, changes item, aims and fires
  (pistol 17 → 14 after 3 shots; player 1's ammo unchanged). Player 1 still walks on his own.
- Last run: 98 s up, about 35 s of it mixed input for both players (46 steps), 0 exceptions.
- Real `%APPDATA%` saves equal the backup after the runs.

### Recipe, on top of `dup2`

1. **Views** (as MP setup 0x005a4750): renderer `*(engine+0x190f)` vtable `+0xa0(i)` create view, `+0xa4(i)`
   get, `+0xb8(cam)` remove camera from view 0; 0x00648e50(view, cam) add camera; 0x0064dde0(view, rect) set
   rectangle; camera `+0x48 |= 0x400000`.
2. **Follow camera**: `MainCamera` only copies the object `FFCamera1` (event vt 0x006b4be8, hero id `+0x368`),
   referenced by hero `+0x84e`. Sharing it makes both views follow one hero. Copy it and push the copy on the
   second camera's `MainCameraControl` force-camera stack.
3. **Spawn point**: put hero 2 exactly on hero 1; the game pushes them apart (about 50 units). The earlier fixed
   offset of 100 units sideways was inside scenery: hero 2 turned and animated but never moved.
4. **Control**: hook `ZActionControlMap` `+0x3c` (0x005b3350) and, for hero 2 only, fill its action handles
   (`+0x6b`..`+0x163`) with the DLL's own type 2 actions. The mouse deltas (`engine+0x9f3/+0x9f7`) are global:
   swap in the right stick for that call only. Movement gates are in 0x00482370.
5. **HUD object**: `ZGameOSD+0x1d0f` is the geom `Bitmaps` (`ZOnScreenDisplay`, vt 0x006af26c), which draws the HUD
   and counts shots. Null = crash when firing (0x005ab0f0) or opening the wheel (0x00596710). Before hero 2's init:
   set global `HitmanGround2` = hero 2; duplicate it; copy the plain fields its property loader 0x005a6660 reads
   (the copy does not carry them); `+0x360` = 2; init, then init2 (`+0x158`) by hand. Hero init2 then finds
   `ObjectDrawOSD2` by itself (0x00598eb0).
6. **HUD after a view resize**: pieces are laid out again only when the cached camera `+0x368` or field of view
   `+0x36c` changes (0x005a76c0). Set `+0x368` = 0 after changing a view's rectangle, or the HUD disappears.
7. **Items**: `MSG_GIVEITEM` with the item name, sent to the hero (`+0x128`).

### Wrong turns (so nobody repeats them)

- "Hero 2 does not walk because his hands are empty": not shown. The cause was the spawn point.
- Attaching the HUD to the camera again (camera `+0x25c`) does not bring it back; it appends to a list of two.

### Known problems

- Player 1's HUD is squashed to half height after the split; the hint text is outside its box.
- Dialogue subtitles show only in player 1's half.
- Hero 2 gets one Molotov ammo stack and one grenade ammo stack that hero 1 does not have.

### Not tested

A real gamepad, melee, use/interact, the recruit commands, throwing, being hurt, dying, enemies, level change,
saving with two heroes, any other level, sessions over two minutes.

## 2026-12-18 (night) — real gamepad and first combat level (test copy)

### Observations

- A generic USB pad (0810:0001, 4 axes, 12 buttons) has no XInput. The DLL reads it with winmm `joyGetPosEx` and gives
  it to player 2. The owner moved player 2 with it, changed weapon and fired.
- The base map opened with two heroes alive, and entering the police station level through a sewer entrance worked.
  With `auto 1` the DLL made player 2 again by itself 3 s after the new hero 1 appeared.
- In that level, over a minute of play: player 2 fired at an enemy soldier at close range; no exception logged.

### Unknown

- The game itself also opens the pads through DirectInput (4 devices created: keyboard, mouse, two pads), so the pad may
  also drive player 1. Not checked.
- Whether enemies target player 2, player 2's damage and death, objectives or manholes used by player 2, saving.
- The right stick axes (r = x, z = y) come from memory of common mappings and were not checked by a controlled test.

## 2026-12-18/19 — vision, revive, shared charisma, inventory, fitted map (test copy)

### Seen working (log and screenshots; the first four in the owner's own play)

- **Enemies see player 2.** Actors collect their targets while the level loads (0x005a2600), before hero 2 exists. Send
  `Msg_SeerObjectAdd` {seer, object} for hero 2 to every actor's seer (128 enemies told in one level).
- **Revive**: the living player uses the "action" key at the body; it costs one medkit (8 to 7 logged), both directions.
- **Charisma** is kept equal: any rise goes to both (`ZGameOSD+0x1fb6`, refresh with 0x005a5e90).
- **Player 2's inventory** survives a map change (names and ammo saved by the DLL, given back with `MSG_GIVEITEM`).
- **Both players down** used to halt the game (int3 at 0x005953f5): single player has one ragdoll slot for heroes. The
  multiplayer branch of 0x00595250 has fallbacks; NOP the `jz` at 0x0059537a to always take it. Then the normal Game
  Over menu appears, and "Restart location" brings both players back.
- **Map fitted in the top half**: cameras draw into (view rectangle) x (camera rectangle), 0x0065c530, and the map has
  five cameras, one per layer. While `ZoneMap`/`SubZoneMap` is visible, give view 0 the rectangle {w/4, 0, 3w/4, h/2}.
  Windows are laid out in pixels of the view (0x004eed30, vt+0x220, 7 stack arguments): pass it a display object that
  reports the full screen size, or the text is cropped instead of shrunk. Set window `+0x90` = 1 to force a new layout,
  and clear the strips beside the map each frame (hook the view's `+0x44`, 0x0065c050).

### Wrong turns

- Shrinking the cameras themselves (rectangle or field of view) scales only some layers, and player 1's view halves it again.
- The "Resurrect" button in Game Over is a cheat. It shows if the ini has an `EnableCheats` line at all, even with value 0.
- A blind menu script started a new game and overwrote the test copy's profile. Back the profile up before each launch
  and check the page on screen before confirming.

### Not tested

The zone page of the map as a picture (only its transition was passed), clicking the map with the mouse, reviving with
the medkit in hand, saving with two heroes, the pause menu in split screen. Player 1's HUD is still squashed.

### 2026-12-19: allies hostile to player 2, recruiting in C03A, truck kill box

Build running in the owner's session; none of the three fixes has a finished test yet.

Observed:
- Owner's report: in the fire station level (C03A) recruits attacked player 2; the truck in the helipad level (C03B) does not hit player 2.
- Live read of C03A: 18 team-0 actors have no engine AI (`actor+0x92a` = 0); `actor+0x92e` is hero 1 for all 126 actors.
- The scene path is a string at `*(engine+0x2a3)`.

Derived from the code:
- `ObjectVisible` (id at `0x7142e4`) enters at ZFFActor vtable +0x168 (`0x59e080`). With +0x92a = 0 it goes on to the level script without a team check.
- `0x593220` drops damage between a hero and a character of the same team, so ally hits cost no health.
- `ZKillBox` (`0x5b1ce0`) in hero mode (+0x87) tests only the hero at +0x83. Called from `0x5b1b41` and `0x5b1c9c`.
- Recruit action = 6 in hero+0x9d7 (chosen) and +0x9d3 (shown); it runs through `0x59a7e0` (one: `0x597d30`, all: `0x597c40`).

Guess: the script treats a visible hero other than hero 1 as hostile.

Changes: drop `ObjectVisible` about hero 2 unless his team is in the actor's enemy mask; repeat the kill box test for hero 2; no recruiting by hero 2 in C03A.
Unknown: whether the C03A door script reads only hero 1's recruits (owner's observation, script not read).

### Next session: owner's list (2026-12-19)

First test the three untested fixes above (C03A recruits, C03A recruiting, C03B truck). Then:

1. Player 1's HUD and map HUD still squashed; ammo count sometimes far below the weapon icon; the throw charge bar goes out of place.
2. After a level restart, player 2 must get the weapons he had when the level started. Now he keeps what he had just before dying.
3. When a player is down, show the cross icon that wounded allies have.
4. 30 second limit to revive a downed player, with a visible countdown. At zero (owner's decision): the other player goes on alone, and the dead player's half of the screen becomes a spectator view that can switch between the living player's camera and the allies. Confirmed by the owner: it works the same whichever player dies, and the dead player returns at the next level or restart.
5. No medkit, no revive. The code already asks for one (`find_medkit` in `hHeroTick`), and all 8 revives logged in the last two played sessions (2026-12-19) spent one, so ask the owner whether they saw otherwise.
6. Both players can recruit the same ally. An ally already recruited by one must not be recruitable by the other, unless he is wounded: then whoever heals him keeps him.
7. After being revived, player 2 lost his weapon and came back with an earlier one.

Leads, not checked: 2 and 7 may both come from the inventory snapshot (`inv_snap`, every second while alive) or from the hero reset at revive (vtable +0x658). For 6, each HUD object has its own recruit list (+0x1dae, count +0x1fae).

## 2026-12-19 (morning): the seven points written and built, not tested yet

The build compiles. No test run reached a level with it: the owner was using the PC, and their input mixed with the test keys.

Observed (live memory, read only):
- HUD pieces (`CSprite2D` vt 0x006b8114, `CSpriteBorder2D` vt 0x006b813c) read the screen size once, when `+0xc3` is 0, and keep it
  in `+0xc3/+0xc7` (0x005ecd80). After the split, player 1's pieces still hold 1280x720 and player 2's hold 1280x360. That is the squashed HUD.
  The pieces are in three pointer lists at `ZOnScreenDisplay` `+0x659`, `+0x665`, `+0x671`.
- The menu sometimes opened on SINGLE PLAYER already, so a fixed key sequence landed on NEW GAME. One run made a stray second profile.
  Probably the owner's own key presses. `ffauto.ps1` now recognises each page before it presses a key.

Derived from the code:
- `ZGameOSD` has a per-frame icon list: count `+0x1cff`, entries of 0x18 bytes at `+0x4ff` (position, type, size, colour), drawn by 0x005a57a0.
  Type 8 is `amWounded`, the icon for actor order 5 (table 0x006adeb8).
- Recruit candidates: 0x00597720; "already mine" test 0x00597a20 (call at 0x00597846). Add to the list: 0x005967b0 (also sets the leader
  `actor+0x92e`; it does not check that the actor is in the table `+0x1da2..+0x1da6`). Remove: 0x00597e00. Heal: 0x00592410 (call at 0x0058da49).
- Level start: 0x0059c620 calls engine `+0xc(0,0,0,0)`, then database `+0xa4()`, `+0xa0("Singleplayer\<code>\Loader")`, `+0xb4(0)`.
- Follow camera `ZFFCamera1` (vt 0x006b4be8): per-frame method `+0x3c` (0x005cb9f0), hero id `+0x368`.

Changes (`local/ff/mod/coop1/rules_part.c`, all untested):
1. After a view change, HUD pieces forget the cached size.
2. Restart of the same scene: player 2 gets the snapshot from the level start.
3. `amWounded` icon above a fallen player, in both HUDs.
4. 30 s revive limit with a countdown for both; then spectator (partner's camera or an ally; Space / R1 changes the view).
5. No medkit, no revive: unchanged, the older code already asks for one.
6. An ally in one player's list cannot be recruited by the other; whoever heals a wounded one gets him.
7. 0.5 s after a revive, the things and the hand item from the last snapshot before the fall come back.

Test helpers: `go C03A` (direct level change, untested), `lim <seconds>` (revive limit).

## 2026-12-19 (08:28-08:47): test runs of the seven points

Method: test copy, C03 profile, `go <level>`, scripted keys and pad. New test mode: with `FFCOOP_DEAF=1` (set by `ffauto.ps1` only) the game
ignores the real keyboard, mouse and pads, so the PC can be used during a run.

Correction by the owner: the map where recruits attacked player 2 and only player 1 should recruit is the one with the gas pump, not the fire station.
Derived: C02A (`Collapse_GasPump`, `Collapse_GasSign`, the line "You wanna blow up that gas station?", the guard line "no one gets by until
Isabella is free"). C02B also has gas station geometry. The rule moved from C03A to C02A.

Observed, works:
1. Both HUDs have the same size and the ammo count is inside the weapon box (C03RB, C02A, C03A, C03B). Map HUD and throw bar not looked at.
2. `go C03A` inside C03A: player 2 got an extra medkit and died; after the reload he has the 18 things of the level start. Not tested from the pause menu.
3. Cross icon on the fallen player, in both halves.
4. Countdown runs in both halves; at zero: spectator, partner view and ally view, for player 1 (Space) and player 2 (R1).
5. Medkits 6 -> 0 over six revives, then "YOU NEED A MEDKIT" and the use key does nothing.
6. Player 2 beside player 1's recruits cannot take them; he healed a wounded one and got him (2/0 -> 1/1).
7. After each revive player 2 has 18 things and the same hand item (grenade, wrench).
- C02A: player 2 is refused as recruiter. Kill box: hits player 2 like player 1 (tested with a box in C03A, same class as the truck's).

Fixed during the runs:
- The prompt is rebuilt only when the text's address changes: the countdown stood still. Two buffers now alternate.
- A restart can create hero 2 at the same address: the shared charisma then fell to 0. It is now reset at every level start.
- Only player 1's HUD gets the level's "may not be recruited" list (`+0x2ef`, count `+0x4ef`): player 2 now obeys player 1's list.
- Revive distance 150 -> 200.

Not verified: recruits attacking player 2 in C02A (nobody was recruitable there before the tutorial advances; zero ally bullets in C03A, but the
"object visible" filter never had to drop a notice, so it is unproven); the C02A door; the C03B truck itself; a restart from the pause menu.
Known: in small rooms the ally view can sit inside a wall.

## 2026-12-19 (11:10): owner's second list, crash found, error recorder

Owner's report after playing C02B to C04C in split screen:

| # | Report | State |
|---|---|---|
| 1 | C04C (Warehouse District): the game closes when entering the flag building, only with the fast-motion cheat | found in the log, cause unknown |
| 2 | Player 1's menu is still big | fixed, seen in a test run |
| 3 | Map icons sometimes missing | fixed, seen in a test run |
| 4 | Player 2 should open the menu, leave and choose the level too | open |
| 5 | C01A: player 2 shows grenades and molotovs at 0 | fixed in a test run; not tried in a real new game |
| 6 | C01A roof: Jones's fence door closes and leaves player 2 behind; the explosion near the stairs is triggered by player 1 and its hole traps player 2 | open |
| 7 | Police station: snipers ignore player 2 | open |
| 8 | C03B (helipad): music loops after the explosion until a player dies; the truck does not kill player 2; player 2's orders sometimes ignored (recruits only follow) | open |
| 9 | Sounds near player 2 are not heard | open |
| 10 | Hotel level: prisoners do not follow player 2 to the sewer; they should follow whoever comes first | open |
| 11 | Final version: a start menu for split screen, with pad detection and who is player 1 / player 2 / keyboard | open |
| 12 | Pause menu: "split screen options" with friendly fire between the players and player model choice (allies, enemies, NPCs, Angela) | open |

Observed:
- Crash (09:42:42, C04C): access violation reading `c4a3435e` at `0x00610808` (set-transform, `0x006107e0`), called from `0x00618670`, which draws one
  particle or sprite packet from the render queue (`0x0065c3e0`). The packet's `+0x14` -> `+0x20` pointer held `c4a342a6`, which reads as the float -1306.1.
  The owner's crash window shows the same address and value.
- In C03B player 1's side shot player 2: actors with order 3 and order 1 ("ALLY BULLET" lines, 09:20 to 09:26).
- The fast-motion cheat sets the time scale, `engine+0x1b40`, to 2.0 (0.2 for slow motion).
- The map's icons are HUD pieces placed once, when the map opens, for the full screen (`0x005aa710`, dirty flag `+0x899`, count `+0x69d`, camera `+0x89a`).

Changes: icons placed again at half scale after the map is fitted; pause and game over pages fitted like the map; ammo that player 2 does not own is removed.

Error recorder: memory dump at the first crash (full) and the next two (stacks), F9 or select+start writes a mark with the full state, a state line every 5 s,
player 2's orders before and 1.5 s after, kill boxes within 700 units of player 2. Scripted runs now use their own profile folder (`userdata_test`).

## 2026-12-19 (11:35): played session with marks, causes found, fixes written and built, NOT tested

The owner played C01A to C06A (11:09 to 11:35) with the recorder on. The game was closed from its menu: no crash, so no memory dump yet. C04C was open for
50 s and the flag building was not entered.

New reports: the fallen player's camera should be free; player 2 should be in the cutscenes of the main character; in the rebel base (C03RB) player 2's half
keeps the full-size map; in C05A the level hands player 1 a sniper rifle and player 2 gets nothing.

Observed in the exe and the level scripts (static reading):
- Level scripts are compiled into the levels' ZGF files; `local/ff/tools/sdl.js` disassembles them. Scripts derived from `Generic.sdl` keep themselves at
  data `+0x1c` and the ONE hero at `+0x30`. Process: code object `+0x96`, data `+0x9e`, state `+0x64`, flags `+0xac`; run `0x005f56f0`, set state `0x005f9130`.
- Vehicles: `0x00515d00` tests the actors in the game's list; heroes are not in it. Cars and trucks send `MSG_MOVEMODIFY` to one hero, stored at car `+0x164a`
  from `HitmanGround` (`0x005172e0`, called at `0x00518b67`).
- Safe house door (C02A): `ZFFCareTaker_C02A` message handler `0x005bacc0` shows the closed door on `EnterBriefingRoom` (player 1 inside).
- Roof gate (C01A): `C01A_Jones.sdl`, code `0x4381` to `0x439c`, swaps the open gate for the closed one.
- Roof snipers (C02B): `BoxSniper.sdl`, state `0xd38b`, aims at `+0x2a0` (copied once from `+0x30`) and fires while `+0x56c` is set by ObjectVisible.
- Prisoners (C03C, C04C): the gate (`fencegate.cpp`, `0x005c2940`) sends `Prisoner_Follow` when its opening animation is well under way; `Prisoner.sdl` then follows `+0x30`.
  Opening is cancelled when the player moves or presses something else after 0.5 s (hero `+0x9e3` = start time, `0x005b3ef0`). Same for both players.
- Sound: the sound system (slot `+0x168`, `0x00536c70`) sets every sound's world position each frame; one listener, player 1's camera.
- Orders: a press between two directions of the cross gave two orders at once and the last one won (log 11:22:28, pov 22500).
- The weapon cheat is a timer in the HUD of the player who typed it (`+0x22e3`, `0x00599040`).

Written and built: empty throwables skipped; map icons at 0.625; free camera for a fallen player; whole screen wiped while the map is small; C02A door and C01A gate
stay open; snipers aim at whoever they see; trucks push player 2 too; sounds near player 2 moved to the same place around player 1's camera; one order per press;
prisoners follow whoever opened the gate; what a level newly gives player 1 also goes to player 2; weapon cheat for both.

Checks that ran: the 13 call sites, 3 table slots and 2 script patches match the bytes of the exe and the level files; the build succeeds. No test run yet.

Unknown: why the prisoners did not react to player 2 (the gate was open in the mark's picture and they were still calling for help); why the C03B music loops;
the hole near the stairs in C01A; player 2 in cutscenes; menus for player 2; split-screen options page; the C04C crash.

## 2026-12-19 (11:50 to 12:05): first test runs of the new fixes (C02B, scripted)

- All 6 + 7 + 3 patches go in; no exception in the logs of 9 launches.
- Correction: the game does not use the default script scheduler (`0x005fd6f0`). `0x00550f30` runs a few scripts per frame; its call at `0x00550fdc` is the one to
  hook. With the old hook the sniper and prisoner fixes never ran (a counter showed 0 scripts).
- Script patches now write a jump (`0x4d` + target) instead of zeros: opcode 0 was not confirmed to do nothing.
- Sniper aim: NOT verified. With the test profile the depot of C02A is already gone and the three snipers die at level start, also with the check skipped; why is
  unknown. The owner will try it in their own game.
- Free camera: starts behind and above the fallen player (seen). The game's line test (`0x004eba80`, called like in the hero code) did not stop it at the floor; as a
  stopgap it stays 60 units above the lower player (built, not seen in a run).

## 2026-12-19 (12:03 on): the owner plays the new build

Seen in the log of the owner's game:
- C02B snipers: WORKS. 12:07:07: all three (`sniper ... now aims at player 2`), player 2 down 0.7 s later (200 to -400), player 1 far away. They are alive only while
  the depot of C02A stands, so test C02B before blowing it up.
- C01A roof: player 2 got across after player 1 (gate script patched).
- C01A hole: player 2 falls at 747 18 -1195 (under the stairs that blow up when player 1 passes) and cannot leave. Written and built, NOT tested: after 3 s in there
  a player is put at 713 18 -1489 (player 1 stood there); hold R3 (player 2) or F8 (player 1) for 2 s in any level to go to where the partner just walked.
- Map of the rebel base: icons in place, player 2's half black, no leftovers (picture of mark 2).

## 2026-12-19 (12:10 to 12:22): more scripted runs, state at the pause

| Point | Result |
|---|---|
| Map or pause menu opened before player 2 exists | fixed, seen in a run: player 2 waits and the map stays whole; after the pause menu closes he appears and the split is right |
| C01A hole | fixed, seen: out after 3 s, standing on the floor at 713 18 -1489 |
| R3 for 2 s | works, seen (F8 for player 1 not tried) |
| Free camera | the owner says it moves well |
| C02A safe house door | the closing event fires and is ignored (log); player 2 walking through not seen, the door was never opened in the run |
| Weapons | the rifle was not a gift of C05A: player 1 carried it since C02A. Now player 2 gets one of each thing player 1 carries and he lacks, at each level start. Built, not tested |
| C03B truck | NOT verified. Player 2 died in the road with the fix on AND off, shot by soldiers, no car near. The truck (`GazTransport.sdl`) waits for a message before it drives. The owner tests it, with the god cheat on |

Test tools: commands `car 0|1`, `cars`, `meet <units>`, `hp <p> <n>`, `scripts`, `snipers`; `tools/ffcar.ps1` (not finished running once).
Not tested: sound by ear, orders, prisoners. Open: player 2's own menu, cutscenes, split-screen options page, the C04C crash.

## 2026-12-19 (13:05 on): the owner plays the 12:18 build

Seen in the log:
- C02A safe house: WORKS. 13:11:47 the closing event was ignored after player 1 went in; about a minute later player 2 went through the house (height 760) and on alone.
- C03B truck: KILLS player 2. 13:19:31: truck 590 away, 0.3 s later player 2 down, thrown about 420 units, health 200 to -95, player 1 more than 3000 away (so not their
  rocket). In the 11:22 session player 1 fell on the same street with -91. First hit at 13:17:33 was unclear (explosion near). Passes at 314 or more did no harm.
- Orders by player 2: follow, attack and defend reach both recruits within 0.5 s, one order per press, player 1's recruits unchanged.
- Snipers also switch to player 1 when player 2 falls. Weapon cheat gives player 2 a set too. Binoculars handed over at level start.
- Map opened before player 2 exists: waits, three times.
- Music loop (C03B, mark 13:20:50, read live with `tools/ffscript.ps1`): CAUSE FOUND. A hero who dies sends `Msg_Music_HeroDead` to the level controller
  (`0x00593cc0`, call at `0x00593ea3`), also when the other player goes on. `MusicController_3.sdl` then sets its `+0x6c` to 1 and never clears it; at the end of
  each tune it only plays the "lost" channel, so the last tune (here the explosion one) repeats until the level ends. Seen with `+0x6c` = 1 in C03B after player 2 fell and in C03A
  after player 1 fell. Fix written and built 13:23, NOT tested: the message is sent only when the other player is down too.
- Truck in C03A also killed player 2 (13:29:14, 140 to -157 hp); both down, so the level restarted, 23 things given back. Owner's game.
- C03C (13:30 to 13:32): player 2 stayed at the start, nobody opened the fence. Prisoners still untested.
- C04C with fast motion (speed 2.00, 13:33:26 to 13:34:42): passed with NO crash, so the crash is not reproduced. Not known whether the flag building was entered.
- C04C crash, read in the code: `0x00618670` draws particle packets (slot `0x006bddb8`, packet in the first argument); the transform comes from packet `+0x14` -> `+0x20`.
  Retired render pieces go to a ring of 0x2000 (`+0x268` write, `+0x26c` read); `0x0063cc50` frees them: normally up to the previous frame (call `0x0063ef81`), but up to the
  CURRENT frame when more than 0x1000 wait (calls `0x0064b646`, `0x0064b801`). GUESS, not proven: with two views one frame can free a piece the other view still draws.
- Built 13:37, NOT tested: packets with an unreadable pointer are skipped and logged ("render: bad packet"), and early recycles are logged ("render: recycle").
- Mark 2 (13:37:41, C04D), owner: "enemies in T pose when player 2 goes too far from player 1" (players ~17,300 apart; god cheat on, "blind AI" off). CAUSE FOUND in the code:
  `CEntityTracker` (per-frame `0x005bfe00`, slot `0x006b38f0`) puts far actors to sleep, measured from ONE follow camera (the hero at tracker `+0x64`, `0x00591ae0`).
  Enemies stay awake up to 3500, 8000 in front, 15000 with a flag; others 2500 / 5000. Entry 0x17 bytes: actor, position, `+0x10` awake, `+0x11` last needed (sleeps 4 s later).
  Fix built 13:42, NOT tested: actors near player 2's follow camera count as needed and are woken (2 per frame at most). Test command `track 0|1`.
- C05A (13:39:44, owner's game): player 2 was handed `RifleSniperDragunov` and `AmmoSniper`, which player 1 carried and player 2 lacked.
- Mark 3 (13:42:42, C05A), owner: "only player 1 ends this map, by getting on the boat; player 2 does not". Log agrees: player 2 was on the boat at 13:42:15, nothing; player 1 at 13:42:37, Mission Completed.
  CAUSE in the code: `CCheckInside` (test `0x004afc30`, slot `0x00690e48`) watches one object, `HitmanGround` = hero 1 when the level names none (`0x004af6d0`).
  Its `CheckInsideEnter` message opens the exit menu or "SubzoneCompletedMenu" (`0x005703c0`). Fix built 13:44, NOT tested: an area counts as entered when player 1 OR player 2 is in it,
  in every level except C02A. Test command `area 0|1`. This reaches every such area (alarms, briefings), so side effects are possible. May also cover part of wish 4.
- 13:46, owner (C06A, players ~18,000 apart): "enemies very far from player 1 do not act with player 2" = same cause as mark 2; "the shots are not heard" = the sound fix (in that build) is NOT enough.
  Read so far: each frame the sound system places sounds (`+0x168`, our hook), then drops positional ones (type 1) beyond their reach `+0x5c` from the listener (`0x00536990`); types 4, 5, 8 have no place.
  Cause of the missing shots: unknown. The next build logs each kind of sound near player 2 once ("sound '...'"). NOT tested.
- Mark 4 (13:46:12, C06A), owner: the level should end when player 2 reaches that point (-1341 -1597 24090); it ended only when player 1 got there. The level was left before its areas could be read.
- Areas read live in C07B (`tools/ffareas.ps1`, read-only): 13 `CCheckInside`, ALL watching player 1 only: seven `Music_Box_*`, `PrisonBox`, `Trigger box`, `Collision Box`,
  `CheckInside Box`, `NearTunnels`, `Corridor`. The rebel base (C07RB) has `ActivateBriefing`, `ActivateBriefing_01` and `ActivateMapMenu`, also player 1 only: that is wish 4 (player 2 opens the map menu).
  The 13:44 area fix is meant to cover all of these; NOT tested. In a base it also lets player 2 start the briefing.
- 13:50:05, C07B (owner's game): player 2 opened a gate with 5 prisoners. Read live: all 5 prisoner scripts still hold player 1 as their hero (`+0x30`), so they follow player 1.
  CAUSE: our own fix only worked in C03C and C04C. The level limit is gone in the 13:50 build, NOT tested. The gate log itself works (right player, 5 prisoners).
- Mark 5 (13:50:39, C07B), owner confirms: "the prisoners went to player 1". Picture: all five around player 1 at the sewer while player 2, who opened the gate, stands far away. Still to test with the 13:50 build:
  they follow player 2, and they also escape when player 2 brings them to the sewer.
- Revive in the owner's game (C07A): player 1 down 13:52:43, revived by player 2 at 13:53:07, 21 things back, health 200. What took 260 health with the god cheat on was not logged.
- Mark 6 (13:55:04, C08A), owner: "here both players lose their inventory and pick up what is on the ground". Log: player 1 had 10 things 4 s after the start, player 2 23 (our code gave him his old set back).
  Fix built 13:56, NOT tested: in C08A player 2 starts with a copy of what player 1 has at that moment (revolver, wrench, binoculars, SMG), not his old set.

### 2026-12-19, 13:57-14:05: C08A water, end of the owner's session

Observed (owner's game, 12:18 build):
- Session 13:05-13:58 ended with a normal exit, 0 EXCEPTION lines.
- C08A: player 1 in the water (y -488) went from 200 to 0 health within 7 s; player 2 stood at the same height for at least 10 s and lost nothing.
- Player 2 revived player 1 in the water (13:57:55); 1.6 s later player 1 was down again. One medkit wasted.

Derived (decompiled, level files):
- C08A has an object `Box_Water` and the class `ZDamageBox2` (tick `0x5dba60`, slot `0x6b688c`). It hurts only the objects in its list (+0x48, "TrackLinkObjects"), so a hero made later is never hurt.
  +0x50 seconds allowed inside, +0x54 on, +0x87 seconds outside until it forgets, +0x93 health per hit, +0x97 hits per second, message `DamageInfo` with the struct at +0x57.
- `ZDamageBox` (tick `0x5db180`, slot `0x6b6790`, list +0x84, struct +0x54) is used in C07B; `ZDamageBox2` also in C09A. `FireDamageBox` (C08C, C08E, C09A) has no list of objects.
- With the god cheat on, `0x58b9c0` takes no health for `DamageInfo`.

Built 14:01, NOT tested: the same rule for player 2 with his own timers, log lines "water: ...", test command `water 0|1`.

Open: whoever is revived in the water dies again at once (the box does not forget while the body lies in it).

### 2026-12-19, 14:03-14:20: scripted tests of the fixes (test profile, owner not playing)

Passed (what was run, what came out):
- C08A water: zone says 3.0 s allowed, 200 health, 2 hits per second. Player 2 at y -488: 200 -> 0, down. Player 1 as control: down too.
- C06A: only player 2 at the end point -> area `SewerMenu` -> "MISSION COMPLETED" (player 1 still at the start). C05A: only player 2 on the boat -> `SewerBox` -> menu "SEWER / REBEL BASE".
- C05A area `KillBox` tells the hero himself. With our area rule it would have killed player 1; now the one who walked in is told. Player 2 in it: player 2 down, player 1 alive.
- T pose (C04D, players ~17,000 apart), same spot: `track 0` soldier stands in T pose; `track 1` he moves and shoots player 2.
- Music (C03B): player 2 down, "no lost tune" logged, music script `+0x6c` stays 0.
- Prisoners (C07B, gate opened through `0x5c2940` by a test command because the fence is electrified until the generator is blown up): all five scripts now hold player 2 as their hero.
  Owner, 14:20: "they do, I checked it" (they follow player 2).
- Rebel base C07RB: player 2 starts the briefing and makes "VIEW MAP" appear.
Not passed: "VIEW MAP" shows in player 1's half and player 2's use button does nothing there; player 1 has to press it.

Shots not heard near player 2: CAUSE FOUND. `ZSoundGraph` (`0x53b8d0`, vtable `0x6a2b6c`) drops a sound with flag 4 when no chain of rooms joins its room to the listener's. Shots, hits and
falls have flag 4, voices do not. Fix: sounds we move to player 2 skip that test (flag 4 off, 0x20 on during the call).
  C06A, players ~21,900 apart, traced to their end: fix on, 11 of 11 shots and 14 of 14 hits and falls played; fix off, 0 of 10 and 0 of 12. Voices played in both.
The engine also has a path for up to 4 listeners (sound system `+0x49`, table at `+0x15`, `0x5390d0`), unused in the campaign. Not tried.

New wish (owner): when the LEVEL changes (not the map) both players have the same weapons. Built: each gets the weapons and ammo the other has and he lacks, the larger ammo count wins; first aid and
tools are left alone; not between maps of one level. Tested with both alive, C02B -> C04D: both lists equal. C02A -> C02B: the rule stays quiet.

### 2026-12-19, 14:20-14:26: player 2 and the menus, C04C again

- Player 2's pad now drives the menus: Start = Esc (pause), cross or left stick = arrows, A = Enter, B = Esc; at the rebel base's map X = "view map". Start with Select stays the error mark.
  Run with a scripted pad, player 1 idle: pause open, down, closed; C07RB: X opens the map, A picks the zone, right, A on "ENTER LOCATION" -> both players in C07B.
  B on the map leads to the pause menu, as Esc does. Not tried with a real pad.
- Prisoners, measured 11 s after the gate opened: 192 to 1104 units from player 2, more than 24,000 from player 1.
- C04C at speed 2.00 in and on the flag building, twice (about 35 s and 20 s): no exception, no "bad packet" line. The crash was never reproduced on purpose, so the guard is not proven.
  "render: recycle" lines only while the level loads. One of 18 pictures was all black, not seen again in 9 pictures of the same place; cause unknown.
- 0 EXCEPTION lines in all scripted runs since 14:00.

### 2026-12-19, 14:26-14:33: player 2's menu in the lower half, revive in the water

- Owner: "el menu de p2 aparece en la pantalla de p1". The fitted menu is drawn by view 0 (player 1's). When player 2 opened it, view 0 now takes the lower half and view 1 the upper one,
  and player 2's follow camera (hero `+0x84e`) copies player 1's pose while the menu is open. Copying the camera at `+0x676` did not work: the game sets the pose again every tick.
  C07RB, scripted pad, players apart: pause menu and map of player 2 below, player 1's view above, both halves back after closing; player 1's Esc menu still above.
  Known: the upper half then shows player 2's health and weapon, because view 1 draws his HUD. Not tried with a real pad.
- Owner: a player revived in the water shall appear beside the partner. Built for ZDamageBox2 (C08A) and ZDamageBox (C07B). C08A, player 1 revived player 2: moved from the water to player 1's place,
  no further cold damage; both were shot down a few seconds later. Owner about this test: "salio perfecta". The other way round (player 2 revives player 1) and C07B not tested.

### 2026-12-19, 14:35-14:54: split screen options in the pause menu

Owner's request: a "split screen options" entry in the pause menu with damage between the players, and each player's look.

Observations (decompiled code, then seen in the running game):
- Body of a character = mesh number at (`obj+8`) `-> +0x6c`. ZLNKOBJ `+0x2d0` (0x00466360 -> 0x004620d0) takes another character's mesh and carries the running animation over by bone; works while paused.
  The multiplayer start (0x0058e720) sets the same number from `HeroN\Ground`. Only characters of the loaded level have meshes in memory.
- A hero ignores hits of his own team twice: bullets in 0x005936B0 (ZFFHERO `+0x668`, source id at info+12), other damage in 0x00593220 (`+0x664`, source id at info+0). Both compare `(+0x54) -> +4`.
- Pause page = `ZWINDOWSP1/Menu`, class CLinkMenu (vtable 0x006a7600, command handler `+0x8c` = 0x0056a220). Its `QuickLoad` button exists but is hidden on every opening and no arrow leads to it.
  Buttons (class 0x00699924): command number `+0x68`, flags `+0x6c` (bit 2 = skipped), neighbours left/right/up/down as ids at `+0x78/+0x7c/+0x80/+0x84`, text in children Normal/Focus.
  Text widget: text copy at `+0x97`, set with `+0x284`; place `+0x70`, hide `+0xbc`; window `+0x2ec` gives a button the focus.

Built: QuickLoad becomes "SPLIT SCREEN OPTIONS"; its page reuses the same buttons (friendly fire, player 1, player 2, back) and puts everything back on leaving. Choices are kept in `coop_options.txt` beside the game.

Tests (scripted, 0 exceptions in all runs):
- Player 2 shoots player 1, shotgun: switch off, 2 shots, health stays 200; on, each hit takes 20. Enemies still hurt both with it off (C08A). Only bullets tried, not grenades or molotovs.
- Page with keys and with player 2's scripted pad: change, left/right, BACK, B; OPTIONS still opens the game's own page.
- 11 body changes in 5 levels (C01A, C02A, C05A, C08A, C09A); choice survives C03A -> C03B; a look the level does not have falls back to Chris.
- "Angela" = the character Isabella; of 7 levels listed she was only in C02A.
Not tried: real pad, mouse on the new page, cutscenes and melee with another body, whole levels played with one.

### 2026-12-19, 14:56-15:37: player 2 in Chris' cutscenes

Owner's wish: "quiero que p2 este en las cinematicas de cris".

Observations (decompiled code and scene files, then seen in the running game):
- The movies are scenes of their own, `Cutscenes\MovieCuts\FF_<code>\Loader` (names built in 0x0059c620), with their own characters. Chris is in MC01A, MC07, MC09, MC10 and RB02-RB08;
  not in MC01, MC01B, MC02, MC03, MC05, MC06. His names there: `Chris`, `ChrisCut02/03`, `Chris_Cut11`, `Hero`, `Hero_06`, `Hero_Stage01_SU_Talk`, `Hero_Stage06_WI_talk`, `Hero_Stage07_WI_talk`.
  No name with "cutseq" or "cutscene" in the scene files of the 26 levels (the same search finds them in all 17 movies).
- CCutSequence: 0x004b2470(list) starts a list (only call 0x004b4313); every actor comes from 0x004b4990(name, list, info) (only call 0x004b2580). info: `+0x0d` animation, `+0x11/+0x15` first and last frame,
  `+0x1a` only those frames, `+0x1d` has an animation. Body: vt `+0x22c(id, 0x11)` or `+0x224(id, 0x11, from, to)`, then `+0x32c(1)`.
- Lights: each character has a list (manager at database `+0x5d35`, vtable 0x0068ece4, handle at node `+0x68`). "UpdateLightList" (0x00640590, one call, 0x0064035e, once a frame before drawing)
  takes each moving light off the objects it does not reach. A moving light only looks in the rooms of its place; rooms of an object: node `+0x5c`, add with 0x004d95f0(node, room, weight).
- Node flag 0x08000000 marks objects loaded with the scene; setting it on a clone crashes at 0x004976c1 when the scene ends (my experiment, removed).

Built: when a list starts and Chris is in it, he is cloned (`ChrisP2`, vt `+0x1b8`), placed beside him and given the same animation; the copy goes when he goes. Only with co-op on.
Place: 70 units to his side; MC10 70 behind (they sit side by side); MC07 and MC09 have many shots, so 62 units to the side as that shot's camera sees it, on the side with more room. Not made inside the van of MC01A (two seats, two brothers).
Lights: the copy had no room in RB02 and was black; it now gets the actor's rooms. Copying the lights every 200 ms let it flicker (the engine took them off again each frame); now copied right after UpdateLightList.

Tests (scripted, 0 exceptions with the delivered code; pictures looked at):
- Same lights as Chris, counted per frame: RB03+RB05 1022 of 1023, MC09 847 of 848, MC10 526 of 526, RB06 520 of 520, MC07 and the start of RB08 2955 of 2957. RB02: 50 frames differ, 49 of them in the first second, when Chris himself has no light and neither is in the picture.
- Played to their own end: MC07 -> RB08, MC09 -> C08A, MC01A -> C01A, both levels with player 2. RB08 -> C08RB and RB02 -> C02RB with slightly older builds. Co-op off: Chris is alone (RB03).
Known: the copy always looks like Chris, the look chosen for player 2 is not used in movies; he does what Chris does at the same moment; in close-ups and in the van he is not seen.
- Skipped with Esc: RB03 -> C03RB and MC09 -> C08A, player 2 created in both, 0 exceptions.
Not tried: every movie whole at normal speed; skipping with a pad. The owner has not seen them yet.

"Angela" is Isabella Angelina: the subtitles of the opening movie name her.

### 2026-12-19, 19:54-20:10: owner's session with the 15:36 build, crash after a revive

Observed (owner's game, real pad):
- C01A -> movie (player 2 created in it) -> C02B -> C02A, 0 exceptions until the crash. Split screen options: looks changed for both players, friendly fire switched on, bullets hurt in both directions (30 or 60 per hit).
- C02A: player 2 shot player 1 down (19:59:21) and revived him (19:59:25.25). 0.6 s later, while giving his things back: breakpoint at 0x0046775f, "Send crash log?", game over.
- Marks 1 and 2 (C02B, player 2's pause menu open): the owner has not said what they were for.

Derived (decompiled code, memory of the crashed game read without writing):
- 0x00467740 stops on a breakpoint when an action starts while another runs: action manager hero `+0x1ce`, running action at its `+4`. Player 1 had one of type 0xd there.
- Our restore changes the weapon in the hand (hero vt `+0x480`, 0x00590140) 500 ms after a revive and did not look whether he was busy.
Unknown: which action type 0xd is; earlier revives did not hit it.

Built in mod/next, NOT tested: things come back at once, the weapon goes to the hand only when no action runs (given up after 6 s); "next item" uses the same check.
Also: while a menu is open player 2's pad no longer reaches his hero. Whether the cross really gave orders behind the menu is not shown: the "ORDER" log line only records the button.

### 2026-12-19, later: grenades and fire never reached player 2

Owner: with friendly fire on, player 1's molotovs and grenades do nothing to player 2, the other way round they do. Movies "looked good"; wish, NOT to be built now: player 2 should just stand there instead of repeating Chris' moves.
Cause (decompiled code): blast (0x005833e0), fire (0x00583b80) and the warning (0x00585200) take their victims from `CEntityTracker` (ffgame `+0x2c11`, vtable `+0x84` = 0x005c0330).
Its list is filled once at level load (0x005c0500); player 2 is created later and is not in it. So enemy grenades and molotovs cannot have reached him either (derived, not watched).
Built, NOT tested: the query hands player 2 over after the last actor, only to callers in 0x00582000-0x00586000. Enemy blasts and his own now hurt him too. Delivered to mod/coop1 with the revive fix, because the owner wants to test it himself.

### 2026-12-19, 20:07-20:20: owner's session with the 20:05 build (real pads)

Passed in play: 0 exceptions, normal exit.
- Revive crash: 7 revives (4 of player 1, 3 of player 2). At 20:17:41 player 1 was busy when his things came back; the weapon waited 0.55 s ("is free now") and the game went on. That is the case that crashed before.
- Player 1's fire hurts player 2: 4 hits of 60 (C02A, 20:12:36). Player 1's grenade: 425 away, radius 600, health 90 -> 9 (20:19:16). Blasts beyond their radius did nothing.
Open: after the revive at 20:16:51 player 1 had nothing in his hand; not known whether he held something before he fell. Blasts with friendly fire switched off: see the log order of the switch, not claimed here.
C01A gave both players 1500 health (player 1 had it before player 2 existed); reason unknown.

### 2026-12-19, 20:20-21:16: long session, crash in C08C while player 2 placed C4

Observed: 56 minutes, C03B to C08C with the 20:05 build; stopped at 21:16:35 in 0x004e5842 (breakpoint, animation key lookup). Owner: player 1 was about to raise the flag, player 2 had just put the C4 at the helipad and "was walking very fast".
State lines: 21:16:24.6 player 2 at -25004 828 -42008; 21:16:29.6 at -27460 -1507 -46666 (far under the ground); 21:16:34.7 his place is NaN. Health 200 all the time.
Dump: the C4 movement had dropped the bomb (`+0x54f` = 1) and begun at game time 171.5 s; hero `+0x94a` (bullet hit) = 177.8 s; crash at 190.5 s. Nearly all his movement history, look rate (`+0x80f`) and camera values are NaN, so the first bad value is gone.
Derived: his speed ran away until the place overflowed; the animation code then got a NaN time. UNKNOWN: what made him faster. Not shown: any link with the C4, the hit, or the blast change of 20:05.
Built in mod/next, NOT tested, NOT delivered: run_guard (rules_part.c) writes down the last 16 frames when a player is faster than 6000 a second for three frames or his place or heading is broken, and puts him back where he stood.
Read-only tools: local/ff/tools/ffscanmem.js, ffclass.js, ffdiff.js (full dumps).

### 2026-12-19, evening: weapon rule changed (owner)

Owner: only in Tatarin's level (C05A) player 2 has player 1's weapons; in the rest of the game player 2 keeps and collects his own. Replaces "same weapons at every new level".
Built in mod/next, NOT tested: C05A adds player 1's weapons and ammo to player 2's, takes nothing away; elsewhere only mission things (kind 0: C4, binoculars, first aid) and the wrench are handed over; player 1 gets nothing from player 2 any more.
Also seen in the log (21:12:22): coming back to C08A from C08B emptied player 2 again and he got a copy of player 1's things. Now only the first arrival empties him.
Known limit: player 2's things live in memory only. After closing the game, the first level loaded gives him a copy of player 1's (seen 20:21:24, C03B).

Same evening, owner approved: player 2's things are kept in a file (`coop_player2.txt` next to the game copy, one set per level number, written at most every 5 s and at a level start). Read once, at the first level after the game starts; the level before is used if this one has no set. The game's saves are not touched. Replaces the "known limit" above. C08A empties player 2 only when player 1 has 5 things or fewer.
Checked: the save and load code alone, outside the game (round trip, full file, cut and damaged files: 10 of 10). NOT checked in the game: this, the weapon rule, the runaway guard. Delivered to the owner's test copy with these three, backup in local/ff/backup/before_weapons_2126.

### 2026-12-19, 21:29-21:36: first session with the 21:26 build; new crash in C08E

Observed: `coop_player2.txt` is written (16 things, level 9); C09RB -> C08D -> C08C -> C08D -> C08B -> C08E, player 2 gets no weapons from player 1. C08C was played again without the runaway; run_guard never acted. The cause of that crash is still unknown.
Observed: a blast 39 away from player 2 (radius 1000, 21:30:41) and his health was 200 three seconds later. Not explained.
Crash 21:36:10, C08E, 10 ms after player 2 was made: access violation at 0x00583cc3 (in 0x00583b80, the tick of a burning object). It reads the character tracker at ffgame `+0x2c11`, which is 0, while one CEntityTracker object does exist. In the two older dumps the pointer is set. Not our hNear hook: it was not reached.
UNKNOWN: who leaves the pointer at 0, whether it was already 0 before player 2 was made, whether it happens every time in C08E. Dump: ff_1219_213610_1.dmp.

Owner's wish: player 2 also gets his own allies from the sewer in the C08 maps (6, or what his charisma allows) and 12 in the final fortress. Research only, nothing built:
- `C08_SewerRecruitSpawn.sdl` (C08A to C08E) sends `Msg_SpawnAtPosDir` to fighters waiting in a list: 7 in C08A, C08C, C08D, 6 in C08B, 12 in C08E, never more than player 1's charisma. It needs mission `C08A_Vent` done and an open sewer.
- C08C has 12 waiting fighters (`VentFighter01` to `12`, seen in the dump); C08B and C08D name 12 too. So 5 or 6 are left over, and none in C08E: there copies are needed.
- Joining a player: message `Friendly_Follow` plus 0x005967b0 on his HUD object, limit at HUD `+0x1fba`. An actor must be in the HUD's table (`+0x1da2`), which a copy may not be.
- C09A does not use this script; its `SewerFighters` group holds 10 named fighters.

21:41:41, same crash again in C08E (C09RB -> C08E, 14 ms after player 2 was made): it repeats, 2 of 2. Same state: pointer 0, dump ff_1219_214141_1.dmp. The reader is the level's `FireController` (class CFireController, tick at vtable 0x006ab604). The tracker (`TrackLinkObjects`) is alive. Still unknown: who clears the pointer.
Built in mod/next, NOT tested, NOT delivered: the tracker's own tick puts the pointer back when it is 0 and the log says whether player 2 was there already; the fires wait until then.
Confirmed in the game at 21:41:34: player 2's 13 things came back from the file after the game was closed and opened. Small: he carries two wrenches.

Tracker fix delivered to the owner copy (owner said yes), backup local/ff/backup/before_tracker_2143. Not tested in the game yet.
21:45:09, C08E with the fix (owner's play): no crash. "pointer was 0, put back by the fires, player 2 there". The tracker's own tick never reported a 0 pointer. Derived, not proven: the pointer is lost while player 2 is being made, in C08E only as far as seen.

### 2026-12-19 21:55, C08E: player 2 flung away, recorded; then a crash at 21:56

Observed (owner's play, 21:43 build, game speed x2):
- 21:55:01.8: player 2's heading turned 50-90 degrees per frame, his speed went from 1500 to 10900 a second in 0.13 s.
  The guard put him back 11 times. After each put-back he was about three times faster. He ended 882,000 below the map,
  dead, and could not be revived (spectator at 21:55:45).
- 21:56:05.9: access violation at 0x005fb620, about 1 s after the menu was closed. Stack: "Execute Pop Scene"
  (0x00493260), 0x0048fae0, script DLL destructor 0x005f14f0, 0x005fb000, 0x005faf50, 0x005fb600 (frees a hash table;
  a bucket held 0x70). So the level was being taken down.

Read in the code:
- `hero+0x445..0x44d` is the hero's own velocity: the move (0x00484380) passes it to the movement every frame, and
  the game's own "place him here" (0x004840e0, hero vt+0x5b0) sets it to 0. The plain position setter (vt+0x5f0),
  which the guard used, leaves it alone.
- `hero+0x1d6` is the id of the thing he stands on (get vt+0x428, set vt+0x424); `hero+0x591` switches on
  being carried along by it.
- `hero+0x65d..0x665` is what vt+0x5c4 returns; it is not where the speed is kept (a first guess, wrong).

Built in the work copy, compiled, NOT tested in the game: the guard clears the velocity and the carrier when it puts a player
back, the third time within 4 s it puts him beside the other player, and the recording now has the velocity, the thing he
stood on and the carry switch.

Derived: the kept velocity explains why every put-back failed. Unknown: what starts the spin and the first acceleration
(also seen at the C08C helipad, 21:16); whether the 21:56 crash comes from it (a damaged table, writer not found).

Owner's answer: at 21:56 they had raised the last flag of C08E and chose to end the level in the menu, so the crash at 0x005fb620 is in the normal end of the level, not a restart. Cause still unknown.
Delivered to the owner copy at 22:00 (owner said yes): the guard that clears the velocity. Not tested in the game. Backup local/ff/backup/before_runaway2_2200.

### 2026-12-19 22:02-22:07, C09A, the last map (owner's play, build with the velocity guard)

Observed: the game had accepted C08E as finished in spite of the 21:56 crash (C09A opened, player 2 got his 14 things from the file). C09A was played from start to end at speed x2 in about 4 minutes; the level was taken down at 22:06:29 without a crash and the "Credits" page came. The owner says it ends well. No exception, no runaway.
Not seen in this run: a fall or a revive (both alive all the time), player 2 in the water, player 2 at the end (he stood at -10429 1805 -2641 for the last 2 minutes, player 1 finished at about -17966 3289 -3947). The velocity guard never had to act, so it is still untested.
The campaign has now been played to the credits in co-op, over several sessions and builds (not in one run with one build).

### 2026-12-19 22:10-22:24, scripted tests: cause of the runaway found and fixed (work copy, owner said yes to the tests)

Observed (C08E, speed x2, a random pad bot for player 2, command `roam`):
- Reproduced: player 2 with the binoculars in hand. The recorder names what he stood on: `PosBox_Hand`, a part of the binoculars in HIS OWN hand. Standing still he rises slowly, then goes to 6800 a second.
- Only two things the players carry have a part with floor flag 0x20 (object base +0x3c, low byte f1): `Binoculars` and `BombC4`. The box is switched on when the thing is in the hand. The C08C case was with the C4.
- The x > -250 side of that spot in C08E has no floor: he was already behind the wall; a fall there never ends.
- Fix `hand_no_floor`: flag 0x20 is cleared on the parts of the thing in a player's hand. Fix off: 7 guard hits in 22 s and 2 in 12 s. Fix on: 0 in 22 s (binoculars) and 0 in 18 s (C4).
- The velocity guard worked each time it was needed. New: a fall of more than 5000 units brings the player to his partner (tested once, from outside the map).
- A first fix (refusing the carrier in hero vt+0x424) never ran: the game does not set it through that slot for this case. Removed.
- Earlier guess that `hero+0x65d` or an explosion was behind it: wrong.
- Crash 21:56 at the end of C08E: NOT reproduced. C08E -> C09A twice with `go`, once with both players dead and player 2 at about y -883000: no crash. `go` skips the pause menu the owner used. Whether the runaway caused it is unknown.

Red picture when hurt (owner's wish, weaker): OSD +0x689 picture, +0x68d strength, set through 0x005ec2b0 from 0x005a5c32 and 0x005a5fe4. Both calls now draw 55%. Mean red of the upper half at the strongest hit: 253 before, 162 now, 45 without it. Damage is not touched.

Delivered to the owner copy at 22:25 (owner said yes): hand_no_floor, endless-fall rescue, red picture at 55%. Backup local/ff/backup/before_handfloor_2225. Not yet played by the owner.

### 2026-12-19 22:30-23:05, scripted tests: player 2's own fighters from the sewer, and a full squad table (work copy, NOT delivered yet)

Observed, with the game's own rule (`C08_SewerRecruitSpawn.sdl`, mission flag `C08A_Vent` set by a test command while that script loads, charisma 4):
- C08B, C08C, C08D, C08E: 4 fighters come out for player 1, then 4 for player 2, and each follows his own player.
- C08A entered directly: nobody comes out for player 1, so nobody for player 2. C08A with fighters coming out: not tested.
- Most of player 1's fighters come out before player 2 is made (about 3 s after the load), so they are counted when he appears.
- The script's exit spot is the lid's place plus (10, -150, 100) in world axes (compared in C08E: 11498 -135 -21449 both ways).
Observed, partly simulated (charisma set to 12, the missing calls sent by a test command), C08E: 12 and 12, armed, 14 s of battle after that; restart of the level, both players dead, exit to C09A: no crash.

Rule built: as many for player 2 as came out for player 1, never more than his charisma has room for; waiting fighters first, then copies. C08 maps only.

How a waiting fighter is copied (each missing step stopped the game or left him idle):
1. copy the group (vt +0x1b8); 2. animation tables +0x49a (vt +0x5a4); 3. team record +0x54; 4. properties the copy loses: +0x492, +0x73a (who watches), +0x792..+0x79a (weapon templates), +0x7a0 (health); 5. leader +0x92e, read for every footstep;
6. group init (vt +0x1c8), then the second start vt +0x158 (0x0059e350), which copies skip: watcher lists, weapons; 7. the script: start values object from the script engine (0x007003a4, vt +0x54), `<ThisGeomRef>` through 0x007003a8 vt +0x40, `iRank` -1 (vt +0x24), load vt +0x3c, start vt +0x44, pointers kept at geom data +0x1c; 8. an entry in both HUDs' tables of actors who can join (+0x1da2, as 0x00599f10 does).

Squad table overflow, older bug of the mod: ffgame holds 32 squads of 0xf4 bytes (+0xd91, count +0xd8d). Only soldiers check for "full"; a hero takes the next one. C08E has 32, so player 2 got number 33 at +0x2c11.
- Proven: count 33 in the dump, player 2's squad pointer = ffgame +0x2c11, and player 2 getting a follower crashed there (0x0058994d). This is who cleared the tracker pointer at +0x2c11 (open since 21:36).
- Fix: with a full table player 2's squad lives in the mod's own memory. Since then no "pointer was 0" line in C08E.
- Guess, not proven: the crash at the end of C08E (21:56) came from the same overflow.
- Other maps seen: C08A 18, C08B 14, C08C 25, C08D 16, C09A 11.

Unknown: saving and loading while copies exist; enemies that choose targets by squad may not count player 2's squad in C08E.

Delivered to the owner copy at 23:12 (owner said yes): player 2's sewer fighters and the squad table fix. Backup local/ff/backup/before_allies_2311. Not yet played by the owner.

### 2026-12-19, late: online co-op, plan only (nothing built or tested)

Owner's wish: both ways should be possible, chosen when the game starts: split screen (also streamed to a friend) and real online play with one copy of the game each.
Proposed order: 1. guide for streaming the split screen, check that the guest's pad reaches player 2; 2. small online test: two copies on one PC, one map, each shows the other player moving (unknown: whether the game allows two copies at once); 3. combat, the host decides about soldiers, bullets and health; 4. whole campaign; 5. easy connection and start menu.
The online work goes in its own folder, so the split-screen build stays as it is. Not started: the owner asked to save the progress for now.

### 2026-12-20 09:05-09:12, C08A (owner's play, the 23:12 build)

Observed: hand_no_floor acted for the binoculars and C4 of both players, no runaway so far; three restarts with both dead, no crash. At speed x2 the water kills after about 1.8 s (3 s of game time).
Mark 1 (09:10:24), owner: "the allies player 2 rescues go to player 1". Player 1 led 6 of 12, player 2 none. No gate was opened and nobody came out of the sewer.
Read in the scripts: 2 fighters of C08A join at the start (`C08A_BoatRecruits.sdl`). The wounded rebels run `defector.sdl` (also in C03C, C04C, C07A, C07B): when healed they check the charisma of, report to and follow the one hero in their +0x30, player 1. Our heal hook only acted on wounded who were already in the other player's list.
Derived: that is the cause (the heal itself was not logged).
Fix built 09:11 in mod/next only, NOT run in the game, NOT delivered: the heal hook remembers who healed a fighter nobody leads, and the script's +0x30 is set to that player, as for the prisoners.

09:12:42-09:12:56, C08A, the game's own sewer rule (first time seen here): 5 fighters came out for player 1 (he now leads 12 of 12), 5 were called for player 2 and all 5 follow him. No exception.
Wrong: player 1's came out near 11500 270 500, player 2's at 4092 105 -3831, about 9,500 units from player 2. Cause: the mod takes the lid nearest to player 1's START, and C08A has several.
Fix built in mod/next only, NOT run: the lid nearest to the first fighter who comes out.

09:16-09:19: C08A -> C08C -> C09RB -> C08D, no exception. C08D: 7 fighters for player 1, 7 called for player 2.
To check in a scripted run: player 2 had 24, 23, 22 things at three level starts in a row. He may have used them (throwables), or one is lost per map change: unknown.

09:19-09:41, owner's play, 23:12 build. Observed: sewer fighters for both players in every C08 map (C08A 5+5, C08B 6+6, C08C 7+7, C08D 7+7, C08E 12+12 and again after a restart), all seen joining where checked. C08E had 32 of 32 squads: player 2 got his own. C08E was ended from the menu after its last flag: no crash this time (once; the 21:56 crash), movie, then C09A.
The item count question is closed: the thing that went missing (22 to 21) is an empty molotov.

### 2026-12-20 08:57:15, crash right after a restart of C08A (before the watch; log `log_before_jugar_090536.log`, dump `ff_1220_085715_1.dmp`)

Observed: 0x004d2562 reads a null string, called from 0x00595570 (hero vt +0x66c, "the action in front of him") for player 2 (edi 0f119ee0). The CAction belongs to 0f1183f0, the `MonkeyWrench` in player 2's copied group; its name at +0x7a is 0.
Derived: the group copy does not copy the name of an action; player 2 starts on top of the copied wrench, the game offers it to him and reads the name.
Fix built in mod/next only, NOT run: hero vt +0x650 (0x00591f60, finds that action) returns nothing for an action without a name.
Waiting in mod/next, all untested: healed rebels follow who healed them; player 2's fighters use the lid player 1's came out of; this one.

09:41-09:46, C09A to the credits, owner's play, 23:12 build: revives worked both ways, player 2 walked into `EndLevelBox` and ended the campaign himself, credits, normal exit. 0 exceptions in the whole session (09:05 to 09:46).

### 2026-12-20 09:50-10:03, scripted tests of the three fixes (work copy, owner said yes)

Two readings above were WRONG and the fixes built from them were replaced:
- The places logged as "came out at" are where the fighters WAIT hidden, not where they appear. In C08A they do not use a lid: `C08A_Vent.sdl` puts them at random spawn points of the vent when it is blown open.
- The four of mark 1 are `FreedomFighter_01_WI_01/03/04/05` with plain `friendly.sdl`, not `defector.sdl` (only `HintDefector` has that one in C08A). They fight alone near 3576 -305 9003 and fall. In both scripts the healed man reports to the hero in +0x30.

Fixes as delivered:
1. Any fighter nobody leads follows whoever heals him: +0x30 of friendly.sdl and of the scripts made from it is set to the healer until he is in that player's list. C08A: 3 healed by player 2 went to him, 1 healed by player 1 went to player 1; HintDefector joined player 2 later (after 7 s, within 25 s). The heal was called by a command, not with a pad.
2. Player 2's fighters appear where player 1's first one appeared. Simulated with player 1 beside the vent: 4 and 4, same place, all joined. With the real vent: not tested.
3. Nameless action: player 2 was handed an empty action. Guard on: 4 s without trouble. Guard off: crash at 0x004d2562 through 0x005956be, as at 08:57. The natural way there (copied wrench) was tried three times and did not come up, so it is not reproduced.
Regression: C07B gate, 5 prisoners follow player 2; C07B -> C08A -> C08E loaded one after the other; 0 exceptions with the guard on.
Delivered to the owner copy (owner said yes), backup local/ff/backup/before_heal_*. Not yet played by the owner.

### 2026-12-20, 10:05-10:31: start menu for split screen, and the base map for player 2

Owner's decisions: "SPLIT SCREEN" in the main menu opens a page that saves and goes back; NEW / LOAD as always; controls chosen from a left/right list.

Observations:
- The start menu scene has the global `StartupZWindows` (in a level it is `ZWINDOWSP1`). Pages are CLinkMenu pages; a menu's buttons 0..5 open the page whose id stands at menu `+0x180 + 4*n`.
  The main menu uses 0..3. The page `OptionsDemo` (four buttons and BACK) is in the scene; no way to it was seen in the menus.
- A copied text widget (`+0x1b8`) has no font (`+0x9f`), size or text, and drawing it crashes (0x00441986). With `+0x93`, `+0x9f`, `+0xa3` taken from the original and the text set again it draws.
- The game puts its own buttons back in their places every time a page opens.
- The game looks for a pad only at the start and only XInput pad 1 (0x004289CC).
- Esc is read through the hero's action map: with a pad's map for both heroes nobody could open the pause menu.
- The base map's area has three names: `ActivateMapMenu` (C03 C04 C05 C07), `ActivateMapSelector` (C08), `ActivateGoToAnotherZone` (C02 C09). The mod knew only the first, so player 2 had no map in C02, C08, C09.
- The Esc that closes the base map opened the pause menu too, also for player 1's keyboard.

Built: fifth main menu button, page with players 1/2, control of each player (keyboard and mouse, pad 1-4, USB pad 1-2), friendly fire; pads looked for every second on the page.
Keyboard for player 2 = player 1's own action handles placed in player 2's map. An absent pad falls back to another pad or the keyboard.

Tests (scripted input, final or near-final builds): assignment rules, 10368 combinations, 0 wrong; every row, pads appearing and going, BACK and Esc, whole menu by pad; keyboard P1 + pad P2, pad P1 + keyboard P2,
two pads, one player with a pad: only the right hero moved; pad unplugged in play; END GAME back to the menu; map opened by player 2 alone in all seven bases; map opened and closed with four control set-ups in C07 without the pause menu;
sewer menu and its map by player 2 alone in C03A. 0 exceptions from the first working build on (three crashes before it, all fixed).
Not tested: any of this with a real pad in hand, the mouse for player 2 and on the new page, sewer entrances other than C03A, whole levels with swapped controls.
Real detection: the owner's USB device shows up as two USB pads (unknown whether two pads or a two-port adapter).
Known: the "VIEW MAP" text appears only in player 1's half.

Installed in the owner's version at 10:34 with their yes.

### 2026-12-20, 10:50-11:05: the start menu's two ways

Owner's decision (replaces the page that saved and went back): SINGLE PLAYER starts the plain game; SPLIT SCREEN works like the single player menu, asks for the controls of both players, then the difficulty.
Built: SPLIT SCREEN -> NEW / LOAD / DELETE PROFILE (the game's own page, title changed) -> NEW or LOAD -> PLAYER 1, PLAYER 2, FRIENDLY FIRE, CONTINUE -> difficulty (NEW) or the list of saves (LOAD).
The entry chosen sets the number of players; the "PLAYERS" row and its line in the options file are gone. The page link is changed only while the menu handles that one command.
Single player: no second hero, no split, controls left to the game (keyboard, mouse, the first XInput pad as the game reads it). USB pads that are not XInput work in the menu only: the game does not know them.
Tests (scripted input, 0 exceptions): both ways forward and back with Esc; split LOAD -> C03RB with two heroes; END GAME; single LOAD of the same save -> one hero, whole screen, W moves him, the game's own pause menu;
END GAME; split NEW with a scripted pad -> difficulty -> name -> C01A with two heroes. Assignment rules: 10368 cases, 0 wrong.
Not tested: a real pad, the mouse on the new page, an XInput pad in single player.

Installed in the owner's version at 11:06 with their yes. Not yet played by the owner.

### 2026-12-20, 11:07-11:27: a pad in single player

Owner's wish. Built: in single player keyboard, mouse and every connected pad (XInput 1-4, two USB pads) work together, nothing to choose. The pad layout is the one of split screen. The pad takes the hero's action map while it is used and 0.3 s longer, then the keyboard has it back. The game itself sees its own XInput pad at rest, so nothing counts twice.
Mistake on the way: the time of the last touch was stored as `tick | 1`, 1 ms in the future on even ticks; compared unsigned, the pad was dropped on about half the frames and the weapon wheel blinked. Compared signed now.
Test artefact: out of focus the game keeps the last real mouse movement (`engine+0x9f3/+0x9f7`) and the camera turns for ever. Zeroed in test mode only.
Tests (scripted pad): walk, look, aim, fire, jump, crouch, next weapon, wheel opens every time and the right stick picks the shotgun, pause menu opens and B closes it without reopening, death by a fall, GAME OVER and restart by pad, END GAME by pad, S walks him back right after the pad.
Split screen again (C03A): pad moves only player 2, W only player 1. 0 exceptions, except one: the test command `kill 1` in single player breaks at 0x004ce2f8 (an assert of the game; a real death is fine, cause not looked into).
Fire, jump, crouch, next weapon, death and restart were run before the timing fix; not repeated after it.
Not tested: a real pad, taking a pad out while playing in single player.
Installed in the owner's version at 1125, backup local/ff/backup/before_singlepad_1125. Not yet played by the owner.

### 2026-12-20, 12:08-12:21: pad at the base map in single player, player 2 frees Isabella (work copy, NOT delivered yet)

Owner's report after playing 11:46-12:06: in single player the pad cannot choose the map in the sewer; in the police station (C02B) player 2 passing Isabella does nothing, and later the two fighters of the gas station map (C02A) could not be recruited.

Observed:
- Single player, 11:25 build: standing on the map area, X does nothing (reproduced). Cause: the hook that knows the map areas (`hInside`) was installed together with player 2, so never in single player.
- The second sheet of the map (CHANGE PAGE, group `Objectives`) was not taken for a menu: the pad was dead there, in split screen too.
- `C02B_Isabella.sdl` waits until ONE hero (+0x30, player 1) is within 300, then calls `FreeVIPPRisoner` and sets `C02B_Isabella`. `C02A_Troy.sdl` is the same. No other campaign level script scanned calls `FreeVIPPRisoner`.
- Owner's log: player 2 at 5403 1600 3775 at 12:00:28, Isabella stands at 5544 1580 3531; charisma stayed 1.75 at the end of C02B, which is room for ONE recruit.

Fixes: `hInside` goes in at the start; `Objectives` counts as a menu; while Isabella or Troy wait, their +0x30 is the nearest living player, afterwards whoever came (the other one if that one dies).

Tests (scripted, 0 exceptions):
- Single player: X opens the map, cross and stick move, B closes, CHANGE PAGE and back, HOTEL -> ENTER LOCATION loads C03C, ACCESS SEWER opens with X. A zone already finished offers no ENTER LOCATION (the game's own rule).
- Split, copy of the owner's save of 12:00: player 1 8,000 away, player 2 beside Isabella: charisma 1.75 -> 2.00. Kept after leaving by the sewer. C02A: room for 2, player 1 followed Isabella to the safe house and recruited both. Troy by player 2: 1.75 -> 2.00.
- Split: player 2's pad through the map's second sheet and back.
Test artefact: the command `go` between levels throws away what was won in the level; leave by the sewer instead.
Not tested: a real pad, recruiting by the pad button (a command was used).

Installed in the owner's version at 12:24 with their yes, backup local/ff/backup/before_guide_1224. Not yet played by the owner.

### 2026-12-20, 12:35-12:50: one look chosen at the start and kept in every level (research only, nothing built, game not started)

Owner's wish: choose a skin at the beginning and keep it in all maps.

Observed (level files, read offline; script `local/ff/tools/bodies.js`):
- The mesh number of a character is the byte offset of its body in the level's `.PRM` file (checked against the logged numbers of C01A, C02A, C03A, C03B, C05A, C08A, C09A).
- Bodies compared by a hash of the first 6000 bytes of their data: 80 different ones in the 26 levels, none in all of them. The most common is winter Chris (11 levels); anyone else is in 10 at most. Isabella is in 6 (C02A, C02B and four bases).
- The saved look is a label numbered per level, so the same label can be another person: REBEL 3 is ae5c12dd in C08A and 6b0aae55 in C08E.

Derived: switching between the bodies of the loaded level cannot give one look everywhere. It needs the chosen body (and its textures) added to the levels that lack it.
Unknown: the whole body format (offsets inside it, shared data it points to), how it names its textures in `.TEX`, whether the game accepts a bigger `.PRM`/`.TEX`. Summer and winter versions of a character are different bodies.

### 2026-12-20, 13:00: installer for the split screen build, plan only (nothing built)

Owner's wish: one .exe that installs the split screen as it is now. The skin idea above is put off by the owner.

Read in our code and launch script:
- The mod is one file, `eax.dll`; the game's own becomes `eax_orig.dll`. It stops inside `\steamapps\` and with any exe but the tested one (hash).
- Saves go to `<game dir>\userdata`. The game is started with `@"<ini>" -SKIP_LAUNCHER`; today `ffrun.ps1` does it, with paths of this PC.
- Test leftovers a player must not get: command file `ffcmd.txt`, full memory dumps (260-380 MB each), F9 / select+start marks, `EnableConsole 1`.
Plan: a small setup program that makes its own copy of the player's Steam game and puts the mod there; shortcut, update, repair, uninstall that keeps saves. No game file inside the .exe.
Unknown: other PCs, other store versions, what the antivirus says about an unsigned .exe, starting with Steam closed.

### 2026-12-20, 13:00-13:30: players' build and setup program 0.1.0 (the game has NOT been run with them yet)

Owner's decisions: meant to be published; the setup offers both ways, into the Steam game or a separate copy that can be added to Steam.

Built:
- `FF_RELEASE` in the mod's sources: no command file, test mode, marks or full memory dumps; small log `splitscreen.log` (8 MB at most, the one before is kept); works inside `steamapps`; with an unknown exe the mod stays off and the plain game runs.
  `Launcher.exe` holds the string `freedom.ini` and starts `Freedom.exe -SKIP_LAUNCHER` (read from its strings), so the mod copies the launcher's `Freedom.ini` into its own folder when it is newer. `FF_TESTHOOK` keeps the test commands.
- `FreedomFighters-SplitScreen-Setup.exe` (C#, .NET Framework 4, 340 KB, no game files): finds the game in any Steam library, checks exe and `eax.dll` by hash, install / update / repair / uninstall, keeps or deletes saves, adds and removes a non-Steam entry in `shortcuts.vdf` (only with Steam closed). English and Spanish.

Tests on fake Steam folders (`local/ff/tools/ffsetuptest.sh`, 8 s): 24 checks, 0 failed. Window looked at in both languages at 125 %.
Not tested: the game with this build, the launcher with the mod, the buttons of the window, the desktop shortcut, whether Steam accepts the library entry, the administrator restart, antivirus, another PC, Linux / Steam Deck.

### 2026-12-20, 12:58-13:06: setup program and players' build run with the real game (test folders, owner said yes)

Added: the mod also takes `Keyboard.cfg` (the player's keys) from the normal folder, like `Freedom.ini`.
Tests, all in folders made by the setup program:
- Players' build, both ways (a `steamapps\common` folder and a separate copy): `Launcher.exe` -> PLAY -> game up, full screen at the launcher's resolution, mod on, settings taken. Normal settings and saves unchanged (compared file by file).
- Same sources with the test commands, separate copy: C03A -> C03B with two heroes; SPLIT SCREEN -> NEW -> C01A, saved; after closing the game, LOAD shows that save and C01A starts with two heroes. 0 exceptions.
- The window's real buttons: install, uninstall keeping saves, close.
Lesson: a window test must not start on the real game folder. The first version of the button script failed before it typed the test folder, with the real one in the box; nothing was pressed. It now gets an empty Steam root and stops at the first surprise.
Not tested: the real Steam Play button, the desktop shortcut, the library entry inside Steam, the administrator restart, Steam closed, another PC, a real pad with this build.

### 2026-12-23: C01A stairs blow up only when both players are down (work copy, NOT tested, NOT delivered)

Owner's report: in the first map, when player 1 passes an exploding trash can, player 2 cannot get through any more; the owner wants it to happen only once both players have come down.

Observed (owner's log of 2026-12-19 19:55, `session_1219_200158.log`, and the C01A level file):
- Player 1 came down from y 2073 to the street (y 18) at about 1064 18 -1219; his health fell 1500 -> 288 there. Player 2 was still up at y 2070; later he dropped into the burning hole at 817 18 -1195 (the 3 s rescue took him out).
- Player 2 later walked into the areas `BlowUpStairs` and `DownStairs` (log of the area hook). `BlowUpStairs` is a `CCheckInside`; as all of them it watches player 1 only. Name of the area as the trigger: derived from its name and from where it is, not proven.
- `CCheckInside` (`0x004afc30` -> `0x004af500`): Enter is sent when the watched hero is inside and `+0x5e` is 0, then `+0x5e` = 1. Not calling it leaves the area "nobody inside".
- Not the same thing: `C01A_Jones.sdl` (UseHealth state) activates `rExplossion1` and the tank after player 1 has used the health pack.

Built in mod/next: in C01A, while `BlowUpStairs` has not fired, it is not looked at as long as a living player who still plays (not a spectator) stands higher than y 60. Then it fires the first time someone is inside (player 1, or player 2 through the area hook). Log lines `C01A: the stairs wait, still up: ...` and `C01A: both players are down, the stairs may blow up`. The hole rescue stays.
Unknown: whether the street near the stairs is everywhere below y 60; what happens if both come down and neither walks into the area again (the explosion would not come; whether the level needs it is unknown).
Test (2026-12-23, owner said «prueba», scripted, test copy, mod/next): player 2 put upstairs (-995 2070 -405), player 1 at 1064 18 -1219: log "the stairs wait, still up: player 2", 7 s with no explosion, P1 health stays 1500 (picture: dumpsters intact). Player 2 put at 1000 18 -1300: "both players are down", P2 walked into 'BlowUpStairs', dumpster fire, P1 health 1500 -> 300 (as 288 in the owner's game of 12-19). 0 exceptions.
Not tested: walking down the real stairs with a pad, player 1 waiting outside the area, player 2 dead or spectator. NOT delivered yet.
Installed in the owner's version (mod/coop1) on 2026-12-23 13:46 with their yes, backup local/ff/backup/before_stairs_1346. Only rules_part.c changed. Not in the players' setup build yet. Not yet played by the owner.

### 2026-12-23, 14:00-14:50: machine gun keeps the binoculars' zoom (owner's option; work copy, NOT delivered)

Owner's wish: a trick seen in the final fortress (C08E): after using the binoculars, the mounted machine gun sometimes kept their zoom. Wanted as an option to switch on; only if the player zoomed before (otherwise normal view); fixed while on the gun.

Observed (scripted runs, test copy, owner said «prueba»):
- A player's camera (hero `+0x84e`, a plain `ZCAMERA`, vtable `0x0067d748`) holds the zoom at `+0x5c`: 1.414 normal, 0.175 with the binoculars (left trigger held), eased back in about 0.35 s.
- Hero `+0x479` is his machine gun movement (`ZFFHeroMovementMachinegun`, vtable `0x006b7820`); `+0x455` is the movement in use, the same pointer while on the gun. X (use) gets on, A gets off.
- Without the mod the zoom goes back to 1.414 when getting on the gun (the trick was not reproduced; why it sometimes stays is unknown).
- The zoom is eased each frame by the camera's controller with the engine spring `0x00662330` (called at `0x005cb961`: spring at controller `+0x56b`, value camera `+0x5c`, target controller `+0x46d`). Found with a hardware write watch (test command `wbp <p>`); the spring step itself is `0x006623a0`. Hooks on ZCAMERA's SetFov (`+0x224`, `0x00446d80`) and projection (`+0x26c`, `0x00446790`) were never called for this camera; removed.
- C08E has 4 mounted guns (`MachineGunPKMSN2`); C09A has none. One stands at 2996 599 -21383.

Built in mod/next:
- "MACHINE GUN ZOOM: ON/OFF" as the 4th line of SPLIT SCREEN OPTIONS (the QuickLoad button, shown on the page), saved as `mgzoom=` in `coop_options.txt`, OFF by default.
- With it ON: the strongest zoom a player reached with the thing in his hand since taking it (binoculars, sniper rifle) is kept as the spring's target while he is on the gun; getting off lets the game ease back.

Tests (player 2, scripted pad, god cheat):
- ON, binoculars zoomed, X: "keeps 0.175 on the gun", `+0x5c` 0.175 for 5.7 s on the gun, back to 1.414 smoothly after A.
- OFF (control): eased back to 1.414 on the gun, as the original.
- ON without zooming before: 1.414 on the gun.
- Page: pause menu -> SPLIT SCREEN OPTIONS -> 4th line toggles OFF/ON, file updated, BACK puts the menu back. 0 exceptions in 13 runs.
Seen in the pictures: at 0.175 the gun itself fills most of player 2's view, also aiming up.
Also seen: getting off this gun (after `at` put player 2 there) sent player 2 under the map every time; the runaway guard took him to player 1. Cause unknown; maybe the spot of the test command.
Test-tool mistake: `hold 2 Binoculars` hit a game assert (0x004ce89b) and hung the test game; `nx` is used instead.
Not tested: player 1 (keyboard/mouse), the sniper rifle, a real pad, the start menu (the option is only on the pause page).
Installed in the owner's version (mod/coop1) on 2026-12-23 14:52 with their yes (rules_part.c, options_part.c), backup local/ff/backup/before_mgzoom_1452. Their coop_options.txt has no mgzoom line yet: the option starts OFF. Not in the players' setup build. Not yet played by the owner.

### 2026-12-23 15:42, crash in C04D (power plant; level read from the dump), owner's play, 14:52 build

Observed (dump `ff_1223_154223_1.dmp`; the session log was overwritten by the 15:46 relaunch, so the moment before is unknown):
- ACCESS_VIOLATION reading 0xc at 0x0065c064 (view "begin camera", slot +0x44, through our map hook hBeginCam), argument camera = 0.
- Caller 0x0065c3e0 walks the view's sorted draw list (count `+0x20`, entries of 8 bytes from `+0x28`, cursor `+0x24`): entry = key, piece; camera = piece `+0x14` -> `+0x20`.
- Of 227 entries, 226 had camera 13e2a010; the crashing one's `+0x14` block held floats (1.0, ...) and camera 0: reused memory.
Derived: same family as the C04C particle crash (a render piece recycled while a view still draws it). The hook only passed the call on; the original crashes the same way.
Fix in mod/next, built 15:50, NOT run in the game: before 0x0065c3e0 (call at 0x00615c16) entries whose piece, block, camera or camera +0xc +0xc +0x6c cannot be read are taken out, logged as "render: draw entry ... taken out". Checked against the dump offline: it takes out exactly the crashing entry and keeps the other 226.
Unknown: why the piece was recycled early; whether skipping it leaves a visible glitch for one frame.
Test 15:51-15:55, work copy, owner said yes:
- First run (C04RB): the guard took out entries with key 08068009 (3 in the first 2 s). Read in the loop: keys whose low 4 bits are 9 are stop marks (0x0065c42b ends the pass there), not pieces. Fixed: such keys are kept.
- Second run (C04D, 0x0065c3e0 guard with marks kept): "render guard: 5 of 5 patches on"; 40 s at speed 2, then both players moved to three places (-8000/-6000/-4000 across the level), about 1.5 min in all. 0 entries taken out, 0 exceptions, pictures normal (both halves drawn). The crash itself was not reproduced, so this shows only that the guard does no harm.
- Side note: player 2 put at -4000 -1000 14000 fell 5032 below the map, the runaway guard brought him to player 1 (a bad spot chosen by the test, not a bug seen in play).
Installed in the owner's version (mod/coop1) on 2026-12-23 15:56 with their yes (rules_part.c only), backup local/ff/backup/before_drawlist_1556. Built OK.

### 2026-12-23, C01A tutorial: medkit and molotov lessons wait for player 1 (owner's report)

Owner: if player 2 takes the first medkit, the lesson cannot go on; the same with the molotov later. Wish: unblock it, or count player 2 too.
Read in the code and scripts (not watched live):
- `ZFFCareTaker_C01A` (CareTaker_C01A.cpp, vtable 0x006b2864, ctor 0x005b9880, tick 0x005b9f20 at slot +0x3c, messages 0x005b9d50). Act number at `+0x5c`.
  Act 5: when the hero at `+0x58` (player 1) holds item type 0x10 (0x00591b20), it sends `SelectedItem` (id `+0x76`) to `+0x50` (Jones) once (flag `+0x61`).
  Act 9: type 0x0c (molotov), to `+0x4c` (Bagzton), flag `+0x60`. Act 10: `OpeningSewer` when player 1's vt+0x5d0 is 0x10 (not changed).
- `C01A_Jones.sdl` UseHealth (0x4572): waits while `rHealthPack` is active and not owned by player 1, then for `v_3c0` (set by SelectedItem), then while player 1 owns the pack.
  If player 2 took it: the first wait ends (pack inactive), the second never does (no SelectedItem), so the lesson stops.
- `C01A_Bagzton.sdl` MolotovTraining: same pattern with `rMolotov` and `v_2b0`; the molotov door opens after SelectedItem.
Fix in mod/next, built, NOT run: after the caretaker's tick, if player 2 (alive) holds the item of act 5 or 9, the same SelectedItem is sent once ("tutorial: player 2 holds the ...").
Derived: then Jones's last wait ends at once (pack owned by player 2), so the lesson goes on with player 2's medkit; player 1 stays hurt (act 5 takes 20 hp from player 1).

### 2026-12-23 16:10-16:25, RAM in full screen vs window (owner: full screen uses more RAM), test copy, owner said yes

Measured (test/cfg/Freedom.ini changed per run and restored; work-copy DLL; numbers from Get-Process 30 s after start, at the main menu):
- Window 1280x720: private 116 MB, working set 151 MB. Window 1920x1080: 116 / 151. Full screen 1280x720: 115 / 150. Full screen 1920x1080: 115 / 150.
- In C01A only the window 1280x720 run reached the level (164 MB private, 195 MB working set): the level helper clicks menus by picture and the `go` command does nothing from the main menu, so other modes inside a level are NOT measured.
Unknown: what the owner's number is (which tool, which column), and the difference inside a level.

### 2026-12-23 16:30, start menu without the friendly fire row; flag textures found (owner's wishes)

Owner's wishes: (1) the friendly fire switch only in the pause menu, not on the start menu's split screen page; (2) choose in the setup another flag instead of the US one: Colombia, Argentina, Spain, Mexico, Peru;
(3) the setup asks the language, and the mod's language can be changed on the start menu. Earlier: (4) full screen uses more RAM (see above).
(1) Built in mod/next, NOT run: row 2 (`OptionsDemo/.../KeyboardSetup`) is hidden and skipped; CONTINUE moves up; the row's own skip bit is put back when the page closes.
(2) Texture files read offline with the new `local/ff/tools/tex.js` (list, png, sheet):
- `.TEX` entry: u32 size, format twice (`ABGR`, `1TXD` = DXT1, `3TXD` = DXT3), u32 id, u16 w, u16 h, u32 mips, 12 bytes, name ending in 0, then per mip u32 size + pixels. The `.TEX` sits deflated in each level `.ZIP`.
- The US flag picture is `FF_C06A_Flag_01a` (DXT1 128x256, 9 mips) in the rebel bases C02RB, C03RB, C04RB, C05RB. `FF_C05a_Flag_01a`, `FF_MGI_Flag_02a`, `FF_Mfa_Flag_02a` are Soviet flags.
- `FF_Mfa_Flag_03a_0000..0002` (DXT3 128x256, in most missions) decode as pale cloth with stripes: maybe the raised flag, maybe tinted; NOT known what it shows in the game.
Unknown: which texture the flag raised at the end of a mission uses; how the game loads a texture (where a runtime swap would go).
Test 16:40-16:55, work copy, owner said yes:
- Start menu, split screen page: shows PLAYER 1, PLAYER 2, CONTINUE, BACK; no friendly fire row. Down/down/down then up/up lands on PLAYER 2 (so CONTINUE and BACK are reached and the hidden row is skipped). After leaving, the game's own OPTIONS page shows KEYBOARD MOUSE SOUND GRAPHIC AUTOSAVE.
- C04D flag pole: `Flag_Vertical_01_01` (group, world 7043 1750 17276) holds `MO_Flag_01_00`, a ZCloth at 7043 2450 17276. Both players were put there (`atobj`); the pole is seen, the cloth was not seen from that angle. Its texture: still unknown. Player 2 died twice from the `at` placement (fell), not from play.
Installed in the owner's version (mod/coop1) on 2026-12-23 16:36 with their yes: start_part.c only (no friendly fire row on the start page). The C01A tutorial hook stays in mod/next only (owner: not tested for now). Backup local/ff/backup/before_startmenu_1636. Built OK.
Owner (16:40): saw the difference in Task Manager (the Memory column there is the private working set); numbers not given yet.

### 2026-12-23 16:45-17:00, RAM / CPU / GPU by display mode, in a level (owner said yes), owner's build (coop1)

Tool: `local/ff/tools/ffperf.ps1` (blind menu path checked by log lines, so it works at any resolution; WMI perf classes because Get-Counter paths are translated on Spanish Windows; Freedom.ini restored after each run).
Same place each time: test profile save, C03RB, split screen with 2 players, standing still, 30 s.
| Mode | RAM (Task Manager, private working set) | CPU (% of all logical cores) | GPU 3D | GPU memory dedicated / shared |
| Window 1280x720 | 116 MB | 0.7 % | 2.8 % | 48 / 32 MB |
| Window 1920x1080 | 117 MB | 0.8 % | 2.0 % | 63 / 33 MB |
| Full screen 1920x1080 | 115 MB | 6.3 % | 1.0 % | 69 / 32 MB |
| Full screen 1280x720 | 117 MB | 6.4 % | 0.9 % | 48 / 33 MB |
Observed: RAM does not change with the mode; full screen uses about 8 times the CPU of the window at either resolution; 1920x1080 uses about 15-20 MB more GPU memory.
Unknown: why full screen costs CPU (a guess: in full screen the game's frame wait spins instead of sleeping); whether the owner's RAM difference comes from another place or longer play.

C04D crash log found after all: `local/ff/test/log_before_jugar_154642.log` (ffrun keeps the old log when the game starts again). Observed before the 15:42:23 crash:
the game ran at speed 2.00 (fast motion, as in the C04C crash of 2026-12-19); "render: bad packet 13e7fca0 (transform) skipped" every frame from at least 15:42:09 with
"early recycles 9566/2/213"; 13e7fca0 is the same piece that crashed 14 s later in the view's draw list. Derived: the guard on particle packets (0x00618670) already skipped this piece, but the view list also draws it; the new guard (15:56) covers that path.
Guess: the early recycling (path 0, 0x0063ef81) is what fast motion makes much more frequent.
Owner (17:05): the full screen CPU cost comes from the game itself, not the mod. Closed.

### 2026-12-23 17:00, flag replacement built (mod/next, NOT run)

Read in the code: every texture passes `0x006130c0` (renderwinteld3dtex.cpp; thiscall source, out; called at 0x00612f04 and 0x0061309b). Source vtable: +4 name, +8 format ('DXT1' = 0x44585431),
+0x34 mip count, +0x38(i) mip = {size, w, h, -, pixels}; DXT textures are then copied as they are into a D3D texture (0x00612900).
Built: both calls go to hTexRead; for `FF_C06A_Flag_01a` in DXT1 the pixels of each mip are replaced by ours when size and dimensions match; every texture whose name holds "Flag" is logged
(to find the raised flag's texture). Choice: `flag=co|ar|es|mx|pe|us` in coop_options.txt (kept by opt_save), test command `flag xx` (next level).
Pictures: `local/ff/tools/flags.js` draws Colombia, Argentina, Spain (civil, no arms), Mexico (emblem simplified), Peru (civil), plus a "test" pattern of four colours to learn how
the flag is laid on the texture; shaded with the blurred brightness of the game's own US flag; DXT1 with 9 mips -> mod/next/flags_data.h (21864 bytes each).
Unknown: the mapping (rotation/flip) until the test pattern is seen in a base.
Test 17:05-17:20 (owner said yes), C03RB, work copy, test options file changed and restored:
- CORRECTION: the `.TEX` header has the HEIGHT first, then the width. `FF_C06A_Flag_01a` is 256 wide x 128 high (mips 256x128 ... 1x1, logged by the game's own source object). tex.js and flags.js fixed.
- First run drew only 1 of 9 mips (sizes swapped), so the flag stayed American. After the fix: "drawn on FF_C06A_Flag_01a (9 of 9 mips)".
- Test pattern: red top left, green top right, blue bottom left, yellow bottom right on the wall: the texture is laid straight (no turn, no flip).
- Each flag (co, ar, es, mx, pe) loaded in turn: all five seen on the wall in pictures, folds and dirt kept. Mexico's emblem is only a brown disc.
- In C03RB only FF_C06A_Flag_01a has "Flag" in its name. The raised flag of the missions: still unknown (needs a mission run).

### 2026-12-23 17:20-17:50, raised flag found; full screen CPU cause found and fixed (work copy, owner said yes)

Raised flag: in C04D the only "Flag" textures loaded are `FF_C06A_Flag_01a` and `FF_Mfa_Flag_03a_0000..0002` (DXT3 256x128, 1 mip). Decoded with the right size: 0000 = pale cloth, 0001 = the US flag, 0002 = the Soviet flag.
Built: 0001 gets the chosen flag too (only the colour half of each 16-byte DXT3 block; the game's alpha stays), shaded with 0001's own brightness. Log in C04D with flag=co: "drawn on FF_Mfa_Flag_03a_0001". NOT seen raised in the game.

CPU in full screen (owner: comes from the game itself; wants it lower). New test command `prof <s>` (samples the main thread's code address every ms, logs modules, hot 64-byte pieces and frames a second).
- Full screen 1920x1080, game's own build of the wait: 93 % of samples in Freedom.Exe, hot spots 0x004248c0, 0x00421e40/0x00421e80, called from 0x00423922. Window: 90 % in ntdll (waiting).
- Read: the end of 0x00421d20 (sysinterfacewintel.cpp) loops on the timer until 0.016 s (double at 0x006785f0) have passed since the frame began. In a window Present already waits; in full screen the loop spins one core.
- Fix: the loop's call at 0x00421e70 (0x00633c60, int64 ticks in ecx:edx -> double) goes through a stub that first calls Sleep(1) while more than 2.5 ms are left (timeBeginPeriod(1) set once, logged). Test command `spin 0|1`.
- A/B in one full screen run (ffperf -Then 'spin 0'): with the fix CPU 0.8 % of all cores, 61.6 frames a second, 82 % of samples in ntdll; without it 6.2 %, 61.7 frames a second, 91 % in Freedom.Exe. Window 1920x1080 with the fix: 0.7 %, 59.8 frames a second.
- LIMIT: in these full screen runs the game was NOT in front (another window was in front, so the game stayed minimised); whether frames a second hold while it draws in front is not measured.

### 2026-12-23 18:00-18:30, installed flag + CPU; setup 0.2.0 with flag, language and a new look; mod texts in Spanish (work copy)

- Owner: "si, no guardes copia": mod/next copied to mod/coop1 (all parts + flags_data.h) WITHOUT backup, built. The untested C01A tutorial hook is now behind `#ifdef FF_TUTORIAL` (off in every build).
- Mod texts: `L(en, es)` and `g_lang` (default 1 = Spanish); `lang=es|en` in coop_options.txt. Translated: HUD revive/spectator lines, pause SPLIT SCREEN OPTIONS page, start menu SPLIT SCREEN page and its entry ("2 JUGADORES"), device names. Accents as Latin-1 octal escapes (\301 Á, \315 Í, \321 Ñ, \323 Ó); NOT checked that the game's font has them.
- Start menu page: row 2 (was friendly fire, hidden) is now "IDIOMA: ESPAÑOL / LANGUAGE: ENGLISH", pressing it switches. Not tested in game. NOT in coop1 yet.
- Setup 0.2.0 (local/ff/setup): language box (switches every text at once, starts with the Windows language), flag box with a small drawn preview, writes `flag=` and `lang=` into coop_options.txt after install (other lines kept; checked by loading the exe and calling Core.WriteOptions on a scratch folder). CLI: /flag, /lang.
  Look like the game's launcher, all drawn in code (no game art): red/orange paint band, white title with black edge in Impact, white bars with a round black sign and Impact text. Pictures of the window in both languages checked. Not published.

### 2026-12-23 18:30-19:10, tests (owner: "si y prueba el botiquin y molotov")

Language (test copy, start menu, 1280x720):
- The game's font reads UTF-8: Latin-1 bytes broke the text ("RAT" then nothing, "ESPA L"); with UTF-8 (\303\221 etc.) "TECLADO Y RATÓN", "IDIOMA: ESPAÑOL" show right.
- Row 2 switches ES -> EN -> ES; every row and the page header follow ("SPLIT SCREEN" / "2 JUGADORES"); the choice is saved (lang=en written). Test options file put back afterwards.
- In C01A with player 2 down: "REANIMAR COMPAÑERO: 28" on player 1's half.
Tutorial (test build with the hook on):
- New test command `tutact <n>` sends the caretaker "Completed tutorial Act n-1" (handler 0x005b9d50, message id +0x72); acts went 0..5. Act log line added in the hook.
- Player 2 (who starts with 6 FirstAid_Large from the mod) switched items with `nx 2`; on the medkit the log said "tutorial: player 2 holds the medkit, the lesson goes on" (message sent once).
- NOT shown: that Jones then goes on. Forcing the act number does not move the lesson's own scripts: the hint still said "Use [W], [A], [S] and [D] to move" and the act stayed 5. A faithful test needs the lessons 0-4 played (bot not built). Molotov (act 9) not reached.
- The hook is off again (#ifdef FF_TUTORIAL) in every build.
Rebuilt: mod/next, players' build (mod/release) and setup 0.2.0 with these texts.
Installed in coop1 19:15 (owner: si), no backup; setup rebuilt after the owner closed it.

### 2026-12-23, owner's other (non-Steam) install: the mod does not fit it

Owner asked to check a second, non-Steam copy (a 2003 CD install). Read only; nothing written there.
- Freedom.Exe SHA-256 `26ae60bf5c1465f59bf39edf5ac9a9eb6d4d3aaf6948d62330123ff6d68daf3b`, 4,871,680 bytes, PE time 2003-08-26, entry 0x64d996, .text 0x2fd652 bytes, no .reloc. Steam exe: PE time 2021-01-28, entry 0x633903, .text 0x2746b8, with .reloc (a later rebuild).
- All 10 code addresses the mod hooks or calls checked (0x00421e70, 0x006130c0, 0x00612f04, 0x0065c3e0, 0x00615c16, 0x005b9f20, 0x00591b20, 0x00633c60, 0x0041e290, 0x0059d330) hold other code in the 2003 exe. The mod (hundreds of fixed addresses) cannot run on it as is.
- eax.dll is the same file as Steam's (e56ee2d6...). The folder also has a d3d8.dll (2016), ffw.dll and ff.ini (a widescreen fix) and SafeDisc files (Secdrv.sys, DrvMgt.dll).
- Setup 0.2.0 CLI `/install steam /game <that folder>`: "STOP: Es otra versión del juego ... No se ha cambiado nada.", exit 1, file count 32 before and after.
- Found: the setup's /log file is written in the system code page, so accents read wrong in it (cosmetic).
- Setup: non-Steam folders now get 'Esta versión del juego no es compatible: el mod solo funciona con la versión de Steam...' (Steam folders keep the verify advice); /log written in UTF-8. Checked on the other copy: exit 1, 32 files before and after.

2026-12-23: setup tests (ffsetuptest.sh, fake Steam folders) with setup 0.2.0: 24 checks, 0 failed (game 13, copy 11). The script now exports MSYS2_ARG_CONV_EXCL (without it Git Bash turned /install into a path and every check failed). Flag/lang lines are not covered by these checks.

### 2026-12-23 ~19:00, ready to publish (owner: "si", may upload to GitHub; guide in Spanish and English; owner tests the tutorial)

- Flags no longer ship any game data: `flags_data.h` removed. The mod draws the flags from their plain colours and shades them with the brightness of the
  player's own texture (DXT1 / DXT3-colour decode, blur, DXT1 encode, 9 mips) in `hTexRead`. Test copy: C03RB Colombia on the wall with folds (picture);
  C04D log "drawn on FF_C06A_Flag_01a (9 of 9 mips)" and "drawn on FF_Mfa_Flag_03a_0001"; 0 exceptions. Setup shrank 594 KB -> 368 KB.
- Owner's build (coop1): new flag code + the C01A tutorial hook ON (`/DFF_TUTORIAL` in coop1/build.bat only) for the owner to test. Players' build: off.
- Options line in the log now shows language and flag.
- Setup as a player (CLI, test copy as source, scratch target, no system changes): copy install with /flag pe /lang es -> options flag=pe, lang=es;
  update with /flag mx /lang en -> flag=mx, lang=en; game started from the copy: "options: language en, flag mx", split screen entry added; uninstall
  removed the copy and kept the saves the game had made. Setup tests on fake Steam folders: 24 of 24.
- Public repo prepared in `local/ff/publish/freedom-fighters-splitscreen` (source, setup, build.bat with vswhere, MIT, README, docs/GUIA.md, docs/GUIDE.md),
  scanned for user names and local paths (none), committed locally. build.bat run: BUILD OK. Not pushed: no `gh` on this PC and no repo yet.

### 2026-12-23, published
- Public repo: https://github.com/lumirgahe-wm/freedom-fighters-splitscreen (commit 1885d8a, MIT).
- Release v0.2.0 with the setup; GitHub reports SHA-256 d81deca28f4f22389e66b5776d2528b17237010f272b95895935ac0d1c45c744, 368128 bytes (matches the local build).

### 2026-12-23 20:55-21:30, C01A: player 1's pad menu button, stairs blast for player 2 (owner's report; test copy, owner said yes; mod/next, NOT delivered)
- Owner's log (20:41 session): player 1 on the USB pad, player 2 on the keyboard. In C01A five "pad of player 1: menu key" while player 2 was a spectator, no menu opened.
- Reproduced (owner's build, scripted): `ctl 2 1 2`, Start of player 1 opens and closes the pause menu while player 2 lives; after `lim 3` + `kill 2` (player 2 out) two Start presses open nothing.
- Fix: with player 2 on the keyboard, player 1's control map gets the keyboard actions for 400 ms after his pad's menu button sends Esc (player 2's map loses them for that time). Same test with the fix: menu opens and closes with player 2 alive and with player 2 out.
- Stairs blast: no blast query (`blastdbg`, new test command) when 'BlowUpStairs' fires. A hardware write watch on player 1's health (`wbp -1`, new) caught the writer: ZFFCareTaker_C01A at 0x005b9ea1 calls 0x0058b9c0 (health change) on player 1 only, health x [0x006b29f8]; 1500 -> 300.
- Fix: that call (0x005b9eda) goes through `hStairsHurt`, which then gives player 2 (alive, not a spectator) the same share of his own health. The same call on player 2 gave only 1500 -> 900 (the game doubles it for player 1), so the amount is worked out from player 1's loss. Test: both 1500 -> 300.
Installed in coop1 21:12 (owner: si), no backup: pad menu fix + C01A stairs blast for player 2.

### 2026-12-23 21:15, release v0.2.1 (owner: "si subela")
- Public repo commit 42fd848; release v0.2.1 (latest), setup built from the public repo, SHA-256 491382c486eb6800897ee44720c450651e31a14f1beff88c141e2bf4a91045fb, 369152 bytes (GitHub digest matches).
- Setup tests on fake Steam folders, run against that exact setup: game 13 checks, copy 11 checks, 0 failed.
- Contains the pad menu fix and the C01A stairs blast for player 2; the tutorial fix stays off (owner build only).
