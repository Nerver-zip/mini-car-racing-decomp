---
title: "MCR-13 terrain and slope matrix (static classification; original runtime not captured)"
summary: "Pinned-x86 field use of the ground-follow and edge-reflection routines, a world-geometry survey finding a ramp with reflecting side walls on world 42, a weapon-by-terrain classification labelled observed, prepared, static or inferred, and the native discrepancies to test; no new Original capture was run."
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

- Investigation date: 2026-12-07.
- Canonical executable SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
  Canonical `datfile.dat` SHA-256:
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
  Both were re-hashed on the read-only mount `/mnt/asphalt` and matched.
- Method: `objdump -d -M intel` on the read-only executable (no Wine, no REA
  session, no Ghidra), the native course dump tool (`course_graph_dump`) on the
  read-only DAT, and a scratch-only survey. All scratch output is in
  `/tmp/mcr13-terrain` and is not committed.
- Status: static classification and geometry survey only. No Original runtime
  capture was run for this note (see "Runtime status").

Labels: **observed** (original runtime, this or a cited run), **prepared**
(original run with an explicit shim state preparation), **static** (read from
pinned x86 or the course data), **inferred** (a conclusion drawn from static
evidence that no run has checked), **unverified** (no evidence either way).

## 1. Definition fields read by the two routines

Row layout: `definition = manager + ID * 0x38`. The ID is the signed byte at
projectile slot `+0x320`. Each routine computes the row address as
`lea/sub` (`ID*8 - ID = ID*7`) and then `[row_base + ID*7*8 + field]`, which is
`ID*0x38 + field`.

### 1.1 Ground routine `FUN_00412190` (RVA `0x12190`)

| Instructions (VA) | Field or constant | Effect |
| --- | --- | --- |
| `0x4122e2..0x4122f8` | row `+0x05` byte | Zero skips the ground-follow adjustment and jumps to `0x4123b9`. Non-zero runs the adjustment. |
| `0x412321..0x41232d` | ID compare with `0x9`; `ds:0x45c544` (0.02f) for ID 9, `ds:0x45c600` (0.03f) otherwise | Ground offset: **+0.02 for ID 9, +0.03 for every other ID**. |
| `0x412333..0x412390` | `fild [manager+0x60bc]` (rate), `ds:0x45c380` (0.4f), speed `[slot+0x310]` | Approach limit `0.4 * speed / rate` per update. |
| `0x4123b9..0x4123ce` | `[eax+manager]` (face float, `eax = 48*face + 0x300`) against `[slot+0x314]` | If the face float is below the stored ground height, call `FUN_004128f0` (`0x412410`) and set lifetime `-1` (`0x412415`). |

The adjustment is applied only after a containing face is found (point-in-triangle
loop at `0x4121bc..0x412249`, count 3). With no containing face the routine uses the
heightfield helper `FUN_0044cf80` (`0x4123e9..0x4123f1`), then the same comparison.

### 1.2 Edge routine `FUN_00412ad0` (RVA `0x12ad0`)

| Instructions (VA) | Field or constant | Effect |
| --- | --- | --- |
| `0x412b51..0x412b60` | slot `+0x323` (current layer) vs face `+0x0c` | Face is a candidate only when layers match. |
| `0x412b68..0x412b6d` | face word `+0x06 + 2k` (neighbor `k`), signed | Only boundary edges (`< 0`) are tested. |
| `0x412cb3..0x412cc7` | row `+0x04` byte | Zero sends the hit to `0x412dbf` (non-reflecting branch). |
| `0x412cc4..0x412ccd` | face `+0x0d`, bit `0x02` | Bit set: reflect without the height test. |
| `0x412cd2..0x412cf1` | face-table float `[48*face + 0x300 + manager]` minus slot `+0x314`, against double `ds:0x45c488` (0.05) | Bit clear: reflect only if the difference is below 0.05. |
| `0x412cf7..0x412db7` | slot `+0x2f8/+0x2fc` (XY), `+0x304/+0x308` (direction XY) | Reflection: the edge direction is normalised and the XY direction is reflected. **Z and vertical direction are not changed here.** |
| `0x412dbf..0x412e3a` | non-reflecting path; `call 0x4128f0` at `0x412e35`; `mov WORD [slot+0x326], 0xffff` at `0x412e3a` | Lifetime `-1` on contact, subject to the same bit-2 and height gates. |

