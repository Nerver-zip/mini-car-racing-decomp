---
title: "MCR-10 Course Contact and Collision Evidence"
summary: "Static x86 inventory of course contact queries, four transformed vehicle anchors, their XY bounds use, and the native grounding boundary."
category: evidence
status: current
tags:
  - mcr-10
  - course
  - collision
  - terrain
---

# MCR-10 course contact and collision evidence

## Scope and reference identity

- `AsphaltDuell.exe` SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

## Observed collision and ground-query call flow

**Observed in `FUN_004117c0` (RVA `0x117c0`):**
Called per tick from `FUN_004201b0` (`0x4204d4`–`0x4204e1`):
1. Iterates `ebx = 0 .. [esi+0x60b8] - 1` (contact/vehicle entries, stride `0x30`, base `esi+0x2f8` / `edi = esi+0x322`).
2. Calls `FUN_00411b40(ebx)`.
3. When `WORD PTR [edi+0x4] >= 0`:
   - Computes 2D AABB `[esp+0x44..0x50]` spanning previous `(x, y)` and proposed `(x', y')`.
   - Calls `FUN_0044c4c0(&aabb)` on course object `[esi+0x60d4]` to collect deduplicated face pointers.
   - Calls `FUN_00412ad0(candidates, count, vertices, ebx)` for edge-motion clipping.
   - If `WORD PTR [edi+0x4] >= 0`, calls `FUN_00412190(candidates, count, vertices, ebx)` for ground-triangle height.
4. Loops `ebp = 0 .. [esi+0x60c8] - 1` calling `FUN_0040a680` / `FUN_0040ef00` / `FUN_0040c840` / `FUN_00412650` for scene object/barrier collisions.

## Vehicle anchors and ground-sampling boundary

The following static instructions come from the same pinned executable SHA-256
listed above. The procedure addresses are RVAs; instruction locations are VAs.

- In the per-update active-driver loop, `FUN_004201b0` calls
  `FUN_00408470` at VA `0x42027d`. `FUN_00408470` calls `FUN_00408590` at
  `0x40852d`, then calls `FUN_00408230` at `0x408534` when the driver's
  update flag at `+0x795` is set. Evidence: `ev_0c548ccd2b3502d12c08ee4de2803c6a9231444f8961c46616afb9e003014593`
  and `ev_f0b5b57eb2efe7bdb5a61b7b64cb292bb8ac25eaf47c62658eb2283271e522c1`.
- `FUN_00417830` scans model vertices and stores the first-coordinate extrema
  at model `+0x5c/+0x94` and second-coordinate extrema at `+0x60/+0x7c`.
  `FUN_004176d0` recenters vertex coordinates and two header values;
  `FUN_00417ae0` copies payload header words 2 and 3 to model `+0x2b4/+0x2b8`.
  `FUN_00417950` exports the extrema using `0.000390625` and those header
  values using `0.1`. Evidence:
  `ev_f9d0913b7149706612eff178e11183e4767b62bfff1ea9bc146f152af017aea5`,
  `ev_8aee08cfd6ceb8f851f8c5afe2d9d5e24179993b2a26f4995670681346dcd2f9`,
  `ev_6a08fff0e540600a31a81f68cbe98b79de6c82aa9f86abf2b79bafae8583d345`,
  and `ev_414a5163c21a9c9e0c0cd67c4b4ee4eb2e6ca5dec7d33584511a6cffba8039aa`.
