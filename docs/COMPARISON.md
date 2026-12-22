---
title: "Fidelity Verification Methodology"
summary: "Defines evidence levels for original comparison and current MCR-06, MCR-07, MCR-09, MCR-10, MCR-12, and MCR-15 fidelity boundaries. Consult it before claiming that anything matches the original."
category: methodology
status: current
tags:
  - fidelity
  - verification
  - comparison
---

# Fidelity verification methodology

Four different statements are easy to conflate. Keep them apart in code
comments, evidence notes and PR text:

1. a **test passes**;
2. a feature is **implemented**;
3. a subsystem produces a **plausible** result;
4. a subsystem **matches the original**.

Only (4), established at the level stated, justifies a fidelity claim.

A prepared canonical world-41 replay of a naturally destroyed Keep car
matches sampled XY/planar velocity within `1e-6` and health exactly for 119
inactive updates, then matches XY/Z/yaw/pitch within `1e-6` and health at
the first post-activation update. Original wheel anchors and edge identity
were not captured, so the replay prepares approximate anchors. It does not
establish full-vehicle or other-world parity. See [Keep carrier loss and
respawn](../analysis/evidence/MCR-12-FUN-KEEP-CARRIER-LOSS.md#natural-respawn-position-sample).

## Classic is the side that is compared

Compare the original with the Classic experience only: 640x480, every
Enhanced graphics feature off. The Enhanced features redraw the game at the
output resolution, with a wider view and enhanced art, so their pictures
differ from the original by design. Compare them with Classic instead, and
do not count that as evidence of fidelity.

## Verification levels

Claim the highest level actually reached, name the cases compared, and say
what was not compared.

| Level | Name | Question answered | Typical evidence |
| --- | --- | --- | --- |
| 1 | Artifact identity | Are we looking at the supported build? | SHA-256 of `AsphaltDuell.exe`, `datfile.dat`; see [artifact inventory](../analysis/evidence/ASPHALT-DUELL-ARTIFACTS.md). |
| 2 | Format equivalence | Do parsers read the binary layouts correctly? | Bounds checks, field interpretation, round-trips, synthetic and canonical-asset tests against [format specs](../formats/README.md). |
| 3 | Behavioral equivalence | Do recovered formulas and state transitions give the original's numbers? | Fixed-point/rounding vectors, state-machine replays, deterministic outputs compared with traced original values. |
| 4 | Persistence equivalence | Do serialized files/state match? | Compare original and native save bytes or fields. The [first Championship promotion](../analysis/evidence/MCR-15-PROGRESSION.md#uninterrupted-single-player-league) matched the 614-byte campaign block. |
| 5 | Observational equivalence | Does runtime behavior match under controlled inputs? | Frame/pixel, silhouette, texture/material, timing, movement, collision, state-transition comparison against isolated original runs. |

Level 3 does not imply level 5: correct helpers can still be fed wrong state
by their caller. See the orchestration rules in
[WORKFLOW.md](WORKFLOW.md#low-level-reconstruction-rules).

## Status words

The MCR-06 vocabulary is reused unchanged. Historical results are not
redefined.

| Status | What it proves | What it does not prove |
| --- | --- | --- |
| `PASS` | The named check executed and met its stated criterion for that input. | Original-renderer parity, unless the check itself is a comparison with original data. A pipeline `PASS` only says the stage ran. |
| `FAIL` | The criterion was not met. | Which side is wrong; investigate before changing either. |
| `NOT_COMPARED` | No comparison with original data was made. | Nothing about equivalence in either direction. |
| `NOT_APPLIED` | The reconstructed behavior is not applied by the viewer/implementation. | That the behavior is unimportant; it is a known gap. |
| `UNVERIFIED` | Claim rests on inference or on a single unreproduced observation. | — |

## Tolerances

A tolerance is allowed only when it is stated with its justification, for
example: "within one RGB channel level after the observed RGB565 horizontal
resolve" or "within one coordinate unit" (generated wheel vertices). State
which comparison used it. Do not describe a tolerance-bounded result as exact,
or a visually similar result as pixel-equivalent. Frame-unlocked samples
(captures not synchronized to a frame) bound only what they sampled.

## State comparisons

Use the [state oracle](QA-HARNESS.md#differential-state-oracle) for covered
simulation changes. Report the schema, capture identity, entity count,
tick range, render stride and policy. Separate strict original repeats,
single-step function comparisons, prepared windows and independent
closed-loop runs. Only the latter establish accumulated behavior for the
sampled inputs. An exact projection can still omit state. Preserve both
the first bit difference and the first out-of-budget difference.
`DIVERGED` fails the criterion. `INVALID` and missing-media skips leave the
comparison unverified. See [the current battery](../analysis/evidence/QA-STATE-ORACLE.md)
for the expanded field scope. Historical trajectory results below retain
their original criteria.

Report `oracle-suite` profile, selected and required counts, and the
`certified` flag. A bounded grid pass covers the fields and ordered
events present in its projection. The [N1 results](../analysis/evidence/QA-STATE-ORACLE.md#n1-cosmetic-sequence-and-intermediate-contact-states)
include a zero-damage event that resets attribution. Final health alone
cannot validate this transition. Original repeats establish determinism
of their recorded projection. They do not measure the native simulation.

The [Versus handoff](QA-HARNESS.md#recorded-versus-decisions) reports
observation, command and physics differences separately. P1 replay
tests the effect of the recorded decisions. A candidate algorithm needs
its own offline decision comparison. [MCR-14](../analysis/evidence/MCR-14-CPU.md)
requires separate original-input, native-input and autonomous results.
Exact controller bits can expose arithmetic differences inside a tolerated
position error. The original command comparison alone cannot certify a live controller. Native substitution uses strict
bits and ordered events, including the deliberate one-tick change.
Upgrade case E2 is an isolated comparison of original arithmetic with
native parameters. Keep garage purchases and live driving separate.
The [N2 and E3 checks](../analysis/evidence/QA-STATE-ORACLE.md#two-driver-actions-and-recovery)
pair natural two-driver runs with strict single-step credit tests. Count
the first controllable tick, cause, clock, latch and point separately.
A synthetic barrier amount only exercises the downstream branches.

For [shared state](../analysis/evidence/QA-STATE-ORACLE.md#shared-state-and-equipment),
preserve global slot order, including replacement by the last shot,
and pair order within the tick. Grid body fields use the declared
`1e-6` absolute limit only on the selected continuous quantities.
Shot floats retain the prepared replay limit of `2e-5`. IDs, masked
contacts, selected targets and triangle vertices, inventory transitions,
scores, caller order and RNG words require exact agreement. Keep both
the first bit difference and the first failure in the report. Count
the two Keep grids as one process per launch. Report artificial allocator
trials separately from observed peak occupancy. Each readiness row lists
its dependencies in [the registry](../analysis/qa_harness/oracle_suite.py).
Every mandatory case must pass on the same candidate.

## Recording a comparison

Put the method, inputs, binary hashes, run identity and result in an
`analysis/evidence/` note ([TEMPLATE.md](../analysis/evidence/TEMPLATE.md)).
Update the row in [FUNCTION_MAP.md](FUNCTION_MAP.md) and any
[deviation](DEVIATIONS.md) the comparison reveals. Report divergences; do not
hide them.

## MCR-15 Championship evidence boundary

The Championship route is implemented across Single Player and local
split-screen. Code coverage and menu reachability establish implementation,
while original comparison remains case-bounded. See the current
[roster and launch matrix](../analysis/evidence/MCR-15-ROSTER.md),
[prepared restore comparison](../analysis/evidence/MCR-15-RESTORE.md),
[Moon findings](../analysis/evidence/MCR-15-MOON.md), and
[frontend smoke record](../analysis/evidence/MCR-15-SMOKE.md).

The first-race matrix compares Easy, Medium and Hard across two independent
original runs and the native candidate for 481 ticks. The projection covers
80 motion fields per tick and 483 samples of 232 equipment and event fields.
The [CPU comparisons](../analysis/evidence/MCR-15-ROSTER.md#recorded-and-live-controllers)
separate replayed commands from live decisions across 28 opening pairs.
The comparison checks 95,036 controller samples including initialization.
[Prepared League H comparisons](../analysis/evidence/MCR-15-MOON.md)
passed on DAT 35–39. Each includes one independent strict original repeat
and a 481-tick native comparison. For 36–39 the original loader substituted
one resource on the same grid. These launches do not establish natural
original progression, later laps or long airborne trajectories.

The [local launch matrix](../analysis/evidence/MCR-15-LOCAL.md#local-opening-matrix)
checks all twelve seat-count and difficulty combinations through tick
480. The first native comparison bounded motion error at `2.221e-16`. The
[34 registered frames](../analysis/evidence/MCR-15-VIEWS.md) match
every RGB565 pixel. The oldest two-player Easy run supplies one frame
at tick 489. These samples cover the first start only.

Native frontend smoke routes cover Single Player New, prepared and earned Load, the
post-race results/rating path, a next-race menu, and one-to-four-player local
entry. Private-Xvfb checks observe the same X11 top-level window ID on tested
routes. Separate [Wayland tests](../analysis/evidence/MCR-15-WINDOW-LIFECYCLE.md)
check surface and toplevel identity on two virtual outputs. Physical
multi-monitor placement remains unverified. The [A2 preview check](../analysis/evidence/MCR-15-VIEWS.md#next-course-preview)
matched 51 full preview rectangles, with A1 as a negative control. A
whole-screen comparison additionally needs the menu chrome, driver
details, animation phase and pointer.

The [archived Versus frontend](../analysis/evidence/MCR-15-DIRECTION.md#archived-frontend-comparison)
showed Wrong Way during forward driving on course 0 at tick 453.
The MCR-15 build showed Last Lap with identical inputs. Its direction
counter matched the pinned original through tick 480. The original
comparison covers simulation state. The HUD comparison covers the two
native builds. The owner subsequently retested the current build and
confirmed the reported warning was resolved. The [prepared Moon flight
controls](../analysis/evidence/MCR-15-MOON.md#prepared-flight-and-object-controls)
compare the airborne, landing, pad and object paths with a controlled
contact plane. A natural pad encounter needs its own trace.

The [input-only Easy finish](../analysis/evidence/MCR-15-ACCOUNTING.md#input-only-finish-and-settlement)
matched the visible table, human balance, runout and 481 motion samples
of the next race. The [paired ledgers](../analysis/evidence/MCR-15-ACCOUNTING.md#completed-paired-comparisons)
check pickup recipients, matrix events, awards, ratings and balances.
The [interrupted leagues](../analysis/evidence/MCR-15-ACCOUNTING.md#ten-race-cancellation-controls)
check ten cancellations each for Single Player and two local players.
The [first Easy promotion](../analysis/evidence/MCR-15-PROGRESSION.md#uninterrupted-single-player-league)
matched the original save area. [Two local promotion pairs](../analysis/evidence/MCR-15-PROGRESSION.md#natural-local-promotions)
matched through the first 481 samples of B. On Hard, Charlie remained
in row 2 and was the only human to continue. Single Player
[victory](../analysis/evidence/MCR-15-ENDING.md#single-player-victory-from-an-earned-save)
and [defeat](../analysis/evidence/MCR-15-ENDING.md#single-player-defeat-from-an-earned-save)
from earned saves matched 202648 and 293374 updates, respectively,
including the terminal film decision and dispatch.
The [prepared film comparison](../analysis/evidence/MCR-15-ENDING.md#ending-decoder-comparison)
matched all 111,767,040 ending pixels. Desktop season playback, original
terminal calls and the independent decoder comparison measure different
parts of that route.

The [full-season protocol](../analysis/evidence/MCR-15-SEASONS.md#full-season-comparisons)
starts from New with keyboard masks and garage choices. Three Easy
campaigns reached 80 settlements each. Original and native simulations
agreed on awards, standings, promotion and terminal outcomes over
4,163,913 updates. The largest motion difference was below
`8.25e-13` under the `1e-6` absolute policy. The separate lunar
projection had zero numerical error with reported signed-zero
differences. Film 359 ran for the solo and two-player victories.
Eliminating both local drivers led directly back to the frontend.
Earlier truncated recordings support diagnosis only.

## MCR-10 skid raster record boundary

Static x86 evidence for pinned `AsphaltDuell.exe`
(`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`)
establishes a 5,000-entry 2×2 raster-record pool, the shared 15-bit random
recurrence, per-record lifetime `3600 + floor(600*r/32767)`, RGB565 mark color
`0x2104`, and the final 1,200-tick fade. Native helper tests now cover those
bounded formulas, replacement order, expiry, and mask composition; the viewer
ingests line emissions per fixed simulation step.

The helper checks give a bounded **PASS** for the statically specified line
walk, mask handling, lifetimes and compositing, not observational equivalence.
One narrower behavior is a known **FAIL**: native `NativeSkidRasterPool` has a
private zero-seeded LCG, while the original draws from global
`DAT_00470c4c`, which has non-skid callers too. The resulting per-race random
sequence and pixel effect have not been measured. The first per-wheel phase,
live span table and destination surface at original composition time remain
unresolved, and no synchronized low-traction original/native capture exists;
full runtime visual parity is **UNVERIFIED**. See the
[MCR-10 QA matrix](../analysis/evidence/MCR-10-QA-MATRIX.md) and
[vehicle-physics evidence](../analysis/evidence/MCR-10-VEHICLE-PHYSICS.md).

## MCR-08 provisional composition

The native race viewer composes the decoded course raster and a DAT vehicle in
one window. For one A1 state the source projection reproduces all 198 captured
body and wheel vertex records and the observed `(285,202)..(370,238)` bounds.
The original screenshot and native render are not frame-locked; face visibility
and shading still differ. The A1 course runs select the observed dark palette
and the captured ground quad reproduces the 539-pixel stationary footprint;
per-face lighting and full-frame pixel parity remain unverified. Other
vehicle and course selections reuse the A1 view diagnostically, without an
observed original pose for those combinations. The three A1–A3 background
comparisons remain exact for their respective captured raster cameras; they
exclude vehicles and HUD. See [MCR-08 evidence](../analysis/evidence/MCR-08-RACE-SCENE.md).

## MCR-09 drivable A1 simulation

The pinned executable's race loop and input call path were checked at
instruction level. One bounded isolated Win32 scan-code Up hold confirms that
the canonical A1 car moves, the scene advances to a later road position, and
wheel spin changes. The run did not capture driver position, speed, heading or
camera coordinates, so it supplies qualitative support for forward movement
only. Braking, reverse, and left/right steering have not been compared with the
original.

The native viewer demonstrates forward acceleration, coasting, steering,
braking/reverse, raster follow, moving body/wheel pose, and a shadow rebuilt
from the captured quad through an inferred matrix-conjugated pose. A DAT-derived
axle-midpoint anchor and an estimated ground-plane shadow pivot keep the body and shadow attached during rotation while
preserving the captured zero pose and stationary footprint. The native
renderer refreshes uncovered packed pixels each frame; its sequential-pose
regression passes with the shadow both disabled and enabled.
The A1 drive path now applies the original per-face fixed-point lighting
arithmetic using fields captured in one stationary A1 draw. It reuses those
fields for inferred moving poses; neither moving light-field nor frame parity
has been established. Course code-1 runs separately darken vehicle spans.

The original rendering path was traced in the pinned executable. `FUN_00413e40`
(RVA `0x13e40`, Evidence `ev_7b013c2caacf256732b699ba447896de0f9a1c9d144d4767026400bfbe6af3db`)
reads the signed face marker at `0x413ea3`, prepares its group matrix through
`FUN_00416470` at `0x413ebc`, applies the signed normal dot and arithmetic shift
at `0x413eed`, and applies the high-nibble face exception before rejecting
backfaces. `FUN_00414140` (RVA `0x14140`, Evidence
`ev_270d1a3fb5248eb84c4e3ac0ddd41c69ce8980a02e4fd7eadd7f56222b0f6a19`)
orders visible faces by integer average projected depth for span painting;
the original race path does not use a per-pixel Z buffer. These traces use the
hash-pinned EXE named above. The native path now implements an approximation
of this face gate and painter order, replacing the unsupported whole-side
selector and race-frame Z test.

The actual comparison remains limited. The black resolution margins were
cropped before visual review. The original start and moving side crops show two
main tires; the corresponding native start and stationary side crops also
show two, while body shape, scale, shading, shadow and edge detail visibly
differ. The poses and cameras are not frame-matched, so this is a wheel-count
sanity check only. The stationary native sweep from 0° through 360° in 45°
steps requires two substantial tire regions at the seven oblique/side headings
and none at the two end-on headings. At 45°, all four groups still own 8–20
pixels; at 225°, they own 4–10. The zoomed native end-on crops show no
recognizable tire discs, but the fragments are still rendered. A region must
own at least 40 logical pixels to count as substantial, so this threshold can
hide small artifacts and cannot establish original visibility. At the 90° and
270° views, one substantial group per axle remains.

A separate 1,086-tick native drive reaches 360.025° and leaves the A1 road.
Its corrected cropped Xvfb images show two main tires in the sampled side
poses. The earlier 20° report of three substantial wheel groups was caused by
using raw DAT face byte +31 as a runtime marker, which rotated and culled body
faces. The traced marker mapping now uses zero for source faces and 1–4 for
generated wheel faces; the same-tick crop restores the body, and the current
native 37-sample sweep reports at most two substantial regions. A 40-logical-
pixel owner threshold remains a native heuristic, not an original visibility
rule. The original has no frame-matched 360° capture. The separate original
Up+Left side-view sample and current corrected native side pose both show two
tire discs, while body silhouette, scale, perspective, shading, shadow and edge
detail differ. The native circle leaves the road. Native 0°/360° equality establishes loop
closure only; rotated original wheel visibility, course following and full-
frame parity remain unverified.
DAT 261 gives a wheelbase estimate of
8.7593 map units. Tire radius is estimated by applying that same scale to the
DAT radius-to-axle-span ratio, yielding 1.0094 map units. The projected vertical
ring RMS is 1.0671 units but mixes vertical/lateral projection and is not a
physical radius measurement. These geometry estimates do not calibrate original
physics or movement scale. A short fixture checks mirrored turns, steering
release, stable projection anchoring and reset. The maximum-steer 360° path
leaves asphalt; the images are native states, not frame-synchronized original
comparisons. The camera scale and heading basis, movement parameters and dynamic
shadow remain inferred; no numeric original/native vehicle error metric is
available.

Graphics-free tests show deterministic replay for identical fixed-tick inputs
and equal final state under 60 Hz and 144 Hz render schedules when both schedules
process the same simulation ticks. This is a property of the native simulator,
not evidence that the original uses the same movement equations or handles
render stalls the same way. The native clock keeps 120 Hz, accepts at most 250
ms per rendered frame and processes the corresponding maximum of 30 ticks;
time beyond the cap remains observable as discarded wall time. Matched local
replay measurements on Mesa llvmpipe and Iris Xe use different backends and
are reported separately. A live-clocked tick-indexed replay on this host's
Iris Xe offscreen context processed all 7,200 steps over 60.007 seconds with no
drops or clamps (4.06 ms average frame); this does not measure keyboard
response or displayed-window pacing.
The complete MCR-09 evidence and reproduction steps are in
[MCR-09 vehicle-dynamics evidence](../analysis/evidence/MCR-09-VEHICLE-DYNAMICS.md).

## MCR-10 differential race reconstruction

MCR-10 starts from merged MCR-09 (PR #12, merge commit `9c08917`) and adds an
original/native differential path. MCR-09 was native-only and inferred: it had
no original start-grid, race-lifecycle, hazard or multilayer comparison. MCR-10
does not retroactively upgrade MCR-09 claims; it supplies later matched
evidence for specific scenarios.

The differential harness (merged separately as PR #14) patches the pinned PE32
`AsphaltDuell.exe` with a `dinput.dll` shim, drives a deterministic 120 Hz
clock, streams 256-byte telemetry records and captures pre-HUD RGB565 frames.
`mcr_qa_harness.py compare` aligns original and native ticks, reports first raw
and spawn-relative divergences, and renders triptychs. See
[QA-HARNESS.md](QA-HARNESS.md) and
[QA harness evidence](../analysis/evidence/QA-DIFFERENTIAL-HARNESS.md).

### Levels reached

- **Level 1:** canonical EXE/DAT hashes are pinned for every retained capture.
- **Level 2:** the harness and the start-grid/body/vertex comparators parse the
  pinned assets; `compare_mcr10_body_captures.py` checks 15/15 body dumps and
  `compare_mcr10_original_matrix.py` checks 35/35 courses.
- **Level 3:** original movement, contact, collision, skid and hazard formulas
  are reconstructed from x86 and replayed in closed-loop scenarios. The
  strongest results are `c4-ramp-jump` (1,398 ticks), `bridge-c10` (6,450
  ticks), `lap-c0` (3,468 ticks), `c27-volcanic-ground` (1,184 ticks),
  `c3-drift-lean` (1,134 ticks) and `c8-offroad-dust` (1,737 ticks), all MATCH
  under the current `compare` tolerances.
- **Level 5:** frame comparisons exist for the drift/dust/smoke, volcanic and
  course-21 cases, plus start-grid and airborne triptychs. These are
  observational, not full-renderer equivalence.

### Representative current metrics

| Scenario | Result | Bound |
| --- | --- | --- |
| Start grid, 35 courses × rows 0–7 | **PASS** | max position `4.95e-9`, yaw `4.75e-9`, extent equal at print precision; image framing 97.3%–100% exact in the grid window |
| Body/wheel vertex dumps | **PASS 15/15** | `bounds=eq`, `dy=[0,0]`, `max_abs_dx <= 0.013 px` |
| Course-10 bridge round trip | **MATCH 6,450/6,450** | peak raw pose `7.1e-6` |
| Course-4 ramp + booster jump | **MATCH 1,398/1,398** | peak raw pos `7.4e-6`, speed `5.2e-6`, yaw `5.0e-6` |
| One-lap course 0 | **MATCH 3,468/3,468** | finish at the same tick; finish lock and post-finish braking |
| Course-27 volcanic off-road | **MATCH 1,184/1,184** | peak raw pose `6.9e-6`; frame MAE `22.4626 -> 0.1436` |
| Course-3 drift lean | **MATCH 1,134/1,134** | mean frame MAE `0.675 -> 0.245` |
| Course-8 off-road dust | **MATCH 1,737/1,737** | mean frame MAE `0.773 -> 0.155` |
| Course-4 airborne shadow | **PASS (bounded)** | apex frame diff `5248 -> 55 px`; D-10 residual remains |
| Barrier collision, wall-hit course 0 | **MATCH** | model-derived ellipse, damage, no extra wall drag |

### Not established, or only partially verified

- **General driving/steering/grip parity.** Scenario captures match, but one
  seeded Up+Left window still disagrees on grip for all 22 matched samples
  (`0.2873 rad` heading RMSE). Passing native contracts do not prove general
  original steering behavior.
- **Collision coverage.** The course-0 wall and course-24 reverse windows
  pass the bounded oracle. The historical course-24 drift was absent
  in two recaptures. Wider obstacle and height-aware cases remain open.
- **Post-death physics.** The [course-4 session](../analysis/evidence/QA-STATE-ORACLE.md#driving-boundaries-and-recovery)
  matches through reactivation and renewed input. Sessionless replay
  omits the destruction pass. Pre-green false starts remain separate.
- **Visual approximations.** Explosion, lamp sprite, `LAP`/colon sprites,
  status bar, banner mapping and minimap marker are frame-fitted or
  placeholder. The HUD digits and English `BT:` label are decoded.
- **Full camera/frame parity.** No frame-locked full-image match exists; the
  start-grid agreement is whole-crop, including HUD and car.
- **D-10**, shared-RNG skid fade phase, wheel-spoke spin phase, theme-1/9 dust
  kinds, snow/water off-road tables and mine/control-malfunction status.

Historical results keep their dates. Current validation is only the PR head
named in [MCR-10-HISTORY.md](MCR-10-HISTORY.md); the 2026-11-19 26/26 and
2026-11-20 27/28 sweeps are not interchangeable with it.

## MCR-11 inventory coverage boundary

MCR-11 adds a snapshot-complete function inventory and a preservation audit,
not a new fidelity claim. Its percentages answer different questions from the levels
above: binary understanding is not implementation, and implementation or a
passing test is not behavioral equivalence. The audit's `verified_any` count is
the union of three disjoint bands: direct bounded/runtime comparisons,
indirect-only capture evidence, and strong whole-routine equivalence. Quote the
band when the distinction matters; `verified_any` is not a behavioral-parity
claim. The separate `known_divergence` rows are excluded from every band.
Whole-executable, application-function and curated race-path denominators are
reported independently. See
[EXECUTABLE-INVENTORY.md](EXECUTABLE-INVENTORY.md) and
[PRESERVATION-AUDIT.md](PRESERVATION-AUDIT.md).

## MCR-11.1 Time Trial presentation boundary

The full 640x480 presentation is now captured from the original executable (the
post-HUD unlock at `0x43d45e`) and compared against the native viewer at
`--size 640 480`. See
[MCR-11.1 full-frame evidence](../analysis/evidence/MCR-11-1-HUD-FULL-FRAME.md).

Observed and reconstructed:

- HUD layout: `LAP` (DAT 218) at (9,1), lap digit (198..207) at (40,1),
  `BT:` (242) at (480,19), best/running timers at x 500/y 20 and 40, timer
  colon DAT 223, minimap 1:1 at (0,0), status strip at y 460..479, health slot
  x 161..210/y 462..467.
- HUD sprite header (read here as `{rows+1, width}`; corrected 2026-11-29 to
  `{rows, width}`, height `word0`), correcting
  the earlier swapped decode.
- Minimap run-coded alpha (same `(x, v)` coding as the HUD sprites), 1:1 draw
  and the fitted marker transform; the marker position matches at the start,
  the course-10 bridge and the course-0 finish, while heading rotation remains
  unverified.
- Running time from `car+0xae8` (`total_ticks`, zeroed while countdown
  stage <= 2) converted with `ticks*100/120`; lap display `laps_started + 1`;
  best time from the profile table through `--profile` (course `N` uses tick
  index `160+N`; A1 entry 160 = 4770 ticks -> 00:39:75).
- Health fill quantised to `round-half-to-even(health*10/max)*5` px with the
  measured green -> yellow -> red ramp; destroyed health is black. The
  70/80 = 45 px `#4aff18` sample (course-4 fatal-landing frame) pins an
  intermediate level.
- Countdown lamps: red at stage 1, red + yellow at stage 2, off at green;
  the lower green discs are static scenery. The lamps are radius-4 radial
  gradients, then refined to the measured six-ring radial profile (radius 5).
  On the changed lamp footprint the radius-4 linear fit measures 38.88 red /
  35.23 green MAE and the ring fit 25.38 / 25.76
  (`measure_mcr111_lamps.py`); the earlier centre/rim region metric dropped
  12.41 -> 8.758, and the stage-3 gantry 0.951 -> 0.482 with the green row
  2.438 -> 1.131.
- False-start banner: DAT 240 (`False Start!`, English block 233..242) at
  (256,40) in pure red, with a 120-tick blink measured from a 6-tick capture
  (off at tick 60, on 66..114, off 120, then 186..234 / 306..354 / 426..474
  until the post-green respawn at 478). Native/original red-mask IoU 0.902 and
  97.3% pixel agreement at tick 64. The state is retained independently of
  `last_hud_event` because `FUN_0040d380` overwrites that with 7.
- Destruction lifecycle: `FUN_0040d380` -> `FUN_00410460` (14 particles,
  26-slot ring, stride 56), `FUN_004103a0` integration, `FUN_004106a0`
  terrain-0.1 kill, `FUN_004106e0` type-0 scene-record submission. The session
  captures the destruction pose and the viewer freezes the presentation
  car/camera while `explosion_age >= 0`; the generic health<0 pass is covered
  for false start, fatal damage and off-map falls. The fireball is the real
  25-frame `BM15` sprite bank in DAT resource 357, selected by the type-1
  record's frame byte; the frame-fitted overlay is only the missing-bank
  fallback. A dense 125-tick A1 comparison at original ticks 137..369
  (native ticks +1) now includes default wreckage. Corrected component
  flat-face inputs match runtime face records and reduce mean effect-ROI MAE
  from `0.5508` to `0.1935`, debris-above from `1.2540` to `0.3150`, and
  debris-right from `1.3670` to `0.1704`. Object 13's captured local vertices
  also match after the loader translation is applied before signed recentering.
  This is a bounded visual match; small late textured-face and edge differences
  remain around ticks 231..238.
- Hidden-vehicle arrow: original scene dumps show a quad and triangle drawn at
  course-0 tick 1595 and in course-10 transition windows 570..592 and
  3100..3120; the course-10 middle window 1070..1210 remains negative. The
  marker tip follows the projected heading; the current arrow is not inverted.
  Native drawing fills the measured polygons and holds the last pose while
  alpha fades. A fresh course-0 comparison covers 57 full frames at ticks
  1499..1831 (native tick +1): arrow-region mean MAE is 1.1158 and the original
  and native `view` flags agree at all 57 samples; yellow-mask IoU is
  0.817..0.818 at four active poses. Across four course-10 transition frames
  (570, 580, 590, 600, native tick +1), the 120x55 arrow-region MAE is 0.997
  versus 1.004 with the old mask. A separate one-tick 44-frame course-0
  transition comparison (1577..1595 and 1721..1745) has arrow ROI mean MAE
  `1.2031`, with original/native `view` and alpha matching 44/44. A 23-frame
  course-10 state sample spanning 500..640, 1070..1210 and 3050..3110 matches
  `view` and alpha 23/23. These samples do not establish full-window parity;
  the exact original visibility condition, internal pivot and fill edge rule
  remain open. The minimap vehicle marker is an exact 21-pixel sprite
  (identical original/native shade codes and bbox at the start and finish;
  heading-independent over yaw 0.78..3.03).

Verification boundary: region metrics and triptychs are reproducible
(`compare_mcr111_hud_frames.py`); valid-start full MAE is 0.177..0.242
(background 0.12..0.29; the HUD sprite/minimap edge-blend fix moved it from
0.90..0.99), current dense destruction mean full/effect MAE is `0.3332/0.1935`
(debris-above/right `0.3150/0.1704` on the same 125 ticks; full-frame values
include the out-of-scope native-only false-start banner), the course-10 bridge
0.192..0.250 (background 0.18..0.26), and the
course-0 one-lap finish 0.248..0.251 (background 0.15..0.17; final HUD
`LAP 1`, best `00:39:75`, running `00:26:91`), and the course-4 ramp/booster
jump 0.171..0.757 (background 0.09..1.49; apex 1.03, landing 0.17). Green-start traces (bridge and
finish) use `--start-stage 3` so the HUD shadow session skips the absent
countdown phase. After destruction the HUD shadow car becomes the replay
presentation authority; the false-start respawn matches at tick 480
(full MAE 0.292) and retains a ~1-tick phase residual at tick 510
(full 20.30, background 21.51). A textured DAT 138 QA experiment
(`MCR_DESTRUCTION_TEXTURES`) with the DAT 138 phase mapping measures worse
(2.29..5.12 full, 6.64..15.17 background/effect) than the fitted overlay (0.952..1.885 /
2.50..5.39). The object-map reading was a misinterpretation: `+0x3c` is a
52-byte face-record array, not an 8-bit map. The five static debris meshes are
decoded at runtime from the pinned executable; the opt-in
`MCR_DESTRUCTION_MESHES` path with the fitted flame measures 1.39..2.94
(3.87..8.55). The default destruction path now uses the real 25-frame `BM15`
fireball bank from DAT resource 357: exact-tick full-frame MAE 0.737..1.040
(background/effect 1.83..2.77), better than the former fitted overlay
(0.952..1.885 / 2.50..5.39) at every sampled tick. Frames 4 and 16 reproduce
the single- and double-blob phases. The corrected per-object debris matrices
reproduce the captured object-7 transform output at tick 146. The earlier
59-frame all-object comparison (full/effect MAE 0.9543/7.0285 versus
0.8226/5.5198 for fireball-only) predates the replay-shadow velocity handoff
and is superseded for particle placement. In the matched 125-frame run,
flat-face color correction reduces the effect/debris ROIs as described above;
small late fragment faces and edges still differ.
The status-strip dither phase (D-11), intermediate health colours (D-12),
minimap/marker edges, arrow fill/edge blending, the exact arrow visibility gate
and internal pivot remain approximate. The original replay trace does not
carry the countdown phase, so lamp/timer comparisons require an
`allow_false_start` capture that starts at tick 0.

## Current baseline: MCR-06 fidelity boundary

Established (see [MCR-06 handoff](MCR-06-HANDOFF.md) and the
[stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md)):

- **Level 1:** canonical EXE and DAT hashes are pinned. The hash-gated asset
  tests and the canonical validation scripts check the DAT hash before reading
  it. The viewer checks only the executable hash, and only for the wheel-cap
  region.
- **Level 2:** 104 supported vehicle resources (8 model rows × 13 variants)
  parse and prepare. The schema-9 matrix, the current authoritative
  per-resource report, shows 104/104 `PASS` for each native pipeline stage
  (geometry, texture decoding, pixel-format conversion, UV addressing, material
  binding, texture application, component-group metadata, wheel assembly, cap
  UV/material, GPU draw, visible geometry, integer scanline and mode-2 viewport
  helper). The mode-2 helper uses viewer-centered offsets. A `PASS` means the
  stage ran; it is not a comparison with original output.
- **Level 3/5, limited samples:** isolated picker captures bind all eight rows
  to variant 8 indexed buffers. Eight near-time started-race pairs compare live
  mode-1 surfaces with screenshots: 9,381 of 12,570 fully covered pixels match
  exactly, and every compared pixel is within one RGB channel level after the
  observed horizontal RGB565 resolve (a tolerance-bounded result). These are
  original game buffers, not the native viewer, and they are not frame-locked.
  Live visibility grids byte-match DAT resources 0, 1 and 2 for the three tested
  courses, and sampled `FUN_0044c0c0` row outputs replay against the selected
  grids (pointer-contiguous rows only).
- **Reference environment:** the original-game observations come from isolated
  headless Wine/Xvfb runs at 640×480×16. One such run reports RGB565 masks
  `f800/07e0/001f`. This environment is the observation boundary; it is not an
  implementation difference.

Not established:

- Complete frame-matched original-image comparison of the native viewer:
  every row is `NOT_COMPARED`.
- Course visibility mask application in the viewer: `NOT_APPLIED`.
- Runtime renderer/material binding details: the submitted DAT-to-pixel
  pointer, picker vertex-buffer lifecycle, runtime picker offsets, native
  lighting, live wheel-angle values, other display formats.
- Meaning of the visibility row codes (including code 1), and whether the
  replayed row runs change displayed pixels.
- Level 4 (persistence): not attempted.

The resulting claim: the viewer is an evidence-based reconstruction with
verified resource and formula fragments, not a pixel-equivalent renderer.

## Current baseline: MCR-07 course environment boundary

Established for the pinned course resources and renderer path:

- **Level 1:** the canonical executable and archive hashes were verified for
  the investigation. The viewer itself does not hash the DAT; see D-03 in
  [DEVIATIONS.md](DEVIATIONS.md).
- **Level 2, 50 selector-table candidates:** the optional canonical-asset test
  parses each static candidate ID (0–39, 41–50) as a 64×64 height grid plus
  bounded vertex/face arrays and the 512-row tile-map bounds/cell offsets,
  then prepares diagnostic geometry. Synthetic malformed-input tests cover
  the parser and tile-pattern decoder. This establishes layout/preparation
  only; it does not establish 50 UI tracks.
- **Level 3, one full-tile sample, one clipped tile and one lookup state:** the portable
  `FUN_00406b20` decoder's first 256 signed 16-bit words, `FUN_00406da0`'s
  768-byte working-color buffer, all 256 output pixels from the
  `FUN_004073c0` full-tile path, all 99 visible pixels from one
  `FUN_00407610` top-left clipped tile, and every byte of the generated
  131,072-byte pattern lookup and 1,048,576-byte pixel-format lookup match the
  original capture in isolated run `20261105T042318Z-2116696`. Pattern lookup
  generation constructs the default 4×4 swizzle from the owner constructor;
  the map compositor supplies the signed palette parameter from resource
  header word 2. The pixel-format fields use the captured RGB565 masks and
  match all six captured helper values. A portable 640×460 course-0 composition
  matches all 294,400/294,400 pixels at camera `(5143,1925)` after
  correcting cumulative prefix destinations.
  This is one background state, not a whole-resource or full-renderer match.
  The map entries for row 120/column 321 and row 121/column 322 also match
  their 1,024-byte runtime pattern captures exactly.
- **Observed original path:** the frame calls `FUN_0044bd80` before generic
  scene submission. The original process rendered a recognizable course
  background into a captured 640×460 RGB565 target; tile pattern, intermediate
  color data, and lookup buffers were also captured locally.
- **Static course-face path:** `FUN_0044c640` expands cell indices into
  28-byte face candidates. `FUN_00421d70` tests those triangles against sample
  points and compares `FUN_00409ee0`'s result with each point's third
  coordinate; `FUN_0044c4c0` also collects face candidates on the per-frame
  update path. A pre-race runtime entry for resource 0 had zero sample points.
  Fresh static analysis connects the face table to vehicle collision and
  ground-contact paths through `FUN_004117c0`, `FUN_00412190`, and
  `FUN_00412ad0`; the height grid is used when no face qualifies. No flow from
  the course faces to the software textured-polygon renderer `FUN_004142e0` is
  established, so collision/query use is positive evidence but an exclusive
  physics-only role or course-face rendering remains unverified.
- **Active-race scene and tile updates:** the generic pass queues a 198-vertex,
  318-face type-0 mesh separate from the course object's 268-vertex and
  270-face tables. Its 134 body vertices match selected vehicle DAT 261
  (row 2, variant 8) after `(0,138,0)`; 64 generated wheel vertices match
  within one coordinate unit, and seven texture samples match variant 8.
  Cross-run type-0 poses after no input, 2-second Up, and 10-second Up differ,
  consistent with vehicle movement but without a same-run pose delta or
  native-viewer match. In no-input G1 run `20261106T071148Z-2843693`, raw
  resource 30 had zero returns at both tile gates because `FUN_00441740`'s
  indexed coordinate deltas were zero. Movement run `20261106T081422Z-2860383`
  passed a validated 10-second Up input; the sampled deltas were `+0x3b8=639`
  and `+0x3c8=-153`, both tile gates returned AL=1, and both DirectDraw Locks
  returned HRESULT 0. The `FUN_0044bd80` calls covered full-width clip regions
  `(0,0)..(639,153)` and `(0,153)..(639,459)` at camera arguments
  `(8300,1403)`. Its pre-generic 640×460 target differs from the no-input G1
  target in 281,934 RGB565 words across the visible rows. This directly shows
  that changed coordinates reach the tile-redraw path, not full renderer or
  native-view parity. Another Up run, `20261106T075234Z-2854122`, captured four
  type-2 records in list `+0x1ac08`; later static/runtime evidence links the
  captured node pointer to slot 3 of an 80-entry race-owner table. Its exact
  visual role and asset/material dependency remain unknown, and that debugger
  later asserted. The 10-second movement trace
  detached cleanly, but the later 140-second screen capture showed a Wine
  Program Error dialog and the runner ended at its 155-second bound. The
  earlier 115-second race frame and trace outputs were captured before that
  dialog. The first target population and a camera-aligned native comparison
  at the moved camera remain open. In run `20261106T123741Z-2892438`, four
  type-2 records for raw course resource `0x02` reached `FUN_0043a090` on the
  main scene target; the first sampled polygon had no net changed words. In
  run `20261106T153326Z-2975014`, the queue head was captured at the render
  callsite and a later polygon changed one target word at `(305,225)`, from
  `0x93ec` to `0xc52b`. The node pointer and index match slot 3 in the
  race-owner table; the target was not captured in full, and the entry's exact
  visual type and asset/material dependency remain open. See the
  [course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).
- **Liga A stage 3 background sample:** run `20261106T164821Z-3005578`
  selected raw course resource 2, the third of five stages in Liga A. At the
  first generic scene call, its pre-generic target showed desert ground, a
  diagonal road, bridge, start gantry, and cacti. The queues held one
  vehicle-compatible type-0 mesh and no other type-1–4 nodes. Both course-tile
  gates returned `AL=0`, so the target may retain pixels from a previous
  frame. The native resource-2 default raster is not camera-aligned with this
  capture; the difference is qualitative and does not establish parity or the
  source of each visible feature. See the
  [course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md#five-scene-categories-and-a-liga-a-stage-3-background-sample-2026-11-06).
- **Camera-aligned Liga A stage 3 comparison:** follow-up run
  `20261106T171906Z-3011821` selected the third of five Liga A stages (resource
  2), sent a validated 10-second Up hold, and observed both course-tile gates
  return `AL=1` with successful DirectDraw Locks. The two incremental redraws
  used camera `(5914,1463)` and bottom/right edge clips. The native compositor
  before the prefix fix at that camera matched 294,350/294,400 RGB565 pixels (99.9830%) from the
  original target's first 460 rows; 50 pixels differ and remain unclassified.
  This compares the course background only; the car, HUD, and dynamic scene
  objects are excluded. See the
  [camera-aligned evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md#camera-aligned-liga-a-stage-3-background-comparison-2026-11-06).
- **Camera-aligned Liga A stage 2 comparison:** run `20261106T181734Z-3027156`
  selected raw resource 1, the second of five stages in Liga A. The GDB
  environment trace observed a full-screen `FUN_0044bd80` draw at camera
  (5751,2261) and captured the target before generic scene submission. The
  native compositor before the prefix fix matched 293,397/294,400 RGB565 pixels (99.659%); 1,003
  pixels differ and remain unclassified. The captured tile pattern, decoded
  samples, working colors, lookups, tile output, and target are all recorded.
  This is background-only; the car, HUD, and dynamic objects are excluded.
  See the
  [stage-2 evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md#camera-aligned-liga-a-stage-2-background-comparison-2026-11-06).
- **Native output:** the viewer displays a navigable partial source-derived
  tile raster for the 35 confirmed Liga A–G stages, five per Liga. Stage
  browsing stops at A1 and G5; unverified selector candidates are outside this
  viewer pass. Resources 0, 1, and 2 use their captured raster-camera
  positions; resources 3–34 use a tile-coverage navigation start. The
  free-camera preview combines the decoded heightfield with source tile
  textures under a centered, aspect-preserving projection. This transform and
  camera pose are inferred. Heightfield outside the projected map footprint is
  rendered in slate blue; empty tile references remain magenta and
  unpopulated cells gray. `--source-grid` provides the direct DAT row/column
  plane as a separate mode. In isolated Xvfb/Mesa interaction, a 350 ms held
  `D` moved the DAT 0 free camera and `V` linked it to raster camera
  `(5143,1539)`, where the tile compositor displayed a bridge-area view; the
  camera began at observed raster position `(5143,1925)`. This demonstrates
  visible native movement and inverse projection only, not original camera or
  world-transform parity. `R` resets to each track's selected start. `M` can
  show the DAT face surface using the inferred face-to-road fit and decoded
  tile texture on accepted tracks; low-confidence fits remain diagnostic.
  This is inferred native output, not evidence of the original mesh renderer or
  UV assignment. A canonical-hash-checked startup sweep rendered all 35 resources
  and uploaded decoded tile textures, downsampling large maps per tile when
  needed. The viewer reports cell and pixel coverage so valid black tile output
  can be separated from empty references, unpopulated map cells, and uncovered
  pixels. All 35 current raster starting views have complete tile references
  (1,230/1,230 cells for resources 0-2 and 1,160/1,160 for resources 3-34),
  with no unpopulated cells, empty references, or uncovered black pixels. A
  whole-course overview uses decoded tile RGB565 pixels at a bounded per-cell
  resolution of 16, 8, 4, 2, or 1 pixels per side and supports
  click-to-recenter navigation;
  it is not an original rendering mode or 3D output. The 35
  per-stage original/native panels cover exactly five stages per Liga for
  A–G. Repeated selector-preview frames show one animated circuit and are not
  stage evidence. Supplemental resource-2 captures and camera-aligned
  comparisons are listed below.
  Liga A stages 1, 4, and 5 share visible road/terrain
  content; stages 2 and 3 miss prominent road/scenery in the default raster.
  Liga B stage 1 shares road and markings but misses volcanic terrain and the
  race gantry; stages 2–5 show shared road or terrain features. Liga C stages
  1–5 show qualitative shared road, terrain, curb, or snow-scene content. Liga
  D stages 1 and 3 share snow, stage 2's native raster is mostly
  unfilled, and stages 4–5 share green terrain, fencing, or road details. The
  panels are not camera-aligned. Liga E stages 1–5 share road and terrain
  features including bridge/railings, snow/ice, foliage, curbs, and volcanic
  terrain. Liga F stage 1 misses most of the original road and stage 5's native
  raster is mostly unfilled; F stages 2–4 share road or terrain features. Liga
  G stages 1–5 share road, snow, curb, volcanic, or desert features. Apart
  from the row-6/slot-0 observation for G stage 1, live row/slot fields for the
  other stages remain unsampled. Camera-aligned RGB565 comparisons now cover
  resources 0, 1, and 2 at one observed camera each; display masks remain
  fixed to the observed RGB565 mode.

Not established:

- **Level 3:** remapped patterns outside the captured states, other camera positions and
  clip edges, runtime parity for height interpolation and face-cell lookup,
  auxiliary table initialization, and original object initialization side
  effects. DirectDraw mask acquisition and formats other than the captured
  RGB565 mode are not reproduced. `FUN_00451f30` truncation is reproduced only
  for conversions exercised by table generation.
- **Track inventory:** category count and complete coverage are open. Per owner
  confirmation, each Liga has five stages. Isolated selector/race evidence maps
  Liga A stages 1–5 to candidate IDs 0–4; post-confirmation full-entry reads
  correlate Liga B stages 1–5 with IDs 5–9, Liga C stages 1–5 with IDs
  10–14, Liga D stages 1–5 with IDs 15–19, Liga E stages 1–5 with IDs
  20–24, Liga F stages 1–5 with IDs 25–29, and Liga G stages 1–5 with IDs
  30–34. The direct row-6/slot-0 sample covers G stage 1; live row/slot fields
  for other stages were not sampled. Original race captures and resource
  correlations for categories beyond Liga G remain open. Repeated selector
  preview frames show one animated circuit, not extra stages. The owner
  describes Moon as special Liga H,
  reachable only after deep campaign progress; its route and relationship to
  static candidate rows remain unverified. The pinned EXE maps localized key
  `0xbf` to `Season: Moon` / `Saison: Mond`, and separately requests DAT
  resource IDs `0xbe`–`0xc1` from a cache loader. This numeric overlap does
  not link Moon to row 7. Row-7 candidate rasters are desaturated relative to
  Liga G, which supports a Moon hypothesis only.
  Ordinary row 7
  candidates 35–39, special-row candidates 41–50, and the strings `Liga I`,
  `Liga J`, and `Fun-Strecken` remain uncorrelated with the visible UI.
  The static 50-candidate matrix is in
  [MCR-07 track inventory](../analysis/evidence/MCR-07-TRACK-INVENTORY.md).
- **Level 5:** the first 460 rows of an original active-race target captured at
  the first generic scene call match the earlier course-0 background target
  byte-for-byte. The corrected native tile raster matches all 294,400
  RGB565 pixels in each of the resource 0, 1 and 2 captured camera states.
  These are background  comparisons, without the car, HUD, or dynamic scene objects. The PR includes
  an original/native pair for the course-0 state. A later original capture
  after a 2-second Up
  input shows the vehicle at a different Lap 1 road section, but has no paired
  native frame. Thirty-five Liga A–G stage panels provide exactly five
  qualitative samples per Liga; they are not frame-matched. Other
  tracks and complete native race-scene comparisons remain open.
- Runtime selection and semantics of individual face records, any visual draw
  path that consumes the course face table, the asset/material dependency and
  visual role of the car-associated type-2 runtime object, and the complete
  environment's additional scenery/material/object submissions.

The resulting claim: the visible course tile-raster path runs before generic
object submission in an active-race frame and is partially reconstructed in
the native viewer. The free camera navigates an inferred texture projection on
the decoded heightfield; the direct source-grid plane remains available for
inspection. Neither 3D view establishes original camera, geometry, or material
parity. Camera-aligned background results match 294,400/294,400 pixels
for each of resources 0, 1 and 2 at their captured camera states. Liga A
through Liga G stages 1–5 map in order to resources 0–4, 5–9, 10–14, 15–19,
20–24, 25–29, and 30–34 through complete post-confirmation entry reads. The
native viewer now browses only those 35 confirmed stages. A complete native
three-dimensional course remains blocked on verifying the tile-map-to-world
transform and mapping a static scenery object's resource, transform, and
material/draw path. Native reproduction of the car
and HUD, camera-aligned comparisons for other A–G stages, and classifying the
exact visual content and asset/material source of the dynamic type-2 object
remain open.

## MCR-11.2 audio event comparison

The course-0 capture and native Time Trial replay produce the same five
countdown, green and barrier `(tick, event ID)` rows: `(119,360)`, `(239,360)`,
`(359,361)`, `(795,368)`, `(867,368)`. The original trace records queue
requests, not DirectSound playback, and does not validate gain, pitch, pan,
voice lifecycle or mixed output. See [race audio evidence](../analysis/evidence/MCR-11-2-RACE-AUDIO.md)
for commands and the remaining sound matrix. The native mixer is provisional
(D-14), and the spark frame comparison is separately bounded in
[collision evidence](../analysis/evidence/MCR-11-2-COLLISION-SPARK.md).


## MCR-12 offline Fun modes

The static dispatch and resource mapping are documented in
[FUN-MODE-RULE-STATIC.md](../analysis/evidence/FUN-MODE-RULE-STATIC.md) and
[FUN-TRACK-WORLD-MAPPING.md](../analysis/evidence/FUN-TRACK-WORLD-MAPPING.md).

- **PASS, native integration:** the bounded frontend matrix enters and exits
  all 33 mode/world combinations in three mode-specific processes. It confirms the selected mode,
  participant count 1, resource IDs 41–51, changing frames, and scripted
  movement. This is native smoke coverage, not original/native parity.
- **PASS, native objective paths:** the opt-in fixture relocates the human car
  onto the selected world candidate and, for Capture, across the actual
  checkpoint segment. Original collision/contact and swept-crossing code
  decides pickup and score. Keep scoring is checked after its periodic update.
  The fixture never calls score events directly.
- **PARTIAL, native objective candidate construction:** each 64×64 sample now
  reads the ordered references from its decoded face-grid cell, preserves
  duplicates and handles cells over 400 references as empty. Asset tests check
  every cell against the decoded payloads for worlds 41–51. An isolated
  original CTF trace captured the complete compact candidate list on each of
  worlds 41–51. The native test matches all eleven counts and ordered
  `(face, grid X, grid Y)` payload digests. This closes compact-list parity for
  one CTF initialization per world; expanded position/layer across the set,
  boundary arithmetic, Keep initialization and cross-track/repeated
  placement selection remain open. The
  world-51 hook output and course snapshot were observed, but the wrapper's
  final exit status was not recorded. See the
  [candidate-list evidence](../analysis/evidence/MCR-12-FUN-CANDIDATE-LIST.md).
- **PASS, one bounded original/native CTF initialization:** isolated run
  `20261204T061450Z-2859540` on world 42 recorded the flag draw at
  `0x42308d`: state `0x0db24f69`, count 132, value 8802, post-state
  `0x22629488`. The draw selects record 165 of 617, and the original snapshot
  publishes `(2.8125, -3.75, 0)`. The native asset test begins at the captured
  GetTickCount seed, reproduces all 28 initial pickup positions and definition
  order, reaches the same pre-flag state after 132 draws, then matches the
  selected flag record and XYZ. It verifies this world-42 CTF initialization;
  other tracks/modes and later replacements remain open. Raw trace hashes and
  limitations are in the
  [candidate-list evidence](../analysis/evidence/MCR-12-FUN-CANDIDATE-LIST.md).
- **OBSERVED, original CTF entry only:** bounded run
  `20261203T060048Z-900639` entered an original one-player CTF session on track
  8 and showed `PTS: 0` before input. A controlled five-second Up input was
  sent, but the later captures were black. This confirms the menu route and
  initial HUD only; it does not show a gameplay transition.
- **OBSERVED, prepared original state:** a CTF run with car position injected
  onto the objective changed score from 0 to 1 and relocated the flag in the
  same coordinator update. A Keep run with the same preparation assigned the
  carrier and scored immediately, then scored at 241-update intervals. The
  injection may create a swept crossing; intermediate contact and natural
  driving remain unverified. World 41 had 509 candidates in one original run;
  one observed candidate, face and position match the native list. See the
  static evidence note for run IDs and exact boundaries.
- **OBSERVED, natural timer expiry:** a one-player CTF match on world 41 used
  the menu-selected one-minute limit with no timer-state injection. Remaining
  time first reached `-1` at coordinator tick 7559; finished count advanced at
  tick 7560, and the finish timer then counted down from 599 to 1. A later
  private-display capture shows the original `Race results` panel, rank 1,
  `Alpha`, 0 points and `Ok`. A separate prepared-expiry original run followed
  both `Ok` buttons through Overall Rating to the Fun selector; a native
  one-minute CTF smoke follows the same zero-score route. This does not cover
  tied standings or a natural original timeout's confirmation clicks. See the
  [timer trace and capture](../analysis/evidence/MCR-12-FUN-TIME-LIMIT.md).
- **OBSERVED, natural CTF objective cycle:** a target-guided one-human world-41
  run used keyboard steering/throttle only and made no gameplay-state writes.
  The original rejects contact at tick 614, picks up at tick 615 with score 0,
  awards one point and clears the carrier at tick 922, then replaces the flag
  at `(-2.34375, -0.9375, 0)`. The profile was restored. This demonstrates one
  naturally reached original CTF cycle, not unaided play, all-world placement,
  Keep behavior, or a complete vehicle-physics match. See the
  [trace evidence](../analysis/evidence/MCR-12-FUN-NATURAL-PICKUP.md).
- **OBSERVED, natural Keep pickup and repeated periodic points:** five
  instrumented target-guided one-human world-41 runs used keyboard
  steering/throttle only and made no gameplay-state writes. The first picked
  up at tick 829, then scored at tick 1069. The second scored periodically at
  ticks 1290 and 1531; the third picked up at tick 1235 and scored at ticks
  1475, 1716 and 1957. The fourth picked up at tick 902 and scored at ticks
  1142, 1383, 1624 and 1865. The fifth picked up at tick 1,002 and reached
  score 14 after thirteen periodic awards, the last at tick 4,134. Each
  zero-counter sample preceded its award, and each award reset the counter to
  240. The profile was restored after all runs. The natural runs observe at
  most thirteen periodic awards. See the
  [Keep trace evidence](../analysis/evidence/MCR-12-FUN-NATURAL-KEEP.md).
- **OBSERVED, prepared original Keep score baseline:** isolated world-41 run
  `20261204T080038Z-2974278` performed an original Keep pickup, then the QA
  shim changed only player 0 score from 1 to a prepared baseline of 14 after
  confirming carrier 0/counter 239. With no score limit, the original still
  reached counter 0 at tick 739 and awarded score 15/reset 240 at tick 740.
  This is one periodic award from a prepared baseline, not a naturally earned
  fourteenth periodic point. See the
  [late-score trace](../analysis/evidence/MCR-12-FUN-KEEP-LATE-SCORE.md).
- **OBSERVED, natural Keep carrier loss and respawn:** the fifth target-guided
  run continued after score 14 without state injection. Health crossed below
  zero at tick 4,367; the active byte cleared and request byte `+0x3b708` was
  set. At tick 4,368 the coordinator cleared the carrier, reset the request,
  replaced the objective and preserved score 14. At tick 4,487, exactly 120
  updates after the first inactive row, health returned to 60 and the active
  byte was set. The target-guided boundary route and one world remain bounded
  evidence; individual damage callers and other-world replacement parity remain
  unverified. A canonical-asset replay matches this sample's replacement XYZ
  from the captured pre-loss RNG state; the natural trace did not capture the
  draw call site. See the
  [carrier-loss trace](../analysis/evidence/MCR-12-FUN-KEEP-CARRIER-LOSS.md).
- **OBSERVED, prepared Keep carrier loss and replacement:** one isolated
  world-41 run prepared player position for initial contact and injected health
  `-1` only after the original awarded score 2. The original processed
  destruction, set coordinator byte `+0x3b708`, cleared carrier on the next
  update, relocated the objective, and preserved score 2. The native rule test
  checks Keep carrier loss preserves score and makes an objective available.
  A separate canonical-asset replay matches the natural loss sample's RNG
  transition and replacement coordinate from its observed pre-state. See the
  [carrier-loss trace](../analysis/evidence/MCR-12-FUN-KEEP-CARRIER-LOSS.md).
- **MATCH, native sampled CTF boundaries:** the flag-world test replays the
  original vehicle/object contact boundary at ticks 614/615 and the final
  carrier/crossing window at ticks 920–922. It compares score, carrier, and
  replacement state. Probe history is reset before the final window because
  intermediate poses are omitted; this is not a continuous differential
  replay or RNG comparison.
- **MATCH, native sampled Keep boundary and repeated cadence:** the flag-world
  test reproduces the tick-828 rejection and tick-829 natural pickup sample,
  then checks fourteen zero-counter boundaries and their corresponding points
  through relative update 3,374, reaching score 15. The first thirteen
  intervals match the natural trace; the last is bounded by the prepared
  score-14 original sample. It holds the carrier pose while advancing the
  session, so omitted vehicle motion is not represented as a full replay. A
  separate lifecycle test checks the 120-update native respawn timer and
  active/full-health reset.
- **MATCH, native timer sequence:** the one-based `FunModeSession` test maps
  original tick 359 to update 360 (green and first decrement), tick 7559 to
  update 7560 (remaining `-1` and a 600-update result runout), and tick 7560 to
  update 7561 (the next runout value). The native test also checks all 600
  runout updates; this is a state comparison, not rendered-frame parity.
- **MATCH, bounded world-41 seed:** the original seed, 22 initial repair and
  ammunition positions, 128 placement draws and subsequent flag position were
  traced. An asset test reproduces that sequence from the recorded post-seed
  state. Other tracks, modes and unrelated random consumers remain unverified.
- **PREPARED repair:** original and native tests place a damaged car on a
  repair object and observe health restored to maximum. These are prepared
  contacts, not naturally driven pickups.
- **MATCH, bounded ID-3 missile trajectory:** an isolated original world-41
  firing trace at ticks 504–510 is compared with a native replay of the same
  launch pose and zero planar velocity. Direction, XYZ, speed and lifetime
  match within the evidence-test tolerances. A second post-call hook run shows
  its signed lifetime changing from 32701 to -1 inside `FUN_00412ad0` at tick
  570, while active count falls to zero. The hook also captures post-call XYZ;
  pinned x86 rewinds XYZ to the segment-edge intersection before calling
  `FUN_004128f0`. A canonical world-41 replay matches the contact tick and XY,
  and the integrated projectile path now matches original Z through tick 569.
  Exact contact state, the selected face/edge,
  natural and opponent impacts remain open; a separate prepared self-impact matches health, source, removal and Y velocity on canonical geometry; other impulse components remain open.
- **MATCH, bounded front-weapon HUD:** one prepared original ID-8 empty-ammo frame and a native frame match all 384 RGB565 pixels in the first icon/count regions. Native unit checks cover three slots and machine-gun grouping; rear/special indicators and other original states remain unverified.
- **PREPARED comparisons, combat and finish:** original and native tests cover
  selected Laser and machine-gun shots, self-hit damage and Ammo Up. A
  prepared original duel exercised credited destruction; a bounded native
  participant fixture compares that observed event, but ordinary native play
  has no opponent. The native Plasma path also has a garage-fire smoke and a
  synthetic-edge reflection regression. One original world-41 shot matches
  native samples at ticks 504, 559, 560 and 561, including a direction change;
  a follow-up hook observes the direction change inside FUN_00412ad0; the selected edge remains unobserved. ID 8 now follows its captured two-shot, accelerating definition
  and static persistent-hit branch in native code; explicit-target tests are
  native-only. One original stationary ID-8 shot matches both native slots at
  ticks 504–510; both original edge-expiry ticks and XY match native replay; one prepared self-impact matches health, source, masks and persistence. ID 3's first
  seven world-41 trajectory samples match the original; edge tick and XY
  match, while contact Z, face identity, impact, damage and Ammo Up behavior
  remain open.
  Prepared score-limit runs recorded the
  600-update finish interval. Solo Capture and Keep original results and overall ratings were
  observed, followed by return to the Fun course selector; native fixtures
  exercise both routes. See the evidence notes for injected state, comparisons
  and remaining unknowns.
- **NOT_COMPARED, remaining original rules:** multi-participant timer ties and
  ranking, the exact update that takes the finish timer from 1 to 0, the timed
  `Ok`/overall-rating/selector route, an uninterrupted natural Keep periodic
  award beyond the thirteenth, other causes and worlds for carrier destruction/respawn, CTF
  pickup/capture guards on other worlds, every weapon's original damage and
  attribution path (including missile impact/damage, Plasma firing/reflection
  and natural or opponent ID-8 impact), the ID-3 contact position/impact/damage and broader
  abandonment flows still need original/native runtime comparisons.
- **UNVERIFIED, all-world parity:** one track-10 start scene was inspected
  side-by-side against the original. The native asset test covers all eleven
  payloads and movement, but no matched original run compares every course's
  geometry, collision, flag position or spawn correction.
- **Scoped solo difference:** no virtual opponents, networking or attributed
  combat are included. Laser and machine-gun firing, local self-hit damage and
  ammunition refill have partial implementations; ID 3 has a bounded
  original/native comparison through its first seven world-41 projectile
  samples, plus a prepared self-impact; exact edge contact and natural/opponent impacts remain open. ID 8 has a
  bounded original launch and prepared self-impact comparisons; natural and opponent impacts remain open. Other
  weapons and ordinary attributed combat remain unavailable. Projectiles use
  an approximate visual marker. Deathmatch rule events are covered by the
  deterministic rule tests; normal solo play cannot earn a combat score.

The single-participant timer, world-41 CTF cycle, thirteen natural Keep
periodic intervals, one later award from a prepared score-14 baseline, and one
natural plus one prepared Keep loss sequence above are bounded to their
observed cases; do not generalize them to ties, other damage causes, later
natural Keep cycles, other worlds, or unobserved exit paths.
Further work must compare combat, multi-participant results, pause, quit and
frontend cleanup.

## Standard rear mine integration boundary

A prepared original run and an isolated portable fixture both show a standard
mine removed on owner return with 30 damage. A separate native synthetic-profile
smoke buys the mine, fires and prepares the same separation/return pattern; it
checks ammunition, health, removal and sound requests. Different vehicle and
setup mean this is not a full trajectory comparison. Natural contacts,
opponents, original presentation, shared object allocation and precise input
sampling remain open; the native marker is recorded as D-18.

## Rear oil comparison boundary

A prepared original owner return and a portable native fixture both retain
rear oil, leave health unchanged and set recovery to 180; original and native
frontend tests request sounds 410 and 411 in their respective prepared runs.
They do not compare the same complete driving trajectory, concurrent hazard
interactions or original oil rendering. The native marker is D-18.

## Rear glue comparison boundary

A prepared original owner return and a native fixture both retain the glue
object, leave health unchanged and set the current glue flag; native tests
cover the previous-contact sound gate. The original trace and a separate
native frontend smoke request sounds 412 and 413. Natural driving, complete
grip trajectories, other participants and original presentation remain open.

## Rear EMP mine comparison boundary

One prepared original owner hit and a native portable fixture both produce
10 damage, object removal and electronics mask 1/counter 360. A separate
frontend fixture exercises purchase and a prepared return. Original protection,
opponent hits, expiry-edge behavior and effects remain unverified.

## Prepared Nitro comparison boundary

One prepared world-41 original capture and the native timing regression agree
on charge counts and timer samples for activations at ticks 504 and 702, with
a rejected activation at tick 522 during the first boost. A separate native
garage fixture matches the original count-one Nitro HUD rectangle at all 384
RGB565 pixels. The compared original charges were injected; garage purchase,
other boost trajectories, cars and tracks, EMP boundaries, sound and effects
remain unverified. See [Nitro evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#prepared-nitro-activation-and-status-strip).


## Prepared Jumpjet comparison boundary

A prepared original world-41 run confirms two grounded Jumpjet activations,
an airborne rejection and sound request 366. A separate native garage run
matches both activation/charge samples, the immediate vertical velocity and
four airborne height/velocity samples within `1e-5`, plus all 384 pixels of the count-one HUD region.
Other purchase levels, sloped activation, continuous landing, other cars and
tracks, particles and audible mixing remain unverified. See
[Jumpjet evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#prepared-jumpjet-activation-and-vertical-motion).


## Nitro motion and Fun upgrade boundary

A prepared stock-car world-41 original and a QA-prepared native run agree
within `1e-7` on twelve sampled XY/planar-velocity vectors through a barrier
impact and second Nitro activation; timer and charges agree exactly. The
comparison exposed and corrected use of Time Trial upgrade defaults in Fun
races. A native garage fixture checks a 1/1/1 motor/tire/armor purchase and
its resulting setup; a separate original bought-car capture now matches those level-one attributes and a Jumpjet charge/HUD, while other levels and further upgraded-car motion remain unverified.
See [evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#nitro-trajectory-and-fun-garage-upgrade-levels).


## Purchased moving Jumpjet boundary

One original and one native Capture the Flag run buy identical level-one
motor, tire, armor and Jumpjet upgrades. Fourteen sampled XYZ position,
velocity and pitch states from acceleration through purchased-item use and
post-landing movement match within `3e-6` per component; sampled airborne state
and remaining charge agree exactly. Their match-limit configurations differ,
and the limit did not expire. Other cars, tracks, upgrades, continuous landing
and presentation remain open. See [evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#purchased-upgraded-car-and-moving-jumpjet-comparison).


## Purchased Jumpjet Ammo Up boundary

One original and one native Capture session consume a purchased level-one
Jumpjet charge, then restore it from zero to one through a position-prepared
Ammo Up contact. Both request sound IDs 366, 419 and 423; the original runner
returned 1 after deliberate shutdown. Natural pickup, other extras and
audible mixing remain unverified. See [evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#purchased-jumpjet-ammo-up-restoration).


## Natural two-participant Deathmatch Missile boundary

One isolated two-participant original Deathmatch run
(`20261206T204933Z-2050161`) with zero state injection purchased ID-3 Missiles
in the garage and destroyed a stationary second participant in two keyboard-aimed
shots (`60 -> 20 -> -20`, `source = 0`, `score[0] = 0 -> 1`, 120-update respawn).
A native deterministic fixture replays both launch poses/velocities and target
poses on flat geometry, matching damage, attribution, scoring, combat matrix
`[0][1] = 1`, and 120-update respawn. Moving targets, other weapons, and
multi-player result screens remain unverified. See
[natural duel evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#natural-two-participant-deathmatch-missile-kill-and-respawn).


## Fun Mode HUD layout, banners, and audio boundary

Static disassembly (`0x43c0d8..0x43c0df`, `0x43d340..0x43d447`,
`0x43d5a0..0x43dc4f`, `0x43e4c0..0x43e6ab`, `0x43fdd0..0x43fe41`,
`0x40c160..0x40c41e`, `0x40b100..0x40b222`) and original captures (`frame_full_000000.ppm`
world-41 CTF tick 0, `frame_full_000800.ppm` world-41 Keep tick 800, and
`20261206T223935Z-2183425` Model 3 Nitro/empty Laser) confirm the 9-pixel 5x5
blue `x` minimap flag marker, Keep `PTS: X.Y` decimal formatting (DAT `225` at
`+14y`), 1-player minutes-limit timer at `(500, 44)`, absence of Time Trial
countdown lamps at tick 0, stacked event banners (`Attack Bonus!` DAT `236` +
combo `x`, `Armor up!` DAT `239`, `Ammo up!` DAT `234`, `0xffb000 -> 0xffffff`),
empty-weapon click `414`, and Nitro/EMP loops `380`/`415`. Native `time-trial-hud`,
`audio-clip`, and world-41 Capture/Keep/repair/ammo frontend captures pass;
multiplayer HUD layouts and timed-HUD pixel-exact full-frame diffs remain
unverified. See
[Fun HUD evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#fun-mode-hud-layout-keep-decimal-score-and-minimap-flag-marker).


## Fun Flag RNG repeated-session, Countdown Esc, and World-43 Keep boundary

Two world-41 CTF launches (`20261206T211747Z-2084631`, `20261206T212313Z-2091750`)
verify `0x4191a7` (`timeGetTime()` -> `0x44ebf0`) produces distinct seeds and
initial flag XYZ on fresh launches, and consecutive Match 1 -> Cancel -> Match 2
advances `0x46f1ec` without re-seeding. Runs `20261206T212313Z-2091750` and
`20261206T223221Z-2175561` confirm both active-play and pre-green countdown
(`293` ticks) `Esc` -> Pause -> Cancel race -> Race results -> Overall Rating ->
Fun tracks. Zero-injection World-43 Keep run `mcr12-keep-world43-uninterrupted`
confirms natural pickup (`tick 547`) and `15` uninterrupted periodic awards to
`PTS: 1.6` at exact `241`-tick intervals. A native consecutive-session test
(`Deathmatch -> CTF -> Keep -> Restart`) verifies zero stale state.
Carried-flag destruction Esc, worlds 44–51 runtime samples, and multi-participant
cancellation remain unverified. See
[candidate evidence](../analysis/evidence/MCR-12-FUN-CANDIDATE-LIST.md#repeated-launches-and-consecutive-matches)
and [pause evidence](../analysis/evidence/MCR-12-FUN-PAUSE-CANCEL.md#capture-the-flag-pause-and-cancellation).


## Natural drive-over Ammo Up and 2P Deathmatch Laser boundaries

Isolated zero-injection Wine capture `mcr12-natural-ammo-up` (world-41 CTF,
Model 0 Micro) fires naturally equipped `weapon0_id = 1` (`1 -> 0` at tick
`372`) and collects `defn = 10` (`Ammo Up`) slot `13` by driving over it
(`0 -> 1` at tick `552`), logging `audio_events.txt` `id=419`/`id=423` and
rendering the `Ammo up!` HUD banner (`orig-natural-ammo-up.png`). Isolated
zero-injection 2P Deathmatch capture `20261207T010353Z-2318028` buys Level-3
ID-4 Laser and destroys stationary P1 in two aligned shots (`60 -> 20 -> -20`
at ticks `564`/`577`, `source = 0`, `score[0] = 1`, `id=398`/`399`/`364` audio,
`Attack Bonus!` split-screen frame `orig-2p-dm-laser-kill.png`), with respawn
at tick `697` (`120` updates later). `tests/fun/fun_mode_session_test.cpp` replays
this Laser kill and respawn deterministically. Moving targets, natural 2P
EMP/ID-8 multi-hit, and multi-player result screens remain unverified. See
[natural Ammo Up & Laser evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#natural-drive-over-ammo-up-collection-zero-state-injection).

## MCR-13 two-car steering input boundary

Pinned executable SHA-256 `75df2508…26d18af`. Evidence:
[two-car replay steering](../analysis/evidence/MCR-13-PAIR-REPLAY-STEERING.md#right-steer-throttle-sign-and-brakereverse-2026-12-08).

| Check | Status | Tolerance and basis |
| --- | --- | --- |
| P0 right steer (+1, `mcr13-mine-buy-b` polls 546..623), model 0 position and planar velocity | `PASS` (bounded) | Embedded original trace, `combat-scenario` `kOriginalRightSteerTrace`, tolerance `1e-6` (the existing left-steer check, model 4). Full-course native replay: within `6e-8` over 546..700. |
| P0 left steer (-1, same capture, polls 504..534) | `PASS` (bounded) | Same run; full-course replay within `5.1e-9` (vx) over 480..545. |
| P1 (model 0, scripted throttle) in the same capture | `PASS` (bounded) | Full-course replay exact (`<1e-20`) over 480..809. |
| Steer and throttle key arithmetic (poll `0x447f50`), default driver-0 bindings | `PASS` (static) | Read from the pinned x86 and the shim key map; `original-physics` checks the native mapping, the opposite-key cancellation and the sign. Static evidence only. |
| Reverse and brake (down key, throttle < 0) against the original | `NOT_COMPARED` | No captured DOWN span in the repository. Solo course-24 reverse-phase drift remains open (`docs/DEVIATIONS.md`). |
| Steering byte-to-float scale | `UNVERIFIED` | Division by 100 not located; observed values are exactly ±1.0. |
| Analog steering input | `NOT_COMPARED` | Not decoded; the QA path uses the keyboard only. |

## Native LAN comparison boundary

[MCR-16](MCR-16-LAN-REPORT.md) reports three distinct comparisons.
Each [paired reference](../analysis/evidence/MCR-16-NETWORK.md)
uses two isolated original processes and a common host seed. Compare
matching rounds and committed coordinator visits. Exclude local wall
times, poll counts, input requests awaiting delivery and display
contents outside the selected masks. Report all differences, including
the original effects stream. A repeat uses a separate original launch,
which can choose a different seed or participant order.

A native application comparison checks agreement between independent
executables from their own journals. Both see the host-approved setup
and game commands, with equal state and ordered event digests checked
at each tick. Rendering, audio, command buffering times, private profiles
and local camera choices may differ. A [cross-game replay](../analysis/evidence/MCR-16-NETWORK.md#strict-versus-replays-after-the-quarter-turn-change)
runs the observed commands from one original round. It requires every
projected discrete field and floating-point bit to match at the same
observation boundary. Compare the separate results and rating regions
on both machines. A masked screenshot establishes only those pixels.
No numerical allowance applies. For a [score-limited arena](../analysis/evidence/MCR-16-NETWORK.md#fun-objectives-and-the-runout-boundary)
require the auxiliary LNF2 projection as well. Compare the float words
of a ground or carried flag and the active Keep clock at each step.
For LND1 captures compare each delivered and retired participant
bitmap over the complete command stream. No target alone can show
whether a repeated command was received again.
The timed LNP3 samples predate those channels. They cover scores, cars,
RNG, finish and end panels but cannot certify the owner or coordinate
words on their own. Passing a replay cannot establish
live playability, full executable equivalence or compatibility with
DirectPlay. The [harness guide](QA-HARNESS.md#native-lan-checks)
lists the independent checks and timing bounds.
