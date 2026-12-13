---
title: "MCR-13 terrain and slope matrix (prepared-pose Original runs on worlds 42 and 43)"
summary: "Pinned-x86 reading of the ground-follow and edge-reflection routines, the world 42 and 43 ramp geometry, a weapon-by-terrain matrix labelled observed, prepared, static or inferred, and prepared-pose Original runs for front IDs 0-8, the clustermine fragments (ID 9) and a homing fixture target, compared with the native FunFrontProjectileWorld. The ground-expiry operand (D2) is the shot's own Z after the follow adjustment and agrees with the native; the owner-immunity contact predicate (D4) and the Quantumtorpedo reflection drift (D5) are resolved: D4 was the replay's vehicle model (model 2 instead of the original car's model 0), and D5 was float32 rounding where the original keeps extended precision."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - projectiles
  - terrain
  - mcr-13
---

# MCR-13: terrain and slope matrix

- Investigation date: 2026-12-07 (second session the same day).
- Canonical executable SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
  Canonical `datfile.dat` SHA-256:
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
  Both were re-hashed on the read-only mount `/mnt/asphalt` before the runs and matched.
- Method: `objdump -d -M intel` on the read-only executable, the native course dump
  (`course_graph_dump`) on the read-only DAT, and prepared-pose Original runs on the
  isolated Wine runner (section 6). The headless smoke test passed before the first
  session's runs (`analysis/raw/runtime-traces/mcr03/followup/20261207T144333Z-3380882`).
- Status: prepared (state-written) Original runs, not natural driving. Every run is
  instrumented (`FUN_TRACE=1`). Matches below are for the projectile state only.

Labels: **observed** (original runtime, a cited run), **prepared** (original run with
an explicit shim state preparation), **static** (read from pinned x86 or course data),
**inferred** (static conclusion no run checked), **unverified** (no evidence either way).

## 1. Definition fields and the operands of the two routines

Row layout: `definition = manager + ID * 0x38`. The ID is the signed byte at
projectile slot `+0x320`.

### 1.1 Ground routine `FUN_00412190` (RVA `0x12190`)

| Instructions (VA) | Field or constant | Effect |
| --- | --- | --- |
| `0x4122e2..0x4122f8` | row `+0x05` byte | Zero skips the ground-follow adjustment and jumps to `0x4123b9`. Non-zero runs the adjustment. |
| `0x41225f` | `call FUN_00412430` (height helper) | Runs on the containing-face path, before the adjustment. The table entry is unchanged by it (section 6.4). |
| `0x412321..0x41232d` | ID compare with `0x9`; `ds:0x45c544` (0.02f) for ID 9, `ds:0x45c600` (0.03f) otherwise | Ground offset: +0.02 for ID 9, +0.03 for every other ID (static reading; see D3). |
| `0x412333..0x412390` | `fild [manager+0x60bc]` (rate), `ds:0x45c380` (0.4f), speed `[slot+0x310]` | Approach limit `0.4 * speed / rate` per update. The adjusted value is stored back to the table entry (`fadd [ecx]` at `0x412384`, `fstp [ecx]` at `0x412386`). |
| `0x4123c0..0x4123ce` | `fld [eax+manager]` (table entry, `eax = 48*index + 0x300`) against `fcomp [esi+0x314]` (stored ground) | If the table entry is below the stored ground, `je` is not taken and the routine calls `FUN_004128f0` (`0x412410`) and sets lifetime `-1` (`0x412415`). |

**Operand (D2).** The table entry at `manager+0x300+48*index` is the slot's own Z
(the slot record starts at `manager+0x2f8+48*index`, and the index is the slot index).
The compare at `0x4123c0` reads it **after** the follow adjustment (`0x412384..0x412386`)
and before the expiry branch, so it is the post-adjust Z. The native compares the same
value, `p.z < new ground.height`, after its own adjustment. The earlier reading of this
entry as a "per-face float" is refuted (section 6.4, `index == slot` in all 331 rows).

The adjustment is applied only after a containing face is found (point-in-triangle loop
at `0x4121bc..0x412249`). Without one, the heightfield helper `FUN_0044cf80`
(`0x4123e9`) gives the ground, then the same comparison. The routine ends with
`ret 0x10` (`0x412424`).

### 1.2 Edge routine `FUN_00412ad0` (RVA `0x12ad0`)

| Instructions (VA) | Field or constant | Effect |
| --- | --- | --- |
| `0x412b51..0x412b60` | slot `+0x323` (current layer) vs face `+0x0c` | Face is a candidate only when layers match. |
| `0x412b68..0x412b6d` | face word `+0x06 + 2k` (neighbor `k`), signed | Only boundary edges (`< 0`) are tested. |
| `0x412cb3..0x412cc7` | row `+0x04` byte | Zero sends the hit to `0x412dbf` (non-reflecting branch). |
| `0x412cc4..0x412ccd` | face `+0x0d`, bit `0x02` | Bit set: reflect without the height test. |
| `0x412cd2..0x412cf1` | table entry `[48*index + 0x300 + manager]` minus slot `+0x314`, against double `ds:0x45c488` (0.05) | Bit clear: reflect only if the difference is below 0.05. The operand is **static** (same addressing as 1.1); the gate value was not probed. The open branch is exercised on course 10 (stored ground 0.5, slot Z 0.54); the closed branch is observed at trajectory level only (round 52; [MCR-13-LAYERED-TERRAIN.md](MCR-13-LAYERED-TERRAIN.md) section 5). |
| `0x412cf7..0x412db7` | slot `+0x2f8/+0x2fc` (XY), `+0x304/+0x308` (direction XY) | Reflection: the edge direction is normalised and the XY direction is reflected. Z and vertical direction are not changed here. |
| `0x412dbf..0x412e3a` | non-reflecting path; `call 0x4128f0` at `0x412e35`; `mov WORD [slot+0x326], 0xffff` at `0x412e3a` | Lifetime `-1` on contact, subject to the same bit-2 and height gates. |

The constant `ds:0x45c488` is the double `0.05`; `ds:0x45c358` is `0.0f`.

### 1.3 Owner-immunity contact predicate `FUN_0040a680` (RVA `0x0a680`)

The participant walk in `FUN_004117c0` calls it (`0x4118f8`). When the predicate is
**false** for the shot's owner car and the immunity byte is above zero, the byte is
decremented (`0x41191e..0x41192c`); when true, it is kept. The spawn value is set in
`FUN_00411390`: `rate / 20` (6) for a ground-following row, otherwise 1. The ground
adjustment of `FUN_00412190` is blocked while the byte is above zero and the adjustment is
<= 0 (the native gate is `adjustment >= 0 || owner_immunity == 0`).

