---
title: "Resource 139 Structure Specification"
summary: "Structural decoding of archive resource 139 with confidence limits; semantic role unknown."
category: specification
status: current
tags:
  - format
  - resource-139
---

# Asphalt Duell resource 139 structure

## Scope and confidence

This specification covers resource ID 139 in the hash-pinned Asphalt Duell
archive only:

- Archive SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Resource extent: offset `295859737` (`0x11a27619`), length `8757` bytes

The byte structure and consumption path are observed in Ghidra and validated
against the complete local payload. Its semantic resource type is unknown.
Although a 16-bit color conversion path exists, this does not prove that the
resource is an image, sprite, texture, palette, or menu element.

## Observed layout

All integer fields are little-endian. Offsets are relative to the start of the
resource.

| Offset | Size | Observed content | Status |
| --- | ---: | --- | --- |
| `0x00` | 24 | Six `u32le` header words: `(16, 32, 32, 0, 0, 10)` | Words 0 and 2 control the parser's group and row loops; meanings of the other words are unknown |
| `0x18` | 64 | Sixteen 32-bit slots | The parser skips this region before row data. Runtime pointer slots are populated while parsing; file values are not assigned meanings |
| `0x58` | variable | Row data | Starts after the 24-byte header and 64-byte slot area |

The parser visits 16 groups, with 32 rows per group, for 512 rows total. A row
is encoded as:

```text
u8 record_count
record_count * record[3]
```

Each three-byte record is:

| Record offset | Size | Observed use |
| --- | ---: | --- |
| `+0` | 1 byte | Preserved by the color-conversion path; meaning unknown |
| `+1` | 2 bytes | Read as `u16le` and converted using source masks `0xf800`, `0x07e0` and `0x001f` |

The count byte controls how many three-byte records the parser consumes for
that row. No coordinate interpretation is established for the first record
byte or for the row position.

## Local specimen results

The bounded decoder consumed the full `8,757`-byte entry with no trailing
bytes. It found 512 rows and 2,719 records. Counts ranged from 0 to 14, with
167 zero-count rows. These are observations of this one resource, not general
limits for other resource IDs or editions.

## Decoder contract

`include/mcr/formats/asphalt_duell_resource139.hpp` exposes
`decode_asphalt_duell_resource139(std::span<const std::byte>)`. The decoder:

- Performs no file I/O and has no Windows, SDL, or graphics dependency.
- Reads explicit little-endian words and exposes bounded row and record views.
- Requires the observed 16-group and 32-row shape.
- Checks the header, slot area, every row count and record span, and exact end
  of input.
- Preserves unknown header words and the first byte of each record without
  interpreting them.
- Reports typed errors for truncation, unexpected loop counts, and trailing
  bytes.

The decoder returns the source 16-bit value; it does not convert display
pixels or export an image. Tests use synthetic fixtures. The local asset test
reads only the index and resource 139 and skips when the local archive is
absent.

## Remaining unknowns

- Header words 1, 3, 4 and 5 have no established semantic names.
- The sixteen file slots' values and relationship to the runtime pointer table
  are not understood.
- The first byte in each record and row positions have no confirmed coordinate
  meaning.
- The resource's visible role and the downstream drawing operation are
  unresolved.
- No track or vehicle resource has been identified.

See the [resource-139 evidence note](../analysis/evidence/RESOURCE-139.md) for
the Ghidra references and validation details.
