---
title: "Historical architecture assessment"
summary: "Previous architecture assessment through MCR-12, including design alternatives and early platform observations."
category: architecture
status: historical
tags:
  - architecture
  - design
  - fidelity
---

# Historical architecture assessment

> Archived from the pre-refactor tree. Dates, commands, paths and plans
> below refer to different stages of the project. Use the
> [current handoff](HANDOFF.md) and [code map](ARCHITECTURE.md)
> for present behavior and next steps.

> **Current milestone state:** see [HANDOFF.md](HANDOFF.md). This document
> describes the code and evidence through the MCR-12 offline Fun sessions.
> Narrow subsystem comparisons are recorded in their evidence notes; they do
> not establish complete frame or whole-game parity.

This is the high-level architecture reference. It separates what the repository
builds today from proposed components, and links to the evidence rather than
repeating it. The repository contains portable DAT/content readers, all 11
native Fun-world payloads, vehicle and course render data, inferred vehicle
simulation, Time Trial and offline Fun session rules, PCM/audio mixing, and
native SDL3/OpenGL renderers. mcr_core contains an SDL-free frontend
navigation model for the observed English routes, including local Fun mode
selection. mini-car-racing plays the canonical intro, opens the native
frontend, and runs Time Trial or one-human offline Fun sessions in the same
process. This is a scoped playable expansion; Championship and network play,
original Fun runtime comparisons, and broad audiovisual parity remain open.

## Canonical reference

**Asphalt Duell** is the sole reference build for reconstruction and Linux
porting, pinned by these SHA-256 values:

- `AsphaltDuell.exe` `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

The project does not require comparison or compatibility with the eGames Mini
Car Racing edition. Their relationship is unverified; no cross-edition claims
may be inferred from Asphalt Duell findings. See
[ADR-0001](decisions/0001-ASPHALT-DUELL-REFERENCE.md).

```text
Application (src/app; present)
    +-- mini-car-racing        SDL3 English intro/frontend, Time Trial, and offline Fun sessions
    +-- mcr_vehicle_viewer     SDL3/OpenGL vehicle viewer (MCR_BUILD_VIEWER=ON)
    +-- mcr_track_viewer       SDL3/OpenGL course viewer (MCR_BUILD_VIEWER=ON)
    +-- mcr_race_viewer        diagnostic scene and provisional Time Trial drive/audio
    +-- mcr_vehicle_replay     deterministic text-trace replay CLI
    +-- analysis tools         mcr_datfile_catalog, mcr_vehicle_mesh_inspect

Portable frontend navigation (partial; mcr_core, no SDL/filesystem)
    +-- English mapped Main, driver, options, local multiplayer/Fun, Time Trial and Championship menu routes
    +-- Pause/restart/cancel/return effects for Time Trial and Fun; Championship race remains open

Portable simulation (present; mcr_vehicle_simulation, no SDL/OpenGL/filesystem)
    +-- VehicleState, fixed-step clock, inferred movement parameters
    +-- Tick-indexed input transitions and optional state checkpoints
    +-- TimeTrialSession and FunModeSession: countdown, scoring, limits and objective state

Game rules (partial)
    +-- TimeTrialSession: countdown, false start, checkpoints, damage, respawn and finish
    +-- FunModeSession: Deathmatch score/limit, Capture pickup/crossing, Keep pickup/periodic score
    +-- One human only; no combat or opponents, so normal Deathmatch scoring is unavailable
    +-- Objective QA fixture uses real contact/crossing code; it does not inject score events
    +-- Original Fun behavior, outcomes/ties, full collision/suspension and broad parity remain open

Content readers (present; mcr_core, no SDL or OpenGL)
    +-- DAT index reader and bounded catalog
    +-- Resource-139 and variable-step record-chain views
    +-- Vehicle model/variant lookup and bounded mode-payload view
    +-- Bounded MSD0 framing and native 320x168 intro frame decoder

