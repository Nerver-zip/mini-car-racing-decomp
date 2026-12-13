---
title: "MCR-10 Original Race Fidelity QA Matrix"
summary: "Current 2026-11-20 gate summary for start, camera, driving, contact, collision, shadow, skid and active replay fidelity, followed by the dated 2026-11-14 review and its successive addenda as historical record."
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

## Current gate summary (2026-11-20, code head `18486d2`)

This table reconciles the dated sections below with the later MCR-10 work. It
is the current gate summary; the tables under "Gate results as of 2026-11-14"
and the successive addenda are the historical review record. Full chronology:
[MCR-10-HISTORY.md](../../docs/MCR-10-HISTORY.md).

| Gate | Current status | Evidence and boundary |
| --- | --- | --- |
| Start slot, seed pose, extent, camera origin, seed contact | **PASS (bounded)** | 35/35 courses, rows 0–7; max position `4.95e-9`, yaw `4.75e-9`; image framing 97.3%–100% exact in the grid window (including HUD/car; not frame-locked). |
| Body/wheel vertex projection | **PASS (bounded)** | `compare_mcr10_body_captures.py` 15/15; `bounds=eq`, `dy=[0,0]`, `max_abs_dx <= 0.013 px`. |
| General driving, steering, grip | **PARTIALLY VERIFIED; general parity UNVERIFIED** | Closed-loop scenarios MATCH; one seeded Up+Left window still has 22/22 grip disagreement and `0.2873 rad` heading RMSE. |
| Barrier collision | **VERIFIED (bounded)** | Course-0 `wall_hit` capture MATCH; model-derived ellipse, damage, no extra wall drag. Course 24 exercises the boundary but its tick-283 graze is `3e-5` inside the ellipse (reverse-phase drift). Obstacles, high speed and height-aware cases remain unverified. |
| Multilayer, ramp, jump, ground contact | **VERIFIED (bounded)** | Course-10 round trip 6,450 ticks; course-4 ramp + booster jump 1,398 ticks; course-24 hop 360 ticks. Per-wheel ground heights and other models unverified. |
| Course-4 bounce | **PARTIALLY VERIFIED** | Pre-death `[0,2801]` MATCH; tick 2803 is deferred post-death/dead-car physics; off-map background math untraced. |
| Dynamic shadows | **VERIFIED (bounded)** | Canonical A1 539-px mask; 8 models; 44 start-grid pairs; airborne `v118` rule and body anchor (apex diff 5248 → 55 px). D-10 mid-flight edge residual remains. |
| Skids, smoke, dust | **VERIFIED (bounded); residuals** | c3 MAE `0.675 -> 0.245`, c8 `0.773 -> 0.155`; pass order and `1/256` anchors. Private-LCG fade phase, wheel spokes and theme-1/9 dust kinds remain. |
| Countdown, false start, damage, respawn, finish | **VERIFIED (bounded)** | Course 0 row 2; all 35 courses reproduce false start; one-lap 3,468 ticks MATCH. Explosion/lamp visuals remain approximations. |
| Hazards, boosters, off-road | **VERIFIED per record** | Oil, glue, type 2, type 5, green/red boosters, class-1 off-road, theme-9 volcanic. Snow/water themes and mines unmeasured. |
| Minimap, timer, HUD | **PARTIALLY IMPLEMENTED** | Timer/lap/finish verified; minimap outline + fitted marker; digits 198–217 and `BZ:` 252 decoded; `LAP`, colons, status bar and banners remain placeholders/undrawn. |
| Active `--drive` state and replay | **PASS (bounded native contract)** | Determinism, reset, collision, skid, contact and replay tests; not original-game parity. |
| Explicit `--legacy-drive` | **FAIL (visual/replay state mismatch)** | Unchanged from the 2026-11-14 review. |

Focused rechecks at `18486d2` (official `compare`, no Wine re-run):
`c4-ramp-jump` 1,398 ticks MATCH (peak raw pos `7.4e-6`), `c3-drift-lean`
1,134 MATCH (mean MAE `0.2458`), `bridge-c10` 6,450 MATCH (peak raw pose
`7.1e-6`), `c27-volcanic-ground` 1,184 MATCH (peak raw pose `6.9e-6`), and
`c8-offroad-dust` 1,737 MATCH. Known unchanged exceptions: `c4-bounce`
diverges at tick 2803 (deferred post-death) and the pre-green `false-start-*`
captures diverge after the destruction tick.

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

## Gate results as of 2026-11-14 (historical)

These are the gates as reviewed on 2026-11-14. Later addenda below and the
current summary above supersede them; they are kept as the dated record.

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
| Dynamic shadows | **PASS (canonical A1 bit-exact + 44 start-grid pairs visual alignment); UNVERIFIED (airborne, sloped & dynamic turning parity)** | `project_native_race_ground_shadow` (`src/render/native_projection.cpp`, `src/app/native_race_viewer.cpp`) implements the `AsphaltDuell.exe` (`75df2508...`) `FUN_004176d0` (`+0x2bc`) + `FUN_00417830` + `FUN_00416f50` (`+0x11c`) + `FUN_004138d0` + `FUN_00413a60` (`mode=0`, `0.5f` row-0 scale, `2560 * v118` sun-ray shift) pipeline, removing the bounds-centered approximation. Canonical A1 preserves exact vertices, `{286,214,374,242}` bounds, and 539-pixel FNV-1a mask (`0x74a67a716043d250`); all 8 models (`0..7`) project valid in-viewport shadows in `native-race-projection-local-capture`, and `MCR-10-START-GRID-COMPARISON.md` aligns visually across all 44 retained in-race start pairs (7 start directions, 35 courses). Non-zero `height_above_ground`, pose angles, `z_alignment_reference`, and culling are covered synthetically (`vehicle_render_data_test.cpp`). Frame-matched airborne, sloped, and moving-turn shadow captures remain unverified. |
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

**Historical note (2026-11-14, superseded by `project_native_race_ground_shadow` on 2026-11-17):**
At the time of the initial A1 capture check, `native-race-projection-local-capture`
verified only the stationary source quad and bounds-centered proxy; see the
updated `Dynamic shadows` row above and the 2026-11-17 independent QA audit below.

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

