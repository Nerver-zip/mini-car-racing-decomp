---
title: "MCR-15 Versus direction warnings"
summary: "Baseline, crossing and display predicates, isolated forward-return control and native three-lap sweep."
category: evidence
status: current
tags:
  - championship
  - opponents
  - qa-harness
---

# MCR-15 Versus direction warnings

## Baseline

On 2026-12-13, after fetching main, HEAD and origin/main were both
`15fc0d24852c36889a4033c97298b51edab87f18` with a clean worktree.
PRs #25 and #26 were merged. The open issue list and all-state milestones API
were empty. The nine default labels, historical goal files and roadmap had no
competing MCR-15 assignment. Work started on `feat/championship`.
Local tools included GCC 16.2.1, CMake 4.5.1, Python 3.14.10, SDL 2.32.74,
Wine 11.23 and gh 2.106.1. Prior MCR-14 captures and the readiness runs
(including versus-lap and its repeat) were present under ignored analysis/raw.

Both the local files and read-only /mnt/asphalt copies passed sha256sum.

| Artifact | SHA-256 |
| --- | --- |
| AsphaltDuell.exe | `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` |
| datfile.dat | `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4` |

## FIX-W instructions

Image base 0x400000. Inspect with `objdump -d -Mintel original/asphalt-duell/AsphaltDuell.exe`.
The race loop calls the probe, grid and crossing routines at RVAs
0x20666, 0x20676 and 0x20685 for each 0xbb8-byte driver. Initialization
clears +0xa18 at 0x8050 and sets +0xad0 at 0x22973. RVA 0xc9f0 advances
clocks before returning for an inactive driver at 0xca22. For each hit in
probe then candidate order, 0xcb7c–0xcbbc stores the segment and fraction,
sets +0xad0 and clears it only for a strictly positive binary32 cross product
of the directed line vector and the previous probe offset from its start.
Zero counts as forward. The last hit wins, including ordinary lines.

At 0xce35–0xce91 a clear byte and strictly positive velocity dot forward
(Z, then Y, then X) increment +0xa18. Otherwise it resets. Heading angle,
wrap, lap and checkpoint order do not figure directly in this comparison.
Reversing with the car still facing forward does not accumulate a warning.
A driver can turn back toward the course and continue accumulating until
another crossing or a nonpositive dot product. Inactive ticks freeze it.

HUD RVA 0x3d5a0 indexes the viewport's driver via +0x24, stride 3000.
0x3d722–0x3d737 skips when the signed count is at most twice +0x8b8.
At 120 Hz the first eligible count is 241. The vertical cap applies, then
0x3d757–0x3d764 requires signed tick remainder modulo 120 above 60.
The native Versus callback reads session 0, and HudFrame draws DAT 235
through the stacked banner path. Time Trial uses the separate session
callback. Fun has no direction sprite wired into its banner set. The original
counter and HUD predicate have no explicit selector check in those blocks.
Fun runtime eligibility and future split viewport ownership remain open.

## Prepared forward return

```sh
analysis/raw/qa-harness/oracle-v1/env/bin/python -m analysis.qa_harness.direction_latch
```

The isolated x86 routine and the parallel asset-free TimeTrialSession
fixture use a single line and prescribed probe positions. After crossing
backwards and holding the pose, turning both velocity and heading forward
without recrossing increments 240 to 241. Inactivity preserves 241 and a
forward crossing clears it. The x86 control passed all 243 steps. These
are deliberately independent pose and velocity inputs, not a driven turn.
The seeded Versus regression also puts a live CPU and a human in separate
lanes with opposite line orientations and checks driver isolation.

## Native sweep

```sh
cmake --preset release
cmake --build --preset release --target mcr_versus_tracks
for level in easy medium hard; do
  set -- --money 162000 --upgrade 5
  if [ "$level" = easy ]; then set -- --money 11000 --upgrade 0; fi
  build/release/mcr_versus_tracks extracted/asphalt-duell/datfile.dat \
    --all-tracks --computers 7 --laps 3 --max-ticks 30000 --difficulty "$level" \
    --trace-direction "$@"
done
```

Version 1 native sweep, seed 10000, model 0, assisted P0 keyboard, courses
0–34 including the course 10 bridge and course 30 junction. All 105 sessions
passed the runner's completion check. Each row counts active entries at
241. The diagnostic `along` is the dot product of planar velocity with the
last segment's unnormalized left normal. Its sign alone cannot establish
intended direction on a curve or identify the correct layer.

| Difficulty | P0 | CPUs | Positive along at 241 (all CPU) |
| --- | ---: | ---: | ---: |
| Easy | 0 | 3 | 0 |
| Medium | 0 | 57 | 5 |
| Hard | 7 | 79 | 4 |

