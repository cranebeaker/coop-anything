# GORN 2: working notes

## Identity (observed 2026-12-09)

- Store: Steam, app 3391450, build id 26327679
- Exe: `GORN2.exe` SHA-256 `BE04E30A16E46FB0E97A8231202C5D9A011E73D9143BAA315C992EE9E7D8A8AF`
- `GameAssembly.dll` SHA-256 `22872DA39CEBC313B8E128D338E8C0B75A26ECBCCA5B49EE02E45E2AACDBE86E`
- Engine: Unity 6000.3.23 (UnityPlayer.dll file version 6000.3.23.643820), IL2CPP, global-metadata v39
- Developer: Cortopia Studios with Free Lives; publisher Devolver Digital
- OS: Windows 10 x64 (VMware Workstation guest, VMware SVGA 3D, D3D feature level 11_0 only)
- XR: `boot.config` pre-inits `XRSDKOpenVR`; subsystems for OpenXR 1.16.1 and OpenVR; plugins `openvr_api.dll`, `OVRPlugin.dll`, `XRSimulationSubsystem.dll`
- Other native plugins: FMOD Studio, Resonance Audio, Burst, `steam_api64.dll`
- Official multiplayer: none ("Single-player" only on the Steam page)

## Existing co-op work

- None found in the hub directory or by web search (2026-12-09).
- Official mod support since 10 July 2025: Unity mod kit with Addressables, mods on mod.io. Content only
  (weapons, enemies, levels), no scripting found. https://github.com/CortopiaStudios/GORN2-Mod-Kit

## Sources

- https://store.steampowered.com/app/3391450/GORN_2/
- https://news.cision.com/beyond-frames/r/cortopia-studios-announces-mod-update-for-gorn-2-launching-july-10,c4204426
- https://www.uploadvr.com/gorn-2-review/
- https://steamdb.info/patchnotes/19178592/

## Log

- 2026-12-09: identified build, copied install to a test folder.
- 2026-12-09 run 1 (observed): test copy + `steam_appid.txt`, `-force-d3d11`, no SteamVR installed.
  Starts on D3D11 feature level 11_0 in the VM (VMware SVGA 3D), PhysX 4.1.2, game log says
  "Build version: v1.11.0 #146". Steam entitlement check succeeds from the copy. mod.io SDK loads.
  OpenVR fails with `VRInitError_Init_PathRegistryNotFound` (no runtime); process stays alive (~625 MB),
  no crash in 45 s. Namespaces seen in log: `Cortopia.Scripts.Core.App`, `Cortopia.Scripts.Platform.*`,
  `Valve.VR.SteamVR` (SteamVR Unity plugin).

