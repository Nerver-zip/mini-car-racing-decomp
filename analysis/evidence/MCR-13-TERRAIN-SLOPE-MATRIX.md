---
title: "MCR-13 terrain and slope matrix (prepared-pose Original runs on the world-42 ramp)"
summary: "Pinned-x86 field use of the ground-follow and edge-reflection routines, a world-geometry survey finding a ramp with reflecting side walls on world 42, a weapon-by-terrain classification labelled observed, prepared, static or inferred, and the outcome of three prepared-pose Original runs (Plasma, Quantumtorpedo, Missile) on that ramp compared with the native FunFrontProjectileWorld: D1 and D2 are not refuted for this geometry, but their operands remain untraced."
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
- Method: `objdump -d -M intel` on the read-only executable (no REA session, no
  Ghidra), the native course dump tool (`course_graph_dump`) on the read-only DAT,
  a scratch-only survey (`/tmp/mcr13-terrain`, not committed), and three
  prepared-pose Original runs on the isolated Wine runner (section 6).
- Status: static classification and geometry survey, plus three prepared-pose
  Original runs on world 42. The runs are instrumented and state-prepared; they
  are not natural driving or purchases.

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
The routine ends with `ret 0x10` (`0x412424`), four stack arguments plus `this`.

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
the two named IDs with both `+04` and `+05` set. The observed Plasma run in
section 6 is consistent with `+05 = 0` for ID 2 (its Z stayed at 0.04 while the
ground rose), which closes the open item for ID 2 at the level of runtime
behaviour; the raw row byte is still not re-read.

## 2. Native comparison of the same fields

| Routine behaviour | Original (pinned x86) | Native (`fun_front_projectile_world.hpp`, `fun_projectile.hpp`) | Agreement |
| --- | --- | --- | --- |
| Ground-follow gate | row `+05` | `follows_ground` from the row table | matches (ID 2 false, ID 7 true) |
| Layer gate for edges | face `+0x0c` = slot layer | `face.layer != layer` skip | matches |
| Boundary-edge gate | neighbor word `< 0` | `neighbors[edge] >= 0` skip | matches |
| Reflect gate | row `+04` | `reflects_from_edges` | matches |
| Bit-2 bypass | face `+0x0d & 2` | `face_flags & 2` | matches |
| Height test | face-table float minus slot ground `+0x314` vs 0.05 | `p.z - shot.ground_height < 0.05` | **differs in its operand** (D1); outcome agreed on the ramp (section 5.1) |
| Follow offset | `0.03f`; `0.02f` for ID 9 | `0.03F` for every follower | **differs for ID 9** (D3); closed, see section 5 |
| Ground expiry | face float `< previous ground` (`0x4123b9`) | `position.z < new ground.height` for every shot | **differs in operands and reference** (D2); outcome agreed on the ramp (section 5.1) |
| Reflection | XY only, normalised edge direction | XY only, edge direction | matches (Quantumtorpedo, section 6) |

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

**Correction (2026-12-07, from the vertex list of `course42.txt`).** The side walls
are the boundary edges at **y = 1.922** and **y = 3.422**. The 2.42 and 2.92 values
in the table above are triangle centroids (mean of two wall vertices and one
opposite vertex), not wall positions. The strip is 1.5 units wide, from x = 4.64
to x = 6.00. Vertex Z along the strip (lower wall row): 0.000 at x = 4.641,
0.025 at 4.944, 0.057 at 5.096, 0.101 at 5.248, 0.149 at 5.390, 0.193 at 5.541,
0.225 at 5.693, 0.244 at 5.845 and 0.250 at 5.997. Faces 232–239 on the flat
approach are at z = 0. All faces in the strip have flags 0.

### 3.2 World 43 ramp (faces 26–31)

Same pattern along Y: centroids at x ≈ −3.2 and −3.5, y from 4.42 to 5.97,
z from 0.04 to 0.53. All faces flags 0; boundary edges 2 and 0.

Caveat: the survey gives centroid-level tilt only. The shot-path computation in
section 6 uses the vertex geometry above and the observed crossing ticks.

## 4. Weapon-by-terrain classification

Columns: ground-follow (static, row `+05`), reflect (static, row `+04`), and the
expected outcome on each terrain class. Classes not listed in the GOAL.md §6
matrix are marked "not classified". Cells updated by section 6 say **observed**.