## Independent QA verdict: Time Trial start slot (2026-11-16)

Scope: retained captures and the pinned-binary evidence only. No Wine, no
original-game run, no commit, no `src/` edit. The variant-envelope audit reran
and reproduced the retained report (`031cd81a…809a`). Focused `build/dev` tests
passed 7/7: `original-physics`, `original-vehicle-replay`, `vehicle-render-data`,
`asphalt-duell-course-payload`, `mesh-payload-local-asset`,
`native-race-projection-local-capture`, `course-candidate-local-asset`. The
35-course asset binary reported 280/280 finite start slots, 29,120/29,120
static course/model states, and 3,640/3,640 Time Trial states. Native start
output for A1 rows 0–2 and A5 row 2 matches the saved samples to the printed
precision.

| Gate | QA verdict | Basis |
| --- | --- | --- |
| Selected slot | **PASS for C2 only** | Seed-call descriptor `1` for driver row 0, resource 11, in the authorized GDB log. |
| Time Trial = selector 3 | **UNVERIFIED** | Route association only. The dispatch-entry breakpoint reads `this=0x252fc4` (selector 3, course 0, 0 participants); the seed breakpoint reads `this=0x1f715c` (course 11, 1 participant, selector 0). The selector-3 value is not shown on the seeding object. |
| Original vs native XYZ | **PASS (bounded)** | A1 rows 0–2 at tick 0 agree to 3.4e-11 to 4.9e-10. A5 and C2 are post-update samples. |
| Yaw precision | **PASS within 1e-7 rad; float32 parity not established** | C2 original `forward_y=-4.1e-10` with yaw ≈ double π; native float32 slot yaw gives `+8.7e-8`. A1 heading residual is 4.35e-8 rad. |
| Model correction | **PASS (rows 0–2 on A1; row 2 on A5/C2)** | Sign is confirmed by A1 and C2; the DAT envelope is invariant across the 13 variants of each row. Rows 3–7 have no original sample. |
| Ground / contact | **UNVERIFIED** | `ground_z=slot Z`, on-ground contact and grip 1 are native assumptions; seed-time and first-update flags were not captured. |
| Initial orientation vs road | **UNVERIFIED** | Start Z lies on a road face (280/280, error 0); yaw alignment with road direction is not tested. |
| Race camera | **UNVERIFIED (origin PASS for C2 only)** | Origin `(5454,3444)` reproduces at C2 ticks 5 and 633; framing and the `forward` vector mapping remain inferred. No A1 original camera exists. |
| 35 courses finite and valid (native) | **PASS (native only)** | Asset test above; not original evidence. |
| Reset reproducibility | **PASS for the initial pose; dynamic timing UNVERIFIED** | `state = context.initial_state` restores the pose, but `state.tick = session_tick` keeps the `tick % 6` input-latch phase and the skid tick. No key-driven runtime test exists. |
| Car switching keeps slot | **PASS (code path and 104-model asset test)** | `replace_vehicle` reruns `make_course_initial_state` with slot 1; no automated key-driven run. |
| Two or more models | **PASS (native 104 models; original rows 0–2 on A1)** | Original comparison covers three rows only. |

Overstatements to correct before the P0 gate is claimed:

1. The row "Time Trial player-to-slot assignment across all 35 courses — PASS
   (selector-3 rule)" is too strong. The original evidence is one C2 seed
   observation; the all-course rule is UNVERIFIED.
2. HANDOFF states "PASS for selector-3 player-slot assignment and the native
   all-course start matrix. The start-selection P0 may close." The evidence
   does not support closing P0.
3. The QA note says to "use selector 3 from dispatcher entry, not the
   helper-context field". The trace reads the two values from different
   objects, and the seed-time selector was 0. This needs explanation, not
   post-hoc selection.
4. "Deterministic reset" and `time_trial_reset_states` re-call a pure
   function. They do not test the viewer reset path.
5. "The apparent slot-0/slot-1 contradiction is resolved" holds only for the
   C2 seed descriptor. The mode of the A1/A5/C2 saved captures was never
   recorded.
6. The sidecar `slots[].driver_index` field holds slot indices, not drivers.

Smallest missing measurements (each needs explicit authorization before any
Wine run):

- Zeitfahren control ID/result and the selector on the same coordinator object
  that reaches `FUN_00422290`. Record ECX on entry to `0x422290` and EBP at
  `0x41aec8` to show whether they are one object.
- Post-correction (`0x420063`, `0x42006a`) and first-update (`0x4201b0`)
  snapshots. Record `driver+0x6f8..+0x708`, the double yaw at `+0x770`, and the
  contact, grip and airborne fields. The run stopped on a GDB arithmetic error
  before these markers.
- Seed-time and first-update camera state.
- One more course outside league A, and one model row of 3 or higher, with the
  same seed-boundary probe.
- The original vehicle variant for the saved captures. It is not recorded and
  cannot be recovered retroactively.

The working tree has an uncommitted edit to
`analysis/scripts/capture_mcr10_start_state.py` that was not present at session
start. It was not reviewed or reverted in this QA pass.

Verdict: keep the native slot-1 implementation labelled as "C2 selector-3
descriptor observed; mode identity and all-course original rule UNVERIFIED".
The start-grid P0 gate cannot be closed on the current evidence.


### Addendum 2026-11-17: original post-correction poses

Three isolated runs (A1, C2, D1; model row 2) captured the pose after
`FUN_0040d440` and at first-update entry; each matches native slot 1 to float32
precision (see START-GRID-DATA). This upgrades *selected slot* and *original vs
native XYZ/yaw at seed* to **PASS** for those three courses and replaces the
C2-only basis above. Ground/contact, seed-time camera and model rows 3-7 stay
**UNVERIFIED**; the 35-course matrix remains native-only.

Update (same day): two further runs (A1 row 5, G1 row 7) match native, and the
selector-object question is resolved (dispatcher coordinator vs stack-local
setup object; see START-GRID-DATA). *Camera at seed* (matrix and view shift)
is **PASS** for C2/D1; *ground/contact* remains **UNVERIFIED** (raw bytes
observed, semantics inferred). Rows 3, 4 and 6 have no original sample.

