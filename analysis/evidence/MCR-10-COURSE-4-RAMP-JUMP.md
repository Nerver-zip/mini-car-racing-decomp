---
title: "MCR-10 Course 4 Ramp + Booster Jump Evidence"
summary: "Instruction-level trace of the course-4 (A5) east-hill ramp and its three green booster records, the original capture of the resulting large jump, the airborne yaw-snap divergence root cause, and the official original/native compare match over takeoff, the full flight, landing and 510 post-touchdown ticks."
category: evidence
status: current
tags:
  - mcr-10
  - ramp
  - jump
  - booster
  - yaw-snap
  - qa-harness
---

# MCR-10 course 4 ramp + booster jump evidence

Scope: GOAL.md (MCR-10) cases 4 and 5 — the airborne trajectory after
leaving a ramp and landing on the correct surface — verified on the
user-reported dedicated jump on course 4 (A5, DAT resource 4), where a launch
ramp and green arrow boosters combine into a large car jump.

Reference build (hash-pinned):

- `AsphaltDuell.exe` SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

All static statements below are observations of that executable unless
marked inferred or unverified. Captures live under the ignored
`analysis/raw/qa-harness/c4-ramp-jump/`.

## 1. Course geometry and records (observed from the canonical DAT)

Course resource 4 (theme value 4; not the `+0xa10 == 5` special theme, so the
standard booster arming applies). Seven type-3 (green) records; the route
target is the east-hill ramp group:

| Record | Position (x, y, z) | Direction (dx, dy, dz) |
| --- | --- | --- |
| ramp booster 0 | (4.16204, 2.15554, 0.299568) | (-1, ~0, 0.333807) |
| ramp booster 1 | (4.16204, 1.65554, 0.299568) | (-1, ~0, 0.333807) |
| ramp booster 2 | (3.96189, 1.90554, 0.366378) | (-1, ~0, 0.333807) |
| deck boosters (x4) | (0.11..-0.14, 2.0..2.2, 0.5) | (~0, -1, 0) |

- The ramp boosters sit on face 28 of the payload face table
  (x 3.5616..4.75601, z 0.101297..0.5 rising westward). The record z values
  0.299568 / 0.366378 are exactly that face's plane at the record x, and the
  direction `(−1, ~0, 0.333807)` is the face's uphill tangent
  (0.399 rise over 1.194 run = 0.334) — the "arrow" is the ramp surface
  direction itself (observed from the decoded payload).
- The launch lip is the crest cap face 122 (x 3.49794..3.5616, z 0.5), with
  the west descent faces 18/19 (x 2.00007..3.49794, z 0.5..0) beyond it.
- The landing zone (native face 134, x -5.38601..-5.13494, flat z 0) lies
  8.9 units west of the lip; the route then follows the west hairpin and the
  north-south road eastbound.
- The four deck boosters at z 0.5 push south across the layer-1 bridge deck
  (faces 4/5, x -0.386006..0.613994, y 0.10665..3.70665); the flight passes
  above that deck near its apex. They are not armed by this route.

## 2. Function / RVA table (observed unless labeled)

