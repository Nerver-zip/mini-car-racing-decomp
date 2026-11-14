---
title: "MCR-09 Vehicle Dynamics Evidence"
summary: "Pinned-binary input and update-path findings, bounded A1 driving captures, and the current reconstruction boundary."
category: evidence
status: current
tags:
  - mcr-09
  - vehicle-dynamics
  - controls
---

# MCR-09 vehicle dynamics evidence

## Scope and reference identity

This note concerns the Asphalt Duell executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The reference is course A1 / DAT resource 0 and vehicle row 2, variant 8 / DAT
resource 261. Static analysis below came from the hash-matched executable;
runtime captures used the existing isolated Wine/Xvfb runner against the
read-only pinned ISO.

## Observed static call path

The active race loop is `FUN_0041efe0` (RVA `0x1efe0`). Its x86 instruction
stream computes elapsed milliseconds multiplied by `0x78` (120), divides by
1000, and compares that target tick count with the incrementing simulation
counter at object offset `+0x5b5`. If the simulation counter is ahead, the loop
calls `Sleep(10)` and recomputes the target. It calls `FUN_004201b0` (RVA
`0x201b0`) once each simulation iteration and renders through `FUN_004215c0`
(RVA `0x215c0`) when the target clock permits. This establishes a requested
120 Hz fixed update cadence in this executable; catch-up and stall behavior
were not measured directly.

The loop samples the controller through `FUN_00447f50` (RVA `0x47f50`) when
`+0x5b5 % 6 == 0`, so the game requests fresh control values every six update
ticks. The caller reference is `FUN_0041efe0`. `FUN_00447f50` calls
`FUN_0042a8c0`, reads the four configured slots through `FUN_0042aa70` with
indices 0, 2, 1 and 3, forms two signed byte differences, scales them by
`0.01`, and passes the resulting axes and a button mask to `FUN_0040d2b0` for
each driver. The configured slot values and their default keyboard bindings
remain unresolved; the slot mapping is user-configurable.

Keyboard initialization is in `FUN_0042a6e0` (RVA `0x2a6e0`). The call at VA
`0x42a702` invokes `DirectInputCreateA`; the subsequent device GUID bytes at VA
`0x45e448` are `612b1d6fa0d5cf11bfc7444553540000` (the DirectInput system
keyboard GUID). The code sets the device data format and cooperative level.
`FUN_0042b6b0` reads the 0x100-byte keyboard state buffer. `FUN_0042aa70`
dispatches configured input slots by device type; its keyboard case checks a
byte in that state buffer. This connects DirectInput to the active race
controller path, but the shipped default key-to-slot configuration has not
been recovered from a saved configuration or an observed menu edit.

`FUN_004201b0` is the per-update driver coordinator and calls the vehicle
update chain `FUN_00408470` (RVA `0x8470`) / `FUN_00408590` (RVA `0x8590`). In
`FUN_00408590`, the instructions at VA `0x4085c2` and following read flags at
`+0xa1c`: bit 0 clears the `+0x898` control, bit 1 negates it, bit 2 negates
the `+0x894` control, and bit 3 writes `-1.0` to `+0x894`. Later x86
instructions add velocity components at `+0x738` and `+0x740` to position
using the integer denominator at `+0x8b8`; another path adds vertical velocity
`+0x748` to position `+0x708` using the same denominator. The code computes
the magnitude at `+0x730` from the squared `+0x738/+0x740` components. These
field interpretations are supported by the instruction reads and writes;
their units and the live value of `+0x8b8` have not been captured.

The routine contains additional speed-, course-, and state-dependent branches.
The complete original movement formula, coefficient values, state
initialization, and all input-to-flag transitions are not yet reconstructed.
The pseudocode is used only to navigate the binary; the field and timing
claims above are checked against the x86 instruction stream.

## Controlled A1 runtime observations

Two bounded trials were made with the canonical row-2 vehicle and A1:

| Run | Input delivery | Result |
|---|---|---|
| `20261111T045529Z-142315` | XTEST `Up`, gated after the race clock advanced | The isolated gate and XTEST action completed, but the renderer surface remained identical at the seven scheduled samples. The input delivery path did not establish driving behavior. |
| `20261111T050059Z-143539` | Win32 `SendInput`, extended scan code `0x48` (`Up`), held 10 seconds after the race-start gate | The race clock advanced; the game reported successful key-down/key-up with the AsphaltDuell foreground window. The car completed a lap, the visible course scene changed, and wheel spin became nonzero. |

In the Win32 run, the first scheduled capture was at runner second 106. The
race-start gate observed 85 green lamp pixels, then two dark frames and two
successive HUD clock advances. The key was held after the gate, which completed
9.76 seconds after runner second 106, for 10,000 ms. Renderer samples were at
seconds 106, 112, 115, 118, 121, 124 and 130. The game was still running when
the bounded runner timeout cleaned up the Wine prefix.

Observed vehicle projection details from the A1 renderer at samples 106–130:

- The captured body source remained resource 261 with 134 body vertices and
  64 generated wheel vertices (198 total).
- The mode-1 surface bounds stayed at `(285,202)` with size `170x36`. The body
  projected affine transform and translation stayed unchanged through sample
  121. At samples 124 and 130, one near-zero coefficient differed by one
  signed Q16.16 unit; the translation and surface origin remained unchanged.
  The screenshot at runner second 124 showed the vehicle at a later A1 road
  position (`LAP 1`) while the scenery had moved. This is consistent with a
  following camera keeping the car near a stable screen location, but the live
  camera state was not captured.
- The sampled front-wheel steering angle was `0.0` throughout this straight
  acceleration trial. Wheel spin samples were `0.0` at 106–115, `5.91503` at
  118, `4.810564` at 121, and `0.269981` at 124 and 130. The angle wraps and
  sample times are not frame-locked; these values establish a changing wheel
  pose, not a calibrated angular rate.
- The A1 race clock and visible lap/scene progression establish movement
  during the Win32 input run. Exact position, speed, heading, and tile-raster
  camera coordinates were not sampled, so no acceleration coefficient or
  distance conversion is claimed from this run.

The XTEST run demonstrates that a successful X11 focus check is insufficient
evidence that a game control was received. The validated reference procedure
for this probe uses the Win32 extended scan-code path. The run reports,
screenshots, bounded memory samples, and debugger output remain under ignored
`analysis/raw/runtime-traces/mcr03/followup/` directories.

## Native A1 driving results