The predicate reads the car's active byte `+0x795`, the position `+0x6f8/+0x700`, the
forward `+0x750/+0x758` and the aspect scale `+0x7e4`. It is true when the shot lies in
the vertical band `0 <= dot(shot - car, up) <= 0.05` and the segment from the previous to
the current shot position comes within the car's ellipse in mapped planar coordinates
(forward scaled by the aspect, lateral divided by 1.3). The ellipse is the car
record's `+0x7e0` radius, `+0x7e4` stretch and `+0x7e8` wheel radius, derived from the model
by `FUN_00408110`. For a flat car,
`original_projectile_vehicle_contact` and `apply_original_model_collision_ellipse` reproduce
the predicate; the tilted-car `up` vector (`FUN_0040c850`) is not verified.

### 1.4 Captured definition flags for the relevant IDs

Row values come from the MCR-12/MCR-13 notes
([FUN-MODE-RULE-STATIC](FUN-MODE-RULE-STATIC.md#captured-definition-triage-for-unsupported-front-weapons-2026-12-04),
[FUN-PLASMA-EDGE](FUN-PLASMA-EDGE.md), [FUN-MISSILE-ACCELERATION](FUN-MISSILE-ACCELERATION.md)).
The raw `fun_weapon_defs.bin` is not present in this checkout; the native table in
`fun_front_projectile_world.hpp` (`fun_front_weapon_definition`) is the second source.

| ID | Weapon | `+04` reflect | `+05` follow | `+06` homing | `+07` remove on vehicle | Speed | Accel | Damage | Lifetime input | Source |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 0 | Standard MG | 0 (native) | 0 (native) | 0 | 1 | 9 | 0 | 6 | cadence 24 | native table only |
| 1 | Homing | 0 | 1 | 1 | 1 | 4.5 | 4.5 | 40 | 0 | MCR-12 notes |
| 2 | **Plasma** | **1** | **0 (observed Z held)** | 0 | 1 | 4.5 | 0 | 30 | 4 (= 480) | notes for `+04/+06/+07`; follow consistent with the observed runs |
| 3 | Missile | 0 | 1 | 0 | 1 | 7.5 | 10 | 40 | 0 | MCR-12 notes |
| 4 | Laser | 0 (native) | 0 (native) | 0 | 1 | 6 | 0 | 20 | — | native table only |
| 5 | Swarmer | 0 | 1 | 0 | 1 | 4 | 5 | 20 | 0 | MCR-12 notes |
| 6 | EMP-Missile | 0 | 1 | 0 | 1 | 7 | 10 | 10 | 0 | MCR-12 notes |
| 7 | **Quantumtorpedo** | **1** | **1** | 0 | 1 | 7 | 5 | 100 | 6 (= 720) | MCR-12 notes |
| 8 | Disruptor | 0 (native) | 0 (native) | 0 | 0 (persists) | 7.5 | 10 | 20 | — | native table only |
| 9 | Cluster fragment | 1 (native) | 1 (native, hard-coded) | — | — | 0.2 | 0 | 6 | 360 | native `spawn_cluster`; observed in run `mcr13-w42-clustermine` |

## 2. Native comparison of the same fields

| Routine behaviour | Original (pinned x86) | Native (`fun_front_projectile_world.hpp`, `fun_projectile.hpp`) | Agreement |
| --- | --- | --- | --- |
| Ground-follow gate | row `+05` | `follows_ground` from the row table | matches (ID 2 false, ID 7 true) |
| Layer gate for edges | face `+0x0c` = slot layer | `face.layer != layer` skip | matches |
| Boundary-edge gate | neighbor word `< 0` | `neighbors[edge] >= 0` skip | matches |
| Reflect gate | row `+04` | `reflects_from_edges` | matches |
| Bit-2 bypass | face `+0x0d & 2` | `face_flags & 2` | matches |
| Height test (edge) | table entry minus slot ground `+0x314` vs 0.05 (1.2) | `p.z - shot.ground_height < 0.05` | **same operand by static addressing; not probed** (D1 open, no mismatch observed) |
| Follow offset | `0.03f`; `0.02f` for ID 9 (static) | `0.03F` for every follower | matches for ID 9 at runtime: fragments at Z 0.03 over ground 0.0 (D3) |
| Ground expiry | post-adjust table entry `<` stored ground `+0x314` (1.1) | `position.z < new ground.height` after the adjustment | **same operand and order** (D2 resolved); observed at tick 525 (Plasma) and 537 (world 43) |
| Owner-immunity decrement | predicate `FUN_0040a680` (1.3) | segment test against the model collision ellipse (`original_projectile_vehicle_contact`) | **matches** for a flat car once the model is the original car's (D4 resolved, section 5) |
| Reflection | XY only, normalised edge direction | XY only, edge direction | matches (Quantumtorpedo, world 42; section 6) |

## 3. Geometry survey (world = course resource; DAT read-only)

Method: `course_graph_dump /mnt/asphalt/datfile.dat <N>` for N in 40–51, then a per-face
tilt from the triangle normal, the boundary count (neighbor `< 0`), the layer and the
flag byte.

| World | Faces | Layers | Max tilt | Faces with tilt ≥ 2° | Boundary edges | Flag `0x02` faces | Notes |
| ---: | ---: | --- | ---: | ---: | ---: | ---: | --- |
| 40 | 2182 | 0: 2178, 1: 4 | 9.6° | 56 | 1708 | 8 (flat) | Only multi-layer course; z in −0.50..0.50 |
| 41 | 404 | 0: 404 | 0° | 0 | 242 | 0 | Flat, walls only (canonical world for prior runs) |
| 42 | 1034 | 0: 1034 | 18.5° | 144 | 698 | 4 (flat) | **Ascending ramp with side walls** (3.1) |
| 43 | 1092 | 0: 1092 | 18.5° | 96 | 846 | 16 (flat) | **Ramp with side walls at x = −2.871 and −3.871** (3.2) |
| 44, 45, 46, 48, 49, 50 | 236–1162 | 0 | < 2° | 0 | > 0 | 0 | Flat (wall-only) |
| 47 | 690 | 0 | not recorded (z 0 to 0.50) | 112 | 682 | 0 | Slopes with boundary faces; not classified |
| 51 | 292 | 0 | not recorded (z 0 to 0.50) | 4 | 284 | 0 | Few slopes; not classified |

Flag `0x02` never occurs on a sloped face in worlds 40, 42 or 43.

### 3.1 World 42 ramp

The side walls are the boundary edges at **y = 1.922** and **y = 3.422**; the strip is
1.5 wide, from x = 4.64 to 6.00. Vertex Z along the lower wall row: 0.000 at x = 4.641,
0.025 at 4.944, 0.057 at 5.096, 0.101 at 5.248, 0.149 at 5.390, 0.193 at 5.541,
0.225 at 5.693, 0.244 at 5.845 and 0.250 at 5.997. Faces 232–239 on the flat approach
are at z = 0. All faces in the strip have flags 0.

### 3.2 World 43 ramp (vertices 44–55 of the course dump)

The strip runs along +Y between the side walls at **x = −2.871** and **x = −3.871**.
Flat (z = 0) for y ≤ 4.068. Vertex Z along the wall rows: 0.0063 at y 4.219, 0.0253 at
4.371, 0.057 at 4.523, 0.101 at 4.675, then a plateau at 0.75 from y 6.618 (vertices 54,
55). All faces in the strip have flags 0. The pose (section 6.1) heads at yaw 1.2 rad
and meets the x = −2.871 wall near y ≈ 4.5, on the ramp.

## 4. Weapon-by-terrain matrix (second session, prepared runs)

> **Superseded.** The runtime columns below were recorded under the model-2 replay. The D4
> and D5 labels in them are resolved; the current results are in 6.3.

Columns: follow (static, row `+05`), reflect (static, row `+04`), and the runtime outcome
on the world-42 ramp and the world-43 ramp under the replay of that session (section 6.2, old).
"Expiry" names the routine that set lifetime −1 (observed). Max XY and Z are over ticks
504–1100 (602 ticks per run). The flat-ground column is not part of this session.

| ID | Weapon | Follow | Reflect | World 42 ramp | World 43 ramp | Expiry observed |
| ---: | --- | --- | --- | --- | --- | --- |
| 0 | Standard MG | no | no | **Match**: max XY 4.6e-9, Z identical | not run | ground routine, first at 514 |
| 4 | Laser | no | no | **Match**: max XY 4.9e-9 | not run | ground routine, from 519 |
| 8 | Disruptor | no | no | **Match**: max XY 5.0e-9 | not run | ground routine, from 540 |
| 2 | Plasma | no (Z held) | yes | **Match**: max XY 4.9e-9; removed at 525 by the ground routine | **Match**: max XY 2.4e-7; reached x = −2.889 (0.018 short of the wall) at tick 536; removed by ground at 537; **no wall contact** | ground routine, 525 (w42) and 537 (w43) |
| 7 | Quantumtorpedo | yes | yes | Match under the canonical replay (6.3, `mcr13-w42-quantum`): max XY 5.0e-9, Z 1.3e-7 (D4 resolved, section 5) | Match (6.3, `mcr13-w43-quantum`): max X 4.8e-7, Z 6.0e-8; reflects off the x = −2.871 wall at tick 569 | none (alive to 1100 on both) |
| 3 | Missile | yes | no | Match under the canonical replay (6.3, `mcr13-w42-missile`): max Z 8.9e-8 | not run | edge routine (first session) |
| 5 | Swarmer | yes | no | Match (6.3, `mcr13-w42-swarmer`): max X 4.8e-7, Z 3.0e-7; face rows match the slot index (6.4) | not run | edge routine (first session) |
| 6 | EMP-Missile | yes | no | Match (6.3, `mcr13-w42-emp`): max Z 8.9e-8 | not run | edge routine (first session) |
| 1 | Homing | yes | no | No target (`mcr13-w42-homing2`): match, max Z 7.4e-8. Fixture ahead (`mcr13-w42-homing-target`, 6.3): steering on 504–510 observed, match, max Z 6.7e-8 | not run | edge routine (first session) |
| 9 | Cluster fragments | yes (Z = ground + 0.03 observed) | yes | **Match**: 8 ID-9 slots from the mine expiry at 612 (mine index 29 at (4.2, 3.0, 0.01)); max 5.0e-9 | not run | not applicable (fragments) |

Answers for the GOAL.md §6 questions (Plasma and Quantumtorpedo, both geometries):

| Question | Plasma (ID 2) | Quantumtorpedo (ID 7) |
| --- | --- | --- |
| 1. Follows the ground? | No (observed: Z held at 0.04 while the ground rose to 0.046 on world 42 and 0.039 on world 43) | Yes (observed: Z = ground + 0.03 on the world-42 ramp; the world-43 Z reaches 0.78 on the plateau) |
| 2. Preserves its initial height? | Yes until removal (525 w42, 537 w43) | No; clamped to ground + 0.03 (observed) |
| 3. Changes vertical direction? | No (dz = 0 in all live rows) | Zeroed in the follow branch (observed dz = 0) |
| 4. Ground contact destroys it? | Yes (ground routine lifetime −1) | No (Z clamped up; alive to tick 1100 on both worlds) |
| 5. Wall contact destroys it? | Not exercised (removed before the wall on both worlds) | No (reflects; the height gate passes) |
| 6. Edge causes reflection? | Not exercised | Yes (world 42: 559, 627, ...; world 43: 569) |
| 7. Reflection XY only or also Z? | Not exercised | XY only (observed: dz = 0 after reflection) |
| 8. Uses the actual edge normal? | Yes (static) | Yes; native reflected direction agrees to about 1e-7 on world 42 |
| 9. Layer transition? | No (layer 0) | No (layer 0) |
| 10. Face flags change the outcome? | Not exercised | Not exercised (flag 0 on ramp faces) |

Static conclusion (updated): the user's hypothesis (Plasma does not follow slopes;
Quantumtorpedo follows slopes and reflects) is **supported** by the observed runs on
both geometries for the follow behaviour. Plasma's wall bounce on a slope is still
**not exercised**: its shot is removed by the ground routine before the world-43 wall.

