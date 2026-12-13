---
title: "MCR-13 car-to-car collision and Ram-Booster evidence"
summary: "Static x86 reconstruction of the pairwise car collision FUN_0040d9b0 and its geometry helper FUN_0040d850, the damage and impulse formulas, the Ram-Booster source flag and the observed writers of its special fields. The Fun garage writer was observed with purchased cells: Ram-Booster (cell 0) sets `+0xb08` and Active armor (cell 1) sets `+0xb09` and the protection byte `+0xb8c` (2026-12-07 purchased runs). Native port with deterministic tests; runtime parity for one natural two-car contact pair (two contacts, both matched; restitution corrected to 0.95 + 0.5c), Ram-Booster branch checked with a prepared flag only."
category: evidence
status: current
tags:
  - evidence
  - combat
  - collision
  - ram-booster
  - mcr-13
---

# MCR-13 car-to-car collision and Ram-Booster

Pinned `AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` (verified
this session). Labels: **observed** = read directly in the pinned image's
x86, **inferred** = a reasoned conclusion from observed code, **unverified** =
not established by any evidence here.

Summary: the car-to-car routine is decoded and ported as a standalone native
function. It is not called by the native race loop. The Fun setup
`FUN_004229f0` **does contain** the store that maps a participant special value
to the vehicle bytes: value 0 sets `+0xb08` (Ram-Booster source) and value 1
sets `+0xb09` (Active armor charge source), at `0x422c72` and `0x422c80`. The
earlier bracket search missed them because they are written through a computed
pointer (vehicle `+0x974`). The tested value is the garage row's special cell at
`R+0x1c` (corrected 2026-12-07; the earlier `0x33b8` reading was `R+0x18`). The
two static writers of that cell, `FUN_0041bfa0` (`0x41c01b`) and the reset loop
in `FUN_00419580` (`0x41a68a`), store `0`, which is cell 0 (Ram-Booster). So the
Fun copy would set `+0xb08` for such a row. Whether a Fun row holds `0` without a
purchase is **unresolved**; see MCR-13-EQUIPMENT-CAPACITY.md section 4. Ram-Booster
and Active armor are therefore implemented natively and unverified as gameplay
paths. Time Trial (`FUN_00422290`, selector 3) stores `+0xb08 = 1`
unconditionally for its single car.

Session 2 (static only, objdump; REA `open_binary` succeeded and the hash
matched, `procedure_assembly` returned `provider_unavailable` from the Ghidra
Java probe again). Commands and scratch output stayed under `/tmp/mcr13b/`.

## Evidence basis and tool blocker

- **Observed (session 1):** REA `procedure_assembly` and `open_binary` returned
  `provider_unavailable`. Session 2: `open_binary` succeeded and reported the
  pinned hash, but `procedure_assembly` still returned `provider_unavailable`.
  The Ghidra runtime failed with a Java probe error
  (`Could not determine current working directory`) from the REA subprocess,
  although `java` works from the shell. One retry failed the same way. Other
  REA providers were not configured.
- **Fallback (observed):** `objdump -d -Mintel` on the same pinned file, into
  scratch files outside the repository (`/tmp/mcr13/`). Every address in this
  note comes from that disassembly or from the tracked inventory
  (`analysis/inventory/functions.json`, `callgraph.json`).
- **Observed:** the disassembly was checked for `call 0x40d9b0`; the only
  direct call is at `0x4202bd`, inside `FUN_004201b0`. Its extent is
  `0x40d9b0–0x40e47d`, 2766 bytes, `__thiscall`, two parameters.
- **Observed:** `FUN_0040d850` (corner and AABB helper) has extent
  `0x40d850–0x40d9ab`.
- **Unverified:** REA Ghidra decompilation and cross-checks were not obtained.
  The instruction-level decode is the only source for the routine.

## Call path

- **Observed:** `FUN_004201b0` calls `FUN_0040d9b0` at `0x4202bd` with `ECX`
  set to the first car and the second car pushed as the stack argument.
- **Observed (earlier session):** the pair order is `i = 1..N-1`, `j = 0..i-1`,
  with car `i` as `this`. The routine's victim `k = 0` is the first car.
- **Observed:** the native race loop has no vehicle-versus-vehicle call. The
  `combat_scenario` runner gained an opt-in car-to-car step in the MCR-13
  rear-contact work; its order (after vehicle physics, before the rear pass)
  follows the `FUN_004201b0` call order (`0x4202bd` before `0x4203c9`).

## Routine structure (observed, x86 addresses)

