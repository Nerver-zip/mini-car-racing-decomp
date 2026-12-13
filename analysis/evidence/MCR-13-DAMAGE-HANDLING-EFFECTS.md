---
title: "MCR-13 damage, Active armor, Armor Up, oil/glue and EMP static decode"
summary: "Static x86 decode of the damage routine FUN_0040ef00, its callers, the Active-armor window, the EMP effect FUN_0040e5a0, the oil/glue/type-2 hazard handlers and their physics consumers, the Armor Up pickup and the low-health latch, with the native divergences found and their fix status. Includes prepared world-41 replays of last-hit attribution, respawn and Deathmatch penalties."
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

Readers and writers of the damage fields (observed, complete over the
pinned image; byte-scan of `[reg+off]` forms):

| Field | Writers | Readers |
| --- | --- | --- |
| `+0xa0c` (last cause) | `0x40ef8d`, `0x40a62b` (fall-off-map kill, source = self), `0x40ab62` (respawn, `-1`), `0x407d8f` (init) | `0x409d05` (barrier source), `0x4048eb` (`FUN_004048d0`, kill-credit path of another car) |
| `+0xb0c` (window) | `0x40ef93`, decremented every tick in `FUN_00408470` (`0x40847e..0x408497`, before the alive branch), `0x40d74b` (reset) | `0x409cfb` (barrier only) |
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

- **Visual (observed, 2026-12-11):** a blocked hit draws nothing. The caller `FUN_004117c0` skips the vehicle-hit
  impact (`0x411984: je 0x4119af`), and the protected and unprotected Missile captures differ by exactly that
  explosion at tick 531 (`MCR-13-SPECIAL-VISUAL.md`, Active armor section). The protected branch of `FUN_0040ef00`
  has no HUD or scene call.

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
  `+0xb0c`. The signed clock advances once in `FunVehicleLifecycle::pre_step`
  before the active check, including stationary and destroyed participants.
  Standalone `step_original_vehicle` advances it before motion. The barrier impact uses
  `fun_barrier_damage_source` (last source inside the window, otherwise
  `fun_self_index`, the native `+0xaa4`). The latch is set only for self-source
  lethal damage. Self-sourced environmental hits (lava, type-2 hazard) call the
  same helper with the car's own index. Solo play is unchanged except after a
  non-self source, which solo play does not produce. Test:
  `fun-damage-effects` (`tests/fun/fun_damage_effects_test.cpp`).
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

- The initial decode table records static comparisons. The runtime tests below
  cover only the listed encounters.
- `FUN_00403df0` (1 damage, source -1) and `FUN_004480e0` (1,000,000, source
  -1) are not identified by name in the curated map.
- The projectile table value at `0x41197f` is read from `[mgr+7*id*8+0xc]`;
  its initialiser is not traced.
- No barrier strike was captured exactly at the 40-tick cutoff. The signed
  comparison and its timing follow the instructions and the sampled clock.
- The native `+0xb90` (last damage amount) is not modelled. It has no reader in
  the pinned image.
- `+0x444`, `+0xb30`, `+0x2ec` (low-health latch consumers) are presentation or
  unidentified.

## Round 39: prepared Active Armor against a purchased standard mine

The pinned executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The standard-mine branch in `FUN_0040fcd0` (RVA `0xfcd0`) calls
`FUN_0040ef00` (RVA `0xef00`) with damage 30 at `0x40fd23`; the damage
handler's protection branch requests key 416 at `0x40ef4c` and consumes the
charge. In isolated run `mcr13-r39-armored-mine-a`, model-4 P0 bought a
standard mine and dropped it while a scripted model-0 P1 drove into it. The
shim prepared P0's lane pose and P1's Active Armor bytes at tick 499; the
original handled placement, contact, damage and removal. This is a prepared
protection state, not a P1 garage purchase or natural encounter.

**Observed:** P1's protection byte `+0xb8c` changed 1 to 0 at tick 600; health
stayed 60, `+0xa0c` remained -1, and the mine was removed. The original
requested shield key 416 at P1's float XY `(4.8526463509, -1.3025826216)` at
600. No explosion key was enqueued for this blocked hit. The original runner
reported race entry, verified hooks, exit 0 and profile restoration.

