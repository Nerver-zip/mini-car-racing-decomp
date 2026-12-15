---
title: "MCR-13 Nitro flame emitter (FUN_0040b9c0): port, record and draw verification"
summary: "Port of the boosted-car flame emitter in FUN_0040b9c0 (0x40be41..0x40c0f8) with x87 operation order, checked against two captured Original scenes (ticks 520 and 560): 0 record mismatches, and 80 captured flame blits reproduced exactly by the DAT 357 compositor. Native draws one of the two original blit groups. Jumpjet and Active armor findings are in MCR-13-SPECIAL-VISUAL.md."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - visuals
  - nitro
  - mcr-13
---

# MCR-13 Nitro flame emitter (FUN_0040b9c0)

Pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
(`/mnt/asphalt`, read-only). Function `FUN_0040b9c0` is VA `0x40b9c0` (offset `0xb9c0`); the
emitter body is `0x40be41..0x40c0f8` in `analysis/raw/mcr13-combat/text.dis`. Labels: **observed**
(disassembly, car dump, captured records or blits), **inferred**, **unverified**.

Port: `include/mcr/simulation/fun_nitro_flame_emitter.hpp` (header only, no SDL or filesystem).
Tests: `tests/fun/fun_nitro_flame_emitter_test.cpp` (synthetic values only; no original pixels).
Reproduction: `python3 analysis/qa_harness/nitro_flame_verify.py <qa-io> /mnt/asphalt/datfile.dat build/dev`
with the capture below. The driver sources are `analysis/qa_harness/nitro_flame_records_verify.cpp` and
`analysis/qa_harness/nitro_flame_draw_verify.cpp`.

## Status

