---
title: "MCR-13 car-to-car collision and Ram-Booster evidence"
summary: "Static x86 reconstruction of the pairwise car collision FUN_0040d9b0 and its geometry helper FUN_0040d850, the damage and impulse formulas, the Ram-Booster source flag and every observed store and read of the special fields. Standalone native port with deterministic tests; no runtime parity claim."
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
function. It is not called by the native race loop. Ram-Booster is equipped in
the garage and mapped to a loadout flag, but **no store that links the garage
special to the collision's source flag (`+0xb08`) is observed in the Fun race
setup**. The Ram-Booster branch is therefore implemented but unverified as a
gameplay path.

## Evidence basis and tool blocker

- **Observed:** REA `procedure_assembly` and `open_binary` returned
  `provider_unavailable`. The Ghidra runtime failed with a Java probe error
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
4. Restitution: `c = (rel·N_v)/|rel|`. `e = 0.95 + 0.5 * x`, where `x = −1`
   when `c <= 0` (NaN included) and `x = 0` otherwise. This gives 0.45 or 0.95.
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

Reads and stores were located by searching the disassembly for each
displacement in bracket form (`[reg+0xb08]`, `[reg+0xb09]`). The search does
not cover stores through computed pointers, `memcpy`, or `rep movs`.

| Address | Owner | Access | Note |
| --- | --- | --- | --- |
| `0x4080c6` | `FUN_00407ce0` | store `bl` (zero) to `+0xb08` | Reset block; `ebx` is zero from `0x407cf8` (observed) |
| `0x4080ba` | `FUN_00407ce0` | store `bl` (zero) to `+0xb09` | Reset |
| `0x4080c0` | `FUN_00407ce0` | store `bl` (zero) to `+0xb8c` | Reset |
| `0x42287e` | `FUN_00422290` | store `1` to `+0xb08`, unconditional | **Only nonzero store to `+0xb08` found.** Time-trial (selector 3) path |
| `0x40cd95` | `FUN_0040c9f0` | read `+0xb09` | Ammo Up path (per earlier evidence) |
| `0x40ed54` | `FUN_0040ed20` | read `+0xb09`, copy to `+0xb8c` | Protection copy |
| `0x40e32d` | `FUN_0040d9b0` | read `+0xb08` | Collision source flag |

- **Observed:** `FUN_004229f0` (Fun setup, selectors 7/8/9) has **no** store to
  `+0xb08` and none to `+0xb09`. Its direct body does not set either field.
- **Observed:** no nonzero store to `+0xb09` appears anywhere in the bracket
  search. The only writes are the zero reset at `0x4080ba`.
- **Observed:** `FUN_0040d440` (upgrade arithmetic) and `FUN_0040d1f0` (impact
  impulse) do not touch these fields.
- **Inferred:** the garage special (saved `special` value 0 = Ram-Booster,
  1 = Active armor) does not reach `+0xb08` or `+0xb09` through any direct
  store in the pinned image. Either a writer exists outside the displacement
  forms searched, or the Fun race does not use the garage special for these
  fields.
- **Unverified:** the Fun-race writer of `+0xb08` (Ram-Booster) and of `+0xb09`
  (special capacity, Active armor) is not found. The Time-trial store at
  `0x42287e` is the only nonzero one.
- **Consequence:** the Ram-Booster branch (`J * 3`, no `−0.3`) is implemented
  and tested natively, but its reachability in a multi-car Fun race is
  **unverified** in the pinned image. The same gap affects the protection charge
  for Active armor, which the native code currently injects.

## Native implementation

- `include/mcr/simulation/vehicle_collision.hpp` and
  `src/simulation/vehicle_collision.cpp`: `refresh_vehicle_collision_geometry`
  (FUN_0040d850) and `resolve_vehicle_collision` (FUN_0040d9b0). Portable, no
  SDL. Store points use `float` (`fstp DWORD`) or `double` (`fstp QWORD`)
  rounding. x87 80-bit intermediates are approximated with double.
- **Not bit-exact** with the original. No runtime parity is claimed.
- Not called from `original_physics` or the native race loop. It is called only
  by the opt-in `CombatScenario` pairwise step
  (`CombatScenarioConfig::vehicle_collisions`, default off). The solo race loop
  keeps it off: with one car there are no pairs, so a call would change nothing.
- Garage carry-over (`include/mcr/app/fun_loadout.hpp`): `fun_ram_booster_equipped`
  returns `special.cell == 0 && special.level > 0`. `fun_apply_ram_booster`
  copies that into `OriginalVehicleState::fun_ram_booster_source`, and the race
  viewer calls it for Fun sessions. The field is read only by
  `CombatScenario`'s collision adapter. `step_original_vehicle` never reads it,
  which `fun-session-lifecycle` checks (identical telemetry with the flag on and
  off). Fixture participants clear the flag.
  `src/app/frontend_profile.cpp` maps a saved special `>= 0` to
  `{level(special), 1}`, so Ram-Booster is cell 0 and Active armor cell 1.

## Tests

- `tests/vehicle_collision_test.cpp`, target `mcr_vehicle_collision_tests`,
  ctest name `vehicle-collision`. Checks: corners and AABB for yaw 0 and a
  quarter turn; dirty latch and separation; alive gate; height gate; head-on
  contact with hand-derived velocities (first `(2.7638, −0.2492)`, second
  `(7.2362, 0.2492)`), amount 15 each way and spark intensity 369; source
  flag (amount 45, intensity 1058); stationary overlap (zero amounts, no
  spark); protection window (15 applied, 45 blocked and consumes the charge);
  loadout helper and unchanged refill mapping.
- `tests/fun_session_lifecycle_test.cpp`, ctest `fun-session-lifecycle`: the
  Ram-Booster flag is inert without collisions; defaults have no fixture,
  flag or collision; owner-only rear equivalence (`deploy` + `contact_pass`
  equals `step`); multiple sessions in one process reproduce standalone
  telemetry; exhaustion and refill for front and rear items; protection
  followed by a credited kill and a 120-update respawn.
- `tests/fun_garage_transfer_test.cpp`, ctest `fun-garage-transfer`: all eight
  models, driven through the garage purchase and upgrade functions.
- The head-on expectations were re-derived by hand from the decoded formulas
  and agree with the implementation.
- Build and ctest results are recorded in the final report, not here.

## Open unknowns

1. **Fun-race writer of `+0xb08` and `+0xb09` is not found** (see above). The
   Ram-Booster branch and Active armor capacity are unverified in the race.
2. The bracket search misses computed-pointer and block-copy writes.
3. x87 precision is approximated; results are not bit-exact.
4. No runtime capture of a car-to-car contact, damage amount or spark.
5. The spin changes yaw only. Whether the original updates `+0x750`/`+0x758`
   elsewhere is not checked here.
6. A victim at zero radius from the centroid divides by zero in the spin term.
   The native code yields NaN. The original's behaviour is unverified.
7. The spark handle from `FUN_00443e10` is not modelled. The original skips
   `FUN_00443fc0` when the handle is negative. Callers must do the same.
8. The mass term (`+0xaa8`) name is inferred from its use in the impulse.
9. Constant `.rdata` addresses other than the seven in the table are not
   re-verified in this session.
10. REA Ghidra is unavailable. Re-running the decompilation through REA would
    cross-check this decode.
