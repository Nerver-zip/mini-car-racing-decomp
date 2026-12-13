---
title: "MCR-13 equipment capacity, Ammo Up refill and the low-health latch (static)"
summary: "Static x86 recovery from the pinned AsphaltDuell.exe of front, rear, extra and special equipment capacities and initial charges as a function of the purchased level, the Ammo Up refill per slot, the Armor Up pickup and the +0xa14 low-health latch with its consumer. Records what changed in the native model and what remains unproven."
category: evidence
status: current
tags:
  - evidence
  - combat
  - equipment
  - mcr-13
---

# MCR-13 equipment capacity, Ammo Up refill and the low-health latch

Source: static disassembly (`objdump -d -M intel`, no symbols) of the pinned
`original/asphalt-duell/AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` (verified
before reading). Addresses are VAs in the PE image. The initial static analysis
used no Wine or original runtime capture; round 37 below adds a prepared capture.

REA was attempted first and could not analyse the binary. The Ghidra provider
failed its Java probe (`Could not determine current working directory`), Hopper
is not installed, IDA is not configured and Kuna does not admit PE. Function
boundaries were therefore inferred from the linear listing. A few boundaries
(the pickup dispatcher and the no-loadout reset) are not confirmed.

Status vocabulary: **observed** (read from instructions or immediates),
**inferred** (from arithmetic or naming), **unverified** (not reached by
evidence).

## 1. Capacity model (observed)

### 1.1 Garage-to-session copy, `FUN_004229f0`

`this` is the session object (`esi`). The copy runs once per participant. The
garage participant record has a stride of `0x6c` (`0x4221fa`, `add ebx,0x6c`)
and the vehicle record a stride of `0xbb8` (`add eax,0xbb8`). Within a record
(base `edx`, with `ebx = edx+0x40`):

| Garage offset | Meaning (inferred from the consuming writes) | Written to vehicle |
| --- | --- | --- |
| `+0x28+8i`, `i=0..2` | front weapon ID (table index, `0x422180..0x422192`) | `+0x910+24i` |
| `+0x2c+8i` | front level (factor) | `+0x914+24i` |
| `+0x40` | rear cell 0..4 (table index, `shl ecx,5` at `0x4221cc`) | `+0x958` |
| `+0x44` | rear level | `+0x95c` |
| `+0x48` | extra cell (Jumpjets or Nitro) | `+0x970` |
| `+0x4c` | extra raw level | `+0x974` |
| `+0x1c` | special cell: 0 Ram-Booster, 1 Active armor | `+0xb08` (set 1 if 0), `+0xb09` (set 1 if 1) |

The per-item multipliers come from definition tables that the session builds
before the copy (`0x422122`, `0x42215c`):

- Front table: `FUN_00410860` fills 56-byte records at `this+0x2dd4c`. Its
  capacity is at record `+0x20` (`this+0x2dd6c`). The copy reads it as
  `this+0x2dd6c+56*id` (`0x4221cf..0x4221d6`).
- Rear table: `FUN_0040f060` fills 32-byte records at `this+0x3b70c`. Its
  charge count is at `+8`. The copy reads `this+0x3b714+32*cell`
  (`0x4221c8..0x4221cf`).

### 1.2 Per-item capacity

**Front table (`FUN_00410860`, record `+0x20`).** The builder writes the
records on the stack, then copies them into `this`. Entry `k` starts at stack
offset `0x28+56k`. Its capacity word is at `0x48+56k`, and the observed writes
are:

| ID | Entry | Capacity | Write |
| --- | --- | --- | --- |
| 0 | 0 | 10 | immediate `0xa` stored at `0x410903` (`[esp+0x48]`) |
| 1..8 | 1..8 | 1 | `edx = 1` written to `0x80, 0xb8, 0xf0, 0x128, 0x160, 0x198, 0x1d0, 0x208` |

This matches `fun_front_capacity_per_level = {10,1,1,1,1,1,1,1,1}`. `edx` is
set once at `0x410871` and not reassigned in the writes listed.

