---
title: "MCR-13 special activation: DirectInput keys, action bits, Nitro and Jumpjets (rounds 14 and 15)"
summary: "Static decode of the pinned AsphaltDuell.exe for player 0: the key records, the 6-tick held mask, the special and rear dispatch in FUN_0040aef0, and the Nitro and Jumpjets consumers. The owner's profile binds SPACE to the special and LMENU to the rear; the round-14 pilot keys X, Z and LShift never reached the special. Round 15 observes SPACE Jumpjets (model 0) and SPACE Nitro (model 7) against the native replay, and observes the EMP deferral in the Original (the press fires at the first tick after the EMP clears); the native deferral was fixed in round 15."
category: evidence
status: current
tags:
  - evidence
  - mcr-13
  - input
  - special
  - nitro
  - jumpjets
  - qa-harness
---

# MCR-13 special activation, rounds 14 and 15

## Scope and identity

- Pinned `AsphaltDuell.exe`, SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  checked with `sha256sum` before the reads. Disassembly is a fresh `objdump -d --no-show-raw-insn` of that file
  (image base `0x400000`, `.text` file offset = VA - `0x400000`). Addresses are VAs.
- Run evidence: the round-14 pilot captures under the ignored `analysis/raw/qa-harness/mcr13-r14-*` directories
  (static decode only), and the round-15 headless pilots under `analysis/raw/qa-harness/mcr13-r15-*` (section 9).
  Round 15 ran Wine and Xvfb headless with the isolated environment; no display was used.
- Labels: **static** = pinned x86 read here; **observed** = a value in a captured run; **inferred** = reasoned from
  static facts; **unverified** = not established.

## 1. Keys: records and defaults

Each input record is 12 bytes: type dword (4 = keyboard), DirectInput scancode dword, enabled byte. Per player there are
five action records (`0x3690 + 60 p + 12 a`, actions `a = 0..4`) and four direction records (`0x3780 + 48 p + 12 d`,
`d = 0..3`). The factory values are written directly by the default code (`0x42a000`), and rebinding goes through
`FUN_0042b910` and `FUN_0042b9b0`.

- The constructor (`0x429c10`) writes unbound sentinels (type `-1`, scancode `0xfffff2fb`) and sets the auto-repeat
  divisor `[+0xdf4] = 10` (`0x429c4c`).
- The factory values are written by the code at `0x42a000..0x42a09c`: directions RIGHT `0xcd`, UP `0xc8`, LEFT
  `0xcb`, DOWN `0xd0`; actions `0x1d` (LCONTROL), `0x38` (LMENU), `0x2a` (LSHIFT), `0x2c` (Z), `0x2d` (X).
- The in-game rebinding handler (`0x42c2c0`, control IDs `0xc..0x17`) writes the same records through `0x42b9b0`
  and `0x42b910`.
- **Observed:** the owner's binary profile in the round-14 Wine prefix (`profile-before.ini` of each run) stores
  the P0 block as 4 direction records (file offsets 833, 845, 857, 869) followed by 5 action records (881, 893, 905,
  917, 929). Action records in that profile: `0x1d`, `0x2a`, `0x3a`, `0x39`, `0x38`. Z and X are not bound.
- **Unverified:** which of the two layouts a fresh profile receives. The round-14 runs use the owner's profile, and
  the profile order matches the observed bit mapping below, so the profile layout is what this note decodes. The
  factory layout differs (special Z, rear X, LMENU on action 1); it was not traced to a profile-load path.

## 2. Poll and held mask

- `0x41f160`: `coordinator tick % 6 == 0` (`idiv` by 6) calls `FUN_00447f50` (`0x41f17d`). So the poll runs on
  ticks 498, 504, 510, and so on.
- `FUN_00447f50`: refreshes the input state (`0x42a8c0`), then for each participant `i` calls `FUN_0042a8f0(input, i)`
  (`0x447f9b`), which returns a 5-bit action mask, and `FUN_0042aa70(input, i, d)` for `d = 0..3` (`0x447fbc`,
  `0x447fd3`, `0x447fef`, `0x448005`).
