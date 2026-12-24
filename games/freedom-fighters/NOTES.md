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
