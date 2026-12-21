---
title: "In-race 3D Vehicle Indicator Arrow fidelity and reconstruction"
summary: "Exact x86 reconstruction and 22-pose Unicorn verification (0 vertex, 0 pixel, 0 bounds mismatches) of the hidden-vehicle 3D indicator arrow across all race modes."
category: evidence
status: current
tags:
  - rendering
  - indicator-arrow
  - hud
  - unicorn
  - evidence
---

# In-race 3D Vehicle Indicator Arrow fidelity and reconstruction

## Scope and provenance

- **Canonical executable:** `original/asphalt-duell/AsphaltDuell.exe`, SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- **Image base:** `0x400000`. Disassembly produced locally with `objdump -d -M intel`.
- **Differential execution:** Unicorn 2.1.4 executing `FUN_00439090`, `FUN_004388e0`, `FUN_004389b0`, `FUN_00438f70`, `FUN_00438970`, and `FUN_00438b40` directly across 22 poses. Live Wine ISO capture was skipped because `/mnt/asphalt` is unmounted on this host.

## Observed behavior (x86 instructions)

- **Mesh (`FUN_00439090`):** 7 local vertices stored in 8.8 fixed point:
  - Shaft quad: `(-25, -5, 0)`, `(-25, 5, 0)`, `(7, 5, 0)`, `(7, -5, 0)`
  - Head triangle: `(7, 15, 0)`, `(38, 0, 0)`, `(7, -15, 0)`
- **Pose transform (`FUN_004388e0`):** adds exact binary32 `0x3fc90fda` (`1.57079625f`) to heading, composes `camera * Rz(heading) * Rx(pitch) * Ry(roll)`, quantizes coefficients with `+0.5` truncate-toward-zero to signed 8.8, and projects the 7 vertices around the viewport model origin (`0x42434f..0x42435d`).
- **Bounds test (`FUN_004389b0`, `0x438a83..0x438b3a`, and `FUN_00438f70`, `0x438fd0..0x43900e`):**
  - Floors `min_x_16` to pixel boundary, rounds bounding width and height up to even integers, and accepts iff `y0 + height >= 0 && x0 + width >= 0 && x0 < view_width && y0 < view_height`.
- **Visibility, caching, and 120 Hz alpha (`0x41f01e`, `0x41f0b6`, `0x420b1d..0x420b4a`, `0x421885..0x4218b8`, `0x42433e..0x424370`):**
  - Initialized with `alpha = -1`, `hidden = false`.
  - Projected mesh updates only when the subject car is active and drew `0` visible body spans (`vehicle_obj+0x2d0 == 0`).
  - Alpha advances once per 120 Hz tick: `min(255, alpha + 4)` when `hidden != 0`, else `alpha - 8` while `alpha > -1`.
  - Drawn at `0x4218b3` **before** the HUD (`0x421907`) whenever `alpha > 0`, using `FUN_00438b40` half-open scanline fill `[x1, x2)` and per-channel RGB565 blend `(((dst & mask) * (255 - alpha) + (color & mask) * alpha) >> 8) & mask`.
  - Color comes from `scene+0x1afc8 + 2 * subject_row` (`0x41fdfe..0x41fe2d`, `0x4242dd`): the subject car's own paint/minimap RGB565 color (`model.mesh.minimap_rgb`).
  - Unicorn struct offsets observed during execution: `+0x1c/+0x1e/+0x20` (WORD R/G/B masks), `+0x2f4` (DWORD framebuffer pixel stride, scaled by 2 for 16-bit pixels), `+0x380` (DWORD alpha), `+0x384/+0x388/+0x38c` (DWORD masked R/G/B paint color).

## Root causes of previous defects

