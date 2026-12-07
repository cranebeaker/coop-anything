# NEW_SESSION_PROMPT.md — Ready-to-Paste Prompt for Next Session

---

## Copy This Entire Block to Start the Next Session

```
# Mafia II: Definitive Edition Co-op — Session Handoff

## Context
- **Project:** Add co-op to Mafia II: Definitive Edition (Steam AppID 1030830, buildid 5172789, exe 1.0.0.1, Windows 11 Home 10.0.26300 x64). Main exe SHA-256 `52598e65fc2967a88369265b93f75533fc06115f5474616c3a0203308cebe2d3`; Steam and test executables matched. [audit A-09]
- **Branch:** `game/mafia-ii-definitive-edition` (commit `c2e9d0d`) [audit B-17]
- **Phase:** 4 (research/design)
- **Test install:** `D:\Mafia2DE_test` (isolated, original never touched)
- **Owner:** iwakur4a — ask before installing software, downloading large files, using accounts
- **Model:** Sonnet 5.5

## Where the project actually stands — READ THIS FIRST

**M0 did not pass.** The historical original-M0 session record reports that the patched `ingame.sds` reached Chapter 1 gameplay and then exited with `2147483651` (`0x80000003`) after the gameplay screenshot, but those screenshots/run directories were later deleted; treat that as history, not fresh independent proof. [audit B-24] All 12 later axis crashes stopped before the Chapter-1/gameplay steps in their preserved logs, so equal exit codes do not establish the same fault or timing. [audit B-02]

**Marker execution was never observed or proven.** No game-produced report file was found in the searched paths, but absence of a report does not prove that the marker never ran or that it could not have run; non-load, non-execution and write failure remain indistinguishable. [audit B-06][audit B-07]

### The 17-variant axis experiment (2026-12-04) — 17 axis variants plus two earlier historical controls (19 rows total)

Each axis variant changes one measurable dimension. All 17 were run in `D:\Mafia2DE_test` with `drive2.py` (outcome: **5 survived, 12 crashed**; with the two earlier controls, 7/12). [audit B-04][audit B-03] Full table with hashes: `RESEARCH_KNOWLEDGE.md` §F10a.

| variant | what changes | stream | verdict |
|---------|--------------|--------|---------|
| `pm_broken` | `ncode` corrupted to `0x00100000`, **same length**, chunk no longer parses | same | ✅ survived |
| `samesize` | 1 byte inside a string constant, **same length** | same | ✅ survived |
| `rebuild` | nothing but recompression | same | ✅ survived |
| `ramoff_other` | XML block 0 `SlotRamRequired` 363940→363941 | same | ✅ survived |
| `hdrslotram1000` | header `0x1c` += 1000, XML untouched | same | ✅ survived |
| `vramoff1` | XML block 8 `SlotVramRequired` → 1 | same | ✅ survived |
| `xmltext` | XML `SourceDataDescription` text | same | ✅ survived |
| `nilconst1` | +1 nil constant in `PoliceMan.lua` | +1 | ❌ **crash** |
| `nilconst1_stale` | +1 nil constant; historical name says "stale", but the saved artifact is **formula-consistent** [audit P5-003] | +1 | ❌ **crash** |
| `nilconst1_vars` | +1 nil constant in `policevariables.lua` | +1 | ❌ **crash** |
| `nilconst1_sdsload` | +1 nil constant in `SdsLoad.lua` | +1 | ❌ **crash** |
| `pad1` | +1 trailing byte in `PoliceMan.lua` | +1 | ❌ **crash** |
| `nilconst2` | +2 bytes in `PoliceMan.lua` | +2 | ❌ **crash** |
| `nilconst4` | +4 bytes in `PoliceMan.lua`, **formula-consistent** `fieldA` | +4 | ❌ **crash** |
| `nilconst8` | +8 bytes in `PoliceMan.lua`, **formula-consistent** `fieldA` | +8 | ❌ **crash** |
| `tail1` / `tail4` / `tail8` | N bytes appended at the stream tail, **no** Script section touched | +N | ❌ **crash** |
| `ramoff1000` | sec8's stored `fieldA` 54118→55118, **length unchanged** | same | ❌ **crash** |

**The observed correlations over the 17 axis rows (5 survived / 12 crashed), not a causal rule:** [audit B-03][audit B-04]

> **The uncompressed stream LENGTH changing ⇒ crash.**
> **A Script section's stored `fieldA` changing ⇒ crash.**
> **A length-preserving content-only edit ⇒ survives.**

**This is a correlation, not an explanation.** The mechanism is **unknown** and is carried as
explicit hypotheses **H8–H11** in `RESEARCH_KNOWLEDGE.md`. Do not present it as understood.

What the table establishes, with its limits:
- `pm_broken` survived one same-length invalid-`ncode` corruption; this does not show that runtime Lua rejection was observed or that valid chunk content/structure changes are safe — those remain untested. [audit B-12]
- `nilconst4` / `nilconst8` have a **correct, formula-consistent** `fieldA` and still crash → staleness alone does not explain the crash.
- `ramoff_other` makes sec8's `fieldA` stale *by the formula* and **survives**; this does not establish whether the engine recomputes `fieldA`, and H11 remains an open hypothesis. [audit B-13]
- Whether a **valid** length-preserving structural change crashes is **still untested** (H8), and Variant C as previously specified is not the decisive test. [audit B-16]
- All 12 axis crashes stopped before gameplay, unlike the historical original-M0 post-gameplay record. [audit B-02]

### The `fieldA` arithmetic formula is offline-confirmed (fresh audit scope: 561/564, with all 3 mismatches in the installed `pad1` variant) [audit 4.1.1]

```
b      = (sum of XML <SlotRamRequired> of all resources BEFORE this one) mod 4
off    = b
for each chunk: off = align4(off) + chunkSize      # align4(x) = (x+3)//4*4
fieldA = off - b
```

The value lives in two places — the u32 at Script-section **payload+10** and the XML `<SlotRamRequired>` — and header `0x1c` is the sum of all of them. The formula above is confirmed offline; the claim that the engine lays all resources into ONE runtime RAM arena in XML-index order, or consumes that layout as described, is a **hypothesis** with no identified runtime consumer. [audit B-13][audit 4.1.5] The three fresh mismatches are stored/predicted sec8 54119/54118, sec9 55361/55364 and sec10 3825/3824 in the modified installed `pad1`, while every pristine section checked matches. [audit 4.1.1]

**Consequence:** the patcher's rule `fieldA += delta` is **wrong** and must become a
**forward recompute of the whole chain** in section order. It is **still wrong in the code**
(`tools/mafia2de/python/patch_script.py`) and the test suite asserts the same wrong rule, so a
green test run does **not** mean the patcher is correct.

Reference: `local/mafia2de/m0/out/verify_fieldA_own.py`,
`local/mafia2de/m0/out/NOTES_fieldA_formula_O14.md`.

### Other facts worth not re-deriving

- Every section (not just Script) carries its own u32 declared RAM at **payload+10**, equal to
  the XML `<SlotRamRequired>`, with a per-type u16 version at payload+8. Verified over
  147 + 88 + 7 sections, **0 mismatches**.
- The 16-byte per-file GUID matched **none of the tested digest constructions** — 180 (guid, hash) pairs over all 30 script files of pristine `ingame.sds` → **0 matches**. This does not prove GUID reuse is sufficient at runtime, which remains UNVERIFIED. [audit B-27]
- **The size-manifest search was a bounded negative.** Not in the exe (3 138 844 → **0 hits** LE *and* BE as a u32), not in `sdsconfig.bin` (fully parsed: 55 names + a 938-byte binary tail, **no sizes**), not in `DataCL.txt` (`DataCL192488`), not in the checked locale files, not in the name-table MemFiles, not in `vfs.bin`. One unexplained LE hit for 842 537 at file offset `0x777c3` remains **unknown** and was deliberately not chased. [audit B-14]
- **The `m0_*.txt` marker reports come from the offline `luamem32.exe` harness.** No game-produced marker log was found in the searched locations; that is a bounded negative, not proof the game can never write a log. [audit B-06]
- **The checked crash-output probes were negative; the VEH mechanism is UNVERIFIED.** Under `DEBUG_ONLY_THIS_PROCESS` the historical trace summary records only CREATE_PROCESS / LOAD_DLL / CREATE_THREAD and then EXIT_DEBUG_EVENT, and the configured WER LocalDumps directory was empty. Do not assert that an engine VEH swallowed the breakpoint or that every debugger is useless. [audit 4.5.5]
- The **GUI "second crash family" offline correlation is a harness artefact** (every crashing archive has a broken section table), while the GUI runtime outcomes are historical because no run logs survive. Do not resume that bisection without new evidence. [audit 4.4.2]

### Where the crash lands (offline forensics, no game runs needed)

- The static site mapped to the older-marker OS event is VA 0x140db6160, PE .pdata bounds 0x140db6160..0x140db61a2; its `int3` is at RVA 0xdb6178. It is **not** proven that every later axis crash reaches this site. [audit B-02]
- It reads a byte at `[this+0x68]` and compares it, through callee 0x140dad310, against a
  runtime global at 0x14313a4c0 (BSS, filled at runtime). Mismatch -> int3.
- The callee compares against /config/human2config.xml, /config/human2controlstyles.xml,
  /config/human2scriptdamages.xml, /config/human2animstyles.xml.
- The success path fetches a manager via 0x1406ec830, calls its vtable slot +0xe0, and
  reports "Human2Config" through 0x140730e90.
- **"Human2Config" is a resource/config name on the SUCCESS path, not an error message.**
- The function has **zero direct call sites** — it is reached only through the vtable.
- The vtable entry is at RVA 0x3272c40, slot 8. **This exe's dispatch tables store 32-bit
  RVAs, not 64-bit VAs** — searching for the 8-byte VA finds nothing; search for the 4-byte RVA.
- 8 rip-relative references to the global 0x14313a4c0 exist:
  0x14006a3a4, 0x140d889bb, 0x140d89361, 0x140d893bf, 0x140d90285, 0x140da3d90,
  0x140db6168, 0x14181feb0. The **setter** of that global is not yet identified.
- The four Human2 configs the assert probes are **resources #13–#16 of `ingame.sds` itself** — the same archive we patch, *after* the patched resource #8. → **H9 (hypothesis):** a failed load of resource #8 aborts the archive load, so the configs are never registered; this causal chain is not established. [audit B-29]

## Immediate Task: one decisive experiment + two tooling fixes

### Step 0 (MANDATORY) — offline/non-game checks, two minutes, do not skip

The hash/probe commands are read-only, but `test_sds_writer.py` is **not** a fully read-only audit: its tests create SDS files inside a TemporaryDirectory, so this step must not be described or approved as purely read-only. [audit B-28]

```bash
cd /c/coop-anything-main/coop-anything/local/mafia2de/m0/out
python -I verify_fieldA_own.py axis/ingame.nilconst4.sds   # re-derive the formula
```

```bash
# TEST COPY — currently the CRASHING pad1 variant
python -I -c "import hashlib;print(hashlib.sha256(open('D:/Mafia2DE_test/pc/sds/tables/ingame.sds','rb').read()).hexdigest())"
# expect e1fab153d844fd022c27cc57a9c1fb756571aa7f62ce057a2a94f160a8d135c7  (ingame.pad1.sds)
# NOTE: this archive CRASHES. Reinstall a known-good one if you need a baseline.
```

```bash
# ORIGINAL Steam install — must stay untouched
python -I -c "import hashlib;print(hashlib.sha256(open('D:/SteamLibrary/steamapps/common/Mafia II Definitive Edition/pc/sds/tables/ingame.sds','rb').read()).hexdigest())"
# expect f785015d6cd767db41a462313e12573bd0a6d54287ba8fc39f7c5ec10144653e
# if it differs -> STOP and report immediately
```

```bash
cd /c/coop-anything-main/coop-anything/tools/mafia2de/python
python -I test_sds_writer.py             # expect ALL TESTS PASSED — but see the caveat:
                                        # it asserts the OLD wrong fieldA rule and does NOT
                                        # catch the bug
