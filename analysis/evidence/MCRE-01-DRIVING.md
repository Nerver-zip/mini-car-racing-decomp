---
title: "MCRE-01 analog driving input evidence"
summary: "Portable player input resolution and synthetic fixed-step measurements of partial throttle, brake and steering through the existing vehicle path."
category: evidence
status: current
tags:
  - enhanced
  - gamepad
  - driving
---

# MCRE-01 analog driving input evidence

## Scope and evidence class

This note covers the player-input boundary in
`include/mcr/app/player_vehicle_input.hpp` and its asset-free regressions in
`tests/simulation/enhanced_player_input_test.cpp`. The resolver supplies an
`OriginalVehicleInput` to the existing vehicle and race-driver path. The
vehicle physics routine is unchanged.

The numeric results below are observed native test measurements.
They use a synthetic two-face flat ground,
`canonical_a1_initial_state()`, default stock parameters for each original
vehicle model, and the portable 120 Hz step path. They show that intermediate
normalized inputs reach the existing physics. They do not establish historical
analog behavior in the original executable.

The historical command boundary comes from the hash-pinned Asphalt Duell
executable, `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Existing static and replay evidence for `FUN_00447f50` at RVA `0x47f50`
records normalized steering and throttle as opposing-key differences and its
call into `FUN_0040d2b0` at RVA `0x0d2b0`. The recorded decode and replay checks
are in [MCR-13-PAIR-REPLAY-STEERING.md](MCR-13-PAIR-REPLAY-STEERING.md) and
[MCR-10-VEHICLE-PHYSICS.md](MCR-10-VEHICLE-PHYSICS.md). The original motion
routine `FUN_00408590` at RVA `0x08590` consumes normalized steering and
throttle values. These references support reusing the existing command path.

## Input resolution and command precedence

`PlayerVehicleInput.digital` carries the complete existing digital command,
including button bits. Steering and pedals have independent enable flags. A
disabled channel copies its digital value unchanged. Enabled steering is
bounded to `[-1, 1]`. Enabled throttle and brake are each bounded to `[0, 1]`,
then resolve to `throttle - brake`. Non-finite analog samples become neutral.
Calibration and deadzone handling are upstream in the gamepad mapping layer.
Its default stick deadzone is `0.12` and trigger deadzone is `0.04`. The
launcher accepts deadzones up to `0.80`. Values at or below the deadzone return zero.
Values above it are rescaled to `[0, 1]`. Stick sensitivity defaults to
`1.0` and is bounded to `[0.25, 4.0]`. It shapes the rescaled magnitude as
`pow(magnitude, 1/sensitivity)`. Calibrated stick center is subtracted and
normalized before splitting a stick into positive and negative bindings.
Digitalized actions use press/release thresholds `0.48` and `0.32` by
default. These are post-deadzone magnitudes. A held action uses the release
threshold to avoid chatter. The resolver independently sanitizes and clamps
the mapped command ranges.

Digital accelerate alone gives
`+1`, digital brake alone gives `-1`, and holding both gives `0`, as the
historical opposing-key difference does. Simultaneous analog pedal values use
the same signed balance. Equal values cancel, and the larger channel selects
the existing forward or brake/reverse path. Analog steering does not alter
buttons or pedal input, and analog pedals do not alter steering.

The signed targets enter [the original control latch](../../src/simulation/original_physics.cpp)
before recovery blending, airborne steering hold and surface scaling.
The existing simulation attenuates steering with speed and computes a turn
radius from the resulting angle and each model's wheelbase. Its grip test
selects the cornering or sliding branch. The visual wheel angle uses the
target at the same speed. This explains why setting the target also keeps
animation and the transition back to straight-line motion consistent.
Acceleration retains power, drag, gear direction and the course's surface
coefficients. The adapter adds no force or separate speed cap.

On the synthetic ground with face flag 1, the off-road test changes the
requested pair of steering and throttle from `(0.25, 0.5)` to `(-0.5, 0.25)`
at tick 3. The existing local poll keeps both old targets until tick 6.
The applied throttle falls by a factor of 0.8 on each intervening step and
starts the next poll at `0.25 × 0.8`. This checks twelve updates, including
two latches. It covers one surface type.

## All-model drive measurements

For each of the eight model indices, constant throttle commands were applied
for 120 integration ticks from rest. Values are the final planar `speed_2d`
in native simulation units per second. The tables use the test executable's
six-decimal output on x86-64 Linux.

| Model index | Throttle 0.10 | Throttle 0.25 | Throttle 1.00 |
| ---: | ---: | ---: | ---: |
| 0 | 0.523254 | 1.210994 | 2.234736 |
| 1 | 0.170287 | 0.566793 | 2.074976 |
| 2 | 0.153291 | 0.499359 | 2.016180 |
| 3 | 0.301085 | 0.922079 | 2.446502 |
| 4 | 0.309878 | 0.887439 | 2.523291 |
| 5 | 0.377806 | 1.050269 | 2.956732 |
| 6 | 0.391405 | 1.083134 | 3.048748 |
| 7 | 0.418829 | 1.153520 | 3.319106 |

For every model, 0.10 throttle produces positive movement below
0.25, and 0.25 remains below full throttle. The asset-free regression checks
these inequalities for every model. It also steps a full-scale analog
right-steer/accelerate command and its equivalent digital command for 120
ticks per model and compares the vehicle state digests. All eight pairs are
identical.

Brake was tested from an initial forward speed of 1.5 for 60 ticks. The table
reports the final velocity projected onto the car's forward direction.

| Model index | Coast | Brake 0.10 | Brake 1.00 |
| ---: | ---: | ---: | ---: |
| 0 | 0.931700 | 0.701894 | -1.740085 |
| 1 | 1.224666 | 1.114935 | 0.026656 |
| 2 | 1.320132 | 1.217953 | 0.246415 |
| 3 | 1.118056 | 0.945117 | -0.840559 |
| 4 | 1.187138 | 1.024363 | -0.633231 |
| 5 | 1.244774 | 1.044632 | -0.940487 |
| 6 | 1.255195 | 1.047374 | -1.002752 |
| 7 | 1.288053 | 1.062186 | -1.127706 |

The signed projection is strictly reduced from coast to partial brake to full
brake for every model. Full brake has already passed through zero and entered
reverse in six of these eight runs by tick 60. This is expected from the
existing signed brake/reverse path. The regression checks the ordering of
the signed projections across the transition through zero.

## Steering, wheel output and neutral alignment

With full throttle for 120 ticks, steering magnitudes 0.10, 0.25, and 1.00
produced the absolute yaw changes below in radians, relative to a straight
run of the same model.

| Model index | Steering 0.10 | Steering 0.25 | Steering 1.00 |
| ---: | ---: | ---: | ---: |
| 0 | 0.074580 | 0.186393 | 0.744275 |
| 1 | 0.064830 | 0.161296 | 0.716970 |
| 2 | 0.051578 | 0.128207 | 0.535487 |
| 3 | 0.102983 | 0.256896 | 1.181758 |
| 4 | 0.078695 | 0.196292 | 0.775745 |
| 5 | 0.091622 | 0.228554 | 1.104205 |
| 6 | 0.081786 | 0.204080 | 0.902381 |
| 7 | 0.074958 | 0.187074 | 0.844365 |

The full-scale response is nonlinear because the preserved physics can change
tire-grip state. These measurements establish intermediate yaw changes for
the tested inputs and models. A separate
60-tick coasting test with 0.25 steering and initial forward speeds 0.25,
0.5, 1.0, 1.5, and 2.0 produced a nonzero yaw change while retaining grip at
each tested speed.

Front-wheel response uses the existing visual steering state. A 0.25 command
produced a nonzero quantized render angle in all eight models. A 0.10 command
still produced nonzero simulation visual steering in all models, while the
existing byte-angle encoding rounded the rendered front wheel to center for
indices 0, 5, 6 and 7. This matches the existing 8-bit encoding path described
in [MCR-10-VEHICLE-PHYSICS.md](MCR-10-VEHICLE-PHYSICS.md). `FUN_0040bb80` at
VA `0x40bba3` stores a signed byte steer and the renderer at VA `0x423fe5`
decodes it using the `2*pi/256` step (`0.02454369` rad). The portable adapter
retains this granularity.

The same all-model test asserts full-steer rendered angle and nonzero wheel
spin at full throttle. A neutral-release case starts airborne at yaw `4.667041`
and forward speed `1.89`. One neutral-steering integration step produces the
existing yaw-grid snap and centers target, visual and rendered steering. With
0.25 steering, the same step preserves the original off-grid yaw path and
publishes a nonzero visual steering angle. The adapter therefore leaves the
original neutral alignment behavior intact.

## CPU isolation and regression commands

The digital gamepad regression checks all 512 combinations of the two
directions, two pedals and five equipment commands. For each of the four
analog switch pairs, full-scale input and keyboard-only input resolve to
the same commands as `lan::controls`, including opposing directions.

Twelve paired races compare a keyboard run to a gamepad run at every step
using the existing [LAN checkpoint](../../src/lan/checkpoint.cpp). The
gamepad uses digital or full-scale analog control on Easy, Medium and Hard
on both plain ground and dirt.
The input schedule includes turns, acceleration, coasting and braking.
Only the gamepad run calls the haptics observer. Each pair matches on the
initialization step and 480 ticks. These checks cover the fields in the
checkpoint, including CPU controller state, vehicle data, contacts, rank,
inventory, objects and the cosmetic random stream.

The first six pairs on plain ground did not trigger a motor command. For
the other six, both cars in each race use a flat surface with the dirt flag.
At 80% strength the observer requested low motor levels of 10,486 at tick
106 and 4,494 at tick 110, then stopped at tick 113. The high motor was
silent. The dirt cases require a nonzero pulse followed by a stop so a
silent observer cannot satisfy the comparison.

Two otherwise identical `RaceDrivers` instances ran 180 race steps with an
easy CPU opponent initialized 80 world units away from the human. The human
used digital accelerate in one run and resolved analog steering `0.40` plus
throttle `0.35` in the other. At every step, the CPU's command fields and
vehicle state digest remained equal between runs. This is a bounded native
CPU-isolation check on a synthetic course.

The asset-free `enhanced-player-input` CTest also covers independent feature
enabling, digital button preservation, digital and analog opposing-pedal
cancellation, finite/range edges, partial brake and throttle physics, and
neutral yaw and wheel alignment.

Run the focused checks and print the measurements from the repository root.

```sh
cmake --preset core
cmake --build --preset core -j2
ctest --preset core -R '^(gamepad-drive-input|enhanced-player-input|original-physics|time-trial-session|versus-seed-regression)$' --output-on-failure
build/core/mcr_enhanced_player_input_tests --measure
```

The reference executable was not run for these measurements. Physical
DualShock 3 feel and the full range of track surfaces remain unverified.
See the [milestone report](../../docs/MCRE-01-REPORT.md) for the separate
live virtual-controller and Classic comparisons.