- 2026-12-09 run 2-3 (observed): SteamVR null driver (`driver_null.enable`, `steamvr.forcedDriver=null`,
  `requireHmd=false` in `Steam\config\steamvr.vrsettings`). Game connects ("Connected to null : Null Model
  Number"), compositor gets 475 frames with 0 dropped, then vrmonitor logs "Launching room setup, because
  calibration state was 201" and the game gets shut down after ~7 s. A hand-written `chaperone_info.vrchap` with
  `universeID "0"` did not help (wrong universe; real id unknown). Room Setup GUI ("small room") stalls at the
  tracking step with the null HMD.
- 2026-12-09 run 4 (observed): killed vrmonitor/vrwebhelper/room setup, started the game; SteamVR restarted
  vrmonitor, but no room setup was launched and the game ran 90+ s and reached `SceneLoadManager: OnGameStart`
  and `Managers: Slicer Awake end`. Desktop window stays black (no mirror view). Why room setup did not fire this
  time: unknown (maybe "first time" universe change is only once per SteamVR session).
- 2026-12-09 run 5 (observed): MelonLoader v0.7.3 x64 zip (SHA-256 `5b2b2f3d…a99dda416`, matches the GitHub
  release digest) in the test copy. "Assembly Generation Successful!", "Support Module Loaded: …Il2Cpp.dll",
  0 mods; game still reaches OnGameStart / Slicer Awake. So MelonLoader works on this Unity 6000.3 / metadata v39
  build. Il2CppInterop warning: "Class::Init signatures have been exhausted, using a substitute!".
- Il2CppDumper v6.7.46 (2024) predates metadata v39, not used. Class list taken from MelonLoader's
  generated `Il2CppAssemblies` with a small System.Reflection.Metadata dumper.
- Saves (observed): `SaveManager` writes `%USERPROFILE%\AppData\LocalLow\Cortopia Studios\GORN2\savedata.json`
  (PlayerPrefs / FBPP save utils also exist). No `userdata\<id>\3391450` folder, so Steam Cloud use is unknown,
  probably none. Test runs share this file with a real install on the same Windows user.

- 2026-12-09 (observed): SteamVR room setup fix. With a fresh SteamVR session the game was closed by room
  setup ("calibration state 201"). The null HMD reports `Prop_CurrentUniverseId_Uint64` = 2 (read in game via
  `Valve.VR.OpenVR.System.GetUint64TrackedDeviceProperty`). `chaperone_info.vrchap` with `universeID "2"` →
  vrmonitor logs "Chaperone does not indicate room setup" and the game keeps running.
- Scene keys for `SceneLoadManager.LoadSceneWithTransition(key, color, minTime, flags)` are short addressable names
  (`Hub`, `FleshArenaEndless`, `BloodArenaEndless`, `GutsArenaCustom`, ...), not asset paths (paths give
  `InvalidKeyException`). Endless scenes: Flesh/Blood/Bone/Brain/Guts/OG + `ArenaEndless`.
- Endless mode waits for the VR salute: tree `FleshEndless(Clone)/EndlessBT/Sequence/SaluteSequence`
  waits on `IntegerCounterGlobalVariable` asset `SaluteEvent`; `IncreaseCounter()` on it starts the waves.
- Enemy (Rokibe) layout: `Controller` (movement/animation), `Body` (physics, graphics),
  `AliveAI/EnemyAISpawner/RokibeAI(Clone)` (brain). Brain children `BehaviorStart` and `OverrideTargetFinder`
  are the behaviour trees; `Rokibe Variables/{MoveSpeed,StrafeSpeed,TurnSpeed}` are `ReactiveSourceFloat`
  (`Set(float)`), `AttackTrigger` is a `ReactiveCounter` (`IncreaseCounter()`). `MaxMoveSpeed`=2, `MaxTurnSpeed`=1.
  Player is team 1, enemies team 0 (`TeamMember.Team`). `TeamMember.team.TrySetValue` throws NullReference
  (unbound BoundValue); setting `defaultValue` + `ResetToDefaultValue()` is the fallback.
- VM only (observed): the first Addressables load of the Rokibe prefab in an arena sits at `PercentComplete 0.99`
  for about 3 minutes, then completes. Unknown whether this happens on a real PC.
- Leaving the VR player standing still: wave enemies kill it and the arena reloads itself (the game's own
  "run over" path).
- 2026-12-10 party prototype findings (observed, bridge runs `party1`..`party9`):
  - Turning a possessed Rokibe: write `Rokibe Variables/RequestedTurnSpeed` (about -1..1). Writing `TurnSpeed`
    does nothing (it is an output). `MoveSpeed` (0..`MaxMoveSpeed`=2) moves it forward.
  - Heading: `Rokibe(Clone)/Controller` forward. The `Hips` bone is rotated 90 degrees; the root and `Body`
    transforms do not move at all.
  - Attack: `Rokibe Variables/AttackTrigger.IncreaseCounter()` is exactly what the AI's melee `Attack` node does
    (`IncrementCounterBehavior.eventObject`); the in-attack flag turns true after it. A swing only hurts when the
    gladiator faces the target at about 1.8 m. Bot result: 8 swings, victim health 100 -> 93 -> 0, victim died.
  - Gate deaths: arena gates have `TimedKillZone` triggers; a body entering one gets a
    `TimedKillZone+KillTimer` component that calls `Life.Kill()` (no damage event) about 12 s later. Setting the
    zone's `duration` does not change running timers. Fix: Harmony prefix on `Life.Kill()` skips it for party
    gladiators that carry a KillTimer.
  - Spawn delay: Addressables loads run at `Application.backgroundLoadingPriority = BelowNormal`. After an
    arena load about 220 FX/SFX/armour loads sit at `PercentComplete 0.99` and drain at about 1.5 per second;
    a spawn waits behind them (3 to 11 minutes on the VM). Priority `High` drained 76 open loads in 8 s.
    The mod raises it only while a party gladiator is spawning or waiting for its AI prefab.
  - CoreCLR crashes (0xc0000005 in coreclr.dll) in runs 1-3 stopped after removing calls of
    `BoundValue<int>.TrySetValue(ref)` and `WritableBoundValue<int>.SetValue(ref)` from the per-frame code.
    Not proven to be the cause; runs 4-9 had no crash.
  - Overhead camera: a plain `Camera` with `stereoTargetEye = None`, `targetDisplay 0`, depth 100 renders to
    the desktop window while the VR view keeps going to the HMD.
- 2026-12-10 bot test `tests/party_test.py` run 10 (FleshArenaEndless -> BloodArenaEndless, 3 virtual pads,
  no enemy waves): `SUMMARY 11/12 passed in 206s`. Spawn of 3 gladiators 41 s. FAIL: ffa check: after 43
  swings the attacker died from a damage event of unknown source, and the victim died from a damage-less
  `Life.Kill()` of unknown source (the gate fix only skips it when a KillTimer is present). A by-hand run on the
  same build earlier killed the victim cleanly (8 swings).
  Open (unknown cause): a fresh gladiator sometimes dies 0.6 s after spawn (runs 3, 5, 7, 9; not in 10).
- 2026-12-10 first player build 0.2.0 (F8 hotkey -> arena with `EndlessBT` switched off -> first gamepad gets a
  gladiator; third-person follow camera). Bot test run 11 on this build: `SUMMARY 12/12 passed in 152s`.
  Real PS5 DualSense (USB, VM): Unity sees `DualSenseGamepadHID`; the playtester moved the gladiator with it.
  Gamepad input facts (observed):
  - Unity uses Windows.Gaming.Input here. Default `backgroundBehavior` (ResetAndDisableNonBackgroundDevices)
    disables the pad while the window is unfocused (normal for a VR player); the mod sets `IgnoreFocus`.
  - After the Steam client window had focus, refocusing the game fires `Removed`+`Disconnected` for the
    DualSense and Unity never adds it back (even after a cable replug). Same focus round trip via Notepad: no
    loss. Likely Steam Input grabbing the PlayStation pad (not proven). Workaround: disable Steam Input for the game.
- Crash seen once (observed): CoreCLR access violation (0xc0000005 in coreclr.dll 6.0.36) while I ran several
  reflective inspector calls (`GetComponent(...).As(...)`) right after a spawn. Cause unknown.

## Code map (observed from generated interop assemblies, build 26327679)

- Architecture: reactive components (`Reactive<T>`, `BoundValue<T>`, `ReactiveSource<T>`) + behaviour trees
  (`BehaviorTreeBase`, `BehaviorTree.AI.MoveToTargetBehavior`, `AttackTimeBehavior`, `RotateToTargetBehavior`).
- `Arena.ArenaController`: `GenerateEnemyAsync(MultiSpawner, scale, EnemyEquipmentSet?, EnemyWeaponSet?,
  Transform spawnPosition, token)` returns `Life[]`; `ReserveRandomPosition()`, `spawningPoints`, `EnemiesAlive`,
  `EnemyDied`, static `Instances`.
- `Gameplay.TeamMember.team` (int), `Character.ClosestTargetFinder` (`team`, `canTargetPlayer`,
  `ClosestNonTeammate`, static `PotentialTargets`), `Character.RevengeTargetFinder`.
- `Character.CharacterMovementController`: `targetMoveSpeed`, `targetStrafeSpeed`, `targetTurnSpeed`,
  `clampToNavMesh` (BoundValues): candidate injection point for gamepad movement.
- `Character.GameCharacterController`, `CharacterHealth`, `Gameplay.Life`, `DeathBlameHandler`,
  `JointDriveController`, `HeldObjectHandler`, `WeaponSpawner`.
- Player: `Gameplay.PlayerMovement`, `Character.PlayerCamera`, `Locomotion.PhysicsContinuousMoveProvider`.
- Scenes: `Core.SceneLoadManager` (singleton, `OnGameStart`), `Core.SceneLoader`, `Core.ModLoader` / `ModRegistry`
  (official mod.io content mods).

## Unknowns

- Reliable way to stop SteamVR room setup from closing the game with the null HMD (real universe id).
- How enemies attack (animation vs behaviour tree vs joint drives), so a gamepad can trigger an attack.
- Where the endless mode is selected and how the VR player's death ends a run.

## 2026-12-10 first playtester playtest (playtest PC, Quest 2 via SteamVR, build 0.2.0)
Observed (playtester report + their MelonLoader/Player logs):
- Works: F8 from the Hub -> FleshArenaEndless, waves off; gamepad gladiator spawned in ~0.7 s on the playtest PC
  (the minutes-long spawns were VM-only); it came out with knives; its hits on the VR player counted.
- The DualSense was not seen until DS4Windows exposed it as an Xbox pad (`XInputControllerWindows`).
- The gladiator's broken-looking texture was VM rendering only; fine on the playtest PC.
- Wish: the gamepad player sees only two floating hands of the VR player; show a head/body.
- Saves: the game keeps progress in `%USERPROFILE%\AppData\LocalLow\Cortopia Studios\GORN2\savedata.json`
  (FBPP save utils). Player.log on the playtest PC said "No save file exists". No `userdata/<id>/3391450`
  remote cache exists on the VM's Steam account either. Why the playtester's old progress is missing: unknown.

## 2026-12-10 build 0.3.0: VR body, match end, menu (VM tests)
Observed:
- Gladiator visuals: `Rokibe(Clone)/Body/GraphicsSpawner/RokibeGraphicsRig(Clone)` holds the skinned mesh
  (`Body`, mesh `HumanBlendshape04_OuterTarget`, 70 bones under its own `Reference/Hips`) plus `MirrorSkeleton`
  and `MorphTarget`. Instantiating it under an inactive parent and deleting every component except Transform and
  SkinnedMeshRenderer gives a static, script-free copy whose bones are its own (0 bones pointed outside).
- Material `MAT_Rokibe_01_Sliced`, shader `Cortopia/ase_character_rokibe_slice`, keywords `_ICEDAMAGE_ON,_Slicable`.
  With `_Slicable` on, the copy draws nothing (the gore system feeds it). A material copy with `_Slicable`
  disabled draws the normal gladiator.
- The headset camera's cullingMask is 32767 (layers 0-14); layer 20 is unnamed. Objects on layer 20 show only
  on the extra desktop camera. Bind pose from `sharedMesh.bindposes` gives a standing pose, head bone ~1.7 m.
- VR health: `SceneLoadManager.Instance.playerHealth` (3/3 in endless). Gladiator hits lower it (3->2->1->0).
  Writing it to 0 directly does not kill the player. At 0 the game restarts the same endless arena ~27-35 s later.
- IMGUI (`OnGUI`) draws on the desktop window only; Cyrillic renders with the default font.
- `SendKeys` to the game window does not work while another app holds the foreground; menu tests go through
  the bridge (`party menu up|down|left|right|ok|back|toggle`). Window screenshots: GDI CopyFromScreen of the
  GORN2 window rect; `party snap <png>` renders the party camera to a file (no IMGUI in it).

## 2026-12-11 armory corridor, player markers (build 0.4.0)
Observed:
- The campaign walks Hub -> `<World>Corridor` (Flesh/Blood/Bone/Brain/Guts) -> `<World>Arena0N`. The corridor is the
  armory: `Logic/LevelLogic/WallWeapons` holds ~36 `*WeaponSpawner`s; on a fresh save it is inactive (empty walls),
  with a completed save it is active and the walls are full.
- The corridor's exit `Logic/LevelLogic/TunnelPortal` = `ReactiveStringList` (strings `FleshArena01/02/03/Custom`,
  picked by level index) + `SceneLoader` with `keepHeldObjects = true`. Overwriting the list entries with
  `FleshArenaEndless` right after the scene loads makes `SceneLoader.Load()` open the endless arena
  (`SelectedString` showed the new value). Walking into the trigger was not reproduced in the VM (moving
  `Player(Clone)` by transform did not fire it).