## 5. Discrepancy candidates

- **D1, height operand in the edge gate: operand static, gate value not probed (status 2026-12-11).**
  The edge gate addresses the table entry as in 1.1, and its operand is decoded statically (1.2).
  No edge-gate mismatch was observed in any reflection run (world 42 and world 43 Quantumtorpedo,
  course-10 Plasma). The open branch is exercised by the course-10 deck walls (stored ground 0.5,
  slot Z 0.54, difference 0.04 below 0.05; reflections at ticks 524 to 605). The closed branch is
  observed only at trajectory level (round 52, tick 526, z 0.554 over ground 0, shot live, direction
  unchanged). A direct probe of the gate value is not done.
- **D2, ground expiry: resolved as the same operand and order (observed).** The compare
  at `0x4123c0` reads the post-adjust table entry (slot Z) against the stored ground.
  Observed at tick 525 (Plasma, world 42): slot Z 0.04, stored ground before the routine
  0.038532, height helper return 0.045739, lifetime 459 → −1. The native removes it on the
  same tick because `0.04 < 0.045739`. Section 6.4 holds the probe rows.
- **D3, ID-9 ground offset: closed.** Fragments of the observed clustermine run sit at
  Z 0.03 over ground 0.0 (tick 613), matching the native `+0.03`. The static `+0.02`
  reading is not the runtime value.
