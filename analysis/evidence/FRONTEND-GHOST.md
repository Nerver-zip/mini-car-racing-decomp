---
title: "Time Trial ghost car"
summary: "Recording, session-only lifetime, playback and 50 percent drawing of the Time Trial ghost car on the pinned build, with isolated-runner observations and a native plan."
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
coordinator, `[car+X]` the first car object (`c+0x234b8`). Nothing is
implemented natively yet.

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

- The ghost byte selects span mask 4 instead of 6 at `+0x2a4` and sets `+0x2d1`.
  The `+0x28 = 0xffff` word skips the item's second per-layer pass
  (`0x4242cd..0x4242d7`).
- With anti-aliasing on, the downsample is `FUN_00415020` for a ghost and
  `FUN_00414d00` otherwise. For horizontal mode (`+0x174 == 1`), per channel
  with masks `m` at `+0x1c/+0x1e/+0x20`, samples `A, B` and destination `D`
  (a zero sample is replaced by `D`; two zero samples leave `D`):

  `S = (((A & m) + (B & m)) >> 1) & m;  out = ((S + (D & m)) >> 1) & m`

- **Unverified:** pixel check of that formula; the 2x2 path (`0x4151a5`);
  appearance with anti-aliasing off (no ghost blend was found on that path);
  meaning of the mask-4 difference; depth sort against the player and scenery
  (the item shares the car list, so it is **inferred** to sort like a car).

## Native starting point and plan

Existing: `run_native_race_viewer` lives for one stay on the course (finish
`Yes` and pause `Start again` call `reset_active_session` in
`src/app/native_original_drive_loop.cpp`; cancel and `No` return), which is the
original ghost lifetime. `on_step`, `on_finish`, `on_pause` and
`update_original_scene` are in `src/app/native_race_viewer.cpp`. The renderer
holds a single race projection, ground shadow and visibility mask, and has no
ghost blend.

1. Portable `mcr::simulation` ghost track (`include/mcr/simulation/ghost_track.hpp`):
   quantized 16-byte records, `tick / 4` last write wins, capacity, destroyed
   marker, clamp and interpolation, promotion rule. Unit tests.
2. Frontend Time Trial only: record each step; promote on finish `Yes`
   (first run or strictly faster, independent of the profile record); keep on
   `Start again`; discard on leaving. Verify that native `state.tick` matches
   `[c+0x16d4]` including the countdown.
3. Renderer: a second car projection (same model and paint, record angles,
   including the unamplified steer byte) drawn with the blend above, layer
   occlusion mask, no shadow, smoke, skid marks, sound, arrow or minimap;
   order it against the player car by the same queue key.
4. Differential check: two-lap native run against the captured race-2 frames at
   ticks 60, 120, 3180 and 3600; then update `docs/FUNCTION_MAP.md`,
   `manual_review.json`, the audit, `docs/FRONTEND-GAPS.md` and `docs/INDEX.md`
   (this note is not yet indexed).
