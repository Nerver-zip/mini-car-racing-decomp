---
title: "MCR-10 Time Trial Race Lifecycle (Countdown, False Start, Destruction, Respawn)"
summary: "Static x86 evidence and native reconstruction for the countdown stages, start-line false-start destruction, respawn and finish control lock."
category: evidence
status: current
tags:
  - mcr-10
  - time-trial
  - countdown
  - false-start
---

# MCR-10 Time Trial race lifecycle

Reference: `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
(`objdump -d -M intel`, addresses are VAs). Native code:
`include/mcr/simulation/time_trial_session.hpp`,
`src/simulation/time_trial_session.cpp`; opt-in in
`mcr_race_viewer --drive --time-trial [--time-trial-laps N]`.

## Observed (static x86)

| Routine | VA | Finding |
| --- | --- | --- |
| `FUN_004201b0` | `0x4201bc` | Coordinator tick `[+0x41074]` is incremented first. |
| `FUN_004201b0` | `0x4201c9..0x4201e1` | `FUN_0040d2b0(0,0,0)` zeroes every driver's controls while stage `[+0x41078]` is 0..2, **only when `[+0x16d8] == 2`**. Time Trial setup selects mode 1 (see `MCR-10-START-GRID-DATA.md`), so controls are not locked. |
| `FUN_004201b0` | `0x420512..0x420537` | Per driver: `+0x795 != 0` and `FUN_0040c840` (`health +0x908 < 0`) call `FUN_0040d380`. |
| `FUN_004201b0` | `0x420666 / 0x420685 / 0x420b97` | Order inside a tick: `FUN_0040c8a0` (probe points), `FUN_0040c9f0` (segment tests), then countdown `FUN_00420fb0`. |
| `FUN_00420fb0` | `0x420fb8..0x4210b7` | Thresholds `{120, 240, 360, 480, 1200}`; stage advances while `tick > threshold[stage]`. Leaving stage 0 sets lamp byte `+0x410d2 = 1`, leaving 1 and 2 clears it; leaving 2 plays sound `0x169` and writes `1` into the per-driver array at `+0x2b244` (stride `0x23c`). |
| `FUN_00420fb0` | `0x4210c3..0x42113b` | While stage <= 2: a driver with `+0xad1 != 0` and `+0x795 != 0` gets `FUN_0040ef00(1000000, idx)` then `FUN_0040eb50(8)`; every flagged driver gets `+0x90c = +0x8b8 (120)`; every driver gets lap `+0xadc` and total `+0xae8` tick counters zeroed. Stage 5 becomes `-1` (`0x421154`); `0x420b8b` skips the routine once stage < 0. |
| `FUN_0040c9f0` | `0x40ca28..0x40cbe5` | Two probe segments (`+0x710/+0x714 -> +0x720/+0x724`, `+0x718/+0x71c -> +0x728/+0x72c`) are intersected with checkpoint segments; both parameters must lie in `[0,1]`. A hit stores segment pointer `+0xaf8`, parameter `+0xafc`, clears `+0xad1`, and **sets `+0xad1 = 1` for kind 2 (start/finish)**. |
| `FUN_0040c9f0` | `0x40cbe5..0x40cdb8` | Kind 2 with `+0xad4 == +0xad8` increments `+0xac4` (initially -1), zeroes `+0xadc`, `+0xad4`. Kind 1 increments `+0xad4` when `index-1 == +0xad4`. |
| `FUN_0040c8a0` | `0x40c8bd..0x40c94b` | Probe points are the local vectors `(+0x80c,0,0)` and `(+0x808,0,0)` rotated by the car matrix plus position. The runtime capture below shows the extent is unscaled (`~0.14995`), not `0.7x`. |
| `FUN_0040ef00` | `0x40ef5e..0x40efc3` | `+0x908 -= damage`; `+0xa0c = cause`; `+0xb0c = +0x8b8/3`; calls `FUN_0040c840`. The hit-sound branch only covers `15 < damage < 1000`. |
| `FUN_0040d380` | `0x40d380..0x40d43d` | `+0x795 = 0`, `+0x90c = +0x8b8`, applied inputs retained, `FUN_0040eb50(7)`. |
| `FUN_00408470` | `0x4084a7..0x4084d2` | Dead driver: `+0x90c` decrements; at zero `FUN_0040ab00` runs (or `+0x90c = 1000` when `+0xb0a != 0`). Physics `FUN_00408590` runs only when `+0x795 != 0`. |
| `FUN_00408470` | `0x4084e1..0x408521` | After `+0xac4 >= +0xac8` and `+0xadc > +0x8b8/2`, `+0xad3 = 1` zeroes control values every tick. |
| `FUN_0040ab00` | `0x40ab00..0x40aee4` | Health `+0x908 = +0x904`, velocities and pitch/roll cleared, `+0x795 = 1`; with `+0xaf8` set: `t = clamp(+0xafc, 0.1, 0.9)`, position `lerp(p0,p1,t) - (+0x80c)*(cos,sin)`, yaw `atan2(dx, -dy)`, `Z += 0.2f`. |
| `FUN_004229f0`-area init | `0x42294a..0x42298c` | `+0xad4 = +0xad8 = [+0x8424]`, `+0xac4 = -1`, `+0xac8 = [+0x41420]`, `+0xad0 = 1`, `+0xad1 = 0`, tick = stage = 0. |

Consequence (inferred from the above): the user-observed destruction when
crossing the line before green is a **start-line segment crossing during stages
0..2**, not a throttle test. Control zeroing is a separate mode-2 rule.

## Native reconstruction

`TimeTrialSession` mirrors the sequence above for one driver. The v1 replay
validator does not model it, so it is rejected together with replay
record/playback; the default `--drive` path is unchanged.

## Original runtime observation (observed)

`mcr_qa_harness.py capture-original --scenario false_start --course 0 --model 2`
(isolated Wine; ignored output `analysis/raw/qa-harness/false-start-c0/`,
120 ticks, full throttle through the countdown):

- `sim_tick_index 35`: `crossed_start = 1` (`+0xad1`), `current_health =
  -999920` (= 80 - 1,000,000, the `FUN_0040ef00` damage), `countdown_stage = 0`.
- `sim_tick_index 36`: shim `QA_FLAG_FALSE_START` set, active flag still set;
  the car still moved one more physics step (`pos_y` -2.3960 -> -2.3902).
- `sim_tick_index 37..119`: active flag cleared, `pos` and `speed` frozen
  (physics skipped for `+0x795 == 0`); `driver_race_ticks` stays 0.
- The start gantry segment on course 0 is `(-0.6209,-2.25) -> (0.3791,-2.25)`;
  the car starts at `y = -2.49995` heading +Y. A front-probe extent of
  `0.1460..0.1516` is required for the tick-35 crossing; `|+0x80c| = 0.14995`
  fits, `0.7 * 0.14995 = 0.105` does not (it crossed at tick 42 before the fix).

## Post-green respawn (observed, `false_start_long`, course 0, model row 2)

`mcr_qa_harness.py capture-original --scenario false_start_long` (720 ticks,
throttle for ticks 0..119, ignored output
`analysis/raw/qa-harness/false-start-long-c0/`):

- Stages first appear at records 119 / 239 / 359 (`countdown_stage` 1 / 2 / 3),
  so the coordinator tick at sim_tick `k` is `k + 2`; the session starts at
  tick 1 to match.
- Health `-999920` and `crossed_start = 1` at record 35; the car stays frozen
  and `crossed_start` stays 1 through the whole countdown; `driver_race_ticks`
  stays 0 and reads 1 at record 359.
- Respawn is visible at record 478 (health 80, speed 0, z 0.19979 falling to
  0): position `(-0.021477, -2.39995)` = gantry point at parameter 0.5994 minus
  `+0x80c` along heading, yaw `1.570796327` = `atan2(dx, -dy)`, z lift 0.2.
  All of it equals the `FUN_0040ab00` formula; `course-candidate-local-asset`
  asserts hit tick 35, green tick 359, respawn tick 478 and the pose.

## Verification

- `ctest --preset dev -R time-trial-session`: stage schedule (121/241/361/481/
  1201), zeroed pre-green counters, false-start destruction, pinned respawn
  timer, post-green respawn pose, valid start after green, finish control lock.
- `course-candidate-local-asset` (local DAT only): for all 35 Liga courses,
  full throttle from the Time Trial slot (model row 2) crosses the start line
  between ticks 1 and 300, is destroyed exactly once and respawns after
  green; course 0 must cross at tick 35 exactly as the original capture.

## Limitations (UNVERIFIED / not reconstructed)

- **Partially verified.** Course 0 / model row 2 matches two original captures
  (crossing tick 35, health -999920, freeze from tick 37, stage schedule,
  respawn tick 478 and pose; asserted in `course-candidate-local-asset`).
  Other courses/models, the explosion/lamp/HUD rendering and sounds are
  native-only or unobserved.
- This capture does not exercise the rear probe. [V11](MCR-14-CPU.md#v10-and-v11-late-hard-grids)
  shows that `FUN_00408110` rounds the two signed extents independently.
  On model 1 their magnitudes differ by one binary32 step. The
  [course 30 regression](MCR-14-CPU.md#v17-simultaneous-checkpoint-crossings)
  exercises the ordered spatial-grid candidates from `FUN_0044ce00`.
  Synthetic routes without the index test their explicit list.
- Time Trial lap count `[+0x41420]` is unknown; `--time-trial-laps` defaults
  to 3. `+0xb0a` is assumed 0 (respawn). The no-segment respawn branch
  (face centroid from `+0xb60/+0xb64`) is not reconstructed: the car keeps its
  position and only receives the `+0.2` Z lift.
- Not reconstructed: explosion animation and particles (`FUN_0040eb50`
  tail, `FUN_0040c840` neighbours), sounds, HUD event rendering (message
  ticks are tracked as `hud_event_ticks = 180`), starting-light rendering
  (`FUN_00421170`), best-lap bookkeeping, dead-car physics/coasting, and
  `FUN_0040ef00`'s collision damage callers.
- `+0xb60` is checkpoint-face progress, not the surface layer; the QA
  `orig_layer` telemetry field name is therefore misleading (Gemini note,
  `0x40acdd`; unverified here).

## Hazard / interactive-record dispatch (analyzed, NOT implemented)

Static x86 only (same binary hash). Purpose: map the 28-byte interactive
course records (`record_type` 0..5) to runtime behavior for Increment 4.

| Finding | Location | Status |
| --- | --- | --- |
| Race init walks the record array (`[coord+0x83dc]`, count `[+0x83e4]`, stride `0x1c`) and, for record type 0, 1, 2 and 5, calls `FUN_0040f630(records, kind, layer, -1, 0)` with kind **6, 7, 8 and 12** respectively. Types 3 and 4 (the two booster arrows) are **not** spawned as objects here. | `0x4200d9..0x420190` | Observed |
| `FUN_00421d70` assigns each record's layer (`+0x1a`) from the containing face (`FUN_00409ee0` ground query, `|dz| < [0x45cfa0]`). | `0x421d70..0x421f01` | Observed |
| Object collision dispatch `FUN_0040fcd0` switches on object kind through the table at `0x410134`: kinds 0, 1, 2 -> cases 0..2; 10..13 -> cases 3..6; 20..23 -> cases 7..10; every other key (values above 23 and unlisted keys) -> `0x4100fa`, an empty case. The switch key is the dispatch key stored at `this + 32*def`, not the definition: definitions 6, 7, 8 and 12 use keys 10, 11, 12 and 13 (cases 3 to 6). Correction (round 209): an earlier version of this row said definitions 6, 7 and 8 hit the empty case; see `MCR-13-REAR-POOL-LIMITS.md` section 21. | `0x40fcd0..0x410101` | Observed |
| Case 0 / case 2: `FUN_0040ef00(30 or 40)` then `FUN_0040d190(0.8)` (vertical kick `vz = (fwd . v_planar) * tan(pitch) + 0.8`) and, for case 2, `FUN_0040d1f0(point, 1.0)` (planar impulse away from the object, sets grip `+0x8b4 = 0`). | `0x40fcff`, `0x40fe2c`, `0x40d190`, `0x40d1f0` | Observed formulas; object identity unknown |
| `FUN_0040efd0` sets `+0x888 = 1` and a spin direction `+0x88c = +-1` from the sign of smoothed steering `+0x894` (parity of `forward.x * [0x45c3b0]` when zero). The QA shim labels `+0x888` "oil_spin_active"; the label is **unverified**. | `0x40efd0..0x40f055` | Observed code; semantics inferred |
| `FUN_0040e550` applies 20 damage once and a `+0x7a8` timer of `+0x8b8 / 5` ticks. | `0x40e550..0x40e593` | Observed |

Open: which object kind each of oil / glue / water / green booster / red
booster / mine maps to at collision time (an earlier reading said definitions 6, 7 and 8 hit an empty case in
`FUN_0040fcd0`; that is wrong, they dispatch through keys 10, 11 and 12, see `MCR-13-REAR-POOL-LIMITS.md` section 21), and the booster data path. None of this is
reconstructed natively; no hazard behavior should be claimed from the
`booster_timer` / `oil_spin_*` state fields, whose original-offset names were
chosen by an earlier session without verification. An original QA capture
over a course containing each record type is the next required experiment.

## Barrier collision (damage, ellipse, wall drag): verified against an original capture

Original capture: `mcr_qa_harness.py capture-original --scenario wall_hit
--course 0 --model 2` (isolated Wine, 360 ticks: 60 ticks throttle, then
throttle+left into the left barrier; ignored output
`analysis/raw/qa-harness/wall-hit-c0/`). Observed: one damaging hit at sim tick
133 (health 80 -> 78, speed 1.9169, post-bounce planar velocity
`(0.89319, 0.74653)`), then a second, non-damaging wall contact near tick 219.

`FUN_00409650` damage (`0x409c21..0x409d24`; `.rdata` constants `0.5`, `1.4`,
`0.45`, `10.0`):

```
vnr    = clamp((v . n) / |v|, -1, 0)           // pre-bounce planar velocity
u      = clamp(1 + fwd . n, 0, 0.5) + 0.5      // x87: 0.5 - (-d - 0.5)
raw    = -(u * vnr) * |v|
s      = clamp(raw / (+0xaa8 / 2) * 1.4 - 0.45, 0, 1)
damage = ftol(s * 10 + 0.5)                    // FUN_0040ef00(damage, cause)
```

With `+0xaa8` = `nominal_speed` (3.3583 for row 2) the hit evaluates to 2.6 ->
2, matching the original. (A first draft with `-fwd.n` gave 8; the capture
exposed the algebra error.)

Two further native defects were exposed and fixed by the same capture:

1. **Barrier ellipse.** The fixed `bounding_radius = 0.135`, `aspect = 1.5`
   were wrong. `FUN_00408110` (`0x408168..0x4081b7`) sets `+0x7e0 =
   (maxX - minX) / 2 * scale` (0.06038 for row 2) and `+0x7e4 = +0x7e0 /
   ((maxY - minY) / 2 * scale)` (0.40268), i.e. a car-shaped ellipse that
   reaches `halfLength` forward and `halfWidth` sideways.
   `apply_original_model_collision_ellipse` (native viewer) and
   `_decode_model_collision_ellipse` (QA Python) now derive both from the
   model; with them the native hit lands on the same tick with identical
   post-bounce velocity.
2. **Wall drag.** The native extra `2 v^5` drag while `wall_drag_active` was
   not in the original. Removing it makes the whole 360-tick run (two impacts
   and ~200 ticks of wall contact) match the original within 5e-6 on position,
   speed, yaw and planar velocity. `wall_drag_active` remains in the state
   digest only.

Remaining limits: hit sound, `+0xab8` cooldown, `+0xb7c`, and the cause index
are not reconstructed; only one wall geometry/model (course 0, row 2) is
verified; the `+0xaa8 == nominal_speed` mapping is consistent with this single
hit only; outside a `TimeTrialSession` health below zero does not destroy the
car. Rotated-model tests keep the 0.135/1.5 fallback when no model is given.

## Booster / interactive-record findings (static, 2026-11-18; corrects earlier labels)

- **The timed boost is a driver power-up, not a track arrow.** `FUN_0040aef0`
  (`0x40aef0`; tail `0x40b364..0x40b3b8`) edge-detects button bits
  (`~prev(+0x8a0) & cur(+0x89c)`); with item id `+0x970 == 1` and no active
  boost it sets `+0x870 = 4.0f`, decrements the item count `+0x978`, and sets
  `+0x874 = 7 * 2 * +0x8b8 * 0.4 / 4 = 168` ticks (1.4 s). `FUN_00408590`
  (`0x408629..0x40868e`) then adds `+0x870 * forward / 120` to the planar
  velocity every tick. The QA telemetry field `booster_timer` is `+0x874`.
  Which Time Trial setups own such an item (upgrade slots at `+0x910..`) is
  not traced; no native implementation yet.
- **Record types 3 and 4 do not spawn objects and look like camera data.**
  `FUN_00404bb0` (`0x404bb0..0x404c72`) walks the 28-byte records, takes type 3
  records whose layer (`+0x1a`) equals the driver layer (`+0x7b8`) and tests
  distance/projection against camera fields (`+0x12c`, `+0x17c/+0x180`);
  `FUN_0044cc50` (`0x44cd8c..0x44cdb7`) copies type 3 and 4 records into a
  separate array. This contradicts the earlier assumption (`green/red
  booster`) in `asphalt_duell_course.hpp`; the type names there are
  UNVERIFIED and should not be used to implement gameplay.
- Types 0, 1, 2 and 5 become objects of kind 6, 7, 8 and 12 (see above); only
  kind 12 reaches a non-empty collision case.

## Hazard dispatch resolved from the object definition table (static, 2026-11-18)

Corrects the "Hazard / interactive-record dispatch" section above: the
`FUN_0040f630(record, N, ...)` argument 6/7/8/12 is a **definition index**, not
an object kind. `FUN_0040f060` (`0x40f060..0x40f504`) builds the definition
array on its stack (stride `0x20`, first dword = kind). Reading the stores
(`0x40f085..0x40f4cb`): definition 0 -> kind 0, 1 -> 10, 2 -> 11, 3 -> 1,
4 -> 2, 5 -> 20, **6 -> 10, 7 -> 11, 8 -> 12**, 9 -> 21, 10 -> 22, 11 -> 23,
**12 -> 13**. Course record types therefore resolve as:

| Record type | Definition | Object kind | `FUN_0040fcd0` case (`0x410134` index) | Effect on the touching driver |
| --- | --- | --- | --- | --- |
| 0 | 6 | 10 | `0x40fd60` | `+0x878 = +0x8b8 * 3 / 2 = 180` ticks: the recovery counter that forces `grip_state = 0` and shrinks the lateral threshold (`FUN_00408590` `0x408750..0x40880x`, native `recovery_timer`) |
| 1 | 7 | 11 | `0x40fda1` | `+0x7a6 = 1` (flag; consumer not yet traced) |
| 2 | 8 | 12 | `0x40fdd5` | `FUN_0040e550`: 20 damage once and a `+0x7a8` timer of `+0x8b8 / 5` = 24 ticks |
| 5 | 12 | 13 | `0x4100ba` | `FUN_0040efd0`: `+0x888 = 1`, spin direction `+0x88c` from the sign of smoothed steering (steering override in `FUN_00408590` `0x408803..0x408866`) |

The earlier labels oil / glue / water / mine came from the previous session and
are not supported by this table; type 0 (a 180-tick grip-loss window) behaves
like an oil patch, type 5 like a spin-out trigger, and the other two are
unidentified. Hit test: `FUN_0040cf60` (`0x40cf60..0x40d17e`) requires the
driver alive (`+0x795`), checks the vertical separation along the car's up
vector against `.rdata` limits `0x45c544/0x45c548`, rotates the offset into the
car frame (the same `+0x7e4` stretch as the barrier ellipse) and compares the
squared distance with `(radius + +0x7e0)^2`. Per-driver, the broadphase
`FUN_0040f900` walks the 64 hash buckets and calls `FUN_0040fcd0` for objects
with `+0x10 >= 0`. Not yet recovered: the per-definition radii (`def+0x10`,
`def+0x1c`), the object consume/re-arm logic at `0x41001c`, and the consumers
of `+0x7a6` and `+0x7a8`. Nothing here is implemented natively and no original
capture over a hazard exists, so none of it is verified.

## Hazard records types 0 and 2: implemented and verified against original captures

Native (`CourseCollisionWorld::hazards`, object pass at the end of
`step_original_vehicle`) now applies, per `FUN_0040cf60` / `FUN_0040fcd0` /
`FUN_0040e550`:

- hit test: vertical separation along the car's up axis within +-0.02, then the
  same car ellipse as the barrier (`+0x7e0` radius, `+0x7e4` stretch) against
  the object radius (0 for definitions 6, 7, 8; 0.14 for definition 12);
- type 0: `recovery_timer = 180` on every overlapping tick;
- type 2: 20 damage when the cooldown `+0x7a8` is 0, then cooldown 24
  (`+0x7a8` decrements once per tick at `0x409554..0x409571`);
- input latch during recovery (`FUN_0040d2b0` `0x40d331..0x40d369`):
  `steer = (1 - a) * arg + a * prev`, `throttle = (1 - a) * arg + a * arg / 6`
  with `a = +0x880 = min(1, 2 * timer / 180)`; airborne leaves steering alone.

Original captures (isolated Wine, model 2, ignored `analysis/raw/qa-harness/`):

- `haz-c24-t2hit` (course 24, a 6-tick right pulse at tick 30 steers the car
  0.016 off a type-2 record 2.85 m ahead): original health 80 -> 60 at record
  209; native now also drops to 60 at 209 and the whole run matches.
- `haz-c24-type2` (straight launch on the same course, car passes 0.0613 from
  the record, outside the 0.0604 lateral reach): original health stays 80;
  native stays 80 too.
- `haz-c23-oil` (course 23, left pulse t0 = 54, n = 22 drives through the
  type-0 record at (-5.2729, -1.6722)): original `recovery_timer` jumps to 180 at
  tick 155 (grip lost at 156, throttle_smoothed 1.0 -> 0.1667 at the next
  latch, tick 162). Native pose/speed/yaw match within 1.3e-5 over all 240
  ticks only with the latch blend above; before it, speed diverged by 0.11 at
  tick 169.

Observation that changes an earlier note: native's old "airborne" block
(`lat_threshold = 0.1 * max`, throttle `0.1 / speed`, `x20` at low speed,
steering replaced) is the **spin state `+0x888`** (`0x408803..0x408866`), not an
airborne rule; it is still wired to `airborne_flag` and should be re-attached to
a spin flag (record type 5 / `FUN_0040efd0`) once that is verified.

Still unverified: record type 1 (`+0x7a6`, consumer not found), type 5 (spin;
a type-5 record on course 17 lies 0.57 below the start plane), the object
radius/layer rules on layered courses, and any non-Time-Trial object use.

### Record type 5 spin state (implemented from static decode; verified on course 32)

Native now models `+0x888/+0x889/+0x88c` (`spin_active`, `spin_prev`, `spin_dir`):
a type-5 record (object kind 13, radius 0.14 added to the car ellipse) sets the
spin flag on every overlapping tick; direction is chosen on the first tick from
the sign of the smoothed steering, or the parity of `ftol(forward.x * 65536)`
when exactly zero (`FUN_0040efd0`); the dynamics tail copies/clears the flag
(`0x409542..0x409585`); while set and not recovering, `0x408803..0x408866`
scales the lateral threshold by 0.1, multiplies the stored throttle by
`0.1 / speed` each tick (x20 at speed <= 0.05) and forces the smoothed steering
to the spin direction. This replaces the earlier native rule that attached those
effects to the airborne flag (airborne now only zeroes the throttle drive).
No original capture over a type-5 record exists: a native search (108 steering
patterns on course 26, the straight run on course 32) could not reach one
without hitting barriers first. Unit test: `original_physics_test`
(direction/steering forcing only). Regressions: courses 8, 23, 24 captures
still match on pose.

## HUD data model: starting lamps and time text (static; rendering not done)

- `FUN_00421170` (`0x421170..0x421236`) draws nothing for stage < 1 and
  otherwise, per gantry set (stride `0x24`, points red `+0`, yellow `+0xc`,
  green `+0x18`): stage 1 red, stage 2 red + yellow, stage >= 3 green only.
  Native: `lamps_for_stage` / `TimeTrialSession::lamps()` (test: lamps empty
  until record 118, red at 119, red+yellow at 239, green from 359 until the
  countdown retires at 1199).
- Time text: the best-time table formatter (`0x405b00..0x405be4`) turns
  `ticks * 100 / 120` centiseconds into `"%02d:%02d:%02d"` (format string at
  `0x46105c`) as minutes:seconds:hundredths. Native:
  `format_original_race_time`, shown with the lap counter and a DESTROYED tag
  in the viewer window title when `--time-trial` is on. The in-race HUD timer's
  screen position, font and format were not located, and no lamp or minimap
  sprites are drawn: pixel-level HUD, the explosion effect and the minimap
  remain UNIMPLEMENTED.

## Time Trial lap count and upgrade levels (static + capture inference)

- **Lap count.** `FUN_00422290` (selector-3 one-participant initializer,
  `0x422309..0x422310`) stores `[input + 0x74]` into the coordinator lap total
  `[+0x41420]`, which race init copies to each driver's `+0xac8`
  (`0x422967`). The Time Trial lap count is therefore a setup value carried in
  the setup structure, not a constant in the race code. Its default/menu
  source was not traced and no original run was long enough to complete a lap,
  so `--time-trial-laps` (default 3) remains an UNVERIFIED stand-in. **Update:** see "Time Trial lap total = 1" below.
- **Upgrade levels.** Every cached original capture (eight vehicle rows, 15+
  captures at the harness's Zeitfahren route) matches native only with the
  Time Trial setting engine +2 / tires +2 / armor +0 (`from_model_index`
  defaults): top speed, acceleration, grip threshold and `max_health` (60..100)
  agree to <= 1e-5. This verifies that setting for all eight rows; other
  upgrade levels (the shop's 0..5 range) were never captured.

## Starting lamps are drawn (approximate sprite), explosion is not

The QA pre-HUD frames of `false-start-long-c0` show that the original draws the
starting lamps as part of the scene (record 119: red lamps lit in the four
gantry sockets; record 719: green lamps in the lower socket row) and, after the
false start, a destruction effect (yellow car-panel quads, orange fire, smoke
and a red decal on the road at record 119). Native now draws filled lamp discs
(radius 5 px, red / yellow / green by `TimeTrialSession::lamps()`) into the
composited background raster at the four gantry light sets parsed from the
course metadata (`gantry_light_set`, projected with the same
`project_original_race_world_point` used for skid marks) when run with
`mcr_race_viewer --drive --time-trial`. Checked visually against the original
frames at ticks 120 and 360 on course 0: the discs sit in the correct sockets
and the red/green rows swap as in the original; sprite size, glow, halo and
exact anchor are not matched (the two cameras differed in the one numeric
comparison, so no pixel-level offset was measured). The `MCR_DEBUG_FORCE_LAMPS`
environment variable forces a lamp mask for QA replays.

Not implemented: the explosion effect itself (fire and smoke sprites), the pixel-level HUD
and the minimap. See "Explosion code search" below for what the named functions actually are.

## Minimap decode and placeholder HUD (native, Time Trial mode)

- **Original HUD layout (observed, full-screen screenshot of a Zeitfahren race,
  ignored `analysis/raw/runtime-traces/mcr03/followup/20261106T081422Z-2860383/race-after-up-115s.png`):**
  "LAP 1" in large italic white text at the top-left; the course outline
  (white, thick) below it; "BZ:00:00:00" (best time) and the running time
  "00:13:81" (`mm:ss:cc`) at the top-right; a gray status bar below the 460-pixel
  viewport containing a green segment (health/status; not reproduced).
- **Minimap slice format (inferred):** `u32 width, u32 height` (155 x 155), a
  row-offset table of `height` u32, then per-row `(x, mask)` byte pairs.
  `mcr::formats::decode_course_minimap_mask` decodes it (unit test with a
  synthetic slice; `course-candidate-local-asset` requires every one of the 50
  candidate courses to decode to an outline of >= 50 lit pixels). One pixel per
  pair renders a clean track-outline figure (course 0 is a figure-eight); the
  mask-bit meaning is UNVERIFIED.
- **Native overlay:** `include/mcr/render/hud_overlay.hpp` (since replaced by the MCR-11.1
`time_trial_hud.hpp`; see [MCR-11.1 evidence](MCR-11-1-HUD-FULL-FRAME.md)) draws "LAP n", the
  minimap outline, `BZ:00:00:00` and the lap timer into the composited course
  raster when `--time-trial` is on (checked on course 0, tick 245: layout
  matches the screenshot's positions only approximately; placeholder 5x7 font,
  no best-time storage, no car marker, no status bar, minimap scaled 1:1 rather
  than the original's size and orientation).

### HUD layout fit (numeric, bounding boxes)

Bounding boxes of white pixels measured in the original 640x460 race screenshot
versus the native overlay (course 0, tick 1500, `--time-trial`, white = all
channels > 235):

| Element | Original | Native |
| --- | --- | --- |
| "LAP" + lap number | (10,1)-(58,34) | (10,1)-(53,32) |
| best time `BZ:...` | x 483..592, y from 20 | (483,20)-(591,33) |
| running time | (501,36)-(597,58) | starts (501,38); y to 57 |
| minimap canvas | origin (15,15), 108 px wide, content to y 137 | canvas scaled to 108 x 122 at (15,15) |

The minimap content boxes are not comparable (the original screenshot is a
different, diagonal course); glyph shapes, the italic style and the lap-number
height remain placeholders. This is a layout comparison against one original
screenshot, not a pixel comparison.

## Destruction effect (original frame sequence; native approximation)

Dense pre-HUD capture of a false start (`capture-original --scenario fs_dense`,
course 0, model 2; ignored `analysis/raw/qa-harness/fs-dense/`, frames 34..199)
shows the original effect: tick 34 intact car; 36-38 bright white-yellow flash
with a ~45 px glow; 40-48 an elongated pale fireball shrinking; 54-100 a growing
rough orange fireball (about 60 px) rising slowly with four black tire discs and
a dark body box flying out; 110-140 dark red smoke with yellow panel quads
falling; 160-180 thin yellow fragments and tires resting on the road. The car
and its shadow are gone from the flash on.

Native (`mcr/render/explosion_overlay.hpp`, `TimeTrialDriverState::explosion_age`,
viewer `--time-trial`): the destroyed driver's car/shadow are hidden and a 2D
sprite approximation with the same phase timeline (flash, fireball, smoke,
tires, panels, scorch decal) is composited at the car's raster position until
respawn. Compared visually side by side against the original frames; phase
timing and rough sizes agree, but the fire texture, debris counts/shapes and
motion are invented to fit the frames, not decoded from `FUN_0040c840` /
`FUN_0040d380` (3D particles). `MCR_DEBUG_AUTOTHROTTLE=1` holds full throttle
for headless captures.


### Record type 5 verified (course 32, model 2, 1100 ticks)

A native search found a left pulse (tick 160, 12 ticks) that carries the car
through the type-5 record at (0.0487, 7.8572) after three wall contacts
(`analysis/raw/qa-harness/haz-c32-t5`, scenario `up` for 1100 ticks plus
`up,left` at 160..171). The original capture shows, while crossing the record
(ticks ~1075-1100): `steer_smoothed = -1.00` forced, `throttle_smoothed` falling
to 0.038 / 0.000 (the `0.1 / speed` scaling, stored back every tick), `grip = 0`.
Native (spin state as documented above, direction -1) matches the whole run:
position, speed and yaw agree to 8e-6 (peak raw position error 7e-6), including
health 62 after the wall contacts. So the spin trigger geometry (ellipse plus
0.14 object radius), the first-tick direction rule for this case, the
throttle/steering/threshold overrides and the flag lifetime are verified for
one record. Still unverified: the direction rule when steering is positive or
exactly zero, and record type 1.

### Record type 1 = glue (static decode; implemented, verified on course 23)

`FUN_00408590` `0x408c8e..0x408cd9`: when `+0x7a6` is set, the per-tick speed
loss gains `2 * v^5` **without** the `1/120` scaling that applies to the other
drag terms (the sum is then clamped to `v` at the next step), so the car loses
most of its speed in a tick at normal speeds (`v^4 > 0.5` removes everything;
at v = 0.5 it is 0.0625 per tick). The type-1 object (kind 11, handler
`0x40fda1`) sets `+0x7a6 = 1` on every overlapping tick with object radius 0;
the end-of-dynamics tail copies it to `+0x7a7` and clears it (`0x409542`,
`0x40955a`, `0x4095c7`). This matches the GOAL.md description of glue
("abrupt deceleration") and explains why the earlier native 2*v^5 term (wired to
wall contacts) was removed: it belongs to this hazard, not to barriers.
Native: `glue_active` / `glue_prev`, hazard pass type 1, drag term in
`step_original_vehicle`; unit-tested only. No original capture exists: the six
type-1 records (courses 7, 22, 23, 29, 33) sit 2.4-6 m sideways or on a ramp
and native searches (course 23 left/right pulses, course 7 right/left pulses)
could not reach them without hitting barriers first.
Also seen in the same drag block: when `+0xad3` (finish lock) is set, an extra
braking term `+0x848 * [0x45c450] / 120` is added and the boost fields
`+0x870/+0x874` are cleared; the post-finish brake is not implemented.

## Green / red arrow boosters = record types 3 and 4 (verified on course 20)

**Correction of the earlier "camera data" reading.** `FUN_00404bb0` is the
camera, but the physics consumer of types 3 and 4 is `FUN_00408470`
(`0x408539..0x408576`, run after `FUN_00408590` / `FUN_00408230` for each
driver): it loops over the type-3/4 record array (`+0x3f20/+0x3f28`, built by
`FUN_0044cd8c`), tests each record with `FUN_0040cf60` (object radius `0.1`,
mode `-1` for type 3 and `+1` for type 4), and on a hit calls `FUN_0040e480`
with the record's **direction vector** (`record + 0xc`):

- amplitude `A = +30` (type 3, green) or `-20` (type 4, red);
- `A' = A * k_drag^2 * 18 + A / 2` (`+0x850` is the cubic drag coefficient;
  the `+0xa10 == 5` variant that triples the decay and doubles `A'` is not
  modelled);
