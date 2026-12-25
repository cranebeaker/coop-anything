# Outlast 2 - Co-op Research and Development Notes

Game slug: `outlast-2`  
Session: 2026-10-21  
Target: Campaign co-op for Outlast 2  

---

## 1. Game Identity (Rule 5)

| Field | Value | Source |
|---|---|---|
| Title | Outlast 2 | Steam Store / AppManifest |
| Store | Steam | `appmanifest_414700.acf` |
| Steam AppID | `414700` | `appmanifest_414700.acf` |
| Steam Build ID | `2601375` | `appmanifest_414700.acf` |
| Depot ID | `414701` (Manifest: `4849578644945068180`) | `appmanifest_414700.acf` |
| Internal Build Info | `timestampForBVT=2018-03-12_14.00.00`, `changelistBuiltFrom=72352`, `engineVersion=17517` | `Binaries\build.properties` |
| Main Executable | `<game dir>\Binaries\Win64\Outlast2.exe` (36,192,256 bytes) | File system check |
| Main Executable SHA-256 | `F7993204F4A865AAE46473A7B5AF59D6D0F1F8DD134158157CD95AA726554107` | PowerShell `Get-FileHash` |
| Engine | Unreal Engine 3 (custom UE3.5, 64-bit DirectX 11) | Engine config & headers |
| OS | Windows 64-bit | Platform binaries |

---

## 2. Phase 0 - Triage

### Answers to Triage Questions (`playbook/triage.md`)

1. **Which exact game?**  
   Outlast 2 (2017), developed and published by Red Barrels. Tested build: Steam 64-bit release build 2601375 (March 12, 2018 update).

2. **Is it already done?**  
   **No.**  
   - `DIRECTORY.md`: No entry for Outlast or Outlast 2.
   - `games/`: No folder for `outlast` or `outlast-2`.
   - Issue / PR tracker in `cranebeaker/coop-anything`: No mentions of Outlast 2.
   - Community modding ecosystem (Nexus Mods, GitHub, ModDB): No public co-op mod exists for Outlast 2.

3. **Which engine?**  
   Unreal Engine 3 (specifically custom UE3.5). The game compiles 64-bit code using PhysX, APEX, Wwise, and DirectX 11. Assets are stored in cooked packages (`.upk`) and texture cache files (`.tfc`) located in `OLGame\CookedPCConsole`.

4. **How much source is available?**  
   Closed binary only. Script source is not shipped in plain text, but compiled UnrealScript bytecode is embedded in the cooked packages (`Core.upk`, `Engine.upk`, `OLGame.upk`, `GameFramework.upk`, `IpDrv.upk`). Packages can be inspected using UE Explorer / UPK Explorer / UModel.

5. **Does the engine have multiplayer?**  
   The shipping game is strictly single-player. However, because it runs on Unreal Engine 3:
   - Underlying UE3 replication classes (`UNetDriver`, `UNetConnection`, `UPackageMap`, `UChannel`, `IpDrv.TcpNetDriver`) are compiled into `Outlast2.exe` and present in `IpDrv.upk`.
   - `OnlineSubsystemSteamworks.upk` and `steam_api64.dll` are included.
   - However, gameplay levels (`Crash_Persistent.udk`, `School_Persistent.udk`, etc.) and Kismet logic were authored without replication properties. A native listen-server connection does not replicate single-player sequence events, Matinee cutscenes, or door/hiding spots out of the box.

6. **Shipping and Anti-Cheat Check:**  
   Outlast 2 has no anti-cheat software (no EAC, BattlEye, or Denuvo on the latest Steam build). The mod can ship completely separately as an injectable DLL or proxy DLL without redistributing any copyrighted game assets or executables.

### Path Decision

- Since no existing co-op mod exists for Outlast 2, this is a **Build from Zero** project (`coop-build-from-zero`) catalogued as a directory gap.
- We leverage the proven architecture established by the Outlast 1 community mod (`OpenOL` / `OpenOL-Relay`), adapting it to Outlast 2's 64-bit UE3.5 engine.

---

## 3. Phase 1 - Research & Evidence

### Search Log (`searched:`)

- **Nexus Mods (`nexusmods.com/outlast2`):** Examined all 40+ available mods. Only found graphical reshades, camera mods, and a debug trainer menu (`O2menu` by Pyraciste using `O2Inject.exe`). No multiplayer or co-op mods.
- **GitHub (`site:github.com`):**
  - `"Outlast 2" coop OR multiplayer`: 0 functional co-op projects. Found personal configuration notes and an experimental vision controller.
  - Sibling game research (`"Outlast" coop OR multiplayer`): Found **`ShyKiss/OpenOL`** and **`ShyKiss/OpenOL-Relay`**, as well as speedrun tracking tools by Heawikk (`OutlastMP`).
- **Reddit & Steam Community:** Community threads repeatedly confirm Outlast 2 has never received a functional co-op mod due to the complexity of synchronizing single-player UnrealScript events and cutscenes.
- **Official Multiplayer:** Red Barrels subsequently developed ***The Outlast Trials*** (Unreal Engine 4) specifically for co-op horror.

### Reference Architecture: ShyKiss/OpenOL (Outlast 1)

`OpenOL` achieved multiplayer for the first Outlast using a two-tier approach:
1. **In-Game Client Hooks / UnrealScript Injection:** Injected custom script hooks into `OLGame.upk` / `Engine.upk` to read player position/orientation, spawn remote puppets, intercept door activations, enemy attacks, and trigger volumes.
2. **Dedicated UDP Relay (`OpenOL-Relay`):** A lightweight server maintaining rooms and state snapshots (`relay.db`). It relays high-frequency player movement packets and low-frequency reliable state events (doors opened, pickups collected, enemy states).

---

## 4. Technical Architecture for Outlast 2 Co-op

### 4.1 Injection & Hook Point
- **Hook Method:** Proxy DLL using a native system dependency in `Binaries\Win64` (such as `d3dcompiler_46.dll`, `dxgi.dll`, or `xinput1_3.dll`).
- **Engine Detour:** Hook `UObject::ProcessEvent` using MinHook.
  - Standard UE3 signature:
    ```cpp
    void __fastcall hkProcessEvent(UObject* pCallingObject, UFunction* pFunction, void* pParms, void* pResult);
    ```
  - Intercepting `ProcessEvent` provides full visibility into engine ticks (`PlayerTick`, `Tick`), movement execution, user interactions (`Use`, `Interact`), weapon/camcorder usage, and damage events.
  - Find `GObjects` and `GNames` via pattern scan or RVA offset to query all active actors in the level.

### 4.2 Remote Player Representation (Puppets)
- In Outlast 2, the protagonist is Blake Langermann (`OLHero` subclass of `OLPawn` / `APawn`).
- **Spawning:** Remote players are spawned as puppet `OLHero` or custom pawn actors with AI controller and local input bindings stripped.
- **Mesh & Animations:** Replicate skeleton, mesh, head pitch, movement animations, and camcorder holding state.
- **Camera / Night Vision / Mic:** Sync whether the remote player has night vision active or the directional microphone extended (visual and audio cues).

### 4.3 Authority Model
- **Host Authoritative:** The host instance simulates:
  - Enemy AI (`OLBot` / `OLEnemyPawn`) and pathfinding.
  - Enemy chase music, aggression, and attack targets.
  - Door states (open, closed, locked, barricaded).
  - Batteries and bandage pickups.
- **Client Autonomous:** Each client simulates their own local physics, stamina, and camera movement, broadcasting their transform, crouch/slide/swim state to the host at 20–30 Hz.
- **Damage / Death:** Host determines enemy attacks and hit registration. If a client is attacked, the host synchronizes the struggle/execution sequence.

### 4.4 Story & Level Streaming
- Outlast 2 relies heavily on streaming levels (e.g. `VSlice1_Persistent`, `Crash_Persistent`, `School_Persistent`) and Kismet trigger volumes.
- Checkpoints and streaming transitions (`X_Checkpoints.upk`) must be coordinated by the host:
  - Host triggers a transition -> broadcasts barrier packet to clients -> clients load streaming sublevel -> resumes when all clients acknowledge ready.

---

## 5. Directory and Documentation Updates
- Add entry for Outlast 2 to `data/directory.yaml` as an documented gap (`kind: gap`, `status: none`) with full search history.
- Add entry for Outlast 1 (`ShyKiss/OpenOL`) as an existing reference mod for the engine family.
- Regenerate `DIRECTORY.md` using `python tools/build_directory.py`.
- Create `games/outlast-2/README.md` following `templates/game.md`.

---

## 6. Runtime Hook Validation (2026-10-24, isolated install)

> **Superseded by §8 and §9.** The hook target in this section is the wrong function. Kept as a
> record. The `local/` scripts it names are gone, and the vendored `minhook/` folder, the unused
> `main.cpp` and the probe and spawn scaffolding were removed on 2026-12-24 (see git history).

### 6.1 Test setup
- Isolated install under test: `local/installs/instance1` (Outlast 2 build 2601375, exe SHA-256 `F7993204...54107`).
- Proxy DLL source: `games/outlast-2/src/dinput8proxy.c` (+ `win_min.h`, `dinput8proxy.def`, vendored `minhook/`), built by `games/outlast-2/src/build.bat` into the isolated install's `Binaries\Win64\dinput8.dll`.
- Live launchers: `local/run_test_client.ps1` (25s), `local/run_long_test.ps1` (was 90s -> 180s -> 300s -> 420s), `local/diag_test.ps1` (60s + process liveness check).

### 6.2 Findings (2026-10-24)

- **Hook install: 3/3 live runs OK.** Log sequence on every run:
  - `[INIT] Outlast 2 Co-op Proxy DLL (dinput8.dll) attached.`
  - `[HOOK] Target function address: 0x...4DA80`
  - `[HOOK] Prologue bytes verified: 48 8B C4 48 89.`
  - `[HOOK SUCCESS] ProcessEvent hooked with 14-byte 64-bit absolute jump!`
- **Hook target validated statically** via `local/analyze_pdata.py` against the exe:
  - `.pdata` RUNTIME_FUNCTION containing RVA `0x4DA80`: Begin=`0x4DA80`, End=`0x4DDAC`, Size=812 bytes.
  - Prologue bytes at target: `48 8B C4 48 89 50 10 56 57 41 54 41 56 41 57 ...` (`mov rax,rsp; mov [rax+10h],rdx; push r15...`).
  - Stolen-region boundary lands cleanly after `push r15` (byte +15), so 15-byte trampoline copy + `jmp [rip+0]` back to +15 is instruction-aligned.
- **`ProcessEvent` interception: 0 calls observed** across live windows of 90 s, 180 s, 300 s and 420 s after hook install. The first-call log line (`[HOOK] *** FIRST ProcessEvent call intercepted successfully! ***`) never fired.
- **Process liveness (60 s diag run):** process RUNNING, 96 threads, ~30 s CPU / 60 s, working set ~1.7 GB -> engine was alive and busy (loading/streaming), not crashed, not hung at a hard exit.

### 6.3 Interpretation / open questions
- `UObject::ProcessEvent` dispatch may simply not occur until gameplay phase (post menu / post intro), or only for UFUNCTION-bound calls.
- Engine busy-ness (CPU + 1.7 GB working set) is consistent with cooked-package streaming, not with a dead hook.
- Next step: extend live window past menu/intro, and/or instrument with a longer baseline before concluding the hook is wrong.

### 6.4 Next steps
- Re-run isolated test client with a longer window (e.g. 600 s) to try to catch first dispatch.
- If still no dispatch: hook earlier in boot (e.g. `UEngine` tick) or verify entry path.
- Once first call is captured, proceed to `GObjects`/`GNames` world-actor dump and puppet spawning (`games/outlast-2/src/dinput8proxy.c` hook now logs object/function pointers + 32-byte headers on first call; rebuilt and redeployed 2026-10-24).

### 6.5 Capture enhancements (2026-10-24)
- Added `log_hex_bytes()` helper and extended first-call logging to dump object + function header bytes.
- Rebuilt via `games/outlast-2/src/build.bat`; redeployed to `local/installs/instance1\Binaries\Win64\dinput8.dll`.
- Re-validated in live run: hook install still clean (prologue OK, jump OK, no crash).

