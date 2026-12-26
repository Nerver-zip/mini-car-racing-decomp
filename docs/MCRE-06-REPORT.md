---
title: "MCRE-06 Experimental League report"
summary: "The 30 new tracks of the Experimental League: what was built, how each claim was checked, engine changes, performance beside the original courses, limits of the engine and open points."
category: tracking
status: current
tags:
  - enhanced
  - experimental-league
  - tracks
  - report
---

# MCRE-06 Experimental League report

30 new tracks, playable in the Time Trial of the Enhanced experience. An experiment on a branch:
not merged, not released. Pictures and measured times of every track are in the
[catalogue](EXPERIMENTAL-LEAGUE.md#catalogue), which also explains how to build and start.
Design: [ADR-0010](decisions/0010-EXPERIMENTAL-LEAGUE.md). Making tracks:
[TRACK-STUDIO.md](TRACK-STUDIO.md).

## What was checked, and how

| Claim | How | Kind of evidence |
| --- | --- | --- |
| Every car finishes every track, by every way round | `experimental-league-check`: the game's own physics and race rules, all eight cars | simulated, headless |
| No place holds a car for good | the same, after 20 s of reckless input, twice per car | simulated, headless |
| Nothing covers two thirds of a car for more than a second | the same drives against the course's own hidden places | simulated, headless |
| All 30 can be chosen, raced to the finish and left again | `experimental_league.py`: the real game in a private window, menu clicks, recorded keys, finish, back to the menu | automated, in the real game |
| The pictures look right during a race | pictures from those races, looked at one by one | observed in captures |
| The tracks are fun | nobody has driven them by hand | **unverified** |

The keys of a race in the game come from the headless drive. Both reach the finish after the same
number of ticks, so the headless result holds for the game.

Results of the last run:

- **Headless:** 336 of 336 drives finished, in 17.5 to 73.6 s: eight cars on 30 tracks, and on every way
  of the five tracks that offer a choice. A car crashed on two tracks and then went on: Bayou Boards (8 times
  in 56 drives, its shortcuts have no rails) and Orbital (twice in 8). 672 of 672 reckless drives came back.
- **In the game:** 46 of 46 races finished with the time of the headless drive. Car 5 raced on all 30
  tracks at 1280x720 and on four at 640x480. The slowest and the fastest car (1 and 8) raced on
  Thunder Dome, Nineteenth Hole, Caldera Run, Double Dipper, Penrose and Clockwork.
- Such a race shows the place at the start, the countdown, laps and checkpoints, the finish, the
  message *Best time!*, the saved record and the way back to the page of the league.
- **Reproducible:** a fresh clone, built with the commands of the guide, gave the same package byte for byte
  (63 files) on the same computer and compiler.

## Original content

- **Physics:** `mcr_physics_digest` drives the 35 Time Trial courses of the original with all eight cars
  and random input for 90 s each, and hashes the state after every tick. The output of this branch and
  of `main` (`f13c80a`) is the same for all 280 drives, 3,024,000 ticks.
- **Data:** the new surfaces use bits 2 to 5 of a face's flags. The 40,406 faces of the original's 52
  course resources use bits 0 and 1 only; the same tool lists them.
- **Test suites:** no failure. `dev`: 277 tests, of which 36 skip. `core`: 261 tests, of which 34 skip. The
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
| Seams, which make an endless climb possible | `TimeTrialConfig::seams`, `TimeTrialSession::cross_seams` | none, the list is empty |
| The league: package, page behind League G, records | `experimental_league`, the frontend, the race setup | one more press of `>>` in the Time Trial, Enhanced only |

The league has a switch in the launcher. Without its package, or in Classic, the game is as before.

## Performance

Release build, 1280x720, the throttle held for 14 to 20 s, on an otherwise idle machine. The private
display has no graphics card, so the processor draws: compare the rows, not the numbers with a real
screen. The original courses ran without prepared enhanced pictures.

| | 5 original courses (1, 9, 17, 25, 33) | 10 new tracks (1, 5, 7, 11, 14, 18, 19, 23, 28, 30) |
| --- | --- | --- |
| Drawing, median | 0.80 to 1.32 ms | 0.85 to 1.30 ms |
| Drawing, slowest percent | 2.07 to 3.08 ms | 2.03 to 3.45 ms |
| One tick, median | 0.004 to 0.009 ms | 0.004 to 0.010 ms |
| Peak memory | 359 to 399 MB | 354 to 401 MB |

Loading: from the start of `mcr_race_viewer` to its first picture it takes 0.20 s for an original course
(median of 7 courses) and 0.20 s for a new track (all 30), with the files in memory.

A new track costs what an original course costs. The original courses take one more test of a
bit per car and tick. `analysis/qa_harness/experimental_league_times.py` repeats this.

## Limits of the engine

- **One direction of view.** What lies behind something high is hidden. Loops and walls of death would
  hide the car, and only about 230 pixels above and below the car are visible.
- **The picture is a photograph.** Nothing in it moves, except the start lights: the gears of
  Clockwork stand still.
- **Two levels.** The game hides cars on the ground or on every level, so more than two roads
  above each other in one place are not possible.
- **Landings.** A car sinks while it crosses a gap, and an edge above it lifts it in one tick. A landing
  must lie below its take-off. A few landings of heavy or slow cars still jerk; the catalogue
  names them.
- **Bends.** A folded inner edge or a steep climb in a bend becomes a ramp. `plan` finds them.
- **Seams** exist only in the game. `mcr_race_viewer` drives Penrose up to its seam.

## Open points

- A person has to drive all 30: difficulty grades come from the layout and the test driver.
- Ice, mud and grip change how a car feels on five tracks. Their factors were set by calculation.
- The package holds 170 MB. The game's format for pictures has no compression that keeps this quality.
- For a release: an entry in the launch capabilities, a package tag, and the Windows and Android
  builds, which were not tried with this package.
- Not done, but close: a ghost of the test driver as a rival, a menu for the best times of all 30,
  mirrored or reversed runs.
