---
title: "MCR-10 Development History and Fidelity Record"
summary: "Reconstructed chronology of Draft PR #13 from the merged MCR-09 baseline to code head 18486d2, with phase-by-phase status, important corrections, preserved visual evidence and current limits."
category: tracking
status: current
tags:
  - mcr-10
  - history
  - pr
  - fidelity
---

# MCR-10 development history and fidelity record

This note reconstructs the whole of Draft PR #13
(`mcr-10a-dynamics-foundation`). It exists because the PR description was
replaced several times, so earlier statements, screenshots and comparisons
disappeared from the visible history. The note preserves them and separates
dated results from current validation.

- **Baseline:** merged MCR-09 PR #12, merge commit
  `9c08917c975cb0a3ffcab19b075965389d6e331f` (2026-11-13).
- **Current code head for every current-state claim:** `18486d2` (2026-11-20,
  eighty-eight commits ahead of `main` before this record was added). The
  documentation-only commits after it do not change engine or test code; the
  published branch head is recorded in the PR description.
- **Canonical reference:** `AsphaltDuell.exe` SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  `datfile.dat` SHA-256
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.

Status words follow [COMPARISON.md](COMPARISON.md): a passing test is not a
fidelity claim, and an older dated result is not evidence for a later head.

## How the history was recovered

1. The complete commit list of `main..18486d2` (eighty-eight commits).
2. All seventeen PR body revisions returned by GitHub's
   `pullRequest.userContentEdits` GraphQL field, including the original
   2026-11-13 description and the 2026-11-14/17/18 replacements.
3. The three retained PR comments (2026-11-19/20), which still host the
   current before/after triptychs.
4. GitHub attachment URLs from those revisions and comments; old URLs remain
   stable and are reused rather than re-uploaded.
5. Retained local captures under ignored `analysis/raw/`, evidence notes under
   `analysis/evidence/`, and the current source/test tree.

Limits: GitHub does not retain deleted comments, and it exposes the text of
body revisions but not attachments that were removed from every revision. No
frame-locked MCR-09-vs-MCR-10 capture exists, so that pair is presented as a
same-course/native-only comparison, not a matched pair.

## Baseline: where MCR-09 left the project

