---
title: "Single-Player Race Path Map"
summary: "End-to-end map of the reconstructed single-player race execution path: original routines and call order, native entry points, verification evidence, unresolved branches and intentional deviations for each stage."
category: tracking
status: current
tags:
  - race-path
  - call-graph
  - physics
  - rendering
  - verification
---

# Single-player race path map

This map traces the already reconstructed single-player path from process
startup through race setup, input, per-tick physics, contact/collision, camera,
scene composition, HUD and audio. It is deliberately narrower than the
[executable inventory](EXECUTABLE-INVENTORY.md): menus, multiplayer, AI and
alternate game modes are not exhaustively reverse-engineered here.

The **61 functions** listed across nine stages are a curated denominator for
gameplay-path coverage. They are not the whole game and not every function that
executes during a race. The separate race-path coverage result is 35 of 61
verified for the stated scopes: 32 direct (bounded or runtime observational), 3
indirect-only, 0 strong whole-routine equivalence, and 2 with a recorded known
divergence (outside the verified set). See
[PRESERVATION-AUDIT.md](PRESERVATION-AUDIT.md) for the dimension definitions.

## Observed versus static

- **Observed runtime path** means an isolated original run, telemetry stream or
  official differential scenario exercised the edge. These claims cite the
  relevant evidence note.
- **Static candidate** means the call edge or branch is read from the pinned
  x86 but has not been observed at runtime.
- **Reconstructed** means native code exists; it does not imply the original
  behavior is verified.
- **Unresolved direct/indirect edge** means Ghidra did not resolve the target or
  the call is virtual/function-pointer dispatch. The inventory exports 438
  unresolved indirect sites.

Static reachability is not runtime proof. A function can be on a static call
chain and still be skipped by a branch or dispatched only through a callback.
The verification column records what was actually compared.

## Top-level flow

```mermaid
flowchart TD
  E["PE entry 0x45326e (CRT)"] --> W["WinMain 0x44fdf0"]
  W --> S["Window/display/message setup 0x425a10"]
  W --> L["Startup state loop 0x450040"]
  W --> P["Profile/startup initialization (same body)"]
  S --> DAT["Archive open 0x42c5f0"]
  S --> DD["DirectDraw init 0x440ef0"]
  S --> DS["DirectSound init 0x442b50"]
  L --> SEL["Race selector dispatch 0x41ac40"]
  SEL --> S3["Selector-3 setup 0x422290"]
  S3 --> SEED["Start seeding 0x41fce0"]
  SEED --> POS["Position seed 0x40c100"]
  SEED --> COR["Model correction 0x40d440"]
  POS --> RUN["Race loop"]
  COR --> RUN
  RUN --> CNT["Countdown/lifecycle 0x420fb0"]
  RUN --> TICK["Per-update coordinator 0x4201b0"]
  TICK --> IN["Input latch 0x447f50 -> 0x40d2b0"]
  TICK --> MOV["Movement 0x408590"]
  TICK --> CC["Car collision 0x40d9b0"]
  TICK --> CT["Contact 0x40a0a0"]
  TICK --> COL["Course collision 0x4117c0 / 0x412190 / 0x412ad0 / 0x409650"]
  TICK --> FX["Skids/dust 0x40b460"]
  TICK --> CP["Checkpoints 0x40c9f0"]
  RUN --> CAM["Camera 0x4215c0 -> 0x4234f0 -> 0x424bf0/0x424c30"]
  CAM --> SCN["Scene pass 0x423c50"]
  SCN --> BG["Tile background 0x44bd80"]
  SCN --> VEH["Vehicle/shadow 0x4176d0 / 0x413700 / 0x413a60 / 0x4138d0"]
  SCN --> RIB["Smoke/dust ribbons 0x4399a0..0x43aa10"]
  SCN --> HUD["HUD/lamp 0x421170"]
```

