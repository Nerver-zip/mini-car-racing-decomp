---
title: "Asphalt Duell AR texture bank"
summary: "Bounded sequential decoder for the AR magic texture banks, their type-0 RGB565 frames, and the DAT 138/230 particle-texture evidence."
category: specification
status: current
tags:
  - format
  - texture-bank
  - particles
---

# Asphalt Duell `AR` texture bank

## Scope and evidence

This specification covers the sequential `AR` texture banks observed in the
pinned `datfile.dat` (SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`). The
decoder is `mcr::formats::decode_texture_bank`
(`include/mcr/formats/asphalt_duell_texture_bank.hpp`) with synthetic and
local-asset tests in `tests/formats/texture_bank_test.cpp`.

Evidence:

- DAT 138 is a 13-frame bank of 16 x 16 textures. Its type-0 frames decode as
  raw RGB565 particles: a gray smoke puff, an orange/red flame, a yellow glow,
  sparkles and head/tail-light glows. The 6-tick destruction capture and the
  recovered particle submission (`FUN_004106e0`) make this the strongest
  candidate for the destruction billboard art; see
  [the MCR-11.1 evidence note](../analysis/evidence/MCR-11-1-HUD-FULL-FRAME.md).
- DAT 230 is a 9-frame 16 x 16 gray bank with the same header/frame layout,
  used as a cross-check.
- The type-0 frame payload starts with a 4-byte prefix (observed zero)
  followed by `width * height` little-endian RGB565 samples.

## Sequential layout

All integers are little-endian.

| Offset | Meaning |
| --- | --- |
| 0 | ASCII `AR` |
| 2 | Format/version tag (observed `0x0203` and `0x3a3b`; not interpreted) |
| 4 | Frame count (`u32`, 1..256) |
| 8 | `count * u32` per-frame table (unused by this decoder; DAT 138 stores zeros) |
| `8 + 4 * count` | First frame header |

Each frame is a 16-byte header followed by `size - 16` payload bytes:

| Offset | Meaning |
| --- | --- |
| +0 | Frame type (`u32`) |
| +4 | Width (`u32`) |
| +8 | Height (`u32`) |
| +12 | Total frame size including the header (`u32`) |

### Type 0

The payload is a 4-byte prefix followed by `width * height` RGB565 values.
The decoder requires `size - 16 >= 4 + width * height * 2`; the pixel values
are copied into `TextureBankFrame::pixels`.

### Other types

Type 1 appears in DAT 138 (frame 6, 16 x 16, 474 bytes). Its payload is not
decoded; the frame is preserved with empty `pixels` metadata. The type-1
encoding and any type-specific palette/RLE rules remain unverified.

## Evidence limits

- The bank's semantic role and the particle-type -> frame mapping are not
  established. The tick-36 destruction dump read per-slot type values 5..8,
  which fall inside DAT 138's 13-frame range, but the object-table/type
  association is not proven.
- The 4-byte per-frame table is skipped; its meaning for other `AR` resources
  is unknown.
- The decoder validates only structural bounds and the type-0 payload. It does
  not claim that every `AR` resource uses the same type semantics.
- The rendered texture sheet is not committed; only the pinned local archive
  and derived metadata are used by the tests.
- The color family is similar but not identical to the original destruction
  fireball: DAT 138 frame 7 has a bright orange (255,153,90), frame 0 is
  beige/gold and frame 8 is yellow, while the dominant fireball colors at
  ticks 52/64 are (214,138,16) and (231,178,66). The exact type -> frame
  mapping remains unproven.
- A runtime scene-object dump (tick 36) shows the destruction billboards are
  scene object table entries 7..13, linked through `+0x2a8`; each has a
  328x227 source-texture field, frame dimensions at `+0x44/+0x48` (53x52,
  7x6, 39x42, 18x16, 2x4, 4x7, 2x4), frame-data pointers at
  `+0x3c/+0x40/+0x4c/+0x50` and a shared atlas pointer `0x01e7a9f0` at
  `+0x14c`. The frame pointers resolve to pointer/offset tables and the shared
  atlas object is zero at the tick-36 snapshot, so DAT 138 remains a
  particle-texture lead and the complete fireball atlas/sub-rect mapping stay
  open.
