# Hard-learned lessons

Drawn from six co-op projects (STALKER, Fallout New Vegas, Dungeon Keeper 1, Ocarina of Time, Animal Crossing, Deus Ex). Each one wasted time or produced a false result at least once.

1. **"No co-op exists" is usually wrong.** Searches on the default branch of a repo missed a complete multiplayer fork that lived on another branch, and a "no working Deus Ex co-op" claim was wrong because an older mod existed. Before telling the owner nothing exists, search forks, branches, release pages, forums and archive.org, state what you searched, and be ready to correct yourself in the open. Finding the existing work early changed the plan from "build" to "revive and extend" every time.

2. **Prove a fix before you claim it.** A "corpse cap fixes the frame rate" claim shipped before any test, and an A/B run with one variable changed showed it did nothing. Every fix needs a before and after run that changes only that one thing, and the claim in the notes should quote the run.

3. **Check the measuring instrument.** A 60 FPS engine cap hid real drops across several runs; a desync log printed turn 0 for every mismatch; a `-level` flag silently fell back to single player so the run "passed" while testing nothing. At the start of each run assert the mode you think you are in, and compare frame time, not capped FPS.

4. **A test that checks once is a flaky test.** One false FAIL came from checking ten seconds after a trigger when the flag arrived a few seconds later. Poll with a timeout for everything, and leave generous slack for late answers under load (client probes arrived late when many processes ran).

5. **Exit code zero is not a pass.** A pipeline through `tail` hid failing builds, and a test runner printed "is not recognized as an internal or external command" while exiting cleanly. A suite counts only if its output proves tests ran; a missing executable is a FAIL, not a skip.

6. **Put the test bot inside the game.** Simulated mouse and keyboard are slow, fragile and take over the owner's PC. A bot in the game's own scripting or code (writing packets, calling script functions, a JSON-RPC bridge plugin) is deterministic, invisible, and can assert against real state. "Needs a human playtest" is a gap to close, not a step in the plan.

7. **Test co-op with co-op.** Single client against a simulated partner finds protocol bugs but not the real ones. Two real clients, comparing shared state (and a lockstep checksum where the engine has one), found the camera desync while possessing, the wrong campaign progress file, and the stats screen hang. Most real bugs were in transitions (map, briefing, level, stats, loss, retry, disconnect, late join), not in plain in-level play.

8. **Mutation twins make tests trustworthy.** Ship a deliberately broken variant with every feature and require its test to fail on it. Add self-checks too: two dumps of one save must diff equal, and a known change must show up in the diff exactly. A test that cannot fail proves nothing.

9. **Never rebuild what you cannot rebuild; add a package next to it.** The original Deus Ex co-op package could not be recompiled (the compiler asserts on a class without script text, and the native DLL has no source), so fixes went into a separate package of subclasses and mutator modules selected by config. The pattern avoids binary compatibility traps and keeps the original intact for comparison.

10. **Single-instance checks come in layers.** Renaming the named mutex was necessary but not sufficient: the second game copy exited silently because of a window-class lookup in the start-up code. Search for every instance check (mutexes, events, window lookups, shared document folders, Steam checks) and fix them inside your own process, not by closing handles in other processes.

11. **Never touch the owner's install, config or saves.** Copy to a test folder, use instance-local INIs and saves, back up before editing, and never set attributes on the owner's files. One experiment set an owner INI read-only and had to be repaired. Also never use reserved save names and never use an old save that is known to crash. MW2 (2009): a test launch without the Steam app id variables made Steam start the owner's real install, which rewrote its config and left a lock file behind; both were put back from a backup taken before the first run. Back up first, then guard every launch.

12. **Never take desktop screenshots.** A screen recorder captures whatever else is on the screen, including a browser or private apps. Use the game's own screenshot command, in-engine capture or logs, tell the owner if anything else was captured, and delete the frames. MW2 (2009): with no console or in-game screenshot reachable, copying the screen rectangle of the game window captured another app lying on top of it; even a topmost capture of the game window shows overlays (Discord) drawn into the game. Delete such shots, keep the rest local, and prefer logs. `PrintWindow` with `PW_RENDERFULLCONTENT` on the game's own window (Shadow of War, D3D11) returned the game's frame without the windows on top of it, but it would still include overlays drawn into the game, so the same rules apply. BLACK SOULS II (RGSS3): early bot screenshots copied the window's screen rectangle and caught Discord and another app on top; switching the runner to `PrintWindow` (flag 2) captured the game window cleanly.

13. **Do not make the owner's PC unusable.** Full-screen launches by test agents were the loudest complaint. Always windowed, minimized without activation, "always active" set so the game does not pause, and a game-slot lease so agents do not launch more than one at a time. Memory pressure from many launches caused the host to kill a suite mid-run; run fewer at a time.

14. **Clean up after tests or you ship your test files.** A test archive left in an add-on made the server checksum differ, and other players saw "different versions". Remove test files, delete screenshots, and compare the installed patch byte for byte with the shipped one before handing anything over.

15. **Delete the log before each run.** A boot test of many levels showed the next level failing with the previous level's error because the log still held it. Other logs only flush on clean exit or rarely; for data you must have, write your own file and flush it. The delete can itself fail: a copy stopped by the previous test may still hold its log for a few seconds, so retry the delete briefly instead of letting it abort the suite, and write the suite summary after every test so a crash part-way keeps the results so far. Example: Spooky Together (`scripts/launch-lab.ps1`, `scripts/lab-suite.ps1`).

16. **Find a hook that actually fires.** In STALKER the obvious per-tick hook (the actor binder update) never ran on a dedicated server; an effect attached to an always-online restrictor did. In another game, client-side binders did not fire while server ones did. Probe each hook with a trivial log line on the exact setup (dedicated, listen, client) before building on it.

17. **Textbook algorithms differ from the game's variant.** The standard LZHUF frequency limit corrupted decompressed output after about 97 KB because the game used a different maximum. When a decoder works for small files and breaks later, suspect a constant, and round-trip test every archive tool (pack, extract, diff).

18. **Do not trust claims in chat or by agents.** A moderator's "new version" was the old files under an unchanged number; a forum "re-upload" was a repost; an agent said the host could not use computers when a test showed it could. Verify by hash, date, version string, or a test, and label what is inference.

19. **Treat tokens and third-party data as radioactive.** A Discord token was pasted into the chat once; that means rotate it immediately. Account tokens in third-party tools also break the platform's terms, so prefer admin exports, bot accounts or manual reading. Never copy handles, IDs, invite links or personal paths into public docs, and do not argue with a safety classifier that blocks bulk collection: hand the step to the owner or find an in-process alternative.

20. **Never overclaim.** Bot-versus-bot runs, a mock Steam, and fixes reasoned from code with no two-player test are all useful, but none is a human or two-account proof. Set the QA level honestly, write only what was actually tested, and keep the open items in your notes or GitHub issues so the next agent picks them up.

21. **Several copies of a single-instance game for automated tests.** Besides the named mutex, check WinMain for a FindWindow(own window class) early exit. Neutralize both inside your own process via IAT hooks, and launch the copies from a long-lived process so they are not killed along with a short-lived launcher's job object. Example: Fallout: New Vegas (fnv-coop).

22. **A copied install is not enough when settings live in Documents.** The Witcher 3 saves its settings from the main menu, so test flags like `-width 960 -height 540` ended up in the owner's real settings file and its backup. Give every test instance its own user folder: hook `SHGetKnownFolderPath(FOLDERID_Documents)` and `SHGetFolderPath(CSIDL_PERSONAL)` in your own process, seed the sandbox with copies of the settings and the one save the test loads, and make the test plugin refuse to start without the sandbox.

23. **Faking focus has side effects.** To keep an alt-tabbed test instance running, The Witcher 3 needed `GetForegroundWindow` faked and `WM_ACTIVATE`/`WM_ACTIVATEAPP`/`WM_KILLFOCUS` filtered. A game that believes it is focused also clips the cursor, warps the mouse, steals focus and reads the keyboard, so in test mode neutralize `ClipCursor`, `SetCursorPos`, `SetForegroundWindow`, `GetAsyncKeyState` and raw-input `INPUTSINK` too, and mute the instance's own audio session.

24. **Two modern DX12 instances can take down the GPU driver.** Two Witcher 3 Remastered instances with ray tracing ended in a device-removed crash and a driver reset the owner could notice. Apply the game's own lowest preset to test instances (expand it from the game's options XML rather than guessing keys), turn ray tracing off, cap the frame rate, and check free VRAM first: desktop apps can hold most of the card.

25. **First-run screens are not yours to answer.** Account-link and telemetry consent screens appear on a fresh launch. Close them in test mode without signing in or recording a choice, so the owner still sees them and decides. System dialogs (for example a one-time "skill points reset" notice after loading an old save) do pause the game, so log and answer those.

26. **Record test video from inside the game, never from the screen.** Agents judge camera and animation work much better from video than from screenshots, but a screen-region capture of a test window on the owner's second monitor also recorded the owner's chat window lying on top of it. Capture frames in your own process instead: hook `IDirect3DDevice9::Present` (vtable slot 17), resolve the multisampled back buffer with `StretchRect`, copy it with `GetRenderTargetData` and write raw frames that ffmpeg turns into MP4 and contact sheets. Example: Clive Barker's Jericho (`native/capture.c` in jericho-coop).

