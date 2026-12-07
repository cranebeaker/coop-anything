# Mafia II: Definitive Edition — Handoff Documentation

**Project:** Mafia II: Definitive Edition co-op mod (Steam AppID 1030830)  
**Branch:** `game/mafia-ii-definitive-edition`  
**Last commit:** `c2e9d0d` — "tools/mafia2de: SDS v19 section/fieldA tooling from the M0 bisection" [audit B-17]  
**Date:** 2026-12-05 (independent-audit corrections; original research dated 2026-12-04)  
**Owner:** iwakur4a  
**Claude model:** Sonnet 5.5

---

## Project Goal

Add cooperative multiplayer to Mafia II: Definitive Edition (2020 remaster). No existing co-op mod exists for this version — build from zero. The original Mafia II (2010) mods (M2-MP, m2o-reborn) are abandoned and incompatible. Mafia: Definitive Edition (2020) is a different game (HavokScript, SDS v20+Oodle) — its co-op projects (MafiaMP, MafiaCoop/JustAddMP) are licence-restricted and not directly reusable.

---

## Current State (Phase 4 — Research & Design)

| Phase | Status |
|-------|--------|
| 0. Triage | ✅ Done — game identified, test copy created |
| 1. Research | ✅ Done — no DE co-op mods; Mafia: DE projects analysed |
| 2. Workspace | ✅ Done — `D:\Mafia2DE_test` (isolated, SHA-256 verified) |
| 3. Understand | 🔄 In progress — SDS v19 reader/writer have passing offline tests, but `patch_script.py` still uses the wrong `fieldA` rule; runtime Lua execution is unproven [audit B-21] |
| 4. Choose/Design | 🔄 **In progress** — M0 experiment **run and it CRASHED**; the crash trigger is now narrowed to a two-axis rule, but the root cause is still not found |

---

## M0 Result: FAILED — the game crashes on a patched `ingame.sds`

**Do not read this as "the archive format is broken".** The picture is much narrower and much more confusing than that:

| # | Archive under test | SHA-256 (16) | File size | Outcome |
|---|--------------------|--------------|-----------|---------|
| 1 | Steam original, untouched (control) | `f785015d6cd767db` | 842 537 | ✅ survived, reached gameplay |
| 2 | Rebuilt by our writer, **no content change** | `7cdc37ce34d2a523` | 843 043 | ✅ survived, reached gameplay |
| 3 | Same-size edit (`onTick` → `onTicK`, 1 byte) | `323cea21e4d72c57` | 843 043 | ✅ survived, reached gameplay |
| 4 | No-op probe spliced in (stream +91 B) | `b4235376fef7f34c` | 843 054 | ❌ **crash**, exit `2147483651` (`0x80000003`) |
| 5 | Full marker spliced in (stream +6 623 B) | `570d0db3281b7d07` | 844 457 | ❌ **crash**, exit `2147483651` (`0x80000003`) |
| 6 | Older marker build (previous session) | `186bf26c3799035f` | 844 468 | ❌ **crash**, exit `2147483651` — the only run with an OS Application Error event (fault offset `0xdb6178`) |

**Evidence status (audit 2026-12-05):** these six rows are a historical session record; the five early run directories/screenshots were later deleted, so the audit could not independently verify their visual acceptance evidence [audit B-24]. The table is not a fresh test result [audit B-24]. On that historical record:
- A rebuilt-but-unmodified archive reportedly reached gameplay (row 2); offline round-trip checks also support the writer, but neither fact explains every patched-archive crash [audit B-24].
- The original marker runs reportedly reached Chapter 1 gameplay and crashed during the following 20-second wait [audit B-24]. This timing must not be applied to the later axis crashes below [audit B-02].
- **Marker execution was never observed** [audit B-06]. No in-game marker report was produced [audit B-06]. M0 ("marker executes in gameplay") is **NOT** achieved; absence of a report does not prove that no code executed [audit B-06].
- Exit `2147483651 = 0x80000003 = STATUS_BREAKPOINT`; see the scoped crash forensics below.

