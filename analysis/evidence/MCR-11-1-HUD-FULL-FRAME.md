---
title: "MCR-11.1 Full-Frame Time Trial HUD Reconstruction"
summary: "Post-HUD 640x480 original frame capture, the recovered Time Trial HUD layout and dataflow, corrected HUD sprite/minimap decoding, status strip and health bar, countdown lamp stages, and the native full-frame comparison."
category: evidence
status: current
tags:
  - mcr-11.1
  - time-trial
  - hud
  - minimap
  - status-bar
  - qa-harness
---

# MCR-11.1 full-frame Time Trial HUD

Reference executable: `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
All addresses are VAs from `objdump -d -M intel`. Raw captures are retained
under the ignored `analysis/raw/qa-harness/`.

## 1. Post-HUD original capture (new)

The QA shim already captured the pre-HUD scene at the scene unlock call
`0x4218c8`. The HUD is composed by `FUN_0043c390`, which locks the full
back buffer (640x480) with `FUN_00441470` at `0x43c3e1`, draws the HUD and
unlocks it with `FUN_00441680` at `0x43d45e`.

`analysis/qa_harness/shim/dinput_qa_shim.c` adds a fail-closed hook at
`0x0043d45e` (`hud_unlk`) that writes the complete 640x480 RGB565 back buffer
to `C:\qa-io\frames_full\frame_full_NNNNNN.ppm` before the unlock. Dimensions
come from the DirectDraw manager (`+0x358` width, `+0x35c` height); the
observed pitch is 1280 bytes for the 640-pixel 16-bit buffer, so
`stride_words == width`. The hook count is now 17 and every site still passes
the exact `e8 <rel32>` target check before patching.

`analysis/scripts/mcr_qa_harness.py capture-original` exports the new frames
to `<out>/frames_full/*.png` and lists them in `manifest.json`
(`frames_full_png`, `frames_full_dir`). The pre-HUD frames and all telemetry/
replay formats are unchanged.

Reproduction:

```sh
python3 analysis/scripts/mcr_qa_harness.py capture-original \
  --scenario analysis/qa_harness/scenarios/hud_valid_start_full.json \
  --iso /mnt/asphalt --out-dir analysis/raw/qa-harness/hud-valid-start
```

## 2. HUD layout (measured on the full frames)

The 3D viewport is 640x460 (`FUN_0041ed10`: rect `(0,0)-(0x27f,0x1cb)`); rows
460..479 are the status area of the 640x480 presentation. Observed elements:

| Element | Resource | Size | Position |
| --- | --- | --- | --- |
| `LAP` label | DAT 218 | 31 x 17 | (9, 1) |
| lap number | DAT 198..207 (big digits) | 20-29 x 36-38 | (40, 1) |
| minimap | course payload, 155 x 155 coverage | 1:1 | (0, 0) |
| vehicle marker | six-shade yellow-green diamond | ~6 x 5 | fitted world transform |
| `BZ:` label | DAT 252 | 21 x 15 | (480, 20) |
| best time | DAT 208..217 (small digits) | 10-15 x 17-19 | x 500, y 20 |
| running time | DAT 208..217 | as above | x 500, y 40 |
| timer colon | DAT 223 | 8 x 13 | digit advance 13, colon 8 |
| status strip | procedural 640 x 20 gradient | - | y 460..479 |
| health slot | bevel + quantised fill | 50 x 6 fill | x 161..210, y 462..467 |

The digits and labels are **not** scaled: 198 is 25 px wide and appears at
x 41..63; 218 is 31 px wide and appears at x 10..38. The earlier layout
(placeholder 5x7 font, minimap at (15,15) scaled 108x122, status bar inside the
460-row raster) is replaced.

## 3. HUD sprite format correction

The race-HUD run-coded sprites use the header `{rows + 1, width, X, rows + 1
row offsets}`; the pixel height is `word0 - 1`. Evidence:

- the prepared runtime struct for DAT 198 at `coord+0x4107c+0x22c` stores the
  header words as `{38, 25}` and the row table has 38 entries; the original
  frame shows a 25 x 37 glyph;
- DAT 218 (`LAP`) is `{18, 31}` and appears as a 31 x 17 glyph;
- DAT 252 (`BZ:`) is `{16, 21}` and appears as 21 x 15.

`formats::decode_hud_sprite` previously swapped these (38 x 25, 18 x 31).
`tests/hud_sprite_test.cpp` now asserts the recovered dimensions.

## 4. Minimap

The course minimap slice uses the same run coding: `(x, v)` with
`v = alpha << 5 | (run - 1)`, coverage `8 - alpha`, run starting at `x`.
Decoding it as a raw per-pixel mask produced a one-pixel skeleton; the
original outline is a ~6 px anti-aliased stroke. The mask is drawn 1:1 at
(0, 0); its ink bounding box (36,55)-(118,99) matches the frame. The vehicle
marker uses the existing fitted transform
`course_minimap_position(x, y, minimap_scale)` (45 degree rotation, scale
5.1667, origin 75.5,75.5) placed with its top-left at the transform result;
the start of course 0 maps to (66.8, 84.0) and the observed marker ink starts
at (66,84).

## 5. Timers, laps and best time

- Running time: `car+0xae8` (`total_ticks`) converted to centiseconds with
  `ticks * 100 / 120` (the original `0x421`-side counter is zeroed while the
  countdown stage is <= 2, `0x421117`). The HUD draws it with
  `FUN_0043e270` (`0x43c547..0x43c596`).
- Lap number: the HUD indexes the big-digit table with `laps_started`
  (`0x43c48c..0x43c4df`) and the table base is `+0x230` while digit 0 lives at
  `+0x22c`; the displayed value is therefore `laps_started + 1` (0 before the
  start line, 1 after the crossing).
- Best time: `FUN_0043c2c0`/`FUN_0043bc50` read a profile table through
  `FUN_0044ed30`, index `(v / 10 + 0x20) * 5 + v % 10`, reject negative
  entries, and store `entry * 100 / 120` in `hud+0x368`. The profile
  `AsphaltDuell.ini` (0x1a54 bytes, footer 2 at 0x1a50) holds the tick table
  at offset 0; course 0 maps to entry 4 -> index 164 -> 4770 ticks = 39.75 s.
  The native viewer takes this value through `--best-time-centis`; no new
  persistence mechanism was invented.
- False start: the session applies 1,000,000 damage once the start-line flag
  is set while stage <= 2; the HUD running time stays 0 during the countdown
  and after the crossing until green (verified on `false_start_full`).

## 6. Status strip and health bar

The strip is a deterministic two-dimensional gradient (light top-left to dark
bottom-right) with a fixed dither phase; it is pixel-identical across runs.
`hud_draw_status_strip` reproduces it from 20 x 8 block means fitted from the
original frames and bilinear interpolation, then RGB565 conversion. The
dither phase is a bounded residual (D-11).

The health slot and fill were measured on the course-30 damage sequence
(`lava_damage_full`, health 80 -> 60 -> 40 -> 20):

| health | fill width | fill colour |
| --- | --- | --- |
| 80/80 | 50 px | `#00ff00` |
| 78/80 | 50 px | `#00ff00` |
| 60/80 | 40 px | `#84ff18` |
| 40/80 | 25 px | `#f7ff21` |
| 20/80 | 10 px | `#ff4518` |
| < 0 | 0 (black slot) | black |

The widths equal `round-half-to-even(health * 10 / max_health) * 5`; the
colour table interpolates the four sampled colours. The bevel is dark on the
top/left (row 461, column 160) and light on the bottom/right (row 468, column
211). The earlier fixed `health / max_health * 50` green formula was wrong in
both width quantisation and colour.

## 7. Countdown lamps

`FUN_00420fb0` advances stage 0..5 at coordinator ticks > {120, 240, 360, 480,
1200}; `FUN_00421170` returns the lamp set for a stage: stage 1 red, stage 2
red + yellow, stage >= 3 green. The valid-start full frames show the gantry
display as:

- stage 1 (`frame_full_000120.png`): four red lamps at the payload's red
  points, one row;
- stage 2 (`frame_full_000240.png`): the same red row plus a second row at the
  yellow points, also drawn in the red shade (eight red discs);
- stage 3 (`frame_full_000359.png`): red rows off, green lamps at the green
  points (the lower row), on top of the static green scenery discs.

`course.payload` provides four light columns, each with red/yellow/green
points at different heights. The native overlay now draws red at the red
points for stage 1, red at the red + yellow points for stage 2, and green at
the green points for stage >= 3, using the HUD constructor palette
(`0xff2020`, `0x60ff60`). The lamp discs are still flat circles; the original
art shades and antialiases them.

## 8. Full-frame differential comparison

`analysis/scripts/compare_mcr111_hud_frames.py` renders the native viewer with
`--size 640 480 --time-trial --best-time-centis` from the retained original
replay (exact-tick trimmed replays via
`analysis/qa_harness/native_adapter.run_native_replay`), writes triptychs and
computes region metrics. Example (course 0, model 2, variant 8, valid-start
run `hud-valid-start`):

```sh
python3 analysis/scripts/compare_mcr111_hud_frames.py \
  --original-run analysis/raw/qa-harness/hud-valid-start \
  --out-dir /tmp/opencode/hud-valid-compare
```

Metrics are reported for the full frame, HUD top-left, minimap, times, status
strip, health slot and a HUD-free background region. The background region is
the alignment control: on a valid-start replay it stays near-exact, so HUD
residuals are not confused with camera differences.

Valid-start run `hud-valid-start` (course 0, model 2, variant 8; 11 full
frames, native tick = original tick + 1, 640x480):

| tick | full MAE | HUD top-left MAE | strip MAE | background MAE |
| --- | --- | --- | --- | --- |
| 0 | 0.964 | 4.359 | 2.824 | 0.120 |
| 120 | 1.031 | 4.359 | 2.824 | 0.202 |
| 240 | 1.095 | 4.359 | 2.824 | 0.341 |
| 359 | 1.034 | 4.359 | 2.824 | 0.338 |
| 400 | 1.037 | 3.927 | 2.824 | 0.374 |

HUD sub-region MAE (same run): lap 9.87, minimap 8.26, times 11.13, health
slot 3.06. These include the differing scene behind the transparent HUD;
the low background control shows the HUD glyph edges and the strip dither
dominate the residual factors.

The health fill was isolated with `MCR_DEBUG_FORCE_HEALTH` on a native
valid-start capture and compared with the original course-30 damage frames.
The interior (161..210 x 462..467) matches:

| health | original frame | interior MAE | exact |
| --- | --- | --- | --- |
| 60/80 | 943 | 0.27 | 20% |
| 40/80 | 1203 | 0.00 | 100% |
| 20/80 | 1396 | 0.07 | 80% |
| destroyed | false start 40 | 0.00 | 100% |

The destroyed false-start bar (health = -999920) is black and pixel-identical
to the original.

## 9. Residuals and open items

- Status-strip dither phase: mean channel error ~1 RGB565 unit, ~26% exact
  pixels (D-11).
- Health-bar colour levels between the four sampled levels are interpolated;
  the exact original ramp table is not located (D-12).
- Minimap edge coverage and the marker geometry are fitted; the marker's
  heading dependence is not yet verified.
- Hidden-vehicle arrow: the condition (body centre inside a hidden visibility
  run) and the yellow chevron geometry are implemented; the shape is fitted to
  the owner's course-10 bridge screenshot and is not yet frame-verified.
- Destruction rendering: the existing 2D explosion overlay remains an
  approximation; the replay path still integrates past death, so
  post-destruction scene comparisons are not valid.
