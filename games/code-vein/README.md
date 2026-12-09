# Code Vein (2019)

| | |
|---|---|
| Engine | Unreal Engine 4.18 (`++UE4+Release-4.18`), Denuvo still present |
| Versions tested | Steam (app 678960), ProductVersion 1.53.93354, game exe SHA-256 `8fa550fe00a8c28c8947a9511128c21924860be0bb4ebf5a09b8a6cf50e0e172` |
| Projects | [eight8pac/codevein-coop](https://github.com/eight8pac/codevein-coop) (code, MIT; claim: cranebeaker/coop-anything#207); Nexus mod 192 (older, partial) |
| QA level | none (manual two-PC sessions only) |
| Last updated | 2026-12-10 (kit v0.395) |

## Where things stand

Code Vein ships online co-op for a host and **one** guest, matched by distress signals. Vanilla ends the session on host
death, on a guest's final death in a boss room and after every boss kill, and it forbids co-op in areas whose boss is dead.
This project keeps one session running through those ends. A native hook DLL (C, MinHook) and UE4SS Lua mods do the work;
automatic re-hosting and re-joining remain as a fallback. In two-PC sessions (as of 2026-12-09):

- A guest who dies for good stays in the host's world, spectates and respawns next to the host at the host's next Mistle rest;
  resting resets the enemies as in single player; the guest has his own Mistle menu and levels up there.
- Mistle teleports are voted on by everyone and take the whole group, with the loading screen kept until the destination is loaded.
- After a boss kill both watch the outro and walk through the host's memory together, the memory start synced on both PCs.
- The guest's story position, story flags and blood codes follow the host's, including the Home Base story scenes; the guest saves
  his own game at the Mistle and when he leaves.
- Home Base works together, including **vestige restoration**: either player picks a vestige, everyone is asked ("<name> wants to
  start a memory"), the host's game makes the trip, both loading screens lift together, the memory and the follow-up scene play in
  step on both PCs. Only the host gets the vestige so far (from its own restoration); a guest who restores or has the same
  parts gets nothing yet.
- A private matchmaking group (a number derived from the shared password) keeps strangers out of the session.

Seamless story co-op for 3+ players is the goal; it is not a release today. Code:
[eight8pac/codevein-coop](https://github.com/eight8pac/codevein-coop).

## Existing work

- **Nexus mod 192** (2020), described as a co-op mod. According to a forum reply it only lets the host send signals
  in areas whose boss is dead; the guest is still removed on boss death and fog walls remain. The mod page was not
  fetched (blocked), so this is unverified.
  Source: <https://steamcommunity.com/app/678960/discussions/0/7098294290812770549>
- A 2023 forum reply says no mod raises the guest count or adds seamless co-op:
  <https://steamcommunity.com/app/678960/discussions/0/3875968032471215769>
- An unverified claim of a paid seamless mod exists in the same thread. Treat it as unknown.
- **UE4SS works on this game**: "Ultra Plus for Code Vein" ships it (<https://www.nexusmods.com/codevein/mods/808>).
- Fan petition for a 3-player limit: <https://www.change.org/p/bandai-namco-expand-code-vein-s-player-limit-to-3>
- Vanilla co-op rules: <https://www.shacknews.com/article/114202/how-to-play-co-op-in-code-vein>

## How the game works (for co-op)

**Packaging.** Pak version 4, no encryption, zlib blocks; cooked Blueprints are split into `.uasset` (name table)
and `.uexp` (bytecode). A minimal read-only pak reader and a Kismet call finder answer most "who calls what with which
argument" questions without extracting anything.

**Exe and Denuvo.** The exe has **no ASLR** (`DYNAMIC_BASE` off), so addresses are fixed and the UFunction exec-thunk
addresses in a UE4SS object dump are directly usable for native hooks. Denuvo mostly **relocated** function bodies: the
original address holds a 5-byte `jmp` into the large `.code` section, where the code is plain, readable compiler output.
Targeted Ghidra decompiles (headless, no full analysis) take a minute each. There is no RTTI; class vtables can be read from a
live object (or from the exe, since vtables are static data).

**UE4SS.** v3.0.1-1181 (`experimental-latest`) injects fine despite Denuvo. **`HookLoadMap = 1` crashes** at the first map
travel (`UGameEngine::Tick`+0x398); found by bisecting all 14 hooks. On this build UE4SS can hook **native UFunctions only**:
hooks on Blueprint-defined functions and on BlueprintImplementableEvents fail to register, while calling BP events from Lua works.
**A Lua hook on `FieldTriggerBase:IsAuthorization` froze the game** the first time a Mistle overlap called it; avoid it. Keybinds
do not fire from injected key presses, so drive mods by polling a trigger file.

**Online layer** (module `/Script/Extensions`):
- `UAppOnlineWrapper` wraps the Steam OnlineSubsystem (`SteamNetDriver`, P2P relay on). `UAppSessionManager` adds the
  distress-signal layer. **`ERescueSignalState` (Idle 0, Sending 1, Receiving 2, CooperativeMode 3, EndOfCooperativeMode 4) is the
  byte at `AppSessionManager + 0xE08`**. State 3 is set as soon as a signal is out, before anyone joins.
- **The session is open only while all four channels of `ESessionOpenness` are open: Field = 1, BossArea = 2, Cinematics = 4,
  EnemyLevelResetByCheckPoint = 8.** `ExpectsBeOpenRaw(bit)` reports one channel. Cutscenes close Cinematics, a Mistle rest closes
  EnemyReset for ~2 s, and in an area whose boss is dead Field stays closed.
- The session flow lives in the game instance Blueprint (`/Game/Modes/App_GameInstance`): `Event_CreateLobby(PublicConnections,
  UseLAN, Caller)` → native `CreateOnlineSessionLatent`, and `Event_FindAndJoinSession(Caller)` → native
  `FindAndJoinOnlineSessionsLatent` (a strict search, then a relaxed retry). The only caller of both is
  `UserInterface/FieldMenu/BP_FieldMenuUIComponent`, whose bytecode passes **`PublicConnections = 3`**; the number never reaches the
  session settings (derived from the name tables). **The 1-guest cap is native.**
- **Session state machine (native):** an internal state integer at `AppSessionManager + 0xD90` (codes 0x00 to 0x22) drives the visible
  state through an "on enter state" handler (body `0x146EA3AC0`). Codes 0x1F and 0x20 set EndOfCooperativeMode. **`EndCooperativeMode`
  (body `0x146E92EF0`)** either switches to 0x1F at once (no other players) or sets a request flag at `+0xDC0` that the state machine
  turns into 0x1F shortly after. Its only direct caller is a player-death handler. A guest's final death in the boss room leads there
  ~7.5 s after the death, on both PCs at the same moment, and the host then destroys its session.

**Teardowns seen in vanilla two-player sessions** (host logs):

| Event | What happens |
|---|---|
| Player downed | Session closed to new joiners for ~26 s, guest stays |
| Guest dies in the field | Guest removed, session stays open |
| Host dies | Session destroyed ~3 s after death, natively |
| Guest's final death in a boss room | Both sides switch to EndOfCooperativeMode ~7.5 s later; host destroys the session, guest travels home 4 s after |
| Enter boss mist | Operation lock on, session closed, `BossAreaState` 0→1→2 |
| Boss killed | `MulticastGainRewards` → `MulticastFinishBossBattle(true)` → the **guest's own** `ServerRequestNetworkDisconnect` |
| Area whose boss is dead | `IsSendRescueSignal` false (menu greyed out), Field channel closed |
| Menu "cancel signal" / "leave" | `DestroyOnlineSessionLatent` (the only teardown that calls it, on host and guest) |
| Mistle rest with a guest connected | Prompt greyed out (native checks, see below) |

**Mistle rest.** The Mistle's `IsActionButtonActive` override (vtable `+0x660`) greys the prompt out when `IsOnlineMultiplay()` is true
or a "more than one player" check (`0x140828970`) is true (also through a wrapper at its start), and when enemies are near. Its
`ProcessInputButtonEvent` (vtable `+0x618`) starts with the same "more than one player" check before resting.

**Deaths.** A player first goes down into a revivable "dying" state (`CharacterHelper:IsDying`; a partner or another player can
revive him). When the revive window runs out, the death is decided on two paths: `CharacterHelper:RequestTryExecuteDeath` ->
`0x140508540(world, character, ...)` (falls and similar, decided by the host) and a component's death processing
`0x14056AC60` (component `+0xE8` = character; an expired window on the guest is decided by the guest's own game). Both lead to
the death fade (`FadeUIComponentIF:RequestDeathFade`, which also sets a temporary input mask on the controller; only that fade
component's own `RequestUnfade` releases it), the dissolve (`bIsDisappearExpression`, a material effect the visibility flags do
not undo) and, on a guest, the leave (`SwitchToEndCoop` from `0x14633CFA0`, ~3 s later). Vetoing both death paths for a guest
while the host lives keeps him "dying" with no death sequence at all; patching the death sequence after the fact (unfade, input
masks, input mode) did not give a guest his controls back after a respawn. `CharacterHelper:RequestPlayerSpawn(ctx, controller,
location, rotation, controller rotation, IsByRespawn, SkipAppear)` on the host spawns a fresh pawn for a guest's controller,
including the appear effect. `CharacterHelper:IsNeverRevive` is not asked by the partner's revive.

**Mistle internals.** `ProcessInputButtonEvent` (body `0x146A1CB70`) places the player, asks the session to close the
EnemyLevelResetByCheckPoint channel (`0x1408176A0` = CloseOnlineSession(8), session event 0x16), spawns an actor, sets the
Mistle's own state and continues in a callback after the sit-down animation, which opens the menu. On a guest the session part
stalls (0x16 -> 0x19 only) and changing the Mistle's state asserts (`CheckPointBase.cpp:850`, "WITH_EDITOR"). The menu itself opens
anywhere with `BP_CheckpointUIComponent:Open(None, None, 0, None, WDT_CheckpointMenu_C)`. Its entries are widgets
(`WDT_CommonListTextPiece_C_*`; in screen order level up, gifts, storage, teleport, switch partner, presents, tutorial, quit).

**Who owns what for a guest.** His haze lives on his PC (`HumanContextComponent:Server_AddExp` on the host reaches him and leaves
the host's copy at 0). His level as the host sees it (and his max HP, sent back with `Multicast_SyncTotalMaxHealth`) lives in the
host's copy of him. The level getter (`HumanContextIF` base `+0x90`) returns the stored level only when the character is "in
charge" (`0x140456A00`, authority-like); otherwise it derives it from the player data, and the setter writes that derived value
back, so a plain level-up on a guest changes nothing. Level, gifts and equipment are synced once per component at the join
(`ServerInitialDataSync`, sent by `0x140465CA0`, guarded by `bIsInitialSynced`); a guest cannot resend it later. The menu's
level-up message (`0x2c` to `HumanContextIF` components) did not reach the real level-up `0x1405A2E20` in co-op.

**Mistle teleport.** The world is one persistent map (`/Game/Maps/MainGame`) with streamed stage sublevels, but a Mistle teleport
is not a move: it is `CheckPointUIComponent:RequestPlayerSpawnToCheckPoint(FieldID, PointIndex)`, a fresh spawn of the player at the
target Mistle. A solo trace of two teleports saw the characters re-spawn (initial data sync and gift equip multicasts) and no call
to the deferred-teleport functions (`LIBDeferredTeleportManager:BeginDeferredTeleport`, `ScenarioActor:WaitForDeferredTeleportFinished`).
`CharacterHelper:RequestPlayerTeleport(target, location, rotation, controller rotation, bSkipAnimation)` moves a player in place
(used by another modder's test tool), and `CharacterHelper:RequestPlayerSpawn` spawns a fresh pawn for a remote controller. The
native implementation `0x1409A1800(component, FieldID, PointIndex)` gives the destination. A teleport with a guest connected ends
co-op twice: `SwitchToEndCoop` from `0x146678D02` right at the teleport (after an "ending co-op / distress signal" message,
`0x14083A630`), and, on arriving in a stage, the area-entry code (`SwitchToEndCoop` from `0x146D627CF`, then `0x1409F1BA0`, which
shows "multiplayer is not possible in this area" and ends co-op through a Blueprint path). Home Base is a separate map: vanilla ends
co-op and travels there.

**Story cutscenes and memories.** Field cutscenes and boss intros already play with a guest present (both see them). The post-boss
outro (e.g. `Cinematics/Scenario/St09_Mt_Snow/.../BP_ScenarioFlowDiagram_e06700_e06800`) is a chain of native latent waits on
`ScenarioActor`: `WaitForPreparePolyFinished`, `WaitForLargePolyFinished`, `WaitForDeferredTeleportFinished`, then
`ScenarioManager:PlayMemoryResidue` and `WaitForMemoryResidueFinished`, with `bSpawnPlayerOnExit`. With the boss-end kick removed the
host hung on a loading screen at the outro start, before any memory object existed; which wait it hangs on is not known yet. The
vestige restoration screen (`BP_BCRestorationUIComponent`) asks `AppSessionManager:IsCreateSession` and
`AppOnlineWrapper:GetOnlineOtherPlayerNum`, shows "ending the distress signal / co-op" (`MultiplayText_0470`/`0480`), destroys the
session and then jumps into the memory (`JumpToMemory`, `MemoryResidueId`). With a distress signal out, the player cannot try a
memory alone, so this needs a guest to test.
With the kick removed (two-PC tests, 2026-10-29) the boss intro and the outro start normally, the outro's deferred-teleport
driver (`DeferredTeleportDriver`, state `Done`, no pause tokens) finishes, and then the host waits on a loading screen before
`PlayMemoryResidue` until the guest leaves; at that moment the outro plays at once. The wait is in the large-poly loading steps.
The boss's blood code is granted only after the memory. Tracing the `ScenarioActor` wait UFunctions with exec-thunk detours made
the boss intro hang, so trace them one at a time.

**Save system.** Story state is string-flag based (`UAppSaveManager::SetGameProgress`). Saves live in the per-user local app data
folder, under `CodeVein\Saved\SaveGames\<account>\`. `-userdir` is ignored, so isolate test runs by swapping the folder. Copying
`.sav` files between Steam accounts works with Steam Cloud off.

**One-PC testing.** A second copy exits at once on a single-instance mutex; only one copy gets the Steam identity, and a client
without it crashed in native code on `open 127.0.0.1`. A mock `steam_api` is not an option because Denuvo checks ownership through
Steam. Two-player tests use two PCs (one person can drive both with a remote desktop tool).

**Pitfalls.** Lua hooks (UE4SS) froze or crashed this game on `FieldTriggerBase:IsAuthorization`, `AppSessionManager:
GetRescueSignalState` (when a distress signal was sent) and when ten or more death/fade UFunctions were hooked at once (title
screen crash in UE4SS.dll); native exec-thunk detours of the same functions were stable. Accepting a Steam invite or "Join game"
made the test copy quit cleanly and Steam start the real install, which then played on the real save: join test sessions only
through the in-game distress signal.

## What we changed

Three parts: `CoopSeamless` (Lua, host and guests), `CoopProbe` (Lua, read-only state logging) and `CoopNative` (C DLL loaded by
Ultimate ASI Loader as `winmm.dll`, MinHook detours, verifies 16 bytes at each target before patching).

- **Co-op in areas whose boss is dead.** `IsSendRescueSignal` overridden to true, then `OpenOnlineSession(Field)`. Tested with two PCs.
- **Boss-end kick (understood, deliberately kept).** The vanilla kick is the guest's reaction to `MulticastFinishBossBattle(true)`;
  flipping the flag on the guest keeps the guest connected but stalls the host at the outro, which leads into a single-player memory
  sequence. So the kick stays and the guest rejoins after it.
- **Automatic step out and rejoin (CoopSeamless).** A reconciler runs every second and acts only after 8 s of calm (online, not busy,
  no lock, no boss fight, own character alive and not downed, no level sequence playing, the other three channels open; a respawn
  restarts the 8 s). A host without a session calls `Event_CreateLobby(3, false, nil)`; with a session but Field closed it calls
  `OpenOnlineSession(Field)`; a guest who is not connected calls `Event_FindAndJoinSession(nil)` every 25 s. Host and guest mode
  turn on only when a session or connection *starts* by hand; a menu cancel or leave (`DestroyOnlineSessionLatent`) turns them off.
  Two-PC results: see QA.
- **Native features (CoopNative + CoopProbe, off by default, switched in `plugins\CoopNative.ini`):**
  - `rest_in_coop`: answers "no" to the multiplayer checks only for calls from the Mistle's prompt and input functions; the host
    rests with a guest connected and the guest stays.
  - `veto_endcoop` + `spectate_cam`: keeps the session when a player dies for good in a boss fight while another lives. Two veto
    points are needed, `EndCooperativeMode` and the small "switch to end of co-op" function `0x14081BDA0` that a Blueprint-driven
    death path calls directly. While held, the dead player's camera follows a living player (`SetViewTargetWithBlend`) and the death
    overlays (`WDT_FadeScreen`, `WDT_DeathParts`) are hidden. On a boss kill the held guest replays his vetoed leave so the host's
    outro can finish.
  - `keep_dying` (group respawn): vetoes both death paths for the guest's character (host: his pawn; guest: his own pawn) while the
    host lives. Once his revive window has run out, the host removes his body (unpossess, destroy) so the partner cannot revive
    him, he spectates, and the host's next Mistle rest spawns him next to the host with `RequestPlayerSpawn` and the appear effect.
  - `group_teleport`: vetoes the two end-of-co-op calls of a host teleport (only those callers, for 60 s), skips their messages,
    then spawns the guest next to the host once CoopNative sees the host's characters re-spawn (`AppCharacter:MulticastInitialDataSync`).
    `teleport_skip_fields` keeps vanilla behaviour for listed destinations (meant for Home Base).
  - Falls: a guest whose fall the host decides (`TryExecuteDeath` while falling fast) goes straight to spectating: dissolve, body
    removed, back at the host's next rest.
  - `guest_rest`: on the guest, E at an opened Mistle skips the vanilla rest and opens his own Mistle menu; switch partner is disabled
    (it left him on a loading screen). Level-up: the menu's level-up becomes a direct `HumanContextIF` level-up on his own component
    with `0x140456A00` forced true for his pawn during the call (spends his haze, sets his level), then he sends
    `Server_AddExp(0)` once per level; the host (`levelup_relay`) sets the level of its copy with the setter under the same force and
    recomputes the stats, so his max HP updates.

## QA

No automated suite; the QA level is none. Tests were manual sessions on two PCs (host on a full copy of the install with a
save swap and SHA-256 checks of the real saves before and after each run), with logs from both sides:

| Case | Result |
|---|---|
| Guest dies in the field | rejoined automatically after 27 s |
| Host dies | session ended, host signal back 8 s after respawn, guest rejoined 27 s after the teardown |
| Guest's final death in a boss room, then a wipe | rejoined after the fight reset |
| Boss kill | outro and memory played normally for the host; guest rejoined 55 s after the kick |
| Host ends the session through the menu | host mode off, no re-signal |
| Guest leaves through the menu | pulled back (bug); fix written, not yet tested with two players |
| Host rests at a Mistle with a guest connected (`rest_in_coop`) | rest works, guest stays; enemies reset once per session only |
| Guest's final death in a boss room (`veto_endcoop`, `spectate_cam`) | guest stays and watches the host; a wipe still ends normally |
| Boss kill while the guest is held | host outro plays, guest goes home and rejoins |
| Guest dies for good in the field (`keep_dying`) | body removed after his revive window, he spectates, host rest respawns him next to the host, visible, with input |
| Guest at a Mistle (`guest_rest`) | his menu opens; heal sticks; level-up shows on both PCs incl. max HP; switch partner disabled |
| Gifts on the guest | unlock and equip work (vanilla) once he switches to the gift's blood code |
| Host Mistle teleport (`group_teleport`) | guest stays and appears next to the host, within a stage and into another stage; guest sees the world unload for a few seconds |
| Guest falls deep (`keep_dying`) | straight to spectating, back at the host's rest |
| Boss kill with the kick removed | intro, fight and outro start; host waits before the memory until the guest leaves |
| Boss memory together (Ridge, first boss, 12-09) | both walk the memory, start in step, host skips relayed, guest back next to the host |
| Guest saves at his Mistle rest and on leaving (12-09) | his save holds his items after a restart |
| Private matchmaking group (12-09) | only players with the same password find the host |
| Vestige restoration at Home Base, host or guest picks (12-09) | vote, synced start, memory and follow-up scene in step, no crash on the way back; only the host gets the vestige so far |

## How to play

Not released. Install steps and settings are in the code repo's README
([eight8pac/codevein-coop](https://github.com/eight8pac/codevein-coop)): UE4SS v3.0.1 with `HookLoadMap = 0` on host and guests,
the Lua mods, optionally Ultimate ASI Loader + CoopNative, and the same matchmaking password (the automatic search joins the first
matching signal).

## Findings 2026-10-30 (two-PC sessions)

- **Host -> guest channel:** `PlayerController:ClientMessage(FString, FName, float)` is a client RPC every controller has. The
  host calls it on the guest's controller with a marker string; the guest's Lua hooks `/Script/Engine.PlayerController:ClientMessage`
  and acts. Used for the guest's teleport fade (`RequestTeleportFade(ctx, ctx, 48, 0)`, the same arguments as the vanilla
  teleport, then `RequestUnfade(ctx, ctx, 48, 0, 0.5)` once he stands next to the host). Guest -> host: a server RPC on his own
  component with a value no real call uses (`Server_AddExp(-2601)`), swallowed by the host's hook.
- **Outro with a guest:** four `IsOnlineMultiplay` checks in the scenario manager wait for "partner ready / finished" flags
  (+0x20C..+0x212). They are the game's own cutscene sync: once the guest's game runs the same flow (it starts the boss area's
  `MulticastExecuteFlowDiagramWithCallback(3)` itself), the outro plays on both PCs and a skip on the host skips for the guest too.
- **Memory hang:** characters wait for AppBeginPlay until a global counter `NumInCharacterSetupBeforeAppBeginPlay` reaches 0;
  with a guest it stayed above 0 and the host's memory character never started. Resetting it 2 s into the memory fixes the host.
- **Guest in the host's memory (works, 2026-11-02):** the same counter held the guest's memory character on **his own** PC
  (tick not registered, no movement mode), so he floated without control; the same reset on his side lets him walk. The host's
  character could stay unstarted on his PC too (tick switched back on there) and arrived in falling mode without its floor
  (`BasedMovement` did not resolve; set to walking). Host skips are relayed to him and pull him next to the host inside the
  memory; his own skips are ignored. After the memory he is brought to the host only when the host's final cutscene is over.
- **Lock counter underflow:** zeroing those counters while other characters still held their lock flags let them decrement
  again later; below 0 the engine stopped with "BitArrayIndex" (Actor.cpp:88). Clear the holders' flags with every reset and keep
  the counters from staying negative.
- **Second memory in one game session:** a cached pointer to the first memory's (freed) museum actor made the end detection fire
  at once; clear it at every memory start.
- **Home Base mode:** `CharacterHelper.SetRestrictedActionInBaseInfo` with `FCharacterRestrictedActionInBaseInfo` (weapon
  visibility, attack, dash, step, item use, field menu, mask/blood veil visibility); Home Base is FieldID 0 and a separate map.
- **UE4SS crash pattern:** `FindAllOf("SomeComponent")` plus `GetOwner()` on each crashed UE4SS (null read) after characters were
  replaced: half-destroyed components are still listed. Take the component from the character's own property instead.
- **Startup:** creating all MinHook hooks first and enabling them with one `MH_EnableHook(MH_ALL_HOOKS)` took about 0.2 s instead of
  about 7 s (each single enable suspends all game threads).

## Findings 2026-11-04 (two-PC sessions)

- **Post-memory ending:** each Successor boss's memory map has `IsReturn`, which checks a `ReturnFlags` list of broken vestiges
  (`IAF_BloodCrystal_BrokenNormal_*`) and picks `Boss_StXX_Ret` or `_Suc` (found by Rikka230). A full `CheckGameProgress` trace on both
  PCs showed the same answers for all 198 symbols the guest asked, including the vestige check. The difference was timing: the host's
  flag is set in the step after the memory, which the guest's game never runs. So the host works out the result at the kill and
  sends the flag. Blueprint functions could not be hooked on our UE4SS build, and a Lua hook on `CheckGameProgress` froze the load
  (Rikka230); no hook is needed this way.
- **Story sync channel:** `ScenarioPlayerComponent:MulticastSetSyncedSymbols` carries any strings from host to guest. Flags that turn
  true and the whole flag state on join go through it, then `ScenarioProgressLoader:ReloadProgress` applies them to the guest's world.
  Item and weapon pickup flags (`IAF_`, `WAF_`) stay per player.
- **Blood codes:** the `Get_<X>BC` flag alone does not unlock a code. `CharacterHelper:AcquireBloodCode(pawn, article, true, false)` on
  the guest does, with the game's message, but not while he is in a cutscene.
- **Chest contents:** `ItemChestBase.SpawnItemInfos` holds the loot; `ChestBase.ChestState` is 0 closed, 2 opened.
  `UItemComponent:RPCClient_GainItem` **crashes with a weapon article**. `CharacterHelper:UpdateWeaponInventoryInfo` and
  `UpdateJinkakuInventoryInfo(pawn, article, count, degeneration, grind, false)` work, with the pickup message (host, solo).
- **Slow startup was our own Lua:** first engine tick after 80 s with our mods polling during the load, 22 s with them off, 21 s without
  UE4SS. Before the first tick UE4SS has no fast object lookup. The loops now wait for a file the native DLL writes at the first
  tick: 22 s with all mods on.
- **Crash report text can be stale:** a skipped engine check still wrote its "Assertion failed" text, and the report of a later,
  unrelated access violation showed it as the error. Read the `Unhandled Exception` line and the call stack in the crash log.
- **Session search:** `FindSessionsCallbackProxy:GetServerName` returns a numeric ID here, not the player name.

## Findings 2026-11-05 to 2026-12-09 (two-PC sessions)

- **Blueprint functions and the Denuvo stubs:** a script `UFunction`'s native pointer (`Func`, here at +0xB0) holds the *original*
  address of `UObject::ProcessInternal`, a 5-byte `jmp` stub (`0x140E9EAF0` -> `0x149F365F0`). Code that looks for the relocated
  body never finds it; compare against both when swapping `Func` (we gate a memory's zone events to the host's character this way).
- **Server hides a streaming level, the client loses its actors:** when the host's game hides its Home Base levels (a vestige
  memory), the closed actor channels make the guest's game destroy the replicated actors of his still-loaded copy, including a
  level's `WorldSettings`. When the levels are shown again the engine stops at `check(WorldSettings)` in `ULevel::SortActorList`
  (Level.cpp:442). Fix: on the guest, unload those levels (`bShouldBeLoaded = false`) once his memory runs, then one garbage
  collection; they load fresh from disk at the return. Not earlier: a Home Base character still in setup holds the game's appear
  lock, and unloading its level leaves the lock held for good.
- **Starting a memory in step:** `MuseumUtilityActor:IsPlayerPlayable` (the level script's "start the intro?" poll) only says yes
  once the screen's fade is gone. A usable ready point is "the level script is ticking and our character's appear unfade (usage
  101) is held"; hold every unfade on both PCs, give the go when both are ready, then replay the held unfades - the intro starts on
  both after the same 0.5 s. The guest's copy of the level's `BeginPlay` scene can miss its sequence actor (load race); replay it.
- **Special-poly scenes on the guest** (`PlaySpecialPoly`, e.g. a Home Base talk after a memory) run as his own copy and wait for the
  host's character's "playing" state (`0x140901280`) at several points, which comes only after the host's turn and fade - his copy
  runs ~4.6 s behind, one `WaitForOnlineMultiplaySynced` step behind, and deadlocks at its last step once the host's copy is gone.
  Answering that check with yes for a few seconds after the host's go aligns both copies; a copy still waiting after the host's
  ended gets the game's own skip.
- **Vestige restoration:** the restoration screen's `JumpToMemory` (on `BP_BCRestorationUIComponent`) is `RequestLoadingFade`, then
  at its fade end `SetPlaceToGoBack`, `SetForceDisableAll`, `GetSubLevelAndPlayerStartInfo`, `LoadStreamLevel`, `RequestPlayerSpawn`.
  A component made with UE4SS `StaticConstructObject` (kept rooted while its latent trip runs) makes that trip for any memory name,
  so the host's game can start a memory the guest picked. The confirm's Yes can be held for a vote by rewriting the Blueprint's
  `EX_ByteConst` option byte for that one call; after the vote the list's own `RestoreItem()` runs.
- **Server authority:** client-side movement changes on the guest's own character (flying to hold him) are corrected by the host;
  holds and moves of a guest's character must happen on the host.
- **Session restarts:** `OpenOnlineSession(Field)` on a host with a guest connected restarts the session (the guest is dropped). A
  memory closes the Field channel; reopen it only when alone.
- **Private matchmaking:** the game's matchmaking password is the lobby value `CUSTOMSEARCHINT3_i` (99999999 by default). Replacing
  it in `ISteamMatchmaking::SetLobbyData` and in the numeric search filter with a number derived from a shared password keeps
  strangers' signals and searches apart.
- **Guest saving:** `AppSaveManager:SaveASync(ctx, -1)` on the guest writes his own save (his Mistle rest, his leave); hold the
  window close until the save file changes.

## Known issues

- Vestige restoration: only the host gets the vestige; a guest who restores or has the same parts gets nothing yet (the
  reward step's blood code list came back empty).
- Cutscenes on the guest's side are his own copies of the host's scenes (whose character plays the role is still the host's);
  a short jerk of the guest's character as the fade into the Home Base cutscene starts.
- An involuntary session end makes the guest's mod forget that he was a guest (no automatic rejoin until set again).
- A guest joining at Home Base can hit an engine assertion (`Davis`) on his first join with some saves.
- Occasional crashes inside UE4SS (null reads from Lua calls).

## Next steps

1. Rewards for every player who has the vestige's parts and watched the memory.
2. A kit with the new settings (v0.396), then playthrough tests with friends.
3. Cutscene and loading-screen jank on the guest's side; the guest's own copies of cutscenes.
4. A join check on top of the private group, then a 3-player cap.
