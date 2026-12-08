---
title: "MCR-13 combat and equipment inventory (Phase A, refreshed 2026-12-08)"
summary: "Repository audit of every front weapon, rear item, special, upgrade, pickup and the damage pipeline: native owner, original evidence, tests, fidelity status and remaining gaps. Refreshed from the round 1 to round 6 evidence; the detailed per-row status is in the parity matrix."
category: evidence
status: current
tags:
  - evidence
  - combat
  - equipment
  - mcr-13
---

# MCR-13 combat and equipment inventory

Status vocabulary: verified (V), partial (P), divergent (D), inferred (I), missing (M).
"Bounded" means verified only for the captured, prepared or cadence cases. Pinned
`AsphaltDuell.exe` SHA-256 `75df2508…26d18af`. The authoritative per-row status, the
evidence class and the test names are in [MCR-13-PARITY-MATRIX.md](MCR-13-PARITY-MATRIX.md);
this file summarises it.

## Front weapons (`FunFrontProjectileWorld`)

| Weapon (ID) | Native | Original evidence | Status |
| --- | --- | --- | --- |
| Standard MG (0) | table row, 24-tick cadence | `FUN_00411390/11b40/117c0`; world-42 ramp prepared shot (max XY 4.6e-9) | V (bounded) |
| Laser (4) | two shots, spread 0.06 | world-41 edge removal; natural 2P kill; world-42 ramp (max XY 4.9e-9) | V (bounded) |
| Missile (3) | accel 10, cap 7.5 | natural 2P kill; world-42 ramp (max Z 8.9e-8); world-43 boundary | V (bounded) |
| Plasma (2) | reflects, no ground follow | world-42 and world-43 ramps; descending slope; no vehicle hit | P |
| Disruptor (8) | persists, per-shot hit mask | garage-bought hit on a parked Micro (two projectiles, native exact); world-42 ramp | V (bounded, parked opponent) |
| EMP-Missile (6) | damage 10 + EMP 360 | garage-bought two-car hit (native replay exact on 403 ticks); world-42 ramp | V (bounded, parked opponent) |
| Swarmer (5) | six-shot fan | garage-bought volley (two hits at 535, four at 536 after the D-29 fix); world-42 ramp; fire cue missing (D-25) | P |
| Homing (1) | nearest participant ahead, scan 0-7, owner excluded | one prepared target-ahead run, garage-bought parked hit, moving P1 hit (tick 537) | P |
| Quantumtorpedo (7) | accel 5, reflects, follows ground | world-42 and world-43 ramps match; flat bank run has D-32 (z one tick early, max 0.0043) | D (D-32 open) |
| Cluster fragment (9) | 8 shots, reflects | clustermine expiry (8 fragments, native identical through 700); fragment hit on parked P1 (P1 60 to 40, exact) | P |

Plasma and Quantumtorpedo ground-following and reflection now have original runs on
worlds 42 and 43 (the GOAL section 6 terrain items). Edge-height operand D1 is static only.

## Rear items (`FunRearMineWorld`)

Mine (0), Oil (1), Glue (2), EMP-Mine (3), Clustermine (4): all P. Each has at least one
non-owner contact or expiry observed in an original run under a prepared or purchased pose
(see the matrix, section 2). The shared object pool with `FUN_0040f630` slot allocation and
eviction is implemented (`fun_rear_pool.hpp`, `FunRearMineWorld`), and `fun-rear-pool` tests
it. Open: a full-pool capture in the original, contacts on moving cars, and the EMP-mine
shield ordering inside `FUN_0040e5a0`.

## Specials, upgrades, pickups