**Native comparison:** over 142 paired rows, health and protection match
exactly for both participants; maximum XY or planar-velocity difference is
`1.20e-9`, and the rear-object sets match with maximum position difference
`4.1e-9` at tolerance `2e-5`. The asset-gated `fun-rear-pair-local-asset`
regression also checks the shield-block position stored by native; it does not
prove live playback of the P1 cue. Other mine configurations, purchased P1
armor, collision damage and sound mixing remain open.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r39-armored-mine-a \
  --buy defense:1 --model 4 --world 41 --pose-um 4852646,-1200000,0,1570796,0,1000000 \
  --p0-key 500:506:0x85 --p0-key 507:545:0x05 --p1-key 500:600:0x01 \
  --rear-trace --special-trace --audio-trace --shim FUN_PREPARE_ACTIVE_ARMOR=1 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --end-tick 650 --timeout 360 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r39-pair \
  analysis/qa_harness/fun_pair_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r39-armored-mine-a --native-bin /tmp/mcr-r39-pair \
  --model0 4 --model1 0 --weapon 0 --rounds 0 --fire-tick 504 --hold-until 504 \
  --end-tick 640 --rear-id 0 --pose-at
```

Ignored trace SHA-256 values: `fun_duel_special.bin`
`95fd40c707723dfde800508fed7d56aa1f1f09b440db5a28d85ae31b39835a73`,
`fun_rear_objects.bin` `c753fbd56dedd829017a85ed002704c23968af9f34bf967393ccaef842af7de3`,
`audio_events.txt` `12aa1b4ded9e1b6d37431090583143a57e90fdd6dc8fad48c9ea1b54d88c7fdc`,
and `pair_compare.json` `28423566b0bd73f50c136ab30609eb1e1bb2e8b441ee3329e0aab6f5090092d2`.

## Round 40: prepared Active Armor against a purchased EMP mine

The pinned executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The EMP-mine branch of `FUN_0040fcd0` (RVA `0xfcd0`) passes damage 10 to
`FUN_0040ef00` at `0x40ff05..0x40ff17`, then calls `FUN_0040e5a0` (RVA
`0xe5a0`) at `0x40ff8e`. The latter tests protection byte `+0xb8c` at
`0x40e612..0x40e620` and requests key 416 at `0x40e651` when protected.

In isolated run `mcr13-r40-armored-emp-mine-b`, model-4 P0 bought and dropped
an EMP mine and scripted model-0 P1 drove into it. The shim prepared P0's lane
pose and P1's protection at tick 499. At that same tick P0 also collected an
Ammo Up due to the prepared pose; the original refill left its purchased rear
charge at 1 before the drop. This is a prepared protection and pose case, not
a P1 armor purchase or a natural encounter.

**Observed:** P0's rear ID was 3 with one charge at tick 500 and the mine was
dropped at 504. At tick 600 P1 health changed 60 to 50, source `+0xa0c`
changed -1 to 0, the recent-damage field `+0xb0c` became 40, protection changed
1 to 0, the EMP mask stayed 0 and the mine was removed. The log records an
invalid key `-1` request from `0x40ff7f` and shield key 416 at P1's XY from
`0x40e651`. The runner reported verified hooks, race entry, exit 0 and profile
restoration.

**Native comparison:** all 142 sampled health, protection and EMP-state rows
match; maximum XY or planar-velocity difference is `1.20e-9`, and the rear
object set matches with maximum position difference `4.1e-9` at tolerance
`2e-5`. The asset-gated `fun-rear-pair-local-asset` regression checks damage,
charge consumption, blocked EMP effect, removal and shield-position state. It
does not prove live sound playback or a purchased P1 armor state. Other
models, speeds, and other damage sources remain open.

The first attempt, `mcr13-r40-armored-emp-mine-a`, reached the race and
restored the profile, but its rear trace recorded ID -1 and zero charges; no
mine was deployed. It is not interaction evidence. `fun_pair_compare.py` now
rejects a requested defense purchase when an available rear trace shows a
different equipped ID, and reports `rear_purchase_check: null` if that trace is
absent; runner `status: captured` alone does not establish a successful purchase.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r40-armored-emp-mine-b \
  --buy defense:4 --model 4 --world 41 --pose-um 4852646,-1200000,0,1570796,0,1000000 \
  --p0-key 500:506:0x85 --p0-key 507:545:0x05 --p1-key 500:599:0x01 \
  --rear-trace --special-trace --audio-trace --shim FUN_PREPARE_ACTIVE_ARMOR=1 \
  --end-tick 650 --timeout 360 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r39-pair \
  analysis/qa_harness/fun_pair_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r40-armored-emp-mine-b --native-bin /tmp/mcr-r39-pair \
  --model0 4 --model1 0 --weapon 0 --rounds 0 --fire-tick 504 --hold-until 504 \
  --end-tick 640 --rear-id 3 --pose-at
```