| Item | Status |
| --- | --- |
| Gate (`+0x874 > 0` and `+0x795 != 0`), count 1..10, records | Port matches the captured records at ticks 520 and 560. |
| Record positions, frame byte, layer byte | 0 mismatches over 40 records (20 per tick). |
| Cosmetic RNG (60 draws per emission) | Observed: LCG 60 steps from the tick-520 state equal the tick-521 dump. |
| RGB565 flame draws (DAT 357, portable compositor on captured pre-rasters, no visibility cover) | 80 of 80 blits exact; 0 mismatches inside or outside the blit rectangles; 33,906 changed pixels on both sides. |
| Native viewer draw | The [Versus launch check](MCR-14-RESULTS.md#stallion-launch-and-nitro-exhaust) passes. [Championship](MCR-15-VIEWS.md#later-starts-and-the-shared-scene) shares one emission across the local views. The original Fun capture below still lacks a matched native replay. |
| Second original blit group (+120,+45 translated, second raster base) | Identity (2026-12-11): the copy on raster `0x2dcb020` is the flame in the presented upper (P1) viewport (exact match with the pre-HUD frame at 520). Its offset from the other copy is `+120,+45` at tick 520 and `+197,+18` at 560. The other copy (raster `0x2d86420`, P0-centred by origin motion) is not in the pre-HUD frame. Native draws one copy through its P0 camera (inferred: the other copy); whether that matches the original is **unverified** (`MCR-13-SPECIAL-VISUAL.md`). |
| Jumpjets | Observed 2026-12-11: no sprite or effect record emitted (press against control, `MCR-13-SPECIAL-VISUAL.md`). The static reasoning below still holds. |
| Active armor absorption | Observed 2026-12-11: an absorbed hit draws nothing; the unprotected control draws the impact explosion that the absorb suppresses (`MCR-13-SPECIAL-VISUAL.md`). |
| `count` (`+0x308`) and sprite index (`+0x300`) writers | [Located in MCR-15](MCR-15-VIEWS.md#setup) at `0x41ff62..0x41ff8e`. Slot 12 supplies 23 frames, capped to ten per nozzle. |

## Inputs (observed in the car dump, `fun_nitro_car.bin`, ticks 520..560)

- Orientation `+0x56c` (3x4, row-major, column 3 is the render origin offset), built by
  `original_vehicle_rotation_matrix`. The start is a zero fill with `1.0f` stores (`0x4250e0`, diagonal
  entries; inferred identity), then roll, `-pitch` and yaw.
- Position doubles `+0x6f8`, `+0x700`, `+0x708`.
- Nozzle base `+0x5f8..+0x600` = `(-0.134825, 0, 0.03f)`. Base x equals the model extent `+0x808`, which
  `FUN_00408110` writes (`0x408202`); base z `0.03f` is set at `0x407e9e`.
- Nozzle lateral: `+0x7d4 = -0.063336` equals extent `+0x800`; `+0x7d8 = 0.063809` equals extent `+0x804`.
  The ±0.09 values in an earlier draft were wrong and are not used. The header default is now zero, and
  callers must supply the model values.
- Timer `+0x874` 152 at tick 520, 112 at tick 560. Active byte `+0x795 = 1`. Surface layer `+0x7b8 = 0`.
- Count `+0x308 = 10` and sprite index `+0x300 = 12` are observed. The native
  viewer resolves the shared DAT 357 bank and applies the signed upper bound
  in `original_nitro_flame_count`. The standalone input defaults to ten.

## Record check (observed)

`nitro_flame_verify.py` runs the port on the dumped car blocks and compares its output with the original
`scene_sprite_sources_<tick>.bin` records (type 1, flame).

| Tick | Original records | Port records | Position | Frame | Layer | Read failures |
| --- | --- | --- | --- | --- | --- | --- |
| 520 | 20 | 20 | 0 | 0 | 0 | 0 |
| 560 | 20 | 20 | 0 | 0 | 0 | 0 |

Frame bytes are `[0,1,2,3,4,5,6,6,8,8]` per nozzle for count 10. The frame byte is
`trunc(float(count) * float(j / count))` in float rounding.

## RNG timing (observed, with an inference)

- In the dump, the cosmetic RNG word changes only from `d2f65b55` (tick 520) to `e9307581` (tick 521).
  It stays `e9307581` through tick 560.
- Sixty LCG steps (`s' = 214013*s + 2531011`) from `d2f65b55` give `e9307581`. This matches the 60 draws
  of one emission (2 nozzles x 10 samples x 3 draws).
- **Inferred:** the emitter (and other cosmetic consumers) runs per render call, not per simulation tick.
  No render call took place between dumps 521 and 559 in this capture. **Unverified:** the render cadence
  in normal play, and whether the native viewer renders on the same ticks.

## Draw check (observed)

- Each captured tick has 40 flame blits over two raster bases (`0x2d86420`, `0x2dcb020` at 520;
  `0x2e36420`, `0x2e7b020` at 560), 20 per base.
- Group 2 is the same 20 records (same frame sequence) at a constant origin offset per tick: (+120,+45) at 520 and
  (+197,+18) at 560. The original therefore draws the flame twice, the second time translated on another raster. Identity (2026-12-11): raster
  `0x2dcb020` (the `+120,+45` copy) is the presented upper viewport; raster `0x2d86420` matches no offset of the
  pre-HUD frame (`MCR-13-SPECIAL-VISUAL.md`, Nitro flame: raster identity).
- The compositor draws the DAT 357 BM15 bank (resource 357 at offset 142829; 23 frames; frame 0 76x55 at
  (-38,-17)) with layer 0 and no cover, at the captured blit origin (object `+0x50/+0x54`). Each blit's
  result equals its captured post-blit raster exactly.
- **Limit:** this compares the portable compositor with captured rasters. It does not compare a native
  frame.

## Native viewer

The [shared emitter](../../include/mcr/simulation/fun_nitro_flame_emitter.hpp)
uses the movement matrix, current position and layer of every active boosted
car. [DriveScene](../../src/app/race/scene/frame.cpp) calls it once before
the view loop with `process_fun_cosmetic_rng()`. Each
[compositor](../../src/app/race/scene/effects.cpp) projects the same records
and submits them as sorted type-1 sprites with no depth bias. See the
[MCR-15 setup and call order](MCR-15-VIEWS.md#later-starts-and-the-shared-scene)
for the instruction references and the limits of this change.

## Jumpjets (static)

- The emitter gate reads only `+0x874` and `+0x795`; `FUN_0040b9c0` reads no Jumpjet-specific field.
- Writers of `+0x874` (`mov`/`movl` to `0x874(%esi)`): `0x40b3b2` stores a computed nonzero timer inside
  `activate_fun_nitro` (`0x40b229..0x40b3b8`; `sar $2` with the sign correction). `0x408634` decrements.
  `0x407fc2`, `0x408cf1`, `0x40adb6` and `0x40d3e0` store `%ebx`. The zero value is confirmed only for
  `0x40d3e0` (`xor %ebx,%ebx` at `0x40d385`).
- **Inferred:** Jumpjets do not run this emitter, because no Jumpjet path writes a nonzero `+0x874`.
  **Unverified:** the Jumpjet activation function was not located in this pass, the three `%ebx` sites were
  not traced, and the Jumpjet press and control capture of 2026-12-11 (`MCR-13-SPECIAL-VISUAL.md`) shows no emitted record.

## Active armor absorption (observed visual, 2026-12-11)

- `FUN_0040ef00` (`0x40ef00`; its sound call is at `0x40ef4c` with `push $0x1a0`) reads `+0x6f8`, `+0x700`, `+0xa6c` and `+0xb8c`. HANDOFF records that
  a purchased Active armor sets `+0xb8c`. Its only call is `0x443e10`, the positional sound routine.
- **Observed:** the protected branch draws nothing. The unprotected control shows the vehicle-hit impact at the
  struck car at tick 531, which the absorbed hit does not show (`MCR-13-SPECIAL-VISUAL.md`). The sound call is audio only.

## Not verified

1. Native frame comparison with the Nitro capture (`mcr13-nitro-m7-press-c`), including depth order against
   the car and the flame's position relative to the HUD.
2. Which native copy matches the presented flame: the P1-view copy on raster `0x2dcb020` (presented, not drawn
   natively) or the P0-view copy on raster `0x2d86420` (drawn natively through the P0 camera, not in the pre-HUD frame).
   Needs a viewport-registered native compare (not run).
3. The per-render RNG cadence of this Fun capture, and the ordering of cosmetic draws with the low-health
   latch (`fun_low_health->tick` also takes the cosmetic RNG).
4. A per-model record comparison beyond model 7, boost durations and Jumpjet captures.

## Capture

Raw data (ignored): `analysis/raw/qa-harness/mcr13-nitro-m7-press-c/qa-io/` (`fun_nitro_car.bin`,
`fun_nitro_pixels.bin`, `scene_sprite_sources_000520.bin`, `scene_sprite_sources_000560.bin`, `manifest.json`).
The run used the headless runner with the isolation smoke test passing, `profile_restored: true`, and
`hooks_verified: true`. Shim keys: `FUN_NITRO_CAR_TRACE=1`, `FUN_NITRO_PIXELS=1`, `SCENE_DUMP=1`, and
`FUN_SCENE_ORDER_TRACE=1`, `FUN_NITRO_TRACE_START=520` and `FUN_NITRO_TRACE_END=560`. The shim pixel row
limit is 96 for this research capture.
