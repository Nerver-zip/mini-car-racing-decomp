---
title: "The booster jump of the first Moon race"
summary: "Why a car turns over in a long Moon jump, stands up on landing and then falls back in the order without being overtaken: the original does the same, tick by tick. Reproduction matrix, classification and why no rule was changed."
category: evidence
status: current
tags:
  - championship
  - moon
  - physics
  - qa-harness
---

# The booster jump of the first Moon race

**Report.** First race of the Moon league, third-to-last car, engine with five
upgrades, Nitro shortly before the boosters and the ramp. The car turns oddly in
the air, lands upside down, stands up by itself, and then its place gets worse
although nobody overtakes it.

**Result.** The original does all of it. The same keys give the same race in both
games: 27,991 ticks, eight cars, 21 fields per car, **no difference at all**. The
flight cuts a corner past the end of the line of checkpoint 4. The original then
stops counting that driver's progress until the line is crossed, and says nothing.
Nothing was reconstructed wrongly, so nothing was changed.

Executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, archive
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.

## The setting (observed)

- Course 35 (League H, race 1), 4 laps, theme 5, 158 lines, 5 required checkpoints.
- Cars by price: 9,800, 10,000, 15,000, 20,000, 27,000, **40,000**, 52,000, 64,000.
  The third-to-last is model 5. It can carry Nitro. The report does not name the
  car, so the matrix below also drives models 4, 6 and 7.
- Four green boosters at x = 8.04 push towards -X. The ramp behind them starts near
  x = 7 and is 0.45 high where the car leaves it at x = 5.5.
- Checkpoint 4 is the line from (-7.97, -0.05) to (-9.10, 1.08), 1.60 long. It
  spans the road of the corner behind the jump.

## The eight questions

| Question | Answer | Basis |
| --- | --- | --- |
| 1. Is the rotation possible in the original? | Yes | Observed: recorded race; instructions `0x40a320..0x40a373`, `0x40a63e..0x40a650` |
| 2. Are the inverted landing and the recovery authentic? | Yes. A landing sets the attitude of the road, whatever it was before | Observed: nose at -73.9° in one tick and 0° in the next; the instructions do the same from -203.8° |
| 3. Does the jump affect progress in the original? | Yes | Observed: checkpoint 4 is not counted at tick 4422 |
| 4. Why does the place get worse? | The way left stands still at 3998 while the others' goes on falling. They pass in the sorted list, not on the road | Observed: places 3, 5, 7, 8 at ticks 4615, 4849, 4917, 5108 |
| 5. Display error or real state? | Real state. The place shown is the place the race uses | Observed: progress 3 of 5, finish refused at tick 5541 |
| 6. Can it recover? | Yes, at once, by crossing the line of checkpoint 4 in either direction | Observed: turned back, place 7 to 2 at tick 5033 |
| 7. Laps, finish, results? | The lap does not count, so a whole lap is lost. Results, points and money follow the real finishing order. Nothing is stored wrongly | Observed for laps and order: 5th at tick 27393 instead of 1st at 23780. Inferred for money: the awards read the same order |
| 8. Only on the Moon? | The rule is general. The long flight that turns the car needs low gravity | Observed: [course 6](ROUTE-PROGRESS.md#how-it-was-checked) skips a checkpoint in the original too |

## Why the car turns over

While a car has no ground, its nose falls (rises, if it moves backwards) by a
constant 0.0039270 rad per tick, 27° per second. Nothing ends the turn except the
ground. Speed, keys and gravity do not change it (keys: matrix below). The landing block
`0x40a385..0x40a5c1` then stores the road's pitch and roll. There is no crash, no
damage for the attitude and no separate "recovery".

On Earth such a jump is over after 1 or 2 seconds. Theme 5 divides gravity by
three ([MCR-15](MCR-15-MOON.md)), so the flight takes 3 to 4 seconds: from 15° up
on the ramp to -74° in the recorded case. From a ramp of 17° the car stands on its
nose after 477 ticks and lies on its roof after 877.

**What "upside down" was.** No race of the matrix landed beyond -88.2°, which is
standing on the nose. From the game's raised view this shows the underside or the
roof. A landing on the roof is possible by the rule and was run through the
original's instructions, but no jump on this course was found that lasts long
enough.

[`flight_attitude_test.cpp`](../../tests/simulation/flight_attitude_test.cpp)
flies four long arcs without game files. `moon_jump.py attitude` repeats every tick
in the original's code (`0x408629..0x40868e`, `0x408dbb..0x408e23`,
`0x40a2fd..0x40a656`) on level ground: 2,996 ticks, no difference, landings from
-176.8°, -203.8°, +211.1° and, on Earth, -47.2°.