| Function / region | Behavior | Native port |
| --- | --- | --- |
| `FUN_00408470` (`0x408470..0x40857d`) | Booster loop over the type-3/4 record array (`+0x3f20`, count `+0x3f28`, 28-byte records, type at record `+0xc`); hit test `FUN_0040cf60` with radius `0x3dcccccd` (0.1f) and mode -1 (type 3) / +1 (type 4) computed at `0x408542..0x408558`; on hit calls `FUN_0040e480` with the record's direction vector (record `+0xc`) | arming pass in `step_original_vehicle` (`src/simulation/original_physics.cpp`) |
| `FUN_0040e480` (`0x40e480..0x40e544`) | Amplitude A = 30.0f (`0x41f00000`, mode <= 0 / type 3) or -20.0f (`0xc1a00000`); `A' = A * k_drag^2 * [0x45c594] + A / [0x45c3a0]` with `[0x45c594] = 18.0f`, `[0x45c3a0] = 2.0f`; counter `+0xa54 = [ +0x8b8 ] = 120` (or `120/3` with A' doubled when `[+0xa10] == 5`, `0x40e4c3..0x40e50e`); writes all three components `push_vec[i] = A' * direction[i] / 120` at `+0xa48/+0xa4c/+0xa50` (`0x40e51e..0x40e53c`) | arming block, `push_ticks` / `push_vec` state |
| `FUN_00408590` push application (`0x40868e..0x4086ed`) | While `+0xa54 > 0`: `vel_x(+0x738) += push_vec[+0xa48] * (counter / [+0x8b8])`, `vel_y(+0x740) += push_vec[+0xa4c] * (counter / 120)`, counter-- (`0x4086c1..0x4086e7`) | push at the start of the dynamics |
| gravity block (`0x408dbb..0x408e1d`) | `vel_z(+0x748) -= [0x8c0] * [0x8bc] * [0x8a4] / 120`; `pos_z(+0x708) += [0x8a4] * vel_z / 120` | vertical integration in `step_original_vehicle` |
| `FUN_0040a0a0` landing transform (`0x40a385..0x40a506`) | Reads planar `+0x738/+0x740` and vertical `+0x748` velocity, slope magnitude `+0x8ac` and the azimuth terms, restores `pitch(+0x780)/roll(+0x788)`, clears grip `+0x8b4`; divisors `[0x45c4b8] = 3.0`, `[0x45c3a0] = 2.0` | landing block in `step_original_vehicle` |
| neutral-steering yaw snap (`0x408982..0x408a50`) | Gated only on `steer_target(+0x8a8) == 0.0f` and `steer_smoothed(+0x894) == 0.0f` (two `FCOMP` vs `[0x45c358] = 0.0f`, `0x408982..0x4089aa`); no airborne and no speed check; `max_steps = chop(speed * [0x45c470] / [+0x8b8])` with `[0x45c470] = 3000.0`; quantizes yaw by `[0x45c468]` (float-pi double) / `[0x45c3f0]` (2.0) * `[0x45c3b0]` (65536.0), steps toward the nearest 1/32-turn grid point by at most `max_steps` (`0x4089ee..0x408a1e`), rewrites yaw with `[0x45c460] = 6.283185308` (`0x408a2a..0x408a50`) | `original_neutral_steer_yaw_snap` + the `ctrl_steer_target` gate (`include/mcr/simulation/original_physics.hpp`) |
| steering latch `FUN_0040d2b0` (`0x40d2b0..0x40d370`) | Stores the steering target `+0x8a8` (`0x40d2c2`) and throttle target `+0xb78` (`0x40d2c8`) **before** the `+0x7a5` airborne test (`0x40d2ce`); the smoothed steering `+0x894` is written only when not airborne (directly, or recovery-blended via `+0x880` while `+0x878 > 0`); the visual steering angle uses the target (`0x408b04..0x408b22 -> +0x778`) | control latch in `step_original_vehicle` (`ctrl_steer` = `+0x894`, `ctrl_steer_target` = `+0x8a8`) |

### Observed: the booster's z-component is dead storage

A `.text` byte scan finds no `disp32 0x00000a50` anywhere; the only push
readers are `FLD float [ESI + 0xa48]` at `0x4086c1` and
`FLD float [ESI + 0xa4c]` at `0x4086d7` inside the application block. The
`+0xa50` slot that `FUN_0040e480`'s loop writes (the ramp record direction's
`dz = 0.333807`) is **never read**. The takeoff vertical velocity therefore
comes entirely from the ramp slope-following clamp on the climb
(`v_slope` in the ground-contact block), not from the booster's upward
component. The native XY-only push is faithful; a missing-z-push hypothesis
for the jump is disproved. (The two other `0xa48`/`0xa4c` byte-scan hits at
`0x407430`/`0x404906`-region addresses are the immediates of
`MOV dword ptr [ESP + 0x48], 0xa` instructions, not references.)

### Observed: the dynamics vertical velocity is `+0x748`

The gravity block subtracts from `+0x748` and the landing transform reads
`+0x748` (`0x40a439`) and writes it (`0x40a4c4`). The QA telemetry record's
`vel_z` slot previously sampled `car+0x720`, a member of a decaying seed
triple (`+0x710/+0x718/+0x720`; at spawn ~-307 and never the motion
velocity). Telemetry semantics version 2 (below) samples `+0x748` instead.
The `vel_x`/`vel_y` slots still sample the seed triple and are never
compared; motion planar velocity lives at `+0x738/+0x740`.

## 3. Capture and scenario (Phase A)

- Scenario fixture (tracked):
  `analysis/qa_harness/scenarios/c4_ramp_booster_jump.json` — a planner
  route (233 six-tick spans, 1398 ticks) from the start east along the south
  road, the northeast checkpoint curve, west along the north road over the
  three ramp boosters, the crest launch, the west hairpin and the eastbound
  north-south road. Captures at ticks 60..1397 bracket takeoff, apex,
  landing and the post-landing window.
- The route seed came from `mcr_hazard_planner ... 4 2 3` (target
  `(4.16204, 2.15554)`, best distance 3.57623 with the greedy beam, NOHIT)
  and the working route from the waypoint mode
  (`PLANNER_TARGET` through 14 road waypoints, `WAYDONE ticks=1398`).
  The planner disables nothing on this course: only the seven type-3
  records exist and barriers come from the face table, so the capture runs
  the real Time Trial session with all records active.
- Original capture (ignored, retained):
  `analysis/raw/qa-harness/c4-ramp-jump/original/` — classification
  `valid_drive`, 360 pre-green records + 1398 contiguous 120 Hz sim records,
  12 pre-HUD frames, `MCR-ORIGINAL-REPLAY` trace, telemetry semantics
  version 2. The isolated headless smoke test passed before the session.
- Telemetry semantics version 2 (this note): the record's `0xfe` slot now
  samples the booster push counter `car+0xa54` (formerly the coordinator lap
  total `coord+0x41420`; the driver lap copy remains at `reserved0`,
  `car+0xac8`), and the `0x58` `vel_z` slot samples `car+0x748`. The
  compare gates the `booster_push_ticks` and `vel_z` channels on the
  manifest's `telemetry_semantics >= 2` so pre-extension captures keep
  their recorded field meanings.

## 4. Jump timeline (observed; aligned sim tick k = original k = native k+1)

| Event | Tick | State (original = native) |
| --- | ---: | --- |
| booster first arms (counter 120) | 704 | x 4.545 on face 28, grounded, speed 2.10 |
| re-arm through the record group | ..733 | counter refills to 120 at each record hit |
| takeoff (airborne flag set) | 735 | x 3.536 on the crest cap (face 122), z 0.5075, vel_z 1.5066, push 118, sliding |
| apex | 795-796 | x -0.140 (over the bridge deck), z 0.8795770, vel_z ~0.0066 |
| landing (single ON_GROUND tick) | 887 | x -5.341, z 0.000, landing transform vel_z +0.7148, grip cleared |
| post-landing bounce (airborne) | 888..892 | yaw self-centering snap steps -124, -121, -121, -120, -110 units and freezes exactly on the 10240/65536-turn grid point (0.981747704375) |
| hairpin wall graze | ..979 | health 80 -> 70 both sides |
| landing + 360 | 1247 | grip 1 both sides, still within tolerance |
| run end | 1397 | x -2.35 on the eastbound road, z 0.5 |

Flight length 151 airborne ticks, peak z 0.8796, 8.9 units of westward
ground covered, max speed 8.2646 (the push decays to 0 at tick 852 mid-flight).
Pitch matches to 8.9e-7 and roll to 2.6e-6 over the entire run (including
the airborne pitch integration and the landing snap: tick 735
pitch 0.23612538166344166 / roll 0.2087162733078003 on both sides, tick 887
both at 0 after the transform).

## 5. Root cause of the first divergence (Phase B, observed)

Baseline compare (before any fix): raw planar pose and speed MATCH over the
whole run; first divergence tick 890, channel `rel_yaw_rad`
(orig 1.00380 vs native 1.02700, diff 0.0232 > 0.02).

The original's self-centering yaw snap (`0x408982..0x408a50`) has **no
airborne check**: with steering neutralized by the tick-888 input latch, it
kept stepping the airborne yaw toward the 1/32-turn grid after the landing
bounce. The native port had added `state.airborne_flag == 0U` (and a
`speed > 0` early-out) to the gate, so the native froze the yaw one snap
step in. The observed original sequence is reproduced bit-exactly by the
reconstructed recurrence
(`original_neutral_steer_yaw_snap`, unit test
`test_neutral_steer_yaw_snap_course4_recurrence`):

| tick | pre-snap yaw | speed | max_steps | step | post-snap yaw |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 888 | -5.24434900758403 | 4.9993 | 124 | -124 | 1.0270001376235351 |
| 889 | 1.02700013762354 | 4.8707 | 121 | -121 | 1.0153994079136353 |
| 890 | 1.01539940791364 | 4.8483 | 121 | -121 | 1.0037986782037354 |
| 891 | 1.00379867820374 | 4.8263 | 120 | -120 | 0.9922938222930908 |
| 892 | 0.99229382229309 | 4.8046 | 120 | -110 | 0.981747704375 (grid 10240) |

Fix: remove the airborne and speed gates from the snap
(`src/simulation/original_physics.cpp`, now calling
`original_neutral_steer_yaw_snap`). This is an original-derived correction,
not a tolerance: the x86 block's only gates are the two zero-steering
comparisons, and the rewritten yaw keeps the quantize+wrap semantics at
`max_steps <= 0` (dq == 0) as in the original.

### The gate needs both steering fields (observed on the course-10 bridge)

The first version of the fix (smoothed steering only) regressed the
course-10 bridge round trip: its raw-pose MATCH lost a `rel_yaw_rad`
divergence at tick 2752. The bridge route goes airborne at tick 2748 with
latched steering 0 while the scenario span turns to steering +1 at the same
tick. `FUN_0040d2b0` stores the steering **target** `+0x8a8`
unconditionally at `0x40d2c2` — before the airborne test — so the original
latches target +1 / smoothed 0 at tick 2748 and the snap gate (target ==
0 **and** smoothed == 0) turns off: the original freezes the yaw at
4.667041 across ticks 2749..2752 instead of snapping. The course-4
post-touchdown window holds neutral steering in both fields, so the
original keeps snapping there. The native now models the target
(`ctrl_steer_target`) latched every 6-tick call and gates the snap on both
fields; the visual steering angle also follows the target
(`0x408b04..0x408b22 -> +0x778`). With the complete gate the bridge round
trip MATCHes the original over all 6450 ticks — the long-standing
tick-5639 second-east-U-turn divergence is gone as well (it was the same
snap behavior).

## 6. Official compare (Phase C, observed)

`mcr_qa_harness.py compare --original-run .../c4-ramp-jump/original
--out-dir .../c4-ramp-jump/compare-final` (1398 aligned ticks):

- **Raw world pose: MATCH within tolerances** — channels `raw_planar_pos`
  (tol 0.05), `raw_yaw_rad` (0.02), `raw_pos_z` (0.05).
- **Spawn-relative kinematics: MATCH within tolerances** — channels
  `rel_planar_disp` (0.05), `speed` (0.10), `rel_yaw_rad` (0.02), `vel_z`
  (0.10, sampling `car+0x748`), `booster_push_ticks` (exact; push counter
  `car+0xa54`).
- Peak absolute deltas: raw pos 0.000062 (tick 968), speed 0.000250
  (tick 698), yaw 0.000013 rad, **pos_z 0.000024** (tick 880, mid-flight),
  **vel_z 0.000074** (tick 697), planar velocity 0.000236.
- The post-touchdown window is covered through tick 1247 (= landing + 360)
  and in fact through the full 1397 (= landing + 510), including the
  tick-~979 hairpin wall graze (health 80 -> 70 on both sides).
- Frame triptychs at 60..1397: MAE 0.21..0.49 RGB, at most 0.49% of pixels
  with a channel difference > 8 (telemetry-locked pre-HUD frames; the
  residuals are render-level, consistent with the retained capture battery).

Takeoff/landing state fields matched per the vertical-channel table: XYZ,
vertical velocity, layer byte, contact flags, grip, push counter, pitch/roll
(sampled rows in `diff_report.md`).

### Face identity caveat (observed, documented)

The original's `car+0xb64` (telemetry `ground_face_idx`) does not use the
payload face-table numbering: at the landing tick the original reports 7
while the native selects payload face 134, at identical position, ground
height, slope and time. Landing-surface equality is therefore verified
geometrically (same position/height/slope/landing transform) rather than by
index equality; the `+0xb64` numbering remains unverified. The layer byte
(`car+0xb60`) does match on both sides of the landing.

## 7. Course-24 residual (stop-rule statement)

The course-24 `left_turn` slope-crest hop's residual (~0.001/tick
reverse-phase drift from tick 223, tick-283 wall graze) is **not the same
root cause**: that run's post-landing window holds a nonzero latched
steering value (`up,left` spans), so the neutral-steering yaw snap is gated
off in both the original and the native there, and the drift appears in the
signed-speed channel rather than yaw. It remains a separate open item, out
of this goal's scope.

## 8. Regression battery (Phase D, observed)

`compare --original-run` re-verification of every retained capture against the
final native (after both the snap-gate fix and the target latch):

- **All GOAL-listed regression runs MATCH** (raw pose + kinematics): the
  batch straights/turns/chicanes (courses 3/9/14/19/24/29/33), boosters
  c20/c23 (red and rev), glue c23, hazards (oil c23, type-2 c24 hit and
  near-miss, type-5 c32 pos/zero), off-road c8/c23, wall-hit c0, the
  3468-tick one-lap c0, and the 6450-tick course-10 bridge round trip —
  which now MATCHes the original over **all** 6450 ticks (the former
  tick-5639 second-east-U-turn divergence is gone; peak raw pos 1.1e-4).
- **Course-24 hop**: raw pose MATCHes all 360 ticks unchanged; the
  kinematic channel flags the documented tick-284 wall-graze boundary. A
  HEAD-without-this-work comparison produces byte-identical results, so
  this work does not perturb that separate residual.
- `false-start-c0` / `false-start-long-c0`: the compare flags tick 42-44
  (speed 0.691 vs 0.801) — byte-identical at HEAD. These captures carry
  pre-green motion that a green-start replay cannot align; their verified
  content is the false-start rule (crossing tick, 1,000,000 damage, the
  physics freeze, respawn pinning), not pose-channel parity. They are not
  part of the GOAL's re-verify list.
- `verify-left-turn` (a legacy exploratory false-start capture, not in the
  GOAL list) fails closed on the false-start detector, as designed.
- `ctest --preset dev` 47/47 and `ctest --preset core` 43/43 pass;
  `check_docs.py` passes and `git diff --check` is clean.

## 9. Verification boundaries (unverified / inferred)

- A second model row or variant has not been captured against the original;
generalization of the matched jump beyond course 4 / model 2 / variant 8 is
**unverified** (stated per GOAL.md section 7 phase D item 4).
- The `+0xa10 == 5` arming variant (counter 120/3, doubled A') remains
unmodeled; no A-G course in this battery has that theme (course 4 is
theme 4, observed from the payload).
- The face-id numbering of `car+0xb64` is unverified (above).
- The bridge-deck southbound boosters (records at z 0.5 pushing -y) are
observed in the payload but not armed by this route; the deck-edge launch
they imply is unverified.
- Frame comparison is telemetry-locked pre-HUD imagery, not a
renderer-parity claim.