**Rear table (`FUN_0040f060`, record `+8`).** The builder writes 32-byte
records from stack offset `0x84`. The charge word of entries 0..4 (offsets
`0x8c, 0xac, 0xcc, 0xec, 0x10c`) is `ebx = 1` in every case. Rear item `k`
(mine, oil, glue, EMP-mine, cluster) therefore has **one charge per level**.
The existing FUNCTION_MAP row for `FUN_0040f630` confirms the 0..4 kind mapping.

**Refill formulas (`FUN_0040ed20`, observed).**

```
front[i].remaining = front[i].factor * front[i].multiplier     (i = 0..2, stride 0x18)
rear_remaining     = [+0x960] * [+0x95c]                       (= table charge * level = level)
extra_remaining    = [+0x974]                                  (no multiplier)
special_remaining  = [+0xb09]                                  (Active armor: 1 or 0)
```

The refill is an absolute assignment with no RNG call, so it is idempotent.

### 1.3 Resulting capacities and initial charges

| Item | Capacity (level L) | Initial charge at purchase | Evidence |
| --- | --- | --- | --- |
| Standard MG (ID 0) | 10 L | 10 L | `FUN_00410860` `+0x20` = 10; copy and refill |
| Laser, Missile, Plasma, Disruptor, EMP-Missile, Swarmer, Homing, Quantumtorpedo (IDs 1-8 except ID 0) | 1 L | 1 L | `FUN_00410860` `+0x20` = 1 |
| Rear items 0..4 (mine, oil, glue, EMP-mine, clustermine) | 1 L | 1 L | `FUN_0040f060` `+8` = 1 for entries 0..4 |
| Jumpjets, Nitro (extra cells) | L (raw garage level) | L | `+0x974` copied from the raw level, no multiplier |
| Active armor (special cell 1) | 1 | 1 | `+0xb09 = 1` at `0x422215`..`0x42220f` |
| Ram-Booster (special cell 0) | no charge | n/a | flag `+0xb08 = 1` at `0x422201` |

Initial charge equals the capacity. The static model confirms the native
`fun_front_refill_state` and `fun_refill` behaviour for every item, and the
rear and extra "one charge per level" rules are no longer extrapolations.

### 1.4 Reset to empty

The reset routine around `0x407f60` (listed as `FUN_00407ce0` in FUNCTION_MAP; containment not checked) sets every front
record to `id = -1, factor = 0, multiplier = -1, remaining = 0`, the rear to
`-1` and `0`, the extra to `id = -1, capacity = 0` (`0x407fb0`, `0x407fb6`),
and `+0xb09 = 0`. It also sets the latch `+0xa14 = 0` (`0x4080ae`).

A second routine, inside `FUN_00422290` at `0x4227fe..0x422878` (selector 3, the
Time Trial one-car setup; see section 4), calls `FUN_00410860` and `FUN_0040f060`, then loops over
participants calling the front setter with `id = -1, level = 0`, the rear setter
with `-1`, sets the extra to `-1 / 0` (`0x42286e`, `0x422878`), and sets
**`+0xb08 = 1` for every participant** (`0x42287e`). Its count is `[+0x40ffc]`, set
to 1 at `0x4222eb`. Selector 3 is the only caller path (`0x41af88..0x41af94`).
The stored flag is unconditional for the single Time Trial car and has no effect
without a collision partner.

## 2. Ammo Up refill per slot (observed, native comparison)

The Ammo Up contact is definition 10 in the object dispatcher `FUN_0040fcd0`
(the branch at `0x410003`). It calls `FUN_0040ed20` on the participant record
with no check for full or empty, then consumes the object (`+0x10 = -1`,
`0x410008`), increments the ammunition counter `+0x58dc` and queues the
sound resource from its definition row (419 per FUN-MODE-RULE-STATIC; `0x4100ef`).

| Slot | Refill (native `refill_fun_equipment`) | Full / empty | Native match |
| --- | --- | --- | --- |
| Front 0..2 | `remaining = level * capacity(id)` | set to the same value; no overflow | yes |
| Rear (cells 0..4) | `remaining = level` | same | yes |
| Extra (Jumpjets, Nitro) | `remaining = raw level` | same | yes |
| Active armor (special) | `special_remaining = [+0xb09]` (1 if bought) | restored after use | yes |
| Ram-Booster flag `+0xb08` | not touched | n/a | yes (not reset) |
| Health, latch `+0xa14`, EMP mask | not touched | n/a | yes |
| RNG | none in the refill | n/a | yes |

