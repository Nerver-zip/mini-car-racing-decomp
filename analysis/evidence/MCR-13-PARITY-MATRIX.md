---
title: "MCR-13 parity matrix (GOAL section 18 dimensions, status per row)"
summary: "Decision-ready coverage matrix for the combat and equipment milestone: every front weapon, cluster fragment, rear item, special, upgrade category, pickup, input path and damage path, each with its original source of truth, native file, regression tests, evidence class, status and remaining blockers. Rows fold in all round 1 to round 6 captures (2026-12-07 and 2026-12-08). Lists the GOAL section 22 items that remain unmet."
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

Pinned `AsphaltDuell.exe` SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Last refreshed 2026-12-08 from the repository evidence (notes, captures under
`analysis/raw/qa-harness/`, and test names checked against `CMakeLists.txt`).

This matrix does not claim parity. It records, for each GOAL.md section 18
row, what is backed by evidence and what is not. The per-mechanic notes it draws
on are listed in the Sources section.

## Method and limits

- **Evidence base.** Original runs were recorded under headless Wine in earlier
  sessions: prepared-pose runs (worlds 42 and 43 ramps, one descending slope),
  garage-bought two-car pilots, natural two-car kills (Missile, Laser), twelve purchased
  upgrade runs, the rear-item contacts and the right-steer window. Each comparison is
  reproduced by a native replay of the same inputs. The 2026-12-08 pass ran no Wine
  session: it decoded the steering input statically and compared the right-steer window of
  `mcr13-mine-buy-b` with a native replay.
- **Not in this checkout.** The `mcr12-*` natural Ammo Up and purchased Jumpjet runs, and
  `mcr13-mine-m4-rear-b` and `mcr13-oil-m4-rear-a` without a `pair_compare.json`, are cited from
  their notes only. Their raw output is not under `analysis/raw/`.
- **Test names** were checked against the `add_test` entries in `CMakeLists.txt`
  and the test sources. Check labels quoted below come from those sources.
- **Hosted fixtures** (`FunExtraFrontHost`) are native-only. They drive the
  production damage code with scripted fire, rear and drive levels. They give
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

- **verified**: matches the Original for the cases checked, with an original comparison
  and a stated tolerance. A `(bounded)` suffix means only the captured, prepared or cadence
  cases were checked.
- **partial**: some behavior matches; a stated part is unverified or open.
- **inferred**: behavior is taken from static reading or a single case.
- **missing**: no evidence for the behavior, or no implementation for it.
- **divergent**: a known native difference from the Original that is measured and open.

## Summary

| Area | Rows | Verified (bounded) | Partial | Divergent | Missing |
| --- | ---: | ---: | ---: | ---: | ---: |
| Front weapons 0-8 plus fragments (9) | 10 | 5 | 4 | 1 | 0 |
| Rear items 0-4 | 5 | 0 | 5 | 0 | 0 |
| Specials | 4 | 2 | 2 | 0 | 0 |
| Input (steering, throttle, reverse) | 1 | 0 | 1 | 0 | 0 |
| Upgrades (3 categories, 8 models, levels 0-5) | 3 | 0 | 3 | 0 | 0 |
| Pickups | 2 | 0 | 2 | 0 | 0 |
| Damage paths | 6 | 1 | 4 | 0 | 1 |

A "verified (bounded)" row is not a complete parity claim. No row is fully verified,
so the zero-discrepancy objective in GOAL.md section 18 is not met.

## 1. Front weapons (`FunFrontProjectileWorld`, IDs 0-8) and cluster fragments (ID 9)

Native: `include/mcr/simulation/fun_front_projectile_world.hpp`,
`include/mcr/simulation/fun_projectile.hpp`, owner attribution in
`include/mcr/simulation/fun_combat_attribution.hpp`.

