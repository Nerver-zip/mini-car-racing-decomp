---
title: "MCR-10 Time Trial Goal Report"
summary: "Status of each GOAL.md section 14 outcome (verified / partially verified / unverified / blocked), reproducible commands, evidence references, limitations and a merge-boundary recommendation."
category: tracking
status: in-progress
tags:
  - mcr-10
  - time-trial
  - report
---

# MCR-10 Time Trial goal report

Branch `mcr-10a-dynamics-foundation`. Reference binary: `AsphaltDuell.exe`
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Detail and function/RVA evidence: [race lifecycle](../analysis/evidence/MCR-10-RACE-LIFECYCLE.md),
[vehicle physics](../analysis/evidence/MCR-10-VEHICLE-PHYSICS.md). Raw captures live
under the ignored `analysis/raw/qa-harness/`.

> **Dated status table.** The table below records the 2026-11-18 goal
> boundary. It is deliberately kept as history; several rows were superseded
> by later work, listed under [Post-report updates](#post-report-updates-2026-11-1920).
> For the current head, use [MCR-10-HISTORY.md](MCR-10-HISTORY.md) and
> [HANDOFF.md](HANDOFF.md).

## Status by outcome

Classification follows GOAL.md section 14. "Original comparison" means an
isolated-Wine capture compared with `mcr_qa_harness.py compare` (position/speed/yaw
within tolerance unless noted).

| Outcome | Status | Evidence |
| --- | --- | --- |
| Starting lights and countdown (stages 120/240/360 ticks) | **Partially verified** | Stage schedule and false-start timeline match `false_start_long` (records 119/239/359). Lamps drawn at the gantry light points with an approximate sprite. |
| Valid / false start rules | **Verified** (course 0, row 2) | False start = bumper probe crossing a kind-2 checkpoint segment while stage <= 2; crossing tick 35 and health -999920 match; respawn pinned until green, respawn tick 478 and pose match. |
| Vehicle destruction and damage | **Partially verified** | Damage values, 120-tick respawn timer and pose match; the explosion sprite effect is fitted to a dense original frame sequence, not the original's 3D particle code. |
| Speed, acceleration, traction, armor dataflow | **Verified** at the Time Trial upgrade setting | Eight vehicle rows match 15+ captures; `max_health` 60..100 equals runtime. Other upgrade levels are not reachable in Time Trial (the mode fixes engine +2 / tires +2 / armor +0, read from the runtime slot struct passed to `FUN_0040d440` at `0x420065`); the 1.17^n / 0.85^n / 1.23^m ladder is covered by a C++ test cross-checked with the Python parameter model, with no original capture. |
| Off-road slowdown | **Verified** (courses 8, 23, off-road class 1) | Throttle factor compounds per tick (`0x40861b`); 720-tick runs match to 1e-5. Flag-2 faces (figure-eight crossing strips on course 0) produce no slowdown in a 3468-tick original capture; snow/water theme tables unmeasured. |
| Green and red boosters | **Verified** | Record types 3/4 push along the record direction (`FUN_00408470`/`FUN_0040e480`); course 20 (green) and course 23 (red) captures match to 1e-5. |
| Oil | **Verified** | Record type 0 sets the 180-tick recovery window and the input-latch blend (`FUN_0040d2b0`); course 23 capture matches. The record renders as a black star-shaped splat in the original frame (glue is a gold star); type 5 (forced spin) shows black skid marks. Labels are inferred from sprites plus measured effects. |
| Glue | **Verified** (one record) | Record type 1 flag `+0x7a6` adds an unscaled `2 v^5` to the drag; course 23 planner route: original speed 2.77 -> 0.038 in two ticks, native matches to 4e-5 over 624 ticks. |
| Type-2 and type-5 hazards | **Verified** (types 2 and 5) | Type 2: -20 health + 24-tick cooldown (course 24 hit and near-miss); type 5: spin state incl. all three steering-direction branches (course 32). GOAL.md does not mention mines (earlier labels came from the previous session); the in-game names of types 2 and 5 are not established. |
| Improved ramp, jump and landing physics | **Verified** (course-4 ramp + booster jump, 2026-11-18) | Takeoff, the full 151-tick airborne interval, the landing transform and 510 post-touchdown ticks match an official `compare` (raw pose, kinematics, `pos_z`/`vel_z` channels, exact booster push counter; peaks: pos 6.2e-5, pos_z 2.4e-5, vel_z 7.4e-5, yaw 1.3e-5). Root-cause fix: the original's neutral-steering yaw snap (`0x408982..0x408a50`) has no airborne/speed gate; the native's extra `airborne_flag` gate froze the yaw one snap step in at the first post-touchdown tick. The booster push z-component is dead storage (`+0xa50` never read), so takeoff vertical velocity comes from the ramp slope clamp. Earlier: landing transform (`FUN_0040a0a0` 0x40a385..0x40a506), post-touchdown throttle rule and stored airborne throttle zeroing verified via the course-24 hop (raw pose over all 360 ticks). See [course-4 jump evidence](../analysis/evidence/MCR-10-COURSE-4-RAMP-JUMP.md). |
| No spontaneous layer teleport at crossings | **Verified** (course 10 bridge round trip, 6450 ticks) | Under the deck twice (Z stays 0.000, max error 1e-5), ON the layer-1 deck twice (Z stays 0.500, layer byte flips to 1 for 213 ticks matching within 1 boundary tick), one ramp ascent Z 0→1.0 (max error 1.1e-4); after the course-4 yaw-snap fix the raw pose and kinematics MATCH the original over the full 6450 ticks (peak raw pos 1.1e-4 at tick 1992; the former tick-5639 second-east-U-turn divergence is gone). Fixture: `analysis/qa_harness/scenarios/bridge_c10_round_trip.json`. |
| Drifting wheel effects / light smoke | **Partially verified** (2026-11-18) | Emission x86-traced: sliding with slip > 30 (skid marks need 50), grounded, off-road-suppressed for 45 ticks; one puff per wheel every 3rd tick into a 12-slot ring, 12-tick lifetime, wheel-anchor positions, layer byte, unit-velocity direction (`FUN_0040b460`/`FUN_00413060`/`FUN_00413220`). Native renders age-grown, age-faded soft gray puffs; the gouraud blend is an approximation (no original smoke frame captured). Skid marks unchanged. |
| Boundary and obstacle collisions | **Verified** (courses 0, 24) | Model-derived barrier ellipse, damage formula and no extra wall drag; wall-hit captures to 5e-6. |
| Drifting wheel effects | Carried from earlier work | `FUN_0040bb80` wheel-steer amplification; the GOAL.md section 9 smoke is now traced and implemented (see the "Drifting wheel effects / light smoke" row above). |
| Original-style minimap | **Partially implemented** | Course minimap slice decoded for all 50 candidates; drawn at the observed HUD position/size; no car marker, not pixel-compared. |
| Race timer / completion | **Partially verified** | Timer format `mm:ss:cc` from the original time table, lap/finish bookkeeping and finish control lock implemented; lap total observed as 1 in the original runtime (shim read); a planner-routed one-lap original capture confirms the finish (lap timer freeze), the 61-tick control lock and the post-finish braking term (150-tick speed series to 4 decimals). The planner-routed lap now matches the original over all 3468 ticks (position <= 8e-7, speed <= 3e-7, finish at the same tick) after fixing the yaw-snap constants, unwrapped-yaw truncation and the finish-lock control zeroing. |
| HUD | **Partially implemented** | Layout fitted to measured bounding boxes of one original screenshot; placeholder font, no status bar. |
| Reproducible differential QA | **Delivered** | New scenarios (`wall_hit`, `false_start_long`) and ad-hoc scenario files; stale cached replays regenerate when barrier parameters change. |

## Post-report updates (2026-11-19/20)

These results post-date the table above and supersede its status only for the
named item. They are current at code head `18486d2` when re-checked; the
2026-11-18 rows remain the dated report.

| Item | Current status | Later evidence |
| --- | --- | --- |
| Multilayer/ramp, cases 4/5 | **Verified** | Course-4 ramp + booster jump, 1,398-tick official `compare` MATCH; full flight, landing and 510 post-touchdown ticks (`MCR-10-COURSE-4-RAMP-JUMP.md`). |
| Layer handling, full round trip | **Verified** | Course-10 bridge, 6,450 ticks MATCH; current peak raw pose `7.1e-6` (the earlier `1.1e-4` is dated). |
| Drifting wheel effects / light smoke | **Verified** (not merely partial) | `FUN_0040b460`/`FUN_00413060`/`FUN_00413220`, 12-slot ring, ribbon compositor and `FUN_00423c50` order; `c3` MAE `0.675 -> 0.245`, `c8` `0.773 -> 0.155` (`MCR-10-DRIFT-LEAN-AND-WHEEL-EFFECTS.md`). |
| Body drift lean and wheel anchors | **Verified** (bounded) | Signed `lat_accel` for `FUN_0040b9c0`; `0x45c61c = 1/256` recenter fix; wheel spokes and LCG fade remain bounded residuals. |
| Airborne body/shadow render | **Verified placement / bounded edge** | `*119.0` body shift removed; `v118` sun rule; apex diff 5248 → 55 px; D-10 remains. |
| Minimap | **Partially implemented; marker now drawn** | Fitted world-to-minimap marker implemented after the report; not pixel-compared. |
| HUD | **Partially implemented; digits and `BZ:` decoded** | Resources 198–217 and 252 decoded (`formats/ASPHALT-DUELL-HUD-SPRITE.md`); `LAP`, colons, status bar and banners remain placeholders/undrawn. |
| Explosion | **Approximation, renderer not located** | Frame-fitted 2D overlay; the earlier `FUN_0040c840`/`FUN_0040d380` candidates were wrong. |
| Off-road themes | **Class 1 and theme-9 verified** | Courses 8/23 class 1; course-27 theme-9 volcanic rule (`MCR-10-VOLCANIC-SURFACE.md`); snow/water remain unmeasured. |
| Course-4 bounce | **Partially verified (pre-death)** | `[0,2801]` matches; tick 2803 is deferred post-death/dead-car physics (`MCR-10-COURSE-4-BOUNCE.md`). |
| Course-21 disappearance | **Original behavior** | Aligned frames; no renderer change (`MCR-10-C21-DISAPPEARANCE.md`). |

## Reproduce

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
```

Native Time Trial (needs the local DAT): `mcr_race_viewer --drive --time-trial
--course 0 --model 2 --variant 8` (add `--size 640 460`). Headless captures:
`SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 ... --drive-capture-at TICK out.ppm`
(`MCR_DEBUG_AUTOTHROTTLE=1` holds throttle). Differential QA, for example the booster
run: `python3 analysis/scripts/mcr_qa_harness.py compare --scenario long600.json
--course 20 --model 2 --out-dir analysis/raw/qa-harness/boost-c20` with a scenario
holding `up` for 600 ticks.

Course-4 ramp + booster jump (takeoff ~tick 735, apex z 0.88, landing ~tick 887):

```sh
python3 analysis/scripts/mcr_qa_harness.py compare \
  --scenario analysis/qa_harness/scenarios/c4_ramp_booster_jump.json \
  --course 4 --model 2 --variant 8 --iso /mnt/asphalt \
  --out-dir analysis/raw/qa-harness/c4-ramp-jump
# fast re-check against the retained capture:
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c4-ramp-jump/original \
  --out-dir analysis/raw/qa-harness/c4-ramp-jump/compare-recheck
```

## Limitations and unresolved questions

These bullets are the **2026-11-18** limitations. Read them with the
[post-report updates](#post-report-updates-2026-11-1920); for example the smoke
and HUD statements below were superseded by later evidence.

- Glue is verified on one record; the one-lap match was measured with a local per-tick script, not the official `compare` report.
- The in-game name of the type-2 hazard (a red star patch, 20 damage) and of type 5, off-road class 2 are unverified and upgrade levels other than the Time Trial setting are formula-only (not reachable in the mode); the Time Trial lap total was observed as 1 on course 0 only.
- Explosion, lamps, HUD font/status bar and minimap are native approximations (frame-fitted or placeholder), not decoded from the original renderer.
- Open-loop scenarios could not reach every hazard record; verification is per record, not per course.
- Course-24 `left_turn`: a ~0.001/tick reverse-phase drift from tick 223 accumulates to a tick-283 wall graze that sits 3e-5 inside the collision ellipse; the drive term behind the drift was not located (two analysis passes). The course-24 residual is not the course-4 yaw-snap root cause (that run's post-landing window holds nonzero latched steering, gating the snap off in both engines; its drift is in signed speed, not yaw). The bridge round-trip now MATCHes the original over all 6450 ticks after the course-4 yaw-snap fix (the former second-east-U-turn divergence at tick 5639 is gone).
- The course-4 ramp+booster jump is verified on model row 2 / variant 8 only; a second model row or variant is **unverified** (no original capture). The original's `car+0xb64` face numbering is not the payload face index (landing-surface equality verified geometrically). The `+0xa10 == 5` booster arming variant and the four bridge-deck southbound boosters on course 4 remain unmodelled/unarmed respectively.
- The drift-smoke render is a visual approximation; no original smoke frame was captured, the off-road dust kinds (2/4/5 keyed by `+0xa10`) and the puff rise flag are untraced.

## Recommended merge boundary

The simulation changes (barrier ellipse/damage, off-road compounding, airborne and
landing fixes, hazards 0/2/3/4/5, Time Trial session) are regression-tested and
verified against captures and could merge as one PR; the viewer HUD/lamps/explosion
overlays are approximations and could follow separately once the original glyphs and
particle code are recovered.
