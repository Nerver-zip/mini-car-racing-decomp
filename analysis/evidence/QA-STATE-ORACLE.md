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
call at `0x4191a7` reaches `0x44ebf0` (RVA `0x4ebf0`). The early v2 cases set the
argument to 10000 at this call only. Later overrides appear below. The seed routine resets the counter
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

## Route progress and the first recorded opponent

**Observed.** The executable and DAT identities above apply throughout.
Shim SHA-256 `594b49e787dc430398f19b62e7138ec9e5dae8cf9cdbbac1c3aa429776503b40`
adds a tagged RTE1 extension at ORC1 byte `0x1a4` without changing the
512-byte stride. The added fields are signed lap, checkpoint, required
count, lap timer, crossing flag, segment index and kind. RVA `0x201b0`
calls RVA `0xc9f0` at `0x420685`. The segment pointer is published at
`0x40cb8e`. Compare the signed index and kind at segment offsets
`+0x24/+0x26`, never the process address. See the kind test at
`0x40cbcb`, reset at `0x40cd5d..69` and sequential check at `0x40cdd3..e3`.

| Stride-20 input-only comparison | Samples including countdown | Required result in driving ticks | Largest absolute difference |
| --- | ---: | --- | ---: |
| route-c0_start_return | 588 | Start at 35, return at 122 without another lap | 5.56e-16 velocity Y |
| route-lap_c0_finish_full | 3,828 | Ordered checkpoints, lap at 3228, lock at 3290 | 2.00e-14 lateral acceleration |
| route-bridge_c10_round_trip | 6,810 | Both layer transitions in each direction and stable route identity | 1.79e-7 Z |

The 65 native fields passed their original budgets. Two independent
start/return runs agreed on all 66 original fields. An interrupted bridge
attempt lacked an exit record and was excluded. The table uses its full
replacement. Runner IDs in table order are `20261212T052309Z-2777850`
(repeated as `20261212T052551Z-2780090`), `20261212T052831Z-2782017`
and `20261212T053405Z-2785439`.

**Decision boundary.** At `0x420213..267` the coordinator checks total
drivers `+0x40ffc`, local count `+0x41000` and flag bit 1 at
`+0x2af9c+4*i`. At `0x420250` it calls RVA `0x3870` with controller
`+0x2b0cc+0x23c*i` before vehicle motion at `0x42027d`. The controller
holds the car pointer at `+0x150`. Its steering, throttle and buttons
at `+0x164/168/16c` reach the ordinary latch (RVA `0xd2b0`) at
`0x403ddd` on a refresh and `0x403899` on a hold. Initialization and
coordinator ticks divisible by four refresh. Human polling at
`0x4480c8` occurs every six updates. Verified car reads include active
at `0x4038c4`, route pointer at `0x4038d2`, progress at `0x403918`
and forward X at `0x403a69/0x403b45`. `RaceObservation` exposes only
scalar observations with a known native equivalent. The first probe
(`20261212T051228Z-2768716`, shim
`ff78a6323cc64cbe6509a39e44800acf45b7eaf935b91e6cb6174d879fb4fbc7`)
observed 242 refreshes, 720 holds, 161 human polls and acknowledgement
clears at 796 and 920 (`0x403d61..71`, car `+0xa38`). The longer driving
replay rejects these additional effects, button actions and decision
RNG consumption. Neither probe recorded a monitored draw inside a decision.

**Initial state.** Course 0, Easy, one lap, lowest money, model 0 at
DAT grid slots 0 and 1. At `0x42003f..65` difficulty zero and the computer
flag supply an armor adjustment of −1. `0x407dde..ee` initializes
3 × 20 and `0x40d633..49` adds 20 per level, giving health 60 and 40.
P0 requests mask 5 on [360,438) and 1 on [438,540). Only these inputs
and the recorded P1 driving commands enter the native update.

**Failures before correction.** The first pair contact at tick 404
reduced both health values by one. The initial native response rounded
the sum of two binary32 velocity components to binary32. RVA `0xd9b0`
at `0x40e29b..0x40e2b1` loads and adds DWORD values but stores a QWORD.
Keeping that sum wide restored agreement through 439. At 440 P0 Y was
−1.6986335627620184 in the original and −1.6986789522534247 natively.
Pre-pair motion already differed while velocity still agreed.