| ID | Weapon | Ground follow | Reflects | Flat ground, no slope (edge/ground) | Ascending ramp with side wall (world 42 / 43) | Airborne firing | Layer change |
| ---: | --- | --- | --- | --- | --- | --- | --- |
| 2 | Plasma | no (inferred, Z held in observed run) | yes | Reflects off boundary edges, one sampled bounce **observed** (prepared/natural world-41 run); Z kept at 0.04 **observed** | **Observed (prepared, world 42):** Z held at 0.04; the ground rose above it and the shot was removed by the ground routine at tick 525 (x ≈ 5.04), before reaching the side wall. No reflection | Z kept, no pull-down (static) | Layer 0 throughout (observed) |
| 7 | Quantumtorpedo | yes | yes | One launch and one self-hit **prepared**; Z at ground + 0.03 **prepared**; reflection XY only (static) | **Observed (prepared, world 42):** climbs the ramp at Z = ground + 0.03 (0.1239 vs ground 0.0939 at tick 559); reflects off the y = 3.422 wall at tick 559 and again at 627; stays live to tick 1100 | Pulled down toward ground by ≤ 0.4·speed/rate per update (static) | Layer 0 throughout (observed) |
| 3 | Missile | yes | no | Expires on boundary-edge contact; **observed** at tick 570 on world 41 (edge hook) | **Observed (prepared, world 42):** follows the ramp and is removed by the edge routine at tick 546 on the y = 3.422 wall (x 5.198, z 0.112), lifetime 32725 → −1 | Pulled down (static) | Layer 0 throughout (observed) |
| 1 | Homing | yes | no | Non-reflecting; no edge sample | Follows; expires on side-wall contact (static) | Pulled down (static) | Not classified |
| 5 | Swarmer | yes | no | Two sample ticks, one self-hit **prepared** | Follows; expires on side-wall contact (static) | Pulled down (static) | Not classified |
| 6 | EMP-Missile | yes | no | Prepared self-hit **prepared** | Follows; expires on side-wall contact (static) | Pulled down (static) | Not classified |
| 0 | Standard MG | no (native) | no | Expiry on edge: unverified for flat walls | Z held; expires at the ramp base (inferred, as for ID 2) | Z held | Not classified |
| 4 | Laser | no (native) | no | Edge removal **observed** (world 41) | Z held; expires at ramp base or on side wall (inferred) | Z held | Not classified |
| 8 | Disruptor | no (native) | no | Persists after vehicle hit (prepared self-impact); edge expiry static | Z held; edge expiry (static) | Z held | Not classified |
| 9 | Cluster fragment | yes, **+0.02** offset (original) | yes | Three prepared reflections **prepared** on world 41; offset not checked | Follows; reflects (inferred); offset D3 | Pulled down | Not classified |

Per-type answers for the GOAL.md §6 questions (Plasma and Quantumtorpedo):

| Question | Plasma (ID 2) | Quantumtorpedo (ID 7) |
| --- | --- | --- |
| 1. Follows the ground? | No (observed: Z held at 0.04 while ground rose 0.04 → 0.25 over the ramp; prepared run) | Yes (observed: Z = ground + 0.03 on the ramp) |
| 2. Preserves its initial height? | Yes (observed until removal at tick 525) | No; clamped to ground + 0.03 (observed) |
| 3. Changes vertical direction? | No (dz = 0 in all 21 live rows) | Zeroed in the follow branch (observed dz = 0) |
| 4. Ground contact destroys it? | Yes (observed: ground routine lifetime −1 at tick 525) | No (Z clamped up; alive to tick 1100) |
| 5. Wall contact destroys it? | Not exercised (removed before the wall) | No (reflects at tick 559 with the height gate passing) |
| 6. Edge causes reflection? | Not exercised on this run | Yes (observed: reflections at 559, 627, then 724, 830, 856, 882, 908, 997, 1064) |
| 7. Reflection XY only or also Z? | Not exercised | XY only (observed: dz = 0 after reflection; the follow branch keeps Z at ground + 0.03) |
| 8. Uses the actual edge normal? | Yes, from the edge vector (static) | Yes; the native reflected direction matches the observed one to about 1e-7 (tick 559 onward) |
| 9. Layer transition? | No layer change observed (layer 0) | No layer change observed (layer 0) |
| 10. Face flags change the outcome? | Not exercised (ramp faces flag 0) | Not exercised (ramp faces flag 0) |

Static conclusion (unchanged): the user's hypothesis (Plasma bounces off walls but not
slopes, Quantumtorpedo follows slopes while reflecting) is **supported** on world 42
by the prepared run for Quantumtorpedo (it follows the ramp and reflects) and for
Plasma's Z (held, not following). The Plasma wall bounce on the slope was **not
reached** (the shot is removed before the wall), so "does not bounce off a slope" is
not established by this run; it is only shown that its Z does not follow the slope.

## 5. Discrepancy candidates (native vs original, static)

- **D1, height operand in the edge gate.** The original compares a per-face float
  (`0x412cd2..0x412cf1`, `base + 0x300 + 48·face`) minus the stored ground height
  with 0.05. The native compares `p.z - ground_height`. They agree when the face
  float is approximately the projectile's Z. Section 5.1 gives the runtime outcome.