- **D4, owner-immunity contact (resolved: harness model, not projectile logic).** The
  mismatch came from the replay, which loaded vehicle model 2 (variant 8). Its collision
  ellipse (radius 0.0603818, stretch 0.402679) is not the prepared run's car. The original
  car is model 0; its ellipse equals the launch snapshot words (`fun_launch_car.bin`
  `+0x7e0/+0x7e4/+0x7e8` = 0.0452568382, 0.50728476, 0.0166375022), which the native
  `apply_original_model_collision_ellipse` reproduces for model 0. The native decrement
  (1.3) and the gate were already the original's. With model 0 the owner byte and the Z at
  511 agree with the original:

  | Run | Original immunity, ticks 504–510 (`fun_proj_state.bin` +0x2A) | Native immunity, ticks 504–510 | Z at 511 (original / native) |
  | --- | --- | --- | --- |
  | w42 Quantumtorpedo | 6, 5, 4, 3, 2, 1, 0 | 6, 5, 4, 3, 2, 1, 0 | 0.035556 / 0.035556 |
  | w42 Missile | 6, 5, 4, 3, 2, 1, 0 | 6, 5, 4, 3, 2, 1, 0 | 0.034444 / 0.034444 |
  | w43 Quantumtorpedo | 5, 4, 3, 2, 1, 0 (504–509) | 5, 4, 3, 2, 1, 0 (504–509) | Z at 510: 0.035694 / 0.035694 |

  The earlier w43 "original 5, native 6" entry and the model-2 Z mismatches came from the
  wrong ellipse. Regression: `tests/fun/fun_projectile_original_trace_test.cpp` (immunity 6 at
  504, 0 after 510, Z at 511) and `analysis/qa_harness/fun_proj_compare.py` (selects the
  model from the snapshot).
- **D5, float drift after reflection (resolved).** Quantumtorpedo on world 42 drifted to
  2.0e-5 in Y at tick 699 (original 6.553636). The original computes the step (speed / 120),
  the normal's y component, `f1`, `f2` and the advanced position in x87 extended precision,
  rounding only on store (`FUN_00412ad0` 0x412cf7..0x412db7 for the reflection, and
  `FUN_00411b40` 0x411d9a..0x411dc2 for the advance). The native now keeps those expressions
  in `long double`, and stores the normal's x component, the reflected direction, the step
  and the position as `float`, as the original does. Current Y at 699 is within 5e-9 of the
  original on world 42 and 4.8e-7 max on X for world 43. Platform: `long double` is the
  80-bit x87 format only on GCC and Clang for x86; on MSVC it is `double`, so the last ulp
  can differ there. Reflection and advance were changed together; their separate
  contributions were not ablated.

Launch yaw (unchanged): the commanded yaw 0.4 rad becomes 0.3999855 rad in the original
car before the fire. The native is fed the recorded car words, so this is a replay-input
fact, not a shot discrepancy.

## 6. Runtime status (prepared-pose runs, 2026-12-07)

### 6.1 Prepared poses

- World 42: pose `4200000,3000000,0,400000,921061,389418` micro-units
  (`x,y,z,yaw µrad,fx,fy`), applied before the original update at coordinator tick 499.
  Front slot 1 gets one round and interval −1, and a front-1 key (`KEY=500:620:0x40`) is
  held; the original samples input on the 6-tick poll, so the first press acts at tick
  504. The clustermine run instead prepares rear ID 4 (`FUN_PREPARE_REAR=5`, mask `0x80`).
- World 43: pose `-3370000,3200000,0,1200000,362358,932039` (manifest `pose_um_x_y_z_yaw_fx_fy`,
  applied at tick 499). Yaw 1.2 rad, so the shot heads toward the x = −2.871 wall on the ramp.
- Route: `fun_ctf_route_driver.route_clicks(world, "ctf")`, batch mode, `FUN_TRACE=1`,
  `ALLOW_FALSE_START=1`, `MAX_SIM_TICKS=1110`, state trace 499–1100.
- Homing fixtures (`FUN_HOMING_TARGET_PROBE=1`): default fixtures lie behind the shot and
  do not steer it (6.4). The run `mcr13-w42-homing-target` sets
  `FUN_HOMING_TARGET_XY=5600000,3900000,5800000,-1800000,5480000,-3000000` (fixture 1
  ahead, fixtures 2 and 3 behind). Guidance only; no hit and no damage.
- Clustermine: the rear mine record comes from `fun_rear_objects.bin` (kind 4); its expiry
  set the fragments at tick 612 (`clustermine_expiry`: index 29, position (4.2, 3.0, 0.01),
  `position_tick` 611).

### 6.2 Native replay (`fun_proj_native_replay.cpp`, second session changes)

- Trigger priming: the replay runs ticks 0 to `pose_tick − 1` with no shot in flight.
  The MG trigger's cadence counter needed this: without it the native MG first fired at 522,
  the original at 504.
- Owner contact: the vehicle model is selected from the launch snapshot. The compare
  script reads the car's `+0x7e0/+0x7e4/+0x7e8` words from `fun_launch_car.bin`, runs the
  replay with `FUN_PROJ_PRINT_ELLIPSE=1` for models 0–7, and requires exactly one model whose
  derived ellipse matches. It passes that index as `FUN_PROJ_VEHICLE_MODEL` and records
  `vehicle_model` and `snapshot_ellipse` in `compare_summary.json`. Every stored run selects
  model 0. The car is the recorded tick-503 pose (`native_car_source`).
- Opt-in inputs: homing fixtures (`FUN_PROJ_HOMING_FIXTURES`, `FUN_PROJ_HOMING_XY`) and the
  clustermine spawn (`FUN_PROJ_CLUSTER_TICK`, `FUN_PROJ_CLUSTER_POS`).
- The `immunity` column (native owner immunity) is printed for diagnosis.

### 6.3 Results (canonical replay, ticks 504–1100 unless noted)