`mcr_race_viewer --drive` starts course resource 0 with row 2, variant 8 / DAT
resource 261. Its SDL mapping is W/Up throttle, S/Down brake then reverse,
A/Left and D/Right steering, R reset, and Escape exit. This is a modern native
mapping; the original configured input slots are not known. The portable
simulation uses double-precision plane coordinates and an integer-accumulated
`1/120` second step. A frame accepts at most 250 ms and processes at most 30
steps, the finite number of 120 Hz updates in that capped interval. Time beyond
250 ms is still discarded and reported separately from catch-up drops.

The scene adapter maps that plane to the DAT raster with a selected scale of 4
pixels per reconstructed unit and a heading offset of `-0.40` radians inferred
from the A1 start-lane direction. The captured body bounds are `[285,370)` in
logical screen X, so their stable center is `(327.5,220)`. The mode-1 horizontal
bound width is stored doubled; the projection helper now centers the actual
logical bounds on that captured anchor and updates steering/spin wheel
geometry. Dynamic shadow poses are derived from the immutable captured quad
with the inferred matrix-conjugated transform `A R(theta) A^-1`, around an
estimated ground-plane axle. This fixes a pivot mismatch and avoids accumulating
transforms, but it is still an approximation rather than the original shadow
projection. Incremental raster updates redraw exposed strips with a full-render
fallback for large jumps; a caller-owned cache reuses the course lookup tables
and decoded tile colors across strip renders. These are native scene choices,
not recovered original transforms.

An automated isolated Xvfb/Mesa run exercised forward, coast, left, right,
brake/reverse and release in one native session. Its tick-indexed trace is
`analysis/raw/runtime-traces/mcr09/native-driving-reference-sequence.mcrtrace`
(local-only). It contains 960 ticks and transitions at ticks 61, 275, 355, 571
and 878. Replaying it with `mcr_vehicle_replay` produced the final state:

```text
tick=960
map_x_units=49.883086599398723
map_y_units=7.0672907261380411
heading_radians=0.29039732517542227
forward_speed_units_per_second=-1.5893508733003021
wheel_rotation_radians=1.445908288162959
```

The native capture set under the ignored `analysis/raw/runtime-traces/mcr09/`
directory includes `native-driving-start.png`, `native-driving-forward.png`,
`native-driving-coasting.png`, `native-driving-turning.png`,
`native-driving-braking.png`, and `native-driving-reverse.png`. A separate
reset run captured start, moving and restored frames; start and restored image
buffers were pixel-identical. These are native integration demonstrations,
not original/native frame matches.

The graphics-free `vehicle-simulation` test checks no-input stability,
acceleration, coasting, braking, reverse, both turn directions, limits,
reset, invalid values, deterministic replay and equal final state for 60 Hz
versus 144 Hz render schedules that process the same fixed ticks. Dynamic
projection, camera mapping, shadow pose and incremental-raster equivalence have
focused render-data tests. Canonical DAT-dependent tests use the locally
available pinned assets.

The original/native comparison remains qualitative. The earlier original Up
run establishes forward movement, visible scene progression and changing
wheel spin, but has no numeric vehicle or camera state. A later isolated
original run sent Up+Left for 40 seconds and captured the car after it moved
around A1; its side-view crop shows two tire discs. The input log confirms the
keys and duration, but no heading, position or camera values were sampled, so
it does not establish a 360-degree vehicle yaw or match a native replay. No
original brake, reverse or steering-state trace has been captured. Two native
wall-clock trials at different window sizes produced different tick totals
because their input holds and frame stalls were not synchronized; they do not
establish resolution independence. The fixed-tick unit test is the current
evidence for render-schedule independence.

An instrumentation run on 2026-11-11 used the isolated 640×460 Xvfb display and
Mesa llvmpipe renderer with no screenshots during input. Across 201 frames, the
average frame interval was 41.75 ms (maximum 51.79 ms); scene updates averaged
0.87 ms, including 0.77 ms per course-raster refresh. Rendering averaged
25.93 ms. The 1/120-second clock processed 1,007 steps without a dropped-step
warning in that run. A pre-cache trial on the same setup spent 44.26 ms per
raster refresh and dropped 41 steps in 29 frames. The cache removed the repeated
1 MiB lookup-table construction from incremental strip updates. These figures
describe headless llvmpipe, not a hardware-GPU performance guarantee. A
screenshot-heavy earlier sequence dropped 233 steps while its external image
captures stalled the event loop; the clock's bounded catch-up behavior is
explicit and those capture-run wall-clock timings are not used for simulation
parity.

## MCR-09 follow-up: motion, shadows and frame pacing (2026-11-12)

### Original runtime follow-up

The canonical executable and DAT hashes were rechecked before and after two
bounded isolated Wine runs. The first debugger gate started before the race
clock. The corrected run `20261112T045158Z-643441` reached the race-start gate
(85 green lamp pixels and HUD clock changes `[205,442]`) and sent a 9.676-second
Win32 input sequence containing throttle, coast, left/right steering and Down.
Host GDB 18.1 then aborted at `finish_step_over` before the first driver sample;
the logs contain no `MCR09_DRIVER` or `MCR09_CAMERA` records. The run ended
with `diagnostic log did not drain`, without a clean timeout marker. Therefore
it supplies no new original motion, camera, or input-response measurements.
The local-only run artifacts remain under
`analysis/raw/runtime-traces/mcr03/followup/20261112T045158Z-643441/`.

Static x86 inspection of `FUN_00408590` (RVA `0x8590`) in the hash-pinned
executable confirms that controls `+0x894/+0x898` are 32-bit floats;
position, velocity, speed, heading and basis fields `+0x6f8`, `+0x700`,
`+0x708`, `+0x738`, `+0x740`, `+0x730`, `+0x770`, `+0x750` and `+0x758` are
64-bit doubles; and `+0x8b8` is a signed 32-bit integration divisor loaded by
`FILD DWORD`. The static type evidence does not establish units or coefficients.
The live field values, wheel/input interpretation, and camera arguments remain
unresolved; no physics calibration was made from the failed debugger run.

### Handling and speed diagnosis

The native update remains an inferred no-slip kinematic bicycle. It turns with
`yaw_rate = speed * tan(steering) / wheelbase` and advances along the midpoint
heading. In the tracked 60-second replay fixture, at maximum forward speed and
steering the per-step heading change is `0.00223073` radians; displacement
direction differs from current heading by `0.00111536` radians, while the
midpoint-model error is approximately `3e-14` radians. Reverse displacement is
opposite the forward heading by design. This confirms the native code's
trajectory is constrained by its wheel angle; it does not establish that the
original car has the same handling.

