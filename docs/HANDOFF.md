---
title: "Project Handoff"
summary: "Current verified capabilities, the next implementation milestone, reproducible validation, and environment limits."
category: handoff
status: current
tags:
  - handoff
  - current-state
  - agents
---

# Project handoff

Last updated **2026-11-13** during **MCR-10 (Original vehicle physics, course contact, drifting, skid marks, and per-model shadows)**.

## Canonical reference

Asphalt Duell only, hash-pinned:

- `AsphaltDuell.exe` SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

eGames Mini Car Racing remains out of scope
([ADR-0001](decisions/0001-ASPHALT-DUELL-REFERENCE.md)).

## Current state

- **MCR-10 native driving physics (`original_physics`):** `mcr_race_viewer --drive` now steps the ported `AsphaltDuell.exe` physics (`FUN_00408590`, `FUN_0040a0a0`, `FUN_00409650`, `FUN_0040b460`, `FUN_0040d440` upgrade scaling) across all 35 courses and 8 vehicle models, with `CourseCollisionWorld` barrier collisions, 3D ramp/airborne contact and `pitch`/`roll` projection, grip-loss drifting (`grip_state == 0`, `slip_ratio > 50.0f`), 4-wheel `SkidMarkPool` RGB565 compositing, and per-model dynamic XY bounding-box ground shadows (`make_native_drive_shadow_source_from_bounds`). See [MCR-10-VEHICLE-PHYSICS.md](../analysis/evidence/MCR-10-VEHICLE-PHYSICS.md), [MCR-10-COURSE-CONTACT.md](../analysis/evidence/MCR-10-COURSE-CONTACT.md), and [MCR-10-RUNTIME-COMPARISON.md](../analysis/evidence/MCR-10-RUNTIME-COMPARISON.md).

- The final MCR-09 shadow follow-up on Draft PR #12 derives an estimated
  ground-plane axle from the captured source quad and DAT axle, retaining the
  stationary quad while preventing its height/view displacement from rotating
  around the wheel-height anchor. Static x86 establishes source XY bounds and
  projection/placement; live height correction and moving-pose parity remain
  unresolved. The native-only before/after replay is under ignored
  `analysis/raw/mcr09-shadow-followup/`; its first requested tick 0 was
  captured at tick 30. An unmatched owner-supplied original screenshot includes
  trailing dark lines whose relationship to the ground quad is unverified.
  See MCR-09 evidence; owner visual review and MCR-11 fidelity work remain.
- The owner's later side-by-side shows a broad brightness difference in a
  registered background-only region as well as the reported car appearance.
  The owner confirmed a window-hover effect, and asked specifically about
  shadow position and vehicle shading. At the inferred screenshot camera,
  no code-1 environmental shadow crosses the car rectangle. A bounded original
  A1 run captured face-light fields `(10498,10498,0)`; the drive viewer now
  uses them with the traced fixed-point per-face lighting and posed orientation.
  Code-1 course runs continue to shade body spans, and flat wheel faces now
  respond too. Moving original light fields, one source-face discrepancy, and
  the owner's visual result remain unverified. See MCR-09 evidence.

- `mcr_race_viewer` composes the decoded RGB565 course and DAT vehicle in
  one native window, with A–G course and eight-model selection. A captured A1
  zero-angle vehicle and view now drive the mode-1 projection; all 198 body
  and wheel vertices reproduce the captured transformed coordinates. Other
  selections reuse that view as a diagnostic, not an observed race pose.
  The native race renderer now uses a partial reconstruction of the traced
  face path: signed face-group markers select a matrix for the
  `FUN_00413e40` normal-dot gate, then visible faces are painter-sorted by
  average projected depth. A source-marker bug found during visual review was
  corrected: body DAT faces use runtime group marker 0, while generated wheel
  faces use markers 1–4. The correction restores the body in the same driven
  20° frame where it had been culled. Cropped original and corrected native
  start/side images show two main tire discs, but body silhouette, scale,
  perspective, shading, shadow and edge detail visibly differ. The original
  side image was captured after a separate 40-second Up+Left input; no matching
  original heading or camera state was recorded. The native driven 360° circle
  leaves the A1 road and has no original comparison. At the native 45° and
  225° end-on poses, all four groups retain small owner-mask fragments even
  though the zoomed crops show no complete tire discs. This fixes one native
  body-culling bug; wheel visibility parity remains open. See
  [MCR-08 evidence](../analysis/evidence/MCR-08-RACE-SCENE.md).

