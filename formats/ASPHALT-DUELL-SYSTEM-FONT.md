---
title: "Asphalt Duell System Bitmap Font Specification"
summary: "Layout of the GDATA CGSYSTEMFONT6/8 PE resources: 4-bit antialiased glyphs with a 256-entry metrics table."
category: specification
status: current
tags:
  - format
  - font
  - pe-resource
---

# Asphalt Duell system bitmap font

## Scope and confidence

- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- Source: PE resources of type `GDATA` named `CGSYSTEMFONT6` (9646 bytes) and `CGSYSTEMFONT8`
  (12432 bytes), language 1031. The loader at `0x425f40` calls `FindResourceA`/`LoadResource`
  with the strings at `0x463b84` / `0x463b94` / `0x463ba4` and registers each blob with
  `FUN_0043ed20`, which requires the u32 at `+0x10` to equal 4.
- Observed: layout below, from the binary bytes and `FUN_0043ed20`'s table walk
  (record fields at `+0x0`, `+0x8`, `+0xc` are folded into maxima). Decoding the glyph bitmaps
  of `A` and `0` produced legible antialiased shapes. Inferred: the field names.
- Not established: which on-screen text uses these fonts. The race HUD digits in original screenshots
  are much larger and italic, so they come from another resource; the system fonts are probably UI/menu text.

## Layout (little-endian)

| Offset | Size | Meaning |
| --- | --- | --- |
| `0x00` | 5 x u32 | header `{20, line_a, line_b, line_c, 4}`; `20` is the table offset, `4` the format tag. Font 6: `14, 12, 11`; font 8: `18, 16, 14` |
| `0x14` | 256 x 20 bytes | glyph records `{width, spacing, height, y_offset, data_offset + 5120}` indexed by byte value; empty glyphs (for example space) have `height = 0` and keep a width |
| `0x1414` | rest | pixel data: `width * height` 4-bit coverage values per glyph, row-major, high nibble first; a glyph starts at byte `data_offset - 5120` |

Digits are 8 x 8 pixels in font 6 (`y_offset` 2) and 10 x 10 in font 8 (`y_offset` 3).
The original string-width routine at RVA `0x3ef30` sums each record's width
and spacing (`0x43ef52..0x43ef61`); the text loop at `0x43f040..0x43f067`
advances by the same sum. The bitmap draw at `0x43f104` starts at the supplied
pen position without adding spacing to the glyph's X coordinate. This corrects
the earlier inferred `x_offset` interpretation. The RGB565 text blend at
`0x43f181..0x43f23e` is not yet reproduced by the SDL path.

## Implementation

`mcr::formats::decode_system_font` (`include/mcr/formats/asphalt_duell_system_font.hpp`) parses a blob
that the user extracts locally into the ignored `extracted/asphalt-duell/resources/`; `tests/formats/system_font_test.cpp`
checks it with a synthetic font and, when present, the local resource. Fonts are not committed.
