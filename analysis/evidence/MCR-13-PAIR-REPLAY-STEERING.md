---
title: "MCR-13 two-car replay steering: contact-anchor wheelbase, half-open key spans and P1 yaw quantization"
summary: "Cause of the P0 lateral-velocity error under steering in the two-car replay: CombatScenario did not bind the model's contact anchors, so the steering yaw used the 0.4 m axle fallback instead of the model wheelbase 0.19542 m. Also records the original's keyboard-to-steer path (input poll, key query, latch), the half-open key-span mapping of the replay tool, and the P1 heading quantization. Asset-free per-tick regression in tests/fun/combat_scenario_test.cpp."
category: evidence
status: current
tags:
  - evidence
  - combat
  - steering
  - replay
  - qa-harness
  - mcr-13
---

# MCR-13 two-car replay steering

Pinned `AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` (checked before
any read). Addresses are virtual addresses (image base `0x400000`). Disassembly is
`objdump -d -Mintel` on the pinned file.

Labels: **observed** = read in the pinned x86 or in a capture; **inferred** = reasoned
from observed values; **unverified** = not established.

## Summary

- **Observed:** the native P0 lateral velocity under left steering was about half the
  original's (tick 530: original planar vx -0.0690996, native -0.0337786, ratio 2.046).
  The earlier note said "about 2x"; the direction was reversed.
- **Observed, cause:** the original's yaw update fits `yaw += v * delta / (120 * W)` with
  one constant wheelbase `W = 0.19542` on every steered tick (505..545). The native
  `CombatScenario` path used `W = 0.4` (the `from_model_index` axle fallback
  `front - rear = 0.2 - (-0.2)`) because `CombatScenario` never bound the model's contact
  anchors. The solo race viewer binds them (`src/app/native_race_viewer.cpp`), so its
  path was already correct. The model 4 anchor wheelbase is 0.19541502 (probe of the DAT).
- **Fixed:** `combat_collision_ellipse` stores the anchors in `CombatCollisionEllipse`,
  and `CombatScenario::Participant` copies them into `params.model_contact_anchors`.
- **Observed, input:** the original's steer is a full-scale ±1 per key, latched on the
  6-tick poll and held. There is no ramp and no analog or speed limit on the input. The
  speed dependence is in the angle factor `k_steer`, which is already ported. The native
  input path matched the original already; the clamp to ±1 in `step_original_vehicle` is
  the same range the original uses.
- **Fixed in the replay tool:** key spans were read as inclusive (`t <= END`), but the
  shim reads them half-open (`START <= t < END`). The P1 throttle span therefore ran one
  poll too long (tick 600), which accounted for the earlier mine and oil P1 mismatch. The
  compare script also did not pass P0 spans or the purchased rear item.
- **Fixed in the compare script:** P1's yaw was passed as an integer micro-radian. That
  quantization (up to 5e-7 rad) became a vx drift of about 4e-6 at speed in
  `mcr13-homing-p1mov-a`. Passing `atan2(fy, fx)` as an exact double removes it.
- **Result:** P0 matches the original to 1.2e-9 over ticks 504..545 (asset-free test) and
  to 1e-9 over 500..640 in every pair capture. P1 is exact in the homing, emp, disruptor,
  mine and oil captures. Rear-item sets and positions match to 4e-9, and P0 ammo matches
  exactly.

## Original input path (observed in x86)

| Address | Observed |
| --- | --- |
| `0x41f160..0x41f177` | Coordinator tick `[esi+0x16d4]` mod 6; `call 0x447f50` at `0x41f17d` only when the remainder is 0. The poll therefore runs on ticks 0, 6, 12, ... |
| `0x447f50..0x448017` | Writes the driver's steer byte `[ebx+0x10]` as `q(0) - q(2)` and throttle byte `[ebx+0x11]` as `q(1) - q(3)`, each `q` from `call 0x42aa70`. The bytes are held until the next poll. |
| `0x42aa70` | Returns the key's stored value when its bit is set, else 0. The value stored at `+0xde8` is `0x64` (100) (`mov DWORD PTR [ebp+0xde8],0x64` at `0x429c32`). |
| `0x40d2b0..0x40d30c` | The latch stores the steer argument unconditionally to `+0x8a8` (target) and the throttle to `+0xb78`. It writes the smoothed `+0x894` only when not airborne and the recovery timer `+0x878` is not positive. There is no rate limit. |

