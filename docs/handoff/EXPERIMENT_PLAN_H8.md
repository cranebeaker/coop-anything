# H8 replacement experiment: same-length Script-chunk content

Date: 2026-12-05  
Status: **PLAN ONLY — no variants built, no game launched**

This document pre-registers the build, offline checks, predictions, run order and
interpretation rules. It replaces the rejected Variant C proposal, but it is **not** a
decisive test of every form of H8. Read the deviations in §2 before approving anything.

## 1. Starting point (checked, not inferred)

- **CONFIRMED:** `D:\Mafia2DE_test\pc\sds\tables\ingame.sds` was checked read-only at
  the start of this planning session. Size `842537`; SHA-256
  `f785015d6cd767db41a462313e12573bd0a6d54287ba8fc39f7c5ec10144653e`.
  This exactly matches the mandatory Step-0 identity, so the stop condition did not
  trigger.
- **CONFIRMED:** the pristine build input is
  `local/mafia2de/m0/backup/ingame.sds.orig`; the handoff records the same original hash
  (`docs/handoff/NEW_SESSION_PROMPT.md:365`).
- **CONFIRMED:** the installed-`pad1` statements in older handoff sections are stale
  relative to the fresh Step-0 check above. They are not current disk state.
- **CONFIRMED:** the original uncompressed stream length is `3138844`; the historical
  experiment table and its scope are in
  `docs/handoff/RESEARCH_KNOWLEDGE.md:253-305`.
- **CONFIRMED:** M0 has not passed; marker execution was never observed
  (`docs/handoff/RESEARCH_KNOWLEDGE.md:249`). This experiment does not claim otherwise.

## 2. Requested properties that cannot be supplied as written

These are deviations, not silent relaxations. If any is unacceptable, do **not** approve
the build.

### 2.1 This is not a literal proto-tree H8 test

H8 names a new nested prototype, extra instructions or an extra constant
(`docs/handoff/RESEARCH_KNOWLEDGE.md:521`). The variants below change neither the
prototype tree nor any count:

- `h8_const1` changes the bytes of an **existing** string constant.
- `h8_instr1` changes an operand of an **existing** instruction.

They fill part of the missing valid, length-preserving **content-edit** rung in U9
(`docs/handoff/RESEARCH_KNOWLEDGE.md:557`). Survival would not disprove the literal
proto-tree form of H8. A valid same-length re-dump with a changed proto tree remains a
separate, unimplemented experiment.

### 2.2 Raw SDS size and compressed lengths cannot be frozen by this builder

`write_archive()` recompresses every stream block with `zlib.compress(..., 9)` and then
recomputes the XML offset and header checksum
(`tools/mafia2de/python/sds_writer.py:444-527`). The writer explicitly guarantees semantic,
not raw-byte, reproduction (`tools/mafia2de/python/sds_writer.py:9-16`).

Therefore the following requested raw-file invariants are **impossible to promise with
the current tooling**:

1. total `.sds` file size unchanged;
2. every compressed stream/block length unchanged;
3. the complete raw header unchanged;
4. a raw `.sds` byte diff containing only the planned chunk bytes.

This is not theoretical: the original is `842537` bytes, while historical `pm_broken`
is `843042` and other same-stream-length rebuilds are commonly `843043`
(`docs/handoff/RESEARCH_KNOWLEDGE.md:277-296`). In particular, raw header field `0x18`
(XML offset) can move, and `0x44` (header checksum) must then move.

The feasible replacements are semantic gates: identical uncompressed stream length,
section/chunk sizes, XML, GUIDs and accounting fields; exact planned diffs in the
**uncompressed resource stream**. Raw sizes, compressed lengths and raw diffs will be
recorded, not presented as frozen.

Consequence: `ctl_noop` controls for the rebuild process, but a crash in an edited
variant still cannot distinguish Lua-content sensitivity from every possible
compressed-representation sensitivity. This is another reason not to call the batch
universally decisive.

