---
title: "MCRE-06 Experimental League report"
summary: "Off the Road, the 21 new tracks of the Experimental League: what was built, how each claim was checked, engine changes, performance beside the original courses, limits of the engine and open points."
category: tracking
status: current
tags:
  - enhanced
  - experimental-league
  - tracks
  - report
---

# MCRE-06 Experimental League report

21 new tracks, playable in the Time Trial of the Enhanced experience as *Off the Road*, also in high
definition. The first version had 30 tracks; the owner drove them, nine left and the
others were reworked ([review](../analysis/evidence/OFF-THE-ROAD-REVIEW.md)). The owner has driven the result and
approved it for 0.4.0-beta.6 on 2026-12-27. Measured times of every track are in the
[catalogue](EXPERIMENTAL-LEAGUE.md#catalogue), which also explains how to build and start.
Design: [ADR-0010](decisions/0010-EXPERIMENTAL-LEAGUE.md). Making tracks:
[TRACK-STUDIO.md](TRACK-STUDIO.md).

## What was checked, and how

| Claim | How | Kind of evidence |
| --- | --- | --- |
| Every car finishes every track, by every way round | `experimental-league-check`: the game's own physics and race rules, all eight cars | simulated, headless |
| No place holds a car for good | the same, after 20 s of reckless input, twice per car | simulated, headless |
| Nothing covers two thirds of a car for more than a second | the same drives against the course's own hidden places | simulated, headless |
| No car shows through a road above it, or vanishes on a bridge | `overpasses`: every crossing of the finished courses, with the game's decoder | computed, headless |
| Cars stay on the road between the jumps | `experimental-league-check` counts hops and fails a track with more than six a lap | simulated, headless |
| All 21 can be chosen, raced to the finish and left again | `experimental_league.py`: the real game in a private window, menu clicks, recorded keys, finish, back to the menu | automated, in the real game |
| The pictures look right during a race | pictures from those races, looked at one by one | observed in captures |
| The pictures in high definition show the same places | each one, halved, against the normal picture: 28.8 to 34.3 dB, and no square of 16 pixels differs by more than 20 of 255 | computed, headless |
| The tracks are fun | the owner drove the first version, asked for changes, and approved this one | one person's judgment |

The keys of a race in the game come from the headless drive. Both reach the finish after the same
number of ticks, so the headless result holds for the game.

Results of the last run:

- **Headless:** 208 of 208 drives finished, in 17.4 to 71.2 s, without a crash: eight cars on 21 tracks, and on every
  way of the tracks that offer a choice. 416 of 416 reckless drives came back. At most 5 hops a lap (Thunder Dome),
  at most 0.98 s hidden (Motherboard).
- **In the game:** 26 of 26 races finished with the time of the headless drive, at 1280x720. Car 5 raced on all 21
  tracks, car 8 on the five where the crossings matter most: Midnight Snack, Deepcut, Motherboard, Sporewood and
  Penrose.
- Such a race shows the place at the start, the countdown, laps and checkpoints, the finish, the
  message *Best time!*, the saved record and the way back to the page of the league.
- **In the game, in high definition:** with the finished packages of 2026-12-27, car 5 finished all 21 tracks at 1280x720
  with the time of the headless drive, and one picture of every race was looked at.
- **Reproducible:** a fresh clone of the first version, built with the commands of the guide, gave the same
  package byte for byte on the same computer and compiler. Not repeated for this version.

## Original content

- **Physics:** `mcr_physics_digest` drives the 35 Time Trial courses of the original with all eight cars
  and random input for 90 s each, and hashes the state after every tick. The output of this branch and
  of `main` (`f13c80a`) is the same for all 280 drives, 3,024,000 ticks.
- **Data:** the new surfaces use bits 2 to 5 of a face's flags. The 40,406 faces of the original's 52
  course resources use bits 0 and 1 only; the same tool lists them.
- **Test suites:** no failure. `dev`: 280 tests, of which 36 skip. `core`: 263 tests, of which 34 skip. The
  skipped ones need traces, captures or a disc image that this machine does not have. The state oracle's
  synthetic profile passes 27 of 27 cases.
- **Differential checks against the original game:** not run. This machine holds no traces of the
  original, so `state-oracle-local-*` skip. **Unverified.**

```bash
cmake --build build/release --target mcr_physics_digest
build/release/mcr_physics_digest extracted/asphalt-duell/datfile.dat
```

For the other side, build the same file inside a copy of `main`.

## Engine changes

| Change | Where | Effect on original courses |
| --- | --- | --- |
| Ice, mud and grip in bits 2 to 5 of a face's flags | `original_physics` | none, the bits are clear |
| Seams, which make an endless climb possible (no track uses one any more) | `TimeTrialConfig::seams`, `TimeTrialSession::cross_seams` | none, the list is empty |
| The league: package, page behind League G, records | `experimental_league`, the frontend, the race setup | one more press of `>>` in the Time Trial, Enhanced only |

The league has a switch in the launcher. Without its package, or in Classic, the game is as before.

## Performance

Measured on the first version. Release build, 1280x720, the throttle held for 14 to 20 s, on an otherwise idle machine. The private
display has no graphics card, so the processor draws: compare the rows, not the numbers with a real
screen. The original courses ran without prepared enhanced pictures.

| | 5 original courses (1, 9, 17, 25, 33) | 10 new tracks |
| --- | --- | --- |
| Drawing, median | 0.80 to 1.32 ms | 0.85 to 1.30 ms |
| Drawing, slowest percent | 2.07 to 3.08 ms | 2.03 to 3.45 ms |
| One tick, median | 0.004 to 0.009 ms | 0.004 to 0.010 ms |
| Peak memory | 359 to 399 MB | 354 to 401 MB |

Loading: from the start of `mcr_race_viewer` to its first picture it takes 0.20 s for an original course
(median of 7 courses) and 0.20 s for a new track, with the files in memory.

A new track costs what an original course costs. The original courses take one more test of a
bit per car and tick. `analysis/qa_harness/experimental_league_times.py` repeats this.

### In high definition

The same measurement on 2026-12-27 with the finished packages, on Saltwind Causeway, Spillway (the largest
picture) and Clockwork, each with *Enhanced textures* off and on:

| | Normal | High definition |
| --- | --- | --- |
| Drawing, median | 0.85 to 1.27 ms | 1.21 to 1.23 ms |
| Drawing, slowest percent | 2.08 to 2.87 ms | 3.57 to 4.32 ms |
| Slowest frame after the first | 2.75 to 3.66 ms | 5.48 to 6.11 ms |
| First frame of the race | 57 to 76 ms | 222 to 392 ms |
| Peak memory | 366 to 382 MB | 439 to 455 MB |

The first frame waits for the pages around the start; the others are read ahead of the car. A screen with
60 pictures a second leaves 16.7 ms for each. The cars and the race display had no enhanced artwork here.
On the owner's graphics card nobody has measured it; the owner saw nothing to object to.

## Limits of the engine

- **One direction of view.** What lies behind something high is hidden. Loops and walls of death would
  hide the car, and only about 230 pixels above and below the car are visible.
- **The picture is a photograph.** Nothing in it moves, except the start lights: the gears of
  Clockwork stand still.
- **Two levels.** The game hides cars on the ground or on every level, so more than two roads
  above each other in one place are not possible.
- **400 faces.** A query of the physics returns no more. `build` refuses a denser course.
- **Landings.** A car sinks while it crosses a gap, and an edge above it lifts it in one tick. A landing
  must lie below its take-off. A few landings of heavy or slow cars still jerk; the catalogue
  names them.
- **Bends.** A folded inner edge or a steep climb in a bend becomes a ramp. `plan` finds them.
- **Crests.** A car rests on one point and leaves the ground where the road bends down too fast.
  `Path::graded()` keeps roads below that.

## Open points

- Difficulty grades come from the layout and the test driver, not from many people.
- Ice changes how a car feels in one place of Crucible. Its factors were set by calculation.
- The package holds about 122 MB. The game's format for pictures has no compression that keeps this quality.
- The tracks have not been driven on Windows, and there is no Android build with them.
- Not done, but close: a ghost of the test driver as a rival, a menu for the best times,
  mirrored or reversed runs.