The constant `ds:0x45c488` is the double `0.05` (decoded from `.rdata`).
`ds:0x45c358` is `0.0f`, `ds:0x45c394` is `1.0f`.

### 1.3 Captured definition flags for the relevant IDs

Captured row values come from the MCR-12/MCR-13 evidence notes
([FUN-MODE-RULE-STATIC](FUN-MODE-RULE-STATIC.md#captured-definition-triage-for-unsupported-front-weapons-2026-12-04),
[FUN-PLASMA-EDGE](FUN-PLASMA-EDGE.md), [FUN-MISSILE-ACCELERATION](FUN-MISSILE-ACCELERATION.md)).
The raw `fun_weapon_defs.bin` is not present in this checkout, so these values
are cited, not re-read. The native table in
`include/mcr/simulation/fun_front_projectile_world.hpp` (`fun_front_weapon_definition`)
is the second source for `reflects_from_edges` and `follows_ground`.

| ID | Weapon | `+04` reflect | `+05` follow | `+06` homing | `+07` remove on vehicle | Speed | Accel | Damage | Lifetime input | Source |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 0 | Standard MG | 0 (native) | 0 (native) | 0 | 1 | 9 | 0 | 6 | cadence 24 | native table only |
| 1 | Homing | 0 | 1 | 1 | 1 | 4.5 | 4.5 | 40 | 0 | MCR-12 notes |
| 2 | **Plasma** | **1** | **0 (inferred)** | 0 | 1 | 4.5 | 0 | 30 | 4 (= 480) | notes for `+04/+06/+07`; `+05` not written in notes, inferred from the captured follow list (IDs 1, 3, 5, 6, 7) and native `follows_ground=false` |
| 3 | Missile | 0 | 1 | 0 | 1 | 7.5 | 10 | 40 | 0 | MCR-12 notes |
| 4 | Laser | 0 (native) | 0 (native) | 0 | 1 | 6 | 0 | 20 | — | native table only |
| 5 | Swarmer | 0 | 1 | 0 | 1 | 4 | 5 | 20 | 0 | MCR-12 notes |
| 6 | EMP-Missile | 0 | 1 | 0 | 1 | 7 | 10 | 10 | 0 | MCR-12 notes |
| 7 | **Quantumtorpedo** | **1** | **1** | 0 | 1 | 7 | 5 | 100 | 6 (= 720) | MCR-12 notes |
| 8 | Disruptor | 0 (native) | 0 (native) | 0 | 0 (persists) | 7.5 | 10 | 20 | — | native table only |
| 9 | Cluster fragment | 1 (native) | 1 (native, hard-coded) | — | — | 0.2 | 0 | 6 | 360 | native `ID 9` shot; no row in the 9-row table |

Interpretation of row `+05` in the ground routine: it is the **ground-follow gate**,
not a generic "follows ground" name. The Quantumtorpedo row is the only one of
the two named IDs with both `+04` and `+05` set.

## 2. Native comparison of the same fields

| Routine behaviour | Original (pinned x86) | Native (`fun_front_projectile_world.hpp`, `fun_projectile.hpp`) | Agreement |
| --- | --- | --- | --- |
| Ground-follow gate | row `+05` | `follows_ground` from the row table | matches (ID 2 false, ID 7 true) |
| Layer gate for edges | face `+0x0c` = slot layer | `face.layer != layer` skip | matches |
| Boundary-edge gate | neighbor word `< 0` | `neighbors[edge] >= 0` skip | matches |
| Reflect gate | row `+04` | `reflects_from_edges` | matches |
| Bit-2 bypass | face `+0x0d & 2` | `face_flags & 2` | matches |
| Height test | face-table float minus slot ground `+0x314` vs 0.05 | `p.z - shot.ground_height < 0.05` | **differs in its operand** (D1) |
| Follow offset | `0.03f`; `0.02f` for ID 9 | `0.03F` for every follower | **differs for ID 9** (D3) |
| Ground expiry | face float `< previous ground` (`0x4123b9`) | `position.z < new ground.height` for every shot | **differs in operands and reference** (D2) |
| Reflection | XY only, normalised edge direction | XY only, edge direction | matches statically |

## 3. Geometry survey (world = course resource; DAT read-only)

Method: `course_graph_dump /mnt/asphalt/datfile.dat <N>` for N in 40–51, then a
per-face tilt from the triangle normal (`acos(|n_z|/|n|)`), the boundary count
(neighbor `< 0`), the layer and the flag byte. Courses 52–56 have no faces.

| World | Faces | Layers | Max tilt | Faces with tilt ≥ 2° | Boundary edges | Flag `0x02` faces | Notes |
| ---: | ---: | --- | ---: | ---: | ---: | ---: | --- |
| 40 | 2182 | 0: 2178, 1: 4 | 9.6° | 56 | 1708 | 8 (flat) | Only multi-layer course; z in −0.50..0.50 |
| 41 | 404 | 0: 404 | 0° | 0 | 242 | 0 | Flat, walls only (canonical world for prior runs) |
| 42 | 1034 | 0: 1034 | 18.5° | 144 | 698 | 4 (flat) | **Ascending ramp with side walls** (table 3.1) |
| 43 | 1092 | 0: 1092 | 18.5° | 96 | 846 | 16 (flat) | Second ramp with side walls (table 3.2) |
| 44, 45, 46, 48, 49, 50 | 236–1162 | 0 | < 2° | 0 | > 0 | 0 | Flat (wall-only) |
| 47 | 690 | 0 | not recorded (z 0 to 0.50) | 112 | 682 | 0 | Slopes with boundary faces; not classified |
| 51 | 292 | 0 | not recorded (z 0 to 0.50) | 4 | 284 | 0 | Few slopes; not classified |

Flag `0x02` never occurs on a sloped face in worlds 40, 42 or 43. On a sloped face
the edge reflection therefore always uses the height test, not the bit-2 bypass.

### 3.1 World 42 ramp (faces 14–19 and neighbours)

Vertex Z rises with X. Each row lists a face, its tilt, its boundary edge
indices (`neighbor < 0`) and its centroid.

| Face | Tilt | Boundary edge | Centroid (x, y, z) | Normal z |
| ---: | ---: | ---: | --- | ---: |
| 14 | 11.8° | 2 | (4.99, 2.42, 0.04) | −0.98 |
| 15 | 11.8° | 0 | (5.05, 2.92, 0.05) | −0.98 |
| 16 | 16.3° | 2 | (5.15, 2.42, 0.07) | −0.96 |
| 17 | 16.3° | 0 | (5.20, 2.92, 0.09) | −0.96 |
| 18 | 18.5° | 2 | (5.30, 2.42, 0.12) | −0.95 |
| 19 | 18.5° | 0 | (5.34, 2.92, 0.13) | −0.95 |

The lane runs between the two boundary lines y = 2.42 and y = 2.92. Ground height
rises from about 0.04 at x ≈ 5.0 to about 0.13 at x ≈ 5.34 (centroid values).
All faces in this strip have flags 0.

### 3.2 World 43 ramp (faces 26–31)

Same pattern along Y: centroids at x ≈ −3.2 and −3.5, y from 4.42 to 5.97,
z from 0.04 to 0.53. All faces flags 0; boundary edges 2 and 0.

Caveat: the survey gives centroid-level tilt only. Whether the shot path crosses
those boundary edges and at which tick is not known until a native replay of the
chosen start pose is computed.

## 4. Weapon-by-terrain classification

Columns: ground-follow (static, row `+05`), reflect (static, row `+04`), and the
expected outcome on each terrain class. Classes not listed in the GOAL.md §6
matrix are marked "not classified".

Evidence for the flat-world column is from prior runs. Nothing in this table is
a new runtime observation.

| ID | Weapon | Ground follow | Reflects | Flat ground, no slope (edge/ground) | Ascending ramp with side wall (world 42 / 43) | Airborne firing | Layer change |
| ---: | --- | --- | --- | --- | --- | --- | --- |
| 2 | Plasma | no (inferred) | yes | Reflects off boundary edges, one sampled bounce **observed** (prepared/natural world-41 run); Z kept at 0.04 **observed** | **Inferred: Z held at 0.04 while the ramp rises, so the shot expires at the ramp base (`z < ground` / `face < previous ground`) before reaching the side wall** | Z kept, no pull-down (static) | Ground query may assign a layer (static, not observed) |
| 7 | Quantumtorpedo | yes | yes | One launch and one self-hit **prepared**; Z at ground + 0.03 **prepared**; reflection XY only (static) | **Inferred: follows the ramp (Z = ground + 0.03), reflects off the side wall in XY; the reflection gate depends on D1** | Pulled down toward ground by ≤ 0.4·speed/rate per update (static) | Not classified |
| 3 | Missile | yes | no | Expires on boundary-edge contact; **observed** at tick 570 on world 41 (edge hook) | Follows the ramp; expires on side-wall contact (non-reflect path) | Pulled down (static) | Not classified |
| 1 | Homing | yes | no | Non-reflecting; no edge sample | Follows; expires on side-wall contact (static) | Pulled down (static) | Not classified |
| 5 | Swarmer | yes | no | Two sample ticks, one self-hit **prepared** | Follows; expires on side-wall contact (static) | Pulled down (static) | Not classified |
| 6 | EMP-Missile | yes | no | Prepared self-hit **prepared** | Follows; expires on side-wall contact (static) | Pulled down (static) | Not classified |
| 0 | Standard MG | no (native) | no | Expiry on edge: unverified for flat walls | Z held; expires at the ramp base (inferred, as for ID 2) | Z held | Not classified |
| 4 | Laser | no (native) | no | Edge removal **observed** (world 41) | Z held; expires at ramp base or on side wall (inferred) | Z held | Not classified |
| 8 | Disruptor | no (native) | no | Persists after vehicle hit (prepared self-impact); edge expiry static | Z held; edge expiry (static) | Z held | Not classified |
| 9 | Cluster fragment | yes, **+0.02** offset (original) | yes | Three prepared reflections **prepared** on world 41; offset not checked | Follows; reflects (inferred); offset D3 | Pulled down | Not classified |

Per-type answers for the GOAL.md §6 questions (Plasma and Quantumtorpedo, static):

| Question | Plasma (ID 2) | Quantumtorpedo (ID 7) |
| --- | --- | --- |
| 1. Follows the ground? | No (`+05` = 0, inferred) | Yes (`+05` = 1) |
| 2. Preserves its initial height? | Yes; no adjustment, only the expiry test | No; clamped to ground + 0.03 |
| 3. Changes vertical direction? | No | Yes, zeroed in the follow branch (static) |
| 4. Ground contact destroys it? | Yes, when ground exceeds Z (static) | No, Z is clamped up |
| 5. Wall contact destroys it? | No (reflects), unless the height gate fails | No (reflects), unless the height gate fails |
| 6. Edge causes reflection? | Yes, when the gate passes | Yes, when the gate passes |
| 7. Reflection XY only or also Z? | XY only (`0x412cf7..0x412db7`) | XY only, then direction Z zeroed |
| 8. Uses the actual edge normal? | Yes, from the edge vector | Yes, from the edge vector |
| 9. Layer transition? | Via ground query (static) | Via ground query (static) |
| 10. Face flags change the outcome? | Yes, bit 2 bypasses the height gate (static); no world-42 ramp face has bit 2 | Same |

Static conclusion: the user's hypothesis (Plasma bounces off walls but not slopes,
Quantumtorpedo follows slopes while reflecting) is **supported by the pinned
instructions** through the `+05` gate and the Z-hold expiry. It is **not
verified** by any original run on a slope.

