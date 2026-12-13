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
  weight `(8 - alpha) / 8` (the blend uses precomputed channel tables). The header is
  `{rows, width, X, rows row offsets}`: the pixel height is `word0`, **not** `word1`, and the last
  row ends at the end of the resource. MCR-11.1 had read `rows + 1` and dropped the last row; the
  closing frontend pass found it as a missing half-covered row under `LAP` in the pause frames.
  This was corrected in MCR-11.1 against the prepared runtime structs and the original full
  frames: DAT 198 (big digit `0`) is 25 x 38, DAT 218 (`LAP`) is 31 x 18, DAT 242 (`BT:`) is
  21 x 16. DAT 219 is the 23 x 20 first-place suffix, paired with DAT 199
  (20 x 36 digit 1) in the observed solo Fun rank. The original full frame at tick 0 draws `BT:`, so the canonical build uses the
  English 233..242 block; DAT 252 is the German `BZ:` counterpart. The older reading
  (38 x 25 and 18 x 31) swapped the two words.
  Resources `198..207` are the big lap digits (20-29 x 36-38), `208..217` the small timer digits
  (10-15 x 18-20), `218` the `LAP` label, `223` a timer colon (8 x 13), `242` the English `BT:`
  label (drawn in the canonical frames) and `252` its German `BZ:` counterpart.
- Not established: the meaning of word `X` (356 for the 38 x 25 digit `0`, 98 for the 18 x 10 digit
  `1`) and of the second offset table that follows the row data table.

## Banner sprites (resources 233..252)

Rendered with the same row coding, these are the race-event banners in English (233..242: `Last Lap!`,
`Ammo up!`, `Wrong Way!`, `Attack Bonus!`, `Lapping Bonus!`, `$$$ !`, `Armor up!`, `False Start!`, `PTS:`,
`BT:`) and German (243..252: `Letzte Runde!`, `Munition!`, `Falsche Richtung!`, `Angriffs Bonus!`,
`Gegner ueberrundet!`, `$$$ !`, `Panzerung erneuert!`, `Fehlstart!`, `PKT:`, `BZ:`). Their header is
`{rows, width, X, rows offsets}` (for example `BZ:` = `{16, 21, 220, ...}` -> 21 x 16). The
order matches the language pairs; which gameplay event shows which banner (for example `Fehlstart!`
on a false start) is **not** traced. The canonical HUD full frames draw the English `BT:` (242),
so the English block is active; the German `BZ:` (252) is not drawn.

## Layout of the digit sprites (little-endian u32 words)

| Word | Meaning |
| --- | --- |
| 0 | `rows` (the height) |
| 1 | `width` |
| 2 | `X`, unexplained |
| 3 .. 2+h | `h` offsets: start of rows `0..h-1`; the last row ends with the resource |

Each row is a list of byte pairs `(x, v)`: pixel `x` (absolute from the left of the row), `v = alpha << 5 | (run - 1)`.
Coverage is `8 - alpha` of 8 (alpha 0 = solid).

## Palette run images (resources 227 and 228)

**Static** (`FUN_0043e710`, `0x43e7c1..0x43e8da`; `FUN_0043fd70`) and
**observed** frames, executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

A type-1 image is: u32 type, width, height, byte size, conversion flag; u16
colour count; that many RGB565 colours; then u16 words with the colour index in
the low bits (as many bits as the count needs) and run length minus one above.
Resource 227 is the 640x20 status strip. Resource 228 is a set: u32
`0x03025241`, u32 count, count runtime pointers, then type-1 images (eleven
50x6 health-bar frames). Type 0 and the other sets (229..232) are not decoded.
Implementation: `decode_hud_image`, `decode_hud_image_set`; test
`time-trial-hud`.

## Implementation

`mcr::formats::decode_hud_sprite` (`include/mcr/formats/asphalt_duell_hud_sprite.hpp`),
`mcr::render::hud_draw_sprite` (`include/mcr/render/time_trial_hud.hpp`) and the viewer's HUD use the
decoded digits when the local DAT is present; letters, colons and the minimap stay on placeholders.
`tests/formats/hud_sprite_test.cpp` uses a synthetic sprite and, when present, the local resources.
