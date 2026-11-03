---
title: "Mode Resource Payload Specification"
summary: "Bounded structure of the mode resource payload read by FUN_00417ae0: vertices, face records, palettes, textures and group bytes."
category: specification
status: current
tags:
  - format
  - mesh
  - vehicles
---

# Asphalt Duell mode resource payload view

This specification describes the bounded prefix consumed by
`FUN_00417ae0` (RVA `0x17ae0`) in the hash-pinned Asphalt Duell executable.
The C++ parser is a structural reader, not a complete resource decoder. The
model/variant lookup that selects IDs 253–356 for per-driver records is
specified in the [vehicle resource map](ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md).
See the [MCR-04 evidence note](../analysis/evidence/MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md)
for Ghidra references, local archive checks, and unresolved semantics.

All integers are little-endian. The parser accepts mode words 0 and 1. It
retains the fixed header words, records, palette values, texture sample spans,
and any bytes left after the last texture without assigning names to unknown
fields. Coordinate words are exposed as signed 32-bit integers: native code
subtracts loaded vertex words and feeds those integer differences through
x86 `FILD` instructions in `FUN_004155b0`; the generated-vertex path stores
integer results from `__ftol`. The three field names in C++ preserve tuple
order, while world-axis orientation and units remain unknown. The earlier
float-bit interpretation was incorrect.

## Layout consumed by the observed function

| Region | Mode 0 | Mode 1 | Interpretation |
| --- | ---: | ---: | --- |
| Header | 9 dwords | 10 dwords | Last dword is the vertex count; other header words are preserved opaque |
| Vertices | `count × 12` bytes | `count × 12` bytes | Three signed 32-bit coordinate words per vertex |
| Face count | 1 dword | 1 dword | Number of following fixed-size face records |
| Face bytes `+0..+7` | 8 bytes | 8 bytes | Four signed 16-bit vertex indices; byte `+27` gives the number of active corners |
| Face bytes `+8..+23` | 16 bytes | 16 bytes | Four packed dwords holding signed 16-bit coordinate pairs. In the textured scanline path, low halves supply U at 1/256 texel and high halves supply V at 1/64 texel. |
| Face bytes `+24..+26` | 3 bytes | 3 bytes | Red, green, and blue source bytes are truncated to DirectDraw channel widths before flat-face shading; the light level remains separate |
| Face byte `+27` | 1 byte | 1 byte | Corner count: observed values are 3 or 4 across all 104 mapped assets |
| Face byte `+28` | 1 byte | 1 byte | Copied to the internal face and interpreted as signed; nonnegative values select a texture descriptor and negative values take the flat-color branch. `255` is the canonical flat sentinel. |
| Face bytes `+29..+30` | 2 bytes | 2 bytes | Copied as a 16-bit field; meaning unknown |
| Face byte `+31` | 1 byte | 1 byte | Preserved in the source view; not copied by `FUN_00417ae0` |
| Palette count | 1 dword | 1 dword | Number of following 32-bit palette entries |
| Palette entries | `count × 4` bytes | `count × 4` bytes | Values passed to a color-conversion helper downstream |
| Texture count | 1 dword | 1 dword | Number of following texture records |
| Each texture | 12-byte header + `width × height` bytes | Same | Width, height, one opaque dword, then one byte per sample |
| Remaining bytes | preserved | preserved | Mode 0 remains opaque. In canonical mode-1 vehicle payloads, the remainder is exactly one byte per face; MCR-06 traces these bytes as component-group selectors copied to native object `+0x4c`. |

The layout records the cursor progression observed in `FUN_00417ae0`. Its
32-byte face record is exposed as a bounded view with named raw fields and the
full source byte span. Only the first three or four indices, according to the
observed corner-count byte, define the face. The fourth index is not globally
unused: 39 quad records in the 104 canonical assets use it. The MCR-06 static
trace identifies each low halfword in `+8..+23` as signed U at 1/256 texel and
each high halfword as signed V at 1/64 texel. The parser still retains the
original packed words without normalizing them. See the
[MCR-06 appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md)
for the address mask, palette ramp, and rendering limits. A successful parse
means only that these bounds fit inside the supplied span. It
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
- Texture sample spans and face source-byte spans borrow the input storage; keep
  the original payload alive while using the parsed view.
