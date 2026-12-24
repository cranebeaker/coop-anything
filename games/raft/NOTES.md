# Raft — triage notes

Date: 2026-12-03
Owner goal: play Raft online with a friend on macOS (Apple Silicon).

## 1. Which exact game?

Two distinct products share the name:

- **Raft (Steam, 2022)** — Redbeet Interactive / Axolot Games, Unity, Steam appid 648800.
  Windows-only on Steam. Already ships official online co-op (PlayFab Party), up to 8
  players. Paid (~$8).
- **Raft prototype (itch.io, 2016–2018)** — free, `V1.04_Raft_MacUniversal.zip` /
  `V1.05b_Raft_Win*.zip`, old Unity, **single-player only** (dev FAQ: multiplayer not
  planned). Not the full game.

The directory entry `Raft | 2022 | Unity | RaftLocalCoop` refers to the Steam game.

## 2. Is it already done?

- Online co-op for the Steam game: **already official** — no mod needed. On Mac it runs
  via Wine/Highball (community-reported; multiplayer has known issues).
- Online co-op for the free prototype: **nothing exists**.
- `RaftLocalCoop` (spardanviro, MIT, 2 commits, 1 star, untested): **local split-screen
  only** — P1 keyboard/mouse, P2 gamepad, one machine. Built for RaftModLoader (RML) /
  UnityModManager (UMM), a Windows modding stack. Not online, not Mac.

## 3. Engine

Unity (both). Prototype build is old Unity (5.x era), Mac Universal.

## 4. How much source?

Closed binary. Modding path is C#/Harmony via RML or UMM. No decomp or source port.

## 5. Engine multiplayer?

- Steam game: yes, official netcode (PlayFab Party).
- Prototype: none.

## 6. Shipping check

Mod code only, no game files — fine. No anti-cheat concern for co-op with friends.

## Triage verdict

- Goal "online with a friend on Mac" + free prototype = **Path 2, closed binary, no MP,
  no scripting → "Very hard"** per `playbook/triage.md`. macOS/Wine adds another layer.
- Existing `RaftLocalCoop` does not help (local split-screen, Windows, Steam game).
- Cheapest working route remains: buy Raft on Steam + Highball (with multiplayer
  caveats), or free Mac-native co-op (Luanti / Veloren).

## Observations (verified)

- `DIRECTORY.md` line 369: Raft 2022 / Unity / RaftLocalCoop / prototype / 2 players /
  unknown networking / untested / 2026-10.
- RaftLocalCoop README: local split-screen, RML/UMM, F9 spawns P2, MIT.
- itch.io page: Mac build `V1.04_Raft_MacUniversal.zip`; dev FAQ says no multiplayer plans.
- Steam store: Windows-only, official online co-op.

## Derived

- The repo's "one-click, Steam relay" pitch assumes a Windows game with a moddable
  engine. Neither Raft product matches that cleanly on macOS.

## Prototype inspection (2026-12-03)

Downloaded `V1.04_Raft_MacUniversal.zip` from the developer's itch.io page.

- Size: 90 MB. SHA-256: `c36663b40f637cef370734001df994f153a3c80ac08acd13ba413a0defa86a5d`.
- Engine: Unity **5.5.0x1-CollabPreview** (2016), Mono (not IL2CPP).
- Binary: universal `i386` + `x86_64`. The x86_64 slice can run under Rosetta 2 on
  Apple Silicon.
- Code signature: **not signed at all**. Downloaded via curl, so no quarantine bit.
- `Assembly-CSharp.dll` is 189 KB. `strings` finds **no networking symbols** — no
  Photon, no UNET/NetworkManager, no Steam, no sockets. The only "Connection" classes
  are item/cooking connections.
- Conclusion: the prototype has **no netcode to extend**. Co-op means writing a sync
  layer from scratch for a 2016 Unity 5.5 build — Path 2, "very hard".

## Price check (Steam, 2026-12-03)

- Raft list price: **$19.99 USD** (not ~$8; frequently discounted, so check sales).
- Platforms: Windows only. Categories include Online Co-op and Family Sharing.
- One copy = one player. Steam Family Sharing does not allow two people to play the
  same copy at the same time, so co-op needs two copies.

## Launch test (2026-12-03)

- The zip does not preserve the executable bit; `chmod +x` on
  `Contents/MacOS/V1.04_Raft_MacUniversal` is required.
- After that, the game **launches and stays alive** (12 s test, then terminated). Log:
  `Could not find image named 'ScreenSelector'` (harmless), Mono config path resolved.
- So the native Mac build runs on this Apple Silicon Mac via Rosetta 2. No Wine needed.

## Prior art: Demp for Raft

- `https://tylkodemon.itch.io/demp-for-raft` — a 2017 multiplayer mod for the prototype.
  Proves multiplayer is possible on this codebase.
- **Windows only**, closed source (`.rar` binaries, 3 MB), canceled in 2018, last build
  for Raft v1.05 (v1.02b for v1.04). No GitHub source found.
- Our Mac build is **v1.04**; the Windows builds on itch are **v1.05b**. Cross-platform
  Mac↔Windows would be version-mismatched. Mac↔Mac (both v1.04) is the clean target.

## Toolchain

- BepInEx supports Unity 3+ and macOS x64 Mono; Unity 5 and older may need the
  `[Preloader.Entrypoint]` tweak (UnityEngine/MonoBehaviour/.cctor).
- This Mac has **no dotnet, mono, ilspycmd or monodis** installed. Homebrew is available.
- Installing a decompiler/toolchain needs owner approval (AGENTS.md ground rule 1).