### 6.6 Phase 3 prep (2026-10-24)
- Added world actor dump / puppet spawn scaffolding to `games/outlast-2/src/dinput8proxy.c`:
  - Co-op phase state (`g_coopPhase`: solo/host/client), hero object, 8 remote puppet slots.
  - `LogActorContext()` helper (object pointer + 32-byte header dump).
  - `DumpWorldActorsNow()` and `RequestRemotePuppetSpawn()` stubs; global UObject array
    accessor (GObject/GNames) and engine spawn path still need runtime resolution.
- Rebuilt and re-validated in isolated install; still no ProcessEvent capture.

### 6.7 Capture attempts log (2026-10-24)
- Live runs with progressively extended windows (25s / 60s / 90s / 180s / 300s / 420s) and two
  build revisions (context-capture build, phase-3 build): hook install clean every time,
  first-call capture never fired.
- Process liveness: alive, CPU-active (33-34s CPU/60s), ~96 threads, ~1.7GB working set -
  engine running/loading, not crashed.

---

## 7. Sync Design (Phase 3 - capture-gated wiring)

Written 2026-10-24 while first ProcessEvent capture is pending. Design is based on the
OpenOL (Outlast 1) host-authoritative puppet model. Packet definitions live in
`games/outlast-2/src/coop_protocol.h` (compiled into the proxy DLL).

### 7.1 Authority flow

- **Host authoritative:** enemy AI (`OLBot` / `OLEnemyPawn`), door states, item/battery
  pickups, checkpoints & streaming level barriers, story/Kismet events, damage and
  struggle/execution sequences. Host relays each client's state to the others.
- **Client autonomous:** local pawn physics, camera, stamina; broadcasts own state at
  20–30 Hz (`COOP_TICK_RATE = 25 Hz`) over unreliable UDP; receives relayed state for
  remote puppets and host-authored world state.
- **Reliable:** world events (doors, story flags, checkpoints), see §7.12. Enemies and hits: §7.14.

### 7.2 Puppet state schema (`CoopPlayerState`)

| Field | Type | Notes |
|---|---|---|
| `slot` | u8 | remote player id 0–7, host-assigned on JOIN |
| `flags` | u8 | crouch / prone / slide / swim / dive / sprint / dead / camcorder raised |
| `misc` | u8 | night vision, mic extended, bleeding, bandage, interacting |
| `stamina` | u8 | 0–100 |
| `pos[3]` | float | world position (UE3 coords) |
| `vel[3]` | float | velocity for interpolation / prediction |
| `yaw`,`pitch` | float | rotation + head/camera pitch |
| `seq` | u32 | monotonic per sender, for ordering and interpolation |

Interpolation: hold 100–150 ms of buffered state, interpolate pos/vel, snap rotation.

### 7.3 Relay packet design

- Header: `magic ('OL' 0x4F4C)` + `version` + `type` + `seq` (all little-endian, packed).
- Types: `0x01 PLAYER_STATE` (unreliable, 25 Hz), `0x02 WORLD_EVENT` (reliable, §7.12),
  `0x03 EVENT_ACK`, `0x04 ENEMY_STATE` (not used yet), `0x05 JOIN` (repeated at 1 Hz, doubles
  as keep-alive), `0x06 JOIN_ACK` (slot or "full"), `0x07 LEAVE`,
  `0x04 ENEMY_STATE`, `0x08 MESSAGE` and `0x09 MESSAGE_ACK` (§7.14). Protocol version 6 (also raised when the rules change, so that different builds refuse each other).
- Transport: single UDP socket to relay (OpenOL-Relay pattern) or direct Steam
  P2P/Spacewar relay (per `playbook/networking-steam-spacewar.md`).

### 7.4 Gating items (pending capture)

- Resolve `GObject`/`GNames` accessors from first captured `ProcessEvent` context.
- Wire `DumpWorldActorsNow()` to the real actor array; resolve engine spawn path for
  `RequestRemotePuppetSpawn()`.
- Bind `NextLocalState()` fill to the local `OLHero` pawn state.

### 7.5 Offline protocol tests (2026-10-24)

- Command: `games/outlast-2/tests/run.bat` (freestanding build, `/NODEFAULTLIB`, same
  environment as the proxy DLL; no CRT headers available in this VS install).
- Asserts: packed wire sizes (`8/44/16/12/12` bytes), field offsets, big-endian-free
  round-trip (player state + world event), single-bit flag/misc invariants, distinct
  packet type ids, protocol constants.
- Result: **PASS - 5 check groups** (2026-10-24).

### 7.6 UDP transport + loopback tests (2026-10-24)

- `games/outlast-2/src/coop_net.h/.c`: freestanding UDP transport over ws2_32 imports
  (no CRT/SDK headers), API: `coop_net_init/shutdown`, `coop_net_open` (bind, ephemeral
  port support), `coop_net_send`, `coop_net_recv` (timeout), `coop_net_local_port`,
  `coop_net_close`. `ws2_32.def` generates the import lib.
- `games/outlast-2/tests/net_loopback_test.c`: proves packet flow without the game -
  (1) self send/receive of a `CoopPlayerState`, (2) two-socket client→host delivery with
  source-address check, (3) receive timeout behavior.
- Result: **PASS - 3 check groups** (2026-10-24).
- Gotcha found by a hang: Windows `SO_RCVTIMEO` takes a `DWORD` in milliseconds, not a
  POSIX `struct timeval`; fixed in `coop_net_recv`.
- Proxy DLL build now compiles `coop_net.c` and links `ws2_32.lib` (inert until wired).

### 7.7 Relay session layer + unit tests (2026-10-24)

- `games/outlast-2/src/coop_session.h/.c`: pure relay logic, no sockets and no game code.
  - join/leave: `coop_session_add` (returns existing slot for a known address), `find`,
    `remove`; slots `0..COOP_MAX_PLAYERS-1`, freed slots are reused.
  - liveness: `touch` + `expire(now, timeout)` with wraparound-safe `now - last_seen`
    arithmetic (time is injected, so tests are deterministic).
  - fan-out: `relay_targets(sender_slot, ...)` never returns the sender's own address.
  - late join: `update_state` stores each player's last `CoopPlayerState`;
    `snapshot(exclude_slot, ...)` returns them for the joining client.
- `games/outlast-2/tests/session_test.c`: 5 groups - join/find/duplicate join,
  capacity + slot reuse, touch/expire, relay fan-out targets, late-join snapshot
  (including the output cap and "joined but no state yet" case).
- Result: **PASS - 5 check groups** (2026-10-24), alongside the existing protocol (5)
  and UDP loopback (3) groups: `games/outlast-2/tests/run.bat`.
- Proxy DLL build now compiles `coop_session.c` as well (inert until wired).

### 7.8 Relay pump + end-to-end UDP tests (2026-10-24)

- `games/outlast-2/src/coop_relay.h/.c`: ties `coop_net` to `coop_session`.
  - host: `pump(now_ms)` receives up to 32 packets per call, validates framing, tracks
    players, relays state/events to the others, answers `JOIN` with a late-join snapshot,
    and expires players silent for `COOP_RELAY_TIMEOUT_MS` (5 s).
  - client: `join`, `send_state`, `send_event`, `pump`; every accepted packet goes to a
    sink callback (`CoopRelaySink`, gets the raw packet, source address and slot).
  - authority detail: the host rewrites a `PLAYER_STATE` sender's `slot` byte to the
    host-assigned slot, so a client cannot impersonate another player.
  - stats counters (`rx_packets`, `rx_invalid`, `rx_unknown`, `rx_full`, `tx_relay`,
    `tx_snapshot`, `expired`) for QA assertions and in-game logging.
- `coop_protocol.h`: added `coop_packet_size()` and `coop_packet_validate()`
  (exact-length, magic/version/type checks).
- `games/outlast-2/tests/relay_test.c`: real UDP loopback, real host + two clients -
  (1) join, state relay, late-join snapshot of earlier state, (2) host-controlled slot
  assignment against a lying sender, (3) packets from an address that never joined are
  ignored, (4) malformed packets (magic / version / type / length) rejected,
  (5) silent player expiry at the timeout boundary.
- Result: **PASS - 5 check groups** (2026-10-24). All suites: protocol 5 + UDP loopback 3
  + session 5 + relay 5 = **18 groups** via `games/outlast-2/tests/run.bat`.
- Freestanding build note: test frames over 4 KB pull in `__chkstk` from the CRT, so the
  relay test keeps its `TestNet` fixture `static` (`.bss`) instead of on the stack.
- Proxy DLL build now compiles `coop_relay.c` as well (inert until wired).
- Live validation (2026-10-24): the rebuilt DLL with the transport + session + relay
  linked in installs cleanly in the isolated install - prologue verified, 14-byte jump
  applied, process alive (~31 s CPU / 95 threads over the run), no crash. First
  `ProcessEvent` capture is still the open gate (see §6).

### 7.9 Puppet interpolation + fake-network tests (2026-10-24)

- `games/outlast-2/src/coop_interp.h/.c`: remote-puppet playback, no game code.
  - per-slot jitter buffer of 8 snapshots, sorted by arrival time; playback runs
    `COOP_INTERP_DELAY_MS` (100 ms) behind the newest arrival so one late packet does
    not stutter the puppet;
  - position/velocity lerped between the two bracketing snapshots, yaw/pitch along the
    shortest arc (`wrap180`), discrete flags/stamina taken from the older snapshot so
    they do not flicker mid-blend;
  - before the oldest snapshot it holds the oldest; after the newest it extrapolates on
    the last velocity for at most `COOP_INTERP_MAX_EXTRAP_MS` (150 ms) and then holds;
  - a step larger than `COOP_INTERP_TELEPORT_DIST` (800 UE3 units ≈ 8 m) snaps to the
    newer snapshot (streaming load, scripted move) instead of sliding through geometry;
  - stale/duplicate/out-of-order seq are rejected, so playback never rewinds.
- `games/outlast-2/tests/interp_test.c`: 6 groups - lerp + playback delay, stale/reorder
  rejection, loss gaps + extrapolation cap, teleport snapping, shortest-arc angles, and a
  scripted lossy/reordered fake network (25 Hz sender, every 3rd packet dropped, pair
  swaps, duplicates, 0-10 ms jitter) asserting no NaN, no rewind, bounded per-frame step
  and that the puppet tracks the sender to the end of the run.
- Result: **PASS - 6 check groups** (2026-10-24). All suites: protocol 5 + UDP loopback 3
  + session 5 + relay 5 + interp 6 = **24 groups** via `games/outlast-2/tests/run.bat`.
- Test-data bug found on the first run: the fake network timestamped packets by their
  index in the *surviving* array instead of their 25 Hz send time, which made the
  simulated sender appear to move at 1.5x speed and tripped the per-frame step bound.
  Recv times now come from the tick's send time.
- `coop_interp.c` defines `_fltused` (float use in a `/NODEFAULTLIB` DLL).
- Proxy DLL build now compiles `coop_interp.c` as well (inert until wired).
- Live validation (2026-10-24): the rebuilt DLL with transport + session + relay +
  interpolation linked in installs cleanly - prologue verified, jump applied, process
  alive (~33 s CPU / 95 threads over the run), no crash.

### 7.10 Review and fixes (2026-12-24)

A review reproduced these bugs in §7.6 to §7.9. All are fixed, each with a test that fails when
the fix is removed:

- **One packet could hang the game.** A yaw of infinity made `wrap180` loop forever. The
  validator now rejects NaN, infinite and absurd floats, and `wrap180` no longer loops.
- **Frozen puppets for late joiners.** Snapshots carried the host's own seq, so live states
  looked old. They now keep the sender's seq.
- **Frozen puppets after a slot was reused.** A player silent for 2 s is forgotten, which also
  removes the puppet of someone who left.
- **Silent join failures.** The client repeats `JOIN` every second and the host answers with
  `JOIN_ACK`, which covers a lost join, a full session, being dropped, and a dead host.