The arrow order is a simplified view; the per-tick block is repeated at the
120 Hz update cadence and rendering happens when the original clock allows.
`FUN_0041efe0` is the original active race loop that computes the update count
and calls `FUN_004201b0`; the native viewer uses its own fixed-step loop, which
is a deviation (D-09).

## Stages

| # | Stage | Original routines | Native entry points | Verification | Unresolved / deviations |
| ---: | --- | --- | --- | --- | --- |
| 1 | Process startup and platform bootstrap | `0x44fdf0` WinMain, `0x425a10` setup, `0x450040` state loop, `0x42c5f0` archive open, `0x42c870` bounded read | `src/app/race/assets/dat.cpp`, `src/formats/datfile_index.cpp` | Observed startup path, archive layout, DirectDraw/DirectSound creation | Full menu/state machine, profile persistence, original threading; D-01/D-02/D-03 |
| 2 | Race setup and seeding | `0x41ac40`, `0x422290`, `0x41fce0`, `0x40c100`, `0x40d440`, `0x408110`, `0x417950`, `0x407ce0`, `0x44edf0`, `0x44ee10`, `0x44fc20` | `make_original_race_start_state` / `make_original_vehicle_start_state` (`src/simulation/physics/vehicle.cpp`), `vehicle_attributes.cpp`, `TimeTrialSession` | Start grid 35 courses PASS; selector-3 descriptor 1 observed; 15/15 body dumps | Seed-time contact/ground fields not captured; native ground/contact/grip are assumptions; D-09 |
| 3 | Countdown and lifecycle | `0x420fb0`, `0x40ef00`, `0x40d380`, `0x40ab00` | `TimeTrialSession::update_countdown`, `apply_damage`, `on_destroyed` (`src/simulation/time_trial_session.cpp`) | False start course 0 row 2; all 35 courses reproduce; post-green respawn; lap lock | Explosion renderer, lamp sprite, sounds, lives counter; other modes |
| 4 | Input acquisition | `0x447f50`, `0x40d2b0` | `latch_original_vehicle_controls` (`src/simulation/original_physics.cpp`) | Six-tick latch phase; course-4 and bridge MATCH | General keyboard/controller parity; slot defaults; D-02 |
| 5 | Per-tick physics, contact, collision, damage | `0x4201b0`, `0x408470`, `0x408590`, `0x40a0a0`, `0x4117c0`, `0x412190`, `0x412ad0`, `0x409650`, `0x40b460`, `0x40c9f0` | `step_original_vehicle` (`src/simulation/original_physics.cpp`), `CourseCollisionWorld` (`src/simulation/physics/course.cpp`), `step_original_vehicle_contact` (`src/simulation/physics/contact.cpp`), `TimeTrialSession` | Five official scenario MATCHes; wall hit; start-grid contact | Course-24 reverse-phase drift; c4-bounce post-death; car-car/obstacle/high-speed collisions; per-sample contact values |
| 6 | Camera and pose | `0x4215c0`, `0x41ed10`, `0x4234f0`, `0x423590`, `0x424bf0`, `0x424c30`, `0x441740` | `src/render/native_drive_scene.cpp`, `src/app/race/scene/drive.cpp`, `src/app/race/scene/frame.cpp` | C2 numeric transform/origin; start-grid framing | Continuous camera motion and full-frame parity unverified; D-08 |
| 7 | Scene composition, tiles, vehicle, shadow, ribbons | `0x423c50`, `0x44bd80`, `0x4176d0`, `0x413700`, `0x413a60`, `0x417830`, `0x4138d0`, `0x413a10`, `0x4399a0`, `0x439b20`, `0x43a7d0`, `0x43a090`, `0x43aa10`, `0x420e80`, `0x423a20`, `0x424610` | `NativeRaceViewer`, `native_projection.cpp`, `native_visibility_runs.cpp`, `src/render/native/scanline_pass.cpp` | Tile backgrounds 294,400/294,400 at three cameras; c3/c8 ribbon frames; airborne shadow placement | D-10 shadow edge; off-map repetition; static scenery/materials; bridge list dispatch |
| 8 | HUD, lamps, messages | `0x421170`, `0x424540` | `src/app/race/scene/hud_frame.cpp`, `src/app/race/scene/effects.cpp` | [Championship frame comparisons](../analysis/evidence/MCR-15-VIEWS.md), including split views | Other modes and unsampled message phases |
| 9 | Audio dispatch | `0x443e10`, `0x444260`, `0x443050`, `0x443170`, `0x442d00` | `src/audio/`, `src/platform/sdl_audio_backend.cpp`, viewer/session | Course-0 countdown, destruction and barrier events, course-23 glue/oil events, and course-3 engine/skid controls match bounded queue traces | Event 422, booster and respawn semantics, original mixing parameters; D-14 |