- **D2, ground expiry.** The original (`0x4123b9..0x4123ce`) expires when the
  selected face's float is below the stored previous ground height. The native
  (`fun_front_projectile_world.hpp:266`) expires when the new `ground.height`
  exceeds `p.z`, for all shots. The two conditions differ on a ramp, where the
  ground rises between updates. Section 5.1 gives the runtime outcome.
- **D3, ID-9 ground offset.** The original adds `+0.02` for ID 9 and `+0.03`
  otherwise (`0x412321..0x41232d`). The native adds `+0.03` for all followers
  (`:259`, `:264`). This static reading is **refuted at runtime**: the committed prepared
  original cluster capture (tick 613, `fun-objective-candidates-local-asset`)
  has fragment z = 0.03, and the native +0.03 matches it while a +0.02 trial
  fails that test. The ID-9 selector at `0x412321` is therefore not keyed on the
  fragment weapon ID as read; D3 is closed as a mis-read, not a divergence.

### 5.1 Runtime outcome on the world-42 ramp (2026-12-07)

Three prepared-pose runs (section 6) and the native replay of each agree on the
live count and lifetime at every tick from 504 to 1100 (602 compared ticks per run).

- **D1 (edge height gate): not refuted for this geometry; operand still untraced.**
  Quantumtorpedo reflected off the y = 3.422 wall at tick 559 with its Z at ground +
  0.03 (`p.z − ground = 0.03 < 0.05`); the native gate passes on the same tick and
  the native reflected direction matches to about 1e-7. This is the observed
  case that decides the question for a follower on a slope. It does not establish
  what the original's face float holds; the native reflection outcome matches for
  this one edge, and no run recorded the float itself.
- **D2 (ground expiry): outcome agrees; operands still differ.** Plasma (Z held at
  0.04) was removed at tick 525 by the original ground routine: the call-through at
  `0x4118c5` recorded lifetime 459 → −1 with the stored ground 0.038532 → 0.045739.
  The native removes it on the same tick because `0.04 < 0.04574`. The original
  rule as read (face float below the previous ground, 0.038532) is satisfied only if
  the face float on that face is below 0.0385 (the face's lower vertex Z, 0.025, would
  be such a value), which was not traced. So the two rules coincided here, and the
  D2 operand difference stays open. A check of the face-float population (the
  `base + 0x300 + 48·face` table) is the decisive next step.
- **Reflection XY agreement and float drift.** Quantumtorpedo's reflections (tick
  559 onward) match the native direction to about 1e-7; a constant offset of about
  2e-5 in position develops after the tick-627 reflection and reaches 3.1e-5 by tick
  699. It is float32 rounding after reflection, with unchanged reflection ticks,
  lifetimes and ground heights.
- **Launch yaw.** The commanded yaw 0.4 rad became 0.3999855 rad in the original
  car before the fire (the original quantises yaw). Feeding the native the recorded
  car words removed a 1.3e-5 launch-direction offset that had appeared with the
  commanded pose. This is a replay-input fact, not a shot discrepancy.

## 6. Runtime status (prepared-pose runs, 2026-12-07)

### 6.1 What was run

- Shim: `analysis/qa_harness/shim/dinput_qa_shim.c` extended with the prepared-pose
  hook (`FUN_PREPARE_POSE_TICK`, `FUN_PREPARE_POSE`, `FUN_PREPARE_POSE_WEAPON`),
  the per-tick projectile/car state trace (`FUN_PROJ_STATE_TRACE`,
  `FUN_PROJ_STATE_FROM`, `fun_proj_state.bin`), and the edge and ground
  call-throughs (`fun_proj_edge_calls.bin`, `fun_proj_ground_calls.bin`). The
  shim SHA-256 of the three final runs is
  `80a97c81dd34d491723b808dfdc6756cdfe93b614e1e03ddd4e2d018502b3ff1`. Exact
  modifications are listed in [QA-HARNESS](../../docs/QA-HARNESS.md).
- Pose (micro-units, `x,y,z,yaw(µrad),fx,fy`): `4200000,3000000,0,400000,921061,389418`,
  applied before the original update at coordinator tick 499. Front slot 1 gets
  one round and interval −1. A front-1 key (`KEY=500:620:0x40`) is held; the
  original samples input on the 6-tick poll, so the first press acts at tick 504.
- Route: the world-42 CTF route (`fun_ctf_route_driver.route_clicks(42, "ctf")`),
  batch mode, `FUN_TRACE=1`, `ALLOW_FALSE_START=1`, `MAX_SIM_TICKS=1110`.