- **Bad datagrams blocked good ones.** An oversized packet or a "port closed" notice counted as
  "queue empty". After a long host hitch that dropped live players.
- **Receiving stalled the game thread** for 1 to 2 ms per frame. The socket is non-blocking now.
- **Clients could send host-only packets, and strangers could write to clients.** Both dropped.
- **The host's own player shared slot 0 with the first client.** Slot 0 is now the host's, so a
  session is the host plus 7 clients.
- Also: clock wraparound, senders above 80 Hz, reordered states on the host, restart after stop.

Still open: no resend for world events, level barriers or enemy state; no room password (events and
password came later: §7.12, §7.13); never run over a real network or inside the game.

`tests/run.bat` now builds with `/O2` like the DLL. Result: **PASS, 32 groups** (protocol 4, UDP 4,
session 5, relay 10, interpolation 9).

### 7.11 Connected to the game code (2026-12-24)

`src/coop_game.c` joins the relay and interpolation to the game through six callbacks, and
`dinput8proxy.c` implements them (find the hero, spawn, move and destroy a puppet). It ticks from
the ProcessEvent hook, at most once per 16 ms clock step. Set the first three to turn it on:

| Variable | Host | Client |
|---|---|---|
| `COOP_ROLE` | `host` | `client` |
| `COOP_ADDRESS` | own address to listen on (`0.0.0.0` = every adapter) | the host's IPv4 address |
| `COOP_PORT` | UDP port | the same port |
| `COOP_PASSWORD` | optional, up to 63 characters (§7.13) | the same |

- A puppet is removed after 2 s without states (crash, level load), or at once on a `LEAVE` (§7.12).
- Only position, velocity, yaw, pitch, crouched and "dead" are sent.

`tests/coop_game_test.c` runs a host and a client over loopback with fake games. `tests/run.bat`:
**PASS, 37 groups**. Two real copies: §16.4. NOT TESTED: `DestroyActor` on a puppet.

### 7.12 Reliable world events, leaving, level id (2026-12-24)

`src/coop_events.c` holds what changed; `coop_relay.c` delivers it. The game code uses one call,
`coop_game_send_event`, and one callback, `apply` (`coop_game.h`).

- Kinds: door (id from `coop_door_id(DoorGuid)`, open ratio, locked, broken and which way), story
  flag (list index, on/off), checkpoint (list index).
- Every packet repeats all unacknowledged events (up to 16), so any packet that arrives repairs
  the loss before it. Each player gets each event once, in order, except its own.
- If two players change the same thing at once, the host's order wins, and a player whose change
  was made without seeing the other's gets its own back so that all copies agree.
- Late joiners, and players more than 256 events behind, get the current state (`catch_up` = 1)
  instead of the history. Live events only start after that, so no checkpoint is skipped live.
- `apply` may answer "not now" (loading): the event is offered again and later ones wait.
- The host's own game takes changes from the same list as everybody else. While it is loading or in
  the main menu, the others' changes and revives still reach each other; it catches up afterwards.
- A guest cannot take the checkpoint back (an old save), only the host can (`COOP_CHECKPOINT_BACK`).
  Late joiners get the host's.
- A player who takes over a slot, or returns to it, gets everything done from it before. Without
  that, a door it changed while catching up could stay different.
- Another version of the mod: the host logs it and answers with a bare header, and the client then
  says so. Copies older than this only see no answer. Keep the header and JOIN_ACK's number as they are.
