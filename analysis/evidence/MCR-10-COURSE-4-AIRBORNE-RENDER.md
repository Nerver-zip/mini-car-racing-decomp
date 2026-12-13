---
title: "MCR-10 Course-4 Airborne Render Evidence"
summary: "Binary-derived recovery of the original's airborne screen-space rules on the course-4 (A5) jump: the body path never consumes height above ground (the removed *119.0 anchor shift was not original behavior), the shadow quad's only height term is the v118 sun displacement applied equally to x and y, the dense-capture frame measurements before and after the fix, the focused regression test, and the bounded mid-flight shadow-edge residual that remains open."
category: evidence
status: current
tags:
  - mcr-10
  - course-4
  - rendering
  - airborne
  - ground-shadow
---

# MCR-10 course-4 airborne body and ground-shadow parity

- Investigation date: 2026-11-19.
- Executable SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
  (verified before every REA query).
- DAT SHA-256:
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- Tools: REA MCP with Ghidra 12.2 (pseudocode plus raw instruction
  listings); frame measurements with
  `analysis/scripts/measure_c4_airborne_frames.py` (color segmentation
  restricted to per-tick difference neighborhoods, no whole-frame yellow
  threshold).
- Classification below per statement: **observed** (frames/instructions),
  **inferred** (interpretation), **unverified**.

## Question

While the car is airborne on the course-4 jump, where does the original put
the body sprite and the ground-shadow quad on screen, as a function of
height above ground? The native viewer drew the body `118.5 * h` px too
high and misplaced the shadow; the physics was already bit-matched.

## Binary-recovered rules (observed)

All addresses are VA in the pinned executable; FPU constants were read from
`.rdata` (`0x45c1c0` = `0.5f`, `0x45c608` = `2560.0f`, `0x45c60c` =
`0.1f`, `0x45c620` = `256.0f`).

### Rule 1 — the body never shifts with height above ground (observed)

The scene draw dispatcher `FUN_00423c50` runs two distinct renderer paths:

- Body (list `this+0x1ac0c`, case 0): `FUN_00416e60(renderer, a, b, c)`
  at `0x416e60` receives **only three pose angles** (heading/pitch/roll,
  ushort-quantized `* 2π/65536` from the car fields `+0xdb2c/+0xdb2e/
  +0xdb30`) and no height. `FUN_00413700` (`0x413700`) then calls
  `FUN_00413a60(this, mesh, count, mode, '\x01')` — the **non-shadow**
  mode, whose transform loop (`0x413b4c..0x413bec`) contains **no sun term
  and no height term**.
- Shadow (player at `this+0xdb28` and list `this+0x1ac04`):
  `FUN_00416f50(renderer, a, b, c, h)` at `0x416f50` is the same rotation
  chain as `FUN_00416e60` **plus** `*(int*)(renderer+0x11c) = h`
  (height above ground). Then `FUN_004138d0(renderer, tile_x - camera_x,
  tile_y - camera_y, out_rect)` places the quad at the car's ground-anchor.

Because the body path has no height input, the earlier
`* 119.0` upward anchor shift in `native_race_viewer.cpp` (fitted to make
the B1 anchor pin look airborne-correct) was **inferred, not original**.
It was removed; the body now keeps the pinned anchor through the whole
flight. Observed in frames: after the removal the native body sprite
centroid matches the original at **0 px** on every sampled airborne tick of
the dense capture (before: `-118.5 * h` px; e.g. `-105` px at the apex).

### Rule 2 — the shadow's only height term is the v118 sun displacement (observed)

- `FUN_004138d0` at `0x4138e9..0x413914`:
  `v118 = ftol((-(renderer+0x2bc) * 0.1f - (renderer+0x11c)) * 2560.0f
  + 0.5f)`, stored at `renderer+0x118`. `+0x2bc` is a per-model float
  (the voff) and `+0x11c` is the height above ground.
- `FUN_00413a60` mode 0 at `0x413bf4..0x413cb0` adds, per corner:
  `x' += [edi+0x10c] * v118` (`0x413c8b..0x413c90`),
  `y' += [edi+0x110] * v118` (`0x413c93..0x413c98`), then
  `y' += [edi+0x114] * v118` (`0x413c9b..0x413cb0`).
- The renderer constructor `FUN_00413450` at `0x413679..0x4136b1` sets
  `[+0x114] = 0xa00` (2560) and derives the other two scalars from the
  quantized light matrix `Rot_axis1(-π/4) · Rot_axis2(0)` (angles from the
  scene record `FUN_0041ed10`: `+0x428 = 0.0`, `+0x42c = +π/4`):
  `[+0x10c] = (round(m00+m03)<<8 / round(m20+m23)) * 10 = 2560`,
  `[+0x110] = (round(m10+m13)<<8 / round(m20+m23)) * 10 = 0`.
  Net effect: **x' and y' both receive +2560 * v118** — one diagonal
  displacement, nothing else.
- `FUN_00417830` at `0x4178cf..0x4178e9`: each quad corner's z is
  `trunc((renderer+0x2bc) * 256 + 0.5)` (8.8 fixed voff) — static per
  model, not height-dependent.
- voff lifecycle: `FUN_00417ae0` seeds `+0x2bc` from mesh header word 4;
  `FUN_004176d0` (spawn-time only, via `FUN_00417690`/`FUN_00423590`,
  gated on model type `+0x58 == 1`) re-bases the mesh z (max →
  `+0x2e0`, the per-model z reference: 0, or −89 for model 7) and
  subtracts `(z_max - z_ref)/256` from `+0x2bc`.