### 2.3 No strictly never-executed constant exists in the selected chunk

A read-only recursive parse and control-flow scan of the original `PoliceMan.lua`
chunk found:

- every constant is referenced by at least one instruction;
- the only statically unreachable instructions are proto 4 pc 22 (`JMP`), proto 5 and
  proto 6 pc 19 (`RETURN`), and proto 8 pc 1 (`RETURN`);
- none of those unreachable instructions references a constant.

Thus the requested `h8_const1` — an existing constant in code that is **never executed**
— cannot be constructed strictly in this chunk without changing reachability or chunk
structure, which would add another axis.

The proposed bounded substitute is a constant inside global callback `onGameDone`:
its body does not execute while the chunk main body is loaded and called, but whether
`onGameDone` executes later in a run is **UNVERIFIED**. The exe contains the callback
name (`local/mafia2de/ghidra_out/Mafia_II_Definitive_Edition_strings.jsonl`, entry for
`onGameDone`, ref_func `1403a2230`), but that does not establish when it is invoked.

Accordingly, `h8_const1` below satisfies **“not executed during initial chunk load”**,
not the stronger **“never executed for the whole run”**. If the stronger condition is
mandatory, this variant is blocked and a different chunk must be searched.

`h8_instr1` has no such deviation: its selected instruction is statically unreachable.

### 2.4 `pm_broken` must not pass the Lua-load gate

`pm_broken` deliberately changes top-level `ncode` to `0x00100000`
(`local/mafia2de/m0/out/build_axis_variants.py:102-111`). It is intentionally invalid.
The common validity gate therefore has to be asymmetric:

- `ctl_noop`, `h8_const1`, `h8_instr1`: standalone Lua load **must succeed**;
- `pm_broken`: standalone Lua load **must fail** in the expected `ncode`/truncation way.

Requiring every variant to load successfully would contradict the purpose of the control.

### 2.5 “Clean start” and save isolation are not the same thing

The protocol below guarantees a fresh process, a known original archive before each
install, and a unique output directory. It does **not** reset or isolate the game's
profile/saves. The checked launch helpers have no game-save isolation
(`docs/handoff/NEW_SESSION_PROMPT.md:380`).

Because the owner forbids touching original saves, the runner must stop before launch
unless the test install's save/profile isolation is confirmed or the owner explicitly
approves a tested isolation mechanism. “approved: run” is not, by itself, evidence that
this isolation exists.

## 3. Single axis and variants

The intended semantic axis is only the content of one Script chunk. Everything derived
from the uncompressed stream remains the same length. All four archives must go through
`patch_script._apply()`, including `ctl_noop`
(`tools/mafia2de/python/patch_script.py:181-188`).

Target record, **CONFIRMED by read-only parsing of the pristine backup**:

- path: `/scripts/common/Police/PoliceMan.lua`;
- GUID hex: `8621496882d10b38badfb90d26172ac8`;
- chunk offset in uncompressed stream: `809935`;
- chunk size: `4394`;
- original chunk SHA-256:
  `5625d03c354bceb2b2089375acfbe90ec7103baae8e6f8e6b106a9118991fe8a`.

All offsets below are relative to the start of the uncompressed resource stream, not the
raw `.sds` file.

| Variant | Construction | Expected stream diff | Expected chunk SHA-256 |
|---|---|---|---|
| `ctl_noop` | Pass the original 4394-byte chunk through the same `_apply()` path | none | `5625d03c354bceb2b2089375acfbe90ec7103baae8e6f8e6b106a9118991fe8a` |
| `pm_broken` | Top-level `ncode`: `37` → `0x00100000` | offset `809963`: `25`→`00`; offset `809965`: `00`→`10` | `85ce5b151a26e952b21ea20668c35024f36fa24aa0eefec4072f2efa7cf0f305` |
| `h8_const1` | In proto 1 (`onGameDone`), constant `StopAllActions` → `StopAllActiont` | offset `810520`: `73`→`74` | `978df3cd85d323603854e8d82b3f302e127378751725bf408a4df9fb23080fde` |
| `h8_instr1` | In proto 8 (`onTick`), unreachable second `RETURN`, unused operand C `0`→`1`: instruction `0x0080001e`→`0x0080401e` | offset `813591`: `00`→`40` | `c69398216e7b3cecd153c328edeb780b2b0c9e8c843016b091f8936c9f4995ad` |

