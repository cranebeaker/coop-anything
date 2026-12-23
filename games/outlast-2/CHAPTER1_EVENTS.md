# Outlast 2 co-op - Chapter 1 event map (cave start -> chapter end)

Read-only research, 2026-12-22. No repo file other than this one was changed. No build, no
game start, no test script, no screenshot. Vey was playing another game.

## 0. What "chapter 1" means here

- Game chapter select (packages / `OLGame/Localization/INT/OLGame.int`): the school intro is
  chapter 1 ("The Nightmare"), the crash-site chapter is chapter 2 ("The Crash").
- Repo `NOTES.md` §100 calls school + cave "chapter 1". This file covers what the request
  asks for: **the crash chapter, from the cave start (`CP_Crash_CrashSiteWakeUp`) to its end**.
- Chapter end from game data: `DefaultObjectives.ini` goes `CP_Crash2_Escape` (objective
  "ReachBridge") -> `CP_School_Classroom` -> `CP_VS1_Cliff`. `DefaultGame.ini`
  `PersistentMaps` order: `School_Persistent`, `HelicopterCrash_Persistent`,
  `Crash_Persistent`, `VSlice1_Persistent`, ... So the crash chapter ends when
  `Crash_Persistent` hands over to `VSlice1_Persistent` at `CP_Crash2_Escape` /
  `CP_Crash2_Riverwalk` (Crash-05). `CP_VS1_Cliff` is already the next map.

## 1. Sources (all read-only)

- Game packages in `OLGame/CookedPCConsole` (UE3, LZO-compressed; readable without the game
  running): `Crash_Persistent.upk`, `Crash-01_SE.upk`..`Crash-05_SE.upk`,
  `Crash-01_LD.upk`..`Crash-05_LD.upk`, `X_Checkpoints.upk`. I decoded the packages and
  their tagged property streams in a temp folder (scripts deleted). `Crash-04_LD.upk` export
  table did not decode (says so below).
- `OLGame/Config/DefaultObjectives.ini`, `OLGame/Config/DefaultGame.ini`.
- `NOTES.md` §100 (coverage audit), `EVENTS_CHAT2_NOTES.md`, `src/coop_protocol.h`,
  `src/coop_events.c/.h`, `src/dinput8proxy.c` (helper report with line numbers).
- QA logs in `local/outlast-qa/evidence`: `hand320_*`, `comp280`, `comp298`, `comp305`,
  `comp311`, `comp315`, `comp316`, `comp321`, `reg250_*`.

Coordinates are UE3 centimetres (`x, y, z`). Only the cave-start coordinates are confirmed
by live logs (`706.7, -8411.7, 4496.8`). Other coordinates are read from package actor
properties; treat them as approximate.

## 2. Chapter packages (Crash chapter)

| Package | Role | What it holds |
|---|---|---|
| `Crash_Persistent.upk` | map | 85 `LevelStreamingKismet` + 40 `LevelStreamingVolume` actors; streams `crash-01..05` (art/ld/se/snd) and `crash_lscape/bg`; no story actors |
| `Crash-01_SE.upk` | script | cave start / wake-up sequence: `CP_Crash_CrashSiteWakeUp`, `CP_Crash_CrashSiteToChopper`, `RE_CrashAwake`, `RE_CrashSiteWakeUp`, `RE_teleportCrashSite`, 2 `InterpActor`, 3 `SeqAct_Interp`, `OLSeqAct_QTEDrivenMatinee`, `OLSeqAct_HeroTeleport` |
| `Crash-01_LD.upk` | actors | 9 `Trigger` (`Trigger_0..6`, `TriggerVolume_6`, `Trigger_15`), 9 `SeqEvent_Touch`, 13 `OLSeqAct_Tutorial`, `CP_Crash_PostChopper` seq event, 1 bandage pickup |
| `Crash-02_SE.upk` | script | post-chopper tumble: `CP_Crash_PostChopper`, `Crash_Tumble` remote event, glasses/limp/tie-wrap/dizzy actions, 1 `InterpActor` |
| `Crash-02_LD.upk` | actors | `CP_Crash_EnterVillage` (4 seq events), 22 `Trigger`, 31 `SeqEvent_Touch`, remote events `Crowbar`, `Tuto_Camera`, `PrisLaBatterie`, `RE_Crash_Jlevois`, `RE_Shutter_flap`, `Whos`, 1 bandage, 3 batteries, 4 collectibles, 1 `OLDoor` |
| `Crash-03_SE.upk` | script | `CP_Crash_CoreSequence`, `KillShovelman` event, `HoleDigger` remote event, 1 `InterpActor` (`PitchForkWood-01_INST`) |
| `Crash-03_LD.upk` | actors | `CP_Crash_CoreSequence`, `CP_Crash_ToMarta` seq events, 27 `Trigger`, remote events `Crash_CrankMartaMU`, `Crash_InDaBarn`, `Crash_StopMartaMU`, `RE_BarnDoorOpen`, `RE_Martadone`, `haarpmoica`, 2 bandages, 7 batteries, 1 collectible, 3 `OLDoor` |
| `Crash-04_SE.upk` | script | Marta / branches: 5 `Trigger`, 4 `SeqEvent_Touch`, 3 `OLSeqAct_AISpawn`, 6 `OLSeqAct_AIGotoPoint`, 2 `OLSeqAct_AndGate`, 1 `SeqEvent_RemoteEvent`, 2 `InterpActor` (`Branches-01_INST`), 3 `ActorFactoryOLAI` |
| `Crash-04_LD.upk` | actors | decoded in §7 (1486 exports, 432 imports, 2276 names): 13 `Trigger`, 13 `SeqEvent_Touch`, remote events, `CP_Crash2_PostSlide`/`CP_Crash_ToLynn`, pickups, 2 `OLDoor`, 1 `InterpActor`, AI nodes |
| `Crash-05_SE.upk` | script | kidnap / riverwalk / escape: `CP_Crash2_Kidnap`, `CP_Crash2_KidnapDone`, `CP_Crash2_Riverwalk` (names also `CP_School_Classroom`, `CP_VS1_Cliff`), `OLSeqEvent_LevelInit`, 7 `SeqAct_ActivateRemoteEvent`, big kidnap `SeqAct_Interp`, AI spawn/destroy/goto/anim, 5 `OLSeqAct_TieWrap`, 1 `Trigger` |
| `Crash-05_LD.upk` | actors | `CP_Crash2_Escape` (`OLSeqEvent_Door`), 5 `Trigger`, 7 `SeqEvent_Touch` (one "Stream To School 14 In"), remote events `Teleport_School_14_IN`, `stopdazik`, 2 bandages, 5 batteries, 10 `OLDoor` |
| `X_Checkpoints.upk` | global | 181 `OLCheckpoint` actors (`CP_*`), 180 `OLSeqAct_Checkpoint`, 31 `OLSeqAct_PrepareMapTransition`, 31 `OLSeqAct_FinishMapTransition`, 30 `OLSeqEvent_ApplyCheckpointState`, 3 `OLSeqEvent_SpawnedAtCheckpoint`, 46 `SeqAct_ActivateRemoteEvent`, 57 `Trigger`, 58 `SeqEvent_Touch`, 32 `Sequence` |