With the pre-geometry-correction analyst-selected `0.35` rad steering limit and
30-unit wheelbase, the inferred turn radius is `30/tan(0.35)`, about 82.2 reconstructed
units or about 329 raster pixels at the separately inferred 4 pixels/unit.
That broad arc may contribute to the reported ice-like impression or leave the
captured A1 raster during long input holds. The original radius is not known,
so acceleration, speed and steering constants were not retuned by feel. The
owner's measurements were 2,040 and 505 dropped ticks at 640×460, then 0
reported and 253 at 1280×800. At 120 Hz these represent about 17, 4.2, 0 and
2.1 seconds respectively. They establish that the prior clock loss could slow
perceived movement. The new scheduler keeps the observed 120 Hz rate, accepts
at most 250 ms and can process its full 30-step budget; longer frame gaps
remain bounded and are counted as clamped wall time.

### Projection and shadow correction

The final shadow follow-up rechecked the pinned executable's x86. **Observed
statically:** `FUN_00417830` (RVA `0x17830`, VAs `0x41786b`–`0x4178c4`)
scans the renderer's 28-byte source records at `+0x40` for minimum and maximum
X/Y and constructs their four axis-aligned corners; `0x4178cf`–`0x4178e6`
assigns a common third coordinate from renderer `+0x2bc`. In the sorted-object
path, `0x423dfa`–`0x423e49` passes three object angle words and another object
field to `FUN_00416f50`, then `0x423e4e`–`0x423e64` passes signed object
position words relative to the view to `FUN_004138d0`. That routine calls
`FUN_00413a60` on the four records at `0x413920`–`0x41392e`, then adds the
screen origin to each projected record at `0x413933`–`0x413964` and checks
the resulting bounds. `FUN_00413a10` sets the visibility mask and passes the
four-record pointer list to `FUN_00417050` (`0x413a10`–`0x413a4b`). The
`FUN_004138d0` computes the value stored at renderer `+0x118` from the two
fields used by the shadow path. At `0x4138e9`–`0x413914`, x87 evaluates
`(-[renderer+0x2bc] * 0.1f - [renderer+0x11c]) * 2560.0f + 0.5f`, calls
`FUN_00451f30`, and stores EAX at `+0x118`. The constants are read from
`0x45c60c` (`0.1f`), `0x45c608` (`2560.0f`), and `0x45c1c0` (`0.5f`);
their bytes were checked in `.rdata`. `FUN_00451f30` (RVA `0x51f30`) saves
the x87 control word, sets rounding control to truncate for `FISTP`, then
restores it (`0x451f36`–`0x451f4c`), so the conversion truncates toward zero.
`FUN_00413a60` consumes `+0x118` in its later correction path
(`0x413bf4`–`0x413cb0`). The earlier trace observes `FUN_00417830` writing
the common third coordinate to `+0x2bc` and `FUN_00416f50` storing its fourth
input at `+0x11c` (`0x416f99`). This recovers the arithmetic and data
dependencies, but the fields' exact physical meanings and the numerical
moving-pose result remain **unverified**. These static paths support a
transformed source-space bounds quad, not a newly fitted screen-space
rectangle, and do not establish shadow parity.

The owner supplied unmatched native and original screenshots; the original is
the one with the full HUD. Curved dark lines trailing the original car may be
another effect and are not established as the submitted ground quad. They
must not be used as a shadow-footprint comparison without attribution.

### Owner's side-by-side: environmental and display darkening

In the later owner-provided side-by-side the native window is left and the
HUD-bearing original window is right. For an approximate background-only
registration, translate left-image coordinates by `(649,2)` in the combined
image. On every second pixel in `[140,600) × [150,240)`, excluding pixels
whose left RGB channels fall outside 40–220, 9,282 eligible samples have
median right/left channel ratios `(0.794,0.780,0.811)`; the median absolute
channel residual after multiplying left by 0.8 is 3.2/255. This selected area
does not include the car. The supplied combined screenshot is retained locally
at `analysis/raw/mcr09-shadow-followup/owner-side-by-side.png`, SHA-256
`db208bbd97558fe768897ad89ef23a3d7aa6318895e1566026b536fe53e8b22b`.
This is evidence of a broad display-level difference in that region, not proof
of its cause: inactive-window dimming, capture/display transfer, and game
output have not been isolated. It cannot by itself establish car-specific
shadow strength. The original and native images are not frame-locked.

The pinned x86 and Ghidra evidence `ev_60d3d1d9462851effa3bc325da9d29da17408adcadaa6c070f62b5bc7eb37101`
confirm that `FUN_00413e40` (RVA `0x13e40`) transforms signed face-normal
components and, at VAs `0x413f63`–`0x413ff0`, combines them with renderer
fields `+0x128/+0x12c/+0x130`, shifts arithmetically, clamps to 0–26, and adds
5 for a face lighting level of 5–31. `FUN_00413450` (RVA `0x13450`) writes those fields at
`0x4135e5`, `0x41360e`, and `0x41362d` from a separately constructed matrix;
their live values in the owner's pose are unknown. The current viewer instead
chooses an inferred fixed light direction. Independently, the original
`FUN_0044c0c0` (RVA `0x4c0c0`) expands course visibility cells into row runs;
the original face rasterizer uses their code bit 0 for level 5 and mask bits
for suppression, as documented in MCR-08. The viewer already applies this
partial mechanism to body spans. The road/background is drawn earlier from
course tiles by `FUN_0044bd80` (RVA `0x4bd80`); three captured A1–A3
background states matched the native RGB565 compositor at all 294,400 words
before generic scene composition. Those controlled states do not prove parity
at the owner's moving position or after display conversion.

### Vehicle lighting and visibility follow-up

In the owner's combined screenshot, the native background registers to DAT-0
at approximate camera `(4826,2026)`, found by matching a 160×120 background
patch against the decoded tile overview and refining the pixel offset. In the
approximate car rectangle `[288,378) × [215,255)` the decoded visibility
grid contains 3,562 code-0 pixels and 38 code-4 pixels, and no code-1 pixels.
The local magenta code-1 overlay is
`analysis/raw/mcr09-shadow-followup/owner-grid-overlay.png`. The screenshot
camera and its car rectangle are inferred, and the original and native poses
are not matched. This bounds the code-1 explanation for this particular view;
it does not rule out vehicle face-lighting or other effects.

