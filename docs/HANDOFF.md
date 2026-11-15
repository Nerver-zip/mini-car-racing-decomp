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

Last updated **2026-11-14** during **MCR-10 (Original vehicle physics, course contact, drifting, skid marks, and per-model shadows)**.

## Canonical reference

Asphalt Duell only, hash-pinned:

- `AsphaltDuell.exe` SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

eGames Mini Car Racing remains out of scope
([ADR-0001](decisions/0001-ASPHALT-DUELL-REFERENCE.md)).

## Current state

- **MCR-10 barrier collision & scenery occlusion fidelity:**
  - Barrier collision in `CourseCollisionWorld::resolve_barrier_collision` (`src/simulation/original_physics.cpp`) now reconstructs canonical `FUN_00409650`: transforms the vehicle into an oriented bounding ellipse (1.5 longitudinal aspect stretch along forward heading `(fy, fx)`), evaluates candidate barrier edges (`neighbor < 0`), accumulates inward unit normal vectors, restores world-space normal, performs composite penetration correction, evaluates speed-dependent restitution `0.99 + 0.5 * clamp(vn / speed, -1.0, 0.0)`, damps tangential velocity, and resets grip state to drift (`+0x8b4 = 0`, `+0x8b0 = 1`).
  - Vehicle scenery occlusion in `native_race_viewer.cpp` decodes the visibility grid across all 35 Liga courses (removing the A1-only restriction). Viewport bounds passed to `build_native_visibility_runs` are converted to 640-pixel screen coordinates (`bounds.x_origin * 2` matching `course.camera[0]`), restoring scenery and bridge occlusion runs.
  - Layer codes from `FUN_004137a0` and `FUN_00413a10` are ported: vehicle visibility uses `surface_material == 0 ? 0x6 : 0x4` and ground shadow uses `surface_material == 0 ? 0x7 : 0x5`.
  - Ground shadows now render across all 35 courses and 8 vehicle models in `native_race_viewer.cpp` (`refresh_race_projection` and `update_original_scene`) while preserving the canonical A1 stationary quad regression. `native_renderer.cpp:1332` scanline coordinates verified: `x` operates in 1280-pixel intermediate space correctly aligning with `run.right_x * 2`.
  - Subtle drifting wheel effect reconstructed from `FUN_0040bb80` (`0x40bba3`) and `0x423fe5`: visual steering angle is quantized to 8-bit angular units divided by `1.3 * pi`, then reconstructed with `2*pi/256`, producing the canonical `2.0 / 1.3 = 1.538x` front-wheel steer amplification during cornering and drift.
  - Model-derived wheelbase recovered from `FUN_00408590` at VA `0x408b39` (`field_7d0 - field_7cc`): populated from DAT mesh contact anchors (`OriginalVehicleContactAnchors::wheelbase`) and used by bicycle-model yaw integration. Together with Quick Race default upgrade levels `(0, 0)`, this achieves 100% grip agreement (0 slide samples) and reduces heading RMSE to `0.0386` rad on `flash2_row0_left_turn`.