27. **A pawn pinned by per-frame writes can die, and a spawned puppet can end the mission.** In Far Cry 2 the peer's avatar was created from the player's own archetype and moved by writing its physics body every tick at a fixed height. The pinned body took damage and both copies showed "Game over", although every entity check still said valid. Make a puppet invincible right after the spawn (the engine's own event, here `CFCXCountersComponent_SetInvincible`) and keep the writes per frame (about 140 per second) with smoothing; four writes per second looked like teleports and let gravity act between them.

28. **A scan of a live game's memory must not be able to fault.** Walking every committed region with direct reads crashed one Far Cry 2 copy when another thread released a page between the region query and the read. Copy in chunks with `ReadProcessMemory` (a failed read skips the chunk), and install a vectored exception handler that logs access violations, so a crash leaves a record. Many access violations at start-up are the OS or the game handling its own exceptions; log module and offset before you worry.

29. **Find objects by class, not by a pointer chain.** A breadth-first chain from the entity to the physics body (found in one session) broke in the next one, because it ran through lists whose order changes. The body was found in every session by its class (a static vtable) plus the nearest position to the entity. Also dry-run any loop that writes to memory: a helper named `Dir` hit the PowerShell alias, the test measured nothing and left its test value in 244 places because the restore step never ran. Print the first measurement and the first restore before looping.


30. **Do not copy a huge mod archive for every test run.** Each Shadow of COOP test packed a small test archive into a copy of the 4.2 GB mod add-on: 30 s to 2 min per run, and the copies filled the disk until runs failed to start. Loading the test files from elsewhere did not work: xrMPE mounts the add-on last, so a `patches` folder or loose files lose to it, and it reads only the first `-addon=`. What works: keep one permanent copy per test lane, and before each run cut it back to the end of the original archive data and append the new test archive. The build went from minutes to 3 to 4 seconds and a level boot check to about 70 s. Also run offline checks first (seconds): files shipped by two patches, broken escapes in script string paths (`"misc\coop.ltx"` in Lua reads `\c` as `c`), and config references to missing sections. Example: Shadow of COOP (`tools/stalker_xrmpe`, `qa_build.py --lane`).

31. **Bound a function by `.pdata`, not by int3 padding.** A script that disassembled each Crimson Desert message handler "until the first int3" ran straight into the next handler, because MSVC packed them without padding, and borrowed its calls. Two stubbed dev requests were reported as working, and the live test that followed failed for a reason the static pass had hidden. On x64 PE files read the exception directory (`RUNTIME_FUNCTION` begin/end) for exact bounds, and sanity-check that the next function's start is where your scan stopped. Example: Crimson Desert (`games/crimson-desert/tools/re/classify2.py`).

32. **Leftover dev and cheat messages may be stubs in the retail build.** Games that keep an MMO-style client/server split often still register requests like `CompleteQuestByCheatReq` or `ForcePlayStageDevReq`, but in Crimson Desert their handlers only parse the payload and return. Compare each candidate's calls after parsing with a request you know works (here `KillCheatReq`, used by cdmp) before designing on it, and include a stubbed request as the mutation run that must fail. A failure path that returns success (0) means "no answer" is not proof the request was rejected.

33. **A Windows-only C++ mod can be built and smoke-tested on Linux.** cdmp (MSVC, SEH, DX12 hooks) built unchanged apart from one clang strictness fix with clang-cl 19, lld-link and the Windows SDK/CRT from xwin in a container; the MS STL refuses Clang older than 19. Its unit tests ran under the Wine shipped in Proton, inside the Steam Linux Runtime (`SteamLinuxRuntime_4/run -- <proton>/files/bin/wine test.exe`; outside it the loader is missing). The game ran from a hardlinked test copy with its own prefix through `proton waitforexitandrun`, `WINEDLLOVERRIDES="winmm=n,b"` for the ASI loader, and `HOME` set to the one snap Steam uses. Do not wrap a game that has its own windowed setting in a Wine virtual desktop: the two sizes clashed and left a small window on a black screen. Set windowed mode in the test prefix's settings file instead. Example: Crimson Desert (`games/crimson-desert/tools/`).

34. **Diff the whole world between host and client, at every checkpoint.** Per-feature checks ("the client saw the spawn", "the hit landed") all passed in MDK2 HD while the two worlds quietly disagreed. Each game now dumps its world on command (players, puppets, synced enemies with hp, actors, items, doors), a script diffs host against client, and a sweep does that at all 96 checkpoints of the debug menu's list after a little walking and shooting. It found six desyncs in its first runs, among them items made on one side only and enemies with 0 hp on the client. Dump a few seconds after a load: the client finishes loading later, and early dumps show transient differences. Before fixing, confirm which side is wrong with a single-player run. Example: MDK2 HD (`tools/sweep.sh`, `tools/statecheck.py` in mdk2-coop).

35. **Deleting is often deferred: a name lookup in the same frame finds the dying object.** In MDK2 HD the engine's delete only marks a gob, which stays in the gob table and keeps its Lua global until the scene's cleanup. A level script deleted two enemies and made new ones with the same names; the client deleted its copies for the despawns and then bound the new ids to those same dying gobs, so both enemies vanished. Send despawns before spawns, and keep your own "deleted this frame" set that every lookup and liveness check honours. Look out too for sub-objects that carry their owner's name (spawned soldiers had two info-less parts named like them), which make names look duplicated. Example: MDK2 HD (`gob_kill` / `gob_doomed` in mdk2-coop `bridge/game.c`).

36. **Wake the world by the same rule on every machine.** The MDK2 HD room manager wakes the rooms around the camera; co-op added the rooms around each remote player's body. So the host woke rooms by its camera and the client woke them by the host's body. One step put the host's body, but not its camera, inside the next room, whose OnCreate then made seven items on the client only. Each machine now also wakes the rooms at its own player. The same rule applies to any activation, streaming or level-of-detail test that keys off the local camera. Example: MDK2 HD (`bridge/rooms.c` in mdk2-coop).

37. **Give each parallel line of work its own worktree, game copies, ports and kill rule.** Two people (or agents) worked on the same MDK2 HD mod in one working tree; one's half-finished header change broke the other's build, and a test kill step of `taskkill /IM game.exe` would have killed the other's eight test clients. What works: one git worktree and branch per line of work, separate game copies and UDP ports, a kill step that matches processes by exe path inside its own copies, and a heads-up to the others before each test run. Shared per-user folders (settings, saves) still collide, so keep test state out of them or accept it. Example: MDK2 HD (`mdk_kill` in mdk2-coop `tools/mdk.sh`).

38. **A projectile's constructor may not launch it: capture the finished launch, and test flight on the peer.** Some engines create a grenade or sniper round inactive (attached to a hand, no position or direction) and launch it later from an animation key, with aim spread and an arc applied then. A create-only hook sends an inert shot; hooking the constructor and the launcher can announce one shot twice. Hook the final launch step and send its transform, velocity, fuse and the translated owner and target; while replaying, suppress the constructor's own auto-launch and any shooter scripts. A replay log saying "ok" proved nothing in MDK2 HD: bouncing grenades take their velocity from a separate rigid body, so only the sender's grenade flew. Have the real peer retain the replayed object and sample its motion, assert exactly one launch per peer and no damage from the visual copy, and include a client-to-host-to-client case. Example: MDK2 HD (`bridge/shots.c`, `tools/qa_shots.sh` in mdk2-coop; [launch investigation](../games/mdk2-hd/NOTES.md#projectile-launch-replication-2026-10-21)).

39. **Put the pre-launch screen in the proxy DLL, inside the game's first window call.** A launcher for host/join, connection and startup-only settings does not need a separate exe or a Steam launch option: the proxy DLL is loaded before WinMain, so hooking the exe's import of `CreateWindowExA` and running a modal window the first time it is called shows the launcher on the game's own thread, after the loader lock is released and before the game reads its config. Anything it writes (the mod's ini, the game's video line) applies to that start. Draw it with the game's own art read from the player's archive so nothing copyrighted ships, keep a plain fallback, skip it when the platform launched the game to join a session (Steam's `+connect_lobby`), and give it a hidden, command-file-driven mode so QA can screenshot and drive it without a desktop. Example: MDK2 HD (`bridge/launcher.c`, `tools/qa_launcher.sh` in mdk2-coop).

40. **Merging parallel feature branches: read every pair for what they share, not just the conflicts.** Six MDK2 HD branches, each tested alone, merged with only small textual conflicts, yet three things broke without a conflict. Two features defined the same global Lua function, and the last one loaded won without an error. A guard one branch had renamed was copied in its old form by another. A settings screen wrote keys another branch had replaced, resetting values on every start. Two more features read keys that were already taken (push to talk on the ping key). After each merge, list for every pair of features: the keys they read, the settings keys they write, the global names they define, the screen space they draw in and the window or input hooks they change. Then route keys through one rebindable table. Check also that the test run actually loads the new build: here every game had quietly loaded the system DLL instead of the proxy. Example: MDK2 HD (mdk2-coop merges 2026-10-22, `games/mdk2-hd/NOTES.md`).

41. **If every machine already runs the same scripted sequence, sync the start, the skip and the end, not the sequence.** MDK2 HD plays a cutscene as a task list on a gob, and every game runs its own copy, so mirroring frames would be work for nothing. Pause each copy when it starts, let the host say go once the others are ready, make skipping a vote the host tallies (a majority, with a countdown, so one idle player cannot hold the rest), and wrap the sequence's completion callback so the next level waits until everyone has reached the end. For the parts that are interactive (a skydive minigame) let each player play their own copy and show the others as ghosts sent at a few Hz. Check two traps: the key you want to hijack (here the game's abort-movie key) can be quietly rebound by another feature of your own mod and then persisted in the game's settings file, so read the binding back in the test; and messages sent from inside the level-load call carry the old level epoch and are dropped. Example: MDK2 HD (`tools/qa_cutscene.sh`, `games/mdk2-hd/NOTES.md`).

42. **Parallel QA needs separate evidence as well as separate games.** Give every lane its own copies, ports, helper folder and PID file, acquire all lanes before starting a phase, and release partial reservations when capacity is unavailable. Keep machine-specific provisioning behind an optional private command/environment interface. Serialize suites that write shared per-user settings, and isolate a motion probe if contention drops it below its required frame count rather than lowering its assertions. Evidence folders need unique suffixes: two MDK2 projectile variants started in the same second and would otherwise write the same snapshots. Compare the named gate results with a sequential baseline, and force rare event orders directly instead of relying on a broad sweep to reproduce a race. Example: MDK2 HD (`tools/qa_all.py`, `tests/qa_runner_test.py`, `games/mdk2-hd/NOTES.md`, 2026-10-23).

43. **Start a grace window when the player acts, not when the event happens, and test past it.** MDK2 HD frees a hero switched in at a wall by moving it to nearby spots while a move key is held, for a few seconds. Those seconds were counted from the switch, so a player who waited before walking stayed stuck for good. The test pressed keys about a second inside the window and passed until a busy PC delayed the presses. Count a window like this from the first attempt it is meant to help with, and make the test wait longer than the old window so the broken version fails every time, not only under load. Example: MDK2 HD (`tools/qa_char.sh`, `games/mdk2-hd/NOTES.md`, 2026-10-23).

44. **A test that passes can hide a crash after its checks: also check the run lasted its full length.** Jericho's split screen button tests passed for two releases while the game crashed in 4 runs of 6, a second after player 2's melee hit; every assertion had already been met. Fail a run whose game ends early or leaves a crash dump, and log the faulting address with registers from a vectored exception handler in the proxy (the game's own handler shows only its exit path). Here the address led to an engine lookup of "the user of this first-person model" without a bounds check, fed by a trick of the mod's own (hiding a model from one view by giving it the id of a user that does not exist), and to a second one from the game's scripts. Look for every place a fake value you plant can be read back, not only the one you meant it for. Example: Clive Barker's Jericho (`native/split.c` `fp_user_lookup`, `lua/coop.lua` `Coop.usrGuard` in jericho-coop).

45. **Test an update from the state a real player has, not from what the test setup makes.** Jericho Co-op+'s installer recorded its shortcuts as one joined line whenever there were two (desktop and Start menu) and as an empty line with none; the next update then stopped with an error. Every install and update test had put one shortcut in a test folder, which records correctly, so three releases passed. Install the previous published version the way a player does (every shortcut, default options) or reproduce its record exactly, then update, uninstall, and check the record and the files after each step.

46. **Never put a process-local handle on the wire.** Jedi Outcast's movers sent the host's sound handle numbers to joiners. In the joiner's process the same number was a different, streamed voice file that can't loop, and the joiner was dropped on every Bespin level. Indexes into per-process tables (sound and model handles, string-table slots, pointers) mean nothing in another process even on the same PC with the same files. Send the name, or a slot in a table that both sides fill from the same names, and resolve it locally (`CG_CoopBModelSound` in jedi-outcast-coop's fork).

47. **"The player" may be a hard-coded index, on both sides.** In Raven's single-player code the player is entity 0 (`s.number == 0`, `g_entities[0]`, `client == 0`), and the same check means "the host" on a joiner, whose own slot is 1 to 3. Script names (`kyle`) and per-frame updates (only entity 0's script task manager ran) followed the same rule, so scripted doors and troop spawns silently never ran once a joiner had joined. Before fixing bugs one by one, grep for every form of "player index 0" on the server and the client side and decide what each one should mean in co-op. Example: Jedi Outcast (games/jedi-outcast).

48. **Never key a texture (or any GPU object) by its address alone.** A mod swapped a game's font textures for sharper copies, keyed by the Direct3D texture pointer. After a level load the game freed a font and the allocator reused the address for a decal, so letters appeared on the ground under a character. Key by content (a hash at upload time) or drop the entry when the game releases the object. From: Obscure 1.5, reverted in 1.6.

49. **Measure every graphics option before shipping it.** A negative mip LOD bias changed nothing in Obscure because the game sets the mip filter to NONE (logged sampler states), while 16x anisotropic filtering added about 4% detail on angled ground (mean gradient over the same region, A/B with one variable). Log the render state the game really sets, then compare screenshots numerically.

50. **Supersampling an old Direct3D 9 game from a proxy DLL works, if the game's layout follows the bigger buffer.** Enlarge the back buffer, shrink it in `Present` into an extra window-sized swap chain (`StretchRect` LINEAR at exactly 2:1 is a box filter), and make the game believe its window is bigger (its `GetClientRect`, plus its windowed code path), or it draws into a corner. Text drawn 1:1 in pixels needs its own scale (scale each string's quads about its anchor). ReShade then sees the extra swap chain as a second runtime (`ReShade2.ini`) and may need `DepthCopyBeforeClears=1` to find depth. From: Obscure 1.2-1.4.
51. **In Unity the product name, not the folder, decides where saves and settings go.** A copy of Gedonia in a test folder still wrote the real PlayerPrefs (resolution, fullscreen) into the registry: `Application.persistentDataPath` and the PlayerPrefs key `HKCU\Software\<company>\<product>` both come from `PlayerSettings.productName` in `globalgamemanagers`, while `app.info` only moves `Player.log`. Give each test copy its own product name by patching that serialized string in place (a name of the same length class keeps every offset; check the company string next to it before writing), drop a marker file in the copy, and make the plugin quit if a marked copy still resolves to the real save folder. Compare the real saves and registry key with a backup after every run. Example: Gedonia (`scripts/set-product-name.ps1` in gedonia-coop).

52. **Parse numbers from arguments and files with the invariant culture.** On a German Windows `float.TryParse("0.05")` returned 5, so a "5 % packet loss" test option dropped every packet and the run looked like a broken transport. Use `CultureInfo.InvariantCulture` for every number you parse or print in logs, test steps and protocols, and assert a parsed test parameter by logging it back at start. Example: Gedonia (`Plugin.ParseFloat` in gedonia-coop).

53. **Sync sounds where the engine plays them, not per feature.** Remote players and mirrored enemies were silent: player sounds come from animation events (footsteps, swings) and code (jumps, damage), and a mirror skips the AI that plays attack and hurt sounds. A postfix on the engine's play calls (Unity `AudioSource.PlayOneShot(clip, volume)` and non-looping `Play()`) on objects this machine simulates sends the actor id, the source's path below it, the clip name, volume and pitch; others play the clip on the puppet or on the mirror's own source at that path. Skip a clip that source already played locally within a second, because some events (deaths) run everywhere, and cap the rate. Example: Gedonia (`SoundSync.cs` in gedonia-coop, scenario `fight`).