| Run | World | Weapon | Shim SHA-256 (prefix) | Runner exit | Result (first mismatch; max) |
| --- | ---: | --- | --- | ---: | --- |
| mcr13-w42-mg | 42 | 0 | 80a97c81 | 0 | match; max XY 4.6e-9 |
| mcr13-w42-laser | 42 | 4 | 80a97c81 | 0 | match; max XY 4.9e-9 |
| mcr13-w42-disruptor | 42 | 8 | 80a97c81 | 0 | match; max XY 5.0e-9 |
| mcr13-w42-swarmer | 42 | 5 | 80a97c81 | 0 | match; max X 4.8e-7, Z 3.0e-7 |
| mcr13-w42-emp | 42 | 6 | 80a97c81 | 0 | match; max Z 8.9e-8 |
| mcr13-w42-missile | 42 | 3 | 80a97c81 | 0 | match; max Z 8.9e-8 |
| mcr13-w42-plasma | 42 | 2 | 80a97c81 | 0 | match; max XY 4.9e-9 |
| mcr13-w42-quantum | 42 | 7 | 80a97c81 | 0 | match; max XY 5.0e-9, Z 1.3e-7 |
| mcr13-w42-homing | 42 | 1 | 80a97c81 | 1 | **invalid run**: pose not applied, race not entered; no state file; replaced by `homing2` |
| mcr13-w42-homing2 | 42 | 1 | 1cadb7a4 | 0 | match; max Z 7.4e-8 |
| mcr13-w42-homing-probe | 42 | 1 | 1cadb7a4 | 0 | match; trace identical to `homing2` (no steering with the default fixtures) |
| mcr13-w42-homing-target | 42 | 1 | bf5d0a00 | 0 | match; steering 504–510 observed; max Z 6.7e-8 |
| mcr13-w42-clustermine | 42 | ID 9 (rear 4) | 1cadb7a4 | 0 | match; 8 slots, expiry 612, max 5.0e-9 |
| mcr13-w42-plasma-face | 42 | 2 | 1cadb7a4 | 0 | match; state trace byte-identical to `mcr13-w42-plasma` (hook inert) |
| mcr13-w42-plasma-try2 | 42 | 2 | 339c4649 | 0 | match; max XY 4.9e-9 |
| mcr13-w42-quantum-face | 42 | 7 | 1cadb7a4 | 0 | match; same as `mcr13-w42-quantum` |
| mcr13-w42-swarmer-face | 42 | 5 | 1cadb7a4 | 0 | match; 331 face rows, ticks 504–568; index equals slot in all rows |
| mcr13-w43-plasma | 43 | 2 | 1cadb7a4 | 0 | match; max X 2.4e-7; removed at 537 (ground) |
| mcr13-w43-quantum | 43 | 7 | 1cadb7a4 | 0 | match; max X 4.8e-7, Z 6.0e-8; reflects on the ramp wall at 569 |

Each run was compared with `fun_proj_compare.py` (602 ticks from the first live tick 504,
tolerance 2e-5, vehicle model 0). The `plasma-try2` and `homing-probe` rows were added to
the table in this pass; the earlier model-2 numbers are superseded.

Runs are in the ignored `analysis/raw/qa-harness/<name>/` directories (`manifest.json`,
`qa-io/fun_proj_state.bin`, `fun_proj_ground_calls.bin`, `fun_proj_edge_calls.bin`,
`fun_proj_face_calls.bin`, `fun_rear_objects.bin`, `fun_homing_target.bin`,
`compare_summary.json`, `native_replay.csv`).

The earlier note (first session) reported Missile and Quantumtorpedo as "all 602 ticks
match" on world 42. That used the fallback replay parameters. Under the canonical replay
those runs show the D4 divergence at tick 511. The canonical result is the one the viewer
path produces, and it is the result recorded above.

### 6.4 Face-probe runs (D2 operand)

- Shim: `FUN_FACE_TRACE=1` installs a call-site hook at `0x41225f` (call to
  `FUN_00412430`). The hook is inert: the state trace of `mcr13-w42-plasma-face` is
  byte-identical to `mcr13-w42-plasma`.
- Row layout (`fun_proj_face_calls.bin`, 32 bytes): tick, slot index, the third argument
  (which equals the slot index), table entry before the call, returned height, stored
  ground before the routine, table entry after the call, reserved.
- Plasma: 22 rows, ticks 504–525. At 524 the helper returns 0.038532; at 525 it returns
  0.045739 with stored ground 0.038532 before the routine and the table entry 0.04 before
  and after the call. Lifetime 459 → −1 at 525.
- Swarmer: 331 rows, ticks 504–568. The table entry is the same before and after the
  helper call in **all 331 rows**, so the height helper does not change it. At tick 511 the
  table entry is 0.04 before and after the call, while the state trace shows 0.035556
  after the routine: the follow adjustment (1.1) is applied after the call and before the
  compare at `0x4123c0`.

### 6.5 Limits

- Every shot is prepared (pose and slot written by the shim). The car is held at its
  recorded state; hits on other participants are not modelled, except the fixture target,
  which is guidance-only.
- Owner-immunity contact was confirmed against the original immunity bytes and Z values on
  the w42 Quantumtorpedo, w42 Missile and w43 Quantumtorpedo runs. The predicate's planar
  test is verified for flat cars only.
- The first session's Missile, Plasma and Quantumtorpedo numbers were recomputed under the
  canonical replay in this session (6.3).
- One pose per world, one approach direction. Natural driving onto the ramp, other slopes
  (47, 51), layers, bridges, moving targets and multi-participant hits remain unverified.

## 7. Open items

- Resolved (2026-12-07): `CombatScenario` previously built vehicle parameters with
  `from_model_index` and no collision ellipse, so its owner-contact predicate used the
  fallback circle (0.135 radius, 1.5 stretch). Participants now require a collision
  ellipse from their model payload (`combat_collision_ellipse`, the same
  `apply_original_model_collision_ellipse` the viewer uses), and
  `tests/fun/combat_scenario_test.cpp` covers an offset target that the ellipse misses and
  the circle hits. The shared front state is in `src/simulation/fun_participant_combat.cpp`.
- Tilted car: the native `up` vector comes from roll and pitch; the `FUN_0040c850` tilt
  behaviour is not verified. Every prepared run is flat.
- Contact point in `FUN_00412650`: how the contact anchors are used after the predicate is
  not decoded.
- D5: reflection and advance were changed together; a separate ablation is not done.
  Platform behaviour of `long double` is documented in 5.
- D1: probe the edge-gate table entry directly (not done).
- Resolved (2026-12-11, [MCR-13-SLOPE-FIRING.md](MCR-13-SLOPE-FIRING.md)): Plasma's wall contact on
  a slope is observed in three prepared course-43 runs. Under the open gate it reflects at the wall
  (tick 521, margin 0.020, and tick 519 on the pitched ramp, margin 0.045). Under the closed gate
  (the flat plateau shot, Z 0.79 over ground 0) it passes the wall without reflection.