## Why the place gets worse

The rules are those of [ROUTE-PROGRESS](ROUTE-PROGRESS.md#the-rules-observed): a
checkpoint counts only if its line is crossed and the one before it has counted
(`0x40cdc0..0x40cde3`). Lines beyond an uncounted checkpoint do not lower the way
left (`0x40cde9..0x40ce07`). Places sort by laps to go and way left
(`0x42068a..0x4206d3`). The finish refuses the lap (`0x40cbd7`).

| Tick | What happens |
| ---: | --- |
| 3751 | Checkpoint 3 counts, place 2 |
| 4025 | Leaves the ramp at (5.50, 1.27), nose 15° up |
| 4301 | Passes checkpoint 4 at height 1.19, **1.56 beside the inner end** of its line. This is where the race and its bookkeeping part |
| 4422 | Lands at (-10.77, -1.86), beyond the corner. Line 130, progress still 3 |
| 4615 to 5108 | Way left stays 3998. Places 3, 5, 7, 8 |
| 5541 | Crosses the finish: refused, no message, no "Wrong Way" |
| 9357 | Checkpoint 4 counts on the next round |
| 10694 | First lap counts, 36 seconds later than for the driver who turned back |

A pass over several lines in one tick, a wrong line after landing, a lost line
memory and a stale previous position were all excluded: line, probes and progress
are part of the comparison, and they are equal.

## Comparison with the original

A prepared League H save (model 5; engine, tires, armor and Nitro at level 5; not
earned in play) and recorded keys drive the original in the isolated Wine runner.
It records all cars after every update. Seed 10000, Easy.

| Case | Ticks | Original | Native |
| --- | ---: | --- | --- |
| `missed`: Nitro on the ramp, drives on | 27,991 | Checkpoint missed, 5th | equal |
| `missed`, independent repeat | 27,991 | the same | equal |
| `turn-back`: the same jump, returns over the line | 24,001 | Place 7 to 2 at once, 1st | equal |
| `counted`: Nitro at the start of the straight | 22,501 | 456 ticks in the air, nose -85°, crosses the line, 1st | equal |

Fields: position, velocity, yaw, pitch, roll, ground height (largest error 0.0),
and contact, booster push, health, activity, line, checkpoint, way left, laps,
warning, direction and place (exact). In `counted`, 120 values of a computer car at
a wall are undefined in both games
([known case](MCR-15-BOUNDARIES.md)).

**Pictures.** The complete game in Classic at 640x480 plays the same keys. Drawn at
the ticks at which the original was drawn, 31 of 37 frames from tick 3950 to 5109
are identical in every RGB565 pixel, landing and place changes included. Four
differ in 2 to 8 pixels by one color step. Ticks 4200 and 4225 differ in a strip of
background at the top right corner (2,720 and 20 pixels), which was not
investigated. Enhanced shows the same flight, landing and places at the same ticks.

## Reproduction matrix

468 native races up to the landing, all with eight cars:

| Varied | Nitro | Races | Missed | Counted | Landed before | Destroyed | Steepest landing |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Lane, angle, Nitro point, lap 1 | none | 35 | 0 | 0 | 10 | 24 | -52.9° |
| | used | 140 | 19 | 2 | 13 | 106 | -85.0° |
| Laps 2 to 4 | none | 27 | 0 | 0 | 6 | 21 | -60.0° |
| | used | 108 | 9 | 3 | 23 | 73 | -85.2° |
| Keys held in the air (7 combinations, 2 jumps) | used | 14 | 7 | 7 | 0 | 0 | -85.0° |
| Analog steering | none | 12 | 0 | 0 | 4 | 8 | -74.9° |
| | used | 36 | 10 | 6 | 1 | 19 | -88.0° |
| Models 4 to 7, engine levels 0 to 5 | none | 24 | 1 | 0 | 6 | 15 | -78.5° |
| | used | 72 | 14 | 0 | 12 | 44 | -88.2° |

Five races without a long flight are left out of the result columns.

- **Nitro makes the difference**, but is not required: 59 of 370 jumps with it
  missed the checkpoint, 1 of 98 without it (model 7, engine 4).
- Keys in the air change nothing: seven combinations, one and the same landing.
- Keyboard and analog steering both reach it, and so do engine levels 0, 2, 3 and 5
  of model 5.
- **Smallest sequence found:** full throttle from lane y = 1.6 on the straight,
  steering towards (-8, -1.6) after the boosters, Nitro at x = 7.5, hands off.

The first version of the matrix labelled races "no Nitro" that used it from the
start of the straight. It was discarded.

## Classification

| Part | Class |
| --- | --- |
| Rotation, landing, standing up | **C**: authentic, consistent rule. Preserved |
| Progress after the jump | **B**: an inherited weakness. The rule itself is consistent, but the course invites a jump past its own checkpoint and the game never tells the driver |

**Classic** keeps both.

**A correction for Enhanced was considered and not made:**

- *Longer checkpoint lines.* The car passes 1.56 beside a line of 1.60. The line
  would have to double, on this course only, or cut corners would count everywhere.
- *Counting the checkpoint after landing further on.* This grants progress for being
  near a later line. It would legalize every shortcut that the rule exists for.
- Either one changes the race. Classic and Enhanced share one simulation
  ([ADR-0005](../../docs/decisions/0005-ENHANCED.md)), LAN peers compare progress in
  every tick, and records and Championships would no longer be comparable.

**What Enhanced does instead** is tell the driver. At the owner's request, *Illegal
Shortcut! Go Back!* appears when a required checkpoint was missed, on every course
([shortcut warning](../../docs/SHORTCUT-WARNING.md)). In the `missed` and `turn-back`
races it comes up at tick 4465, a third of a second after the car first touches the ground
beyond the line at 4422. In `turn-back` it ends at 5033, when the checkpoint counts. In
`counted` it never appears. The races themselves are unchanged.

## Limits

- The reported race itself was not recorded, so its keys are unknown. The case here
  was found by search and matches the description.
- The matrix is native. The three cases above, one of them twice, are what was run in
  the original.
- Only course 35 was searched. Courses 38 and 39 also have boosters.
- The save is prepared. The runs start from it, not from an earned promotion.
- Prize money after the changed finish was not compared here. See
  [accounting](MCR-15-ACCOUNTING.md).

## Reproduce

```sh
cmake --build --preset dev --target mcr_moon_race mcr_championship_route_tests mcr_flight_attitude_tests
ctest --preset dev -R 'flight-attitude|route-progress' --output-on-failure
py=analysis/raw/qa-harness/oracle-v1/env/bin/python   # needs unicorn
$py -m analysis.qa_harness.moon_jump attitude
$py -m analysis.qa_harness.moon_jump matrix
$py -m analysis.qa_harness.moon_jump keys missed --end 28000
$py -m analysis.qa_harness.moon_jump capture missed --end 27990   # needs the disc image
$py -m analysis.qa_harness.moon_jump story missed
```

The capture needs the recorder build with `circuit_moon.bin`
(SHA-256 `fb86ad590aa2c426987bd7eba8957eebc0422af4aba06f9f4942464349f4fee3`). Use
`--end 24000` for `turn-back` and `--end 22500` for `counted`: a limit after the end
of the race leaves the original waiting in its results. Recordings are kept locally
under `analysis/raw/qa-harness/fidelity-fixes/`.