- Playtester's startup timing (playtest PC): MelonLoader start -> BootLoader scene 52-71 s (about 30 s of it is
  Il2CppInterop init after "Loading Mods"), -> Hub 2-3 min. Cpp2IL was "up to date" (no regeneration).
- Save file `%USERPROFILE%\AppData\LocalLow\Cortopia Studios\GORN2\savedata.json` is JSON with
  `StringData/IntData/FloatData/BoolData`; copying it between PCs carries the unlocks.
- TextMesh with the built-in font renders Cyrillic. Layer 1 (TransparentFX) is in the headset mask; leaving it out of
  the party camera's mask gives headset-only objects, layer 20 gives monitor-only ones.

## 2026-12-12 custom-game arenas (build 0.5.0)
Playtester report: 0.4.0 landed on a story arena (boss talking). Wanted: the arenas the Hub's custom-game menu starts,
with their map gimmicks and that menu's settings, no story.
Observed:
- Hub `BiomeSetter/PortalGodDomain/CustomGame_EndlessMode`: tabs Endless / CustomGame / Mod / YourLevels.
  `PortalLogicCustom/PortalTrigger` SceneLoader scene = `<World>ArenaCustom`; `PortalLogicEndless` = `<World>ArenaEndless`.
  Custom page rows: level toggles (OG, Brain, Blood, Bone, Flesh, Guts), Immortality, Telekinesis, player speed / size /
  hand size / punch force / jump sliders, FreeForAll, IncludeCreature, AchillesMode, RokibeExplodeOnDeath,
  enemy amount, enemy starting HP, ...