Ignored trace SHA-256 values: `fun_duel_special.bin`
`8bccbc22759d7f9cbfcb02eb0e0e34c58222c54469ae94ecc14996230425dccc`,
`fun_duel_emp.bin` `286d97f0469d9e18f8775c1648e632b37d83af7882d681be0c1528fa6c498e69`,
`fun_rear_objects.bin` `5fa791806a14a548b01fd1be0bb52e3f4e917e3fc5db6a90591681b84d4c2e08`,
`audio_events.txt` `22dd3dcd65f7154043337fe8950f164270910de52ea11c4582677a7ccb0514a6`,
and `pair_compare.json` `e7e0531b0fd5b2cf320443bffabbac2e4864b21a68d32a821b6132a95fac3869`.

## Round 41: purchased Active Armor against a purchased EMP missile

The pinned executable SHA-256 is `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. The EMP effect routine `FUN_0040e5a0` (RVA `0xe5a0`) checks protection at `0x40e612..0x40e620` and requests shield key 416 at `0x40e651`.

In isolated run `mcr13-r41-purchased-armor-emp-a`, model-4 P0 purchased an EMP missile and model-2 P1 purchased Active Armor. P0's firing pose was prepared at tick 499; P1's armor was not prepared. The available original traces show P0 equipped front ID 6 at tick 504 and P1 armor installed and protection 1 at tick 480. These snapshots corroborate the recorded menu route; they alone do not establish the purchase route. The runner reported verified hooks, race entry, exit 0 and profile restoration.

**Observed:** at tick 529 P1 health changed 80 to 70, protection 1 to 0 and its EMP mask remained 0. The original requested impact key 396, shield key 416, and EMP sweep key 397, in that order. Keys 396 and 397 were at XY (4.885986328125, -2.439213991165161); key 416 was at (4.852646350860596, -2.4999499320983887).

**Native comparison:** health, protection and EMP state match across 202 sampled rows; maximum P1 planar-speed difference is `5.55e-17`, and maximum projectile-position difference is `4.889e-9`. The native projectile cue stream now includes the previously missing EMP shield request between impact and sweep; the three requests match the original order and tick, with maximum position difference `2.10e-9` at tolerance `2e-5`. The asset-gated EMP missile test checks the captured state and cue positions; the asset-free cue test checks ordering and routing. This is a bounded prepared-pose encounter, and audio requests do not establish audible playback. Other weapon and target combinations and multi-impact playback remain open.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r41-purchased-armor-emp-a \
  --buy weapon:6 --model 4 --buy1 special:2 --model1 2 --world 41 \
  --pose-um 5482646,-2439214,0,3141593,-1000000,0 --p0-key 500:506:0x40 \
  --special-trace --audio-trace --end-tick 700 --timeout 420 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r41-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_PRINT_CUES=1 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r41-purchased-armor-emp-a --native-bin /tmp/mcr-r41-pair \
  --model0 4 --model1 2 --weapon 6 --rounds 1 --fire-tick 504 --hold-until 506 --end-tick 700 --pose-at
python3 analysis/qa_harness/fun_audio_compare.py analysis/raw/qa-harness/mcr13-r41-purchased-armor-emp-a \
  --event 0x4126d4:396 --event 0x40e651:416 --event 0x412960:397
```

