---
title: "MCR-10 Original Race Fidelity QA Matrix"
summary: "Current independent status of start, camera, driving, contact, collision, shadow, skid, and active replay fidelity gates."
category: evidence
status: current
tags:
  - mcr-10
  - qa
  - fidelity
---

# MCR-10 original race fidelity QA matrix

## Reference and scope

The canonical files are Asphalt Duell EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
This matrix separates bounded native checks from original/native parity. The
authorized isolated run `20261116T001732Z-52391` verified the pinned read-only
ISO, passed the Xvfb smoke, and reached the C2/resource-11 selector-3 seed
call with descriptor 1 for driver row 0. GDB stopped before the post-seed and
first-update markers; the trace and its limits are documented in
[start-grid QA](MCR-10-START-GRID-QA.md#authorized-c2-seed-boundary-runtime-trace-2026-11-16).
Earlier display/process-discovery failures are historical attempts.

## Independent QA re-review (2026-11-14; pre-C2 capture)

The independent QA agent reviewed the current implementation and evidence
without editing source or running the game. Its initial review affirmed the
blocking all-course start gate; camera, driving, ground alignment, and collision
comparisons remain unverified; the A1 stationary shadow is a bounded regression
pass while dynamic shadow parity remains unverified; and original-state replay
is a bounded native determinism pass only. Its statement that the original
player-row-to-slot rule lacked a supported implementation was accurate before
the authorized C2 trace and is superseded by the current selector-3 evidence
above. A focused follow-up corrected one
overbroad skid status: the line-walk/mask/persistence helpers pass bounded
static-contract checks, the native shared-RNG sequence is a known failure, and
full skid visual parity remains unverified. Its highest-value start-grid action
was a static trace of the remaining pre-seed slot-map mutation path. The
authorized C2 capture has since resolved selector-3 descriptor 1 for the
requested Time Trial route. Remaining start-grid evidence gaps are the direct
UI event/result edge, post-correction and first-update state, and original
contact/camera initialization; see the current gate row above.

## Owner manual report and current native captures (2026-11-14)

The owner reports that the levitating-car issue appears fixed and that skidding
looks improved, while still differing from the original. This is an
unmeasured manual observation: the tested course, vehicle, input sequence, and
matched original capture were not supplied. It does not upgrade the contact,
wheel-alignment, steering, or skid-parity gates above.

The current PR head is `65a3499`; the viewer implementation is unchanged from
code commit `653b5de` (`5c193fb` and `65a3499` add documentation and evidence
only). A fresh serial Xvfb replay recaptured the A1/model-2/variant-8 trace from
that current native build. The old `Up+Left` frame had already hit a barrier at
tick 159; the current countersteer images show the skid window before impact.
The committed diagnostic trace
[`MCR-10-PR-COUNTERSTEER.mcrtrace`](MCR-10-PR-COUNTERSTEER.mcrtrace) is for
A1/model-2/variant-8, runs 360 ticks, applies full steering and throttle at
tick 38, then countersteers with full throttle at tick 125. New captures are at
actual ticks 30, 120, and 240; the PR uses the start and tick-240 images. Native
telemetry first emits skid segments at tick 214, reports 108 accumulated
segments at tick 240, and records the first barrier collision at tick 289. A
requested tick-280 frame arrived at actual tick 300, after the impact, so it was
excluded from the PR images. Playback completed 360/360 ticks; the diagnostic
trace has no state checkpoints, so this is a render/input artifact, not a
determinism or original-game compatibility result. The images are native
reconstruction output only. No Wine or original-game run was made.

Reproduce the refreshed captures from the repository root after building the
viewer; keep output under ignored `analysis/raw/`:

```sh
timeout 90s xvfb-run -a -s "-screen 0 1400x900x24 +extension GLX +render -noreset -nolisten tcp" env LIBGL_ALWAYS_SOFTWARE=1 SDL_VIDEODRIVER=x11 build/dev/mcr_race_viewer --drive --original-drive-replay analysis/evidence/MCR-10-PR-COUNTERSTEER.mcrtrace --size 640 460 --drive-diagnostics --drive-diagnostic-trace analysis/raw/mcr10-pr-evidence-20261114-current/countersteer-captured.csv --drive-capture-at 30 analysis/raw/mcr10-pr-evidence-20261114-current/countersteer-tick030.ppm --drive-capture-at 120 analysis/raw/mcr10-pr-evidence-20261114-current/countersteer-tick120.ppm --drive-capture-at 240 analysis/raw/mcr10-pr-evidence-20261114-current/countersteer-tick240.ppm --drive-capture-at 280 analysis/raw/mcr10-pr-evidence-20261114-current/countersteer-tick280.ppm
```

## Current gate results

| Gate | Status | Evidence and boundary |
| --- | --- | --- |
| Time Trial player-to-slot assignment across all 35 courses | **PASS (selector-3 rule); full original pose/camera parity UNVERIFIED** | The C2 run observed selector 3 at `FUN_0041ac40` entry and descriptor 1 at its `FUN_00422290` seed call for resource 11, participant 0 → driver row 0 with eligible flags. Static control flow routes selector 3 to that literal descriptor after the shared course loader, so the same rule uses each course’s own slot-1 XYZ/yaw arrays. The separate mode-1/5/6 `[0..7]` path caused the earlier contradiction; it is not the captured branch. Selectors 7–9 remain distinct input-descriptor modes. Native coverage checks all 35 courses × 104 models for valid transformed states, road-profile height, camera projection, and deterministic reset. The menu event ID/result, immediate post-correction pose, first update, and original contact/camera parity remain unverified. See the [C2 trace](MCR-10-START-GRID-DATA.md#c2-selector-and-descriptor-capture-2026-11-16). |
| A1 initialized tick-0 numeric comparison, model rows 0–2 | **PASS (bounded numeric corroboration)** | Native slot 1 / variant 0 reproduces the three preserved original XYZ values at nine significant digits and yaw after float32 conversion. A pinned-PE audit confirms the model-row correction is unchanged across all 13 variants for each captured row; the original selected variant is still unrecorded. The later C2 descriptor capture establishes slot selection for the selector-3 route. Native report: `analysis/raw/mcr10-start-grid/a1-native-start-slot1-20261114.json` (ignored, SHA-256 `accc67b7712c9e1281595af9580e55a6e78e6c2320cd046b0ae472b3150ab1ca`). |
| Saved corrected slot-1 pose matches, A1/A5/C2 | **PASS (bounded evidence)** | A1 ticks 0, A5 tick 1, and C2 tick 5 each match corrected DAT slot 1 numerically. The C2 runtime trace now directly captures descriptor 1 before seeding; A1 and A5 remain pose-only comparisons. A1 matches survive all 13 pinned variants per captured row, while A5/C2 are post-update samples rather than exact initialization states. Reproduce the numeric audit with `python3 analysis/scripts/audit_mcr10_saved_start_slot_matches.py`; the ignored variant-envelope report is SHA-256 `031cd81a5dd68983d6a15f776963e1b5192895e5aa3ca83c6041c8e809a`. |
| Race camera | **UNVERIFIED** | Constructor matrix, model camera-center scalar, course biases, follow anchor and projection reproduce C2 origins `(5454,3444)` at sampled ticks 5 and 633. An unmatched original/native C2 image pair has exact RGB equality in two static background regions covering 148,800/294,400 viewport pixels; the car/HUD regions differ. The `+0x750` source vector is mapped to `OriginalVehicleState.forward` by inference from one C2 sample; follow motion, other courses, and full-frame parity remain unverified. See [camera evidence](MCR-10-ORIGINAL-CAMERA.md). |
| Acceleration | **UNVERIFIED** | Three telemetry-seeded straight-throttle windows have short-horizon `pos_y` RMSE `0.0044–0.0141` and speed RMSE `0.0117–0.0163`; sampled tick gaps are 2–6. The fields do not establish uninterrupted inputs between polls or the six-tick application edge. This is bounded corroboration, not a parity pass. See [runtime comparison](MCR-10-RUNTIME-COMPARISON.md). |
| Steering and trajectory | **UNVERIFIED; seeded turn hypothesis mismatches** | In one 40-tick seeded Up+Left replay, all 22 matched original samples remain grip state 1 while all 22 native samples slide; heading RMSE is `0.2873` rad. The sampled-input window has a maximum six-tick poll gap, and pitch/roll/recovery/face state are absent from the seed, so the discrepancy does not isolate its cause or establish a general steering verdict. See [runtime comparison](MCR-10-RUNTIME-COMPARISON.md). |
| Grip and recovery | **UNVERIFIED; turn window mismatch observed** | The seeded Up+Left replay disagrees on grip for every matched sample (original 1, native 0). Recovery timing and other dynamic seed fields are not captured, so synchronized slide-onset and recovery parity remain unverified. |
| Input synchronization | **FAIL** | Offline analysis now preserves the last-old/first-new sample tick brackets without inventing application ticks. In the nominal Row 2/Row 1 comparison, Row 2 samples a direct Up+Left to Up+Right transition at ticks `2549–2550`; Row 1 samples an Up-only interval from `2562` to `2568`. The flash2 comparison traces also differ. At least one tick is skipped in 25.5–34.1% of adjacent observations, with maximum gaps of 12–18 ticks. The exact controller sample consumed at each six-tick boundary remains unknown. See [runtime comparison](MCR-10-RUNTIME-COMPARISON.md). |
| Ramp and ground contact | **UNVERIFIED** | The C2 native asset simulation reports 600/600 grounded triangle-contact steps and zero `pos_z`-to-`ground_z` error; the test checks snap equality and airborne-flag consistency on each step. This validates the native center-point contact contract only. The start helper's `ground_z=slot Z`, `contact=on-ground`, and `grip=1` are native startup assumptions; original ground/contact/grip fields at race initialization remain uncaptured. No synchronized original ramp traversal is retained. See [course contact](MCR-10-COURSE-CONTACT.md). |
| Wheel-to-ground alignment | **UNVERIFIED** | The native path now derives model-specific local points from the selected DAT mesh and applies the traced roll/pitch/yaw transform and `0.7` scale. The mapping from native pitch/roll evolution to original driver fields `+0x780/+0x788` remains unverified because the course slope-azimuth mapping is unresolved. `FUN_004083f0` uses anchor XY bounds for candidate collection; `FUN_0040b460` reads the four points for skid endpoints. `FUN_0040a0a0` samples terrain at the driver center, so no per-anchor ground heights are established. Local math and asset checks pass, but no original runtime anchor coordinates or rendered wheel-contact comparison exists. See [course contact](MCR-10-COURSE-CONTACT.md). |
| Collision response | **UNVERIFIED** | Native barrier collision tests exist. Retained original telemetry has no collision-event field, and no tick-aligned original impact is compared; pairwise car/scene-object collision coverage is incomplete. |
| Dynamic shadows | **PASS (canonical stationary A1 regression); UNVERIFIED (moving and multi-model parity)** | The active A1/model-2/variant-8 `--drive` setup now starts from the captured four-corner quad and derives its turn pivot from the DAT bounds and generated wheel centers. The hash-pinned local asset test applies that posed zero-heading quad and preserves the original 539-pixel mask (`0x74a67a716043d250`). Other models use an explicitly unverified bounds-centered approximation. No frame-matched original turning, slope, or airborne shadow comparison is available. |
| Skid triggers and storage | **PASS (bounded native behavior)** | Replay tests cover grip transition, emission, source-line lifetime, pool digest, and deterministic reset. New renderer tests cover the 5,000-record raster pool, original replacement-before-lifetime draw order, 3,600–4,200 tick lifetimes, and swap removal. The renderer LCG begins at zero but omits other consumers of the original shared stream. The separate replay-visible line-history pool retains its private overflow stream and 5,000-line cap; a drainable per-step event queue feeds the renderer before history replacement and remains outside v1 digests. Source review confirms callback order, but no headless app-loop test covers multi-step frame batching with reset and course replacement. These checks do not establish original wheel contacts, shared-RNG parity, or visual mark parity. |
| Skid line walk, phase, masks and persistence | **PASS (bounded static contract); UNVERIFIED (original visual parity)** | `rasterize_native_skid_line` implements the observed dominant-axis 16.16 walk, half-unit bias, and strict signed clipping. Static tracing of `FUN_00439590` shows that the original toggles a wheel byte for each in-range sample, even when phase is off or the visibility mask rejects it, and leaves phase unchanged for out-of-range samples. `FUN_00407ce0` clears driver `+0xb31..+0xb34` during setup; native now starts each wheel at zero and no longer derives the initial phase from `dash_on`. Focused native regressions cover zero seed and clipping/masking boundaries. A per-step drive-loop hook consumes each emitted line once, carries phase per wheel across display batching, and captures the emitting face layer. `NativeSkidRasterPool` stores individual 2×2 records in course coordinates, assigns the observed lifetime formula, and applies the 1,200-tick RGB565 fade toward `0x2104`. Static tracing identifies the original fade input as race-loop tick counter `+0x16d4`, advanced per update; native aging once per 120 Hz fixed step uses that same tick unit. Runtime cadence and visual parity remain unverified. The separate line-history pool remains capped and aged at segment level for v1 replay digests, while a per-step event queue feeds every emitted line to the renderer before history replacement. No synchronized low-traction comparison exists. See [vehicle physics](MCR-10-VEHICLE-PHYSICS.md). |
| Skid shared RNG sequence | **FAIL (known contract mismatch)** | Original `FUN_0044fcb0` advances global `DAT_00470c4c`; its ten direct callers include skid emission `FUN_0040b460` and per-tick update `FUN_004201b0`. `NativeSkidRasterPool` keeps a private zero-seeded state, so it cannot follow the original shared sequence whenever another caller consumes a draw. The resulting per-race lifetime/replacement sequence and visible pixel difference have not been measured. See [vehicle physics](MCR-10-VEHICLE-PHYSICS.md). |
| Skid mask input and surface coverage | **PASS (bounded payload mapping and native application); UNVERIFIED (original live table and full coverage)** | The course grid, per-cell span-pointer table, and row stride map to the payload fields decoded by `NativeVisibilityMap`; course resource 0 matches the descriptor and 3,948-cell extent. Each newly observed native skid line queries spans around its complete clipped extent and uses the face layer captured on the emitting tick to choose mode `0x0006` or `0x0104`; persistent raster records are redrawn in the current crop with camera-relative coordinates. `FUN_00423c50` composes marks before later same-frame row-table generation, so the live retained table at composition time remains unresolved. Backing-buffer identity and full original surface coverage remain unverified. |
| Original/native skid visual comparison | **UNVERIFIED** | A current native-only countersteer sequence shows emitted marks before the first barrier collision (108 accumulated segments at tick 240); it does not compare original wheel attachment, mark paths, density, persistence, or reset/course-switch clearing. Static trigger and raster traces do not substitute for synchronized visual runtime QA. |
| C2 static background pixels | **PASS (bounded image regions)** | The retained original C2 screenshot and native-only Xvfb capture are not frame-locked, but two background regions compare pixel-for-pixel: 148,800 unique pixels (50.54% of the 640×460 viewport). This checks static background placement only; it does not establish vehicle, HUD, or camera-follow parity. |
| Active `--drive` state and replay | **PASS (bounded deterministic contract)** | `--drive` advances one `OriginalVehicleState`; reset, sampled inputs, telemetry, replay checkpoints, skid digests, scene updates and render tick all use that state. Replay v1 stores scalar controls and identity; playback gets model-derived anchor geometry from the identity-matched environment because v1 does not serialize mesh geometry. Tests cover serialize/parse, collision, reset, grip/skids, contact/landing and mismatch cases. This is native determinism, not original-game parity. |
| Explicit `--legacy-drive` compatibility path | **FAIL (visual/replay state mismatch)** | The v2 loop verifies `VehicleState` while its viewer callback also advances and renders `OriginalVehicleState`. It is isolated behind an explicit flag, but its replay-verified state is not the state shown. |

## Focused local verification

The following dev targets built and the focused CTest selection passed 5/5:

```sh
cmake --build --preset dev --target mcr_race_viewer mcr_original_physics_tests mcr_vehicle_render_data_tests mcr_course_payload_asset_tests mcr_mesh_payload_asset_tests mcr_original_vehicle_replay_tests -j2
ctest --test-dir build/dev -R '^(original-physics|original-vehicle-replay|vehicle-render-data|mesh-payload-local-asset|course-candidate-local-asset)$' --output-on-failure
```

The skid-raster and phase-cache follow-up built and passed its focused checks:

```sh
cmake --build --preset dev --target mcr_race_viewer mcr_original_physics_tests mcr_vehicle_render_data_tests mcr_native_race_projection_asset_tests -j2
ctest --test-dir build/dev -R '^(original-physics|original-vehicle-replay|vehicle-render-data|native-race-projection-local-capture)$' --output-on-failure
python3 analysis/scripts/check_docs.py
git diff --check
```

Results: all four CTest cases passed (4/4); documentation validation passed;
and `git diff --check` passed. These checks cover native pool sequence/reset
behavior, replay digest compatibility, fixed-point line/mask helper cases and
the A1 projection/shadow asset regression. They do not compare skid marks with
original runtime output or validate the initial original per-wheel phase.

The raster-record persistence follow-up built and passed this focused set:

```sh
cmake --build --preset dev --target mcr_race_viewer mcr_vehicle_render_data_tests mcr_original_physics_tests mcr_original_vehicle_replay_tests -j2
ctest --test-dir build/dev -R '^(original-physics|original-vehicle-replay|vehicle-render-data)$' --output-on-failure
```

Results: all three tests passed (3/3). New checks cover per-record lifetime
draws and expiry, full-pool replacement ordering, camera-relative mask pixels,
and the decoded RGB565 full/fade branches. This is static-binary-grounded
native helper coverage, not original/native runtime comparison; skid visual
parity remains **UNVERIFIED**.

The canonical DAT gate reported `finite_start_slots=280/280`,
`road_face_model_starts=29120/29120`,
`static_course_model_start_states=29120/29120`,
`static_camera_origins=29120/29120`, maximum start-surface Z error 0, and the
mesh gate reported finite camera-center values for all 104 variants.
The camera-origin count checks that the reconstructed math returns bounded
integer origins for all static combinations. It does not validate any of those
origins against the original runtime. The C2 slot-1 start helper and camera
helper now share an integration assertion in `original-physics` that reproduces
the sampled origin `(5454,3444)`; this is one C2 candidate check.

A native-only C2 capture was run in Xvfb with the pinned local assets. The
viewer reported start slot 1, camera origin `(5454,3444)`, and captured target
tick 1 at actual tick 17. Its ignored drawable screenshot is
`analysis/raw/mcr10-start-grid/native-c2-camera-slot1-640x460.ppm` (917×1044;
the 640×460 viewport begins at `(0,584)`). It shows the vehicle on the asphalt
grid. The interactive process was bounded by `timeout` after capture. The
earlier `native-c2-camera-slot1.ppm` remains a separate native diagnostic.

The native-only capture command was:

```sh
timeout --signal=INT --kill-after=2s 8s xvfb-run -a build/dev/mcr_race_viewer \
  --dat extracted/asphalt-duell/datfile.dat \
  --exe original/asphalt-duell/AsphaltDuell.exe --course 11 --drive \
  --drive-diagnostics --size 640 460 --drive-capture-at 1 \
  /tmp/mcr10-c2-camera-640x460.ppm
```

For the bounded static-background check, the original 1024×768
`picker-146s.ppm` was cropped to its top-left 640×460 viewport; the native
917×1044 PPM was cropped to `(0,584)` with the same dimensions. Their
`magick compare -metric RMSE` result is exactly `0 (0)` for both regions
`240x320+400+140` and `640x180+0+280`. The regions overlap by 43,200 pixels,
so their union covers 148,800/294,400 viewport pixels. The original `screen.png`
from the same retained run also has exact equality in both regions. The
artifacts and SHA-256 values are:

```text
analysis/raw/runtime-traces/mcr03/followup/20261113T211037Z-1767545/picker-146s.ppm
b05aeab47706c6da51a250fb1e04b13e466a2145863eedde19a46548cf4e4ce5
analysis/raw/runtime-traces/mcr03/followup/20261113T211037Z-1767545/screen.png
5195ac2d9f673713f5f20af4473a67dcb7d223bcac2223f4ab5a4982ee56021d
analysis/raw/mcr10-start-grid/native-c2-camera-slot1-640x460.ppm
fccca4ab8cf780e884d41b10e63acbf8523512b805415fed043742fbcc16af02
```

Reproduce the two primary-region metrics from the repository root with:

```sh
magick analysis/raw/runtime-traces/mcr03/followup/20261113T211037Z-1767545/picker-146s.ppm \
  -crop 640x460+0+0 +repage /tmp/c2-original-viewport.png
magick analysis/raw/mcr10-start-grid/native-c2-camera-slot1-640x460.ppm \
  -crop 640x460+0+584 +repage /tmp/c2-native-viewport.png
magick /tmp/c2-original-viewport.png -crop 240x320+400+140 +repage /tmp/c2-original-r1.png
magick /tmp/c2-native-viewport.png -crop 240x320+400+140 +repage /tmp/c2-native-r1.png
magick compare -metric RMSE /tmp/c2-original-r1.png /tmp/c2-native-r1.png null:
magick /tmp/c2-original-viewport.png -crop 640x180+0+280 +repage /tmp/c2-original-r2.png
magick /tmp/c2-native-viewport.png -crop 640x180+0+280 +repage /tmp/c2-native-r2.png
magick compare -metric RMSE /tmp/c2-original-r2.png /tmp/c2-native-r2.png null:
```

Both comparison commands report `0 (0)`; absolute error is also zero for both
regions. The two regions contain no vehicle or HUD pixels.

This is a bounded pixel-level static-background result from asynchronous
captures. The full frames differ, and it does not establish dynamic vehicle,
HUD, or following-camera parity.

The canonical A1 dynamic-shadow regression check is
`native-race-projection-local-capture`. It verifies the active setup's zero-
heading polygon against the captured four vertices and applies that polygon
through the A1 visibility runs; the resulting mask remains 539 pixels with
FNV-1a `0x74a67a716043d250`. This covers the stationary source quad and
compositor only. The DAT-derived pivot rotation remains inferred, and the
generic per-model bounds path has no original pixel comparison.

## Full local suite verification (2026-11-14)

Both required local presets completed successfully:

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
cmake --preset core
cmake --build --preset core
ctest --preset core --output-on-failure
```

The dev suite passed 41/41 tests (71.11 seconds); the core suite passed 37/37
tests (34.92 seconds). These suites include native renderer and local-asset
checks. The first bounded C2 invocation stopped at the isolation smoke's Wine
`DISPLAY` probe. A later invocation passed smoke and launched the game, but the
probe failed to resolve the Wine process before attaching GDB; no selector or
seed descriptor was captured. Passing local suites validates the covered
portable/native contracts, not original-game behavior or the unresolved
runtime-fidelity gates above.

## Model-derived contact-anchor follow-up (2026-11-14)

The active native path now derives four local anchor points from the selected
model payload and applies the statically recovered transform. The new local
tests cover the fixture's local coordinates, yaw/pitch/roll transforms, use by an active
fixed step, and finite derived anchors across all 104 local mesh resources.
Replay v1 does not contain mesh geometry; playback takes the anchors from the
identity-matched environment after validating serialized scalar parameters.
This keeps the replay format unchanged and the geometry tied to the selected
vehicle resource.

Reproduce the focused checks from the repository root:

```sh
cmake --build --preset dev --target mcr_original_physics_tests mcr_original_vehicle_replay_tests mcr_mesh_payload_asset_tests mcr_race_viewer -j2
ctest --test-dir build/dev -R '^(original-physics|original-vehicle-replay|mesh-payload-local-asset)$' --output-on-failure
```

Result: all three focused CTest cases passed. The C2 center-contact asset
regression remains 600/600 grounded triangle-contact steps with zero
`pos_z`-to-`ground_z` error. The retained start-state JSON captures examined
here contain pose/camera state, not original `+0x8c4` anchor coordinates;
these tests do not compare the derived points against original runtime output.
Four independent wheel-to-ground heights, visual wheel attachment, and
original contact parity remain **UNVERIFIED**. No Wine or original-game run
was made for this follow-up.
