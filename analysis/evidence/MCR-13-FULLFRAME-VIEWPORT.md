---
title: "MCR-13 full-viewport comparison: prepared EMP Missile hit"
summary: "Both viewports of one prepared two-car EMP Missile encounter compared in full against the Original: the P1 pre-HUD viewport matches exactly (0 of 140,800 RGB565 pixels at seven ticks) under a QA camera-subject diagnostic, and the P0 post-HUD viewport matches exactly outside three HUD boxes. Nitro and rear-item frames were not measured."
category: evidence
status: current
tags:
  - evidence
  - combat
  - rendering
  - camera
  - full-frame
  - mcr-13
---

# MCR-13 full-viewport comparison: prepared EMP Missile hit

## Scope and references

- Canonical executable `AsphaltDuell.exe` SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; canonical
  `datfile.dat` SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
  (recorded in the Original run manifest).
- Original run `mcr13-r161-emp-impact-same-model` (command in
  [MCR-13-MISSILE-VISUAL.md](MCR-13-MISSILE-VISUAL.md#matched-target-paint-and-gameplay-crops-rounds-167168)):
  two drivers in world 41, both model 4; P0 is a garage-purchased EMP Missile at
  ticks 500..506 and P1 is the prepared stationary target. It holds seven pre-HUD
  frames (`qa-io/frames`, 640x460) and seven post-HUD frames (`qa-io/frames_full`,
  640x480) at ticks 529, 530, 534, 538, 545, 560 and 579.
- Native `r187` (`analysis/raw/qa-harness/mcr13-r187-emp-wheel-byte`): default render,
  `MCR_QA_CAPTURE_PRE_HUD=1`, P0 camera, native ticks 425, 426, 430, 434, 441, 456, 475.
  Its PNGs are byte-identical to a re-run of the current tree (ticks 425, 456, 475).
- Native `mcr13-fullframe-p1-subject`: the same fixture with the QA-only camera
  subject `MCR_QA_FUN_CAMERA_SUBJECT=1` (below), same ticks.

## Observed Original layout

- **Observed:** the pre-HUD frame's rows 0..219 hold a complete view centred on P1
  (the red target sits near the centre of the 220-row view). Rows 240..322 are fully
  black at tick 529 and the rest of rows 240..459 is partly drawn, so the pre-HUD
  P0 view is unavailable (the same at ticks 545 and 579).
- **Observed:** the post-HUD frame holds both views. The P0 view (with the `1ST`
  label, `PTS` counter and a target arrow) is at rows 20..239; the P1 view is at
  rows 240..459; bars occupy rows 0..19 and 460..479. At tick 529 the pre-HUD upper
  view equals the post-HUD lower view (P1) except for 3,091 pixels, all in the top
  40 rows (labels and the bar) and in the bottom-left arrow area, so the pre-HUD
  P1 frame is the presented P1 view without HUD overlays.
- **Inferred:** the 220-row view centre is row 110, so a native frame with the
  target anchored at row 230 maps to Original row = native row - 120 (P1), and the
  P0 view maps to native row = post-HUD row + 100.

## Results

Mismatch counts are RGB565 pixels over the full 640x220 viewport. Scene mismatches are
mismatches outside the HUD boxes. The P1 comparison has no HUD boxes.

| Original tick | Native tick | P1 pre-HUD total | P0 post-HUD total | P0 in HUD boxes | P0 scene (outside HUD) |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 529 | 425 | 0 / 140,800 | 2,136 | 2,136 | 0 |
| 530 | 426 | 0 | 2,136 | 2,136 | 0 |
| 534 | 430 | 0 | 2,136 | 2,136 | 0 |
| 538 | 434 | 0 | 2,136 | 2,136 | 0 |
| 545 | 441 | 0 | 2,136 | 2,136 | 0 |
| 560 | 456 | 0 | 2,136 | 2,136 | 0 |
| 579 | 475 | 0 | 2,136 | 2,136 | 0 |

A search over ±4 columns and ±6 rows found no better alignment than the nominal
one at any tick. These are exact matches of the whole viewport, not a sample.

Native P1 is the subject-view render. Native P0 is the default render. The
evidence script is `analysis/qa_harness/fun_fullframe_compare.py`. It also writes
`original`, `native` and `diff` PNGs and a `summary.json` to
`analysis/raw/pr-evidence/mcr13-fullframe/`.

### HUD boxes (P0 viewport coordinates, half-open)

- `(130,0)-(195,42)`: `1ST` position label.
- `(530,0)-(590,26)`: `PTS` points counter.
- `(60,170)-(125,220)`: target arrow.

All 2,136 P0 mismatch pixels at each tick lie inside these boxes. The native
pre-HUD capture does not draw them: no `1ST` or `PTS` text exists in `src/app`, and
the arrow is suppressed under `MCR_QA_CAPTURE_PRE_HUD`. The boxes also cover scene
pixels, which therefore remain unverified in those regions.

## Camera classification

- **P0 (default render):** the native P0 camera matches the Original P0 view.
  Outside the HUD boxes all 140,800 - 2,136 pixels match at all seven ticks, which
  includes the tan P0 car, the red target, its shadow, the EMP smoke and the
  effects.
- **P1 (default render, before the diagnostic):** the P1 view is an exact
  translation of the native P0 render where both are defined (0 mismatches in
  106,920 to 108,020 overlap pixels per tick, with the shift
  `(dx, dy)` = `(-149..-154, 75..77)` varying by tick). The remaining
  32,780 to 33,880 pixels per tick lie outside the native P0 frame (about 23 to 24 %
  of the viewport). These are the left strip of the P1 view, which the single-view
  render never draws.
- **P1 (subject-view diagnostic):** framing the target removes the uncovered
  strip. The complete viewport then matches at offset (0, 120) at all seven ticks.

### Native change (QA diagnostic, default off)

`src/app/native_race_viewer.cpp` adds `MCR_QA_FUN_CAMERA_SUBJECT`. When set, and only
while the local car's shifted projection stays within ±320 columns and ±230 rows of
the target's camera origin, the raster camera is taken from the controlled target
and the local car's anchor is shifted by `local origin - subject origin`. The
body, shadow and projection all share that anchor. The target's own anchor is
unchanged and lands at the centre. Outside that range the ordinary local-car camera
is used. Without the variable the code path is unchanged; the P0 PNG hashes match
r187.

- **Observed:** the first attempt, without the range guard, stopped at tick 0 with
  "following-camera vehicle projection left the A1 viewport", because the target is
  far from the local car before the fixture places it.
- **Inferred:** the Original P1 split view is framed on P1 with the anchor at row
  110. The x86 split-rectangle branches of `FUN_0041ed10` were not traced; the
  anchor and rectangle are pixel-level inferences from this one encounter.

## Nitro and rear items (not measured)

- **Observed (Original only):** in the Nitro run `mcr13-nitro-m7-press-a`, the P0
  post-HUD view changes in 115,544 of 140,800 pixels at tick 520 against the control
  `mcr13-nitro-m7-control-b`, because the boosting car moves the camera. A P0 flame
  therefore cannot be isolated by differencing. The P1 view changes only in its
  flame area, bounding box `(395,1)-(640,170)` at tick 520 (2,131 px) and
  `(96,1)-(640,166)` at tick 560 (3,878 px).
- **Consequence:** the earlier statement that the presented Nitro flame is absent
  from the P0 view was based on the incomplete pre-HUD lower band. The P0 flame is
  unverified; the P1 flame is confirmed.
- **Not done:** no native Nitro frame was compared. The native Nitro fixture
  presses the key at ticks 400..410 and 420..430 with mask `0x400`, whereas the
  Original pressed `0x100` at ticks 500..506. The Original P0 model is 7 and the
  native fixture does not select it. Rear items were not attempted.

## Limits

- One prepared, initially stationary two-car encounter at seven ticks; no moving
  target, other course, other model or other weapon.
- The P0 comparison uses post-HUD Original frames; scene pixels under the HUD boxes
  are not verified.
- The P1 diagnostic is QA-only and default off. It is not a claim about the default
  game's camera.
- The camera rule and the 230-row anchor are observed in this encounter, and
  the split-rectangle selection is not verified against x86.
- Pickup and course-object placement was not separately checked; no residual
  appears in either viewport at the sampled ticks.

## Reproduction

```sh
# Original (retained): see the r161 command in MCR-13-MISSILE-VISUAL.md.
# Native default pre-HUD (retained as r187):
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_EMP_MISSILE_MATCH=1 MCR_QA_FUN_EMP_IMPACT=1 \
  MCR_QA_FUN_EMP_SAME_MODEL=1 MCR_QA_FUN_TARGET_PHYSICS=1 MCR_QA_FUN_CAPTURE_STATE=1 \
  MCR_QA_EVIDENCE_TICKS=424,425,426,430,434,441,456,475 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch \
  --missile-fixture --controlled-participants 1 --track-count 1 \
  --capture-output analysis/raw/qa-harness/mcr13-r187-emp-wheel-byte --timeout 180
# Native P1 subject-view diagnostic:
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_CAMERA_SUBJECT=1 MCR_QA_FUN_EMP_MISSILE_MATCH=1 \
  MCR_QA_FUN_EMP_IMPACT=1 MCR_QA_FUN_EMP_SAME_MODEL=1 MCR_QA_FUN_TARGET_PHYSICS=1 \
  MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=424,425,426,430,434,441,456,475 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch \
  --missile-fixture --controlled-participants 1 --track-count 1 \
  --capture-output analysis/raw/qa-harness/mcr13-fullframe-p1-subject --timeout 180
# Compare both viewports, write PNGs and check (asset-gated CTest: fun-fullframe-emp-missile-local-capture):
python3 analysis/qa_harness/fun_fullframe_compare.py --check
```