P0 entries occurred only on courses 2 and 30, all with negative along.
First was Hard course 2, tick 5930, driver 0, XYZ
(0.956269549251, 7.63775826976, 0), yaw -0.646470234658, segment 41,
checkpoint 1, lap index 2, up+right, along -1.45192341682. No claim that
the HUD blink was visible at that tick. This sweep alone does not reproduce
the owner's early Versus observation.

## Earlier development build

PR #21 (5346a6a) set the warning immediately when planar speed along the
nearest kind 1 or 2 segment's normal was below -0.0001. That approximation
survived through 37c8c3e024a6dde96204e0352c085e1bb5f6b0bf. The replacement
landed in 463d85e before PR #25 merged.

To isolate the rule change, I evaluated the old block from
`git show 463d85e^:src/simulation/time_trial_session.cpp` alongside the
current state after each RaceDrivers step, with the old HUD gate
`(session.countdown_timer() - 2) % 120 > 60`. This is a historical predicate
replay on current poses, not an archived build capture. In the release
runner use `--course 0 --computers 1 --emit-input` with the default Easy,
one lap, seed 10000, 11000 credits, model 0. The prefix through tick 959
is frozen as `versus-forward`. For each kind 1 or 2 line project the car's
XY onto the finite line clamping the fraction to [0,1], retain the first
squared-distance minimum and compare velocity along its unit left normal.

| CPU count | First blink-eligible disagreement on course 0 | P0 XYZ | Yaw | Key mask | Last line | Nearest checkpoint line | Checkpoint | New count |
| ---: | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 922 | 1.70953640, 5.19046015, 0 | -0.00668528 | 9 | 12 | 27 | 1 | 0 |
| 7 | 1034 | 3.50725439, 5.25167488, 0 | 0 | 1 | 15 | 40 | 1 | 0 |

Both are on the first lap. At 922 the car is traveling along +X at
1.97982313, forward relative to line 12. The old nearest-line test selects
a different part of the course. On courses 0–4 respectively the old
predicate and blink gate were true with positive along and a forward
crossing flag for 87, 534, 315, 421, 334 ticks with one computer and
169, 555, 353, 439, 360 ticks with seven. These are sampled simulation
ticks, not distinct incidents or presented frames. This reproduces the
early-build symptom. The owner's exact route and build remain unknown.
Preserve the current crossing implementation, including the original's
forward-return quirk.

## Original comparison protocol

```sh
python3 -m analysis.qa_harness.build_shim
for case in versus-direction versus-forward; do
  python3 -m analysis.qa_harness.versus_capture capture "$case"
  python3 -m analysis.qa_harness.versus_capture capture "$case" --second
  python3 -m analysis.qa_harness.versus_direction "$case"
done
```

Use separate empty capture locations for new runs. Keep the prefix exclusive.
Both cases use the two-driver Easy course 0 Versus plan, synthetic profile,
seed 10000, keyboard only after entry, no pose writes.
`mcr.versus-direction.v1` compares live CPU simulation driven only by the
human inputs, including the existing driving fields, +0xad0 and the signed
+0xa18 per participant at -1 through the final tick inclusive. The HUD
eligibility reference is derived from the RAM fields and signed comparison.
The strict repeat also checks the command, RNG and shot streams.
The initial pilot 20261213T113637Z-3758634 was invalid. The previously
built shim and trace option 1 yielded one car record and no commands
channel. Rebuild from source and use command trace 2 for these cases.

Run 20261213T114226Z-3764672 was interrupted with signal 143. The
profile and DLL were restored after checking that the runner had stopped.
Neither pilot is part of the comparison. A core CTest attempt also read
the repeat directory during capture before its manifest existed. That
attempt failed and requires a fresh run with both manifests finalized.

Direction runs 20261213T114456Z-3767404 and 20261213T114919Z-3773074
passed the strict 192-field repeat (1,353 samples including setup) and
78-field direction repeat (1,352 post-motion samples). Live replay passed,
maximum absolute error 6.67e-16 or less in all fields. The signed counts
and eligibility matched exactly. P0 reached 1 at 670 and 241 at 910.
P1 never reached 241. This verifies the state determining eligibility.
No blink or raster comparison was made.

## Owner's full grid and upgrades

The 148-pixel money control reaches step 100 at relative X 123, and
step 101 at 124 because of its one-pixel upper bound. These produce
160000 and 162000 respectively. See set_frontend_option_slider and
tests/app/navigation/races.cpp. The owner specified full motor and wheels.
Armor, model, course and difficulty were not fixed, so the follow-up
uses all eight models, both armor extremes and all difficulties on the
first course. The native CLI applies the equipment directly. It does
not debit a garage transaction.