## Stage detail

### 1. Process startup and platform bootstrap

Observed chain from the startup evidence: PE entry `0x45326e` calls
`0x44fdf0`; that function calls the setup routine `0x425a10` and the state
loop `0x450040`. `0x425a10` calls the archive opener `0x42c5f0`, the
DirectSound initializer `0x442b50`, and the DirectDraw initializer `0x440ef0`.
The archive index is 425 offset/length pairs; `0x42c870` performs bounded
reads. The native viewer reads the same archive format directly (D-03) and
uses SDL/OpenGL instead of the original platform APIs (D-01/D-02).

The menu/state machine is only partially mapped. The selector dispatcher and
its descriptor setup are known for the captured Zeitfahren route, but the UI
event graph, profile persistence and all menu branches are not reconstructed.
`0x44fdf0` is treated as the process `WinMain` whose body also hosts startup
and profile initialization; the FUNCTION_MAP row calls it a profile initializer.
This naming ambiguity remains to be resolved.

### 2. Race setup and seeding

The captured selector-3 route is:

`0x41ac40` dispatcher → `0x422290` one-participant setup → descriptor `1` at
`0x4224bd` → `0x41fce0` per-entry transform. `0x41fce0` uses
`param_2[i]` as the start-slot index, reads course XYZ/yaw, seeds row `i` through
`0x40c100`, then calls `0x40d440` for model correction. `0x408110` computes the
scaled camera center and `0x417950` converts model bounds to start extents.
Vehicle attributes come from the 8 × 28-byte table at `0x46c8b0` through
`0x44edf0`; `0x44ee10` resolves model/variant resource IDs; `0x44fc20` returns
UI metric constants. Native `make_original_race_start_state` applies the same
slot and correction math for Time Trial slot 1.

Verified: 35-course start-grid matrix (position max difference 4.95e-9, yaw
4.75e-9), 15/15 body/wheel dumps, and the model-derived extent/camera-center
arithmetic. **Not verified:** original seed-time contact/ground fields. Native
`ground_z=slot Z`, on-ground and grip startup values are assumptions.

### 3. Countdown and lifecycle

`0x420fb0` stages are `{120, 240, 360, 480, 1200}` ticks; stage 3 is green.
While stage ≤ 2, a driver with the start-line flag `+0xad1` that is alive takes
1,000,000 damage through `0x40ef00`, its respawn timer is pinned to 120, and
lap/total tick counters are zeroed. `0x40d380` clears `+0x795`, sets the respawn
timer, clears the input latch and raises HUD event 7. `0x40ab00` is the
first-update activation helper reached from `0x408470`.

Verified: course-0 model-row-2 false start (crossing at sim tick 35, health
`-999920`, physics frozen from tick 37), all 35 courses reproducing the false
start under full throttle, post-green respawn, finish lock and post-finish
braking on a 3,468-tick one-lap capture. See section 8 for gantry lights.
This capture alone leaves explosions, sounds, the lives counter, other
modes and lap totals beyond course 0 open.

### 4. Input acquisition and control latch

