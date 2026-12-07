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
| Ram-Booster | **M (gameplay)** | Garage only. `fun_loadout.hpp` ignores special cell 0. The collision path (`FUN_0040d9b0`, source flag `+0xb08`) is now reachable in the opt-in `CombatScenario`, but no native writer of the flag from the garage special is found (MCR-13 collision evidence, unknown 1). |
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
4. One trigger/equipment array per world; rear mines credit owner 0. (The `CombatScenario` rear pool is now shared and credits the deployer; the native drive loop still uses one owner-only world.)
5. Drive loop wires one human participant; others are stationary QA fixtures.
6. Weapon flags partly keyed on ID instead of the definition row.

## Priority order (Phase B-E plan)

1. Per-shot owner/attribution (in progress this branch).
2. Reconstruct `FUN_0040d9b0` statically, then Ram-Booster through it.
3. Original slope/wall experiments for Plasma vs Quantumtorpedo (needs Wine harness).
4. Natural multi-vehicle captures for Disruptor, EMP-Missile, Swarmer, Homing.
5. Upgrade-level/model sweep via `FUN_0040d440` static formulas.
6. Rear items against non-owner moving participants.
