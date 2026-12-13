---
title: "MCR-13 slope firing: prepared Original runs on course 43 (down, up, airborne, corner, Plasma slope-wall)"
summary: "48 prepared-pose Original runs on course 43 (world 43) for the untested cells of the weapon-by-terrain matrix: level and pitched firing over a descending slope, pitched firing up a ramp, airborne firing on the ramp, a flat-car shot at the wall-end vertex, and Plasma and Quantumtorpedo at a slope wall under open and closed height gates. Every run matches the native replay (402 ticks each, worst max abs diff 9.6e-7). No native change was needed. One asset-gated regression test pins the wall, corner and height-gate events."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - projectiles
  - terrain
  - slopes
  - mcr-13
---

# MCR-13: slope firing on course 43

- Investigation date: 2026-12-11.
- Canonical executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
  Canonical `datfile.dat` SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
  (both re-hashed on the read-only mount `/mnt/asphalt` at the runner smoke test).
- QA shim SHA-256 (`analysis/raw/qa-harness/bin/dinput.dll`): `cae272d9246dd63e865351bc9b12f15ef8905525fa8a160c22a2ec952725670b`.
- Headless isolation smoke test passed before the first run
  (`analysis/raw/runtime-traces/mcr03/followup/20261211T052223Z-1824507`, `run-mcr03-wine.sh --display-mode headless --smoke-only`).
- Labels: **observed** (prepared Original run, compared with the native replay), **inferred** (a reading no run checked),
  **untested** (no evidence). Every run is a prepared run (the shim writes the car pose and the loadout), not natural driving.

## 1. Method

Each run uses `analysis/qa_harness/fun_prepared_pose_run.py --world 43 --weapon ID --name NAME --pose-um POSE --end-tick 900`
(pose tick 499, fire key at 500 that acts at the 6-tick input poll, tick 504; hold to 620; `FUN_TRACE=1`).
Each is compared with `python3 -I analysis/qa_harness/fun_proj_compare.py RUN --native-bin FUN_PROJ_NATIVE_REPLAY --dat /mnt/asphalt/datfile.dat`.
The native binary is built from `analysis/qa_harness/fun_proj_native_replay.cpp` (`c++ -std=c++20 -O1 -Iinclude`, linked with
`build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a`). The compare replays the car's per-tick state from the run's
`telemetry.bin` (position, planar velocity, forward vector including z, pitch, roll, ground z), so a pitched or airborne car is
replayed as the Original had it. Compared: 402 ticks from the first live tick (504), fields x, y, z, dx, dy, dz, speed, ground,
lifetime and owner immunity; tolerance 2e-5. Each run takes about 2.2 minutes of wall time on the isolated runner, one at a time.

## 2. Poses

Pose words are micro-units `x,y,z,yaw(urad),fx,fy`. All are on course 43 (`datfile` resource 43), whose ramp is the strip between the
walls x = -2.871 and x = -3.871 (SLOPE-MATRIX section 3.2). Ramp ground: `z = 0.1013 + (y - 4.6745) * 0.3338` for `4.6745 <= y <= 6.6179`,
zero for `y <= 4.0676`, 0.75 on the plateau from y 6.6179.

| Setup | Pose (micro-units) | Car state seen by the shot | Shot vertical direction (observed) |
| --- | --- | --- | --- |
| `down` (level, over a falling slope) | `-3370000,7000000,750000,4712389,0,-1000000` (plateau, z 0.75, facing -y) | flat, at rest | dz 0 |
| `pitched-down` (`wallclosed` name) | `-3370000,5200000,276700,5607200,780090,-625667` (ramp, facing down the slope toward the wall) | pitched down | dz about -0.20 |
| `up` | `-3370000,5200000,276700,1570796,0,1000000` (ramp, facing uphill) | pitched up | dz +0.3031 (Plasma) |
| `air` | `-3370000,5200000,676700,1570796,0,1000000` (ramp car set 0.40 above the ground) | airborne, pitched up | car z 0.71 at tick 504, ground 0.32; Plasma dz +0.0196 |
| `corner` | `-3100000,2900000,0,1377354,192238,981348` (flat, aimed at the wall-end vertex (-2.8713, 4.0676)) | flat, at rest | dz 0 |
| `open-gate` | `-3100000,3600000,0,1254981,310592,950543` (flat, aimed at the wall at y 4.3) | flat, at rest | dz 0 |
| `plateau-wall` | `-3370000,7000000,750000,4858034,145131,-989412` (plateau, aimed down the ramp at the flat wall) | flat, at rest | dz 0 |

The `up` and `air` cars are pitched by the slope; the shot direction takes that pitch, so the Plasma climbs (dz +0.3031 at
every live tick). The `pitched-down` car gives dz about -0.20. Nothing in the prepared pose sets the vertical direction; it is the car's
pitch, as replayed from telemetry.