- `FUN_00408110` maps the scaled model bounds and header-derived values to
  driver fields `+0x7cc..+0x7dc`, including the `0.605` update scale.
  `FUN_00408230` (RVA `0x8230`, body `0x408230–0x4083ed`) builds these four
  local points:
  `(+0x7d0 - +0x7dc, -+0x7d4, 0)`, `(+0x7d0 - +0x7dc, -+0x7d8, 0)`,
  `(+0x7cc - +0x7dc, -+0x7d8, 0)`, and `(+0x7cc - +0x7dc, -+0x7d4, 0)`. It
  applies X(roll=`+0x788`), Y(-pitch=`-+0x780`), then Z(yaw=`+0x770`),
  applies uniform `0.7` scaling, adds driver origin `+0x6f8/+0x700/+0x708`,
  and stores transformed XYZ points at `+0x8c4..+0x8f0` with 12-byte spacing.
  Evidence: `ev_8263770255f6e07b2016c0f3d819a6c885a584ce849c7227da74e177e5595823`,
  `ev_76d6ae573033010d81439a955988991978e5b64035c79555e877252fbf6e7cae`,
  `ev_381a6b0d3902ea98c2efb943c61ab1991250f51591dc80d0f385504446024d`,
  `ev_fce2f750e89c634b553b83c7693ead6a58ccde06599392ec1d1054a1a2648a0c`,
  `ev_77eb80ec262e353f5a8a298dd1754dc40294aba2b7a1ebf91be3dcd4ad4e8de6`,
  and earlier transform evidence `ev_72000992d52099ba1cf589eae4e7386b0ececda6cbe66ad5e6e0fab3bf01fb55`,
  `ev_1a77e649ce9ad96ee3ca8db1d322074abac43e167cb84ed510d409fc2b6a84f9`,
  and `ev_088c7ff1ed65d8db030d612010dfe19e5b7e68493c177866e3fa2773a889ce84`.
- `FUN_004083f0` (RVA `0x83f0`) reads those anchors at VA `0x4083f4` and
  reduces their first two coordinates to an XY AABB. Its loop advances by
  `0x0c` and compares X/Y values; it does not read the four Z fields. That AABB
  is passed to `FUN_0044c4c0` for candidate-face collection before
  `FUN_0040a0a0` performs the driver's terrain/contact update. Evidence:
  `ev_21691247e3ecc014c8197d2e93664cb626b45bec516b2797c057c98b7f42c33e` and
  `ev_6c9244496f5c5a456f8141b3cf369ad41078dae4eb58df847f2f03ddf7a79128`.
- `FUN_0040b460` reads the four anchor records beginning at driver `+0x8c4`
  and passes their positions to `FUN_00424f80` / `FUN_00425010` for skid-mark
  endpoint updates. Evidence:
  `ev_b0369e16e1c36e74240d14506d6f44cd66446d23da9c1a37762b57ad277f8237`.
- `FUN_0040a0a0` reads the driver's center coordinates `+0x700` and `+0x6f8`
  at VAs `0x40a0e6` and `0x40a0f4` while testing candidate triangles. The
  observed call path therefore uses a four-anchor XY bounds query and a
  center-point height/contact query. It does not establish four independent
  wheel-to-ground height samples.

The active native `--drive` path derives four local points from the selected
DAT model with `original_model_contact_anchors`, then applies the recovered
transform in `transform_original_vehicle_contact_anchors`
([original_physics.cpp](../../src/simulation/original_physics.cpp)). The
transformed points provide the ground-query candidate XY AABB and native skid
endpoints; the separate barrier broadphase still uses a center-radius bound.
Callers without model geometry retain the older synthetic axle/track fallback
for isolated tests. The native contact update still samples terrain at the
chassis center; it does not solve four independent wheel heights. The
transformation of supplied yaw/pitch/roll values is statically recovered, but
the mapping from native `state.pitch` / `state.roll` evolution to original
driver fields `+0x780` / `+0x788` remains unverified because the course
slope-azimuth mapping is unresolved. The asset test checks finite anchors for
all 104 model resources, and `original-physics` checks a synthetic model's
local points, yaw/pitch/roll transforms, and active fixed-step use.
The C2 native asset test also checks
airborne flags, triangle-contact ticks, and `pos_z == ground_z` for grounded
ticks. On the current local DAT it reports `grounded_ticks=600`,
`triangle_contact_ticks=600`, and `max_ground_snap_error=0.0000`. Reproduce
with `build/dev/mcr_original_differential_tests
extracted/asphalt-duell/datfile.dat`. These checks do not compare transformed
points with original runtime `+0x8c4` values or establish per-anchor ground
heights, visible wheel attachment, or original parity.

## Observed spatial query (`FUN_0044c4c0`, RVA `0x4c4c0`)

