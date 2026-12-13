---
title: "MCR-12 natural CTF pickup and capture"
summary: "A target-guided but state-unmodified one-player original run records a world-41 CTF pickup, capture point, and objective relocation, with a narrow native replay of both event boundaries."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - capture-the-flag
  - runtime
---

# MCR-12: Natural Capture the Flag pickup and capture

- Investigation date: 2026-12-03.
- Exact edition: canonical Asphalt Duell mounted read-only at `/mnt/asphalt`.
- ISO SHA-256: `13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee`.
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- QA shim SHA-256: `dec5e29e8e377d2fe0a6ae81e66d991d8a05dc829b2569b56836e1eec4d3b36e`.
- Relevant RVAs: `FUN_0040cf60` (`0xcf60`), caller `FUN_0040f900`
  (`0xf900`), dispatcher `FUN_0040fcd0` (`0xfcd0`).
- Classification: observed original world-41 one-human CTF pickup, scoring,
  and relocation; native replay agrees at the sampled pickup and final
  crossing boundaries. Full driving, placement RNG, and other worlds remain
  unverified.

## Question

Can the original CTF pickup and capture path be reached by driving through the
game, and do the native contact and swept-crossing paths produce the same
sampled state transitions?

## Original runtime observations

Run `20261203T230846Z-2352065` used the isolated headless runner, passed its
display-isolation smoke test, and entered one-player CTF on world 41. The QA
controller read the instrumented objective coordinates and sent only steering
and throttle key input. It did not write vehicle pose, objective, carrier,
score, timer, or other game state. The starting profile was a synthetic
one-driver fixture; the user's profile was restored byte-for-byte. This is a
target-guided natural interaction through original vehicle physics and
collision, not unaided human play and not a state-prepared pickup.

The original flag started at `(3.28125, -3.75, 0)`. The captured contact
boundary was:

| Coordinator tick | Vehicle XY | Carrier | Score | Flag XY | Observation |
| ---: | --- | ---: | ---: | --- | --- |
| 614 | `(3.37337583, -3.57813792)` | none | 0 | `(3.28125, -3.75)` | Not collected. |
| 615 | `(3.36718046, -3.59368112)` | 0 | 0 | `(3.36718035, -3.59368110)` | Picked up; the objective then follows the carrier. |
| 921 | `(5.37545783, -2.33631355)` | 0 | 0 | follows carrier | Still carrying before the crossing update. |
| 922 | `(5.37872553, -2.31990006)` | none | 1 | `(-2.34375, -0.9375)` | Capture scored and a replacement objective appeared. |

The captured world-41 kind-2 segment used by the native world is
`(3.0392499, -2.25282526)` to `(6.03924465, -2.24717426)`. The original state
changes show that the carrier crossed the valid capture area, received one
point, and lost the carried state on the same coordinator update. The trace
contains 925 post-update samples, ticks 0–924. It is a single world and one
controlled run; it does not establish every direction, line, or mode.

## Static REA evidence

REA analyzed the exact executable SHA above and returned these retained
Evidence records in the ignored local bundle
`analysis/raw/rea/mcr12-fun-contact-20261203/evidence.json`:

- `ev_21f79408c9d255bd83ffd3267463e04e5eb16262c3773667708d85cf5386e60f`:
  disassembly of `FUN_0040cf60`. The active-object guard and object-contact
  test are within `0x40cf60..0x40d180`; the vertical dot is accepted in
  `[-0.02, +0.02]`, and the final transformed XY radius comparison is strict.
- `ev_a6fac0ea41fbad452a0f4d1ea9604e22830b58d4412f48881d8a85dd75f3b4f3`:
  `FUN_0040f900` iterates active object/vehicle pairs, calls the contact test
  at `0x40f9d0..0x40f9f4`, then dispatches a successful interaction at
  `0x40fa12`.