- **MCR-10 native driving path:** `mcr_race_viewer --drive` advances one `OriginalVehicleState`; reset, sampled input, telemetry, v1 replay checkpoints, scene updates and rendering use that state. Original/native driving parity and the 35-course start-slot rule remain unresolved. Static x86 tracing recovers the patterned, clipped skid line, 5,000-record pool, randomized per-record lifetime, `0x2104` RGB565 color, and 1,200-tick fade. The viewer now ingests emitted lines after each fixed step and composites individual 2×2 records with that lifetime/fade behavior; focused native tests pass. Static contact tracing and the active native drive path now derive four model-specific anchors from DAT bounds/header fields, apply `Rz(yaw)*Ry(-pitch)*Rx(roll)`, the `0.7` scale, and origin translation. `FUN_004083f0` uses their XY bounds for ground candidates; `FUN_0040b460` consumes them for skid endpoints; `FUN_0040a0a0` still samples terrain at driver center. The barrier broadphase remains center-radius based. Native pitch/roll evolution has not been behaviorally compared with original driver fields `+0x780/+0x788`; the slope-azimuth mapping remains unresolved. Focused tests cover fixture geometry, active-step use, replay playback with environment-supplied geometry, and all 104 model resources. The native C2 center-contact invariants pass on all 600 steps. Four per-wheel ground heights and original anchor/wheel visual parity remain unverified. Static skid tracing now establishes the zero initial phase: `FUN_00407ce0` clears all four driver bytes `+0xb31..+0xb34`, and native rendering starts each wheel at zero. The clipped-sample phase mismatch is also fixed; phase changes only for in-range samples. The renderer LCG begins at zero but omits other shared-RNG callers. The replay-visible line-history pool remains a private-stream, 5,000-line, 2,400-tick buffer; a drainable per-step event queue feeds rendering before history replacement and stays outside v1 replay digests. The line-walk, phase, mask and persistence helpers pass bounded static-contract checks; the renderer’s private RNG is a known **FAIL** for the original shared-stream contract, while original/native skid visual parity remains **UNVERIFIED**. The owner reports that the car no longer appears to levitate and skidding has improved but still differs from the original; this is unmeasured manual feedback and does not change those fidelity gates. The live row table, backing surface and wheel-contact geometry remain unresolved. Fresh native-only A1 countersteer images were recaptured from the current viewer code at exact ticks 30 and 240 (an additional tick-280 request arrived at actual tick 300, after the first collision at 289, so it was excluded). Telemetry records first skid emission at tick 214 and 108 accumulated segments at 240. The diagnostic trace is tracked at `analysis/evidence/MCR-10-PR-COUNTERSTEER.mcrtrace`; these images do not compare the original renderer. The canonical A1 stationary shadow footprint remains preserved; turning and other-model shadows are unverified. See the [MCR-10 QA matrix](../analysis/evidence/MCR-10-QA-MATRIX.md), [vehicle physics](../analysis/evidence/MCR-10-VEHICLE-PHYSICS.md), [course contact](../analysis/evidence/MCR-10-COURSE-CONTACT.md), and [runtime comparison](../analysis/evidence/MCR-10-RUNTIME-COMPARISON.md).

- **Start-grid update (static only):** Fresh standard setup seeds driver row 0 with `+0x795=0`; its first `FUN_00408470` pass activates through `FUN_0040ab00`, which clears the reset's `+0x738=1.0` planar velocity before `FUN_00408590`. The helper can rewrite XYZ only through a conditional `+0xb64` branch, whose pre-update value remains unknown. This refines the first-update hypothesis but does not explain the C2 tick-5 slot-1 fit or establish the all-course slot rule. See the [start-grid evidence](../analysis/evidence/MCR-10-START-GRID-QA.md).

- The final MCR-09 shadow follow-up on Draft PR #12 derives an estimated
  ground-plane axle from the captured source quad and DAT axle, retaining the
  stationary quad while preventing its height/view displacement from rotating
  around the wheel-height anchor. Static x86 establishes source XY bounds and
  projection/placement, including the `+0x118` correction arithmetic from
  renderer `+0x2bc` and `+0x11c`; the fields' physical mapping and moving-pose
  parity remain unresolved. The native-only before/after replay is under ignored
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
  The telemetry analyzer now reports observed control-change brackets: the
  retained streams skip at least one tick in 25.5–34.1% of adjacent samples,
  and the nominal Row 2/Row 1 turn transitions differ. Their native RMSE
  launch/full-trace comparisons remain exploratory because applied six-tick
  inputs are not established. A telemetry-seeded diagnostic now finds close
  short-horizon straight-throttle position/speed agreement, but its seeded
  Up+Left window has 0% grip agreement (22/22 samples: original grip, native
  slide) and `0.2873` rad heading RMSE. Missing recovery/attitude/face state and
  asynchronous input observations leave the cause unresolved; steering and
  grip fidelity remain unverified. See [MCR-10 vehicle physics](../analysis/evidence/MCR-10-VEHICLE-PHYSICS.md),
  [MCR-10 course contact](../analysis/evidence/MCR-10-COURSE-CONTACT.md), and
  [MCR-10 runtime comparison](../analysis/evidence/MCR-10-RUNTIME-COMPARISON.md).