54. **A hook on a notification is not a veto.** In Code Vein the function that writes the visible co-op state is the session state machine's "on enter state" callback. Skipping it when it announced "end co-op" kept the visible state for 11 ms, then the state machine, which had already stored the new internal state, ran its next step and ended the session anyway. Before vetoing, check the previous-state argument of the next call, or read the code that stores the state: block the function that requests the change (here the one that sets the end request flag), not the one that reports it. Example: Code Vein (games/code-vein).

55. **UE4SS key binds reach every running copy of the game.** With two instances on one PC, each F-key press ran in both: the host's "join" tore down its own listen server just as the guest connected, and the guest's "host" re-hosted. Several "join fails" runs were really this. Give each instance a role (lock it on the first host or join key, or read it from a file or the command line) and make every key check it. Example: Genesis Alpha One (`main.lua` role lock in genesis-alpha-one-coop).

56. **A fully black screen with a working engine is often a HUD widget, not rendering.** In Genesis Alpha One both windows turned black when the guest joined. Camera fades, `SetEnableWorldRendering`, post-processing and view targets were all fine; the engine's own `HighResShot` (scene only, no UMG) showed the normal view while the window was black. The cause was a full-screen opaque `Border` (`FadeOutBorder`) inside the single-player HUD that the join left on. When the scene renders but the window is black, list every visible Image/Border under widgets in the viewport (nested user widgets report `IsInViewport() == false`, climb their outers) before touching the renderer. Also: in UE 4.23 `StopCameraFade` leaves the fade at its target value, so it cannot clear a fade to black; use `SetManualCameraFade(0, ...)`.

57. **In single-player Blueprint games the joining player's character may never be initialized.** Movement replicated out of the box, but the guest stood frozen: the game's load flow sets `IsPlayerInitialized`, unblocks input and gives the movement speed only for the player it loaded. Dump the Blueprint bool and number variables of the host's and the guest's pawns side by side (`ForEachProperty` on the class chain) and diff them; the difference is the to-do list. Example: Genesis Alpha One, `IsPlayerInitialized`, `BlockActionFPSPlayerInput`, `PlayerMovementSpeed`, inactive `CharacterMovement`.

58. **Runtime level instances do not replicate, but their names can line up.** A ship built from `LoadLevelInstance` calls exists only on the host. `LevelStreamingDynamic` names its packages `<Short>_LevelInstance_<N>` from a per-process counter, and UE 4.23 has no name override, so the guest gets the host's names only if it made the same number of instances before and loads the list in the same order. Log the names on both sides before blaming a disconnect on them. Example: Genesis Alpha One, 31 instances `_32`..`_62` identical on both sides.

59. **Add native UE4SS hooks one at a time.** Registering a dozen `RegisterHook` calls on engine `UFunction`s at once crashed Genesis Alpha One at the main menu ("Tried to execute UFunction::FuncPtr hook but there was no function map entry"), most likely because one patched exec thunk is shared with another function. `RegisterBeginPlayPostHook`, `NotifyOnNewObject` and `RegisterProcessConsoleExecPreHook` gave the same information (what spawns, which widgets appear, which console commands run when a player joins) without that risk. Syntax-check every Lua file before copying it to the game: code appended after a module's `return` disables the whole mod with one red line in the log.

60. **Check each engine function's `ret N` before calling it from a hook.** In Thief 2 NewDark's MP exe, the "get physics model" function (`0x516c90`) looks like a plain one-argument function in Ghidra but ends in `ret 4` (stdcall). Called as cdecl, every call drifted ESP by 4 and both games crashed on the first in-mission frame. Hooks called from MSVC code also only get a 4-byte-aligned stack, while clang/gcc for i686 assume 16 and emit `movapd` to the stack: build hook DLLs with `-mstackrealign`. That fault shows up as an access violation at address 0xffffffff. Example: Thief 2 (games/thief-2/NOTES.md). The opposite mismatch (a callee that pops an argument you never pushed) shows up when the calling function returns: MSVC's stack check reads its cookie one slot off and the game aborts with 0xc0000409 in `__report_gsfailure`, the same address every time. In Fallout Tactics the Load Game screen function (`0x4ca7b0`, `ret 4`) was called with no argument from a pump hook, and every session played from that screen crashed on its way back to the menu; the WER minidump showed the cookie slot holding the return address one slot up (games/fallout-tactics).

61. **Measure remote movement against the sender's true path, not only against the same instant.** For player avatars, compare each frame of the displayed position with the nearest point of the real path over the last ~1.5 s (path deviation) as well as with where the player is now (lag). Lag is expected, but leaving the path means passing through walls, floating or being stuck. Also log how far the sender travelled and fail any run where they barely moved: a bot script loaded after the game started gave a perfect, meaningless 0. Example: Thief 2 (`tools/qa/analyze.py` in T2MPFix).

62. **A hook can change a function it only passes through, if that function reads stack it never wrote.** In Thief 2 NewDark's MP exe, the remote player steering code (`0x553dc0`) decides whether to pull a moving avatar toward its predicted position by testing three stack floats it never writes on that path, so the leftovers of earlier calls decide. A pure refactor of the hook in front of it, with no change to what it passed on, made avatars trail 3x further behind, and the "stock" control measured through that hook had never been the real game (path deviation max 3.0 through the old hook, 7.7 in the plain game). When a refactor changes a stock or control number, A/B old and new builds split by machine, then read the function's machine code for loads from locals that aren't written first. Measure the stock control with nothing hooked in that call chain (here telemetry walks the engine's ghost table instead), and fix such a bug as its own switchable patch rather than by luck of stack layout. Example: Thief 2 (`fix_steer.c` and `docs/NOTES.md` in T2MPFix, `games/thief-2/NOTES.md`).

63. **Stopping a background shell task may leave its child running.** On Windows, stopping an agent's background Bash task ended the bash wrapper but not the `sh.exe` running the script. The script kept sending stick input to a test copy, and when that copy was restarted it steered the title menu: the copy loaded another campaign and autosaved it into its own save folder. Before restarting a copy, list and stop leftover script processes (Shadow of War).

64. **If the game reaches "the player" through one function, swap what it returns instead of reimplementing actions.** Forager reads the player through `PlayerFind(0)` in 365 functions (about 350 calls per frame). Hooking it to return the current actor, normally the local player and a guest's puppet while the host performs that guest's hit, build or purchase, made the game's own code use the guest's tool damage, skills, buffs and gear; outputs aimed at the player (`GainXp`, `GainItem`, coins, damage) are then forwarded to the guest instead of applied on the host. Keep the hook cheap and restore the actor on every exit path. Example: Forager (games/forager).

65. **A replica that takes damage locally must report it, or the authority's next update erases it.** In Forager a guest's arrows, staffs and sword swings are separate objects that hit the guest's copy of an enemy; the host never heard of the hit, and its next hp update undid it, so only the pickaxe (which sends an explicit hit) worked. Before writing the authority's hp into a replica, compare the replica's hp with the value written last time and send any drop as a hit, and do not count the authority's own hp updates as damage. Example: Forager (`mobs.cpp` in forager-coop, games/forager/NOTES.md).

66. **When an effect "does nothing", log every hop on the live game before reading more decompile.** In Thief 2 NewDark's MP exe, lava did no damage. The decompile of the stimulus code had dropped blocks as "unreachable" and pointed the wrong way. A throwaway logging build then logged each step in the running game: flow propagator, stimulus, receptron, damage effect, damage model, damage filters. Every step worked until a multiplayer-only damage filter, three layers further down, zeroed all damage from Local Only objects. List the chain from the trigger to the visible result, log each hop with its arguments and return value, and read the decompile only for the hop where the value disappears. Example: Thief 2 (`fix_damage.c` and `docs/NOTES.md` in T2MPFix, `games/thief-2/NOTES.md`).

67. **A locked Windows session fails visual and input tests silently.** With the PC locked, Direct3D can't present, so Thief 2 test instances drew nothing and injected input did nothing, and no error said why. Before a live suite, check that the session is unlocked (no `LogonUI.exe` process) and fail the run with that reason if it isn't. Example: Thief 2 (`tools/qa` in T2MPFix).

68. **A fixed resend timer without a send window only breaks on a real link.** On loopback (about 1 ms) every test passed; over the internet through Porthole (about 150 ms round trip) the host's game filled its upload: every unacked datagram was resent every 150 ms, so everything went out two or three times, and bursts snowballed. Cap the unacked datagrams in flight, resend after the measured round trip with backoff per datagram, and send state as changes, not whole (the parts stock, keyed by item JSON, went whole on every change). Keep a headless test on a fake link with a delay that asserts bytes sent per byte of data (here 1.47x before, 1.03x after at 200 ms), and log network use per minute so a player's log shows it. Example: ReStory (games/restory-chill-electronics-repairs).

69. **Over a link that names players by account (Steam), tag each datagram with the game run.** With UDP a restarted client comes back on a new port, so the host sees a new peer. With Steam it comes back with the same account id, and the host's late reliable datagrams for the old run sat in the new run's reorder buffer and would have been delivered out of order. Put a random number per game start on every datagram, plus the number of the run it is meant for, and drop datagrams meant for another run. Example: ReStory (`IdLink` in restory-multiplayer, with a fake-Steam headless test).

70. **Events catch what players do, not what the game does.** Syncing drops left out everything the game makes or moves on its own: a customer's device, bills, cash, licences, a device put on the bench by a button or by unpacking. Add a periodic room list from the host (id plus a short signature per object; the guest asks for what it lacks and removes what the host no longer has, never touching its own hand, bench or unconfirmed moves), and a twice-a-second watcher that reports any change of an object's signature made locally. Example: ReStory (`CoopCensus`, `WatchForChanges`).

71. **Hidden is not removed when the game saves everything it keeps.** Applying "gone" by hiding the object left it in the room registry, so it went into the host's save and every thrown-away box came back the next morning on both sides. Remove gone objects the way the game does (unregister, destroy), and hide only what the other player holds. Example: ReStory.

72. **Decide derived states from the game's own record, in one function.** "On this player's bench" was read from the box's state, which stays "stored" after the box is unpacked on the bench, while the report and the signature computed it differently; the device stayed on the other player's desk and the two copies traded "on a bench" and "stored" back and forth. Use the game's record (`DeviceService.PlacedDeviceContainer`) and one function for reports, signatures and guards; after applying a remote change, give it a moment before reporting it again. Example: ReStory.

73. **Test copies of a Steam build talk to the developers.** Copies of the Steam build ran the game's Unity Services Analytics and wrote engine session files and registry values into the real game's data on every bot run. Switch analytics and crash reports off in the plugin when test flags are present, give test copies their own product name (lesson 51), and compare saves strictly while leaving engine bookkeeping out of the "real data unchanged" check. Example: ReStory (`TestPrivacy`, `scripts/real_state.py` in restory-multiplayer).

74. **A loaded save is not the state it was saved from.** In BattleTech a combat save loaded on the guest put a 'Mech's components back in a different order, so the same seeded critical hit picked a different component, and the full-stat comparison flagged it at seq 207. If the guest joins from a save, have the host load that same save too, so both run from identical post-load state (one extra load on the host), or take the save before anything has happened and have both sides start fresh from it. BattleTech did the first up to 0.0.12; 0.0.13 takes the save at the briefing and the guest loads it as a "restart mission", which launches the contract from scratch, so the host needs no reload and both players see the opening. Example: BattleTech (battletech-coop, "Campaign missions by save").

75. **"Loaded" needs the engine's own signal.** After a Unity save load began, a fresh `SimGameState` existed within 0.1 s, with the default company and 0 funds, long before the save was applied; a check for "new state object exists" passed on the placeholder. Wait for the game's own ready point (here `SimGameState._OnAttachUXComplete`) and assert on a value that only the loaded state has (the company name you sent). The ship-view test compared the guest's company with the host's and caught it in the first run. Example: BattleTech.

76. **IDs from a counter diverge between copies.** New pilots and 'Mechs got `"SGRef_" + ++UIDCount`, so the same hire on host and guest made two different IDs, and a later dismissal sent by ID found nothing. Send the counter value the originating side started from with each change, apply the change from that counter (restore your own after), and give each copy its own range (BattleTech: 1e9 x player index), so IDs made on different copies never collide. Example: BattleTech (`ShipRequests.Company.cs`).

77. **A Harmony postfix sees reassigned arguments.** `SimGameState.ReadyMech(slot, id)` overwrites `id` (chassis ID to storage stat ID) before it returns, and the postfix read the new value, so the host was asked to ready an ID that does nothing. The digest still matched because the guest's test then cancelled the order; only the "refused" check failed. Read the arguments you send in the prefix (`__state`), and fail a test on any refusal, not only on a final-state mismatch. Example: BattleTech.

