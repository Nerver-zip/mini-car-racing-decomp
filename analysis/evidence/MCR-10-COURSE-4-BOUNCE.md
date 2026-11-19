---
title: "MCR-10 Course 4 Bounce Evidence"
summary: "Course-4 (A5) manual-bounce parity investigation: scenario fixture verification, instrument-streamed driver inputs that exclude the input-latch phase as the divergence cause, the x86 term-by-term verification of the movement path, the residual localization to the first full-grip turn tick on the ramp, and the reusable 512-byte v2 telemetry diagnostic record."
category: evidence
status: current
tags:
  - mcr-10
  - course-4
  - bounce
  - qa-harness
  - telemetry-v2
---

# MCR-10 course-4 bounce (c4_bounce_replay) evidence

Binary `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Retained captures: `analysis/raw/qa-harness/c4-bounce/original/` (v1
256-byte telemetry) and `analysis/raw/qa-harness/c4-bounce/original-v2diag/`
(v2 512-byte diagnostic telemetry; bit-identical trajectory to the v1 run).

## 1. Scenario fixture verification (Phase A) — Verified

`analysis/qa_harness/scenarios/c4_bounce_replay.json` (58 spans, 2820 ticks)
against the owner's recorded drive
(`/tmp/c4-bounce.mcrtrace`, 3131 steps, initial digest `2aa373679e4fb01`):

- The scenario spans reproduce the recorded trace transitions exactly on
  `[0, 2820)`: every mask built from the spans equals the trace's
  `(steering, throttle)` at the same tick (58/58 spans, 0 mismatches).
- Replaying the re-contexted recorded trace through the current dev build
  verifies **all 27 recorded checkpoints and the final state digest**
  (`original_replay_playback=steps=3131 ... status=verified`), including the
  checkpoints at 2400/2520/2640/2760 that cover the huge bounce flight.
- The owner's `/tmp/c4-bounce.csv` was produced by a different build/run
  (release binary of Nov 18 10:28 predates the physics-fix commit 19:53);
  its rows differ from any deterministic replay at the 3e-4 level and it is
  **not** the canonical fixture. The recorded trace is.

Observed. The scenario is the canonical input contract for the retained
original capture.

## 2. Input-latch phase is excluded (Phase B) — Verified (negative result)

The suspicion was that irregular manual transitions (ticks 853, 863, 1079)
mis-phase the 6-tick input latch. They do not:

- The original polls input on the same grid the native latches:
  `driver_steer_i8`/`driver_throt_i8` transition exactly at ticks
  792, 798, 822, 834, 858, 864 (all multiples of 6) in the original
  telemetry, matching `FUN_00447f50` -> `FUN_0040d2b0`'s every-six-tick call.
- The shim-injected `input_mask` per tick equals the scenario spans, and the
  native replay applies the identical per-tick `(steering, throttle)`.
- The first mid-grid right turn (span 789..797, latch 792, sliding branch)
  matches the original to ~1e-6 over its whole window.

Instrument confirmation (v2 channels below): at tick 822 the original's
driver fields read `slope_magnitude=0.2920816242694855` (bit-identical to the
native face-27 magnitude), `slope_azimuth=0.0`, `gravity*mass=3.0000001`
(float32 3.0), `steer_sensitivity=12.0`, `nominal=3.3582966`,
`dt_scale=1.0`, mini-push counter 0, wall-drag timer 0, skid mode inactive,
lateral candidate `-7.042` (matches the decoded `120*v_lat/4` evaluation).
Every input the tick-823 movement step reads is bit-equal to the native's.

Observed. The 2-tick booster arming delay (original tick 852 vs native 854)
is a downstream consequence of a small position offset, not an input-phase
artefact.

## 3. Movement-path verification (Phase B) — Verified formulas, residual unresolved

Every movement term in `FUN_00408590` was re-verified against the pinned
binary this session (RVA table):

| Block | RVA | Verification |
| --- | --- | --- |
| 3D speed recompute into `+0x730` | `0x4086ed..0x40874a` | `sqrt(vx^2+vy^2+vz^2)`; the native's per-tick recompute is faithful |
| `+0x870/+0x874` mini-push | `0x408629..0x408688` | streams 0 all run; ruled out |
| booster push application | `0x40868e..0x4086ed` | inactive until tick 852 in both |
| speed-ratio steering blend | `0x408aa1..0x408b00` | `ratio = speed/nominal` (min 1), `k = 0.5*ratio + 1.2*(1-ratio)`, `delta = smooth * sens * (-0.017508848) * k` |
| slope drive force `[esp+0x40]` | `0x408b55..0x408c1e` | `f3 = gravity*mass*mag` (rounded to float32 at `0x408bd0`), `T1 = (fwd . az)*f3`, `T2 = cos(yaw+delta-az)*f3`, `sf = (T1+T2)/2` with `[0x45c3f0]=2.0` |
| cubic drag + rolling resistance | `0x408c28..0x408c9f` | `(k_drag*v^3 + k_roll)/120 * surface_drag`; k_drag is the double 0.1; k_roll's streamed low dword shows the float32-widened 0.08 (0.0799999982), a 1.8e-9 relative difference |
| steering scrub | `0x408d09..0x408d45` | `|sin(delta)| * v / 120`, gated `delta != 0 && !airborne` |
| loss clamp + scrub scale | `0x408d49..0x408db5` | `dv_loss = min(v, dv_loss)`, `vel *= (1 - dv_loss/v)` |
| gravity / pos_z | `0x408dbb..0x408e1d` | `vel_z -= gravity*mass*dt/120`, `pos_z += vel_z*dt/120` |
| lateral candidate / grip gate | `0x408e23..0x408ea4` | `a_lat = 120*v_lat/4`, grip cleared when `|a_lat| > lat_threshold` (the FCOM polarity reads C0=1 iff ST0<src) |
| Branch A drive + ICR arc | `0x408ecc..0x409108` | `dv = (thr*top + sf)/120`, `vel += dv*fwd`, `H = hypot`, sign flip only under reverse, `d_theta = H*dt/120/radius`, arc rotation about the ICR center, unpitched forward re-store |
| face selection + slope fields | `0x40a0a0..0x40a30d` | first candidate always taken, later candidates within 0.05 of prev ground_z replace (last match wins); `+0x8ac <- face+0x18` (mag), `+0x8b0 <- face+0x14` (az), `+0x7b8 <- face+0xc` (layer) |
| pitch/roll targets | `0x40a24f..0x40a30d` | `-atan((fx*cos_az + fy*sin_az)*mag)`, `-atan((fx*sin_az - fy*cos_az)*mag)` over the truncated-to-float forward |
| downhill vel_z forcing | `0x40a508..0x40a561` | `if (vel_z < -(vel . az_dir)*mag) vel_z := downhill` (fires on the ramp); then `vel_z *= 0.85` (positive) and `*= 1.1` — reproduces the original's `vel_z@823 = 0.34220211*0.935 = 0.31995897` exactly |
| face slope loader | `FUN_0044c6f0` face loop | `N = (v1-v2) x (v0-v1)` normalized, `face+0x18 = sqrt(nx^2+ny^2)/nz`, `face+0x14 = atan2(ny,nx)`; the native's `(v1-v0)x(v2-v0)` with an up-flip is sign-equivalent in every consumer |

Ruled out as the tick-823 residual source: barrier collision
(`FUN_00409650` resets grip on resolution; grip stayed 1), pairwise car
collision (`FUN_0040d9b0`; single-car Zeitfahren), scene objects
(`FUN_004117c0`), the `FUN_0040b460` skid-path mini-push re-arm (counter
streams 0), and every rdata constant read from the image
(`0x45c3f0`=2.0, `0x45c448`=float -0.0175088476, `0x45c458`=1.2, ...).

Residual characterization (observed): straight-line full-grip ticks match to
~3e-6 per tick. The first full-grip *turning* tick on the ramp (823) shows a
per-tick speed residual of `-4.17e-4` — equivalent to a 6.1% larger slope
force or a 10% larger loss term — growing ~`-6e-4` per tick through the turn
(824..833). Exact-input simulation from the original's own streamed state
predicts `H@823 = 1.187811625`; the original produces `1.187394738`. The
arc (delta/wheelbase), lateral candidate, drag on straight ticks, and
vel_z forcing are each independently confirmed, so the residual sits in an
operation of the turn path whose exact x86 mechanism is **unverified** —
every decoded instruction matches, and no streamed input differs.

Unresolved question: the tick-823 turn residual. The next lever is a
mid-function hook streaming `[esp+0x40]` (the slope-force value) at
`0x408ee0`, which requires a new shim patch site rather than the existing
callsite hooks.

## 4. v2 telemetry diagnostic record — Verified (new capability)

The QA shim now streams 512-byte v2 records (`QA_TELEM_VERSION 2`): the v1
256-byte prefix is layout-identical (only the version word differs, which is
how readers dispatch), and the trailing channels carry
`car+0x8ac` (slope magnitude), `car+0x8b0` (azimuth), `car+0x8c0/0x8bc`
(gravity/mass factors), `car+0x868` (base accel), `car+0x860` (lat
threshold), `car+0x850/0x858` (k_drag/k_roll; note these are doubles — the
v2 float channels read their low dwords), `car+0x848` (top speed, double),
`car+0x86c` (steer sensitivity), `car+0xaa8` (nominal), `car+0x8a4`
(dt scale), `car+0x870/0x874` (mini-push), `car+0xa00` (slip),
`car+0xb88` (lateral candidate), `car+0x8f8` (wall-drag timer),
`car+0x7c8` (surface index), `car+0x970/0x978` (skid mode/counter).
`analysis/qa_harness/telemetry.py` parses both record sizes (version-gated)
and `export_csv` appends the channels; `mcr_qa_harness.py` records
`telemetry_semantics: 3` for v2 captures. The retained v1 capture parses
unchanged.

Reproduce the diagnostic capture:

```sh
python3 analysis/scripts/mcr_qa_harness.py capture-original \
  --scenario analysis/qa_harness/scenarios/c4_bounce_replay.json \
  --course 4 --model 2 --variant 8 --iso /mnt/asphalt \
  --out-dir analysis/raw/qa-harness/c4-bounce/original-v2diag \
  --rebuild-shim