- `+0xa54 = 120` ticks (`+0x8b8`) and `+0xa48..+0xa50 = direction * A' / 120`.

`FUN_00408590` (`0x40868e..0x4086ed`) then adds `push_vec * (counter / 120)` to
the planar velocity each tick and decrements the counter, so the push decays
linearly. This is *not* the `+0x870/+0x874` timed boost (a driver power-up).
Native: `CourseHazard` carries the direction, `push_ticks` / `push_vec` state,
the hit pass after the dynamics step in `step_original_vehicle`, the push at the
start of the next dynamics step.

Original capture `boost-c20` (course 20, model 2, throttle straight for 600
ticks, ignored `analysis/raw/qa-harness/boost-c20/`): at tick ~377 the car
(y = -1.58, 0.38 before the two type-3 records at y = -1.203, x = -7.45 and
-6.43) jumps from 2.53 to 3.18 in 4 ticks and to 5.75 by tick 416, then hits a
wall; native without the booster stayed at 2.6 (peak speed error 3.07). With
the booster native matches position, speed and yaw to 1e-5 over all 600 ticks.
The red booster (type 4, `-20`) is verified by `boost-c23-red` (course 23, model 2,
reverse for 330 ticks with a 12-tick right pulse at tick 84 that carries the car
0.055 from the type-4 record at (-4.71, -5.89)): the original's reversing speed
jumps from 2.2 (tick 177) to 4.9 (tick 216) because the push acts against the
arrow direction; native matches position, speed and yaw to 1.1e-5 over all 330
ticks. (The straight reverse run `boost-c23-rev` missed the record by 8 mm and
matches either way.)