- **MCR-10A physics & runtime findings:** Static x86 and isolated
  `process_vm_readv` telemetry established `+0x8b8 == 120` (`FUN_0041fc50` ->
  `FUN_00407ca0`, verified across 5,031 + 5,052 samples), the 8-model × 28-byte
  attribute table at `0x0046c8b0` (`FUN_0044edf0`) and `FUN_0044fc20` UI metric
  doubles (`include/mcr/simulation/vehicle_attributes.hpp`,
  `vehicle-attributes` test), the `FUN_004201b0` driver update order, the
  `+0x8b4` grip/slide flag (`1 = grip`, `0 = sliding`), `FUN_0040b460`
  skid-mark emission (`FUN_00424f80`/`FUN_00425010`), and Course A1 Row 2 vs
  Row 1 original-runtime telemetry (`analysis/scripts/analyze_mcr10_telemetry.py`).
  See [MCR-10 vehicle physics](../analysis/evidence/MCR-10-VEHICLE-PHYSICS.md),
  [MCR-10 course contact](../analysis/evidence/MCR-10-COURSE-CONTACT.md), and
  [MCR-10 runtime comparison](../analysis/evidence/MCR-10-RUNTIME-COMPARISON.md).

- `mcr_race_viewer --drive` now supports CLI and interactive selection across
  all 35 confirmed A–G courses (`--course 0-34`, `,`/`.`), all 8 vehicle model
  rows (`--model 0-7`, `0`–`7`), and all 13 variants (`--variant 0-12`, `[`/`]`
  or `PageUp`/`PageDown`), and reports recovered `OriginalVehicleAttributes`
  and `OriginalVehicleUiStats`. W/Up accelerates, S/Down brakes then reverses,
  A/Left and D/Right steer, R resets, and Escape exits. Portable deterministic
  simulation and tick-indexed replay remain in the MCR-09 provisional bicycle
  model pending MCR-10B replacement with `FUN_00408590`. See
  [MCR-09 evidence](../analysis/evidence/MCR-09-VEHICLE-DYNAMICS.md).

- The native SDL3/OpenGL vehicle viewer covers all 104 known vehicle
  resources. Vehicle fidelity boundaries are recorded in
  [COMPARISON.md](COMPARISON.md).
- `mcr_track_viewer` opens in the camera-aligned raster composed from DAT course
  tiles, using the observed camera for A1-A3 and a tile-coverage navigation
  start for other resources. Press `V` to open the inferred textured,
  low-angle terrain-following view, where the DAT course-face surface is
  visible by default; `G` switches to the higher survey preset. `--free-camera`
  starts in that survey, and `--low-view` starts low-angle.
  `M` toggles the face surface and `--no-mesh` starts 3D with the heightfield
  alone. Resources 0-34 map five in order per Liga. The native viewer stops at
  A1/G5 and does not expose unverified special-track
  candidates. The owner describes Moon as special campaign Liga H, reached
  only after deep progress; Moon is deferred from this A-G pass.