In isolated A1 run `20261113T011738Z-1363295`, after the runner's headless
isolation smoke and hash checks, the `FUN_00413700` return captured renderer
fields `+0x128/+0x12c/+0x130 = (10498,10498,0)`; the same call captured the
`+0x244` face orientation and, after `FUN_004137a0`, 318 prepared faces.
The face-orientation SHA-256 is
`ed869969bce8c4e19da704f33c14299bf8b40971c28a708e895156ec6a0d9669`,
and the prepared-face SHA-256 is
`ca1209222997a143f241c138a44a36a0eaad45ae966f8b9b58e5690a6aecec90`.
Applying the traced `FUN_00413e40` instructions to the original signed
normals and captured matrix reproduces all 135 statically front-facing body
levels in this capture. The native projector reproduces the level for 132 of
132 faces that its own gate considers visible and whose captured levels are
in range; this is not a complete comparison of visibility or all face records.
For example, original record 264 has a nonzero prepared normal, while its DAT
source face has repeated vertex indices and the native gate rejects it. That
unresolved discrepancy is not silently treated as a matching face.

The drive viewer now uses those captured light fields with the current posed
orientation and the traced signed 8.8 dot, arithmetic shifts, wrapping, and
clamp. It keeps the course-run code-1 darkening separate and applies the flat
wheel darkening choice as well. Reusing one stationary A1 light sample and
the inferred moving pose is an approximation: dynamic original fields, wheel
materials, the source of the record-264 difference, and moving frame parity
remain unverified. A renderer regression moves code-1 runs across a body face
in both directions and checks the cleared frame, independently of ground-quad
darkening. An optional local capture comparison can be run with
`MCR_FACE_LIGHT_CAPTURE=/absolute/path/to/mcr08-prepared-faces.bin ctest
--preset dev -R native-race-projection-local-capture -V`; use the hash above.
The integrated dev suite passed 37/37, the core suite 33/33, the updated
renderer test passed after its final addition, and the GDB/runner unit tests
passed 22/22. The ignored native-only comparison is
`analysis/raw/mcr09-shadow-followup/vehicle-light-before-after.png`.

The captured mode-1 A1 body occupies logical screen X `[285,370)`, centered at
`327.5`; the stored projection width is twice the logical width. The old scene
asked the centering helper for X `370`, which still left the body centered at
`327.5`, then rotated the shadow around X `370`. The 42.5-pixel pivot mismatch
made the turning shadow orbit the body's right edge. The initial correction
used the captured `(327.5,220)` anchor for both body placement and shadow pose.
The later geometry-coherence correction replaces bounds-based turning
placement with the DAT axle midpoint while preserving the zero-pose offsets
and footprint. It derives an approximate screen basis `A` from the captured
mode-1 matrix and reprojects
the immutable captured quad as `A R(theta) A^-1`. The final follow-up rotates
around an estimated ground-plane axle, rather than the axle projected at wheel
height. A zero
heading/reset returns the exact captured vertices. This is geometrically
consistent with the captured projection, but is not recovered original
ground-shadow logic.

The same-call quad records in run `20261111T040451Z-133583` retain source
corners `(-256,-456,-37)`, `(-256,813,-37)`, `(255,813,-37)`, and
`(255,-456,-37)` as well as the projected vertices documented in MCR-08.
Their XY midpoint `(-0.5,178.5)` and the DAT-derived axle midpoint locate an
estimated axle on the captured quad's plane. The quad centroid retains the
captured height/view displacement, and the source XY difference is projected
through the captured basis to obtain that pivot. Previously the displaced
ground plane was rotated about the wheel-height axle, which rotated the
height/view offset too. This is a demonstrated native geometric defect, not
proof that it explains every difference in the owner's unmatched images.
The ground-plane pivot assumes the captured source bounds and captured
height/view correction remain applicable; varying elevation, original live
matrices, and moving original vertices remain unverified. Environmental face
shading and the trailing dark lines in the owner's original screenshot are
separate, unverified effects.

The native-only replay crops at ticks 30, 900, and 1200 are compared in ignored
`analysis/raw/mcr09-shadow-followup/native-before-after.png` (the tick-0
request first rendered at tick 30). The poses are matched between native builds,
not to the original. The quarter-turn regression compares against the captured
source XY corners with a one-pixel screen-Y tolerance; successive posed
shadows are also checked against fresh-frame renderer references. The local
canonical capture test retains the exact 539-pixel footprint and spatial hash.
After integration, `cmake --preset dev && cmake --build --preset dev && ctest
--preset dev --output-on-failure` passed 37/37, including the canonical local
appearance and projection tests; the equivalent `core` commands passed 33/33.
The documentation validator and `git diff --check` also passed.

One 7,200-tick Xvfb/llvmpipe Release replay measured 17.45 ms/frame and
0.02 ms/shadow update before, versus 18.47 ms/frame and 0.03 ms/shadow update
after. These single, uncontrolled samples are too noisy to establish a
performance change; they do not measure the owner's display or hardware. To
review manually, run `build/dev/mcr_race_viewer --drive --course 0 --model 2
--variant 8`, drive straight, turn left and right, and press R to reset. Compare
the shadow's attachment and return to the stationary pose; do not infer
original pixel parity from this native-only check.

The existing MCR-08 stationary footprint remains 539 changed pixels with mask
FNV-1a `0x74a67a716043d250`. New render-data checks cover reverse translation,
both turn signs, repeated long turns, 1,441 alternating poses without source
mutation, reset/full-rotation restoration, and a stable body anchor across
projected widths. The local DAT-dependent capture test remains the check for
the exact 539-pixel mask.

### Replay, timing and rendering profile

Replay format 2 adds `RESET,tick` events. Reset preserves the monotonically
increasing session tick; input at the same tick applies after the reset, and
initial/final-boundary resets are replayed. Version-1 traces remain accepted.
The tracked fixture `tests/fixtures/mcr09-drive-60s.mcrtrace` contains 7,200
ticks of synthetic throttle, left/right steering, braking/reverse and a reset;
it is a native performance/visual scenario, not an original input capture.
`mcr_vehicle_replay` validates it in CTest, and native replay playback checks
the final state against the graphics-free simulation.

