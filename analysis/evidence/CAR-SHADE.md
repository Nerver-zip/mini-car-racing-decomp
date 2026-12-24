---
title: "Shade on cars"
summary: "How the original darkens a car under a bridge, pixel by pixel from the course's visibility grid, and why Enhanced with texture filtering lost it. Instruction references, comparison with the original, and the checks of the fix."
category: evidence
status: current
tags:
  - rendering
  - enhanced
  - vehicles
  - qa-harness
---

# Shade on cars

**Report.** Bridges and other structures do not darken the cars below them,
especially in the HD version.

**Result.** The original darkens cars in shade, and Classic does the same. Enhanced
lost it when *Enhanced texture filtering* was on: the shader read the shade from the
wrong place of the course. Cars stayed bright under bridges, and some went dark in
full sunlight. One line was wrong, and no lighting was added.

Executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

## What the original does (observed)

Every course has a visibility grid in cells of 32 pixels. Bit 1 of a pixel's code
means shaded ground, bit 2 hides things on the ground layer, bit 4 hides both layers.

| Step | Instructions |
| --- | --- |
| Expands the grid into runs per screen row | `FUN_0044c0c0` |
| Picks the hiding bits for a car: 6 on the ground, 4 on a higher layer | `FUN_004137a0` |
| Textured faces: bit 1 replaces the lit palette row by row 5 | `FUN_004142e0` `0x414791..0x41479b` |
| Flat faces: bit 1 picks a second colour, made as colour * 5 >> 5 | `FUN_004148e0` `0x414c30..0x414c33`, `FUN_00413e40` `0x41408a..0x4140f0` |
| The car's own shadow leaves shaded ground out (masks 7 and 5) | `FUN_00413a10` |

So a car is darkened **per pixel**, by the ground drawn at that pixel, not as a whole
and not by height. A car halfway under a bridge is half dark. Its own shadow is not
drawn on shaded ground, so nothing is darkened twice.

## Comparison with the original

[`c10_bridge_shade`](../qa_harness/scenarios/c10_bridge_shade.json) drives course 10
under its bridge. 78 frames of the original were compared with Classic at 640x480.
The cars' shading looks the same in all of them, on the way in, below and on the way
out. 45 frames have no pixel that differs by more than 8 of 255. The others differ at
the start lamps and at the edge of the position arrow, and tick 480 has 34 pixels
that were not explained.

## The defect

`maskAt()` in [`shaders.hpp`](../../src/hd/gl/shaders.hpp) reads the course's grid,
and with filtering on it uses `cubic()` for a soft border. `cubic()` also wrapped its
coordinates for car faces (`uMode == 4 ? at & top`), as car art needs. For the grid
this is wrong: `top` is its size minus one, which is no bit mask because the grid is
no power of two. The car then took the shade of another place.

Car art itself no longer goes through `cubic()`. It is read by `enlarged()`, whose
sampler repeats. The wrap had no correct use left and was removed.

- Affected: Enhanced with *Enhanced texture filtering*, which is on by default. In a
  release since v0.4.0-beta.3.
- Not affected: Classic, and Enhanced without filtering.
- Why no check found it: `enhanced_graphics.py` compares Enhanced with Classic only
  with filtering off.

## Checks of the fix

Enhanced pictures are compared with Classic here. They support no claim about the
original.

| What | Before | After |
| --- | --- | --- |
| Course 10, 99 moments of a drive below and over the bridge | 16 clearly wrong: 5 too bright, 11 too dark | All 16 closer to Classic. 30 more change slightly, 53 not at all |
| First Moon race, computer cars below the bridge | Bright | Dark, half dark at the border |
| The same with enhanced textures | not run | As in Classic |
| Split screen, course 0, shadow of the start gantry | Bright in both views | Partly dark in both views, as in Classic |
| Filtering off (`native,wide`) | Right | Unchanged |

[`painter_shade_test.cpp`](../../tests/hd/painter_shade_test.cpp) draws textured and
plain car faces across a shade border without game files: at 1, 2 and 3 times the
size, with hard and soft borders, with and without filtering, and on both layers. It
fails without the fix.

**Cost.** Course 10, 1920x1080, `native,wide,filter`, release build, three runs each in
turn: median 3.10, 2.85 and 3.51 ms before, 3.19, 2.71 and 3.99 ms after. Other work
ran on the computer. The spread between runs is larger than the difference, and the
shader does one operation less.

## Limits

- Other courses were not searched for shade. The rule and the shader are the same for
  all of them.
- A Time Trial ghost in shade, and three or four players, were not looked at.
- Pictures stay under `analysis/raw/qa-harness/fidelity-fixes/`.

## Reproduce

```sh
cmake --build --preset dev --target mcr_hd_painter_shade_tests
ctest --preset dev -R hd-painter-shade --output-on-failure
python3 analysis/scripts/mcr_qa_harness.py capture-original --out-dir RUN \
  --scenario analysis/qa_harness/scenarios/c10_bridge_shade.json   # needs the disc image
build/release/mcr_race_viewer --dat extracted/asphalt-duell/datfile.dat --no-audio \
  --size 1280 920 --graphics native,filter --drive --course 10 --model 2 --variant 8 \
  --original-drive-replay RUN/original_replay.mcrtrace --drive-capture-at 540 shade.ppm
```