| Item | Status | Note |
| --- | --- | --- |
| Ram-Booster | P | Garage special cell (`FUN_004229f0`, test `0` sets `+0xb08 = 1`) reaches the car-to-car routine. A purchased pair matches: P1 takes 31 against 7 in the control, with native positions and yaw exact. Default sessions do not run car-to-car collision; no live race with the opt-in pass has been captured. |
| Active armor | P | Purchased flags `+0xb09`, `+0xb8c` observed; block window (15, 1000) on a prepared run. An absorbed hit in an original run is not captured. |
| Jumpjets | V (bounded) | Level 1, model 0, flat ground; purchased refill 1 to 0 to 1. |
| Nitro | V (bounded) | Level 1, model 0. |
| Motor / Tire / Armor upgrades | P | Formula exhaustive for 8 models and levels 0-5. Runtime: levels 1-5 in each category, all 8 models at purchased levels (twelve runs, tick 504). Driving effects beyond tick 504 not measured. |
| Steering and throttle input | P | Right steer (`mcr13-mine-buy-b`, polls 546..623) matches the original; reverse and brake not captured (static only). See the steering note. |
| Ammo Up | P | Natural drive-over run `mcr12-natural-ammo-up` (ammo 0 to 1 at tick 552; raw output not in this checkout); purchased Jumpjet refill with a prepared contact. |
| Armor Up | P | Pickup effect static (event 4, latch clear, health to maximum). `fun-low-health-latch` tests it on a synthetic course; no original pickup run is compared. |
| Damage `FUN_0040ef00` | P | Direct hits verified (bounded). `fun_damage.hpp` models the `+0xa0c` source and the `+0xb0c` 40-tick window (`+0xb90` not re-checked in this pass); the low-health latch presentation consumer is unmodelled. |
| Car-car collision `FUN_0040d9b0` | P | Opt-in pass in the Fun drive loop and the `CombatScenario` pairwise step. The owner's extents are derived from the model payload (D-30). The `+0xaa8` term is the nominal speed, not a mass. Natural pair (two contacts) and purchased Ram-Booster pair (two contacts) match. |

## Architecture status (owner-centric assumptions)

1. Shots carry their owner (`car_participant_`, per-shot `owner`); attribution is per shot. Resolved.
2. Owner immunity is per shot and per owner, not `participant == 0`. Resolved.
3. Homing scans participant indices 0-7 in ascending order, owner excluded (`FUN_00411b40` range). Resolved for the eight-slot game; hosted fixtures are native-only.
4. One front projectile world per participant (`CombatScenario`, hosted cars); the rear pass is shared, as in the original's single object pass. Partly resolved: the drive loop owns the local participant's world and the hosted cars each have their own.
5. The local human is participant 0 in the drive loop's projectile, rear, attribution and lifecycle code. QA fixtures (IDs 1..7) are stationary targets for projectiles and rear objects; hosted cars can drive scripted inputs but never AI-steer. Resolved for the solo path.
6. Weapon flags for follow, reflect and homing come from the definition row. No other ID-keyed logic was re-audited in this pass.

## Garage-to-gameplay transfer (native, all eight models)

`tests/fun_garage_transfer_test.cpp` (`fun-garage-transfer`) buys every item
through `garage_buy_item` and `garage_upgrade_slot`, then converts the loadout
with `fun_front_weapon_ids`, `fun_front_refill_state`, `fun_ram_booster_equipped`
and `fun_vehicle_parameters`. Its expectations are independent literals.

- **Observed in the tables (`FUN_0044f380`, `FUN_0044f730`):** mounts
  `1,1,2,3,3,2,2,2`; availability strings keyed by runtime ID; display order
  `4,0,3,2,8,6,5,1,7` maps list cell to runtime ID (weapon IDs are never list
  positions). The test checks each of these.
- **Capacities are static-verified** (`MCR-13-EQUIPMENT-CAPACITY.md` section 1.3): front
  `level x capacity` (10 for the machinegun, 1 for the others), rear `level x 1`, extras the raw
  level, Active armor one charge, Ram-Booster a flag with no charge. The earlier "extrapolated"
  wording is obsolete.
- Refill (`refill_fun_equipment`, `FUN_0040ed20`) restores every slot to its
  purchased amount and is idempotent. Exhaustion and refill of the front and
  rear are exercised in `fun-session-lifecycle`.

## Priority order (remaining work)

1. D-32 (Quantumtorpedo owner immunity start on the bank run, z one tick early).
2. Fire cues for Swarmer and EMP-Missile (D-25) and the terrain impact keys.
3. Natural or prepared moving-target captures for Disruptor, EMP-Missile, Swarmer and rear items.
4. A live race with the car-to-car pass enabled; the spark handle and the `c > 0` branch.
5. Reverse and brake against the original (no DOWN-span capture yet); the course-24 reverse-phase drift.
6. Upgrade driving effects beyond tick 504 (GOAL section 11 list).