- Player states carry a level id (hash of the map's name). Puppets show only in the same level.

`tests/coop_events_test.c`: a host and three clients behind proxies that drop, duplicate, delay and
reorder packets (up to 25% loss each way).
`tests/revive_net_test.c`: the revive rules on that same network: everybody revives everybody at 20%
loss, nobody left, and (once `COOP_REVIVE_GRACE_MS` exists) 2 to 4 s without the helper, the one who
is down, or the host.

NOT TESTED in the game: the level id, and world events (no door, story or checkpoint code yet).
Limits: an event whose ack was lost just before a dropped connection can arrive twice after the
reconnect. The state table holds 512 different things; changes beyond that reach connected
players but not late joiners.

### 7.13 Session password and review fixes (2026-12-24)

Password (`src/coop_auth.c`, Windows' own cryptography): the host answers a JOIN with a challenge
made for that address and session. The client returns HMAC-SHA256 over the challenge and its nonce,
with a key made from the password (PBKDF2, 100,000 rounds). A wrong one logs `wrong password`.

- Protects against: strangers joining, reading the password off the network, and using a recorded
  JOIN from another address or in a later session.
- Does NOT protect against: guessing a short password offline from recorded traffic, or forging
  packets from a player's address, because nothing after the JOIN is encrypted or signed. The client
  gets no proof of who the host is. A VPN covers these. The settings file holds it in plain text.

Fixed after a review, each with a test that fails without the fix:

- A client dropped a live host when only the JOIN answers were lost. Any host packet counts now.
- A player whose packet numbers restarted stayed frozen for good; now for at most 2 s.
- Positions are limited to +/-262144 and speed to 5000 per axis; extrapolation stays in the world.
  The sender slows a faster hero down to the limit instead of being ignored.
- A puppet stands still when packets stop, instead of walking on the spot.
- A puppet the game destroys comes back after 1 s, not on the next frame.
- Joining players no longer get states older than 2 s, and a client never shows its own puppet.

`tests/run.bat`: **PASS, 55 groups**. The password was NOT TESTED in the game or between two PCs.

### 7.14 Enemies and hits on the network (2026-12-24)

- **Enemies**, host to clients, 15 times a second, not resent. The host's game lists up to 32
  (`read_enemies`), sent 16 per packet (592 bytes at most). Clients get them through `enemies` with
  the same 100 ms delay, teleport and silence rules as players.
- An enemy disappears when a complete list comes without it. Half a list removes nothing, because
  the other half may be lost. An empty list is sent too. Clients in another level get no calls.
- **Hits** (`coop_game_send_message`, `message`), host to one client or all: resent until
  acknowledged, once, in order. They have their own queue, so a client that joins later, or was
  dropped, never gets old ones, and world events that wait do not hold them up.
- Fixed on the way: a late packet from a host that had said goodbye froze everything from the next
  host for 2 s. A client without a connection now ignores player and enemy states.
- **Reviving** uses world event kind 4. The host refuses one about someone other than its sender.

`tests/run.bat`: **PASS, 61 groups**; enemies and hits over 20 to 25% loss with reordering.
NOT TESTED in the game. A client more than 256 hits behind loses the waiting ones.

---

## 8. Hook target was wrong: RVA 0x4DA80 is not `UObject::ProcessEvent` (2026-12-23)

Static evidence from the pinned exe (SHA-256 `F7993204...54107`), no live run needed.
Files under `local/` are git-ignored and not in this repo.
Scripts: `local/peprobe.py`, `local/findpe.py` (stdlib-only PE walkers; parse section
table, `.pdata` bounds, absolute 64-bit pointers in `.rdata`, and `E8 rel32` call sites).

### 8.1 Observation

- **Absolute 64-bit pointers to `imagebase+0x4DA80` anywhere in the image: 0.**
- Direct `E8` call sites to `0x4DA80`: **11**.
- Function size from `.pdata`: 812 bytes.

### 8.2 Derived

`UObject::ProcessEvent` is declared `virtual` on `UObject` in UE3, so its address must
appear in the `UObject` vtable and, inherited, in the vtable of every `UObject`-derived
class - this image has ~2015 such vtables. Zero pointer references is therefore not a
"hook is fine but dispatch has not started yet" result: **`0x4DA80` cannot be a virtual
function at all**, so it is not `ProcessEvent`. Its 11 direct call sites and 812-byte
body fit a small helper that the engine happens not to call during a boot-to-menu run,
which is exactly the observed behaviour in §6: hook installs cleanly, prologue verifies,
jump applies, and the first-call log never fires across windows up to 420 s.

This supersedes the interpretation in §6.3 (the hook was not waiting on gameplay phase)
and the first two "next steps" in §6.4 (longer windows cannot help).

### 8.3 Candidate for the real `ProcessEvent` (wrong, see §9)

`0xC4750`: appears **2015 times** in `.rdata` (once per `UObject`-derived vtable),
consistently at slot 75 of a 98-slot vtable family, 2378 bytes, `/GS` cookie, and
performs a **dynamic stack allocation** (`sub rsp, r*`) - the signature of
`ProcessEvent`'s `appAlloca` of `Function->ParmsSize` for the parameter frame.

Caveat before anyone hooks it: UE3's `AActor` is expected to override `ProcessEvent`,
which would make the `UObject` version appear in *fewer* than all 2015 vtables. A count
of exactly 2015 means this slot is never overridden, so slot 75 may be a different
non-overridden virtual. Vtable run detection in `local/vtables.py` could not separate
adjacent vtables in packed `.rdata`, so the per-slot override check is unfinished.

### 8.4 Recommended change of approach (not needed after §9)

Rather than keep guessing a UnrealScript dispatch address, take a hook point that is
trivially resolvable at runtime: **`IDXGISwapChain::Present`** (the game is 64-bit
D3D11). It is reached through the swap chain's own vtable, so it needs no RVA and no
pattern scan, it fires once per presented frame, and it gives the per-frame heartbeat
the sync stack in §7 actually needs. Resolve `GObjects`/`GNames` from inside that
heartbeat instead of from a first `ProcessEvent` capture.

### 8.5 Environment note (fixed in §12)

`games/outlast-2/src/build.bat` hard-codes the `vcvarsall.bat` path of the machine the
earlier work was done on. It should locate the toolchain via
`vswhere` instead of a fixed path.

### 8.6 Status (toolchain since installed, §12)

- Isolated test install created: `local/installs/instance1` (1468 files, 24.96 GB,
  exe SHA-256 re-verified after copy). Owner's install untouched.
- No DLL rebuilt and no live run this session: no C toolchain is installed on this
  machine (no `cl`, `clang`, `clang-cl`, `gcc`; no Visual Studio, Build Tools or LLVM).

---

## 9. `UObject::ProcessEvent` found and intercepted live (2026-12-23)

**The §6 gate is open.** RVA `0x76FB0` is `UObject::ProcessEvent`; the hook now fires.

### 9.1 How the address was established (static, OBSERVED)

Vtable segmentation by pointer runs (§8.3) could not separate adjacent vtables in packed
`.rdata`. Replacing it with an authoritative method - scan `.text` for RIP-relative
`lea reg,[rip+disp]` whose target holds a `.text` pointer and is followed within 20 bytes
by a `mov [reg],reg` store, i.e. the vtable-pointer store in each constructor - yields
about 5,080 real vtable bases with no merging. The `UObject` family is **2015 vtables sharing
slots 0..76**, so `UObject` has exactly 77 virtuals.

Slot 68 (`call qword ptr [rax+0x220]`) across those 2015 vtables:

| Occupant | Count | What it is |
|---|---|---|
| `0x76FB0` | 1687 | `UObject::ProcessEvent` |
| `0x39D870` | 328 | `AActor::ProcessEvent` (the override) |

1687 + 328 = 2015, the split an `AActor` override produces. Slots 53, 58, 71, 72 and 76 show
the same split, so it only narrows the choice; slot 68 is identified by its body and by the
override's tail jump. `0x39D870` is a ~0x56-byte leaf with no `.pdata` entry. It forwards only
if the world's first actor has bit `0x100` set at `+0x4A0`, or the actor has ObjectFlags bit 9
set, and the global at `0x02080BE8` is zero. That matches UE3's `(bBegunPlay ||
RF_ClassDefaultObject) && !GIsGarbageCollecting` (names derived). It then **tail-jumps to
`0x76FB0`** (`E9` at `+0x4F`). So hooking `0x76FB0` covers actors too, except actor events
before play begins, which never arrive.

Body corroboration at `0x76FB0` (1009 bytes per `.pdata`, `/GS`): tests
`FunctionFlags & 0x400` (FUNC_Native) at `[r*+0xD8]`, reads PropertiesSize at `[rdi+0x90]`,
does `add eax,7 / and rcx,~7 / __chkstk / sub rsp,rax` (the `appAlloca` of the parameter
frame), builds an `FFrame` with Node=Function and Object=this, and dispatches.

**`0xC4750` (the §8.3 candidate) is wrong**: it sits at slot 75 with one occupant in all
2015 vtables - never overridden - and its body tests `FUNC_Exec (0x200)` and parses text
into a parameter frame. It is `CallFunctionByNameWithArguments` (console exec). Its
`alloca` is exactly why it looked plausible. Guarding against this is why the hook now
verifies all 17 prologue bytes instead of 5: the old wrong target passed a 5-byte check.

### 9.2 Live result (OBSERVED, isolated install)

```
[HOOK] Target function address: 0x00007FF6471C6FB0
[HOOK] Prologue verified: all 17 bytes of UObject::ProcessEvent.
[HOOK SUCCESS] UObject::ProcessEvent hooked (14-byte absolute jump, 17 bytes stolen).
[HOOK] *** FIRST ProcessEvent call intercepted successfully! ***
[HOOK] ProcessEvent tick count: 0x0000000000041EB0
```

First interception **5 s** after hook install; at least 270,000 calls in ~72 s, and 1,010,000
in 98 s in a later run booted with a map name; no crash. Compare §6: zero calls in 420 s on the wrong address.

Prologue stolen is 17 bytes (five pushes + `sub rsp,0C0h`), all position-independent, so
it relocates into the trampoline unchanged; 10 bytes would not fit the 14-byte jump, and
bytes 14..16 are NOP-padded.

### 9.3 Fixed en route

`log_hex_bytes()` emitted **one character per byte** (`'0'+byte`, or `'A'+byte-10` above
9), so every value over `0x0F` printed as garbage - which is why the first captured
object header in §6.5 looked like noise. Now two hex digits per byte, with a length clamp.

---

## 10. Engine globals confirmed at runtime (2026-12-23)

Found statically from access patterns (not position or frequency), then **confirmed in
the running game** through the §9 hook. Both are 16-byte `{void* Data; INT Num; INT Max}`
headers in the zero-on-disk `.bss` tail of `.data`, 0x48 apart.

| Global | Type | Data RVA | Num | Max |
|---|---|---|---|---|
| `GNames` | `TArray<FNameEntry*>` | `0x021E2D80` | `+0x8` | `+0xC` |
| `GObjects` | `TArray<UObject*>` | `0x021E2DC8` | `+0x8` | `+0xC` |

**GNames is a flat `TArray`, not chunked**: none of the ~170 referencing instructions shows a
second indirection or a `>>16`/`&0xFFFF` chunk split.

Live readings during engine startup, at the first `ProcessEvent` call:

```
[GLOBALS] GNames.Num   : 0xF365    (62309)      GNames.Max   : 0x12268  (74856)
[GLOBALS] GObjects.Num : 0x1FE10   (130576)     GObjects.Max : 0x2AF90  (175504)
[GLOBALS] GNames[0] = None
[GLOBALS] CONFIRMED: GNames[0] == "None".
```

`GNames[0] == "None"` is EName 0 in every UE3 build and is the decisive check; `Num <= Max`
holds for both and both `Data` pointers are live heap allocations.

Derived `FNameEntry` layout: `+0x00` QWORD flags, `+0x08` INT index (**bit 0 set = wide
string**), `+0x0C` 8 bytes unexamined, `+0x14` NUL-terminated chars (wide iff index&1).
Other offsets read off this exe's code: `UObject::Class +0x58`, `ObjectFlags +0x18`,
`UFunction::FunctionFlags +0xD8`, `PropertiesSize +0x90`. **This build only** - all of
these are read from code, not from a header.

### 10.1 `UObject`'s own FName offset (resolved in §13: `+0x50`)

A brute-force probe (try each 4-byte slot in `+0x20..+0x80` as a name index, keep the
ones that resolve to printable names) returns **too many hits to be conclusive** - with
62309 names, most small integers resolve to something. Candidates appearing on both the
object and its class: `+0x24`, `+0x4C`, `+0x50`, `+0x5C`, `+0x64`. Settling it needs a
cross-object test over many `GObjects` entries - the right offset is the one that yields
distinct sensible names for most objects - which is now easy because `GObjects` is
confirmed. Not guessed, left open.

### 10.2 Secondary lead (confirmed statically in §14)

`0x0219C390` is GWorld-shaped (object read at `+0x88`/`+0x200`/`+0x188`); unverified, and
probably the next thing to confirm for actor enumeration.

### 10.3 Two traps recorded for other UE3 games

- Pure access-frequency ranking finds **neither** table. `0x02099AB0/B8` looks exactly
  like a `TArray` by position but is a 64-bit Lo/Hi pointer-range check, and
  `0x021E46E0/E8/F0` is a bump allocator (`add base,size; cmp limit; cmovbe`).
- Validate each candidate instruction's source RVA against `.pdata` function bounds: a
  naive displacement histogram's top entries can have **zero** sources inside any
  function - they are decodes of displacement bytes, not code.

---

## 11. Cooked package format and the player class layout (2026-12-23)

`OLGame\CookedPCConsole\*.upk` is readable. Stdlib-only reader in `local/upk.py`, with a
from-scratch `lzo1x_decompress_safe` port in `local/lzo1x.py`; self-check
`python -I local/test_upk.py` passes (4 packages, tables and LZO blocks consistent).

Container differences from stock UE3 (OBSERVED, independently re-verified):

| Field | Value |
|---|---|
| Tag | `0x9E2A83C1` |
| FileVersion / LicenseeVersion | **882 / 66** |
| EngineVersion / Cooker | 17518 / 142 |
| CompressionFlags | **2 = COMPRESS_LZO** (not zlib) |
| Chunk table | **64-bit** offsets: `i64 uoff, i32 usize, i64 coff, i32 csize` |
| Export entry | **no ComponentMap** (stock UE3 has one) |

`OLGame.upk`: 20916 names, 39152 exports; only header chunks need inflating, so it parses
in about a second.

Class chains, with the package each class lives in:

- `Object` (Core.upk) -> `Actor` -> `Pawn` -> (Engine.upk) `GamePawn` (GameFramework.upk)
  -> `UDKPawn` (UDKBase.upk) -> `OLPawn` -> `OLHero` (OLGame.upk)
- `Actor` -> `Controller` -> `PlayerController` -> `GamePlayerController` ->
  `UDKPlayerController` -> `OLPlayerController` (OLGame.upk)

Member counts: OLHero 1629 properties / 106 functions, OLPlayerController 164 / 90,
OLPawn 96 / 37, Pawn 184 / 229, PlayerController 124 / 396, Actor 157 / 265. Full tables
in `local/report-olhero.md`.

Naming facts that matter when searching this game's script:

- Night vision is spelled **`NV`** (`NVLight*`, `NVGlitch*`); no property
  declared on `OLHero`, `OLPawn` or `OLPlayerController` contains "NightVision" (other classes
  do, e.g. `OLUberPostProcessEffect.NightVisionSettings`), though `OLPlayerController.ToggleNightVision()` exists as a function.
- Swimming is **`Swimming`**, never "Dive".
- Sync-relevant state is inherited: `Location`/`Rotation`/`Velocity` (StructProperty) and
  `Physics`/`Role`/`RemoteRole` (ByteProperty) on `Actor`, `Health`/`HealthMax` on
  `Pawn`, `PreciseHealth` on `OLHero`.
- Outlast 2's own mechanics are all present and named: `CamcorderState`/`CamcorderMode`,
  `CurrentBatterySetEnergy`, `bMicrophoneActive`, 23 stamina properties, crawling,
  sliding, bandages/bleeding, lockers/`DeathGrip`.

### 11.1 Limits of this extraction

- **No memory offsets, struct sizes or BoolProperty masks.** They are not serialized: a
  byte-exact parse of all 1140 property exports in `Core.upk` leaves no room for an offset.
  They must be read at runtime. ArrayDim, 64-bit PropertyFlags and array/struct/object target
  types are serialized, but the reader does not decode them.
- **Declaration order is unknown**: the cooker sorts the export table (by property class,
  then alphabetically), so row order is not `UClass.Children` order.
- The export-entry layout is inferred, not documented. It is self-consistent (the table
  ends exactly at `DependsOffset` in every package), but that assertion is where to look
  if a future package fails to parse.

---

## 12. Build environment (2026-12-23)

`build.bat` and `tests/run.bat` called `vcvarsall.bat` at a hard-coded absolute path and
ran on no other machine. Both now call `games/outlast-2/find_msvc.bat`, which uses
`vswhere`, falls back to `%VCINSTALLDIR%`, and otherwise names the workload to install.
`find_msvc.bat` avoids parenthesised `if` blocks on purpose: `%ProgramFiles(x86)%` expands
at parse time and the `)` in `(x86)` closes the block early. Both scripts also build from
their own directory, since `cl` writes `.obj` into the current directory.

Verified on Build Tools for Visual Studio 2022: all 24 check groups pass and the DLL
builds and deploys.

### 12.1 Next steps (items 1 and 3 done in §13, item 2 statically in §14; current list: §15.3)

1. Determine `UObject`'s FName offset by cross-object testing over `GObjects` (§10.1),
   then log the class name of every `ProcessEvent` call to find the hero's own tick path.
2. Confirm the GWorld candidate `0x0219C390` (§10.2) and enumerate actors from it.
3. Resolve `OLHero` property offsets at runtime by walking `UClass.Children` from
   `GObjects`, using the names in §11 - do not hardcode offsets from the package tables.
4. Only then wire the §7 sync stack to real pawn state.

---

## 13. Reflection layout resolved; player property offsets readable (2026-12-24)

§10.1 is closed. The engine's own reflection data is now walkable at runtime, which is the
only route to property offsets (§11.1: they are not serialized in the packages).

### 13.1 Offsets (OBSERVED, this build only)

| Class | Field | Offset | Width | How established |
|---|---|---|---|---|
| UObject | ObjectFlags | +0x18 | u64 | §10 |
| UObject | Outer | +0x48 | ptr | static, medium confidence |
| UObject | **Name** (FName index) | **+0x50** | i32 | live: 8192/8192 objects resolve, 5765 distinct |
| UObject | Class | +0x58 | ptr | §10 |
| UField | **Next** | **+0x68** | ptr | live walk + static (96 self-chase sites) |
| UStruct | SuperField | +0x80 | ptr | static: `[+0x58]→+0x80` inlined IsA, 2346 sites |
| UStruct | **Children** | **+0x88** | ptr | live walk + static, independently |
| UStruct | PropertiesSize | +0x90 | i32 | static; live `maxFieldEnd == PropertiesSize` |
| UProperty | ArrayDim | +0x70 | i32 | static |
| UProperty | ElementSize | +0x74 | i32 | static: four sibling `Link` overrides differing only in `mov [rcx+0x74], 4/8/16/16` |
| UProperty | PropertyFlags | +0x78 | **u64** | static; ProcessEvent tests CPF_Parm here |
| UProperty | **Offset** | **+0x94** | i32 **signed** | static; verified live, see 13.3 |
| UFunction | FunctionFlags | +0xD8 | u32 | §9 |
| UFunction | Func (native ptr) | +0xF8 | ptr | static: `call qword ptr [rdi+0xf8]` at 0x772A2 |

The single strongest static site is **0x50D37**:
`8b 43 74 / 0f af 43 70 / 03 83 94 00 00 00 / 41 89 85 90 00 00 00`
= `PropertiesSize = Offset + ElementSize*ArrayDim`, pinning +0x70, +0x74, +0x90 and +0x94
in one instruction run.

### 13.2 Live confirmation of the walk

Walking `Children`/`Next` from the class object:

- class `Object` -> 401 members, named `ProfNodeEvent`, `GetStringFromGuid`, `CreateGuid`,
  `GetEngineVersion` ... i.e. the real Core.Object body.
- class `OLHero` -> 1805 members in one run, matching the package count (1629 properties +
  106 functions + 44 structs + 26 enums), but a later run stopped at 555. The walker ended
  silently at the first node it could not read; cause unknown. Treat a missing property as
  "walk truncated" unless the count is 1805. Members are named `NativeTouch`, `IsInMainMenu`,
  `UpdateDifficultyBasedValues`, `MakeFootstepNoise`, `FellOutOfWorld` ...
- `Actor` yields exactly **157** properties, matching the count read independently from
  the cooked packages (§11).

### 13.3 Player property offsets (OBSERVED in the live reflection data)

Read from the `UProperty` objects, not from an actor: `Location`, `Velocity`
and `Physics` were later checked against a moving player (§14.0); the rest have not been.

| Class::Property | Type | Offset |
|---|---|---|
| Actor::Location | StructProperty | **+0x0088** |
| Actor::Rotation | StructProperty | **+0x0094** |
| Actor::Physics | ByteProperty | +0x00C8 |
| Actor::RemoteRole | ByteProperty | +0x00C9 |
| Actor::Role | ByteProperty | +0x00CA |
| Actor::Base | ObjectProperty | +0x00D8 |
| Actor::Velocity | StructProperty | **+0x0194** |
| Controller::Pawn | ObjectProperty | +0x0250 |
| Pawn::Controller | ObjectProperty | +0x026C |
| Pawn::bIsCrouched | BoolProperty | +0x0290 |
| Pawn::Health | IntProperty | +0x0384 |
| Pawn::HealthMax | IntProperty | +0x0388 |
| OLHero::CamcorderState | ByteProperty | +0x68BD |
| OLHero::bMicrophoneActive | BoolProperty | +0x68D0 |
| OLHero::PreciseHealth | FloatProperty | +0x7F58 |

Structural checks (the fit check covers `Actor` only and does not test for overlap):

- `Location` +0x88 -> `Rotation` +0x94 is exactly **12 bytes**, the size of an `FVector`.
- `Physics`/`RemoteRole`/`Role` land on **consecutive bytes**, as byte properties should.
- `Health` -> `HealthMax` is exactly **4 bytes**.
- All **157/157** `Actor` fields fit inside `PropertiesSize`, and the largest field extent
  (`Offset + ElementSize*ArrayDim`) is **584 = PropertiesSize exactly**.

A note on §10.1's open question and the earlier doubt about `PropertiesSize`: `0x248` (584)
*is* correct for `Actor`; the suspicion that it was too small for 157 properties was wrong,
since bools pack into bitfields and bytes take one byte each.

### 13.4 Two false positives worth recording

Both were caught by a structural test (logs of those runs were not kept):

1. **A blind "distinct and in range" search is not sufficient.** Scoring candidate offset
   fields by "resolves for every property, values distinct" selected **+0x40**, which is a
   per-export identifier (NetIndex-like), not an offset. It reported `Location` and
   `Rotation` **11 bytes** apart - impossible for a 12-byte vector. The scorer now verifies
   field extents against `PropertiesSize` instead of searching.
2. **An even weaker version picked +0x4C**, a constant field: every property of every
   class reported `+0x021D`. Distinctness was added only after that.

### 13.5 Handling rules (from the code, ignore at your peril)

- **These structs are packed to 4.** `UProperty::Offset` at +0x94 is *not* 8-aligned. Use
  unaligned reads; do not model them as a padded C struct.
- **`PropertyFlags` is 64-bit.** Reading only the low dword drops every flag above bit 31.
- `Offset` is read by the engine with `movsxd`: it is a **signed** int.
- A field's size is `ArrayDim * ElementSize`. `ElementSize` alone under-copies static arrays.
- `BoolProperty` offsets point at the containing dword, not a bit - the bit position lives
  in the property and has **not** been resolved yet. Do not write bools using these offsets.

---

## 14. GWorld and actor enumeration (2026-12-24)

Confirmed statically, and live on 2026-12-24: the read-only walk in `dinput8proxy.c` found the
player through these offsets.

```
GWorld                  = *(UWorld**)(base + 0x0219C390)
UWorld::Levels          = TArray<ULevel*>      Data +0x78, Num +0x80, (Max +0x84)
UWorld::PersistentLevel = ULevel*                   +0x88
ULevel::Actors          = TTransArray<AActor*> Data +0x68, Num +0x70, (Max +0x74)
```

Evidence: `GWorld` has 3588 references and only 7 writes across 4 functions; at `0x00503FBB`
the stored value immediately receives `or qword [rax+0x18],0x4000`, i.e. `UObject::ObjectFlags`
at the +0x18 already confirmed live. The complete nested walk is at **0x0017A490-0x0017A50D**:
outer loop over `Levels`, inner `mov rax,[r14+0x68]` / `cmp esi,[r14+0x70]`. Every source
address was validated against `.pdata`; 77 of the 3588 references fell outside any function
body and were discarded as displacement-byte decodes.

Live result (OBSERVED, 75 s run to the main menu, no input): `GWorld` is null at the first
`ProcessEvent` call and set two seconds later. An actor of class `OLHero` exists from then on:

```
[00:22:25] [HERO] 0x... loc=0,-5,1985 pitch,yaw,roll=0,0,0 vel=0,0,0 physics=1 health=100
[00:22:42] [HERO] 0x... loc=0,-5,1985 pitch,yaw,roll=0,0,0 vel=0,0,0 physics=14 health=100
```

Same object for the whole run. The meaning of `Physics` 14 is unknown; it is also set during the
wake-up scene, so it probably means "held by a scripted scene".

### 14.0 Position and velocity checked against real movement (OBSERVED, 2026-12-24)

In `Crash_Persistent#CP_Crash_CrashSiteToChopper` the player drops in, lands and stands
(`physics=1`, walking). `run_test_client.ps1 -Test hop` then writes `Velocity` = 150,0,700 and `Physics`
= 2 (falling) once:

| ms after hop | x | z | vel x | vel z | physics |
|---|---|---|---|---|---|
| 78 | 721 | 4541 | 149 | 189 | 2 |
| 140 | 726 | 4545 | 149 | 19 | 2 |
| 203 | 741 | 4530 | 149 | -235 | 2 |
| 265 | 746 | 4519 | 149 | -320 | 2 |
| 343 | 761 | 4470 | 149 | -575 | 2 |
| 406 | 766 | 4468 | 154 | 0 | 1 |

x moved at 151 units/s against a reported 149, and exactly 5 units per 30 fps frame. So `Location`,
`Velocity` and `Physics` are right, and writing `Velocity` and `Physics` moves a pawn. `Rotation`
was seen changing yaw between scenes; pitch and roll have only been seen at 0. Player input has not
been tested.

### 14.1 Rules for walking it

- **Null-check every `Actors` element**: the array is sparse. The engine's own fast loop at
  0x0017A4D0 does not check, because its callers guarantee what a mod cannot.
- **Walk `Levels`, not just `PersistentLevel`**: streamed sublevels (`School_Persistent`,
  `Crash_Persistent`) appear only in `Levels`.
- Snapshot `Data` and `Num` together; do not spawn or destroy actors while walking.
- The two `Max` offsets are **DERIVED from TArray shape, never observed**. Treat as
  read-only at most.
- `ULevel+0x78` is probably the `TTransArray` owner tail, **not** a second array - do not
  iterate it. `ULevel+0x478` is a dword the engine tests before iterating a level; meaning
  unknown, verify live before using it as a skip filter.
- `+0x88` being `PersistentLevel` specifically (rather than `CurrentLevel`) is a derived
  name; the offset is solid either way, and walking `Levels` sidesteps the question.

### 14.2 Still unknown

`AActor::Owner`, `APawn::Controller` and `APlayerController::Pawn` as *C++* offsets were not
statically evidenceable: no RTTI, zero `VERIFY_CLASS_OFFSET`/"Member offset" strings, and a
displacement histogram cannot separate `Owner` from `Base` from `Outer`. They are not needed:
§13.3 gives the script-property offsets for `Controller`/`Pawn`, which is the same information.

---

## 15. Test runs beside the owner's own use of the PC (2026-12-24)

`tests/run_test_client.ps1` runs the isolated copy at 640x480 on its own invisible Windows desktop,
stops it and prints the hook log. A running game locks `dinput8.dll`, so builds and runs cannot
overlap.

### 15.1 Focus and load

- **A normal launch takes focus** (OBSERVED): started minimised and windowed, the game became the
  foreground window right after start, and the script stopped it. An earlier version of this
  section claimed the opposite without a measurement.
- **Fix:** the script starts the game on a separate desktop (`CreateDesktop`, then
  `STARTUPINFO.lpDesktop`). In a 75 s run it never held focus on the owner's desktop, and the game
  ran normally. The window cannot be seen, so judge runs by the log.
- **A second copy looks for the first one's window** (static): at `0xF9B90` the exe brings an
  existing game window to the front at startup. The script allows one copy at a time. Whether two
  clients on separate desktops avoid this is untested.
- An early run used about 2.6 CPU cores; the menu run used about 1 (77 CPU seconds in 75 s). The
  script lowers the priority. An ini frame cap will not work:
  `0xF99A80` only ever raises it. With `COOP_TEST_RUN` set by the script, the DLL writes 30 to
  `[GEngine]+0x804` (float; GEngine pointer at `0x219B4A8`). It read 242 before, and CPU use in a
  level fell from 1.6 cores to 0.6.
- With a fresh profile the game ignores `-ResX`/`-ResY` and renders at the desktop resolution. Open.
- `Engine\Config\BaseEngine.ini` has `bPauseOnLossOfFocus=TRUE`, so an unfocused level may sit
  paused. Level runs so far had it set to `FALSE` in the copy's `OLEngine.ini`.

### 15.2 Saves and config

An "isolated" copy is not isolated by default. Static findings:

- Config goes to `<Documents>\My Games\Outlast2`, shared with any other copy under the same
  Windows user. `-NOHOMEDIR` skips that; the script passes it, and the
  generated `OL*.ini` files now appear in the copy's `OLGame\Config` (OBSERVED). Earlier runs did
  not pass it.
- Saves (writer `0xF9C0A0`, loader `0xF9CEE0`) go through SteamRemoteStorage when the pointer at
  `0x219E618` is set, and to local `SaveData\*.sav` when it is null. `-NOHOMEDIR` does not change that.
- **Fix, in the DLL:** the only store to that pointer (`0xC974BA`, during Steam start-up) is removed.
  That alone crashed at `0xC9B82E`: "does a cloud profile exist?" (`0xC9B7B0`) uses the pointer
  unchecked. It now returns 0, the normal first-run path. The DLL closes the game if either patch
  does not match or the pointer is ever set.
- OBSERVED: menu and level runs work, and the profile is written to `Binaries\Win64\profile.bin` in
  the copy. No `.sav` has been written yet, so the local save path itself is still only static.
- Other unchecked uses remain (`0xC8E120`, `0xC8E360`, `0xC93C50`); one would crash, not save.
- Steam stats and achievements are not covered.

### 15.3 Next steps

See §16.7.

---

## 16. A second player body (2026-12-24)

`run_test_client.ps1 -Test puppet -Map 'Crash_Persistent#CP_Crash_CrashSiteToChopper'` spawns a
second `OLHero`, slides it from side to side and takes screenshots. OBSERVED: it is visible, follows
the commanded position, and the game ran on for the remaining 18 s of the run without a crash.

### 16.1 Engine calls (read from the script natives, all used live)

| Function | RVA | Arguments |
|---|---|---|
| `UWorld::SpawnActor` | `0x569510` | world, class, FName, &location, &rotation, template, noCollisionFail, remoteOwned, owner, instigator, noFail |
| `UWorld::FarMoveActor` | `0x56B540` | world, actor, &destination, test, noCheck, attached |
| `UClass::GetDefaultObject` | `0x56020` | class, force |
| `AActor::ConsoleCommand` | vtable `+0x270` | this, &result, &command, writeToLog |