Side fix from the same captures: the full-grip `+0x730` sign flip
(`0x408f6d..0x408fc5`) runs only when the steering angle is non-zero, so
straight reverse driving reports a positive speed.

### Minimap car marker (fitted transform)

An original race screenshot shows a small yellow-green dot on the white outline
(the car marker, about 3 px at HUD scale). The world -> minimap-mask mapping was
fitted instead of read from the binary: over the 35 Liga courses the Time Trial
start slot, mapped with a 45 degree rotation, y flipped, scale
`minimap_world_scale` = 5.16667 px/unit and centre ~(75.5, 75.5), lies within
1 px of the decoded outline on 34 courses (mean 0.57 px, versus 9.1 px for random
transforms); the translation is only determined to about +-2 px because the start
slots do not pin it uniquely, and the rotation fits at 0.775-0.815 rad.
`course_minimap_position` implements it; `course-candidate-local-asset` requires
every Liga start slot to land within 3 px of the outline. The viewer's `--time-trial`
HUD draws the dot at the car position (checked on course 0 at tick 900: the dot
rides the right lobe of the figure-eight). The original draws a thicker outline and
its own sprite; those are not matched.

### Status bar (health meter) approximation

The bottom 20 rows of the original 640x480 screen are a bevelled gray panel with an
inset slot at x = 160..211 (rows +2..+7) holding a pure green (0,255,0) fill. Across
four original race screenshots the fill is 50 px wide when undamaged and 46 px with
the remainder black in one capture that took a small hit, so the bar is read as a
health meter (`health / max_health` of 50 px; the exact scaling is inferred from two
widths). `hud_draw_status_bar` reproduces the vertical colour profile sampled at
x = 300 and the slot geometry and is drawn over the bottom 20 rows of the viewer
raster in `--time-trial`. Compared pixel-by-pixel with the original screenshot rows
(excluding the slot): 41.6 % of pixels within 8/255 per channel, 81.9 % within 24/255;
the differences are the original's horizontal bevel/texture variation, which is not
reproduced. The viewer has no separate 20-row strip, so the bar overlays game pixels
instead of sitting below the 460-row view.


