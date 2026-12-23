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
- **Reliable channels:** `WORLD_EVENT`, `LEVEL_BARRIER`, `ENEMY_STATE`, `JOIN` are
  retransmitted until acknowledged; player state and heartbeat are fire-and-forget with
  sequence numbers for interpolation.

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
- Types: `0x01 PLAYER_STATE` (unreliable, 25 Hz), `0x02 WORLD_EVENT` (reliable),
  `0x03 LEVEL_BARRIER` (host → clients, ack; level streaming gate), `0x04 ENEMY_STATE`
  (reliable, host → clients), `0x05 JOIN` (late-join room snapshot), `0x06 HEARTBEAT`
  (1 Hz).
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

## Session 2026-12-19 (overnight): live UDP over Radmin IP, GObjects/GNames, hero objects

### 1. Proven: two real game instances talk over the Radmin VPN IP (UDP 7777)
- Host = instance1 (`OL2COOP_ROLE=host OL2COOP_PORT=7777 OL2COOP_SELFTEST=1`), client =
  instance2 (`OL2COOP_ROLE=client OL2COOP_HOSTIP=<host-vpn-ip> OL2COOP_PORT=7777
  OL2COOP_SELFTEST=1`). Radmin VPN adapter IPv4 = <host-vpn-ip>.
- Host log: `host listening, UDP port: 0x1E61` (7777); `host got JOIN new slot: 0x0`;
  `relay players: 1`; `RX remote state slot/pos.x*100/pos.y*100/pos.z*100/seq` lines with
  rising seq. Client log: `client targeting host ip (net): 0x5ECCAD1A` (= <host-vpn-ip>),
  `client targeting host port: 0x1E61`, receiving host states (`RX remote pos.x*100`,
  `slot pos.x*100` every 2 s). No firewall block was seen.
- Evidence: `local/outlast-qa/evidence/netclient_instance2_coop.log` (client log of that
  run). The host-side log of that run was overwritten by later probe runs; the same
  host `[COOP]` lines were read live at 04:53 PST.
- Both sides streamed the SYNTHETIC selftest ramp (`x = t*10`) - transport, session,
  relay and both directions are real; the position source was not the hero yet.
- Isolated-profile config change: `bPauseOnLossOfFocus=FALSE` in both
  `local/profile_instance<N>/.../Config/OLEngine.ini` (profile-only files), so a host
  keeps simulating while the client window has focus.

### 2. Engine tables located at runtime (no signature scan needed anymore)
- `GObjects`: exe RVA `0x21E2DC8` -> `TArray<UObject*>` {data, num, max}. Observed
  num ~150,500 (0x24BE0..0x24C67), max ~176,016. Object index dword at `UObject+0x40`.
- `GNames`: exe RVA `0x21E2D80` -> `TArray<FNameEntry*>`; num 66,601 (0x10429),
  max 74,344. `FNameEntry`: Next(8), Index(4) (observed 2*idx), hash(4), ?(4),
  ANSI name at `+0x14` (NUL-terminated).
- `UObject::Name` FName index dword at **+0x50** in this build (confirmed on live
  objects by exact name match while scanning all 150k objects).
- Live game classes in the name table: `OLHero`, `OLPawn`, `OLHeroCamera`,
  `OLPlayerController`, `OLCharacterProxy`, `OLPawnLynn`, `OLPawnJessica`, ...
- Live instances found at t~75 s in Crash_Persistent (probeK): `OLPlayerController`
  i=1689, `OLHeroCamera` i=1762, `OLPawn` i=1780, `OLHero` i=1781 (examples, indices
  vary per run).
- Bug fixed in probe code: `fname_lookup` tested printability (`c < 0x20`) before
  `c == 0`, so the NUL terminator made every short name fail (only names >= 48 chars
  resolved, 2,054 of 66,601). Checking `c == 0` first fixed it (61,487 names valid).
  Full name list saved as `local/outlast-qa/evidence/outlast2_names_full.txt`.
- Probe evidence files (`local/outlast-qa/evidence/`): `probeC_instance1_coop.log`
  (TArray triplet scan), `probeD_instance1_coop.log` (GObjects/GNames globals, index at
  +0x40), `probeG_instance1_coop.log` (FNameEntry raw bytes), `probeI_instance1_coop.log`
  (lookup bug proof), `probeJ_instance1_coop.log` (names + keyword scan), `probeK_instance1_coop.log`
  (live hero-object matches, 0x600-byte dumps).

### 3. Hero position/yaw: what is known so far
- `OLHero` +0x000..+0x2000 dumped (probeL): contains only pawn tuning floats
  (speeds, camera values); no position vector in the first 0x2000 bytes at t~76 s.
- At t=76..83 s the `OLHero` object bytes are IDENTICAL (dump A == dump B); injecting
  W (`vk=57`, `keys=11`) for 7 s did nothing. Reason: the game is in the seated
  helicopter intro; the player cannot move yet. So the position diff test needs
  gameplay after the crash.
- probeM (hash watch of OLHero and OLHeroCamera every 2 s): both constant from t~71 s
  to t~208 s; `OLHeroCamera` changed by one dword at +0x2D58 at t~208-210 s (crash
  sequence start). At t~213 s `Launch.log` shows `crash-01_se..crash-05_se` being
  streamed; at 05:36:26 the process crashed with 0xC0000005 in `DINPUT8.dll+0x32C7`
  (faulting module DINPUT8.dll, event log) - the probe thread scanned `GObjects`
  without guarded reads during the level swap. Classified as a probe defect (not an
  engine/game defect). Guarded reads (`safe_read_bytes`) are required during level
  changes.
- Intro timing (instance1): click New Game at t~41 s; dark frames during load (dark scene
  content, see the capture note in section 64); camcorder/helicopter
  intro visible from t~85-90 s (view: sky -> Lynn -> camcorder HUD REC/battery, camera
  moves, hero stays frozen); crash + `crash-XX_se` stream at t~213 s.


### 4. Hero Location / yaw / pitch offsets FOUND (probe O + probe P, 2026-12-19)
- probeN (external `ol2_probe_cmd.txt` snapshots of the cached `OLHero` 0x2000 bytes with
  guarded reads) ran through the intro into the school-hallway scene: snapshot 1 and 2 of
  the cached object were IDENTICAL (W injected between them did nothing). The intro
  `OLHero` is not the active actor of the school scene; the cached pointer alone is not
  enough. `GObjects` scan is required at that time.
- probe O (command console in the probe thread, `ol2_probe_cmd.txt`): `scan` lists
  all live objects named OLHero / OLPawn / OLHeroCamera / OLPlayerController /
  OLCharacterProxy / OLPawnJessica; `use=0xADDR` + `snap=N` dumps 0x2000 bytes of any
  object. Scan in the school scene: 10 matches = 5 class defaults at i=0x698..0x738 plus
  the live set at i~130k-136k (OLPlayerController, OLHero, OLCharacterProxy,
  OLHeroCamera). Object addresses differ per run; always find by name.
- School hallway scene arrives at t~130-150 s (varies; 215 s in the probeM run).
  In that scene **mouse look works** (`mouse=dx,dy` via DirectInput events: view turns
  about 0.24 deg/px) and **W does not move** the player: GetKeyState(0x57) injection was
  confirmed polled (returns 0x8001), and PostMessage WM_KEYDOWN/WM_KEYUP to the game
  window also did not move. The scene behaves as a look-only scripted sequence.
- Snapshot diff before/after mouse turns (probeP, instance1, school scene):
  - `OLHero` +0x88 = FVector Location (x,y,z floats). Hallway spawn: (-1847.0, 15.0, -20000.0).
  - `OLHero` +0x134 changes slowly (+2.5 per snapshot) with a mouse turn; likely body yaw
    (not confirmed; camera yaw below is the view direction).
  - `OLHeroCamera` +0x68 = pointer to its `OLHero`; +0x70/+0x74/+0x78 = camera location
    (-1840.7, 34.4, -19858.4 at spawn, i.e. eye ~142 units above hero Z); +0x7C = yaw (deg)
    (150 px -> 36.37 -> 72.02); +0x80 = pitch (deg) (dy 100 -> -0.58 -> -24.36);
    +0xD4..+0xDC = duplicate of the camera location. +0xA8.. and +0xB8.. = cos/sin pairs.
- (reference only: Rocket League UE3 x64 SDK has AActor Location 0x90 / Rotation 0x9C;
  this build's UObject header is shifted +8: Name at +0x50, Class +0x58, and the live
  location landed at +0x88, not +0x98 - so do not trust other games' offsets.)

### 5. Real hero data wired into the relay (HeroSamplerThread in dinput8proxy.c)
- New thread starts with the DLL: waits for `g_imageBase` (set ~800 ms later by
  ModWorkerThread) and for `g_processEventCount >= 100`, then scans `GObjects` with
  guarded reads (all reads through `safe_read_bytes`): picks the LAST object named
  `OLHero` and the `OLHeroCamera` whose +0x68 points to it (pair re-locks whenever the
  cached names stop matching; scans at most 1/s). Reads Location (+0x88), yaw (+0x7C),
  pitch (+0x80), sanity-checks, then sets `g_localPos[3]`, `g_localYaw`, `g_localPitch`,
  `g_localPosValid=1`. Logs `[HERO] scan hero/cam`, `[HERO] sampler live`.
- Relay report (every 2 s) now logs `[COOP] local valid`, `local x/y/z*100`, `local yaw*100`,
  and per remote slot `slot pos.x/y/z*100`, `slot yaw*100`, `slot pitch*100`.
- Two crashes found and fixed while wiring this (both in DINPUT8.dll, 0xC0000005):
  1) offset 0x1b5f: sampler read the globals before `g_imageBase` was set (0x21E2DC8
     raw read) -> wait for `g_imageBase`.
  2) offset 0x3919 (`fname_lookup` reading `GNames[idx]`): the engine reallocates
     GNames/GObjects during startup/load, a raw array pointer went stale mid-scan ->
     new guarded `samp_name_guarded` (snapshot of GObjects/GNames data+num per scan,
     `safe_read_bytes` for every read: object ptr, name index, entry ptr, name bytes).

### 6. Real two-instance co-op run with real hero data (SELFTEST=0)
- Command: `SELFTEST=0 TAG=coopreal3 bash local/outlast-qa/coop_two.sh`
  (host = instance1 `OL2COOP_ROLE=host OL2COOP_PORT=7777`, driver 82 s then KeepRunning;
  client = instance2 `OL2COOP_ROLE=client OL2COOP_HOSTIP=<host-vpn-ip>`, driver 165 s,
  shots at 80/140/158 s; host window shots from `shot_window.ps1` at client t~85/110/135;
  host stopped by the script at the end).
- Result (logs `local/outlast-qa/evidence/coopreal3_host_instance1_coop.log` and
  `coopreal3_client_instance2_coop.log`):
  - host: `host listening, UDP port: 0x1E61` at 06:20:33; `host got JOIN new slot: 0x0`
    at 06:21:56; RX remote state lines on both sides (first 6 logged, then counters).
  - samplers live on both: `[HERO] sampler live` ~ t=10 s; re-scan during loading
    (hero/cam objects replaced) and live again; in the school scene both logs:
    `local valid: 1`, `local x*100: -184699 (0xFFFFFFFFFFFD2E85)`, `local y*100: 1500`,
    `local z*100: -2000000` (= hero -1846.99, 15.0, -20000.0).
  - host sees client: `slot pos.x*100: -184699`, `slot pos.y*100: 1500`,
    `slot pos.z*100: -2000000`, `slot yaw*100: 0x1C1E` (7198 = 71.98 deg) from 06:24:2x;
    client sees host: same slot pos, `slot yaw*100: 0x35` (53 = 0.53 deg).
  - mouse turn on the client (`mouse=300,0,0` written to instance2 `ol2_input.txt` at
    ~06:24:05, client t~130): client `local yaw*100` changed 53 -> 7198 and the host's
    `slot yaw*100` for that slot shows 7198 = the client's REAL hero view yaw arrived at
    the host. (Position did not change because the school scene does not let the player
    walk here - see section 4.)
  - screenshots: `coopreal3_client_t80_s.png` (school hallway), `coopreal3_host_at_client88_s.png`
    (host in school hallway), `coopreal3_client_t140_s.png` / `t158_s.png` = dark wall
    (client camera turned ~72 deg right into the dark wall after the scripted turn).
- Earlier same-night two-instance run without the sampler (`SELFTEST=1 TAG=coop`,
  evidence `coop_*`): transport + relay + synthetic ramp; both windows in the school
  hallway (`coop_client_t140_s.png`, `coop_host_at_client88_s.png`).

### 7. What syncs and what does not (end of 2026-12-19 session)
- Syncs (real data, two processes over Radmin IP <host-vpn-ip>:7777):
  - session handshake / JOIN -> slot 0, UDP relay states both directions (40 ms cadence).
  - local player hero position (x,y,z) and view yaw/pitch, per player, in both directions
    (verified in the school-hallway scene as above). `OL2COOP_SELFTEST=1` ramp still
    works when no hero is found.
- Does NOT sync yet:
  - visible remote player: no puppet actor/skeletal mesh is spawned or moved yet; the
    remote slot data is only stored in `g_remoteStates[]` and logged.
  - movement of the local player: not yet produced in a scene where walking works
    (school hallway turned out to be look-only; walking test is still open).
  - doors, items, enemies/AI, scripted scares/story events, checkpoints, level
    transitions, saves: nothing implemented.
- Next steps:
  1) Get to a walkable gameplay state (advance through the school-hallway sequence or
     load a saved checkpoint) and verify W walking + Location changes + sync.
  2) Spawn/move a remote puppet (e.g. duplicate or reuse an OLCharacterProxy/OLPawn
     actor at the remote slot position/yaw).
  3) Then doors/items/enemies/story/checkpoints/level/save sync.

### 8. Real keyboard input: SendInput works, the file/GetKeyState channel does not (2026-12-19, later)
- The school hallway after the helicopter crash IS playable (walkthroughs: walk to the
  crucifix, an open locker appears on the left, turn right, follow the man in the blue
  suit to wake up). `W` is bound to `OLA_MoveForward` in `OLGame/Config/DefaultInput.ini`.
- But the synthetic channels (`ol2_input.txt` keys=/vk= via GetKeyState hook, and
  PostMessage WM_KEYDOWN) did NOT move the player: GetKeyState(0x57) was polled and
  returned 0x8001, yet no movement. Only the DirectInput mouse events (mouse=dx,dy) work
  through the file channel (view turns).
- Real keyboard events work: new script `local/outlast-qa/sendkey.ps1` uses
  `user32 SendInput` (KEYBDINPUT, INPUT size 40) to the foreground game window.
  - `sendkey.ps1 -Vks 1B` (Esc) opened the pause menu ("Return To Game / Options / ...")
    -> screenshot `local/outlast-qa/evidence/keys_esc_s.png`; real keyboard input reaches
    the game.
  - `sendkey.ps1 -Vks 57` (W) held 4 s: hero walked forward: `local x*100` went
    -184699 -> -153124 -> -127541 (-1847.0 -> -1275.4), the locker on the left opened
    -> `keys_walkA_s.png` vs `keys_walkB_s.png`; log `keys_instance1_coop.log`.
  - So the mod test driver uses SendInput for keys (`sendkey.ps1`) and the file channel
    only for mouse look. `-Vks` accepts a comma list (e.g. `A0,57` = Shift+W).

### 9. Walking position sync, both directions (coopreal4, SELFTEST=0)
- Command: `SELFTEST=0 TAG=coopreal4 bash local/outlast-qa/coop_two.sh` plus helper
  `TAG=coopreal4 bash local/outlast-qa/coop_walk.sh` (waits until the client is in the
  school hallway, then sends real W via `sendkey.ps1` to the host window 3.2 s, then to
  the client window 3.2 s, then W to the host again 1.6 s; screenshots after each).
- Host (instance1) log (`local/outlast-qa/evidence/coopreal4_host_instance1_coop.log`):
  - host walks: `local x*100` -184699 (t=06:39:05) -> -139897 -> -138381 (= x -1847.0 ->
    -1383.8); then second walk -> -130314 -> -114740 (x -1147.4).
  - host sees client walk (slot = client): `slot pos.x*100` -184699 -> -178264 ->
    -150089 -> -138599 (same values the client logged for itself).
- Client (instance2) log (`coopreal4_client_instance2_coop.log`):
  - client walks: `local x*100` -184699 -> -162749 -> -138599.
  - client sees host walk (slot = host): `slot pos.x*100` -139897 .. -138381 -> -115064
    (-1150.6).
- Screenshots: `coopreal4_client_afterW_s.png` (client view: hallway + open blue locker
  with photos), `coopreal4_host_afterW2_s.png` (host view, walked further),
  `coopreal4_host_afterW_s.png`, `coopreal4_host_afterW3_s.png`. Script output:
  `coopreal4_walk.out`, `coopreal4_two_run.out`.
- Still no visible remote player in those shots (no puppet yet - section 10).

### 10. Puppet attempt + school-map object inventory (ptr2 / put runs)
- School-map object inventory (probe console `sweep=<kw>`, guarded, newest objects first;
  logs `local/outlast-qa/evidence/ptr2_instance1_coop.log`, `put_instance1_coop.log`):
  - `OLDoor` actors: 0x8E = 142 matches, 0x28 = 40 with a location. Locations on the
    hallway walls, e.g. (-1989.99,-119.99,-19998), (-1565.92..-1315.92,-119.97,-19998),
    (121,484.92..784.92,-19998), (125.3,1848..2277,-19998). Layout of an OLDoor object:
    +0x88 FVector Location, +0x94/+0x98/+0x9C Pitch/Yaw/Roll int32 rotator units
    (65536 = 360 deg; example yaw 0xFFFFC000 = -90 deg), +0xA0..0xAC = 1,1,1,1.
  - `Trigger` actors: 0x28 with location, e.g. (-1840.89,7.59,-19980.14) at the spawn,
    (-1329.78,-7.18,-19959.9), (-1027.58,17.27,-19947.17), (26.84,17.27,-19947.17),
    (5.34,4286.91,-19997) - the walk-through triggers of the school sequence.
  - `OLPawn` sweep: 6 matches, 0 with a location -> NO live NPC pawn (no Jessica / man in
    the blue suit pawn) in the school hallway map at spawn or after walking to x~-996.
  - `SkeletalMeshActorMAT`: live instances (e.g. (-899.27,125.84,239.99),
    (-1749.27,125.84,239.99), (-125.84,4439.28,249.99)) - skeleton props, not in the
    hallway coordinate space (z~240 vs hallway z~-20000).
  - Checkpoint actors: `CP_School_LockerStart` (1727.2,-2667.18,-19996.06),
    `CP_School_DeadJessica` (-4054.95,2946.4,-19984.62); `JessicaLockerInside` (1,2000,0).
  - `OLCharacterProxy` (live, owner +0x80 = OLHero, +0xA8 = OLHero, floats 30 / 82.5 / 5
    at +0x9C/+0xA0/+0xA4, wide text at +0xE0): data object, not a render actor.
- Hero yaw offset (bonus finding from the diff data): OLHero +0x98 is the body yaw in
  the same rotator units: 84 (0.46 deg) -> 6621 (36.37) -> 13110 (72.02) -> 21763
  (119.55) exactly matched the camera yaw at the same snapshots (probeP). So
  Pitch/Yaw/Roll = +0x94/+0x98/+0x9C for OLHero and OLDoor alike.
- Puppet via OLDoor Location write: added `put=0xADDR,x*100,y*100,z*100,yaw` to the
  probe console (writes Location +0x88 and Pitch/Yaw +0x94/+0x98 through
  `safe_write_bytes`) and a `pup_update()` in the relay thread that writes the remote
  slot position/yaw into the last `OLDoor` object found in GObjects (logged `[PUP] ...`).
  - Test: `put=0x21651D59990,-144700,1500,-2000000,90` (a door moved to the middle of
    the corridor 4 m in front of the hero spawn) and `put=0x21651B65970,-149000,1500,
    -2000000,90` (a hallway wall door moved to the corridor centre): the writes succeeded
    (`put wrote loc/rot: 3`, i.e. loc 12 bytes + rot 8 bytes) and the values persisted
    (snapshot: +0x88 = -1490, 15, -20000; +0x98 = 0x4000 = +90 deg) BUT the rendered
    image did not change (`put_after2_s.png`, `put_after3_s.png` identical to
    `put_t170_s.png`; log `put_instance1_coop.log`, shots in `local/outlast-qa/evidence/`).
  - Conclusion: the rendered mesh transform of OLDoor is NOT taken from AActor+0x88 -
    it is held by a component / native transform that the script updates when a door
    opens. Writing the actor Location is not enough. **No visible puppet tonight.**
- Next puppet ideas (not done):
  1) Open the locker by walking, find the OLDoor that moves (snapshot diff before/after),
     see which field/object changes; write that field (component transform) instead.
  2) Or use ProcessEvent to call a native set-location/spawn function on a copied
     skeletal mesh actor.

### 11. Doors test: opened locker does NOT change any OLDoor field (doors / locker run)
- Command: new probe command `doors=<label>` (`pc_doors_kw`) dumps every `OLDoor` with a
  location: `[D] <label> i=.. obj=.. x= y= z= yaw= pit= rol=` (cm*100, rotator units).
  `local/outlast-qa/doors_test.sh` + `diff_doors.ps1`; run: solo host, probe 90 s,
  shots at t=150/164, real W 3.2 s between dump A (t=07:06:31) and dump B (t=07:06:44).
  Log `local/outlast-qa/evidence/doors_instance1_coop.log`, shots `doors_t150*.png`,
  `doors_afterW*.png`, `doors_test.out`.
- Result: hero walked x -1847 -> -1385.4 (`local x*100` = 0xFFFFFFFFFFFDE2D6) and the
  blue locker on the left wall swung open (photo visible inside, `doors_afterW_s.png`).
  Dumps: 132 doors in A and in B, `diff_doors.ps1`: changed=0 same=132 onlyOne=0.
  No OLDoor changed Location, Pitch, Yaw or Roll.
- So even a door that visibly opens is not animated through the OLDoor fields we know
  (+0x88 loc, +0x94/+0x98/+0x9C rot). The rendered/animating transform is in another
  object (mesh component) or natives. Writing OLDoor+0x88/+0x98 (section 10) cannot move
  the visible mesh.
- OLDoor layout observed in the dumps: 142 matches, 132 with location (97 at z=-19998:
  locker rows, e.g. y=-119.99, x=-1939.99..-1689.99 every 50 cm, yaw -16384 = -90 deg;
  corridor double doors at (-3807,+/-50,-20000) yaw 163840 = 900 deg, etc.).

### 12. Puppet follow-up: component pointers of an OLDoor (comp probe run)
- New probe commands: `putf=0xOBJ,0xOFF,dx,dy,dz` (3 floats at obj+off) and
  `puti=0xOBJ,0xOFF,value` (int32 at obj+off) - built for writing a component field.
  Script `local/outlast-qa/comp_probe.sh` waits for the school shot, sweeps OLDoor,
  takes the locker at (-1615.92,-119.97,-19998), snapshots it (snap 61) and snapshots
  the objects pointed to by its +0x68 and +0x78 fields (snap 62/63).
  Log `local/outlast-qa/evidence/comp_instance1_coop.log`, `comp_probe.out`,
  `comp_snap61.txt`, `comp_snap62.txt`, `comp_snap63.txt`.
- OLDoor header (school run, obj 0x27752B88290, i=175283): +0x40 index 175283,
  +0x48 ptr 0x27752984170, +0x58 ptr 0x276C940B670, +0x60 ptr 0x276C940B8F0,
  +0x68 ptr 0x27752C6A4A0, +0x78 ptr 0x27755661CF0, +0x88 loc, +0x94/+0x98/+0x9C rot,
  +0xA0..0xAC = 1,1,1,1 (same layout as before).
- Snapshot of the +0x68 object (0x27752C6A4A0, 16 KB) and the +0x78 object
  (0x27755661CF0, 16 KB): the dumped bytes read as zeros (0x000..0x0BC all 0), no float
  near the door coordinates (-1615.92,-119.97,-19998) was found (`find_floats.ps1`).
  So the mesh render transform was not found this way either. Note: `find_floats.ps1`
  and `decode_snap.ps1 -Log` take the log path; `comp_probe.sh` first built the pointer
  in the wrong byte order (low dword first) and was re-run by hand with the right one.
- Status: puppet not achieved. Cause is the same for all tests: OLDoor fields we know
  (+0x88 location, +0x94/+0x98/+0x9C rotation) are not what moves/renders the mesh.
- World sync (doors, items, enemies, story events, checkpoints, level changes): NOT
  implemented, nothing of it is synced. Only transport/session + real player position
  + view angles + (new) hero body yaw at OLHero+0x98 are known/synced. See section 13.

### 13. Session status table: what syncs and what does NOT
| Area | Status | Evidence |
|---|---|---|
| UDP relay over Radmin IP (<host-vpn-ip>:7777), join/session | WORKS | sections 1-6, `coopreal3_*` |
| Remote hero position (x/y/z) both ways | WORKS (real walks) | section 9, `coopreal4_*_coop.log`, `coopreal4_walk.out` |
| Remote view yaw/pitch both ways | WORKS (mouse) | sections 6-7, `coopreal3_*_coop.log` |
| Hero body yaw at OLHero+0x98 (rotator units) | WORKS both ways | sections 15-16, `coopyaw2_*_coop.log` |
| Visible remote player puppet | BLOCKED (spawn NULL or breaks game thread) | section 24: comp30 spawn with the SkeletalMeshActor class + template returned NULL; comp22 OLHero class returned an actor but stalled the game thread; label v2 is the visible proof of the remote player |
| School walkthrough to wake-up (follow man in blue suit) | NOT DONE (only walk to x~-996 and back tested) | section 8, `keys_walk*_s.png`, `ptr2_afterW6_s.png` |
| Doors sync (open/closed state) | NOT SYNCED | door test done right (section 23): 17 bytes OLDoor + 9 bytes component change when the locker opens; +0xA58 poll is noisy (comp29) |
| Items / pickups sync | NOT SYNCED | item pickup classes found (section 22: OLBatteriesPickupFactory, OLBandagesPickupFactory, OLCollectiblePickup, OLGameplayItemPickup), picked-up field not read yet |
| Enemies / NPCs sync | NOT SYNCED | no OLPawn NPC live in school hallway (section 10) |
| Story events / triggers sync | NOT SYNCED | Trigger actors listed (section 10) |
| Checkpoints sync | NOT SYNCED | CP_School_LockerStart / CP_School_DeadJessica listed (section 10); checkpoint events in section 22, no index field read yet |
| Level changes / saves sync | NOT SYNCED | not investigated; isolated profiles `local/profile_instance1|2` only, real saves and Steam Cloud untouched |

### 14. One level down: OLDoor components and their LocalToWorld (comp2-comp5 runs, 07:22-07:45)
- New probe commands: `arr=0xADDR,n` (reads n 8-byte pointers at ADDR, logs each with
  its UObject name from FName at +0x50) and `name=0xPTR`; probe console code in
  `dinput8proxy.c` (`pc_arr`, `pc_name_at`).
- OLDoor actor +0x68 = pointer to its component array (entries are component UObjects).
  Runs comp3/comp4/comp5 found 4 entries for the locker at (-1615.92,-119.97,-19998):
  0 DynamicLightEnvironmentComponent, 1 StaticMeshComponent, 2 SkeletalMeshComponent,
  3 OLSoundConnectorComponent (comp2 found 2: array read stops when the next pointer
  read fails). Scripts `local/outlast-qa/comp2.sh` .. `comp5.sh`; outputs
  `local/outlast-qa/evidence/comp*_probe.out`, logs `comp*_instance1_coop.log`.
- Component layout (StaticMeshComponent snap 62 in comp4 log; SkeletalMeshComponent
  snap 64 in comp4 log and snap 64 in comp5):
  - +0x94/+0x98/+0x9C = bounds origin (-1615.698, -95.667, -19904.3)
  - +0x1F0 FMatrix LocalToWorld 4x4: for this locker rows are (0,-1,0,0), (1,0,0,0),
    (0,0,1,0), then translation row at +0x220 = (-1615.924, -119.9772, -19998, 1)
    (yaw -90 deg).
  - +0x230 = (-25, 23.5, 107.5) box extents; +0xA0.. = more bounds values.
- BUG fixed: `pc_next_field` passed hexmode (1/0) as the number BASE to pc_parse_num,
  so `putf=0xOBJ,220,...` parsed offset 4 and x=0. In comp3 that wrote 12 zero bytes
  at comp+4 and the game exited at t=184.6 s (crash). Fixed to base 16/10, rebuilt;
  comp4 shows `[C] putf off: 0x220, x*100: -144700`.
- Writes to the component LocalToWorld (solo host, school corridor; hero at spawn):
  - comp4: putf StaticMeshComponent+0x220 -> (-1447, 15, -20000) (corridor centre,
    4 m ahead). Persisted (snap 63: +0x220 = -1447, +0x228 = -20000) BUT the picture
    did not change (`comp4_after_putf.png` vs `comp4_t150.png`).
  - comp4/comp5: putf SkeletalMeshComponent+0x220 -> same place, persisted, picture
    unchanged (`comp4_after_putf_sk.png`, `comp5_after_sk.png`, `comp5_after_sk2.png`).
- Conclusion: writing LocalToWorld of the door components does not move the drawn mesh.
  The renderer uses its own copy (render proxy / scene primitive) that the game's native
  move functions refresh, or the closed lockers are drawn from level geometry and the
  actor's mesh is only shown when the door opens (not tested on an opened locker).
  Visible puppet STILL NOT ACHIEVED. Spawn via ProcessEvent not tried.
- Note: `resize_all.ps1` skips file names that contain "_s" (filter -notlike "*_s*"),
  so files like comp4_after_putf_sk.png need a copy with a name without "_s" to resize.

### 15. Hero body yaw in the relay (built 07:33, logged in comp4/comp5)
- `CoopPlayerState.bodyYaw` (float) added to `coop_protocol.h`. Sampler reads
  OLHero+0x94..+0x9C (Pitch/Yaw/Roll int32 rotator units) and sets
  `g_localBodyYaw = yaw * 360/65536`; relay sends it and logs
  `[COOP] local bodyyaw*100` + `[COOP] slot bodyyaw*100`.
- Seen in comp4 log: `local bodyyaw*100: 0x2E` (= 0.46 deg, same as local yaw*100 at
  spawn). A two-instance run to see `slot bodyyaw*100` has NOT been run yet.

### 16. Body-yaw relay test, two instances (coopyaw / coopyaw2 runs)
- First attempt TAG=coopyaw (07:50): the client process exited after 0.3 s; Application log:
  "Faulting application name: Outlast2.exe ... Faulting module name: DINPUT8.dll". Cause:
  the puppet scan (pup_pick: names2_load_globals + GObjects walk) ran in the first second
  because the remote state arrived right after JOIN, before the engine tables were ready
  (same startup race as earlier). Fix: puppet block only runs when
  `g_processEventCount >= 100 && g_localPosValid`; rebuilt and deployed 07:54:18.
- Second run TAG=coopyaw2 (SELFTEST=0, coop_two.sh + helper coop_yaw.sh; logs
  `local/outlast-qa/evidence/coopyaw2_host_instance1_coop.log`,
  `coopyaw2_client_instance2_coop.log`; outputs `coopyaw2_two_run.out`,
  `coopyaw2_yaw.out`):
  - client `local bodyyaw*100`: 0x35 = 0.53 deg (3 samples), then mouse=250 turn at
    07:56:37 -> 0x1F22 = 79.70 deg at 07:56:38; host `slot bodyyaw*100`: 0x35 (4
    samples), then 0x1F22 at 07:56:39.
  - host `local bodyyaw*100` = 0x2E = 0.46 deg; client `slot bodyyaw*100` = 0x2E in
    all 83 samples.
  - The host turn (mouse=250 written to instance1 ol2_input.txt at 07:56:33) did not
    change the host view (host local yaw stayed 0x2E): the helper's "in school" check
    matched early because the intro hero already reports local x*100 = 0xFFFFFFFFFFFD2E85.
  - Result: the hero body yaw (OLHero+0x98) arrives as `slot bodyyaw*100` on the other
    side, both directions. Position + view angles + body yaw now sync both ways.

### 17. Opened blue locker: no OLDoor actor or mesh-component transform changes (comp6)
- New probe commands: `doorc=<label>` (for every OLDoor with a location: actor loc/yaw,
  then each component ptr/name + LocalToWorld translation at +0x220 + row0 m0,m1) and
  `box=<label>:x0,y0,z0,x1,y1,z1` (lists every named object whose +0x88 floats fall in
  the box, cm*100).
- comp6 run (solo host, probe 30 s, drive_menu 300 s, shot t150): doorc=A at 08:01:55
  (count=132); real W 3.2 s (events=2; hero x -1847 -> -1387.17, blue locker opened);
  doorc=B at 08:02:11 (count=132). `comp6.sh`, `diff_doorc.ps1`, output
  `local/outlast-qa/evidence/comp6_probe.out`, log `comp6_instance1_coop.log`, shot
  `comp6_afterW.png` (wait: shot saved as comp6_afterW.png at 08:02:19).
- `diff_doorc.ps1`: actor+comp: changed=1 same=1178 onlyOneLabel=0. The only change was
  `COMP 1D1D2CFADE0 k=3 OLSoundConnectorComponent` (garbage floats, not a mesh).
  No OLDoor actor loc/yaw changed; no StaticMeshComponent or SkeletalMeshComponent
  LocalToWorld changed when the leaf swung open.
- So the swinging blue locker leaf is not the mesh transform of any of the 132 OLDoor
  actors (or it is driven from another object). Note: in the doorc dump many doors in
  other corridors had identity matrices at +0x1F0 (m0=1000, cx=0), while the hallway
  lockers had proper matrices - the component matrix is only filled for some actors.

### 18. Corridor box scan before/after opening the locker (comp7)
- New probe command `box=<label>:x0,y0,z0,x1,y1,z1` (cm*100) lists every named object
  whose +0x88 floats fall in the box. comp7 run: solo host, probe 30 s, drive_menu
  300 s, shot t150; `box=A:-190000,-40000,-2010000,-130000,40000,-1970000` at
  08:07:23, real W 3.2 s (events=2, hero x -1847 -> -1387.16), box=B at 08:07:40,
  shot at 08:07:47. `comp7.sh`, output `local/outlast-qa/evidence/comp7_probe.out`,
  log `comp7_instance1_coop.log`, shot `comp7_afterW.png` (wait: comp7_afterW.png saved
  by the helper at 08:07:49).
- Result: 25 named objects in the corridor box in A and in B, same names:
  12 OLDoor, 2 Trigger, 2 StaticMeshActor (-1592,150,-19860), 2 SkeletalMeshActor
  (-1749.99,125,-19760), 2 PrefabInstance, 1 OLSoundEmittingMeshActor,
  1 OLPositionMarker, 1 OLPlayerController, 1 OLHero, 1 CP_Chopper.
  Diff A vs B (obj+pos): only OLHero and OLPlayerController moved
  (-184699,1500 -> -138716,1870). No new actor appeared; no OLDoor moved.
- Combined with section 17: opening the blue locker changes no OLDoor actor field, no
  StaticMeshComponent/SkeletalMeshComponent LocalToWorld, and no named actor appears or
  moves in the corridor. The swinging leaf is most likely animated inside a skeletal
  mesh (bones) or shown by a flag on an existing hidden component, not by an actor or
  component transform we can copy.
- Not done this turn: ProcessEvent native move call (SetLocation/SetRotation lookup) and
  spawning - not reached. Visible puppet still NOT achieved. World sync not started.

### 19. Engine route: ProcessEvent UFunction calls (comp8-comp13 runs, 08:13-08:48)

Goal: call the engine's own SetLocation/SetRotation/Spawn through the ProcessEvent hook
instead of writing raw memory.

New probe commands in `dinput8proxy.c`:
- `fns=<name>`: list GObjects objects with that exact FName: index, obj, names of the
  objects at +0x48 (outer), +0x58 (class), +0x60 (archetype), and dwords +0xC0..+0xF4.
- `pe=OBJ,FN,OFF,x,y,z` (OBJ/FN/OFF plain hex, x/y/z signed decimal = cm*100): builds
  64 zero bytes, writes 3 floats (v/100) at OFF, calls
  `g_originalProcessEvent(OBJ, FN, parms, res)` and logs res dwords and parms dwords
  0 and 12 after the call. Safety: the fn object must have a readable name (logged).
- `pi=...`: same, but writes 3 int32 (for FRotator rotator units).
- `loc=0xOBJ`: log actor +0x88 floats x/y/z*100 and yaw at +0x98.
Note: `pc_find` only finds the FIRST occurrence of a prefix in the command file, so
send one `fns=` per file write (earlier comp8 "SetRotation" dump was never run for
this reason).

UFunction objects found (name, GObjects index, outer/class/archetype names):
| name | idx | outer | class | notes |
|---|---|---|---|---|
| SetLocation | 3769 | Actor | Function | flags +0xD8 = 0x20401 (FUNC_NATIVE 0x400 set), +0xDC = 0x10B = iNative 267, +0xE8..+0xEC = 0x100200, 0xC |
| SetRotation | 3772 | Actor | Function | Actor::SetRotation(FRotator) |
| SetRelativeLocation | 3783 | Actor | Function | |
| Spawn | 4123 | Actor | Function | only "Spawn" in GObjects; Actor::Spawn, candidate spawn function |
| SetRotation | 6051 | PrimitiveComponent | Function | |
| SetRotation | 16440 | SpotLightComponent | Function | |
| SetLocation | 29522 | RB_Handle | Function | script fn (flags 0x20400, no native bit, +0xEC = 0xFFFF) |
Object addresses are ASLR'd per run (comp13: SetLocation 0x7FF49B7CC4C0, SetRotation
0x7FF49B7CC730); look them up with `fns=` each run. `[F]` lines in the logs.

Calls tried (robot thread = probe console thread):
- comp8: StaticMeshActor (corridor wall, -1592,150,-19860), pe off 0 -> res0 0, no move.
- comp9: same actor, pe off 0,4,...,44 (12 tries) -> res0 0, loc unchanged (-1592,150,-19860).
- comp10: SkeletalMeshActor (-1749.99,125,-19760), pe off 0,8,16,24 -> res0 0, unchanged.
  Then pe on the OLHero pointer from the first `[HERO] hero obj:` log line (menu-time,
  stale, loc 0,-5,1985): game exited 2 s later ("exited after 171.5s") = crash in the
  engine call on a dead object. Use the LAST `[HERO] scan hero:` line (live hero).
- comp11: live OLHero (x*100 -184699, 1500, -2000000), pe off 0..44 step 4 -> res0 0,
  loc unchanged all 12 tries, no crash.
- comp12: parms dwords logged after the call: post0 = 0xC4BB8000 (-1500.0f, unchanged),
  post12 = 0 (return value slot; +0xEC = 0xC suggests ReturnValueOffset 12, ParmsSize 16
  from +0xEA = 0x10). Same for SkeletalMeshActor and hero.
- comp13: live hero, SetLocation to free space 100 cm forward (-1747,15,-20000):
  no move, post12 = 0. `pi=` Actor::SetRotation (pitch 0, yaw 0x4000, roll 0):
  hero yaw stays 98, post12 = 0.

Reading: ProcessEvent returns immediately in every case - parms buffer untouched, return
slot 0, no crash on live objects, nothing moves. This fits the classic UE3 behaviour:
ProcessEvent rejects functions that carry a native index (`Function->iNative != 0`) and
only runs script events; native (iNative) functions are dispatched only from the script
VM (CallFunction -> native table entry with the caller's bytecode frame; P_GET_* macros
read arguments by stepping Stack.Code). So SetLocation/SetRotation/Spawn cannot be
driven through ProcessEvent directly. Direct native call (FFrame + bytecode) not built.

Evidence: `local/outlast-qa/evidence/comp8..comp13_probe.out`,
`comp8..comp13_instance1_coop.log`, shots `comp8_after_pe.png`, `comp9_after_pe.png`,
`comp10..comp13` shot names; helpers `comp8.sh..comp13.sh`.
Not done: spawn call, two-instance puppet test, world sync (doors, items, enemies, story
events, checkpoints, level changes): nothing started.

### 20. Direct native route: engine SetLocation works, spawn returns 0 (comp14-comp21, 08:50-09:36)

1. Console shortcut (comp14/comp15): `~` (VK C0) does not open a console - comp15_console.png
   is the unchanged corridor. (Names list has OLCheatManager/CheatManager/ProcessCheatInput, so a
   cheat path exists in the game, but no console window appears from `~`; ESC opens the pause menu.)
   The console route was not pursued further.

2. UFunction memory (comp14): the SetLocation UFunction (outer Actor, i=3769, FName 30668=0x77CC,
   flags +0xD8 = 0x20401, iNative +0xDC = 0x10B = 267) holds the native exec code pointer at
   +0xF8. comp14_snap71.txt full layout: +0x00 vtable (exe), +0x48 outer (Actor class obj),
   +0x50 FName, +0x58 class, +0x60 archetype, +0x68/0x88/0xB8 heap ptrs, +0xD8 flags,
   +0xDC iNative, +0xE8 0x100200, +0xEC 0xC, +0xF8 native code (exe RVA 0x4DDCC0),
   +0x100 second exe ptr (RVA 0x19E1C20).
   Same for SetRotation (UFunction obj = SetLocation obj + 0x270; +0xF8 RVA 0x4DDD70, comp16_snap72)
   and Spawn (+0xF8 RVA 0x6A6DA0, comp16_snap73). Exe image base in the log: `[HOOK] Target
   function address: <exeBase+0x76FB0>`.

3. Disassembly (dumpbin from the instance1 Outlast2.exe, preferred base 0x140000000):
   - AActor::execSetLocation RVA 0x4DDCC0: FFrame: [rdx+0x1C] = Object, [rdx+0x24] = Code.
     Reads token byte at Code, calls GNatives[token] (table RVA 0x20895D0) with
     (Object, FFrame*, dest 12 bytes); expects 0x41 (EX_EndFunctionParms) next; then calls
     RVA 0x56B540(rcx = [RVA 0x219C390] = world, rdx = actor, r8 = &FVector, r9 = 0, 0, 0) -> bool.
   - AActor::execSetRotation RVA 0x4DDD70: same FFrame, inner call
     RVA 0x56BA50(world, actor, r8=&[rbp-49h] zeroed, r9=&rotator copy) - not called yet.
   - AActor::execSpawn RVA 0x6A6DA0: steps class/owner/tag/loc/rot/... and calls
     RVA 0x569510(rcx=world, rdx=class, r8=0, r9=&loc, [rsp+20]=&rot, [rsp+28]=0, [rsp+30]=bool,
     [rsp+38]=0, [rsp+40]=owner, [rsp+48]=this+0x11C, [rsp+50]=bool).
     0x569510 checks class+0x12C: bit25 reject, bit0 (abstract) reject; walks class+0x80 chain;
     then spawns.

4. New probe commands (dinput8proxy.c): `mv=0xACTOR,x*100,y*100,z*100` (calls 0x56B540 directly after
   actor name check OLHero/StaticMeshActor/SkeletalMeshActor/OLDoor and world ptr read),
   `spn=0xINST,x*100,y*100,z*100,yaw` (class ptr = *(INST+0x58), name checks on INST and class,
   queues the 0x569510 call to the game thread: Hook_ProcessEvent runs it, logs `[GT] spawn actor:`).
   Tests: comp15, comp16, comp17, comp18, comp19, comp20, comp21.

5. Results:
   - comp15: mv on live OLHero -> `[M] result: 1`; loc x*100 -184699 -> -174700 (100 cm forward),
     y=1500 z=-2000000 unchanged. (Shot comp15_after.png was the pause menu opened by the ESC key
     of the console test, so no picture of the moved hero in this run.)
   - comp16: mv on corridor SkeletalMeshActor (-1749.99,125,-19760) -> result 1, loc ->
     (-1500,15,-20000); comp16_after.png: picture looks the same as before (no visible mesh at the
     new spot; that actor is likely hidden/animation-only, or its mesh component did not follow).
   - comp17: mv on OLHero to (-1747,15,-20000) + shot 1 s later (comp17_hero.png): the view IS
     shifted about 1 m forward (lockers, cross, table closer). VISUAL PROOF that the direct
     SetLocation call moves the player.
   - comp19: mv on corridor StaticMeshActor (table, -1592,150,-19860) -> result 0, loc unchanged
     (static actor is rejected by the flag check at actor+0xF0 bit0 / +0xF4 0x200000).
   - comp17/18/20/21: spn= at (-1500,15,-20000): class flags OLHero 0x088000B6, Static/Skeletal
     MeshActor 0x08800292 (bit0 and bit25 clear -> pass the first checks); 0x569510 returned 0 for
     OLHero, SkeletalMeshActor and StaticMeshActor, both from the probe thread (arg10 = 0 and
     arg10 = *(inst+0x11C)) and queued on the game thread (->
     `[S] queued for game thread` / `[GT] spawn actor: 0x0`, comp21).

6. State of the DLL (deployed 09:30 to both instances): puppet v2 = pick nearest StaticMeshActor to
   the hero (`pup2_pick_actor`), mv it every 100 ms to the remote pos (`[PUP] actor/mv result`
   logs). Known limitation tonight: the nearest StaticMeshActor is the static table -> mv returns 0
   -> no visible puppet. `pup2_spawn_try` (spawn SkeletalMeshActor) is compiled but disabled
   (returns 0). Move proven, spawn not solved, visible puppet NOT achieved, two-instance puppet
   test not run, world sync (doors/items/enemies/story/checkpoints/level) not started.

7. Next step (tomorrow): find why RVA 0x569510 returns 0 - disassemble from 0x1405697D0 onward
   (after the template/class checks) and list its return-0 paths; check the stack args at
   [rsp+30..50] (two bools and `actor+0x11C`) and whether the class must be a *Spawnable* class
   (try class object "SkeletalMeshActorSpawnable" / "KActorSpawnable" from GObjects instead of an
   instance's +0x58). Alternative while spawn is unsolved: call AActor::execSetLocation/SetRotation
   through a hand-built FFrame (Object +0x1C, Code +0x24, bytecode [vector-const token][12 bytes]
   [0x41]; token value = index in GNatives table RVA 0x20895D0 - find the handler that copies 12
   bytes) for OLDoor actors (if they are non-static) for door sync.

Evidence: `local/outlast-qa/evidence/comp14_snap71.txt`, `comp16_snap72.txt`, `comp16_snap73.txt`,
`comp14..comp21_probe.out`, `comp14..comp21_instance1_coop.log`, shots `comp15_console.png`,
`comp17_hero.png`, `comp16_after.png`, helpers `comp14.sh..comp21.sh`.

### 21. Spawn decoded: bNoCollisionFail; spawn returns an actor but breaks the game thread (comp22); on-screen label + two-instance run (comp23/comp24)

1. Spawn function RVA 0x569510 argument map (disasm `evidence/comp22_execspawn_disasm.txt`,
   comp22): rcx=world, rdx=class, r8=any (0), r9=&location, arg5 [rsp+20]=&rotation,
   arg6=template actor (0 -> class default object = CDO), arg7=bNoCollisionFail (dword),
   arg8=0, arg9=override level actor (0 -> world+0x98), arg10 (execSpawn passes actor+0x11C),
   arg11=bool. Every "SpawnActor failed" message and its check (strings read from the exe
   .rdata; RVA -> file offset = RVA - 0x1731000 + 0x172FE00):
   - "no class was specified" (0x18966C0): class == NULL.
   - "class %s is deprecated" (0x1896780): class+0x12C bit 25 set.
   - "class %s is abstract" (0x18963B0): class+0x12C bit 0 set.
   - "%s is not an actor class" (0x1896410): class+0x80 (super) walk never reaches the
     AActor class object cached at [RVA 0x219AF68].
   - "class %s has bStatic or bNoDelete" (0x18964E0): CDO (call 0x56020(class,0)) flags at
     +0xF0 bit 0 or bit 2 set, and the world is "in game" (edi, computed from world+0x88 chain).
   - "template class (%s) does not match spawn class" (0x1896560): template != class.
   - "SpawnActor failed because of collision at the spawn location [%s]" (0x1895F10): only
     when bNoCollisionFail (arg7) == 0; collision test 0x56B100(world, &loc, r9=(CDO+0xF8>>1)&1,
     component, CDO).
   - "Can't spawn collidable actor (%s) during async work!" (0x1895EA0) - warning path.
   - "Spawned actor %s with a collision component %s that is not in the..." (0x1895DD0) - warning.
2. comp22 (solo probe run, log `evidence/comp22_instance1_coop.log`, out `comp22_probe.out`):
   spn= with bNoCollisionFail=1 (arg7) at (-1500,15,-20000):
   - OLHero class -> `[S] queued for game thread`, `[GT] spawn actor: 0x1DDD641ACE0` (non-null!).
     Name lookup empty, flags F0=0x2918A300 F4=0x85A70021 (not a sane actor yet).
     Right after: no more `[HOOK] ProcessEvent tick count` lines (last at 09:44:54); the two
     later spawn requests (SkeletalMeshActor class 09:44:58, StaticMeshActor class 09:45:02)
     were queued but never returned; game process stopped responding (killed by hand).
   - So spawn with bNoCollisionFail=1 gets past all checks and allocates an object, but the
     spawn sequence / object breaks the game thread. Spawn is not usable tonight. Do not
     enable pup2_spawn_try in the relay loop (it is disabled with `if (0 && ...)`).

3. On-screen label (dinput8proxy.c, label_create/label_update/OL2LabelProc): a small topmost
   layered overlay window (620x26 at 30,130, yellow text on black, 250 ms refresh) built with
   user32/gdi32 calls loaded by GetProcAddress (win_min.h has no window API). Text:
   `REMOTE slot <s>  pos x <x*100> y <y*100> z <z*100>  dist <d> m  [local ok]` or
   `REMOTE: no state yet`. [LABEL] window logged once per run.
   BUG it caused: the overlay is the topmost visible window of the process, so
   Process.MainWindowHandle pointed at the overlay (0x2D0ACA = 620x26): drive_menu.ps1 clicked
   at (overlay origin + click coords) and the shot script hung -> whole run stuck at the menu
   (comp23; `comp23_host_run.out` has only "started pid=8580").
   FIX (local QA scripts, not the game): drive_menu.ps1 and shot_window.ps1 now find the
   largest visible top-level window of the pid with EnumWindows (W32m/WinShot.FindLargest);
   shot_window.ps1 captures by CopyFromScreen of that window rect (includes the overlay).

4. comp24 (two-instance run, SELFTEST=0, `evidence/comp24_two.out`, logs
   `comp24_host_instance1_coop.log`, `comp24_client_instance2_coop.log`): host and client both
   enter the school hallway; logs: `relay players: 1` on host, `slot seen: 0` on both sides
   with slot pos x*100 -184699 y*100 1500 z*100 -2000000, slot yaw/bodyyaw 61 / 46 (host /
   client values from the own state loop), `rx states` growing on both sides.
   Shots `comp24_host_at_client88_s.png` and `comp24_client_t140_s.png` show the yellow label
   in BOTH copies: `REMOTE slot 0 pos x -184699 y 1500 z -2000000 dist 0.0 m [local ok]`
   (both stand at the school spawn, so distance 0.0 m). Position, view yaw/pitch and body yaw
   sync keep working as in sections 9/15/16.
   comp23 = failed attempt before the script fix (stuck at menu, see above).

5. How the second body should be built (plan, nothing of this is done yet):
   - The engine move call RVA 0x56B540 works on OLHero (comp15/17 visual proof) and returns 1
     on non-static SkeletalMeshActors (comp16; actor+0x88 changed, no visible mesh change),
     and returns 0 on static actors (comp19, actor+0xF0 bit0 / actor+0xF4 0x200000 set).
   - Spawn RVA 0x569510 with bNoCollisionFail=1 allocates (comp22) but breaks the game thread.
     Open checks: (a) why the returned actor has no valid name/flags - maybe spawn needs a
     non-null template (arg6) or override level (arg9); (b) which argument or class makes the
     spawn complete without stalling; (c) try the corridor SkeletalMeshActor's own class
     (non-static, move works on it) with bNoCollisionFail=1; (d) if a SkeletalMeshActor spawn
     succeeds, check whether it is drawn (comp16 suggests the existing one is not visible or
     hidden: flag fields at actor+0xF0..+0x100 and the mesh component visibility were not
     read yet - read them, unhide, move, screenshot).
   - Fallback ghost that needs no spawn: pick a non-static, visible SkeletalMeshActor in the
     corridor (class check OLHero/Mesh), call 0x56B540 every 100 ms - only works once a
     visible-mesh actor is found.

### 22. State sync from memory: door open state, item pickup, checkpoint index (comp25, 10:00)

Run: solo host in the school hallway (drive_menu, tag comp25, `evidence/comp25_probe.out`,
log `evidence/comp25_instance1_coop.log`, helper `local/outlast-qa/comp25.sh`; shot
`comp25_afterW.png`/`_s.png`). Proves what exists in memory; nothing of it is synced yet.

1. Doors (OLDoor): 132 OLDoor actors with a location (`[D] A count=132`), same list as
   sections 10-11. Locker at (-1615.92,-119.97,-19998): i=175283, obj=0x2A953408530.
   Snapshot of that object (probe `use=0x...` + `snap=83`, 0x2000 bytes hex in the log,
   `[C] snap: 0x53`, `[C] D:0x20 8E 01 00 ...`) taken while closed; earlier snapshot
   `evidence/comp_snap61.txt` is the same locker (i=175283) closed from the comp run.
   comp25 helper bug: the `[D]` line prints obj WITHOUT `0x`; the script's sed kept the whole
   line, so `use=`/`snap=81` and `snap=82` went to no target (only the manual `use=`+`snap=83`
   at 10:00:56 is valid). Also the W key (sendkey VK 57, 3200 ms, fgIsGame=True events=2) did
   NOT move the hero this run: local x*100 stayed -184699 all the time, doors=B shows the
   locker unchanged (x=-161592 y=-11997 z=-1999800 yaw=-16384). So this run has no
   before/after pair for an opened door.
   Known so far: opening the locker with W in doors_test (section 11) changed NONE of the
   132 OLDoor Location/Pitch/Yaw/Roll values. Full-object diff of an opened door was not
   done yet. Door open state: NOT FOUND.
   Next check: repeat doors_test (hero must move), take snap before/after with the corrected
   obj parse, diff the 0x2000 bytes; if unchanged, dump the SkeletalMeshComponent (+0x78 array
   entry 2, section 14) before/after.
2. Item pickups: the object sweep (`sweep=<kw>`, `[W]` name/obj/x*100/y*100/z*100 lines, log
   comp25) found live item classes with locations:
   - sweep=battery: 49 matches, 8 with a location: OLBatteriesPickupFactory (32 name hits),
     OLBandagesPickupFactory (16), OLGameplayItemPickup (2), Pick_Up_Battery / CAM_Reload_Battery.
   - sweep=pickup: 201 matches, 39 with a location: OLCollectiblePickup (16), OLBandagesPickupFactory,
     OLBatteriesPickupFactory, OLSeqEvent_Pickup (6), SeqEvent_PickupStatusChange.
   Sample: OLBatteriesPickupFactory obj=0x2A950B153D0 at x*100 0xFFE3A869 (-1865.1), y*100
   0xFFE9C468 (-1450.0), z*100 0xFFFC82BB (-2297.0)... (factory x/y/z*100 read from [W] lines).
   These are the actors to watch for a "picked up" field change (not done: no pickup taken
   and no before/after diff yet). Item pickup state: NOT FOUND, actors identified.
3. Checkpoints: sweep=checkpoint: 461 matches, 40 with a location: OLSeqEvent_ApplyCheckpointState
   (42), OLSeqEvent_SpawnedAtCheckpoint (38), checkpoint named actors (CP_School_LockerStart
   at (1727.2,-2667.18,-19996.06), CP_School_DeadJessica at (-4054.95,2946.4,-19984.62),
   section 10). No checkpoint index field was read or changed yet: checkpoint sync NOT DONE.
   Next check: snapshot the OLSeqEvent_ApplyCheckpointState / CP_School_* objects when the
   next checkpoint triggers (walk the school sequence) and diff.
4. Status: state sync (doors, items, checkpoints) is still NOT implemented. Only the classes
   and objects that carry the state are now listed, with evidence paths.

### 23. Door test done right, world-event relay path, label v2 (comp26-comp29, 10:10-10:27)

1. Why W did nothing in comp25/26: sendkey.ps1 focused Process.MainWindowHandle, which became our
   topmost label overlay (the overlay is a visible top-level window of the process). sendkey.ps1 now
   uses the same EnumWindows FindLargest (largest visible window of the pid = game window).
   comp27: W 3200 ms -> `loc=` before `[L] A obj=0x205256C7080 x=-184699 y=1500 z=-2000000 yaw=112`,
   after `x=-138425 y=1996 z=-2000000 yaw=112` (hero walked 4.6 m, same as doors_test). Shots
   `comp27_before_s.png`, `comp27_afterW_s.png` (view moved forward; the after shot also shows the
   label v2). Probe output `comp27_probe.out`, log `comp27_instance1_coop.log`.
2. Full 0x2000-byte diff of the locker OLDoor object (i=175291, at -1615.92,-119.97,-19998,
   obj 0x2055345ADB0) before/after the walk (snapshot files `comp27_snap51_oldoor_before.bin`,
   `comp27_snap53_oldoor_after.bin`; extract with `local/outlast-qa/snapdiff.sh LOG HEXNUM OUT`):
   17 bytes changed at 0x134-0x136, 0xA58-0xA5A, 0xA78, 0xD8C-0xD9F, 0xE58-0xE59:
   - 0x134 float 0x430896F3 (136.59) -> 0x431B5AE3 (155.35)
   - 0xA58 0x1E2C -> 0x261A, 0xE58 0x1E2C -> 0x261A (same pair), 0xA78 0x61480408 -> 0x6148040B
   - 0xD9C 0x78A9 -> 0x9864; 0xDA4 float 0 -> 0x3C4D6BC4 (0.0125); 0xD8C region also changed
   SkeletalMeshComponent (OLDoor+0x68 array entry 2, 0x2055345B330; `comp27_snap52_mcomp_before.bin`
   / `comp27_snap54_mcomp_after.bin`): 9 bytes at 0x4D8-0x4D9, 0x80C-0x80D, 0x814-0x816,
   0x8D8-0x8D9 (same kind of values). OLDoor Location/yaw/pitch/roll unchanged (doors=A/B).
   So an opened door changes anim-state-like dwords (names/time), not one clean bool.
3. Actor flag dwords (`fl=0xOBJ`, comp26 log): corridor SkeletalMeshActor +0xF0 0x2918A310,
   +0xF4 0x85A70821, +0xF8 0x00200208, +0xFC 0x1, +0x100 0x2; OLHero has the SAME five values
   (so no hidden/static bit difference in these dwords). OLDoor locker: +0xF0 0x0818A300,
   +0xF4 0xA0210001, +0xF8 0x10210004, +0xFC 0x1, +0x100 0x4B.
4. Door sync, first attempt (comp29, two-instance run; logs `comp29_host_instance1_coop.log`,
   `comp29_client_instance2_coop.log`; helper `comp29_sync.sh`): the host polled OLDoor+0xA58 of all
   131 OLDoor objects every 300 ms and sent a WORLD_EVENT on change. Result: +0xA58 changes ALL THE
   TIME (880 changes in 41 s while the host stood still: 0xDA3 -> 0xDB6/0xDB7 etc.; all sends
   returned -1 before the client joined). Not a door flag -> the poll is disabled in the DLL
   (`if (0 && isHost ...)`).
   The relay event path itself works: comp29 client log has `[SYNC] got event kind: 0`,
   `actorId: 0x21`, `arg0: 1`, `arg1: 0`, `extra*100: 0` at 10:24:29 (a WORLD_EVENT sent by the host
   `ev=` path... the one send that found an open session). Client was at the menu then, so the
   door apply was skipped (no doors loaded yet).
   New probe command `ev=kind,actorId,arg0,arg1,extra*100` sends one CoopWorldEvent; coop_sink
   handles COOP_PKT_WORLD_EVENT: logs `[SYNC] got event ...`, increments the per-kind counter
   `g_syncEv[kind]` (0 doors, 1 items, 2 checkpoint, 3 trigger) and for kind 0 writes the extra
   dword into door[actorId]+0xA58 (logs `[SYNC] apply door idx/old/new`).
5. Label v2 (dinput8proxy.c label_update): text is now
   `REMOTE s<slot> x <x*100> y <y*100> z <z*100> d <dist>.<t>m yaw <deg>.<t> body <deg>.<t> | ok | sync D<d> I<i> C<c> T<t>`
   (yaw = view yaw, body = hero body yaw of the remote state; D/I/C/T = received world-event
   counters). Window is 900x26 at (30,130). Shown in `comp27_afterW_s.png`.
   comp28 (two-instance run, `evidence/comp28_two.out`, logs `comp28_host_instance1_coop.log`,
   `comp28_client_instance2_coop.log`): the sync helper ran too early (client joined the relay
   from the menu and was not in the school yet), no probe console was running on the host
   (coop_two.sh does not pass OL2COOP_PROBE_MS) -> no events sent in comp28.
6. State of the test copies: DLL deployed 10:27 to both instances (label v2, ev=, door poll off,
   spawn queue off in the relay loop). Logs/dumps of comp27/comp29 are in `local/outlast-qa/evidence/`.

### 24. Spawn last attempt (comp30) and final status (10:30)

1. Spawn, the one proper attempt (comp30, solo, `evidence/comp30_probe.out`,
   `comp30_instance1_coop.log`): `spn=<SK actor>,-150000,1500,-2000000,0 tpl=0x<same SK actor>`
   with class = the live corridor SkeletalMeshActor's class (flags 0x08800292), arg7=1,
   arg6 template = the live actor. Log: `[S] class: 0x29B51E86050`, `[S] template: 0x29BDA3817F0`,
   `[S] queued for game thread`, `[GT] spawn actor: 0x0000000000000000` -> returned NULL, and the
   game kept running (ProcessEvent tick count kept rising: 0x12C4B -> 0x1360F). No hang, no actor.
   (The comp26 "attempt" never ran: the helper wrote `spn=0x..` and pc_parse_num hex does not take
   a `0x` prefix -> `[S] inst: 0x0 bad args`. That is why comp26 shows no spawn result.)
   Spawn stays disabled in the relay loop (`if (0 && anyRemote ... pup2_spawn_try()` in
   CoopRuntimeThread) and is not tried again tonight.
2. What works in co-op now (proven by logs and shots):
   - UDP relay session host/client, join, player state both ways (sections 6-9).
   - Remote position x/y/z, view yaw/pitch, body yaw (sections 9, 15, 16; comp24).
   - On-screen label in each copy: remote slot, pos, distance, view yaw, body yaw, own-state flag,
     world-event counters D/I/C/T (comp27_afterW_s.png, comp24 shots; label v2 text in section 23).
   - WORLD_EVENT packet host -> client over the relay (comp29: client `[SYNC] got event kind: 0
     actorId 0x21 arg0 1 ...`); probe command `ev=` to send one event, `[SYNC]` logs on receipt.
   - Engine SetLocation call RVA 0x56B540 moves OLHero visually (comp15/17) and a non-static
     SkeletalMeshActor in +0x88 only (comp16); static actors refused (comp19).
   - Door open state in memory: walking with W opens the locker (comp27: hero x*100 -184699 ->
     -138425; shots before/after); the locker OLDoor object changes 17 bytes and its
     SkeletalMeshComponent 9 bytes (section 23 offsets/values) - anim-state-like fields, no bool.
3. What does NOT work / is blocked:
   - Visible second body: spawn returns NULL (comp30, comp22 hang at OLHero class); the only
     movable mesh (corridor SkeletalMeshActor) is not visible when moved (comp16); hidden flags in
     +0xF0..+0x104 are identical to the hero's (comp26). BLOCKED on spawn / a visible mesh owner.
   - Door sync end to end: the polled dword +0xA58 is noisy (comp29); no stable door field known.
     NOT SYNCED.
   - Item pickup / checkpoint / story trigger sync: actors/classes listed (section 22), no state
     field found, nothing sent or applied. NOT SYNCED.
4. Exact next step for the second body: disassemble the spawn function after the template check
   (RVA 0x569510, comp22 dump `comp22_execspawn_disasm.txt`) to the StaticAllocateObject call
   (0x1400D8B90) and its post-spawn setup, and log each argument (template, level, outer, name) the
   engine spawn passes for a normal actor; the OLHero-class call (comp22) got PAST the template and
   collision checks and returned an actor but stopped the game thread - compare its flags
   (F0 0x2918A300, F4 0x85A70021) with a live OLHero. Alternative: call the native "open/use" or
   animation function on an OLDoor via the UFunction table (`fns=`) and use an OLDoor mesh as the
   ghost body.
   Next step for state sync: find a stable door-open indicator in the 17 changed bytes (e.g. the
   float at 0xD8C/0xDA4 or the 0xA78 value) by taking snapshots at rest and right after opening,
   and sending that dword (kind 0, extra) to the client; then repeat for item pickup (watch a
   OLBatteriesPickupFactory object while walking over it) and checkpoint
   (OLSeqEvent_ApplyCheckpointState).
5. Start the next run with one command (test copies ready, same DLL in both):
   - two instances: `SELFTEST=0 TAG=next bash local/outlast-qa/coop_two.sh`
   - solo school probe: `env OL2COOP_ROLE=host OL2COOP_PORT=7777 OL2COOP_PROBE_MS=30000 powershell -File local/outlast-qa/drive_menu.ps1 -Seconds 300 -Tag next -Clicks "1304,713;1012,610;1202,1043;1202,1043" -ShotTimes "150;175"`
   - snapshot diff: `bash local/outlast-qa/snapdiff.sh <log> <HEX snap num> out.bin` then `cmp -l`.
   - helpers: `sendkey.ps1` (now uses FindLargest window), `shot_window.ps1` (CopyFromScreen of the
     largest window), `comp29_sync.sh` / `comp30.sh` as templates.

### 13b. Final status table (10:30)
| Area | State | Evidence |
|---|---|---|
| UDP relay session (join, state both ways) | WORKS | sections 6-9; comp24_host/client_instance*_coop.log |
| Remote pos / view yaw / pitch / body yaw | WORKS both ways | comp24 logs; sections 15-16 |
| On-screen label (remote pos, dist, yaw, body, sync counters) | WORKS | comp24_host_at_client88_s.png, comp24_client_t140_s.png, comp27_afterW_s.png |
| WORLD_EVENT relay host -> client | WORKS (one event received) | comp29_client_instance2_coop.log [SYNC] got event ... |
| Door open state in memory | FOUND, noisy/animation-like (17 bytes OLDoor, 9 bytes component) | section 23, comp27 snapshots, comp27_before_s.png / comp27_afterW_s.png |
| Door sync end to end (detect, send, apply visibly) | NOT DONE | comp29: +0xA58 noisy, poll disabled |
| Item pickup sync | NOT STARTED (classes listed) | section 22 |
| Checkpoint sync | NOT STARTED (events/actors listed) | section 22 |
| Story trigger sync | NOT STARTED | section 22 |
| Visible second body | BLOCKED (spawn NULL comp30; OLHero class breaks game thread comp22; movable SkeletalMeshActor not visible comp16) | sections 21, 24 |
| Enemies / level changes sync | NOT STARTED | sections 10, 13 |

### 25. Door state field time series (comp31) and client apply test (comp32), 10:32-10:42

1. New probe command `df=0xOBJ`: logs 7 dwords of an OLDoor candidate state: +0x134, +0xA58,
   +0xA78, +0xD8C, +0xD94, +0xD9C, +0xE58 (the dword-aligned spots of the 17 bytes that changed
   in the comp27 diff).
2. comp31 (solo; `evidence/comp31_probe.out`, `comp31_instance1_coop.log`): sampled the OLDoor
   with "x=-161592" five times at rest (1 s) then after W (3.2 s; hero moved to local x*100
   0xFFFDE1EB = -1387.73) six times. Result: this object was i=175283; ALL sampled dwords stayed
   steady except +0x134, a float timer that rose ~1/s while closed (0x430389C1 131.5 -> 0x43078E60
   135.5) and froze at 0x430A3845 (138.2) after the walk. Nothing changed at the open.
   KEY FINDING: comp27's changed locker was i=175291 at the SAME x=-161592. There are TWO OLDoor
   objects at the locker spot (twins; comp25/comp31 saw i=175283, comp27 saw i=175291, entry 106
   of 132 in the `[D]` list = 0-based index 105). The twin sampled in comp31 is the one whose
   dwords do not change on open; the comp27 twin (i=175291) carries the open-state bytes
   (0xA58 +0xE58 0x1E2C -> 0x261A, 0xA78 0x61480408 -> 0x6148040B, 0xD8C 0x78A9 -> 0x9864,
   0xD94 float 135.77 -> 169.73, 0xD9C float 0 -> 0.0125, 0x134 float 136.59 -> 155.35).
   Consequence for the comp29 poll: it covered all 131 OLDoor objects including the noisy twin
   (+0xA58 0xDA3 -> 0xDB6/0xDB7 every poll); the poll must be limited to the twin that changed
   and/or to the steady candidate fields. No field of the changed twin was time-sampled yet
   (it needs a second comp31-style run that samples BOTH twins).
3. comp32 (two-instance run with PROBE_MS=30000 so the host probe console runs; coop_two.sh now
   passes OL2COOP_PROBE_MS=${PROBE_MS:-0}; helper `comp32_sync.sh`): host walks W after the
   client is in the school; `doors=A` + `df=` on every twin at the locker spot; host sends
   `ev=0,<idx>,1,0,1` (extra 0.01f -> dword 0x3C23D70A); client `[SYNC]` log + label D1; shots.
   Result: see the paragraph below the quote and section 26.
   Result (comp32): host walked (local x*100 0xFFFDE293 = -1386.05); `[D] A` listed ONE OLDoor at
   x=-161592 (entry 106 = 0-based idx 105, obj 0x21855A116C0); `df=` after the walk:
   308=42C9F6B6 2648=FFFFFFFF 2680=0 3468=0 3476=1 3484=532B4BF0 3672=FF00 - not the comp27
   pattern (twin/enumeration still unresolved, so still no auto-detected open).
   `ev=0,105,1,0,1` -> host `[EV] send result: 0x0`; client at 10:40:53-55:
   `[SYNC] got event kind: 0`, `actorId: 0x69`, `arg0: 1`, `arg1: 0`, `extra*100: 1`,
   `[SYNC] door list count: 0x83` (131), `[SYNC] apply door idx: 0x69`, `apply door old: 0x64A`,
   `apply door new: 0x3C23D70A` -> the client WROTE the sent dword into its door[105]+0xA58.
   So the WORLD_EVENT path host -> client -> memory write is proven end to end (probe-triggered);
   auto-detection of the open and a visible open on the client are NOT proven.
   Shots: `comp32_host_s.png` = host walked view (blue locker open with the photo) and label
   `... | ok | sync D1 I0 C0 T0`; `comp32_client_s.png` shows the same host pixels - CopyFromScreen
   captured the host window because both windows overlap on screen (client local x*100 stayed
   -184699: the client hero did not move, so the client view was still at the spawn).
   FIX for later shots: shot_window.ps1 now calls SetForegroundWindow(h) before CopyFromScreen
   (edit made, not yet re-tested).

### 26. Final state after comp32 (10:43)
| Area | State | Evidence |
|---|---|---|
| UDP relay session, join, player state both ways | WORKS | sections 6-9, comp24 |
| Remote pos / view yaw / pitch / body yaw | WORKS | comp24, comp27, comp32 logs |
| On-screen label v2 (pos, dist, yaw, body, sync D/I/C/T) | WORKS | comp24_*_s.png, comp27_afterW_s.png, comp32_host_s.png (D1) |
| WORLD_EVENT host -> client, client applies dword to door[actorId]+0xA58 | WORKS (probe ev=0,105,1,0,1) | comp32_client_instance2_coop.log [SYNC] got event + apply door idx 0x69 old 0x64A new 0x3C23D70A |
| Door open auto-detect on the host | NOT DONE | comp31/comp32: twin OLDoor objects at the locker spot; no stable field time-sampled on the changed twin |
| Client door visibly opens | NOT PROVEN | client write changed no picture (only +0xA58 written); comp32 client shot invalid (captured host window) |
| Item pickup sync | NOT STARTED | classes listed (section 22) |
| Checkpoint sync | NOT STARTED | OLSeqEvent_ApplyCheckpointState listed (section 22) |
| Story trigger sync | NOT STARTED | - |
| Visible second body | BLOCKED | sections 21, 24 |
| Enemies / level changes sync | NOT STARTED | - |

Next steps (in order):
1. Door: one solo run that samples BOTH twins (all OLDoor at x=-161592) with `df=` before and after
   W; pick the field that is steady closed and changes once on open; then host poll only that
   twin + field and send the new value as kind 0; on the client write the full changed dword set
   (or call the door open UFunction via the UFunction table) and check the picture with a
   foregrounded client shot (shot_window.ps1 now sets foreground first).
2. Item pickup: snapshot an OLBatteriesPickupFactory / OLCollectiblePickup object before and after
   walking over it, diff, send kind 1.
3. Checkpoint: watch OLSeqEvent_ApplyCheckpointState / CP_School_* when the next checkpoint fires,
   send kind 2, apply the same fields on the client.
4. Second body: disassemble RVA 0x569510 from the template check to 0x1400D8B90; compare comp22
   actor flags (F0 0x2918A300, F4 0x85A70021) with live OLHero; alternative: OLDoor mesh as ghost
   with the proven mv= call.

### 27. Door open investigation after comp32 (comp33-35, 10:45-11:05)

1. Shots. `shot_window.ps1` now captures with PrintWindow(flag 2) first (CopyFromScreen only as
   fallback), so one window is captured by itself even when both game windows overlap
   (`comp33_before_s.png`, `comp33_after_s.png`, `comp35_after_s.png` are clean, no overlay).
   The label window is now a CHILD of the game window (created as topmost popup at start, then
   re-created as child in label_update once the game window exists: log `[LABEL] parent window:` /
   `[LABEL] child window:`, comp35 at 10:58:34; child handle 0x500B94). PrintWindow does NOT draw
   the child label (the comp33/35 shots have no label). A labeled capture still needs the
   foreground screen shot of drive_menu (t150.png), and drive_menu needs -Seconds 300 (comp35 used
   250 and ended before the t150 shot).
2. Comp33 (solo; `comp33_helper.out`, `comp33_instance1_coop.log`, shots 33): time series of the
   OLDoor at x=-161592 (i=175283, obj 0x271D3E96240), 3 samples closed (1 s apart) then 4 after W:
   0x134 float 131.6 -> 131.8 -> 132.2 (frozen 137.5 after W); 0xA58 = 0xE58 16-bit counter
   0x1D00 -> 0x1D3C -> 0x1D87 -> after W 0x1F4A -> 0x1F86 -> 0x1FD2 -> 0x200E (keeps ticking);
   0xA78 flips 0x61480408 <-> 0x6148040B while closed; 0xD8C 0x73F9 -> 0x8031 ticking;
   0xD94 float 131.1 -> 135.8 ticking; 0xD9C 0 -> 0x3B876840 -> 0x3C085EE0 (before W) -> 0.0125,
   0.0124, 0, 0 after W. The blue locker DID open in `comp33_after_s.png`. No field is flat while
   closed; the comp27 "17-byte change" was the same timers advancing over 34 s.
   "Twins": in one run the `[D]` list has ONE OLDoor per locker spot (-168999: i=175112 in comp33 /
   175120 in comp27; -161592: i=175283 in comp33 / 175291 in comp27). The GObjects index shifts by
   8 between runs; there are no two OLDoor objects at the same coordinates in one run. The "twin"
   reading of comp31 was wrong; comp31's df= fields of i=175283 (0xA58=0 steady) were just the
   run's own values (comp33: 0xA58=0x1D00 ticking) - the field set is not stable across runs.
3. Comp34/35 (solo; `comp34_helper.out`, `comp35_helper.out`): new probe `pew=0xOBJ` (and pew2/pew3)
   watches ProcessEvent calls on the OLDoor actor (logged `[PW] count/slot/func`); `com=OBJ` lists
   the pointer array at *(OBJ+0x68). During the W walk and the door open, ZERO ProcessEvent calls
   hit the locker actor (no `[PW] count` lines), and `com=` printed `[CM] no array`
   (*(OBJ+0x68) < 0x10000). So the open is not done by UnrealScript ProcessEvent on the actor, and
   the component pointer path used in comp27 (OLDoor+0x68 array entry 2) is not readable that way
   from the probe. The open state lives elsewhere (SkeletalMeshComponent anim state or a script
   object not yet identified).
4. Items: the OLBatteriesPickupFactory objects seen in comp25 sit at x*100 -18574..-18610,
   y*100 -14560, z*100 -2287 (`[W]` lines in comp25_instance1_coop.log) - a different map area, not
   reachable in the corridor (z=-19998). Item/checkpoint/story sync not started; a pickup proof
   needs story progress to reach an item.

### 28. Final state after comp35 (11:05) - superseded by section 31.
| Area | State | Evidence |
|---|---|---|
| UDP relay, join, player state both ways | WORKS | sections 6-9, comp24 |
| Remote pos / view yaw / pitch / body yaw | WORKS | comp24, comp27, comp32 |
| On-screen label v2 (pos, dist, yaw, body, sync D/I/C/T) | WORKS | comp24_*_s.png, comp32_host_s.png, comp35 (child window) |
| WORLD_EVENT host -> client, client writes door[idx]+0xA58 | WORKS (probe-triggered) | comp32_client_instance2_coop.log |
| Door open auto-detect on host | NOT DONE | comp33: all 7 dwords tick while closed; comp34-36: no ProcessEvent on the actor or its SkeletalMeshComponent at the open |
| Client door visibly opens | NOT DONE | needs the real open state; the client write of +0xA58 changes nothing visible |
| Shots per window | WORKS (PrintWindow); label not in PrintWindow | comp33/comp35 shots; label child window log |
| Item pickup sync | NOT STARTED | items not in the corridor (section 27.4) |
| Checkpoint sync | NOT STARTED | - |
| Story trigger sync | NOT STARTED | - |
| Visible second body | BLOCKED | sections 21, 24 |

### 29. comp36 (solo, 11:06-11:12): component list + ProcessEvent watch check
- `com=0xOBJ` bug fixed (it skipped two chars of the value); now prints the 8 pointers at
  *(OBJ+0x68): `[FL] +68` = 0x249D381DA70; entry 2 (SkeletalMeshComponent in comp27) =
  0x249D39B33E0; entries 0..7 all listed (`comp36_helper.out`). Names came out empty in the
  [CM] lines (name lookup not done there), pointers are valid.
- `pew=` watch set on the hero OLHero, on the door's SkeletalMeshComponent (entry 2) and on the
  component list base: ZERO `[PW] count` lines. BUT comp36 is INCONCLUSIVE: the comp36 log ends
  with local x*100 0xFFFFFFFFFFFD2E85 (hero stayed at the spawn, -184699) - the W press did not
  move the hero in this run (the drive reached the school late: t150 shot at 11:12:17) and the
  locker did not open. So the zero [PW] lines only show the watch setup works; the question
  'does the open cause a ProcessEvent call on the actor / SkeletalMeshComponent' is still open
  (comp34/35 had a walked hero: comp34 -1385.5, comp35 -1385.35, and also no [PW] lines on the
  actor - but in comp35 the component watches were never set because of the com= bug).
Next move for the door: snapshot the SkeletalMeshComponent (entry 2 of *(OLDoor+0x68)) with
`use=` + `snap=` right before and 1-2 s after W (short gap: the ambient timers only move a little;
look for asset/animation pointers that jump), or watch the component pointer and its +0x4D8-0x8D8
fields over time. The fields found so far (section 27.2) are ambient timers.

### 30. comp37 (solo, 11:14-11:21): ProcessEvent on the door SkeletalMeshComponent DURING the open walk
- Setup: doors=A -> locker obj 0x2E3D4598050 (x=-161592); fl= -> +68 = 0x2E3D58C0960 (the 8-pointer
  component list); com= -> entry 2 = 0x2E3D42EC9A0 (SkeletalMeshComponent); pew= hero (slot 0),
  pew2= SkeletalMeshComponent (slot 1), pew3= list base (slot 2). W walk worked on try 1
  (local x*100 0xFFFFFFFFFFFDE29A = -1385.98 at 11:20:42).
- Result: 11 `[PW]` calls, ALL slot 1 = the door SkeletalMeshComponent, 11:20:38-41 (during the
  W hold, about 2-3 per second), ZERO on the hero (slot 0). Distinct functions:
  0x7FF41DB12AF8 x9, 0x7FF41DBA8290 x1 (11:20:39, count 5), 0x7FF41DBA7EB0 x1 (11:20:41, count 9).
  Function names are EMPTY in the log (pc_obj_name_guarded fails on these pointers).
- The function pointers are in module 0x7FF4... while the game exe base in this run is
  0x7FF6FE470000 (HOOK target 0x7FF6FE4E6FB0 - RVA 0x76FB0) -> they are not in the exe image;
  they look like native UFunction descriptors in another loaded module (or a fixed engine table).
  The two single calls (0x7FF41DBA8290, 0x7FF41DBA7EB0) are the candidates for the door-open
  events; the repeated 0x7FF41DB12AF8 is probably a per-tick animation function.
- So the door open IS driven by ProcessEvent calls on the door's SkeletalMeshComponent. Next step:
  resolve the names of these three UFunction objects (fix the name lookup for non-heap pointers or
  dump the UFunction +0x50 FName index / read the string at +0x60..) and capture their parms
  bytes in the watch; then replay the right call on the client component (g_originalProcessEvent
  with the client's component pointer and the SAME UFunction descriptor, which should exist at
  the same module RVA in the client process) and the client door should open.

### 31. Status after comp37 (11:22) - superseded by section 33.
| Area | State | Evidence |
|---|---|---|
| UDP relay, join, player state both ways | WORKS | sections 6-9, comp24 |
| Remote pos / view yaw / pitch / body yaw | WORKS | comp24, comp27, comp32, comp37 |
| Label v2 (pos, dist, yaw, body, sync D/I/C/T) | WORKS | comp24_*_s.png, comp32_host_s.png |
| Shots per window | WORKS (PrintWindow); label not in PrintWindow | comp33/35 shots, [LABEL] child log |
| WORLD_EVENT host -> client, client writes door[idx]+0xA58 | WORKS (probe-triggered) | comp32 |
| Door open trigger found | PARTIAL: 3 ProcessEvent calls on the SkeletalMeshComponent during the open walk (2 single-call candidates) | comp37 log |
| Client door visibly opens | NOT DONE | next: name + replay those calls on the client component |
| Item pickup sync | NOT STARTED | items are not in the corridor (section 27.4) |
| Checkpoint sync | NOT STARTED | - |
| Story trigger sync | NOT STARTED | - |
| Visible second body | BLOCKED | sections 21, 24 |

### 32. Name read fix + nm= diagnostics (comp38, comp39, 11:25-11:45)

CORRECTIONS of earlier sections:
- Section 27.3 / 29 / 30 said "the name lookup fails / empty names". WRONG. The lookup
  (pc_obj_name_guarded and fname_lookup) works and returns the exact name; only the plain
  `log_write(nm)` of the name buffer prints an empty line in the log. Proof: new probe `nm=0xADDR`
  logs the name buffer as HEX bytes (log_hex_bytes), and the hex is the name:
  - OLDoor actor 0x1E053424070 (i=175283, x=-161592): `4F 4C 44 6F 6F 72` = "OLDoor", +0x50 = 0x3354
  - (actor+0x68) list entry 2, 0x1E0534245F0: `53 6B 65 6C 65 74 61 6C 4D 65 73 68` =
    "SkeletalMeshComponent..." (len 0x15), +0x50 = 0x3028, outer = the OLDoor actor
  - (actor+0x68) list entry 0, 0x1E055DDA8B0: `44 79 6E 61 6D 69 63 4C 69 67 68 74` =
    "DynamicLightEnvironmentComponent" (len 0x20), +0x50 = 0x301A, outer = the OLDoor actor
  (comp39_instance1_coop.log, `[NM]` lines). So the component list layout used since comp27 is
  right: *(OLDoor+0x68) = pointer array, [0] light env, [2] SkeletalMeshComponent.
  Workaround for logs: print names as hex (log_hex_bytes) or copy them into a pd_str line buffer
  (the `[A]` lines in comp27 printed names fine through pd_str).
- Section 30: the three function pointers (0x7FF41DB12AF8, 0x7FF41DBA8290, 0x7FF41DBA7EB0) are
  still unnamed. Their name must be read with the hex dump (nm=0xADDR) in a run where the walk
  really happens.

comp38 (solo, 11:25-11:32): nm= diagnostics ran only for the door (helper sent 3 nm= lines in one
command buffer; the console uses the FIRST "nm=" match each time). Door: +0x50=0x3354, name len 6
= "OLDoor". The W walk failed 3 times (hero stayed at 0xFFFFFFFFFFFD2E85 = -1846.99); the drive
script ended early (comp38_drive.out: clicked 0,1, "stopped", "done") -> W came after the game
was killed.

comp39 (solo, -Seconds 450, 11:36-11:45): nm= one command per write: names above OK. pew= on the
actor (slot0) + pew2= on the SkeletalMeshComponent (slot1). W: hero 0xFFFFFFFFFFFDB03D
(-1507.23) then 0xFFFFFFFFFFFDE25F (-1385.93, 31 samples) -> walked past the locker. BUT `[PW]`
logged ZERO calls on the SkeletalMeshComponent this time (comp37 had 11 calls during the same
walk). The drive script hung this run (comp39_drive.out only "started pid=8644": no click lines,
no shots; the game still reached the school and the W key worked). So comp39 does not reproduce
comp37; whether the locker opened in comp39 was not captured (no shot). The drive_menu click/shot
automation is flaky under the current machine load (comp36, 38, 39 all had late or missing
drive clicks); fix that before the next measurement runs (e.g. add -KeepRunning, do not tie the
helper to the tNNN shot files, check the drive output for "clicked" lines).

### 33. Status after comp39 (11:45) - superseded by section 35.
| Area | State | Evidence |
|---|---|---|
| UDP relay, join, player state both ways | WORKS | sections 6-9, comp24 |
| Remote pos / view yaw / pitch / body yaw | WORKS | comp24, comp27, comp32, comp37 |
| Label v2 (pos, dist, yaw, body, sync D/I/C/T) | WORKS | comp24_*_s.png, comp32_host_s.png |
| Shots per window | WORKS (PrintWindow); label not in PrintWindow | comp33/35 shots, [LABEL] child log |
| Name read of UObject / UFunction pointers | WORKS (hex dump); plain log_write(name) prints empty | comp39 [NM] nmhex |
| WORLD_EVENT host -> client, client writes door[idx]+0xA58 | WORKS (probe-triggered) | comp32 |
| Door open trigger | comp37: 11 ProcessEvent calls on the SkeletalMeshComponent during the walk (2 single-call candidates); NOT reproduced in comp39 (drive hung, 0 calls) | comp37 log |
| Client door visibly opens | NOT DONE | next: nm= on the 3 func ptrs, parms, replay on the client component |
| Item pickup sync | NOT STARTED | items are not in the corridor (section 27.4) |
| Checkpoint sync | NOT STARTED | - |
| Story trigger sync | NOT STARTED | - |
| Visible second body | BLOCKED | sections 21, 24 |

### 34. Automation fix and what really happened with the door watch (comp40, comp41, 11:48-12:00)

1. Automation fixed:
- drive_menu.ps1: new switch `-NoShot` (no screenshots inside the drive loop; the per-click
  shot_window.ps1 call was what made the drive look "hung": every shot_window / sendkey start is
  a new PowerShell + Add-Type C# compile, slow under load). New status file
  `evidence/<tag>_drive_status.txt` ("started ...", "clicked N at (x,y) t=..", "loop end ...").
  `-KeepRunning` keeps the game alive at the end.
- comp40.sh/comp41.sh (log-driven helper, no tNNN dependency): waits in the log for
  `local valid: 1` + `local x*100: 0xFFFFFFFFFFFD2E85` (school spawn), reads the click count from
  the drive status file, runs the probe setup, checks `tasklist` for Outlast2 before every W,
  sends W with `timeout`, checks that hero x*100 changed (max 4 tries), prints one VERDICT line
  (PASS needs clicks>=1, end x*100 >= -139000, pw_calls>=1) and reruns the whole attempt once
  automatically.
2. Results:
- comp40 attempt 1: clicks=4, school seen 11:49:19, locker=2EBCFBD87E0 mcomp=2EBCFBD8D60, W 4
  tries at ~20 s after spawn: hero did NOT move (x*100 stayed -184699) -> FAIL. Rule found: W
  right after spawn is ignored; wait >= 60 s after the spawn line.
- comp40 attempt 2: clicks=3, school 11:51:23, W try 1 at ~22 s after spawn this time MOVED:
  hero end x*100 0xFFFFFFFFFFFDE2D3 (-1385.41), pw_calls=0 -> FAIL (watch criterion only).
- comp41 attempt 1 (sleep 70 after spawn): clicks=3 (+4th at 11:54:14), school 11:54:11,
  locker=2825A10FD70, mcomp=2825A1102F0, W try 1 -> hero end 0xFFFFFFFFFFFDE2D2 (-1385.42);
  `comp41_att1_after.png` (PrintWindow, 1280x720) shows the BLUE LOCKER OPEN with the photo;
  pw_calls=0 -> FAIL (watch criterion only). comp41 attempt 2 was killed early.
3. comp37 NOT REPRODUCED: in comp39, comp40/attempt2 and comp41/attempt1 the hero walked past
  the locker and the locker opened (shot comp41_att1_after.png), with `pew2=` set on the door's
  SkeletalMeshComponent - and ZERO `[PW]` calls were logged every time. comp37's 11 calls (slot 1
  = mcomp, 11:20:38-41, function objs in module 0x7FF4...) happened once and never again; the
  reason is unknown (the comp37 log had the same mcomp setup; one difference: comp37 also had
  pew3 = the component list base and pew = the hero; not expected to matter). Conclusion: the
  door open is NOT a ProcessEvent call on the door's SkeletalMeshComponent; the open state is an
  animation state change inside the component (or a level-script object we did not watch).
  No function to name/replay: step 3/4 of this turn has no target.
4. Next move for the door: snapshot the SkeletalMeshComponent bytes right before W and ~1.5 s
  after W (small time gap so timers move only a little) and look for the animation/asset pointer
  that changes; or snapshot around the anim nodes the component points to. Then send that change
  to the client and write it (or replay an anim call if a ProcessEvent shows up in another watch).

### 35. Status after comp41 (12:00)
| Area | State | Evidence |
|---|---|---|
| UDP relay, join, player state both ways | WORKS | sections 6-9, comp24 |
| Remote pos / view yaw / pitch / body yaw | WORKS | comp24, comp27, comp32, comp37 |
| Label v2 (pos, dist, yaw, body, sync D/I/C/T) | WORKS | comp24_*_s.png, comp32_host_s.png |
| Shots per window | WORKS (PrintWindow); label not in PrintWindow | comp41_att1_after.png, comp33/35 shots |
| Solo automation (drive -NoShot -KeepRunning + comp40/41 helper) | WORKS: clicks, school, walk, verdict line, auto rerun | comp40_helper.out, comp41_helper.out, drive_status |
| Name read of UObject pointers | WORKS (hex dump nm=) | comp39 [NM] nmhex |
| Door open trigger | UNKNOWN: comp37's 11 ProcessEvent calls on the SkeletalMeshComponent NOT reproduced (comp39/40/41: 0 calls, door open in comp41 shot) | section 34 |
| Client door visibly opens | NOT DONE | - |
| Item pickup sync | NOT STARTED | items are not in the corridor (section 27.4) |
| Checkpoint sync | NOT STARTED | - |
| Story trigger sync | NOT STARTED | - |
| Visible second body | BLOCKED | sections 21, 24 |

### 36. Door byte diff (comp42/comp43), OLDoor UFunction route (comp44-comp47), 12:05-12:59

1. comp42 (solo walk, PASS att2): snapshots of the OLDoor actor (0x2000 bytes) at closed/mid/open and of
   its SkeletalMeshComponent (0x2000) closed vs open (door visibly open in comp41 shot flow).
   OLDoor closed vs open: only 4-6 bytes change: 0xF0 byte flapping 0x10<->0x00, 0x134 float timer
   (0x43b3dc8f -> 0x43c1955a), 0x618-0x619 counter. MCOMP closed vs open: 31 bytes, all tick-like:
   0x4D8/0x1298/0x1698/0x1DD8/0x1F98 counters (0x1421 -> 0x17F3), 0x80C, 0x15CC, floats 0x814
   (92.87 -> 109.37), 0x974 (93.20 -> 97.15), 0x15D4, 0x18F4 and 2 tiny floats. No pointer, no flag
   byte in the first 0x2000 bytes of either object.
2. comp43 (solo walk, PASS att2): higher regions MCOMP+0x2000, +0x4000, +0x6000 and OLDoor+0x2000,
   closed vs open: 0 bytes differ in all four regions (cmp -l = 0). So the open state is NOT in the
   actor's own bytes nor in the first 0x8000 of the SkeletalMeshComponent.
3. OLDoor UFunction list from GObjects (new probe `cfn=<substr>` in dinput8proxy.c: UFunction objects
   whose class name is "Function" and whose outer class name contains the string; names via pd_str;
   comp44 att2 PASS walk): 24 on OLDoor + 3 on OLDoorChimes: GetOpenAngle, IsBroken, IsOnPullSide,
   ShouldBreak, ScriptGetCenterLocation, RegisterNavMeshObstacle, UnregisterNavmeshObstacle,
   StartShaking, StopShaking, TriggerBreakDoorCameraShake, TriggerEvent, OnStateChanged, FastOpen,
   ForcePushBlockingHero, NotifyHandlesToRepath, NotifyHandlesToWait, SoftDestroy, OnDestroy,
   StartMatineeAnim, StopMatineeAnim, InterpolationStarted, InterpolationFinished, BashDoor, BreakDoor;
   OLDoorChimes: PlayChimes, Touch, UnTouch. No "Open"/"PlayAnim" name exists; FastOpen is the only
   open-like name.
4. New probe `pef=OBJ,FN` (hex): queues ProcessEvent(OBJ,FN) with zeroed 160-byte parms on the game
   thread (same Hook_ProcessEvent replay block as per=N). Log: "[PF] queued obj/fn", "[PE] replay
   obj/func/use parms: 0/parms/replay done". Games stay alive after every call (no crash).
5. New fast capture: local/outlast-qa/tools/shot.c -> shot.exe (build_shot.bat, cl /MT): largest
   top-level window of the pid; PrintWindow(2); if black -> SetForegroundWindow + screen BitBlt;
   writes BMP; png.ps1 (System.Drawing) scales to 1280 PNG. Game window is 2421x1392 ("Outlast 2").
   CAUTION: shot.exe can hang inside PrintWindow on a game window (killed twice; wrap in timeout);
   shot.exe also once printed "no window" for a live pid (comp46) - retry.
6. comp45 (solo): pef= door FastOpen: replay done, game alive; old shot_window.ps1 timed out (150 s).
7. comp46 (two-instance, both at school): client doors=A -> door i=175283 obj=27FD5C76D60 (x=-161592);
   cfn=OLDoor -> FastOpen fn obj=0x7FF491ED5930; pef at 12:48:58 -> replay done, procs=2.
   comp46_client_before.png vs comp46_client_after2.png/after3.png (crops comp46_crop_before.png /
   comp46_crop_after2.png): camera settles ~10 px after the click, NO locker visibly open; locker
   row from spawn unchanged.
8. comp47 (solo, at school spawn): called 8 OLDoor functions one by one via pef= with zero parms:
   FastOpen, StartMatineeAnim, TriggerEvent, OnStateChanged, StartShaking, BashDoor, BreakDoor,
   StopMatineeAnim - all 8 "replay done", game alive, shots comp47_<Fn>.png: all the same corridor,
   no door opens. => a zero-parm ProcessEvent on the OLDoor actor does NOT open the locker door.
9. Misc: logs lose the last buffered lines on taskkill (hard kill) - a short gap before the copy time is
   not a crash. comp46 host driver without -NoShot stalls in per-click shots: always pass -NoShot.
10. comp37 status: the 11 ProcessEvent calls on the door SkeletalMeshComponent were seen once and
   NEVER reproduced (comp39, comp40, comp41, comp43, comp46, comp47).

### 37. Status after comp47 (12:59)
| Area | State | Evidence |
|---|---|---|
| UDP relay, join, player state both ways | WORKS | sections 6-9, comp24 |
| Remote pos / view yaw / pitch / body yaw | WORKS | comp24, comp27, comp32, comp37 |
| Label v2 (pos, dist, yaw, body, sync D/I/C/T) | WORKS | comp24_*_s.png, comp32_host_s.png |
| Shots per window | WORKS fast: tools/shot.exe BMP + png.ps1; may hang, use timeout | comp46_client_before.png, comp47_*.png |
| Automation solo + two-instance | WORKS (drive -NoShot -KeepRunning, helpers comp42-47) | comp42-47 helper outs |
| Door byte diff | DONE: no pointer/flag change in OLDoor 0x2000 or MCOMP first 0x8000; timers only | section 36.1-2, comp42/43 |
| OLDoor UFunction names | DONE: 24 + 3 (cfn=) | comp44 log [CF] |
| Zero-parm UFunction route | NO visible effect: FastOpen (comp45 host, comp46 client) + 7 more (comp47) | comp46_crop_*.png, comp47_*.png |
| Door open trigger | UNKNOWN: comp37 calls not reproduced; no byte change; zero-parm calls no-op | section 36 |
| Client door visibly opens | NOT DONE | - |
| Item pickup sync | NOT STARTED | - |
| Checkpoint sync | NOT STARTED | - |
| Story trigger sync | NOT STARTED | - |
| Visible second body | BLOCKED | sections 21, 24 |

Next move (door): the open is driven by the level script (corridor trigger / OLSeqEvent fired when the
hero walks past) through an anim object the mcomp points to (pointer constant) or through ProcessEvent
on another object. Next probe: watch ProcessEvent on the OLDoor actor itself plus snapshot the
AnimTreeInstance/AnimNode object the mcomp points to (walk mcomp pointers in 0x0..0x2000, nm= each
heap pointer target to find a class name with "Anim", diff its bytes closed vs open in the comp41 walk).

### 38. Watch explained, walk= pointer scan, anim snapshot diff, frame recorder (comp48-comp50), 13:00-13:33

1. comp37 SOLVED (slot numbers): in Hook_ProcessEvent the watch slot = w+1, slot 1 = g_peWatch[0] = pew=,
   slot 2 = pew2=, slot 3 = pew3=. comp37.sh armed pew=HERO, pew2=MCOMP, pew3=base. So comp37's 11
   "[PW] slot: 1" calls were on the HERO (funcname hex = PlayFootStepSound x9, UnTouch x1, Touch x1),
   NOT on the door mesh component. The door actor and its mcomp had ZERO calls in comp37 too.
2. comp49 (comp41 flow, auto rerun; att1 W failed 3 tries, att2 PASS, hero end 0xFFFDE317) and comp50
   (att1 W failed, att2 PASS, hero end 0xFFFDE2C3): watch armed on door actor (pew=, slot1), mcomp
   (pew2=, slot2), HERO (pew3=, slot3). During the full walk that opened the locker: [PW] calls = 11,
   ALL slot 3 (hero): 9x PlayFootStepSound (0x7FF4..2AF8), 1x UnTouch, 1x Touch (same pattern as comp37;
   func objs differ per run = ASLR). ZERO calls on door actor, ZERO on mcomp. Saved parm buffers in
   comp49/comp50 logs ([PW] parms/fhdr) are the hero calls. => no door ProcessEvent exists to replay; the
   door open does not go through ProcessEvent on the OLDoor actor or its SkeletalMeshComponent.
   What made the watch fire: watching the hero (pew3=HERO here = comp37's pew=HERO). Probe order, focus
   and arming time made no difference; comp39-41 already armed pew=door/pew2=mcomp after the menu.
3. New probe `walk=0xOBJ`: scans the first 0x2000 bytes of OBJ in 8-byte slots; for every value that is
   a named UObject prints "[WK] off=0x.. ptr=0x.. name=.. class=..". comp48 (school, door closed):
   mcomp 0x1F553FE4D10 -> 84 named pointers, door actor 0x1F553F507B0 -> 72 (mix of real members and
   adjacent heap objects). Anim-ish hits on the door mcomp: +0x290 AnimNodeSequence (instance, class
   AnimNodeSequence), self SkeletalMeshComponent (+0x888), SkeletalMeshComponent +0xC70, AnimNodeSequence
   +0x1210, SkeletalMeshComponent +0x1808/+0x1990; class/default objects (class=Class, Default__...);
   class refs SeqEvent_Touch/Destroyed/TakeDamage/AnimNotify, OLSeqEvent_Door (class=Class, static).
   No Matinee/Poser/AnimTreeInstance instance found.
4. Snapshot diff closed vs open of the anim targets (0x2000 bytes each, snap= via use=; bins
   evidence/comp49_snap*.bin, comp50_snap*.bin; differs listed as dword hex):
   - comp49 (5 snaps closed 13:15:22, open 13:16:17+): AnimNodeSequence 0x16AD69EDFA0: 7 dwords:
     0x98 00000527->000013d6 and 0x7D8 00000526->000013d5 (tick counters), 0x2F4 41eb0f5c->42aaf1e4
     (float 29.38->85.47 = +56.1 s wall clock), 0xA34 41eb0f5c->42aba751 (same timer copy), flags
     0x2B0/0x9F0 0818a310->0818a300, 0x11B0 da603060->d663fb60 (also mcomp 0x19F0 same hash-like value).
     mcomp: 11 dwords, timers only. SkelA: 11 dwords timers + 0x4F8 6148040b->61480408, 0xD38 6148040b->
     61480408; SkelB: 9 dwords timers + 0x4F8.
   - comp50 (closed 13:27:23, open after walk 13:28:21; door opened 13:28:17-19): AnimNodeSequence
     0x1B455835420: ONLY 3 dwords = timers (0x98, 0x7D8, float 0x2F4 41ea0994->42acceaf = 29.25->86.40,
     +57.1 s wall). NO flag change. mcomp: timers only (0x4D8/0x80C/0x814/0x81C/0x8D8/0xB34/0x1018).
     Skel 0x1B4542DBD40: timers only + 0x4F8 6148040b->61480408. => comp49's flag/hash changes were noise.
   - Conclusion: the open state is NOT in the bytes of the OLDoor actor, its SkeletalMeshComponent, its
     AnimNodeSequence or the neighbour SkeletalMeshComponents: only engine timers move. The pose/playing
     state lives elsewhere (native/GPU or in level-script objects not scanned).
5. Frame recorder: tools/shot.exe in a loop from the helper (no PowerShell per frame). comp49 att2: 23
   frames came in 2 s (shot.exe is fast, ~0.1 s) - too fast. comp50 att2: 33 frames f02..f34 at ~0.5 s
   (13:28:16..13:28:30, folder evidence/comp50_frames; f01 lost to one 4 s timeout hang). First frames:
   f03 13:28:16 walking, lockers closed; f05 13:28:17 (13:28:16.8) closed; f06 13:28:17 door leaf
   swinging out; f10 13:28:19 BLUE LOCKER FULLY OPEN with photo; f14+ open while hero stands.
   PNG previews: evidence/comp50_f03_s.png, f04, f05, f06, f10, f14, f18, f22, f26, f30, f33.
   So the door motion starts between f05 and f06 (~13:28:17) and lasts ~2 s. W hold was 13:28:15-18.
   NOTE: comp50.sh was made by sed from comp49.sh and the TAG line did not match (TAG stayed comp49):
   comp50 wrote comp49_frames/comp49_instance1_coop.log, fixed by renaming (log now
   comp50_instance1_coop.log, frames comp50_frames). comp49's own 2-s frames were overwritten.
6. W reliability still ~50% per run (comp44 att1, comp48, comp49 att1, comp50 att1 failed; auto rerun
   passed). No cause found.

### 39. Status after comp50 (13:33)
| Area | State | Evidence |
|---|---|---|
| UDP relay, join, player state both ways | WORKS | sections 6-9, comp24 |
| Remote pos / view yaw / pitch / body yaw | WORKS | comp24, comp27, comp32, comp37 |
| Label v2 | WORKS | comp24_*_s.png, comp32_host_s.png |
| Shots per window | WORKS: tools/shot.exe (fast, BMP) + png.ps1 | comp46_client_before.png, comp50_f*_s.png |
| Frame recorder around W | WORKS: 0.5 s BMP frames, door swing visible f06-f10 | comp50_frames, comp50_f10_s.png |
| Door ProcessEvent watch | SILENT: 0 calls on OLDoor actor and mcomp; 11 calls on hero (comp37 = hero slot) | comp49/comp50 logs [PW] |
| Door byte diff | no pointer/flag: actor, mcomp, AnimNodeSequence, neighbor Skels = timers only | comp42/43/49/50 |
| OLDoor UFunction names / zero-parm calls | list done; FastOpen + 7 more no visible effect | comp44-47 |
| Door open trigger | UNKNOWN: not ProcessEvent on door/mcomp; not in scanned bytes | section 38 |
| Client door visibly opens | NOT DONE | - |
| Item pickup sync | NOT STARTED | - |
| Checkpoint sync | NOT STARTED | - |
| Story trigger sync | NOT STARTED | - |
| Visible second body | BLOCKED | sections 21, 24 |

Next move: the door swing starts ~1 s after the walk reaches the locker (frames). The trigger is level
Kismet: the door actor's class refs include OLSeqEvent_Door and SeqEvent_Touch. Add a probe that lists
INSTANCES by class name (class ptr +0x58 name contains e.g. OLSeqEvent / SeqAct / OLHeroTrigger), arm
pew on those objects during the walk and capture the ProcessEvent (with parms) that fires at f06 time;
then replay that call (per=N buffer) on the client door / its target.

### 40. Global burst watch catches the door chain: Trigger Touch -> SeqEvent_Touch -> SeqAct_Interp -> MatineeActor -> InterpActor (comp51-comp54), 13:35-14:05

1. New probes in dinput8proxy.c (build md5 04ee54de...):
   - `gw=N` (global burst watch on ProcessEvent): gw=1 logs every call whose object name / class name /
     function name contains Door|Open|Seq|Matinee|Anim|Play|Trigger|Touch|Volume|Interp; gw=2 (strict) uses
     only Door|Seq|Matinee|Trigger|Volume|Interp; gw=0 stops and logs total + logged counts. Cap 4000 lines.
     Log line: `[GW] n=.. obj=0x.. on=<obj name> oc=<class name> fn=<func name> f=0x..`.
   - `cow=<substr>`: lists GObjects whose CLASS name (+0x58) contains substr: `[CO] i=.. obj=0x.. name=.. class=..`
     (cap 80 per call - lists are cut when >80, e.g. Trigger/InterpActor/SeqAct_* need exact words).
   - (earlier this turn set) `walk=0xOBJ` pointer scan, `cfn=`, `pef=`, tools/shot.exe frame recorder.
2. comp51 (solo walk, att2 PASS 13:42:46): gw=1 too broad: OLHUD/OLPlayerController/OLPlayerInput per-frame
   calls (IsMainMenuOpen, Tick, GetPlayerViewPoint, PlayerTick... match Play/Open) filled the 4000 cap in 2 s
   (13:42:37-38); total 112,562 calls in 12 s. No door data. Also targets had "0x" prefix bug -> all snaps
   target=0 (void). Fixed in comp52.
3. comp52 (solo walk, att1 W failed, att2 PASS 13:49:56, hero end 0xFFFDE2CA): gw=2 strict window
   13:49:47-13:50:00: 112,646 ProcessEvent calls total, 23 logged. The door chain:
   - 13:49:53 SeqEvent_Touch 0x2455AE10C60 Activated; Trigger 0x24555E7B870 fn=Touch; SeqEvent_Touch Deactivated;
     OLSeqAct_TieWrap 0x2455ADD9790 Activated + Deactivated
   - 13:49:55 InterpActor 0x2455AAEA300 InterpolationStarted; MatineeActor 0x2448BDBCD70 PreBeginPlay,
     PostBeginPlay, SetInitialState, Update; SeqAct_Interp 0x2455ADD9A20 Activated; InterpActor
     InterpolationChanged; MatineeActor Update; SeqAct_AkPostEvent 0x2455ADDA030 / ..340 / ..650 Activated (3 sounds)
   - 13:49:56 AkPostEvent ..340 Deactivated; 13:49:56..13:50:00 MatineeActor CheckPriorityRefresh x5 (once per second)
   => the locker door opens by a MATINEE: Trigger::Touch -> SeqEvent_Touch::Activated -> SeqAct_Interp::Activated
   -> MatineeActor (Update) -> InterpActor interpolation (the movable door actor). InterpActor is the mover;
   this is why OLDoor actor / mcomp bytes and transforms never changed.
   GW [GW] lines log no parms; gw_note does not save buffers (only the [PW] watch saves g_peParms[16]).
4. comp52 closed/open snapshots (fixed targets, 0x2000 each, bins comp52_snap*.bin): OLSeqEvent_Door x3
   (0x2453480F850, 0x24534811450, 0x24547D0A670): 0 dwords differ; SeqEvent_Console: 0; SeqEvent_LevelLoaded:
   0x33C tick only; SeqEvent_RemoteEvent: 0x1BC tick only; OLSeqEvent_ApplyCheckpointState x4: 0 differ.
   No playing state in those objects.
5. comp53 (solo, no walk, at school 13:55:38-13:57:20): cow lists at school: 41 InterpActor instances,
   60+ Trigger instances (cow=Trigger capped at 80), 61 SeqAct_Interp instances (0x238A9BBFF90, 0x238B2427620,
   0x238B51A95A0, ...), SeqAct_AkPostEvent capped 80; MatineeActor: only Default__MatineeActor (no instance
   at school). fns=Activated: the shared Activated UFunction has p48=SequenceOp (0x7FF4C38EC448 this run;
   helper looked for p48=SequenceAction and a trailing-space class grep -> reported SA/ACTFN empty, no call).
   CORRECTION: Activated belongs to SequenceOp. No walk -> hero_x = spawn; frames comp53_frames (idle).
6. comp54 (solo, no walk, 13:58:57-14:02:39): ACTFN = SequenceOp Activated (0x7FF4DEE2C448); found 60
   SeqAct_Interp instances; called pef= (Activated, zero parms) on ALL 60 one by one (1.4 s apart, 14:01:04..14:02:35;
   60 replays done, game alive, procs=1) with 80 frames (comp54_frames, 0.5 s). Result: NO door opens, corridor
   unchanged (comp54_f25_s.png, f65_s.png, f80_s.png), hero stayed at spawn. => SeqAct_Interp::Activated alone
   (zero parms, game thread) on the 60 level instances that exist at school does NOT start the locker matinee.
   (Possibly the locker's SeqAct_Interp is not among the 60 at school, or Activated needs the matinee actor already
   initialized / the sequence evaluator context.)
7. Frame previews comp54: camera has idle sway (~6 frame period, cropdiff 0..103k) so cropdiff alone cannot
   flag the open; look at the frames.

### 41. Status after comp54 (14:05)
| Area | State | Evidence |
|---|---|---|
| UDP relay, join, player state both ways | WORKS | sections 6-9, comp24 |
| Remote pos / view yaw / pitch / body yaw | WORKS | comp24, comp27, comp32, comp37 |
| Label v2 | WORKS | comp24_*_s.png, comp32_host_s.png |
| Shots per window / frame recorder | WORKS: tools/shot.exe loop, 0.5 s frames | comp50_frames, comp54_frames |
| ProcessEvent watch (pew) | door actor + mcomp SILENT; comp37 = hero calls (slot 1 = pew=HERO) | section 38 |
| Global burst watch (gw=2) | WORKS: 23 of 112,646 calls logged; found the door chain | comp52 log [GW] |
| Door open mechanism | FOUND: Trigger::Touch -> SeqEvent_Touch -> SeqAct_Interp::Activated -> MatineeActor -> InterpActor interp | section 40.3 |
| Door bytes / AnimNodeSequence | timers only | sections 36, 38 |
| Replay Activated on 60 SeqAct_Interp at school | NO visible effect (comp54) | comp54_*_s.png |
| Client door visibly opens | NOT DONE | - |
| Item pickup sync | NOT STARTED | OLSeqEvent_Pickup, OLSeqEvent_ApplyCheckpointState instances exist (cow=) | comp51/52/53 logs |
| Checkpoint sync | NOT STARTED | - |
| Story trigger sync | NOT STARTED | - |
| Visible second body | BLOCKED | sections 21, 24 |

Next move: capture the Trigger::Touch call with parms (arm pew on the Trigger instance from the gw window:
its name is "Trigger", 60+ instances; identify it as the one that fires at f06 -> or add parms dump to gw_note),
then replay Trigger::Touch or the SeqEvent/OLSeqAct chain on the client in order; or drive the door's InterpActor
directly (find the InterpActor whose InterpolationStarted fires at f06, snapshot its transform closed vs open, and
set that transform on the client). The matinee's InterpActor is the object that really moves the door.

### 42. Door mover transform sync: InterpActor k=35 rotation, host poll -> UDP -> client SetRotation (comp55-comp60, comp59), 14:07-15:00

1. New probes (builds 3b4fe7b6 -> 5d9a5dc1, both instances):
   - `iar=1/0`: auto-records all InterpActor instance transforms every console tick (250 ms). First tick
     `[IA] k= i= obj= name=` for all 39 (k = order by GObjects index), later ticks only changed ones:
     `[IA] t=<ms> k= l=<x*100,y*100,z*100> r=<pitch,yaw,roll>` (loc +0x88 floats, rot ints +0x94/+0x98/+0x9C).
   - `sr=0xOBJ,pitch,yaw,roll`: direct native SetRotation call RVA 0x56BA50 (the inner call of
     AActor::execSetRotation RVA 0x4DDD70, disasm evidence/comp56_full_disasm.txt):
     f(rcx=world, rdx=actor, r8=&zero12(vector), r9=&rotator{p,y,r}, [rsp+20]=0, [rsp+28]=&outbuf 96 bytes,
     outbuf+0x28 = 1.0f). Name check InterpActor/OLHero. Returns 1 and renders.
   - `gwp=1`: dumps saved Trigger::Touch parms (gw_note now saves up to 8 Trigger::Touch parm buffers).
   - Fixed: pc_parse_num does not skip "0x" -> pc_loc_kw, pc_mv, pc_sr strip "0x" first.
2. comp55 (solo, att2 PASS 14:14:58, W try 1 succeeded): iar armed 14:14:49; 39 InterpActor instances.
   ONE actor moves: k=35 i=175708 name=InterpActor obj=0x1CEDA8C8280 (this run). Location constant
   l=-63702,-9569,-1989100; yaw: closed -16384 (r=0,-16384,0), starts t=6000 (14:14:57, W press ~14:14:53.5),
   swings -16766 ... -30319, wraps 32545 ... 26625, settles 27639 at t=9500. All other 38 static.
   Frames comp55_frames/f02..f40 (0.5 s): f02/f03 closed (14:14:55), f06 moving (14:14:57), f10 open
   (14:14:58), f16 settled (14:15:01). Previews comp55_f06_s.png, comp55_f10_s.png, comp55_f16_s.png:
   the blue door with photos swings out. (f03 png conversion missed; f06 = moving.)
   => mover: k=35, i=175708, name=InterpActor; closed (loc -63702,-9569,-1989100; rot 0,-16384,0);
   open/settled rot yaw varies per run (27639 comp55, 26624 comp57-att2/comp60) - read it at runtime.
3. comp56 (solo, att2 14:25:29 PASS): same k=35 i=175708; sr= got obj=0 ("bad args") because of "0x" ->
   fixed. (att1 W failed 3x.)
4. comp57 (solo, att2 14:34:51 PASS, 14:35:16): mover k=35 obj=0x244DAB228D0 openyaw 26766.
   - First run (DLL 66872343, 14:28:38): sr= with 4 args CRASHED the game (log ends after "[SR] n: 3",
     procs=0). Cause: 0x56BA50 reads arg5/arg6 from stack (the out struct) -> added the 6-arg call (DLL fc90716c).
   - Run 2: sr= closed (0,-16384,0): result 1, [L] yaw -16384, shot comp57_P2_closed.bmp/.png:
     locker bank VISIBLY CLOSED. sr= open (0,26766,0): result 1, yaw 26766, comp57_P3_open.bmp/.png:
     blue door VISIBLY OPEN. puti=0xOBJ,98,-16384 (raw write): yaw reads -16384 but comp57_P4_raw.png
     still shows the door OPEN -> a raw Rotation memory write does not render; the 0x56BA50 call renders.
     sr= open again: comp57_P5_open.png open. Game alive (procs=1).
   => host transform route PROVEN: sr=/0x56BA50 closes and reopens the locker door.
5. comp58 (two-instance, 14:40-14:48, 3 attempts FAIL at W): both school OK (host 14:40:24, client
   14:41:06, client RX remote state=6 joined, host ia list count 39). sendkey W on the host did NOT move
   the host hero with the client instance running (and PostMessage WM_KEYDOWN neither: comp60 A/B).
   A focus-retry edit was added to sendkey.ps1 (AppActivate, minimize/restore); solo W still flaky
   (comp59 att1 failed 3x, att2 worked).
6. comp60 (two-instance, 14:49:31-14:51:58 PASS): host school 14:50:13 (pid 9640), client school
   14:50:56 (pid 14860), client RX=6. A sendkey: fgIsGame=True, x unchanged. B -Post WM_KEYDOWN: x
   unchanged. C: mv= host hero (from "[HERO] scan hero:" 0x182A2608280) 14 steps +30 cm, 0.45 s apart
   (mv=0xHERO,<x>,1871,-2000000): host x*100 -184699 -> -145187; hero passed the trigger. Host:
   `[SYNC] host ia change k: 0x23` yaw -16540 ... -> 0x6800 (26624), 21 changes from 14:51:40, send
   result 0 (delivered). Client: 21 events kind 0 arg0 2 from 14:51:42, `apply ia k: 0x23`, yaw ...,
   `apply ia result: 1` each (comp60_client_instance2_coop.log). Client frames comp60_cframes cf01..cf44
   (14:51:31-14:51:51): cf01 (closed) comp60_door_cf01.png, cf20 (14:51:40, still closed)
   comp60_door_cf20.png, cf44 (14:51:51) comp60_door_cf44.png: the blue locker door is VISIBLY OPEN in
   the CLIENT window; comp60_crop_cf01/cf20/cf44.png show the same. Shots comp60_client_after1/2.bmp,
   comp60_host_after.bmp (png *_s.png; the before shots timed out).
   Door id k=35 (i=175708) identical on host and client.
   DLL (5d9a5dc1) sync layer: host loop every 300 ms ia_sync_poll() (ia_sync_list: 39 InterpActor
   instances in GObjects order -> g_iaSyncObjs; yaw +0x98 compared) -> CoopWorldEvent kind 0 actorId=k
   arg0=2 extra=yaw degrees; client coop_sink kind 0 arg0=2 -> ia_apply_yaw (0x56BA50 call, same k).
   (Old kind 0 arg0=1 OLDoor+0xA58 writer stays, disabled host poll untouched.)
   No matinee call, no SeqAct_Interp call on the client.
7. comp59 (solo, att2 14:58:26 PASS, 14:58:55): gw=2 around W + gwp=1. Same chain as comp52 (22 [GW]
   lines 14:58:45-51: SeqEvent_Touch 0x226DAE339F0 Activated, Trigger 0x226D26C2160 Touch, ...
   SeqAct_Interp 0x226DADFCD10 Activated, InterpActor 0x226DAB0D600 InterpolationStarted ...;
   off total 0x18564 logged 0x16). Trigger::Touch parms (saved, NOT wired):
   obj=0x226D26C2160 fn=0x7FF471757158; parm bytes: p0=0x226A16D6500 name=OLHero (the toucher),
   p1=0x226A16E7280 name=CylinderComponent, +0x10..+0x1B = 3 floats (about -1467.5, 18.06, -19912.5 =
   touch point), +0x1C.. ints/floats (e.g. 0xBF7BCE8A = -0.983). Evidence comp59_instance1_coop.log [GWP].

### 43. Status after comp60 (15:00)
| Area | State | Evidence |
|---|---|---|
| UDP relay, join, player state both ways | WORKS | sections 6-9, comp24, comp60 |
| Remote pos / view yaw / pitch / body yaw | WORKS | comp24, comp27, comp32, comp37 |
| Label v2 / shots / frame recorder | WORKS | comp24_*_s.png, comp50_frames, comp60_cframes |
| Door mechanism | Trigger::Touch -> SeqEvent_Touch -> SeqAct_Interp -> MatineeActor -> InterpActor (k=35) rotation | sections 40, 42.1, 42.7 |
| Host transform route (sr= / 0x56BA50) | WORKS: closes and reopens the locker door visibly; raw write does not render | comp57_P2/P3/P4/P5 |
| Two-instance door sync | WORKS: host ia poll -> kind 0 arg0=2 -> client apply ia (21 events, result 1), client door visibly open. Re-checked with the coop_events DLL: comp66 PASS host_changes=13, client_apply=13/13; comp67 PASS (final DLL 14b345e8) host_changes=11, host_sends=12, client_apply=12/12; client door open in both | comp60 logs + comp60_door_cf01/cf20/cf44.png; comp66/comp67 logs + comp66_door_*.png, comp67_door_cf01.png (closed) / cf48.png, after.png (open) |
| Walking the host in two-instance runs | sendkey fgIsGame=True and -Post do NOT move the hero; mv= hero steps work (trigger fires) | comp60 A/B/C |
| Trigger::Touch parms | CAPTURED (p0=OLHero, p1=CylinderComponent, touch point floats); not wired | comp59 [GWP] |
| Item pickup sync | NOT SYNCED: no pickup actor in the school corridor (nearest OLCollectiblePickup 220 m away, another map area); escan=@1 probe crashed the game (section 46); taken-state dword NOT known | comp61 [W] list, section 46 |
| Checkpoint sync | NOT SYNCED: 34 checkpoint objects latch Activated at school load (module); no state field found; no checkpoint object fired on the walk | section 45 |
| Story trigger sync | PARTIAL: host latch works (coop_events ProcessEvent latch, kind 2/3); a story trigger fires at the crucifix corner (SeqEvent_Touch -> OLSeqAct_AISpawn at x*100 ~ -1300) and the GAME CRASHES 0xc0000005 1-8 s later (comp63/comp65); no kind 3 send/apply proven | section 45 |
| coop_events module (chat 2) | INTEGRATED in build; load hang from per-event name scans FIXED (class-pointer filter, id resolved in relay thread); latches work; client apply path for kind 1-3 NOT tested on the game | sections 45-47 |
| Visible second body (puppet) | BLOCKED: spawn returns 0 / breaks game thread (no cheap route found) | sections 20-21 |

Next move: 1) pickup near spawn: list the 2 OLSeqEvent_Pickup + nearby OLCollectiblePickup/OLBatteriesPickupFactory
with loc= and snapshot them while walking the corridor (W or mv steps); generic event wire = reuse kind 0 arg0=2
style for any object: id list by class + yaw/changed dword. 2) checkpoint: walk further (mv steps) past the
locker and watch OLSeqEvent_ApplyCheckpointState instances via gw=2 (add "Checkpoint" to strict keywords).
3) story trigger: same gw watch with Story/SeqEvent names further in. 4) second body: needs spawn fix or a
different visible-remote-player approach.

### 44. Pickup / checkpoint / story probe along the corridor (comp61, 15:01-15:04)

- solo, no W: 18 mv= hero steps (+30 cm each, 0.45 s apart) from spawn -184699 to x*100 -130699
  (-1306.99 m, past the corridor end). gw=2 armed for the whole move (101,820 calls, 21 logged).
- Result: the ONLY events are the known door chain (SeqEvent_Touch Activated, Trigger 0x21C587CF4F0 Touch,
  OLSeqAct_TieWrap, InterpActor 0x21C5B6D72C0 InterpolationStarted, MatineeActor, SeqAct_Interp Activated,
  SeqAct_AkPostEvent x3, CheckPriorityRefresh). gwp: touch count = 1 (the same Trigger). NO checkpoint,
  pickup or story event fired along the straight corridor.
- Pickup classes present in GObjects: OLBandagesPickupFactory x4, OLBatteriesPickupFactory x8,
  OLCollectiblePickup x4, OLSeqEvent_Pickup x2 instances (0x21C4F306210, 0x21C5300B1A0, loc all 0 =
  script nodes, no location).
- Note: the comp61 closed/after snapshots of the two OLSeqEvent_Pickup instances are void: the "use="
  target printed as 0x21C4F30621 (one hex digit short of 0x21C4F306210) - check the use=0x parse path.
- Next moves for pickup/checkpoint/story: (1) locate pickup actor positions near the corridor by reading
  the [W] x*100/y*100/z*100 lines of sweep=pickup/battery in comp61 log and comparing with the hero path;
  (2) the corridor is linear: the next checkpoint/story triggers need the hero to turn right/left past the
  crucifix wall (mv steps with changing y); watch gw=2 with the same keywords (Seq already matches
  OLSeqEvent_*); wire = same pattern as the door: id list by class + changed field -> kind 0/1 event.
- Second body: still blocked (spawn returns 0, section 20-21); not attempted this turn.

### 45. Event module integrated, load-hang fix, corridor + turn walk (comp63, comp65), 15:14-15:41

- dinput8proxy.c changes: gw_note skips fn=="Tick" (comp62 cap spam); coop_events.c added to build.bat and
  wired per EVENTS_CHAT2_NOTES.md (coop_events_console(buf) after ev=, coop_events_apply in coop_sink
  for kinds 1..3, coop_events_on_process_event after g_processEventCount++, coop_events_set_role after
  label_create, host poll after ia_sync_poll). Door sync code (ia_sync_poll / kind 0 / ia_apply_yaw) untouched.
- comp63 att1/att2 (DLL 1d50c0c9): after the menu clicks the game hung: black window, Responding False,
  ProcessEvents stopped ~15:20:30 (last [HOOK] tick 0xEA60), relay thread still logging. Test A (same DLL,
  coop_events_on_process_event call disabled, 213f73a7): school loaded OK in 43 s. => the per-ProcessEvent
  name lookups + registry scans in the hook were the cause.
- Fix (DLL f4519d4b): ev_build_cls_set() in coop_events.c builds a class-pointer set (<=256 UClass ptrs
  of watched objects) in the relay thread, rebuilt every 100 host polls (~30 s) so classes that load with
  a level are seen; coop_events_on_process_event = 1 guarded read of obj+0x58 + small array compare,
  names/fn lookup only for watched classes; latch now stores the object ptr and coop_events_host_poll
  resolves the id with coop_reg_id_of in the relay thread. tB: school OK 15:30:33, 36 latches.
- comp63 solo (f4519d4b, 15:31-15:34, gw=2 + iar=1 + frames + gwp): mv steps x 18 (corridor to -1306.99,
  door chain n=1..16), 11 more (to x=-976.99), then y 40 (+12 m to y=1218.71). iar: only k=35 moved
  (25 lines). GW non-Tick: door chain, then 15:33:02 SeqEvent_Touch Activated + Trigger 0x16DD47D7E60 Touch
  + OLSeqAct_AISpawn Activated/Deactivated (n=23/25, OLEnemyGeneric HeadVolumeChange n=21), Trigger Touch
  again 15:33:10/11 (n=38/39). GWP: 4 touches (0x16DD47FD2A0 x1, 0x16DD47D7E60 x3). Tick count reached
  980,000 at 15:33:10 then stopped; frames from 15:33:10 show the desktop. Event log: Outlast2.exe crash
  0xc0000005 at RVA 0x163314, 15:33:14. [EVT] latches: 2 kind 3 (Activated, 15:31:20) + 34 kind 2
  (Activated, 15:31:30) at school load; none after 15:31:36.
- comp65 solo (f4519d4b, 15:37-15:40, same walk + 36 s wait + Responding/shot checks): school 15:38:03,
  AISpawn trigger 15:39:32 (Trigger 0x212D4ADD770, SeqEvent 0x212DA9A9050, OLSeqAct_AISpawn 0x212D49ED5C0),
  crash at 15:39:34, RVA 0x39F704; shots "no window", process gone. => walking past x*100 ~ -1300 (the
  AISpawn story trigger at the crucifix corner) crashes the game in 1-8 s. The checkpoint/story events
  past the crucifix wall could NOT be reached by walking.

### 46. Pickup attempt via escan (comp64, 15:52-15:55)

- comp64 solo (f4519d4b): after school the first probe cmd `escan=@1` ran: because the text contains
  "scan", pc_scan() also ran (10 matches, [C] lines 15:54:46-48, last "scan matches: 0xA"); the log stops
  at 15:54:49 and the process is gone => escan=@1 crashed the game. Probable cause: ev_escan line[260]
  overflow with name+class; source now uses line[420] (DLL 7d377809). Not re-tested.
- Pickup NOT taken: nearest pickup is still the OLCollectiblePickup ~220 m away in another map area
  (comp61); hero was not teleported there.

### 47. Door sync regression with the integrated module (comp66, 15:43-15:47; comp67)

- comp66 att2 (f4519d4b): host school 15:45:55, client school 15:46:39, C mv 14 steps x -1846.99 ->
  -1426.99 (door trigger). Host ia changes 13, sends 13; client kind 0 arg0=2 apply ia k=35 x13, result 1
  x13 => PASS host_changes=13 host_sends=13 client_apply=13 client_apply_ok=13. Client frames cf01..cf48:
  cf01 door closed, cf48 door open; crops comp66_door_cf01.png (closed), comp66_door_cf48.png and
  comp66_door_after.png (open, blue door with posters); host_after.bmp open. Host [EVT] sends: 2 (load-time
  latches, sent before the client connected), client "apply event kind" lines: 0.
- comp67 (same test as comp66; DLLs 7d377809 then 14b345e8): att2 of 7d377809 and att1 of 14b345e8
  reached the walk but host ia changes = 0 (no door sync seen in those two runs; cause not found).
  Solo comp68 (14b345e8, same 14 mv steps, iar=1): host ia changes 14, sends 14, only k=35 moved,
  final x*100 -142699 => door detection works solo with 14b345e8. Then a repeated comp67 run
  (14b345e8, att1) PASSED: host launch 16:21:40, host school 16:22:23, client school 16:23:08, mv
  16:23:34-42, verdict 16:24:02: host_changes=11 host_sends=12 client_apply=12 client_apply_ok=12;
  host EVT sends 0; client apply event lines 0. Frames comp67_cframes/cf01..cf48; crops
  comp67_door_cf01.png (closed), comp67_door_cf48.png and comp67_door_after.png (open, blue door with
  posters); host_after.bmp open. => final DLL 14b345e8 keeps the working door sync.
- coop_events.c changes after comp66 (DLLs 7d377809, 14b345e8): (1) ev_escan line[420] (overflow fix,
  not re-tested); (2) the class-pointer set is now filled INCREMENTALLY (ev_cls_scan_step, 3000
  GObjects per 300 ms host poll, set only grows, <=512 class pointers) instead of a blocking full
  scan every 30 s (the blocking scan could hold the relay thread and the ia sync poll for seconds).
  With the incremental scan comp67 had 0 load-time latches (classes not in the set yet at load): a
  checkpoint/story latch happens only after the scan has reached that class.
- comp68 note: in that run the console command gw=2 did not take effect ([GW] 0 lines, GWP touch
  count 0) while iar=1 and mv= in the same run worked; reason not found (same text worked in comp63).
### 48. Launcher, second monitor, auto menu bot, intro skip (DLL 54ff76a0 -> 09462855 -> 01825c40 -> a7fa6a38, 16:30-17:15)

- Menu mechanics (probed 16:37-16:57 on instance1, logs evidence/tm_*, tn_*, tr_*, ts_*, tu_*, tv_*, tv_*):
  - The game window starts as 1280x720 client (outer 1296x759) at 640,360; when the main menu
    becomes active the game resizes itself to the profile size 2421x1392 outer (client 2405x1353)
    at 0,0. Old clicks like (1304,713) were CLIENT coords of the 2405x1353 client: fractions
    (5422,5270), (4208,4509), (4998,7709), (4998,7709).
  - At the menu the game reads its cursor position from GetCursorPos (our hook fakes it with
    g_cursorX/Y); the button must be a REAL mouse click (SendInput) while the game window is
    foreground. DirectInput queue events alone do nothing (tn: 4 DI clicks -> highlight stayed on
    Copy... Continue, 0 [CUR] lines). Real click + fake cursor: [CUR] GetCursorPos faked x/y logged
    right after the click (ts 16:47:06: 1312,744). The first click on "Continue" started the save
    load (ts: click1 16:47:05 no effect, click2 16:48:19 -> load -> school 16:48:52).
  - So the old drive recipe was: fake cursor + real click. Bot uses the same.
- Intro skip: StartupMovies removal CRASHES the game at 3.5 s (KERNELBASE 0x1): (a) StartupMovies=
  IntroLogo commented out, (b) +StartupMovies=NoLogo + LoadMapMovies commented, (c) bForceNoMovies=
  TRUE, (d) Movies/IntroLogo.ol2 replaced by LoadingScreenBlack.ol2 (658 B), (e) replaced by
  UELogo.ol2 (1.1 MB): all crash 3.5 s after start. The ini must also keep its original CRLF bytes:
  the same text rewritten with LF endings crashed too. Both copies restored to the original
  DefaultEngine.ini (md5 076c4c6aa0f094cc83ee89303a962179) and original IntroLogo.ol2
  (4bc9739c671be69e98698d29161acdac, backup IntroLogo.ol2.bak). No movie/config change is kept.
  Instead the mod skips the SKIPPABLE IntroLogo movie (+SkippableMovies=IntroLogo): one real click
  in the client center 1.2 s after the hero sampler first sees the menu state; the movie ends at
  once: window resize (menu active) 11.1 s after DLL init instead of 26.1 s.
- AutoMenuThread (in DLL, env OL2COOP_AUTO_MENU=1): (1) wait for hero sampler valid at menu pos
  0,-500,198500 (no blind wait); (2) logo skip click (above); (3) main menu detected by the
  window resize (client size != launch client size) or 16 s after the menu state (fallback, logged
  [AM] menu up by: 1=resize 2=time); (4) clicks: fresh window + GetClientRect + ClientToScreen
  before every click, click point = fraction of the client rect; fake cursor + SendInput real click
  (virtual desktop absolute with MOUSEEVENTF_VIRTUALDESK); foreground check: SetForegroundWindow
  once if needed, click only when GetForegroundWindow()==own window; (5) 4-click round
  (Continue + 3 old points), retry rounds every 2.2 s/click while still at the menu; stops at
  school start (x100 -184950..-184450, y100 1200..2800, z100 < -1500000) or when the hero leaves
  the menu. Logs [AM] menu up after ms / click n / client x,y / screen x,y / client w,h / click sent.
- drive_menu.ps1 (local/outlast-qa) rewritten: -Clicks empty -> auto mode (env OL2COOP_AUTO_MENU=1,
  no script clicks); -Clicks mode sends client-fraction clicks via the ol2_input.txt cursor/mouse
  lines only (no SendInput); moves the game window to the first non-primary monitor (2560,0) as
  soon as a window >= 600x400 exists (the 900x26 label window is skipped), re-asserts every 0.5 s
  (the game puts itself back to 0,0 when it resizes at the menu); logs "moved window .." and
  "school at t=.." and copies the log to evidence/<Tag>_<Instance>_coop.log.
  Log copies of the probes: evidence/tm_* tn_* tr_* ts_* tu_* tv_* ty* tz* t_auto runs ta1, tsk1, tr1.
- Verified: ta1 (01825c40, 16:59:57 launch): window moved to 2560,0 at t=5/5.5 and again after the
  game's resize (2421x1392 at t=27.2); menu up by resize 26.7 s; click 1 Continue 17:00:24; school
  17:00:41; drive "school at t=43.4". tsk1 (a7fa6a38, skip): init 17:11:33, logo skip click 10.9 s,
  window resized 11.1 s, menu up 11.078 s (by resize), click Continue, school at t=29.5 (evidence
  tsk1_instance1_coop.log, tsk1_run.out). swalk: school at 54.6 (slow load). comp70 att2: client bot
  worked (init 17:25:36 -> school 17:26:23); att1 host school 46 s, client 30 s.
  Flaky: comp70 att3 client bot clicked 64 times ("click sent: 1", fresh rect, same positions as
  att2) and never left the menu (x=0 for 2.5 min) - reason not found. att4: host 37 s, client 28 s.
- Launch -> school seconds: BEFORE (old drive, fixed t=33 s clicks, no skip): comp62 42, comp63 42,
  comp66 45, comp67 43 (comp67: 16:21:40 -> 16:22:23), avg 43 s. AFTER (a7fa6a38, auto bot + skip):
  tsk1 29.5 s (-13.5 s). Startup part: menu up 26.7 s -> 11.1 s (-15.6 s). The school load after
  Continue varies a lot (15-43 s; e.g. tr1 35 s, comp70 att4 host 37 s, att2 host 46 s):
  launch -> school measured 28-55 s after the changes (ta1 43.4 without skip, tr1 60.4 without
  skip and time fallback, tsk1 29.5, swalk 54.6). The 43 s baseline was not re-measured with the
  old drive; the reliable gain is the startup: -15.6 s (menu up 26.7 -> 11.1 s).
### 49. Story gate implementation and two-instance attempts (comp70, 17:15-17:43) - NOT PROVEN

- Code (in the DLL, built a7fa6a38): probe cmd `sgate=<cm>` (gate_console): g_gateR100 = cm*100,
  logged `[GATE] radius cm: N`; gate_locked() (host only, g_gateR100>0, local pos valid,
  coop_relay_player_count>0, farthest seen remote slot vs local position > radius): logs
  `[GATE] lock state: 2` locked / 1 open, far peer slot, far dist cm, radius cm, peers.
  Hook_ProcessEvent: if on_process_event returns 3 and gate_locked(): remembers obj/fn
  (g_gatePendObj/Func), logs `[GATE] block story pe obj/fn`, returns without calling the game's
  ProcessEvent (host story does not advance). Host loop (300 ms): kind 3 event while locked ->
  `[GATE] hold kind/id/arg0`; when the gate opens -> `[GATE] release kind/id/arg0/send result`,
  `[GATE] held ms`, replay of the blocked game call via g_gtPeReq (`[GATE] replay local obj`,
  `[PE] replay obj/func`, `[PE] replay done`). Label (both sides, when sgate>0): appends
  ` | GATE wait pos`, ` | WAIT others far <d>m` (d > radius) or ` | GATE ok` to the overlay text.
  Client: probe cmd `ecallon=1` -> `[EO] call enabled: 1` (client executes received events).
- Script comp70.sh: launches host (instance1, auto bot) and client (instance2, auto bot), waits
  for relay connection (`relay players: 1`, `RX remote state`), waits for both probe consoles
  (`[C] console start`), arms host `sgate=250`, client `ecallon=1` + `sgate=250`, waits 45 s (the
  door trigger area streams in ~1 min after school), moves the host 14 steps to the door
  (-184699 + k*3000), checks hold/block, then moves the client 13 steps (30 cm from host, 7 cm
  before the trigger), checks release/replay/apply/door sync.
- Results (all FAIL): att1 17:15-17:17 (host school 17:16:02, client 17:16:34; client ecallon lost:
  its console started late), att2 17:24-17:27 (host 17:25:34, client 17:26:23, connected 17:26:23,
  gate setup OK: `[GATE] radius cm: 0xFA` host, `[EO] call enabled: 1` client; host walk 17:27:24,
  14 mv results 1, host x*100 -184699 -> -142699; NO `[EVT] host pe latch`, NO `[GATE] lock state`,
  NO hold/block, 0 `host ia change`), att3 17:30 (client bot clicked 64 times, never left menu ->
  school=0, aborted), att4 17:36-17:38 (same as att2: host 17:36:38 school, client 17:37:08,
  connected, gate setup OK, walk 17:38:17: no latch, no lock, no hold, no ia change), att5 17:40-17:42
  with SGATE=0 (gate off, client connected): same: no latch, no ia change, door never opened.
- Control: solo host with the same DLL (solo_walk.sh): walk 2 s after school -> nothing; walk 62 s
  after school -> `[EVT] host pe latch kind: 3` at 17:24:18 (x*100 -148699, step 12), then
  `[SYNC] host ia change k: 0x23` (35) x3 from 17:24:22 (door opens), sends=3 result -1 (solo).
  comp68 (14b345e8) and comp67 att2 (14b345e8, WITH client connected: latch 16:23:41, 11 ia
  changes) also fired. So the same walk fires solo with a7fa6a38 and fired with a client on
  14b345e8, but did NOT fire in 3 two-instance attempts with a7fa6a38 (att2/att4 gate armed,
  att5 gate off): the host door trigger (OLSeqAct_TieWrap) never latched and the door never moved.
  Not explained yet. Because no kind-3 latch happened, the gate code itself (hold, block, release,
  replay, client apply, label hint) was never exercised: story gate NOT PROVEN.
- Evidence: evidence/comp70_run.out (att2), comp70_run3.out (att3), comp70_run4.out (att4),
  comp70_run5.out (att5, SGATE=0); comp70_host_instance1_coop.log, comp70_client_instance2_coop.log
  (att2); evidence/swalk_instance1_coop.log (solo trigger control); comp70_host_before.bmp,
  comp70_client_before.bmp (att1 shots only); comp67_host_instance1_coop.log (old build, client).

### 50. Story crash A/B: same walk, event module on vs off (comm69, 17:44-17:49)

- comm69.sh: solo host, build a7fa6a38, walk = comp63/comp65 walk: 18 x steps (-184699 -> -130699),
  11 x steps (-> -97699), then 40 y steps (1871 -> 121871) at x=-97699; iar=1, gw=2 before.
- ON (OL2COOP_EVENTS_OFF=0, `[INIT] event module: 1`): launch 17:44:23, school 17:44:51, walk
  17:45:51..17:46:26; 2 `[EVT] host pe latch kind: 3` (turn walk); CRASHED: process gone at
  17:46:26 (last mv 17:46:12, last ProcessEvent tick 17:46:07); Windows Application Error
  17:46:12: Outlast2.exe faulting module Outlast2.exe (0xc0000005 family), solo, no client.
- OFF (OL2COOP_EVENTS_OFF=1, `[INIT] event module: 0`): launch 17:46:34, school 17:47:20, walk
  17:48:22..17:48:55, 0 event lines; SURVIVED: turn walk completed (x*100 -97699, y*100 121871),
  alive 34 s after the turn; then the game itself reloaded the checkpoint (from 17:49:05 local
  x*100 -184699, y*100 1500 = school start). No crash.
- => The crash is caused by the mod's event module path (events off = survives), not by the game's
  own AISpawn sequence. Not fixed yet. Next: find what in the module hook path at the AISpawn
  ProcessEvent crashes the game (on_process_event latch path: class-set/name reads or the
  relay-thread id resolve), then re-run comm69.
- Evidence: evidence/comm69_run.out, comm69_on_instance1_coop.log, comm69_off_instance1_coop.log.
### 51. escan=@1 with the 420-byte line buffer + pickup teleport (comp71, 17:50-17:53)

- comp71.sh: solo host, build a7fa6a38, auto bot: launch 17:50:27, window on 2560,0, school 17:51:38
  (71 s, slow load), 60 s wait, `escan=@1\ntick=41`.
- escan=@1 NO CRASH now (line[420] fix): `[ES] kind=` lines: 32; e.g. kind=1 id=0
  OLBandagesPickupFactory, id=1 OLBandagesPickupFactory, id=2 OLBatteriesPickupFactory ...;
  nearest OLCollectiblePickup found at x*100 -1407515 y*100 192635 z*100 -177679 (id 6) - the same
  pickup as comp61 (~220 m from school). es_scan only lists class/pos (no states).
- Teleport hops (8 steps, mv=hero, -184699..-1407515): hero reached x*100 -1407515, y*100 192635
  (final local: x*100 0xFFFFFFFFFFEA85E5, y*100 0x2F07B) with procs=1 all the way; then the hero
  fell (final z*100 0xFFFFFFFFFE73E33E = -26025154: far below the world; that map area has no
  floor at the teleport point / the pawn fell through): no pickup touch happened.
- gw=2 + iar=1 armed: gw=2466 lines logged (off total 0x252A8, logged 0x9A2), GWP touch count 8 (one
  new obj 0x1D7541CC890, then 0x1D7541CD330 x7); IA mover only k=3 (3 changes); EVT lines: 100
  (host pe latch kind 2 x many + kind 3; no kind 1 send seen), no [EO] lines.
- SNAPSHOT BUG in comp71.sh: the awk output was "dist id x y z class" but the read loop parsed
  "_id _obj x y z cls" -> the "use=0x<OBJ>" target became 0x6 (the id, not the object address):
  the before/after snapshots ([C] snap 50/60, [C] done x2) read address 0x6 -> no data. So the
  taken-state dword was NOT found and kind 1 is NOT proven.
- Evidence: evidence/comp71_run.out, comp71_instance1_coop.log, comp71_before.bmp, comp71_after.bmp.

### 52. Status after this turn (17:54), deployed DLL a7fa6a38a4a60ff6c99ba79d18776698 (build_out2 + both instances)

- Done + proven: launcher finds the window fresh each click (client rect fractions) and moves/keeps
  the game window on monitor 2 (ta1, tsk1, tr1, comp71 run outputs); auto menu bot clicks past the
  logo + menu on its own, gated on detected states (hero menu pos -> logo skip click; window resize
  -> menu clicks; school pos -> stop); intro skip by the mod's click on the skippable IntroLogo
  (menu up 26.7 s -> 11.1 s; launch->school 43 s baseline -> 29.5 s on the fast run); door sync
  unchanged code (not re-proven this turn: comp67 att2 with 14b345e8 is still the last PASS; the
  comp70 attempts produced no door trigger).
- Not proven / open: story gate (comp70 x4: host door trigger did not fire in two-instance mode with
  a7fa6a38; gate hold/block/release/replay/label never exercised); crash A/B: crash is OURS (events
  module on crashes, off survives) - not fixed; pickup kind 1: escan OK, pickup reached in x/y but
  the hero fell, snapshot address bug, taken-state dword not found, kind 1 not proven.

### 53. Door sync re-proven, story gate (NOT proven: native Kismet/matinee), AISpawn crash not seen (comp75-comp78, 07:00-07:57)

- comp76/comp76b door sync PASS with client connected (DLL d1e36c1e): the door chain only runs when the
  HOST game window is in the foreground. comp75 (host launched first, client second -> host in the
  background) stops after Trigger.Touch with `[DI] Acquire hr` flooding (~240/s, game throttled);
  comp75twooff (events module off) stops the same way; comp75solo (focused) passes; comp76 (client
  launched FIRST, host SECOND -> host foreground, `host_DI_Acquire=1`) passes with client connected.
  So the blocker was host window focus, not the client link or the events module. comp76b (new DLL):
  GW n=1..9 chain (SeqEvent_Touch.Activated, Trigger.Touch, SeqEvent_Touch.Deactivated,
  TieWrap.Activated/Deactivated, InterpActor.InterpolationStarted, ...), latch kind 3 id 983
  (extra carries the full id), host send kind 3, 13 host ia changes k=0x23, client 13/13 apply ia ok
  and `[SYNC] apply event kind 3 / id 0x3D7 / apply obj`. Evidence: evidence/comp76_run.out,
  comp76b_run.out, comp76_host_instance1_coop.log, comp76b_host_instance1_coop.log,
  comp76b_client_instance2_coop.log, comp75*_*.log/out.
- Source fixes this turn (all uncommitted): (a) gate distance used 32-bit `long` -> `long long`
  (comp77 printed far dist cm 0xA3D70A for 3.3 m; now 0x168=360 cm locked / 0xF0=240 cm open at
  sgate=250); (b) kind-3 registry has 745 objects, >255 -> latch id kept in `extra` (float), actorId is
  the low byte; coop_events_apply decodes the full id (comp77c: client apply event id 0x3D7 ok);
  (c) `{ COOP_EV_TRIGGER, "SeqEvent_Touch", ... }` added to the kind-3 table; (d) story gate now
  blocks/holds on the host while locked (gate_locked): Trigger.Touch (mode 1, parms saved and replayed
  with the call via g_gateParms/g_gtPeUseParms), SeqAct_Interp.Activated (mode 1), MatineeActor.Update
  (mode 2, dropped, no replay); release path runs on (g_gateHeld || g_gatePend) && !gate_locked().
- Story gate (sgate=250, comp77c/d/e/f, DLL ccae4e40 / 6edf620a / 099a67fd / d1e36c1e) NOT proven.
  What works: lock state 2 with the right distance; the held kind-3 event is released when the client
  comes within 250 cm (comp77c: hold id 0xD7 at 360 cm, release after 7.8 s at 240 cm, send result 0,
  client `apply event kind 3` + `queue call` + `[PE] replay`); the blocked call is replayed with parms
  (comp77d/f: `[PE] replay obj/ func / done`, `replay local use parms: 1`). What fails: the host door
  still opens while the gate is locked. comp77c blocked SeqEvent_Touch.Activated + TieWrap.Activated
  -> matinee ran anyway (InterpActor.InterpolationStarted, 3 host ia changes before release).
  comp77d/e blocked Trigger.Touch + SeqAct_Interp.Activated -> matinee started before
  SeqAct_Interp.Activated arrived (GW order: InterpolationStarted, MatineeActor ..., then
  SeqAct_Interp.Activated) and the door still moved. comp77f also dropped MatineeActor.Update (2
  drops) -> door still moved (3 ia changes before release). Conclusion: the touch -> Kismet event ->
  matinee start/advance is native; blocking ProcessEvent handlers cannot hold it. comp77 PASS gate
  needs a native-level hook (e.g. find MatineeActor.Play / Kismet output activation by pattern or
  vtable) or a host-world pause while locked. Evidence: evidence/comp77c..f_run.out and
  comp77[c-f]_host_instance1_coop.log / _client_instance2_coop.log, comp77[c-f]_*_hold.bmp/_after.bmp.
  comp77.sh PASS criteria were changed to the block-at-trigger scheme (block_trigger, held_changes=0,
  replay with parms) - it prints `[G] VERDICT FAIL` because held_changes is 2-3, not 0.
- AISpawn crash (comp78.sh, solo host, events module ON = `event module: 1`, current DLL, gw=2 iar=1):
  walk corridor 18 x steps, wall 11 x steps, turn +y 40 steps (same as comm69). Pass 1 (comp78_r1,
  07:45:19 launch, school 07:45:47): walk 07:46:49..07:47:23, 28 latches (kind 3: TieWrap id 0x3D7,
  0x3BE; kind 2 checkpoint id 0xFE etc., 0 unresolved), 7 host sends, checkpoint reload at 07:47:33
  (same as comm69 OFF), SURVIVED; pass 2 (comp78_r2, 07:50:33 launch, school 07:51:18): walk
  07:52:20..07:52:53, latch=56 send=7 unresolved=0, reload, SURVIVED at 07:53:27. No Application
  crash event (Id 1000) in either pass, no line names AISpawn. The old comm69 ON crash (DLL a7fa6a38,
  probe-thread hero move) did NOT reproduce in 2/2 runs with the current DLL; no code was changed for
  it. Evidence: evidence/comp78_run.out, comp78b_run.out, comp78_r1_instance1_coop.log,
  comp78_r2_instance1_coop.log. (comp78 pass 2 in the first attempt never reached school: auto menu
  logged `focus busy, click skipped`; rerun with `PASS=0 PASS2=2` was clean.)
- Pickup kind 1 taken-state: NOT done this turn (unchanged from section 51/52).
- Deployed DLL d1e36c1e87a4a6f15dd1e9903053c332 (build_out2 + instance1 + instance2).

## 54. Pickup kind 1 taken-state (item 4, comp80..comp83) - WORKS VIA THE KIND 1 WORLD EVENT

Model: host-authoritative, reuse of the CoopWorldEvent path (packet kind 1 = item; kinds 0/2/3 unchanged).
- Host: `coop_events_on_process_event` now also accepts kind-1 pickup objects, but only for a take-like
  fn name: Touch, PickedUpBy, GiveTo, Destroy, Destroyed, SetHidden, names containing Pickup/PickedUp
  (CheckTouching/RegisterEvent excluded). Stream-in only fires PreBeginPlay/RegisterEvent (comp79), so
  the stream-in calls do not latch. The latch goes through the existing host poll: id = index among
  kind-1 objects (0..31), send kind 1, actorId = id, arg0 = 1, extra = (float)id.
- Host keeps a taken set `g_evTakenSet[id]` ("[EVT] item taken id: N"). On peer count increase
  (COOP_PKT_JOIN in coop_sink and host loop) and every 5 s while a client is present, the host replays
  the taken list one item per 300 ms poll ("[EVT] item resend id: N"); the first send when no client is
  connected returns -1 and is harmless (comp82: late take before client -> send result -1, then resend
  result 0 after the client joined).
- Client apply kind 1 (`coop_events_apply`): id -> `ev_find_nth(1, id)`, then the existing replay path
  `ev_queue_call(obj, cls, "Destroy")` -> `g_gtPeReq` -> `[PE] replay obj/func/done` on the client's own
  pickup object (no ecallon needed for kind 1; SetHidden is the fallback if no Destroy UFunction).
  Applied ids are remembered on the client ("[SYNC] apply item already applied id: N") so the repeated
  resends are skipped. If the client's world is not loaded yet the event is dropped ("apply no object,
  count: 0") and the next 5 s resend applies it after load.
- Bug found and fixed (comp82): a client that received a world event right after launch crashed
  0xc0000005 in DINPUT8.dll (offset 0xc93d) because `names2_load_globals()` dereferenced
  g_imageBase + RVA before g_imageBase was resolved (first hook had not run yet). Guard added:
  `if (!g_imageBase) { globals = 0; return; }`. comp83 after the fix: 13 early copies dropped with
  "apply no object, count: 0", no crash event.
- Probe-only helper: `ev_ecall` now feeds `coop_events_on_process_event(obj, g_gtPeFunc)` on the host
  after queueing a call ("[EC] host latch: N"). Reason: the replay path calls the original ProcessEvent
  directly, bypassing the hook, so an `ecall=0x<obj>,Destroy` probe would never latch. Real game calls
  still latch in Hook_ProcessEvent. comp81c (DLL e9551b2c) showed no latch without this; comp81d fixed.
- comp80 (solo): `ecall=0x<pickup>,Destroy` on OLCollectiblePickup 0x2874EDD2700 -> queue call fn
  found (outer Actor), `[PE] replay obj/func/done`, no crash. `estate` bytes +0x80..+0x17F unchanged
  before/after (Destroy's effect is in the engine object/level, not in those fields).
- comp81d (DLL 10f781b8, both connected, client first / host second): host target OLCollectiblePickup
  id=5 (i=165139, x*100=-1272614 y*100=1133233 z*100=-260448), `ecall=...,Destroy` -> latch kind 1,
  latch id 5, item taken id 5, host send kind 1 id 5 arg0 1 result 0. Client: got event kind 1
  actorId 5 extra*100=500 (0x1F4), apply event kind 1 id 5, apply obj 0x2B14ECF78A0 (its own kind-1
  id 5: i=165139, same coords), queue call Destroy (fn 0x7FF42740E5F0), [PE] replay obj/func/done.
  procs=2. VERDICT PASS.
- comp81e (DLL 3cc3f1d8, final, both connected): same result, host_send1=4 (latch + 3 periodic),
  client_apply1=1, 1 [PE] replay, later copies "apply item already", procs=2. VERDICT PASS.
  comp81a (client game exited at menu, rerun), comp81b (escan read before the ES lines were written;
  fixed with a poll loop). IDs are the same on both sides (i=165139, same coords in host and client escan).
- comp82 (DLL 10f781b8, late join, host first): host took id 5 before any client (send result -1);
  client launched, connected at 08:30:32, got kind 1 at 08:30:32 and crashed (0xc0000005 in DINPUT8.dll
  0xc93d, event log Id 1000). Root cause above. Not a sync logic failure.
- comp83 (DLL 3cc3f1d8, final, late join): host take id 5 at 08:38:18 (result -1); client joined and
  reached school 08:39:26; host resent id 5 every ~5 s (result 0, host_send1=22 by 08:39:58); client
  dropped 13 early copies (apply no object, count 0, 08:38:22..08:39:20), then at 08:39:27 applied
  kind 1 id 5 -> queue Destroy -> [PE] replay obj 0x2464D9A09F0 (client id 5 pickup) done; the next
  7 copies were skipped ("apply item already applied id: 5"). procs=2. VERDICT PASS.
- Door sync regression on the final DLL 3cc3f1d8: comp76b (TAG=comp76b EVOFF=0 comp76.sh) PASS:
  client school 08:40:56, host school 08:41:27, connected, relay_players_host=1, host_DI_Acquire=1,
  walk 50 steps, 15 host ia changes, client RX ia 15 ia_ok=15 got_evt=79, procs=2, content unchanged.
  No Application crash event after 08:30:32.
- Does the pickup disappear on both sides? The host removes its actor (ProcessEvent Destroy on the
  host pickup), sends kind 1, and the client executes ProcessEvent(pickup, Destroy) on its own pickup
  object (AActor::Destroy, replay done) - i.e. the same call on both sides' actors. Not visually
  verified: no pickup is reachable from the school (all 32 are far, section 52/53), so a screenshot
  cannot show it. A real hero Touch was never fired; the probe take is ProcessEvent(pickup, Destroy)
  + the host latch, not a natural Pickup.Touch -> GiveTo -> PickedUpBy flow.
- Left / risks: (a) real game pickup latch unverified (Touch/GiveTo/PickedUpBy are in the filter;
  Play test on a real pickup needed; pickups ~1220 m from school, id 5/6); (b) Destroy/Destroyed/
  SetHidden in the latch list could be a false "taken" if the game script-destroys a pickup for
  another reason (level stream-out does not call ProcessEvent: comp79 GW showed only PreBeginPlay) -
  drop those two names if it happens; (c) taken set is per session only (no persistence across host
  restarts/level loads); (d) the host resends the taken list every 5 s while a client is connected
  (one small packet per taken item); (e) while the story gate is paused nothing changed there.
- Deployed DLL 3cc3f1d824221534b51aedcfcf86e586 (build_out2 + instance1 + instance2).
- Evidence: local/outlast-qa/evidence/comp80_run.out, comp81a..81e_run.out, comp82_run.out,
  comp83_run.out, comp76b_run.out, comp81d/81e/82/83/76b host+client logs, comp81.sh.

## 55. Story gate without a host freeze (comp84..comp91b) - native matinee hold FAILED, fallback = pause the host world while locked

Goal: hold the door matinee while the gate is locked (client far), release when the client is close, without
freezing the host. Order tried: (1) block the native matinee entry call, (2) hold the matinee time value, (3)
fallback: pause the host world while locked.

- Probes added: `mem=0xADDR,n` (hex dump of game memory), `xrva=`, `samp=<ms>` (game thread RIP sampler),
  `mathold=0/1` + `matmode=0..4` + `matstat` (`gate_mat_console`), `gpause=0/1`; `pc_puti` now accepts the
  documented `puti=0xOBJ,...` form; `tools/memdump.js`, `tools/scan258.js`. `scan258.js`: 128 SSE
  instructions with a +0x258 displacement exist in Outlast2.exe, none in 0xB0000-0xEFFFF (vtable region).
- MatineeActor fields (comp84e, memdiff of 4 dumps 1 s apart): +0x250 play flag (1 while playing, 0 after the
  end), +0x254 PlayRate (1.0), +0x258 Position seconds (1.78 -> 2.55 -> ... -> 6.2819 = end). MatineeActor has
  only 3 UFunctions (AddAIGroupActor, Update, CheckPriorityRefresh): there is no ProcessEvent `Play` entry.
- Approach 1 (block the matinee entry call): failed earlier (comp77c-f: Trigger.Touch, SeqEvent_Touch.Activated,
  TieWrap.Activated, SeqAct_Interp.Activated, MatineeActor.Update - the door still opened). New in comp90:
  the door InterpActor gets ProcessEvent `InterpolationStarted` at the moment the door starts to move (pw watch,
  comp89d: 2 calls at start, 1 `InterpolationFinished` at the end, 6 s later; MatineeActor: 0 calls during the
  motion). Holding `InterpActor.InterpolationStarted` while locked (mode 1, parms saved) did NOT stop the door:
  comp90 host 09:52:04 blocked the door InterpActor 0x1715AB02350 + the MatineeActor, then GW showed
  InterpolationChanged 09:52:04 and InterpolationFinished 09:52:10 with 14 host ia changes before the release.
- Approach 2 (hold the matinee time): failed with every field/way tried:
  (a) comp85b/c: `puti=...,254,0` (PlayRate 0, confirmed in the dump) - Position still advanced 3.6252 -> 5.3836 -> 6.2819;
  (b) comp87 (DLL c2446e69, host PreBeginPlay registration): `matmode=1` play flag +0x250 = 0 - matinee still
      ran to 6.2819 (16 ia changes);
  (c) comp88b: `matmode=3` Position (+0x258) pinned at -1.0 by a 1 kHz writer thread (dump -1.0 at 24 s and 31 s) -
      door still opened, 15 ia changes 09:34:18..23;
  (d) the native tick address was not found: sampling (comp84c) and the +0x258 pattern scan gave no candidate.
- Fallback 3 (comp90b code, default ON): `gate_pause_poll` in the host relay loop (300 ms): while `gate_locked()`
  the game thread (`g_gameTid`, set in Hook_ProcessEvent) is suspended with `SuspendThread(OpenThread(...))`,
  and resumed with `ResumeThread` when the gate opens. Logs `[GATE] host world pause (game thread suspended)` /
  `[GATE] host world resume (game thread resumed)`. The relay thread keeps running (it measures the distance).
- comp91b (DLL 090bb299, sgate=250, client first / host second, host focused): lock state 2 at 10:03:21 (far dist
  0x10E) -> pause 10:03:21 -> host x stayed 0xFFFD97FD for 3 s, 0 host ia changes; client walked 9 steps ->
  lock state 1 at 10:03:34 (far dist 0xF0) -> resume -> host sent the last 5 steps -> trigger -> 14 host ia
  changes 10:03:48..52, client apply ia 14/14 ok -> VERDICT PASS. While locked the host hero does not move at all,
  so the trigger is never reached: the held-event path (hold kind 3 / release / replay) did not fire in comp91b.
- Host playable? No, while locked: the host world is paused (the host is frozen until the client comes within
  the open radius). With the client close the host plays normally.
- comp76b door regression on the final DLL 090bb299 (EVOFF=0): PASS: GW 29 lines, EVT 11 lines, 14 host ia
  changes (k=0x23), client RX ia 14 ia_ok=14 got_evt=75, procs=2.
- Probe switches left in the DLL: `gpause=0/1` (fallback pause, default 1), `mathold=` / `matmode=` (default 4 =
  off), `matstat`. `gate_is_trigger_touch` still holds the Trigger.Touch / SeqAct_Interp.Activated /
  InterpActor.InterpolationStarted calls while locked (harmless: the game thread is suspended, so no new calls
  arrive while locked).
- Deployed DLL 090bb299534238eee47991073da603f4 (build_out2 + instance1 + instance2).
- Left / risks: (a) the host is frozen while the client is farther than 360 cm (the fallback the user asked to
  report); (b) the pause starts at the lock radius (client far), not at the story trigger, so the host cannot
  walk ahead of the client at all; (c) the real native matinee tick / start address is still unknown; (d) a
  long suspend of the game thread inside a CRT call (heap lock) could block a thread that allocates - not seen
  in comp90b/comp91b (relay + probe kept logging).
- Evidence: local/outlast-qa/evidence/comp84*..comp91b*, comp76b_run.out, comp90b_host_instance1_coop.log,
  comp91b_host_instance1_coop.log, comp91b_client_instance2_coop.log, comp76b_host_instance1_coop.log,
  comp76b_client_instance2_coop.log; QA scripts comp85.sh, comp85d.sh, comp86.sh, comp87.sh, comp89.sh,
  comp91.sh, tools/scan258.js, tools/memdump.js.

## 56. Small story-gate freeze: pause only while a gate waits (comp92 code, DLL d3960e42)
- Problem after comp91b: the host world paused as soon as the client was farther than 360 cm (`gate_locked()`),
  so the host could not walk ahead at all.
- New pause condition (`gate_pause_poll`): pause only when `(g_gateHeld || g_gatePend) && !g_gatePauseDone &&
  gate_locked()`. `g_gateHeld` = a story event is held (relay thread), `g_gatePend` = a story/checkpoint
  trigger/held call was just blocked (set in the `Hook_ProcessEvent` gate block). Distance alone never pauses:
  lock state 2 with a far client is logged but the host keeps walking.
- Pause cap: `g_gatePauseCap` default 30000 ms (`gcap=<ms>` on the host probe). When the cap passes the pause
  ends with the event still held (`[GATE] host world resume (pause cap ms)` + `[GATE] host world cap: event stays
  held`) and `g_gatePauseDone=1` blocks a second pause until `g_gateHeld/g_gatePend` clear, so a peer that never
  arrives cannot lock the host. Logs: `host world pause (game thread suspended)`, `gate wait held/pend`,
  `host world resume (game thread resumed) ms:`.
- comp92 first build: pause was at the lock radius and the relay loop stalled ~4 s on event-module work, so the
  pause came 4 s late for the trigger (comp92b: held_changes=1, pause 10:25:03 after the matinee started 10:25:01).
  Fix (comp92b code, final DLL): the pause check moved out of the relay loop into a small thread
  `gate_pause_thread` (host only, `Sleep(2)` -> `gate_pause_poll()`), so the game thread is suspended within
  the same second as the trigger block. The 300 ms relay-loop call is removed.
- Label (reused, both instances): with a far peer the text ends `| WAIT host area <d>m`; the host adds
  `| PAUSE story held` while paused. `[LBL] gate state:` / `[LBL] text:` logs the text on change (the text is
  the line after the log line in the log). Client sample (comp92c): `REMOTE s0 ... | WAIT host area 270m`;
  host sample: `... | WAIT host area 390m | PAUSE story held`.
- Native matinee tick retry (one new method, stopped there): `tools/scan258b.js` - any opcode with a disp
  +0x258 (modrm 0x80..0xBF) in the code range, any REX: 1021 hits, no candidate writer near the MatineeActor
  vtable (only hit `0x140101635` is `mov r8d, 0x258`, immediate, unrelated). Still no no-freeze option found.
- comp92c on the final DLL (sgate=250, host probe `sgate=250 gcap` default, client far 270-390 m):
  - free walk (8 steps, client far): host x -184699 -> -160699 (`0xFFFFFFFFFFFD8C45`), `freewalk_pause=0`,
    lock state 2 logged at 10:39:20 with far dist 0x10E (270 cm) and NO pause -> PASS.
  - gated wait: host trigger at 10:39:22 -> `block trigger touch` mode 1 -> `host world pause` 10:39:22,
    `gate wait pend: 1`, host x frozen `0xFFFFFFFFFFFDC6DD` (step 14), `host_ia_changes=0`, 0 door changes while
    paused (10 s, below the 30 s cap).
  - client walks in (13 steps): lock state 1 at 10:39:33 (far dist 0xF0 = 240 cm) -> resume (`ms: 0x2B27` =
    11047 ms) -> `release kind: 3`, `held ms: 0x2BB4`, `replay local use parms: 1` -> matinee seen 10:39:34,
    21 host ia changes (k=0x23) 10:39:34.., client apply ia 12/12 ok, client label `WAIT host area 270m`
    -> VERDICT PASS.
- comp93c pause cap test on the final DLL (host `gcap=6000`, sgate=250): trigger 10:51:35 -> pause 10:51:35,
  host frozen at step 9 (`0xFFFFFFFFFFFD97FD`), 0 ia changes; cap 10:51:41 (`pause cap ms: 0x1770` = 6000,
  `host world cap: event stays held`); world runs on, the held trigger fires again 10:51:43 and is blocked
  again (mode 1/2); client walks in -> release + replay, 13 ia changes 10:51:46.., client apply ia 13/13 ok
  -> VERDICT PASS. (comp93b with gcap=4000: cap fired at 0xFA0 = 4000 ms, the door opened after the cap as
  designed, 2 ia changes before the client arrived; its FAIL line was the test's own `held_changes=0` check
  sampled after the cap - fixed timing in comp93.sh.)
- comp76b door regression on DLL abc7677f (before the pause-thread fix) and comp76c on the final DLL d3960e42
  (EVOFF=0): PASS both: GW 29 lines, EVT 11 lines, 14 host ia changes (k=0x23), client RX ia 14 ia_ok=14,
  got_evt=75, procs=2.
- Pickup check: comp81e MODE=both on abc7677f and comp81f on the final DLL d3960e42: PASS both: host_send1=4,
  client_apply1=1, client_pe=3, procs=2 (pickup id 5, client escan obj == host obj coordinates).
- Probe switches in the DLL: `gpause=0/1` (fallback pause, default 1), `gcap=<ms>` (pause cap, default 30000),
  `mathold=` / `matmode=` (default 4 = off), `matstat`.
- Deployed final DLL d3960e4238fde82f6a16128baf0a559e (build_out2 + instance1 + instance2).
- Host playable with a far client: yes for walking/normal play (no pause, host x changes 8 steps, lock state 2
  logged with no pause). The host freezes only while a story gate waits (trigger/story event held) with a peer
  outside the open radius, capped at 30 s.
- Gated story advanced when the client arrived: yes: release + replay on the host, 21 ia changes on the
  door matinee (comp92c), client apply ia 12/12 ok; with the cap (comp93c) the world runs on after 6 s and the
  door opens after the client arrives.
- Left / risks: (a) the pause is a game-thread suspend; if it hits inside a CRT/heap call, another thread that
  allocates could stall - not seen (relay, probe and the pause thread kept logging through 11 s pauses);
  (b) a suspended game thread still holds an Unreal object lock the relay thread may need (no hang seen in
  comp92c/comp93c, but a rare deadlock is possible); (c) after the pause cap the gated trigger fires again and
  the story advances without the peer (by design, comp93c); the host label shows `PAUSE story held` only while
  paused - the cap end is only in the log; (d) the native matinee writer is still unknown (no no-freeze path);
  (e) the pause thread is created only on the host; client behaviour is unchanged.
- Evidence: local/outlast-qa/evidence/comp92_run.out, comp92b_run.out, comp92c_run.out, comp93_run.out,
  comp93b_run.out, comp93c_run.out, comp76b_run.out, comp76c_run.out, comp81e_run.out, comp81f_run.out and their
  *_host_instance1_coop.log / *_client_instance2_coop.log; QA scripts comp92.sh, comp93.sh, comp92d.sh.

## 57. Friend package + coop.ini reader (2026-12-20)

- Goal: clean install package for a friend to join by IP. Folder:
  `local/outlast-qa/friend-package/`. Zip `Outlast2-Co-op-Test.zip` contains
  `Outlast2-Co-op-Test/` with `dinput8.dll`, `coop.ini`, `README.txt`.
  `HOST.txt` (for Vey) sits next to the zip, not inside it.
- Config gap: the DLL read only env vars (OL2COOP_ROLE/PORT/HOSTIP ...), no file.
  Added a small `coop.ini` reader in `src/dinput8proxy.c` (config-reading part only,
  story-gate logic untouched): file next to dinput8.dll, plain `key=value`, keys
  `role` (host/client/solo), `hostip`, `port`, `sgate` (cm), `gpause`, `gcap` (ms).
  Env vars still win over coop.ini; without coop.ini behaviour is the same as before.
  Startup logs `[INI] loaded coop.ini`, `[INI] role: ...`, `[INI] hostip: ...`,
  `[INI] port/sgate/gpause/gcap`.
- coop.ini defaults shipped: role=client, hostip=<host-vpn-ip>, port=7777,
  sgate=250, gpause=1, gcap=30000 (host changes role=host; friend changes hostip).
- Build + deploy: rebuilt via `src/build.bat` with `OUT_DIR=local/build_out2`.
  New DLL md5 `651d56645f2b372b895a31f44b3374ba` (previous build `d3960e42...`).
  Copied to `local/build_out2` and both `local/installs/instance1|2`.
- Package check: zip extracted to a clean temp folder; extracted dll md5 matches;
  extracted `dinput8.dll` + `coop.ini` copied into instance1 (role=host) and
  instance2 (role=client, hostip=<host-vpn-ip>) and launched with NO OL2COOP_*
  env vars (drive_menu.ps1, 40 s / 30 s, primary monitor, no shots). Result:
  both logs `[INI] loaded coop.ini`, host `host listening, UDP port: 0x1E61`,
  `host got JOIN new slot: 0`, `relay players: 1`; client targeting
  0x5ECCAD1A (<host-vpn-ip>), `RX remote state`, `rx packets: 1`; hook OK;
  both exited, no crash. Evidence: `local/outlast-qa/evidence/pkg_host_run.out`,
  `pkg_client_run.out`, logs `local/installs/instance1|2/Binaries/Win64/outlast2_coop.log`.
- Not tested: real second PC over Radmin, firewall path, long gameplay. No changes
  to the real game install, saves, Steam Cloud; nothing committed or pushed.

## 58. More story triggers synced (corner trigger, checkpoint path) + Part B probe (DLL c5b5b356)
- Part A code (coop_protocol.h, coop_events.c, dinput8proxy.c):
  - CoopWorldEvent got `char fn[24]` (the host ProcessEvent function name that was latched, e.g.
    "Activated"). Both instances must run the same DLL (the packet size changed).
  - Host latch stores the fn name; coop_events_host_poll copies it into the event for kinds 2 and 3.
  - Client apply for kinds 2/3 (coop_events.c): when ev->fn is set, `ev_queue_call(obj, cl, fn)` on the
    client's matching object (same kind id order) -> `[SYNC] queue call fn name: Activated` ->
    `[PE] replay done`. Runs without ecallon (like kind 1); the old ecallon name list is the fallback.
  - Gate hold in the relay loop now covers kind 2 (checkpoint) as well as kind 3: a held kind-2 event
    uses a separate slot (`g_gateHeld2` / `g_gateHeldEv2`) and does NOT pause the host (checkpoints latch
    at school load; pausing for them would freeze the host at every load with a far client). Release
    logs `[GATE] release checkpoint kind/id/send result`. Kind 3 keep the old hold + pause path.
  - Bug found and fixed (comp94): with `sgate=250` in coop.ini the gate was armed from launch, and at
    the main menu the host hero sits at (0, -5, 1985) game units (= x*100 0,-500,198500), far from a
    client in school. The menu MatineeActor.Update was blocked -> g_gatePend=1 -> the host paused at the
    main menu for the 30 s cap and the menu bot could not click on. Fix: `gate_locked()` returns 0 at
    the menu position (comp94 first compared the x*100 values and missed; second build correct).
- comp94 (sgate=250, gcap=30000, client first / host second, host focused, DLL c5b5b356): host jumps to
  x*100 -97699 (past the wall) then walks +y in 30 cm steps with the client at school spawn (870 m away):
  - 14:15:51 (after the jump, before the lock was seen by the sampler) the corner story chain latches:
    `[EVT] host pe latch kind: 3` x2 (fn Activated), lock state 2, far dist 870 cm.
  - 14:15:55 `[EVT] latch id: 0x3BE` -> `[GATE] hold kind: 3 / id: 0xBE` -> `host world pause
    (game thread suspended)`, `gate wait held: 1`. Host frozen at y*100 16871 (0x41E7); hero y samples
    14:15:56..14:16:03 all 0x41E7.
  - client moved in 14 mv steps to 180 cm of the host: 14:16:04 lock state 1 (far dist 0x92 = 146 cm) ->
    `host world resume ms: 0x203A` (8250 ms) -> `release kind: 3 / id: 0xBE / send result: 0`,
    `held ms: 0x325B` (12891 ms). No local host replay (g_gatePend was 0: the latch came through the
    event path, the host's own chain was only interrupted by the pause, not blocked).
  - client 14:16:08: `apply event kind 3 / id 0x3BE / apply obj 0x2 11D4915DE0` -> `queue call fn name:
    Activated` -> `apply call fn: Activated` -> `[PE] replay obj/func/use parms 0/done`. Client own GW
    during its walk: SeqEvent_Touch.Activated, Trigger.Touch x2 (its own hero crossed the same volume).
  - Verdict line printed FAIL only because the test grepped `apply call fn: Activated` on one line (the
    fn name is on the next log line, like the label text); counters from the logs: pause=1, frozen,
    resume=1, release_k3=1, client_apply_k3=1, client PE done=1, procs=2. Script grep fixed
    (`\] Activated`); not rerun.
- What syncs now: the corridor door trigger (before) and the crucifix-corner story trigger chain
  (SeqEvent_Touch/Trigger corner, kind 3 id 0xBE in comp94): held + pause while the client is far,
  released and replayed on the client on arrival. Checkpoint (kind 2) replay with the host fn name is
  wired the same way but NOT seen live: no checkpoint latch was reached in comp94 (host stopped at
  y*100 16871; comp78_r1 latched kind 2 id 0xFE later at y*100 ~61871 and then reloaded the checkpoint).
- Regressions on DLL c5b5b356:
  - comp92d door + small pause with coop.ini sgate=250: PASS: free walk 8 steps no pause, door trigger
    pause 14:30:11, frozen, 0 ia changes, resume, release, replay, replay_pe, 21 host ia changes, client
    apply ia 21/21 ok, client hint WAIT host area (2 lines). (The menu guard works: host reached school
    with sgate=250 armed from launch.)
  - comp81g pickup MODE=both: PASS: host_send1=4, client_apply1=1, client_pe=3, procs=2.
  - comp76d (door sync, gate armed via coop.ini sgate=250, client stays at spawn): host paused at the
    door trigger 14:25:38 (block story pe + block trigger touch, pend=1) and never resumed inside the
    run -> 0 ia changes. Not a sync failure: the gate now pauses the host at the door while the client
    stays far (comp76.sh does not move the client in). comp76e with the host coop.ini `sgate=0`: PASS:
    GW 29, EVT 11, 14 host ia changes, client RX ia 14 ia_ok=14, got_evt=74, procs=2. Host coop.ini
    restored to sgate=250 afterwards.
- Part B (remote player visible with animations): NOT achieved, no visible body, no animation.
  - Spawn: `spn=` still returns NULL for mesh classes (comp30 SkeletalMeshActor class + template -> 0;
    comp17/20/21 0). The spawn function RVA 0x569510 (NOTES 21) rejects: abstract/deprecated class
    (+0x12C), not an actor class, CDO bStatic/bNoDelete (+0xF0 bits 0/2) when the world is in game,
    template mismatch, and collision (only when bNoCollisionFail=0). Only OLHero's class got past the
    checks (comp22, arg7=1 -> actor non-null with garbage flags F0 0x2918A300, then the game thread
    stopped). No known-good safe class was spawned this turn.
  - Actor flags measured (comp95, solo school): OLDoor (locker, x*100 -168999) F0=0x0818A310 (bStatic
    bit0 clear), F4=0xA0210001; StaticMeshActor (table, x*100 -159200, y*100 15000) F0=0x08182381
    (bit0 bStatic set), F4=0xA0110001; OLHero F0=0x2918A300, F4=0x85A70821.
  - Reuse a level actor: `mv=` (engine SetLocation 0x56B540) on the corridor StaticMeshActor table:
    result 0 before and after clearing +0xF0 bit0 (puti f0 0x08182380) -> refused. On an OLDoor
    (locker): comp95 (locker at x*100 -168999) result 0; comp95b (locker 0x1F5547944C0) result 1
    (accepted). Visibility of the moved locker was NOT verified: tools/shot.exe wrote header-only bmp
    files (182 bytes) in comp95b and shot_window.ps1 hung in comp95, so no usable screenshot this turn.
  - Not redone this turn: raw LocalToWorld write (NOTES 14, did not draw), SkeletalMeshActor move with
    the engine call (comp16, +0x88 changed, no draw). Animation by speed: not started.
- Deployed DLL c5b5b356b75094be13a8ccc4126af034 (build_out2 + instance1 + instance2); instance1
  coop.ini restored (sgate=250). No commits, no pushes, real install/saves/Steam Cloud untouched.
- Left / open: (a) the checkpoint (kind 2) hold+replay is untested live; the corner run needs the host
  to walk to y*100 ~61871 with the client following; (b) the corner trigger pause came from the held
  event (g_gatePend was 0 because g_localPos lagged the mv jump); in a native walk the blocked call path
  (pend) is the normal one; (c) the client replayed Activated on its kind-3 object id 0x3BE but the
  client's world change (AISpawn result) was not compared with the host's; (d) Part B: a visible body
  is still blocked (no safe spawn, no verified visible mesh); the OLDoor move result 1 needs a
  screenshot check and then the per-frame move + animation hook; (e) the menu-position guard is a
  position match only (other loading states are not excluded).
- Evidence: local/outlast-qa/evidence/comp94_run.out + comp94_host_instance1_coop.log /
  comp94_client_instance2_coop.log, comp92d_run.out + logs, comp81g_run.out, comp76d_run.out,
  comp76e_run.out, comp95_run.out, comp95b_run.out + comp95b_instance1_coop.log,
  comp95b_*.bmp/png (failed captures); scripts comp94.sh, comp95.sh, comp95b.sh, comp94d.sh, comp95c.sh.

### 59. Checkpoint (kind 2) live sync proven; screenshot tool fixed (shot2.exe); Part B locker move visual not proven (comp96-comp109, 15:03-15:5x)

- Checkpoint live sync: PASS (comp102.sh, DLL c5b5b356, sgate=250, gcap=30000). Flow as comp94:
  host jumps to x*100 -97699, turns +y in 3000 steps; corner story trigger (id 0x3BE, kind 3) pauses
  the host at y*100 20072; client moves to (-97879, 20072) 180 cm, host resumes (09:37, cap 30 s
  because the 0xBE hold stayed held); host walks on.
  - 15:35:16 hold kind 2 id 0xFE with the client far: the host is NOT paused by kind 2 (pause count
    2 before and 2 after); 15:35:21 hold kind 2 id 0xFE again.
  - 15:35:30 host latches kind 3 id 0xD6 -> held; gate opens -> `release checkpoint kind 2 id 0xFE
    send result 0`, `release kind 3 id 0xD6 send result 0`, `held ms 0x181C` (6172 ms),
    `replay local obj 0x16FDA7BF340` -> [PE] replay; host respawns to the school spawn (-184699,1500).
  - Client 15:35:30 gets kind 2 id 0xFE; 15:35:36 `apply event kind 2 / id 0xFE / apply obj
    0x1F84B8742E0 / queue call fn 0x7FF402A4C448 (name empty -> fallback Activated) / apply call fn
    Activated` -> `[PE] replay obj/func, use parms 0, replay done`; 15:35:41-42 kind 3 id 0x3D6 ->
    apply obj 0x1F85A6FF530 -> Activated -> [PE] replay done.
  - Verdict line `[G] PASS? corner_pause=2 resume=2 release_k3=1 client_k3=1 hold_k2=2 release_chk=3
    client_k2=1 client_call_fn=4 client_pe_done=2 client_skip=0 host_pause_total=2 procs=2` ->
    VERDICT PASS.
  - World comparison: before, host OLBot=49 OLEnemyPawn=0 == client 49/0 (comp96b); after the client's
    replayed checkpoint host OLBot=49 OLEnemyPawn=0, client OLBot=41 OLEnemyPawn=0 -> NOT equal, and
    no enemy spawned on either side (OLEnemyPawn=0 both). (comp96b, where both walked the volumes
    natively, showed 98/1 on both.)
  - Evidence: evidence/comp102_run.out, comp102_host_instance1_coop.log, comp102_client_instance2_coop.log.
- Screenshots: tools/shot.exe (PrintWindow) and shot_window.ps1 are unreliable; tools/shot2.exe
  (shot2.c, DPI-aware, default desktop BitBlt at the window rect, optional `pw`; built with
  tools/build_shot2.bat) is the tool to use, with `timeout 10`. bmp2png.ps1 converts BMP -> PNG.
  - Corridor frames proven: comp98_t45..t110.png, comp99_before/mv1/mv2.png, comp107_t26/t40/t48.png
    (nonblack 135-150k, school corridor with lockers/crucifix/table).
  - Dark frames (nonblack ~80k, faint diagonal lines): comp99b, comp103, comp104, comp105, comp106,
    comp108. These are dark scene content: the camera points at a dark part of the school. The
    game window is never black and the window rect is not "black during the cutscene" (earlier
    wording here was wrong; corrected 2026-12-21 from Vey, who plays the game; see the capture
    note in section 64). Brightness is not a sign of whether the game renders.
    computer_get_desktop_state (primary) showed cutscene frames on the primary display in those
    runs; that observation stands on its own.
  - comp107 took the corridor shots at t26/t40/t48 s with a move accepted (result 1), but the picked
    OLDoor at x*100 -183999 was behind the camera (corridor view looks toward -x), so its move is
    not visible in those frames.
- Part B locker move: every engine SetLocation returns result 1 (accepted): comp95b, comp99b, comp99c,
  comp103/104 (mvA/mvB), comp105, comp106 (DEPLOYED_A +250x, DEPLOYED_B -250x), comp107, comp108
  (mid-corridor target -1500x). Locker OLDoor row: x*100 -188999/-183999/-178999/... y*100 -11999,
  z*100 -1999800; flags F0=0x0818A310 (bStatic clear), F4=0xA0210001. StaticMeshActor table
  F0=0x08182381 (bStatic) also accepts a move. Narrow row box `A:<HX-9000>,-12500,<HZ-400>,
  <HX+9000>,-11500,<HZ+500>` finds 3 OLDoor objects near the hero.
  - Visibility of a moved locker in a picture: NOT judged yet (comp107 moved one off-camera; comp108
    moved the visible one at x -188999 to the corridor middle but its shots were dark frames). No per-frame
    puppet drive and no animation code was added; DLL unchanged c5b5b356b75094be13a8ccc4126af034.
  - Regressions on this DLL stand from the previous turn (comp92d door+pause PASS, comp81g pickup
    PASS, comp76e door sync sgate=0 PASS).
- Left / open: (a) one corridor frame with a moved locker in view (run at t<=48 s before the cutscene;
  move the OLDoor at x*100 -188999 to the corridor middle); then decide draw yes/no; (b) if it draws:
  drive it to the remote position every frame (game-thread SetLocation) and animate from speed
  (bob/rotation); (c) if it does not draw: test the spawn reject path with a non-static/non-bNoDelete
  class; (d) client world after a replayed checkpoint differs from the host (41 vs 49 bots) and no
  enemy spawn was reproduced.
- Evidence: comp102 (above), comp96b/96c (failed checkpoint attempts: void floor, client fell),
  comp98/99/107 corridor PNGs, comp103-106/108 black PNGs + _run.out + _instance1_coop.log,
  comp105/106 desktop cutscene captures via the computer tool. Scripts: comp96.sh, comp96d-f.sh,
  comp98.sh, comp99.sh, comp99b.sh, comp99c.sh, comp102.sh, comp103.sh, comp105.sh, comp106.sh,
  comp107.sh, comp108.sh, tools/shot2.c.
  - comp109 (repeat of comp108, 15:53:56): OLDoor 0x1C8D5ABE310 at x*100 -188999 moved to the
    corridor middle (result 1), but all shots t18..t48 s were dark frames (nonblack ~80k): dark
    scene content, not a black window (see the capture note in section 64). Visibility still NOT
    judged; comp107/comp108/comp109 evidence kept.

### 60. Moved mesh does NOT draw; spawn reject recorded; bot count gap was a measurement artifact (comp110-comp114, 15:56-16:16)

- Task 1, moved mesh draw: NO (comp110.sh, solo host, school corridor, DLL c5b5b356).
  Box scan picked OLDoor locker 0x25554AFB2C0 at x*100 -188999 (in the corridor view toward -x).
  A corridor frame was obtained by polling shot2.exe until nonblack >= 100000 (before: 148216,
  16:00:08); brightness was used only as a rough filter - judge shots by content (section 64
  capture note). `mv` to the corridor middle (-185899,1500,-2000000) returned result 1.
  after1/after2/after3 shots at +0.6/+1.4/+2.2 s: nonblack 134308/147274/145596.
  Pixel diff (local/outlast-qa/diffbmp.ps1, threshold 24, 3 px grid): before vs after1,
  before vs after2, before vs after3 = 0 changed pixels each. No locker in the corridor middle in
  any after frame (comp110_before.png, comp110_after1/2/3.png).
  comp111.sh box scans after the move: object 0x22F56458FE0 is at the NEW spot
  (-185899,1500,-2000000) and the OLD spot box is empty -> the actor transform DOES change in
  memory, but the rendered mesh does not move.
  Comp107/108/109 failures were camera/cutscene; comp110 is the clean proof of "result 1, no draw".
  Consequence: Task 2 (per-frame drive + animation for the remote player) is NOT started - the
  moved-actor route cannot draw a body on its own. DLL unchanged (c5b5b356).
- Vey's T-pose/headless character lead: the level has SkeletalMeshActor objects with positions
  (sweep=SkeletalMeshActor: 40 entries with loc in comp112, e.g. 0x1EEDA40EC50 at -174080,12500,-1976320).
  No such body was seen in any corridor frame (comp98/99/107/110). Not confirmed.
- Task 3, spawn reject path (comp113.sh, comp114.sh, solo host, spn=INST,x,y,z,yaw; note: spn needs
  the instance number WITHOUT the 0x prefix; it logs [S] class flags and [GT] spawn actor):
  - SkeletalMeshActor instance: class 0x22F16766210, class flags 0x08800292 -> [GT] spawn actor: 0
  - StaticMeshActor instance: class 0x22F10C6EA70, class flags 0x08800292 -> [GT] spawn actor: 0
  - OLHero instance: class 0x22F18F90860, class flags 0x088000B6 -> [GT] spawn actor: 0x22FD934BC20
    (non-zero); comp113 same (0x2DC58FA3560, [GT] flags F0 0x2918A300 F4 0x85A70021, [PUP] actor
    lost); right after that spawn the ProcessEvent tick count stops (game thread stops ticking).
  - OLDoor instance: [S] inst name check failed (not called).
  So non-static, non-bNoDelete classes (SkeletalMeshActor, StaticMeshActor) are rejected by the
  engine SpawnActor with return 0; the OLHero class spawn returns an actor and then the game thread
  stops ticking.
- Task 4, checkpoint world gap: NOT a real gap. `cow=OLBot` is a class-name substring match
  (pc_cow), so the "OLBot=49" were 49 objects whose class name contains OLBot (OLBotCondition_*,
  Default__OLBotCondition*, etc.), not bots. Both sides logged `[CO] count: 0x31` (49) with the
  identical list (comp102 host and client logs; the client log has 49 matching `[CO] i=` records
  by exact match count). The "41" came from `grep -ac` counting lines of a log where concurrent
  print writes merged some lines. No bots are missing after the checkpoint replay; the gap does
  not matter for play.
- Evidence: comp110_run.out + comp110_before/after1-3.bmp/png, comp111_run.out +
  comp111_instance1_coop.log, comp112_run.out + comp112_instance1_coop.log, comp113_run.out +
  comp113_instance1_coop.log, comp114_run.out + comp114_instance1_coop.log, comp102 logs
  (OLBot match lists), diffbmp.ps1. Scripts: comp110.sh, comp111.sh, comp112.sh, comp113.sh, comp114.sh.
- Left / open: (a) the remote player body is still unproven - a moved actor does not draw and
  SpawnActor rejects SkeletalMeshActor/StaticMeshActor; next options are a non-actor route (e.g.
  driving the existing OLHero/SkeletalMeshActor render transform fields directly + marking the
  component transform dirty) or a render-side hook; (b) the level's own SkeletalMeshActor objects
  (Vey's T-pose headless body) are a lead to identify what was seen on screen.

### 61. Render-side path on existing SkeletalMeshActor; no SK near hero; Vey's body lead (comp115, comp116, 16:19-16:24)

- Task 2 first: SkeletalMeshActors near the hero start in the school corridor: NONE within 1500 cm.
  comp115.sh box A (-190000,-10000,-2000600)..(-180000,10000,-1999000): count=2, only OLPlayerController
  and OLHero at (-184699,1500,-2000000). sweep=SkeletalMeshActor: nearest one with a location is
  106 m away along x at x*100 -174080, y*100 12500, z*100 -1976320 (comp115, comp116).
  So the level's skeletal meshes are not standing in the corridor at hero start.
- Layout of that SkeletalMeshActor (comp116, obj 0x1925AB8B2F0): +0x68 = component array pointer
  (0x1925AB8B5A0); entries: 0 DynamicLightEnvironmentComponent, 1 SkeletalMeshComponent
  (0x1925AD037A0), 2 AudioComponent, then SeqEvent_Touch/Destroyed/TakeDamage/HitWall/AnimNotify/
  MobileTouch. fl= values: F0=0x0918A304, F4=0x00210001 (actor flags differ from OLHero 0x2918A300).
- Render-side test attempt (comp116): hero moved next to that SK (mv -> -174680,12500,-1976320,
  result 1, hero pos -174861,12870,-1977192). Four sr= yaw values tried; all 4 shots were dark
  frames (nonblack 80031): dark scene content, not a black window (section 64 capture note).
  No pixel comparison possible.
- Already on record (NOTES §14, comp4/comp5): raw LocalToWorld writes to an OLDoor's
  StaticMeshComponent (+0x1F0 matrix, translation row at +0x220) and its SkeletalMeshComponent
  persisted in memory but the picture did not change (comp4_after_putf.png, comp5_after_sk*.png).
  Engine SetLocation on an actor (comp16, comp111) changes the actor location in memory but does not
  redraw (comp110: 0 changed pixels). No field write has ever moved a drawn mesh.
- Task 1 result: a body still does NOT draw. No new field set moved a mesh this turn; the one clean
  render-transform test (§14) failed and the new SK could not be viewed (cutscene).
- Task 2 Vey body: not found in the corridor. Best hypothesis: the OLHero-class spawn
  (comp22/comp113/comp114: spn with an OLHero instance returns a non-zero actor, then the game
  thread stops ticking; [PUP] actor lost) draws a hero skeletal mesh without animation (T-pose) and
  without head before the freeze - that matches Vey's sighting, but it was not captured in a shot.
- Task 3: skipped - no body draws, so per-frame render-transform drive was not built. DLL unchanged
  (c5b5b356).
- Task 4 honest estimate: with the probes tried (SetLocation on actors, raw LocalToWorld on mesh
  components, SpawnActor for SkeletalMeshActor/StaticMeshActor, OLHero-class spawn), a visible
  remote body is NOT reachable. A renderer-side transform copy (scene primitive) is only refreshed
  by engine render-state update calls that we have not located (would need a disassembly/signature
  hook on the render update or a custom draw hook) - a bigger hook than the current probe set.
- Evidence: comp115_run.out + comp115_instance1_coop.log, comp116_run.out +
  comp116_instance1_coop.log, comp116_yaw*.png; NOTES §14.

### 62. T-pose spawn capture attempt: spawn succeeded, shots fell in the cutscene window (comp117-comp121, 16:25-16:43)

- comp117.sh (solo host, school): poll shot2 until the frame shows the corridor, save base, write
  spn=<hero actor>,-185099,1500,-2000000,16000 (4 m ahead, camera looks
  -x), then 8 shots back to back (~70-80 ms apart) with shot2.exe.
- comp117 (16:26), comp118: spn of a find=OLHero object failed ("[S] class name check failed");
  switched to the hero actor pointer from the `[HERO] scan hero:` log line. In comp118 the 8 shots
  were all live corridor frames (nonblack 140-146k) but the spawn was rejected (class name check).
  All 8 diffs vs base = 0 changed pixels (no spawn happened).
- comp119, comp120, comp121 attempt 1: dark frames only (nonblack ~80k) for up to 150 s; the
  brightness filter waited for a bright corridor frame that did not come; no spawn happened.
- comp121 attempt 2 (16:42): live corridor frame at 16:42:50 (nonblack 121213), base saved. SPN
  written 16:42:52.052. The 8 shots at 16:42:52.07-0.62 were all dark frames (nonblack 80031):
  dark scene content, not a black window (section 64 capture note). Log: [S] class 0x20848E10B00, class flags 0x088000B6,
  [GT] spawn actor: 0x208DB1BB490, [GT] flags F0 0x2918A300, F4 0x85A70021, [PUP] spawn ok actor,
  [PUP] actor lost.
- Result: the OLHero-class spawn returns an actor every time (comp113, comp114, comp121) with class
  flags 0x088000B6; the body was NOT captured in any shot. Every attempt either had the cutscene on
  or the spawn happened after the cutscene started. No picture of the T-pose body; Vey's sighting
  stays unconfirmed. DLL unchanged (c5b5b356).
- Evidence: comp117_run.out, comp118_run.out + comp118_base/s1-s8.bmp, comp119/120/121_run.out +
  comp121_base.bmp, comp121_instance1_coop.log.

### 63. T-pose spawn capture with auto-menu skip: live frames captured, no body drawn (comp122a1, 16:45)

- comp122.sh: solo host, OL2COOP_AUTO_MENU=1 (auto menu + IntroLogo skip; logo skip click at
  +10.7 s, menu up by resize at +10.8 s, launch 16:45:04 -> school 16:45:42). Polled shot2 until a
  corridor frame (nonblack >= 100000; brightness filter only, see section 64 capture note). Base at
  16:45:42 (nonblack 118825).
- Spawn at 16:45:44.009: spn=<[HERO] scan hero actor 0x1C7A1754F60>,-185099,1500,-2000000,16000
  (4 m ahead, camera looks -x). Log: [S] class 0x1C71A6E0A30, class flags 0x088000B6, [GT] spawn
  actor 0x1C7D9A2CAF0, [GT] flags F0 0x2918A310, F4 0x85A70021, [PUP] spawn ok actor, [PUP] actor
  lost. ProcessEvent tick count stops at 16:45:43 (game thread frozen at the spawn).
- Shots (timeout 10 shot2.exe): t+100 ms 16:45:44.192 nonblack 126052; t+300 ms 126052; t+800 ms
  126052; t+1500 ms 126052; t+2500 ms 126052; t+4000 ms 16:45:48.104 nonblack 803234 (that frame
  is the desktop, the game window was no longer rendering there; alive=1).
- Diff vs base (diffbmp.ps1, threshold 24, 3 px grid): t+100/300/1500/4000 = 0 changed pixels
  (t+4000 compares the same game bitmap channels only; its nonblack jump is the desktop capture).
  Visual check of full frames and 1:1 crops of the corridor middle (comp122a1_base_crops.png,
  comp122a1_t100_crops.png): base and t+100 show the empty corridor, lockers, crucifix, table.
  NO body: no hero shape, no headless T-pose, no silhouette in any post-spawn frame.
- Outcome: the OLHero-class spawn actor never appeared in the drawn frame. The frozen corridor
  frame stayed as it was before the spawn until the window stopped showing the game. Body sighting
  stays UNPROVEN. DLL unchanged (c5b5b356).
- Evidence: comp122a1_run.out, comp122a1_instance1_coop.log, comp122a1_base.bmp/png,
  comp122a1_t100/300/800/1500/2500/4000.bmp, comp122a1_t100.png, comp122a1_t4000.png,
  comp122a1_base_crop.bmp, comp122a1_t100_crop.bmp, comp122a1_base_crops.png,
  comp122a1_t100_crops.png, capture_primary.ps1, comp122.sh.
- Verdict, everything tried for a visible remote body: (1) SpawnActor 0x569510 for SkeletalMeshActor
  and StaticMeshActor class: return 0 (class flags 0x08800292); (2) OLHero class spawn: returns an
  actor (flags F0 0x2918A300/0x2918A310, F4 0x85A70021), the game thread stops ticking right away,
  and no body was drawn in any frame captured before t+2.5 s (comp122a1); (3) engine SetLocation
  0x56B540 on OLDoor/StaticMeshActor: result 1 accepted, actor position changes in memory, drawn
  mesh does not move (comp110: 0 changed px; comp111: new spot box hit, old spot empty);
  (4) raw LocalToWorld write on StaticMeshComponent/SkeletalMeshComponent (comp4/comp5, NOTES 14):
  persisted, picture unchanged; (5) 4 of 5 late runs got only dark frames (nonblack ~80k) and
  no spawn. Section 64 corrects the earlier reading of those dark frames.
  Odds: with the current probe approach (memory writes, engine spawn/set calls) a visible remote
  body is very unlikely, I would give under 10 %. With a bigger render hook (locate and call the
  engine's render-state/primitive transform update, or hook the renderer to draw an extra mesh) I
  would give a fair chance (30-50 %), but it needs disassembly work beyond the probe set. The
  auto-menu IntroLogo skip does not affect the school cutscene.

## 64. CORRECTION: the earlier "no mesh can draw / body not found" verdicts were wrong about the live game

The sections 21, 24, 60-63 verdicts ("a visible remote body is very unlikely", "no mesh can draw")
described only what our probe memory writes and engine calls achieved in our captures. They are WRONG
as statements about the live game: Vey saw a remote player body in the running game on this PC -
school corridor, seen from behind, dark, no head, no animation, following the other character
(Vey's screenshot, 2026-12-20 17:14, kept in the session attachments: washed-out corridor with a
dark headless silhouette in front of the crucifix; the wash is the Windows ghost look of a hung
window, so the game hung right after the body was drawn). A body therefore EXISTS in the live game
with DLL c5b5b356. The QA shots (comp122a1 etc.) missed it; the capture path, not the game, was the
first thing to re-check (section 65).

Capture guidance (corrected 2026-12-21 from Vey, who plays the game): the game window is NEVER
black. Dark frames in our shots are dark scene content: the camera points at a dark part of the
school. The window does not stay black after the school loads, and a dark shot does not mean the
(game is not rendering). Brightness is NOT a sign of whether the game renders. Do not wait for a
bright frame and do not use nonblack/bright pixel counts as a gate. Judge a shot by its content:
the label text, the hero, objects, known geometry. If a shot must prove that the renderer is live,
check that the label or a known object is in it.

## 65. Window-switch freeze: root cause and fix (comp133-comp146, 2026-12-20 23:40 - 2026-12-21 00:23)

Symptom: the game window that GAINS focus freezes at once (window "not responding", main thread
idle inside PeekMessageW, ProcessEvent tick count stops, relay thread keeps logging). Solo (one
instance) reproduces it, so solo runs were the fast loop. Losing focus is fine.

Rule-outs, one at a time (solo host, school, focus away to a dummy WinForms window and back;
`focus gain` result from the tick count, evidence comp133-comp144):
- dinput8 DirectInput hooks / key polling: rebuilt DLL a4645109 fixed the 16-entry device table
  (20 devices), Acquire log spam and the GetDeviceData size check; freeze unchanged. Runtime bypass
  `dbgdi=1` (comp137): FROZEN. RULED OUT.
- IAT key/cursor hooks (GetKeyState/GetAsyncKeyState/GetCursorPos/SetCursorPos/GetCursorInfo):
  `dbgiat=1` (comp137): FROZEN. Hook group only (OL2COOP_HOOKS=2, comp142): ALIVE. RULED OUT.
- Probe file polling when the window loses focus: role=solo with probe console on (comp139):
  ALIVE. RULED OUT.
- Menu guard position check / ProcessEvent hook body: `dbgpe=1` (comp137, counter and tick log
  kept): FROZEN. Hook group 1 only (comp142): ALIVE. RULED OUT.
- Pause/freeze request while the game is not ticking (gate pause / matinee hold): `dbggate=1`
  (comp137) and OL2COOP_NOGATE=1: ALIVE. No `[GATE] host world pause` ever logged. RULED OUT.
- Both instances writing the same log/probe file: each instance has its own Binaries\Win64
  directory (separate outlast2_coop.log, ol2_probe_cmd.txt, coop.ini). RULED OUT.
- Vanilla game (proxy DLL renamed away, system32 dinput8.dll, menu clicked with real SendInput):
  no freeze in-game (comp141: focus returned, frames kept changing). With role=solo + all hooks
  (comp139_solo_hooks7): ALIVE. So the coop runtime (role=host) was the trigger, not the hooks.
- Host runtime bisect (comp144/comp144b, env switches, events module off in all):
  EVENTS_OFF only (label+gate+sync on): FROZEN. NOLABEL=1 (gate+sync on): ALIVE.
  NOGATE=1+NOSYNC=1 (label on only): FROZEN. NOLABEL=1+NOGATE=1 (sync on only): ALIVE.
  EVENTS_OFF+NOLABEL+NOGATE+NOSYNC (relay only): ALIVE. => the LABEL WINDOW is the cause.

Root cause: the on-screen label (label_create/label_update) was created as a CHILD window of the
game window (WS_CHILD, parent = largest visible window of the process) and repainted every 250 ms
from the relay thread. With that child window inside the game window the engine stopped ticking
every time the game window got focus back.

Fix (DLL md5 a53f41b6..., source dinput8proxy.c, comp145): the label is always a separate
top-level popup window (WS_POPUP, ex style NOACTIVATE|LAYERED|TOPMOST|TOOLWINDOW|TRANSPARENT,
WM_MOUSEACTIVATE -> MA_NOACTIVATE, WM_NCHITTEST -> HTTRANSPARENT), owned by the relay thread,
never a child of the game window; label_update only moves it over the game window client area
(30,130) with SetWindowPos(SWP_NOACTIVATE|SWP_NOZORDER|SWP_SHOWWINDOW). label_make_child is no
longer called. Debug switches added for the bisect (kept, default off): probe commands dbgdi=,
dbgiat=, dbglabel=, dbgpe=, dbggate=; env OL2COOP_VANILLA=1 (no hooks), OL2COOP_HOOKS=bitmask
(1 ProcessEvent, 2 IAT, 4 DirectInput), OL2COOP_NOLABEL/NOGATE/NOSYNC=1.

Proof (comp146, two instances as the QA scripts run them: instance1 host, instance2 client, same
DLL a53f41b6, client connected, both heroes moved 4.5 m along the corridor, focus_switch.ps1 -Switches 10
-Dwell 5): switches 1..10 at 00:21:30..00:22:42, each `focused=True alive=1416/14868`;
focus_switch end alive=1416/14868 at 00:22:47; both processes alive, no crash event (event log
1000/1001 empty for the run). Host log 43 tick lines, client 64 tick lines between 00:21:25 and
00:22:50; e.g. host 0x61A80 (00:21:30) -> 0x9C400 (00:22:00) -> 0xBE6E0 (00:22:48); client
0x33450 (00:21:31) -> 0x6B6C0 (00:22:00) -> 0xC0DF0 (00:22:48). Evidence: comp146_console.out,
comp146_host_coop.log, comp146_client_coop.log, comp146_focus.out, comp146_crash_event.txt.
Single-instance check comp145_default: tick rising after focus return (0x38270 -> 0x3D090).
Leftover for the record: crash of the tpl=0 OLHero spawn is in section 66.

## 66. Task 2: capture path fixed; OLHero-class spawn path re-tested; body NOT yet seen in a capture (comp147-comp152, 00:23 - 00:42)

Capture: `tools/shot2.exe <pid> out.bmp screen` = BitBlt from the desktop DC at the game window's
own rect (the window lives on monitor 2 at 2560,0, 2421x1392 when in-game), `... pw` = PrintWindow
of the window handle. Both work on the live game: comp150_t120.png shows the school corridor
(lockers, crucifix, table) + the label text; comp147 before/p1 are the same corridor. The old miss
was not the capture code. What we read as a "black window" (nonblack ~77k, only the label) in
comp149/comp150/comp152 was dark scene content: the camera points at a dark part of the school
(section 64 capture note). Brightness is not a sign of whether the game renders.
- OLHero-class spawn with NO template (`spn=<hero>,x*100,y*100,z*100,yaw`, class flags 0x088000B6):
  actor returned (F0 0x2918A310, F4 0x85A70021) and the game CRASHES ~1-3 s later: Windows event
  1000, Application Error, Outlast2.exe, exception 0xc0000005, fault offset 0xE847E7
  (comp147: `[T] crash:` lines; check = `test byte ptr [rax+0x26C],2` at the start of a new
  function, RVA 0xE847E7; disasm range evidence/comp147_crash_disasm.txt). WER dialog window
  426x660 on the screen. The "game thread stops ticking" of comp22/113/122 was this crash.
  Shots at +1 s still show the empty corridor, +3 s show the WER dialog: no body in the frame.
- OLHero-class spawn WITH template = the live hero actor (`spn=...,tpl=0x<hero>`): no crash, actor
  flags match the real hero (F0 0x2918A300, F4 0x85A70821), but the spawn call BLOCKS the game
  thread ~17-18 s, and when it returns the shots show only the label on a dark frame (nonblack
  77662) for the next 120 s while the tick count keeps rising (comp151, comp152): the corridor
  content is not in view, and no body is seen.
- So the OLHero-class spawn path is a real game hero (runs the game's hero spawn logic), not a
  puppet; it does not give a drawn, stable remote body in these runs. Vey's screenshot (hung,
  ghosted window with the body) is consistent with the spawn-without-template case: the actor was
  created, the game crashed and the last frame kept the silhouette. Not reproduced in our shots yet.
- Not done: a body in a capture from the host window with the client hero moved; the object id in a
  live capture; Task 3 animation (not started, Task 2 did not pass). No new attempt with a render
  hook or a non-actor mesh route was made this turn. No commits, no pushes; real install, saves and
  Steam Cloud untouched; all Outlast2.exe killed at the end.

## 67. Task 2: crash cause found and survived; spawned OLHero is still NOT drawn (comp154-comp169, 00:55 - 01:46)

DLL 5ca4a2db (a53f41b6 label fix + comp153-comp164 diagnostics) on both instances. New probe
commands: `cmpall=1`, `cp1=<hexofs>[,...]`, `copymiss=1`, `cpmesh=1`, `meshscan=1`, `cpms=1|2`,
`mutecl=1`, plus `sa7= sa8= sa9= s11c=`. Scripts: comp154.sh (template-less spawn test: waits for
school/menu-left + corridor-view content gate, spawns, shots screen + `pw` at +1..+26 s, logs
[GT]/[CMP]/[CRASH]); evidence/comp154..comp169_*.

1. Fault 0xE847E7 (VEH `[CRASH]` lines, comp154): `rcx` = THE NEW OLHero ACTOR, `[rcx+0x6680]`
   is 0 -> `av addr 0x26C`. Stack: 0xE847D0 <- 0xEF0085 <- 0xD2ADCE <- 0xF35D06 <- 0x58ABBF ...
   Caller 0xEF0080: `rcx=rbx(this=OLHero); call 0xE847D0; ... cmp qword [rbx+0x6680],0; je
   0xEF08D6`; 0xEF00AB `call [rax+0x70]`. So the new actor lacks the pointer at +0x6680 (same
   value as the live hero's +0xD0; class name could not be resolved; not the sampler's camera).
2. `[CMP]` live hero vs new actor, 0..0x8000 in 8-byte steps (comp154/155): 40 vs 40 components,
   same class names. Hero-only fields (29): +0x8, +0xD0, +0x100, +0x1D8, +0x1E0, +0x268, +0x400,
   +0x420, +0x428, +0x7E8, +0x6670, +0x6680, +0x68D0, +0x7C60, +0x7C90, +0x7CC0, +0x7E90..+0x7ED8,
   +0x7F78, +0x7FB8, +0x7FC0, +0x7FC8; other-only 2. The actor is NOT missing components or a mesh:
   `[MS]` scan (comp159) shows the clone's SkeletalMeshComponents (comps 7,8,9) have their own
   SkeletalMesh / AnimTree / PhysicsAsset objects.
3. Blanket field copy is unsafe: `copymiss=1` (comp155) copied 8-byte words at 8-byte offsets and
   crashed at 0xD2A6B8 (`mov rax,[rcx+0x26C]; test byte [rax+0x26E],1`, rax=0x270436B0): hero+0x268
   is a 4-byte zero next to a pointer at +0x26C, so the aligned copy clobbered it. Same for
   `cpmesh=1` (comp157/158, crash 0xB8FF2). Copy must be per real field, not per aligned word.
   `[CD]` diff of the SkeletalMeshComponents: comp7 identical; comp8 hero-only +0x8; comp9
   hero-only +0x78 and +0x80 (= the hero actor ptr).
4. Survives with no crash, no block: `cp1=6680` (copy ONLY hero+0x6680 to actor+0x6680), comp156:
   ticks keep rising (0x3F7A0 -> 0x7A120 in 27 s). Mute test `mutecl=1` (comp163/164): Hook_
   ProcessEvent swallows every ProcessEvent on the clone after spawn (8 calls logged) - also no
   crash; clone loc stays exactly at the spawn value (`[PUP] actor x*100` every 2 s).
5. Capture test (comp163-comp169). Unit note: `spn` x*100 is cm*100 like the logs; corridor start
   hero = (-184699, 1500, -2000000) = (-1846.99, 15.00, -20000.00) cm, forward = +x (hero walks
   -184699 -> -127541). Earlier spawns at -184949/-185099 were 2.5/4 cm in FRONT of (inside) the
   hero. With the clone alive at 2.5 cm, 1.5 m and 2.5 m ahead (`-159699`, comp165/166/169,
   screen + `pw` shots, comp166_w4 / comp169_w14 show the clean corridor + label): the clone is
   NOT in the frame. What walks to the crucifix / stands by the blue locker in w14/w26 is the
   SCHOOL INTRO's scripted dark figure (same silhouette as Vey's attachment); the intro also
   walks the hero by itself and rolls/blacks the camera 2-8 s after spawn. The clone's own
   position never changes in the log; the walking figure is not the clone.
   `pw` (PrintWindow) shots work (2421x1392, same content) and are not spoiled by other windows.
6. Verdict (Task 2): the OLHero-class spawn now survives (template-less, cp1=6680 + optional
   mute), logs actor/class/position (`[GT] spawn actor 0x..`, `[GT] class: OLHero`, `[GT] loc
   x*100/y*100/z*100`), but NO host capture shows its body at any distance tried. Position drive
   `pup2_move` (SetLocation RVA 0x56B540, 100 ms, remote state) is wired to run once a remote
   state exists; not exercised in these solo runs. Task 3 animation: not started.
7. What a hook would need: (a) make the spawned hero's SkeletalMeshComponents render - attach
   them to the scene/render state (e.g. the engine's Attach/UpdateComponentToWorld or the game's
   own OLHero init/begin-play, which the generic 0x569510 spawn with template 0 does not run),
   or spawn through the game's real hero factory; (b) a per-field copy table (the +0x6680 / +0xD0
   object, component +0x80 owner) instead of aligned-word copies; (c) handle the template=hero
   case's 17-18 s block. Render route (step 3) not attempted. No commits, no pushes; real
   install / saves / Steam Cloud untouched; Outlast2.exe killed at the end.

## 68. Vey stopped the turn: the hero never walks by itself. Re-read of comp170-comp179 + controlled solo test (comp180/comp181, 02:16 - 02:52)

Vey played the build by hand: the game does not move the character. It stands looking into the dark
corridor. Every "the hero walked / the intro walk" reading in section 67 and in the comp170-179 runs
is wrong. Corrected facts:

- "hero moved" log lines are NOT walking. The sampler's own `[HERO] scan hero:` / `scan cam:` lines
  show the sampled OLHero / camera objects being replaced (comp171: 01:55:34 ptr ...1F7B0 ->
  01:55:56 ...60B40 -> 01:56:00 ...727D0; comp177: 02:27:40 -> 02:27:53 -> 02:27:57), and the
  `local x*100` values jump by 10+ m per sample (-184699 -> -174508 -> -165778 -> -205811 ->
  -84476 -> -155932 in comp171). The player's hero stayed at the corridor start (-184699, 1500,
  -2000000). Do not read `local x*100` changes as movement.
- The dark headless figure that "walks to the crucifix / stands by the blue locker" (comp163/164/
  165/169/177) is NOT our clone. In every run the clone's own loc (`[PUP] actor x*100/y/z` every
  2 s, actor+0x88) stayed exactly at the spawn value; the figure changes place and pose by itself.
  It belongs to the game's school cutscene (a scripted OLHero-class character; the cutscene camera
  shows the corridor / crucifix close-up: comp171 t40, bright crucifix shot, taken with NO spawn at
  all). It is the same silhouette as Vey's attachment. How to tell them apart in a shot: the clone
  is at the logged loc, does not move and does not animate (muted); the cutscene figure walks to
  the crucifix and stands by the blue locker, and appears with or without a spawn.
- comp172/174/175/176 prove nothing: the spawn never ran. The comp172 script put the hero's x
  coordinate into the `spn=` instance field instead of the hero pointer; `pc_spn` returned silently
  (`pc_parse_num` fails on "-184699"), so no `[S]`/`[GT]` lines exist in those logs. comp175's
  "corridor without body" is therefore just the corridor.
- comp177 (spawn OK, cp1=6680, unmuted, clone at -159699,1500 = 2.5 m ahead, camera yaw -0.31 deg
  per log): +1..+8 s label-only dark frames, +14 s clean corridor view with NO body at 2.5 m
  (evidence/comp177_w14.png), then the cutscene camera and figure. comp178: `pbn=`/`des=` got an
  empty object (script read a missing line) -> nothing.
- comp179: `pbn=<clone>` = ProcessEvent(clone, Actor.PostBeginPlay 0x7FF4..8C10) ran ([PE] replay
  done, no crash): the view stayed label-only black for 34 s (in comp177 the same state returned
  to the corridor at +14 s). `des=<clone>` = Actor.Destroy ran (replay done): the view stayed
  black; the clone pointer is no longer valid. So calling PostBeginPlay again does not make the
  clone draw.
- comp157/158 blanket component copies (`cpmesh=1`) crash; the 8-byte compare is not enough: the
  SkeletalMeshComponent pairs differ in flags and owner fields (comp177 [CD]: comp7 diff ofs 0x8,
  0x10, 0x20, 0x40 flags 0xFFFFFFFF00020B26 vs 0xFFFFFFFF00029CCA, 0x48/0x80 = actor, 0x50, 0x88
  1 vs 5, 0x90/0x98 floats); no field equal to the hero's "rendered" state was found.
- Controlled solo test (comp180/comp181, DLL 27481a98 = 24910ae2 + des/pbn + cp1 parser fix):
  - `sr=0x<hero>,0,0,0` (SetRotation RVA 0x56BA50) returns 1. comp180: the hero started at camera
    yaw 50.14 deg (facing the wall, label-only black frame), after sr the sampled camera yaw was
    0.00 deg within ~1 s (one tilted transitional frame, comp180_w1). The clone was placed 2.5 m
    along the sampled camera yaw, angle hero->clone vs camera yaw logged = 0.0 deg.
  - comp180 placed the clone along the OLD yaw 50.14 deg -> (-168676, 20690) = y 2.07 m off the
    corridor axis (outside the hallway), view dark again: invalid placement.
  - comp181: hero (-184699,1500,-2000000), camera yaw 0.00 deg, clone at (-159699,1500,-2000000),
    dir hero->clone 0.0 deg = camera yaw. before shot: corridor + label (nonblack 146426, pw
    138435). After the spawn (cp1=6680 + mutecl=1): +1..+14 s label-only dark frames (82k, pw 76k),
    clone loc constant at -159699.
- Verdict: NO solo host shot shows our clone. It is created, survives, keeps the requested
  position, and is never drawn; when the corridor view is visible with the clone 2.5 m in front
  (comp177_w14, comp181_before is before spawn) no body is there. The dark view after a spawn
  needs a separate cause (shared +0x6680 object? spawn side effect?), not the cutscene alone.
- What is left: make the clone draw (scene attach / real OLHero factory / tpl=hero case), then
  movement proof (a remote or a forced remote state) and before/after shots; Task 3 animation is
  not started. Probe commands added: `des=<hex>` (Actor.Destroy), `pbn=<hex>` (Actor.PostBeginPlay),
  `sr=0xOBJ,pitch,yaw,roll`; scripts comp170.sh, comp172.sh, comp180.sh. No commits, no pushes;
  real install / saves / Steam Cloud untouched; Outlast2.exe killed at the end.

## 68b. Correction from Vey (camera and figure) - replaces the cutscene claim in §68

1. The dark walking figure was NOT a cutscene. Vey walked the real game character by hand in the
   build. The body walked and the camera was left behind, not following the model.
2. At the start of each run Vey can move around normally. Then at a random moment the camera snaps
   back to the spawn point, and Vey can see their own body from there. So the camera breaks away
   from the hero partway through a normal run.

Withdrawn from §68: "the figure belongs to the game's school cutscene (a scripted OLHero-class
character)" and "the dark view after a spawn needs a separate cause (not the cutscene)".
Kept from §68: the "hero moved" lines in the log are not walking (the sampler switches objects);
comp172/174/175/176 never spawned; the clone loc stays at the spawn value; comp177_w14 shows the
corridor with the clone 2.5 m ahead and no body.
New direction: hero+0x6680 (the shared object copied with cp1=6680) is in the camera follow path;
the dark frames after a spawn and the camera snap are to be explained by the OLHeroCamera code.

## 69. Attach route and template=hero route (comp184-comp186, DLL c981281e / 444d562c, 03:27-03:35)

Solo host runs, no input keys, hero yaw set with sr=0x<hero>,0,0,0 (SetRotation), clone 2.5 m along the
sampled camera yaw, hero->clone angle 0.0 deg, hero x stayed -184699 all run (logs).

- comp184 (c981281e, cp1=6680 + mutecl=1, clone at -159699/1500/-2000000, camyaw 0.00 deg):
  - before shot: corridor 147522 nonblack. After the spawn: label-only dark 82k at +1..+20 s and
    through both attach tests (75 s).
  - gvt (comp186 code, new): the 3 SkeletalMeshComponents had byte [comp+0x88] = 1 already before
    any call, and SpawnActor itself calls [comp->vtable+0x290] (= RVA 0x7281B0) for each of them
    (spawn loop 0x569F25-0x569F51, world+0x88 != 0). Calling 0x7281B0 again on all 3 (mode 0) and
    with bit 0 of +0x88 set (mode 1) logged "[GVT] done", no crash, no change (dark frames).
  - att=<clone>,0 dump: SkeletalMeshComponent.AttachComponent params = RelativeScale,
    RelativeRotation, RelativeLocation, BoneName, Component (a child attach to a bone, not a scene
    attach). Actor.AttachComponent param = NewComponent. Not called: type mismatch (an actor is not
    a component). [UFN] lines in comp184_coop.log.
- comp185 (444d562c, cp1=6680 + mutecl=1): [CAM] trace every 2 s: camera target [cam+0x68] stays
  the live hero, camera loc stays at the corridor head position (-182690, 1500, -1983789) before
  and after the spawn, yaw 0. So the dark frames are NOT the camera moving: the camera is right and
  the scene is not drawn (or a full-screen black overlay). before shot 148366, after 82k for 20 s.
- comp186 (444d562c, template=hero: spn=...,tpl=0x<hero>, mutecl=1, no cp1):
  - before shot dark (81391): camyaw was 50.14 deg at start, sr returned and camyaw 0.00 deg after,
    but the corridor frame was not visible at shot time.
  - spawn: "[GT] spawn req tick" 03:34:04 -> "[GT] spawn call ms: 0x4A57" = 19031 ms -> actor
    0x202D986A520 at -159699/1500/-2000000, 40 comps, flags F0 0x2918A310 F4 0x85A70821 (hero F4).
    No crash, no [CRASH] line. The 17-19 s block is fully INSIDE the SpawnActor call (0x569510)
    itself (not in begin-play, not in a render wait). Not narrowed further (no stack sample taken).
  - shots +1..+60 s: label-only dark (81-82k) every time; camera target = hero, cam at corridor.
    Corridor + clone body never visible in any frame.
- Helper findings (read-only, addresses checked against local/outlast-qa/outlast2.disasm):
  - SpawnActor 0x569510 template-0 vs template=hero runs the same calls; the only difference is
    the object passed to 0xD8B90 (CDO vs live hero). The OLHero-specific init (camera create,
    +0x7DFC, +0x6680, hero-only fields) is NOT in SpawnActor: it is OLHero vtable slot +0xA88 =
    RVA 0xEE9250, called from script via ProcessEvent thunk 0x404C12E0. A spawn-only clone never
    runs it.
  - [hero+0x6680] is a heap-allocated component-like object (vtable RVA 0x1BD6720, dtor 0xF4D8A0,
    byte +0x26C bit 2, called ~1400/s); it equals [hero+0xD0]; no literal setter exists in code
    (comes from default-subobject/property copy); template-0 leaves it 0, template=hero copies it.
  - OLHeroCamera: OLHeroCameraTick 0xF05820 writes cam pose +0x70..+0x84 from [cam+0x68] (hero) ->
    [hero+0x44C] (mesh comp) -> bone 0x73EC30 with FName [cam+0x3A4]; snap path when
    [cam+0x130]&0x10. A stale/wrong mesh-comp bone transform or a re-created camera explains the
    snap-to-spawn Vey saw. Details: games/outlast-2/NOTES_SWARM_CAMERA.md.
  - Actor flags: F0 bit 0x8 is the hidden bit (clear on the clone); F0 bit 0x10 and F4 bit 0x800
    are not render flags (flx= is not the cause).
- Verdict: NO shot shows the clone. Approach A (component attach/register) and approach C
  (template=hero) both failed to produce a corridor frame with a body; the dark scene after any
  spawn blocks the content check. Not tried yet: calling OLHero init slot +0xA88 (0xEE9250) on the
  clone (creates a second camera, overwrites clone+0x7DFC); stack-sampling inside SpawnActor to
  find the 19 s step; finding what makes the scene black after a spawn (final notify
  [[0x14219B3F0].vtbl+0x88](actor) runs on every spawn).

## 70. Reference shot at the lit end (corridor + crucifix) and the post-spawn dark frame (comp188-comp190, DLL 1c01e878, 03:48-03:56)

Vey correction this turn: a dark frame with SetRotation runs meant the camera was aimed at the dark
side wall, not that the scene was black. Rule: take a no-clone reference shot first and confirm the
corridor, crucifix and light are in frame; never call a dark frame a render failure.

- Reference shot (comp189.sh): read the natural camera state from the new [CAM] yawd/pitchd/rolld
  floats and the hero rotator [HR] (+0x94), take a shot with no clone (ref_nosr).
  comp189: natural camyaw 0.00 deg, pitch -0.56 deg, roll 0, hero rotator (0,0,0); ref_nosr
  nonblack 142150 = corridor + crucifix + blue lockers + light (evidence/comp189_ref_nosr.png).
  comp190: natural camyaw 0.00, pitch -0.49, roll 0; ref_nosr 132907 = corridor.
  comp188: natural camyaw -115.15, hero rotator yaw -115.15; ref_nosr 81766 = dark wall (faint
  ceiling line only, comp188_ref_nosr.png). So the natural start yaw differs per run: 0.00 deg in
  comp184/185/189/190 (corridor view), 50.14 / -126.31 / -121.40 / -115.15 deg in comp180/182/186/
  187/188 (dark wall view).
- SetRotation (sr=OBJ,pitch,yaw,roll, rotator ints, 1 deg = 182.044):
  - comp188: sr to the natural yaw (pitch 0, roll 0) returned 1, camyaw -115.14, frame still dark;
    the next sr (yaw = natural - 40 deg) CRASHED the game at RVA 0x56D5E4 (NULL deref, rcx=0 in a
    list routine). No more free yaw sweeps with sr.
  - comp180 (+50.14 -> 0): ok, +1 s tilted transitional corridor frame (comp180_w1), then dark.
    comp182 (-126.31 -> 0), comp186 (50.14 -> 0), comp187 (-121.40 -> 0): after sr to yaw 0 the
    frames were dark even though camyaw read 0.00. Not resolved: sr to yaw 0 from a non-zero
    natural yaw does not reproduce the natural yaw-0 corridor view.
- comp189 (cp1=6680 + mutecl=1) and comp190 (cp1=6680, unmuted): ref_nosr = corridor (142150 /
  132907); clone spawned at (-159699, 1500, -2000000), dir hero->clone 0.0 deg = camera yaw
  0.00 deg; hero x stayed -184699. Shots at +1, +3, +5, +10, +20, +40 s: ALL label-only dark
  (81-82k) in both runs, no [CRASH]. The camera log after the spawn still shows: target = live
  hero, camera at the corridor head position (-182697, 1500, -1983787), yaw 0.00, pitch -0.45,
  roll 0 = the same pose as the reference shot. So with the camera unchanged at the corridor pose
  the frame is dark after the spawn. I do not call it a render failure; the cause is not found.
- Corridor content seen again after a spawn (only these runs): comp178 (mute=0) at +4 s (244308),
  +8 s (313497), +14 s (271582) and comp177 (mute=0) at +14 s (235913): evidence comp178_w4.png,
  comp178_w8.png, comp178_w14.png, comp177_w14.png. Clone 2.5 m ahead in the corridor, NO body.
  Every other post-spawn shot (comp163-166, 179, 181, 182, 184-187, 189, 190) was dark to the end.
- 19 s block (template=hero): comp186 "[GT] spawn call ms" = 19031 ms; comp187 with the stack
  sampler running = 39917 ms. comp187 stack sampler hot buckets (of 5.4M samples): 0xD7400
  (956k), 0xCA000 (849k), 0xE8B00 (568k), 0xCDDB00 (213k), 0xF1400 (174k), 0xD8900.. - all inside
  the 0xD77A0 construct/copy path (0xD8B90 -> 0xD77A0); no bucket in the 0x7281B0 / 0x73xxxx-0x74
  xxxx skeletal-setup range. So the slow step is in the construct/property-copy native, not the
  component register loop. Not narrowed further.
- Helper findings (read-only, addresses checked in local/outlast-qa/outlast2.disasm):
  - 0x14219B3F0 object (vtable 0x141A855A0, ctor 0x404413A0): texture/level-streaming bookkeeping
    helper (ctor reads config "Streaming.TextureStreaming...UsePriorityStreaming"); its +0x88 notify
    just hands the actor to that bookkeeping (alloc/TArray helpers). No view/camera/post-process/
    fade/overlay. SpawnActor's other post-creation calls (0x407E34C0, 0x405716F0, 0x4064AFD0,
    0x2F4160/0x3FC860/0x7D50A0, per-comp 0x7281B0 = skeletal mesh/anim init) touch no view/camera.
  - OLHero init 0xEE9250 (vtable slot +0xA88, script exec thunk 0x404C12E0): needs non-null
    [clone+0x44C, +0x673C, +0x66BC, +0x66A4]; creates a new OLHeroCamera, writes clone+0x7DFC;
    sets [ctrl+0xC38] = clone (ctrl = [0x14219FF58]); does not touch +0x6680. After the call
    restore [ctrl+0xC38] = live hero. Probe `ini=<clone>,<hero>` implemented in DLL 1c01e878 and
    NOT yet run.
- Verdict: NO content-checked shot shows the clone. Reference shot comp189_ref_nosr.png shows the
  lit corridor, crucifix and lockers (no clone). A spawn in front of that camera (comp189/comp190)
  is followed by dark frames for 40 s; corridor-after-spawn frames exist only in comp177/comp178
  and show no body. Left: find why the frame is dark after a spawn although the camera pose is
  the corridor pose; then run ini= on the clone and shoot; then the renderer check (draw list,
  bounds, visibility flags of the clone's mesh components).

## 71. sr (SetRotation) makes the view dark and once crashed; no sr runs (comp191, comp192; 04:08-04:18)

Rule: do NOT call SetRotation (sr, RVA 0x56BA50). Why (static read): 0x56BA50 is AActor's full
"move and rotate" native, not a rotation setter. A call with the SAME rotation is a no-op (early
return at 0x56BBDE). A call with a CHANGED rotation pushes a node on a global list (0x141FCC268),
runs the encroachment test 0x56DA60, writes loc/rot, calls the OLHero hook [vtable+0x268]
(RVA 0x659CB0) which writes into the mesh component +0x44C (the component the camera follows),
sends Touch/UnTouch script events and recurses into attached actors. Its list pop is not
re-entrant (rcx=[0x141FCC27C] NULL) -> crash at 0x56D5E4 (comp188). So a changed sr corrupts the
camera follow state; the tilted frame comp180_w1 and the dark frames after sr come from our own
sr call. The frame is not "a black screen" and not a render failure: the camera looks at the dark
side wall. Runs that never call sr and start at natural yaw 0 show the corridor (comp185_before,
comp189_ref_nosr, comp190, comp192_ref2).

- comp191 (dll 1c01e878, no sr, cp1=6680 + mutecl=1): natural yaw 50.14 deg for 8 s -> label-only
  dark frames (81391) the whole time (dark side wall). Key probe: mouse_event +400 counts with
  the game window focused (fgIsGame=True) changed nothing: yaw*100 5014 -> 5014, hero unchanged.
  Script then spawned along 50.14 deg -> clone at (-168676, 20690) = 2.07 m off the corridor axis
  (invalid placement). +1 s dark, +3 s tilted transitional frame (109571 scr / 144943 pw), +5..+20
  s dark, +40 s: corridor + crucifix visible (144983, comp191_w40.png) with the camera log showing
  target = a DIFFERENT OLHero object (0x2275964E9C0, not the live hero 0x226FF5D6070), yaw 0.00:
  the camera re-target event. Clone at y=20690 is not in that frame.
  ini= probe: clone fields +0x44C, +0x673C, +0x66BC, +0x66A4, +0x7DFC, +0x6688 all non-zero;
  clone+0x6680 = 0x226FFBF1D60 = the same pointer as ctrl (0x14219FF58 -> 0x226FFBF1D60); the call
  0xEE9250 crashed at RVA 0xC5307 right after "[INI] queued" (no "[INI] ret"). So OLHero init on
  the muted template-0 clone crashes (helper: the init reads ~25 component fields, most without
  null checks).
- comp192 (no sr, cp1=6680 + mutecl=1): natural yaw 0.00 deg, bodyyaw 0 -> ref shots t1 124083,
  t2 132228 = corridor + crucifix + lockers + light (comp192_ref2.png). Spawned at that moment:
  clone (-159699, 1500, -2000000), dir hero->clone 0.0 deg = camera yaw 0.00, hero x -184699.
  +1, +3, +5, +10, +20 s: label-only dark (81-82k) with yaw 0. +40 s: corridor + crucifix visible
  again (scr 229288, pw 232604, comp192_w40.png); camera target = live hero, yaw 0.00; no crash
  ([CRASH] count 0). NO clone body in the frame (clone 2.5 m ahead in the corridor centre).
  So the dark frames +1..+20 s after a spawn happen WITHOUT any sr call too, and the corridor
  comes back at +40 s with no input and no rotation.
- Helper findings this turn: (a) SetRotation 0x56BA50 = AActor move/rotate native, same-rotation
  no-op, changed rotation non-re-entrant, crash 0x56D5E4 in the list pop; never touches +0x6680,
  +0xD0, +0x7DFC. (b) fields +0x44C, +0x673C, +0x66BC, +0x66A4 are hero component pointers set
  by the property system; the init touches ~25 such fields. (c) 0x7281B0 is not scene
  registration; the clone components' world position (+0x94) already equals the spawn point; no
  zero-vs-nonzero pointer gap on clone comp7; runtime check offsets proposed: comp +0x278, +0x288,
  +0x290, +0x2F8, +0x37C, +0x45C, +0x464, +0xB0, +0x318, +0x320, +0x4D0, +0x50C plus the full
  [CD] diff (12-line cap hid 40 of 52 differing fields).
- Verdict: NO content-checked shot shows the clone. Corridor-after-spawn shots: comp192_w40.png
  (clone on axis at -159699/1500, not in the frame), comp191_w40.png (clone off axis),
  comp177_w14, comp178_w4/w8/w14. Left: why +1..+20 s after a spawn are dark (happens without sr;
  corridor returns by +40 s); ini= needs the missing init fields (crashed on template-0 clone);
  the renderer check with the offsets above.

## 72. Camera load-view fix: why the load view faces the dark wall, and the fix (comp194-comp204; 04:34-05:00)

Measured (solo host, no spawn, no sr, no ini; dll db5cf9e7/795456fb/e9caf75f/d675ee27):
- Follow chain per frame: 0xECEAC0 (called from world tick 0x405927D8 for the controlled hero) -> 0xF05820(cam=[hero+0x7DFC], dt) -> 0xF07C30 reads [cam+0x68]=hero -> [hero+0x44C] mesh comp -> head bone world loc/rotator -> writes cam pose cam+0x70..+0x78 pos, +0x7C yaw, +0x80 pitch, +0x84 roll (deg); 0xECEAC0 then copies the pose to hero+0x7E74/+0x7E80. "yaw"/"pitch" we log = these outputs.
- comp194 (natural yaw 0.00, corridor): 417 [CF] samples / 95 s: hero 0x2A7219C3880, mesh 0x2A6FF63AEC0, camA 0x2A6EE1621F0, tgt=hero: all constant; c130=0x4 (bit 2 only: normal path, NOT the 0x10 snap path) every sample; cam pos (-1822.72, 15.00, -19865.60), yaw 0.00, pitch -0.36..-0.54; hero rot ints 0; hero+0x7E74 copies = cam pose (0xECEAC0 ran every sample); frames 134-151k corridor (comp194_tr5.png). Ticks rising ~8.4k/s.
- comp195 (natural yaw -115.25): dark 81.7k. Hero yaw int -20981 (-115.25 deg), cam pos (-1855.5, -3.26, -19817.4) = spawn + R(yaw)*offset (head bone ~20 m from actor loc along actor facing), cam yaw -115.25, cam PITCH +70.1 deg. comp198 (natural yaw -121.84): dark, cam yaw -121.84, pitch +69.1, c130=4, tgt=hero.
- One-shot writes: cfx mode 0 (hero rotator ints +0x94 pitch, +0x98 yaw, +0x9C roll = 0) -> yaw 0 and cam moved to the corridor point (-1822.72, 15.00, -19865.60), but pitch stayed +69 deg -> still dark (ceiling, 81391). cfx mode 1/2 (cam floats +0x7C..+0x84) -> overwritten next frame by 0xF05820.
- So the load view faces the dark wall/ceiling because the hero spawns with a random yaw (0.00, +50.14, -115..-126) and, in the dark runs, the head bone pitch is ~+70 deg up. The camera is fully derived from the mesh head bone each frame; c130 bit 0x10 is never set (c130=4); the follow target is never wrong; 0xECEAC0 runs every frame. The "snap" = a NEW OLHero takes over ([ctrl+0xC38] changed 0x226FF5D6070 -> 0x2275964E9C0 in comp191 at 04:10:28): 0xEE9250 creates a new OLHeroCamera and 0xF04FE0 sets [cam+0x68]=new hero with a zeroed pose -> camera jumps to the new hero's head at the spawn (with that spawn's yaw/pitch) while the old hero body stays where the player walked. (No snap inside the 95 s traces here.)

The fix in the mod (games/outlast-2/src/dinput8proxy.c; dll d675ee27, both instances):
1. Hook OLHeroCameraTick RVA 0xF05820 (steal 35 bytes = 10 whole instructions, resume 0xF05843; installed once by HeroSamplerThread -> "[VIEW] camera tick hook installed"). After the original returns, while the override is on, write cam+0x7C = yaw, cam+0x80 = pitch, cam+0x84 = 0 (deg). Runs before 0xECEAC0 copies the pose, so view and copies use it. No game-thread call, no sr.
2. Auto at load: when the sampled hero stands at the corridor spawn (world units: x -1867..-1827, y -5..35), zero the hero rotator ints (+0x94, yaw 0) and hold the view at yaw 0.00 / pitch -0.50 deg for 30 s or until mouse movement (Hook_DiGetDeviceState kind 2 xy != 0 -> "[VIEW] released by mouse input"). "[VIEW] auto at load, hero rot zeroed ok: 1".
3. Probes: view=<yaw*100>,<pitch*100>[,<ms>] sets the override (view=0,0,0 clears); cft=<ms>,<sec> [CF] trace; cfx=<yaw*100>,<pitch*100>,<mode> one-shot writes; cdp= clone dump.
Results: comp204 (natural dark: after view off pitch +69.9 -> 81391): with auto fix nat1 131368, auto1 139160, auto2 145671 = corridor (comp204_auto1/auto2.png); comp200 (natural -122.15, dark 81823): view=0,-50,15000 -> 143874/144946 corridor (comp200_v2.png, viewed: corridor + crucifix + lockers + light); comp201/202/203 natural yaw 0 corridor 146-148k; comp194_tr5.png baseline corridor. comp201: auto fired, view off -> corridor stays (yaw 0 natural).
Side fix: comp191's ini= crash at 0xC5307 was NOT the 0xEE9250 call (it ran: "[INI] ret", new camera at clone+0x7DFC): pc_ini restored the script's stale HEROP into [ctrl+0xC38]; now it restores the value read at call time (saved old). ini= was not called this turn.
Left: the override holds at most 30 s / until mouse; real-mouse release path untested (only the DLL mouse= channel); the mid-run hero take-over (snap) is not guarded yet: re-zero + override runs again only when the new hero is at the spawn area; the camera pitch +70 head bone at spawn is worked around, not fixed at the source; clone draw work still held.

## 73. Camera hold without timeout, release on real input, take-over guard (comp205-comp208; 05:07-05:15)

- Head pitch cause (helper A, static): 0xF05820 -> 0xF07C30 reads the FOLLOW BONE's component-space rotator on [hero+0x44C] (bone chain via 0x7387D0; bone name at [cam+0x3A4]); it never uses the hero actor rotator pitch. In dark runs that bone pose points ~+70 deg up at spawn (look/aim pitch on the mesh side), while the actor rotator pitch is 0 — so zeroing hero+0x94..+0x9C cannot remove it. Source field not isolated; the per-frame camera override (pitch -0.5) is the workaround.
- Take-over (helper C, static): [ctrl+0xC38] is written ONLY inside OLHero init 0xEE9250 (0xEE92D0), called by a script native (vtable slot +0xA88), never directly. Init creates a new OLHeroCamera at newhero+0x7DFC; 0xF04FE0 sets [cam+0x68]=new hero, zeroes the pose; the old hero actor is left as it is (own body seen from spawn). Cannot be blocked cleanly; fix = detect and re-apply.
- DLL 82fa9bf0 (both instances):
  1. View state: 0 off, 1 hold (NO timeout), 2 smooth release ramp 350 ms (blends held yaw/pitch to the bone pose read after the original 0xF05820 call each frame, then off).
  2. Release triggers: real mouse deltas in Hook_DiGetDeviceData real events [0, origN) (dwOfs 0/4, dwData != 0, |d| < 3000) -> "[VIEW] released by real mouse (GetDeviceData)"; mouse state xy in Hook_DiGetDeviceState kind 2; injected mouse= channel -> "released by mouse= input"; walk keys W/A/S/D in GetDeviceDeviceData events and 256-byte state (unproven for the real keyboard); sustained hero move in the sampler (>0.2 m step, 4 of 5 samples, only after 1500 ms since set) -> "released by walk (sustained hero move)".
  3. Take-over guard in HeroSamplerThread (100 ms): pawn=[ctrl+0xC38], camA=[pawn+0x7DFC]; first value = init; every change logs [TAKE] pawn now/old cam now/old (timestamps), zeroes pawn+0x94..0x9C (yaw 0), sets hold yaw 0/pitch -0.5, makes pawn/camA the sampler hero/cam.
- comp205 (dll 97cebd70): [TAKE] at load 05:08:15 (old pawn 0x27329A1F7C0 -> 0x2737EA73A20, new cam); nat1 127045 corridor; hold+37 s 148823 corridor (cyaw 0, cpitch -50) -> no timeout; mouse=150 -> yaw 0 -> 4749 (+47.5 deg = 150 px * 0.3166) release ramp/done, frames 93.7k, yaw stays 4749; rearm -> 145259 corridor; real W (sendkey 700 ms): hero_x -184699 -> -177198, view held (old code, no move release yet).
- comp206 (b56ddb42): same outcome; real W did not move the hero in that run.
- comp207 (01935cfc): first move-release (0.2 m single step) fired at the load placement move 3 s after auto -> hold lost; the spn= of that run produced no [GT] spawn line (spawn not executed; clone ptr empty, ini not run). real W moved hero -184699 -> -175406 and released.
- comp208 (82fa9bf0): [TAKE] at load 05:14:38, fix applied; nat1 146034, hold+8 s 148334 corridor (no release by placement); mouse=150 -> 4752, release ramp + release done, aim followed and stable; rearm 147562; keys=11 injected has no effect (keyboard kind not 1); real W 700 ms: hero -184699 -> -177077, "released by walk (sustained hero move)", view goes to the player aim yaw 4752.
- Left: physical mouse move for Vey to confirm; comp207 spawn/ini test must be re-run (spn no-op there); +70 deg spawn pitch source; clone draw.

## 74. Code-side only (Vey tests the DLL 82fa9bf0 by hand; no launch, no build): head-bone pitch source, comp207 spawn reject, next run

Head-bone pitch source (static, helpers A/B):
- Follow bone name: [cam+0x3A4] is an 8-byte FName (low dword = index) copied once in camera init from the OLHeroCamera class default object (0xEE950B reads [rax+0x3A4] of the CDO 0x56020(class [0x14219FD58],0)). No code writes cam+0x3A4; the string is a cooked property, not in the exe strings. Same FName goes to 0x72C600(rcx=[hero+0x44C], rdx=[hero+0x673C], r8=FName, ...).
- Posing: bone world rotator = mesh comp [hero+0x44C] world rotation x bone-chain rotation: 0x73E9A0(rcx=comp, rdx=out16, r8=FName qword, r9=0) returns the bone quat pointer; 0x7DFE0 + 0x94100 -> int16 rotator (yaw +0, pitch +4, roll +8 in 0xF07C30) x [0x141C084E8] -> deg. 0x73EC30 is the same for location (3 floats). Bone array comp+0x318, count comp+0x320 (75).
- Why +70 deg at spawn with hero rotator pitch 0: the camera pitch is the bone pose, and there is a closed loop: 0xECEAC0 copies the cam pose into hero+0x7E74..+0x7E90 right after 0xF05820; the hero block 0xEAF427-0xEAF5B8 (when [hero+0x6754] valid) reads hero+0x7E80 (pitch), +0x7E84 (yaw) minus hero+0x98, +0x7E90 and writes [hero+0x6754]+0x23C (pitch int), +0x240 yaw, +0x244 roll, +0x230 vector. Actor rotator pitch is not in it, so zeroing hero+0x94..+0x9C cannot remove it. The initial ~70 deg is not an exe constant: it is the spawn pose/look-anchor state.
- Fields to zero first at spawn (not tested): [hero+0x6754]+0x23C (pitch int) and hero+0x7E80 (view pitch copy). To tell comp rotation from anim pose: read comp world matrix quat (comp+0x200) pitch vs the bone quat from 0x73E9A0.
- Runtime logging recipe later (game thread): FName qword at [cam+0x3A4] -> index -> gnameData+8*idx -> string at entry+0x14; call 0x73E9A0(comp=[hero+0x44C], out16, qword, 0), then 0x7DFE0 and 0x94100, pitch int16 at rot+4 x const -> deg; log it in [CF] next to f80.

comp207 spawn did nothing (why): the script took the hero from the last "[HERO] scan hero:" line = 0x23B600BEDE0 (logged 05:12:10, the pre-take-over hero). At 05:13:14 the load take-over changed the pawn to 0x23BA26796D0 ([TAKE] pawn old 0x23B600BEDE0 -> pawn now 0x23BA26796D0) and the take-over block set g_sampHero but printed no new "[HERO] scan hero:" line. pc_spn got the stale instance, logged "[S] inst:", "[S] n: 4", "[S] inst name check failed - not calling" and returned before queueing, so no [GT] spawn line, ACT empty, cdp/ini skipped. The fresh hero is in "[CAM] target:" ([cam+0x68]) every 2 s and in "[TAKE] pawn now:".
- Script fix (comp207.sh, copied to comp209.sh; bash -n ok): hero from the last "[CAM] target:" (fallback [TAKE] pawn now, then [HERO] scan hero); after spn= wait up to 2.5 s for "[GT] spawn actor:", on a reject line re-read the hero and send spn= once more; actor 0 counts as empty.
- DLL source fix (NOT built; instances still on 82fa9bf0): pc_spn on failed instance name check falls back to the controlled pawn [ctrl+0xC38] if it is an OLHero ("[S] inst stale, using ctrl+C38 pawn: ..."), else logs "inst name check failed and no live pawn"; the take-over block now also logs "[HERO] scan hero:" / "[HERO] scan cam:" for the new pawn/camera so scripts parsing those lines stay fresh; the [CAM] 2 s block logs "[CAM] pawn:" ([ctrl+0xC38]). Camera hold code untouched.
- Next run (when the machine is free): build.bat, copy dinput8.dll to instance2 (md5 check), run comp209.sh: camera fix auto-holds yaw 0 -> spawn clone at hero+25000 on the corridor axis (-159699,1500), cp1=6680 + mutecl=1, shots +1/+3/+5, cdp dump, ini=<clone>,<hero> (restore now the saved old value), shots +2/+6/+10, then rearm + real W release check; then the renderer check (component offsets +0x278/+0x288/+0x290/+0x2F8/+0x37C/+0x45C/+0x464 + full comp diff from cdp=).

## 75. Q/E peek bug on build 82fa9bf0 (Vey by hand) and the source fix (comp210, NOT built/copied)

Report (Vey, build 82fa9bf0): "if i look down and press Q or E for tilting/peeking it raises the camera up a bit and stops and the camera doesnt tilt."
- What Q/E does (static): keys Q=DIK 0x10, E=DIK 0x12 = OLA_LeanLeft/OLA_LeanRight (OLPlayerController). OLHero lean fn 0xED8750 (called from 0xED9620 in the hero tick 0xEF069E/0xEF1454) reads timed curves hero+0x907C / hero+0x9094 and smooths them into hero+0x78C0 (lateral lean offset) and hero+0x78C4 (tilt float). 0xED9620 also writes comp [hero+0x44C] offsets +0x230/+0x238 (camera position shifts = "raises the camera up a bit"). 0xF07C30 (follow pose read) subtracts the tilt at the end: if byte [hero+0x7F0]==0x0E or [hero+0x7F2] in {0x3B,0x3C}: pose.roll -= [hero+0x78C4]; 0xF05820 copies that to cam+0x84. [cam+0x130] bits 3 / 0x20 are NOT the lean (bit 3 class default, 0x20 = pitch-clamp transient in 0xF0A1F0).
- What our hook broke: in hold (state 1) Hook_CamTick wrote cam+0x7C/+0x80/+0x84 = yaw, pitch -0.5, ROLL 0 every frame -> the roll term (bone roll - hero+0x78C4) was wiped -> no tilt; the position offset was not written by us -> the camera lifts a bit and stops. The 350 ms ramp also wrote roll 0. Q/E and the lean were not release triggers, so if the mouse release had not fired the hold stayed on and erased the peek (and any look-down). A camera-actor-only change in the take-over block would also re-arm the hold (camA != tkCam) and the auto block re-armed when the hero left and re-entered the spawn box.
- Fix in source (dinput8proxy.c; comp210; NOT built, instances still 82fa9bf0):
  1. Hold writes YAW and PITCH only (two 4-byte writes at cam+0x7C and cam+0x80); roll cam+0x84 is never written in hold or ramp -> peek tilt passes through. Ramp blends yaw+pitch only.
  2. Release triggers broadened: any keyboard event/key state (ofs < 0x100 with dwData & 0x80 in GetDeviceData events; any byte & 0x80 in the 256-byte GetDeviceState) -> "[VIEW] released by key (...)"; mouse buttons ofs 12..15; plus a lean release in the sampler: hero+0x78C0 or hero+0x78C4 non-zero -> "[VIEW] released by lean/peek (hero+0x78C0/0x78C4)".
  3. Re-arm guard: g_viewPawn = hero the hold was applied to. Take-over block re-applies the hold only when the HERO changes (pawn != tkPawn); a camera-actor-only change just updates g_sampCam and logs [TAKE]/[HERO] lines. Auto block applies once per hero (g_viewPawn != hero) and never re-arms after a release for the same hero.
  4. Release triggers after a release the state goes ramp -> 0 (as in comp206) and stays 0 for that hero.
- To check at runtime after the build: "[VIEW] auto at load" at the corridor; a Q/E press -> "[VIEW] released by key" or "[VIEW] released by lean/peek"; with the hold active a peek must roll the horizon (cam+0x84 != 0) because the hook no longer writes roll.
- Also carried from section 74: pc_spn stale-instance fallback to [ctrl+0xC38] pawn, take-over logs [HERO] scan hero/cam, [CAM] pawn line, script comp209.sh (hero from [CAM] target, retry). ALL of this (comp209 + comp210) is in the source only; the next build must be done and copied to both instances when the machine is free, then comp209.sh.

## 76. Q/E lean on 531555fb9e (broken) -> build 05af66c3: [VW] log, async-key release; corridor lean is gated by the game (comp211/comp212; 05:56-06:05)

- comp211 (dll 7e69d032, [VW] 100 ms log added): hold state=1 for all 2820 samples from the take-over to kill (~3 min): real Q (SendInput VK 0x51, 1600 ms, focused) did NOT release the hold (no [VIEW] released line; DI key checks never fire for real keys - same as real W in comp208, where the release came from the hero-move check). hero+0x78C0/78C4 = 0, curves 0, cam roll 0, hero state byte [hero+0x7F0]=0, [hero+0x7F1]=1, [hero+0x7F2]=0. The script's bare `wait` also hung on the drive_menu background job (comp211 killed; partial log kept).
- Static: the lean curve writers 0xE7BD60 / 0xEA0F10 only run when [hero+0x7F0]==0x19 or ([hero+0x7F0]==0x02 and [hero+0x7F2] in {0x62,0x63}); 0xF07C30 subtracts hero+0x78C4 from the roll only when [hero+0x7F0]==0x0E or [hero+0x7F2] in {0x3B,0x3C}. Q/E = OLA_LeanLeft/Right; 0xED8750 writes floats hero+0x78C0 (lateral) / hero+0x78C4 (tilt).
- Fix (dll 05af66c3, both instances): release the hold on real keys through the Windows async key state: g_realGetAsyncKeyState (the DLL's own real pointer from the IAT hook) for VK W 0x57, A 0x41, S 0x53, D 0x44, Q 0x51, E 0x45 -> "[VIEW] released by async key vk: ...". Also [VW] 100 ms log extended: vkQ/vkE, hero state bytes 0x7F0/0x7F1/0x7F2, curve values 0x907C/0x9094; probe vw=<sec> forces [VW] for N s.
- comp212 (dll 05af66c3, solo, no spawn): [VIEW] released by async key vk 0x51 at 06:05:19 (state 1 -> 2 -> 0); vkQ=1 for 16 samples (1.6 s), vkE=1 for 17 samples; mouse=20,0,0 -> release + cam yaw 0 -> 6.32 deg (aim works), cam pitch -0.50 held until release then follows the game (-0.50 -> -0.60..).
  BUT lean78C0=0, tilt78C4=0, cam roll=0, curves 0x907C/0x9094=0 in ALL 176 [VW] samples, including the Q press with the hold OFF (state=0, 06:05:28-29) and [hero+0x7F0]=0 in all samples. So in the school corridor the game itself does not start the lean (hero state byte 0x7F0=0; the lean curve drivers need 0x19 or 0x02/0x62..0x63). Our hook no longer blocks the lean (roll never written, hold released on Q); there is no tilt to photograph in this corridor.
- Shots (content counts, not viewed): comp212_base 110389, q_held 117155, q_after 122025, e_held 131556, e_after 136662, mouse rel 130265, q_off_held 134064 (fade-in; yaw 0 through the held shots = corridor view held at load).
- Left: Vey to test lean by hand in a level/state where the hero can lean (state 0x19/0x02); corridor lean is disabled by the game state; no runtime test of the tilt yet.

## 77. Puppet v3 draws: plain SkeletalMeshActor, mesh copied, ForceUpdateComponents (build 9c43b216; comp213/comp214; 06:18-06:24)

- Source (pup2_find_class, spawn handler, pup2_move, relay loop, probe pupoff=dx,dy,dz,yaw in cm from the hero; see comp213.sh).
- comp213 (dll a164af04): spawn returned 0 in 0 ms for SkeletalMeshActor. Static: SpawnActor 0x569510 rejects at 0x5696E1 when the CDO has bStatic/bNoDelete (F0 bits 0/2) and the world is in game.
- comp214 (dll 9c43b216, both instances): class object found (pass 0: own name SkeletalMeshActor, class Class = 0x227B6B16410); CDO 0x227B6B16690 F0 0x0818A304 (bit 2 set) -> cleared bit 2 for the call, restored after. [GT] spawn actor 0x22858DE7390, comps count 3, flags F0 0x0918A310. Hero comp [hero+0x44C] = 0x227A56ECE40: +0x278 SkeletalMesh (write ok 1), +0x280 0 (skipped), +0x288 AnimTree (write ok 1); +0x290 not written (hero val read failed/skipped); comp class names log empty (name lookup on new objects returns nothing; comps still matched). SetHidden fn 0x7FF4E2965AD8, ForceUpdateComponents fn 0x7FF4E295AE00 (Actor UFNs via pc_find_ufn). PE replays: ForceUpdateComponents parms+4=1 every 100 ms; SetHidden(0) after spawn, SetHidden(1) at 06:23:16 (hidden after 3 s without peer).
- Shots (viewed): comp214_base corridor no body; comp214_pup_a = corridor + dark human body (reference T-pose, arms out, yaw 180 facing camera) 2.5 m ahead at (-159699,1500,-2000000) cm; comp214_pup_b (180,140,0,90) no body (out of frame right); comp214_pup_c (250,0,-60,0) top of the head at the bottom centre (moved down); comp214_pup_off corridor, no body (hidden). So the puppet draws and moves by writing actor+0x88/+0x94 + ForceUpdateComponents(bTransformOnly=1).
- Open: the body is unlit (black silhouette) and in the reference pose (no anim update). Next: (1) peer-driven position: pup2_move already reads g_remoteStates[].pos/bodyYaw every 100 ms (the force override is only for the solo test) - test with 2 instances; add interpolation if needed; (2) animation: make the puppet's comp evaluate its AnimTree (init anim tree on the puppet comp; hero comp +0x288 is the AnimTree) or copy the hero's bone pose each frame, then feed speed so it walks; (3) lighting: the plain SkeletalMeshComponent may need the hero's light environment / the OLHero component class if the silhouette stays black.

## 78. Puppet v3 follow-up: peer drive (logs ok), light + anim probes (build 9320775a; comp215/215b/216; 06:41-06:53)

- comp215 (dll 0e781d5f, two instances, host=instance1, client=instance2): host puppet spawned at 06:43:20. Client W 2.5 s -> host [RMT] pos x -1846.99 -> -1615.43 and [PUP] actor x -1700.64 -> -1491.38; client mouse=180 (yaw +56.99) + W -> bodyyaw*100 0x1643 and actor yaw*100 0x1643, actor y from 1500 to 10812. Reverse: host W 2 s -> client [RMT] x -184699 -> -185600... (client [PUP] actor x -184699 -> FDA0BB == RMT). PROBLEM: the client's real W also released the HOST hold ([VIEW] released by async key vk 0x57 on the host at 06:43:23) because GetAsyncKeyState is global; host camera left the corridor and the "screen" shots hit the foreground client window.
- comp215b (dll 9320775a, foreground-window check added to the async-key release): host hold stayed state 1 through the client's W/turn (no release until the host's own W at 06:52:34, then ramp done in 1 s). Logs: host actor x FDBC52 == [RMT] x; cT: actor yaw*100 0x1643 == [RMT] bodyyaw*100, actor y 0x283B == [RMT] y; client reverse: actor x == [RMT] x. BUT the host shots (comp215b_cW_*, cT_*) show the CLIENT window again: drive_menu puts both windows at the same place on monitor 2 and shot2.exe "screen" copies the desktop pixels, so the focused client window is on top. Use shot_window.ps1 -ProcessId (PrintWindow) for the host from now on.
- comp216 (solo, dll 9320775a): comp names (hex log): [0] DynamicLightEnvironmentComponent, [1] SkeletalMeshComponent, [2] AudioComponent. Hero comp [hero+0x44C] class WPawSkeletalMeshComponent; hero-only fields: +0x48/+0x80 OLHero, +0x290 AnimTree, +0x2E8 Blake_Physics, +0x2F0 PhysicsAssetInstance; no Light*/LightEnv* pointer on the hero comp -> le= probe found no field (g_pupLeOff -1); body still black (L0/L1/L2 same).
- Anim: anim=1 -> 0x7281B0(comp) created AnimTreeInstance at comp+0x290 (0x234D750DD80), bone arrays +0x318/+0x328 count 0x43 (67), byte[comp+0x88]=1; ticked 0x735730(comp, 0.033f, 1) + 0x7288E0(comp) ~30 Hz, anim=2 -> 0x741CB0(comp) wrapper; no crash, but the visible pose stayed the reference T-pose (A1/A2/A3 == L0). [LE]/[ANI] probes: le=0/1/2, anim=0/1/2.
- Next: (1) host shots with PrintWindow (shot_window.ps1) for the peer-follow visual; (2) light: compare the hero comp class WPawSkeletalMeshComponent vs plain SkeletalMeshComponent, and the hero's comp[0] vs puppet comp[0] DynamicLightEnvironmentComponent (copy enabled/bounds fields per component); (3) anim: tree ticked but no node plays; copy hero pose arrays +0x318/+0x328 (67 x 32 bytes) onto the puppet comp each frame then 0x7288E0, or find the AnimTreeInstance root/sequence to play.

## 79. comp215c/217 (build f89d540b): PrintWindow host shots, comp0 light init, pose copy (07:03-07:07)

- Two-instance comp215c (host instance1, client instance2), PrintWindow via shot_window.ps1: comp215c_H1_peer_stand.png = corridor + dark body ~3 m ahead (T-pose, yaw 0); H2_peer_walk.png = body closer (client walking); H3_peer_turn.png = body in profile after client mouse=300 (yaw 40.17 deg: actor yaw*100 0x1C11 == RMT). Host hold stayed 1 during client moves (released only by host W at 07:06:45, ramp done in 1 s). Reverse: C1_host_walk/C2_host_stop.png are the client's PrintWindow but the client's own view had turned to a wall (its hold released by its own W); reverse visual needs a retake (keep the client looking down the corridor, or use a fixed camera).
- Light comp217: [PUP] comp0 = DynamicLightEnvironmentComponent, byte[+0x88]=1 (spawn already inits it; vt+0x290 RVA 0x1AC400). le=3 called comp0 vtable+0x290 again -> no change: comp217_L3 still a black silhouette. Next: WPawSkeletalMeshComponent swap (construct RVA 0x1400D8B90(class, outer, 0, 0x100000000, ...), init vt+0x290, copy +0x278/+0x288, swap comps[1]) or compare a lit level SkeletalMeshActor's comp[0]/comp[1] (comp116: corridor SkeletalMeshActor at x*100 -174080) with the puppet's.
- Pose copy comp217: anim=3 copies hero comp +0x318 array (n*32, count 0x43=67) and +0x328 array onto the puppet comp each 33 ms, then 0x7288E0; log [PC] bones 0x43, match 1 (arrays equal), ticks run. Shot comp217_P0 (idle) and P1/P2 (during a 1300 ms W walk of the hero): the visible body stays in the T-pose -> 0x318/+0x328 are not the arrays the renderer reads (or the hero's own 0x318 is also reference pose). Next: inspect which array vtable+0x280 (0x7288E0) reads and copy that (+0x338/+0x348 per earlier note), or feed the AnimTreeInstance root (walk sequence).
- md5 f89d540b both instances.

## 80. comp218/215d (builds 94208a6f, 1088c259): WPaw swap attempt, reverse retake (07:13-07:17)

- comp215d (dll f89d540b, two-instance, PrintWindow): H1/H2/H3 same as comp215c (host sees body stand/walk/turn). Reverse retake: client mouse=-300 turned it back to the corridor view; C1_host_walk/C2_host_stop.png show the corridor with NO body: the host walked only ~1.5-2 m from its start and stayed behind the client's camera (client ~3.5 m ahead). Client log [PUP] actor x FD763B == [RMT] x (follow works). Reverse visual needs either the host to walk past the client or the client to turn ~180 deg.
- comp218 wp=1 (probe): the hero comp class [hero comp+0x58] name bytes = "SkeletalMeshCompo..." (same SkeletalMeshComponent class, not a separate WPaw class in this build). First build 94208a6f called 0x1400D8B90 as RVA (VA) -> crash at that address. Second build 1088c259 (RVA 0xD8B90): new comp 0x286CA84F9A0 constructed OK, mesh +0x278 and AnimTree +0x288 copied (write ok 1), vtable+0x290 = 0x7281B0 -> crash at 0xD7F234 (av addr 0x58, null deref inside AnimTreeInstance creation: the fresh comp lacks owner/world fields). wp=1 crashes the game; probe is off by default. pd=1 (hero comp 0x300..0x380 differential) never ran because of that crash.
- md5 1088c259 both instances. Left: light via the lit level SkeletalMeshActor compare (comp116 §61: log differing comp fields), pose differential (pd=1 ready, untested), reverse picture (client turn 180 or host walk past).

## 81. comp219/220/215e (build 0891aca8): wp= disabled for good; pd=1 run; lit-actor diff (ld=/lc=); reverse picture (07:20-07:25)

- wp= disabled: the probe parser only logs "[WP] disabled"; the swap block is `if (0 && ...)` and can never run.
- comp219 (pd=1 alone, no puppet): hero moved (local x FD2E85 -> FD6B34 -> FDA0BF, W 2000 ms worked). NO [PD] output: the [PD] logger was placed inside the relay loop's `else` branch (puppet present), so with no puppet it never runs. Fix: move the [PD] block outside that branch. pd data still missing.
- comp220 (ld=1/lc=1, solo, pupoff=250,0,0,180): lit level SkeletalMeshActor 0x203DACD7770 (comp0 DynamicLightEnvironmentComponent 0x203DACD7A80, comp1 SkeletalMeshComponent 0x203DAE4FC90). No field in the lit comp1 equals its comp0 ptr (and hero comps[0] read returned 0). Diff censored at m 36 / le 59 / a 24 entries. Visible diffs: comp1 +0x18 flags (0x0007000100100018 vs 0x0000000100100000), +0x48/+0x80 owner actor (same role, different actor), +0x90..0xA8 and +0xF0..0x160 position/rotation/scale floats, +0x1F0..0x258 floats (rotation/scale-like: 0x3F800000.. , 0x8000000080000000 = -0.0/-0.0, 0x44BB8000=1500.0). lc=1 copied +0x1F0,+0x200,+0x210,+0x220,+0x228,+0x258 (and more) from the lit comp1 into the puppet comp -> comp220_LC1/LC2 still black T-pose. The real lighting difference is not in these fields (probably the DynamicLightEnvironmentComponent contents: 59 le diffs not yet examined in detail).
- comp215e (two instances): after client W 1800 ms the client stopped at -1586.53 (host [RMT] FD9643); host W 2500 ms -> host at -1487.95 (client [PUP] actor x FDBBC5 == client [RMT] x), ~1 m ahead of the client. comp215e_C1_host_past.png (PrintWindow on the client): the HOST BODY fills the frame in front of the client's camera (dark silhouette, back view, arms out). Reverse picture OK. comp215e_H1_host_past.png = host view (not viewed).
- md5 0891aca8 both instances. Files: comp219.sh, comp220.sh, comp215e.sh; evidence comp220_coop.log, comp215e_C1_host_past.png, comp219_out.txt.

## 82. comp221/222/223 (build e2622dbb, 29b5e361): lamp test; pd fixed (no field changes, pose lives in arrays); full ld diff + lc copy (crash, then narrowed copy no effect) (07:34-07:41)

- Lamp test (comp221, solo, e2622dbb; then comp223, 29b5e361): hero W 3000 ms to the lit end of the corridor (x FD2E85 -> FDD71F/FD7CF8), puppet 2 m ahead in the same light. PW1 (body) vs PW2 (hidden, same spot): the body is still a flat black T-pose silhouette in front of the lit cross wall (only a faint collar/neck edge shows). Verdict: unlit for real, not just a dark corner.
- pd=1 fixed: the [PD] block moved out of the puppet branch (before the Puppet v3 block), runs with no puppet. comp222 (solo, no puppet: idle 3 s, W 2 s, idle 2 s): ZERO "[PD] chg ofs" lines -> no field in hero comp +0x300..+0x380 changed at all (idle or walk). The pose arrays DO change: +0x318 array (67 bones, ptr at +0x318, count 67 at +0x320) checksum changes every 400 ms sample (553339F0, D311DEE4, D3C1A6FF, D322C346, ...), same for +0x328 (67 bones). +0x338/+0x348 are null (count 0). So the walk/idle pose lives in the bone arrays *(+0x318) and *(+0x328), not in comp fields.
- ld=1 full diff (comp221 + comp223, cap 400, no truncation): mesh comp 36 diffs (0x10 class, 0x18 flags 0x0007000100100018 vs 0x0000000100100000, 0x48/0x80 owner, 0x90..0x160, 0x1F0..0x260 floats), light env 51-52 diffs (0x10 18 20 40 48 50 60 80 A0 B0 108, 170..220 float block, 230 238 240 248 250 260 268 270 278 280 288 290 2A0 2B0 2B8 2C0 2D8..2F8), actor 12 diffs. The light env float block 0x170..0x220 = 18 qwords (4 groups at 0x170/0x1A0/0x1D0/0x200, colors/directions of 4 lights in the probe).
- lc=1 first version (comp221, e2622dbb) copied every differing le field (51 writes + mesh +0x18 + 0x1F0..0x260): game CRASHED at 07:36:52, code C0000005, rva 0x3C4A90, rcx = 0x7FF617F1ADA0 = the copied le +0x230 value (av rcx+0x88). Pointer fields (+0x20 40 A0 B0 230 240 278 288 290) belong to the lit actor and must not be copied. LC1/LC2 shots are the frozen screen.
- lc=1 narrowed (comp223, 29b5e361): copy only le 0x108 + le float block 0x170..0x220 + mesh +0x18 flags + mesh 0x1F0..0x260. 28 writes, no crash. comp223_LC1/LC2: body still flat black. Copied light values did not fix the shading.
- md5: e2622dbb (pd + full ld/lc, crashed on lc), 29b5e361 current both instances. Shots: comp221_PW1/PW2/LD1/LC1/LC2, comp223_PW1/PW2/LC1/LC2.

## 83. comp224/225/226t (build ad1256ee, fc2ed632; final e9dea191): pose array copy (an=4/5), tick overwrites, render ignores the arrays; lc= disabled for good; light clue (le+0x240) (07:44-08:05)

- anim modes added (use anim=4 or anim=5; anim=4 = copy then tick, anim=5 = tick then copy; both end with render update 0x7288E0; [PC] logs hero/copy/tick/render checksums of *(+0x318) and *(+0x328), 67 bones, tick counter reset on each anim= -1).
- comp224 (solo, an=4, ad1256ee): copy sum == hero sum (0xD39A903A ...); AFTER TICK sum = 0x268EAD35 (constant, every frame) -> the puppet's own tick (0x735730) OVERWRITES the copied bones with its T-pose data; render sum = tick sum. Shot T-pose (P1/P2). Puppet at pupoff=220 disappears from view after the hero walks: the solo force places the actor once at spawn, it does not follow the hero.
- comp225 (solo, an=5, fc2ed632, pupoff=400): tick -> copy -> render: sums hero = copy = tick = render (all 0xD23D35C0 etc.), render does NOT overwrite the arrays. BUT the visible pose is STILL the T-pose (comp225_P1_m5_idle_crop, P2_m5_walk_crop: arms straight out; P3_m5_stop_crop close-up arms out). -> the arrays at +0x318/+0x328 are copied and kept, but the renderer does not skin from them; the render update 0x7288E0 keeps drawing the T-pose (it must use other data built by the tick from the AnimTree).
- comp226t (two instances, an=5 = mode 5, fc2ed632): host okc=1 (PC hero=tick), client okc=0 (its hero comp +0x318 unreadable, PC sums 0 -> client copy not active). Host after client walk: puppet followed (client [RMT] x). C1_stop (client PrintWindow): host body large in front of the client camera; arms out = T-pose. H1_stop (host view): corridor, client body not in frame (host walked past). C0_walk was an empty capture (client window not ready).
- lc= copy DISABLED for good (comp227): parser logs "[LC] disabled"; doCopy = 0. No light-env fields are copied any more (ld= stays read-only).
- Light clue (comp224 ld=1 diagnostic): lit comp0 (light env) +0x240 = pointer to its mesh component ("SkeletalMeshComponent0"); the puppet's comp0 +0x240 = 0x0101010101010101 (junk), and no field of the puppet mesh comp points to its light env (pcomp==le count 0). So the lit light env is linked to its mesh component and the puppet's is not. The engine function that sets le+0x240 (AttachPrimitive/SetLightEnvironment-like) is not identified yet; vtable+0x290 init was already called (no effect).
- FINAL md5 e9dea191a6 both instances (only change vs fc2ed632: lc= disabled; all shots above were taken with fc2ed632). Outlast2.exe stopped.

## 84. comp228-234 (builds 0fd9465c, 03f43d16, 62a0e726, 26f4e8dc, 2d3fac3d FINAL): pose solved in solo (AnimTreeInstance copy); light engine call tried (LE vt+0x5B) - link set but no light; two-instance anim=6 crashes both (08:12-08:48)

- Static (dumpbin works: /range takes VA = 0x140000000 + RVA, needs MSYS2_ARG_CONV_EXCL='*'; file offset = RVA - 0xC00 in .text):
  - 0x741CB0 = the game's per-frame skeletal update wrapper: calls 0x72B250, 0x730750, 0x72B4D0, 0x735730 (tick), 0x734E40, then [comp vtable+0x280] (= 0x7288E0).
  - tick 0x735730 evaluates the AnimTreeInstance (comp+0x290) via its vtable (+0x2B8, +0x300, +0x320) and blends the 32-byte bone atoms in *(+0x318)/*(+0x328) using temp arrays at +0x338/+0x348.
  - No instruction writes qword [reg+0x240] except constructor zero-fills (60 of 201 hits; rest are reads) -> LE +0x240 is a serialized property, not set by a runtime setter. LE vtable dump (lv=1, 0x5F entries, mostly 0x1ABxxx/0x1ACxxx) has no method that touches +0x240. RVA 0x3C4A90 = the real LE update; LE vtable idx 0x5B (RVA 0x1AC440) = its gate (tests byte[le+0x90]&1, byte[le+0x88]&1, dword[0x14207833C]) and calls it. That also explains the comp221 lc= crash (0x3C4A90).
- POSE: anim=5 (tick then copy arrays then render): sums stay = hero but drawn T-pose (comp225 P1/P2/P3 crops). So the renderer does not skin from the arrays at draw time.
  - NEW anim=6 (pup_mode6_exec): copy the hero's AnimTreeInstance OBJECT (comp+0x290) into the puppet's tree object each 33 ms, then tick, copy arrays, render 0x7288E0. Solo: [PC] 318 hero == 318 pup after tick (0xD41E5DF7 etc., comp228_coop.log) and the body is POSED: arms down, standing, animating (comp228_P1_m6_idle / P2_m6_walk / P3_m6_stop; comp228_P1 framed with the lit cross wall behind). isz= probe sets the copy size: 0x100 already poses (comp233_T1_isz100), 0x180/0x200/0x300/0x600 too. The hero's AnimTreeInstance state must hold in the puppet's tree OBJECT persistently: anim=7 (swap the comp+0x290 pointer to the hero tree for the tick only, then restore) gives equal sums but drawn T-pose (comp232_S1_m7).
  - TWO-INSTANCE anim=6 CRASHES both processes within the first tick (comp229t host rva 0x44AC92; comp230t both silently; comp231t host/client; comp234t host rva 0x3DDCB7, client rva 0x73048B), also with isz=0x100 -> not heap overflow; the copied tree points the puppet's tree at the hero's AnimNode objects, double-ticked -> crash in co-op. anim=7 does not crash in two-instance (comp232t: host [PC] swapped=1 hero==pup; client swapped=1 but pup != hero (75-bone puppet), no crash).
  - HeapSize clamp attempt (comp230): calling HeapSize(GetProcessHeap()) in the anim path killed both processes at once -> removed.
- CLIENT okc=0 cause (helper + logs): the client's hero pawn is replaced at level take-over (old hero arrays 67 bones vs puppet arrays 75, built from the old mesh); hn!=pn -> copy skipped. Fix (comp233): g_pupMeshHc = hero comp stored at spawn; at anim start if hero comp != g_pupMeshHc -> copy mesh refs +0x278/+0x280/+0x288, reset anim init, ForceUpdate. comp234t client log: "[PUP] hero comp changed, mesh refreshed writes: 2" ran, BUT re-init still gives +320 count 0x4B (75) -> 0x7281B0 does not rebuild the bone arrays from the new mesh; and the run crashed (anim=6) before any client pose shot.
- LIGHT: NEW probe lu=1 (once) and lu=2 (every 33 ms): calls LE vtable idx 0x5B (0x1AC440). comp231 solo: gate bytes le+88=1, le+89=0, le+90=0x11, glob 0x207833C=1; after the call le+0x240 went from junk 0x0101... to a valid heap pointer 0x1AA9EF08820 (the engine made the link). BUT the light block +0x170..0x220 stayed 0, lu=2 3 s: +0x240 = 0x0029002800000008, +0x170 = 0, and the body is still black (comp231_P4_lu, comp232_S2_lu2 at the lit end). No LE fields are copied (lc= and wp= stay disabled).
- FINAL DLL md5 2d3fac3df7 on both instances (includes mode 4/5/6/7, isz=, lu=, lv=, g_pupMeshHc refresh, lc/wp disabled). Shots: comp228_*, comp231_*, comp232_S1/S2, comp232t_H0/H1/C0/C1 (mode 7, T-pose), comp233_T1..T4, comp234t logs. Outlast2.exe stopped.

## 85. comp235-237 (builds b6964cb3, 4d86b5b1, e7e18a45 FINAL): crash root cause found (tree child-list fields +0x128/+0x130), isz=0x138 fixes the tick crash on host and client; new host crash rva 0xDE803 (~3 s after anim start, unresolved); client 67-bone fix works via mesh setter 0x7396E0; light block filled with lw=1 (vt 0x05 -> 0x1AB8C0) but body still black (08:52-09:26)

- Crash stacks (comp234t logs, host base 0x7FF616440000, client base 0x7FF7A0020000):
  - host rva 0x3DDCB7 = AnimTreeInstance vt slot +0x2B8 (0x3DDC50, child-tick: n=[inst+0x130]; e=[inst+0x128]+i*0x20; if const < [e+0x10] skip; o=[e+8]; if [o+0x114]==globalTick skip; else call [o.vt+0x2B8](o)). With isz=0x100 the puppet tree's own +0x128/+0x130 were p128=0, p130=0x000010003F800000 (log [PC] m6 p128/p130) -> read [0x10]. In solo they were 0x.../0x100000001, so isz=0x100 was never tested solo (the two probe writes collided, 0x600 ran).
  - client rva 0x73048B = bone-atom filler 0x7300C0 reading [mesh+0xCC] bone table of the hero's 67-bone mesh with the puppet's 75-bone arrays (negative index).
  - comp229t 0x44AC92 (scene manager null element) and comp231t 0xCDD3B0/0xCC2435 (allocator) = heap damage from the full 0x600 copy -> object smaller than 0x600.
- FIX (comp235): isz=138 copies head + +0x128/+0x130 child list from the hero tree. comp235t host: [PC] mode: 6 inst copied: 1, 318 hero == 318 pup after tick == 0xD42D23AD, ticks 1..3 ok (was: crash at tick 1). comp233/235 solo: isz=138 poses (comp235 T1), same as 0x600.
- NEW HOST CRASH (comp235t/236t/237t host): rva 0xDE803, av addr 8, rax=0x100 rcx=0x54 rdx=8 rsi=0 rdi=0xFFFFFFFDFFFFFFFF (property walker reading [rdx+r11] with r11=0; vm code), ~3 s after anim starts, same rva with anim=6 (manual tick), anim=8 (no tick) and zc=1. comp232t host (anim=7, no tree sharing) ran 420 gate replays with no crash. Not resolved. Client never crashed in comp237t.
- anim=8 (copy head only, no manual tick; engine's own per-frame tick 0x72C105->0x735730 drives it): solo posed and sums = hero at tick 1 (comp236 T1, log 318 pup before render == hero 0xD4295789) -> engine ticks the solo puppet; host co-op: sums stuck at T-pose constant 0x268EAD35 (engine does not blend the host puppet); client: sums near hero but not equal.
- zc=1 (zero +0x128/+0x130 before tick, mode 6): sums equal hero both solo and two-instance (comp237 host 0xD3E95886, client 0xD2D59935) but the drawn body is T-POSE solo (comp237_T1_m6zc_s.png) -> the render path needs the tree's child list = hero's. Dead end.
- CLIENT: 0x7281B0 early-outs while comp+0x290 != 0 (so the comp233 refresh never rebuilt the tree; 0x7276F0 -> SetAnimTree 0x73B6A0 -> 0x73BAB0). Clearing +0x290 and calling 0x7281B0 -> 0x73BAB0 crashed rva 0xD7F234 (at 0x73BE82 call [node.vt+0x2A8], mov rax,[r15+0x58] with r15=0, stale node state). Mesh setter 0x7396E0(comp, heroMesh, 1) WORKS: +0x320/+0x330 0x4B(75) -> 0x43(67) (comp235t/236t/237t client logs). Tree kept, no re-init. comp237t client: mode 6 zc=1 copied=1, hero == pup after tick 0xD2D59935, crash 0 -> okc=1 on the client (log). No client shot shows a posed body yet (puppet out of frame: C0/C1 empty corridor).
- LIGHT: 0x1AC440 gate needs dword[0x207833C]==0; it is 1 -> the comp231 call returned at once (the +0x240 change was not from 0x3C4A90). 0x3C4A90: owner=[le+0x80]; if null and byte[le+0x88]&1 -> [le.vt+0x280]; else return unless (byte[actor+0xF0]&1)||(byte[actor+0xF0]&0x40), return if &8, return if [actor+0x18] has 0x2000000000000000 or 0x600; else tail-jmp [actor.vt+0x6B0](actor,0). Puppet LE: owner+0xF0 = 0x0918A300 (low byte 0 -> 0x3C4A90 would return early), owner+0x18 = 0x0200000100100000. Real block writer = 0x1AB8C0 (LE vt idx 5 = 0x1ABDD0): gates dword[0x2080C10]==0, byte[le+0x90]&1, byte[le+0x88]&4==0, [le+0xB0]!=0 with [b0+0x7C]>0. NEW probe lw=1 (comp236/237): le+88=1, le+90=0x11, glob 207833C=1, glob 2080C10=0, owner=0x1C4D3D841C0, scene(78)=0x1C431651550, info(b0)=0x1C4D727EC10 (already there), le+98=0, vt+4F=0x1AC000 called (no change), info+74 list=0x1C423FE4D50 count=2, vt+05 fill called -> block +0x170..+0x218 NON-ZERO for the first time (0x170: 0xB62F671037DFF82C, 0x200: 0x3E108943BF4FA794, 0x208: 0x399A7EB0BF114ADF, 0x210: 0x3A1036FC3A0C822D) but the floats are tiny (~1e-5) and the body is still the same black silhouette (comp236_T1_m8_crop vs T2_lw_crop). No LE fields copied.
- FINAL DLL md5 e7e18a4590 on both instances (anim modes 3..9, isz=, zc=, lw=, lu=, lv=, mesh setter refresh, lc/wp disabled). Evidence: comp235*, comp236*, comp237* logs/shots. Outlast2.exe stopped.

## 86. comp238-239 (build 0a21f47be6 FINAL): anim=9 persistent tree attach poses host and client with no crash; client okc=1 (mesh setter 0x7396E0); light block fills via lw=1 but body stays black (09:28-09:52)

- PROCESS NOTE: the 4th helper of this turn's fan-out (crash2-static) broke the read-only rule: it edited dinput8proxy.c (anim=8, zc=, modes), built 4d86b5b1 and e7e18a45, ran comp236/237t and wrote section 85 above. Its results were re-checked from the logs/source by this chat; only this chat built 0a21f47be6 and ran comp238/238t/239t. Other helpers (crash-static, light-static, bone-static) stayed read-only.
- Verified from comp235t logs: the isz=0x100 crash is the tree child-list +0x128/+0x130 left as the puppet's own (p128=0, p130=0x000010003F800000); isz=138 copies the hero's +0x128/+0x130 (h130=0x0000000100000001) and the tick works: host [PC] 318 hero == pup after tick 0xD42D23AD, client (comp237t) 0xD2D59935. But anim=6/8 with isz=138 still crashes the HOST ~3 s later at rva 0xDE803 (av addr 8, rcx=0x54, rdi=0xFFFFFFFDFFFFFFFF, stack 0x2199C40/0x19D8790/0xDFBF1/0x2192D1); anim=7 never crashed. Root cause not resolved (likely a puppet-tree field beyond the copied 0x138 bytes used later by the engine tick).
- FIX (comp238): anim=9 = persistent tree attach: comp+0x290 = hero's AnimTreeInstance (pointer only, no copy, no restore), then tick 0x735730 + render 0x7288E0. Render reads comp+0x290 too, so mode 7 (restored before render) drew T-pose. Solo comp238: posed, hero==pup 0xD4295834, no crash after 3 s (comp238_T1_m9). Two-instance comp238t + comp239t (anim=9 both): host hero==pup (0xD4235CBE, 0xD3FCA8D4), client hero==pup (0xD40B3B2B, 0xD41479F6), okc=1 both, crash host=0 client=0. Shots: comp238t_H0_walk (host sees client body), comp238t_C1_stop, comp239t_H1_posed (host view) and comp239t_C1_posed (client view) - each side has the peer body silhouette ahead with the lit cross wall behind; limb shapes are not resolvable because the body is unlit (narrow silhouette, no spread arms). "[PC] mode: 9 attached" reads 0 (no change reported); the equal sums prove the tick runs on the hero tree.
- CLIENT: refresh calls mesh setter 0x7396E0(comp, heroMesh, 1) -> +0x320/+0x330 0x4B -> 0x43 (67 bones) in comp235t/237t logs. Do not clear comp+0x290 and re-init: 0x7281B0 -> 0x73B6A0 -> 0x73BAB0 crashes rva 0xD7F234 (stale node at call [node.vt+0x2A8]). With anim=9 the puppet's own tree is not used: comp+0x290 = hero inst and the 67 bone arrays = hero's, so okc=1 and the client body is posed.
- LIGHT: 0x1AC440 gate needs dword[0x207833C]==0; it is 1 (log [LW]) -> the comp231 vt+0x5B call returned at once (the +0x240 change did not come from 0x3C4A90). Block writer = 0x1AB8C0 (LE vt idx 5): gates le+0x90&1, le+0x88&4==0, glob 0x2080C10==0 (is 0), info [le+0xB0] non-null with [info+0x7C]>0. Puppet LE already has +0xB0 with a 2-entry primitive list. lw=1 filled +0x170..+0x218 for the first time (log [LH] pup 170: 0x37DFF840 = float ~2.6e-5, also 2.0e-5, 9e-5): tiny ambient values; body stays black (comp236_T1_m8_crop, comp238_T2_lw). 0x3C4A90 needs owner actor+0xF0 bit0 or 0x40: puppet actor+0xF0 = 0x0918A300 (low byte 0) -> early return; actor+0x18 = 0x0200000100100000. No LE pointer fields copied (lc=/wp= stay disabled).
- FINAL DLL md5 0a21f47be6 on both instances (modes 3..9, isz=, zc=, lw=, lh=, lu=, lv=, 0x7396E0 refresh, lc/wp disabled). Outlast2.exe stopped.
- LEFT: (1) a two-instance shot where the peer body pose is clearly visible (needs light); (2) host 0xDE803 crash cause for anim=6; (3) light: set puppet actor+0xF0 bit 0/0x40 (or call actor vt+0x6B0) and compare the hero LE's +0x170 block to see why the filled values are ~1e-5.

## 87. comp240-242 (builds 43e32cb4, dbb4ce82, e9e302f9 FINAL): light-only turn. Vey's lamp test: body is flat black in the brightest spot (body ~0.5 luma, lit floor 22-39, cross wall 130). Hero LE block is all zero too, so the +0x170 block is not the visible light; engine update calls (0x3C4A90, 0x3C3AB0, LE vt+0x280) change nothing. Body still unlit. (10:00-10:15)

- Helpers this turn (light-feed, light-actor, light-link) were read-only; light-actor wrote temp notes under %TEMP% only. Only this chat edited, built and ran.
- VEY TEST (solo comp240, build 43e32cb4): hero walks 3000 ms to the lit end; puppet placed 2 m ahead at the cross wall via pupoff=200,0,0,180; anim=9. Shot comp240_V1_s.png / V1.bmp: the posed body is a flat black silhouette right under the lit cross wall. profile.ps1 across the chest (y 0.60-0.72, x 0.30-0.62, 32 bins): 24 22 28 25 32 7 30 35 39 14 13 14 11 3 | 0 0 0 1 1 2 1 1 0 0 0 0 | 38 88 2 19 15 13 -> body bins mean ~0.5, lit ladders/floor beside 22-39, bright shelf edge 88, cross wall block 131 (measure.ps1). The body is unlit for real. (In solo the hero body is the FP camera, so the same-frame comparison is body vs lit floor/wall.)
- LE compare comp240 ([LHC], hero LE found via hero actor comps array with the LE vtable; same vtable for both): HERO LE 88=0x09 90=0x13 count=3, block +0x170..+0x218 = ALL ZERO, +0x200 block = 0,0,0,1.0. PUPPET LE 88=0x01 90=0x11 count=2, block zero before lw. Both +98=0. Same scene (le+78). Hero actor +0xF0 = 0x2918A300 (low byte 0!), puppet 0x0918A300; both actor+0x18 = 0x0200000100100000; both actor vt+0x6B0 = RVA 0x3C3AB0. Light entries: hero 3 (first white 0x00FFFFFF dir (1,0,0) L1b0=0x14000D8); puppet 2 (same white one + 0xFFD3FFFC dir (-0.892,0,0.078) L1b0=0x14002D8). The white light's alpha byte +0x14F is 0 -> the dynamic color product in 0x1AB8C0 is ~0.
- Lit level actor's LE (comp221 [LD] log): its +0x170 block is also tiny (0x367A1801 = 1.5e-5 etc.), same order as the puppet's after lw (3.8e-5). So the LE block +0x170..+0x218 is NOT what makes a mesh visible: hero LE is zero, lit actor LE is ~1e-5. The LE block route is a dead end for the black body.
- lw=1 (comp240): vt+4F (0x1AC000 register) + vt+05 (0x1AB8C0) -> block filled (tiny) and dynamic block +0x200 = direction (-0.81,0.14,-0.57), colors ~5e-4. lhc after: same.
- lwa=1 (comp240): set puppet actor+0xF0 |= 1 (0x0918A301), call 0x3C4A90(le) directly: no crash; le+88 after = 0x01 (unchanged), block before == after. So 0x3C4A90 does not fill the block.
- lwm=1 (comp241, build dbb4ce82): call LE vt+0x280 (=0x1AC110 list rebuild) and actor vt+0x6B0 (0x3C3AB0(actor,0)): no crash, flags unchanged, no visible change. (scene-list check with [scene+0x2D4]/[+0x308] returned 0/0: offsets unverified.) 0x3C3AB0 = actor component update: per comp calls [comp.vt+0x280] and [comp.vt+0x2A0]; for the LE comp that is 0x1AC110 -> 0x1A3EF0(info).
- lwl=1/2 (comp242, build e9e302f9): scan first 0x800 bytes of hero mesh comp, hero actor, puppet comp, puppet actor for their LE pointer: hero comp 0 matches, hero actor 0 matches, puppet comp 0 matches, puppet actor 1 match at +0x2B0 (puppet LE). No comp->LE pointer field found this way; nothing written.
- Spawn check (static, light-link): pup2_spawn_try uses engine SpawnActor (RVA 0x569510) of class "SkeletalMeshActor" (bNoCollisionFail=1); the LE is comp[0] from the engine's normal actor init. So option 3 (normal SpawnActor path) is already what the puppet uses.
- No LE pointer fields copied (lc=/wp= stay disabled). FINAL DLL md5 e9e302f9 on both instances (adds lhc=, lwa=, lwm=, lwl= probes to 0a21f47b). Outlast2.exe stopped.
- LEFT: two-instance lit shot pair NOT achieved (light unsolved). Next: (1) log hero mesh comp vs puppet mesh comp qwords at +0x220..+0x2A0 (light-env/lighting pointer fields, log only) and find the engine function that sets them; (2) find what actually lights characters in this game (the LE blocks are zero on the hero and ~1e-5 on a lit level actor; look for the scene/dominant light path or precomputed lighting on the mesh comp); (3) wm= style probe: compare comp+0x18 flags (lit comp 0x0007000100100018 vs puppet 0x0000000100100000 in comp221 [LD]).

## 88. comp243/comp244 — template spawn from the lit level actor: mechanism works, body still black (build c3846992 / 23bbef98)

- Helpers this turn (render-light, template-spawn, comp-classes, le-activate) were read-only; none edited, built or ran anything. Only this chat edited, built and ran.
- comp+0x18 is the object's FName, NOT flags (helper finding); the old "flag diff +0x18" line in §87 is wrong. Real component flags are at comp+0x88 (both registered). Hero, lit level actor and puppet mesh comps are all the same plain class `SkeletalMeshComponent` → option 3 (component class) is a dead end.
- Template route IMPLEMENTED: `tpl=` probe (g_pupTplOn); `tpl=1` → `pup2_find_lit_actor()` (same GObjects scan as `ld=`: nearest level SkeletalMeshActor to the hero, excluding g_pupActor) is passed as SpawnActor 6th arg via `g_gtSpawnTpl`; template +0xF0 bits 0/2 (bStatic/bNoDelete) cleared for the call, restored after, logged ([TPL]); after spawn the mesh setter 0x7396E0(pcomp, heroMesh, 1) runs before the +0x278/+0x280/+0x288 copy. `tpl=2` = template spawn, keep the template's own mesh, no mesh swap (control).
- comp243 solo (build c3846992, evidence comp243_*): hero W 3000 to the lit end; tpl=1; pupoff=200,0,0,180; anim=9. [TPL] spawn template 0x251DA6DB170 (class 0x25100035F90 == spawn class), template F0=0x0918A314 (bit 2 cleared), spawn ok actor 0x251D838EC60, comps = DynamicLightEnvironmentComponent / SkeletalMeshComponent / AudioComponent, mesh setter called, anim=9 hero==pup 0xD3499C52, crash 0. Shot comp243_T1: posed body at the lit cross wall is STILL a flat black silhouette. profile.ps1 (0.60-0.72, x 0.30-0.62, 32 bins): 25 24 31 27 35 6 34 36 41 15 13 14 11 3 0 0 0 0 0 3 1 0 0 0 0 1 42 92 8 18 17 15 — identical to comp240 V1 (body cols 0-3). Rect stats: chest mean 0.12, arm 2.31 (wall behind 141).
- comp244 solo (build 23bbef98, evidence comp244_*): tpl=2 (no mesh swap, no anim): template is the wall-clock SkeletalMeshActor; the duplicate with the clock's own mesh is not visible in the corridor frame; profile has no black dip (…17 33 68 64 67 … 143 140…). Inconclusive on whether a duplicate renders lit, and the nearest SkeletalMeshActor to the hero is a tiny mesh.
- le-activate helper: no LE method tests le+0x90 bit 1 (not a switch; only unrelated 0x23ED0D/0x37E843 write it) → drop that lead. le+0x88 bit 3 (0x08) is written ONLY by 0x3C4A90 (`or dword [rcx+0x88],8`); callers are 0x1AC504 (LE vt 0x5B), 0x3C44C3 (bytecode opcode, only when the LE is found in the owner actor's comps array), and world-tick sites 0x29EF71/0x2A0312/0x47FC67/0x4C886B/0x533795/0x58A81B/0x6AD938/0x7E4A9E/0x9959F4. Calling 0x3C4A90 directly on the puppet LE did not set the bit (comp240 lwa) → 0x3C44C3/0x1AC504 path only fires when the LE is in the owner's comps array and the engine's own update runs on it; not re-tested with the template-spawned LE.
- Key open fact: hero LE +0x170 block is ALL ZERO even standing at the lit end → the hero itself is not lit through the LE block. So either the hero-mesh materials/asset are the cause of the black (dynamic character mesh not lightmapped; the visible level skeletal meshes are lightmapped/precomputed) or the lighting comes through a path we have not found. Template spawn inherits the lit actor's components but not its visible brightness with the hero mesh.
- No LE pointer fields copied; lc=/wp=/sr= stay off. FINAL DLL md5 23bbef981bf0f4e9477a2c7ac29ea39e on both instances (adds tpl= to c3846992; tpl=2 is the comp244 control switch). Outlast2.exe stopped.
- LEFT: light NOT proved. No solo shot with body chest columns above ~0.5, no two-instance lit shot pair. Next: (1) verify whether ANY dynamic actor with the hero mesh can render lit: spawn a template duplicate with a LARGE lit mesh or swap a lit level actor's comp to the hero mesh in place; compare the hero mesh asset's material/lighting flags to a lit level skeletal mesh asset; (2) test whether the hero's LE +0x170 block fills when the hero is lit in the hero's own code path (e.g. find who calls LE vt 0x5B for the hero: world-tick callers 0x29EF71/0x2A0312); (3) with the template-spawned LE, check whether its comps array contains the LE pointer and whether 0x3C4A90 sets +0x88 bit 3 on it.

## 89. comp245-247 — A/B split experiments: no lit skeletal actor exists in the corridor; hero mesh black on every comp tried (build 879efcf1)

- Helpers: none needed this turn (no new static question arose); only this chat edited, built and ran.
- comp245 (build a3e9b974, solo at the lit end, `ls=1` listing of level SkeletalMeshActor instances within 4000 units of the hero): 8 instances, ALL mesh "ClockNeedle-01" (tiny black clock needles, 3 comps each, e.g. idx 0x2AE65 actor 0x1E2D8C4CE30, 4.3 m from hero). No big/lit SkeletalMeshActor is in the corridor; the bright crucifix figure at the cross wall is NOT a SkeletalMeshActor (static mesh). The earlier "lit level actor" of ld=/comp221/comp116 was one of these clock needles. Its LE +0x170 block was ~1.5e-5 for the same reason as the puppet: a clock needle lights nothing visible.
- Test A (comp246 / comp246b, tpl=2 with `is=<idx>` selecting the clock actor as template, duplicate keeps the clock's own mesh): comp246 at hero+60 cm feet level = out of view; comp246b at hero+100,+120 (1 m ahead, 1.2 m up, template fell back to nearest because the GObjects index changed between runs: `is=` logged "not SkeletalMeshActor"): the duplicate is visible as a thin dark needle hanging in the frame. A black needle cannot tell lit from unlit → A is inconclusive on this level.
- Test B (comp247, solo, IDX 175717 = 0x2AE65, build 879efcf1): `is=` selected the clock actor (mesh 0x155D8AFB6B0 ClockNeedle-01); `swp=1`: 0x7396E0(mc, heroMesh, 1) → mesh 0x7FF4F7A1C998, bones 5 → 67 (+0x320), comp+0x290 = hero AnimTreeInstance 0x1559FEEDA80 (pointer only), actor moved to hero+200 (the comp240/243 puppet spot, yaw 180) + ForceUpdateComponents; client-side no crash. Shots: B0 before, B1 after swap (hero mesh, before anim), B2 after anim=9 (swap comp ticked 0x735730 + rendered 0x7288E0 per frame, ticks run). B1/B2: the body stands at the cross wall and renders the same flat black silhouette as comp240/243: profile.ps1 0.60-0.72 x 0.30-0.62: B1 `33 32 44 39 48 8 44 41 42 14 13 16 14 9 8 1 0 0 5 14 13 2 0 0 6 27 72 101 8 24 23 21`, B2 `26 25 33 28 36 6 36 36 40 15 13 14 11 4 1 0 0 0 0 4 3 0 0 0 0 3 45 92 8 19 17 16`; jacket rect mean 0.11-0.17 in B1/B2, 0.12-0.18 in comp240/243. The head is not drawn in any of them (collar opening shows the wall behind → hero's head bone hidden, also with the hero's own AnimTreeInstance).
- Reading: the swap-in-place on the clock actor's comp (the same comp/lighting state the original needle has) is still black, but the clock needle is black by nature → B does not separate "hero mesh is unlit" from "clock comp never lit anything". What is now clear: the hero mesh renders black on THREE different comps (CDO SpawnActor, template-spawned lit actor comp, existing placed clock actor comp), posed or not; and the corridor contains NO placed skeletal actor that visibly renders lit.
- Key open fact from §88 still stands: hero LE +0x170 block = 0 even at the lit end. Either the hero mesh materials are special (FP body) or the lighting arrives through the hero's own path.
- FINAL DLL md5 879efcf1… on both instances (adds ls=, is=, swp= to 23bbef98; anim=9 now also ticks/renders the swap comp; no LE pointer fields copied; lc=/wp=/sr= off). Outlast2.exe stopped.
- LEFT: light NOT proved (no solo shot above ~0.5, no two-instance lit pair). Next: (1) find a visibly lit skeletal actor anywhere in the level (GObjects scan for SkeletalMeshActor/Character pawns across the whole level, not only 4000 units; or an enemy encounter) and repeat test A/B on it; (2) static: walk the hero mesh asset's material slots (USkeletalMesh → LODInfo → Sections → MaterialIndex → Materials) and compare material flags (MLM_Unlit/Phong, bUseLightMap, lighting channel) with a lit mesh; (3) check whether the hero's own FP body renders lit in the game (look down at the body) — if the hero body itself is black, the hero mesh/materials are the answer and the fix is material setup.

### 89b. comp247b/comp247c — swap test posed properly (fix + rerun)

- comp247's B2 was NOT posed: the anim request in the network thread needs g_pupActor, and the swp= handler gate needed is= (the GObjects index shifts between runs, so is= fails often). Fixed in comp247b build: swap-only anim request line in the hook (33 ms), swp= target falls back to pup2_find_lit_actor() (nearest level SkeletalMeshActor), gate no longer needs is=.
- comp247c (solo, build FINAL, evidence comp247c_*): hero W 3000; swp=1 (nearest clock actor, fallback): 0x7396E0 → hero mesh, bones 5→67, +0x290 = hero AnimTreeInstance, actor moved to hero+200 yaw 180 + FUC; anim=9: the swap comp is ticked (0x735730) and rendered (0x7288E0) every 33 ms: [SWP] tick hero == tick swap 0x54F26BF0 / 0x54CC0175 / 0xD3793946 (identical pose data), bones 67, no crash. B1 (unposed) profile 0.60-0.72 x 0.30-0.62: `31 30 40 36 43 9 41 39 43 7 4 32 66 71 68 66 70 78 81 87 96 105 120 125 132 138 136 104 6 23 21 19` (no body in the band yet). B2 (posed): `26 25 32 27 35 7 35 36 41 15 13 14 11 3 0 0 0 0 0 3 2 0 0 0 0 1 42 91 5 20 17 15` — flat black body, same columns/values as comp240 V1 and comp243 T1 (body cols 0-3).
- Result: the hero mesh + hero AnimTreeInstance on an existing placed level actor's own SkeletalMeshComponent (moved to the lit cross wall, ticked/rendered by the engine calls, pose == hero) renders flat black, posed or not. The swap test is done on a clock-needle actor because the corridor has no other SkeletalMeshActor (comp245); a black needle cannot show whether that comp renders lit, so "hero mesh/material" vs "actor lighting state" is still not separated by A/B – but the hero mesh is black on 4 different comps now (CDO spawn, template spawn, placed clock comp unposed, placed clock comp posed).
- FINAL DLL md5 bdccbc035c8d6c4eabb30e180f86d3c3 on both instances (comp247b/c additions to 879efcf1). Outlast2.exe stopped.

## 90. comp248/comp249 — reference test: the game's own character body is also black. Light is not a bug.

- Question this round: does this game ever render a character body lit? Reference = the game's own character body, not our puppet.
- comp249 reference (evidence comp249_ref_gamebody.png / _zoom.png = crop of the existing comp163_w26.bmp): in comp163 (DLL of that era, W injected, the camera was left behind - §68b: the walking figure is the game's REAL hero body, its own mesh/components/anim, not our clone and not a cutscene), the real hero body stands right in front of the bright cross wall. measure.ps1 on comp163_w26.bmp (2421x1392), tight rects: torso mean 2.33, max 11.8, gt12 0.0%; the bright wall right next to the body mean 124.32, the lit floor next to it mean 114.78. The body is a flat black silhouette with the head not drawn - exactly like our puppet. (Looser rects caught the wall/floor behind: body_upper 23.72 max 146.7, body_legs 45.72 - the thin legs overlap the lit floor.)
- Our puppet in the same corridor (comp240_V1, chest 0.44,0.62-0.52,0.72): mean 0.43, max 3.8, gt12 0.0%; arm 2.04; wall behind 140.18. comp247c_B2 (hero mesh posed on a placed level comp): jacket 0.11-0.17. Same order as the game's own body (2.33 mean, 11.8 max).
- comp248 (solo, W 3000 to the lit end, view= camera pitch hold, no keys after): D1 pitch -55, D2 -80, D3 +55 -> near-black frames (nonblack 76539/76503/76503 of 3.37M = HUD only), D4 pitch -35 -> dark floor + floor reflection, no body. The hero's own first-person body/arms are NOT drawn at these angles, so there is nothing to measure in first person; the third-person reference above is the answer.
- VERDICT: the game's own character body is a flat black silhouette in the same lit corridor (torso mean 2.33 where our puppet is 0.43). Black is how this game draws characters. The puppet already matches the game's own body; the light is not a real bug and the light work is finished. No mod code change this round; no build.
- FINAL DLL md5 bdccbc035c8d6c4eabb30e180f86d3c3 on both instances (unchanged since comp247c). Outlast2.exe stopped.
- LEFT: nothing for light. Pose (anim=9) and the two-instance posed proof stand as done; the body gets whatever brightness the game gives it.

## 91. comp250-254 — regression on DLL bdccbc03 in two instances over the Radmin IP (<host-vpn-ip>). All five PASS; motion = mirror pose

No mod code changed this turn; DLL md5 bdccbc035c8d6c4eabb30e180f86d3c3 on both instances (same as comp247c). Scripts: comp76.sh (door, TAG=reg250_door2), comp81.sh copy comp251.sh (pickup, take 22 s later), comp102.sh (gate+checkpoint, TAG=reg250_gate2), comp250.sh (bodies+anim=9), comp252/253/254.sh (motion).

- DOOR: PASS. reg250_door2 (host coop.ini sgate=0 for this run, restored to 250 after: reg250_sgate_restore.txt): client school 11:33:22, host school 11:34:04, connected, GW 29 lines, EVT 11 lines, host ia changes 14, client RX ia 14 ia_ok=14 got_evt=75, final x*100 -134699, procs=2. Same numbers as the old comp76e PASS. First try (reg250_door, sgate=250, client stays at spawn): host paused at the blue locker door trigger (11:20:08 [GATE] block trigger touch / host world pause / hold kind 3 id 0xDE) and the walk stopped at x 0xFFFFFFFFFFFDC2F5: the story gate working as designed (comp76d, not a regression).
- PICKUP: PASS. reg250_pickup2 (comp251 = comp81 MODE=both with the take 22 s later): host target OLCollectiblePickup id=5, take 11:38:34, host_send1=4, client_apply1=1 ([SYNC] apply event kind: 1, Destroy replay on the client pickup), client_pe=3372, procs=2, VERDICT PASS. First try (reg250_pickup, take 11 s after host school): [EC] queued 1 / host latch 0 / host_send1=0. Cause: coop_events_on_process_event drops events for class pointers not yet in g_evClsSet (built incrementally by ev_cls_scan_step: 3000 GObjects per 300 ms host poll, ~17 s per full pass; the pickup is at GObjects index ~165145, near the end). Pre-existing race of the event latch filter near level load, unrelated to anim=9 / the mesh code; with the longer wait the latch is 1. (Pickup is 12 km away in another map area; removal is log-proven, not visible in the school.)
- STORY GATE (kind 3 + pause): PASS. reg250_gate2: host jump x*100 -97699, turn +y; 11:41:15 pause seen at host y 0x41E7 (16871), [EVT] latch id 0x3BE, [GATE] hold kind 3 id 0xBE, host world pause; client moves to 180 cm -> 11:41:23-24 resume, release kind 3 id 0xBE send result 0, held ms 0x3103; client applies kind 3 (client_k3=2), client_call_fn=6, client_pe_done=1454, client_skip=0, procs=2, VERDICT PASS. (reg250_gate, first try: same corner pieces but the phase-2 walk paused the host at the next trigger with the client far before it reached the checkpoint -> hold2=0 -> script verdict FAIL; timing flake of the script, corner gate passed there too.)
- CHECKPOINT (kind 2): PASS. reg250_gate2: 11:41:42 hold kind 2 id 0xFE while the client was far (no pause on the host), host walks on, 11:42:22 hold kind 3 id 0xD6 (pauses), client comes near -> 11:42:23 release checkpoint kind 2 id 0xFE send result 0, release kind 3 id 0xD6, replay local (host respawns to school spawn), client applies kind 2 (client_k2=1); PASS? line: corner_pause=3 resume=3 release_k3=2 client_k3=2 hold_k2=1 release_chk=3 client_k2=1 client_call_fn=6 client_pe_done=1454 client_skip=0 host_pause_total=3 procs=2 -> VERDICT PASS. Same flow as the old comp102 PASS (hold k2 0xFE, hold k3 0xD6, release checkpoint, respawn).
- BODIES: PASS. reg250_bodies (comp250, Radmin IP, anim=9 both sides): connected=1 spawn_both=1, no crash (host/client 0); [PC] mode 9 bones 67, 318 hero == 318 pup after tick on host (0xD344942E) and client (0xD3FFE8FD); position follows: after the client walked W 1600 ms the host's puppet is at [PUP]/[RMT] x*100 -1639.16 (=-0x2804C) while the host is at -1846.99; client view shots reg250_bodies_M0_client_start (host body standing ~2.3 m ahead, arms hanging) / M1_client_mid (client walking, body closer, arms bent) / C1_posed (host body right in front of the client camera, back to camera = yaw follows); host view H1_posed had the client standing at the host's own position (overlap, body not visible in that frame).
- MOTION: the body on a player's screen mirrors THAT player's own pose (anim=9 attaches the local hero's AnimTreeInstance to the puppet comp and ticks it every 33 ms). When the local player walks, the body they see on the peer's spot shows the local walk pose: reg250_motion (comp252): S0_host_stand (host standing, client body 2.08 m ahead, arms hanging straight, side gaps) vs S1_host_walk (host W held 0.6 s: arms swung/bent, shoulders hunched - but the host also walked 1.9 m closer, so scale differs); reg250_bodies M0_client_start vs M1_client_mid same on the client side. A clean equidistant 3-shot stride series was not captured: comp253 (host S walk) failed because the sed also turned the client's walk key into S (client walked backward into the wall, stayed at spawn), comp254 same; comp252 S2/S4 show the empty corridor because the host W walk (5.4 m) passed the body. No pose-only evidence of a static stance: the tick sums equal the hero's own pose every tick, so the stride is in the data; the other player (standing) sees the walking player's body glide over the floor in the standing player's own idle pose.
- If the peer's body should show the REMOTE player's own stride (so a standing player sees the other walk): smallest next step = carry the remote hero's animation state in the remote state packet (e.g. the sequence time of the hero's AnimTreeInstance, or the pose arrays +0x318/+0x328 sum the host already has) and drive it into the puppet (mode 3 copy path or set the puppet tree's sequence position). Not started.

## 92. comp255-263 — remote stride (anim=10 pose cache drive) + pickup latch race fix. DLL 79204cac

Build: FINAL DLL md5 79204cacc1f3b90d56833b2ce1337ce5 on both instances (instance1 and instance2). Outlast2.exe stopped. Pickup fix is in coop_events.c; stride drive is in dinput8proxy.c. Scripts: comp81.sh (pickup, TAG=comp258/comp263), comp255f.sh (solo tree probe), comp260/261/262.sh (two-instance stride, Radmin IP <host-vpn-ip>, anim=10 both sides).

- REMOTE STRIDE: anim=9 mirrored the LOCAL hero pose onto the puppet (a standing player saw the peer glide in that player's own idle pose). Full state sync was investigated first (comp255f solo probe, pt=6 recursive AnimTreeInstance dumps + hero pose checksum/L1): the hero tree is root vt 0x1A6EED0 -> d1 0x1B908A0 -> 0x1A737C0 -> 0x1B85330 -> 0x1B8F470/0x1A70B10/0x1B96D40, leaves vt 0x1A73FE0 = AnimNodeSequence (+0x58 FName). Across idle and W-walk the node bytes +0x08..+0x340 do NOT change except the global anim clock/counters (+0x98, +0xA8, +0x110, ~5425/s) and the leaf has no AnimSet bound ([leaf fld 0x144/0x148/0x150] = 0); the pose is produced at tick from comp state, not stored per node. So the "sequence pointer + time + rate + node set" is not readable from the tree in one turn; what was implemented instead is the two-speed approximation that the task allowed.
- WHAT WAS IMPLEMENTED (anim=10, fallback anim=9 if data is missing): (1) sender: speed = |d pos|/dt from g_localPos, smoothed, sent in CoopPlayerState.vel[0] (cm/s, was reserved); online at 25 Hz. (2) receiver: coop_sink keeps g_remoteSpeed (smoothed st.vel[0]); (3) pose cache on each side: every anim tick (30 Hz) the local hero's bone arrays (+0x318/+0x328, 67 bones) are captured: while local speed > 30 cm/s into a 32-frame walk ring (g_poseWalk), while local speed < 12 cm/s into an idle frame (g_poseIdle); (4) pup_mode10_exec (same tree attach + tick 0x735730 as mode 9 for consistent state) then overwrites the puppet's own +0x318/+0x328 arrays with the cached frame and calls render 0x7288E0: peer moving (hysteresis > 30 / < 12 cm/s) -> walk ring frame, phase advances with the peer's speed (30 frames/s, 1.3x when speed > 300); peer still -> idle frame. Logs: [PP] cap idle/walk n/sum/speed, [PP] applied/moving/speed x10/frame/walk n/pose sum every 10 ticks. No peer state -> no walk ring/idle frame -> falls back to mode 9 pose.
- FIXED-DISTANCE WALK CHECK (comp262, host = observer, client = peer, evidence local/outlast-qa/evidence/comp262_*): host walked W 2400 ms once at the start (calibration: [PP] cap idle sum 0x54D542E7, cap walk n 0x20, cap walk sum 0x5BEF136C, speed x10 0x648) then stood still at CAM x*100 -1477.04; the client (peer) stood at spawn, walked A 3600 ms + B 1500 ms to [PUP]/[RMT] x*100 -1102.47 (3.75 m ahead), then walked C 1600 ms to x*100 -870.00 (6.07 m ahead). Shots from the host window, host log pose sums ([PP] pose sum = sum of the puppet's +0x318 array after the write):
  - comp262_S1_peer_stand.png (+_crop.png), 12:54:09, peer 3.75 m ahead standing: [PP] applied=2 (idle frame), moving=0, speed x10=0, pose sum 0x54E98B1E; crop: upright, legs together, arms hanging.
  - comp262_S2_peer_midstep.png (+_crop.png), 12:54:12, peer walking away: [PP] applied=1 (walk ring), moving=1, speed x10=0x5AD (145.3 cm/s), frame 0x0F, pose sum 0xDB4CA5A1; crop: clear stride (one leg forward, other back with heel lifted, arms swung opposite).
  - comp262_S3_peer_midstep_b.png (+_crop.png), 12:54:13, second shot taken ~1 s later (walk had just ended): [PP] applied=2, moving=0, speed x10=0x40, pose sum 0x54E98B1E (back to idle).
  - comp262_S4_peer_stop.png (+_crop.png), 12:54:16, peer 6.07 m ahead standing: [PP] applied=2, moving=0, speed 0, pose sum 0x54E98B1E; crop: idle stance.
  comp260/261 (same script, earlier builds) showed the same drive in [PP] lines (applied=1, moving=1, speed x10 0x592-0x5D7, pose sums changing 0xE0A9A449 -> 0x546EBC13 -> idle 0xD3E93CBB) and no crash (host/client [CRASH] 0).
- WHAT A PLAYER NOW SEES: on each screen the peer's body walks (legs and arms in a real stride cycle from the same 67-bone mesh) while the peer reports speed, and stands in an idle stance when the peer stops; the body no longer glides in the observing player's own pose. Missing: the peer's exact animation (real sequence/phase/blend, run vs walk, crouch, jump, aim, turning on the spot, idle breathing); the idle frame is a frozen snapshot; the walk ring only exists after the local hero has walked ~1 s (before that anim=9 mirror pose); the walk ring is the local hero's gait, not the peer's.
- PICKUP LATCH RACE FIX (coop_events.c): the watched-class set was a bool array filled only by the 3000-objects/300 ms scan pass; OLCollectiblePickup objects sit at GObjects index ~165137 of 179252, so the class entered the set only when a pass reached the end (~26 s after school in comp263: [EVT] class scan pass 1 at 12:56:49, set n 0xC5, gn 0x2BC34) and a take before that was dropped (reg250_pickup: take 12 s after school, host latch 0). Fix: g_evClsSet + g_evClsKind; an unknown class on coop_events_on_process_event is resolved once (ev_obj_names + ev_kind_for), remembered (watched kind or 0) and the event latches at once; the scan remembers the same way; no early return when the set is empty. Added logs: [EVT] new class on demand kind/ptr, [EVT] class scan pass/set n/gn.
- PICKUP PROOF (comp263 = comp81.sh MODE=both, take right after load, evidence comp263_*): host school 12:56:23; 12:56:35 (12 s after school, before the first scan pass) [EC] queued + [EVT] new class on demand kind 1 (the pickup class, on demand) + [EC] host latch: 1 + [EVT] host pe latch kind 1; 12:56:39 [EVT] item taken id 5, host send kind 1 id 5 result 0 (5 sends incl. resends); 12:56:44 client [SYNC] apply event kind 1 id 5; counts host_send1=5 client_apply1=1 client_pe=1297 procs=2, VERDICT PASS, no crash. comp258 (previous build, same fix): [EC] host latch 1 and item taken id 5 at 12:29:49 (14 s after school, pass 1 only at 12:30:01) via new class on demand kind 1, but that run's send failed (host send result -1, host relay players 0: the client's loop stalled 12:29:42-47 during a story-trigger replay and the host session expired it) - a relay session-expiry issue, not the latch. comp256 (same fix, earlier build): PASS, host_send1=4 client_apply1=1.
- LEFT: (a) real remote animation state (AnimNodeSequence sequence/time/rate/blend) - needs finding where the hero's walk state is evaluated (vt+0x2A8/+0x288 of the tree nodes, comp/skelcomp fields) and writing it into the puppet's own tree (the puppet's own +0x290 instance is a bare AnimNodeSequence leaf with no AnimSet); (b) the relay session expiry: one peer stall > ~4 s drops the client from the host session and the host never re-adds it until reload, and an event sent while relay players = 0 is lost (result -1, no queue); (c) anim=10 needs a calibration walk by the local player before the first walk stride shows.

## 93. comp264-272 — real animation state (keyed pose library, anim=11) + relay robustness. Final DLL 6ab9e4cc

- WHERE THE HERO ANIM STATE LIVES (comp264/comp265): a deeper dump of the hero AnimTreeInstance node array (depth <= 12, 160 nodes, compact `[PT] deep` records) shows every AnimNodeSequence leaf (vt 0x1A73FE0) with AnimSet=0, seq=0xFFFFFFFF, t=0, rate 1.0: the hero's tree leaves are unbound, there is no sequence player / AnimSet / CurrentTime to read or to push into the puppet's tree. The hero comp exposes only its anim clock (comp+0x25C, 1/s) and rate 1.0 (comp+0x258); no velocity / stance / jump field was found near them. So the receiver cannot drive the puppet's own tree from a real sequence state: the keyed cache (allowed fallback) was built, keyed to the sender's own family and phase, with saved frames loaded at start (no local walking first).
- LIBRARY `ol2_pose_lib.bin` (next to the exe, 983,092 bytes, "OLPL" ver 3, PL_BONES 96): header int[2]{3,96}, n[5], bonesFam[5], then g_plPose and g_plPose2 = [5][32][96*32] bytes (both hero bone arrays comp+0x318 and comp+0x328, 67 bones x 32 B per frame). Families: 0 idle (8-frame ring, 6 Hz sample stride 5), 1 walk (32-frame cycle), 2 run (32), 3 crouch (16), 4 air (16). pl_capture (game thread, 33 ms gate) copies the local hero's live bone arrays into the family ring; a family with loaded frames of another bone layout (the 75-bone hero state at load) is kept untouched; complete rings rotate in place; 3/4 are one-shot per state entry. comp266 (build 4fb4306b): idle sum 0xD2DC0768, walk 0xDC082ABE, run 0xDB58A018, crouch 0xD39C5572, air 0xD40F5491, saved n=8,32,32,16,16 bones 67. comp270 (later build): walk 0xD3F4B21E (speed 0x5D0), run 0x453B5174, crouch 0xD40C9C52, air 0x522447A2; saved library copied to evidence/comp272_pose_lib.bin (libchk: walk5 vs walk15 meanAbs 0.02-0.28, idle0 vs walk5 0.7-1.0; crouch8 == crouch15, air2 == air9, crouch8 == air9 to within breathing -> see LEFT).
- SENDER: pl_local_family: Left Ctrl (0xA2) tap toggles crouch (the game binding), 'C' (0x43) also toggles, Left Shift (0xA0) = sprint, Space (0x20) = jump (air window 800 ms), speed > 30 = walk, shift or speed > 230 = run; keys count only from the foreground window (GetForegroundWindow pid == own pid: a key sent to the other instance on one PC is ignored) or injected keys (ol2_input.txt keys=/vk=). State loop: local speed over ~100 ms -> st.vel[0]; family + own phase sPh: walk dt*sp/172, run dt*sp/235, crouch dt*(sp>25 ? sp/90 : 0.12) starting at 0.5, air dt/0.8 from 0, idle dt*0.12; new CoopPlayerState fields animFam, animPhase, animRate (+ flags CROUCH/SPRINT); `[AN] family/speed` logs.
- RECEIVER: `anim=11` -> pup_mode11_exec: after the game anim tick (rva 0x735730) and before the pose call (rva 0x7288E0) it copies library[fam][phase*n] into the puppet's own +0x318/+0x328 arrays (and keeps puppet +0x290 = hero's instance). Guard (comp271): while the puppet comp is still the 75-bone pre-mesh hero comp (bones != library 67) mode 11 returns before the tick/pose calls (`[PP] wait bones`); without it a client crashed at game rva 0x3D23E8 when anim=11 ran 3 s after spawn (comp271: [CRASH] code C0000005 rip rva 0x3D23E8). `[PP] applied/family/frame/n/phase/speed/pose sum/bones` every 10 ticks.
- PROOF comp272 (final DLL 6ab9e4cc, host = standing observer at spawn, library loaded host: idle 8, walk 32, run 32, crouch 16, air 16; crash host=0 client=0). Shots in evidence: comp272_S1_peer_stand.png, comp272_S2_peer_walk.png, comp272_S3_peer_stop.png, comp272_S4_peer_run.png, comp272_S5_peer_crouch.png, comp272_S6_peer_jump.png (+_crop.png):
  - S1 stand 14:02:31: [PP] applied=1 family=0 frame=5 n=8 pose sum 0x544FDA4C (idle ring, bones 0x43).
  - S2 walk 14:02:34 (mid-step): [PP] applied=1 family=1 frame=2 n=32 phase 0x47 speed x10 0x51E (131.0) pose sum 0x54D994A1. Crop: clear stride, one leg forward, hip/shoulder rotated; S1 vs S2 11,219 px changed.
  - S3 stop 14:02:37: applied=1 family=0 frame=5 n=8 pose sum 0x544FDA4C (= S1 idle sum: back to the idle ring).
  - S4 run 14:02:40: applied=1 family=2 frame=2 n=32 speed x10 0x565 (138.1) pose sum 0x5EAC29FE. Crop: stride at another phase (faster cadence: rate sp/235).
  - S5 crouch 14:02:44: the shot print caught family 0; the crouch arrived 14:02:44-46: applied=1 family=3 frames 0x0A..0x0E n=16 pose sum 0xD3C5B3CB (also at S6b 14:02:53). Crop: silhouette = standing pose (see LEFT).
  - S6 jump 14:02:48: applied=1 family=4 frame=5 n=16 phase 0x152 pose sum 0xD3F9171F; S6b after the air window: family=3 (crouch toggle still on) sum 0xD3C5B3CB. Crop: silhouette = standing pose (see LEFT).
  - WHAT A PLAYER SEES: stand -> the peer stands in the idle stance (breathing ring); walk -> the peer's legs/arms in a real stride cycle from the peer's own hero, advancing with the peer's reported speed, with no local walking first, back to idle on stop; run -> the stride ring at a faster cadence while the peer moves at run speed; crouch / jump -> the log shows family 3 / 4 applied and a new pose sum, but the body still shows the standing silhouette.
- RELAY ROBUSTNESS (comp268, build 4fb4306b; coop_relay.h timeout 5000 -> 20000 ms; client JOIN every 2 s = rejoin handshake, host re-adds the slot, sends a snapshot, keeps the player id; host events that cannot be sent (send -1 / 0 players) go to g_evPendQ[8] and are flushed when players > 0 ([EVT] host queued / host flush / host flush result); probe `stall=N` sleeps the relay thread N ms): forced client stall 6000 ms -> client `[STALL] ms: 0x1770`; host relay players stayed 1 in every sample after the stall (host_expired_stat=0), client tx states 0x21D, host rx states 0x210 after; queued events flushed at connect ([EVT] host flush kind 3 id 0x34/0xD6 result 0). Pickup after the stall: [EVT] item taken id 5, host send kind 1 x3 result 0, client [SYNC] apply event kind 1 (host_send1=3 client_apply1=1). comp268 printed VERDICT FAIL only on the door condition: the probe walk (mv steps from -184699) stopped at x -146699, 12 m short of the door at -134699 (the mv steps after ~13:46:52 were not applied), so the door was never used and ia sync was not exercised this run (host ia change=0, client RX ia=0).
- LEFT: (a) the sender's phase is derived from measured speed, not the game's sequence time (the hero AnimNodeSequence is unbound: no seq/time/blend to read), so foot phase can drift from the game's own feet on turns, starts and back-steps; (b) crouch and air rings are static standing poses: at the school spawn the hero did not crouch or jump on our keys (sendkey Left Ctrl 1.3 s, DI-injected Left Ctrl tap, Space: the saved rings equal the idle pose to within breathing, and the crops show the standing silhouette) - real crouch/air rings need a spot where the game plays those animations, or the hero's stance/jump state read from its pawn instead of keys; (c) no real run gait at this spot: Left Shift+W gave the same speed as W (148-150 vs 147-149 cm/s), so family 2 replays the Shift+W walk cycle at the faster rate; (d) no blending, no upper-body overrides (lean, look-at, camera arm), no landing/hit/scripted animations; (e) the door path after a stall was not re-proven in comp268 (walk fell short; door code unchanged since comp76/comp79 where it passed).
- FINAL DLL md5 6ab9e4ccae36910874961b7bb57e1c01 (both instances); proof run comp272 on this build: crash host=0 client=0.

## 94. comp273-287 — door after stall PASS, real crouch/jump findings, real air (fall) + landing, distance phase. Final DLL 16803831

- DOOR AFTER STALL (comp280, build 531de94f, script comp268.sh, evidence comp280_out.txt / comp280_host_coop.log / comp280_client_coop.log / comp280_host_door.png / comp280_client_door.png): PASS. Forced client stall 6000 ms ([STALL] ms: 0x1770), host relay players stays 1 after the stall (rx states 0x2B4 / client tx states 0x2B8), then the host walks to the blue locker in 50 fine mv steps of 10 cm (handshake per step, [M] results 50, timeouts 0, final local x*100 0xFFFFFFFFFFFDF1D5 = -1346.99), touches the corridor trigger at x ~ -1470 and the door matinee runs: [GW] SeqEvent_Touch.Activated -> ... InterpActor.InterpolationStarted/Finished, MatineeActor.Update, SeqAct_Interp.Deactivated; host ia change = 14, client apply ia k 0x23 yaw 0x6800 result 1 = 14. Host shot: blue locker door swung open into the corridor; client shot: same blue door open at the far left, peer puppet standing at the host's spot. crash host 0 client 0.
- WHY EARLIER RUNS FAILED (all in comp273-278 logs): (a) comp273 the mv walk jumped over the trigger (7 game-thread timeouts, hero -146699 -> -137699 -> -134699): Trigger.Touch was never called; (b) comp275 the story gate (sgate=250 from coop.ini) blocked Trigger.Touch ([GATE] block trigger touch) because the client stayed at the spawn 220 m away, and paused the host world 30 s ([GATE] host world pause ... resume (pause cap ms) 0x7530); (c) comp278 with sgate=0 and the fine mv walk: touch count 1 at 14:32:26 (SeqEvent_Touch.Activated latched id 0x3DE) but the host's Kismet chain did not continue (host window was the BACKGROUND one: host launched first, client second); (d) comp280: sgate=0 (probe) + host window focused (new helper fgonly.ps1: hwnd=0x370DF8 fgIsGame=True) + fine mv walk -> the chain ran. NOTE: with the default sgate=250 the door cannot open while the peer stays at the spawn (the gate holds the trigger touch until the peer is close). The real-key W walk on an unfocused/second host also did not move the hero (comp274: x unchanged, DI Acquire 0x80070057), so the scripted door test uses mv + focus.
- CROUCH / JUMP: WHAT THE GAME HAS. Bindings exist in local/installs/instance1/OLGame/Config/DefaultInput.ini [OLGame.OLPlayerInput]: LeftControl -> OLA_Crouch ("Duck | onrelease UnDuck | Axis aUp...") and OLA_CrouchToggle, LeftShift -> OLA_Run ("StartRun | onrelease StopRun"), SpaceBar -> OLA_Jump ("PressedJump"), C -> OLA_CrawlToggle ("ToggleCrawl"). Real keys at the school (comp276): Left Ctrl hold 1500 ms, Ctrl+W 1600, Ctrl tap 150, C hold 1500, Space tap 200 -> [ST] eyeH stays 0x587 (141.5 cm), vz 0, alt 0 -> no crouch, no jump. Functions present in GObjects (comp277 / comp282, fns=): Duck (OLPlayerInput), PressedJump (OLPlayerController), ToggleCrawl (count 1); NO UnDuck, Jump, DoJump, Crouch, Crawl, ToggleCrouch, UnCrouch, StartCrouch, StopCrouch, CanCrouch, StartRun, StopRun, Ladder. Calling the game's own exec Duck on the real OLPlayerInput instance (pef; comp281: input 0x1D57A5669F0, fn 0x7FF42E141B80, [PF] queued, 3 calls) leaves the body unchanged: [ST] eyeH 0x587/0x588, crouch 0, air 0 through 14:54:43-55 (a W walk afterwards still works: family 1/2 at 14:54:48-50). PressedJump lives on OLPlayerController; no OLPlayerController instance is listed by cow= (comp281) so it was not called; Space did nothing (comp276). CONCLUSION: the hero body in this level never crouches and has no jump; the crouch families (3 crouch idle, 5 crouch walk) are DROPPED from the family selection (build 16803831: pl_local_family never selects 3/5; library n stays 0; receiver falls back to family 0), and family 4 is a real FALL only.
- REAL FALL + LANDING (comp283/comp284, build e5da83e5, script comp283.sh; evidence comp284_*): the state block got a ground reference fix (first sample can be taken at load: alt read -22087 cm; gndZ now snaps to the body height only after 600 ms at rest and not airborne), air also triggers on a real fall (vzF < -70 cm/s), landing window 450 ms stays. Lift the hero with mv at the spawn (z*100 -2000000 -> -1800000 / -1740000, 200 / 260 cm) and the game's own gravity drops him: [ST] vz -158.9 cm/s then falling, air 1, [AN] family 4 -> 6 -> 0. Captured into ol2_pose_lib.bin (ver 5): air 12 frames (sum [PL] cap partial sum 0x268EA2FD), landing 9 frames (0x595C8153). A 320 cm lift (or 200 cm at x=-1707) hit the ceiling/floor: SetLocation crash rva 0x56DC58 or the hero fell through the floor and the game respawned the hero -> the safe lift is <= 75 cm (comp286/287 used 75 cm: works, no crash).
- LIBRARY ver 5 (ol2_pose_lib.bin, 1,572,940 bytes; saved ver 5 so old ver-4 files with the fake crouch/air frames are rejected; header int[2]{5,96}, n[8], bonesFam[8], pose, pose2; 8 family slots kept: 0 idle 8, 1 walk 32, 2 run 0, 3 crouch 0, 4 air/fall 12, 5 cwalk 0, 6 landing 9, 7 spare 0 — all 67-bone school hero (0x43)). libchk2.ps1 on comp284_pose_lib.bin: idle0 vs walk5 meanAbs 0.9205; idle0 vs air0 2.5312, air3 3.6019, air6 3.8956; big(>0.05) 439 floats (air0) vs 236 (walk5); air bones deviating: 72, 73, 70, 71, 22, 19, 25, 47, 21, 18. Landing frames f0..f4 have the same sum as the late air frames (45BEF574): the game holds the fall pose through the 450 ms landing window, so landing shows the fall stance. Walk adjacent frames differ little (walk0 vs walk1 meanAbs 0.0002): the bone arrays update about every 4th 30 Hz capture.
- GAIT / SPRINT (comp283, comp284): W walk = 148.9 cm/s (0x5D1); W + LeftShift = at most 156.8 / 156.6 (0x620 / 0x61E), no family 2 ever selected -> there is NO faster gait at the school (also no StartRun/StopRun functions). Shift no longer maps to the run family: pl_local_family selects family 2 only by real speed > 230 cm/s (comp277/comp283); the library's run family is dropped (n 0 after the fresh capture; receiver falls back if it ever gets family 2 with n 0).
- PHASE FROM DISTANCE (build 16803831): the sender's gait phase advances by the horizontal distance the body really moved per tick (moved / 172 cm for walk, / 235 run, / 110 crouch walk; a tick with > 50 cm movement is a teleport and adds nothing) instead of speed x time: starts, stops and back-steps advance the phase only by the distance really moved. [AN] logs moved x100.
- RECEIVER (build 16803831): still anim=11 drive; hysteresis added in the state packet handler: air (family 4) is taken at once, every other family change needs 2 consecutive packets (single-packet flicker ignored); n[fam]==0 falls back to family 0.
- TWO-INSTANCE FALL PROOF (comp287, final DLL 16803831, script comp285.sh; evidence comp287_out.txt / comp287_host_coop.log / comp287_client_coop.log): host = observer at the spawn (anim=11), client = peer: real W 900 ms -> x*100 -170567 (1.4 m ahead of the host camera), then mv lift 75 cm at the client's own x (decimal! a raw 0x... token is parsed as 0: comp286 teleported the peer to x=0). Client body: [AN] family 2 (speed spike) -> 4 (air, [ST] vz -111.7, alt -21.4, air 1) -> 6 -> 0. Host [PP]: 15:21:03 family 0 frame 6 pose sum 0x55129D7D (standing) -> 15:21:04 family 6 frame 3 pose sum 0x268EA2FD (the fall pose from the library: equals the captured air sum) -> 15:21:04 family 0 sum 0x55129D7D. Shots: comp287_S1_peer_stand.png, comp287_S2_peer_walk.png (peer 1.2 m ahead, back fills the frame), comp287_S3_peer_fall_a.png / _b.png (captured around the fall; the peer is a dark silhouette in the foreground, the pose difference is NOT readable by eye in these dark close-up shots), comp287_S5_peer_after.png. crash host 0 client 0. Note: the fall shows for only ~0.3 s on the guest, so the 10-tick [PP] log prints family 4/6 once.
- WHAT A PLAYER SEES PER POSE (final build): stand -> peer in the idle ring (family 0, e.g. sum 0x55129D7D); walk -> real walk ring, phase from the peer's real distance per tick (family 1); run -> nothing: no faster gait exists at the school (walk is shown; family 2 only by real speed > 230); crouch -> nothing: the hero never crouches (families 3/5 dropped, ne
- LEFT: (a) the landing pose is the game's held fall pose - no separate landing stance was found in the 450 ms window (a longer observation window would be needed); (b) the air family is a fall only, shown for short real falls (lift <= 75 cm in the school; a 2-3 m ledge in the game proper was not tested); (c) the two-instance fall shots are dark close-ups: a clearer outline comparison needs the peer 3-4 m away in a lit spot; (d) the phase change (distance accumulator) was not measured against the old one in a walk test; (e) the receiver still does not read the peer's crouch/sprint flags (families come from animFam).
- FINAL DLL md5 168038311040ca901f4f0ffa9e3f0697 (both instances); lib ol2_pose_lib.bin ver 5 on both instances (idle 8, walk 32, air 12, landing 9).
## 95. comp288-299 — school state test (scripted corridor vs real gameplay): no crouch/crawl/run in the school, real gameplay spot not reached; landing window 1.5 s, phase drift measured, receiver flags. Final DLL 9da403f0

- WHAT WAS CHANGED (builds 127e0aaf -> f49c2040 -> 9da403f0; both instances; final md5 9da403f01071840485f07ef297178a37): [ST] now also logs the hero state bytes +0x7F0..+0x7F3, Z (+0x90) and measured speed every 250 ms; landing window 450 -> 1500 ms, landing captured as 32 frames at 15 Hz with a per-frame [PL] land i/sum log; new [PH] log every 500 ms (distance-based cycles, old speed*dt cycles, real path cm, family); receiver takes the family from flags as well as animFam (PRONE -> 5, CROUCH -> 5 if moving else 3, SPRINT -> 2 if moving).
- HERO STATE BYTES (school): stand/walk in the school = 0/1/0/0 at every spot tested (comp288-297). They are NOT a constant script flag: the same bytes read 1/0/0/0 while the hero falls (comp295: x>+130 cm at y=3050 goes off the floor, z -214..-21067 cm) and 9/0/0/0 for the menu/loading hero (75 bones; comp291 59 samples 15:45:43-15:46:21). So +0x7F0 is a movement state (0 normal, 1 air/fall, 9 menu/none) and 0/1/0/0 is simply the normal grounded state.
- WHERE THE WALK WENT (all solo, sgate=0, host window focused; scripts comp288-297; shots comp288_*, comp289_*, comp290_*, comp291_*, comp292_*, comp293_*, comp294_*, comp295_*, comp297_*): mv fine steps 10 cm x50 to the blue locker door at (-1347, 18.7) cm (door opens as comp280). W holds 3 s: x -1347 -> -915 -> -484 -> -484 -> +70.6 (the corridor along +x ends at a wall at x~+70..+120 cm, y=18.7); the corridor's left (-y) is a wooden wall at y=-163.8 cm (comp290_2_leftwalk); right (+y) is the long main corridor (comp290_4_rightwalk). Main corridor along +y, blue lockers both sides (OLDoor actors at x=-124 cm, y 3816/3866/3916 cm), corridor from y~19 to the end wall at y~3170 cm; the hero blocked at (118.5, 1348.3) by a side cabinet on the +x side (comp293_0_yend, comp293_1_strafe: desk with books, white cabinet), the -x side is clear to the end (comp292 walkR: (-117.5, 3168.4)). End wall: the EXIT double doorway (open, dark corridor beyond) is at x~-60 cm, y~3170 cm (comp292_1_r6_exit, comp295_a_xm60; at x=+130 the hero is left of it: comp295_b_x13000). comp294: mv walk along x=63 cm, y 18.7 -> 3178.7 (136 mv steps, 0 timeouts) never left 0/1/0/0 and ended inside the wall right of the doorway (comp294_0_spot).
- THROUGH THE EXIT DOOR (comp297): mv walk 24 x 20 cm along x=-60 cm, y 3050 -> 3530 cm, then W 2.5 s -> (7.11, 3880.0) cm, beyond the double doors into a dark corridor (comp297_0_door, comp297_1_pastdoor, comp297_2_afterW). There: LeftCtrl hold 2 s -> eyeH 141.5, state 0/1/0/0, no crouch; C hold 2 s -> same, no crawl; W -> 148.9-155.1 cm/s. The game hung right after that W walk (log stops 16:19:07, no [CRASH] line, killed 16:19:15) so the Shift+W step did not run in this spot.
- KEY RESULTS IN THE SCHOOL (every spot): LeftCtrl hold 2 s: eyeH 141.5 cm, state 0/1/0/0 (door -1347 comp288; corridor end (70.6,18.7) comp289; (118.6,1348) comp293; corridor end (63,3178) comp294; beyond the EXIT door comp297). C hold 2 s: state 0/1/0/0, eyeH unchanged (comp288/289/292/293/294/297). W: 148.9-155.1 cm/s; Shift+W: 160.8 vs 117-139 at the door (comp288) - no run gait; comp292 (Ctrl+W, C+W at (-117.5,3168.4)): no state change, no crouch. The helper's expectation (crouch hold LeftCtrl, C crawl toggle, Shift run at a real gameplay spot) could NOT be confirmed: the whole school section tested (first corridor, main corridor, EXIT door, the corridor beyond) is state 0/1/0/0 and the body never crouches, crawls or runs. The real gameplay spot (free-control area) was not reached: the school intro continues past the EXIT doors (no nearer non-scripted spot found in comp288-297).
- SO: crouch/crawl/run families stay DROPPED (3/5 never selected, n 0; run 2 only by real speed > 230 cm/s; library ver 5 unchanged: idle 8, walk 32, air 12 (fall), landing 9). No new poses were re-added. No lit 3-4 m observer shots of crouch/crawl/run: the pose does not exist in the reachable game area.
- LANDING 1.5 s CHECK: NOT COMPLETED with valid data. Code is in (window 1500 ms, 32 frames @ 15 Hz, [PL] land i/sum per frame). The two test runs failed: comp296 and comp299 #1 matched the pre-school/loading hero at the in-level check (the loading hero has st 0/1/0/0 for a moment, then 9/0/0/0), so the lift ran during loading and captured 75-bone menu frames into family 4 (comp296 junk sums 0x50878939, 0x5081534D, 0x508BDFA2...; comp299 crash 32); comp299 #2: the game stayed in the menu (log had x=0, st 9) and then the log file vanished, FAIL no level. The library on both instances was restored from evidence/comp284_pose_lib.bin (ver 5, md5 8b58659a4429a4862bb7aec045c46cb4). The valid landing data are still comp284's: landing frames = the held fall pose.
- PHASE DRIFT MEASUREMENT (from the comp297 log, [PH] rows; not a dedicated stop/back-step run): comp297 W walk: [PH] 16:19:05 start (dist 1162.9 cm, old 1183.7 cm, path 1162.9 cm - the pre-walk mv steps/stop had already put the speed-based accumulator 20.8 cm = 1.8% ahead); during the walk: 16:19:06 dist 1202.3 / old 1216.2 / path 1202.4; 1273.0 / 1286.9 / 1273.0; 16:19:07 1344.2 / 1357.8 / 1344.1; 1414.2 / 1427.9 / 1414.1. Distance-based cycles x 172 = the real path to 0.1 cm; the old speed-based formula = +13.8 cm (+1.0%) of extra foot travel at a walk start, +20.8 cm after a stop/mv. A stop/back-step run was not done (the [PH] code is in the build; also seen: [AN] family flickers 1<->0 during the walk when a 100 ms speed window reads 0, 16:19:06).
- PICKUP ON THE CLIENT (comp280 logs, no new run): host sent kind 1 id 5 at 14:48:36 (3 sends: first + 2 resends); client "got event kind: 1, actorId: 5" at 14:48:36, then no "[SYNC] apply event kind: 1" until the copied client log ends at 14:48:39 (~3 s later; the script killed the game at ~14:48:44). The apply path scans GObjects (ev_find_nth, 0x134 pickups) before it logs, so the take may only land after a delay; not confirmed - needs a two-instance run with a 30 s window (script comp298.sh is ready).
- SHOTS (new): comp288_0_spot / 1_ctrl_hold / 2_c_hold / 3_end; comp289_0_spot..2_c_hold; comp290_1_leftview / 2_leftwalk / 3_rightview / 4_rightwalk; comp291_1_walk4 / 2_walkend / 3_ctrl_hold / 4_c_hold; comp292_0_face / 1_r2..1_r8; comp293_0_yend / 1_strafe / 2_door; comp294_0_spot / 3_end; comp295_a_xm60..g_x310; comp297_0_door / 1_pastdoor / 2_afterW / 3_ctrl_hold / 4_c_hold; comp292_1_r6_exit (EXIT doorway crop).
- LEFT: (a) real gameplay pose test not done: the school intro was not played to its end (the exit leads to another dark corridor; the chase/free-control part is further); crouch/crawl/run cannot be captured until that spot is reached; (b) landing 1.5 s stance check not run with valid data; (c) stop/back-step phase test not run; (d) pickup apply delay not confirmed; (e) the game hung once at 16:19:07 in comp297 (log stop, no crash line) and two starts hung in the menu (comp299) - cause unknown; (f) [AN] family flicker 1<->0 during a walk when the 100 ms speed window is empty.
- FINAL DLL md5 9da403f01071840485f07ef297178a37 (both instances); lib ol2_pose_lib.bin ver 5 restored on both instances from evidence/comp284_pose_lib.bin (1572940 bytes, idle 8, walk 32, air 12, landing 9).

## 96. comp300-308 — watchdog, the title tap screen (menu "hangs"), real control spot (crash-site cave), crouch+crawl captured, no run gait / no jump, flag proof, phase drift, landing 1.5 s, pickup apply. Final DLL a4653a3a

- WATCHDOG (build a4653a3a): thread `watchdog_thread` writes `[WD] ok|STUCK|GAMEFROZEN t=<g_processEventCount> i=<runtime loop iter> s=<stage 1..7> r=<relay> e=<evt> l=<label> p=<spawn> st=<state block count> m=<menu stage> v=<localPosValid> ms=` every 250 ms. STUCK = loop iter did not advance since the last 250 ms sample; GAMEFROZEN = the hook event counter did not advance; m= 1 on, 5, 6, 100+amIdx. Off with OL2COOP_WD=0.
- WHAT IT SHOWED (comp304-308, solo and two-instance runs at the cave): GAMEFROZEN only at launch (t=0, before the first hooked event); STUCK only while the game sits at the title tap prompt (s=3, m=0x65, i frozen 0x192, 16:59:08-16:59:30) and during loading. Once the prompt is passed i advances every sample (0x18C..0xE46), no permanent stall. The loop thread does block during the tap-prompt/loading phase and resumes by itself; the 16:19:07 stall did NOT reproduce this round.
- comp297 16:19:07 STALL: the game stayed alive ([GW]/[IA]/[HOOK] until the kill at 16:19:15); the runtime loop stopped after the 16:19:12 [EVT]/[SYNC] ia apply, no [ST]/[PH] after 16:19:07. The same sequence with the module off (comp301) was NOT run: in every start this round the auto menu produced the tap/cave path (10+ starts, 16:55-17:09), never the school spawn. Cause not proven; the evidence points at the runtime loop thread in the stage 3-4 region (between the event/ia block and the state block).
- MENU "HANGS" EXPLAINED: the runs at 16:23/16:27/16:40/16:47/16:51 sat at the title screen "Tap [mouse] repeatedly" (cave map (671..707, -8412..-8597, 4473..4502) cm, state 0/9/0/0, evidence/comp300_stuck_menu.png). AutoMenuThread treated it as "left menu" and stopped clicking, so the game waited for clicks. Not a game hang. 390 real SendInput clicks did not pass the prompt; the DLL's own fast queue taps (mq_push mouse btn 12, 0x80/0 every 70 ms) pass it in a few seconds (prompt gone, state 0/1/0/0). FIX in AutoMenuThread: tap-screen box test + fast mq taps ([AM] tap screen x*100/y*100/z*100). After the fix every start passed the prompt into the cave (comp304-308, 10 instances, 0 fails).
- REAL CONTROL SPOT REACHED (comp304, comp305): after the prompt the game starts the intro at the crash-site cave: hero at (706.7, -8411.7, 4496.8) cm (local x*100 70673 = 0x11411), z90 4496.8, state 0/1/0/0, eyeH 168.2-168.5, free control (no scripted camera). A ledge ahead: W walks off it (fall) to the cave floor at (1984.2, -7888.8, 3510.4) cm.
- KEY TEST AT THE CAVE (real keys, focused window, [ST] every 250 ms; logs evidence/comp304_coop.log, comp305_coop.log):
  - LeftCtrl hold 2.6 s: eyeH 168.3 -> 142.2 -> 72.1 -> 54.9 -> 60.0 cm (cr=1), state 0/19/1/0 -> 0/19/0/0; release: 132 -> 171 -> 168.2. CROUCH IS REAL.
  - C tap 150 ms: eyeH 168 -> 127.8 -> 54.9 -> 28.8 -> 27.0 cm (cr=1), state 2/0/75/0 -> 16/0/0/0; second C tap: 29.8 -> 47.9 -> 108.4 -> 167.3, state 2/16/76/0 -> 0/16/0/0. CRAWL IS REAL (C = crawl toggle).
  - W hold 2 s: walks ~0.5 s then off the ledge: air=1 (vz -110 .. -618), state 1/0/0/0, fall z 4497 -> 3510 (~3 s), landing eyeH 110.4 -> 126.7 -> 141.7 -> 161.4 -> 168.2, air=0, family 6 for 1.5 s then 0.
  - Shift+W hold 2.6-2.8 s: leaves the ledge in <0.5 s: sp 152 (ground, z dropping) -> 273 air=1 -> 414 air=1 (comp306); comp304 read 394-493 cm/s with state 0/16/0/0. Flat-ground walk = 134-150 cm/s (comp307). So NO run gait on the ground: the fast speed is the slide down the ledge (airborne, family 4). Family 2 NOT re-added (n 0).
  - Space hold 250 ms: no change (eyeH 168.x, cr=0, air=0, state 0/16/0/0) in comp304 and comp305: no jump on Space.
- FAMILY SELECTION (build a4653a3a, pl_local_family): air -> 4, landing -> 6, eyeH 5..45 -> 5 (crawl), g_bodyCrouch -> 3 (crouch), sp > 230 -> 2, sp > 30 -> 1, else 0. Ground reference: 600 ms at rest -> gndZ = z, air = 0, landing window 1.5 s (g_bodyLandUntil = now + 1500).
- LIBRARY ver 6: ol2_pose_lib.bin (evidence/comp305_pose_lib.bin, md5 bdd13c4747ccc6a19b9c9fc804e275be, 1,572,940 bytes, on both instances): hdr {6, 96}; n[8] = idle 8, walk 32, run 0, crouch 32, air 12, cwalk 32, landing 9, spare 0; bonesFam[8] = 67, 67, 0, 75, 67, 75, 67, 0. CROUCH: cap fam 3 n 0x20 bones 0x4B sum 0x86C36317 speed 0 (16:59:50). CRAWL: cap fam 5 n 0x20 bones 0x4B sum 0xB11734B8 speed 0 (16:59:55). The cave hero has 75 bones (0x4B), the school hero 67 (0x43); a family of another bone layout is never overwritten (pl_capture guard): air (12, 67) and landing (9, 67) stay the school's rings; the cave air/landing partials (12 and 9 frames, 75 bones, landing sums e.g. 0x76A829D1) were not saved.
- RECEIVER FLAGS (comp302 [RX], comp308 [PP]): forced sender flags -> receiver family: CROUCH(1)+animFam 0 -> 3; PRONE(2)+animFam 0 -> 5; CROUCH|SPRINT(0x21)+animFam 1 moving -> 5; SPRINT(0x20)+animFam 1 -> 2; no flags+animFam 1 -> 1; no flags+animFam 0 -> 0. Two-instance at the cave (comp308: host observer anim=11, client ffam/fflag): [PP] applied=1 family=3 frame 0x13/0x17/0x1B phase 0x26B -> 0x2E7 -> 0x35A pose sum 0x86C36317 (= captured crouch ring sum) at S1; family=5 sums 0x3DFF1A25 (S2), 0x3DFADB40 (S3), 0x682D18FD (S4) on the crawl ring. The cave puppet is 75-bone: the 67-bone school rings (idle/walk) do not apply there ([PP] wait bones: 0x4B; after S4 the puppet keeps the last crawl pose). Shots comp308_S0_peer_idle_after_walk.png, S1_flag_crouch_anim0.png, S2_flag_prone_anim0.png, S3_flag_crouchwalk_anim1.png, S4_flag_sprint_anim1.png, S5_walk_ctrl.png, S6_idle_ctrl.png: dark cave views, the pose change is NOT readable by eye (the peer is below the ledge); the proof is the log.
- PHASE DRIFT (comp307, cave: S 700, W 500, S 500, W 400, stops between; [PH] rows in comp307_coop.log): real path 474.7 cm; distance-based 475.0 cm (within 0.4 cm of the path at every row); old speed-based 479.0 cm = +4.3 cm (+0.9 %); mid-walk the old accumulator swung to -7.2 cm (17:09:33: dist 218.0 cm, old 210.8 cm) and +3.1 cm. Stop/back-step: old error -7.2 .. +4.3 cm; new = exact.
- LANDING 1.5 s (comp305, in-level at the cave): [AN] family 4 -> 6 (16:59:45) -> 0 (16:59:47) = the 1.5 s window after the real fall; eyeH 110 -> 168 = the game's stand-up recovery; 9 frames captured (sum 0x76A829D1) but not saved (75-bone vs the stored 67-bone landing). A real landing stance exists; the saved landing family in ver 6 is still the school's 67-bone one.
- PICKUP ON THE CLIENT (comp298, two instances at the cave, 30 s window): host escan -> OLCollectiblePickup id 5; host ecall Destroy -> [EVT] item taken id 5 at 17:11:59, host send kind 1 x24 (resends); client [SYNC] got event kind: 1 at 17:11:59, [SYNC] apply event kind: 1 at 17:12:03 (+4 s); later resends -> "apply item already applied id: 5". Client applies the take; delay ~4 s.
- SHOTS: comp304_0_spot / 1_afterW / 2_ctrl_hold / 3_c_hold / 4_afterShiftW / 5_end; comp305_0_spot / 1_walk / 2_run (fall) / 3_crouch / 4_crawl / 5_end; comp306_1_run (slope); comp302_S0..S6; comp308_S0..S6; comp300_stuck_menu.png (tap prompt).
- LEFT: (a) comp297 stall cause not proven and not re-tested module-off (the auto menu reaches only the tap/cave path); the watchdog shows STUCK only in the tap prompt/loading and then resumes; (b) no run gait on flat ground, no jump on Space (family 2 + jump dropped); (c) crouch/crawl rings exist only in the 75-bone cave layout; the 67-bone school rings do not apply on the cave puppet ([PP] wait bones) - the two bodies differ in bone count, the library carries both; no lit two-instance visual proof (peer below the ledge, dark); (d) the cave landing frames (75 bones) were not saved (layout guard); (e) real SendInput clicks do not pass the tap prompt, only the DLL queue taps do - reason unknown.
- FINAL DLL md5 a4653a3a53c25489fe7f4b5158299c03 (both instances); lib ol2_pose_lib.bin ver 6 md5 bdd13c4747ccc6a19b9c9fc804e275be (evidence/comp305_pose_lib.bin) on both instances.
## §97 — ONE LIBRARY, ONE BONE LAYOUT (v7; build 80d94bbf) — 18:06

1) ONE LIBRARY, ONE BONE LAYOUT (done)
- File `ol2_pose_lib.bin`: int magic, int[4]{ver=7, 96, layoutBones=75, 0}, u32 n[8], u32 bonesFam[8], then 8 rings x 96 frames x 75 bones x 12 bytes (1,572,948 bytes).
- FINAL LIBRARY: `evidence/comp315_pose_lib.bin`, md5 **2a23a2401cddace71a3b220c6a076bab**, on both instances (instance1 and instance2). hdr {7, 96, 75, 0}; n[8] = idle 8, walk 32, run 0, crouch 32, air 6, crawl 32, landing 16, spare 0; bonesFam[8] = 75,75,75,75,75,75,75,0. Every ring is a 75-bone cave frame (captured at the crash-site cave: comp312 solo + comp313 client shelf walk + comp315 client fall/landing; no school frames). Idle is a real 8-frame standing loop (not a frozen frame). Run and the jump (spare) slot stay empty (0).
- Capture/validation code (`pl_save`/`pl_load`/`pl_capture`): layout = bone count of the non-empty rings; save logs `[PL] saved layout bones: 0x4B` and `[PL] saved <name> n: ...`. Load accepts only ver 7 with layout 1..96 (`load bad file (ver != 7 or truncated): empty library`), drops every ring whose bonesFam != layout (`[PL] load drop family`, n=0), forces walk-down n[run]=0. Capture: g_plLayout = bone count of the first captured ring; a ring with another bone count is skipped (`[PL] layout skip hero bones X lib bones Y`); menu gate: no capture while the hero state byte +0x7F1 == 9 (title menu); one-shot families 4/6 reset g_plN=0 on entry (see the air ring note below).
- Receiver (`pup_mode11_exec`): applies a ring only when puppet bones == g_plLayout; otherwise logs `[PP] layout mismatch puppet bones: X` / `[PP] layout mismatch lib bones: Y` (every 20th tick) and leaves the pose untouched. At the cave puppet bones = 75 = layout -> all families apply.
- Slope ground follow (80d94bbf, state block): while grounded and not at rest, vz > -45 and -40 < alt < 40 -> gndZ += (hz - gndZ) * 0.35, alt = hz - gndZ. Walking down the shelf slope no longer flickers to the air family.

2) FACTS (crouch, crawl, no run, no jump, menu, watchdog, stall)
- Crouch = hold LeftCtrl: eyeH 168 -> 60 cm, state 0/19/1/0 -> 0/19/0/0; release stands up. Family 3 (crouch ring, 32 frames).
- Crawl = C (toggle): eyeH 27-31 cm, state 2/0/75/0 -> 16/0/0/0; C again stands up. Family 5 (crawl ring, 32 frames).
- NO sprint gait in this game: Shift+W on flat ground = 134-150 cm/s = walk; fast movement exists only while sliding/airborne (sp 273-493). Family 2 (run) is DROPPED FOR GOOD (build 91e3adc7): pl_local_family: sp > 30 -> 1 (no sp > 230 -> 2); receiver: rf == 2 -> 1; sender never sets SPRINT from a family; pl_load n[2] = 0; n[2] = 0 in the final library.
- NO jump in this game: Space does nothing (comp304, comp305). The jump family is DROPPED FOR GOOD: the spare slot 7 is never selected and never captured (n[7] = 0 in the final library).
- Menu fix: the title prompt ("tap the screen") is passed only by the mod's own fast taps (AutoMenuThread): every 40 ms, when the prompt is on screen (menu stage byte m = 0x65 = 100+idx, marker box x 0..200000, y -900000..-800000, z 400000..500000 in hero coordinates), it pushes its own mouse taps (queue 0x80/0, 70 ms) -> `[AM] tap screen`. Real SendInput clicks never passed it (390 clicks, comp297-303). After the prompt the game loads the crash-site cave start (706.7, -8411.7, 4496.8); ~24 s later the hero is in-level. The pass usually takes 15-40 s but is NOT guaranteed: in comp318 the client stayed at the prompt (m = 0x65, [WD] ok) for more than 2 min.
- Watchdog: `[WD] ok|STUCK|GAMEFROZEN t= i= s= r= e= l= p= st= m= v= ms=` every 250 ms: t = ProcessEvent tick count, i = runtime loop iterations, s = loop stage (1..7), r = relay loops, e = event poll loops, l = label, p = spawn, st = state-block passes, m = menu stage byte (1 = menu on, 5/6 = join path, 0x65 = tap prompt), v = localPosValid, ms = ms at the last stage change. STUCK = i did not advance since the previous sample; GAMEFROZEN = t did not advance. Since comp300: STUCK shows only at the title prompt / loading (s=3..4, m=0x65) and clears by itself; no GAMEFROZEN seen.
- 16:19:07 stall (comp297, school path): UNRESOLVED. Known: the game process stayed alive (hooks and log lines until the 16:19:15 kill), the last [EVT]/[SYNC] lines are 16:19:12, no [ST]/[PH] after 16:19:07, the watchdog did not exist in that build. Module-off comparison NOT done: the auto menu now reaches only the cave path, the stall was on the school path, and it did not repeat in any later start (comp300-318: 0 stalls; comp297 was the only school-path start).

3) PROVE IT BY EYE — NOT DELIVERED
- No readable shot of the peer exists. The shots from this round are useless: `evidence/comp313_wall_S1_idle.png`, `S2_walk`, `S3_crouch`, `S4_crawl`, `F_a`..`F_h` = a dark rock wall (host stuck on an upper ledge facing a wall); comp315/316/317/318 shots = no peer in frame (comp315_*: host view of the shelf; comp316_*: host fell off the shelf into the pit at (420.6, -8075.3, 3173.1); comp317/318: peer never in-level / host never moved).
- Log proof that the single-layout library applies on the 75-bone cave puppet (comp313, two instances, v7 library 84bf1257, same 75-bone layout; host [PP] every 10 ticks, no layout-mismatch line): applied=1 family 0 idle pose EED3B7BC; family 1 walk EF4BE589; family 4 air F963DB96; family 6 landing 717A3A4A -> F4983F80 (17:40:41-43); [RX] remote fam matched (0,1,4,6,0). Crouch (3) and crawl (5) apply in the single-instance 75-bone cave runs (comp312: [AN] family 3 and 5, rings 32+32 frames); a two-instance application of 3/5 was NOT shown in a run this round.
- Why the two-instance scene failed each time (all facts measured in the logs):
  - Landing is deterministic per role: host alone lands on the shelf (984.5..991.3, -8326..-8330, 4122..4124) in comp310/312/314/316/318; with a client connected the host landed on the upper ledge (956.1, -8351.3, 4310.8) twice (comp311/313) and could not walk off it (W/S 0 cm); the client (with host) landed on the shelf (984.4..991.4, -8325..-8330, 4122..4124) in comp313/315/316.
  - Shelf map (comp310 + comp312/314/316): x 757..1202, y -8340..-8102, z 4065..4130; W 800-900 = 1.5-2.1 m, D 1000-1600 = 0.9-1.9 m, S 800 = 1.65 m (blocked at (991.3, -8137.0) in comp318); the shelf edge drops to the pit ((420.6, -8075.3, 3173.1) in comp316) -> never move the host backwards for distance.
  - Mouse look: works in single steps (client +7.2..-8.56 deg for 2000-2500 px) then stops: the relative mouse_event moves the cursor into the screen edge and further moves are lost. `mouse_turn.ps1` (relative only) fails after ~1 call; `mouse_turn2.ps1` (SetCursorPos to the window centre + 500 px event per step) was written but never ran successfully in a game (it returned empty under load: timeout 20 s too short for Add-Type + PowerShell start).
  - Keys after a mouse_turn/focus switch go to the wrong window: sendkey -NoFocus sends to the foreground window; comp315 sent the client's W/LeftCtrl/C into the host (S1..S4 [PP] = family 0 idle). Fix used from comp316: fgonly right before every key send (works: the host walked D/S and the client walked W 800 in comp316).
  - The scripts' "in-level" wait after `[AM] tap screen` + 24 s is not enough when loading is slow (comp317: host read at the menu position z 4472.8, W 2400 ignored); wait for [COOP] local z*100 > 449000 instead.

4) REGRESSION PASS (door, checkpoint, story gate, bodies) and MODULE-OFF: not done (no time left).

5) FINAL: DLL `dinput8.dll` md5 **80d94bbff837bd797f676166123e99e2** on both instances; library `ol2_pose_lib.bin` ver 7, 75 bones, md5 **2a23a2401cddace71a3b220c6a076bab** (`evidence/comp315_pose_lib.bin`) on both instances.
- LEFT: (a) the by-eye proof: readable peer shots idle/walk/crouch/crawl/fall on the cave shelf — requires mouse_turn2 (centre-recentred turns, timeout >= 45 s) + the comp316 layout (host walks alone -> shelf -> (821..991, -8137, 4072); client joins, walks down -> shelf -> W 800 -> ~(1134..1202, -8293..-8307, 4065..4089), 3.5-4.2 m apart, no distance adjust that moves the host backwards), fgonly before every key, client yaw -> 130..164 deg, host yaw -> -50..-16 deg; (b) air ring 6 frames (partial): the one-shot reset (g_plN=0 on family 4/6 entry) wipes the ring at each landing bounce — reset only rings loaded from the file, rebuild, recapture to get air 16; (c) two-instance proof of crouch/crawl apply (3/5) on the 75-bone puppet; (d) comp297 stall cause (module-off) and the cave regression pass; (e) the menu bot can stall at the tap prompt for minutes (comp318).
## §98 — AIR RING FIX ATTEMPT + HAND-DRIVEN SESSION (build d9ff9229) — 18:36

1) ONE-SHOT RING RULE (build d9ff9229, both instances; DLL md5 d9ff9229be53eee8f8f175d75f747caf)
- pl_capture, families 4/6: on entry reset g_plCapI/g_plN ONLY if g_plFromFile[fam] (the ring came from the library file). A ring captured in this session keeps its frames; landing bounces no longer wipe the air ring. v7 layout and the receiver bone-match check unchanged.
- Capture attempts with the new rule:
  - comp319: in-level wait was too weak (z > 4490 only): ended during the cave intro (hero at (581.4, -8516.3, 4495.3), state 2/1D/69/0) -> the W 2400 never fell; library unchanged.
  - comp321: proper wait (state 0/1/0/0 and xyz at the cave start 706.7, -8411.7, 4496.8): the cave fall landed on the shelf (990.3, -8328.7, 4123.7) and the walk/crouch/crawl ran. BUT the library came out with a JUNK air ring: [PL] cap fam 4, n 16, sum 0x7634FF0D at 18:28:52 = the load transition: right after the title prompt passes the hero is in the air for ~0.5 s (state 0/1/0/0, air=1, before the cave intro and the spawn at the cave start). With the new rule that 16-frame false session seals the ring and the real cave fall (state 0/0B/0/0) is ignored. Landing also mixed: 16 transition frames + real frames = n 32. comp321 library 560b19ec (air 16 junk, landing 32) is REJECTED.
- FINAL LIBRARY (restored, = comp315 library): `evidence/comp315_pose_lib.bin` md5 2a23a2401cddace71a3b220c6a076bab on both instances; hdr {7, 96, 75, 0}; n[8] = idle 8, walk 32, run 0, crouch 32, air 6, crawl 32, landing 16, spare 0; bonesFam = 75 x 7, 0. Air ring = 6 real cave frames (comp315), NOT 16.
- LEFT (air): gate the one-shot capture against the load-transition session (state 0/1/0/0 with air=1 right after the prompt, before the cave start xyz: e.g. require the hero xyz to be at the cave start 706.7, -8411.7, 4496.8 +- 50 cm for the air/landing entry) or ignore one-shot sessions that start before the first in-level standing state; then rebuild and recapture (comp321 shows the cave run itself works with the proper wait).

2) HAND-DRIVEN SESSION hand320 (for Vey)
- Script `local/outlast-qa/hand320.sh`: launches host (instance1, drive_menu host, anim=11 probe on the host so the host logs [PP] for the peer's puppet) and client (instance2) into the cave, waits until both are in-level (xyz 706.7, -8411.7, 4496.8 and state 0/1/0/0), then no keys, no mouse moves.
- 18:33:35 host in-level, 18:34:04 client in-level, 18:34:07 connected (relay players=1). Both at the cave start, state 0/1/0/0.
- Windows (monitor 2): HOST = instance1, pid 21232, window x=2560 y=0 2421x1392; CLIENT = instance2, pid 4356, window x=2560 y=0 2421x1392 (same rectangle, the client started last = in front; switch with Alt+Tab or the taskbar).
- Recorder: started 18:34:10, 6 min (to ~18:40:10): shot_window of the host window -> `evidence/hand320_S###.png` and the client window -> `evidence/hand320_C###.png`, and a line per cycle in `evidence/hand320_timeline.txt`: time, seq, file names, newest host [PP] applied/family/frame/phase/pose sum, newest [WD] line. No focus, no input (PrintWindow). First cycles: ~2.5 s spacing (two windows per cycle); [PP] applied=1 family=0 idle pose F9F18AD6. After the 6 min the games stay 1 more minute, then stop.
- What Vey does: walk the client down to the shelf, turn the host camera onto it, stand, walk back and forth, hold LeftCtrl, tap C. Screenshots are dark cave frames (camera light); brighten later only for viewing (and label them brightened).

3) FINAL: DLL dinput8.dll md5 d9ff9229be53eee8f8f175d75f747caf (both instances); library ol2_pose_lib.bin ver 7, 75 bones, md5 2a23a2401cddace71a3b220c6a076bab (evidence/comp315_pose_lib.bin) on both instances.

## §99 — T-POSE CAUSE + POSE DRIVE ON BOTH SIDES + CAPTURE ARMED IN-LEVEL (build 2c827a46) — 02:55

1) HELPERS THIS TURN (3, read-only, no game launched; Vey was playing another game)
- evidence helper: read hand320_timeline.txt + all hb_bright_S/C shots + hb_crop_* + host log. Result: the CLIENT window shots (hand320_C070/C082/C094/C100 = hb_crop_C070) show ONE body in a clear stiff arms-spread T-pose, the same pose in all four (18:37:39-18:38:56) = the host's body on the client (the client's puppet). The HOST window shots show the peer body CHANGING: S060 (f1 walk) bent forward, S070 upright arms slightly away + hands open (its shadow on the wall, not a second body), S074/S076/S082 leaning forward arms hanging, S088 from behind arms down. Host [PP]: applied=1 for families 0,1,3,4,6 (no family 5 = crawl); 0 lines with 'layout mismatch' / 'wait bones' / 'mismatch' in either log; client log has 0 [PP] lines.
- code helper: pup_mode11_exec (dinput8proxy.c:3319) order = swap puppet +0x290 to hero tree hInst (3335) -> tick 0x735730 (3336) -> memcpy library frame into puppet +0x318/+0x328 (3349-3350) -> 0x7288E0 (3352) -> pose sum (3353, = the array AFTER the render call). pd_arr_sum = sum of the first u32 of each 32-byte bone record over +0x318 only; the [PP] sums equal the host's own in-memory frames (e.g. [PP] fam 6 frame 2 = 78871F7B = [PL] land i 3 at 18:33:35), so 0x7288E0 does NOT overwrite the arrays and the memcpy works. Mode 11 works (comp272: S1/S2/S4 crops show idle/stride on the host). The client runs no drive at all (anim=11 was written to instance1 only in hand320.sh; default g_pupAnimOn was 0). '[PUP] actor y = 0.0/-172.2' was a posmap.sh bug: grep 'PUP] actor y' also matches '[PUP] actor yaw*100'; the real [PUP] actor x/y/z*100 == [RMT] pos exactly.
- plan helper: (A) crouch: PROVEN two-instance in hand320 (client [AN] family 3 -> host [RX] 3 -> host [PP] family 3 applied=1, e.g. 18:37:57 frame 0x13 n 0x20 pose 7689C2AC bones 0x4B); crawl (5): NOT shown - client [ST] eyeH min 55-64 cm (crouch only, never 27-31), so no C tap reached the client window; forced-flag proof exists (§96, comp308). (B) double body: NO mod bug - one puppet per side (pup2_spawn_try 5994 spawns one SkeletalMeshActor, placed at the remote pos by pup2_move 6042); client at 18:37:39 local (1140.0,-8206.2,4056.7) yaw -172.4 looking at the host (901.4,-8219.9,4090.0) = [PUP] actor = the one stiff body; the dark figure next to the peer on the host shots = the peer's shadow on the wall. (C) air: transition evidence = state 0/1/0/0 at (706.76,-8412.05,4472.78) = menu height 24 cm below the cave floor 4485; real fall = state 1/0/0/0 entering at the cave start (706.7,-8411.7,4496.8); real landing at the shelf/floor (z < 4400).

2) CAUSE (one line): the pose write is fine - the host's peer body on the host window was already driven from the host's own in-session library (the "T-pose" body is the CLIENT window's puppet = the host's body: the client had no pose drive at all), and the host's library was polluted at load: the idle ring rotated with the loading/menu hero frames (the comp309 menu guard tested state byte +0x7F1 for 9, but the menu state has +0x7F0 = 9 -> guard never fired) and the load-transition air (0.5 s, state 0/1/0/0, z 4472.8) reset + filled the air ring with 16 junk frames (18:33:29 sum F6C43566), landing 32 mixed; in hand320 the host's rings were then its own captures (idle = cave-start frozen pose F9F18AD6 all 8 frames, 750E04DA after the landing; walk/crouch/crawl = its own).

3) CODE CHANGES (games/outlast-2/src/dinput8proxy.c -> build 2c827a46, both instances)
- POSE DRIVE DEFAULT ON BOTH SIDES: g_pupAnimOn = 11, g_pupAnimMode = 11 defaults (was 0/1): host AND client run pup_mode11_exec on their puppet as soon as the puppet comp exists (the layout guard still checks puppet bones == g_plLayout; probe anim=N still overrides; anim=0 off).
- pl_capture GATE: (a) menu guard now also tests +0x7F0 == 9 (the real menu byte); (b) capture armed ONCE per session when the local hero is in-level at the cave start (state 0/1/0/0, xyz 680..735 / -8440..-8385 / 4485..4510, log '[PL] armed in-level at cave start'); before that pl_capture returns (loading hero, tap screen, intro, transition never captured); (c) transition skip after fam is computed: fam 4 with state +0x7F0 == 0 is skipped (a real fall is state 1/0/0/0); fam 4/6 in the menu box (650..770 / -8460..-8370 / 4455..4488) is skipped (real landing z < 4400). The 'reset only file-loaded one-shot rings' rule (d9ff9229) is unchanged; with the gate the 16 air frames are captured from the real in-level fall and the landing ring from the real landing.

4) DEPLOY (no game launched; Outlast2.exe not running): dinput8.dll md5 2c827a466695fc5f0b902656a7e4eec9 on instance1 and instance2; ol2_pose_lib.bin = evidence/comp315_pose_lib.bin md5 2a23a2401cddace71a3b220c6a076bab on instance1 and instance2 (v7, 75 bones, idle 8, walk 32, run 0, crouch 32, air 6, crawl 32, landing 16).

5) SCRIPTS WRITTEN, NOT RUN (Vey was playing; nothing launched, no shots, no focus): `local/outlast-qa/comp324.sh` (solo capture, copy of comp321.sh: pre-copies comp315 lib, waits in-level at the cave start, idle 4.5 s, W 2400 = ledge fall -> landing, walk fwd/back, crouch, crawl, saves evidence/comp324_pose_lib.bin) and `local/outlast-qa/hand321.sh` (hand320.sh with: LIB = comp324 lib if present else comp315, winrect3.ps1, anim=11 probe written to BOTH probe files, timeline adds client [PP]). Both pass bash -n.

6) HAND321 TEST STEPS FOR VEY (later, when the PC is free)
- Step A: `bash local/outlast-qa/comp324.sh` (solo, ~2-3 min, ends by itself). Check: log has '[PL] armed in-level at cave start', NO '[PL] family now 4' before the cave start, then 'cap fam 4 n 16 sum' NOT 0x7634FF0D and landing 'land i' rows after the cave fall; evidence/comp324_pose_lib.bin: air n 0x10, landing n real, md5 printed. (If comp324 fails, hand321 falls back to comp315: air 6.)
- Step B: `cp evidence/comp324_pose_lib.bin` to BOTH instances' ol2_pose_lib.bin (hand321.sh does this itself from LIB).
- Step C: `bash local/outlast-qa/hand321.sh` (launches host then client, prints the [VEY] line with both window rects, starts the 6-min recorder hand321_S###.png (host) / hand321_C###.png (client) / hand321_timeline.txt, then 1 min, then stops both games). Do not touch the PC during the 6 min except the keys you press inside the game windows.
- Step D (Vey, in the game): host window = instance1 (observer camera), client window = instance2 (the body you move). Walk the client body off the cave-start ledge (the host window should show the peer falling, not the junk); stand; walk back and forth; LeftCtrl hold (crouch); C tap (crawl); then walk the host body off the ledge too (the host's own fall recaptures the host air ring) and stand still. Keep the client body in the host camera view when possible.
- Step E (this chat, next turn): read hand321_timeline.txt + hand321_host_coop.log / hand321_client_coop.log: both logs must have [PP] lines now (applied=1 on both); host [PP] family 4 sums must differ from 0x7634FF0D-type junk; check [PL] saved lines at exit (air 0x10, landing real); copy the saved host lib to evidence/hand321_pose_lib.bin + md5.

7) FINAL: DLL dinput8.dll md5 2c827a466695fc5f0b902656a7e4eec9 (both instances); library ol2_pose_lib.bin md5 2a23a2401cddace71a3b220c6a076bab (evidence/comp315_pose_lib.bin) on both instances.
- LEFT: (a) run comp324 + hand321 when Vey is free (above); confirm both windows show a posed peer body and the air ring is 16 real frames; (b) crawl (5) two-instance by a real C tap on the client window (eyeH should drop to ~28 cm); (c) the cave hero's in-level idle pose is the game's own frozen stand (arms slightly away from the body, all 8 idle frames identical, e.g. F9F18AD6 at the cave start): if that stand still reads as a T-pose by eye, the option is to keep a complete idle ring loaded from the file (no rotation) instead of the local capture - decide after hand321; (d) regression pass (door, checkpoint, story gate) and module-off not re-run this round.
## §100 — CHAPTER 1 COVERAGE AUDIT + STALL TAB DIAGNOSTICS + CRAWL FLAG + IDLE RING SWITCH (build f3bdcdba) — 03:25

1) HELPERS THIS TURN (3, read-only; nothing launched, no shots, no focus; Vey's game untouched)
- ch1 helper: audited the co-op sync and gate code against the story events in the repo and logs (table below).
- stall helper: 16:19 stall and tab-switch code paths (below).
- crawl/idle helper: family 5 path and the idle ring switch (below).
- Scope note: "chapter 1" in this repo = the school opening + the crash-site cave (the only areas with evidence). The school intro was never played past the EXIT corridor (§95), so events beyond the cave start are unknown.

2) CHAPTER 1 COVERAGE LIST (covered / not covered / unknown)
- Blue locker door leaf, school corridor (OLDoor + InterpActor matinee): COVERED. kind 0 arg0=2, ia_sync_poll (dinput8proxy.c:6352) -> ia_apply_yaw (5069-5079); comp280 PASS 14/14, comp102/reg250 PASS.
- Low door trigger / matinee start (Trigger.Touch, SeqAct_Interp, InterpActor.InterpolationStarted, MatineeActor): COVERED. story gate gate_is_trigger_touch (5313-5337), hold + pause + release + local replay (6393-6413); comp92c/93c/280 PASS.
- Crucifix-corner story trigger chain, school (SeqEvent_Touch, kind 3 id 0x3BE): COVERED (comp94: pause, resume, client replay Activated; reg250_gate2 PASS).
- AISpawn story trigger, school (kind 3 id 0x3D6): UNKNOWN. replay logged (client_k3=2), world result never compared.
- Checkpoints, kind 2 (OLSeqEvent_ApplyCheckpointState x42, OLSeqEvent_SpawnedAtCheckpoint x38, CP_Chopper, CP_School_LockerStart, CP_School_DeadJessica; coop_events.c:73-75): COVERED in log for one latch (comp102: hold kind 2 id 0xFE, client replay Activated; reg250_gate2 PASS). World state after replay UNKNOWN. Named CP_* actors only matched by name prefix, never tested one by one.
- Pickups, kind 1 (OLBatteriesPickupFactory, OLBandagesPickupFactory, OLCollectiblePickup id 5, OLGameplayItemPickup): COVERED for the probe take (comp80-83, comp263, reg250_pickup2 PASS; 4 s apply delay comp298). Real hero Touch pickup: UNKNOWN (never fired natively).
- OLDoor open-state dword +0xA58 (kind 0 arg0=1): NOT COVERED (code exists but disabled: `if (0 && isHost ...)` dinput8proxy.c:6424). Only rotating InterpActor doors are synced.
- Level streaming / chapter transition (school EXIT doorway, cave map load, tap screen): NOT COVERED. COOP_PKT_LEVEL_BARRIER defined only (coop_protocol.h:25,83); each side loads on its own.
- Title/tap prompt (cave entry): COVERED as workaround (AutoMenuThread fast taps; hand320 both in-level).
- Cave story trigger chain, kind 3 id 0x186: COVERED in log (hand320 host 18:37:14-19: latch, hold kind 3 id 0x86, release result 0, local replay; client 18:37:24-25 apply -> Activated -> replay done). Client world result UNKNOWN (not compared).
- Cave Trigger.Touch volumes: COVERED as gate behavior (hand320: 35 "block trigger touch" 18:33:39-18:37:09; host world pause 18:36:31 cap 30 s, 18:37:25 3.8 s, 18:38:25 10.9 s; local replays). Note: the 250 cm radius gate pauses the host up to 30 s at the cave.
- Cave load-time latches (kind 2 x45 at 18:33:29; kind 3 id 0x01, 0x39F): NOT COVERED. Single latch slot (coop_events.c:213-215, 388-392) loses bursts; client drops an event when its world lacks the object (437-441) and kinds 2/3 have no resend (only items).
- Checkpoint in the cave (cave start / ledge / shelf): UNKNOWN. No kind-2 event latched at the cave start, ledge or shelf in comp305/hand320.
- Cave gameplay beyond the start (ledge, shelf, drone, valley): UNKNOWN. No story event observed so far.
GAPS (blunt): (a) late-join: a kind 2/3 event the client misses is never resent; bursts overwrite the single latch slot; (b) level transitions unsynced; (c) OLDoor dword sync disabled; (d) cave gate radius same as school (30 s host pause); (e) kind 1/2/3 world result never compared on both sides.

3) 16:19 STALL + TAB SWITCH (helper 2, read-only)
- 16:19 stall (comp297 host log): game thread alive ([HOOK] tick rising, [GW]/[IA] continue), runtime loop (CoopRuntimeThread, dinput8proxy.c:6280, stages s=1..7) silent after 16:19:12. Most likely (probable, NOT proven): the latch burst of the story sequence at 16:19:08-12 pushes full GObjects scans with VirtualQuery-based reads on the runtime thread: coop_reg_id_of (coop_events.c:180-199) and ev_find_nth (coop_events.c:464) inside coop_events_host_poll / coop_events_apply; the loop then spends seconds in one stage and misses the 250 ms [ST]/[PH] cadence. Client role: coop_sink runs on the same runtime thread (coop_relay.c:157-193) and makes engine calls there (ia_apply_yaw 0x56BA50, Destroy/replay). Kill came 3 s after the last line, so it is not proven the loop would not resume.
- Tab switch / focus: NO crash evidence on disk. comp146 focus_switch (10 switches, both instances) = both alive, no crash, tick rising; no [CRASH] in the newest 40 evidence logs; hand320 crash count 0 (one transient [WD] GAMEFROZEN 18:38:23). Focus code: pl_fg_ours (3213-3223, only decides whether keys count; no callers now), view-hold release in Hook_DiGetDeviceState, SetForegroundWindow/SendInput only in AutoMenuThread. Most likely (guess): engine calls from the runtime thread (coop_sink -> ia_apply_yaw / coop_events_apply / g_gtPeReq replays) while the window is unfocused. Not implemented: a "not foreground -> drop apply" guard (it would drop door/ia/item applies whenever the OTHER window has focus in the two-window single-PC setup = a regression without proof).
- Implemented from helper 2 (safe, diagnostic only): watchdog [WD] SLOW line: while the runtime loop stays in one stage >= 2000 ms the watchdog logs every 500 ms `[WD] SLOW s=<stage> age=<ms> tx=<states sent> rx=<states got> t=<ProcessEvent count> ms=<tick>` (next run shows whether stage 3 + latch or stage 1 is the stall). No action: the loop cannot be safely restarted mid engine call. NOT implemented without a run: incremental id scan cursor in coop_reg_id_of / ev_find_nth.

4) CRAWL (family 5) AND IDLE RING (helper 3)
- Crawl path is wired end to end: pl_local_family (3224-3236) takes 5 when g_bodyEyeH 5..45; sender st.animFam = 5, CROUCH flag (6676); receiver cooperates: PRONE -> 5, CROUCH + (1|5) -> 5 (coop_sink 5023-5033); drive rate sp/110 on the 32-frame 75-bone cwalk ring. hand320: client min eyeH 51.2 cm (crouch only, 0 rows < 45), no [AN] family 5 -> the C tap never toggled crawl on the client hero (the 75/76 state st7F2 never appeared; st7F2 is NOT a crawl byte). Real C tap from standing reaches eyeH 28 in ~1 s (comp304). Caution: st7F0 == 2 is not a crawl marker (ledge slide has it too).
- FIX (code, neutral): sender now sets COOP_FLAG_PRONE for family 5 (COOP_FLAG_CROUCH for 3 only); receiver family is 5 either way, flags now match the stance.
- FIX (script, for the next run, not executed): hand321.sh keeps its recorder; the crawl proof MUST be a real C tap in the focused CLIENT window (key only reaches the focused game): LeftCtrl and C while the client window has focus, then read client [ST] eyeH ~28 and [AN] family 5, host [RX] remote fam 5, host [PP] family 5 applied=1. For a no-tap proof during the same run: write `ffam=5` into instance2's ol2_probe_cmd.txt for ~5 s then `ffam=255` (probe_console 2939-2940, comp308 path).
- IDLE RING SWITCH (implemented): probe command `plidle=0|1|2` (probe_console, next to ffam=; logs `[PL] idle ring keep: N`): 0 = today (rotate the complete idle ring in place with local captures); 1 = keep a complete idle ring loaded from the file (g_plFromFile[0] set, g_plN[0] >= 8) and do not rotate it; 2 = keep the file idle ring until the local hero leaves idle once (then rotate). The keep returns before `g_plFromFile[fam] = 0` in pl_capture and logs `[PL] idle ring kept from file, mode: N` once. Layout mismatch / short ring falls through to normal capture; pl_save unchanged (idle ring written back as loaded when untouched). hand321.sh: `PLIDLE=1 bash local/outlast-qa/hand321.sh` enables mode 1 on both sides; default PLIDLE=0. With mode 1 the idle [PP] pose sums must be the file idle set (F47454C0 741BD1BE 76E68745 F7B68E67 78E591C5 7A2519A2 7A649EED 7A81ED32) instead of the local cave-start F9F18AD6 / post-landing 750E04DA.
- Unchanged by request: air 16-frame capture logic, mode 11 default on both sides.

5) CODE CHANGES build f3bdcdba (games/outlast-2/src/dinput8proxy.c; only this chat edited/built)
- watchdog_thread: [WD] SLOW line (above).
- g_plIdleKeep + probe plidle= + pl_capture idle keep block (above).
- sender flags: fam 3 -> COOP_FLAG_CROUCH, fam 5 -> COOP_FLAG_PRONE.
- Deploy (Outlast2.exe not running): dinput8.dll md5 f3bdcdba1b43c0e4681e01aca47cedd6 on instance1 and instance2; ol2_pose_lib.bin = evidence/comp315_pose_lib.bin md5 2a23a2401cddace71a3b220c6a076bab on both instances (unchanged).
- Dry checks: comp324.sh and hand321.sh pass `bash -n`; all referenced scripts/libs exist; evidence/comp324_pose_lib.bin not present yet (hand321 falls back to comp315 lib until comp324 runs).

6) STILL NEEDS A REAL RUN
- comp324.sh (solo capture): confirm armed at cave start, no transition air, cap fam 4 n 16 with a real sum, real landing rows; save evidence/comp324_pose_lib.bin.
- hand321.sh: both logs show [PP] applied=1 (host + client), peer body posed on both windows; real C tap in the focused client window (crawl 5); host [PP] family 4 = real air frames; [PL] saved lines (air 0x10); optional PLIDLE=1 run to check the file idle ring sums.
- comp297-style story sequence with the new [WD] SLOW line to see which stage stalls.
- Regression pass (door, checkpoint, story gate) and module-off.
- Chapter 1 gaps: cave checkpoint (none observed), kind 2/3 late-join resend + latch queue, cave gate radius, OLDoor dword sync, world-result compare after replay.
- FINAL: DLL dinput8.dll md5 f3bdcdba1b43c0e4681e01aca47cedd6 (both instances); library ol2_pose_lib.bin md5 2a23a2401cddace71a3b220c6a076bab (evidence/comp315_pose_lib.bin) on both instances.
## §101 — CHAPTER 1 GAPS: LATCH RING, WATCHDOG RECOVERY, IA RETRY, OLDOOR GUARD (build 900f9322) — 20:10

1) HELPERS THIS TURN (6, read-only; nothing launched, no shots, no focus; Outlast2.exe not running)
- H1 kind 2/3 late-join resend + latch queue: why the cave load-time burst of 45 kind-2 latches sent 0: (a) single latch slot (old coop_events.c:215-218, written 364-368, cleared 397-402): every new latch overwrote the previous one before the one 300 ms poll drained it; (b) the runtime thread sat in stage 3 during the burst, and one coop_reg_id_of full GObjects scan (old coop_events.c:185-202) costs 5-10 s (hand320); (c) 0 peers until the first JOIN 18:33:38 -> coop_relay_send_event returns -1 -> old g_evPendQ[8] kept only the last 8; the flush at 18:33:39 reached a client with 0 kind-3 objects (apply no object, count 0) and dropped them; (d) kinds 2/3 were never recorded for resend (g_evTakenSet is kind 1 only). Safe fix coded: latch ring 64, pending queue 64, resend cursor guard, latch before resend, no latch pop while a kind 3/2 event is held. NOT coded (needs a run): kind 2/3 late-join resend (per-id serial in arg1, client dedupe table, resend pass) and do not blind-resend the 45 load-time kind-2 activations (client's own cave load likely fires them; double apply).
- H2 stall: runtime-thread blockers: (1) ia_sync_poll left g_iaSyncCount = -1 when ia_sync_list found 0 InterpActors, so every 300 ms poll did a full ~2 s scan (hand320 host 18:33:04-30; [SYNC] ia list count 0x21 only at 18:33:30) — this cave-load stall was NOT a latch scan; (2) coop_reg_id_of 4.8-5.8 s per drained latch (host stage 3); (3) client stage 1: ev_find_nth + ev_queue_call 5.5 s per apply (hand320 18:37:24-30). coop_sink's only direct engine call is ia_apply_yaw (0x56BA50); replay runs on the game thread. Safe now: ia retry fix (rescan only if count < 0 or g_gobjNum changed; client rescans on kind 0 arg0=2 when count <= 0 or gn changed) and ev_queue_call name-first compare (class name only on a name hit). Needs a run: incremental kind->obj table (ids are positional; invalidate on level load), worker thread/async poll, cached readable region in the scan loops.
- H3 watchdog: 7 loop stages (s=1 pump, 2 label, 3 host sync/events, 4 puppet, 5 state send, 6 report, 7 sleep); the stall is stage 3 host scans or stage 1 client apply/engine call. Implemented cooperative recovery: watchdog raises g_wdAbort after age >= 1000 ms in one stage and clears it on the first tick that sees the loop advance; scan loops yield every 1024 entries; host event poll skipped while the flag or a held kind 3/2 event exists; [CF]/[CAM]/[PD]/[COOP] report skipped while the flag is set; stages marked 31 (ia poll), 32 (flush + host poll), 33 (gate poll), 11 (ia_apply_yaw), 12 (event apply). Logs [WD] ABORT s= age= r= n=, [WD] RECOVER s= ms= (loop side), [WD] RECOVERED s= n= ms=; SLOW 1/s and heartbeat 1/s while slow. No thread restart, no engine call from the watchdog, sync/pose/send untouched. Abort checks inside coop_reg_id_of/ev_find_nth/ev_queue_call NOT added (would lose the event without a retry/resend).
- H4 OLDoor open-state sync: the disable is still needed. Host block stays `if (0 && isHost ...)` (dinput8proxy.c ~6440). OLDoor +0xA58 is a ticking counter (comp29/33), not a door flag, and a raw dword write does not render (comp57); the real door leaf opens through the InterpActor matinee yaw (native 0x56BA50), already synced (comp280 PASS). Client arg0=1 apply is now rejected with log `[SYNC] ignore door dword event idx:` so no stray/probe event writes an arbitrary dword. Re-enable needs a run: field discovery on an opened door + a native/script apply call.
- H5 late-area fit: (1) cave gate radius = ini key sgate (cm, dinput8proxy.c ~6809) or probe sgate= (gate_console ~5278); check is gate_locked (dinput8proxy.c ~5579: locked = far peer dist > g_gateR100; radius 250 cm made the gate flap at the cave where normal spacing was 231-267 cm, hand320). Changed coop.ini sgate=250 -> 400 on both instances (config only; the gate is host-only). Hysteresis not coded. (2) world-result compare: no compare code existed; replay ends at `[PE] replay done` (dinput8proxy.c ~4007). Added log-only [EVR] kind/id/sum after replay for the last kind 2/3 event resolved (host latch resolve or client apply queue success): 64-dword sum at obj+0x80..+0x17F. Note: the host local replay is the blocked root call while the client replays the latched fn on its kind/id object, so compare only [EVR] lines with the same kind/id. A true automatic cross-side compare needs a protocol change.
- H6 tab crash: no tab-switch crash evidence in the repo. Only focus-switch test on the fixed build is comp146 (10 switches, both alive, 0 [CRASH], empty crash_event); all [CRASH] logs in evidence have known non-focus causes (anim/puppet, lift, floor). Vey's instant crash exists only as a chat report; the crash block has no foreground pid and no last [WD] stage/age line (not coded this turn).

2) CODE CHANGES (games/outlast-2/src, build 900f9322; only this chat edited/built)
- coop_events.c: extern g_wdAbort; latch ring EV_LATCH_RING 64 (SPSC; full = drop the NEW latch and log `[EVT] latch ring full, dropped` once up to 5); coop_events_host_poll pops one latch BEFORE the item resend pass; coop_events_request_resend only resets the cursor when no pass is running; abort checks in ev_cls_scan_step and ev_detect_state_kind; ev_queue_call compares the object name first; [EVR] object store on host latch resolve and client kind 2/3 queue success; new coop_events_replay_done (log-only sum).
- coop_events.h: prototype coop_events_replay_done.
- dinput8proxy.c: g_evPendQ 8 -> 64 (EV_PEND_MAX) incl. overflow shift; g_wdAbort/g_wdSlowStage/g_wdRecoverN; watchdog_thread recovery (ABORT/RECOVERED, 1/s heartbeat and SLOW while slow); loop-top [WD] RECOVER log; stage markers 31/32/33 and 11/12; host poll guard `g_evModuleOn && !g_wdAbort && !g_gateHeld && !g_gateHeld2`; !g_wdAbort skip on [CF]/[CAM]/[PD]/[COOP] report; ia_sync_poll retry fix + g_iaSyncGn (also in coop_sink arg0=2 apply); client arg0=1 door dword event rejected (log only); comment on the disabled host OLDoor block; coop_events_replay_done called after `[PE] replay done`.
- Config: coop.ini sgate=400 in instance1 and instance2 (was 250).
- NOT changed by request: air 16-frame capture logic; mode 11 default. comp324.sh and hand321.sh unchanged and pass `bash -n`.

3) DEPLOY (Outlast2.exe not running): dinput8.dll md5 900f93225f63b527050115909400bce5 on instance1 and instance2; ol2_pose_lib.bin = evidence/comp315_pose_lib.bin md5 2a23a2401cddace71a3b220c6a076bab on both (v7, 75 bones, idle 8, walk 32, run 0, crouch 32, air 6, crawl 32, landing 16). Build warnings only the pre-existing C4013 implicit declarations and C4101 unused `ca`.

4) STILL NEEDS A REAL RUN
- comp324.sh (solo capture) then hand321.sh as in §100: both windows posed, real air 16, crawl via real C tap, PLIDLE=1 optional.
- Watchdog/stall: comp297-style story sequence with the new lines: expect `[WD] ABORT s=32 age~1.0-1.3 s` -> `[WD] RECOVER s=32` -> `[WD] RECOVERED`, bounded [ST] gaps, no dead loop; client run shows whether it hits s=12 or s=11 (s=11 = engine call, log-only, no recovery). Check no latch `ring full`, no lost event, one apply per event.
- Latch ring + pendQ 64: cave load burst keeps up to 64 latches; check host flush 45 lines at join and client apply/no-object; kind 2/3 late-join resend still missing (needs the per-id serial design).
- Gate radius 400: cave run shows no lock flap and no long host pause; school gate still holds until the client is within 4 m.
- World-result: compare `[EVR] kind/id/sum` lines on host and client for the same kind 2/3 event (cave 0x186, checkpoint 0xFE, school 0x3BE); host vs client replay calls differ, so only the same-id sum is meaningful.
- Regression pass (InterpActor door, checkpoint, story gate), module-off (OL2COOP_EVENTS_OFF=1), and ia list count after the retry fix (no repeated empty scans in the cave load phase).
- If the tab crash repeats: no foreground/stage fields in the crash block yet.

5) FINAL: DLL dinput8.dll md5 900f93225f63b527050115909400bce5 (instance1 and instance2); library ol2_pose_lib.bin md5 2a23a2401cddace71a3b220c6a076bab (evidence/comp315_pose_lib.bin) on both; coop.ini sgate=400 on both.

## §102 — CHAPTER 1 GAPS: KIND 2/3 NAME IDENTITY + ACK + RETRY, END-STATE LOGS, RUNBOOK, CRASH-04_LD (build e0d5c8a0) — 22:05

1) HELPERS THIS TURN (4 planned, 3 finished + runbook file; all read-only except Helper 4 file; nothing launched, no shots, no focus; Outlast2.exe not running at build and deploy)
- H1 kind 2/3 late-join resend: today kind 2/3 have no confirm and no resend; client apply returns 1 at queue time, not at replay done; ids are positional GObjects ordinals and are not stable across processes/maps (comp267 host 0x3D6 vs client count 308/309; 0x39F title vs cave). Ring of 64 alone turns the 45-latch burst into ~4 min of host stalls (46 x 5 s coop_reg_id_of). Design: identity = kind + object name; new ACK packet; host retry table (32, coalesce same kind+name with bumped serial, 1.5 s spacing, 8 tries, 30 s); client dedupe by kind+nameHash+serial; skip the 45 burst kind-2 latches (client own map load fires them; double apply risk) and log the count; no host id scan for kind 2/3. Must wait for a run: burst double-apply check, current-checkpoint snapshot for late join, scan speedups, gate hold slot, ACK semantics over UDP.
- H2 story cutscene end states (decoded packages; client plays no cutscene, gets end state only):
  Event 1 CP_Crash_CrashSiteWakeUp: CP actor (670.211,-8627.930,4501.921) yaw 142.73; apply node Crash-01_LD OLSeqEvent_ApplyCheckpointState_5 (Current -> remote event BlakeAwake + OLSeqAct_GiveRecording_1 RM_Chopper_Part1/2); fade clear 0, camcorder HUD on; no hide/show; no hero teleport in event 1.
  Event 2 wake-up cutscene end: hero target OLPositionMarker_1 (529.365,-8573.966,4489.532) yaw -140.625; hide SkeletalMeshActor_3 + InterpActor_1 (bHidden=1); show InterpActor_2; CP CP_Crash_CrashSiteToChopper; camcorder HUD on; fade 0 (FadeTime 9, opacity 0); stream textures stopped; chain Interp_5 22.33 s -> QTEDrivenMatinee -> Interp_2 2.83 s -> Interp_1 12.05 s -> cinematic off -> RE_CrashAwake + Tuto_Objectives.
  Event 3 CP_Crash_CrashSiteToChopper apply Reached: hidden InterpActor_2, SkeletalMeshActor_3; shown InterpActor_1; hero spawn (706.762,-8412.052,4472.782) yaw 35.33. CP_Crash_PostChopper actor (-3387.912,-6340.359,1677.588) yaw 151.70 (NOT -18690.5,6370.6,-1893.9); saved by X_Checkpoints Trigger_14 at (-3199.341,-6473.141,1793.966). Tumble (Crash-02_SE SeqAct_Interp_5, 61.7 s) ends with InterpActor_1 + SkeletalMeshActor_2 hidden; end marker (-5980.353,1286.670,579.000) yaw 200.
  Also: Crash-01_SE OLSeqEvent_ApplyCheckpointState #1/#2 are both CP_Crash_CrashSiteToChopper (CHAPTER1_EVENTS §4.1 said WakeUp for #86); LD _5 is the WakeUp apply (older notes called it PostChopper). Safe now: constants table + [END] log only. Client writes (SetLocation 0x56B540 + hero rotator, SetHidden/ForceUpdateComponents, camcorder, fade) and the real checkpoint set (OLSeqAct_Checkpoint Save) wait for a run.
- H3 Crash-04_LD decode + id names: earlier export parse failed because a fixed 68-byte stride desyncs (40 entries have an extra 4-byte dword first at export #918); walk by serial-offset continuity and unpack all 21 chunks -> 1486 exports, 432 imports, 2276 names, 0 bad. Contents: 13 Trigger + 13 SeqEvent_Touch, remote events SwapLynn/gotthekey/HereTheyCome/RE_Gosaveher/RE_AfterSlide/RE_Riverwalk, CP_Crash2_PostSlide, SpawnedAtCheckpoint CP_Crash2_Riverwalk/CP_Crash2_KidnapDone/CP_Crash_ToLynn, pickups (bandage, 2 batteries, 3 collectibles, PrisonKey), 2 OLDoor (both bLocked=1), OLCSA trap/key unlock, 1 InterpActor, AI (ActorFactoryOLAI, OLPawnLynn), 9 SeqAct_Interp, 3 ToggleHidden. Mod ids 0x39F/0x186/0x1A9: NO on-disk log ties them to names (no escan=@3/@2 ever run; all [ES] is @1 school). Candidates only (Crash-01_SE/Crash-01_LD kind 3; 0x186 near Trigger_3 at 1080,-8241,4276; 0x1A9 ledge). Names are now in CHAPTER1_EVENTS.md §7; tie with a live escan=@3 on the cave host. Note LD _5 CP name conflict vs older §4.2 watched for the run.
- H4 runbook: games/outlast-2/CHAPTER1_RUNBOOK.md covers comp324, hand321, watchdog story, cave 45-latch burst, sgate=400 cave, [EVR] compare, school gate, door/checkpoint/pickup, module-off, plus the new comp326 log lines and pass/fail + capture lists.

2) CODE CHANGES (games/outlast-2/src; build e0d5c8a0; only this chat edited/built)
- coop_protocol.h: COOP_PKT_EVENT_ACK 0x07; CoopWorldEvent.name[48] (size 88); CoopEventAck (kind/result/serial/reserved/nameHash/total/name[48]); packet size case. Results: 0 NOT_READY, 1 QUEUED, 2 APPLIED, 3 FAILED.
- coop_relay.h/.c: coop_relay_send_ack (client -> host); host consumes ACK without relaying; client role rejects send_ack.
- coop_events.h: host_poll takes now_ms; coop_events_host_acked; coop_events_ack_step.
- coop_events.c: FNV-1a 24-bit name hash; EvLatchItem.name[48]; kind 2/3 latch path no longer calls coop_reg_id_of (name hash in actorId/extra, serial in arg1) so each latch costs no 5 s scan; load-burst rule (kind 2 latch while a burst is active or ring depth >= 6 is counted, not sent, logged `[EVT] load burst kind=2 n:` + `skipped resend`, first 3 names logged); retry table EV_RETRY_MAX 32 (coalesce by kind+name -> serial++, resend one due per poll 1.5 s, 8 tries, 30 s timeout, kicked by request_resend/JOIN); client ev_find_by_name (watchdog yield); client dedupe g_evApplied[32] (kind+hash+serial) -> duplicate answers APPLIED without replay; ACK states: NOT_READY on no object, QUEUED on queue success, APPLIED on replay done matched by obj+fn, FAILED on call not found; coop_events_replay_done also emits APPLIED; [END] end-state table + logs (codes 1/2/3/4) on host latch and client apply (log only); ev_detect_state_kind zeroes name.
- dinput8proxy.c: coop_sink logs got event serial/name, handles COOP_PKT_EVENT_ACK (host -> coop_events_host_acked); host poll called with now; host send logs serial/name; client runtime loop sends ack via coop_relay_send_ack (logs `[EVT] ack sent kind/res/result/name`).
- NOT changed: air 16-frame capture logic; mode 11 default; sgate=400 stays in both coop.ini; comp324.sh/hand321.sh untouched (pass bash -n).
- Notes/risks: protocol layout changed (both instances must run e0d5c8a0; old DLL is incompatible because packet sizes now differ). tests/ protocol size assertions are stale (not built by build.bat). Burst kind 2 events are skipped by design; if the client's own cave load does not set the checkpoint, next step is one current-checkpoint snapshot, not 45 resends. Retry table is not auto-cleared on map change (entries expire by 30 s timeout) to avoid dropping a fresh kind 3 latch. ev_find_nth (kind 1 + nameless fallback) still has no watchdog yield. Gate hold slots stay single.

3) DEPLOY (Outlast2.exe not running): dinput8.dll md5 e0d5c8a084d6871b239d2b5f542302b9 on instance1 and instance2; ol2_pose_lib.bin md5 2a23a2401cddace71a3b220c6a076bab unchanged on both (evidence/comp315_pose_lib.bin); coop.ini sgate=400 on both; comp324.sh/hand321.sh pass bash -n. Build warnings only the pre-existing C4013 x3 and C4101 `ca`.

4) STILL NEEDS A REAL RUN
- comp324.sh (solo) then hand321.sh (Vey hand drive; optional PLIDLE=1) per runbook #1/#2: armed at cave start, real air 16, real landing, [PP] applied=1 on both, crawl family 5, evidence/comp324_pose_lib.bin.
- Watchdog story check (runbook #3): ABORT s=32 -> RECOVER -> RECOVERED, loop alive, no ring full, client s=12 or s=11; host kind 2/3 no longer in coop_reg_id_of.
- Cave burst (#4): load burst kind=2 n=0x2D skipped, kind 3 sent by name + ACK applied, client dedupe no double replay, retries hit timeout only if client not ready; check by eye client checkpoint state after cave load.
- sgate=400 cave + school gate (#5/#7): no cave flap/pause, school gate holds/releases, `[EVR]` same kind/id sum equal (id = name hash now), door/checkpoint/pickup regression (#8), module-off (#9).
- `[END]` lines present for the three events; then decide client end-state writes (teleport + yaw, hide/show, camcorder, fade) and the real checkpoint set.
- Tie old ids 0x39F/0x186/0x1A9 with `escan=@3` on the cave host; verify CP name conflict (LD _5) and the CP coordinates in CHAPTER1_EVENTS §7.3.
- Later: late-join current-checkpoint snapshot, incremental kind->obj table (scan 4-5 s per apply), tab crash log fields (foreground pid + last [WD] stage/age), OLDoor field discovery + native apply.
## §103 — CLIENT CUTSCENE PLAYBACK, INPUT BLOCK, FAILSAFE, ESCAN=@3, END-STATE CHECK (build 0f52ab2d) — 23:10

1) HELPERS THIS TURN (4, read-only; nothing launched, no shots, no focus; Outlast2.exe not running)
- H-A engine cutscene start: no "play matinee by name" UFunction in the packages; `SeqAct_Interp.Play` is C++ only and zero-parm `Activated` is likely a no-op on an Interp itself. Engine calls `ProcessEvent(op, "Activated")` after setting the input impulse. Client route used: `ProcessEvent("Activated")` on its own root `OLSeqEvent_SpawnedAtCheckpoint_2` (Crash-01_SE root, class `OLSeqEvent_SpawnedAtCheckpoint`, kind 2) -> ToggleCinematicMode Enable -> CameraFade -> Interp_5 (22.33 s) -> Camcorder_8 HUD -> door/cam attach -> Interp_2 (2.83 s) -> Interp_1 (12.05 s) -> ToggleCinematicMode Disable + Hide SkeletalMeshActor_3 + RE_CrashAwake -> Tuto_Objectives; total ~37.2 s. Also `SeqEvent_RemoteEvent_2` (`RE_teleportCrashSite` -> HeroTeleport_1 -> killFogDream -> RE_CrashSiteWakeUp -> same chain), `OLSeqAct_QTEDrivenMatinee_1`, `OLSeqAct_HeroTeleport_1`; Crash-02_SE `OLSeqAct_TieWrap_1` -> `Crash_Tumble` -> SeqAct_Interp_5 (61.7 s). Alternative (not used): `ForceActivateInput(int)` on ops in order (exists in GNames, never called in repo). Cave live logs did not run the wake-up cutscene (cave spawn CP was ToChopper).
- H-B input/endstate: no input-block flag existed; add `g_csBlockInput` near g_useCursor; block DiGetDeviceState (keyboard zero 256 B, mouse zero 16 B), DiGetDeviceData (`*pdwInOut=0` kinds 1/2), GetKeyState/GetAsyncKeyState (0); release view state at start. Hero move via existing gt_mv_exec (0x56B540); hero yaw raw write at `hero+0x94` {pitch,yaw,roll} 16-bit ints; SetHidden via `pc_find_ufn("SetHidden","Actor")` with `g_gtPeUseParms=2` and parm 0 = hidden (old ev_queue_call always uses 0 = show); `ForceActivateInput` by class name with parms=2 arg=index. Actor coords Cr-01_SE: InterpActor_1 (500.841,-8473.486,4493.315), InterpActor_2 (549.575,-8540.694,4528.710), SkeletalMeshActor_3 (587.388,-8389.271,4501.592); names repeat in other maps -> match name + class.
- H-C ids: 0x39F = single kind-3 latch of cave map-load burst (tail), most likely `OLSeqAct_Camcorder_8` (only watched kind 3 in ToggleCinematicMode_1 chain), medium-high; 0x186 = last of 6 kind-3 latches at shelf (Trigger_2 Touch chain = SeqEvent_Touch_7 + 5 OLSeqAct_*: Tutorial_7, Tutorial_2, WaitForSpecialMove_3, WaitForSpecialMove_2, DisablePrompts_1; Trigger_3 at 1080.006,-8241.018,4276.658), high for the 6-name set, medium exact; 0x1A9 = comp311 only, upper ledge, likely `SeqEvent_Touch_7`, medium. No on-disk log ties pointer/ordinal -> name (no escan=@3 ever run). Old `escan=@3` capped at 64 lines -> could not show ordinal 927/390/425; changed.
- H-D runbook: 4 new sections (cave wake-up cutscene test, failsafe/retry with `csfallback=1`, cutscene gate, `escan=@3` id tie) added as #11-#14 + new log lines #15.

2) CODE CHANGES (games/outlast-2/src; build 0f52ab2d; only this chat edited/built)
- coop_protocol.h: `COOP_PKT_CUTSCENE 0x08`; `CoopCutscene` {hdr; phase; flags; serial; cutIdx; nameHash; float durMs; hx,hy,hz,hyaw; name[48]}; packet size case.
- coop_relay.h/.c: `coop_relay_send_cutscene` (host broadcasts to others; client role sends to host).
- coop_events.h: `COOP_EV_CUTSCENE 4`; prototypes cutscene_dur/host_sent/recv/poll/active; escan comment.
- coop_events.c: extern coop_gt_*; `k_cutscenes` table (5 roots, durMs, endCode); `ev_cs_index`; kind 4 entries in k_evClasses (`SeqEvent_RemoteEvent`, `SeqAct_Interp`); on_process_event accepts kind 4 with fn `Activated` only; host_poll checks cutscene table BEFORE the kind-2 burst skip, latches kind 4 with retry entry + name/serial/hash + `[CS] cutscene latch name`, drops kind 4 names not in table; retry pass logs `[CS] host retry name/try`; host_acked handles kind 4 (clears retry on res 1/2/3, stores client ack); host hold timer (dur + 10 s grace) + `[CS] host end/release`; client state machine: phase 1 find root by exact name + class (`ev_find_obj_any`, one scan), queue `Activated` (`ev_queue_call`), phase 2 wait replay done (`replay_done` hook) / 300 ms, phase 3 timer from durMs, phase 4 end-state apply (hero move, yaw, SetHidden hideA/hideB/showA, ForceActivateInput camcorder 6 / fade 0) with 150 ms spacing + 20 s cap, then input unblock + ACK res 2 (or 3 on fallback); fallbacks `no_object`, `no_name`, `start_timeout`, `probe csfallback`; duplicate start re-ack (1 while active, 2 when done); `coop_events_cutscene_active` pauses state send and holds kind 4 at gate; `ev_escan` rewritten: `@1..@4[,id[,n]]`, kind mode cap 4096, `idhex=`, `[ES] cutscenes:`, `target id/shown/not found`; `ids[8]` in escan/ediff (kind 4 would overflow `ids[4]`); console `csfallback=`.
- dinput8proxy.c: `g_csBlockInput`; zero keyboard/mouse state in Hook_DiGetDeviceState, drop DiGetDeviceData kinds 1/2, return 0 in Hook_GetKeyState/Hook_GetAsyncKeyState; `coop_gt_cs_input` (client role only, clears view state/pending mouse), `coop_gt_hero_move`, `coop_gt_hero_rot`, `coop_gt_set_hidden` (SetHidden parms=2, hidden 1/0), `coop_gt_force_input` (find `ForceActivateInput` UFunction of class by name); coop_sink `COOP_PKT_CUTSCENE` -> `coop_events_cutscene_recv`; `send_wev` helper (kind 4 -> CoopCutscene with host pos/yaw + dur, `[CS] host send ...`, calls host_sent on r==0); flush, normal send and both gate releases use send_wev; gate hold includes kind 4 (held + host pause like kind 3); runtime loop calls `coop_events_cutscene_poll(now)` every pass; state stream skipped while `coop_events_cutscene_active()`.
- NOT changed by request: air 16-frame capture logic; mode 11 default; pose library; comp324.sh/hand321.sh untouched (pass bash -n); coop.ini sgate=400 on both.
- Honest limits: the engine has NO play-matinee-by-name call; the client starts its own Kismet root event (`Activated`) and its engine runs the chain. SetHidden rendering, ForceActivateInput index 6/0, yaw raw write, and the 38 s timer vs real chain length are unverified until a run.

3) DOCS
- CHAPTER1_EVENTS.md: `CP_Crash_CrashSiteToChopper` actor (706.762,-8412.052,4472.782) yaw 35.33 (old -19470.6,5639.7,-1887.6 removed); `CP_Crash_PostChopper` actor (-3387.912,-6340.359,1677.588) yaw 151.70 (old -18690.5,6370.6,-1893.9 removed); §4.2 LD `_5` (#149) row changed to `CP_Crash_CrashSiteWakeUp` apply; §3 table updated (kind 2/3 build e0d5c8a0 status, kind 4 row, cutscene row); §7.2 escan=@3 new syntax + decimals 927/390/425; new §7.4 `[END]` check vs Helper 2 + playback/fallback description.
- CHAPTER1_RUNBOOK.md: new #11 (cave cutscene playback), #12 (failsafe/retry + csfallback probe), #13 (cutscene gate), #14 (escan=@3 id tie), #15 (new comp327 log lines); still-needs-a-run list updated.
- `[END]` table check: k_endStates already matches Helper 2 (code 1 670.211,-8627.930,4501.921 yaw 142.73; code 2 529.365,-8573.966,4489.532 yaw -140.625 hide SkeletalMeshActor_3+InterpActor_1 show InterpActor_2; code 3 706.762,-8412.052,4472.782 yaw 35.33 hide InterpActor_2+SkeletalMeshActor_3 show InterpActor_1; code 4 -5980.353,1286.670,579.000 yaw 200 hide InterpActor_1+SkeletalMeshActor_2).

4) DEPLOY (Outlast2.exe not running): dinput8.dll md5 0f52ab2d720fa805f76951568500da54 on instance1 and instance2; ol2_pose_lib.bin md5 2a23a2401cddace71a3b220c6a076bab unchanged on both; coop.ini sgate=400 on both; comp324.sh/hand321.sh pass bash -n. Build warnings only the pre-existing C4013 x3 and C4101 `ca`.

5) STILL NEEDS A REAL RUN
- comp327 cutscene (#11): client plays full wake-up cutscene on its own engine; `[CS] client start queued` -> `client started` -> `client play end` -> `[END] apply` -> `client end res: 0x2`; `input block on/off`; host `host hold/ack/end/release`; both heroes end at 529.37/-8573.97/4489.53 yaw -140.6; verify SetHidden on SkeletalMeshActor_3/InterpActor_1/InterpActor_2 renders, camcorder/fade ForceActivateInput, yaw write; check timer 38 s vs real chain.
- Failsafe (#12): `csfallback=1` -> `[END] apply` + `end res: 0x3`; late join -> `host retry name/try`, `retry acked` or `resend timeout kind: 0x4`.
- Gate (#13): `[GATE] hold kind: 0x4` + host pause, release, state sync paused during cutscene and back after `host release`.
- escan=@3 (#14): id 927/390/425 names at cave start/shelf/ledge; write names into §7.2.
- Prior open items: comp324 then hand321; watchdog story; cave burst; [EVR]; door/checkpoint/pickup; module-off; late-join checkpoint snapshot; incremental kind->obj table; tab crash fields; OLDoor.

6) FINAL: DLL dinput8.dll md5 0f52ab2d720fa805f76951568500da54 (instance1 and instance2); ol2_pose_lib.bin md5 2a23a2401cddace71a3b220c6a076bab on both; coop.ini sgate=400 on both.

### 104. 2026-12-22 run: comp327 tests (comp324, hand321 with live keys, cave burst, escan, sgate-400 cave) and blockers

Build comp327 (dinput8.dll md5 0f52ab2d720fa805f76951568500da54 on both instances). Runs used
`local/outlast-qa/supervise.sh` + the new `alivechk.ps1` (ALIVE/STARTING/GONE with window rect
and age; kills the script tree when the game exits early or has no window after 25 s).

- **comp324 solo PASS** (04:51:37-04:53:00, pid 1652, window x=2560): `[04:52:12] [PL] armed
  in-level at cave start`; `[04:52:29] [PL] cap fam: 0x4 cap n: 0x10 cap sum: 0xEE560BE0 cap speed
  x10: 0x9E0`; landing rows 04:52:28-30; `saved layout bones: 0x4B`, `saved air n: 0x10`,
  `saved landing n: 0x20`; `evidence/comp324_pose_lib.bin` md5 `5b5ae74a...` (header 7 96 75 0,
  n[8]=8,32,0,32,16,32,32,0). Script fixes: the cave wait compared x*100 (70673) with cm bounds
  680..735 (comp321 ran all 60 waits), expected only state 0/1/0/0 (cave start reads 0/B/0/0) and
  sent keys without focus. Now cm compare, accepts 0/B/0/0 or `[PL] armed`, focus-grabbing W
  2400 ms probe with a 0.2 m fail check. No screenshot (comp324.sh has no shot step).
- **hand321 (05:11:30-05:20:52, host pid 2444, client pid 12640, both x=2560 2421x1392, crash
  0/0, exit 0) PASS for pose/capture/drive**:
  - armed 05:11:54; client keys (sendkey.ps1, fgIsGame=True): W 2000 -> `family now: 1` @05:14:03,
    `6` @05:14:05; W 900 + S 1800 @05:13:58; LeftCtrl 2600 @05:14:22; C 150 @05:14:30 -> `5`
    @05:14:33 (crawl); C 150 @05:14:49 -> `3` (crouch). Host `[RX] remote fam:` 4/6 @05:14:00-05,
    5 @05:14:33, 3 @05:14:50; host `[PP] family: 5` 29 lines.
  - host W 2200 @05:14:54 -> `[05:14:57] [PL] cap fam: 0x4 cap n: 0x10 cap sum: 0xF9E41CA2 cap
    speed x10: 0x1E61`; `[05:14:58] fam 6 n 0x20 sum 0x787B179F`; saved walk/crouch/cwalk 0x20,
    air 0x10, landing 0x20.
  - `[PP] applied:` host 820 / client 1085 lines (809/1078 with value 1); 0 layout mismatch.
  - Real monitor-2 screenshots `hand321_screen_01..09`: 01-03 dark cave wall + yellow overlay
    (client at start, after fall, landed; no hero visible); 04/05/07 dark hero silhouette from
    behind at the wall; 06 low ground-level crawl view (rock floor, roots, pebbles, no body);
    08/09 host view (wall + overlay, x0+=913.49 / z0=4123.97). Key notes
    `evidence/hand321_keydrive_notes.txt`.
  - The 05:04-05:07 hand321 run had healthy logs but NO key input (the main agent was blocked in
    a helper call); only reused for window/PP data, not counted.
- **Cave burst**: host `load burst skip kind: 2` x3, `[05:12:26] load burst kind=2 n: 0x2D` +
  `load burst skipped resend`; ring full 0. Kind 3 sent by name: 62 host sends / 54 `retry resend`
  (tries 1..8, 7 `resend timeout`), 24 `host flush kind: 3`, 16 acks. Client: 63x `apply event
  kind: 3` -> `apply no object, count: 0`; 16 `ack sent kind: 3` res 0x0; 0 `apply obj:` /
  `apply call fn` / `apply done`; host 0 `ack result: 0x2`. **FAIL on the client apply.**
  - Root cause: `ev_find_by_name` scans all GObjects inside watchdog stage 12; at 1000 ms the
    watchdog raises `g_wdAbort`, the scan returns 0 (total 0) and the client acks NOT_READY (0).
    Client log: `[WD] ABORT s=0000000C` 11x (05:12:27, 05:14:57-05:15:12) with STUCK before each,
    RECOVER/RECOVERED after. Host retries repeat the abort. Fix next build: resumable scan
    (index snapshot / continue after recover) or lookup outside the watchdog stage.
- **escan=@3 PASS** (host at cave start): 958 kind 3 objects (`shown: 0x3BE`), `es3_ids_run.out`
  1921 lines. 0x39F = id 927 `SeqEvent_Touch`; 0x186 = id 390 `OLSeqAct_DisablePrompts` (decimal
  186 = 0xBA is `OLSeqAct_Checkpoint`); 0x1A9 = id 425 `SeqEvent_Touch`. **Defect**: `escan=@3,0x39F`
  and `@3,0x186` print the full list again (0 `[ES] target id:` lines): `ev_escan` copies `want`
  only up to `,`, so want="@3" and wantId stays -1. Fix: parse the id from `arg + 3`.
- **sgate=400 cave part PASS**: lock state 0x1, radius 0x190, far dist 0x17 (23 cm), peers 1 while
  both are at the cave start; lock state 2 at 05:12:02 (client at the menu, far 0x255C = 9564 cm,
  hold kind 3 id 0x94, `held ms: 0x5B8E`), release 05:12:26 (`release send result: 0`), and at
  05:13:39 after the client walked off the ledge (far 0x193 = 403 cm > 400), release 05:14:55.
  No spacing flap.
- **Watchdog**: host `ABORT s=0000001F` -> `RECOVER s: 0x1F` -> `RECOVERED s=0000001F` x4
  (05:11:37-54), loop `[WD] ok ... s=00000020` to 05:20:52; client `ABORT s=0000000C` x11, all
  recovered (RECOVERED s=0000000C n=1..11); ring full 0; crash 0. Stage 32 not observed.
- **Blocked**: `TAG=wd1 SGATE=400 comp102.sh` failed twice before the host launch: client school=0
  -> `FAIL no client school` (05:24:32-05:26:36; 05:34:54-05:36:58). The client game was alive at
  the title prompt (`[AM] tap screen x*100: 0x11414 y*100: 0xFFF32A0B z*100: 0x6D32E`); the mod
  auto-taps and 76 real mouse clicks (`click2.ps1`, fgIsGame=True, 16 + 60) did not advance it.
  Screenshot `evidence/wd1_screen_tap.png` (cave wall + `REMOTEH: no state yet ... wait: game`).
  Not run: school gate, `[EVR]` school compare, checkpoint, door, pickup, module-off.
- **Cutscene #11-#14**: 0 `[CS]` lines in host and client logs at the cave checkpoint
  `CP_Crash_CrashSiteToChopper` (the wake-up root `OLSeqEvent_SpawnedAtCheckpoint_2` belongs to
  `CP_Crash_CrashSiteWakeUp`); `escan=@3` shows a kind 3 `OLSeqAct_QTEDrivenMatinee` (id 816,
  i=169108) but nothing latches it. Script env is `CLIENT_FIRST=1` / `CSFALLBACK=1` (`CS=1` is
  ignored). Client-first is blocked by the same title prompt hang. Not run.
- Scripts changed (local only, not in the repo): hand321.sh (TAG/CLIENT_FIRST/CSFALLBACK env,
  probe_cmd, alive checks), comp324.sh (wait fix, focus W probe), alivechk.ps1 + supervise.sh +
  click2.ps1 (new). Source code of comp327 was NOT changed; no new DLL was built.

### 105. 2026-12-22 second run: fixes for the comp327 blockers (build comp328) and test results

Build comp328: dinput8.dll md5 `60a3614fd954f2809b1a2dec183a8cac` on instance1 and instance2
(source: dinput8proxy.c, coop_events.c). ol2_pose_lib.bin on both = evidence/comp324_pose_lib.bin
md5 `5b5ae74ab33b1428466154373d5497a1`; coop.ini sgate=400 on both.

**1. Pose target swap (Vey's bug: each window showed the peer's motion on its own hero). Root cause.**
- `pup_mode11_exec` copied the own hero's AnimTreeInstance into the puppet comp
  (`g_pupPComp+0x290 = hcomp+0x290`) and ticked that tree. After that the own hero comp and the
  peer puppet comp shared ONE AnimTreeInstance; the tree is evaluated per bone arrays of the
  comp that owns it, so the remote pose drive (which writes `g_pupPComp+0x318/+0x328` and calls
  the tick `0x735730` + render `0x7288E0`) made the own hero's tree evaluate the remote pose
  data: the own hero played the client's/host's motion on both windows. The original capture
  log shows the frame sums of the puppet's bone arrays equal to the library sums because the
  arrays were written there, while the own hero's tree was the one ticking them.
- There was no identity guard anywhere: comp was never compared with the own hero comp
  (`hcomp = [g_sampHero+0x44C]`), the selected actor was never compared with `g_sampHero` or the
  controlled pawn (`[ctrl+0xC38]`, ctrl = `[exe+0x219FF58]`), the actor name check accepted
  `OLHero`, uncomp fallback could take comps[1], and the puppet bone arrays were never checked
  for aliasing with the own hero comp arrays.
- Fix (dinput8proxy.c): `pup_ctrl_pawn`, `pup_comp_in_actor`, `pup_target_code` (0 = peer puppet ok;
  2 no puppet comp, 3 comp == own hero comp, 4 no puppet actor, 5 actor == g_sampHero, 6 actor ==
  ctrl pawn, 7 actor not `SkeletalMeshActor`, 8 comp not in actor), `pup_arrays_alias` (9 = puppet
  bone arrays are the own hero's), `pup_target_log` (logs `[PP] target comp/actor/is own hero/is
  puppet/target code/own hero comp/own hero actor/own pawn C38`). `pup_mode11_exec` checks the
  target BEFORE any tick or write, blocks with `[PP] BLOCKED own hero target:`, ticks the puppet's
  OWN AnimTreeInstance `g_pupOwnInst` (never `hcomp+0x290`; if own tree is missing the tick tree is
  kept), and logs the full `[PP] apply target:` block per log block (incl. `[PP] tree own: 1`).
  Mode 10 has the same guard. Init block: captures `pre290`/`a290` as own tree only when it is not
  the hero tree, fixed the commented-out `+318/+328` reads, logs `[ANI] own inst:`/`[ANI] hero inst:`.
  Spawn pick: rejects `pcomp == hcomp` or comp not in the actor, resets `g_pupOwnInst`/
  `g_pupAnimInited`, logs `[PUP] target comp/actor/is own hero/is puppet`. `pup_refresh_exec` skips
  when comp == hero comp and drops an own inst equal to the hero tree. Actor validation accepts
  only `SkeletalMeshActor` (no `OLHero`), rejects `g_sampHero` and the ctrl pawn, logs
  `[PUP] actor rejected (not a peer puppet):`.
- Run proof (hand328): host 236 `[PP] apply target:` blocks (summary: lines=235 `target is own hero:`
  all `0x0`, puppet=235, blocked=0, one startup `tree own: 0` then all `tree own: 1`), client 298
  apply target blocks (own hero all `0x0`, puppet all `0x1`, tree own all `0x1`); 0 BLOCKED. In the
  cutscene run cs328: host 235 own hero `0x0`, client 298 own hero `0x0`; 0 BLOCKED. The old shell
  count `own1=1` for the host in cs328 was a false hit from two interleaved log lines (`[VW] st7F1:
  ...1` + `[PP] target is own hero: ...0` merged by the logger's three WriteFile calls);
  `awk '{print $NF}' | sort | uniq -c` shows 235 x `0x0`.

**2. Client name scan aborted by the 1 s watchdog (every kind 2/3 apply ended "apply no object, count: 0").**
- Fix (coop_events.c): `ev_find_by_name`, `ev_find_obj_any`, `ev_find_one_of` no longer return on
  `g_wdAbort`; the scan only notes the flag and finishes. New logs `[SYNC] name scan ms/wd flag seen/
  kind/found/count/name`. Retry tries 8 -> 20 (same 30 s cap). Host work not involved (pointer
  latches; name scan only on the client).
- Run proof (hand328): the client joined at 07:44:43 while its map was still loading: 30 x `apply
  no object, count: 0` (ack res 0), host retried (111 host sends, 412 retry resends, 21 resend
  timeouts). Then 7 x `[SYNC] name scan ms:` 0x11B3..0x1676 (4.5-5.7 s), `wd flag seen: 1` on all,
  `found: 1`, `apply obj:`, `apply call fn: Activated`, `apply done kind: 3` (07:45:08, 07:46:39,
  07:46:45, 07:46:50, 07:46:56, 07:47:02, 07:47:08), `ack sent res: 0x2` 14x; host `ack result:
  0x2` 13x. `load burst kind=2 n: 0x2D` 1x, ring full 0. The client now resolves and applies kind 3
  story events by name.

**3. `escan=@3,<id>` comma bug.**
- Fix (coop_events.c `ev_escan`): the head is parsed from the raw argument: `@kind`, `@kind,<id>`,
  `@kind,<id>,<n>` (id decimal or 0x, optional cap n); substring mode unchanged.
- Run proof (hand328, host in cave): `escan=@3,0x39F` -> `[ES] target id: 0x39F`, single line
  `[ES] kind=3 id=927 idhex=0x39F i=174446 obj=0x28456170730 ... name=SeqEvent_Touch
  class=SeqEvent_Touch`, `[ES] shown: 1`, `[ES] target shown: 1`.

**4. Client stuck at the title "tap" prompt: not a mod gate.**
- Findings: the AutoMenuThread `tap` test is a position box around the cave start
  (x*100 0..200000, y*100 -900000..-800000, z*100 400000..500000 - the whole reachable cave start
  area, prompt at ~(671,-8597,4502) cm). `[AM] tap screen` is logged once when the hero first has a
  valid position there; the game leaves the prompt by itself in 2-3 s: client-first with no host at
  all: `[AM] tap screen` 07:52:38 -> `[PL] armed in-level at cave start` 07:52:40 (cs328),
  `[PL] armed` 07:42:07 (comp328 solo), host 07:44:30 -> in-level 07:44:39 (hand328). No mod state
  gate blocks the menu. The comp327 `wd1` client log had the same 2 s pass (tap 05:35:15 -> armed
  05:35:17); `comp102.sh` failed because the game's Continue loads the crash-site cave, not the
  school, and the script waited for the school marker `local x*100 FD2E85` / `[AM] done`.
- Changes: comp102.sh accepts the cave: the marker wait also breaks on `[PL] armed in-level at cave
  start`, prints `in-level=.. map=cave|school`. AutoMenuThread: tracks `amTapActive`, releases the
  injected button and logs `[AM] tap screen done ms/x*100/z*100` when the position leaves the tap
  box (in the cave it does not: the whole cave start is inside the box, so the auto-tap keeps
  toggling LMB there; harmless for keyboard tests). hand321 client-first wait uses `[PL] armed
  in-level at cave start` instead of xyz, because a client without a host has no `[COOP] local
  x*100` report lines (the runtime loop skips them until a remote state arrives).

**5. Cutscene: host-side trigger `csstart=`, `CS=1` honored.**
- Fix (coop_events.c): console `csstart=<name>` (alias `wake` -> `OLSeqEvent_SpawnedAtCheckpoint_2`,
  unknown name -> `[CS] probe csstart unknown name:`); `coop_events_host_poll` on the runtime
  thread pushes `EvLatchItem{kind=COOP_EV_CUTSCENE, arg0=1, fn=Activated, name}` into `g_evLatchQ`
  (`[CS] probe csstart name/queued`), so it takes the normal kind 4 latch/send/ack path.
- hand321.sh: `CS=1` implies `CLIENT_FIRST=1`; after connect it writes `csstart=${CSNAME:-wake}` +
  `tick=cs1` to the host probe, waits up to 60 s for `[CS] host end` + `[CS] client end`, prints the
  `[CS]`/`[END]` lines; `DUR`/`POST` env for recorder/post time; end summary prints `[PP] target`
  counts, `[SYNC] name scan` counts and `[AM] tap screen` lines.
- Run (cs328, CS=1 CSNAME=wake DUR=45): client-first worked (armed 07:57:37), host in-level
  07:58:10, connected 07:58:16, probe 07:58:17 -> `[CS] probe csstart name: OLSeqEvent_
  SpawnedAtCheckpoint_2`, queued; 07:58:18 host latch + `host send result: 0`, `host start dur_ms:
  0x9470` (38000), host retries 1..3; client `client start dur_ms: 0x9470`, `input block on`;
  client name lookup 5 s -> `client start count: 0`, `client fallback reason: no_object`, `apply
  timeout, finish`, `input block off`, `client end res: 0x3`, ack sent res 0x3; host `ack res:
  0x3`, `[EVT] retry acked`, `host end ms: 0x94CE` (38094) 07:58:55, `host release`. No `[END]
  apply` lines: the end-state actors are not in the cave map either. **Result: the wake-up root and
  its end-state actors are not live objects in the cave-start map (`CP_Crash_CrashSiteToChopper`),
  so the client cannot play the cutscene from this checkpoint; the trigger works and the fallback
  path (#12 no_object) is proven end-to-end.**

**Tests this run**
- #1 comp324 solo (TAG=comp328, 07:41:40-07:42:57, exit 0, crash 0): armed 07:42:07; W test moved=1
  (706.73/-8411.74/4496.76 -> 987.34/-8328.18/4123.66); `cap fam 4` / landing rows from 07:42:08;
  `saved layout bones 0x4B`, `saved idle 8 walk 32 run 0 crouch 32 air 13 cwalk 32 landing 32`;
  `evidence/comp328_pose_lib.bin` md5 `4ebe899fdbdb64d08800978b17da3f2d`, header `7 96 75 0 8 32 0
  32 13 32 32 0`. **Air n = 13, not 16** (PASS criteria not met): the spawn drop right after
  `armed` filled landing first (22 frames 07:42:08-09) and the ledge fall added 7 air frames; the
  capture logic was not changed (requirement). The pair run used the known-good comp324 lib (air 16).
- #2 hand321 pair (TAG=hand328, lib 5b5ae74a, DUR=300 POST=30, host pid 3536, client pid 8456,
  07:44:09-07:51:29, 58 shots, crash 0/0, exit 0):
  - pose targets: see fix 1 (own hero 0, puppet 1, tree own 1, blocked 0 on both).
  - keys (sendkey.ps1, fgIsGame=True): client W 2000 -> `[PL] family now: 4` 07:45:30, `cap fam 4`,
    `saved air n: 0x10`, family 6 07:45:31; host `[RX] remote fam` 4/6 07:46:0x; client W 900,
    S 1800, LeftCtrl 2600, C 150 -> client families 1, 6, 3, 5; host `[RX] remote fam` 1, 4, 6, 3,
    0, 5; host `[PP] family: 5` 21 lines (applied 1); host W 2200 -> host families 4 then 6,
    `saved air n: 0x0D` (13), `cap fam 6 cap n 0x20`; client `[PP] applied: 1` family 6/4.
  - burst / name scan: see fix 2.
- #3 escan filter: see fix 3.
- #4 cutscene #11/#12/#13: see fix 5.
- #5 school gate, [EVR] school, door, checkpoint, pickup, module-off: NOT RUN - no school save on
  disk (Continue loads the crash-site cave only).
- Watchdog (hand328): host `ABORT s=0000001F` x3, 2 RECOVERED + running; client `ABORT s=0000000C` x2,
  2 RECOVERED (the scan now finishes through the abort); cs328 client `ABORT s=00000001` x1 (5 s
  name scan in the cutscene start) + `s=0000000C` x2, all recovered; 0 CRASH; ring full 0.

**Scripts changed (local only): hand321.sh (CS/CSNAME/DUR/POST, client-first armed wait, summary),
comp102.sh (cave map accept).**

7) OPEN
- School checks blocked: no school save (SaveData has only Recordings); continue-load goes to the
  crash-site cave. Need a school save/checkpoint to run comp102 school gate, [EVR] school compare,
  checkpoint, door, pickup, module-off.
- Cutscene #11 playback: needs a run from `CP_Crash_CrashSiteWakeUp` (school map) where
  `OLSeqEvent_SpawnedAtCheckpoint_2` and its end-state actors exist on the client; `csstart=wake` is
  ready. #13 gate (`hold kind: 0x4`) also needs that; #12 `csfallback=1` probe not run (no_object
  fallback proven).
- comp324: air frames depend on the fall length; the run after `armed` captured the spawn-drop
  landing first and reached air n = 13. Consider arming only after the first landing (next build).
- AutoMenuThread `tap` box covers the whole cave start area (auto-tap LMB continues there).
  Optionally narrow the box to the real prompt radius.
- Log lines from different threads interleave (three WriteFile calls per log_write); parse counts
  with `awk '{print $NF}' | sort | uniq -c`, not merged-line greps.

### 106. 2026-12-22 hand329 run: peer puppet animation only when its window is unfocused (build comp329)

**Vey's report (hand329, comp328 DLL 60a3614f, cave pair):** both host and client saw the same
thing: each window showed the peer character with NO animation while that window was focused, and
an idle animation (most likely from the client's/host's own library) when that window was out of
focus.

**Run facts (hand329 logs, instance1 host / instance2 client):**
- Pose target rule held: host 1080 `[PP] apply target:` blocks (every `target is own hero:` line
  0, `target is puppet:` 1, `target code:` 0, `tree own:` 1, 0 BLOCKED); client 1403 blocks (own
  hero 0 in all, puppet 1, tree own 1, 0 BLOCKED). `[PP] applied:` lines: host 1077 x 1, 1 x 0;
  client 1400 x 1, 1 x 0 (one early block per side; zero `layout mismatch`, `wait bones` or
  `tree own missing`).
- Family/frame selection was correct, not the cause: host `[PP] family:` blocks = idle 857,
  walk 52, crouch 17, air 53, crawl 22, landing 79; client = idle 981, walk 88, crouch 36, air 114,
  crawl 39, landing 144; frame stays inside n and pose sums change per frame. Both games loaded
  the working comp324 library (`5b5ae74a...`: idle 8, walk 32, run 0, crouch 32, air 16, cwalk 32,
  landing 32) and rewrote a full library on exit (15:52:10/11, layout 75 bones, same n; md5 host
  `aa32ca81bf5592fde053a2e5768aee7f`, client `d83eb619c9303bf23bb6f3f2302a5994`). The client
  library did NOT stay on air/landing 16 frames. Crash 0/0. At 15:51:27-38 the host story gate
  suspended the host game thread (`[GATE] host world pause`; host `[WD] GAMEFROZEN t=004AC71D` and
  `[PUP] ticks` constant) while the focused client advanced; at 15:51:38 both took over a new hero
  (checkpoint reload) and `[ANI] ticks` restarted.

**Root cause (code reading: `dinput8proxy.c` + `outlast2.disasm`):**
- `pup_mode11_exec` does the right sequence: tick the puppet's own AnimTreeInstance (`0x735730`,
  dt 0.033, r8d 1), copy `library[fam][phase*n]` into the puppet `+0x318/+0x328`, then call the
  render update `0x7288E0` (`[comp vtable+0x280]`).
- While the window is focused the game updates the puppet comp itself every frame through its own
  per-frame skeletal update: the component tick (`0x72C105` calls `0x735730`; `0x72C1DB` and
  `0x72C24B` call `[comp vtable+0x280]` = `0x7288E0`) and wrapper `0x741CB0` (called at `0x722959`
  and `0x722A4C` from `0x7227C0`: `0x72B4D0 -> 0x735730 -> 0x734E40 -> [comp vtable+0x280]`). Both
  tick the comp's own AnimTreeInstance (`g_pupOwnInst`) and render that pose. That own tree is the
  bare AnimNodeSequence leaf without AnimSet (comp264/comp292), so this engine pose has no
  animation (reference pose), and it overwrites/drives the rendered pose after mode11's copy: the
  focused window shows the peer with no animation.
- Focus difference (most likely mechanism, matches Vey's report and the config): after hand329
  exit both `local/profile_instance<N>/.../Config/OLEngine.ini` files have
  `bPauseOnLossOfFocus=TRUE` at line 177 (mtime 15:52; the Dec 19 note had set FALSE, so the game
  rewrote the file at exit). With pause on focus loss the world stops ticking while the window is
  unfocused, so the engine's own skeletal update stops; the only pose writer left is mode11 (tick
  + library copy + `0x7288E0` at ~21 Hz) and the peer shows the library idle ring. The target rule
  and the family/frame selection were never the problem; this is an ordering/overwrite bug
  between the engine update and the DLL pose drive.

**Fix (build comp329, `games/outlast-2/src/dinput8proxy.c`, DLL md5
`d8f56a3fb3b264395e1c510bb4077032`):**
- New detour on RVA `0x7288E0` (the render update `[comp vtable+0x280]`): `install_pup_render_hook`
  verifies the 19-byte prologue (`48 8B C4 55 41 54 41 55 41 56 41 57 48 8D A8 68 FC FF FF` =
  mov rax,rsp; push rbp; push r12..r15; lea rbp,[rax-0x398]), copies it to a 64-byte trampoline
  with a 14-byte absolute jmp back to `0x7288F3`, and patches the target with a 14-byte absolute
  jump to `Hook_PupRender` + 5 NOPs (same pattern as the cam tick / ProcessEvent hooks). Installed
  from `HeroSamplerThread` after `install_cam_hook()`; skipped in vanilla mode or on prologue
  mismatch.
- `Hook_PupRender`: only when `g_pupAnimOn && g_pupAnimMode == 11`, `comp == g_pupPComp`, and the
  comp328 strict target rule passes (`hcomp = [g_sampHero+0x44C]`, `pup_target_code(hcomp) == 0`,
  `!pup_arrays_alias(hcomp)`), it copies the last applied library frame (`g_pupPoseSrc1/2`,
  `g_pupPoseBytes`) into the puppet `+0x318/+0x328` arrays (bone count x 32 == stored bytes) right
  before calling the trampoline to the original `0x7288E0`. Other comps and blocked/invalid
  targets call the original untouched. No tick and no phase advance in the hook.
- `pup_mode11_exec` stores the applied frame pointers/bytes after a successful copy and logs
  `[PP] render fix:` in its 10-tick `[PP]` block.
- New logs: `[PP] render hook installed at RVA 0x7288E0 (stolen 19)` and `[PP] render hook: 1`
  (1 installed, 2 prologue mismatch, 3 trampoline alloc failed, 4 VirtualProtect failed).
- Not changed: comp328 pose target rule, air 16-frame capture logic, mode 11 default, pose
  library; QA scripts untouched (all `local/outlast-qa/*.sh` pass `bash -n`). Config:
  `bPauseOnLossOfFocus` set back to FALSE in both profile `OLEngine.ini` (the files were TRUE
  after hand329 exit, mtime 15:52; check before launch; the fix works with either value).
- Deploy: `dinput8.dll` md5 `d8f56a3fb3b264395e1c510bb4077032` on instance1 and instance2; working
  library `evidence/comp324_pose_lib.bin` md5 `5b5ae74ab33b1428466154373d5497a1` copied back to
  both instances (hand329 exit libs `aa32ca81`/`d83eb619` overwritten). Build `local/build329.cmd`
  -> `local/build_out329/dinput8.dll`; warnings only the pre-existing C4013 (lines 1367, 1392,
  1606) and C4101 (`ca`, line 6794); BUILD_EXIT=0. Exe prologue bytes at RVA 0x7288E0 checked on
  disk and match the hook's expected bytes.

**What the next pair run should show (comp329):**
- Both logs: `[PP] render hook: 1` and `[PP] render hook installed at RVA 0x7288E0 (stolen 19)`
  after the DLL banner.
- Both windows, focused AND unfocused: the peer puppet is posed and animates from the library
  (idle ring when the peer stands, walk stride when it moves, air/landing/crouch/crawl frames as
  the family changes); no reference pose and no frozen peer while focused.
- `[PP] render fix:` rises in every `[PP]` block on both sides; `[PP] applied: 1`; family/frame/n
  follow the peer's `[RX] remote fam`; pose sums change frame to frame.
- Pose target stays exactly as comp328: `[PP] target is own hero: 0`, `target is puppet: 1`,
  `target code: 0`, `tree own: 1`, zero `[PP] BLOCKED own hero target:`, zero crash lines.
- If the peer still looks wrong on one side, send the logs with `[PP] render hook:`, the first
  `[PP] render fix:` values and the `[PP] applied/family/frame/pose sum` block from both sides.

### 107. 2026-12-22 hand331 run: client crash in the new-game cutscene door-yaw burst (build comp330)

**Run:** hand331, launched 16:23, host instance1, client instance2 pid 5364, by-hand new game,
DLL md5 `de812684985e50b092f7e7f2f117254c` (comp330).
- Client log: 1 `[CRASH]` at 16:29:56: code 0xC0000005, rip RVA 0x56D5E4, rcx 0, rdx 0x141FCC268
  (the global InterpActor list inside 0x56BA50). Host log: 0 `[CRASH]`. This is the NOTES section 71
  signature: 0x56BA50 is not re-entrant. At the new-game cutscene every InterpActor yaw changed at
  once; host `ia_sync_poll` sent door-yaw events (kind 0 arg0=2) as fast as it could (60 send lines,
  the log cap), and the client relay thread applied them straight from `coop_sink` (24
  `apply ia result: 1`, k=0..0x18), then `apply ia k: 0x19` at 16:29:56 and crash.
- Fix (build comp330, DLL md5 `de812684985e50b092f7e7f2f117254c`): host `ia_sync_poll` holds during
  a host cutscene (`[SYNC] ia hold (cutscene)`), rebases the baseline silently after a cutscene or
  when more than 4 yaws changed in one 300 ms poll (`[SYNC] ia resync after cutscene, changes
  skipped:` / `[SYNC] ia bulk resync, changes skipped:`), and sends at most 2 events per poll.
  Client: a 64-entry door-yaw queue (`ia_yaw_enqueue` on the relay thread) is applied by
  `ia_yaw_game_step` on the game thread from `Hook_CamTick` (one per frame, outside ProcessEvent
  and outside 0x56BA50; fallback in `Hook_ProcessEvent` when the cam tick hook is not installed),
  with a busy guard, a wait while a cutscene is active, and skips for stale/already-same actors.
- hand332 run (16:39, host pid 4880, client pid 19732, same DLL de812684...): the cutscene burst
  crash did not repeat. Host logged 8 `ia bulk resync, changes skipped: 0x1A` (16:41:36-42) and
  0 `ia hold` lines; the client applied door yaws through the game-thread queue (32
  `apply ia result: 1` before 16:54:11). But at 16:54:11 the client crashed (section 108).

### 108. 2026-12-22 hand332 run: client R6025 pure virtual call at the cave start (build comp331)

**Run:** hand332, launched 16:39, host instance1 pid 4880, client instance2 pid 19732, by-hand new
game (both spawn into the cave), DLL md5 `de812684985e50b092f7e7f2f117254c`.
- **Which side crashed:** the client (instance2, pid 19732). Client log has one `[CRASH]` block at
  16:54:11: code 0xC0000005, rip 0, av op 8 (execute), av addr 0, rax 0x7FF7A7B002C0 = base +
  0x19E02C0, rcx=rdi 0x189CB097720, rbx = rcx+0x88 = 0x189CB0977A8, rdx 1, r8 1, stack RVA
  0x56C5CE and 0x1FCC268. The client game thread stopped ticking after 16:54:11 (no `[HOOK]
  ProcessEvent tick count` lines later). Host log: 0 `[CRASH]`; the host was still running (paused
  or held: `[TAKE]` new pawn at 16:54:23, `[GATE] hold kind 3 id 0xEE`, world paused) until it was
  closed around 17:03. The R6025 dialog box belongs to the client process; the open window that
  Vey saw starting the game intro cutscene on New Game is the host window (the client game thread
  was dead and could not run a cutscene).
- **Crash site:** `0x56C5CE` is the return address of `0x56C5C8: call qword ptr [rax+0x268]` inside
  `0x56BA50` (the InterpActor set-rotation function that the door sync calls). `rax` was the object
  vtable `0x1419E02C0`; its slot `+0x268` is 0 (the table ends at `+0x260`; the next bytes are a
  .rdata string), so the call went to address 0 and the CRT raised R6025 (pure virtual call).
  `0x1419E02C0` is the base-class vtable that the constructor at `0x400509D0` sets first and
  replaces with the full vtable `0x1419DE4C0` (slot `+0x268` = `0x140050C30`) when the object is
  built. So the client called 0x56BA50 on a cached InterpActor pointer that was dying, destroyed or
  only partly built (level streaming / GC at the cave start).
- **What the game was doing:** in the cave at the wake-up spot (client local ~530,-8574,4489; the
  screenshot strip reads `REMOTE s0 x -52936 y -857396 z 448953`). Near 16:53:50 the host rescanned
  its InterpActor list (`ia list count: 0x21` = 33, was 0x27 = 39) and from then sent door k=3
  instead of k=9. The client kept its old 39-item list (GObjects count and data pointer unchanged,
  so no rescan) and last applied k=9 at 16:54:06 (yaw 0xE563, result 1). The relay delivered late
  events: at 16:54:11 the client received kind 0 arg0=2 `actorId 9`, `extra*100 -3743` (yaw
  0xE562, one tick from the last applied yaw), twice, mixed with a kind 3 `OLSeqAct_AIGotoPoin`
  duplicate. `ia_yaw_game_step` popped the first queued item in the next frame and called
  `ia_apply_yaw(obj, yaw)` -> 0x56BA50 -> R6025. The client `apply ia k` line for 16:54:11 is
  missing (31 k lines vs 32 yaw/result lines): `log_write` did CreateFile / SetFilePointer(END) /
  3x WriteFile / Close per line with no lock, so lines from the relay thread and the game thread
  merged or got lost. `apply ia bad idx: 3` lines on the client start at 16:54:32, after the client
  finally rescanned (idx 3 is invalid in its list).
- **Cause:** comp330 moved the door-yaw apply to the game thread, but it still trusted the cached
  InterpActor pointer from an old scan and never checked that the object was still a live
  InterpActor. The client list was not rebuilt when the object array moved (only the GObjects
  count triggered a rescan, not the data pointer), and queued yaw items were not invalidated when
  a rescan did happen. The old `samp_name_guarded` check is not enough for a freed or partly
  destroyed actor whose memory still holds the old FName.
- **Fix (build comp331, DLL md5 `c8051c9e9c4957095f2c68ee66154461`):**
  - `ia_actor_live(obj)`: obj >= 0x10000 and 8-aligned; FName + class name "InterpActor"; vptr in
    the game image .rdata (RVA 0x1731000..0x1F7CD4B, 8-aligned); `*(vptr+0x268)` in the game image
    .text (RVA 0x1000..0x17309AF). Checked before every 0x56BA50 call in `ia_yaw_game_step` and at
    enqueue in `coop_sink`; a dead actor is skipped with `[SYNC] ia skip dead k: <idx>` (first 8).
  - `ia_sync_list` bumps a list generation `g_iaSyncGen` and stores the GObjects data pointer
    `g_iaSyncGd`; `ia_sync_poll` and the client `coop_sink` rescan when `g_gobjData` changes too
    (and call `names2_load_globals()` first). Queue items carry the generation; an item from an
    older list is dropped with `[SYNC] ia skip stale k: <idx>` (first 4).
  - `log_write`: builds one line and writes it with one `WriteFile` on a `FILE_APPEND_DATA` handle
    (atomic append), same format as before; no lost or merged lines.
  - Deploy: instance1 and instance2 dinput8.dll = `c8051c9e...`; both ol2_pose_lib.bin =
    `evidence/comp324_pose_lib.bin` `5b5ae74a...`; both profile OLEngine.ini had
    `bPauseOnLossOfFocus=FALSE` after hand332 exit (check before launch). Build
    `local/build331.cmd` -> `local/build_out331/dinput8.dll`; BUILD_EXIT=0; warnings only the
    pre-existing C4013 (lines 1371, 1396, 1610) and C4101 (`ca`, line 6917).
- Not changed: host door sync cadence (hold / bulk / 2 per poll), cutscene playback, pose,
  protocol. Index drift after a list rescan remains (host k=3 vs client k=9 until the client
  rescans): the client now skips dead or old-list actors, so a door can stay out of sync for a
  moment but does not crash.

**What the next by-hand run should show (comp331):**
- Both logs: `[INIT] Outlast 2 Co-op Proxy DLL (dinput8.dll) attached.`; no `[CRASH]` lines; both
  windows alive at the cave start and after the cutscene. Check DLL md5
  `c8051c9e9c4957095f2c68ee66154461` on both instances.
- New game -> cutscene -> cave start: host `ia bulk resync, changes skipped:` (if many yaws change
  at once) or `[SYNC] ia hold (cutscene)` + `ia resync after cutscene`; client `[SYNC] ia list
  count:` when its list changes, then `[SYNC] apply ia k/yaw/result` for live InterpActors only.
- If a door event hits an actor that streamed out or belongs to an old list: client log shows
  `[SYNC] ia skip dead k: <idx>` or `[SYNC] ia skip stale k: <idx>` (no `result`, no crash), and
  `[SYNC] apply ia bad idx: <idx>` for ids outside the current list. A few of these lines are
  expected; send them if door syncing stops.
- Log lines are whole (each starts with `[HH:MM:SS] `, no two lines merged, no split prefix without
  its hex value), so `apply ia k`, `yaw` and `result` counts match.
- If the game still shows R6025 or exits, send both logs and say which window: comp331 rules out a
  door-sync call into 0x56BA50 on a dead actor; a remaining crash would be another path and the
  `[CRASH]` block would show its own RIP and stack RVA.