| ID | Weapon | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | Standard MG | `FUN_00411390`, `FUN_00411b40`, `FUN_004117c0` (24-tick cadence, table row) | 24-tick cadence; 6 damage per hit; 10 rounds per level; ground-follow and terrain flight | `combat-scenario`, `fun-participant-combat`, `fun-session-lifecycle`; world-42 comparison `analysis/qa_harness/fun_proj_compare.py` (run `mcr13-w42-mg`, not a ctest); two-car sustained fire `mcr13-t-mg-sustained-b` via `fun_pair_compare.py` | direct observation (sustained purchased fire, ten rounds at 24-tick spacing, parked P1 killed at 726, native exact on 1302 rows; prepared world-42 ramp shot, 602 ticks) + static (cadence) | verified (bounded: world 42 one prepared shot; world 41 sustained two-car fire; cadence and ammo exact) | World 43 not run. Multi-target behavior and moving-target hits not checked against the Original. |
| 1 | Homing | `FUN_00411b40` target scan (static) | Steers to the nearest active participant ahead. The scan is indices 0-7 in ascending order, owner excluded (`fun_front_projectile_world.hpp`) | `fun-mode-session`, `fun-projectile-owner`; two-car replays by `analysis/qa_harness/fun_pair_compare.py` (not a ctest) | prepared experiment (world 42, no target and one fixture ahead: match) + direct observation (garage-bought hit on parked P1, native two-car replay exact; moving P1 hit at tick 537, `mcr13-homing-m4-mov-a`) | partial | One opponent in each run. Two or more opponents not run. Homing against fixtures is guidance-only in the world-42 probe. |
| 2 | Plasma | `FUN_0040a680`-family edge and ground routines; reflection, no ground follow (row `+04` reflect, `+05` follow = 0) | Reflects off edges; does not follow ground (observed Z held); removed by the ground routine when it sinks below the stored ground | `fun-mode-session` (definition), `fun-projectile-original-trace-local-asset`, terrain runs in `MCR-13-TERRAIN-SLOPE-MATRIX.md` | prepared experiment: world 42 ramp (max XY 4.9e-9, removed 525), world 43 ramp and wall (max X 2.4e-7, removed 537, no wall contact), descending slope (`mcr13-t-w43-plasma-desc`, max XY 4.9e-8, Z 4.6e-10) | partial | No vehicle-hit capture. Terrain edge-height operand D1 is static only (not probed). Bank, crest, lateral bank and bridges not run. |
| 3 | Missile | Acceleration 10, cap 7.5 (`FUN-MISSILE-ACCELERATION`); edge routine | Accelerating projectile; 40 damage; protection blocks it; removed at the course edge | `combat-scenario` (non-owner kill; protected non-owner shot), `fun-participant-combat` (hosted protected Missile), `fun-projectile-original-trace-local-asset` | direct observation (natural 2-player kill) + prepared (world 42 ramp, max Z 8.9e-8; world 43 near boundary, `mcr13-t-w43-missile-bound`, edge removal 543 on both sides) | verified (bounded) | Protected-shot cases are native checks against the recorded damage rules. Moving-target Missile not run. |
| 4 | Laser | Two shots, spread 0.06, world-41 edge removal (`FUN-LASER`) | Two-shot spread; removed at course edge | `fun-mode-session`, `combat-cues` (fire 398, hit 399) | direct observation (natural 2-player kill, `20261207T010353Z-2318028`) + prepared (world 42 ramp, max XY 4.9e-9) | verified (bounded) | Laser runtime on world 43, bank and boundary not run (round 5 scope). |
| 5 | Swarmer | Six-shot fan (static); hit timing predicate `FUN_0040a680` (D-29) | Six-shot fan. Hit timing against a parked car matches the Original after the D-29 fix | `fun-mode-session` (definition), `fun-projectile-owner`; two-car replay `analysis/qa_harness/fun_pair_compare.py --weapon 5` (not a ctest) | direct observation (garage-bought volley on parked Van opponent, two hits at 535 and four at 536; native replay slots within 2.4e-7 through 534 and the 403-tick replay with `mcr13-swarmer-m4-c`) + prepared (world 42 ramp, max X 4.8e-7, Z 3.0e-7; 331 face rows) | partial | Fire cue missing (D-25). Edge-gate first-pass ground (D-27) not reproduced; the probe shows stored 0 at first pass, the same as the car ground. Moving-target and world 43 Swarmer not run. |
| 6 | EMP-Missile | Damage 10 and EMP 360 (`fun_emp_effect_index`, static); EMP apply `FUN_0040e5a0` | Damage 10; EMP effect applied to an unprotected car; protection absorbs the EMP effect (health still drops by 10) | `fun-participant-combat` (EMP unprotected and protected, hosted), `fun-projectile-owner`, `fun-emp-missile-pair-local-asset` | direct observation (garage-bought two-car hit on a parked Micro, `mcr13-emp-m4-a`; native two-car replay exact on 403 ticks: health, EMP mask and counters, velocity, slots within 4.9e-9) + prepared (`mcr13-standoff-emp-d`; world 42 ramp, max Z 8.9e-8) | verified (bounded, parked opponent) | Moving-target EMP contact not captured. Protected two-car EMP not captured. Fire cue missing (D-25). Native default upgrade levels are 2/2/0; the purchase profile has none (levels 0/0/0 used). |
| 7 | Quantumtorpedo | Acceleration 5, reflects, follows ground (static + runs) | Ground-following reflecting shot | `fun-projectile-original-trace-local-asset` (D5 float drift resolved), `fun-projectile-owner` | prepared experiment: world 42 ramp (max XY 5.0e-9, Z 1.3e-7), world 43 ramp (max X 4.8e-7, Z 6.0e-8, reflects off the wall at tick 569), flat bank run `mcr13-t-w43-quantum-bank` (x, y, ground match; z one tick early) | divergent (D-32 open) | D-32: owner-immunity start is 6 in the Original and 5 in native at tick 504 on the bank run; native z drop is one tick early (max 0.0043). Cause not identified. Lateral bank, crest and bridge not run. |
| 8 | Disruptor | Persists; per-shot hit mask (`FUN-DISRUPTOR-PERSISTENCE`) | Persists after a hit; one projectile carries hit bits for aligned targets | `combat-scenario` (aligned targets), `fun-projectile-owner` | direct observation (garage-bought hit on a parked Micro from a Pickup, `mcr13-disruptor-m3-a`: two projectiles hit together at 529, 60 to 20; native two-car replay exact) + direct observation (penetration of two aligned parked cars, `mcr13-three-disruptor-diag-b`: P1 60 to 20 at 528, P2 60 to 20 at 548, P0 untouched; native three-car replay exact on 402 ticks per car) + prepared (world 42 ramp, max XY 5.0e-9) | verified (bounded, parked opponents) | Penetration through a moving second vehicle not captured. Disruptor on world 43 not run. The three-car run is one launch; a second launch with the same clicks timed out in the menus (`mcr13-three-disruptor-a`). |
| 9 | Cluster fragment | Eight shots, reflects (prepared owner hit, three reflections); spawn at mine expiry | Eight fragments on clustermine expiry; reflect; attributed to the deployer | `fun-rear-contact` (natural expiry reports the deployer; hit-consumed cluster makes none), `fun-projectile-owner`, `fun-rear-pair-local-asset` | direct observation (purchased expiry at tick 612 with eight fragments; `mcr13-w42-clustermine` and `mcr13-cluster-m6-rear-a`, native identical through 700) + direct observation (fragment hit on a parked P1, `mcr13-cluster-m6-frag-b`: P1 60 to 40 at tick 739, native exact) | partial | Fragment hit on a moving car not captured. Full-pool expiry is integrated (`FunRearMineWorld`, `fun_rear_pool.hpp`) but no Original full-pool capture exists. |

