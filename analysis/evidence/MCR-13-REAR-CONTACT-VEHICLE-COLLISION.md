---
title: "MCR-13 rear-object contact for every participant and vehicle-collision integration"
summary: "Static x86 reading of the rear object pass (FUN_0040f900, FUN_0040fcd0, FUN_004101c0, FUN_0040f630) and the call order of the car-to-car collision in FUN_004201b0. Native rear contact now tests every active participant with deployer attribution, and the collision routine is an opt-in CombatScenario step with a caller-set Ram-Booster flag. Standalone deterministic tests; no runtime parity claim."
category: evidence
status: current
tags:
  - evidence
  - combat
  - rear-items
  - collision
  - ram-booster
  - mcr-13
---

# MCR-13 rear-object contact for every participant and vehicle-collision integration

Pinned `AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` (checked
this session before any read). Addresses are virtual addresses (image base
`0x400000`), as in `docs/FUNCTION_MAP.md`. The disassembly came from
`objdump -d -Mintel` on the pinned file. REA was not used.

Labels: **observed** = read in the pinned x86; **inferred** = reasoned from
observed code; **unverified** = not established by any runtime capture.

Reproduce a listing:

```bash
objdump -d -Mintel --start-address=0x40f900 --stop-address=0x40fb00 \
  original/asphalt-duell/AsphaltDuell.exe
```

## Summary

- **Observed:** the object pass `FUN_0040f900` tests each active participant
  against every live rear object. A participant that is not the object's
  deployer is dispatched on every contact tick. The deployer is dispatched only
  after its own separation latch is set.
- **Observed:** every dispatched effect is applied to the touched car, and the
  damage cause is the object's deployer byte (`+0x14`), not the touched car.
- **Observed:** the car-to-car routine `FUN_0040d9b0` is called from
  `FUN_004201b0` at `0x4202bd`, before the action pass (`0x4203c9`), the mine
  creation (`0x42046e`) and the object pass (`0x4204ec`).
- **Inferred:** the original's behaviour is the one the native port now models
  for contacts. Whether it holds at runtime is **unverified**.

## Object record fields (observed)

Record base is `coordinator + 0x348 + 0x20*k` for pool slot `k`; `0x258` (600)
slots. Offsets below are from the record base.

| Offset | Meaning | Evidence |
| --- | --- | --- |
| `+0x00..+0x08` | position x, y, z (float) | `0x40cf60` reads its object argument at `[obj]`, `[obj+4]` |
| `+0x0c` (word) | kind; definition row index `kind * 32` in the coordinator | `0x40f900`, `0x40fcd0` |
| `+0x0e` bit 0 | flag record marker | `0x40fa82` |
| `+0x10` (dword) | lifetime; `-1` = free or consumed; checked `< 0` for free slots | `0x40f645`, `0x40fa62` |
| `+0x14` (byte) | deployer / owner index | `0x40f7ad`..`0x40f7b0` stores it at creation (`0x40f79e`); read by `0x40fcff`, `0x40fe30`, `0x40fef6`, `0x410228` |
| `+0x15` (byte) | second index used by the sound/event calls | `0x40fea1`, `0x40ff32` |
| `+0x16` (byte) | deployer separation latch | written `0x40f7a6` (zero), `0x40fa21` (one); read `0x40fa07` |
| `+0x1c` (dword) | next pointer in a broadphase bucket | `0x40f6b3`, `0x40fa7d` |

## Object pass `FUN_0040f900` (observed)

For each participant `i` in ascending order (`ebx` from 0 to `[coord+0x57b4]-1`):

1. Collect live objects (`+0x10 >= 0`) from the broadphase buckets around the car
   (`call 0x4083f0`; the bucket helper was not decoded here).
2. For each collected object, call the contact test `FUN_0040cf60` with the car
   and the object (`0x40f9f4`).
3. On contact (`al != 0`):
   - if the object's deployer `(+0x14) == i`: dispatch only when `+0x16` is set
     (`0x40fa07..0x40fa0c`);
   - otherwise (another participant): dispatch with no latch test (`0x40fa03`..`0x40fa12`).
4. On no contact and `deployer == i`: set `+0x16 = 1` (`0x40fa19..0x40fa21`).

After all participants, a lifetime pass decrements `+0x10` once per object and
calls `FUN_004101c0` for kind-4 objects that reach negative (`0x40fa62..0x40fa75`).

The contact test `FUN_0040cf60` requires an alive car (`+0x795`). Its four stack
arguments are the object record, the definition radius at `def+0x10`, the
definition word at `def+0x1c` (its low byte is read as a shape flag), and the
deployer byte. The deployer byte is **never read** by `0x40cf60`, so the
geometry is owner-independent.

## Dispatch `FUN_0040fcd0` (observed)

Arguments: object (first), participant index (second). The car is
`[coord+0x57c8] + i * 0xbb8`. The first observed dispatch arms are:

| Branch | Address | Behaviour | Cause and victim |
| --- | --- | --- | --- |
| mine | `0x40fcff..0x40fd55` | `FUN_0040ef00(30, deployer)`; on success `FUN_0040d190(0.55)`, `FUN_0040c840`, `FUN_0040d1f0(1.0)` if not destroyed; then consume | cause `movsx edx, byte [obj+0x14]`, victim car `i` |
| cluster | `0x40fe2c..0x40fedc` | `FUN_0040ef00(40, deployer)`; the same kick and impulse; then consume | cause `[obj+0x14]`, victim car `i` |
| EMP mine | `0x40fef2..0x40ffc4` | `FUN_0040ef00(10, deployer)`; on success the EMP or shield path on car `i`; then consume (also when blocked) | cause `[obj+0x14]`, victim car `i` |
| oil | `0x40fd60..0x40fd9c` | recovery timer `3 * (+0x8b8) / 2` = 180 on car `i`; no consumption | car `i` |
| glue | `0x40fda1..0x40fdd0` | sets the glue flag `+0x7a6` on car `i`; no consumption | car `i` |

- **Observed:** a blocked hit also consumes the object (`je 0x40fee1` and
  `je 0x40ffc4`). Consumption writes `[obj+0x10] = -1` (`0x40fee1`, `0x40ffc4`).
- **Observed:** the consume path for a non-deployer victim is the same as for
  the deployer. Nothing in the dispatch compares the deployer with car `i`.
- **Inferred:** the per-kind effect is the same for any touched car, because the
  dispatch takes car `i` as its only car argument.

## Cluster expiry `FUN_004101c0` (observed)

- **Observed:** fragments are created only when `[obj+0x10] == -1` at the
  lifetime pass (`0x4101cb`). A cluster consumed by a hit has lifetime `-1`
  before that pass, decremented to `-2`, and creates nothing.
- **Observed:** each fragment's owner is the deployer byte `[obj+0x14]`
  (read at `0x410228`, pushed at `0x410234`, passed to the spawn call `0x411390`
  at `0x41025c`).
- **Observed:** the loop spawns eight fragments. The native `spawn_cluster`
  reproduces the eight radial directions, speed, lifetime and ID 9 from the prepared
  capture recorded in `FUNCTION_MAP.md` (`FUN_004101c0` row). The constants inside
  `0x411390` were not re-derived here.

## Latch and eligibility (observed, complete)

- **Creation** (`FUN_0040f630`, `0x40f7a6`) zeroes `+0x16`.
- **Set** only at `0x40fa21`: the deployer is in the broadphase but out of
  contact. No other write to `+0x16` exists on a mine record in the binary
  (searched all `[reg+0x16]` store forms).
- **Never cleared** after creation. Once the deployer has separated, its later
  contacts are eligible for the object's whole life.
- **Non-deployer contacts** have no latch. They are eligible on every tick of
  contact, and any consumable object is consumed by the first eligible hit.

## Pool capacity and eviction (observed, partly unmodelled)

`FUN_0040f630` (`0x40f630..0x40f8fb`):

1. Scan for a free record (`+0x10 < 0`), index `0..0x257` (`0x40f645..0x40f65a`).
   Found: create there (`0x40f770`).
2. Not found: search for a record of **kind 1 or 2** that is linked in its
   bucket (`0x40f668..0x40f6ea`). If found, unlink it and reuse its slot
   (`0x40f744..0x40f757`).
3. Not found: search for a **kind 11** record in the same way (`0x40f6f2..0x40f740`).
4. Not found: return failure (`0x40f75b..0x40f769`).

- **Resolved (2026-12-07, MCR-13-REAR-POOL-LIMITS.md section 8):** both passes scan
  the records in index order. The bucket chain is only a membership test, so the
  chosen slot is the first eligible record by index. The native pool does this
  (`FunRearObjectPool`, integrated into `FunRearMineWorld`), and a full pool evicts
  instead of refusing.
- **Unverified:** that kinds 1 and 2 are oil and glue in the original's record
  kinds (inherited from FUNCTION_MAP), and the meaning of kind 11 (no producer found).

## Call order in `FUN_004201b0` (observed)

| Address | Call |
| --- | --- |
| `0x4201fd` | `FUN_0040d2b0` (input latch) |
| `0x4202bd` | `FUN_0040d9b0` (car-to-car, unordered pairs `j < i`, `this` = car `i`; round 5) |
| `0x4203c9` | `FUN_0040aef0` (action records, rear deployment request) |
| `0x42046e` | `FUN_0040f630` (object creation) |
| `0x4204e1` | `FUN_004117c0` (projectile manager) |
| `0x4204ec` | `FUN_0040f900` (object pass) |
| `0x420528` | `FUN_0040c840` (destruction check) |

The native `CombatScenario` order now follows the listed calls: vehicle physics, opt-in
car-to-car pairs, deployments in id order, projectile updates, then the object
pass and destruction. Cluster fragments spawn during the object pass and first
move in the next projectile update (round 75).

## Native implementation

- `include/mcr/simulation/fun_rear_mine_world.hpp`: `FunRearMineWorld` now has
  `deploy()` (placement, charge consumption, the 600-slot
  `FunRearObjectPool` with index-order eviction, `kFunRearPoolCapacity = 600`), `contact_pass()` (every target, deployer latch,
  non-deployer contact, damage cause and attribution to the deployer, per-kind
  effects on the touched car, lifetime and cluster expiry) and the owner-only
  `step()` wrapper. `step()` is equal to `deploy()` followed by `contact_pass()` for
  one target, so the drive loop and the owner-only tests are unchanged.