`0x447f50` runs every six race ticks, resolves each participant's driver via
`map[i]`, skips flagged drivers, and passes normalized input to `0x40d2b0`.
`0x40d2b0` stores the steering target `+0x8a8` and throttle target `+0xb78`
unconditionally, then updates smoothed steering/throttle only when not
airborne (or while the recovery timer is active). The target latch matters for
the airborne yaw snap: the course-4 jump and bridge round trip match only when
the latch is modelled.

The native path uses SDL keyboard/mouse input, a deliberate deviation (D-02).
General controller parity, original slot defaults and focus behavior are not
verified.

### 5. Per-tick physics, contact, collision and damage

The coordinator `0x4201b0` runs the freeze check, AI, `0x408470`/`0x408590`,
pairwise car collision `0x40d9b0`, face/contact update `0x40a0a0`,
post-collision/skid/dust work and checkpoints. Its call to `0x4117c0` at
`0x4204e1` is a distinct projectile-manager pass, not vehicle-body collision:
it calls `0x411b40` to move each active shot, `0x412ad0` for its indexed-edge
response, then `0x412190` for surviving-shot ground contact. It checks
projectile/vehicle intersection through `0x40a680` and applies definition
damage through `0x40ef00`. `0x409650` is the separate vehicle barrier-ellipse
response. `0x40c9f0` is the swept checkpoint segment test; kind 2 sets `+0xad1`
and advances laps, kind 1 advances `+0xad4` in order.

The native Fun path now has a bounded projectile world for IDs 0 (machine gun),
2 (Plasma), 3 (Missile), 4 (Laser) and 8 (Disruptor). The Plasma edge branch is
backed by the ID-2 definition row and x86 path, with a native synthetic-edge
regression. One original Plasma direction change matches a native world-41 replay; a follow-up hook observes the direction change inside FUN_00412ad0; the original edge identity remains open. The ID-8 path uses
the captured accelerating, two-projectile row and pinned participant-hit-mask
and impact-lifetime branches. One original stationary launch matches both
native slots through tick 510; original impact remains unobserved.
Other weapon definitions, their effects and broader combat scoring are not
covered by this path. See [Plasma evidence](../analysis/evidence/FUN-PLASMA-EDGE.md)
and [Disruptor evidence](../analysis/evidence/FUN-DISRUPTOR-PERSISTENCE.md).

Native `step_original_vehicle` and `CourseCollisionWorld` reproduce the
movement, steering, ground sampling, barrier response, skid/dust emission and
checkpoint behavior. Official differential scenarios MATCH:

| Scenario | Ticks | Key result |
| --- | ---: | --- |
| Course-10 bridge round trip | 6,450 | Raw pose, layer transitions, no teleport |
| Course-4 ramp + green booster jump | 1,398 | Takeoff 735, 151-tick flight, landing 887, post-touchdown |
| One-lap course 0 | 3,468 | Lap/finish lock and post-finish braking |
| Course-27 volcanic off-road | 1,184 | Health/lava hop/steering kick |
| Course-3 drift lean | 1,134 | Body roll and wheel/skid anchors |
| Course-8 off-road dust | 1,737 | 72-tick dust cooldown and ribbons |
| Course-0 wall hit | — | Barrier ellipse, damage, no extra wall drag |

**Open:** course-24 signed-speed reverse-phase drift from tick 223; the
first full-grip turning tick on `c4_bounce_replay` (tick 823, `-4.17e-4` speed
residual); the c4-bounce post-death window from tick 2803; car-car collision,
obstacles, high-speed and height-aware cases. The native checkpoint test scans
all segments instead of using the original spatial-grid candidates.

### 6. Camera and pose

