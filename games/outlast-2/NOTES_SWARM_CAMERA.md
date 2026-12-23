# NOTES_SWARM_CAMERA — static answers on OLHero spawn, +0x6680, and the camera snap

Read-only static analysis (Dec 2026). No game was run; no file was edited except this one.
Sources: `local/outlast-qa/evidence/comp56_full_disasm.txt` (full dumpbin disasm of
`Outlast2.exe`, image base 0x140000000; cited as `comp56:LINE`), `comp22_execspawn_disasm.txt`,
`comp147_crash_disasm.txt`, `comp154_coop.log`, `comp155_coop.log`, `comp156_coop.log`,
`games/outlast-2/src/dinput8proxy.c` (read only), `games/outlast-2/NOTES.md`.

Addresses below are RVAs (VA = 0x140000000 + RVA). File offset for `.text` / `.rdata`
addresses = RVA - 0xC00 (checked: RVA 0xE847DD -> file 0xE83BDD with `ol2read.js off`;
section table: .text va 0x1000 raw 0x400, .rdata va 0x1731000 raw 0x1730400).
"OLHero vtable" = VA 0x141BCFCB0 (RVA 0x1BCFCB0), 369 slots; second base at +0x248 = VA 0x141BD0C08.
OLHero `Tick` = vtable slot +0xB88 = RVA 0xEF0020.

---

## Q1 — What the game's own OLHero creation path calls

### 1.1 The spawn entry: `AActor::SpawnActor`, RVA 0x569510 (file 0x568910)

Evidence: failure/finally strings are called from this function:
- "SpawnActor failed because ..." strings 0x418966C0, 0x41896780, 0x41895F10, 0x41896240
  (comp56:1501780 region, `lea rdx,[0x41895F10]` at 0x5699C2; `lea rdx,[0x41896240]` at 0x569FCF).
- DLL calls it at `dinput8proxy.c:2876` with
  `f(world, class, 0, loc, rot, template, g_spnA7, g_spnA8, g_spnA9, inst+0x11C, 0)`.
  Defaults: `g_spnA7 = 1` (line 731), `g_spnA8 = 0`, `g_spnA9 = 0` (line 731).

Flow after entry (all `comp56` lines; argument slots are the callee-frame `[rbp+..]`):

