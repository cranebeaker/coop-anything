# Trails in the Sky 1st Chapter: notes

## Observations (searched 2026-12-18, standard web search only)
- Steam app 3375780: https://store.steampowered.com/app/3375780/Trails_in_the_Sky_1st_Chapter/
- DIRECTORY.md / games/ in this repo: no entry for Trails/Kiseki (checked at repo commit of 2026-12-14).
- Web search "co-op multiplayer mod": no co-op mod found. Nexus has single-player mods only
  (https://www.nexusmods.com/trailsintheskyfirstchapter/mods/top). Nexus not fetched (403 expected).
- Mod pages mention "Falcom Engine+", an ASI plugin (Sky1stChapterFix) and community tools
  (Kuro Tools, Ingert decompiler, Sky 1st unpacker).

## Unknown
- Exact version/build id, exe SHA-256, engine details, OS target (Linux/Proton?), save system.
- Whether any co-op project exists on GitHub, Discord, videos tabs (research.md steps 3-9 not done).

## Not done
- `gh` is not installed here, so repo issue/PR search was not run.

## Identity (recorded 2026-12-18)
- Store: Steam app 3375780, build id 26315989, install 33 GB (pac/ is 33 GB)
- Main exe: sora_1st.exe, SHA-256 ec33364e88a1b3a47b329fba5c11ea01a08296e1dc8bc73375b1b9a8250a4513
- Files: sora_1st.exe, steam_api64.dll, nvngx_dlss.dll, pac/ (archives), cursor/, licenses/
- Host OS: Linux (CachyOS). Test copy: local/testinstall (btrfs reflink copy; owner's install untouched)

## Research pass (2026-12-18; web search only, no gh, no Discord/Reddit/YouTube access)
Observations:
- No co-op mod for the 1st Chapter found by 6 search phrasings. Nexus lists single-player mods only.
- Trails Research Group released-mods list has a 1st Chapter heading with no entries:
  https://github.com/Trails-Research-Group/Doc/blob/main/Released-Mods.md
- Falcom Mod Compendium lists a script restoration and a shader mod only: https://github.com/Red-BY/FalcomModCompendium
- Trainer repo (single-player cheats): https://github.com/lengkonglovelife/Sora2Tools (via Nexus mod 83)
- Engine: Falcom's in-house FDK, per CEO interview:
  https://automaton-media.com/en/game-development/nihon-falcoms-in-house-game-engine-is-called-fdk-we-ask-ceo-toshihiro-kondo-about-the-technology-behind-trails-in-the-sky-1st-chapter/
- Related co-op claim for a DIFFERENT game (Sky FC, 2004): this repo's PR #201 by UkuleleBorisu, closed unmerged
  (created 2026-10-25, closed 2026-10-30). Its repo https://github.com/UkuleleBorisu/trails-sky-coop returns 404 (checked 2026-12-18).
  Unverified; not usable as evidence for the 1st Chapter (different engine, x86 DX9).
- Community tools credited by mods: Ingert decompiler, Kuro Tools, Sky 1st unpacker, sky_extract_pac.py. Not located yet.
Unknown: Discord/Reddit/YouTube/ModDB/archive.org not searched; owner not yet asked about prior projects.

## Engine and format inspection (2026-12-18, on local/testinstall; static only, game not run)
Observations:
- sora_1st.exe: PE32+ x86-64, GUI. Sections .text .rdata .data .pdata .rsrc .reloc; no packer or SteamStub-style
  section seen (not a full proof of no protection). Strings "FDK" and "Falcom" are present.
- Imports: d3d11, dxgi, XAudio2_9, XINPUT1_4, SETUPAPI, steam_api64 (also statically refers to SteamAPI_Init,
  SteamInput, SteamFriends018, SteamApps). No Lua, ENet or Unreal/Unity strings.
- pac/steam/*.pac (31 files, ~33 GB): header magic "FPAC", file table with paths like asset/common/fon...
  Archives: image 12.9 GB, voice, asset_common_model, bgm1-3, se, scene, script(_de/_en/_es/_fr), table(_xx), shader, vfx, layout, misc.
- Language split: script_xx.pac and table_xx.pac per language; game logic data is likely in script.pac and table.pac.
Derived (not verified): a hook DLL (proxy of XINPUT1_4 or a similar loaded DLL) is plausible; the exe uses Steam API directly, so
  a Steam networking transport via the game's own steam_api64.dll is plausible (see playbook/networking-steam-spacewar.md).
Unknown: script VM format and how battles/field are driven, whether the game runs under Proton (not tried), save format.

## Owner answers (2026-12-18)
- Owner knows of no existing co-op project. Target: online over the internet, each player on their own PC.
- Players can use Windows 11 or Linux (Proton), so the mod can target the Windows exe and be tested in either.

## Tools found (not downloaded or run)
- KuroTools (Kuro no Kiseki scripts/tables, not confirmed for Sky 1st): https://github.com/nnguyen259/KuroTools
- Aureole Suite (original Sky games, Calmare script tool, Factoria archives): https://github.com/Kyuuhachi/Aureole
- Hub for Trails modding: Trails Research Group https://github.com/Trails-Research-Group/Doc
- Linux: only a secondhand blog claim of ProtonDB Platinum, unverified; no native Linux build.

## First launch under Proton (2026-12-18)
Observations:
- Command: GE-Proton11-14, separate prefix in local/prefix, cwd local/testinstall, env SteamAppId=SteamGameId=3375780,
  Steam client running, `proton run ./sora_1st.exe`, PROTON_LOG=1 (logs in local/logs).
- Result: prefix created, sora_1st.exe process stayed alive; Proton log shows threads "webm_video_decoder"
  and "SearchSaveDir" (so intro video and save-dir search ran). No crash seen in ~2 minutes.
Unknown: whether the title screen rendered (no screenshot taken), whether the game uses the real Steam account via steam_api64.
- Owner confirmed (2026-12-18): title screen and music work under GE-Proton11-14 from the test copy. (Owner-reported, not bot-tested.)

## Tool download and check (2026-12-18)
Observations:
- Cloned (shallow, read-only use, in session scratchpad, nothing executed):
  KuroTools commit e3d0c238e0d29c7c986e04a73ade52a84ce91392 (Python, 3.2 MB);
  Aureole commit 658c8efc365069d0d11bb3608b3fbd1c1294df0c (Rust, 274 MB). Pinned by git commit, not release hash.
- KuroTools README lists "GungHo's Steam release of Trails in the Sky 1st Chapter (.dat semi compatible)" and says
  to prefer the Ingert tool (https://github.com/Aureole-Suite/Ingert) for .dat scripts.
- Neither repo contains an FPAC (.pac) unpacker (grep). The game's pac files must be read by another tool or our own.
- FPAC header, from hex dumps of two files: magic "FPAC", u32 at 4. Layouts differ between files:
  script_en.pac = (0x315=789, 0xc061, 1, then u64 pairs); asset_common_font.pac = (1, 0x4d, 1, u64 size, u64 0x30, ...) with a
  path string "asset/common/font/font_0.fnt" at 0x30. Not decoded.
Unknown: FPAC entry table layout; whether entries are compressed; whether Ingert reads this game's scripts; cargo is not installed
  (needed for Aureole/Ingert; installing it needs owner approval).

## Rust and Ingert build (2026-12-18, owner approved)
- rustup-init downloaded from static.rust-lang.org, SHA-256 dd881cd289f588cae10e098b675fe77e2dc66cba7246a2ef2381f33a0f363c13
  matched the official .sha256 file. Not `curl | sh`. Installed with --no-modify-path into local/rust
  (RUSTUP_HOME=local/rust/rustup, CARGO_HOME=local/rust/cargo), toolchain nightly-2025-12-31 (the pin Aureole uses). No shell rc files or system dirs touched.
- Ingert (https://github.com/Aureole-Suite/Ingert) commit 087ba207a4fa6669ce4b1bae44faf43ea298405f built OK: local/rust/target/release/ingert.
- Ingert's README lists Daybreak, Daybreak 2, Beyond the Horizon and Ys X only. 1st Chapter support is NOT claimed there
  (KuroTools calls it "semi compatible"). Untested on this game's scripts.
- Still no .pac reader: needed before any script can be fed to Ingert.

## FPAC reader and first script decompile (2026-12-18)
Observations:
- Wrote tools/fpac/fpac.py (list/extract, read-only on the archive). Layout derived from hex dumps:
  header = "FPAC", u32 file_count, u32 header_size, u32 1; table of file_count x 4 u64 (id/hash, name_offset, size, data_offset); NUL-terminated names.
  Sanity check: for script_en.pac the sum of entry sizes (50,127,358) + header_size (49,249) = file size (50,176,607).
- Extracted script_en.pac (789 files) and table_en.pac (237) into local/extracted. Script files start with "#scp".
  Data is stored uncompressed in these two archives; asset_common_font's data starts with "FCV" (another container, not decoded).
- Ingert ran on btl_EV_01_56_01.dat and wrote a .ing file but logged many WARNs ("called table has 0 calls but code has 1"): partial/unsupported for this game's script version. Output not yet checked for correctness.
- KuroTools dat2py.py did not run under `python3 -I` (import of its own `disasm` package fails with isolated mode); not retried.
Unknown: whether the decompile is meaningful; the script VM's opcodes for battle/party/player control.
- Followup: the .ing output (63 lines) is readable: functions BattleInit, BattleSetting, calls like btl_chr_set_support_ability(61240, 17),
  system[group,id] opcodes. So Ingert partly understands the format; the "called table" warnings mean call-name tables are incomplete. Correctness unverified (no recompile roundtrip tried).

## Battle mapping, static pass 1 (2026-12-18)
Observations:
- Exe strings (rdata, grep only) name the battle flow: BattleInit/Setting/Start/TurnBegin/TurnEnd/CommandBegin/CommandCraft/CommandArts/
  BraveAttack/OverDrive/CheckResult/Dead/End/GameOver, OnTurnBattleCommandBegin/End, EventQue::OnTurnBattleEnd,
  AI_TARGET_TURN, "BattleAI::routine_id %d is invalid", script threads SCP_THREAD_BTL_0/1/2/SYS.
- script_en/battle has 96 per-fight scripts + btlsys.dat (decompiled with Ingert, 862 lines). The script side calls a native battle API
  `system[13,n]` (e.g. btl_get_sys_info, btl_chr_list_init/next, btl_check_flag, btl_chr_add_disable_skill, btl_high_light_ui)
  plus camera, effect, voice, UI-help calls. No command-selection/menu input logic is visible in the scripts.
- Tables of interest: t_btlsys.tbl, t_chrdata.tbl, t_btl_voice.tbl (not decoded).
Derived (not verified): turn order, command menus and pad input are native code in sora_1st.exe; scripts only react through hooks
  (BattleTurnBegin, BattleCommandBegin ...). A co-op mod therefore needs a native hook (DLL) at the command-selection point, not script edits alone.
Unknown: where in the exe the command menu reads input (XInput import XINPUT1_4 is the likely lead), how a battle party and turn queue are laid out in memory.

## Disassembly pass 1 (2026-12-18; objdump -d on the test copy, REA had no provider: Ghidra/Hopper/IDA not configured)
Observations (addresses are image VAs, base 0x140000000, exe SHA-256 ec33364e...):
- Script callback name table in .rdata at 0x14095db00..: pointer pairs to names like BattleStart, btlsys.BattleStart,
  BattleCommandBegin (slot 0x14095dba0), BattleTurnBegin (0x14095dbb0), BattleTurnEnd, BattleCheckResult, BattleGameOver.
- Code at 0x14005e2f0 (function start, `this` in rcx) looks up the script function "OnTurnBattleCommandBegin"
  (string 0x1409ab9d8; lookup call 0x1401cd650, run call 0x1403ef1a0) and then continues into command-menu setup using
  this+0x328 -> +0x1d38 (a battle object). The "OnTurnBattleCommandEnd" reference is at 0x14005e824.
- XINPUT1_4 is imported by ORDINAL only: ord2 (IAT 0x140784718) has one call site, 0x14057ea08; ord3 (IAT 0x140784720) has four call sites
  0x14057f4ea, 0x14057f50c, 0x14057f52e, 0x14057f550.
Derived (not verified): from my memory of XInput1_4's export list, ord2 = XInputGetState and ord3 = XInputSetState (vibration).
  If true, all gamepad reads go through one call site, which makes a controller-level hook (IAT patch or an XInput1_4 proxy that exports by ordinal) the simplest input multiplexer.
Unknown: whether the keyboard/mouse path is separate (USER32 messages); how the turn queue and the active character are stored;
  what the objects at this+0x328 are. No dynamic test was run.

## Ghidra install (2026-12-18, owner approved)
- Ghidra 12.2 PUBLIC (ghidra_12.2_PUBLIC_20261016.zip, 569,712,708 bytes) from the official NationalSecurityAgency GitHub release.
  SHA-256 2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67 matches the hash in the release notes.
  Unzipped to local/ghidra (nothing outside the workspace). Runs on the system OpenJDK 27.0.1.1 (headless start tested).
- Headless import+analysis of local/testinstall/sora_1st.exe into local/ghproj started; script local/scripts/Dump.java decompiles chosen addresses to local/dis/dump1.c.

## Ghidra results (2026-12-18)
Setup note: Ghidra headless refuses project paths with a dot-folder ("Path element starting with '.' is not permitted"); this workspace is under ~/.config,
so the project, script and a copy of the exe live in the session scratchpad. Script: local/scripts/Dump.java. Output copy: local/dis/dump1.c.
Observations (decompiler output, names are Ghidra's auto names):
- FUN_14057e920(param_1 = input manager, float dt) is the per-frame pad poll. It loops over pad index and calls Ordinal_2(index) (the XINPUT1_4 import
  at call site 0x14057ea08); when it returns 0 it reads the state struct. Button masks used: 0x1000 0x2000 0x4000 0x8000 (A B X Y), 0x100 0x200 (LB RB),
  0x20 0x10 (Back Start), 0x40 0x80 (thumbs), D-pad 1,2,4,8 via local_fc bits, and trigger bytes compared with 0x1e (>30). Thumb sticks are shorts divided by a float
  constant and run through a dead-zone. It keeps per-button held/pressed/hold-time tables inside param_1, driven by a remap table (DAT_14096d320).
  This matches XInputGetState's XINPUT_STATE layout, which supports ordinal 2 = XInputGetState (derived, not tested at runtime).
- FUN_14005e2f0(param_1 = battle controller): clears this+0x330, calls script "OnTurnBattleCommandBegin" via FUN_1401cd650/FUN_1403ef1a0, then decides
  the next command-phase state, writing 0, 1, 9 or 0xf into this+0x330 / the slot table at this+0x88. Uses battle object at (this+0x328)+0x1d38.
Derived (not verified): a hook on XInputGetState (ordinal 2) that substitutes the remote player's button state while a character owned by them is acting
  would feed the existing command menu. Which character is acting is not yet identified.
Unknown: active-character field, party slot to owner mapping, whether pad index 0 only or all 4 indexes drive the menu, keyboard path, a dynamic test.

## Active-character search (2026-12-18; static, Ghidra 12.2 decompile; copies in local/dis/dump2.c and callers.txt)
Observations:
- FUN_14005e2f0 is referenced as data at 0x140aea460 (a vtable-like table) and called from FUN_1400fb950 (call site 0x1400fb97a).
- FUN_1400fb950(param_1) is a battle state-machine step: the battle controller is param_1[0x1e]; the current state index is at
  param_1+0xcc, states stored 0xc apart from param_1+0xa0. When the state value is 0 it calls FUN_14005e2f0, then runs script event
  "BattleCommandBegin" (name string passed to FUN_1400b6cf0), and falls back to "btlsys.BattleCommandBegin" via FUN_1403ef080.
- In FUN_14005e2f0 the object read as `*(*(controller+0x328)+0x1d38)` is a battle-character object. It is passed to FUN_1400c30b0, which is a stat getter:
  switch(id): 0 -> *(*chr+4), 1 -> +0xc (looks like current HP), 2 -> +0x10 (max HP), 3 = HP%, 4 -> +0x14, 5 -> +0x18, 6 = ratio, 7 -> +0x1c, 8 -> +0x20, 0xb/0xc -> sums with status-effect list at chr[0xad].
  FUN_140078c30(chr[0xad]) scans a status list (entries of 0x48 bytes, ids 2,3,4,0x17) and returns 1 when none is present (can act).
- FUN_14005e2f0 writes this+0x330 = 1 or 9 (cannot act / skip) or lets the command menu proceed (state 0xf set in the slot table).
  FUN_1400fb950 checks this+0x330 == 8 and == 0 for later transitions.
Derived (not verified at runtime): the acting character is `*(*(controller+0x328)+0x1d38)`. A character id candidate is `*(*chr + 0x190)` (decimal 400),
  which FUN_1400c30b0 passes to a table lookup (FUN_140075670) for equipment. Field meanings (HP at +0xc, etc.) are guesses from code shape, not names.
Unknown: how to reach the controller pointer from the XInput poll function; party slot order; which field marks a character as player-controlled vs AI/auto; whether Ghidra's
  struct offsets hold across the Steam build (only this build 26315989 was checked).

## coop-probe (read-only logger) built and loaded (2026-12-18)
- Source: tools/coop-probe (Rust no_std cdylib, target x86_64-pc-windows-msvc, rust-lld, raw-dylib kernel32; no Windows SDK). build.sh + xinput.def.
  The DLL is a proxy XInput1_4.dll exporting only ordinals 2 and 3 (verified by parsing its export table: base 2, 2 functions, no names), forwarding to
  C:\windows\system32\XInput1_4.dll. On the first XInput call it checks the first 18 bytes of RVA 0x5e2f0 against the expected bytes (verified against the exe file before building),
  installs a 12-byte jump to a hook, and logs controller/character fields with ReadProcessMemory (safe reads) to coop_probe.log. It writes no game state.
- Test: copied only into local/testinstall; launched under GE-Proton11-14 with WINEDLLOVERRIDES="XInput1_4=n,b".
- Result so far (observed): coop_probe.log shows "probe loaded, exe base=0x6ffffcc40000 hook installed at 0x6ffffcc9e2f0" (= base + 0x5e2f0). Game process stayed running.
- Not yet observed: any BEGIN line (needs a battle). Whether the game still renders and plays normally with the proxy loaded: not yet checked by owner.

## First runtime test of coop-probe (2026-12-18, owner played the test copy into battles; log kept in local/logs/coop_probe_run1.log)
Observations (14 BEGIN lines, each followed by AFTER; no crash reported by owner; I did not see the screen):
- The hook fires once per command phase for BOTH sides. Distinct `chr` pointers seen: 2 with stats+4 == 1 and 5 with stats+4 == 2.
- chr 0x304eb4bd0 (stats+4=1) appeared 5 times: stats+0xc went 280,245,198,136,109 (max stats+0x10 = 280); stats+0x14 went 60,60,60,40,40 (max stats+0x18 = 60).
- chr 0x306183130 (stats+4=1) appeared 4 times: stats+0xc 252,252,252,251 (max 252); stats+0x14 = 50,72,72,62 (max 110).
- The five stats+4 == 2 characters have stats+0x14 == stats+0x18 == 1000 and max stats+0x10 of 228 or 238; each appeared once (one enemy turn each).
- For one character, the controller pointer `ctl` changes between turns, while `chr`, `p328` and `stats` stay the same. stats+0x7c and stats+0x190 were 0 for every character; state330 was 0 at BEGIN and AFTER every time.
Derived (consistent with the data, not proven): `*(*(ctl+0x328)+0x1d38)` is the acting character; stats+4 is the side (1 = player party, 2 = enemies);
  stats+0xc / +0x10 = current / max HP; stats+0x14 / +0x18 = current / max CP (enemies show 1000). The two side-1 characters are probably the two starting party members, but I did not log names.
Corrections: the guess that stats+0x190 holds a character id is WRONG for this data (always 0). stats+0x7c carries no information either.
Consequence: a turn handler hook must filter on side == 1 to find player turns; enemy turns come through the same function.
Unknown: a stable identity per party member (name/id), whether the handler runs for characters while AI/auto-battle is on, what the command menu actually reads when it takes input
  (pad index, keyboard), and whether the proxy changes gameplay in any way beyond logging (not observed, not compared to a run without it).

## coop-probe v2 (2026-12-18)
- Adds: raw hex dumps of the acting character's stats struct (0x1a0 bytes) and character object (0xa0 bytes) at every BEGIN, and a PAD line whenever a pad's XInputGetState result or button mask changes.
- Old game process (the one I started) was closed before swapping in the new DLL; run-1 log kept as local/logs/coop_probe_run1_orig.log (copy: coop_probe_run1.log).
- Observation at the title screen (Proton, owner pressing A): the game polls pad index 0 and 1 and both return success (0) with the SAME button mask changes at the same tick; indexes 2 and 3 return 0x48f (ERROR_DEVICE_NOT_CONNECTED).
  Unknown why (Steam Input / Wine may present one pad twice, or the game mirrors index 0 into 1).

## coop-probe v2 results (2026-12-18; log local/logs/coop_probe_run2.log, 45 BEGIN lines, 2471 PAD lines; owner played the test copy again, did not note which character acted each turn)
Observations:
- The two party members keep the same stats struct across battles: stats at 0x3a0a12858 and 0x3a0a125c0 (0x268 apart), in both run 1 and run 2. The `chr` object pointer changes per battle.
  Enemies have stats structs at ordinary heap addresses (0x30...), one per enemy.
- stats+0 (u32): 1 (stats 0x3a0a12858) and 0 (stats 0x3a0a125c0) for the party; 60000, 60001, 60004-60008, 61040, 61048 for enemies. (derived: character/monster id; party ids < 60000)
- stats+4 (u32) is NOT a side. For the same two party structs it went 1 (run 1) -> 2 -> 3 (run 2) and enemies show 2, 3, 4. (derived: level.) My earlier "side: 1 = player, 2 = enemy" reading was wrong.
- stats+8 (u32) for party members went 1346 -> 1974 -> 2154 -> 2371 (grows with battles), 11-180 for enemies (derived: experience points / reward).
- stats+0xc / +0x10 = current / max HP: confirmed by trajectories (e.g. party max 360/324 in run 2 vs 280/252 in run 1, enemies 105-1688); stats+0x14 / +0x18 = CP current / max; enemies always 1000/1000.
- chr+0x18 (u64) took values 1, 2, 3 for the same object across turns (derived guess: turn counter or action state; unverified).
- Pad polling: index 0 and 1 both returned success (0) and their button masks changed within 3 ms of each other 1,100+ times (one differing sample). Index 2 and 3 returned 1167 (not connected).
  So the game reads the same physical pad through indexes 0 and 1 in this setup. Why (Steam Input virtual pads under Proton, or the game itself) is unknown.
Derived, usable now: party members can be recognised by stats+0 < 60000 (or by living in the 0x3a0a12xxx party array); enemies by id >= 60000. Neither rule is verified beyond this one early-game party.
Unknown: which of ids 0/1 is Estelle or Joshua; whether the party array holds more than two members later; how chr+0x18 is used; whether the command menu reads pad 0 only, pad 1 only, or either.

## coop-probe v3 input-override test (2026-12-18, owner approved)
- Test DLL (tools/coop-probe, constants TARGET_ID=0, INJECT_DELAY_MS=2000, INJECT_MS=9000): when a BEGIN event shows the acting party member has stats+0 == 0,
  pad slots 0 and 1 are overridden for 9 s with scripted input (A pressed 150 ms on / 150 ms off after a 2 s delay); any other character's turn clears the override.
  The real pad is ignored during that window. Enemy turns and the other party member are untouched.
- Why: tests whether feeding scripted buttons into XInputGetState can drive one specific character's command menu. Not yet observed. Previous game instance closed; run-2 log kept as local/logs/coop_probe_run2_orig.log.

## coop-probe v3 result: scripted pad input did NOT drive the command menu (2026-12-18; log local/logs/coop_probe_run3.log)
Observations:
- Two windows were armed for the party member with stats+0 == 0 (ticks 3357567 and 3371618). In the first, 80 pad events were delivered to the game for slots 0 and 1
  (20 A-down and 20 A-up each, 150 ms spacing, starting 2 s after arming), until an enemy BEGIN cleared it at +8.5 s. The owner reports the character did nothing and they had to use mouse and keyboard.
- Before the first window the owner's real pad was seen in battle (B at +1.4 s, tick offsets in the log), and after it the owner's real pad A was seen again. The second window got only 6 events before the log goes quiet for ~15 s (owner on mouse/keyboard).
- The game's pad poll receives the injected data (the PAD lines come after the override), so the data reached FUN_14057e920's caller path. Whether the menu consumed it is unknown.
Unknown / hypotheses (all unverified): (a) the menu was in mouse/keyboard mode, so A did nothing until a pad direction made the cursor active; (b) the command menu was not accepting input at those moments; (c) battle menus read another source, such as Steam Input (the exe imports SteamInput) or raw keyboard/mouse messages, in addition to XInput;
  (d) edge detection needs a different press pattern. The owner did not say whether they normally play battles with the pad or the mouse and keyboard.
Next candidate experiments: inject a D-pad press before A; log which menu state/cursor exists during the window; trace where the game reads the remapped "confirm" action.

## coop-probe v4 trigger-file test at the title menu (2026-12-18)
- Trigger files (inj_A/B/UP/DOWN/LEFT/RIGHT/START created in the game's working dir) make the DLL send one 250 ms press on pad slots 0 and 1; the DLL deletes the file and logs a TRIGGER line.
- Observation (owner-reported): with "Continue" highlighted on the title menu, one injected DOWN moved the highlight to "New game". So scripted XInput data can drive at least the title menu.
- Field screen (owner-reported): an injected DOWN opened the map, so scripted input also reaches the field controls.
- Battle command menu (owner-reported): with Joshua acting (log: stats+0 == 1, stats at 0x3a0a12858) and "Dual Strike" highlighted, one injected DOWN moved the highlight to the next command.
  So the earlier failure of the 9 s auto-A override (aimed at id 0, the other character) is not explained by "battle menus ignore XInput". Open: why A presses did nothing then.
- A injected A confirmed Joshua's highlighted command (owner-reported: "Flicker" was performed) and the turn passed to Estelle with no stuck input.
- Estelle's turn (log: stats+0 == 0, stats at 0x3a0a125c0): with "Hurricane" highlighted, one injected DOWN moved to the next command (owner-reported).
Established (this build, Proton, early game, one pad): injected XInput data for slots 0 and 1 drives the title menu, the field screen and the battle command menu for both party members, per-turn, from outside the game.
Still open: why the automatic 9 s A-press override on Estelle's turn (run 3) did nothing; whether a remote player's scripted turn needs gating on "menu open" instead of a timer;
  whether real keyboard/mouse input can be separated from pad input (the owner reported using mouse/keyboard when the pad was blocked); a bot-driven repeatable test (AGENTS.md rule 11: test with bots).

## Determinism experiment setup (2026-12-18)
- coop-probe v5: `mode_record` file (next to the exe) records slot 0's real pad from the first command phase until a `rec_stop` file appears (coop_input_rec.bin, 16-byte events: ms since the first command phase, buttons, triggers, 4 sticks);
  `mode_replay` replays that file on slots 0 and 1 from the first command phase of the new run. Each command phase logs `TRACE n id level hp maxhp cp P[id hp cp exp] P[id hp cp exp]` (party structs read from 0x3a0a12858 / 0x3a0a125c0, which were stable across runs so far).
- Saves in the test prefix were backed up to local/saves_backup before the experiment so each run can start from the same save.
- Plan: 1 recorded battle by the owner (pad only), then replays from the restored save; compare TRACE lines between runs. Differences mean non-determinism OR a lost input; both are reported as such.

## Determinism experiment, run 1 of the plan (2026-12-18; logs local/logs/det_record.log, det_replay1.log, det_input_rec.bin)
Setup: save000 restored from backup, owner walked into one monster and started the battle with X on the pad (the pre-battle part is NOT recorded or replayed).
Record run: 380 recorded events (32 button changes) from the first command phase; replay run: same save, same encounter method (owner-reported), recording replayed on slots 0 and 1 from the first command phase.
Observations:
- The replayed button sequence matches the recorded one for all 32 button changes, with timestamps within 7 ms.
- Command phases n=1 (id 1, Joshua) and n=2 (id 0, Estelle) started at 4280 ms (record) and 4287 ms (replay) after the anchor, and the TRACE lines for both turns are identical (level, HP, CP, party HP/CP/EXP).
- The runs then differ: the replay shows command phases n=3 (enemy id 61048, HP 542/542, at 15385 ms), n=4 (enemy id 61049, HP 357/542, at 16689 ms) and n=5 (id 0); the record run logged no further command phase before the recording was stopped (about 16.2 s of input).
- After the replay's recorded events ended (about 19.2 s) the owner continued by hand; later PAD lines are the owner's.
Not established: whether the encounters were the same (enemy composition was not logged at battle start in the record run), what the owner saw in each run, and why the record run produced no enemy turn.
Therefore the result is INCONCLUSIVE, not "non-deterministic": input replay worked at the pad level, but the battle outcomes differ and the cause is unknown (different encounter, randomness, a lost input at menu level, or a different ending of the recorded battle).
Next: ask the owner what happened in each run, log the enemy list at battle start, and repeat with a battle whose enemies are logged.

## Determinism experiment, second recording (2026-12-18; logs local/logs/det2_record.log, det2_replay1.log, det2_input_rec.bin)
Record 2: save000, same monster, battle started with X, pad only; 192 events (18 button changes: Y, Down, A, Start, Y, A, Start, Y, Start); ended with only 2 command phases logged (Joshua, Estelle) before the owner reported "battle done".
Replay of that recording (saves restored from backup first, mode_replay confirmed in the log: events=0xc0):
Observations:
- The replayed button sequence is identical to the recorded one (18 of 18 changes, same order; the last event at 9630 ms in both).
- TRACE lines for n=1 and n=2 are identical in the record and the replay, and equal to the lines from the first recording pair (same save, same party state: Joshua hp 0x15b, Estelle hp 0x120).
- The replay then continued: n=3 enemy id 61048 at hp 271/542 (at 10193 ms), n=4 Joshua at hp 246/440. The owner reports "battle is not over" after the two replayed turns. The record produced no further command phase.
- Both recordings ended after 2 command phases and both replays continued with enemy turns: the same divergence twice, so it is systematic. Different recordings gave different enemy states in their replays (first replay: enemy 61048 at 542/542 then enemy 61049 at 357/542; second: 61048 at 271/542).
- The enemy scan (battle object at the per-character `p328`) found only the acting character; p328 is a per-character object, not the battle manager (it differs per character).
Not established: how many enemies the recorded battles had and why they ended after two attacks; whether the live battles ended by defeating the enemies; the cause of the divergence (hypotheses: random damage, a different encounter, something the field hit with X changes before the battle starts, or replayed input differing in effect from live input).
Status: input replay at pad level works; battle outcome equality is NOT shown. Option B (input replication) is not supported by this result, and not ruled out either.
Next candidates: read the global battle system object (DAT_140ae3f88, RVA 0xae3f88) for the enemy list; log enemy ids/HP at the first command phase; ask the owner for the recorded battle's enemies and result.
Process note: `rm -f` on a flag file silently left it in place once (stale mode_record put the game in record mode); delete flags with os.remove and verify the MODE line in the log.

## Full-session record and replay (2026-12-18; logs local/logs/full_record.log, full_replay1.log, full_input_rec.bin)
Setup: saves restored from backup before each run; record = owner played from the first title-screen press (Continue) through loading save000, walking to a monster, a battle started with X, to the field again (851 events, controller only); replay = I started the recording with a trigger file 3 min after launch (no human input), same DLL build.
Observations:
- In the record, the first command phase began 22442 ms after the first press; in the replay, 22445 ms after the start trigger (3 ms apart). TRACE n=1 is identical in both (Joshua id 1, level 3, HP 0x15b/0x1b8, CP 0x3c; party HP/CP/EXP identical).
- Only one command phase appears in both logs (the battle was short).
- The owner reports the replayed fight "didn't match the previous replay at all" (the earlier battle-anchored replays, which had Joshua and Estelle attacking and enemy turns); the owner did not say whether it matched the full recording.
Interpretation (unverified): the full recording is a different fight from the earlier two-attack recordings, so comparing with those replays is not meaningful. The relevant comparison is full record vs full replay, which matches at the first command phase to 3 ms and in the logged state.
Open: whether the whole fight (enemy, damage, end state) of the replay equals the recording; party EXP/HP after the battle was not logged at the end of the fight.
Follow-up check (full record vs full replay): all 30 pad changes match in order (max 7 ms apart), last event at 27489 ms (record) vs 27491 ms (replay), one command phase in each log. The owner's "different battle" remark compares against the earlier two-attack replays, which came from a different recording; whether the full replay matched the owner's own full recording on screen is still unconfirmed.

## Owner's verdict on the full-session replay (2026-12-18)
Owner-reported: the replayed movements were the same as the recording, but the replayed character did not make it down the hill to the enemies fought in the recording, so the fight differed. The owner considers the input record/replay mechanism itself passed.
Derived: pad-level record and replay is faithful (30/30 changes, <=7 ms). Field-state outcome is NOT reproduced from identical input over a 22 s walk (enemy positions or movement are timing- or randomness-dependent, or small movement differences compound). Cause unknown.
Consequence for design: input replication alone (option B) cannot be assumed to keep several machines in sync in the field or in battle. Option A (one running game, per-seat input routing) does not depend on determinism.

## Seat router v7 (2026-12-18; tools/coop-probe, logs local/logs/router_forced.txt, router_run1_nobattle.log)
Built: with a `router_on` file next to the exe, the proxy XInput DLL reads the acting character at each command phase (hook at RVA 0x5e2f0) and, for game slots 0 and 1, replaces the pad state with the state of the physical pad that owns that character (table in code: id 0 Estelle -> pad 0, id 1 Joshua -> pad 1). Enemy turns, the field and menus use pad 0. If the owning pad is not connected, pad 0 keeps control (never tested live). The route is dropped when the stored acting-character object pointers change (unverified heuristic for "battle over").
Test (scripted, title screen, no human input; actor forced with act_N files; host presses with inj_DOWN/UP; seat 1 presses with s1_DOWN):
- Observed: with actor 1 forced, a host press (buttons 0x2) was replaced by the seat pad's state (0x0); a press on the virtual seat-1 pad (0x2) reached the game on slot 0 (PAD idx 0 buttons 0x2); with no actor or actor 0 the host press passed through unchanged.
- Observed: pad index 1 reads as connected (result 0) under GE-Proton11-14 with one physical controller, so the "owning pad absent -> fallback" path did not trigger; with a single physical pad, seat 1 therefore sees an idle or mirrored pad 0 state, not an absent one. Not yet determined how Steam Remote Play guests or a second real controller appear in slots 1 to 3.
- Observed: a scripted full-session replay with the router on did not reach a battle this time (no BEGIN line), although the earlier replay did. The field outcome from identical input is not stable.
Not tested: the real BEGIN -> ROUTE actor lines in a live battle, expiry at battle end, a second physical pad, Remote Play guests, whether the game accepts the routed input in menus (only previous tests show the game accepts injected pad state).

## Seat router, first live battle (2026-12-18; log local/logs/router_live1.log)
Owner played save000 -> battle on the controller, router on, one physical pad. The owner reported the battle finished; no problems were reported (not asked in detail).
Observations (log):
- 5 command phases: Joshua (id 1) -> "ROUTE actor id=1 -> pad 1", Estelle (id 0) -> pad 0, two enemies (ids 60005 and 60004) -> pad 0, Joshua again -> pad 1. The actor lines match the TRACE lines every time.
- While pad 1 owned the turn, the routed state matched the host pad's buttons in nearly all changes (one physical pad is mirrored on slot 1). A few single-poll differences appear (host 0x0 vs routed 0x8000, host 0x1000 vs routed 0x0, host 0x10 vs routed 0x0): the slot 1 read of the real pad is at most one poll off from slot 0.
- "ROUTE expired (acting character object changed)" was logged once, about 0.85 s after the last button press of the final Joshua turn, and not before. After it, host pad events (Down, 0x2) appear on slot 0 again.
Derived: the route follows the acting character for party members, falls back to the host for enemies, and drops when the battle's character objects change. Whether the expiry happens at the exact moment the battle ends is unconfirmed (no screen reading).
Unknown: second physical pad or Remote Play guests in slots 1 to 3; how the game orders the pads; menus for non-battle screens (shops, equipment) have no per-seat owner; Joshua/Estelle turn order when more characters join; the cause of the one-poll offsets.

## Two real controllers: slot mapping (2026-12-18; log local/logs/pads_two_controllers.log)
Setup: GE-Proton11-14, router_on, two physical controllers connected before the game started. RAW lines log the real XInput state per slot before any override.
Observations:
- Connected slots at start: 0, 1, 2 (result 0); slot 3 result 0x48f (not connected).
- Controller 1 (the owner's main pad), 3 presses of Y: button 0x8000 appears on slots 0 AND 2, never on slot 1.
- Controller 2, 3 presses of Y: button 0x8000 appears on slot 1 only.
Derived: controller 2 is slot 1, so the router's seat table (Joshua -> pad 1) maps Joshua to controller 2 here. Slot 2 duplicates slot 0 (reason unknown). With only one controller connected earlier, slot 1 followed pad 0's buttons (routed state equaled host state in the live battle log); with two it is independent.
Unknown: how Remote Play guests are numbered; whether controller order stays stable across reconnects.

## Two-controller battle, first attempt (2026-12-18; log local/logs/router_two_pads_battle.log)
Owner report: both controllers worked for both characters (no exclusive control).
Observations (log): during Joshua's turn (actor 1 -> pad 1), controller 1's presses on slot 0 were replaced by pad 1's state (masked) but controller 1 was still present unmasked on slot 2. During Estelle's turn (actor 0 -> pad 0) the router did nothing, so slot 1 still carried controller 2's raw state (PAD idx 1 shows controller 2's buttons).
Derived (two bugs in v7): (1) slot 1 was only overridden when the owner was not pad 0, so controller 2 leaked into Estelle's turns; (2) slot 2, a mirror of controller 1, was not touched, which probably leaks controller 1 into Joshua's turns (the game loops over all 4 slots; unverified which slots it uses).
Fix (v7b): when the router is on, slot 0 gets the routed state, slot 1 copies slot 0's final state each frame, slots 2 and 3 return not connected. Untested live.

## Two-controller battle with router v7b (2026-12-18; log local/logs/router_two_pads_fixed.log)
Owner-reported: worked exactly as expected, only the controller that owns the current turn controlled the menu (Joshua = controller 2, Estelle = controller 1), and the field controls returned to controller 1 after the battle.
Observations (log): 2 command phases (actor 1 -> pad 1, actor 0 -> pad 0), one "ROUTE expired" after the fight, no fallback line. Presses on the non-owning controller appear in the RAW lines (1 press during Joshua's turn on slots 0 and 2, 1 press during Estelle's turn on slot 1) and do not appear as game-slot presses in the PAD lines; the game slots 0 and 1 always carried identical states.
Limits: a short fight, only a handful of wrong-controller presses, one session, one machine, controllers locally attached. Remote friends (Steam Remote Play guest controllers), parties larger than 2, shops/menus outside battle, and later chapters of the game: untested.
- gh v2.108.0 linux_amd64 from the official cli/cli release, SHA-256 09e70fd99387e52be0194131aafbac111d3404970ccc0a936f77654bba5f691e (matches checksums.txt and the release API). Installed in local/gh, nothing outside the workspace.