- Moving Homing targets were tested separately in the [multi-target runs](MCR-13-HOMING-MULTI-TARGET.md).
- The `+05` value for ID 2 is not re-read from `fun_weapon_defs.bin`.
- Nothing in this note covers consecutive ricochets, impact impulse or damage attribution.
  Airborne firing on a slope is observed for IDs 1 and 3-8 in [MCR-13-SLOPE-FIRING.md](MCR-13-SLOPE-FIRING.md).
- Bridges: course 10 (layer-1 deck over layer-0 roads) is observed in
  [MCR-13-LAYERED-TERRAIN.md](MCR-13-LAYERED-TERRAIN.md). World-40 overpasses are blocked: no
  menu route reaches them, and the 2026-12-11 attempt did not apply its pose (section 6 there).
- Resolved for IDs 0-8 (2026-12-11, [MCR-13-SLOPE-FIRING.md](MCR-13-SLOPE-FIRING.md), 48 runs,
  all matched): firing down into a slope (pitched ramp), up from a slope, airborne on a slope, and
  at the wall-end vertex. Still open: the exact-vertex hit (the shots reflect 0.005 and 0.024 beyond
  the vertex), the contact edge identity (not logged by the Original), and cluster fragments (ID 9).

## 8. Consolidated weapon-by-terrain matrix (2026-12-11)

Labels per cell: **O** observed in an Original run or a cited observed trajectory (native match
status as cited), **S** static only (the flag columns, from the row `+04` and `+05` bytes),
**U** untested. Cells were filled only from the cited notes below; no cell was inferred from a
neighbour.

| ID | Weapon | Follow (S) | Reflect (S) | Flat | Ramp | Crest | Bank | Edge contact | Layered (course 10) | Overpass (world 40) | Airborne | Down into slope | Up from slope | Corner or vertex | Near boundary |
| ---: | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | Standard MG | no | no | O [s] | O [a] | O [u] | O [u] | O [r] | O [u] | U | O [f] | O [n] | O [o] | O [p] | O [x] |
| 1 | Homing | yes | no | O [s] | O [a] | O [v] | O [v] | O [d] | O [v] | U | O [q] | O [n] | O [o] | O [p] | O [x] |
| 2 | Plasma | no | yes | O [b] | O [a] | O [c] | O [e] | O [g, m] | O [h] | U | O [i] | O [n] | O [o] | O [p] | O [j] |
| 3 | Missile | yes | no | O [t]  | O [a] | O [u] | O [u] | O [d] | O [u] | U | O [q] | O [n] | O [o] | O [p] | O [x] |
| 4 | Laser | no | no | O [t]  | O [a] | O [u] | O [u] | O [k] | O [u] | U | O [q] | O [n] | O [o] | O [p] | O [x] |
| 5 | Swarmer | yes | no | O [t]  | O [a] | O [u] | O [u] | O [d] | O [u] | U | O [q] | O [n] | O [o] | O [p] | O [x] |
| 6 | EMP-Missile | yes | no | O [t]  | O [a] | O [v] | O [v] | O [d] | O [v] | U | O [q] | O [n] | O [o] | O [p] | O [x] |
| 7 | Quantumtorpedo | yes | yes | O [t]  | O [a] | O [c] | O [e] | O [g, m] | O [h] | U | O [q] | O [n] | O [o] | O [p] | O [x] |
| 8 | Disruptor | no | no | O [t]  | O [a] | O [v] | O [v] | O [r] | O [v] | U | O [q] | O [n] | O [o] | O [p] | O [x] |
| 9 | Cluster fragments | yes | yes | O [t] | O [a] | O [v] | O [v] | O [l] | O [v] | U | U | O [w] | O [w] | O [w] | O [x] |

Counts (2026-12-11, after citation [x]): **109 of 120 cells observed**. This counts observations only. The remaining 11 untested cells are the 10 blocked world-40 overpass cells and 1 airborne rear-mine cell gated by `0x40b16e`. Earlier counts: 100 of 120 (citation [w]), 97 of 120 (citation [v] reruns), 95 of 120 (citation [v]), 85 of 120 (citation [v] initial), 73 of 120 (citation [u]). The 12 cells added by citation [u] (crest, bank and layered for IDs 0, 3, 4, 5) are included. The flat column for IDs 3 to 9 was added later on 2026-12-11 (section 9, citation [t]); the earlier 66 figure below excludes it. This count includes the four cells added on
2026-12-11: flat ground for IDs 0 and 1 (section 9, citation [s]) and the edge cells for IDs 0 and 8 (citation [r]). The 2026-12-11 slope-firing pass
([MCR-13-SLOPE-FIRING.md](MCR-13-SLOPE-FIRING.md)) added 34 cells (Down, Up and Corner for IDs 0-8, and
Airborne for IDs 1 and 3-8). The follow and reflect columns are static
flags, not runtime outcomes; the runtime outcome of each flag is in the case columns.

Citations (O cells):
- [a] Prepared world-42 and world-43 ramp runs (section 4 and 6.3 above, `mcr13-w42-*`, `mcr13-w43-*`).
  Ramp expiry and matches as listed there; Missile climbing the world-43 ramp to tick 634 is round 189
  ([MCR-13-TERRAIN-COVERAGE.md](MCR-13-TERRAIN-COVERAGE.md)).
- [b] Plasma five bounces on flat ground, world 41 (`mcr13-t-w41-plasma-bounce-a`, parity matrix row 2).
- [c] Crest: Quantumtorpedo ascent, plateau and descent on world 47 (round 45); Plasma expiry on rising
  ground at tick 601 (round 51).
- [d] Edge-routine removal or reflection, first session (section 4, expiry column; matched in 6.3).
  For the cluster fragments, three ID-9 reflections in a prepared cluster position match native
  XYZ, direction and lifetime through tick 719 (FUN_00412ad0 row in `docs/FUNCTION_MAP.md`).
- [e] Bank: Plasma lateral bank on world 47, expiry at 586 (round 22); Quantumtorpedo direction reversal
  at 563 (round 23); banked boundary reflections for both (rounds 63-64).
- [f] Airborne machine-gun boundary crossing and ground expiry (round 53).
- [g] Edge contact: Quantumtorpedo reflections on world 42 (559, 627) and the world-43 wall (569)
  (section 4); course-10 Plasma deck-wall reflections (524-605; `MCR-13-LAYERED-TERRAIN.md` section 5);
  banked boundary (rounds 63-64); oblique Plasma reflections (round 204).
- [h] Course 10 layer switch 1 to 0 at tick 607 (`mcr13-c10-quantum-deck-a`, `mcr13-c10-plasma-deckwall-c`);
  the layer-1 Quantumtorpedo is not reflected by the layer-0 roads it passes under.
