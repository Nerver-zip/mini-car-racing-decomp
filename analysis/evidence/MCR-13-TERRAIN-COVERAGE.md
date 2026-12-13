---
title: "MCR-13 terrain coverage: static edge-gate decode, native wall matrix and coverage table"
summary: "Static x86 decode of the edge routine FUN_00412ad0 (height-gate operand, reflection and expiry branches, call order), a native-only wall-hit matrix over real course geometry (worlds 40-43), the GOAL section 6 terrain coverage table and the divergences found (first-tick stored ground, ulp-level arithmetic). Round 8 adds three prepared Original runs on world 47 (ramp-to-plateau crest in both directions, a z-held Plasma intercepted by a rising slope), all native-matched."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - projectiles
  - terrain
  - coverage
  - mcr-13
---

# MCR-13: terrain coverage and edge-gate decode

- Date: 2026-12-07. Static analysis plus one native test over the canonical course
  geometry. No Wine, Xvfb or Original runtime was started for this note.
- Pinned executable SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
  (`original/asphalt-duell/AsphaltDuell.exe`). Canonical `datfile.dat` SHA-256
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
  (`extracted/asphalt-duell/datfile.dat`).
- Disassembly: `objdump -d -M intel --start-address=0x412ad0 --stop-address=0x412e50`
  on the pinned PE (the full `.text` listing is the ignored
  `analysis/raw/mcr13-combat/text.dis`).
- Labels follow [MCR-13-TERRAIN-SLOPE-MATRIX.md](MCR-13-TERRAIN-SLOPE-MATRIX.md):
  **observed** (Original runtime, cited run), **prepared** (Original run with an
  explicit state preparation), **static** (pinned x86 or course data), **native-test**
  (native behaviour checked by an asset test, no Original run), **inferred**, **uncovered**.

## 1. Edge routine `FUN_00412ad0`: exact semantics

Entry: `ecx` = manager; stack arguments are `arg1` = face-pointer array, `arg2` = count,
`arg3` = vertex base, `arg4` = slot index (`ret 0x10`). The slot record is `manager + 48*index`
with fields at `+0x2f8` (x), `+0x2fc` (y), `+0x300` (z), `+0x304/+0x308/+0x30c` (direction),
`+0x310` (speed), `+0x314` (stored ground), `+0x320` (weapon ID), `+0x323` (layer),
`+0x326` (lifetime). The routine runs after the advance (`FUN_00411b40`) and before the
ground routine `FUN_00412190` (call order at `FUN_004117c0`: `0x4117ff` advance,
`0x4118a2` edge, `0x4118c5` ground, only while lifetime is non-negative at `0x4118a7`).

Per update:

1. `step = float(speed / rate)`, stored as a float (`0x412aea..0x412b17`). The rate is
   the manager word `+0x60bc`. `P = -step * dir` is stored as two floats
   (`0x412b1f..0x412b37`).
2. For each candidate face whose layer byte `+0x0c` equals the slot layer `+0x323`
   (`0x412b51..0x412b60`), and for each boundary edge `k` (neighbour word `+0x06+2k < 0`,
   `0x412b68..0x412b6d`):
   - `e = b - a` (float stores), `V1 = cross(e, P)` in extended precision. `V1 == 0` skips
     the edge (`0x412bcb`).
   - `t_e = cross(cur - a, P) / V1` is tested against `[0, 1]` (`0x412c04..0x412c1d`).
     The product uses the float `inv = float(1 / V1)` (`0x412bdc..0x412be4`), and the
     subtraction is extended.
   - `rev = float(cross(cur - a, e)_neg / V1)` (stored at `[esp+0x18]`, `0x412c42`) is tested
     against `[0, 1]` (`0x412c46..0x412c62`). The first accepted edge ends the routine.
3. **Height gate (the D1 operand).** Only the edge-level checks above read floats from the
   vertex and slot records. The gate reads the **slot Z**, not a face value:
   - reflect rows (`row+0x04 != 0`), face flag `+0x0d` bit 2 clear: `0x412cd2..0x412cf1`
     loads `[manager + 0x300 + 48*index]` (slot Z after the advance), subtracts
     `[slot + 0x314]` (stored ground) in extended precision, and compares with the double
     `0.05` at `ds:0x45c488`. The reflection happens only if the difference is below 0.05.
   - non-reflect rows, bit 2 clear: `0x412dc8..0x412de0` is the same test; expiry happens
     only if the difference is below 0.05.
   - face bit 2 set (`+0x0d & 2`): the gate is skipped in both branches
     (`0x412ccd`, `0x412dc6`).
   - gate closed: the routine returns without reflection or expiry (`je 0x412e43`), and
     the ground routine still runs for the shot.
4. **Reflection** (gate open, reflect row): the stored step is undone from XY
   (`0x412cf7..0x412d07`), the unit edge normal `n = (-e.y, e.x) / |e|` is formed (x in
   float, y and the reflected components in extended), the XY direction is reflected
   (`f1 = n.x*d.y - n.y*d.x`, `f2 = -(n.x*d.x + n.y*d.y)`, `d' = (f2*n.x - f1*n.y,
   f1*n.x + f2*n.y)`), and XY advances one step along `d'` (`0x412d8b..0x412db1`). Z and the
   vertical direction are not touched.
5. **Expiry** (non-reflect row, or bit 2 set with reflect row): the slot position is set to
   the contact point `cur - rev*step*dir` in XYZ (`0x412dcf..0x412e33`), then `FUN_004128f0`
   is called (`0x412e35`, the terrain-impact sound) and the lifetime is set to `-1`
   (`0x412e3a`).

**Answer to the D1 question.** The edge gate has no face float. Its operand is the slot's
own Z after the advance, compared with the slot's stored ground (`+0x314`), against 0.05.
The face record supplies only vertex indices, neighbour words, layer (`+0x0c`) and flags
(`+0x0d`). This is the same table entry that the ground routine's expiry compare uses (D2,
[MCR-13-TERRAIN-SLOPE-MATRIX.md](MCR-13-TERRAIN-SLOPE-MATRIX.md) section 1.1). The native
gate `p.z - shot.ground_height < 0.05` (`fun_front_projectile_world.hpp`) computes the same
two values in a different precision (section 4, D-28). The native gate now computes the
subtraction in double (the x87 control word is 53-bit; resolved 2026-12-08, slot-state evidence
section 12). The operand itself is unchanged.

### 1.1 Stored ground is not initialised at spawn (D-27, resolved 2026-12-08)

`FUN_00411390` (the spawn, ret `0x1c`) writes the slot position (`+0x2f8..+0x300`,
`0x4114dc`, `0x411528`), the direction (`+0x304..+0x30c`), the speed (`+0x310`,
`0x4115b7`), the lifetime (`0x4116a0`), the layer and ID bytes (`+0x320..+0x324`) and
`+0x318 = 0`. A search of the function and of `FUN_004117c0` and `FUN_00411b40` finds
**no write to `+0x314`** before the edge routine. The only writers are the ground routine
(`0x412270`, `0x412291`, `0x4123f6`).

So on the first object pass the edge gate reads a stale `+0x314`: whatever value the pool
slot held from its previous occupant (or the manager's initial value). The native now seeds
a new shot from a 500-slot memory (`slot_memory_ground_`, zero at construction) indexed by the
slot the shot takes; the ground routine writes it and compaction copies it. Before this change
the native used `car.ground_z`, which agrees with the Original on every tick after the first
ground query and differs on the first pass only when the first advance crosses a boundary edge
within 0.05 of the stored ground. The stored value is observed in the probe below; the
consequence was not captured. Native change and evidence: slot-state evidence sections 7 and 12.

Runtime probe (2026-12-07, `FUN_D27_PROBE=1`, the shim reads the slot record at the call
site `0x4118a2`; rows in `fun_d27_edge.bin`). In `mcr13-swarmer-m4-b`, six fresh Swarmer slots
(tick 504) read `+0x314 = 0` and `+0x318 = 0` on their first edge pass, and `+0x314` stays 0
through tick 536. Every prepared run and purchase run on file has car ground `0`
(`fun_proj_state.bin` `ground_z`), so the native seed (`car.ground_z`) and the stored value
agree in every observed run. The static question is therefore not separated yet. Two
conditions would separate them: a pose with nonzero car ground and a wall within 0.05 of
the first advance, or a slot reused after an earlier occupant (carry-over). No native change
was made.

Resolution (2026-12-08): the native change is verified neutral on every stored capture (slot-state
evidence section 12.2), and the first-pass and reused-slot cases are pinned by asset-free tests.
The captured runs still do not separate the two seeds.

Round 5 (2026-12-07, `mcr13-t-w43-plasma-desc`, `--d27-probe`): the first case with nonzero
car ground under the muzzle. The car ground is 0.75 and the Plasma (ID 2, slot 0) reads
stored `+0x314 = 0` at its first edge pass (tick 504). From tick 505 the stored value is 0.75.
So the stored value differs from the native seed on the first pass, and the Original
is consistent with the static reading that spawn does not write it. The output did not differ: the first
advance does not cross a boundary within 0.05 of the stored ground, and the trajectory matches
native over 602 ticks. The D-27 consequence is therefore still unseen. Separating it needs a
first advance that crosses a boundary within 0.05, or a slot reused after an earlier occupant.

The same probe shows that the Swarmer rows (non-follower, `follows_ground` false) keep
`+0x314 = 0` for their whole life on this flat grid. The static reading of when the ground
routine stores `+0x314` (only for follower rows, or for every row with a ground layer) is
unresolved for the same reason: a flat grid cannot distinguish a stored 0 from no store.

### 1.2 Owner-immunity start on the first pass (D-32, resolved in round 6)

Static reading (pinned executable, `objdump -d -M intel` of `0x411390..0x411700` and
`0x4117c0..0x411a00`, `0x40a680..0x40aaf0`):

- **Spawn** (`FUN_00411390`): the immunity byte at slot `+0x2a` (`+0x322` of the manager)
  is written at `0x411641` as `rate / 20` (`imul 0x66666667`, `sar 3`; 6 at 120 Hz) when the
  definition byte `+0x05` is set (follow rows), else 1 (`0x411656`). Matches the native
  `follows_ground ? 6 : 1`.
- **Object pass** (`FUN_004117c0`): the advance `FUN_00411b40` runs at `0x4117ff`, then the
  owner loop calls the predicate `FUN_0040a680` at `0x4118f8` with (car, previous, current),
  where *previous* is the slot position copied before the advance (`0x4117e9..0x4117fb`).
  If the predicate is **false** and the participant is the owner with immunity above zero,
  the byte is decremented (`0x411922..0x41192c`). If it is **true**, nothing is written.
- **Predicate** (`FUN_0040a680`): the car position is converted to float32 before the
  subtraction (`fstp DWORD [esp+0x28]` at `0x40a6a6` and `[esp+0x20]` at `0x40a6ba`), the
  forward vector is float32 (`0x40a717..0x40a725`), the vertical terms use float32
  coefficients at `car+0x798..+0x7a0` (their source is not decoded; the native keeps the
  double up vector and rounds it to float32 at the store), and every segment intermediate is
  stored as float32. The final
  decision is `r2 < R*R` with `R` the float at `car+0x7e0` and `r2` the squared distance from
  the origin to the segment, in float32. The impact-vector output does not affect the boolean.

Why the start differs by pose. The muzzle origin is the spawn point. Its distance from the car
along the forward axis is the model half extent, and the stretch `car+0x7e4` maps it to
`half * stretch`, which equals the radius `car+0x7e0` (launch snapshot: 0.0892138705 times
0.5072847605 = 0.0452568382). The spawn point therefore sits on the ellipse's front vertex, and
the first pass is decided by rounding. Two float32 steps decide it:

1. The origin: the Original's muzzle origin is the float32 car position plus the local offset.
   The double-position origin differs by one ulp (2.4e-7) at the w43 pose (yaw 1.2). The
   float form reproduces the Original's slot positions for ticks 504-511 bit for bit (both the
   bank and the w43 pose; the advance is `speed/120` with `speed` 1.0 + 5/120 in float32).