- Commands:

  ```sh
  python3 analysis/qa_harness/build_shim.py
  env -u DISPLAY -u WAYLAND_DISPLAY python3 -I analysis/qa_harness/fun_prepared_pose_run.py \
    --world 42 --weapon 2 --name mcr13-w42-plasma --timeout 900      # IDs 7 and 3 likewise
  c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr13/fun_proj_native_replay \
    analysis/qa_harness/fun_proj_native_replay.cpp \
    build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
  python3 -I analysis/qa_harness/fun_proj_compare.py analysis/raw/qa-harness/mcr13-w42-plasma \
    --native-bin /tmp/mcr13/fun_proj_native_replay
  ```

- Isolation: the headless smoke test passed before the runs (`run-mcr03-wine.sh
  --smoke-only /mnt/asphalt`, evidence directory
  `analysis/raw/runtime-traces/mcr03/followup/20261207T144333Z-3380882`); the
  runner exited 0 for each run; repository and mounted EXE/DAT/launcher hashes
  matched. `DISPLAY` and `WAYLAND_DISPLAY` were unset and no SDL driver was exported.
  The original profile was not swapped.
- Ignored outputs: `analysis/raw/qa-harness/mcr13-w42-{plasma,quantum,missile}/`
  (`manifest.json`, `qa-io/fun_proj_state.bin` 284,144 bytes each, SHA-256
  `08e04b13…eedfa8`, `2e540b33…387688`, `75b26ed6…952dae`, and the edge and ground
  call logs). A superseded earlier Plasma run (`mcr13-w42-plasma-try2`, without the
  ground call-through) is not cited.

### 6.2 Observed rows (original, world 42, pose at tick 499)

| Run | First live tick | Event | State at event (original) | Native |
| --- | --- | --- | --- | --- |
| Plasma (ID 2) | 504 | Removed at 525 by the ground routine; no wall contact (22 edge calls, no change in lifetime) | 504: (4.3167, 3.0493, 0.04), dir (0.9211, 0.3894), speed 4.5. 524: (5.0075, 3.3414), ground 0.0385 | all 602 ticks match; max XY diff 4.9e-9 |
| Quantumtorpedo (ID 7) | 504 | Reflections at 559, 627, 724, 830, 856, 882, 908, 997, 1064; alive to 1100 | 504: speed 1.042 (1 + 5/120). 559: (5.2224, 3.4106, 0.1239), speed 3.33, ground 0.0939 (Z = ground + 0.03). 1100: (−6.70, 2.60, 0.28), speed 7.0 | all 602 ticks match; max XY diff 3.1e-5 after reflection drift; first over 2e-5 at tick 699 |
| Missile (ID 3) | 504 | Removed at 546 by the edge routine on the y = 3.422 wall | 504: speed 1.083 (1 + 10/120), dir (0.9211, 0.3894). 546: (5.1978, 3.4219, 0.1122), lifetime 32725 → −1 | all 602 ticks match; max XY diff 6e-9 |

### 6.3 Limits

- The shot is prepared: the pose and slot are written by the shim, and the car is
  not driven there. The native replay holds the car at its recorded state (no car
  physics) because only the muzzle and the owner-immunity path read the car; hits on
  other participants are not modelled. Runs are instrumented (`FUN_TRACE=1`).
- The face-float population behind D1 and D2 was not traced; the ground-routine
  call-through records lifetime and stored ground only.
- The muzzle uses the model's +0x80c half-extent, read from the tick-504 launch-car
  snapshot (`fun_launch_car.bin`), not an assumed constant.
- One pose, one approach direction and one world. Natural purchase, natural driving
  onto the ramp, other slopes (world 43, 47, 51), and multi-participant hits remain
  unverified.
- Plasma's expiry point is where the ground first exceeds its held Z (x ≈ 5.04),
  not the ramp base (where the ground begins to rise at x ≈ 4.64). Section 4 keeps
  the earlier "expires at the ramp base" text only for the unrun classes.

## 7. Open items

- Trace the population of the face float at `base + 0x300 + 48·face` (D1, D2). The
  runtime outcome agrees on this ramp, but the operand is still unread.
- Verify the `+05` value for ID 2 against the raw `fun_weapon_defs.bin` or a fresh
  Original dump. The observed Plasma run is consistent with `+05 = 0`; the raw byte
  is not re-read in this checkout.
- Run the natural-driving approach to the world-42 ramp, and the Plasma wall
  contact on a slope (the prepared Plasma shot does not reach the wall).
- Confirm the native ID-9 path and the `+0.02` offset (D3): D3 is closed as a
  mis-read; the ID-9 selector at `0x412321` remains unexplained.
- The rows for IDs 0, 4 and 8 are native-table values, not raw captures.
- Nothing in this note covers consecutive ricochets, impact impulse, damage
  attribution, bridges, overpasses or airborne firing on a slope. These remain
  unverified.