- [i] Airborne Plasma boundary crossing on world 41 (round 52).
- [j] Near boundary: prepared world-43 Plasma reached x = -2.889, 0.018 short of the wall at tick 536,
  removed by the ground routine at 537, no wall contact (section 4).
- [k] Laser edge removal at world-41 ticks 545 and 547 (`docs/FUNCTION_MAP.md` row for `FUN_00412ad0`).
- [l] Cluster fragments (see [d]).
- [m] Plasma and Quantumtorpedo at a slope wall, 2026-12-11 (prepared course-43 runs, 48 matched
  runs in [MCR-13-SLOPE-FIRING.md](MCR-13-SLOPE-FIRING.md)): open gate (Plasma reflects at tick 521,
  margin 0.020), closed gate (Plasma passes the flat wall, Z 0.79 over ground 0, alive to 900), the
  Quantumtorpedo reflection at tick 620, and the pitched-ramp wall reflections (ticks 519 and 541).
- [n] Down into slope, 2026-12-11: the pitched ramp (car dz -0.20), all nine IDs. Plasma descends,
  reflects at tick 519 and expires by ground at 541; the level plateau shot over a falling slope is
  also matched (SLOPE-FIRING sections 2 and 3).
- [o] Up from slope, 2026-12-11: the pitched ramp (car dz +0.30), all nine IDs. Plasma keeps dz +0.3031
  and climbs past the plateau edge; Quantumtorpedo reflects at tick 637 (SLOPE-FIRING section 3).
- [p] Corner or vertex, 2026-12-11: the flat car aimed at the wall-end vertex (-2.8713, 4.0676), all nine
  IDs. Plasma reflects at tick 533 (0.024 beyond the vertex); Quantumtorpedo at tick 562 (0.005 beyond).
  The edge identity is inferred from the wall position (SLOPE-FIRING section 3).
- [q] Airborne on a slope, 2026-12-11: the car 0.40 above the ramp, IDs 1 and 3-8 (IDs 0 and 2 are
  already observed under [f] and [i]). Plasma reaches the plateau edge and expires by ground at 538
  (SLOPE-FIRING section 3).

- [r] Edge removal from the vertex-aimed shot, existing 2026-12-11 course-43 runs `mcr13-t43-corner-w0-a`
  and `mcr13-t43-corner-w8-a` (402 ticks matched, expiry attribution `edge`): the edge routine
  (`FUN_00412ad0`) removes the MG at tick 518 and the Disruptor at tick 545. Neither logs a reflection. The
  contact edge is inferred from the wall at the vertex (SLOPE-FIRING section 3). A plain edge hit away from
  a vertex is not run for these two IDs.

- [s] Flat ground, 2026-12-11, world 41 (section 9): the MG flies over flat ground for 11 ticks and the edge
  routine removes it at tick 515; the Homing shot (no fixture target) flies 50 ticks and is removed by the
  edge routine at tick 554. Both match the native replay (602 ticks compared).

- [t] Flat ground, 2026-12-11, world 41, IDs 3 to 9 (section 9): all seven runs match the native replay for 602
  ticks with no field or count mismatch; edge-routine removal at tick 541 (Missile, EMP), 520 (Laser), 551 to 554
  (Swarmer), 541 and 542 (Disruptor); the Quantumtorpedo reflects and stays alive to tick 1100; the ID-9 cell is
  the rear mine (clustermine expiry 612, fragments live to 972).

- [u] Crest (world 47, pose `0,2400000,0,0,1000000,0`), bank (world 47, pose `5000000,2200000,269231,1570796,0,1000000`)
  and layered (course 10 via `--course-resource 10`, pose `500000,1750000,500000,0,1000000,0`), IDs 0, 3, 4, 5,
  2026-12-11, shim prefix `84219285`, runs `mcr13-w47-crest-w{0,3,4,5}-a`, `mcr13-w47-bank-w{0,3,4,5}-a`,
  `mcr13-c10-deck-w{0,3,4,5}-a` (12 prepared runs, all matched by `fun_proj_compare.py`, no field or count
  mismatch, max XY 4.8e-7 (Swarmer, within 2e-5), max Z 1.5e-7). Observed expiries: crest MG ground at 552, Laser
  ground at 576, Missile edge at 673, Swarmer edge 759 to 798; bank MG ground 545, Missile edge 549, Laser ground
  563 and 565, Swarmer edge 563; course 10 MG edge 610, Missile edge 664, Laser edge 661 and 662, Swarmer edge
  at 679 and 682 for two slots with one dy sign flip (slot 0, tick 682, a reflection in the layer-0 area) and the
  rest alive at 700. Layer byte stayed 0 at the last row in all course-10 runs (start layer 1 to 0 switch not
  separately tabulated). Limit: one lane per terrain, 402 or 202 ticks compared, no moving targets.

- [v] Crest, bank and layered cells for IDs 1, 6, 8 and 9 (rear mine), 2026-12-11, shim prefix `84219285`,
  same poses as [u] (except `bank-w9-rear-b` grounded at `z = 255308`), runs `mcr13-w47-crest-w{1-b,6,8,9-rear}-a`,
  `mcr13-w47-bank-w{1,6,8,9-rear-b}`, `mcr13-c10-deck-w{1,6,8,9-rear}-a` (12 matched cells, headless runner).
  All 12 cells matched the native replay with no field or count mismatch (max XY `5.0e-9`, max Z `1.19e-7`).
  Observed: crest Homing (`mcr13-w47-crest-w1-b`) edge at 766 (z `0.53`), EMP edge at 679, Disruptor ground at
  595 (two slots), rear-mine expiry 612 with eight fragments to 900; bank Homing edge at 565, EMP edge at 549,
  Disruptor ground at 586 and 587, rear-mine (`mcr13-w47-bank-w9-rear-b`, grounded `z = 255308`) expiry at 612
  with eight fragments to 900 (`dx` `4.8e-10`, `dy` `2.9e-10`, `immunity_compared` 2312); course 10 Homing
  alive to 700, EMP edge at 670, Disruptor edge at 664 and 665, rear-mine expiry 612 with eight fragments
  (layer byte 1) to 700.
  Diagnosis of the two earlier failed attempts:
  - Crest, Homing (`mcr13-w47-crest-w1-a`): `car+0x91c` read `0` at tick 499 in that single run, which did not
    reproduce in `mcr13-w47-crest-w1-b` (`car+0x91c = 1`, fired at 504, 402 ticks matched).
  - Bank, rear mine (`mcr13-w47-bank-w9-rear-a`): the pose `z = 269231` was `0.014` above `ground_z = 255308`,
    so the car was airborne (`car+0x7a5 = 0`) until tick 510; `FUN_0040aef0` (`0x40b16e..0x40b176`) gates rear
    drops on `car+0x7a5 != 0`, matching native `FunRearMineWorld::deploy` (`contact_state != airborne`).
  Limit: one lane per terrain.

