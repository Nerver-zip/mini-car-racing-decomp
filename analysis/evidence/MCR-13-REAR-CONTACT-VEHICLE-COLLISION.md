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
| `0x4202bd` | `FUN_0040d9b0` (car-to-car, ordered pairs, `this` = car `i`) |
| `0x4203c9` | `FUN_0040aef0` (action records, rear deployment request) |
| `0x42046e` | `FUN_0040f630` (object creation) |
| `0x4204ec` | `FUN_0040f900` (object pass) |
| `0x420528` | `FUN_0040c840` (destruction check) |

The native `CombatScenario` order follows this: vehicle physics, then the opt-in
car-to-car pairs, then deployments in id order, then one object pass over all
participants, then front shots, destruction and cluster spawns.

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
    ordered-pair step `resolve_vehicle_pair` (`this` = car `i`, other = car `j < i`).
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
| `mcr_fun_rear_contact_tests` (`fun-rear-contact`) | `tests/fun_rear_contact_test.cpp` | Full-pool eviction through the world (600 deploys; pass 1 glue then oil by index; pass 2 lowest index; cluster eviction without fragments; consumption and expiry freeing a slot for reuse; the `object_slot_available` override). Non-deployer hit without latch, attribution, consumption; deployer latch before and after separation; oil and glue on a non-deployer with the deployer gated; EMP on a non-deployer and under protection; mine blocked by protection; target order; natural cluster expiry credited to the deployer (tick 109); hit-consumed cluster creates no fragments; 600-record shared cap. |
| `mcr_combat_scenario_tests` (`combat-scenario`) | `tests/combat_scenario_test.cpp` (extended) | Mine vs a moving non-owner (30 damage, deployer untouched, attribution); oil and glue on a car driving through (recovery 180 and glue flag, object persists); EMP mine vs a moving non-owner; protected non-owner on a mine; cluster fragments vs a protected non-owner (the first fragment is blocked and spends the charge). |
| `mcr_combat_vehicle_collision_tests` (`combat-vehicle-collision`) | `tests/combat_vehicle_collision_test.cpp` (new) | Default off (no events, no damage); head-on at 0.4, 0.8 and 1.2 with and without the source flag (boosted victim damage is higher and non-decreasing, the flagged car's own damage unchanged); stationary target; stationary overlap (zero amounts reported); Active armor blocks a boosted request in (15, 45] and lets a plain one through; attribution; validation of mass and extents. |

Existing owner-only tests are unchanged: `fun-mode-session` (the owner-only
`step()` results) and `combat-scenario` (the original cases) pass without edits.

## Limits and open unknowns

1. **Runtime:** no capture of a non-deployer rear contact, a car-to-car contact,
   a collision damage amount or a spark. All of these are static-derived. Session 3
   (2026-12-07) did not run these: the non-owner contact needs a second driver
   (same blocker as the car-collision note), and the Ram-Booster flag is still
   unreachable in the observed Fun setup.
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
6. **Ram-Booster writer:** the writer of `+0xb08` is `FUN_004229f0` (`0x422c72`), but the garage
   special it reads was only ever observed as -1, so Ram-Booster in a Fun race is
   unverified (see `MCR-13-CAR-COLLISION-RAM-BOOSTER.md`). The flag is
   caller-provided here.
7. **Collision inputs:** the extents `+0x800..+0x80c` and mass `+0xaa8` have no
   native source. The mass name is inferred from its use in the impulse.
8. **Spark:** `FUN_00443e10` and `FUN_00443fc0` are not represented.
9. **Precision:** the collision keeps the x87 approximation from the earlier note.
10. **Cluster fragment damage:** the damage of the ID 9 fragment is not in the
    weapon table. The scenario test relies only on the blocked/unblocked outcome.