Ignored trace SHA-256 values: `fun_duel_special.bin` `3f2e6455821941d636780f4ce80d3e9d3a2b04542fc16ab556330cf467e27a28`, `fun_duel_emp.bin` `b1df2882abfc197c8ce500fd7f978e9926775d8119c3e5eb57dc0b05846329d4`, `fun_proj_state.bin` `60f03638f0a6b4620851b5dc6c6dd7abe5d616fe3bc6527c3f9b040ed5888d8c`, `audio_events.txt` `4f07e6b6cfaa0df99b38ee03c904be796266b75283ada0a75cbc0eb7ab9d39fb`, `pair_compare.json` `9bbddb825a985a6778fdb0f802270c93ec264e30019b0d6a22319d3ff4a622c4`, and `audio_compare.json` `1366e3a6ed9dae8048977ffbf9f50e29e5a9f4c071477a03274480751f1a3795`.

## Round 212: purchased P1 Active Armor against purchased mine and Ram-Booster

Pinned `AsphaltDuell.exe` SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.

### Purchased Active Armor against a purchased standard mine (`mcr13-p1-armor-mine-b`)

P0 (model 4) bought a standard mine (`defense:1`) and dropped it at tick 504 (`id=408` at `0x40f8f0`); P1 (model 2) bought Active Armor (`special:2`, `armor_b09=1`, `protection_b8c=1` at tick 480) and drove forward (`500:680:0x01`).

- **Observed:** at tick 647 P1's protection dropped `1 -> 0` while P1 health stayed `80`, and `FUN_0040ef00` requested shield key `416` at `0x40ef4c`.
- **Native comparison (`fun_pair_compare.py --collision --rear-id 0`):** 211 rows compared (`first_diff_tick: null` on health, protection, X, Y, VX, VY for both cars; P0 max XY `1.43e-9`, P1 `0.0`; rear item position max `4.02e-9` over 142 ticks).

### Purchased Active Armor against a purchased Ram-Booster (`mcr13-p1-armor-ram-a`)

P0 (model 4) bought Ram-Booster (`special:1`, `ram_b08=1`) and drove into P1 (model 2, purchased Active Armor `special:2`, `protection_b8c=1` at tick 480).

- **Observed:** at tick 590 (first contact), P0 health dropped `100 -> 99` (source 1), P1 protection dropped `1 -> 0` with health held at `80`, and the Original requested shield key `416` (`0x40ef4c`) followed by spark key `368` (`0x40e43e`). At tick 671 (second contact, unshielded), P1 health dropped `80 -> 77` (source 0) with spark key `368`.
- **Native comparison (`fun_pair_compare.py --collision`):** 221 rows compared (`first_diff_tick: null` on health, protection, X, Y, VX, VY for both cars; max XY `2.81e-8`, max V `3.73e-8`).

## Round 46: purchased Missile against a moving target


The isolated `mcr13-r46-moving-missile-a` run uses pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. P0 (model 4) bought a Missile; its pose was prepared at tick 499 and P1 (model 0) drove forward under scripted input. The original weapon, collision and damage handlers remained active. Hooks and race entry were verified, the runner exited 0 and the profile was restored. The front-slot snapshot shows ID 3 at tick 504; it corroborates the purchase route rather than proving the menu operation by itself.

**Observed:** P1 health changed 60 to 20 at tick 530, with source 0. Immediately after the hit, P1 Y was `-2.3132937381811116`, and planar velocity was approximately `(-0.0389255681, 0.5936602202)`; health stayed 20 through tick 700. The original projectile impact caller `FUN_00412650` (RVA `0x12650`) requested key 381 at `0x4126d4` at the projectile's XY position.

**Native comparison:** both participants' health and P1 position match across 202 sampled rows; maximum P1 velocity difference is `1.74e-18`. Projectile fields match within `4.89e-9` at tolerance `2e-5`; the impact cue tick, key and XY match within `2.02e-9`. The asset-gated `fun-rear-pair-local-asset` regression checks damage, target position and impact velocity. This is one prepared-shooter-pose and scripted-target trajectory; other speeds, headings, models and audible playback remain unverified.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r46-moving-missile-a \
  --buy weapon:3 --model 4 --world 41 --pose-um 5482646,-2239000,0,3141593,-1000000,0 \
  --pose-tick 499 --p0-key 500:506:0x40 --p1-key 500:560:0x01 --special-trace --audio-trace \
  --end-tick 700 --timeout 420 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r46-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_PRINT_CUES=1 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r46-moving-missile-a --native-bin /tmp/mcr-r46-pair \
  --model0 4 --model1 0 --weapon 3 --rounds 1 --fire-tick 504 --hold-until 506 --end-tick 700 --pose-at