### Record type 1 (glue) verified; hazard planner (course 23, model 2)

Open-loop pulses could not reach a type-1 record, so `tools/hazard_planner.cpp`
(`mcr_hazard_planner DAT COURSE MODEL TYPE [INDEX]`) searches 6-tick steer/throttle
macros with the native physics (beam width 400, no damage allowed) and prints a route.
Planner route to the type-1 record at (-7.2974, 2.8199) on course 23 (384 ticks, then
`up` to 624; `analysis/raw/qa-harness/glue-c23b`): in the original the speed falls from
2.7708 (tick 378) to 0.0381 (tick 380), i.e. the `2 * v^5` term removes essentially all
speed in one tick, then recovers about 0.018 per tick (0.39 by tick 420) under normal
drive; health stays 80. Native (glue flag, unscaled `2 v^5`, hit radius 0 against the car
ellipse) matches position, speed and yaw to 2.5e-5 / 4.2e-5 / 3.9e-4 over all 624 ticks.
The first planner attempt omitted the model-derived wheelbase (contact anchors), made
steering 2.4x too weak and produced a route that missed the record, which exposed that
requirement. The same planner reaches the other hazard types (course 23 record 0 for
oil); courses 7 (record 0), 22, 29 and 33 had no damage-free route to their type-1
records.


