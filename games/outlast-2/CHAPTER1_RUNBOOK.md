# Outlast 2 co-op - Chapter 1 runbook (Vey + next runs)

Current state (build comp331, 2026-12-22): dinput8.dll md5 `c8051c9e9c4957095f2c68ee66154461` on
instance1 and instance2; ol2_pose_lib.bin = `evidence/comp324_pose_lib.bin`
md5 `5b5ae74ab33b1428466154373d5497a1` on both; coop.ini `sgate=400` on both.
(comp326 = build e0d5c8a0, DLL md5 `e0d5c8a084d6871b239d2b5f542302b9`; comp327 = 0f52ab2d;
comp328 = 60a3614f; comp329 = d8f56a3f; comp330 = de812684; comp331 = c8051c9e.)
Build comp331 fixes the hand332 client R6025 (pure virtual call) crash at the cave start: the door
yaw apply now requires a live InterpActor (`ia_actor_live`: FName + class name, vptr in .rdata,
vtable+0x268 in .text) before any 0x56BA50 call, rescans when the GObjects data pointer changes,
and drops queued yaw items of an old object list (log `[SYNC] ia skip dead k:` / `skip stale k:`).
`log_write` now writes each line with one atomic append WriteFile. See NOTES.md 108 and the pending
check below. Build comp330 fixed the hand331 cutscene burst crash (host holds door yaw sync during
a cutscene, bulk resync, 2 sends per poll; client applies queued yaws on the game thread, one per
frame); see NOTES.md 107.
Build comp329 fixes the hand329 bug (peer puppet had no animation while its window was focused and
showed an idle animation when unfocused): a detour on RVA 0x7288E0 re-applies the last mode 11
library frame on the peer puppet right before the engine's own skeletal render update (comp328
strict pose target rule unchanged); see section 15b and NOTES.md 106.
Build comp328 fixes the comp327 blockers: strict pose target (remote pose only on the peer puppet,
logs `[PP] apply target:` per apply block), the client name scan is no longer aborted by the
watchdog (`[SYNC] name scan ms/wd flag seen`, retry 20 tries), `escan=@3,<id>` filter, cave
in-level accepted by comp102.sh, and the host probe `csstart=<name>` (alias `wake`) for the
cutscene test; hand321.sh honors `CS=1` (implies `CLIENT_FIRST=1`). See run results below and
section 15 for the comp328 log lines.
New in comp326 (also in comp327): kind 2/3 events carry the object name, a client ACK packet (0x07),
a host retry table (32 entries, 1.5 s, 8 tries, 30 s), client dedupe by kind+name+serial, the 45
kind-2 load-burst latches are counted and skipped on the host, and `[END]` log lines print the
chapter 1 end states (log only, no client writes).
If this chat built a newer DLL after this line, use the newer md5. Every script prints the dll
md5 in its first `====` line (`[T]`/`[P]`/`[G]`).

## Pending check 2026-12-22 evening (build comp331, DLL c8051c9e - not run yet)

- Bug (hand332, comp330): the client (instance2, pid 19732) crashed at 16:54:11 with the R6025 pure
  virtual call dialog while both were in the cave at the start. Client log: `[CRASH]` code
  0xC0000005, rip 0, av op 8, av addr 0, rax 0x7FF7A7B002C0 (base + 0x19E02C0 = base-class vtable,
  slot +0x268 is 0), rcx=rdi 0x189CB097720, stack RVA 0x56C5CE (return of `call [rax+0x268]` at
  0x56C5C8 inside 0x56BA50). Host: 0 `[CRASH]`, still running until closed around 17:03. Cause: a
  late kind 0 arg0=2 door-yaw event (k=9, yaw -6814) was popped by `ia_yaw_game_step` and applied
  to a cached InterpActor that had just streamed out / was being destroyed; the old `samp_name_guarded`
  check passed on stale memory. The client list was not rebuilt (GObjects count unchanged) and
  queued yaw items were not dropped on rescan (NOTES.md 108).
- Fix (comp331, DLL `c8051c9e9c4957095f2c68ee66154461`): `ia_actor_live` check before every 0x56BA50
  call and at enqueue; list generation `g_iaSyncGen` + `g_iaSyncGd` (GObjects data pointer) rescan
  trigger; old-generation queue items dropped; `log_write` one atomic append WriteFile per line.
- Next by-hand run (new game, both into the cave) should show: DLL md5 c8051c9e on both instances;
  0 `[CRASH]` lines on both sides; both windows alive through the cutscene and at the cave start;
  `[SYNC] apply ia k/yaw/result` only for live InterpActors; `[SYNC] ia skip dead k: <idx>` or
  `[SYNC] ia skip stale k: <idx>` (and `apply ia bad idx`) instead of a crash if a door event hits a
  dead or old-list actor; `[SYNC] ia list count:` when a list is rebuilt; whole log lines only
  (no merged or split lines). Send both logs if the door stays out of sync or anything crashes.
- Setup: both `ol2_pose_lib.bin` = `5b5ae74a...`; both profile OLEngine.ini `bPauseOnLossOfFocus=FALSE`
  (check before launch); both instances carry `dinput8.dll` md5 `c8051c9e...`.

## Pending check 2026-12-22 (build comp329, DLL d8f56a3f - not run yet)

- Bug (hand329, comp328): Vey saw on both windows the peer character with no animation while that
  window was focused, and an idle animation when the window was out of focus. hand329 logs still
  show the pose target rule clean on both sides (own hero 0, puppet 1, tree own 1, target code 0,
  blocked 0) and families 0/1/3/4/5/6 arriving with applied=1; the client library was a full
  library (air 16, landing 32) at exit. Cause: the game's own per-frame skeletal update of the
  puppet comp (`0x735730` then `0x7288E0`) overwrites the mode 11 library pose while the world
  ticks; when the window loses focus `bPauseOnLossOfFocus=TRUE` pauses the engine update and only
  the mode 11 pose shows (NOTES.md 106). Build comp329 hooks 0x7288E0 and re-applies the last
  library frame for the peer puppet right before the original render update.
- Next pair run (hand321.sh, cave pair) should show, on BOTH windows and in both focus states:
  the peer posed and animating from the library (idle ring / walk / air / landing / crouch /
  crawl); `[PP] render hook: 1` and `[PP] render hook installed at RVA 0x7288E0 (stolen 19)` in
  both logs; `[PP] render fix:` rising in every `[PP]` block; `[PP] applied: 1`; family/frame/
  n following `[RX] remote fam`; target lines `target is own hero: 0`, `target is puppet: 1`,
  `target code: 0`, `tree own: 1`; 0 `[PP] BLOCKED own hero target:`; crash 0/0.
- Setup: both `ol2_pose_lib.bin` = `evidence/comp324_pose_lib.bin` (`5b5ae74a...`; hand329 exit
  libs `aa32ca81`/`d83eb619` overwritten). Both profile OLEngine.ini files had
  `bPauseOnLossOfFocus=TRUE` after hand329 exit (mtime 15:52); they are set back to FALSE (check
  before launch; the comp329 fix works with either value).

## Run results 2026-12-22 second run (build comp328, DLL 60a3614f, monitor 2)

- **#1 comp324 solo (TAG=comp328) - PARTIAL (air n = 13, not 16)** (07:41:40-07:42:57, exit 0,
  crash 0). `[07:42:07] [PL] armed in-level at cave start`; W test moved=1
  (706.73/-8411.74/4496.76 -> 987.34/-8328.18/4123.66); `[07:42:08] [PL] land i:`/`land sum:` rows;
  saved layout bones 0x4B, idle 8, walk 32, run 0, crouch 32, **air 13**, cwalk 32, landing 32;
  `evidence/comp328_pose_lib.bin` md5 `4ebe899fdbdb64d08800978b17da3f2d` (header
  `7 96 75 0 8 32 0 32 13 32 32 0`). The spawn drop 1 s after `armed` captured the landing ring first
  (22 frames) and the ledge fall added 7 air frames; capture logic not changed. Known-good
  comp324 lib (air 16) kept for the pair run.
