# Carnivores (PC port, DinoHunter213/Carnivores-Modding-API)

| | |
|---|---|
| Engine | Tatem Games' mobile "DinoHunter" Carnivores remake engine, ported to Windows with a Lua modding layer bolted on. Closed source; no engine source anywhere, confirmed by checking the repo. Not the original 1998 Carnivores/Carnivores 2 engine, and not related to the Carnivores-CPE source-port projects that target the original PC games - this is a separate, more modern codebase. |
| Versions tested | PC port build 2.5.0, `carnivores.exe` SHA-256 `18b142fc85de4d11d283e4d3e5cef3bdc2c64d7f5392e43b620d56d1ffbc1743`, Windows 11 x64 |
| Projects | Lua mod `coop_hunt` (adds a password gate and LAN auto-discovery on top of the engine's own built-in multiplayer) + a standalone Steam relay helper `steam_relay` (adds Steam-relay connectivity so two players don't need to port-forward). Source for both ships in this entry's own `coop_hunt/` and `steam_relay/` folders (small helper tools, not the game itself - see AGENTS.md rule 7). |
| QA level | none (no real two-Steam-account session has happened yet; see QA) |
| Last updated | 2026-12-04 |

## Where things stand

The base game already ships real multiplayer: a documented Lua `net.*` API that hosts a
session, syncs creatures and hits automatically, and supports LAN discovery. This was a
"finish what exists" case, not a build-from-zero one. Two mods add to it: a password gate
+ LAN auto-discovery for friends on the same network, and a Steam-relay option so players
on different networks can connect without forwarding a router port. The Steam side of the
relay is proven against a live Steam account (lobby creation, a real lobby id back); a real
two-account connection has not been tried.

## Existing work

- The game's own modding docs (`github.com/DinoHunter213/Carnivores-Modding-API`,
  `modding/api/net.md` / `modding/guides/network.html`) document a real, built-in `net.*`
  Lua table: `net.host(port?, name?, maxPlayers?)` / `net.join(address, port?, name?)`
  (star topology, UDP, default port 27015, no NAT traversal, no encryption, max 8 players),
  `net.sync(on?)` + `net.huntRemotes(on?)` (automatic creature/hit mirroring from the host),
  `net.discover()` / `net.lanGames()` (LAN discovery), `net.send` / `net.on` (custom
  messages), `net.kick`. This is the engine's own sanctioned co-op system, not a
  reverse-engineered hack.
- No other co-op project for this specific PC port was found (GitHub search for the repo
  name and "carnivores coop", 2026-12-04). Older community source-port work for the
  *original* 1998 Carnivores 2 engine exists (a 2013 Assembla leak, mirrored on GitHub at
  `github.com/carnivores-cpe/Carnivores-CPE`) but is a different codebase and not
  multiplayer-related.

## How the game works (for co-op)

- Lua mod API (`"api": 2` or `3` in a mod's `mod.json`, this port's own modding layer),
  untagged `net.*` functions work at API 2. No engine source to read; everything here comes
  from the documented API surface and from calling it and reading the result.
- `net.host` makes the host's own game instance the server; there is no dedicated server
  mode and the docs say so explicitly.
- Creature/AI state sync (`net.huntRemotes`) is handled entirely by the engine once turned
  on - the mod does not hand-sync any creature fields itself.
- Everyone still has to pick the same map from the hunt menu by hand; nothing in the `net.*`
  API starts a hunt remotely.
- A separate per-creature AI API (`Creature.mood`, `Creature.tame`, `Creature.alert()`,
  `world.creatures(filter)`, requires `"api": 3`) exists for single-player AI mods and is
  unrelated to networking - mentioned here only because it lives in the same modding API and
  could be confused with it.

## What we changed

Two additive mods, neither touching the game's own exe/data files:

- **`coop_hunt` (Lua mod):** `H` toggles hosting (`net.host`), `J` joins a configured
  direct-IP address, `L` auto-discovers and joins a host on the same LAN
  (`net.discover`/`net.lanGames`), and a new `I` key joins through the Steam relay helper
  below instead of a direct IP (`net.join("127.0.0.1", <relay's local join port>, name)`).
  An optional shared `SESSION_PASSWORD`, checked over a custom `net.send`/`net.on` message,
  kicks anyone who doesn't send it within a few seconds - a casual deterrent, not real
  security (the connection itself is unencrypted, per the engine's own docs).
- **`steam_relay` (standalone helper, Python/ctypes, not a Lua mod - the Lua API has no
  Steam/networking-library access):** implements this repo's own
  [HXCoop relay pattern](../../playbook/networking-steam-spacewar.md#a-relay-instead-of-engine-code-hxcoop-pattern)
  for AppID 480 (Spacewar). Host side opens one local UDP socket per remote Steam peer,
  `connect()`ed to the game's own host port (`127.0.0.1:27015`); join side binds a local UDP
  port that the game's `net.join` is pointed at instead of a real IP. Game data goes out
  unreliable on channel 0; a reliable channel 1 carries keepalives both ways, with a 20s
  idle timeout on either side (the host already detected a silent peer; the join side did
  not, until this pass added it). Both sides call `LeaveLobby` and clear rich presence on
  exit instead of relying on the process dying to clean it up. Steamworks flat C API, loaded
  dynamically from `steam_api64.dll` (Steamworks.NET Standalone, verified by SHA-256 against
  the release page) - no Valve SDK headers. Also launches `carnivores.exe` for you once Steam
  is ready (skipped if it's already running) - the Lua side can't do this itself, since the
  mod sandbox explicitly blocks `os.execute`/`io.popen` (`modding/scripting.md` in the game's
  own modding-API repo), so the relay starts the game instead of the other way around.
- No mock Steam DLL was built for one-PC testing (see
  [networking.md §5.2](../../playbook/networking.md#52-one-pc-two-players)) - it would need
  a C compiler toolchain and roughly the KeeperFX mock's scope (~400 lines of C), which
  wasn't justified for this project yet. Flagged as a real gap, not attempted.

## QA

No automated test harness exists for this game yet - there is no bot, no multi-instance
launcher, and no shared-state assertion script. What was actually run:

- All 15 mods (including `coop_hunt`) reload with zero Lua errors on a fresh launch with
  redirected stdout/stderr (self-test, repeatable, not game-state verification).
- `steam_relay` (both the `.py` script and the compiled `--onefile` exe) run against a real,
  live, logged-in Steam account: `SteamAPI_InitFlat` succeeds, a real SteamID64 comes back,
  `CreateLobby`'s `LobbyCreated` callback fires with a real lobby id and the host-side log
  prints it correctly. This proves the Steam plumbing and the frozen-exe DLL path, nothing
  about the relay's actual packet forwarding under real play.
- Not run: any session with two Steam accounts, any UDP traffic actually flowing through
  the relay between two game copies, lag/loss emulation, join/leave/rejoin, or a host crash
  mid-session.

## How to play

Copy `coop_hunt/` into `<game dir>\mods\coop_hunt\` and (if using the Steam relay)
`steam_relay/steam_relay.py` into a `steam_relay\` folder next to `carnivores.exe`. Both
are additive - neither touches the game's own exe/data files.

`steam_relay.py` needs `steam_api64.dll` next to it (not included here - get it from
[Steamworks.NET Standalone](https://github.com/rlabrecque/Steamworks.NET) or any copy of
the real Steamworks redistributable, and verify its hash against the release page before
trusting it, per this repo's own download-pinning rule). Run it with `python steam_relay.py
host` / `join <lobbyid>`, or package it yourself with `pyinstaller --onefile steam_relay.py`
for a no-Python-required exe (watch the frozen-path gotcha in the file's own comments if you
do - `sys.executable`, not `__file__`, once frozen). Run the relay before the game - it
launches `carnivores.exe` for you if it isn't already open (see "What we changed" for why
that's the direction it has to go).

- **Same network:** host presses `H`, friend presses `L`. No IP to share.
- **Different networks, friend can port-forward:** edit `JOIN_ADDRESS`/`JOIN_PORT` in
  `coop_hunt/main.lua`, host forwards that UDP port, friend presses `J`.
- **Different networks, nobody wants to touch router settings:** both need Steam running
  and signed in. Host runs `steam_relay host`, reads out the lobby id it prints (and gets
  the game launched for them). Friend runs `steam_relay join <lobbyid>` (same thing happens
  for them), then both press `H` / `I` in-game as normal.

## Known issues

- No real two-player session has happened. Everything under "How to play" is the intended
  flow, not a confirmed one.
- The Steam relay's lobby is friends-only and visible to friends via rich presence, but
  there's no invite-through-overlay flow (no `SteamAPICallCompleted_t`/703 handling, no
  Join Game button) - the lobby id has to be shared out of band (text, voice, Discord).
- Joining needs a lobby id typed in by hand; there's no friends-list "who's hosting" list
  for the Steam relay path (LAN already has this via `L`).
- Reconnecting after a long silence gets a new local relay socket (and so a new source
  port) rather than resuming the same one - whether the game's own `net.*` layer treats that
  as the same player or a new one is unconfirmed.

## Next steps

- A real two-Steam-account test (join, leave, rejoin, host disappearing mid-hunt) is the
  one thing that actually proves this works - needs a second person, by design.
- If this grows past a small helper (e.g. a GUI, auto-updates, bundling `steam_api64.dll`
  legitimately), split it into its own repo per the usual convention instead of growing it
  here.
- A small loopback test (two local game copies, or at least two local UDP endpoints
  standing in for them) could exercise the relay's forwarding logic without a second Steam
  account, short of building a full mock Steam DLL.
- If the Steam relay sticks, the LAN-only `L` auto-discovery and the Steam-only `I` join
  could reasonably merge into one "find a hunt" flow.