## 5. Discrepancy candidates (native vs original, static)

- **D1, height operand in the edge gate.** The original compares a per-face
  float (`0x412cd2..0x412cf1`, `base + 0x300 + 48·face`) minus the stored ground
  height with 0.05. The native compares `p.z - ground_height`. They agree when
  the face float is approximately the projectile's Z. Whether that is true on a
  ramp depends on what the face float holds. Its population was not traced.
  This decides whether Quantumtorpedo reflects off the world-42 side walls.
- **D2, ground expiry.** The original (`0x4123b9..0x4123ce`) expires when the
  selected face's float is below the stored previous ground height. The native
  (`fun_front_projectile_world.hpp:266`) expires when the new `ground.height`
  exceeds `p.z`, for all shots. The two conditions differ on a ramp, where
  the ground rises between updates.
- **D3, ID-9 ground offset.** The original adds `+0.02` for ID 9 and `+0.03`
  otherwise (`0x412321..0x41232d`). The native adds `+0.03` for all followers
  (`:259`, `:264`). This static reading is **refuted at runtime**: the committed prepared
  original cluster capture (tick 613, `fun-objective-candidates-local-asset`)
  has fragment z = 0.03, and the native +0.03 matches it while a +0.02 trial
  fails that test. The ID-9 selector at `0x412321` is therefore not keyed on the
  fragment weapon ID as read; D3 is closed as a mis-read, not a divergence.

