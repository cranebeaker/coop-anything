# Mafia II: Definitive Edition — Handoff Documentation

**Project:** Mafia II: Definitive Edition co-op mod (Steam AppID 1030830)  
**Branch:** `game/mafia-ii-definitive-edition`  
**Last commit:** `fee8b6c` — "Mafia II: Definitive Edition: SDS v19 format, reader, writer and script patcher"  
**Date:** 2026-12-04  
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
| 3. Understand | ✅ Done — SDS v19 fully derived, Lua API mapped, script patcher working |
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

**What this proves:**
- Our SDS writer round-trips correctly — a rebuilt-but-unmodified archive runs fine (row 2).
- The patched archive **is accepted**: the game loads it, reaches Chapter 1 gameplay, and takes the gameplay screenshot. The crash happens **afterwards**, inside the 20-second idle wait that follows the gameplay screenshot — i.e. within ~20 s of reaching gameplay, not at load time.
- **The marker never ran.** No marker report file was ever produced. M0 ("marker executes in gameplay") is **NOT** achieved.
- The crash is the engine's own `int3` (`STATUS_BREAKPOINT`), not an access violation — see "Crash forensics" below.

### The 17-variant axis table (2026-12-04) — the sharpest picture so far

Each variant changes exactly one measurable dimension. All 17 were run in `D:\Mafia2DE_test` with `drive2.py`. Full table with hashes in `RESEARCH_KNOWLEDGE.md` §F10a.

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
| `nilconst1_stale` | +1 nil constant, `fieldA` left stale | +1 | ❌ **crash** |
| `nilconst1_vars` | +1 nil constant in `policevariables.lua` | +1 | ❌ **crash** |
| `nilconst1_sdsload` | +1 nil constant in `SdsLoad.lua` | +1 | ❌ **crash** |
| `pad1` | +1 trailing byte in `PoliceMan.lua` | +1 | ❌ **crash** |
| `nilconst2` | +2 bytes in `PoliceMan.lua` | +2 | ❌ **crash** |
| `nilconst4` | +4 bytes in `PoliceMan.lua`, **formula-consistent** `fieldA` | +4 | ❌ **crash** |
| `nilconst8` | +8 bytes in `PoliceMan.lua`, **formula-consistent** `fieldA` | +8 | ❌ **crash** |
| `tail1` / `tail4` / `tail8` | N bytes appended at the stream tail, **no** Script section touched | +N | ❌ **crash** |
| `ramoff1000` | sec8's stored `fieldA` 54118→55118, **length unchanged** | same | ❌ **crash** |

**The rule that fits all 17 rows:**

> **The uncompressed stream LENGTH changing ⇒ crash.**
> **A Script section's stored `fieldA` changing ⇒ crash.**
> **A length-preserving content-only edit ⇒ survives.**

**What this does NOT prove:** *why*. In particular:
- `nilconst4` / `nilconst8` have a **correct, formula-consistent** `fieldA` and still crash → a stale `fieldA` is **not** the cause.
- `ramoff_other` makes sec8's `fieldA` stale *by the formula* (54118 vs 54117) and **survives** → the engine does **not** recompute `fieldA` from the XML slots of the preceding resources the way our formula does.
- `pm_broken` survives → a chunk the game's Lua *rejects* is harmless. The chunk's content is not the trigger.
- Whether a **valid** length-preserving structural change crashes is **still untested** (H8). Everything about the mechanism is a **hypothesis**, marked as such in `RESEARCH_KNOWLEDGE.md` (H8–H11).

### Crash forensics (offline, from the exe — no game runs)

The fault is an engine assertion, not a data-length check:

- Crashing function: VA `0x140db6160`, bounds `0x140db6160..0x140db61a2` (from PE `.pdata`); the `int3` sits at RVA `0xdb6178`.
- It reads a byte at `[this+0x68]` and compares it, through callee `0x140dad310`, against a runtime global at `0x14313a4c0` (BSS, filled at runtime). On mismatch → `int3`.
- The callee compares against `/config/human2config.xml`, `/config/human2controlstyles.xml`, `/config/human2scriptdamages.xml`, `/config/human2animstyles.xml` — i.e. the check lives in the **Human2 config subsystem**.
- The method's vtable entry is at RVA `0x3272c40`, slot **8**. ⚠️ This exe's dispatch table stores **32-bit RVAs**, not 64-bit VAs — searching for the 8-byte VA finds nothing.
- `"Human2Config"` is loaded on the **success** path, not the failure path — it is a resource/config name, **not** an error message. (An earlier reading of this was wrong.)
- The function has **zero direct call sites** (`call rel32` scan) — it is reached only through the vtable.

**Still unexplained:** why patching `ingame.sds` leads the engine into a Human2-config type check at all, and why it only fires ~20 s into gameplay.