### The 17 axis variants plus two earlier controls (19 rows, 2026-12-04)

All 17 axis variants have surviving `drive2.py` logs from `D:\Mafia2DE_test`; `samesize` and `rebuild` are the two earlier historical controls [audit B-04][audit B-24]. The axis result is **5 survived / 12 CRASH**, or **7 survived / 12 CRASH** including those controls [audit B-03][audit B-04]. Full axis table with hashes: `RESEARCH_KNOWLEDGE.md` §F10a.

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
| `nilconst1_stale` | historical name; +1 nil constant, but the saved artifact is formula-correct [audit P5-003] | +1 | ❌ **crash** |
| `nilconst1_vars` | +1 nil constant in `policevariables.lua` | +1 | ❌ **crash** |
| `nilconst1_sdsload` | +1 nil constant in `SdsLoad.lua` | +1 | ❌ **crash** |
| `pad1` | +1 trailing byte in `PoliceMan.lua` | +1 | ❌ **crash** |
| `nilconst2` | +2 bytes in `PoliceMan.lua` | +2 | ❌ **crash** |
| `nilconst4` | +4 bytes in `PoliceMan.lua`, **formula-consistent** `fieldA` | +4 | ❌ **crash** |
| `nilconst8` | +8 bytes in `PoliceMan.lua`, **formula-consistent** `fieldA` | +8 | ❌ **crash** |
| `tail1` / `tail4` / `tail8` | N bytes appended at the stream tail, **no** Script section touched | +N | ❌ **crash** |
| `ramoff1000` | sec8's stored `fieldA` 54118→55118, **length unchanged** | same | ❌ **crash** |

**Observed correlation across the 17 axis rows (not a mechanism):**

> Every tested uncompressed-stream LENGTH change crashed.
> The tested direct increase of a Script section's stored `fieldA` crashed.
> The tested length-preserving edits listed above survived.

All 12 axis crashes stopped before the Chapter-1 entry/gameplay step in their drive logs; all five axis survivors reached gameplay [audit B-02]. This differs from the historical original-M0 post-gameplay timing [audit B-02]. Equal exit codes alone do not establish the same fault [audit B-02].

**What this does NOT prove:** *why*. In particular:
- `nilconst4` / `nilconst8` have a **correct, formula-consistent** `fieldA` and still crash → stale `fieldA` alone does not explain those crashes.
- `ramoff_other` makes sec8's `fieldA` stale *by the formula* (54118 vs 54117) and **survives** → matching the offline formula is not a sufficient runtime predictor [audit B-13]. Whether the engine recomputes or consumes that field on this path remains unknown [audit 4.1.5].
- `pm_broken` survives only this same-length invalid-`ncode` corruption [audit B-12]. It does not exonerate valid chunk content or structural changes, and rejection by the runtime Lua parser was not directly observed [audit B-12].
- Whether a **valid** length-preserving structural change crashes is **still untested** (H8). Everything about the mechanism is a **hypothesis**, marked as such in `RESEARCH_KNOWLEDGE.md` (H8–H11).

### Crash forensics (offline, from the exe — no game runs)

The mapped `int3` site is an engine breakpoint/assert-like path; its runtime relation to every axis crash is UNVERIFIED [audit B-02]:

- Crashing function: VA `0x140db6160`, bounds `0x140db6160..0x140db61a2` (from PE `.pdata`); the `int3` sits at RVA `0xdb6178`.
- It reads a byte at `[this+0x68]` and compares it, through callee `0x140dad310`, against a runtime global at `0x14313a4c0` (BSS, filled at runtime). On mismatch → `int3`.
- The callee compares against `/config/human2config.xml`, `/config/human2controlstyles.xml`, `/config/human2scriptdamages.xml`, `/config/human2animstyles.xml` — i.e. the check lives in the **Human2 config subsystem**.
- The method's vtable entry is at RVA `0x3272c40`, slot **8**. ⚠️ This exe's dispatch table stores **32-bit RVAs**, not 64-bit VAs — searching for the 8-byte VA finds nothing.
- `"Human2Config"` is loaded on the **success** path, not the failure path — it is a resource/config name, **not** an error message. (An earlier reading of this was wrong.)
- The performed `call rel32` scan found **zero direct call sites**; a vtable route is a candidate, not a runtime-traced dispatch [audit 4.7.4].

**Still unexplained:** whether patching `ingame.sds` reaches this Human2-config check on every failing variant, and why the historical older-marker run produced its OS event after gameplay [audit B-02]. The later axis crashes are pre-gameplay and cannot borrow that timing or fault site without new evidence [audit B-02].

> **Update 2026-12-03/04:** the four Human2 configs the assert probes are **resources #13–#16 of
> `ingame.sds` itself** — the same archive we patch, *after* the patched resource #8.
> One hypothesis is that archive loading aborted before the configs were registered; the runtime
> sequence is not established [audit B-13]. Tested GUID digest constructions did not match, which does not
> prove that preserving the identifier is sufficient after mutation [audit B-27]. The RAM tag strings do have
> code references; runtime use of their parsed values remains unknown [audit 4.7.6]. Details and corrected
> scopes: `RESEARCH_KNOWLEDGE.md` F14.

> **Update 2026-12-04 — the `fieldA` formula is now known:**
> ```
> b      = (sum of XML <SlotRamRequired> of all resources BEFORE this one) mod 4
> off    = b
> for each chunk: off = align4(off) + chunkSize      # align4(x) = (x+3)//4*4
> fieldA = off - b
> ```
> The formula above is confirmed offline; the claim that the engine lays all resources into ONE
> runtime RAM arena in XML-index order is a **hypothesis**, not an observed allocation mechanism
> [audit B-13][audit 4.1.5]. The stored value lives in two places — the u32 at Script-section
> payload+10 and the XML `<SlotRamRequired>` — and header `0x1c` is the sum of the XML values
> [audit 4.1.1].
> **Consequence:** the patcher's rule `fieldA += delta` is **wrong** and must become a
> **forward recompute of the whole chain** in section order. It is still wrong in
> `tools/mafia2de/python/patch_script.py` — see "Known bugs" below.

### The GUI-archive "second crash family" — RESOLVED: a harness artefact

The offline structural premise is confirmed: every archive recorded as crashing has a **broken
section table**, and every archive recorded as surviving is intact [audit 4.4.2]. The runtime
outcomes are historical because no GUI run logs survive; within that evidence limit, the
`gui/pad*` series measured our broken archives rather than establishing a second engine crash
family [audit 4.4.2]. See `RESEARCH_KNOWLEDGE.md` F11.

### The checked crash-output probes were negative

- stdout is empty, stderr holds only 2K Coretech TLS debug.
- No Windows event-log entry for the 03.12+ runs.
- **The configured WER LocalDumps directory contains no dump** [audit 4.5.5].
- The surviving `DEBUG_ONLY_THIS_PROCESS` summary records no `EXCEPTION_DEBUG_EVENT`, and the
  configured dumps directory is empty [audit 4.5.5]. The claim that the engine's VEH swallowed
  the breakpoint is **UNVERIFIED**; the mechanism and the missing loader breakpoint remain
  unexplained [audit 4.5.5].

### The marker reports are not the game's

The `m0_*.txt` files that `drive2.py` polls come from the **offline `luamem32.exe` harness**, not
from the game. The game writes **no** log file at all.

---

## Reading Order

