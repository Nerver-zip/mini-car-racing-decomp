# Asphalt Duell mode resource payload view

This specification describes the bounded prefix consumed by
`FUN_00417ae0` (RVA `0x17ae0`) in the hash-pinned Asphalt Duell executable.
The C++ parser is a structural reader, not a complete resource decoder. The
model/variant lookup that selects IDs 253–356 for per-driver records is
specified in the [vehicle resource map](asphalt-duell-vehicle-resource-map.md).
See the [MCR-04 evidence note](../analysis/evidence/mcr-04-semantic-resource-reconstruction.md)
for Ghidra references, local archive checks, and unresolved semantics.

All integers are little-endian. The parser accepts mode words 0 and 1. It
retains the fixed header words, records, palette values, texture sample spans,
and any bytes left after the last texture without assigning names to unknown
fields.

## Layout consumed by the observed function

| Region | Mode 0 | Mode 1 | Interpretation |
| --- | ---: | ---: | --- |
| Header | 9 dwords | 10 dwords | Last dword is the vertex count; other header words are preserved opaque |
| Vertices | `count × 12` bytes | `count × 12` bytes | Three 32-bit values per vertex, interpreted as IEEE-754 floats |
| Face count | 1 dword | 1 dword | Number of following fixed-size face records |
| Face records | `count × 32` bytes | `count × 32` bytes | Four signed 16-bit vertex indices followed by 24 opaque bytes |
| Palette count | 1 dword | 1 dword | Number of following 32-bit palette entries |
| Palette entries | `count × 4` bytes | `count × 4` bytes | Values passed to a color-conversion helper downstream |
| Texture count | 1 dword | 1 dword | Number of following texture records |
| Each texture | 12-byte header + `width × height` bytes | Same | Width, height, one opaque dword, then one byte per sample |
| Remaining bytes | preserved | preserved | Cursor remainder; semantic role unknown |

The layout records the cursor progression observed in `FUN_00417ae0`. A
successful parse means only that these bounds fit inside the supplied span. It
does not prove that the payload is a renderable mesh, that vertex indices have
the same meaning in every consumer, or that a palette entry is a display-ready
color.

## Parser limits

- Maximum payload: 64 MiB.
- Maximum palette count: 1,048,576 entries.
- Maximum texture count: 4,096 records.
- Each table and texture sample span is checked against the input size before
  it is exposed.
- Accessors return no value when the requested index is out of bounds.
- Texture sample spans and record opaque fields borrow the input storage; keep
  the original payload alive while using the parsed view.
- The parser preserves trailing bytes and does not attempt pointer rebasing,
  decompression, color conversion, or rendering.

The constants are defensive parser limits, not limits attributed to the
original executable.
