# Forsaken 3DS — performance and platform contract

Revision: 2026-10-25. Shape adopted from T2K's `AGENTS.md` (rev 2026-10-19);
the rules are re-derived against this tree, not copied blind. Full rule text,
exemption grammar, standing exemptions, and the report schema:
`tools/perf/contracts/vfp_hotpath.md`. Hot-function corpus:
`tools/perf/contracts/hotpath_corpus.json`. Gates:

```
python3 tools/perf/gates_vfp.py        # R1–R11 hot-path audit + build flags
python3 tools/perf/audit_arm11_math.py # trig-LUT coverage + double residue
python3 tools/perf/audit_r11_idiv.py   # runtime integer div/mod screen
python3 tools/perf/audit_c_with_classes.py  # C-with-classes language screen (§9)
python3 tools/perf/audit_memo_stamps.py     # stereo-memo fill-epoch coverage (every shared
                                            # fill must stamp memoEpochPass/Group/TPage)
tools/perf/check.sh                    # all five
```


**Project policy and hardware facts are different.** R2/R4/R6 and the other
conservative rules are deliberate constraints for this engine. They are not
proof that every prohibited construct is always slow on every 3DS workload.

The original 3DS is the performance target: ARM1176JZF-S at 268 MHz, VFP11
(VFPv2), 16 KB L1I + 16 KB L1D, no L2. This build enables the New 3DS CPU
boost when present (`platform_init` in `forsaken_3ds/src/platform_3ds/main_3ds.cpp`, `osSetSpeedupEnable`), so **every perf claim must state
the console, clock, and cache settings it was measured on. A New-clocked run
is not an OG pass.** Record stereoscopic mode too: stereo doubles the CPU
scene traversal in this engine (§6).

The engine ticks at 71 Hz (`CalculateFramelag` in `forsaken_core/src/game/oct2.cpp`;
`framelag = real_framelag * 71.0F`). Frame budgets in this file are
milliseconds per 71 Hz frame.

---

## 1. What the ARM11 actually taxes

Floating-point arithmetic is supported in hardware (VFPv2: `vadd`/`vmul`/
`vdiv`/`vsqrt`, basic `f64` too). Costs come from four places:

1. **Coprocessor boundary crossings.** ARM↔VFP transfers (`vmov`), integer↔
   float conversions (`vcvt`), and float comparisons read by ARM branches
   (`vcmp` + `vmrs`) are each their own operation — ARM11 MPCore TRM §19.11
   Table 19-16 lists 1-cycle throughput with 2–8 cycle latency. Throughput
   and latency are different numbers; dependency chains serialize. Do not
   add table entries and call the sum a measured loop cost — inspect
   generated instructions and profile the actual loop.
2. **libm calls that cross the boundary per iteration.** This is Forsaken's
   live debt: VFPv2 has **no float-result floor instruction**, so `floorf`
   is a real `bl` into newlib with `vmrs`/`vmsr` flag transfers and a spill
   frame (rationale in the `fast_sinf` comment, `forsaken_core/src/math/new3d.h`).
   This debt is retired for the hot paths: the `FMOD`/`FDIV` macros
   (`new3d.h`) expand to `fast_floorf`, the `(int)`-cast floor with no libm
   call, and `InterpFrames` (`data/mxaload.cpp`) uses it too. What remains
   is `floorf((double)...)` / `fabsf((double)...)` in `StatsNamePulse`
   (`game/oct2.cpp`), `MenuProcess` (`ui/title.cpp`), the VDU scale setup in
   `rendering/2dtextures.cpp`, and `game/models.cpp` (`fracspeed`), plus plain
   `floorf` in title/config/text UI code (cold).
3. **Subnormal handling.** FPSCR FZ/DN are **not set anywhere in this tree**
   (audit 2026-10-25). R1 fixes that as a correctness pin, not a speedup
   claim.
4. **Register pressure and footprint.** 32 single-precision registers;
   doubles consume two; spills are traffic on a 16 KB L1D with no L2 (OG).
   Count generated loads/stores, not source variables.

And one non-FP fact: **ARMv6 has no integer divide instruction.** Runtime
integer `/` or `%` lowers to `__aeabi_idiv`/`__aeabi_idivmod` — tens of
cycles plus a call barrier that spills live registers. VFPv2 *does* have
hardware `vdiv`/`vsqrt`; that is not permission to replace exact integer
math with float math.

This contract does **not** prohibit floating-point math or mixing integer
and float values in the same function.

---

## 2. HOT PATH

