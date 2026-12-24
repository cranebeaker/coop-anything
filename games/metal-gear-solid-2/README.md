# Metal Gear Solid 2: Sons of Liberty (2001)

| | |
|---|---|
| Engine | Konami in-house (GV actors, GCL scripts, DG renderer; descends from MGS1's engine), ported to PC x64 / Direct3D 11 on top of Bluepoint's 2011 HD Collection code |
| Versions tested | Steam, *METAL GEAR SOLID: MASTER COLLECTION Vol.1*, MGS2 app 2131640, buildid 21578573, `METAL GEAR SOLID2.exe` 10,811,976 bytes, SHA-256 `9c8575e6b2d6449636d1a04b63ef8c9e44c3aecf84cadddc27b4874c62688f2b`, PE timestamp `0x696EFC83`. Run on Linux through Proton (proton-cachyos and Proton Experimental). Windows not tested |
| Projects | [mgs2-coop](https://github.com/kippera/mgs2-coop) (this write-up; networked lockstep co-op for the Master Collection). Two unreleased prototypes by others (SolidSnake11, felipesfx). All three in [DIRECTORY.md](../../DIRECTORY.md) |
| QA level | automated (bots drive two game copies on one PC; see QA). No full playthrough |
| Last updated | 2026-12-14 |

## Where things stand

Two people can play the Master Collection's MGS2 together over a network with
[mgs2-coop](https://github.com/kippera/mgs2-coop), as an experimental test build. The host is
Raiden (player 1); the guest is a second, fully controllable player in the same world, with their own
camera, inventory, life bar and look. Both games run the same simulation in lockstep, so guards,
story, cutscenes and items are shared. The Tanker and Plant areas tested so far stay in sync; most
of the story has not been played through in co-op. Test builds are published as GitHub pre-releases
([v0.14-test](https://github.com/kippera/mgs2-coop/releases/tag/v0.14-test), 2026-12-14).

## Existing work

- **[mgs2-coop](https://github.com/kippera/mgs2-coop)** (this project, 2026-12, public source, no
  license file yet): an ASI plugin for the Master Collection, built from zero (path 2). Details below.
- **SolidSnake11's "Metal Gear Solid 2 Coop Mod"** (X: @RSolidSnake11), shown 2025-07-13 in a video
  titled "Two Controllers Support". One game on one PC with two controllers, online play suggested
  through Parsec. Not released, no source. Target build unknown. From search snippets only.
- **felipesfx's MGS2: Substance co-op**, teased at the end of his MGS1 co-op alpha trailer
  (Aug-Sep 2026). About 10% done per 3DNews, targeting the classic GOG/PC release, not the
  Master Collection. From search snippets only.
- **felipesfx's MGS1 co-op mod** (sibling game, GOG MGS1, alpha): separate game and camera per
  player, the closest earlier design.
- **Same series, other engines:** MGSV co-op ([games/metal-gear-solid-v](../metal-gear-solid-v/README.md))
  and [Jacky720/mgrr-multiplayer](https://github.com/Jacky720/mgrr-multiplayer) (Metal Gear Rising).
- Searches and sources: [NOTES.md](NOTES.md), "prior-work search".

## How the game works (for co-op)

Details, addresses and evidence in [NOTES.md](NOTES.md) (all addresses are for buildid 21578573).

- **Build:** native x64 C/C++, Direct3D 11, Steamworks present; a Unity `launcher.exe` starts the
  game. The exe is SteamStub-wrapped, so its code is only readable at runtime. The mod reads the
  live image and checks every byte it patches; on another build it switches itself off.
- **Engine:** the MGS1 design, evolved. Everything is an actor updated once per frame in level
  order; stage scripts (compiled GCL in `assets/gcx/<region>/_bp/*.gcx`) spawn actors with
  `chara`; a stage change kills the normal actors and runs the next script. MGS1's decompilation
  ([FoxdieTeam/mgs_reversing](https://github.com/FoxdieTeam/mgs_reversing)) was the structural
  reference; every hook point was then found in the retail binary.
- **Single-player assumptions:** the player publishes itself through globals (position, body,
  status flags) that guards, cameras, bosses and scripts read directly. Player 2 is a second
  player actor spawned from player 1's chara options; the mod swaps the player globals around
  P2's update, and around the guard, camera, boss and trap code that should see P2.
- **Input:** the engine has 4 pad slots, read inside the level-0 tick. Lockstep writes the host's
  input to pad 0 and the guest's to pad 1 on the same tick on both games.
- **Determinism:** one fixed-step clock and two RNG seeds. With the same inputs, the same start
  state and a few fixes (sound and voice timing, effect RNG, stream reads, view setup), two copies
  stay identical. Each tick both hash a fingerprint (actors per level, RNG seeds, state block,
  player and guard positions) and compare.
- **State and saves:** a session starts from the host's NEW GAME or LOAD GAME; the host's save is
  sent to the guest in memory, and only the host saves.

## What we changed

All of it is in the mod repo (`src/coop.cpp`); the full list with root causes and tests is in
[NOTES.md](NOTES.md). Main pieces:

- **Lockstep over UDP** with need-based resends, an adaptive input delay for the guest (host delay
  0), holds with an on-screen banner when a packet is late, a desync check every tick, and a
  rejoin after a drop. The lobby refuses a different mod build, game region or confirm-button
  setting.
- **Co-op lobby on the main menu** (F8 or Select): host / join by IP (UDP port 47011, optional
  UPnP), player names on the life bars, the host's NEW GAME / LOAD GAME / Boss Survival start
  followed by the guest.
- **A full second player:** own camera and zone cameras, first person, own inventory, weapons and
  items (Nikita, Stinger, camera item and more), item menus, hold-ups, lockers, doors, ladders and
  railings (some built but not tested), 63 selectable looks for player 2.
- **The world sees both players:** guards, surveillance cameras and Cyphers react to the nearer
  player; area exits wait for both players; P2 can set off story triggers (the scene then plays for
  both). Per the 2026-12-13 test build's changelog, the Boss Survival bosses also pick the nearer
  player and a downed player can be revived by the partner (Peace Walker style); those two are not
  written up in NOTES.md yet.
- **Chat and quick chat** with sounds on both games.
- **MGSHDFix coexistence:** players install MGSHDFix (5.0.4) for its ASI loader. No co-op hook
  changes code bytes that MGSHDFix pattern-scans; co-op with MGSHDFix and two more asset mods installed
  stayed in sync.

Provenance: everything the mod hooks was mapped from the retail binary, with the MGS1 decompilation
and pre-2026 public tools as the outside references. No code, names or patterns from other Master
Collection mods are in the mod.

## QA

Bots drive two copies of the game on one PC (loopback UDP), through a bridge plugin in each copy:
scripted routes, pad input on both sides, state reads, screenshots. The scripts are in the mod repo's
`tools/` (for example `lockstep_test.py`, `net_sync_test.py`, `lobby_test.py`, `items_test.py`,
`lag_test.py`, `soak_test.py`, `revive_test.py`); the pass condition is always 0 mismatching ticks
in the per-tick fingerprint, plus the feature's own checks. Results recorded in NOTES.md, for
example:

- Plant, Strut A roof to w12b with a codec call and an area change: 13,349 ticks, 0 mismatches
  (2026-12-07).
- Item checks per player (`items_test.py`, Plant w14a, MGSHDFix 5.0.4): 150/150 and 32/32
  (2026-12-11). Pickup texts per screen: 16/16.
- 15-minute soak in w15a with look switches: 0 mismatches (2026-12-12).
- Boss Survival first fight (Olga, w00b): 12 of 12 runs of 4,000 ticks, 0 mismatches (2026-12-12).
- Codec read race fix: 7 runs on the w12a roof, 0 desyncs (the race itself did not occur in them).
- MGSHDFix 4.0.2 and 5.0.4 installed: Tanker deck, about 3,300 ticks, 0 mismatches.

Also played by hand: the owner on two copies on one PC (Tanker and Plant play-tests that found and
verified the door, radar, locker and guard fixes), and real sessions on two PCs over the internet
(a Linux/Proton host and a Windows guest, over Tailscale) through the Tanker and the Olga fight.
Their logs drove the later fixes (quick equip, Tanker doors, input lag, voice-line pacing, the
deadlock at Olga's defeat). Not tested: the full story in one co-op run. A full regression and a
45-minute soak on the latest build had no recorded result when the notes were written.

## How to play

Download the latest pre-release zip from the mod's
[Releases page](https://github.com/kippera/mgs2-coop/releases) (the repo also has build instructions, a
MinGW-w64 cross build). It installs like this:

1. Install [MGSHDFix](https://github.com/Lyall/MGSHDFix/releases) 5.0.4 into the game folder (it
   brings the ASI loader).
2. Copy the mod's `plugins/` files (host or guest config) into the game's `plugins` folder. Both
   players need the same mod build, game region and confirm-button setting, and the same other mods.
3. Host: main menu, F8 (or Select), MODE: HOST, HOST GAME. Guest: MODE: JOIN, the host's IP, JOIN
   GAME. The host then picks NEW GAME, LOAD GAME or Boss Survival.

Network: the host listens on UDP 47011 (LAN, port forwarding, UPnP, or a VPN such as Tailscale).

## Known issues

- Experimental: expect desyncs ("OUT OF SYNC SINCE TICK N"); F8 reloads the host's save on both.
- Alerts ("!" and the alert phase) are still driven by player 1.
- IR beams, claymores, ladders, railings and lifts for player 2 are built but not tested by hand.
- The electrified floor in Shell 2 Core may not hurt player 2.
- The `/warp` test command is unreliable (players can fall).
- Only the host saves; the guest's own saves are never read or changed.
- Linux/Steam Deck: without Microsoft's `d3dcompiler_43` in the Proton prefix the radar outline is
  missing (an MGSHDFix shader, not a co-op issue).

## Next steps

1. A full co-op run of the Tanker and Plant with logs from both games, then the QA level can move
   towards a playthrough.
2. Write the revive and boss-targeting work into NOTES.md with test results.
3. More two-PC sessions past the Tanker, and runs under real loss and latency (`tools/chaos`).
4. Alerts and the alert directors per player; claymores, IR beams and lifts for player 2.
5. A license file in the mod repo.