```

## 5. Off-map background (Phase C) — wrap hypothesis disproven with evidence

The GOAL's Phase C premise was that the original "fills the screen by
repeating/wrapping the course tile map". Four independent probes refute a
tile-map wrap and localize the original's off-map coverage to a different
render pass:

- `FUN_0044bd80` (single call site `0x421718`) is the course tile blitter:
  rows addressed by round-toward-zero `map_y/16`, clamped to `[0, 511]`;
  columns gated by each row's populated `[first, last]` cell range from the
  loader tables (`[course+0x810]` counts, `[course+0x610]` pointer lists);
  cells outside a row's populated range are **skipped** — no wrap, no
  modulo, no edge repetition at the blit layer.
- The camera projections `FUN_00424bf0`/`FUN_00424c30` are affine
  world-to-raster maps (coefficients at `ctx+0x1ac10..0x1ac2c`, minus
  viewport-half fields at `[coord+0x41068]/[coord+0x4106c]`, rounded via
  `ftol` after +0.5) — **no wrap**.
- The v2 telemetry streams the original's raster camera
  (`engine+0xbfb8+0x3d8/+0x3e8`). At tick 2670 it is `(4532, 706)` px =
  tile-map rows 44..72 for the 460px screen. The DAT course-4 tile map has
  **empty rows 40..54** (bounds table `[-1..0]`) — the top ~40% of the
  screen has no tiles to draw at that camera, at tick 2804 rows 59+ are
  populated but tick 2670's top band is not.
- The original's frames at 2670/2671/2672 are fully covered and **scroll
  with the camera** (~7 px/tick horizontally, whole screen, including the
  empty-row band) — the content is live, not stale backbuffer.

Conclusion (observed): the original's off-map coverage at the captured
ticks is not the tile raster at all — it is a separate camera-synced 3D
scene pass drawing the course surface beyond the tile map. The native's
black band at tick 2670 corresponds exactly to the empty tile rows (rows
0-183 of the frame ≈ the unpopulated map rows 44-55; the native's lower
half matches the populated rows 56+). Replacing that with a generic
repeated-tile fill would be a visual guess, not a recovered rule — per the
GOAL's stop rule this is reported as **Blocked with evidence** rather than
implemented as an approximation. The faithful fix is the original's 3D
course-scene pass, which is outside this goal's scope.

## 6. Status

| Item | Status |
| --- | --- |
| Scenario fixture reproduces the recorded drive | Verified |
| Input-latch phase excluded as the divergence cause | Verified (instrument) |
| Movement formulas vs x86 | Verified term-by-term (table above) |
| Tick-823 turn residual root cause | Blocked (next: mid-function `[esp+0x40]` hook) |
| Booster 2-tick delay | Explained as downstream of the residual; fix pending on the residual |
| Off-map repeated background | Not started (first decode recorded above) |
| Regression suites | dev 47/47, core 43/43, Python harness suites OK, `check_docs.py` OK |
