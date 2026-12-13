---
title: "Asphalt Duell Course World Payload"
summary: "Course tile-map row/cell index, height/triangle prefix, and partially recovered visible tile-pattern bitstream with one camera-state raster comparison."
category: specification
status: current
tags:
  - asphalt-duell
  - course
  - height-field
  - geometry
  - tile-raster
---

# Asphalt Duell course world payload

This specification covers the bounded course-map row/cell index, height and
triangle prefix, and one compressed-pattern stage used by the original course
background renderer. The native compositor now feeds resource header word 2
into pattern-lookup generation and follows the visible map traversal. It
matches 294,400 of 294,400 pixels in one captured course-0 background state;
other camera positions, clip bounds and resources remain unverified.

## Scope and confidence

This specification covers the prefix of the resource passed to
`FUN_0044c6f0` (RVA `0x4c6f0`) that contains a regular float height grid and a
float-vertex / 28-byte-face table. It applies to the canonical Asphalt Duell
build only:

- `AsphaltDuell.exe` SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

Resources 0, 1, and 2 are tied to three observed race courses by the runtime
owner field and exact live visibility-grid matches (see the
[MCR-06 course selector evidence](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-loader-resource-id-matches-all-three-live-course-grids)).
The static loader builds an object with both a height-sample pointer and a
separate vertex/face representation. The latter is used by course spatial
queries during initialization and the vehicle update path. Its precise role in
the original drawing pipeline is **unknown**. The viewer therefore calls it
course spatial geometry and displays its source triangles diagnostically; it
does not label the triangles as the original road renderer.

The layout below is supported by instruction-level analysis and successful
decoding of all three canonical resources. It is a partial format: the eight
header words, 41-word metadata prefix, fourth face word, remaining face bytes,
and resource suffix are not fully interpreted. The visibility-grid layout is
specified separately in
[ASPHALT-DUELL-VISIBILITY-MAP.md](ASPHALT-DUELL-VISIBILITY-MAP.md); its
selected-resource role and relationship to every renderer remain bounded by
the evidence there.

## Layout

All integer values are little-endian. Offsets are relative to the start of the
course resource. Let `word[i]` name the eight 32-bit header words.

| Field | Interpretation and evidence |
| --- | --- |
| `word[2]` | 32-bit course palette parameter copied by `FUN_0044c6f0` to object `+0x37f8`, then passed as a signed 16-bit value to `FUN_00407080`; captured course-0 value is 64. |
| `word[3]` | Resource-relative offset to the flattened signed tile-pattern offset list used by the map rows. |
| `word[4]` | Resource-relative offset to the 512 signed minimum-column values, followed by 512 signed maximum-column values at `+0x800`. |
| `word[5]` | Resource-relative offset to the per-cell visibility span-pointer table. Its end also anchors the geometry-prefix lookup below. |
| `word[6]` | Number of per-cell visibility span pointers. The geometry-prefix lookup also uses this count to find the table end. |
| other header words | Retained; their meanings are outside this specification. |

## Course tile-map rows and cells

`FUN_0044c6f0` (RVA `0x4c6f0`) constructs 512 map rows. `word[4]` points to
512 signed 32-bit minimum columns, immediately followed by 512 signed
32-bit maximum columns. A negative minimum marks an empty row. For a
non-negative minimum with `maximum >= minimum`, the row consumes
`maximum - minimum + 1` signed 32-bit values from the flattened list at
`word[3]`, in row order. A negative cell value is empty; a non-negative value
is a resource-relative offset to a compressed tile-pattern stream.

The stream has no length field in the map cell. The portable view therefore
returns the pattern offset and the bounded remainder of the course payload;
the tile bitstream decoder consumes only the fields it understands. This
layout is tied to the pinned build and is supported by loader instructions,
the 50-candidate local resource audit, and two exact course-0 runtime pattern
matches. See the [MCR-07 evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md)
for instruction addresses and the run identity.

The geometry loader computes `table_end = word[5] + 4 * word[6]`, reads a signed
relative value at `table_end + 4`, and computes
`geometry_base = table_end - 0xf8 + relative`. At
`geometry_base + 0x100` is a 32-bit opaque-prefix record count. The records
begin at `geometry_base + 0x104` and use a 28-byte stride. The next 32-bit
word after those records is the height-grid dimension `N`, followed by `N*N`
IEEE-754 single-precision samples in row-major order.