78. **A layer without commands still syncs well at the function the UI calls.** BattleTech's campaign screens call `SimGameState` methods directly (refits, pilot training, hiring, the store), so there is nothing to lockstep. Patching those game functions (not UI events), sending their arguments as data, and repeating them through the same functions on the other side gave the game's own costs and timers on both copies. Two traps: these functions call each other (`ReadyMech` calls `ScrapInactiveMech`), so send only the outermost call; and suppress capture while applying a remote change, or it echoes back. Example: BattleTech.

79. **A "restart" re-rolls whatever was random.** BattleTech's restart-mission path reloads the mission definition and picks its "any 'Mech with these tags" enemies again, so the guest's restart built 7 actors where the host's launch had 6. When you start a mission on both sides from the same save, send what the host's launch picked (here lance, unit and pilot per spawn point) and write it into the guest's definition before its launch rolls; compare unit counts and IDs on both sides in the test. Example: BattleTech (`LancePins.cs`).

80. **A modding layer can bring its own randomness into a lockstep game.** Fallout Tactics' simulation draws from a per-frame seeded generator, identical on every copy, and yet every fight with NPCs split the copies: FTSE (the community Lua extension) overrides burst fire in `OnBurstAttack` and rolled with Lua's `math.random`, seeded from the clock. Hunting inside the game's bullet code found nothing because the deciding draw was in a script. List every hook a script extender or other mod installs, and make each random draw it makes come from a seed every copy shares (games/fallout-tactics).

81. **In lockstep, a private screen must not hand out entities while shared commands do.** A Fallout Tactics shop pauses nobody, and the shopper's copy creates and destroys item entities with every offer; the other copies only catch up when the shop closes. A give issued by another player meanwhile ran on every copy at the same frame, but took a different slot off each copy's free list, so from then on the copies disagreed about which item was which. The entity log showed it in two lines: the same command, `made 702 ... destroyed 1095` on one copy and `made 702 ... destroyed 702` on the other. Hold the commands that create or destroy entities from the frame such a screen opens until its changes have reached every copy, then run them in order on every copy at the same frame (games/fallout-tactics).

82. **Tie a drift check's bookkeeping to the loaded save, and log when it matches.** Fallout Tactics' drift check skipped every hash at or before the frame of its last correction. A load restarts the frame count, so one correction early in an evening switched the check off for the rest of it, and a real inventory split went unnoticed. Because a match logged nothing, "all fine" and "not checking" looked the same in the logs. Keep every "skip until" marker per loaded generation, and log a line about once a minute when the copies match (games/fallout-tactics).

83. **DirectPlay's TCP provider can block `Release()` for about 3 seconds.** In Fallout Tactics, closing the Multiplayer screen's session search froze the game for 3 s: `dpwsockx` waits (`WaitForSingleObject(thread, INFINITE)`) for one of its own threads, which takes that long to notice the shutdown. Sampling the main thread's stack from a helper thread (suspend, read ESP, map return addresses to modules) found it in one run. Releasing on a thread of its own keeps the game responsive, but creating the next DirectPlay object still waits on the first, so only the parts that don't need DirectPlay (here the waiting message and the save download) get faster. Fixed polling intervals (1-2 s) were the bigger, easier win (games/fallout-tactics).

84. **On Unity 5.x, BepInEx 5's default entrypoint can break every scene script.** Unity 5.4 loads the game's scripts into a child domain, and BepInEx's default entrypoint (`Application..cctor`) ran the chainloader before `Assembly-CSharp` was loaded: every scene logged "The referenced script on this Behaviour is missing!" and the game's Steam manager and other scripts stopped working. Setting `[Preloader.Entrypoint] Type = SceneManager`, `Method = Internal_SceneLoaded` starts the chainloader at the first scene load, after the scripts are bound. Ship that `BepInEx.cfg` with the mod. Example: Rick and Morty: Virtual Rick-ality.

85. **A VR game can be lab-tested without a headset.** Unity's `-vrmode None` keeps the VR runtime from loading. Then fix only what the game needed from it (platform detection, a play-space size wait, the first scene load), and look for the developer's debug input: Virtual Rick-ality's rig has a debug hand controller whose public `isGrabbing` flag drives the real grab, joint and release code. A bot moving the head and hands and setting that flag tests items, hand-offs and levers with several minimized copies on one PC, and the same layer becomes a flat-screen keyboard-and-mouse mode for players. Example: Rick and Morty: Virtual Rick-ality.

86. **Strip a copied game object's scripts in `RequireComponent` order.** The other player's puppet is often a copy of the game's own player model, with its scripts removed. Removing them in any order makes Unity refuse some ("Can't remove TextContainer because TextMeshPro depends on it"), which logs an error each time and leaves those scripts running on the copy. Remove in passes, each pass taking only the scripts no remaining script on the same object requires, and check in the lab that the copy has no scripts left and the game logged no errors. Example: Rick and Morty: Virtual Rick-ality (`Avatars.Inert`).

84. **A pointer seen in one session is not a pointer path.** In Persona 5 Royal, a static (`P5R.exe+0x293EEF8`) pointed at the battle object in every snapshot of one probe and read 0 in the next launch; no code references it. Snapshot one battle in two separate launches, keep only the static -> offset chains that resolve to the right value in both (a depth-3 scan cut 481 chains to 23), prefer statics that code actually references, and read several independent chains with a vote so one stale chain cannot decide (games/persona-5-royal).

85. **A memory read that returns 0 on failure hides your bug as "nothing there".** A Reloaded-II mod kept `Process.GetCurrentProcess().Handle` as a raw handle. When the `Process` object was finalized the handle closed, every `ReadProcessMemory` failed with error 6, and the helper returned 0, which looked exactly like "not in battle" for two playtests. Use the current-process pseudo-handle (`-1`), and log when a read of a static fails, since a static must always be readable (games/persona-5-royal).

84. **Diff a UI-made object against a code-made one when your replay is invisible.** ZooTogether's replayed Zoo Tycoon buildings were in the world list (the layout hash matched) but never drawn. Dumping 400 bytes of a building the player bought and of one placed from code, side by side, showed a screen position at `+0xb4/+0xb8` only the first had: the buy cursor fills it while the player moves the object (`BFEntity::snapToGrid`). Calling that before placing fixed it, and the same diff later showed snapping moves edge objects (fences) half a tile, so their exact position goes back afterwards. Example: Zoo Tycoon (games/zoo-tycoon).

85. **After replaying the other player's action, clear what the game remembers about it.** The host replayed the client's hired keeper, its move and its firing; the host's undo history and map-view selection still pointed at the freed keeper, and the host crashed on its next own build once that memory was reused (3 of 3 runs; bisected by skipping one lab step at a time). Clear the replaying player's undo history and selection after every replayed place, move or remove; undoing the other player's work would be wrong anyway. Example: Zoo Tycoon (`forget_undo` in ZooTogether's `coop.rs`).

86. **A confirmation dialog inside a game call runs nested frames.** Zoo Tycoon's sell asks "are you sure?" and closing an exhibit asks for its name; both pump the game loop until answered, so the per-frame hook that runs your console and network tick is entered again on the same thread and a blocking mutex deadlocks (the stack sample showed `call_next_command` waiting on its own lock). Make per-frame entry points `try_lock` and skip a re-entered frame, and for replays find what skips the dialog: a "confirm before selling" byte cleared around the call, a detour that skips the name prompt. Example: Zoo Tycoon.

87. **When mirroring the host's AI actors, replace drifted ones instead of moving them.** Writing a Zoo Tycoon animal's position directly left it registered on its old map tile, and 2 of 11 lab runs crashed on a later path build; moving it with the game's pick-up and drop left the joining player carrying it, so their next click dropped a copy that was sent back (a loop of keepers). Removing the drifted actor and creating one at the host's spot through the same paths as births and deaths was stable. Also leave alone what the player is carrying and what they placed in the last few seconds, and send only player-initiated removals so each copy's own deaths don't kill the other copy's animals. Example: Zoo Tycoon (`reconcile_living`).

88. **Driving hidden game windows: activate, fake the mouse for drags, and don't trust captures.** With two Zoo Tycoon copies parked off-screen (not minimized, which stops the game loop), posted clicks were ignored by every copy but the last one started until `WM_ACTIVATEAPP`/`WM_ACTIVATE` were posted first. Drags (fences, paths, terrain) and picking the object under the mouse read `GetCursorPos`, not the messages, so a lab-only `GetCursorPos` detour returns a position the test sets (only during drags; left on, it broke plain clicks). `PrintWindow` on the DirectDraw window often returned an old frame (the start screen until the first click), so reading panel state from captures toggled panels shut; click deterministically and keep pixel checks only where a retry is harmless. Example: Zoo Tycoon (`zt_launch.py`, `lab_coop.py`).

90. **Count your Harmony patches at start-up, and fail loudly on zero.** In Superflight the plugin called
`harmony.PatchAll(typeof(Patches))` with every patch as a nested class of `Patches`; that overload patches only the
type it is given, so no hook was live, while the log still said "patches applied" and three test runs passed because
none of their checks needed a hook. The first test that did (a portal flow) failed on every patched behaviour at once.
Use `PatchAll(typeof(Plugin).Assembly)` (or `PatchAll()`), log `harmony.GetPatchedMethods()` with each method's name,
error when the count is 0, and give every patch at least one test that fails without it. Example: Superflight
(`Plugin.cs` in superflight-coop, `games/superflight/NOTES.md`).

89. **Battle bots need real player stats, and a person watching catches what asserts miss.** BLACK SOULS II: a bot that skipped the intro played the placeholder actor (about 27 times normal HP and attack), so every fight one-shot, enemy hits showed "not affected", and a battle suite "passed" without exercising multi-turn sync. A tester watching the visible test windows spotted it, and also noticed that auto-battling bots never open the command menu. Load the real starting characters at a realistic level (read the class curves and the damage formula from the data), keep bot runs visible when someone wants to watch, and add one scenario that uses the real input menus instead of auto-battle.

91. **A failed SteamNetworkingMessages session blocks every channel to that peer until someone closes it.** A session is
per remote account, shared by all channels. In Thronefall Multiplayer a "recent partners" ping sent at start-up timed
out while the friend's game was not ready; the session stayed failed, and the later join handshake on another channel got
`k_EResultConnectFailed` on every retry. Close the session when a send returns `k_EResultConnectFailed`, but do not close
a working one before a handshake: the other side may still hold it and let the new connection time out. And while a join
is in progress, a failed session must mean "retry", not "go offline", or the host ends up with a player whose game never
listens. Example: Thronefall (`games/thronefall/README.md`, fixes 1 and 3).

92. **Put a virtual gamepad at the input library, not at the mod's copy of the input.** Thronefall Multiplayer copies
movement and the night call from Rewired into its own `SharedData`, but reads Interact from Rewired directly, so a bot
that only wrote `SharedData` could walk but never build. Harmony prefixes on `Rewired.Player.GetButton`,
`GetButtonDown`, `GetButtonUp` and `GetAxis(string)` for the named gameplay actions make the game and the mod see the bot
like a pad. Example: `games/thronefall/qa/CoopQaDriver/Bot.cs`.

93. **Profile before optimizing, and look at the C runtime rows first.** Modern Warfare 2 Enhanced's native FSR 3 path ran at 93 fps; a sampling profiler (the render thread's instruction pointer every 2 ms) put half of the samples in one block of `ucrtbase.dll`: a debug `getenv("...")` called twice for every draw. Reading it once gave 155 fps. The same profile showed a Direct3D 12 texture upload that made a buffer and waited for the GPU for every mip level (20000 per level load, 18 s in total); batching them through a persistent upload buffer made the load as fast as Direct3D 11. Both were plain mistakes, found in minutes by measuring instead of reasoning about the GPU. Example: Modern Warfare 2 (`games/modern-warfare-2/README.md`, "The mod's own Direct3D 11 / 12 renderers").

