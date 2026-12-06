---
title: "MCR-12 Disruptor ID-8 projectile persistence"
summary: "Pinned x86 instructions and bounded original ID-8 launch and prepared self-impact observations support the accelerated persistent two-shot path."
category: evidence
status: current
tags:
  - fun-modes
  - weapons
  - projectile
  - disruptor
---

# Evidence: ID-8 Disruptor projectile persistence

- Investigation date: 2026-12-04
- Exact game edition: Asphalt Duell, canonical reference only
- Executable SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Runtime definition capture: ignored local file
  `analysis/raw/runtime-traces/mcr03/followup/20261204T184019Z-3383916/qa-io/fun_weapon_defs.bin`,
  504 bytes, SHA-256
  `b74d1164f0b0e65dc8c57fb6a8c983455d04423aa9829c15e24f89c60337daff`.
  It contains nine 56-byte rows. This run captured the definition table, not an
  ID-8 shot or vehicle hit.
- Relevant routines: `FUN_00411390` (VA `0x411390`, RVA `0x11390`),
  `FUN_00411b40` (VA `0x411b40`, RVA `0x11b40`) and `FUN_004117c0`
  (VA `0x4117c0`, RVA `0x117c0`).
- Static method: GNU `objdump -d -M intel` over the hash-pinned PE; addresses
  below are virtual addresses in that binary. The rule is read from x86
  instructions, not inferred from decompiler output.
- Classification: bounded original/native launch comparison and static
  reconstruction; a later prepared original self-impact is documented below.

## Captured definition row

ID 8 is display cell 4 in the captured garage order and is labelled Disruptor.
Its row begins at byte `8 * 56 = 448` in the captured definition file. Relevant
values are:

| Row field | Value | Bounded interpretation |
| --- | ---: | --- |
| `+0x00` | `7.5f` | Maximum speed |
| byte `+0x04` | `0` | No edge reflection |
| byte `+0x06` | `0` | No target steering |
| byte `+0x07` | `0` | Do not expire immediately after a vehicle hit |
| `+0x0c` | `20` | Damage argument |
| `+0x10` | `10.0f` | Acceleration |
| `+0x1c` | `0.0f` | Constructor selects the `0x7fff` lifetime bound |
| `+0x28` | `2` | Two projectiles |
| `+0x2c` | `0.06f` | Lateral spread |

Other bytes differ from the Laser row, including `+0x31` and `+0x32`; their
meaning is not established here and the native implementation does not model
them as effects, sound or projectile art.

## Pinned x86 behavior

At `FUN_00411390`, instructions `0x411591..0x4115be` compare the weapon row's
acceleration at `+0x10`. The nonzero branch loads the constructor speed input,
adds the constant at `0x45c394`, and stores the result as the initial projectile
speed. Instructions `0x41165e..0x4116a8` assign lifetime `0x7fff` when row
`+0x1c` is zero. `FUN_00411b40` applies the acceleration and maximum-speed
clamp during the manager update. The producer evidence for the planar-speed
input is recorded in
[Missile acceleration evidence](FUN-MISSILE-ACCELERATION.md). The ID-8
launch below uses a zero-velocity sample; other launch speeds remain unverified.

In `FUN_004117c0`, the participant loop computes `1 << participant` at
`0x41190e..0x411917` and tests that bit in the projectile byte at
`0x411917..0x41191a` (`+0x03`).
After damage, `0x4119af..0x4119bd` sets the same bit. Thus a persistent shot
will not damage a participant more than once. After setting the bit, the code
reads the selected weapon row's byte `+0x07` at `0x4119c8..0x4119ce`; only a
nonzero value reaches `0x4119d2`, which stores lifetime `-1`. ID 8's captured
zero therefore leaves the projectile active for later manager updates. Each
shot returns to the next projectile slot after that participant hit, so the
native model allows at most one newly hit participant per shot per update.

## Native scope and remaining evidence

`FunFrontProjectileWorld` now supports ID 8's captured straight, accelerating
two-shot definition, retains its projectile after a vehicle hit, and records
the participant hit mask. `fun_mode_session_test` uses explicit prepared
targets to check damage to one participant, no repeated damage to that target,
and a later hit to a different participant. The native frontend smoke buys
display cell 4 and confirms one round creates two projectiles in the race
manager. The explicit-target checks exercise native code only; no additional
participant is created in ordinary one-player Fun play.

## Prepared original self-impact

