---
title: "Frontend preview timing"
summary: "Original vehicle and course preview animation formulas and Random-button behaviour, from static code and headless captures."
category: evidence
status: current
tags:
  - frontend
  - animation
  - evidence
---

# Frontend preview timing

Reference executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Addresses are VAs (image base `0x400000`).

## Implementation formula

A tick is one 50 ms window-timer message (`SetTimer` interval `0x32` at
`0x42695a`, message `0x469`). Each dialog keeps its own counter and adds 2 per
tick.

Vehicle selector (template `0x78`), `n` = ticks since dialog initialisation:

```text
angle_degrees = (90 + 2*n) mod 360      # unsigned; never reset on car change
```

Course selector (template `0x7A`), `n` = ticks since entry or since the last
reset:

```text
counter = (2*n) & 255
first_half = ((n / 128) & 1) == 0       # integer division
reached = counter >= pixel.threshold
colour = (reached == first_half) ? 0x423B (blue) : 0x4228 (grey)
```

The period is 256 ticks (12.8 s nominal): 128 ticks per sweep.

## Observed (headless runtime)

Two bounded `run-mcr03-wine.sh` runs, English, Time Trial path, fresh copy of
`analysis/raw/qa-harness/fm/profile-before.ini`; the previous profile was
restored afterwards. Raw captures (ignored):
`analysis/raw/runtime-traces/mcr03/followup/20261127T211259Z-1390338/` and
`.../20261127T212016Z-1396318/`. Times are measured from the XTEST click that
opened or changed the screen.

- **Vehicle angle.** 17 frames over 15 s, fitted against all 360 native
  renderer angles (crop `x412..582, y238..330`, offset search of 3 px). The
  angle increases in the native renderer's sense at 40 degrees/s (74 to 354
  degrees between 8.75 s and 15.75 s). `angle - 90 - 40*t` stays near -6
  degrees (about 0.15 s dialog-open latency); a few poorer fits reach -11.
  Pixel fits are not exact (mean difference 3 to 9 of 255), so single frames
  are only good to a few degrees.
- **No reset on car change.** The same residual holds before and after `>`
  (about 12 s into the screen).
- **Course sweep.** Opaque sprite pixels (opacity 120 or more) classified as
  blue or grey fit one counter and half with zero mismatches in course-screen
  frames of courses 0 and 1. In the second run, ticks equal `20*t - 1` in the
  samples from 1.7 s to 21.7 s, across both half changes.
- **Reset on course change.** After `>` and after every Random press the sweep
  restarts in the first half (14 to 15 ticks at about 0.73 s).
- **Random.** Eight presses selected sprite indices (course = `league*5 +
  stage`) 28, 8, 10, 5, 5, 13, 7, 17: different leagues and stages, one repeat
  that still restarted the sweep. Frames about 0.73 s after each press show an
  ordinary restarted preview; no selection animation was seen at that sampling.
- **Stalls.** In both runs the tick count fell behind wall time later in the
  course screen (second run: 470 instead of about 473 ticks at 23.7 s, 492
  instead of about 513 at 25.7 s). The animation counts delivered timer
  messages, not elapsed time. The cause of the missed ticks is unverified.

## Observed (static)

- Vehicle: initialisation writes `0x5A` to `this+0x1824` (`0x401df2`); the tick
  handler `0x402170` adds 2; the draw routine takes an unsigned remainder by
  `0x168` (`0x4021d4..0x4021e0`) and multiplies by the float at `0x45c340`
  (pi/180). The car-change path (`0x401ea0..0x401f05`) writes only the model
  index at `+0x1820`.
- Course: tick handler `0x4055e0` adds 2 to `this+0x1778`. The draw routine
  (`0x4053c0`) zeroes a counter above `0xFF` and toggles the half flag
  `+0x177c`. Counter 0 and flag 1 are set at initialisation (`0x404d2e`) and on
  selection changes. The blitter `0x43fe50` selects the second colour when
  `counter >= threshold` (`0x43ff39..0x43ff40`).
- Selection controls: `<<` (`0x456`) and `>>` (`0x455`) reset the sweep even if
  clamping leaves the course unchanged. `<` (`0x457`) and `>` (`0x459`) skip the
  reset when already at the end of the stage range.