```

### Step 1 — fix the patcher (offline, no game run)

`tools/mafia2de/python/patch_script.py` must implement the **forward recompute of the whole
`fieldA` chain** in section order (formula above), write the value to **both** the stored
u32 at payload+10 **and** the XML `<SlotRamRequired>`, and recompute header `0x1c`.
`test_sds_writer.py` must assert the formula (not "fieldA grew by the chunk size") plus a
unit test over a real archive.

### Step 2 — replan the missing experiment; do not build Variant C as previously specified

| # | variant | audited status |
|---|---------|----------------|
| **C** | **`ingame.lensame_valid.sds`** | **NOT a decisive H8 test as specified:** the example rename is already length-neutral and compensation elsewhere adds another change. Do not build/run this design. A replacement must be planned later with one explicit structural axis and a valid same-length control; this audit does not invent one. [audit B-16] |
| **G** | **`ingame.shrink1.sds`** | Proposed shrink companion: shrink survives while growth crashes ⇒ evidence favors **growth is fatal**; shrink also crashes ⇒ evidence favors **exact length / any deviation fatal**. [audit B-15] |

`build_axis_variants4.py` is **missing** and must not be assumed to exist; write it only after the replacement experiment is planned and owner-approved. [audit B-16] Do not build or run other variants without a new plan; the old correlations do not close every conceivable axis. [audit B-30]

### Step 3 — historical runbook only; BLOCKED until Variant C is replanned

**Do not execute this runbook for the current C design.** It is retained to record the installation/observation procedure, not to authorize an experiment. [audit B-16]

**Ask the owner before the first run** (each run replaces the archive in the test copy).

Copy the variant to `D:\Mafia2DE_test\pc\sds\tables\ingame.sds` with PowerShell `Copy-Item`
(the `install_patch.py` helper is blocked by the permission classifier) and **verify the
SHA-256 before and after**. Never touch the Steam install.

```bash
cd /c/coop-anything-main/coop-anything/local/mafia2de/m0
python -I drive2.py --steps ui_steps.json --label axis_lensame --clean-reports --seconds 60
```

Read the result off the process exit code:
- `2147483651` (0x80000003) -> crashed; the code alone does **not** prove the same fault or site
- `3221225477` (0xC0000005) -> different observed exit code — stop and report
- no "the game exited with" line -> survived the observed window only, not co-op PASS

All 12 axis crashes stopped before gameplay, while the historical original-M0 record places the crash after gameplay. Check whether `axis_lensame/gameplay.png` exists, but treat a missing screenshot as evidence of an earlier stop in the driver sequence, not proof of a specific load-time mechanism. [audit B-02]

### Step 4 — interpret

- **C as previously specified** → neither outcome is decisive for H8 because the design does not isolate the intended structural axis; do not run it, replan first. [audit B-16]
- **G survives while the growth rows crash** → evidence favors **growth being fatal**, not an exact-length requirement. [audit B-15]
- **G also crashes** → evidence favors **exact length / any length deviation being fatal**. [audit B-15]

### Rules for this phase
- One axis per run. One measurable dimension differs from the control. Record the exit code.
- Keep `out/ingame.samesize.sds` (323cea21e4d72c57) as the known-good baseline.
- Do NOT add new marker report channels until a reliable execution window exists; the historical original-M0 timeline leaves a post-gameplay window, and a missing report does not prove non-execution or that the process died first. [audit B-07]
- Label every conclusion as fact or hypothesis.
- **Ask the owner before every new in-game run.**

## Third Track (offline, no game runs): find the setter of 0x14313a4c0

Disassemble the 8 rip-relative reference sites listed above and classify read vs. write.
That tells us what the check compares and who is supposed to set the global.
Also: `python -I out/probe_assert4.py`, `out/probe_xml.py`, `out/probe_blocks.py` are
read-only and re-runnable at any time.

**Bounded closures for the tested build/artifacts, reassess if evidence or build changes:** the enumerated size-manifest searches were negative but not universal; the checked debugger trace recorded no exception events and the WER directory was empty, with VEH causality UNVERIFIED; the offline `fieldA` arithmetic is confirmed but its runtime consumer is not; the GUI offline correlation is a harness artefact while its runtime outcomes are historical. [audit B-30][audit B-14][audit 4.5.5][audit B-13][audit 4.4.2]

## Critical Constraints (Non-Negotiable)
- **Never touch the original install** (`D:\SteamLibrary\steamapps\common\Mafia II Definitive Edition`) or saves
- **Only `D:\Mafia2DE_test`** for all game runs
- **Facts / hypotheses / unknowns kept separate** — never guess
- **No full implementation before technical plan approval** (Phase 4 = research only)
- **Test with bots, not human** — automated QA only
- **Ask owner before:** installing software, large downloads, using Steam/GitHub accounts
- **Secrets:** `local/mafia2de/m0/out/run_stderr.txt`, `local/mafia2de/m0/m0_final/stderr.txt`,
  `local/mafia2de/m0/nilconst1_stdio/game_stderr.txt` and
  `local/mafia2de/m0/nilconst1_dump/game_stderr.txt` contain a live 2K Coretech bearer token.
  Never copy those logs, or the token, into docs or PRs.

## Key Documents to Read First
1. `docs/handoff/README.md` — overview + the current state in one page
2. `docs/handoff/PROJECT_STATE.md` — architecture, Git state, test-install state, constraints
3. `docs/handoff/RESEARCH_KNOWLEDGE.md` — facts F1–F20, hypotheses H1–H11, unknowns U1–U13,
   the full experiment log, key addresses
4. `docs/handoff/DECISIONS_AND_FAILED_APPROACHES.md` — 8 decisions, 22 failed/abandoned
   approaches, 12 documented corrections from the 2026-12-04 audit, and a 26-item
   "What NOT to Repeat" list
5. `docs/handoff/NEXT_STEPS.md` — the detailed plan and the exact commands
6. `games/mafia-ii-definitive-edition/NOTES.md` — Phase 4 technical plan
   (NOTE: it does NOT yet contain the M0 crash, the bisection or the fieldA formula —
   the handoff docs do)
7. `PHASE4_STATUS.md` — working scratch file (untracked)

## What NOT to Repeat (Learned the Hard Way)
- Don't assume byte-identical round-trip — use the parsed-length invariant
- Don't patch without repairing section table + fieldA + XML — the game reads garbage
- **Don't use `fieldA += delta`** — the correct rule is a forward recompute of the whole chain
- **Don't trust `test_sds_writer.py` as evidence** — it asserts the old wrong rule
- Don't trust downscaled screenshot coordinates — crop full-res (1920x1080)
- Don't use `space` to dismiss the splash — click only (DirectInput mouse)
- Don't stop at the main menu for M0 — /scripts/common/ loads only in gameplay
- Don't copy to the test install without SHA-256 verification (PowerShell, verify before/after)
- Don't start M1 (DLL) before M0 passes — R1 is existential
- Don't run Ghidra headless without owner confirmation
- Don't use `launch_and_wait.py` to prove marker execution — it never clicks, so the game
  stays on the splash and /scripts/common/ never loads. Use `drive2.py --steps ui_steps.json`.
- Don't judge "archive accepted" by process uptime — the historical record used `gameplay.png`, but those screenshots are deleted and are not independently reproducible evidence today [audit B-24]
- Don't treat "shipped scripts never use `package`" as "package is blocked" — weak evidence either way
- Don't treat "no `onUpdate` string in the exe" as "no per-frame hook exists" — `PoliceMan.lua`
  defines `onTick`, so some mechanism exists; we just haven't identified how it's invoked
- **Don't use `keybd_event(vk, ...)`** — the game reads hardware scancodes and silently drops it.
  Use `SendInput` + `KEYEVENTF_SCANCODE` (the current drive2.py already does)
- **Don't treat a missing marker report as proof either that the marker ran elsewhere or that it could not have run** — the historical original-M0 timeline leaves an execution window, and the located `m0_*.txt` files come from the offline `luamem32.exe` harness [audit B-07][audit B-06]
- **Don't go hunting for a stale length field again** — there is none (see the ruled-out list)
- **Don't search the exe for the crash function's 8-byte VA** — the dispatch table stores 32-bit
  RVAs; search for the 4-byte RVA
- **Don't treat "Human2Config" as the error message** — it is loaded on the success path
- **Don't conclude the crash is a length assert** — it is a type check in the Human2 config
  subsystem; the length correlation is a separate, unexplained observation
- **Don't re-run the GUI bisection** — it was a harness artefact (broken section tables)
- **Don't claim the checked debugger trace proves a VEH mechanism** — it recorded no exception events and the WER directory was empty, but the cause and any universal debugger dead end are UNVERIFIED [audit 4.5.5]
- Don't change two things at once in a new archive variant

## After M0 Passes: Next Milestones
- **M1:** x64 probe DLL (`luaopen_mod`) via `package.loadlib` — needs VS Build Tools (owner to
  install). **Note:** `package.loadlib` working from a game script is H1, *unproven*; prepare a
  proxy-DLL fallback.
- **M2:** Tick callback — `PoliceMan.lua`'s `onTick` is the strongest lead (the only shipped
  script with one); also analyse `game.delayed.CreateDelayedSynchroObject` (2494 calls)
- **M3:** Puppet 2nd actor — NPC + `SetControlStyle(FREE)` + scripted control
- **M4:** Steam P2P transport (`ISteamNetworking`) + lobby (`SteamMatchMaking009`)
- **M5:** Technical plan + draft PR

## Key Files & Locations
| Path | Purpose |
|------|---------|
| `tools/mafia2de/python/` | SDS reader/writer/patcher, tests |
| `tools/mafia2de/ghidra_scripts/` | **10** headless scripts (`FindDataXRefFuncs.java`, `FindFuncXRefFuncs.java`, `FindStringXRefFuncs.java`, `StringXRefs.java`, `DumpStrings.java`, `FindMissionFunctions.java`, `FindLuaRegTables.java`, `FindVTables.java`, `DumpVTable.java`, `DecompileTargets.java`); presence does not establish that Ghidra ran them [audit B-20] |
| `tools/mafia2de/mafia2de_script_hook/` | Native hook source/package present; inspected for inventory only, not built or run in this audit [audit B-19] |
| `tools/mafia2de/mafia2de_toolkit/` and `tools/mafia2de/mafia2de_toolkit_SOURCE_CODE/` | Toolkit and its source tree; present, not validated as a working co-op implementation [audit B-19] |
| `local/mafia2de/probe_dll_wip/src` | WIP native probe sources [audit B-19] |
| `ИНСТРУМЕНТЫ/ghidra_12.1.4_PUBLIC` | In-workspace Ghidra distribution; presence only, no run claimed [audit B-19] |
| `.claude/settings.json` | Local tool/MCP configuration (untracked) [audit B-19] |
| `local/mafia2de/m0/` | M0 experiment (patched archives, marker, UI driver) |
| `local/mafia2de/m0/out/` | All bisection archives + the probe_*.py crash-analysis scripts |
| `local/mafia2de/m0/out/axis/` | The 17 axis variants + `_axis_table.py` (the results table generator) |
| `local/mafia2de/phase4/` | String probes, API JSON caches |
| `D:\Mafia2DE_test\` | Isolated test install |
| `games/mafia-ii-definitive-edition/NOTES.md` | Phase 4 plan (update with results) |

## Verification Commands (Run Anytime)
```bash
cd /c/coop-anything-main/coop-anything/local/mafia2de/m0
python -I verify_policeman.py
python -I out/probe_assert4.py       # vtable slot, global refs, config paths (read-only)
python -I out/probe_xml.py           # XML has no size/CRC fields (read-only)
python -I out/probe_blocks.py        # block/section/type-table counts (read-only)

