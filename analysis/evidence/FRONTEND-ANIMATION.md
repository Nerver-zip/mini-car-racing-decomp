---
title: "Frontend garage, panel slide-in and pointer animation"
summary: "Which garage controls animate and when, the 50 ms counters behind items and pointer, the Options panel slide-in frames, and original/native sequence comparisons."
category: evidence
status: current
tags:
  - frontend
  - animation
  - garage
  - evidence
---

# Frontend animation

## Provenance and method

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English, read-only media. Static reading with `objdump`; RVAs are VA minus
  `0x400000`.
- Headless `run-mcr03-wine.sh` runs with `--capture-burst-after`. The profile
  `AsphaltDuell.ini` was restored afterwards (SHA-256 `f3e2723d...`).

| Run id | Subject |
| --- | --- |
| `20261128T104610Z-2041807` | Versus garage: hover bursts on cells, a slot and the motor |
| `20261128T105029Z-2046263` | Options opened repeatedly with a burst at each click |
| `20261128T105544Z-2053997` | Drivers, picker and About openings (no usable mid-slide frame) |

Captures are local, ignored PNG crops (640x480) of the runner's root captures,
in the run directories under `analysis/raw/runtime-traces/mcr03/followup/`. The
disk filled during the second run: one frame was truncated and the last
openings were not captured.

## Garage items and slots

### Observed in the instructions

- `SetTimer` 50 ms (VA `0x42695a`); `WM_TIMER` posts message `0x469`
  (`0x4263c9`). Its handler (`0x427ab1`) increments the global counter
  `0x46f18c`, then calls dialog slots `+0x9c` (pointer) and `+0xa0`.
- Garage slot `+0xa0` (`0x44b9f0`) increments field `+0x14` of the focused
  control (`dialog+0x169c`) and redraws that control only.
- Mouse movement moves the focus to an enabled control under the pointer while
  no button is held (`0x427886`..`0x4278db`); leaving every control keeps it.
  Button down also moves it (`0x427a23`..`0x427a7b`). A loaded dialog focuses
  control 1 (`Ok`) (`0x428022`..`0x4280ad`).
- Drawing (`0x449a60`) passes field `+0x14` to `0x43fda0`, which takes the bank
  frame `counter % count` (DAT 158..178, counts 4 to 42). Each of the four tire
  controls, motor, armor, six item slots and nine list cells has its own
  counter. An unavailable list cell is drawn from frame 0 and shaded; level
  bars, slot frames, empty slots and blank cells do not animate.
- The only other writes to the counters are construction (`0x4270a7`) and a
  weapon swap, which zeroes both exchanged front slots (`0x448f34`,
  `0x448f68`). The dialog loader does not reset them.

### Observed in captures

- Before any hover every item shows frame 0.
- A hovered cell or slot steps through its bank; fitted periods are 49.5 to
  50.5 ms with zero residual in whole ticks (20 samples per burst, about 97 ms
  apart).
- With the pointer moved to blank space the last control keeps running (cell
  and motor). When another control takes the focus the previous one stops on
  its current frame (cell 1 held frame 8 through 20 captures).

### Inferred or unverified

- Counters surviving a garage close and reopen is inferred from the loader; not
  captured. The swap restart and keyboard focus were not captured.

## Pointer

DAT 139 frame = `0x46f18c % 16` (`0x43f3d9`). Observed in four bursts: frames
advance in order with fitted periods 49.5 to 50.0 ms. A few captures miss the
pointer (taken between restore and redraw) and are excluded. Native uses
`SDL_GetTicks() / 50`; its own captured sequence fits 49.0 to 49.5 ms. The
phase of the counter relative to dialog changes is not matched.

## Left-panel slide-in

### Observed

- `0x447390` flips eleven times, `i = 0..10`, without a timer or sleep; each
  flip is `IDirectDrawSurface::Flip` with `DDFLIP_WAIT` (`0x441650`).
- The position is `trunc(i * 0.1f * W)` with `W = m + m % 20 + 10`, `m` the
  rightmost control edge, capped at the template width (`0x447500`..`0x447576`).
  `W` is one less than the native window width for every left panel checked
  from templates (Options 204 and 205). Native used 205 as travel and was off by
  one pixel; corrected.
- Options mid-slide captures show no headings, no check marks, the volume thumb
  at zero and no focused button; these appear after the slide.
- Native frames (`MCR_FRONTEND_SLIDE_DIR`) against original captures at steps
  0, 1, 5, 6, 7 and 10 differ in 5 to 40 pixels of the panel columns (before
  the correction 3,000 to 7,700). One capture torn during a flip matched no
  step and is ignored.

### Inferred or unverified

- **Step rate is not established.** It follows the display's flip rate. Under
  Xvfb nothing is vsynced (one burst saw steps 1 and 10 in consecutive frames,
  about 70 ms apart), which says nothing about original hardware. Native keeps
  16 ms per step.
- What travels is the dialog drawn once by `0x4294b0` into a colour-keyed
  surface. It clears the focus and marks every control dirty except those of
  window class `0x82` (static) (`0x429567`..`0x429586`), so static headings,
  titles and key names travel on no panel. This applies to all nine left panels
  (**static**; observed only on Options). Native now leaves them out of the
  Drivers, picker, name, multiplayer and Controls panels.
