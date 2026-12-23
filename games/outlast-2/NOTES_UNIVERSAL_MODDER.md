# NOTES_UNIVERSAL_MODDER — universal-modder toolkit for Outlast 2 co-op

Setup and research only (2026-12-21). No game was run or touched. No fal key.

- Clone: `<coop folder>/universal-modder` (MIT, commit `a34eae7`, CLI 0.2.0).
- Install: `uv` in `%USERPROFILE%\.local\bin`, `um` installed with `uv tool install` (same folder, on user PATH).
- `um win setup` done: PowerShell tools + ffmpeg with gfxcapture in `%LOCALAPPDATA%\universal-modder` (encoder h264_amf).
- `um win ps` works with no fal key. `um win shot` / `record` / `drive` / `kb` / `scan` / `sprite` / `backup` / `video` use no fal key.
- Fal key is only for `um fal` (generated art, textures, 3D, SFX, music, voice, video), a paid API. `sprixen` and `voidless` are separate paid keys. None needed here.

## What applies to Outlast 2 (UE3.5 x64, native DLL proxy on `dinput8.dll`)

- **`um win shot` / `record`** — capture the game window through ffmpeg gfxcapture by exe, hwnd or title. Does not focus the window, does not move the mouse (`capture_cursor=0`). Good for evidence screenshots of the spawned hero clone. Needs a window that redraws (not minimized/paused). Warns if Auto HDR is on for `Outlast2.exe`.
- **`um win drive`** — WinDrive sends input with SendInput only while the target is the foreground window, and `focus` brings it to the foreground. It takes the window's focus and moves the real cursor for `move`/`click`/`drag`. Not safe to point at a live game another chat owns. `rect`, `title`, `fg`, `idle`, `untop` are read-only.
- **`um win kill <pid>`** — kill by exact PID only, never by name pattern. Use for the game's crash reporter if Steam refuses to relaunch.
- **`um kb search` / `kb new` / `kb check`** — knowledge base plus field-note template. Our Outlast 2 notes could become a KB note later (with Vey's OK before any PR).
- **`um backup`** — save-folder snapshot/diff/restore before modded launches (do not run against the live install from the other chat).
- **`um scan`** — reads the install folder only (engine, anti-cheat, saves, routes). Note: the KB says it misses UE3 ("Unknown native engine") in Dishonored and Borderlands 2. Outlast 2 is already identified as UE3.5, so scan adds little here.
- **`um publish check`** — lint before sharing: blocks game files, decompiled dumps, keys.

## UE3 advice (from KB notes, not from the Unreal playbook)

The engine playbook `skills/mod-any-game/references/engines/unreal.md` is titled **Unreal Engine (4 / 5)**. It covers UE4SS, pak/IoStore, FModel, UAssetGUI, UEVR — none of that applies to UE3. UE3 material is in the KB notes:

- `knowledge/games/dishonored/ghost-co-op-ue3-reflection-postrender-hook.md` — closest match: UE3, `dinput8.dll` proxy, own UDP co-op, spawned ghost body. Lessons: find GNames/GObjects by content; a `PostRender` hook gives a per-frame tick; spawn from `Engine.GamePlayers[0].Actor` only after the local pawn is stable; a stale world's controller can freeze the game on spawn; `SetLocation`/`Destroy` can fail outside the world tick; `bPauseOnLossOfFocus` pauses the unfocused copy; the unfocused ghost copy needs its own camera/pawn handling.
- `knowledge/games/let-it-die/in-game-imgui-cheat-overlay-and-save-queue-item-delivery-for.md` — custom UE3 x64, `dinput8.dll` proxy, ProcessEvent/ProcessInternal. Lessons: script-to-script calls go through `ProcessInternal`, so swapping `UFunction::Func` misses them; the game reads mouse through buffered DirectInput; `ProcessEvent` copies params in and out (zeroed buffers, engine-allocated strings); hook the render thread carefully.
- `knowledge/games/batman-arkham-city/split-screen-co-op-fixes-for-arkham-city-bmsdk-c-scripts-cam.md` — UE3 local co-op with per-player cameras and P2 pawn handling; gate every change on more than one player.
- `knowledge/techniques/reading-ue3-gearbox-games-offline.md` — reading cooked `.upk` packages offline (LZO chunks, FStrings, export/import tables, function params) when the game is not running.
- `knowledge/techniques/how-multiplayer-mods-sync-the-world-ai-and-interactions.md` — sync patterns for world state (doors, pickups, interactions).

## What does not apply

- UE4SS, UE4/UE5 pak mods, IoStore, FModel, UAssetGUI, UEVR (UE4/UE5 only).
- `um fal`, `um sprixen`, `um voidless` (paid asset services) — not needed for this mod.
- `um render3d` (needs Blender), `um sprite`, `um video`, `um showcase-video` — only if we ever need art or a showcase clip.
- `um fastfile`, `um iwi`, `um weapon` — Call of Duty only.
- Outlast 2 has no KB note. KB searches for `outlast` return only incidental word matches (Minecraft, Pathfinder). No hero-spawn or Outlast camera notes exist.

## `um win` on the second monitor (from docs and code, not tested live)

- `um win shot --exe Outlast2.exe out.png`: gfxcapture captures one window's frames even when covered or on another monitor; it does not need focus or the mouse. Safe to use while another chat owns the game.
- `um win drive --proc Outlast2 ...`: needs the Outlast 2 window to be the foreground window. `focus` calls `SetForegroundWindow` (with an Alt-tap and a fallback click at the window's top edge that moves the cursor). `click`/`move`/`drag` call `SetCursorPos`, so the real cursor moves. Not safe while the other chat owns the game windows and Vey uses the PC.
