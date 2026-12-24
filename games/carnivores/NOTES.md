# Carnivores (PC port): research notes

Technical log behind [README.md](README.md). Conventions, matching [playbook/networking.md](../../playbook/networking.md):
**(unverified)** = no source confirms it, or only a weak one did. **(judgment)** = advice from this
write-up, not a cited source. Everything else below is either read directly from the published
modding docs, read from this game's own mod files, or something the author of this entry ran and
watched the result of.

Unlike some other entries in this hub, **no reverse engineering was done here** - no disassembly,
no memory addresses, no decompilation. The engine is closed source (Tatem Games' mobile "DinoHunter"
codebase, ported to PC) and nothing below claims otherwise. Everything about how the game's own
netcode works comes from its publicly documented Lua API, not from inspecting the binary.

## 1. Game identity

- PC port build 2.5.0. `carnivores.exe` SHA-256
  `18b142fc85de4d11d283e4d3e5cef3bdc2c64d7f5392e43b620d56d1ffbc1743`.
- Modding layer: `github.com/DinoHunter213/Carnivores-Modding-API` - a Lua API the port exposes to
  files under `mods/<name>/main.lua` + `mod.json` (`"api": 2` or `3`), not a source leak of the
  engine itself. No engine source was found anywhere **(unverified; absence, not proof)** - searched
  GitHub by org/repo name and by "carnivores pc port" / "dinohunter" text, 2026-12-04.