| Step | Address range | Behaviour |
| --- | --- | --- |
| Alive gate | `0x40d9bc–0x40d9d9` | Returns unless both cars have `+0x795 != 0`. |
| Geometry refresh | `0x40d9df–0x40da06` | If `+0x840` is set, calls `FUN_0040d850` on the car, then clears the latch. |
| AABB rejection | `0x40da0d–0x40da63` | Ordered comparisons on `+0x830..+0x83c`. The two "A max < B min" tests exit on NaN. |
| Edge crossings | `0x40da69–0x40dc65` | Four A edges by four B edges. Skips `cross == 0` or NaN. Parameters `s` and `t` must each lie in `[0, 1]`. Counts crossings and sums the crossing points in float. |
| No-contact exit | `0x40dc69–0x40dc6d` | Returns when the crossing count is zero. |
| Height gate | `0x40dc73–0x40dc8c` | Returns when `abs(A.z − B.z) >= 0.05` as a double. NaN passes. |
| Centroid and normal | `0x40dc92–0x40dd2e` | Centroid = float sum / count. Normal = (B − A) normalised. A zero or NaN length selects `(1, 0)`. |
| Depth clipping | `0x40dd3c–0x40df84` | Second pass over flagged pairs. Each pair gives `lambda` and `mu` from `(−0.01 − s)` or `(1.01 − s)` times the pair cross over `k1`, and the analogous `t` term over `k2`. The result is `max(res)`, starting at `−1`. |
| Displacement | `0x40df84–0x40dfaf` | `I = best * n` when `best > 0`, else zero. |
| Average velocity | `0x40dfb9–0x40dff9` | Float average of the two cars' velocities. |
| Victim update | `0x40e005–0x40e3e8` | Per victim (see below). |
| Spark | `0x40e3fe–0x40e46c` | Raised only when the maximum impulse is positive. |

Victim update, per victim `k` (observed; first car `k = 0`, second `k = 1`):

1. Position: `pos += −I/2` for `k = 0` and `+I/2` for `k = 1`, in double.
2. Geometry latch set (`+0x840`).
3. Yaw: a spin term `lateral * along / 6` is added to `+0x770`. `lateral` is
   `rel_y*u_x − rel_x*u_y` and `along` is the radius-normalised dot of the
   victim's heading with its offset from the centroid. **The spin changes yaw
   only**; the code does not store `+0x750`/`+0x758` in this routine.
