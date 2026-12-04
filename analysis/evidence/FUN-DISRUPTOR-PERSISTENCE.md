---
title: "MCR-12 Disruptor ID-8 projectile persistence"
summary: "Pinned x86 instructions and the captured ID-8 definition support an accelerated two-shot path that records per-participant hits and survives vehicle impact; original ID-8 runtime behavior remains unobserved."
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
- Classification: bounded static reconstruction plus native-only regressions;
  no original ID-8 firing, trajectory, impact or damage comparison exists.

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
[Missile acceleration evidence](FUN-MISSILE-ACCELERATION.md); ID-8 has not been
captured in flight, so its runtime launch scalar remains unverified.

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
manager. These checks exercise native code only; no additional participant is
created in ordinary one-player Fun play.

Still open: an original ID-8 firing trace; launch/acceleration samples; natural
vehicle impacts; multi-participant damage and attribution; the meaning and
effects of row bytes `+0x31/+0x32`; and rendering, sound, pickup and all-track
parity. This bounded implementation is not a complete Disruptor
reconstruction.