Native `FunRefillWorld::collect` calls `refill_fun_equipment` for every ammo
contact, which matches the branch above.

**Unverified for Ammo Up:**

- Whether the contact dispatch is skipped for destroyed or EMP-disabled cars.
  `FUN_0040f900` (rear object pass) tests every participant without a `+0x795`
  check, so the same is expected for pickups, but no branch was traced.
- The replacement object: the ammo branch at `0x410003..0x410081` draws no RNG.
  Replacement (the `place_fun_refill` call in the native `replace`) happens
  elsewhere; its call sites were not recovered here.

## 3. Armor Up and the low-health latch

### 3.1 Armor Up pickup (definition 9, `0x410034..0x410081`, observed)

The branch does the following, in order:

1. `FUN_0040eb50(V, 4)` (event 4, the `Armor up!` banner per FUN-MODE-RULE-STATIC).
2. `[V+0xa14] = 0` (`0x41005e`): clears the latch.
3. `[V+0x908] = [V+0x904]` (`0x410068..0x41006e`): health becomes the upgraded
   maximum, with no comparison against the current health.
4. `[obj+0x10] = -1` (consumes the object) and `[mgr+0x58d8]++`.

`+0x904` is `(armor_units + armor_upgrade_level) * 20`, which the native
`max_health` reproduces (MCR-13-DAMAGE-HANDLING-EFFECTS.md).

Native: `fun_armor_up_pickup` (`include/mcr/simulation/fun_low_health_latch.hpp`)
performs the same two effects. `FunRefillWorld::collect` uses it when a
`FunLowHealthLatch` is supplied. Without one, the previous behaviour (health
only) is kept.

### 3.2 Latch writers and reader (observed)

| Site | Action | Condition |
| --- | --- | --- |
| `0x40b7f8..0x40b802` (in `FUN_0040b460`) | set to 1, `+0x444 = 0` | health `< 30` (`0x1e`) and latch clear, after the dead-car branch |
| `0x40b4c8 -> 0x40b7d7` | clear, `+0x444 = 0`, `+0xb30 = 0` | `+0x795 == 0` (dead) |
| `0x41005e` (Armor Up) | clear | definition 9 contact |
| `0x40ab56` (`FUN_0040ab00`) | clear | activation / respawn |
| `0x407d83`, `0x407ee7`, `0x4080ae` (reset routine) | clear | init |
| `0x40b6a5..0x40b6ad` | reader: branch taken while latched and alive | consumer |

Model order per tick (`FunLowHealthLatch::tick`), matching the code:

1. If dead: clear. If alive and latched: run the presentation branch.
2. Set if `health < 30` and not latched. Dead cars fall through to this step,
   so a destroyed car (`health < 0`) is latched again in the same tick.

### 3.3 Consumer

The reader is inside `FUN_0040b460`, the drift/lean and effects routine
(MCR-10-DRIFT-LEAN-AND-WHEEL-EFFECTS.md). While latched, it decrements the
countdown `+0x2f0` and, when it goes negative, writes a 26-entry ring at
`+0x2ec` and sets `+0x2f0` from `+0x8b8 = 120`.

- Reload arithmetic (inferred): `(hi(120 * 0x88888889) + 120) >> 4`, minus 1,
  gives 3, so one puff every 4 ticks at 120 Hz.
- The ring entries and their sound or sprite keys were not traced. The consumer is
  presentation-only as far as the static reads show: it does not read health,
  handling or equipment. This matches the existing damage note's "presentation
  or unidentified" classification.

**Consequence for the native model:** the latch has no gameplay effect. It is
modelled for fidelity and tested, and it is not yet driven by the live drive
loop (see section 6).

## 4. Garage special cell and the Ram-Booster flag (corrected 2026-12-07)

**Correction.** Earlier text (and MCR-13-CAR-COLLISION-RAM-BOOSTER.md before this
session) read the garage special cell at `0x33b8+0x6c*k` and reported that every
writer stored `-1`. Both points were wrong. The field is at **row `+0x1c`**, and
the static writers store `0` there.