Update 3 (2026-11-17): rows 3, 4, 6 and six more courses were captured. Selected
slot, seed XYZ/yaw and camera raster origin now **PASS** for one stage in each of leagues A-G (7 of 35 courses) and
model rows 2-7 (see START-GRID-DATA). Ground/contact is **UNVERIFIED** (downgraded after QA review; raw bytes only):
observed `+0x8b4 = 1`, `+0x7a5 = 2`, Z = 0 agree with native
`grip_state`, `contact_state`, `ground_z`; field naming is inferred. Remaining
**UNVERIFIED**: the Zeitfahren-to-selector-3 link (no traced click or writer). Background raster agreement is about 97 percent per case, not frame-locked.

### QA re-verification (2026-11-17)

Scope: retained raw captures, pinned EXE disassembly, and native `build/dev`
runs. No Wine run, commit, or `src/` edit. `ctest --preset dev` passed 41/41,
`ctest --preset core` passed 37/37, `check_docs.py` passed, and the saved-pose
audit reproduces the retained envelope report (`031cd81a…809a`).
`mcr_course_payload_asset_tests` passes 50/50 with the three seed references.
The native `--drive` start and camera output was compared with all eight
complete seed-run manifests (A1 rows 2 and 5, B1 row 3, C2 row 2, D1 row 2,
E1 row 4, F1 row 6, G1 row 7).

| Gate | QA verdict | Basis |
| --- | --- | --- |
| Selected slot (descriptor 1, driver row 0) | **PASS (8 cases, 7 courses)** | Descriptor dword `1` at the seed pointer in all eight complete traces; participant 0 maps to row 0. |
| Stack-resident coordinator | **PASS (static and runtime closure)** | `[ebp+0x3034]` is read at `0x41aec8` after `mov ebp,ecx` (`0x41ac61`). The jump table at `0x41b0cc` sends selector 3 to `0x41af88`, which does `lea ecx,[esp+0x7b4]; call 0x422290`. `FUN_0041ac40` allocates 0x41c74 bytes through `chkstk`. `chkstk` pushes ECX on entry (`0x4526b0`) and restores it on exit, so `mov esi,ecx` receives the frame object. The descriptor address `0x1f52a4 = (E−0x171c)+0x18` and coordinator `0x1f715c = E+0x7b4` both give `E = 0x1f69a8`. The coordinator base also matches driver row 0 at `0x21a614 = 0x1f715c+0x234b8`. This closure assumes no net stack change between `0x4222af` and `0x4224b5`. |
| Mode identity (Zeitfahren = selector 3) | **UNVERIFIED** | Eight of eight Zeitfahren-routed runs read selector 3 at dispatch. No click is traced. One run logs a selector write of `1` at `0x418e43`, after which selector 3 appears with no traced writer. The skip-Zeitfahren control did not reach a race. |
| Seed XYZ, native vs original | **PASS (finer than float32)** | Differences are at most 4.9e-9 absolute at the native 9-digit print, and about 5e-11 at x ≈ 0.02. |
| Seed yaw | **PASS (bit-exact float32)** | The original seed yaw equals the float32 slot value in all eight runs. |
| First-update yaw | **PASS within float32 tolerance only** | The original rewrites yaw at first update to `1.570796327` (A1, B1, E1, F1, G1), `3.141592654` (C2), or `5.89048622625` (D1). Native keeps the float32 seed. The difference is 0.36–0.41 float32 ulp, or 4.3e-8 rad for the π/2 cases and 8.7e-8 rad for C2. It is not a wrap. The earlier A1 telemetry heading match is this post-update value. |
| First-update XYZ | **PASS at trace precision** | The original first-update position equals the seed position in all eight runs. Native tick 1 is printed to six digits; differences are at most 3.6e-6. |
| Model correction (`+0x80c`) | **PASS for rows 2–7 (runtime); rows 0–1 numeric only** | Runtime-sampled `+0x80c` equals the native half-extent at nine digits for rows 2, 3, 4, 5, 6 and 7. Rows 0 and 1 have telemetry agreement only. The original variant is unrecorded; the DAT audit shows the extent is variant-invariant. |
| Ground / contact | **UNVERIFIED (downgraded from "PASS (consistency)")** | Raw bytes show `+0x8b4 = 1`, `+0x7a5 = 2`, `+0x7a0` 0 then `1.0f` after the first update, and Z = 0. Field semantics are inferred; native `contact_state` and `grip_state` are matched by name. |
| Camera raster origin | **PASS (8 cases, ticks 1–7 and late sample)** | Integer equality with the manifests. This is not a seed-time value: the origin holds the `-4000000` sentinel until the first draw. |
| Seed view shift = course offsets | **PASS (observed); test pin partial** | The GDB view shift equals native `course_offsets` in all eight cases. `tests/formats/course_payload_asset_test.cpp` pins resources 11 and 15 only. The resource 0 entry has `has_view_shift=false`. |
| Image-level framing | **UNVERIFIED** | About 97% background agreement at ±8 channel tolerance; not frame-locked. This pass did not re-run the screenshot comparison. |
| 35-course native matrix | **PASS (native only)** | 280/280 slots, 29,120/29,120 course-model states, and 3,640/3,640 Time Trial states. Original evidence covers seven courses, one stage per league. |
| Reset and car switching | **Unchanged** | Initial pose PASS. Dynamic timing UNVERIFIED because the session tick is kept on reset. |

Claims to downgrade or correct:

1. HANDOFF "twelve isolated original runs": retained data contain 20 complete
   seed traces, but only 8 distinct course-model cases (A1 row 2 appears four
   times). Use the distinct count.
2. HANDOFF and the Update 3 addendum: "first-update pose PASS" should read
   "within float32 tolerance; yaw rewritten at first update".
3. START-GRID-DATA: "Yaw after the first update is only wrapped into [0, 2π)"
   is false. The yaw is rewritten (A1 and C2 are not wraps).
4. Update 3 addendum: "Ground/contact PASS (consistency)" is downgraded to
   UNVERIFIED.