2. The predicate: with the float form in place the bank pose (yaw 0) starts with contact
   (immunity 6), and the w43 pose starts without (immunity 5).

Observed (`analysis/raw/qa-harness/mcr13-t-w43-quantum-bank`, `mcr13-w43-quantum`,
`mcr13-w42-quantum`): immunity 6, 5 and 6 at tick 504. The double model gave 5 for the bank pose
(contact false: `r2 - R^2 = +7.6e-9`). The predicate float form alone gave 6 for w43 (Original
5), because the origin was one ulp off; the origin alone leaves the bank pose at 5. Both steps
together reproduce all three starts and the immunity schedule on every tick of the 21 prepared
runs with a native CSV (0 mismatches; `fun_proj_compare.py` now checks this on every run).

Status: **observed** (Original runs above), **static** (decode above), **native-test**
(`tests/fun/fun_projectile_original_trace_test.cpp`, D-32 block). Resolved in
`include/mcr/simulation/fun_projectile.hpp`; see section 4.1.

## 2. Native wall-hit matrix (`tests/fun/fun_terrain_edge_asset_test.cpp`)

The test loads worlds 40-43 from the canonical DAT (skips with status 77 when it is
absent). It checks the census against the survey in MCR-13-TERRAIN-SLOPE-MATRIX section 3
and runs the native `FunFrontProjectileWorld` for each front ID (0-8). The car stands
0.6 inside the chosen boundary edge, faces it, and fires once. The car is deactivated
after the shot exists, so no vehicle contact occurs.

Census (pinned; `CENSUS` lines of the test):

| World | Faces | Boundary edges | Sloped boundary (tilt >= 2 deg) | Upper-layer faces | Boundary vertices |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 40 | 2182 | 1708 | 56 | 4 | 1708 |
| 41 | 404 | 242 | 0 | 0 | 242 |
| 42 | 1034 | 698 | 144 | 0 | 698 |
| 43 | 1092 | 846 | 96 | 0 | 846 |

The number of boundary vertices with two or more boundary incidences equals the boundary-edge
count in every world (the outlines are closed loops), so each boundary vertex is a corner.
World 40 is the only multi-layer course; its four upper-layer faces each carry a boundary edge.

Wall outcomes. "Gate open" means the muzzle is 0.04 above the car ground (flat or sloped
wall, z - stored ground = 0.04 < 0.05). "Gate closed" means the car stands 0.5 above
the ground (muzzle 0.54). Columns are the native observations; all cases match the static reading.

| Scenario (wall) | Rows that reflect (static: `+04`) | Rows that expire on the wall (static) | Result |
| --- | --- | --- | --- |
| flat axis wall, world 41 | 2 Plasma, 7 Quantumtorpedo: turn, stay alive | 0, 1, 3, 4, 5, 6, 8: removed at the wall | 9/9 match |
| oblique flat wall, world 41 (flag 1) | same as above | same as above | 9/9 match |
| ramp side wall, world 42 (tilt 2.4 deg, flag 0) | same as above | same as above | 9/9 match |
| steep ramp side wall, world 43 (tilt 11.8 deg, flag 0) | same as above | same as above | 9/9 match |
| airborne flat wall, world 41 (gate closed) | non-follower rows 0, 2, 4, 8: cross the wall, no turn | follow rows skipped (Z descends over time) | 4/4 match |
| airborne oblique wall, world 41 | 0, 2, 4, 8: cross, no turn | skipped | 4/4 match |
| airborne steep ramp wall, world 43 | 0, 2, 4, 8: cross, no turn | skipped | 4/4 match |

Per-family classification (native, gate open):

| ID | Weapon | Ground follower | Reflects from edges | Wall outcome |
| ---: | --- | --- | --- | --- |
| 0 | Standard MG | no | no | expire at wall |
| 1 | Homing | yes | no | expire at wall |
| 2 | Plasma | no (Z held) | yes | reflect, XY only |
| 3 | Missile | yes | no | expire at wall |
| 4 | Laser | no | no | expire at wall |
| 5 | Swarmer | yes | no | expire at wall |
| 6 | EMP-Missile | yes | no | expire at wall |
| 7 | Quantumtorpedo | yes | yes | reflect, XY only |
| 8 | Disruptor | no | no | expire at wall |

Corners and layers (same test, world 41 and 40):

- Corner: a segment ending exactly on each of the 242 boundary vertices returns an
  incident boundary edge (242/242).
- Layer filter (world 40): each of the 1708 boundary edges is probed by a segment crossing
  it, once with shot layer 0 and once with layer 1 (1708 hits in total). Every returned face
  has the shot's layer; the four upper-layer boundary edges are returned for layer 1.

These are **native-test** results. The Original was not run on these geometries.

## 3. Divergences from the static reading

| ID | Where | Static reading | Native | Status |
| --- | --- | --- | --- | --- |
| D-27 | First object pass of a new shot, edge gate | Reads a stale `+0x314` (no write at spawn, section 1.1); probe: 0 on six fresh slots, flat ground in every run | Seeds from the 500-slot stored-ground memory (zero for a fresh index, else the last stored value); the ground routine writes it and compaction copies it | **Resolved** (native change, 2026-12-08). Output unchanged on all stored captures; pinned by `fun-projectile-owner`. The captures do not separate the two seeds. |
| D-28 | Edge gate and finder arithmetic | Gate subtraction in 53-bit double (control word); edge fraction `t` in double times the float `inv`; reverse fraction stored as float; expiry position `cur - rev*step*dir` | Double intermediates with float stores at the decoded points; segment `-float(step*dir)`; expiry in the decoded product order | **Resolved** (native change, 2026-12-08). Output unchanged on all stored captures; the rounding-sensitive cases are pinned by `fun-projectile-owner`. |

No other native-versus-static outcome difference was found in the matrix above. The
earlier D1 entry (edge operand "static, not probed") is now decoded and matches. Two
further static details that the native does not model:

- The compaction pass `FUN_004125c0` (`0x4125f1`) calls `FUN_004128f0` for a shot whose
  lifetime has run out only when the weapon ID is 6 (EMP-Missile). The original therefore
  plays the terrain impact for an EMP-missile lifetime expiry. The native does not emit it.
  EMP-missile lifetime is 32767 (about 4.5 minutes at 120 Hz), so this is not reachable in
  normal play.
- The original decrements lifetime in `FUN_004125c0` after the object pass; the native
  decrements inside its advance step. Both give one decrement per tick, but the order
  differs. Not observed to change an outcome.

## 4. GOAL section 6 coverage table

Status values: **observed** (Original run), **prepared** (prepared Original run),
**static**, **native-test**, **uncovered**. Plans apply to uncovered or partial rows.