Layout (observed):

- Garage state block: `this+0x33a0`, 8 rows of `0x6c` bytes (`0xd8` dwords, copied
  by `rep movs` at `0x41af25`/`0x41af84`). Row `k` begins at `0x33a0+0x6c*k`.
- Field check: `FUN_0041bfa0` writes its extra raw level to `+0x4c`
  (`0x41bfe4`, `[ebp+0x33ec]`), and `FUN_004229f0` reads the extra raw level at
  `R+0x4c` (`[ebx+0xc]` with `ebx = R+0x40`, `0x422c60`). Both agree on the base.
- `FUN_004229f0` loop (`0x422bed`, `add ebx,0x40`): `ebx = R+0x40`. The special
  cell is `[ebx-0x24]` = `R+0x1c` (`0x422c6b`). Test `0`: `+0xb08 = 1` at
  `0x422c72`. Test `1`: `+0xb09 = cl` at `0x422c80`. Other values: no write.
  The same pattern is in `FUN_00421f10` at `0x422201`/`0x42220f`.
- `R+0x18` (`0x33b8`) is the field that holds `-1` in both writers below. The
  earlier "always -1" reading came from that offset.

Writers of `R+0x1c` found in the binary (observed):

| Site | Function | Stores | Gate |
| --- | --- | --- | --- |
| `0x41c01b` | `FUN_0041bfa0` (row initializer) | `0` | called from the coordinator only for selectors other than 3, 7, 8, 9 (`0x4192b9..0x4192cb` skips them; the calls are `0x4192b2`, `0x4192e9`) |
| `0x41a68a` | reset loop in `FUN_00419580` | `0` for rows `k >= [ebp+0x304c]` | selector gating not traced |
| a garage purchase | not located | not located | unknown |

Readers: `FUN_004229f0` (Fun copy, selectors 7/8/9) and `FUN_00421f10` (selectors
1/5/6). Selector 3 does not read the rows: it uses the one-car reset in
`FUN_00422290`.

Consequences (inferred from these writers):

- For a Fun row, `+0xb08` is set whenever `R+0x1c == 0`, with no level check. The
  native `fun_ram_booster_equipped` also requires `level > 0`, which the original
  does not. The native rule is therefore stricter than the binary.
- The original's empty encoding for a Fun row is **unresolved**. A row that is
  zero-initialised and never written has `R+0x1c == 0`, which would set Ram-Booster
  for that car. The static evidence does not exclude this. The coordinator skips
  `FUN_0041bfa0` for the Fun selectors, so the usual `0` writer does not run for
  them. Whether any other writer leaves a Fun row at `0` is unknown.
- Ram-Booster in a Fun race is therefore **neither proven nor excluded** by the
  static evidence. No code was changed for it. The blocker is the garage install
  writer (or the zero state of Fun rows).