python3 analysis/qa_harness/fun_audio_compare.py analysis/raw/qa-harness/mcr13-r46-moving-missile-a \
  --event 0x4126d4:381
```

Ignored trace SHA-256: `fun_duel_pose.bin` `1f4fd072493a8f39d6b045c9cacd259062ba593961f394a3010b738f1081cc6b`, `fun_proj_state.bin` `4caabb22ca8a4e871a09a241cb39f28275f672950778fed838e0aaa20e17de72`, `audio_events.txt` `ca13efb1befc0fe3e8e55873c410ff67e8e4260aaca80dd34a4220dbf2f7718c`, `pair_compare.json` `82eeb413c57bc867ed86080995f02a5b17ebf8506a8fb9064ef2111838ac9045`, and `audio_compare.json` `16f4f43eef6d0d1eee1de8523426616fedf2d8f93866f31191fa2cb986d9e05e`.

## Damage attribution through respawn and self-destruction (2026-12-11)

**Reference.** The six world-41 and two world-46 runs use the pinned `AsphaltDuell.exe`
(SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
image base `0x400000`) and DAT
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The R227 and R228 shim DLL hash was
`2601631c1384bb29c3bd5c528d0b0142f2f69219dcd607d5713a5e27d3737b0a`.
Both isolated runs reported verified hooks, clean termination and restored profiles.

**Observed in x86.** At RVA `0x8470` the read at `0x40847e`, 32-bit
`dec edx` at `0x408484` and store at `0x408497` precede the active-byte test
at `0x40849d`. The clock keeps counting through zero. Activation at RVA
`0xab00` sets the cause to -1 at `0x40ab62` without resetting the clock.
The barrier routine (RVA `0x9650`, `0x4099de` and signed `jle` at `0x409d03`)
uses the prior cause only above zero. The type-2 course hazard instead pushes
the victim ID from `+0xaa4` at `0x40e55d..0x40e563` before calling the damage
routine at `0x40e566`. The off-mesh path loads the same ID at `0x40a61b`,
stores it at `0x40a62b` and clears the penalty byte at `0x40a631`.
The `jge` at `0x40c84a` excludes zero health from destruction. On a lethal
self-hit, the writer at `0x40efaa` sets `+0x9ec` and the destruction pass
at `0x40d40c..0x40d432` clears it and applies the Deathmatch point loss
with a floor of zero. Post-step samples cannot show the transient set.

**Observed in the prepared runs.** The EMP and special traces store the score
at `+0xaf4` and the last accepted cause at `+0xa0c`. Older summaries called
the score "source". The special trace also stores signed `+0xb0c`.

| Run under `analysis/raw/qa-harness/` | Compared ticks inclusive | Result |
| --- | --- | --- |
| `mcr13-r13-haz46-parked-a` | 499–560 | After posing at tick 499, health falls to 40, 20 and 0 at 499, 523 and 547. P0 stays active. The older comparison started on the hazard too early. No special trace. |
| `mcr13-r13-haz46-a` | 499–700 | The moving P0 takes 20 damage at 539 with cause 0. No special trace. |
| `mcr13-v-armor-ctrl-a` | 499–900 | P1 destroyed at 652 by P0. Clock 40, 39, 0 and -79 at 652, 653, 692 and 771. P1 reactivates at 772 with health 60, cause -1 and clock -80. The old native result was cause 0 and clock 39. |
| [`mcr13-r20-ram-sep-a`](MCR-13-ROUND19-CONTACT.md#round-20-prepared-ram-booster-source-on-the-separating-contact) | 560–700 | Prepared Ram-Booster. P1 takes 28 at 561 with cause 0. Its timer falls to -80 by 681. At 682 health falls from 32 to 22, source switches to self (1), timer returns to 40 and forward velocity reverses. |
| `mcr13-r219-homing-retarget-a` | 504–700 | P2 fires ID 5 at 504, P0 fires ID 1 at 510. P1 dies at 532 with cause 2. ID 1 turns at 533. P1 reactivates at 652 with cause -1. No special trace. |
| `mcr13-r225-self-mine-lethal-b` | 499–780 | P0 survives own contact at 615 with health 0. Rear rows end at 640, with 142 sampled and 140 unavailable. No special trace. |
| `mcr13-r226-ammo-armor-b` | 499–700 | P1 blocks ID 3 at 529, charge 1 to 0. Prepared Ammo Up contact at 650 restores charge 1 with health 100. The replay uses the first live definition 10 from the pool and performs the shared contact pass. |
| `mcr13-r227-cluster-penalty-a` | 499–800 | Control. No owner contact before expiry at 642. P0 retains its point and takes 9 damage at 699. |
| `mcr13-r228-cluster-penalty-b` | 499–800 | P0 loses its one point and goes from 20 to -20 at 621 with cause 0. P0 reactivates at 741 with health 80, cause -1 and clock -80. The post-step penalty byte is zero throughout. |

**Native comparison.** The nine replays match integer player fields exactly,
including score, active state, cause and, where recorded, charge and clock.
Planar position and velocity use tolerance `1e-6`. Projectile counts and
weapon IDs agree by owner (slot bytes `+0x29` and `+0x28` respectively).
The largest absolute error across the eight projectile float fields was
`9.70e-8` or less at tolerance `2e-5`. R219 includes 98 P0 and 168 P2
slot samples. Rear position differences stay below `4.1e-9` for R225,
R227 and R228 over their recorded windows. Post-step scoring counts once
in the local, hosted, stationary QA and scenario destruction paths.
The signed clock before tick 0 is inferred as -1 for these replays from
unhit values of -482 at tick 480. The production start value remains zero.

**Limits.** R20 shows source replacement after expiry. A barrier impact is
inferred from the native contact and the velocity reversal. It does not sample
a hit at the exact 1-to-0 cutoff. The control demonstrates the attribution
state available to a barrier. No barrier contact was observed in the previously incorrect interval
772–810. The world-46 replays use the individual vehicle hazard path. The mixed opponent-hit then type-2 hazard case is instruction-backed
and tested in `fun-object-pass`, without a matching mixed Original trace.
The R226 pickup and car coordinates were prepared. Replacement placement,
audio playback and the appearance of the impacts are outside this comparison.
The runs exercise scripted participants. Natural tournament scoring, lap
guards and every respawn pose remain unverified.

**Reproduction.** With the canonical DAT and nine local capture directories,
run the following from the repository root. The checker uses temporary output
directories. Missing captures return 77. The asset-gated C++ regression uses
recorded expectations and requires only the DAT.

```sh
cmake --preset core && cmake --build --preset core
ctest --preset core --output-on-failure -R 'fun-(damage-effects|mode-session|participant-combat|object-pass|rear-pair-local-asset)|combat-scenario'
mkdir -p analysis/raw/qa-harness/bin
c++ -std=c++20 -O1 -Iinclude -o analysis/raw/qa-harness/bin/fun_pair_replay \
  analysis/qa_harness/fun_pair_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
