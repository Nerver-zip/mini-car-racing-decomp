---
title: "MCR-13 combat and equipment inventory (Phase A)"
summary: "Static repository audit of every front weapon, rear item, special, upgrade, pickup and the damage pipeline: native owner, original evidence, tests, fidelity status and prioritized gaps."
category: evidence
status: current
tags:
  - evidence
  - combat
  - equipment
  - mcr-13
---

# MCR-13 Phase A: combat and equipment inventory

Source: read-only repository audit (no new original-runtime capture). Status
vocabulary: verified (V), partial (P), inferred (I), missing (M), divergent (D).
"Bounded" means verified only for the captured/prepared cases. Pinned
`AsphaltDuell.exe` SHA-256 `75df2508…26d18af`.

## Front weapons (`FunFrontProjectileWorld`)

| Weapon (ID) | Native | Original evidence | Status |
| --- | --- | --- | --- |
| Standard MG (0) | table row, 24-tick cadence | `FUN_00411390/11b40/117c0` | V (bounded) |
| Laser (4) | two shots, spread 0.06 | world-41 edge removal, prepared self-hit, natural 2P kill | V (bounded) |
| Missile (3) | accel 10, cap 7.5 | FUN-MISSILE-ACCELERATION, natural 2P kill | V (bounded) |
| Plasma (2) | reflects, no ground follow (ID hard-code) | FUN-PLASMA-EDGE; no vehicle-hit capture | P |
| Disruptor (8) | persists, per-shot hit mask | FUN-DISRUPTOR-PERSISTENCE; no natural multi-vehicle hit | P |
| EMP-Missile (6) | damage 10 + EMP 360 | prepared self-hit only | P |
| Swarmer (5) | six-shot fan | two sample ticks, one self-hit | P |
| Homing (1) | nearest forward target, ID hard-code | static + one injected 3-target run | I/P |
| Quantumtorpedo (7) | accel 5, reflects, follows ground | one launch + one self-hit | P |
| Cluster fragment (9) | 8 shots, reflects | prepared owner hit, 3 reflections | P |

Plasma vs Quantumtorpedo slope behavior is still derived from ID hard-codes and
has no original slope experiment: the GOAL.md §6 matrix is **open**.

## Rear items (`FunRearMineWorld`)

Mine (0), Oil (1), Glue (2), EMP-Mine (3), Clustermine (4): all P. Update (MCR-13
rear-contact work, see `MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md`): every active
participant is now tested in `CombatScenario` with deployer attribution, from the
static object-pass rules. Still open: full-pool eviction, natural driving contacts
and any runtime capture of a non-deployer contact.
EMP-mine shield ordering inside `FUN_0040e5a0` is approximated.

## Specials, upgrades, pickups

| Item | Status | Note |
| --- | --- | --- |
| Ram-Booster | **P (garage to vehicle flag)** | The garage special cell 0 is copied into `OriginalVehicleState::fun_ram_booster_source` for Fun sessions (`fun_apply_ram_booster`). Only the car-to-car routine (`FUN_0040d9b0`, source flag `+0xb08`) reads it, and only in the opt-in `CombatScenario`. The solo race never calls it. No native writer of `+0xb08` in the Fun race is found (MCR-13 collision evidence, unknown 1), so the effect in a multi-car race is unverified. |
| Active armor | P | Block window (15,1000) verified; natural refill unobserved. |
| Jumpjets | V (bounded) | Level 1, model 0, flat ground. |
| Nitro | V (bounded) | Level 1, model 0. |
| Motor/Tire/Armor upgrades | V at 1/1/1 model 0; I elsewhere | `FUN_0040d440`; levels 2-5 and 7 other models unverified. |
| Ammo Up | V (one natural world-41 run) | |
| Armor Up | P | Prepared only; `+0xa14` clear unmodelled. |
| Damage `FUN_0040ef00` | P | `+0xa0c/+0xb0c/+0xb90` writes unmodelled. |
| Car-car collision `FUN_0040d9b0` | P | Opt-in `CombatScenario` pairwise step (MCR-13 rear-contact work); not in the native race loop. Collision extents and mass are caller inputs. |

## Architecture blockers (owner-centric assumptions)

1. `Shot`/hit records carry no owner; attribution is literal 0.
2. Owner immunity tests `participant == 0`.
3. Homing scans participants 1..7 only.
4. One front projectile world for the local participant (owner passed explicitly, `kLocalParticipant` = 0). Multi-participant front shots exist only in `CombatScenario`, which keeps one world per participant. The rear pass is shared: the drive loop deploys for the local participant and tests every active participant.
5. The local human is participant 0 in the drive loop's projectile, rear, attribution and lifecycle code. Fixtures (IDs 1..7) are stationary targets for projectiles and rear objects; they never deploy, fire or steer.
6. Weapon flags partly keyed on ID instead of the definition row.

## Garage-to-gameplay transfer (native, all eight models)

`tests/fun_garage_transfer_test.cpp` (`fun-garage-transfer`) buys every item
through `garage_buy_item` and `garage_upgrade_slot`, then converts the loadout
with `fun_front_weapon_ids`, `fun_front_refill_state`, `fun_ram_booster_equipped`
and `fun_vehicle_parameters`. Its expectations are independent literals.

- **Observed in the tables (`FUN_0044f380`, `FUN_0044f730`):** mounts
  `1,1,2,3,3,2,2,2`; availability strings keyed by runtime ID; display order
  `4,0,3,2,8,6,5,1,7` maps list cell to runtime ID (weapon IDs are never list
  positions). The test checks each of these.
- **Native model, not extrapolated from one capture:** the garage level sets the
  charge factor; front capacity is 10 per level for the machinegun (ID 0) and 1
  per level for the others (`fun_front_capacity_per_level`).
- **Extrapolated:** rear items 1 to 4 and the extra items (Jumpjets, Nitro)
  use one charge per level. Only the standard mine (ID 0) has evidence for its
  initial count (`FUN-MODE-RULE-STATIC.md`, standard-mine integration). Ram-Booster
  and Active armor are single charges (Active armor = one protection charge).
- Refill (`refill_fun_equipment`, `FUN_0040ed20`) restores every slot to its
  purchased amount and is idempotent. Exhaustion and refill of the front and
  rear are exercised in `fun-session-lifecycle`.

## Priority order (Phase B-E plan)

1. Per-shot owner/attribution (in progress this branch).
2. Reconstruct `FUN_0040d9b0` statically, then Ram-Booster through it.
3. Original slope/wall experiments for Plasma vs Quantumtorpedo (needs Wine harness).
4. Natural multi-vehicle captures for Disruptor, EMP-Missile, Swarmer, Homing.
5. Upgrade-level/model sweep via `FUN_0040d440` static formulas.
6. Rear items against non-owner moving participants.
