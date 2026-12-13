---
title: "MCR-13 natural car-to-car sequence: per-tick order of motion, pair pass and boundary contact"
summary: "The natural replay mcr13-mine-natural-a diverged at tick 628 (native P0 lost 16 health, Original 9). The cause is call order inside the per-tick loop: the Original runs every car's motion, then the car-to-car pass, then each car's ground and barrier pass. The native ran ground, barrier and object pass for a car before the pair pass. The fix splits the vehicle step into motion and contact phases and orders them as the Original does, in CombatScenario and in the Fun drive loop. The natural replay now matches all 143 rows."
category: evidence
status: current
tags:
  - evidence
  - combat
  - parity
  - vehicle-collision
  - barrier
  - qa-harness
  - mcr-13
---

# MCR-13 natural car-to-car sequence: per-tick order

Scope: the natural two-car replay `analysis/raw/qa-harness/mcr13-mine-natural-a` (P0 drops a
mine, P1 is scripted to meet P0 and P0 then reaches the course boundary). Pinned exe
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. No new
Original capture was taken: this round used the existing telemetry and no headless Wine run.

## Observed (Original telemetry, `qa-io/fun_duel_emp.bin`, post-step rows)

| tick | car | health | position | velocity |
|---|---|---|---|---|
| 583 | P0 | 100 | (5.482646, -1.864311) | (-0.000000, 1.721998) |
| 583 | P1 | 60 | | |
| 584 | P0 | 94 | (5.487120, -1.851490) | (1.310559, 1.169002) |
| 584 | P1 | 55 | (5.327995, -1.792712) | (0.427988, 1.355073) |
| 627 | P0 | 94 | (5.838910, -1.296030) | (0.952061, 1.806343) |
| 628 | P0 | 85 | (5.845337, -1.281025) | (-1.094682, 0.794875) |
| 628 | P1 | 55 | (5.681011, -1.335946) | (1.126508, 1.230013) |
| 629 | P0 | 75 | (5.843990, -1.271330) | (-0.708675, 0.645964) |
| 629 | P1 | 51 | (5.680896, -1.329163) | (-0.409806, 0.774935) |
| 640 | P0 | 75 | (5.809917, -1.194018) | (-0.207275, 0.970056) |
| 640 | P1 | 51 | (5.648481, -1.256803) | (-0.196940, 0.841529) |

Pre-call pair state (`qa-io/fun_collision_calls.bin`): at tick 628 the pair pass finds an
overlap of depth 0.00305 and a zero impulse; at tick 629 the impulse is 0.675 and the damage
is P0 7 and P1 4. The Original's boundary hit at 628 is 9 damage (94 to 85), with no car-to-car
damage that tick.

Original call sites in `FUN_004201b0` (disassembly of the pinned exe, observed):

- `0x420250` calls `FUN_00403870`; `0x42027d` calls `FUN_00408470` (per-car motion gate).
- `0x4202a0..0x4202e2` is the car-to-car loop; `0x4202bd` calls `FUN_0040d9b0` for each pair.
- `0x420306..0x42038e` is the per-car physics loop: `0x42030d` calls `FUN_004083f0`,
  `0x42031d` calls `FUN_0044c4c0`, `0x42032f` calls `FUN_0040a0a0` (ground), `0x420344` calls
  `FUN_00409650` (barrier), and `0x42038e` loops back.
- `0x4204ec` calls `FUN_0040f900` (object pass).

## Before the fix (native order, observed)