- `<World>ArenaCustom` roots: Graphics, SetInCustomGameToTrue, GameplayLogic, Logic, Preload..., `CustomGame<World>(Clone)`
  with `CustomGameSettings` (applies the menu values) and `CustomGameBehavior` (waves; starts with a SaluteSequence).
  Disabling `CustomGameBehavior` stops the waves. `OGArenaCustom` exists.
- Spawners there: `SpawnRandomizedRokibeCustomGame/Spawn` (gladiators, amount 1), `SpawnElite`, and on some maps
  `SpawnCreature` first in the list: picking the first spawner gave creatures and a stuck party spawn.
- The corridor portal list already contains `<World>ArenaCustom`. All loads go through
  `SceneLoadManager.LoadSceneWithTransition(object key, ...)`; a Harmony prefix there logs every load and can rewrite
  the key (works for both native and managed callers).
- Bot test run 18 (FleshArenaCustom -> BloodArenaCustom): 11/12, the old flaky ffa check failed (both died).

### 2026-12-13 custom game: map choice and settings (0.5.0 rework)
Observed (VM, a completed save):
- Hub custom portal: `PortalLogicCustom` ReactiveStringList, strings = Guts, Flesh, Bone, Blood, Brain, OG (`<World>ArenaCustom`),
  index bound to IntGlobalVariable `CustomGameSelectedLevel` (saved as `SaveManager: CustomGameSelectedLevel`).
  Picking Bone in the Hub menu -> SelectedString BoneArenaCustom; F8 start -> BoneCorridor -> BoneArenaCustom.