## Feasibility verdict

- **Technically promising for a Mac↔Mac proof of concept**: native build runs, Mono +
  small 189 KB assembly, BepInEx supports the engine, prior art exists.
- **Not promising as a quick way to play**: no netcode to extend, Demp is closed-source
  and Windows/v1.05, Unity 5.5 patching is finicky, and a playable sync layer (player,
  raft, items, shark, saves) is weeks of work for a buggy 2016 demo.
- Rough odds: minimal position-sync demo ~6/10; polished co-op ~2/10.

## Decompile findings (2026-12-03)

Toolchain: `brew install dotnet` (11.0.100) + `dotnet tool install -g ilspycmd`
(11.2.0.10050, run with `DOTNET_ROLL_FORWARD=LatestMajor`). Decompiled
`Assembly-CSharp.dll` to one 14,496-line file.

- **No networking anywhere.** The `Net` class is a fishing net (`ItemCollector`), not
  netcode. No Photon/UNET/Steam/sockets.
- Game code is small and readable: `Entity`, `Shark`, `Player`, `PersonController`,
  `PlayerStats`, `Inventory`/`PlayerInventory`, `Block`/`BlockPlacer`/`BlockRemover`,
  `Hook`, `ItemCollector`, `Chest`, `Cropplot`, `SaveAndLoad`.
- Single-player assumptions are everywhere:
  - `GameManager.singleton.player` is one `Player`.
  - `PersonController.Update` reads `Input.GetAxis` directly (no input abstraction).
  - `PlayerAnimator` uses **static** `SetAnimationMoving`/`SetAnimationWater` — global
    animation state, so two players would fight over it.
  - `PlayerInventory.Singleton` is one inventory.
  - `SaveAndLoad`/`RGD_Player` is a single-player save format.
- The raft is `Block` objects under `GameManager.globalRaftParent`; placement/removal
  goes through `BlockPlacer`/`BlockRemover`, which are hookable.
- The rest of the file is third-party assets (camera rigs, fog, demos), not game logic.

## Refined verdict

- A **janky 2-player position-sync demo** is realistic: clone the player, disable its
  input/camera, drive its transform over a socket. Maybe 1–2 days.
- A **full co-op** (shared raft, items, shark, saves) is weeks: every singleton and
  static needs per-player handling.
- Biggest risk is BepInEx on Unity 5.5/macOS; if the loader works, the rest is tedious
  but straightforward.

## BepInEx attempt (2026-12-03)

- BepInEx 5.4.23.6 macOS universal: doorstop injects, but the preloader crashes in
  `HarmonyInteropFix.Apply()` (MonoMod/old Mono). Patched that method to `ret` with
  Mono.Cecil — preloader gets past it.
- Next crash: `ConsoleManager.Initialize` → `UnixStreamHelper` type initializer.
  `DynDll` cannot load `libc`; it tries `/usr/lib/libSystem.dylib`, which does not exist
  on macOS 27 (the real file is `libSystem.B.dylib`). Symlinks `libc`/`libc.so.6` in the
  game root did not help.
- Patching `BepInEx.dll` (`ConsoleManager.Initialize` → `ret`) with Cecil produced an
  assembly the old Mono runtime would not load (preloader log disappeared). Restored the
  original.
- Leftover game processes survive `terminate()`; `pkill -f V1.04_Raft_MacUniversal`
  between runs is required.
- Useful: Unity 5.5 ships `UnityEngine.Networking.dll` (UNET), so a transport exists if
  needed.

## Decision point

- BepInEx's macOS console layer is fighting macOS 27. Two ways forward:
  1. Binary-patch the `libSystem` string in `BepInEx.dll` (or rewrite with dnlib).
  2. **Bypass BepInEx**: inject a call into `Assembly-CSharp.dll` with Mono.Cecil
     (`GameManager.Awake` → `CoopMod.Bootstrap.Init()`), compile the mod against the
     game's DLLs, and use raw sockets or UNET. Fewer moving parts; recommended.

## Next step

- Pivot to the direct `Assembly-CSharp.dll` injector, then build the position-sync proof.

## Playable build (2026-12-03)

- Injector now forwards `this` and method arguments to hooks (needed for
  `BlockPlacer.RemoveBlock(Block)`).
- Hooks: `GameManager.Awake`, `StartMenuScreen.Start` (co-op panel on the main menu),
  `BlockPlacer.PlaceBlock` (prefix, reads private `selectedBlock`), `BlockPlacer.RemoveBlock`.
  Removal cascades (unstable blocks) run identically on both sides, so only the root removal is sent.
- Positions and block poses are sent in `globalRaftParent` local space: each instance bobs the
  raft with its own random `BobTransform.timeOffset`.
- Remote block spawn copies `SaveAndLoad.RestoreRGDGame` (instantiate prefab, parent to raft,
  `RemoveOverlapps`, add to `allPlacedBlocks`).
- "World ready" waits 4 s after `MainScene` loads, past `GameManager.DelayedStart` (2.5 s), which
  is when a save's blocks are restored. The host sends the raft snapshot after both sides are ready.
- The client's shark is disabled; the host's shark bites go through `RemoveBlock`, which is synced.
- Unity resolution dialog: the test sets `Screenmanager Press alt to display` to 1 and restores it.
  `-screen-fullscreen 0 -screen-width 640 -screen-height 400` keeps two windows small.
- `MouseLook` overrides the player rotation, so the test screenshot uses its own temporary camera.
- Automated test: 7/7 PASS on loopback (see README QA).