MCR-09 (PR #12, merged 2026-11-13) delivered the first playable native A1
slice:

- deterministic 120 Hz fixed-step vehicle simulation, reset and
  tick-indexed replay (v1/v2);
- A1 course raster following, axle-based vehicle projection, wheel animation
  and a ground shadow derived from the captured stationary quad;
- the traced face visibility and painter order, plus fixed-point face lighting
  from one A1 draw;
- native-only validation: **37/37** dev and **33/33** core tests at its final
  head; a 1,800-tick replay image set at ticks 30/240/480/900.

MCR-09 explicitly did **not** claim original handling, camera, contact,
collision or moving-pose parity. Acceleration, steering, wheelbase/radius
scale and moving shadows were inferred. There was no original/native
differential harness and no original start-grid, race-lifecycle, hazard or
multilayer evidence.

Preserved MCR-09 visual, native-only (PR #12 description, still hosted):
![MCR-09 native A1 replay at ticks 30, 240, 480 and 900, with enlarged car details](https://github.com/user-attachments/assets/b09b299d-d307-4040-81fc-47dff19c61af)

## Chronology at a glance

| Date (2026) | Commit range | Phase | Main contribution | Result at that point |
| --- | --- | --- | --- | --- |
| 11-13 | `4fa91db`, `cc50e8a` | Foundations | 8-model attribute table, `+0x8b8 = 120`, update order, grip/slide flag, skid evidence, first original-physics/collision/shadow port, all-35-course drive selection | Native-only; attributes and runtime telemetry evidence; 40/40 dev, 36/36 core |
| 11-14 | `0925c9d`..`f0f3208` | Driving, contact, QA integration | Active original-state loop, differential QA record, steering-sign correction, barrier collision/ellipse, scenery occlusion, wheelbase/drift wheel, multi-course shadows | First matched driving captures; engine/renderer corrections; 41/41 dev |
| 11-15 | `24e7b02`..`5175aec` | Start-grid trace | Time Trial seed boundary, model correction, slot-1 implementation and evidence caveats | Selector-3 descriptor observed; all-course rule still open |
| 11-17 | `583edba` | Start grid and shadows | Multi-model start pose, reconstructed ground-shadow pipeline, 35-course/8-model QA, 7-direction comparison | 35/35 seed pose/extent/camera, 15/15 body dumps, 44 grid pairs |
| 11-18 (early) | `d996d9a`..`301d2d2` | Race lifecycle, hazards, HUD, multilayer | Time Trial countdown/false-start/respawn/finish, barrier damage, attributes, boosters, hazards, off-road, one-lap, minimap/timer/HUD, explosion overlay, HUD sprites, bridge fixture, drift smoke, course-4 jump | Large verified block plus documented approximations |
| 11-18 (late) | `558cf32`..`ce899f3` | Ground selection and jump | Exact multilayer ground, stored-throttle rules, drift smoke pool, course-10 bridge round trip, course-4 ramp + booster jump | Bridge 6,450 ticks and jump 1,398 ticks MATCH |
| 11-19 | `7f7b096`..`36fbfe1` | Bounce, airborne render, wheel effects | Course-4 bounce pre-death window, airborne body/shadow correction, drift lean, `1/256` wheel anchors, smoke/dust ribbon compositor | c3/c8 frame MAE reduced; 26/26 retained captures MATCH |
| 11-20 | `a39b1a8`, `18486d2` | Volcanic and occlusion | Theme-9 volcanic off-road rule; course-21 partial disappearance proven original | c27 1,184 ticks MATCH; no renderer change for c21 |

## Phase detail

### 2026-11-13 — foundations and original-data evidence

The first two commits established the data and the update structure rather
than gameplay parity. `4fa91db` recovered the 8-model × 28-byte attribute
table at `0x0046c8b0` (`FUN_0044edf0`), the `FUN_0044fc20` UI metric doubles,
the `+0x8b8 == 120` integration divisor, the `FUN_004201b0` update order and
the `+0x8b4` grip/slide flag. `cc50e8a` ported the first original movement,
contact, collision and skid paths and per-model ground shadows.

The original description preserved here shows the scope honestly: native
physics, course contact, drifting, skid marks and per-model shadows were
implemented, with 40/40 dev and 36/36 core tests, but no original/native
matched driving result. The first visual evidence was native-only:

- Course A1, model row 1, variant 0 (DAT 279):
  https://github.com/user-attachments/assets/92e01eb8-1932-4d41-8d63-5efe0c47cc26
- Course G5, model row 7, variant 12 (DAT 343):
  https://github.com/user-attachments/assets/b9904cc4-5f00-4cae-8a15-c8b3c293d8f0

`cc50e8a`'s review images remain hosted: model-0 and model-4 ground shadows
(`ebb9dae8-3b29-491a-9187-fe4ea86249b2`,
`6784256e-d2db-4ada-82c5-75741e3ee3d2`), model-2 drift plus four-wheel skid
marks and barrier contact (`e0f821ef-93f7-4c9a-8541-ddf530752094`), and the
course-C2 terrain view (`893c9e96-7242-47a1-b038-272d78d0981e`). These are
native reconstruction diagnostics, not original comparisons.

### 2026-11-14 — active loop, differential QA and handling corrections

`0925c9d` aligned the active race loop and added the first differential QA
record. It also began the correction cycle that characterizes MCR-10:
steering input sign and Branch B reverse yaw (`06c56c4`), a non-original wall
drag removed, model-derived barrier ellipse (`13ef2da`), the 640-pixel
visibility bounds restored (`f0f3208`), and the model-derived wheelbase plus
drift wheel amplification (`3d9c21a`).

This phase produced the first original/native driving captures, but they were
still bounded: the QA harness compared a 360-tick course-0 replay, and the
steering/grip conclusion remained mixed (the seeded Up+Left window disagreed
on grip for all 22 matched samples). Passing native tests were not treated as
original parity.

The PR description at this time was replaced four times. The surviving
attachments are native-only A1 frames and detail crops from the current
viewer build, including the start pose (`f5d86bbb-3fe1-4fa4-967d-bc93709a897a`,
later `7727d7b1-073b-4461-bec4-56112449babf`) and the countersteer pose
(`96faa801-de92-4bd6-a6c8-46e81e33d31f`, later
`b89e0454-6aa6-44c0-8c93-695c3fe8d66b`). They are retained in the gallery as
"native-only, earlier build".

### 2026-11-15/17 — start grid and shadow pipeline

The 2026-11-15 work traced the Time Trial seed boundary and replaced the
unresolved slot guess with the observed selector-3 path
(`0x41af88` → `FUN_00422290`, literal descriptor 1). The 2026-11-17 work
generalized it: each course's own DAT slot-1 pose, the model-bound `+0x80c`
correction, the camera raster origin and seed-time contact state.

Final start-grid results (still current):

- `compare_mcr10_original_matrix.py`: **35/35 PASS**, maximum position
  difference `4.95e-9`, yaw `4.75e-9`, extent equal at print precision.
- `compare_mcr10_body_captures.py`: **15/15**, `bounds=eq`, `dy=[0,0]`,
  `max_abs_dx <= 0.013 px`.
- 44 non-frame-locked in-race pairs, 7 start directions, 35 courses:
  **97.3%–100.0% exact** (mean **99.7%**) in the `(240,170,400,280)` window.
- Multi-model ground shadows: canonical A1 539-pixel mask
  `0x74a67a716043d250` preserved; all 8 models project valid shadows.

The native-only start-grid montage from that description is still hosted:
![Native Time Trial start-grid poses and reconstructed multi-model ground shadows across 5 start directions](https://github.com/user-attachments/assets/31978455-726e-4b41-9e48-e08c0d85805e)

The stronger original/native start-grid montage is a local retained artifact
(`analysis/raw/mcr10-start-grid/comparison/by-course/courses-00-06.png`); it is
reproduced in the PR gallery. It is not frame-locked; the metric is whole-crop
agreement including the HUD and car, not background-only parity.

### 2026-11-18 — Time Trial lifecycle, hazards and multilayer ground

This was the largest phase. It added, in order:

1. **Multilayer collision world** (`d996d9a`): DAT course payload metadata,
   per-layer candidates, and the first stored-throttle/airborne rules.
2. **Time Trial session** (`fb08d37`, `42a2a02`): countdown stages at
   120/240/360 ticks, start-line false start by crossing a kind-2 checkpoint
   segment before green (`FUN_0040ef00`, `FUN_0040d380`), 120-tick respawn on
   the last crossed segment (`FUN_0040ab00`), and the post-finish control lock.
3. **Barrier damage** (`dad8302`, `b036646`): the model-derived ellipse and
   damage formula replaced the earlier approximation; the non-original wall
   drag stayed removed.
4. **Attributes, airborne, off-road and hazards** (`b41921b`..`af05789`):
   eight-model dataflow at the Time Trial upgrade levels, signed full-grip
   speed, airborne steering/throttle, landing velocity transform, no-throttle
   touchdown rule, compounded off-road throttle, oil/glue/type-2/type-5
   effects, and green/red boosters.
5. **Race presentation** (`9766cb7`..`a6d4e7f`): starting-lamp state, timer
   format, minimap outline, HUD layout fit, decoded HUD digits (resources
   198–217), `BZ:` label (252), and a frame-fitted destruction overlay.
6. **One-lap lifecycle** (`89f9d48`..`3064872`): lap total 1 read from the
   original, planner-routed one-lap capture, finish lock and post-finish
   braking; the capture matches over **3,468 ticks**.
7. **Exact ground selection and jump** (`558cf32`..`ce899f3`): float32
   heightfield, exact edge-crossing height, four-anchor AABB, unpitched
   forward during active steering, no landing off-mesh, drift smoke, the
   course-10 bridge round trip and the course-4 ramp + booster jump.

Historical status at the interrupted goal boundary (commit `b66fafe`) is
preserved in [the historical handoff](HANDOFF-HISTORY.md#historical-snapshot-interrupted-mcr-10-goal-2026-11-18-commit-b66fafe).
It is a dated snapshot: several "still open" items were closed later by the
course-4 jump, drift-smoke, airborne, drift-lean and volcanic work.

The 2026-11-18 description replacement kept the start-grid images and added
the Time Trial/hazard status. Its "still open" list named multilayer, jump and
smoke as blockers; all three were subsequently addressed. The current PR body
must not repeat that stale list.

### 2026-11-19 — bounce, airborne render and wheel-region effects

- **Course-4 bounce** (`7f7b096`..`f5e12e2`): the owner-reproduced huge bounce
  is reproduced over the pre-death window `[0, 2801]`; the input latch is
  excluded as a cause; the first out-of-tolerance tick (2803) is inside the
  deferred destruction/respawn window. A 512-byte v2 telemetry record streams
  the driver movement/slope inputs.
- **Airborne render** (`389a969`): the body path consumes no height state, so
  the inferred `*119.0` upward shift was removed; the shadow's only height
  term is the instruction-verified `v118` sun displacement. Apex frame diff
  dropped **5248 → 55 px**, tick 1040 became frame-identical, and 84.8% of the
  total 140-frame diff disappeared. D-10 remains a bounded mid-flight
  negative-pitch shadow-edge residual.
- **Drift lean and wheel effects** (`36fbfe1`): signed `lat_accel` was
  restored for `FUN_0040b9c0` body lean, the `0x45c61c` recenter scale was
  corrected from `0.000390625f` to `1/256`, and the 72-tick off-road dust
  cooldown, 12-slot ring, `.data 0x46484c` noise table, ribbon compositor and
  `FUN_00423c50` pre-body pass order were reconstructed. Whole-frame mean MAE:
  `c3` **0.675 → 0.245**, `c8` **0.773 → 0.155**; car-box `>24` px counts fell
  84%–97%.

The PR comment with the before/after triptychs is the primary surviving visual
evidence for this phase and is reproduced in the gallery.

### 2026-11-20 — volcanic off-road and course-21 occlusion

`a39b1a8` recovered the theme-9 rule at `FUN_00408590`
`0x408883..0x40897c`: while `+0x7c8 != 0` and theme `+0xa10 == 9`, a
velocity-derived byte arms a 9–47 tick timer, subtracts 2 health, applies the
`FUN_0040d190` lava vertical velocity and accumulates a steering kick. Course
27 now MATCHes all **1,184 ticks** (peak raw pose `6.9e-6`, speed `5.1e-6`,
yaw `9.9e-6`, `pos_z` `5.5e-9`, `vel_z` `4.3e-7`). Frame MAE fell from
`22.4626` to `0.1436`.

The same session proved course-21's partial-body disappearance is original
behavior: the car is progressively clipped by a moving course
visibility-layer boundary and reappears at tick 3245. The former "dense
collapse" was a batch-end capture artifact; no renderer change was made.

## Corrections and superseded claims

| Earlier claim or implementation | Correction | Evidence |
| --- | --- | --- |
| Airborne body needed a `*119.0` upward screen shift | The body path consumes no height state; the shift was an inference and was removed | `FUN_00423c50` → `FUN_00416e60`/`FUN_00413700`; apex diff 5248 → 55 px (`MCR-10-COURSE-4-AIRBORNE-RENDER.md`) |
| Neutral-steering yaw snap needed an airborne gate | x86 gates only on the latched steer target and smoothed steering; the extra gate froze the post-touchdown yaw | `0x408982..0x408a50`; course-4 jump and bridge 6,450 ticks MATCH |
| Barrier collision needed a wall drag | The drag was not original; the model-derived ellipse and damage formula replace it | `FUN_00409650`; wall-hit captures (`MCR-10-QA-MATRIX.md`) |
| Course-21 car collapsed in the native renderer | Original does the same; the dense collapse was a `--drive-capture-at` batch-end artifact | aligned frames, exact dense native window (`MCR-10-C21-DISAPPEARANCE.md`) |
| Volcanic divergence was a `surface_layer` mismatch | `surface_layer` (`+0x7b8`) and `surface_index` (`+0x7c8`) were mixed; the missing rule is the theme-9 effect | course-27 table (`MCR-10-VOLCANIC-SURFACE.md`) |
| Time Trial start slot was contradictory | Selector-3 path uses literal descriptor 1; selectors 1/5/6 use the separate `[0..7]` path | 35/35 matrix (`MCR-10-START-GRID-DATA.md`) |
| The underpass case was course 11 | It is course 10; the 240-tick case and the 6,450-tick round trip are course 10 | `bridge_c10_round_trip.json` |
| Bridge peak raw pose was `1.1e-4` | The current recheck measures `7.1e-6`; `1.1e-4` is an earlier dated result | `analysis/raw/qa-harness/bridge-c10/compare-battery/diff_report.md` |
| Course-4 jump peak raw pose was `6.2e-5` | The current recheck measures `7.4e-6`; `6.2e-5` is the 2026-11-18 official result | `analysis/raw/qa-harness/c4-ramp-jump/compare-final/diff_report.md` |
| Drift smoke was "not investigated" | `FUN_0040b460`/`FUN_00413060`/`FUN_00413220`/ribbon compositor are implemented and frame-verified | `c3`/`c8` MAE (`MCR-10-DRIFT-LEAN-AND-WHEEL-EFFECTS.md`) |
| Minimap had no car marker | A fitted world-to-minimap marker is drawn; pixel parity is not claimed | `MCR-10-TIME-TRIAL-REPORT.md` post-report update |
| HUD was a placeholder font | Digits 198–217 and `BZ:` 252 are decoded; `LAP`, colons, status bar and banners remain placeholders/undrawn | `formats/ASPHALT-DUELL-HUD-SPRITE.md` |
| Explosion was `FUN_0040c840`/`FUN_0040d380` | Those candidates were wrong; the renderer was not located, so the effect is a frame-fitted 2D overlay | negative search note (`MCR-10-TIME-TRIAL-REPORT.md`) |
| The 35-course script reported 34 PASS + 1 native-missing | Harness now sends SIGINT and keeps buffered output; it reports 35/35 | `compare_mcr10_original_matrix.py` |

## Current fidelity status (code head `18486d2`)

| Area | Status | Basis and boundary |
| --- | --- | --- |
| Vehicle attributes and Time Trial upgrade levels | **VERIFIED** | Eight models match 15+ captures; `max_health` 60–100; Time Trial fixes engine +2 / tires +2 / armor +0. Other upgrade levels are formula-only. |
| Start slot, seed pose, extent, camera origin, seed contact | **VERIFIED (bounded)** | 35/35 courses, rows 0–7; max pos `4.95e-9`, yaw `4.75e-9`; image framing 97.3%–100% exact. |
| General driving/steering/grip | **PARTIALLY VERIFIED; general parity UNVERIFIED** | Closed-loop captures match on many scenarios, but one seeded Up+Left window still disagrees on grip for 22/22 samples; no general steering proof. |
| Barrier collision and damage | **VERIFIED (bounded)** | Course-0 `wall_hit` capture MATCH; model-derived ellipse, damage formula, no extra drag. Course 24 exercises the boundary but its tick-283 graze is `3e-5` inside the ellipse (reverse-phase drift). Non-barrier obstacles, high speed and height-aware cases remain open. |
| Multilayer/ramp/ground contact | **VERIFIED (bounded)** | Course-10 round trip 6,450 ticks, course-4 ramp+jump 1,398 ticks, course-24 hop 360 ticks; per-wheel ground heights and other models remain unverified. |
| Course-4 bounce | **PARTIALLY VERIFIED** | Pre-death `[0,2801]` matches; tick 2803 is inside the deferred post-death window; off-map background repetition is untraced. |
| Shadows/occlusion | **VERIFIED (bounded)** | Canonical A1 mask, 8-model projection, 44 start-grid pairs, airborne placement; D-10 mid-flight shadow edge is bounded/open. |
| Skids/smoke/dust | **VERIFIED (bounded) / visual residual** | c3/c8 frame MAE and pass order; private-LCG fade phase, wheel-spoke phase and theme-1/9 dust kinds remain open. |
| Countdown, false start, respawn, finish | **VERIFIED (bounded)** | Course 0 row 2 matches; all 35 courses reproduce false start; one-lap 3,468 ticks MATCH. |
| Hazards/off-road/boosters | **VERIFIED per record** | Oil, glue, type 2, type 5, green/red boosters, class-1 off-road, theme-9 volcanic; snow/water themes and mines are unmeasured. |
| Minimap, timer, HUD | **PARTIALLY IMPLEMENTED** | Minimap outline + fitted marker; timer/lap verified; digits and `BZ:` decoded; `LAP`, colons, status bar and banners remain placeholders; explosion/lamp are approximations. |
| Differential QA | **DELIVERED** | Merged PR #14 harness: 256-byte telemetry, pre-HUD frames, official `compare`; current rechecks listed below. |

## Validation at the current head

Re-run locally on 2026-11-20 from `18486d2` with the canonical assets present:

```sh
cmake --preset dev  && cmake --build --preset dev  -j4 && ctest --preset dev  --output-on-failure
cmake --preset core && cmake --build --preset core -j4 && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py
```

- dev **47/47**, core **43/43**, `check_docs.py` passed.
- Focused current rechecks with the official `compare` (no Wine re-run):
  - `c4-ramp-jump`: 1,398/1,398 aligned, MATCH; peak raw pos `7.4e-6`,
    speed `5.2e-6`, yaw `5.0e-6`.
  - `c3-drift-lean`: 1,134/1,134 aligned, MATCH; mean frame MAE `0.2458`.
  - `c8-offroad-dust`: 1,737/1,737 aligned, MATCH; mean frame MAE `0.1555`.
  - `c27-volcanic-ground`: 1,184/1,184 aligned, MATCH; peak raw pose
    `6.9e-6`; mean frame MAE `0.1436`.
  - `bridge-c10`: 6,450/6,450 aligned, MATCH; peak raw pose `7.1e-6`,
    mean frame MAE `0.1605`.
- Known exceptions, unchanged: `c4-bounce` diverges at tick 2803 (deferred
  post-death window); the pre-green `false-start-*` captures diverge after
  the destruction tick because dead-car physics is not modeled.

Manual test command:

```sh
build/dev/mcr_race_viewer --drive --time-trial --course 4 --model 2 --variant 8
```

Drive east, take the northeast curve, then west over the ramp boosters to
exercise the jump. For the bridge, use course 10; for the volcanic rule,
course 27.

## Remaining fidelity gaps

1. Course-24 reverse-phase drift from tick 223 (separate root cause from the
   course-4 yaw snap) and the tick-283 wall graze.
2. Post-death / dead-car physics and the course-4 bounce tick-2803 window;
   off-map background camera math.
3. Non-barrier obstacles, high-speed and height-aware collisions.
4. Explosion renderer, lamp sprite, `LAP`/colon sprites, status bar and banner
   mapping; minimap marker pixel parity.
5. D-10 mid-flight shadow edge; shared-RNG skid fade phase; wheel-spoke spin
   phase; theme-1/9 dust captures.
6. Snow/water off-road tables, mine/control-malfunction status, and the
   second model/variant generalization of the course-4 jump.
7. General steering/grip parity and full camera/frame parity.

## Preserved attachment inventory

The PR body displays the most useful images; this inventory keeps every
still-hosted URL that the recovered description revisions and comments
referenced, so a later replacement cannot silently drop it. URLs were checked
on 2026-11-20 and require repository authentication while the repository is
private.

### Recovered PR #13 body attachments (2026-11-13–18)

| Date | URL suffix | Caption | Kind |
| --- | --- | --- | --- |
| 11-13 | `92e01eb8-1932-4d41-8d63-5efe0c47cc26` | Course A1, model row 1, variant 0 (DAT 279) | Native-only |
| 11-13 | `b9904cc4-5f00-4cae-8a15-c8b3c293d8f0` | Course G5, model row 7, variant 12 (DAT 343) | Native-only |
| 11-13 | `ebb9dae8-3b29-491a-9187-fe4ea86249b2` | Model 0 (`Micro`) dynamic ground shadow | Native-only |
| 11-13 | `6784256e-d2db-4ada-82c5-75741e3ee3d2` | Model 4 (`Transporter`) dynamic ground shadow | Native-only |
| 11-13 | `e0f821ef-93f7-4c9a-8541-ddf530752094` | Model 2 drift, four-wheel skids and barrier contact | Native-only |
| 11-13 | `893c9e96-7242-47a1-b038-272d78d0981e` | Course C2 terrain elevation | Native-only |
| 11-14 | `3bc723b6-4d45-4438-b1b0-85e87c20bc3b` | A1 early-drive frame, actual tick 30 | Native-only |
| 11-14 | `6d8cde20-db38-459f-8460-0a67f5b3a9b0` | A1 hard-left turn, tick 420, 112 skid segments | Native-only |
| 11-14 | `6900eca7-713f-4fc1-b5b6-72da6ced6a9c` | 2x detail crop of the same tick-420 frame | Native-only |
| 11-14 | `2934144c-744c-483e-9e8a-6f1bcd38d782` | A1 held initial pose, tick 30 | Native-only |
| 11-14 | `f61c43fb-d063-4116-80c8-3676f39f1e7c` | A1 Up+Left, tick 240, 320 skid segments | Native-only |
| 11-14 | `8ba94277-9e81-49bd-96dc-5ac2d3e2f720` | 2x detail crop of the tick-240 skid frame | Native-only |
| 11-14 | `af2e70b2-a665-44ef-aae5-9f9f0aaa831f` | Countersteer sequence, ticks 30/120/180/240 | Native-only |
| 11-14 | `5fdbf458-ef35-4d8f-b1b3-705ccd820c80` | Tick-240 car and skid detail, 108 segments | Native-only |
| 11-14 | `f5d86bbb-3fe1-4fa4-967d-bc93709a897a` | A1 start scene, tick 30 | Native-only |
| 11-14 | `96faa801-de92-4bd6-a6c8-46e81e33d31f` | A1 countersteer, tick 240, 108 segments | Native-only |
| 11-14 | `7727d7b1-073b-4461-bec4-56112449babf` | A1 start pose, 1280×920, tick 30 | Native-only |
| 11-14 | `b89e0454-6aa6-44c0-8c93-695c3fe8d66b` | A1 countersteer, tick 270, 228 segments | Native-only |
| 11-17 | `31978455-726e-4b41-9e48-e08c0d85805e` | Start-grid poses and multi-model shadows, 5 directions × 5 rows | Native-only |

Base URL: `https://github.com/user-attachments/assets/`.

### Retained PR #13 comments (2026-11-19/20)

| Date | URL suffix | Caption | Kind |
| --- | --- | --- | --- |
| 11-19 | `2ee21bf5-0fdd-4fc2-880d-4f39ab4ae5f7` | Course-3 drift lean tick 420, before | Original/native/diff |
| 11-19 | `3a31cc65-ab5c-4623-8410-ad9d33c7ea32` | Course-3 tick 420, after | Original/native/diff |
| 11-19 | `893d0bae-c300-4e8e-beac-70fa635584d6` | Course-3 tick 1043, before | Original/native/diff |
| 11-19 | `a4529a6a-e20a-4aaa-b82b-9e3f1b6ff531` | Course-3 tick 1043, after | Original/native/diff |
| 11-19 | `25be8553-a5d6-4809-b38b-5ec2b11b8ae5` | Course-8 dust tick 560, before | Original/native/diff |
| 11-19 | `aab85f7a-d5ad-4cbd-b0e0-d1a55c98c41b` | Course-8 tick 560, after | Original/native/diff |
| 11-19 | `8c44850f-e653-4b2f-b4bb-3f29a61f0ead` | Course-8 dust tick 1530, before | Original/native/diff |
| 11-19 | `5d9c911e-2cd6-43fa-bcbf-54d56e757b4e` | Course-8 tick 1530, after | Original/native/diff |
| 11-20 | `ba977295-faf6-4465-b865-7fac3d2fa7d1` | Course-27 volcanic tick 630, before | Original/native/diff |
| 11-20 | `7f5d7902-4a1c-4881-9226-38db9205118d` | Course-27 tick 630, after | Original/native/diff |
| 11-20 | `83c85d1a-97bb-409c-979c-021410f9b308` | Course-21 aligned tick 3240/3241 | Original/native/diff |
| 11-20 | `04c35fb2-4ddf-4b8a-b447-2b16f2062e42` | Course-21 exact native tick 3244 | Native exact |

### Early differential QA published in merged PR #14

These compare the early MCR-10 branch (`1138165`) with the original. They are
retained here because they are the first matched original/native MCR-10
evidence, but they belong to PR #14's description, not to a surviving PR #13
revision.

| Date | URL suffix | Caption |
| --- | --- | --- |
| 11-17 | `4c0bc6f1-5f71-424f-ad0c-267061057af9` | Tick 0 original/native/diff, MAE 0.1259 |
| 11-17 | `f18b1a98-c808-49ef-852b-53851268ecae` | Tick 119 straight launch, MAE 0.2313 |
| 11-17 | `0e14897b-e6e7-49b8-9fae-64c5fc2732af` | Tick 180 left drift and skids, MAE 28.88 |

### Local retained artifacts not published

- MCR-09 final native A1 image: `analysis/raw/mcr09-final-pr/a1-driving-final.png`
  (the published copy is `b09b299d-...`).
- Start-grid comparisons: `analysis/raw/mcr10-start-grid/comparison/by-course/`,
  `by-direction/`, `pairs/`; the attached current montage is
  `analysis/raw/pr-final-evidence/start-grid-courses-00-06.png`.
- Current matched triptychs: `analysis/raw/qa-harness/*/compare*/triptychs/`
  and the attached copies under `analysis/raw/pr-final-evidence/`.
- Original retained captures and the harness telemetry remain under ignored
  `analysis/raw/qa-harness/`; they are not redistributed.

## Related documents

- [HANDOFF.md](HANDOFF.md) — current state and next step.
- [COMPARISON.md](COMPARISON.md#mcr-10-differential-race-reconstruction) —
  fidelity levels and MCR-10 boundary.
- [MCR-10-TIME-TRIAL-REPORT.md](MCR-10-TIME-TRIAL-REPORT.md) — per-outcome
  Time Trial status, with post-report updates.
- [MCR-10-AIRBORNE-RENDER-REPORT.md](MCR-10-AIRBORNE-RENDER-REPORT.md),
  [MCR-10-VOLCANIC-AND-C21-REPORT.md](MCR-10-VOLCANIC-AND-C21-REPORT.md).
- Evidence notes: [course contact](../analysis/evidence/MCR-10-COURSE-CONTACT.md),
  [race lifecycle](../analysis/evidence/MCR-10-RACE-LIFECYCLE.md),
  [course-4 jump](../analysis/evidence/MCR-10-COURSE-4-RAMP-JUMP.md),
  [course-4 bounce](../analysis/evidence/MCR-10-COURSE-4-BOUNCE.md),
  [airborne render](../analysis/evidence/MCR-10-COURSE-4-AIRBORNE-RENDER.md),
  [drift lean and wheel effects](../analysis/evidence/MCR-10-DRIFT-LEAN-AND-WHEEL-EFFECTS.md),
  [volcanic surface](../analysis/evidence/MCR-10-VOLCANIC-SURFACE.md),
  [course-21 disappearance](../analysis/evidence/MCR-10-C21-DISAPPEARANCE.md),
  [QA matrix](../analysis/evidence/MCR-10-QA-MATRIX.md).
- [QA-HARNESS.md](QA-HARNESS.md) — differential harness, merged as PR #14.