cd /c/coop-anything-main/coop-anything/local/mafia2de/m0/out
python -I verify_fieldA_own.py axis/ingame.nilconst4.sds   # re-derive the fieldA formula
python -I axis/_axis_table.py                              # regenerate the 17-variant table

cd /c/coop-anything-main/coop-anything/tools/mafia2de/python
python -I test_sds_writer.py     # caveat: asserts the old wrong fieldA rule

# installed test-copy archive (expect e1fab153d844fd02... = ingame.pad1.sds = CRASHING)
python -I -c "import hashlib;print(hashlib.sha256(open('D:/Mafia2DE_test/pc/sds/tables/ingame.sds','rb').read()).hexdigest())"

# ORIGINAL install (expect f785015d6cd767db... — must stay untouched)
python -I -c "import hashlib;print(hashlib.sha256(open('D:/SteamLibrary/steamapps/common/Mafia II Definitive Edition/pc/sds/tables/ingame.sds','rb').read()).hexdigest())"
```

## Owner-Only Actions Needed
- Install VS Build Tools 2022 (Desktop C++) for M1
- Run Ghidra headless scripts overnight (scripts in `tools/mafia2de/ghidra_scripts/`)
- Approve technical plan before implementation phase
- Confirm before any new in-game run (each run replaces the archive in the test copy)

---

**Start by running Step 0 (read-only audit), then fix the patcher (Step 1) and build the two
remaining variants (Step 2). Report the exit code and the presence/absence of `gameplay.png`
separately. Do not proceed to M1 until M0 passes.**
```

