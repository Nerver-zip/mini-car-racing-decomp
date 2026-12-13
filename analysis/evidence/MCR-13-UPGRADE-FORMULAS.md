---
title: "MCR-13 engine, tire and armor upgrade formulas (FUN_0040d440)"
summary: "Instruction-level recovery of the engine/tire/armor upgrade arithmetic in FUN_0040d440 from the SHA-256-pinned Asphalt Duell executable, with the native comparison, the one fidelity fix, exhaustive golden tests for garage levels 0-5 over 8 models, and the unresolved caller mappings."
category: evidence
status: current
tags:
  - evidence
  - mcr-13
  - upgrades
  - physics
  - x86
---

# MCR-13 upgrade formulas (`FUN_0040d440`)

Pinned executable: `original/asphalt-duell/AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
(verified with `sha256sum` and by REA `open_binary`). Routine: VA `0x40d440`,
RVA `0xd440`, 888 bytes, `__thiscall`, four stack arguments (`ret 0x10`).

Method: REA `open_binary` succeeded on the pinned file, but every analysis
provider that could disassemble or decompile was unavailable in this session.
The Ghidra provider failed with `runtime_unavailable`: the JVM aborts with
"Could not determine current working directory" (`/usr/lib/jvm/java-27-openjdk`),
and Hopper, IDA and Kuna are not configured. Instructions were therefore read
with GNU `objdump 2.47` (`-M intel`) directly from the pinned file, and every
statement below comes from those bytes. No REA pseudocode was used. Constants
were read from `.rdata`/`.data` with a short PE section parser
(`analysis/scripts/mcr13_upgrade_vectors.py`). Debugger or runtime evidence was
not collected.

## Observed in the x86 bytes

Labels: **observed** = read from bytes or a captured run; **inferred** = follows
from observed code but was not run; **unverified** = not established.

### Arguments and arithmetic

| Piece | Instructions | Observed behaviour |
| --- | --- | --- |
| Armor (`arg1` = `[ebp+8]`) | `0x40d633..0x40d64f` | `edi = [esi+0x904] + 20*arg1`; stored to `+0x904`, copied to `+0x908` at `0x40d6a2`. No loop. |
| Initial armor health | `0x407dde..0x407de8` | `+0x904 = 20*table[+0x18]` (`armor_units`), observed before the call. |
| Tire (`arg2` = `[ebp+0xc]`) | `0x40d67a..0x40d694` | `arg2` iterations of `accel(+0x868, float) *= 1.23f` (`ds:0x45c560`, `fmul DWORD`). |
| Engine (`arg3` = `[ebp+0x10]`) | `0x40d651..0x40d678` | `arg3` iterations of `top(+0x848, double) *= 1.1699999570846558` (`ds:0x45c568`, `fmul QWORD`) and `accel *= 0.85f` (`ds:0x45c564`, `fmul DWORD`). The top-speed step runs before the accel step in each iteration. |
| Engine before tire | `0x40d651` before `0x40d67a` | Engine loop runs first, then tire loop. |
| Armor level, `arg4` = `[ebp+0x14]` | `0x40d4e2` | Stored to `+0xac0` only; not used in any arithmetic here. |

The loops are repeated `fmul` (no `pow`). Each loop body does `fld`, `fmul`,
`fstp` with the stored width. The stored width is the step's rounding point:
`QWORD` for top speed (double), `DWORD` for accel (float). Each product is
therefore a single IEEE double or float multiplication. Levels below zero do
nothing (`jle`).

### Upstream and theme-dependent branch

- `0x40d480..0x40d4d3`: when `[ecx+0x3f6c] == 5` (course theme value copied
  to `+0xa10`), the code divides `+0x848` by 2.0, `+0x850` by 3.0, `+0x858` by
  4.0 and `+0x860` by 4.0 (`ds:0x45c3f0`, `0x45c570`, `0x45c400`). This runs
  before the upgrade loops. Recorded as **observed**, not modelled natively.
- `0x40d4ef..0x40d500` and `0x40d50a..0x40d52a` place the car offset; not an
  upgrade step.

### Initialization sources

- `0x407d98..0x407db5`: `+0x848 = (double)table[+0x00]`,
  `+0x850 = (double)table[+0x08]`, `+0x858 = (double)table[+0x0c]`,
  `+0x868 = table[+0x04]` bit pattern. **Observed.**
- `0x407ca0` setter, called at `0x41fc73` with `push 0x78` (120): sets
  `+0x8b8 = 120`, the integer divisor used by the solver. **Observed.**

### Nominal-speed solver (`0x40d6ae..0x40d772`)

- `0x40d6ae`: `fld QWORD ds:0x45c558` (0.3490658700466156) then
  `call 0x452750` (sin via `0x45276d`). The result is stored with
  `fstp DWORD` at `0x40d6bf`, so the sine is rounded to float:
  `0x3eaf1d44` = 0.3420201539993286. The unrounded double sine is
  0.3420201617885141. **Observed.**
- `0x44d750`: returns `ds:0x45d9a4` (0.6f, mass) unless `[ecx+0x3f6c] == 5`, in
  which case `ds:0x45c4ec` (0.2f). `0x44d770` returns `ds:0x45c384` (5.0f,
  gravity). **Observed.**
- `A = float(sin) * mass * gravity` (`fmul DWORD` chain, `fstp QWORD` at
  `0x40d6d8`). Solver: `fild [+0x8b8]` (120), 400 iterations, `v` starts at 0.
  Each iteration computes `v = (v - (k_drag*v*v*v + k_roll)/120) + (A + top)/120`,
  with `k_drag = +0x850`, `k_roll = +0x858`, `top = +0x848`, storing the double
  `v` into `+0x730`. The product order is `((k*v)*v)*v`. **Observed.**
- Output: `float(v) * 1.05f` stored as float at `+0xaa8` (`0x40d75b..0x40d772`).
  **Observed.**
- Physics readers of `+0x730`: at `0x40874a` the speed slot is recomputed as
  `sqrt(+0x738^2 + +0x740^2)` (call `0x4528b0`) before its readers in the same
  routine. The double `v` from the solver is therefore overwritten before use on
  that path. **Observed**; the consequence for the first update is **inferred**
  only.

### Constants (all read from the pinned file)

| Name | VA | Type | Value |
| --- | --- | --- | --- |
| engine top | `0x45c568` | double | `0x3ff2b851e0000000` = 1.1699999570846558 (= `(double)1.17f`) |
| engine accel | `0x45c564` | float | `0x3f59999a` = 0.85f |
| tire accel | `0x45c560` | float | `0x3f9d70a4` = 1.23f |
| mass | `0x45d9a4` | float | `0x3f19999a` = 0.6f (theme != 5) |
| gravity | `0x45c384` | float | 5.0f |
| nominal scale | `0x45c550` | float | `0x3f866666` = 1.05f |
| sin argument | `0x45c558` | double | 0.3490658700466156 |
| divisor | setter `0x407ca0` | int | 120 |

### Per-model table (VA `0x46c8b0`, 8 x 28 bytes)

Used fields: `+0x00` drive/top (float), `+0x04` accel (float), `+0x08` drag,
`+0x0c` roll, `+0x18` armor (int32). Values match
`include/mcr/simulation/vehicle_attributes.hpp` and the generator output.
Model 0 (Micro): top 5.0, accel 9.0, armor 3; model 2 (Streetcruiser): top 1.7,
accel 8.0, armor 4.

### Garage caps (native source, original not re-checked here)

`garage_maximum_level = 5` (`include/mcr/app/frontend_garage.hpp:35`). The motor,
armor and tire ladders each have five prices (`src/app/frontend_garage.cpp`),
and `item_price` returns nothing at `level >= 5`. The valid domain is levels
0..5. **Native observed;** the original garage price and cap bytes were not
re-read in this session (**unverified**).

## Captured evidence (unchanged)

`analysis/evidence/FUN-MODE-RULE-STATIC.md`, section "Original purchased upgrades
and Jumpjet startup": original run `20261206T190810Z-1924040`, one level each of
motor, tire and armor on the first (model 0) car. Tick 504 values: `+0x848 =
5.849999785423279` (double), `+0x868 = 9.409500122070312` (float),
`+0x904 = 80`. The generator reproduces all three exactly (anchor test in
`tests/simulation/original_upgrade_formula_test.cpp`).

## Native comparison

| Item | Native (`src/simulation/original_physics.cpp`, `vehicle_attributes.cpp`) | Original | Result |
| --- | --- | --- | --- |
| Engine top scaling | `top *= 1.1699999570846558` loop | same, double | match |
| Engine accel scaling | `base_accel *= 0.8500000238418579F` loop | same, float | match |
| Tire accel scaling | `base_accel *= 1.2300000190734863F` loop | same, float | match |
| Loop order | engine loop, then tire loop | same | match |
| Negative levels | loop count `<= 0` does nothing | `jle` | match |
| Armor health | `(armor_units + armor)*20` (int) | `20*armor_units + 20*arg1` | match (int32 for in-range values) |
| Solver structure and order | 400 iterations, `(k*v*v*v + roll)/120`, `(A+top)/120` | same | match |
| Final scale | `float(v) * 1.05F` | `float(v) * 1.05f` | match |
| **Slope sine** | `kSlopeSin = 0.34202015403399137` (double), comment claimed `sin(0.3490658700466156)` | `float(sin(0x45c558)) = 0.3420201539993286` | **divergence in value**, fixed |
| Slope product | `(kSlopeSin * mass) * gravity` | `(float_sin * mass) * gravity` | same order; fixed input |
| Pow/powf | not used | not used | match |

### Fix applied

`compute_nominal_speed` now uses `std::bit_cast<float>(0x3eaf1d44U)` as the slope
factor, matching the `fstp DWORD` rounding at `0x40d6bf`. The old double constant
was not `sin` of its stated argument: the libm value of `sin(0.3490658700466156)`
is 0.3420201617885141, and the old constant differs from the float by 3.5e-11.

Effect: the solver's double `v` changes by about 1e-10 relative. Its float output
is bit-identical for all 288 model x engine x tire combinations (8 models, levels
0..5 for engine and tire) and for stock setups. The new test passes and the
existing `nominal_speed` expectations are unchanged.

### Not changed (observed, out of scope or unresolved)

1. **Theme-5 branch** (`[ecx+0x3f6c] == 5`): divides top/drag/roll/accel
   by 2/3/4/4 before upgrades and uses mass 0.2f in the solver. The native
   `from_model_index` has no course-theme input. The existing note records that
   no A-G battery course has this theme (course 4 is theme 4). **Unverified** for
   any other course.
2. **Second caller pushes three arguments.** `FUN_00422290` calls `0x40d440` at
   `0x4229a0` with three pushes (`rec+0x14`, `rec+0x1c`, `rec+0x20`), but the callee
   returns with `ret 0x10`. The fourth slot is whatever sits in the caller's frame.
   It is stored to `+0xac0` only, so the arithmetic is unaffected. The stack
   imbalance after the call is **observed and unresolved**.
3. **Caller-to-garage mapping.** The arithmetic fixes the roles of the stack
   arguments: arg1 armor, arg2 tire, arg3 engine. The caller descriptor fields
   (`0x41fce0` pushes `[esi-8]+ecx`, `[esi]`, `[esi+4]`, old `eax`; `0x422290`
   pushes `rec+0x14/0x1c/0x20`) are mapped to garage motor/tire/armor only by
   inference. The one captured purchase (1/1/1) cannot separate the roles. The
   native `fun_vehicle_parameters` maps `motor`, `tires`, `armor` to engine, tire,
   armor. **Unverified** for distinct levels.
4. **Health readers** at `0x40ab13`, `0x40b7ef`, `0x40c840` and others were not
   traced into HUD or damage code. **Unverified** beyond the stored value.
5. **x87 precision.** The CRT sine wrapper compares the control word to `0x27f`
   (`0x45276d`), which implies double-precision (53-bit) control. The arithmetic
   here assumes that default. **Inferred.**

## Runtime parity: purchased levels (2026-12-07)

Method. `analysis/qa_harness/fun_upgrade_runtime.py` drives canonical
`AsphaltDuell.exe` (SHA-256 `75df2508...`) on the isolated headless runner (host
`DISPLAY`/`WAYLAND_DISPLAY` unset, runner Xvfb only). The route is the Fun Capture
the Flag menu route of `fun_ctf_route_driver.py` with the Fun options money set to
high, then the vehicle selector (`>` at `528,368` per model step), the
championship garage (motor `203,193`, tire `184,106`, armor `330,97`; each click
buys the next level, observed in the original garage ladder route), and the course
selector. It is a batch run with no driving input, stopped at coordinator tick 520.
The levels are bought by the original game. The shim writes nothing except a
read-only snapshot: `FUN_UPGRADE_TRACE=1` (added this session, research-only, off
by default) writes `fun_upgrade_car.bin`, car bytes `0x700..0xb0f`, at post-update
tick 504. `analysis/qa_harness/upgrade_runtime_compare.py` compares the snapshot
with `OriginalVehicleParameters::from_model_index(model, motor, tire, armor)`
through `analysis/qa_harness/upgrade_native_dump.cpp`.

| Run (manifest in ignored `analysis/raw/qa-harness/<run>/`) | Model | Motor/Tire/Armor | Top `+0x848` | Accel `+0x868` | Max health `+0x904` | Nominal `+0xaa8` | Bits vs native |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `mcr13-upgrade-m0-111-control` | 0 | 1/1/1 | `4017666658000000` | `41168d50` | 80 | `401678b2` | all six equal |
| `mcr13-upgrade-m0-222` | 0 | 2/2/2 | `401b60c479f3b650` | `411d66f1` | 100 | `401d8a15` | all six equal |
| `mcr13-upgrade-m0-333-gap4` | 0 | 3/3/3 | `40200420faed03ec` | `4124905e` | 120 | `402513b7` | all six equal |
| `mcr13-upgrade-m0-555` | 0 | 5/5/5 | `4025ecaa7b2d5dbb` | `4133e145` | 160 | `4035a30e` | all six equal |
| `mcr13-upgrade-m0-235` | 0 | 2/3/5 | `401b60c479f3b650` | `41419ac7` | 160 | `401d8a15` | all six equal |
| `mcr13-upgrade-m2-523` | 2 | 5/2/3 | `400dd139d445cddd` | `40abd921` | 140 | `40720cb4` | all six equal |
| `mcr13-upgrade-m1-412` | 1 | 4/1/2 | `400d884f33b197be` | `40b4ce69` | 100 | `404630ed` | all six equal |
| `mcr13-upgrade-m3-143` | 3 | 1/4/3 | `400ee353dd4fdf40` | `41ca55f8` | 160 | `402c8319` | all six equal |
| `mcr13-upgrade-m5-324` | 5 | 3/2/4 | `40166c2e2c189f17` | `4114a857` | 160 | `406762f5` | all six equal |
| `mcr13-upgrade-m7-531` | 7 | 5/3/1 | `4020a9a045a073a4` | `41041bb8` | 100 | `408f08df` | all six equal |
| `mcr13-upgrade-m4-241` | 4 | 2/4/1 | `40106d42af923a30` | `419ec17d` | 120 | `403ec3a8` | all six equal |
| `mcr13-upgrade-m6-413` | 6 | 4/1/3 | `401afbe58885e731` | `40e20204` | 140 | `4079721a` | all six equal |

Drag `+0x850` and roll `+0x858` (double) also equal native in every run. The
1/1/1 row reproduces the captured anchor. The asset-free regression values are in
`tests/simulation/original_upgrade_formula_test.cpp` (`test_runtime_rows`, 14 rows: the twelve
rows above and the two Time Trial rows below).

Level 4 is now covered for each category (motor 4 on model 1, tire 4 on model 3,
armor 4 on model 5), and models 1 to 7 are covered with distinct levels (models 4
and 6 added 2026-12-07). Every captured run reads `+0xac0 = 1`, whatever the armor
level, so that field is not the armor level; the armor effect is visible in max
health (`20 * units + 20 * armor`), which matches in every row.

Profile note (2026-12-07). The first model 4 attempt
(`mcr13-upgrade-m4-241-polluted-profile`) started on the two-driver Deathmatch
profile that an earlier purchase pilot had left in the isolated prefix (its
backup hash `828fed2a...`). The single-player CTF route did not reach the race
(runner timeout, no snapshot). The clean prefix profile (`4cf7647c...`, the backup
used by the model 5 run) was restored by hash and the run repeated with the same
levels; that repeat is the row above. Inferred, not observed: the drivers back up
and restore whatever profile they find, so one earlier run must have ended without
its restore. The run that caused it was not identified.

### Time Trial (2026-12-07)

`fun_upgrade_runtime.py --time-trial --model M` drives the Time Trial route
(intro skip, Player, driver picker, single-player setup choice 2, vehicle
selector, course 0, start) with no garage clicks. The Time Trial selector shows
no garage price (`---`, [FRONTEND-GARAGE-ROUTES.md](FRONTEND-GARAGE-ROUTES.md)),
so no purchase is possible there. Observed (run `shim.log` race entered,
`fun_state` race type 1, course 0):

| Run | Requested model | Observed car (all six fields compared with native `from_model_index`) | Status |
| --- | --- | --- | --- |
| `mcr13-upgrade-tt-m3` | 3 | native model 3 at `(3,2,2,0)` on all six fields (`top 401211c956590c17`, `accel 41635bd0`, health 100, nominal `40342349`, drag and roll equal). No other model matches. | observed; golden row in the test |
| `mcr13-upgrade-tt-m5` | 5 | native model 4 at `(4,2,2,0)` on all six fields (`top 40106d42af923a30`, `accel 4151de99`, health 100, nominal `403ec3a8`). No native model 5 match. | observed as model 4; golden row in the test |
| `mcr13-upgrade-tt-m5b` | 5 | no race entered before the runner timeout (5 s click gap) | `no_snapshot`, not used |

`upgrade_runtime_compare.py` previously compared these snapshots with the
requested zero levels and reported them as mismatches. That was a comparison
error, not a native error. For Time Trial it now matches the snapshot against
all eight models at engine 2, tire 2, armor 0 and reports the matching model.
A zero-level native row does not match the Time Trial snapshot (for example
model 3 native `(3,0,0,0)` top `400a666660000000`).

The Time Trial car therefore carries **engine 2 and tire 2 with armor 0**.
**Observed:** that loadout in two Time Trial runs with the same restored profile.
**Unverified:** whether it is a fixed Time Trial loadout or the profile's stored
car state, because the profile was the same in every run and the profile content
was not decoded. **Inferred:** the model 4 in `tt-m5` is a lost vehicle-selector
step (one fewer than requested); the run did not record the selector state, so the
cause is not observed.

Process notes: the Time Trial route is timing-sensitive. A 5-second click gap
stalled before the race in `mcr13-upgrade-tt-m5b`; the 4-second gap used by the
captured runs succeeded.

Observed (runtime) consequences:

- **Role mapping at distinct levels is confirmed for motor, tire and armor.** In
  the 2/3/5 run top speed equals the 2/2/2 value (motor only), max health equals the
  5-armor value (`20 * (armor_units + 5)`), and acceleration matches the native
  tire-dependent value. A swap of the arguments would change these values. This
  closes limitation 3 below for the three categories.
- **Non-model-0 car.** The model-2 run (5/2/3) matches native model 2 bit-for-bit
  on every field, including its nominal speed and drag.
- **`+0xac0` is not the garage armor level.** The snapshot reads `1` in every run,
  including the 5-armor runs. The fourth stack argument at the call site is
  therefore not the armor level. The native port does not store this field and the
  arithmetic is unaffected. **Unresolved mismatch**, recorded in limitation 2.
- **Solver output `+0x730` reads `0.0` at tick 504** (not compared). The
  first-update path overwrites the speed slot, as noted above.

Process notes (observed):

- Control run 1 (1/1/1) without the money setting showed 200 credits in the
  garage, and the purchases failed with "Not enough money!". With the Fun options
  money set to high the same route captured the 1/1/1 values.
- The 3/3/3 run with a 3 s garage click gap stalled on the main menu and hit the
  runner timeout (`analysis/raw/runtime-traces/mcr03/followup/20261207T170204Z-3556137`).
  The same level set with a 4 s gap captured. Money was not the cause: the price
  ladders put 3/3/3 at about 34,500 credits. The cause is attributed to input timing.
  Not proven.
- Tire upgrades are bought with one click per level for all four tires together.

Reproduce (run from the repository root, with the isolated runner passing its smoke test):

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_upgrade_runtime.py --name mcr13-upgrade-m0-222 --model 0 --motor 2 --tires 2 --armor 2
python3 analysis/qa_harness/upgrade_runtime_compare.py mcr13-upgrade-m0-222
```

