# NEXT_STEPS.md — Mafia II: Definitive Edition Co-op

**Last updated:** 2026-12-04  
**Current milestone:** M0 (**BLOCKED — the patched archive loads but the engine crashes ~20 s into gameplay**)

---

## Immediate Next Task: One decisive experiment + two tooling fixes

### Why this is the task

The 17-variant axis experiment (2026-12-04) removed almost all of the old ambiguity. The
correlation that fits **every** row is:

> **Uncompressed stream LENGTH changing ⇒ crash.**
> **A Script section's stored `fieldA` changing ⇒ crash.**
> **A length-preserving content-only edit ⇒ survives.**

Full table with hashes: `RESEARCH_KNOWLEDGE.md` §F10a. The old plan in this file ("rebuild
the one-axis set A–F") is **superseded** — those rungs now exist as `nilconst*`, `pad1`,
`tail1/4/8`, `ramoff*`, `hdrslotram1000`, `vramoff1`, `xmltext`, `pm_broken`, `samesize`,
`rebuild`. Do not rebuild them.

What is **still** missing is exactly one rung:

| # | variant | what changes | what it decides |
|---|---------|--------------|-----------------|
| **C** | **`ingame.lensame_valid.sds`** | a **valid** Lua chunk whose **content** changes (e.g. rename `onTick`→`onTicK` *and* compensate the length elsewhere **inside the same Script section**, so the total stream length stays **3 138 844** and the section's `fieldA` stays **54118** by the formula) | **kills or confirms H8**: is a *valid* length-preserving structural change also fatal? `pm_broken` only showed that an **invalid** chunk is harmless — that is not the same test. |
| **G** | **`ingame.shrink1.sds`** | the stream **shrinks** by 1 byte (a chunk loses a byte) | is the trigger "the length must not change" or "the length must not **grow**"? A shrink that survives ⇒ the engine wants an **exact** length; a shrink that crashes ⇒ the engine only rejects **growth**. |

**Order of value:** fix the patcher first (see below — C cannot be built correctly without
it), then **C**, then **G**.

**Do not run any other variant.** Every other axis has already been measured.

### ⚠️ The patcher must be fixed FIRST — it is still wrong

`tools/mafia2de/python/patch_script.py` still uses `fieldA += delta`. That rule is
**disproven**. The correct rule is a **forward recompute of the whole chain** in section
order:

```
b      = (sum of XML <SlotRamRequired> of all resources BEFORE this one) mod 4
off    = b
for each chunk: off = align4(off) + chunkSize      # align4(x) = (x+3)//4*4
fieldA = off - b
```

Why the old rule fails (both reasons matter):

1. **Alignment absorbs small growths.** A +1 byte chunk growth leaves the *correct* `fieldA`
   at **54118**, not 54119 — the 4-byte padding at a chunk boundary shrinks by one. So
   `fieldA += delta` produces a **stale** value even for a +1 growth.
2. **Growth shifts the later sections.** A chunk growth changes `ram_before` — and therefore
   `b` and the paddings — of every **later** Script section in the same archive, so their
   declared values go stale too. `fieldA += delta` cannot fix that.

The same value lives in two places and both must be written:
- the u32 at Script-section **payload+10** (the "stored `fieldA`"),
- the matching XML `<SlotRamRequired>`,
and the header sum at **0x1c** must be recomputed afterwards.

**`tools/mafia2de/python/test_sds_writer.py` currently passes only because it asserts the
same wrong rule** (`fieldA grew by the chunk size`). It must be rewritten to assert the
formula, plus a unit test over a **real** archive.

Reference implementation of the formula (already written, use it):
`local/mafia2de/m0/out/verify_fieldA_own.py` and
`local/mafia2de/m0/out/NOTES_fieldA_formula_O14.md`.

### The run

```bash
cd /c/coop-anything-main/coop-anything/local/mafia2de/m0/out

# 1. build the variant(s) offline (no game run)
python -I build_axis_variants4.py        # to be written: lensame_valid, shrink1

# 2. verify offline before touching the test copy
python -I verify_fieldA_own.py axis/ingame.lensame_valid.sds
python -I diff_sections.py axis/ingame.lensame_valid.sds   # NOTE: has an IndexError bug, fix first

# 3. install into the TEST COPY ONLY (never the Steam install)
#    PowerShell Copy-Item, then verify the hash before and after
#    D:\Mafia2DE_test\pc\sds\tables\ingame.sds  <-  axis/ingame.lensame_valid.sds

# 4. drive to gameplay
cd /c/coop-anything-main/coop-anything/local/mafia2de/m0
python -I drive2.py --steps ui_steps.json --label axis_lensame --clean-reports --seconds 60

# 5. read the verdict off the process exit code
#    2147483651 = 0x80000003 STATUS_BREAKPOINT  -> crashed
#    (no "the game exited with" line)             -> survived
```

**Also record:** whether `axis_lensame/gameplay.png` exists (the crash happens *after*
gameplay is reached, so its absence means something different — a load-time failure — than a
non-zero exit code).

**Ask the owner before every new in-game run** — each run replaces the archive in the test copy.

### How to read the result

| Outcome | Conclusion | Next move |
|---------|------------|-----------|
| **C survives** | Length-preserving **valid** changes are safe. The trigger is the **length** and/or the `fieldA` value. | Run **G** (shrink): tells us "exact length" vs "no growth". Then rebuild the M0 marker with the **correct** `fieldA` chain and see whether it still crashes — the marker grows the archive, so it will crash under either reading; if the marker must grow, the length hypothesis says M0 is impossible as designed and the marker strategy must change (e.g. reuse existing bytes). |
| **C crashes** | A **valid** length-preserving structural change is also fatal → the trigger is **not** length. H8 is alive and the mechanism is inside the chunk/Script-section content after all. | Bisect *within* C: (a) change only a string constant, keeping the proto tree identical; (b) change only `maxstacksize`, keeping the instruction stream identical; (c) change only the instruction stream. One change per run. |
| **G survives** | The engine wants an **exact** stream length. | Rebuild the M0 marker so the archive length stays at 3 138 844 (patch in place, reusing bytes) — this is the most promising path to M0. |
| **G crashes** | Any length change is fatal, growth or shrink. | Same as "C survives" row, but the marker **must** be length-neutral. |

### Rules for this phase

- **One axis per run.** Every variant must differ from its control in exactly one measurable dimension. The current bisection is confounded because of exactly this mistake.
- **Record the exit code every time** — `0x80000003` vs `0xC0000005` vs "survived" are three different outcomes.
- **Keep the control alive.** Keep `out/ingame.samesize.sds` (`323cea21e4d72c57`) as the known-good baseline; re-run it if the environment changes, so a "survived" verdict means something.
- **No new observation channels** until the crash is fixed. Adding another report channel to the marker is pointless while the process dies first.
- **Label every conclusion as fact or hypothesis.** The trigger *rule* is a correlation over 17 runs; the *mechanism* is unknown (H8–H11 in `RESEARCH_KNOWLEDGE.md`).

---

## Second Track: The GUI-Archive Crash Family — CANCELLED (harness artefact)

Every archive recorded as crashing in the GUI family has a **broken section table**; every
surviving one is intact. The `gui/pad*` series was measuring our own broken archives, not
the engine. **There is no second crash family.** The separate GUI bisection is cancelled and
must not be resumed without new evidence that the archives are structurally valid.

---

## Third Track: Offline Forensics (no game runs, no risk)

These are read-only and can be done while the owner decides about game runs:

1. **Find the setter of the global `0x14313a4c0`.** There are 8 rip-relative references to it in the exe (`0x14006a3a4`, `0x140d889bb`, `0x140d89361`, `0x140d893bf`, `0x140d90285`, `0x140da3d90`, `0x140db6168`, `0x14181feb0`). One of them writes the "current Human2 config kind". Finding it tells us what the check is comparing and who should have set it.
2. **Disassemble the 8 sites** and classify read vs. write. The crash site itself (`0x140db6168`) is a read.
3. **Look at the class of the crash function** — its other vtable slots (slot 8 is the failing one; the table is at RVA `0x3272c40`) — to identify what object it belongs to and what `[this+0x68]` means.
4. **Ghidra headless** with the four prepared scripts (`tools/mafia2de/ghidra_scripts/`) — needs owner confirmation (long, resource-heavy). `FindDataXRefFuncs.java` and `FindFuncXRefFuncs.java` are the relevant ones for this question.
5. **Dump `steam_api64.dll` exports** with `pefile` — answers H5/H6 and is quick.

**Do not spend more effort on:** hunting for a size manifest (none exists — searched in the
exe, `sdsconfig.bin`, `DataCL.txt`, `sds_list.txt`, `dabing_resources.xml`, the name-table
MemFiles and `vfs.bin`), attaching a debugger (the engine's VEH swallows the breakpoint
before any debugger sees it — no `EXCEPTION_DEBUG_EVENT` at all), or re-deriving the `fieldA`
formula (it is confirmed).

---

## Housekeeping

- **The test install currently holds `ingame.pad1.sds`** (`e1fab153d844fd02…`, 843 076 B) — a
  **crashing** variant. Any run started without reinstalling a variant will crash for that
  reason alone. Reinstall a known-good archive (`ingame.samesize.sds`) if you need a baseline.
- **The original Steam install is untouched** (`f785015d6cd767db`, 842 537 B) — keep verifying it.
- **Remove the WER LocalDumps registry key** `HKCU:\Software\Microsoft\Windows\Windows Error Reporting\LocalDumps\Mafia II Definitive Edition.exe` when the crash investigation is over — it writes nothing (the engine handles the exception itself) and it is a leftover change to the owner's machine.
- **Screenshots:** the owner asked for all of them to be deleted; the five bisection run directories (`m0_v2/`, `m0_ctrl/`, `m0_rebuild/`, `m0_noop/`, `m0_samesize/`) were removed. The evidence for the run table now lives **only** in the session transcript — record findings in the docs as they are established.
- **Secrets:** `local/mafia2de/m0/out/run_stderr.txt`, `local/mafia2de/m0/m0_final/stderr.txt`, `local/mafia2de/m0/nilconst1_stdio/game_stderr.txt` and `local/mafia2de/m0/nilconst1_dump/game_stderr.txt` contain a live 2K Coretech bearer token. Never copy those logs into docs or PRs.

---

## M1: Native Probe DLL (Still blocked behind M0)

### Goal
Build minimal x64 DLL exporting `luaopen_mod`; test `package.loadlib` from patched script; confirm callback receives valid `lua_State*`; call back into Lua.

### Prerequisites
- VS Build Tools 2022 (Desktop C++ workload) — **owner must install**
- **M0 passes** (archive accepted *and* script executes without crashing)

> M0 is **not** passing today. Starting M1 now risks building on an unproven foundation: if our chunk edits destabilise the engine, a DLL probe loaded from such a chunk would be blamed for the wrong failure.

### Steps
1. **Create probe DLL project** (`local/mafia2de/m1/probe_dll/`).
   *Conceptual pseudocode — not compilable as-is; the real implementation needs the Lua 5.1 headers and the exact symbol set the game exposes:*
   ```cpp
   // coop_probe.cpp  — CONCEPTUAL PSEUDOCODE
   // Needs: lua.h / lauxlib.h from a Lua 5.1 source drop, x64, MSVC.
   extern "C" __declspec(dllexport) int luaopen_coop_probe(lua_State* L) {
       // 1. Remember L for later use
       // 2. Register a Lua function: lua_pushcfunction(L, ping); lua_setglobal(L, "coop_ping");
       // 3. Return 1 (the module table) — Lua expects the module table on the stack
   }
   ```
   *Open questions to settle while writing it: which Lua headers match the game's build (5.1.2, custom chunk header — the header format matters only if we compile Lua ourselves; for a plain DLL the headers just need the same ABI: `lua_State`, `lua_pushcfunction`, `lua_setglobal` signatures are stable across 5.1.x), and whether `luaopen_` must return 1 or 0 values.*
2. **Compile with MSVC 14.52.37025** (match game's toolchain if possible)
3. **Patch a mission script** (e.g., `PoliceMan.lua` `onCreate`) to call:
   ```lua
   -- CONCEPTUAL — exact path and symbol name to be filled in at implementation time
   local ok, mod = pcall(package.loadlib, "<full path to probe DLL>", "luaopen_coop_probe")
   if ok and mod then coop_ping() end
   ```
   *Caveat: `package.loadlib` availability in the game's script sandbox is **H1, unproven**. If it turns out to be blocked, the fallback is a proxy-DLL approach (`version.dll` / `dinput8.dll`) that hooks the Lua C API directly — see "Alternative considered" in DECISIONS doc.*
4. **Rebuild archive** with `patch_script.py` (**after the `fieldA` chain fix**)
5. **Launch test copy**, drive to gameplay (`drive2.py --steps ui_steps.json`)
6. **Verify:** `coop_ping` called → proves `lua_State*` valid, C→Lua callback works

### Record Exact Build Commands
Document in `NOTES.md` and `games/mafia-ii-definitive-edition/NOTES.md` for reproducibility.

---

## M2: Tick Callback Discovery (Parallel with M1)

### Goal
Determine if `game.delayed.CreateDelayedSynchroObject` (2494 calls) provides per-frame callback usable for network pump and actor 2 control.

### Steps
1. **Ghidra analysis** of `CreateDelayedSynchroObject` — find implementation, parameters, callback mechanism
2. **Bytecode trace** — extract all call sites from `lua_scripts_all/` (grep `CreateDelayedSynchroObject`)
3. **Analyse semantics** — does it fire every frame? Every N ms? On event?
4. **Test in-game** — patch a script to create one and log timestamp each fire

### Alternative Tick Sources (if delayed objects don't work)
- `callbacks` table (created by script manager)
- `EventType` events (327 enums)
- `base.ScriptMachine` per-frame update (2135 reads)
- Native hook on game loop (fallback)

**Strongest lead:** `PoliceMan.lua` defines `onTick` and is the **only** shipped script that does (1 occurrence across 912 chunks). The exe has the string `onTick` next to `/scripts/common/Police/PoliceMan.lua` and `onGameInit` at `0x1849960` — that is where the invocation mechanism should be.

---

## M3: Puppet 2nd Actor (After M1+M2)

### Goal
Spawn/control NPC as 2nd player: `SetControlStyle(FREE)` + scripted `MoveTo`/`LookAt` + network sync.

### Steps
1. Identify spawnable NPC in Chapter 1 (use `game.game.CreateScriptActorAction`?)
2. Script: `local npc = game.game.CreateScriptActorAction(...); npc.SetControlStyle("FREE")`
3. Network: host sends position/rotation each tick; client applies to puppet
4. Test with two instances (bot + host) — virtual XInput for bot

---

## M4: Steam Networking Transport (After M3)

### Goal
P2P transport via `ISteamNetworking` + lobby via `SteamMatchMaking009`.

### Steps
1. Verify `steam_api64.dll` exports `SteamAPI_SteamNetworking_v009`
2. Implement polling loop: `ReadP2PPacket` in tick callback
3. Lobby: create/join via `SteamMatchMaking009` (friends-only, AppID 1030830)
4. Protocol: actor 2 state (pos/rot/anim) + story commands (mission/checkpoint/objective/death)

---

## M5: Technical Plan & PR (After M0–M4 Evidence)

### Goal
Complete Phase 4 deliverable: technical plan with facts/hypotheses/risks separated, approved by owner.

### Deliverables
- Updated `games/mafia-ii-definitive-edition/NOTES.md` with all experimental results — **currently does NOT contain the M0 crash, the bisection or the fieldA formula**
- `games/mafia-ii-definitive-edition/README.md` from template
- Update `data/directory.yaml` with Mafia II DE entry
- Draft PR to `cranebeaker/coop-anything` (owner reviews, ticks checkbox)

---

## Dependencies & Blockers

```
M0 (archive + marker) ──┬──► M1 (DLL probe) ──┐
        ▲                │                    ├──► M3 (puppet actor)
        │                ├──► M2 (tick hook) ──┘
        │                │
        └──► M4 (Steam net) ◄─── (needs M1 for callback, M2 for tick)
                                    │
M5 (plan + PR) ◄────────────────────────────────────────┘
```

**Hard blockers:**
- **M0 must pass before M1** — R1 (archive rejection / engine instability) invalidates the script path
- **VS Build Tools required for M1** — owner action needed
- **Ghidra headless for M2** — overnight run, owner to execute

**Soft blockers:**
- Documents folder shared — multi-instance needs SHGetFolderPathA hook (later phase)

**Resolved — not a blocker:**
- ~~`gui.sds` / `gamedirector.sds` missing from test copy~~ — **false alarm**. Those archives were never in `pc/sds/tables/`; `gui.sds` is at `pc/sds/gui/` and the game-director scripts at `pc/sds/missionscript/`. Both present in the test copy, SHA-256 identical to the original. **No M0 impact.**
- ~~"The engine rejects our rebuilt archive"~~ — **disproven**. A rebuild-only archive runs fine and reaches gameplay.
- ~~"The GUI archive is a second crash family"~~ — **disproven**, harness artefact.

---

## What NOT to Do Before M0 Passes

- ❌ Start M1 (DLL) — waste if archive rejected
- ❌ Start M3/M4 — depend on script execution + tick
- ❌ Run Ghidra headless without owner confirmation — long, resource-heavy
- ❌ Modify original install or saves
- ❌ Commit game files to repo
- ❌ Present hypotheses as facts in documentation
- ❌ Add more marker report channels before the crash is fixed
- ❌ Change two things at once in a new archive variant
- ❌ Re-run the GUI family or hunt for a size manifest — both are closed
- ❌ Try to debug the crash with a debugger — the VEH swallows it

---

## Ready-to-Run Commands Reference

```bash
# Verify the patched archive (repeatable)
cd /c/coop-anything-main/coop-anything/local/mafia2de/m0
python -I verify_policeman.py

# Run test suite (repeatable) — NOTE: it asserts the OLD wrong fieldA rule and must be
# rewritten; a green run does NOT mean the patcher is correct
cd /c/coop-anything-main/coop-anything/tools/mafia2de/python
python -I test_sds_writer.py

# Re-derive the fieldA formula independently for any archive
cd /c/coop-anything-main/coop-anything/local/mafia2de/m0/out
python -I verify_fieldA_own.py axis/ingame.nilconst4.sds

# Regenerate the 17-variant results table (offline, reads the run logs)
python -I axis/_axis_table.py

# Drive to gameplay with whatever archive is installed
cd /c/coop-anything-main/coop-anything/local/mafia2de/m0
python -I drive2.py --steps ui_steps.json --label m0_final --clean-reports --seconds 60

# Liveness-only check (no menu navigation)
python -I launch_and_wait.py 180

# Check marker report after run (expect: NOTHING — the marker has never fired)
ls D:/Mafia2DE_test/m0_*.txt

# Check the installed test-copy archive
# expect e1fab153d844fd022c27cc57a9c1fb756571aa7f62ce057a2a94f160a8d135c7 (ingame.pad1.sds — CRASHING)
python -I -c "import hashlib;print(hashlib.sha256(open('D:/Mafia2DE_test/pc/sds/tables/ingame.sds','rb').read()).hexdigest())"

# Check the ORIGINAL install (must stay untouched)
# expect f785015d6cd767db41a462313e12573bd0a6d54287ba8fc39f7c5ec10144653e
python -I -c "import hashlib;print(hashlib.sha256(open('D:/SteamLibrary/steamapps/common/Mafia II Definitive Edition/pc/sds/tables/ingame.sds','rb').read()).hexdigest())"

# Crash forensics (offline, read-only)
python -I out/probe_assert4.py     # vtable slot, global refs, config paths
python -I out/probe_xml.py         # XML has no size/CRC fields
python -I out/probe_blocks.py      # block/section/type-table counts across all variants
```