RVA `0x4c6f0` at `0x44cbff..0x44cc18` takes the length from the first
kind-2 segment's `+0x20`. Car `+0xacc` starts at zero (`0x42296d`),
takes this value at `0x40cd6f`, then keeps the signed minimum at
`0x40cde9..0x40ce07` when progress reaches the segment index, including
ordinary lines. After the route pass `0x420b7b..86` calls RVA `0x21250`
outside Fun. `0x421273..98` accumulates lap × length − remaining with
32-bit wrap and signed division by driver count. `0x4212ac..0x421300`
stores a binary32 scale of 1 − 0.05f × clamp((progress − mean) ×
binary32[0x45cf94], −1, 1) at `+0x8a4` for the next movement
(`0x4093c3..e6`). P0/P1 remaining distances 4189/4129 at 439 give
1.0042857/0.9957143. This state now evolves independently.

**Bounded result.** Run `20261212T051932Z-2775363` passed 4,002 decision
calls and 4,003 state samples including grid and initialization. All
accepted command bits matched. The largest physics error was 2.151e-12
on P1 Y. The 74 driver fields and 88 ordered pair damage requests
include zero amounts. Requests are reconstructed from the signed clock
reset and cause on this two-car unprotected course. P1 crossed at 385,
advanced at 655, 1500, 1983 and 2755, completed the lap at 3104 and
locked at 3166. The direct native script and command-source replay
produced identical bytes. Zeroing only the accepted throttle at 360
changed P1 X by 6.34e-14 at that tick after 362 matching samples. This
strict negative control would be invisible with the physics tolerance.

**Independent repeat.** The same plan in `20261212T054334Z-2793087`
matched all 4,003 semantic samples bit for bit, including the ordered
607 RNG records, 1,002 refreshes, 3,000 holds and 667 human polls.
The two raw decision logs differed at a byte within the route pointer
(car `+0xafa` in `+0xaf8`). The comparison excludes process addresses.
Route identity in Time Trial is validated separately by RTE1.