## Tests

- `tests/simulation/original_upgrade_formula_test.cpp` (new; registered in `CMakeLists.txt`
  as `original-upgrade-formula`). 144 golden rows (8 models x engine/tire/armor x
  levels 0..5, other categories at 0) carry the top, accel, health and nominal bit
  patterns. A reference re-implementation then checks all 1728 engine x tire x
  armor combinations for 8 models bit for bit, and the captured 1/1/1 anchor is
  checked. The test does not need the original game.
- Golden generator: `python3 analysis/scripts/mcr13_upgrade_vectors.py` (reads the
  pinned executable, refuses any other SHA-256, prints the C++ rows). Output lines
  sit in the test between `kGolden{{` and `}};`.

## Reproduce

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x40d440 --stop-address=0x40d7b8 original/asphalt-duell/AsphaltDuell.exe
python3 analysis/scripts/mcr13_upgrade_vectors.py > /tmp/mcr13-golden.txt
```

## Limits and open questions

- Runtime coverage is ten purchased-state Fun CTF runs (world 41, one tick-504
  snapshot each): models 0, 1, 2, 3, 5 and 7 with distinct engine, tire and armor
  levels, including level 4 in each category. Two Time Trial snapshots (zero purchases)
  show the stored loadout 2/2/0. Not covered: models 4 and 6 at purchased levels,
  Time Trial with purchased levels (no garage), other worlds, the
  Ram-Booster/Jumpjet ladders, and any trajectory beyond tick 504.
  Trajectory coverage for model 0 (engines 0, 3, 5; tires 0, 2, 4, 5; armor 5 at
  barrier contact) is in `MCR-13-UPGRADE-DRIVE-PARITY.md` (round 19); the parameter
  table above is unchanged by it.
- The stack imbalance at the second call site (item 2) remains open. The fourth
  argument stored at `+0xac0` reads `1` in every run (see Runtime parity above).
- The caller-to-garage mapping (item 3) is confirmed at runtime for distinct
  motor, tire and armor levels (2/3/5 run) on model 0; the descriptor-field
  reading of the caller remains inferred.
- The theme-5 branch (item 1) is not modelled.
- REA disassembly and pseudocode were unavailable; the reading above is from
  `objdump` and manual decoding.