5. START-GRID-DATA: "reproduces the original camera framing at pixel level"
   contradicts HANDOFF's UNVERIFIED framing. Use "background raster agreement,
   not frame-locked, vehicle excluded".
6. START-GRID-DATA caveat (1) says the `0x418e43` selector breakpoint "did not
   fire". Its own "Selector write (observed)" paragraph and the seed-c0-m2-early
   log show it fired once with value 1. Correct the caveat.
7. The "pinned for resources 0, 11, 15" statement for view shift is false for
   resource 0.
8. "PASS over leagues A–G" means one stage in each of seven leagues, not the
   35 courses.
9. "P0 may close" is acceptable only with the mode-identity caveat recorded
   beside it.

Retracted from the first QA pass: the dispatch-object versus seed-object
concern is explained by the stack-resident coordinator above. The telemetry
heading versus float32 concern is explained by the first-update rewrite.

Verdict: the native slot-1 implementation matches all eight original seed
captures at float32 or finer precision. The Zeitfahren-to-selector-3 link is the
only open start-selection gate. Record that caveat beside any P0 closure.

Update 4 (2026-11-17): the complete static writer list for `+0x7a5` (values 0
and 2 only; zero/nonzero readers) plus the observed seed value 2 upgrades the
seed-time **Ground/contact** gate to **PASS (static plus runtime)**; the
earlier downgrade was for inferred semantics, which the writer/reader audit now
supports. The Zeitfahren-to-selector-3 link remains **UNVERIFIED** (change
localized to the modal UI call `0x447a30`; handler store and click untraced).
Full Dev (41/41) and Core (37/37) suites were rerun on the final state.

Update 5 (2026-11-17): the Mode identity gate (Zeitfahren = selector 3) is now
**PASS (controlled comparison)**: with the Zeitfahren click the selector changes
1 to 3 at the OK commit; with only that click removed it stays 1 over about 43 s
and the dialog never completes (see START-GRID-DATA). The individual store
instruction remains unidentified. Image-level framing is background raster
agreement (about 97 percent), not frame-locked.

Update 6 (2026-11-17): the 35-course matrix now has original runtime behind every
course. All 35 resources were captured in the original and compared with native
(selected course ID, post-correction pose, `+0x80c`, camera raster origin): 35 of
35 PASS, model rows 0-7 sampled (table in START-GRID-DATA). The earlier
"native-only" and "7 of 35" limits are superseded for seed pose, extent and
camera origin; first-update XYZ/yaw, contact and image framing keep the scopes
stated in the earlier rows.

### Matrix verification (2026-11-17, independent QA)

Scope: seed pose, `+0x80c`, selected course ID, and camera raster origin only.
No Wine run, commit, or `src/` edit.

Checks performed:

- All 35 original captures were parsed from the raw GDB logs and manifests. Every
  capture has one `POST_MODEL_CORRECTION` line with driver row 0, one
  `FIRST_UPDATE_POST` line, and `selected_course_id` equal to the requested
  course. The seed dispatch read selector 3 and the seed-call descriptor read 1
  in every trace.
- The original seed pose was predicted from the pinned DAT alone, using the
  slot-1 XYZ/yaw and the model extent for the row's resource. Predicted and
  original XYZ/yaw agree to zero difference at full double precision for all 35
  courses. This check does not use the native viewer.
- Native `--drive` was run for 19 courses under `xvfb-run` with `SIGINT`
  timeouts, including courses 1, 8, 16, 24, 32 and 34 and every model row 0–7.
  Native and original agree at maximum 4.95e-9 position and 4.75e-9 yaw,
  with identical extents at print precision and identical integer origins.
- The committed script `compare_mcr10_original_matrix.py` reports **34 PASS
  and 1 NATIVE-MISSING** (course 19), not 35 of 35. Its harness sends SIGTERM
  after `timeout 30`, which discards buffered stdout. A manual `SIGINT` rerun of
  course 19 passes at 2.5e-9 position and 1.0e-9 yaw.

Tolerance review: the script's 2e-6 position and yaw tolerances and 2e-7
extent tolerance are roughly 400× the observed maxima. They would pass a
one-float32-ulp discrepancy (4.8e-7 to 9.5e-7 at magnitudes 4–16). Tightening to
2e-8 position and yaw, and 2e-9 extent, still passes all 35 observed cases. The
9-digit native print is the real precision floor. The row check is effective
because the 8 model rows have distinct extents, so a wrong `--model` index
fails the extent check.

Verdict table (scope as above):

| Gate | Verdict | Basis |
| --- | --- | --- |
| Seed XYZ, original vs native | **PASS** (19 native cases; the script adds 34 more, course 19 rerun manually) | Maximum 4.95e-9 |
| Seed XYZ, original vs DAT prediction | **PASS** (35 of 35, exact) | Independent of native |
| Seed yaw | **PASS** (exact float32) | Equal to the DAT slot yaw |
| `+0x80c` extent | **PASS** (35 of 35) | Equal at print precision; DAT difference ≤4.9e-10 |
| Row identity (menu row = native `--model` index) | **PASS** | Distinct extents per row; native and original extents match in every case |
| Selected course ID = requested | **PASS** (35 of 35) | From the manifests |
| Slot 1 selected (seed descriptor = 1) | **PASS** (35 of 35, seed-call read) | Mode identity still open (see below) |
| Camera raster origin | **PASS** (integer, ticks 1–7) | Not a seed-time reading |
| Seed view shift = course offsets | **PASS** (19 native cases; GDB matches manifest for 35) | The test pins only resources 11 and 15 |
| First-update XYZ | **PASS** (no movement) | Original first-update XYZ equals seed in all 35 |
| Image framing, driving, contact | **Outside matrix** | Not in this matrix's scope |
| Zeitfahren = selector 3 | **UNVERIFIED** | One controlled pair; store instruction unidentified. The "PASS (controlled comparison)" label in HANDOFF and QA matrix Update 5 should be downgraded. |
| Original vehicle variant | **UNVERIFIED** | Not recorded. The DAT extent is invariant across variants, so the pose result does not depend on it. |

Claims to downgrade or correct:

1. "35 of 35 PASS" (HANDOFF; QA matrix Update 6; START-GRID-DATA matrix section):
   the committed script reports 34 PASS and 1 NATIVE-MISSING. The 35/35 result
   holds only for a manual `SIGINT` rerun of course 19. Fix the harness, for
   example by sending `SIGINT` or using `stdbuf`, before quoting 35/35.
2. "max position difference 5.3e-9" (HANDOFF; START-GRID-DATA): the table's
   maximum is 4.95e-9 (course 1). The yaw maximum is 4.75e-9.
3. "model row = course mod 8 so rows 0-7 are all sampled" (START-GRID-DATA):
   false for 6 of 35 courses (0, 5, 11, 15, 25, 30). All eight rows are present,
   but the rule is not the one given.
4. "extents identical" (HANDOFF): identical at 9-digit print precision only.
5. "Seed-time ground/contact PASS" (HANDOFF): outside the matrix. Field
   semantics are still inferred; keep UNVERIFIED.
6. "Zeitfahren = selector 3 PASS (controlled comparison)" (HANDOFF; Update 5):
   one controlled pair. Downgrade to UNVERIFIED with the association noted.
7. "First attempt each" (START-GRID-DATA matrix section): not independently
   verified. Each matrix directory has one runner log, and no failed matrix
   attempts appear.
8. The 2e-6 tolerances are documented, but they are loose. Tighten them to 2e-8
   and 2e-9.

Supporting checks not committed: the independent DAT-prediction and native
parse scripts are under `/home/nerver/.claude/projects/-home-nerver-Desktop-dev-mini-car-racing-decomp/bc4148e5-1277-4e42-95e8-7edd06c4bb31/scratchpad/qa/`
(`matrix_recs.json`, `dat_pred.json`, `nat2_cmp.json`, `script-run.txt`).

Verdict: the seed pose, extent, selected course ID and camera raster origin
are verified for all 35 courses. The 35/35 native result needs the harness fix
before it is quoted as a script output. The Zeitfahren link remains
UNVERIFIED. Image framing, driving and contact are outside this matrix.

Update 7 (2026-11-17): after QA's matrix review the comparison script was fixed
(SIGINT instead of SIGTERM so the native viewer's buffered output is kept;
tolerances tightened to 2e-8 position/yaw and 2e-9 extent; empty native captures
are never cached). The committed script now reports 35 cases, 35 PASS, maximum
position difference 4.95e-9 and yaw 4.75e-9 (the earlier "5.3e-9" and "4.8e-9"
figures and "model row = course mod 8 for all rows" wording are superseded:
the rule applies to the 28 added courses; all rows 0-7 are sampled overall).
A second no-Zeitfahren control (course 15, model 2) reproduced the first:
selector stays 1 for about 49 s after OK, the pump never returns and the game
exits. QA verdicts that differ from the author's position are kept as QA
states them: **Zeitfahren = selector 3 UNVERIFIED** (store instruction
unidentified, two controlled no-click runs) and **ground/contact UNVERIFIED**
(field naming inferred, although the complete writer/reader audit shows the
two-state behaviour).

Update 8 (2026-11-17): evidence added for the two gates QA held at UNVERIFIED
(pending QA re-verification). (a) Zeitfahren = selector 3: the store
instruction is now identified and observed: `FUN_0042eb50` `0x42eee5 mov
[ecx],edx` wrote 3 (old 1) to the session selector `0x255ff8` after the
Zeitfahren click, reached via WndProc `0x426050`, message `0x466`, virtual call
`0x4279cb`; the three radios map to 1/2/3 statically; two no-click controls never
reached it. (b) Ground/contact: all 35 original captures show `+0x7a5 = 2`,
`+0x8b4 = +0x8b5 = 1`, Z = 0 at first-update entry and exit (behavioural
evidence independent of field names). See START-GRID-DATA.

### Final QA verdict (2026-11-17, independent QA)

Scope: pinned EXE disassembly, raw GDB logs, click logs and manifests. No Wine
run, commit, or `src/` edit. `ctest --preset dev` passed 41/41 (local-asset
tests ran, none skipped), `ctest --preset core` passed 37/37, and
`check_docs.py` passed. The comparison script was not re-run; Update 7 says it
now reports 35/35 with tightened tolerances, and that claim is unverified in
this pass.

**Zeitfahren to selector 3.** Static checks (pinned EXE, all confirmed):
- The store at `0x42eee5` is `mov [ecx],edx`, with `ecx = [esi+0x1754]`. No write
  to `ecx` occurs between `0x42ed23` and the store.
- The store address `0x255ff8` equals the session object `0x252fc4 + 0x3034`,
  the field the dispatcher reads at `0x41aec8`.
- The local array holds `[esp+0x20..0x28] = 1, 2, 3` and `[esp+0x2c..0x34] =
  5, 6, 7`. The branch that stores `{1,2,3}` is taken when the current value is
  1, 2 or 3.
- Control ids are reduced by `0x436` and dispatched through the table at
  `0x42f004`. Indices 0, 1 and 2 set the radio index to 0, 1 and 2, so id `0x438`
  stores 3.
- The control id is read as `[[arg+0x2c]+0x10]`, which is the one formula the
  probe does not yet print.
- Message `0x466` is handled in the sub-handler `0x427300`, called from WndProc
  `0x426050` at `0x42648b`. The virtual call at `0x4279cb` is inside that
  sub-handler, not in WndProc itself.

Runtime checks:
- Store observed twice (`064021Z-454437`, `seed-c0-m2-store`): `pc=0x42eee5`,
  `store_address=0x255ff8`, `stored_value=3`, `old_value=1`,
  `dialog_this=0x24e6e8`.
- Virtual call and change observed in `063708Z-453527` and `seed-c0-m2-vcall`:
  `target=0x42eb50`, `this=0x24e6e8`, then `old=1 new=3` at `0x4279ce`, 12 ms
  later.
- Timing is from `063708Z-453527` alone. The Zeitfahren click file is written
  at 531.226, the virtual call at 531.677, and the OK click at 537.235. The
  store therefore follows the Zeitfahren click and precedes OK.
- Selector 3 is read at dispatch in every complete run; the seed descriptor
  reads 1.

