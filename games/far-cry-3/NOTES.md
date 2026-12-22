# Far Cry 3 (2012) — Phase 0 triage notes

## Game identity (verified)

- Title: Far Cry 3, year 2012
- Store: Steam, app id 220240
- Build: Steam build id 13146413 (confirmed in FarCry3Coop research notes)
- Engine: Dunia, 32-bit x86, ASLR enabled
- OS: Windows 11 Pro
- Launched through: Ubisoft Connect (`bin\upc_r1_loader.dll`); no `steam_api.dll` shipped
- SHA-256 hashes (computed from the owner's Steam install):
  - `bin\farcry3.exe` = `fd3929f19ff825912f73bd0158604823c46ab9c124d18d57b0fab05a51cda9bb`
  - `bin\farcry3_d3d11.exe` = `5437b2e37a54f8a3b28c342f2b2670ca907fd60bc74905b0b7527f69bafc965e`
  - `bin\FC3.dll` = `71d58a7a4503c5c67dcd6f4b9445b5e7ac34c12043987f4c7285e13f2ed51c9b`
  - `bin\FC3_d3d11.dll` = `e541594e11ac6091dc7d3702f2cd90504280b82cf15ec10b4eb148aae27f0809`

## Existing work (from DIRECTORY.md and web research)

Two co-op projects exist for Far Cry 3:

1. **Open World Co-op Mod (scubrah)** — Nexus mod 220, status partial, closed source.
   - scope: story `false`, enemies `partial`, world_state `partial`, items `unknown`
   - online co-op on the single-player map with balance tweaks (revive timer, AI)
   - launch report said it had no story missions and was alpha
   - GOG LAN and Epic-to-Steam crossplay problems reported in comments
   - sibling mod (Nexus 262) lets you run the official 6-mission co-op missions solo
   - sources: https://www.nexusmods.com/farcry3/mods/220, https://www.nexusmods.com/farcry3/mods/262

2. **FarCry3Coop (Bantila)** — https://github.com/Bantila/FarCry3Coop, status prototype, open source (MIT).
   - scope: players_visible `unknown`, story `unknown`, enemies `unknown`, world_state `unknown`, items `unknown`
   - plan: 4 players through the whole story campaign, joined by Steam invite
   - research stage, not a finished mod; H1 probe (dinput8.dll) forces co-op session id into globals
   - scripts build test copies outside Steam, patch DLL copies, rebuild patch.dat/fat
   - sources: https://github.com/Bantila/FarCry3Coop, https://github.com/Bantila/FarCryCoop

## Engine family findings (Dunia / CryEngine 1 derivative)

- Far Cry (2004, CryEngine 1): FarCryCoop runs stock campaign maps as a network game, host listen server + clients. Uses Lua mod pak + ASI plugin by address + launcher. Relevant techniques: snapshot prioritization, area-trigger fix for remote players, puppet wake-up, net presence for entities.
- Far Cry 2 (2008, Dunia derivative): Far Cry 2 Campaign Coop (github.com/HitchLangley/far-cry-2-campaign-coop, MIT) — two players see each other, host runs AI, joiner puppets, Steam relay for join. Uses Gibbed.Dunia to unpack `Data_Win32\*.dat/.fat` (FAT2 v5), Lua 4.0 + Domino visual graphs, dinput8.dll proxy with own UDP transport over Steam friends lobby. Three string patches for two copies on one PC (mutex, profile folder, save list).
- Dunia has no official SDK; archives unpack with Gibbed.Dunia; Lua 4.0 runtime reachable from a dinput8.dll proxy.

## Triage answers

1. Exact game: Far Cry 3 (2012), Steam, build 13146413, Dunia engine.
2. Already done? No finished story-campaign co-op mod exists. FarCry3Coop is the active research project targeting exactly this. Open World Co-op Mod is partial, free-roam only, no story missions.
3. Engine: Dunia (CryEngine 1 derivative). Sibling Far Cry 2 has a working research co-op on the same engine family; its techniques (Gibbed.Dunia unpacking, dinput8.dll proxy, two-copy mutex patches) carry over.
4. Source available: none. Closed binary only, no script source shipped. Expect heavy reverse engineering; FarCry3Coop already did Phase 1 research (FC3.dll reversed, Storm netcode mapped, co-op entities located).
5. Engine multiplayer: Far Cry 3 has an official separate 6-mission co-op campaign (up to 4 players online), so co-op netcode exists in the engine but Ubisoft services (Storm/RendezVous) are shut down; the game has no `steam_api.dll`. Story campaign is single-player only.
6. Shipping: changes can ship without game files (separate patch/mod applied to user's own copy). Ubisoft Connect is a hard start-up dependency; must not bypass anti-cheat or online services for cheating.

## Recommended path

Revive/extend FarCry3Coop (path 1: finish what exists). It is the only project targeting full campaign co-op and already has Phase 1 research complete. Start at Phase 2 workspace: build a test copy outside Steam, run the H1 probe, then Phase 3 understand (reverse FC3.dll further, map mission scripts and save format).

## Session findings (2026-12-22)

- **H1 probe SUCCEEDED:** co-op session id `0x43521E6F` written to FC3.dll globals sticks; engine never overwrites it. Verified on Steam install (`C:\Steam\steamapps\common\Far Cry 3\bin\`), process 29068, heartbeat pokes #1–#2800+ all succeeded with readback `[g1]=0x43521E6F [g2]=0x43521E6F`.
- **Single-instance limitation:** only one `farcry3_d3d11` window can run at a time. Second instance launched with `-client ... -ip 127.0.0.1` exits immediately. Two-client walk test blocked by this.
- **Transport verdict:** Transport A (engine globals write) works as a diagnostic but is not sufficient — the real co-op switch is `[this+0x4c]` on the mode manager and `[service+0x8c0]` on `CFCXPlaylistService`, needing runtime trace. Transport B (custom netcode over Winsock/lan via `storm::echo`) is the path forward: FC3 imports the full Winsock API (43 functions), `storm::echo` has LAN/loopback discovery (`BroadcastLanDiscovery2`, `DiscoverSession`) and config vars (`LanMatchmakingDiscoveryOnLoopbackEnable`, `LanMatchmakingReuseAddress`, `LanHostBroadcastPort`, `LanClientBroadcastPort`). Next step: live loopback probe with solo262/1.05 mod to see if a second instance can discover/join the first offline.

## Tools built (local, from source)

- **Gibbed.FarCry3.Pack.exe** and **Gibbed.FarCry3.Unpack.exe** built from https://github.com/gibbed/Gibbed.Dunia with the local patch in FarCry3Coop `docs/gibbed-dunia-fc3.patch`. Built with .NET SDK 8.0.426, target net48. Output in `Gibbed.Dunia/projects/Gibbed.FarCry3.Pack/bin/Release/` and `Gibbed.FarCry3.Unpack/bin/Release/`. Unpack tool verified running (`--help` works). These read/write Dunia archives (`.forge`/`.patch`/`.fat`) and are needed by FarCry3Coop's `build_patch.ps1`.

## Unknowns

- Far Cry 3 exact Steam version number: unknown (build id 13146413 known)
- Whether FC3 1.06 has working offline co-op session layer: unknown
- Whether story scripts can run with multiple Jasons: unknown (host takes scripted parts; others watch or are moved — from FarCry3Coop PLAN.md)
- Whether saves are tied to Ubisoft accounts requiring state sync: unknown
- Whether two game instances can run simultaneously on one PC: **no** — tested, only one `farcry3_d3d11` window stays open; second instance exits immediately
- Whether `execLines` consumer can be isolated statically: **dead end** — generic container idiom `mov ecx,[0x12829424]; call 0x106c99b0; mov eax,<str>; call 0x11788480` occurs 8,311 times in FC3_d3d11.dll