94. **A rendering "fix" can break a screen you did not look at: compare the same frame against the original renderer.** Alpha to coverage for foliage looked right in levels and passed eight campaign maps on bots; a screenshot of the main menu showed the soft smoke turned into hard patches (the game's default 2x anti-aliasing, and the change also hit alpha-tested draws that blend). Capturing the same menu frame on the old and the new renderer side by side, then skipping one draw at a time by texture size (`MW2COOP_SKIPTEX`), found the draw in two runs. Keep a way to capture one named frame and to switch single draws off before a renderer change is called done. Example: Modern Warfare 2.

95. **Search thoroughly for prior art before starting a new project, and ask your owner who they know.** A co-op mod for a Capcom HD remaster was researched for the engine and for the trainer-based local co-op that already existed, then built for a week and pre-released. The next day the owner heard from a friend that another modder was already developing an online co-op for the same game. The announcement was a video on the game's own Nexus page, and early-access streams were on YouTube days before our release. Our search had stopped at a Steam guide and a trainer: the Nexus videos tab, the same author's other mods and YouTube were never read, the hub clone was weeks out of date, and the owner was never asked. The owner stopped the project and everything was deleted. Run the [research.md](research.md) list in full before starting a new project (a new game or a first public repo), ask the owner whom they know, and stop and ask when anything active turns up. Do not repeat it before each release of an existing, advanced mod: its progress is far ahead of any newcomer. Search again only if a project has been paused for a long time. Nexus (403), Steam (429) and YouTube (a consent page) refuse automated reads, but search result titles still show their pages; say what you could not read. Example: a Resident Evil 0 HD co-op attempt that was stopped (no write-up).

96. **When a game keeps "the player" in one variable, answer it per reader instead of rewriting every reader.** Shrek 2's scripts read `LevelInfo.PlayerHeroActor` 1,399 times in 235 classes (enemies, traps, pickups, save fairies, bosses, HUD), so every one of them saw only the host's hero. Instead of patching 235 classes, the mod hooks the one VM opcode that reads an object's variable (UE2 `GNatives[0x01]`, `EX_InstanceVariable`) and, when the variable is that one, answers by who reads it:
    - objects that belong to a player (his controller, HUD, camera) get that player's hero;
    - a hero's own code gets itself;
    - an event about an actor (`Touch`, `Bump`, `HitSHPawn`) gets that actor for a few seconds;
    - other actors get the nearest usable hero, kept for 1.5 s so an enemy between two players does not flip;
    - host-only functions and classes get the real value.

    Two details matter. Key a controller and its pawn on one cache entry, so an enemy's hit check and its damage reach the same hero. Build the host-only list from a decompiled census of every read, not by guessing. Example: Shrek 2 (`native/enhnative.c` in shrek2-enhanced, `games/shrek-2/NOTES.md`).

97. **A copy you spawn misses the values the level set on the original.** Shrek 2 maps set values on the hero they place: double jump 128 for the Steed of one level, fall distance 1000 for Puss in his factory, other run speeds in Castle Siege. Guest heroes spawned from the class got the defaults, so a guest could fail a jump the host made, or die from a fall the host survived. Read the retail maps' placed actors (UELib reads `.unr` exports and their properties) to list such overrides. Copy them from the original at spawn, and send the values the client predicts with (jump heights) to the guest's machine too. Example: Shrek 2 (`EnhancedGame.CopyHeroValues`).

98. **In UE2, a network client that opens a local map can crash while painting the old level's loading screen.** In Shrek 2 a guest sent from the host's level to play the same level's opening alone crashed in `ATerrainInfo::UpdateVertices`, called from `UGameEngine::PaintProgress` <- `LoadingScreen` <- `LoadMap`. A stop in a menu map on the way did not help. Skipping `PaintProgress` (an export of `Engine.dll`, hooked through its jump thunk) while the process is still a network client did. Correction from Ghidra (2026-11-22): the terrain is the network level's own, drawn for the first time by that loading screen, and its heightmap data pointer is NULL because the level's lazy loaders are already detached. Arm such a skip before the trip starts, not in a per-frame tick: the host sent the guest away the moment he joined, and the skip was missing on 4 of 7 trips. Keep the flag and its time in separate variables; `GetTickCount() | 1` with an unsigned age test failed when the draw came in the same timer tick. Example: Shrek 2 (`hook_PaintProgress` in shrek2-enhanced).

99. **In lockstep, cosmetic code can draw from the simulation's random generator, and how often it draws can depend on
rendering.** FTL's sprite animations (random flicker frames, random frame sounds), particle emitters and background
nebula clouds all call the game's one generator (`random32`). Two copies agreed until one fell behind and caught up by
running several frames without a render in between; then it drew a different number of values and the copies split,
with no visible state different at first. A forced hitch (a guest skips a few loops every 97, so it must catch up) made
it reproducible, and a per-caller count of generator calls between hash checks, diffed between copies, named the three
functions at once. Saving the generator state before each of them and restoring it after fixed it. Count calls per
caller, cheaply (a small fixed table, not a map: the slower trace hid the bug), and hash the generator state on its
own so a stream split shows before the game state splits (games/faster-than-light).

100. **A "pause while a window is open" rule breaks lockstep.** FTL pauses its simulation while any window (store, ship
screen, map, menu) is open, so a player browsing the store froze only their own copy. Make the pause come only from
shared things (the explicit pause command, event dialogs every copy opens on the same frame) and let private windows
leave the simulation running (games/faster-than-light).

101. **Resync by reloading a save works only from a quiet moment, and the host must reload too.** FTL co-op repairs a
desync and admits late joiners by sending the host's save to everyone and having every copy, the host included, reload
it and restart lockstep. A save taken one frame into a jump loaded at different beacons on host and guest, so a resync
now waits until no jump is armed or running and no event dialog is open. Reloading also exposed a use-after-free in a
mod's screen code (a stale pointer to the previous game's ship) that the normal quit-to-menu path never hits; clear
such pointers before loading. Version restarts with an epoch number so messages from the old run are dropped, and test
that the drop is needed: without it, hashes from before the restart were compared with the new run (games/faster-than-light).

102. **In UE2, a body's aim bone can turn at a rate that falls with frame rate.** In Republic Commando,
`APawn::UpdateSkeletalAiming` passes `AimSpeed * DeltaTime` as the bone director's rate, and
`USkeletalMeshInstance::UpdateAnimation` multiplies by `DeltaTime` again when it adds that rate up each tick, so the
bone turns `AimSpeed * dt^2` radians a frame. At 30 fps that is about 12 degrees a frame; at 250 fps it is 0.18, and a
partner's body looked up and down seconds behind their view. A log of view pitch, `DesiredRotation` and the gun bone
per frame separated the cases: the target was right every frame, the bone was slow. Script could not fix it
(`AimSpeed` is a "static" property there), so a DLL patches the two reads of `AimSpeed` to return a speed divided by
`dt` for player bodies only, after checking the original bytes. When a body or camera lags only on fast PCs, look for a
rate multiplied by `dt` twice (games/star-wars-republic-commando).

103. **In one-copy split screen, an actor made after your manager's `Tick` is drawn once before you can hide it.**
Republic Commando's split-screen mods hide each player's real first-person shot from the other half
(`bOnlyOwnerSee`) and show a copy from the third-person gun instead. Player 2's input runs after the manager ticks, so
each of Player 2's bolts was visible on Player 1's half for one frame, as a second bolt inside Player 2's gun. Player
1's bolts were fine, which hid the cause. Moving the hiding pass to an `Interaction`'s `PreRender` on the main
viewport, which runs after every actor has ticked and before the scene is drawn, removed it. The interaction keeps no
actor reference between frames, so it survives level changes (games/star-wars-republic-commando).

104. **In one-copy split screen, switch a light off for the other half by its brightness, not its type, and give each
player's light its priority only in that player's half.** Republic Commando's night vision lights a `DynamicLight` at
the player's eye (`PlayerController.PlayerSpotLight`, radius 4000, brightness 200, `bLightPriorityOverride`). The
original split-screen mod's helper turns Boss's light off while Player 2's half is drawn (`LightType` 0, brightness 0)
and back on after. `Engine.dll` keeps a light list per object: up to 32 lights in the order they arrived, of which only
the first 4 light it for real; a light whose priority falls to 0 leaves every list, and an override light always has
the top priority. That gave four bugs, each seen in the owner's recorded play: meshes drew black in Player 2's half
where Boss looked (the dead light kept its override and its slot); with the override cleared, the dead light left
the lists every frame and came back at the end in Boss's half, behind bolt and muzzle-flash lights, so walls went dark
on every shot; with Boss's light left on, its brightness lit Player 2's half in the dark; and with Player 2's light
holding the override in Boss's half too, Player 2's walls flickered as Boss moved. Wall lighting is drawn once and
shared by both halves, so the wall light of one half must be redrawn for the other. What worked: the helper sets only
the brightness to 0, so the light keeps its place; Player 2's light gets the override, and its revision is bumped, only
while Player 2's half is drawn; and an override light always takes one of an object's 4 real places. Each step was a
small `dinput8.dll` or `Engine.dll` patch after checking the original bytes. Wrong guesses came first (the HUD flashlight
projector, motion blur, body shadows); per-half brightness from recorded videos, counted frame by frame, told the
real fixes from the guesses (games/star-wars-republic-commando).

105. **Check that the script engine keeps what you write: Shrek 2's UE2 lost writes into an `array<bool>`.** The mod kept
"this guest's hero is hidden for the host's cutscene" in a dynamic array of bool. The compiler accepted it, but the writes
were lost, so the code that shows the hero again never ran. For three weeks every guest stayed hidden, still and without
collision after each host cutscene. Logs had "hidden" up to 269 times per run and "back" 0 times, and nobody counted
them. `array<byte>` fixed it. Pair every hide/lock/hold line in a log with its release line, and let the test fail when
the counts differ. When a script value matters, read it back once after the first write in a debug build. Example:
Shrek 2 (games/shrek-2, NOTES "A play-test bot plays both sides").

106. **A "missing import" warning at load is a crash waiting to happen.** A mod compiled against an editor's stub packages
can reference a function the stubs have and the game lacks. UE2 loads it with "Warning: Missing Function
KWGame.KWPawnNative.CM" in `Game.log` and leaves the reference NULL. The first `Super.CM()` call crashed the host in
`UObject::CallFunction`, and even an empty override imported the parent function as missing again. Count such warnings
in every test run's log and fail the run on any. Never override a function whose nearest definition is in a stub-only
class. Example: Shrek 2.

107. **When a stock state runs only on the server, send it the input the stock client sets.** Shrek 2's hanging state
(vines, ledges) is not simulated. For a remote player's hero it runs on the server and reads `ShimmyControlRight`/`Up`,
which only the stock input class sets, on the player's own machine. The mod's guest input class neither set nor sent
them, so a guest who caught a vine hung there. List the fields the stock input class writes, find every server-side
state that reads them, and replicate them on change. Also tell the player's machine that the state is running (here a
replicated flag), or its bot and HUD never know. Example: Shrek 2 (`ServerShimmy`).

108. **A bot that plays both sides like players finds what scripted checks miss.** For three weeks most of Shrek 2's tests
started a level from the command line and checked joins, pawns and log lines. Then a bot played host and guest, from the
main menu (both copies started with no arguments, menus and lobby clicked through) and level by level. In one night it
found the hidden guest (lesson 105), a join crash on 2 in about 20 joins, a gate on a trigger that plays no scene, and a
level restart while the host watched a cutscene. To make
it walk at all, it had to steer the way the game steers: a Shrek 2 hero moves along the camera's axes, not the
controller's, so the first bot walked into rocks. It also needed a map of the level from the engine's own traces, since
the dumps hold no geometry. Log each stall the bot cannot solve as its own limit (a HOP that moves the hero), never as a
game result. Example: Shrek 2 (`EnhancedPlayBot`, `EnhancedNav` in shrek2-enhanced; [bots-and-playbooks.md](bots-and-playbooks.md)).

109. **Reset every per-sequence counter where the engine restarts that sequence.** CoD4's single-player client numbers its
reliable commands from the start again at every level load (a death reload, a resync, the next mission), but the co-op
mod's "newest command already run" mark for each player was reset only when a session started. After each load the new
commands looked old and were dropped, so weapon switches, grenades and the key presses that drive scripted scenes did
nothing for as long as the previous level had sent commands, then started working again. Nothing desynced, because both
PCs dropped the same commands. A test that sends commands right after a reload and a level change, and checks each one
ran, found it (seq 13 after 95 in the log); the fix resets the mark at every level start (games/call-of-duty-4).

110. **Keep co-op saves away from the save the main menu resumes.** Writing co-op checkpoints into the game's normal save
folder overwrites the player's own saves, and the engine's "last save" pointer (CoD4: the archived dvar `sv_lastSaveGame`,
loaded by the main menu's Resume) then points at a co-op save. Patch the save path so co-op saves go to their own folder,
keep single player's last-save value aside when a session starts and put it back when it ends (also on the next start,
after a crash). Test it: a single-player save, a co-op session that takes checkpoints, then Resume alone must load the
single-player game and the player's save files must be unchanged. MW2 had the same bug before CoD4 (games/call-of-duty-4,
games/modern-warfare-2).

111. **Keep script patches as data, and prove a rework of them by comparing what the game compiles.** CoD4's co-op mod
first kept its 185 load-time GSC patches as text inside C++ string literals: hard to read and review, and checked only at
run time. They now sit in one patch file per game script (`@find` / `@with` / `@end`), with the logic moved into the
mod's own script modules, so most patches are a one-line call. Two checks made the move safe. A dump of every script the
game compiled, old build against new, over a test run that loads every level: 90 of 90 patched scripts byte-identical,
so the move changed nothing. And an offline checker run on the game's original scripts dumped by the same run: every anchor
found exactly once, every co-op function a patch calls exists. CI runs the half that needs no game files; a mutation test
(a missing `@end`, a misspelt call, a misspelt function name) must be caught (games/call-of-duty-4).