The no-click controls do not establish a negative. The runs without the
`(530,410)` click (`030210Z`, `032519Z`, `034945Z`, `055331Z`) failed before
the seed. None had the store or virtual-call probe armed, so none can show that
the store was not reached. Their only selector reading is 1 at pump entry.
The runs named as course-0 and course-15 controls (`061916Z`, `062445Z`) contain
the Zeitfahren click, so they are not controls.

**Verdict on the Zeitfahren gate: PASS, bounded.** The store that writes the
selector is identified in the pinned EXE and observed at runtime. The write is
triggered by the Zeitfahren click and precedes OK, and it writes 3 to the
session field that the dispatcher reads. Remaining gaps, in order of value:
1. Print `[[arg+0x2c]+0x10]` and `[esp+0x10]` at the store, so that id `0x438`
   is bound to the Zeitfahren radio rather than inferred from order.
2. Re-run with the store probe armed and the click removed. This is the only
   experiment that would show a negative.
3. Keep the timing claim to one run until a second timed run shows the same
   ordering.

**Ground and contact.** I re-derived the table from all 100 complete GDB logs.
Two runs (`a1-seed-trace-m2` and `20261117T020130Z-324411`) read driver base
`0x27647c` rather than `0x21a614`. Their driver, contact and ground lines are
invalid, so I excluded them, leaving 98 valid runs.

| Observation (valid runs) | Result |
| --- | --- |
| `+0x7a5` at seed, first-update entry and exit | 2 in all 90 runs with a ground dump |
| `+0x8b4` and `+0x8b5` at seed and first-update exit | 1 and 1 in all 98 |
| `+0x7b0` float (ground Z) at all three points | 0.0 in all 90 |
| `+0x7a0` float | 0.0 at seed, 1.0 at first-update exit |
| Position Z (`+0x708`) at seed and first-update exit | 0.0 in all 100 |

Writers of `+0x7a5`: the instructions at `0x407cfa` (value 2), `0x40a379`
(value 0), `0x40a446` (`bl`, which I did not verify is 0) and `0x40a561`
(value 2) are present. Every course has at least one valid run with the
`+0x7a5` dump. Of the 35 captures in the matrix table, 31 include it. The four
table captures for courses 0 (row 5), 11, 15 and 30 do not. The data note's
claim that those four were re-captured so that all 35 have the dump is false.

**Verdict on seed-time ground and contact: PASS, bounded to seed.** The
observed seed-time state is consistent across all valid runs: grounded flag 2,
grip 1, ground Z 0, all sampled rows and courses. Behaviour beyond the seed is
out of scope. Field names are inferred from the writer and reader audit, not
observed.

**Overstatements to correct:**
1. HANDOFF, QA matrix Update 8 and the data note say "two no-click controls
   (courses 0 and 15) never reached the store and the selector stayed 1". The
   runs named are not no-click controls, and no no-click run had the store
   probe. Replace with "no-click runs failed before the seed; store not probed".
2. "Zeitfahren is the third radio" and "{1,2,3} for Neue Meisterschaft,
   Meisterschaft laden and Zeitfahren" are inferred from id order and screen
   order. Mark as inferred until the id print exists.
3. The data note says the store happens "at OK (a lag artifact of the coarse
   sites)". The timed run contradicts "at OK". The lag explanation is untested,
   and the older pump-site timing (change seen after OK) is unexplained. Do not
   call it an artifact.
4. The data note's "about 0.45 s after the click" uses `063708Z`, but the
   chain's first item cites the final run's click at 1794897725.077. The chain
   mixes runs. State which run each item comes from.
5. "All 35 original captures show `+0x7a5 = 2`" (QA matrix Update 8) and
   "re-captured so all 35 have it" (data note): true per course, not per
   table capture (31 of 35).
6. The "49 s" and "43 s" no-click durations (Update 7 and the data note) are
   not in any retained log. The control runner logs show only exit status 1.
   Mark UNVERIFIED.
7. HANDOFF labels the gate "PASS (observed chain plus controls)". Drop
   "plus controls". The controls do not support the claim.
8. Two invalid runs (`a1-seed-trace-m2`, `20261117T020130Z-324411`) read the
   wrong driver base in their DRIVER and contact dumps. Footnote them, or
   exclude them from any table.
9. The WndProc wording: the vcall sits in sub-handler `0x427300`. Minor.

**Gate table (final):**

| Gate | Verdict |
| --- | --- |
| Seed pose, original vs native (35 courses) | PASS (Update 7 script run not re-verified here) |
| Seed pose, original vs DAT prediction | PASS (exact, from earlier pass) |
| Seed yaw | PASS (exact float32) |
| `+0x80c` extent | PASS |
| Row identity | PASS |
| Selected course ID | PASS |
| Slot 1 (seed descriptor 1) | PASS |
| Selector 3 at dispatch | PASS (all complete runs) |
| Zeitfahren to selector 3 store | PASS, bounded (residuals above) |
| Camera raster origin | PASS (ticks 1–7) |
| View shift at seed | PASS (observed) |
| Seed-time ground and contact | PASS, bounded to seed |
| First-update yaw | PASS within float32 tolerance; the original rewrites it |
| Image framing | UNVERIFIED (not re-run) |
| Driving and contact beyond seed | Out of scope |
| Original vehicle variant | UNVERIFIED (pose does not depend on it) |
| Reset and car switching | Unchanged from prior pass |

**P0 closure.** The start-grid P0 can close on this evidence, with the
Zeitfahren residuals (1) and (2) recorded beside it. Neither residual changes
the slot-1 result for the observed route.

Update 9 (2026-11-17): final QA verdict accepted. Zeitfahren = selector 3 store
is **PASS, bounded** and seed-time ground/contact is **PASS, bounded to seed**.
Wording corrected after QA review: the no-click runs are supporting evidence only
(store probe not armed in them); the radio-order mapping is inferred; the chain
combines two runs; the 43 s/49 s durations are approximate (log mtimes); the
contact table is per course resource, with the four earliest captures
re-captured under `matrix/`. The start-grid P0 can close with these residuals
recorded: no replicate of the store breakpoint with a printed control id and no
probe-level no-click negative.