- Steering = `q(d=0) - q(d=2)` = RIGHT minus LEFT, throttle = `q(d=1) - q(d=3)` = UP minus DOWN.
- The mask goes to car `+0x89c` through `FUN_0040d2b0` (`0x4480c8`, store at `0x40d321`/`0x40d349`). Car `+0x8a0`
  is the previous value (copied at `0x40b43f`).
- `FUN_0042a8f0` (static): for action `j` the keyboard branch reads `DIK` byte `this+0x978+DIK`. Pressed increments
  the counter `this+0x3ad4+4j`, released clears it. Bit `j` is set when the counter is `1`, or positive and a multiple of
  `[+0xdf4] = 10`.
- The counters are per input object, not per participant (`lea 0x3ad4(%edi),%ebp`). A second participant would
  overwrite them. Single-player is unaffected.

## 3. Scancode to action (owner's profile, player 0)

| Action record | DIK scancode | Key | Mask bit | Role (see section 4) |
| --- | --- | --- | --- | --- |
| direction d=0 | `0xcd` | Right arrow | steer + | steering |
| direction d=1 | `0xc8` | Up arrow | throttle + | throttle |
| direction d=2 | `0xcb` | Left arrow | steer - | steering |
| direction d=3 | `0xd0` | Down arrow | throttle - | throttle |
| action 0 | `0x1d` | LCONTROL | `0x01` | front slot 1 (inferred) |
| action 1 | `0x2a` | LSHIFT | `0x02` | front slot 2 (inferred) |
| action 2 | `0x3a` | CAPSLOCK | `0x04` | front slot 3 (inferred) |
| action 3 | `0x39` | SPACE | `0x08` | **special: Jumpjets or Nitro** |
| action 4 | `0x38` | LMENU (left Alt) | `0x10` | **rear item** |

The front-slot roles are inferred from the three-slot loadout and the per-slot ammunition noted in round 14; the
item loop is not traced in full. The special and rear roles are decoded from the branches in section 4.

**Bit numbering.** The masks above are values. LShift produces `0x02`, which is bit index 1 (the "bit 2" of the pilot
notes counts from 1). Special is `0x08` (index 3), rear is `0x10` (index 4).

## 4. Dispatch in FUN_0040aef0

- Edge at the top of the function (`0x40af0e..0x40af24`): `edge = (+0x89c) & ~(+0x8a0)`.
- **EMP gate (static).** `0x40af2a..0x40af40`: if `[+0xa1c] != 0` the function returns before the edge is used and
  before `+0x8a0` is updated (the update is at `0x40b43f`, at the end of the body). So nothing in the function runs while
  the EMP mask is set, and the previous mask is not advanced.
- Bits 0..2: three item records at `+0x910` with stride `0x18` (`0x40af43..0x40b15d`), a per-slot ammunition drop and
  projectile spawn. Not decoded further here.
- Bit 4 (rear, `0x40b163..0x40b1ec`): requires `+0x7a5 != 0` and a rear ID `+0x958 >= 0`, then uses rear count
  `+0x964` (decremented at `0x40b1df`) and places an object from the car position. Shown here only to settle the
  mapping.
- Bit 3 (special, `0x40b229`): the single special key. The branch is selected by `+0x970`.

### 4.1 Common gate

`edge bit 3` and `[+0x978] > 0` (charges), `0x40b234`. Both specials spend one charge (`+0x978`, initialised from
the raw garage level `+0x974`, `0x40ed60`). `+0xb8c` is the Active armor protection flag, not the special charge.

### 4.2 Jumpjets (`+0x970 == 0`, garage cell 2 in the CLI order `special N = 3`)

- Preconditions (`0x40b244..0x40b256`): `+0x970 == 0` and `+0x7a5 != 0` (ground contact; 0 airborne, 2 on ground).
- Effect (`0x40b25e..0x40b2a1`): `+0x978 -= 1`, then `FUN_0040d190(0.88f)`. That routine (`0x40d190`) computes
  `+0x748 = (double)(float(float(dot) * sin(+0x780)) + 0.88f)` with `dot = +0x750*+0x738 + +0x758*+0x740` (float-rounded),
  the vertical velocity. A sound (key 366, `0x16e`, `0x40b2d5`) and two particle records follow.
- No boost timer. A second press while airborne consumes nothing.

### 4.3 Nitro (`+0x970 == 1`, garage cell 3)

