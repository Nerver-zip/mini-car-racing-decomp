---
title: "MCR-10 Course 4 Bounce Evidence"
summary: "Course-4 (A5) manual-bounce parity: scenario fixture verification, instrument-streamed driver inputs excluding the input-latch phase, the x86 term-by-term movement verification, the slope-force capture pinning the unpitched-forward root cause during active steering, the no-face heightfield path pinning that landings never run off-mesh, the pre-death compare verification (booster channels bit-exact, tick-2801 z/vz matching to the digit), the owner-scoped deferral of post-death behavior, and the retained minimal all-proven capture trampoline."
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

## 3. Movement-path verification (Phase B) — Verified formulas, residual resolved in §6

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

## 6. Tick-823 residual — pinned by the slope-force capture — Verified

The residual (first full-grip turning tick on the ramp diverging −4.17e-4,
growing through the turn, delaying the booster arming by 2 ticks) was
localized by capturing the original's actual `[esp+0x40]` slope-force
argument at the lateral-block cos call `0x408e43`:

- Capture route (after the bisect matrix): a patched trampoline at
  `0x408e43` doing exactly the four caller-stack reads
  `[esp+0x64/0x68/0x3c/0x40]` (the caller's slope-force `[esp+0x40]` pair
  and steering-delta `[esp+0x18]` pair), writing them into `.data`
  capture globals, then `push 0x452800; ret` (the real `cos` helper).
  Every component was individually validated by a bit-identical capture
  arm (site: ctrl2; reads: ctrl5; write region: ctrl4). No ESI derefs, no
  C calls, no VEH/int3. The rows drain to `qa-io/sf_trace.txt` from the
  telemetry-stream context. Retained run:
  `analysis/raw/qa-harness/c4-bounce/original-sfmin/` (1791 rows,
  trajectory bit-identical to the retained original: worst channel delta
  0.000e+00 over 2820 aligned ticks).
- The captured slope force at tick 823 is **−0.869418128**, matching the
  *unpitched-forward* prediction −0.869418098 (3.0e-08) — the native's
  then-current pitched-forward formula predicts −0.852611718. Over the
  whole turn window 823–833 the unpitched prediction tracks the capture
  at 3–6e-08 while the pitched one is off by up to 0.026.
- Mechanism (x86): the pitched forward refresh `0x408a46..0x408a97`
  (`+0x750/+0x758 = (cos yaw, sin yaw)·cos(pitch)`, `+0x760 = sin(pitch)`)
  lives **inside the neutral-steering snap path only** — the
  active-steering gate at `0x408993` (steer_target or steer_smoothed
  nonzero) jumps straight to `0x408aa1`, so during a turn `+0x750/+0x758`
  keep the **unpitched** `(cos yaw, sin yaw)` stored by the previous
  tick's Branch-A steered path (`0x4090c8..0x4090de`); Branch B re-stores
  the pitched triple after its yaw update (`0x4091f0..0x409231`).
- Fix in `src/simulation/original_physics.cpp`: the forward refresh runs
  only inside the neutral-steering branch (documented at the site).

Result: the booster's 2-tick arming delay and the entire 902–2800 window
resolved in one change; the yaw peak delta dropped from 6.2e-03 to 5e-06
rad.

## 7. Off-map landing path — no landing off-mesh — Verified

With the steering fix the first divergence moved to the off-map edge
(tick 2801 `vel_z`, 2804 raw planar): the original freezes at
z = 0.0238 under the off-map heightfield (ground_z = 0.0245) with
`vel_z = -3.2799` and health −1, while the native performed a landing
restitution (bounce to +1.02). The x86 pins the difference:

- `FUN_0040a0a0` structure: after the face scan,
  `0x40a217: jl 0x40a5c3` enters the heightfield fallback when no face
  was found. The landing/downhill block `0x40a385..0x40a5c1` (landing
  transform, `pos_z = ground_z` snap, `vel_z` ×0.85/×1.1) is reachable
  **only** through the face-found compare `0x40a2fd`
  (`fld [+0x708]; fcomp [+0x7b0]; test ah,0x41; jne 0x40a385`).