Update 10 (2026-11-17): the two residuals named in QA's final verdict were closed
by new runs (course 15): a replicate printing `control_id=0x438`,
`radio_index=2` at the store (`0x42eee5`, value 3, old 1) after the Zeitfahren
click, and a no-click run with the store probe armed in which the store never
fired, the dialog never returned and the game exited. These runs post-date QA's
last review and have not been independently re-reviewed.

### Confirmation of Update 10 (2026-11-17, independent QA)

I re-checked both runs against the raw files and the GDB command files. Run
`20261117T065130Z-459261` (replicate) prints `MCR10_SELECTOR_STORE pc=0x42eee5
store_address=0x255ff8 stored_value=3 old_value=1` and `MCR10_SELECTOR_STORE_CONTEXT
control_id=0x438 radio_index=2`. Its click log has Zeitfahren `(530,410)` at
mtime 393.119 and OK `(443,449)` at 399.119. `0x255ff8` equals the session
`0x252fc4 + 0x3034`, and the dispatcher reads 3 afterwards. Run
`20261117T065420Z-460013` (no-click control) has `break *0x42eee5` with the same
commands as the replicate (the two `tmp/mcr10-seed-boundary.gdb` files differ only
in the remote port). It contains no `MCR10_SELECTOR_STORE` line and no
pump-after bracket, and it ends with `exited with code 01`. Its clicks lack
`(530,410)`; OK is at 569.763. The probe-level negative is therefore confirmed
for the store path only, and it is n = 1. The GDB error at command-file line 352
occurs after the game exits and does not change this. The replicate's hardware
watchpoint on `0x255ff8` produced no hit, so it is not corroboration and no
document should cite it. Corrections needed: (1) Update 10 and the data note say
the store came "after the Zeitfahren click"; only run `063708Z` times it, at
0.45 s after the click, and the replicate shows it only between pump entry (385.412)
and pump return. (2) HANDOFF attaches the labels "Neue Meisterschaft" and
"Meisterschaft laden" to radio indices 0 and 1, and the data note's caveat calls
courses 0 and 15 "no-click runs". Those labels are inferred from screen order, and
the course 0 and 15 runs that were checked both contain the Zeitfahren click. The
no-click runs are `030210Z`, `032519Z`, `034945Z` and `055331Z` (course 15); none
had the store probe armed. (3) HANDOFF's "seed-time ground/contact PASS for every
course resource" should read "for every course resource with a dumped run (31 of
35 table captures)".

**Per-gate verdict, "Zeitfahren = selector 3": PASS.** The store that writes the
selector is identified statically. It was observed at runtime with the exact
session address and value, and the replicate prints control id `0x438` at radio
index 2 after the Zeitfahren click. The no-click store probe was not executed.
What remains open is the label binding. The mapping of id `0x438` to the
Zeitfahren label rests on the click coordinate and the screenshot, not on a label
read, and the labels for indices 0 and 1 are inferred from screen order. None of
this affects the slot-1 result for the observed route.

Update 11 (2026-11-17): final QA confirmation received: **Zeitfahren = selector 3
PASS** (replicate with `control_id=0x438`, `radio_index=2`; probe-level negative
n = 1). Wording corrected per QA: the store timing relative to the click is
measured only in run `063708Z`; radio labels for indices 0 and 1 are by screen
order; the no-click runs are named by run id in the data note; contact coverage
is stated per course with the four re-captures under `matrix/`. Residual:
the id `0x438` to the Zeitfahren label rests on click position and the screenshot.
The start-grid P0 can close on this evidence.

Update 12 (2026-11-17): image-level framing now covers all 35 courses (script
`analysis/scripts/compare_mcr10_original_framing.py`): 96.5 to 98.4 percent
background agreement, wrong-course control at most 19.8 percent, 8-pixel shift at
most 36.8 percent. Scope unchanged: background raster, not frame-locked or
full-image parity. Not yet independently re-reviewed.

### Final framing verdict (2026-11-17, independent QA)

Scope: image-level framing for all 35 courses, plus a last check of the state of
the repository. No Wine run, commit, or `src/` edit. I rendered 15 native
in-race start frames myself (`--drive --drive-capture-at 0`, stopped with SIGINT
inside `xvfb-run`), covering every league and model rows 0–7. I compared them
with the original screenshots using my own code, and reran the committed script
against the saved frames. Every screenshot I checked is the in-race start, not a
menu: all 35 show the HUD (LAP badge and timer), and the capture is 8 s after the
start click in all 49 manifests. The script reproduces the claimed figures:
96.5–98.4 percent match, wrong-course at most 19.8 percent, and 8-pixel shift at
most 36.8 percent in the +x/+y-only version I reviewed. That shift figure is
superseded: the four-direction script gives 37.1 percent (course 5). My figures
agree with the script for the courses I rendered.

On inflation, my own checks: agreement restricted to textured native pixels is
96.3–97.7 percent, so flat regions do not inflate the figure. Excluding the HUD
boxes gives 98.8–99.4 percent, which helps the claim and is not used as the claim.
A constant image of the most common colour scores 13–29 percent, and the
wrong-course control scores 5–20 percent, so the control is meaningful. Most of
the residual is HUD overlay: 68–90 percent of mismatched pixels fall in the top-left
LAP badge and top-right timer. The rest sits near the car. Two corrections apply.
First, the 8-pixel shift in the script tests only +x and +y, so the all-direction
maximum is 37.1 percent (course 5). Second, the figure is whole-crop agreement,
not background-only agreement, because it includes the HUD and the car. The term
"background" should be dropped from HANDOFF, the data note and this update.

**Per-gate verdicts (final):**

| Gate | Verdict |
| --- | --- |
| Seed pose, original vs native, 35 courses | PASS |
| Seed pose vs DAT prediction | PASS |
| Seed yaw, `+0x80c` extent, row identity, course ID, slot-1 descriptor | PASS |
| Selector 3 at dispatch | PASS |
| Zeitfahren store to selector 3 | PASS, bounded |
| Camera raster origin and view shift | PASS |
| Seed-time ground and contact | PASS, bounded to seed |
| First-update yaw | PASS within float32 tolerance |
| Image framing, whole-crop agreement, 35 courses | PASS, bounded (not frame-locked; HUD and car included) |
| Image framing, background-only wording | Not supported; use "whole-crop" |
| Driving and contact beyond seed | Out of scope |
| Original vehicle variant | UNVERIFIED (pose does not depend on it) |
| Reset and car switching | Unchanged from the earlier pass |
| Start-grid P0 | May close, with the Zeitfahren label and no-click residuals recorded |