| Category | Evidence | Status | Plan for uncovered rows |
| --- | --- | --- | --- |
| Flat ground | MCR-13 matrix runs on world 42 approach and world 41 shots | observed (prepared) | none |
| Gentle ascending slope | World-42 ramp approach, prepared runs ID 0-8 | observed (prepared) | none |
| Steep ascending slope | World-43 ramp: prepared Missile reaches plateau Z 0.78 and expires at an edge; prepared Plasma from a different heading expires on rising ground | observed (prepared); both runs native-compared; native-test (steep wall, 11.8 deg) | Plasma and Missile on more steep trajectories, slope-wall combinations and natural launches |
| Descending slope | World-43 plateau edge, prepared Plasma (`mcr13-t-w43-plasma-desc`, round 5): ground falls from 0.75 to -0.28 under a z-held shot. Round 8: Missile from the world-47 plateau (z 0.5) down the ramp to flat ground (`mcr13-t-w47-missile-descend-a`) | observed (prepared): 602 ticks match (max XY 4.9e-8, z 4.6e-10); Missile: 278 immunity rows, max z 6e-8, ground 5.9e-8 | none |
| Slope crest | World 47 ramp to plateau: ramp from x 3.25 to 6.5 (z 0 to 0.5), plateau at z 0.5 beyond x 6.5, and the mirror on the -X side (round 8, section 4.3) | observed (prepared, round 8): Missile up over the crest (T1, 602 ticks native-compared), Missile down the crest and up the far side (T3); Plasma intercepted by the rising ramp before the crest (T2) | Round 51 confirms ground-handler expiry for Plasma at tick 601 in the same two-driver setup as the round-45 Quantumtorpedo; Plasma does not reach the crest or wall. |
| Slope transition | World-42 flat-to-ramp at x 4.64 | observed (prepared) | none |
| Ramp | Worlds 42 and 43 | observed (prepared); native-test | none |
| Banked or tilted surface (lateral) | Survey only: tilted faces exist; no lateral bank sampled. Round-5 pilot B (`mcr13-t-w43-quantum-bank`) is named for a bank but stays on flat ground (car ground 0, shot ground 0 to -0.25), so it does not cover a lateral bank. Round 8: world 47 at x 5 has a constant height along y (the strip slopes only in X), so a shot along Y would be a lateral case, but the strip has side walls and no pilot was left | prepared, round 9 (`mcr13-t-w47-lateral-missile-a`): **not matched**. Shot along +Y at x 5 on the strip. The native first mismatch is tick 504 (y 8.0e-4); the car sinks and pitches on the bank, and the native car is held static (section 4.4) | prepared lateral shot with a Plasma (not run) and a native car-motion replay (CombatScenario or per-tick car input with forward z), before any match is claimed |
| Vertical wall (axis-aligned) | Worlds 41 and 42 walls; world-41 Laser, Missile and Plasma edge events | observed (runtime, MCR-13 edge notes); native-test (all 9 IDs) | none |
| Oblique wall | World 41 oblique wall | native-test (all 9 IDs) | prepared Plasma and Quantumtorpedo into the oblique wall |
| Boundary corner | 242 boundary vertices; corner finder test | native-test | prepared shot aimed into a corner |
| Triangle edge | Edge hits in every matrix run | observed (world 41), native-test | none |
| Triangle vertex | Corner test (segment ends on a vertex) | native-test only | prepared shot grazing a shared vertex; compare the selected edge |
| Bridge | Layer-1 faces (4) in world 40, boundary-edge hits | native-test (layer filter) | prepared shot across a world-40 layer-1 edge. Blocker (round 7, observed): the Fun track list has eleven tracks, worlds 41-51 (`FRONTEND-LOCAL-PLAYERS.md`, three Fun games); `<` on the first track leaves the track unchanged, so world 40 cannot be selected through the Fun course selector and the route cannot reach it. No pose was run. |
| Multiple terrain layers | World 40 layers 0 and 1 | native-test (layer filter) | as bridge |
| Overpass or underpass | none | static (layer gate decode only) | prepared shot beneath and above a world-40 upper-layer face. Same world-40 blocker as the bridge row |
| Airborne firing | Rounds 52–53: prepared world-41 Plasma and machine gun cross a boundary at elevated Z, native traces match; non-follower rows were also native-tested | prepared (one shot per weapon); native-test (four rows) | Natural jumps, other weapons and geometries remain unverified |
| Firing downward into terrain | none (round 8 T3 starts on the plateau at z 0.5 and fires horizontally, which is altitude but not a downward shot) | uncovered (blocker, below) | prepared shot from altitude with a downward direction. Blocker: the prepared pose has yaw and horizontal forward only (`FUN_PREPARE_POSE` takes x, y, z, yaw, fx, fy; `dz` is 0 in every capture), so a pitched shot cannot be staged with the current shim |
| Firing upward from a slope | World-43 pose fires up the ramp (yaw 1.2); round 8 T1 fires up the world-47 ramp from flat ground. Round 9 `mcr13-t-w47-ramp-fire-a` puts the car on the ramp (z 0.255308) facing uphill: the car slides before the fire tick and `fun_proj_compare.py` refuses the run (section 4.4) | observed (prepared, two poses) on flat-start shots; a shot from a sliding car on the slope is not compared | a pitched upward shot (blocker as above); a native car-motion replay for a shot fired from a sliding car |
| Firing near the course boundary | Round 5 (`mcr13-t-w43-missile-bound`): Missile toward the south boundary, removed by the edge routine at tick 543 (y -9.3, z -0.22) on both sides; 602 ticks match (max Y 4.3e-8) | observed (prepared, round 5). The `|p| > world half extent` expiry in `FUN_00411b40` is not exercised | prepared shot that reaches the half-extent expiry |
| Stored-ground first tick (D-27) | Round 5 (`mcr13-t-w43-plasma-desc`, `--d27-probe`): stored `+0x314 = 0` with car ground 0.75 at tick 504; no output difference | observed (stored value differs from the seed); consequence not separated by captures; native seed now from the slot memory (resolved, section 1.1) | a first advance that crosses a boundary within 0.05 of the stored ground (synthetic pin only) |
| Plasma reflection on flat ground (wall bounce) | Round 6 (`mcr13-t-w41-plasma-bounce-a`, world 41, ground 0): five XY reflections at ticks 526, 618, 740, 849 and 959; native matches all 480 live ticks (XY within 5e-9, direction within 4e-10, z within 6e-12, immunity 480 rows) | observed (prepared, round 6); the reflection is the edge routine's `+04` row path (section 1 of this note) | none for this pose; a wall at a steeper angle or a Plasma on a slope is still open |

Round 5 pilot results (prepared poses, `fun_prepared_pose_run.py`, `fun_proj_compare.py`, 602
ticks each): Plasma descending (`mcr13-t-w43-plasma-desc`) and Missile at the south boundary
(`mcr13-t-w43-missile-bound`) match. Quantumtorpedo over flat ground (`mcr13-t-w43-quantum-bank`)
matches in x, y and ground, but its z drop is one tick early in native (original z 0.04 at
510, native 0.0357; original 0.035556 at 511). Original owner immunity is 6 at tick 504, native
5, and both reach 0 one tick apart. Canonical w42 and w43 runs start at 6 and 5 and match.
Round 6 identified the cause and fixed the native predicate and muzzle origin (section 1.2 and
4.1); D-32 is resolved.

Answer to the GOAL section 6 Plasma-versus-Quantumtorpedo question: unchanged from
MCR-13-TERRAIN-SLOPE-MATRIX section 4. The native test adds that Plasma reflects from the
steep world-43 side wall at Z 0.04 (native-test; the Original shot was removed by the
ground routine one tick earlier in the prepared run).

### 4.1 Round 6: D-32 resolved (native change, no new Original run)

Change: `fun_weapon_muzzle` forms the origin from the float32 car position, and
`original_projectile_vehicle_contact` evaluates the predicate with the float32 stores of
`FUN_0040a680` (section 1.2). No Original run was added for this step; the existing traces are
the evidence.

Results (`fun_proj_compare.py` on the 21 prepared runs with a native replay, 602 ticks each unless
noted; the baseline is the pre-fix header):

| Run | Before (z / xy / immunity) | After (z / xy / immunity) |
| --- | --- | --- |
| `mcr13-t-w43-quantum-bank` | z 4.3e-3 (first mismatch z tick 510) / 4.9e-8 / start 5 vs 6 | z 1.05e-7 / 4.9e-8 / 0 mismatches |
| `mcr13-w43-quantum` | z 6.0e-8 / xy 4.8e-7 / start 5 (matched) | z 1.19e-7 / xy 5e-9 / 0 mismatches |
| `mcr13-w43-plasma` | xy 2.4e-7 | xy 4.9e-9 |
| other 18 prepared runs | unchanged within 5e-7 | unchanged; first mismatch none; immunity 0 mismatches |

Immunity was not compared before this round, so the "unchanged" rows above had not been checked
for it; `fun_proj_compare.py` now compares it on every tick (21 runs, 0 mismatches).

Native tests: `ctest --preset dev` 100 % (105 tests, `fun-projectile-original-trace-local-asset`
and the other fun asset tests run, not skipped); `ctest --preset core` 100 % (98 tests). The D-32
block of `tests/fun/fun_projectile_original_trace_test.cpp` passes with the new header and fails with
the pre-fix header (checked by building the test against the `git show HEAD` copy).

### 4.2 Round 6: Plasma wall reflection on flat ground (one Wine pilot)

Pose: found by a native search over world 41 (scratch tool, not committed): a Plasma (ID 2) shot from a flat cell of
the course, ground 0 and muzzle z 0.04 throughout, with no vehicle hit, and direction changes counted over the
480-tick lifetime. The search pose `(-4.160752773, 5.350000381, yaw 3.316125579)` has eight
reflections in double precision, but rounding to micro-units loses three of them. A micro-unit
neighbourhood search (`0.5 mm` and `10 urad` steps, 343 poses) found the best representable pose,
`(-4.158753, 5.352000, yaw 3.356126)`, with five reflections. The pilot used exactly those micro-units.

Pilot: `fun_prepared_pose_run.py --world 41 --weapon 2 --name mcr13-t-w41-plasma-bounce-a
--pose-um=-4158753,5352000,0,3356126,-977076,-212891` (pose tick 499, fire tick 500, end 1100).
Runner exit 0, pose applied at tick 499, shim SHA-256 `2846a38a...`, profile hash `4cf7647c...`
before and after.

Original (observed, prepared): five XY direction changes, at ticks 526 (near x -5.02, y 5.14),
618 (x -2.03, y 3.54), 740 (x -6.01, y 1.45), 849 (x -2.03, y 1.94) and 959 (x -6.10, y 2.01);
the shot is alive for 480 rows (ticks 504 to 983), the full Plasma lifetime of 480 ticks.

Native comparison (`fun_proj_compare.py`, `--native-bin` built from this tree, 602 ticks, all live
ticks compared): first live tick 504 in both; no count or field mismatch; max abs diff x 5.0e-9,
y 5.0e-9, z 5.9e-12, dx 3.6e-10, dy 4.1e-10, speed 0, ground 0, lifetime 0. Owner immunity: 480
rows compared, 0 mismatches. Status: **observed** (Original reflections and positions) and
**native-compared** on this run. The native-test matrix of section 2 checks a single turn at a wall the car faces; it does not
run a multi-bounce sequence like this one.

### 4.3 Round 8: world-47 crest and rising-slope pilots (observed, prepared)

Geometry (native, `course_graph_dump` on the canonical DAT, scratch scripts not committed): world 47
has a raised strip along X at y about 2.07..2.74 (and its mirror at y -2.42..-1.76). Sampled along
y = 2.4 the height is 0 for x in [-3.25, 3.25], rises linearly to 0.5 between |x| 3.25 and 6.5
(face tilts 8.4 to 9.6 degrees from the triangle normals), and is flat at 0.5 beyond |x| 6.5. The strip
is bounded by boundary edges. Pose words are micro-units; the shim writes horizontal shots only.