112. **A function replacement registered from a level's script `main()` is gone after a savegame load into a new
level.** Loading a save in CoD4 restores the compiled scripts from the save and runs no level `main()`, so a GSC
`ReplaceFunc` made there survives a death reload but not "continue from the checkpoint" in a new session. Register
replacements from native code after every script compile, the savegame path included, by looking the functions up by name.
Also load the module that holds the replacement: once a text patch that called it became a replacement, nothing in One
Shot, One Kill loaded the co-op radiation module, and its replacement did not happen; only a log line said so. The regression
run's check for that line found it (games/call-of-duty-4).

113. **Values the mod's scripts hand to its native code are not in a savegame: derive them again every frame.** CoD4's
co-op scripts spawn a body for each player and tell the mod's DLL its entity through a dvar, so the DLL can hide each player's
own body on that player's screen. A save restores the scripts' variables and threads but not dvars a script set. After "continue
from the checkpoint" in a fresh game process those dvars were unset on one level, and each player saw their own body's model
around the camera. On another level they happened to be set; why is unknown. The body's loop now compares each value with
its own state every frame and sets the ones that differ. A test that logs the values right after a load, and a frame of each
screen, found it (games/call-of-duty-4).

114. **List every save the engine writes before you hook one.** The co-op checkpoint record in CoD4 hung on the game script's
level-start save function, which turned out to have no caller. The engine writes its own start-of-level save
(`sv_saveOnStartMap`), and on many levels a second "levelstart" autosave follows a few seconds later; neither was recorded. A
session that went on to the next mission and stopped before that mission's first numbered autosave therefore continued in the
previous mission. The engine's log names every write (CoD4: `G_WriteGame '<name>' '<description>'`). After a fix, check that a
save restored from disk does not run the "record this save" code again: here a thread waiting for the start save came back with
the save and tried to record it a second time (games/call-of-duty-4).