## 2. Rear items (`FunRearMineWorld`, IDs 0-4)

Native: `include/mcr/simulation/fun_rear_mine_world.hpp` (deploy and contact
pass, shared object pool with `FUN_0040f630` slot allocation and eviction, see `fun_rear_pool.hpp`).
Charges: `include/mcr/simulation/fun_refill.hpp`.

| ID | Item | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | Standard mine | Rear object pass `FUN_0040f900`, `FUN_0040fcd0`, `FUN_004101c0`, `FUN_0040f630` (static); initial count (`MCR-13-EQUIPMENT-CAPACITY.md` section 1.3) | Deploy; 30 damage to a non-deployer; consumed on hit; deployer attribution | `fun-rear-contact`, `combat-scenario`, `fun-participant-combat` (hosted mine: damage, protection, kill credit), `fun-rear-pool` | direct observation (purchased non-owner contact, `mcr13-mine-m4-rear-b`: P1 hit at tick 600 for 30, deployer 0, consumed; native two-car replay matches P1 exactly over 500-640) | partial | One non-owner contact. Hosted deployers are fixed-pose. The garage-bought mine attempts on a Micro (`mcr13-mine-buy-a/b/c`) produced no deploy because the Micro cannot mount the mine. |
| 1 | Oil | Same object pass (static) | Hazard on contact: recovery 180 from the contact tick, no damage, object persists | `fun-rear-contact`, `original-physics` | direct observation (`mcr13-oil-m4-rear-a`: recovery 180 from tick 601, no damage, persists; native replay P1 exact) | partial | Hazard physics consumers are listed in `MCR-13-DAMAGE-HANDLING-EFFECTS.md`; not re-checked against every consumer. Natural (un-prepared) contact not captured. |
| 2 | Glue | Same object pass (static) | Hazard on contact: sets the glue flag `+0x7a6`, persists | `fun-rear-contact`, `fun-rear-pair-local-asset`, `original-physics` | direct observation (purchased contact on a scripted P1, `mcr13-glue-m4-rear-b`: flag at 601, P1 speed 1.907 to 0 at 602; native exact) | partial | Glue on a faster or moving-into car, and glue on P0, not captured. The original has no grip or steering effect from glue (static). |
| 3 | EMP-Mine | Same object pass; `FUN_0040e5a0` EMP ordering (static) | EMP on contact: 10 damage, then the EMP effect (mask 8 = forced steering, counter 360) or the shield; consumed | `fun-rear-contact`, `fun-rear-pair-local-asset` | direct observation (purchased non-owner contact, `mcr13-emp-mine-m4-rear-a`: P1 60 to 50 at tick 600, mask 8, counter 360; native replay exact over 498-640) | partial | Shield-blocked EMP and the `FUN_0040e5a0` shield ordering not observed. |
| 4 | Clustermine | Same object pass; fragments as in section 1, row 9 (static) | Spawns eight fragments on natural expiry; no fragments when consumed by a hit | `fun-rear-contact`, `fun-projectile-owner`, `fun-rear-pair-local-asset`, `fun-rear-pool` | direct observation (purchased pilot `mcr13-cluster-m6-rear-a`: live from 504, freed at 612, eight fragments; native rear-item set and fragments match through 700) | partial | No fragment hit on a moving car. Full-pool eviction is integrated but not captured on an Original full pool. |

Charges: the initial count and the refill are static-verified for every rear item
(one charge per garage level; `MCR-13-EQUIPMENT-CAPACITY.md` section 1.3). The purchase of
one mine, oil, glue, EMP mine and cluster charge is observed in the purchased runs above.

## 3. Specials (4)

Native: `include/mcr/simulation/fun_extra.hpp` (Nitro, Jumpjets),
`include/mcr/simulation/combat_scenario.hpp` and `include/mcr/app/fun_loadout.hpp`
(Ram-Booster source flag, protection charge).