The native's `project_native_race_ground_shadow`
(`src/render/native_projection.cpp`) already implemented exactly this sun
term (`sun_shift = 2560 * v118` added to both transformed rows) and the
voff formula; it was verified against the binary again this session. The
observed airborne displacement with the captured A1 matrix is a pure
translation of `(-25, +25)` px per `0.25` world unit of height (down-left
while climbing, converging under the car at touchdown) — this matches the
original frames.

### Equivalence note (inferred)

The pre-existing grounded shadow parity (539-pixel A1 mask
`0x74a67a716043d250`, course-4 touchdown ticks) is preserved because the
fix is a strict no-op at height 0: the 29 grounded frames of the dense
capture are **bit-identical** before and after the change, and only the 111
airborne frames changed.

## Frame measurements (observed)

Dense fixture `c4_shadow_bounce_dense.json` (1456 ticks, course 4 / model
2 / variant 8; native raw tick = original + 1). Difference threshold:
max-channel > 24; per-tick connected components over the whole frame.

| Tick | h above ground | Diff px before | Diff px after |
| ---: | ---: | ---: | ---: |
| 993 | 0.015 | 1798 | 248 |
| 1000 | 0.205 | 4942 | 848 |
| 1020 | 0.773 | 4711 | 771 |
| 1040 | 0.869 | 4741 | **0** |
| 1054 (apex) | 0.886 | 5248 | **55** |
| 1080 | 0.727 | 5180 | 666 |
| 1100 | 0.172 | 3941 | 698 |
| 1102 | 0.132 | 3418 | 185 |
| 1120 | 0.218 | 3208 | 159 |
| 1145 (touchdown) | 0.000 | 40 | 40 |
| 1174 | 0.082 | 2840 | 165 |

- Body centroid error after the fix: **0 px at all 17 sampled ticks**
  (993, 1000, 1010, 1020, 1030, 1040, 1054, 1080, 1100, 1102, 1120,
  1140, 1145, 1146, 1147, 1174, 1200), within the ≤ 2 px goal bound.
- Total over all 140 captured frames: 440,719 → 66,965 differing pixels
  (**84.8% reduction**); the apex diff blob (previously a car-sized plus
  shadow-sized blob) is gone; tick 1040 is now frame-identical.
- World state on the same run: MATCH, peaks raw pos `6.9e-6`, speed
  `5.1e-6`, yaw `5.0e-6`, `pos_z` `5.6e-7`, `vel_z` `4.7e-6`;
  `first_raw_divergence: null`.
- No background artifacts: per-frame pure-black pixel counts stay within
  ±8 of the original; grounded frames bit-identical.

## Focused regression test (observed)

`tests/render/native_race_projection_asset_test.cpp` now pins the airborne rule
after the canonical zero-height A1 checks: heights 0.25 and 0.5 must keep
the shadow a pure translation of `(-25, +25)` px per step (bounds
`{261,239,349,267}` and `{236,264,324,292}` from the canonical
`{286,214,374,242}`), with exact 16.16 vertex-x deltas (−1,635,840 then
cumulative −3,274,240; the first step crosses the trunc-toward-zero
boundary of v118, the second does not) and vertex-y steps of +25. The
canonical A1 539-pixel mask `0x74a67a716043d250` is unchanged and still
verified by the same test.

## Residual (bounded, open)

After the fix, at mid-flight ticks with negative pitch the original's
shadow quad is slightly taller than the native's: at tick 1080
(pitch −0.0415) the original quad spans (196..281, 281..316), area 1190,
the native (196..282, 290..311), area 845; at 1090 the offset reaches
(19, 10) px. Near the apex (1054: 55 px) and touchdown (0 px) the quads
match. Ruled out: the voff z-basing difference (a constant offset that
the sun term cancels at every height, so it cannot produce a
height-dependent residual) and pose-angle quantization (sub-pixel through
the corner-z lever). Suspected (unverified): the shadow quad's projected
vertical extent under nonzero pitch differs because the original's
shadow-mesh bounds/lifetimes differ from the native's body+wheel bounds
construction. This is recorded in `docs/DEVIATIONS.md` as a bounded
approximation, not as the removed defect.

## Regression verification (observed)

- `compare` re-runs against retained original captures (world state):
  `c4_ramp_booster_jump` 1398/1398 ticks MATCH; course-10 bridge round
  trip 6450/6450 ticks MATCH; course-24 hop (`batch-c24-m7-left_turn`)
  360/360 ticks MATCH; dense course-4 run MATCH (above).
- The booster/hazard/off-road/wall-hit/one-lap battery runs are grounded
  (height 0) on this path, where the change is bit-identical by
  construction; the telemetry channel is physics-only and untouched.
- `ctest --preset dev`: 47/47; `ctest --preset core`: 43/43;
  `compare_mcr10_body_captures.py`: 15/15 captures PASS.

## Reproduce

```bash
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py

# dense airborne comparison (fixed state retained at this path)
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c4-shadow-bounce-dense/original \
  --out-dir analysis/raw/qa-harness/c4-shadow-bounce-dense/compare

# per-tick body/shadow measurements
python3 analysis/scripts/measure_c4_airborne_frames.py \
  --run-dir analysis/raw/qa-harness/c4-shadow-bounce-dense \
  --ticks 993,1000,1020,1040,1054,1080,1100,1102,1120,1145,1174
```

The pre-fix comparison is retained locally at
`analysis/raw/qa-harness/c4-shadow-bounce-dense/compare-before-mcr10-airborne/`
(ignored directory) for before/after triptych inspection.