## 3. Results

All 48 runs compare 402 ticks (504 to 900) with **no first field mismatch and no count mismatch**. The worst max absolute
difference is 9.6e-7 (Quantumtorpedo, `pitched-down`, y). Tolerance 2e-5. Events are read from the native CSV, which equals the Original
by the comparison; "reflect" means the direction changes sign in x or y (contact with a boundary edge), "expiry" is the routine that
set lifetime -1 (`ground` = `FUN_00412190`, `edge` = `FUN_00412ad0`, from the comparison's expiry attribution).

Key observations (observed, matched):

- **Wall-end vertex (`corner`).** Plasma reflects at tick 533 at (-2.881, 4.092), 0.024 beyond the vertex, then expires by ground at 543.
  Quantumtorpedo reflects at tick 562 at (-2.881, 4.073), 0.005 beyond the vertex. The reflected direction is the x-reflected
  direction (-0.192, 0.981). The Original does not log the edge identity, so the edge is inferred from the wall x = -2.871.
  The shot does not touch the vertex exactly.
- **Open height gate on a slope (`open-gate`).** Plasma (Z 0.040) reaches the wall at (-2.886, 4.326) over ground 0.0197
  (difference 0.020, below the 0.05 gate). It reflects at tick 521 and expires by ground at 525.
- **Closed height gate on a slope (`plateau-wall`).** Plasma fired from the level plateau (Z 0.790) crosses the flat wall at about
  y 3.6, where the ground is 0 (difference 0.79, above the gate). It does **not** reflect, keeps Z 0.790 and stays alive to tick 900
  (end at (-1.197, -7.818)). Quantumtorpedo reflects at the same wall at tick 620 at (-2.882, 3.576) (it follows the ground, Z 0.03
  over ground 0, gate open) and again at tick 751.
- **Slope then wall with a descending car (`pitched-down`).** Plasma descends with dz -0.20. It reflects at tick 519 at
  (-2.900, 4.765), Z 0.176 over ground 0.131 (difference 0.045, open), and expires by ground at 541. Quantumtorpedo reflects at
  tick 541 at (-2.891, 4.777) and stays alive to 900.
- **Plasma holds its height over a falling slope (`down`).** Z stays 0.790 for every live tick while the ground falls from 0.75 to
  -0.25 beneath it (max z span below 1e-6). Plasma is not removed by the ground.
- **Upward from a slope (`up`).** Plasma climbs with dz +0.3031 from the ramp, passes the plateau edge and is alive to tick 775
  (z 3.43 at y 15.0). Quantumtorpedo reflects at tick 637 on the far wall at (-3.320, 9.296).
- **Airborne on a slope (`air`).** The car is 0.40 above the ramp at fire time (z 0.71, ground 0.32). Plasma keeps dz +0.0196 (smaller
  than the `up` run's +0.3031; the airborne car's pitch differs) and reaches the plateau edge at y 6.56, where the ground (0.732) reaches
  its Z (0.739); ground expiry at tick 538. Quantumtorpedo stays alive to 900.

Per-run table (48 runs; generated from each run's `compare_summary.json` and `native_replay.csv`):

| Run | Setup | ID | Weapon | Compared | First mismatch | Max abs diff | Events (native = Original) |
|---|---|---:|---|---:|---|---:|---|
| mcr13-t43-down-w0-a | down | 0 | MG | 402 | none | 5.96e-08 | alive to 795 |
| mcr13-t43-down-w1-a | down | 1 | Homing | 402 | none | 6.00e-08 | alive to 900 |
| mcr13-t43-down-w2-a | down | 2 | Plasma | 402 | none | 5.97e-08 | alive to 900 |
| mcr13-t43-down-w3-a | down | 3 | Missile | 402 | none | 6.01e-08 | expiry edge 800 |
| mcr13-t43-down-w4-a | down | 4 | Laser | 402 | none | 1.19e-07 | alive to 900 |
| mcr13-t43-down-w5-a | down | 5 | Swarmer | 402 | none | 4.82e-07 | expiry edge 703 |
| mcr13-t43-down-w6-a | down | 6 | EMP-Missile | 402 | none | 6.01e-08 | expiry edge 815 |
| mcr13-t43-down-w7-a | down | 7 | Quantumtorpedo | 402 | none | 6.01e-08 | alive to 900 |
| mcr13-t43-down-w8-a | down | 8 | Disruptor | 402 | none | 1.19e-07 | alive to 886 |
| mcr13-t43-up-w0-a | up | 0 | MG | 402 | none | 4.77e-07 | alive to 639 |
| mcr13-t43-up-w1-a | up | 1 | Homing | 402 | none | 4.82e-07 | expiry edge 653 |
| mcr13-t43-up-w2-a | up | 2 | Plasma | 402 | none | 4.77e-07 | alive to 775 |
| mcr13-t43-up-w3-a | up | 3 | Missile | 402 | none | 6.01e-08 | expiry edge 605 |
| mcr13-t43-up-w4-a | up | 4 | Laser | 402 | none | 5.98e-07 | alive to 707 |
| mcr13-t43-up-w5-a | up | 5 | Swarmer | 402 | none | 7.20e-07 | expiry edge 646 |
| mcr13-t43-up-w6-a | up | 6 | EMP-Missile | 402 | none | 6.01e-08 | expiry edge 607 |
| mcr13-t43-up-w7-a | up | 7 | Quantumtorpedo | 402 | none | 1.24e-07 | reflect 637 at (-3.320, 9.296, z 0.780); alive to 900 |
| mcr13-t43-up-w8-a | up | 8 | Disruptor | 402 | none | 4.80e-07 | alive to 699 |
| mcr13-t43-air-w0-a | air | 0 | MG | 402 | none | 6.01e-08 | expiry ground 521 |
| mcr13-t43-air-w1-a | air | 1 | Homing | 402 | none | 6.01e-08 | expiry edge 647 |
| mcr13-t43-air-w2-a | air | 2 | Plasma | 402 | none | 6.01e-08 | expiry ground 538 |
| mcr13-t43-air-w3-a | air | 3 | Missile | 402 | none | 6.01e-08 | expiry edge 602 |
| mcr13-t43-air-w4-a | air | 4 | Laser | 402 | none | 6.00e-08 | expiry ground 529 |
| mcr13-t43-air-w5-a | air | 5 | Swarmer | 402 | none | 4.82e-07 | expiry edge 641 |
| mcr13-t43-air-w6-a | air | 6 | EMP-Missile | 402 | none | 6.01e-08 | expiry edge 603 |
| mcr13-t43-air-w7-a | air | 7 | Quantumtorpedo | 402 | none | 1.19e-07 | reflect 634 at (-3.319, 9.310, z 0.780); alive to 900 |
| mcr13-t43-air-w8-a | air | 8 | Disruptor | 402 | none | 6.01e-08 | expiry ground 553 |
| mcr13-t43-corner-w0-a | corner | 0 | MG | 402 | none | 4.96e-09 | expiry edge 518 |
| mcr13-t43-corner-w1-a | corner | 1 | Homing | 402 | none | 4.97e-09 | expiry edge 565 |
| mcr13-t43-corner-w2-a | corner | 2 | Plasma | 402 | none | 4.97e-09 | reflect 533 at (-2.881, 4.092, z 0.040); expiry ground 543 |
| mcr13-t43-corner-w3-a | corner | 3 | Missile | 402 | none | 4.98e-09 | expiry edge 549 |
| mcr13-t43-corner-w4-a | corner | 4 | Laser | 402 | none | 4.94e-09 | expiry edge 522 |
| mcr13-t43-corner-w5-a | corner | 5 | Swarmer | 402 | none | 2.43e-07 | expiry edge 548 |
| mcr13-t43-corner-w6-a | corner | 6 | EMP-Missile | 402 | none | 4.98e-09 | expiry edge 549 |
| mcr13-t43-corner-w7-a | corner | 7 | Quantumtorpedo | 402 | none | 1.19e-07 | reflect 562 at (-2.881, 4.073, z 0.030); alive to 900 |
| mcr13-t43-corner-w8-a | corner | 8 | Disruptor | 402 | none | 4.96e-09 | expiry edge 545 |
| mcr13-t43-wallclosed-w0-a | pitched-down | 0 | MG | 402 | none | 5.97e-08 | expiry edge 511 |
| mcr13-t43-wallclosed-w1-a | pitched-down | 1 | Homing | 402 | none | 5.97e-08 | expiry edge 542 |
| mcr13-t43-wallclosed-w2-a | pitched-down | 2 | Plasma | 402 | none | 5.97e-08 | reflect 519 at (-2.900, 4.765, z 0.176); expiry ground 541 |
| mcr13-t43-wallclosed-w3-a | pitched-down | 3 | Missile | 402 | none | 5.97e-08 | expiry edge 533 |
| mcr13-t43-wallclosed-w4-a | pitched-down | 4 | Laser | 402 | none | 5.97e-08 | expiry edge 514 |
| mcr13-t43-wallclosed-w5-a | pitched-down | 5 | Swarmer | 402 | none | 2.43e-07 | expiry edge 539 |
| mcr13-t43-wallclosed-w6-a | pitched-down | 6 | EMP-Missile | 402 | none | 5.97e-08 | expiry edge 533 |
| mcr13-t43-wallclosed-w7-a | pitched-down | 7 | Quantumtorpedo | 402 | none | 9.59e-07 | reflect 541 at (-2.891, 4.777, z 0.165); alive to 900 |
| mcr13-t43-wallclosed-w8-a | pitched-down | 8 | Disruptor | 402 | none | 5.97e-08 | expiry edge 532 |
| mcr13-t43-wallopen-w2-a | open-gate | 2 | Plasma | 402 | none | 4.77e-09 | reflect 521 at (-2.886, 4.326, z 0.040); expiry ground 525 |
| mcr13-t43-platewall-w2-a | plateau-wall | 2 | Plasma | 402 | none | 5.98e-08 | alive to 900 |
| mcr13-t43-platewall-w7-a | plateau-wall | 7 | Quantumtorpedo | 402 | none | 6.01e-08 | reflect 620 at (-2.882, 3.576, z 0.030); alive to 900 |

## 4. Discrepancies and process notes

- No native change was needed: 48 of 48 runs match, and no run showed a first field or count mismatch.
- A static preview (native replay without telemetry, car pitch zero) predicted that the `pitched-down` Plasma would pass the wall with
  the gate closed. The Original reflects it at tick 519, because the real car is pitched (dz -0.20). The telemetry-driven compare is the
  reference; the static preview is unreliable on ramp poses.
- Two `open-gate` attempts failed the pose check (a yaw written as 1255100 instead of 1254981, and a forward component
  rounded outside 2e-6). The runner was not started for them (`pose_check` rejects the pose before any Wine session); the corrected
  pose was run once.

## 5. Matrix effect

[MCR-13-TERRAIN-SLOPE-MATRIX.md](MCR-13-TERRAIN-SLOPE-MATRIX.md) section 8 is updated. 34 cells change from untested to observed:
Down into slope (IDs 0-8), Up from slope (IDs 0-8), Corner or vertex (IDs 0-8), and Airborne (IDs 1, 3-8). Airborne cells for IDs 0 and 2 were
already observed and are not counted. Observed cells: 28 to 62 of 120.

## 6. Regression test

`tests/fun/fun_slope_firing_asset_test.cpp` (CMake target `mcr_fun_slope_firing_asset_tests`, ctest `fun-slope-firing-local-asset`) uses the
canonical DAT, exits 77 when it is absent, and replays the static flat-car poses above through `FunFrontProjectileWorld` with vehicle
model 0. It pins the Original tick and position values: corner Plasma at 533 (y 4.0916) and Quantumtorpedo at 562 (y 4.0732),
open-gate Plasma at 521 (y 4.3264), closed-gate Plasma with no reflection and alive for 397 ticks, plateau Quantumtorpedo at 620,
and the Plasma height hold over the slope. The pitched poses (`up`, `air`, `pitched-down`) are not in the test, because the static car
has no per-tick pitch; they are covered by the compare only.

## 7. Limits

- Prepared poses: the car is written by the shim and held at rest on flat poses. Natural driving onto these slopes is not tested.
- One pose per setup and one approach direction, on course 43 only. Moving targets and multi-car hits are not in these runs.
- The corner shots reflect 0.005 and 0.024 beyond the vertex. A shot that passes exactly through the vertex is not tested.
- The Original does not log the contact face or edge; contact edges are inferred from the wall positions.
- The closed height-gate branch (D1) is observed on the flat plateau shot only. The open branch is observed at margins 0.020 and 0.045.
- The `up` and `air` vertical directions come from the car's pitch as replayed from telemetry. The pitch-to-direction mapping is observed for
  these poses only; the tilted-car `up` vector (FUN_0040c850) remains unverified.
- Cluster fragments (ID 9) were not run in these setups.

## 8. Reproduction

```sh
S=/tmp/claude-1000/s/231559727554/scratchpad   # any scratch directory
c++ -std=c++20 -O1 -Iinclude -o $S/fun_proj_native_replay analysis/qa_harness/fun_proj_native_replay.cpp \
  build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
python3 analysis/qa_harness/fun_prepared_pose_run.py --world 43 --weapon 2 --name mcr13-t43-up-w2-a \
  --pose-um -3370000,5200000,276700,1570796,0,1000000 --end-tick 900
python3 -I analysis/qa_harness/fun_proj_compare.py analysis/raw/qa-harness/mcr13-t43-up-w2-a \
  --native-bin $S/fun_proj_native_replay --dat /mnt/asphalt/datfile.dat
```

Runs are in the ignored `analysis/raw/qa-harness/mcr13-t43-*` directories. The batch wrapper used for the 48 runs is a scratch script (not
committed); its per-run lines are reproduced by the table above.