- The picker and Drivers call `0x4294b0` before their later set-up calls
  (`0x442707`, `0x4405ad`), so whether list rows, combo values and button
  captions travel depends on when they are filled; not established. Native
  keeps them only where not observed otherwise (below). Off-screen row wrapping
  is still not reproduced.

### Observed on the picker, Drivers and multiplayer panels

2026-11-29, run `20261130T013824Z-805055`,
back-to-back captures during the opening click (`clickshots` drive command;
local `analysis/raw/obs-20261129/`). Mid-slide frames show no headings, as read
statically. They also show **no list rows or row mark** (picker, Drivers: an
empty black box) and **no combo values** (multiplayer), while button captions
travel. Native kept rows and values; corrected. After the correction, picker
steps 0..10 differ in 3 to 545 pixels (seen in the panel background, not in
text) Drivers steps 4, 5 and 10 in 41 to 312, and
multiplayer steps 0..3, 5..7 and 9 in 0 to 498 (columns 0..199, rows 80..439). The name editor and Controls
panels were not captured mid-slide.

## Related observation

In run `20261128T104610Z-2041807` merely hovering a list cell or the motor wrote
the garage description line, and moving to blank space cleared it. The full hover
rules and the native implementation are in
[post-race evidence](FRONTEND-POSTRACE.md).

## Native implementation and comparison

`GarageAnimation` in `frontend_garage` holds the counters (tests in
`frontend_garage_test`). QA captures keep items at frame 0 unless
`MCR_FRONTEND_GARAGE_FRAMES` is `control:counter` pairs, `@file` (re-read at
every redraw) or `live`. A scenario step may carry `garage_frames` pairs for
its own capture; the runner writes them to such a file before the input.

### Counters of the parity references

`mcr_garage_frames.py` fits every animated control of each garage parity
reference's original crop against all frames of its bank (the bank is the one
the native capture shows), ignoring only pixels the pointer sprite can cover.
Every fitted control equals one bank frame in all remaining pixels, with exact
RGB565 levels and no tie between visibly different frames. `--write` records
the nonzero counters in the scenario steps. Controls the native frame does not
show as a bank frame (shaded cells, empty slots, controls under a box) are not
fitted and are checked by the parity comparison only. The counters are
observations of one capture each, not a model of when the original advanced
them.

- `frontend-parity-garage-animation` fixes the four counters and pointer frame
  fitted to original capture `picker-107s`: the full 640x480 frame has no pixel
  differing by more than one RGB565 level.
- `frontend-garage-animation-live` captures every native redraw; the item
  sequence fits 49 to 50 ms with zero residual.

```sh
python3 analysis/scripts/mcr_garage_frames.py  # after the garage scenarios
S=analysis/raw/qa-harness/frontend-animation/states; mkdir -p $S
build/dev/mcr_frontend_preview_states item extracted/asphalt-duell/datfile.dat $S/159.raw 159
build/dev/mcr_frontend_preview_states pointer extracted/asphalt-duell/datfile.dat $S/pointer.raw
R=analysis/raw/runtime-traces/mcr03/followup/20261128T104610Z-2041807
python3 analysis/scripts/mcr_frontend_sequence.py --item-states $S/159.raw \
  --item-origin 22 378 --pointer-states $S/pointer.raw --mouse 54 402 \
  --burst-logs $R/capture-burst-input-*.log -- $R/picker-78s-burst-*.png
MCR_FRONTEND_SLIDE_DIR=$PWD/analysis/raw/qa-harness/frontend-animation/native-slide \
  xvfb-run -a python3 analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-main-panels.json
R=analysis/raw/runtime-traces/mcr03/followup/20261128T105029Z-2046263
python3 analysis/scripts/mcr_frontend_sequence.py \
  --slide-dir analysis/raw/qa-harness/frontend-animation/native-slide \
  -- $R/picker-48s-burst-04.png $R/picker-60s-burst-04.png
```

The slide directory must exist before the run.

## Second closing pass (2026-11-30)

Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
English, headless runner. Captures stay under `analysis/raw/`; the prefix
profile and registry files were restored afterwards.

**Observed** (run `20261130T035535Z-967027`, burst captures): name editor
mid-slide at steps 3, 6..9 and 10; `Controls` at steps 7, 8 and 10.

- The name field travels empty, channels shifted right by two (the plate
  tint), without the `Driver's name:` heading.
- The editor travels with the caption `Ok`; it reads `Done!` once in place
  (observed from Drivers; the first-run route is inferred).
- `Controls` travels with its buttons only: no heading, no key captions.
- Steps 7 and 8 of `Controls`, compared over the full 640 pixels, show no
  wrapped off-screen content: native clipping matches.

**Native** (scenario `frontend-slide-panels`, one RGB565 level allowed):
name editor steps 3/6/7/8/9/10 differ in 46/56/63/64/76/35 pixels; `Controls`
steps 7/8/10 in 164/94/21.

**Cause of the residual (measured):** a temporary build painted the pixels
that `compose_frontend_slide_frame` leaves out because the settled panel equals
the tinted scene there. All differing pixels of steps 3 and 9 (editor) and 7,
8 and 10 (`Controls`) lie on them (46, 76, 164, 94, 21). Native has no
separate panel surface and rebuilds it by that key. The step rate stays
unestablished.