- Random (control `0x58d`, `0x405267..0x405310`): `stage = rand() % N`, with
  `N = 5` (`N = 11` when the mode value is 7, 8 or 9); then, unless league is
  `-1`, `league = rand() % 7` (`rand` taken to be the routine at `0x44fcb0`).
  Then the name label is updated, the sweep is reset and the preview redrawn.
  This is a uniform-by-modulo choice over all 7 x 5 courses, not restricted to
  the current league, and may repeat the current course.

## Inferred

- The tick handlers sit in vtable slot `+0xa0` (vtables `0x45c1c4` vehicle,
  `0x45cb3c` course) and are called once per `0x469` message
  (`0x427ab1..0x427ad1`).
- A new dialog instance restarts at the initial phase.

## Unverified

- The generator state after races or other `rand` callers (seed and the first
  draws are established below).
- Modes 7, 8 and 9 (11-entry list, no league) are the Fun games; see
  [local players](FRONTEND-LOCAL-PLAYERS.md). Which value is which game is not
  established.
- Random behaviour in Championship or under progress locks (only Time Trial
  was run).
- Whether returning to either screen from a nested dialog keeps the phase, and
  runtime re-entry in general.
- Tick period on original-era Windows, where timer granularity may make the
  effective period longer than 50 ms. Wine delivered 50 ms except in the
  stalls above.

## Native comparison

- Vehicle: `90 + 2*(elapsed_ms/50)` matches the original formula, direction and
  start, and native likewise keeps the phase across car changes.
- Course: the `phase`/`reverse` formula and colours in
  `overlay_frontend_course_sprite` match. Difference: native resets only when
  the selected course changes, so it misses the reset for a repeated Random
  result or a clamped `<<`/`>>`.
- Random: native selects fixed course 25 (`frontend_navigation.cpp`). It should
  draw stage (`% 5`) first, then league (`% 7`), and always restart the preview.

**Subsequent native change:** Random now draws stage then league with the C
runtime generator (at first seeded from the clock; see the seed section below),
and the preview restarts on Random and on the league buttons even when the
course does not change.

## Sequence comparison against native states

`mcr_frontend_preview_states` writes every native state (course: 35 x 256
reverse/phase images; car: 360 angles per model) and
`analysis/scripts/mcr_frontend_sequence.py` matches each original frame of the
two runs above to its closest state. Outputs are in the ignored
`analysis/raw/qa-harness/frontend-sequence/`.

- **Course preview:** all 44 course-screen frames, including those after Random
  presses, match a native state with no pixel differing by more than one RGB565
  level (the display expansion tolerance).
- **Car rotation:** 17 frames over 15 s, rows 0 and 1. The fitted angles follow
  `first + 40 degrees/s` to within 1.6 degrees using the capture file times,
  across the car change. 5.4..24.9% of car pixels differ (median 8.3%).

This verifies frame content and cadence at the sampled times, not every
consecutive frame, and not the other six car rows as sequences.

```sh
build/dev/mcr_frontend_preview_states course extracted/asphalt-duell/datfile.dat OUT.565
python3 analysis/scripts/mcr_frontend_sequence.py --course-states OUT.565 FRAMES...
```

## Time Trial course sweep and generator seed

**Observed** 2026-11-29, headless Wine, runs `20261129T171119Z-114397` and
`20261129T172711Z-153780` (English, Time Trial).

- `<<` and `>>` select the **first** course of the adjacent league (native
  already did this).
- `rand` at `0x44fcb0` is `s = s * 214013 + 2531011` on the word at
  `0x470c4c`; only that routine reads or writes the word and it lies in
  zero-initialised memory, so the generator is never seeded (**static**).
  Seed 0 with stage then league gives courses 28, 8, 10, 5, 5, 13, 7, 17,
  which is exactly the eight presses of the earlier run; four presses of the
  new run gave the first four. Native now starts at 0 instead of the clock
  (navigation test). Sixteen other call sites of `rand` exist, in race and
  other code that native does not share, so the sequences part once the
  original runs one of them.