```sh
python3 -m analysis.qa_harness.versus_max --native build/release/mcr_versus_tracks
build/release/mcr_versus_tracks extracted/asphalt-duell/datfile.dat \
  --course 0 --computers 7 --money 162000 --model 2 --difficulty medium \
  --upgrade 5 --armor 5 --laps 3 --max-ticks 30000 --trace-direction
```

Seed 10000, three laps, assisted keyboard. Repeating the historical
predicate experiment on all 96 runs gave at least one blink-eligible
forward disagreement in lap one in every case (first tick 452–1028).
All 96 passed native completion. Easy model 0 first disagreed at 453,
P0 at (0.00771034225506, -0.663799313615, 0), yaw 1.5650549605,
velocity (0.0542182140052, 3.0352116935, 0), accelerate only, line 2,
checkpoint 0, lap index 0. Nearest special line 62 pointed against
travel. The current crossing flag was 1 and count 0. The local-asset
regression samples this tick with both slider values.

| Credits | Armor | Runs | Active P0 count 241 | Of those with positive along |
| ---: | ---: | ---: | ---: | ---: |
| 160000 | 0 | 24 | 0 | 0 |
| 160000 | 5 | 24 | 4 | 0 |
| 162000 | 0 | 24 | 0 | 0 |
| 162000 | 5 | 24 | 8 | 1 |

The last case includes a Medium model 2 recovery. At 5845, P0 was at
(-0.514135074261, 0.620766769868, 0), yaw 2.24763731714, up+right,
line 4, checkpoint 1, lap index 1, along +0.193876913712. The counter
had accumulated from tick 5605 with a reverse crossing flag through
lines 6, 29, 28, 27, 5 and 4. The next forward crossing at 5851 reset
the counter to zero. Eligibility lasted six ticks.

Prepared check on those poses, private sample.txt and sample.py under
analysis/raw/mcr15. Initialize the isolated RVA 0xc9f0 control with
tick 5500's +0xad0 and +0xa18 (0 and 176). For 5501–6000 feed the
post-step P0 probe pairs, active byte, velocity, forward vector and
CheckpointQuery candidate coordinates, kinds and indices. Set required
checkpoints to 100 to avoid lap callbacks. Keep the two output fields
between calls. Both outputs matched at all 500 ticks. This compares the
crossing routine on supplied states only. It does not establish original
full-grid input, trajectory, collision or HUD equivalence. The old
nearest-line failure and this delayed forward reset have different causes.

## Forward driving checks

The one-CPU forward runs 20261213T115327Z-3778222 and
20261213T115740Z-3782650 passed the strict 206-field repeat (963 samples
including setup), the strict 78-field direction repeat and live replay
(962 samples). Maximum absolute live error 5.09e-21 or less. At 922,
the original P0 XY was (1.709536397541268, 5.190460149852177) and
VX 1.9798231325049156. Flag 1 and count 0 agreed with current native.
P0's count stayed zero throughout.

Full grid, Easy, one lap, course 0, 162000 credits, model 0, 5 motor,
5 tires and 0 armor. Seed 10000, full eight-driver original coordinator
and keyboard input through tick 480. Both setup clicks and garage
purchases are issued through the original menu. The original capture at
127 seconds shows seven CPU drivers and the money slider at 162000.
At 177 seconds the five motor bars and all four tire rows are full,
armor is empty and credits are 99700 after buying the car and parts.

```sh
python3 -m analysis.qa_harness.versus_max_capture capture
python3 -m analysis.qa_harness.versus_max_capture capture --second
python3 -m analysis.qa_harness.versus_max_capture check --native build/core/mcr_versus_tracks
```

Primary 20261213T120219Z-3788518. The initial visibility gate timed out
and sent its scheduled click. The main menu and Multiplayer gates then
matched and the run ended cleanly. Initial admission reported extra RNG
rows. Inspection showed 420 trailing cosmetic draws after the final
publication at tick 480. The loader validates the full stream and permits
only the final tick's phase 3 cosmetic draws at 0x40bfda after that
publication. The original and native P0 positions at 453 agreed and
P0's counter stayed zero. No poses were written into the game.

Repeat 20261213T122126Z-3804023 independently reproduced all 481 samples
of the 80-field projection exactly. In `mcr.versus-forward-max.v1` the
live comparison passed for all eight participants with exact integers
and absolute tolerance 1e-6 on doubles. Maximum absolute error was
3.1243645711893547e-21 in P0 VX. P0's counter stayed zero in both runs.
The comparison covers the opening straight through tick 480. It cannot
exclude unrelated later warnings or establish the exact historical build
or course in the owner's report. CTest runs this case as
`state-oracle-local-cpu-versus-forward-max` when both captures are available.
