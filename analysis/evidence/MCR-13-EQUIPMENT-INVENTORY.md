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
| Plasma (2) | reflects, no ground follow | world-41 five bounces; world-42 and world-43 ramps; world-43 descending slope; world-47 crest; no vehicle hit | P |
| Disruptor (8) | persists, per-shot hit mask | garage-bought hit on a parked Micro (native exact); two-car and three-car penetration of parked cars (`mcr13-three-disruptor-diag-b`, exact); world-42 ramp | V (bounded, parked opponents) |
| EMP-Missile (6) | damage 10 + EMP 360 | garage-bought two-car hit (native replay exact on 402 ticks); world-42 ramp | V (bounded, parked opponent; fire key 379 static) |
| Swarmer (5) | six-shot fan | garage-bought volley (two hits at 535, four at 536 after the D-29 fix; two-car replay exact, worst 3.4e-7); world-42 ramp (worst 4.8e-7); fire key 379 static | V (bounded, parked volley and world-42 ramp) |
| Homing (1) | nearest participant ahead, scan 0-7, owner excluded | world-42 probes (worst 7.4e-8); moving P1 hit (tick 537, exact); two or more opponents not run | V (bounded, one opponent parked and moving) |
| Quantumtorpedo (7) | accel 5, reflects, follows ground | world-42 ramp and face; world-43 ramp (wall reflection tick 569); world-43 bank run (owner immunity exact on 597 ticks, D-32 fixed) | V (bounded, D-32 fixed) |
| Cluster fragment (9) | 8 shots, reflects | clustermine expiry (8 fragments, worst 5e-9); fragment hit on parked P1 (P1 60 to 40, exact over 302 rows) | V (bounded, parked-car hit; moving-car hit open) |

Plasma and Quantumtorpedo ground-following and reflection now have original runs on
worlds 42 and 43 (the GOAL section 6 terrain items). Edge-height operand D1 is static only.

## Rear items (`FunRearMineWorld`)

Mine (0), Oil (1), Glue (2), EMP-Mine (3), Clustermine (4): all V (bounded), one non-owner contact or expiry each, native-exact over 142 to 202 rows (worst 1.2e-9 to 7.7e-9).
non-owner contact or expiry observed in an original run under a prepared or purchased pose
(see the matrix, section 2). The shared object pool with `FUN_0040f630` slot allocation and
eviction is implemented (`fun_rear_pool.hpp`, `FunRearMineWorld`), and `fun-rear-pool` tests
it. Open: a full-pool capture in the original, contacts on moving cars, and the EMP-mine
shield ordering inside `FUN_0040e5a0`.

## Specials, upgrades, pickups

| Item | Status | Note |
| --- | --- | --- |
| Ram-Booster | V (bounded) | Garage special cell (`FUN_004229f0`, test `0` sets `+0xb08 = 1`) reaches the car-to-car routine. A purchased pair matches: P1 takes 31 against 7 in the control; native health exact, positions and yaw exact, velocity within 3e-8. Default sessions do not run car-to-car collision; no live race with the opt-in pass has been captured. |
| Active armor | V (bounded) | Purchased P1 armor (`mcr13-p1-armor-m2-a`): Missile absorbed at 530, second Missile 80 to 40 at 650, native exact (worst 5.6e-17); prepared P1 armor (`mcr13-t-armor-missile-a`) exact. Mine and collision sources against armor not observed. |
| Jumpjets | P | Level 1, model 0, flat ground; purchased refill 1 to 0 to 1. The raw runs are not in this checkout, so the comparison cannot be re-checked here. |
| Nitro | P | Level 1, model 0. The `mcr12-nitro-prepared` raw is not in this checkout (cited from notes). |
| Motor / Tire / Armor upgrades | V (bounded, parameter values) | Formula exhaustive for 8 models and levels 0-5. Runtime: levels 1-5 in each category, all 8 models at purchased levels (twelve stored runs, tick 504, bit-identical top speed, acceleration, nominal speed and maximum health). Driving effects beyond tick 504 not measured. |
| Steering and throttle input | V (bounded) for left steer, right steer and throttle; P for reverse and brake | Left steer `mcr13-mine-m4-rear-b` (exact); right steer `mcr13-mine-buy-b` (full-course replay 6e-8, embedded trace in `combat-scenario`); driver-2 throttle, left steer, brake and reverse `mcr13-p2-steer-a` (1.4e-8); reverse and brake world 41 both drivers (1.8e-15). Open: the solo course-24 reverse-phase drift (`docs/DEVIATIONS.md`), reverse at speed and into barriers. |
| Ammo Up | P | Natural drive-over run `mcr12-natural-ammo-up` (ammo 0 to 1 at tick 552; raw output not in this checkout); purchased Jumpjet refill with a prepared contact. |
| Armor Up | P | Pickup effect static (event 4, latch clear, health to maximum). `fun-low-health-latch` tests it on a synthetic course; no original pickup run is compared. |
| Damage `FUN_0040ef00` | P | Direct hits verified (bounded). `fun_damage.hpp` models the `+0xa0c` source and the `+0xb0c` 40-tick window (`+0xb90` not re-checked in this pass); self, environmental and vehicle-collision damage partial; the low-health latch presentation consumer is unmodelled. |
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

1. Done in round 11: D-32 is fixed and the Quantumtorpedo bank run is verified (bounded). Terrain and fire audio are wired but not observed.
2. Audible check of the wired cues (fire keys 383, 379, 395, 401, 405, 398; terrain keys 382, 397, 400, 409) and the MG variant keys (not played).
3. Natural or prepared moving-target captures for Disruptor, EMP-Missile, Swarmer and rear items.
4. A live race with the car-to-car pass enabled; the spark handle and the `c > 0` branch.
5. Reverse and brake against the original (no DOWN-span capture yet); the course-24 reverse-phase drift.
6. Upgrade driving effects beyond tick 504 (GOAL section 11 list).