- On Bone the custom wave prefab is nested: `GameplayLogic/CustomGameSpawner/CustomGameBone(Clone)`; the map also has
  `Sequence (BoneElite)/SpawnEnemy` and `DebugSpawner`. Spawner search now: only `Spawn` under a `CustomGame*(Clone)`.
- Settings: `CustomGameSettings/<name>` BoundFloatPassthrough copies `CustomGameSet*` -> `ModifiedSetting*`.
  PlayerScale 1.6 -> `Player(Clone)/XR Origin` scale 1.6, eye 1.74 -> 2.78 m (also in the corridor).
  HandScale 2 -> `.../LeftHandPhysics/ScalePoint` lossy 3.2. MoveSpeed 1 -> PhysicsContinuousMoveProvider.moveSpeed 3,
  2 -> 6 (live).
- VR body now multiplies its scale by the XR Origin scale: at 1.6 head bone 2.62 m, lowest bone -0.03 m.

### 2026-12-13 VR health, hardcore, dying timer
Observed: BoolGlobalVariable `HardcoreEnabled` (game settings). With it on, custom arena gives PlayerHealthMax 2 (normal 3).
The first hit -> hp 1 and `PlayerInDyingMode` true; ScreenEffectAnimator (Player(Clone)/XR Origin/Rotation/Camera Offset/
Main Camera/ScreenEffectAnimator) plays a 15 s state (speed param DyingAnimationSpeed, from PlayerDeathTime via
ReactiveFloatDiv); at its end `PlayerFadedToDead` -> hp 0. Health tree: Player(Clone)/PlayerHealthTree/PlayerHealth(Clone):
EnemyKill repeater restores health, DecreaseDeathTime shortens the next dying time.
Mod: countdown = (1 - normalizedTime) * length / speed of that state; HUD bar + "ШЛЕМ N" plate. Measured: countdown hit 0
at the same poll the hp went to 0.