Consequences:

- The steer byte is in {-100, 0, +100}, so the latched steer is exactly ±1.0 (telemetry
  `steer_target = -1.0`, `steer_smoothed = -1.0` at every poll tick from 504 to 540).
- **Inferred:** the key-to-index assignment (q0 right, q2 left, q1 up, q3 down) comes from
  the telemetry signs (left gives -100, up gives +100). The byte-to-float division by 100
  was not located in this pass; the observed values are exactly ±1.0.
- The keyboard is the only input used by the QA shim. The analog path (`0x42a7c8` stores
  to another field) was not decoded.

## Captured P0 steering window (observed)

Capture `analysis/raw/qa-harness/mcr13-mine-m4-rear-b` (`telemetry.bin`, sim index = tick).
Manifest `p0_keys` `[[500,506,0x85],[507,545,0x05]]` is half-open in the shim, so the first
poll with a key is tick 504 and the last is tick 540; the poll at 546 sees no key.

| Tick | input byte (steer, throttle) | steer target / smoothed | visual steer | speed | original planar vx | original planar vy |
| --- | --- | --- | --- | --- | --- | --- |
| 503 | 0, 0 | 0, 0 | 0 | 0 | 0 | 0 |
| 504 | -100, +100 | -1.0, -1.0 | 0.315159 | 0.025 | -6.003e-06 | 0.025000 |
| 530 | -100, +100 | -1.0, -1.0 | 0.274400 | 0.630730 | -6.909960e-02 | 0.626931 |
| 546 | 0, 0 | 0, 0 | 0 | 0.95164 | ... | ... |

`visual steer = target * 15 * (-0.017508848) * k`, with `k = 1.2` at speed 0.025.
`15` is the model 4 steering sensitivity, and `nominal = 2.7438917` matches the native
`nominal_speed`.

## Yaw law and the implied wheelbase (observed)

`delta` equals the visual steer on these ticks, since the target is -1. Computing
`W = speed * delta / (120 * dyaw)` from the original's `yaw` column gives `W = 0.19542` on
every steered tick from 505 to 545. The native fallback is 0.4 (`0.2 - (-0.2)`), so the
native yaw rate is `0.19542 / 0.4 = 0.489` of the original's. The velocity follows yaw
in Branch A, so vx scales the same way. vy is nearly unchanged because `speed` is set by
the throttle.

The DAT anchor wheelbase for model 4 (`original_model_contact_anchors`) is 0.19541502,
which matches the implied 0.19542 (probe program, not committed).

## Cause and fix

- `src/simulation/combat_scenario.cpp`: `combat_collision_ellipse` also sets
  `CombatCollisionEllipse::contact_anchors` (`original_model_contact_anchors(model)`);
  `CombatScenario::Participant` assigns `params.model_contact_anchors` from it.
- `include/mcr/simulation/combat_scenario.hpp`: the field is documented as the wheelbase
  and wheel-anchor source. Hand-built ellipses without anchors keep the fallback.
- Callers with anchors: `production_participant` (through `combat_collision_ellipse`), and
  `native_original_drive_loop` through `CombatScenario::params`. The solo race viewer
  already sets anchors.
- `src/simulation/original_physics.cpp` was checked and needed no change for this window:
  the latch, the `k_steer` factor and the yaw law match the observed values once the
  wheelbase is right.

## Replay tool and compare script

