---
title: "MCR-10 Course Contact and Collision Evidence"
summary: "Static x86 inventory of FUN_004117c0, FUN_0044c4c0, FUN_00412ad0, FUN_00412190, FUN_0044cf80, and the course surface-parameter table at 0x44d070."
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