| Run | Weapon | Pose (um, x y z yaw fx fy) | Result (602 ticks, `fun_proj_compare.py`) |
| --- | --- | --- | --- |
| `mcr13-t-w47-missile-crest-a` (T1) | 3 Missile | 0, 2400000, 0, 0, 1000000, 0 (flat, facing +X) | match; 169 immunity rows, 0 mismatches; max z 5.9e-8, ground 3.0e-8. Native track: z 0.03 at x 1.6 (tick 557), 0.31 at x 5.1 (617), 0.53 at x 7.0 (647): the missile climbs the ramp and levels on the plateau |
| `mcr13-t-w47-plasma-crest-a` (T2) | 2 Plasma | same as T1 | match; 97 immunity rows, 0 mismatches; max z 5.9e-12, x 5.0e-9. Z held at 0.04 while the ground rises; the shot is removed on both sides after tick 600 at x about 3.8, where the ground reaches about 0.04 (inferred from the ground values; the routine is not separated) |
| `mcr13-t-w47-missile-descend-a` (T3) | 3 Missile | 7000000, 2400000, 500000, 3141593, -1000000, 0 (plateau, z 0.5, facing -X) | match; 278 immunity rows, 0 mismatches; max z 6.0e-8, ground 5.9e-8. The missile follows the ground down the crest to flat ground (z 0.03 from tick 600), up the far ramp to the -X plateau (z 0.53 at x -7.07, tick 760), and stays alive to tick 781 |

Results: the ground-follower path (Missile) follows a crest in both directions on a 0.5-high ramp
with native-matched altitude, and the rising-slope intercept of a z-held Plasma matches the
Original's removal tick. No native change was needed. Captures are in the ignored
`analysis/raw/qa-harness/mcr13-t-w47-*` runs.

Pilot budget (round 8, terrain path): 3 of 3 new pilots (T1, T2, T3). Not run: a lateral bank (see the
row above), a pitched shot (blocked: the shim pose has no pitch), a shot fired from a sloped surface
(T3 starts on the plateau, which is level), and the world-40 bridge and overpass (blocked as before).

### 4.4 Round 9: lateral and ramp-face pilots on world 47 (not matched in round 9; resolved in round 10, section 4.5)

Two of the three pilots of the terrain path used (`mcr13-t-w47-lateral-missile-a`,
`mcr13-t-w47-ramp-fire-a`). Budget: 2 of 3. The shim pose writes position and horizontal forward only
(no pitch), so no pitched shot was staged.

- **Ground height.** At (5.0, 2.2) the traced ground is 0.255308 (`fun_proj_state.bin`, car `ground_z`).
  The linear value from the round-8 description (0.5 times (5 - 3.25)/3.25 = 0.2692) is wrong here, and the
  pose z of the lateral pilot (0.269231) was above the ground by 0.0139.
- **Lateral Missile (`mcr13-t-w47-lateral-missile-a`).** The car sank and pitched on the bank: z 0.269023 at tick 499,
  0.264856 at 504; planar forward (0, 1) became (-0.0, 0.999807) by 504 (forward z is not in the trace). The
  comparator (`fun_proj_compare.py`) starts the native car from the Original's tick-503 state (the car words of
  `original[fire - 1]`, fire tick 504) and holds it fixed. The first mismatch is tick 504, slot 0, field y: Original
  2.297437, native 2.298242. Max abs diff over 602 ticks: x 0, y 1.0e-3, z 1.9e-3, dx 8e-12, dy 1.9e-4, speed 4.7e-9,
  ground 6.0e-8, lifetime 0; immunity 45 rows with 0 mismatches. **Not matched.**
- **Probe (no pilot):** `FUN_PROJ_CAR_TRACE` (opt-in in `analysis/qa_harness/fun_proj_native_replay.cpp`) sets the
  native car's position, ground and planar forward from the trace each tick, with forward z rebuilt as ±sqrt(1 - fx^2 - fy^2)
  and a lag of 0 or 1 tick. Every variant leaves the first mismatch at tick 504 (y 2.298242). **Superseded in round 10:**
  that probe never set `car.pitch`, and the muzzle origin reads the orientation, so it could not move the origin. The
  probe was replaced by a telemetry pose reader (section 4.5).
- **Ramp-face Missile (`mcr13-t-w47-ramp-fire-a`).** Car at (5.0, 2.2), z 0.255308, facing +X (uphill). The car slides
  before the fire tick (ground 0.255308 at 499, 0.255236 at 504, 0.233438 at 600; planar velocity nonzero), so the
  comparator refuses it with "car has planar velocity before fire; native replay assumes rest". No comparison.
- **Consequence.** A projectile-only native replay cannot compare shots from a prepared car on a slope, because the
  car moves within 1 to 5 ticks. The comparison needs the car's motion in the native replay (the full
  `CombatScenario` car step, or a per-tick car input with forward z and pitch in the trace). Neither is in place.

### 4.5 Round 10: muzzle orientation (native fix; lateral bank and ramp-face match)

No Original run was made in this pass (no Wine). The stored captures `mcr13-t-w47-lateral-missile-a` and
`mcr13-t-w47-ramp-fire-a` were replayed with the car pose of each tick taken from the run's own telemetry
(`qa-io/telemetry.bin`, qa_telemetry.h v2 records: position, planar velocity, forward vector including z, yaw, pitch,
roll and ground z). The `fun_proj_state.bin` car words equal these values on every shared tick, so the telemetry is
the complete per-tick source. The comparator (`analysis/qa_harness/fun_proj_compare.py`) now uses it by default.

- **Observed (telemetry, lateral run).** The car pitches up by 0.00393 rad (pi/800) per tick from tick 499. Pitch is
  0.0196350 at tick 503 and 0.0235619 at tick 504; roll stays 0. The forward vector of record t is built from the pitch
  of record t-1 (fz(504) = sin(pitch(503)), fy(504) = cos(pitch(503)) times the yaw factor). The ramp car is pitched
  0.165507 rad from tick 503 on, steady at the fire tick.
- **Decoded (pinned exe, SHA-256 `75df2508...`).** The muzzle is built in the trigger routine `FUN_0040aef0`, loop
  `0x40afc5..0x40b08b`: origin = float(car position) + M times the local muzzle (+0x7f0, which is (half, 0, 0.04)), where M
  is the 3x4 orientation matrix at car+0x56c. The origin is therefore not yaw-only. M is rebuilt every tick by
  `FUN_00408590` from roll (+0x788), minus pitch (+0x780) and yaw (+0x770), in that order, through `FUN_004250e0` and
  `FUN_004252c0` (`0x409404..0x40948c`; `FUN_0040ab00` does the same at activation, `0x40adb0`). That rebuild comes
  before the ground block (`0x40a0a0`) writes the new pitch and position of the tick, so the trigger of tick t reads the
  pitch and roll of tick t-1 and the position of tick t. `FUN_00411390` receives the finished origin, lateral point and
  direction and does not read the car.
- **Replay evidence (lateral, 602 ticks).** Position of tick t with the orientation of tick t-1: no field mismatch
  (max abs diff: x 0, y 5e-9, z 9e-8, dy 4e-10, speed 5e-9, ground 9e-8; immunity 45 rows, 0 mismatches). Position and
  orientation both of tick t (the native behaviour before this round): first mismatch at tick 504, slot 0, y
  (original 2.2974374, native 2.2972722), max abs diff y 2.6e-4, z 3.8e-4. The static pose of round 9 (pitch 0, every
  tick) gave 2.2982422 at tick 504 (8.0e-4).
- **Native change at round 10 (yaw superseded by round 52 below).** `FunFrontProjectileWorld` kept the orientation (yaw, pitch, roll) it saw at the end of the previous
  update and builds trigger spawns from it (`fun_weapon_muzzle` with a `FunMuzzleOrientation`). The first update after
  `reset()` uses the current orientation. Every caller steps the car before the update: `CombatScenario` and the native
  drive loop both do, so the stored value is the previous tick's post-step orientation. The muzzle geometry itself is
  unchanged (`fun_weapon_muzzle` already rotated by roll, pitch and yaw).
- **Result.** Lateral bank: 602 ticks match (section above). Ramp-face (refused in round 9 for planar velocity):
  602 ticks match (max abs diff 6e-8; immunity 87 rows, 0 mismatches); the pitch here moves the origin by about 8 mm in
  height, so a zero-pitch replay would fail. The other 25 stored projectile-only captures (27 with the two above) still match
  (max abs diff 4.8e-7, `mcr13-w42-swarmer`), so the change moves none of them. The round-9 probe is superseded (section 4.4).
- **Expiry reasons (same round, native).** `FunFrontProjectileWorld::expired()` reports one event per expired shot
  (`ground`, `edge`, `lifetime`, `other`). On the stored captures with a ground or edge routine call, the reasons match
  the original's calls for every such shot: `mcr13-t-w43-missile-bound` (edge 543), `mcr13-w42-plasma` (ground 525),
  `mcr13-w43-plasma` (ground 537), `mcr13-w42-emp` (edge 546) and `mcr13-w42-disruptor` (ground 540 slot 1, 541 slot 0)
  (`tests/fun/fun_projectile_expiry_test.cpp`, asset part).
- **Remains open.**
  1. Yaw timing was inferred here; round 52 below observes a changing-yaw shot and corrects the model to current yaw.
  2. Contact. The owner-contact predicate reads the car's current forward vector and pitch. In the replay these are the
     Original's own telemetry values, which is why the contact matches. Whether the live native forward vector equals the
     Original's (which is built from the previous pitch) is not separated by any capture.
  3. Only one lateral and one ramp capture carry a pitch change at the fire tick; no pitched Plasma, no moving-car lateral
     shot and no yaw change across the fire tick are captured.
  4. No live pilot of these shots was run in this pass; the evidence is the stored captures and the asset-free tests.

## 5. Limits

- Native-test results use fixed pose and fire direction. They test the native against the
  decoded reading, not against the Original.
- D-27 is probed with nonzero car ground (round 5, section 1.1) but not separated by any
  capture: no output difference, because the first advance does not cross a boundary within
  0.05. The native change is pinned by synthetic asset-free tests only.
- D-28 is not probed by any capture. The native arithmetic change is pinned by asset-free tests
  on float32 inputs found by search, and verified neutral on the stored captures.
