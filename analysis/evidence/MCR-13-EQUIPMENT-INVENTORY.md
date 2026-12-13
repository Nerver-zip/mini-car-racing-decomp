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
| Plasma (2) | reflects, no ground follow | World-41 bounces, ramps and vehicle impacts, world-43 slope reflections at 519 and 521, closed-gate plateau pass, world-47 crest. Exact edge identity remains open. | P |
| Disruptor (8) | persistent projectile with per-target mask | Two moving and two parked opponents hit in separate three-car runs | V (bounded) |
| EMP-Missile (6) | damage 10 + EMP 360 | garage-bought two-car hit (native replay exact on 402 ticks); world-42 ramp | V (bounded, parked opponent; fire key 379 static) |
| Swarmer (5) | six-shot fan | garage-bought volley (two hits at 535, four at 536 after the D-29 fix; two-car replay exact, worst 3.4e-7); world-42 ramp (worst 4.8e-7); fire key 379 static | V (bounded, parked volley and world-42 ramp) |
| Homing (1) | nearest eligible participant ahead, owner excluded | Moving P1 hit at 537, two moving opponents, R219 direction change at 533 after a P2 kill | V (bounded) |
| Quantumtorpedo (7) | accel 5, reflects, follows ground | world-42 ramp and face; world-43 ramp (wall reflection tick 569); world-43 bank run (owner immunity exact on 597 ticks, D-32 fixed) | V (bounded, D-32 fixed) |
| Cluster fragment (9) | eight shots on expiry | Parked and moving contacts, including R220 wall reflection | V (bounded) |

Plasma and Quantumtorpedo ground-following and reflection now have original runs on
worlds 42 and 43 (the GOAL section 6 terrain items). Edge-height operand D1 is static only.

## Rear items (`FunRearMineWorld`)

Mine (0), Oil (1), Glue (2), EMP-Mine (3) and Clustermine (4) each have
bounded non-owner and moving-target evidence (matrix section 2). The native
shared pool implements slot allocation and eviction. The prepared full-pool
allocator trace is separate from natural saturation, which remains open.
R225 leaves the owner active at zero health. R228 destroys the owner at
-20 and removes one Deathmatch point. See [the damage replays](MCR-13-DAMAGE-HANDLING-EFFECTS.md).

## Specials, upgrades, pickups

| Item | Status | Note |
| --- | --- | --- |
| Ram-Booster | V (bounded) | Purchased approach contact (31 damage against 7 in the control) and R213 separating contact. The viewer enables pair collisions in equipped Fun sessions. A live boosted contact comparison remains open. |
| Active armor | V (bounded) | Purchased protection blocks Missile, EMP-Missile, Standard mine and Ram-Booster damage in the listed runs. R226 restores the spent charge via Ammo Up at tick 650. |
| Jumpjets | V (bounded) | Model 0 launches from rest and while moving. Flat and world-47 slope launch and landing evidence is in matrix section 3. |
| Nitro | V (bounded) | Model 7 and model 4 with level-3 engine, EMP-disabled input and world-47 slope cases in matrix section 3. |
| Motor / Tire / Armor upgrades | V (bounded) | Formula exhaustive for eight models and levels 0–5. Twelve parameter runs plus [5/5/5 driving on all eight models](MCR-13-UPGRADE-DRIVE-PARITY.md), tire-5 oil and glue, braking, reverse and R229 upgraded Micro destruction and respawn on a world-46 hazard. |
| Steering and throttle input | V (bounded) | Left and right steering, P2 driving, world-47 slope brake/reverse (R222) and world-41 reverse barrier (R224). Solo course-24 drift remains separate. |
| Ammo Up | V (bounded) | Full and depleted natural drive-overs, purchased and prepared slot refills, including R226 Active Armor. See section 5 of the matrix. |
| Armor Up | V (bounded) | Natural and prepared repairs and full-health contact. See [replacement evidence](MCR-13-PICKUP-REPLACEMENT.md). |
| Damage `FUN_0040ef00` | P | Accepted causes, signed 40-tick window and self-penalty verified in the control and R228. The exact barrier cutoff and mixed hazard attribution still need Original strikes. |
| Car-car collision `FUN_0040d9b0` | P | Opt-in pass in the Fun drive loop and the `CombatScenario` pairwise step. The owner's extents are derived from the model payload (D-30). The `+0xaa8` term is the nominal speed, not a mass. Natural pair (two contacts) and purchased Ram-Booster pair (two contacts) match. |

## Architecture status (owner-centric assumptions)

1. Shots carry their owner (`car_participant_`, per-shot `owner`); attribution is per shot. Resolved.
2. Owner immunity is per shot and per owner, not `participant == 0`. Resolved.
3. Homing scans participant indices 0-7 in ascending order, owner excluded (`FUN_00411b40` range). Resolved for the eight-slot game; hosted fixtures are native-only.
4. One front projectile world per participant (`CombatScenario`, hosted cars); the rear pass is shared, as in the original's single object pass. Partly resolved: the drive loop owns the local participant's world and the hosted cars each have their own.
5. The local human is participant 0 in the drive loop's projectile, rear, attribution and lifecycle code. QA fixtures (IDs 1..7) are stationary targets for projectiles and rear objects; hosted cars can drive scripted inputs but never AI-steer. Resolved for the solo path.
6. Weapon flags for follow, reflect and homing come from the definition row. No other ID-keyed logic was re-audited in this pass.

## Garage-to-gameplay transfer (native, all eight models)

`tests/fun/fun_garage_transfer_test.cpp` (`fun-garage-transfer`) buys every item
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

## Remaining work

Use [matrix sections 10 and 12](MCR-13-PARITY-MATRIX.md) for current
acceptance limits and the [terrain matrix](MCR-13-TERRAIN-SLOPE-MATRIX.md)
for per-cell provenance. Priorities include the unresolved world-40 route,
attribution on boundary contacts, natural pool saturation and full-pool
expiry, and gameplay verification of presentation and mixed effects.