python3 analysis/qa_harness/check_fun_damage_replays.py --native-bin analysis/raw/qa-harness/bin/fun_pair_replay
```

**R228 inputs.** R227 uses the same inputs except for throttle `537:562:0x01`
and reverse `563:650:0x02`. Both prepare P0 health 20 and score 1 at 490,
then the two poses at 499. The garage supplies the rear charge. Deployment,
separation, contact, damage, point loss and respawn follow game logic.
Use a fresh run name and the local calibrated gate references. The headless
isolation smoke must pass before launching the reference.

```sh
bash analysis/scripts/run-mcr03-wine.sh --smoke-only /mnt/asphalt &&
python3 analysis/qa_harness/build_shim.py &&
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r228-repeat \
  --model 6 --buy defense:5 --world 41 --model1 4 \
  --pose-um 4852646,-2139214,0,3141593,-1000000,0 \
  --shim FUN_PREPARE_POSE_CAR1=4852646,-3500000,0,1570796,0,1000000 \
  --p0-key 530:536:0x80 --p0-key 537:570:0x01 --p0-key 570:650:0x02 \
  --shim FUN_PREPARE_ARMOR_LOW_HEALTH=1 --shim FUN_PREPARE_DEATHMATCH_POINT=1 \
  --rear-trace --special-trace --audio-trace --shim FUN_REAR_TRACE_END=800 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --end-tick 800 --timeout 460 --iso /mnt/asphalt
```
