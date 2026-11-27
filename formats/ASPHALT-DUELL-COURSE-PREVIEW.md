---
title: "Asphalt Duell course preview sprites"
summary: "Pinned-build course selection overlay records and RGB565 blend behavior."
category: specification
status: in-progress
tags:
  - format
  - frontend
  - rendering
---

# Asphalt Duell course preview sprites

The reference executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and
the DAT SHA-256 is
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
`FUN_0044edc0` (RVA `0x4edc0`) reads the overlay ID from the second dword of
the 12-byte selector table entries at VA `0x46cbb8`; `FUN_0044ed90` (RVA
`0x4ed90`) reads the landscape ID from the third. Normal seven-league rows use
DAT overlays 52 through 86 in order and landscapes 103 through 108 as listed
in the native table. Each league has ten table entries; the first five are the
normal stage entries. Other modes are outside this specification.

Each overlay contains three little-endian signed 16-bit words: width, height,
and record count. Exactly `count` four-byte records follow, each containing
unsigned x, y, opacity, and animation threshold. The original renderer
`FUN_0043fe50` (RVA `0x3fe50`) centers the declared dimensions within the
256x128 landscape (`0x43fec9..0x43ff0b`). For each record it selects one of
two RGB565 colors based on `phase >= threshold` and blends independently under
the three channel masks using
`((background * (128-opacity) + color * opacity) >> 7) & mask`
(`0x43ff26..0x43fff4`). The normal screen loads colors `0x4444dd` and
`0x444444` (RGB888), toggles their order after phase 255, and increments phase
by two in its callback at `0x4053c0..0x4053e1` and `0x4055e0..0x4055f3`.
The native 50 ms callback interval remains a candidate, not a timing match.

The decoder bounds all counts, coordinates and opacities. The 257-pixel width
of DAT 81 is accepted because its records occupy x=0..255 and x86 division
truncates `(256 - 257) / 2` to zero. Other dimensions and out-of-bounds writes
are rejected. For course 0, a phase-52 native frame and the original captured
frame match all 32,768 RGB565 pixels in the 256x128 preview. Other choices,
colors, animation rates and event timing need separate capture comparisons.