| Step | Call site (RVA / file / comp56 line) | Target | What it does |
|---|---|---|---|
| world/gameinfo flag | 0x56954F-0x569580 (comp56:1501492) | reads `world+0x88 -> +0x68 -> [0] -> dword +0x4A0 & 0x100` | stored at `[rbp+8Fh]`, reloaded into `r12d` at 0x569C10 / 0x569D71. Call it `GAMEFLAG` (meaning not named statically; check at runtime) |
| template arg | 0x5696E8 (comp56:1501596) | `rbx = [rbp+5Fh]` (arg6 = template) | if 0 -> `0x40056020(class, 0)` = class CDO (0x5698F6, comp56:1501751) |
| template checks | 0x569915-0x5699DC (comp56:1501744-1501784) | reads template/CDO `+0xF8 bit0`, `+0xF4 bit30`; if `arg7([rbp+67h])==0` calls `0x56B100(world, &loc, 0x39EAA0(tpl), (flags>>1)&1, tpl)` | pre-spawn placement check on the template/CDO. Nonzero result -> log + return 0 |
| create actor | `call 0x400D8B90` at 0x569A6B (file 0x568E6B, comp56:1501825) | StaticConstructObject(class, outer, 0, 0x100000000, template, [0x142088CB8]) | allocates + constructs, copies properties from `rbx` (live template or CDO). Result = actor `rdi` |
| level actor list | `call 0x587E10(level+0x68, ...)` at 0x569AA5 (file 0x568EA5, comp56:1501840), store `[array+idx*8]` at 0x569B06 | TArray add | inserts actor into the level's Actors array (`level = [world+0x98]` unless arg9 is set; comp56:1501803-1501812) |
| collision-comp check | `call [actor.vtbl+0x650]` at 0x569B1C (file 0x568F1C, comp56:1501873) | 0x4000C370 = `mov rax,rcx; ret` (identity getter) | followed by a check that `[actor+0x1F0]` is present in the Components array (`+0x68` ptr / `+0x70` count); logs if missing |
| actor virtual hook 1 | `call [actor.vtbl+0x6B8](actor, 0, 0)` at 0x569E8A (file 0x56928A, comp56:1502092) | 0x403C3CC0 -> (if `[0x142080C24]!=0`) 0x403C3550, then `[vtbl+0x6B0](actor, 0)` | generic actor init hook (engine range; same test is done by spawn earlier at 0x5696C0) |
| world info copy | 0x569E90-0x569EA5 | copies `world+0x88 -> +0x68 -> [0] -> +0x18C` to `actor+0x18C`; then `actor+0x130` got world time earlier (0x569E3x) | - |
| owner/level link | `call 0x3A16B0(actor, arg9)` at 0x569EB3 (file 0x5692B3, comp56:1502100) | 0x3A16B0 walks `[x+0xD0]` chain (cycle-safe) | links actor to arg9 (`[rbp+77h]`; arg9=0 in the DLL) |
| arg10 store | 0x569EB8 | `[actor+0x11C] = arg10` (`[rbp+7Fh]`) | DLL passes live `inst+0x11C` (overridable with `s11c=`) |
| virtual hook 2 (only if GAMEFLAG!=0) | `call [actor.vtbl+0x508]` at 0x569ECE (comp56:1502107) | 0x407E34C0 -> 0x407E0C90 then `jmp [actor.vtbl+0x7F8]` | engine hook |
| virtual hooks 3+4 (only if `[0x142078354]==0`) | 0x569EE3 / 0x569EEF (file 0x5692E3/0x5692EF, comp56:1502112/1502115) | [vtbl+0x240] = 0x406A2EE0 -> 0x400C46D0 (lazy object at `+0x28`, sets bit 0x0200000000000000 in `[this+0x18]`); [vtbl+0x368] = 0x4039EA90 -> 0x4039E110 (works on `[+0xF4] bit31`, collision comp `+0x1F0`, `+0xCB`) | engine hooks. Note 0x400C46D0 and 0x4039E110 both read the "not yet initialized" bit 0x0200000000000000 / bit 31 at once |
| virtual hook 5 + components (only if GAMEFLAG!=0) | `call [actor.vtbl+0x430]` at 0x569F00 (file 0x569300, comp56:1502120); per-component loop 0x569F1C-0x569F51, `call [comp.vtbl+0x290]` at 0x569F40 (file 0x569340, comp56:1502135) | 0x405716F0; component slot +0x290 = 0x4065BCA0 | loop over `actor+0x68/+0x70` components; calls slot +0x290 for each comp with `byte [comp+0x88]&1` |
| collision test (only if arg7==0) | `cmp [rbp+67h],0 / jne 0x56A020` at 0x569F53 (file 0x569353, comp56:1502140); `call 0x56DA60(world, actor, &loc, &rot, 1)` at 0x569FA9 (file 0x5693A9, comp56:1502159) | 0x56DA60 | collision/encroachment test with the actor now placed. Nonzero -> log 0x41896240 + `call 0x56A1E0(world, actor, 0)` destroy at 0x56A016 (comp56:1502188), return 0. **The DLL default `g_spnA7=1` skips this whole call** (jumps to 0x56A020: `test [actor+0xF4],0x80000000` -> `0x4039F300` at 0x56A02F) |
| virtual hook 6 (only if GAMEFLAG!=0) | `call [actor.vtbl+0x438]` at 0x56A05D (file 0x56945D, comp56:1502205) | 0x4064AFD0 -> 0x40571620 then 0x407CED00 | engine hook |
| deferred list | 0x56A074-0x56A0BE | if `[level+0x1D8]!=0`: add actor to array at `level+0x1C8` | level list add |
| begin-play-ish branch | 0x56A0C4 (file 0x5694C4, comp56:1502232) | if GAMEFLAG!=0: `0x402F4160(actor)`, `0x403FC860(actor)`, if either non-null `0x407D50A0(rax, actor)` at 0x56A0FE (comp56:1502249). Else: `or [actor+0xF0],8`; `call [actor.vtbl+0x30](actor,0)` = 0x400C25B0 at 0x56A0D5 (file 0x5694D5, comp56:1502237); `and [actor+0xF0],~8` | 0x400C25B0 calls 0x400C1D20, tests `[rax+0x124]&0x300000`, then `[vtbl+0x38](actor,1)` and (if arg) `[vtbl+0x1D8](actor,1)`. Name not resolved statically; this is the only "begin play" type call on this branch |
| final notify | `call [[0x14219B3F0].vtbl+0x88](actor)` at 0x56A110 (file 0x569510, comp56:1502253) | global object at 0x14219B3F0 (lazy init) | engine registration/notify call, runs for every successful spawn |