- Observed raster cameras are resource 0 `(5143,1925)`, resource 1
  `(5751,2261)`, and resource 2 `(5914,1463)`. Resources 3-34 start at a
  viewport selected from their own DAT map: the viewer chooses the viewport
  with the most referenced tile cells, breaking ties toward the map centroid.
  This navigation start is not claimed as an original game camera. Left-drag,
  arrow keys, WASD, Shift+arrows, and PageUp/PageDown pan the raster. Mouse-wheel
  and `+`/`-` zoom from 50%-400% around the viewport center; `R` restores the
  selected resource's observed camera or derived navigation start. `--raster-zoom`
  sets that zoom. `O` or `--overview` opens the full map using decoded RGB565
  tile pixels at the bounded 16/8/4/2/1-pixel-per-cell resolution, with empty
  references and unpopulated cells marked separately; a cyan outline marks the
  detail viewport and clicking a tile recenters it. This overview is a
  navigation aid, not an original display mode or a 3D reconstruction. In the
  detail raster, `B` or `--coverage-overlay` marks empty references magenta and
  unpopulated or off-grid cells gray while preserving valid tile pixels.
  Pressing `V` switches between raster and the selected 3D preset; low-angle
  is the default when entering 3D. `--free-camera` starts in survey. `G`
  toggles between survey and low-angle, while `--low-view` starts in
  low-angle. On each track, three color masks are tried to fit an affine map
  between indexed course-face XY and road pixels in the decoded tile
  image; all 35 current A-G fits pass F1 0.30. This is an inferred registration,
  not a recovered game UV transform. The coarse fit samples every fourth
  road-mask block and keeps full-point refinement; A1 remained byte-identical
  while one native launch completed 31.8% faster. With the tile texture on, a
  one-cell coverage mask makes empty/unpopulated cells and off-map areas slate
  blue on the 3D surfaces. Raster and source-grid diagnostics keep empty
  references magenta and unpopulated cells gray; the mini-map retains those
  markers. `T`
  off returns the elevation-color diagnostic. WASD moves across the heightfield, Q/E changes
  altitude, right-mouse movement turns the camera, and left-clicking a visible
  surface moves the camera above its nearest hit. While the DAT course-face
  surface is visible (the default), the picker considers both the heightfield
  and the diagnostic face surface;
  this does not establish the original face surface's draw role. This is a native
  viewer control, not original-game input behavior. Reset maps the raster
  viewport center through the fitted affine transform when available. Its
  heading follows a stable local direction from nearby visible DAT face
  triangles; when they do not define one, it falls back to the map-axis
  heuristic. This remains a viewer navigation aid, not an original camera
  pose. Coordinate axes start hidden
  and `X` toggles them. Switching back to the raster uses the inverse affine
  transform. Camera resets place the viewer above the sampled heightfield or
  the visible DAT face surface, whichever is higher. `G` or `--low-view`
  selects a 2.5-unit-clearance camera with a shallower pitch; low-angle WASD
  follows the rendered heightfield and visible DAT face surface while keeping
  that clearance. Q/E adjusts it.
  The source height grid now renders with four bilinear subdivisions per
  cell, so the navigable preview follows the recovered terrain-query surface
  more closely. This subdivision is a native-viewer choice, not an observed
  original draw detail.
  This remains an inferred navigation preset. The free-camera view also shows
  a live mini-map from decoded tile averages; its marker follows the camera
  through the existing inferred world-to-raster mapping, `N` toggles it, and
  clicking a populated cell with a valid heightfield projection moves the
  camera there; direct source-grid clicks can select any map cell. The marker
  disappears outside the populated map bounds. This is a navigation aid, not
  an original-game overlay. `--source-grid` opens a
  flat surface in direct DAT tile-grid coordinates, one world unit per map
  cell. `H` switches between that plane and the heightfield preview. `T`
  toggles decoded RGB565 source tiles; larger maps downsample each tile to stay
  within the 16M-pixel bound. The indexed DAT course faces are visible by
  default; `M` toggles them and `--no-mesh` starts with them hidden. When the
  face-to-road fit passes F1 0.30 and the source texture is available, the
  overlay samples the decoded tile texture; otherwise it remains the orange
  diagnostic mesh. This inferred native visualization does not establish the
  original road draw path, UVs, or material. Neither camera mode claims the
  original 3D transform. `K` opens a clickable 7-by-5 Liga A-G stage selector;
  `--stage-selector` starts with it open.
- At the observed A1 camera, the original/native background comparison now
  matches 294,400/294,400 RGB565 pixels after correcting cumulative prefix
  destinations. The observed A2 and A3 background targets also each match
  294,400/294,400 pixels. The background
  comparison excludes cars, HUD, and dynamic objects.
- A canonical-hash-checked Xvfb/Mesa sweep rendered all 35 confirmed resources
  and uploaded each source-tile texture. Maps exceeding full 16×16 resolution
  keep their tile imagery at a reduced per-cell resolution.
- Black-region metrics distinguish tile-covered black output, uncovered
  pixels, empty tile references, unpopulated map cells, and a viewport outside
  populated map bounds. All 35 A-G starting views currently have complete tile
  references (1,230/1,230 cells at the three observed cameras; 1,160/1,160 at
  the map-derived starts), with no unpopulated cells, empty references, or
  uncovered black pixels. Any black pixels in those views come from valid tile
  output. These coverage results do not establish original camera positions
  for resources 3-34. Rendering errors report row, column, and resource offset.
  The 3D preview uses actual height samples and decoded map textures. `M` now
  textures indexed DAT face records on all 35 A-G tracks through an inferred
  face-to-road registration. The original narrow road mask retains priority;
  two broader near-neutral masks recover the nine former fallbacks at F1
  0.370-0.502. The score remains an image-mask overlap, not an original UV
  match. Static scene objects and original materials are not yet rendered.
