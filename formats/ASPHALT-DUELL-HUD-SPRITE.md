---
title: "Asphalt Duell HUD Sprite Specification"
summary: "Run-coded alpha sprites for the race-HUD digits and words in DAT resources 198..225, decoded from the blit routine FUN_0043f760."
category: specification
status: current
tags:
  - format
  - hud
  - sprite
---

# Asphalt Duell HUD sprite

## Scope and confidence

- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; archive
  `datfile.dat` resources `198..225` (header `{w, h, X, ...}`; neighbouring ids belong to other
  formats: `226`/`227` are 1 x N images, `228+` have a different header).
- Observed: the blit loop `FUN_0043f760` (`0x43f760..0x43f9a0`) reads one `u16` per run
  (low byte = first pixel `x`, bits 8-12 = run length - 1, bits 13-15 = alpha code); alpha 0 fills
  the run with the caller's colour, otherwise the colour is blended with the destination using the
  weight `(8 - alpha) / 8` (the blend uses precomputed channel tables). Rendering resources
  `198..217` with this reading gives clean italic digits `0..9` in two sizes (`198..207`:
  36-38 x 20-29 px, `208..217`: 18-20 x 10-15 px), matching the HUD digits in an original
  screenshot. Resources `218..222` render as italic words (not matched to strings) and `223..225`
  as 14 x 8..10 and 8 x 8 marks (a colon candidate is among them, not verified).
- Not established: the meaning of word `X` (356 for the 38 x 25 digit `0`, 98 for the 18 x 10 digit
  `1`) and of the second offset table that follows the row data table.

## Banner sprites (resources 233..252)

Rendered with the same row coding, these are the race-event banners in English (233..242: `Last Lap!`,
`Ammo up!`, `Wrong Way!`, `Attack Bonus!`, `Lapping Bonus!`, `$$$ !`, `Armor up!`, `False Start!`, `PTS:`,
`BT:`) and German (243..252: `Letzte Runde!`, `Munition!`, `Falsche Richtung!`, `Angriffs Bonus!`,
`Gegner ueberrundet!`, `$$$ !`, `Panzerung erneuert!`, `Fehlstart!`, `PKT:`, `BZ:`). Their header is
`{rows + 1, width, X, rows + 1 offsets}` (for example `BZ:` = `{16, 21, 220, ...}` -> 21 x 15). The
order matches the language pairs; which gameplay event shows which banner (for example `Fehlstart!`
on a false start) is **not** traced. The screenshot HUD label `BZ:` is resource 252 (the build is German).

## Layout of the digit sprites (little-endian u32 words)

| Word | Meaning |
| --- | --- |
| 0, 1 | `width`, `height` |
| 2 | `X`, unexplained |
| 3 .. 3+h | `h + 1` offsets: start of rows `0..h-1` and the end of the last row |
| after | further tables / data not interpreted |

Each row is a list of byte pairs `(x, v)`: pixel `x` (absolute from the left of the row), `v = alpha << 5 | (run - 1)`.
Coverage is `8 - alpha` of 8 (alpha 0 = solid).

## Implementation

`mcr::formats::decode_hud_sprite` (`include/mcr/formats/asphalt_duell_hud_sprite.hpp`),
`mcr::render::hud_draw_sprite` (`include/mcr/render/hud_overlay.hpp`) and the viewer's HUD use the
decoded digits when the local DAT is present; letters, colons and the minimap stay on placeholders.
`tests/hud_sprite_test.cpp` uses a synthetic sprite and, when present, the local resources.