### 2026-12-13 F8 did not work on the playtest PC
Observed: `Keyboard.current.enabled == false` in the Hub (the game disables the Input System keyboard), so
`wasPressedThisFrame` never fires; bridge-injected menu commands had hidden this. Real key test (keybd_event after
SetForegroundWindow) reproduced it. Fix: read keys with Win32 GetAsyncKeyState (WinKeys.cs); retested with real F8,
arrows and Enter: menu opens, moves, starts the party (GutsCorridor).

### 2026-12-13 player gladiator loadout, teams, salute
Observed (Brain/Bone custom): the gladiator spawn is `SpawnRandomizedRokibeCustomGame` = RandomizeArmorSet
(SetRandomIntValueBehavior -> IntGlobalVariable CustomGameRandomizedArmorIndex, 0..5), RandomizeArmorLocations
(ArmorLocationRandomizer.Randomize()), RandomizeRightWeapon 0..32 / RandomizeLeftWeapon 0..10 (ReactiveSourceInt on the same
object), then Spawn. Calling Spawn alone = always rock + shield, no armour (playtester report). Writing through the
behaviour's WritableBoundValue threw NullReference; setting the ReactiveSourceInt / global variable directly works.
Teams: arena gladiators 0, headset player 1. Global bools `FreeForAll` (from CustomGameSetFreeForAll) and
`CustomIsUnderway` (set after the salute). Enemy size 2: player and arena gladiators both scale 2 (VM).
Playtester log playtest-4: respawns 6.5 s after each death (25 times), no wait on arena kills seen in the log.
- Waves off: disabling `CustomGameBehavior` made Spawn hang after the loadout fix (the weapon lists load the picked
  weapon only while active). Now waves off = keep it active, deactivate `Sequence/SaluteSequence` (VM: salute given,
  CustomIsUnderway stays false, no waves).
- A spawn into a gate where a gladiator still stands kills that gladiator (the old "died 0.6 s after spawn" in bot
  tests: bots stood in the gates). Copying the Spawn node per player did not help and hung spawns; reverted (switch
  `party copies on`). With bots walking out of the gates: 6/6 respawns in ~9 s, no extra deaths (tests/respawn_loop.py).
