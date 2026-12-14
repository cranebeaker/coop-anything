# Metal Gear Solid 2: research notes

Raw notes from the first research pass (2026-12-06), three parallel searches. Each claim is
labelled VERIFIED (source read), UNVERIFIED (search snippet only) or INFERENCE. The summary and
plan are in [README.md](README.md).

Network limits of this pass: only github.com (pages and `git clone`) was reachable. Steam,
SteamDB, Nexus, ModDB, YouTube, Reddit, X, archive.org, Wikipedia, PCGamingWiki, ProtonDB and
most news sites were blocked, and the GitHub REST API was unavailable. Treat everything from
those hosts as unverified, and re-check it from a normal connection.

The co-op mod these notes lead to is public at https://github.com/kippera/mgs2-coop. Paths such
as `mod/src/coop.cpp` and `mod/tools/...` and the commit ids below refer to that repo.

**Provenance.** Everything the mod hooks was mapped from the retail binary, with the MGS1
decompilation and pre-2026 public tools as the only outside references. No code, symbol names or
patterns from other Master Collection mods were copied into the mod. Where a fact below was
read in another project, that project is named as the source.



---

## MGS2 co-op / multiplayer: prior-work search

Run date: 2026-12-06. Target: METAL GEAR SOLID 2 (Master Collection Vol.1, Steam, 2023), but finds on any version count.

### Network limits of this run (read first)

Page fetching worked **only for github.com** (WebFetch plus `git clone --bare`). These hosts
were blocked by the session's network policy (DNS not resolved / proxy 403), so everything from them
comes from **search-engine snippets only**: videogamer.com, nexusmods.com, dsogaming.com, gamesradar.com,
3dnews.ru, ixbt.games, generationamiga.com, youtube.com, old.reddit.com, web.archive.org, and
x.com (not attempted after the others failed). The GitHub REST API (`gh api`) was also refused (no linked account);
repo facts below come from the web pages and from bare clones.

So: **no MGS2 co-op project page was read directly in this run.** Every MGS2 co-op claim below is UNVERIFIED
until someone opens the YouTube video, X post, or VideoGamer article.

### Summary

- **An MGS2 co-op mod has been shown, by SolidSnake11 (X: @RSolidSnake11).** It is local, two controllers on one PC,
  with online play planned through Parsec (remote play, not netcode). An X post dated 2025-07-13 links a YouTube video
  "Metal Gear Solid 2 Coop Mod: Two Controllers Support". It has not been released. I found no source code, license,
  or 2026 update. UNVERIFIED (snippets only).
- **A second MGS2: Substance co-op mod is teased by felipesfx ("Felipe")**, the author of the MGS1 co-op mod. 3DNews
  (Aug/Sep 2026) reports about 10% progress. It targets the **classic GOG/PC releases, not the 2023 Master Collection**,
  and works as real online co-op, with each player running their own session and camera. Not released. UNVERIFIED.
- **Sibling games:** felipesfx's **MGS1 co-op mod** (alpha trailer Sep 2026, about 50%, Patreon, said to be free on
  release) syncs animations and positions, shows both players on radar, and shares items. It is the closest working
  reference design. MGO1 (on MGS3 Subsistence) has a GPL-3.0 private server, curi0us/mgops, by SaveMGO people
  (VERIFIED, last commit 2019). No co-op mod exists for MGS3 / MGS3 MC / Delta / ZOE2 (not found by the searches listed below).
- **None found by these searches:** an MGS2 repo on GitHub with networking code, a Nucleus Co-op handler,
  MGS2 netplay reports on any PCSX2 netplay fork, or anything on Nexus metalgearsolid2mc or ModDB.

### Finds

#### 1. SolidSnake11: "Metal Gear Solid 2 Coop Mod": UNVERIFIED, the most relevant find
- Links: X post https://x.com/RSolidSnake11/status/1944404487495418310 (tweet ID decodes to **2025-07-13 14:32 UTC**);
  article https://www.videogamer.com/news/awesome-metal-gear-solid-2-co-op-mod (fetch blocked); the YouTube video
  itself was not found in search and youtube.com was blocked.