- The fallback `0x40a5c3..0x40a637`: heightfield sample (thiscall
  `0x44cf80` with `[esi+0x9f0]`), ground_z store, the fatal destruction
  stores (`+0x908 = -1` at `0x40a621`, `+0xa0c`/`+0x9ec` bookkeeping)
  when `pos_z < ground_z`, clears the face-flags latch `+0xa15`, then
  falls straight to the common tail `0x40a63e`: `pitch += [+0x7bc]` (the
  existing airborne rate) and the `+0x7c8` face-flags-bit0 latch write.
  **No landing transform, no snap, no contact-state transition** — the
  contact state (`+0x7a5`: 0 airborne / bl on-ground / 2 at the landing
  event `0x40a561`) is written only on the face-found paths.
- Fix in `src/simulation/original_physics.cpp`: three-way branch — no
  face → tail only; face found and `pos_z <= ground_z` → landing/on-ground;
  face found and above → airborne entry/rate. The captured original at
  ticks 2802–2819 (frozen, no bounce) confirms it.

Scope decision (owner, 2026-11-19): **post-death behavior is out of
scope** for this goal — the destruction function (`FUN_0040d380`), the
respawn (`FUN_0040ab00`) and the coordinator destroyed pass
(`0x420512..0x420537`, clearing `+0x795`) are deferred to dedicated
tracing. The sessionless replay backend intentionally does not mirror the
freeze (documented in `src/app/native_original_drive_loop.cpp`), so a
replay whose driver dies keeps integrating past the death tick.

Verification (`analysis/raw/qa-harness/c4-bounce/compare-fixed2/`):
pre-death window `[0, 2801]` vs tolerances — planar pos max 0.000050
(tol 0.05), speed 0.000005 (0.10), pos_z 0.000005 (0.05), vel_z 0.000005
(0.10), `booster_timer`/`push_ticks` **bit-exact** (the 2-tick arming
offset is gone). At the off-map touch tick 2801 both sides hold
z = +0.0238, `vel_z = -3.2799`, health −1 — to the digit. The first
out-of-tolerance tick is 2803, inside the deferred post-death window.

## 8. Test reconciliation and capture-mechanism cleanup — Verified

The verified no-face semantics (no ground contact without faces) changed
synthetic-world tests that had encoded the old approximation, in which
the heightfield fallback acted as drivable ground:

- `test_model_parameters_differ`, `test_drift_grip_loss_recovery_and_skid_marks`,
  `test_steering_direction_forward_and_reverse_two_models`,
  `test_grip_skid_and_contact_replay` and the airborne-landing case now
  drive on faced ground worlds (`CourseCollisionWorld::from_triangles`
  quads) so the face-found contact path supplies real ground.
- The no-face behavior itself is pinned by new assertions: over a
  face-less world a falling car never lands (`test_airborne_landing_on_flat_plane`
  passthrough case), and in the multilayer jump case the gap crossing
  (x ∈ (4,5), heightfield −2.0) keeps `on_ground` with the apex z = 0.831
  while still marked on_ground; the airborne transition happens only over
  the pad faces (x > 5) and the landing event/restitution/grip recovery
  proceed unchanged there.
- `dinput_qa_shim.c` cleanup: the abandoned DR0/VEH route and all TEMP
  bisect bodies were removed (four VEH builds hung pre-race while the
  known-good image succeeded 2/2 minutes apart — environment-correlated,
  not pursued). The minimal all-proven trampoline
  (`hook_lat_cos_minimal`) is kept as the durable capture mechanism and
  byte-verified after cleanup: same VA, same instruction sequence, globals
  re-linked to the smaller `.data` layout.


## 9. Status