## 6. Runtime status

- **Not run.** No Original capture was made for this note.
- Blocker 1: no raw QA captures are present in this checkout. `analysis/raw/`
  holds only `wine-mcr03`. The `analysis/raw/qa-harness/...` paths cited by the
  evidence notes are absent, so earlier original traces cannot be re-read locally.
- Blocker 2: no shim preparation exists for Plasma (`FUN_PREPARE_PLASMA` is absent;
  `FUN_PREPARE_QUANTUM` and `FUN_PREPARE_MISSILE` exist). Plasma needs the natural
  garage purchase route, which was documented only for world 41.
- Blocker 3: the shim can place the car on a projectile path only through
  `FUN_PREPARE_PROJECTILE_HIT`, and only for an existing projectile. No preparation
  sets an arbitrary car XY and heading on world 42 for a chosen approach, so a
  shot that reaches the ramp needs a new prepared-pose hook. That is a shim
  change and is outside this task.
- Proposed runtime plan, in order (not executed):
  1. Compute a native replay on world 42 for the chosen approach pose, so the
     crossing tick and face are known before any Wine run.
  2. Run ID 7 and ID 3 as prepared slots (`FUN_PREPARE_QUANTUM=1`,
     `FUN_PREPARE_MISSILE=1`), with `FUN_TRACE=1` and the edge hook at
     `0x4118a2`, on the same pose.
  3. Run ID 2 with a natural purchase on world 42, or add a prepared Plasma
     option, so that its slot is comparable.
  4. Record XYZ, direction, speed, layer, ground height, candidate faces, selected
     face and edge, lifetime and the expiry reason, as GOAL.md §6 requires.
  5. The result decides D1, D2 and D3.

## 7. Open items

- Verify the `+05` value for ID 2 against the raw `fun_weapon_defs.bin` or a fresh
  Original dump. It is inferred from the captured follow list and the native table.
- Trace the population of the face float at `base + 0x300 + 48·face` (D1, D2).
- Confirm the native ID-9 path and the `+0.02` offset (D3).
- The rows for IDs 0, 4 and 8 are native-table values, not raw captures.
- Nothing in this note covers consecutive ricochets, impact impulse, damage
  attribution, bridges, overpasses or airborne firing on a slope. These remain
  unverified.