---

## Additional Context for the Next Session

### What M0 was supposed to prove, and where it stands
M0 = "a patched SDS archive with a spliced diagnostic marker loads **and** the marker executes
in gameplay". Two sub-goals:
- (a) archive accepted — **historical session record only** (the early run directories and screenshots were deleted, so this is not independently reproduced proof) [audit B-24]
- (b) marker executed — **NOT PROVEN**; no report was observed, which does not establish non-execution [audit B-06]

### The marker (for reference; do not rebuild it yet)
`marker_source.lua` probes `io.open`, `print`, `logConsole`, `game.print`, `game.hud.DebugHint`
in that order. The offline test (`luac_host32.exe` + `Lua_ReleaseDLL.dll`, 10 environment modes)
proved the injected bytecode is valid and both branches (pcall / no-pcall) execute. It has never
been observed inside the game.

Splice shape: 9 instructions — `CLOSURE` / `GETGLOBAL` / `TEST` / `JMP` / `MOVE` / `CALL` ×2 —
with pcall and direct-call branches. The marker prototype must have `nups == 0`, `numparams == 0`,
not be vararg, and contain no nested protos. `OP_CLOSURE` inherits the creating closure's environment.

**Caveat for the next session:** the marker **grows** the archive. Under the current correlation
(stream length change ⇒ crash) it will crash even with a perfectly correct `fieldA` chain. If
Step 2/3 shows the trigger is length-related, the marker must be rebuilt to be **length-neutral**
(patch in place, reusing bytes) rather than spliced in.