- Bot test run 21 (Flesh -> Bone custom, free-for-all on): 12/12. Waves on, FFA off, 2 players: both wait for the salute,
  team 0, 0 deaths in 60 s next to 5 arena gladiators.

## 2026-12-14: split screen (GornCoop 0.6.0)

Done (code in the mod repo, `src/Screens.cs`):
- One camera per player screen inside the single game window (`Camera.rect`). Auto layout: 1 full, 2 left/right,
  3 = two left + one tall right, 4 = 2x2. A cell whose player is dead or not yet out shows the whole arena from above.
  Cameras only run in an arena with joined players; elsewhere the game's own monitor mirror of the headset shows.
- Per-player view on Y / triangle: above, behind (sphere-cast wall avoidance), first person (Head bone of the Rokibe,
  near clip 0.08). The stick is relative to the player's own screen camera.
- Name plates face each screen camera via a `Camera.onPreCull` delegate (Il2Cpp `Delegate.Combine`). Works: four
  screens each show the other players' plates facing them.
- F7 menu page "Экраны игроков" (also from F8): layout, "window over all monitors" (Win32: WS_POPUP + SetWindowPos to
  SM_X/Y/CX/CYVIRTUALSCREEN; no Screen.SetResolution, which made Unity re-add the frame size), default view, gamepad
  list. Persisted in MelonPreferences.
- Gamepads join by connection order (`Gamepad.all` sorted by deviceId); during a party a new pad joins by itself;
  a lost pad's slot is reclaimed by the next new pad (lowest slot first).

Observations (VM, one monitor, virtual pads):
- Spanning: window became 1807x824 borderless = the VM's virtual screen. Two real monitors: not tested.
- Cause of "gladiator dies 0.1-1.1 s after spawn": ArenaController picks a gate whose `_spawnPointsLastTimeSpawned`
  is older than `freeRandomSpawnPointDelay` (12 s). The first spawn in an arena takes ~15 s, so its gate counts as
  free while that gladiator still stands there; the next spawn into it kills it (4 joins, only 3 gates used).
  Fix: before each spawn, set the last-spawn time of any gate with a living gladiator within 3.5 m (use the
  Rokibe's `Controller` child: the root stays at the spawn point). Also wait for the previous `SpawnEnemies` UniTask
  to leave Pending, and take only living gladiators. 4 simultaneous joins: 3/3 runs, 0 deaths (before: 2 of 4 runs
  lost slot 0).
- Bot runs: party_test 11/12 (ffa kill check flaky as in runs 19-21, random weapons); respawn_loop 3 slots x 3
  rounds: RESULT ok, back in 8-12 s.

Unknown: GPU cost of 4 extra cameras on the playtest PC; first-person comfort; Parsec pads' connection order.

## 2026-12-15: screens rework (GornCoop 0.7.0), from the playtester's first split-screen session

Playtester log (playtest PC, 0.6.0) observations:
- Two physical gamepads showed as three devices: two "Xbox Controller" (XInput) and one "Wireless Controller"
  (DualShock4GamepadHID). Likely DS4Windows-style virtual Xbox copy of the DS4 with hiding not effective for the
  game (guess, not confirmed with the playtester). With auto-join by connection order all three joined.
- Layout "2" grew to 3 screens because 3 slots joined (0.6.0 grew fixed layouts to the player count).
- After returning to the Hub the players' screens stayed: the "in arena" flag was sticky (`_hadArena` kept true
  forever, because the 2 s spawner rescan window re-armed itself). Fixed: arena = active scene name contains
  "Arena" and a spawner was found once in this scene; reset on scene load. Verified in VM: arena with 2 players ->
  load Hub -> screens off (VM window is black without a headset, as noted on 2026-12-09).
Done:
- 11 fixed layouts the playtester listed (window halves = monitors), no auto. Player gamepads join only up to the layout's
  screen count; choosing fewer screens in a fight makes the extra real-pad players leave.