- `analysis/qa_harness/fun_pair_replay.cpp`: `apply_key_spans` reads spans as half-open,
  matching `lookup_batch_mask` and `lookup_p1_key_mask` in the shim. The probe-only
  `FUN_PAIR_STEER_SCALE` was removed. Scaling the key steering was not a valid probe: the
  value is clamped to ±1 in `step_original_vehicle`, so 1.5 and 2 were the same as 1.
- `analysis/qa_harness/fun_pair_compare.py`:
  - P0 spans from the manifest are replayed, with the front bit `0x40` removed (the front
    trigger is the `--fire-tick` window; a span that began earlier fired from its start).
  - The purchase `defense:N` gives rear ID `N-1` with one charge (0 mine, 1 oil, 2 glue,
    3 EMP mine, 4 cluster). An explicit `--rear-id` takes precedence.
  - P1's yaw is passed as `atan2(fy, fx)` in full double precision.
  - The comparison window starts at the prepared pose tick (499). Earlier ticks compare
    the original's pre-placement pose with the native's placed pose.

## Regression

`tests/fun/combat_scenario_test.cpp`, block "MCR-13 steering" (target `combat-scenario`):
- The embedded 42 rows (`kOriginalSteerTrace`, ticks 504..545: position x/y and planar
  vx/vy from the capture) are reproduced to `< 1e-6`. Observed worst difference: 1.2e-9.
  The fixture is the model 4 ellipse and anchors, with a flat test course. No DAT asset is
  needed.
- `production_participant` stores the anchors in its ellipse, and the scenario binds them
  into `params(0).model_contact_anchors`.
- With the fallback (no anchors) the same run differs by 0.117 at tick 545 (measured
  during development).

## Comparison results (pair captures, native replay of each capture)

