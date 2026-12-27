---
title: "Off the Road: the owner's review and what came of it"
summary: "All 42 notes from the first drive over the 30 tracks of the Experimental League (session pr57-round1, FB-0001 to FB-0042): cause, change, and how each change was checked, with the driving measured before and after."
category: evidence
status: current
tags:
  - experimental-league
  - tracks
  - review
  - physics
---

# Off the Road: the owner's review and what came of it

The owner drove the 30 tracks of the first version with the
[live review harness](../../docs/LIVE-TRACK-REVIEW.md) (session `pr57-round1`, 23 recorded drives,
42 notes). Nine tracks left the league, 21 stay. This note says what was wrong, what changed and how
that was checked. *Before* is commit `4b56ce3`.

Nobody has driven the new version by hand. Whether it *feels* right is **unverified** until the owner does.

## Causes shared by many tracks

### S1. Cars lost touch with the road

- **Observed** in the recordings: on Sakura Garden the owner's car left the ground 151 times in two laps
  and spent 23 % of the race in the air; on Paperwork, the track the owner liked best, 3 times.
- **Cause:** a car rests on one point. The studio gave every road the heights of its middle line and its
  own lean, so a climbing bend was no plane but a chain of small crests. Each lifted the car.
- **Change:** `Path::graded()` solves for heights and lean together, so that slopes change evenly and a
  bend leans the way a plane does. `Path::joined()` does the same where a branch leaves. `plan` prints the
  sharpest crest, and `drive` fails a track with more than six hops a lap besides the jumps.

### S2. Cars were drawn on top of bridges that they passed below

- **Observed** in the frozen pictures of FB-0009, 0010, 0019, 0020, 0021 and 0025.
- **First cause:** the course format has two layers. A car below a bridge is hidden only if the face it stands on
  has layer 0 and the bridge has layer 1. Authors set this by hand and too short: on the picture a bridge covers
  road far beyond the crossing, because one unit of height moves it 2.75 units up the picture.