Final checks: `ctest --preset dev` 41/41, `ctest --preset core` 37/37, and
`check_docs.py` passed on the final state.

Update 13 (2026-11-17): QA's framing review accepted. The metric is whole-crop
agreement (HUD and car included), not "background-only"; the earlier "background
raster agreement" wording for the framing result is superseded. The 8-pixel shift
control now covers four directions (maximum 37.1 percent at course 5); the
committed script was fixed accordingly. QA: image framing PASS, bounded
(not frame-locked; whole crop). The start-grid P0 may close with the Zeitfahren
label binding and the probe-level no-click run recorded as residuals (n = 1 at
the time; superseded by Update 14, n = 2).

Update 14 (2026-11-17): a second no-click run with the store probe armed (course
30, model 7, run `20261117T070810Z-464447`) also never executed the store at
`0x42eee5`, never returned from the dialog and ended with the game exiting, so
the probe-level negative now has n = 2. This run post-dates QA's last review.

### Final confirmation of Update 14 (2026-11-17, independent QA)

I verified both points from the raw files. Run `20261117T065130Z-459261` (course
15) prints `MCR10_SELECTOR_STORE pc=0x42eee5 store_address=0x255ff8 stored_value=3
old_value=1` and `MCR10_SELECTOR_STORE_CONTEXT control_id=0x438 radio_index=2`. Its
click log has Zeitfahren `(530,410)` at 393.119 and OK at 399.119. Run
`20261117T070810Z-464447` (course 30, model 7) has `break *0x42eee5` at line 194 of
its command file, with the store printf at line 86. Its GDB log contains one
`MCR10_SELECTOR_STORE` string, which is the command echo at line 86; no store line
was printed. The log contains `MCR10_SELECTOR_WRITE` and a real pump-before
bracket with selector 1, and no pump-after bracket. The click logs contain no
`(530,410)`; the mode-screen click is at 386.961 and the OK click at 400.961. The
log ends with `Inferior 1 exited with code 01`, and the metadata status is
`failed`. Corrections: the data note omits the `1794899` epoch prefix on
"400.961" and "410.962", and says route clicks run "to 410.962" when they continue
to 459.965. Neither changes the result. The second no-click run therefore confirms
the probe-level negative as n = 2 (courses 15 and 30). Two stale statements
remain. QA Update 13 still says "the single probe-level no-click run", which
Update 14 supersedes. My final framing paragraph gave 36.8 percent for the
four-direction shift control, which is now 37.1 percent (superseded above). No
other text in HANDOFF, START-GRID-DATA or the QA matrix contradicts the final
table. The older "background raster" and "36.8" wording lives only in historical
sections that the later updates supersede. `ctest --preset dev` 41/41,
`ctest --preset core` 37/37 and `check_docs.py` pass on the final tree.
Objection: none to the Zeitfahren store PASS (bounded), but Update 13's "single"
should be struck, and the historical "background raster" passages should carry a
supersession note.

### Independent Read-Only QA Audit — Multi-Model Ground Shadow & 7-Direction Start Grid (2026-11-17)

Verified read-only on `mcr-10a-dynamics-foundation` (`HEAD 72e82d0` + working-tree reconstruction edits):

| Audit Gate | Verdict | Scope & Boundary |
| --- | --- | --- |
| Canonical binary & DAT hashes | **PASS** | `AsphaltDuell.exe` `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; `datfile.dat` `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. |
| x86 disassembly vs C++ ground-shadow & body projection | **PASS (bounded)** | `FUN_00413450` (`+2560, 0, +2560`), `FUN_004176d0` (`+0x2bc`), `FUN_00417830`, `FUN_00416f50` (`+0x11c`), `FUN_004138d0`, `FUN_00413a60` (`mode=0`, `0.5f` row-0 scale), and `0x423e49..0x42402e` match flat-ground start poses (`height_above_ground = 0`, `pitch = 0`, `roll = 0`) and `(0.0f, +pi/4)` sun; 104/104 DAT vehicle headers verified (`hdr[1] == 1`). Refactored projection helpers preserve semantics. |
| Offline comparators | **PASS (bounded)** | `compare_mcr10_body_captures.py` (`15/15`, `bounds=eq`, `dy=[0,0]`, `max_abs_dx <= 0.013 px`, `|dz_16_16| <= 256`; `c22 m6` and `c26 m3` compare 200 GDB-printed vertices); `compare_mcr10_original_matrix.py` (`35/35 PASS`). |
| Start-grid visual comparison (7 yaws, 8 models, 35 courses) | **PASS (non-frame-locked)** | Inspected all 7 `by-direction/dir_*.png`, `by-vehicle/model-{0,6,7}.png`, and `pairs/c07-m7.png`: start slot, yaw, wheels, occlusion, and ground-shadow placement align visually (`c07-m7` 97.3% exact has 0-pixel shadow diff; remaining delta is 3 green countdown lights + 1-ramp-step hood shading). |
| Airborne (`height_above_ground > 0`), sloped terrain & moving turning shadows | **UNVERIFIED** | Covered by static x86 + synthetic unit tests (`tests/render/vehicle_render_data_test.cpp`), no frame-locked original airborne/sloped/moving captures. (`update_original_scene` steering quantization also uses `std::lround/256.0` clamped to `[-128,127]` vs `FUN_0040bb80` `__ftol/255.999893f`, left unchanged as an open minor item.) |

Doc/log review items flagged (`HANDOFF.md:30` `bounds.x_origin + bounds.width / 2`, `FUNCTION_MAP.md` `R10V` & `FUN_004176d0`, `START-GRID-DATA.md:1225`, `QA-MATRIX.md:211-217`, `native_race_viewer.cpp:781`) were corrected before final full-preset validation (`dev` + `core`).