> **Update 2026-12-03/04:** the four Human2 configs the assert probes are **resources #13–#16 of
> `ingame.sds` itself** — the same archive we patch, *after* the patched resource #8. So the
> assert most likely means "the archive load was aborted before the configs got registered".
> Also: the **GUID is exonerated** (180 (guid,hash) pairs, 0 matches — it is not a content
> digest), the RAM tag strings are referenced nowhere in the exe, and the **16-byte identifier
> does not need to change** when a chunk is patched. Details in `RESEARCH_KNOWLEDGE.md` F14.

> **Update 2026-12-04 — the `fieldA` formula is now known:**
> ```
> b      = (sum of XML <SlotRamRequired> of all resources BEFORE this one) mod 4
> off    = b
> for each chunk: off = align4(off) + chunkSize      # align4(x) = (x+3)//4*4
> fieldA = off - b
> ```
> `fieldA` is a **RAM budget**: the engine lays all resources of an archive into ONE RAM arena
> in XML-index order, so a Script resource's block starts at offset `ram_before` and its first
> chunk's 4-byte alignment is governed by `ram_before mod 4`, not zero. The value lives in two
> places — the u32 at Script-section payload+10 and the XML `<SlotRamRequired>` — and header
> `0x1c` is the sum of all of them.
> **Consequence:** the patcher's rule `fieldA += delta` is **wrong** and must become a
> **forward recompute of the whole chain** in section order. It is still wrong in
> `tools/mafia2de/python/patch_script.py` — see "Known bugs" below.

### The GUI-archive "second crash family" — RESOLVED: a harness artefact

There is **no** second crash family. Every archive recorded as crashing has a **broken section
table**; every surviving one is intact. The `gui/pad*` series was measuring our own broken
archives, not the engine. See `RESEARCH_KNOWLEDGE.md` F11.

### The engine's crash output is not reachable

- stdout is empty, stderr holds only 2K Coretech TLS debug.
- No Windows event-log entry for the 03.12+ runs.
- **WER LocalDumps produced no dump** — the engine handles the exception itself.
- Running under `DEBUG_ONLY_THIS_PROCESS` produced only CREATE_PROCESS / LOAD_DLL /
  CREATE_THREAD events and then EXIT_DEBUG_EVENT — **no EXCEPTION_DEBUG_EVENT at all**, not even
  the loader's initial breakpoint. The engine's own VEH swallows the breakpoint before any
  debugger sees it. Debugging this crash from inside is a dead end without patching the VEH.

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
| `local/mafia2de/m0/` | M0 experiment: patched archives, markers, UI driver, verification scripts |
| `local/mafia2de/m0/out/` | All generated archives of the M0 bisection + the `probe_*.py` crash-analysis scripts |
| `local/mafia2de/m0/out/axis/` | The 17 axis variants + `_axis_table.py` (the results table generator) |
| `local/mafia2de/phase4/` | String probes, API JSON caches (`lua_api_*.json`, `lua_reg_tables.json`) |
| `games/mafia-ii-definitive-edition/NOTES.md` | Phase 4 technical plan (facts/hypotheses/risks/milestones) |
| `PHASE4_STATUS.md` | Working scratch file (untracked) |
| `D:\Mafia2DE_test\` | Isolated test install (original at `D:\SteamLibrary\steamapps\common\Mafia II Definitive Edition`) |

---

## Known Bugs in the Tooling (all unfixed as of 2026-12-04)

| File | Bug |
|------|-----|
| `tools/mafia2de/python/patch_script.py` | Uses the **disproven** rule `fieldA += delta`; its docstring still states it. Must become a **forward recompute of the whole chain** in section order. |
| `tools/mafia2de/python/test_sds_writer.py` | Passes, but only because it asserts the **same wrong rule** (`fieldA grew by the chunk size`). It does **not** catch the bug. Needs the formula plus a real-archive unit test. |
| `local/mafia2de/m0/out/diff_sections.py` | `IndexError` at `r = ref[si][1]` — `ref` is the list of Script sections in ordinal order while `si` is the archive-wide index; must iterate positionally. |
| `local/mafia2de/m0/out/audit_axis.py` | Line 99 reads the header sums from the *uncompressed stream* instead of the file bytes, so every printed `hdr1c` is meaningless. |

---

## Constraints (Non-Negotiable)

- **Never touch original install or saves** — only `D:\Mafia2DE_test`
- **No game files/assets in PRs** — decompiled code OK, but respect licences
- **Test with bots, not human** — automated QA only
- **Facts/hypotheses/unknowns kept separate** (AGENTS.md rule 4)
- **No full implementation before technical plan approval**
- **Verify, then claim** — every "works" needs a test run; write `unknown` instead of guessing
- **Secret hygiene** — `local/mafia2de/m0/out/run_stderr.txt`, `local/mafia2de/m0/m0_final/stderr.txt` and `local/mafia2de/m0/nilconst1_stdio/game_stderr.txt` / `nilconst1_dump/game_stderr.txt` contain a live 2K Coretech bearer token in curl/TLS debug output. Never copy those logs, or the token, into the handoff docs or any PR.