1. **Obsolete 2D rigid-rotation hack in single-viewport modes:** `VehicleIndicator` was previously only wired for `split && indicator` (`viewport->count > 1`). Time Trial, Versus, 1P Championship (`race_row == 0`), 1P LAN, and Solo Fun used a rigid 2D rotation of a single course-0 tick-1595 screenshot trace (`hud_draw_hidden_vehicle_arrow`), with hardcoded yellow `0xffe3`, a fitted `(0, -7)` pivot offset, no 3D pitch/roll/foreshortening, and OpenGL alpha overlay drawn **after** the HUD.
2. **Missing arrow in surviving-seat 1P Championship:** when `uses_player_views()` was true with `viewport->count == 1`, `presentation.cpp` skipped the single-view path while `hud.cpp` / `hud_frame.cpp` gated `VehicleIndicator` on `viewport->count > 1`.
3. **Missing arrow in Solo Fun:** Solo Fun bypassed `viewer.frame.race_hud` and never received `scanline_visible_geometry_spans`.
4. **Split-viewport bounds bug:** `VehicleIndicator::composite` checked X bounds against `[0, 640)` instead of viewport-local `[0, view.width)` and lacked the exact `FUN_004389b0` / `FUN_00438f70` even-rounded bounds test.
5. **Frame-rate-coupled alpha decay:** single-view `arrow_alpha` advanced inside `update_original_scene` (once per rendered frame) rather than once per 120 Hz simulation tick.
6. **Quarter-turn float constant:** `hud_frame.cpp` used `1.5707963F` instead of exact `std::bit_cast<float>(0x3fc90fdaU)`.

## Native reconstruction

- Promoted portable `mcr::render::VehicleIndicator` and `vehicle_indicator_bounds_visible` into `include/mcr/render/vehicle_indicator.hpp` (no SDL or filesystem dependencies).
- Removed the obsolete 2D screenshot-trace constants and `hud_draw_hidden_vehicle_arrow` from `include/mcr/render/time_trial_hud.hpp`.
- Unified ALL race modes (Time Trial, Solo Fun, Versus, 1P Championship row 0 and surviving non-zero seat, 2/3/4P split-screen, LAN, and standalone non-HUD drive mode) onto `viewer.frame.race_hud` inside `scanline_pass.cpp`, compositing `VehicleIndicator` with exact `scanline_visible_geometry_spans` **before** HUD sprites.
- Advanced `alpha` strictly at 120 Hz (`OriginalDrive::step()` when `!uses_player_views()`, `run_legacy()` in legacy loop, and `OriginalDrive::publish_fleet()` for per-driver seats).

## Verification status

- **Level 3 (Behavioral equivalence — Unicorn x86):**
  - 22/22 poses passed with **`vertex_mismatches = 0`**, **`pixel_mismatches = 0`**, and **`bounds_mismatches = 0`**:
    - Flat yaws `0°, 45°, 90°, 135°, 180°, 225°, 270°, 315°`
    - Uphill/downhill pitch (`±0.35`), banked roll (`±0.35`), combined 3D pose (`-0.85, 0.42, -0.28`)
    - Yawed camera, paint colors (`0xffe3`, `0x047f`, `0xf800`, `0x07e0`, `0xf81f`), alpha steps (`31, 127, 255`)
    - Split-screen viewports (`640x220`, `320x220`), right/bottom edge clipping, and full/split off-screen rejection.
- **Asset-free CTest regression coverage:**
  - `tests/render/time_trial_hud_test.cpp`: 3D foreshortening across yaws, pitch/roll sensitivity, exact `0x3fc90fda` constant, RGB565 paint color & blending, split-viewport bounds rejection, destroyed-car fade-out, and Unicorn-pinned golden vertex/pixel parity check (`combined_3d_pose`: 7 exact vertices, `319` lit pixels).
  - `tests/app/native_race_hud_test.cpp`: verifies `HudFrame` composites `VehicleIndicator` before HUD sprites in both single-view and split-screen layouts.
- **Unverified / limitations:**
  - Live Wine ISO differential capture was not run because `/mnt/asphalt` is unmounted on this host.
  - Simultaneous occlusion of multiple hidden cars in one split-screen view has not been compared against a live original capture.