Pickups in the crash chapter: only bandage, battery and collectible pickups (no OLDoor in
Crash-01, no pickups in Crash-04_SE / Crash-05_SE). No pickup was ever taken by a real hero
walk in chapter 1 evidence.

## 3. Mod coverage rules today (source: §100 + code)

| Mod mechanism | What it detects / sends | Status |
|---|---|---|
| kind 0, arg0=2 | `InterpActor` yaw poll (`ia_sync_poll`) host -> client `ia_apply_yaw` | Covered (comp280 PASS 14/14, reg250) |
| kind 0, arg0=1 | `OLDoor` +0xA58 dword | Code exists, sender disabled (`if (0 && ...)`) = nothing |
| kind 1 | Pickups: classes `OLBatteriesPickupFactory`, `OLBandagesPickupFactory`, `OLCollectiblePickup`, `OLGameplayItemPickup`; host ProcessEvent latch (Touch/Destroy/...) -> client `Destroy`/`SetHidden`; resend 5 s + on JOIN | Covered for probe take (comp298 ~4 s apply); real hero touch never observed |
| kind 2 | Checkpoints: classes `OLSeqEvent_ApplyCheckpointState`, `OLSeqEvent_SpawnedAtCheckpoint`, names `CP_*`; ProcessEvent latch -> client replays same fn (`Activated`) | Build e0d5c8a0: kind+name identity, ACK, retry, dedupe (coded, wait for run); map-load bursts skipped by design |
| kind 3 | Story: exact `SeqEvent_Touch`, class prefixes `OLSeqEvent_`, `OLSeqAct_`, name prefix `Story`; ProcessEvent latch on Activated/Touch/Trigger/Checkpoint/Story -> client replays fn if the gate is not locked | Build e0d5c8a0/comp327: kind+name identity, ACK, retry; cave ids tied (§7.2); 2026-12-22: client apply fails in comp327 (watchdog aborts `ev_find_by_name` at 1 s -> `apply no object, count: 0`, ack res 0) |
| kind 4 | Cutscene start (comp327): roots `OLSeqEvent_SpawnedAtCheckpoint_2`, `SeqEvent_RemoteEvent_2`, `OLSeqAct_QTEDrivenMatinee_1`, `OLSeqAct_HeroTeleport_1`, `OLSeqAct_TieWrap_1`; classes `SeqEvent_RemoteEvent`, `SeqAct_Interp` | Host latches the root `Activated`, sends `COOP_PKT_CUTSCENE` (name, serial, durMs); client triggers its own root by name, plays the full cutscene, acks kind 4 (1 started, 2 done, 3 fallback done), then applies the `[END]` state | Coded, not yet run; fallback = `[END]` apply (teleport, hide/show, camcorder, fade) |
| Story gate | Host blocks/holds `Trigger.Touch`, `InterpActor.InterpolationStarted`, `SeqAct_Interp.Activated`, `MatineeActor.Update` while a peer is outside radius; holds kind 3/2 event; pauses host world (cap 30 s) and replays locally | Works only when `sgate` > 0 (tests: 250 cm); host pauses up to 30 s at the cave |
| Level streaming / map transition | `COOP_PKT_LEVEL_BARRIER` struct + validate only; nothing sent or handled | Nothing |
| Cutscene / matinee / camera / audio / hero teleport / AI / tutorial UI / save state | kind 4 (comp327) covers 5 cutscene roots; other matinees/effects nodes are not events | Client cutscene playback: own Kismet root by name, no frame streaming; everything else = nothing |
| Title tap prompt | `AutoMenuThread` fast taps | Covered as workaround |

QA-observed cave events (logs, in time order):
- map load burst at cave map load: kind 2 x45 `Activated` + kind 3 x1 `Activated` (lost; no id,
  no send); kind 3 id 0x01 at the main menu before that; kind 3 x2 at New Game click.
- 1-2 s after in-level at cave start (706.7, -8411.7, 4496.8): kind 3 id **0x39F**. Sent once,
  queued; dropped on a client not yet in the cave map ("apply no object, count 0", hand320);
  applied only when the client was already in the cave (comp311). The same number 0x39F was
  also latched once at the title tap prompt (comp300); ids are GObjects-order indices, so the
  same id value can point to different objects in different maps.
- shelf landing (933..987, -8327..-8264, 4100..4123): kind 3 id **0x186** (hand320 full
  exchange: latch -> hold -> pause 3.8 s -> release -> client apply -> replay `Activated`).
- upper ledge (956.1, -8351.3, 4310.8): kind 3 id **0x1A9** (comp311 only; host paused 28.6 s).
- The mod `id` is a GObjects-order registry index. **No log ties 0x39F / 0x186 / 0x1A9 to a
  package object name.** The names below are the package objects that exist in the cave
  sublevel; matching id-to-name needs one probe run (`escan=`/`ev=` on the cave map).

