---
title: "Differential state oracle and bounded physics evidence"
summary: "Semantic state comparisons from isolated original runs, observed x86 rounding boundaries, single-call RNG and prepared Fun exports."
category: evidence
status: current
tags:
  - qa-harness
  - physics
  - reverse-engineering
  - verification
---

# Differential state oracle

## Observed reference and scope

The local 2026-12-12 UTC runs used the read-only Asphalt Duell mount.
The executable SHA-256 was
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
DAT SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
and the initial drive shim SHA-256
`1202e7186af91bc82d6a4f6312d2fef07d74ca5cd01942b4f84a1e9762bae2ac`.
The runner checked Xvfb, Xauthority and Wine display isolation. Private
streams, images and binaries stay local. Use the
[commands and policy](../../docs/QA-HARNESS.md#differential-state-oracle)
to regenerate them. Addresses below are VAs with image base `0x400000`.

The initialization call at `0x41f103` precedes the observed update loop
at `0x41f234` (coordinator RVA `0x201b0`). The shim samples after the
update at the render hook. The native adapter takes one neutral physics
step before visible samples and indexes input polls from sample zero.
The production session already counts the initial update. This alignment
is a reconstruction tested against the counter, controls and pose. It
does not copy any original post-step vehicle state into C++.

The old v2 float channels for `+0x848/850/858/860` interpreted low
DWORDs of binary64 values as floats. The ORC1 shim reads the QWORDs and
also emits rounded legacy projections. Compare the binary64 fields.
The old `sliding` byte overlaps the selected-face angle at `+0x8b0`.
Use `+0x8b4` for grip. The clamped legacy `current_layer` samples the face
ID at `+0xb60`. The new full ID and actual layer at `+0x7b8` are separate.
See [layout](../qa_harness/shim/qa_telemetry.h) and
[semantic fields](../qa_harness/drive_oracle.py).

## Calibration

Independent left-turn runs `20261212T022935Z-2612833` and
`20261212T023301Z-2617139` passed strict comparison at 720 checkpoints
across 59 fields including the word at `0x470c4c`. The complete 512-byte
record streams also had identical SHA-256
`444d8cbccfcc350cca0eabdec19e5107a2c40d36be6c08866bd951d2a07e0ce8`.
This establishes repeatability for this input on this setup only.

After integrating PR #23, the rebuilt shim SHA-256 was
`64c315a3a1dcc4ef20e3148e3ada0f4918e4142772bea79d773455a4c2696c1f`.
Two new left turns, `20261212T030954Z-2657232` and
`20261212T032130Z-2672173`, also passed all 720 × 59 strict comparisons
and reproduced the full stream hash above. An interrupted attempt and
run `20261212T031614Z-2664804`, which timed out before the race, are
excluded. The seven-route battery below uses the initial shim captures.

[Asset-free certification](../../tests/test_state_oracle.py) changes
each field independently at the second sample, checks the matching
prefix and field, mutates a slot mask and count, and injects a second
driver's health change. It rejects stale manifests, missing checkpoints,
legacy padding, non-finite values, missing pool data and copied repeat
identities. Run `python3 tests/test_state_oracle.py` after the core build.

## Observed closed-loop results

The 58-field `mcr.time-trial.post-update.v1` battery uses model 2,
variant 8, directional controls and an additional 360 countdown samples
per route. The pose column bounds the maximum absolute error across X, Y,
Z and yaw, including countdown. All other fields have their own rules.
Each report includes the bit differences and per-field maxima.

| Route | Runner ID | Stride | Driving ticks | Max pose error | Bounded result |
| --- | --- | ---: | ---: | ---: | --- |
| left_turn | 20261212T022935Z-2612833 | 1 | 360 | 8.89e-16 | PASS |
| brake_reverse | 20261212T023615Z-2620910 | 1 | 300 | 4.45e-16 | PASS |
| wall_hit | 20261212T024218Z-2625528 | 1 | 360 | 1.78e-15 | PASS |
| c4_ramp_booster_jump | 20261212T023908Z-2623170 | 1 | 1,398 | 1.05e-7 | PASS |
| bridge_c10_round_trip | 20261212T025836Z-2643111 | 20 | 6,450 | 1.79e-7 | PASS |
| c27_volcanic_ground | 20261212T030220Z-2648726 | 20 | 1,184 | 1.50e-9 | PASS |
| lap_c0_finish_full | 20261212T030602Z-2653235 | 20 | 3,468 | 5.56e-15 | PASS |

The seven scenarios total 13,520 driving ticks, or 16,040 checkpoints
including countdowns (930,320 scalar comparisons). The integrated core
preset replayed the batch in 16.1 s wall time, including DAT verification
and JSON output. One timing sample on a shared host is indicative only.

Strict native comparison already diverges at sample zero in
`vehicle[0].forward_x`, original bits `bdec306f72d00000`, native bits
`bdec306f72cece67` (absolute difference 2.0223e-21). Do not infer
binary equality. The first stride-1 bridge run timed out after 5,063
driving ticks. An interrupted retry likewise supplied no result. The
stride-20 route samples all updates with fewer renders.

## First failures and instruction checks

The following findings came from the same cached references while
rebuilding the native producer. No thresholds were relaxed.

- Movement RVA `0x8590`. At the first driving sample the signed sound
  cooldown was -362 versus the previous native clamp at -1.
  `0x40957d..0x409591` loads, decrements and stores `+0xab8` even below
  zero. Use unsigned 32-bit subtraction and preserve the bit pattern.
  A separate timer at `+0x7a8` remains gated.
- Course setup RVA `0x4c6f0`. On the turn the flat-face angle first
  differed at driving tick 24, with 129 out-of-budget samples.
  `0x44cb1c..0x44cbda` forms the edges in a specific order, performs
  FCHS at `0x44cb5d/71` and FPATAN at `0x44cbd8`. Signed zeros select
  different quadrants even for zero magnitude. Four synthetic cases
  cover both signs of zero and pi.
- The ramp first showed a tenfold threshold discrepancy at driving
  tick 736 (8.744562149 versus 0.874456215). The ordinary path multiplies
  traction and stores `+0x860` at `0x40886e..71` even in flight. Spin and
  recovery have separate stores. The sliding branch clears and sets grip
  at `0x4092c9..0x409328` before the ground-only impulse at `0x40934a`.
  Ground contact RVA `0xa0a0` publishes the new surface from the face
  flags at `0x40a64a..66`. This fixed 239 threshold, five grip and two
  surface failures.
- At sample 468, steering exposed the DWORD coefficient store for the
  visual angle at `0x408b08` and the radius store after FSUB and FDIV at
  `0x408b39..51`. Both steering branches use the rounded radius.
  The slope force magnitude is stored as a DWORD at `0x408bd0`.
- The next trajectory error above 1e-11 arose at sample 798 on impact.
  Barrier RVA `0x9650` narrows XY, forward, transformed endpoints,
  distance and normal at `0x409685..0x409a86`. The second endpoint is
  subtracted before rounding. `0x409bc5..e9` projects rounded velocity,
  then `0x409dda..0x409e92` stores the coefficient, local components and
  final velocity as DWORDs before publishing QWORDs. This removed the
  wheel rotation failures and left nine slip failures on the ramp.
- At sample 1021 vertical velocity first differed above 1e-11.
  Contact narrows trigonometric and attitude inputs at `0x40a25f..f9`,
  landing intermediates at `0x40a3cc..0x40a4ae` and vertical slope speed
  at `0x40a508..2e`. The QWORD constants used at `0x40a581/93` are
  widened binary32 values 0.8500000238418579 and 1.100000023841858.
  Reproducing these stores and constants removed the remaining ramp
  slip errors. The precise source of residual height differences is open.
- On the course-0 lap, driving tick 2924 stored 6.283185308 versus 0.
  The AND at `0x4089ee` masks the input, then `0x408a1c..22` adds the
  correction and loads the full 32-bit sum with FILD. There is no
  second mask. A sum of 65536 survives for one update. Comparing angles
  modulo a turn would have hidden this error.
- The lap counter advanced at driving tick 3228 and the finish lock
  engaged at 3290. The old caller neutralized input and lost the
  requested throttle from 3294 (the next six-update latch) through
  3467. Latch RVA `0xd2b0` stores both targets at `0x40d2c2/c8`.
  Activation RVA `0x8470` sets the lock at `0x408506` and clears only
  the applied controls at `0x408515..21`. Both the interactive Time
  Trial caller and the oracle now pass the request to the existing
  latch. The last held-key span extends beyond this recording. Its full
  declaration is checked and only the 3,468 requested driving samples
  enter the comparison.

These observations concern published state. Intermediate fidelity on
other terrain, contact order, reverse-phase drift, destruction and
respawn are not established. The portable arithmetic models specific
stores and does not emulate the complete x87 environment.

## Single-call RNG

The optional [Unicorn adapter](../qa_harness/rng_oracle.py) ran 65,536
distinct, independently initialized cases against the native Fun recurrence.
For this hash the .text file offset equals its RVA. Only the leaf at
RVA `0x4ec20..0x4ec56` runs. `0x44ec2b..2f` advances the counter at
`0x46f1f0`, `0x44ec49` stores the next word at `0x46f1ec` and
`0x44ec51` masks EAX. All cases matched both native outputs exactly.
The adapter also checked the original counter, including wrap, and
stack return. The native helper has no global counter. This test does
not verify game-wide call order or the unrelated `0x470c4c` stream.

## Prepared Fun evidence

The [offline adapter](../qa_harness/fun_oracle.py) read local original
MCR-13 runs paired initially with exports from the PR #23 producer at
`caf8100`. The integrated `state-oracle-local-fun` check rebuilds these
exports from the current native producer in disposable storage. The
`mcr.fun-pair.v1` checks cover all declared drivers' active state, HP,
score, cause, EMP mask and timers, glue, XY and planar velocity, plus
P0 front ammo and optional protection and damage clocks. The 48-byte
projectile records retain per-owner order, layer, lifetime and hit mask.
`0x4117dd` addresses slot `+0x2a` and `0x411917` reads the mask at
`+0x2d`. Live rear objects are a filtered subsequence of the static
and dynamic pool. Captures with more than eight shots are incomplete.

Eight full prepared windows passed (1,815 checkpoints). R13 moving and
parked covered 202 and 62, R20 covered 141, R219 covered 202 with three
drivers, R226 covered 202, R227 and R228 covered 302 each and the armor
control covered 402. Other windows had two drivers. R225 correctly
returned INVALID at tick 641 for missing rear data. Only the explicit
499..640 prefix passed (142 checkpoints). These are prepared windows
and the legacy refill stream lacks a capture-time hash. Its current hash
is reported separately. Neither full equipment coverage, independent
natural combat, audio order nor visual parity follows from these runs.

## Fun v2, complete prepared window and independent grid

The runs below used the same pinned executable and DAT as above and shim
`a86c9f5a9086067dc4975ca2741483ca4da82cc93d835a6c05386f3d433d89f5`.
The [protocol](../../docs/QA-HARNESS.md#fun-capture-v2) specifies the
isolated runner, repeat and replay commands. The input plan, raw channels,
logs and profile backups stay private. Each launch installed a synthetic
profile, entered Deathmatch, exited cleanly and restored the previous profile.

**Observed in the executable.** With image base `0x400000`, the global
projectile manager at coordinator +0x2dd4c holds 48-byte rows at +0x2f8.
The count at +0x60b8 is checked against 500 at `0x411455..0x41145b`
(RVA `0x11455`, [capacity](MCR-13-LASER-PRESENTATION.md)). The recorder
keeps those active rows in manager order and checks the old eight-row
prefix independently. The [clock seed](MCR-12-FUN-CANDIDATE-LIST.md)
call at `0x4191a7` reaches `0x44ebf0` (RVA `0x4ebf0`). V2 sets the
argument to 10000 at this call only. The seed routine resets the counter
at `0x46f1f0`. Draws through `0x44ec20` including the `0x41c120` thunk
use the gameplay word at `0x46f1ec`. Draws through `0x44fcb0` use the
cosmetic word at `0x470c4c`. The recorded ordinals include the seed.
A consistent stream and its checkpoint words establish repeatability of
the observed calls. Native caller correspondence is tested below for N1 and its control.

| Strict original repeat | Launch A | Launch B | Checkpoints | RNG records |
| --- | --- | --- | ---: | ---: |
| R225, prepared | 20261212T034851Z-2693683 | 20261212T035253Z-2696936 | 783 | 205 |
| N1, input only | 20261212T035642Z-2701513 | 20261212T035949Z-2704792 | 643 | 219 |
| N1 control, input only | 20261212T040302Z-2707900 | 20261212T040612Z-2710467 | 643 | 120 |

All three pairs agreed exactly on the [declared fields](../qa_harness/fun_repeat.py)
from the initial grid through the final update. For R225 the two object
files differ in inactive slot payloads. Of 468,600 slot observations
at ticks 0..780, all 19,606 occupied records also matched as raw bytes.
The bounded `mcr.fun-pair.v1` comparison passed all 282 prepared updates
at 499..780, including the rear channel beyond 640. The first unequal
bits were in P0 vy at 540. Health reached zero at 615. The older partial
reference remains separate.

**Independent grid.** A fresh world-41 launch with models 4 and 0 and a
garage purchase of defense cell 1 by P0 uses slots 0 and 1. The two
pre-update checkpoints expose a setup detail invisible in the previous
post-update comparison. At grid time `car+0x730` contains the final
double iterate of the [setup solver](MCR-13-UPGRADE-FORMULAS.md), stored
by the moves at `0x40d739/0x40d73f` (RVA `0xd739`). The separate scaled
float goes to +0xaa8 at `0x40d772`. Observed values were
2.6132301811091425 and 2.1407099027052188. The first dynamics call
replaces the iterate at `0x40874a`. Both fresh face indices at +0xb60
were zero before ground lookup (store at `0x40a230`). The grid producer
uses this observed initial face for the fresh Deathmatch case only.

The [grid producer](../qa_harness/fun_grid.cpp) receives course, roster,
purchases and raw control masks. No post-step state is supplied. It builds
the same cars from DAT, performs an initial neutral step, and runs
independently through tick 640. Both N1 and the control passed 643
checkpoints × 88 fields in `mcr.fun-grid.v1`. Positions, velocities,
speed and orientation use the paired pose budget of 1e-6. Controls,
timers, health, score, charges, cause, surface and flags require exact
bits. First unequal bits for both were P0 forward X on the grid
(`be6777a5cf72cffe` vs `be6777a5cf72cecc`). Maximum absolute differences
were 1.1920928955078125e-7 in P0 vy at 628 and 4.50e-21 in control P0 vx
at 640. The observed request at 500 was sampled at 504. P1 released
steering at 580 and the target changed at 582. At 584 health changed
from 100/60 to 94/55, with causes 1/0. At 628 P0 reached 85. P1 stayed
undamaged in the control.

The previous scenario-specific pair pass and the shared production
vehicle update exported byte-identical CSV for each run. The four-car
synthetic host test separately compares the former manual phase ordering
to the shared path. The [contact evidence](MCR-13-NATURAL-CONTACT-ORDER.md)
gives the coordinator order at `0x4202a0..0x42038e`. This validates the
vehicle phase for the stated scripts. It leaves the full frontend,
other events and computer decisions unverified.

### N1 world and gameplay RNG

The two native grid comparisons also check every occupied slot, with
an explicit count and increasing indices in the 600-slot pool. The
position, definition, timer and deployer match exactly. A missing slot,
a reused slot with a different timer or a permuted row cannot be hidden
by an unchanged count. Observed at tick 0 were 11 pickups of definition
9, 11 of definition 10 and three objects of kind 12. Both scripts added
one rear item in slot 25 at 504. There were 16,162 occupied records per
run over 641 updates. This provides no observation of eviction, pickup
replacement or expiry.

In the pinned build the call at `0x421d13` reaches the allocator at RVA
`0xf630`. It stores the initial long lifetime at `0x40f7ca`. The native
pickup store retains the sampled point. For definition 10 compare its
contact height, including the definition offset (load at `0x40f889`,
add at `0x40f88f`, store at `0x40f899`). The object timer advances
through the neutral initialization step before the first post-update
sample. See the [pool evidence](MCR-13-REAR-POOL-LIMITS.md).

All 116 gameplay draws in each run occurred during setup. The four
consumers in `FUN_00421920` at `0x421b78`, `0x421b99`, `0x421bb6` and
`0x421bd3` correspond to the four [placement draws](../../include/mcr/simulation/fun_refill_placement.hpp).
The ordinal, site, pre-state, return and post-state match exactly.
The gameplay state reached 3331735927 and the cosmetic setup state
reached 3539360597. The gameplay counter and word remained unchanged
through 640. This extends the vehicle comparison above. The cosmetic sequence is
compared below. A synthetic swap of two
consumers with unchanged states fails on the first caller.

### N1 cosmetic sequence and intermediate contact states

The independent grid export now uses the [course visibility and skid
line code](../../src/render/native_visibility_runs.cpp) for both cars.
The [line walk](MCR-10-VEHICLE-PHYSICS.md) in `FUN_00439590` calls
`FUN_00439850` (RVA `0x39850`). Its four-pixel mask test precedes the
lifetime draw at `0x439962`. The 5,000-record replacement draw at
`0x439919` was not reached. `FUN_00409650` makes a spark cooldown draw
at `0x409b50`. The grid setup borrows the cosmetic state for barrier
cooldowns. Other modes and the ordinary viewer can still use private
streams.

The first three cosmetic calls at `0x40f839` are followed in N1 by 98
skid lifetime draws and one barrier draw (628). The first lifetime
draw at 586 goes from 3539360597 to 159719620, returning 2437. The
last draw at 640 ends at 2949409214. The no-contact control has only
the setup calls. Both native exports match all caller addresses, stream
identities, global ordinals, pre-states, returns and post-states after
the seed, including relative order with the gameplay draws. Counts
exclude the seed. This says nothing about pixel equality, a full raster
pool, or the relative order of a skid and another driver's spark within
a single tick when both occur.

For the same two runs, the pre-existing hashed collision probe records
the call at `0x4202bd` to `FUN_0040d9b0` before and after the pair
response. There is one initialization row followed by consecutive
updates. Require the complete pair window. The legacy probe's 1,200-row
limit and three-unit distance gate exclude it as a general three-car
recorder. Each of the 641 updates compares XYZ, velocity XYZ, yaw,
health, cause and signed attribution clock at both intermediate phases
for both drivers, then the full post-update projection. Maximum
intermediate errors were 1.185e-7 in P0 motion vy at 629 and 4.50e-21
in control P0 vx at 640.

**Observed and inferred.** Health changes and resets to 40 are observed
in the call snapshots. For these unshielded cars, the [victim
order](MCR-13-CAR-COLLISION-RAM-BOOSTER.md) at `0x40e005..0x40e3e8`
determines the expected damage events. The native event log matches all
ten requests in order. These are derived expectations, not a direct
recording of the inner damage calls.

| Tick | P1 amount | P0 amount | P0 health after pair | P0 health after update |
| ---: | ---: | ---: | ---: | ---: |
| 584 | 5 | 6 | 94 | 94 |
| 616 | 0 | 0 | 94 | 94 |
| 628 | 0 | 0 | 94 | 85 |
| 629 | 4 | 7 | 78 | 75 |
| 632 | 0 | 0 | 75 | 75 |

The control had no such requests. Six zero-amount requests would be
invisible to a health-only comparison. The synthetic test exchanges two
of them and fails at the first sequence number.

### Re-recorded prepared windows

Using `mcr.fun-capture.v2` input and the bounded `mcr.fun-pair.v1`
projection, all 2,097 updates passed. The hashes now include the refill
file. These runs cover only the fields in the prepared adapter. They
cannot demonstrate independent startup or global multi-owner ordering.
Maxima below span the compared fields with their individual budgets.
The full JSON keeps separate maxima, first differing bits and producer
identity per case.

| Case | Original runner | Range | Updates | Max absolute difference |
| --- | --- | --- | ---: | ---: |
| r13-parked | 20261212T040926Z-2712877 | 499..560 | 62 | 0 |
| r13-moving | 20261212T041249Z-2716171 | 499..700 | 202 | 8.88178e-16 |
| armor-control | 20261212T044452Z-2743530 | 499..900 | 402 | 1.94289e-16 |
| r20 | 20261212T041558Z-2719205 | 560..700 | 141 | 2.98023e-08 |
| r219 | 20261212T042853Z-2730545 | 499..700 | 202 | 9.68575e-08 |
| r225 | 20261212T034851Z-2693683 | 499..780 | 282 | 1.49012e-08 |
| r226 | 20261212T043259Z-2734045 | 499..700 | 202 | 0 |
| r227 | 20261212T043635Z-2736200 | 499..800 | 302 | 1.11022e-16 |
| r228 | 20261212T044041Z-2739688 | 499..800 | 302 | 3.51862e-21 |

The initial combined run passed 22 selected checks (seven driving
controls, nine prepared windows, two grid replays and four strict
original repeats). This is a filtered result. The [readiness
matrix](../../docs/QA-OPPONENT-READINESS.md) still has unmeasured rows.
Reproduce that subset after building the full core preset and restoring
the private references with their runner logs.

```bash
python3 analysis/scripts/mcr_qa_harness.py oracle-suite --profile certification \
  --case left_turn --case brake_reverse --case wall_hit \
  --case c4_ramp_booster_jump --case bridge_c10_round_trip_s20 --case c27_volcanic_ground_s20 \
  --case lap_c0_finish_full_s20 --case r13-parked --case r13-moving \
  --case armor-control --case r20 --case r219 \
  --case r225 --case r226 --case r227 \
  --case r228 --case n1 --case n1-control \
  --case repeat --case repeat-n1 --case repeat-n1-control \
  --case repeat-r225 --json
```

## Driving boundaries and recovery

Four fresh input-only runs used the above canonical EXE and DAT with shim
`a86c9f5a9086067dc4975ca2741483ca4da82cc93d835a6c05386f3d433d89f5`.
The 58-field ORC1 bounded comparisons passed on 8,568 post-update samples.
These include the 360 frozen updates per run. The table uses absolute
samples for the maxima. Driving tick numbers in the text exclude countdown.

| Case | Original runner | Samples | Maximum absolute difference | Field at sample |
| --- | --- | ---: | ---: | --- |
| c24_reverse | 20261212T045112Z-2749380 | 720 | 2.98023e-8 | pos_z at 562 |
| c4_bounce_recovery | 20261212T045515Z-2753322 | 3600 | 1.11759e-7 | ground_z at 2948 |
| c3_drift_recovery | 20261212T045827Z-2756450 | 1914 | 2.23517e-8 | pos_z at 1436 |
| c21_ice_slide | 20261212T050139Z-2758835 | 2334 | 5.96046e-8 | ground_z at 1216 |

**Observed.** With model 7 on course 24, signed speed stayed negative
through driving tick 234 with positive throttle at 223. Forward motion
resumed at 235. On course 3 the last loss of grip began at 1320 and
grip returned at 1345. Course 4 retained all 58 spans of
`c4_bounce_replay` and added 420 driving ticks. The first barrier damage
at 438, full grip and steering at 823, flight at 887 and landing at 1036
all agreed. The older reverse and turning residuals did not recur.
Their original causes remain unknown. These results concern the session
with the destruction pass enabled. The sessionless viewer still omits it.

**Course 4 failures before correction.** The first difference beyond
policy was face identity at sample 3059 (driving 2699). The original
retained 338 while the native reported -1. The store at VA `0x40a230`
in RVA `0xa0a0` requires a triangle selection. The heightfield fallback
at `0x40a5c3..0x40a637` leaves the published ID intact. The fallback
in RVA `0xab00` reads that value at `0x40acdd`. Keep this separate from
the no-support sentinel used by the native contact code.

At sample 3180 (2820), an inactive poll changed both requested and
applied throttle to 1. Native kept 0. The human call at `0x4480c8`
reaches the stores at `0x40d2c2/0x40d2c8` before the activation gate
at `0x4084a7..0x4084d2`. Health was -1 and active was false for
2801..2920 inclusive. At sample 3281 (2921) health returned to 80.
Original Z after the first movement was 0.199792 and native Z was
0.223549. Native had reused the fall height. The segment path rounds
the complement at `0x40ac20`, interpolates **three** coordinates
(`0x40ac24..0x40ac48`, stride 4, QWORD results), offsets XY
(`0x40acb2..0x40acca`) and raises Z by binary32 0.2
(`0x40ada4..0x40adca`). The corrected replay matched through 3239,
including the first renewed applied throttle at 3000. Reactivation
coincident with an input poll remains unobserved.

**Course 21 failure before correction.** At sample 1374 (1014), applied
throttle was `0x3e05df06` in the original and `0x3e05df05` in C++.
RVA `0x8590` compares QWORD speed against double 0.05 at `0x408825`,
then spills the divisor to binary32 at `0x408838`. The shared factor
at `0x45c3a8` is binary32 0.1. The division and multiplication stay
wide until `0x40885a`. With those widths restored the same reference
passed, including grip loss on surface 1 at 1254, grip recovery on
that surface at 1265 and the later transition back to grip at 1860.
All four runs matched every throttle bit. The seven unchanged ORC1
controls passed on each of three further cached replays. No comparison
limit changed. First differing bits in other fields remain in each report.

Reproduce from the private captures using the [suite](../../docs/QA-HARNESS.md#run-a-comparison-suite).

```bash
python3 analysis/scripts/mcr_qa_harness.py oracle-suite --profile cached \
  --case c24_reverse --case c4_bounce_recovery --case c3_drift_recovery \
  --case c21_ice_slide --json
```