Next static step: locate the garage install routine (the purchase click on the
Special slot, `FRONTEND-GARAGE-ROUTES.md`), which writes the special cell through
a computed row pointer, and decode the Fun row initialisation (the frontend
object's zeroing). A runtime check of `+0xb08` in one Fun race with no Special
purchase would settle the default.

## 5. Changes made in this branch

- `include/mcr/simulation/fun_refill.hpp`, `include/mcr/app/fun_loadout.hpp`:
  comments replaced with the verified model. Numeric behaviour is unchanged
  because the static model matches the existing code.
- `tests/fun/fun_garage_transfer_test.cpp`: comments cite the binary evidence for
  the rear (`+8 = 1`) and extra (raw level) literals. The literal values are
  unchanged and the test still passes for all eight models.
- `include/mcr/simulation/fun_low_health_latch.hpp` (new): `FunLowHealthLatch`
  and `fun_armor_up_pickup`.
- `include/mcr/simulation/fun_refill_world.hpp`: `collect` and `update` take an
  optional latch (default null, behaviour unchanged without it).
- `src/app/native_original_drive_loop.cpp`: a `FunLowHealthLatch` is created with
  the Fun refill world, cleared on restart, passed to `collect`, and ticked after
  destruction each tick. Default sessions have no latch.
- `include/mcr/simulation/combat_scenario.hpp`, `src/simulation/combat_scenario.cpp`:
  each participant has a latch ticked at the end of `step`, with
  `low_health_latched(id)`.
- `include/mcr/simulation/fun_rear_pool.hpp` (new): pool semantics, see
  `MCR-13-REAR-POOL-LIMITS.md`.
- Tests: `fun-low-health-latch`, `fun-rear-pool` (registered in `CMakeLists.txt`).

## 6. Unproven and open items

1. The latch is wired into the drive loop and CombatScenario as state. Its
   consumer `FUN_0040b460` is not modelled, so the tick position inside the
   original tick is unverified.
2. The Armor Up test through `FunRefillWorld::collect` with the latch is in
   `tests/fun/fun_low_health_latch_test.cpp`. The fixture is a synthetic triangle
   course, not a captured course.
3. Empty special/extra slot encoding in the garage (section 4): open.
4. The reset in `FUN_00422290` (`0x42287e`) sets `+0xb08 = 1` for the one-car
   Time Trial path. Its effect is nil without a collision partner.
5. Whether pickup contacts (Ammo Up, Armor Up) are skipped for destroyed cars.
6. Replacement-object RNG order after an Ammo Up or Armor Up pickup.
7. The Ram-Booster flag's effect in the Fun race (see
   MCR-13-CAR-COLLISION-RAM-BOOSTER.md).
8. REA could not analyse the binary (provider failures in section header), so
   all boundaries come from linear objdump listing.
9. Mine and rear deployment counts (decrement of `rear_remaining` on deploy)
   are not traced in this note.

## Round 37: prepared Armor Up, latch and positional cue

The pinned executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
In `FUN_0040fcd0` (RVA `0xfcd0`), instructions `0x41005e..0x41006e`
clear car byte `+0xa14` and copy maximum health `+0x904` to current health
`+0x908`. At `0x4100dc..0x4100f5`, the non-flag contact path pushes the
object's float Y and X before calling the sound enqueue routine.

Isolated Original run `mcr13-r37-armor-pickup-a` used model 0 on world 41.
The QA shim prepared health 20 at tick 490 and moved the car onto the first
live definition-9 object at tick 500; it did not write the latch or execute the
pickup handler. The read-only four-word trace reports `(max, health, latch)`
`(60, 60, 0)` at 489, `(60, 20, 1)` at 490–499, and `(60, 60, 0)` at 500.
Object slot 0 moved from `(-1.3699736595, -1.5205434561, 0)` at tick 499
to a replacement at `(3.5248730183, -5.4650344849, 0)` at 500. The enqueue
log records key 420 at the collected object's XY and key 423 at the replacement
XY, both at tick 500. The runner reports verified hooks, race entry, exit 0,
and restored profile. This is a damage- and position-prepared contact, not a
natural traversal.

The native `FunRefillWorld` now retains each collected object's identity and
position for the live cue callback. Previously native emitted repair and ammo
pickup cues without a position; the observed repair request is positional.
The asset-gated `fun-emp-missile-pair-local-asset` test restores the captured
object into a QA fixture, uses the original tick-500 car position and model
collision parameters, and checks contact, consumption, health 20 to 60,
latch clearing and positional key 420. It does not reproduce the original's
replacement placement or prove audible mixing. Mixed simultaneous collection
and replacement ordering remain unverified. The Ammo Up position follows the
same static dispatch; a new original ammo contact has not yet been captured.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r37-armor-pickup-a \
  --buy none --model 0 --world 41 --rear-trace --special-trace --audio-trace \
  --shim FUN_PREPARE_ARMOR_LOW_HEALTH=1 --shim FUN_PREPARE_REFILL=4 \
  --shim FUN_ARMOR_PICKUP_TRACE=1 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --end-tick 620 --timeout 360 --iso /mnt/asphalt