A function or loop body is HOT PATH if it:

- runs per-frame at ≥ 1× frame count AND is in the top 15 of a captured
  profile, OR
- runs ≥ 256 times per frame regardless of rank, OR
- is annotated `/* @hotpath */`.

**THE CORPUS IS DERIVED FROM A PROFILE, NEVER FROM MEMORY.** No hardware
capture exists for Forsaken yet, so `hotpath_corpus.json` is explicitly
`"provisional": true`: a static seed derived from the frame loop
(`main` loop in `main.cpp` → `RenderScene` → `MainGame` → `MainRoutines` /
`MainGameRender` → `RenderCurrentCamera`, all in `oct2.cpp`) and the ≥256×/frame criterion. The
gate prints that on every run. The first audit deliverable is a real
capture, summarised in `docs/OPTIMIZATION-LOG.md`; then set
`provisional: false`, set `captured`, and re-derive the seed from the
profile. A hand-maintained hot list silently stops covering; the corpus is
only as good as its last measurement.

Init, level load, title/menu logic, texture generation, BSP/model parsing,
and teardown are normally COLD (see `cold_always` in the corpus). Do not
"clean up" cold code to satisfy hot-only math rules. If work moves into a
per-frame path, reassess it against the criteria above.

**Adoption baseline.** Forsaken carries years of existing hot-path debt.
`tools/perf/contracts/hot_findings_baseline.txt` and
`r11_candidates_baseline.txt` freeze the adoption-day findings: the gates
PASS today against them, **any new finding fails the build**, and the audit
phase burns the baseline down. Baseline ≠ exemption (§5). A green gate means
"no new debt", never "the tree is clean".

---

## 3. MUST rules (build-blocking)

### R1 — Establish FPSCR FZ + DN on every float thread

Flush-to-Zero (bit 24) and Default-NaN (bit 25) MUST be established on every
thread that executes float math, at thread entry, before any hot path runs.

Both helpers exist: `vfp_set_fz_dn()` (`forsaken_3ds/src/platform_3ds/main_3ds.cpp`,
called from `main` in `forsaken_core/src/game/main.cpp`) and
`vfp_thread_fz_dn()` (called first thing in `MusicStream::thread_entry`,
`forsaken_3ds/src/audio/music_3ds.cpp`). The music worker has a 16 KiB stack
and touches floats in its channel-restart path (`ndspChnSetRate` /
`ndspChnSetMix` in `music_3ds.cpp`). A 3DS build with the self-updater also
creates the updater worker (128 KiB stack); its first action is the host hook
`updater_host_thread_init()` in `forsaken_core/src/ui/update.cpp`, which calls
`vfp_thread_fz_dn()` before curl or mbedtls can run. Upstream libctru's
`initThreadVars()` sets both bits for main and `threadCreate` threads —
verify the linked libctru version; do not assume. The contract still
requires the defensive helpers (T2K precedent):

| Thread | Helper | Call site |
|---|---|---|
| main | `vfp_set_fz_dn()` | start of `main` in `main.cpp`, before platform init; failure returns immediately |
| music worker | `vfp_thread_fz_dn()` | first line of `MusicStream::thread_entry` in `music_3ds.cpp` |
| updater worker | `vfp_thread_fz_dn()` via `updater_host_thread_init()` | first hook called by the pinned updater's worker entry, in `ui/update.cpp` |

Every helper and call site MUST keep a rationale comment: decay can reach
subnormals; FZ/DN are the chosen numerical mode; FPSCR is per-thread;
modern libctru already initializes it on supported entry paths. Unexplained
FPSCR asm is a MUST finding. A new float-touching worker MUST get the same
helper at entry — copy the comment, do not invent a second protocol. FZ/DN
change numerical semantics: never toggle them mid-gameplay, and never claim
the helper is a speedup over initialized libctru state.

### R2 — No float→int conversion in a hot loop body

No float→int casts, `vcvt` sequences, `lroundf`, or array-index-from-float
inside a hot loop without an exemption. Hoist invariant conversions; keep
naturally integer domains integer. An ordinary integer cast is not a
violation; not every `vcvt` is a float→int conversion. Inspect generated
code; never integerize a continuous quantity solely to satisfy a scan.

### R3 — No float comparison driving control flow in a hot loop

`vcmp` + `vmrs` makes ARM control flow depend on VFP flags. New occurrences
in hot loops are restricted pending profiling and a fidelity review.
Forsaken's gameplay hit tests (swept collision windows, lethality checks)
are the protected hit set: pin them with `@vfp-exempt R3`, do not
"fix" them — integerizing a swept window can change the game.