Chunk-relative details used to derive the stream offsets:

- `pm_broken`: top-level `ncode` at chunk offset `28`; original bytes `25 00 00 00`,
  replacement `00 00 10 00`.
- `h8_const1`: proto 1 string payload begins at chunk offset `572`; the changed final
  `s` is at chunk offset `585`. The terminating NUL and string length `15` are unchanged.
- `h8_instr1`: proto 8 code starts at chunk offset `3651`; its second instruction starts
  at `3655`, and the one changed byte is at `3656`. Original instruction bytes
  `1e 00 80 00`, replacement `1e 40 80 00`.

The `h8_instr1` edit changes only operand C, which `RETURN` does not use, and the
instruction is unreachable after the preceding `RETURN`. It is therefore the cleaner
no-behaviour-change content probe. It is a separate variant, not combined with
`h8_const1`.

## 4. Tooling assessment

### 4.1 What can be reused

- `patch_script._apply()` replaces the chunk, updates section sizes and rebuilds through
  the common writer (`tools/mafia2de/python/patch_script.py:75-135,181-188`).
- Its `fieldA += delta` rule at `patch_script.py:128-133` is the disproven rule for
  size-changing patches. In this batch every `delta` is exactly zero, so it is a numerical
  no-op. The same applies to XML adjustment at `patch_script.py:171-177`.
  This does **not** validate that rule for later marker builds.
- `break_code()` supplies the exact historical invalid-`ncode` construction
  (`local/mafia2de/m0/out/build_axis_variants.py:102-111`).
- `build_axis_variants3.py` demonstrates the common `_apply()` route but only builds
  growth variants (`tail4/8`, `nilconst2/4/8`); it does not implement this batch
  (`local/mafia2de/m0/out/build_axis_variants3.py:54-73,93-115`).
- `local/mafia2de/m0/out/axis/_axis_table.py:36-50` is the reference implementation of
  the requested forward `fieldA` formula. It has top-level table-generation side effects,
  so the new verifier must use it as a reference, not import it as a clean library.
- `local/mafia2de/m0/out/verify_fieldA_own.py` is an independent formula checker and can
  be run as a second check.
- The existing `luahost32.exe` calls the game DLL's `luaL_loadbuffer` and reports
  `load: ok` or `LOAD ERROR` (`local/mafia2de/m0/luahost.c:330-337`). No download or
  installation is needed. The Lua parser in
  `tools/mafia2de/python/lua51_disasm.py:134-202` is an additional structural check, not
  a substitute for the real Lua load.

### 4.2 What must not be reused unchanged

`local/mafia2de/m0/out/run_axis.py` is unsuitable for this protocol:

- fixed label `axis_<name>` and fixed log names (`run_axis.py:59-70`) can overwrite the
  preserved historical `axis/pm_broken.drive.log`;
- it has no replicate schedule or shuffle;
- it checks only `07_gameplay.png` (`run_axis.py:72-85`);
- it does not restore the original archive around each run or record all required hashes.

A new non-overwriting runner is required. The old runner and old logs must not be changed.

## 5. Build phase — only after `approved: build`

Create one new directory:

`local/mafia2de/m0/out/h8_same_len_20261205/`

It must not already exist. All builders, verifiers, chunks, manifests and reports for
this batch use new names beneath it. Use exclusive creation; never overwrite an existing
artifact.

1. Verify the pristine backup's size and SHA-256 before reading it as build input.
2. Parse the original archive and assert the exact PoliceMan record identity from §3.
3. Construct the four chunks in memory and assert their sizes, hashes and exact diffs
   against the original chunk before building any archive.