- `Mine::deployer` and `Update::contacts`, `other_contacts`, `other_hits`,
  `cluster_deployers` are new fields. Existing counts keep their meaning for
  the deployer.
- `include/mcr/simulation/fun_combat_attribution.hpp`: `observe_attacker()`
  records an unblocked cause for any victim.
- `include/mcr/simulation/combat_scenario.hpp` and
  `src/simulation/combat_scenario.cpp`:
  - rear objects are one shared pool, so the 600 cap is global;
  - `rear_contact_other` (appended) records a non-deployer contact, with
    `source` = deployer; the deployer's `rear_contact` shape is unchanged;
  - `vehicle_collision` (appended) records one collision damage request per
    victim, with `source` = the other car and `blocked` set when protection
    consumed it;
  - `CombatScenarioConfig::vehicle_collisions` (default **false**) enables the
    pair step `resolve_vehicle_pair` (`this` = car `i`, other = car `j < i`, one call per pair).
    The adapter maps the scenario car to `VehicleCollisionBody` and writes back
    position, velocity, yaw and grip. The forward unit vector stands in for the
    heading, and the spin changes yaw only, as the routine does.
  - `CombatParticipantSpec::ram_booster` is the source flag `+0xb08`.
    `collision_extents` and `collision_mass` are required when the option is set.
    They are signed box offsets in the order `{lateral min, lateral max,
    longitudinal min, longitudinal max}` (`+0x800..+0x80c`) and the nominal
    mass (`+0xaa8`). Neither has a native source.
  - The collision damage uses the production `apply_fun_projectile_damage`
    (the `FUN_0040ef00` port). A zero amount still counts as an unblocked cause,
    which matches the routine's unconditional call.
- `include/mcr/simulation/vehicle_collision.hpp`: the header comment now notes that
  `CombatScenario` calls the routine when the opt-in is set.

Ram-Booster is not added as a bonus. The only effect on a victim comes from
`resolve_vehicle_collision` reading the source flag (`J * 3`, no `-0.3`).

## Tests