- **Second cause:** a writer fault. A hidden stretch of a line of pixels is stored with the first pixel *after* it. The
  studio stored the last pixel *of* it. So every hidden area had gaps one pixel wide, at least every 32 pixels, and
  slivers of the car shone through. The game shows its arrow only while nothing of the car is visible (the
  original's rule, see [the arrow](INDICATOR-ARROW-FIDELITY.md)), so the slivers also kept the arrow away. **Observed**
  in the 50 maps of the original: 454,006 of the stretches end at 32, the edge of their square, and none is empty.
- **Third cause:** the studio looked for hidden places only where a road lies. A car reaches over the edge of its
  road, with its wheels on one side and its roof on the other, and showed there: as a thin strip on a bridge, and as
  sill and wheels in front of a barrier that hid the rest.
- **Change:** `Track::arrange()` works the layers out from what the viewer sees, `find_cover()` counts the reach of a
  car, and `write_course()` stores the right end. `overpasses` walks every crossing of a finished course with the
  game's own decoder and looks at the middle, the wheels and the roof of a car; `build` and `check` refuse a course
  that shows a car through a road. Tests compare every pixel of a pattern with what the game
  reads back, and look at a car below a bridge, behind a barrier and in front of one.
- The arrow fades in over half a second, as in the original. Below a narrow bridge a fast car shows only a pale one.

### S3. The small map was jagged

- **Cause:** a writer fault. The format stores how much of a pixel is white in eighths (0 for all of it).
  The studio stored how much is *not*, so the soft edge of every line came out as teeth. The original's own
  courses confirm the meaning: pixels with a higher code have more white neighbours.
- **Change:** `small_map()` in `tools/track_studio/course_file.cpp`. The game was right and did not change. The
  dotted line of a seam is gone as well.

### S4. Missing road markings and signs

`mark()` in the kit gives a road its lines, arrows and boards with chevrons, in colours of the track. All 21 tracks
have them; Paperwork and Spillway keep the ones that the owner praised.

The first version was rejected by the owner: its arrows lay across the middle line, and its paint cast a shadow like
a slab. It now follows the original, whose 35 course pictures were looked at for this. **Observed** there: arrows
stand in pairs, one in the middle of each lane, on the straight before a bend; dashes are thin and short, and become
one line through a bend; paint is flat. Six tracks keep a middle line of their own: dashes also
through bends (Saltwind, Motherboard, Caldera, Orbital, Clockwork) and the lines of an airport (Approach). On roads that run across the screen the arrow of
the near lane is partly behind the barrier. Of the 21 tracks, three have no straight long enough for an arrow
(Nineteenth Hole, Sporewood, Orbital) and show their bends with lines and boards.

### S5. Jumps

Every gap now lands below its take-off for all eight cars. Drops that were not meant as jumps are slopes
(Clockwork, Final Approach). One query of the physics returns at most 400 faces, and dense roads came close: courses use
a finer grid, and `build` refuses more.

### S6. Big letters and things on the road

The alphabet of 5 by 7 blocks is replaced by round strokes. The words on barriers, tarmac, terminal and runway
are gone; names stay where a thing carries one, such as a pub or a ship. Nothing stands in a lane.

## Every note

| Note | Track | What the owner saw | What changed |
| --- | --- | --- | --- |
| FB-0001 | saltwind | Slopes and lean shake the car | S1: graded; markings |
| FB-0002 | harvest | The same | S1: graded; the barriers of straw, which a fault had left out, now stand beside the road |
| FB-0003 | sakura | The same, worst here | S1: graded, with flatter knots at the bridges |
| FB-0004 | avalanche | Two ends, no loop | Left the league |
| FB-0005 | thunder | Praise; the jump is right | Table top and gap keep their heights (`t.airs`) |
| FB-0006 | thunder | Words on the walls, a tent on the road | S6: plain foam blocks, no big sign, no tents |
| FB-0007 | all | Jagged small map | S3 |
| FB-0008 | paperwork | Praise: the standard for the others | Its file is unchanged. The shared code gives it the new small map (S3) and a slightly different surface: all eight cars take the same time within 0.15 s, and the longest flight is at most 0.06 s shorter |
| FB-0009 | midnight | Car drawn on top of the bridge that it passes below (first crossing) | S2 |
| FB-0010 | midnight | The same (second crossing) | S2 |
| FB-0011 | midnight | Slopes | S1: graded; the bite in the noodle keeps its jump |
| FB-0012 | checkmate | Hard to read, slopes, no lines | S1 and S4: graded, dashes, arrows, boards. The many bends are the idea of the track and stay |
| FB-0013 | vinyl | Two ends, no loop | Left the league |
| FB-0014 | nineteenth | Holes, balls and brooks on the road | New: one clean striped fairway; bunkers, ponds and balls stand beside it. The studio stops if a hazard touches the fairway |
| FB-0015 | dockside | Car falls through a road that looks whole | The yard was many pieces with joints between them; it is now one surface with four holes (`Area::holes`) |
| FB-0016 | dockside | Something lies across the road and hides the car | The deck of the ship covered 2.4 units of road behind the ramp (deck at 0.51, road from 0.33). An earlier version of this note called the place clear, which was wrong: the smoother ramp had made it worse. The deck now follows the road, and `build` refuses a track with scenery on its road (`obstacles`). A gull that flew in front of the road, and so looked painted on it, is gone as well |
| FB-0017 | crucible | Jumps feel forced | S5: the approach is graded, the landing lies below the take-off |
| FB-0018 | crucible | No markings | S4: amber lines, arrows, boards |
| FB-0019 | deepcut | Car jumps from the lower road to the upper | S2: it was drawn on the upper road while it drove on the lower; the recording shows no step in its position (at most 0.026 in a tick, its speed) |
| FB-0020 | deepcut | Hidden car without arrow | S2: the old course left a gap of one pixel in every 32, so a car under the bridge always showed somewhere and the arrow, which waits until nothing shows, never came. See *The arrow in the game* |
| FB-0021 | motherboard | Car drawn on top of the trace above | S2 |
| FB-0022 | spillway | Praise; slopes | S1: graded; markings kept |
| FB-0023 | caldera | Endless wrecks after a wreck | A shoulder folded into a spur in the bend. The game put the car back on it, as far to the side as it had been. Shoulders removed; `build` tries every such place (`check_returns`) |
| FB-0024 | fossil | Two ends, no loop | Left the league |
| FB-0025 | sporewood | Car drawn on top of the road above | S2 |
| FB-0026 | sporewood | No markings | S4: faintly glowing lines, arrows, boards |
| FB-0027 | bayou | Mud and things on the road | Left the league |
| FB-0028 | coral | Hidden right after the start | The start lies on the open straight by the reef, away from the arch. Two feet of the arch, which stood on the road below it, are gone |
| FB-0029 | cloverleaf | Disliked | Left the league |
| FB-0030 | rooftop | Disliked | Left the league |
| FB-0031 | hedgerow | Disliked | Left the league |
| FB-0032 | dipper | Disliked | Left the league |
| FB-0033 | approach | Writing on the road | It was the mirror image of the terminal's sign in wet tarmac. Sign and gloss removed |
| FB-0034 | approach | Giant letters again | The same |
| FB-0035 | approach | An airliner across the road, a break in it | The jumbo is parked beside a flat, unbroken taxiway |
| FB-0036 | orbital | Praise; small map and slopes | S1 and S3; the landings are lower and longer |
| FB-0037 | skyhook | Praise; markings and slopes | S1 and S4 |
| FB-0038 | penrose | Dotted line on the small map, car moves to another place | The seam is gone. The road is a real loop that passes through its own gate and later over it |
| FB-0039 | penrose | Markings, slopes | S1 and S4 |
| FB-0040 | blueprint | Confusing | Left the league |
| FB-0041 | clockwork | Backing into a gap lifts the car | The gaps are gone, the rims are graded. The rule is the original's, see below |
| FB-0042 | clockwork | The same at another gap | The same |

## How the tracks drive, before and after

The same driver for both: the test driver of the studio, with all eight cars. Its key presses run through
`mcr_review_replay`, the detector of the live review. In the owner's car it left the old roads about as often as
the owner did (Sakura Garden: 187 times in two laps, the owner 151), so it stands in for them here.
Each cell is before → after. *Ticks* are 1/120 s, summed over the eight cars.

| Track | Times off the ground a lap | Time in the air | Ticks over nothing | Hidden ticks | Crashes | Finished |
| --- | --- | --- | --- | --- | --- | --- |
| saltwind | 13.5 → 0.2 | 2.6 % → 0.0 % | 0 → 0 | 268 → 273 | 0 → 0 | 8 of 8 → 8 of 8 |
| harvest | 30.1 → 2.1 | 6.1 % → 0.2 % | 0 → 0 | 499 → 619 | 0 → 0 | 8 of 8 → 8 of 8 |
| sakura | 101.2 → 0.9 | 24.0 % → 0.1 % | 0 → 0 | 540 → 600 | 0 → 0 | 8 of 8 → 8 of 8 |
| thunder | 24.4 → 10.9 | 24.6 % → 18.8 % | 0 → 0 | 1647 → 1389 | 0 → 0 | 8 of 8 → 8 of 8 |
| paperwork | 3.1 → 1.0 | 3.9 % → 3.6 % | 380 → 382 | 1269 → 1308 | 0 → 0 | 8 of 8 → 8 of 8 |
| midnight | 55.4 → 1.4 | 8.4 % → 1.5 % | 251 → 245 | 1241 → 1946 | 0 → 0 | 8 of 8 → 8 of 8 |
| checkmate | 76.4 → 1.5 | 32.7 % → 0.1 % | 249 → 235 | 0 → 0 | 0 → 0 | 8 of 8 → 8 of 8 |
| nineteenth | 2.0 → 0.0 | 1.1 % → 0.0 % | 0 → 0 | 114 → 0 | 0 → 0 | 8 of 8 → 8 of 8 |
| dockside | 12.8 → 1.2 | 9.4 % → 4.9 % | 1126 → 1010 | 633 → 666 | 0 → 0 | 8 of 8 → 8 of 8 |
| crucible | 36.8 → 2.1 | 8.2 % → 2.9 % | 294 → 287 | 1260 → 1336 | 0 → 0 | 8 of 8 → 8 of 8 |
| deepcut | 6.1 → 0.1 | 0.6 % → 0.1 % | 0 → 0 | 299 → 792 | 0 → 0 | 8 of 8 → 8 of 8 |
| motherboard | 6.4 → 2.9 | 7.8 % → 5.7 % | 577 → 571 | 959 → 1412 | 0 → 0 | 8 of 8 → 8 of 8 |
| spillway | 54.8 → 0.6 | 9.3 % → 0.1 % | 0 → 0 | 1183 → 1232 | 0 → 0 | 8 of 8 → 8 of 8 |
| caldera | 37.8 → 1.2 | 10.4 % → 3.7 % | 389 → 388 | 358 → 404 | 0 → 0 | 8 of 8 → 8 of 8 |
| sporewood | 15.2 → 0.4 | 6.1 % → 0.7 % | 0 → 0 | 1256 → 2271 | 0 → 0 | 8 of 8 → 8 of 8 |
| coral | 9.2 → 1.2 | 6.1 % → 5.5 % | 358 → 350 | 1214 → 1360 | 0 → 0 | 8 of 8 → 8 of 8 |
| approach | 7.4 → 0.0 | 4.8 % → 0.0 % | 274 → 0 | 466 → 483 | 0 → 0 | 8 of 8 → 8 of 8 |
| orbital | 46.6 → 1.6 | 20.2 % → 1.3 % | 2456 → 1348 | 1 → 0 | 2 → 0 | 8 of 8 → 8 of 8 |
| skyhook | 27.1 → 2.4 | 12.6 % → 7.5 % | 907 → 917 | 0 → 12 | 0 → 0 | 8 of 8 → 8 of 8 |
| penrose | 16.2 → 0.5 | 5.6 % → 0.0 % | 0 → 0 | 433 → 657 | 0 → 0 | 8 of 8 → 8 of 8 |
| clockwork | 42.7 → 0.1 | 12.9 % → 0.0 % | 1044 → 0 | 81 → 82 | 0 → 0 | 8 of 8 → 8 of 8 |

What is left of the time in the air belongs to the jumps. *Hidden ticks* grew where cars used to be drawn on top
of a bridge. On tracks without a crossing they grew a little too. **Inferred:** the second and third cause
of S2 also uncovered parts of a car behind the barriers beside a road.

## What the tracks with a crossing show

`overpasses` on the old and the new courses. *Shows below* counts places on a covered road where the car was drawn
anyway. *Vanishes above* counts places on the upper road where scenery in front, such as a railing, covers it.

| Track | Places below a road where a car shows | Places on a bridge where it vanishes |
| --- | --- | --- |
| midnight | 745 of 1426 → 0 of 721 | 0 of 1206 → 11 of 818 |
| deepcut | 307 of 326 → 1 of 176 | 27 of 229 → 13 of 239 |
| motherboard | 107 of 123 → 0 of 321 | 0 of 199 → 0 of 178 |
| sporewood | 386 of 610 → 0 of 548 | 48 of 836 → 38 of 505 |
| thunder | 0 of 56 → 0 of 112 | 0 of 1143 → 0 of 484 |
| crucible | 80 of 362 → 0 of 316 | 25 of 298 → 32 of 580 |
| coral | 30 of 161 → 0 of 188 | 0 of 277 → 6 of 92 |
| penrose | 0 of 0 → 0 of 219 | 0 of 80 → 22 of 216 |

## The arrow in the game

The rule is the original's: the arrow comes when no pixel of the car is drawn. `overpasses` looks at the
courses only, so the races were also recorded in the game with `--review-dir` (car 5, 1280x720), as the owner's were.
A spell is a time without a visible pixel; the number is the highest opacity of the arrow, of 255.

| Track | Owner's drive, old course | Race, new course | Spells at the reported places |
| --- | --- | --- | --- |
| deepcut | none in 31,248 ticks | 1 spell, 223 | FB-0019 |
| midnight | 4 spells, 83 | 5 spells, 143 | FB-0009, FB-0010 |
| motherboard | 3 spells, 251 | 2 spells, 255 | FB-0021 |
| sporewood | 3 spells, 227 | 3 spells, 235 | FB-0025 |

FB-0020 was a car that stood still under the edge of the Deepcut bridge. With a box of the size of a car on the
lower road of Deepcut, at eight headings, 67 poses were wholly hidden and 2,047 nearly (85 % or more); now 3,935 and
1,790. Within 0.35 of the reported place it was 29 and 545, and is 148 and 239. **Limit:** a car that stops exactly
there still has a few pixels of its wheels below the deck, so the arrow stays away, as in the original. Whoever
drives on passes that strip at once.

The recordings of the first round say `indicator_alpha` 255 or 251 where no arrow was shown: the resting value -1 or -5
was written as a byte. Read those as 0. New recordings are right.

## Replaying the owner's drives

`verify-fix` replays the recorded key presses. The old courses give every recorded race again. On a road that has moved
nobody steers back, so the car runs into a barrier within seconds and what follows says nothing about the
track. It cannot see a car drawn on top of a bridge either. Three results do carry weight, since they do not
depend on the line:

| Note | Recorded | On the new course |
| --- | --- | --- |
| FB-0015 | Dockside: the car falls through the road, 4 wrecks | No tick over nothing in the whole replay. One wreck, after 29 blows against barriers |
| FB-0023 | Caldera: 3 wrecks one after the other, all in the same spot | No wreck; the car comes free |
| FB-0041, 0042 | Clockwork: 2 wrecks, two steps up of 0.36 and 0.55 | No wreck, no gap to back into |

One goes the other way: on Deep Cut (FB-0019, 0020) the replay ends in a wreck that the recording does not have. The
car strikes barriers until its 80 points of health are gone, on the road all the while. In the drives above, no car
is wrecked there.

## The step in Clockwork is the original's rule

FB-0041 and FB-0042 describe a car that backs into a gap and stands on the deck above one tick later.
**Observed** in `AsphaltDuell.exe` (SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`),
routine `0x40a0a0`: at `0x40a2fd`..`0x40a31e` the height of the car (`+0x708`) is compared with that of the ground
(`+0x7b0`). If it is not greater, the car lands, and `0x40a599`..`0x40a5ab` copies the height of the ground to the
car. No instruction between them limits how far that lifts it. `contact.cpp` does the same and stays as it is.
The gap was the fault: a track must not put an edge above a place that a car can reach from below.

## Reproduce

```bash
cmake --preset release && cmake --build --preset release
cmake --build --preset release --target experimental-league        # the 21 courses and the package
cmake --build --preset release --target experimental-league-check  # drives, hops, crashes, hidden cars
build/release/mcr_track_studio overpasses build/release/experimental-league/*.course
python3 analysis/scripts/mcr_track_review.py verify-fix FB-0015    # any note of a track that stays
```

For the columns *before*, build and check commit `4b56ce3` in a second worktree and give both folders:

```bash
python3 analysis/qa_harness/league_drive_metrics.py OLD/build/release/experimental-league \
    build/release/experimental-league --tracks TRACK...
```

The recordings and pictures of the session are local (`out/track-reviews/pr57-round1`) and not in the repository.