- [w] Cluster fragments (ID 9, rear clustermine) on course 43 Down (`mcr13-t43-down-w9-rear-a`), Up
  (`mcr13-t43-up-w9-rear-a`) and Corner (`mcr13-t43-corner-w9-rear-a`), 2026-12-11, shim prefix `84219285`,
  using the `MCR-13-SLOPE-FIRING.md` poses. All three matched the native replay across 402 ticks with
  `first_count_mismatch: null`, `first_field_mismatch: null`, `first_immunity_mismatch: null`
  (down: max XY `5.00e-9`, Z `1.19e-7`, 2312 immunity checks; up: max XY `5.00e-9`, Z `6.01e-8`, 2312
  immunity checks; corner: max XY `5.00e-9`, Z `2.94e-11`, 2263 immunity checks). Airborne rear-mine drop
  remains `U` because `FUN_0040aef0` (`0x40b16e`) gates rear drops on `car+0x7a5 != 0` (grounded).

- [x] Near boundary on world 43 (`-3370000,3200000,0,1200000,362358,932039`, same pose as `mcr13-w43-plasma` [j]),
  IDs 0, 1, 3–9 (`mcr13-w43-near-w{0-b,1,3,4,5,6,7,8,9-rear}-a`), 2026-12-11, shim prefix `84219285`. All 9 runs
  matched `fun_proj_compare.py` across 602 ticks with `first_count_mismatch: null`, `first_field_mismatch: null`,
  and `first_immunity_mismatch: null` (max XY `4.99e-9`..`2.43e-7`, max Z `5.93e-12`..`1.19e-7`, immunity checks
  16..2888). (`mcr13-w43-near-w0-a` timed out in the menu with `pose_applied: false` and was superseded by `w0-b`.)

The 2026-12-11 native recheck used each run's `telemetry.bin` and
`fun_proj_compare.py` at `2e-5` tolerance. The 48 runs in the
[slope table](MCR-13-SLOPE-FIRING.md) and the nine [x] runs above total
24,714 updates (48 × 402 plus 9 × 602) and 17,059 immunity checks.
Counts, compared fields and immunity had no reported mismatch.
Maximum absolute field error was `9.59e-7` or less. These replays take
the shooter motion from telemetry. They test projectile behavior within
those trajectories and do not independently validate the vehicle physics.

Not run in these passes: the overpass (world 40, blocked) and the airborne rear-mine cell (gated by `0x40b16e`). The triangle
vertex at zero distance is not run; the asset-free containment test on a course-10 hypotenuse point
(`MCR-13-LAYERED-TERRAIN.md` section 2) remains its only evidence.

## 9. Flat-ground pass, world 41 (2026-12-11)

- Setup: the prepared pose of `mcr13-t-w41-plasma-bounce-a`, `-4158753,5352000,0,3356126,-977076,-212891`
  (z 0, yaw 3.356 rad, forward (-0.977, -0.213)), run with `fun_prepared_pose_run.py --world 41 --weapon ID
  --end-tick 1100` and compared with `fun_proj_compare.py` (602 ticks from tick 504). World 41 is flat with
  walls only (section 3). Each run is prepared (the shim writes the pose and the loadout).
- Shim: the current `analysis/raw/qa-harness/bin/dinput.dll` (SHA-256 prefix `84219285`). The 2026-12-11
  citations in sections 4 to 8 used the earlier shim (prefix `cae272d9`); the control below repeats the
  Plasma flat case on the current shim.
- Labels: **observed** (Original run matched by the native replay), **untested** (no run).

| Run | ID | First mismatch | Max XY / Z | Original events (native = Original) |
| --- | --- | --- | --- | --- |
| `mcr13-w41-flat-w2-ctl` | 2 Plasma (control) | none | 5.0e-9 / 5.9e-12 | five reflections (ticks 526, 618, 740, 849, 959), live to 983 |
| `mcr13-w41-flat-w0-a` | 0 Standard MG | none | 4.9e-9 / 5.9e-12 | edge routine removes the shot at 515 (last live row 514, x -5.05, y 5.16) |
| `mcr13-w41-flat-w1-a` | 1 Homing (no fixture) | none | 4.9e-9 / 3.5e-11 | edge routine removes the shot at 554 (last live row 553, x -5.04, y 5.16) |

| `mcr13-w41-flat-w3-a` | 3 Missile | none | 5.0e-9 / 4.7e-11 | edge routine removes the shot at 541 (z 0.030, last x -5.024, y 5.163) |
| `mcr13-w41-flat-w4-a` | 4 Laser | none | 5.0e-9 / 5.9e-12 | two slots, edge routine removes both at 520 (z 0.040) |
| `mcr13-w41-flat-w5-a` | 5 Swarmer | none | 4.8e-7 / 2.9e-11 | six slots; edge routine removes them at 551 (slot 5), 552 (3, 4), 553 (1, 2), 554 (0) |
| `mcr13-w41-flat-w6-a` | 6 EMP-Missile | none | 5.0e-9 / 4.7e-11 | edge routine removes the shot at 541 |
| `mcr13-w41-flat-w7-a` | 7 Quantumtorpedo | none | 5.0e-9 / 2.9e-11 | reflections at 552, 638, 716, 785, 855 and more; no expiry, live to 1100 (lifetime 123) |
| `mcr13-w41-flat-w8-a` | 8 Disruptor | none | 5.0e-9 / 5.9e-12 | two slots, edge routine removes them at 541 and 542 |
| `mcr13-w41-flat-w9-rear-a` | 9 clustermine fragments (rear mine) | none | 5.0e-9 / 2.9e-11 | mine expires at 612 (position -4.1588, 5.3520, 0.010); eight fragments tracked 612 to 972 (lifetime 0 at the end), no reflection |

- All seven runs: 602 ticks compared from tick 504, shim prefix `84219285`, headless isolated runner, one run at
  a time. No divergence was found, so no cell was stopped. The Swarmer 4.8e-7 is within the 2e-5 tolerance.
  The flat cells for IDs 3 to 9 are now observed; the layered course-10 cells and moving targets are still not run.
- Limits: one flat lane and one approach, prepared shots, no moving targets. The MG and Homing shots both
  reach the same wall within 50 ticks, so this is a flat-ground flight to an edge, not a long free flight.