- **#2 hand321 pair (TAG=hand328, lib 5b5ae74a, DUR=300 POST=30) - PASS (pose target, name scan, keys)**
  (host pid 3536, client pid 8456, 07:44:09-07:51:29, 58 shots, crash 0/0, exit 0).
  - Pose target: host 236 `[PP] apply target:` blocks (235 `target is own hero` lines all 0,
    puppet 1, blocked 0, `tree own: 1`), client 298 blocks (own hero all 0, puppet all 1, tree own
    all 1), 0 BLOCKED. The remote pose is applied only to the peer puppet; the own hero comp and
    the puppet do not share an AnimTreeInstance any more.
  - Keys: client W 2000 -> `[PL] family now: 4` 07:45:30, `cap fam 4`, `saved air n: 0x10`, family 6
    07:45:31; client W 900 / S 1800 / LeftCtrl 2600 / C 150 -> client families 1, 6, 3, 5; host
    `[RX] remote fam` 1, 4, 6, 3, 0, 5; host `[PP] family: 5` 21 lines applied 1; host W 2200 ->
    host families 4, 6, `saved air n: 0x0D`, `cap fam 6 cap n 0x20`; client `[PP] applied: 1`.
  - Name scan / burst: client joined 07:44:43 while loading: 30 x `apply no object, count: 0` (ack
    res 0); host 111 sends, 412 retry resends, 21 resend timeouts, `load burst kind=2 n: 0x2D` 1x,
    ring full 0. Client then 7 x `[SYNC] name scan ms:` 0x11B3..0x1676 (4.5-5.7 s), `wd flag seen:
    1`, `found: 1`, `apply obj:`, `apply call fn: Activated`, `apply done kind: 3` (07:45:08,
    07:46:39/45/50/56, 07:47:02/08), `ack sent res: 0x2` 14x; host `ack result: 0x2` 13x.
  - Watchdog: host `ABORT s=0000001F` x3 (2 RECOVERED, loop running); client `ABORT s=0000000C` x2
    (2 RECOVERED); 0 CRASH; ring full 0.
- **#3 escan filter - PASS** (`escan=@3,0x39F` at 07:46:03/09): `[ES] target id: 0x39F`, single
  line `kind=3 id=927 idhex=0x39F i=174446 obj=0x28456170730 ... name=SeqEvent_Touch
  class=SeqEvent_Touch`, `[ES] shown: 1`, `[ES] target shown: 1`.
- **#4 cutscene (TAG=cs328, CS=1 CSNAME=wake DUR=45 POST=15) - trigger + no_object fallback PASS;
  playback NOT ACHIEVED in the cave map** (client-first worked: `[AM] tap screen` 07:57:2x ->
  armed 07:57:37; host in-level 07:58:10; connected 07:58:16; crash 0/0, exit 0).
  - Host: `[07:58:17] [CS] probe csstart name:` + next line `OLSeqEvent_SpawnedAtCheckpoint_2`,
    `probe csstart queued`; 07:58:18 `[CS] cutscene latch name`, `host send result: 0`, `host start
    dur_ms: 0x9470` (38000), `host hold`, retries 1..3; `host ack res: 0x3` 07:58:23,
    `[EVT] retry acked`, `[CS] host end ms: 0x94CE` (38094) 07:58:55, `host release`.
  - Client: `client start dur_ms: 0x9470`, `input block on`; 5 s name lookup -> `client start count:
    0`, `client fallback reason: no_object`, `apply timeout, finish`, `input block off`, `client end
    res: 0x3`, ack sent res 0x3. No `[END] apply` lines (end-state actors absent in the cave map).
  - Cause: `OLSeqEvent_SpawnedAtCheckpoint_2` and its end-state actors are not live objects in the
    cave-start map (`CP_Crash_CrashSiteToChopper`); the wake-up root belongs to
    `CP_Crash_CrashSiteWakeUp`. #11 playback and #13 gate (`hold kind: 0x4`) need a run from the
    wake-up checkpoint; #12 `csfallback=1` probe not run (the no_object fallback path is proven).
  - Watchdog: client `ABORT s=00000001` x1 (5 s cutscene name scan) + `s=0000000C` x2, all
    recovered; host `s=0000001F` x4, all recovered; 0 CRASH.
- **#5 school gate, [EVR] school compare, door, checkpoint, pickup, module-off - NOT RUN**: no
  school save on disk (SaveData has only Recordings; Continue loads the crash-site cave).
  comp102.sh now accepts cave in-level (`in-level=.. map=cave`) instead of `FAIL no client school`.

## Run results 2026-12-22 (build comp327, DLL 0f52ab2d, monitor 2)

- **#1 comp324 (solo) - PASS** (04:51:37-04:53:00, pid 1652; window on monitor 2 at x=2560;
one supervisor report of x=0 during startup, back on monitor 2 by 04:52:10).
  - Script fixes this turn: the wait loop compared x*100 (`70673`) with cm bounds (`680..735`),
    so it could never break (comp321 ran all 60 waits); it now compares cm. It also accepts the
    cave-start state `0,B,0,0` (seen after the load landing) and the `[PL] armed` line. Key
    sends now focus the game window first (no `-NoFocus`), and a W 2400 ms probe fails the test
    at once if the hero does not move > 20 cm.
  - `[04:52:12] [PL] armed in-level at cave start`; first `[PL] family now: 4` is `[04:52:28]`
    (after armed); no `layout skip`; no `[CRASH]`.
  - Free control: `[T] W test: before=706.73 -8411.74 4496.76 (0,1,0,0,) after=988.20 -8329.89
    4124.64 st=0,1,0,0, moved=1 04:52:39` (the hero fell off the ledge).
  - Air: `[04:52:29] [PL] cap fam: 0x...4`, `[PL] cap n: 0x...10`, `[PL] cap sum: 0xEE560BE0`
    (real, NOT `0x7634FF0D`), `cap speed x10: 0x9E0`. Landing `land i:`/`land sum:` rows
    04:52:28-30; `saved layout bones: 0x4B`, `saved air n: 0x10`, `saved landing n: 0x20`.
  - Library: `evidence/comp324_pose_lib.bin`, md5 `5b5ae74ab33b1428466154373d5497a1`,
    header ints `7 96 75 0`, n[8] = 8,32,0,32,16,32,32,0. No screenshot for #1 (83 s run,
    comp324.sh has no shot step).

- **#2 hand321 (cave pair, live key drive) - PASS for pose / capture / drive** (05:11:30-05:20:52;
  host pid 2444, client pid 12640, both windows x=2560 2421x1392 all run in `hand321_run_sup.log`;
  `[P] crash host=0 client=0`, script exit 0; 68 host + 68 client window shots).
  - `[05:11:54] [PL] armed in-level at cave start`; `[P] ==== hand321 dll=0f52ab2d lib=5b5ae74a`.
  - Client keys (`sendkey.ps1`, every line `fgIsGame=True`): W 2000 @05:13:36 (air + landing),
    W 900 + S 1800 @05:13:58, LeftCtrl 2600 @05:14:22, C 150 @05:14:30 (crawl), C 150 @05:14:49.
    Client `[PL] family now:` 1 @05:14:03, 6 @05:14:05, 5 @05:14:33, 3 @05:14:50.
    Host `[RX] remote fam:` 4/6 @05:14:00-05, 5 @05:14:33, 3 @05:14:50; host `[PP] family: 5` 29 lines.
  - Host keys: W 2200 @05:14:54 (off the ledge) -> `[05:14:57] [PL] cap fam: 0x4`, `cap n: 0x10`,
    `cap sum: 0xF9E41CA2`, `cap speed x10: 0x1E61`; `[05:14:58] cap fam: 0x6`, `cap n: 0x20`,
    `cap sum: 0x787B179F`; `saved walk/crouch/cwalk n: 0x20`, `saved air n: 0x10`, `saved landing n: 0x20`.
  - `[PP] applied:` host 820 lines, client 1085 lines (809 / 1078 with value 1, the rest 0 during
    the load transition); 0 `[PP] layout mismatch`; `[CRASH]` 0 both.
  - Real monitor-2 screenshots: `hand321_screen_01_start.png` (client at cave start: dark rock wall,
    yellow mod overlay top-left), `_02_client_fall`, `_03_client_landed` (same wall, hero not
    visible), `_04_client_walk.png`, `_05_client_crouch.png`, `_07_client_stand.png` (dark hero
    silhouette from behind at the wall + overlay text), `_06_client_crawl.png` (ground-level crawl
    view: rock floor, roots, pebbles, no hero body visible), `_08_host_fall.png` (host view, wall,
    overlay `x0+=913.49 ... z0=4123.97`), `_09_host_landed.png` (host view after landing).
    Key notes: `evidence/hand321_keydrive_notes.txt`; logs `hand321_host_coop.log`,
    `hand321_client_coop.log`, `hand321_timeline.txt`.
  - The second hand321 run (05:04-05:07) had healthy logs but NO key input (the main agent was
    blocked polling helpers); only its `[PP]`/window data was reused, not counted as a pass.