Render data (present; mcr_vehicle_render_data, no SDL or OpenGL)
    +-- Vehicle mesh/material helpers, course height/triangle mesh, cameras
    +-- SceneState and bounded affine queue-projection helper (MCR-08)

Native renderers (present; mcr_native_renderer, mcr_native_track_renderer)
    +-- SDL3 window and context, OpenGL 3.3 Core programs and GPU objects
    +-- mcr_native_renderer can draw an RGB565 background raster behind a vehicle

Platform services (partial)
    +-- Portable PCM clip decoders and mixer; SDL3 backend used by race and frontend
    +-- SDL event/pacing loop and race-session integration are app-owned
    +-- Intro PCM and menu focus/activate sounds play; menu music and original audio parity remain open
```

The portable archive-index parser, resource-139 structural decoder,
variable-step record-chain view, vehicle model/variant lookup, mode-resource
payload view, partial course-world payload view, bounded MSD0 record parser
and intro frame decoder are the current content readers. Vehicle and course geometry
preparation are separate graphics-free render-data modules. The course parser
handles the height-field/triangle prefix only. The MSD0 decoder covers every
frame in pinned English entry 358, but its RGB565 output and SDL audio schedule
have not been proven pixel- or sample-identical to the original. Neither
reader claims complete resource semantics or original audiovisual parity.

## Implementation boundaries

Present in the repository (checked against `CMakeLists.txt`, `src/` and
`include/mcr/`):

| Area | Source locations | CMake target | Notes |
| --- | --- | --- | --- |
| Core | `include/mcr/core/`, `include/mcr/app/frontend_navigation.hpp`, `src/core/`, `src/app/frontend_navigation.cpp` | `mcr_core` | Version and bounded format readers plus an SDL-free navigation model for mapped English routes, including Fun mode selection. |
| Simulation | `include/mcr/simulation/`, `src/simulation/` | `mcr_vehicle_simulation` | Graphics-free inferred vehicle model, fixed-step clock, replay runner, Time Trial rules, and Fun session/score/limit/objective state. |
| Format readers | `include/mcr/formats/`, `src/formats/` | `mcr_core` | Platform-independent parsers; specifications are in `formats/` |
| Render data | `include/mcr/render/` and `src/render/`, excluding native renderer files | `mcr_vehicle_render_data` | No SDL or OpenGL. Includes camera math, vehicle helpers, course mesh preparation, and provisional scene state/queue projection. One reader opens the hash-checked executable for the wheel texture. |
| Native renderers | `native_renderer.*`, `native_track_renderer.*` | `mcr_native_renderer`, `mcr_native_track_renderer` | SDL 3.2 or newer and OpenGL; built only when `MCR_BUILD_VIEWER=ON` (default; `core` disables it). |
| Audio | `include/mcr/audio/`, `src/audio/`, `include/mcr/platform/sdl_audio_backend.hpp`, `src/platform/sdl_audio_backend.cpp` | `mcr_core`, `mcr_native_race_app`, `mini-car-racing` | Portable clip decoding/mixing plus SDL3 race/frontend audio; intro PCM and menu focus/activate effects play. Menu music and original output parity remain open. |
| Applications | `src/app/` | `mini-car-racing`, `mcr_vehicle_viewer`, `mcr_track_viewer`, `mcr_race_viewer`, `mcr_vehicle_replay` | `mini-car-racing` owns the English frontend and same-process Time Trial/Fun sessions; `mcr_vehicle_replay` needs no game assets or SDL. |
| Tools | `tools/`, `include/mcr/tools/` | `mcr_datfile_catalog`, `mcr_vehicle_mesh_inspect`, `mcr_vehicle_mesh_obj_export` (library) | Local-asset inspection and OBJ export |
| Tests | `tests/`, `analysis/scripts/` | CTest presets `dev` and `core` | Asset-dependent tests skip with code 77 when local files are absent |

Still proposed or incomplete:

1. Replace the current inferred vehicle parameters with original-supported
   movement behavior after same-run driver-state and control traces exist.
2. Complete the audio service boundary and recover verified DirectSound
   volume, event timing and output parity. The SDL3 backend now serves race and
   frontend audio; menu music, original gain and exact playback timing remain
   open. SDL3 input and presentation pacing remain app-owned.
3. A `src/content/` normalized content model with legacy-resource loading and
   mod resolution (see the [roadmap](ROADMAP.md), M4).

Tests should compare recovered functions with fixtures, golden traces or
captured original behavior, and keep unit tests separate from compatibility
tests.

## MCR-05 native vehicle viewer

MCR-05 added the viewer, and MCR-06 completed the vehicle-appearance pipeline it
uses. The viewer is a diagnostic inspection tool, not a playable port. Its
responsibilities are split across three layers:

- `mcr_vehicle_render_data` (portable) owns source-index validation,
  deterministic triangle and quad preparation, bounds normalization, catalog
  selection, camera math and byte-preserving material diagnostics. The MCR-06
  additions cover observed RGB565 and palette conversion, the picker vertex
  transform, the integer edge/span and UV walker, visibility-grid row-run
  expansion and wheel geometry. It has no SDL or OpenGL dependency. Its one file
  read is `load_pinned_wheel_texture`, which checks the executable SHA-256
  before using the wheel-cap region. The library is therefore not
  filesystem-free.
- `mcr_native_renderer` (SDL3 and OpenGL 3.3 Core) owns the window and context,
  OpenGL programs, vertex and index buffers, and the diagnostic palette and
  texture previews. Replacement scenes are uploaded before the prior GPU scene
  is released, and GPU objects are destroyed before the context.
- `mcr_vehicle_viewer` owns local DAT file I/O, resource selection, SDL event
  handling, metadata display and the optional 104-resource validation. The
  parser receives bounded spans and does not touch the filesystem.

Current scope: all 104 mapped resources (8 model rows × 13 variants) load,
prepare and draw. The viewer provides wireframe, solid, texture-atlas,
grayscale-index, raw-palette and wheel-pose diagnostics, plus an optional
integer scanline preview. It does not read live game memory and does not apply
course row masks. It has no frame-matched comparison with the original; every
row is `NOT_COMPARED`. Its diagnostic OpenGL shader does not establish the
original lighting, filtering or quad-coverage rules. Validation commands and
limits are in the [MCR-06 handoff](MCR-06-HANDOFF.md#build-and-reproduce) and
the [viewer guide](MCR-05-NATIVE-VEHICLE-VIEWER.md).

## MCR-07 native course viewer

The course viewer follows the same boundary: `mcr_core` owns the bounded
course payload decoder, `mcr_vehicle_render_data` prepares graphics-free
height-field and triangle vertices plus the partial course tile-map rasterizer,
`mcr_native_track_renderer` owns SDL3 and OpenGL 3.3 Core objects, and
`mcr_track_viewer` owns local DAT reads, resource selection, input, and camera
state. Its source data includes decoded course resources for the 50 static
selector-table candidates (0–39 and 41–50). Candidate-table membership does
not establish UI track selection. The raster
matches 294,400/294,400 pixels for one course-0 background state; its RGB565
masks are fixed to the captured mode. The diagnostic terrain ramp and triangle
color do not establish the original spatial geometry's visible role. See the
[course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md) and
[viewer guide](MCR-07-TRACK-WORLD-VIEWER.md).

## MCR-08 provisional race-scene composition

`mcr_race_viewer` combines the decoded course RGB565 raster and a selected DAT
vehicle in one window through `mcr_native_renderer`. `SceneState` keeps the
confirmed course and vehicle selection, viewport, render order, and optional
values for distinct pose/projection coordinate domains. Its background camera
field applies to the tile raster only. The viewer defaults to the observed A1
raster camera and DAT 261 (vehicle row 2, variant 8), with a mode-1 projection
based on captured queue, matrix and zero-angle wheel state. Other selections
reuse that view as a diagnostic; the inspection orbit remains available.

`project_affine_queue_point_bounded` is a graphics-free, bounded C++ model of
the affine and integer-output portion of `FUN_00423910` (RVA `0x23910`). It
requires caller-supplied matrix fields and models only finite conversions
within signed 32-bit range under its documented host precision and rounding
contract. A captured A1 queue point and view fields replay to the observed
output; the associated scene camera arguments place that point at viewport
center. The mode-1 projector replays all 198 captured body and wheel vertex
records and their observed bounds. The portable visibility decoder and run
builder feed A1 pixel treatment and the captured stationary ground quad into
the CPU race composition. Native face visibility, per-face lighting and
combined-frame parity remain incomplete. See the
[MCR-08 race-scene evidence](../analysis/evidence/MCR-08-RACE-SCENE.md) and
the [function map](FUNCTION_MAP.md).

## MCR-09 native A1 driving slice

`mcr_vehicle_simulation` owns the explicit plane-coordinate state, normalized
controls, analyst-selected parameters, 120 Hz fixed-step policy and deterministic
replay. It has no SDL, renderer or filesystem dependency. `mcr_vehicle_replay`
loads the text trace at the application boundary and runs it through the same
portable code. Replay format 2 adds monotonic reset events while keeping
version-1 traces readable. The original race loop's requested 120 Hz cadence is
observed; the native movement equations and units are not ports of the original
routine. The live clock accepts at most 250 ms and uses a finite 30-step catch-up
bound; larger stalls are reported as clamped wall time. `--drive-live-replay`
feeds tick-indexed fixture input through that same clock for repeatable timing
checks. A 60-second Iris Xe offscreen run processed all 7,200 steps without
drops or clamps; offscreen runs do not measure keyboard response or display
pacing.

`mcr_race_viewer --drive` owns SDL key mapping and presentation pacing. Its
scene callback converts the simulation plane into an inferred DAT raster camera,
scrolls only newly exposed RGB565 strips when possible, and reuses the per-course
tile lookup tables and decoded working colors across updates. It rebuilds the
dynamic A1 vehicle projection around the projected DAT axle midpoint, keeping
that anchor stable while the body turns. The shadow is recomputed from its
immutable captured quad using an inferred mode-1 matrix basis and
`A R(theta) A^-1`; it preserves the zero-pose MCR-08 footprint without
accumulating transforms. In the mode-1 compositor, every packed RGB565 slot is
rewritten on every frame, with zero for uncovered pixel pairs, because the
resolve scans the full buffer. The race compositor applies the traced signed
face-group matrix and normal-dot gate, then painter-sorts surviving body and
wheel faces by average projected depth. It does not use a per-pixel depth
buffer for race frames. The transform inputs, normal preparation, shading,
scanline details and dynamic rotated-pose behavior remain approximations; see
[MCR-09 comparison](COMPARISON.md#mcr-09-drivable-a1-simulation).
Same-sized background updates reuse the renderer texture. An opt-in profiler
reports CPU scanline stages, asynchronous GPU draw intervals, upload-call time
and swap time. Raster scale, fixed heading offset, wheel rounding and moving-shadow
projection remain approximations. llvmpipe window and Iris Xe offscreen
measurements are reported separately with their presentation limits. See the
[MCR-09 evidence](../analysis/evidence/MCR-09-VEHICLE-DYNAMICS.md).

## Confirmed constraints

These facts are observed in the pinned build or in a recorded isolated run.
Details, RVAs and run references are in the linked evidence.

- **Platform.** The game is a 32-bit x86 GUI PE. Its main executable imports
  DirectDraw, DirectInput and DirectSound, plus three DirectPlay ordinal imports
  whose use is not mapped. The DirectDraw path queries `IDirectDraw4`, creates
  640x480 surfaces, reads surface pixel masks and calls `Blt`, `BltFast` and
  `Flip` ([startup/platform map](../analysis/evidence/STARTUP-AND-PLATFORM.md)).
- **Race timing and controls.** The pinned `FUN_0041efe0` loop requests 120
  updates per second and refreshes configured controller slots every six
  ticks. DirectInput and the keyboard-state path reach `FUN_00447f50`, but the
  shipped key-to-slot defaults remain unknown. One isolated Win32 scan-code Up
  hold moved the A1 car and changed wheel spin; it did not calibrate numeric
  driver state. The native keyboard map and movement parameters are modern
  viewer choices ([MCR-09 evidence](../analysis/evidence/MCR-09-VEHICLE-DYNAMICS.md)).
- **Archive.** The `datfile.dat` index has 425 file-relative extents in the
  tested build. The portable index parser and a bounded, read-only catalog
  sample the extents without copying payload bytes into the repository
  ([datfile specification](../formats/DATFILE.md)).
- **Vehicle resources.** The per-driver lookup `FUN_0044ee10` (RVA `0x4ee10`)
  maps eight model indices and thirteen variants to DAT IDs 253–356. The
  selected ID is stored in each driver record and reaches the mode-payload
  parser, which mirrors the cursor sequence of `FUN_00417ae0` (RVA `0x17ae0`)
  as a bounded mode-0/mode-1 reader ([model/variant map](../formats/ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md),
  [payload format](../formats/ASPHALT-DUELL-MESH-PAYLOAD.md)). All 104 resources
  are parsed and displayed by the native viewer.
- **Names.** Rows 0 (`Micro`) and 1 (`Kleinwagen`) are verified from the static
  text table (IDs `0xb0` and `0xb1`). The MCR-06 evidence also tabulates labels
  for rows 2–7 from isolated picker captures ([MCR-06 evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md)).
  Their row association is inferred from the text table and the picker input
  sequence. Course resource IDs 0–2 are correlated with three observed race
  courses; names and broader track selection semantics remain unresolved.
- **Observed vehicle output.** In started-race samples, rows 0–7 select variant 8,
  and their live geometry matches the corresponding DAT geometry under
  row-specific translations. Mode-1 original surfaces match near-time
  screenshots within the stated tolerance. These are original-buffer samples,
  not frame-locked tests of the viewer ([COMPARISON baseline](COMPARISON.md#current-baseline-mcr-06-fidelity-boundary)).
- **Mode-1 wheels and cap texture.** The mode-1 loader generates four wheel
  groups (64 vertices, 52 faces). The wheel cap uses an executable-owned indexed
  texture at file offset 397432, which the viewer reads only after an
  executable hash check. Live wheel-angle values are not sampled
  ([MCR-06 handoff](MCR-06-HANDOFF.md)).
- **Entry 139.** Resource 139 has a 16-by-32-row packed-color consumer and a
  bounded C++ structure decoder. It converts 5:6:5 source values for the
  selected display format, but its exact resource role remains unknown
  ([resource-139 evidence](../analysis/evidence/RESOURCE-139.md)).
- **Record chain.** `FUN_0043fd70` (RVA `0x3fd70`) rewrites `count` slots at
  `+0x08`, then walks records from `+0x08 + count * 4` using the dword at each
  record's `+0x0c`. A bounded C++ view validates the chain for 28 local
  resources without converting slots into process pointers. The semantic role
  of the resources and the meaning of the step field remain unknown.
- **Priority resources.** Priority-A resources 218–252 flow through
  mode-specific consumers and coordinate/color transforms. Priority-B resources
  158–189 and 120–124 are loaded through descriptor and surface operations; an
  interface or setup role is an inference. Track, checkpoint, collision and
  vehicle-physics records remain unknown.
- **Mode consumer records.** The mode consumers receive a stack descriptor
  around an 864-byte copy of eight 108-byte records from object offset
  `+0x33a0`. Their initialization, selected-ID population, reset, construction
  and bulk-update writers are identified. Their exact DAT origin and gameplay
  role are unresolved ([MCR-03 trace](../analysis/evidence/MCR-03-RECORD-LINEAGE.md)).
- **Launcher.** The disc autorun names `StartUp.exe`, which calls
  `CreateProcessA` for `AsphaltDuell.exe`. The launcher and the game are
  separate executables.
- **Direct3D.** The Direct3D IID constants are present, but no xrefs, imports or
  observed interface calls use them (see [open decisions](#alternatives-and-open-decisions)).
- **Unknowns.** No runtime timing, fixed-step behavior, physics precision, track
  schema or complete frame-render operation order is known.

## Recommended design

- Keep format parsing in `include/mcr/formats` and `src/formats`:
  platform-independent code with fixed-width types, bounded arithmetic and
  caller-owned I/O. Pass the index and payload spans and the archive size
  explicitly, and preserve unknown fields.
- Preserve an interface between game logic and platform services. SDL3 is
  integrated only for the viewer's window, input and events (`mcr_native_renderer`
  and `mcr_vehicle_viewer`). Audio, game timing and game-state services remain
  proposed.
- Keep rendering behind `mcr_native_renderer`; the render-data library stays free
  of SDL and OpenGL. OpenGL 3.3 Core is selected for the viewer after the
  DirectDraw/Direct3D audit ([ADR-0002](decisions/0002-NATIVE-VEHICLE-RENDERER.md)).
  This choice does not assert that OpenGL matches the original renderer.
- Normalize resources after local decoding. Keep the original numeric archive
  ID as source metadata, and assign human-readable track and car identities only
  after their payloads are identified.
- Treat deterministic simulation as a goal for the reconstruction, not as an
  observed property of the original. Recover time and update order before
  fixing a compatibility timestep.
- Keep original assets local. The viewer reads a local `datfile.dat` and the
  hash-checked executable region at run time. Extracted assets are not
  committed, and a future import or conversion tool should not require
  proprietary bytes in source or CI.

## Alternatives and open decisions

- **Direct3D use is not confirmed.** The executable has dormant, unreferenced
  Direct3D IID constants but no Direct3D import, string or observed interface
  call. This does not rule out dynamically constructed GUIDs. DirectDraw surface
  operations are confirmed, but the frame path that uses them is only partly
  mapped ([startup/platform map](../analysis/evidence/STARTUP-AND-PLATFORM.md)).
- **Asset loading.** The viewer reads vehicle resources directly from a local
  `datfile.dat`; no conversion stage exists for them. The viewer does not check
  the DAT hash; the canonical hash checks run in the asset tests and validation
  scripts. Whether other content (tracks, menus, audio) can be loaded directly
  or needs a local-only conversion is still undecided ([roadmap](ROADMAP.md), M1).
  One RIFF/WAVE entry (ID 366) is signature-validated, but its role is not
  linked to a consumer ([DATFILE reader](../analysis/evidence/DATFILE-READER.md)).
- **Track and course data.** Track, checkpoint and collision data are
  unresolved. For the three tested courses, runtime owner field `+0x414b0`
  selects DAT resources 0, 1 and 2, and the live visibility grids byte-match
  them. The meaning of the row codes, including whether they change drawn
  pixels, is unresolved. The viewer does not apply the row masks (`NOT_APPLIED`)
  ([visibility map](../formats/ASPHALT-DUELL-VISIBILITY-MAP.md)).
- **Audio.** Original DirectSound setup (`FUN_00442b50`) and an
  archive-to-buffer path (`FUN_00442d00`, `FUN_00442e50`) are observed.
  Portable PCM decoding/mixing and an SDL3 backend now deliver a mapped subset
  of race sounds plus intro PCM and menu focus/activate effects. The gain is
  provisional, broader event/output timing needs comparison, and menu music is
  not integrated; see [race-audio evidence](../analysis/evidence/MCR-11-2-RACE-AUDIO.md)
  and [frontend evidence](../analysis/evidence/FRONTEND-INVESTIGATION.md).
- **Frame loop and timing.** `FUN_0041efe0` is the active race loop and requests
  a 120 Hz update target. Native `FixedStepClock` uses that target with an
  eight-step per-frame bound and discards excess whole steps after stalls; that
  drop policy is a responsiveness choice, not observed game behavior.
- **Frame-matched comparison.** Bounded frame-matched comparisons exist for
  documented MCR-10/MCR-11 subsystems, including the MCR-11.1 HUD and MCR-11.2
  spark. They do not establish whole-frame or whole-game parity; see
  [comparison status](COMPARISON.md).
- **Vehicle simulation.** The native A1 model supports acceleration, coasting,
  braking/reverse and steering, but its coefficients and coordinate conversion
  are inferred. Driver state units, braking/steering formulas, collisions and
  track boundaries remain unresolved.
- **Scope.** The native entrypoint has an English intro/menu lifecycle and a
  mapped frontend with same-process Time Trial and offline Fun integration.
  Profile persistence, Championship race simulation, network multiplayer,
  original Fun runtime behavior, full collision/race rules and broad
  audiovisual parity remain open. This is a scoped research reconstruction,
  not a full port.

## Next design gate

The MCR-09 native driving slice and the partial MCR-11.2 race-audio integration
are in place. The active M2 goal adds the original intro/frontend and connects
it to the Time Trial lifecycle. Its current state and unresolved edges are
tracked in the [frontend UML map](FRONTEND-STATE-GRAPH.md). The remaining design
gates are:

1. **Complete the frontend goal.** Recover each reachable route, control,
   profile gate and sound event from the pinned original, then implement and
   compare the intro/frontend and same-process race entry/exit. Keep the
   English language selected through the pinned launcher and observed order.
2. **Calibrate vehicle behavior.** Capture controlled same-run driver state,
   camera and input samples for coasting, braking/reverse and steering. Replace
   inferred constants only when the traces support the conversion and formula.
3. **Complete the DirectDraw frame path.** Attribute the observed
   DirectDraw/root pixel to its exact presentation source. Map the clipping,
   palette and lock behavior beyond the traced vehicle and picker submissions,
   characterize other display formats, and continue searching for constructed
   or indirect Direct3D interfaces ([MCR-06 remaining work](MCR-06-HANDOFF.md#remaining-work-for-a-later-milestone), item 4).
4. **Frame-matched viewer comparison.** Capture the A1 tile camera, type-0
   source, view matrix and projected output in one frame before judging vehicle
   placement or projection. Then compare viewer output with frame-matched
   original pixels, including lighting and quad coverage. Resolve course
   row-mask and flag semantics, picker vertex-buffer lifecycle and live
   wheel-angle sampling ([MCR-06 remaining work](MCR-06-HANDOFF.md#remaining-work-for-a-later-milestone),
   items 1–3 and 5; [MCR-08 evidence](../analysis/evidence/MCR-08-RACE-SCENE.md)).
5. **Broader gameplay systems.** Extend beyond the partial vehicle, barrier,
   checkpoint and finish rules already present; recover remaining course and
   collision behavior before adding opponents or campaign/multiplayer rules.

## Fidelity policy

Recovered logic and modern interfaces should be separated. Name functions and
fields conservatively, and use `unknown_...` where identity is uncertain. For
every algorithm, state the original source RVA, input and output observations,
test vectors, and any intended difference from the original. Do not silently
"improve" game rules during the parity stage.

Fidelity levels, status words and tolerances are defined in
[COMPARISON.md](COMPARISON.md), and the current boundary is in its
[MCR-06 baseline](COMPARISON.md#current-baseline-mcr-06-fidelity-boundary).
Intentional differences are recorded in [DEVIATIONS.md](DEVIATIONS.md), and
per-function status is in [FUNCTION_MAP.md](FUNCTION_MAP.md). A `PASS` in a
pipeline report means that a stage ran; it is not proof of original-renderer
parity.