`UWorld::DestroyActor` is `0x56A1E0` (world, actor, netForce); found, not used yet. Script natives are
listed in the exe as name and function pairs (`AActorexecSpawn` and so on), which is the quickest way
to find engine functions here. The console command `shot` writes to `OLGame\Screenshots\Win64Console`
and works on the invisible desktop.

### 16.2 What a second hero breaks, and the fix

1. **It takes over the camera.** A new `OLHero` writes itself into the player controller's hero link
   (`OLPlayerController+0xC38`) during start-up, and the camera update crashes at `0xECF3F2`. The link
   is put back right after the spawn.
2. **It has no player controller.** `OLHero` keeps one at `+0x6680`, and 106 native functions use it
   unchecked (first crashes: `0xE847E7` in the per-frame update, `0xEE28B3` on a footstep). Patching
   them one by one is not workable. Instead the puppet gets its own function table: `OLHero`'s
   (`0x1BCFCB0`, 491 slots) with slots 77 to 398 taken from its parent `OLPawn` (`0x1BAF080`, 399
   slots; it was taken for 411 at first, and slot 401, "does it run?", then crashed a guest at `0xC5307`
   when a friend's walk animation began). It keeps the hero's data and mesh and behaves like a character nobody plays. At runtime the
   parent class name and its default object's table are checked before this is used.

After the spawn the only actor field still pointing at the puppet is the world's pawn list
(`WorldInfo+0x6F4`), which is normal.

Third, 20 of `OLHero`'s own slots (400, 403, 404, 408 to 410, 412, 413, 415, 422, 432 to 435, 437, 441, 443, 465, 470, 476) still
use the controller; on a puppet they point at an empty engine function (`0x4DA0`).

The puppet must not block players (`bBlockActors`, `+0xF8` bit 4, cleared): both players load at the
same checkpoint spot, and a solid puppet kept pushing the real hero off its feet (OBSERVED).

### 16.3 Head and animation (OBSERVED in the game)

- **Head**: `OLHero.HeadMesh` (`+0x66A4`) is a full head that the game only uses for shadows.
  `0xEF1D60(hero, 1)` moves it to the visible body, then it is unhidden. It ships without a material and
  no face texture was found, so it borrows the arm skin.
- **Walk and run**: the animation tree reads fields of the pawn that owns the mesh. Velocity `+0x194`
  gives idle, walk and run (blend 0 to 450); view rotation is `+0x7E80`; locomotion mode `+0x7F0` is 0.
- **Crouch**: `bForcedCrouch` (`+0x68CC` bit `0x8000`), and `UpdateInTick` on the posture nodes
  (`+0x74F0` and `+0x76C8`, flags `+0x164` bit 1), which otherwise read it only once.
- Animation events are off on the puppet (mesh `+0x808` bit 1), because some call code that needs a
  controller. So it makes no footstep sounds.

### 16.4 Two copies (OBSERVED in the game)

`run_test_client.ps1 -Pair -Test pair -Map ...` runs a host and a client from two install folders
(`make_second_install.ps1`; the game data is hard-linked, so the second costs about 70 MB). They connect
on 127.0.0.1, each spawns the other, and the host shows the client's hero walking and crouching.
No network loss or real internet connection has been tried with the game itself.

Test runs replace the exe's `ClipCursor`, `SetCursorPos`, `SendInput`, `SetCapture`,
`SetForegroundWindow` and `SetWindowsHookExW` imports: a separate desktop does not stop `ClipCursor`,
and earlier runs did lock the owner's mouse. The launcher also stops the run if the mouse is locked.

### 16.5 Doors (OBSERVED in the game)

`-Test door -Map 'Crash_Persistent#CP_Crash_EnterVillage'` lists six doors and works one. `OLDoor`:
id `DoorGuid` `+0x558` (16 bytes, from the level file), locked `+0x2DC` bit 4, state `+0x3C3`, broken
`+0x3C4`, open ratio `+0x430`, target `+0x434`. Calls: open `0xE0F140`, close `0xE0F650`, lock `0xE11960`,
unlock `0xE119C0`. Not sent over the network yet.

### 16.6 Enemies (DERIVED; tried later, see §16.13)

Each `OLBot` has one target (`TargetPlayer` `+0x4BC`), taken from the player controller's hero, so enemies
ignore a puppet until the mod sets that field. Plain hits on a puppet do nothing; eight grab and kill
functions would crash without a controller. Planned: the host runs the enemies and points each at the
nearest player, and guests show copies (`bBrainDead`, `OLBot+0xC14` bit 15).

### 16.7 Known gaps and next steps

- **Open, cause unknown**: in one of about seven two-copy starts, the client's level loaded (18 levels, 1171
  actors) but no `OLHero` ever appeared, so neither side could show the other. The same command worked
  when repeated. The launcher now fails such a run.
- Dying is not shown on the puppet. Moves that still look wrong are listed in §16.8.
- What was tested, and what was not, is in the README's QA section.

### 16.8 Animation beyond walking and crouching (src/ol_anim.h, 2026-12-24)


`ReadPose` packs the real hero into `CoopPose` (4 bytes, protocol 3: mode, walking style, crawl child, turn, hobble,
whole-body move, looping, lean). `ApplyPose` writes it to the puppet, whose own animation tree does the rest.

OBSERVED (`-Test anims`, one copy; a screenshot of each marked *):
- crawl* `player_crawl_forwards`, still* `ADD_player_crawl_idle` (only after about 2 s, a delay in the node), tunnel `player_crawl_airvent_forward`
- fall* `player_falling_loop`, slope* `player_slope_sliding_loop`, swim* `player_swim_front`, fast* `player_swim_crawl`, ladder* `player_ladder_move_up_rh`
- squeeze `player_squeeze_move_left`, ledge walk `player_ledge_walk_move_left`, locker, bed, water hiding: idle poses
- limp* `player_walk_hurt_forward`, hobble* `player_walk_hobble_forward`, lean* `player_lean_left_idle`, camcorder* `player_camcorder_idle` with the mesh in the hand
- whole-body moves: vault* `player_jump_over_from_run`, climb* `player_climb_up_wall_1pt5m`, slide* `player_slide_under`
- looking up and down turns the head mesh about its attachment yaw axis; at 45 degrees a gap opened at the neck, so half the angle is used

OBSERVED (`-Pair -Test anims`): the client's real hero, dropped 2.5 m, went mode 1, then mode 2 with whole-body move 34
`player_landing_big`, then 0, and the host's puppet showed the same three. The limp flag, camcorder state and mode 16 were
written into the client's hero by the test (not caused by input) and arrived the same way.

How the pieces work:
- Whole-body moves: the hero has 473 consecutive FNames (`AnimName*`, +0x9FBC). The index is sent, not the name. Played with
  0x3F0070(slot, name, rate, in, out, loop, restart, start, end) on +0x7BC and +0x7878; root motion discarded (sequence +0x18C, 6 bytes = 1)
  because the sender's position already contains it.
- The swimming nodes use Acceleration, which did not survive on a puppet (always the idle pose). Clearing bUseAcceleration (+0x140, 0x10) on OLAnimBlendDirectional makes them use Velocity.
- Modes 4, 20, 25, 29 (ledge hang, barrel, raft, inventory) read a controller the puppet lacks. DERIVED unsafe, so mode 0 plus a looping sequence.

DERIVED, not proven:
- Footsteps: a step per stride covered, posted as an AkEvent on the puppet. Tests run with -nosound, where the audio device is missing (id 0), so nobody has heard one.
- Camcorder screen light: enabled with the camcorder, but no glow is visible in the screenshot.

Still shown as something else: ledge hang, barrel, raft and inventory (one fixed loop); door peeking, cutscenes and
paired walking (standing or walking); arm-only moves and the night-vision light (not at all).

### 16.9 Death, checkpoints, map changes and quitting (src/ol_life.h, 2026-12-24)

Test: `run_test_client.ps1 -Pair -Test life -Map 'Crash_Persistent#CP_Crash_CrashSiteToChopper' -Seconds 55`

The client destroys its puppet, forces garbage collection, reaches a checkpoint, dies, loads a checkpoint in the same
chapter, one in another chapter, then does a full map load back. The host only watches its puppet.
- DestroyActor (`0x56A1E0`) works; the puppet leaves the actor list at once, and a new one survives a forced collection
  (`World+0x258` = 1). OBSERVED
- Death: the hero dies through its damage call (vtable `+0xCB8`), and 7 s later a new OLHero appears. While the local hero is dead
  its copy shows no puppets, so none stands on the respawn point. OBSERVED
- Dead remote player: its puppet stops and is hidden (`bHidden`, then `0x3C3550`) until the respawn. OBSERVED (flag, no screenshot)
- **Level id**: a chapter change (`StartNewGameAtCheckpoint`, vtable `+0xAD0`) does not load a new world. The world stays
  `Crash_Persistent` and the next chapter is streamed into it. The id is therefore a hash of `OLCheckpoint.PersistentLevelName` (`+0x378`)
  of the checkpoint named at `OLGame+0x4F0`. The game's own list of checkpoints (`0x219F9E8`) becomes null after a second full
  map load, so the actors are searched. States carry the id (protocol 4); 0 is never drawn. OBSERVED
- Touch: OLHero's start-up turns collision on whatever the class defaults say. The puppet is made 50000 units up, gets
  SetCollision(0,0,1) (vtable `+0x3D8`), then moves into place. On a trigger it then touches 0 actors, and 2 with collision on. OBSERVED
- Saves: reaching a checkpoint with a puppet present writes `OLGame\SaveData\OL2_<time>.sav` in the test copy. OBSERVED
  `StartNewGameAtCheckpoint` with its last argument 0 logs "SAVING CHECKPOINT" but writes no file. OBSERVED
- `open <map>` for a chapter package other than Crash_Persistent stops the game with "Could not find a starting spot". OBSERVED

Later changes, which replace anything above that disagrees:
- Level id: hash of the chapter's name (OLCheckpoint.PersistentLevelName, lower case). The world package's name is no use: OBSERVED it stays Crash_Persistent after StartNewGameAtCheckpoint into BurntForest.
- Death: hero+0x7F68 (time of death) > 0, not health 0; a player who is down may have 0 health. The dead player's copy has no puppets (`alive`), but keeps its level so enemies go on.
- Quit: hook on the engine's exit, 0xD02350, called once after the main loop (caller 0xCFB8AD) with the world still loaded. coop_game_stop there: the friend's puppet is gone within the same second (run9).
- OBSERVED (run7, run8 + dumps): quitting in the middle of a loading movie crashes the render thread at 0x1CB78C in the movie player, and the process then hangs (main thread waits in 0x2CB060). No co-op object is in that stack; not tried without the mod. The leave message had already gone out.
- OBSERVED (run8): Readable() without main's two-region fix made a dead hero look alive.

### 16.10 Two copies on a bad connection (tools/chaos between them, 2026-12-24)

All OBSERVED on one PC, client started with `-ClientPort` pointing at the relay, seed 7:
- `bad_wifi` (35 ms, 28 of 948 packets lost): connected, walking and crouching shown.
- `hell` (200 ms, 214 of 943 lost): connected; the client removed and respawned the host's puppet once, 2 s after joining.
- 8 s cut: both puppets removed, the client logged "lost the host, retrying", and both were back 7 s after they went.
  The launcher reports this run as FAILED because any lost connection is a failure to it.
- `bad_wifi` with the life test: every client check passed. The host failed one check, that a quitting player is gone at
  once: it took 2 s. DERIVED: the single LEAVE packet was lost and the silence timeout did the job, as designed.
- 12 two-copy starts in a row without the relay: both puppets every time. The start without a hero was not seen again.
- `bad_wifi` with the revive test: a player went down and was revived 6 s later; then everyone down, both dead at once, both respawned.
Later the same way, all pass: anims, world, wdeath, wwipe, wback, enemy, and 12 minutes of walking (2100 of 48434 packets lost, no drop, memory flat).

### 16.11 Reviving a downed player (src/coop_revive.c, src/ol_revive.h, 2026-12-24)

With a living friend connected, damage that would kill puts the hero down for 30 s instead. The friend holds use or crouch
within about 150 units for 4 s. Nobody left standing = normal death at once. Tests: `-Test revive` (one copy or `-Pair`), `-Test hunted`.