ctest --preset core --output-on-failure -R '^(combat-cues|fun-low-health-latch|fun-emp-missile-pair-local-asset)$'
```

The ignored `fun_armor_pickup.bin` SHA-256 is
`156f820d0524b2626853398425d22e5556fab48c3e62fd7e3598e8bbb9298964`;
`fun_rear_objects.bin` is `3c9f01ee1e2e6c2844e64f40b026f64eedf9268af46a706c80d3b680beff5389`;
`audio_events.txt` is `9f895c01594d404f8d1278df9d0a72ac61c6ae542f6a05f436b02e85313aaa29`.

## Round 38: purchased Laser and prepared Ammo Up contact

On the pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_0040fcd0` (RVA `0xfcd0`) dispatches definition 10 at `0x410003` to
`FUN_0040ed20` (RVA `0xed20`), which stores the front slot factor multiplied
by its capacity at `0x40ed41..0x40ed5a`. The shared non-flag sound call at
`0x4100dc..0x4100f5` passes the object's XY.

Isolated run `mcr13-r38-ammo-pickup-a` bought a level-one Laser for model 0
on world 41 and fired the purchased round with the original input path. At
post-update tick 504 the slot changed from factor/capacity/remaining `1/1/1`
to `1/1/0`. At tick 650 the QA shim moved only the car XYZ onto the first
live definition-10 object; the original contact changed the slot to `1/1/1`.
Slot 11's object moved from `(4.8556947708, -6.9294714928, 0.01)` at tick
649 to replacement `(-3.2938578129, 4.2582178116, 0.01)` at 650. The audio
trace logs Laser fire key 398 at 504, Ammo Up key 419 at the collected XY at
650 and spawn key 423 at the replacement XY at 650. The runner reported race
entry, verified hooks, exit 0 and profile restoration. The pickup contact is
position-prepared; it is not a natural drive-over.

The asset-gated `fun-emp-missile-pair-local-asset` test fires a level-one Laser
through `CombatScenario`, then prepares a `FunRefillWorld` fixture from the
captured pickup and original post-update car position. Native collection
consumes the item, restores the fired round and emits key 419 at the captured
XY. The test compares those sampled effects, not the original motion into the
pickup, simultaneous equipment refills or the replacement location. Audible
mixing is not compared. The old natural Ammo Up raw capture remains absent.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r38-ammo-pickup-a \
  --buy weapon:1 --model 0 --world 41 --p0-key 500:506:0x40 --rear-trace --audio-trace \
  --shim FUN_REAR_TRACE_END=700 --shim FUN_PREPARE_REFILL=3 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --end-tick 720 --timeout 360 --iso /mnt/asphalt
