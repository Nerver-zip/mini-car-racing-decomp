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
| `FUN_0040d380` | `0x40d380..0x40d43d` | `+0x795 = 0`, `+0x90c = +0x8b8`, input-latch fields cleared, `FUN_0040eb50(7)`. |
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

## Verification

- `ctest --preset dev -R time-trial-session`: stage schedule (121/241/361/481/
  1201), zeroed pre-green counters, false-start destruction, pinned respawn
  timer, post-green respawn pose, valid start after green, finish control lock.
- `course-candidate-local-asset` (local DAT only): for all 35 Liga courses,
  full throttle from the Time Trial slot (model row 2) crosses the start line
  between ticks 1 and 300, is destroyed exactly once and respawns after
  green; course 0 must cross at tick 35 exactly as the original capture.

## Limitations (UNVERIFIED / not reconstructed)

- **Partially verified only.** Course 0 / model row 2 is compared against the
  original capture above (crossing tick 35, health -999920, freeze from tick
  37; asserted in `course-candidate-local-asset`). Other courses/models, the
  post-green respawn (the capture ends at tick 119, before green), the
  countdown stage transitions beyond stage 1, and all rendering are
  native-only or unobserved.
- `+0x808 == -(+0x80c)` is derived from `FUN_00408110`, not read from a
  runtime dump (the rear probe is not exercised by the capture). The original walks only the
  spatial-grid candidates (`FUN_0044ce00`); native tests every segment.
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
| Object collision dispatch `FUN_0040fcd0` switches on object kind through the table at `0x410134`: kinds 0, 1, 2 -> cases 0..2; 10..13 -> cases 3..6; 20..23 -> cases 7..10; every other kind (including 6, 7, 8) -> `0x4100fa`, an empty case. | `0x40fcd0..0x410101` | Observed |
| Case 0 / case 2: `FUN_0040ef00(30 or 40)` then `FUN_0040d190(0.8)` (vertical kick `vz = (fwd . v_planar) * tan(pitch) + 0.8`) and, for case 2, `FUN_0040d1f0(point, 1.0)` (planar impulse away from the object, sets grip `+0x8b4 = 0`). | `0x40fcff`, `0x40fe2c`, `0x40d190`, `0x40d1f0` | Observed formulas; object identity unknown |
| `FUN_0040efd0` sets `+0x888 = 1` and a spin direction `+0x88c = +-1` from the sign of smoothed steering `+0x894` (parity of `forward.x * [0x45c3b0]` when zero). The QA shim labels `+0x888` "oil_spin_active"; the label is **unverified**. | `0x40efd0..0x40f055` | Observed code; semantics inferred |
| `FUN_0040e550` applies 20 damage once and a `+0x7a8` timer of `+0x8b8 / 5` ticks. | `0x40e550..0x40e593` | Observed |

Open: which object kind each of oil / glue / water / green booster / red
booster / mine maps to at collision time (kinds 6, 7, 8 hit an empty case in
`FUN_0040fcd0`, so their effect is applied elsewhere, probably in the driver
ground/surface pass), and the booster data path. None of this is
reconstructed natively; no hazard behavior should be claimed from the
`booster_timer` / `oil_spin_*` state fields, whose original-offset names were
chosen by an earlier session without verification. An original QA capture
over a course containing each record type is the next required experiment.

## Barrier collision damage (implemented, formula observed, mapping partly inferred)

`FUN_00409650` `0x409c21..0x409d24` (constants read from `.rdata`: `0x45c1c0 =
0.5`, `0x45c4a0 = 1.4`, `0x45c49c = 0.45`, `0x45c39c = 10.0`):

```
n      = accumulated barrier normal (pointing into the track)
vnr    = clamp((v . n) / |v|, -1, 0)           // pre-bounce planar velocity
u      = clamp(-(fwd . n), 0, 0.5) + 0.5
raw    = -(u * vnr) * |v|
s      = clamp(raw / (+0xaa8 / 2) * 1.4 - 0.45, 0, 1)
damage = ftol(s * 10 + 0.5)                    // FUN_0040ef00(damage, cause)
```

Native: `step_original_vehicle` subtracts that damage from `current_health` on a
barrier hit (`src/simulation/original_physics.cpp`); regression
`tests/original_physics_test.cpp` (head-on run costs 1..10 of 80 health, free
driving none). Limitations: `+0xaa8` is the divisor in `speed / +0xaa8`
(`0x408aa1`); mapping it to `OriginalVehicleParameters::nominal_speed` is
UNVERIFIED, the hit-sound / `+0xab8` cooldown / `+0xb7c` side effects and the
cause index are not reconstructed, and no original capture of a damaging
barrier hit has been compared (current health is in QA telemetry, so this is
the next check). Outside a `TimeTrialSession` health below zero does not yet
destroy the car.
