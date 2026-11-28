---
title: "Time Trial ghost car"
summary: "Recording, session-only lifetime, playback and 50 percent drawing of the Time Trial ghost car on the pinned build, with isolated-runner observations and the native comparison."
category: evidence
status: current
tags:
  - frontend
  - time-trial
  - rendering
  - evidence
---

# Time Trial ghost car (FE-20)

Reference executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, English
(`/s:0`). Addresses below are VAs (image base `0x400000`). `[c+X]` is the race
coordinator, `[car+X]` the first car object (`c+0x234b8`).

## Observed in the original

Headless run `20261128T170305Z-2501319` (`run-mcr03-wine.sh --drive` plus the
QA shim in interactive mode, replaying the `lap_c0_finish_full.json` spans),
course 0, model 2, default anti-aliasing.

| Action | Observation |
| --- | --- |
| First race | No ghost was expected or looked for; finishes `00:26:96`, `Best time! Race again?`. |
| `Yes`, then no input | A translucent car with the player's model and paint leaves the grid, laps, returns, and stays visible and still where its recording ends. The player car does not move. |
| Screen and pre-HUD frames | Road markings show through the ghost; it has wheels and no ground shadow. At sim tick 0 it coincides with the player car. |
| Pause, `Start again` | The ghost drives again. |
| Pause, `Cancel race`, `Ok` on the same course | Record shown on the selector; the new race has no ghost. |
| HUD | The minimap crop with a ghost is pixel-identical to the crop without one at lap 0. |

Captures (ignored): `analysis/raw/qa-harness/frontend-ghost/`
(`original-ghost-screen.png`, `original-ghost-prehud-{000,060,120,3180}.png`,
`original-ghost-frozen-3600.png`, `original-noghost-prehud-180.png`,
`restart-prehud-060-120.png`, `reenter-prehud-060-120.png`,
`race2-ending-sheet.png`, `ghost-zoom-120.png`, `race1-telemetry.bin`). The
runner profile was restored to its pre-run bytes.

### Run with a destroyed car

Run `20261128T180224Z-2570919` with `ALLOW_FALSE_START=1`: throttle through the
start line before green (health below zero from race tick 41, restored at 478),
then a lap steered from telemetry feedback, `00:59:12`, `Yes`, no input.
Captures are under `analysis/raw/qa-harness/frontend-ghost/falsestart/`.

| Race 2 tick | Observation |
| --- | --- |
| 30 | The ghost creeps from the grid. |
| 60, 90 | No ghost. The two frames are pixel-identical: no explosion, debris, smoke or other effect. |
| 450 | Still no ghost. |
| 480, 510, 570 | The ghost reappears above the respawn point, falls and lands. No fade or blink was seen in these sampled frames. |

## Recovered from the instructions

### Lifetime and promotion (`FUN_00422290`)

- Entry clears the playback flag `[c+0x413ed]`, sets the record flag
  `[c+0x413ee]`, and zeroes the best session time (`[esp+0x1c]`).
- Two buffers inside the block at `[c+0x16c4]`: playback `[c+0x4142c]`,
  recording `[c+0x41430] = playback + 0x30d40`; size `[c+0x41434] = 0x30d40`
  (`0x4224ce..0x4224f4`). `FUN_0040e6a0` sets capacity `size >> 4 = 12500`
  records and resets the index.
- Promotion happens only when the finish box is answered with a button other
  than `0x590` (race again) and the session best is zero or the new total
  `[c+0x23fa0]` is strictly smaller (`0x4226e6..0x422734`). It copies the
  recording over the playback buffer and saves `[c+0x413fc] = [car+0xa58]`,
  the last record index. The stored profile record is not consulted: the first
  finished run of a session becomes the ghost even after `Too slow!`.
- `[c+0x413ed]` is set once any promotion has occurred (`0x422751..0x42275c`);
  recording restarts (`0x422763..0x422779`).
- Pause result `0x435` only clears `[c+0x413ef]` (`0x41fb6f`), which skips the
  finish box and promotion; the playback buffer is kept (**inferred** to be
  `Start again`, matching the observation).
- Returning from the routine ends the lifetime. The buffer is memory only; no
  file write of it was found. It is therefore not kept per course or per
  driver and cannot survive a game restart (**inferred**; restart not run).
  Championship and mode-2 entries clear both flags (`0x421f2f`, `0x422a28`).

### Recording (`FUN_0040e960`, called at `0x420bba`)

Called every simulation tick with the race tick `[c+0x16d4]` (reset at race
load, countdown included). Record index is `tick / 4`, so the rate is 30 Hz and
the last tick of each group of four wins. No write at index 12500 or beyond
(about 416 s); the index is still stored, so longer runs are unexamined.

| Offset | Contents (16-byte record) |
| --- | --- |
| `0,2,4` | s16 x, y, z: `trunc(1000 * (pos(+0x6f8) - vec(+0x748) * f32(+0x7dc)))` |
| `6` | s16 `1000 * (f32(+0xb70 anchor z) - +0x7b0)`; **inferred** height above ground |
| `8` | u8 `(+0x770 - pi/2) / (2 pi) * 255.9` (heading, **inferred**) |
| `9, 10` | u8 `+0x780`, `+0x788` over `2 pi`, times `255.9` (pitch, roll, **inferred**) |
| `11, 12` | u8 f32 `+0x778`, `+0x790` over `2 pi`, times 256 (wheel steer and spin, **inferred**) |
| `13, 14` | u8 `(f32(+0x7c0)+(+0x780))/2` and `(f32(+0x7c4)+(+0x788))/2`, scaled by `256/(2 pi)`; meaning **unverified** |
| `15` | u8 `+0x7b8` (**inferred** layer); `0xff` when `[car+0x795] == 0` (destroyed) |