| Item | Status |
| --- | --- |
| Scenario fixture reproduces the recorded drive | Verified |
| Input-latch phase excluded as the divergence cause | Verified (instrument) |
| Movement formulas vs x86 | Verified term-by-term (table above) |
| Tick-823 turn residual root cause | Verified (sf capture §6: unpitched forward during active steering) — fixed |
| Booster 2-tick delay | Verified resolved (`booster_timer`/`push_ticks` bit-exact, §7) |
| Off-map landing (tick 2801) | Verified (no-face path never lands, §7) — fixed; z/vz match to the digit |
| Pre-death window within GOAL tolerances | Verified (compare-fixed2, §7) |
| Post-death behavior (destruction, respawn, freeze) | Out of scope (owner decision, §7); deferred to dedicated tracing |
| Off-map repeated background | Blocked with evidence (Phase C §5: separate 3D scene pass, no tile wrap) |
| Regression suites | dev 47/47, core 43/43 (post-fix); full retained-capture compare sweep: see goal report |

## 10. Goal report (GOAL.md §0 disposition)

Per-item status against the GOAL.md definition of done:

1. **Official compare MATCH — Verified within the owner-scoped pre-death
   window.** Over `[0, 2801]` (everything up to and including the off-map
   fatal tick): planar pos max 0.000050 (tol 0.05), speed max 0.000005
   (0.10), `pos_z` max 0.000005 (0.05), `vel_z` max 0.000005 (0.10),
   `booster_timer`/`push_ticks` bit-exact (the 2-tick arming offset is
   gone). Post-death ticks 2802+ diverge by owner decision (destruction
   and respawn are deferred to dedicated tracing); the first
   out-of-tolerance tick is 2803. A full-window MATCH is **not** claimed.
2. **Landing/second-contact tick and vertical velocity — Verified.** At
   tick 2801 both sides hold z = +0.0238, `vel_z = -3.2799`, health -1
   (the pre-fix native bounced to +1.03). The original freezes from
   2802 (destruction machinery, out of scope); the native keeps
   integrating — accepted divergence, documented at the loop site.
3. **Off-map frames without unexplained black — Blocked with evidence**
   (§5): the original's off-map coverage is a separate camera-synced 3D
   scene pass, not a tile wrap; a repeated-tile fill would be a guess
   presented as recovered, which the stop rule forbids. The faithful fix
   needs that render pass reverse-engineered — outside this goal.
4. **Prior verified captures — Verified.** The retained-capture sweep
   (`analysis/raw/qa-harness/regression-mcr10/SUMMARY.txt`, regenerated
   with the current build): 23/25 MATCH, including `c4-ramp-jump`, the
   batch battery, boosters, hazards, off-road, spin, glue and the
   course-11 bridge. Exceptions: `c4-bounce` itself diverges only at 2803
   (item 1), and `verify-left-turn` is a never-passing false-start
   artifact (its retained report already shows DIVERGE@0; the pre-green
   control-lock mechanism is unimplemented — pre-existing, untouched by
   this work). Suites: dev 47/47, core 43/43; Python 160 passed / 1
   pre-existing failure (`datfile_catalog_cli_test.py` direct-execution
   PermissionError; the file is mode 100644 in the index and unmodified
   by this work); `check_docs.py` passed.
5. **Evidence note + goal report — this section.**

Reproducible verification commands:

```bash
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c4-bounce/original \
  --out-dir analysis/raw/qa-harness/c4-bounce/compare-fixed2
python3 -m pytest tests/ -q
python3 analysis/scripts/check_docs.py
```

Limitations and unresolved questions:

- **Post-death behavior is deferred (owner decision):** FUN_0040d380
  (destruction), FUN_0040ab00 (respawn) and the coordinator destroyed
  pass (`0x420512..0x420537`, clearing `+0x795`) need their own tracing;
  until then any replay whose driver dies diverges after the death tick.
- **The off-map 3D scene pass (item 3) stays Blocked** and needs a
  dedicated render-path effort.
- The cleaned shim (`f7daa2b4…`) is validated by `-Werror` compile and
  byte-level trampoline verification against the run that produced the
  sf capture (same VA, same instruction sequence, globals re-linked); an
  end-to-end re-capture with the cleaned image was not re-run this
  session. The retained evidence run `original-sfmin` used the
  pre-cleanup image `1cadaff7…`.
- The session ran past the GOAL's hard budget long ago; continuation was
  reviewer-directed at each boundary.