- Downward and upward (pitched) firing: the lateral bank run and the ramp-face run are matched from their telemetry pose (section 4.5); bridges and overpasses have no runs
  (world 40 is not in the Fun track list; see the bridge row). Round 8 added a crest in both
  directions (world 47, section 4.3); the pitch of a shot cannot be staged with the current shim pose.
- Owner-immunity start (D-32): resolved in round 6 (sections 1.2 and 4.1). The rounding decision
  is at the muzzle's exact boundary; a pose that moves the boundary by more than one float ulp
  would not exercise the same path.

## 6. Reproduction

```sh
objdump -d -M intel --start-address=0x412ad0 --stop-address=0x412e50 \
  original/asphalt-duell/AsphaltDuell.exe
build/dev/mcr_fun_terrain_edge_asset_tests extracted/asphalt-duell/datfile.dat
```

## 7. Related

- Sound keys for the same fire and impact events: [MCR-13-COMBAT-PRESENTATION.md](MCR-13-COMBAT-PRESENTATION.md)
  (resolved this pass: Swarmer and EMP-Missile fire key 379; EMP mine contact silent).
- Slope and ramp runs: [MCR-13-TERRAIN-SLOPE-MATRIX.md](MCR-13-TERRAIN-SLOPE-MATRIX.md).

## Round 11 addendum: world 40 reachability and the terrain rows (2026-12-08)