- Maps `[x0, y0, x1, y1]` to grid indices via `ftol((coord + [course+0x3f4c]) / [course+0x3f48])` (`0x451f30`), clamped to `[0, [course+0x3f40] - 1]`.
- Reads per-cell count from `int16_t* [course+0x3f38]` and index list from `uint16_t** [course+0x3f34]`.
- Indexes 28-byte face records at `[course+0x3854]`, deduplicates via `BYTE PTR [face+0x10]` (capped at `0x190` = 400 candidates), stores pointers at `[course+0x3858]`, and clears `[face+0x10] = 0` before returning the count.

## Observed edge clipping (`FUN_00412ad0`, RVA `0x12ad0`) and ground contact (`FUN_00412190`, RVA `0x12190`)

- **`FUN_00412ad0`:**
  - Computes per-substep displacement `-(vx, vy) * ([entry+0x310] / [this+0x60bc])`.
  - Filters candidate faces by layer byte `BYTE PTR [entry+0x323] == BYTE PTR [face+0xc]` and `WORD PTR [face+0x6] < 0` (signed 16-bit word at `+0x6` enables 3-edge ray-segment intersection).
- **`FUN_00412190`:**
  - Tests 3 triangle edges against `([entry+0x2f8], [entry+0x2fc])`; if all 3 edge-side tests pass (`eax == 3`), evaluates triangle height via `FUN_00412430` and updates `[entry+0x314]` when higher.
  - When no candidate face contains the point (`0x4123f1`), falls back to `FUN_0044cf80` (bilinear heightfield query on `[course+0x384c]` of dimension `[course+0x3848]`).

## Observed course surface-parameter table (`0x44d070`) and 28-byte face layout

- `FUN_0044c6f0` calls `0x44d070` at VA `0x44cc39`, copying 6 `float` values into `[course+0x3830..+0x3844]` (for example `0.8f`, `0.5f`, `2.0f`, `0.2f`, `0.1f`, `0.7f` in the inspected branch).
- In `AsphaltDuellCourseFace` (28-byte stride), bytes `+0x06..+0x0b` hold 3 signed `int16_t` neighbor indices (`< 0` marks a barrier edge), `+0x0c` is `layer`, `+0x0d` is `flags`, and `+0x0e` is `face_id`. On-disk `slope_azimuth`/`slope_magnitude` (`+0x14`/`+0x18`) are zeroed in `datfile.dat`; `CourseCollisionWorld::from_course_payload` computes them from `(v1 - v0) x (v2 - v0)` when `slope_magnitude == 0`.
- `FUN_0040a0a0` computes the downhill slope velocity term as `-(cos(slope_azimuth) * vel_x + sin(slope_azimuth) * vel_y) * slope_magnitude`.
- Course `0` (`A1`) is planar (`Z = 0`), while Course `11` (`C2`) has elevated ramp faces up to `Z = 2.50`.
- **Implemented:** `AsphaltDuellCourseDecodedFace` / `decoded_face` in `include/mcr/formats/asphalt_duell_course.hpp` and `CourseCollisionWorld` in `include/mcr/simulation/original_physics.hpp` / `src/simulation/original_physics.cpp`.

## Observed barrier collision response (`FUN_00409650`, RVA `0x9650`)

Static x86 instructions at VA `0x409650`–`0x409b80` in `AsphaltDuell.exe`:
- **Oriented bounding ellipse:** Rather than an isotropic circle, the car collision bounds are transformed into local coordinates using vehicle forward vector `(forward_x, forward_y) = (cos(yaw), sin(yaw))` (or `(fy, fx)`). The longitudinal coordinate along the vehicle heading is scaled by `aspect_scale = 1.5f` (`0x45d9a8`), stretching the bounding hull along the vehicle body length.
- **Edge projection & distance:** For each candidate barrier edge (`neighbor < 0`), vertical height overlap is gated by `abs(pos_z - ground_z) < 0.05` (or `flags & 2`). The segment projection evaluates parameter `t = clamp(dot(p - a, b - a) / |b - a|^2, 0.0, 1.0)` and computes minimum distance.
- **Normal vector accumulation:** Rather than resolving edges sequentially, unit edge normal vectors pointing inward away from barrier edges are accumulated (`accum_x -= dir_x; accum_y -= dir_y`), and `min_dist_sq` is tracked.
- **Normal unscaling & normalization:** The accumulated normal is transformed back to world space by reversing the longitudinal stretch:
  ```cpp
  float v_long = (accum_x * fy + accum_y * fx) * aspect_scale;
  float v_lat = accum_y * fy - accum_x * fx;
  float unscaled_x = v_long * fy + v_lat * fx;
  float unscaled_y = v_long * -fx + v_lat * fy;
  ```
  The resulting vector is normalized to obtain unit collision normal `(nx, ny)`.