**First opponent task.** Start with the [recorded course-0 command
stream](../../docs/QA-HARNESS.md#recorded-versus-decisions). Compare
candidate decisions offline at the refresh point before `0x403ddd`
while recorded values drive the update. Recover the remaining controller
history, segment lookahead, relative car reads, difficulty and action
eligibility before adding fields to the observation. Multi-computer
visibility, action effects, other courses and the decision algorithm are
unverified. Keep live decisions disabled.

## Upgrade arithmetic in isolation

The [upgrade oracle](../qa_harness/upgrade_oracle.py) runs three bounded
x86 blocks of the same executable. RVA `0x7ce0` at `0x407d98..0x407dc3`
loads parameters from `0x46c8b0+28*model` and `0x407dde..0x407df3`
initializes health. RVA `0xd440` at `0x40d633..0x40d6ad` takes signed
armor, tire and motor arguments at EBP +8/+12/+16, EBX zero. See
[the arithmetic evidence](MCR-13-UPGRADE-FORMULAS.md). On Unicorn 2.1.4
the 1,728 normal-theme combinations matched the C++ factory bit for bit
on power, drag, rolling resistance, acceleration, lateral threshold and
health. These are 8 base rows, 8 all-max rows and 1,712 other rows,
including each modifier in isolation. This measures parameter arithmetic.
It excludes menu availability, steering conversion, theme 5, the speed
solver and downstream driving. See [the separate purchase and driving
evidence](MCR-13-UPGRADE-DRIVE-PARITY.md) for runtime coverage.

## Moving Ram-Booster control

With the same shim as the Versus lap and the N1 two-driver world-41
approach, P0 model 4 bought special cell 1 in `20261212T053732Z-2787932`.
The control `20261212T054054Z-2790945` omitted the purchase. Both used
only driving inputs. The grid producer matched each of 643 samples
(−2 through 640) and ten ordered damage requests per run. P0 health
fell to 94 at 584 and 85 at the barrier at 628 in both. P1 health after
the first contact was 36 with the item and 55 without it.

The initial observer missed two draws at tick 617 although the final
cosmetic word matched. The upgraded run took P1 below 30 at 616.
RVA `0xb460`, instructions `0x40b770..0x40b7af`, calls RVA `0x4fcb0`
in the two-axis particle loop. Observing each existing draw now matches
all twelve additional events through 640 without advancing the RNG again.
Both cases include 116 gameplay draws. The cosmetic counts are 114 and
102 respectively. Reproduce with `oracle-suite --profile cached --case
moving-ram --case moving-ram-control`.

## Two-driver actions and recovery

World 41 Deathmatch used the same pinned media and combined shim
`594b49e787dc430398f19b62e7138ec9e5dae8cf9cdbbac1c3aa429776503b40`
as the Versus lap. The [input plans](../qa_harness/fun_cases.py) fix
the setup seed at 10000. No pose, pickup, score or health writes occur.
A first garage route with model 0 failed admission because the second
charge was missing. Both drivers used model 4 on the accepted routes.

| Input-only case | Run | Observed deployments | Ordered pair requests | Gameplay and cosmetic draws |
| --- | --- | --- | --- | --- |
| `n2-p0` | `20261212T111744Z-2867275` | P0 at 504 then P1 at 510 | 16 | 116 and 19 |
| `n2-p1` | `20261212T112126Z-2870519` | P1 at 504 then P0 at 510 | 16 | 116 and 19 |
| `n2-both` | `20261212T111358Z-2862131` | P0 then P1 at 504 | 16 | 116 and 19 |
| `n2-recovery` | `20261212T054919Z-2798678` | P0 Ram-Booster, P1 model 0, no rear purchase | 20 | 116 and 117 |

The first three replays each cover 643 samples (−2 through 640).
The simultaneous update spends both charges and creates P0 slot 25
and P1 slot 26. At 586 their health is 99 and 97. The recovery script
covers 853 samples (−2 through 850). P1 health reaches 37 at 587,
26 at 613, 10 at 643 and −1 at 648. P0 gains a point. P1's delay
counts down from 120 to 1 at 767. At 768 P1 is active with health 60,
cause −1, signed clock −80, throttle 1 and X velocity about 0.02916185.
A further pair request occurs at 805. The strict original repeat
`20261212T112534Z-2875407` compares the full window.

The first ordered mismatch was the cosmetic consumer at 643. Original
`0x409b50` preceded the skid lifetime draw at `0x439962`. RVA `0x201b0`
calls the barrier pass at `0x420344`, destruction at `0x420537`, the
burst at `0x420548` and finalization at `0x420714`. RVA `0xb460`
gates inactive cars at `0x40b4ae..0x40b4c8` before the skid path and
low-health draws. At 648, 14 gates and nine groups of six draws at
RVA `0x10460` precede one P0 skid draw. The observer now runs after
destruction and tags each draw without advancing the stream again.

The native throttle had also become zero at death. RVA `0xd380`
leaves `+0x894/+0x898` intact. RVA `0x8470` decrements `+0x90c`
at `0x4084b1..0x4084d2`. Activation at `0x40ab4f..0x40ab62`
sets the active byte and clears `+0xa14` and `+0xa0c`. Keeping the
poll phase through inactive updates restores movement at 768.
Clearing the low-health latch on activation prevents two spurious
draws at 770 and each subsequent particle interval. The held input
does not independently establish the response to every key change
during inactivity.

The `mcr.fun-grid.v2` projection matches these four runs with the
existing absolute 1e−6 motion rule and exact discrete fields, draws
and events. Maximum absolute error was below 8e−15. The reference
infers the deployment phase from ammo and new occupied slots, and
checks pair requests between the two snapshots. This covers the
specified unshielded pairs with free slots. See the [commands and
limits](../../docs/QA-HARNESS.md#fun-capture-v2).

### Isolated damage and credit branches

The [E3 driver](../qa_harness/damage_oracle.py) compares 12 exact
outputs in each of 60 two-driver trials against
[mcr_damage_oracle](../qa_harness/damage_oracle.cpp). The original
blocks use the executable hash above and local Unicorn. Each trial
starts with a P1 one-point hit against P0, with one P0 score point.
The clock decrements at `0x40847e..0x40849d`. After 39, 40 and 41
updates `+0xb0c` is 1, 0 and −1. At `0x4099de` and
`0x409cfb..0x409d0b` the default self source is replaced by the
recent attacker only for a positive clock. The 48 barrier trials use
controlled amounts 15, 16, 999 and 1000. The 12 type-2 hazard trials
use delays 1, 39 and 40. RVA `0xe550` supplies the driver's own ID
at `0x40e55d` and records a cooldown of 24.

Both groups cross zero and negative health with and without a charge.
The calls exercise RVA `0xef00` and the signed death test at RVA
`0xc840`. The shield callback accepts sound 416 at the external
audio boundary. On destruction the penalty block at `0x40d3da` and
credit block at `0x4205a2` include the RVA `0xeb50` score update.
Health, source, clocks, protection, penalty, cooldown, destruction,
both scores and the two victim-column cells matched exactly. This
single-step result excludes barrier geometry, other eligibility modes
and playback. The natural reactivation observation comes from N2.

## Shared state and equipment

Use the executable SHA-256 at the top of this note, image base
`0x400000`. The addresses below are VAs. The run ID names the isolated
runner directory. See [the case index](MCR-13-PARITY-MATRIX.md#opponent-readiness-windows)
and [protocol](../../docs/QA-HARNESS.md#shared-state-and-equipment).
The `mcr.fun-grid.v3` replay takes initial data and each driver's controls
from the scenario. It compares the grid, neutral initialization and
every subsequent tick. The 64 per-car fields include all three front
slots, the rear and extra slots, levels, protection, action latch,
timers, pose and motion. Scripted Deathmatch has no lap progression.
Use RTE1 and Versus for route checks.

### Global order and three moving drivers

In `n3-busy` (`20261212T113732Z-2888943`), the first failed field was
P0 front ammo at tick 500, original 1 and native 0. At
`0x40af0e..0x40af24` the edge uses car `+0x89c` and `+0x8a0`.
The six-tick poll in RVA `0x47f50` calls RVA `0xd2b0`. The coordinator
consumes the action at `0x4203c9`. The sampled bit remained zero at
500–503, one at 504–509 and zero at 510. The grid and live human input
now sample before detecting edges. Historical already-sampled scripts
retain their original boundary.

P0 and P1 each launch six ID 5 shots at 504. RVA `0x117c0` processes
the shared array in slot order. The first six owners are P0, followed
by six P1. Departures at 584, 588, 591, 596, 600, 604, 608, 611,
614, 617, 621 and 624 exercise last-slot replacement. The native driver
now launches all owners before the manager runs. It keeps owner views
for callbacks. The trace records each call from `0x4117ff` to RVA
`0x11b40`, with the shot before and after and the visible candidates.
The manager made 1,222 calls. Peak live count was 12. Maximum absolute
post-shot Y error was 8.35e-7 rounded up. The 120 gameplay draws and 15
cosmetic draws include 12 at `0x412915`. The synthetic eight-driver
test exercises 48 simultaneous shots. Neither run fills the 500 slots.

In `n3-persistent` (`20261212T120849Z-2916111`), the P1 ID 8 projectile
hit P0 at 620 and P2 at 633, retaining mask 5. The observer at
`0x4118f8` collects ordered predicates before the immunity and prior
hit tests at `0x4118fd..0x411943`. There were 475 predicates and four
accepted contacts. In `n3-retarget` (`20261212T121418Z-2922901`), P1's
single ID 1 changed from P2 to P0 at 613 after the two launches at 606.
There were 213 predicates and three contacts. The [selector](../qa_harness/fun_shot_motion.py)
executes the original selection block from `0x411b40` to `0x411c65`
on the original pre-call inputs, stopping before steering. The result
in EAX is compared to the native target. Neither target nor candidate
positions are supplied to the C++ update. Both scripts cover 723 samples.
A direct hit can consume a cosmetic draw at `0x412691`.

### Pickup controls and Keep restart

At 630 in `n3-busy`, P1's Ammo Up in slot 21 raised the empty count to
one. In `n4-full` (`20261212T122013Z-2929913`) P1 withheld fire and
the count stayed at one. Both cases consumed and replaced the pickup.
In `n4-armor` (`20261212T115631Z-2905329`, seed 10182) P1 had 55 HP
after contact at 584 and 60 after slot 6 at 608. The three windows
each have 643 samples. The reference identifies replacement by slot
lifetime reset and collector by event-clock reset, including full
inventory. See `0x40ffd5..0x410003` for event 5 and `0x410034` for
event 4. RVA `0xeb50` sets `+0x9c8 + 4 * event` to 180. Each observed
replacement consumed four gameplay draws at `0x422e56`, `0x422e77`,
`0x422e94` and `0x422eb1`. Ambiguous simultaneous collectors require
additional instrumentation and invalidate this projection.

The launch calls through IAT `0x45c088` at `0x41917c`. The pinned PE
import table (`objdump -p`, RVA `0x5c088`) names `GetTickCount`.
The result in EAX is pushed at `0x419188` before the seed call at
`0x4191a7`. This corrects the clock name in the earlier CTF note.
The [Keep plan](../qa_harness/keep_capture.py) in
`20261212T115953Z-2908549` uses the controlled initial clock 10079 and
one player on world 41. Each match places the pickups with 64 draws and
uses `0x42308d` for the flag. The flag's initial lifetime includes the
neutral pass. The dormant clock at coordinator `+0x41458` was 1 before
possession. The initial native values missed one lifetime update and
started the clock at zero. See `0x422dbf`, `0x420820` and
`0x420934..0x420983`. The corrected initialization produces possession
at 739, score 1 and clock 239. Subsequent points at 979 and every 241
ticks through 2907 produce a finish at 2908. The next grid retains the
previously published native face 85. There is no second seed call.
The gameplay counter progresses from 65 to 130.

The original restarts the same course through race results and overall
rating. The first update range is 0–3506 and the next is 0–1100,
totalling 4,612 samples including both starts. The second match has
neither an award nor a carrier. [The pause dialog](MCR-12-FUN-PAUSE-CANCEL.md)
offers cancellation and resume. The additional native reset shortcut
has separate session and seed-once tests, including the asset-backed
`fun-objective-candidates-local-asset` lifecycle. The original run
establishes free flag to carrier and a new grid. Player-to-player theft,
other flag modes and an original shortcut remain outside this result.

### Equipment, terrain and allocation

In world 43 (`20261212T121526Z-2924568`), the original launched ten
ID 0 rounds at 24-tick intervals from 504 to 720. ID 3 crossed ground
heights 0 to 0.5. There were 1,139 movement calls. The rear test first
failed at 504 with two missing draw events even though the final word
matched. Both oil and glue select a frame at the same `0x40f839` site
as animated scenery. The observer now emits both without advancing
again. The refused placement control leaves the stream untouched.

For `e1-layer` (`20261212T122112Z-2931401`), the declared course
override and pose at 499 are prepared writes. The ID 2 shot crossed
from layer 1 to 0 at 607 and departed at 984. The original ground
query passes a triangle through EBP at `0x41225f`. EDI denotes the
slot. Selection at `0x412264..0x41229b` uses the candidate order and
height. The [edge oracle](../qa_harness/fun_terrain.py) runs RVA
`0x12ad0` on captured candidates, reading ESI at `0x412c9f` or the
miss return at `0x412e43`. Across 481 queries the native ordered
vertex triples and 18 selected edges agreed, including edge 0 on
(16,17,18) at 524 and edge 1 on (147,146,148) at 632. The fixture
covers a single occupied slot and the specific crossing.

Prepared windows additionally compare gameplay placements from the
grid with exact consumer, ordinal, before, return and after. The nine
earlier scripts yielded 1,188 gameplay draws and the deck script adds
116. R20 slot 21 at 596 and R226 slot 11 at 650 both reset the P1
event clock. R226 changes the protection charge to zero at 529 and
back to one at 650. Prepared cosmetics remain outside this comparison.

The [allocator trials](../qa_harness/pool_oracle.py) execute the pinned
RVA `0xf630` with original bucket insertion and cosmetic calls and
synthetic pool layouts. For 19 requests the selected slots were
8, 9, 10, 598, 599, 598, 599, 1, 2, 3, 4, refusal, 599 and six further
refusals. All four layouts compare active counts, eviction, word and
ordered bucket chains after each request. The 600-flag case cannot
evict any object. Natural saturation remains unobserved.

### Shared keyboard control

The first mismatch in `e1-jump` (`20261212T123402Z-2947858`) was
P1 car `+0x89c` at 504. The original returned 24 and the native grid
reported 16. In the seeded profile the action-3 scancodes at file
offsets 921 and 1661 are both `0x39`. P1 also pressed X. As described in
[the keyboard evidence](MCR-13-SPECIAL-ACTIVATION.md), RVA `0x47f50`
calls `0x42a8f0` per participant at `0x447f9b` before the common latch
at `0x4480c8`. An empty extra slot still publishes the button. The
first correction projected one physical keyboard through the initial
bindings. The mismatch persisted until the native sampler ran before
the equipment availability check. The two Space presses at 504 and
534 then matched on both drivers through the 723 samples, including
P1's rejected requests and P0's landing at 574. This covers the seeded
keyboard configuration. Other bindings and long held repeats need
separate evidence.

### Additional witnesses and independent repeats

| Original launch | Case | Observed checkpoint or control |
| --- | --- | --- |
| `20261212T121024Z-2918288` | `e1-pair` | Two owners, activation at 504, both empty at 564, last departure at 1224. |
| `20261212T122127Z-2931917` | `e1-rear` | Three placements at 504, three empty presses at 570. The 116 gameplay and five cosmetic draws agreed. |
| `20261212T123956Z-2954912` | `e1-nitro` | One activation at 504, rejected second press at 534 and continuous countdown through 672. |
| `20261212T124136Z-2957478` | `e1-fragments` | P0 model 6, rear ID 4. All eight fragments appear after the pass at 612. Across 1,363 samples the manager made 2,877 calls with 5,754 predicate results. The last departure was 973. |
| `20261212T114808Z-2897909` | `repeat-n3-busy` | 643 samples with both launch groups, compaction, the replacement and 136 RNG records. |
| `20261212T123535Z-2949785` | `repeat-n3-persistent` | 723 matching samples including contact tests, candidate poses and global order. |
| `20261212T123535Z-2949774` | `repeat-e1-layer` | 1,023 matching samples including pre-pose ticks. The terrain channel hashes agreed. |
| `20261212T124031Z-2955782` | `repeat-n4-keep` | 3,509 then 1,103 matching samples with 69 and 68 RNG records including the initial seed. |

The original executes its own menu and garage navigation. A missed
selection initially yielded the wrong P0 model for `e1-fragments`.
A separate launch stopped in the garage. Two interrupted repeats
provided incomplete evidence. None counted. The input runner now
leaves six seconds per vehicle selector and nine between equipment
clicks for these routes. The authorization and isolation checks still
apply on every launch. The grid is checked against actual parameters
before comparison. The setup uses no post-grid state corrections.

## Readiness validation

For the [checklist](../../docs/QA-OPPONENT-READINESS.md), the unfiltered
`mcr.oracle-suite.v1` certification returned `certified=true` with
74/74 completed and passed. There were 13 synthetic checks, 50 cached
cases and 11 independent repeats. No invalid or divergent cases.
All work packages and all eight scenario rows had empty missing lists.
Filters remain diagnostic only. Use [the suite commands](../../docs/QA-HARNESS.md#run-a-comparison-suite)
to revalidate the candidate. The PR records the tested commit.

Across the 19 input-only Deathmatch grids there were 14,507 samples,
110 ordered pair requests, 6,803 shot advances, 371,864 live object
observations, 2,304 gameplay draws and 921 cosmetic draws. The largest
absolute difference over the per-car projection was below 8.0e-15.
The largest post-sweep shot difference was below 8.35e-7. The ten
prepared motion windows cover 2,619 updates and separately check
1,304 gameplay draws from setup. These totals exclude the two Keep
grids. They measure these observations only.

| Local check | Passed | Registered | Outside the passing count |
| --- | --- | --- | --- |
| dev | 202 | 203 | Historical projection capture absent |
| core | 195 | 197 | Same capture absent, MSD disabled in this preset |
| Python discovery | 315 | 315 | None |
| Clean source export, core synthetic | 13 | 13 | No game data, private traces or emulator needed |

Documentation and preservation checks passed. Both presets ran the
available canonical asset checks. The missing
`native-race-projection-local-capture` and disabled `msd-local-asset`
remain separate from readiness. The local original-block comparisons
used Unicorn 2.1.4. A draft CI skip establishes no result.

### Feedback time

The shared Linux host ran each cached group three times from separate
processes, with DAT verification and JSON output, without Wine or a
concurrent build. The 29 Fun case reports with recorded capture time
range from 155.3 to 403.5 s each. Incremental configure and build took
0.649 s in dev and
0.622 s in core with
no compilation pending. Cold builds and capture time are excluded below.

| Cached case group | Wall time in seconds | Median |
| --- | --- | --- |
| Unchanged seven driving controls | 5.340, 5.526, 4.067 | 5.340 s |
| All 50 cached cases | 55.854, 45.013, 45.802 | 45.802 s |

The previous same-host seven-route median was 5.380 s. The small
difference is within run-to-run variation. Status, tick counts,
per-field statistics, first differences and available native export
hashes were stable across the three runs. For daily iteration select
just the affected case before running the full gate.