### R4 — No double precision in hot paths

Unexempted `double` arithmetic and promotions are forbidden in hot paths.
Use `float` and `f` literals. Known residue (re-checked 2026-11-21) (burn-down, each
needs a fidelity check before retyping — this is ported original-engine
gameplay math): `spline()` in `math/new3d.cpp` (`m1 *= 0.5`, per-entity via `aispline.cpp`),
the `floorf((double)...)` / `fabsf((double)...)` promotions listed in §1,
`EPS`/`M_PI_2` double literals in `math/new3d.h`.

### R5 — Loop counters and indices MUST be integer

### R6 — No libm calls in hot paths

Trig goes through `fast_sinf` / `fast_cosf` (`math/new3d.h`; 1024-entry
table `fast_sin_table` in `new3d.cpp`, built by `trig_table_init`, called
from `main` in `game/main.cpp`). One path on every target — do not add `#ifdef __3DS__` trig
forks. `fast_sinf`'s leaf `(int)` truncation and sign fixup are
load-bearing (no float floor on VFPv2; `floorf` is a `bl` with flag
transfers). Do not "clean" it. Domain caveat: `|rad| ≳ 1.3e7` is UB
(see the `fast_sinf` comment in `new3d.h`) — clamp inputs at call sites that can drift.

**Forsaken extension:** `floorf`/`ceilf`/`fmod` count as libm calls here
(§1 item 2). The `FMOD`/`FDIV` sites are the audit's primary burn-down.

`sqrtf` is NOT an R6 violation: with `-fno-math-errno` the ~46 `sqrtf`
them, and do not resurrect the Quake III reciprocal-sqrt bit-hack — it was
tried here and was a pessimisation (VFPv2 has no `VRSQRTE`);
`fast_invsqrtf` is `1.0f/sqrtf(x)` by policy (`new3d.h`).

### R10 — Build flags follow the devkitPro baseline and are verified

`Makefile.3ds` carries:

```makefile
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
```

plus `-O2` and `-fno-math-errno` in the same `CFLAGS` block. These MUST reach the
compile and link commands; the gate checks the Makefile text and the audit
phase verifies effective flags against the installed compiler
(`arm-none-eabi-gcc -Q --target-help`), not from this file.

- Keep `-mtp=soft`: thread-pointer runtime-helper access
  (`__aeabi_read_tp`), unrelated to the float ABI. Never remove it as a
  "float optimization".
- No explicit `-mfpu` is set; devkitARM's armv6k default is VFPv2. Verify,
  don't assume.
- `-fno-math-errno` is what lets `sqrtf` lower to `vsqrt.f32` without errno
  bookkeeping. Code must not depend on math functions setting `errno`.
- **Banned: `-ffast-math`, `-Ofast`, `-fsingle-precision-constant`.** The
  last one would retype every unsuffixed literal in a tree written against
  default double literals — a fidelity change dressed as a cleanup.
- Optimization level changes are a measured decision with a capture.

---

## 3b. TEMPERATURE-INDEPENDENT rules (apply in COLD paths too)

### T1 — Solve, don't search

Do not iterate toward a value that has a closed form. If the condition is
linear (or otherwise directly invertible) in the unknown, invert it. A
search where a solution exists is harder to read, approximate, and hides
its termination condition in a step size.

### T2 — No float comparison in a LOOP CONDITION, at any temperature

`while (x > limit) x -= step;` is a termination hazard: float accumulation
decides the iteration count. Use an integer iteration count, or solve it
(T1). NARROWER than R3 on purpose — R3 covers decisions inside hot loops;
T2 is only about the condition choosing how many times to run.

### The standing exemption for BOUNDED NORMALISATION — pin it, do not fix it

Angle/hue wraps of the shape `while (d > 360.0f) d -= 360.0f;` have a
closed form (`fmod`) and read as T1/T2 violations, but the input is already
near range (one or two iterations), and in ported gameplay math a closed
form is **not bit-identical to repeated subtraction** — a ULP shift moves
gameplay outcomes. Pin them `@vfp-exempt T1`/`@vfp-exempt T2` and move on.
The rules are for code being WRITTEN, not a licence to rewrite ported math
that already works.

---

## 4. SHOULD rules

- **R7** — Division and sqrt: VFPv2 has hardware `vdiv`/`vsqrt`. Prefer
  reciprocal-once outside the loop over per-element divides. Do not table
  them.