- **Penetration correction:** Single composite displacement:
  ```cpp
  float depth = bounding_radius - sqrt(min_dist_sq);
  pos_x += nx * depth;
  pos_y += ny * depth;
  ```
- **Velocity response & tangential damping:**
  Normal velocity component `vn = vel_x * nx + vel_y * ny`.
  Tangential velocity component `vt = vel - vn * n`.
  Restitution coefficient is speed-dependent:
  ```cpp
  float speed = sqrt(vel_x * vel_x + vel_y * vel_y);
  float coeff = 0.99f + 0.5f * clamp(vn / speed, -1.0f, 0.0f);
  vel_x = vt_x * coeff - vn * nx * 0.5f;
  vel_y = vt_y * coeff - vn * ny * 0.5f;
  ```
- **Drift trigger:** Contact resets grip state and activates wall drag:
  `grip_state = 0` (`[esi+0x8b4] = 0`), `wall_drag_active = 1` (`[esi+0x8b0] = 1`).


## 2026-11-18 exact ground-selection trace and the course-10 bridge round trip

Pinned `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; REA
assembly evidence for every claim below.

### Exact selection pipeline (`FUN_004201b0` 0x42055x..0x4205xx)

Per active driver, in order: `FUN_004083f0` reduces the four transformed
anchors (`+0x8c4`) to an XY AABB; `FUN_0044c4c0` collects ONE deduplicated
candidate list (payload per-cell face lists, row-major Y outer / X inner,
capped at 400); the same list feeds `FUN_0040a0a0` (center ground query) and
`FUN_00409650` (barrier ellipse). The native center-radius barrier
broadphase is retired: the anchor AABB is the original's.

- `FUN_0040a0a0` selection (0x40a0bc..0x40a1d4): latch `[+0x900] = float32
  ([+0x7b0])`, then accept the FIRST candidate containing the center and
  replace it only while `|cand - latched| < 0.05000000074505806` (double at
  `0x45c4c0`). The full 64-bit copy `+0x708/+0x70c = +0x7b0/+0x7b4`
  (0x40a599..0x40a5ab) grounds the car; the airborne path stores the
  pitch-rate gate `+0x7bc` and `+0x7a5 = 0`.
- `FUN_00409ee0` port: the edge-crossing interpolation with the two-winding
  parameter branches, the closed Y-range test, the two-crossing lerp at
  the query X and the n != 2 average path. [V15](MCR-14-CPU.md#v15-hard-jumpjets-and-course-9-slopes)
  verifies the weight spills and the distinct projectile precision. A
  horizontal edge retains the previous weight. For an initial horizontal
  edge native approximates the original pointer word with zero.
- `FUN_0044cf80` takes float32 world coordinates. The original
  investigation attributed the same rounding to both mapped axes.
  [The later direct probe](MCR-15-BOUNDARIES.md#reactivation-and-terrain-precision)
  places the early float32 store on X only. The caller truncates
  `(coord + c) * dim / (2c)` toward zero, checks the integer against
  `[0, dim-1)`, then uses float32 remainders for row-first interpolation.
- `FUN_00409650` gates (0x4096ed..0x409922): barrier edges require
  `neighbor < 0`, face layer == driver `+0x7b8`, and `face flags & 2` or
  `|pos_z - ground_z| < 0.05` (double `0x45c488`). The barrier transform,
  projection and restitution match the earlier trace.
- `FUN_0044c4c0` quirk: the 401st unique face returns count 0 and skips the
  mark cleanup (0x44c5c8..0x44c5d1), leaving stale `+0x10` marks. Native
  keeps a capped list; documented as a deviation (no known course exceeds
  400 unique faces in a car-sized query).

### Course-10 bridge round trip (`analysis/raw/qa-harness/bridge-c10`)

Course 10 (0-based resource) contains a genuine multilayer junction: the
layer-0 north road at Z = 0 (faces 6/7, `x [1.01,2.01] x y [-0.05,3.55]`)
passes under a layer-1 bridge deck at Z = 0.5 (faces 8/9,
`x [-0.29,3.31] x y [1.25,2.25]`) whose L0 continuation at Z = 0.5 spans
`x [-8.7,9.0]`. A 6450-tick planner route
(`analysis/qa_harness/scenarios/bridge_c10_round_trip.json`, captured with
`mcr_qa_harness.py capture-original` on the isolated runner) drives north
under the deck twice, climbs the south-east ramp Z 0 -> 1.0, descends to the
Z 0.5 east road and crosses the deck twice more.

Official `compare` verdict (raw pose within tolerance unless noted):

| Case (GOAL.md section 7) | Ticks | Max native pos error | Result |
| --- | --- | ---: | --- |
| 1. Under the elevated road, stays on the lower surface | 510..572, 1035..1091 | 1.0e-5 | **Verified** (Z stays 0.000, layer 0, deck overhead at Z 0.5) |
| 2. Travels ON the elevated road without falling through | 3186..3410 | 2.3e-2 | **Verified** (Z stays 0.500; the original's `+0x7b8` flips to layer 1 for 213 ticks; the native layer window matches within 1 boundary tick) |
| 3. Ascends a real connecting ramp | 1810..2050 | 1.1e-4 | **Verified** (Z 0 -> 1.0 on the south-east ramp) |
| 6. Repeated crossing of the same XY, no spontaneous Z/layer change | 4 passes of the junction XY | 4.3e-2 over the whole 5639-tick segment | **Verified** (2 passes at Z 0 under the deck, 2 passes at Z 0.5 on it; per-pass errors above) |

First divergence: raw pose tick 5639 (0.0515 > 0.05) during the second
east-end turnaround; the earlier kinematic speed channel diverges at tick
2783 (0.119, within the raw tolerance until 5639). The post-5639 route
(planner's third deck crossing) is not matched: the original stops at the
east U-turn while the native completes it.

### Ramp takeoff, airborne trajectory and landing (course 24 / model 7)

The `left_turn` capture (`analysis/raw/qa-harness/batch-c24-m7-left_turn`)
contains a slope-crest hop: the car leaves the ground at tick 195, is
airborne with a landing transform at tick 198, and continues (the grip
flip at 221 and the signed speed store at 222 now match exactly; raw pose
matches all 360 ticks). This demonstrates GOAL.md cases 4 and 5 on a
slope-induced launch. A larger dedicated launch ramp was not located in the
35-course face census: course 11's Z 1.5 -> 0.1 descent ramp
(faces 50/51, `x [0.96,5.15] x y [7.38,8.38]`) ends flush with the deck, and
its Z 2.5 plateau is barrier-walled on the sampled edges, so no lip launch
exists there; the course-19 summit search (`PLANNER_TARGET` waypoint mode)
reached Z 4.39 but its waypoint field stayed unreached and produced no
route. Cases 4/5 are therefore classified **Partially verified**: verified
on the slope-crest hop with synchronized original/native telemetry; a
dedicated jump-ramp original capture remains open.

### Course-24 left-turn residual (updated)

The tick-222 grip delay and signed-speed flip are fixed (the stored
`+0x898` throttle rule below). Remaining: a slow drift appears at tick 223
in the reverse phase (~0.001 velocity per tick, within tolerance until the
tick-283 wall graze). At tick 283 the original bounces off the road edge
(scaled distance 0.06366 vs radius 0.06357 — a boundary case within 3e-5 of
the ellipse) while the native, 0.005 farther out, misses it and first
diverges at tick 284 (speed channel). The wall-graze is a knife-edge case
decided by the accumulated sub-tolerance drift; the drive term responsible
for the 223+ drift was not located after two analysis passes.