### Type-5 direction rule verified for positive and zero steering (course 32, planner routes)

`mcr_hazard_planner ... 32 2 5 0 pos|zero` (with `PLANNER_ALLOW_DAMAGE=1
PLANNER_DEPTH=260`) produced two 780-tick routes to the type-5 record at (0.0487,
7.8572) whose first overlapping tick has positive smoothed steering (`pos`) or exactly
zero steering (`zero`) (`analysis/raw/qa-harness/spin-c32-pos`, `spin-c32-zero`). Original:
`steer_smoothed` is forced to +1.0 after contact in the `pos` run and to -1.0 in the
`zero` run (the `ftol(forward.x * 65536)` parity branch of `FUN_0040efd0`), reverting to
0 when the record is left. Native matches both runs completely (pose, speed and yaw;
peak position error 3.5e-4 at tick 604). Together with the negative-steering run
(`haz-c32-t5`) all three direction branches are verified for this record.


### Time Trial lap total = 1 (runtime memory read)

The QA shim now reports `coord+0x41420` in `reserved1` and the driver copy `car+0xac8`
in `reserved0` of every telemetry record. An original idle Zeitfahren run on course 0
(`capture-original --scenario idle_start --rebuild-shim`, `analysis/raw/qa-harness/lap-probe`)
reads **1 and 1** in all 120 records, with `completed_laps` (ac4) at -1/0 before the
first start-line crossing. The Time Trial therefore ends after a single lap: the lap
counter reaches `+0xac8` at the second start-line crossing with all checkpoints passed.
The viewer default `--time-trial-laps` is now 1. Observed for one course/model on the
standard Zeitfahren route; whether other tracks change the value is unverified. The post-finish
braking term (`+0xad3`) still has no capture, but with one lap a finishing capture is
now short enough to attempt.

