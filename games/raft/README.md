# Raft (prototype, 2016)

This write-up is about the free itch.io **prototype** of Raft, not the 2022 Steam game. The
Steam game has official online co-op; the prototype is single-player only and has no netcode.
The directory entry `RaftLocalCoop` is for the Steam game and does not apply here.

| | |
|---|---|
| Engine | Unity 5.5.0x1 (CollabPreview), Mono scripting backend (not IL2CPP) |
| Versions tested | itch.io prototype V1.04, Mac Universal (`V1.04_Raft_MacUniversal.zip`), macOS on Apple Silicon (Rosetta 2) |
| Projects | Raft Prototype Co-op (Mac): code repo https://github.com/Manas-Taneja/raft-prototype-coop; directory entry "Raft (prototype) / Raft Prototype Co-op (Mac)" |
| QA level | automated (two real game clients on one Mac, in-game bot); not yet player-tested over LAN |
| Last updated | 2026-12-03 |

## Where things stand

Playable for two players on Macs: host and join from the main menu (or `play.sh`). Shared: the
other player's avatar, raft building and block health, floating items, chests, crops, cooking
stands and one host-owned shark that can bite either player. Inventory, player stats and saves
are per player. The automated two-client test passes (below). It has not yet been played by two
people on two Macs over a real network.

## Game identity

| | |
|---|---|
| Store | itch.io, https://raft.itch.io/raft (free) |
| Download | `V1.04_Raft_MacUniversal.zip`, 90 MB |
| Zip SHA-256 | `c36663b40f637cef370734001df994f153a3c80ac08acd13ba413a0defa86a5d` |
| `Assembly-CSharp.dll` SHA-256 | `e65b32a1f03f2373a7a754162ef40b76c0fa78677b690f0aa4de18d922e972fb` |
| Binary | universal `i386` + `x86_64`, not code-signed |
| OS | macOS; the x86_64 slice runs under Rosetta 2 on Apple Silicon |

The Windows builds on itch.io are V1.05b, a different version. This mod targets Mac V1.04 only.

## Existing work