- **#4 Cave burst - PARTIAL: burst skip + name send PASS; client apply FAIL** (05:11 run).
  - Host: `[05:11:54] [EVT] load burst skip kind: 0x2` x3, `[05:12:26] [EVT] load burst kind=2 n: 0x2D`,
    `[05:12:26] [EVT] load burst skipped resend`; `[EVT] latch ring full` 0; no kind 2 sent (by design).
  - Kind 3 by name: host `[EVT] host send name:` + `SeqEvent_Touch` / `OLSeqAct_Tutorial` /
    `OLSeqAct_WaitForSpecialMove` / `OLSeqAct_DisablePrompts` (also `OLSeqAct_ChokePoint` and
    `OLSeqAct_OpenMainMenu` x9 before the client joined); 62 sends + 54 `retry resend` (tries 1..8,
    7 `resend timeout`), 24 `host flush kind: 0x3`, all `host flush result: 0`.
  - Client: 63x `[SYNC] apply event kind: 0x3` + `apply event name:` -> `[SYNC] apply no object,
    count: 0`; 16x `[EVT] ack sent kind: 0x3` `ack sent res: 0x0`; 0 `apply obj:` / `apply call fn` /
    `apply done`; host 16x `[EVT] ack kind: 0x3` `ack result: 0x0` (0 with result `0x2`).
  - Cause (code + log): client name lookup `ev_find_by_name` scans all GObjects (>1 s) in watchdog
    stage 12; at 1000 ms the watchdog sets `g_wdAbort`, the scan returns 0 with `total 0`, and the
    client acks NOT_READY (0). Client log: `[WD] ABORT s=0000000C` 11x (05:12:27, 05:14:57-05:15:12)
    with `STUCK` before each. Every retry repeats the abort; kind 2/3 events never apply on the
    client in comp327. Fix for the next build: resumable scan (index snapshot / continue after
    recover) or run the lookup outside the watchdog stage.
  - Client checkpoint by eye: not verified (no client kind 2/3 apply; screenshots show the cave wall).

- **#5 sgate=400 cave part - PASS (gate open at cave spacing)** (05:11 run, coop.ini sgate=400).
  - At the cave start with both players there (05:12:26-05:13:36): `[GATE] lock state: 0x1`,
    `radius cm: 0x190`, `far dist cm: 0x17` (23 cm), `peers: 0x1`; no hold, no pause.
  - Two lock states 0x2 are not spacing flaps: `[05:12:02]` (client still at the menu/loading,
    `far dist cm: 0x255C` = 9564 cm): host paused (`held ms: 0x5B8E`; `host world resume ... ms:
    0x5AA3`), `[05:12:26] lock state: 0x1`, `release kind: 0x3`, `release id: 0x94`, resume at far
    dist 23 cm; and `[05:13:39]` after the
    deliberate client walk off the ledge (`far dist cm: 0x193` = 403 cm > 400), release 05:14:55.
  - School gate / checkpoint / pickup / door / module-off: see the wd1 / reg runs below.

- **#6 escan=@3 ids - PASS (names tied); id filter broken in comp327** (05:11 run, host at cave start).
  - `escan=@3` at 05:13:08/17: 958 kind 3 objects (`[ES] shown: 0x3BE`), `evidence/es3_ids_run.out`.
    - 0x39F = id 927 -> `SeqEvent_Touch` (class `SeqEvent_Touch`, i=174446, obj 0x22D562A3AA0)
    - 0x186 = id 390 -> `OLSeqAct_DisablePrompts` (i=164862, obj 0x22D4D168200); decimal 186
      (0xBA) is `OLSeqAct_Checkpoint`, so use the hex id.
    - 0x1A9 = id 425 -> `SeqEvent_Touch` (i=164938, obj 0x22D4D24BC90)
  - Filter: `escan=@3,0x39F` (05:16:23) and `escan=@3,0x186` (05:16:45) printed the full list again
    (`shown: 0x3BE`) and 0 `[ES] target id:` lines: `ev_escan` copies `want` only up to `,`
    (`coop_events.c`, `while (... && arg[k] != ',')`), so `want` = `@3` and `wantId` stays -1.
    Fix: parse the id from `arg + 3` (or stop the copy only at whitespace).