ctest --preset core --output-on-failure -R '^fun-emp-missile-pair-local-asset$'
```

The ignored `fun_refill.bin` SHA-256 is
`45028092634d251f2128d7182fa8ae6c9e433d2fe5cea5dd0ef6410b07c7aa2a`;
`fun_rear_objects.bin` is `52e7bae6ef6035c669773483380bdce5ebad7ca07551632bd553324a47cc70c2`;
`audio_events.txt` is `436482a72e6af54da15b44a939cec281e206af382cf42ae91665573fa3b30d92`.

### Rear and Nitro Ammo Up replenishment (`mcr13-r214-ammo-rear-a`, `mcr13-r214-ammo-nitro-a`, 2026-12-11)

- **Rear slot (`mcr13-r214-ammo-rear-a`):** model 4 purchased `defense:1` (Standard mine, `1*1`), dropped it at tick 504 (`rear_rem: 1 -> 0`, `id=408`), and contacted prepared Ammo Up at tick 650: `rear_rem` restored `0 -> 1` with `id=419` (`0x4100f5`) and replacement `id=423` (`0x423047`).
- **Extra slot (`mcr13-r214-ammo-nitro-a`):** model 4 purchased `special:4` (Nitro, `cap=1`), activated it at tick 504 (`rem: 1 -> 0`, `timer=168`), and contacted prepared Ammo Up at tick 650: `rem` restored `0 -> 1` while active (`timer=22`) with `id=419` and replacement `id=423`.
- **EMP-disabled pickup (`mcr13-r216-emp-pickup-a`):** model 0 purchased `weapon:1` (Laser, `1 -> 0` at 504), was EMP-hit by P1 (`weapon:6`, `emp_counter=360` ticks 527..729), and contacted prepared Ammo Up at tick 650 while EMP-disabled: `rem` restored `0 -> 1` (`id=419`, `id=423`), confirming `FUN_0040cf60` (`0x40cf60`) does not block EMP-disabled cars, matching native `original_object_contact`.
- **Destroyed-car pickup refusal (`mcr13-r217-destroyed-pickup-a`):** model 0 purchased `weapon:1` (`1 -> 0` at 504), was destroyed by P1 (`weapon:7` Swarmer, `20 -> -20` at tick 612), and was moved onto prepared Ammo Up at tick 650 while inactive: `rem` stayed `0` with zero `419`/`423` audio events, confirming `FUN_0040cf60` (`0x40cf60`) refuses inactive cars, matching `original_object_contact` (`require_active = true`).
- **Active Armor slot (`mcr13-r226-ammo-armor-b`):** static disassembly of `FUN_0040ed20` (`0x40ed54..0x40ed60`) copies `BYTE PTR [ecx+0xb09]` (Active Armor installed) into `BYTE PTR [ecx+0xb8c]` (protection charge). In `mcr13-r226-ammo-armor-b` (world 41, model 4 P0 with `weapon:3` Missile (ID 3) vs model 4 P1 with `special:2` Active Armor), P0's Missile struck P1 at tick 529 (`id=416` at `0x0040ef4c`, P1 health stayed `100`, `b09=1`, `b8c: 1 -> 0`), and prepared Ammo Up contact (`FUN_PREPARE_REFILL=3`, `FUN_PREPARE_REFILL_CAR=1`) at tick 650 restored P1 `b8c: 0 -> 1` with `id=419` (`0x004100f5`) and replacement `id=423` (`0x00423047`).
- The R226 [contact replay](MCR-13-DAMAGE-HANDLING-EFFECTS.md) compares 202 ticks. P1 moves to the recorded pickup at 650 and the shared contact pass consumes it. The charge comes from purchased capacity. The replay omits replacement placement.
- All three match `refill_fun_equipment` (`state.rear_remaining = state.rear_factor * state.rear_multiplier`, `state.extra_remaining = state.extra_capacity`, `state.special_remaining = state.special_capacity`).

## Round 71: participant-aware pickup placement

**Static observation:** on canonical executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, initial placement `FUN_00421920` (RVA `0x21920`) iterates the participant count at `0x421c90..0x421ccf`, passing each car to `FUN_0040d7c0` with radius 1.0. Replacement `FUN_00422e00` (RVA `0x22e00`) does the same at `0x422f6b..0x422fa8` with radius 0.4; `0x422faa..0x422fb0` retries if any participant was near. Neither loop filters active status, and the called predicate at `0x40d7c0..0x40d846` reads position without an active-state check. These instructions establish the participant set for the proximity checks; they are not a runtime capture of a multiplayer pickup.

**Native change:** initial and replacement placement in the live Fun loop now pass positions of the owner, all QA stationary participants, and all hosted participants to the existing placers. Previously they supplied only the owner, allowing a candidate occupied by another participant and causing the RNG stream to skip a retry. The `fun-low-health-latch` regression constructs a second participant on the first candidate and verifies that replacement uses the subsequent retry sequence. Existing single-car calls remain supported. The placement arithmetic and retry boundary are not newly verified against the Original, and pickup collection by hosted participants was not implemented in round 71; see round 72 below.

```sh
objdump -d -M intel --start-address=0x421c80 --stop-address=0x421cd1 original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x422f6b --stop-address=0x422fb6 original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x40d7c0 --stop-address=0x40d849 original/asphalt-duell/AsphaltDuell.exe
ctest --preset core -R '^fun-low-health-latch$' --output-on-failure
```

## Round 72: controlled-participant pickup collection

**Static observation:** `FUN_0040f900` (RVA `0xf900`) on the pinned executable loops participants at `0x40f919..0x40fa42`. For each participant it gathers eligible object records, invokes the contact predicate at `0x40f9f4`, and dispatches successful contacts at `0x40fa12`; the participant index advances at `0x40fa35`. Ammo Up and Armor Up dispatch their effect on that participant and deactivate the pickup in `FUN_0040fcd0` (RVA `0xfcd0`; `0x410003..0x410081`). This is an instruction-level observation, not an original multiplayer runtime trace.

**Native implementation:** `FunRefillWorld::collect` accepts ordered participants; the live Fun loop supplies the owner, QA stationary cars and hosted cars in ascending ID order. A consumed pickup is removed before later participants are considered, updates only the collector's equipment or health and low-health latch, and records the collector for local HUD banners. Pickup sounds and replacement accounting include all contacts. Native tests cover distinct Ammo Up and Armor Up contacts, contested ownership, and hosted specifications supplied out of ID order. Object traversal within a participant used vector order at this stage; round 74 below changes it. Interactions with other world-object kinds, original multi-car timing and live presentation have not been compared.

```sh
objdump -d -M intel --start-address=0x40f900 --stop-address=0x40fa48 original/asphalt-duell/AsphaltDuell.exe
ctest --preset core -R '^(fun-low-health-latch|fun-participant-combat)$' --output-on-failure
```

## Round 73: prepared second-participant Armor Up contact

**Observed:** isolated run `mcr13-r73-p1-armor-pickup-a` used the pinned executable and DAT on world 41 with two model-0 participants. The QA shim set participant 1's health to 20 at tick 490 and moved it onto the first active definition-9 object at tick 500, also writing health 20 immediately before that contact. The entry snapshot records that object at `(-2.783459186553955, 1.3376572132110596, 0)`. The post-update participant trace records P1 health 20 through tick 499 and 60 at tick 500; P0 stays at 60. Hooks were verified, the race was entered, the runner exited 0 and the profile was restored. This prepared contact does not demonstrate natural collection, contention, the original latch state, sounds, replacement placement, or complete gameplay equivalence.

**Native comparison:** the canonical-asset `fun-emp-missile-pair-local-asset` regression supplies the captured object and car positions to the ordered two-participant collection path; it records P1 as collector, restores P1 to 60, leaves P0 at 60, and removes the pickup. The native low-health latch also clears, but the original latch was not sampled here.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r73-p1-armor-pickup-a \
  --drivers 2 --buy none --model 0 --world 41 --shim FUN_PREPARE_REFILL=4 \
  --shim FUN_PREPARE_REFILL_CAR=1 --end-tick 620 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 480 --iso /mnt/asphalt
ctest --preset core -R '^fun-emp-missile-pair-local-asset$' --output-on-failure
```