- Preconditions (`0x40b364..0x40b36f`): `+0x970 == 1` and `+0x874 <= 0` (no active boost). **No ground-contact
  test** (the `+0x7a5` test is only on the Jumpjet branch at `0x40b250`).
- Effect (`0x40b37f..0x40b3b2`): `+0x978 -= 1`; `+0x870 = 4.0f` (`0x40800000`); `+0x874 = (14 N) / 10` with
  `N = [+0x8b8]`, the integration divisor, which is 120 in every round-14 run. Result: `+0x874 = 168` ticks (1.4 s).
- Per tick while `+0x874 > 0` (`0x408629..0x408686`): `+0x874 -= 1`; `+0x738 += (double)(+0x870) * (+0x750) / N`;
  `+0x740 += (double)(+0x870) * (+0x758) / N`. When the timer is 0, `+0x870 = 0` (`0x408688`). So the boost is a
  planar acceleration of 4.0 along the heading `(+0x750, +0x758)` for 168 ticks, not a multiplier on speed.

### 4.4 Activation timing

The held mask latches at the poll (every 6 ticks). Its edge is evaluated on every body tick, and because the latch
changes only at the poll, the edge falls on the poll tick (`504` for a press covering `504`).

## 5. Pilot observations (round 14, owner's profile)

All runs: Jumpjets or Nitro garage purchase at level 1, scripted key span `500:506` with the extra bit, max tick 700.

| Run | Special | Key (`FUN_EXTRA_DIK`) | `+0x89c` at ticks 504..509 | Charge `+0x978` | `+0x970` | Result |
| --- | --- | --- | --- | --- | --- | --- |
| `mcr13-r14-jump-x-b` | Jumpjets | X `0x2d` | `0x00` throughout | 1 | 0 | nothing; X is not bound |
| `mcr13-r14-jump-z-b` | Jumpjets | Z `0x2c` | not analysed | not analysed | not analysed | `no_snapshot`, runner exit 1 |
| `mcr13-r14-jump-lshift-b` | Jumpjets | LShift `0x2a` | `0x02` (504 to 509) | 1 | 0 | charge unchanged; bit 1 is front slot 2 |
| `mcr13-r14-nitro-m7-z-a` | Nitro | Z `0x2c` | `0x00` throughout | 1 | 1 | nothing; Z is not bound |
| `mcr13-r14-nitro-m7-lshift-a` | Nitro | LShift `0x2a` | `0x02` (504 to 509) | 1 | 1 | `+0x874` stays 0; bit 1 is front slot 2 |

Other observed fields in the printed rows (ticks 498 to 512, and 520, 540, 560, 600, 650): `+0x7a5 = 2` (grounded)
and `+0xa1c = 0` (no EMP). The full 202-row trace was not reprinted here.

**Why LShift did nothing.** LShift is action 1, mask `0x02`. It is the second front key, not the special. The pilot
bought only the special, so front slot 2 is empty (inferred from the purchase list). The special path (bit `0x08`)
was never entered, so the charge stayed 1 and nothing was spent or fired. The other two keys, Z and X, are not bound
in this profile, so the shim's extra key never reached the game.

**Required key and state for a special.** Press SPACE (`0x39`) so that the key is down at a poll tick (ticks that are
multiples of 6, for example 504) and was up at the previous poll. The car must have charge `+0x978 > 0`, no EMP
(`+0xa1c == 0`), and then:

- Jumpjets: `+0x970 == 0` and grounded (`+0x7a5 != 0`).
- Nitro: `+0x970 == 1` and no active boost (`+0x874 <= 0`), airborne or grounded.

Expected effect is the one in section 4 (predicted from static code; the pilot runs did not reach it).

**Pilot fix (QA side, not changed here).** The shim default `FUN_EXTRA_DIK = 0x2D` (X) is wrong for this profile. Either
set `FUN_EXTRA_DIK=0x39` in the run, or use the existing KEY mask `0x10` (`QA_KEY_SPACE`, which presses `DIK_SPACE`
directly). The shim is read-only for this round, so the default and its comment were not changed.

## 6. Native comparison

