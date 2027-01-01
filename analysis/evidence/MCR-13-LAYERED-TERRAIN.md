---
title: "MCR-13 layered terrain: static audit, course-10 bridge runs and the world-40 blocker"
summary: "Audit of the projectile ground, edge and layer handling against pinned x86, a QA-only course-resource override that loads canonical course 10 (a layer-1 deck over layer-0 roads), three matched Original runs on that deck with the layer switch and deck-wall reflections matched by the native, a native triangle-containment precision fix that follows each original routine's x87 arithmetic, the course reachability census, and the world-40 overpass attempt (blocked)."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - projectiles
  - terrain
  - layers
  - mcr-13
---

# MCR-13: layered terrain

- Investigation date: 2026-12-11.
- Canonical executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
  (pinned in [MCR-13-TERRAIN-SLOPE-MATRIX.md](MCR-13-TERRAIN-SLOPE-MATRIX.md); not re-hashed in this pass).
- Mounted DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
  (logged by the headless runner in each run's `runner_stdout.log`, read-only mount `/mnt/asphalt`).
- QA shim SHA-256 (`analysis/raw/qa-harness/bin/dinput.dll`):
  `cae272d9246dd63e865351bc9b12f15ef8905525fa8a160c22a2ec952725670b`, recorded in each manifest.
- Labels: **observed** (Original runtime or native run against a cited capture), **static** (pinned x86
  or course data), **inferred** (a static conclusion no run checked), **untested** (no evidence).

## 1. Static audit of the projectile ground, edge and layer handling

| Item | Address (pinned exe) | Reading | Label |
| --- | --- | --- | --- |
| Caller order in the per-shot update `FUN_004117c0` | `0x4117ff` advance `FUN_00411b40`; `0x411884` candidate collector `FUN_0044c4c0`; `0x4118a2` edge `FUN_00412ad0`; `0x4118c5` ground `FUN_00412190`, taken only when lifetime `>= 0` (`cmp`/`jl` at `0x4118a7`) | Native `!hit \|\| reflected \|\| (bit2 == 0 && gate closed)` is the same condition. | static |
| Edge layer gate | `0x412b51..0x412b60` | Face layer (`+0x0c`) must equal slot layer (`+0x323`). Only faces at the matching layer are candidates. | static |
| Ground selection | `FUN_00412190`, candidate loop `0x4121d2..0x412249` | First containing face is kept; a later containing face replaces it when its height is below slot Z (`0x412264..0x412297`). | static |
| Ground layer write | `0x4122dc` | The slot layer is written only when a containing face is chosen; a fallback (no face) keeps the previous layer. | static |
| Spawn layer | `0x4116b4` (`mov BYTE PTR [...+0x323],0`) | New shots start on layer 0. | static |
| Edge height gate (D1) | `0x412cd2..0x412cf1` | (table Z `[48*index + 0x300]` minus stored ground `+0x314`) compared with double `0.05` (`fcomp` qword `ds:0x45c488`). The operand is static; the gate value was never probed. | static |
| Face flag bypass | `0x412cc4..0x412ccd` | Face flag `+0x0d` bit `0x02` reflects without the height gate. | static |

Native conclusions (static, matching the pinned x86): caller order, layer gate, the layer write rule,
spawn layer 0, and the candidate order shared by the edge and ground routines. D1 is closed at the
instruction level; its closed-gate branch is observed only at trajectory level (section 5). No
course-10 face has flag `0x02` (course dump, 612 faces), so the height gate governed every course-10
edge contact.

## 2. Triangle containment precision (fix)

The two original ground queries test a point against a triangle with three cross products `<= 0`, but
they do the arithmetic differently:

- **Projectile ground `FUN_00412190`, `0x4121f7..0x41222c`.** The cross product stays on the x87 stack
  from the first `fld` to `fsubp`, with no `DWORD` store, and is compared with `0.0f` (`ds:0x45c358`)
  at `0x41222c`. The intermediates are 53-bit (D-28). Native: double intermediates from float operands.
- **Car ground `FUN_0040a0a0`, `0x40a14e..0x40a170`.** `dx` and `dy` are stored as `float`
  (`fstp DWORD` at `0x40a13f` and `0x40a14a`), the cross product is stored as `float` (`0x40a168`), and
  it is compared with `0.0f` at `0x40a170`. Native: `float` `dx`, `dy` and `float(cross)`, with the
  products in double.

Before this change the native `point_in_triangle_2d` used `float` for every operation, which matched
neither routine. It is replaced by `original_projectile_point_in_triangle_2d` and
`original_car_point_in_triangle_2d` (`src/simulation/original_physics.cpp`, declared in
`include/mcr/simulation/original_physics.hpp`).

Sensitivity, from a one-off sampling probe of near-edge points (not committed): the float and 53-bit
sign disagree on 882 of 73440 samples on course 10 (1.2%) and on 8368 of 261840 on course 40 (3.2%).

Pinned case (`tests/simulation/original_point_containment_test.cpp`, asset-free, ctest `original-point-containment`):
course 10 face (8, 9, 10), point `(-2.9889636, 1.7548561)` on the hypotenuse, float32 operands.
- Projectile query: cross `+2.42e-8` on the hypotenuse, rejects (`inside == false`).
- Car query: `dy = float(v10.y - v9.y) = -3.5999999046` (exact `-3.5999999531`), so the stored cross
  rounds to `0.0` and the point is accepted.
- The old float model accepts the point, so the test fails on that model.

Status: the arithmetic follows the pinned x86 (static); no runtime capture compared the car path
after the change (**untested** for car runs at such points). `ctest --preset dev` (127/127) and
`ctest --preset core` (120/120) pass.

## 3. Layer census and reachability

Layer-1 faces by course resource (course dump, read-only DAT):

| Set | Resources | Layer-1 faces |
| --- | --- | --- |
| Liga A-G (menu course resources 0-34, per [MCR-07-TRACK-INVENTORY.md](MCR-07-TRACK-INVENTORY.md)) | 3, 4, 7, 10, 12, 14, 16, 17, 20, 21, 22, 23, 24, 25, 26, 28, 31, 33, 34 | yes |
| Fun track list (stages 0-10 map to resources 41-51, [FRONTEND-LOCAL-PLAYERS.md](FRONTEND-LOCAL-PLAYERS.md)) | 41-51 | none |
| Resources not on an identified menu list | 35, 37, 40 | yes (40 is world 40) |

Liga I/J and the Fun-Strecken mapping beyond the stage list are unresolved (MCR-07 open items), so
reachability is stated only for these lists. The Fun selector cannot select resource 40 (see section 4).

Course 10 geometry (course dump, `analysis/evidence/MCR-10-COURSE-CONTACT.md`, round trip):
- layer-1 deck faces 8 and 9 at Z 0.5, x in `[-0.289, 3.311]`, y in `[1.2549, 2.2549]`; boundary
  edges face 8 edge 0 (north, y 2.2549) and face 9 edge 2 (south, y 1.2549);
- layer-0 road faces 6 and 7 at Z 0 (x 1.011 and 2.011, y `-0.045..3.555`), which pass under the deck;
- layer-0 continuation at Z 0.5 to the west (faces 2, 3, x in `[-4.79, -1.19]`) and east (faces 10, 11);
- layer-1 patches at Z 1.0 (faces 4, 5 and 12, 13) do not connect to the south-east ramp (faces
  22/23, 66/67, 86/87 are layer 0); no ramp-top layer transition is covered.

World 40 (blocked, see section 6): layer-1 faces 4 and 5 (x `-8.228..-4.628`, y `-10.462..-11.462`,
Z 0) and 42 and 43 (x `0.772..4.372`, same y), with boundary edges on the north and south walls. Their
heights tie with the layer-0 ground at Z 0.

## 4. QA-only course selection (no media change)

The Fun menu selects a track from resources 41-51 (`route_clicks`, world 41-51). The loader is called
at three sites (`0x4220d6`, `0x4223ba`, `0x422b43`, each calling `FUN_0041DD00`). The QA shim
(`analysis/qa_harness/shim/dinput_qa_shim.c`) hooks those call sites and, when `FUN_COURSE_RESOURCE=N`
is set, writes `N` into the course-ID word of the coordinator before the call (log line
`INFO FUN_COURSE_RESOURCE loader call: previous=41 set=N`). The hook is installed only when the
variable is set. The DAT and the executable are not modified; the override changes only the resource
the original loads in memory. The runner's `--course-resource` option and the manifest fields are
described in [QA-HARNESS.md](../../docs/QA-HARNESS.md#layered-course-override-course-10-pilots-mcr-13-2026-12-11).

Observed: the loader accepts 10 (three runs) and 40 (one run; section 6).

## 5. Course-10 runs (observed, prepared)

All three runs are prepared-pose runs (`FUN_PREPARE_POSE_TICK` 499, fire tick 500, end tick 700,
`FUN_PROJ_STATE_TRACE` 700), loaded as resource 10 through stage 41. Each was re-compared on
2026-12-11 with the native replay rebuilt against the current library (containment change included);
the numbers below are the re-compared values, and they equal the values from before the change.

| Run | Weapon | Pose (x, y, z, yaw urad, fx, fy, micro-units) | Live rows (compared) | Max abs diff (x / y / z / speed) | Layer and reflection events (original = native) |
| --- | --- | --- | --- | --- | --- |
| `mcr13-c10-quantum-deck-a` | 7 Quantumtorpedo | 500000, 1750000, 500000, 0, 1000000, 0 | 504-700 (197, immunity 197 exact) | 5.0e-9 / 0.0 / 4.6e-10 / 4.9e-9 | Layer 1 to 0 at tick 607. No direction sign change 504-700: the layer-1 shot was not reflected by the layer-0 road walls it passed under (inferred from the layer byte and the absence of a sign change; faces not identified by ID). |
| `mcr13-c10-plasma-deckwall-b` | 2 Plasma | 1000000, 1450000, 500000, 1570796, 0, 1000000 | 504-541 (38, immunity 38 exact) | 4.9e-9 / 5.0e-9 / 4.6e-10 / 0.0 | Reflects off the north deck wall (tick 523). Removed at 541; the compare's expiry field is empty, so the removing routine is not recorded. |
| `mcr13-c10-plasma-deckwall-c` | 2 Plasma | 1000000, 1450000, 500000, 1900000, -323290, 946300 | 504-700 (197, immunity 197 exact) | 4.9e-9 / 4.9e-9 / 4.6e-10 / 0.0 | Layer-1 deck walls reflect at ticks 524, 551, 578 and 605. Layer 1 to 0 at 607 (x about -0.289, y about 1.39). Layer-0 walls reflect at 632, 659 and 686, at x about -0.59 to -1.25 after the switch (faces not identified by ID). |

Layer column check (native layer per tick against the original's `+0x323`, one-off script):
0 mismatches in `quantum-deck-a` (197 rows), `plasma-deckwall-b` (38 rows) and `plasma-deckwall-c` (197 rows).
The native layer transition is at tick 607 in `quantum-deck-a` and `plasma-deckwall-c`, matching the original.

Interpretation (observed where stated):
- The layer gate is exercised: the layer-1 Plasma reflects off the deck walls (layer-1 faces) and the
  layer switch is matched; the Quantumtorpedo does not reflect under the layer-0 roads.
- The height gate is open for the deck walls, because the stored ground is 0.5 and slot Z is 0.54
  (0.04 is below 0.05). Those reflections are therefore height-gate-open reflections, not the
  closed-gate branch.
- The closed-gate branch of D1 is observed only at trajectory level (round 52, tick 526, z 0.554 over
  ground 0, shot live, direction unchanged; [MCR-13-TERRAIN-COVERAGE.md](MCR-13-TERRAIN-COVERAGE.md)).

The asset-gated test `tests/fun/fun_layered_terrain_asset_test.cpp` (ctest `fun-layered-terrain-local-asset`)
pins the course-10 census, the ground layer at the deck and the road, the layer switch point, and the
edge gate at the deck wall. It passes with the DAT and exits 77 without it.

## 6. World 40 overpass attempt (blocked; crash diagnosed 2026-12-11)

Run `mcr13-c40-plasma-overpass-a`: `FUN_COURSE_RESOURCE=40` was accepted (`previous=41 set=40`), and
the pose `-6430000, -10960000, 0, 1900000, -323290, 946300` (inside the layer-1 footprint at Z 0)
was prepared, but **the pose was not applied**: no state trace, no compare output, and the shim log
has no `FUN_PREPARE` line (`pose_applied` false).

Diagnosis (observed, evidence directory
`analysis/raw/runtime-traces/mcr03/followup/20261211T044609Z-1804355`, ignored):

- The Original crashed; it did not stall. `wine.log` records "Unhandled page fault on read access to
  033FD80C at address 0044C75E (thread 00f0), starting debugger". `screen.png` shows the Original's
  "Program Error" dialog with the Wine debugger attached.
- The faulting instruction is inside `FUN_0044c6f0` (inventory body `0x44c6f0`-`0x44cc49`, 0x6E bytes
  in). It runs after the loader call and after a menu blit sequence, so the crash is in the UI path, not
  in the race.
- The runner's "exit status 124" is the bounded timeout that ended the run with the crash dialog open.
  The manifest's `runner_exit` 0 is the wrapper's status, not the Wine status; the wrapper does not
  report a timeout as nonzero (a harness limitation, not changed here).

Cause (inferred, not verified): resource 40 is not on any identified menu list and has no race
metadata the menu expects, so the Original faults on it. The cause was not traced beyond the faulting
routine. The run was not retried; a different entry path would be needed, and none is in the route set.
World-40 layer-1 contact and the overpass rows of the matrix are therefore **untested**.

## 7. Limits

- No layer-1 ramp-top transition has been found on course 10 (section 3).
- World-40 overpass contact is untested (blocked, section 6).
- Plasma slope-wall collision is still open ([MCR-13-TERRAIN-SLOPE-MATRIX.md](MCR-13-TERRAIN-SLOPE-MATRIX.md) section 7).
- The D1 gate value is static; only the closed-gate trajectory is observed (round 52).
- The car containment change is not compared against a car runtime capture.
- The firing and launch cases (downward or upward from a slope, near a corner or triangle vertex) were not
  captured in this pass; their cells in the weapon-by-terrain matrix are marked untested
  ([MCR-13-TERRAIN-SLOPE-MATRIX.md](MCR-13-TERRAIN-SLOPE-MATRIX.md) section 8).

## 8. Order of the faces at a crossing

Census of all original course resources 0-51 (2027-01-01, native query over the read-only DAT, static):

- `FUN_00412190` keeps the first containing face and replaces it for each later one below the shot
  (`0x412264..0x41229b`). With two roads below a shot, the last face in the list wins, not the highest.
- On all 22 original courses where two roads lie above each other, the faces of the upper road come last.
  So the rule finds the bridge everywhere on the originals. The asset test checks this.
- Track Studio, the course tool of this port, orders faces by road and distance. On 4 of its 5 circuits with
  bridges the lower road came last at some crossings, and shots fell through the bridge. On courses of this tool
  the native query takes the highest road below the shot, and a shot starts on the layer of its car instead of
  layer 0 (`0x4116b4`). Such a course is known by its empty CPU link block. Original courses keep both original
  rules. This is an addition of the port, not a finding about the original.

## 9. Reproduction

```bash
# Native replay, rebuilt after any library change
c++ -std=c++20 -O1 -Iinclude -o <BIN> analysis/qa_harness/fun_proj_native_replay.cpp \
    build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
# Compare a run (writes compare_summary.json and native_replay.csv into the run directory)
python3 -I analysis/qa_harness/fun_proj_compare.py analysis/raw/qa-harness/mcr13-c10-quantum-deck-a \
    --native-bin <BIN> --tolerance 2e-5
# Asset-gated and asset-free tests
ctest --preset dev -R 'layered-terrain|original-point-containment' --output-on-failure
```