## 4. Event map: cave start -> chapter end

Legend: mod status = **covered** / **log only** / **nothing**.

### 4.1 Cave start (Crash-01_SE, spawn 706.7, -8411.7, 4496.8; actor coord 706.8, -8412.1, 4472.8)

| Event / object | Class + export | Where | What it does | Mod status |
|---|---|---|---|---|
| `CP_Crash_CrashSiteWakeUp` | `OLCheckpoint` (X_Checkpoints #260) | cave spawn | start checkpoint, objective "LookForLynn" start | kind 2; fires in the map-load burst -> lost |
| `CP_Crash_CrashSiteWakeUp` apply | `OLSeqEvent_ApplyCheckpointState` #86 (`CheckpointName=CP_Crash_CrashSiteWakeUp`) | Crash-01_SE sequence | Out -> `SeqAct_ToggleCinematicMode` #119, `SeqAct_CameraFade` #113/#114 | kind 2 log only (burst); chain = nothing |
| Spawned at checkpoint | `OLSeqEvent_SpawnedAtCheckpoint` #87 | Crash-01_SE | checkpoint respawn hook | kind 2 log only |
| `CP_Crash_CrashSiteToChopper` | `OLCheckpoint` (X_Checkpoints #259) | actor (706.762, -8412.052, 4472.782), yaw 35.33 (§7.3) | next checkpoint after the cave wake-up | kind 2 |
| `CP_Crash_CrashSiteToChopper` apply | `OLSeqEvent_ApplyCheckpointState` #85 (`applyNow=1`) | Crash-01_SE | Reached -> `SeqAct_ToggleHidden` #123 (EventName `StreamTexturesCrashWakeUp`) / #122 | kind 2; end state: hide `InterpActor_2` + `SkeletalMeshActor_3`, show `InterpActor_1`, hero (706.762, -8412.052, 4472.782) yaw 35.33 |
| `CP_Crash_CrashSiteWakeUp` apply | `OLSeqEvent_ApplyCheckpointState_5` (catalog #149; `bApplyImmediatelyWhenReached=1`) | Crash-01_LD sequence | Current -> remote event `BlakeAwake` + `OLSeqAct_GiveRecording_1` (`RM_Chopper_Part1/2`) | kind 2; this node is the WakeUp apply (older notes called it PostChopper) |
| QTE matinee | `OLSeqAct_QTEDrivenMatinee` #84 (`CheckpointName=CP_Crash_CrashSiteToChopper`) | Crash-01_SE | Started -> `SeqAct_Interp` #116; Unreached/Reached -> ToggleHidden #121 | log only (OLSeqAct_ prefix = kind 3 class; effect not verified) |
| Wake-up matinees | `SeqAct_Interp` #115 (22.33 s, `InterpData_5`), #116 (2.83 s, `InterpData_2`), #117 (12.05 s, `InterpData_1`) | Crash-01_SE | camera fade, camcorder, attach/detach helicopter door, audio; #117 Completed -> #84; end: hide `SkeletalMeshActor_3` + `InterpActor_1`, show `InterpActor_2`, hero (529.365, -8573.966, 4489.532) yaw -140.625 | comp327: root `OLSeqEvent_SpawnedAtCheckpoint_2` / `OLSeqAct_QTEDrivenMatinee_1` / `SeqEvent_RemoteEvent_2` = kind 4 cutscene start; client plays it, fallback `[END]` code 2 |
| Helicopter door/prop pieces | `InterpActor` #33 (loc 549.6, -8540.7, 4528.7, rot -61/-37/43), #34 (in `HelicopterCrashPlastic-01_INST`) | crash site, 156 cm west / 95 cm south / 32 cm up from spawn | matinee-moved door pieces | kind 0 InterpActor yaw covered; matinee start = nothing |
| Cutscene actions | `SeqAct_ToggleCinematicMode` #119/#120, `SeqAct_CameraFade` #112-114, `OLSeqAct_Camcorder` #80, `OLSeqAct_CameraShake` #81, `OLSeqAct_CameraSmoothing` #82, `SeqAct_AttachToActor` #108-111 (comments: Detach Cam and Door, Heli Door - Attach/Detach, Camera), `SeqAct_AkPostEvent` #102-107, `SeqAct_StreamInTextures` #118 (`StreamTexturesCrashWakeUp`), `SeqAct_ToggleHidden` #121-123 | Crash-01_SE | fade, camcorder, attach/detach, audio, stream-in textures | nothing |
| Remote events fired | `SeqAct_ActivateRemoteEvent` #98 `RE_CrashSiteWakeUp`, #99 `Tuto_Objectives` (-> #117/#80/#105/#110), #100 `killFogDream`, #101 (-> #99) | Crash-01_SE | wake-up sequence end: start tutorial objective, stop fog | nothing (plain `SeqAct_`) |
| Teleport | `SeqEvent_RemoteEvent` #124 `RE_teleportCrashSite` -> Out: `OLSeqAct_HeroTeleport` #83 (-> #101, #118); #125 (name not decoded) | Crash-01_SE | puts the hero at the crash-site cave start | nothing for the trigger; OLSeqAct_HeroTeleport is a kind 3 class but never latched in logs |
| `RE_CrashAwake` | name table only (Crash-01_SE) | - | remote event referenced by the sequence | nothing |

### 4.2 Cave exit -> village path (Crash-01_LD)

| Event / object | Class + export | Where | What it does | Mod status |
|---|---|---|---|---|
| `Trigger_0..6`, `TriggerVolume_6`, `Trigger_15` | `Trigger` #261-269 | #267 (601, -8531, 4515.5) at cave spawn; #262 (1080, -8241, 4276.7) at ledge/shelf; #263 (1936.6, -7410.4, 2532.1); #264 (2457.8, -7145.8, 2490.7); #265 (-1636.8, -6896.7, 2117.9); #266 (-4606.2, -3959.4, 1605.1); #261 (-4822.6, -1806.7, 1197.9); #268/#269 no coord | Touch -> `SeqEvent_Touch` #204-212 | gate block/pause host + local replay only when `sgate` > 0; kind 3 latch log only |
| `Trigger_2` Touch (`ControlName=CP_Crash_CrashSiteToChopper`) | `Trigger` | Crash-01_LD | sets checkpoint `CP_Crash_CrashSiteToChopper` | kind 2 log only |
| Tutorials | `OLSeqAct_Tutorial` x13, `OLSeqAct_WaitForSpecialMove`, `OLSeqAct_DisablePrompts`, `SeqAct_Toggle`, remote events `Tuto_Bandage`, `Tuto_Objectives` | Crash-01_LD seq #204-212 | tutorial popups, prompts | kind 3 class by prefix `OLSeqAct_`, latch not seen; effect = nothing |
| `CP_Crash_CrashSiteWakeUp` apply (Crash-01_LD) | `OLSeqEvent_ApplyCheckpointState` #149 (`_5`) | Crash-01_LD sequence | Current -> `BlakeAwake` + `GiveRecording_1` (`RM_Chopper_Part1/2`) | kind 2; end state = wake-up CP (670.211, -8627.930, 4501.921) yaw 142.73, no hide/show |
| Bandage pickup | `OLBandagesPickupFactory` #107 | Crash-01_LD | pickup | kind 1 covered for probe take; real touch never seen |

### 4.3 Post-chopper / EnterVillage (Crash-02_SE + Crash-02_LD)

| Event / object | Class + export | Where | What it does | Mod status |
|---|---|---|---|---|
| `CP_Crash_PostChopper` | `OLCheckpoint` (X_Checkpoints #263) | actor (-3387.912, -6340.359, 1677.588), yaw 151.70 (§7.3); saved by X_Checkpoints `Trigger_14` (-3199.341, -6473.141, 1793.966) | checkpoint | kind 2 |
| Post-chopper wake | `OLSeqAct_TieWrap` #56 (`CheckpointName=CP_Crash_PostChopper`) -> Out: `SeqAct_ActivateRemoteEvent` #69; `SeqAct_ActivateRemoteEvent` #68 `Crash_Tumble` | Crash-02_SE | tumble sequence | `OLSeqAct_TieWrap` matches kind 3 by prefix `OLSeqAct_` (latch on `Activated` only, no effect proof); the `SeqAct_` chain = nothing |
| Tumble cutscene | `SeqAct_ToggleCinematicMode` #79/#80, `SeqAct_Interp` #78 (Glasses On/Off, AttachToActor #72/#73, ForceFeedback #74-77, ToggleHidden #81-84, AkPostEvent #70/#71), `OLSeqAct_Glasses` #51/#52, `OLSeqAct_Limp` #53/#54, `OLSeqAct_Dizzy` #50, `OLSeqAct_PostProcessEffect` #55, `OLSeqAct_Camcorder` #49 | Crash-02_SE | tumble camera/glasses/limp/camcorder | nothing (matinee/effects) / log only for OLSeqAct_ latches |
| `InterpActor` #19 | Crash-02_SE | no coord | tumble prop | kind 0 covered |
| `CP_Crash_EnterVillage` x4 | `OLSeqEvent_ApplyCheckpointState` #641-644 | Crash-02_LD | Current/Reached -> AISpawn #566/#567/#570, WaitForSpecialMove #639 | kind 2 log only; AI = nothing |
| 22 `Trigger`, 31 `SeqEvent_Touch` | Crash-02_LD | coords in LD (e.g. #1249 -12411.6,3463.6,-1306.8 ... #1264 -13863.7,2732.9,-1728.1) | tutorials, `OLSeqAct_VisibilityCheck`, `OLSeqAct_ConditionalHideBatteries`, `SeqAct_Toggle`, ActivateRemoteEvent #745 | gate / log only |
| Pickups + door | bandage #464, batteries #465-467, collectibles #469-472, `OLDoor` #485 (-14985.3, 1122.9, -1872.5) | Crash-02_LD | pickups, 1 door | kind 1 log only/covered probe; OLDoor = nothing |
| Remote events | `Crowbar`, `Tuto_Camera`, `PrisLaBatterie`, `RE_Crash_Jlevois`, `RE_Shutter_flap`, `Whos`, `PM_Visibility_School_13_IN` | Crash-02_LD | misc triggers | nothing |

### 4.4 Core sequence -> Marta (Crash-03_SE + Crash-03_LD)

| Event / object | Class + export | Where | What it does | Mod status |
|---|---|---|---|---|
| `CP_Crash_CoreSequence`, `CP_Crash_ToMarta`, `CP_Crash_Marta` | `OLCheckpoint` #258, #266, #262 | loc -26166.4,-3182.2,-1169.1 / -26750.6,-6420.5,-725.9 / -6747.9,2042.5,-25.5 | checkpoints | kind 2 log only |
| Core / ToMarta apply | `OLSeqEvent_ApplyCheckpointState` #17 (SE), #871/#872 (LD) | Crash-03 | #871 Current -> `OLSeqCond_DifficultyCondition` #864 | kind 2 log only |
| `KillShovelman`, `HoleDigger` | `SeqAct_ToggleHidden` #28 / `SeqEvent_RemoteEvent` #29 (comment HoleDigger), `SeqAct_AttachToActor` #27 | Crash-03_SE | shovelman cutscene / hole digger | nothing |
| `InterpActor` #3 (`PitchForkWood-01_INST`) | Crash-03_SE | no coord | prop | kind 0 covered |
| 27 `Trigger`, remote events `Crash_CrankMartaMU`, `Crash_InDaBarn`, `Crash_StopMartaMU`, `RE_BarnDoorOpen`, `RE_Martadone`, `haarpmoica` | Crash-03_LD | triggers ~ -14k..-21k x, 1k..12k y, -1.7k..-2.4k z | barn/Marta triggers, tutorials | gate / log only |
| Pickups + doors | 2 bandages #675/#676, 7 batteries #677-682, collectible #692, `OLDoor` #697-699 | Crash-03_LD | pickups, 3 doors | kind 1; OLDoor nothing |

### 4.5 Marta / branch AI (Crash-04_SE; LD not decoded)

| Event / object | Class + export | Where | What it does | Mod status |
|---|---|---|---|---|
| 5 `Trigger` #614-618 | Crash-04_SE | no coord (Branches-01_INST) | Touch -> `SeqEvent_Touch` #264-267 | gate / kind 3 latch log only |
| AI chain | `SeqEvent_Touch` #264-267 -> `OLSeqAct_AISpawn` #218-220 / `OLSeqAct_AIGotoPoint` #212-217 / `OLSeqAct_AndGate` #221/#222; `SeqEvent_RemoteEvent` #263 -> AISpawn #218; 3 `ActorFactoryOLAI`, 2 `OLAIConfig`, `OLSeqAct_AndGate` #222 | Crash-04_SE | spawns and moves Marta / NPCs on branch touches | nothing (no AI sync) |
| 2 `InterpActor` #68/#69 (`Branches-01_INST`) | Crash-04_SE | no coord | branch props | kind 0 covered |
| Crash-04_LD actors | Crash-04_LD | decoded §7.1 | 13 Trigger/SeqEvent_Touch, remote events `SwapLynn`/`gotthekey`/`HereTheyCome`/`RE_Gosaveher`/`RE_AfterSlide`/`RE_Riverwalk`, `CP_Crash2_PostSlide`, `CP_Crash_ToLynn`, pickups incl. `PrisonKey`, 2 `OLDoor`, 1 `InterpActor`, AI (OLPawnLynn) | kind 0 for InterpActor; rest log only / nothing |

### 4.6 Kidnap / Riverwalk / Escape = chapter end (Crash-05_SE + Crash-05_LD)

| Event / object | Class + export | Where | What it does | Mod status |
|---|---|---|---|---|
| `CP_Crash2_Kidnap`, `CP_Crash2_KidnapDone`, `CP_Crash2_PostSlide`, `CP_Crash2_Riverwalk`, `CP_Crash2_Escape` | `OLCheckpoint` #251-254, #253, #250 | loc -20956.2,-15587.8,-2269.1 / -18492.6,-12759.5,-2274.3 / -18234.6,-13048.3,-2295.5 / -25781.4,-8258.4,-1939.5; Escape coord suspicious | checkpoints to chapter end | kind 2 log only |
| Level init | `OLSeqEvent_LevelInit` #564 | Crash-05_SE | level start hook | kind 2? (class `OLSeqEvent_LevelInit` = kind 3 prefix) log only |
| Checkpoint logic | `OLSeqEvent_ApplyCheckpointState` #556-563 (`CP_Crash2_Kidnap` x3, `CP_Crash2_KidnapDone` x3 with `RangeEndCheckpoint=CP_VS1_Cliff`, `CP_Crash2_Riverwalk`) | Crash-05_SE | current/reached/in-range -> TieWrap #552/#553, ChangeCollision #643, ToggleHidden #664/#665/#668 | kind 2 log only; chain = nothing |
| Kidnap cutscene | `OLSeqAct_TieWrap` #553/#555, `SeqAct_Interp` #647 (LunettesON/OFF, AttachLunettes, Christian1/Heretic AISpawn, AIDestroy, Dizzy, CameraShake, RenderingOverrides, dropcam, DropFL, TurnOffLight), `SeqAct_Destroy` #645, `SeqAct_SetLocation` #648, `OLSeqAct_AISpawn` #531-538, `OLSeqAct_AIDestroy` #513/#514, `OLSeqAct_AIGotoPoint`, `OLSeqAct_AIPlayAnim` #526-530, `OLSeqAct_AILookAt` #525 | Crash-05_SE | kidnap scene, AI, camera effects | nothing (matinee/AI); OLSeqAct_ latches log only |
| Remote events | `SeqAct_ActivateRemoteEvent` #628-634: `HideFlashLight`, `SwapLynn`, `PartCaFrancis`, `MosquitosOn`, `MosquitosOff`, `TurnOffFlashLight`; `SeqEvent_RemoteEvent` #670 `HideFlashLight`, #671 `HereTheyCome`; `SeqEvent_Console` #669 `TurnOffFlashLight` | Crash-05_SE | environment/lighting/encounter switches | nothing |
| Escape / handover | `OLSeqEvent_Door` #935 (`CheckpointName=CP_Crash2_Escape`) -> `OLSeqAct_TieWrap` #932 + AkPostEvent; `SeqEvent_Touch` #1342 comment "Stream To School 14 In" -> remote event `Teleport_School_14_IN`; `stopdazik` | Crash-05_LD / SE | escape door, school interlude stream, chapter handover to VSlice1 (`CP_VS1_Cliff`) | nothing (streaming / level change = nothing) |
| Pickups + doors | 2 bandages #681/#682, 5 batteries #683-687, `OLDoor` #695-704 | Crash-05_LD | pickups, 10 doors | kind 1; OLDoor nothing |
| `Trigger` #948 (SE), #3600-3604 (LD, loc 0,0,±150) | Crash-05 | - | misc | gate / log only |

### 4.7 Global transitions

- `OLSeqAct_PrepareMapTransition` x31 and `OLSeqAct_FinishMapTransition` x31 exist in
  `X_Checkpoints.upk` (all maps). These are the map-change nodes. The mod has no handling:
  `COOP_PKT_LEVEL_BARRIER` is declared only. Each side loads maps on its own today.
- Chapter handover nodes names: `FM_Crash`, `FM_FinishUnload_School_14_IN`,
  `FM_LockStream_*`, `GFC_CheckpointInRange`, `GameFlowMatineeAction`.

## 5. First three events after the cave start that the mod does not cover

These are in playback order from the packages, starting at the cave spawn
(706.7, -8411.7, 4496.8). Cave id numbers from QA logs (0x39F / 0x186 / 0x1A9) cannot be
matched to names yet (see §3), so these are named by package object.

1. **Cave wake-up checkpoint apply: `CP_Crash_CrashSiteWakeUp`**
   (`OLSeqEvent_ApplyCheckpointState` #86 in Crash-01_SE). It fires at the cave spawn and
   starts the wake-up fade/camcorder chain. The mod only sees the map-load burst: 45 kind 2
   latches + 1 kind 3 latch in one poll window, one latch slot, no resend, and the client
   drops the event if it is not yet in the cave map (hand320: "apply no object, count 0").
   - Host -> client: send "checkpoint applied: CP_Crash_CrashSiteWakeUp" (kind 2 + checkpoint
     name string). Resend until the client confirms it is in the cave map and applied it.
     Keep it for late join. Client sets this checkpoint as current and fires its own
     `OLSeqEvent_ApplyCheckpointState` for that name.

2. **Cave wake-up cutscene + hero teleport chain** (Crash-01_SE: `OLSeqAct_QTEDrivenMatinee`
   #84 for `CP_Crash_CrashSiteToChopper` -> `SeqAct_Interp` #115/#116/#117,
   `SeqAct_ToggleCinematicMode` #119/#120, `SeqAct_CameraFade` #112-114, `OLSeqAct_Camcorder`
   #80, `SeqAct_AttachToActor` #108-111, the two `InterpActor` door pieces #33/#34, remote
   events `RE_CrashSiteWakeUp` (#98), `Tuto_Objectives` (#99), `killFogDream` (#100), and
   `RE_teleportCrashSite` (#124) -> `OLSeqAct_HeroTeleport` #83). The mod has no event for
   matinees, camera/fade, remote events, hero teleport or tutorials; only the gate can pause
   the host when `sgate` is on. So the client does not see the cutscene, gets no objective
   popup, and its hero is never moved to the cave start.
   - Host -> client: send "cutscene started: wake-up" when the host enters the chain, the
     ordered action list (or a sequence id the client can look up), the remote event names to
     fire, the hero teleport target (x, y, z, yaw), and the door piece states. Client plays
     the same camera/fade/matinee locally and puts its hero at the target. Send "cutscene
     done" so both sides resume together.

3. **First gameplay checkpoint trigger + `CP_Crash_CrashSiteToChopper` / `CP_Crash_PostChopper`**
   (Crash-01_LD `Trigger_2` Touch with `ControlName=CP_Crash_CrashSiteToChopper`, the
   `CP_Crash_CrashSiteToChopper` seq events #84/#85 in Crash-01_SE with
   `SeqAct_ToggleHidden` #122/#123 -> `SeqAct_StreamInTextures` #118, then
   `CP_Crash_PostChopper` #149 in Crash-01_LD -> `OLSeqAct_Camcorder`, and in Crash-02_SE
   `OLSeqAct_TieWrap` #56 -> `SeqAct_ActivateRemoteEvent` #68 `Crash_Tumble` + #69 ->
   `SeqAct_Interp` #78 tumble). The mod has a kind 2 latch/send/replay, but it was only
   proven for one latch, has no resend and no late-join snapshot, and the client world state
   after the replay was never compared. The downstream actions (hide/unhide, texture stream,
   camcorder, tumble cutscene) are not sent.
   - Host -> client: send "checkpoint reached: CP_Crash_CrashSiteToChopper" (later
     `CP_Crash_PostChopper`) with resend + late-join list; then send the effects: which
     objects hide/show, stream-in-textures on, camcorder state, and "tumble cutscene start"
     with the same action list as item 2. Client applies the checkpoint, its hidden/visible
     state, and plays the same cutscene.

## 6. Hard limits of this map

- `Crash-04_LD.upk` is decoded in §7 (the earlier failure was the export stride).
- `Crash-01_SE` node #125 and `Crash-02_SE` node #69 have no `EventName` read; remote event
  names in §4 are the ones actually decoded.
- Actor coordinates beyond the cave start are read from package properties and not checked
  in a live run. The `CP_Crash2_Escape` coordinate is clearly wrong (school-space values).
- The player never left the cave shelf in QA logs (§95, §100). Everything after the shelf is
  package data only, not observed gameplay.
- The mod's kind 3 ids seen in the cave are tied to names by the 2026-12-22 run: 0x39F = id 927
  `SeqEvent_Touch`, 0x186 = id 390 `OLSeqAct_DisablePrompts`, 0x1A9 = id 425 `SeqEvent_Touch`
  (`escan=@3`, §7.2). The `escan=@3,<id>` filter itself is broken in comp327 (§7.2).
- Pickups: no real pickup walk in chapter 1. "Covered" for kind 1 is the probe `ecall Destroy`
  test only (comp298).

## 7. Crash-04_LD decoded + mod id names (2026-12-22, Helper 3; build e0d5c8a0)

### 7.1 Crash-04_LD decode fix and actor names
- Cause of the earlier failure: a fixed 68-byte export stride desyncs. 40 entries are
  preceded by an extra 4-byte dword (first at export #918); walk entries by serial-offset
  continuity instead. The package has 21 LZO chunks (repeated chunk headers at EOF).
  Result: 1486 exports, 432 imports, 2276 names, 0 bad entries. Only Crash-04_LD had failed.
- Actors:
  - 13 `Trigger` #1471..#1483 at x -24889..-28539, y -8204..-2651, z -1869..-675
    (`Trigger#1..#23`, `ObjName` "Trigger_N Touch"); 13 `SeqEvent_Touch`.
  - Remote events: 4 `SeqEvent_RemoteEvent` (#1075 `SwapLynn`, #1076-1078 `gotthekey`);
    5 `SeqAct_ActivateRemoteEvent` (#1003 `gotthekey`, #1004 `HereTheyCome`,
    #1005 `RE_Gosaveher`, #1006 `RE_AfterSlide`, #1007 `RE_Riverwalk`).
  - Checkpoints/game state: `OLSeqEvent_ApplyCheckpointState#2` `CP_Crash2_PostSlide` (#877);
    3 `OLSeqEvent_SpawnedAtCheckpoint`: `CP_Crash2_Riverwalk` (#883), `CP_Crash2_KidnapDone`
    (#884), `CP_Crash_ToLynn` (#885); `OLSeqEvent_ApplyGameState` x2 (`Gotdekeysti`,
    `Crash_PorteApresCage`); 2 `OLSeqEvent_CSAActivated`; 1 `OLSeqEvent_Pickup` (#882);
    5 `OLSeqAct_ActivateGameState` (`Gotdekeysti`, `Crash_Cage_2`, `Crash_Cage_Grab`,
    `Crash_Cage_3`, `Crash_PorteApresCage`). Names also include `CP_Crash_Ceremony`,
    `CP_Crash_ToLynn`, `RM_Crash_KnothCompound`.
  - Pickups: bandage #790 (-28656.84,-5771.90,-1260.16); batteries #791 (-28374.91,-6518.55,-1223.68),
    #792 (-27931.32,-4903.48,-985.68); 3 `OLCollectiblePickup`: #797 `DOC_Crash_ValSecret`
    (MovieInfo `Letter01_t`), #798 `ChapterGospel01_tt`, #799 `ChapterGospel01_ttp`;
    1 `OLGameplayItemPickup` #804 `PrisonKey` (-28012.63,-5611.31,-1221.72).
  - Doors/CSA: `OLDoor#1` #802 (-28766.28,-6050.99,-1349.90) `bLocked=1`, mesh
    `KnothDungeonMaintenanceDoor-01_R`, `UnlockingCSA` #801; `OLDoor#9` #803
    (-27717.75,-5509.14,-765.00) `bReverseDirection=1` `bLocked=1`; `OLCSA#1` trap
    (`PromptOpenTrap`); `OLCSA#2` key unlock (`RequiredItem=PrisonKey`); 1 `InterpActor#2` #548.
  - AI/script: 5 `ActorFactoryOLAI` (#2/#3/#4 `EnemyPawnClass=Core.OLPawnLynn`), `OLAIConfig`
    `GenericNeutral`, `Lynn`; 5 `OLSeqAct_AISpawn`, 2 `AIGotoPoint`, 2 `AIStartPatrol`,
    3 `AIDestroy`, 4 `AIPlayAnim`, 3 `PairedWalk`, 4 `PairedWalkStyle`, 3
    `ConditionalHideBatteries`, 1 `ConditionalHideBandages`, 2 `OLSeqAct_Door`, 3 `Camcorder`,
    1 `Tutorial` (`Tutorial_Inventory`), `Dialogue`, `HeroControl`, `TieWrap`, `VisibilityCheck`,
    2 `WaitForSpecificConditions`, `Achievement` (`OA_008_GM1`), `CameraShake`,
    `SkelMeshAnimControl`, `ToggleAIAlwaysSeePlayer`, 6 `GenericBlend`, 9 `SeqAct_Interp`,
    3 `SeqAct_ToggleHidden`, `SeqAct_Destroy`, `SeqAct_SetLocation`, 2 `SeqAct_ChangeCollision`,
    5 `SeqAct_Toggle`, 34 `SeqAct_AkPostEvent`.
  - 10 `SkeletalMeshActor`: `Lynn_Char` x2, `Blake` x2, villagers/corpses, `WallLight-03`.

### 7.2 Mod ids 0x39F / 0x186 / 0x1A9 -> object names
- **Result (2026-12-22, comp327, hand321 cave host):** `escan=@3` at the cave start (05:13:08 and
  05:13:17, 958 kind 3 objects, `[ES] shown: 0x3BE`) ties the old ids:
  - **0x39F** = id 927 -> `SeqEvent_Touch` (class `SeqEvent_Touch`, i=174446, obj 0x22D562A3AA0).
  - **0x186** = id 390 -> `OLSeqAct_DisablePrompts` (class `OLSeqAct_DisablePrompts`, i=164862,
    obj 0x22D4D168200). Do not use decimal 186: id 186 (0xBA) is `OLSeqAct_Checkpoint`.
  - **0x1A9** = id 425 -> `SeqEvent_Touch` (class `SeqEvent_Touch`, i=164938, obj 0x22D4D24BC90).
  - Capture: `evidence/es3_ids_run.out` (1921 lines, two full kind 3 lists).
  - **comp327 defect:** the `escan=@3,<id>` filter does not work: `ev_escan` copies `want` only up to
    `,` (`while (... && arg[k] != ',')`), so `want` is `@3` and `wantId` stays -1. `escan=@3,0x39F`
    and `escan=@3,0x186` each printed the full list again (`shown: 0x3BE`) and 0 `[ES] target id:`
    lines were logged. Fix: parse the id from `arg + 3` (or stop the copy only at whitespace).
- How the id is made (before build e0d5c8a0): the 0-based ordinal among the live watched
  objects of that kind in GObjects order (`ev_find_nth` / `coop_reg_id_of`, `src/coop_events.c`),
  not a package export index. It changes with the loaded map and spawns; 0x39F is a different
  object at the title screen and in the cave.
- From build e0d5c8a0 kind 2/3 events carry the object name (`CoopWorldEvent.name[48]`) and use
  kind + name as identity; the id field is a 24-bit FNV-1a name hash for logs.
- No QA log on disk ties the old ids to names: no run wrote `escan=@3` or `escan=@2` (all `[ES]`
  output is `escan=@1` in the school map). Package data alone cannot tie them.
- Evidence and candidates:
  - **0x39F** (kind 3, 1-2 s after in-level at the cave start; comp300 title screen = other
    object): latch `Activated`, tail of the 18:33:29 cave load burst; `hand320_host:2388`,
    `hand320_client:77-93` (apply no object, count 0); comp311 applies it when the client is
    already in the cave. Candidates (Crash-01_SE/Crash-01_LD kind 3 near the cave start):
    `OLSeqAct_Camcorder_8`, `OLSeqAct_QTEDrivenMatinee_1`, `OLSeqAct_HeroTeleport_1`,
    `OLSeqAct_CameraShake_1`, `OLSeqAct_CameraSmoothing_1`, or a Crash-01_LD `SeqEvent_Touch`.
    Exact name unknown; needs a live `escan=@3`.
  - **0x186** (kind 3, shelf landing 933..987,-8327..-8264,4100..4123; hand320, comp315,
    comp321): candidates are the 9 Crash-01_LD `SeqEvent_Touch` (#204-212; #211 "Trigger_2 Touch"
    -> Trigger_3 at 1080.01,-8241.02,4276.66 is nearest the shelf) or a downstream `OLSeqAct_*`.
    Medium confidence: class family only.
  - **0x1A9** (kind 3, upper ledge 956.1,-8351.3,4310.8; comp311 only): candidates are Crash-01_LD
    `SeqEvent_Touch` #208/#209/#210/#212 or an `OLSeqAct_*` near the ledge. Medium confidence only.
- Build comp327 `ev_escan` (`escan=@3`): kind mode has no 64 cap (cap 4096), prints
  `[ES] kind=3 id=<n> idhex=0x<hex> i=... obj=... x*100=... name=<obj> class=<cls>`, and accepts
  `escan=@3[,<id>[,<n>]]` (decimal or `0x` hex id) plus `@4` (cutscene roots). Summary lines:
  `[ES] shown:`, `[ES] items:`, `[ES] checkpoints:`, `[ES] triggers:`, `[ES] cutscenes:`, and for a
  filter `[ES] target id:`, `[ES] target shown: 1`, `[ES] target not found` when absent.
- To tie them with a run: on the cave host after in-level write `escan=@3` (and `escan=@3,0x39F`,
  `escan=@3,0x186`, `escan=@3,0x1A9`; decimals 927, 390, 425) to
  `instance1/Binaries/Win64/ol2_probe_cmd.txt`; `ev_escan` uses the same GObjects loop and id
  counter as `coop_reg_id_of`, so `id=927` is old 0x39F. Call it at the cave start / shelf / ledge
  moment; ids shift when actors spawn or are destroyed. Done in the 2026-12-22 run above (result at
  the top of this section); the old candidate paragraphs below are history.

### 7.3 Package decode corrections to verify (Helper 2/3)
- `CP_Crash_CrashSiteWakeUp` `OLCheckpoint` at (670.211,-8627.930,4501.921), yaw 142.73.
- `CP_Crash_CrashSiteToChopper` `OLCheckpoint` at (706.762,-8412.052,4472.782), yaw 35.33.
- `CP_Crash_PostChopper` `OLCheckpoint` at (-3387.912,-6340.359,1677.588), yaw 151.70 (the
  -18690.5,6370.6,-1893.9 in §4.3 is wrong); saved by X_Checkpoints `Trigger_14` at
  (-3199.341,-6473.141,1793.966).
- Crash-01_SE `OLSeqEvent_ApplyCheckpointState` #1/#2 both have
  `CheckpointName=CP_Crash_CrashSiteToChopper` (§4.1 says WakeUp for #86: wrong). The
  `CP_Crash_CrashSiteWakeUp` apply node is Crash-01_LD `OLSeqEvent_ApplyCheckpointState_5`
  (`bApplyImmediatelyWhenReached=1`, Current -> remote event `BlakeAwake` +
  `OLSeqAct_GiveRecording_1` `RM_Chopper_Part1/2`); older notes called that node PostChopper.
- Event 2 hero teleport target: `OLSeqAct_HeroTeleport_1` Dest -> `OLPositionMarker_1` at
  (529.365,-8573.966,4489.532), yaw -140.625 deg; end hidden: `SkeletalMeshActor_3`,
  `InterpActor_1` (`bHidden=1`); end shown: `InterpActor_2`.
- Event 3 `ApplyCheckpointState_2` Reached: Hide `InterpActor_2`, UnHide `InterpActor_1`;
  `ApplyCheckpointState_1` Reached: Hide `SkeletalMeshActor_3`. PostChopper tumble
  (Crash-02_SE `SeqAct_Interp_5`, 61.7 s) ends with `InterpActor_1` and `SkeletalMeshActor_2` hidden.

### 7.4 `[END]` table check + client cutscene playback (build comp327)
- `k_endStates` in `src/coop_events.c` matches Helper 2's decode:
  - code 1 wake-up CP: hero (670.211, -8627.930, 4501.921) yaw 142.73, no hide/show.
  - code 2 cutscene end: hero (529.365, -8573.966, 4489.532) yaw -140.625; hide
    `SkeletalMeshActor_3` + `InterpActor_1`; show `InterpActor_2`; camcorder + fade clear.
  - code 3 ToChopper CP: hero (706.762, -8412.052, 4472.782) yaw 35.33; hide `InterpActor_2` +
    `SkeletalMeshActor_3`; show `InterpActor_1`.
  - code 4 PostChopper/tumble end: hero (-5980.353, 1286.670, 579.000) yaw 200; hide
    `InterpActor_1` + `SkeletalMeshActor_2`.
- No play-matinee-by-name call exists in the engine packages. Client start = `ProcessEvent("Activated")`
  on its own root object of the map (`OLSeqEvent_SpawnedAtCheckpoint_2` etc., exact name + class);
  the engine's own Kismet chain then runs the matinee camera, fade and camcorder. For camcorder/fade at the
  end state, the mod calls `ForceActivateInput` (input 6 on `OLSeqAct_Camcorder_8`, input 0 on
  `SeqAct_CameraFade_3`) as best effort and logs `apply cam/fade queued`.
- Fallback when the client cannot start (`no_object`, `start_timeout`, `csfallback=1`): `[END]` apply
  (hero move 0x56B540, yaw write, SetHidden, ForceActivateInput cam/fade) and ACK result 3.
