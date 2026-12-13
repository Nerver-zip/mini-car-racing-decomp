---
title: "MCR-10 Airborne Render Goal Report"
summary: "Status of the GOAL.md MCR-10 airborne-parity goal (course-4 body and ground-shadow screen-space parity): classification per acceptance item, the binary-recovered rules, measurements, reproducible commands, limitations and the next step."
category: tracking
status: current
tags:
  - mcr-10
  - course-4
  - rendering
  - report
---

# MCR-10 airborne render goal report

Branch `mcr-10a-dynamics-foundation` (Draft PR #13, not merged). Reference
binary: `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Full RVA table, measurements and reproduce commands:
[course-4 airborne render evidence](../analysis/evidence/MCR-10-COURSE-4-AIRBORNE-RENDER.md).

## Overall classification

**Partially verified** — the two targeted defects are fixed and
original-derived (body: **Verified**; shadow placement: **Verified**;
shadow edge fidelity at mid-flight pitch: bounded residual, open).

## Status by acceptance item

| GOAL.md acceptance item | Status | Evidence |
| --- | --- | --- |
| Body screen-Y error <= 2 px across the airborne window | **Verified** | 0 px centroid error at all 17 sampled ticks (993..1200) on the dense fixture; the sprite extents otherwise match, including pitch stretching. |
| Shadow placement/shape/appearance; no large isolated diff blob | **Verified** for placement (recovered rule), **Partially verified** for edge fidelity | Apex frame diff 5248 -> 55 px, tick 1040 frame-identical, 84.8% total reduction over 140 frames; residual at mid-flight negative-pitch ticks is <= ~14 px of quad height (D-10). |
| Official `compare` still MATCH for world state; retained captures MATCH | **Verified** | Dense run 1456/1456 (peaks 6.9e-6); `c4_ramp_booster_jump` 1398/1398, bridge-c10 6450/6450, course-24 hop 360/360. |
| Canonical A1 shadow mask and start-grid alignment unchanged | **Verified** | The fix is a strict no-op at height 0: all 29 grounded frames bit-identical; the 539-pixel mask `0x74a67a716043d250` re-verified by the asset test. |
| Fix is original-derived, not a fitted 2D offset | **Verified** | Body: `FUN_00423c50` -> `FUN_00416e60`/`FUN_00413700` pass no height state and call `FUN_00413a60` with mode `'\x01'` (no sun term). Shadow: `FUN_004138d0` `0x4138e9..0x413914` computes `v118`; `FUN_00413a60` `0x413c8b..0x413cb0` adds `[+0x10c]*v118` to x and `[+0x110]+[+0x114]` to y; `FUN_00413450` stores `[+0x10c]=2560`, `[+0x110]=0`, `[+0x114]=2560`. |
| Evidence note and goal report | **Verified** | [airborne render evidence](../analysis/evidence/MCR-10-COURSE-4-AIRBORNE-RENDER.md); this report. |
| Focused C++ tests (nonzero + zero height) | **Verified** | `tests/render/native_race_projection_asset_test.cpp` pins heights 0.25/0.5: pure `(-25,+25)` px translation per step, exact 16.16 vertex deltas, canonical zero-height bounds `{286,214,374,242}` and mask. |

## Recovered rules (summary)

1. **Body**: no height-above-ground term exists anywhere in the body path;
   the airborne body keeps the pinned screen anchor. The removed
   `* 119.0` upward anchor shift in `src/app/native_race_viewer.cpp` was
   an inference fitted to B1 captures, contradicted by the airborne frames
   (the native was `118.5 * h` px too high).
2. **Shadow**: the only height term is the sun displacement
   `v118 = trunc((-voff*0.1 - h)*2560 + 0.5)` applied as `+2560*v118` to
   both transformed x and y (down-left while climbing, converging under
   the car at touchdown). The native already implemented it; fixing the
   body anchor fixed the shadow's frame offset with it.

## Commands

```bash
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c4-shadow-bounce-dense/original \
  --out-dir analysis/raw/qa-harness/c4-shadow-bounce-dense/compare
python3 analysis/scripts/measure_c4_airborne_frames.py \
  --run-dir analysis/raw/qa-harness/c4-shadow-bounce-dense \
  --ticks 993,1000,1020,1040,1054,1080,1100,1102,1120,1145,1174
```

Local results at commit `389a969`: dev 47/47, core 43/43,
`compare_mcr10_body_captures.py` 15/15, `check_docs.py` passed,
`git diff --check` clean.

## Limitations

- The mid-flight negative-pitch shadow-edge residual (D-10): the
  original's shadow quad is up to ~14 px taller than the native's at
  ticks 1080/1090 (offset up to (19,10) px); apex and touchdown match.
  Ruled out: voff z-basing (self-consistent constant cancellation) and
  pose-angle quantization (sub-pixel). Suspected: the original's separate
  shadow-mesh bounds path versus the native's body+wheel bounds under
  nonzero pitch. Not regressive; the removed defect (car-sized and
  shadow-sized diff blobs) is gone.
- Sloped-terrain shadows and frame-locked turning shadows remain
  unverified (no captures); the sun configuration is still the observed
  fixed `(0, +pi/4)` scene record.
- The booster/hazard/off-road/wall-hit/one-lap battery is grounded on
  this path (height 0, bit-identical by construction); its telemetry
  channel is physics-only and was not perturbed.

## Next step

Isolate the shadow-mesh bounds path (`FUN_00417ae0`'s shadow-renderer
mesh records versus the native's body+wheel bounds) under nonzero pitch
to close D-10, or accept it as a documented bounded deviation and move
to the next MCR-10 item (smoke render fidelity / collision coverage).