- **R8** — Fixed-point domains must not implicitly promote back to float
  mid-loop. No fixed-point domains exist in the tree today; rule is for
  future audio/timer work.
- **R9** — Stay inside the 32-S register file. Doubles and long live ranges
  force spills. Review-only until a capture exists.
- **R11 — INTEGER division or modulo by a RUNTIME value in a hot loop.**
  No integer divide on this core; runtime `%`/`/` are `__aeabi_idivmod`
  calls with a spill barrier. A compile-time-constant divisor is not a
  finding. `Random_Range` (`math/new3d.cpp`) used to be the pervasive hit;
  it now takes the remainder through a float quotient under a pinned
  exemption. The remaining candidates are frozen in
  `tools/perf/contracts/r11_candidates_baseline.txt`.
  `((x % n) + n) % n` is two helper calls; where the value is provably
  within one period, `if (v < 0) v += n; else if (v >= n) v -= n;` is an
  exact identity — prove the bound per site. Screen:
  `python3 tools/perf/audit_r11_idiv.py` — a SCREEN, NOT A PROOF; a hit is
  a candidate, a clean run means "nothing obvious".

---

## 5. Exemptions

Inline only, this grammar, no paraphrases:

```
/* @vfp-exempt R<id>[,R<id>...] — <reason>. measured <cost-or-n/a>. Verified <YYYY-MM-DD>. */
```

An exemption records a reviewed reason to preserve a site (pixels, hit
tests, rounding, asset output, measured tradeoff). It is not a TODO. Do not
strip pins to "clean up" a file. Do not add hot-only pins to cold code.

Standing exemptions: `tools/perf/contracts/vfp_hotpath.md` §4
(E-LUT-1/2 fast trig range reduction, E-LUT-3 table init, E-LUT-4
fast_invsqrtf, E-TITLE-1 cold title-screen trig).

**Baseline ≠ exemption.** The baseline files are tracked adoption debt with
a ratchet (shrink only); exemptions are reviewed decisions. Do not launder
a baseline entry into an exemption without the review.

---

## 6. What prior perf work established — do not reopen


