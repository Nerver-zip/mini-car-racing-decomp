---
title: "Shortcut warning"
summary: "The Illegal Shortcut message of Enhanced: when a driver sees it, how the rule works out that a checkpoint was missed, how it was checked on every course, and its limits."
category: specification
status: current
tags:
  - enhanced
  - route-progress
  - hud
---

# Shortcut warning

Some shortcuts do not count. A lap needs every checkpoint in turn, and a driver who
has missed one gains nothing any more until they cross it: laps are refused and the
place in the order falls. The original says nothing about it, which looks like a
defect, for example after the [booster jump on the Moon](../analysis/evidence/MOON-JUMP-PROGRESS.md).

Enhanced tells the driver, in the place and style of *Wrong Way!*:

> **Illegal Shortcut!**
> **Go Back!**

This is new behavior of the port, not a rule of the original. It only shows a message.
Progress, places, laps, results, records and LAN play stay as they are, and Classic has
no part of it. The switch is **Shortcut warning** under **Experience** in the
[launcher](LAUNCHER.md) (feature `shortcut-warning`, on by default).

## When it is shown

| | |
| --- | --- |
| Appears | On the third line in a row beyond a checkpoint, or beyond the finish, that the driver did not cross, once the car has touched the ground there |
| Disappears | When the missed line is crossed, in either direction |
| Also disappears | While driving on is the shorter way to that line, and while the car is wrecked |
| Never appears | For a cut that the game accepts, on a normal lap, after falling back to an earlier part of the course, when reversing over the start, or in Fun modes, which have no checkpoints |
| Seen by | The driver concerned only, in their own part of a split screen and on their own computer |

*Wrong Way!* is hidden meanwhile, because the way back is against the direction of the
race. Afterwards it works as before. Messages about pickups move down by a line.

## The rule

[`ShortcutWatch`](../src/app/shortcut_warning.cpp) sees one driver after every finished
tick: the last line crossed, the checkpoints and laps counted, and whether the car is on
the ground. It gets them from the [route rules](../analysis/evidence/ROUTE-PROGRESS.md)
of the original and gives nothing back. It has no list of courses.

Every line of a course stores its distance from the finish and the number of checkpoints
before it. The watch keeps how far the car is past the next line that must be crossed:

1. A step from line to line goes the shorter way round the lap. A landing on lines
   behind checkpoints that count already is a fall back. A landing beyond the next
   checkpoint is a cut, however long.
2. Between the last checkpoint and the next, every way is allowed. The only exception is
   a cut past the next checkpoint and over the start of the lap.
3. Three lines in a row are needed. One or two may belong to a neighbouring road that the
   car touches from the verge.
4. The way back is the shorter one of the road and the cut itself. A cut that was flown
   does not count as a way back, since nobody can drive up a drop.

All 40 race courses were read to check the stored numbers. The number of checkpoints is
right on every line. Behind the longer branch of a fork, 10 lines on courses 14, 18 and
28 store a smaller distance than the checkpoint before them. The watch places them just
behind it.

The letters are put together from pieces of the player's own game files while the race
loads (words 236, 240, 247 and 250,
[`shortcut_banner.cpp`](../src/render/shortcut_banner.cpp)). The repository contains
positions only, no art. With enhanced artwork the same pieces come from that. The
`shortcut-banner` tests check that the strips drawn at high resolution take the same
pixels as the letters at 640x480, and nothing of the letter beside them.

## Checks

| Check | Result |
| --- | --- |
| `shortcut-warning`: a made-up course, through the real race rules | Appears, disappears and stays hidden as in the table above |
| `shortcut-courses-local-asset`: every jump from one line to any other on all 40 courses, both branches of forks | 284,698 allowed cuts and 216,256 ways back without a message; 426,514 told; 10 where driving on is shorter at once |
| The same test: good laps, reversing over the start for any distance, every neighbouring line touched in turn on a whole lap | Never shown |
| `shortcut-recordings-local-asset`: six drives that the **original** recorded | Both refused shortcuts are told, on courses 6 and 34. The four odd ways that count are not |
| `mcr_shortcut_drives`: real cars and physics on all 40 courses | 4.5 million car ticks of eight-car races without a wrong message. Of 11,520 attempted cuts 2,775 got somewhere: 202 told, none wrongly, none missed. 187 of the 202 drove back and it went away at the line |
| Deliberate breakages of the rule, 25 | Each fails at least one of the tests |
| The game itself, on a private display | Championship on the Moon, Time Trial, split screen and LAN, at 640x480 and 1280x720 |
| Simulation with and without it | The same logged car states in split screen, and equal journals of two LAN computers, one in Enhanced and one in Classic |
| Classic against the build before it | 15 frames of a Moon race and a Time Trial with missed checkpoints are equal in every pixel |
| Cost | 0.4 microseconds per tick for eight cars |

Some computer cars miss checkpoints too. The harness found them on courses 1, 5, 15, 22,
28, 31 and 38. Nothing is shown for them.

## Limits

- Where a fork joins, the stored distance can jump back. A cut onto the lines just before
  is told up to three lines later or, if it also led over the start, not at all.
- If the driver cuts a second time while the message is shown, only the road counts as
  the way back. The message may then end early.
- The way back is measured along lines. The rule does not know about walls.
- "Every jump" is a list of lines, not of drives. Most of those jumps are impossible for
  a car. The harness and the recordings cover real ones.
- The message is in English, like the letters of the game version supported here.

## Reproduce

```sh
cmake --build --preset dev
ctest --preset dev -R shortcut --output-on-failure
build/dev/mcr_shortcut_drives extracted/asphalt-duell/datfile.dat      # all courses
build/dev/mcr_shortcut_drives extracted/asphalt-duell/datfile.dat 28   # one
```