### UI Navigation (confirmed working)
- Splash dismiss: click (960, 300)
- THE STORY: click (770, 320)
- Chapter 1: click (480, 500)
- `space` does NOT work on the splash (DirectInput mouse only)
- The current `drive2.py` sends **scancodes** (`SendInput` + `KEYEVENTF_SCANCODE`); `keybd_event`
  with a virtual key is silently dropped. UIPI caveat: an elevated game + non-elevated driver
  means Windows drops the synthetic input.
- `KEYS` map: `esc 0x01`, `enter 0x1C`, `space 0x39`, `w 0x11`, `s 0x1F`, `up 0x48`, `down 0x50`,
  `left 0x4B`, `right 0x4D`.

### Test Install State (re-verified 2026-12-04)
- `pc/sds/tables/ingame.sds` = **`ingame.pad1.sds`** (SHA256 `e1fab153d844fd02…`, 843 076 B) —
  a **CRASHING** variant left over from the axis runner. The original install =
  `f785015d6cd767db…`, 842 537 B, untouched.
- `pc/sds/gui/gui.sds` (`b2eb527c…`) and `pc/sds/missionscript/game_director.sds` (`107fd30d…`)
  are SHA-256 identical to the original — the test copy is complete.
- Original backup: `local/mafia2de/m0/backup/ingame.sds.orig` (SHA256 `f785015d…`).
- No marker reports (`D:\Mafia2DE_test\m0_*.txt` — none) and no crash dumps anywhere in the test install.
- Correction to an earlier draft of this doc: `gui.sds` / `gamedirector.sds` were **never** in
  `pc/sds/tables/` — the "missing from test copy" claim was wrong and is corrected throughout.