`0x4215c0` computes per-participant float camera scratch from driver position,
vector and scale, projects it through the view matrix, centers it by the active
viewport and publishes raster origin/delta through `0x441740` before background
and scene rendering. `0x41ed10` sets the viewport and a 13-dword view
configuration; `0x4234f0` initializes the view matrix with rotations
`-pi/4`, `-70°`, scale `281.6f`; `0x423590` stores projection biases;
`0x424bf0`/`0x424c30` project the driver camera scratch.

Verified: C2 numeric transform and raster origin `(5454,3444)`; 35-course
start-grid framing; A1/A2/A3 background compositor at captured cameras.
**Open:** continuous camera motion, split-screen selection, moving light
fields, frame-locked full-image parity.

### 7. Scene composition

`0x423c50` dispatches queued lists in the observed order: terrain + skids
(`0x423cbb`), ground shadows (`0x423dbc`), smoke/dust ribbons
(`0x424093..0x42410a`), vehicle bodies (`0x42410a..0x4244de`), then bridges and
other lists. The course tile background `0x44bd80` runs before generic scene
submission. The vehicle path is `0x4176d0` recenter → `0x413700` transform/clip
→ `0x413a60` projection; the shadow path is `0x417830` bounds →
`0x4138d0` quad/sun term → `0x413a10` compositor. `0x4399a0`,
`0x439b20`, `0x439d10`, `0x43a7d0`, `0x43a090` and `0x43aa10` build and
rasterize the smoke/dust ribbons. `0x420e80`, `0x423a20` and `0x424610` build
the per-view scene arrays and render lists.

Verified: 294,400/294,400 RGB565 background pixels at three captured camera
states; A1 shadow quad and 539-pixel mask; 15/15 mode-1 body/wheel dumps;
course-4 airborne body and shadow frames; c3/c8 ribbon frames. **Open:** D-10
mid-flight shadow edge, off-map background repetition in c4-bounce, static
scenery/material path, bridge list dispatch, multi-car scene lists.

### 8. HUD and lamps

At `0x420fa1` the scene builder calls `0x421170`. This queues the selected
gantry lights via `0x424540` using DAT 357 entry 160. Each camera projects
those records before drawing the status strips and map. HUD digit resources
198–217 and the `BZ:` label 252 are decoded from the DAT. The
[Championship comparisons](../analysis/evidence/MCR-15-VIEWS.md)
include the visible HUD. Earlier pre-HUD captures cannot verify it.

### 9. Audio

`0x443e10`/`0x444260` enqueue and compact fixed-size events; `0x443050`/
`0x443170` process channel records through the DirectSound manager and active
`IDirectSoundBuffer` objects; `0x442d00` selects resources. The native viewer
loads the mapped countdown, green, barrier, destruction, glue and oil sounds
and engine/skid loops through SDL3. Bounded original queue traces match their
native events or loop controls; event 422 uses a private RNG and diverges after the first captured request;
other mappings and original playback parameters remain open. See [race audio evidence](../analysis/evidence/MCR-11-2-RACE-AUDIO.md)
and D-14.

## Verification evidence index