| Work | Where | Do not undo |
|---|---|---|
| `fast_sinf`/`fast_cosf` LUT, floorf-free range reduction, inlined | `math/new3d.h`, `math/new3d.cpp` | no `floorf`, no `__builtin_floorf`, no libm restore |
| Quake III invsqrt removed | `math/new3d.h` | VFPv2 has no `VRSQRTE`; the bit-hack was a measured pessimisation |
| ~46 `sqrtf` sites → bare `vsqrt.f32` | tree-wide via `-fno-math-errno` | do not table or hack sqrt |
| hunk allocator (two-tag bump, 8 MB) | `util/hunk_alloc.cpp` | bulk-free on level change; keep alignment |
| GPU lighting shader | `-DGPU_LIGHTING` in `Makefile.3ds`, `forsaken_3ds/shaders/` | replaces CPU `XLight1Group` per-vertex loop |
| Stereo memo instead of display-list replay (right eye resubmits the left eye's converted vertices); rear camera off | `rendering/stereomemo.cpp`, `RenderCurrentCameraInStereo` and the rear-camera guard in `game/oct2.cpp` | stereo still traverses the scene per eye; the memo only saves the vertex conversion |
| Framebuffers in VRAM; RGBA4 textures | `platform_init_video` in `main_3ds.cpp`, `rendering/c3d/11_textures.inc` | VRAM budget, not laziness |

**Macro blind spots:** Citro3D macros (e.g. angle converters) can hide
double arithmetic through expansion, and constant folding can remove an
operation entirely. A text scan clears neither — recheck installed headers
and generated code before declaring the binary clear.

---

## 7. Explicit non-rules

Do **not** report:

- An integer loop counter driving float arithmetic in the body.
- Mixed int and float in the same *function* when the hot loop stays in one
  domain.
- Ordinary float arithmetic in COLD PATH as a hot-path finding. R1 and §3b
  still apply there.
- Float comparisons outside a loop as R3/T2 findings.
- Hot-only math findings in code that meets none of §2's three criteria.
- `sqrtf`/`vdiv.f32` in hot paths as R6 (that is R7 review territory).
- libctru's FPSCR init being "redundant" with the R1 helper.

Do **not**:

- Measure a New-3DS-boosted run and call it an OG pass.
- Treat a green `.3dsx` as a perf pass. OG clock, looked-at frame.
- Add `#ifdef` renderer forks; backends are separate files
  (`render_c3d.cpp` for 3DS, `render_vulkan.cpp` for PC), chosen by the build.
- Touch `new3d.h`'s LUT as part of a "quick perf pass".

---

## 8. Scope

In scope: every C/C++ source under `forsaken_core/src/` and
`forsaken_3ds/src/` (what `Makefile.3ds` compiles; `gates_vfp.py`
`in_scope_files`). Everything else is out of scope: `forsaken_pc/`,
`tools/`, `tests/`, `scripts/` (Lua), `docs/`, build and romfs staging
directories, data/config directories.

---

## 9. C with classes — PHASE 2 (every translation unit is C++)

Every translation unit is C++ compiled as "C with classes" — the engine since
Cleanup 5, the platform layers and render backends since 2026-11-17
(`docs/CPP_LEDGER.tsv` is the per-module record, including the class
conversion of module state; see "Class conventions" below).
Sources live in `forsaken_core/src` + `forsaken_3ds/src` (+ `forsaken_pc/src`
every `.cpp` in the core and 3DS trees with the language flags below; the PC
platform sources (`forsaken_pc/src`) are not in those trees at all. The
C++ "C with classes" language model — no virtuals, no RTTI, no exceptions,
no project-defined templates, no `std::function`/`std::bind`,
preallocate-in-hot-path, worker stack budgets — is **phase 2**.

**Gates (live now, not on first `.cpp`):**

- `python3 tools/perf/audit_c_with_classes.py` — zero-tolerance language
  screen ported from T2K (`tools/runner/audit_c_with_classes.py`): bans
  `virtual`, `override`, `dynamic_cast`, `typeid`, `throw`/`try`/`catch`,
  `template`, `std::function`/`std::bind`, and the
  `<typeinfo>`/`<exception>`/`<stdexcept>`/`<functional>` includes. Wired
  into `check.sh` as `audit_cxx_class`. Strips comments/strings before
  matching; hits are new code, the fix is to not write the construct —
  there is no baseline file and never should be.
- The numeric gates cover C++ too: `gates_vfp.py` scope is every
  `.c/.h/.cpp/.hpp/.cc/.cxx/.hh` under `forsaken_core/src` and
  `forsaken_3ds/src` minus `EXCLUDE_SRC`. A converted module cannot slip past
  R1–R11 by being a `.cpp`. Findings, baselines, the corpus and exemptions are
  keyed by basename (unique across trees, enforced), so moving a file between
  subdirectories never re-keys a gate.
- The Makefile compiles `.cpp` with the numeric flags above plus
  `-std=gnu++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics`, and
  links with the C++ driver. Banned constructs
  do not merely violate the contract — they do not compile.

**Conversion rules (when a module moves from C to C++):**

- A conversion is a translation, not a rewrite. No reordering of float
  comparisons, no literal retyping (never widen
  `-fsingle-precision-constant`), no replacing pinned macros
  (`FMOD`/`FDIV`/`fast_sinf`/`fast_floorf`), no fixed array → container in
  a per-frame path, no allocation or exception in a hot path.
- Every conversion or cleanup is proven before it merges:
  `tools/verify_identical.sh BASE` builds the base and the change in all four
  configurations (3DS remaster/original, PC default `DEBUG=1` and
  `DEBUG=0`) from clean and compares every object and the linked binary.
  Where `-O2` output differs only by scheduling, `tools/verify_o0.sh`
  recompiles those objects at `-O0`; equal `-O0` objects mean the compiler
  saw the same program. A change whose output legitimately differs is a
  behaviour change: its own labelled commit, its disassembly reviewed, and an
  on-device play test of the affected scenario by the owner (hardware is
  owner-gated). That is the merge gate, not a review opinion.
- No user-defined operators on float-bearing types in phase 1: arithmetic
  and comparisons stay explicit and greppable, so the text-based numeric
  gates keep working and the source keeps saying what it does.
- Watch the C++-specific seams the C rules cannot see: implicit narrowing
  in brace-init, overload resolution silently picking a different
  overload, static-init order for globals with constructors.
- **No `extern "C"`** except at a real C boundary, each with a comment
  saying why: (1) a symbol a C library calls by name — libctru's weak
  `__system_allocateHeaps` override (a mangled name compiles, links, and
  silently loses to the library default); (2) a C library's headers —
  Lua, wrapped once in `scripting/lua_api.h`, never `#include <lua.h>`
  directly. `tools/verify_identical.sh` fails if a library's weak default
  replaces one of our symbols.

**Preferred C++ constructs (use where they apply).** These are the
"classes" half of C with classes that cost nothing at run time; prefer
them over the C idiom they replace, in new and converted code:

- **`constexpr`** for named constants instead of `#define` — typed,
  scoped, visible to the debugger. Keep the literal's exact type and
  suffix (`constexpr float NITROLOSS = 0.08333F;`, never widen to
  `double`); a constant a `diag/` header or a preprocessor `#if` needs
  stays a `#define`.
- **`enum class`** for closed sets of states/kinds instead of integer
  `#define` families — no implicit int conversion, no namespace
  pollution. Give it the underlying type the data already uses
  (`enum class X : u_int8_t`) so struct layout and file/network formats
  do not move; values that are serialized keep their numeric values.
- **`std::array<T, N>`** instead of a raw fixed array where the size
  travels with the array (bounds, `.size()`, value semantics). Same
  layout and no allocation, so it is allowed in hot paths; arrays in
  structs read or written byte-for-byte (level/save files, network
  packets) keep their exact layout — `std::array` preserves it, but
  check `sizeof` and alignment are unchanged.

Every such
replacement is a cleanup and carries the cleanup proof:
`tools/verify_identical.sh` shows identical objects (a `constexpr`
standing in for a `#define`, or an `enum class` with the same underlying
type and values, compiles to the same code).

What the gates still cannot see: per-frame heap growth (violated by
correct shipped design — level/execbuf arrays grow on load) and worker
stack discipline stay review checks. A screen that cries wolf on correct
code is worse than none.

Worker stack budget today: music thread 16 KiB (`threadCreate` in
`MusicStream::init`, `music_3ds.cpp`), main stack 256 KiB (`__stacksize__`
in `main_3ds.cpp`). No recursion in the music thread; size
locals against 16 KiB before adding them — overflow there is silent
corruption in the audio path.

### Class conventions (module state)

Since the 2026-11 class conversion, file-scope globals of a module move into a
small class. The record is `docs/CPP_LEDGER.tsv` (`phase2_classes`: the commit
and class name, tagged "(full)" or "(private part)", or `todo`). The shape is
the same everywhere; keep new code to it:

- **Private data, default member initialisers, no constructors.** State is
  `private:` with `= value` initialisers, so there is no static-init-order
  code and no destructor. Example: `CountdownClock` in
  `rendering/screenpolys.h` (`float Countdown_Float = 3000.0F;`, ...). The
  tree has no user constructors except `FileReader`, no destructors and no
  operators.
- **One shared instance per module.** Either a public, intent-named global
  handle declared `extern` in the header (`Primaries` in `game/primary.h`,
  `Countdown` in `rendering/screenpolys.h`, `EnemyState`) or a file-local
  `g_*` instance when only that file uses it (`g_music` in
  `forsaken_3ds/src/audio/music_3ds.cpp`, `g_visi` in `world/visi.cpp`).
- **Intent-named inline members.** Other files get members named for what the
  caller wants, not for the field: `Primaries.general_ammo()`,
  `Countdown.switch_off()`, `Countdown.rearm()`. Each is
  `[[gnu::always_inline]]` (or defined in the class body for one-liners) so a
  call site compiles to the same load or store as the global access did.
- **Old free functions stay as one-line forwarders.** `void InitPrimBulls( void )
  { Primaries.init(); }` (`game/primary.cpp`), `Enemy_Load` forwarding to
  `EnemyState.restore` (`game/enemies.cpp`). Hot members are declared
  `[[gnu::always_inline]] inline` and defined in the .cpp, so a forwarder
  keeps the original body with no `this` pointer and no added call.
- **Pools stay global arrays; the class owns the state around them.**
  `PrimBulls[]` and `PrimaryWeaponAttribs[]` remain global next to
  `PrimaryWeapons`. Do not move a per-frame pool into a container or an
  allocation (§9 conversion rules).
- **Settings and debug toggles are plain structs**, public fields, no
  methods, one global instance: `CheatFlags` (`CheatState`, `game/oct2.h`),
  `AudioOpts` (`audio/sfx.h`), `VideoOpts` (`rendering/render.h`), `HudOpts`
  and `MsgColours` (`ui/title.h`), `DebugViews` (`game/debugview.h`), `NetCfg`
  (`net/networking.h`). Field addresses are taken by the menu and config
  tables, so the field types do not change.
- **Module-private state lives in an anonymous namespace** (`world/visi.cpp`,
  `data/file.cpp`, `util/hunk_alloc.cpp`), not in file-scope `static`
  globals.
- **Class header comment block.** The comment above the class lists the state
  it owns and which functions use it (see `PrimaryWeapons` in
  `game/primary.h`); update it with the class.
- **Arrays stay raw.** `std::array` is allowed (§ "Preferred C++ constructs")
  but nothing in the tree uses it; fixed arrays, including the pools above,
  keep their C declarations.

Proof is the cleanup proof above: `tools/verify_identical.sh` compares every
object's instructions and relocations, and where a change deliberately moves
code (a handler or a member that is not always-inlined) the function's
instruction count and call targets are compared before and after, as
green (its gates key on basenames). Device checks happen outside the tree;
nothing in the repo exists to serve them (§10 P6).

---

## 10. 3DS platform requirements

Enforcement: review and hardware validation; the math scripts do not check
P1–P6. Correctness requirements apply in cold paths too.

### P1 — Application lifecycle, sleep, and resume

- The main loop services `aptMainLoop()` every iteration (`main` loop, `game/main.cpp`) and
  exits when it returns false. Do not replace it with an unconditional loop
  or block it on a worker.
- No custom `aptHook` exists today; suspend/resume is libctru default. If
  gameplay must not advance by wall-clock time spent suspended, rebase the
  frame timer on resume under the existing pause policy before adding
  anything that makes that matter.
- Teardown at the end of `main` (`game/main.cpp`) releases acquired
  resources in dependency order: lua → network → music (thread joined in
  `MusicStream::shutdown`, `music_3ds.cpp`) → sound → platform
  (`platform_shutdown`, `main_3ds.cpp`). Initialization failures release
  only what succeeded. Keep that order.

### P2 — Citro3D frame and state ownership

- Draw only after a successful `C3D_FrameBegin`; pair each begin with one
  `C3D_FrameEnd` (`FSBeginScene` / `render_init`, `rendering/c3d/07_scene.inc`). Preserve both-eye target and
  slider behavior. Gameplay updates once per simulation step, not per eye.
- Rendering state has one owner: the main thread. The music thread never
  touches GPU state. Do not move GPU calls between threads casually.

### P3 — GPU completion, cache visibility, and frame pacing

- Keep submitted buffers/textures valid until the GPU is done; put the
  completion boundary **before** CPU reuse. Current path: Citro3D waits
  for its previous queue in `C3D_FrameBegin`, `C3D_FrameEnd(0)` flushes
  linear memory (`rendering/c3d/07_scene.inc`). Preserve unless an alternative is
  measured.
- The main loop is not vsync-capped (`C3D_FrameEnd(0)`, no VBlank wait);
  `CalculateFramelag` busy-waits only on zero-tick frames
  (the `timer_run` loop in `CalculateFramelag`, `oct2.cpp`). Do not add redundant VBlank waits or cache flushes
  around the managed path without identifying the need; measure CPU prep,
  GPU work, and waiting separately.

### P4 — Worker synchronization and shutdown

- The music worker is guarded by a `LightLock`
  (the `lock` member of `MusicStream`, `music_3ds.cpp`), joined before teardown, 25 ms poll
  (`svcSleepThread` in `MusicStream::thread_entry`). `volatile` alone is not
  synchronization. New workers
  need: R1 helper, documented ownership, joinable lifetime, stack sized
  against its role. Do not add threads as an unmeasured performance fix.
- The optional updater worker lives inside the pinned library
  (`forsaken_3ds/third_party/3ds-updater`, a git submodule): it owns a
  `LightLock`, a 4 MiB SOC buffer, the SD writes, and the install state.
  `update_release()` (`forsaken_core/src/ui/update.cpp`) joins it and gives the
  memory back **before every level load** (`ChangeLevel()`, `game/oct2.cpp`)
  and before ENet takes SOC (`platform_net_acquire()`, `net/net_3ds.cpp`);
  `update_shutdown()` joins it before networking is torn down
  (`CleanUpAndPostQuit()`, `game/main.cpp`). The buffer is the difference
  between a title screen and a level that aborts on an exhausted main heap
  (the mdk-sdl run that shipped this rule ran out of heap in LEVEL4/LEVEL7
  with 4.4 MB resident). The release is idempotent, and the updater stays down
  for the rest of the session once released: one check per boot.
- The updater never opens a menu by itself. It leaves a line at the bottom of
  the top screen (`UpdateOfferLine()`, `ui/title.cpp`) in the HUD's 4x5 font
  and HUD colour, and the Y button opens `MENU_NEW_Update` from the title's
  start menu only (`UpdateOfferKeyCheck()`). Y is a **side channel**
  (`platform_update_key_pressed()`, `platform.h`), never a key event: a Y in
  the menu input stream would be a letter search (`CursorSearch`), a key
  rebind, or text typed into a field. The Y edge is recomputed every poll and
  cleared while an overlay owns the input.

### P5 — RomFS, SD access, and streaming

- Game data is the embedded romfs (`romfsInit`, then `chdir("romfs:/")`,
  in `platform_init`, `main_3ds.cpp`); there is no SD fallback. Writable
  saves stay on the SD path (`sdmc:/3ds/forsaken/savegame`). Check
  open/read results; distinguish a complete asset from a short read.
- **No blocking SD I/O in the frame loop.** Each trace write is 5–10 ms;
  assets; stream large data with a bounded budget.

### P6 — Evidence for changes to platform paths

| Area changed | Required evidence |
|---|---|
| Build or math | Clean build commands, tool/library versions, `tools/verify_identical.sh` result, relevant disassembly for any object that differs |
| Rendering or sync | Busy-scene pacing, both-eye/slider behavior, buffer reuse under load, clean teardown |
| Lifecycle or workers | HOME return, lid sleep/wake, repeated pause/resume, clean exit, no stuck waits or duplicate workers |
| Filesystem or streaming | Packaged assets in each shipped format, missing/read-error handling, streaming under load |

Record hardware, scene/workload, clock/cache settings, build revision, and
stereoscopic mode. If original hardware is unavailable, state the gap; do
not claim it passed. A documentation-only revision is not a performance
pass.

---

## 11. References and revision record

1. ARM11 MPCore TRM (DDI 0360F), §19.11 / Table 19-16.
2. VFP11 TRM (DDI 0274H), register organization, numerical modes.
3. devkitPro application Makefile template (ARCH baseline).
4. GCC ARM options (`-mtp`, `-mfpu`); GCC optimization options
   (`-fno-math-errno`, `-ffast-math`).
5. libctru `syscalls.c` `initThreadVars()` (FZ/DN init — verify linked
   version), `apt.c` (`aptMainLoop`).
6. Citro3D `renderqueue.c` (frame sync, queue completion, cache flush).
7. T2K `AGENTS.md` rev 2026-10-14/amended 2026-10-19 — contract shape and
   rule lineage; T2K's project-frozen waiver does **not** apply here.
   allocator), `docs/notes/3DS_PORT_NOTES.md` (memory history), `new3d.h` header
   comments (LUT rationale).

### Changes

- 2026-11-17: Removed everything that served the external measurement
  harness (`forsaken-harness`): the ATM console-maintenance runbook, §10b
  (autonomous netload/ATM profiling loop), the `FIDELITY_DUMP` A/B merge gate
  and the `diag/` C boundary. The tree is the game players play; profiling
  happens off-tree. Proof of a change is `tools/verify_identical.sh` (+
  `verify_o0.sh`) and, for a real behaviour change, an owner play test.
- 2026-11-17: §9 describes the converted engine and the three source
  trees; gate keys are basenames. Added the preferred C++ constructs
  (`constexpr`, `enum class`, `std::array`) with the C-boundary rule and
  the cleanup proof (`tools/verify_identical.sh`, `tools/verify_o0.sh`).
- 2026-10-26: §9 C-with-classes moved from "commitment" to "scaffolding
  live": T2K's `audit_c_with_classes.py` ported to `tools/perf/` and wired
  into `check.sh` (`audit_cxx_class`); `gates_vfp.py` scope widened to the
  C++ extensions so R1–R11 cover converted modules; `Makefile.3ds` compiles
  root-level `.cpp` with `-std=gnu++17 -fno-exceptions -fno-rtti` and links
  with the C++ driver when C++ objects exist; conversion rules added
  (translation-not-rewrite, per-module fidelity A/B merge gate). Build-flag
  stamp added to `Makefile.3ds` so `-D` changes force a full rebuild
  (three stale-object incidents this session).
- 2026-10-25: contract adopted from T2K's shape and re-derived for Forsaken.
  Hot corpus is a provisional static seed (no capture yet). R6 extended to
  `floorf`/`ceilf`/`fmod` (this tree's libm debt). R1 recorded as an open
  gap (no FPSCR code). Adoption-debt baseline ratchet introduced. §9 C-with-
  classes deferred to phase 2. Tooling ported to `tools/perf/`.