| Check | Original (static) | Native (`include/mcr/simulation/fun_extra.hpp`, drive loop) | Match |
| --- | --- | --- | --- |
| Key sampled | edge of bit 3 on poll ticks | `FunRearActionSampler::step`, `tick % 6 == 0` | yes |
| Charge gate | `+0x978 > 0`, one charge per activation | `extra_remaining != 0`, one charge | yes |
| Jumpjets id and ground | id 0 (`+0x970 == 0`), grounded | `extra_id == 0`, `airborne_flag == 0` | yes |
| Jumpjets effect | `+0x748 = dot*sin(pitch) + 0.88` | `vel_z = product + 0.88` | yes (same terms; float rounding order not compared bit for bit) |
| Nitro id and ground | id 1 (`+0x970 == 1`), no ground test | `extra_id == 1`, no ground test | yes |
| Nitro timer and accel | `+0x874 = 168` (`1.4 x 120`), `+0x870 = 4.0` | `booster_timer = 168`, `booster_accel = 4.0F` | yes |
| Nitro boost per tick | `(4.0 * heading) / 120` while timer > 0 | `booster_accel * forward / 120` | yes (double rounding order not compared) |
| EMP | whole function returns while `+0xa1c != 0` | `emp.mask != 0` blocks activation | activation yes; see 6.1 |

Existing tests already cover these gates (`fun_mode_session_test`, Jumpjet and Nitro blocks). This round adds one
regression: an airborne Nitro activates, which the Nitro branch allows (no `+0x7a5` test).

### 6.1 EMP deferral (native fixed in round 15; original side pending)

While `+0xa1c != 0` the original does not consume the edge and does not update `+0x8a0`. A press that the poll
latches during EMP therefore fires on the first body tick after EMP clears, if the latch is still set and the car
still has charge. Before round 15 the native sampler consumed the press at the poll and the activation was blocked,
so that press was lost.

Round 15 change (native, `include/mcr/simulation/fun_rear_mine_world.hpp`): `FunRearActionSampler::step` takes the
car's EMP state. The poll latches the held bit on the six-tick grid regardless of EMP; the edge (latched and not
previous) is evaluated on every body tick, and while EMP is active the call returns before the edge and before the
copy to `previous`. The five call sites pass `emp.mask != 0`: the drive loop (extra and rear), `CombatScenario`
(extra and rear) and the hosted rear deployment (`fun_participant_combat.cpp`). The rear sampler has the same
deferral, because `FUN_0040aef0` returns before its rear branch too, and the native rear deployment is blocked by EMP
(`owner.emp.mask == 0U`). Asset-free tests in `tests/fun_mode_session_test.cpp`: a press latched during EMP fires at
the first body tick after EMP clears; a press released before the clear does not; a press held through EMP is not a
new edge; a Nitro activation at that edge spends one charge.

**Original side (round 15, pilot `mcr13-r15-emp-nitro-c2`, section 9).** P1 (model 4) fired an EMP-Missile at P0
from 0.63 units ahead; P0 (model 7, purchased Nitro) took the hit at tick 527 (health 80 to 70) and `fun_duel_emp.bin`
shows the EMP active from 527 through 887. P0's SPACE press was held 700 to 1010, so the poll latched it at tick 702,
during the EMP. The Original's boost timer (`booster_timer`, +0x874) first reads 168 at tick 888, the first tick after
the EMP cleared. The press was therefore deferred, not lost, which is the behaviour the round-15 native change
implements. The clear tick is taken from the telemetry and the EMP rows (last EMP at 887); the order of the clear and
the edge within a tick (native: the clear is read from the car after the vehicle step) is inferred from that, not traced.

Native check for this case: the asset-free unit tests (press latched during EMP fires at the first body tick after the
clear). No native end-to-end replay was run for the EMP case, because `fun_pair_replay` drives only the P0 weapon and P0
extra; a P1 shooter is not supported there.

## 7. Limits

- Round 14 was static decode and existing captures only. Round 15 observes one SPACE Jumpjet launch (model 0, stationary,
  flat ground) and one SPACE Nitro run (model 7, levels 0), both against the native replay; the other models, levels,
  slopes, horizontal Jumpjet motion and landing are not observed.
- The EMP case is observed in the Original (section 6.1), but only the Original side has an end-to-end run.
- The profile-versus-factory layout question (section 1) is unresolved.
- Front-slot roles (bits 0..2) are inferred, not traced in the item loop.
- Rear bit 4 is decoded only as a branch and mapping, not as a full rear placement.
- Presentation (particles, sounds 366 and the 371..378 group) is not reconstructed here.
- Counters are shared across participants (section 2); not exercised by single-player runs.

