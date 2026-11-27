---
title: "Asphalt Duell type-1 frontend image payload"
summary: "Bounded inferred decoder for the palette and run stream in six pinned frontend image resources."
category: specification
status: in-progress
tags:
  - format
  - frontend
  - image
---

# Asphalt Duell type-1 frontend image payload

## Scope and evidence

This parser applies to resources 140-144 and 153 in the pinned
`datfile.dat` (`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`),
paired with `AsphaltDuell.exe`
(`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`). Do not
transfer the inferred encoding to another build without rechecking its files.

The observed resource headers are type `1`, dimensions `(640, 480)` for IDs
140-152, 154, 157 and 182-189, and `(126, 79)` for 153, with the final
header word equal to the resource byte size. A zero u32 follows. The data
then contains a 16-bit palette count at offset 20 and that many little-endian
16-bit values starting at offset 22, followed by little-endian
16-bit tokens. Choosing
`index_bits = max(1, bit_width(palette_count))`, the token's low `index_bits` as the
palette index, and its remaining high bits plus one as a run length yields
only in-range palette indices and these pixel counts:

| Resource | Canvas | Palette entries | Encoded pixels | Canvas pixels left |
| --- | ---: | ---: | ---: | ---: |
| 140 | 640×480 | 12,184 | 307,200 | 0 |
| 141 | 640×480 | 1,189 | 307,200 | 0 |
| 142 | 640×480 | 5,331 | 307,200 | 0 |
| 143 | 640×480 | 5,434 | 307,200 | 0 |
| 144 | 640×480 | 7,595 | 307,200 | 0 |
| 153 | 126×79 | 467 | 9,954 | 0 |

Resource 140 is directly loaded by the main-menu builder `FUN_0042df30` (RVA
`0x2df30`) from DAT ID `0x8c`. The candidate decode contains the same logo,
road, cars, and explosion composition as the English Main capture in run
`20261127T082255Z-933465`. Its color-table set overlaps the colors in the
captured frame. On the English Main capture in run
`20261126T191049Z-358870`, RGB565 expansion compared over x=190..629 and
y=0..479 has mean absolute error 0.514 per channel; 99.915% of pixels differ
by at most one level in each channel. This includes the captured pointer.
The remainder and display conversion have not been reconciled.

The width equals `ceil(log2(palette_count))` unless the count is a power of
two, where it is one bit wider. This was corrected using `AR` bank frames with
palette counts 2, 128 and 512 (DAT 170, 172, 176, 177, 228): only the wider
index fills exactly `width * height` pixels, and the decoded garage art matches
the original captures. The six 640x480/126x79 results above are unaffected.

## Native parser behavior

`decode_asphalt_duell_frontend_image` bounds dimensions to 640×480, palette
size to 16,384, verifies the byte-size field, checks each palette index and
prevents any run from exceeding the output canvas and requires a complete
canvas. All six observed streams fill their declared dimensions. The previous
24-byte header interpretation skipped the first palette entry and first token.

The format is still inferred. No x86 routine has yet been tied to this exact
token interpretation, and the decoded result has not passed a full-frame
comparison. The main-menu image must not be described as pixel-faithful until
the original display path, color handling, and tail behavior are recovered and
compared.