- F7 page draws the chosen layout at real size over the window with screen number and player.
- Twin gamepads: pairs whose button presses start within 0.12 s of each other 6 edges in a row (3 presses on both)
  are one device; the non-XInput copy is ignored and remembered (`IgnoredPads`, key layout|displayName). Any pad can
  be switched off by hand in F7. Verified only with a synthetic self-test (`party pads2 test`: PASS), no real twins
  in the VM.
- Bot test party_test: 12/12.

## 2026-12-15: controls and moves (work in progress, 0.8.0 not shipped)

Observations (VM, bots, `tests/anim_probe.py`, `tests/move_probe.py`, `tests/moves_test.py`, `tests/spin_safety.py`):
- Rokibe animator (Controller) has triggers AttackFullBody / AttackUpperBody / Jumpattack / SpinAttack / AttackTop and
  int AttackType. Jumpattack and SpinAttack alone did nothing. AttackFullBody + AttackType: 6 = AttackFleshElite
  (spin, ~1200 deg in place), 7 = AttackBloodElite (jump attack: rises 1-6 m, travels up to 11 m), 12 = Stomp (kick).
  With no weapon (Boxing) types 7/12 play AttackPunchLeft instead (left-hand punch exists).
- The AI's AttackTrigger counter is a queue read with a delay: mashing queued several attacks. Fix in `Moves.Busy`:
  no new attack until the asked one has started and finished (or 1.5 s).
- AnimationSpeed variable (Rokibe Variables) speeds walking, running and attacks. TurnSpeed variable: no effect;
  turning is limited by RequestedTurnSpeed (MaxTurn). Turn x2.5 -> ~45 to ~95 deg/s; needed look-ahead steering
  (yaw rate * 0.3 s) against swinging around a locked target.
- Spin at AnimationSpeed 1.4 killed the spinner 3/8 times (90 damage on Spine1 a few seconds later); at 1.0 0/8.
  Now specials run at speed 1.0: 0/12 at 1.4 setting.
- Arena centres (Flesh lava pit, Bone/Blood hazards) kill bots; tests stay near the gates.
- Kill logging: Harmony prefix on `Life.Kill(Nullable<DamageEvent>)` prints damage detector and value.
- Headset dying time is the global FloatGlobalVariable `PlayerDeathTime` (16), not the screen-effect clip speed
  (changing the animator speed did not change the death time: 6th dying still ~18 s). Rewritten to set
  PlayerDeathTime between dyings (base - step*n, min); verification run was interrupted - NOT verified.
Status: moves_test 8/8 on Guts/Bone in good runs; lock "stays on target" max 29 deg (threshold 25) once.

## 2026-12-15 0.8.0: controls and moves (finished)

Observed (VM, bot tests, Guts/Flesh custom arenas):
- Headset dying: PlayerDeathTime is not seconds. Hardcore hit until death: DeathTime 16 -> 23.8-26.6 s,
  11 -> 16.9 s, 6 -> 10.9 s, 9.08 -> 14.1 s (predicted 14.6). Fit used: seconds = 1.3 * DeathTime + 2.8.
  The game slows Time.timeScale while dying, so the HUD countdown uses unscaled time; it reached 1.0 s
  about 0.5 s before death in the last run. The game itself lowers DeathTime after a rescue; the mod never
  sets more than the game would.
- Lock-on: turning the root transform directly made the gladiator die 0.1 s after locking (Spine1 damage,
  physics impact) - dropped. Steering via the AI turn request with look-ahead 0.5 s, gain 60 deg, dead zone 6 deg.
- LB never unlocked with split screens: Camera.main returned a different camera each press; the headset
  camera is now found by path, and a target missing from the list unlocks.
- Gladiators sometimes die from 90 damage on Spine1 with no damage source at any animation speed
  (party_test at 1.0: 1 such death, at 1.4: 0). Not caused by PlayerAnimSpeed.
- Test results: moves_test 4 runs 31/32 (one spin measured 287 deg, threshold 300); party_test
  12/12, 12/12 (1.0), 12/12, 11/12 (1.4; the ffa kill did not happen in time).