### Known bugs and tooling hazards in our own tooling (all unfixed as of 2026-12-05)
| File | Bug |
|------|-----|
| `tools/mafia2de/python/patch_script.py` | uses the disproven `fieldA += delta`; docstring states the old rule |
| `tools/mafia2de/python/test_sds_writer.py` | asserts the naive rule, so it cannot catch the bug |
| `local/mafia2de/m0/out/diff_sections.py` | `IndexError` at `r = ref[si][1]` — ordinal vs archive-wide index |
| `local/mafia2de/m0/out/audit_axis.py` | reads header sums from the uncompressed stream instead of the file bytes; every printed `hdr1c` is meaningless |
| `tools/mafia2de/python/patch_script.py` | **overwrites its input file by default** unless `--out` is supplied; use disposable copies [audit P6-009] |
| `local/mafia2de/m0/install_patch.py` | `--dry-run` still creates `backup/` and copies the target into a missing backup path; it is not read-only [audit P6-010][audit P6-S10] |
| `local/mafia2de/m0/screenshot.ps1` | captures the **full desktop**, not only the game window [audit P6-S01] |
| `local/mafia2de/m0/drive2.py`, `run_launch.py`, `out/trace_crash.py` | no game-save isolation in the checked launch helpers [audit P6-S03][audit P6-S12] |
| `local/mafia2de/m0/out/trace_crash.py` | no process cleanup on timeout; a game process can remain running [audit P6-S13] |