| Target | Source | Checks |
| --- | --- | --- |
| `mcr_fun_rear_contact_tests` (`fun-rear-contact`) | `tests/fun/fun_rear_contact_test.cpp` | Full-pool eviction through the world (600 deploys; pass 1 glue then oil by index; pass 2 lowest index; cluster eviction without fragments; consumption and expiry freeing a slot for reuse; the `object_slot_available` override). Non-deployer hit without latch, attribution, consumption; deployer latch before and after separation; oil and glue on a non-deployer with the deployer gated; EMP on a non-deployer and under protection; mine blocked by protection; target order; natural cluster expiry credited to the deployer (tick 109); hit-consumed cluster creates no fragments; 600-record shared cap. |
| `mcr_combat_scenario_tests` (`combat-scenario`) | `tests/fun/combat_scenario_test.cpp` (extended) | Mine vs a moving non-owner (30 damage, deployer untouched, attribution); oil and glue on a car driving through (recovery 180 and glue flag, object persists); EMP mine vs a moving non-owner; protected non-owner on a mine; cluster fragments vs a protected non-owner (the first fragment is blocked and spends the charge). |
| `mcr_combat_vehicle_collision_tests` (`combat-vehicle-collision`) | `tests/fun/combat_vehicle_collision_test.cpp` (new) | Default off (no events, no damage); head-on at 0.4, 0.8 and 1.2 with and without the source flag (boosted victim damage is higher and non-decreasing, the flagged car's own damage unchanged); stationary target; stationary overlap (zero amounts reported); Active armor blocks a boosted request in (15, 45] and lets a plain one through; attribution; validation of mass and extents. |

Existing owner-only tests are unchanged: `fun-mode-session` (the owner-only
`step()` results) and `combat-scenario` (the original cases) pass without edits.

## Observed non-owner contacts (purchased mine and oil, 2026-12-07)

Runs `analysis/raw/qa-harness/mcr13-mine-m4-rear-b` (standard mine, `defense:1`) and
`mcr13-oil-m4-rear-a` (oil, `defense:2`). Both use `fun_purchase_contact_run.py --model 4 --rear-trace`:

- **Purchased (observed):** P0 is a model 4 car (mine, oil, glue and EMP-mine are
  mountable on model 4; the Micro model 0 car can mount only Oil, see
  `frontend_vehicle_tables.hpp`). The item comes from the original garage
  (`defense:N`), with no weapon round, health or pickup written.
- **Prepared (not natural):** P0 is placed by `FUN_PREPARE_POSE` at tick 499 at
  `(4.852646, -1.2, 0)`, yaw pi/2, forward (0, 1). P0 presses rear with the key span
  500-506 (mask `0x85`, which includes the input-poll tick 504) and then steers away
  with `0x05` over 507-545. P1 is the parked model 0 car and is scripted to drive up
  (`FUN_P1_INPUT_SCRIPT`, key `0x01` over 500-600).
- **Observed, rear pool (`fun_rear_objects.bin`):** the charge `ammo` falls 1 to 0 at
  tick 504. A kind-0 object is created at `(4.8526, -1.1998, 0)` with deployer 0, and its
  lifetime reads `0x3FFFFFFF` at the creation tick. It is freed at tick 600 (consumed on the
  hit). For oil (kind 1) the same charge use creates an object at the same point. It persists
  for the whole 504-640 window (137 rows).
- **Observed, P1 mine contact:** P1 is at y = -1.3188 at tick 599 (no contact, health 60)
  and y = -1.3026 at tick 600 (health 30, source 0). P0 keeps 100 health.
- **Observed, P1 oil contact:** recovery `+0x878` is 0 at tick 600 (y = -1.3026) and 180
  from tick 601 (y = -1.2867). P1 health stays at 60. The oil persists.
- **Native predicate (`original_object_contact`, P1 model 0 radius 0.0452568, aspect
  0.5072848):** the scaled along-track offset is 0.0604 at 599 and 0.0521 at 600 for the mine
  (radius term 0.01, reach 0.0553), so the mine contacts exactly at 600. For oil (radius term
  0, reach 0.0453) the offsets are 0.0522 at 600 and 0.0441 at 601, so oil contacts at 601.
  Both boundaries match the observed rows. The regression is `mcr_fun_rear_contact_tests`
  (`observed mine boundary`, `observed oil boundary`).
- **Observed, impulse:** P1 vy is 1.94497 at tick 600 in the oil run, where no item
  contact occurs, and 0.94497 in the mine run. The mine impulse is therefore exactly
  -1.0 along the mine direction (`apply_fun_impact_impulse(1.0)`), which the native mine
  dispatch applies. The -0.040 change at 600 is common to both runs and comes from the
  throttle span boundary (native replay below), not from either item. The vertical kick
  (`vel_z` + 0.55) is not in any trace.
- **Native replay (`analysis/qa_harness/fun_pair_replay.cpp`, env `FUN_PAIR_REAR_ID=0`,
  `FUN_PAIR_P0_KEYS`, `FUN_PAIR_P1_KEYS`, `FUN_PAIR_LEVELS=0,0,0`, model 4 vs model 0,
  P0 at the prepared pose from tick 0, `CombatScenario` with a rear mine):** the native mine
  appears at tick 504 at `(4.85264587, -1.19979167)` with lifetime `0x3FFFFFFF`, and it is
  freed at 600. P1 matches the original exactly from 500 to 640 when its throttle span is
  `500:599` (|dx| 1.8e-6, |dy| 4.6e-7, |dvy| 2e-10; health 60 to 30 at 600; vy 0.94497 at 600
  and 0.93831 at 601). With the span `500:600` the native keeps the throttle on at tick 600 and
  leaves vy 0.0417 higher. The span end was read inclusively; the shim's `P1KEY` span is
  half-open, so `500:600` is the same input as `500:599` and the earlier "poll window at 594"
  reading was wrong. P0 agrees to tick 504 but its lateral velocity under steering was about
  half the original's (max |dx| 0.094 by 640; the earlier "2x" direction was reversed).
  **Resolved (MCR-13-PAIR-REPLAY-STEERING.md):** the native steering wheelbase was the 0.4 m
  axle fallback because `CombatScenario` did not bind the model's contact anchors (model 4
  wheelbase 0.19542 m). P0 now matches the original to 1e-9 over 500..640, and P1 is exact
  with the purchased mine and oil in the replay.
- **Earlier attempts are not contact evidence.** `mcr13-mine-buy-a`, `-buy-b` and
  `mcr13-mine-lane-a` ran P0 as the default Micro car (model 0). The static availability
  table gives that model only Oil for defense, so a standard-mine purchase should fail and
  no mine should exist. These runs have no rear trace, so this is inferred from the table,
  not observed. `mcr13-mine-lane-a` also pressed rear at 500-502 only, which does not cover
  a 6-tick poll tick (the QA harness documents that a key first acts at the next multiple
  of 6). Its P1 damage at tick 596 (P0 60 to 52, source P1) is a car-to-car collision, not a
  mine.
- **Limits:** P0 is prepared, P1 is scripted, and the pass is a single lane. Glue
  (`defense:3`), EMP-mine (`defense:4`) and cluster (`defense:5`) are not run (budget: three
  pilots on this path, used on the mine, a repeat with the fixed poll tick, and oil). Oil recovery
  decrement is not measured. The P1 car state at tick 599 is not captured in full, so the native
  replay of the impulse uses the observed velocity and position only.

## Observed purchased EMP mine and cluster, and the car-to-car pair (round 3, 2026-12-07)

Labels: **observed** = original runtime rows; **prepared** = pose and rear charge set by the
pilot (the garage purchase is the only weapon source, nothing else is written); **inferred**
= from the observed rows.

Pilots (`fun_purchase_contact_run.py --rear-trace`, prepared pose at tick 499 `4852646,-1200000,0,1570796,0,1000000`,
P0 keys `500:506:0x85` and `507:545:0x05`, same as the working mine and oil runs):