- **MCR-10 start-grid and camera investigation:** The portable course payload
  parser decodes eight XYZ/yaw start slots. Static x86 tracing of the pinned
  EXE shows fresh standard setup assigning descriptor slots `[0..7]`, passing
  them through `FUN_00421f10`, and seeding driver row `i` from slot `i` in
  `FUN_0041fce0` when that map reaches the call unchanged. A new call-boundary
  trace confirms no post-copy mutation on the mode-1/5/6 route. The pre-copy
  `FUN_0041eca0` body has no direct map write, but callee aliases remain
  unverified. C2's pre-copy map and seed-time player row remain uncaptured. Seeding is followed by the
  model-bound correction in `FUN_0040d440`.
  The native drive initializer currently uses slot 1 on all courses and the
  selected model payload's header-derived recenter and `+0x80c` correction.
  C2 tick-5 input-eligible driver0 numerically matches slot 1 plus correction,
  but tick 5 is after initialization. Static tracing found a standard setup
  default of `[0..7]` and a coordinator state-2 path that restores the map from
  a mutable profile record selected by `+0x33a4`; its eight slot values are at
  record `+0x2c0..+0x2dc`. The available ignored-prefix
  `AsphaltDuell.ini` has all eight persisted maps set to zero, which also maps
  row 0 to slot 0. A read-only follow-up traced the branch source: `FUN_00418da0`
  copies the setup buffer dword at `+0x14` to selector `+0x3034` (VA
  `0x418e40–0x418e43`), unless setup byte `+0x18` forces value 5; value 2 in
  `FUN_00419000` takes the profile path. Its sole resolved direct caller
  initializes those stack fields to `+0x14=1`, `+0x18=0`, then conditionally
  invokes `FUN_00450260` before the selector call. Static argument tracing shows
  that helper receives the setup pointer as its second argument but does not
  dereference or forward it; it loads resource `0x99` into the first, heap
  buffer argument. `FUN_00419000` then passes selector `+0x3034` to
  `FUN_0042e2b0`, which reads the mode but retains/forwards the pointer into UI
  helper state; it shows no direct store through that pointer, while indirect
  callback effects remain unverified. The resolved caller's setup value
  predicts the standard `[0..7]` map absent those effects, but the C2 capture
  lacks the setup buffer, runtime branch value, and pre-copy descriptor. Its
  tick-5 input-eligible driver0 pose matches slot 1, leaving the mapping from
  that driver to the setup row unexplained. A follow-up traced the post-setup
  coordinator remap through `FUN_004231b0`: it rebuilds `+0x4148c` from
  participant arrays and flags before `FUN_0041b1c0` copies that map to
  `+0x335c` and remaps `+0x337c`. `FUN_00444d30` reads the retained map for UI
  labels, with no write-through found in that body. C2 captures the post-setup
  input map/flags at tick 5 (one participant maps to driver0), but not the
  source participant arrays or pre-seed descriptor. `FUN_004201b0` runs update
  paths that can write driver X/Y before tick 5; no evidence shows that they
  caused the slot-space difference. This still does not identify the original
  start slot. Static reset evidence shows driver velocity `+0x738=1.0`, `+0x740=0.0`, and transient `+0x870/+0x874/+0xa54=0` before the DAT position seed; `+0x970=-1` leaves one separate impulse path unarmed unless changed later. Ordinary first-update movement remains possible, so the retained C2 tick-5/6 pose does not isolate its seed position. The native all-course slot-1 rule remains
  an unverified extrapolation and is a blocking P0 acceptance failure until
  the original player-row/slot rule and every course start are established. A
  read-only callback-boundary trace resolved the pre-setup vtables in
  `FUN_00419580` to UI/dialog handlers. Their analyzed bodies show no direct
  write to `+0x337c` or the copied descriptor. The discovered `WM 0x465`
  dispatch now resolves to WndProc RVA `0x26050`; its inspected direct stores
  target `+0xc3b0`, `+0xc5cc`, `+0x11a4`, and `+0xcb38`, not `+0x337c` or
  `+0x335c`, and it dispatches paint/redraw handling. Direct `WM_PAINT`
  targets at selector vtable slots `+0x2c/+0x90` are resolved for both
  pre-copy vtables and show no direct map/descriptor store. The `+0x3c` child
  calls from `0x405380` are on controls from the `CourseSelect` dialog resource
  `0x7a`; `0x405970` handles control `0x451`, while other controls fall through
  to `0x447590`. Navigation buttons dispatch through vtable `+0x64` to
  `0x404f70`, which updates the course-selection UI. `0x447590` calls vtable
  slot `+0xb4` at `0x44769a`; the pinned table word at `0x45cbf0` points to
  `0x447a40`, a UI child/bounds helper. The adjacent `+0xb8` word points to
  thunk `0x447a30` -> `0x427120`, but the pre-copy modal pumps are the separate
  direct calls at `0x4199b3` and `0x419a28`. Its `0x447a40` callback's direct
  callees resolve to DirectDraw locking, 16-bit surface compositing, integer
  conversion, and unlock; this path does not write the start-map fields.
  A message callback also enqueues and compacts at most 100 fixed-size records
  under coordinator `+0x1274`. A read-only static trace now follows that queue
  to the DirectSound manager at `+0xad3c` and its active buffer records; the six
  and seventeen computed calls in `FUN_00443050` and `FUN_00443170` dispatch
  through those `IDirectSoundBuffer*` receivers. The `CreateSoundBuffer` and
  `DuplicateSoundBuffer` method names are inferred from the x86 vtable calls
  and DirectSound ABI. This closes that specific queue path as a selector-child
  alias candidate. The inspected `+0x3c` paths for CourseSelect controls
  `0x451`, `0x520`, `0x521`, and `0x57a` show no direct map write. The latest
  WndProc pass corrects the `0x426216` case to `WM_DESTROY` (`uMsg=2`);
  `WM_CREATE` falls through to `DefWindowProcA`. For the two modal vtables,
  checked `0x465/0x467/0x469` branches dispatch paint, scan selector pointers,
  or redraw UI, with no direct start-map write. Direct bodies of the destroy helpers and selected callback targets
  contain no map/descriptor write; indirect release/child-control effects,
  other control IDs and global aliases remain open. The participant helper `FUN_0041b4a0` is
  also resolved: its complete body writes participant configuration and
  `+0x3000` output-count state, not the start map or display descriptor.
  The setup-stage indirect call at VA `0x41e0c3` now resolves through
  coordinator subobject `+0x29278` to `FUN_0042cce0`, whose nested `+0x24`
  target `FUN_00427de0` loads a dialog resource. No direct tracked driver-field
  store is identified, but `FUN_004297d0` passes the pointer from `+0x16c8` to
  `ReadFile` as a destination when resource `0x99` is present. Static x86 now
  traces this pointer to `align_up(B+0x2e000,4)`, where `B` is loaded from
  coordinator `+0x16c0`; the producer and extent of `B` remain unknown, so
  overlap with driver state is unresolved. This conditional write path is not
  confirmed to execute in C2. See the
  [setup callback evidence](../analysis/evidence/MCR-10-START-GRID-QA.md).
  `FUN_00421f10` is called directly after the snapshot without an intervening
  indirect call. Its slot sidecar is indexed by driver row; it separately
  builds the participant-to-driver map, which `FUN_0041fce0` does not use to
  select a start slot. The tick-5 participant map reports participant 0 to
  driver0, but does not establish the seed-time row. Conditional on C2 taking
  the resolved mode-1/5/6 path with the standard `[0..7]` map unchanged,
  driver row0 uses slot0; no extra `+1` is applied. C2's actual selector path
  and pre-copy map remain uncaptured. A separate state-2 profile branch exists,
  but the captures do not show that it ran. The known `+0x335c`
  display-pointer path is later and contains no identified write-through. The
  copied descriptor and immediate post-seed driver pose remain uncaptured, so
  the C2 tick-5 slot-1 numeric fit and original player-row/slot rule are still
  unexplained. The DAT
  matrix checks 280 raw slots and 29,120 course/slot/vehicle-variant corrected
  poses on road-profile faces with zero measured Z error; it does not validate
  original player-row selection or contact state. The native C2 capture shows
  the car on the asphalt using the reconstructed camera path. A bounded,
  asynchronous original/native C2 comparison is pixel-identical across
  148,800 background pixels (50.54% of the viewport); dynamic vehicle/HUD and
  full-frame parity remain unverified. C2 camera samples reproduce raster
  origin `(5454,3444)`, while the `+0x750` to `OriginalVehicleState.forward`
  mapping remains inferred. An offline saved-pose audit finds corrected
  slot-1 numeric candidates in A1 (tick 0, model rows 0–2), A5 (tick 1), and
  C2 (tick 5). The A1 correction extent is invariant across all 13 pinned
  variants for each captured model row; row 2 likewise covers the A5 candidate.
  Original variants were not recorded, and C2 records the original `+0x80c`
  correction. The copied descriptor remains uncaptured, so these matches do
  not establish original slot selection or the all-course rule. The ignored
  all-variant report is
  `analysis/raw/mcr10-start-grid/saved-start-slot-variant-envelope-audit-20261114.json`.
  The C2 route was scheduled through the Zeitfahren menu click, but its
  archived JSON records no mode selector or pre-copy slot descriptor. A GDB
  seed-boundary trace is prepared and has not been run under the existing
  no-Wine restriction. One isolated C2 Zeitfahren run with explicit owner
  authorization is the next step to resolve the copied map and seed-time pose.
  See
  [start-grid data](../analysis/evidence/MCR-10-START-GRID-DATA.md),
  [start-grid QA](../analysis/evidence/MCR-10-START-GRID-QA.md), and
  [camera evidence](../analysis/evidence/MCR-10-ORIGINAL-CAMERA.md).