| Special | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Ram-Booster | Car-to-car routine `FUN_0040d9b0` reads the other car's `+0xb08` (static, confirmed at runtime); garage writer `FUN_004229f0` (test `0` sets `+0xb08 = 1`, `MCR-13-EQUIPMENT-CAPACITY.md` section 4) | Garage special copied to `fun_ram_booster_source`; the opt-in Fun drive-loop pass (`resolve_fun_vehicle_collisions`) and the opt-in `CombatScenario` pairwise step read it through the other car | `combat-vehicle-collision`, `vehicle-collision` (captured tick-598 regression), `fun-rear-pair-local-asset`, `fun-garage-transfer`, `fun-vehicle-collision-pass` | direct observation (purchased two-car contact, `mcr13-ram-buy-m4-a`: P1 takes 31 at tick 598 against 7 in the control `mcr13-ram-control-m4-a`; P0 takes 1 in both) + native integration (positions and yaw exact, velocity 3e-8) | partial | Default sessions never run car-to-car collision. No live race with the Fun car-to-car pass enabled has been captured. Spark (`FUN_00443fc0`) not compared. The `c > 0` restitution branch and other masses, speeds and angles unobserved. |
| Active armor | Damage routine `FUN_0040ef00`, protection window (15, 1000) (static + prepared); garage writer `+0xb09` (`MCR-13-EQUIPMENT-CAPACITY.md`) | Blocks one hit and spends one protection charge | `fun-damage-effects`, `fun-session-lifecycle` (protection then destruction), `combat-scenario` (protected cases), `fun-participant-combat` (hosted protected Missile and mine) | direct observation (purchased flags, `mcr13-special-armor-m2-a`: `+0xb09 = 1`, `+0xb8c = 1`); absorbed and landing hits on a prepared P1 armor state (`mcr13-t-armor-missile-a`, native exact on 402 ticks); round 10: a garage purchase of Active armor by participant 1 (`mcr13-p1-armor-m2-a`, model 2): flags set at 480, Missile absorbed at 530, second Missile 80 to 40 at 650, native exact on 402 ticks | partial | Participant 1 buys only on a model with a Special slot (the Micro has none; round 9's three failed P1 purchases, `mcr13-armor-p1-*`, were Micro). The absorb is attributed to the spent charge by the second hit in the same run; the unarmored model-2 control did not launch (two attempts). Natural refill unobserved. Only the Missile is observed as the absorbed hit; mine and collision sources are not run against armor in the Original. The `+0xa14` latch is wired as state in the Fun drive loop and `CombatScenario`; its presentation consumer (`FUN_0040b460` ring) is not modelled and has no gameplay effect (D4 cue only). |
| Nitro | `activate_fun_nitro`, `FUN_0040aef0`, `0x40b229..0x40b3b8` (static) | Action edge; acceleration and duration | `fun-mode-session`, `combat-cues` | direct observation (per the MCR-12 notes; level 1, model 0) | verified (bounded) | Level 1 model 0 only. Other models, levels and terrain interaction not checked. |
| Jumpjets | `activate_fun_jumpjet` (static); purchased refill `1 -> 0 -> 1` (`FUN-MODE-RULE-STATIC.md`, purchased Jumpjet Ammo Up) | Launch and airborne; refill per extra | `fun-mode-session`, `combat-cues`, `fun-session-lifecycle` | direct observation (level 1, model 0, flat ground; purchased refill run, raw not in checkout) | verified (bounded) | Flat ground only. Launch on slopes, landing and airborne transitions not checked. |

## 4. Vehicle upgrades (engine, tires, armor; 8 models; levels 0-5)

Native: `include/mcr/simulation/original_physics.hpp`,
`src/simulation/original_physics.cpp`, `include/mcr/app/fun_loadout.hpp`
(`fun_vehicle_parameters`), garage in `include/mcr/app/frontend_garage.hpp`.

| Category | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Motor (engine) | `FUN_0040d440` arithmetic, instruction-level (static; `MCR-13-UPGRADE-FORMULAS.md`) | Recovered arithmetic for engine, tire and armor levels 0-5; the golden table checks each model, category and level | `original-upgrade-formula` (8 models x 3 categories x levels 0-5, other categories at 0; 14 runtime rows), `fun-upgrade-runtime-unit`, `fun-garage-transfer` | static (formula) + direct observation (twelve purchased-state runs, tick 504; two Time Trial snapshots), native bit-identical | partial | Runtime coverage: levels 1 through 5 in each category; models 0 to 7 at purchased levels (models 4 and 6 at 2/4/1 and 4/1/3); model 4 also in Time Trial at engine 2 / tire 2 / armor 0. Driving consequences (acceleration from rest, time to speed, uphill and downhill, turning, collision recovery, nitro interaction) are not measured. The theme-5 branch is not modelled. |
| Tires / traction | Same routine (static) | Tire factor on the relevant acceleration parameter, per the same arithmetic | `original-upgrade-formula`, `original-physics` | static + the same twelve runs | partial | Tire fidelity beyond one stat factor (grip, steering, drift, braking, oil and glue contact, surface and inclined terrain) not measured. GOAL section 11 warns against reducing this to a single multiplier. |
| Armor | Same routine (static); `+0xa14` latch | Maximum health step per level (native setup per GOAL section 11) | `original-upgrade-formula`, `fun-damage-effects` | static + the same twelve runs | partial | Armor effect on damage absorption, destruction threshold and respawn health not measured beyond the stored value. The `+0xa14` latch presentation consumer is unmodelled. |

Open items from `MCR-13-UPGRADE-FORMULAS.md`: the theme-5 branch is not
modelled (unverified for any other course); the second caller's three-push
stack imbalance is observed and unresolved (it does not change the
arithmetic); the descriptor-field reading of the caller is inferred, though
the runtime run on model 0 confirms the role mapping for distinct levels.

## 4b. Steering, throttle and reverse input

Native: `include/mcr/simulation/original_physics.hpp` (`original_input_from_drive_keys`),
`src/simulation/original_physics.cpp` (6-tick latch, smoothing, throttle direction),
`src/app/native_original_drive_loop.cpp` (`map_drive_keys_to_original_input`).

| Path | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Steer, throttle and reverse (keys to the 6-tick poll to physics) | Poll `0x447f50` (steer `key(0) - key(2)`, throttle `key(1) - key(3)`), key query `0x42aa70`, default bindings `0x42a000` (RIGHT, UP, LEFT, DOWN), latch `0x40d2b0`, throttle direction `0x409185` (static, `MCR-13-PAIR-REPLAY-STEERING.md`) | Right = +1, left = -1, up = +1 throttle, down = -1 (brake or reverse), latched on every sixth tick; opposite keys cancel | `combat-scenario` (left steer window, model 4; right steer window, model 0, embedded trace), `original-physics` (`test_steer_mirror_and_drive_key_mapping`, mirror and key mapping, existing steering and reverse directions) | direct observation (right steer, P0, `mcr13-mine-buy-b` polls 546..623; left steer, `mcr13-mine-m4-rear-b`; round 10, driver 2 with throttle, left steer, brake and reverse with left steer, `mcr13-p2-steer-a`, native exact on 207 ticks to 1.4e-8) + static (decode of the poll, bindings and consumers) | partial | Round 10: the driver-2 run has no right steer, and its front and rear keys are not run. Right steer matches the Original to 6e-8 over 546..700 in the full-course replay (embedded check 1e-6). Reverse and brake (round 8, `mcr13-rev-both-a` and `-b`, world 41, both drivers): reverse from rest and brake through zero match the Original to 1e-15 on planar velocity and position; still open are reverse on the course-24 solo drift (`docs/DEVIATIONS.md`) and reverse at higher speed or into barriers. The byte-to-float scale is not located (observed values are exactly ±1.0). Analog input not decoded. |

## 5. Pickups

| Pickup | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Ammo Up | Definition 10 contact in `FUN_0040fcd0`, refill `FUN_0040ed20` (static); natural drive-over collection, run `mcr12-natural-ammo-up` (zero state injection; `FUN-MODE-RULE-STATIC.md`, COMPARISON.md) | Refill per slot: front `level x capacity`, rear `level`, extras raw level; idempotent (`refill_fun_equipment`) | `fun-session-lifecycle` (refill, exhaustion), `fun-garage-transfer`, `fun-mode-session` (pickup) | direct observation (natural run: `weapon0_ammo` 0 to 1 at tick 552, sound 419, `Ammo up!` banner; raw files not in this checkout) + prepared (purchased Jumpjet refill, a prepared car position; native frontend fixture motion within 3e-6) | partial | The natural run's raw output is not in this checkout, and no native-versus-original comparison with a stated tolerance exists for the natural pickup in the repository. Pickup placement and collection on other worlds not checked. |
| Armor Up | Definition 9 contact, `0x410034..0x410081` (static; `MCR-13-EQUIPMENT-CAPACITY.md` section 3.1): event 4, latch clear, health = maximum | Maximum health step per level; latch cleared (`fun_armor_up_pickup`) | `fun-low-health-latch` (Armor Up through `FunRefillWorld::collect` on a synthetic triangle course) | static (contact branch); the inventory records a prepared run only, and no Armor Up run is in this checkout; no native-versus-original pickup comparison | partial | The regression test is synthetic (not a captured course), and no original pickup run is compared. Pickup skipped for destroyed cars and replacement RNG order (`MCR-13-EQUIPMENT-CAPACITY.md` section 6) are open. |

## 6. Damage paths (GOAL section 18: direct, self, environmental, vehicle collision)

| Path | Original source of truth | Native implementation | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Direct projectile to vehicle, with protection and EMP | Damage `FUN_0040ef00`, EMP `FUN_0040e5a0` (static); owner-immunity predicate `FUN_0040a680` (D4 resolved as the replay's vehicle model, `MCR-13-TERRAIN-SLOPE-MATRIX.md` section 5) | `apply_fun_projectile_damage`, `record_fun_damage_penalty` (`include/mcr/simulation/fun_damage.hpp`), `FunFrontProjectileWorld::update`, `original_projectile_vehicle_contact` | `fun-participant-combat`, `combat-scenario`, `fun-damage-effects`, `fun-projectile-original-trace-local-asset`, `fun-emp-missile-pair-local-asset` | direct observation (natural two-car kill, parked-car hits, EMP, protection) + prepared | verified (bounded) | Natural multi-vehicle damage with a moving second car not captured. Owner immunity start differs on the D-32 bank run (see section 1, row 7). |
| Self damage (own mine, own shot) | Deployer-caused damage in the rear pass (static) | `FunRearMineWorld::contact_pass`, `FunCombatAttribution::self_source_eligible` | `fun-rear-contact`, `combat-scenario`, `fun-projectile-owner` | prepared experiment | partial | Self-damage cases are exercised natively and in prepared runs. No Original capture of a self kill beyond the recorded runs. |
| Environmental (barrier, hazard, countdown) | Barrier `FUN_00408470`, `FUN_00409650`; hazard sound (D3) | `record_fun_damage_penalty`, `TimeTrialSession::update_countdown` | `fun-damage-effects`, `time-trial-session`, `time-trial-hud` | static (D1, D2 fixed); audio not changed (D3) | partial | D3 hazard sound (audio only) not reproduced. The course barrier that the right-steer run touches at tick 624 (health 60 to 52) is reproduced by the full-course replay, not by the flat-ground fixture. |
| Vehicle collision (car to car) | Car-to-car routine `FUN_0040d9b0`, AABB `FUN_0040d850` (static) | `resolve_vehicle_collision` (`include/mcr/simulation/vehicle_collision.hpp`); opt-in pair pass `resolve_fun_vehicle_collisions` (`include/mcr/simulation/fun_vehicle_collision_pass.hpp`) in the Fun drive loop, owner extents derived from the model payload (`vehicle_collision_extents.hpp`); opt-in pairwise step in `CombatScenario` | `combat-vehicle-collision`, `vehicle-collision`, `vehicle-collision-extents`, `fun-rear-pair-local-asset`, `original-physics`, `fun-vehicle-collision-pass` | static + runtime (natural pair, two contacts, `fun-duel-contact-b`; purchased Ram-Booster pair, two contacts) + native-only race | partial | The viewer does not enable the Fun pass; default sessions never run car-to-car collision. The `+0xaa8` term is the nominal speed, not a mass (name kept in the API). Other speeds, angles and masses, the `c > 0` branch and the spark (`FUN_00443fc0`, not modelled) are unobserved. D-31 was closed by a replay start-pose correction and removed from `docs/DEVIATIONS.md`. |
| Rear contact against a non-deployer | Rear object pass (static) | `FunRearMineWorld::contact_pass`, deployer attribution | `fun-rear-contact`, `combat-scenario` (every active participant), `fun-rear-pair-local-asset` | direct observation (prepared or purchased P0 pose, scripted P1) | partial | Non-deployer contacts observed: standard mine (`mcr13-mine-m4-rear-b`), oil (`mcr13-oil-m4-rear-a`), EMP mine (`mcr13-emp-mine-m4-rear-a`), glue (`mcr13-glue-m4-rear-b`), and cluster expiry with fragments (`mcr13-cluster-m6-rear-a`). Fragment hit on a moving car not captured. |
| Hosted-participant damage (native fixtures) | None (native design, not an Original feature) | `FunExtraFrontHost` in `include/mcr/simulation/fun_participant_combat.hpp` (own front world, trigger, equipment and rear sampler per car; optional scripted drive via `drive_script`); pass in `fun_vehicle_collision_pass.hpp`; drive loop `src/app/native_original_drive_loop.cpp` | `fun-participant-combat`, `fun-vehicle-collision-pass` | native-only | missing (no Original counterpart) | Scripted fire, rear and drive levels only; no AI. Hosted hits are wired to `on_extra_front_hits`. The loop's own call order is build-checked only (section 8). The rear pool is shared with the owner, as in the original's single object pass. |

## 7. Coverage by GOAL section 18 dimension

| GOAL dimension | Requirement | Status | Where |
| --- | --- | --- | --- |
| Front weapons | All 9 | partial (5 verified bounded, 4 partial, Quantumtorpedo divergent) | Section 1 |
| Rear equipment | All 5 | partial | Section 2 |
| Special equipment | All 4 | partial (Nitro, Jumpjets verified bounded) | Section 3 |
| Vehicle upgrades | Engine, tires, armor | partial | Section 4 |
| Vehicle models | All 8 | partial (formula covers all 8; runtime on all 8 models at purchased levels, models 4 and 6 at 2/4/1 and 4/1/3; model 4 also in Time Trial) | Section 4 |
| Upgrade levels | 0-5 | partial (formula covers 0-5; runtime levels 1 through 5 in each category) | Section 4 |
| Projectile targets | None, one, multiple, protected, moving | none, one, protected: verified (bounded). moving: partial (Homing vs a scripted moving P1, `mcr13-homing-m4-mov-a` and `mcr13-homing-p1mov-a`; one run each). multiple (two or more opponents): native-only | Sections 1, 6 |
| Geometry | Flat, slopes, ramps, walls, layered terrain | flat: verified (bounded). slopes and ramps: partial (prepared runs on worlds 42 and 43, one descending slope, and round 8 on world 47: a ramp-to-plateau crest in both directions; D1 static only; round 10: a lateral bank run and a pitched ramp-face run on world 47 match the native replay from their telemetry pose, one run each; pitched shots in other poses not run). walls: partial (world 43 ramp walls; the course-edge removal). layered terrain: missing (world 40 bridges not on any route) | `MCR-13-TERRAIN-SLOPE-MATRIX.md`, `MCR-13-TERRAIN-COVERAGE.md` |
| Projectile outcomes | Flight, impact, reflection, expiration, penetration | flight and impact: partial (observed on ramps; vehicle impact for MG, Laser, Missile, Disruptor, EMP-Missile, Swarmer, Homing). reflection: partial (Plasma: five consecutive bounces on flat ground in world 41, round 6; Plasma and Quantumtorpedo on ramp walls; fragments). expiration: partial (ground and edge routines on worlds 42 and 43; cluster expiry 612; round 10: one expiry reason per shot, `ground`/`edge`/`lifetime`/`other`, agrees with the original's routine calls on five stored captures). penetration: partial (Disruptor: both projectiles hit a parked car; round 9 shows one Disruptor passing two aligned parked cars, P1 then P2, native exact; no penetration of a moving car) | Section 1 |
| Damage | Direct, self, environmental, vehicle collision | partial (section 6) | Section 6 |
| Equipment lifecycle | Install, activate, consume, refill, reset | partial: install and purchase counts static-verified and observed for mine, oil, glue, EMP mine, cluster, Ram-Booster and Active armor flags; consume and refill observed for purchased items (Jumpjet 1 to 0 to 1, Ammo Up natural run); reset in `fun-session-lifecycle` | Sections 2, 3, 5 |
| Gameplay integration | Normal solo session plus controlled multi-vehicle fixtures | solo: partial (owner-aware code; bounded runtime smokes; the drive loop is build-checked only). controlled fixtures: native-only (`fun-participant-combat`, `combat-scenario`), default-off | Section 8 |

## 8. Gameplay integration and default-off checks

- **Normal solo session.** The local human is participant 0 through the
  owner-aware code (`fun-session-lifecycle`, `combat-scenario`). Earlier
  native smoke runs covered the Fun lifecycle (see `docs/HANDOFF.md`). The
  2026-12-08 pass did not re-run them, and the 33-session frontend smoke matrix was not run.
- **Latch and pickups.** The low-health latch is created in the Fun drive loop
  (`fun_low_health`) and passed to the refill pickup. Its ring consumer is not
  modelled. `fun-low-health-latch` tests the Armor Up pickup on a synthetic course.
- **Input.** `map_drive_keys_to_original_input` now delegates to
  `original_input_from_drive_keys` (`include/mcr/simulation/original_physics.hpp`), which the
  `original-physics` test checks for each key, the opposite-key cancellation and the reverse sign.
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
  2/3/5 and 5/2/3 loadouts, the level-1 baseline, and every model at purchased levels
  (twelve runs). This follows section 11's rule to verify boundaries and pairwise
  interactions, but it does **not** cover all levels in dynamics.
- **Projectiles: one case per weapon, plus the cases that change control
  flow** (protection, EMP, fragments, natural kill, aligned targets, ramp and wall
  contacts on two worlds). This covers each code branch once for the weapons listed in
  section 1. It does not cover moving targets, bank, crest or bridge terrain, or
  multi-vehicle combinations, so those rows stay partial.
- **Steering: one left window and one right window on one lane.** Reverse and brake are
  observed in round 8 (world 41, both drivers, from rest and while moving). Round 10 adds a
  driver-2 run (throttle, left steer, brake, reverse with left steer; native exact on 207 ticks); no
  right steer for driver 2, and front and rear keys not run. See
  `MCR-13-PAIR-REPLAY-STEERING.md`.

What the selection does **not** justify: that the driving physics matches for
every model and level, or for reverse and brake at higher speed or on slopes. The runtime upgrade runs stop at
tick 504, and section 11's dynamic measurements are not recorded.

## 10. Unmet GOAL section 22 items (honest list)

Each item below stays open. None is marked done in this matrix.

**Front weapons**
- Firing behavior matches the original for all nine weapons: sustained Standard MG fire is verified (round 7); not verified for Homing (two or more opponents), Plasma (vehicle hits), Swarmer (moving target), EMP-Missile (moving or protected two-car hit) and Disruptor (moving second vehicle).
- Slope and course-boundary interactions match: observed on worlds 42 and 43 for each front weapon, one pose per world; D1 (edge-height operand) is static only; layered terrain, bridges, crest and lateral bank beyond the one run not captured. Round 9's lateral Missile mismatch (8e-4 at tick 504) and the refused sliding-car ramp run are resolved in round 10: the muzzle orientation is the previous tick's, and the replay takes the car pose from telemetry (TERRAIN-COVERAGE section 4.5). Open: yaw timing is inferred from the decode, not measured.
- Target interactions and persistent multi-participant projectiles: observed for two parked opponents (round 9, Disruptor through P1 and P2, native-compared); native-only for moving opponents; Disruptor penetration of a moving second vehicle not captured.
- Reflections and expiration: observed on ramp walls, on flat ground (Plasma, round 6) and at the edge routine. D-32 (owner-immunity start, Quantumtorpedo bank run) is resolved in round 6.
- Relevant original effects and feedback present: Swarmer and EMP-Missile fire cues missing (D-25); terrain expiry keys are emitted by `CombatScenario` through an opt-in sink (round 10) but not by the live drive loop; the car-to-car spark is not compared.

**Rear equipment**
- Moving-target interactions: only Homing against a moving P1 is observed; glue, EMP-mine shield, and fragment hits on a moving car are not.
- Clustermine fragmentation: natural expiry and the eight fragments observed and matched; hits on a parked car observed; hits on a moving car not.
- Expiration and cleanup: full-pool eviction is integrated (`fun_rear_pool.hpp`); no Original full-pool capture.

**Special equipment**
- Ram-Booster collision behavior: the victim effect is observed for a purchased pair; the opt-in Fun drive-loop pass is not captured live; the `c > 0` branch and spark are open.
- Active armor: the block window and an absorbed hit are observed (round 7, prepared P1 armor, Missile source, `mcr13-t-armor-missile-a`). Round 10: a P1 garage purchase of Active armor is observed and native-compared (`mcr13-p1-armor-m2-a`; the purchase registers only on a model with a Special slot, so P1 bought on the Micro in round 9 was refused, "Not available for this car!"). The unarmored control of the same route did not launch (two attempts). Natural refill unobserved; the `+0xa14` presentation consumer is unmodelled.
- Nitro and Jumpjets on models other than 0, or on slopes and in the air: not verified.
- Interactions with damage, terrain and other equipment: partial.

**Vehicle upgrades**
- All eight models and all levels correctly interpreted in dynamics: only the arithmetic is exhaustively checked; runtime covers the twelve purchased runs at tick 504.
- Motor, tire and armor effects on driving: not measured (GOAL section 11 measurement list).
- Actual driving physics reflects purchased upgrades: only tick 504 in the purchased runs and two Time Trial snapshots.

**Input**
- Reverse and brake: captured in round 8 on world 41 (both drivers); not captured at higher speed, into barriers or on slopes. Course-24 reverse-phase drift (solo physics) is still open in `docs/DEVIATIONS.md`.

**Integration**
- Ammunition and pickup behavior: Ammo Up has no raw output in this checkout and no tolerance comparison; Armor Up has no original pickup comparison.
- Existing Fun Modes and Time Trial remain functional: the dev and core ctest runs pass (section 11). Earlier native smokes and the frontend matrix are not re-run here.

**Evidence**
- Every major weapon or item has original evidence: not true for Homing (multi-opponent), Plasma (vehicle hit), Swarmer (moving), EMP-Missile (moving), rear items on moving cars, Ram-Booster (live race), Ammo Up (raw output absent) and Armor Up.
- Each weapon has complete lifecycle coverage: not true (flight and impact on terrain are observed on ramps for several weapons; vehicle-hit and fire-cue lifecycle are not).
- Every material discrepancy is resolved or identified as a blocker: open items are D-25 (fire cues), D1 (static only), D3 (hazard audio), the `+0xa14` presentation consumer, the spark (`FUN_00443fc0`), the `c > 0` restitution branch, the theme-5 branch, the second caller's stack imbalance, the solo course-24 reverse-phase drift, and the replay's per-span key combination (fixed in round 8; `analysis/qa_harness/fun_pair_replay.cpp`, see `MCR-13-PAIR-REPLAY-STEERING.md`). D-29 is fixed and D-31 closed. D-27 (stored ground for a new shot's first pass) and D-28 (53-bit edge arithmetic) are resolved in native with neutral capture results (2026-12-08; `MCR-13-PROJECTILE-SLOT-STATE.md` section 12).

**Not complete:** GOAL section 22 is not satisfied. Per its own wording, a
native-only test does not establish Original parity, and this matrix does not
treat hosted fixtures as parity.

## 11. Verification run for this matrix

- `cmake --build --preset dev` and `cmake --build --preset core`: pass (2026-12-08; the working tree includes another agent's uncommitted edits to `fun_projectile.hpp` and `fun_projectile_original_trace_test.cpp`).
- `ctest --preset dev` (headless; `DISPLAY` and `WAYLAND_DISPLAY` unset; the four display-backed tests `native-renderer-smoke`, `native-renderer-ghosting`, `native-track-renderer-texture-smoke` and `mcr06-canonical-appearance-validation` excluded): 101 tests, 100% passed, one skipped (`native-race-projection-local-capture`, asset-gated).
- `ctest --preset core` (same exclusions): 98 tests, 100% passed; `msd-local-asset` is disabled in this preset and `native-race-projection-local-capture` is skipped.
- `python3 analysis/scripts/mcr_preservation_audit.py` regenerated and `--check` passes. `python3 analysis/scripts/check_docs.py` passes.
- New in this pass: `combat-scenario` right-steer check (`kOriginalRightSteerTrace`) and the `original-physics` mirror and key-mapping test. Both are asset-free.
- **Not run in the pass above:** the 33-session frontend smoke matrix, any Wine or Xvfb session, and any live race with the Fun car-to-car pass enabled. The SDL drive loop has no headless execution.
- Round 10 (2026-12-08, the Wine pilots are in `docs/QA-HARNESS.md` round 10): `ctest --preset dev` 100% of 100 executed and `ctest --preset core` 100% of 97 executed, with `-E "renderer|smoke|ghosting|mcr06-canonical|headless-runner|qa-harness-local"`; `check_docs.py` passes; the audit is regenerated and `--check` passes. The Active-armor and steering rows above carry the round-10 evidence.

## Sources

- [MCR-13 combat and equipment inventory](MCR-13-EQUIPMENT-INVENTORY.md)
- [MCR-13 damage handling and effects](MCR-13-DAMAGE-HANDLING-EFFECTS.md)
- [MCR-13 rear contact and vehicle collision](MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md)
- [MCR-13 car collision and Ram-Booster](MCR-13-CAR-COLLISION-RAM-BOOSTER.md)
- [MCR-13 upgrade formulas](MCR-13-UPGRADE-FORMULAS.md)
- [MCR-13 equipment capacity and Armor Up latch](MCR-13-EQUIPMENT-CAPACITY.md)
- [MCR-13 two-car replay steering](MCR-13-PAIR-REPLAY-STEERING.md)
- [MCR-13 terrain and slope matrix](MCR-13-TERRAIN-SLOPE-MATRIX.md)
- [MCR-13 combat presentation](MCR-13-COMBAT-PRESENTATION.md)
- [Fun mode rules (static and natural runs)](FUN-MODE-RULE-STATIC.md)
- [Project handoff](../../docs/HANDOFF.md)
- [Deviations](../../docs/DEVIATIONS.md)
- [Fidelity comparison boundaries](../../docs/COMPARISON.md)
