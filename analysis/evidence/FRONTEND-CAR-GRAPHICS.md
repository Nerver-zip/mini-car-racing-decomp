---
title: "Options car graphics and realistic shadow"
summary: "What the Car Graphics and realistic car shadow settings change in the original, the Time Trial overrides, the native 2x2 path and the matched-tick comparison."
category: evidence
status: current
tags:
  - frontend
  - rendering
  - evidence
---

# Car graphics and realistic car shadow

Executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

## Static reading

The settings are the first two dwords of the profile buffer (`0x46f1f8`,
returned by `0x44ed20`): `Car Graphics` `0` Normal, `1` Good, `2` Excellent;
shadow `1` unchecked, `2` checked.

- Besides the Options dialog, defaults, load/save and slot copies, the only
  reader found among the callers of `0x44ed20` is the race view setup
  `0x41eec9` (no other direct reference to the two addresses exists).
- `0x41eed3..0x41ef98`: when coordinator `+0x16d8 == 1` (set to 1 by the Time
  Trial initializer at `0x422303`) the shadow value is forced to `2` and a
  graphics value of `0` becomes `1`. Both values are then stored in the view
  (`+0x40c`, `+0x410`).
- So in the Time Trial the shadow box has no effect and Normal draws as Good.
- The level becomes mesh renderer `+0x174` (`0x41349e`). Level `1` uses two
  samples per pixel in x; level `2` also doubles the y scale
  (`0x4134eb..0x4134f6`), places and clips in the doubled grid
  (`0x4158a0..0x4159d0`) and resolves 2x2 (`0x414e3b..0x415015`, ghost
  `0x4151a5`). The shadow projection undoes the scale (`0x413ad9..0x413af0`),
  so **inferred**: the shadow does not change with the level.
- The car selector preview sets its own mode 2 and does not read the setting
  ([picker evidence](MCR-06-VEHICLE-APPEARANCE.md)).
- Other modes (`+0x16d8` of `0` or `2`) would use the stored values, including
  Normal (one sample) and the unchecked shadow. They are out of scope and
  neither is reconstructed.

## Native

`Excellent` now draws the Time Trial car, ghost and destruction debris with two
sample rows (`--car-graphics`, passed by the frontend). Normal and Good use the
unchanged path, and the shadow box is intentionally not read by the race.

## Comparison

**Observed** 2026-11-30, headless Wine, QA shim, scenario `left_turn`, course 0,
model 2, profile dwords set per run and the profile restored afterwards. Frames
are pre-HUD at ticks 0, 119, 180, 240 and 359; native captures one tick later
(harness convention). Counts are pixels differing by more than 8 in any 8-bit
channel inside the 120x120 box at `(260,170)` around the car.

| Pair | 0 | 119 | 180 | 240 | 359 |
| --- | --- | --- | --- | --- | --- |
| Original Good against Excellent | 928 | 1007 | 768 | 768 | 582 |
| Native Good against original Good (unchanged default) | 4 | 10 | 256 | 229 | 43 |
| Native Excellent against original Excellent | 5 | 37 | 268 | 237 | 42 |
| Native Good against original Excellent (before this change) | 933 | 999 | 1051 | 983 | 634 |

- Original Normal against Good, and shadow checked against unchecked: all five
  frames are byte-identical, and the exported telemetry is identical.
- Whole-frame counts at Excellent are within 27 pixels of the Good counts. At
  tick 119 the extra car-box pixels are on the rows and columns that already
  differ at Good; their cause is **unverified**.
- A `false_start_long` capture at Excellent matches at tick 0 (5 pixels). Its
  later frames are not comparable because the native replay does not reproduce
  the false start, so **destruction debris at Excellent is unverified**. The
  ghost at Excellent is not compared either (unit test of the blend only).

```sh
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/fe24/aa2-sh1 --car-graphics 2 \
  --out-dir analysis/raw/fe24/cmp-aa2-n2
```