- `ev_761aac78f62010182df42629f3f64b9e00b08af8afd24e3e8e769965df5c043a`:
  `FUN_0040fcd0` dispatches the interaction. Its flag branch at
  `0x410083..0x4100ad` deactivates the ground object, copies its XYZ to
  coordinator `+0x58e4`, and writes the vehicle index to `+0x58e0`.

This instruction evidence describes the path; it does not itself observe the
runtime event. The original state trace provides that runtime evidence.

## Native comparison

`tests/fun/fun_flag_world_test.cpp` now replays the captured contact and capture
windows through the native `FunFlagWorld` and shared
`original_object_contact()` implementation. It uses the original captured
vehicle values `+0x7e0 = 0.0452568382`, `+0x7e4 = 0.5072847605`, and
`+0x80c = 0.0892138705` for the contact and probe dimensions.
Correction (round 211, [MCR-13-REAR-POOL-LIMITS.md section 23](MCR-13-REAR-POOL-LIMITS.md#23-course-hazard-oil-capture-flag-and-object-contact-formula-round-211)):
the contact reach uses `+0x7e0` (0.0452568) plus the object radius 0.05; `+0x80c` is the
half-length used by the probes, not the contact extent. The test's values are unchanged.

The test rejects the tick-614 pose, accepts tick 615 with score 0, keeps the
carrier through tick 921, and on tick 922 checks score 1, carrier cleared, and
the observed replacement coordinate. The test resets probe history before
the final three-sample window because it intentionally omits the intervening
poses. It therefore verifies those sampled state boundaries, not a continuous
native-versus-original vehicle replay, the candidate generator, or RNG parity.

The earlier natural pickup run separately placed the flag at
`(2.34375, -5.15625, 0)` and matched no pickup at tick 730 followed by carrier
0 at tick 731. Across these CTF runs the observed initial objective positions
differ; the runs do not establish a reproducible seed or complete random
sequence.

## Countdown contact and same-update capture (2026-12-07)

Question: is flag contact accepted before green?

Run `20261207T032841Z-2494655` (Keep, variant 2, world 41, one driver, shim DLL
`45135e61...`, smoke passed, profile restored) used `FUN_PREPARE_PICKUP=1` with
the new `FUN_PREPARE_PICKUP_TICK=200`. Car 0 was placed on the generated
objective `(1.875, 0.0)` before the tick-200 update. Countdown stage 1 spans
ticks 119 to 238 and green begins at 359. Observed: car active `+0x795` was
already 1 at tick 0. At tick 200 the original recorded carrier 0, score 1 and
counter 239. The counter then decremented during the countdown and produced
periodic awards at 440, 681, 922 and 1163. Remaining time stayed 7200 until its
first decrement at tick 359, the green tick. This is an accepted countdown
pickup with a prepared position. It is not evidence about a natural approach,
and it does not show a bounded frame-level contact order.

Native source check, read-only: `FunFlagWorld` pickup contact is gated on
`car_active` only (`src/simulation/fun_flag_world.cpp` line 65). It has no
countdown or green-stage condition. This agrees with the countdown observation,
but no native countdown fixture was run.

A CTF prepared pickup at the objective (run `20261207T031041Z-2470061`) produced
score 1 and a relocated objective in the same post-update row at tick 500,
without a sampled carrier 0 row. Because the teleport swept across the kind-2
capture line, the carrier was accepted and scored in one update. See
[MCR-12-FUN-TIME-LIMIT](MCR-12-FUN-TIME-LIMIT.md#expiry-while-carrying-2026-12-07)
for the approach variant that avoids this.

## Remaining gaps

- Keep pickup and repeated periodic scoring are covered by the separate
  [natural Keep evidence](MCR-12-FUN-NATURAL-KEEP.md), including thirteen
  periodic awards in one target-guided world-41 run.
- The same Keep run later observed natural carrier loss, objective replacement
  and a 120-update respawn; see the [carrier-loss evidence](MCR-12-FUN-KEEP-CARRIER-LOSS.md).
- Worlds 42 and 45 each have one natural capture and world 51 has a second
  pickup and capture (2026-12-07 section below). Initial candidate ordering, the
  shared RNG sequence, and retry exhaustion remain open.
- The native race still does not have a complete original-versus-native
  physics trajectory comparison for this driven run.
- Screenshots are retained only in ignored local raw data; this note uses the
  state trace and does not publish original game imagery.

## Reproduction and retained artifacts

The run used `analysis/raw/qa-harness/fun-natural-pickup-20261203T232000Z/drive_to_flag.py`
with config SHA-256
`55a1ae1ebf8a58515202ed79cd8adb579d7614e6c14df20f272f2befc594e926`.
The trace files are under
`analysis/raw/qa-harness/fun-natural-pickup-20261203T232000Z/interactive-crossing-session/qa-io/`:

- `fun_state.bin`, 85,100 bytes, SHA-256
  `be548a93752ab9c8d617f14b6d17d21daf70b255ee69d607fe31a0f1c6f012d6`.
- `telemetry.bin`, 473,600 bytes, SHA-256
  `1b2c70799975f46f801493b3cb059d8a953b8cc79c0ac926e06867446794ab89`.
- `fun_launch_car.bin`, 1,312 bytes, SHA-256
  `918edad6003ed258570865f5ac396ff9b518a0ae4dd6348f49118dfa13963998`.

The profile backup and restored installed profile both hash to
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
The synthetic profile fixture hashes to
`17f794f9752f355c955e28941685acc766ac6734e66a40936f684e8d4e5cd82c`.
The isolated runner recorded the matching mounted/repository executable and
DAT hashes and exited cleanly. Reproduce the native replay with:

```sh
cmake --build --preset dev --target mcr_fun_flag_world_tests
./build/dev/mcr_fun_flag_world_tests
```

## Driven CTF attempts on worlds 44 and 51 (2026-12-07)

Question: does a target-guided, state-unmodified driver reach a natural CTF
pickup and capture on worlds distinct from 41?

- Executable SHA-256 `75df2508...`, DAT `0ee5d9ef...`, ISO `13eec494...`, QA
  shim `2954d8bd...`, isolated smoke passed (`20261207T040154Z-2530346`).
  Driver: `analysis/raw/qa-harness/mcr12-ctf-natural-20261207/drive_fun_natural.py`
  (SHA-256 `d4fa30c0...`). It reads telemetry and `fun_state.bin` and sends only
  6-tick steering/throttle steps. Profile: the synthetic fixture, restored by hash.
- Route: the world-41 CTF clicks, plus right-arrow clicks at `(510,239)` per
  world, then confirm at `(443,449)`. Mode variant 1 (CTF) was checked at tick 0.
- Capture segments from the datfile kind-2 entry (observed, via a decoder
  copy): world 44 `(-0.48375,0.59001)`–`(0.51625,0.59001)`; world 51
  `(7.77481,0.12425)`–`(8.77481,0.12575)`.

| Run | Initial flag XYZ | RNG state (calls) | Pickup tick | Capture | Outcome |
| --- | --- | --- | ---: | --- | --- |
| `w44-ctf-run1` | (4.21875, -6.5625, 0) | 2508200624 (169) | 2094 | none | Wall-pinned near (4.0, -1.0) for about 1,800 ticks; health fell 60 to 3; destroyed at 3953 (health -1); carrier cleared at 3954 with no score; cap 6900. |
| `w44-ctf-run2` | (3.75, 7.96875, 0) | 2082072565 (117) | 3282 | none | 103 recovery manoeuvres; carried about 3,600 ticks; cap 6900 with no score. |
| `w51-ctf-run1` | (-3.75, -2.34375, 0) | 2500527960 (93) | none | none | Wedged near (7.7–8.0, 0.8–1.0) from about tick 384; 109 recoveries; cap 6900. |

Observed: the world-44 flag was driven to and picked up in two runs, without
state writes. The driver's stuck test in run 1 used speed magnitude, which
stayed above its threshold while the car wedged; run 2 used displacement.
Inferred: the run 1 carrier loss was destruction, from health reaching -1 on
the previous update. Neither run captured, so no replacement location or
capture tick was obtained, and the RNG-equality question stays open. Worlds 44
and 51 both need path planning around the course walls; the target-heading
controller does not provide that. Keep-mode pickup on 44/51 and the Keep
score-limit options mapping were not attempted in this session. Traces are
under the ignored `analysis/raw/qa-harness/mcr12-ctf-natural-20261207/`
(about 5.9 GB including frame PPMs).

## Wall-aware route driver: worlds 44 and 51 (2026-12-07)

Question: can a controller that follows a wall-aware route over the decoded face
graph complete natural CTF pickups and captures on worlds 44 and 51, and do the
replacement and initial placements match the native candidate selection?

- Binary: executable SHA-256 `75df2508...`, DAT `0ee5d9ef...`, ISO `13eec494...`;
  isolated smoke passed (`20261207T043050Z-2570508`) before every launch.
- Controller: `analysis/qa_harness/fun_ctf_route_driver.py` (reads only
  `telemetry.bin` and `fun_state.bin`; writes no game state). Planner:
  `fun_course_route.py` over the native course dump (`course_graph_dump.cpp`).
  Profile: the synthetic fixture, restored by hash after each run.
- Runner evidence IDs: world 44 final `20261207T044648Z-2589364` (run dir
  `mcr12-route-w44-r3`), world 51 `20261207T050635Z-2613065`
  (`mcr12-route-w51-r3`). Earlier revisions: `mcr12-route-w44-r2`
  (`20261207T044135Z-2582965`, no pickup) and `mcr12-route-w44-r1` (killed,
  wrong-direction start).

Observed (`fun_state.bin` words 10-12, 15, 19-22; `events.jsonl`):

| Run | Event | Tick | Value |
| --- | --- | ---: | --- |
| w44 | start flag | 0 | (4.21875, 0.9375, 0); RNG 1181697769 (calls 209); selected face 298 |
| w44 | pickup 1 / capture 1 | 2040 / 3384 | score 1; replacement (0.46875, -2.34375, 0), RNG 869792208 (calls 218), face 40 |
| w44 | pickup 2 / capture 2 | 3834 / 4602 | score 2; replacement (2.8125, 8.4375, 0), RNG 4280380423 (calls 223), face 118 |
| w44 | pickup 3 / capture 3 | 5772 / 6630 | score 3; replacement (5.625, -6.09375, 0), RNG 441961938 (calls 228), face 433 |
| w51 | start flag | 0 | (-1.875, 2.34375, 0); RNG 3828788789 (calls 73); selected face 12 |
| w51 | pickup / capture | 1404 / 2400 | score 1; replacement (-7.03125, 0.46875, 0.43562), RNG 1119392808 (calls 78), face 21 |

Carrier clears on the same update as each score in both worlds. Each capture
advanced the RNG call counter by exactly one. World 44 meets goal 2: three
consecutive captures, and the four objective locations (initial and three
replacements) are pairwise distinct, so no replacement repeated a previous location.

Native check (read-only probe `analysis/qa_harness/fun_candidate_probe.cpp`,
candidate lists built by `build_fun_objective_candidates`): with
`v = (state >> 16) & 0x7fff` and `index = v * count / 32767` (the code in
`fun_objective_candidates.cpp` and `FunFlagWorld::place`), taking `state` as the
recorded word 21, the native candidate at that index has the recorded selected
face and the exact recorded XYZ for all six placements: w44 initial (index 281,
face 298), w44 replacements (206, 507, 105 → faces 40, 118, 433), w51 initial
(263, face 12), w51 replacement (175, face 21). Candidate counts 511 and 336 match
word 20. Inferred: word 21 is the state after the placement draw. This is a
consistency check on six placements, not an RNG-trace comparison; no discrepancy
was found. The label `0x46f1ec` was not located by me.

World 51 stall (observed, controller defect): after the capture the car reached
(-7.34, 0.45) on face 283, about 0.31 units from the replacement on face 21, and
stopped (speed near 0) from about tick 5000 to 6900. The flag is on a ramp face
(heights 0 to 0.5) adjacent to the flat face 283; the car sat on the far side of
the shared edge. Stuck recovery is disabled within 0.6 units of the goal, so it
did not run. Totals: 16 recoveries, 471 turnaround ticks, no second pickup.

Not attempted: goal 3 (Keep pickup on 44 or 51) and goal 4 (Keep options
mapping). Frames: the shim still writes one PPM pair per step; they were deleted
after these conclusions were recorded.

Unverified: a native RNG-trace comparison (no `fun_rng_calls` log in these runs);
car-physics agreement (the driver reads state and does not compare trajectories);
world 51 second and third captures; world-51 stall recovery.

## Natural CTF captures on worlds 42 and 45 and a second world-51 pickup (2026-12-07)

Question: does the wall-aware route controller reach a natural CTF capture on a
world not yet driven (42 or 45), and does it complete a second pickup and
capture on world 51 after the stall-recovery threshold change?

- Binary: executable SHA-256 `75df2508...`, DAT `0ee5d9ef...`, ISO `13eec494...`;
  QA shim DLL `2954d8bd...`; isolated smoke passed before each launch.
- Controller: `analysis/qa_harness/fun_ctf_route_driver.py --world N --captures K`,
  unchanged route (the Minutes route). Stuck recovery is now active when the goal
  is more than 0.25 units away (`RECOVERY_MIN_GOAL`), down from 0.6. Frames are
  deleted after each step. The controller writes no game state.
- Scope note: these CTF runs select Minutes, not Score. Each start event records
  `score_limit 0` and `configured_time 7200`; the 7200-tick time limit was not
  reached before the 6900-tick cap in any run. The earlier world-44 and world-51
  route runs above used the same Minutes route.
- Event ticks come from the per-update `fun_state.bin` rows (see the Keep section).

| Run (runner id) | World, start flag | Pickup update | Capture update | Replacement flag | RNG calls |
| --- | --- | --- | --- | --- | --- |
| w42-r1 `20261207T094848Z-2934612` | 42, (7.5, -7.5, -0.25) | 2678, health 60 | 4573, score 0 to 1, carrier clears on the same update | (8.90625, 4.6875, 0.25) | 169 to 170 |
| w45-r1 `20261207T095230Z-2938925` | 45, (-2.8125, 4.21875, 0) | 2723, health 52 | 4879, score 0 to 1 | (5.15625, 0, 0) | 213 to 219 |
| w51-r4 `20261207T094357Z-2928731` | 51, (-6.09375, 0.46875, 0.12) | 2315, health 60 | none: health 60 to -1 at 3116, carrier cleared at 3117 with no score | (6.09375, 3.28125, 0) | 101 to 114 |
| w51-r5 `20261207T095623Z-2943204` | 51, (7.03125, -3.28125, 0) | 1394; then 2814 (second pickup) | 1861 (score 1); 3548 (score 2) | (2.8125, 3.28125, 0); then (-6.09375, 0.46875, 0.12) | 105 to 106; 110 to 111 |

Observed:

- World 42 and world 45: one natural capture each. The capture point scored one
  and the carrier cleared on the same update; the run ended at that capture
  (`--captures 1`).
- World 51, r5: the first capture is followed by a second pickup at 2814 and a
  second capture at 3548, which meets the second-pickup goal. Three recoveries
  fired at goal distances 0.31, 0.54 and 0.41 units (ticks 2376, 2520, 2724).
  The old 0.6 cutoff would have suppressed all three. The car reached the flag
  and was picked up at 2814, after the third recovery; one more recovery (2832)
  came after the pickup. This is one run, so it does not isolate the threshold as
  the cause.
- World 51, r4 (same controller, different flag): the car picked up the flag at
  2315, took damage (health 51 at 2322, 49 at 2353, then 60 at 2468, the cause of
  the rise not identified), and was destroyed at 3116 while carrying. The carrier
  cleared without a score at 3117. It did not recover a flag for the rest of the
  6900-tick run, with 39 recoveries and no pickup after 3117.
- RNG: each capture advanced the counter by one in w42 and in both world-51
  captures. In w45 the counter advanced by six between the pickup and capture, and
  in w51-r4 by thirteen between the pickup and destruction. These extra calls are
  not explained; other placement draws during the carry are plausible but
  unverified.

Limits: one run per world except world 51 (two runs); the car is not compared with
a native trajectory; the RNG-trace comparison (`FUN_RNG_TRACE`) was not run, so
the replacement candidates were not checked against the native selection for
these worlds.

## Score-limit CTF captures on worlds 43 and 46-49; world 50 blocked (2026-12-07)

Question: does the wall-aware controller reach a natural CTF pickup and capture
with the Score limit on worlds 43 and 46-50, and does native candidate selection
reproduce each recorded placement?

- Binary and inputs: executable SHA-256 `75df2508...`, DAT `0ee5d9ef...`, ISO
  `13eec494...`, QA shim DLL `2954d8bd...`. The isolated smoke passed before the
  first launch (`20261207T101301Z-2964201`); the runner executes it before each
  game and stops otherwise, and every run launched. After each run the repository
  and mounted executable and DAT hashes matched, and the profile was restored by
  hash (`PROFILE_RESTORED True` in all ten runs).
- Route: the unchanged controller (`fun_ctf_route_driver.py`, `--captures 1
  --max-tick 6900`) with the Minutes click `(199,225)` replaced by the Score radio
  `(199,193)` and the slider click `(245,299)` in the Keep route's order. The
  wrapper is local and not committed (`analysis/raw/qa-harness/mcr12-score-tools-20261207/ctf_score_wrapper.py`).
  Every start event reads `score_limit 1` and `configured_time 0`: the CTF slider
  default stores its value times one (the late-score note), so the first capture
  ends the match.
- Placement check (`verify_rows.py` in the same folder): derived from every
  update of `fun_state.bin`, not the driver's 6-tick samples, which can lag an
  event by up to six ticks. The driver tick is given in brackets. The native
  selection uses `index = (((state >> 16) & 0x7fff) * count) / 32767`, with the
  recorded word 21 as state, word 20 as the count, and the copy of
  `fun_candidate_probe.cpp` in that folder that also prints Z (the repository
  probe prints X and Y only).

| Run (runner id) | World | Start flag XYZ (RNG calls, count, face; index) | Pickup update (health) | Capture update | Replacement XYZ (face; index; RNG calls) |
| --- | ---: | --- | ---: | ---: | --- |
| `w43-r1` `20261207T101330Z-2964838` | 43 | (-8.90625, -0.9375, 0) (205, 760, 793; 356) | 2388 (53) [2388] | 3890 [3894] | (-8.4375, -0.46875, 0) (984; 377; 217 to 218) |
| `w46-r1` `20261207T101756Z-2973505` | 46 | (1.875, 6.09375, 0) (157, 619, 7; 580) | 1239 (49) [1242] | 1686 [1686] | (-1.40625, -5.15625, 0) (822; 73; 161 to 162) |
| `w47-r1` `20261207T102056Z-2977650` | 47 | (-1.875, 0.46875, 0) (297, 847, 230; 432) | 1911 (60) [1914] | 3146 [3150] | (-1.40625, 3.28125, 0) (2; 577; 305 to 306) |
| `w48-r1` `20261207T102421Z-2981681` | 48 | (1.40625, 0, 0) (177, 645, 165; 324) | 739 (60) [744] | 1272 [1272] | (-6.09375, -0.46875, 0) (112; 278; 177 to 178) |
| `w49-r1` `20261207T102705Z-2985372` | 49 | (0.46875, -7.5, 0) (65, 349, 171; 11) | 1723 (57) [1728] | 2317 [2322] | (-2.34375, -0.9375, 0) (95; 151; 65 to 66) |
| `w50-r1` `20261207T103015Z-2988953` | 50 | (0.46875, 6.5625, 0) (193, 567, 329; 546) | 1380 (50) [1380] | none | none |
| `w50-r2` `20261207T104146Z-3000999` | 50 | (3.28125, 4.21875, 0) (273, 567, 7; 429) | 3781 (60) [3786] | none | none |
| `w50-r3` `20261207T104631Z-3005762` | 50 | (3.28125, 5.15625, 0) (233, 567, 144; 481) | 1472 (56) [1476] | none | none |

Observed (per-update rows):

- Worlds 43, 46, 47, 48 and 49: pickup, then capture with the score going 0 to 1
  and the carrier clearing on the same update, as in worlds 42, 44, 45 and 51.
  Each capture advanced the RNG counter by exactly one, and the recorded state
  equals one LCG step of the previous row (`state * 214013 + 2531011`).
- Native check: every recorded placement reproduces. The five replacements and
  the five world-43/46-49 starts (faces and XYZ within 1e-6) match the probe
  output at the index above, and the candidate counts equal word 20. No
  discrepancy was found.
- Other draws: in some runs the counter rose by four (not by a placement) while
  the flag did not move: w43 at ticks 1255 and 1872 before the pickup and at
  2938 while carrying; w46 at 1393; w47 at 2075 and 2469; w50 at 837, 2403,
  6568 (r1), 2027, 5281 (r2) and 1879 (r3). Worlds 48 and 49 had none. Their call
  sites are not identified (inferred: other draws on the shared generator). A
  native RNG-order comparison would have to include them.
- Finish: w43, w47 and w49 show `finished 1` on the last recorded row, one step
  after the capture; w46 and w48 stopped on the capture update, so no finish row
  exists.
  No native score-limit comparison was made.

World 50 (blocked after three attempts; the stall is diagnosed and the capture is
achieved in the next section, 2026-12-07 lane hold):

- Attempts differ in the flag placement and in the controller's `LOOKAHEAD`
  constant: r1 0.5 (the repository value), r2 0.25, r3 1.0. The variants are set
  in-process by `ctf_la_wrapper.py`; the controller source is unchanged. Each
  attempt picked up the flag but none captured before the 6900-tick cap.
- Observed: after pickup each run returned to the same stall zone. The car stopped
  near (-1.4, 2.1), was recovered repeatedly (20, 32 and 15 recoveries, each at
  less than 0.08 units displacement in 60 ticks), and later replanned from face 80
  near (-1.4, 6.5).
- Offline planner check (no Wine): from (-1.4, 2.1) the face path crosses face 2
  at the edge y = 1.375 (no barrier flag, flat vertices), enters a stepped corridor
  between x = -2.375 and -0.375, and reaches the capture midpoint (-1.375, 0.375).
  The dump gives no reason for the stop at y = 2.1.
- Inferred: a physical obstacle absent from the face dump, or a controller limit.
  Unverified. The world-50 capture and replacement remain unobserved.

Limits: one run per world except world 50 (three) and world 51 (two); the Score
route and the replacement check are the only changes from the Minutes runs; no
native trajectory comparison; no `FUN_RNG_TRACE` run, so the other draws are not
attributed.

## World-50 stall diagnosis and Score-limit capture with lane hold (2026-12-07)

Question: why did the three world-50 runs stop near (-1.4, 2.1), and does a
corridor-aware steering change give a natural Score-limit capture?

- Binary, DAT and shim: executable `75df2508...`, DAT `0ee5d9ef...`, shim `2954d8bd...`.
  The isolated headless smoke passed before every launch (`20261207T110850Z-3038864`;
  launcher `710d228b...`). Profile restored by hash after each run
  (`f3e2723d...`, canonical).
- Geometry (observed, `course50.txt`, `course_graph_dump`): 410 faces and 404
  vertices, all faces layer 0 with flags 0, all vertices z = 0, 404 barrier edges
  (neighbor < 0). The stall is a stepped two-wall corridor between x = -2.375 and
  x = -0.375 starting at the shared edge y = 1.375. The upper left corner (-2.375,
  1.375) is the endpoint of a diagonal barrier (face 3) and a vertical barrier (face
  47). Faces 2 and 46 share the drivable edge y = 1.375; the dump gives no barrier
  there.
- Stall (observed, `mcr12-ctf-score-w50-r1..r3`, telemetry rows): the car heads
  yaw 4.712 (-y) at speed about 2.0 and loses speed to about 0.3 in one tick at the
  corner. The nearest-barrier centre distance is 0.99 (r1, offset x -1.396, i.e. -0.021 from
  the centre line x = -1.375), 0.995 (r2, offset +0.016) and 0.968 (r3, offset +0.042).
  `wall_drag_timer` stays 0, no object or health change, and the car recovers by reversing.
  No pool object lies near the point: the initial pool (`fun_object_pool.bin`) has
  only definition-9 pickups at other positions, and the solo run has no other cars.
- Controller cause (inferred from the trace, the three offsets above, and the
  deadband code): `STEER_DEADBAND` = 0.10 rad hides a lateral offset up to about 0.05
  units at lookahead 0.5. A full-lock 6-tick steer pulse turns the heading about
  0.11 rad (measured 0.0187 rad per tick at speed 1.0), too coarse for a window of about
  ±0.01 around the centre line. The exact barrier-contact rule is unverified: the car
  passed the lower stair at a nearest-barrier distance of 0.83 (below) without a stall,
  so 0.99 is not a general threshold.
- Revisions (`analysis/qa_harness/fun_ctf_route_driver.py`, opt-in `--lane-hold`;
  default behaviour unchanged): revision 1 applies a steer pulse followed by an
  opposite pulse whenever a barrier is within 1.2 units (lane hold on any leg).
  Revision 2 gates the hold to the carrier leg and heading error at most 0.5 rad.
- Results (observed, same wrapper `ctf_score_wrapper.py` with the Score route):

| Run (runner id) | Flag start XYZ (RNG, index) | Outcome |
| --- | --- | --- |
| `mcr12-ctf-score-w50-lane1` `20261207T111207Z-3048954` (rev 1) | (1.875, -4.6875, 0) (229725632; 233 calls) | Flag far south; 55 recoveries; one pickup at tick 6774; no capture |
| `mcr12-ctf-score-w50-lane2` `20261207T112207Z-3065517` (rev 2) | (-6.09375, -4.21875, 0) (2406137729; 137 calls, index 68) | Pickup tick 1062 (health 40); capture at tick 2304, score 0 to 1, carrier cleared on the same update (draw index 258, 142 calls, face 247 and XYZ match) |
| `mcr12-keep-w50-r1` `20261207T112828Z-3076810` (repo driver, Keep) | (-2.8125, -3.75, 0) (count 567, index 102, face 322 match) | Pickup tick 1041 (score 1, counter 239); periodic award tick 1281 (score 2, counter 240); interval 240 |

Observed for lane2: the capture leg ran through the lower staircase (x near -1.21,
nearest barrier 0.83), not the upper corner that blocked r1..r3; the upper route was
not re-tested. The rows show RNG draws of four with no placement at tick 1706 (carrier
held) and tick 722 in the keep run, as in the earlier worlds. Placement check: start
and capture placements reproduce with the Z-printing probe copy (`probe_z`, same logic
as `analysis/qa_harness/fun_candidate_probe.cpp`, which prints X and Y only).

Limits: one capture and one Keep award; the flag placement differs in every run, so
the lane2 route is not a like-for-like repeat of r1..r3; no native trajectory or
steering-response comparison; lane1 is a failed revision on a different route, not a
control. Frames: about 3.2 GB of PPM frames were written and deleted across the three
runs (`frame_bytes_removed` 2,077,359,330; 694,859,550; 388,038,450); no PPM remains.