- `mcr_race_viewer --drive` now supports CLI and interactive selection across
  all 35 confirmed A–G courses (`--course 0-34`, `,`/`.`), all 8 vehicle model
  rows (`--model 0-7`, `0`–`7`), and all 13 variants (`--variant 0-12`, `[`/`]`
  or `PageUp`/`PageDown`), and reports recovered `OriginalVehicleAttributes`
  and `OriginalVehicleUiStats`. W/Up accelerates, S/Down brakes then reverses,
  A/Left and D/Right steer, R resets, and Escape exits. `--drive` uses the
  original-state v1 replay path; focused tests cover native determinism for
  reset, collision, grip/skids and contact/landing. `--legacy-drive` explicitly
  retains the v2 path, whose verified `VehicleState` still differs from the
  `OriginalVehicleState` used by its visual callback (**FAIL** for replay/view
  consistency). The active replay checks do not establish original-game
  physics parity. See [MCR-09 evidence](../analysis/evidence/MCR-09-VEHICLE-DYNAMICS.md)
  and the [MCR-10 QA matrix](../analysis/evidence/MCR-10-QA-MATRIX.md).

- **Full local verification (2026-11-14):** The `dev` and `core` presets both
  configured successfully; their builds were up to date (`ninja: no work to
  do`). CTest passed 41/41 dev tests in 64.87 seconds and 37/37 core tests in
  28.42 seconds. The focused capture-helper suite passed 5/5, and
  `analysis/scripts/check_docs.py` passed. These runs include native renderer
  and local-asset checks, but do not establish original-game parity. No Wine
  run occurred. See the [QA matrix](../analysis/evidence/MCR-10-QA-MATRIX.md)
  for command details and fidelity limits.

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
- How are per-wheel skid pattern bytes initialized and carried across line
  calls, and which live span table, backing buffer, colors, randomized lifetime
  and fade rules govern the original skid compositor?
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
build/dev/mcr_race_viewer --drive --record-original-trace /tmp/a1-original-drive.mcrtrace
build/dev/mcr_race_viewer --drive --original-drive-replay /tmp/a1-original-drive.mcrtrace
build/dev/mcr_race_viewer --drive --original-drive-live-replay /tmp/a1-original-drive.mcrtrace
build/dev/mcr_race_viewer --legacy-drive --legacy-record-trace /tmp/a1-legacy-drive.mcrtrace
build/dev/mcr_race_viewer --legacy-drive --legacy-drive-replay /tmp/a1-legacy-drive.mcrtrace
cmake --preset release
cmake --build --preset release --target mcr_race_viewer
build/release/mcr_race_viewer --drive --course 0 --model 2 --variant 8 \
  --record-original-trace /tmp/a1-release-original.mcrtrace \
  --drive-diagnostics --drive-diagnostic-trace /tmp/mcr10-original-live.csv
build/release/mcr_race_viewer --drive --original-drive-replay \
  /tmp/a1-release-original.mcrtrace --drive-diagnostics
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