- **#3 Watchdog - PARTIAL PASS (host s=0x1F + client s=0x0C recovered; story stage 32 not run)** (05:11 run).
  - Host: `[05:11:37] [WD] ABORT s=0000001F age=000003E8 r=00000001 n=00000185` ->
    `[05:11:38] [WD] RECOVER s: 0x...1F` -> `[05:11:39] [WD] RECOVERED s=0000001F n=00000001 ms=117284703`;
    same triple 4x (05:11:37-54, r=1..4, stage 31 = ia poll). Loop continued: `[WD] ok ... s=00000020`
    to 05:20:52; `[EVT] latch ring full, dropped` 0; `[CRASH]` 0.
  - Client: `[05:12:27] [WD] ABORT s=0000000C age=000003E8 r=00000001 n=00000794` -> `RECOVER s: 0x...0C`
    -> `RECOVERED s=0000000C n=00000001`; 11 aborts s=0x0C (event apply), all recovered, loop alive
    to 05:20:52. But each s=0x0C abort kills the name lookup, so the event apply fails (#4).
  - Stage 32 (`s=0x20`) was not observed; the school story sequence (`comp102.sh`) did not run (below).

- **#5 school gate / checkpoint / pickup / door / module-off - NOT RUN (blocked)**.
  - `TAG=wd1 SGATE=400 bash local/outlast-qa/comp102.sh` (under `supervise.sh`) failed twice before
    the host launch: `[G] client school=0 05:26:36` / `05:36:58` -> `[G] FAIL no client school`,
    script exit 1 (`evidence/wd1_run.out`, `wd1_run.out.stale3`, `wd1_run_sup.log`).
  - The client game was alive on monitor 2 at the title prompt (`[05:35:15] [AM] tap screen x*100:
    0x11414 y*100: 0xFFF32A0B z*100: 0x6D32E`, the same prompt that hand321's client leaves in 8 s).
    The mod auto-taps and 76 real mouse clicks (`click2.ps1`, fgIsGame=True, 16 + 60) did not
    advance it. Real screenshot `evidence/wd1_screen_tap.png` (cave wall + overlay `REMOTEH: no state
    yet | ok [pup: 00 C0 C0 72] [?ONE] wait: game`).
  - Not run: school gate `[G] VERDICT`, `[EVR]` school compare (kind 3 0x3BE / 0xD6, kind 2 0xFE),
    door (`comp76.sh`), checkpoint (part of #7), pickup (`comp251.sh`), module-off (`comm69.sh`).

- **#7 Cutscene (#11-#14) - NOT RUN (no cutscene trigger at this checkpoint; client-first blocked)**.
  - No `[CS]` line in either log of the 05:11 cave run (host or client): the cave start CP is
    `CP_Crash_CrashSiteToChopper`; the wake-up cutscene root `OLSeqEvent_SpawnedAtCheckpoint_2`
    belongs to `CP_Crash_CrashSiteWakeUp` and never latched. `escan=@3` shows a kind 3
    `OLSeqAct_QTEDrivenMatinee` (id 816, i=169108) in the map, but nothing latched it.
  - The old commands use `CS=1`, which the current script ignores: use `CLIENT_FIRST=1` (client
    launches first) and `CSFALLBACK=1` (the script writes `csfallback=1` into the client probe).
  - Client-first cannot start now: the client sits at the title prompt without a host in-level
    (same hang as comp102 above), so #11/#12/#13 could not be exercised. `[END]` has no log lines.
  - Needed: a run from the wake-up checkpoint (or a way to trigger the wake-up chain on the host)
    with the client already in-level; see the cutscene section of NOTES for what to check.

## Rules (all runs)

- Vey frees the PC first. No Outlast2.exe running, other game closed.
- Monitor 2 only. Host = instance1 window. Client = instance2 window. Both at x=2560 y=0, 2421x1392.
- `sr=` off; `wp=` and `lc=` off; `fgonly` only for launch; no input during the recorder.
- Vey's eyes beat the logs. If the screen shows something else, report the screen.
- Only this chat edits, builds and runs scripts. Do not edit, build or start another run while a run is active.
- Every script starts with `taskkill //IM Outlast2.exe //F` and ends by closing both games.
- Run all commands from: `cd <repo root>`
- Logs: host = `local/installs/instance1/Binaries/Win64/outlast2_coop.log`;
  client = `local/installs/instance2/Binaries/Win64/outlast2_coop.log`.
  Scripts copy them to `local/outlast-qa/evidence/<TAG>_*.log`.
- Hex logs: `log_hex` prints `0x` + 16 digits. Values below are shown short (e.g. id 0x186).
  `[SYNC] apply event kind: 0x...3` means kind 3.
- Keep the terminal output of each run in `local/outlast-qa/evidence/<TAG>_run.out` (add
  `2>&1 | tee local/outlast-qa/evidence/<TAG>_run.out`) so fail details are saved.

## 1. comp324 - solo pose library capture

**Purpose:** fresh v7 (75-bone) library with real 16-frame air and real landing; capture is armed
only in-level at the cave start.

**Command:** `bash local/outlast-qa/comp324.sh`

**Duration / Vey:** about 2-3 min, solo, no keys from Vey, ends by itself. Do not touch the PC.

| Where | Look for |
|---|---|
| host log | `[PL] armed in-level at cave start` (once); `[PL] cap fam:` 0x4 then `[PL] cap n:` 0x10 then `[PL] cap sum:`; `[PL] land i:` + `[PL] land sum:` rows after the fall; `[PL] saved layout bones:` 0x4B; `[PL] saved air n:` 0x10 |
| host log | NO `[PL] family now: 4` before the armed line; NO `[PL] layout skip hero bones:`; `[CRASH]` count 0 |
| script output | `[T] PL caps:` block; md5 line of `evidence/comp324_pose_lib.bin`; `od` header ints `7 96 75 0`; `[T] crash=` |

**Pass:** armed line present; air n = 16; air sum is not the old junk `7634FF0D`; landing rows
exist; `evidence/comp324_pose_lib.bin` exists and header shows air n 16; crash 0.

**Fail:** no armed line; air n < 16; `[PL] cap partial air`; layout skip; crash > 0.
**Capture:** `evidence/comp324_coop.log`, `comp324_drive.out`, `comp324_pose_lib.bin`,
`comp324_T*_*.png` (script shots), terminal output to `comp324_run.out`.

## 2. hand321 - two-window hand-driven pose / crawl / air test

**Purpose:** both sides drive the peer body (mode 11 default); real air frames; crawl (family 5);
optional file idle ring. Library = `evidence/comp324_pose_lib.bin` if present, else comp315.

**Command:** `bash local/outlast-qa/hand321.sh` (optional `PLIDLE=1`, `DUR=<recorder s>`, `POST=<s after recorder>`; `TAG=<name>`)

**Duration / Vey:** about 8-10 min default (DUR=360 POST=60); DUR=300 POST=30 is about 7 min.
After the `[VEY]` line (also in `evidence/hand321_vey.txt`):
- Host window (instance1) = the host hero / observer camera. Client window (instance2) = the peer body you move.
- In the CLIENT window: walk the body off the cave-start ledge, stand, walk forward and back,
  hold LeftCtrl (crouch), tap C (crawl). Keep the body in the host camera view.
- Then in the HOST window: walk the host body off the ledge, stand still.
- Press keys only inside the game windows. Do not touch the PC otherwise.

| Where | Look for |
|---|---|
| both logs (comp328) | `[PP] apply target:` block per log block: `[PP] target comp/actor/is own hero: 0/is puppet: 1/target code: 0/own hero comp/own hero actor/own pawn C38`; `[PP] tree own: 1`; NO `[PP] BLOCKED own hero target:`; script summary `[P] [PP] target host: lines=.. blocked=0 own1=0 puppet1=.. treeown0=0` |
| host log | `[PP] applied: 1`; `[PP] family:` 3, 4, 5; `[PP] pose sum:`; `[RX] remote fam:` 5 (crawl); `[PL] armed in-level at cave start`; `[PL] cap fam:` 4 n 16; `[PL] saved air n:` 0x10 |
| client log | `[PP] applied: 1` lines (hand320 had none); `[PP] family:` 5; `[ST]` eyeH about 28 cm (real crawl); `[PL] saved ...` at exit |
| client log (comp328 events) | `[SYNC] name scan ms:` (about 4.5-5.7 s), `name scan wd flag seen: 1`, `name scan found: 1`, `apply obj:`, `apply call fn: Activated`, `apply done kind: 3`, `ack sent res: 0x2`; host `ack result: 0x2` |
| both (PLIDLE=1) | `[PL] idle ring kept from file, mode: 1`; idle `[PP] pose sum` in file set F47454C0 741BD1BE 76E68745 F7B68E67 78E591C5 7A2519A2 7A649EED 7A81ED32 (not F9F18AD6 / 750E04DA) |
| timeline | `hand321_timeline.txt` has `PP` and `PPc` columns; shots `hand321_S###.png` (host) / `hand321_C###.png` (client) |

**Pass:** both logs show `[PP] applied=1`; client `[ST]` row eyeH ~28 and family 5; host `[PP]`
family 5 applied=1; host air sums are real air (not junk); saved air n = 16; no crash; **every
`[PP] apply target:` block on both sides shows `is own hero: 0`, `is puppet: 1`, `target code: 0`,
`tree own: 1`, 0 `[PP] BLOCKED`**; Vey sees the peer body move on both windows and the own hero
stays under local control.

**Fail:** client log has 0 `[PP]` lines; no family 5; air n != 16; `[PP] layout mismatch`;
`[CRASH]` > 0. **Capture:** both `hand321_*_coop.log`, `hand321_timeline.txt`, `hand321_run.out`,
shots, and copy the saved lib to `evidence/hand321_pose_lib.bin`.

## 3. Watchdog story check (comp297-style story sequence)

**Purpose:** show the new watchdog lines when the runtime loop sits in one stage (the 16:19 stall
case); prove the loop yields and continues.

**Commands:**
- Two-window story sequence (main): `TAG=wd1 SGATE=400 bash local/outlast-qa/comp102.sh 2>&1 | tee local/outlast-qa/evidence/wd1_run.out` (~8-9 min, auto).
- Solo corridor replay (same shape as the old 16:19 stall): `TAG=wd297 bash local/outlast-qa/comp297.sh 2>&1 | tee local/outlast-qa/evidence/wd297_run.out` (~2-3 min, solo).

| Where | Look for |
|---|---|
| host log | `[WD] ABORT s=00000020` (32 = flush + host poll), `s=0000001F` (31 = ia poll), `s=00000021` (33 = gate poll); `[WD] SLOW s=` (1/s while slow); `[WD] RECOVER s: 0x...20` and `[WD] RECOVER ms:`; `[WD] RECOVERED s=00000020 n=... ms=...` |
| host log | `[ST]` / `[PH]` / `[COOP]` lines continue after the slow block; `[EVT] latch ring full, dropped` absent; `[EVT] latch id:` one per latch |
| client log | `[WD] ABORT s=0000000C` (12 = event apply) then RECOVER; `s=0000000B` (11 = ia_apply_yaw engine call) is log-only (no recovery, as designed) |
| note | kind 2/3 no longer run `coop_reg_id_of` on the host (name identity); host stage 32 slow now comes from the class scan or state detect |
| script tail | comp102: `[G] PASS? ...` and `[G] VERDICT PASS`; comp297: `[T] crash=0` |

**Pass:** host shows `ABORT` then `RECOVER` + `RECOVERED` for the same stage; loop continues
(later lines in the log); bounded gaps; no ring full; one client apply per event; crash 0; procs 2.
A scan can still run several seconds after `ABORT` (yield is only checked in the scan loops, not in
`coop_reg_id_of`/`ev_find_nth`), so `SLOW` lines before `RECOVER` are normal.

**Fail:** `ABORT` with no `RECOVER` after 10 s (`[WD] STUCK` repeats); many ABORTs in a row on one
stage; ring full; lost event; crash > 0; comp102 `VERDICT FAIL`.
**Capture:** `evidence/wd1_host_instance1_coop.log`, `wd1_client_instance2_coop.log`, `wd1_run.out`
(or `wd297_coop.log`, `wd297_run.out`, `comp297_out.txt`).

## 4. Cave 45-latch burst

**Purpose:** the cave map-load burst (45 kind 2 + 1 kind 3 latches) must stay in the 64 ring, queue
while no peer is connected, flush at JOIN; client applies or logs no-object; ia scan must not repeat
empty scans.

**Command:** `bash local/outlast-qa/hand321.sh 2>&1 | tee local/outlast-qa/evidence/hand321_run.out`
(same cave run as #2; host is in-level before the client joins, so the burst is latched with 0 peers).

| Where | Look for |
|---|---|
| host log | `[EVT] host pe latch kind:` 0x2 (many) and 0x3; `[EVT] load burst skip kind: 0x2` (up to 3) + `skip name:`; end of burst: `[EVT] load burst kind=2 n: 0x2D` (`0x2D` = 45) + `[EVT] load burst skipped resend`; `[EVT] latch ring full, dropped` absent |
| host log (kind 3, e.g. 0x39F) | `[EVT] latch name:` + `latch kind: 0x3` + `latch serial: 0x1`; `[EVT] retry add kind:` / `name:` / `serial:`; `[EVT] host send name:`; if queued: `host queued kind:` + `n:` then `host flush kind:` / `name:`; `[EVT] ack kind:` / `result: 0x2` / `name:` or `[EVT] retry resend kind:` until acked |
| host log | `[EVT] latch ring full, dropped` absent; `[EVT] latch unresolved kind:` absent; `[SYNC] ia list count:` only at GObjects changes, NOT every 300 ms |
| client log | `[SYNC] got event kind: 0x2` lines (if any sent); for kind 3: `[SYNC] got event name:`, `[SYNC] apply event name:`, `apply obj:`, `apply call fn: Activated`, `[SYNC] queue call fn name: Activated`, `[PE] replay done`, `[SYNC] apply done kind/name:`, `[EVR] kind/id/sum`, `[EVT] ack sent kind: 0x3`, `ack sent res: 0x2`, `ack sent result: 0`; if not in cave yet: `apply no object, count: 0`, `apply no object name:`, `ack sent res: 0`, then retries from the host; comp328: `[SYNC] name scan ms:` + `name scan wd flag seen: 1` + `name scan found: 1` (scan is NOT aborted by the watchdog; it takes about 4.5-6 s) |

**Pass:** zero ring-full lines; burst count `load burst kind=2 n: 0x2D` (45); no kind-2 burst events sent
(by design this build); the kind 3 latch sent by name, acked by the client; if the client is not in
the cave it answers NOT_READY and the host retries until timeout; no repeated empty ia scans; no
crash; procs 2. **Note:** the 45 kind-2 events are skipped, so the client checkpoint state after the
cave load must be checked by eye; if it is wrong, the next fix is a single current-checkpoint snapshot.

**Fail:** `latch ring full, dropped`; `host flush result:` not 0; `host queued n:` wraps; client
crash; missing flush at JOIN. **Capture:** `hand321_host_coop.log`, `hand321_client_coop.log`,
`hand321_run.out`, timeline.

## 5. sgate=400 cave run

**Purpose:** new gate radius 400 cm in coop.ini. Cave spacing is 231-267 cm, so the gate must stay
open: no lock flap, no host pause at the cave.

**Command:** `bash local/outlast-qa/hand321.sh` (does not write `sgate`, so ini 400 applies;
comp324 writes `sgate=0` by probe and is solo only).

| Where | Look for |
|---|---|
| host log after join | `[GATE] lock state: 0x1`; `[GATE] far dist cm:` (about 231-267); `[GATE] radius cm: 0x190` (400); `[GATE] peers: 0x1` |
| host log | NO `[GATE] lock state: 0x2`, NO `[GATE] host world pause`, NO `[GATE] hold kind:` at the cave; `[GATE] lock state:` does not flip back and forth |

**Pass:** gate reads open once; no hold, no pause, no flap for the whole cave stay; no crash.

**Fail:** lock state 2 at the cave, any `host world pause` / `hold kind:` at the cave, repeated
lock state changes (hysteresis is not coded, so even one flap is a finding).
**Capture:** `hand321_host_coop.log`, `hand321_client_coop.log`, `hand321_run.out`.
School gate regression is section 7.

## 6. [EVR] sum compare

**Purpose:** compare the log-only world-result sum after replay: `coop_events_replay_done` sums
64 dwords at `obj+0x80..0x17F` after `[PE] replay done` for the last resolved kind 2/3 event.

**Command:** no extra run. Use the logs of #2/#4 (cave, kind 3 id 0x186) and #7 (school, kind 3
0x3BE / 0xD6, kind 2 0xFE). After the run:
`grep -a '\[EVR\]' local/installs/instance1/Binaries/Win64/outlast2_coop.log local/installs/instance2/Binaries/Win64/outlast2_coop.log | tail -20`

| Where | Look for |
|---|---|
| host log | `[EVR] kind: 0x...3` / `0x...2`, `[EVR] id: 0x...`, `[EVR] sum: 0x...` after `[PE] replay done` |
| client log | same three lines after its `[PE] replay done`; `[EVR] read failed` absent |

**Pass:** for one event with the SAME kind and SAME id, the host and client `sum` are equal.
New in build e0d5c8a0: for kind 2/3 the id is the 24-bit FNV-1a hash of the object name (same on
both sides), so same id = same object name.

**Note:** the host local replay is the blocked root call (e.g. Trigger.Touch); the client replays
the latched function (e.g. Activated) on its own object. Compare only same kind/id lines. A mismatch
is a real finding, not a mod error (the mod only logs). **Fail:** no `[EVR]` lines after replay
done; `[EVR] read failed`. **Capture:** both logs with the kind/id/sum lines, run `.out`.

## 7. School gate regression

**Purpose:** with `sgate=400` the school story chain still holds at the corner while the client is
far, pauses the host, then releases when the client is near; checkpoint (kind 2) still follows.

**Command:** `TAG=sg400_gate SGATE=400 bash local/outlast-qa/comp102.sh 2>&1 | tee local/outlast-qa/evidence/sg400_gate_run.out` (~8-9 min, auto; the script writes `sgate=400` by probe).

| Where | Look for |
|---|---|
| host log | `[GATE] lock state: 0x2`, `[GATE] far dist cm:` > 400; `[GATE] block trigger touch obj:`; `[EVT] latch id:` (kind 3); `[GATE] hold kind: 0x3`, `hold id:`; `[GATE] host world pause`; after client near: `[GATE] lock state: 0x1`, `[GATE] release kind: 0x3`, `release send result: 0`, `held ms:`, `[GATE] replay local obj:`, `[GATE] host world resume` |
| host log | `[GATE] hold kind: 0x2` then `[GATE] release checkpoint kind: 0x2`, `release checkpoint send result: 0` |
| client log | `[SYNC] apply event kind: 0x3`, `apply call fn:`, `[PE] replay done`; then `apply event kind: 0x2`, `[PE] replay done`; `apply no object` absent |
| script tail | `[G] PASS? corner_pause=.. resume=.. release_k3=.. client_k3=.. hold_k2=.. release_chk=.. client_k2=.. procs=2` and `[G] VERDICT PASS` |

**Pass:** `[G] VERDICT PASS`; procs 2; no crash; one hold/release per event.
**Fail:** no lock at the corner; no release after the client comes near; VERDICT FAIL (e.g. phase-2
walk pauses early, a known script timing flake); crash.
**Capture:** `sg400_gate_host_instance1_coop.log`, `sg400_gate_client_instance2_coop.log`, run `.out`.

## 8. Door / checkpoint / pickup regression

**Door (InterpActor yaw, kind 0 arg0=2).** This chat sets host `instance1/.../coop.ini` to
`sgate=0` before the run and back to `sgate=400` after (comp76 does not write sgate; with 400 the
gate holds the host at the blue locker door trigger while the client stays at spawn).
Command: `TAG=reg400_door bash local/outlast-qa/comp76.sh 2>&1 | tee local/outlast-qa/evidence/reg400_door_run.out` (~6-7 min).
- Host log: `[SYNC] host ia change k:`, `[SYNC] host ia yaw:`, `[SYNC] host ia send result: 0`.
- Client log: `[SYNC] got event kind: 0x0`, `[SYNC] apply ia k:`, `[SYNC] apply ia result: 0` (about 14 applies);
  NO `[SYNC] ignore door dword event idx:`.
- Pass: at least 10 `apply ia result: 0`, both windows show the blue locker door leaf open, crash 0, procs 2.
- Fail: 0 applies; `apply ia bad idx`; ignore-door-dword lines; crash.
- Capture: `reg400_door_host_instance1_coop.log`, `reg400_door_client_instance2_coop.log`, run `.out`.

**Checkpoint (kind 2).** Covered by #7: host `hold kind: 2`, `release checkpoint kind: 2`,
`release checkpoint send result: 0`, `replay local obj:` (host respawns to school spawn); client
`apply event kind: 2`, `apply call fn: Activated`, `[PE] replay done`, `[EVR] kind 2`. Pass: all
present and client position matches the host respawn (`local x*100: 0x...FD2E85`).

**Pickup (kind 1).** Command: `TAG=reg400_pickup MODE=both bash local/outlast-qa/comp251.sh 2>&1 | tee local/outlast-qa/evidence/reg400_pickup_run.out` (~3-4 min).
- Host log: `[ES] kind=1 ... class=OLCollectiblePickup`, `[EC] queued: 1`, `[EC] host latch: 1`, `[EVT] host pe latch kind: 1`, `[EVT] host send kind: 1`, `host send result: 0`.
- Client log: `[SYNC] got event kind: 1`, `apply event kind: 1`, `apply call fn: Destroy`, `[SYNC] queue call fn name: Destroy`, `[PE] replay done`; `apply no object` absent.
- Pass: script prints `[P] VERDICT PASS`; crash 0; procs 2.
- Fail: `host latch: 0` (class scan race, wait longer and retry), `apply no object`, VERDICT FAIL.
- Capture: `reg400_pickup_host_instance1_coop.log`, `reg400_pickup_client_instance2_coop.log`, run `.out`.

## 9. Module-off run (OL2COOP_EVENTS_OFF=1)

**Purpose:** A/B check that the event module off path still loads and walks without crash.

**Command:** `bash local/outlast-qa/comm69.sh 2>&1 | tee local/outlast-qa/evidence/comm69_run.out`
(~5-6 min, solo; runs ON then OFF, same walk).

| Where | Look for |
|---|---|
| log (OFF run) | `[INIT] event module: 0x0000000000000000`; `[AM] school after ms:` (school reached); walk lines `corridor done` / `wall done` / `turn done`; `[EVT] host pe latch` absent; `[EVT] host send` absent; `[SYNC] apply event` absent; `[CRASH]` 0; `ProcessEvent tick count` rising |
| script output | per mode: `school=1`, `alive=1`, `SURVIVED` (not `CRASHED`); ON run shows `event module: 0x1` and latch/send lines |

**Pass:** both ON and OFF reach school and survive; OFF has 0 event latch/send lines; no crash.
**Fail:** OFF reaches no school; process gone (`CRASHED`); error dialog in the Windows event log.
**Capture:** `evidence/comp69_on_instance1_coop.log`, `comp69_off_instance1_coop.log`, run `.out`.

## 10. New log lines in build e0d5c8a0 (comp326)

- Host: `[EVT] latch name: <name>`, `[EVT] retry add kind/name/serial`, `[EVT] retry resend kind/name/try`,
  `[EVT] ack kind/result/serial/total/name` (`result: 0x2` = APPLIED, then `[EVT] retry acked`),
  `[EVT] resend timeout kind/tries/name`, `[EVT] load burst skip kind/name`, `[EVT] load burst kind=2 n:`,
  `[EVT] load burst skipped resend`.
- Client: `[SYNC] got event serial/name`, `[SYNC] apply event serial/name`, `apply duplicate, already applied`,
  `[SYNC] apply done kind/name`, `[EVT] ack sent kind/res/result/name`.
- Both sides: `[END] who/code/object/cp/hero x*100/y*100/z*100/yaw*100/hide/show/cam` for the three
  chapter 1 cutscene events (see CHAPTER1_EVENTS.md §7.3). Log only: the client is NOT teleported,
  hidden or shown in this build.

## 11. Client cutscene playback, cave wake-up chain (build comp327, DLL 0f52ab2d)

**Purpose:** host starts the cave wake-up cutscene; client starts the same cutscene on its map,
plays it in full (matinee camera, fade, camcorder HUD), then lands on the same end state and
gets input back. Host sends start, client acks; no frame streaming. Story gate `sgate` holds
kind 4 before the start and pauses gameplay sync (no state packets) until the cutscene ends.

**Command:** `TAG=cscave CS=1 bash local/outlast-qa/hand321.sh 2>&1 | tee local/outlast-qa/evidence/cscave_run.out`
(~5-6 min; comp328: `CS=1` implies `CLIENT_FIRST=1` and writes `csstart=${CSNAME:-wake}` to the host
probe after connect, so the script starts the cutscene itself; optional `DUR=45 POST=15` for a short run).
The host probe alias `csstart=wake` = `OLSeqEvent_SpawnedAtCheckpoint_2`; any `k_cutscenes` name works.
Result 2026-12-22 second run (cs328): at the cave-start checkpoint the wake-up root count is 0 on the
client (`client fallback reason: no_object`, res 0x3); the root and its end-state actors are not live
objects in the cave map. #11 playback needs a run from `CP_Crash_CrashSiteWakeUp` (school map) with
the client in-level; the trigger side is proven (`probe csstart` -> latch -> send -> client start ->
fallback -> ack res 0x3 -> `retry acked` -> `host end/release`).
Note: hand321 launches the host first at the cave; if the wake-up cutscene fires 1-2 s after
in-level, before the client joins, the host keeps it in the retry list (1.5 s spacing, 8 tries,
30 s max) so a client that joins inside ~30 s still gets the start. Host keeps it in the retry list (1.5 s spacing, 8 tries,
30 s max) so a client that joins inside ~30 s still gets the start. If the client joins later,
run client-first (comp102 style) or replay.

| Where | Look for |
|---|---|
| host log | `[CS] cutscene latch name: OLSeqEvent_SpawnedAtCheckpoint_2` (or `OLSeqAct_QTEDrivenMatinee_1` / `SeqEvent_RemoteEvent_2`); `[CS] host send name/serial/dur_ms/result: 0`; `[CS] host start name/serial/dur_ms`; `[CS] host hold`; `[CS] host ack name`, `host ack res: 0x1` (queued) then `host ack res: 0x2` (done) or `0x3` (fallback done), `[EVT] retry acked`; `[CS] host end name`, `host end ms`, `host release` |
| host log (gate) | `[GATE] hold kind: 0x4` ... `[GATE] release kind: 0x4`, `release send result: 0` (only when the client is far) |
| client log (start) | `[CS] client start name: OLSeqEvent_SpawnedAtCheckpoint_2`, `client start serial`, `client start dur_ms`; `[CS] input block on`; `[CS] client start obj`, `client start class: OLSeqEvent_SpawnedAtCheckpoint`, `client start fn: Activated`, `client start queued`; `[EVT] ack sent kind: 0x4`, `ack sent res: 0x1`, `ack sent name`; `[PE] replay obj/func`, `[CS] client started name` |
| client log (play + end) | `[CS] client play end name`, `client play ms` (about 38000); `[END] apply code: 0x2`, `apply target hero x*100/y*100/z*100/yaw*100` (52936 / -857396 / 448953 / -14062), `apply obj idx/name/obj` (3 actors + `OLSeqAct_Camcorder_8` + `SeqAct_CameraFade_3`), `apply hide: SkeletalMeshActor_3 InterpActor_1`, `apply show: InterpActor_2`; `apply hero move queued x*100`, `apply hero rot ok: 1`, `apply hidden: 1` x2, `apply hidden: 0`, `apply cam queued: 1`, `apply fade queued: 1`; `[CS] input block off`, `client end name`, `client end ms`, `client end res: 0x2`; `[EVT] ack sent kind: 0x4`, `res: 0x2` |

**Pass:** client window plays the full cutscene by itself (matinee camera, fade, camcorder
overlay); client log has start -> queued -> started -> play end -> apply -> `end res: 0x2`, no
`client fallback` line; host `host release` comes after the cutscene; both heroes end at the
same spot (client x*100 52936, y*100 -857396, z*100 448953, yaw -14062); `input block on` and
`input block off` both present and the client cannot move during the cutscene; crash 0; procs 2.
**Fail:** no `client start`; `client fallback` + `end res: 0x3` (see #12); `apply` lines missing
before `end`; client hero far from host end point; no `input block off`; host never releases;
crash.
**Capture:** `cscave_host_instance1_coop.log`, `cscave_client_instance2_coop.log`, run `.out`.

## 12. Cutscene failsafe: retry and `[END]` fallback

**Purpose:** check the failsafe paths (no ack -> retry; cannot start -> `[END]` apply, not stuck).

**Command (fallback probe):** `TAG=csfail CSFALLBACK=1 CS=1 bash local/outlast-qa/hand321.sh
2>&1 | tee local/outlast-qa/evidence/csfail_run.out` (~5-6 min). The script writes
`anim=11 / plidle=0 / csfallback=1 / tick=cf1` into the client probe file itself, and with `CS=1`
writes `csstart=wake` into the host probe after connect. `CSFALLBACK=1` without `CS=1` only works
when the cutscene starts on its own. Requires the same cutscene trigger as #11.
Result 2026-12-22 second run: the `no_object` fallback path was seen without the probe (cs328:
`client fallback reason: no_object`, `client end res: 0x3`, host `ack res: 0x3`, `retry acked`,
`host end ms: 0x94CE`, `host release`); the `csfallback=1` probe force path was not run.

| Where | Look for |
|---|---|
| client log (probe) | `[CS] force fallback: 0x1`; `client start name`; `input block on`; `client fallback name`, `client fallback reason: probe csfallback`; `[END] apply code: 0x2` + `apply obj` + `apply hero move`/`rot`/`hidden`/`cam`/`fade`; `input block off`; `client end res: 0x3`; `[EVT] ack sent kind: 0x4`, `res: 0x3` |
| host log (probe) | `host send name/serial/dur_ms/result: 0`; `host hold`; `host ack res: 0x3`; `host end name`, `host release` |
| host log (retry) | `[CS] host retry name`, `[CS] host retry try: 0x1`.., `[EVT] retry resend kind: 0x4`; on late ack `host ack res: 0x1`, `[EVT] retry acked`; if no client ack `[EVT] resend timeout kind: 0x4` after 30 s |
| client log (no object) | `client fallback reason: no_object` (with `client start count:`), then the same `[END] apply` lines |

**Pass:** with `csfallback=1` the client does not play the cutscene but runs the `[END]` apply
(teleport to 529.37/-8573.97/4489.53 yaw -140.6, hide `SkeletalMeshActor_3` +
`InterpActor_1`, show `InterpActor_2`, camcorder, fade), acks `res: 0x3`, input block off, host
releases within `dur + 10 s`, no crash, procs 2. Retry case: host repeats the start every ~1.5 s
until the client acks, then stops (`retry acked`).
**Fail:** client fallback without `end`/`input block off` (stuck); host never releases; no retry
lines while the client is absent; crash.
**Capture:** `csfail_host_instance1_coop.log`, `csfail_client_instance2_coop.log`, run `.out`.

## 13. Cutscene gate + gameplay sync pause (`sgate=400`)

**Purpose:** `sgate` holds a cutscene start while the client is far (pauses host like kind 3);
during the cutscene no state packets are streamed on either side; sync resumes after the end.

**Command:** `TAG=csgate SGATE=400 CS=1 bash local/outlast-qa/hand321.sh 2>&1 | tee local/outlast-qa/evidence/csgate_run.out`
(~5-6 min; comp328 `CS=1` writes `csstart=wake` to the host probe after connect). comp102.sh is
school-only and now stops with `map=cave` when there is no school save. Needs the wake-up checkpoint
map for the client to find the root.

| Where | Look for |
|---|---|
| host log | `[GATE] lock state: 0x2`, `[GATE] far dist cm:`; `[CS] cutscene latch name`, `[GATE] hold kind: 0x4`, `[GATE] host world pause`; when client near: `[GATE] lock state: 0x1`, `[GATE] host world resume`, `[GATE] release kind: 0x4`, `release send result: 0`, `held ms:`; then `[CS] host send ... result: 0`, `host hold`, `host ack res: 0x1/0x2`, `host release` |
| client log | `[CS] client start name`, `input block on`, `client start queued`, `client started name`, `client play end name`, `[END] apply ...`, `input block off`, `client end res: 0x2` |
| both | no `[RMT]`/state-apply jump during the hold (sync paused); host `host release` time >= client `client end` time |

**Pass:** gate holds the cutscene start while far, host pauses, release is one send, the
cutscene plays on the client, sync comes back after `host release`; no crash; procs 2.
**Fail:** cutscene starts on the host while the gate is locked; release without send; sync never
comes back; crash; VERDICT FAIL (script phase-2 timing flake is known).
**Capture:** `csgate_host_instance1_coop.log`, `csgate_client_instance2_coop.log`, run `.out`.

## 14. Tie old ids 0x39F / 0x186 / 0x1A9 with `escan=@3` (cave host)

**Purpose:** give names to the three old kind 3 cave ids. Build comp327 `escan=@3` lists all
kind 3 objects (cap 4096, no 64 cap) with the same GObjects-order `id` as `coop_reg_id_of`, logs
`idhex=`, and filters one id.

**Command (cave host, after in-level):**
`printf 'escan=@3\ntick=es1' > local/installs/instance1/Binaries/Win64/ol2_probe_cmd.txt`
then for one id: `printf 'escan=@3,0x39F\ntick=es2' > local/installs/instance1/Binaries/Win64/ol2_probe_cmd.txt`
(also `0x186`, `0x1A9`; decimals 927, 390, 425). Repeat at cave start, shelf landing, upper ledge.

| Where | Look for |
|---|---|
| host log (full list) | `[ES] kind=3 id=<n> idhex=0x<hex> i=... obj=... name=<obj> class=<cls>` (one line per kind 3 object); `[ES] shown:`; `[ES] items:`, `[ES] checkpoints:`, `[ES] triggers:`, `[ES] cutscenes:` |
| host log (filter) | `[ES] target id: 0x39f` (or 0x186/0x1a9); one matching line with `name=`; `[ES] target shown: 1`; when absent: `[ES] target not found`; comp328 verified: `escan=@3,0x39F` -> `[ES] shown: 1`, `id=927 ... name=SeqEvent_Touch` |

**Pass:** id 927 (0x39F), 390 (0x186), 425 (0x1A9) each print a real object name at the cave
moment they were latched; write the names into CHAPTER1_EVENTS.md §7.2.
**Fail:** `[ES] target not found` (id count differs at that moment; call right after the latch,
ids shift as actors spawn/destroy); `[ES] tables not ready` (too early).
**Capture:** a `[ES]` excerpt in `evidence/es3_ids_run.out`.

## 15. New log lines in build comp328 (DLL 60a3614f)

- Both sides pose: `[PP] apply target:` block per log block: `[PP] target comp:`, `target actor:`,
  `target is own hero:` (0), `target is puppet:` (1), `target code:` (0 = peer puppet ok), `own hero
  comp:`, `own hero actor:`, `own pawn C38:`; `[PP] BLOCKED own hero target:` (codes 2 no puppet
  comp, 3 comp == own hero comp, 4 no puppet actor, 5 actor == g_sampHero, 6 actor == ctrl pawn,
  7 actor not SkeletalMeshActor, 8 comp not in actor, 9 puppet bone arrays alias the own hero);
  `[PP] tree own:` (1 = puppet own AnimTreeInstance ticked); `[PP] tree own missing, tick tree
  kept:`; `[ANI] own inst:`, `[ANI] hero inst:`; `[PUP] target comp/actor/is own hero/is puppet`;
  `[PUP] own inst equaled hero tree: dropped`; `[PUP] actor rejected (not a peer puppet):`.
- Client events: `[SYNC] name scan ms:`, `name scan wd flag seen:`, `name scan kind:`, `name scan
  found:`, `name scan count:`, `name scan name:` (the name is written on its own next log line:
  every log_write call adds the timestamp header).
- Cutscene probe (host): `[CS] probe csstart name:`, `[CS] probe csstart queued:`, `[CS] probe
  csstart bad args`, `[CS] probe csstart unknown name:`.
- Auto menu: `[AM] tap screen done ms:`, `[AM] tap screen done x*100:`, `[AM] tap screen done z*100:`
  (only when the hero position leaves the tap box; the cave start area is inside the box, so it does
  not appear in cave runs).
- Note: log lines from different threads can interleave (each log_write does three WriteFile calls);
  count with `awk '{print $NF}' | sort | uniq -c`, not merged-line greps.

## 15b. New log lines in build comp329 (DLL d8f56a3f)

- Both sides at startup: `[PP] render hook installed at RVA 0x7288E0 (stolen 19)` and
  `[PP] render hook: 1` (1 = installed; 2 = prologue mismatch, skipped; 3 = trampoline alloc
  failed; 4 = VirtualProtect failed; 0/absent = vanilla or not installed).
- Both sides per `[PP]` log block: `[PP] render fix:` = number of library frame re-applies done by
  `Hook_PupRender` before the engine render update 0x7288E0 (includes the hook's own mode 11 call;
  it must rise). A rising value with `[PP] target is own hero: 0`, `target is puppet: 1`, `target
  code: 0`, `tree own: 1` and `[PP] applied: 1` means the fix is active. A
  `[PP] render hook prologue mismatch, skipped` line means the detour was NOT installed.

## 16. New log lines in build comp327 (DLL 0f52ab2d)

- Host: `[CS] cutscene latch name:`, `[CS] host send name/serial/dur_ms/result:`, `[CS] host start name/serial/dur_ms`,
  `[CS] host hold`, `[CS] host retry name/try`, `[CS] host ack name/res/serial`, `[CS] host end name/ms`, `[CS] host release`.
- Client: `[CS] client start name/serial/dur_ms`, `client start obj/class/fn`, `client start queued`,
  `client started name`, `client play end name/ms`, `client fallback name/reason`, `client end name/ms/res`,
  `client busy, ignore name:`, `client unknown name:`, `[CS] force fallback:`, `[CS] force input obj/idx`,
  `[CS] input block on/off`.
- Client end-state apply: `[END] apply code/target hero x*100/y*100/z*100/yaw*100/hide/show`,
  `[END] apply obj idx/name/obj` (hideA, hideB, showA, camcorder, fade), `apply hero move queued x*100`,
  `apply hero rot ok`, `apply hidden/obj`, `apply cam queued`, `apply fade queued`, `apply act timeout`.
- `[ES]` scan: `idhex=`, `[ES] cutscenes:`, `[ES] target id:`, `[ES] target shown:`, `[ES] target not found`.

## Still needs a real run (short list, updated 2026-12-22 second run)

Done in the 2026-12-22 second run (build comp328, results at the top): #2 hand321 pose target +
name scan + keys (PASS), #3 `escan=@3,<id>` filter (PASS), #4 cutscene trigger `csstart=wake` +
`no_object` fallback + ack/release (PASS; playback needs the wake-up map), #1 comp324 (PARTIAL:
air n = 13), watchdog recovery in both runs (PASS).

0. hand329 peer animation (comp329): pair run in the cave; while a window is focused AND while it is
   unfocused, the peer puppet must show the library pose (idle ring, walk stride, air/landing,
   crouch/crawl) with `[PP] render hook: 1`, rising `[PP] render fix:`, `[PP] applied: 1`, own hero
   0, puppet 1, tree own 1, blocked 0 on both sides (NOTES.md 106).
1. School save missing: SaveData has only Recordings and Continue loads the crash-site cave. With a
   school save/checkpoint: run comp102 school gate (`[G] VERDICT`), [EVR] school compare (kind 3
   0x3BE / 0xD6, kind 2 0xFE), door (`comp76.sh`), checkpoint, pickup (`comp251.sh`), module-off
   (`comm69.sh`).
2. Cutscene #11 playback: run from `CP_Crash_CrashSiteWakeUp` (school map) with the client in-level
   and `CS=1` (writes `csstart=wake`); expect client start -> queued -> started -> play end ->
   `[END]` apply -> `end res: 0x2`, input block on/off, end state match, host release. #13 gate:
   same map with the client far -> `[GATE] hold kind: 0x4` + host pause + release; #12 probe:
   `CSFALLBACK=1 CS=1` -> `[CS] force fallback: 1` -> `client fallback reason: probe csfallback`.
3. comp324 air frames: arm only after the first landing (the spawn drop right after `armed` took the
   landing ring; air reached 13 of 16). Capture logic unchanged so far.
4. Optional: narrow the AutoMenuThread tap box to the real prompt radius (it covers the whole cave
   start area, so the injected LMB keeps toggling there).
5. Late-join current-checkpoint snapshot; incremental kind->obj table; tab crash log fields;
   checkpoint state by eye after the skipped kind-2 burst.