The native ran, for each car in turn, motion, ground, barrier and object pass, and only then
`resolve_vehicle_pair` after the car loop. At tick 628 the native P0 took the boundary hit
first, reversed its velocity (vx 0.49 against the Original's -1.09) and then met P1 in the
pair pass, so it lost 16 (9 from the barrier and 7 from the pair). Mismatch first at 628.

## Inferred

The 628 divergence is the call order alone. With the Original's order, the pair pass sees the
pre-barrier state of tick 628 (depth 0.00305, zero impulse), so its 7-point car-to-car damage
does not occur there; the boundary hit alone gives 9.

## Change

- `step_original_vehicle` is split into `step_original_vehicle_motion` (finite check, control,
  dynamics, booster, bookkeeping, anchors) and `step_original_vehicle_contact` (ground,
  barrier, object pass, skid marks, emp tick and tick counter). The old entry point runs both.
- `CombatScenario::step` runs motion for every active car, then the pair pass, then contact for
  every car (inactive cars run `step_inactive_original_barriers` after the pairs).
- The spin/glue/hazard bookkeeping moved into the motion phase; the verified readers do not
  depend on the contact order.
- The self-sourced damage helper `apply_fun_self_sourced_damage` is shared by both phases; the
  barrier lambda (barrier source) is unchanged.

## Results (observed, local builds)

- Natural replay after the fix: 143 of 143 rows match. Health exact; positions within about
  1e-8; velocities within about 1.6e-7.
- Pair replays, HEAD against the new code, are bit-identical on 14 collision-capable runs.
- Course-24 `left_turn` native compare: unchanged (360 ticks, raw pose 4.9e-6). The fix does
  not change the course-24 reverse-phase drift note in `docs/DEVIATIONS.md`.
- Stored outputs `mcr13-r13-haz46-parked-a` (health first difference at 499),
  `mcr13-r30-native-pilot` and `mcr13-r31-mixed-native-pilot` (P1 at 531 and 510) are
  unchanged by this fix: HEAD and the new code agree on them under the flags used here. These
  are pre-existing mismatches, not addressed here.

## Regression test

`tests/fun/fun_rear_pair_asset_test.cpp`, natural block (asset-gated, skip 77 without the DAT):
P0 health 100/94 at 583/584, P0 94 to 85 at 628, P1 60 to 55 at 584, P1 unhurt at 628,
P0 and P1 positions and velocities at 628 and 629 and P0 velocity at 640 within 1e-6 of the
rows above. Against the HEAD objects (`op.o`, `cc.o`) the 628 checks fail (P0 takes 16) and
the new objects pass.

An asset-free synthetic barrier-then-pair test was first attempted in
`tests/fun/combat_vehicle_collision_test.cpp` and dropped: its spawn overlapped the two cars, which
made the checks vacuous. The asset-free test is now `test_barrier_contact_follows_the_pair_pass`
in `tests/fun/fun_vehicle_collision_pass_test.cpp` (see the next section).

## Fun drive loop (round 21)

The Fun drive loop (`src/app/native_original_drive_loop.cpp`) had the same contact-before-pair
order. It now runs, in each Fun update: owner motion (`step_original_vehicle_motion`), QA fixture
motion (in `FunQaStationaryParticipants::pre_step`, opt-in physics only), hosted motion
(`FunExtraFrontHost::step_vehicle_motion`), then the car-to-car pass, then owner contact (or the
inactive barrier pass and tick for a destroyed driver), QA contact (`contact_step`), and hosted
contact (`step_vehicle_contact`). Non-Fun sessions keep the single owner step. In a Fun session
`session` is null (the loop rejects Time Trial and replay with the Fun session), so the owner's
session post-step is not in this path.

The QA fixture test (`fun-qa-stationary-participant`) now calls `contact_step()` after
`pre_step()`: its opt-in check runs the motion in `pre_step` and the contact afterwards, and the
two together equal the production step bit for bit (the first run failed on the old expectation
that `pre_step` alone ran the contact).

The headless test `test_barrier_contact_follows_the_pair_pass` (`fun-vehicle-collision-pass`,
asset-free) uses a barrier at x = -40. Hosted car 1 is driven left at 1.0 from x = -39.9; parked
car 2 is at x = -39.695 (boxes apart at spawn; they overlap below 0.2). In the loop order the pair
pass finds no contact and the car is turned right by the barrier; contact first gives one
car-to-car contact (checked in the same test, so the order is observable). With no pair in the
tick, the split hosted steps equal the production `step_original_vehicle` bit for bit.

## Not verified

- No headless Wine capture was run for this round; the numbers are the existing Original
  telemetry. The Fun loop's order is not captured against the original.
- The loop itself is not unit-tested (it lives in the app and needs the course assets for the
  full run); the headless test covers the shared functions the loop calls, in the loop's order.
- Object-pass (`FUN_0040f900`) placement across cars in multi-car ticks is not verified.
- The object pass still uses the self-sourced damage lambda (type-2 hazard source = self)
  that was already present before this change.