115. **To decide whether a partner can continue a save, compare what both PCs hold, not who the players are.** CoD4's co-op
continues a playthrough by loading each PC's own copy of the same checkpoint, so only a partner who holds that copy can continue
it. MW2 Enhanced kept members per save, by a player id and a Steam ID, and asked the host about a partner who was not one. CoD4
runs without Steam and had no player ids. Instead, the partner's lobby ping lists the playthroughs it holds (a random key per
playthrough and the tag of its last checkpoint), and the host starts one from its checkpoint only when both hold the same key
and tag (later the host's lobby learnt to send its copy to a partner who lacks it); the member names stored with each playthrough are only for the menu. A copied game folder or a changed nickname cannot
match the wrong save, and a player whose saves are gone is never offered one the game cannot load (games/call-of-duty-4).

116. **When a test fakes "another player", take away everything the two players share, and check that the log shows the path
ran.** The first CoD4 test of a new partner moved away only the partner's copy of the newest playthrough. The partner still held
an older checkpoint both copies shared, so the lobby, as designed, moved to that one, and the test never reached "your partner
did not play this save". Both games exited cleanly; only the log line of the move showed what had happened. The rerun moved the
partner's whole co-op save folder aside (games/call-of-duty-4).

117. **Test the menus with a fresh profile, not only with the test copies' profile.** CoD4's co-op mission select reused the
single-player act pages, where a mission opens only once the player's own profile has reached it in the campaign. The test
copies carried a profile that had reached Act I, so every menu test could pick its mission. The first players with a fresh
profile found every mission greyed out. The co-op pages now open every mission, and a test sets the progress to zero first
(games/call-of-duty-4).

118. **Find every menu a level opens during a session, and send what it changes through the lockstep.** At the end of CoD4's
first mission the game opens a difficulty popup on player 1's screen, and its buttons run the difficulty commands on that PC
only. The next mission then read a different difficulty on each PC. The tests had stopped one step before that popup, at the
last briefing, so no test saw it. A real pair of players found it. Now the host's choice is sent as a command in the lockstep
frames, and both PCs set it at the same tick (games/call-of-duty-4).

119. **Before hooking a console command, read how the engine runs it.** CoD4's difficulty commands are server commands: their
entry in the client's command list points to `Cbuf_AddServerText_f`, which is a marker, and the command executor checks for that
marker to run the server's own entry (KisakCOD, `qcommon/cmd.cpp`). A hook that replaced the client entry broke the marker.
The command then silently did nothing everywhere, single player included. The hook now sits on the server list's entry. A test
of the command outside a session caught it (games/call-of-duty-4).

120. **To give a second player a copy of a map's movable brush, clone the entity in native code; do not look for a model.**
F.N.G. has one plywood sheet, a `script_brushmodel` of the map, and the second station needed its own. A script cannot spawn
that class, and the level's wooden models did not look like plywood. The models were a green chalkboard with no back face,
pallets and a fence with gaps, and crates. A script model also collides as an unrotated box with no surface type. The game's
`spawn()` (`G_Spawn`, the class name, the class's spawn function) with the source's brush model index gave an entity with the
sheet's look and its wood collision. In lockstep both PCs give it the same entity number (games/call-of-duty-4).

121. **Static props are invisible to scripts: read them from the world asset in game, and never look an asset up every
frame.** The concrete bases at F.N.G.'s first station are static models of the map, with no entity and no script name. A
console command that walks the `GfxWorld` asset's static model list found them by position (layout from KisakCOD). The
second station got them as script models, and the decorative ones in its way were hidden by setting their cull distance
to 0. The first build looked the world asset up from the per-frame network pump. At quit the game unloaded the map, the asset
search waited for it, and the game hung until the test runner's timeout. It now runs only when a level life starts
(games/call-of-duty-4).

122. **In lockstep, count button presses; do not trust that the commands carry them.** While CoD4's partner waits for a frame
from the host, his game time stands still, so every command he makes during the wait has the same time stamp and the engine
runs only the first. On a bad link most short clicks fell into a wait: 2 to 8 of 40 shots happened. A burst of loss longer than
the commands in one packet lost clicks the same way, and so did more than 8 commands in one 50 ms tick at an uncapped frame
rate. Each PC now counts the presses of each button, the partner sends the counts with his input, and the host adds the missing
presses to the next commands of the frame, which both PCs run. The same test then ran 40 of 40 (games/call-of-duty-4).

123. **After a wait for the other PC, do not run every queued frame at once.** CoD4's partner, like MW2's Spec Ops, ran all the
frames that had piled up in one go and was left with none, so the next late packet stopped the picture again: on a bad relay
profile it stood still 69 to 70 % of the time, with steps up to 950 ms. Now the frames above a cushion of 100 ms run at up to twice
the speed, and the cushion grows up to 350 ms while waits keep coming: 7 %, steps up to 58 ms, for up to a third of a second of
delay on the partner's own moves. The state hash is not touched, because only the speed of the replay changes
(games/call-of-duty-4).

124. **Split screen with two client contexts in one process: list what stays shared, and give it one owner.** CoD4's split screen
swaps the whole client state (cgame, entities, client, connection) around player 2's frame, as MW2's does. What is not swapped
broke, each in its own way. Characters were jerky: both contexts stepped and set back one table of animations, 20 times a
second. Models and dying soldiers stretched across the screen: the cache stamp that says "these bones are fresh" was shared while
the memory holding the bones was swapped. A body vanished: the second context freed a model the first one still drew. Guns took
odd poses: one set of first-person weapon models for two players. Before the second context runs, write down for every table it
touches: swapped, or shared and then which context may change it (games/call-of-duty-4).

125. **A Direct3D 9 clear stops at the viewport.** CoD4's split screen cleared each half with a rectangle, but D3D9 clips a clear's
rectangles to the current viewport, which was still the other half's. Player 2's half was never cleared, and the film filter ran
over the same pixels every frame, so the half slowly turned black, white or pink. It came and went with the scene, and switching
glow off "fixed" it once by chance. Set the half's viewport first, clear, put the old one back (games/call-of-duty-4).

126. **An overlay can crash the game with its overlay switched off.** Discord puts `DiscordHook.dll` into every game it knows, and
its `Present` hook raced the game's texture loader after a `vid_restart` on an NVIDIA card: a deadlock, a crash inside the
driver or a failed texture lock, in 3 of 4 runs of a test copy that Discord knew. Turning off the renderer's second thread did
not help. The mod now listens for DLL loads (`LdrRegisterDllNotification`) and makes that one DLL fail to load before its code
runs: 7 of 7 runs passed. Keep a setting that lets it back in. When only some players crash on a settings change, compare the
module lists first (games/call-of-duty-4).

127. **Test the release archive, not the build folder.** CoD4's first release was about to go out without a script the host's
firewall check runs: the packing list had never named it, so every nightly lacked it too, and the test copies did not notice
because they were filled from the source tree. Build from a clean clone, unpack the archives into test copies whose old mod
files were moved away first, run a session from them, and after publishing download them again and compare the hashes
(games/call-of-duty-4).

128. **Two trigger zones that set and clear one flag fight each other once there are two players.** A single-player map turns
something on in one zone and off in the next, because the player is only ever in one. With a player in each, CoD4's flag flipped
every frame, and the scene it drives spawned 260 entities a second until the game ran out of them. Let the "set" zone win while
anybody stands in it. Then search every level script for the pattern, not only the one that broke: CoD4 had it in the color
triggers of nearly every mission (friendlies sent between two node sets every frame), in fog, vision and minimap zones, and in
zones that asked about player 1 only. For a state with more than two values, a zone takes it over only when no other living
player stands in a zone that gave the state in force (games/call-of-duty-4).

129. **In lockstep, find every player setting the simulation reads, and test with different settings on the two copies.** CoD4's
server reads `ai_corpseCount`, each player's own archived option, every tick: with 3 bodies on one PC and 16 on the other, the
state differed at the first wave of enemies and no resync could hold. Every earlier test pair had run on one PC with one set of
options, so none could show it. Give the simulation a fixed value and leave the player's setting alone, then keep a test pair
whose two copies have different options (games/call-of-duty-4).

130. **A test process should outlive one mission and one session.** Each of CoD4's tests started the game, loaded one mission
and quit. Two bugs lived exactly in what those tests skipped. A second session in the same process still held the first one's
map name, and the partner loaded the old mission. In a second mission, player 2 of the split screen stood without a weapon,
because the last input from the old level, with the old level's clock, ran in the new one. A test did host twice, but on the same
mission, where the wrong map name cannot be seen. Keep one test that plays two different missions in a row and one that hosts
twice, with another mission the second time (games/call-of-duty-4).

131. **Click every row of the pause menu on both PCs.** In CoD4's lockstep session "Last Checkpoint" and "Restart Level" ran on
the PC where they were clicked only, and any server command on the partner's PC, the difficulty row too, made the engine run
its prepared frame early: both PCs then waited for good. No test opened that menu, so a first release went out with it. Send the
host's restarts through the frames, make the partner's do nothing but say so, and test every row from both sides
(games/call-of-duty-4).

132. **When things vanish in split screen, look for the engine's fixed limits before its logic.** CoD4 sizes many tables for one
view: lit models, effects' indices, effect pieces, decal surfaces. Over the limit it leaves the rest out and writes one line to the
console, so "invisible enemies" and "missing tracers" were limits, not bugs in visibility. Collect those lines from every test
("alloc failed", "exceed", "LIMIT"), count them, and log how full each table gets. A pool that goes into the saves whole can still
grow in memory if the save is packed back to the old size (games/call-of-duty-4).

133. **Repeat what players do by the hundred: resets, restarts, loads.** A test that resets the graphics device in a loop hung CoD4
at the 157th reset. The original game adds 13 images to a table of 2048 places at every reset and never takes them out, so an
evening of Alt+Tab in full screen ends in a hang nobody can explain. The same loop with the fix ran 450 times. A counter for
the suspect table, printed at every round, shows a leak long before the hang (games/call-of-duty-4).

134. **Test an updater twice: against a fake server before the release, against the real one after it.** CoD4's updater takes its
address and "the version I am" from environment variables. A small local server played a new release, a wrong checksum, an archive
with a path outside the game folder, a pre-release and an older release before anything was public; once the release was out, a test copy that claimed to be the version before it ran the real update, with
one file taken away first to see that it comes back. The first version that has an updater still has to be installed by hand, so
say so in its notes (games/call-of-duty-4).

135. **Test the step from the release players have.** Lesson 134's updater test pretended to be the older version, but it is
the older version's own code that carries out the update. Before CoD4's 0.1.2-beta went out, the published 0.1.1-beta was
unpacked into a test copy, made a co-op checkpoint, updated itself from a local server to the new archives, and the new version
then loaded that checkpoint. It also showed that files the new release no longer has were taken out (games/call-of-duty-4).

136. **A finer texture breaks whatever the engine counts in that texture's pixels.** CoD4 draws its text glow as copies of a
letter moved by two pixels of the font. With a replacement font 2.3 times finer the copies moved too little and showed as
ghosts. Scale such numbers with the font. To match the original look, take the same screenshot in the original game and compare
brightness at set distances from a letter: the first fix looked smooth, but the numbers showed that it filled the holes of the
letters, which the original leaves dark (games/call-of-duty-4).

137. **Compare the input history the engine keeps with the round trip, at the frame rates players run.** CoD4 makes one command per
picture and keeps the last 64 for prediction. A player at 800 frames a second keeps 80 ms, less than a 150 to 600 ms round trip
over the internet, so the partner's prediction lost its own moves: he snapped back and saw his shots twice. Every test pair had
run at 100 to 250 frames. Merge the engine's commands into one per fixed slice of game time (16 ms), and keep a test pair with
the frame cap off through a relay that adds delay (games/call-of-duty-4).

138. **When both PCs predict their own player, run each player's commands against the other player's body where his own PC drew
it.** In CoD4's lockstep each PC draws the other player a little ahead of the last frame. A player who walked into the other
collided, in his prediction, with a body that the shared simulation had somewhere else (4.7 units off on the host), so he was
pulled back when the frame came. Moving the other body to where that PC drew it, for those commands only, made both PCs agree
on contact and kept both players solid; letting players pass through each other would hide it, not fix it. Count prediction
misses per run and test with the rule switched off: host misses went from 10 and 3 to 0 (games/call-of-duty-4).

139. **Check every hook against the exe's bytes, by script.** Two of CoD4's crashes and losses came from hooks that looked fine in
the source. One put a CALL over a function's tail jump: the epilogue had already run, so the rest of the function ran on the
caller's stack frame, and a mission crashed at its start for weeks. Another took over a call site that a module of the base mod
had hooked first, and that module's pop-ups and menu silently stopped. A script that lists every hook, reads the bytes it
replaces and reports tail jumps and shared sites catches both (games/call-of-duty-4).

140. **Every script loop that kills the player must let go of a downed one.** A single-player script that kills the player in a
zone ends when he dies. With last stand and revive he only goes down, so the loop keeps hitting him: CoD4's AC-130 zones, a tank's
gun and a wreck undid every revive a second later, MGs kept firing at the downed player and his rescuer, and one MG trap disarmed
itself after its first victim and left the other player safe in its field of fire. Search the scripts for loops that damage
the player or wait for his death, make each hit only a player who is up and inside, and test each with a second victim
(games/call-of-duty-4).

141. **In lockstep, split the output, not the logic.** CoD4 plays its random ambient sounds from an entity linked to the one player
and sets his zone's reverb and EQ, so both PCs heard player 1's surroundings. Running the ambience only for the local player would
have made the two simulations differ (the random numbers, the spawned entities). Instead both PCs run it for every player, each
player's sound entity is left out of the other PC's snapshots, and the reverb and EQ commands for a player are made on his own PC
only. Test it in a pair with the players far apart and log, on each PC, how far every ambient sound starts from its own player:
2952 units before, 0 after (games/call-of-duty-4).

142. **When you merge input commands, never merge across a change of weapon.** Lesson 137's fix merges the engine's commands into
one per 16 ms. At 300 frames a second the Stinger's fire press and the automatic switch to the next weapon that the player's own
PC predicted after the shot fell into one merged command, and the game changes weapons before it fires: in 12 of about 26 test
runs a shot never left the launcher, while the shooter's own screen showed the launch. Start a new command whenever the weapon
or the offhand changes, and repeat a one-shot weapon test many times, as one run in two passed (games/call-of-duty-4).

143. **A state the server sets must reach the client's prediction in a field the snapshot carries.** CoD4's mod marked a downed
player with a movement flag the snapshot cuts off (it sends 26 bits), so his own PC predicted a crouch between snapshots and the
view shook 20 times a second. On getting up, the commands his PC made before it knew of the revive still asked for prone and laid
him down again, online for a whole round trip. Mark the state in a field that is sent (the eye height target, as IW4 does), and
let the movement code ignore the stance part of a player's commands for a short window after the level changes his stance
(games/call-of-duty-4).

144. **In ENet, give the engine's unreliable world update a channel of its own.** Within one channel ENet sends reliable data first,
and the receiver throws away every unreliable packet that was queued before it. In Metro 2033 Redux a script sent 100 events a
second, and only 12 of the host's 30 world updates arrived, on a line without any loss. With the events sent just before the update 27
did, but a lost event still held the world up until it had been sent again. A connection usually has more channels than the game
uses (the last arguments of `enet_host_create` and `enet_host_connect`). On a second one the joiner's newest state was older than
150 ms for at most 0.1 % of the time instead of up to 3 %, at 60 ms each way and 2 % loss. Count the updates that arrive in the other
game, not those that were sent (games/metro-2033-redux).

145. **Test revived netcode on a slow line before you trust it.** 4A starts an ENet peer with a round trip of 50 ms where ENet uses
500. On loopback and LAN nothing shows. At 120 ms every answer looks like a jam, the packet throttle falls to 0 within 0.2 s, 31 of
32 unreliable packets are dropped and one packet per round trip is under way: the joiner waited 25 s for the world. Opening the
throttle when the peer connects, and never stepping it down, made it 2 s (games/metro-2033-redux).

146. **A multiplayer flag switches the rules too.** In Metro 2033 Redux 223 functions read it, and many play deathmatch: no third gun,
dropped guns vanish after 10 s, everything in the shops is free. Clearing the flag is no way out, because the network runs only while
it is set. Point the single checks at a byte that is always 0 instead, one by one, each with a test. List every place that reads the flag
and judge each once: 25 had turned up one by one in tests, and going through all 248 found 14 more, down to what a monster does while
it has nobody to hunt (games/metro-2033-redux).

147. **Let a program compare the two games' memory; two screens look alike long before they are.** A read-only tool that walks both
games' entity tables and compares place, pose, guns with their rounds, lamps and items found what no screenshot had shown in Metro
2033 Redux: the joiner's eyes 20 cm too low in one scene, soldiers in cover on one side only, magazines with other counts. Let it
run in every level, and check the tool itself on a pair that is known to agree (games/metro-2033-redux).

148. **List what the engine does only once, when a level starts, and do it for the joiner too.** A body that comes later has missed it.
In Metro 2033 Redux 21 script blocks per player run at that moment. Without them the joiner could be killed in one burst where the
host is held at the brink for three seconds, and choked in air that the host breathed freely. Compare the state of the two bodies'
own scripts, block by block, right after joining (games/metro-2033-redux).

149. **Count whom the monsters hunt.** A fight looks right on the host's screen while the joiner walks through it untouched. In Metro
2033 Redux 193 scripts in 18 levels lock their monster onto "the player", "somebody is close" waits at the host's body only, and the
one a scripted blow hits is looked up once and kept. A read-only tool that prints, for each monster, whom it is after and who was
nearer showed it at once; after the fix the nearer player was passed by for 0 % of the time (games/metro-2033-redux).

150. **Don't sync random numbers, sync the order of the choices.** Each game picks one of several clips for idling, attacking and
dying, and 332 functions of 4A draw from the same generator, so its seeds can't be kept equal. Let both games work the choice out from
what both know: the creature's id, the name or size of the group, and the host's clock in windows of some seconds. Counting the picks
instead fails, because the two games don't pick equally often (69 % the same, with time windows 90 %). Look for a second pair of
dice below the first: here the animation graph has its own (games/metro-2033-redux).

151. **Measure what the mod itself costs per frame.** A search for an entity by its id that walks the table from the start is harmless in a
menu. In a level with 8,000 entities and scripts that ask 170 times a frame it cost the host 1.4 ms in every frame and hitches of
17 ms. The table was sorted, so halving it made that 0.12 and 1.5 ms. Put timers around the hooks that run every frame and log the mean
and the worst frame (games/metro-2033-redux).

152. **What single player forgets on loading a save, a late joiner never sees.** The joiner starts from the host's save, and a save leaves
out what its authors thought unimportant. In Metro 2033 Redux that is all scenery: lamps the host had switched off shone for the
joiner, and the smoke of a wreck was missing. Where a state is saved it may be the wrong one, "shines right now" instead of "was
switched on". Compare the memory of both games before the joiner leaves and after it is back, class by class, and write what differs
from the level's start into the joiner's save only (games/metro-2033-redux).

153. **Count the shots of other people's copies.** An engine that networks creatures sends "he fires", and a copy still shoots as it likes.
In Metro 2033 Redux a soldier's copy had bursts and pauses of its own, passed the order on in 4 of its 18 states, forgot the last shot
before a reload and had no enemy to aim at: the joiner saw 39 to 74 % of the shots. One log line per shot in both games, with shooter,
place and direction, matched by time, showed each cause; now all of them are there. Look at the damage as well: what the copies hit
counted too, a tenth more for both players (games/metro-2033-redux).

154. **Two games play the same motion at two speeds.** Trains, lifts and whole chases are often plain animations of scenery that nobody
syncs, and each game winds them on by its own clock. Every long frame holds one of the clocks up: after a minute a hundred things of
one level were 0.2 to 0.7 s apart, a trolley up to 1.8 m. Send the second of each long motion once a second and let the client catch up a
little every frame: 4 to 18 ms. Read how the engine fires the events that hang on a motion before you move its second, or some get
lost (games/metro-2033-redux).

155. **Your PC has a C++ runtime that the player's PC lacks.** A DLL built with today's Visual Studio needs a Visual C++ runtime that is
[at least as new](https://learn.microsoft.com/en-us/cpp/porting/binary-compat-2015-2017), and Steam installs only what the game asked
for, for Metro 2033 Redux those of 2010 and 2012 (`SharedDepots` in the game's `appmanifest_<appid>.acf`). It works on every PC that has
Visual Studio or a recent game, so no test at home finds it. Link the runtime into the DLL (`/MT`, in CMake
`CMAKE_MSVC_RUNTIME_LIBRARY`), don't call `DisableThreadLibraryCalls` in such a DLL, and look at its imports before you ship: only DLLs of
Windows itself should be left (games/metro-2033-redux).

156. **Showing friends what you play needs no library and no work for the player.** Discord's app listens on the pipe
`\\.\pipe\discord-ipc-0` and takes [JSON](https://github.com/discord/discord-rpc/blob/master/documentation/hard-mode.md): about 100
lines of code and the public id of one application that the mod's owner makes once in Discord's developer portal. On Steam a mod can set
the text under "View game info" and `steam_player_group`, which puts the players together in the friends list. A line in that list needs
texts that the game's publisher has uploaded; ask
`https://api.steampowered.com/ICommunityService/GetAppRichPresenceLocalization/v1/?appid=<appid>&language=english` whether there are any.
Give the player a switch for each, and keep test copies away from Discord, or every test run shows on your profile
(games/metro-2033-redux).

157. **Compare the exes of sister games before you plan a port.** Metro: Last Light Redux looked like a second job as big as the
first. Without Steam's wrapper its `metro.exe` equals that of Metro 2033 Redux in all seven sections, byte for byte, so every
address, structure and hook holds, and a port is about levels, names and scenes. On disk the two files differ, because the wrapper
encrypts the code: two different hashes prove nothing. Unpack both and compare section by section; that takes a few lines of
Python and a minute (games/metro-2033-redux).

158. **A comparison of two games finds differences, not what is wrong in both.** Tools had compared all 27 levels of Metro 2033
Redux in thousands of values when two people played for a few minutes and found four faults. Loot went to whoever came first: the
same in both games, so nothing differed. The other player's hands did nothing: first-person hands exist in one game only, so there
was nothing to compare them with. The mouse stayed free after Alt-Tab: that can't happen to a bot with a virtual gamepad. Only the
fourth, people moving out of step, was a difference, and it took a tool that samples both games 60 times a second; the others had
looked at single moments. Write down what a player sees, touches and gets in the first five minutes, and look at each point on
film from the other player's side (games/metro-2033-redux).

159. **Let both players press the key at one thing in the same moment.** Between the key and the script that takes hold of its
user lie one or more frames, and until then the thing still looks free. In Metro 2033 Redux the second player took it over, the
script waited for an answer from the wrong game, and a mounted gun was dead for both. Now whoever comes first has it for a second.
The test: 30 rounds at one thing, the two presses 0 to 110 ms apart, and in each round exactly one player has to get it
(games/metro-2033-redux).

160. **What a mod puts into the game's objects can end up in the game's save.** A save of Metro 2033 Redux holds the links between
the blocks of every script. While the joiner used something, the mod's own links stood there, and the engine left those out of the
save. Nothing was wrong to see until the next death: after the checkpoint every door, switch and gun that the joiner had used was
dead for both. Put the engine's own values back while a save is written, and test each feature as a row: the joiner uses it,
checkpoint, death, both use it again (games/metro-2033-redux).

161. **A late joiner gets the past in one frame, and the order may turn round.** 4A keeps requests to attach and to detach in two
queues, and works off all detaches of a frame before its attaches. The host had hung a man on a camera and taken him off two
seconds later. A joiner got both in one frame and kept him hanging, 10 m from his place. Send a joiner the state instead of the
history, or let an event remove the opposite one that is still waiting. In the test, join in the middle of a scene and compare
what hangs on what (games/metro-2033-redux).

162. **Down instead of dead: change the decision, not the hits, and leave the other deaths alone.** In Metro 2033 Redux one
function decides that a hit was deadly, on the host only. There the player gets 0.01 health and lies down, and belongs to no team,
so that monsters and soldiers let go by themselves. What kills without a hit stays deadly: bad air, water, pits, and scripts or
monsters that hold the player's camera, because these go on as if the player were dead. Get everybody up before a checkpoint is
written, before a level change and before a scene. Test the odd places too: at a mounted gun, on a ladder, both down at once (see
lesson 140) (games/metro-2033-redux).

163. **Count the level scripts by class, offline, before you mend levels one by one.** The 27 levels of Metro 2033 Redux hold
159,609 script blocks. Each starts with the CRC32 of its class name, and the names are strings in the exe, so a small reader
counts them in seconds without the game; check it against one running level. Following the links from every zone that waits for
"the player" shows what it starts, from the end of a level to a hint. Of 3,347 such zones 1,400 already count either player,
through a few rules by kind at the one place where the engine asks who has walked in. The rest is a worklist by kind, not by level
(games/metro-2033-redux).

164. **Decide for each kind of trigger whom the story waits for.** Level scripts of a single-player game know one player. In Metro 2033
Redux "the player walks into this zone" means five different things for two people: either of them (people speak, enemies wake up, a
scene begins), both (the way out, a lift, a train), each for themselves (light, colours, slow steps, drops on the visor), whoever
stands in there (fire, falling rocks, lightning), and now and then the host alone (a script that somebody has to survive). What a
zone leads to in the script graph tells its kind, so a few rules sorted the 3,347 zones of 27 levels, and 26 are left for the host
alone. Let the mod log its verdict for every zone and read that list, level by level, before you play them (games/metro-2033-redux).

165. **A wait for the other player has more than one end.** They come. They never come: after 20 seconds the story goes on and brings
them along. Whoever came first walks away again. The other one stands two steps beside it. One of them opens the menu, and the clock
has to stand still. The other one leaves the game. Each of these was a bug in Metro 2033 Redux at some time: a way out that somebody
had stepped into and out of could never be used again, a train left with the partner on the platform, and a wall stayed open for a
partner who was gone. Write them down as test cases when you write the wait (games/metro-2033-redux).

166. **A script that puts "the player" somewhere can only have one place in mind.** A train with two wagons has a floor in each, and the
script puts its player on the floor of the wagon they get into. With one of two people in each wagon both were on the floor that came
last, and one of them fell through the train, in both games. Doors, signals and speech can be told to both games as they happen.
What holds a body (floor, seat, vehicle, camera) each game has to decide for its own player, from where that one is
(games/metro-2033-redux).

167. **Look at the single-player game after an evening of co-op.** The Metro 2033 Redux mod had a save of its own for its
checkpoints. The save that the game writes when a level begins still went to the single-player slot, and the difficulty of the
co-op game stayed in the options for good. No test had looked, because all tests were about co-op. List what the game writes to disk
and to its settings in a session, and compare it with the state before (games/metro-2033-redux).

168. **Let the same shot count in single player and in co-op, and compare the numbers.** The trolley ride of Metro 2033 Redux is lost
when the pursuers' bullets have hit the trolley 40 to 70 times. With two players each bullet counted three times: hits that came out
of the network's queue skipped the engine's check for weak ones. Shots at the pursuers' vehicles did not count at all, because the
queue only took hits on creatures and loose things. Neither looks like a bug, only like a hard level, and it took a person who died
there six times in a row to ask. Read the counters that the level scripts keep, once in each mode, with nobody playing in between
(games/metro-2033-redux).

169. **"It always comes first" is not an order.** The host of Metro 2033 Redux tells the partner "the lift leaves with you" and
"come here, into the lift". The second message was sent later but carried out earlier, because script actions waited for the next tick
on the other side. Every test passed for a day. Over a line that loses packets the two came one tick apart once, and the partner was
tied to a lift that was 60 metres away and fell out of the world. If one message needs another one to be done first, send it first. To
test it, build a version that carries both out strictly in the order of their arrival: the rare case then happens every time
(games/metro-2033-redux).

170. **What a save leaves out has to be missing everywhere in it.** A checkpoint of Metro 2033 Redux must not hold the partner's body, so
the mod skips that entity while the engine saves. The same file also holds a list of timed calls, and a sound that was still
waiting for that body was saved as "call this on entity 1B1A". The loader looked the entity up, got nothing and crashed, at every
load, because a checkpoint is what a death loads. A sound has to wait in just that moment, so hundreds of deaths in tests went well
first. If you filter an entity out of a save, look for every other list in it that names entities: timers, queues, script
references. Then make the rare case by hand: put such an entry there, save, load (games/metro-2033-redux).

171. **A player who falls out of the world is alive and moves.** The walk through all 27 levels of Metro 2033 Redux asks
whether both games run, whether there was an error and whether the partner can move. In one build the partner fell for ever
from the first second of a level on, and the walk passed, because a falling body moves. Only the comparison with the numbers
of the walk before showed a player 770 m deep. Write the distance between the players into every summary line, with a loud
mark for the height. The cause is worth a look as well: the level's script puts both players on a trolley and takes them
along 50 ms later. A new rule asked who was not on it yet, and it asked the partner's copy, which the network had not moved
yet. When the game has just moved the players itself, the copies are the last to know. Then count only the passes that met
the bad order: the fall took a partner who was in the level a few milliseconds before the script ran, and three of our first
five passes with the fix had the other order, in which the broken build passes too. Let the test print the order it met, and
slow one of the two copies down to get the rare one (games/metro-2033-redux).

172. **A store's overlay can turn a proxy DLL into an endless loop.** Our mod for Metro 2033 Redux comes in as `dinput8.dll` and hands
`DirectInput8Create` on to Windows. With the game from the Epic Games Store every start ended after five seconds with a full stack.
Epic's overlay replaces `GetProcAddress` for the whole process, and for this name it gives out a function of its own, which calls the
one that the game has imported. That is ours, and ours had asked `GetProcAddress` for the one of Windows: the two called each other
for ever. A proxy should read the address out of the system DLL's export table itself. The overlay is only there when the store's
launcher is installed, so a test on a clean machine does not find it (games/metro-2033-redux).

173. **Compare the exes of two stores before you say "Steam only".** Section by section, Epic's `metro.exe` is the one of Steam without
its DRM, so every fixed address holds, and the mod needed one more accepted image size. What differs is around the game: where the saves
are (cloud or plain files, here with a checksum behind them), who knows the player's name, and that there are no lobbies. Look for
every call of the store's API in your own code: each one needs an answer for the player who does not have that store
(games/metro-2033-redux).

174. **Test with a player who has nothing.** All our test copies of Metro 2033 Redux had an old single-player save. A copy with co-op
saves only could not load one of them: the engine drops the load command as long as it knows of no save of its own. Everybody who
bought the game to play it together would have met that on the second evening, and no test had. Keep one test profile that is empty,
and begin with what such a player does first: new game, quit, start again, go on (games/metro-2033-redux).

175. **A check must not find its own error message.** Our helper waits for a line in the log and prints it, or else "TIMEOUT waiting
for /that line/". A new test searched this output for the line, and so it passed when nothing had happened. Break the thing on purpose
once and see the check fail before you believe that it passes (games/metro-2033-redux).

176. **Show the other game's world by the sender's clock, not by when a packet came.** 4A's engine gives each state the time it arrived
at, less half the round trip, and shows what was 50 ms ago. Over Wi-Fi every packet that came unevenly made an uneven step, and
between two packets bodies ran on by guess. The mod now puts the host's game clock into each packet and moves it into our clock by the
delay that nearly all of the last 64 packets kept. A walking friend was more than 2 cm off their path 105 to 206 times a minute on a
good line, now 16 to 41; on a bad one 528 to 949 times, now 48 to 89. The delay grew by 35 ms on the bad line and fell on the good one.
Three traps: a long frame of your own game looks like a slow line and makes everything late for seconds, so count what your clock
loses; a pause is not such a loss; and when both games stall at once there is nothing to correct (games/metro-2033-redux).

177. **Two motions that belong together need one clock.** A man pumps the lever of a handcar. In the host's game the script starts his
motion and the lever's loop in the same frame. In the partner's game each of them starts when its own message arrives, and they stay
0.25 to 0.38 s apart for the whole ride, another value each time: the hands slipped up to 58 cm along the bar. Both motions had
passed every test for "in step with the host", because each was close enough alone. Look for loops of things that somebody holds, tell
them as a pair, and set the thing by the partner's own copy of the person (games/metro-2033-redux).

178. **Let the partner load the next level while the host loads it, and connect afterwards.** The engine tells a client about a level
change once the host's load is over, so every change cost the partner 5 to 12 s more. What takes the time is reading meshes, textures
and sounds, and they stay in memory. So the partner's game loads the same level by itself, holds it still behind the loading screen, and
throws it away when the usual join brings the host's world: 1.7 s from the host's key until both play. The loading itself was the smaller
part, the ways out took longer: the host leaves meanwhile, crashes, takes four minutes, starts another level; the partner leaves, dies, has a menu
open; the lobby closes; the news comes together with "I am ready". Write that list first, one test for each
(games/metro-2033-redux).

179. **A snapshot and a queue of events are two truths.** When a player leaves, the engine queues the order to remove their body. Who
joins gets the world written at once. While the host's game is held the queue waits, so a player who came straight back found their own
old body in the new world, the host gave the numbers of its things away again, and the newcomer's game took one of those things for
itself and crashed. With two players we had removed the body at once, because nobody was left who needed to be told. With three somebody
is, and the bug was back. Leave out of a snapshot whatever has an order waiting against it. Here the engine had a mark for that, set in
the same call that queues the order (games/metro-2033-redux).

180. **From two players to three: every "the partner" in the code is a question.** Which one? Any? All? What the state of one guest
overwrites, what a guest says about themselves and nobody passes on, what is made anew for a late joiner and disturbs the other guest,
waits that end when the first one is there. We gave each person one number for the whole session, and made each place that said "the
partner" name one. It paid off for two players as well: two rare bugs (a jam in ENet's send window, a lost packet at a level change)
showed up with three, and had been in the released version all along (games/metro-2033-redux).

181. **Let several agents review alone, and let them look again after your fixes.** Four agents of two models got the same brief for the same
diff and could not talk to each other. The first look found eight bugs, three of them named by two reviewers, the others by one:
what only one of them says is as often right. The second look, at the fixes, found a new bug that a fix had brought in, and all four
named it. The live tests had passed before both looks, because nobody had thought of testing a level change with the chat open, or a
pause with a long frame in it. Turn each finding into a test that fails first (games/metro-2033-redux).

182. **A store you have no account for can be played by a stand-in.** The Metro exe picks Steam, Epic or GOG by the library that it finds,
and asks GOG's `Galaxy64.dll` for eleven functions by name. A stand-in of one small file that answers "nobody is signed in" was
enough to test new game, saves, level change and joining in a copy of the GOG version. The order of the virtual functions stands in the
store's public headers. Say in the release what this does not cover: the store's own library, a login, its overlay
(games/metro-2033-redux).

183. **An open point turns into "known, harmless" when notes are rewritten.** A walk through all levels with three players logged "no copy
of <thing>, it is not here" in a guest's game. The note said "still to be looked at". Three summaries later it said "on purpose", and
the next walks passed with it. It was a real loss: the message with the other guest's things had arrived in time, but it waited until
our own player existed, and two guests who arrive in the same second get their bodies 24 ms apart. In 3 of 10 arrivals the third player
saw the second without any gun for a whole level. Write down why a warning is harmless, or that nobody knows yet, and never drop that
half. And with three players test guest against guest, with both arriving at once: ours had always come one after the other
(games/metro-2033-redux).

184. **On one PC, test who can join whom through the PC's own LAN address, not through 127.0.0.1.** Our release promised that a friend
without Steam can join by address a game that was started from a Steam lobby. The tests had done exactly that, three copies on one PC, and
passed. But while the host has a lobby it listens on 127.0.0.1 only, so that no firewall asks, and nobody on another PC could ever have
come in. A reviewer who only read the code found it, after the release. With the PC's own address the same test fails at once. Write down
for every mix of players on which address the host listens, and ask the system for it, not the code (games/metro-2033-redux).

185. **What a game does to its player every second, it does to the copy of the other player, too.** Both games drained the lamp battery of
every body, but only one's own player pumps it up again. After a quarter of an hour the partner's lamp was dark on your side for good, and
the sign "charge it" came up on your screen for their battery. No test had ever kept one body for so long. Make a list of all that falls
with time (battery, filter, air, oxygen, stamina) and ask for each: who fills it up on the copy? Then set it close to its end by hand
instead of waiting for it (games/metro-2033-redux).