## 8. Reproduction

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d --no-show-raw-insn original/asphalt-duell/AsphaltDuell.exe > /tmp/adu.dis
```

Read the addresses above in that listing. The profile records come from
`analysis/raw/qa-harness/mcr13-r14-jump-x-b/profile-before.ini` (file offsets 833 to 941, 12-byte records).

## 9. Round 15 pilots (headless, isolated Wine, profile hash `4cf7647c` before and after each run)

| Run (`analysis/raw/qa-harness/`) | Route | Original result | Native result | Verdict |
| --- | --- | --- | --- | --- |
| `mcr13-r15-jump-space-a` | Jumpjets bought (cell 3, model 0, levels 0/0/0), SPACE 500 to 506 | Live charge 1 to 0 at 504 (word +0x978) | `fun_drive_compare` over 700 ticks: z within 1.7e-9, vz within 1.0e-8, charge exact | verified (bounded: stationary, vertical launch) |
| `mcr13-r15-nitro-space-b` | Nitro bought (cell 4, model 7, levels 0/0/0), SPACE 500 to 506 | Boost timer 168 at 504, reaching 0 after tick 671 (168 ticks); health 80 to 73 at tick 640 | `fun_drive_compare` over 760 ticks: x within 1.7e-7, y 2.6e-8, velocity within 2.3e-7, charge exact | verified (bounded: model 7, one press) |
| `mcr13-r15-emp-nitro-c2` | P1 EMP-Missile (model 4, front 1 at 504 to 510) on P0 (model 7, Nitro bought, SPACE 700 to 1010) | EMP 527 to 887; boost at 888, the first tick after the clear | Unit tests only (no P1-shooter replay) | Original timing observed; native deferral unit-tested |
| `mcr13-r15-plasma-fast-e` | Plasma bought (model 0), front 1 at 624 to 630 on P0; P1 driving forward at 500 to 700 | P1 hit at 635 (60 to 30); P1 planar speed about 2.0 before, 1.74 after | `fun_pair_compare --collision` over 900 ticks: health exact, positions and velocities within 2e-7, projectile within 4e-9 | verified (bounded: one fast target, one hit; native hit at the same tick, 635) |
| `mcr13-r15-rearend-d1` | No purchase; P0 at y -2.49 facing +y, directly behind P1 (grid y -2.44, facing +y); P1 forward at 500 to 600 | Both health 60 to 60, no damage | `fun_pair_compare --collision` over 504 to 700: exact (0.0 on all rows) | one contact at tick 499 with c = 0; c > 0 not reached |

Failed launches (not counted as pilots, recorded so they are not mistaken for captures):

- `mcr13-r15-emp-nitro-c`: `--p0-key` rejected 0x100. Fixed in `analysis/qa_harness/fun_purchase_contact_run.py`
  (`parse_key_span` allows masks up to 0x1FF for P0 keys only). The second attempt with that name was refused because the
  run directory existed.
- `mcr13-r15-emp-nitro-c` (first Wine run): P1 on model 0 with weapon 6 and P0 placed 2.4 units away facing away. No EMP
  reached P0 (`first_emp_tick` none). Kept as a capture; the geometry was then changed for `c2`. The unexplained P0 drop
  of 3 at tick 755 in this run was not investigated.

Blockers from round 15:

1. **c > 0 (separating contact) not reached.** Path D's only contact is the setup overlap at tick 499 with zero relative
   velocity, so `fun_collision_sign.py` reports every contact call as c = 0. Reaching c > 0 needs a leader already moving
   away at the moment of the overlap, which the purchase runner's key spans (starting at tick 500) do not allow. Two pilots
   remain in the path budget.
2. **Native end-to-end EMP case.** `fun_pair_replay` cannot drive a P1 shooter, so the EMP deferral has only the unit tests
   on the native side.
3. **Nitro and Jumpjets outside the observed cases.** Models other than 0 (Jumpjets) and 7 (Nitro), upgrade levels above 0,
   slopes, landing and horizontal Jumpjet motion remain unverified.