| Capture | Before (previous pair_compare.json, or this session's first run) | After |
| --- | --- | --- |
| `mcr13-mine-m4-rear-b` | no previous compare. Manual run: P0 vx about 2x off under steer (MCR-13-REAR note). Compare run this session: P1 mine missing (no rear item passed) | P0 <= 1e-9; P1 exact; rear items <= 4e-9; ammo exact |
| `mcr13-oil-m4-rear-a` | no previous compare. Compare run this session before the rear-item mapping: P1 vy 0.49 at 602 | P0 <= 1e-9; P1 exact; rear items <= 4e-9 |
| `mcr13-homing-p1mov-a` | P1 vx 3.995e-6 (first 504), x 4.097e-6 (537); P0 y 0.047 at 498 (window artifact) | P0 and P1 exact (window 499..640) |
| `mcr13-emp-m4-a` | P1 exact | P0 and P1 exact (a transient regression from an unstripped front span was removed) |
| `mcr13-homing-m4-a` | P1 exact; P0 y 0.047 at 498 | P0 and P1 exact |
| `mcr13-disruptor-m3-a` | P1 exact; P0 y 0.047 at 498 | P0 and P1 exact |

All values are the compare script's `max_abs_diff` (rounded). The "exact" entries are
below 5e-10.

## Corrections to earlier notes

- `MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md` said the P0 steering was "about 2x", that
  scaling the steer to 0.5 "makes it worse" and that 1.5 and 2 "give the same error",
  so the native steer "appears clamped". The correct cause is the wheelbase. The input
  is not clamped differently (both are ±1). The span end was also wrong, so the note's
  "original throttle ends in the poll window at 594" explanation is replaced by the
  half-open span.
- The earlier P1 match with throttle `500:599` is the same as the half-open `500:600`.

## Right steer, throttle sign and brake/reverse (2026-12-08)

Static decode of the pinned executable (`objdump -d -Mintel`), extending the left-steer
decode above:

- **Poll `0x447f50`.** The steer byte `[ebx+0x10]` is `key(0) - key(2)` and the throttle byte
  `[ebx+0x11]` is `key(1) - key(3)` (`0x447fa7..0x44800f`). `key(k)` is `0x42aa70(driver, k)`,
  which returns the stored value `100` when action `k` is held, else `0`.
- **Default bindings, driver 0 (`0x42a000..0x42a0a0`).** Twelve-byte entries at `0x3784 + 12k`:
  action 0 = RIGHT (0xCD), 1 = UP (0xC8), 2 = LEFT (0xCB), 3 = DOWN (0xD0). So right steer is
  `+1.0`, left `-1.0`, up `+1.0` throttle, and down `-1.0`. Down is the only brake or reverse
  input; there is no separate brake key. Both keys of an axis held gives `0`.
- **Shim and seeded profiles agree.** `dinput_qa_shim.c` maps `QA_KEY_RIGHT` (0x08), `LEFT`
  (0x04), `UP` (0x01) and `DOWN` (0x02) to the same DIK codes. The WASD profile seeded for
  driver 1 in `mcr13-mine-buy-b` lists actions 0..3 as D (32), W (17), A (30), S (31).
- **Physics consumers (`0x408590`).** No sign branch on the steer target or smoothed value:
  `0x408982` and `0x408999` test only for zero, and the yaw term is linear in `delta`. The EMP
  controls (`0x4085d4..0x408623`) act on the smoothed values in this order: bit 1 zeroes the
  throttle, bit 2 negates it, bit 4 negates the smoothed steer, bit 8 sets it to `-1.0`
  (`0xbf800000`). `FunEmpState::apply_controls` performs the same four operations in the same
  order. Throttle direction (`0x409185..0x4091b8`): `+0x7a4` becomes 0 for a positive throttle,
  1 for a negative one, and is unchanged at zero. Branch B negates its yaw increment when the flag
  is set, as `original_physics.cpp` does.

Observed right steer, `analysis/raw/qa-harness/mcr13-mine-buy-b` (P0 Micro, model 0, no upgrades,
grid pose at tick 0; manifest `p0_keys` `[500,540,5]`, `[540,546,129]`, `[546,700,9]`, half-open):

- Left on polls 504..534. No steer key on poll 540 (telemetry `input_mask` 129, steer 0). Right
  (`steer_target` and `steer_smoothed` = +1.0, `driver_steer_i8` = +100) on polls 546 onward.
- Native replay on the full DAT course (`fun_pair_replay`, driven by a local script because the
  capture has no `prepared_pose`, not committed): P1 (model 0) is exact in every window. P0
  health and EMP fields are exact. P0 position and planar velocity: ticks 480..545 within 7.8e-10
  (x) and 5.1e-9 (vx); ticks 546..700 within 1.2e-7 (x) and 5.6e-8 (vx); ticks 701..809 within
  1.1e-7 (x). The error grows smoothly through the right window and has no step at the 546 poll.
  No sign-dependent discontinuity appears; a sign error would give differences of order 0.1.
- Embedded regression: `tests/fun/combat_scenario_test.cpp`, `kOriginalRightSteerTrace` (ticks
  504..623, planar position and velocity), with the model 0 fixture `micro_right_steer_capture_car`
  on a flat course. The trace stops at tick 624: the original's P0 takes 8 health damage there
  (60 to 52) and its velocity jumps by about 2.7. The flat fixture has no course barrier, so the
  trace cannot cover that contact. The full-course replay does reproduce it.
- Model 0 anchors (probe of the pinned DAT, same method as the model 4 anchors): radius
  0.0452568382, aspect 0.50728476, wheel 0.0166375022, wheelbase 0.136427507, centre
  0.0464384779. The model 4 probe reproduces the constants already in the test exactly.

Reverse and brake: superseded by the round-8 captures below (this paragraph was true before
2026-12-08 round 8). The course-24 reverse-phase drift recorded in `docs/DEVIATIONS.md` is still
open; round 8 covers world 41 only.

## Reverse and brake, round 8 (2026-12-08, observed and native-compared)

Labels: **observed** = Original runtime capture; **native-compared** = `fun_pair_compare.py` against
`fun_pair_replay` on the full world-41 DAT; **static** = pinned x86 (section above).

Pilots (`fun_purchase_contact_run.py`, isolated headless Wine, profile hash `4cf7647c` before and after,
1-minute load below 3 before each start). Both cars start at the prepared pose
`5482646,-2439214,0,1570796,0,1000000` (P0 at its grid cell, yaw pi/2, facing +Y, so DOWN is
backward, toward -Y). P1 starts at its grid cell (4.852646, -2.439214), facing +Y. Pose tick 499,
keys start at 500, end tick 700, one level-0 Micro per car, `--buy defense:1` (a purchase the
pair replay already models; no rear key is pressed).

| Run | P0 keys (half-open, mask 0x02 down, 0x01 up) | P1 keys | Result |
| --- | --- | --- | --- |
| `mcr13-rev-p0-rest-a` | `500:580:0x02` | parked | **no race** (runner timeout at 600 s; `--buy none` model 0 route, the only failed launch of round 8; not compared) |
| `mcr13-rev-both-a` | `500:580:0x02` (reverse from rest) | `500:560:0x01`, `560:620:0x02` (brake while moving) | captured; native-compared, see below |
| `mcr13-rev-both-b` | `500:560:0x01`, `560:620:0x02` (brake while moving) | `500:580:0x02` (reverse from rest) | captured; native-compared, see below |

These two runs use the three pilots allowed for this path in round 8 (the failed launch counts).
P0 and P1 each reverse from rest and each brake while moving, in the two runs. The brake is a
DOWN span after an UP span, so the car reverses through zero in the brake window.

Observed planar velocity (`native_pair_replay.csv` of the same run, which equals the Original rows
to 1e-15; y is the travel axis):

| Tick | `rev-both-a` P0 (DOWN from rest) vy | `rev-both-a` P1 (UP then DOWN) vy | `rev-both-b` P0 (UP then DOWN) vy | `rev-both-b` P1 (DOWN from rest) vy |
| ---: | ---: | ---: | ---: | ---: |
| 520 | -0.683563 | +0.683563 | +0.683563 | -0.683563 |
| 540 | -1.372107 | +1.372107 | +1.372107 | -1.372107 |
| 580 | -1.934900 | +0.858555 | +0.858555 | -1.934900 |
| 600 | -1.458289 | -0.014899 | -0.014899 | -1.458289 |
| 640 | -1.036770 | -0.845466 | -0.845466 | -1.036770 |

Reading: DOWN from rest accelerates the car backward (vy negative, 0.68 per 20 ticks at the start).
Released at 580 the speed decays (-1.93 to -1.04; the drag term is from the native model, not separately observed). UP accelerates the car forward until
the DOWN span begins at 560; the car then brakes through zero (+1.77 at 560, +0.86 at 580, -0.01 at
600) and reverses. The two cars are mirror images of each other in the first 40 ticks, as the
symmetric start and opposite keys require.

Native comparison (`fun_pair_compare.py RUN --native-bin fun_pair_replay --model0 0 --weapon -1
--rounds 0 --model1 0 --fire-tick 504 --hold-until 504 --end-tick 700 --world 41`, 202 rows per car,
ticks 499..700):

- `rev-both-a`: P0 max abs diff x 0, y 8.9e-16, vx 2.1e-21, vy 6.7e-16; P1 vy 0, vx 3.7e-21.
- `rev-both-b`: P0 max abs diff x 0, y 1.8e-15, vx 1.0e-20, vy 1.1e-15; P1 vx 3.9e-21, others 0.
- Health, EMP words and glue are identical on both cars in both runs (no contact, no weapon).

Result: **native matches the Original for reverse from rest and for brake through zero, for both
drivers.** No native change was needed.

Embedded regression: `tests/fun/combat_scenario_test.cpp`, `kOriginalReverseTrace` (P0 of
`rev-both-a`, ticks 520..640) and `kOriginalBrakeTrace` (P0 of `rev-both-b`, ticks 520..620), on the
model 0 flat fixture with the start yaw written as the shim writes it (1570796 micro-radians). The
tolerance is 1e-6 on planar position and velocity. The flat fixture reproduces the full-course replay,
which implies no barrier contact in these windows (inferred from that agreement).

Replay tool change (QA harness, `analysis/qa_harness/fun_pair_replay.cpp`): `apply_key_spans`
now ORs the masks of all spans on a tick before mapping them to input, so opposite keys on
overlapping spans cancel (`original_input_from_drive_keys`), as the shim and the original do. It
previously let the later span win. Neutrality on the existing captures: `mcr13-emp-m4-a` (players,
projectiles, special: identical to the previous compare JSON; projectile max 4.9e-9) and
`mcr13-mine-m4-rear-b` (players and rear items identical).

Not covered by round 8: reverse at higher speed (the peak here is 1.93 units/s), reverse into a
barrier, reverse on a slope, and the course-24 reverse-phase drift (solo physics, a different course; still open).

Input mapping:

- `original_input_from_drive_keys` (`include/mcr/simulation/original_physics.hpp`) implements the
  poll arithmetic. `map_drive_keys_to_original_input` in the native drive loop delegates to it
  (the previous body was equivalent but untested). `original-physics` checks each key, the
  opposite-key cancellation and the reverse sign.
- **Replay tool (fixed in round 8).** `fun_pair_replay.cpp` `apply_key_spans` used to write each
  span's bits in turn, so where two spans overlapped on one tick with opposite directions the later
  span won. It now ORs the masks per tick before mapping to input, as the shim does. No existing
  manifest has such an overlap (checked on the EMP and rear captures in round 8).
- Test hook: `combat-scenario` ("right steer capture") and `original-physics`
  (`test_steer_mirror_and_drive_key_mapping`: a right run is the mirror of a left run about the start
  x, to 1e-9 for models 0, 2 and 4).

## Unresolved

1. **Reverse and brake: observed in round 8 (world 41, both drivers; see above).** Reverse on the
   course-24 drift (solo physics) and reverse at higher speed or into barriers remain unverified.
2. **Byte-to-float scale.** The division by 100 is not located in the disassembly. The
   observed values are exactly ±1.0.
3. **Analog input.** Not decoded; the QA path uses the keyboard only.
4. **Wheel anchors.** The fixture uses the production routine's model 4 anchor points.
   They do not affect this window (no barrier contact), so they are unverified against
   the original's wheel contacts.
5. **Scope of the wheelbase change.** Every `CombatScenario` participant built from the
   production routine now uses the model wheelbase. Fun-mode and QA scenario numbers
   change where steering is involved. The effect on the full ctest suite is reported in
   the PR.
6. **Oil recovery decrement and glue, EMP-mine and cluster runs** are not re-captured here.
7. **D-09 is unchanged.** D-09 describes the A1 native drive model in `vehicle_simulation`
   (`native_drive_loop`), not the `original_physics` port used by the pair replay.

## Reproduce

```bash
objdump -d -Mintel --start-address=0x41f160 --stop-address=0x41f190 \
  original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x447f50 --stop-address=0x448020 \
  original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x40d2b0 --stop-address=0x40d370 \
  original/asphalt-duell/AsphaltDuell.exe
c++ -std=c++20 -O1 -Iinclude -o /tmp/fun_pair_replay analysis/qa_harness/fun_pair_replay.cpp \
  build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
python3 -I analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-mine-m4-rear-b --native-bin /tmp/fun_pair_replay \
  --model0 4 --weapon -1 --rounds 0 --model1 0 --fire-tick 504 --hold-until 504 --end-tick 640
ctest --preset dev -R combat-scenario --output-on-failure
```

The compare command writes `pair_compare.json` and `native_pair_replay.csv` into the
capture directory (ignored raw output).