### Lap-mode planner (experimental, no finishing route yet)

`mcr_hazard_planner DAT COURSE MODEL 99` drives the embedded `TimeTrialSession` through the
checkpoint order (beam search over 6-tick macros, face-graph geodesic heuristic towards
the next kind-1 checkpoint or the kind-2 finish segment). On course 0 / model 2 it
passes the start line and checkpoints 1 and 2 (progress 1200) with health 73, then stalls
near (4.1, 0.24) at the figure-eight crossing: the face adjacency graph ignores layers
(`layer`/bridge), so the geodesic leads into a barrier. Without a finishing route the
post-finish control lock and the extra braking term (`+0xad3`, `+0x848 * [0x45c450] / 120`
in `FUN_00408590` `0x408ce5..0x408d05`) cannot be captured; checkpoint kinds seen on course
0 are 1 (cp1 at y = 1.75, cp2 at (5.5, 0.5), cp3 at x = -1.37, cp4 further), 2 (start/finish
at y = -2.25) and many kind-0 guide segments.

### One-lap capture: finish, control lock and post-finish braking (verified)

The lap-mode planner (`mcr_hazard_planner DAT 0 2 99`, width 600, 3186 ticks, predicted
health 62) found a route that the **original** completes (`analysis/raw/qa-harness/lap-c0`,
scenario = planner spans plus `up` for 480 more ticks; the original run ended at 3468 sim
ticks, i.e. the game leaves the race shortly after the finish):

- `completed_laps` becomes 1 at record 3228 and `driver_race_ticks` freezes at 3230
  (the lap timer stops at the finish; 26.9 s); final health 62 as predicted.
- 61 ticks after the finish (record 3289-3290) `throttle_smoothed` and the steering/buttons
  drop to 0 although the key stays held (`+0xad3` control lock at `lap ticks > 60`).
- The same capture contains an unplanned wall hit at record 3288 (62 -> 58 health).
- **Post-finish braking term.** Seeding the native physics with the original state at record
  3300 (position, yaw, planar velocity, grip 0), zero input and the finish lock set, the speed
  series equals the original's to 4 decimals for 150 ticks (1.8600, 1.5744 at +12, 1.1003 at
  +36, 0.7562 at +60, 0.4288 at +90, 0.1172 at +120, 0.0000 at +149) only when the per-tick loss
  gains `top_speed * 0.5 / 120` (`FUN_00408590` `0x408cdd..0x408d05`, `+0x848` = drive power =
  `top_speed`); without the term native coasts to 1.05 instead of 0. Implemented in
  `step_original_vehicle` (`OriginalVehicleState::finish_lock`, set by `TimeTrialSession`).
- Whole-lap check: the native session replay of the same inputs tracks the original within
  0.0003 at tick 1500 and 0.015 at ticks 2500-3000, then diverges (0.82 at tick 3200) and
  finishes about 30 ticks earlier than the original (3200 vs 3228); the source of that late
  divergence was not isolated, so only the post-finish braking and lock are verified here.

#### Late-lap drift on the one-lap capture (resolved: three small rules)