- **Demp for Raft** (https://tylkodemon.itch.io/demp-for-raft): 2017 multiplayer mod for the
  prototype. Windows only, closed source, cancelled in 2018. Last build for v1.05 (v1.02b of the
  mod for v1.04). Shows that multiplayer works on this codebase; no code to reuse.
- **RaftLocalCoop** (https://github.com/spardanviro/RaftLocalCoop): local split-screen for the
  2022 Steam game, through RaftModLoader / UnityModManager. Different game, not online.
- Nothing else found for Mac or for online prototype co-op. Triage and search notes: [NOTES.md](NOTES.md).

## How the game works (for co-op)

- No networking at all. The `Net` class is a fishing net, not netcode. Unity 5.5 ships
  `UnityEngine.Networking.dll` (UNET), but the game does not use it.
- Small, readable game code in `Assembly-CSharp.dll` (189 KB). Main classes: `GameManager`,
  `Player`, `PersonController`, `PlayerStats`, `PlayerInventory`, `Block`, `BlockPlacer`,
  `BlockRemover`, `Shark`, `Hook`, `ItemCollector`, `Chest`, `Cropplot`, `SaveAndLoad`.
- Single-player assumptions everywhere: `GameManager.singleton.player` is one player,
  `PersonController.Update` reads `Input` directly, `PlayerAnimator` keeps animation state in
  statics, `PlayerInventory.Singleton` is one inventory, and the save format holds one player.
- The raft is a set of `Block` objects under `GameManager.globalRaftParent`; placement and
  removal go through `BlockPlacer.PlaceBlock()` and `BlockPlacer.RemoveBlock(Block)`.
- The game starts in `MainMenuScene`. `GameManager` only exists in `MainScene`, so
  `GameManager.Awake` does not run at the main menu; a menu hook needs `StartMenuScreen.Start`.
- `Application.dataPath` returns `<game dir>/V1.04_Raft_MacUniversal.app/Contents`, not
  `.../Contents/Resources/Data`.
- Unity pauses when the window loses focus unless `Application.runInBackground` is set.

## Approach

No mod loader. **BepInEx did not work on macOS 27**: the preloader crashed in
`HarmonyInteropFix.Apply()` (MonoMod on old Mono), then in `ConsoleManager` because `DynDll`
looks for `/usr/lib/libSystem.dylib`, which does not exist on macOS 27. Details in [NOTES.md](NOTES.md).

Instead:

1. `CoopMod.dll` is compiled with Roslyn (`csc -nostdlib`) against the game's own `mscorlib`,
   `System`, `UnityEngine` and `Assembly-CSharp`, which yields a .NET 2.0 assembly the game's
   Mono loads.
2. A small Mono.Cecil injector adds a static call into `CoopMod` as the first instruction of
   chosen game methods (`GameManager.Awake`, `StartMenuScreen.Start`, `BlockPlacer` methods),
   writing a patched `Assembly-CSharp.dll` into a **copy** of the app. The original app is never
   changed.
3. Transport is plain TCP between two Macs, newline-delimited text messages, host-authoritative.
4. Features are modules (`src/Items.cs`, `src/Stations.cs`, `src/World.cs`) that register message
   handlers, per-frame updaters, join-snapshot writers and bot test steps with the core. Each
   module was written and tested by a separate agent in parallel against the same core, then
   merged and tested together.

## What we changed

All of these are covered by the automated test:

- **Host / join over TCP**, port 7777 by default. Works over LAN or a VPN such as Tailscale.
  No Steam relay, no NAT traversal: the joiner must be able to reach the host's IP.
- **Co-op panel on the main menu** to host or join without a terminal.
- **Remote player avatar** driven by the other player's position and rotation, interpolated.
- **Shared raft building:** block place and remove are synced both ways; the host sends a raft
  snapshot when a client joins.
- **One shark, owned by the host:** the client's shark is a puppet driven by the host's position
  and animation; the host's shark can target the client when the client is in the water (damage
  is sent to the client); the client's spear hits are forwarded to the host's shark.
- **Block health:** shark bites and hammer repairs sync both ways.
- **Floating items:** only the host spawns debris; clients mirror it in raft-local space with
  periodic correction; pickups (hand, hook, net) and despawns remove the item on both sides,
  only the picker gets it; items dropped on the raft appear for both.
- **Chests:** whole-chest state (via the game's `RGD_Inventory`) is sent on change; the host
  echoes the result so concurrent edits converge.
- **Crops and cooking stands:** planting, harvesting, starting and taking food are events; the
  host owns grow and cook timers (the client's are held just short of done until the host says so).
- **Join snapshot and reconnects:** blocks with health, items and station state are sent when a
  client joins or reconnects. A joiner who dies and exits to the menu rejoins automatically.
- **Saves:** the host's save is the world; the joiner saves to `coop-joined.rgd`, which loads as
  a normal single-player game.

## QA

### QA results

- Test command: `test_two_instances.sh <host copy> <client copy>` in https://github.com/Manas-Taneja/raft-prototype-coop. It launches two
  patched copies (host autostarts a new game, client joins over TCP) with `RAFT_COOP_TEST=1`,
  which runs an in-game bot on each side that drives the game's own code paths.
- What it asserts (each side checks the other):
  - core: raft snapshot on join; each side places a foundation through `BlockPlacer.PlaceBlock`;
    the host removes the client's block through `BlockPlacer.RemoveBlock`; final block count and
    signature match; each side sees the other player;
  - Items: host-spawned debris matches on the client (max error 0.1–0.24 m); pickups on either
    side remove the item on the other; the host's inventory does not change on a client pickup;
    a host drop appears on the client;
  - Stations: a chest, crop plot and cooking stand built through the game; chest edits both
    ways converge; planting, host-driven growth, harvest, cooking and taking food sync;
  - World: client shark tracks the host shark (median about 0.4 m); host shark bites the client;
    client spear damages the host shark; block damage and repair sync; disconnect, host edits
    alone, reconnect ends with matching signatures (blocks plus health); client death does not
    break the host; joiner save round-trips.
- Last result: every check PASS on 3 consecutive full runs on 2026-12-04, the last ones from the
  v0.1.0 release zip installed with its double-click installer.
- Machines / network used: one Apple Silicon Mac, macOS 27, Rosetta 2, loopback TCP.
- Not tested: two Macs over LAN or Tailscale, packet loss or latency, joining a loaded save with
  existing chests or crops (the snapshot code ran only with zero stations), the both-pick item
  race, pickup by hook or net (hand pickup was tested), throwing.

## How to play

Both players need macOS and the free itch.io **V1.04 Mac Universal** zip.

1. Download and unzip `V1.04_Raft_MacUniversal.zip` from https://raft.itch.io/raft.
2. Download `Raft-Coop-v0.1.0-mac.zip` (400 KB) from
   https://github.com/Manas-Taneja/raft-prototype-coop/releases, unzip it, right-click
   **Install Raft Co-op** and choose **Open**. It finds the game, checks its `Assembly-CSharp.dll`
   by SHA-256, applies a 45 KB bsdiff patch with macOS's built-in `bspatch`, checks the result,
   and makes a patched copy called *Raft Co-op* next to the original. No .NET needed.
3. Double-click **Play Raft Co-op**. Host: click **Host** on the main menu (your IP is shown) and
   start a game. Friend: type the host's IP (LAN or Tailscale) and click **Join**.

Mod log: `coop.log` in the folder that holds *Raft Co-op*.

## Performance

Two copies on one Apple Silicon Mac, loopback, medians over 10-second windows
(`bench/bench.sh` in the code repo):

| Scenario | FPS (cap 120) | Host → friend / back | In-game round trip p50 |
|---|---:|---|---:|
| Solo (mod loaded) | 114 | – | – |
| Co-op, idle | 112–116 | 1.3 / 0.7 KB/s | 16 ms |
| Co-op, bots active | 113–117 | 1.4 / 0.4 KB/s | 8 ms |

## Known issues

- Per player: inventory, hunger, thirst, health, saves.
- Two players grabbing the same floating item within one round trip both get it.
- The hook's line and bobber are not shown to the other player; barrel contents roll per player.
- Shark meat from a kill by the joiner goes to the host's inventory.
- The friend is an animated character (Quaternius *Animated Human*, CC0) with idle, walk, run and jump; it does not show the held tool or the hook rope.
- Mac V1.04 only. No Windows support and no v1.05b support (the Windows itch builds are v1.05b).
- No relay: if the joiner cannot reach the host's IP, use a VPN such as Tailscale.
- The game is not code-signed; macOS may refuse to open it if the zip was extracted with a
  quarantine flag.

## Next steps

- Play-test on two Macs over LAN and over Tailscale; add latency and loss tests.
- Test joining a loaded save with existing chests, crops and cooking stands.
- Show the friend's held tool and hook line.
- Host-confirmed item pickups to close the double-pickup race.