Isolated run `20261206T031102Z-981710` used the canonical executable and
world 41. `FUN_PREPARE_DISRUPTOR=1` prepared front slot 1 with ID 8, one
round and interval -1 before tick 499; scripted front-1 input fired the two
shots. `FUN_PREPARE_PROJECTILE_HIT=1` moved the shooter's XY relative to
slot 0 before tick 520. It did not write health, source, projectile lifetime
or hit mask. The original post-update state changed from health 60 and source
-1 at tick 519 to health 20 and source 0 at tick 520; both shots remained
active. Both recorded slot hit-mask bytes changed from 0 to 1 on that tick,
and the two shots and health 20 persisted through tick 526. This captures an
aggregate 40-point prepared self-impact, not individual damage calls, an
opponent, or repeated contact with a stationary target.

A native prepared fixture uses the same relative placement and matches health
20, source 0, two accepted hits and two surviving shots with bit 0 set. Its
next update does not apply damage again. The native repeat-contact fixture in
this note's earlier section remains the explicit test of mask suppression;
the original samples do not prove a second intersection occurred.

The original `fun_state.bin` SHA-256 is
`58c3192843352f14045bb9b844a9fc679cf41332ff422e87ab048c4943d377f4`;
`fun_projectile_trace.bin` is
`2e99351f470c0ac21b9d88468e80f58d72fdd89e06d4f8666ba0f5256e17e85c`;
the shim is `2160ba305d281e542e3a1c2a5725eb2d221f1de7f5b4801cbc55a8d29ba91766`.
Headless isolation smoke passed, the runner exited 0, canonical media hashes
matched before and after, and the previous profile was restored. The ignored
local capture and configuration are under
`analysis/raw/qa-harness/mcr12-disruptor-impact/`. Reproduce using the isolated
runner route in `FUN-MODE-RULE-STATIC.md`'s shared-destruction section, with
`MODE=batch`, `FUN_TRACE=1`, `FUN_PREPARE_DISRUPTOR=1`,
`FUN_PREPARE_PROJECTILE_HIT=1`, `ALLOW_FALSE_START=1`, `MAX_SIM_TICKS=650`,
`MAX_TOTAL_STEPS=3000`, `EXIT_ON_DONE=1`, and `KEY=500:620:0x40`.

## Original launch comparison

In isolated run `20261205T001501Z-3665569`, the original garage showed a
Streetcruiser with Disruptor installed. With `FUN_TRACE=1` and
`KEY=500:620:0x40`, the shim recorded two ID-8 slots at tick 504. The first
positions are `(5.452646255, -2.340971947, 0.04)` and
`(5.512646675, -2.340971947, 0.04)`; both have direction approximately
`(0,1,0)`, speed `1.083333373` and lifetime `32766`. The car snapshot
records zero planar velocity and model half-extent `0.149950206`. The native
portable regression compares both slots at ticks 504–510 for XYZ, XY direction,
speed and lifetime, and verifies one round consumed. This is one stationary
launch comparison, not an impact or complete weapon comparison.

The same run's post-call hook at `0x4118a2` records the signed lifetime of
slot 1 changing from 32702 to -1 inside `FUN_00412ad0` at tick 569, then
slot 0 changing from 32700 to -1 at tick 571. Active count changes from two
to one and then zero on those ticks. Post-call positions are respectively
`(5.512646675, -0.275256068, 0.04)` and
`(5.452646255, -0.175345853, 0.04)`. This directly observes two edge-handler
expirations for this shot. The private `fun_edges.bin` SHA-256 is
`bb54540e2ecc5af07f585531fba4507707769c965084e8acce96ffd2319fe8bf`.
The canonical world-41 native asset regression now matches both observed
contact ticks and post-call XY positions within 0.00002. It does not compare
the selected original face/edge or establish contact Z parity.

The 15,704-byte local projectile trace SHA-256 is
`23cee689a89069c5ffd978f1f100769007e73dcbb61a865945b439808bce0484`.
The headless isolation smoke passed and executable/DAT hashes matched before
and after the run on both repository and read-only mount. The scripted quit
returned runner status 1; the purchased weapon, race entry and trace are
independently recorded. Raw trace and screenshots remain ignored locally.

Still open: other launch states, full flight and natural vehicle impacts;
multi-participant damage and attribution; the meaning and
effects of row bytes `+0x31/+0x32`; and rendering, sound, pickup and all-track
parity. This bounded implementation is not a complete Disruptor
reconstruction.