All virtual slot targets hit here (OLHero vtable 0x141BCFCB0):
+0x30=0x400C25B0, +0x240=0x406A2EE0, +0x368=0x4039EA90, +0x430=0x405716F0,
+0x438=0x4064AFD0, +0x508=0x407E34C0, +0x650=0x4000C370, +0x6B8=0x403C3CC0.
**Every one of them is a low engine address (0x400xxxxx). None is in the OLHero/game range 0xE3xxxx-0xF1xxxx.**

### 1.2 What the spawn function does NOT call: the OLHero init that makes the camera

The OLHero-specific init is `RVA 0xEE9250` (comp56:4069087) = OLHero vtable slot **+0xA88**
(vtable entry VA 0x141BD0738 = 0x141BCFCB0 + 0xA88; file offset 0x1BCFB38).
Inside it (comp56:4069189-4069193):
- `0xEE9405-0xEE9422`: gets/creates the OLHeroCamera UClass (getter `0xF04D40`, lazy static `[0x14219FD58]`).
- `0xEE945A`: `call 0x400D8B90` -> constructs the camera actor.
- `0xEE945F`: `mov [rsi+0x7DFCh], rax` -> hero's camera pointer. (`rsi` = hero.)
- `0xEE946C`: `call 0xF04FE0(camera, hero)` -> camera init: `[cam+0x68]=hero` (comp56:4094049 ff.), zeros pos/rot state `+0x70..+0x88`, `+0x88..+0xA0`, `+0x104..+0x114`, `+0x128`, `+0x148`; `[cam+0x130] &= ~5`; sets `+0x3D4/+0x3D8/+0x3DC` floats.
- `0xEE9471 ff.`: uses `[hero+0x673C]` component (calls `[comp.vtbl+0x288]` after testing `[comp+0x88]&1`).

Who calls slot +0xA88: exactly one place in the exe, the UnrealScript exec thunk
`0x404C12E0` at `0x404C1317` (`call qword ptr [rax+0A88h]`, comp56:1316242), which returns the
native int result in `[rdi]`. So the game reaches OLHero init/camera creation **from script via
ProcessEvent**, not from `SpawnActor`.

### 1.3 Answer: what a template-0 spawn skips, and what would do it for the clone