- The course tile path through `FUN_0044bd80` is partially implemented. A
  single A1 scene-boundary snapshot found one type-0 renderer matching the
  selected car and zero records in types 1-4; it provides no static scenery
  object to connect to the native 3D scene at that frame. The visible
  environment was already present before generic object submission. The
  original tile-to-world/camera transform remains unknown. The course face table is
  established on collision and spatial-query paths only. See the
  [course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).
- Normal CTest runs deterministic MCR-06 stage-matrix marker and manual-text
  preservation checks without replaying ignored historical reports. The prior
  click-to-DAT-261 timing relied on mutable file metadata; the retained logs
  contain no event timestamp, so those elapsed-time claims are not independently
  reproducible. The archived trace and other evidence remain intact.
- Portable DAT, vehicle, course, tile-pattern, and graphics-free render-data
  libraries remain separate from SDL and filesystem services. The isolated
  headless Wine/Xvfb runner remains available for authorized original-game
  observations.
- One bounded in-process-observation feasibility check found no Frida CLI or
  Python binding and no `i686-w64-mingw32-gcc` executable in PATH. GDB remains
  available as the existing instrumentation path for ad-hoc traps; in addition,
  a freestanding 32-bit `dinput.dll` QA shim compiled deterministically via
  Clang/LLVM (`i686-pc-windows-msvc`, `llvm-dlltool`, `lld-link /Brepro`) is now
  integrated behind `--qa-shim-config` on [run-mcr03-wine.sh](../analysis/scripts/run-mcr03-wine.sh)
  and orchestrated by [mcr_qa_harness.py](../analysis/scripts/mcr_qa_harness.py)
  with both `MCR-ORIGINAL-REPLAY 1 1` / `OriginalVehicleState` CSV (`MCR-10`)
  and `MCRTRACE,2,1` (`MCR-09`) support, fail-closed false-start detection, and
  interactive chunked play (see [QA-HARNESS.md](QA-HARNESS.md) and
  [QA harness evidence](../analysis/evidence/QA-DIFFERENTIAL-HARNESS.md)).

## Next implementation milestone