OBSERVED: down instead of dead, crouched, letting go starts over, up after 4 s, walks again, dies when the time is up
(3 s test timer), respawned; the same between two copies; a real enemy's hit puts the hero down and it is then left alone.
Not checked in the game: the full 30 s, running out of air.
Known: bleeding goes on after a revive, and holding use near a door may also work the door.

DERIVED (disassembly) unless marked.
- Every hero death ends in 0xEE87F0 (hero, killer, flag). Damage (0xEE5220) only lowers PreciseHealth (+0x7F58);
  the hero update 0xEE6E10 sees 0 and calls 0xEE87F0, returning to 0xEE7454. That return address marks a death a friend can prevent.
- Never prevented, told apart by coming from another caller: the falling timer (0xE84839, 0xE848D0), falling too far
  (0xEF4D8A, 0xEF4DDF), kill volumes (0xECAF6F), the end of a killing animation (0xEE87C4), drowning and hidden moves
  (0xE72AB5, 0xE72DC5), deaths ordered by the level script (0xD80D73).
- Also never prevented: lethal damage of type 6 (EDTP_Scripted; the game's "wrong checkpoint" kill 0xFCA250 uses it) or
  8 (EDTP_OutOfAir). NativeTakeDamage passes an entry of the effects manager's table (+0x12D0, 0x20 bytes per type), so the
  address tells the type. These also kill a player who is already down. Damage from Kismet (0xD80B70) and falls
  (0xFE6D20) call 0xEE5220 directly; those can be survived with a friend's help.
- Also never prevented: running out of health during a death move (0xEE81F0: 58, 97, 113, 121, 122, 124, 126, 129), or
  while held or where a friend cannot reach (ladder, ledge, squeeze, locker, cinematic, bed, struggle, grab, death grip,
  barrel, wardrobe, beam, under water, river, paired walk, swimming).
- An enemy whose next hit would kill asks CanBeFatalitized (vtable slot 468, 0xEA47D0) and then plays a killing animation.
  While a friend can help the answer is no, so it hits as usual. Death grips and multi-kills do not ask.
- To force a crouch the game sets bForcedCrouch (hero+0x68CC, 0x8000) and both pawn bits itself (pawn+0x290 |= 0x18:
  bWantsToCrouch, bIsCrouched), at 0xE95179, 0xEA5D48, 0xEEEC58, 0xFE69F4. OBSERVED: bForcedCrouch with only
  bWantsToCrouch, with or without bDuck (controller+0x468), leaves the hero standing.
- A stored status (catch_up = 1) is ignored and a slot is forgotten when its player disappears, so a new player does not
  inherit "down" from the last one. Every player repeats their own status every 3 s (1 s while it matters).
- bIsGhost (hero+0x68CC, 0x100000) makes enemies ignore the hero, but also makes the game's touch events skip him (0x6DEF10) and
  changes his movement speeds (0xE32720). OBSERVED: with it on, a standing hero never walked and some cutscenes never ended. Good for
  a player who is down, not for a "enemies ignore us" option (removed from the host menu). DERIVED: enemies ask 0xDE39D0 before they
  hear, chase or attack; hooking that let both players walk unhunted in one run, but the enemy did not hunt again afterwards.
- One line of text: 0xF0E920 (hud, type 3, priority 0, FString*, seconds). OBSERVED on screen; it goes away by itself.
  OBSERVED: ShowSubtitle (0xF2E9D0) showed nothing; DERIVED: the HUD update overwrites it every frame.

Lost connections while down:
- A puppet goes after 2 s of silence. A friend out of sight still counts for 5 s (COOP_REVIVE_GRACE_MS) with their last
  status and position, so a short gap neither kills a downed player nor stops a revive. A friend known to be dead or down
  ends it at once, and so does a goodbye (LEAVE packet, `coop_game.left[]`). A crash sends no goodbye: 5 s after the puppet goes.
- A hero that is missing because of a level load is not reported as dead (up to 5 s).
- g_finalHit is cleared when the hero still has health after the hit (locomotion modes 8 and 10 refuse damage).
- In-game tests: `revlag` and `revgone` need two copies with a relay that cuts the line when the host logs
  "cut the line for ms=N": see tools/chaos.
- OBSERVED (gone4.txt): both cases pass: a disconnect while down, and a level change while down
  (`open Crash_Persistent#CP_BF_BurntForestStart`, the way ol_world.h does it).

### 16.12 Shared doors, story, checkpoints and keys (src/ol_world.h, 2026-12-24)

Tests: `run_test_client.ps1 -Pair -Test world` and `-Test wdeath`, both with `-Map 'Crash_Persistent#CP_Crash_ToLynn' -Seconds 60`

- Every 200 ms each copy compares doors, story flags, the checkpoint and key items with the state last agreed on and sends the
  differences. A received change is written to the agreed state first, then carried out, so it is not sent back. OBSERVED
- The host announces its whole state once (about 90 events); the relay hands it to anyone who joins later. OBSERVED
- Checkpoints: one step ahead in the same chapter goes through CheckpointReached. Anything else is a full map load,
  `open <world package>#<checkpoint>`. Three failed loads in a row and it stays where it is, with an error line. The give-up was never triggered in a test.
- StartNewGameAtCheckpoint (`+0xAD0`) is not enough: the first call after a map load works, a second one (School -> VSlice1) logs
  "No valid gamestate list", finds no StartSpot, and the hero falls out of the world. OBSERVED twice. Cause UNKNOWN. The lists are
  actors in the sublevel x_checkpoints, so marking them as root objects does not help. OBSERVED
- `OLPlayerController+0xC78` bit 0x80000000 = bTravellingToCheckpoint; the function that logs "Travel complete" (`0xF47B30`) clears it.
  Nothing is restored before that. A map load takes about 6 s until the world is put right again. OBSERVED
- A key is handed over only in the level its pickup lies in; until then it is remembered. OBSERVED (remembered), not tested: going back for it.
- Death rewinds flags and doors; both are put back about 2 s after the respawn, including what changed meanwhile. OBSERVED, both roles.

Gaps:
- Not tested: more than 2 players, both dead at once, packet loss with the real game, two players using one door at the same moment.
- A session started from the main menu: see "From the main menu" below.
- A new checkpoint in another chapter pulls the other player there by a map load, whatever they are doing; only a shared cutscene is left to end first (§16.16).
- Only keys in the mod's list are shared; batteries, bandages, notes and recordings stay personal.
- A door in motion is not covered. Enemies are in §16.13, cutscenes in §16.16.

After the third review (tests `wwipe`, `wback`, `saves`); this replaces anything above that disagrees.

Rules:
- Everybody dead at once, or a host dying with nobody else connected: the agreed state is dropped, each copy takes what the game
  restored, and the host announces its whole state after its respawn. While one player lives, nothing is lost (as before).
- The host announces its whole state every time it is back from a death or a load, not only the first time. Its checkpoint event
  carries COOP_CHECKPOINT_BACK when it (re)starts from there: clients then load that checkpoint, also when it is lower.
- Only the host can take everybody back. A client that loads an earlier save is brought to the agreed checkpoint. DERIVED, not run.
- A player who loads a LATER save: what differs there is sent as news, not undone.
- Three failed loads: that copy carries on from its own checkpoint and goes on sharing.
- A client that lost its host starts where the host is when it is back (`joined` is reset). (8) `resumed` is reset while travelling.

What the game does:
- OBSERVED: a respawn puts doors back, and only some story flags: of 71 72 73 before a double death, 72 73 were on afterwards, on both.
  DERIVED: flags that were on at the game's last save to memory stay. Not known when it saves.

Saves (test installs only):
- OBSERVED: LoadSaveFile (what Continue calls) on an older save, then reaching one checkpoint: that .sav is overwritten (SHA-256 before/after).
  So a guest's own save WAS advanced with the host's progress. Loading a checkpoint with `open` starts a new file instead.
- Fix: with role=client the six "SaveData\" paths in the exe's data are changed in memory to "SaveCoop\", before game code runs. Wrong
  build = the game does not start. OBSERVED in three runs: no file in the client's SaveData changed; new files appear in SaveCoop; a save
  in SaveCoop can be continued.
- The host still plays on its own save in SaveData: it is the one whose game it is.

Known limits:
- A door or key only the dropped part had stays in the relay's table for late joiners until the host sees that door again.
- A player not heard from for 2 s counts as gone; if the host dies then, it restarts from its checkpoint (both still agree).
- A checkpoint a client reached just before its connection broke, never delivered, is lost on rejoin.
- A door broken before a later save is loaded is not reported as whole again.

From the main menu (tests `mainmenu` and `menupair`, both `-Pair` without `-Map`, 2026-12-24)

What the game does, all OBSERVED:
- The menu is the world Intro_Persistent. It has an OLHero (physics 14), the checkpoint and flag lists, no puppet and no current
  checkpoint. For about 18 s before it, while the opening pictures play, the lists are not there and co-op waits.
- StartNewGameAtCheckpoint and LoadSaveFile (what New Game and Continue end in) stay in the world Intro_Persistent and stream the
  chapter in. `open Intro_Persistent#<checkpoint>` works from the menu and from a level, so WldLoadCheckpoint needed no change.
- `open Intro_Persistent` is what "quit to the main menu" runs (script OLGame.TravelToStartupMap). `open Intro_Persistent#<no such
  checkpoint>` ends at the menu.
- `WldAtMainMenu()`: the game's own `0xF4D410(HUD)` (asks OLHUD.IsMainMenuOpen) and no current checkpoint. The second half is needed: the menu
  can still be open when LoadSaveFile has already set the checkpoint. (The script closes the movie itself; the test does not.)

Rules:
- At the menu nothing is read, sent or loaded for the host. Others' changes go into the agreed state, or are dropped when the host has not
  started yet in this session: what the host starts from settles everything.
- A guest who joins while at the menu takes the host's state and is taken to the host's checkpoint once the host is in a level.
  After three loads that end at the menu again it stays there (8 s of game time each).
- A guest who quits to the menu during a session is left there. New Game or Continue brings it to the host's checkpoint; so does
  joining again. Its connection stays up meanwhile.
- A host who quits to the menu: the guests play on; Continue puts the host back in step. An earlier save or a new game takes everybody back.
- Every start of co-op is a new session (CoopGame.sessions): the agreed world and the others' revive states are forgotten then.
- The save folder follows the session: SaveCoop as soon as this copy joins, SaveData again only at the main menu.

Limits:
- A checkpoint in another chapter still means a map load for the guest, also one the host reaches by just walking on.
- The host at its menu while guests are in a level: DERIVED from coop_events.c, the relay passes the guests' changes on to each other. Not tried in the game.
- Everybody dead at once: players at the main menu do not count, and a copy that has not yet reached a checkpoint a friend reached goes there.
- In the tests New Game and Continue are the calls at the end of the menu's script, not the buttons themselves.

Two crashes, seen once each (2026-12-24)
- FIXED: a guest crashed at 0xE2B8A2, which reads `OLBot.TargetPlayer` (+0x4BC) without a check for NULL. `EnemyTake` now gives a taken-over
  enemy without a target the local hero. Not seen in the runs at CP_Crash2_PostSlide since.
- A host crashed at 0xC7E618 when `mainmenu` started a new game 0.04 s after the menu appeared. The cause is UNKNOWN; no player can click that
  fast. The test waits 5 s at the menu now, and the crash has not come back.

### 16.13 Enemies (src/ol_enemy.h, 2026-12-24)

The host runs every enemy and picks its target among all living players. Guests show a copy and receive the hits meant for them.

Host side (`src/ol_enemy.h`)
- OBSERVED: an enemy keeps the hero as its target when a puppet stands in front of it. Setting the bot's target to a puppet makes it chase, attack and hit the puppet, with no crash.
- OBSERVED: a puppet hit arrives as damage 27 type 2 (normal swing); 101 type 1 (the game's own kill) was also seen in the first run, when the puppet blocked the enemy.
- OBSERVED: at VSlice1 cornfield 1_3 the story sets Config.bIgnorePlayer (+0x73E8 bit 1) on the enemy. It then follows its patrol whatever its target is. EnemiesPickTargets leaves that flag alone; only the test clears it.
- DERIVED: sight uses the target's EyeLocation (+0x7E74), which nothing updates on a puppet, so EnemiesPickTargets writes it.
- DERIVED: grabs and kills ask hero vtable slot 388 first; the puppet's slot returns 0. The multi-kill (0xE83C40) does not ask, so it is hooked. No grab was seen in a test, so that refusal is not OBSERVED.
Guest side
- OBSERVED: with bIsBrainDead set and PHYS_None, the enemy stays where it is put, and its walk and idle animations follow the velocity we write.
- OBSERVED: one-off moves come from FullBodyAnimSlot (+0x7BC). Swings at a standing player (special move 131, movement mode 9) come from the main animation tree instead.
- DERIVED: attack animation events call TryDamageTarget 0xDECF50 and TryKnockbackTarget 0xDEE1D0, also on a copy. Both return 0 for a copy.
Limits
- A guest can be hit but not grabbed: grabs and kill scenes are refused on a puppet.
- An enemy the host does not list is hidden while the host is heard, not handed back: only this player would see it and be hurt by it.
- Handing back restores what the enemy was when it was taken over; a script that hid or showed it meanwhile is undone.
- An enemy that exists on the host but not on the guest cannot be shown.
- Tested with one enemy of one type at one checkpoint, on one PC.
Host silent, map loads, repeats (tests: `-Test enemy -Pair` through tools/chaos, `-Test enemymap -Pair`)
- OBSERVED: bIsBrainDead is only read each tick, so clearing it is enough: the enemy walks, attacks and hurts again at once.
- OBSERVED: after an 8 s cut the guest's enemies are its own 2 s after the last packet, and the host's again on reconnect.
- OBSERVED: the attack that starts again while the same one still counts as playing (its time jumped back more than 300 ms) plays again. No change on the wire.
- OBSERVED: enemies leave a dead player's hidden puppet alone (103 frames, 0 still hunting it).
- OBSERVED: map loads on client, then host, with enemies followed: the list lets go of its pointers, no crash, following resumes.
Two copies (`-Pair -Test enemy`)
- OBSERVED: the copy follows the host's enemy, median 6 and at most 40 units apart (85 log samples, logs matched to the second), and plays its walk and attack animations.
- OBSERVED: a hit on the client's puppet reaches the client's hero (100 to 72). The copy's own attack does no damage (blocked=18).
- OBSERVED: with reviving, the second hit puts the client down. The enemy then leaves it alone and hits the host's hero.
- OBSERVED: enemies see and hit a puppet whose collision is off.
- OBSERVED: when the game destroys a puppet by itself, the enemy lets go of it (checked with nobody else to hunt).
- OBSERVED: CharForward/CharRight (+0x7A0) do not follow the rotation of a pawn we place, so UpdateFacing sets them with 0x7EBA0.
- OBSERVED: in 1 of about 20 starts the checkpoint had no enemy after a minute. Cause unknown.

### 16.14 A crash of the game itself at the start of Burnt Forest (2026-12-24)

- OBSERVED: access violation at 0xDF979F, about 5 s after arriving, always with the pointer 0x200000004033C578. Two copies
  crashed in 2 of 7 starts with co-op and in 4 of 7 with co-op off (same DLL, no role set), so co-op does not cause it. One copy: 0 of 3.
- DERIVED: NxCharacter64.dll hands back a garbage "touched surface" for the character's move. Where the garbage comes from is UNKNOWN,
  and so is whether it happens without our DLL loaded or at the normal frame rate (test runs are capped at 30).
- Fix: 0xDF9750 and 0xDF9790 read that pointer and already accept NULL; a detour gives them the same answer for an unreadable one.
  OBSERVED: 21 starts with the fix, 0 crashes, and it caught a bad pointer in 11 of them ("[FIX]" in the log).
- Hooks on one memory page must be prepared and activated one at a time: activating the first makes the page read-only again.

### 16.15 The CO-OP entry in the main menu (src/ol_menu.h, 2026-12-24)

No game file changes. The menu is a Flash movie that script fills, and the script can be called through ProcessEvent.
- DERIVED (script listings): `OLUIFrontEnd_MainMenu.PopulateButtons` gives `ButtonBar.dataProvider` a list of `{label, disabled}` and stores each
  button's place in `*ButtonIndex`; `OnButtonClick(ev)` compares `ev.Index`. `StartDLCButtonIndex` stays 0 when that button is not shown, so
  labels must be read back from the bar, not rebuilt from the places.
- OBSERVED: `EventData.Index` is at +0x2C. `FilterButtonInput(int, name, byte)` puts its answer at +0x10; event 0 = pressed, 1 = released.
- OBSERVED: path to the menu: local controller, `HUD`, `MenuManager`, `MainMenuView`, `ButtonBar`; it is on screen when it is last in `ViewStack`.
- OBSERVED: a new profile opens the brightness screen on top. Closing it does not refill the list, so our button is still in it.
- OBSERVED: setting `selectedIndex` moves the highlight, and reading it gives where the player moved it to.
- Keys posted to the game's own window (`PostMessage`) go the player's whole way, also on a hidden desktop, without touching the owner's keyboard.
- The list is changed only from `PlayerController.PlayerTick`, when no movie or menu script is half-way.
- Test runs use a buffer instead of the Windows clipboard, which all desktops share, so the real Copy Invite and Paste Invite are NOT tested.
- Test runs: a mouse locked to one spot was the owner's editor (dragging a camera), not the game; the launcher ignores that now.
- OBSERVED once: filling the menu failed five ticks in a row and the menu then gave up for good. It now tries again every 0.5 s and logs the
  call that failed. The failure has not come back, so the cause is a GUESS: a name lying across two memory regions was read as cut short, and
  the function was not found. `ReadableSpan` handles that; only the offline tests have run since, which do not cover it.
- OBSERVED: Windows Defender blocked the build with `ReadableSpan` (`Trojan:Win32/Bearfoos.A!ml`), also in each folder it was copied to after the
  owner had allowed one file. The build before it, tested below in README, was not blocked.

The CO-OP page starts the game (2026-12-24)
- DERIVED: every button above Options starts a game (Continue, New Game, Load Game...), except Recordings. The page shows the same labels and
  passes a click on as `OnButtonClick` with that place. OBSERVED with real keys: New Game opens the difficulty screen, Escape there comes
  back to the CO-OP page with the friend still connected, then difficulty, save slot, the two intro texts and the level; three guests
  who joined from their menus were taken there (`menustart`, four copies).
- Text is a row with `disabled` set: no click, no hover. DERIVED (ButtonBar.handleInput in Manager.gfx): the arrow keys do stop on such a row, so
  the mod moves on from there. OBSERVED: a first row that was disabled before keeps no highlight when it becomes a button, so text comes last.

Bugs found by reading everything again (2026-12-24), each fixed with an offline test unless noted
- Memory: a guest took the slot in LEAVE and PLAYER_STATE from the network unchecked and wrote outside `left[8]`.
- A host with seven guests fell behind after a level load: 32 packets a frame, now 128.
- A guest still waiting for the host sent its own save's progress to everybody on connecting.
- A guest at the main menu kept "everybody died" from happening; a checkpoint only a dead friend had reached was lost.
- Two enemies could share an id; an enemy could change its target during a killing scene; a guest's enemy could stay invisible.
- Co-op kept ticking while the game shut down (no test).
- OBSERVED: with four copies on one PC (640x480) the graphics card uses about 9 GB together with two more copies.
- OBSERVED: the texts of a new game are a frame of the main menu view without a button bar (`bShowingIntroMsg`). After Load Game has been opened once, the game refills its list on every return, and filling then failed with GetObject. The mod now leaves the menu alone there and in a closed movie. BoolProperty bit mask: property +0xB0.

The pause menu (2026-12-24)
- DERIVED (script listings): `OLUIFrontEnd_PauseMenu` is in the same movie and has the same `ButtonBar`. Its script uses fixed places (Return 0, Options 1,
  Save Slot 2 if present, then Exit), so our row sits at 1 and clicks below it are passed on one lower. OBSERVED for Options; the others were not pressed.
- OBSERVED: the host's own copy really pauses and `PlayerController.PlayerTick` stops, so the page runs from `OLHUD.Tick`. The network goes on: neither
  side went 1 s without hearing the other. DERIVED, not tested: enemies run on the host's copy, so they stand still for everybody meanwhile.

### 16.16 Shared cutscenes (src/coop_scene.c, src/ol_scene.h, 2026-12-24)

First thing two real players reported: only one of them saw a cutscene, or both at different times.

How the game starts them
- Kismet (UE3's level scripts) starts every cutscene. OBSERVED: every op passes `USequence::QueueSequenceOp`, RVA 0x6DCE90 (sequence, op, front), also a
  running timeline each frame. An event or action can be held there and let go later.
- `USequenceEvent::ActivateEvent`, RVA 0x6DE1B0 (event, originator, instigator, outputs or NULL, front, queued), checks neither bEnabled nor MaxTriggerCount.
  OBSERVED: it starts the scene in a copy whose trigger was not touched.
- A scene's id is a hash (FNV-1a) of the lower-case path package.theworld.persistentlevel.main_sequence.name, the same in every copy.
- All 145 scenes were read from the level files. Shared: the ones both players would notice. Local on purpose: levers, deaths, climbs, camera tutorials.

Kinds: HOLD waits until everybody is within 6 m. PULL (chases, falls, the raft) starts for all at once. OWN follows a walk with Lynn or Jessica, which each
copy has to end first; somebody without a walk counts as there when near a friend who waits. A dead, loading or absent player is waited for 15 s at most,
one who is down 35 s, one who just stands elsewhere without limit; the host can start it.

What broke, and why
- `OLPawnLynn` and `OLPawnJessica` are of the enemy class. As host-run enemies their walk never ended on a guest. Now every copy runs its own.
- OBSERVED: before a timeline the game may walk the hero to its mark at walking speed. One pulled in from 57 m took 28 s, and the timeline then never
  started. With `FixedDuration` (+0x174 of `OLSeqAct_HeroControl`) set to 1 s it does. Why it did not go on is UNKNOWN.
- OBSERVED: a scene that changes the map relies on triggers on the way there (show the next map, unpause the timeline). A player brought past them gets a
  frozen picture or falls out of the map. `kSceneBefore` sets those off with the scene.
- OBSERVED: a level is in the world's list some 250 ms before its sequence hears remote events. An event raised in between is lost, and with it the
  cliff fall: its camera never came. The mod waits until that sequence has a parent.
- OBSERVED: some map changes move the player by a distance (`OLSeqAct_TeleportRelative`), not to a place. A player fetched from elsewhere landed beside
  the cliff and his scene did not end. `kSceneFromTrigger` lists these scenes; he is put at the trigger first.
- A held trigger's level can be streamed out; it is let go then.
- Launching with `Map#Checkpoint` dies with "Could not find a starting spot" when the checkpoint's level is not in that map. `Crash_Persistent#Checkpoint`
  works for all, and is what the mod itself uses.

`tests/scenes.tsv` lists where each one is; `run_test_client.ps1 -Pair -Test scene -Scene ID` runs one.

### 16.17 The host's commands (src/ol_admin.h, 2026-12-24)

- God mode is bit 2 at controller +0x26C (DERIVED, works in the game). Deaths after a deep fall come from a mark in the landing animation (0xD80D00).
- Turning a player needs the hero, the controller and the eye rotation (+0x7E80) together; the controller alone is undone (OBSERVED).
- Line check 0x56F030, body extent 0x39EAA0, SetLocation 0x56B540. Supplies are at controller +0xC80 to +0xC8C (all OBSERVED).
- The host's checkpoint order is a counter in the checkpoint event, so guests reload even when they are there already.
- Limits: No Damage does not stop bottomless falls or deaths the story orders. Bring waits up to 10 s until the player is free, 60 s with a level load.
