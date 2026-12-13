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
| `LAP` label | DAT 218 | 31 x 17 | (9, 0) |
| lap number | DAT 198..207 (big digits) | 20-29 x 36-38 | (40, 0) |
| minimap | course payload, 155 x 155 coverage | 1:1 | (0, -1) |
| vehicle marker | seven-shade yellow-green diamond | 5 x 5 (21 px) | `(floor(x)+1, floor(y))` |
| `BT:` label | DAT 242 (English block) | 21 x 15 | (480, 19) |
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

**Corrected 2026-11-29** (frontend closing pass): the height is `word0` and the
last row ends with the resource; the reading below dropped that row
([race boxes](FRONTEND-RACE-BOXES.md#phase-matched-pause-pixels)).

The race-HUD run-coded sprites use the header `{rows + 1, width, X, rows + 1
row offsets}`; the pixel height is `word0 - 1`. Evidence:

- the prepared runtime struct for DAT 198 at `coord+0x4107c+0x22c` stores the
  header words as `{38, 25}` and the row table has 38 entries; the original
  frame shows a 25 x 37 glyph;
- DAT 218 (`LAP`) is `{18, 31}` and appears as a 31 x 17 glyph;
- DAT 242 (`BT:`) is `{16, 21}` and appears as 21 x 15; DAT 252 (`BZ:`) is the
  German counterpart with the same dimensions. The original frame at tick 0
  draws `BT:`, so the English resource block is active.

`formats::decode_hud_sprite` previously swapped these (38 x 25, 18 x 31).
`tests/formats/hud_sprite_test.cpp` now asserts the recovered dimensions.

## 4. Minimap

The course minimap slice uses the same run coding: `(x, v)` with
`v = alpha << 5 | (run - 1)`, coverage `8 - alpha`, run starting at `x`.
Decoding it as a raw per-pixel mask produced a one-pixel skeleton; the
original outline is a ~6 px anti-aliased stroke. The mask is drawn 1:1 at
(0, -1): a coverage-masked comparison (mask PGM from
`MCR_DEBUG_MINIMAP_MASK`) gives ink MAE 2.94 at dy=-1 versus 32.43 at dy=0,
and the white-mask IoU is 0.972 at one row up versus 0.741 aligned. The
previous (0,0) anchor put the whole outline one row low; correcting it drops
the minimap-region MAE 6.787 -> 0.174, the top-left region 2.634 -> 0.283 and
the valid-start full-frame MAE 0.461..0.526 -> 0.177..0.242. The mask's first
row is transparent, so the clipped row loses no ink. The vehicle
marker uses the existing fitted transform
`course_minimap_position(x, y, minimap_scale)` (45 degree rotation, scale
5.1667, origin 75.5,75.5) with the measured anchor `(floor(x) + 1,
floor(y))`. The marker is an exact 21-pixel, 5x5 sprite extracted from the
original frames and its ink is pixel-identical to the native blitter at the
course-0 start and finish (same 21 shade codes and bbox). Sampling seven
frames with yaw 0.78..3.03 shows the identical pattern, so the marker is
heading-independent; the earlier apparent rotation was the fitted-transform
anchor, not a rotating sprite. The shade ladder is
`(222,223,24) (189,190,24) (156,158,16) (123,125,16) (90,93,8) (57,60,8)
(24,28,0)`; the previous native pattern was one column too wide and rendered
the darkest shade with the 0x39 default. Minimap-region MAE improved to 0.174
(start) and 0.120 (finish) after the mask anchor and marker corrections,
including the scene behind the transparent HUD.

## 5. Timers, laps and best time

- Running time: `car+0xae8` (`total_ticks`) converted to centiseconds with
  `ticks * 100 / 120` (the original `0x421`-side counter is zeroed while the
  countdown stage is <= 2, `0x421117`). The HUD draws it with
  `FUN_0043e270` (`0x43c547..0x43c596`). The timer colon (DAT 223, 8x13) is
  vertically centred in the 19-px digit row: the original frames draw it three
  pixels below the digit top. Correcting the colon offset drops the
  times-region MAE 2.92 -> 0.37 while the digit pens are already exact
  (per-digit MAE 0.07..0.13). The DAT 223 bottom dot is one row shorter than
  the original at the best-time colon; the residual is bounded by the
  times-region MAE above. A coverage-masked check of the lap glyphs gives
  LAP-label MAE 0.06 and big-digit-0 MAE 0.05, so the remaining lap-region
  MAE (1.14) is the scene behind the transparent HUD, not the glyphs.
- Lap number: the HUD indexes the big-digit table with `laps_started`
  (`0x43c48c..0x43c4df`) and the table base is `+0x230` while digit 0 lives at
  `+0x22c`; the displayed value is therefore `laps_started + 1` (0 before the
  start line, 1 after the crossing). The renderer clamps the raw value to the
  session lap target minus one before indexing (`0x43c4a1..0x43c4bd`:
  `cmp laps_started,+0xac8; jl; lea ecx,[eax-1]`), which is exactly the native
  `clamp(laps_started + 1, 0, laps)`; a one-lap finish therefore keeps `LAP 1`.
  The lap-c0 finish capture confirms this against the original frames.
- Best time: `FUN_0043c2c0`/`FUN_0043bc50` read a profile table through
  `FUN_0044ed30`, index `(v / 10 + 0x20) * 5 + v % 10`, reject negative
  entries, and store `entry * 100 / 120` in `hud+0x368`. The profile
  `AsphaltDuell.ini` (0x1a54 bytes, footer 2 at 0x1a50) holds its 200-entry
  signed tick table at `+0x10`: `FUN_0044ed30` returns `DAT_0046f208`, i.e.
  buffer base `DAT_0046f1f8 + 0x10`. Course `N` (0..34) maps to selector
  `10*(N/5) + N%5` and tick index `160+N`; course 0/A1 therefore uses entry
  160 -> 4770 ticks = 39.75 s. The retained `hud-valid-start` `hud_dump.txt`
  confirms `hud+0x36c = 0` and `hud+0x368 = 0xF87 = 3975`; the earlier
  "entry 4 / index 164" reading was the same bytes interpreted at offset 0
  instead of +0x10. The native viewer takes this value through `--profile`
  (or an explicit `--best-time-centis`); no new persistence mechanism was
  invented. The native `--profile` path was verified end-to-end: a 640x480
  frame rendered from the retained A1 replay with the local profile is
  byte-identical to the same frame rendered with `--best-time-centis 3975`.
- False start: the session applies 1,000,000 damage once the start-line flag
  is set while stage <= 2; the HUD running time stays 0 during the countdown
  and after the crossing until green (verified on `false_start_full`).

## 6. Status strip and health bar

**Superseded 2026-11-30:** the strip is DAT 227 and the fill frames are DAT
228, both decoded ([car graphics](FRONTEND-CAR-GRAPHICS.md#remaining-time-trial-pixels-recovered-2026-11-30)).
The fitted gradient, colour table and bevel described below were removed.

The strip is a deterministic two-dimensional gradient (light top-left to dark
bottom-right) with a fixed dither phase; it is pixel-identical across runs.
`hud_draw_status_strip` reproduces it from a 20 x 160 block-mean table (4-px
blocks; health-slot columns filled from adjacent strip pixels) and bilinear
interpolation, then RGB565 conversion. The strip MAE on the valid-start frames
is 0.953 (down from 1.208 with the 20 x 80 table and 2.824 with the 20 x 8
table; 55.7% exact); the remaining per-pixel dither phase is a bounded
residual (D-11). A periodic residual model over 4x4 / 8x8 / 16x16 cells
explains only 0.0 / 0.3 / 1.6% of the residual variance, so the dither is
per-pixel rather than a compact ordered matrix; the block-mean fit is the
practical approximation without embedding the captured per-pixel pattern.

The health slot and fill were measured on the course-30 damage sequence
(`lava_damage_full`, health 80 -> 60 -> 40 -> 20):

| health | fill width | fill colour |
| --- | --- | --- |
| 80/80 | 50 px | `#00ff00` |
| 78/80 | 50 px | `#00ff00` |
| 70/80 | 45 px | `#4aff18` (course-4 fatal-landing frame, tick 2780) |
| 60/80 | 40 px | `#84ff18` |
| 58/80 | 35 px | `(214,255,16)` (course-0 finish frame; sim tick 3300) |
| 40/80 | 25 px | `#f7ff21` |
| 20/80 | 10 px | `#ff4518` |
| < 0 | 0 (black slot) | black |

The widths equal `5 * frame`, with
`frame = trunc((max(health, 0) - 1) * 11 / max_health)`. **Observed** in the
instructions of `FUN_0043dc50` (executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`): health
`+0x908` is clamped at 0 and cached (`0x43de6d..0x43de8e`), then
`0x43e0d4..0x43e129` subtracts 1.0 (`0x45c394`), divides by `+0x904`,
multiplies by 11.0 (`0x45d7f8`), truncates and passes the result as the sprite
frame. All seven rows above agree, and the course-0 pause at 75/80 shows a full
bar. An earlier fit, `round-half-to-even(health * 10 / max_health)`, differed at
values such as 75/80. The colour table is pinned at the sampled levels (10, 9,
8, 7, 5, 2) and interpolated between them. Full-frame capture ticks are the
telemetry `sim_tick_index`, not `game_tick`; aligning the lava-damage frames
this way reproduces 80 -> 50, 60 -> 40, 40 -> 25, 20 -> 10 exactly. The bevel is dark on the
top/left (row 461, column 160) and light on the bottom/right (row 468, column
211). The earlier fixed `health / max_health * 50` green formula was wrong in
both width quantisation and colour.

## 7. Countdown lamps

**Superseded 2026-11-30:** the lamps are the two-frame `BM15` bank of DAT 357
([car graphics](FRONTEND-CAR-GRAPHICS.md#remaining-time-trial-pixels-recovered-2026-11-30));
the fitted ring discs were removed. The blink in section 9 follows the race
tick, not the crossing (same note).

`FUN_00420fb0` advances stage 0..5 at coordinator ticks > {120, 240, 360, 480,
1200}; `FUN_00421170` returns the lamp set for a stage: stage 1 red, stage 2
red + yellow, stage >= 3 green. The valid-start full frames show the gantry
display as:

- stage 1 (`frame_full_000120.png`): four red lamps at the payload's red
  points, one row;
- stage 2 (`frame_full_000240.png`): the same red row plus a second row at the
  yellow points, also drawn in the red shade (eight red discs);
- stage 3 (`frame_full_000359.png`): red rows off, green lamps at the green
  points (the lower row), on top of the static green scenery discs;
- stage 4 (stationary tick 1190): the green lamps remain on (181 green /
  34 red px; native 208 / 33, background MAE 0.225), so stage 4 keeps the
  stage-3 lamp set. The false-start frame 480 matches the native with
  lamp-region MAE 0.082 despite the camera shift.
- countdown end: the telemetry stage goes to `-1` at tick 1199 (there is no
  stage 5); the lamps turn off. Original and native red/green counts are
  identical (45 / 16) at ticks 1199 and 1200, with background MAE 0.120.
  `lamps_for_stage(-1) == 0`, matching the original.

`course.payload` provides four light columns, each with red/yellow/green
points at different heights. The native overlay draws red at the red points
for stage 1, red at the red + yellow points for stage 2, and green at the
green points for stage >= 3. The original lamps are 11x11 shaded discs with a
bright core, a saturated mid ring and a dark bezel. The measured radial means
(four stage-1 red lamps in frame 120, four stage-3 green lamps in frame 359)
are:

| radius | red | green |
| --- | --- | --- |
| 0 | (255,170,181) | (202,235,198) |
| 1 | (255,165,170) | (196,235,190) |
| 2 | (255,149,152) | (178,235,170) |
| 3 | (255,107,115) | (146,228,137) |
| 4 | (199,38,38) | (102,187,81) |
| 5 | (62,8,5) | (55,131,37) |

The native draws a radius-5 disc from this table. On the changed lamp
footprint (364 red / 349 green pixels) the previous radius-4 linear fit
measures 38.88 red / 35.23 green MAE; the ring fit measures 25.26 / 25.76
(`analysis/scripts/measure_mcr111_lamps.py`). The scene/background region at
the lamp ticks also improves (tick 120: 0.177 -> 0.160; tick 240: 0.278 ->
0.231; tick 359: 0.251 -> 0.225). The earlier 12.41 -> 8.758 / 0.482 / 1.131
numbers used a different region definition; the footprint metric above is the
reproducible one. The residual is the exact lamp sprite art and sub-pixel
highlight placement, not the radial profile.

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
| 0 | 0.177 | 0.283 | 0.953 | 0.120 |
| 120 | 0.210 | 0.283 | 0.953 | 0.161 |
| 240 | 0.242 | 0.283 | 0.953 | 0.230 |
| 359 | 0.211 | 0.283 | 0.953 | 0.225 |
| 400 | 0.225 | 0.322 | 0.953 | 0.261 |

HUD sub-region MAE (same run): lap 1.14, minimap 0.17, times 0.37, health
slot 1.249. The lap label/digit are anchored at y=0 and the English `BT:`
label at y=19 (its first ink row is row 1); the earlier y=1/20 placement put
them one pixel low. The `BT:` label also replaced the German `BZ:` (DAT 252)
that the viewer had loaded. These include the differing scene behind the transparent HUD;
the low background control shows the remaining glyph-edge rounding and strip
dither dominate the residual factors.

The sprite-edge blend was fitted from the original timer pixels against the
pre-HUD background: coverage 8 is a solid fill, while coverage 1..7 use source
weight `(8 - coverage)/8` (effective 0.80/0.71/0.59/0.45/0.33/0.23/0.10 for
coverage 1..7). The earlier `coverage/8` formula made the antialiased edges
too faint; correcting it dropped the full-frame MAE from 0.90..0.99 to
0.63..0.72 and the times region from 11.13 to 3.93. The minimap mask uses the
same run-coded coverage, so the same correction was applied there (minimap MAE
8.26 -> 6.89, full valid-start 0.63..0.72 -> 0.59..0.68).

Course-10 bridge round trip (native visibility-run window ticks; original
full frames captured at 509..4109):

| tick | full MAE | HUD MAE | strip MAE | background MAE |
| --- | --- | --- | --- | --- |
| 509 | 0.250 | 0.482 | 0.953 | 0.256 |
| 1079 | 0.244 | 0.405 | 0.953 | 0.237 |
| 2099 | 0.227 | 0.496 | 0.960 | 0.196 |
| 3059 | 0.192 | 0.315 | 0.959 | 0.183 |
| 4109 | 0.220 | 0.395 | 0.959 | 0.254 |

The retained bridge replay starts at green (stage 3) and its running time
counts from tick 0. Pass `--start-stage 3` to the comparison script so the HUD
shadow session starts green: both frames then show the same running time
(`00:25:50` at tick 3059); the best-time field is `00:00:00` in both. The HUD
MAE 0.32..0.50 is the digit-edge residual, not a value mismatch. The background
control stays at 0.18..0.26, so the camera and scene at the bridge underpasses
are near-exact. The strict full-body arrow condition draws no chevron at these
ticks, matching the original frames: for example at tick 3059/3060 the
bright-yellow pixel set is identical in both frames (69 pixels, bbox
(314,216)-(347,226)).

Lap-c0 finish run (course 0, one lap; lap completion at original tick 3228;
native tick = original tick + 1):

| tick | full MAE | HUD MAE | strip MAE | background MAE |
| --- | --- | --- | --- | --- |
| 3300 | 0.251 | 0.300 | 0.953 | 0.165 |
| 3400 | 0.251 | 0.373 | 0.953 | 0.149 |
| 3440 | 0.248 | 0.368 | 0.953 | 0.147 |
| 3465 | 0.249 | 0.368 | 0.953 | 0.147 |

With `--start-stage 3` both frames show `LAP 1`, best `00:39:75` and the frozen
running time `00:26:91`; the lap display is the clamped `laps_started + 1`
described in section 5. The native digit edges remain the main HUD residual.

Course-4 ramp/booster jump (green-start; full frames at takeoff, apex and
landing):

| tick | full MAE | HUD MAE | strip MAE | background MAE |
| --- | --- | --- | --- | --- |
| 700 | 0.186 | 0.304 | 0.953 | 0.085 |
| 725 | 0.205 | 0.352 | 0.953 | 0.237 |
| 745 | 0.757 | 0.410 | 0.953 | 1.485 |
| 795 (apex) | 0.514 | 0.318 | 0.953 | 1.033 |
| 850 | 0.314 | 0.317 | 0.953 | 0.291 |
| 889 (landing) | 0.271 | 0.275 | 0.953 | 0.174 |
| 950 | 0.195 | 0.296 | 0.953 | 0.119 |
| 1100 | 0.171 | 0.231 | 0.960 | 0.089 |

The apex and landing frames match the original scene/camera (background
1.033/0.174); the remaining apex residual is the airborne body/shadow pose
(D-10), not the HUD.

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

## 9. False-start event banner

The English race-event sprite block is DAT 233..242 (the German block is
243..252; 240 is `False Start!`, 128 x 23, and 250 is the German counterpart).
The original draws DAT 240 at (256, 40) in pure `#ff0000` over the scene; the
non-zero coverage texels blend with the background, so the glyph edges are
antialiased while the interior is exactly red.

The banner is not tied to `last_hud_event`: `FUN_0040d380` overwrites that
field with 7 on the destroyed pass, while the message keeps blinking until the
post-green respawn. A targeted 6-tick full-frame capture
(`analysis/raw/qa-harness/false-start-banner`, crossing at tick 35) measured:

| tick | banner |
| --- | --- |
| 36..60 | off |
| 66..114 | on |
| 120..180 | off |
| 186..234 | on |
| 240..300 | off |
| 306..354 | on |
| 360..420 | off |
| 426..474 | on |
| 480..519 | off (health restored at 478) |

The windows fit a 120-tick period with a 59-tick on window beginning 26 ticks
after the crossing (`false_start_banner_visible_for` in
`include/mcr/render/time_trial_hud.hpp`). The 1-tick onset between ticks 60 and
64 (the dense capture has frames at 60 and 64 only) is bounded by the 6-tick
phase; the implemented model places it at 61. Native/original agreement at
tick 64 (destruction-dense): banner red-mask IoU 0.902, whole-region pixel
agreement 0.973, bounding boxes (240,30)-(382,69) vs (240,30)-(383,69).

`TimeTrialSession` now keeps `false_start` / `false_start_ticks` from the
crossing (0x4210c3 branch) until the respawn (0x40ada4 path), because the
destroyed handler does not clear the penalty state.

## 10. Destruction mechanism and lifecycle

Call path (canonical executable):

- `0x420512`: when `FUN_0040c840` reports the health below zero,
  `FUN_0040d380` runs the destroyed pass.
- `FUN_0040d380` clears `+0x795`, sets the respawn timer `+0x90c` to `+0x8b8`
  (120), clears the input latches, and calls `FUN_0040eb50(7)`.
- `0x420548`: immediately afterwards `FUN_00410460` is called with the particle
  manager at `coord+0x2c2b0`, the driver index and the car.
- `FUN_00410460` emits `[mgr+0x1a60+driver*4] = 14` particles into the
  per-driver 26-slot ring `[mgr+0x1a40+driver*4]`. Slot stride 56 bytes:
  `+0x00` type (`u16`, left at 0 by the spawn), `+0x04/+0x08/+0x0c` position,
  `+0x10/+0x14/+0x18` velocity, `+0x1c/+0x20/+0x24` angles,
  `+0x28/+0x2c/+0x30` angular velocity, `+0x34` layer, `+0x35` active.
- Spawn (0x4104ac..0x4105f8): `angle1 = rng * 9.5877e-5`,
  `angle2 = rng * 2.3969e-5 - pi/2`, `radius = rng * 1.068e-5 + 0.55`,
  velocity `= car velocity * 0.25 + direction`, angular velocity constants
  divided by `[mgr+0x1a94]` (120), layer from `car+0x7b8`.
- `FUN_004103a0` integrates (`pos += vel/[mgr+0x1a94]`,
  `vel_z -= [mgr+0x1a90]*[mgr+0x1a8c]/[mgr+0x1a94]`, angles += angular
  velocity); `FUN_004106a0` kills a particle below terrain height - 0.1.
- `FUN_004106e0` appends each active particle to the type-0 scene-record array
  at `renderer+0xa54` (44-byte records; position pointer at +0, layer at +0x0c,
  active at +0x0e, billboard object pointer at +0x14, angle words at
  +0x18/+0x1a/+0x1c). The billboard object is
  `renderer+0x1a9a4[particle.type]`; every spawned particle has type 0, so one
  object definition supplies the art for the whole burst.

The native `TimeTrialSession` records the destruction pose (`destruction_x/y/z`
and velocity) in `on_destroyed`; the viewer freezes the presentation car and
camera at that pose while `explosion_age >= 0`, so the replayed physics car
(which keeps integrating past death in the deterministic trace) does not drag
the presentation camera away.

The `0x420512` destroyed pass gates only on `+0x795 != 0` and `health < 0`, so
the same session lifecycle covers the false-start source, fatal collision
damage and the off-map fall health state. `tests/simulation/time_trial_session_test.cpp`
now drives both a fatal-damage (non-false-start) source and the actual
`FUN_0040a0a0` off-mesh heightfield fall through the physics step into
`post_step`: a minimal faced world keeps `empty_geometry()` false while the
car sits off-mesh below the heightfield, so the physics produces
`health = -1` / `face_id = -1`; the session then records the destruction pose,
HUD event 7, respawn timer and the post-green respawn. The MCR-10 physics tests
also exercise the abyss; the presentation path is therefore shared rather than
duplicated.

The exact billboard art was not identified. The object table at
`scene+0x1a9a4` is filled by the scene-object registration path at
`0x42383d..0x4238fc`: it allocates `0x2e8`-byte objects from
`scene+0x1afd8`, initializes each through `FUN_00413450` with the transform
block at `scene+0x408..+0x440`, and sets `object+0x2e4 = index`. The particle
submission therefore reuses a registered scene billboard class rather than a
per-particle resource.

A runtime scene-object dump at tick 36 (`destruction-objdump`) resolves the
particle selection: the ring slots carry types 5..13, and the active type-0
records reference scene object table entries 7..13. Each entry has a 328x227
source-texture field, frame dimensions at `+0x44/+0x48` (53x52, 7x6, 39x42,
18x16, 2x4, 4x7, 2x4), frame-data pointers at `+0x3c/+0x40/+0x4c/+0x50`, a
next-object link at `+0x2a8`, and a shared atlas pointer `0x01e7a9f0` at
`+0x14c`. The destroyed vehicle is therefore a linked multi-sprite atlas
effect, not the 16x16 DAT 138 frames alone.

A later-tick research dump (`destruction-later-dump`, ticks 40/52/63) captures
the scene object table, the full 0x2e8-byte object records, the four
frame-pointer targets, and the shared atlas. Correcting the first reading:
`+0x3c` is **not** an 8-bit texture map. It is a 52-byte face-record array;
`+0x44` is the face count, `+0x48` the vertex count and `+0x40` the
0x1c-byte vertex array. `FUN_00413e40` iterates `+0x44` records, transforms
four vertex pointers, computes depth and shading, and dispatches textured or
flat faces to `FUN_004142e0` / `FUN_004148e0`. The five static debris meshes
are built by `FUN_00416a30` / `FUN_00416b40` from adjacent `.data` blocks:
object 5 (42 vertices, 47 faces), object 6 (48/47), object 7 (52/53),
object 8 (6/7) and object 9 (42/39). Object 10 is a separate 18-face,
16-vertex low-poly fireball sphere (`+0x58 = 3`); objects 11..13 are small
fragments. The shared 256x128 atlas remains a scene texture table, but it is
not the source of these face records. The record consumer is
`FUN_00423c50`: it iterates the sorted lists and dispatches type-0 records
through `FUN_00416e60` / `FUN_004137a0` using the object at `+0x14`, the frame
byte at `+0x0c`, angles at `+0x1e/+0x1f`, position/scale at
`+0x18/+0x1a/+0x1c` and flag at `+0x2a`. `FUN_004137a0` uses the record frame
byte only to select the shading mode (`+0x2a4 = 4/6`); the object face records
are the geometry, so a faithful port requires the software mesh renderer
rather than a 2D sprite blit.

The five static meshes are decoded at runtime from the pinned executable by
`mcr::formats::parse_asphalt_duell_destruction_meshes`; no extracted art is
committed. The `MCR_DESTRUCTION_MESHES` QA path flat-shades those meshes and
composites the fitted flame. With exact-tick captures it measures 1.39..2.94
full-frame MAE (background/effect 3.87..8.55). The **real destruction
fireball** is not object 10: it is a type-1 sprite record whose `+0x18` byte
selects a frame from a 25-frame `BM15` sprite bank. The tick-52 record pool
(`scene_records_000052.bin`, `scene+0xa54`, stride `0x2c`) contains one
type-1 record with frame 4; at tick 99 it selects frame 16. `FUN_00401410`
decodes the `BM15` bank; DAT resource 357 contains the fire bank at absolute
offset `0x1281c60b` (25 frames, 256-entry RGB555 palette). The live frame 4
(74x81) and frame 7 (96x96) color and alpha planes are **byte-identical** to
the DAT bank (FNV-1a `0x3f9694e1` / `0x6ca2768d`), and the palette is the
loader's RGB555→RGB565 conversion
(`r5=(v>>10)&31`, `g6=(v>>4)&0x3e`, `b5=v&31`).

The scene-object snapshots also capture the input to the debris transform.
`FUN_00416e60` (RVA `0x16e60`) composes record angles with the object's
`+0x184` base matrix through `FUN_00425560` (call sites `0x416eea` and
`0x416f1d`; the matrix-composition evidence is detailed in
[MCR-06 vehicle appearance](MCR-06-VEHICLE-APPEARANCE.md#picker-body-transform-used-for-review-renders)).
Across 125 `scene_objects` snapshots from ticks 137..369, objects 7, 8/9 and
10..13 retain three distinct `+0x184` bases; the `+0x1c4` orientation base is
shared. In the pinned course-0 capture, object 7's base at `+0x184` composed
with record angles `(-15426, 824, 191)` reproduces its captured `+0x204`
3x3 matrix at tick 146 within `1e-4`. The native diagnostic now selects the
captured base for objects 7..9 rather than reusing object 10's matrix. This is
transform evidence for that captured A1 scene, not evidence that the debris
geometry or its final shading matches across courses or models.

The component-fragment flat colors are now tied to the runtime face records.
For the pinned `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_00424a70` (RVA `0x24a70`) copies vehicle component groups into objects
11..13 and calls the recenter path. Although the source faces in DAT resource
261 contain `(128,0,128)` at `+0x28..+0x2a`, all eight corresponding runtime
face records across the 125 scene dumps at ticks 137..369 contain `(25,51,6)`.
The REA references are `ev_05e9731516b71c4c2396e6e3a3189fb8cee392253f0632fafc62f0ed7d33fbb6`
for `FUN_00424a70`, `ev_9e46dd0567e1abbadaa7613923b40bba23304f2d36368a6fc3d537adad9f3147`
for `FUN_00413e40`, and `ev_48f5fbab0c8670471f49d36cafbaf7ea170bcb085d92fa2ef4a9aa5684477eb7`
for `FUN_00413df0`, all against the pinned executable hash above. Runtime values
come from `analysis/raw/qa-harness/owner-repro/destruction-scene-dump-dense/qa-io/scene_frame_<tick>_<object>_0.bin`.
`FUN_00413e40` (RVA `0x13e40`) consumes those channels and the per-face light
level at `+0x2d`, then writes the flat word at `+0x24`; `FUN_00413df0` (RVA
`0x13df0`) sends zero prepared words to the textured path. At original tick
224, object 11's level-31 flat word is `0xc625` and object 13's level-28 word
is `0xad85`, matching `(25*level>>5, 51*level>>5, 6*level>>5)` packed as
RGB565. The native renderer now supplies the RGB888-expanded channels
`(200,204,48)` to its existing conversion helper, and
`tests/render/destruction_effect_test.cpp` pins both packed results. Object 12's
captured zero flat words select the textured branch; its general texture and
lighting behavior remains unresolved.

The object-13 one-unit Y residual came from recenter order, not motion or
projection. The canonical A1 loader preparation records translation `(0,138,0)`;
`FUN_00424a70` (RVA `0x24a70`) copies the component vertices before
`FUN_004179d0` (RVA `0x179d0`) performs signed `(min+max)/2` recentering. The
source group-3 Y extrema are `-149..126`. In all 125 vertex-array dumps
(`scene_frame_<tick>_13_1.bin`, pointer `+0x40`, stride `0x1c`), object 13 has
the same local vertices and Y bounds `-137..138`. Applying the loader's `+138`
translation before the signed divide yields those exact bounds; recentering the
raw negative odd sum first gives the wrong `-138..137`. The helper
`destruction_recenter_coordinate_after_input_translation` preserves this
ordering, and focused tests cover the odd-negative case plus unchanged object
11/12 bounds. This follows the captured loader translation from
`FUN_004176d0` (RVA `0x176d0`) and the runtime object records; it is scoped to
the canonical A1 component path.

At the earlier fireball-only stage, the default destruction draw selected
frame `(age+1)/4` from that bank and drew the sprite with the original 4-bit
alpha blend at the destruction position; the frame-fitted `draw_explosion` was
only a fallback when DAT 357 was unavailable. That stage measured exact-tick
dense-frame MAE **0.737..1.040** (background/effect 1.83..2.77), better than
the fitted overlay's 0.952..1.885 (2.50..5.39) at every sampled tick. Frames 4
and 16 reproduced the single- and double-blob phases; its original small yellow
debris panels were not yet drawn. The dump is gated by the research-only `SCENE_DUMP=1` scenario field
and writes `scene_objects_<tick>.txt`, `scene_records_<tick>.bin`,
`sprite_<tick>_<obj>_{color,alpha,pal0,pal1}.bin`,
`fireball_faces_<tick>.bin` and `scene_atlas_<tick>.bin` under the ignored
`analysis/raw/qa-harness/destruction-later-dump/qa-io`.

The strongest particle-texture lead is DAT resource 138: an `AR` bank of 13 16x16 textures.
The type-0 frames decode as raw RGB565 at payload+4; the bank contains a gray
smoke puff, an orange/red flame (frame 7), a yellow glow (frame 8), sparkles and
headlight/tail-light glows. The tick-36 particle dump read per-slot type values
5..8, which falls inside this 13-frame bank and is the current best candidate
for the fire/smoke mapping. The bank layout is decoded by
`formats::decode_texture_bank`
(`include/mcr/formats/asphalt_duell_texture_bank.hpp`; synthetic and
local-asset tests in `tests/formats/texture_bank_test.cpp`) and specified in
`formats/ASPHALT-DUELL-TEXTURE-BANK.md`. The color family is similar (frame 7
has a bright orange (255,153,90); frame 0 is beige/gold; frame 8 is yellow),
but the original fireball's dominant colors at ticks 52/64 (e.g.,
(214,138,16) and (231,178,66)) are not the decoded frames' top colors, so the
type -> frame mapping, the billboard object class and the blend/scale rules
remain unverified.

An experimental `MCR_DESTRUCTION_TEXTURES` path renders 14 DAT 138 billboards
(frame 7 fire / frame 1 smoke) with the recovered spawn cone and integrator. It
is not the default: on `destruction-dense` its full-frame MAE is 2.29..5.12
(background/effect 6.64..15.17) with the DAT 138 phase mapping (frame 4 red
flash -> 7 orange flame -> 3 tan dust -> 1 gray smoke), versus 0.95..1.89
(2.50..5.39) for the fitted
overlay. The triptych shows why: the 16x16 textures are drawn as hard-edged
rotating quads with a fixed screen scale, while the original fireball is a
soft, depth-scaled multi-billboard plume. The experiment remains a QA path until
the billboard scale/orientation/alpha and the type -> frame mapping are
recovered.

An earlier object-map QA path (`MCR_DESTRUCTION_OBJECT_DUMP`) treated the
`+0x3c` arrays as 8-bit maps and sampled them through the atlas. Its
1.10..1.80 MAE was an accidental silhouette/color fit: the arrays are face
records and the atlas is a scene texture table, not the object art. That path
remains only as a historical QA control and is superseded by the static-mesh
decoder above. The DAT 261 texture comparison is likewise moot: the objects
are meshes, not texture maps.

The particle mechanics above are recovered. The five static debris meshes are
decoded from the pinned executable. The canonical A1 debris renderer draws
objects 7..13 by default for course 0/model 2/variant 8; the fireball remains
the real 25-frame `BM15` sprite bank from DAT resource 357, drawn at frame
`(age+1)/4`, with the fitted 2D overlay as the missing-bank fallback. Flat
colors for the captured component-fragment faces now match the runtime face
records; textured faces, general lighting/blending behavior and small edge
differences remain open.

The canonical x86 palette path was rechecked in
`FUN_004153d0` (RVA `0x153d0`; executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`). At VA
`0x41544b..0x41545f`, the loop extracts and scales source bytes from low to
high; at `0x415468..0x4154a7`, the high/middle/low results are shifted into the
red/green/blue DirectDraw masks. `make_material` now retains source palette
words instead of swapping red and blue. The captured component palette word
at index 2 is `0x00763c36`. In the tick-236 debris strip ROI
`x=357..389,y=191..207`, original and corrected native means are both
`[104.0,100.1,79.9]`; the old swapped result was `[99.9,100.1,84.0]`.

The current 125-frame comparison is
`analysis/raw/qa-harness/owner-repro/destruction-currentdev-rawpalette-exact125-2026-11-23/hud_compare.json`.
It uses original ticks 137..369 and native ticks +1; the same-frame pre-palette
baseline is
`analysis/raw/qa-harness/owner-repro/destruction-currentdev-default-exact125-2026-11-23/hud_compare.json`.
The palette correction changes mean MAE from `0.3332` to `0.3307` full-frame,
`0.1935` to `0.1680` in the effect ROI, `0.1245` to `0.1135` in the fireball
ROI, `0.3150` to `0.2814` above the plume and `0.1704` to `0.0792` to its
right. At tick 146 the fireball ROI changes only from `0.2986` to `0.2984` and
the frame is visually unchanged. Full-frame error includes the native-only
false-start banner and is not a debris acceptance metric. Residual effect error
is concentrated around ticks 231..238, peaking at `0.4835` in the effect ROI
and `1.2793` in the debris-above ROI at tick 231; textured-face lighting and
several raster edges still differ. This is a bounded A1 match, not pixel
identity. The earlier 59-frame result below predates the replay-shadow velocity
correction and is not the current particle-placement comparison.

The replay integration fix is in `src/app/native_original_drive_loop.cpp`: the
non-authoritative HUD shadow now receives replayed `vel_x/vel_y/vel_z` with the
position and orientation before the destruction event. This matters because
`FUN_00410460` (pinned `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, RVA
`0x10460`; caller `0x420548`) seeds burst particles with one quarter of the
car's velocity. The 125-frame comparison is the original-drive replay of the
owner destruction scenario; its exact JSON report and native stdout are the
reproducible runtime artifacts.

## 11. Residuals and open items

- Status-strip dither phase: the 20 x 160 block-mean fit gives strip MAE 0.953
  (55.7% exact, was 1.208 with the 20 x 80 table and 2.824 with the 20 x 8
  table); the remaining per-pixel dither and health-slot interpolation are
  bounded residuals (D-11).
- Health-bar colour levels between the four sampled levels are interpolated;
  the exact original ramp table is not located (D-12).
- Minimap: the mask anchor is corrected to (0,-1) and the coverage blend is
  verified (minimap-region MAE 0.174, white-mask IoU 0.972); the marker sprite
  is exact and heading-independent. Only sub-pixel scene/edge rounding
  remains.
- Hidden-vehicle arrow, updated from original polygon captures:
  `AsphaltDuell.exe` SHA-256 is
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
  In the curated call graph, `FUN_004215c0` (RVA `0x215c0`) calls the marker
  routine `FUN_00438970` (RVA `0x38970`) at VA `0x004218b3`; that routine calls
  polygon fill `FUN_00438b40` (RVA `0x38b40`) at VA `0x00438994`. These are
  references in the pinned build, not inferred from a different executable.
- The original scene dump
  `analysis/raw/qa-harness/owner-repro/arrow-geometry-original-c0-reference/qa-io/scene_objects_001595.txt`
  records two polygons at alpha 183. Relative to projected-body anchor
  `(312,220)`, the quad is
  `[(31.3325,15),(23.5537,17),(-1.3335,9),(6.4453,6)]` and the triangle is
  `[(-9.1122,12),(-21.5536,-1),(14.2241,4)]`. The RGB565 tint is `0xffe3`.
  The local original frame is
  `analysis/raw/qa-harness/owner-repro/arrow-geometry-original-c0-reference/frames_full/frame_full_001595.png`.
- The original is active in course-10 transition snapshots at ticks
  570/580/590 and 3100..3120; tick 600 is a fade with `view=0`, alpha 31.
  The middle course-10 window 1070..1210 remains a negative control. The
  triangle-tip direction agrees with native projected heading within 0.01..
  0.02 radians at both active windows, so the visible problem was not a
  180-degree heading reversal. The prior screenshot-derived color mask carried
  transparent road gaps into rotated poses.
- Static x86 now establishes the visibility handoff and fade. In
  `FUN_00423c50` (RVA `0x23c50`), VA `0x423c6e` clears `scene+0xded8`; at
  `0x42433e..0x424349` it skips marker activation when the vehicle object byte
  `+0x2d0` is nonzero. For a clear body-span flag, it calls `FUN_004388e0` at
  `0x424363` with the projected extent; success sets `scene+0xded8` at
  `0x424370`. The helper calls `FUN_00438f70`, which checks the projected
  bounds against the viewport. In `FUN_004215c0` (RVA `0x215c0`), VA
  `0x421885..0x421899` copies that scene flag to each participant's
  `+0x41480` view gate. At `0x4218a1..0x4218b3`, the marker is drawn only when
  its `+0x41460` alpha is positive. `FUN_004201b0` (RVA `0x201b0`) updates
  alpha at `0x420b1d..0x420b4a`: +4 capped at 255 while the prior view gate is
  set, otherwise -8 down to the negative sentinel. Native zero-span plus
  in-viewport-anchor checks match the sampled windows; its generic edge test is
  still an approximation of the original projected-extent predicate.
- Native drawing now fills the measured quad and triangle and holds the last
  pose during the observed alpha fade. A six-pose fit uses an effective
  screen-space pivot `(0,-7)`; the internal 3D pivot has not been recovered.
  The polygon scanline helper produces 344 source pixels at the reference pose;
  the original bright-yellow threshold mask has 324 pixels (mask IoU 0.942),
  so the exact fill edge rule and color blend remain a residual.
- Current release course-0 full-frame comparison
  `analysis/raw/qa-harness/owner-repro/arrow-c0-dense-current-release-exact-2026-11-23/hud_compare.json`
  samples 98 frames, with native ticks one later. The hidden-arrow ROI mean,
  median and maximum MAE are `0.9856/1.0162/1.8229` (maximum at original tick
  1719). At original ticks 1589, 1595, 1619 and 1721, bright-yellow mask IoU is
  about `0.817..0.818`; the polygon and masks point the same way, so the arrow
  is not inverted. A separate 44-frame one-tick transition comparison covers
  original ticks 1577..1595 and 1721..1745; original/native view and alpha
  agree 44/44. At tick 1721 the view gate is clear and alpha is 239; alpha
  reaches 7 at tick 1750 and is nonpositive at tick 1751, where no draw call is
  made.
- The current release course-10 wide comparison
  `analysis/raw/qa-harness/owner-repro/arrow-c10-wide-current-release-stage3-debug-2026-11-23/hud_compare.json`
  has nine full-frame samples at 570/580/590/600 and 3100/3105/3110/3115/3120;
  arrow-ROI mean MAE is `0.7128`, peak `1.5672` at tick 590. The native debug
  state follows the original +1 tick alignment through the first onset/fade
  and the second positive window. The 23-frame C10 original/native state sample
  agrees on view and alpha 23/23. The current C10 middle-negative comparison
  has eight frames, mean arrow-ROI MAE `0.4641`; its native debug state stays
  `view_flag=0` across 141 exact replay ticks 1071..1211. These captures retain
  the negative control while covering both positive windows.
- The six-pose course-10 fit uses an effective screen-space pivot `(0,-7)`; the
  internal 3D pivot and generic viewport-edge behavior are not recovered. The
  scanline helper produces 344 source pixels at the course-0 reference pose
  versus 324 bright-yellow pixels in the original mask (IoU `0.942`), so fill
  and blend edges remain bounded residuals. `MCR_DEBUG_ARROW_DUMP` remains a
  diagnostic aid only.
- Destruction rendering: the particle spawn/update/submission mechanism is
  recovered (section 10). The default uses the real `BM15` DAT 357 animation
  and the A1 debris renderer; the fitted overlay is only a missing-bank
  fallback. The prior 59-tick comparison predates the replay-shadow velocity
  correction. The current matched 125-frame baseline and palette-corrected run
  are documented in section 10: effect ROI MAE improves from `0.1935` to
  `0.1680`, debris-above from `0.3150` to `0.2814`, and debris-right from
  `0.1704` to `0.0792`. The peak remaining effect ROI MAE is `0.4835` at tick
  231, where the debris-above ROI peaks at `1.2793`; textured-face lighting and
  edges still differ. The full-frame mean also includes a native-only
  false-start banner during part of the capture and is not an acceptance metric
  for the debris fix. The sample spans ticks 137..369 and includes the late
  burst; the presentation pose is frozen from the session destruction state,
  so camera drift no longer confounds post-destruction comparisons up to
  respawn.
- Post-respawn replay: after a destruction the HUD shadow car becomes the
  presentation authority (the replay car keeps integrating past death). The
  shadow car respawns and falls from the 0.2 lift under the recovered physics.
  `false-start-banner`: tick 420 (still destroyed) full MAE 0.399/background
  0.775; tick 480 full MAE 0.292/background 0.334; tick 510 full MAE
  20.30/background 21.51 (previously ~45-48/49-52 without the shadow
  authority). The residual is a ~1-tick presentation phase (shadow z 0.0967 vs
  original 0.083 at tick 510), not the lifecycle delay: a dedicated session
  regression test measures exactly 119 ticks from green (stage 3) to respawn,
  matching the false-start-banner telemetry (stage 3 at 359, health restored at
  478). The respawn pose is retained in `TimeTrialDriverState` and the shadow
  physics step uses the trace input with null skid/smoke pools so replay digest
  validation is untouched.
- The course-4 fatal-landing capture (`c4_bounce_full`) is not a valid scene
  comparison: the manual trace's native presentation raster diverges before
  destruction (large black region; full MAE 63..75, background 68..82). The
  original telemetry independently confirms health 70 -> -1 at tick 2801, and
  the generic session lifecycle test covers the source; the false-start
  destruction remains the visual reference. The tick-2780 original frame
  supplies the 70/80 health sample.
- False-start banner: the 6-tick capture bounds the blink phase; the on/off
  transition between ticks 60 and 66 is not resolved to a single tick and the
  implemented onset is tick 61.