| Evidence | What it establishes |
| --- | --- |
| [MCR-10 race lifecycle](../analysis/evidence/MCR-10-RACE-LIFECYCLE.md) | Countdown stages, false start, destruction/respawn, finish lock |
| [MCR-10 course contact](../analysis/evidence/MCR-10-COURSE-CONTACT.md) | Heightfield query, face candidates, contact/edge clipping |
| [MCR-10 vehicle physics](../analysis/evidence/MCR-10-VEHICLE-PHYSICS.md) | Attribute table, update order, grip/slide, input latch |
| [MCR-10 course-4 ramp jump](../analysis/evidence/MCR-10-COURSE-4-RAMP-JUMP.md) | Airborne yaw snap and full jump MATCH |
| [MCR-10 course-4 bounce](../analysis/evidence/MCR-10-COURSE-4-BOUNCE.md) | Open tick-823 and post-death residuals |
| [MCR-10 course-4 airborne render](../analysis/evidence/MCR-10-COURSE-4-AIRBORNE-RENDER.md) | Body/shadow screen-space parity and D-10 |
| [MCR-10 drift lean and wheel effects](../analysis/evidence/MCR-10-DRIFT-LEAN-AND-WHEEL-EFFECTS.md) | c3/c8 body roll, skids, dust and ribbons |
| [MCR-10 volcanic surface](../analysis/evidence/MCR-10-VOLCANIC-SURFACE.md) | Theme-9 off-road health/lava/steering |
| [MCR-10 course-21 disappearance](../analysis/evidence/MCR-10-C21-DISAPPEARANCE.md) | Original clipping behavior |
| [MCR-10 original camera](../analysis/evidence/MCR-10-ORIGINAL-CAMERA.md) | C2 numeric transform and viewport |
| [MCR-07 course world](../analysis/evidence/MCR-07-COURSE-WORLD.md) | Tile map, face table, tile-raster background |
| [MCR-08 race scene](../analysis/evidence/MCR-08-RACE-SCENE.md) | Scene submission, body/wheel projection, A1 background |
| [COMPARISON.md](COMPARISON.md) | Fidelity levels and current metric table |

## Differential harness cross-reference

The official comparisons use the deterministic 120 Hz `dinput.dll` QA harness
(see [QA-HARNESS.md](QA-HARNESS.md)). The stable scenario fixtures in
`analysis/qa_harness/scenarios/` are:

| Scenario | Fixture | Retained original capture (ignored) |
| --- | --- | --- |
| Course-4 ramp + booster jump | `c4_ramp_booster_jump.json` | `analysis/raw/qa-harness/c4-ramp-jump/` |
| Course-4 bounce replay | `c4_bounce_replay.json` | `analysis/raw/qa-harness/c4-bounce/` |
| Course-10 bridge round trip | `bridge_c10_round_trip.json` | `analysis/raw/qa-harness/bridge-c10/` |
| Course-3 drift lean | `c3_drift_lean.json` | `analysis/raw/qa-harness/c3-drift-lean/` |
| Course-8 off-road dust | `c8_offroad_dust.json` | `analysis/raw/qa-harness/c8-offroad-dust/` |
| Course-27 volcanic ground | `c27_volcanic_ground.json` | `analysis/raw/qa-harness/c27-volcanic-ground/` |

The one-lap course-0 and course-0 wall-hit comparisons are retained under
`analysis/raw/qa-harness/` and documented in the race-lifecycle and comparison
evidence; they are not separate committed scenario files. All retained original
captures are local-only and Git-ignored.

## Static candidates and unresolved dispatch

- 438 indirect control transfers remain unresolved across the binary. The race
  path itself has unresolved calls in `0x4201b0`, `0x423c50`, `0x41ed10`,
  `0x441740` and other routines; these are listed per function in
  `analysis/inventory/unresolved_indirect.json`.
- `0x426050` (WndProc) and `0x42eb50` (menu event handler) are evidence-confirmed
  routines outside the Ghidra function set. They are not part of the 61-function
  denominator because the inventory cannot count them as recognized functions.
- The selector/menu route to a race is observed for the captured Zeitfahren
  route; other menu branches and the AI/participant setup are static
  candidates.
- The native viewer's SDL event loop and fixed-step scheduling are deviations,
  not original timing behavior (D-02, D-09).

## Maintenance

The stage list and per-stage evidence live in
`analysis/inventory/manual_review.json` under `race_path`. The audit recomputes
the 61-function denominator and the 35-verified result from that list and the
preservation dimensions. To add a stage or function, edit the manual overlay,
add the evidence link, and rerun:

```sh
python3 analysis/scripts/mcr_preservation_audit.py
python3 analysis/scripts/mcr_preservation_audit.py --check
```

The generated `coverage.json` reports `race_path.functions`,
`race_path.verified_functions` and `race_path.verified_percent`; do not copy
those numbers into other documents without the denominator.
