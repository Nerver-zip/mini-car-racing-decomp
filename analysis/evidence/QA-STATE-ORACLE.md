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