- Author: SolidSnake11 / @RSolidSnake11. Same handle posted "Metal Gear Solid 2 HF.BLADE Mod v2.0 is now live"
  (https://x.com/RSolidSnake11/status/1938335813626171825, about 2025-06-26), so he is an established MGS2 modder.
  Which game build he mods (Master Collection or 2003 PC Substance) is **not confirmed**. VideoGamer calls it
  "the PS2 game", meaning the game, not the platform.
- License: none stated (no source found).
- Last confirmed activity: 2025-07-13 (X post). A search for 2026 updates found nothing.
- What it syncs, from snippets: two players with two controllers on **one PC / one game instance** (couch co-op).
  A Russian-language summary says both players show on the radar. Online play is "via a tool such as Parsec",
  which is screen streaming, so there is no netcode. The modder calls it "glitchy as hell" because so much is patched.
  One snippet says he was "trying to force a split screen mode so each player can go their separate ways". That snippet
  came from an unnamed forum and is low confidence. Nothing says whether enemies, story, or items are shared.
  Since it runs as one instance, enemies, world, and story are shared by construction.
- Status: in development, not released, no ETA. Bug reports: unknown (X / YouTube comments).
- Caution: several outlets and an obvious content-farm page (berkeleyhistoricalsociety.org/?p=8361) mix this project up
  with Felipe's MGS1 mod. One search summary also confused them.

#### 2. felipesfx (Felipe): MGS2: Substance co-op teaser: UNVERIFIED
- Links: https://3dnews.ru/1148095 (fetch blocked); also referenced by ixbt.games 2026-08-20 and 2026-09-07 (blocked).
- Author: felipesfx / "Felipe" (YouTube channel and Patreon. The URLs were not surfaced by search.)
- License: none stated. He says his mods will be free and not locked behind Patreon.
- Last confirmed activity: the MGS2 teaser was at the end of the MGS1 alpha trailer, Aug-Sep 2026.
- What it syncs: unknown for MGS2. Reported progress about 10%. It targets **classic GOG editions**, not the 2023
  remasters. For the MGS2 GOG/PC build that means the 2003 PC Substance lineage. If it works like his MGS1 mod, each
  player runs a separate game instance, with networked sync.
- Status: early WIP, not released.

#### 3. felipesfx: MGS1 Coop Mod (sibling game): UNVERIFIED
- Links: gamesradar (2026-08-19), dsogaming "classic-metal-gear-solid-will-soon-get-a-co-op-mod" and
  "metal-gear-solid-co-op-mod-alpha-trailer-released", ixbt.games, 3dnews, egamers.io, generationamiga
  (all blocked; snippets only).
- Target: GOG classic MGS1 (PC), not the Master Collection.
- Syncs, per snippets: player positions and animations, both players on radar, item sharing, emotes, alternate outfits.
  Each player has their own session and camera ("no shared camera"). Cutscenes are not adapted for co-op.
  Known bug: a guard killed by player 2 flies far away. Planned: third-person camera, 1v1 mode, adjustable boss health.
  The Jeep finale stays solo.
- Status: alpha, about 50%, Patreon launched. One outlet expects no public build before 2027.
- Relevance: same author, same approach. This is the best existing design reference for MGS2.

#### 4. curi0us/mgops: Metal Gear Online 1 private server: VERIFIED (GitHub page and clone)
- https://github.com/curi0us/mgops. License **GPL-3.0**. 7 commits, last **2019-12-26** ("Adding simple DNS script").
  It contains Java sources under `src/com/savemgo/mgo1`, an SQL schema, and PHP web pages. Linked to savemgo.com.
- This is a server for MGO1, which shipped on MGS3: Subsistence (PS2). It has no protocol docs. It documents
  Konami's lobby/game-server protocol, not the in-game peer sync.
- PCSX2 forum thread "metal gear online 1" (https://forums.pcsx2.net/Thread-metal-gear-online-1, fetch not attempted)
  shows a pnach with DNAS/HTTPS bypass patches for SLUS-21243. UNVERIFIED that it connects to SaveMGO.
- SaveMGO focuses on MGO2 now (RPCS3, plus a native Windows client reported Oct 2026). Its MGO1 server status in 2026
  was not found.
- Engine lineage (background, not verified in this run): MGS3 descends from MGS2's engine, and MGO1 is Konami's own
  networked mode on it. It proves the engine family can run networked play. But MGO1's netcode lives in the MGS3
  Subsistence PS2 executable, so it cannot be dropped into MGS2. At most it is a reference for how Konami synced
  players. No one was found trying to port MGO1 netcode into MGS2.

#### 5. Hooking bases and engine research (not co-op, but what a co-op mod would build on): VERIFIED
- **Lyall/MGSHDFix**: https://github.com/Lyall/MGSHDFix. **MIT**. Very active: last commit **2026-11-28**.
  It is the de-facto Master Collection MGS2/MGS3 ASI framework. It added an MGS2 first-person shooter mode
  (2026-05-20) and a third-person mode. No multiplayer commits.
- **oct0xor/mgs2sos**: https://github.com/oct0xor/mgs2sos. Third-person camera and MGS3-style controls for **PC
  MGS2: Substance (2003)**, plus `solid_mods_loader`. No license file. Last commit 2022-11-18. Single player.
- **FoxdieTeam/mgs_reversing**: https://github.com/FoxdieTeam/mgs_reversing. Matching decompilation of MGS1 Integral
  (PS1). Main executables are 100% decompiled. No license file at root. Last commit **2026-12-05**. No multiplayer
  commits on the default branch or `revert-1678-general-cleanup`. Its forks were not checked.
- VFansss/mgs2-v-s-fix (PC Substance launcher/fix, last commit 2021-01-31) and Sevenisko/MGS2-PC-Input (2023-05-05):
  single-player only.

#### 6. Remote play, split screen, and emulator netplay: not MGS2-specific
- Parsec / Steam Remote Play: no MGS2 guide found. MGS2 is single-player, so remote play only shares one player's view.
- **Nucleus Co-op**: no MGS2 or other Metal Gear handler found (splitscreen.me docs, the GitHub releases page and the
  handler hub were not opened). A handler would not help anyway, because MGS2 has no LAN mode to connect instances.
  Couchlink: no results.
- **GhostCoop** (nexusmods.com/site/mods/2119): a generic "ghost" overlay. It supports only Gothic 1 Remake and SH2 (2024).
- **PCSX2 netplay**: VERIFIED that alexsharoff/pcsx2-online (https://github.com/alexsharoff/pcsx2-online) is
  peer-to-peer input-sync netplay. It was archived 2019-11-12, its last changelog entry is from 2012, and no license is
  shown. Its compatibility list holds only fighting games. MGS2 PS2 runs as single-player, and only one player could
  control Snake. No report was found of anyone trying MGS2 on it. Official PCSX2 has no netplay.

### Not found (by the searches listed below)
- Any MGS2 co-op/multiplayer repo on GitHub, in any default branch found by search. I did not check forks or branches
  of any MGS2 mod repo for networking branches; GitHub code search was unavailable (no API).
- Any Nexus metalgearsolid2mc mod with co-op. Snippets of mod 92 show it is a randomizer.
- ModDB: the MGS2 downloads page shows an RTX Remix config and a BDU outfit only. "Battle Gear Solid" is a SWBF2 mod.
- Japanese-language sources: nothing (pixiv/weblio story pages only).
- Steam community MGS2 MC discussions: no co-op thread surfaced in snippets.
- Co-op for MGS3 / MGS3 MC / MGS Delta: none (Delta has its own Fox Hunt PvP). ZOE2 MARS: only cosmetic mods; its
  built-in versus mode is official.
- MGSV "Dynamite" co-op (unknown321) exists but uses the Fox Engine, a different lineage, so it is not reusable.

### Recommended next step for a human
Open the @RSolidSnake11 YouTube video and X timeline, and felipesfx's YouTube/Patreon. Both projects are active or
recent (2025-07 and 2026-09). Per playbook/research.md, tell the owner before starting any work: join, wait or drop
is their call. Ask whether SolidSnake11's build targets the Master Collection. If it does, it overlaps directly with
our target.

### searched: (2026-12-06)
WebSearch queries:
- MGS2 co-op mod
- Metal Gear Solid 2 multiplayer mod
- MGS2 online mod netcode
- "Sons of Liberty" co-op mod two player
- MGS2 PCSX2 netplay
- MGS2 Master Collection multiplayer mod
- SolidSnake11 Metal Gear Solid 2 co-op (extended)
- Metal Gear Solid 2 co-op mod Parsec couch two controllers 2025
- Metal Gear Solid co-op mod Felipe Patreon MGS1 online multiplayer
- 3dnews Metal Gear Solid кооператив мод Felipe Substance 10%
- "SolidSnake11" Felipe modder Metal Gear Solid co-op
- gamesradar Metal Gear Solid co-op world first mod online multiplayer modder
- felipesfx Metal Gear Solid 2 Substance coop mod
- site:github.com mgs2 multiplayer OR coop OR netcode
- site:github.com "Metal Gear Solid 2" co-op OR multiplayer OR online mod
- reddit r/metalgearsolid MGS2 co-op mod
- "Metal Gear Solid 2 Coop Mod" youtube
- RSolidSnake11 MGS2 coop PCSX2 OR "Master Collection" OR Substance
- videogamer MGS2 co-op mod SolidSnake11 PS2 emulator glitchy Raiden Snake second player
- MGS2 協力プレイ MOD
- メタルギアソリッド2 オンライン マルチプレイ 改造
- MGS2 кооператив мод
- Metal Gear Solid 2 mod cooperativo multijugador
- Nucleus Co-op Metal Gear Solid 2 handler split screen
- savemgo Metal Gear Online 1 revival server MGS3 Subsistence PCSX2
- mgs_reversing FoxdieTeam multiplayer OR coop OR netplay
- Metal Gear Solid 3 co-op mod multiplayer Snake Eater Master Collection OR Delta
- Metal Gear Online Subsistence MGO1 private server revival PS2 2025 OR 2026
- felipesfx Patreon OR YouTube "MGS1 Coop Mod"
- steamcommunity METAL GEAR SOLID 2 Master Collection discussion co-op OR multiplayer OR "remote play together"
- MGS2 decompilation OR reverse engineering project github Substance PC source
- Zone of the Enders 2nd Runner MARS multiplayer mod online versus netplay
- "Battle Gear Solid" mod moddb
- MGS2 Parsec play with friend online "Metal Gear Solid 2"
- site:moddb.com "Metal Gear Solid 2" multiplayer OR coop
- site:nexusmods.com metalgearsolid2mc coop OR multiplayer OR "two player"
- GhostCoop nexus mods supported games list Metal Gear
- SolidSnake11 MGS2 coop mod release OR update OR beta 2026 (extended)
- SolidSnake11 "HF.BLADE" MGS2 mod Master Collection
- MGS2 coop mod "split screen" SolidSnake11 work in progress forum
- Metal Gear Online Subsistence PCSX2 online play DNAS savemgo guide
- youtube "MGS2" "co-op" OR "coop" mod gameplay two snakes Raiden 2025 2026
- reddit PCSX2 Metal Gear Solid 2 netplay OR "play online" friend
- Couchlink OR "Nucleus Co-op" "Metal Gear Solid" handler

Pages fetched successfully (VERIFIED):
- https://github.com/oct0xor/mgs2sos (page and bare clone)
- https://github.com/curi0us/mgops (page and bare clone)
- https://github.com/FoxdieTeam/mgs_reversing (page and bare clone, branches, commit grep)
- https://github.com/alexsharoff/pcsx2-online (page)
- Bare clones: Lyall/MGSHDFix, VFansss/mgs2-v-s-fix, Sevenisko/MGS2-PC-Input

Fetch attempts that were BLOCKED (network policy):
- https://www.videogamer.com/news/awesome-metal-gear-solid-2-co-op-mod
- https://www.nexusmods.com/metalgearsolid2mc/mods/92
- https://www.dsogaming.com/?p=196237 and ?p=196666
- https://3dnews.ru/1148095/...
- https://ixbt.games/en/news/2026/09/07/...
- https://www.gamesradar.com/games/metal-gear/metal-gear-solid-is-getting-co-op-after-28-years-...
- https://www.generationamiga.com/2026/08/19/...
- youtube.com, old.reddit.com, web.archive.org (reachability probe: proxy 403)
- api.github.com via gh (403: no linked GitHub account / repo not enabled)

Not checked: x.com pages directly, YouTube videos tab, Discords (MGSHDFix, SaveMGO, felipesfx), archive.org,
GitHub forks/branches of SolidSnake11 or felipesfx (no repos known), the owner question (who they have heard of).

---

## MGS2 (Master Collection Vol.1, Steam): technical facts and modding stack

Research for a co-op mod built from zero by hooking the native exe. Prepared 2026-12-06.

Legend: **VERIFIED** = I read the page, repo or source myself. **UNVERIFIED** = from a search-engine
snippet or a secondary report I could not open. Most non-GitHub hosts were unreachable from this
session (see "Blocked pages" at the end), so store/SteamDB/Wikipedia/Konami facts are mostly UNVERIFIED.

Repos were read as local shallow clones.

---

### 1. Identity

| Fact | Value | Status / source |
|---|---|---|
| Steam AppID, MGS2 | **2131640** (standalone app "METAL GEAR SOLID 2: Sons of Liberty - Master Collection Version") | VERIFIED: the test install's Steam app ID (triage below); MGSHDFix's supported-game list agrees |
| Sibling AppIDs | MGS1 **2131630**, MGS3 **2131650**, MG/MG2 (MSX) **2131680**, Vol.1 Bonus Content **2306740** | VERIFIED: MGSHDFix's supported-game list; MGSM2Fix README links and `game_actions_2131630.vdf` |
| Vol.1 bundle | Sold as a Steam bundle of the separate apps; bundle ID not found. SteamDB snippet mentions package 886313 (US/NA) | UNVERIFIED |
| Depots / DLC | Windows depot 2131641 (~18.1 GiB), separate Steam Deck depots; language DLC 2314260 (JP), 2314261 (International) | UNVERIFIED (SteamDB snippet) |
| Main exe | `METAL GEAR SOLID2.exe` in the game root, plus `launcher.exe` (Unity, `UnityPlayer.dll`), `Engine.dll`, `renderer.dll`, `steam_api64.dll`, `sdkencryptedappticket64.dll`. Save folder `mgs2_savedata_win` | VERIFIED: the test install's folder |
| Launcher -> game args | launcher passes `-region <r> -lan <l> -selfregion EU -launcherpath launcher.exe -ctrltype <t>`; launcher can be jump-started with `-jump gamestart`. MGSHDFix writes `steam_appid.txt` to allow direct exe launch | VERIFIED: MGSHDFix's launcher handling (read 2026-12-06) |
| Bitness | **64-bit** (PE image base `0x140000000`, x64 Ultimate ASI Loader) | VERIFIED: MGS2-PCVR `src/shared/dg_anchors.h`; MGSHDFix ships the x64 Ultimate ASI Loader |
| Graphics API | **Direct3D 11** | VERIFIED: MGSHDFix and MGS2-PCVR both hook Direct3D 11 |
| Current retail exe | size 10,811,976 bytes; SHA-256 `9C8575E6B2D6449636D1A04B63EF8C9E44C3AECF84CADDDC27B4874C62688F2B`; PE timestamp `0x696EFC83` = 2026-01-20 UTC; entry RVA `0x0186B310`; SizeOfImage `0x018A5000` | VERIFIED: MGS2-PCVR `dg_anchors.h` ("approved retail identity") |
| Current game version | MGS2 section **Ver. 2.1.0** in the Feb 2026 "final update" (Konami's collection-wide "Version 3.0" update) | UNVERIFIED (Metal Gear Informer / Gematsu / finalweapon snippets). The exe timestamp above fits that date |
| DRM | **Not determined.** No source mentions Denuvo. Steamworks is present (`steam_api64.dll`, `sdkencryptedappticket64.dll`). The entry point sits 0x39CF0 bytes before the end of the image, which is where a SteamStub `.bind` section would put it, but that is only a hint. Check the section table locally before any static analysis (playbook rule: do not unpack a SteamStub wrapper). Mods resolve every address at runtime from the loaded module (MGSHDFix pattern scans; PCVR reads the live image), which works either way | UNVERIFIED / inference |
| Linux / Proton / Deck | Konami 1.4.1 (29 Jan 2024) added Steam Deck support; MGS2/MGS3 re-reviewed as **Deck Verified**. At launch (Oct 2023) it was broken on Deck; Valve shipped a Proton hotfix for a cutscene crash | UNVERIFIED (GamingOnLinux, Siliconera snippets). MGSHDFix README (VERIFIED) documents Proton use: `WINEDLLOVERRIDES="wininet,winhttp=n,b" %command%` |
| Who ported | Credits disagree: Wikipedia snippet lists **Konami, Rocket Studio, M2**; Giant Bomb lists **Konami, Virtuos**. No source ties a studio to the MGS2 port specifically. M2 did the emulated MGS1/MSX/NES content (MGSM2Fix targets the "M2ENGAGE" emulator) | UNVERIFIED |
| Code base | MGS2 and MGS3 are conversions of **Bluepoint Games' 2011 HD Collection** (HD Edition, Substance content), not PS2 emulation. The exe is native C/C++, Bluepoint code on top of the Konami PS2 engine. Only the launcher is Unity | Wikipedia snippet (UNVERIFIED); the PDB path in the exe names a Bluepoint (`BP`) tree (VERIFIED, triage below) |

#### Patch history (Steam; UNVERIFIED unless noted)

| Version | Date | MGS2-relevant notes |
|---|---|---|
| 1.0 | 24 Oct 2023 | launch; 1080p/60 caps, no PC options, controller-first |
| 1.2.0 | late Oct/Nov 2023 | referenced by the legacy LiveSplit script ("will probably only work on 1.2.0"; VERIFIED in hau5test repo) |
| 1.3.0 | mid Nov 2023 | ~20 fixes across the collection, manuals |
| 1.3.1 | 27 Nov 2023 | console trophy fix, not PC |
| 1.4.0 | Dec 2023 (PC first) | Steam button-priority fix |
| 1.4.1 | 29 Jan 2024 | Steam Deck support for MGS2/MGS3 |
| 1.5.0 | Mar 2024 | pause menu, text fixes, Steam Input |
| 2.0.0 | 25 Sep 2024 (Steam first; consoles 15 Nov 2024) | resolution option, KB/M aiming, rendering settings; texture limit raised to 128 MB (VERIFIED: MGSHDFix comment) |
| 2.0.1 | ? | exists: an MGSHDFix comment names it (VERIFIED) |
| 2.1.0 | Feb 2026 "final update" | minor fixes (Switch codec audio etc.) |

Expect every Konami patch to move RVAs. Static RVAs in the CrowdControl pack / LiveSplit script are version-bound; MGSHDFix and PCVR use byte patterns.

---

### 2. Mod frameworks, fixes, trainers, symbol maps

#### MGSHDFix (the base everyone builds on)

- Links: https://github.com/ShizCalev/MGSHDFix (canonical; https://github.com/Lyall/MGSHDFix redirects to the same history), mirror https://gitlab.com/ShizCalev/MGSHDFix, Nexus https://www.nexusmods.com/metalgearsolid2mc/mods/49.
- Maintained by Lyall, Afevis (ShizCalev) and contributors. License **MIT**. Last commit 2026-11-28; latest release 5.0.4 (Nov 2026). ~916 stars. VERIFIED (clone).
- Injection: **Ultimate ASI Loader x64**, shipped as `winhttp.dll` with a copy as `wininet.dll`. The plugin is `plugins/MGSHDFix.asi` plus a "Config Tool". VERIFIED. (MGS2-PCVR's README says the loader is `winmm.dll`; treat as PCVR's error or an alternative.)
- Hooking: safetyhook (inline + mid-function hooks), zydis, byte-pattern scans of the base module. VERIFIED.
- It labels many engine internals in its source. The co-op mod does not use its code, names or patterns; it only has to coexist with it (players install MGSHDFix for the ASI loader). See "MGSHDFix compatibility" further down.

#### MGS2-PCVR (best reference for rendering a second viewpoint)

- https://github.com/Shiffo0/MGS2-PCVR, Shiffo0, **MIT**, v0.6.5, last commit 2026-12-06. VERIFIED (clone).
- An ASI (`dg_hook.asi`) that redraws each game frame from a second camera ("Two Eye rendering: the game draws one eye as usual, and the mod redraws that same frame from the other eye's position"), using D3D11 constant-buffer retargeting. Directly relevant to split-screen.
- `src/shared/dg_anchors.h` (3,000 lines): fail-closed pattern resolver with the exact retail exe identity (above), player pad / pad-mask / weapon-fire / player body anchors, and **pad layout: stride 40 bytes, 4 entries, status +4, press +8, flags +36; a direct-input pad follows the 4-pad array**. README states it contains no MGS2 source code.

#### Other MC hooks and tools

| Tool | Link | Author / license / last activity | What it reveals | Status |
|---|---|---|---|---|
| WarpWorld CrowdControl pack | https://github.com/WarpWorld/CCPack-PC-MGS2 | WarpWorld; no license file; 2026-10-20 | `MGS2.cs` (2,777 lines): static RVAs into `METAL GEAR SOLID2.exe`: linkvarbuf pointer at `+949340`, pause `+17DBC7C`, alert/evasion timers `+16C9568/+16C9584`, guard wake/sleep code `+159EAD/+159498`, weapons/items `+1540C20`, flinch `+17DF660=>+A8`. Version-bound | VERIFIED |
| LiveSplit autosplitter | https://github.com/hau5test/livesplit_asl_mgs2mc | Hau5test (from bmn's work, help from Afevis); MIT; 2026-10-25 | linkvarbuf at `exe+949340` with Health `+FA`, play time `+138`, stage/room strings `+1C/+2C`; legacy file covers Substance PC `mgs2_sse.exe` + V's Fix and MC 1.2.0 (`94E7C0`) | VERIFIED |
| GCX text editor | https://github.com/Giza/mgs_gcx_editor | Giza (tr1ton); no license; 2025-09-19 | Python export/import of text tables in MGS2/MGS3 HD `.gcx` (and PS2 MGS2) | VERIFIED |
| SeaLouse | https://github.com/Jacky720/SeaLouse | Jacky720; GPL-3.0; 2026-09-12 | Blender import/export of `.kms` (in-game model), `.evm` (cutscene model), `.cmdl` (MC-only supplement) | VERIFIED |
| CTXR-Converter (CTXR3) | https://github.com/316austin316/CTXR-Converter | 316austin316; 2026-06-04 | `.ctxr` <-> PNG/TGA/DDS for MGS2/MGS3 HD | VERIFIED (README) |
| Ctxr_Tool | https://github.com/Jayveer/Ctxr_Tool | Jayveer; Nov 2023 | `.ctxr` <-> DDS | UNVERIFIED (search page; clone needed auth) |
| MGS2 Community Bugfix Compilation | https://github.com/ShizCalev/MGS2-Community-Bugfix-Compilation, Nexus mods/52 | Afevis | asset fixes via `bp_assets`/`manifest` files; tool list (Jayveer Noesis plugins, CTXR3, CTXRTool, own `.tri` rebuild tools) | VERIFIED (README via raw) |
| MGSM2Fix | https://github.com/nuggslet/MGSM2Fix | nuggslet; MIT; 2026-09-17 | For M2ENGAGE emulated titles (MGS1, NES MG, Vol.2 bonus). **Not relevant** to MGS2's native exe | VERIFIED |
| MGHook | https://github.com/GrzybDev/MGHook | GrzybDev; 2026-12-06 | string/font hook for MG/MG2 (MSX). Not MGS2 | VERIFIED (README) |
| mgs-mc-modkit | https://github.com/cntrl-alt-lenny/mgs-mc-modkit | Steam Deck/Linux one-click mod setup | UNVERIFIED (search page) |
| Dev Menu mod | https://www.nexusmods.com/metalgearsolid2mc/mods/2 | enables the developer menu (now also an MGSHDFix option) | UNVERIFIED (Nexus blocked) |
| Cheat Engine table | gamepressure "MGS 2 Cheat Table v.2042024" by RMLSNK | last update ~May 2024; contents unknown | UNVERIFIED |
| WeMod trainer | community.wemod.com thread 283597 | 3 cheats | UNVERIFIED |
| FearLess Revolution | none found by search | | UNVERIFIED (site not reachable) |

#### Decompilation / symbol maps

- **No MGS2 MC or HD decompilation exists.** GitHub search "mgs2 decomp / reversing / ghidra" returned 0 repos (VERIFIED via github.com search page).
- **GirianSeed/mgs2old** https://github.com/GirianSeed/mgs2old: "Decompilation of the 2001 game METAL GEAR SOLID 2" (README); actually configured for **SLUS_205.54** (US PS2 *Substance*) with splat (`config/SLUS_205.54.yaml`, 245 symbols). 683 `.c` stubs with author-directory paths (`user/<developer>/...`), only ~12 with any code; mostly `// todo: decompile`. No license file; last commit 2026-09-20; one author (J.Ingram/GirianSeed, also active in FoxdieTeam). Early skeleton, useful for names and file layout only. VERIFIED.
- MGS1 comparison: FoxdieTeam/mgs_reversing (active, last commit 2026-12-05) declares `GV_PAD GV_PadData[4]` and `GV_DemoPadStatus[2]` in `source/libgv/libgv.h`; MGS2 inherited the same libgv design. VERIFIED (local clone).
- Ghidra PS2 support: chaoticgd/ghidra-emotionengine-reloaded (UNVERIFIED).
- PS2 ELF debug symbols / Substance PC 2003 (`mgs2_sse.exe`, a port of the Xbox version) symbol map: none found. UNVERIFIED.
- Static recompilations (not decomps): Parruka/mgs2psp (PS2 PAL -> PSP, MIT), luisxl15 MGS2 HD for Android (from the NVIDIA SHIELD ARM32 HD binary, GPL-3.0), Camamell/MGS2-Rewrite (Rust/Bevy Tanker rebuild reading your disc). VERIFIED (READMEs via WebFetch).

#### Substance PC 2003 scene (older exe, different code)

- V's Fix: https://github.com/VFansss/mgs2-v-s-fix, Alessio Di Giacomo (VFansss), last commit 2021-01-31, ~605 stars, C# launcher/config for `mgs2_sse.exe`. VERIFIED (clone).
- oct0xor/mgs2sos (3rd-person camera for Substance PC, includes `solid_mods_loader`; last commit 2022-11-18; no license file). VERIFIED (clone).
- Sevenisko/MGS2-PC-Input (KB/M, 2023-05). VERIFIED (clone date only).
- bmn's ASI plugin `bmn/_mgs2mods_` (Substance PC) - clone needed auth (private/renamed). UNVERIFIED.
- Useful only as background: MC's exe is the Bluepoint HD code, not the 2003 Xbox-derived PC port.

---

### 3. Data formats and tools

- **MC keeps loose files, not PS2 `STAGE.DAT`/DAR/QAR archives.** VERIFIED (test install's folder layout):
  - scripts: `assets/gcx/<region>/_bp/scenerio_stage_<area>.gcx` (241 in `eu/_bp`) and `scenerio.gcx`; per-stage folders `<region>/stage/<stage>/` with `manifest.txt` and `bp_assets.txt` (Bluepoint asset lists);
  - textures `textures/flatlist/_win/*.ctxr`, `.tri` texture containers, models `.kms`/`.evm`/`.cmdl`, subtitles/text `.sdt`, `.row`.
- **GCX = compiled GCL** (Game Command Language) bytecode: commands are 24-bit name hashes followed by typed operands (own reading of the binary, see "Engine map"). Text tables at the end are what the GCX editor dumps. VERIFIED.
- PS2-era tools: Jayveer/Arsenal (PS2 `STAGE.DAT`, face archives; 2021), Jayveer/Solideye (DAR/QAR/SLOT/STAGE for **MGS4**), Jayveer/Rex (MGS1 PS1). VERIFIED (clones). Jayveer/MGS-KMS-EVM-Noesis (Noesis plugin for MGS2 models; UNVERIFIED). Whether MC still contains a `.dar` anywhere: not seen in MGSHDFix; UNVERIFIED.
- Nexus desktop mod manager for MGS2/MGS3 MC with CTXR <-> PNG workshop: UNVERIFIED (snippet).

---

### 4. Internals relevant to co-op

- **Multi-pad input exists in the engine.** MC MGS2 keeps a 4-entry pad array (40-byte stride) plus a direct-input pad (VERIFIED: PCVR anchors); MGS1's engine had `GV_PadData[4]` (VERIFIED: mgs_reversing). Pad 0 is the merged player pad that gameplay reads.
- **Controller 2 already drives NPCs in one place**: speedrunners found the guards at the gate in MGS2's end-game escape can be steered with the 2nd controller's D-pad (PlatonicGuy / TwitchPlaysSpeedruns, 2021). UNVERIFIED (Automaton/Game Tyrant snippets). An earlier PS2 Trial Edition let port 2 change HUD colours (TCRF note, UNVERIFIED). This suggests a port-2 read path in enemy AI worth finding (start from the pad array, pad index 1/2).
- **Pad-demo replay**: MGS1's engine can feed recorded pad input to the player (VERIFIED: mgs_reversing); INFERENCE: MGS2 kept it, a natural seam for injecting a remote player's input.
- **Actor system**: MGS1's `GV_ExecActorSystem()` runs all actors each tick (VERIFIED: mgs_reversing). Only one player actor per stage; the player character is chosen by the resident pack (`r_tnk0`, `r_plt0`, ...; VERIFIED: MGS2-Cheat-Trainer). A second player means spawning a second player actor or puppeting an NPC.
- **Modes with different player setups** (all single-player): Tanker, Plant, Snake Tales ("Alternate"), VR missions, Boss Survival, Casting Theater, Demo Theater. VERIFIED (the game's menus). No 2-player mode in any of them.
- **Debug menus**: a developer stage-select menu survives in the MC exe; MGSHDFix can boot into it and has a "Return to Developer Menu" hotkey. VERIFIED (README). Bluepoint's unfinished 3rd-person and first-person cameras are also in the exe (enabled by MGSHDFix). VERIFIED (README) / press UNVERIFIED.
- **Second viewpoint rendering** is proven possible without running the game twice (PCVR redraws the frame from another camera). VERIFIED.

---

### Blocked pages (could not fetch: DNS blocked in this session)

store.steampowered.com, steamdb.info, api.steamcmd.net, en.wikipedia.org, www.konami.com, www.nexusmods.com, www.pcgamingwiki.com, www.protondb.com, kotaku.com, www.gigazine.net, automaton-media.com, www.pcgamer.com. GitHub REST API (`api.github.com`) refused (no linked account); github.com pages and `git clone` of public repos worked. `bmn/_mgs2mods_` and `Jayveer/Ctxr_Tool` asked for credentials on clone (private, renamed or removed).

### searched: (2026-12-06)

- github.com: ShizCalev/MGSHDFix (clone, tags, `mgs2-gcx-baseline` tag, history since 2025-06), Lyall/MGSHDFix, releases page
- github.com: nuggslet/MGSM2Fix, Giza/mgs_gcx_editor, Shiffo0/MGS2-PCVR, WarpWorld/CCPack-PC-MGS2, hau5test/livesplit_asl_mgs2mc, GirianSeed/mgs2old, Jacky720/SeaLouse, Jayveer/Arsenal, Jayveer/Solideye, VFansss/mgs2-v-s-fix, oct0xor/mgs2sos, Sevenisko/MGS2-PC-Input, 316austin316/CTXR-Converter, GrzybDev/MGHook, FoxdieTeam/mgs_reversing (existing local clone), ShizCalev/MGS2-Community-Bugfix-Compilation (README via raw)
- github.com search: "mgs2" (pages 1-2, by updated), "metal gear solid 2" (by stars), "mgs2 decomp OR reversing OR ghidra" (0), "mgs2 trainer/cheat/multiplayer/coop" (0), "ctxr", "master collection metal gear", "mgs2 asi"; README pages of Parruka/mgs2psp and luisxl15 Android port
- web search: MGSHDFix; Steam AppIDs/SteamDB; bundle ID; port developers / Bluepoint base; update 2.0.0 and patch history 1.3-2.1; final update Feb 2026; Steam Deck/Proton; DRM/Denuvo/SteamStub; PCGamingWiki; Cheat Engine tables / FearLess / WeMod; V's Fix; Jayveer tools; MGS2 PS2/Substance PC symbols; 2nd-controller guard control; dev menu; hidden 3rd-person camera; Nexus texture tools

---

## Metal Gear Solid 2: engine internals for building co-op from zero

Target: *Metal Gear Solid 2: Sons of Liberty - Master Collection Version* (Steam, app 2131640,
`METAL GEAR SOLID2.exe`, x64, Bluepoint-derived HD port). Knowledge from PS2 SoL/Substance, the
2003 PC Substance port, and MGS1 (the engine's ancestor) is used where it carries over.

Labels used throughout:

- **VERIFIED**: I read the source file or page myself (clone or fetch), cited with a path or URL.
- **UNVERIFIED**: seen only as a search-result snippet; the page was not read.
- **INFERENCE**: my own reading; not stated by any source.

**Provenance.** Sources used here are the MGS1 decompilation (mgs_reversing), KCEJ-Wiki (2018),
oct0xor (2022), Jayveer (2021), the MC randomizer and trainer, and our own reading of the retail
binary.

---

### 1. Engine architecture lineage

#### 1.1 MGS1 per the FoxdieTeam decompilation (VERIFIED)

Source: [FoxdieTeam/mgs_reversing](https://github.com/FoxdieTeam/mgs_reversing), shallow clone at
commit `24d9af88a6b1c573b3e6a37df4f657cfc0c7d1f2` (2026-12-05). The README says the
*MGS Integral* main executables `SLPM_862.47/48/49` are 100% decompiled to matching C;
per-stage overlays are work in progress. A `dev_exe` build variant embeds overlays and
`build/run.py` relaunches PCSX-Redux on each rebuild (README, "How to build").

Library layout (`source/`): `libgv` (actors, memory, messages, pad, math), `libgcl` (script
interpreter), `libdg` (rendering), `libhzd` (collision/zones), `libfs` (CD/stage loading),
`game` (the GM game manager), `chara/snake` (the player), `enemy`, `animal` (bosses and
special enemies), `overlays/<stage>` (per-stage code).

**Actor/task system (`libgv/libgv.h`, `libgv/actor.c`).**

```c
typedef struct _GV_ACT {
    struct _GV_ACT *prev, *next;
    GV_ACTFUNC act;      // update callback
    GV_ACTFUNC die;      // shutdown callback
    GV_FREEFUNC free;
    const char *filename;
    int runtime, count;  // per-actor profiling
} GV_ACT;
```

- Nine doubly-linked actor lists, indexed by level: `GV_ACTOR_DAEMON(0) MANAGER(1) ASSIST(2)
  PREV2(3) PREV(4) USER(5) AFTER(6) AFTER2(7) DAEMON2(8)`. Each list has a pause mask and a kill
  level (`levels[]` table in `actor.c`).
- `GV_ExecActorSystem()` walks every list in level order and calls each actor's `act`, skipping
  lists whose pause mask matches `GV_PauseLevel` (bits: STOP, PAUSE, MENU, READERROR). This
  loop is the main game loop: `main.c` ends in `for (;;) GV_ExecActorSystem();`.
- `GV_NewActor(level, size)` allocates; `GV_SetNamedActor(this, act, die, "file.c")` sets the
  callbacks and a name; `GV_DestroyActor` is deferred; `GV_DestroyActorSystem(kill_level)` kills
  every list at or below a kill level (used on stage change). `GV_DumpActorSystem` prints per-actor
  average runtime.
- Engine daemons are actors too: `gvd.c` (frame tick, `GV_Time++`, message clear) on DAEMON,
  `dgd.c` Act1 (wait vsync, start frame, read pads) on DAEMON and Act2 (render) on DAEMON2, the
  GM daemon (`game/gamed.c`), camera system (`NewCameraSystem`).
- Messages: `GV_SendMessage(GV_MSG*)` / `GV_ReceiveMessage(address, &msg)`, where `address` is a
  name hash; max 16 messages per frame, cleared each frame by the GV daemon (`libgv/message.c`,
  `gvd.c`). GCL's `mesg` command sends these.
- Names are hashed with `GV_StrCode`: 16-bit in MGS1 (`libgv/strcode.c`).

**GCL scripting (`libgcl/`, `game/script.c`).** Bytecode with typed values (`$w` short, `$b`
byte, `$f` bool, `$v` vector, `$s` string id, `$p` proc id...). Builtins `if/eval/return/foreach`
(`basic.c`); game commands registered by `GM_InitScript` (`script.c`): `mesg trap chara map
mapdef camera light start load radio restart demo ntrap delay pad varsave system sound menu rand
func demodebug print jimaku`. Variables live in two buffers (`variable.c`): `linkvarbuf[96]`
(engine-visible state: difficulty, stage hash, player position, vitality, weapons, items, stats;
names in `include/linkvar.h`) and `var_buf[1024]` (script flags). The stage script is
`scenerio.gcx` (or `demo.gcx` for the theater), registered as loader `'g'` (`gcl_init.c`).

**Stage loading and the GM game manager (`game/gamed.c`).** A stage change is a request:
`GM_LoadRequest` bit flags. Each frame the GM daemon's `Act`:
1. Accumulates play time from `GV_PassageTime`.
2. If a load request is pending and not paused: `GV_DestroyActorSystem(GV_KILL_LEVEL_NORMAL)`
   (all non-daemon actors die), reset map models, set `STATE_PADRELEASE | STATE_ALL_OFF`.
3. Once `GM_LoadComplete`: `GM_ResetMap`, `NewCameraSystem`, `GM_AlertReset`, optionally
   `GCL_SaveVar` (checkpoint snapshot, flag 0x10), then runs the stage script
   (`GCL_ExecScript`) or a single proc (flag 0x20). The script's `chara` commands create the
   actors.
4. Otherwise: game-over timer, `GM_AlertAct`, pause toggle on START, `GM_UpdateMap`, and a
   held L1+L2+R1+R2+START+SELECT soft reset (90 frames).

`chara` resolves a name hash through `GM_GetCharaID` (`game/chara.c`): first the main
executable's table (`MainCharacterEntries`: Snake, item, door, in `main/main.c`), then the
loaded stage overlay's table. Entry `CHARA_SNAKE = { 0x21ca, NewSnake }` is
`GV_StrCode("スネーク")` (`include/charalst.h`).

**Snake is an actor (`chara/snake/sna_init.c`).** `NewSnake` does
`GV_NewActor(GV_ACTOR_USER, sizeof(SnaInitWork))` and `GV_SetNamedActor(..., Act, Die,
"sna_init.c")`. On init it publishes itself through single-player globals:
`GM_PlayerControl = control; GM_PlayerPosition = ...; GM_PlayerBody = body;` and clears them in
`Die`. 133 `.c` files reference `GM_PlayerPosition/GM_PlayerControl/GM_PlayerBody`; the enemy
code reads `GM_PlayerPosition` directly for sight, shooting and laser sights
(`enemy/action.c` lines 511, 722, 826, 1991). The enemy squad brain mirrors it into
`COM_PlayerPosition` and `COM_PlayerPositionOne[8]` (`enemy/command.c`).

**Pad input (`libgv/pad.c`, `libdg/dgd.c`).** `GV_UpdatePadSystem()` runs inside DG Act1 after
vsync: reads hardware via `mts_PadRead`/`mts_get_pad`, applies button config, then:
`STATE_PADDEMO` replaces input with `GV_DemoPadStatus` (recorded pad playback), `STATE_PADRELEASE`
zeroes it, `STATE_PADMASK` ANDs with `GV_PadMask`. Result goes to `GV_PAD GV_PadData[4]`
(status/press/release/quick/dir/analog). `GM_CurrentPadData = GV_PadData` is set right after.
The Snake actor reads input through a per-actor pointer `work->field_9B0_pad_ptr`: normally
`&GV_PadData[0]`, a zeroed dummy pad when `PLAYER_PAD_OFF`, and, when
`PLAYER_SECOND_AVAILABLE` is set, whichever of pad 1/pad 2 has activity (the Psycho Mantis
port swap) (`sna_init.c` ~7765, ~8013-8026).

**Cameras (`game/camera.c`, `game/camera.h`).** One camera system actor (`NewCameraSystem`,
re-created on every stage load) owns `GM_Camera` (position/target/rotate/track/zoom, bounds,
limits, alert mask, interpolation) and a stage camera list `GM_CameraList[8]` set by the GCL
`camera` command; a separate `GM_SnakeCamera` follows the player; behind-the-wall and
first-person cameras are flags in `GM_GameStatus` (`STATE_BEHIND_CAMERA`, `STATE_CUT_IN`).

**Debug leftovers in MGS1.** `GM_DEBUGP2MODE_CAMERA/MODEL` enum (a second-pad debug camera/model
mode, `game/g_define.h` 152-155, no users in decompiled code); `select.c` is the in-game stage
select menu (the dev build adds stage names); `GV_DumpActorSystem` profiling; `demodebug` GCL
command.

#### 1.2 What carries over into MGS2

**Konami's own description (VERIFIED quote, 2002 document).** The *Document of Metal Gear Solid 2*
(Konami, 2002), transcribed in [Joy-Division/KCEJ-Wiki `Common/Code/ReadMe.md`](https://github.com/Joy-Division/KCEJ-Wiki/blob/master/Common/Code/ReadMe.md)
and [`Common/GCL/ReadMe.md`](https://github.com/Joy-Division/KCEJ-Wiki/blob/master/Common/GCL/ReadMe.md)
(commit `34c3a4d`, 2018): USER / GAME / SYSTEM / KERNEL module layers; "Each USER program is
written as a completed part (Actor). Their activation and messages to them are controlled mainly
by our original script language called GCL"; "when debugging, it constantly measures how long it
takes for each Actor's processing"; "2600 source files... more than 1.15 million lines". The GCL
sample from the same document is MGS1-style:

```
chara ドア DoorA1 -kms std_door -position 9325,0,-5050 -rotate 0,2048,0
trap DoorA1_Area スネーク -mask 入る -exec { mesg ドア DoorA1 open }
```

The player is still addressed as `スネーク` ("Snake") in MGS2 triggers, even when you play Raiden.
KCEJ-Wiki also notes the system libs: LibGV ("coordinates messages sent between actors, manages
the games' various data heaps, and routes pad, mouse, and keyboard input"), LibGCL, LibDG,
LibHZD renamed LibHZX during MGS2, LibMT (motion), MTS (thread scheduler). `scenerio.gcx`
(misspelling kept) per stage, `boss.gcx` for Boss Survival, GCX header is a little-endian Unix
timestamp shared by all scripts of a build.

**Source paths from shipping HD binaries (VERIFIED, assert strings collected in 2018).** `KCEJ-Wiki/Common/Code/path_mgs2hd.txt`
(585 asserted file paths from the HD build) includes the player (`raiden.c`, `rai_equip.c`),
NPC Snake (`npc_snake/snake_weapon.c`), the guards (`enemy/enemy.c`), Olga (`orga/...`, including
`orga_rai.c`, `orga_usp.c`), Emma (`emma/...`) and the Tengu stage (`effect/tng_stage_monitor.c`),
each under a per-developer folder in `source/user/`.
`path_mgs2win.txt` gives the 2003 PC PDB names `mgs2.pdb`, `mgs2_sse.pdb`.

**GCL/GCX in MGS2 (VERIFIED).**
- Name hash is 24-bit in MGS2 (rotate left by five within 24 bits, add the next byte; zero becomes
  1), derived from our own disassembly (see "Engine map", name hash). MGS1's is 16-bit.
- MC scenario path: `assets/gcx/<region>/_bp/scenerio_stage_<stage>.gcx`. The files start with the
  magic `LCGB` (checked on the test install). The randomizer edits these files directly
  (`MGS2_Randomizer/MGS2Randomizer.cs`, `assets\gcx\eu\_bp`).
- Decompiler: [oct0xor/gcx_decompiler](https://github.com/oct0xor/gcx_decompiler) ("Tested on
  MGS2 (PC) and MGS3 (PS2)", commit 2022-11-27). Its MGS2 command table: builtins `if switch eval
  call return print`, script commands `mesg command chara trap load map restart`. Dictionaries
  include `mgs2_reverse.txt`, ~400 chara hash -> init-function names (see 2.1) and
  `mgs2_stage_names.txt`. [Jayveer/Gcx](https://github.com/Jayveer/Gcx) says MGS1/MGS2 are not
  supported, and that GCL has `linkvarbuf`, `varbuf` and a local var buffer.
- Stage folders: `<region>/stage/<stage>/manifest.txt` and `bp_assets.txt` list what a stage
  loads (VERIFIED, test install; the mod's runtime model loading reads them).

INFERENCE: the MC exe is the MGS1 GV/GM/GCL architecture, evolved, compiled with MSVC x64 (our own
disassembly agrees; see "Engine map").

**Player actor and characters.** The player is chosen by a "resident" directory, not a
different engine path: `r_plt0..13` Raiden, `r_plt2` naked Raiden, `r_tnk0` Tanker Snake,
`r_plt_s` Snake Tales Snake, `r_vr_*` VR characters, `r_sna_b`/`r_rai_b` boss-rush (VERIFIED: the
MGS2-Cheat-Trainer reads these codes from a player pointer at +0x1C:
`MGS2-Cheat-Trainer/.../MGS2MemoryManager.cs` `DetermineActiveCharacter`).
The player source is `raiden/raiden.c` (paths above). The player's `chara` hash was
later found in the binary (see "Engine map").

**Pads.** MC keeps PS2 button bits (`UP 0x1000, RIGHT 0x2000, DOWN 0x4000, LEFT 0x8000`, face
buttons 0x10-0x80, shoulders 1-8) (VERIFIED, `oct0xor/mgs2sos .../mgs2_oct0xor.cpp`
`BUTTONS_MGS2_PC`, 2003 PC exe).

**Cameras.** The 2003
PC exe's camera daemon holds 2 channels x (9 cameras + current + master) with position, target,
bounds, limits, rotate, track, interpolation (VERIFIED, `mgs2sos` structs `CAMERA_MGS2_PC`,
`CAMERA_CHANNEL_MGS2_PC`, `DAEMON_OBJECT`). Bluepoint left an unused third-person camera and an
FPS camera in MC; MGSHDFix re-enables them (VERIFIED, MGSHDFix README "MGS2 Specific Features").

---

### 2. Buddy/escort characters as a second player's body

#### 2.1 What exists in the scripts (VERIFIED names, INFERENCE on roles)

From `gcx_decompiler/dictionaries/mgs2_reverse.txt` (chara hash -> init function, MGS2 PC):
`npc_snake_init` (0x9F11BC), `emma_init` (0x9B3B8B), `emma_locker_init`, `emma_clay_init`,
`orga_init`, `orga_rai_init`, `orga_obj_init`, `orga_hid_init`, `orga_holo_init`, `tng_a_init`,
`tng_b_init`, `tngcom_init`, `pl_dummy_init`, `pl_subject_demo_init`, `hostage_init`,
`hostcomm_init`, `defender_init`, `attacker_init`, `watcher_init`, `command_init`,
`command4_init`, `command5_init`, `defcomm_init`, `w32com_init`, `wccomm_init`, `atcomm_init`,
`paddemo_init`, `st_select_init`, `selectscr_init`, `vr_select_init`, `solidus_init`,
`fatman_init`, `vamp_init`.

- NPC Snake (Pliskin/Snake helper) is its own actor family, `npc_snake/` with a
  `snake_weapon.c` (VERIFIED path). INFERENCE: this is the Tengu-fight ally and the sniping
  cover; it is not the player actor with AI attached.
- Emma: `emma_init`, plus `emma_locker`, `emma_clay` (INFERENCE: locker scene and claymore
  handling). The trainer reads Emma's HP and O2 as their own values (VERIFIED,
  `Mgs2Offset.EmmaHpText`, `EmmaO2Text`).
- Olga: `orga_*` actors; `orga_rai.c` and `orga_usp.c` exist (VERIFIED paths). INFERENCE: Olga as
  the boss on the Tanker and as the Ninja/escort in the Plant share one actor family.
- Tengu: guard types `TenguA`/`TenguB` in the randomizer's model of the Arsenal stages
  (VERIFIED, `MGS2_Randomizer/Guard.cs`).
- Otacon: no actor name found; he appears via codec and cutscenes (UNKNOWN in gameplay).

How NPC Snake helps in the Tengu fight (UNVERIFIED, TV Tropes snippet): uses M4 with better AI
on low difficulty, USP with worse AI on higher; uses the better loadout if you enter under half
health. I found no source on rations/ammo throws.

#### 2.2 Has any mod made them player-controlled? (No evidence found)

- No MGS2 co-op or multiplayer mod was found (UNVERIFIED search, Co-Optimus and Steam threads
  say MGS2 has none). The only Metal Gear co-op mods in this hub's DIRECTORY are for MGSV and
  MGR.
- "Play as Snake in the Plant" mods are model swaps: a YouTube mod "swaps raidens biped into twin
  snakes snake model"; a Nexus thread says MGS1 Snake in the Plant "is not possible", later
  "got it to work... with issues"; a randomizer commenter recalls a Substance mod with Snake's
  roll and VFX (all UNVERIFIED snippets; Nexus fetch blocked).
- No public mod made Emma, Olga or NPC Snake controllable.

#### 2.3 What makes a second body feasible (INFERENCE, grounded in VERIFIED facts)

1. Snake already runs in Plant stages as the player: Snake Tales uses resident `r_plt_s` and VR
   uses `r_vr_s`. So the Plant's maps and enemies already handle a Snake player.
2. The engine is single-player in its globals: MGS1 publishes one `GM_PlayerControl/Position/Body`
   and enemies read them directly; INFERENCE: MGS2 keeps the same pattern (confirmed later in the
   binary, see "Engine map"). A second player is a puppet that must **not** write those globals.
3. Options for the puppet body: (a) spawn an extra NPC actor (`npc_snake`, `pl_dummy`) through
   the chara lookup; (b) a bare model actor driven from network transforms. Option (a) only works
   in stages whose resident/stage cache contains that actor's models and motions (asset lists are
   per stage).
4. Driving input: MGS1 lets the player actor read from a per-actor pad pointer and already
   supports a second pad (`PLAYER_SECOND_AVAILABLE`), and it has pad-demo playback. A local-only
   second player actor would need its own pad pointer, which is UNKNOWN for MGS2 at this point.
5. Making enemies notice player 2: MGS1's squad brain tracks one player position
   (`COM_PlayerPosition`) per frame. Expect to patch enemy sight/noise checks to iterate over
   players, or to alternate the "player" position (costly). This is the main hard problem.

---

### 3. Determinism and sync-relevant facts

#### 3.1 RNG

- MGS1: gameplay RNG is libc `rand()`; `GV_RandU(n) = (n-1) & rand()`, `GV_RandS` similar
  (`libgv/util.c`). Enemy, effect and boss code call both, 130 call sites in `enemy/`,
  `animal/`, `chara/`. Only `srand(1)` is called, when a demo stream starts
  (`game/strctrl.c` `GM_DemoStream`). The GCL `rand` command also uses `rand()`
  (`game/script.c` ~971). VERIFIED.
- MGS2: the 2003 PC exe has `get_rand` at 0x924F98, used by the mod for a random blade direction
  (VERIFIED, mgs2sos). INFERENCE: MC uses the shared MSVC CRT `rand()` stream for AI, effects and
  scripts alike, so the number of effect particles changes later AI rolls. (The co-op mod later
  went lockstep anyway and reseeds/aligns the effect stream; see "Lockstep".)

#### 3.2 Frame timing

- MGS1: `DG_FrameRate = 2` vblanks per frame (30 fps) by default, movies set 1 or 3
  (`libdg/dgd.c`, `game/movie.c`). `GV_Time` counts frames; `GV_PassageTime` is ticks since last
  frame and feeds play time. Simulation is per frame, not delta-time. VERIFIED.
- MGS2 MC: MGSHDFix's README describes fixes for effects and scripted sequences that ran at the
  wrong speed after the move from 30 to 60 FPS, and a replacement for a busy-wait frame limiter
  (VERIFIED, README). Konami lists MGS2 MC as up to 60 fps, variable (UNVERIFIED snippet).
  INFERENCE: gameplay ticks once per rendered frame at a 60 Hz target; logic is frame-count
  based, so two machines that drop frames differently drift in time, and timers must be synced
  by frame number or by events, not wall clock.

#### 3.3 Saves, continues and progress

- MGS1 (VERIFIED, `libgcl/variable.c`, `game/gamed.c`): a save is `sv_linkvarbuf` +
  `sv_var_buf` (the snapshot taken by `GCL_SaveVar` at area load), stage name, area history and
  radio memory, CRC32'd. Continue = `GM_ContinueStart` -> `GCL_RestoreVar()`, reload if the
  saved area differs, `GM_ContinueCount++`. So the whole persistent game state is ~2 KB of
  script variables plus the stage name.
- MGS2: the persistent state is still one buffer reached through a pointer. The CrowdControl
  pack and the LiveSplit script read health, play time and stage/room strings from it (VERIFIED,
  those repos). The 2003 PC exe has `GCL_Variables` and `SAVED_GCL_Variables` pointers
  (VERIFIED, mgs2sos), matching MGS1's live/saved var buffers.
- Story progress is also encoded in which stage variant loads: e.g. `w20b` Heliport vs `w20d`
  HeliportPostNinja, `w31a` Shell 2 Core vs `w31d` with Emma, `w15a` vs `w15b` after Stillman
  (VERIFIED, `MGS2_Randomizer/ItemSets.cs`; full list of ~63 Tanker/Plant codes there). Script
  flags in the var buffer handle the rest (INFERENCE from MGS1).
- Sync advice (INFERENCE): replicate stage transitions as host events (`GM_LoadRequest` +
  target area), and on join copy the host's linkvarbuf + var buffer; do not let guests run
  `GCL_SaveVar`/continue on their own.

#### 3.4 Guards, alert phases, radio

- MGS1 (VERIFIED): `GM_AlertMode` = `ALERT_OFF 0, JAMMING 1, EVASION 2, ACTIVE 3`
  (`g_define.h`); `GM_AlertModeSet` keeps the max requested this frame, `GM_AlertAct` applies it
  once per frame and switches music (`game/alert.c`). The squad brain `enemy/command.c`: mode 0
  goes to ALERT at `alert >= 255`, mode 1 decays to EVASION with a 300-frame timer, mode 2 back
  to OFF when it expires; each mode sets a different eye range (`COM_EYE_LENGTH`). The command
  struct holds 8 watchers (`ENEMY_COMMAND` `WATCHER field_0xC8[8]`, `enemy/enemy.h`);
  INFERENCE: up to 8 guards per area squad.
- MGS2: guard actor kinds in scripts: `Watcher`
  (patrol), `Defender`, `Attacker` (reinforcements with types Normal, Shield, Shield+light,
  Shotgun, HiTech), `TenguA/B`; each has route and start-node ids
  (VERIFIED, `MGS2_Randomizer/Guard.cs`, `GuardStageInfo.cs`). Per-guard values: normal/alert/
  evasion vision, hearing distance, hits to stun, sleep and stun durations
  (`GuardValues.cs`). Example counts from the randomizer: Aft Deck `w00a` 3 watchers +
  1 attacker group; the randomizer does not list guards for most Plant areas.
- MGS2 phases (UNVERIFIED, Metal Gear Wiki snippet): Normal, Noise, Alert, Evasion, Caution;
  a spotting guard radios HQ and stopping the call prevents Alert; Evasion has pursuers;
  Caution adds patrols. Radio-check timing is not documented anywhere I found.
- Sync advice (INFERENCE): alert is global per area and computed by one squad brain, so it
  must be host-owned and replicated; a guest's noise or sighting has to be sent to the host as
  an event.

---

### 4. Debug features

- **MGS2 MC developer menu (VERIFIED, MGSHDFix README).** MGSHDFix has an option to boot MGS2
  (and MGS3) into the developer level select, and a hotkey to return to it. INFERENCE: the menu is
  a GCL stage named `select`, the same design as MGS1's `select.c` stage select. The dictionaries
  also list `st_select_init`, `selectscr_init`, `vr_select_init`, `soundtest_init`.
- A Nexus mod "Dev Menu (Debug) for Metal Gear Solid: Master Collection PC" covers JP/EU/US MGS2
  (UNVERIFIED snippet; nexusmods.com fetch blocked).
- Free camera: MGSHDFix ships Bluepoint's cancelled third-person and FPS cameras; oct0xor's S.O.S.
  mod wrote a third-person camera into the 2003 PC Substance exe and a `solid_mods_loader`
  noclip camera documented; the trainer has a "walk through walls" pointer and `NoClip` cheat
  (VERIFIED, trainer source).
- PS2: TCRF's MGS2 page says the game has a hidden level select and debug material (UNVERIFIED
  snippet; tcrf.net fetch blocked). No PS2 restoration code was found.
- MGS1 for comparison: TCRF has a dedicated "Metal Gear Solid (PlayStation)/Debug Menu" page
  (UNVERIFIED, blocked); the decomp's `dev_exe` adds stage names to `select.c` (VERIFIED).

---

### 5. Useful hook points for a co-op prototype (INFERENCE, ranked)

1. The chara lookup (`GM_GetCharaID` in MGS1): spawn puppets, swap NPCs.
2. The gameplay pad writer: inject or read inputs.
3. The GM daemon and the load request: observe and drive stage loads.
4. The persistent state buffer and the GCL var buffer: progress snapshot.
5. Per-actor `Act` functions: per-guard ownership gating.
6. Actor destruction: actor death events.

Every hook point the mod uses was then found in the retail binary itself (see "Engine map").

---

### 6. Pages that blocked fetching

- `archive.org` (MGS2 Grand Game Plan design doc text): DNS blocked by session network policy.
- `tcrf.net` (MGS2 and MGS1 debug pages): DNS blocked.
- `www.nexusmods.com` (Dev Menu mod, Snake mods, randomizer comments): DNS blocked.
- GitHub REST API for `FoxdieTeam/mgs_reversing` refused (repo not enabled for `gh`); plain
  `git clone` over HTTPS worked for every public repo used.

---

searched: (2026-12-06)
- github.com/FoxdieTeam/mgs_reversing (cloned, commit 24d9af8, 2026-12-05): README, libgv/{libgv.h,actor.c,pad.c,gvd.c,util.c,strcode.c,message.c}, libgcl/{libgcl.h,basic.c,variable.c,gcl_init.c}, game/{gamed.c,script.c,chara.c,alert.c,camera.h,camera.c,select.c,strctrl.c,g_define.h,g_extern.h}, include/{linkvar.h,charalst.h}, main/main.c, chara/snake/sna_init.c, enemy/{command.c,enemy.h,action.c}, libdg/dgd.c
- github.com/Joy-Division/KCEJ-Wiki (cloned, commit 34c3a4d, 2018): Common/Code/{ReadMe.md,path_mgs2hd.txt,path_mgs2win.txt}, Common/GCL/{ReadMe.md,Examples/mgs2_document.gcl}
- github.com/oct0xor/gcx_decompiler (cloned, 2022-11-27): README, gcx_decompiler.py, dictionaries/
- github.com/Jayveer/Gcx (cloned, 2021-02-24): README
- github.com/ShizCalev/MGSHDFix (cloned, 86dc370, 2026-11-28): README, LICENSE.md
- github.com/sagefantasma/mgs2mc-randomizer (cloned, 490d7ab, 2026-08-08): README, Guard.cs, GuardStageInfo.cs, GuardValues.cs, ItemSets.cs, MGS2Randomizer.cs
- github.com/sagefantasma/MGS2-Cheat-Trainer (cloned, 05bb286, 2026-08-29): README, MGS2MemoryManager.cs, Models/MGS2ApplicationNavigator.cs, Models/Rank.cs
- github.com/oct0xor/mgs2sos (cloned, 76e3ff4, 2022-11-18): README, mgs2_oct0xor/mgs2_oct0xor.cpp
- github.com/nuggslet/MGSM2Fix (cloned): README only (MGS1/M2 emulator titles, not MGS2)
- Web searches (snippets only): MGS2 GCX reverse engineering; play as Snake in Plant mods (nexusmods, youtube, deviantart, gamefaqs, neoseeker); MGS2 randomizer; MGS2 co-op/multiplayer mods (co-optimus, steamcommunity); Tengu fight Snake AI (tvtropes); MGS2 alert/caution/evasion/radio (metalgear.fandom.com Enemy status); MGS2 frame rate (gamesradar, nintendolife); TCRF MGS2 debug; MGS2 PS2 debug codes; MGS2 Substance PC debug menu; MGS2 Ghidra symbols
- Blocked: archive.org, tcrf.net, www.nexusmods.com; gh API for FoxdieTeam/mgs_reversing

---

## Triage on a test copy (2026-12-06, Linux/Proton PC)

Game identity: Steam app 2131640, buildid 21578573, `METAL GEAR SOLID2.exe` 10,811,976 bytes,
SHA-256 `9c8575e6b2d6449636d1a04b63ef8c9e44c3aecf84cadddc27b4874c62688f2b` (same as the retail
identity MGS2-PCVR records). Everything below was read from a copy of the install with a small
standard-library Python PE reader. Nothing was unpacked, patched or launched.

### Observed (VERIFIED, own reading of the binary)

- PE32+ x64, TimeDateStamp `0x696EFC83` (2026-01-20 03:54:43 UTC), ImageBase `0x140000000`,
  SizeOfImage `0x018A5000`, entry RVA `0x0186B310`. All match MGS2-PCVR's recorded identity.
- Sections: `.text` (raw 0x720E00, entropy **8.000**), `.rdata`, `.data` (virtual 0x1012CA0,
  raw 0x1C1000), `.pdata`, `.rsrc`, `.reloc`, **`.bind`** (0x39048 bytes, entropy 7.959).
  The entry point lies in `.bind`.
- So the exe is **SteamStub-wrapped**: `.bind` present, entry inside it, `.text` entropy 8.0, the
  three signs in [reverse-engineering.md](../../playbook/reverse-engineering.md). The code in the
  file is encrypted; static analysis of the exe file shows nothing useful.
- CodeView record: PDB `...\MGS_HD_BP_Perforce\MGS2\mgs2x\source\x64\Steam_Release\METAL GEAR SOLID2.pdb`.
- Main exe imports 26 DLLs, among them `Engine.dll`, `d3d11.dll`, `dxgi.dll`, `D3DCOMPILER_43.dll`,
  `XAudio2_9.dll`, `MFPlat.DLL`, `MFReadWrite.dll`, `steam_api64.dll`. It imports **neither
  `winhttp.dll` nor `wininet.dll`**.
- `Engine.dll` is **not** wrapped (no `.bind`, `.text` entropy 6.4, TimeDateStamp `0x696EFBFA`,
  same build tree, `Engine.pdb`). It exports 2,912 C++ symbols of a generic engine layer
  (`CInputStream`, `CGameObject`, `CResourceFactory`, `NHT_COsContext_*`) and imports
  `steam_api64.dll` and **`WININET.dll`**.
- `UnityPlayer.dll` (the launcher) imports `VERSION.dll`, `WINMM.dll` and **`WINHTTP.dll`**.
- Steam Auto-Cloud covers `mgs2_savedata_win/<steamid>/launcher/launcher_sv` and `usersv`
  (`remotecache.vdf`, `"root" "1"`). The save folder sits inside the install folder.

### Derived (INFERENCE)

- The PS2-engine game logic (GV/GM/GCL) is in the wrapped exe's `.text`, not in `Engine.dll`,
  whose exports are a generic C++ engine layer. Not yet checked at runtime.
- In the game process, Ultimate ASI Loader most likely loads as `wininet.dll` (pulled in by
  `Engine.dll`); the `winhttp.dll` copy that MGSHDFix ships fits the launcher, which imports
  `WINHTTP.dll`. A runtime load of `winhttp.dll` by the game process is not ruled out. Test which
  name loads before relying on `WINEDLLOVERRIDES="winhttp=n,b"` alone.
- Mods that pattern-scan at runtime (MGSHDFix, MGS2-PCVR) read the code after the Steam stub has
  decrypted it in memory; that is why they work on a wrapped exe.

### Contradiction with the plan (stopped here, owner decision pending)

README "Next steps" 4 says to map the engine from the binary and write our own byte patterns.
The file's code is encrypted, the playbook says not to unpack a SteamStub wrapper, and no unwrapped
sibling binary holds the game logic (`Engine.dll` is unwrapped but is the engine layer). Options,
for the owner and maintainers to choose:

1. Runtime only: an ASI plugin that observes the live process (logs, hooks found by scanning live
   memory, call-stack and write-watch tracing), as the playbook allows. No offline disassembly of
   game code.
2. Same, plus reading decrypted code inside the running process (for example disassembling one
   function at a time from the live image to the plugin's log). Closer to unpacking; needs an
   explicit decision.
3. Lean on clean outside structure (MGS1 decomp, PS2 builds, KCEJ-Wiki) and runtime probes only.

### Test copy made clean

Moved out of the test copy (kept in a local backup with SHA-256 sums): Ultimate ASI Loader 9.7.2
(`winhttp.dll`, `wininet.dll`) and `plugins/` (MGSHDFix 4.0.2, MGS2 Community Bugfix Compilation
2.1.3, MGS2 Demastered Substance Edition 1.0.5). Left: mod textures in `textures/flatlist/`, mod
logs, saves. Unknown: whether asset files changed by those mods remain; Steam keeps original file
dates (2001 to 2026), so mtimes cannot tell.

searched/ran: (2026-12-06) PE header, section table, imports, exports and debug directory of
`METAL GEAR SOLID2.exe`, `Engine.dll`, `UnityPlayer.dll`, `steam_api64.dll`,
`sdkencryptedappticket64.dll`; Steam `remotecache.vdf` for app 2131640.

### Owner decision on the SteamStub contradiction (2026-12-06)

The owner chose options 1 and 2: runtime observation, plus reading decrypted code inside the
running process (live disassembly from the plugin, one function at a time, to its log). The exe
file is never unpacked or changed, and no decrypted image is written to disk. This goes further
than `playbook/reverse-engineering.md` ("observe the client only at runtime"); propose a playbook
note when this work goes back as a PR.

### Toolchain (pinned, 2026-12-06)

| Tool | Version | Source / check |
|---|---|---|
| mingw-w64 GCC | 16.2.0 (headers/crt 14.0.0), distro package | already installed |
| CMake / Ninja | 4.5.1 / 1.13.2 | already installed |
| Ultimate ASI Loader x64 | v10.1.2, `Ultimate-ASI-Loader_x64.zip` sha256 `46465e70c0ea37659c9ed65d72f51d352a9beb8a1ae1296381e1f0c99cea0084` (contains `dinput8.dll`, sha256 `f47fdc3eb851f2842a6087d484eb4d1d9e777117a9933b269fa70700b8b0d9c8`) | GitHub release, hash checked |
| safetyhook | v0.7.0, commit `19223663fb8a573253ffb2e82da87cc354bf5c16` | git clone at commit |
| Zydis / Zycore | v4.1.1 `a2278f1d254e492f6a6b39f6cb5d1f5d515659dc` / v1.5.2 `0b2432ced0884fd152b471d97ecf0258ff4d859f` (submodule) | git clone at commit |
| Ghidra | 12.2 (`ghidra_12.2_PUBLIC_20261016.zip`, sha256 `2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67`), on OpenJDK 27.0.1.1 | GitHub release, hash checked |

Build notes (VERIFIED, build ran): safetyhook v0.7.0 and Zydis build with mingw-w64 GCC 16.2 in
C++23 with no warnings. safetyhook fetches Zydis by default; pointing `FETCHCONTENT_SOURCE_DIR_ZYDIS`
at the pinned clone with `FETCHCONTENT_FULLY_DISCONNECTED ON` keeps configure offline (it then
uses Zydis v4.1.1, not the v4.1.0 safetyhook names). A probe ASI linked with `-static` imports
only `KERNEL32.dll` and the `api-ms-win-crt-*` UCRT DLLs. Python's `zipfile` drops Unix
permissions, so Ghidra's native helpers (`decompile`, `sleigh`) need `chmod +x` after extraction.

The probe (`mgs2coop_probe.asi`, not run yet) checks the in-memory exe identity, logs when `.text`
entropy drops (the wrapper's decryption), disassembles 12 instructions at `.text` start with Zydis,
and counts `kernel32!Sleep` calls through a safetyhook inline hook for 10 s. It writes no game
memory.

### First runtime probe (2026-12-06, run 1)

Setup: test copy (buildid 21578573, mods moved out), Ultimate ASI Loader v10.1.2 x64 placed as
`wininet.dll` only, `plugins/mgs2coop_probe.asi`. Launched outside Steam's UI with
`proton-cachyos-slr run "METAL GEAR SOLID2.exe"` (no launcher, no arguments), a new
project-owned prefix, `SteamAppId=SteamGameId=2131640`, `WINEDLLOVERRIDES="wininet,winhttp=n,b"`,
the Steam client running. A watchdog killed anything started from the real install (nothing was)
and stopped the game when the probe finished, 13 s after launch.

Observed (VERIFIED, from the probe log and the Proton log):
- The direct exe launch works under Proton without the Unity launcher or its arguments, outside
  the Steam Linux Runtime container. The SteamStub licence check passed (Steam client running).
- **Ultimate ASI Loader loads as `wininet.dll`** in the game process (no `winhttp.dll` present).
- The plugin's thread saw the exe at `0x140000000` with TimeDateStamp `0x696EFC83` and
  SizeOfImage `0x018A5000`, and **`.text` already decrypted** at its first check (entropy of the
  first 64 KiB 6.437, versus 8.000 in the file).
- Zydis disassembled live code at `.text` start: an MSVC-style function at RVA `0x1000`
  (`sub rsp,28h; lea rcx,[...]; call ...; ...; jmp ...`), followed by small `lea rcx; jmp [IAT]` thunks.
- A safetyhook inline hook on `kernel32!Sleep` installed, forwarded calls (the plugin's own
  `Sleep(1000)` calls took one second each) and was removed cleanly. In those 10 s it counted 10
  calls, all from the plugin itself: the game made **no** calls through `kernel32!Sleep`.
- The game created a Direct3D 11 device (feature level 11_1, DXVK) and presented frames.
- The game wrote no files into the copy during the 13 s.

Derived (INFERENCE):
- The loader DLL loads after the stub has decrypted `.text`, most likely because the stub restores
  the exe's imports (`Engine.dll`, which imports `WININET.dll`) only after decryption. Patterns
  can therefore be scanned as soon as a plugin's thread runs.
- No `Sleep` calls fits the busy-wait frame limiter MGSHDFix describes; other wait functions
  (`SleepEx`, `NtDelayExecution`, waitable timers) were not checked.

Side effects seen (for anyone repeating this):
- proton-cachyos enables its FSR4 upgrade by default and downloaded `amdxcffx64.dll` (4.1.1) into
  the new prefix from `loathingkernel.github.io`. Set `PROTON_FSR4_UPGRADE=0` to prevent it.
- Steam counted the run as play time for app 2131640 (its local "last played" and play time
  changed). Real saves, the Auto-Cloud cache, the real install's top level and the owner's prefix
  were hashed before and after: unchanged.

## Engine map from the retail binary (step 3, round 1, 2026-12-06)

Method: everything below comes from our own reading of the retail exe (buildid 21578573) on the
test copy. The unencrypted sections were parsed from the file (`.pdata`, `.rdata`, `.data`); the
code was read live, inside the running game, by a read-only bridge plugin (`mgs2coop_re.asi`,
built on this hub's `tools/bridge` server). It indexes every function listed in `.pdata` with
Zydis (23,112 functions, 329,736 code references, 116 ms) and answers read, disassemble, xref
and pattern queries over loopback. Nothing in the game is written. Names in **bold** are our
labels, chosen after the MGS1 decomp's names for the matching function; no name
or pattern was taken from MGSHDFix or any other Master Collection mod. RVAs are for this build only.

### Running the copy: use Steam's runtime container

Run 2 (direct `proton run`, outside the Steam Linux Runtime) exited by itself after 85 s. The
Proton log shows the intro movies failing ("Missing decoder: H.264") because Proton's
`libgstlibav.so` could not load `libvpx.so.9` and other libraries that the runtime container
provides. Run 3, started through `SteamLinuxRuntime_4/_v2-entry-point --verb=waitforexitandrun`
(how Steam runs this Proton), had no decoder errors and kept running until we stopped it after
232 s. INFERENCE: the exit in run 2 followed from the movie failure; not proven.

### Observed (VERIFIED, own disassembly of the live image)

Unencrypted data:
- `.pdata` has 23,112 function entries. `.rdata` holds 583 full source paths
  (`...\mgs2x\source\user\<developer>\raiden\raiden.c`, `...\enemy\enemy.c`, ...), the
  resident names `r_plt0..13`, `r_plt_s`, `r_tnk0`, `r_tnk_r`, stage path formats
  (`%s/stage/%s/manifest.txt`, `bp_assets.txt`) and PS2-era names (`cdrom0:\MGS2\%s;1`).
- The source paths are passed to render-object constructors (`0x96E00`, 434 uses, stores the
  path at `+0x280`; `0x8AD90`, 196 uses, stores it at `+0xB0`), not to the actor system.

Name hash (**GV_StrCode**), leaf at `0x0AE990`: `h = ((h >> 19) | (h << 5)) + byte`, masked to
24 bits, 0 becomes 1. Check: `strcode("raiden") = 0x461DF8`, the constant the player init uses
as a fallback at `0x533362`.

Actor system:
- **GV_NewActor** `0x0A89E0(level, flags, size, priority)`: allocates, then inserts into one
  of **12 lists** at `0x1674DA0` (0x78-byte header per level), singly linked through
  `[actor+0x00]`, sorted by the word at `+0x30`.
- Actor header: `+0x00` next, `+0x08` update callback, `+0x10` flags, `+0x18` prev,
  `+0x20` die callback, `+0x28` free callback, `+0x30` priority, `+0x32` kill mask,
  `+0x38/+0x40/+0x48` links (parent/child, INFERENCE), `+0x50` set to `0x0A8AD0`.
- **GV_SetActor** `0x0A9460(actor, update, die)`.
- **GV_ExecActorSystem** `0x0A8DE0`: for each of the 12 levels, skips the level when
  `[header+0x70]` matches the pause mask `[0x17DBC7C]` (**GV_PauseLevel**; bit 0x20 adds bit 1
  except for level 7), skips actors with `flags & 0xF0000`, else calls `[actor+0x08]`.
- **GV_DestroyActor** `0x0A8CB0` (deferred: replaces the update callback with `0x0A8800`),
  **GV_DestroyActorQuick** `0x0A8D40` (unlinks, calls die and free), **GV_DestroyActorSystem**
  `0x0A8BC0(mask)` (by the `+0x32` mask), **GV_ForEachActor** `0x0A8980(callback)`.
- `0x00C440` is **not** a per-frame function (corrected in round 3): it is the entry of the
  game's main thread, named `MGS2MAIN`, created by `0x00C5E0` through `0x05D4B0(name, entry,
  priority 0x12, stack 0x4000)`. It runs about 20 init calls once, then loops: wait on
  `0x010100`, **GV_ExecActorSystem**, `0x00F290`, `0x00F970`. The once-per-frame hook point is
  therefore **GV_ExecActorSystem** `0x0A8DE0` (its only caller is that loop).

Player actor:
- Constructor `0x5340E0`: `GV_NewActor(5, 0x2000, 0x14D0, 8)` (level 5, as `GV_ACTOR_USER` in
  MGS1; work size 0x14D0), `GV_SetActor(actor, 0x520F20, 0x52B370)` (update, die), init
  `0x52F6A0`, destroy on failure.
- Init `0x52F6A0` publishes the player in globals: `[0x17DF780] = work` (**player work**),
  `[0x17DF8D8] = work+0x518`, `[0x17DF8E0] = work+0x540`, `[0x17DF8E8] = work+0x580`; and if the
  16-bit field `+0xFA` of the block at `[0x949340]` is 0 it sets it to 1 (INFERENCE: player
  health in the persistent state block, MGS1's **linkvarbuf**). `[0x17DF780]` has 478 code
  references, `[0x949340]` 500.
- Sub-init `0x5332B0` (uses the `raiden.c` path): `[0x1552090] = work+0x290` (INFERENCE:
  **GM_PlayerBody**, MGS1 `GM_PlayerBody = body`), picks model `sna_shadow` or `rai_shadow` by
  testing bit `1<<37` of the 64-bit flags at `[0x1552098]` (**GM_PlayerStatus**; the bit means
  "player is Snake").

Chara tables (how scripts spawn actors):
- 294 tables in `.data`, records `{uint32 hash, uint32 0, uint64 constructor}`, sorted by hash,
  ended by `{0xFFFFFFFF, 0, NULL}`; 30,339 records, 787 distinct hashes (one hash with two
  constructors). Parser: `chara_tables.py` (reads the file, no game needed).
- **The player's chara hash is `0x128946` = strcode("プレイヤー", EUC-JP)** ("player"), mapped to
  `0x5340E0` in 211 tables. (MGS1's was `スネーク`.)

Script interpreter (by-product):
- **GCL block executor** `0x0A7F80`: reads bytecode tags (`0x30`, `0x60` command, `0x70`); a
  command is a 24-bit strcode looked up in command tables linked from `[0x1674998]` (node:
  `+0x00` next, `+0x08` count, `+0x10` entries of `{uint32 hash, pad, fn}`), then called.

Not yet found: the pad system and pad-demo path, the game manager daemon and stage load
requests, the **GM_GetCharaID** lookup function, the layout of the state block at `[0x949340]`.
The game has not been taken past the title screen yet.

## Input, pads and a menu bot (step 3, round 2, 2026-12-06)

Same method as round 1 (own reading of the live retail image through `mgs2coop_re.asi`), plus
memory diffs while input is held and screenshots taken from the D3D11 back buffer in a `Present`
hook (back buffer 1280x720, `DXGI_FORMAT_B8G8R8A8_UNORM`; window 2560x1440).

### Observed (VERIFIED)

Input path, one function per frame (called through a pointer, about once per presented frame:
123 calls for 123 presents over 2 s):
- **Pad update** `0x0AC160` (real entry; `0x0AC180` is a chained fragment of it per `.pdata`
  unwind info, so hook `0x0AC160`). It first calls `0x0AC760`, which pumps window messages and
  the keyboard handler `0x0AE160` (ignores Alt, Win keys and F10; mouse buttons; other keys go
  through `0x0AD980`). Keyboard state is an `int[256]` indexed by virtual-key code at `0x167D8D0`.
- Raw pad at `0x17DBB40`, PS2-style: buttons active-low from byte `+2` (none held = `FF FF FF`),
  analog bytes after (centre `0x80`). Enter cleared bits `0x98` of byte `+4`.
- `0x0AC520`/`0x0AC6D0` turn the raw pad into the **direct pad** at `0x167D7B0`; then pad 0 is
  built at `0x167D710`. **Pad array**: 4 entries of 0x28 bytes from `0x167D710`, the direct pad
  follows. Entry: `+0x00` type word, `+0x04` buttons (u32), `+0x08` press edges (`~old & new`),
  `+0x0C` release edges, `+0x10`/`+0x12` direction words (`0xFFFF` neutral), `+0x14` four analog
  bytes (`0x80` centre), `+0x24` flags.
- Pad 0 flags `+0x24` (`0x167D734`): bits `0x103` zero the input; bit `0x20` ORs in buttons from
  `0x17DBB10` (INFERENCE: the recorded-pad / pad-demo source, MGS1 `GV_DemoPadStatus`); bits
  `0x04`/`0x08` AND the buttons with masks at `0x17DBB20`/`0x17DBB24` (INFERENCE: pad masks).
- Bits seen: D-pad Down `0x4000` (PS2 order), Start `0x0800` (skips logos and movies), the
  keyboard's Enter `0x00980000` (confirms in menus). The keyboard's Down also set the direction
  word to `0x0000`/`0x0004` and an analog byte to `0xFF`.
- The player work holds a pad pointer: `work+0xD00 = 0x167D710` (set in the player init),
  as MGS1's player reads input through its own pointer. A second body can be given its own pad.

Injection: an inline hook on `0x0AC160` ORs bot buttons into pad 0 and the direct pad after the
engine's update and recomputes the edges. Verified: held bits read back from both pads, Start
skipped the attract movie, confirm opened the main menu, and a full route through the menus
(Missions > load VR data > Raiden > VR Missions > Sneaking > Level 01) reached gameplay
(state block: resident `r_vr_r`, area `vs01a`). Window-message key posting (`PostMessage`
WM_KEYDOWN) worked once, then stopped having any effect in later runs; cause unknown.

Gameplay (VR Sneaking Level 01, Raiden):
- Player position: floats at `work+0x60/+0x64/+0x68` (x, height, z; copies at `+0x620`, `+0x630`,
  `+0x830`, `+0xA90`), and ints at state block `+0xE8/+0xEC/+0xF0`, facing at `+0xF4`
  (0..4095, 1024 -> 3073 when turning left), frame counter at `+0x138`. Moved by holding the
  keyboard's Left for 0.7 s: (0, 1047, 1000) -> (-1526, 1058, 1526).
- State block (`[0x949340]` -> rva `0x17D7040`): `+0x1C` resident name (`r_title`, `r_vr_r`),
  `+0x2C` area name (`n_title` title and attract, `mselect` missions menu, `vs01a` VR sneaking
  level 1), `+0xFA` health (100), `+0xFC` 100 (INFERENCE: max health), `+0xF8` 360.
- `[0x1552098]` (player status) read `0x0000100000000000` as VR Raiden.
- Holding injected D-pad Left (`0x8000`) for 60 frames did **not** move the player: gameplay
  movement reads the direction/analog fields, which the injection does not set yet.

Pitfalls met:
- The attract movie runs inside the title area, so the area name cannot tell movie from title.
- A bot run that starts Proton with a plain `&` from a short-lived shell is killed with it (exit 9).
- Hooking a chained `.pdata` fragment instead of the real entry crashed the game at once
  (`c0000409` fail-fast): the fragment uses its parent's stack frame.

Title and attract loop (observed with injected buttons, 2026-12-06):
- Boot and the idle attract loop both run logos (Kojima Productions, KCEJ "presents"), then the
  intro movie, then the title, all inside area `n_title`. Logos are skipped by confirm
  (`0x00980000`), not by Start; movies are skipped by Start (`0x0800`); Start does nothing on the
  title; confirm on the title opens the main menu. Left idle, the title restarts the attract loop
  within a short time, so a bot must react to what is shown, not follow fixed delays.
- The title art varies between visits (blue Raiden, red Snake), so a colour check is not a
  reliable title detector. Open: a memory flag for "title shown" / "main menu open".
- `mod/tools/goto_vr.py` (fixed-delay version) failed twice from a cold start and stopped safely
  at its `mselect` checkpoint; the same route run step by step with screenshots reached
  `vs01a`.

## Screen detection, stick input and the first co-op plugin (step 3 round 3 + step 4, 2026-12-06)

### Observed (VERIFIED)

Raw pad parser `0x0AC520(out, pad, raw, len)` (own disassembly):
- Raw report at `0x17DBB40`, length at `0x167D858` (9 on this PC). Buttons:
  `((raw[4] << 16) | (raw[2] << 8) | raw[3]) ^ 0xFFFFFF`. Sticks `raw[5..8]` = right x, right y,
  left x, left y (`0x80` centre). Needs length >= 7 for sticks.
- Left stick past `0x50`/`0xB0` also sets the D-pad bits: x low = `0x8000` (Left), x high =
  `0x2000` (Right), y low = `0x1000` (Up), y high = `0x4000` (Down).
- Direction word (pad `+0x10`): with D-pad bits, from a table at `0x949568` indexed by
  `bits >> 12`; else from the left stick through `0x0AF460` (INFERENCE: atan2); both plus a
  camera offset at `0x167D894`, masked to `0xFFF` (0..4095). Pad `+0x12` = flags (4 = stick
  active, 2 = stick out of range). Pad `+0x18..`: 16 pressure bytes, one per button bit.
- Pad 0 flags seen in VR: `0x02` during the level's start sequence and `0x100` on the
  "mission failed" screen (both in the `0x103` "zero input" mask).

Stick injection: an inline hook on `0x0AC520` hands the parser a modified copy of the raw report
(buttons cleared active-low, stick bytes replaced) when it parses `0x17DBB40`, so the engine
computes buttons, direction and edges itself. Verified in VR Sneaking Level 01: 15 frames of left
stick up/left/down/right moved Raiden by (352, -526), (-675, 0), (-409, 707), (674, 345) in x/z.
**The same four moves gave the same numbers in two separate runs** started by the bot from a
cold boot (an early sign of deterministic movement; one data point). Holding the stick right
for 60 frames ran Raiden into view of a guard: "mission failed", then confirm restarts the level.

Screen actors (update callbacks seen by walking the 12 actor lists; `mod/tools/actors.py`):

| Screen | Actor (level:update RVA) |
|---|---|
| Logos | `L6:0x0DB840` |
| Intro / attract movie | `L1:0x081CB0` (with `L1:0x07DA00`/`0x07DD50`, `L3:0x5C67F0`) |
| Title | `L6:0x0E6FB0` |
| Main menu (NEW GAME, LOAD GAME, ...) | `L6:0x0E6C00` (with `L6:0x0FE200`, `L6:0x0DBD20`) |

`L1:0x081CB0` is also alive on the VR mission briefing screen, so "movie" only means movie inside
area `n_title`. The title left idle switches back to logos after about 35 s.

Bot: `mod/tools/goto_vr.py` now polls those actors every 0.3 s (logos -> confirm, movie -> Start,
title -> confirm) and then follows the fixed menu route. **Three cold-boot runs reached `vs01a`
with the player present, in 49 s, 66 s and 70 s.** Main menu item "BACK TO MAIN MENU" closes the
game (back to the Master Collection launcher); the bot never selects it.

Step-4 plugin `mod/src/coop_log.cpp` -> `mgs2coop_log.asi` (no RE bridge needed): checks the PE
timestamp and the hook site bytes, waits for SteamStub to decrypt `.text`, hooks
**GV_ExecActorSystem** `0x0A8DE0`, and on the game thread writes the area on every change and
the player position once per second. Run log excerpt (bot run, 2026-12-06):

```
area - -> init (resident )
area init -> n_title (resident r_title)
area n_title -> mselect (resident r_title)
area mselect -> vs01a (resident r_vr_r)
frame 3944 area vs01a player 0.0 1047.0 1000.0 (block 0 1047 1000) health 100
frame 4789 area vs01a player -322.1 1036.2 474.0 (block -322 1036 474) health 100
frame 4909 area vs01a player -57.1 1057.0 1526.0 (block -57 1057 1526) health 100
```

About 60 hook calls per second (frame numbers per log line), confirming one call per frame.
The player appears about 6 s after the area switches to `vs01a`.

### Derived (INFERENCE)
- The height value (`+0x64`) wobbles 1036..1066 while standing: idle animation/breathing, not
  movement. x and z are the ground plane.
- `0x85278C` is an LCG (`x * 0xF25A00D + 0x12A9F`) stepped once at `MGS2MAIN` start; it read 0
  on the title and a constant in VR, so it is not the per-frame game RNG. The real RNG is
  unknown.

### Chara lookup and the `chara` command (VERIFIED, own disassembly, VR level loaded)
- **GM_GetCharaID** `0x0767C0(hash)`: binary search (`0x0A7F00(table, hash, count)`) in the
  **stage table** `[0x17B3CD8]` (count `[0x1541038]`), then in the **main table** `0x802930`
  (count `[0x154103C]`); returns the constructor (record `+8`). Not found in either: `int3`.
  (MGS1 searched the main table first; MGS2 searches the stage table first.)
- `0x076830` sets both at stage start: counts the main table, takes the stage table from
  `0x00BB40`, stores it at `0x17B3CD8`. In VR Sneaking Level 01 it pointed at the 98-entry table
  `0x816100`; a scan of live `.data` found no other pointer to any of the 294 tables.
- GCL command table at `[0x1674998]` (first node `0x947B80`, 8 commands), matched with our own
  strcode: `mesg 0x07E9F0`, `chara 0x07E930`, `trap 0x07EAA0`, `load 0x07E730`,
  `map 0x00C780`, and three unnamed (`0x082BC9 -> 0x07E9A0`, `0x8B3DF5 -> 0x07E710`,
  `0x6BB005 -> 0x07EE40`). Second node `0x9493B0`: `if 0x0A8170`, `eval 0x0A82B0`,
  `call 0x0A8360`, `print 0x0A8320`, two unnamed.
- `chara` `0x07E930`: hash = `0x0A6BD0()` (INFERENCE: GCL_GetNextValue), ctor = GM_GetCharaID,
  then `ctor(0x0A6BD0(), [0x17B3C58])` with the script cursor `[0x17B4944]` saved and restored
  around it. `0x07E9A0` (unnamed command `0x082BC9`) is the same lookup, calls the ctor without a
  second value and stores its result at `0x17DB928`.
- Player constructor `0x5340E0(name)`: `GV_NewActor(5, 0x2000, 0x14D0, 8)`, `GV_SetActor`, then
  init `0x52F6A0(work, name)`, which writes the player globals (`0x17DF780`, `0x1552090`, ...).
  **Calling it a second time would overwrite the real player's globals**, so a second body
  cannot simply be a second player constructor call; the globals would have to be saved and
  restored around it and around its update, or the body must be another chara.

## A second Raiden driven by its own pad (step 4 part 2, VR, 2026-12-07)

Plugin `mod/src/coop.cpp` -> `mgs2coop.asi` (replaces `mgs2coop_log.asi`; same logger plus the
P2 experiment and a bridge server, `plugins/mgs2coop_endpoint.json`, methods run inside `Pump()`
at the start of each `GV_ExecActorSystem` call, i.e. on the game thread). Client `mod/tools/p2.py`.

### Observed (VERIFIED, VR Sneaking Level 01, owner's VR data in the test copy)
- **A second player actor spawned with the player constructor runs alongside player 1, moves on
  its own pad (pad slot 1) while player 1 moves on pad 0, and survives the level being torn down
  and rebuilt.** 12 rounds of simultaneous stick moves (P1 through the raw-pad hook, P2 through
  `p2.pad`): positions diverged as commanded, the state block kept P1's position the whole time,
  no crash. The HUD showed two LIFE bars after the spawn. Screenshot kept locally.
- On "mission failed" -> CONTINUE, the level's actors were destroyed: our die hook saw P2's die
  (globals swapped around it), the stage built a new P1 through the constructor, and a second
  spawn in the restarted level worked. The same 25-frame stick-left move put P2 at exactly
  (-1018.8, 1526.0) both times.
- What it took (each failure was a crash of the copy, read from Proton's SEH trace):
  1. **Options.** The init reads GCL options: `-m` model (`0x5332B0`, default "raiden"),
     `-a` motion set (default `0x461DF8` = "raiden"), `-p`, `-d`... With no `-m` it asked the
     resource cache for "raiden", which VR does not load, and crashed in `0x08A470` (null
     resource). Fix: hook the constructor `0x5340E0`, record P1's option bytes (the stage's
     `chara` command; VR Raiden: `-m 0xC13A4E -a 0x461DF8`), and run the P2 constructor with a
     GCL cursor of our own whose `[cursor-8]` points at those bytes. P1's own cursor slot
     (`0x17DB960`) is reused by later script calls, so pointing back at it gave the default model.
     Option list encoding seen: `0x55 <char> 0x06 <24-bit hash LE>`; end token `0x00`.
  2. **Player index.** The init stores a player index in `[0x17DF7E8]` (it forces 0 with the
     store at `0x52F72D`), creates a per-index helper actor `0x06BAF0(0x72EF36 + index, ...)`
     that returns null when that id exists (P1's), and fills `0x17DF6A0[index]` (8 zeroed
     slots). Fix: set `[0x17DF7E8] = 1` and NOP the 7-byte store while P2's constructor runs,
     then restore it. The engine reads `[0x17DF7E8]` in about 32 places (INFERENCE: the engine
     was written with more than one player index in mind; one data point: two LIFE bars).
  3. **Pad.** The update copies `pad[work+0x1428]` (0x28-byte entries from `0x167D710`) into a
     shared input block at `0x17DF844` and points `work+0xD00` at that block every frame, so
     overriding `+0xD00` does nothing. `work+0x1428` is the pad index (init: 0, mirrored to
     `0x16E9010`). Fix: P2 gets `work+0x1428 = 1` and its own `0x16E9010 = 1`. Pad slot 1 is
     filled each frame by calling the engine's parser `0x0AC520` and copy `0x0AC6D0` on a raw
     report of our own.
- Globals swapped around P2's init, update and die (P1's values restored after each):
  `0x17DF780` (player work), `0x17DF7E8` (player index), `0x16E9010` (pad index mirror),
  `0x17DF8D8/8E0/8E8`, `0x1552090` (body), `0x16E9AE0..0x16E9B10` (player position vec4s,
  added later, see guards below), and the first 0x200 bytes of the state block.
- Resource cache: 512 slots of 0x18 bytes at `0x167E270`, open addressing on the low 9 bits,
  key `(type - 'a') << 24 | strcode(name)` (masked to 29 bits), data pointer at `+8`;
  `0x0AE9D0` finds a slot, `0x0AEAE0` returns the data. VR level 1: 441 entries, 363 of type 'k'
  (models).
- Diff sizes, for scale: one P1 update changes 596 `.data` dwords, the P2 spawn 3,200, a P2
  update 480 to 610 (mostly what looks like matrix scratch at `0x1675440..` and `0x1676390..`).

### Guards and player 2 (VERIFIED, VR Sneaking Level 01, 2026-12-07)

Test (`mod/tools/guard_test.py`): from the level start, hold one player's stick right for 60
frames (to about (2530, 960), a spot the guard's patrol covers), then watch up to 25 s for the
"mission failed" screen (pad-0 flags `0x100`); the other player stays at the start.

| Setup | Player walked out | Result |
|---|---|---|
| P2 spawned, no swap | P2 | not detected in 25 s (3 trials; the guard bumped into P2, radar CAUTION) |
| same | P1 | caught after 2.6 s |
| view 1: P2's pointers (work, body, index...) in the globals for the whole tick | P2 | not detected |
| view 2: also P2's position in the state block (`+0xE8`) | P2 | not detected; P1 caught at once |
| view 1 + **`0x16E9AE0..0x16E9B10` swapped too** | P2 | **caught after 0.1 s** (P2 froze mid-run like P1 does when spotted) |
| same | P1 | **not detected in 25 s** |
| view 3: same, P2's values on odd frames only | P2 | caught after 0.1 s |
| same | P1 | caught after 1.8 s |

- **Guards locate "the player" through the vec4s at `0x16E9AE0`** (x, y, z, 1; 418 code refs;
  `0x16E9B00` = same x/z at foot height, 147 refs; `0x16E9AF0` = (0, 0, 1000) here, INFERENCE:
  the start point). Found by searching `.data` for P1's position: 7 copies, P2's in none. The
  player pointers and the state block position are not what sight uses.
- **Bodies collide without any swap**: the guard walked into P2 (the user saw it too).
- The camera stayed on P1 in every mode tried (pointer swap and position swap included), so the
  camera follows something else (unknown).
- Alternating which player is "the player" each frame lets one guard catch either player; a
  first workable model for co-op detection. INFERENCE, untested: a chasing or shooting guard
  may jitter between the two targets; a per-guard choice (nearest visible player) would need
  the sight code itself.
- After "mission failed" -> CONTINUE the game shows the mission briefing while the level's
  actors already exist; P2 moved during the briefing and kept its position into the level
  (P1 stays locked by pad flags during the level's opening seconds).

### Not checked yet
- Camera: what it follows (not the swapped pointers or positions).
- Sound, P2 taking damage, P2 dying on its own, items/weapons, a Plant stage.
- The unswapped globals P2's update writes (the 480 to 610 dwords) have not been sorted.

### P2 trap filter at the GCL dispatcher (VERIFIED through the w12a door test on e8b4a57, 2026-12-10)
Mod commit e8b4a57, coop.cpp hooked_gcldisp / gcl_peek_hash.
- Why it moved: the old filter sat on the chara lookup 0x767C0 (hash -> the chara's command function) and decided by return address (0x07E942 for "chara", 0x07E9B0 for chara-call with a result). MGSHDFix 5.0.4 hooks 0x767C0 in front of the mod's hook, so the return address the mod sees is MGSHDFix's. The test never matched, and every chara / chara-call ran in P2's pass.
- Seen live before the fix: P2 walking into w12a's exit trap ran its pad lock, caption and fade to black. The trap sandbox put back the load target, so the load did not run and both copies stayed black.
- Now: a mid hook at the GCL dispatch 0xA80F2 (call [rdi+8], rdi = the command's table entry {hash, fn}). It is installed only if the bytes there match. While P2's update runs with camtwin on, chara (fn 0x07E930) and chara-call (fn 0x07E9A0) are decided here.
- gcl_peek_hash reads the command's first argument at rcx, in the encodings of the value reader 0xA6DE0: a literal strcode (type 6 / 8 + 3 bytes) or an int (type 9 / 0xA / 0xD + 4 bytes). The hash is resolved with the original lookup (the hook's trampoline, a pure binary search).
- A blocked command is handled by pointing rdi at a stand-in entry owned by the mod: noop (returns 0), noop_query (writes 0 to [0x17DB928] and returns 0, which is what chara-call leaves for a chara that returned 0) or noop_miss (returns -1).
- A hash that the stage / resident tables do not hold gets noop_miss. Vanilla returns -1 and does nothing, but MGSHDFix's lookup (all stages' tables) would resolve it.
- Allowed through:
  - chara of the camera chara 0x06C4F0;
  - chara-call of the pure player-state and world-state queries (0x5160A0, 0x5164C0, 0x5166F0, 0x516630, 0x06A5A0, 0x1C7110, 0x5C4300);
  - the interpreter's built-ins (fn 0x0A8000..0x0A8400);
  - mesg (0x07E9F0) from an "any actor" trap, which the message hook filters later.
  Every other command in P2's pass is a no-op.
- Blocked commands are counted (g_p2_blocked; the chara ones are tagged 0x1000000 / 0x2000000 | hash). Each (trap, command) pair is logged once per epoch, up to 512 pairs. The first 60 blocks are also logged with the code addresses found on the stack. bridge ls.state: p2CharaChecked, p2Blocked.
- The old return-address hook on 0x767C0 is still installed. The dispatch decides first, so a blocked command never reaches the lookup. Without MGSHDFix both would allow the same charas (not tested without MGSHDFix).
- Later (ee7e192, marked "in test" in that commit):
  - The same dispatch hook applies the team relay's deny list to traps run as P1.
  - It applies the selftrap allow list to self-effect runs for P2.
  - The camera chara is blocked for a trap that stores a player callback (g_p2_cam_block).

### Area exits wait for both players (VERIFIED by the owner on e8b4a57, 2026-12-10; trap_gated changed in ee7e192, not retested)
Mod commit e8b4a57, coop.cpp "Area exits wait for both players". Config "exitgate 0|1" (default 1). It is one of the shared sim settings, and the host's value wins.
- Example, w12a's roof door: trap F2C637 runs the stage prefetch 8B3DF5 'w12b' (handler 0x7E710), then proc 14C221 (pad lock, caption, fade; -p 23ADF5 -> ED23EE -> load 'w12b').
- Recognising an exit (trap_exit): the walker searches the trap's script for the prefetch 8B3DF5 or the load 37C884.
  - If trap+0x10 & 2 is set, +0x18 is a proc id. Otherwise +0x18 is a block pointer (runner 0x0B18F0).
  - Proc calls are followed 3 deep, and blocks inside arguments are walked too.
  - The area name is taken from the command's string argument (type 7, up to 15 characters).
  - The walk is bounded at 20000 statements.
- Script layout as walked:
  - Statement header: low nibble 0..0xC is the length; 0xD / 0xE / 0xF mean 1 / 2 / 3 length bytes (0xA6A40).
  - 0x6x is a command {hash24, args-length, args}. The args-length (0xA76C0) is one byte below 0x80, else two bytes & 0x7FFF.
  - 0x7x is a proc call {id24, args}, 0x3x an expression, 0x8x a block, 0x00 the end.
- Procs: the table [0x1674950] holds {id, offset} entries (count [0x1674958]). The body is at [0x1674960] + (offset & 0xFFFFFF); the top byte is the proc's local count. If an id is not found, the lookup tries id | [0x17DB930] once (as 0xA7920 does).
- Results are cached per trap entry. The cache key includes the trap's hash and its script reference, because the next area reuses the trap table. Since ee7e192 the result is held in the shared trap_info cache, together with the team-relay class.
- Zone states: inside count u16 +0x1E, inside list of trap pointers +0x50 (0x0B1B60..0x0B1B78). P1's is at work+0x180, P2's at g_p2+0x180.
- Gate (in the trap-runner hook):
  - P1's enter event (0x670D6B) on an exit trap that P2's zone state does not hold is not run.
  - It is stored as pending (trap, arg, hash, area, tick). The host shows "WAITING FOR PLAYER 2 AT THE DOOR" and the guest shows "PLAYER 1 IS WAITING AT THE DOOR".
  - While the enter waits, P1's stay events (0x54A56B) for that trap wait too, because the scripts expect an enter first.
- exit_gate_after_p1 runs right after P1's update, in the player-update hook.
  - The pending exit runs as P1 (the original trap runner with P1's zone state, enter event and the stored arg). It runs on the first tick that P2's zone state also holds the trap.
  - It is dropped if P1 leaves the trap first; P1 enters again to retry.
- P2 entering first does nothing, because P2's pass runs no commands. exit_notice_text then shows "PLAYER 2 IS WAITING AT THE DOOR" on the host and "WAITING FOR PLAYER 1 AT THE DOOR" on the guest. If P1 enters while P2 is already inside, the exit runs at once.
- The notices are shown only in a session with lockstep active. They use the same slot as the item-menu notice (menu_notice_text) and take priority over it.
- The gate is live only with exitgate on, camtwin on, lockstep active, and P2 present and not dying (exit_gate_live). P2's zone state holds player traps only while P1's name is lent to it under camtwin.
  - With no P2 (solo, a scene, a model switch), an exit runs at once.
  - If the gate stops being live while an exit is pending (for example P2 goes away), the exit runs ("player 2 is gone").
- While the gate is live, exits are left out of the team relay: the relay does not run a P2-entered exit as P1.
- Everything the gate reads is simulation state (the same script and zone states on both copies), so both copies decide on the same tick. The pending exit and the cache are cleared at each epoch start; the pending exit is also cleared at session end.
- ee7e192: the checks now go through trap_gated(trap, area, P1's name). It returns true for an exit, or, with "relaymove wait" (and traprelay on), for a TEAM_MOVE trap on the player's name. The default is relaymove place, which gives the exit test of e8b4a57. NOT retested since the change.
- VERIFIED on e8b4a57 by the owner by hand, two copies, w12a roof door: P1 waited twice and both players went through together; 0 mismatching ticks.
- bridge ls.state: exitPending, exitWaits, exitRuns, exitP2Waiting.

### P2 spawns after P1's walk-in (VERIFIED, two copies, 2026-12-10)
Mod commit e8b4a57, coop.cpp ls_pre_tick. Config "spawnwait 0|1" (default 1). It is one of the shared sim settings, and the host's value wins.
- The problem: after a door the game walks P1 into the room. Status [0x1552098] bit 0x2000 is set by the walk-to handler (0x541E53 per the code's comment; the mod's diagnostic hook on the handler is at 0x541D30) and cleared in the player update 0x521658. P2 was built at P1's live position on the spawn tick (config spawntick, default 60), so it stood on the far side of the door.
- "P1 is free" is counted once per tick (g_p1_free_ticks) and needs all of these:
  - no scripted walk or pose ([0x1552098] bit 0x2000 clear);
  - not on the dummy pad (bit 41 of [0x1552098] clear);
  - pad 0 not locked or zeroed ([0x167D734] & 0x103 == 0);
  - no load requested ([0x1540058] == 0).
  Any tick that fails resets the count to 0.
- On the spawn tick:
  - If a scripted scene is active, the existing scene hold (g_scene_held) holds the spawn.
  - Otherwise, if spawnwait is on and P1 has been free for fewer than 20 ticks, g_entry_held is set and the status and pad flags are logged.
  - Otherwise P2 is built as before.
- While held, P2 is built on the first tick with 20 free ticks ("after P1's walk-in"). At the latest it is built 900 ticks after the spawn tick ("walk-in timeout").
- Scene handoff: if a scripted scene is active when the hold ends, g_scene_held takes over and P2 is built after the scene. The entry hold does not act while the scene hold is set.
- Everything read is simulation state and is counted once per tick, so both copies build P2 on the same tick. g_entry_held and the count are reset at each epoch start; the hold is also cleared at session end.
- VERIFIED (two copies): in w12b P2 was built after P1's walk-in at tick 89; 0 mismatching ticks.
- Later (ee7e192): the team relay reuses the count in two places.
  - A relayed TEAM_MOVE trap places P1 only when g_p1_free_ticks >= 20, status bit 0x8000 is clear and no exit is pending; otherwise P1's own entry runs it.
  - Team-ledger entries are released only when g_p1_free_ticks >= 20 and no scene is active.
- bridge ls.state: entryHeld, p1FreeTicks.

### P2 sets off story triggers: team relay (VERIFIED by bot for the w12b stairs, 2026-12-10)
Mod commits ee7e192 (relay and self-effect traps) and 61ab7ee (placement fix). In coop.cpp, see the "---- Team relay" block above hooked_traprun. Config: traprelay 0/1 (default 1) and relaymove place|wait (default place). Both use the host's value.
- Problem: P2's trap pass is sandboxed. Only camera 0x6C4F0, player queries and built-ins run, and script variables are put back afterwards. So a story trigger P2 reached alone did nothing. The older traprelay was off by default. It queued P2's enter whenever a command had been blocked, then re-ran the trap with P1's real zone state. It broke doors because it relayed doorway-wall traps and relayed enters without their leaves.
- Script layout the walker reads: a statement header (0xA6A40) has a low nibble of 0..0xC for the length itself, or 0xD/0xE/0xF for 1/2/3 length bytes. Statement types:
  - 0x6x command: {hash24, args length, args}. The args length is read by 0xA76C0: one byte if below 0x80, else two bytes & 0x7FFF.
  - 0x7x proc call: {id24, args}.
  - 0x3x expression, 0x8x block, 0x00 end.
- Values:
  - 0xC0..0xFF: small int, (b & 0x3F) - 1.
  - 1: s16. 2/3/4: one byte.
  - 6/8: a 3-byte strcode. 7: text with a length byte. 9/A/D: 4 bytes.
  - E: a proc reference. Its 2-byte index points into [0x1674978] (bit 31 cleared); the offset is from [0x1674980].
  - 0x1x/0x2x: a 4-byte variable (0x2x is followed by two index values). 0x4x: argument ref. 0x5x: option letter. 0x9x: local.
  - Expressions are postfix: 0xA0 is the end, 0xA1..0xBF are operators, 0xB6 is assignment.
- Procs: table [0x1674950] of {id, offset & 0xFFFFFF}, sorted. The top byte holds the local count. Count is at [0x1674958], bodies at [0x1674960] + offset. Like 0xA7920, the lookup retries once with id | [0x17DB930].
- Trap runner 0x0B18F0(trap, zone state, event, arg):
  - If trap+0x10 & 2 is set, +0x18 is a proc id; otherwise it is a block pointer.
  - It reads only zs+0 (position pointer), +0x10 (name) and +0x18 (zone hash, passed as arg1).
  - From the design notes: it does not re-check the trap's -d/-s/-b conditions. Only the zone check does that, so the conditions were already tested for P2.
- Zone states: inside count is u16 +0x1E and the inside list is at +0x50. P1's is at work+0x180, P2's at g_p2+0x180. P2 holds player traps because P1's name is lent to it during its zone check.
- GclWalker is one static walker for:
  - commands, with their option letters;
  - proc calls and blocks in arguments;
  - expression tokens;
  - literal strcodes or proc refs that name an existing proc (callbacks such as -p #proc).
  Some literals are not followed as procs, because chara, actor and proc names share hashes: the first two arguments of chara (ctor hash, name), the hash of chara-call, and the name of mesg. A strict walk fails closed on an unknown token, a missing proc, depth 12 (proc levels) or 20000 steps. The exit gate's test is the same walker, lenient and 3 deep.
- trap_info caches the result per trap entry and is cleared at each epoch start (also once it holds 512 entries). Its key is hash + name + flags + script reference.
- TrapScan gives each entry a class:
  - KEEP: an area exit (prefetch 8B3DF5 or load 37C884), a zone camera (-c, trap+0x10 & 1), a button condition (u16 +0x12 & 4), an unparsed walk, any deny item, or a mesg to the player with no team marker.
  - TEAM: none of those, and at least one team marker.
  - TEAM_MOVE: TEAM, plus a mesg to the player with code 0xC, 0xA or 0, or `restart` (6BB005).
- Deny items:
  - doorway walls 0x547C50 / 0x547BC0, and mesg to the names they create (collected once per script image);
  - status word 0x4C21A0 / 0x4C21B0;
  - player message hook 0x550780;
  - player-work writers 0x516600..0x5169FF, except the queries 0x516630 / 0x5166F0 / 0x516720 and the status bit pair 0x516810 / 0x5167F0;
  - mesg to the player with code 2, 4, 5, 0xE or 0x10;
  - a chara with a computed hash, a mesg to a computed name, or a player mesg with a computed code.
- Team markers:
  - forced codec 0x1C7820 -c, pad lock 0x06F3C0 -r;
  - commit 0x06B050, scene controller 0x54FAC0, skip watcher 0x5C4A60;
  - script camera 0x06B850, event mode 0x06AAB0, fade 0x2BF8D0;
  - letterbox 0x3D8190, or a mesg to its names;
  - restart;
  - a write to a shared variable. Not shared: area 8 with offset < 0x200 (the swapped per-player head of the state block) and $HV+17A.
- Team ledger g_team {trap, key, arg, open}, cleared at each epoch start:
  - P2's enter is queued only while P1 is outside and the entry is not open.
  - P1's later enter is skipped.
  - P1's leave while P2 is inside is skipped; P2's later leave is relayed.
  - A stay is relayed only while P1 is outside, so the team gets one stay per tick.
  - If P2 is removed inside a trap, its leaves are queued and run after P1's next update.
  - An entry is released when neither player is inside, P1 has been free for 20 ticks and no scene runs.
- trap_relay_run drains the queue after P2's update and again after P1's:
  - It copies the first 0x20 bytes of P2's zone state (of P1's if P2 is gone) into a zeroed buffer. It sets the inside count to 0, +0x10 to P1's name [work+0x190], and +0x18 to the zone hash saved when the event was queued. Leaves queued at P2's removal use the trap's own hash instead.
  - It then calls the original runner with g_trap_relaying set.
  - While that flag is set, the dispatcher drops deny handlers again, and the message send (0x0AF910) drops mesg to wall names and to the player with code 4, 5 or 0x10.
- Guards:
  - The whole queue is dropped while a game over runs ([0x154004C] | [0x1540048] bit 31, [0x154008C], [0x1540088]) or while P1 is dying ([0x1552098] & 0x8000).
  - P2 events are queued only with traprelay, lockstep and camtwin on, P2 alive and no game over running. They are never queued for a self-effect trap.
- TEAM_MOVE enter with relaymove place: if P1 is not free (fewer than 20 free ticks, dying, or an exit pending), the relay is dropped and P1's own entry into the trap runs it later. If P1 is more than 1500 units from P2's spot, P1 is first placed there: work+0x60 and the copies +0x620 / +0x630, as P2's spawn writes them. Since 945c513 this goes through place_player, which also sets the map bits, area and foot height (see "place_player" in the third round below).
- Zone offset: the control routine (0x735F0..0x73664) tests traps at work+0x60 + [work+0x150] when +0x150 is set and +0x158 is clear. P1's offset was seen as (0, -1.6, 0). P2's pointer can point at something else: one run put P1 at y 5955 (an offset of about 4700). An offset is now used only when every component is under 100 (61ab7ee).
- relaymove wait: P2's events for a TEAM_MOVE trap are not relayed. The exit gate treats the trap like an exit, so both players must be inside before it runs.
- Test helper: bridge ls.place {who 1|2, x, y, z, tick}, called on both copies with the same tick, does the same three writes once that tick is reached. ls.state counters: teamRelays, teamKept, teamOpen, teamSkips, teamDenied.
- VERIFIED by bot: P2 alone in the w12b stairs trap 8BC637. It was classified TEAM_MOVE and relayed, P1 was placed, and the scene played on both copies (scene hold, P2 rebuilt afterwards), with 0 mismatching ticks.
  - Before the fix, placement was refused by a wrong ride test, and then the zone offset put P1 in the air.
- NOT tested live:
  - codec traps, leave/stay pairing, the door and press-button negative cases, other stages.
- Known limits:
  - The static walk ignores branches. A marker on a dead branch can relay a trap that should not run; a deny item on a dead branch keeps a trap that should run.
  - Relayed scripts read P1's globals (status, positions, RNG), not P2's.

### Self-effect traps: the w31a electrified floor (built 2026-12-10, NOT tested)
Commit ee7e192. Config selftrap 0/1 (default 1, host's value).
- What trap 8BC657 does (w31a Shell 2 Core 1F, air purification room; the same trap is in a31a and ta31a). It is on the player's name and fires on enter:
  - It checks the latch $L8C1 bit 4.
  - It sends a forced knock-back to the player (mesg 0 6 ...). With a box equipped it sends mode 7 instead, and its callback 65E3BC (box burn) later registers 04E904.
  - It stores a callback with chara-call 0x516670 in [[0x17DF8E0]+0x1C], a per-player slot.
  - The callback 04E904 clears the latch and adds -20 to [[0x17DF780]+0x8D2] through 0x516560 -m 1 -v -20. -t 0 means no clamp, so the shock can kill. It also turns the shock camera off (-s -1) and sends mesg #212ACD 2.
- Before this change: P2 was immune to the floor, and its camera twin stayed on the shock camera.
- Variable codes. Writer 0xA6770 uses a jump table at 0xA687C on the type nibble (code >> 24) & 0xF:
  - 1 = u16, 2/3 = u8, 4 = bit (bit number in code bits 16..19), 6/9 = u32, 8 = 24-bit.
  - The area nibble (code >> 20) & 0xF selects the base (0xA6240): 8 = [0x949340], 1 = 0x1670320, else [0x949330]. Offset is code & 0xFFFF.
  - The latch's byte also holds other procs' flags (bits 5..7, from the design notes), so P2's copies are kept per variable or bit, never per byte.
- self_classify (SelfScan, 4 proc levels deep) marks a trap as self-effect only when all of these hold:
  - the trap is on the player's name, not 0x14C9 (any actor);
  - there is a life anchor: 0x516560 without -m, or with -m != 0, including inside a callback;
  - every chara is in {0x6C4F0, 0x2BB7C0, 0x5C4860, 0x6F120};
  - every chara-call is in {0x516670, 0x516560, 0x5582E0, 0x6FE20} or is a pure player query;
  - every mesg goes to the player, to a name the closure creates, or to a cosmetic follower (ctor 0x0C9820);
  - variable writes are plain (no array) writes of a known type;
  - otherwise only built-ins, no load or prefetch, and the walk is complete.
- Allow table: only 8BC657 in w31a / a31a / ta31a. Other matches are only logged as candidates. A self-effect trap is always KEEP for the team relay.
- self_run runs in P2's pass, with P2's globals already loaded:
  - It loads P2's values of the trap's write-set variables (from g_p2_vars, else the copy taken at the epoch start, else the live value).
  - It runs the trap, saves the values back to g_p2_vars, and restores the three variable areas (the state block from +0x200, 0x1670320, [0x949330]).
  - New actors become P2's helpers when adopted, and later run under self_run with P2's globals. Cameras (update 0x6B5F0) and actors being removed (0x0A8800) are skipped.
  - It remembers the callback id now in P2's slot.
- Dispatch during a self run:
  - Allowed handlers and the interpreter's built-ins run. Vibration 0x6F120 is dropped because it always drives pad 0. Everything else becomes a no-op.
  - A mesg (return address 0x07EA6D) to the lent player name is rewritten to P2's own control name, [g_p2+0xB0] read at the start of P2's update.
  - A mesg to the closure's own names passes. Any other mesg is dropped.
- Callback runner hook on 0x6A670: the routine is cmp [0x1540058],0; je; xor eax,eax; ret; jmp 0xA7920. The hooked call runs as a self run only when all of these hold:
  - P2 is updating and no self run is active;
  - the return address is 0x5353DC (the call at 0x5353D7 in 0x535220);
  - the id equals the stored callback.
  If 0x6A670 cannot be hooked, 0x535220 is hooked instead.
- Sparks hook on 0x1AE6C0 (actor AF2208, ctor 0x1AFD60):
  - The sparks area is the rectangle 4000 < x < 9375, -242000 < z < -239500, from the constants 0x736570, 0x7385E4, 0x7385F4, 0x7385F0.
  - It is tested on [0x1552088] +0/+8, plus the ride offset at +0xF0 when +0xF8 is clear.
  - With selftrap on, P2 alive, P1 outside and P2 inside, the update runs with P2's globals. The decision uses positions only. The design notes found by static reading that the actor writes no life.
- Stopgap for other traps: in P2's sandboxed pass, a trap whose script stores a player callback (0x516670) runs no camera command for P2, because the camera's off switch is in the callback P2 never runs. Offline scan: 51 such trap entries across the stages (not checked live).
- Resets: P2's values, callback and helpers are cleared at each epoch start and when P2 is removed. ls.state counters: selfRuns, selfCallbacks, selfHelperRuns, selfDropped, selfCandidates, selfCamBlocks, selfSparksP2.
- NOT tested:
  - The warp to w31a could not set a start position (the players fell).
  - The owner then deprioritised this test.
- Expected but unconfirmed:
  - The shared names (#212ACD) mean one player's `mesg 2` ends both players' effects.
  - The box-scorched flag 0x16CB568 is global.
  - The follower light and the rumble do not show for P2.
  - An interrupted knock-back leaves the latch set; vanilla P1 has the same flaw.

### Test warp and test placement (w12a -> w12b VERIFIED by bot, start position open, 2026-12-10)
Mod commits e8b4a57 (warp) and 61ab7ee (optional start position), coop.cpp "Test warp". ls.place
came in ee7e192.
- Purpose: move both copies to another area during lockstep without walking there, to set up tests.
  Host only: "/warp <area>" in the chat box (the box opens only in a session, g_session, like chat),
  or bridge ls.warp {area}. ls.warp does not check g_session. A refused chat warp shows the reason
  as a toast. ls.warp replies {ok, why, tick}.
- Checks (warp_request): host role (g_ls_role 1); lockstep active and not stopped (g_ls_off, set
  after a world mismatch). Game pause is not checked. The area must be 3..7 characters of a-z 0-9 _,
  lowercased first on both paths. The stage script file assets\gcx\{eu,us,jp}\_bp\
  scenerio_stage_<area>.gcx must exist next to the exe. Only one warp at a time ("A WARP IS ALREADY
  ON ITS WAY").
- Scheduling works like save results: the host sets a WarpReq {seq, epoch, tick = T + delay + 3,
  area} and sends it in every lockstep packet (LsPacket wp_seq / wp_epoch / wp_tick / wp_area[8] /
  wp_pos[3] / wp_has_pos). Code comment: the guest therefore has it before it can run that tick.
  The guest takes a packet's warp only when wp_seq and wp_tick are non-zero and the seq is neither
  its current one nor the last one done.
- Both copies apply it in ls_pre_tick at the first tick >= wp_tick. A request for another epoch is
  dropped with a log line; one applied after its tick logs "late".
- warp_apply copies what the stage script's load command (37C884, handler 0x7E730) does when it has
  no options. It moves the previous-area history in the state block up (+0xC4..+0xCF ->
  +0xC8..+0xD3) and sets +0xC4 and +0xD4 to the current area's hash (+0xBC). Then it calls
  0x69D10(current hash, name), which copies the name to sb+0x2C and its hash to sb+0xBC. Last, it
  sets [0x1540058] = 0x11 (1 | 0x10, the load request; 0x6A670 jumps to the proc runner 0xA7920
  only while this is zero).
- Story progress is unchanged: the area loads as it would at this point of the story.
- VERIFIED by bot: w12a -> w12b on both copies at the same tick, 0 mismatches (ee7e192).
- Optional start position (61ab7ee): chat "/warp <area> x y z" (integers; it is used only when all
  three parse), bridge ls.warp {area, pos: 1, x, y, z}. The position is sent with the warp and
  written as ints to sb+0xD8..+0xE0 (the load command's -p fields) and to sb+0xE8..+0xF0.
- The start position does not work yet: neither +0xD8.. nor +0xE8.. sets the player's start (the
  code comment still calls +0xE8.. the start position; 61ab7ee says it is not). Per 61ab7ee, a stage
  entered without a matching entry still starts the player at the old area's position.
- OPEN: how a stage picks the player's start position.
- Areas that are not neighbours put the players in mid-air and they fall (seen in w31a). Because of
  this the w31a electrified floor test could not run, and selftrap is untested (61ab7ee). Owner's
  decision: handle such cases as they come up; no general fix is planned.
- Test placement, bridge ls.place {who, x, y, z, tick} (floats; who defaults to 2, tick to 0): it
  is queued on that copy only and not sent over the network, so the bridge must call it on both
  copies with the same tick. ls_pre_tick applies it at the first tick >= tick (a later tick if the
  call comes late). Requests from another epoch are dropped.
- ls.place writes the position to the player's work +0x60 and to the copies at +0x620 / +0x630, as
  P2's spawn does. who 2 uses the mod's P2 actor; any other value uses the player work pointer (P1).
  who is not checked. Nothing is written, with no log line, if that work is null. The reply is
  {queued, epoch, tick, now}.
- Changed in 945c513: ls.place now runs place_player (map bits, area code, map id, foot height,
  link area), so a placed player no longer falls through the floor in another map. See
  "place_player" in the third round below.
- The runs above called ls.warp / ls.place from scratch test scripts (not in the mod repo).

### Guest crash right after loading the host's save (found and fixed, 2026-12-10)
- Mod commit ee7e192.
- Symptom: the guest crashed at random in the first moments after it loaded the host's save. Before the fix it crashed in 4 of 6 guest loads. The older build e8b4a57 crashed in 1 of 4, so the bug was there before the relay work.
- How it was found: the IP and registers of the stuck thread were sampled with perf_event_open, using a scratch sampler that is not part of the mod. The fault was in the sound update at 0x677B5.
- Cause: the host's LOAD GAME goes through the title script. That script stops the title music (sd_set 0x01FFFF0B, twice) before it runs the start routine 0xDB1F0. The guest calls 0xDB1F0 directly (in lobby_apply_load, and in sync_restart on both copies for a resync or rejoin), so it skipped that BGM stop.
- So the title song was still playing (BGM state [0x17833D8] = 3) when the new stage's sound package reloaded the sequence bank (0x61AB0 -> 0x1793C40) under it. The old song's channels then read bytes from the new bank.
- Now and then this reached the loop-end sequence opcode 0xE8 (handler 0x68930) while the channel's loop point [ch+0x20] was null. The jump to that null loop point faulted at 0x677B5.
- Ruled out: the self-trap hooks and sound sync. Runs with both turned off still crashed.
- Fix (bgm_stop_before_load in coop.cpp): before each direct 0xDB1F0 call, the mod runs the game's own BGM command 0x6F8D0(0x01FFFFFF). The command is queued. According to the code comment, the sequencer runs it within two frames: song -1, all channels off (0x66040), state 0.
- The fix logs the BGM state [0x17833D8] and the song [0x17833DC] it found before the stop ("sound: music stopped before the load").
- VERIFIED: with the new build, 5 of 5 guest loads ran without a crash. Each one logged that the title song was still playing when it was stopped.
- Not checked: whether other paths that reach 0xDB1F0 without the title script can hit the same race. The fix covers only the mod's two direct calls (lobby_apply_load and sync_restart).
- Separate issue, not fixed: when the codec opens, the sound fingerprint can differ for one tick. This shows only with the diagnostic config "fpsound 1" (g_fp_sound), because sound is not in the desync hash by default. Players never get a pause from it.

### Panel settings remembered, player names on the life bars, RANDOM look (VERIFIED by bot, 2026-12-11)
Mod commit f596267.
- plugins/mgs2coop_lobby.txt (written by the mod; mgs2coop_net.txt stays hand-edited): `mode`,
  `ip`, `port`, `p2look` (a label, `p1` for P1's look, or `random`), `name`. Saved when a session
  connects (temp file + MoveFileExW) and when a name is set; read once at start-up after the
  config; each value checked (inet_pton, port 1..65535, labels from the model cycle).
  - Only a guest saves its look (a host's label is the guest's, adopted from HELLO). A config
    p2model and config-mode lockstep keep the config's look. Switching MODE to JOIN after hosting
    puts the remembered look back.
  - VERIFIED: a seeded file loaded (JOIN, a LAN ip, look sna on the guest; dvr kept on the host
    after the guest joined with sna); both files written on connect; a restart came up as saved.
- Life bar names. The player's bar is a gauge embedded in the player work at +0x390, set up by
  0x576F20 from the player init 0x532FE0 (call at 0x533065 with "LIFE", RVA 0x75D214; kind
  +0x24 = 0). The label is char[16] at +0x00 (strncpy, 15 characters), printed every frame by the
  gauge draw 0x577790 ("%s\n" through 0x777A0); +0x5C is the label box width from the pure
  0x577630(name) (per-character table 0x9479E0). Gauges are a list: head [0x16E9B20], count
  [0x16E9B18], next +0x40, sorted by kind (P1's bar above P2's). A kind-0 setup also copies the
  gauge to a mirror at 0x16E9B30 (menu bar). MGSHDFix's lifebar-name option mid-hooks inside
  0x576F20 (0x576F40..0x576F4D); the mod patches no code there.
  - The mod writes the two fields from the player-update hook for the player being updated (alive
    by construction), keeps the game's label to put back, and redoes it when the game sets the bar
    up again. In a session each bar shows its own player's name; outside one the game's (or
    MGSHDFix's) label comes back. Display only: the fingerprint does not read +0x390.
  - NAME row on the panel (Enter to type, Enter / Esc / F8; keyboard only, so pad buttons mapped
    to keys cannot move rows), up to 12 characters A-Z 0-9 space . ' !. Names travel with the
    settings: p1name (host-owned: WELCOME, rejoin GO), p2name (guest-owned: HELLO, rejoin probe);
    protocol 6. Bridge: lobby.name, hud.gauges.
  - VERIFIED: the guest typed BRAVO on the panel, the host set "alpha one" by bridge; on both
    copies P1's bar read ALPHA ONE and P2's BRAVO, widths equal to 0x577630's.
- P2 LOOK: RANDOM (after the six looks): the guest picks one of the five other looks when it joins
  and sends it like a chosen look. VERIFIED: RANDOM -> PLISKIN, adopted by the host, P2 drawn as
  Pliskin on both screens, 0 mismatches.

### Sounds in a session: quick-chat effects (VERIFIED by bot, 2026-12-11)
Mod commit f596267.
- The flat effect start is 0x6FAF0(pan, volume, id): it builds ((pan & 0x3F) << 6 | min(vol, 0x3F))
  << 12 | (id & 0x7FF) and jumps to 0x5D740 (which the mod's sound sync already hooks). Ids
  0x001..0x0FF are the resident effects (every area); 0x100.. come from the area's bank (silent on
  both copies where missing). Positional starts (0x6FD90 / 0x6FB90 / 0xFCA0) depend on each copy's
  camera: not used. Candidate list with call sites: local/quickchat_sounds.md (not in the repo).
- A request rides in the sender's own lockstep input entry, bytes 2..3 (0x8000 | id; ls_apply
  copies only bytes 0..1 of that word into the pad), so both copies see it in the same tick's
  input; ls_pads starts it after the agreed sound state is in place, before the pads are applied.
- Quick-chat presets (defaults): up FOLLOW ME 0x58 codec ring, right OK 0xFA menu confirm, down
  WAIT 0x5A codec close, left HELP 0x53 "!" stinger (`chatpreset` overrides). "/sound ID" (hex) in
  the chat box; bridge snd.play / ui.toast; tools/sound_tour.py plays a list with toasts.
- The owner listened to the player and guard voices: none suit quick chat; the effects stay.
- VERIFIED: 0x53 from the host and 0x58 from the guest logged on both copies at the same tick, 0
  mismatches; P2's quick chat FOLLOW ME played 0x58 on both.

### Exits that fire on stay (built 2026-12-11; the enter gate and door brake VERIFIED by the owner, the w13a stay exits not)
- w13a's exits F2C637 / F2C638 have no enter event, only stay. P1's stay on a gated exit is not run
  while P2 is outside it; stays come every tick, so the first one after P2 is inside too runs as
  usual. The notice shows meanwhile, and a TEAM_MOVE relay does not move P1 off such a door
  (p1_at_exit). An attempt to test it by warping to w13a failed (the warp drops the players);
  the owner asked not to use the warp for tests.

### Owner play-test fixes: guards, radar, lockers, door brake (VERIFIED by the owner, Tanker w01a, 2026-12-11)
Mod commit 4c14efc. Static research and plan: scratchpad playtest/plan.md (not in the repo).
- Guards see the nearer player, all nine guard update types (0x138AF0, 0x1751A0, 0x177450,
  0x456FC0, 0x45A700, 0x45F730, 0x460740, 0x4659C0, 0x46A540; position actor+0x60). When P2 is
  nearer (or P1 is dying), the player position vec 0x16E9AE0 and the status words 0x1552098 /
  0x15520A0 are exchanged with P2's saved copies around the guard's update, so its sightings and
  status writes land on P2. The alert squad's player record is a single .data block 0x16C9530
  (every guard's W+0x490); a hook on its update 0x1338E0 keeps a P2 record the same way
  (0x13394E..0x133ABF; nav snap 0xB4660 inside swap_in), exchanged at +0x4A4/+0x4B0/+0x4C0/+0x4F0
  for guards targeting P2. All guard positions and the P2 record are in the fingerprint.
  Config guardnear / guardsquad (shared). Not yet: the "!" turn 0x19AA84 still faces P1's
  control, the alert origin cmd+0x480, the Plant director 0x4534B0. The w14a save's start has
  none of these types (the guard tool found none there).
- Radar per screen (radarscreens): the guest's radar runs with P2's globals, so it centres on and
  turns with P2, and P1's locker (radar off) no longer hides P2's radar. MGSHDFix patches 0x11C204
  (radar ALERT box); the hooks sit clear of it.
- Lockers (p2lockers). Opening: the locker's stay trap (`-b 3`, Triangle facing the door) tests the
  presses of pad [trap+0x30] = 0 (0x0B17F3), i.e. P1's pad, even in P2's zone check; P2's check now
  sees P2's pad (slot 1) in pad 0's held/press/release words. The trap's `mesg <player> 5 <locker>`
  is forwarded to P2's control name; per-player locker statics 0x16E9428 (0xC) and 0x16E9458
  (0x24) are in kPlayerGlobals; the hide check 0x54B770 runs again with P2's globals and the
  occupant (0x54A111) becomes P2's name. VERIFIED by the owner: P2 opens and uses lockers.
- Door brake (doorbrake): while an exit waits, the player at the door has its step shortened in
  collide_mid (0x521593) so it cannot pass the point where the gate caught it. VERIFIED by the
  owner: blocks, and the exit runs when both players are there.
- Feature agreement: each copy reports which of these hooks installed (simhooks, guest-owned); the
  host turns off a feature missing on either copy before WELCOME / rejoin GO.
- Effect RNG reseed (rng2reseed): the effect RNG [0x98AE08] drifted after the tick-20 hand-over
  (the guest's P2 draw and view-setup leaks step it; it is not hashed). The first alert's
  gunfire then spawned a different number of L8 effect actors (tick 4204: L8 50 vs 51, the guest
  43 steps ahead) and the copies split for good (P1 dead on one copy only). Both copies now
  reseed it at the start of every tick after 20 from the host's tick-20 value, the epoch and the
  tick. VERIFIED: an alert with guards targeting P2 ~21,700 times, 0 mismatching ticks.
  Extended later by a reseed at each level (rng2level) and then before every actor (rng2actor):
  see "Boss fight desyncs" in the third round below.
- P1's leftover drawables: each P1 life that ends (area change, CONTINUE) left one drawable in
  draw group 1 (0x17B4CE8); after a later load it was garbage, and the guest crashed calling it
  (+0x30 0, so the group draw 0x95410 called +0x20 = 0x25450000F122). P1's drawables are now
  recorded at its constructor and removed after its die, like P2's; the draw safety checks the
  field that will be called (+0x30, else +0x20) and keeps other modules' code (MGSHDFix rewrites
  the near-focus depth-of-field drawables' callbacks; dropping those only lost that effect).
  VERIFIED: w01a -> w01f removed P1's 2 leftovers, no crash.

### Nikita findings (2026-12-11)
- "P2's Nikita does not fire alone" in items_test was the test: P2 stands at its spawn spot next
  to P1 and the Nikita action's probe (0x52D9D0 / 0x529190) blocks the shot; fired fine after
  moving. Not a regression.
- A rare desync in the same test (an explosion's second smoke 0x31E4C0 / update 0x31D430 made on
  one copy only) came from heap 2 laid out differently: load-queued work ran a frame apart around
  tick 0 (the runs that needed the tick-20 effect RNG correction were exactly the runs that
  desynced, 2 of 15). Not fixed: needs both copies to start ticking at the area reset, or a
  heap-2 check with a resync.

### Hold-ups per player (built 2026-12-11, smoke-tested; NOT yet tested by hand)
Mod commit 649a7ac (guardview / guardhold, shared settings).
- Hold-up test 0x15F800: W+0x214 <= 0x9C4 && [0x1552098] & 0x800 && aeee0(W+0x218, facing of
  [[0x1552088]+0x22]) >= 0x600; W+0x214 / W+0x218 come from the vision 0x15AF90 (distance 0x158B90,
  atan2 0x158AB0 of *[W+0x1F0] - [[W+8]], target &0x16E9B00). Held = W+0x334 & 0x200 (0x19EC10);
  shakedown front test in 0x19D8F0 (weapon 0x576260 = [[0x17DF780]+0xB90] in {5,6,7}, byte
  [0x17DF7CC]).
- Cause: the guard exchange gave P2's position/status but P1's control, work, aim: P2 could not hold
  up, and a guard held by P1 saw an unarmed "P2" in front and alerted.
- guardview: a guard targeting P2 also gets P2's control 0x1552088 (+alias 0x17B3D00), body
  0x1552090, work 0x17DF780, aim 0x16E8454, shakedown byte 0x17DF7CC and 0x17DF7F0. guardhold: a
  held guard keeps its holder as target (hold_score mirrors the vision and both tests); the hold
  passes only to a better aim; a holder that stopped aiming and is not nearer loses it.

### Looks: catalogue, pickers, unlimited switching, accessories, P1 look (VERIFIED by bot, 2026-12-11)
Mod commit 6247b64. Model scan: every guard and most of the cast use the player's 21-joint
skeleton (Olga / Tengu too; "22/23 joints" earlier were object counts). Candidate list and file
checks: local/p2_look_candidates.md.
- kLooks: 37 looks (players, soldiers, characters, extras) loaded with model_load from any stage's
  manifest (cutscene stages too: Otacon d070p01, Mr. X d021p01). Sweep: every look loaded textured
  as P2, seen from P1's first person, 0 mismatches (local/p2_looks_sheet.png). Dropped: the "wetsuit"
  and "other outfit" Snakes (same sneaking suit).
- Pickers: the panel list (P2 LOOK; P1 LOOK (TEST) for the host); in game the guest's Select+R1 or
  "/LOOK": the pick rides in the guest's lockstep input entry (bytes 8..9) and applies on both
  copies on the same tick.
- Memory: each look's kms/cv2/tri/HD files sat in heap 2 until the area changed ("heap 2 too full"
  after ~25 switches). Now the previous look is unloaded at P2's rebuild: resource cache entries
  deleted in place (Knuth R on the 512-slot linear-probe table 0x167E270, find 0xAE9D0, insert
  0xAEB40; tombstones had filled it after ~40 switches), tri record removed with 0x83190 (as the
  game's own 0xA44F0), HD entries released (0x18760 / 0x18840), blocks freed (0xAB160, drained by
  0xAB020 in the pad actor on both copies). A file-based budget (lookbudget) and a cache-room check
  (cachereserve) replace the per-copy free-heap reads. VERIFIED: 84 switches in one area, no
  refusal, cache back to its start, 0 mismatches.
- Accessories: naked Raiden gets Raiden's script hair / the Tanker wig (LF_RHAIR / LF_WIG), the
  civilian uses its haired variant cit_malec_def B7A732, Emma's glasses (a16a AB31CA) are built with
  the game's attach actor 0x276850 on joint 12 as a P2 twin. VERIFIED by screenshot.
- P1 look (experimental): the host's pick rewrites P1's -m at its constructor (the probe showed
  identical loader state on both copies at every P1 constructor). The Plant scripts also build a
  close-up body for P1 (ctor 0x547370, update 0x547010: Raiden's rai_def_sh_mt shown when camera 0 is
  near, hiding the owner's body); it is not built for P1 while P1 wears a look (hook at 0x547370,
  no MGSHDFix overlap). VERIFIED: P1 as MGS1 Snake on both copies, again after CONTINUE, 0
  mismatches. Bars show the look's character when a player set no name.
- Desync status line on both screens ("OUT OF SYNC SINCE TICK N" / "BACK IN SYNC"); the state
  block's first 0x200 bytes are logged at a desync; the guest's P2-view setup no longer leaves
  camera bytes (block +0x4A4..+0x4C0, written by 0x75D62..0x75DF0 for slot 0) in the state block.

### Open
- Which body to use for player 2: settled for now on a second player actor (above); a guard
  puppet is still an option for other modes.
- Alert side, still P1 only (2026-12-12): the guards' "!" turn 0x19AA84 faces P1's control, the
  alert origin cmd+0x480 and the Plant alert director 0x4534B0 read P1 (see "Owner play-test
  fixes" above).
- Stage load requests (GM daemon).
- Why window-message key posting stopped working.

## Two copies linked over UDP (step 5 start, 2026-12-07)

### Setup
- Second test copy and prefix made as btrfs reflinks (instant, no extra space at copy time);
  `launch_copy.sh` takes `INSTANCE=2` (own game folder, prefix, lock, stop file, run folder).
  **Two copies of the game run at the same time** under Proton on one PC (each about 60 fps).
- Both test prefixes use a Wine virtual desktop (1280x720; `HKCU\Software\Wine\Explorer`
  `Desktop=Default`, `Explorer\Desktops Default=1280x720`, set in the test prefixes only).
  Without it the copy without focus paused itself (VR PAUSE menu) again right after CONTINUE.
- An unfocused copy gets no input: the pad update `0x0AC160` returns early unless the gate
  `0x0481E0` (`[[0x13D5280]+0x94C]`, window active) is set, and the input layer reports raw pad
  length `[0x167D858] = 0` (9 when focused). For same-PC tests (`bginput 1`): the gate is
  patched to return 1, the flag is kept set each frame, and the bot's raw injection supplies a
  full 9-byte report when the length is 0. INFERENCE: on two PCs none of this is needed.

### Protocol (mod/src/coop.cpp, config plugins/mgs2coop_net.txt)
- One 80-byte UDP packet per frame each way, after the actor tick: magic, sequence, frame,
  area name, has-player, P1 float position, and the local **pad-0 entry** (0x28 bytes, i.e.
  buttons, the camera-relative direction word, sticks, pressure).
- Receiver: copies that entry into pad slot 1 before the tick (edges recomputed locally;
  neutral when the remote is stale >500 ms, absent or in another area), so P2 runs the remote
  player's exact input. Optional snap: move P2 to the sent position if x/z error > `snap`.
- Auto-spawn: P2 is spawned (as in the previous section) once the remote reports a player in
  the same area, local P1 has existed for 180 frames and local input is unlocked.

### Result (VERIFIED, `mod/tools/net_sync_test.py`, VR Sneaking Level 01, loopback)
- Both copies driven by their own bot from a cold boot to the level (49 s each), P2 auto-spawned
  on both sides, then each copy's P1 walked a different stick pattern (copy B half-length
  steps).
- With snap armed at 300 units: 12 steps, x/z error 0.0 at every step, 0 snaps.
- **With snap disabled: 24 steps, x/z error 0.0 at every step in both directions, and 0.0 at
  10 samples 0.1 s apart while a player was running.** Input alone kept P2 identical to the
  remote P1. Packets: about 60/s each way, 0 bad.
- Test pitfalls met: the VR level's 2-minute limit ends a run ("mission failed", TIME 00:00:00);
  a pattern that walks into the guard's view ends it too; once one copy is on the fail screen
  its player stops and the other copy's P2 drifts; restart both missions together.
- Not tested: real network latency or loss, two PCs, guards (each copy runs its own), the camera,
  damage/death, items, cutscenes, area changes, the Plant.

### Mission briefing pitfall
The VR mission briefing is an overlay over the already-built level (area `vs01a`, player
present), with pad-0 flags `0x02` until the player confirms. `goto_vr.py` now presses confirm
until the flags clear instead of trusting the area name.

### Plant (VERIFIED, 2026-12-07)
- Owner made a Plant-start save (Hard, Strut A Roof); copied read-only into both test copies.
  Route (`mod/tools/goto_plant.py`): main menu -> LOAD GAME (cursor starts on the newest save)
  -> confirm -> "Load?" (No preselected) -> Left -> confirm. Resident `r_plt0`, area `w12a`,
  player spawns at (3500, ~6060, -9000) about 2 s after the area appears. Both copies reached
  it from a cold boot (copy 2 in 20 s from the main menu).
- The Plant's player `chara` options carry the same model as VR (`-m 0xC13A4E`, `-a 0x461DF8`),
  so the P2 spawn needed no change; both copies auto-spawned the other's Raiden.
- `net_sync_test.py` on Strut A roof with snap disabled: **24 steps, x/z error 0.0 both ways,
  0.0 at 10 mid-run samples**, 0 snaps.
- Window placement for same-PC tests: the Wine desktops grow to full screen when the game sets
  its display mode; `local/scripts/place_windows.sh` (KWin script over D-Bus, loaded a few times
  during launch and unloaded) resizes them to half the work area, left and right. Owner
  confirmed both games visible side by side.

## Determinism test (2026-12-07)

Question: given the same input, do two copies run the whole world identically (which would allow
lockstep co-op, syncing only inputs), or do enemies etc. need their own netcode?

Method: `mgs2coop.asi` option `trace N` writes, for N ticks after each area change, one line per
tick: tick number, the state block clock (+0x138), pad-0 flags, and for every live actor
"level:update RVA:hash" (FNV-1a over the offsets and bits of the plausible float values in the
actor's first 0x600 bytes). `mod/tools/trace_compare.py` / `trace_actors.py` align two copies'
traces and report per-actor matches. Both copies idle (no input), no P2.

### Observed (VERIFIED)
1. **Plant, Strut A roof (no guards; seagulls etc.), plain engine:** aligned on the player's first
   tick, **170 of 172 actors matched on all 1,658 ticks (about 28 s)**. The two others
   (`L3:0x547300`, `L6:0x3535C0`) differed from the first tick only in a counter (4685 vs 4149) and
   a value derived from it; INFERENCE: time since boot.
2. **The engine's time is not tick-based.** Time daemon `L0:0x084C30` sets the per-tick delta
   `[0x15520FC] = [0x15520F8] - previous` (at least 1 when negative); the only reader adds it to the
   state block clock (`0x06A141`: `block+0x138 += delta`, skipped while paused). `[0x15520F8]` is a
   display-refresh counter advanced in `0x00F290` (`0x00F4C8: add [0x15520F8], edi`, edi = refreshes
   elapsed, 0 when paused) right after each actor tick, and read in about 72 places. Per tick the
   clock moved by 0, 1 or 2 (copy 2 had 79 double steps in 40 s of VR, copy 1 none).
3. **VR Sneaking Level 01 (one patrolling guard), plain engine:** the copies diverged once the
   missions started (briefing dismissed at different ticks, and clock steps differ).
4. **VR with `fixedtime 1` + `autostart 240`:** `fixedtime` sets `[0x15520F8]` to
   1,000,000 + ticks since the player actor appeared, i.e. exactly one refresh per tick from a
   common start; `autostart` presses confirm on the briefing (through `mgs2coop_re.asi`'s raw-pad
   injection, exported as `mgs2coop_raw_inject`) exactly 240 ticks after the player appears, so
   both copies unlocked input on the same tick (382 after the player appeared, in both).
   **127 of 129 actors matched on all 1,672 ticks (about 28 s), including all four guard actors
   (`L6:0x1338E0`, `0x138AF0`, `0x18C2F0`, `L8:0x4D7210`).** The two others are the time daemon
   `L0:0x084C30` and `L11:0x084C90`, which hold real-clock values (`0x0AAA90` reads the
   performance counter); nothing else picked up a difference from them.
   (With the clock restarted at the area change instead of at the player's arrival, almost
   everything differed: loading took 727 vs 728 ticks, so the clocks were one tick apart.)
- Pitfalls: writing confirm straight into pad 0 / the direct pad does not dismiss the VR
  briefing; the raw-report path does.

### Derived (INFERENCE)
- With time forced to one step per tick and a common start tick, the simulation looks
  deterministic: same input, same world, including enemy AI. That makes **lockstep** (exchange
  inputs, advance tick t on both machines only when both inputs for t are known) a realistic
  design, instead of per-enemy netcode.

### Not tested
- Player input during the trace (both players idle), guard alerts, combat, damage, items,
  cutscenes, area transitions, longer runs, other stages. The fingerprint covers only float-like
  values in each actor's first 0x600 bytes, not integers, globals or deeper memory, so a match
  does not prove that every byte agrees.

## Lockstep (step 5, 2026-12-07)

`mgs2coop.asi` config `lockstep host|guest`, `delay N` (default 3), `spawntick N` (default 60).
(Since 5c6dc55 `delay` is the guest's input delay only; the host's is `hostdelay`, default 0, and
the guest's adapts during play unless the config sets `delay N`. See "Input lag" in the third round
below.)

### Design
- Both copies simulate the same world: the host's player is P1 (pad 0) and the guest's player P2
  (pad 1) in both. Tick T counts from the moment a player actor appears ("epoch": stage start or
  restart); the clock is pinned to it (`fixedtime`, forced on), the time daemon's previous value is
  set so the first delta is 1, and the guest adopts the host's state-block clock before tick 0.
- **The pads are read inside the tick**: the pad update `0x0AC160` is called only by the level-0
  actor `L0:0x0AAA20` (which also does `inc [0x17DBC78]`, then `0x0AB020`, then `0x0AF710`, a
  render-buffer swap). Lockstep hooks `0x0AB020` (right after the pad update): it captures the
  local **direct pad** `0x167D7B0` (pad 0 is already filtered by the game's pad flags, e.g. zeroed
  while the VR briefing is up, and the briefing reads the direct pad), schedules it for T + delay,
  sends the last 8 scheduled inputs, waits for the peer's input for T, then writes the direct pad
  and pad 0 (host input; pad 0 re-filtered with the game's rules for its flags `0x103`/`0x20`/
  `0x04`/`0x08`) and pad 1 (guest input), with edges against what lockstep wrote last tick.
- P2 is spawned at the same tick in both copies. Writing pads before the tick has no effect (the
  pad actor overwrites them); that is also why an earlier "press confirm" from the frame hook did
  not dismiss the briefing.
- Desync check: after each tick both copies hash which actors exist per level, both RNG seeds
  (`0x85278C`, `0x16CB9C4`), the state block's first 0x200 bytes, both players' positions and the
  guard's (`L6:0x138AF0` +0x60), exchange the hash and log the first mismatching tick. Raw actor
  memory is not used: actors also hold rendered text and glyph buffers ("e pa", "y la", ...)
  that legitimately differ between copies, and a fixed 0x600-byte window read past small actors
  into neighbouring heap blocks (each heap block's size is the dword before it).

### Observed (VERIFIED, two copies on one PC, loopback)
- VR: both copies in step (ticks within 1-2), the host waited about 30 s for the guest to load,
  then no stalls; the VR mission started on both from the host's input. After 12 rounds of
  independent bot input on each copy (host moves P1, guest moves P2), **P1 and P2 had identical
  x/z in both copies** (old fingerprint; the desync flags it raised were the false positives above).
- Plant, Strut A roof, new fingerprint: **16 rounds of independent movement, identical P1 and P2
  positions in both copies, no desync in 1,390 ticks**; later about 7,000 ticks with no desync,
  including P1 hanging from the railing (Triangle, pad bit `0x0010`, climbs back up).
- `0x85278C` is the game's main RNG after all (`x * 0xF25A00D + 0x12A9F`, 44 code sites store it;
  a second seed at `0x16CB9C4`). It did not change while idle, which is why it looked unused.
- Player status flags `0x1552098` (500 refs) and `0x15520A0` (141 refs) are now swapped for P2 too.
  Without that, P1 looped the "try the handle" animation at the locked door near the start.

- **Area transition under lockstep (VERIFIED, P2 disabled for this run):** route from the Strut A
  roof start: up the lane, along the top walkway to the cage in the top-left corner, crouch (Cross,
  pad bit `0x0040`), crawl forward under the cage's back fence, a forced codec call (Colonel; input
  locked with pad flags `0x02`, advanced with 12 confirms from the host, both copies in step),
  then down-left through the doorway: area `w12a` -> `w12b` at the same moment in both copies, a
  new player actor, epoch 2 started on both, the guest took the host's clock (24937), and the
  desync check passed **13,349 ticks across the codec call and the transition** with no mismatch.
  Both copies then showed the same frame.

### The P2 door-loop bug (fixed, 2026-12-07)
- Symptom: with P2 present, P1 looped a door-reaching animation at doors with no input, and ran
  over a railing he stops at without P2 (then hung from it). Owner confirmed the loop is not normal.
- Method: the game is deterministic, so the same bot inputs from the save's start give the same
  path to the decimal. Without P2, the second "up" stops at the railing at z -15526; with P2 it went
  over. That made each candidate fix checkable in one run.
- Tools: `diag.shared` (mgs2coop bridge; `p2.py shared N`) logs every .data dword that both P1's and
  P2's update write over N ticks and that is not swapped yet; and a scan of .data for pointers into
  P1's and P2's work.
- Per-tick shared state found and swapped (did not fix it on its own): position copies
  (`0x15401A0`, `0x1551970`, `0x1693FA0`, `0x16E9A10`), transform matrices (`0x1552210`), collision
  / nearest-object query results (`0x1693AA0`, `0x16940C0`, `0x16954C0` ending in FLT_MAX),
  "current player" globals `0x17DF788`, `0x17DF790`, `0x17DF7C0`, `0x17DF7F0`, `0x17B4950`, a matrix
  stack `0x1675380` and per-character bone matrices `0x1676380..` (0x900 bytes).
- **The cause:** globals that P2's constructor set once at spawn and that pointed into P2's work
  afterwards: `[0x1552088]` and `[0x17B3D00]` -> work+0x60 (the control/position struct; MGS1 calls
  the equivalent GM_PlayerControl), `[0x1551960]` -> +0x350, `[0x17DF660]` -> +0x7D0 (P1's side
  also has `[0x16E9B20]` -> +0x390). Doors, ledges and traps used P2's control from the spawn on.
  With these in the swap list (restored after the spawn, swapped around P2's update and die), P1
  stopped at the railing exactly as without P2 and walked the same route to the decimal, no loop.
- VERIFIED after the fix (single copy, P2 spawned): route through the doorway, `w12a` -> `w12b`,
  P2 destroyed cleanly with the stage.
- **VERIFIED in lockstep with P2 (two copies):** `mod/tools/plant_door_route.py` drove the host's P1
  through the whole route (positions as in the earlier runs); both copies changed to `w12b` within
  20 ms, P2 died with the old area in both, epoch 2 started, P2 respawned at tick 60 in both, both
  copies showed P1 (-8000, -7750) and P2 (-8000, -9750), and the desync check passed 4,400 ticks.

### Open
- The rest of the per-player globals: only what doors, ledges and idle updates touch was checked.
  Other actions (weapons, items, damage, cutscenes) may use more "current player" globals; the
  diagnostic and the pointer scan are the tools to find them.
- The guest's camera follows P1 (both copies run the same world); the camera does not affect the
  simulation, so it can be redirected per copy later.
- Two PCs and real latency; input delay 3 ticks (50 ms) only tested on loopback.

## Per-player camera (in progress, 2026-12-07)

Goal: in lockstep both copies run the same world (host = P1, guest = P2), and the game camera
follows P1; the guest's view should follow P2 without changing the simulation.

### Observed (VERIFIED)
- Actors are called through `[actor+8]`, so one actor's update can be wrapped by swapping that
  pointer (`cam.wrap`, mgs2coop bridge): the wrapper loads P2's saved player globals (pointers and
  positions, later also state block `+0xE8..+0x100`), calls the original, then restores this
  copy's values and discards what the actor wrote to them. The desync fingerprint reports a
  wrapped actor's original update.
- Wrapping every actor level in turn (single copy, P2 standing elsewhere): only **level 7** moves
  the view to P2; within it, only the `0x06B5F0` objects (13 in Strut A roof), and only one of
  them at a time: the active camera.
- Camera objects: level-7 actors with update `0x06B5F0` (created by `0x06BAF0`; the player init
  creates one per player index with id `0x72EF36 + index`); a table of them at `0x1540CE0`
  (count `[0x1540CD8]`, entries point 0x40 into each object; `+0x9C` id, `+0xA0` flags,
  `0x075480` activates by id). The current camera: `[0xAA9F78]` points `+0x130` into the active
  object (set by `0x014090(obj+0x40)`, which also sets `[0xAA9F70]`).
- **Within one camera zone it works and stays in sync:** with the active camera object wrapped
  on the guest, the guest's view followed P2 while the host's followed P1 (screenshot), lockstep
  PASS, no desync in 1,126 ticks; with all table cameras wrapped, no desync in 1,361 ticks.
- **Zone switches still follow P1** (the owner noticed that the camera pointed at P2 while P1 still
  moved it). Example: the active object was a rail camera with target (-540, 6000, -6253):
  z followed P2, but x is fixed and z clamped (-12500..-2000), so P2 drifted out of the shot,
  because P1 stood in that camera's zone.
- Switches during play come from one call site, `0x075C7E` in `0x075BD8` (logged with a hook on
  `0x014090`; switches at area start come from `0x075C7E` and `0x085753`). `0x075BD8` has no
  direct callers (INFERENCE: called through a pointer).
- The camera director `L7:0x074F60` calls `0x014090` and also sets/clears bit 0x40 of the
  game-status word `[0x1540048]` (now in the desync fingerprint). Running it twice on the guest
  (P1 for the game, P2 for the view, separate memory copies, P2 run's globals restored)
  **desynced at tick 1779**: the set of live actors differed for one tick (a short-lived actor
  created on the host only), and the guest's view still did not follow P2 reliably. INFERENCE:
  the camera objects' own state (computed with P2 on the guest) feeds the director's choice and
  its side effects (status bit, transient actors) on the guest. That experiment is off by default
  now (`camfollow 2`); `camfollow 1` wraps only the camera objects (never desynced).

### Open
- A faithful per-player camera needs the camera subsystem run twice on the guest with separate
  state (camera objects and director: P1 run for the game, P2 run for the view), and the view
  run must not create actors or touch game state. Not done.
- Fallback: a chase camera computed by the mod for the guest.
- Camera object layout (corrected): objects are 0x180-byte blocks; the table and 0x014090 use
  `obj+0x40` ("cam"): eye at `cam+0x00`, target at `cam+0x10`, rail limits further on (e.g.
  z -12500..-2000), and `[0xAA9F78] = cam+0xF0`. Only the active camera's eye/target are filled;
  the others, including the per-player-index cameras the player init creates (for P1 and P2),
  read (0, 0, 0). So "show P2's own camera" (owner option 1) has nothing to show unless the game
  activates it, and activation is part of the zone switching.
- Tried and failed (all lockstep-safe, no desync): making the current camera P2's camera through
  0x014090 after the tick or right after the director inside the tick (view unchanged: the frame
  does not take its view from [0xAA9F78] alone); shifting the active camera's eye/target by
  (P2 - P1) after the tick (owner's idea: the view moves toward P2, but not exactly; the owner
  rejected it); a dual camera pass after the tick (its results never reach the frame) and before
  level 8 (the wrapped level-8 actor did not run that tick). Frame rate stayed at 60 on both copies
  with a full 16 MB .data snapshot per frame on the guest.
- Working so far: `camfollow 1` (wrap the camera objects so they compute with P2): correct
  within a zone, no desync; zone switches follow P1.

### The engine has per-player camera slots (VERIFIED, 2026-12-07)
- Camera switches during play: stack `0x014090` <- `0x075C7E` (in `0x075BD8`) <- `0x075108`
  (in the camera director `L7:0x074F60`) <- GV_ExecActorSystem.
- **The director loops over two player slots** (esi = 0..1): per slot a state block inside the
  director (actor+0x40, stride 0xBD0; `+0xBB0` chosen camera, `+0xBC4` flags, `+0x990`/`+0xAA0`
  passed on), a 0x530-byte block at `0x15522A0 + slot*0x530` (camera vectors for slot 0;
  `+0x304` = slot enable, i.e. `[0x15525A4]` = 1 for slot 0, `[0x1552AD4]` = 0 for slot 1), and a
  word at `0x17B4960 + slot*4`. A slot is skipped when its enable word is 0 or its flags have 0x10.
  Only slot 0 touches the game-status bit (`[0x1540048]` 0x40). The chosen camera is made
  current through `0x0759C0` -> `0x075BD8` -> `0x014090`.
- The chooser `0x075170(slot)` walks a list of candidate cameras from `[slot+0x30]` (next at the
  camera's `+0x30`) and takes the first with `[cam+0x2C]` != 0.
- **Enabling slot 1 by hand (`[0x1552AD4]` = 1, single copy, P2 spawned) makes the renderer draw a
  second viewport**: a picture-in-picture rectangle in the lower right of the screen (blank,
  since slot 1's candidate list is empty). INFERENCE: a built-in second-view feature.
- Plan: get the zone cameras requested for slot 1 by P2's position, then on the guest show slot 1's
  view as the main screen (render-only), with slot 1 enabled identically on both copies.

### P2's own zone cameras: slot-1 twins (`camtwin 1`, 2026-12-07)
How zone cameras are switched (VERIFIED by hooks and logs, single copy):
- The stage script switches zone cameras every frame from the zone ("trap") checks inside each
  player's control routine: player update `0x520F20` -> control `0x0730D0` -> zone check
  `0x0B2C10` -> `0x0B2280` -> event dispatch `0x0B19B0` -> trap script `0x0B18F0` -> GCL ->
  command `chara` (`0x07E930`, looks up the chara's function with `0x0767C0(hash)`) -> camera
  chara `0x06C4F0(id)` -> lookup by id `0x075520` (first match in the table `0x1540CE0`, no slot)
  -> `0x06C7C0(cam, ...)`, which sets `[cam+0x2C]` (requested) and parses options (e.g. `b`: eye
  box, two int vectors read with `0x0A6B60`; on the roof they are stage variables recomputed by an
  `if` block from the player's position, so the eye slides as the player walks).
- `0x075560(id, slot)` finds a camera by id **and slot**; registration `0x080D70(cam, id, slot,
  layer, prio)`; camera objects (update `0x06B5F0`, die `0x06B840`, 0x150 bytes from
  `GV_NewActor(7, flags, 0x150, prio)` = `0x0A89E0`) read their target from the per-slot table
  `0x15401A0 + slot*16`, which the player writes into slot 0's entry.
- **Zone traps only fire for the player's trap name**: the zone state (control +0x120) has the
  owner's name at +0x10 (P1 `9B1527`, P2 `4E6010`); trap entries match it, so P2's zone checks
  never ran the camera commands.
- The director's slot flags: `+0xBC4` bit 0x10 = skip the slot, bit 0x01 = pick a camera again.
  The picture-in-picture box is drawn from the enable word `[0x1552AD4]`, not by `0x0759C0`.

What `camtwin 1` does (both copies):
- For every slot-0 zone camera (layers other than 2/4, the players' own) it makes a copy
  registered for slot 1 (memory copied, interpolation buffer +0xD0 cleared, request off).
- P2's update runs with P1's trap name lent to P2 (work+0x190), and the camera-id lookup answers
  with the slot-1 twin while P2's update runs. A script filter (mid hook on the GCL dispatcher
  `0x0A80F2` plus the chara lookup) lets only the interpreter's built-ins (`if`, ...) and the camera
  chara run in P2's pass; every other command is skipped (seen: `3822C7`, a message command).
- After P2's update, P2's camera target is copied into slot 1's entry `0x15401B0`.
- The director hook turns slot 1 on only while the director runs (no picture-in-picture box).

Observed (VERIFIED):
- Single copy: P2's zone checks switch the twins (slot 1 chose E1E292, later 609A71 when P2 was
  elsewhere) while slot 0 stayed on P1's camera; the twin's eye box follows P2 the way the
  source's followed P1 on the door route. With `camview 1` the main screen showed P2 framed by its
  own zone camera (screenshots in local/shots).
- First try read the eye box as (-3501, -3501, -3501): blocking `if` (built-in `000D86`,
  `0x0A8170`) skipped the block that sets the eye variables. Allowing the built-ins fixed it.
- **Lockstep, two copies, `camtwin 1` on both, `camview 0`**: guest walked P2 away, host drove the
  whole door route to w12b: **no desync** in epoch 1 or 2, P2 respawned at tick 60 in both.
- **Lockstep with `camview 1` on the guest** (slot 1's director block passed to slot 0's view setup
  `0x0759C0`): the main screen shows P2's camera, but the desync check flags one actor each
  time, twice per run in two runs: at the area change (level 1: host `0x0A8800` = the engine's
  destroy step, guest still `0x081DD0`) and early in w12b (level 9: host `0x0A8800`, guest
  `0x39B820`, an actor that reads `0x16E9AE0` and view routines). RNG, state block and both
  players matched. INFERENCE: display actors whose lifetime depends on the view.

### Showing P2's view on the guest: render-only (`camview 1`, 2026-12-07)
- Feeding slot 1 into the main screen's setup inside the tick (first try) changed what actors see:
  e.g. the rain drop `L9:0x39B820` reads the view and the RNG. So the view is now changed only
  around the draw: the frame is drawn by the level-11 static actor `0x084C90` -> `0x085400`
  (created by the view system setup `0x084D50` at start-up; it reads the main view block
  `0x15522A0`), the last thing in the tick. The guest wraps `0x085400`: it sets the main view up
  again from slot 1's director block with the game's own `0x0759C0`, lets it draw, then puts back
  what that setup wrote (learned by diffing all of .data around it: `0x15521C0`+0x40,
  `0x1552280`+0x340, `0x17D75C0`+0x80) plus both director slot blocks and the twin camera object.
- VERIFIED: the guest showed P2's zone camera (screenshot in local/shots/lsview_guest.png) while
  the host showed P1's, in lockstep.

### Real-time sound state broke lockstep (found and fixed, 2026-12-07)
- With the render-only view the desync check still flagged one actor at the area change
  (`L1:0x081DD0`: host already destroying, guest not) and one rain drop early in w12b. Neither
  was view-dependent: `0x081DD0` destroys itself when a sound channel reports done
  (`0x6464B0(ch)` reads `0x16EB030 + ch*0x74 + 0x24`; or the status word `[0x153F624]` handed out
  through `0x05D790`), and the sound engine updates both in real time (the status block also
  holds a performance-counter time stamp). Copies that pace frames differently (here: different
  scenes drawn) see a sound end on different ticks. Two real PCs would hit this too.
- VERIFIED with the sound state added to the fingerprint (`fpsound 1`): it differed between the
  copies mid-route (epoch 1 tick 2039) with nothing else different yet.
- Fix (`soundsync`, default on in lockstep): at the start of each tick the host samples the status
  block (0x40 bytes) and channel states 0..7, uses that sample itself and sends it in its packet;
  the guest waits for the host's sample of the same tick. During the tick `0x05D790` returns a
  shadow block holding the sample and `0x6464B0` the sampled channel state; the game's own writes
  to the shadow go to the real block after the tick (except the status word), and the bits
  `0x05D740` sets when a sound starts are mirrored into the shadow at once. Writers found: the
  stream code writes `+0x10 + ch*4` through the pointer (`0x082531`).
- **VERIFIED (two copies, lockstep, `camtwin 1` both, `camview 1` guest, sound sync, sound in the
  fingerprint)**: guest walked P2 away, host drove the whole door route to w12b: no desync in
  epoch 1 or 2 (4,770 fingerprints checked on the guest), both copies ended with P1 (-8000, -7750)
  and P2 (-8000, -9750), the guest drew 4,647 frames from P2's camera, 0 stalls.

### P2's stick follows P2's camera (implemented, not exercised)
- The pad parser `0x0AC520` adds the rotation `[0x167D894]` to every stick direction; the director
  sets it (`0x0ABD10`) from slot 0's camera only: flags +0xA0 bit 11 -> `[cam+0x92] + 0x800`;
  bit 9 -> the same, kept in `[0x1540DE0]` when the layer > 4; bit 10 -> the kept value; else 0.
- The guest swaps that rotation for one computed the same way from slot 1's camera before its
  input is sent (the direction travels as input, so both copies apply the same value).
- Not exercised: every camera on the Strut A roof has none of those flags (rotation 0, the stick
  maps to fixed world directions), so the swap is a no-op there. VERIFIED by reading both copies.

Open:
- Other stages: twins are picked by layer (not 2/4); more script commands may be needed in P2's
  pass (seen blocked: `3822C7` message, `082BC9`); P2's zone pass lends P1's trap name.
- Sound sync covers channels 0..7 and 0x40 bytes of the status block; other real-time inputs to
  game logic may exist.

### Guards see the nearer player (`guardnear`, default on, 2026-12-07)
- Around each guard update (`L6:0x138AF0`, guard position at actor+0x60) the "player" block
  `0x16E9AE0..0x16E9B10` holds the values of whichever player is nearer that guard (P2's copy comes
  from the per-player swap buffer, written by P2's update earlier in the same tick: players are
  level 5, guards level 6). Positions only, so both lockstep copies choose the same.
- VERIFIED, VR Sneaking Level 01, single copy, P2 spawned (`guard_test.py`): P2 walked into the
  patrol -> "mission failed" after 3.8 s (the guard ran with P2's block 347 of 380 updates);
  fresh start, P1 walked in, P2 at the start -> "mission failed" after 3.8 s.
- VERIFIED in lockstep (two copies, VR, P2 spawned at tick 60, the host dismissed the briefing,
  the guest walked P2 into the patrol): both copies showed "mission failed", 0 mismatching ticks
  in 1,216 checked. (A first run had one mismatching tick at tick 0 of the epoch: a level-1 actor
  `0x07DD50` vs `0x07DA00` after the host had waited 19 s in the briefing for the guest; load
  timing, not the guards; the second run had none.)
- Not covered: the squad/radio actors (`0x1338E0`, `0x18C2F0`, `0x4D7210`, `0x18B8C0`) still see P1
  only; alert/chase/shooting at P2, P2 taking damage; guards on Plant stages.
- The desync check now counts every mismatching tick (`mismatches` in `ls.state`) and logs a new
  mismatch after 60+ matching ticks (up to 10 per epoch) and "in step again".

### Controllers for a same-PC play test (2026-12-07)
- The MC runs the game inside a Unity host (`UnityPlayer.dll`, `Engine.dll`); controllers reach the
  game through that layer as the PS2-style raw report at `0x17DBB40`.
- `mgs2coop_re.asi` can build that report from an XInput controller itself
  (`plugins/mgs2coop_pad.txt`: `xinput <index> merge|replace`): A Cross, B Circle, X Square,
  Y Triangle, LB/RB L1/R1, LT/RT L2/R2, Back Select, Start, stick clicks L3/R3, D-pad, both sticks.
  `replace` ignores the game's own input (the guest copy, so it never takes controller 1 and works
  unfocused); `merge` adds to it (the host, whose menus keep working when focused). Bot injection
  wins over both. `pad.xinput` lists the setting and which of the 4 slots are connected.
- VERIFIED: `xinput1_4.dll` from Proton loads in both copies; with no controller connected the
  bots and lockstep ran as before (door route, 0 mismatching ticks in ~4,480). NOT verified: a
  real controller (none was connected), whether Steam Input hides controllers from XInput.

### P2's first-person camera, actions smoke test, play-test launcher (2026-12-07)
- Slot 1 was never told to pick a camera again after P2 released R1: it stayed on P2's
  first-person camera `72EF37` (not requested any more) instead of the zone camera. The director
  hook now asks slot 1 to pick again (`+0xBC4` bit 0x01) whenever its chosen camera is no longer
  requested. VERIFIED (lockstep): zone camera `609A71` -> R1 held: `72EF37` -> released: `609A71`.
- Known cosmetic gap: in first person the game hides "the player's" body at draw time for P1
  only, so on the guest P2's first-person view looks out from just behind P2's head. P2's own
  data changes like P1's when R1 is held (+0xCF4 1 -> 0, +0x1498 |= 0x40000), so the hiding is
  elsewhere (draw side). Not fixed.
- `mod/tools/p2_actions_test.py` (lockstep smoke test): the guest presses Cross (crouch/stand),
  crawls, Circle (punches), Square, Triangle, R1, L1, L2, R2, Select, Start twice, walks and rolls
  for P2. VERIFIED twice: no crash, 0 new mismatching ticks, same P1/P2 positions on both copies.
  P2's L2/R2 (item/weapon menus) and Start (pause) do nothing: menus and pause read pad 0 (P1).
- Regression after these changes (VERIFIED): door route to w12b in lockstep with P2's camera on
  the guest: 0 mismatching ticks in ~6,650 per copy, same end positions.
- Same-PC play test: `local/scripts/play_coop.sh [minutes]` (owner's private scripts) writes the
  lockstep and controller configs, starts both copies, lets the bots load the newest save on both
  and prints the controller status; `stop_coop.sh` closes both. VERIFIED to bring both copies to
  the Plant roof in lockstep; not yet used with real controllers.
- Plant area `w12b` (after the roof door) has enemy-code actors (`L6:0x1325D0` x4, `0x12DB90` x3,
  `L8:0x13A0F0` x2) but none with a position at +0x60 (INFERENCE: inactive spawners/managers),
  and the Plant guard update is not the VR guard's `0x138AF0`, so `guardnear` does not cover Plant
  guards yet.

## Second play-test round: P2's looks, cutscenes, equipment, per-player state (2026-12-08/09)

Owner play tests on one PC with two controllers, plus bot tests (`mod/tools/plant_door_route.py`,
`plant_stairs_route.py`, `p2_actions_test.py`, `p2_aim_test.py`). All changes are in `mod/src/coop.cpp`
(and the controller code in `bot_io.cpp`); config switches in brackets.

### P2's hair and shadow (VERIFIED by the owner)
- Raiden's hair is a stage-script actor (chara ctor `0x0C9820`, model `rai_hair_mh_mt`), owned via
  the script option `-y` resolved against the control registry `0x17B3D00`. The mod records the
  constructor call made for P1 and replays it for P2 with the owner patched to P2, P2's globals
  loaded, P1's script procedure frame installed and the script interpreter state saved/restored
  around it; the new actor is adopted and destroyed before P2's die (`p2hair`).
- The constructor pushes arguments past the interpreter's argument cursor: the mod's argument
  holder was 2 slots and the hair constructor wrote up to slot 8 (logged), corrupting neighbouring
  statics (crash leaving the roof). The holder is now 512 slots.
- Shadows: a stage-script manager (update `0x588210`) keeps 0x40 shadow slots for controls named
  in the registry. The mod lists P2's control during the manager's update and adds P2's slot
  through the manager's own add routine `0x5889C0`; P2's slot is released at P2's die (`p2shadow`).

### First person
- The first-person camera object pointer `0x16E9C10` is per player (P2's constructor had pointed
  P1's at P2's camera: P1 stayed in first person). First-person entry/exit read slot 0's view
  fields of the camera director (`[0x1540C40]` + 0xA60/0xA62/0xC08); during P2's update they are
  shifted to slot 1 (+0xBD0) with mid hooks.
- Per-view hiding: the body hides with `0x1000 << pad index` (`0x52A3F2`, bones via `0x576620`);
  the hair copies its owner's bits shifted down by 4 (`0x0C2D00`). P2's pad index is 1, so P2 hid
  only in view 1 while the guest drew view 0. The guest's main draw now runs as view 1 (index at
  `0x15527C4`, read only by the renderer to build masks); P2's view-0-only hides are folded into
  view 1 for that draw and restored (`viewfold`). Render-only.
- P2's first-person camera takes its rotation from `[0x17B4950 + slot*8]` (`0x6B773`); only slot 0
  is written by the game, so slot 1 is copied from P2's value after P2's update (VERIFIED: P2's
  view now turns).
- The aim camera (id `0x1BF6B8`) is created in the player's own slot (`0x52F8DF`), but the hands
  helper (`0x57D4B9`) and a scope weapon (`0x715E45`) look it up in slot 0. P2's hands drove P1's
  aim camera and P2's stayed at the origin (blue screen when P2 aimed). The lookups now use the
  current player's slot. P2's hands actor (ctor `0x57D3D0`, die `0x57D3B0`) keeps its view at
  +0x238 (0 at P2's construction); it is set to 1 at spawn. VERIFIED by bot: P2's aim view shows
  P2's gun, the host shows P2 aiming in third person, 0 mismatching ticks.

### Cutscenes
- Cinematic crash: camera slots blend through a routine at slot +0xBB8 while +0xBC4 bit 0x100 is
  set (`0x075750`); the pick routine `0x075170` takes it from the new camera (+0x38) or keeps the
  previous one. Slot 1 had no previous one, so a cinematic camera's twin left a null call. With
  no routine the slot now cuts instead (VERIFIED: no crash).
- P2's white screen in in-engine cutscenes: twins of event cameras (layers 0..3) were copied once,
  before the cutscene filled the source in. They now take the source's view state every tick
  before the director runs (VERIFIED by the owner). Since 02a736c that copy skips zone cameras and
  cameras P2's own commands set up (it had zeroed the w15a exit camera's twin: beige screen); see
  "P2's camera fixes" in the third round below.
- Skipping cinematics: lockstep runs only while the player work exists, so during cinematics
  each copy read its own controller and P1's skip never reached the guest. Outside lockstep (after
  the first epoch) the host now sends its direct pad every frame and the guest applies it, OR-ed
  with its own buttons and latching one-frame taps (`followhost`). VERIFIED by the owner.
- Scripted player movement in in-engine cutscenes (the stairs cutscene's walk to the wall): pad
  0's flags `0x167D734` bit 0x1000 make the pad writer parse an injected report at `0x167D868`
  into pad 0 and then clear the bit (`0x0AC1C8..0x0AC1FF`). Lockstep then overwrote pad 0 with the
  host's live input. On those ticks pad 0 is now left as the game built it (the injection is
  simulation state, the same on both copies). VERIFIED by bot (no P2, P2, solo without lockstep:
  same wall press) and by the owner.
- Script messages to the player (`GV_SendMessage 0x0AF910`; 0xC walk-to handler `0x541D30`, 0xA
  pose `0x542070`) were all delivered and handled in P1's update; they were not the problem.

### P2's trap scripts
- P2's zone checks borrow P1's trap name, so P2 also runs P1's non-camera traps; their commands
  were blocked, but assignments and nested procs still changed shared script variables. During
  P2's update the variable areas are now saved before each trap run and restored after it (sizes
  from the script-state setup `0x0A6992`: state block 0x1598, `[0x949330]` area 0x1C00, static
  `0x1670320` area 0x200) (`trapsandbox`).
- Re-running P2's trap entries as P1 (`traprelay`, off) left doors visually open but solid; off.

### Weapons, items and menus
- Equip state: equipped weapon/item at state block +0x104/+0x106, last ids +0x116/+0x118 (per
  player). Ammo and item counts (Raiden: block +0x2AC/+0x2F4/+0x33C/+0x39C) are outside the per-
  player fields: one shared pool. Magazine `0x16E994C`, clip `0x16E9948`, change flags
  `0x16E9940/44`, forbid masks, fire-button state (`0x17DF844..`), gun model globals and the
  first-person hands pointer `0x17DF698` are now per player (P1's gun had drawn its first-person
  model on P2's hands). P2's weapon/item actors (work +0xB98/+0xBC0) are adopted like helpers.
- The stun path writes 3 into `[0x17DF7E4 + pad index*4]`, which for P2 is P2's player index;
  P2 uses its own slot 0 instead (mid hooks `0x5278A1`, `0x527985`).
- Controller reports were 9 bytes, so the pad writer copied 12 pressure bytes from past the end
  (zeros): Square never fired. Reports are now 21 bytes with full pressure for pressed buttons
  (mapping table `0x949588`). VERIFIED by the owner.
- Menus are built on pad 0 only. P2 borrows the weapon/item menu while it is idle and only pad 1
  holds R2/L2: the update then reads pad 1 with P2's globals (`menulend`). VERIFIED by the owner.
- Per screen (render-only): menus and the idle weapon/item icons draw into three command streams
  of the menu manager (`[0x16CBB80]` +0x68/+0xA0/+0xD8) and the font stream (`0x15410D8`). The copy
  that does not own the output winds the cursors back after the update and draws its own player's
  icon with `0x1E3F30` / `0x1E38E0` (`menuscreens`). VERIFIED by the owner (menus no longer show
  on the other screen).

### Per-player state audit (life, bleeding, status)
- Life changes go through accumulators `0x16E9950/54`, applied early in the update (`0x541010`)
  and fed late (bleed drip `0x522E37`, cigarettes `0x522CFC`, regen `0x522DB9`): shared, each
  player's bleeding drained the other. Now per player, with the pentazemin timer, item-change
  flag, hit bits `0x17DF668`, action override slots `0x17DF6E0..`, sneeze state `0x16E8BA8`, head
  and hands pointers, first-person eye/look `0x15401DC`, `0x9471D8`, `0x17B4948`, root offset
  `0x16E9020` and more (see `kPlayerGlobals`).
- P2's hit callbacks (`0x53FB60`, `0x540E20`, called by the level-10 hit manager) ran with P1's
  globals: P2's bleed bit landed on P1. They now run with P2's (`hitwrap`).
- The state block's first 0x200 bytes mix player and world fields (alert phase +0x11A, area,
  option bits). Only the player fields are swapped now: +0xE8 (0x10), +0xFA (0x20), +0x11E (0x14),
  +0x146 (2) (`blockswap full` restores the old whole-0x200 swap).
- Not verified in play yet: bleeding per player, rations.

### Inventory per player
- The state block's inventory arrays (+0x15C..+0x3FB, Snake's then Raiden's counts and maxima)
  are per player (`invswap`). Owned is a count != -1 for weapons and > 0 for items (items not
  owned are 0: reset `0x747B0`, add `0x74AD0`, subtract `0x74890`). Gear (weapons 0..21, items
  1..40 except the consumables 1, 3, 4, 5, 33, 34) one player gets is given to the other (story
  grants and pickups as P2 included): guns with the same count, other weapons with 0 (1 for the
  flag-0x8000 ones), items with 1 when flag 0x8000 is set (table `0x947620`, weapons `0x9476D0`,
  read at init) else the same count, the card's higher level. Gear P1 loses is taken from P2 (and
  unequipped). At each P2 rebuild P2's gear is set to P1's (ammo and consumables kept). Maxima
  follow P1; ammo and consumables stay with whoever got or used them. Pickups (update
  `0x2B7190`, box test of +0x260 against `0x16E9AE0`) run as P2 when P2 is nearer (since 74e2a54:
  when P2 passes the game's own box test and P1 does not, or both do and P2 is nearer). P2 is rebuilt
  at every area change and cutscene cut; its life, equipment, inventory and stats are carried
  over (`p2persist`). Story confiscation `0x747B0` (P1's active set saved to block +0x3FC /
  +0x444, then emptied) and its return `0x74280` (merge) act on P1's block only; hooks on both
  give P2 its own confiscation (whole set, consumables included, kept by the mod with P2's
  checkpoint) and merge its own counts back with the game's rule. Not verified in play yet: the
  new gear rule and the confiscation hooks (2026-12-10).
- Gear whose model the area did not load (NVG on the Tanker: `ngl` is only in r_plt*/r_tnk_r/
  r_vr_*) crashed both copies at 0x8A493 (0x67DF70 passes the null cache result to 0x8AD90 ->
  0x8A470). 0x8AD90 now returns 0 for null data (`modelguard`, default on; log line with the key
  and the caller of 0x67DF70); the callers already handle that (0x67DFAC, 0x717BF5). The test give
  (`ls.give`) refuses gear whose model is not in the cache (read-only lookup) unless force:1;
  that is decided at the give tick only (the bridge reply runs at each copy's own wall time).
  VERIFIED by bot: P2 fires, P2's HUD count drops (13 -> 12), P1's stays 13.

### Zone cameras for P2 (VERIFIED by bot, w14a walkway)
- Cameras the area script turns on are mirrored from P1; zone-driven ones (requested from a
  player's zone check, return address `0x073664`/`0x07367F` found by a raw stack scan) are not.
  Changed in 02a736c: a scripted camera on layers 0..5 ("scene twin") is mirrored only while P2
  shares P1's scene, and slot 1 is told to pick again (see "P2's camera fixes" below).
- P2's camera twins are created right after P2 spawns (the zone's request on P2's first check
  found no twin and was lost).
- P2's zone scripts may run pure state queries (chara-calls with a result, `0x07E9A0`): player
  status `0x5160A0`, `0x5164C0`, `0x5166F0`, `0x516630`; world `0x06A5A0`, `0x1C7110`, `0x5C4300`.
- The trap condition evaluator `0x0B13E0` treats an actor as "the player" when the trap name at
  zone state +0x10 equals `[[0x1552088]+0x50]`; for others it skips the facing/stance/button
  conditions, so conditional stay traps always passed for P2. During P2's zone check P2's
  control name now reads as the borrowed trap name. Zone-check caches (`0x949A80`,
  `0x1693600..0x169386F`, `0x1688474`) are per player.

### OS auto-pause under lockstep
- The pause toggle (`0x06A46F`) pauses when Engine.dll `BP_COsContext_ShouldPauseApplication`
  (IAT `0x722350`) says so (window focus): local state, so one copy could pause alone. It answers
  "no" while lockstep is on; Start still pauses through pad 0.

### Doors (VERIFIED by bot, w14a door 9B8FF1)
- A door (chara `0x55B942`, ctor `0x5C6250`, update `0x5C4B50`, name at +0xB8, state +0xBC,
  count +0xC8) counts actors from its zone's "any actor" trap (`mesg <door> 1` enter, `2` leave).
  P2's mesg from such traps now reaches live doors only (types 1/2); the player-only doorway
  walls (`0x547670` actors, driven by traps for P1's name; bit 3 of the wall flags = ignored)
  never get P2's messages. A ledger keeps P2's enters/leaves paired and closes them when P2 is
  removed (`p2doors`). The old relay's open-but-solid doors: it never relayed leaves and turned
  a doorway wall on that nothing turned off.

### Players collide and can hurt each other
- `collide` (on): each player adds a push away from the other to its own step (mid-hook at the
  player update's control call `0x521593`), radius 450. VERIFIED: 0 mismatching ticks.
- `friendlyfire` (on): the hit pair filter (`0x798F5`: side masks 1 vs 2) is opened for the
  other player's melee target (work+0x8F0) and for bullets tagged with their shooter (gun path
  `0x4CB6E0` returning to `0x4AFE6C`). Punches carry their own block (mode 3, damage 0, stun 2):
  they stun like on guards; `ffpunch N` adds damage. VERIFIED by bot: 8 punches both ways, P2's
  SOCOM shot took P1 from 1 to 0 life, MISSION FAILED on both copies, 0 mismatching ticks.
- Lockstep fix found on the way: the engine frame counter `[0x17DBC78]` (incremented once per
  tick by the pad actor, 325 readers, e.g. the hit callback's timestamp work+0x14B0) counts from
  boot, so the copies differed by their loading time and a landed punch chose a different
  reaction per copy. The guest takes the host's counter at each epoch (with the clock).

### P2 with another model (first step, VERIFIED by bot in w14a)
- The player actor (ctor `0x5340E0`) is the same for Raiden and Snake; the model comes from the
  `-m` hash ('k' kms + 'c' cv2 entries in the resource cache), motions from `-a` (per player,
  work+0x1418). All candidate player kms share the 21-joint skeleton (parents of joints 0..20);
  the Snake family's bones are about 50 units longer.
- The init uses the model's cv2 unchecked (`0x5333D2` -> `0x6895D0`, entries 13..20), and a cv2
  from another kms overruns its buffers; only the game's own kms/cv2 pairings are safe.
- `p2cv2 <hash> <path>` registers a cv2 at runtime (heap 2 `0x0AAEA0`, cache `0x0AEB40`) when the
  kms is already in the area. In w14a: Pliskin (`iro_def_mt` 1A1AB0 +
  `sna_def_stage_r_vr_p_r.cv2`) and disguised Raiden (`rai_gbs_mt` FF6AB6 +
  `rai_def_stage_r_plt4_r.cv2`) both work as P2 with Raiden's motions; 0 mismatching ticks.
- Runtime loading of a model from another stage (VERIFIED by bot): the model's manifest.txt and
  bp_assets.txt lines give the kms / cv2 / tri and the HD .cmdl / .ctxr; paths go through the
  game's override resolver `0x25610`; then, as the stage loader does: HD assets via `0x17F90`
  (name = folder + bank/_win/tex.ctxr or _win/key.cmdl; the loader inserts `_win/` itself,
  `0x0A4F42`), folder `0x25530(0, region/stage/area/cache/)`, tri / kms / cv2 via `0x0AEB40`,
  folder cleared `0x25550`; under a key of the mod's own, only while no stage load runs.
  Catalogue: Snake (r_tnk0), Pliskin (r_vr_p), guard-disguise Raiden (r_plt4, with Raiden's hair
  replayed), Plant-intro Raiden (r_plt1). `p2model <label>`.
- In play (controller 2: Select + R1 / L1) P2's model cycles. P2 is removed the way an area
  change removes actors (flag +0x10 |= 0x200, `0x1C83A0`, `0x0A8850`, clear 0xF0000, update
  `0x0A8800`), together with its helpers and its own slot-1 cameras (layers 2/4; left behind,
  the new constructor could not create its cameras: null at `0x52F885`); P2's gun / item
  pointers are cleared first (its die freed them mid-pass: the pass caches the next actor at
  `0x0A8E37`); the first-person hands actor is left inert (removing it mid-area always crashed
  at `0x0A8810`). P2 is rebuilt 32 ticks later at its position with its own life and equipment.
  VERIFIED: four switches in a row, 0 mismatching ticks.
  Correction (995ee69): "at its position" restored only +0x60; the map bits, area, +0x9C and the
  link area stayed the checkpoint's, and a switch far from it (another map, a wall plane) left P2
  with no floor (soak 1). The respawn now runs place_player; see "Look-switch respawn" below.

### Co-op lobby on the main menu (VERIFIED by bot, two copies on one PC, 2026-12-09)
- The main menu (area n_title) is a script-built menu: a driver actor (update `0xDBD20`; +0x78
  state, +0x7C pending; 1/0 = list up and idle) owns a cursor actor that reads the direct pad.
  The mod records the driver each frame; "idle main menu" = driver updated in the last 2 frames
  with 1/0.
- F8 (key array `0x167D8D0`, filled by the window procedure) or Select on the idle main menu
  opens a CO-OP panel: MODE host/join, IP, PORT (keyboard digits, '.', backspace), HOST/JOIN or
  LEAVE, STATUS. While it is open both pads' button fields are cleared so the menu does not react.
- Drawn with the game's 2D font from the render hook: `0x77840` inset, `0x77970(slot, x, y,
  flags)` (flags & 3: 0 left, 1 right-aligned, 2 centred), `0x77940` colour, `0x777A0` printf,
  which draws through `0x77AF0(0x1541060, 1, text)`. The text buffer is `0x15411B0..0x15491B0`
  (0x8000 bytes, set at `0x76F93..0x76FB0`); `[0x1541140]` is its end and `[0x15410D8]` the write
  cursor (the draw is skipped when there is under 4 KiB left). `[0x15410C8]` is not the end: it is
  the font-descriptor table (base+0x15511B0, `0x77B77 add rbp,[rcx+0x68]`). A glyph costs 0x20
  bytes and `0x77AF0` does no bounds check. Screen x is about 2.15 * x + 47 at 1280 wide.
- Connecting: the panel opens the UDP socket at run time (host binds the port on any address; a
  guest binds any free port, port+1 on loopback). Packets 'M2CL': HELLO / WELCOME / REJECT /
  PING / PONG / BYE / NEWGAME / ACK. HELLO carries the protocol, a build hash (date and time of
  the mod build), the game region `[0x1659B40]` and the confirm-button swap; any difference
  gets a REJECT with the reason. Then the host is lockstep role 1 (P1), the guest role 2 (P2),
  fixed time on. 6 s without a packet drops the session.
- Gameplay settings: the host's WELCOME carries its settings (camtwin, delay, spawntick,
  followhost, trap/door/menu/inventory/collision/friendly-fire switches, hair/shadow, model
  switching, sound sync and the rest that change the simulation or the fingerprint) and the guest
  adopts them; P2's model (p2model) is the guest's and goes the other way in HELLO. VERIFIED: a
  guest with `friendlyfire 0` was switched to the host's 1. (With `camtwin` different, the guest
  had 8 more camera actors in L7 and every tick mismatched: this is why.)
- New game: on the host, the NEW GAME submenu's die (`0xDE1D0`, result +0x8C == 1) runs the
  chosen start; the mod reads its script proc (+0x70) and four arguments (+0x90..+0x96) before
  the call and the state block bits it set after (+6 & 0x0824, +0x158A & 3), and sends them in
  NEWGAME until ACKed. The guest, on its idle main menu, copies the bits, sets
  `[0x17DBCF4]`/`[0x17DBCF6]` to 0x8000 as the submenu does, runs the proc through
  `GCL_ExecProc 0xA7920(proc, {count 6, {1, a, b, c, d}})` and destroys its menu driver
  (`0xA8B30`). Plant / Normal / radar 2 / 2001 tags: proc C10E83, arguments 2 2 0 -1.
- From then on the host's pad is mirrored to the guest (the "followhost" idle packets, now also
  before the first epoch while a lobby session is starting), so the host's skips and codec
  presses move both copies; lockstep starts by itself when the player appears.
- Lobby packets share the socket with the lockstep and idle-follow packets: their receive loops
  pass lobby packets to the lobby, and once a game is starting the lobby only peeks.
- VERIFIED (`mod/tools/lobby_test.py`, fresh start of both copies): IP typed on the keyboard,
  handshake, NEW GAME -> PLANT on the host, both copies through the same museum quote, opening
  cinematic and codec to w11a; lockstep epoch 1 started on both within 5 ms, P2 spawned at tick
  60, 1009 ticks with 0 mismatching ticks.
- LOAD GAME through the lobby (VERIFIED by bot, 2026-12-09): the host's save goes to the guest in
  memory; the guest's save files are never opened.
  - Save files (FACT, static): `mgs2_savedata_win/<steam id>/STE13164 0000 G<nnn>/` holds a data
    file `D<encoded name>` (4-byte header + 0x72A6-byte body; the name encodes a CRC32 of the
    body, alphabet at 0x7337B0) and a padding file. The card-manager actor (`[0x1698EE0]`, update
    `0xF55A0`) reads it (op 7, `0xF64E0` -> `0xFA3F0` -> `0xF8050`, one fread), decrypts it in
    place (`0xF8DA0`, key string at 0x733790) and checks the CRC (`0xFC060`).
  - The body decoder `0xDA8B0(body, mode)` is pure memory: version `[0x17D51CC]` and magic bytes
    checked first, descrambled in place, then copied to the checkpoint copies `[0x949328]`
    (0x1598, block) and `[0x949338]` (0x1C00, variables), `[0x1675340]+0x3EC0000` (0x4000; 0x2150
    at +0x3EC4000 in mode 2) and 0x98F350 (0x40); CRC check last. Only caller 0xD9FF7 (the load
    screen actor, ctor 0xD8FB0, update 0xD64E0/0xD9DC0, die 0xD73B0).
  - The start routine `0xDB1F0()` (no arguments) restores the checkpoint copy into the live block
    (`0xA6120`), keeps some of the old live fields (+6, +8, +0x14, +0x18/+0x1A by the old +0x158A
    bits 8/9), sets the language, and requests the stage (`0x6AE10(1)`). VERIFIED live: the title
    script calls it through the GCL chara-call command (return address 0x7E9CC) about 4 s after
    the decode.
  - Mod: on the host, `0xDA8B0` is hooked; its input is copied at entry and, when it returns 1,
    sent in 25 chunks of 1200 bytes (LP_BLOB, bitmap acks in LP_BLOBACK; resent every 100 ms).
    The host's `0xDB1F0` entry sends LP_LOADGO with its live bytes +6..+0x1B and +0x158A. The
    guest, on its idle main menu with the whole body (hash checked, same version), runs its own
    `0xDA8B0` on a copy, writes those live bytes, runs `0xDB1F0`, sets the save-slot words
    `[0x17DBCF4]/[0x17DBCF6]` to 0x8000 (no slot of its own in use) and destroys its menu driver.
  - VERIFIED (`lobby_test.py --load`): save body at the guest 33 ms after the decode; both copies
    started w14a from the host's newest save (gun equipped, 13/61 on both); lockstep 1023 ticks,
    0 mismatching ticks. The guest's decoder ran only from the mod.
  - Not done: the achievement counters 0x16702B0/0x16702E8 (outside the save, per player anyway);
    blocking the guest's own saves during a session (save request APIs `0xF7B70`, `0xF7D90`,
    `0xF5A90`; return convention not checked).
- Not exercised yet: REJECT (different build / region), LEAVE / BYE and connection loss, two
  PCs over a real network (port forwarding: UDP on the host's port), TANKER chapters.
- Same-PC launcher: `local/scripts/play_lobby.sh` (the usual configs without listen / peer /
  lockstep).

### Scripted scenes, effect RNG, P2's spawn point (VERIFIED by bot, two copies, lockstep, 2026-12-09)
- Scripted scenes: while the game walks P1 (w12b stairs down to the wall press), pad 0 takes
  injected input every tick (flags `0x167D734` = 0x1003, bit 0x1000 parsed at `0x0AC1C8`); a
  codec is flags 2 with no injection. Sampled on the owner's Strut A save: the stairs scene starts
  with a cut (new player work) and runs about 19 s; the next cut is the codec.
- `scenehold 1` (default, host's value wins): while pad 0 took injected input within the last 40
  ticks, P2 is removed (the model switch's removal, now `p2_remove`) or its epoch / model-switch
  spawn is held back, and it is built again next to P1 afterwards. With no P2 the guest's screen
  falls back to slot 0, so it shows the scene's camera. VERIFIED: in the stairs scene P2's tick-60
  spawn was held on both copies, the guest's screenshots matched the host's (no P2), P2 came back
  at the next cut, 0 mismatching ticks. NOT exercised: a scene that starts without a cut (the
  removal branch), and the "after the scene" respawn within the same epoch.
- w12b desync (found with a read-only workflow, confirmed live): the effect RNG `[0x98AE08]`
  (x * 0x5D588B65 + 1, used by rain drops / emitters / menus and about 3,350 sites) differed between
  the copies, so rain drops (L9 `0x39B820`) died on different ticks: hundreds of mismatching ticks
  in w12b, none in w12a (no rain). The host now sends it at each epoch start (LsPacket `rng2`, the
  packet grew: both copies need the same build) and it is in the fingerprint. VERIFIED: w12a,
  w12b, the stairs scene and the codec epoch ran with 0 mismatching ticks (before: 11 by tick 24
  of w12b). Drawing does not consume it (counted per frame on both copies: 0).
- P2's spawn point: P2 was built at the checkpoint the script set (`-p`), which after the codec cut
  was at floor height (y 0 while P1 stood at 1047). P2 is now built at P1's live position (+0x60,
  and the init's copies +0x620/+0x630); for its first 60 updates only P2 is pushed out of P1
  (before, a coincident spawn shoved P1 300 units). VERIFIED: P2 at y 1047 after the codec cut, P1
  did not move at the w14a spawn. The update counter used for "P2 settled" (model switch) never reset
  per spawn; it is now counted from the latest spawn (`p2_age`).
- Different saves (owner's question; VERIFIED live, direct lockstep): host loaded w14a, guest w12a.
  Before the world check, lockstep ran two worlds with the same inputs: every tick mismatched, P2
  spawned in each world, the host's stick moved P1 in both, only log lines.

### World check and loading the host's save (VERIFIED by bot, two copies, 2026-12-09)
- At each epoch start each copy hashes its state block (first 0x200 bytes; the clock +0x138 and the
  per-PC head +6..+0x1B left out) and sends it with the area name (+0x2C) in every lockstep packet
  (LsPacket world/area). The guest compares after taking the host's clock; the host compares the
  guest's packets. A difference pauses co-op (g_ls_off): no lockstep, no P2, no pad-follow, until a
  new session or start; the host also sends LP_REFUSED. Both screens show a line (lobby_text in
  gameplay works: font guards pass): guest "F8 OR L1+R1+SELECT: LOAD THE HOST'S SAVE".
- Loading the host's save in game: the guest sends LP_SYNCREQ; the host sends the last save body it
  decoded (kept at its own load, no file read) as tagged LP_BLOB chunks, then LP_LOADGO with its head
  fields; the guest decodes it in memory and runs 0xDB1F0 in game (restore checkpoint + stage
  request: works from the pad post hook in gameplay), ACKs, and the host restarts from the same
  save. Restarted epochs count from 1000 and lockstep is off for the rest of the old epoch.
  VERIFIED: w14a host / w12a guest -> refused on both with the message -> F8 -> both in w14a,
  same world id, P2 spawned, 0 mismatching ticks over 1,200 ticks, about 27 s from F8.
- After such a restart the host reloads an area it already had loaded (faster) and the guest comes
  from another one: w14a's emitters (0x1A7770) then ran one tick apart, i.e. the effect RNG
  [0x98AE08] was one tick behind on the guest for the whole epoch (found with a per-actor probe on
  the actor pass head 0x0A8E30, config "rng2probe 1", bridge diag.rng2). Actors, main RNG, state
  block and players matched. A second restart at tick 10 or 300 did not line them up (area loading is
  not frame-exact); one manual second restart did (0 over 600 ticks), so it is timing luck. The effect
  RNG is now handed over at the epoch start and again at tick 20, and is a logged fingerprint part
  only (not hashed); rain-drop differences still show in the actor lists.
- Review fixes (workflow review, 12 findings, verified): the pause/resync state resets on lobby
  connect / leave / any start; a NEW GAME drops the kept save (no stale save is sent); the host
  handles a refused load (LP_SYNCNO); resync packets carry a tag (arg[3] 0x5359) so lobby cases skip
  them; lobby LEAVE clears a pending NEW GAME / LOAD start; per-epoch P2 bookkeeping (model-switch
  wait, scene state) resets at each epoch start; pad-follow runs during the restart's loading.
- Not exercised: same game over two PCs with different options (the head fields are excluded for
  that), LP_REFUSED after a guest clock-wait timeout, a refused load (version / hash), a host on a
  NEW GAME asked for its save.

### P2's look in the co-op panel, Ninja Raiden (VERIFIED by bot, 2026-12-09)
- The panel has a P2 LOOK row (rows: MODE, IP, PORT, P2 LOOK, HOST/JOIN). In JOIN mode, before
  joining, LEFT/RIGHT cycles the look: same as P1, Raiden (diving suit), Snake (Tanker), Pliskin,
  Raiden (guard disguise), Ninja Raiden. It sets the guest-owned p2modellabel, which HELLO already
  carries to the host. Not remembered between runs (config `p2model` still sets the start value).
- Ninja Raiden (`nin`): the VR stage r_vr_b's Raiden slot (key C13A4E: rai_def_stage_r_vr_b_r kms +
  cv2, bank 31EAD1, 36 textures). Also in the in-game cycle (controller 2: Select + R1 / L1).
- First try looked wrong (owner: light silver suit, no helmet). Causes (read-only workflow,
  verified against our disassembly and the files):
  - Textures: the kms binds its textures when it is registered (0x95D0F -> 0x8AE20 -> 0x83520(bank
    = kms+0x10, texid)); 0x83520 falls back to the first entry of the first tri when an id is not
    found (no null). r_plt0 (w14a) already has a bank 31EAD1 (rai_tex_mt) holding only 7 of the
    body's 32 ids, so the loader skipped r_vr_b's tri and its .ctxr files: 25 slots got an unrelated
    texture. Every loaded model's bank now gets a private id (h24("coop_tex_" label), written to
    kms+0x10, the ctxr names use it), so its own tri and HD textures always load. This also covers
    'dvr' (31 of 43 ids were in r_plt0's bank; not looked at again).
  - Helmet: the player init calls 0x579560 instead of 0x579490 (holster / hair helpers) only when the
    player's -f option has 0x40 (0x52FDC8: 0xA75A0('f'); set by the VR ninja stage's player command).
    0x579560 makes an actor (update 0x578FD0: open visor while [block+0x106] - 12 <= 1, else closed)
    that attaches kms 0x77FA05 (rai_nin_face_open) and 0x3D69B3 (rai_nin_face_close) to head joint 12
    via 0x276850 (no cv2 needed). The mod loads both from r_vr_b under private keys and, while P2 is
    built, nops the je at 0x52FDEF and puts its keys into the imm32 at 0x5795C2 / 0x57960B (restored
    after the constructor).
- VERIFIED (bot, lobby LOAD GAME, guest look Ninja Raiden): 39 HD files registered (36 ctxr, 3
  cmdl), both helmet pieces registered, "built with the ninja helmet", 0 mismatching ticks over 650
  ticks; P1's first-person screenshot shows the helmet with the red eye on a dark suit with tan
  pieces (matches the owner's reference); P2's own first person on the guest is not blocked.
- Lobby: a new session now drops packets left in the socket from an earlier one (a stale HELLO was
  accepted from a guest that had stopped joining, then the connection was lost).

### Tanker deck desync: the guest's view setup leaked into the game camera (fixed, 2026-12-09)
- Owner's play session on the Tanker: thousands of mismatching ticks on the deck (w00a), then the
  worlds differed (a guard alive on one copy and dead on the other, P2 killed on the guest only, the
  guest's game went back to the title). Tanker NEW GAME through the lobby itself was fine (opening
  tutorial holds P2 back: scripted input; P2 spawns after it; 0 new mismatches on the deck at first).
- Found with the effect-RNG probe (per actor and tick, both copies, monitor script): the first
  difference was always the camera-relative rain/spray actor 0x2AF880 (respawns each particle that
  leaves a box around the main view, 3 draws per respawn): one particle more or less on the guest.
  The main view block (0x1552280, 0x340) at the same tick differed on every deck tick (camera eye y
  7023 vs 6916). With camview 0 on the guest: 0 differences over 1,080 deck ticks; with camview 1
  and the view-setup writes learned and restored every frame: 0 over 1,550. So the guest's render-only
  view setup (0x0759C0 from slot 1) writes more than the ranges learned on the Plant roof, and
  depends on the area's camera: w01a also AA9F40+40, 17D72C0+40; the deck also 1540DC0+40,
  17D5680+80; the next tick's game camera used them.
- Fix: every frame the guest compares candidate regions around all known ranges (AA9E00+400,
  1540C00+400, 1552100+600, 17D5600+200, 17D7200+500) before / after the setup and puts back the
  changed 64-byte granules after the draw; every 64th frame the whole .data is compared and a new
  granule becomes a candidate (logged "camview: the view setup also writes"). VERIFIED: deck,
  P2's view on, about 3,770 ticks, 0 mismatching ticks, cameras and effect draws equal every tick.
- Diagnostics added: rng2probe records the view block hash at the start / end of each tick and P1's
  camera eye (diag.rng2 viewPre / viewPost / cam); camview.ranges lists the candidates.

### Saving in a session (VERIFIED by bot with "savedry 1", 2026-12-09)
- Save path (read-only research, verified): codec save screen 0xCF5D0 -> card manager request
  0xF7B70 -> the manager actor's update 0xF55A0 runs the op's handler each tick: op 8 save 0xFB450,
  op 4 0xFBA80, op 6 0xF88A0, op 10 0xF8590 (rcx = manager; 0 busy, then 1 / -1 / -2). File I/O is
  CRT only (fopen / fwrite / _mkdir / rename / _unlink). On op-8 success 0xF55A0 sets +0x14C and
  copies state block +0x138 into +0x13C (inside the hashed 0x200 bytes), so the guest must run that
  epilogue on the same tick as the host.
- Mod: the four handlers are hooked. Host: its handler's result is held and handed to its game at
  tick + delay + 3, and sent in every lockstep packet (LsPacket sv_*); guest: never calls the
  handler, returns 0 until that tick and then the host's result (toast "SAVED ON THE HOST'S GAME").
  A guest with a co-op role outside lockstep refuses (-1, toast). "savedry 1" (tests): the host's
  handlers report success without calling the real write.
- VERIFIED (Tanker w01a, lobby LOAD GAME, savedry on): codec memory list -> Otacon-Save 140.96 ->
  SAVE -> 07 NEW DATA -> Yes: host op 8 result 1 at tick 10080, applied at tick 10086 on both
  copies, guest "takes the host's result 1 at tick 10086 (nothing written here)", 0 mismatching ticks
  before / after; both save folders unchanged (listing compared). The host's real write is the game's
  own path and was NOT exercised (the owner's saves must not change).
- Not done: the user settings file (0x2720) is not blocked on the guest. (The host's g_last_save is
  now refreshed by its saves: "Keeping the host's newest save".)

### Game over and continue (VERIFIED by bot, two copies, Tanker w01a, 2026-12-09)
- Path (read-only research, verified): life <= 0 in the player update -> GM_GameOver 0x6A750 ->
  game-over actor (input about 207 frames after it appears; Left / Right picks, Start confirms) ->
  0x6A7F0(0 CONTINUE / 1 EXIT) -> stage teardown -> CONTINUE rebuilds from the in-memory checkpoint
  copy (0xA6120). The choice and the stage exit wait while 0x7DEF0 (streamed audio busy, real time)
  answers non-zero: under lockstep the game now gets the host's answer per tick (sampled with the
  sound state; 0x7DEF0 is a leaf function: bytes-only hook). Logged: "gameover: GM_GameOver for P1/P2
  at epoch E tick T", "gameover: CONTINUE chosen at ...". A dying P2 is never removed by the scene
  hold or a model switch (that would hang the game over).
- P2's state across a game over: the checkpoint snapshot 0xA61C0 also keeps a copy of P2's persisted
  state; CONTINUE restores it after P2's teardown save (before: P2 came back with the life it died
  with). With no snapshot since the load, P2 is rebuilt as at the load. A new load resets P2's
  carried state. P2's life at a spawn is now written to work+0x8D2 (the constructor had copied P1's).
- VERIFIED: P1 killed (bridge ls.kill, same tick on both): GM_GameOver for P1 at tick 631 on both,
  CONTINUE at tick 1489 on both, next epoch in step, 0 mismatching ticks; P2 killed: the same at ticks
  2364 / 3222, P2 seen falling on both screens; P2's life 90 before death and 90 after CONTINUE.
- Not done: EXIT in a session goes to the title on both copies (lobby state not restored).

### P2's rooms on the guest (VERIFIED by bot, Tanker w01a, 2026-12-09)
- Rooms are drawn by draw-group mask: view block 0 +0x308 (0x15525A8), built by 0x06D4B0 from P1's
  room (P1 updates after P2: same level and priority, P2 built later goes first) through open
  connectors 0x071C70; the draw copies it into [0x17D4DA0] (0x089CD0) and map geometry whose obj+0x5C
  is not in it is skipped. The guest's camview draws through view block 0, so P2's screen used P1's
  rooms (the owner saw only the background colour with P2 in another room).
- Fix (guest, render-only, config p2rooms 1 default): when P2's rooms (work+0x120) are outside
  P1's visible set [0x17B4930], the guest's draw uses the rooms reachable from P2's room (0x071C70,
  read-only) and the mask is put back after the draw ([0x17D4DA0] as the host's draw leaves it).
- VERIFIED: owner's route (right, down, right, up through a door) took P2 into room 20000000 while
  P1 stayed in 40000000: "draw mask 20000000", the guest's screen shows P2's room, 0 mismatching ticks.

### Camera item for P2 (VERIFIED by bot, Tanker w01a, 2026-12-09)
- Research (read-only, verified): CAMERA is item 21 (ctor 0x4EDF30 -> 0x4EDCC0, update 0x4EDA20); its
  zoom camera 0x668C57 is made by 0x4EE140 -> 0x57AD10 with P1's first-person camera [0x17DF6A0] and
  pad 0 (0x167D710) hard-coded, and registers in that camera's slot ([cam+0xA4], 0x57ADF1); the scope
  zooms 0x713542 / 0x717690 do the same; the viewfinder allows one instance ([0x16ECB08], 0x6E7DD0).
- Mod: mid hooks at 0x4EE18D, 0x713542, 0x717690 give the current player's first-person camera
  ([0x17DF6A0 + i*8]: entry 1 is P2's 72EF37 in slot 1) and pad (0x167D710 + i*0x28), i = 1 while
  P2's update or an adopted P2 helper runs ([0x17DF7E8] reads 0 in P2's update, not usable);
  [0x16ECB08] is a per-player global; the camera item's children (+0x38 / +0x40) are adopted.
- The owner was right that P2's camera went to P1: the item menu applies its choice one frame after
  it goes idle, when no button is held any more, and the lending (menulend) handed the idle menu back
  to P1 at once, so the choice was written into P1's state block (P2 chose CAMERA, P1 got item 21).
  The menu now stays P2's for 30 frames after P2 used it, unless P1 presses its own button.
- VERIFIED (fresh lobby load, P2 picks CAMERA in its item menu): P1 0 -> 0, P2 0 -> 21; P2's zoom
  camera 668C57 registered in slot 1 and chosen by slot 1 (the guest's view goes to the viewfinder),
  slot 0 stays on the zone camera; the viewfinder child (update 1D3A20) adopted; 0 mismatching ticks.

### Tanker look: brown wig, ninja visor closed (VERIFIED by bot, Tanker w01a, 2026-12-09)
- Owner: on the Tanker a Raiden look wears the brown wig; the ninja's visor is closed (Tanker only).
- Brown wig (research verified): item 0x24 builds a second hair actor with the hair constructor
  0xC9CC0 from rai_zura_mugen_mh_mt (0xCB92C4; already the brown 'bk' textures of bank rai_tex_mw
  0x31EAD4; the other wigs copy textures over it). The Tanker's resident r_tnk0 has none of these.
  The mod loads the evm, rai_hair_bounding (optional) and the bank (41 HD files) from r_plt0 under
  private keys (wig_prepare / wig_load, at the model's load tick and on an in-game switch) and builds
  it for P2 at the spawn (p2_make_wig: 0xC9CC0 with joints 02 0B 0C on head joint 12, owner P2's body
  holder +0x290), for the gbs / dvr looks on r_tnk*. VERIFIED: "wig: loaded into w01a", "P2 wig: ctor
  -> ..., 1 actors adopted", 0 mismatching ticks; P1's first-person view shows brown hair on P2.
- Ninja on the Tanker: P1 is Snake there (status bit 37), so P2's init took Snake's branch before the
  helmet test and never built the helmet (the earlier "built with the ninja helmet" log line was only
  about the patches). While P2 is built on the Tanker the bit-37 test at 0x52FDCD is made to test 0.
  The visor: the face actor 0x578FD0 shows +0x60 (open) unless goggles are equipped (+0x106 = 12/13:
  +0x64 closed); on r_tnk* the open piece is swapped for the closed one after its update. VERIFIED:
  helmet built after an in-game switch on the Tanker, open 0 / closed 1, screenshot with the visor
  closed.
- Fixed on the way: P2's own first-person view looked out from inside the helmet (the attached pieces,
  update 0x276530, model at +0x68, only got view 0's hide bit): they now copy P2's body hide bits
  0x3000. The 0x532F48 nop (P2 set up like P1) is only made when P1 took the Raiden branch (on the
  Tanker it rewrote the shared table 0x97F154.. from Snake's values to Raiden's under P1). The
  fingerprint reported every tick after a model switch as mismatching: P2's inert hands actor has a
  mod function as its update (a different offset per copy); it is now hashed as 0x57C440.
- Screenshot for the owner: local/shots/coop_fpv_tanker_2560x720.png (P1 aiming at the ninja P2).

### MGSHDFix compatibility (tested by bot, 2026-12-09)
- The owner's own MGSHDFix v4.0.2.763 (kept in local/disabled-mods from the original install) put in
  both test copies' plugins with the owner's settings except: save-data fix "Disable Damaged Save
  Data Fix" (it would move save files), achievement stat tracking off (writes into the save folder),
  Steam achievement unlocking disabled, update checks off, the missing-bugfix-mods warning off
  (only MGSHDFix installed). Identical files on both copies.
- Both mods load: every co-op hook installed (no "bytes differ"); MGSHDFix patched normally (its
  log warns that its asset-list features are off on SteamOS).
- Lobby LOAD GAME (Tanker w01a): 0 mismatching ticks; the Tanker deck (rain, effects whose timing
  MGSHDFix changes): about 3,300 ticks, 0 mismatching ticks. Its lifebar names show (SNAKE / SNAKE).
- The radar's map outline (walls, doors) was missing in the test copies, with and without co-op.
  CAUSE (VERIFIED, 2026-12-10): the shader compiler in the project's Proton prefixes. MGSHDFix's
  vector line fix compiles a line-to-quad geometry shader at startup (D3DCompile from
  d3dcompiler_43.dll, gs_4_0) and binds it around every non-indexed line Draw, the radar's UI pass
  included. The project prefixes only had Wine's builtin d3dcompiler_43 (vkd3d-shader based): the
  compile reports success, the shader draws nothing. The owner's Steam prefix has Microsoft's
  d3dcompiler_43 (2.5 MB; Steam's DirectX redistributable on the game's first run).
  Fix for the test copies: Microsoft's d3dcompiler_43.dll (copied from the owner's prefix) in each
  game folder and `WINEDLLOVERRIDES=...,d3dcompiler_43=n,b` (local/scripts/launch_copy.sh).
  Verified: walls drawn with MGSHDFix 4.0.2.763 and 5.0.4, 'Fix Broken PS2 Visual Effects=1'.
  Ruled out along the way: MGSHDFix version, proton-cachyos vs Proton Experimental, 720p vs 1440p,
  CBC + Demastered, the settings, the launcher arguments, the ASI loader build.
  Any player whose prefix lacks the DirectX runtime would see the same (not a co-op issue).
- Co-op with the owner's full mod set (CBC, Demastered, MGSHDFix 5.0.4, PS2 effects fix on) on
  Proton Experimental with the launcher's arguments (`-region eu -lan en -selfregion EU
  -launcherpath launcher.exe -ctrltype PS5`): lobby LOAD GAME on the Tanker, 865 ticks, 0 mismatching
  ticks, radar walls on both copies. MGSHDFix 5.x needs its config tool run once per prefix (the
  game shows "config needs to be run once" otherwise); 5.x binds a developer menu to F8, the co-op
  panel's key, but it is off by default ('Developer Menu=0').

### Camera viewfinder per screen (VERIFIED by bot, Tanker w01a, 2026-12-10)
- The viewfinder (HUD actor 0x4A3E20) builds its frame as a UI layout for view 0. The UI manager
  [0x16C9370] (update 0x126E00) writes each layout element into the chain of its view word (+0x34),
  and chain n is drawn only in view n's pass; the guest draws P2's screen as view 1. While the UI
  manager runs, P2's viewfinder elements get view 1 (and block 1's viewport the size of block 0's),
  then the words are put back. Film slots and the counter text are view-4 prims drawn on every
  screen: around each copy's draw the other player's are hidden (flags | 0x1F0).
- The item HUD suppress bits [0x17B4974] & 0x3FF are per player (swapped with P2's globals); the
  viewfinder takes slot 1's camera for P2 (8 call sites), the camera item reads P2's pad (+0xD0) and
  first-person bit (0x2000), the shutter reads P2's presses.
- Verified: P2 only (guest shows P2's viewfinder, host none), P1 only, both (each screen shows only its
  own player's); 0 mismatching ticks.

### P1 first person after any P2 removal (found and fixed, 2026-12-10)
- Symptom: after a P2 model switch (also scripted scenes, game over), P1's R1 hid P1's body but the
  view stayed on the zone camera.
- Cause: a camera actor's die (0x6B840) calls the unregister 0x80C80, which drops the camera from the
  camera table [0x1540CE0] by id (0x75480: the FIRST entry with that id is flagged dead and removed).
  P1 and P2 each own cameras with the same ids (1BF6B8 layer 2, B5BFA1 layer 4; slot 0 / slot 1) and
  P1's come first, so removing P2 killed P1's and left P2's, freed, in the table (the freed memory
  was reused when P2 was built again).
- Fix: a hook on 0x80C80 gives other cameras with the same id a placeholder id while one unregisters.
  Verified: after a model switch P1's and P2's R1 each switch only their own slot (72EF36 / 72EF37).

### More P2 looks: Olga and the Tengu soldier (VERIFIED by bot, Tanker w01a, 2026-12-10)
- Olga, Tanker (org_def_sh_mt, stage w01e), Olga, Plant outfit (org_plant_sh_mt, a13c) and the
  Tengu soldier (tng_high, w41a). Their kms headers give 23 (Olga) / 22 (Tengu) joints; the players'
  have 22. The catalogue can take the cv2 from another stage / key; with their own cv2 and with
  Raiden's they looked the same, so they use Raiden's (r_plt1, C13A4E). Load as P2 (any area),
  textured, no broken geometry; 0 mismatching ticks across switches. The owner judged them good.
- The diving-suit look (dvr) no longer gets the brown wig on the Tanker (its hood covers the hair).

### Test setup: Proton Experimental prefixes (2026-12-10)
- The owner's MGS2 runs on Proton Experimental. launch_copy.sh takes PROTON_DIR, PREFIX_TAG (e.g.
  `-exp`: local/prefix-exp, local/prefix-exp2) and GAME_ARGS. New prefixes need the named Wine
  desktop (HKCU\Software\Wine\Explorer Desktop=mgs2a / mgs2b, Desktops mgs2a=1280x720) for
  place_windows.sh and the 1280x720 render size.

### Network conditions: simulator, baseline, automatic input delay (VERIFIED by bot, 2026-12-10)
- Every packet goes through net_tx. A simulator (config simloss / simdelay / simjitter, bridge
  net.sim {loss, delay, jitter, outage}) drops, delays (worker thread, jitter reorders) or cuts this
  copy's sends; set it on both copies for both directions. Socket errors are logged once per code.
  tools/netsim_test.py runs lockstep under each condition.
- Baseline at delay 3 (12 s each): loss 10-20% costs under 0.3 s (8 inputs per packet cover it);
  30+-30 ms lag each way -> 50 ticks/s, 60+-60 ms -> 33 ticks/s (both games slow down); a 3 s outage
  freezes ~6 s and recovers; a 15 s outage freezes 10 s, then both copies continue alone (dead), out
  of step, with no message.
- Why lag slows the game: the guest needs the host's sound sample for tick T before running T, so
  the guest never runs ahead and the copies absorb only about `delay` ticks of round trip.
- Automatic input delay: the lobby pings every 250 ms while connected (PONG echoes the seq, last 16
  kept); the host picks delay = ceil(p90 / 16.7 ms) + 1, 3..15, at NEW GAME / LOAD GAME and sends it
  in the start packet (pad_[0]); the guest adopts it. Config "delay N" overrides. The co-op panel
  shows ping and delay. Verified: no lag -> 17 ms (one frame), delay 3, 60 ticks/s; 60+-60 ms ->
  200/233 ms, delay 15, 60 ticks/s, 0 stalls, 0 mismatches. Cost: input lag (15 ticks = 250 ms).
  Changed since (5c6dc55, 78959c9): this pick is now the guest's delay only (the host's own is
  `hostdelay`, default 0), and the host adapts it during play (not with an explicit "delay N"); a session's adapted value carries into later games
  when it is higher than the pick. See "Input lag" in the third round below.
- A lost LOADGO once left the guest on the title while the host started and waited for it (up to
  300 s, window frozen); it did not reproduce. Handshake packets are now traced in the log.

### Disconnects and stalls: resends, holds, session rules (VERIFIED by bot, 2026-12-10)
Plan and investigations: local/stage2_plan.md (workflow-written, read-only research).
- Need-based resends (b93a0d9): lockstep packets 'M2L2' (now 'M2L5', see the wire history in the
  third round) carry my_T / need_in / need_snd (+1) /
  flags (held, wants clock0, wants the tick-20 RNG, in epoch). Ordinary sends carry the newest 8
  inputs / samples (starting them at the peer's need left the newest ticks out under steady lag:
  60+-60 ms ran at 48 ticks/s); a held or asking peer gets an immediate reply starting at its
  need. The last two epochs are kept and answered; cleared when the epoch counter resets. One
  reader (ls_receive) every frame, datagram-sized buffer, sender passed to the lobby.
- Holds (7006edc): a tick that cannot run yet is held at the top of hooked_frame (before any
  game-memory write; the pass, ls_post_tick and ++g_frames do not run). The main loop still runs
  0x010100 / 0x00F290 / 0x00F970 on held frames (real-time, OS, Steam, sound; [0x15520F8] is
  overwritten by the fixed-time step before every real tick). Random holds (ls.holdtest) on
  either copy or both: 0 mismatches with fpsound and rng2probe. The game draws nothing on held
  frames; the mod draws the banner (below).
- Session rules (970f8c2), lobby sessions only: STATUS heartbeat 4/s with a session nonce; ends
  on 20 s silence, 120 s without progress (not an AFK timer), ~3 s "connection refused" (needs
  the socket connect()ed to the peer: Proton reports nothing on an unconnected UDP socket, but
  does on a connected one: a crashed guest ended the host after 3.2 s), BYE on quit / title /
  timeout. The end: lockstep and roles cleared, P2 removed, both continue solo, the guest with
  saving refused until the title. Notices (bridge, log, window title, the banner) and the menu notice ("PLAYER 2 IS IN THE ITEM MENU").
- Hold banner (0df364c): on held frames with a notice, each copy copies the back buffer of the
  game's swapchain ([[0x13D5280]+0x2B0]), draws an amber band across the middle (dimmed strip,
  notice line, reason + countdown line in the mod's own 5x7 glyphs) and calls Present(1, 0) about
  every 250 ms; the next normal frame presents the game's own picture again. No new code hook (the
  present hook site 0x42A98 is one of MGSHDFix's patterns). Config holdbanner 0/1 (default 1),
  bridge session.banner, ls.state banner {on, state, presents, fails}. VERIFIED by screenshot
  (session_test.py banner / banneroff): "WAITING FOR PLAYER 2 / NO SIGNAL - 19 S" on the host,
  "WAITING FOR THE HOST" on the guest, gone on the next frames; holdtest with the banner on:
  0 mismatches.
- Not done yet: a saving check after a game-over CONTINUE in the guest's solo game.

### Rejoin after a drop (VERIFIED by bot, two copies, Plant w14a, 2026-12-10)
Plan: local/rejoin_plan.md (workflow-written). Mod commit bcc67b7, coop.cpp "rejoin after a dropped
session". Owner's decision: the guest keeps playing solo in the host's world and can rejoin.
- Lobby protocol 5: LP_RJPROBE (guest, old session nonce, request id), LP_RJSTATE (host: ready /
  no save / busy / title, request state, seconds left), LP_RJGO (host's accept: new nonce, delay).
  Handled before lobby_handle's state-0 gate; lobby states 1..3 are not reused in game (late BYEs
  of the old session would end them). A reader (rejoin_pump) runs from session_tick while no
  session is up, since nothing else reads the socket after session_end.
- Guest: probes every 2 s while g_nosave (the host's world); "HOST IS BACK - PRESS F8 (OR
  L1+R1+SELECT) TO REJOIN" for 10 s; asking shows a countdown. Host: "PLAYER 2 WANTS TO REJOIN -
  F8 OR L1+R1+SELECT: ACCEPT" / "(YOU RESTART FROM THE SAVE YOU LOADED)"; requests expire after
  30 s. Keys act at the next frame start (a flag from the pad hook); Select is stripped while the
  combination is offered and until released.
- Accept: a new session (nonce, roles, delay from fresh round trips), co-op paused, then the
  existing resync unchanged (SYNCREQ, BLOB, LOADGO, restart, ACK, host restart); epoch bases
  1000, 2000, ... above every epoch either copy has seen. Failures (no save, transfer, 15 s
  without the guest's answer, 60 s unable to restart, 180 s overall, a second drop) end with
  "REJOIN FAILED: ..." and both go back to probing / listening.
- Restart is refused while saving, paused or in a menu (the pause mask [0x17DBC7C] & ~0x20, pad 0
  flags [0x167D734] & 0x103), during loads and scenes; it waits instead.
- The host restarts from its newest save: the one it loaded, or a later one it made (see "Keeping
  the host's newest save" below). Its prompt says "(YOU RESTART FROM YOUR LATEST SAVE)".
- Resync fixes found on the way: sync_restart now clears g_ls_dead (a lobby session ended right
  after a resync restart; the resync was verified before the session rules existed); the host
  restarts from the body it sent; a repeated LOADGO is acknowledged again.
- Elapsed-time checks: a stamp taken from a later GetTickCount64 in the same frame made
  `now - stamp` underflow and ended the just-begun session as NO SIGNAL; fixed.
- Tests (session_test.py): rejoin (bridge, F8 key, pad combination), rejoin-twice (base 2000),
  rejoin-drop2, rejoin-expire, rejoin-half: all PASS, 0 mismatches; F8 resync after sync.force on
  the host inside a lobby session: PASS. rejoin-nosave (needs a NEW GAME session) not run.

### Keeping the host's newest save (VERIFIED by bot, two copies, Plant w14a, savedry, 2026-12-10)
- Read from the code dump (the .text dump of a running copy; no live disassembly needed):
  - the save screen actor (0xCF5D0) encodes the checkpoint into its own 0x72A6-byte body at
    actor+0x35C0 with 0xDB300(body, slot, mode = [actor+0x35B8]), then asks the card manager
    ([0x1698EE0]) to write it with 0xF7B70 (its only caller): manager +0x190 = body, +0x198 =
    0x72A6, +0x13C = slot, +0x19C = 16-byte header, +0x140 = 0 (step);
  - the op 8 handler 0xFB450 steps through the write: step 11 CRCs (0xFC060) and encrypts the
    body in place (0xF8D40, the inverse of 0xF8DA0; both pure, key string 0x733790) and writes the
    file; step 12 decrypts it back (0xF8DA0) when the write ends, ok or not; step 13 (0xFB6DD)
    updates the manager's in-memory directory (date bytes at +0x1818 + slot*6, header at +0x1430 +
    slot*20, slot bits 3 in the bitmap +0x1420) and returns 1. No file I/O in step 13;
  - the load screen decodes the same layout: 0xDA8B0(actor+0x35C0, [actor+0x35B8]) (0xD9FF7).
- So at step 0 the body is plain, complete and in 0xDA8B0's form, its mode 8 bytes before it.
  hooked_sv8 copies it there (also under "savedry 1", where the real handler never runs) after
  checking the markers 0xDA8B0 checks first (+0x1598 0xAA, +0x1599 version [0x17D51CC], +0x159D
  0x55), and keeps it as g_last_save (source "saved") when the op hands result 1 to the game. Not
  on a guest or after a dropped session (g_nosave). Config `savekeep 0` turns it off.
- Effects: a resync (F8) and a rejoin restart from the newest save; a NEW GAME session becomes
  rejoinable once the host saves (guest text "THE HOST MUST SAVE OR LOAD A GAME" until then).
- VERIFIED: two dry-run saves on Rose's frequency (07 NEW DATA) were kept (29350 bytes, mode 0,
  the load's mode); the save counter at [[0x949340]+0x136] (the save screen raises it before
  encoding) went 2 -> 3 -> 4; a forced resync and then a full drop + rejoin (session_test.py
  rejoin: PASS) came back with 4 on both copies (the loaded save has 2); no new mismatching ticks;
  the save folders of both copies unchanged.
- A held host result (save_handler) is now handed over as soon as the host's lockstep pauses, and a
  held result of another epoch or op is dropped (found by a review): before, it could outlive the
  pause and answer a later request without a write, and that unwritten body would have been kept.
- Final build re-checked: one dry-run save kept (counter 2 -> 3), then a drop and a rejoin by F8 on
  both copies: both back on counter 3, 0 new mismatching ticks. A rejoin asked while the host is
  still in a codec waits ("PLAYER 2 IS STILL LEAVING": P2's removal waits for the codec to end),
  then goes ahead once it is closed.
- NOT run: rejoin-nosave (a NEW GAME session, then a save, then a rejoin).

### Save list hang on a copy that did not write (found and fixed, 2026-12-10)
- The save list (0xCE3BE: page search 0xCE3F0..0xCE41A calling 0xCF9D0) puts its cursor on the last
  slot used, [0x17DBCF4] (slot; [0x17DBCF6] card; 0x8000 none), and searches for it page by page
  in the manager's slot bitmap (+0x1420, 2 bits per slot, test 0xFAAA0). If that slot is not in
  the bitmap the search never ends: the game thread spins inside one frame, nothing is drawn, the
  bridges on the game thread stop answering.
- Only the real handler's step 13 adds a new slot to the bitmap, but the save screen sets the last
  slot (0xD05F7) on every copy that got result 1. So a guest (it never writes) hung the next time
  the save list opened after the host saved to a slot the guest's card does not have; a dry-run
  host too. Seen live: both copies froze after a second SAVE in a Rose call (sampled with
  perf_event_open: both threads in 0xCFA30..0xCFA4C / 0xFAAA0 / 0xF6760).
- Fix (last_slot_guard, every frame): for 600 frames after an op 8 result 1 that did not come from
  a real write on this copy, if the last slot is not in the bitmap it is set back to none, as the
  mod already did after the guest's loads. Not on the title: there the bitmap is not read yet and
  a host's real last slot must stay (a first version without the window reset it). VERIFIED: the
  guard fired on both copies about 3 s after each save, the save list then opened four more times
  without a hang.
- Seen on the way (not fixed): opening the codec and its memory list gave one mismatching tick
  each, in the sound fingerprint only (the host played a menu sound on that tick that the guest did
  not); every other part matched.

### Stale model entry after P2's removal (found and fixed, 2026-12-10)
- The model list at 0x17B4C40 ({+0 capacity 0x300, +4 count, +8 array at 0x17B4DA0}, set up by
  0x0895C0) is walked by the draw command 0x099EB0 (command table 0x9481C0, type 3), which reads
  [entry+0x48]+4 and copies matrices from each entry.
- P2's first-person hands actor (update 0x57C440, ctor 0x57D3D0, die 0x57D3B0) is left inert when P2
  is removed mid-area (removing it crashed at 0x0A8810). Its die is the only thing that releases its
  model: 0x57D3B0 calls 0x67DF10(actor+0x60) (releases the objects at +0x60 / +0x68 / +0x90; the model
  entry is the object right after the 0x280-byte actor), then clears [0x17DF698] (live: not P2's
  hands). The entry outlived the actor; after the next area change it was first in the list, and
  when new objects reused the memory the draw crashed (0x09A05B on the host, 0x09AFF7 on the guest,
  at P2's first frame after a rejoin restart). Affects any P2 removal followed by an area change.
- Fix: release the model (0x67DF10 on +0x60) when the hands are made inert. Checked: a drop now
  removes all 17 of P2's entries (16 before).

### Nikita for P2 (built 2026-12-10; run in the game: see Item checks per player)
Observed (own disassembly, not seen in the game):
- Launcher fire 0x4B8ED9: start point from P1's first-person camera [0x17DF6A0] (entry 0 hard-coded),
  direction from [0x17B4950] (per player), missile 0x4EBC20(matrix, owner control, 3, index =
  launcher +0x184 = [0x17DF7E8] at the launcher ctor 0x4B96D3).
- Missile: 0x5F0 bytes, update 0x4EA050, die 0x4EB0E0, init 0x4EB1D0, not linked as a child. The
  index +0x5A0 selects per-player arrays ([0x17DF7E4 + i*4] state 1/2/3/4, [0x15401A0 + i*16]) and
  per-view things (slot flag 0x80BB0(i), slot eye / chosen camera 0x80E60 / 0x80E90, hide bit 0x1000
  << i, view room [0x17B4910 + i*4]). Camera 0x6BAF0(0x167507, slot [0x17DF7E8], 2, 0), one per slot
  (0x75560 matches id and slot). Pad pointer +0x598 = 0x167D710 + i*0x28; the steering 0x4EAED0
  reads pad 0's bytes +0x14 / +0x15 hard-coded (0x4EAEFB, 0x4EAF2F).
- Globals: pointer [0x16E8950] (only reader 0x4EB1A0), fuel max / left [0x17DF7E0] / [0x17DF7E2],
  position [0x16E9990] (written only by the missile), [0x17DF7D0] bit 0x4 flying (player reads it at
  0x5162E9), room set calls on [0x17DF7D8] (0x71B50 / 0x71BD0 / 0x71C40 / 0x71C10).
- The throttle 0x4EBD50 also reads PC input actions 2 / 3 (0xAB850, table 0x167D448), which is not
  in the lockstep input. INFERENCE: mouse; a determinism risk for P1's missile too (handled since
  10ec592 / 4fa612a: see "Nikita and Stinger per player" and "Shared mouse look" below).
Changed (mgs2coop, coop.cpp "Nikita" section): for P2 the index is 0 (P2's swapped state slot),
the per-view sites use 1, the camera goes in slot 1, the pad pointer is pad 1 and the sticks are pad
1's; P2's room set calls are skipped (the guest's draw follows the missile's rooms); actions 2 / 3
read 0 for P2's missile; the missile is adopted as P2's helper. Per player: [0x16E8950],
[0x17DF7E2], [0x16E9990], [0x17DF7D0] & 0x104.
Unknown / not done: whether +0x14 / +0x15 are the left or the right stick; enemies and gimmicks
(0x5B6689, 0x3A87B8, 0x43DA05) only see P1's missile; the weapon box fuel gauge (0x4F9C38) shows
P1's fuel only; with camtwin 0 nothing shows P2's missile camera. Test: items_test.py nikita.
Update (10ec592, 2026-12-11): actions 2 / 3 of each missile now come from its owner's captured
mouse (no longer 0 for P2); the camera / Cypher updates 0x3A8720 / 0x3AADF0 (0x3A87B8 is the
camera update's own missile test) and the guard
types 0x456FC0 / 0x45A700 notice P2's missile; P2's missile HUD is adopted and reads P2's fuel
word. 0x5B6689 and 0x43DA05 still see P1's missile only. Details in the third round below.

### Chat and quick chat (built 2026-12-10, VERIFIED by bot with tools/chat_test.py)
Lobby sessions only (mod/src/coop.cpp "chat between the players"; config-mode lockstep has none).
- Messages: lobby packets LP_CHAT / LP_CHATACK (lobby protocol 4): message number, session nonce,
  sender (1 / 2), kind (typed / preset), preset index and sound slot, text (at most 40 characters,
  A-Z 0-9 space . , ! ? ' - : / + ( ), uppercase). Resent every 200 ms until acknowledged (for as
  long as the session can live, g_to_silence), repeats dropped. Shown on both screens (the sender's
  at once) in the top-left corner under the life bar, y 60..108: the last 4 lines, "P1:" cyan /
  "P2:" yellow, 8 s each, fading over the last 2 s (a line whose alpha reaches 0 is skipped: the
  glyph writer 0x77C2A draws alpha 0 as 0x80, opaque); the box at y 124. The log is cleared per
  session. A line is skipped when the text buffer has no room for it (end [0x1541140]).
  Mod state and render-pass text only: nothing in the simulation.
- Keyboard reach (own disassembly): every read of the key array 0x167D8D0 is in the pad code
  0x0AD000..0x0AEA00. The keyboard handler 0x0AE160 builds a pad report from 21 bindings at 0x949800
  ({action, key, key}, lookup 0x0AD070; defaults copied from 0x949698 by 0x0AD5E0, the launcher's
  settings 0x37.. read by 0x0AD300) plus fixed keys (Enter, Backspace, 1, 2, shift, mouse buttons).
  The "PC actions" (0x0AB850, table 0x167D448, 90 callers) read the mouse object 0x167D3D0, not keys.
  So keys reach the game only through the direct pad that lockstep captures, except the handler's
  own state between frames in 0x167D8B0: toggles bit 1 (0x0AE419, action 0xE, when [0x167D8B8]&2)
  and bit 0 (0x0AE6AB, action 0x15, when [0x167D8B8]&1), and bit 4 = action 9 held (0x0AE72A),
  which 0xAD1B0 returns to 0x522250 outside the pad code (on each copy from its own keyboard; not
  chat-specific). While the box is open or releasing, chat_input puts bits 0, 1, 4 back as they
  were when it opened. The handler also reads shift with GetAsyncKeyState (0x722718 at
  0x0AE25B / 0x0AE29E). The default bindings
  were not read (no running game, the exe's .data was not opened); the mod reads the live table.
- Free text: the chat key opens a box while lockstep runs (not in cutscenes: nothing is captured
  there). A load between epochs keeps it open (input neutral again when the next epoch starts); it
  closes with its draft kept and a toast "CHAT CLOSED (DRAFT KEPT)" only when co-op stops for the
  session. Chat key: config "chatkey VK", else the first of T, Y, F7, F6 that the bindings and the
  fixed keys do not use (searched and logged once per session with the whole binding table,
  chat.state key / bindings; none free: toast "CHAT: NO FREE KEY (SET CHATKEY)"). Enter sends, Esc
  cancels, Backspace (repeats when held). Typing is read every frame from session_tick (held frames
  too) and before the capture. While the box is open, and after it closes until no key is held
  (10 s at most), the typing player's captured input (ls_pads, before scheduling and sending) is
  neutral: both copies run a standing player with no new button. Buttons held when the box opened
  stay held until let go (so opening it makes no release edge: a held Square does not fire, a held
  R2 does not equip). No game memory is written on one copy.
- Quick chat: modifier + d-pad. Modifier R3 (0x400, config "chatmod <hex mask>", 0 = off). While
  it is held, it and the d-pad bits leave the captured input; a direction the d-pad made is reset
  (parser 0x0AC520: d-pad bits first, else the left stick with +0x12 bit 4), so while a d-pad
  direction is held the player stands (the parser ignores the stick then); stick walking without
  the d-pad is unchanged. D-pad bits held under the modifier stay removed until released, also when
  the modifier is let go first. A d-pad press (not a stick push) sends, at most every 600 ms; a
  press one tick before the modifier counts too (that one tick has already gone into lockstep).
  Presets: up FOLLOW ME, right OK, down WAIT, left ENEMY HERE. Config per preset:
  `chatpreset <up|right|down|left> <sound id or -> <TEXT>`, e.g. `chatpreset right - NEED AMMO`.
  Why R3: Select is the codec, L1 / R1 / L2 / R2 / face buttons and Start act in game, the guest's
  Select + R1/L1 switches P2's model and L1+R1+Select asks for the host's save; no read of 0x400 /
  0x200 on the pad globals or after the player's pad pointer (work+0xD00) was found (a search, not
  proof: if R3 does something, set chatmod). R3 (right thumb) + d-pad (left thumb) is one hand each
  on a Steam Deck. Pressure bytes are left as they are.
- Sound slots: carried in the message, not played. Safe way (not built): put the preset into the
  lockstep input (a spare byte of the captured entry) so both copies see it on the same tick, and
  start the sound at the same point of that tick on both (ls_pre_tick) with sound sync on (the host's
  sample then carries it; 0x05D740's start bits are mirrored); short one-shot effects only, no
  streams. The game's own sound start function is not located in this exe yet.
- Bridge: chat.send {text} or {preset 0..3}; chat.state (read-only: open, draft, key, bindings,
  log, counters neutralTicks / stripTicks / quickSent, presets). Test: tools/chat_test.py (both
  copies in a session with lockstep: bridge both ways, the host's box typed with win.key while Left
  is held, P1 must not move, then Esc; the guest's R3 + up via pad.raw; mismatches must not rise).
- Not known: whether the font draws , ! ? (cells exist for 0x20..0x7F; only uppercase, digits and
  : . / ( ) ' + - % > < _ have been seen on screen) and whether y 60..124 is clear of the HUD (life bar, O2 gauge);
  non-US keyboard layouts give other punctuation (letters and digits are fine).

### Item checks per player (VERIFIED by bot, Plant w14a, two copies, MGSHDFix 5.0.4, 2026-12-10)
Tools: ls.give / ls.equip (applied on the same lockstep tick on both copies), tools/items_test.py.
- Rations heal only their user (P2 revived by its ration; P1's count unchanged). D.MIC first
  person on the wearer's screen for both players.
- NVG, thermal filter / HUD, PSG-1 scope and Stinger first person: on the wearer's screen only,
  for P1 and for P2 (P2's had been drawn on the host's screen: HUD camera lookups hard-coded
  slot 0, view-0 layouts; fixed by slot redirects, the UI-manager relabel and per-screen
  hiding). Thermal heat silhouettes: only on the wearer's screen (MGSHDFix's thermal shading
  reads [0x15521CC] bit 0 when the draw commands run, 0x86090; the mod holds the per-screen
  bit there too).
- Nikita: P2's missile launches (the Nikita action's state slot for pad 1 was the player index
  [0x17DF7E8]; fixed), flies with P2's pad and camera slot 1, both players' missiles at once,
  player indexes intact, 0 mismatching ticks.
- BDU: equips for both; by the code only the wearer's body changes (not checked on screen).
- HF blade: not buildable on the Plant saves even with its models loaded (ls.gearload):
  weapon table entry 13 is filled only by the stage's blade plugin 0x519D30 (later stages).
  Needs a save from those stages.
- MGSHDFix compatibility rule: no co-op hook may change code bytes MGSHDFix pattern-scans (a
  hook at 0x4B8EE0 broke its GM_CameraDir scan and crashed both copies at start-up). New hook
  sites are checked against all its patterns with a scratch checker (not part of the mod).
- Known, not fixed (as of 2026-12-10): the Nikita throttle reads a PC input table outside lockstep
  (0x167D448); guards notice only P1's missile; the Stinger lock target [0x17DF6D0] and [0x17B4974]
  bit 0x8000 are shared. Fixed since (10ec592, 4fa612a): the throttle, the missile notice (two guard
  types and the cameras), the Stinger lock target. [0x17B4974] bit 0x8000 (hide all) stays shared.

### Open
- Lobby: showing the guest's name / ping; a disconnect in game.
- On the guest, in-engine cutscenes without scripted input (camera-only events) still show P2's own
  zone camera; scripted-walk scenes are handled by `scenehold`. (Since 02a736c a scripted camera on
  layers 0..5 also reaches P2's slot while P2 shares P1's scene: rooms, distance, no exit wait.)
- After an in-game resync, effect particles can run a tick apart (cosmetic; see the world check
  section). INFERENCE: rng2actor (third round) reseeds every actor from shared values, which should
  end this too; not tested after a resync.
- Input-driven cutscene sequences (stale input from an unfocused window
  on separate PCs, scripted one-frame presses); a menu/codec prompt advanced by either player.
- The door route bot failed once ("still in w12a"); timing-sensitive. Watch. Since 3dab3d8
  plant_door_route.py prints "FAILED: still in w12a" in every w12a roof run, while both copies reach
  w12b and the door test that follows passed in the 7 roof runs on 7aaa1e3 (on 3dab3d8 it failed,
  with the codec desync readwait fixed); not looked into.

## Third round: per-player weapons, input lag, P2 parity, P2's camera, Boss Survival (2026-12-11/12)

Mod commits 10ec592 .. 6c87863 (everything after 6247b64). All code is in `mod/src/coop.cpp`; test
tools in `mod/tools`. The research plans and run logs behind this section are workflow scratch
notes (not in the repo), and so are pickup_text_test.py and the *_chain run scripts named below
(nik_chain, pickup_chain, roof_chain, cam_chain, guard_chain, mouse_chain, boss_chain, bossfix2).
Every new simulation feature is a shared setting (the host's value wins). Those with hooks of their
own also have a bit in the sim hook mask (cammissile, sensornear, claymorep2, boxp2, p2ckpt,
p2splash, doorledger, p2lift, irbeamp2, readwait, mouselook, rng2level, rng2actor): a copy where the
hook did not install turns the feature off on both copies (as for radarscreens). nikmouse,
guardmissile, p2unlink, pickupbox, p2hang, p2ladder, scenecam, scenenear, camguard, p2guard,
spawnplace and hostdelay have no bit (no hook of their own, or they ride on another feature's
hooks). Display-only features are per copy and need no agreement.
Status words below: VERIFIED by bot = run live on two copies on one PC; BUILT = compiled and
deployed, at most seen installing its hooks, the feature's own case not run in the game. Several
commit messages say "Built, not yet run in game"; the runs listed here came after those commits.

### Status per feature (2026-12-12, 12:15)
| Feature | Settings | Status |
|---|---|---|
| Nikita throttle by mouse, guards / cameras see P2's missile, Stinger per player, missile HUD per screen | nikmouse, guardmissile, cammissile | VERIFIED by bot (items_test 189/201, 0 mismatches; later 150/150 + 32/32 on 4fa612a); the mouse throttle itself not confirmed live (a poked mouse did not change it) |
| Host input delay 0 | hostdelay | VERIFIED by bot (lag_test, one PC) |
| Adaptive guest delay | adaptdelay, adaptmin/max/lo | VERIFIED by bot (forced and simulated lag) |
| Surveillance cameras and Cyphers see the chosen player | sensornear | Cypher VERIFIED by bot (w23a); camera: chosen player switches, a sighting of P2 not seen |
| Claymores react to P2 | claymorep2 | BUILT (hook installs on both copies), not exercised |
| place_player (teleports keep the floor) | (always) | VERIFIED by bot (ls.place in w12b / w23a / w14a, look switches) |
| P2 parity sweep | p2unlink, boxp2, pickupbox, p2ckpt, p2hang, p2ladder, p2splash, doorledger, p2lift | BUILT; hooks install on both copies, regression part 2 passes (part 4 on 3dab3d8 hit the codec desync that readwait then fixed); the individual cases not run |
| Pickup text per screen | pickupscreens | VERIFIED by bot (pickup_text_test 16/16) |
| Semtex IR beams for P2 / per screen | irbeamp2, irbeamscreens | BUILT only (no save reaches a beam) |
| Codec open waits for its read | readwait | VERIFIED by bot: 7 w12a roof runs, 0 desyncs (the race did not occur in them) |
| View-0-only effects on P2's screen | fxscreens | BUILT; runs on the guest, folded nothing in the w14a run; not checked on screen |
| P2's camera fixes | scenecam, scenenear, camguard, camviewnet | VERIFIED by bot for the w14a elevator and the w15a exit; camguard / camviewnet never had to act |
| Look-switch respawn, out-of-world guard | p2guard, spawnplace | VERIFIED by bot (switches at a wall, 15-min soak); a guard repair never triggered |
| Shared mouse look | mouselook | Partly VERIFIED by bot (poked x turns the owner on both copies); no real mouse used |
| Boss Survival co-op start, per-fight loadout | lobby proto 8 | VERIFIED by bot for fight 0 (Raiden, Snake); later fights and retry not run |
| Boss fight desyncs: stream first fill, rng2level, rng2actor | readwait, rng2level, rng2actor | VERIFIED by bot: 12 of 12 w00b runs of 4000 ticks, 0 mismatches (rng2probe / fpsound on; not run with both off) |

A full regression (parts 1-4) and a 45-minute soak on 6c87863 were started at 12:16; their result
is not in these notes.

### Wire format and protocol history
- Lockstep packet magic: 'M2L2' need fields (b93a0d9); 'M2L3' need_in sent as tick + 1 (tick 0 can
  be needed with host delay 0) and delay1 (each side's own delay) (5c6dc55); 'M2L4' gd0_1 (the guest
  delay the epoch starts with), dl_seq / dl_epoch / dl_tick / dl_value (a delay change) and gpass1
  (the guest's mean pass cost) (78959c9); 'M2L5' input entry bytes 0xA..0xF carry the mouse block
  (4fa612a). The entry stays kIn = 0x24 bytes (bytes 2..3 quick-chat sound, 8..9 look pick).
- Lobby protocol: 6 through 'M2L3' and 'M2L4' (the build hash kept those builds apart); 7 =
  lockstep 'M2L5' and the "mouselook" setting (4fa612a); 8 = LP_NEWGAME pad_[1]
  is the start kind (0 story, 1 Boss Survival) (b7a920c). A peer with another protocol gets a clear
  REJECT ("PROTOCOL a VS b"); the build hash already forces the same build.

### Nikita and Stinger per player (VERIFIED by bot, Plant w14a, 2026-12-11)
Mod commit 10ec592; test tools/items_test.py.
- Nikita throttle: the missile's speed term reads PC actions 2 / 3 (mouse X right / left through
  0xAB850, scaled by this PC's sensitivity 0xAB750) at 0x4EBEB2 / 0x4EBEC8 / 0x4EBFAA. It now comes
  from the owner's captured mouse (since 4fa612a the shared mouse block, below); P1's missile had
  changed speed on one copy only. `nikmouse` (default 1).
- Guards notice P2's missile: only the guard types 0x456FC0 / 0x45A700 reach the missile reaction
  0x4777D0 (test [0x17DF7E4] == 1 and [0x16E9990] within 1500 at 0x4752F5 / 0x475312). A guard
  update runs with P2's two values exchanged in when only P2's missile flies, or P2's is nearer; a
  guard watching P2's missile keeps that owner (per guard, in the fingerprint). `guardmissile`.
- Cameras notice P2's missile: right after their own P1 test (mid hooks 0x3A880A / 0x3AAEE1 in
  0x3A8720 / 0x3AADF0) the same cone / ray test runs on P2's missile. `cammissile`.
- Stinger per player: the lock target [0x17DF6D0], the spawn gate / count [0x16E83F0] / [0x16E83F4]
  and weapon bits 0x1 / 0x200 of [0x17DF7D0] are per player; P2's missile is adopted at its init
  call 0x4AB3D2; the fire test 0x51F1A4 reads P2's own first-person body bit (P2's Stinger had
  never fired); a boss part locked by either player takes the locked path (0x3C6E1E).
- The Nikita missile-view HUD (0x4F8DF0) draws on its owner's screen with its owner's camera.
- Fingerprint: missile positions and the guards' missile owners.
- VERIFIED: 189 of 201 checks, 0 mismatches; the failures were the test sampling Stinger missiles
  that hit the corridor walls within a few frames. Re-run on 4fa612a (nik_chain): 150/150 and 32/32
  checks, 0 mismatches; the throttle word (missile +0x6A, INFERENCE) did not change under a poked
  mouse, so the throttle path itself is not confirmed live.
- Not covered: 0x5B6689 and 0x43DA05 (other missile watchers) still see P1's only.

### Input lag: host delay 0, adaptive guest delay (VERIFIED by bot, one PC, 2026-12-11)
Mod commits 5c6dc55 and 78959c9; test tools/lag_test.py (--steps / --phases / --adapt).
- Host delay 0: the guest already waits for the host's tick-T sound sample, which goes out in the
  same packet as the host's tick-T input, so the host needs no input delay. `hostdelay` (shared,
  default 0, 0..30); the guest's delay (`delay`, the lobby's automatic pick) stays >= 1, so neither
  side waits on the other in a cycle. Saves / warps are scheduled at T + max(delays) + 3.
- Measured (one PC): the host's own presses 50 -> 0 ms; the host's presses seen on the guest 79 ->
  27 ms; the guest unchanged. With 30+-10 ms simulated latency 85 -> 0 and 127 -> 45 ms. 0
  mismatches; rejoin PASS.
- Adaptive guest delay (host decides): it watches the guest's input slack and announces a new guest
  delay for a future tick in every lockstep packet; both copies switch at that tick. The guest settles
  the change before it sends: a raise repeats its last input (one-shot fields cleared) into the new
  ticks, a lowering carries a capture and merges it into the next (presses kept). Raises jump to the
  delay that covers the measured lateness (slack p5 and the hold-limited tick rate), at most 7 at a
  time; a slow guest (its own pass cost, gpass1) stops raises without lowering; lowerings need 10 s
  without a hold, come at least 20 s after the last raise and step by the headroom (1..4). The
  session's adapted value carries into later epochs and games. Config `adaptdelay 0|1` (default 1;
  off with an explicit `delay N`), `adaptmin` / `adaptmax` (1..15, defaults 1 / 15), `adaptlo MS`
  (default 25); bridge ls.adapt / ls.delay / ls.lat.
- VERIFIED: forced 3->7->...->1->5->1->3 and 3->14->3->10->2 with presses on the transitions:
  identical histories, 0 unmatched presses, 0 mismatches (also with 30+-10 ms and 10 % loss).
  60+-60 ms switched on mid-game: back to 60 ticks/s in about 7 s (delay 3 -> 15); cleared: lowered
  15 -> 9 in 20 s; 0 mismatches throughout. Not tested: two PCs over a real network.

### Surveillance cameras and Cyphers see the chosen player (Cypher VERIFIED by bot, 2026-12-11)
Mod commit 945c513 (`sensornear`, default 1); tools plant_cypher_route.py, plant_bridge_route.py.
- The camera update 0x3A8720 and the Cypher update 0x3AADF0 saw only P1 (vision 0x3A6910). They now
  run with the chosen player's view, as the guards' exchange does: cone 0x3A6F40, ray 0xBB720, the
  nearer eye; the stealth / still-box / hidden gates as in 0x3A6910. Their seen bits are in the
  fingerprint.
- VERIFIED by bot (w12b door F2C63A -> w23a): P2 placed in front of a Cypher: "P2 chosen, sees the
  player", alert 0 -> 1 on both copies, 0 mismatches. A surveillance camera on the route switched
  to "P2 chosen" when P2 was placed nearer; a camera sighting of P2 was not provoked.
- Found on the way: diag.shared / diag.p1update changed the update's path on the copy that ran them
  (a one-sided diagnostic desynced the copies); now they only observe. State-writing test RPCs
  (p2.poke, p2.view other than 0, p2.swapextra, mem.w32) are refused while lockstep runs.

### Claymores react to P2 (BUILT, not exercised)
Mod commit 945c513 (`claymorep2`, default 1). The claymore contact test (mid hook 0x4B7E4D) treats
the other player's control like P1's. Before, P2's contact never matched the live control, so it
always took the "anything else" path (ray, then trigger); now P2 gets the player's own rules too
(ignored while [[0x949340]+0x102] != 0 or status & 0x2000, INFERRED crawling), from the code. The
hook installs on both copies; no run has set one off.

### place_player: teleports keep the floor (VERIFIED by bot, 2026-12-11)
Mod commit 945c513. ls.place and the team relay's P1 placement wrote only +0x60 / +0x620 / +0x630.
The player's collision map bits (work+0x124), area code (+0x12C) and map id (+0x120 / +0x128) stayed
those of the old spot, so the floor and wall queries (0x72710 / 0xB8C80) searched the old map and a
spot in another map had no floor (w14a, P1: map 0 area 42 -> map 1 area 4: fell for ever).
place_player reruns the spawn's map lookup 0x738C0 for the new spot (it reads only the stage's
collision data, the map table 0x1540220 and the position; [0x17B4944] is put back), sets +0x9C to
y - +0x98 (the control update rebuilds y from them, 0x73244, so a placed y was lost), and clears the
link area +0x158. It refuses when collision is not loaded or no map is in the loaded mask
[0x168839C]. VERIFIED: "place: P1 / P2 at ... map bits ..." on both copies in the Cypher and w14a
runs, 0 mismatches.

### P2 parity sweep (BUILT; hooks install, regression part 2 passes, the cases not run)
Mod commit 74e2a54. Static research plan ranked the gaps; each fix is a shared setting, default 1.
- p2unlink: a guard held or dragged by P2 keeps a pointer into P2's work (guard X+0x110 = P2 work
  +0xA10; read without a null test at 0x164EEB, written at 0x165C4B). When P2 is removed (scene hold,
  look switch, disconnect) or dies, the guard's link is first pointed at a dummy record holding
  P2's last position and facing, then the game's own release 0x5351E0 runs. Before: use after free.
- boxp2: a guard lifting a box ran the lift actor (ctor 0x4DA400, only caller 0x196F06 in the guard
  update) with P1's globals: P1 lost its box and P2's lifted bit 51 of [0x1552098] stayed set. The
  box statics 0x16E85A0 (0x50), 0x17DF638, 0x17DF678 are per player now, and a lift aimed at P2 runs
  with P2's globals (a failed init too) and is adopted as P2's helper.
- pickupbox: the pickup (update 0x2B7190) is given to the player who passes the game's own box test
  (half sizes 0x96AA50 / 54 / 58, item y + bob +0xE4): P2 when P2 passes it and P1 does not, or both
  pass and P2 is nearer (a tie stays P1's); pickupbox 0 is the old distance rule. Before:
  a nearer P2 outside the box stalled an item P1 stood in.
- p2ckpt: checkpoint commits 0xA61A0 made while P2's globals are in (dog tags picked up by P2) wrote
  P2's per-player bytes into P1's checkpoint [0x949328]; those bytes now go to P2's own checkpoint.
- p2hang: P2 hangs from railings, ledges and pipes. Such a trap (on the player's name; only queries,
  0x516830 / 0x516930 / 0x5167B0 / 0x516670, the camera, pure math, and mesg 0 / 2 / 4 / 0xE to the
  player) runs as a P2 action run with P2's globals, the self-trap machinery without an allow table.
  0x516720 joined the pure queries. INFERRED: P2's hang states after the start.
- p2ladder (Tanker w00c, w04a-c): 0x549AA0 and mesg 7 / 8 are action items too, the ladder statics
  0x16E9390..0x16E93FB are per player, so P2's climb starts with P2's work. The climb sets the shared
  menu word [0x1540050] |= 3 (INFERRED: blocks P1's weapon / item menus while P2 climbs, the same on
  both copies); a P2
  removed mid-climb has those bits cleared. INFERRED: the climb after the start.
- p2splash: the water splash / noise actor 0x2D0F00 walks the control registry 0x17B3D00; P2 is
  listed for its call, as for the shadow manager.
- doorledger: card doors re-check the card level (0x74A10(0x12) >= door+0xF4, or flag 0x20) at
  enter and leave; P2's ledger records whether its enter counted, so a level change or lock while P2
  is inside no longer drives the count to -1 or leaves a door open but solid.
- p2lift: the shell core elevator's doors (0x55608C) are held for P2, and its departure (close state
  0x5568E4) waits while P1 is in the car and a live P2 is not; the Strut lift D90540 (0x1FFF09) does
  not start while P2 is not on board at the lift's level. Not done: P2 alone cannot start the Strut
  lift or call the elevator.
- Seen live (pickup_chain, w14a): every hook installed on both copies (mask 0x1FFF), pickups taken by
  P2 counted, regression part 2 50/50. Part 4 (w12a roof) in the same chain desynced at the codec
  open (the race readwait fixed, below), so it does not count for the sweep. None of the cases above
  was set up in the game.

### Pickup text per screen (VERIFIED by bot, Plant w14a, 2026-12-11)
Mod commit 3dab3d8 (`pickupscreens`, display only, each copy its own, default 1).
- The pickup label 0x2B9DE0 projects the item with view block 0 (0x7BD30 at 0x2B9E34), P1's camera on
  both copies, so on the guest the text sat where the item is in P1's shot. While the guest draws P2's
  camera the label uses block 1 (P2's camera this tick) times D = inverse(block 1) * block 0, kept at
  each P2 draw (block 1 is built for the picture-in-picture viewport). The status word read at
  0x2B9EB2 (draw off-screen / clamp bits) is this screen's player's on both copies (the host had used
  P2's whenever P2 was nearer the item).
- VERIFIED (pickup_text_test.py p2 / p1 / off): the guest's label at the item in P2's shot, the
  host's at the item in P1's shot, with the fix off the guest's label equals the host's; 16/16 checks,
  0 mismatches. Not covered: the item's own sprite still hides by distance from block 0 (P1's camera).

### Semtex IR beams for P2 and per screen (BUILT only)
Mod commit 0654568.
- Trip (`irbeamp2` 0 off / 1 on / 2 log only, default 1): the beam's trip test 0x4F7F00 (only caller
  0x4F6107 in the beam update 0x4F60F0, L6) checks only P1: the control registry, the foot position
  0x16E9B00 and a line test 0x4F61C0 from last tick's 0x16E9AE0. An inline hook runs the same three
  tests for P2 (P2's saved globals; box items 16, 22, 23, 24 widen x / z by 200; `-d` raises the box
  by 500) before the original; on a hit it runs the `-e` proc (0xA7920) and sets +0x634, so the
  original then skips P1's tests and runs the display. The proc runs with P1's globals: the chain of
  explosions goes off around P1 (game over either way).
- Display (`irbeamscreens`, display only, default 1): beam visibility is decided in the sim update
  (display 0x4F7620) from P1's goggles (item 13) and cigarettes (17, ramp +0x62C). A hook records
  what P2's items would give each beam (mod memory only); around the guest's P2 draw each beam prim
  gets P2's flags and brightness and its view-0-only hide (|0xE000 at 0x4F7606) folded, all put back
  after the draw. Before, the guest never drew a beam at all.
- Not run: the owner's saves reach no beam (Tanker w01d, w02a; Plant w22a, w25a).

### Codec open waits for its read: readwait (VERIFIED by bot, w12a roof, 2026-12-11)
Mod commit 7aaa1e3 (`readwait` 0 off / 1 on / 2 log only, default 1).
- Found in a w12a roof run on 3dab3d8: the forced codec's child 0x1DDAF0 appeared at tick 1949 on
  one copy and 1950 on the other, then long mismatch stretches (one copy a tick behind). The codec's
  opening handler 0x1C6500 starts a file read in state 3 and stays in state 4 while the poll 0xA4080
  (via 0xA3030, return 0x1C6857) answers busy; the read finishes in real time on each copy.
- Fix: a hook on 0xA4080. Under lockstep, on the tick thread, a poll from 0x1C6857 that finds the
  read running polls again (Sleep(1)) until it is done, or gives up after 5 s (logged, then passed
  through). Both copies start the read on the same tick, so both see it done on the next.
  Never blocked: the L0 daemon's poll (0x69DB5: no sim effect) and the stream readers. Six other
  codec sites are logged only: 0x1C9F70 and 0x1D27C9 (two other start-then-poll handlers) and the
  "channel idle" waits 0x1C495D, 0x1CA7B7, 0x1CB514, 0x1D2D77. A mismatch stretch now
  logs its parts once, and the status word is in the parts line.
- VERIFIED: 5 roof runs with readwait 1 and 2 with readwait 2: 0 desyncs, both copies log the codec
  open done at the same tick (e.g. 1944 / 1944). Every wait ended "on its first poll": the race did
  not occur in these runs, so they show the hook is safe, not that it cures the race.
- Separate, still open: a sound-only one-tick difference at a codec open (shows only with fpsound 1).

### View-0-only effects on P2's screen: fxscreens (BUILT; runs, nothing seen folded)
Mod commit b10d64b (`fxscreens` 0 / 1 / 2, guest only, display only, default 1).
- About 200 world effects hide themselves in views 1..3 (built for the old picture-in-picture boxes,
  e.g. |0xE000 on prim +0xA8), and the guest draws P2's screen as view 1: dog tag glints, blood,
  sparks, smoke, sky and boss effects showed on the host only. For the guest's P2 draw, each prim of
  the shared prim list [0x15525B0] shown in view 0 but hidden in the draw view has that bit cleared
  on the prim and on its packets (word +0x1A, the second per-view test at 0x969B0), all put back
  after the draw.
- Left alone: camera-space prims (flag 0x400, built around P1's camera), P1's first-person hides,
  c4_eff's per-camera hide, and by the prim's source name (+0x280, stored by 0x96E20): the IR beam
  (its own fix), P1's box peephole light, the camera trails built from view block 0 (stg_blur,
  smk_blur, spot_blur_line); the camera-following volumes (rain, dust) only with fxscreens 2.
- Seen (cam_chain, w14a): the fold ran every guest frame and folded nothing there; not checked on
  screen in an area with such effects. Bridge diag.fxscreens.

### P2's camera fixes: scene twins, zone twins, camguard, display net (VERIFIED by bot, w14a / w15a, 2026-12-12)
Mod commit 02a736c. Found by the 45-minute soak on 7aaa1e3: P2's screen blank (teal, HUD only) at the
w14a elevator, and flat beige in w15a.
- Blank screen: the w14a elevator camera C740FC (layer 0, switched on by P1's departure timer, never
  switched off) was mirrored onto slot 1's twin with no new pick; at slot 1's next pick the layer-0
  twin outranked P2's layer-6 zone camera, and P1's elevator view was drawn with P2's room mask.
  scenecam (default 1): a scene twin (a scripted camera's twin on layers 0..5) is on only while P2
  shares P1's scene: P1 not held at an exit waiting for P2, P2's rooms (work+0x120) overlapping P1's visible rooms
  [0x17B4930], P2 within `scenenear` of P1 on x/z (default 6000, back at 1.25x, 0 = no distance
  test); a change asks slot 1
  to pick again (+0xBC4 |= 1, as 0x6C91C -> 0x080BB0 does for the camera's own slot).
- Beige screen: the per-tick event-camera follow (layers 0..3) copied the w15a exit camera E7CB66's
  never-used source (mode 0, zero eye / target / zoom) over P2's twin. The follow now skips zone
  cameras and cameras P2's own commands set up. Zone camera marks are per area (cleared when P1's
  player work changes).
- camguard (default 1): a twin that is on but never set up is hidden from the chooser 0x075170 for the
  director's call only; a set-up zone twin on a strictly lower layer than the chosen camera asks for
  a new pick.
- camviewnet (guest display only, default 1): a degenerate view, a zone twin more than 25000 from P2,
  or a scene twin while P2 is outside P1's rooms is drawn with the next usable camera of slot 1.
- VERIFIED: cam_chain (w14a elevator exit): "P2 keeps its own camera, not P1's scene cameras", 0
  zero-camera samples, 0 mismatches; guard_chain (elevator -> w15a): 72 camera samples, 0 zero, 0
  mismatches. camguard and camviewnet logged no action in either run.

### Look-switch respawn and the out-of-world guard (VERIFIED by bot, w14a / w15a, 2026-12-12)
Mod commit 995ee69. Found by the soak on 7aaa1e3: after a look switch P2 fell for ever (w14a tick
11033, y to -252 million; w15a tick 63071, x to 3.26e8), the same on both copies.
- Cause: the respawn put P2 at P1's position and then copied the stored spot into +0x60 only; the map
  bits, area, map id, +0x9C and +0x158 stayed what the constructor computed for the checkpoint
  (0x738C0 at 0x52F22B), so P2 had no floor. The stx look's x fling is unexplained.
- Fix: the switch respawn runs place_player on the stored spot, validated (finite, |v| <= 1e6), else
  on P1's spot. `spawnplace` (default 0) extends it to the epoch, after-scene and walk-in spawns (at
  P1's spot); never run with 1.
- `p2guard` (default 1): P2 at a non-finite or far-out position (|x|, |y|, |z| > 1e6) is put back at
  once; a fast fall with no floor (more than 60000 down at more than 150 per tick) after 30 lost ticks.
  The target is P2's last steady spot, or P1's when there is none or a repair repeats within 300
  ticks. P1 is only logged.
- VERIFIED (guard_chain): four switches (dvr, otc, stx, sna) at the west wall x -55420: P2 stayed put,
  same map bits on both copies, 0 mismatches. The test also compares the two copies' P2 positions
  read at each copy's own time and flagged 3 of 4 as different while the mismatch count stayed 0
  (INFERENCE: read timing, not a split). 15-minute soak in w15a with looks: 0 mismatches, 24 of 24
  switch placements, 0 out-of-world snapshots, 0 guard repairs (so the repair itself is not seen
  live). soak_test.py fails on out-of-world snapshots and guard repairs.

### Shared mouse look (partly VERIFIED by bot, 2026-12-12)
Mod commit 4fa612a (`mouselook`, default 1, host's value).
- Found by the soak on 7aaa1e3: state block +0xF4 (P1's facing) differed for 62 ticks. The PC action
  table 0x167D448 (accessor 0xAB850) holds each PC's own mouse; the first-person look 0x53E180 writes
  [0x167D700] = 0 on mouse motion and 0x537D62 then sets the facing from the look yaw: P1 turned on
  one copy only. Facing was not in the fingerprint.
- Now each copy puts its own player's mouse block into input entry bytes 0xA..0xF: 0xA bit 0 wheel up,
  bit 1 wheel down, bit 2 the no-mouse-look gate, bits 3..4 and 5..6 sensitivity option bytes; 0xB
  this PC's sensitivity table indices; 0xC..0xF the held values of actions 0..3. Both copies decode
  tick T's (host -> P1, guest -> P2) and, under lockstep, seven accessors (0xAB850, 0xAB800, 0xAD1C0,
  0xAB750, 0xAB7C0, 0xAB6D0, 0xAB9C0) serve the current owner's values: P2 during P2's update or an
  adopted P2 helper, else P1; the zoom camera by its pad pointer. The scale factors are compiled-in
  table constants (checked at install), so both copies compute the same floats. [0x167D700] is per
  player. A copy missing a hook blanks its own table under lockstep. Facing (+0x82, +0xD22) is in
  the fingerprint. Bridge ls.mouse, ls.mousepoke.
- VERIFIED (mouse_chain): 7 of 7 hooks, tables OK; a poked x motion turned P1 (host poke) and P2
  (guest poke) in first person on both copies (facing 2048 -> 2223 / 1873), the other player still; a
  poke from the guest while P1 was in first person did not turn P1; 0 mismatches; regression part 2
  50/50. A poked y motion changed nothing the test reads (it reads facing only). Not tested: a real
  mouse, the wheel zoom, codec / menu mouse use.

### Boss Survival in a session (start and fight 0 VERIFIED by bot, 2026-12-12)
Mod commit b7a920c; tools/lobby_test.py --chapter bossraiden|bosssnake --diff 0|1|2.
- Before: SPECIAL > BOSS SURVIVAL starts from the boss menu actor (ctor 0xE2270, update 0xE1990, die
  0xE1D10), not from the NEW GAME submenu the lobby hooks, so P2 never joined. INFERENCE from the
  code (no log of the owner's run): the host loaded alone, waited for guest inputs that never came
  and ended the session after 120 s without progress.
- The die 0xE1D10 writes blk+6's option bits (& 0x2EC) and runs the title proc 0x0B7FA4 with (choice,
  difficulty row); the proc sets $SB_10 (blk+0x10) to 10 / 20 / 40 and loads 'boss' with the resident
  r_rai_b or r_sna_b. A hook on the die sends LP_NEWGAME kind 1 (character, difficulty, the fight
  index $V0_1512 = [0x949330]+0x1512, blk+6 bits) when a character was chosen (not EXIT); the guest
  stops its music and runs the same proc through 0xA7920. Boss mode is recognised by the resident at
  block +0x1C (the stage's bit 24 of [0x1540048] is logged, not used as the gate). The host keeps no
  save for a boss run (cleared at the start), so a resync or rejoin has nothing to restart from
  (INFERENCE from the code; not tested).
- Fight order ($V0_1512): 0 w00b Olga, 1 w03b soldiers, 2 w20c Fatman, 3 w25a Harrier and Cyphers,
  4 w31c Vamp, 5 w44a Tengus, 6 w46a RAYs, 7 w61a Solidus (static, from the results proc B0EA7F's
  loads; only fight 0 seen live).
- Per-fight loadout: each fight's stage writes its weapons, items and life into P1's live block before
  P1's constructor. P2 is now built fresh from them at each fight start instead of carrying its own
  state from the last fight: found at the area-start snapshot 0xA61C0 for 'boss' loads (fight 0 and
  retries), and by a fight index change at the epoch start for the later fights (loaded with `-n 1`,
  which skips that snapshot). Later rebuilds in the same fight keep P2's own state.
- VERIFIED (boss_chain): Raiden and Snake, difficulty 1: both copies in w00b with the same world id,
  fight 0, $SB_10 20, P2 built at tick 60 with "this fight's loadout and life (80)". Both runs had a
  few mismatching ticks (next section). Not run: fights 1..7, the results screen, game over / retry.

### Boss fight desyncs: stream first fill, rng2level, rng2actor (VERIFIED by bot, w00b, 2026-12-12)
Mod commits f466314 and 6c87863. The first boss runs mismatched for 2 ticks (Raiden, 1037-1038) and
3 (Snake, 533 and 593-594).
- Stream first fill (readwait site 0xA3B58): a voice line's stream actor (ctor 0x7E250, Olga's
  taunt) issues its whole first fill as one read; its pump polls 0xA4080 from 0xA3B58 and dispatches
  the line's child actors on the tick the read is done, real time per copy (children one tick apart).
  Now a first fill blocks like the codec read (tick thread only, only while the stream struct
  0x165A140 / 0x165A1B0 is in use and [s] == -1). Refills are not waited on. 0xA3AF9 (channel idle)
  is logged only.
- Effect RNG inside a tick: the tick-start reseed could not undo draws one copy made earlier in the
  same tick (camera-relative spray 0x2AF880 at L6; w00b L8 49 vs 48 actors). rng2level (shared,
  default 1; acts only with rng2reseed): the effect RNG [0x98AE08] is reseeded at the first
  actor-pass head (0x0A8E30) of each level 1..11 (level 0 keeps the tick-start value) from the
  host's tick-20 value, the epoch, the tick and the level. Stage 2 runs on f466314 (3000 ticks): 5 of 6
  with 0 mismatches; Snake run 2 had 300 mismatching ticks from tick 480.
- That run: earlier L6 actors (0x2A9010, 0x1FAE30) drew a different number of values per copy, so
  the Tanker deck's lightning controller 0x2B6860 struck (0x2E5C10, a one-tick L8 actor) on one copy
  only and the flash emitter 0x1F6F80 timed its next flash (0x213030) 146 ticks apart. rng2actor
  (shared, default 1, supersedes rng2level, acts only with rng2reseed; sim hook bit 0x20000):
  before every actor with an update in levels 0..11 the effect RNG is set from (tick-20 value,
  epoch, tick, level, ordinal among the hashed actors; the two clock actors get the next actor's
  value), so an actor's draws depend only on shared values. Desync diagnostics added: per
  actor LCG steps in the rng2 probe, a lifetime ledger with creators (allocator hook 0xA89E0), a
  sound-start ring, level list diffs for long lists, heap 2 at each epoch start.
- VERIFIED (bossfix2 runs on 6c87863, rng2probe and fpsound on): 12 of 12 runs of 4000 ticks (8
  Snake, 4 Raiden) with 0 mismatching ticks; the stream wait ends at the same ticks on both copies.
  Only fight 0 (w00b) was run. The same runs with rng2probe 0 and fpsound 0 (the production
  settings) were planned in the chain but not run.

### Open (third round)
- Bosses target P1 only: Olga 0x1FAC70, Fatman 0x367310, Harrier 0x3B2320, Vamp 0x3F80A0, RAY
  0x592EF0, Solidus 0x568D50 and the squad controllers 0x45C0F0 / 0x45E7A0 read only P1's globals
  (static scan). Planned: a "bossnear" wrapper reusing the guard view exchange with a target choice
  from sim state and hysteresis. The soldier, Tengu and Cypher fights should already target either
  player (INFERENCE: their update types are covered by guardnear / sensornear; those fights not run).
- The alert directors are P1 only: the guards' "!" turn 0x19AA84, the alert origin cmd+0x480, the
  Plant director 0x4534B0.
- Boss Survival: fights 1..7, results screen and clear times (possibly real-time, display only),
  game over / retry, rejoin / resync (no host save), P2 cosmetics in r_sna_b (no bandana, no hair for
  a Raiden look), playing again without reconnecting.
- Built but not run: claymores, IR beams (trip and display), the parity sweep cases (bodies, box lift,
  pickups box test, checkpoint commits, hang, ladders, splash, card doors, lifts), fxscreens on
  screen, the out-of-world repair, spawnplace 1.
- Mouse look with a real mouse on two PCs; the wheel zoom and menu / codec mouse use in a session.
- IR beam trips run the `-e` proc with P1's globals (explosions around P1); 0x5B6689 / 0x43DA05 see
  only P1's Nikita missile; P2 alone cannot start the Strut lift or call the shell core elevator.
- A P2 look switch at the w14a part-2 regression was logged on the guest only once (roof_chain on
  7aaa1e3: "P2 -> tng" missing from the host's log); not looked into.
- The heap-2 layout difference around tick 0 (see "Nikita findings") is not fixed.

## Fourth round (2026-12-13): from the test build's changelog

Not written up with run logs yet. Summary of the changelog of the 2026-12-13 test builds (a-e), so
the next agent knows what exists. Treat each item as the author's claim until NOTES has the run.

- Players pass through each other; running into the other player plays the game's own bump.
- Chat shows each player's lobby name instead of P1 / P2.
- Boss Survival: each boss picks the nearer player when it starts its next attack and does not
  switch in the middle of one (Olga, Fatman, Harrier, Vamp, the RAYs, Solidus). The changelog says
  all of them were run on two copies with no desync; Olga's and Solidus's start-of-fight desyncs
  were fixed.
- Revive (Peace Walker style): at 0 life a player goes down for 60 s; the partner holds Triangle
  for about 2.5 s to revive them with a quarter of their life; hits while down cost 10 s; both down,
  or the timer running out, is the normal game over. Falls, drowning and scripted deaths still
  kill. Test tool: `mod/tools/revive_test.py`.
- Player 2's cold is their own (no nonstop sneezing).
- 26 more player 2 looks (63 in all).
- UPnP on HOST GAME (opens UDP 47011 and shows the public IP; `upnp 0` turns it off), and a fix for
  a false "OUT OF SYNC" from tick 0 when one game option differed.
- Still open per the changelog: alerts are driven by player 1; Semtex beams, P2's ladders /
  railings and the elevators are not tested by hand; the Shell 2 Core electrified floor may not
  hurt player 2.