### Playback (`FUN_0040e6c0`, called at `0x420f90`)

- Index `tick / 4`, clamped to `saved_index - 1`; the ghost then stays there.
- Position only is interpolated towards the next record with `(tick & 3) / 4`,
  when that record is valid. Angles are not interpolated.
- A record with byte 15 bit 7 set draws nothing.
- It appends one render-list item: the player car's current model pointer
  (`0x40e731`), layer-order word `+0x28 = 0xffff`, ghost byte `+0x2a = 1`.
  No physics object is created, so it cannot collide, make sound or damage.
  Output position `c+0x413f0` has no other direct reference.

### Drawing (`FUN_00423c50`, `FUN_004137a0`)

- The span mask is chosen by the record's layer byte like any car's (6 on
  layer 0, otherwise 4; `neg dl` at `0x4137b0`). The ghost byte only sets
  `+0x2d1`, which selects the resolve. The `+0x28 = 0xffff` word skips the
  item's second per-layer pass (`0x4242cd..0x4242d7`).
- With anti-aliasing on, the downsample is `FUN_00415020` for a ghost and
  `FUN_00414d00` otherwise. For horizontal mode (`+0x174 == 1`), per channel
  with masks `m` at `+0x1c/+0x1e/+0x20`, samples `A, B` and destination `D`
  (a zero sample is replaced by `D`; two zero samples leave `D`):

  `S = (((A & m) + (B & m)) >> 1) & m;  out = ((S + (D & m)) >> 1) & m`

- **Unverified:** the 2x2 path (`0x4151a5`); appearance with anti-aliasing off
  (the ghost byte is only read with anti-aliasing on, so it is **inferred** to
  be opaque); the exact depth-sort key against the player and scenery.

### Destroyed car and out of bounds

- Recording runs every tick. With `[car+0x795] == 0` only byte 15 is set to
  `0xff` (`0x40eb3d..0x40eb44`); the last tick of a group decides.
- Playback returns at once for such a record (`0x40e700..0x40e702`) and does
  not interpolate toward one. `FUN_0040e6c0` contains no call, so the ghost
  requests no explosion, sound, debris or smoke. It reappears at the first
  group whose last tick had the car alive again, at the recorded respawn pose.
- Leaving the mesh is not special: the fall is recorded as ordinary positions
  while the car is alive, and the destruction that follows uses the same flag.
  **Inferred** from the instructions; a ghost of an out-of-bounds lap was not
  captured. The destroyed-and-respawned case above was observed with a false
  start.

## Native implementation

- `mcr::simulation::GhostTrack` (`include/mcr/simulation/ghost_track.hpp`,
  test `ghost-track`): 16-byte semantics, 30 Hz, capacity, destroyed marker,
  position-only interpolation, clamp and the promotion rule. Bytes 13 and 14 are
  omitted; an index beyond the buffer is clamped.
- The frontend Time Trial session owns one track for a stay on the course. The
  race tick counts steps since the race load, countdown included. Standalone
  runs and replays have no ghost.
- `NativeRenderer::replace_race_ghost` draws the second car with
  `native_ghost_rgb565`, without shadow or span counting. It is drawn after the
  player only when lower on screen (**inferred** order).

## Differential comparison

`frontend-time-trial-ghost` and `frontend-time-trial-ghost-destruction` replay
the original runs' per-tick input masks (`ghost_c0_lap_inputs.json`,
`ghost_c0_false_start_inputs.json`) in the live frontend session. Native frames
at the same race ticks were compared with the original pre-HUD frames in
RGB565, 640x460, excluding the HUD boxes `(0,0)-(150,110)` and
`(440,0)-(640,75)`. Race tick = original sim tick + 360 in the first run and
equals it in the false-start run.

| Run, race tick | Differing pixels (of 294,400) | Of which at the ghost |
| --- | --- | --- |
| lap 360 (coincides with player) | 380 | 0 |
| lap 420 | 444 | 64 |
| lap 480 | 451 | 71 |
| lap 540 (ghost off screen) | 380 | 0 |
| lap 3540 | 24 | 24 |
| lap 3960 (ghost at rest) | 0 | 0 |
| false start 30 | 53 | 53 |
| false start 60, 90 (destroyed) | 0 | 0 |
| false start 450 | 380 | 0 |
| false start 480, 510, 570 | 445, 415, 422 | 65, 35, 42 |

The 380 pixels are at the starting lamps and present without a ghost. The
differing ghost pixels sampled at lap 420, 480 and 3540 are on the wheel hubs:
telemetry `+0x790` is 6.385 at race tick 420 where native `wheel_spin` is
3.991 (ratio 1.600, this model), a pre-existing difference in the native wheel
integration that this change does not alter. Positions matched at the sampled
ticks. Comparison image: ignored `analysis/raw/pr-evidence/ghost.png`
(original, native, difference; the HUD is absent from original pre-HUD frames).

`Start again` (the third attempt shows the same race-tick-480 frame as the
second) was checked natively. Discard on leaving follows from the track's
scope (one viewer run); the re-entered capture shows no separate ghost.

```sh
xvfb-run -a -s "-screen 0 640x480x24" python3 \
  analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-time-trial-ghost.json
```

## Not established

Loss of the ghost across a game restart and replacement by a faster session run
were not run in the original; sound was not traced at runtime; the meaning of
record bytes 13 and 14.