4. Build each archive independently from the same pristine input via
   `patch_script._apply()`. `ctl_noop` passes the original chunk, not a bypass around the
   builder. Historical `pm_broken` used the `stale` helper, but at zero delta its RAM/XML
   result is equivalent; the new run uses the common `_apply()` path for all four.
5. Write archives as:
   - `ingame.ctl_noop.sds`
   - `ingame.pm_broken.sds`
   - `ingame.h8_const1.sds`
   - `ingame.h8_instr1.sds`
6. Write `build_manifest.json` with full input/output hashes, sizes, chunk hashes and the
   expected stream-diff table. Record full hashes, not truncated display prefixes.
7. Run only the offline gates in §6. Stop afterwards and report. Do not copy any variant
   into `D:\Mafia2DE_test` during this phase.

If historical `local/mafia2de/m0/out/axis/ingame.pm_broken.sds` still exists, compare its
uncompressed stream with the new `pm_broken` stream. They must be identical. Raw-file
hash equality is informative, not required.

## 6. Offline acceptance gates

Any failure stops the experiment before installation or game launch.

### 6.1 Uncompressed-stream and semantic gates

For every variant:

1. Uncompressed stream length is exactly `3138844`.
2. `section_table()` returns exactly the original `(offset, typeIndex, size)` tuples;
   section count, offsets and sizes are unchanged
   (`tools/mafia2de/python/sds_writer.py:341-371`).
3. Every Script record has the original path, GUID, chunk offset and chunk size. All
   chunks except the planned PoliceMan content are byte-identical.
4. The uncompressed-stream diff is exactly the variant's row in §3 — no additional byte
   differences. `ctl_noop` must have zero differing bytes.
5. XML is byte-identical to the original. Every `SlotRamRequired`, other RAM/VRAM field,
   resource order and resource count is therefore unchanged.
6. Every stored Script `fieldA` is byte-identical to the original.
7. The forward formula holds for **every Script section in this archive**, independently
   checked against `_axis_table.py:36-50` and `verify_fieldA_own.py`:

   ```text
   b      = (sum of XML <SlotRamRequired> of all resources BEFORE this one) mod 4
   off    = b
   for each chunk in the Script section:
       off = align4(off) + chunkSize
   fieldA = off - b
   align4(x) = (x + 3) // 4 * 4
   ```

   This is only a file-arithmetic check. It does not claim a runtime arena mechanism.
8. Raw header bytes must match outside `[0x18:0x1c]` (XML offset) and `[0x44:0x48]`
   (checksum). Those two fields are recorded and must be internally correct, not required
   to equal the original. The type table must be byte-identical.
9. Block count and each block's uncompressed length must match the original. Compressed
   lengths, codecs, total raw archive size and raw-file diff counts are reported only;
   they are not acceptance gates for the reason in §2.2.

### 6.2 Lua and structural gates

1. Extract each built PoliceMan chunk into the new batch directory and verify its full
   SHA-256 against §3.
2. `ctl_noop`, `h8_const1`, `h8_instr1` must recursively parse to exactly 4394 consumed
   bytes and must produce `load: ok` from `luahost32.exe` with the test install's
   `Lua_ReleaseDLL.dll`. Record `lua_pcall` separately from load; the unmodified main body
   only creates globals, so a main-body runtime error is also a failure for these three.
3. `pm_broken` must fail standalone Lua loading with the expected load error. It must not
   be counted as a valid-chunk success.
4. Structural comparison must prove:
   - `h8_const1`: identical code arrays, prototype counts and constant counts; only the
     selected proto-1 constant value differs.
   - `h8_instr1`: identical constants and prototype tree; only proto 8 instruction 1
     differs, exactly `0x0080001e`→`0x0080401e`.
   - `pm_broken`: only the declared top-level `ncode` bytes differ before the parser
     rejects the chunk.
