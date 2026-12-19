# Genesis Alpha One (2019)

| | |
|---|---|
| Engine | Unreal Engine 4.23 (`++UE4+Release-4.23-CL-0`) |
| Versions tested | Epic Games Store, build files dated 2022-07-26, `Genesis-Win64-Shipping.exe` SHA-256 `e009335b33199dd5dddc37213823b12180076aa71b9b7e0da5f144af319d953c` |
| Projects | [genesis-alpha-one-coop](https://github.com/Blackouest/genesis-alpha-one-coop) (UE4SS Lua prototype, this write-up) |
| QA level | none (manual two-instance runs on one PC only, no automated suite yet) |
| Last updated | 2026-12-19 (mod v94) |

## Where things stand

Close to playable on one PC, not yet tried on two PCs. Host and guest start from buttons in the game's
main menu ("HÉBERGER (CO-OP)" / "REJOINDRE (CO-OP)"). Seen working in two-window runs (mod v54-v94,
2026-12-17/19):

- **Ship:** layout sent over the network (no shared file any more), modules built or demolished during
  play appear on the guest, ship colours, door states, passages between modules, door signs, workstation
  state and greenhouse plants match the host.
- **Guest actions:** weapons with auto-fire, inventory slots, screens and lockers (taking items and the
  host's weapons), the full PDA (painting modules), the map/builder (place, demolish, green/red brush from
  the host's check, the host's energy and storage numbers), working at a workstation, the tractor beam.
- **Galaxy:** the host's galaxy (suns, planets, ship position) is copied to the guest.
- **Death:** the game's crew promotion for the guest; with no crew left a dead player waits for a clone.
- **Players and crew:** each player sees the other's third-person body (crew body, animated); the crew
  look the same on both sides.
- **Aliens:** replicated by the engine; they target the nearest player instead of always the host; guest
  shots kill them, they kill the guest, and their deaths play on the guest's screen.
- **Infestations:** egg nests, lichens and slime appear on the guest (also nests saved before it joined);
  guest shots destroy nests.
- **Planet expeditions:** the guest follows the host to the planet (ground and sky loaded under the host's
  level names) and back to the ship, two round trips in a row (trip started from a test script: the test save
  has no hangar).
- **Game over:** both players dead with no crew left gives the game's own game over and final report on the
  host; the guest sees an end-of-game text, then the main menu.
- **Player 0 on the host:** one hook gives Blueprints that ask the host for "player 0" the right player
  (alien decisions, egg nests seen working; airlocks, explosions, samples and weapon bursts coded only).

Not working or not checked yet: play between two PCs, one player on the planet while the other stays
aboard, saves for the guest, a real shuttle launch from the hangar, DLC parity.

## Existing work

None found. The developers said there are no multiplayer plans
([Steam thread](https://steamcommunity.com/app/712190/discussions/0/3809532340214341715),
[playco-opgame](https://playco-opgame.com/genesis-alpha-one/)). Searched: web search, this repo's
directory, issues and PRs (2026-10-25). Claim issue: #199.

## How the game works (for co-op)

- **Netcode is compiled in.** IpNetDriver, IpConnection, NetDriver, DemoNetDriver and OnlineBeaconHost
  classes exist. `GameEngine.NetDriverDefinitions` still points `GameNetDriver` at
  `OnlineSubsystemSteam.SteamNetDriver`, which is **not** shipped in the Epic build. Rewriting that
  definition in memory to `/Script/OnlineSubsystemUtils.IpNetDriver` and running
  `open <current map>?listen` gives a working listen server; `open 127.0.0.1` joins it.
- **Console commands from Lua:** `PlayerController:ConsoleCommand` fails under UE4SS 3.0.1 here;
  `KismetSystemLibrary.ExecuteConsoleCommand` works.
- **The ship is ~31 runtime level instances** (`/Game/Maps/Structure/*`, `LevelStreamingDynamic`,
  created from the save by `LoadLevelInstance`). UE does not replicate those to clients. Names are
  `<Short>_LevelInstance_<N>` from a per-process counter, so a guest that loaded the same save first
  and then loads the host's list in the same order gets **identical names** (verified 31/31). 4.23 has
  no `OptionalLevelNameOverride` (checked in the exe strings), but the Blueprint-callable
  `LevelStreaming.CreateInstance(short name)` copies a streaming level under any instance name in the same
  folder: a throwaway `LoadLevelInstance` (dropped before it loads) + `CreateInstance(host's name)` loads a
  level under the host's exact name. Used for every level added after the join (mod v93).
- **Expeditions are seamless travels** (`GenesisPlayerCharacter.StartExpedition()` / `StopExpedition()`,
  ship `/Game/Maps/LoadGame` <-> `/Game/Maps/Expeditions/ExpeditionMain`) that never tell clients: the server
  ignores a client's `ServerNotifyLoadedWorld` unless it called `ClientTravel` on that controller. The planet
  map streams a `PLANET_*` and a `Suns/SKYBOX_*` level at the same spot. One world per server: when the host
  leaves, the ship is unloaded for everyone.
- **Per-player helpers:** each player gets `BP_PlayerRemoteCamera_C`, `BP_PlayerInventoryAvatar_C`
  (parked at z=600000) and `BuilderCharacter_C` (z=-199900). Duplicates are not what breaks the view.
- **The HUD owns the fade.** `PlayerHudWidget_C` contains `Border FadeOutBorder` (opaque black) and a
  nested `LoadingScreen_Widget_C`. Several HUD copies stay in memory after map reloads.
- **Player init is single-player:** `Eden_PlayerCharacter_C` has `IsPlayerInitialized`,
  `BlockActionFPSPlayerInput`, `PlayerMovementSpeed` and BP functions such as `InitializePlayer`,
  `OnLevelLoadedInitializePlayer`, `InitWeaponsFromSave`, `SpawnBuilderCharacter`.
- **Saves and config** live in `%LOCALAPPDATA%\Genesis_EGS\Saved`, shared by every copy of the game.
  A test copy writes into the owner's save folder; back it up first.
- **Player 0 everywhere.** Most Blueprints call `GetPlayerCharacter(0)` / `GetPlayerController(0)`:
  feedback, fades, hints and promotion target the host; aliens (`AlienMainControllerCLASS.FindEnemy`)
  keep the host as enemy whenever it is perceived within 1800 units, even with the guest nearer. A scan
  of the cooked bytecode found 379 such functions in 144 Blueprints (list in the project's
  `docs/SINGLE_PLAYER.md`); most are HUD code that is right on each side.
- **Roguelike save:** both players dead with no crew left deletes the host's save (`Savegame2.sav`).
- **A client has no game mode,** so every `GetCurrentGameMode` check (map, PDA, building) fails on the
  guest. That is also the stuck loading screen: the character's `ReceiveBeginPlay` asks whether it is on the
  ship, takes the planet path on a client (`DisplayLoadingScreen(true)`, input ignored) and waits for
  `OnPlanetExpeditionBegin`, which never comes on the ship. The mod lends a stand-in game mode while the PDA is in hand and runs build checks on the host
  (`BuildModeDivider` actors exist only there).
- **The guest's galaxy is its own** (random, built in its LoadGame map) until the host's is copied.
- **Level instance numbers must match:** the server drops a client that loads `<Short>_LevelInstance_N`
  with another N than the host's.
- **UE4SS on this build:** hooks on Blueprint functions run after the function; UFunction calls inside a
  hook return nothing; out values can be replaced with `param:set(v)` (an object out value reads as
  invalid but can be set). `LoopAsync`/`ExecuteWithDelay` crashed both sides: game-thread timers only.
- DLC content only loads when started from the Epic launcher; a copy started directly shows
  "connection failed" and runs without DLC.

## What we changed

All in the UE4SS Lua mod `CoopProbe` of the project repo; each item was seen working in a two-window run.

| Problem | Root cause | Fix |
|---|---|---|
| Listen server cannot start | `GameNetDriver` -> SteamNetDriver, missing in the Epic build | rewrite NetDriverDefinitions to IpNetDriver in memory before `open ?listen` |
| Guest is in an empty world | runtime level instances are not replicated | host writes PackageNameToLoad + transform of each streaming level; guest calls `LoadLevelInstance` in the same order (list sent over the message channel since v54) |
| Guest stuck on "CHARGEMENT" | no game mode on a client: the character takes the planet path and waits for a planet start | call the HUD's own `DisplayLoadingScreen(false)` (v94; before: remove `LoadingScreen_Widget_C`) |
| Both screens fully black after a join (scene still rendered: engine HighResShot showed the normal view) | `PlayerHudWidget_C.FadeOutBorder` left opaque by the join, on host and guest | hide it when any copy stays opaque black for 6 s |
| Guest cannot act | its input actions run on its client only | string channel: guest -> host `ServerChangeName("COOP\|...")`, host -> guest `ClientMessage`; the host replays actions on its copy of the guest |
| Guest cannot move | guest character never initialized: `IsPlayerInitialized=false`, `BlockActionFPSPlayerInput=true`, speed 0, CharacterMovement inactive, on the host's copy and the guest's own pawn | set those to the host's values and activate CharacterMovement (Walking) on both sides |
| Guest map, PDA, building fail | client has no game mode, build checks need host-only actors | stand-in game mode while the PDA is in hand; the guest sends `build\|`/demolish requests, the host checks, pays and builds |
| Guest ship looks different | colours, doors, signs, workstations set up by host-only module actors | copied host to guest per mesh slot, door, sign and workstation |
| Guest sees a floating weapon | first-person-only player mesh | crew body with `HumanoidsAnimBP` fed with speed/direction for the other player |
| Guest dies but the host is promoted | promotion camera and rules target player 0 | redirect the promotion; with no crew left the dead player waits for a clone |
| Aliens always chase the host | `FindEnemy` keeps player 0 within 1800 | post-hook sets the nearest perceived living player as the new enemy |
| Alien deaths and infestations missing on the guest | death visuals and shelter setup run on the host only | host sends `adie\|`/`shl\|`; the guest plays the game's death visuals and starts the shelters |
| Guest stays on the ship when the host lands | seamless travel never tells clients | host calls `ClientTravel` on each guest controller when its map changes |
| Guest dropped back on the ship, no planet ground on the guest | level instance numbers differ after a trip; planet and sky share one spot | levels loaded with `CreateInstance(host's name)`; host keys levels by spot + name |
| Host Blueprints use the host for the guest | `GetPlayerCharacter(self, 0)` | post-hook on `GameplayStatics.GetPlayerCharacter` picks the right player per asking class; quiet during map changes (it crashed the host on `StopExpedition`) |
| Guest sees a black screen at game over | its death fade covers the end text | host sends `over\|`; the guest skips the fade and shows an end-of-game text |

Ruled out on the way: PlayerCameraManager fade (also note `StopCameraFade` in 4.23 leaves the fade at
its *target*), `SetEnableWorldRendering`, post-processing, view targets, duplicate helper actors.

## QA

None automated yet. All runs: two instances of the test copy on one PC, `127.0.0.1`, keys F9 (host)
and F8 (guest), logs per instance in `Mods/CoopProbe/probe_HHMMSS.log`. Lab notes with every run:
[NOTES.md](NOTES.md).

## How to play

Not released. Developer instructions in the project README; a kit for a friend (UE4SS + mod + notice)
is built by `tools/make_kit.ps1` in the project repo. Two PCs (virtual LAN) not tested yet.

## Known issues

- Not tested between two PCs; no NAT-friendly transport (the Epic build has no `steam_api64.dll`).
- Guest saves and DLC parity not handled; one player on the planet while the other stays aboard is a
  prototype only (planet loaded far away inside the ship map), the real shuttle launch untested.
- Alien health is not replicated (cosmetic).
- A guest that left must restart its game before joining again (loading the join import under the host's
  names with `CreateInstance` crashed the guest once).
- Host crashed once after a test spawned and destroyed 39 aliens with `K2_DestroyActor` (stack: ntdll only).
- The other player's body has no head (the crew head is a separate static mesh).
- Intermittent crash at startup, cause unknown, no UE4SS frames in the stack.

## Next steps

1. Test on two real PCs over a virtual LAN, then a relay so friends install nothing.
2. One player on the planet while the other stays aboard (needs a save with a hangar); guest progress in saves.
3. Check in play the player-0 redirections not seen yet (airlocks, explosions, samples, weapon bursts).
4. Automated two-client tests with this repo's tools (bots, flight recorder, chaos).