The render profiler separates scanline setup, face rasterization,
RGB565 resolve/conversion, RGBA upload, asynchronous GPU draw intervals and
swap time. Normal rendering leaves profiling disabled. The same 7,200-tick
fixture replayed in 240 no-capture frames on this host's Release/Xvfb/Mesa
llvmpipe backend. Before the final pacing and buffer changes, 640×460 averaged
34.81 ms/frame (18.92 ms render; 10.807 ms resolve, 3.583 ms setup and
1.770 ms upload); 1280×800 averaged 47.20 ms/frame (31.10 ms render; 13.624 ms
resolve, 4.264 ms setup and 6.024 ms upload). The final no-capture replay
averaged 17.32 ms/frame at 640×460 (5.87 ms render; 2.397 ms resolve,
0.247 ms setup and 1.217 ms upload), and 17.29 ms/frame at 1280×800
(9.15 ms render; 2.359 ms resolve, 0.245 ms setup and 2.726 ms upload).
Replay reached the same verified 7,200-tick final state at both sizes. The
before and final runs used the same backend and workload but were not a
controlled same-load A/B test; treat the change as a directional local result.
The final profiles are in ignored
`analysis/raw/mcr09-followup/run-release-final-nocapture-{640,1280}.log`.
Xvfb reported swap interval 0. The old loop added a fixed 15 ms delay, while
the updated loop waits only for the remainder of a 60 Hz frame. Race mode also
skips clearing depth and supersample buffers that its covered-pixel resolve
does not read, copies equal-size RGB565 backgrounds contiguously, and uses an
exhaustively checked RGB565 expansion lookup. The matching Debug runs before
these changes were much slower (103.71 and 105.49 ms/frame), so these results
are specific to Release software rendering and are not Iris Xe measurements.

A separate 60.79-second live-input run under isolated Xvfb/Mesa llvmpipe used
W, both steering signs, coast, reverse, reset and release. It rendered 3,501
frames at 17.35 ms average (5.92 ms average render), processed all 7,290
available simulation steps, and reported zero catch-up drops, frame-clamped
steps, clamped frames or accounting mismatches. The final simulation time was
60.75 seconds, 0.04 seconds behind the measured session wall time. Its local
motion trace and profile are under ignored
`analysis/raw/runtime-traces/mcr09/followup/native-live-60s/`. This exceeded
30 FPS and preserved all available steps on the software-rendered test host.
The next section records the separate Iris Xe offscreen measurement; neither
run validates subjective handling acceptance.

### Iris Xe offscreen hardware profile

This host exposes an Intel Tiger Lake-LP GT2 Iris Xe device (`8086:9a49`,
i915). SDL's offscreen OpenGL context with
`SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=0` reports
`OpenGL 4.6 / Mesa Intel(R) Iris(R) Xe Graphics (TGL GT2)`. This avoids the
host desktop and uses the physical GPU. It is a render/scheduler measurement;
offscreen swap timings do not measure a displayed window, monitor pacing, or
keyboard response.

The 7,200-tick fixture was replayed without captures at both sizes on this
backend. Each fast replay completed all 7,200 ticks in 240 rendered frames and
matched the portable final state:

| Size | Average frame | Average render | Scanline setup | RGB565 resolve | Upload | Swap |
|---|---:|---:|---:|---:|---:|---:|
| 640×460 | 4.99 ms | 3.44 ms | 0.226 ms | 2.345 ms | 0.306 ms | 0.012 ms |
| 1280×800 | 5.09 ms | 3.47 ms | 0.232 ms | 2.352 ms | 0.315 ms | 0.012 ms |

A separate 60-second run used the new `--drive-live-replay` option to feed the
same tick-indexed trace through the bounded live 120 Hz scheduler. It rendered
17,057 frames (3.52 ms average frame, 3.16 ms average render, 10.07 ms maximum
frame); p50/p95/max frame intervals were 3.265/4.798/9.374 ms. All 7,200 of
7,200 steps were processed over 60.006 seconds, with zero catch-up drops,
frame-delta clamps, clamped frames or accounting mismatches. The measured
simulation duration was 60.000 seconds. This establishes that the scheduler
preserved time on the Iris Xe under the fixture workload and that the render
path fits comfortably below the 30 FPS frame budget in this offscreen mode. It
does not exercise SDL keyboard input or displayed-window presentation.

The local profiles are under ignored `analysis/raw/mcr09-followup/` and
`analysis/raw/runtime-traces/mcr09/followup/`. The Iris Xe turning captures
remain local diagnostics; the existing PR attachments already show the same
long-turn off-road states, so they were not uploaded a second time.

The final Release visual set under ignored
`analysis/raw/mcr09-followup/pr-evidence/` uses the same initial state and
parameters for both steering signs. Tick 720 is two seconds into left or right
steering and keeps the vehicle on the asphalt; tick 1,200 is six seconds into
the turn and places it beyond the road in this inferred plane-to-raster
mapping. The long-turn captures document the evolving native body and shadow
pose, not successful road following or an original-game match. The initial
MCR-09 screenshots already attached to Draft PR #12 are separate native
captures at different input times and are not frame-synchronized comparisons.

The deterministic replay command used for the final no-capture timing runs is:

```bash
timeout 180s xvfb-run -a -s "-screen 0 1400x900x24 +extension GLX +render -noreset -nolisten tcp" \
  env LIBGL_ALWAYS_SOFTWARE=1 SDL_VIDEODRIVER=x11 \
  build/release/mcr_race_viewer --drive \
    --drive-replay tests/fixtures/mcr09-drive-60s.mcrtrace \
    --size 640 460 --drive-diagnostics
```

Change `--size` to `1280 800` for the second profile. Use a Release build for
the fast trace-paced profile. For a 60-second hardware scheduler run, use
`--drive-live-replay` instead of `--drive-replay` and launch with
`SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=0`; that option exercises the
live fixed-step schedule with fixture inputs, not keyboard handling. The
offscreen Iris Xe timing is now recorded above. Native displayed-window timing,
keyboard responsiveness, and subjective handling review remain open for the
owner.

## MCR-09 follow-up: frame refresh, wheel visibility and coordinate coherence (2026-11-12)

### Sequential-frame ghosting

The dark trail defect was reproduced in the native race renderer. Its packed
RGB565 buffer is reused at the same size, while the resolver scans every packed
slot. The previous mode-1 loop skipped uncovered pixel pairs, so nonzero pixels
from an earlier vehicle pose survived into the next frame. This confirmed that
buffer reuse caused stale native vehicle pixels. The shadow-disabled control
isolates body ghosting; the shadow-enabled case checks that old body pixels
reveal only the current shadow/background underlay.

