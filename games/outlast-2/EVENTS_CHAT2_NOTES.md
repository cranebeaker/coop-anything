# Outlast 2 co-op - world events module (items, checkpoints, story triggers)

Written 2026-12-19 by the second chat. New files only; no existing file was edited.
No game process, build directory, `local\installs`, or `local\build_out2` was touched.
Nothing is committed or pushed.

## New files

| File | Purpose |
|---|---|
| `src/coop_events.h` | API for registry, host detection, client apply, probe console |
| `src/coop_events.c` | Implementation, freestanding (no CRT), reuses proxy helpers with `extern` |
| `EVENTS_CHAT2_NOTES.md` | This file: integration steps, probe commands, test plan, open checks |

`coop_events.c` uses only these symbols from `dinput8proxy.c` (declared `extern`):
`g_gobjData`, `g_gobjNum`, `g_gnameData`, `g_gnameNum`, `names2_load_globals`,
`safe_read_bytes`, `safe_write_bytes`, `pc_obj_name_guarded`, `pc_find`, `pc_parse_num`,
`str_contains_ci`, `log_write`, `log_hex`, `log_hex_bytes`, `pd_str`, `pd_int`, `pd_hex`,
`memcpy` (already non-static), and the ProcessEvent replay slot
`g_gtPeReq`, `g_gtPeObj`, `g_gtPeFunc`, `g_gtPeIdx`, `g_gtPeUseParms`.

## What the module does

1. **Registry** (`coop_reg_resolve`, `coop_reg_id_of`, `coop_reg_count`)
   - Scans `GObjects` with guarded reads, reads object name (`+0x50` FName) and class name
     (`+0x58`). Skips `Default__*`. Lists objects by kind in GObjects order, so index
     `actorId` in the event matches the same object on host and client (proven pattern:
     InterpActor `k=35` was identical on both sides in comp60).
   - Class table (first match wins):
     - kind 1 item: `OLBatteriesPickupFactory`, `OLBandagesPickupFactory`,
       `OLCollectiblePickup`, `OLGameplayItemPickup`
     - kind 2 checkpoint: `OLSeqEvent_ApplyCheckpointState`,
       `OLSeqEvent_SpawnedAtCheckpoint`, any object named `CP_*`
     - kind 3 story trigger: class prefix `OLSeqEvent_`, class prefix `OLSeqAct_`,
       object name prefix `Story` (checkpoint classes are checked first, so they stay kind 2)
2. **Host detection** (`coop_events_host_poll`, `coop_events_on_process_event`)
   - State poll: reads a dword at the offset set with `coop_events_set_offset(kind, off)`
     (default 0 = off) for every object of the kind, keeps a baseline per kind/id, and on
     change fills a `CoopWorldEvent` (`arg0` = low byte of the new value).
   - ProcessEvent latch: called from `Hook_ProcessEvent` on the host. For checkpoint /
     story objects it latches calls to `Activated`, `Touch`, `Trigger`, or names containing
     `Checkpoint` / `Story`. The next `coop_events_host_poll` returns it with `arg0 = 1`.
3. **Client apply** (`coop_events_apply`)
   - Resolves `actorId` to the local object with the same kind and index.
   - First writes the state dword at the configured offset (items: `arg0 ? 1 : 0`).
   - Only if `coop_events_set_call(1)` is on: queues a ProcessEvent call through the
     existing replay slot (`g_gtPeReq`), after finding the UFunction by name and owner
     class in `GObjects` (no guessed addresses). Items try `SetHidden`, `Pickup`,
     `Destroy`, `Deactivate`; checkpoint/story try `Activated`, `Trigger`, `Touch`.
   - Otherwise logs `[SYNC] apply skipped (state offset / function unverified)` and does
     not write.

## What is known and what still must be verified on the game

| Kind | Known from NOTES.md | NOT verified (stays off until checked) |
|---|---|---|
| Item | Classes and `+0x88` location (section 22.2, 27.4); `OLSeqEvent_Pickup` / `SeqEvent_PickupStatusChange` exist; actor flags `+0xF0..+0x104` readable via `fl=` | The "picked up" / hidden byte or dword on the pickup object. No pickup was ever taken (items sit at z~-2297, corridor is z~-19998). The hidden bit was not found in `+0xF0..+0x104` (comp26: same values for hero and static actor). Battery-level field was not read in the notes. |
| Checkpoint | `OLSeqEvent_ApplyCheckpointState` (42), `OLSeqEvent_SpawnedAtCheckpoint` (38), `CP_School_LockerStart`, `CP_School_DeadJessica` exist with locations (section 22.3) | Any state/index field on those objects. comp52 snapshot of 4 `OLSeqEvent_ApplyCheckpointState` closed vs open: 0 dwords differ. |
| Story trigger | Door chain pattern: `Trigger::Touch -> SeqEvent_Touch::Activated -> SeqAct_Interp::Activated -> MatineeActor -> InterpActor` (section 40.3); `Activated` is a SequenceOp UFunction and `pef=` replay works (zero-parm calls had no visible effect, comp47/54) | Which checkpoint/story object receives `Activated` at the event, and whether zero-parm replay triggers it. Event kind 3 currently relies only on the ProcessEvent latch. |