An earlier diagnosis blamed accumulated chaos; it was wrong, partly because the planner's replay
mode printed with 6 significant digits. With full precision the per-tick comparison with
`lap-c0` (`mcr_hazard_planner DAT 0 2 98 SPANS`) located three real defects, all fixed:

1. **Yaw snap constants** (`FUN_00408590` neutral-steering snap, `0x4089d5..0x408a34`): the
   original divides the yaw by the float constant `0x45c468 = 3.141592502593994`, then by 2, scales
   by 65536 and truncates; it converts back with `0x45c460 = 6.283185308` (not exact 2*pi). Exact
   2*pi in both directions dropped one 1/65536 quantum at tick 245.
2. **Unwrapped yaw and truncation.** The original yaw is never wrapped between snaps (captured
   range -0.325..6.56) and `__ftol` truncates toward zero, so a slightly negative yaw rounds up
   (tick 1002). Native now keeps the yaw unwrapped and uses `trunc`.
3. **Finish-lock control zeroing** (`0x40850d..0x408521`): while `+0xad3` is set the original zeroes
   `+0x894/+0x898/+0x89c` every tick, not only at the 6-tick latch (native kept a stale throttle
   for 5 ticks after the lock).

Result on the whole 3468-record capture (6 wall hits, finish at record 3228, lock, stop): max
position error 7.9e-7, max |speed| error 2.8e-7, 0 health mismatches, native finish tick 3228 =
original. The comparison is my per-tick script over `telemetry.bin`; the official `compare`
report was not re-run for this capture.

#### Official `compare` on the one-lap capture (passes)

`mcr_qa_harness.py compare --scenario lap.json --course 0 --model 2 --original-run analysis/raw/qa-harness/lap-c0/original`
(scenario = planner spans, `max_sim_ticks` 3468; backend `original-drive-replay`): **MATCH within
tolerances on raw pose and spawn-relative kinematics over all 3468 aligned ticks**; peak deltas
raw position 7e-6 (tick 2620), speed 5e-6, planar velocity 7e-6, yaw 9e-6 rad.

The cached replay path previously ran `step_original_vehicle` without the Time Trial session, so it
diverged after the finish (first speed divergence at tick 3295, peak 0.90). The replay format now
has an optional `finish_lock TICK` record (`OriginalVehicleReplay::finish_lock_tick`, parsed and
serialized in C++ and Python); the replay runner and the drive loop set
`OriginalVehicleState::finish_lock` from that tick. `telemetry_to_original_replay` derives the tick
from the original telemetry as the first record with `completed_laps >= 1` plus 62 (the lock is
set once `lap_ticks > 60`). Replays without the record behave as before.

### In-game identity of the hazard records (visual corroboration, course 23 and 32)

Final pre-HUD frames of the existing original captures (kept under ignored `analysis/raw/`):

- `haz-c23-oil` (frame 239): the car stands about 1.5 world units past the type-0 record
  (-5.273, -1.672); a **black star-shaped splat** on the asphalt sits behind it. Type 0 therefore
  renders as an **oil patch**, and its measured effect matches the GOAL.md oil hypotheses:
  180-tick recovery window `+0x878`, grip lost, steering blended with the previous latch and
  throttle scaled toward `arg/6`.
- `glue-c23b` (frame 623): the car is about 1.5 units past the type-1 record (-7.297, 2.820);
  a **gold star-shaped patch** lies behind it. Type 1 renders as the **glue** patch (unscaled
  `2 v^5` drag, verified).
- `spin-c32-pos` (frame 979): the type-5 area shows **black curved skid marks** on the road; its
  effect is the forced-spin state `+0x888` (direction from steering), i.e. an "uncontrolled
  rotation" oil-slick variant. Whether the game's own name for it is oil is not established.

Observed: sprite colour/shape and positions relative to the car; inferred: the labels
oil (type 0) and glue (type 1). The type-2 record (20 damage, 24-tick `+0x7a8` timer) was not
located in a frame, so its in-game appearance stays unidentified. Mines are not a GOAL.md item.


### Explosion code search (negative result)

Static review of the functions earlier notes pointed at (binary SHA-256 `75df2508...18af`):

- `FUN_0040c840` (`0x40c840..0x40c84e`) is only the predicate `+0x908 < 0` (health negative); it
  contains no particle or drawing code.