Ignored SHA-256: participant state `ef6393ed2a57dd822528e6837b07d62cd83d7b51b706ecfa1026640511f00071`; race-entry object pool `3885fae0380090c035244daddde086193e144718eb1f885a45b2a905382e7b6a`; participant poses `dd638d7190f3123a41cfed3fc1ab0260b7a0dcba6e133a03b6a93ab9d5bcb30f`.

## Round 74: pickup candidate window and bucket ordering

**Evidence:** the pinned executable's shared `FUN_0040f900` (RVA `0xf900`) gathers each participant's candidate buckets in ascending order at `0x40f989..0x40f9c2` and traverses each bucket's head-linked objects; `FUN_0040f630` inserts an object at the bucket head at `0x40f8a1..0x40f8c9`. Rounds 54–58 and 62 in [rear pool evidence](MCR-13-REAR-POOL-LIMITS.md#10-rear-bucket-traversal-and-owner-separation-window-rounds-5457) directly observe this ordering and candidate-window behavior for prepared mines, not pickups.

**Native change:** the pickup pass now shares the rear pass's candidate-window and bucket-index helpers, dispatching lower buckets first and newer pickups first within a bucket. A synthetic test checks both ordering rules, and the existing captured Armor Up and Ammo Up tests pass after the teleported-car fixture invalidates stale wheel anchors. The shared helpers preserve their existing fallback and out-of-world limitations. Pickups, rear objects, and flags still live in separate native collections, so their mutual order and shared pool capacity remain unverified and are not claimed to match the original shared object pass. There is no new original pickup ordering capture.

```sh
ctest --preset core -R '^(fun-low-health-latch|fun-rear-contact|fun-emp-missile-pair-local-asset|fun-participant-combat)$' --output-on-failure
```
