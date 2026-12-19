# Trails in the Sky 1st Chapter: co-op design (draft, 2026-12-18)

Game: Steam app 3375780, build 26315989, `sora_1st.exe` SHA-256 `ec33364e88a1b3a47b329fba5c11ea01a08296e1dc8bc73375b1b9a8250a4513`,
x86-64, in-house engine (FDK). Evidence and addresses: [NOTES.md](NOTES.md). Nothing here is shipped or fully tested.

## Goal
Friends play the campaign together online. First target: **two players, one party**. Each human owns a party member's command turns
(Estelle and Joshua at the start); the field is led by one player. Everyone owns the game on Steam (the exe starts Steam with the real app id).

## What the evidence supports (all from this one build, Proton, early game)
Observed:
- Gamepad input is read in one place: a per-frame function (`FUN_14057e920`, RVA offset in NOTES) calls XINPUT1_4 ordinal 2 for slots 0..3.
- A proxy `XInput1_4.dll` loaded next to the exe replaced that data, and injected presses drove the title menu, the field screen (map) and the
  battle command menu for both party members (owner-reported; log lines match).
- A hook at the command-begin function (RVA 0x5e2f0) fires once per command phase for **both** sides. `*(*(ctl+0x328)+0x1d38)` is the acting
  character; its stats struct holds id (+0: 0 Estelle, 1 Joshua, 60000+ enemies), level (+4), exp (+8), HP/maxHP (+0xc/+0x10), CP/maxCP (+0x14/+0x18).
- The game reads slots 0 and 1 and a single physical pad shows on both.
Unknown (blocks parts of the design):
- Whether a battle is deterministic: same save + same inputs -> same outcome on two machines (RNG, frame-time dependence, animation timing).
- A reliable "command phase ended" signal (only the begin hook is known). The 9 s auto-A override on Estelle did nothing; the cause is not found.
- Mouse/keyboard path; what a larger party (later in the game) looks like; Linux/Proton versus Windows differences.
- Steam networking from inside this exe (interfaces exposed to a proxy DLL, behaviour under Proton).

## Options
| | Idea | Needs | Main risk |
|---|---|---|---|
| A. Seat router (no network) | One game instance. The proxy routes the pad of the seat that owns the acting character into slots 0 and 1. Remote friends join by Steam Remote Play Together (video stream, Steam gives the guest a virtual pad). | Owner table id -> seat, turn-end signal | Remote Play eligibility and latency are unverified; only the host needs the game. |
| B. Input replication | Every player runs their own copy from the same save. Each machine sends the owner's pad input; every copy applies the same input stream at the same game moments. | Deterministic battles, a sync point per turn, state hashes | If battles are not deterministic, copies drift. |
| C. State sync | Host plays; guests' copies are overwritten with host state. | Reverse engineering of every state structure | Very large; save/state format unknown. |

Recommendation: do **A first** (cheap, testable on one PC with bots, proves the ownership rules), and decide B or C only after the
**determinism experiment** below. C is the fallback and is not planned.

## Components (A and B share them)
1. `XInput1_4.dll` proxy (exists as `tools/coop-probe`). Forwards ordinals 2 and 3; hooks command-begin; reads the acting character id.
2. Ownership table: stats id -> seat (host / guest). Default Estelle -> host, Joshua -> guest; swappable in a small config. Enemy turns and the field belong to the host.
3. Input source per seat: in A a local pad (slot 0 = host, a second device = guest); in B the network.
4. Router rule: while the acting party member's seat is S, the game sees S's pad state in slots 0 and 1 (both, because the game mirrors them); otherwise the host's.
   A seat's own pad must be ignored outside its turn (so a guest cannot move the host's field leader).
5. Turn gate (B): at command-begin a copy sends `TURN_BEGIN {turn_no, char_id, state_hash}` and waits until all copies reached the same turn before applying input.
6. Trigger-file injector (exists) is the bot interface for tests.

## Wire protocol for B (draft, not implemented)
Transport: Steam networking from the game's own session (playbook: networking-steam-spacewar.md, "game's own app id", poll instead of callbacks), friends-only lobby, version check of exe SHA-256 and DLL version in `HELLO`.
Messages (little endian): `HELLO{ver, exe_sha256, save_hash}`, `INPUT{turn_no, seq, tick_offset_ms, buttons u16, lt u8, rt u8, lx ly rx ry i16}` on change plus 10 Hz keepalive,
`TURN_BEGIN{turn_no, char_id, hash}`, `TURN_END{turn_no, hash}`, `DESYNC{turn_no, local_hash}`, `BYE`.
`hash` = FNV-1a over the party and enemies' HP, CP, level, exp read from the stats structs after each turn.

## Tests (AGENTS.md rule 11: bots, not the owner)
1. Seat router with bots: two trigger-file streams (host/guest) drive a scripted battle; assert the right seat's input moved the right character each turn (log lines `TURN`, `OWNER`, `INPUT`).
2. **Determinism experiment (decides A vs B):** record the input stream of one battle from a fixed save, replay it twice on two clean prefixes, compare the per-turn state hash. Run 10 times; any mismatch means B needs more than input replication.
3. Network chaos (later): 100 ms jitter and 5% loss on the input channel via the repo's chaos tools; convergence checks as in `playbook/bots-and-playbooks.md`.
Honesty rule: until these run, the status stays `untested`/`partial`.

## Phases and exit criteria
0. (done) Find the input choke point and the acting-character pointer. 
1. Turn-end signal and a repeatable single-turn bot test. Exit: 20 scripted turns, 0 wrong-seat inputs.
2. Seat router with two local pads; owner swap config. Exit: a full battle played by two seats, log shows correct ownership every turn.
3. Determinism experiment. Exit: a yes/no with run counts.
4. Pick B (network input) or A with Remote Play; build the transport on the game's Steam session; QA with chaos.
5. Ship: one installer per OS (Windows, Linux/Proton overrides), hash-checked, uninstall, README with known issues.

## Risks
- Anti-tamper or updates: a Steam update that changes `sora_1st.exe` breaks every address; the proxy checks the hook prologue and refuses otherwise (implemented), and the install must pin the exe hash.
- The Linux install needs `WINEDLLOVERRIDES="XInput1_4=n,b"`; a one-click launcher is needed for friends.
- Enemies and drops are random; story scripts and field events are not touched by this design, so a guest sees what the host's copy shows only in option A.
- Larger parties later in the game (more than two controllable characters) need a many-to-one owner table.

## Decision after the determinism experiments (2026-12-18)
- Pad replay works (see NOTES.md), but identical input did not reproduce the same field outcome: a replayed walk missed the enemies met in the recording. Option B is not viable without state sync. Not ruled out for battles only; unknown.
- Build option A first: one game instance, ownership table (Estelle = id 0, Joshua = id 1), each seat's pad routed to the acting character's slot; remote friends join through Steam Remote Play or a similar stream. Nothing in A needs determinism.
- Keep the record/replay tooling as a test harness (bot input for QA), where exact reproduction is not required.
