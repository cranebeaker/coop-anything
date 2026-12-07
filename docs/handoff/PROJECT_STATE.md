# PROJECT_STATE.md — Mafia II: Definitive Edition Co-op

> **2026-12-06 update — ScriptHook-first path is now the active line of work.**
> The SDS-patching investigation below is kept as history; no SDS fallback is
> running. Confirmed since: a trusted `dxgi.dll` hook built from reviewed
> sources executes loose Lua in the game's own `lua_State` (M0-hook marker
> with per-run UUID), the original manager/machine/`lua_State` offsets were
> corrected for build 5172789, fail-closed `version.dll` profile isolation
> passed its test suite, and an automated keyboard run reaches **real
> Chapter 1 gameplay** with a live `game.game:GetActivePlayer()`
> (`C_WrapperPlayer`, position cross-checked against decompiled
> `M01Main.lua`). Original profile and all installed hashes verified
> unchanged after every run. Authoritative current status, run list and
> evidence paths: `local/mafia2de/m0/hook_m0_20261206/STATUS_M0_HOOK.md`.
> Current milestone: **one controlled puppet entity** (`--stage puppet`),
> then a second client and position sync.

**Last updated:** 2026-12-05 (independent-audit corrections); see the 2026-12-06 update above  
**Branch:** `game/mafia-ii-definitive-edition` (`c2e9d0d`) [audit B-17]  
**Working directory:** `C:\coop-anything-main\coop-anything\`

**Game identity:** Steam AppID `1030830`, buildid/TargetBuildID `5172789`, main exe version `1.0.0.1`, main exe SHA-256 `52598e65fc2967a88369265b93f75533fc06115f5474616c3a0203308cebe2d3`, Windows 11 Home `10.0.26300` x64 [audit A-09]. The Steam and test-copy executables had matching hashes in Phase 1 [audit A-09].

---

## Architecture Overview

**Engine:** Illusion Engine (Hangar 13 / 2K Czech) is the project documentation's identification; this audit did not independently establish the engine from the binary [audit A-10]. Directly checked: a 64-bit PE32+ main exe with Lua 5.1.2 statically linked.  
**Script layer:** All story/mission logic is Lua 5.1 bytecode inside SDS v19 archives (`pc/sds/`, `pc/sds_retail/`). No loose `.lua` files in the install.  
**Networking:** `steam_api64.dll` imported; game requests `SteamNetworking005` (legacy `ISteamNetworking` P2P) at `0x1401260d2`. `SteamNetworkingSockets` absent.  
**Threading:** Job system present (`C_JobManager`, `C_JobWorker`, `I_JobManagerWorker`, `"SDS loader thread"` at VA `0x141890828`). Which thread owns the game loop and Lua VM — unknown.  
**Saves:** Shared `Documents\My Games\Mafia II Definitive Edition\` across all copies — must redirect per instance for co-op testing.

**Mapped crash site:** the historical older-marker OS event maps to the engine's Human2-config subsystem at VA `0x140db6160`, `int3` RVA `0xdb6178`; the function compares a byte at `[this+0x68]` against runtime global `0x14313a4c0` through callee `0x140dad310`, whose code references four `/config/human2*.xml` paths [audit B-02]. The dispatch-table entry is at RVA `0x3272c40`, slot 8 (32-bit RVAs, not 64-bit VAs). This static site is **not proven** to be the fault site of every later axis crash [audit B-02].

**Observed axis correlation (2026-12-04):** every tested uncompressed-stream length change crashed; the tested direct increase of a Script section's stored `fieldA` crashed; the listed length-preserving edits survived [audit B-03][audit B-12]. The mechanism remains **unknown**, and H8–H11 in `RESEARCH_KNOWLEDGE.md` stay hypotheses.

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
├── tools/mafia2de/ghidra_scripts/  # 10 Java scripts; presence checked, run status not inferred [audit B-20]
│   ├── DumpVTable.java / FindDataXRefFuncs.java / FindFuncXRefFuncs.java / FindStringXRefFuncs.java
│   ├── DumpStrings.java / FindMissionFunctions.java / FindVTables.java
│   └── StringXRefs.java / DecompileTargets.java / FindLuaRegTables.java
├── tools/mafia2de/mafia2de_script_hook/ # Native dxgi.dll Lua hook + C++ source; not built/run in audit [audit B-19]
├── tools/mafia2de/mafia2de_toolkit/    # Toolkit and MCP integration; inventory only [audit B-19]
├── tools/mafia2de/mafia2de_toolkit_SOURCE_CODE/ # Toolkit source; inventory only [audit B-19]
├── ИНСТРУМЕНТЫ/ghidra_12.1.4_PUBLIC/  # In-repo Ghidra installation [audit B-19]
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
│   │   │   ├── trace_crash.py                       # mini-debugger; empty exception summary, VEH mechanism UNVERIFIED [audit 4.5.5]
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
│   ├── probe_dll_wip/src/          # Work-in-progress native probe source [audit B-19]
│   └── lua_scripts_all/            # 912 extracted chunks (gitignored)
├── games/mafia-ii-definitive-edition/
│   ├── NOTES.md                    # Phase 4 technical plan (facts F1-F9, hypotheses H1-H7, risks R1-R7, milestones M0-M5)
│   └── README.md                   # (to be written for PR)
└── docs/handoff/                   # This documentation (untracked)
```