| Run | Purchase, P0 model | P1 | Outcome |
| --- | --- | --- | --- |
| `mcr13-emp-mine-m4-rear-a` | `defense:4` EMP mine, Van (4) | scripted `500:599:0x01` | Captured. Charge 1 to 0 at tick 504; EMP object at (4.85264587, -1.19979167). P1 60 to 50 at tick 600 (damage 10, source 0); the object is consumed (freed at 600). EMP mask 8 (effect 3, forced steering) from 600, counter 360 on slot 3. P1 planar velocity at 601: (-0.034578070748788388, 1.904180289914). P0 untouched (100). |
| `mcr13-cluster-m6-rear-a` | `defense:5` cluster mine, model 6 (all five defense items mountable) | parked | Captured. Cluster live from 504 (lifetime 108) and freed at 612, when eight front shots appear (the ID-9 fragments, deployer 0). No car is hit; P1 stays at 60; P0 (model 6) stays at 80. |
| `mcr13-glue-m4-rear-a` | `defense:3` glue, Van (4) | scripted | **Not captured.** Runner `runner_failed` after 449 s with the route complete; the game was still at the main menu in the final capture (the same stall as `mcr13-emp-buy-b`, under host load up to 8.4 from another build). Counted against the three-pilot budget. Glue is not runtime-verified. |

Native comparison (`analysis/qa_harness/fun_pair_compare.py --rear-id N`, which now passes the
P0 keys and equips the rear item; `fun_pair_replay` prints the glue flag and the forward vector):