- **World 40 (bridge, layer-1 faces, overpass) cannot be reached through the menus (static evidence, no pilot).**
  The Liga A to G selector accepts resources 0 to 34 only ([MCR-07 course world](MCR-07-COURSE-WORLD.md): "accepts only
  the 35 confirmed Liga A-G resources, 0–34"). The Fun selector lists worlds 41 to 51, clamps `<` at the first track, and
  `Random` is `rand() % 11` over the same tracks ([FRONTEND-LOCAL-PLAYERS](FRONTEND-LOCAL-PLAYERS.md)). No harness route
  reaches 35 to 40. The rows "Bridge", "Multiple terrain layers" and "Overpass or underpass" therefore stay open for
  world 40. The layered-course behaviour was already observed on course 10 in Time Trial (`bridge-c10`, 6450 ticks,
  MATCH, [MCR-10 time trial report](../../docs/MCR-10-TIME-TRIAL-REPORT.md)); that is a different world.
- **Driver-2 terrain effects: none new.** The round-11 driver-2 runs are flat-ground (world 41), so they add no slope,
  wall or layer row. The driver-2 Missile and Oil runs are shot and drop observations on flat ground only.

## Round 12 addendum: course-edge contact at speed and the hazard census (2026-12-08)

- **Course-edge contact at speed (flat world 41, observed and native-compared).** The purchased engine run
  `mcr13-upgrade-drive-m0-m3b` drives straight into the course edge at speed 2.36: health 60 to 52 at tick 631, 52 to 50
  at 662. The native replay at the same engine level reproduces both steps (health exact, position within 1.6e-6). This
  is the car-versus-course-edge row (the barrier damage), not a projectile wall row. Source: [QA-HARNESS round 12](../../docs/QA-HARNESS.md#damage-collision-and-upgrade-driving-pilots-round-12-mcr-13-2026-12-08).
- **Hazard census (offline, no pilot).** Type-2 hazard records: world 24 (Time Trial, 8 records) and world 46 (Fun, four
  records, first at (1.03138, -0.99992)). None on worlds 41 to 45 or 47 to 51. A type-2 run on world 46 was not made: the
  hazard planner found no route to record 0 (best approach 0.36 units, with and without damage allowed). The terrain rows
  "Hazard" and world-46 coverage stay open.
- **Projectile terrain rows:** unchanged in round 12 (the round 12 runs add no projectile wall or slope case).

## Round 13 addendum: type-2 hazard on world 46 and a wall contact at speed (2026-12-08)

- **Hazard (type 2, world 46):** the round-12 planner route is not needed. A prepared approach pose on the footprint
  (1.03138, -1.29992), heading +Y, throttle from tick 500, gives one pass-over hit (60 to 40 at 539) and a parked cadence
  (60, 40, 20, 0 at 499, 523, 547). The native replay is exact for the pass-over (health on every tick) and reproduces the
  24-tick cadence. The sound enqueue for the hazard is id -1. The hazard row is now observed for world 46; the sound's audible
  result is not observed. Source: [QA-HARNESS round 13](../../docs/QA-HARNESS.md#hazard-two-driver-upgrade-drive-and-moving-plasma-pilots-round-13-mcr-13-2026-12-08).
- **Course edge or barrier at speed (world 41):** the tire-and-armor run (`mcr13-r13-tire-armor-c`) takes one wall or barrier
  contact at tick 597 (120 to 112), with native exact health and positions over 680 ticks. The contact is inferred to be the
  course boundary from the telemetry pattern, as in round 12.
- **Projectile terrain rows:** unchanged in round 13.

## Round 15 addendum (terrain notes, 2026-12-08)

- **Nitro (section 2, specials):** `mcr13-r15-nitro-space-b` runs a model-7 Nitro boost from tick 504 to 671 on course 0 of
  the garage route (the manifest does not record a world id); health drops 80 to 73 at tick 640. The native replay matches the
  positions within 2.3e-7 over 760 ticks. This does not cover slopes or landings.
- **Jumpjets:** `mcr13-r15-jump-space-a` is a vertical launch from a stationary car on course 0 of the garage route (z within
  1.7e-9 of the native replay). No slope, landing or terrain-contact case was added.
- **Car-to-car contact at the course edge:** none in round 15.

### Round 21: lateral Plasma capture attempt

A repeat of the world-47 lateral Missile pose with prepared Plasma (`weapon=2`) was
attempted as `mcr13-r21-w47-lateral-plasma-a`, with face and stored-ground probes enabled:

```sh
python3 analysis/qa_harness/fun_prepared_pose_run.py \
  --name mcr13-r21-w47-lateral-plasma-a --world 47 --weapon 2 \
  --pose-tick 499 --fire-tick 500 --fire-hold-until 620 --end-tick 1100 \
  --pose-um 5000000,2200000,269231,1570796,0,1000000 \
  --d27-probe --face-trace --iso /mnt/asphalt
```

**Not captured:** the isolation smoke passed and the shim reported verified hooks, but
no race or prepared pose was reached. The isolated screenshot showed the course selector;
the reason the timed route did not enter the race is unverified. The game session remained
live past its configured 900-second bound and was terminated; the runner exited 143. Its
cleanup removed the private QA binding and restored the prefix's built-in `dinput.dll`
(the remaining DLL hash differs from the shim; no backup file remained). No live game or
runner process remained. The run cannot support a terrain or Plasma parity claim. All
artifacts remain in the ignored run directory and its linked runtime trace.

As a control, the native projectile replay was rebuilt from the current source and run on a
copy of `mcr13-t-w47-lateral-missile-a`. Its 602 compared ticks had no count, field or owner
immunity mismatch at tolerance 2e-5 (largest absolute field difference 8.96e-8). This is a
cached Missile comparison, not evidence for Plasma. The lateral Plasma capture remains open.

### Round 22: lateral Plasma capture and telemetry-driven replay

The gated two-driver route reached world 47 (`course_id = 47` in telemetry) with a
prepared Plasma shot in `mcr13-r22-w47-plasma-a`. The shim prepared P0's pose and one
weapon round; P1 was parked at approximately (1.764, 0.721), away from the shot path.
The manifest records canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, DAT SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`, verified hooks,
race entry, runner exit 0 and profile restoration. The shim log confirms pose tick 499
and weapon ID 2. The prepared shot and the second stationary participant distinguish this
from a natural solo gameplay capture.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r22-w47-plasma-a \
  --buy none --model 0 --world 47 --pose-um 5000000,2200000,269231,1570796,0,1000000 \
  --pose-tick 499 --p0-key 500:620:0x40 --shim FUN_PREPARE_POSE_WEAPON=2 \
  --d27-probe --end-tick 1100 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r21-projectile \
  analysis/qa_harness/fun_proj_native_replay.cpp \
  build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
# Copy qa-io to mcr13-r22-plasma-proj-compare and write a projectile-comparator manifest
# with world=47, weapon_id=2, rear_mine=false, pose_tick=499, fire_tick=500,
# fire_hold_until=620 and end_tick=1100. Keep the original run manifest unchanged.
python3 analysis/qa_harness/fun_proj_compare.py \
  analysis/raw/qa-harness/mcr13-r22-plasma-proj-compare --native-bin /tmp/mcr-r21-projectile
```

**Observed:** the projectile is live at ticks 504..585. At 504 its XYZ is approximately
(5.0, 2.3259041, 0.3073362) and direction Z is 0.0196337; at 585 its Z is 0.3669737.
The ground call at tick 586 changes lifetime to negative, with projectile Z 0.3677100 and
stored ground increasing from 0.3624966 to 0.3715156. This is ground-routine expiry,
not a measured wall reflection. The original ground handler is `FUN_00412190` (RVA
`0x12190`), with the ground-expiry comparison at VA `0x412403` (see the function map).

**Differential:** the replay uses the original's per-tick car telemetry for the muzzle and
owner contact, and compares 602 ticks, with no count, field or owner-immunity mismatch at
tolerance 2e-5. Maximum XYZ difference is 5.0e-9, stored-ground difference 2.1e-7; 82
owner-immunity rows agree. The comparison does not validate the native car's own trajectory,
a lateral wall bounce, another vehicle contact, or layered terrain. Raw captures and the
adapter manifest and outputs are local, ignored artifacts.

### Round 23: Quantumtorpedo on the lateral-bank setup

`mcr13-r23-w47-quantum-a` repeats round 22's world-47 pose and two-driver gated route,
with `FUN_PREPARE_POSE_WEAPON=7` instead of 2. P1 stays parked at its grid position.
The manifest records the same pinned EXE and DAT hashes as round 22, verified hooks,
race entry, runner exit 0 and profile restoration. Telemetry reports course ID 47 and
the shim logs pose tick 499 and weapon ID 7. Capture is prepared, not natural gameplay.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r23-w47-quantum-a \
  --buy none --model 0 --world 47 --pose-um 5000000,2200000,269231,1570796,0,1000000 \
  --pose-tick 499 --p0-key 500:620:0x40 --shim FUN_PREPARE_POSE_WEAPON=7 \
  --d27-probe --end-tick 1100 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --iso /mnt/asphalt
# Copy qa-io into mcr13-r23-quantum-proj-compare and use the round-22 adapter manifest,
# changing its run name and weapon_id to 7. The original manifest is kept unchanged.
python3 analysis/qa_harness/fun_proj_compare.py \
  analysis/raw/qa-harness/mcr13-r23-quantum-proj-compare --native-bin /tmp/mcr-r21-projectile
```

**Observed:** the shot is live from tick 504 through 593. Its Y direction changes from
approximately +0.9998072 at tick 562 to -0.9998072 at tick 563; the edge call at 563
returns with a live projectile and the reversed path. Projectile Z is approximately
0.2853080 against stored ground 0.2553080 from ticks 540 through 593. At tick 594 the
shot disappears and P0 health falls from 60 to -40 with source 0; neither the edge nor
the ground call marks expiry at that tick. A returning self-hit is consistent with these
observations, but its contact predicate was not traced in this run. The relevant original
edge handler is `FUN_00412ad0` (RVA `0x12ad0`), called from the projectile manager
`FUN_004117c0` (RVA `0x117c0`).

**Differential:** with original per-tick car telemetry, 602 ticks match at tolerance 2e-5,
including the direction reversal; 90 immunity rows agree. Maximum absolute XYZ error is
8.93e-8 and stored-ground error 1.20e-7. The same-pose Plasma shot in round 22 travels
further along +Y and expires in the ground routine at tick 586. These two prepared shots
provide a bounded comparison, not proof of general lateral-wall or layered-terrain parity.
The cause of the differing paths is not isolated to a single parameter, and native vehicle
motion and health are not compared by this projectile-only replay.

### Round 24: returning Quantumtorpedo contact and combat regression

`mcr13-r24-w47-quantum-contact-a` repeats round 23 with `--contact-probe` and end tick
700. Its manifest records the pinned hashes, verified hooks, race entry, runner exit 0
and restored profile. The read-only probe wraps `FUN_0040a680` (RVA `0xa680`) at call
site VA `0x4118f8`; it records the predicate inputs and result without changing the call.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py \
  --name mcr13-r24-w47-quantum-contact-a --buy none --model 0 --world 47 \
  --pose-um 5000000,2200000,269231,1570796,0,1000000 --pose-tick 499 \
  --p0-key 500:620:0x40 --shim FUN_PREPARE_POSE_WEAPON=7 --contact-probe \
  --end-tick 700 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --iso /mnt/asphalt
python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r24-w47-quantum-contact-a --native-bin /tmp/mcr-r19-pair \
  --model0 0 --model1 0 --weapon 7 --rounds 1 --fire-tick 504 --hold-until 619 \
  --end-tick 700 --world 47 --pose-at
```

**Observed:** at tick 594 the predicate returns true for a car at (5.0, 2.2, 0.255308),
the recorded position of the shooter. Its projectile segment goes from Y 2.329028 to
2.289105. The probe's participant index is -1, a known probe limitation; the position
identifies the car here, since the other car remains at (1.764291, 0.720574, 0). At the
same tick P0 health changes 60 to -40 with source 0 and the projectile disappears.
The predicate is also true on launch at tick 504, while immunity is active. This confirms
a returning self-contact for this setup, not all possible self-damage cases.

**Differential:** `CombatScenario` advances its own vehicles and projectiles (not original
per-tick vehicle telemetry), and with the prepared tick-499 pose matches health and planar
position/velocity on all 202 compared ticks per participant. Projectile field maximum
absolute error is 1.20e-7 at tolerance 2e-5, with no count or field mismatch. This replay
has no car-to-car step enabled; the two cars remain separated. The earlier round-23
capture also matches in the same scenario over 602 rows per participant.

`tests/fun/fun_quantum_return_asset_test.cpp` embeds selected original rows and exercises the
production `CombatScenario`: direction and Y before and after the tick-563 reflection,
owner health before and after tick 594, self-hit attribution and shot removal. The
`fun-quantum-return-local-asset` test passes in dev and core with the canonical DAT;
the asset gate skips it when that DAT is missing. This is a bounded regression for one
prepared model, pose and terrain, not evidence for broader natural gameplay.

### Round 45: Quantumtorpedo crest and boundary reflection

The isolated `mcr13-r45-w47-quantum-crest-a` run uses the pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. At tick 499 the shim prepared P0's flat-ground pose `(0, 2.4, 0)`, heading +X, and one Quantumtorpedo round; P1 remained parked away from the path. Hooks and race entry were verified, the runner exited 0, and the profile was restored. This is a prepared shot, not a natural purchase.

**Observed:** the shot is live at tick 504. At tick 647 its X is 4.91421175, Z is 0.27077979 and stored ground is 0.24077980 on the ascent. At tick 700 it is on the plateau, X 8.00588131, Z 0.52999997 and ground 0.5. The `FUN_00412ad0` (RVA `0x12ad0`) edge call at tick 710 returns with the shot live and XY direction changed from `(1, 0)` to approximately `(-0.41488707, 0.90987295)`; Z stays 0.52999997. By tick 1000, after further reflections, Z has descended to 0.22268899 above stored ground 0.19268899. It remains live at tick 1100. No original edge identity was recorded.

**Differential:** the per-tick telemetry-driven projectile replay matches all 602 sampled ticks, including 597 owner-immunity rows, without count or field mismatch at tolerance `2e-5`. Maximum XYZ difference is `6.00e-8` and ground difference `5.95e-8`. A static-car replay also matches this run; the asset-gated `fun-projectile-original-trace-local-asset` test checks original samples on the climb, plateau, tick-710 reflection, and descent. The earlier Plasma crest capture uses the same commanded pose on world 47 but a separate one-driver route: its Z remains near 0.04 and it expires on the rising terrain before the wall (section 4.3). Together these are a bounded comparison of two prepared runs, not proof for every slope, edge, layer or moving vehicle.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r45-w47-quantum-crest-a \
  --buy none --model 0 --world 47 --pose-um 0,2400000,0,0,1000000,0 --pose-tick 499 \
  --p0-key 500:620:0x40 --shim FUN_PREPARE_POSE_WEAPON=7 --d27-probe --end-tick 1100 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 480 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r45-projectile \
  analysis/qa_harness/fun_proj_native_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
# Copy qa-io into an ignored adapter directory and write manifest.json with world=47,
# weapon_id=7, rear_mine=false, pose_tick=499, fire_tick=500, fire_hold_until=620, end_tick=1100.
python3 analysis/qa_harness/fun_proj_compare.py \
  analysis/raw/qa-harness/mcr13-r45-quantum-crest-proj-compare --native-bin /tmp/mcr-r45-projectile
```

Ignored trace SHA-256: `fun_proj_state.bin` `31a5bf9bbf819c4a5b88e48e911fe20f94723f7b7b54fdce9c01bf7128c25fd9`, `fun_proj_edge_calls.bin` `3cec0d6c661bc82b1d607a3932780d38fbf5fc5cb7cea31342b8424969a6be9f`, `fun_proj_ground_calls.bin` `2812651fb0c9559a37148b9f2882d3df97d2552aa73363eb614c03129941936a`, `compare_summary.json` `dec0fd16132bb8c4034d98de2923ec7ebc1277f7d3ee01b757e66be2b3931f70`.

### Round 51: matched Plasma and Quantumtorpedo slope setup

The isolated `mcr13-r51-w47-plasma-crest-a` run uses executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
It repeats round 45's two-driver world-47 setup, model 0, parked P1, tick-499
prepared pose `(0, 2.4, 0)` facing +X, and tick-500..620 fire input. The only
intentional setup change is the prepared weapon ID, from Quantumtorpedo 7 to
Plasma 2; neither is a natural garage purchase. The headless runner verified
its hooks, entered the race, exited successfully and restored the profile.

**Observed:** Plasma remains at Z 0.039999999 as the ground rises. At tick 600
its X is 3.726710320 and its stored ground is 0.039677009. At tick 601 the
original `FUN_00412190` (RVA `0x12190`) ground call changes lifetime from 383 to
-1 as ground rises to 0.046027601, and the shot is absent afterward. No edge
expiry is recorded. Under the otherwise matching round-45 setup,
Quantumtorpedo climbs the slope, reflects on the plateau at tick 710, and later
descends. Plasma never reaches that wall in this experiment; this does not
establish its behavior for a slope-wall collision.

**Differential:** telemetry-driven native replay matches all 602 sampled ticks,
including 97 owner-immunity rows, with no count, field, or immunity mismatch
at tolerance `2e-5`; maximum X error is `4.96e-9`, Z `5.94e-12`, and ground
`1.91e-9`. `fun-projectile-original-trace-local-asset` checks the original
Plasma samples and ground-expiry tick alongside the existing Quantumtorpedo
crest and reflection samples. These are bounded prepared-state comparisons.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r51-w47-plasma-crest-a \
  --buy none --model 0 --world 47 --pose-um 0,2400000,0,0,1000000,0 --pose-tick 499 \
  --p0-key 500:620:0x40 --shim FUN_PREPARE_POSE_WEAPON=2 --d27-probe --end-tick 1100 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 480 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r51-projectile \
  analysis/qa_harness/fun_proj_native_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
mkdir -p analysis/raw/qa-harness/mcr13-r51-plasma-crest-proj-compare
ln -s ../mcr13-r51-w47-plasma-crest-a/qa-io \
  analysis/raw/qa-harness/mcr13-r51-plasma-crest-proj-compare/qa-io
cat > analysis/raw/qa-harness/mcr13-r51-plasma-crest-proj-compare/manifest.json <<'JSON'
{"world":47,"weapon_id":2,"rear_mine":false,"pose_tick":499,"fire_tick":500,"fire_hold_until":620,"end_tick":1100}
JSON
python3 analysis/qa_harness/fun_proj_compare.py \
  analysis/raw/qa-harness/mcr13-r51-plasma-crest-proj-compare --native-bin /tmp/mcr-r51-projectile
```

Ignored trace SHA-256: `fun_proj_state.bin`
`21a22da5692ad53f992d95de2de504a6f9843c275f138d1e24c172a7ddc90db5`;
`fun_proj_ground_calls.bin`
`3e87481b8a1bd39925d4e9e3cc31bca5c130caaceefab635e68d1ee0be1ad0ae`;
`compare_summary.json`
`04e3c2b6c512bfa9aa56b1145e2be086b7b23225aef6df4a5919602c997598b2`.

### Round 52: airborne Plasma edge crossing and muzzle yaw timing

The isolated `mcr13-r52-w41-airborne-plasma-a` run uses the pinned executable
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
At tick 499 the shim prepared model 0 at `(-4.158753, 5.352, 0.5)`, yaw
`3.356126`, forward XY `(-0.977076, -0.212891)`, zero planar velocity, and one
Plasma round. P1 remained parked; the original input, movement, projectile and
edge handlers ran. This is a prepared airborne state, not a natural jump. The
isolated runner verified hooks, entered the race, exited 0 and restored the profile.

**Observed:** in the earlier ground-level `mcr13-t-w41-plasma-bounce-a` setup,
the shot reflects at tick 526 near `(-5.05, 5.16)`. In this elevated setup,
its direction stays approximately `(-0.977043629, -0.212132648, 0.019633692)`
and the shot crosses that boundary: X changes from `-5.051214218` at 525 to
`-5.087853432` at 526. The edge call at 526 sees nine candidate faces and leaves
the shot live; its Z is `0.554302335`, stored ground before the call is 0.
The exact accepted edge identity is not logged. This agrees with the static
height gate in `FUN_00412ad0` (RVA `0x12ad0`, `0x412cd2..0x412cf1`); it does
not isolate the edge intersection independently of the trace and known course
geometry, and is not evidence for other face flags or layers.

**Yaw correction:** original telemetry records yaw `3.3556788477372437` at tick
503 and `3.355391226339478` at tick 504. The old native used tick-503 yaw,
yielding first divergence at 504 and maximum Y error `1.20e-3`. Original x86
writes the new yaw at `0x4090bc..0x4090c2` and reads it for the matrix rebuild
at `0x409476..0x40948c`; `0x409459..0x409471` reads pitch before its subsequent
update. Native now uses current yaw and previous pitch/roll for that matrix.
With telemetry-driven car state, 302 rows match with no count or field mismatch
at `2e-5`, all 112 immunity rows match, maximum XY error `5.01e-9` and ground
error `2.09e-7`. The original direction and positions at ticks 504, 526 and 527
are embedded in `fun-projectile-original-trace-local-asset`. The earlier
world-47 lateral Missile, uphill Missile, Quantumtorpedo crest and Plasma crest
replays each still match all 602 rows at `2e-5`. Other changing-yaw, rolling,
and airborne configurations remain unverified.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r52-w41-airborne-plasma-a \
  --buy none --model 0 --world 41 \
  --pose-um=-4158753,5352000,500000,3356126,-977076,-212891 --pose-tick 499 \
  --p0-key 500:620:0x40 --shim FUN_PREPARE_POSE_WEAPON=2 --d27-probe --end-tick 800 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 420 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r52-projectile \
  analysis/qa_harness/fun_proj_native_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
mkdir -p analysis/raw/qa-harness/mcr13-r52-airborne-plasma-compare
ln -s ../mcr13-r52-w41-airborne-plasma-a/qa-io \
  analysis/raw/qa-harness/mcr13-r52-airborne-plasma-compare/qa-io
cat > analysis/raw/qa-harness/mcr13-r52-airborne-plasma-compare/manifest.json <<'JSON'
{"world":41,"weapon_id":2,"rear_mine":false,"pose_tick":499,"fire_tick":500,"fire_hold_until":620,"end_tick":800}
JSON
python3 analysis/qa_harness/fun_proj_compare.py \
  analysis/raw/qa-harness/mcr13-r52-airborne-plasma-compare --native-bin /tmp/mcr-r52-projectile
```

Ignored trace SHA-256: `fun_proj_state.bin`
`5fc4128f1d45693b03728c33b95dc5b731da8a666ac4df701b6a487419430668`;
`fun_proj_edge_calls.bin`
`6e12c72dfcd5a3498fe3605fb0855a7df08c7ce99f00f71b6c38fcc031af7ba6`;
`compare_summary.json`
`df9a2d87b96dea9277520133f6de09e020a5a5b228106718f82e6c4e31f48137`.

### Round 53: airborne machine-gun boundary and ground expiry

The isolated `mcr13-r53-w41-airborne-machinegun-a` run uses the pinned
executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
It repeats the two-driver prepared airborne pose and scripted input of round
52, preparing machine gun ID 0 instead of Plasma. P1 is parked. Original input,
movement, projectile and collision handlers run unchanged. Hooks and race entry
were verified, the runner exited 0, and the profile was restored.

**Observed:** the shot crosses the same boundary at tick 515: at 514 it is at
`(-5.051214218, 5.158229828, 0.553566754)`; at 515 the edge call sees nine
candidate faces and leaves lifetime at 32756 before the common decrement, and
the shot is at `(-5.124492645, 5.142319679, 0.555039287)`. In the ground-level
round-48 setup, the edge handler instead expires the machine-gun shot at 515.
The elevated shot continues until the ground routine `FUN_00412190` (RVA
`0x12190`) removes it at tick 560, when shot Z `0.621303260` is below sampled
ground `0.673556805`. The crossed edge's exact identity was not logged; the
comparison is bounded to this prepared pose and known course geometry.

**Differential:** the telemetry-driven native replay matches all 302 sampled
ticks, 56 immunity rows and the ground expiry, with no count or field mismatch
at tolerance `2e-5`; maximum XY error `5.01e-9`, Z error `4.23e-10`, ground
error `2.09e-7`. The canonical-asset projectile regression checks the boundary
crossing and ground expiry. This complements the prepared Plasma crossing in
round 52 and does not establish natural-jump, other-weapon or layer behavior.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r53-w41-airborne-machinegun-a \
  --buy none --model 0 --world 41 \
  --pose-um=-4158753,5352000,500000,3356126,-977076,-212891 --pose-tick 499 \
  --p0-key 500:620:0x40 --shim FUN_PREPARE_POSE_WEAPON=0 --d27-probe --end-tick 800 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 420 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r53-projectile \
  analysis/qa_harness/fun_proj_native_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
mkdir -p analysis/raw/qa-harness/mcr13-r53-airborne-machinegun-compare
ln -s ../mcr13-r53-w41-airborne-machinegun-a/qa-io \
  analysis/raw/qa-harness/mcr13-r53-airborne-machinegun-compare/qa-io
cat > analysis/raw/qa-harness/mcr13-r53-airborne-machinegun-compare/manifest.json <<'JSON'
{"world":41,"weapon_id":0,"rear_mine":false,"pose_tick":499,"fire_tick":500,"fire_hold_until":620,"end_tick":800}
JSON
python3 analysis/qa_harness/fun_proj_compare.py \
  analysis/raw/qa-harness/mcr13-r53-airborne-machinegun-compare --native-bin /tmp/mcr-r53-projectile
```

Ignored trace SHA-256: `fun_proj_state.bin`
`68917122dfa38370f64d2c1dd8af40c1d5f96eb86f70f106daac0c5f6db62a60`;
`fun_proj_edge_calls.bin`
`0c03afbed7b9a32ee23887a0f2a84a3410a850aca8240b69c7c62a88a03e01e3`;
`compare_summary.json`
`6879871e80f4baad188f9654679765b7ea8eddb4e648d911e4feb5a48e45abe8`.

### Rounds 63–64: matched Plasma and Quantumtorpedo reflection at a banked boundary

The isolated captures `mcr13-r63-w47-plasma-near-edge-a` and `mcr13-r64-w47-quantum-near-edge-a` use executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. Both use the same two-driver world-47 route, model 0, parked P1, tick-499 prepared P0 pose `(5, 3.2, 0.255308)`, yaw `1.570796`, and fire input at ticks 500–620; only the prepared weapon ID changes. Both runs verified hooks and race entry, exited 0 and restored the profile. These are prepared shots, not natural garage purchases. At tick 503 the original car has roll `-0.16775787` radians; this is a banked setup.

**Observed:** Plasma is at `(4.99334097, 3.40171361, 0.29474971)` at tick 506 with Y direction +1 and stored ground `0.25418028`. At tick 507 its Y direction is -1 and Y is `3.36421371`; the `FUN_00412ad0` (RVA `0x12ad0`) call returns with the shot live. The projectile disappears at tick 510 as P0 health falls 60 to 30 with source 0. Neither the edge nor ground wrapper marks expiry that tick; the return and damage are consistent with owner contact, but the contact predicate was not instrumented here. The shot's Z at reflection is about 0.04057 above stored ground, inside the static 0.05 height gate. This contrasts with round 22's higher Plasma shot, which crosses the boundary and later expires on rising ground.

Quantumtorpedo reaches the same local boundary: at tick 514 Y is `3.40379715`, Y direction +1, Z `0.28418013`, ground `0.25418013`; at tick 515 Y is `3.39129710` and Y direction -1. Its ground-following offset is about 0.03. The projectile disappears at tick 523 as P0 health falls 60 to -40 with source 0, again consistent with a return hit without an instrumented contact predicate. The reflection call leaves it live. This pair demonstrates reflection of both weapons at this prepared banked boundary, alongside round 51's ground expiry versus slope-following. The original selected edge identity and normal are not recorded, so it does not establish which edge or face flags produced the outcome or prove all slope-wall cases.

**Differential:** original-telemetry-driven native projectile replay matches both captures for 302 sampled ticks with no count, field or owner-immunity mismatch at `2e-5`. Plasma maxima: XY `4.94e-9`, Z `1.23e-10`, ground `3.01e-8`. Quantumtorpedo maxima: XY `4.59e-9`, Z `3.03e-8`, ground `3.00e-8`. The `fun-projectile-original-trace-local-asset` test embeds the banked launch orientation and checks both reflection samples and native owner damage; the projectile comparison itself supplies original per-tick car telemetry and does not compare native vehicle motion or health. Layered terrain, other banks, edge identities and natural firing remain open.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r63-w47-plasma-near-edge-a \
  --buy none --model 0 --world 47 --pose-um 5000000,3200000,255308,1570796,0,1000000 \
  --pose-tick 499 --p0-key 500:620:0x40 --shim FUN_PREPARE_POSE_WEAPON=2 \
  --d27-probe --end-tick 800 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 420 --iso /mnt/asphalt
# Repeat with --name mcr13-r64-w47-quantum-near-edge-a and FUN_PREPARE_POSE_WEAPON=7.
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r63-projectile \
  analysis/qa_harness/fun_proj_native_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
# For each run create a separate ignored adapter with qa-io linked to the run and
# manifest.json containing world=47, weapon_id=2 or 7, rear_mine=false,
# pose_tick=499, fire_tick=500, fire_hold_until=620, end_tick=800.
python3 analysis/qa_harness/fun_proj_compare.py analysis/raw/qa-harness/mcr13-r63-plasma-compare --native-bin /tmp/mcr-r63-projectile
python3 analysis/qa_harness/fun_proj_compare.py analysis/raw/qa-harness/mcr13-r64-quantum-compare --native-bin /tmp/mcr-r63-projectile
```

Ignored trace SHA-256: Plasma `fun_proj_state.bin` `ada1ab9e90b60a599f50ed32ca1ec3ec2bb0f43140d2954a39184e43f380f512`, `fun_proj_edge_calls.bin` `59d8e92f2ab489ca325297721479bffc549bdbb217ae2c02b1b72cb4ee9de3af`, `compare_summary.json` `11941de21113168cc224276ceb188db9b6163108d3ef451e8e4c36412b83e7b5`; Quantumtorpedo `fun_proj_state.bin` `e8bb6cd5e8f9733ed00577df0cccc891d7ad0350449169c21409d2adbd1b7565`, `fun_proj_edge_calls.bin` `b2789d3e2bbe4baf5e5f8bf6ba81c9d2c09e32dcb76f880de79b7284aa6ef4ce`, `compare_summary.json` `b17f6838d518d199ea87a5845cd52178aeaeb6e1babb78ac736fd96d523c8b87`.


## Round 189: Missile climbing the world-43 ramp

**Prepared Original setup:** after a native-only direction survey selected a route without an early side-wall hit, isolated run `mcr13-r189-w43-missile-ascent` set model-0 car position `(-3.37, 3.2, 0)`, yaw `1.570796` and horizontal forward `(0, 1)` at tick 499, prepared one Missile and held fire from tick 500. The original trigger, projectile and terrain routines ran normally. The runner used the pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`; it verified hooks, entered the race, applied the pose, and exited 0. This is prepared state, not a natural driving launch.

**Observed Original:** the first live projectile is tick 504. Ground height rises from `0.007514125` at tick 544 to `0.246905327` at 564, `0.632637918` at 584 and `0.75` at 604; missile Z at those ticks is respectively `0.037514124`, `0.276905328`, `0.662637889` and `0.779999971`. At tick 634 the original edge routine removes it after it has reached the plateau. The exact Original edge identity is not captured. A telemetry-driven native replay compares all 302 ticks with no count, field or owner-immunity mismatch (130 immunity rows); maximum XYZ error is `6.01e-8` and ground-height error `6.0e-8`. A static-car replay also matches this prepared case. The canonical-DAT-gated `fun-projectile-original-trace-local-asset` regression checks five Original samples and tick-634 edge expiry.

For comparison, the earlier prepared `mcr13-w43-plasma` capture used yaw `1.2` from the same start point, and its ground handler removes Plasma at tick 537 as ground rises from `0.038979635` to `0.046271373` above its Z `0.04`. Its 602-tick native replay matches (maximum XY error `4.9e-9`). A separate Missile at that heading, `mcr13-r188-w43-missile-steep`, hits an edge at tick 553 with ground about `0.0432`; its 602-tick native replay matches (maximum XYZ error `5.0e-9`). These are different headings, and neither the Plasma nor the r188 Missile reaches the steep climb. Other ascent angles, natural firing, layered geometry and the exact edge remain unverified.

```sh
python3 analysis/qa_harness/fun_prepared_pose_run.py --world 43 --weapon 3 --name mcr13-r189-w43-missile-ascent --pose-um=-3370000,3200000,0,1570796,0,1000000 --face-trace --end-tick 800 --timeout 600 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r189-projectile analysis/qa_harness/fun_proj_native_replay.cpp build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
python3 analysis/qa_harness/fun_proj_compare.py analysis/raw/qa-harness/mcr13-r189-w43-missile-ascent --native-bin /tmp/mcr-r189-projectile
ctest --preset dev -R '^fun-projectile-original-trace-local-asset$' --output-on-failure
```

## Round 204: oblique Plasma reflections on a bank

The isolated `mcr13-r204-w47-plasma-oblique-bank` capture used the pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. A native-only direction survey selected an oblique shot; the Original run prepared model-0 position `(5, 3.2, 0.255308)`, yaw `1.0` and Plasma, then let the original trigger and projectile routines run. This is prepared state, not a natural driving launch. The runner verified hooks and race entry, applied the pose and exited 0.

**Observed:** at tick 507 the projectile is at `(5.1219492, 3.4003112, 0.3164397)`, with direction `(0.5381032, 0.8379792, 0.0907515)` and stored ground `0.2759600`. At tick 508 its Y direction reverses to `-0.8379792` while X and Z direction remain unchanged; the edge call leaves the shot live. It travels away from the owner and reflects a second time at tick 571, changing Y direction back to `0.8379792` at `(6.4133921, 1.4520078, 0.5342436)` with stored ground `0.4901478`. At tick 800 it remains live. The captured edge call reports candidate counts and the post-call state, not the selected edge identity; the reversal observed across these ticks is consistent with reflection at the boundaries but does not identify their face flags. Static x86 in `FUN_00412ad0` (RVA `0x12ad0`, `0x412cd2..0x412cf1`) compares projectile Z minus stored ground with the `0.05` height threshold before its edge response.

**Differential:** using each Original car telemetry row, native matches all 302 recorded ticks at tolerance `2e-5`, including 297 owner-immunity rows and both direction changes. Maximum absolute XYZ errors are `4.95e-8`, `4.93e-9` and `4.99e-9`; maximum direction error is `5.92e-8`, ground-height error `8.94e-8`, with no count, field or immunity mismatch. The asset-gated regression freezes the recorded firing pose and checks four Original samples bracketing both bounces; it does not claim that the sliding car itself matches. Other headings, selected edge identities, layered terrain and natural firing remain open.

```sh
python3 analysis/qa_harness/fun_prepared_pose_run.py --world 47 --weapon 2 --name mcr13-r204-w47-plasma-oblique-bank --pose-um=5000000,3200000,255308,1000000,540302,841471 --face-trace --end-tick 800 --capture-tick 504 --capture-tick 506 --capture-tick 508 --capture-tick 510 --capture-tick 512 --capture-tick 514 --timeout 600 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r204-projectile analysis/qa_harness/fun_proj_native_replay.cpp build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
python3 analysis/qa_harness/fun_proj_compare.py analysis/raw/qa-harness/mcr13-r204-w47-plasma-oblique-bank --native-bin /tmp/mcr-r204-projectile
ctest --preset dev -R '^fun-projectile-original-trace-local-asset$' --output-on-failure
```

Ignored trace SHA-256: projectile state `80ef767bc50dd273b909fc6f5148c78f7ebdef035303d60b7d2224986eff5894`, edge calls `c90cc75042590a221ee5a8ae7e0f8af3eb9208ae31483b46564177d81abbc38a`, comparison summary `797357fe949166e53711a27655a2362649ed236f3a8c7d65a6cfbb4b96932da0`.

### Round 205: in-game view of the first banked reflection

The native frontend capture `mcr13-r205-w47-plasma-native` uses world 47 and a QA-only car pose seeded from Original tick 503; native firing, projectile update, collision and rendering run normally. It uses model 0, paint 8 and realistic shadows. The actual pre-HUD gameplay frame pairs Original 506/native 402 and Original 508/native 404 show the shot before and after its first reversal. Lifetime and layer match; maximum XYZ/direction difference is `2.288819e-5` world units (position dominates), so these are tolerance-aligned, not exact state. Each 60×40 projectile region matches in RGB565 (0/2,400 differing pixels); each complete 640×460 viewport differs by 792/294,400 pixels. The second reflection is not shown and full-frame parity is not established. The Original run is the prepared r204 capture described above; native car state was seeded, not replayed through the full original vehicle physics.

```sh
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_BANK_PLASMA=1 MCR_QA_MATCH_REALISTIC_SHADOWS=1 MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=400,402,404,406,408,410 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --plasma-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r205-w47-plasma-native --timeout 180
python3 analysis/qa_harness/fun_bank_plasma_visual_compare.py analysis/raw/qa-harness/mcr13-r204-w47-plasma-oblique-bank/qa-io analysis/raw/qa-harness/mcr13-r205-w47-plasma-native analysis/raw/qa-harness/mcr13-r205-w47-plasma-native/pr-evidence --expect-matched-regions
```

## Round 206: layered course-10 bridge deck, reflections and the layer switch

Course 10 (a layer-1 deck over layer-0 roads, [layered terrain evidence](MCR-13-LAYERED-TERRAIN.md))
loaded through the QA course-resource override (`FUN_COURSE_RESOURCE=10`, menu stage 41). Three prepared
Original runs, each compared with the native replay (tolerance 2e-5; all maximum differences are about
5e-9):

- `mcr13-c10-quantum-deck-a` (Quantumtorpedo): 197 projectile rows and immunity exact; the layer changes
  from 1 to 0 at tick 607 in both the original and the native; no direction sign change through tick 700.
- `mcr13-c10-plasma-deckwall-b` (Plasma): reflects off the north deck wall at tick 523; 38 rows; the shot
  ends at 541 (the removing routine is not recorded).
- `mcr13-c10-plasma-deckwall-c` (Plasma): the layer-1 deck walls reflect at 524, 551, 578 and 605; the layer
  changes from 1 to 0 at 607; the layer-0 walls reflect at 632, 659 and 686; 197 rows; zero layer mismatches
  against the original's layer byte.

The native replay and the three compares were rerun on 2026-12-11 after the triangle-containment precision
change (D-38); the numbers did not change. Labels: the Original behaviour is **observed**; the native
agreement is **observed** within the stated tolerance. Not observed: the world-40 overpass (unreachable by menu,
[round 11](#round-11-addendum-world-40-reachability-and-the-terrain-rows-2026-12-08); blocked in the 2026-12-11 override attempt, [layered terrain evidence](MCR-13-LAYERED-TERRAIN.md) section 6), a layer-1 ramp-top transition,
the closed-gate D1 branch at this geometry, and the original face identities behind each reflection.
