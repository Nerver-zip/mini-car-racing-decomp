---
title: "Frontend Time Trial finish and dialog composition"
summary: "Post-finish run-out, race-again dialog, record update, return flow and pixel-verified widget composition on the pinned build."
category: evidence
status: current
tags:
  - frontend
  - time-trial
  - rendering
  - evidence
---

# Time Trial finish, "Race again?" box and widget composition

Reference executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
English (`/s:0`).

## Observed in the original

Runs used the QA shim with the `lap_c0_finish_full.json` inputs, course 0,
model 2, and scheduled screenshots and clicks on the isolated runner.

| Run | Action | Observation |
| --- | --- | --- |
| `20261127T151141Z-1193163` | none | Telemetry holds 3,468 simulated ticks although 9,000 were configured: the race stopped 240 ticks after the first finished tick (3228). By 215 s the frozen race shows `Best time! Race again?` with `Yes` and `No`; `No` is focused while the pointer is elsewhere. |
| `20261127T151725Z-1198218` | click `No` at 220 s | Course selector for course 0 with `Best Driver:` `Player` and `Best Time:` `00:26:91`. |
| `20261127T152224Z-1203294` | click `Yes` at 228 s | A new countdown starts with full health; the HUD best time reads `00:26:91`. Under the dialog the HUD still showed `00:00:00`. |

`00:26:91` equals 3,230 race ticks × 100 / 120.

## Recovered from the instructions

- `FUN_00421320` region: `[coord+0x41014]` counts down once per update after the
  finish (`0x42151f..0x42152e`) and ends the race loop at zero. `FUN_0041efe0`
  loads it with `0x258` when `[coord+0x16d8] == 1` and otherwise `0xf0`
  (`0x41f04d..0x41f06b`).
- `FUN_00422290`, `0x42250e..0x4226eb`: after the loop returns, the driver's
  total ticks (`[coord+0x23fa0]`) are compared with the course record. The
  record is replaced when the time is smaller or no positive record exists
  (`0x422556..0x4225a4`); string id `0x7f` (`Best time!`) or `0x81`
  (`Too slow!`) is shown through dialog template `0xD1`. Result `0x590` (the
  template's `No` control) leaves the routine with zero; the other button
  restarts the race.

The profile layout written by the record branch is not reconstructed.

## Widget composition

Dialog geometry comes from the `RT_DIALOG` resources; templates are pixel
layouts, and templates smaller than 640x480 are centred. Composition of the
finish box over the deterministic QA frame for tick 3467 reproduced all
370×204 pixels of the original capture (zero RGB565 differences) with:

1. tint of the covered pixels: R >> 2, G >> 3, B >> 1 on the RGB565 channels;
2. the 5-pixel frame from DAT 114;
3. a black panel one pixel larger than the question control on both axes;
4. system font 8 text at `left + (width - textwidth) / 2 - 2`,
   `top + (height - 18) / 2`, with a black copy at +2,+2;
5. 112×23 button art, DAT 111, or DAT 113 for the focused button.

The same rules reproduce the `Pause` frame and buttons (template `0x8F`,
initial focus `Ok`) and every label on the course selector (template `0x7A`).
DAT 148 already contains that screen's title bar, label plates and value boxes.

Button stretching (`0x445a6b..0x445afe`) computes the source column as
`5 + trunc(double(i) / (width - 10) * 102.0)`. Only IEEE double precision
repeats the columns observed in the original at width 112 (i = 31 and 62).

## Native comparison

`frontend-time-trial-finish.json` drives the live frontend session with the
same inputs (offset by the 360-tick countdown, `MCR_QA_INPUT_SCRIPT`, QA only):
best time, `Yes`, too slow on the identical second lap, `No`, course selector.

| Capture pair | RGB565 pixels equal |
| --- | --- |
| Finish box region 370×204 | 75,402 / 75,480 |
| Finish full frame | 303,840 / 307,200 |
| Course selector with record | 303,431 / 307,200 |

```sh
xvfb-run -a -s "-screen 0 640x480x24" python3 \
  analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-time-trial-finish.json
```

## Consecutive sessions (native only)

Scenario `frontend-time-trial-cycles` runs nine races in one process: course 0
twice (Escape, `Cancel race`), course 5, course 0 to the finish, course 5,
course 0, course 10, course 0. Each returns to the course selector with the
same course and car. The saved file holds a record for course 0 only. Race
frames at ticks 30 and 480 are byte-identical between the two first course 0
sessions, between the two course 5 sessions, and between the two course 0
sessions after the record. The course 0 frames before and after the record
differ only in 395 pixels of the best-time digits (box 534,20..594,39). This
shows no leakage in what those frames draw; it is not a comparison with the
original, does not cover audio, and finishes only course 0.

## Not established

Dialog sounds (see [audio](FRONTEND-AUDIO.md); input inside the box is in
[race boxes](FRONTEND-RACE-BOXES.md)), record
persistence across restarts, the original pointer in native captures, and the
`[coord+0x16d8] == 1` mode that uses the longer run-out.