---

## Key Tooling & Workspace Inventory (verified 2026-12-05)

| Path | Status at HEAD `c2e9d0d` | Notes |
|------|--------------------------|-------|
| `tools/mafia2de/python/sds_writer.py` | Committed | `ScriptSection` parsing, `section_table`, `apply_size_deltas`, XML slot RAMs, FNV-1 checksum. |
| `tools/mafia2de/python/patch_script.py` | Committed | Repairs sections but still uses the **wrong** `fieldA += delta` rule [audit B-21]. Overwrites the input when `--out` is absent [audit P6-009]. |
| `tools/mafia2de/python/test_sds_writer.py` | Committed | 31 checks pass but assert the same wrong rule [audit B-21]; its writes are TemporaryDirectory-only [audit B-28]. |
| `tools/mafia2de/ghidra_scripts/` | Committed | 10 scripts present [audit B-20]; no claim that Ghidra ran them. |
| `tools/mafia2de/mafia2de_script_hook/` | Untracked | Native `dxgi.dll` Lua hook source + README; presence/read only [audit B-19]. |
| `tools/mafia2de/mafia2de_toolkit/` and `mafia2de_toolkit_SOURCE_CODE/` | Untracked | Toolkit, source, MCP integration; inventory/read only [audit B-19]. |
| `ИНСТРУМЕНТЫ/ghidra_12.1.4_PUBLIC/` | Untracked | In-repo Ghidra installation [audit B-19]. |
| `local/mafia2de/probe_dll_wip/src` | Git-ignored | Work-in-progress native probe source [audit B-19]. |
| `PHASE4_STATUS.md` | Untracked | Owner-side scratch file; out of audit scope, no content asserted here. |
| `.claude/settings.json` | Untracked | Session-local settings [audit B-18]. |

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

## Git State at Phase 7 Start (2026-12-05)

- Branch: `game/mafia-ii-definitive-edition`; HEAD: `c2e9d0d` [audit B-17].
- Pre-existing modifications: ` M .mcp.json` and ` M docs/handoff/README.md` (the latter from an earlier interrupted Phase 7 attempt) [audit B-18].
- Pre-existing untracked paths: `.claude/settings.json`, `PHASE4_STATUS.md`, `docs/handoff/AUDIT_LOG.md`, `docs/handoff/AUDIT_PROMPT.md`, `tools/mafia2de/mafia2de_script_hook/`, `tools/mafia2de/mafia2de_toolkit/`, `tools/mafia2de/mafia2de_toolkit_SOURCE_CODE/`, and `ИНСТРУМЕНТЫ/` [audit B-18][audit B-19].
- The old lists that claimed modified `NOTES.md`, `patch_script.py`, `sds_writer.py`, `test_sds_writer.py`, or an `Оплата/` directory were stale and have been removed [audit B-18].
- This Phase 7 continuation only edits the six handoff documents plus `AUDIT_LOG.md`; no commits, checkouts, resets, restores, adds, or pushes are performed.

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

## M0 Experiment State — historical bisection record

**Evidence status (audit):** the five early run directories/screenshots were deleted; their acceptance outcomes survive only as historical session records, not independently rechecked evidence [audit B-24]. On that historical record:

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

**Timing:** the historical session record says the early marker runs reached `gameplay.png` and then crashed during the 20-second wait [audit B-24]. This must not be applied to the later axis crashes below [audit B-02].

> Correction to an earlier reading of the session transcript: the absence of `07_gameplay.png` in `m0_v2`/`m0_noop` is **not** evidence of anything — that file name comes from an older `drive2.py`; the current driver writes `gameplay.png`. The early screenshots themselves are no longer available for independent verification [audit B-24].

**Timezone note:** local time = UTC+2. The single OS Application Error event (02.12.2026 23:21:44 local = 21:21:44 UTC = 02.12) belongs to run #6, **not** to the 03.12 runs. On 03.12 Windows Error Reporting wrote no separate Application Error entries.

### The 17-variant axis experiment (2026-12-04)

Run with `python -I out/run_axis.py --variant <name>`; logs in `local/mafia2de/m0/out/axis/<name>.drive.log`. Full table with hashes in `RESEARCH_KNOWLEDGE.md` §F10a.

**Summary:** 5 survive, 12 crash with `0x80000003` [audit B-03]. All 12 axis crashes stopped before Chapter-1 entry/gameplay in their drive logs; all five survivors reached gameplay [audit B-02]. The observed correlations are:

> Every tested uncompressed stream length change crashed [audit B-05].
> The tested direct increase of a Script section's stored `fieldA` crashed [audit B-13].
> The listed length-preserving edits survived [audit B-12].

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

## Known Bugs and Tooling Hazards (audit reviewed 2026-12-05, unfixed)

| File | Bug / hazard |
|------|-----|
| `tools/mafia2de/python/patch_script.py` | Uses the **disproven** rule `fieldA += delta` [audit B-21]. Correct rule: **recompute the chain forward** in section order — `b = (sum of XML SlotRamRequired of preceding resources) mod 4`, then `off = b; for each chunk: off = align4(off) + chunkSize; fieldA = off - b`. It **overwrites the input archive by default** when `--out` is absent [audit P6-009]. |
| `tools/mafia2de/python/test_sds_writer.py` | Asserts the naive rule, so it **cannot** catch that bug [audit B-21]. Needs the formula plus a real-archive unit test. Writes go to `TemporaryDirectory`; this is not a read-only check [audit B-28]. |
| `local/mafia2de/m0/install_patch.py` | Even `--dry-run` creates `backup/` and copies a target into a missing backup [audit P6-010][audit P6-S10]. |
| `local/mafia2de/m0/out/diff_sections.py` | `IndexError` at `r = ref[si][1]` — ordinal vs archive-wide index; not executed in Phase 7. |
| `local/mafia2de/m0/out/audit_axis.py` | Line 99 reads the header sums from the *uncompressed stream* instead of the file bytes, so every printed `hdr1c` is meaningless [audit P6-S11]. |
| `local/mafia2de/m0/screenshot.ps1` | Captures the **entire desktop**; keep outputs private [audit P6-S01]. |
| Game-launch helpers | `drive2.py`, `trace_crash.py`, `exp_marker.py`, `run_launch.py` contain no explicit Documents/save isolation [audit P6-S03][audit P6-S12]. `trace_crash.py` has no process-termination cleanup on timeout/interruption [audit P6-S13]. |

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
13. **The GUI offline structural premise is confirmed:** every archive recorded as crashing has a broken section table, every archive recorded as surviving is intact [audit 4.4.2]. The runtime outcomes are historical because no GUI run logs survive; this does not justify a blanket universal claim independent of new evidence [audit 4.4.2].
14. **Secret hygiene** — `local/mafia2de/m0/out/run_stderr.txt`, `local/mafia2de/m0/m0_final/stderr.txt` and `local/mafia2de/m0/nilconst1_stdio/game_stderr.txt` / `nilconst1_dump/game_stderr.txt` contain a live 2K Coretech bearer token. Never copy those logs into docs or PRs.
15. **The "survived 90 s" rows are void.** `M0MIN`, `M0FULL`, `v_read`, `v_fenv`, `v_pairs`, `v_io` patched `SdsLoad.lua` in broken archives, and their verdict only meant process liveness [audit 4.4.2]. They are not M0 or marker-execution evidence.
16. **Offline picture (2026-12-03/04):** the four Human2 configs are resources #13–#16 of `ingame.sds`, after patched resource #8; "archive loading aborted before config registration" is only a hypothesis [audit B-13]. The offline `fieldA` formula is confirmed, but the one-runtime-arena interpretation is not [audit B-13][audit 4.1.5]. Tested GUID digest constructions did not match; preserving the identifier after mutation is not proven sufficient [audit B-27]. RAM tag strings **do** have code references; whether their parsed values affect loading remains unknown [audit 4.7.6].
17. **Every checked section carries its declared RAM at payload+10**, equal to XML `<SlotRamRequired>`, with a per-type u16 version at payload+8 — verified over the three pristine backups (147 + 88 + 7 sections, 0 mismatches).
18. **The patcher's `fieldA` rule is wrong and must be fixed before the next patch is built** [audit B-21]. `fieldA += delta` can be stale even for +1 growth and for later Script sections; the correct rule is a **forward recompute of the whole chain**.
19. **Checked debugger/WER probes were negative:** the surviving trace summary contains no `EXCEPTION_DEBUG_EVENT`, and the configured LocalDumps directory is empty [audit 4.5.5]. The claim that the engine's VEH swallows the breakpoint is **UNVERIFIED**; do not state a universal debugger dead end as established mechanism [audit 4.5.5].
20. **The surviving marker reports are not the game's.** The `m0_*.txt` files examined come from offline Lua harnesses; no artifact checked demonstrates in-game marker execution [audit B-06][audit 4.6.4].
21. **Bounded size-manifest negative result:** no expected stream-length manifest was found in the checked exe (3 138 844 as u32 LE/BE), `sdsconfig.bin`, `pc/sds/DataCL.txt`, checked `sds_XX/sds_list.txt`, checked `dabing_resources.xml`, name-table MemFiles or `vfs.bin` [audit B-14]. This does not prove universal nonexistence; the expected-length source remains unknown.
22. **The test copy currently holds the `pad1` variant** whose preserved run crashed [audit B-02]. Restore a pristine test archive before any future owner-approved run.