The MCR-09 follow-up is in Draft pending the owner's manual test on Arch Linux
with the Intel Iris Xe. The Release geometry-coherence fixture checks straight
acceleration, both turn directions, steering release, a sustained turn and
reset. The renderer regression alternates poses with shadow both disabled and
enabled. The canonical DAT test exercises the traced per-face normal gate and
average-depth painter at nine stationary headings from 0° through 360°; it
counts only wheel groups that own at least 40 logical pixels, and the 90° and
270° samples require one substantial group per axle. A separate 1,086-tick
native circle reaches 360.025° but leaves the A1 road. The old 20° three-group
result came from treating raw DAT byte +31 as a runtime marker; the corrected
marker restores the body, and the native sweep now has at most two substantial
wheel regions. At end-on 45° and 225°, each group still owns a few pixels;
the zoomed native crops show no complete tire discs, but no matched original
end-on image is available. The owner-mask heuristic does not establish
actual-game visibility. The original side capture follows a separate 40-second Up+Left
input and has no matching heading or camera sample. The cropped comparison
shows differences in body silhouette, scale, perspective, shading, shadow and
detail. No fixed-position original 360° capture exists. The A1 visibility mask
clips the wheels at one 80.08° off-road sample. A
Release A/B comparison measured
full-clear/direct-write means of 17.51/17.74 and 17.34/17.27 ms per frame in
Xvfb's virtual X11 window
at 640×460/1280×800, and 5.93/5.33 and 5.38/5.48 ms in Iris Xe offscreen
OpenGL. The virtual-window run uses llvmpipe and a 60 Hz fallback; neither path
measures the owner's physical display or keyboard response. Three bounded
original-runtime attempts returned no live driver or camera values; keep
movement coefficients explicitly inferred. The maximum-steer full-turn replay
is a wheel-visibility diagnostic and leaves the A1 road, so curve following
remains part of the owner's review. The owner should run the Release
build for 60–120 seconds and visually review tire visibility, both turns,
steering release, reverse, camera following, shadow attachment and reset before
recommending merge. MCR-10 owns ground contact, barriers, collision, lap and
race rules. MCR-08 remains complete for its static A1 scope; original per-face
lighting, visibility and full-frame parity remain open. See
[MCR-08 evidence](../analysis/evidence/MCR-08-RACE-SCENE.md#a1-course-visibility-and-ground-footprint-2026-11-11)
and [MCR-09 evidence](../analysis/evidence/MCR-09-VEHICLE-DYNAMICS.md).

## Open questions

- What original engine transform maps tile-map rows/columns to heightfield world
  X/Y? The viewer currently uses an image-to-face affine registration as an
  inferred visual placement.
- Which static scenery object has a traceable source resource, transform, and
  material/draw path suitable for the first native 3D addition?
- Do other camera positions, clip boundaries and tracks match the original
  background renderer?
- Which original camera states correspond to the map-derived starting views for
  resources 3-34?
- What are the original controlled driver's position/velocity units and the
  live values of `+0x8b8` and the other confirmed-width fields, and how do they
  map to the DAT raster camera?
- What original input-slot defaults, braking/reverse transition, steering
  response, wheel angles and moving-shadow rules should replace the current
  native approximations?

## Reproduce and validate

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py
build/dev/mcr_race_viewer
build/dev/mcr_race_viewer --drive --course 0 --model 2 --variant 8
build/dev/mcr_race_viewer --drive --record-trace /tmp/a1-drive.mcrtrace
build/dev/mcr_vehicle_replay /tmp/a1-drive.mcrtrace
cmake --preset release
cmake --build --preset release --target mcr_race_viewer mcr_vehicle_replay
build/release/mcr_race_viewer --drive --course 0 --model 2 --variant 8 \
  --size 640 460 --drive-diagnostics \
  --drive-diagnostic-trace /tmp/mcr09-iris-live.csv
build/release/mcr_race_viewer --drive --drive-replay \
  tests/fixtures/mcr09-drive-60s.mcrtrace --size 640 460 --drive-diagnostics
build/release/mcr_race_viewer --drive --drive-replay \
  tests/fixtures/mcr09-drive-coherence.mcrtrace --size 640 460 --drive-diagnostics
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=0 \
  build/release/mcr_race_viewer --drive --drive-live-replay \
  tests/fixtures/mcr09-drive-60s.mcrtrace --size 640 460 --drive-diagnostics
```

The race viewer uses the local DAT and pinned executable paths by default;
`--dat` and `--exe` override them. Keys `0`–`7` select vehicles,
comma/period select courses, `R` resets A1, and `P` toggles the inspection
orbit. See `--help` for the other diagnostic options.

Viewer controls and capture instructions are in
[MCR-07-TRACK-WORLD-VIEWER.md](MCR-07-TRACK-WORLD-VIEWER.md). Test categories
are documented in [CONTRIBUTING.md](../CONTRIBUTING.md#test-categories).
Asset-dependent tests clearly skip when local canonical files are unavailable.
For owner review, run the Release live-drive command for 60–120 seconds. Check
both turn directions on representative A1 curves, coasting, braking/reverse,
keyboard response, shadow attachment and reset. The exit summary reports
processed/capped time, catch-up drops, frame-clamped wall time, frame/render
latencies and rendering stages. The fixture replay is unpaced and is for
repeatable image/performance comparisons; `--drive-live-replay` instead applies
its tick-indexed inputs to the live 120 Hz scheduler and is still not a
keyboard/input responsiveness test.
In drive mode, the controls are W/Up, S/Down, A/Left, D/Right, R and Escape;
the optional trace is written when the drive window closes.

## Environment limits

- Keep original executables, extracted assets, and runtime captures in ignored
  local directories. Do not publish or commit them.
- Original-runtime experiments use the isolated headless runner only. A failed
  isolation smoke test is a stop; do not fall back to the host display.
- Run local builds and tests before committing, pushing, or opening PRs. Draft
  PR remote checks are skipped and do not count as verification.
- The canonical-asset protected workflow has no configured repository
  environment or self-hosted runner, as last checked on 2026-11-03. This is a
  repository-level observation, not a claim about external infrastructure.

## History and evidence

[FUNCTION_MAP.md](FUNCTION_MAP.md) tracks per-function status;
[COMPARISON.md](COMPARISON.md) defines fidelity claims;
[DEVIATIONS.md](DEVIATIONS.md) records intentional gaps. Dated MCR-07 runtime
traces and artifact hashes remain in the
[course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md) and
[track inventory](../analysis/evidence/MCR-07-TRACK-INVENTORY.md).
