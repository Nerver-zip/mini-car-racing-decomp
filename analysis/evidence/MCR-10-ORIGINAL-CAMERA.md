---
title: "MCR-10 Original Camera Path"
summary: "Pinned-binary view setup and C2 numeric cross-check integrated into the native viewer, with course-wide and frame-matched camera parity unresolved."
category: evidence
status: current
tags:
  - mcr-10
  - camera
  - rendering
---

# MCR-10 original camera path

## Provenance and boundary

Static observations below refer to the canonical x86 executable,
`AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, loaded
at image base `0x400000`. VAs are image-base addresses; RVAs are VA minus
`0x400000`. The findings describe code and data flow. C2 samples at active tick
5 and late tick 633 record the same matrix, biases, viewport and raster origin
`(5454,3444)`. The numeric follow/projection path is checked against these
samples, but the reads are not atomic and neither sample is frame-locked to the
captured screenshot. They do not establish course-wide following motion or
visual parity.

## View initialization and viewport configuration

`FUN_0041ed10` (RVA `0x1ed10`) is the view/renderer setup. The per-race setup
reaches it from the state-specific render constructors (`FUN_00421f10`,
`FUN_00422290`, `FUN_004229f0`); the state dispatcher and these direct calls
are indexed in `analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md`. In the
single-view branch, VAs `0x41ed32`–`0x41ed5c` pass renderer owner
`[0x46f164] + 0xbfb8`, view index 0, and rectangle `(0,0)..(639,459)` to
`FUN_004416b0`. That branch writes coordinator `+0x41068 = 0x280` and
`+0x4106c = 0x1cc` at `0x41ed61` and `0x41ed6b`, respectively (640 by 460).
Other active-view counts take split-rectangle branches in the same function;
their exact runtime selection is not inferred here.

At VA `0x41ef02`, the function builds a pointer to the view object at
coordinator `+0x843c`. It fills a 13-dword configuration record on the stack,
including the course object pointer at `+0x44c0`, globals at
`[0x46f164]+0xc310/+0xc314`, constants `-0.7853982` and `-1.2217305`, zero,
`+0.7853982`, `17.6`, and additional globals at `+0xc2ec/+0xc2f0/+0xc2f4`.
The call to `FUN_004234f0` (RVA `0x234f0`) is at VA `0x41ef7d`; the returned
buffer/state is stored at coordinator `+0x16c8` at `0x41ef86`.

In `FUN_004234f0`, VA `0x4234f5` calls `FUN_00423490`, then VAs
`0x423502`–`0x42350d` copy 13 dwords into view `+0x414..+0x444`. It initializes
the matrix at `+0x1ac10` by calling `FUN_004250e0` at `0x423549`; calls
`FUN_004252c0` at `0x423557` with axis 2 and angle bits `0xbf490fdb`
(`-pi/4`); calls it again at `0x423565` with axis 0 and bits `0xbf9c61aa`
(`-1.2217305` radians, approximately `-70°`); then calls `FUN_00425200` at
`0x42357b` with `0x438ccccd` on all three axes (`281.6f`). These are
constructor inputs and call order, not proof of the final live matrix after
subsequent runtime updates.

## Course-specific projection biases

After course initialization, `FUN_0041fce0` (RVA `0x1fce0`) calls
`FUN_00423590` at VA `0x41fcfb` with the view object at coordinator `+0x843c`.
`FUN_00423590` (RVA `0x23590`) loads the course object pointer from view
`+0x414` at VA `0x423596`, reads course floats at `+0x3808/+0x380c` at
`0x42359c/0x4235a8`, and stores them as view offsets `+0x1ac90/+0x1ac94` at
`0x4235a2/0x4235b4`. The loader call chain and object relationship are
documented in the course-world evidence. The values are course-resource data;
their active start-time values have not been read for the corrected QA route.

## Follow transform, projection, and origin publication

The active frame loop reaches `FUN_004215c0` (RVA `0x215c0`);
`FUN_0041efe0` (RVA `0x1efe0`) calls it at VA `0x41f24f`, after its call to
`FUN_004201b0` at `0x41f234`. `FUN_004215c0` obtains the
renderer owner from `[0x46f164] + 0xbfb8` at VA `0x4215c9`/`0x4215d1`, calls
view queue setup `FUN_00420e80` at `0x4215de`, and prepares the scene list
from view `coordinator + 0x843c` at `0x4215ef`.

The function loops over participant count at coordinator `+0x41000` and the
inline participant-to-driver map at `+0x2b0bc` (`0x421610`–`0x421625`). Its
address calculation yields driver records at `coordinator + 0x234b8 +
driver_index * 3000` (`0x421623`–`0x421638`). For each mapped driver, x87
instructions at `0x421646`–`0x42165a` form three float32 components in the
driver scratch at `+0xb68`:

```text
anchor[k] = double(driver+0x6f8+8*k)
             - double(driver+0x750+8*k) * float32(driver+0x7dc)
