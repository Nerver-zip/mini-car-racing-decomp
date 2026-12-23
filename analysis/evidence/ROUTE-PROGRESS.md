---
title: "Route progress, shortcuts and wrong way"
summary: "The original's rules for lines, checkpoints, laps, places and the direction warning, an instruction-level differential on all 45 courses, and the case matrix."
category: evidence
status: current
tags:
  - time-trial
  - versus
  - championship
  - lan
  - qa-harness
---

# Route progress, shortcuts and wrong way

What counts as a lap after a jump or a shortcut, and what makes the game show
"Wrong Way". Executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, archive
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
image base `0x400000`.

**Result.** The native rules for lines, laps, places and the warning already
matched the original's. They now have an instruction-level check on every course,
named situations with regression tests, and live captures of driven shortcuts.
Two gaps around destruction were found and closed: the recovery of a car lost
before its first line, and walls acting on a wreck in Time Trial. No rule was
added.

## The rules (observed)

A course holds a loop of *lines* across the road. Each has two ends, a kind (0
ordinary, 1 required checkpoint, 2 start and finish), a checkpoint index and
the way left to the finish. The coordinator `FUN_004201b0` runs this pass for
every car after movement and collisions, at `0x420630..0x4206ea`:

| Step | Code | Rule |
| --- | --- | --- |
| Probes | `0x40c8a0` | Two points, the middle of the front and rear bumpers, at their previous and current X and Y. |
| Candidates | `0x44ce00` | Lines listed in the grid cells under the box around those four points, at most 32. |
| Crossing | `0x40ca73..0x40cb7a` | The probe's step and the line intersect in X and Y, ends included. |
| Every hit | `0x40cb7c..0x40cbc2` | Remember the line (`+0xaf8`) and the place on it (`+0xafc`). The direction (`+0xad0`) is wrong if the probe started on the far side. |
| Finish line | `0x40cbd7..0x40cdbe` | A lap counts only when progress (`+0xad4`) equals the required number (`+0xad8`). Then progress returns to 0 and the way left (`+0xacc`) to the full lap. |
| Checkpoint | `0x40cdc0..0x40cde3` | Counts only if its index is progress + 1. |
| Way left | `0x40cde9..0x40ce07` | Any line whose index is not beyond the progress can lower it. It never rises within a lap. |
| Warning | `0x40ce35..0x40ce8b` | While the direction is wrong and velocity · heading is positive, count ticks (`+0xa18`); otherwise 0. The HUD shows it above 240 (`0x43d722..0x43d737`). |

What the pass does **not** read decides most questions about shortcuts:

- no height, ground contact or time in the air. A car in flight crosses the
  lines it passes over;
- no neighbour links, distance, speed, elapsed time or history. The links at
  line `+0x2c` and `+0x30` serve only the computer drivers (`0x403957`,
  `0x4039b8`);
- no direction for laps and checkpoints. Only the warning uses it;
- no penalty. A skipped checkpoint raises no message. The finish just does not
  count, and the checkpoint still can.

"Wrong Way", the way left, the lap count and the result are therefore four
separate things. The warning changes none of the others.

Places (`0x42068a..0x4206d3`, `0x4209e6..0x420a99`) sort by
`(laps to go) * 1,000,000 + way left`. A legal shortcut gains places at the next
line. After a missed checkpoint the way left stands still, so the driver falls
back although the car is ahead on the road. The catch-up factor (`0x421250`)
uses the same two numbers.

Recovery (`0x40ab00`) puts the car on the last line it crossed, between 10% and
90% of its width, facing along the course. It does not touch progress, laps,
the way left, the direction or the warning's count. A car lost after a shortcut
returns to where the shortcut led.

Two car fields that looked like missing features are write-only: `+0xae0` (last
lap) and `+0xae4` (best lap) have no reader in the executable, only their own
update at `0x40cbfa..0x40cc16` and the setup at `0x407f4a`.

## What the course data allows

`mcr_route_replay DAT COURSE --route` prints a course's lines. Over the 40 race
courses and the 5 Fun arenas:

- Every course has one finish line and exactly one line per checkpoint index.
  Eleven of the 40 race courses require **one** checkpoint per lap (3, 8, 9, 10,
  12, 17, 20, 21, 29, 32 and 37). The longest stretch between two needed lines
  is 24% (course 39) to 78% (course 9) of the lap. All of it can be cut.
- No fork leads around a required checkpoint, on any course.
- No line lies where a second surface passes above or below it, although 4, 10
  and 34 have bridges. That the test ignores height never picks up the road
  below.
- A block of 2 x 2 grid cells holds at most 14 lines, and a car moves less than
  a cell per tick. The 32-line limit is out of reach. Past it the original
  gives up and leaves those lines marked as visited for the rest of the race.
  The native code keeps that too.

## Case matrix

"Before" is the native behavior at the start of this work. `case` names a
situation of `route_oracle.py --cases`, run on all 40 race courses in the
original's code and the native code. `test` is the function in
[`route_progress_test.cpp`](../../tests/simulation/route_progress_test.cpp),
which needs no game files.

| Situation | Condition in the original | Expected | Before | Now | Evidence |
| --- | --- | --- | --- | --- | --- |
| Whole lap in order | progress == required at `0x40cbdd` | Lap counts at the finish line, progress restarts | same | same | case `whole_lap`, test `valid_laps` |
| Shortcut over ordinary lines, any length | none exists | Lap stays valid, no warning, places improve at the next line | same | same | case `longest_legal_shortcut`, tests `valid_laps`, `places`, capture c15 |
| Either branch of a fork | none exists | Lap valid | same | same | case `either_branch` |
| Shortcut past a required checkpoint | index - 1 == progress at `0x40cdde` | Later checkpoints ignored, finish refused, way left frozen, no message | same | same | case `skipped_checkpoint`, tests `refused_laps`, `places`, capture c6 |
| Missed checkpoint reached later | same | It counts, and the lap can still be completed | same | same | case `missed_checkpoint_later`, test `refused_laps` |
| Checkpoints out of order | same | The early one is ignored, not remembered | same | same | case `checkpoints_out_of_order`, test `refused_laps` |
| Jump that lands behind | none exists | Lines repeat, progress and way left keep their best, no warning | same | same | case `land_behind`, test `jumps` |
| Flight over lines, at any height | X and Y only at `0x40ca73` | Every line below counts as crossed | same | same | case `high_flight`, test `jumps`, capture c15 |
| Landing that faces against the course | `+0xad0` changes only in `0x40cb7c..0x40cbbc` | No warning until a line goes by backwards, then after 241 ticks | same | same | case `land_against_the_course` |
| Landing on another section the right way | same | No warning, even far from the last line | same | same | cases `longest_legal_shortcut`, `land_behind`, captures c5, c6 |
| U-turn between two lines | same | No warning | same | same | case `warning_needs_a_line`, test `warning` |
| Driving back over lines | `0x40ce35`, `0x43d731` | Count from the crossing tick, shown above 240 ticks (2 s) | same | same | case `warning_starts`, test `warning`, capture c30 |
| Turning the right way again | same | Warning stays until a line goes by forwards | same | same | case `warning_survives_the_turn`, test `warning`, [MCR-15](MCR-15-DIRECTION.md) |
| Stopping, or reverse gear | velocity · heading > 0 at `0x40ce69` | Warning clears at once, the wrong direction is kept | same | same | case `warning_stops_in_reverse_gear`, test `warning` |
| Checkpoints and finish in the wrong direction | no direction test at `0x40cbce..0x40cde3` | They count, and so does the lap | same | same | case `checkpoints_backwards`, test `valid_laps` |
| Back and forth over the finish | progress == required | One lap at most | same | same | case `finish_shuttle`, test `repeated_finish` |
| Finish crossed before green | start flag `+0xad1` at `0x4210c3` | False start: the car is destroyed | same | same | [MCR-10](MCR-10-RACE-LIFECYCLE.md), `time_trial_session_test` |
| Two lines in one tick | grid order, front probe first | Both count in that order | same | same | [V17](MCR-14-CPU.md#v17-simultaneous-checkpoint-crossings) |
| Just beyond a line's end | 0 <= u <= 1 at `0x40cb04..0x40cb2a` | Not crossed | same | same | case `beside_the_line` |
| Destroyed after a shortcut | `0x40aba8..0x40accc` | Back on the last line crossed, progress and way left kept | same | same | case `recovery_after_a_shortcut`, test `recovery`, capture c30 |
| Destroyed in the tick that crosses the finish | `+0x795` at `0x40ca18`, cleared earlier at `0x420512` | Not crossed | same | same | case `destroyed_on_the_line`, test `recovery` |
| Destroyed off the road before any line | `0x40acd1..0x40ada2` | Placed on the last road face | **left where it fell** | placed on the face | `--places`, test `recovery_before_any_line` |
| Destroyed against a wall | Wall pass for every car at `0x420344`, no look at `+0x795` | The wreck is still pushed, slowed and damaged | **frozen in Time Trial** | same in all modes | capture c30, `original_physics_test` |
| After the last lap | laps < total at `0x40cdc6` | Nothing counts, the warning still follows the lines | same | same | case `after_the_finish`, test `after_the_last_lap` |

By mode:

| Mode | What differs |
| --- | --- |
| Time Trial | One lap, one car. Places and catch-up do nothing. |
| Versus, Championship, local and network play | The same pass per car. A place needs a finished lap count, so a refused lap delays the result and nothing else. |
| Fun | `0x420624` skips the pass. There are no laps, places by route or warnings. The lines stay in the data. |

## How it was checked

1. **Instructions against native code.** `route_oracle.py` runs
   `0x420630..0x420b8b` and `0x40ab00` in Unicorn on the course bytes of the
   local archive. Sounds, HUD events and particles return at once. The same
   positions go through the native session. Every step compares the last line
   and place on it, laps, progress, way left, lap and total ticks, direction,
   warning count, start flag, probes, line queries, places, lap passes and
   catch-up factors, all exactly. Recovery positions may differ by the last bit
   of the x87 (at most 5.6e-17).

   | Run | Extent | Result |
   | --- | --- | --- |
   | One car, random driving with jumps, reversing, idling, loss | 45 courses, 540,000 steps, 399 recoveries, 165 laps, 266 refused finishes, 91 warnings | equal |
   | Four cars | 45 courses, 720,000 steps, 545 recoveries, 912 laps, 1,081 refused finishes, 334 warnings, 1,101 changes of place | equal |
   | Five cars | 2 courses, 30,000 steps | equal |
   | 19 named situations | 40 race courses (29 with two checkpoints or more, 18 with forks) | equal, and as the matrix expects |
   | Recovery before any line (`--places`) | all 36,706 road faces | equal in every bit |

   These positions are synthetic. They test the rules, not whether a car can
   get there.
2. **Driven races.** A search with an autopilot that takes detours found the
   shortcuts that the physics allows. Six were recorded from the original as
   whole races, inputs only, and compared tick by tick over 65 fields
   (`mcr.time-trial.route.v1`):

   | Scenario | Ticks driven | What the original recorded | Native |
   | --- | ---: | --- | --- |
   | `c6_checkpoint_skip` | 4,800 | Cut past checkpoint 1. Finish crossed forwards at 1831 with 0 of 3: no lap. Checkpoint 1 counts later, at 2474 | equal |
   | `c34_checkpoint_skip` | 4,800 | Destroyed at 1630, back at 1750, then a cut. Finish crossed at 4789 with 3 of 7: no lap | equal |
   | `c15_jump_over_road` | 2,910 | Up to 131 ticks in the air over other parts of the course; the lap counts at 2909 | equal |
   | `c18_neighbour_lines` | 3,545 | Lines of two neighbouring stretches in turn; the lap counts at 3544 | equal |
   | `c5_reverse_neighbour` | 4,800 | A neighbour's line crossed backwards at 1597, wrong direction for 119 ticks, checkpoints go on counting | equal |
   | `c30_wrong_way_recovery` | 4,800 | Wrong direction from 769 to 1189 (421 ticks, past the limit of 240); destroyed at 2970, back at 3090 with laps, progress and direction kept | **differed at 2971**, now equal |

   "Equal" is the bounded policy of the
   [state oracle](../../docs/QA-HARNESS.md#differential-state-oracle): discrete
   fields exactly, over the whole race including the 360-tick countdown.

3. **Unit tests** without game files: `route-progress` on a synthetic loop and
   `lan-route` for network play.

## Network play

Route progress is part of the state that LAN peers compare every tick. A guest
that is cut off may guess that a rival crosses the finish or a checkpoint. When
the confirmed race differs, the guess is dropped with its lap, progress, last
line and warning, and the real crossing counts once
([`lan_route_test.cpp`](../../tests/lan/lan_route_test.cpp)). The recovery below
changes the simulation, so the LAN rules version is 8 and older builds are
refused at admission.

## What changed

**A wreck against a wall, in Time Trial.** The coordinator calls the wall pass
`0x409650` for every car at `0x420344` and does not look at `+0x795`
([first seen in Fun](MCR-12-FUN-KEEP-CARRIER-LOSS.md)). Versus, Championship, Fun
and network play did the same. Time Trial froze the wreck instead. On course 30
the original's velocity along X changes from 0.923 to -0.709 in the tick after the
destruction, and the wreck loses 3 more health one tick later. The difference
lasts the 119 ticks until the recovery, which resets velocity, place and health:
no path, lap or time ever depended on it, only the wreck's own state and the
sound and spark of that hit. Time Trial and the state oracle now share
[`step_time_trial_vehicle`](../../include/mcr/simulation/time_trial_session.hpp).

**The recovery of a car that is lost off the road before it crosses any
line.** The original puts it on the last road face that carried it, at the mean
of the middles of the edges which that face shares with others, keeps its
heading and adds 0.2 to the height. The native Time Trial, Versus and
Championship code left it where it fell, and Fun used the same place with
different rounding. [`last_face_place`](../../include/mcr/simulation/recovery_place.hpp)
now serves all modes. It is rare: 1,400 random drives over 35 courses never
lost a car before its first line.

Nothing else differed.

## Limits

- The pass is compared from its first instruction to the end of the catch-up
  factors. Sounds, banners and refills at the finish are covered by other notes
  or not at all.
- Only one live capture has a wreck that touches a wall. Its wall response is
  the same code that Versus and Championship captures already cover.
- "Wrong Way" has a value check, not a picture check here. Its blinking is
  covered by [MCR-15](MCR-15-DIRECTION.md).
- The live captures are Time Trials with one car model. Versus and
  Championship rest on the shared pass, the multi-car differential and earlier
  captures.
- The capture tool records Time Trial on courses 0 to 34. Courses 35 to 39 are
  covered by the instruction runs only. Its records hold the kind and checkpoint
  index of the last line, not the line's number or the warning count. The
  instruction runs compare those.
- The candidate query was compared to 33 candidates; it is not claimed that
  driving can reach the limit.

## Reproduce

```sh
py=analysis/raw/qa-harness/oracle-v1/env/bin/python   # needs unicorn
cmake --build --preset dev --target mcr_route_replay
$py -m analysis.qa_harness.route_oracle --cases
$py -m analysis.qa_harness.route_oracle --places
$py -m analysis.qa_harness.route_oracle --cars 4 --steps 4000
$py -m analysis.qa_harness.route_oracle --steps 12000
ctest --preset dev -R 'route-progress|lan-route|route-rules' --output-on-failure
```

A capture and its comparison (needs the disc image, see
[QA-HARNESS](../../docs/QA-HARNESS.md)):

```sh
qa=analysis/scripts/mcr_qa_harness.py
python3 $qa capture-original --out-dir RUN \
  --scenario analysis/qa_harness/scenarios/c6_checkpoint_skip.json
$py $qa oracle --json --original-run RUN
```
