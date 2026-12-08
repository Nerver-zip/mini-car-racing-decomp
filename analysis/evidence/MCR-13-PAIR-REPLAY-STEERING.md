---
title: "MCR-13 two-car replay steering: contact-anchor wheelbase, half-open key spans and P1 yaw quantization"
summary: "Cause of the P0 lateral-velocity error under steering in the two-car replay: CombatScenario did not bind the model's contact anchors, so the steering yaw used the 0.4 m axle fallback instead of the model wheelbase 0.19542 m. Also records the original's keyboard-to-steer path (input poll, key query, latch), the half-open key-span mapping of the replay tool, and the P1 heading quantization. Asset-free per-tick regression in tests/combat_scenario_test.cpp."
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

`tests/combat_scenario_test.cpp`, block "MCR-13 steering" (target `combat-scenario`):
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

## Unresolved

1. **Right, reverse and brake steering are not replayed.** Only one left-steer window
   (504..545) on one lane is captured. Symmetry and reverse/brake are unverified.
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