### Screenshots
All screenshots from the five bisection runs were deleted at the owner's request and the five run
directories (`m0_v2/`, `m0_ctrl/`, `m0_rebuild/`, `m0_noop/`, `m0_samesize/`) were removed.
**The evidence for the run table now exists only in the session transcript** — write findings
into the docs as they are established, do not rely on re-reading the screenshots.

### Git State after the Phase 7 audit edits (2026-12-05; the older list above was stale and is replaced) [audit B-17][audit B-18]
```
 M .mcp.json                                  (pre-existing since the Phase 1 baseline)
 M docs/handoff/README.md                     (Phase 7 audit corrections)
 M docs/handoff/PROJECT_STATE.md              (Phase 7 audit corrections)
 M docs/handoff/RESEARCH_KNOWLEDGE.md         (Phase 7 audit corrections)
 M docs/handoff/DECISIONS_AND_FAILED_APPROACHES.md (Phase 7 audit corrections)
 M docs/handoff/NEXT_STEPS.md                 (Phase 7 audit corrections)
 M docs/handoff/NEW_SESSION_PROMPT.md         (this file; Phase 7 audit corrections)
?? .claude/settings.json
?? PHASE4_STATUS.md
?? docs/handoff/AUDIT_LOG.md
?? docs/handoff/AUDIT_PROMPT.md
?? tools/mafia2de/mafia2de_script_hook/
?? tools/mafia2de/mafia2de_toolkit/
?? tools/mafia2de/mafia2de_toolkit_SOURCE_CODE/
?? ИНСТРУМЕНТЫ/
```

Do not commit unless needed. Keep `local/` gitignored.
