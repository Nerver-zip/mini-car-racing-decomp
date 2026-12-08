---
title: "MCR-13 damage, Active armor, Armor Up, oil/glue and EMP static decode"
summary: "Static x86 decode of the damage routine FUN_0040ef00, its callers, the Active-armor window, the EMP effect FUN_0040e5a0, the oil/glue/type-2 hazard handlers and their physics consumers, the Armor Up pickup and the low-health latch, with the native divergences found and their fix status. Pinned AsphaltDuell.exe; no runtime capture."
category: evidence
status: current
tags:
  - evidence
  - combat
  - damage
  - armor
  - emp
  - oil
  - glue
  - mcr-13
---

# MCR-13 damage handling, Active armor, Armor Up, oil/glue and EMP

Pinned `AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, checked
before any read. Addresses are virtual (image base `0x400000`). Disassembly came
from `objdump -d -Mintel` on the pinned file; REA was not used. No Wine or GUI
run was made (static analysis only).

Labels: **observed** = read in the pinned x86; **inferred** = reasoned from
observed code; **unverified** = not established by a runtime capture.

Reproduce a listing:

```bash
objdump -d -Mintel --start-address=0x40ef00 --stop-address=0x40f010 \
  original/asphalt-duell/AsphaltDuell.exe
```

## Summary

- **Observed:** `FUN_0040ef00` is the single damage entry point for the Fun
  vehicle. The Active-armor window `15 < amount < 1000` is strict on both ends.
  A blocked hit clears the armor byte `+0xb8c`, plays sound 416 at the car
  position and returns before any state write. Consumption is one charge per
  blocked hit; the charge is a boolean byte, not a counter.
- **Observed:** the damage callers in the pinned image are 1 (environment,
  source -1), 2 (theme-9 lava), 20 (type-2 hazard), 30/40/10 (standard, cluster
  and EMP mine), the collision impulse `trunc(10*J+0.5)`, the barrier impact,
  the projectile table value, the 1,000,000 countdown penalty and the 1,000,000
  Fun start-line kill (source -1). Only the window `16..999` is armor-blockable,
  so lava, EMP-mine damage (10) and the countdown are never blocked by armor.
- **Observed:** the EMP effect `FUN_0040e5a0` is called after the damage routine
  for the EMP mine and the EMP-missile. It performs its own armor check; when
  armor is present the armor is consumed, the EMP is blocked and the EMP
  activation is skipped. The EMP timer is **renewed** to 360 (assignment, not
  addition) and the return value is "the mask was previously zero".
- **Observed:** the oil timer `+0x878` is renewed to 180 on contact, slide mode
  (`+0x8b4 = 0`) is forced while it is positive, and it counts down once per
  physics tick. The glue flag `+0x7a6` affects **only** the per-tick speed loss
  (`+= 2*v^5`); no other reader of `+0x7a6` exists in the pinned image, so glue
  has no direct grip or steering effect in the original.
- **Observed:** Armor Up (`FUN_00410034`) sets health to the upgraded maximum
  `+0x904` unconditionally (no check against the current health), clears the
  low-health latch `+0xa14` and consumes the object.
- **Observed:** the barrier impact `FUN_00409650` attributes its damage to the
  last hit source `+0xa0c` while `+0xb0c > 0` (a 40-tick window set by every
  accepted hit), otherwise to the car's own index `+0xaa4`. The self-damage
  penalty latch `+0x9ec` is set only when the resulting health is negative
  **and** the source is the car itself. The native port ignored this window.
- **Observed:** the false-start countdown penalty `FUN_00420fb0` is a
  self-sourced `FUN_0040ef00(1000000)`, so it sets the latch like any other
  self-damage. The native `TimeTrialSession::apply_damage` did not.

## FUN_0040ef00 damage routine (observed)

Arguments (`__thiscall`, ecx = car, two stack arguments): `amount` (last push,
`[esp+4]` at entry) and `source` (`[esp+8]`).

Shield path, taken when `[+0xb8c] != 0` and `15 < amount < 1000`:

| Step | Effect |
| --- | --- |
| 1 | Positional sound 416 at `(float [+0x700], float [+0x6f8])`, instance `[+0xa6c]` (`0x40ef4c`, call `0x443e10`). |
| 2 | `[+0xb8c] = 0` (`0x40ef51`). |
| 3 | Returns `al = 0`. |

Nothing else is written on this path: no health change, no `+0xa0c`, no
`+0xb0c`, no latch `+0x9ec`, no `+0xb90`.

Damage path, otherwise (`0x40ef5e..0x40efc4`):

| Address | Write |
| --- | --- |
| `0x40ef6a` | `[+0xb90] = amount` (write-only; no reader found in the image) |
| `0x40ef77` | `[+0x908] -= amount` (health) |
| `0x40ef8d` | `[+0xa0c] = source` (last hit cause) |
| `0x40ef93` | `[+0xb0c] = (+0x8b8 + sign) / 3 = 40` (recent-hit window, see below) |
| `0x40ef99` | call `FUN_0040c840`: returns `health < 0` after the write |
| `0x40efaa` | if destroyed and `source == [+0xaa4]`: `[+0x9ec] = 1` |
| `0x40efb8` | otherwise `[+0x9ec] = 0` |

Return value `al = 1` on this path.

`+0x8b8` is the constant 120 (update rate, see `FUN_0040d380`). The `+0xb0c`
value is `120/3 = 40`. The `+0xb0c` store is computed through the signed
division-by-3 magic `0x55555556`; for the positive constant 120 the rounding
term is zero.

Readers and writers of the unmodelled fields (observed, complete over the
pinned image; byte-scan of `[reg+off]` forms):

| Field | Writers | Readers |
| --- | --- | --- |
| `+0xa0c` (last cause) | `0x40ef8d`, `0x40a62b` (fall-off-map kill, source = self), `0x40ab62` (respawn, `-1`), `0x407d8f` (init) | `0x409d05` (barrier source), `0x4048eb` (`FUN_004048d0`, kill-credit path of another car) |
| `+0xb0c` (window) | `0x40ef93`, decremented every tick in `FUN_00408470` (`0x408491..0x408497`, before the alive branch), `0x40d74b` (reset) | `0x409cfb` (barrier only) |
| `+0xb90` | `0x40ef6a`, `0x4080cc` | none |

## Damage callers (observed, complete list of 11 `call FUN_0040ef00` sites)

| Call site | Function | Amount | Source | Armor-blockable |
| --- | --- | --- | --- | --- |
| `0x40428a` | `FUN_00403df0` | 1 | -1 | no (1 <= 15) |
| `0x408901` | `FUN_00408590` (theme-9 lava) | 2 | self `+0xaa4` | no |
| `0x409d24` | `FUN_00409650` (barrier impact) | `trunc` of a speed term | `+0xa0c` if `+0xb0c > 0`, else self | yes, when in 16..999 |
| `0x40e3ca` | `FUN_0040d9b0` (car-to-car) | `trunc(10*J+0.5)` | other `+0xaa4` | yes, when in 16..999 |
| `0x40e566` | `FUN_0040e550` (type-2 hazard, kind 12) | 20 | self | yes |
| `0x40fd23` | `FUN_0040fcd0` kind 0 (standard mine) | 30 | deployer | yes |
| `0x40fe50` | `FUN_0040fcd0` kind 2 (cluster) | 40 | deployer | yes |
| `0x40ff17` | `FUN_0040fcd0` kind 1 (EMP mine) | 10 | deployer | no (10 <= 15) |
| `0x41197f` | `FUN_004117c0` (shot dispatcher) | table `[mgr+7*id*8+0xc]` | shot owner byte `[edi-1]` | yes |
| `0x4210fd` | `FUN_00420fb0` (countdown, pre-green) | 1,000,000 | participant index (self) | no |
| `0x448182` | `FUN_004480e0` (kill with source -1) | 1,000,000 | -1 | no |

The table value at `0x41197f` is not decoded here; the native projectile
damage values are inherited from the existing front-world tables and are
**unverified** against the original initialiser.

Note on call 0x409d24: the source is selected at `0x409cfb..0x409d05`. The
`ebp` register is loaded with `[+0xaa4]` at `0x4099de` on the linear path that
reaches it (**inferred** from the straight-line flow; no other write to `ebp`
precedes it).

## Active-armor consumption rules (observed)

- The armor flag `+0xb8c` is written from `+0xb09` by `FUN_0040ed20`
  (`0x40ed60`) and cleared by `FUN_0040d380` (destruction) and by the blocked
  paths `0x40ef51`, `0x40e656`.
- The window is strict: `amount == 15` and `amount == 1000` both pass through.
- Armor blocks only `FUN_0040ef00` damage in 16..999. Per source:
  - standard mine (30), cluster (40), type-2 hazard (20), collision
    `trunc(10*J+0.5)` when in range, projectile table values in range: consumed.
  - EMP mine and EMP-missile (10): `FUN_0040ef00` never blocks them, so the
    damage is always applied; the armor is consumed by the **second** check in
    `FUN_0040e5a0` instead (see EMP below).
  - lava (2), countdown (1,000,000), environment (1), fall-off-map (sets health
    to -1 directly, `0x40a61b`): never blocked.
- A blocked hit clears no latch and writes no `+0xa0c` or `+0xb0c`.
  The type-2 hazard still arms its 24-tick cooldown when armor blocks its 20
  damage, because `FUN_0040e550` ignores the return value of `FUN_0040ef00`
  (observed, `0x40e56b` onwards).

### Runtime observation: Active armor absorbing a hit (MCR-13 round 7, 2026-12-08)

Run `mcr13-t-armor-missile-a` (`fun_purchase_contact_run.py --buy weapon:3 --model 0`, standoff
pose of `mcr13-standoff-emp-d`, shim `FUN_PREPARE_ACTIVE_ARMOR=1`, `FUN_PREPARE_FRONT_TICK=600`,
`FUN_DUEL_SPECIAL_TRACE=1`). Classes: the Missile round is purchased (P0); the armor state of P1 is
**prepared** at tick 499 (`+0xb09 = 1`, `+0xb8c = 1`, the purchased values of
`mcr13-special-armor-m2-a`); P1 is parked. The second Missile round is prepared at tick 600 (P0
ammunition 0 to 1), an initial-condition write like the other preparation keys.

Observed (`fun_duel_special.bin`, `fun_duel_emp.bin`, `fun_refill.bin`):

| Tick | Event | P1 health | P1 `+0xb8c` | P1 `+0xb09` | P1 `+0xa0c` | P1 `+0xb0c` |
| --- | --- | --- | --- | --- | --- | --- |
| 499 | armor prepared | 60 | 0 to 1 | 0 to 1 | -1 | unchanged |
| 504 | P0 front press; ammunition 1 to 0 | 60 | 1 | 1 | -1 | unchanged |
| 531 | Missile 1 hits P1 and is absorbed | 60 | 1 to 0 | 1 | -1 (not written) | not written |
| 600 | second round prepared; P0 ammunition 0 to 1 | 60 | 0 | 1 | -1 | not written |
| 651 | Missile 2 lands | 60 to 20 (damage 40) | 0 | 1 | 0 (P0 source) | 40 |

- The blocked hit writes no `+0xa0c` and no `+0xb0c`, as the rule above says. `+0xb09` is not
  cleared by the block; only the charge `+0xb8c` is spent.
- The accepted hit writes the source (`+0xa0c = 0`) and the 40-tick window (`+0xb0c = 40`, then
  decremented each tick).
- Native (`fun_pair_compare.py`, `special` block): P1 protection 1 to 0 at 531 and health 60 to
  20 at 651, identical on 402 ticks; P0 identical; projectile slots within 4.7e-9.
- Native model: `apply_fun_projectile_damage` spends `special_remaining` and returns before the
  health change; the native state has no separate `+0xb09` field (it is the purchase flag and is
  not read after the garage). `+0xb09` is therefore not compared, only the charge and health.

## EMP effect `FUN_0040e5a0` (observed)

`__thiscall`, no stack arguments.

1. Index: `x = (double [+0x750] * 687.0 + double [+0x740]) * 65536.0`; the
   truncated `int` is masked to 16 bits, divided by 65536 and multiplied by
   3.9999 (`0x40e5f9..0x40e607`). The constants were read from `.rdata`:
   `0x45c3b8 = 687.0`, `0x45c3b0 = 65536.0`, `0x45c3d0 = 65536.0f`,
   `0x45c598 = 3.9999f`. The index is `ftol` of that product, so `0..3`.
2. Timer value: stack slots `[esp+8..0x18] = 3*120 = 360`, so every index gets
   360.
3. Protection check (`0x40e612..0x40e65d`): if `[+0xb8c] != 0`, play sound 416,
   clear `[+0xb8c]`, return 0. The mask and timer are **not** written.
4. Otherwise (`0x40e664..0x40e68e`): `[+0xa20 + 4*idx] = 360` (assignment),
   `[+0xa1c] |= 1 << idx`, return `al = (old mask == 0)`.

Physics consumers (observed):

- Mask consumed at the start of the physics step (`0x4085c2..0x408618`):
  bit 0 zeroes throttle, bit 1 negates throttle, bit 2 negates steering, bit 3
  forces steering to -1. The native `FunEmpState::apply_controls` matches this
  order.
- Decrement at the tail of `FUN_00408590` (`0x409600..0x40963f`): for each set
  bit, if the timer is greater than 0 it decrements, otherwise the bit is
  cleared. This matches `FunEmpState::tick()`. Effect duration is therefore 361
  control ticks after the activating tick.

### Order for the EMP mine and EMP-missile (observed)

- EMP mine (kind 1, `0x40fef2..0x40ffc4`): `FUN_0040ef00(10, deployer)` runs
  first and always returns 1. Then the object is consumed regardless of the
  result (`0x40ffc4`). The second check `FUN_0040e5a0` (`0x40ff8e`) decides
  whether the effect and the follow-up sound run.
- EMP-missile (ID 6): `FUN_004117c0` calls `FUN_0040ef00(def, owner)` first
  (`0x41197f`). Only when that returns 1 does it call `FUN_00412650`, whose ID 6
  case calls `FUN_0040e5a0` (`0x412807`). A blocked missile skips the whole
  weapon-specific block (`0x411986: je 0x4119af`).

The EMP shield ordering is therefore: damage gate, then armor (EMP), never the
reverse. The native front-world and mine code implements this ordering.

## Oil (kind 10, `0x40fd60..0x40fd9c`) (observed)

- Writes `+0x878 = (3*120 - sign)/2 = 180` (`0x40fd86..0x40fd88`), renewing it
  (not additive).
- Reads `+0x87c` (the previous-tick timer, copied at `0x409548..0x409562`);
  the oil sound plays only when it is zero (`0x40fd96`).
- Persistent: no object consumption.

Physics consumers in `FUN_00408590` (observed):

- `0x408750..0x40876a`: while `+0x878 > 0`, decrement it and set `+0x8b4 = 0`
  (slide mode, no grip).
- `0x408770..0x408803`: `f = (2*timer) / 180`; `+0x880 = min(f, 1.0)` where the
  constants are `0x45c400 = 4.0` and `0x45c408 = 1.0`; `+0x860 = +0x868 /
  (4*f + 1) * [edi+4]`. This is the lateral threshold shrink.
- `0x408c28..0x408c8a`: grounded (`+0x7a5 != 0`) and not oiled: the term is
  `(k*s^3 + [+0x858]) / 120`. Oiled or airborne (`0x408c62` branch): `k*s^3 /
  1.3 / 120` (`0x45c438 = 1.3`), with no `+0x858` term. `s = +0x730`.

Consequence: oil does **not** read the tire upgrade directly. Tire level enters
only through the existing grip constants `+0x850/+0x858/+0x868`, which the
native already uses through `params.max_lat_accel` and `surface.traction_factor`.
**inferred** for the claim that no separate tire term exists.

Spin: the `+0x888` spin flag comes from the type-5 hazard (kind 13 handler
`0x4100ba` calls `FUN_0040efd0`), not from oil. Its steering kick is `+0x88c`.
The theme-9 off-road block arms `+0x890` and `+0x88c` from a velocity-derived
byte `u`; this is already in the native port.

## Glue (kind 11, `0x40fda1..0x40fdd0`) (observed)

- Sets `+0x7a6 = 1` (`0x40fdc3`), which is the only write other than the
  per-tick clear at `0x4095c7`.
- Reads `+0x7a7` (previous-tick copy, written at `0x40955a`); the glue sound plays
  only when it is zero (`0x40fdc1..0x40fdca`).
- Persistent: no consumption.

Physics consumers: only `0x408c8e..0x408cd9` reads `+0x7a6`
(`cmp [+0x7a6], bl`). When set, `v = +0x730` (magnitude, before the full-grip
branch) and `+= 2*v^5` is added to the velocity-loss accumulator, without the
`1/120` scale. No other instruction reads `+0x7a6`, so glue has **no** grip,
steering or tire effect in the pinned original. This supports the native
`glue_active` handling in `dv_loss` and the absence of any grip change in
`step_original_vehicle`.

## Type-2 hazard (kind 12, `FUN_0040e550`, `0x40e550..0x40e590`) (observed)

- If `+0x7a8 == 0`: `FUN_0040ef00(20, self)` (result ignored), then
  `+0x7a8 = 120/5 = 24`.
- Returns `al = (+0x7ac == 0)`; the caller plays the hazard sound only then
  (`0x40fdf5`). Nothing is consumed.
- `+0x7a8` decrements once per tick (`0x409554..0x409571`); `+0x7ac` is the
  pre-decrement copy.

## Armor Up pickup (`FUN_00410034..0x410081`) (observed)

- Calls the banner event 4 (`0x410053`).
- `[+0xa14] = 0` (`0x41005e`), the low-health latch.
- `[+0x908] = [+0x904]` (`0x410068..0x41006e`): health becomes the upgraded
  maximum. No comparison with the current health.
- Consumes the object (`[obj+0x10] = -1`, `0x410074`), increments the pickup
  counter `[mgr+0x58d8]` (`0x41007b`), then jumps to the common sound tail.
- `+0x904` is set at init to `(armor_units) * 20` (`0x407dee`) and
  `(armor_upgrade_level) * 20` is added by `FUN_0040d440` (`0x40d636..0x40d649`).
  The native `max_health = (armor_units + armor_upgrade_level) * 20`
  (`original_physics.cpp:697`) matches.

Low-health latch `+0xa14` (observed):

- Set to 1 when the car is alive, health `< 30` (`0x1e`) and the latch is 0
  (`0x40b7ef..0x40b802`). Resets `+0x444` to 0 on set.
- Cleared with `+0x444 = 0` and `+0xb30 = 0` when the car is dead (`[+0x795]
  == 0`, `0x40b4ae..0x40b4c8`), by the Armor Up pickup, and on respawn
  (`0x40ab56`, `FUN_0040ab00`).
- Readers: `0x40b6a5..0x40b6ad` (the latch gates a branch in `FUN_0040b460`).
  The consequence of that branch (`+0x2ec` counter, `+0xb30`, `+0x444`) is
  presentation-side; the cue identity is **unverified**.

## Native comparison and status

| Item | Original (observed) | Native before this change | Status |
| --- | --- | --- | --- |
| Active-armor window and single charge | `15 < d < 1000`, boolean `+0xb8c` | `apply_fun_projectile_damage`, same window and flag | matches |
| Damage writes `+0xa0c`, `+0xb0c`, `+0xb90` | written on every accepted hit | not written | `+0xa0c`/`+0xb0c` fixed (D1); `+0xb90` write-only, not modelled |
| Barrier impact source | last source within 40 ticks, else self | always self | D1, fixed |
| Self-damage latch | `health < 0 && source == self`, cleared otherwise | `health < 0 && source == self` for projectiles and mines; barrier and hazard lambdas used `health < 0` without the source test | D1, fixed |
| Countdown 1,000,000 self-damage | sets the latch | `TimeTrialSession::apply_damage` only subtracted | D2, fixed |
| EMP mine and EMP-missile ordering | damage, then armor/EMP | same | matches |
| EMP renewal to 360 | assignment | `activate` assigns | matches |
| EMP tick and controls | consume then decrement | `apply_controls`, `tick` | matches (order within a tick inferred, see below) |
| Oil timer 180, slide, alpha | `+0x878 = 180`, `min(2t/180, 1)` | `recovery_timer`, `recovery_alpha` | matches |
| Oil sound gate | previous timer `+0x87c` | `recovery_before_hazards` | matches |
| Glue speed loss `2*v^5` | `+0x7a6` only | `glue_active` into `dv_loss` | matches |
| Glue grip or steering effect | none | none | matches |
| Type-2 hazard 20 damage and 24-tick cooldown | armed even when blocked | `self_damage(20)`, cooldown set regardless | matches |
| Type-2 hazard sound | played when previous cooldown is 0 | not emitted | D3 (audio, not changed) |
| Armor Up health | `= +0x904` unconditional | `current_health = max_health` | matches |
| Low-health latch `+0xa14` | set at health < 30, cleared on death, pickup, respawn | not modelled | D4 (presentation, not changed) |
| Fall-off-map | health -1, source self, latch cleared | "below-heightfield destruction clears it" | matches |

Divergences found:

- **D1 (barrier attribution window and latch source).** Native barrier and
  hazard self-damage always set the latch from health alone and did not track
  the last hit source. In the original, a barrier impact within 40 ticks of a
  hit by another participant is attributed to that participant and does not set
  the latch.
- **D2 (countdown self-damage latch).** The original sets the latch for the
  1,000,000 start-line penalty (self source); native did not.
- **D3 (type-2 hazard sound).** The original plays a hazard sound on contact
  when the previous-tick cooldown is zero; native plays none. Audio only.
- **D4 (low-health latch).** Not modelled. Cue identity unverified.

## Fix status

- **D1 fixed.** `record_fun_damage_penalty` (`include/mcr/simulation/fun_damage.hpp`)
  now stores the hit source in `fun_last_damage_source` and opens the 40-tick
  window `fun_recent_damage_ticks` on every accepted hit, matching `+0xa0c` and
  `+0xb0c`. The window decrements once per tick at the start of
  `step_original_vehicle`, before the barrier pass (the order of
  `FUN_00408470` and `FUN_00409650`). The barrier impact uses
  `fun_barrier_damage_source` (last source inside the window, otherwise
  `fun_self_index`, the native `+0xaa4`). The latch is set only for self-source
  lethal damage. Self-sourced environmental hits (lava, type-2 hazard) call the
  same helper with the car's own index. Solo play is unchanged except after a
  non-self source, which solo play does not produce. Test:
  `fun-damage-effects` (`tests/fun_damage_effects_test.cpp`).
- **D2 fixed.** `TimeTrialSession::update_countdown` now calls
  `record_fun_damage_penalty` after the 1,000,000 start-line damage, with the
  car's own index as the source, as `FUN_00420fb0` does. The countdown path
  itself has no new test; its effect is exercised by the existing Time Trial
  and Fun session tests.
- `fun_self_index` is set to the participant ID in `production_participant`
  (`combat_scenario.cpp`) and in the stationary fixture participants
  (`fun_qa_stationary_participants.hpp`).
- **D3 not changed.** The type-2 hazard sound needs the definition-row sound ID,
  which the native does not read; audio only.
- **D4 not changed.** The low-health latch cue is presentation-side and its
  consumer is unidentified.

## Limitations and unverified items

- No runtime capture was made for any item above. Every "matches" entry is a
  static comparison.
- `FUN_00403df0` (1 damage, source -1) and `FUN_004480e0` (1,000,000, source
  -1) are not identified by name in the curated map.
- The projectile table value at `0x41197f` is read from `[mgr+7*id*8+0xc]`;
  its initialiser is not traced.
- The order of the per-tick decrement of `+0xb0c` (inside `FUN_00408470`) and
  the barrier pass inside the physics step is taken from the linear flow; the
  one-tick edge is **inferred**.
- The native `+0xb90` (last damage amount) is not modelled. It has no reader in
  the pinned image.
- `+0x444`, `+0xb30`, `+0x2ec` (low-health latch consumers) are presentation or
  unidentified.