The renderer now writes every packed slot on every frame. Covered pairs receive
their current RGB565 samples and uncovered pairs receive zero. The resolver
therefore sees the current pose and background/shadow underlay only; there is no
extra full-buffer clear. `native-renderer-ghosting` renders five alternating
headings (four transitions) with shadow disabled and enabled, compares each
frame with an independent current-pose render and a background-only render, and
checks that previous-pose-only samples equal the current background. The
shadow-on case also verifies samples where the shadow crosses old body pixels.
A separate synthetic generic-renderer test checks depth-buffer occlusion
between a body and four wheel groups. It does not model the race compositor or
validate original wheel visibility. The MCR-08 539-pixel stationary shadow
footprint and its mask checksum remain covered by the canonical local-asset
capture test.

### Wheel visibility: source trace and visual correction

The earlier MCR-09 follow-up claimed a full-turn wheel fix using native-only
screenshots and an incorrect wheel-owner proxy. Draft PR #12 is still open,
with zero GitHub reviews; it was not formally approved. The prior report was
overconfident because it did not compare rotated poses to the original and did
not catch the body-face culling error described below. The user's cropped
screenshots correctly exposed that gap.

The source trace targets the pinned `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Ghidra evidence for `FUN_00413e40` (RVA `0x13e40`, Evidence
`ev_7b013c2caacf256732b699ba447896de0f9a1c9d144d4767026400bfbe6af3db`)
shows the signed face marker read at VA `0x413ea3`; the routine prepares the
marker-specific matrix through `FUN_00416470` at `0x413ebc`. At `0x413eed` it
dots the signed-byte normal with the matrix's third row, applies arithmetic
shift-right by 7, then checks the high-nibble face exception before rejecting
a still-negative face. For surviving faces, it stores integer average
projected depth (triangles divide by 3; quad division uses signed
truncation-toward-zero) in the face record. `FUN_00416470` (RVA `0x16470`,
Evidence `ev_22405e2f0e66ad09addfe2758eb605d8670377b63dcebc53233f532486ed8127`)
uses the captured group fields, reflection and steering/spin fields. Its
instruction order is translate Z by the negative selected `+0x2c4/+0x2c8`
value, rotate X by negative `+0x288`, translate Z back, reflect odd group
markers across X, and rotate Z by `+0x284` only for markers below 3. It then
applies the static wheel placement and composes the base matrix. This is a
Z-pivot translation, not conjugation by a Z angle. `FUN_004252c0` (RVA
`0x252c0`, Evidence `ev_b05a45a794c0ae31f5b13524901a47b61284c52a2b9b75447719a2e630633903`)
confirms the rotation formulas. In the B1 sample from run
`20261110T223240Z-89518`, `+0x284/+0x288` were zero and `+0x2c4/+0x2c8`
were `0.31f`; the `+0x244` matrix hash is
`ed869969bce8c4e19da704f33c14299bf8b40971c28a708e895156ec6a0d9669`.
The source-face marker mapping is now traced. `FUN_00417ae0` (RVA `0x17ae0`,
Evidence `ev_28912aef88d58f34cbe791cc0a7dadb96b73e822b7e8b14415ac8b29be42f2ea`)
initializes runtime face `+0x31` to zero at instruction `0x417ccc`. The raw
DAT face byte `+31` is not the runtime marker. `FUN_00415ec0` (RVA `0x15ec0`,
Evidence `ev_4dac1dc437444992a11a6b178a4afe240602f19a1a3f08578a6580b918a990b2`)
assigns markers 1-4 at `+0x31` to generated wheel faces, beginning at
instruction `0x41606a`. The native code had used raw DAT byte `+31` for body
faces; at driven 20° this rotated and culled much of the body. The renderer
now uses marker 0 for DAT source faces and wheel IDs 1-4 for generated wheel
faces. A same-tick cropped A/B at tick 240 shows the body restored. A focused
regression also checks that steering and wheel spin do not change the body
face-gate mask.

The native face-gate composition now uses the traced Tz/Rx/Tz/reflect/steer
order. The two `0.31f` pivot values come from one captured pose; live values
are not available, so nonzero-angle culling remains an approximation.
`FUN_00414140` (RVA `0x14140`, Evidence
`ev_270d1a3fb5248eb84c4e3ac0ddd41c69ce8980a02e4fd7eadd7f56222b0f6a19`)
orders visible faces by average depth for painter-style spans. This race path
has no per-pixel Z buffer.

The native race path applies a reconstructed per-face normal gate using the
captured `+0x244` basis and the traced runtime markers, then sorts body and
wheel faces by average projected depth. This replaces the unsupported
lateral-pair selector and the race-frame Z buffer. It remains a partial
reconstruction: live dynamic matrix values, per-face color/lighting, scanline
details and rotated original behavior have not been compared against
same-frame game output. The generic renderer's separate synthetic Z-buffer
test does not validate race visibility.

The image review cropped the unused black resolution margins. In the original
start-pose capture at
`analysis/raw/runtime-traces/mcr03/followup/20261111T034652Z-128359/screen.png`,
the car shows two main tires. The native 0° crop also shows two, in roughly
similar positions, but differs in body scale, shading, shadow and edge detail.
A separate original moving side-view in run
`20261112T185005Z-1103054` also shows two tires. These observations are not
frame-locked comparisons. That run's Up+Left input log records a 40-second
hold, but its captures do not provide a vehicle heading or prove a 360° yaw.
There is no original fixed-position 360° capture in the evidence.
The older cropped start-pose comparison is
`analysis/raw/mcr09-followup/native-face-orientation-244-stationary-yaw-fixed/original-vs-native-start-pose.png`.
A current local side comparison is
`analysis/raw/mcr09-followup/wheel-group-marker-correction/pinned-original-vs-corrected-native-side.png`.
Its original panel is the pinned run `20261112T185005Z-1103054` at runner
second 160 after an Up+Left hold; its native panel is the corrected 315° pose.
Both crops show two tire discs, but they are not synchronized and use
different cameras and course positions. This supports only a coarse wheel-count
check, not pose or pixel parity.

The stationary native yaw sweep from 0° to 360° in 45° steps shows two large
tire regions at 0°, 90°, 135°, 180°, 270°, 315° and 360°; the end-on 45° and
225° views show no large tire region. At 45°, however, all four groups retain
8–20 owner pixels; at 225° they retain 4–10. The zoomed output shows no
recognizable tire discs in those end-on poses, but the fragments remain in the
native output. The asset check calls a group substantial at 40 logical pixels
after the A1 mask. This avoids counting a few painter-order scanline slivers as
whole tires, but it cannot establish what the original displays. The 90° and
270° views retain one substantial group per axle. This threshold is a visual
proxy, not a recovered game rule. The
current cropped montage is local-only at
`analysis/raw/mcr09-followup/native-face-orientation-244-stationary-yaw-fixed/stationary-360-car-zoom.png`.

The driven 1,086-tick replay reaches 360.025° and its corrected cropped Xvfb
capture contains nine sampled headings at
`analysis/raw/mcr09-followup/wheel-group-marker-correction/driven-full-turn-car-crops.png`.
It leaves the A1 road. At 90° and 270°, the native coverage reports one
substantial group per axle. The earlier 20° result of three substantial groups
was invalid: body faces were using raw DAT byte `+31` as a runtime wheel-group
marker. After restoring the traced source-face marker 0, the same-tick crop
shows the body again, and the 37-sample sweep reports at most two substantial
wheel regions. The 40-logical-pixel threshold is still only a native owner-mask
heuristic; it does not reproduce the original visibility rule. The original
0°/360° equality claim is withdrawn as a fidelity result; it establishes
native loop closure only.

The cropped original and corrected native start/side images show two main tire
discs in each, but body scale, silhouette, camera perspective, shading, shadow
and edge detail visibly differ. They are separate poses and cameras. The PR's
360° montage is native output only; it has no original comparison, and the
native vehicle leaves the road. Therefore the source-marker correction fixes
one demonstrated native bug, not the broader visual or driving mismatch.
Original rotated-pose parity, exact tire visibility and course following
remain unverified.

### Coordinate and handling coherence

DAT 261 local +Y is forward, with +X/-X as the two lateral directions. The
simulation plane uses +X as forward at zero heading and +Y as left; the bridge
from DAT to simulation coordinates is `source=(-mapY,+mapX)`. Positive steering
rotates both front wheels and the vehicle toward simulation +Y. Each step uses
`yaw_rate = speed * tan(steering_angle) / wheelbase` and advances along the
midpoint heading, so it produces no independent lateral velocity. The camera
adapter maps the plane with an inferred 4 pixels per unit scale and `-0.40` rad
heading offset, then scrolls the raster to follow the vehicle. The captured
front/rear axle centers define the physical reference point used by the
projected anchor. These coordinate conventions are native design choices, not
mappings recovered from original runtime fields.

Projection now carries an anchor derived by transforming the four DAT 261 wheel
centers, adding each tire radius to locate the axle center, and averaging those
centers. The stable anchor replaces per-pose projected-bounds centering. At
zero pose, the projected axle anchor is `(331.127441406,224)`; the viewer
compensates its placement so the original offsets `(320,230)` and all 198
captured projected vertices remain unchanged. Heading sweeps verify a stable
screen anchor, and left/right front-wheel steering projects in opposite
directions. The A1 shadow now follows the same stable drive anchor while reset
continues to reproduce the original stationary footprint.

The legacy projected-bounds anchor spans x `329.042`–`332.554` over the tested
headings; the axle-midpoint anchor remains `(331.127441406,224)`. The captured
vehicle-forward basis is `(3.8217,-1.1809)` screen pixels per map unit, while
the inferred `-0.40`-rad raster-camera basis is `(3.6842,-1.5577)`. Their
`-5.747°` heading difference remains an observed static mismatch; I left the
camera offset unchanged because there is no synchronized original camera and
driver sample to distinguish camera error from vehicle/road alignment.

The geometry regression measures DAT 261's 688.6400-source-unit axle span as
35.0372 logical pixels, or `8.7593` reconstructed map units at the inferred
4-pixel scale. The DAT tire-radius source value is 79.36 units in the same
256-based source coordinate system. Scaling its ratio to the axle span gives
`1.0094` map units, now used as the simulator radius. The earlier projected
vertical ring RMS of 4.2683 logical pixels (`1.0671` map units) mixes vertical
and lateral components under the anisotropic projection and is not a physical
radius estimate. The simulator defaults use wheelbase `8.7593` and radius
`1.0094`, replacing `30` and `0.42`. At the unchanged analyst-selected
0.35-rad steering limit, this gives a simple bicycle-model maximum-steer radius
of about 24.0 map units. DAT geometry and projection support this internally
consistent scale ratio; they do not validate the original physical wheelbase,
handling or units.

`tests/fixtures/mcr09-drive-coherence.mcrtrace` is a deterministic 1,800-tick
scenario with straight acceleration, gradual left/right turns, steering
release, a sustained turn and reset. Graphics-free tests check mirrored
left/right trajectories, released steering, reset and repeatability. The
canonical-asset test also checks actual displacement, raster-camera movement,
the anchored projection and projected front-wheel direction at selected ticks.
These checks resolve internal geometry and coordinate inconsistencies; they do
not establish original handling. The driven full-turn diagnostic leaves the A1
road near 80° of heading. A separate moderate-input route through a visible A1
curve has not yet been verified, so road following and subjective handling
remain open for owner review.

The bounded raster-route check used the default parameters for 720 ticks at
120 Hz: full throttle, zero steer for ticks 1–120, normalized `+0.06` steer for
121–360, then released steering through tick 720. The source-tile raster mask
classified all sampled anchor positions as medium-asphalt pixels and the final
source anchor was `(2385,710)` from `(2082,853)`. However, the observed A1 race
capture shows only the straight start, and the decoded texture is not an original
runtime camera capture. The route reaches the straight/intersection, not a
clearly registered bend; the neutral color masks also confuse shadowed asphalt
and scenery. This is a straight-follow check, not evidence of curve navigation.
Trace, sampled masks and limitations are recorded locally under
`analysis/raw/mcr09-followup/curve-mask-check/`.

### Final renderer performance comparison

The final direct-overwrite implementation was compared with the correct
full-clear baseline in Release using the same 7,200-tick trace, renderer,
machine, 240 rendered frames and window sizes. Each cell is a single run, so
small differences should be treated as measurement noise:

| Backend and path | Size | Full clear | Direct overwrite |
|---|---:|---:|---:|
| llvmpipe, Xvfb X11 window with 60 Hz fallback | 640×460 | 17.51 ms/frame | 17.74 ms/frame |
| llvmpipe, Xvfb X11 window with 60 Hz fallback | 1280×800 | 17.34 ms/frame | 17.27 ms/frame |
| Intel Iris Xe, SDL offscreen OpenGL | 640×460 | 5.93 ms/frame | 5.33 ms/frame |
| Intel Iris Xe, SDL offscreen OpenGL | 1280×800 | 5.38 ms/frame | 5.48 ms/frame |

All runs replayed all 7,200 ticks. The measured difference is within about two
percent in the window path and the larger Iris Xe case; no significant
regression was observed. The Xvfb result measures a virtual X11 window on
llvmpipe, not a physical monitor or Arch desktop. The Iris Xe result is
offscreen and does not measure display pacing or keyboard response. Full logs
are in ignored `analysis/raw/mcr09-followup/perf-ab/`. The baseline variant
used `packed_pixels.assign(pixel_count, 0U)` before the existing loop, which
continues over uncovered pairs and stores covered pairs. The candidate uses
the current per-pixel write, which stores zero for uncovered pairs. Both
variants used this Release replay command (change `--size` for the second
window size):

```bash
cmake --preset release && cmake --build --preset release --target mcr_race_viewer
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=0 \
  build/release/mcr_race_viewer --drive \
    --drive-replay tests/fixtures/mcr09-drive-60s.mcrtrace \
    --size 640 460 --drive-diagnostics