5. Save all stdout/stderr and parsed results in new files under the batch directory.
   Do not print or copy tokens from any historical stderr log.

## 7. Predictions fixed before any game run

These are predictions, not results.

| Variant | Offline prediction | Runtime prediction | Basis and limit |
|---|---|---|---|
| `ctl_noop` | Semantic identity; valid Lua load | 3/3 survive the complete driver sequence | Historical `rebuild` survived, but its visual evidence is deleted; fresh control is mandatory |
| `pm_broken` | Exactly two stream bytes differ; standalone load fails | 3/3 survive | Matches its preserved historical survival; runtime Lua rejection itself remains unobserved |
| `h8_const1` | Valid, one-byte constant-content change | 3/3 survive if uncompressed length/`fieldA` preservation is sufficient for this edit class | Same-length historical string edit survived; this exact callback/location is untested and “never executed” is not proven |
| `h8_instr1` | Valid, one-byte operand change in unreachable code | 3/3 survive under the same bounded hypothesis | No length, count, constant or reachable-behaviour change |

Hypothesis-specific expectations:

- If **growth alone** or **any exact-length deviation alone** is fatal, all four variants
  should survive.
- If a **changed stored `fieldA`** alone is fatal, all four should survive because stored
  values remain original.
- If a valid loaded chunk's content can trigger the fault while an invalid chunk is
  skipped, `pm_broken` may survive while one or both valid edited variants crash. That
  pattern would be consistent with skip-on-invalid, but would not observe or prove the
  skip.

## 8. Run phase — only after `approved: run`

### 8.1 Fixed shuffled schedule

Use exactly three runs per variant, twelve total. The order was generated with
`random.Random(20261205).shuffle()` over three copies of each variant and is frozen here;
do not reshuffle or add “replacement” runs to obtain a preferred result.

| Run | Variant | Run | Variant |
|---:|---|---:|---|
| 01 | `pm_broken` | 07 | `pm_broken` |
| 02 | `ctl_noop` | 08 | `h8_const1` |
| 03 | `h8_const1` | 09 | `h8_instr1` |
| 04 | `ctl_noop` | 10 | `h8_instr1` |
| 05 | `h8_instr1` | 11 | `h8_const1` |
| 06 | `pm_broken` | 12 | `ctl_noop` |

Write `run_schedule.json` with this exact order and the selected archive hashes before
run 01. Unique driver labels are `h8_20261205_01_pm_broken` through
`h8_20261205_12_ctl_noop`; the runner must refuse any pre-existing label or log path.

### 8.2 Per-run protocol

1. Confirm the game is not already running and that save/profile isolation satisfies
   §2.5. Otherwise stop without launching.
2. Require the installed target to have the original Step-0 hash. If it does not, stop;
   do not overwrite an unexpected file automatically.
3. Record target path, original size/hash, selected variant path, selected size/hash and
   run number in a new run log.
4. Install the selected variant only into
   `D:\Mafia2DE_test\pc\sds\tables\ingame.sds`.
5. Immediately hash the installed file and require exact equality with the selected
   variant. Log the full hash before launch.
6. Launch the existing driver with `ui_steps.json`, a unique label and `--seconds 30`.
   Do **not** use `--clean-reports`: `drive2.py` implements it by deleting `m0_*.txt`
   (`local/mafia2de/m0/drive2.py:191-202`), and this experiment preserves artifacts.
7. Capture driver stdout/stderr into new per-run files. Record process exit code, whether
   the driver printed `closing the game`, the last completed UI step, and the existence of
   `gameplay.png` and `07_gameplay.png` separately. The two screenshots are distinct steps
   (`local/mafia2de/m0/ui_steps.json:8-9`).
8. Hash the installed file again after the run. Require it still to equal the selected
   variant. If it changed unexpectedly, preserve evidence and stop rather than silently
   overwriting it.