```

Here `FLD QWORD PTR [EAX-0x58]` reads the double at driver `+0x6f8+8*k`,
`FLD QWORD PTR [EAX]` reads the double at `+0x750+8*k`, `FMUL DWORD PTR
[EDI+0x7dc]` applies the scalar, and `FSUBP` followed by `FSTP DWORD PTR`
stores the resulting float32 to `+0xb68+4*k`. The equation records the x86
operand order; semantic names for the `+0x750` vector and `+0x7dc` scalar are
not assigned here.

Operand widths and boundaries are explicit in this loop: `+0x6f8/+0x700/+0x708`
and `+0x750/+0x758/+0x760` are three consecutive 64-bit values (QWORD loads,
8-byte stride); `+0x7dc` is a 32-bit scalar (DWORD multiply); and `+0xb68`,
`+0xb6c`, `+0xb70` are three consecutive 32-bit scratch values (DWORD stores,
4-byte stride). The downstream helpers load the scratch as DWORDs at offsets
`+0/+4/+8`. The instruction stream does not support treating this scratch
triplet as three doubles or as `+0xb68+8*k`.

The view projection helpers receive that three-component vector and
`this = coordinator + 0x843c`:

- `FUN_00424bf0` (RVA `0x24bf0`), called at `0x421666`, computes
  `z*m[+0x1ac18] + y*m[+0x1ac14] + x*m[+0x1ac10] - view[+0x1ac90] +
  view[+0x1ac1c] + 0.5` and passes it to `FUN_00451f30` at `0x424c24`.
  The x87 operand order is visible at `0x424bf4`–`0x424c1e`; the `0.5f`
  constant is read at `0x45c1c0`.
- `FUN_00424c30` (RVA `0x24c30`), called at `0x4216ad`, computes
  `z*m[+0x1ac28] + y*m[+0x1ac24] + x*m[+0x1ac20] + view[+0x1ac2c]`, then
  applies `FSUBR [view+0x1ac94]` and adds `0.5`. Thus the final form is
  `view[+0x1ac94] - dotY - view[+0x1ac2c] + 0.5`. Its instructions are at
  `0x424c34`–`0x424c64`; `0x424c58` is the reverse subtract.

`FUN_00451f30` (RVA `0x51f30`) performs the float-to-integer conversion; the
nearby projection evidence documents its x87 control-word save, truncate-toward-zero
conversion and restore. `FUN_004215c0` subtracts half the configured viewport
width from projected X at VAs `0x42166d`–`0x42167e` and half the configured
height from projected Y at `0x4216b2`–`0x4216c7`. The code uses `CDQ`,
`SUB EAX,EDX`, `SAR EAX,1`, then subtracts that half-size from the projected
coordinate. For the single-view 640×460 rectangle, the halves are 320 and
230.

At VA `0x4216ce`, `FUN_004215c0` calls `FUN_00441740` (RVA `0x41740`) on the
renderer owner with participant index and the centered X/Y raster origins.
`FUN_00441740` computes deltas from its prior per-participant origins and
stores delta fields at renderer `+0x3b8/+0x3c8` and absolute inputs at
`+0x3d8/+0x3e8` (`0x441750`–`0x44177f`); it then bounds scrolling against
viewport limits before issuing its surface operation. Thus the view-space
projection, viewport-center subtraction, and raster-scroll state are
separate steps. A stored origin is not by itself a synchronized screenshot
camera measurement.

## Unverified for MCR-10

- The final C2 tick-633 artifact binds driver0's transform inputs, current
  matrix and bias, viewport, and renderer origin to one sampled data record;
  that sample verifies the traced numeric path as documented below. It is not
  a start-time sample or frame-locked visual parity result.
- The participant map selects per-participant driver records, but which mapped
  participant is the human-controlled camera in the target run remains
  unverified.
- The retained C2 comparison uses documented viewport crops and checks only
  two static background regions. The screenshots are not synchronized to one
  another or to the sampled numeric origin; dynamic vehicle and HUD placement
  therefore remain unverified.
- The old A1 projection replay and native screenshot establish a prior
  single-frame queue-point calculation and one unmatched visual comparison;
  they do not establish MCR-10 start-camera placement or parity.
- Other view counts, camera smoothing at race start, course-wide camera parity,
  and participant-specific split-screen behavior remain unverified.

The native drive viewer now implements this bounded C2 camera path. Its use of
the static matrix, course bias, model `+0x7dc` value and projected vehicle
anchor is a reconstruction step, not evidence of general camera fidelity.

## One-sample C2 numerical cross-check

The final C2 camera sample is recorded in
`analysis/evidence/MCR-10-START-GRID-QA.md` and its ignored runtime JSON at
`analysis/raw/mcr10-start-grid/c2-final-sidecar-20261113T211009Z/mcr10-start-course-11-model-2.json`. The selected resource ID is 11. At late tick 633, the sole participant maps to driver 0 (flags 1); this checks that driver's transform only. Captured source position is `(7.207853019237517, -8.254376424547052, 0)`, the `+0x750` vector is `(-1, -4.1020685703470686e-10, 0)`, and `+0x7dc` is `0.04218457266688347` as float32. The transform equation predicts the scratch X as `7.250037670135498`; the observed value is the adjacent float32 value `7.25003719329834` (one ULP, `4.7683716e-7`). The unrounded double result differs from observed scratch by `3.9860606e-7` in X and `1.3091759e-8` in Y. Reads are sequential, not an atomic snapshot.

Using the captured scratch and view values, the projection yields approximately `5774.1529` in X and `3674.0176` in Y before integer conversion and viewport centering. `FUN_00451f30` truncates these to `5774` and `3674`; subtracting half the captured `(640,460)` viewport produces `(5454,3444)`, exactly the observed raster origin. The raster delta is `(0,0)`. Captured matrix coefficients are `[199.1212769, 199.1212769, 0, 0, -68.1034851, 68.1034851, 264.6174316, 0]`; bias is `(-5973.6381836, 2617.6130371)`.

This verifies the numeric transform, projection, center subtraction, and raster-origin publication for this single C2 sample. The final screenshot visibly shows the C2 roadway, but it is not frame-locked to the memory reads. The earlier follow-up at tick 6 was only a duplicate sample about 3 ms after first-active and its playfield was black; it is not the evidence for this one-sample calculation. Do not generalize the numeric result to other tracks, ticks, viewport modes, or native viewer camera behavior.

## Native C2 implementation and evidence boundary

`src/render/native_drive_scene.cpp` exposes `original_race_camera_matrix`,
`original_race_camera_anchor`, `project_original_race_camera_anchor`, and
`native_original_race_camera_origin`. The matrix helper composes the traced
constructor rotations and uniform scale with float32 stores. The anchor uses
the sampled equation `position - vector * +0x7dc`; projection applies the
matrix, course offsets, truncation-toward-zero, and viewport-center subtraction.
`src/app/native_race_viewer.cpp` supplies the course metadata offsets, the
model's `+0x7dc` camera-center scalar, and `OriginalVehicleState.forward` as
the vector source. That last field mapping is inferred from one C2 sample,
not established by static field semantics.

For the current C2 slot-1 candidate, model correction predicts position
`(7.207853,-8.254376,0)` and a heading-derived forward vector approximately
`(-1,+8.7e-8,0)`. The original sample's `+0x750` vector is
`(-1,-4.1e-10,0)`. Those vectors are not numerically identical, although the
float32 anchor and integer raster origin agree at the observed precision. A
regression test now composes the slot-1 start helper and camera helper and
asserts origin `(5454,3444)` for the captured C2 state. This is a native
cross-module check against one original sample, not proof of original player
slot semantics or of motion parity.

The bounded native-only Xvfb capture
`analysis/raw/mcr10-start-grid/native-c2-camera-slot1-640x460.ppm` reports
camera origin `(5454,3444)` and visibly places the car on the C2 asphalt grid.
Its 640×460 viewport is at `(0,584)` in the 917×1044 drawable image. Compared
with the retained original C2 picker screenshot cropped at `(0,0)`, the two
unmatched images have exact RGB equality (`RMSE 0`) in regions
`240x320+400+140` and `640x180+0+280`; their union is 148,800 pixels, or 50.54%
of the viewport. The second retained original screenshot (`screen.png`) is also
pixel-identical to the native image in both regions. The full frames differ,
including the dynamic car/HUD areas, and no capture is frame-locked. This
establishes bounded static C2 background alignment only. Other tracks, viewport
counts, turning/follow motion, ground-contact projection, and full image-level
camera parity remain unverified.
