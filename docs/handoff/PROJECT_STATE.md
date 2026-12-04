# PROJECT_STATE.md — Mafia II: Definitive Edition Co-op

**Last updated:** 2026-12-04  
**Branch:** `game/mafia-ii-definitive-edition` (fee8b6c)  
**Working directory:** `C:\coop-anything-main\coop-anything\`

---

## Architecture Overview

**Engine:** Illusion Engine (Hangar 13 / 2K Czech) — 64-bit, PE32+, Lua 5.1.2 statically linked into the main exe.  
**Script layer:** All story/mission logic is Lua 5.1 bytecode inside SDS v19 archives (`pc/sds/`, `pc/sds_retail/`). No loose `.lua` files in the install.  
**Networking:** `steam_api64.dll` imported; game requests `SteamNetworking005` (legacy `ISteamNetworking` P2P) at `0x1401260d2`. `SteamNetworkingSockets` absent.  
**Threading:** Job system present (`C_JobManager`, `C_JobWorker`, `I_JobManagerWorker`, `"SDS loader thread"` at VA `0x141890828`). Which thread owns the game loop and Lua VM — unknown.  
**Saves:** Shared `Documents\My Games\Mafia II Definitive Edition\` across all copies — must redirect per instance for co-op testing.

**Where the M0 crash lands:** the engine's Human2-config subsystem, not the script VM. Failing method VA `0x140db6160` (`.pdata` bounds `0x140db6160..0x140db61a2`), `int3` at RVA `0xdb6178`; compares a byte at `[this+0x68]` against the runtime global `0x14313a4c0` via callee `0x140dad310`; the callee knows `/config/human2config.xml`, `/config/human2controlstyles.xml`, `/config/human2scriptdamages.xml`, `/config/human2animstyles.xml`. Vtable entry at RVA `0x3272c40`, slot 8 (this exe's dispatch tables store **32-bit RVAs**, not 64-bit VAs).

**What the crash trigger looks like now (2026-12-04, from 17 axis runs):** the uncompressed stream **length** changing ⇒ crash; a Script section's stored **`fieldA`** changing ⇒ crash; a length-preserving content-only edit ⇒ survives. The mechanism is **unknown** — every explanation is an explicitly labelled hypothesis (H8–H11 in `RESEARCH_KNOWLEDGE.md`).

---

## Directory Structure (Key Paths)

```
coop-anything/
├── tools/mafia2de/python/          # SDS tooling (repo-tracked)
│   ├── sds_reader.py               # Parse SDS v19 archives
│   ├── sds_writer.py               # Rebuild SDS v19 (section table, RAM budgets, FNV-1 checksum)
│   ├── patch_script.py             # Safe script replacement (chunk, section table, fieldA, XML SlotRamRequired)
│   │                              #   ⚠️ fieldA rule is DISPROVEN (uses fieldA += delta) — must be fixed
│   ├── test_sds_writer.py          # 31 tests — ALL PASS, but they assert the WRONG fieldA rule
│   └── extract_lua.py              # Dump all Lua chunks from SDS
├── tools/mafia2de/ghidra_scripts/  # 4 headless scripts, written but NEVER RUN by Ghidra
│   ├── DumpVTable.java
│   ├── FindDataXRefFuncs.java
│   ├── FindFuncXRefFuncs.java
│   └── FindStringXRefFuncs.java
├── local/mafia2de/                 # Git-ignored, owner's workspace
│   ├── m0/                         # M0 experiment
│   │   ├── backup/ingame.sds.orig  # Pristine backup (SHA256: f785015d6cd767db...)
│   │   ├── out/                    # All generated archives of the M0 bisection + probe scripts
│   │   │   ├── ingame.policeman.patched.sds        # full marker      (570d0db3..., 844457 B)
│   │   │   ├── ingame.policeman.patched.oldmarker.sds# previous marker (186bf26c..., 844468 B)
│   │   │   ├── ingame.noop.sds                     # no-op probe      (b4235376..., 843054 B)
│   │   │   ├── ingame.samesize.sds                 # 1-byte same-size (323cea21..., 843043 B)
│   │   │   ├── _rebuild_ingame.sds                 # rebuild only     (7cdc37ce..., 843043 B)
│   │   │   ├── expA_same_size.sds / expB_pad16.sds / expB_pad5721.sds
│   │   │   │                                        # size-preserving STRUCTURAL variants — BUILT BUT BROKEN, never run
│   │   │   ├── gui_*.sds / Gv_*.sds / M0GUI.gui.sds  # GUI-archive family — ALL broken section tables (harness artefact)
│   │   │   ├── v_read/v_io/v_pairs/v_fenv .ingame.sds# ingame variants — "survived 90 s" rows are VOID (broken archives)
│   │   │   ├── probe_assert.py … probe_assert4.py   # crash-function disassembly
│   │   │   ├── probe_xml.py / probe_blocks.py       # negative probes (XML fields, block counts)
│   │   │   ├── trace_crash.py                       # mini-debugger (DEAD END: engine's VEH swallows the breakpoint)
│   │   │   ├── build_axis_variants.py / 2 / 3       # builders for the 17 axis variants
│   │   │   ├── run_axis.py                          # installs one variant, drives the game, records the verdict
│   │   │   ├── _axis_table.py                       # generates the results table
│   │   │   ├── audit_axis.py                        # ⚠️ has a header-sum bug (reads the stream, not the file)
│   │   │   ├── diff_sections.py                     # ⚠️ has an IndexError (ordinal vs archive-wide index)
│   │   │   ├── verify_fieldA_own.py                 # independent re-derivation of the fieldA formula
│   │   │   ├── NOTES_fieldA_formula_O14.md          # authoritative fieldA write-up
│   │   │   ├── _sections_ram_fields.py              # per-section RAM field at payload+10 verifier
│   │   │   └── spec_*.txt                           # patch specs used to build each variant
│   │   ├── out/axis/                               # the 17 axis variants + their drive logs
│   │   ├── drive2.py               # UI driver (owner-rewritten) — scancode SendInput; menu navigation + screenshots
│   │   ├── ui_steps.json           # Navigation: splash → main menu → THE STORY → Chapter 1 → gameplay
│   │   ├── verify_policeman.py     # Full verification (ALL OK)
│   │   ├── launch_and_wait.py      # Launch + watch for marker report — DOES NOT navigate menus (stays on splash)
│   │   └── *.lua / *.chunk         # Marker sources, compiled prototypes
│   ├── phase4/                     # String probes, API JSON caches
│   └── lua_scripts_all/            # 912 extracted chunks (gitignored)
├── games/mafia-ii-definitive-edition/
│   ├── NOTES.md                    # Phase 4 technical plan (facts F1-F9, hypotheses H1-H7, risks R1-R7, milestones M0-M5)
│   └── README.md                   # (to be written for PR)
└── docs/handoff/                   # This documentation (untracked)
```

---

## Key Files (Modified Since Last Commit)

| File | Status | Purpose |
|------|--------|---------|
| `games/mafia-ii-definitive-edition/NOTES.md` | Modified | Phase 4 plan with 9 facts, 7 hypotheses, 7 risks, 5 milestones. **Not yet updated with the M0 crash, the bisection or the fieldA formula.** |
| `tools/mafia2de/python/sds_writer.py` | Modified | Added `ScriptSection` parsing, `section_table`, `apply_size_deltas`, `xml_script_slot_rams`, `set_xml_script_slot_ram`, FNV-1 header checksum |
| `tools/mafia2de/python/patch_script.py` | Modified | `_replace_chunks` repairs section table, updates `fieldA` and XML `SlotRamRequired` in lockstep, `_apply` shared path. **The `fieldA` rule is now known to be wrong — see Known Bugs below.** |
| `tools/mafia2de/python/test_sds_writer.py` | Modified | New tests: `test_patch_many`, `test_section_table`, `test_ram_budget`. **Asserts the wrong rule — see Known Bugs below.** |

**Untracked (git status):**
- `docs/` — this handoff documentation set (6 files)
- `PHASE4_STATUS.md` — working scratch file
- `tools/mafia2de/ghidra_scripts/*.java` — 4 new Ghidra headless scripts
- `.claude/settings.json` — session-local settings
- `Оплата/` — owner's folder, untouched

---

## Tool Versions & Dependencies

| Tool | Version | Notes |
|------|---------|-------|
| Python | 3.14 (user's) | Scripts run with `-I` (isolated mode) |
| Ghidra | 12.1.4 PUBLIC | Project: `D:/Mafia2DE_ghidra/Mafia2DE_stage{1,2,3}.gpr` |
| Visual Studio | Not yet installed | Needed for M1 (x64 probe DLL) |
| Steam | Owner's account | AppID 1030830 |
| `steam_api64.dll` | 4.28.51.07 | In test install `pc/` |
| `pefile` / `capstone` | installed | Used by the `probe_*.py` crash-analysis scripts |

---

## Current Git State

```bash
# Branch
* game/mafia-ii-definitive-edition  fee8b6c Mafia II: Definitive Edition: SDS v19 format, reader, writer and script patcher

# Modified (staged/unstaged)
 M games/mafia-ii-definitive-edition/NOTES.md
 M tools/mafia2de/python/patch_script.py
 M tools/mafia2de/python/sds_writer.py
 M tools/mafia2de/python/test_sds_writer.py

# Untracked
?? .claude/settings.json
?? PHASE4_STATUS.md
?? docs/
?? tools/mafia2de/ghidra_scripts/DumpVTable.java
?? tools/mafia2de/ghidra_scripts/FindDataXRefFuncs.java
?? tools/mafia2de/ghidra_scripts/FindFuncXRefFuncs.java
?? tools/mafia2de/ghidra_scripts/FindStringXRefFuncs.java
?? Оплата/
```

---

## Test Install State (`D:\Mafia2DE_test`)

| File | SHA-256 (16) | Size | Status |
|------|--------------|------|--------|
| `pc/sds/tables/ingame.sds` | `e1fab153d844fd02` | 843 076 | **`ingame.pad1.sds` — a CRASHING variant.** It was the last one installed by the axis runner. The game will `int3` with this file in place. |
| `backup/ingame.sds.orig` | `f785015d6cd767db` | 842 537 | Pristine original (matches Steam install) |
| `out/axis/ingame.pad1.sds` | `e1fab153d844fd02` | 843 076 | Identical to the installed file |
| `pc/sds/gui/gui.sds` | `b2eb527ccc520b41` | 2 697 688 | Identical to original ✓ |
| `pc/sds/missionscript/game_director.sds` | `107fd30d9651122c` | 38 708 | Identical to original ✓ |

Original install (must never change): `D:\SteamLibrary\steamapps\common\Mafia II Definitive Edition\pc\sds\tables\ingame.sds` = `f785015d6cd767db`, 842 537 B — **verified unchanged** on 2026-12-04.

> ⚠️ **Correction to the previous handoff (2026-12-03):** that version claimed the *surviving*
> same-size archive `323cea21…` was installed. That is **no longer true** — the axis runner left
> `ingame.pad1.sds` (`e1fab153d844fd02…`), a **crashing** variant, in the test copy. Any run
> started without reinstalling a variant will crash for that reason alone. **Reinstall a known
> variant before drawing any conclusion from a run.**

**Correction to an earlier note:** the claim that `gui.sds` / `gamedirector.sds` are "missing from the test copy" is **wrong**. They were never in `pc/sds/tables/` — `gui.sds` lives in `pc/sds/gui/`, and the game-director scripts live in `pc/sds/missionscript/`. Both are present in the test copy and byte-identical to the original.

**No marker reports exist** in the test install (`D:\Mafia2DE_test\m0_*.txt` — none), and there are **no crash dumps** (`.dmp`) anywhere in the test install. The game writes **no** log file at all.

**Verification:** `python -I verify_policeman.py` → **ALL OK** (version, timestamp, section table, 30 script records, GUID/path preserved, chunk byte-identical, size field updated, other scripts untouched, chunk loads, fieldA==XML SlotRamRequired, header sums match XML).

**Test suite:** `tools/mafia2de/python/test_sds_writer.py` → **ALL TESTS PASSED** (6 test functions, 31 individual checks) — **but this proves less than it appears to**: the tests assert `fieldA grew by the chunk size`, i.e. the very rule that has now been **disproven**. They will keep passing with a buggy patcher.

---

## M0 Experiment State — the bisection that was actually run

All runs: `python -I drive2.py --steps ui_steps.json --label <label> --clean-reports --seconds 60`, test copy only.

| # | Archive | SHA-256 (16) | File size | Uncompressed stream | Verdict |
|---|---------|--------------|-----------|---------------------|---------|
| 1 | Steam original (control) | `f785015d6cd767db` | 842 537 | 3 138 844 | ✅ alive after the 20 s gameplay wait; driver closed it |
| 2 | Rebuild only (no content change) | `7cdc37ce34d2a523` | 843 043 | 3 138 844 | ✅ alive after the 20 s gameplay wait; driver closed it |
| 3 | Same-size edit (`onTick`→`onTicK`) | `323cea21e4d72c57` | 843 043 | 3 138 844 | ✅ alive after the 20 s gameplay wait; driver closed it |
| 4 | No-op probe spliced | `b4235376fef7f34c` | 843 054 | 3 138 935 (+91) | ❌ **exit 2147483651 = `0x80000003`** during the 20 s wait |
| 5 | Full marker spliced | `570d0db3281b7d07` | 844 457 | 3 145 467 (+6 623) | ❌ **exit 2147483651 = `0x80000003`** during the 20 s wait |
| 6 | Older marker build | `186bf26c3799035f` | 844 468 | — | ❌ **exit 2147483651**; OS Application Error event 02.12.2026 23:21:44 local, fault offset `0xdb6178` |

**Crash detection method:** `drive2.py` detects the crash purely via `proc.poll() is not None` and prints the process return code. `2147483651` is the OS-provided NTSTATUS `STATUS_BREAKPOINT` (`0x80000003`) — i.e. the "crashed" verdicts are **OS-attested**, not inferred. `drive2.py` never reads the Windows event log.

**Timing:** in *every* run the driver reached step 6 and took the `gameplay.png` screenshot successfully. The crash then happened during step 7 (`wait 20s`). So: archive accepted → gameplay reached → engine `int3` within ~20 s.

> Correction to an earlier reading of the session transcript: the absence of `07_gameplay.png` in `m0_v2`/`m0_noop` is **not** evidence of anything — that file name comes from an older `drive2.py`; the current driver writes `gameplay.png`, which is present in all five runs.

**Timezone note:** local time = UTC+2. The single OS Application Error event (02.12.2026 23:21:44 local = 21:21:44 UTC = 02.12) belongs to run #6, **not** to the 03.12 runs. On 03.12 Windows Error Reporting wrote no separate Application Error entries.

### The 17-variant axis experiment (2026-12-04)

Run with `python -I out/run_axis.py --variant <name>`; logs in `local/mafia2de/m0/out/axis/<name>.drive.log`. Full table with hashes in `RESEARCH_KNOWLEDGE.md` §F10a.

**Summary:** 6 survive, 11 crash with `0x80000003`. The rule that fits every row:

> **Uncompressed stream length changing ⇒ crash.**
> **A Script section's stored `fieldA` changing ⇒ crash.**
> **Length-preserving content-only edit ⇒ survives.**

Notable rows:
- `pad1` (append 1 byte to the `PoliceMan.lua` chunk, stale `fieldA` by +1) → **CRASH**
- `pm_broken` (`ncode` set to `0x00100000` in place, same length, chunk no longer parses) → **SURVIVED**
- `nilconst4` / `nilconst8` — `fieldA` is **formula-consistent** and still **CRASH**
- `ramoff_other` (XML block 0 `SlotRamRequired` 363940→363941, 0 stream bytes changed) → **SURVIVED**
- `hdrslotram1000` / `vramoff1` / `xmltext` — 0 stream bytes changed → **SURVIVED**
- `ramoff1000` (sec8's stored `fieldA` 54118→55118, length unchanged) → **CRASH**
- `tail1/4/8` (bytes appended at the stream tail, no Script section touched) → **CRASH**

**The mechanism is unknown.** Whether a *valid* length-preserving structural change crashes is **untested** (H8). Everything explanatory is a labelled hypothesis.

---

## Known Bugs in the Tooling (all unfixed as of 2026-12-04)

| File | Bug |
|------|-----|
| `tools/mafia2de/python/patch_script.py` | Uses the **disproven** rule `fieldA += delta` (and its docstring states it). Correct rule: **recompute the chain forward** in section order — `b = (sum of XML SlotRamRequired of preceding resources) mod 4`, then `off = b; for each chunk: off = align4(off) + chunkSize; fieldA = off - b`. |
| `tools/mafia2de/python/test_sds_writer.py` | Asserts the naive rule (`ok fieldA grew by the chunk size`, `ok xml RAM budget grew by the chunk size`), so it **cannot** catch the bug. Needs the formula plus a real-archive unit test. |
| `local/mafia2de/m0/out/diff_sections.py` | `IndexError` at `r = ref[si][1]` — `ref` is the list of Script sections in ordinal order while `si` is the archive-wide index; must iterate positionally. |
| `local/mafia2de/m0/out/audit_axis.py` | Line 99 reads the header sums from the *uncompressed stream* instead of the file bytes, so every printed `hdr1c` is meaningless. |

---

## Constraints & Limitations

1. **Original install never touched** — all work in `D:\Mafia2DE_test`; original verified unchanged 2026-12-04
2. **No game files in PRs** — only tools, write-ups, playbook updates
3. **Test with bots** — human playtest ≠ test plan
4. **Facts/hypotheses/unknowns separated** — never present guess as fact
5. **No full co-op implementation before plan approval** — Phase 4 is research only
6. **Steam account / large downloads** — ask owner first
7. **Documents folder shared** — saves go to `%USERPROFILE%\Documents\My Games\Mafia II Definitive Edition\`; must redirect for multi-instance
8. **VS not installed** — M1 (probe DLL) blocked until installed
9. **Ghidra headless scripts written but not run** — can be run overnight
10. **`package.loadlib` availability in the game's script sandbox is unproven (H1)** — the `package` library exists in the exe's `luaL_Reg` tables, but shipped scripts never use it. M1 must be prepared with a proxy-DLL fallback.
11. **M0 is not passed.** The marker has never been observed to execute. Any downstream plan that assumes "scripts in a patched archive run" is currently **unproven** — the crash is the open question, not a solved detail.
12. **Length vs. structure vs. content is still partly confounded.** The 17 axis runs separated length and `fieldA` from content, but the surviving content edits (`samesize`, `pm_broken`) were either a 1-byte change or a **broken** chunk. A **valid** length-preserving structural change has never been run. `expA_same_size.sds` / `expB_pad16.sds` / `expB_pad5721.sds` exist but are **broken** (one-byte corruption of the `SdsLoad.lua` chunk / broken section table) and were never run.
13. **The GUI-archive crash family is RESOLVED as a harness artefact** — every archive recorded as crashing has a broken section table, every surviving one is intact. There is no second engine crash family and no separate bisection is needed.
14. **Secret hygiene** — `local/mafia2de/m0/out/run_stderr.txt`, `local/mafia2de/m0/m0_final/stderr.txt` and `local/mafia2de/m0/nilconst1_stdio/game_stderr.txt` / `nilconst1_dump/game_stderr.txt` contain a live 2K Coretech bearer token. Never copy those logs into docs or PRs.
15. **The "survived 90 s" rows are void.** `M0MIN`, `M0FULL`, `v_read`, `v_fenv`, `v_pairs`, `v_io` patched `SdsLoad.lua` (not `PoliceMan.lua`) in broken archives, and their verdict only ever meant "the process was still alive at the timeout". Only the `drive2.py` runs are trustworthy.
16. **New offline picture (2026-12-03/04):** the four Human2 configs the assert probes are resources #13–#16 of `ingame.sds` itself, after the patched resource #8 → the assert most likely means "the archive load was aborted before the configs were registered". The RAM-arena *interpretation* of `fieldA` is **confirmed** (it is the resource's slot in one shared arena); what is dead is the narrower claim that `fieldA` equals the section's Lua heap usage. The GUID is **exonerated** (not a content digest — keeping it unchanged is correct), and the RAM tag strings are referenced nowhere in the exe.
17. **Every section carries its own declared RAM at payload+10**, equal to the XML `<SlotRamRequired>`, with a per-type u16 version at payload+8 — verified over 147 + 88 + 7 sections with **0 mismatches**.
18. **The patcher's `fieldA` rule is wrong and must be fixed before the next patch is built.** `fieldA += delta` produces a **stale** value even for a +1 growth (alignment absorbs it), and it is wrong for every later Script section in the archive (their `ram_before` shifts). The correct rule is a **forward recompute of the whole chain**.
19. **The engine's crash output is not reachable.** WER LocalDumps writes no dump, and the engine's own VEH swallows the breakpoint before any debugger sees it — running under `DEBUG_ONLY_THIS_PROCESS` produced **no** `EXCEPTION_DEBUG_EVENT` at all. Debugging this crash from inside is a dead end without patching the VEH.
20. **The marker reports are not the game's.** The `m0_*.txt` files come from the offline `luamem32.exe` harness; the game writes no log file at all.
21. **No size manifest exists anywhere.** Not in the exe (3 138 844 → 0 hits LE *and* BE as a u32), not in `sdsconfig.bin` (fully parsed: 55 names + a 938-byte binary tail, **no sizes**), not in `pc/sds/DataCL.txt` (`DataCL192488`), not in `pc/sds_XX/sds_list.txt`, not in `pc/sds_XX/dabing_resources.xml`, not in the name-table MemFiles.
22. **The test copy currently holds a CRASHING variant** (`ingame.pad1.sds`). Reinstall before any run.