- Inside 0x569510 **no call is gated on the template**. Template only changes:
  1. which object property copy happens in `0x400D8B90` (CDO when template=0, the live hero when template=hero);
  2. the pre-spawn placement test input at 0x56B100 (template/CDO flags `+0xF8 bit0`, `+0xF4 bit30`);
  3. the class-match check (template's `[tpl+0x58]` class must equal spawn class, 0x569780 region).
  With template=0 the code uses the CDO (`0x40056020`) and runs the same 15 calls above.
- The calls **skipped by the DLL's current call** are due to stack args, not template:
  `arg7 = g_spnA7 = 1` skips `0x56DA60` (collision test + failure destroy path). If `sa7=0`,
  0x56DA60 runs and can destroy the actor.
- The real gap of a spawn-only clone is **OLHero init 0xEE9250 (slot +0xA88)**: it is never
  called by 0x569510, so no camera is created (`clone+0x7DFC` stays whatever the CDO/template
  copy gave) and none of the hero-only runtime fields are set. That matches comp154 (clone has
  `+0x6680 = 0`, hero-only fields `+0xD0, +0x6670, +0x6680, +0x7C60, +0x7C90, +0x7CC0,
  +0x7E90..+0x7ED8, +0x7F78...` are zero, `comp154_coop.log:906`).
- What would do those steps for the clone:
  - camera + hero init: call OLHero vtable slot +0xA88 (`0xEE9250(hero, parms)`), or call the
    script function through `ProcessEvent` using its exec thunk 0x404C12E0.
  - However 0xEE9250 runs the whole hero init (it creates a *second* camera at 0xEE945A and
    overwrites `[hero+0x7DFC]`), so calling it on a clone is a runtime decision; static code does
    not show whether it is safe on a clone that has a controller or not.
  - begin-play type hooks: if the clone needs what the `GAMEFLAG!=0` branch does, the addresses are
    `[vtbl+0x508]` 0x407E34C0, `[vtbl+0x430]` 0x405716F0, comp `[vtbl+0x290]` 0x4065BCA0,
    `[vtbl+0x438]` 0x4064AFD0, `0x402F4160`, `0x403FC860`, `0x407D50A0`; the `GAMEFLAG==0` branch
    uses `[vtbl+0x30]` 0x400C25B0. The final `[[0x14219B3F0].vtbl+0x88](actor)` (0x56A110) runs in
    both branches, so the clone already gets that notify.
  - `[vtbl+0x240]` 0x406A2EE0 and `[vtbl+0x368]` 0x4039EA90 run only if `[0x142078354]==0`.

---

## Q2 — What `[actor+0x6680]` is, and why the clone faults at 0xE847E7

### 2.1 Facts from code and logs

- Live hero: `[hero+0x6680]` is a **heap pointer**, different every run (ASLR):
  comp155 `hero+6680 = 0x1AE270436B0`, comp156 `hero+6680 = 0x23D1F043BA0`.
- Spawned clone (template=0, after cp1 raw copy per comp154): `[clone+0x6680] = 0`
  (`comp154_coop.log:906: [CRASH] rcx+6680: 0x0000000000000000`), while `[rcx+0x58]` is the
  OLHero class and `[rcx+0x68]` is the components array.
- **OLHero's constructor `0xF04CD0` (comp56:4093838) does not write +0x6680.** It sets
  `[rcx]=0x141BCFCB0`, `[rcx+0x248]=0x141BD0C08` and zeroes `+0x64B4..+0x64CC`, `+0x7954`,
  `+0x7A08`. No literal write to `+0x6680h` exists anywhere in the OLHero/game range
  (0xE00000-0xF3FFFF).
- All literal `+0x6680h` writes in the exe belong to constructors of a **different class
  family**: 0xE3F1E0..0xE4009B and 0xE6C400..0xE6CA40. They store **static secondary-vtable
  pointers** (0x141BAE000, 0x141BCB1C0, etc.) at `[this+0x6680]` and `[this+0x6688]`, i.e. in
  those classes +0x6680 is an interface base, not a data pointer. They are not OLHero.
- The two users of `[actor+0x6680]` in OLHero code:
  - `0xE847D0` (crash fn): `0xE847DD mov rax,[rcx+0x6680]` (comp56:3979803; file 0xE83BDD),
    `0xE847E7 test byte [rax+0x26C],2` (comp56:3979805; file 0xE83BE7; comp147:289/292).
    Other fields used in the same fn: `+0xD8`, `+0x7C98`, `+0x7F0`, `+0x9B64`, plus calls
    through `[obj.vtbl+0x70]` (so the pointee is a polymorphic C++ object).
  - `0xEF0020` = OLHero::Tick (vtable +0xB88): `call 0xE847D0` at `0xEF0080` (comp56:4075392),
    then `cmp qword [rbx+6680h], rdi` at `0xEF0090` (comp56:4075396) - a second, non-faulting
    read in the same tick.
- Crash chain (comp154): `0xE847E7` <- ret 0xEF0085 <- 0xD2ADCE <- 0xF35D06 <- 0x58ABBF;
  `rcx=rbx=clone`, `rax=0`, fault address `0x26C`.
- Spawn with `template = live hero` does **not** crash (NOTES.md §68b); template=0 crashes on
  the clone's first tick. That fits property copy: `[tpl+0x6680]` is copied to the new actor
  when template=hero, but the CDO value (0) is copied when template=0.

### 2.2 What the pointee is — not provable from static data

- It is a runtime-allocated object with a vtable (method at slot +0x70), fields around
  `+0x26C` (flag byte tested with bit 2), `+0xCBC` (per disasm of 0xE847D0 region; comp147),
  `+0x9B64`-like data in 0xE847D0's sibling paths. Name/class was not resolved statically
  (the logs could not name it either; it is likely not a UObject or its class ptr is not at
  +0x58 in the way the probe expects - needs runtime check).
- No literal setter exists -> it is set at runtime through a computed offset (property copy
  by UProperty offset in `0x400D8B90`, or a script property assignment via ProcessEvent).
  That is why: ctor leaves it 0, CDO has 0, live hero has a heap ptr.

### 2.3 Answer for Q2

- `[actor+0x6680]` = pointer to a runtime-created helper/state object used by OLHero's Tick
  path (0xE847D0, method vtable +0x70, flag bit 2 at +0x26C). Set after construction on the
  live hero by a non-literal writer (property copy/script). Not set by OLHero ctor 0xF04CD0.
- Template-0 spawn copies CDO properties -> `+0x6680 = 0`. Clone Tick 0xEF0020 calls 0xE847D0
  at 0xEF0080 -> `mov rax,[rcx+0x6680]` gives 0 -> `test byte [rax+0x26C],2` at 0xE847E7
  faults at address 0x26C. (If that read were skipped, 0xEF0090 would then compare 0 with rdi.)
- Static evidence cannot name the pointee's class or the writer. Runtime checks needed:
  1. Read `[liveHero+0x6680]`, dump the first 0x20 bytes (vtable), resolve the vtable's
     module+offset, and read `[ptr+0x26C]` byte and `[ptr+0x58]` (class ptr) to identify it.
  2. Hardware write watchpoint / VEH page guard on `liveHero+0x6680` during hero creation
     to find the writer RVA (expect either property copy inside 0x400D8B90 with a computed
     offset, or a ProcessEvent property set).
  3. Confirm on clone: copy `liveHero+0x6680` (and nothing else) into `clone+0x6680` before
     first tick and verify 0xE847E7 passes and what 0xE847D0 returns/sets.

---

## Q3 — How OLHeroCamera follows the hero, and why it can jump back to spawn

### 3.1 Camera creation and init

- OLHeroCamera class string "OLHeroCamera" at RVA 0x19BB3E2 (file 0x19BA7E2); class getter
  `0xF04D40`; lazy static `[0x14219FD58]` (`0xEE9405-0xEE9422`).
- Created only in OLHero init 0xEE9250: `0xEE945A call 0x400D8B90` -> `0xEE945F [hero+0x7DFC]=cam`
  -> `0xEE946C call 0xF04FE0(cam, hero)`.
- `0xF04FE0` (comp56:4094049): `[cam+0x68] = hero`; zeros `+0x70..+0x88` (pos/yaw/pitch/roll and
  smoothing state base), `+0x88..+0xA0`, `+0x88+0xC..`, `+0x104..+0x114`, `+0x128`, `+0x148`;
  `[cam+0x130] &= ~5` (clears bits 0 and 2); sets `+0x3D4/+0x3D8/+0x3DC` floats.
  `+0x130` is a flag dword: bit 2 = "something active" (set/cleared by 0xF06140), bit 3 = tested
  at 0xF0595E, bit 4 (0x10) = snap flag (see 3.3).

### 3.2 Per-frame follow chain (addresses)

1. Engine world tick fn `0x405912F0` (comp56:1543066):
   - `[world+0x88] -> +0x68 -> [0] -> +0x6EC` = linked list of controller-like objects;
     `rdi = list head` (0x40592762), next = `[rdi+0x264]` (0x40592826).
   - filter: `[rdi+0x58]` class is `[0x14219FD60]` (lazy class built by 0xF3B710) at
     0x40592781-0x405927C6.
   - `rbx = [rdi+0xC38]` = the hero (Pawn), 0x405927C6; if 0 skip.
   - `0x405927D8 call 0xECEAC0(hero, dt)` (comp56:1544282); `0x405927E3 call 0xE7C960(hero, dt)`.
2. `0xECEAC0` (comp56:4045489), hero-side camera driver:
   - `rcx = [hero+0x7DFC]` (camera), `0xECEB09 call 0xF05820(cam, dt)` (comp56:4045506).
   - then copies camera `+0x70/+0x74/+0x78` to `hero+0x7E74/+0x7E78/+0x7E7C` and camera rot
     to `hero+0x7E80..+0x7E90` (shorts via `[0x141C08F38]`).
3. `0xF05820` (comp56:4094561) = **the function that writes the camera transform each frame**:
   - entry: `jbe` early-out if dt <= 0 (0xF05840-0xF05843); if dt<=0 it returns at 0xF05FF7
     without touching the transform (camera stays at last value).
   - reads cam `+0x70..+0x78` (pos), `+0x7C` (yaw), `+0x80` (pitch), `+0x84` (roll) into locals
     `[rbp+7..1Bh]` (0xF05849-0xF058EC); reads `+0x88..+0x9C` (6 floats), `+0x104/+0x108`.
   - branch tests: bit 4 of `[cam+0x130]` -> snap path (3.3); bit 3 -> path at 0xF05D99;
     normal path: calls 0xF06140, 0xF07C30, 0xF0A050, 0xF0A1F0, 0xF08040, 0xF07AF0, 0xF07940,
     0xF06490, 0xF08670, 0xF089E0, 0xF06530, 0xF08BC0, 0xF09610, 0xF07360, 0xF09710, 0xF09930,
     0xF09A70, 0xF06230, 0xF09EA0, 0xF0ABC0, 0xF07D80, 0xF0B510, 0xF0A9E0, 0xF0B1D0.
   - writes transform: pos `+0x70/+0x74/+0x78`, yaw `+0x7C`, pitch `+0x80`, roll `+0x84` at
     0xF05FBF-0xF05FEF (file 0xF053BF-0xF053EF); duplicate location to `+0xD4/+0xD8/+0xDC`
     at 0xF05AAA (file 0xF04EAA); smoothing state back to `[cam+0x88]` at 0xF05F72-0xF05FAD.
   - entry 0xF07C30 (file 0xF07030) = **follow target**:
     `rcx = [cam+0x68]` (hero) -> `rcx = [hero+0x44C]` (skeletal mesh component) ->
     `r8 = [cam+0x3A4]` (FName of the bone/socket, e.g. head/camera bone) ->
     `call 0x73EC30(comp, &out, name, 0)` at 0xF07C5D: resolves bone index via 0x738EC0
     (not found -> 0xFFFFFFFF -> log/fallback path at 0x73EC6F ff.), else returns bone world
     location (comp56:1984464). Copies `out[0..8]` to `[target]` at 0xF07CFD/0xF07D0A/0xF07D18;
     then `call 0x73E9A0(comp, &out2, name, 0)` at 0xF07C7C (comp56:1984287) + 0x7DFE0/0x94100
     gives the bone rotator (pitch,yaw,roll) written to `[target+0xC..+0x14]` (radians) at
     0xF07D1E-0xF07D38; then calls 0xF0B510 and checks `[hero+0x7F0]==0x0E` at 0xF07D42.
     **There is no null check on `[cam+0x68]`, `[hero+0x44C]` or bone lookup before the call.**
     (0xF06010 is a second, rotation-only variant using the same `[hero+0x44C]` + name.)
   - 0xF06140 (comp56:4095098): hero state checks (calls `[hero.vtbl+0xB60]`, `0xECE590(hero)`,
     `[hero+0x7F0]==0x1A && [hero+0x7BFD..+0x7BFE]`), adjusts smoothing offsets; ends with
     `and [cam+0x130],~4` / `or [cam+0x130], (cond&1)<<2` (comp56:4095148-4095160).
   - helpers that read the hero: 0xF08040 reads `[cam+0x68]` -> `[hero+0x8CB8]` object ->
     `[obj+0x1A4]` actor location +0x88 and world time via `[world+0x88]->[+0x68]->[0]+0x610`;
     0xF07AF0 reads `[cam+0x68]` -> `[hero+0x7DFC]` (camera back-pointer) at 0xF07B23/0xF07B8F;
     0xF06530 uses `[cam+0x224]` array entries `{+0x74 timestamp, +0x90 owner, vtbl+0x70}`.

### 3.3 The snap path and what can make the camera jump back to spawn

Snap code: `0xF058F1 test al,10h` (file 0xF04CF1, comp56:4094603) -> `je 0xF05956`:
- `0xF058F5 call 0xF07C30(cam, &localPos)`: replaces local target with the bone position/rotator.
- `0xF0590D..0xF0593D`: copies local pos+rot straight into `cam+0x70..+0x84` (no smoothing).
- `0xF05945/0xF05949`: zeroes `[cam+0x94..+0x9C]` (smoothing offsets, via `rdi=cam+0x88`).
- `0xF0594C call 0xF0B510` (wraps angles at cam+0x94..+0x9C to [-pi,pi]), `jmp 0xF05F72` (writes
  smoothing state, duplicate loc, returns).
- No native code sets bit 0x10 of `[x+0x130]`: grep of all `or/and/xor/bts ... [r+130h]`
  shows tests of bit 0x10 only (`test byte [rax+130h],10h` in non-camera code) and camera-side
  `and [cam+130h],~4`, `or [cam+130h],(cond)<<2`, `and ~1`, `or 1`, `or 0x20`, `and ~0x40`.
  `0xF04FE0` clears bits 0 and 2 only. So bit 0x10 is most likely a **class-default / script
  property** (CDO value), set outside native literal code. Check at runtime: read dword
  `[cam+0x130]` on the live camera and see whether bit 0x10 is set permanently (then every
  update takes the snap path: camera == bone pos exactly every frame) or toggles.

Three candidate causes and how the static code rates each:

1. **Follow target read from a wrong / zero / stale field (most likely).**
   Camera position is overwritten every frame from `0xF07C30`: `[cam+0x68]` (hero) ->
   `[hero+0x44C]` (mesh comp) -> `0x73EC30` bone world location, name `[cam+0x3A4]`.
   - If `[cam+0x68]` points to another hero object (e.g. the live hero, or an object left at
     spawn), the camera follows that object's bone at spawn while the body the player moves
     walks away -> "camera at spawn, own body seen from spawn".
   - If `[hero+0x44C]` is a component whose scene transform is not registered/ticking (a
     duplicate component created by template property copy, or a component of the clone that
     was never attached/registered in the scene), `0x73EC30` returns the stale bone transform
     (the spawn transform), while `[hero+0x88]` actor Location still moves.
   - No null checks at 0xF07C40-0xF07C47; a zero `[cam+0x68]` would fault, not snap.
   Runtime check: log per frame `[hero+0x7DFC]`, `[cam+0x68]`, `[hero+0x44C]`, `cam+0x3A4`
   name, `cam+0x70..0x80`, `hero+0x88..0x90` and the value returned by 0x73EC30 (or just see
   whether cam+0x70 == bone pos of `[hero+0x44C]`). Compare with the bone transform of the
   component the real hero uses.

2. **Snap flag / camera re-created or re-initialized (candidate).**
   - If something sets `[cam+0x130]` bit 0x10 while the target is at spawn, the very next
     0xF05820 snaps (0xF058F1) and zeroes smoothing state (0xF05945).
   - If the game re-runs OLHero init 0xEE9250 for the hero (script exec thunk 0x404C12E0 ->
     slot +0xA88), `0xEE945A` constructs a **new** camera, `0xEE945F` stores it in
     `[hero+0x7DFC]`, and 0xF04FE0 zeroes pos/rot -> next update starts from zero and snaps to
     the target. If a second camera object exists while the engine still renders the old one
     (or 0xECEAC0 reads the new one), you get a camera at the spawn-ish position.
   Runtime check: log `[hero+0x7DFC]` over time (does the pointer change at the snap moment?),
   log `[cam+0x130]`, and log `[cam+0x70..+0x84]` every frame around the snap.

3. **Camera update stops (least likely to produce "back to spawn").**
   Update only happens when the engine tick finds the hero through the controller list:
   0x405912F0 -> list `[world+0x88]->[+0x68]->[0]->+0x6EC`, class `[0x14219FD60]`,
   `[ctrl+0xC38] = hero` -> 0xECEAC0 -> 0xF05820. A clone that has no controller entry (or
   whose ctrl+0xC38 is the other hero) never gets 0xECEAC0; also 0xF05820 early-outs at
   0xF05843 when dt <= 0. A stopped update leaves the camera at its **last written position**,
   not at spawn, unless the last write was the spawn position or the camera was re-created.
   Runtime check: breakpoint/log at 0xECEAC0 entry (or 0xF05820) for the clone; if it is never
   hit, the update chain is missing (not a reset bug).

### 3.4 Answer for Q3

- OLHeroCamera is created by OLHero init 0xEE9250 (`0xEE945A`/`0xEE945F` stored at
  `hero+0x7DFC`, init 0xF04FE0 with `[cam+0x68]=hero`).
- Each frame: engine tick 0x405912F0 -> 0x405927D8 calls 0xECEAC0(hero, dt) -> 0xECEB09 calls
  0xF05820(cam, dt), which writes cam pos `+0x70..+0x78` and rot `+0x7C..+0x84` at
  0xF05FBF-0xF05FEF (writes duplicate loc `+0xD4..+0xDC` at 0xF05AAA). Then 0xECEAC0 copies
  cam pos to `hero+0x7E74..+0x7E7C`.
- The camera does not integrate toward the hero: every frame it re-reads the target via
  0xF07C30 from `[cam+0x68]` (hero) -> `[hero+0x44C]` mesh comp -> 0x73EC30 bone location
  for the FName at `[cam+0x3A4]`; smoothing/offset helpers (0xF0A050, 0xF0A1F0, 0xF08040,
  0xF07AF0, ...) then adjust the local pos before it is written back.
- Snap branch: `[cam+0x130] & 0x10` at 0xF058F1 -> F07C30 target copied straight to cam+0x70..
  +0x84, smoothing state `+0x94..+0x9C` zeroed, 0xF0B510, return.
- Most likely reason for a jump to spawn: the follow target itself is wrong/stale at spawn
  (wrong `[cam+0x68]`/hero object, or `[hero+0x44C]` mesh comp whose bone transform stays at
  spawn because the component is a duplicate/not registered), or the snap flag/new-camera path
  fired. A stopped update would freeze the camera where it was. Which one it is cannot be
  decided without runtime data.

---

## Runtime tests needed (nothing here was run)

1. **Q2 identity/writer:** dump `[[hero+0x6680]]` (first 0x20 bytes = vtable; bytes at +0x26C,
   +0x58), log its vtable RVA; watch writes to `hero+0x6680` during hero creation.
   Test: copy live `hero+0x6680` into `clone+0x6680` before its first tick; check 0xE847E7 no
   longer faults and observe what 0xE847D0 does with the object.
2. **Which spawn branch runs:** read dword `[world+0x88]->[+0x68]->[0]+0x4A0 & 0x100`
   (`GAMEFLAG`) and `dword [0x142078354]` at spawn time; tells whether the clone got the
   +0x508/+0x430/comp+0x290/+0x438/0x2F4160/0x3FC860/0x7D50A0 set or the [vtbl+0x30] path.
3. **Clone camera state after spawn:** read `clone+0x7DFC`, `clone+0x44C`, `clone+0x7E74..`,
   and compare with live hero. Decide whether slot +0xA88 (0xEE9250) must be called (and that it
   allocates a second camera + overwrites +0x7DFC).
4. **Camera snap:** at the snap moment log `[hero+0x7DFC]` (changes?), `[cam+0x68]`,
   `[cam+0x130]`, `[cam+0x70..+0x84]`, `[hero+0x44C]` and its bone world transform
   (0x73EC30), and whether 0xECEAC0/0xF05820 is still hit for that hero. That separates
   "target wrong/stale" from "snap flag/reset" from "update stopped".