9. If the installed hash is as expected, restore the pristine archive and verify the
   original size/hash before the next run. A `finally` path must restore it after an
   ordinary driver failure too, but must not overwrite a file whose hash changed
   unexpectedly.
10. Do not inspect variant outcomes by changing the schedule, and do not launch any extra
    diagnostic runs under this batch's name.

### 8.3 Run verdicts and reproducibility

- **Survived:** the process remains alive through the final UI step, the driver closes
  it, and both `gameplay.png` and `07_gameplay.png` exist.
- **Crash:** the game process exits before driver close. Record the OS exit code and last
  completed UI step; equal exit codes do not prove an equal fault site.
- **Unknown/invalid:** driver failure, missing close with no exit, missing required
  screenshots despite close, timeout, hash mismatch, or any ambiguous result.

A variant is interpretable only if all three runs agree on survived/crash **and**, for
crashes, on exit code and last completed step. Any within-variant disagreement means
**no interpretation for that variant**. An unknown run also blocks interpretation; it is
not counted as survival.

## 9. Interpretation table fixed before any run

| Observed pattern | Required interpretation |
|---|---|
| `ctl_noop` crashes reproducibly | Builder/environment regression. Stop; do not interpret edited variants against historical controls |
| `ctl_noop` is mixed or unknown | Protocol/environment is not stable enough; no causal interpretation |
| `pm_broken` crashes reproducibly while `ctl_noop` survives | Contradiction with its preserved historical survival. Stop and re-audit artifact identity and protocol; do not claim support for H8 |
| Both valid edits survive, controls behave as predicted | Bounded evidence that these exact valid same-length content edits are tolerated. Supports the length/`fieldA` correlation only for this archive/edit class; does not prove a mechanism or close literal proto-tree H8 |
| One or both valid edits crash reproducibly while `ctl_noop` survives | Evidence against a pure uncompressed-length/stored-`fieldA`-only explanation for this archive. Lua content and compressed representation remain confounded; do not claim identification of the engine consumer |
| `pm_broken` survives while valid edit(s) crash | Consistent with invalid-chunk rejection being harmless while valid edited code is loaded, but runtime rejection/skip remains unobserved |
| `h8_const1` and `h8_instr1` disagree | The result is specific to constant vs instruction bytes and/or their locations. Do not generalize to all valid content edits |
| All three runs of a variant disagree or contain an unknown | No interpretation for that variant; no selective rerun |

A surviving batch would justify attempting a carefully designed same-length M0 content
swap, not declare M0 complete. A crashing batch would motivate runtime load-path
investigation and a builder that can control compressed representation, not an assertion
that H8/H9/H10/H11 is proven.

## 10. Scope relative to H8–H11

- **H8:** not decisively tested in its literal structural form. No proto, instruction or
  constant is added. Only valid same-length existing-content edits are tested
  (`RESEARCH_KNOWLEDGE.md:521`).
- **H9:** every variant preserves uncompressed length, so a valid-edit crash is evidence
  against growth as the sole explanation. The separate shrink test and the proposed
  resource-registration mechanism remain untested (`RESEARCH_KNOWLEDGE.md:522`).
- **H10:** exact original uncompressed length is preserved. This batch cannot locate an
  expected-length consumer or replace the shrink/Ghidra work
  (`RESEARCH_KNOWLEDGE.md:523`).
- **H11:** stored `fieldA` and XML remain original and formula-consistent. A crash would
  not be explained by a changed stored value, but the runtime consumer/recomputation
  remains unknown (`RESEARCH_KNOWLEDGE.md:524`).

No result from this one archive may be generalized to other SDS archives or section
types.

## 11. Approval gates

- After the owner says exactly **`approved: build`**: create the new batch, build the four
  variants, run only §6 offline checks, then stop and report actual results.
- Run the game only after the owner says exactly **`approved: run`**, and only if the
  offline gates and the save-isolation precondition pass.
- No git/account operations, downloads, installations, Steam-install writes or original
  save modifications are part of this plan.