timeout 180s xvfb-run -a \
  -s "-screen 0 1400x900x24 +extension GLX +render -noreset -nolisten tcp" \
  env LIBGL_ALWAYS_SOFTWARE=1 SDL_VIDEODRIVER=x11 \
  build/release/mcr_race_viewer --drive \
    --drive-replay tests/fixtures/mcr09-drive-60s.mcrtrace \
    --size 640 460 --drive-diagnostics
```

The final live-clock Iris Xe validation used:

```bash
timeout 180s env SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=0 \
  build/release/mcr_race_viewer --drive --drive-live-replay \
    tests/fixtures/mcr09-drive-60s.mcrtrace \
    --size 640 460 --drive-diagnostics
```

It processed 7,200/7,200 ticks over 60.007 seconds with zero catch-up drops,
frame-delta clamps, clamped frames or accounting mismatches, averaging 4.06 ms
per frame. The full profile is `analysis/raw/mcr09-followup/run-release-final-iris-live-replay.log`.

### Original-runtime retry boundary

The second authorized bounded retry used a driver-only breakpoint at
`0x42027b` and omitted the GDB operation that previously aborted. It stopped at
the vehicle-selection screen before the race-start gate, so it produced no
driver or camera records. The detailed note is
`analysis/raw/runtime-traces/mcr03/followup/20261112T125827Z-869508/agentC-runtime-sample-retry.md`.
No numeric original position, heading, steering, wheelbase or camera values
were recovered, and none of the native coefficients were calibrated against
the executable.

One final focused attempt used a player-filtered hardware breakpoint at the
entry of `FUN_00408590` (VA `0x408590`), with no GDB `finish`, `step` or `next`.
Static disassembly shows the entry's ECX argument is the entity pointer; the
caller at `0x40852d` sets ECX from EDI, and at the coordinator `0x420275` the
player object is `ESI + 0x234b8`. The bounded command capped output at five
matching samples and requested only position, speed and heading fields. Its
preflight passed (`20261112T161521Z-1010434`); the execution
`20261112T161802Z-1014452` reached A1 and passed the active-clock gate, but the
player-filtered breakpoint produced no sample before the 165-second deadline.
The log reports a clean debugger detach with no live driver-state record. It
cannot distinguish an unhit entry from a pointer-condition mismatch. No further
runtime launch was made. The ISO was mounted read-only, the isolated Wine
runner kept network isolation and bounded cleanup, and post-run EXE/DAT hashes
still match the pinned reference. The local ignored note is
`analysis/raw/runtime-traces/mcr03/followup/20261112T161802Z-1014452/agentC-fun408590-entry-sample.md`.

Validation for this follow-up includes the `native-renderer-ghosting` and
`native-race-projection-local-capture` CTests, the fixture-backed
`vehicle-simulation` test and deterministic replay test, both required CMake
presets, the documentation checker, and `git diff --check`. The local Release
viewer was exercised in Xvfb and SDL offscreen modes. Before recommending
merge, the owner should run
`build/release/mcr_race_viewer --drive --course 0 --model 2 --variant 8` on the
Arch desktop and review near-side tire visibility in both turn directions, steering
release, reverse, camera following, shadow attachment and reset.

## Reconstruction boundary

The portable `mcr::simulation` implementation uses reconstructed plane units,
double precision, a fixed step of `1/120` second, normalized controls, and an
explicit `VehicleParameters` block. Acceleration, reverse transition,
coasting drag, steering response, turn radius, wheel radius, and speed limits
are currently analyst-selected approximations. They are not decompiled game
constants. The native camera adapter supplies an explicitly inferred scale and
heading offset between reconstructed plane coordinates and DAT raster pixels;
no original field-to-camera conversion has been established.

The implementation claims a deterministic, playable native A1 approximation.
It does not claim original physics equivalence. Calibration against captured
driver position, velocity, heading and tile-camera samples remains open, as do
original braking, reverse, left/right-turn, powered-turn and steering-release
reference trials. Ground contact, barriers, suspension and race rules remain
outside MCR-09 and belong to MCR-10.

## Reproduction

From the repository root, first pass the isolated runner smoke, then run the
bounded A1 reference capture with Win32 scan-code delivery:

```bash
bash analysis/scripts/run-mcr03-wine.sh --smoke-only \
  '/run/media/nerver/Asphalt Duell'
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' \
  --course initial --drive-forward --drive-input-method win32-scancode \
  --trace-map-call-entry-during-drive \
  --map-call-entry-drive-after-second 120
```

The probe report and captures are local-only. It verifies the pinned EXE/DAT
hashes and uses the default isolated headless Wine runner.

Launch the native A1 drive and optionally save/replay a local trace with:

```bash
build/dev/mcr_race_viewer --drive --course 0 --model 2 --variant 8 \
  --record-trace /tmp/a1-drive.mcrtrace
build/dev/mcr_vehicle_replay /tmp/a1-drive.mcrtrace
```

The trace is written when the drive window closes. Native screenshots and
traces remain ignored local artifacts; visual PR evidence must be uploaded with
the documented GitHub CLI `--attach` workflow.