1. **PROJECT_STATE.md** — architecture, directory structure, key files, Git state, test-install state, constraints
2. **RESEARCH_KNOWLEDGE.md** — all confirmed facts (F1–F20), hypotheses (H1–H11), unknowns (U1–U13), experiment results, addresses
3. **DECISIONS_AND_FAILED_APPROACHES.md** — why choices were made, what failed, why
4. **NEXT_STEPS.md** — concrete plan with dependencies and readiness criteria
5. **NEW_SESSION_PROMPT.md** — ready-to-paste prompt for the next session

---

## Key Locations

| Path | Purpose |
|------|---------|
| `tools/mafia2de/python/` | SDS reader/writer/patcher, tests, Lua API extractors |
| `tools/mafia2de/ghidra_scripts/` | 10 Java scripts; presence checked, not an assertion that Ghidra ran them [audit B-20] |
| `tools/mafia2de/mafia2de_script_hook/` | Native `dxgi.dll` Lua hook source/README; not built or run in the audit [audit B-19] |
| `tools/mafia2de/mafia2de_toolkit/` and `mafia2de_toolkit_SOURCE_CODE/` | Toolkit, source and MCP integration; inventory presence only [audit B-19] |
| `local/mafia2de/probe_dll_wip/src` | Work-in-progress probe DLL source [audit B-19] |
| `ИНСТРУМЕНТЫ/ghidra_12.1.4_PUBLIC` | In-repo Ghidra installation [audit B-19] |
| `local/mafia2de/m0/` | M0 experiment: patched archives, markers, UI driver, verification scripts |
| `local/mafia2de/m0/out/` | All generated archives of the M0 bisection + the `probe_*.py` crash-analysis scripts |
| `local/mafia2de/m0/out/axis/` | The 17 axis variants + `_axis_table.py` (the results table generator) |
| `local/mafia2de/phase4/` | String probes, API JSON caches (`lua_api_*.json`, `lua_reg_tables.json`) |
| `games/mafia-ii-definitive-edition/NOTES.md` | Phase 4 technical plan (facts/hypotheses/risks/milestones) |
| `PHASE4_STATUS.md` | Working scratch file (untracked) |
| `D:\Mafia2DE_test\` | Isolated test install (original at `D:\SteamLibrary\steamapps\common\Mafia II Definitive Edition`) |

---

## Known Bugs and Tooling Hazards (audit reviewed 2026-12-05, unfixed)

| File | Bug / hazard |
|------|--------------|
| `tools/mafia2de/python/patch_script.py` | Uses the **disproven** rule `fieldA += delta`; its docstring still states it [audit B-21]. Must become a **forward recompute of the whole chain** in section order. It **overwrites the input archive by default** when `--out` is absent [audit P6-009]. |
| `tools/mafia2de/python/test_sds_writer.py` | Passes, but only because it asserts the **same wrong rule** (`fieldA grew by the chunk size`) [audit B-21]. It does **not** catch the bug. Needs the formula plus a real-archive unit test. Its writes go to a `TemporaryDirectory`, so it is an offline/non-game check, not a read-only audit step [audit B-28]. |
| `local/mafia2de/m0/out/diff_sections.py` | `IndexError` at `r = ref[si][1]` — `ref` is the list of Script sections in ordinal order while `si` is the archive-wide index; must iterate positionally. |
| `local/mafia2de/m0/out/audit_axis.py` | Line 99 reads the header sums from the *uncompressed stream* instead of the file bytes, so every printed `hdr1c` is meaningless [audit P6-S11]. |
| `local/mafia2de/m0/install_patch.py` | Even `--dry-run` creates `backup/` and copies the target into a missing backup; it is not filesystem-read-only [audit P6-010][audit P6-S10]. |
| `local/mafia2de/m0/screenshot.ps1` | Captures the **entire desktop**, not only the game window; outputs must stay private [audit P6-S01]. |
| Game-launch helpers (`drive2.py`, `trace_crash.py`, `exp_marker.py`, `run_launch.py`) | No Documents/save isolation is enforced, and `trace_crash.py` has no process-termination cleanup on timeout [audit P6-S03][audit P6-S12][audit P6-S13]. |

---

## Constraints (Non-Negotiable)

- **Never touch original install or saves** — only `D:\Mafia2DE_test`
- **No game files/assets in PRs** — decompiled code OK, but respect licences
- **Test with bots, not human** — automated QA only
- **Facts/hypotheses/unknowns kept separate** (AGENTS.md rule 4)
- **No full implementation before technical plan approval**
- **Verify, then claim** — every "works" needs a test run; write `unknown` instead of guessing
- **Secret hygiene** — `local/mafia2de/m0/out/run_stderr.txt`, `local/mafia2de/m0/m0_final/stderr.txt` and `local/mafia2de/m0/nilconst1_stdio/game_stderr.txt` / `nilconst1_dump/game_stderr.txt` contain a live 2K Coretech bearer token in curl/TLS debug output. Never copy those logs, or the token, into the handoff docs or any PR.

---

## Audit corrections (2026-12-05)

| finding id | file | one-line change |
|---|---|---|
| A-09 | `PROJECT_STATE.md`, `NEW_SESSION_PROMPT.md` | Added the Steam build, full main-exe SHA-256, exe version and OS identity. |
| A-10 | `PROJECT_STATE.md`, `DECISIONS_AND_FAILED_APPROACHES.md` | Scoped “Illusion Engine” to a documentation identification not independently established by the audit. |
| B-02 | all six handoff documents | Separated pre-gameplay axis crashes from the historical post-gameplay original-M0 timing; equal exit codes no longer imply one fault. |
| B-03 | `README.md`, `PROJECT_STATE.md`, `RESEARCH_KNOWLEDGE.md`, `NEW_SESSION_PROMPT.md` | Corrected the axis split to 5 survived / 12 CRASH. |
| B-04 | `README.md`, `NEW_SESSION_PROMPT.md` | Distinguished 17 axis variants from the two earlier controls in the 19-row summaries. |
| B-05 | `RESEARCH_KNOWLEDGE.md` | Removed unchanged-length `ramoff1000` from the length-change examples. |
| B-06 | `README.md`, `RESEARCH_KNOWLEDGE.md`, `NEW_SESSION_PROMPT.md` | Replaced “marker never ran” with “marker execution was never observed”. |
| B-07 | `DECISIONS_AND_FAILED_APPROACHES.md`, `NEW_SESSION_PROMPT.md` | Removed the false claim that the original crash preceded every possible marker-execution window. |
| B-08 | `RESEARCH_KNOWLEDGE.md` | Corrected the `onTick` string-search result and scoped the generic-hook conclusion. |
| B-09 | `RESEARCH_KNOWLEDGE.md` | Added the section header and exact payload-relative offsets for version and `fieldA`. |
| B-10 | `RESEARCH_KNOWLEDGE.md` | Corrected the offline environment-mode count from 8 to 10. |
| B-11 | `RESEARCH_KNOWLEDGE.md` | Corrected the no-op spliced chunk size to 4 485 bytes. |
| B-12 | `README.md`, `RESEARCH_KNOWLEDGE.md`, `NEW_SESSION_PROMPT.md` | Scoped `pm_broken` to one invalid same-length corruption, not general content exoneration. |
| B-13 / 4.1.5 | all six handoff documents | Kept the offline formula confirmed but labelled the runtime RAM-arena/consumer interpretation hypothetical. |
| B-14 | `PROJECT_STATE.md`, `NEXT_STEPS.md`, `NEW_SESSION_PROMPT.md` | Replaced universal size-manifest nonexistence with the bounded list of searched locations. |
| B-15 | `NEXT_STEPS.md`, `NEW_SESSION_PROMPT.md` | Reversed the erroneous shrink-survives/shrink-crashes inferences. |
| B-16 | `NEXT_STEPS.md`, `NEW_SESSION_PROMPT.md` | Marked Variant C as not decisive for H8 as written; no replacement experiment was designed. |
| B-17 | `README.md`, `PROJECT_STATE.md`, `NEW_SESSION_PROMPT.md` | Updated the revision anchor from `fee8b6c` to `c2e9d0d`. |
| B-18 | `PROJECT_STATE.md`, `NEW_SESSION_PROMPT.md` | Replaced stale Git snapshots with the audit-time branch/status and documented Phase 7 edits separately. |
| B-19 | `README.md`, `PROJECT_STATE.md`, `NEW_SESSION_PROMPT.md` | Added the native hook, toolkit/source/MCP, probe WIP, in-repo Ghidra and settings inventory. |
| B-20 | `README.md`, `PROJECT_STATE.md`, `NEW_SESSION_PROMPT.md` | Corrected the Ghidra script inventory from 4 to 10. |
| B-21 / 4.1.3 | `README.md` | Marked Phase 3 in progress because the patcher and its test still use the disproven `fieldA` delta rule. |
| B-23 | none (outside permitted files) | Left `playbook/sds-archive-format.md` unchanged and reported its stale “never tested” statement for follow-up. |
| B-24 | all six handoff documents | Labelled early run/screenshot acceptance claims as historical records whose visual evidence was deleted. |
| B-27 / 4.3.3 | `README.md`, `PROJECT_STATE.md`, `RESEARCH_KNOWLEDGE.md`, `DECISIONS_AND_FAILED_APPROACHES.md`, `NEW_SESSION_PROMPT.md` | Limited GUID conclusions to tested digest constructions/comparison sets and marked runtime sufficiency unverified. |
| B-28 | `README.md`, `NEW_SESSION_PROMPT.md` | Relabelled the startup checks as offline/non-game and disclosed temporary SDS writes. |
| B-29 | `RESEARCH_KNOWLEDGE.md`, `DECISIONS_AND_FAILED_APPROACHES.md` | Removed stray `G1` taxonomy usage and updated the F/H/U/D ranges. |
| B-30 / 4.5.5 | all six handoff documents | Scoped debugger/WER/manifest closure to checked artifacts and labelled VEH causality unverified. |
| 4.1.1 | `RESEARCH_KNOWLEDGE.md` | Recorded fresh 561/564 workspace agreement and isolated all three mismatches to installed `pad1`, not pristine data. |
| 4.4.2 | `README.md`, `PROJECT_STATE.md`, `RESEARCH_KNOWLEDGE.md`, `DECISIONS_AND_FAILED_APPROACHES.md`, `NEW_SESSION_PROMPT.md` | Kept the offline GUI structural correlation but marked its runtime outcomes historical. |
| 4.7.2 | `RESEARCH_KNOWLEDGE.md` | Corrected per-locale `sds_list.txt` line counts and the `sds_en` file absence. |
| 4.7.6 | `README.md`, `PROJECT_STATE.md`, `RESEARCH_KNOWLEDGE.md`, `DECISIONS_AND_FAILED_APPROACHES.md` | Replaced “zero references/inert RAM tags” with the verified LEA references and helper calls; runtime use remains unknown. |
| P5-003 | `README.md`, `DECISIONS_AND_FAILED_APPROACHES.md`, `NEW_SESSION_PROMPT.md` | Corrected `nilconst1_stale`: its saved artifact is formula-consistent. |
| P5-001 / P5-007 | none (`AUDIT_PROMPT.md` is read-only) | Reported the prompt’s wrong NOT-RUN rows and unverified variant-name mapping without editing it. |
| P6-009 / P6-010 / P6-S01 / P6-S03 / P6-S10 / P6-S12 / P6-S13 | `README.md`, `PROJECT_STATE.md`, `NEXT_STEPS.md`, `NEW_SESSION_PROMPT.md` | Added in-place/dry-run write, desktop-capture, save-isolation and debugger-cleanup warnings; no tool code changed. |