After the samples is a 41-word metadata prefix. Word 39 is the packed RGB
course color loaded to the course object at `+0x3818` by `0x44c948..0x44c95f`;
the renderer uses it for the solid ground-shadow mode. In a captured world-41
Fun run it is `0x787671`, producing RGB565 shadow color `0x2924` after each
component is divided by three ([evidence](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#original-solid-shadow-and-aligned-laser-frames-rounds-108110)).
Other prefix words have separate documented uses. The next four-byte
aligned position begins five 32-bit geometry words:

| Index | Current interpretation | Evidence boundary |
| ---: | --- | --- |
| 0 | Unknown marker, retained. |
| 1 | Face-grid dimension. The original query bounds against this count. |
| 2 | Face-grid cell size. The original face query divides coordinates by it. |
| 3 | Height-sampler half extent `E`. The sampler adds `E` and scales by `2E`. |
| 4 | Vertex count. |

The words are followed by `vertex_count` triples of 32-bit floats, then a
32-bit face count and that many 28-byte face records. The first three signed
16-bit words of each record index the vertex array. The fourth signed word has
an observed query role: `FUN_0044d300` (RVA `0x4d300`) checks it as signed at VA
`0x44d3b2`; a negative value enables three directed edge-side tests for that
record. This does not identify the word as winding, material, or a normal
flag. Bytes `+8..+27` remain opaque in the C++ view. The per-frame candidate
collector `FUN_0044c4c0` (RVA `0x4c4c0`) also tests and sets byte `+0x10` while
deduplicating candidates, then clears the temporary marks on its normal exit
(VAs `0x44c5be–0x44c628`). The parser preserves the original resource bytes and
does not reproduce these in-memory query writes.

The same loader also connects the course resource to the visibility-grid
payload: `word[7]` points to its five-word descriptor, `word[5]` to its
per-cell span-pointer table, and `word[6]` supplies the cell count. The loader
stores the descriptor's trailing cell-byte array at course-object `+0x27b0`,
the span-pointer table at `+0x27b4`, and `max_tile_x - min_tile_x` at `+0x27d4`
for `FUN_0044c0c0`. This field mapping and the packed-grid format are detailed
in [ASPHALT-DUELL-VISIBILITY-MAP.md](ASPHALT-DUELL-VISIBILITY-MAP.md) and the
[MCR-10 skid evidence](../analysis/evidence/MCR-10-VEHICLE-PHYSICS.md#original-skid-raster-and-persistence-path).

## Coordinate and query behavior

`FUN_0044cf80` (RVA `0x4cf80`) reads `N` from object offset `+0x3848` and `E`
from `+0x3f4c`. Its x87 instructions at VAs `0x44cf94–0x44cfbe` compute the
two sample coordinates as `(coordinate + E) * N / (2 * E)`, then pass each
through `FUN_00451f30` (RVA `0x51f30`). It accepts only indices below `N-1`
and bilinearly samples the float array at `+0x384c`. The exact conversion and
edge behavior inside `FUN_00451f30` is not reconstructed by this decoder.

The native diagnostic view places sample `(row, column)` at
`x = -E + column * (2E/N)`, `y = -E + row * (2E/N)`, with the decoded sample
as vertical display height. For the observed resources, `N=64` and `E=15`.
This placement uses the spacing implied by the sampler transform; it is not a
claim about original rasterization or about how the game closes the positive
edge of the grid.

`FUN_0044c640` (RVA `0x4c640`) divides the first two query coordinates, after
adding `E`, by geometry word 2, bounds them by geometry word 1, then reads
face-cell data. In all three decoded resources, word 1 is 32 and word 2 is
`0.9375`, which spans the observed 30-unit width (`2E`).

`FUN_00421d70` (RVA `0x21d70`) calls this lookup at VA `0x421db4`, tests the
sample against the three indexed triangle edges, and calls `FUN_00409ee0`
(RVA `0x9ee0`) for candidates passing those tests. Its returned float is
compared with the sample's third coordinate at `0x421e7e–0x421e8e`; the
selected face byte at `+0x0c` is stored in the sample record at `+0x1a`.
Static disassembly shows the helper reading the indexed XYZ values and using
the supplied first two coordinates to derive its result. This supports a
triangle third-coordinate interpretation, but no live point/face pair has
been captured and the result has not been matched with the original frame.

For DAT resource 0, the first face record begins at payload offset `0x2d33f4`
and starts `(0, 1, 2, 32)`. Its three indexed vertices are
`(-0.6208971, -2.25, 0)`, `(0.3791029, -2.25, 0)`, and
`(-0.6208971, -2.75, 0)`. This is a source-data example only; it is not proof
that a particular runtime sample selected face 0.

The native viewer maps each face's first three indices to a triangle at the
source float coordinates. It computes display normals and assigns a fixed
orange diagnostic color. The terrain elevation ramp, generated normals,
triangle color, axes, and free-camera projection are viewer conveniences;
they are not decoded game materials.

## Observed canonical resources

| DAT ID | Bytes | Height grid | Elevation range | Vertices | Faces |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 3,088,384 | 64 x 64 | `[-0.425, 1.2813653]` | 268 | 270 |
| 1 | 4,026,544 | 64 x 64 | `[-0.1798077, 1.2924515]` | 458 | 558 |
| 2 | 3,430,440 | 64 x 64 | `[-1.1442307, 1.1745133]` | 452 | 542 |

The indexed vertex coordinates have separate ranges from the height-grid
samples above:

| DAT ID | X range | Y range | Third-coordinate range | Nonzero third-coordinate vertices |
| ---: | ---: | ---: | ---: | ---: |
| 0 | `[-6.3791, 6.3791]` | `[-5.7500, 5.7500]` | `[0, 0]` | 0 / 268 |
| 1 | `[-8.3182, 8.3182]` | `[-7.9483, 7.9483]` | `[0, 1.25]` | 80 / 458 |
| 2 | `[-5.4825, 5.4825]` | `[-7.9007, 7.9007]` | `[0, 0.25]` | 44 / 452 |

These are source-float bounds, not calibrated world units or proof of rendered
terrain height. The original query path compares a value derived from a
candidate face with the sample's third coordinate; runtime parity remains
unverified.

All three report half extent 15, face-grid dimension 32, and cell size 0.9375.
All triangle indices fall within the decoded vertex array. Resource identity
does not imply that every later resource section or every face field is
understood.

## Implementation and validation

The portable decoder is
[`asphalt_duell_course.hpp`](../include/mcr/formats/asphalt_duell_course.hpp)
and `src/formats/asphalt_duell_course.cpp`. It bounds the payload, relative
pointer arithmetic, map rows and cells, counts and extents; rejects invalid
active triangle indices and out-of-range map pattern offsets; and preserves
unknown fields. Synthetic parser, malformed-input, geometry-preparation and
camera checks live in `tests/formats/course_payload_test.cpp`. The optional canonical
asset test checks all 50 selector-table candidates. Canonical resources are loaded by
`mcr_track_viewer` from the user-supplied local DAT file. The viewer does not
hash that file at runtime; verify the canonical SHA-256 before use.

Static call relationships, runtime resource selection, visual evidence and
reproduction commands are recorded in the
[MCR-07 course-world evidence note](../analysis/evidence/MCR-07-COURSE-WORLD.md).
The visibility-grid subset remains specified separately in
[ASPHALT-DUELL-VISIBILITY-MAP.md](ASPHALT-DUELL-VISIBILITY-MAP.md).

## Visible tile-pattern bitstream (partial)

### Evidence boundary

The pinned executable's `FUN_00406f10` (RVA `0x6f10`) calls
`FUN_00406b20` (RVA `0x6b20`) before palette setup and tile drawing. The
wrapper initializer at RVA `0x6fa0` sets the pattern group count to 24. Runtime
buffers and instruction references are recorded in the
[MCR-07 course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).

### Decoded framing

For one encoded pattern span:

1. Byte 0 is a prefix-word count `N`.
2. Skip `1 + 2 * N` bytes to reach the bitstream.
3. Decode 24 groups. Each group contains a signed 10-bit seed, a 4-bit run
   count, then that many residuals. Each residual starts with a 2-bit selector
   `S`, followed by a signed payload of `2 + 2 * S` bits. Fields are read
   most-significant-bit first.

The portable decoder retains each group as `seed_value`, `run_count`, and
`residual_values`. These names describe recovered fields only; they do not
assign texture, height, or color meaning. The implementation bounds input
length and rejects truncated prefixes and bitstreams.

### Observed sample and limits

For course resource 0 in isolated run `20261105T042318Z-2116696`, a 1,024-byte
pattern and the first 512 bytes of the game's decoded helper buffer were
captured locally. Portable C++ decoding matches the first 256 signed 16-bit
values exactly. The original buffer capture is a prefix, so this comparison
does not independently verify every output word.

The game next builds a 768-byte working-color buffer and uses a 131,072-byte
lookup table before writing RGB565 pixels. Portable code implements
`FUN_00406da0` and the full-tile `FUN_004073c0` path, constructs the default
palette swizzle from the owner constructor, and resolves RGB565 masks to
pixel-format shifts and widths. The compositor supplies the course parameter
from resource header word 2; it uses the RGB565 masks observed in the captured
DirectDraw mode. The generated tables and one full tile match a captured
course-0 state; one top-left `FUN_00407610` clipped call also matches its 99
visible pixels. The camera-driven map loop is connected to the viewer. Its
640×460 output matches all 294,400 captured background pixels after fixing
cumulative prefix destinations. Each prefix word advances the previous
halfword destination by its low 14 bits, including negative no-write entries;
nonnegative entries write zero or 0xffff according to bit 14. Other camera positions, clip bounds,
display formats and additional track resources remain open. A background
comparison at one state does not establish the complete race scene.