- `FUN_0040d380` (`0x40d380..0x40d43d`) is the destroyed-driver handler (clears `+0x795`, arms the
  respawn timer, plays sound `0x16c`, calls `FUN_0040eb50(7)`). It preserves
  applied inputs. In [V10](MCR-14-CPU.md#v10-and-v11-late-hard-grids) the
  CPU throttle survives through tick 495 after destruction at 492.
  The caller spawns the particles separately.
- `FUN_0040eb50` (`0x40eb50..`) is the per-driver HUD-event handler (a jump table over
  `+0xaec`; event 7 bumps the lives counter `+0xaf4` and a message counter); no particles.
- The only renderer reads of `+0x795` are the minimap car dot (`0x43d1bb`) and the false-start
  damage loop (`0x448171`); the readers of `+0x908` outside physics are the HUD bar code
  (`0x43de6d`) and bookkeeping. So the 3D explosion (panel quads, fire, smoke, road decal seen in
  the original frames) is drawn by renderer code keyed on a state this search did not locate.

Consequence: the native explosion stays the frame-fitted 2D overlay and is **not** a
reconstruction of the original effect; it is labelled approximate in the report.

### Object-kind dispatch and the control-malfunction status system (static, not implemented)

`FUN_0040fcd0` dispatches on the object kind (`0..0x17`) through a byte table at `0x410134` into a
jump table at `0x410104`. Decoded (observed from the binary bytes): kinds 0, 1, 2 -> handlers
0, 1, 2; kind 10 -> 3 (oil: 180-tick `+0x878`); kind 11 -> 4 (glue `+0x7a6`); kind 12 -> 5 (20
damage + `+0x7a8` timer); kind 13 -> 6 (spin, `0x4100ba`); kinds 20..23 -> 7..10; everything else
-> 11 (no effect). The four course-record kinds 10..13 are the ones verified in this note.

Kinds 0..2 and 20..23 were not traced to any course record. Handler 1 (`0x40fef2`) applies 10
damage through `FUN_0040ef00` and then `FUN_0040e5a0`, a random **control-malfunction** status:
the effect index is `ftol(frac * 3.9999)` from a pseudo-random product of `+0x750` and `+0x740`
(constants `0x45c3b8 = 687.0`, `0x45c3d0 = 65536.0`, `0x45c598 = 3.9999`), the effect sets bit `n`
of the mask `+0xa1c` and a 360-tick timer at `+0xa20 + 4n`; the timers are decremented in
`FUN_00409xxx` (`0x409600..0x40963f`, six slots) and `FUN_00408590` consumes the mask at
`0x4085c2..0x408618`: bit 0 zeroes the throttle, bit 1 negates it, bit 2 negates the steering,
bit 3 forces steering to -1. Native does not model `+0xa1c` (no course record in the verified
set produces it). Course hazard records (types 0, 1, 2, 5) are converted through definitions 6, 7, 8, 12 to kinds 10..13 only (`FUN_0040f060`, above) and types 3/4 never become objects, so kinds 0..2 are not course-placed; whether other code spawns them during a Time Trial race is not traced. The earlier
"mine" label from the previous session may refer to kind 1, but that is not established.


### HUD font search (partial result)

The only font resources in the executable are the PE `GDATA` resources `CGSYSTEMFONT6/8`,
decoded in `formats/ASPHALT-DUELL-SYSTEM-FONT.md` (4-bit antialiased, 8-10 px digits). They are
not the large italic race-HUD digits seen in the original screenshot, and `datfile.dat` contains
no `FONT` string, so the HUD digit glyphs are still unlocated (probably sprite frames in a DAT
resource). The 5x7 placeholder in the then-current `hud_overlay.hpp` therefore stayed
(MCR-11.1 later replaced it with the decoded sprites); the HUD time string itself
is formatted by `0x405bd9` (`%02d:%02d:%02d`) and sent to a UI text widget via `FUN_00428e00`
(ids `0x520`, `0x521`).

Follow-up (negative): `FUN_00428e00` is a menu-widget value setter (a widget list at `+0x38`, 0x30-byte
entries keyed by id), so `0x405bd9` formats the **menu/results** time, not the in-race HUD. The
executable contains no `BZ` or `LAP` string (only `Runden`/`Laps` menu labels at `0x46ae04`), and the
in-race screenshot's italic `LAP 1` / `BZ:` / `00:13:81` glyphs are about 17-20 px tall against
8-10 px for `CGSYSTEMFONT6/8`. The race HUD therefore draws pre-rendered glyph sprites (most likely
frames in `datfile.dat`); the drawing routine and the resource ids were not found, so the placeholder
glyphs stay.

### Type-2 hazard appearance (course 24, original frames)

Final frames of `haz-c24-t2hit` (record 239) and `haz-c24-type2` (record 239) on course 24 show a
**red star-shaped patch** on the road deck at the type-2 record. In `t2hit` the car is past it after
losing 20 health (80 -> 60 at record 209); in `type2` the car passed 0.0613 beside it and health stayed
80. So the 20-damage hazard (`FUN_0040e550`, 24-tick `+0x7a8` timer) renders as a red star, next to
the black star (oil, type 0) and the gold star (glue, type 1). Observed: shape, colour, position
relative to the car; the game's own name for it is not read from the binary.

Follow-up 2 (static, partial): the in-race HUD/status function (`0x43dxxx`; its health read is
`0x43de6d`) draws through `FUN_0043fda0` called on the renderer object at `ctx + 0xe80` with an image
handle from the HUD object (`+0x2d4..+0x2e4`), a pointer into a per-slot table at `+0x6c + 4*slot`
(`0x43dfb3`, the same table `FUN_0043ed20` fills for the system fonts) and the per-driver value (for
example `+0x940`, `+0x958`, `+0x970`). `FUN_0043ecc0` is only RGB packing (5:5:5 masks `0x7c00 /
0x3e0 / 0x1f`, display config initialised at `0x413380`). The sprite handles themselves are
loaded by generic stream decoders (`0x4169xx`, `0x417axx`) whose DAT resource ids were not traced, so
neither the HUD digit sprites nor the explosion sprites are located. Both stay approximate.

Follow-up 3 (DAT image-resource survey, observed headers only): resources `0x8c..0x9d` (140..157)
are the ids pushed to the UI loader `FUN_004297d0` (the 640x480 screens plus a few small ones).
Resources 125..137 are 62x44 RGB565 images (raw when the first u32 is 0, 20-byte header, 5476
bytes): rendered, they are the vehicle livery thumbnails (a yellow `-` roundel, a blue number-5
roundel, ...), **not** explosion frames. Resources 198..222 have a different small-sprite header
`{w, h, data_bytes, ...}` (36x27, 38x25, 20x13, 18x10 ...) and are the remaining candidates for HUD
digit/letter sprites and effect frames; their compression was not decoded and none was matched to
the HUD or the explosion, so both remain unlocated.

Follow-up 4 (HUD digit sprites located, format not decoded): rendering the `(x, mask)` pairs of
resources 198..222 shows **italic digit outlines** (a `1`, a `2`, an `8`/`0` at 18x10 up to 38x25 px),
so these small-sprite resources are the race-HUD digit/letter glyphs (observed: shapes; inferred: the
role). Layout seen in resource 209: `u32 w, u32 h`, a table of `h` u32 row offsets (layer A), a second
table of `h - 1` u32 offsets (layer B), then per-row byte pairs `(x, v)` with `v` taking values such as
`0x03, 0x40, 0xa0, 0xe0, 0x60, 0x01, 0x02, 0x80, 0x20` (a mix of high-bit and low-bit patterns).
Treating each pair as an 8-pixel bitmask at pixel `x` (either bit order) gives recognisable but
scrambled shapes, so the pair semantics (probably a sub-pixel or two-layer coverage code like the
minimap mask) remain **undecoded**. Mapping a glyph resource id to each character and the on-screen
string layout was not done either; the 5x7 placeholder stays until the pair semantics are known.

Follow-up 5 (HUD digit sprites decoded): `FUN_0043f760` is the alpha-run sprite blit; with its word
reading (`x`, `alpha << 5 | run - 1`) resources 198..207 (large) and 208..217 (small) render as clean
italic digits 0..9 (see `formats/ASPHALT-DUELL-HUD-SPRITE.md`; the row table starts at word 3, word 2
is unexplained). Native now draws the HUD lap number and both time lines with these sprites when the
local DAT is present (checked visually against an original screenshot: the italic digit shapes match;
pitch, size and colon/letter glyphs are still placeholders). The explosion sprites were not among
resources 198..225.

Follow-up 6 (resources 218..225): decoded with the same reading they are two-letter italic chunks
`LA` (218), `ST` (219), `NL`/`AL`-like (220), `RL`/`HL`-like (221), `TH` (222) and three small marks
(223 a dot/tick, 224 an `x`-like mark, 225 a dash). They look like pieces of status-panel words
(for example `LAST`), not of the `LAP` or `BZ:` labels, and none is a colon. The `LAP`, `BZ` and colon
glyph sprites are therefore still unlocated (the HUD keeps 5x7 placeholders for them), and the
explosion sprites are not in resources 198..225 either.

Follow-up 7 (banners, observed): resources 233..252 are the HUD event banners in English and German
(`Last Lap!`, `Wrong Way!`, `False Start!`/`Fehlstart!`, `Armor up!`, `Lapping Bonus!`, ...) with a
second header layout; resource 252 is the `BZ:` label seen in the screenshot HUD. Native now draws the
original `BZ:` sprite; the colon between digit groups, `LAP` and the event-to-banner mapping are
still unlocated or untraced.

Follow-up 8 (HUD event slots, static): `FUN_0040eb50(slot)` keeps eight message slots per driver:
a counter `+0x980 + 4*slot`, a show state `+0x9a4 + 4*slot` and a timer `+0x9c8 + 4*slot` set to
`3 * 120 / 2` = 180 ticks (the destroyed handler uses slot 7). A jump table on the game-mode word
`+0xaec` (set by `FUN_0040ecf0`) selects one of four variants that accept different slot sets
(mode -1: any slot, increments only the counter and the show state; mode 0: slots 1, 4, 5, 7; modes 1
and 2: slots 3, 4, 5, and slots 1/3 also bump the lives counter `+0xaf4`). Hypothesis (inferred from the
order of the eight first English banner resources 233..240: `Last Lap!`, `Ammo up!`, `Wrong Way!`,
`Attack Bonus!`, `Lapping Bonus!`, `$$$ !`, `Armor up!`, `False Start!`): slot n shows banner 233 + n
(German 243 + n), which would make slot 7 the false-start banner. This was not verified against an
original frame: the QA frames are pre-HUD and the HUD screenshot contains no banner. Native keeps
`hud_event_ticks = 180` but draws no banner.