4. Restitution: `c = (rel·N_v)/|rel|`. `e = 0.95 + 0.5 * x`. The static reading
   said `x = −1` for `c <= 0` and `x = 0` otherwise (0.45 or 0.95). **Runtime
   correction (2026-12-07):** the original's fitted `e` equals `0.95 + 0.5c` for
   `c < 0` (see [Runtime capture](#runtime-capture-two-driver-deathmatch-2026-12-07)).
   `x = 0` for `c > 0` remains the static reading and is not exercised by any capture.
5. Grip cleared (`+0x8b4 = 0`).
6. Velocity: `dv` is built from `jn = (−a−b)*e` and the tangential term; the
   new velocity is `avg + dv` in double.
7. Weight: `q = clamp(1 + u·N_v, 0, 0.5)`, `weight = q + 0.5`.
8. Impulse: `J = 1.2 * (−weight*c*speed) / (mass/2)`, then `−0.3` unless the
   source flag is set. `J` is clamped to `[0, 1.5]`. If the source flag is set,
   `J` is multiplied by 3 after the clamp.
9. Damage: `amount = trunc(10 * J + 0.5)`, then `FUN_0040ef00(amount, cause)`
   with the other car's `+0xaa4` as the cause. The call happens even when the
   amount is zero.
10. `+0xb7c = J` on the victim. The running maximum includes both victims.

## Constants

| VA | Value | Use | Verified this session |
| --- | --- | --- | --- |
| `0x45c370` | −0.01 | lambda/mu lower clip | yes (float `0xbc23d70a`) |
| `0x45c590` | 1.01 | lambda/mu fallback | yes |
| `0x45c588` | 0.95 | restitution base | yes |
| `0x45c584` | 1.2 | impulse scale | yes |
| `0x45c498` | 0.9 | spark intensity scale | yes |
| `0x45c3a8` | 0.1 | spark intensity offset | yes |
| `0x45c3c0` | 0.3 | impulse offset (non-booster) | yes |

The other constants (`10`, `0.5`, `1.5`, `0.05`, `2`, `6`, `255`) were read
from the decode in an earlier session. Their `.rdata` addresses were not
re-verified. Unverified for that reason.

## Damage formula and the Ram-Booster branch

- **Observed:** `amount = trunc(10*J + 0.5)`, with `J` clamped to `[0, 1.5]`.
  Without the source flag `amount` is at most 15 (`J = 1.5`). With the source
  flag, `J` is tripled after the clamp, giving `amount` up to 45.
- **Observed:** the Ram-Booster branch is the **source** flag of the *other*
  car. The routine reads `+0xb08` of the source car at `0x40e32d`. There is no
  self-damage path in this routine: the cause is always the other car's
  `+0xaa4`.
- **Observed:** the source flag skips the additive `−0.3` and triples the clamped
  value. It is therefore a multiplier with the offset removed.
- **Inferred:** a flagged car's rams are passive in the sense that only its
  *opponent* is damaged. The flagged car takes its own normal damage.
- **Observed:** `FUN_0040ef00` blocks damage strictly between 15 and 1000 while
  the protection byte `+0xb8c` is nonzero, consumes that charge and stores the
  shield position (`analysis/evidence/FUN-MODE-RULE-STATIC.md`). A collision
  amount of 16 to 45 is therefore blocked by a set `+0xb8c`. Active armor
  interacts through this handler, not through the collision code.
- **Unverified:** whether the original's collision damage actually reaches
  `FUN_0040ef00` in a live race. No runtime capture of a car-to-car contact
  exists.

## Special-field store and read map

The first pass searched for each displacement in bracket form (`[reg+0xb08]`).
That missed the Fun writers, which use a computed base. Session 2 scanned
(a) every displacement that reaches vehicle `+0xb08/+0xb09/+0xb8c` for each
driver slot, (b) the computed-base forms `+0x194/+0x195/+0x218` and
`+0x198/+0x199/+0x21c`, and (c) `rep movs` sites that touch the coordinator
block at `+0x33a0`.

**Vehicle addressing (observed).** The Fun loop passes `ECX = this+0x234b8+i*0xbb8`
to `FUN_00407ce0` (`0x422b20`, stride `add ecx,0xbb8` at `0x422b33`). In
`FUN_004229f0` the row loop keeps `eax = vehicle_i+0x974` (`lea edx`/`lea ecx,[edx-0x974]`
at `0x422c51`, `add eax,0xbb8` at `0x422c8a`), so the flags are `[eax+0x194]`
(`+0xb08`), `[eax+0x195]` (`+0xb09`) and `[eax+0x218]` (`+0xb8c`).

| Address | Owner | Access | Condition and encoding |
| --- | --- | --- | --- |
| `0x4080c6` | `FUN_00407ce0` | store `bl` (0) to `+0xb08` | Reset; `ebx = 0` from `0x407cf8` (observed) |
| `0x4080ba` | `FUN_00407ce0` | store `bl` (0) to `+0xb09` | Reset |
| `0x4080c0` | `FUN_00407ce0` | store `bl` (0) to `+0xb8c` | Reset |
| `0x422c72` | `FUN_004229f0` | `c6 80 94 01 00 00 01`: `mov byte [eax+0x194],1` | Fun (selectors 7/8/9), row `i` special `== 0`. Loop `0x422bf4–0x422ca3`, executed after the reset loop at `0x422b07–0x422b3f` |
| `0x422c80` | `FUN_004229f0` | `88 88 95 01 00 00`: `mov [eax+0x195],cl` | Same loop, special `== 1`; `cl` is that value (1). Other values store nothing |
| `0x422201` | `FUN_00422290` | `mov byte [eax+0x194],1` | Selector 3 (Time Trial), same row rule, in loop `0x422188–0x422230` |
| `0x42220f` | `FUN_00422290` | `mov [eax+0x195],cl` | Same, special `== 1` |
| `0x422492` | `FUN_00422290` | `mov byte [ebp+0x194],1` | Selector 3, **unconditional**, loop `0x42245c–0x4224ac`; count 1 at `0x4222eb`, so it runs once before the observed `0x4224bd` |
| `0x42287e` | `FUN_00422290` | `mov byte [edi+0xb08],1` | Selector 3, **unconditional**, loop `0x42284a–0x422898` (after the observed call site; reachability unverified) |
| `0x40ed54`, `0x40ed60` | `FUN_0040ed20` | read `+0xb09`, store to `+0xb8c` | Protection copy. Called per vehicle from the Fun loop `0x422d02–0x422d2d` at `0x422d19` |
| `0x40e32d` | `FUN_0040d9b0` | read `+0xb08` | Collision source flag |
| `0x40cd95` | `FUN_0040c9f0` | read `+0xb09` | Ammo Up path (per earlier evidence) |

- **Observed (Fun input field):** the loop at `0x422bf4–0x422ca3` reads the
  row special at `[ebx-0x24]` (`0x422c6b`), where `ebx = input+0x40+0x6c*i`,
  so the field is row `R(i)+0x14`, with `R(i) = input+8+0x6c*i` and `input` the
  dispatcher's `[esp+0x8c]` (`lea edx,[esp+0x8c]` at `0x41af29`, `0x41af3a`,
  `0x41af4f`). Selector `7/8/9` is passed in descriptor `+0x368` as 0/1/2.
- **Observed (input source):** the 216-byte `rep movs` at `0x41ad55–0x41ad67`
  copies coordinator block `[ebp+0x33a0]` to `input+4`. So `R(i)+0x14` equals
  block row `i` at `+0x18`, that is `[ebp+0x33b8+0x6c*i]`. The copy fills only rows
  0 and 1 (216 = 2×108). Rows 2 and up, and their origin, were not traced.
- **Observed (writers of that field):** only constant `-1` stores were found.
  `FUN_0041bfa0` writes `mov [ebp+0x33b8],0xffffffff` at `0x41c02d`; it is
  called from `FUN_00419580` at `0x4192b2`, `0x4192e9`, `0x4198c7`, `0x41a119`
  and `0x41a4ee`. The reset loop in `FUN_00419580` writes `-1` to the same
  offset at `0x41a68d` for rows `k >= [ebp+0x304c]`. The row-id reset at
  `0x4190f5` and the `+0x33a8` reset at `0x419124` write other fields. No
  store of `0` or `1` to `0x33b8+0x6c*k` was found by displacement search or by
  scanning `lea`-based pointers into `0x33a4–0x33c4` for the next 60 instructions.
- **Inferred (corrected):** the row special is `R+0x1c`. The static writers store
  `0` there (`0x41c01b`, `0x41a68a`), so `0x422c72` runs for such a row, and
  `0x422c80` runs for a `1`. Whether a purchased or default Fun row reaches
  either value is not established. Earlier text said "always `-1`"; that was the
  wrong field (`R+0x18`), which both writers set to `-1`.
- **Unverified:** rep-movs copy-back (`0x41af84`) and the selector 1/5/6 copy-in
  (`0x41af25`, source output of `FUN_00421f10` at `[esp+0x428]`) also write the
  block. They were not traced for row `+0x18`, and the Fun path does not call
  `0x41af25`. Rows 2 and up, and the count `[input+0]`, were not traced. A
  computed-pointer writer not reached by the scans would change the conclusion.
- **Time Trial (observed stores, inferred execution):** `0x422492` and `0x42287e`
  set `+0xb08 = 1` unconditionally in count-1 loops of `FUN_00422290`, which is
  selector 3 (`FUN_0041ac40` jump table, value 3 at `0x41af88`). The row-conditional
  writer at `0x422201`/`0x42220f` is in `FUN_00421f10` (selectors 1/5/6) and reads
  `R+0x1c`. With one car there is no collision, so the Time Trial flag has no
  observable effect.
- **Purchased-item premise:** `FUN-MODE-RULE-STATIC.md` states that the purchased
  Active armor run **did not record** the protection byte. The `+0xb09` value
  and the charge of 1 are therefore not observed in any run. They come from the
  native fixture and the separately prepared protection-byte run.
- **Native mismatch to note:** the binary tests the special value with no level
  check. `fun_ram_booster_equipped` requires `level > 0` (`include/mcr/app/fun_loadout.hpp`).
  This cannot be checked statically, because the cell-to-row producer is not
  established.
- **Consequence:** the Ram-Booster branch (`J * 3`, no `−0.3`) remains
  implemented and tested natively, with **no** verified reachability in a Fun
  race. The Active armor charge from `+0xb09` is likewise unverified. Native
  code was not changed: the static evidence is not conclusive enough to adjust
  `fun_loadout` or `fun_apply_ram_booster`.

## Native implementation

- `include/mcr/simulation/vehicle_collision.hpp` and
  `src/simulation/vehicle_collision.cpp`: `refresh_vehicle_collision_geometry`
  (FUN_0040d850) and `resolve_vehicle_collision` (FUN_0040d9b0). Portable, no
  SDL. Store points use `float` (`fstp DWORD`) or `double` (`fstp QWORD`)
  rounding. x87 80-bit intermediates are approximated with double.
- **Not bit-exact** with the original. No runtime parity is claimed.
- Not called from `original_physics`. It is called only by the opt-in pair
  passes: the `CombatScenario` pairwise step (`CombatScenarioConfig::vehicle_collisions`,
  default off) and the Fun drive-loop pass `resolve_fun_vehicle_collisions`
  (`NativeOriginalDriveLoopOptions::fun_vehicle_collisions`, default off, not set
  by the race viewer). Solo play never runs a pair, so default sessions are unchanged.
- Garage carry-over (`include/mcr/app/fun_loadout.hpp`): `fun_ram_booster_equipped`
  returns `special.cell == 0 && special.level > 0`. `fun_apply_ram_booster`
  copies that into `OriginalVehicleState::fun_ram_booster_source`, and the race
  viewer calls it for Fun sessions. The field is read only by the two pair
  passes (`CombatScenario`'s adapter and `resolve_fun_vehicle_collisions`).
  `step_original_vehicle` never reads it,
  which `fun-session-lifecycle` checks (identical telemetry with the flag on and
  off). Fixture participants clear the flag.
  `src/app/frontend_profile.cpp` maps a saved special `>= 0` to
  `{level(special), 1}`, so Ram-Booster is cell 0 and Active armor cell 1.

## Tests

- `tests/simulation/vehicle_collision_test.cpp`, target `mcr_vehicle_collision_tests`,
  ctest name `vehicle-collision`. Checks: corners and AABB for yaw 0 and a
  quarter turn; dirty latch and separation; alive gate; height gate; head-on
  contact with hand-derived velocities (first `(2.7638, −0.2492)`, second
  `(7.2362, 0.2492)`), amount 15 each way and spark intensity 369; source
  flag (amount 45, intensity 1058); stationary overlap (zero amounts, no
  spark); protection window (15 applied, 45 blocked and consumes the charge);
  loadout helper and unchanged refill mapping.
- `tests/fun/fun_session_lifecycle_test.cpp`, ctest `fun-session-lifecycle`: the
  Ram-Booster flag is inert without collisions; defaults have no fixture,
  flag or collision; owner-only rear equivalence (`deploy` + `contact_pass`
  equals `step`); multiple sessions in one process reproduce standalone
  telemetry; exhaustion and refill for front and rear items; protection
  followed by a credited kill and a 120-update respawn.
- `tests/fun/fun_garage_transfer_test.cpp`, ctest `fun-garage-transfer`: all eight
  models, driven through the garage purchase and upgrade functions.
- The head-on expectations were re-derived by hand from the decoded formulas
  and agree with the implementation.
- Build and ctest results are recorded in the final report, not here.

## Runtime capture: two-driver Deathmatch (2026-12-07)

Labels: **observed** = read from the original's runtime bytes; **prepared** =
state established before the contact by a research-only shim switch; **inferred**
= derived from the observed values.

- **Fixture (observed route, zero damage injection).** `analysis/qa_harness/fun_duel_run.py`
  seeds two synthetic drivers (`Alpha` participant 0, `Bravo` participant 1), enters
  split-screen Deathmatch on world 41 through the original menus and starts the
  race. Participant 1 gets no input. Participant 0 is steered toward it by the
  heading controller of `fun_ctf_route_driver.py`, so the contact is a natural drive
  into a parked car. Reproduction: [QA-HARNESS two-driver section](../../docs/QA-HARNESS.md#two-driver-deathmatch-car-contact-mcr-13).
  Canonical `AsphaltDuell.exe` `75df2508...`, DAT `0ee5d9ef...`.
- **Runs.** `fun-duel-contact-b` (no prepared state) and `fun-duel-contact-ram0`
  (prepared: participant 0's `+0xb08 = 1` from tick 300, shim
  `FUN_PREPARE_RAM_BOOSTER`). Both contact at tick 468 and again at tick 497.
  `fun_collision_calls.bin` SHA-256 prefixes `d164f6b4` and `2444b93e`;
  `fun_duel_pose.bin` `3d77dedc` and `5974c760`. Ignored local captures under
  `analysis/raw/qa-harness/`.
- **Observed health and damage.** Contact b, tick 468: participant 1 `60 -> 56`
  (damage 4, cause 0), participant 0 `50 -> 48` (damage 2, cause 1). Tick 497:
  participant 1 `56 -> 50` (damage 6 in the original and in the native port; run b). Native `resolve_vehicle_collision` damage amounts equal the
  health drops in every contact row (4/2 and 6/0 for b).
- **Observed positions, yaw and grip.** Post-call `pos`, `yaw` and grip of both
  cars match the native port within `2.2e-8` in every contact row of both runs.
- **Observed velocity mismatch and its cause.** The first native version gave
  velocities `(-0.5981, -0.6537)` where the original gave `(-0.6178, -0.7797)` for
  the first car (second car the opposite error). Fitting the original's
  velocity change as `e * D` (D = the `e = 1` form of the impulse term) gives
  `e = 0.585366` for both victims with residual about `1e-8`. The native code used
  the static two-value step (`e = 0.45` for `c <= 0`). **Fix:** `x = c` for `c < 0`
  (`e = 0.95 + 0.5c`, `c = -0.729268` at tick 468). `c > 0` keeps `x = 0`
  (inferred from the static reading). NaN keeps `x = -1` (unobserved).
- **Observed Ram-Booster branch (prepared state).** With participant 0's source
  flag set, the victim-zero damage at tick 468 is `22` (original health `60 -> 38`)
  and the native port gives `22`. The tick-497 contact gives `6` in both. This
  confirms the tripled, un-offset impulse path through `FUN_0040ef00`. It does
  **not** test whether the garage ever sets the flag: that remains open item 1.
- **Not captured.** Spark (`FUN_00443e10`), other masses, speeds and angles, and
  the separate `c > 0` branch. The collision probe records only pairs within 3
  units, and this pair approached head-on from one direction.
- **Shim.** `FUN_COLLISION_TRACE=1` (call-through at `0x4202bd`, `FUN_0040d9b0`),
  `FUN_PREPARE_RAM_BOOSTER` / `FUN_PREPARE_RAM_TICK` (research only). Both are gated
  and absent from normal runs. Native comparison: `analysis/qa_harness/collision_compare.py`
  with `collision_native_replay.cpp`. Tests: `captured-original-contact` regression in
  `tests/simulation/vehicle_collision_test.cpp` (tick 468 inputs and original outputs); head-on
  expectations updated to `e = 0.45077` (velocities `(2.7600, -0.2497)` and `(7.2400, 0.2497)`).

## Purchased Ram-Booster car-to-car contact (round 3, 2026-12-07)

Labels: **observed** = original runtime bytes or health rows; **prepared** = pose and keys
set by the pilot (the garage purchase is the only weapon or flag source); **inferred** = derived
from the observed rows.

- **Runs (observed).** Both use `fun_purchase_contact_run.py --model 4`, the duel fixture (two
  drivers, P1 bindings isolated), `FUN_COLLISION_TRACE=1`, end tick 700.
  `mcr13-ram-buy-m4-a` buys `--buy special:1` (Special tab (572,357), cell 1 (54,402), Ram-Booster).
  `mcr13-ram-control-m4-a` runs `--buy none` (the same route with no garage visit).
- **Prepared (both runs).** P0 is placed at `(4.852646, -3.5)` facing +Y at tick 499 (behind P1,
  which is parked at its grid pose facing +Y), with P0 throttle `500:640:0x01`. P1 has no keys.
- **Observed flag.** The pre-call `+0xb08` of P0 is **1** in the purchased run and 0 in the control
  at tick 598; P1 is 0 in both. The purchase sets the flag before the race, as in the solo runs above.
- **Observed contacts** (`collision_compare.py` on `fun_collision_calls.bin`; the routine's `this`
  car i is P1, so P1 is victim slot 0):

| Contact (tick) | Victim | Purchased | Control |
| --- | --- | --- | --- |
| 598 | P1 (slot 0, source P0) | 60 to 29; damage 31; impulse 3.0730 | 60 to 53; damage 7; impulse 0.7243 |
| 598 | P0 (slot 1, source P1) | 100 to 99; damage 1 | 100 to 99; damage 1 |
| 654 | P1 (slot 0) | 29 to 21; damage 8; impulse 0.7523 | no contact (impulse 0); stays 53 |
| 654 | P0 (slot 1) | no damage | no damage |

- **Observed, which flag is read.** The purchased run's victim P1 takes the tripled impulse, while
  the flagged car P0 takes the same damage (1) as in the control. The routine reads the **other**
  car's flag for each victim (`source.ram_booster` in `resolve_vehicle_collision`, static
  `0x40e32d`). The booster owner's own impulse is not tripled; the victim's is. A second contact
  in the purchased run (tick 654) also differs; that P1 was pushed further by the tripled impulse
  is **inferred** from the rows, not measured separately.
- **Native (routine, original pre-call bodies).** `analysis/qa_harness/collision_compare.py` with
  `collision_native_replay`: damage 31/1 and 7/1 at 598, 8/0 and 0/0 at 654 match. Post-call
  positions and yaw match exactly; velocities differ by at most 3e-8.
- **Native (integration).** `fun_pair_compare.py --collision` runs `CombatScenario` with
  `vehicle_collisions` on, the original's box offsets and masses, and the P0 flag from the original.
  P1 health is 60 to 29 (598) and 29 to 21 (654) in the purchased run and 60 to 53 in the control; P0
  is 100 to 99 in both. P0 and P1 position and velocity agree within 1e-7 on every tick 498..700.
  This path uses the steering anchor fix described in `MCR-13-PAIR-REPLAY-STEERING.md`; the
  trajectories agree only with that change.
- **Regression.** `tests/simulation/vehicle_collision_test.cpp` (`test_captured_original_ram_booster_contact`,
  asset-free, tick 598 bodies from the original) and `tests/fun/fun_rear_pair_asset_test.cpp`
  (`fun-rear-pair-local-asset`, the same pair through `CombatScenario`, plus the control).
- **Native change:** none. Every observed value matched without a code change in
  `vehicle_collision.*`; the native fix needed for these contacts is the steering anchor binding
  in `combat_scenario.*` (another agent's change, see the steering note).
- **Limits.** Two contacts, one pair, one speed; the spark (`FUN_00443e10`) is not compared; the
  `c > 0` branch is not exercised. Pilot budget used on this path: two of three.

## Static origin of the box extents and `+0xaa8` (2026-12-07)

Labels: **observed** = objdump of the pinned image or a bit-exact runtime value; **verified** = a
native test reproduces it; **inferred** = a reasoned step.

- **Observed, extents writers.** The only direct stores to `+0x800..+0x80c` are in
  `FUN_00408110` (`0x4081ca`, `0x4081e3`, `0x4081ef`, `0x40820e`). Its two callers are `0x41fd78`
  (in `FUN_0041fce0`) and `0x4228e2` (in `FUN_004229f0`). Both pass the first car (`this+0x234b8`)
  and the scale argument `17.6f` (`0x418ccccd`).
- **Observed, formulas.** `FUN_00408110` computes `s = 17.6f / 25.6f * 0.88f` (constants `0x45c42c`,
  `0x45c428`) and stores `+0x800 = s*minX`, `+0x804 = s*maxX`, `+0x808 = s*minY - mid` and
  `+0x80c = s*maxY - mid`, where `mid = float((minY + maxY)/2 * s)` is kept at `+0x7dc`.
- **Observed, bounds source.** `FUN_00417950` writes the bounds as `float(int32 * 1/2560)`
  (constant `0x45c628`) from the model object's words `+0x5c` (minX), `+0x94` (maxX), `+0x60`
  (minY) and `+0x7c` (maxY). The model object is `[this+0x22de0 + 4*[this+0x23ca4]]`. It also writes
  the heading vector (`+0x2b8`, `+0x2b4`, times 0.1) and a size scalar (`+0x2c8 + +0x2c4`, times 0.05).
- **Verified, DAT source.** `original_vehicle_collision_extents` (`src/simulation/original_physics.cpp`)
  takes the vertex min/max of the DAT payload, applies the same conversions and the same
  `FUN_00408110` arithmetic. Its result equals the captured `+0x800..+0x80c` bit for bit for all
  8 models and all 13 variants (104 of 104 pairs; asset-gated test `vehicle-collision-extents-local-asset`).
  The word-to-vertex identity is **inferred** from the native decoder comments; the bit match confirms
  the result. The midpoint cancels in `+0x808`/`+0x80c`, so the captures fix only the longitudinal span.
- **Observed, `+0xaa8` is the nominal speed.** `FUN_0040d440` writes it (solver output times 1.05f,
  see MCR-13-UPGRADE-FORMULAS.md). The pair routine reads it at `0x40e347` (`fld [ebx+0xaa8]`) and
  divides the impulse by `+0xaa8 / 2`, the same use as the barrier in `FUN_00409650`. The value equals
  `OriginalVehicleParameters::nominal_speed` bit for bit in all 12 purchased-upgrade runs. The name
  "mass" in `FunCollisionInputs` and `VehicleCollisionBody` is therefore a misnomer kept for the API.
- **Native.** `include/mcr/simulation/vehicle_collision_extents.hpp`: `original_collision_extents_from_bounds`,
  `original_vehicle_collision_extents`, `original_vehicle_collision_inputs` (extents plus nominal speed,
  with the purchased levels). Test `vehicle-collision-extents` (`tests/simulation/vehicle_collision_extents_test.cpp`):
  the eight captured lateral pairs are bit-exact, the longitudinal values agree within 1.5e-8 (asset-free,
  span-based), the twelve nominal-speed rows are bit-exact, and NaN bounds are rejected.
- **Viewer (opt-in).** `MCR_FUN_VEHICLE_COLLISIONS=1` in a Fun sandbox session with equipment sets the
  owner's inputs and `fun_vehicle_collisions`. Unset, the default session is unchanged.
- **Not shown.** No live race with the pass enabled has been captured against the original. The spark
  (`FUN_00443fc0`) is not compared, and hosted cars keep explicit inputs.

## Open unknowns

1. **The Fun setup writes `+0xb08`/`+0xb09` only when row `R(i)+0x14` is 0 or 1,
   and every writer found stores `-1` there.** The static producer of a garage cell in
   that field is still not found. At runtime the purchased Ram-Booster does set `+0xb08 = 1`
   (observed above), so the purchase reaches the flag; the static path is open. Active armor
   is observed in the solo runs and its car-to-car effect is not measured.
2. Computed-pointer and block-copy writers outside the scanned forms (rep-movs
   copy-back `0x41af84`, selector 1/5/6 copy-in `0x41af25`, rows 2 and up of the
   Fun input, and the count `[input+0]`) are not fully traced.
3. x87 precision is approximated; results are not bit-exact.
4. Runtime contact: **resolved for one pair and two contacts** (see the runtime
   section), and for a purchased Ram-Booster on the same pair (round 3 section). Still open:
   spark (the original's `FUN_00443e10`/`FUN_00443fc0` event was not compared), other speeds,
   angles and masses, the `c > 0` branch and the victim-zero spin. The Ram-Booster effect is
   now observed with a purchase (round 3), not only with a prepared flag.
5. The spin changes yaw only. Whether the original updates `+0x750`/`+0x758`
   elsewhere is not checked here.
6. A victim at zero radius from the centroid divides by zero in the spin term.
   The native code yields NaN. The original's behaviour is unverified.
7. The spark handle from `FUN_00443e10` is not modelled. The original skips
   `FUN_00443fc0` when the handle is negative. Callers must do the same.
8. The `+0xaa8` term is the nominal speed (see "Static origin" above), not a mass. The
   `FunCollisionInputs::mass` name is kept for the API. Its extents and nominal speed are now derived
   from the model payload and the purchased levels.
9. Constant `.rdata` addresses other than the seven in the table are not
   re-verified in this session.
10. REA Ghidra is unavailable. Re-running the decompilation through REA would
    cross-check this decode.

## Correction (late fixture finding)

The shim gives every local driver the same keyboard state. In `fun-duel-contact-b` and `fun-duel-contact-ram0` participant 1 therefore moved in lockstep with participant 0 once P0 drove, so it was **not** stationary. The measured collisions (health, velocity, damage source before/after) and the fitted restitution remain valid as observed contacts, but the geometry description 'steers into a parked participant' is wrong. With P1 bindings isolated (W/A/S/D/Z/X, `fun-contact-emp-c`) P1 stays at its grid pose.

## Observed: Ram-Booster and Active-armor flags in original runs (tick 504)

Source: the `fun_upgrade_car.bin` snapshots (`FUN_UPGRADE_TRACE`, car bytes
`0x700..0xb0f`) and, for `+0xb8c`, the `fun_upgrade_special.bin` snapshot (bytes
`0xb00..0xb8f`, same tick, added to the shim on 2026-12-07). The runs are in
`analysis/raw/qa-harness/`:

| Run | Setup | `+0xb08` (Ram-Booster) | `+0xb09` (Active armor) | `+0xb8c` (protection byte) |
| --- | --- | --- | --- | --- |
| `mcr13-upgrade-*` (Fun purchased-upgrade runs) | Fun, no special purchased, models 0-7 | 0 | 0 | not captured |
| `mcr13-upgrade-tt-m3`, `-tt-m5` | Time Trial (no garage) | 1 | 0 | not captured |
| `mcr13-special-ram-m2-a` | Fun, model 2, garage special cell 1 (Ram-Booster, 3300), levels 0/0/0 | **1** | 0 | 0 |
| `mcr13-special-armor-m2-a` | Fun, model 2, garage special cell 2 (Active armor, 4000), levels 0/0/0 | 0 | **1** | **1** |

- **Observed (answer to the purchased-Ram-Booster question):** a Ram-Booster bought
  through the original garage sets `+0xb08 = 1` in a Fun race at tick 504. The
  purchase used the Special tab (572,357) and cell (54,402), with the Fun
  options money set to high (`fun_upgrade_runtime.py --special 1`).
- **Observed:** Active armor sets `+0xb09 = 1` and the protection byte `+0xb8c = 1`
  (one charge), with `+0xb08 = 0`. Cell 2 in the garage is cell index 1 in the
  native loadout (`special.cell == 1`).
- **Observed:** the unpurchased Fun car has both bytes 0. The worry that a default
  row enables Ram-Booster on every Fun car did not occur.
- **Native agreement (no code change):** `fun_ram_booster_equipped` is
  `special.cell == 0 && level > 0`. The garage installs a special at level 1
  (`garage_buy_item`, no level bar) and never raises it, so the `level > 0` term
  is equivalent to "installed". `fun_front_refill_state` gives one protection
  charge for cell 1, which matches `+0xb8c = 1`. Both are covered by
  `fun-garage-transfer` (`tests/fun/fun_garage_transfer_test.cpp`) and
  `vehicle-collision` (`tests/simulation/vehicle_collision_test.cpp`).
- **Limits:** the byte writes were observed only at tick 504 of a solo Fun race.
  The collision effect of `+0xb08` is still unobserved: the native race loop does
  not step car-to-car collision in solo play, and the two-driver runs use the P0
  Ram-Booster only as a prepared flag. Jumpjets and Nitro (extra slot) were not
  run on this path (budget); `fun_extra.bin` would show their state.

## Purchased Ram-Booster separating contact (`mcr13-r213-ram-sep-a`, 2026-12-11)

- **Run:** `mcr13-r213-ram-sep-a` (`fun_purchase_contact_run.py --buy special:1 --model 4 --world 41 --pose-tick 499 --pose-um 4852646,-2490000,0,1570796,0,1000000 --p1-key 480:600:0x01`, pinned exe SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`).
- **Observed:** P0 (`+0xb08 = 1`, purchased) is posed behind P1 (moving `+y` from tick 480). At tick 500, P1 takes `60 -> 49` (11 damage, source 0; P0 unchanged at 100).
- **Native comparison (`fun_pair_compare.py --collision`):** 211 rows compared (`first_diff_tick: null` on health, X, Y, VX, VY for both P0 and P1; P0 max XY `2.53e-8`, P1 max XY `2.50e-16`).