## Integration steps for `dinput8proxy.c` and `build.bat` (exact lines)

1. `src/build.bat`: add one source line after `"%SRC_DIR%coop_interp.c" ^`:
   ```bat
   "%SRC_DIR%coop_events.c" ^
   ```
2. `src/dinput8proxy.c`, after `#include "coop_relay.h"`:
   ```c
   #include "coop_events.h"
   ```
3. Remove the `static` keyword (declaration only, no other change) from these existing
   declarations so `coop_events.c` can link them:
   - `log_write`, `log_hex`, `log_hex_bytes`
   - `str_contains_ci`
   - `g_gobjData`, `g_gobjNum`, `g_gnameData`, `g_gnameNum`
   - `names2_load_globals`
   - `safe_read_bytes`, `safe_write_bytes`
   - `pc_find`, `pc_parse_num`, `pc_obj_name_guarded`
   - `pd_str`, `pd_int`, `pd_hex`
   - `g_gtPeReq`, `g_gtPeObj`, `g_gtPeFunc`, `g_gtPeIdx`, `g_gtPeUseParms`
   (Leave `memcpy` as is; it is already non-static.)
4. In `probe_console()`, directly after the `ev=` line:
   ```c
           coop_events_console(buf);
   ```
   This adds the probe commands `escan=`, `estate=`, `ediff=`, `ecall=`, `eapply=`,
   `eoff=`, `ecallon=` (syntax below).
5. In `coop_sink()`, inside the `else if (hdr->type == COOP_PKT_WORLD_EVENT ...)` block,
   after the existing `if (ev->kind == 0 && ev->arg0 == 1)` and
   `if (ev->kind == 0 && ev->arg0 == 2)` blocks:
   ```c
           if (ev->kind >= 1 && ev->kind <= 3) coop_events_apply(ev);
   ```
6. In `Hook_ProcessEvent()`, after `g_processEventCount++;`:
   ```c
       coop_events_on_process_event(pObject, pFunction);
   ```
   (It returns at once unless `g_coopRole == 1` host.)
7. In `CoopRuntimeThread()`, after `label_create();`:
   ```c
       coop_events_set_role(isHost ? 1 : 2);
   ```
8. In `CoopRuntimeThread()` host branch, right after the `ia_sync_poll();` call block:
   ```c
           if (isHost && g_processEventCount >= 100 && g_imageBase && (lastSyncPoll == 0 || now - lastSyncPoll >= 300)) {
               lastSyncPoll = now;
               CoopWorldEvent wev;
               if (coop_events_host_poll(&wev)) {
                   int r = coop_relay_send_event(&g_relay, &wev);
                   log_hex("[EVT] host send kind: ", (uintptr_t)wev.kind);
                   log_hex("[EVT] host send id: ", (uintptr_t)wev.actorId);
                   log_hex("[EVT] host send arg0: ", (uintptr_t)wev.arg0);
                   log_hex("[EVT] host send result: ", (uintptr_t)r);
               }
           }
   ```
   `coop_relay_send_event` fills the packet header; `coop_events_host_poll` leaves header
   bytes unset, so do not call it with a non-zeroed event that is sent without
   `coop_relay_send_event`.

## Probe commands (paste into `ol2_probe_cmd.txt`, one command per file write)

Same style as `mv=` / `ev=`; handled by `coop_events_console(buf)`:

| Command | What it logs |
|---|---|
| `escan=<class substring or @kind>` e.g. `escan=OLBatteriesPickupFactory`, `escan=@2` | `[ES] kind=<k> id=<id> i=<gobj idx> obj=0x.. x*100=.. y*100=.. z*100=.. name=.. class=..`, then counts per kind. `id` is the value to put in `ev=` / `eapply=` `actorId`. |
| `estate=0xOBJ` | `[EST]` name/class, flag dwords `+0xF0..+0x10C`, bytes `+0x80..+0x17F` (8 lines), current offsets per kind. |
| `ediff=<label>` | Snapshots first `0x200` bytes of every watched object (kind 1-3, max 48). Call once with `ediff=A`, act in game, call again with `ediff=A`: logs `[ED] kind/id/obj/off/old/new` for up to 8 changed dwords per object and `[ED] changed=<n>`. |
| `ecall=0xOBJ,<fnname>` | Finds UFunction `<fnname>` on the object's class (or Actor/SequenceOp/SequenceEvent) in GObjects, queues it on the game thread via the existing ProcessEvent replay path. Logs `[EC] queued: 1/0`. |
| `eapply=<kind>,<id>,<arg0>,<arg1>,<extra*100>` | Runs the client apply locally without network; logs `[SYNC] apply ...` and `[EA] apply result`. |
| `eoff=<kind>,0xOFF` | Sets the state dword offset for kind 1/2/3 at runtime (0 = off, default). Logs `[EO] kind/offset`. |
| `ecallon=<0|1>` | Allows/prefers queued ProcessEvent calls in apply (default 0). |

The existing `ev=kind,actorId,arg0,arg1,extra*100` command still sends a raw event; use
`ev=1,<id>,1,0,0` / `ev=2,<id>,1,0,0` / `ev=3,<id>,1,0,0` for a network test.

## Test plan (one comp script, when the game is free)

Prereqs: build with the integration above, deploy to both instances as usual, log at
`<instance>\Binaries\Win64\outlast2_coop.log`.

### Offline (no game)

1. Compile check of the new module (done here): `cl /c coop_events.c` succeeds with `/W3`.
2. Compile + link the DLL with `build.bat` (main chat).

### Solo host, school corridor (probe console, `OL2COOP_ROLE=host OL2COOP_PROBE_MS=30000`)

3. `escan=@1`, `escan=@2`, `escan=@3` (or `escan=OLBatteriesPickupFactory`): expect
   zero or more `[ES]` lines; counts show what is loaded in the corridor. This checks
   the registry/class table on real objects (checkpoint `CP_*` / `OLSeqEvent_*` exist).
4. `ediff=A` -> walk W (or `mv=` steps) -> `ediff=A`: expect `[ED] objects=.. changed=0`
   in the corridor (ambient timers may show a few dwords; note which). Repeat `ediff=B`
   around a pickup or checkpoint once the story reaches one.
5. Find a pickup object with location: `sweep=pickup` then `escane=...` -> take
   `estate=0x<obj>` before and after a pickup, and `ediff=`; pick the dword/byte that
   flips once (e.g. `0 -> 1` or `1 -> 2`). Verify it stays changed after the item
   disappears.
6. Set that offset for the test without rebuild: `eoff=1,0x<off>`, then `ev=1,<id>,1,0,0`
   as a host with a client joined. Check host log `[SYNC] host send result: 0x0`, client
   log `[SYNC] apply event kind: 1`, `[SYNC] apply state off/val`, and the item hidden in
   the client window (client frame shot).
7. Repeat 5-6 for checkpoint: `escan=@2` -> `estate=` / `ediff=` of
   `OLSeqEvent_ApplyCheckpointState` / `CP_School_*` when the checkpoint fires. If no
   state field exists, enable the ProcessEvent path with `ecallon=1` and test
   `eapply=2,<id>,1,0,0` / `ecall=0x<obj>,Activated` on the client; check the log
   `[SYNC] queue call` and whether the checkpoint HUD/save appears.
8. Story trigger: with the host ProcessEvent latch, walk through a story trigger;
   host log must show `[EVT] host pe latch kind: 3`, `[EVT] host send kind: 0x3`, and the
   client `[SYNC] apply event kind: 3`.

### Two-instance (`coop_two.sh`, host + client in school)

9. Both side `escan=@1` (etc.) and compare the `[ES] id/name/class` order: the same id
   must map to the same object name/class on both copies (same GObjects order).
10. Host `eapply=...` is local only; host `ev=...` sends over UDP -> client apply. Check
    `[COOP]`/`[SYNC]` lines and the client label `sync I/C/T` counters (`g_syncEv[]`
    increments in `coop_sink` for every received event, even when apply is skipped).
11. Confirm no `[SYNC] apply` crash and no game-thread stall; confirm the existing door
    sync (`ia_sync_poll`, kind 0 arg0 2) still works untouched.

## Open checks summary

- Item picked-up/hidden field (and whether the object disappears or only changes state).
- Checkpoint state field or the exact ProcessEvent function/parms that fires a checkpoint.
- Story trigger class list (the current prefixes are a guess from the SequenceEvent /
  SequenceAction naming in the notes) and whether the latch fires on the right objects.
- `memcpy` extern in `coop_events.c` relies on the proxy's global `memcpy` definition.