- The parser preserves trailing bytes and does not attempt pointer rebasing,
  decompression, color conversion, or rendering.

In the 104 mapped canonical assets, the post-texture remainder is one byte per
face. For this exact shape, `component_group_id(face_index)` exposes the byte
without changing the preserved encoded span. Other payload shapes and mode 0
remain opaque. The loader copies these bytes to object `+0x4c`; MCR-06 traces
the component builder that selects matching face subsets. Group names and a
wheel binding remain unknown. The bounded parser and the earlier MCR-04
resource-slot review do not make executable-wide claims; see the
[MCR-06 evidence note](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md#embedded-meshes-and-wheel-status) and the
[MCR-04 resource review](../analysis/evidence/MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md#geometry-and-native-bounds-correlation).
`AsphaltDuellMeshPayloadView::vertex_bounds()` computes min/max
from the three signed coordinate words in the source payload. Native
preparation copies them to 28-byte records, then the mode-1 path recenters
coordinate words 1 and 2 before `FUN_00417830` scans the first two words for
object bounds. `FUN_00417950` returns those bounds multiplied by
`0.000390625`, and `FUN_00408110` uses the results to derive per-driver
extents. Since the mode-1 adjustment leaves word 0 unchanged, the raw first
axis bounds for resource 266 (`-191..192`) predict the native first pair
`-0.074609375..0.075`. The second pair is shifted and cannot be compared to
the raw bound without the object-specific recentering input. The C++ parser
does not reproduce that native transform or write the native object fields.
Evidence and the exact function path are recorded in the
[MCR-04 evidence note](../analysis/evidence/MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md#geometry-and-native-bounds-correlation).

Within each 13-resource family, all nondefault variants change the palette
and texture sample bytes while keeping texture headers and trailing bytes
identical. Rows 0–6 also keep face records identical. In row 7, only face
bytes `+24..+26` vary within those records. These are observed byte-level
differences; the game meaning of the variants is not established.

The constants are defensive parser limits, not limits attributed to the
original executable.

## MCR-05 renderer boundary

`mcr::render::prepare_vehicle_mesh()` copies the signed source vertices and
active face fields into an owned CPU mesh, validates triangle/quad corner
counts and active indices, and constructs a stable triangle index list. Quads
use diagonal 0–2, producing `(0,1,2)` then `(0,2,3)`. A separate boundary-edge
list omits this triangulation diagonal. These are native-viewer preparation
rules; they are not asserted as the original renderer's internal submission
order.

The renderer applies a reversible viewer transform after parsing: subtract
the source bounds center and scale the largest extent to one. It keeps the
original signed integers alongside that transform. The camera fits transformed
bounds; no arbitrary coordinate adjustment is baked into the format parser.

`mcr::render::prepare_material_diagnostic()` owns copies of the raw palette
words and texture samples. The canonical executable's `FUN_00417ae0` loader
confirms that each one-byte texture sample indexes a four-byte palette entry.
`FUN_004153d0` confirms high/middle/low palette-byte order as red/green/blue
and constructs 32 intensity levels. The preview uses native integer conversion
with RGB565 masks recorded by the isolated Wine run at 640×480×16.
`FUN_00440fd0` calls `GetPixelFormat`, and that run's primary-surface trace
reports R=`0xf800`, G=`0x07e0`, and B=`0x001f`. These masks describe the
captured mode and driver; they are not a universal format guarantee.
`FUN_004142e0` supplies the per-face UV scales, descriptor binding, and
indexed-address mask. Nonnegative signed selectors index the descriptor table;
negative selectors follow the flat-color path through the prepared face-color
word. The viewer implements this traced binding and retains its wireframe,
atlas, grayscale, and raw-palette diagnostic modes. Exact native quad span
rounding and transformed light inputs remain unresolved.
See the [MCR-05 evidence note](../analysis/evidence/MCR-05-NATIVE-VEHICLE-RENDERER.md)
for the current investigation, render results, and remaining questions.
