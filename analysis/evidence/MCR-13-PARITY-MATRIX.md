---
title: "MCR-13 parity matrix (GOAL section 18 dimensions, status per row)"
summary: "Decision-ready coverage matrix for the combat and equipment milestone: every front weapon, cluster fragment, rear item, special, upgrade category and pickup, the damage paths and the integration rows, each with its original source of truth, native file, regression tests, evidence class, status and remaining blockers. Built from the existing MCR-13 notes and grep-verified test names; 2026-12-07 purchased-state and prepared-pose captures were added for Ram-Booster, Active armor, the standard mine and oil. Lists the GOAL section 22 items that remain unmet."
category: evidence
status: current
tags:
  - evidence
  - combat
  - equipment
  - parity
  - mcr-13
---

# MCR-13 parity matrix

Date: 2026-12-07. Branch `feat/combat-equipment-parity`. Pinned
`AsphaltDuell.exe` SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

This matrix does not claim parity. It records, for each GOAL.md section 18
row, what is backed by evidence and what is not. The per-mechanic evidence
notes it draws on are listed in the Sources section.

## Method and limits

- **Runtime capture in this pass is limited to upgrades.** The twelve purchased
  upgrade captures (`mcr13-upgrade-*`, models 0 to 7 at purchased levels, plus two
  Time Trial snapshots) were compared with native without further Wine work, and
  their rows are observed (see the upgrade rows). Garage-bought mine and
  EMP-Missile contacts on a second driver were attempted under headless Wine
  (`mcr13-mine-buy-a/b/c`, `mcr13-emp-buy-a/b/c`); none produced a contact. The
  mine attempts used the Micro car, which cannot mount the standard mine, and a
  press span that missed the 6-tick poll; the corrected mine and oil runs
  (`mcr13-mine-m4-rear-b`, `mcr13-oil-m4-rear-a`, 2026-12-07) observe non-owner
  contacts under a prepared pose. The EMP
  path reached its three-pilot limit: `-b` stalled on the main menu under host load,
  and `-c` entered the race but the EMP-Missile purchase was refused because the
  default car (Micro, model 0) cannot mount weapon 6. Those rows keep their earlier
  status. Details: [QA harness blockers](../../docs/QA-HARNESS.md#garage-purchase-contact-pilots-mcr-13-2026-12-07-the-mine-path-was-unblocked).
- **Test names** were checked against the `add_test` entries in
  `CMakeLists.txt` and the test sources. Check labels quoted below come from
  those sources.
- **Hosted fixtures** (`FunExtraFrontHost`) are native-only. They drive the
  production damage code with scripted fire and rear levels. They give
  controlled multi-vehicle combat, but they are not Original evidence and
  close no Original-parity item.

### Evidence classes

| Class | Meaning |
| --- | --- |
| direct observation | Recorded from a running Original (trace, capture or natural run). |
| prepared experiment | Original run from a prepared pose or injected state (QA harness). |
| static | Read from the pinned executable (disassembly, tables). No run. |
| inference | Concluded from other evidence; not checked directly. |
| native-only | Only the native implementation and its tests; no Original counterpart. |

### Status values

- **verified**: matches the Original for the cases checked. A `(bounded)`
  suffix means only the captured, prepared or cadence cases were checked.
- **partial**: some behavior matches; a stated part is unverified or open.
- **inferred**: behavior is taken from static reading or a single case.
- **missing**: no evidence for the behavior, or no implementation for it.
- **divergent**: a known native difference from the Original.

## Summary

| Area | Rows | Verified (bounded) | Partial | Inferred | Missing or divergent |
| --- | ---: | ---: | ---: | ---: | ---: |
| Front weapons 0-8 plus fragments (9) | 10 | 3 | 7 | 0 | 0 |
| Rear items 0-4 | 5 | 0 | 5 | 0 | 0 |
| Specials | 4 | 2 | 2 | 0 | 0 |
| Upgrades (3 categories, 8 models, levels 0-5) | 3 | 0 | 3 | 0 | 0 |
| Pickups | 2 | 1 | 1 | 0 | 0 |
| Damage paths | 6 | 1 | 4 | 0 | 1 |

A "verified (bounded)" row is not a complete parity claim: see the per-row
blockers. No row is fully verified, so the zero-discrepancy objective in
GOAL.md section 18 is not met.

## 1. Front weapons (`FunFrontProjectileWorld`, IDs 0-8) and cluster fragments (ID 9)

Native: `include/mcr/simulation/fun_front_projectile_world.hpp`,
`include/mcr/simulation/fun_projectile.hpp`, owner attribution in
`include/mcr/simulation/fun_combat_attribution.hpp`.

| ID | Weapon | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | Standard MG | `FUN_00411390`, `FUN_00411b40`, `FUN_004117c0` (inventory: table row, 24-tick cadence) | 24-tick cadence; 6 damage per hit (hosted and CombatScenario tests); 10 rounds per level | `combat-scenario`, `fun-participant-combat`, `fun-session-lifecycle` | static (cadence) | verified (bounded: cadence only) | Flight, impact and multi-target behavior not checked against the Original. |
| 1 | Homing | Nearest forward target, ID hard-coded in the routine (static) | Homes on the nearest forward participant; scan covers IDs 1-7 only (inventory blocker 3) | `fun-mode-session`, `fun-projectile-owner` | static + one injected 3-target run Round 2: garage-bought Homing (`mcr13-homing-m4-a`, Van P0, parked P1) hits P1 once at tick 536 (60 to 20); native two-car replay matches P1 and the homing trajectory (slots within 4.7e-9). | partial | Target selection is inferred from static reading. No natural multi-vehicle capture. Scan range must be widened for 8+ participants. Moving-target homing observed once (round 4, `mcr13-homing-m4-mov-a`: hit at tick 537, native exact); other target layouts and more than one opponent not run. |
| 2 | Plasma | Reflection and no-ground-follow, ID hard-coded (static) | Reflects; does not follow ground | `fun-mode-session` (definition); terrain runs in `MCR-13-TERRAIN-SLOPE-MATRIX.md` | static + prepared experiment | partial | Slope and wall behavior is guessed (GOAL section 6 open). Terrain discrepancy D1 (edge-gate height operand) is still open. No vehicle-hit capture. |
| 3 | Missile | Acceleration 10, cap 7.5 (`FUN-MISSILE-ACCELERATION`) | Accelerating projectile; 40 damage; protection blocks it | `combat-scenario` (non-owner kill; protected non-owner shot), `fun-participant-combat` (hosted protected Missile) | direct observation (natural 2-player kill) + prepared | verified (bounded) | Slope behavior not checked. The protected-shot cases are native checks against the recorded damage rules. |
| 4 | Laser | Two shots, spread 0.06, world-41 edge removal (`FUN-LASER`) | Two-shot spread; removed at course edge | `fun-mode-session`, `combat-cues` (fire 398, hit 399) | direct observation (natural 2-player kill) + prepared | verified (bounded) | Laser impact on slopes not checked. |
| 5 | Swarmer | Six-shot fan (static; two sample ticks) | Six-shot fan (`fun-mode-session` checks the definition's projectile count) | `fun-mode-session` | prepared experiment (2 ticks); garage-bought Swarmer volley on a parked Van opponent (`mcr13-swarmer-m4-b`, observed; native two-car replay matches slots through tick 534) | partial | Original: two hits at tick 535 and four at tick 536; native registers all six at 535 (D-29). No fire cue (D-25). Slope and moving-target behavior not checked. |
| 6 | EMP-Missile | Damage 10 and EMP 360 (`fun_emp_effect_index`, static) | Damage 10; EMP effect applied to an unprotected car; protection absorbs the EMP effect (health still drops by 10) | `fun-participant-combat` (EMP unprotected and protected, hosted), `fun-projectile-owner` `fun-emp-missile-pair-local-asset` (new, round 2) | prepared experiment (self-hit); two-car prepared hit (`mcr13-standoff-emp-d`); garage-bought two-car hit on a parked Micro from a Van (`mcr13-emp-m4-a`, observed; native two-car replay `fun_pair_replay` matches P1 health, EMP mask and counters, velocity on 403 ticks, missile slots within 4.9e-9; regression `fun-emp-missile-pair-local-asset`) | verified (bounded, parked opponent) | Natural moving-target EMP contact not captured. Protected two-car EMP not captured. Native default upgrade levels are 2/2/0; the purchase profile has none (levels 0/0/0 used). EMP cue (D-25). |
| 7 | Quantumtorpedo | Acceleration 5, reflects, follows ground (static + one launch) | Ground-following reflecting shot | `fun-projectile-original-trace-local-asset` (D5 float drift resolved) | prepared experiment (one launch + one self-hit) | partial | Trajectory on slopes never checked against the Original. Plasma-vs-Quantumtorpedo slope behavior is open in GOAL section 6. |
| 8 | Disruptor | Persists; per-shot hit mask (`FUN-DISRUPTOR-PERSISTENCE`) | Persists after a hit; one projectile carries hit bits for aligned targets | `combat-scenario` (aligned targets: Disruptor hits both; one persisting projectile carries both hit bits) | prepared experiment; garage-bought two-car hit on a parked Micro opponent from a Pickup (`mcr13-disruptor-m3-a`, observed; native two-car replay matches P1 health, velocity, position, and the persisting shots within 4.9e-9) | verified (bounded, parked opponent) | No natural multi-vehicle hit. Penetration of a moving second vehicle not captured. |
| 9 | Cluster fragment | Eight shots, reflects (prepared owner hit, three reflections) | Eight fragments on clustermine expiry; reflect; attributed to the deployer | `fun-rear-contact` (natural expiry reports the deployer; hit-consumed cluster makes none), `fun-projectile-owner` | prepared experiment (expiry and a fragment hit on a parked car) | partial | Fragment ground offset closed (D3). Natural fragment spawn not captured. A fragment hit on a parked car is observed (round 4, `mcr13-cluster-m6-frag-b`: P1 60 to 40 at tick 739, native exact); hits on a moving car are not. Pool eviction at a full pool is open. No hosted-cluster test exists. |

## 2. Rear items (`FunRearMineWorld`, IDs 0-4)

Native: `include/mcr/simulation/fun_rear_mine_world.hpp` (deploy and contact
pass). Charges: `include/mcr/simulation/fun_refill.hpp`.

| ID | Item | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | Standard mine | Rear object pass `FUN_0040f900`, `FUN_0040fcd0`, `FUN_004101c0`, `FUN_0040f630` (static); initial count from `FUN-MODE-RULE-STATIC.md` | Deploy; 30 damage to a non-deployer; consumed on hit; deployer attribution | `fun-rear-contact`, `combat-scenario`, `fun-participant-combat` (hosted mine: damage, protection, kill credit) | prepared experiment (non-owner contact observed); native-only for the hosted deployer | partial | Non-owner contact observed once under a prepared P0 pose and a scripted P1 (`mcr13-mine-m4-rear-b`: hit at tick 600, 30 damage, deployer 0, consumed; the native two-car replay matches P1 exactly over 500-640 with the throttle span ending at 599; `MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md`). Full-pool eviction gap. Hosted deployers are fixed-pose. |
| 1 | Oil | Same object pass (static) | Hazard on contact | `fun-rear-contact`, `original-physics` | prepared experiment (non-owner contact observed) | partial | Non-owner contact observed under a prepared P0 pose (`mcr13-oil-m4-rear-a`: recovery 180 from tick 601, no damage, object persists). Hazard physics consumers are listed in `MCR-13-DAMAGE-HANDLING-EFFECTS.md` and were not re-checked here. Natural contact not captured. |
| 2 | Glue | Same object pass (static) | Hazard on contact: sets the glue flag `+0x7a6`, persists | `fun-rear-contact`, `original-physics` | purchased contact observed (round 4, `mcr13-glue-m4-rear-b`: flag at 601, P1 speed 1.907 to 0 at 602; native exact) | partial | Glue on a faster or moving-into car and glue on P0 are not captured. The original has no grip or steering effect from glue (static). |
| 3 | EMP-Mine | Same object pass; `FUN_0040e5a0` EMP ordering (static) | EMP on contact: 10 damage, then the EMP effect (mask 8 = forced steering, counter 360) or the shield; consumed | `fun-rear-contact`, `fun-rear-pair-local-asset` | prepared experiment (purchased non-owner contact observed; native matches) | partial | Purchased pilot `mcr13-emp-mine-m4-rear-a`: P1 60 to 50 at tick 600, mask 8 and counter 360 on slot 3, P1 velocity at 601 matches to 1e-8; native replay matches health, EMP mask, counters and velocity over 498-640. Shield-blocked EMP and the `FUN_0040e5a0` shield ordering are not observed. |
| 4 | Clustermine | Same object pass; fragments as in section 1, row 9 (static) | Spawns eight fragments on natural expiry; no fragments when consumed by a hit | `fun-rear-contact`, `fun-projectile-owner`, `fun-rear-pair-local-asset` | prepared experiment (purchased expiry and fragments observed; native matches) | partial | Purchased pilot `mcr13-cluster-m6-rear-a` (defense:5, model 6, P1 parked): live from 504, freed at 612 with eight front shots; the native rear-item set and the eight fragments match on every tick through 700 (position within 5e-9). No fragment hit on a car was observed. Pool eviction at a full pool is not checked. |

Charges: only the standard mine (ID 0) has evidence for its initial count.
Items 1-4 use one charge per garage level, which is extrapolated (see
`fun-garage-transfer` and the inventory).

## 3. Specials (4)

Native: `include/mcr/simulation/fun_extra.hpp` (Nitro, Jumpjets),
`include/mcr/simulation/combat_scenario.hpp` and `include/mcr/app/fun_loadout.hpp`
(Ram-Booster source flag, protection charge).

| Special | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Ram-Booster | Car-to-car routine `FUN_0040d9b0` reads the other car's `+0xb08` (static, confirmed at runtime); writer `FUN_004229f0` | Garage special copied to `fun_ram_booster_source`; the opt-in Fun drive-loop pass (`resolve_fun_vehicle_collisions`) and the opt-in `CombatScenario` pairwise step read it through the other car | `combat-vehicle-collision`, `vehicle-collision` (captured tick-598 regression), `fun-rear-pair-local-asset`, `fun-garage-transfer`, `fun-vehicle-collision-pass` (purchased loadout through `fun_apply_ram_booster` into the pass) | purchased runtime (two-car contact) + native integration | partial | Purchased `special:1` (`mcr13-ram-buy-m4-a`) sets `+0xb08 = 1` pre-call and P1 (victim) takes 31 at tick 598 against 7 in the control (`mcr13-ram-control-m4-a`); P0 takes 1 in both. Native routine and integration reproduce both runs (positions and yaw exact, velocity 3e-8). Default sessions still never run car-to-car collision; the opt-in Fun drive-loop pass (`fun_vehicle_collisions`, off in the viewer) carries the flag, and no live race with that pass enabled has been captured. |
| Active armor | Damage routine `FUN_0040ef00`, protection window (15, 1000) (static + prepared) | Blocks one hit and spends one protection charge (inventory: single charge) | `fun-damage-effects`, `fun-session-lifecycle` (protection then destruction), `combat-scenario` (protected cases), `fun-participant-combat` (hosted protected Missile and mine) | prepared experiment (block window); native-only (hosted) | partial | Purchased Active armor sets `+0xb09 = 1` and `+0xb8c = 1` (`mcr13-special-armor-m2-a`). Natural refill unobserved. `+0xa14` low-health latch not modelled (D4). |
| Nitro | `activate_fun_nitro`, `FUN_0040aef0`, `0x40b229..0x40b3b8` (static) | Action edge; acceleration and duration | `fun-mode-session`, `combat-cues` | direct observation (per inventory; level 1, model 0) | verified (bounded) | Level 1 model 0 only. Other models, levels and terrain interaction not checked. |
| Jumpjets | `activate_fun_jumpjet` (static) | Launch and airborne | `fun-mode-session`, `combat-cues` | direct observation (per inventory; level 1, model 0, flat ground) | verified (bounded) | Flat ground only. Launch on slopes, landing and airborne transitions not checked. |

## 4. Vehicle upgrades (engine, tires, armor; 8 models; levels 0-5)

Native: `include/mcr/simulation/original_physics.hpp`,
`src/simulation/original_physics.cpp`, `include/mcr/app/fun_loadout.hpp`
(`fun_vehicle_parameters`), garage in `include/mcr/app/frontend_garage.hpp`.

| Category | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Motor (engine) | `FUN_0040d440` arithmetic, instruction-level (static; `MCR-13-UPGRADE-FORMULAS.md`) | Recovered arithmetic for engine, tire and armor levels 0-5; the golden table checks each model, category and level | `original-upgrade-formula` (8 models x 3 categories x levels 0-5, other categories at 0; 14 runtime rows), `fun-upgrade-runtime-unit`, `fun-garage-transfer` | static (formula) + direct observation (twelve purchased-state runs, tick 504; two Time Trial snapshots) | partial | Runtime coverage (observed, native bit-identical): levels 1 through 5 in each category; models 0 to 7 at purchased levels (models 4 and 6 added 2026-12-07 at 2/4/1 and 4/1/3); model 4 also in Time Trial at engine 2 / tire 2 / armor 0. Time Trial has no garage, so it has no purchased levels. Driving consequences (acceleration from rest, time to speed, uphill and downhill, turning, collision recovery, nitro interaction) are not measured. |
| Tires / traction | Same routine (static) | Tire factor on the relevant acceleration parameter, per the same arithmetic | `original-upgrade-formula`, `original-physics` | static + the same twelve runs | partial | Tire fidelity beyond one stat factor (grip, steering, drift, braking, oil and glue contact, surface and inclined terrain) not measured. GOAL section 11 warns against reducing this to a single multiplier. |
| Armor | Same routine (static); `+0xa14` latch | Maximum health step per level (native setup per GOAL section 11) | `original-upgrade-formula`, `fun-damage-effects` | static + the same twelve runs | partial | Armor effect on damage absorption, destruction threshold and respawn health not measured beyond the stored value. `+0xa14` clear unmodelled. |

Open items from `MCR-13-UPGRADE-FORMULAS.md`: the theme-5 branch is not
modelled (unverified for any other course); the second caller's three-push
stack imbalance is observed and unresolved (it does not change the
arithmetic); the descriptor-field reading of the caller is inferred, though
the runtime run on model 0 confirms the role mapping for distinct levels.

## 5. Pickups

| Pickup | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Ammo Up | Natural pickup in one world-41 run (inventory) | Ammo refilled per slot; idempotent refill (`refill_fun_equipment`) | `fun-session-lifecycle` (refill, exhaustion), `fun-garage-transfer`, `fun-mode-session` (pickup) | direct observation (one natural run) | verified (bounded) | One natural run. Pickup placement and collection on other worlds not checked. |
| Armor Up | Prepared only (inventory) | Maximum health step per level (native setup) | None dedicated. `time-trial-hud` draws the Armor Up banner sprite only. | prepared experiment | partial | No regression test for the pickup effect. `+0xa14` clear unmodelled. Not observed naturally. |

## 6. Damage paths (GOAL section 18: direct, self, environmental, vehicle collision)

| Path | Original source of truth | Native implementation | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Direct projectile to vehicle, with protection and EMP | Damage `FUN_0040ef00`, EMP `FUN_0040e5a0` (static); owner-immunity predicate (D4 resolved as the replay's vehicle model, per `MCR-13-TERRAIN-SLOPE-MATRIX.md`) | `apply_fun_projectile_damage`, `record_fun_damage_penalty` (`include/mcr/simulation/fun_damage.hpp`), `FunFrontProjectileWorld::update`, `original_projectile_vehicle_contact` | `fun-participant-combat`, `combat-scenario`, `fun-damage-effects`, `fun-projectile-original-trace-local-asset` | direct observation (bounded) + prepared | verified (bounded) | Low-health latch D4 (cue only) not modelled. Natural multi-vehicle damage not captured. |
| Self damage (own mine, own shot) | Deployer-caused damage in the rear pass (static) | `FunRearMineWorld::contact_pass`, `FunCombatAttribution::self_source_eligible` | `fun-rear-contact`, `combat-scenario` | prepared experiment | partial | Self-damage cases are exercised natively. No Original capture of a self kill beyond the recorded runs. |
| Environmental (barrier, hazard, countdown) | Barrier `FUN_00408470`, `FUN_00409650`; hazard sound (D3) | `record_fun_damage_penalty`, `TimeTrialSession::update_countdown` | `fun-damage-effects`, `time-trial-session`, `time-trial-hud` | static (D1, D2 fixed); audio not changed (D3) | partial | D3 hazard sound (audio only) not reproduced. D4 low-health latch not modelled. |
| Vehicle collision (car to car) | Car-to-car routine `FUN_0040d9b0`, AABB `FUN_0040d850` (static) | `resolve_vehicle_collision` (`include/mcr/simulation/vehicle_collision.hpp`); opt-in pair pass `resolve_fun_vehicle_collisions` (`include/mcr/simulation/fun_vehicle_collision_pass.hpp`) in the Fun drive loop; opt-in pairwise step in `CombatScenario` | `combat-vehicle-collision`, `vehicle-collision`, `fun-rear-pair-local-asset`, `original-physics`, `fun-vehicle-collision-pass` | static + runtime (two pairs, four contacts) + native-only race | partial | Runtime: one natural pair (two contacts, `fun-duel-contact-b`) and the purchased Ram-Booster pair (two contacts, round 3) match the native routine. Not stepped in default sessions (the viewer does not enable the Fun pass; its owner extents and mass have no native source). Other speeds, angles, masses and the `c > 0` branch unobserved. The spark request (key 368, `0x40e43e`, gated on positive max impulse) is emitted as the `collision_barrier` cue in the Fun loop; the spark handle and intensity call `FUN_00443fc0` are not modelled and no spark was compared with the original. |
| Rear contact against a non-deployer | Rear object pass (static) | `FunRearMineWorld::contact_pass`, deployer attribution | `fun-rear-contact`, `combat-scenario` (every active participant), `fun-rear-pair-local-asset` | prepared experiment | partial | Non-deployer contacts observed under a prepared P0 pose: standard mine, oil (`mcr13-mine-m4-rear-b`, `mcr13-oil-m4-rear-a`) and EMP mine (`mcr13-emp-mine-m4-rear-a`). Cluster expiry with fragments observed (`mcr13-cluster-m6-rear-a`). Glue not captured. |
| Hosted-participant damage (native fixtures) | None (native design, not an Original feature) | `FunExtraFrontHost` in `include/mcr/simulation/fun_participant_combat.hpp` (own front world, trigger, equipment and rear sampler per car; optional scripted drive via `drive_script`); pass in `fun_vehicle_collision_pass.hpp`; drive loop `src/app/native_original_drive_loop.cpp` | `fun-participant-combat` (default unchanged; hosted MG, Missile, EMP and mine damage; kill credit; local shot to hosted car with respawn), `fun-vehicle-collision-pass` (three hosted shooters damage each other and the owner with attribution; scripted hosted physics equals the production step; two driven hosted cars collide and the run is deterministic) | native-only | missing (no Original counterpart) | No AI: scripted fire, rear and drive levels only. Hosted hits are wired to `on_extra_front_hits`. The pass and the hosted sequence are tested through the functions the loop calls; the loop's own call order is build-checked only (section 8). The rear pool is shared with the owner, as in the original's single object pass. |

## 7. Coverage by GOAL section 18 dimension

| GOAL dimension | Requirement | Status | Where |
| --- | --- | --- | --- |
| Front weapons | All 9 | partial | Section 1 |
| Rear equipment | All 5 | partial | Section 2 |
| Special equipment | All 4 | partial | Section 3 |
| Vehicle upgrades | Engine, tires, armor | partial | Section 4 |
| Vehicle models | All 8 | partial (formula covers all 8; runtime on all 8 models at purchased levels, models 4 and 6 added 2026-12-07; model 4 also in Time Trial) | Section 4 |
| Upgrade levels | 0-5 | partial (formula covers 0-5; runtime levels 1 through 5 in each category) | Section 4 |
| Projectile targets | None, one, multiple, protected, moving | none, one, protected: verified (bounded). multiple: native-only. moving: **missing** (no Original moving-target capture; hosted cars are fixed-pose) | Sections 1, 6 |
| Geometry | Flat, slopes, ramps, walls, layered terrain | flat: verified (bounded). slopes and ramps: partial (world 42 and 43 survey; D1 open). walls: partial. layered terrain: **missing** | `MCR-13-TERRAIN-SLOPE-MATRIX.md` |
| Projectile outcomes | Flight, impact, reflection, expiration, penetration | flight and impact: partial. reflection: partial (Plasma, Quantumtorpedo, fragments). expiration: partial. penetration: partial (Disruptor per-shot mask; no natural multi-vehicle hit) | Section 1 |
| Damage | Direct, self, environmental, vehicle collision | partial (section 6) | Section 6 |
| Equipment lifecycle | Install, activate, consume, refill, reset | partial: install and refill covered by `fun-garage-transfer` and `fun-session-lifecycle`; activate and consume verified for bounded cases; session isolation and refill in `fun-session-lifecycle` | Sections 2, 3, 5 |
| Gameplay integration | Normal solo session plus controlled multi-vehicle fixtures | solo: partial (owner-aware code; bounded runtime smokes). controlled fixtures: native-only (`fun-participant-combat`, `combat-scenario`), default-off | Section 8 |

## 8. Gameplay integration and default-off checks

- **Normal solo session.** The local human is participant 0 through the
  owner-aware code (`fun-session-lifecycle`, `combat-scenario`). Earlier
  native smoke runs covered the Fun lifecycle (see `docs/HANDOFF.md`). This
  session did not re-run them.
- **Hosted fixtures stay off by default.** `NativeOriginalDriveLoopOptions::extra_front_participants`
  is empty by default. The drive loop throws if hosted specs are given
  without a Fun session and Fun equipment. `fun-participant-combat`
  (`test_default_session_is_unchanged`) checks that the layout validator
  rejects a participant count that does not match the hosted count, and that
  an empty host adds no targets, rear objects, clusters or respawns.
- **Enabled fixture against the local car.** `fun-participant-combat`
  (`test_hosted_shot_damages_local_and_credits_shooter`,
  `test_hosted_protection_and_emp_on_local`, `test_hosted_rear_mine_damages_local`)
  checks hosted MG damage, lethal kill credit, protection blocking with no
  attribution, EMP on unprotected and protected cars, and the hosted standard
  mine. `test_local_shot_hits_hosted_and_credits_owner` checks the reverse
  direction and the 120-update respawn.
- **Equivalence with the production reference.** `test_host_matches_combat_scenario`
  checks that the hosted pipeline gives the same hit count, health loss and
  attribution as `CombatScenario` for the same MG fixture.
- **Non-owner kill in `CombatScenario`.** `combat-scenario` checks a
  participant-1 Missile that kills participant 0: the destruction is credited
  to participant 1, and the protected case attributes nothing.
- **Opt-in car-to-car pass in the Fun loop.** `fun_vehicle_collisions` is off by default, the race viewer does not set it, and the loop throws if it is enabled without a Fun session, equipment and valid collision inputs. `fun-vehicle-collision-pass` drives the same pass and hosted functions the loop calls, in the loop's order (respawn, hosted physics, pair pass, rear, front, destruction); the loop itself needs an SDL window and is covered by the build and code review only.
- **The drive loop itself** is not executed by any test. It needs an SDL
  window, which this session's constraints exclude. Its wiring is covered by
  the build and code review only.

## 9. Why the selected cases are sufficient (GOAL section 11)

GOAL section 11 says an acceptance matrix must explain why its selected
cases are sufficient. The selection here is:

- **Discrete upgrade formulas: exhaustive.** Every model (8), every category
  (motor, tire, armor) and every level (0-5) is checked against the golden
  table in `original-upgrade-formula`. This follows section 11's rule to
  verify discrete formulas exhaustively.
- **Runtime: boundary and mixed samples.** Level 5 in each category, the mixed
  2/3/5 and 5/2/3 loadouts, and the level-1 baseline. Two models (0 and 2) are
  observed. This follows section 11's rule to verify boundaries and pairwise
  interactions, but it does **not** cover all models or all levels in dynamics.
- **Projectiles: one case per weapon, plus the cases that change control
  flow** (protection, EMP, fragments, natural kill, aligned targets). This
  covers each code branch once. It does not cover slopes, moving targets or
  multi-vehicle combinations, so those rows stay partial.

What the selection does **not** justify: that the driving physics matches for
every model and level. The six runtime runs stop at tick 504, and section
11's dynamic measurements are not recorded. Those rows stay partial, and the
parity claim for upgrades is limited to the arithmetic.

## 10. Unmet GOAL section 22 items (honest list)

Each item below stays open. None is marked done in this matrix.

**Front weapons**
- Firing behavior matches the original for all nine weapons: not verified for Homing, Plasma, Swarmer, EMP-Missile, Quantumtorpedo, Disruptor (partial or inferred).
- Slope and course-boundary interactions match: not verified for Plasma or Quantumtorpedo; terrain D1 open.
- Target interactions and persistent multi-participant projectiles: native-only for Disruptor penetration.
- Relevant original effects and feedback present: Swarmer and EMP-missile fire keys missing (D-25); terrain impact keys not emitted.

**Rear equipment**
- Moving-target interactions: no Original capture; hosted targets are fixed-pose.
- Clustermine fragmentation: natural expiry and the eight fragments observed and matched (round 3); full-pool expiry and cleanup: partial (eviction gap).

**Special equipment**
- Ram-Booster collision behavior: the effect on the victim is observed for a purchased pair (round 3). The opt-in Fun drive-loop pass steps car-to-car collision for hosted and fixture cars, but no live race with it enabled has been captured, and the owner's collision extents and mass are not recovered.
- Active armor: natural refill unobserved; `+0xa14` latch unmodelled.
- Nitro and Jumpjets on models other than 0, or on slopes and in the air: not verified.
- Interactions with damage, terrain and other equipment: partial.

**Vehicle upgrades**
- All eight models and all levels correctly interpreted in dynamics: only the arithmetic is exhaustively checked.
- Motor, tire and armor effects on driving: not measured (GOAL section 11 measurement list).
- Actual driving physics reflects purchased upgrades: only tick 504 in ten purchased runs and two Time Trial snapshots (stored-loadout, not compared beyond the stat fields).

**Integration**
- Ammunition and pickup behavior: Armor Up has no regression test and is prepared only.
- Existing Fun Modes and Time Trial remain functional: the dev and core ctest runs pass (section 11). Earlier native smokes are not re-run here.

**Evidence**
- Every major weapon or item has original evidence: not true for Homing, Plasma, Swarmer, EMP-Missile, Quantumtorpedo, Disruptor, all rear items except the standard mine, oil, EMP mine and cluster (non-owner contact or expiry observed under a prepared pose; glue not captured), Ram-Booster, Active armor and Armor Up.
- Each weapon has complete lifecycle coverage: not true (install, activate, consume and refill are covered in tests; flight and impact on terrain are not).
- Every material discrepancy is resolved or identified as a blocker: open items are listed in the rows above (D1 terrain, D3 audio, D4 low-health latch, Ram-Booster effect, theme-5 branch, caller stack imbalance, Plasma and Quantumtorpedo slopes, full-pool eviction, Swarmer and EMP-missile cues).

**Not complete:** GOAL section 22 is not satisfied. Per its own wording, a
native-only test does not establish Original parity, and this matrix does not
treat hosted fixtures as parity.

## 11. Verification run for this matrix

- `cmake --build --preset dev` and `cmake --build --preset core`: pass (the
  `dev` build includes the SDL drive loop, so its compile covers the loop edits).
- `ctest --preset dev` (headless; `DISPLAY` and `WAYLAND_DISPLAY` unset; the four
  display-backed tests `native-renderer-smoke`, `native-renderer-ghosting`,
  `native-track-renderer-texture-smoke` and `mcr06-canonical-appearance-validation`
  excluded): 99 tests, 100% passed, one skipped (`native-race-projection-local-capture`,
  asset-gated). Includes `fun-vehicle-collision-pass` (new), `fun-session-lifecycle`,
  `fun-mode-session`, `fun-participant-combat`, `combat-scenario`, `vehicle-collision`,
  `combat-vehicle-collision`, `fun-garage-transfer`, `inventory-audit-check`.
- `ctest --preset core` (same environment and exclusions): 96 tests, 100% passed;
  `msd-local-asset` is disabled in this preset and `native-race-projection-local-capture`
  is skipped.
- `python3 analysis/scripts/mcr_preservation_audit.py` regenerated, and `--check` passes.
  `python3 analysis/scripts/check_docs.py` passes.
- **Not run:** the 33-session frontend smoke matrix, any Wine or Xvfb session, and any live
  race with the Fun car-to-car pass enabled. The SDL drive loop has no headless execution.
  `texture-bank` reads the local 475 MB `datfile.dat` byte by byte when the asset is present;
  it took 43 s in `dev` and 105 s in `core` here.

## Sources

- [MCR-13 combat and equipment inventory](MCR-13-EQUIPMENT-INVENTORY.md)
- [MCR-13 damage handling and effects](MCR-13-DAMAGE-HANDLING-EFFECTS.md)
- [MCR-13 rear contact and vehicle collision](MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md)
- [MCR-13 car collision and Ram-Booster](MCR-13-CAR-COLLISION-RAM-BOOSTER.md)
- [MCR-13 upgrade formulas](MCR-13-UPGRADE-FORMULAS.md)
- [MCR-13 terrain and slope matrix](MCR-13-TERRAIN-SLOPE-MATRIX.md)
- [MCR-13 combat presentation](MCR-13-COMBAT-PRESENTATION.md)
- [Project handoff](../../docs/HANDOFF.md)
- [Deviations](../../docs/DEVIATIONS.md)


## Addendum: late captures (reconcile with rows above)

- Prepared-pose captures on worlds 42 and 43 match native for MG, Laser, Disruptor, Plasma, Quantumtorpedo, Missile, Swarmer, EMP-Missile, Homing (no-target and one fixed target) and clustermine fragments (max difference about 5e-7); see `MCR-13-TERRAIN-SLOPE-MATRIX.md`. Rows above that still say slope behaviour is unobserved predate them.
- One natural two-car contact pair (second-driver fixture `fun_duel_run.py`) matches native `resolve_vehicle_collision` after the restitution fix (`e = 0.95 + 0.5c` for `c < 0`); the `c > 0` branch, other speeds and angles, and spark are unobserved. A prepared `+0xb08` flag run validates the tripled-impulse branch only; a purchased Ram-Booster sets the flag in a Fun race (`mcr13-special-ram-m2-a`).
- Round 4 (2026-12-07): glue contact on a scripted P1 (row 2), a cluster fragment hit on a parked P1 (row 9) and a moving-target Homing hit (row 1) were captured and match the native replay (`fun-rear-pair-local-asset` covers them). No native change was needed. A car-to-car overlap in the cluster pilot `mcr13-cluster-m6-frag-a` exposed an open difference in the opt-in car-to-car step (deviation D-31).
- Round 3 (2026-12-07): EMP mine and the cluster expiry on a parked or scripted opponent, and a purchased Ram-Booster car-to-car pair, were captured and match the native replay; glue, Disruptor through two cars, Swarmer and moving-target Homing contacts on a real opponent were not captured. EMP-Missile has one prepared-initial-condition hit on a parked opponent (see the last bullet).

- Capacity/ammo formulas are static-verified (`MCR-13-EQUIPMENT-CAPACITY.md`): front `level x capacity` (10 for MG, 1 otherwise), rear `level x 1`, extras raw level, one Active-armor charge; the earlier 'extrapolated' wording is obsolete. Armor Up latch `+0xa14` consumer is presentation-only (modelled in `fun_low_health_latch.hpp`, not wired into the drive loop). Rear-pool eviction is recovered in `fun_rear_pool.hpp` but not integrated into `FunRearMineWorld`.
- Late fixture finding: in the earlier two-car captures P1 was not stationary (shared shim keyboard state); see the correction in `MCR-13-CAR-COLLISION-RAM-BOOSTER.md`. Glue, Disruptor, Swarmer and moving Homing opponent contacts remain uncaptured (EMP-mine was captured in round 3); mine and oil non-owner contacts are observed under a prepared pose. EMP-Missile: pilots A-C gave no hit (A did not reach the race; B and C put P0 off the drivable surface); see the last bullet. Geometry blocker documented in `docs/QA-HARNESS.md`.
- **EMP-Missile hit on a parked opponent (observed, prepared initial condition; `mcr13-standoff-emp-d`).** `fun_standoff_run.py --weapon 6` places P0 on its grid cell facing P1 (0.63 units away) and holds the front key at ticks 500..506; P1 is parked. P1 health falls 60 to 50 at tick 531, with damage source 0. The EMP flag (`fun_duel_emp.bin` +0xa1c) reads 1 and the EMP counter (+0xa20) starts at 360 at tick 531 and falls by one per tick (51 at tick 840). The projectile reached P1 after moving 0.6 units west. **Not compared with native:** the harness has no two-car EMP replay. The close range makes this a contact test, not a standoff. Damage 10 and EMP 360 are the static values of `fun_emp_effect_index`; this run observes them. The counter reaches 0 at tick 891 and the flag clears at tick 892, observed in the same run.

### Round 2 garage-bought pilots and two-car native replay (2026-12-07)

Setup: `fun_purchase_contact_run.py --buy weapon:N --model M` with the prepared standoff
pose of `mcr13-standoff-emp-d` (P0 at 5.482646, -2.439214 facing -X; P1 parked at its grid
pose, 4.852646, -2.439214) and the front-1 key held 500..506. The shim samples the key on the
6-tick poll, so the shot is created at tick 504 in every run. Each run starts from the clean
prefix profile (`4cf7647c...`, checked before and restored by hash after).

- **Observed, EMP-Missile (`mcr13-emp-m4-a`, Van P0).** P1 (Micro) 60 to 50 at tick 529, damage
  10, source 0. EMP flag set at 529 with counter 360, cleared after tick 889. P0 ammunition 1 to 0
  at 504. The garage purchase is the only weapon source (no round is prepared).
- **Observed, Disruptor (`mcr13-disruptor-m3-a`, Pickup P0).** Two projectiles hit P1 together at
  tick 529 (60 to 20); no further change to tick 909.
- **Observed, Swarmer (`mcr13-swarmer-m4-b`, Van P0, D-27 probe on).** P1 60 to 20 at tick 535
  (two hits), 20 to -60 at tick 536 (four hits). Recorded as D-29.
- **Failed route, not a game result.** `mcr13-swarmer-m4-a`: the runner timed out at 636 s with
  all 20 clicks delivered to stable windows and no race entry (no captures). The shim session of
  `mcr13-swarmer-m4-b` finished cleanly, and Wine then exited 1 (manifest `runner_failed`).
- **Native comparison.** `analysis/qa_harness/fun_pair_replay.cpp` runs `CombatScenario` with two
  real DAT models: P0 starts at the pose at tick 0 (exact double bits from the pilot's pose
  trace), fire at the poll tick 504, P1 parked at its tick-0 pose. P1's yaw is inferred from its
  forward vector (+Y). The upgrade levels are 0/0/0: the purchase profile has no upgrades, and the
  `CombatScenario` default of 2/2/0 changes the post-hit velocity by up to 0.029. `fun_pair_compare.py`
  runs the replay and compares the trace. Results:
  - EMP-Missile: P1 health, EMP mask, six counters and velocity identical on 403 ticks (vx within
    1.3e-16; x identical); P0 ammunition identical; missile slot 0 within 4.9e-9.
  - Disruptor: P1 health, velocity and position identical; persisting shots within 4.9e-9.
  - Swarmer: ammunition identical; six slots within 2.4e-7 through tick 534; from 535 the native
    registers the original's two hits after the D-29 predicate fix (`mcr13-swarmer-m4-c`,
    403 ticks, `fun_pair_compare.py --weapon 5`). The D-27 claim is unchanged and still open.
- **Observed, Homing moving P1 (`mcr13-homing-p1mov-a`, Van P0, P1 Micro throttle 500..560).**
  P1 drives +Y from y -2.439 to 0.111 in the original, so scripted P1 movement is verified (the
  earlier `mcr13-p1key-up-b` run left no manifest or pose trace). The homing slot steers from
  heading 0.001 to 0.324 and follows P1, but it passes about 0.14 units to the side, so neither
  run registers a hit. Native replay with `FUN_PAIR_P1_KEYS`: P1 health, emp mask and vy identical
  on 403 ticks; the projectile agrees within 3.0e-8; P1 x and vx differ by at most 4.1e-6 from
  tick 537 (residual, not explained). The hit path against a moving P1 is not observed in that run; round 4 (`mcr13-homing-m4-mov-a`) observes it (tick 537).
- **Not established, standard mine (`mcr13-mine-lane-a`, P0 defense:1 at lane centre).** P1 drives
  into P0 at tick 596 (car-car damage only). The run has no rear-deploy or mine-contact event in
  its summary, so mine placement and contact are unverified. The mine path already has four
  pilot directories (`mcr13-mine-buy-a/b/c`, `-c-smokefail`) before this run, which exceeds the
  three-pilot limit; no further mine pilots were run.
- **Observed, Homing (`mcr13-homing-m4-a`, Van P0, parked P1).** One hit on P1 at tick 536
  (60 to 20, one 40-damage hit). Native two-car replay: P1 health, velocity and position identical;
  P0 ammunition identical; the homing slot matches within 4.7e-9 (steering toward P1).
- **P1 model identity.** Model 0 (Micro) is inferred from health 60 (armor 3 times 20). Model 1
  (Kleinwagen, the same armor) moves the EMP hit to tick 528, so model 0 is the one that matches.
- **Native contact ellipse.** The Van's launch snapshot (`fun_launch_car.bin`) is not P1's ellipse;
  P1 (model 0) has radius 0.0452568, aspect 0.5072848 and wheel 0.0166375 in `CombatScenario`.
- **D-27 (first-pass stored ground).** The Swarmer probe (`FUN_D27_PROBE`, `fun_d27_edge.bin`) reads
  `+0x314 = 0` and `+0x318 = 0` for all six fresh slots at their first edge pass (tick 504), and
  `+0x314` stays 0 through tick 536. The 20 prepared runs and the purchase runs all have car
  ground 0, so the seed (`car.ground_z`) and the stored value coincide everywhere observed. Still
  open; it needs a nonzero car ground or a reused slot.

Regression: `tests/fun_emp_missile_pair_asset_test.cpp` (ctest `fun-emp-missile-pair-local-asset`)
checks the EMP-Missile rows above (health, EMP flag and counter, ammunition, slot x, velocity).
Native-only; skips with status 77 when the DAT is absent.

### Round 5 terrain pilots (MCR-13, 2026-12-07)

| Run | Weapon | Category (coverage section 4) | Native vs Original, 602 ticks | Status |
| --- | --- | --- | --- | --- |
| `mcr13-t-w43-plasma-desc` | 2 Plasma | Descending slope | match (max XY 4.9e-8, z 4.6e-10) | observed; D-27 stored value 0 with car ground 0.75 at tick 504, no output difference |
| `mcr13-t-w43-quantum-bank` | 7 Quantumtorpedo | Flat ground (not a bank) | x, y, ground match; z one tick early in native (max 0.0043) | D-32 Open: owner-immunity start 6 (original) vs 5 (native) at tick 504 |
| `mcr13-t-w43-missile-bound` | 3 Missile | Near boundary (south edge) | match; edge removal at 543 both sides | observed |

Not covered in this round: bridge and overpass (world 40 outside route_clicks), crest, lateral
bank, downward and upward firing, Laser runtime. The D-32 cause is not identified; no native
change was made. Coverage detail: MCR-13-TERRAIN-COVERAGE.md section 4.