- A separate, unrelated project exists for the *original* 1998 Carnivores 2 engine: a 2013 Assembla
  leak mirrored at `github.com/carnivores-cpe/Carnivores-CPE`. Real C++, read in full while
  researching an unrelated single-player AI question for this same install. Confirmed to be a
  different codebase (DOS/early-Windows era C, not this port's mobile/Lua one) and not
  multiplayer-related - mentioned only so nobody confuses the two "Carnivores" source trails.

## 2. Prior art

- No other co-op project for this specific PC port was found: searched this hub's directory and
  issues, GitHub (repo name, "carnivores coop"), 2026-12-04. Nothing on ModDB/Nexus either (neither
  site has a page for this port at all, as opposed to returning zero results).
- The game ships **real built-in multiplayer already** - this is the main fact that shaped the whole
  approach. The modding docs (`modding/api/net.md`, `modding/guides/network.html` in the API repo)
  describe a working Lua `net.*` table, not a stub:
  - `net.host(port?, name?, maxPlayers?)` / `net.join(address, port?, name?)` - star topology, UDP,
    default port 27015, host-authoritative, max 8 players, no NAT traversal, no encryption.
  - `net.sync(on?)` / `net.huntRemotes(on?)` - once enabled, creature state and hit events mirror
    between players automatically; a mod does not hand-sync any of it.
  - `net.discover()` / `net.lanGames()` - LAN broadcast discovery.
  - `net.send` / `net.on` - custom messages between peers (used below for the password gate).
  - `net.kick`, `net.connected()`, `net.allowed()` / `net.request(reason)` (a runtime permission
    prompt the docs say a mod must pass before using any `net.*` call).
  - This means the actual gap for this game was never "write netcode" - it was "make the existing
    netcode reachable without both players sitting at the same router."

## 3. What was built

### coop_hunt (Lua mod, extends what already existed)

- `H` / `J` / `L` (host / direct-IP join / LAN auto-join) call `net.host` / `net.join` /
  `net.discover`+`net.lanGames` directly and already existed before this pass.
- Added this pass: an optional shared-password gate over `net.send`/`net.on` (host kicks anyone who
  doesn't echo the right string within `AUTH_TIMEOUT` seconds - a casual deterrent, explicitly not
  security, since the underlying connection is unencrypted per the docs above), and an `I` key that
  calls `net.join("127.0.0.1", STEAM_RELAY_PORT, name)` instead of a real address - i.e. the only
  thing `I` does differently from `J` is point at the relay below instead of a real IP.
- Self-test performed: all 15 installed mods (this one included) reload with zero Lua errors on a
  fresh launch with stdout/stderr captured. This proves the script loads and the API calls it makes
  are spelled correctly; it does not exercise any networking path.

### steam_relay (standalone helper, not a Lua mod)

The Lua API has no sockets/Steam access, so this can't be a mod - it's a separate process the player
runs alongside the game, following this hub's own
[Steam Spacewar relay pattern](../../playbook/networking-steam-spacewar.md) (AppID 480, the
"HXCoop" pattern: a local relay process on each side, talking Steam to its counterpart and plain UDP
to the game).

- **Host side:** opens one local UDP socket per remote Steam peer, each `connect()`ed to the game's
  own listening port (`127.0.0.1:27015` - exactly where `net.host` already listens, so hosting
  itself needed no game-side change).
- **Join side:** binds one local UDP port (`127.0.0.1:27016`) that `net.join` is pointed at (via the
  `I` key above) instead of a real IP.
- **Transport split:** game traffic relayed unreliable, on its own channel; a separate reliable
  channel carries keepalives both directions with an idle-timeout check on both sides. (Earlier in
  this pass the keepalives were unreliable and only the host side checked for a silent peer - both
  were changed to match the playbook's own pitfalls list, §6, before any live test, not because a
  test caught them.)
- **Lifecycle:** both sides call `LeaveLobby` and clear rich presence on exit, instead of relying on
  the process dying to clean that up implicitly (same playbook section).
- **Launches the game for you:** the Lua mod sandbox explicitly blocks `os.execute`/`io.popen`/any
  process launch (`modding/scripting.md`, `modding/api/globals.md` in the game's own modding-API
  repo: "Mods cannot touch the computer outside the game: no `io`, no `os.execute`..."), so
  `coop_hunt` cannot start `steam_relay` and `steam_relay` cannot be told to join from inside the
  game either. The relay runs first and starts `carnivores.exe` itself instead (skipped if already
  running, via the same process-snapshot check as the watchdog below), which is the only direction
  the sandbox allows. The watchdog that exits the relay once the game closes had to change to match:
  it previously exited immediately if the game wasn't running yet, which would have raced the game's
  own startup time and killed the relay before the game it just launched ever appeared in a process
  scan; it now only arms once it has actually observed the game running at least once.
- **Packaging:** `steam_api64.dll` loaded dynamically via `ctypes.WinDLL` from Python (Steamworks
  flat C API, no Valve SDK headers needed) and the whole thing compiled with
  `PyInstaller --onefile` so a player doesn't need Python installed. The onefile build needed one
  fix before it would work at all: `__file__`-based path lookup resolves inside PyInstaller's temp
  extraction directory in a frozen exe, not next to the real `.exe`, which would have broken the
  `steam_api64.dll` lookup silently. Fixed with a `sys.frozen` check before computing the DLL search
  path, then re-tested against the actual compiled `.exe` (not just the `.py`) to confirm the fix,
  not just reasoned about.
- **Self-test performed (both the `.py` script and the compiled `.exe`, same result both ways):**
  run against one real, already-logged-in Steam account. `SteamAPI_InitFlat` returns success, a real
  SteamID64 comes back, `CreateLobby`'s `LobbyCreated` callback fires with a real lobby id and the
  host-side log prints it. This confirms the Steam plumbing and the frozen-exe DLL path on one
  machine; it does not confirm that a second peer can actually join that lobby, or that game UDP
  packets actually cross the relay once a second peer is attached.
- **Not built:** a mock `steam_api64.dll` for one-PC two-"player" testing, despite the playbook
  describing one (§5.2). Judgment call: it would need a C compiler toolchain and roughly the scope
  of the KeeperFX mock it points to (~400 lines of C) for a helper this small, and the playbook
  itself is explicit that even a mock doesn't remove the need for a real two-account test - so it
  would only have saved iteration time, not replaced the one test that actually matters. **(judgment)**

## 4. Test evidence

No bot, no multi-instance launcher, no shared-state assertions exist for this game - everything run
so far is manual, listed exactly so nobody overstates it:

| What | How | Result |
|---|---|---|
| All 15 mods load (incl. `coop_hunt` 1.3) | Fresh launch, stdout/stderr captured | 0 Lua errors |
| `steam_relay.py` against live Steam | Run directly, one real account | Init OK, real SteamID64, real lobby id |
| `steam_relay.exe` (compiled) against live Steam | Run directly, same account | Same result as the `.py` - confirms the frozen-path fix |
| `launch_game()` starts `carnivores.exe` when not running | Called directly (`carnivores.exe` confirmed not running first), checked via a process list | Game process appeared (new PID), 0 Lua errors on that launch |
| `launch_game()` does not double-launch | Called again while the game from the row above was still running | Returned immediately, no second process, nothing logged |

**Not run, at all:** a session with two Steam accounts; any UDP packet actually observed crossing
the relay between two game copies; join/leave/rejoin; a host disappearing mid-session; lag or packet
loss emulation (the playbook's own recommended profiles, §5.3, were not applied because there is
nothing live yet to apply them to); `launch_game()` specifically through the compiled `.exe` with
Steam running end-to-end (Steam wasn't running at the time this feature was added; the function was
verified directly instead - see above - and the frozen-path machinery it shares with the rest of the
relay was already proven against live Steam before this feature existed).

## 5. Open items

- The one test that actually proves this works: two real Steam accounts, both running the game and
  the relay, one hosting (`H`) and one joining (`I`). Needs a second person, by design - flagged
  repeatedly during this work as the thing that can't be shortcut.
- No invite-through-overlay flow for the Steam relay lobby (no Join Game button); the lobby id has
  to be shared out of band.
- Whether a reconnect after the idle-timeout gets treated as the same player or a new one by the
  game's own `net.*` layer is unconfirmed either way.
- A loopback test (two local UDP endpoints standing in for two game copies, without needing a second
  Steam account or a full mock DLL) could exercise the relay's forwarding logic specifically and has
  not been tried. **(judgment)** - smaller than the parked mock-DLL idea, might be worth doing before
  the real two-account test rather than instead of it.