- **EMP mine:** P1 health, EMP mask, all six counters and the glue flag identical on every tick
  498..640; P1 and P0 position and velocity within 1e-8; the rear pool (kind, deployer, position
  and lifetime set) identical on every tick. The native P1 EMP steering uses the same effect. An earlier
  build (before the steering fix) gave P1 about 2.9x less lateral velocity under the forced
  steer; after the library change in `MCR-13-PAIR-REPLAY-STEERING.md` (steering wheelbase bound
  to the model's contact anchors) the same inputs match. The attribution to that change is
  **inferred** from the timing of the two builds.
- **Cluster:** the rear-item set (the expiry tick 612) and the front shots (eight fragments)
  identical on every tick through 700; position within 5e-9. P0 velocity within 1e-8.
- No native change was needed in `fun_rear_mine_world.hpp`, `fun_rear_pool.hpp`,
  `fun_emp_state.hpp` or `fun_front_projectile_world.hpp` for these rows.
- Regression: `tests/fun/fun_rear_pair_asset_test.cpp` (ctest `fun-rear-pair-local-asset`, status 77
  when the DAT is absent) checks the EMP mine rows, the cluster expiry and eight fragments, and the
  Ram-Booster pair below.

**Superseded by round 4 (below):** glue on P1 and a fragment hit on a parked P1 are observed.
Round 3 left both open.

## Observed glue, fragment hit and car-to-car overlap (round 4, 2026-12-07)

Labels: **observed** = original runtime rows; **prepared** = P0 pose and rear charge set by the
pilot (the garage purchase is the only weapon source); **inferred** = from the observed rows.
Pilots (`fun_purchase_contact_run.py --rear-trace`, `--pose-tick 499`, P0 keys as in round 3
unless stated). Pilot budget this round: glue 1 of 3, cluster 2 of 3, Homing 1 of 3. One cluster
launch was refused by the load gate (1-minute load 5.06) before the runner started and is not
counted.

| Run | Purchase, P0 model | P1 | Outcome |
| --- | --- | --- | --- |
| `mcr13-glue-m4-rear-b` | `defense:3` glue, Van (4); P0 pose (4.852646, -1.2) | scripted `500:599:0x01` | Captured (runner exit 0). Glue charge 1 to 0 at 504 and the object persists. P1 enters the glue: flag `glue` 0 at 600, 1 from 601, planar speed 1.907 at 601 and exactly 0 at 602. P1 stays at y -1.2867 with health 60 through 649. P0 untouched. |
| `mcr13-cluster-m6-frag-a` | `defense:5` cluster, model 6; P0 pose (4.852646, -2.239214) | parked | Captured, but the prepared P0 pose overlaps P1's car-to-car envelope. The original moves P0 to y -2.2239958 (+0.015218) and P1 to y -2.454432 (-0.015218) at tick 499. The fragment aimed at P1 removes P1 60 to 40 at 697. |
| `mcr13-cluster-m6-frag-b` | `defense:5` cluster, model 6; P0 pose (4.852646, -2.139214) | parked | Captured, no overlap: the recorded P0 and P1 poses at 499 equal the request. The fragment aimed at -Y (slot 6) reaches P1 and removes it at 739: P1 60 to 40 (source 0, the deployer), one hit only. P0 stays 80. |
| `mcr13-homing-m4-mov-a` | `weapon:8` Homing, Van (4); P0 pose (5.482646, -2.139) facing -X | scripted `500:560:0x01` (P1 drives to y -1.987 by 560) | Captured. The shot fires at 504 (key span 500:506 with the poll tick 504). Homing hits the moving P1 once, at tick 537: 60 to 20. |

Native comparison (`fun_pair_compare.py`, purchase-profile levels 0,0,0; no collision option
unless stated):

- **Glue:** the glue flag column, P1 position and velocity match the original on every tick
  (vx within 4e-21, vy and y exact). P0 agrees within 1.2e-9 and the rear pool within 4e-9. The
  native speed loss is the existing `dv_loss` term (`+= 2 v^5` when `glue_active`, set by
  `FunRearMineWorld::dispatch` in the object pass and read at the next tick), so **no native change
  was needed**. The regression is `fun-rear-pair-local-asset` (glue case): flag timing, speed 1.907
  at 601, zero speed at 602, and P1 health 60.
- **Fragment hit (`frag-b`):** P1 and P0 positions and velocities match within 1.1e-8, every
  fragment slot within 5e-9 and the hit tick 739 identical. Regression: the fragment-hit case.
- **Moving Homing (`homing-m4-mov-a`):** P0 and P1 match with position and velocity within 3e-16,
  ammunition identical, shot slots within 5e-9, hit tick 537 identical. Regression: the homing case.

**Car-to-car overlap (round 4 reading, superseded by round 5 below).** The round-4 note read the
0.0076 gap as a per-pair factor of two. Round 5 shows it was a replay start-pose error.

## Car-to-car overlap of frag-a: pair order and the 0.0076 gap (round 5, 2026-12-07)

Labels: **observed** = original bytes or static x86 read; **inferred** = from observed rows; the
native results are from the offline replay (no Wine in this round).

- **Pair order (observed, static).** `FUN_004201b0` runs a double loop at `0x4202a0..0x4202e2`:
  the outer counter `i` runs from 1 to `n-1`, the inner counter `j` from 0 to `i-1`, and each
  iteration calls `FUN_0040d9b0` at `0x4202bd` with `ECX = car i` and the stack argument
  `car j`. That is **one call per unordered pair**, not one per ordered pair.
- **Pair order (observed, runtime).** `mcr13-cluster-m6-frag-a` `fun_collision_calls.bin` holds
  771 rows for pair `(i, j) = (1, 0)`: one row for each tick 1..769, plus two rows at tick 0. No
  pair `(0, 1)` row exists. A second call at tick 499 would have shown as a second row, so the
  original makes exactly one call per tick.
- **Which car moves (observed, static and runtime).** The routine's victim `k = 0` is `this`
  (car `i`, index 1, P1) and `k = 1` is the other car (P0). At tick 499 the original moves P1
  by -0.015218233690 and P0 by +0.015218233690 in y, and both cars move in the same call. The
  velocities stay zero, the grips are cleared and no damage is applied.
- **Isolated routine (native, observed inputs).** `analysis/qa_harness/collision_compare.py` on
  the 771 pre-call bodies: depth `0.030436467` at 499 (the original's `I`), post-call positions
  equal the original (no difference above 1e-9), damage 0 and 0. The routine needs no change.
- **Root cause of the 0.0076 gap (observed, harness).** `fun_pair_compare.py` starts P0 at
  `fun_duel_pose.bin` row `(499, 0)`. That row is written **after** the tick's car-to-car call, so
  it holds the post-contact P0 (y -2.2239957), not the prepared pose (y -2.239214). The replay
  therefore began with the cars 0.2152 apart and resolved a contact at tick 0, which moved each
  car by 0.0076 before the scripted contact could happen. The per-call routine was not at fault.
- **Second harness defect (observed).** With `--collision` the purchased cluster charge was not
  set (`elif` branch), so the native run had no cluster and no fragments. The earlier committed
  compare hid this because it used a different start.
- **Harness fix (research only).** `fun_pair_replay` now accepts `FUN_PAIR_COLLISION_FIRST_TICK`
  (`CombatScenarioConfig::vehicle_collision_first_tick`, default 0 = every tick). The compare
  starts both cars at their pre-call poses from the collision rows and runs the step only from the
  prepared tick. The rear charge is set in both modes. Default sessions are unchanged.
- **Integrated result (native, after the fix).** `frag-a`: P1 health 60 to 40 at 697 (the
  original's fragment hit) matches on every tick; P0 and P1 positions agree within 1.0e-8,
  rear items within 4.0e-9 and projectiles within 5.0e-9. `frag-b` (no overlap, end 800) matches
  on every field. `mcr13-ram-buy-m4-a`: P0 health 100 to 99 at 598 (damage 1) and P1 60 to 29
  at 598 (damage 31), then 29 to 21 at 654. `mcr13-ram-control-m4-a`: P1 60 to 53 at 598. All
  four runs agree with the original within 2e-5 on every compared field.
- **Decision.** D-31 is removed from `docs/DEVIATIONS.md`: the native routine and pair order
  match the original, and the gap was a reference-replay setup error (kept in
  `docs/QA-HARNESS.md`). The routine was not changed. The only native change is the probe gate,
  with a test in `tests/fun/combat_vehicle_collision_test.cpp` (no event or damage before the first tick). Regression for the
  overlap: `test_captured_original_cluster_overlap` in `tests/simulation/vehicle_collision_test.cpp`,
  asset-free, with the tick-499 pre-call and post-call bodies.
- **Limits.** One overlap, one speed, zero relative velocity. The spark is not compared. The
  `FUN_0040d9b0` displacement with a nonzero approach speed is covered only by the two-driver
  contact capture (`fun-duel-contact-b`, `MCR-13-CAR-COLLISION-RAM-BOOSTER.md`).

## Limits and open unknowns

1. **Runtime:** non-deployer contacts are observed for the standard mine, oil, EMP mine
   (round 3) and the cluster expiry with its eight fragments (round 3), on one prepared lane
   (section above). Glue on P1 (round 4) and a fragment hit on a parked P1 (round 4) are
   observed; a fragment hit on a moving car, glue on a faster car and glue on P0 are not. The
   car-to-car pair with a purchased Ram-Booster is observed (see
   `MCR-13-CAR-COLLISION-RAM-BOOSTER.md`). The spark is not observed. The car-to-car
   displacement of an overlapping pair is closed (round 5, section above the limits; it was a replay artifact).
2. **Eviction:** the search order is resolved (index order; see the pool note). The
   meaning of kind 11 and its producer remain unverified, so the native refusal
   path is unreachable through the world.
3. **Broadphase:** the bucket helper `0x4083f0` and the bucket range were not
   decoded. The native pass tests all objects, which matches the original only if
   the broadphase never excludes a true contact.
4. **Intra-tick order:** the native pass processes objects in creation order. The
   original collects them from buckets, so the order of two simultaneous contacts
   with the same car can differ (this matters for shield consumption).
5. **Definition mapping:** the original dispatches by `kind * 32` definition rows
   (`+0x00` interaction case). The native port keeps the definition-keyed
   behaviour and does not decode that data table.
6. **Ram-Booster writer:** the purchased Ram-Booster sets `+0xb08 = 1` in a Fun race
   (observed, see `MCR-13-CAR-COLLISION-RAM-BOOSTER.md`), and the car-to-car step reads the
   other car's flag as observed. The native `CombatScenario` step takes the flag from the
   participant spec, which is set by the caller in the probe and by the garage in the race
   (`fun_loadout`); the race loop itself does not step car-to-car collisions.
7. **Collision inputs:** the extents `+0x800..+0x80c` and mass `+0xaa8` have no
   native source. The mass name is inferred from its use in the impulse.
8. **Spark:** `FUN_00443e10` and `FUN_00443fc0` are not represented.
9. **Precision:** the collision keeps the x87 approximation from the earlier note.
10. **Cluster fragment damage:** the damage of the ID 9 fragment is not in the
    weapon table. The scenario test relies only on the blocked/unblocked outcome.

## Round 32: purchased standard mine, prepared owner return

For the pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, `FUN_0040f900` (RVA `0xf900`) dispatches rear contact and `0x40fcff..0x40fd55` calls the 30-point damage path. In isolated run `mcr13-r32-own-mine-a`, model 4 purchased defense cell 1 in the original garage and dropped it with the scripted rear key. The runner reports a successful isolation smoke, verified hooks, exit 0 and restored profile. The shim prepared the starting pose at tick 499, then wrote only the owner's XYZ to the mine position plus 0.20 X at tick 525 and to the mine position at tick 540. This is a prepared return, not a natural driving encounter.

**Observed:** pool slot 25 was created at tick 504 with deployer 0 and owner-immunity byte 0. The byte was 1 at ticks 525 and 539, after separation, and the mine was inactive at tick 540. Owner health changed 100 to 70 at tick 540, and the damage-source field `+0xa0c` changed from -1 to 0. Original sound requests were key 408 at tick 504 (`0x40f8f0`) and key 409 at tick 540 (`0x40fedc`). Audio playback itself was not checked.

**Native comparison:** the replay mirrors the two position-only writes using `FUN_PAIR_REAR_OWNER_RETURN=1`. In the stored `pair_compare.json`, both participants' health, XY positions and planar velocities agree exactly over 142 compared rows; rear-object sets agree and maximum position difference is `4.1e-9`, below `2e-5`. `fun-mode-session` also covers an owner return and mine removal using the earlier prepared capture; `combat-scenario` checks that the new QA position setter preserves velocity and ground state. The comparator does not compare the original `+0xa0c` field or audible sound. Lethal self-attribution, natural returns, protection and other models remain open.

Reproduce with the pinned local executable and DAT; the runner uses its default isolated display and read-only `/mnt/asphalt` media:

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r32-own-mine-a \
  --buy defense:1 --model 4 --p0-key 500:506:0x80 \
  --pose-um 4852646,-1200000,0,1570796,0,1000000 --rear-trace \
  --special-trace --audio-trace --shim FUN_PREPARE_REAR_CONTACT=1 --end-tick 650 --timeout 300
cmake --build --preset core --parallel 2 --target mcr_fun_mode_session_tests
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r32-pair \
  analysis/qa_harness/fun_pair_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_REAR_OWNER_RETURN=1 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r32-own-mine-a --native-bin /tmp/mcr-r32-pair \
  --model0 4 --model1 0 --weapon 0 --rounds 0 --fire-tick 504 --hold-until 505 \
  --end-tick 640 --rear-id 0 --pose-at
```

The raw capture is ignored local data. Its `fun_rear_objects.bin` SHA-256 is `5b70cc12c84a34d7318e194318c71b5a0f265814cd0cc708833bf30235b5bd66`, `fun_duel_special.bin` is `febdc3c6385b1838d64d963838db858607df0bda324c126be4c2edff094a0c1f`, and `pair_compare.json` is `001733451feb67a227205cd49bd2b9f11b2fe854f4f5d555c4c754920cc9c979`.

## Round 75: projectile and object pass ordering

**Static observation:** the pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` calls `FUN_004117c0` at `0x4204e1` and then `FUN_0040f900` at `0x4204ec` in `FUN_004201b0` (RVA `0x201b0`). Rear-object creation precedes both at `0x42046e`. Cluster expiry creates fragments from the object pass through `FUN_004101c0`, so those fragments enter after that tick's projectile update. These are instruction-level observations; the specific simultaneous protection scenario below is not captured on the original.

**Native change:** the live Fun loop and `CombatScenario` now deploy rear objects first, update projectiles, then process rear contacts and expiry. Fragments spawn immediately after the object pass, ready for the next projectile update; the viewer receives the post-spawn shot set. A synthetic `combat-scenario` test arranges a protected victim to receive a Missile and mine contact on the same tick: the Missile consumes protection, then the mine removes 30 health. Existing captured rear-contact, cluster-expiry and projectile comparisons pass. Pickup, flag and rear objects still use separate collections and their mutual ordering remains open. Original simultaneous contact was later captured in round 76 below; multi-shooter ordering and live-window behavior have not been compared.

```sh
objdump -d -M intel --start-address=0x4204c9 --stop-address=0x4204f1 original/asphalt-duell/AsphaltDuell.exe
ctest --preset core -R '^(combat-scenario|fun-rear-pair-local-asset|fun-participant-combat|fun-emp-missile-pair-local-asset)$' --output-on-failure
```

## Round 76: prepared simultaneous Missile and mine impact

**Observed:** the isolated `mcr13-r76-projectile-mine-a` run used the pinned executable and DAT on world 41. P0 bought a standard mine, dropped it and fired a prepared Missile at tick 504. The shim moved P0 away at tick 510; at tick 520 it placed P1 and its prepared protection at the live mine and moved the existing Missile XYZ into the contact path. These are prepared states and projectile coordinates, not a natural encounter. The original then reported P1 health 60 to 30 and protection 1 to 0 at tick 520. The dispatch hook recorded the standard mine hitting P1 at the same tick, and the audio trace recorded shield key 416 followed by mine explosion key 409. The original coordinator's call order in round 75 identifies the projectile pass as preceding the object pass. Hooks and race entry were verified, the runner exited 0 and its profile was restored.

**Native comparison:** `fun-rear-pair-local-asset` reproduces the preparation and compares the observed impact: the Missile is blocked, protection is consumed, the mine is removed, P1 health falls to 30 and P0 remains at 100. The two native cue streams contain keys 416 and 409 at tick 520; their relative ordering follows the updated native pass order, but the test does not compare audible output or a merged event log. This is a single prepared configuration, not a full trajectory or natural multi-weapon comparison.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r76-projectile-mine-a \
  --drivers 2 --buy defense:1 --model 4 --world 41 \
  --pose-um 4852646,-1200000,0,1570796,0,1000000 --p0-key 500:506:0xc0 \
  --rear-trace --special-trace --audio-trace --shim FUN_PREPARE_MISSILE=1 \
  --shim FUN_PREPARE_PROJECTILE_MINE=1 --shim FUN_REAR_ORDER_TRACE=1 --end-tick 620 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 480 --iso /mnt/asphalt
ctest --preset core -R '^fun-rear-pair-local-asset$' --output-on-failure
```

Ignored SHA-256: special trace `7ff619bb08775dc8ba262a816d9f2885d8255b45623808dd2390c5986418eea3`; object dispatch `96796887227857454eb0412ed0c122ca3f04e9a133ab6de427ccbc2254582401`; projectile trace `7c150077ddd20f6d2f20a3f5a7278a93b4835a118817532c591020fa551e7eb7`; audio requests `0cc0ada3d7f734d79d82847b1b319880c1fd5fd9733f90b9123a9488c537cb88`.

## Round 221: natural owner return to own Standard mine (`mcr13-r221-natural-own-mine-a`)

In `mcr13-r221-natural-own-mine-a`, P0 (model 4) purchased a Standard mine (`defense:1`), dropped it at tick 504 at `(5.482646, -2.139214)`, drove forward (`507:555:0x01`), separated, and reversed (`556:700:0x02`) naturally back into its own mine at tick 651 (`100 -> 70`, source 0). `fun_pair_compare.py --pose-at --rear-id 0 --collision` matches across all 222 rows (`first_diff_tick: null`, P0 max X `2.87e-12`, VX `1.46e-11`, `rear_items` max `1.54e-9`).

## Round 225 and 228 owner contacts at zero and negative health

In `mcr13-r225-self-mine-lethal-b`, P0 (model 6) purchased Clustermine
(`defense:5`) and P1 (model 4) purchased Homing (`weapon:8`). P1 fired at
the first poll at 504 and hit P0 at 567 (80 to 40, cause 1). P0 deployed
at 534 and drove forward and back into its own item at 615 (40 to 0,
cause 0). P0 stayed active for all 175 recorded ticks from 615 through
789. The run name predates the check of the strict negative-health test.

In `mcr13-r228-cluster-penalty-b` the owner started the encounter with
20 health and one prepared Deathmatch point. A longer forward input
allowed separation and a return at 621. P0 lost 40 health and one point,
then respawned at 741. [Damage evidence and reproduction](MCR-13-DAMAGE-HANDLING-EFFECTS.md)
give the non-contact control, coverage windows and regression commands.
