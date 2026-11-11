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
`1/120` second step. A frame accepts at most 250 ms and processes at most eight
steps; excess whole steps are dropped to bound catch-up after stalls.

The scene adapter maps that plane to the DAT raster with a selected scale of 4
pixels per reconstructed unit and a heading offset of `-0.40` radians inferred
from the A1 start-lane direction. The body remains near `(370,220)` while the
camera raster scrolls; dynamic projection recenters posed body bounds and
updates steering/spin wheel geometry. The captured shadow polygon rotates about
the body screen center. Incremental raster updates redraw exposed strips with a
full-render fallback for large jumps; a caller-owned cache reuses the course
lookup tables and decoded tile colors across strip renders. These are native scene choices, not
recovered original transforms.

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

The original/native comparison remains qualitative. The original Up run
establishes forward movement, visible scene progression and changing wheel
spin, but has no numeric vehicle or camera state. No original brake, reverse or
steering trace has yet been captured. Two native wall-clock trials at different
window sizes produced different tick totals because their input holds and frame
stalls were not synchronized; they do not establish resolution independence.
The fixed-tick unit test is the current evidence for render-schedule
independence.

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
