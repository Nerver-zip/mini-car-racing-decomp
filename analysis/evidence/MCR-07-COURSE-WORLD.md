---
title: "MCR-07 Course World Evidence"
summary: "Course loader and tile-map evidence, exact runtime pattern correlations, portable tile raster stages, selector candidates, and remaining rendering work."
category: evidence
status: current
tags:
  - mcr-07
  - course
  - geometry
  - rendering
---

# MCR-07: course-world evidence

## Result

The primary MCR-07 objective is still open. The native viewer remains a
diagnostic height-field and triangle viewer; it does not yet reconstruct the
recognizable race environment. An isolated trace located the original course
background renderer and captured its 640 x 460 RGB565 output. Portable C++
now decodes the course-map row/cell index, a tile pattern, its working-color
buffer, and a full RGB565 tile. All 50 static selector-table candidates pass
the bounded map and geometry parser. Two course-0 map cells match the first
captured clipped and full tile patterns byte-for-byte. The standalone tile
path still matches its decoded prefix, working colors, both lookup tables,
256 full-tile pixels, and 99 pixels from one clipped edge tile. The default
16-entry palette swizzle is now reconstructed from the scene-owner constructor
and compared with the runtime helper bytes. RGB565 channel masks now resolve to
the captured helper shifts and widths. The course parameter is still supplied
from the runtime capture; other pixel formats, clip bounds, complete
camera-driven drawing, and native viewer integration remain open.

**Observed:** the pinned executable calls `FUN_0044bd80` before the generic
scene pass. That routine submits course tile patterns to `FUN_00406f10` and
`FUN_00406f50`; the traced RGB565 target contains a recognizable road,
markings, barriers, banners, starting gantry, terrain, and trees. For one
runtime tile, the portable `FUN_00406b20` decoder's first 256 decoded 16-bit
values, `FUN_00406da0`'s 768-byte working-color buffer, and all pixels from
`FUN_004073c0` match the original process and target exactly. The portable
lookup generators match both complete captured lookup buffers for that state.
Static instructions in `FUN_0044c6f0` establish the 512-row bounds table and
flattened cell-offset list, and the two course-0 cells selected by the
captured starting camera match their 1,024-byte runtime pattern buffers.

**Inferred:** the 28-byte indexed face table is a spatial-query representation
separate from the visible background raster in the captured scene. Its
complete role is not proven; the sampled renderer mesh used separate vertex
and face buffers.

**Unverified:** a source-derived native course scene, portable connection of
the course palette parameter to lookup generation, DirectDraw mask acquisition
outside the captured RGB565 mode, other clipped edges and camera states,
original materials and scenery outside the captured background,
selector-to-display name mapping, complete selectable-track coverage, and
original-versus-native visual comparison. No screenshot or runtime buffer is
used as a substitute for a portable implementation.

## Reference identity and runtime correlation

The inspected build identities are:

- EXE SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

The existing MCR-06 runtime samples select course resource IDs 0, 1, and 2
through scene-owner field `+0x414b0`; sampled live visibility grids match the
same DAT resources byte-for-byte. The three selected isolated started-race
runs include:

| DAT ID | Run ID | Local original capture |
| ---: | --- | --- |
| 0 | `20261103T134051Z-1461740` | `analysis/raw/runtime-traces/mcr03/followup/20261103T134051Z-1461740/screen.png` |
| 1 | `20261103T134648Z-1462921` | `analysis/raw/runtime-traces/mcr03/followup/20261103T134648Z-1462921/screen.png` |
| 2 | `20261103T143322Z-1469380` | `analysis/raw/runtime-traces/mcr03/followup/20261103T143322Z-1469380/screen.png` |

Those screenshots are ignored local observations. The resource-selection and
live-grid comparison details are in the
[MCR-06 stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-loader-resource-id-matches-all-three-live-course-grids)
and the [MCR-06 appearance evidence](MCR-06-VEHICLE-APPEARANCE.md).

## Static loader and consumers

All addresses below refer to the hash-pinned PE with image base `0x400000`;
RVA is VA minus `0x400000`. Ghidra instruction and call-graph exports are
kept locally under ignored `analysis/raw/mcr07-ghidra/`.

1. `FUN_0041dd00` (RVA `0x1dd00`) calls `FUN_0044c6f0` (RVA `0x4c6f0`) at VA
   `0x41e689`, passing a course-object destination at owner offset `+0x44c0`
   and the selected resource buffer. This locates the decoder in the course
   initialization path. The observed runtime resource ID comes from the
   separate `+0x414b0` course selection evidence above.
2. In `FUN_0044c6f0`, VA `0x44c8b5` adds the signed relative field to the
   `table_end - 0xf8` base. VA `0x44c8d8` reads the height-grid dimension,
   `0x44c90c` multiplies it by itself, and `0x44c918` stores the start of
   that float grid. VA `0x44c989–0x44c9a7` copies geometry words into object
   offsets `+0x3f40`, `+0x3f48`, and `+0x3f4c`; `0x44c9c0–0x44c9cc` reads the
   vertex count and stores the vertex pointer at `+0x3850`. The face pointer
   is stored at `+0x3854` at VA `0x44c9f9`, after the count at `+0x3f30`.
3. `FUN_0044cf80` (RVA `0x4cf80`) reads the height dimension at VA
   `0x44cf86`, loads the half extent at `0x44cf94`, and doubles it at
   `0x44cf9a`. Its x87 operations at `0x44cf9c–0x44cfbe` implement the
   `(coordinate + extent) * dimension / (2 * extent)` coordinate scale. It
   calls `FUN_00451f30` before bounds checks and bilinear reads from the
   stored sample grid. C++ does not reproduce this interpolation or the
   helper's float-to-index behavior.
4. `FUN_0044c640` (RVA `0x4c640`) adds the half extent and divides by the
   geometry cell size at VAs `0x44c648–0x44c667`, then checks the resulting
   coordinates against the face-grid dimension at `0x44c67e–0x44c686`. Its
   later accesses use 28-byte face records. `FUN_0044d300` (RVA `0x4d300`)
   is called from `FUN_004229f0` at VA `0x422d6e`; it queries `FUN_0044c640`
   on a 64 x 64 set of positions to prepare a face-cell lookup.
5. `FUN_0044c4c0` (RVA `0x4c4c0`) reads the same extent/cell-size/face
   fields. The call graph places it on the per-frame vehicle-update path in
   `FUN_004201b0` (RVA `0x201b0`) before calls to `FUN_0040a0a0` and
   `FUN_00409650`. This confirms an active spatial consumer; the exact
   gameplay meaning and whether this geometry is drawn remain open.

The course loader's geometry prefix is only one portion of the resource.
`FUN_0044c6f0` also reads visibility-related structures and other data that
this parser does not decode. The existing visibility specification and
MCR-06 runtime comparison remain separate evidence.

## Course map row/cell index and viewport traversal

Static instruction Evidence for the pinned executable:

- `FUN_0044c6f0`: `ev_c5dd9d1622b72b0b8fc5d997ce80cd9ca9173eff2e3e2ee1a610b2dc44f73b07`
- `FUN_0044bd80`: `ev_e7171df1431651c423ec3de86d5dc0d5d0dbb05748364409a39d2c24847acf66`

In `FUN_0044c6f0`, VA `0x44c6fd` sets the row loop count to `0x200`. The
instructions at `0x44c749–0x44c753` rebase header word 4 as the signed row
bounds array and header word 3 as the flattened cell-offset list. The first
512 minimum columns are copied into object `+0x810`; the next 512 maxima are
copied from bounds offset `+0x800` into object `+0x1010` (`0x44c758–0x44c7a3`).
Row cell pointers are stored at `+0x10`. A negative minimum marks an empty
row. For each other non-inverted range, the loader consumes
`maximum - minimum + 1` signed offsets in row order; negative offsets become
null cell pointers, and non-negative offsets are rebased by the resource
base (`0x44c7b2–0x44c88a`). A non-negative range with maximum below minimum
consumes no entries.

The portable course decoder represents these 512 rows and the flattened cell
offsets as bounded views. On the canonical local DAT, the optional asset audit
passed all 50 static candidates and counted 7,965 populated rows, 2,113,227
mapped cell slots and 2,069,287 non-null tile-pattern references. The audit
does not establish that all candidates are UI-selectable.

In `FUN_0044bd80`, instructions `0x44bdcf–0x44bde4` calculate the first tile
indices with signed floor division by 16. The y row range is clamped to
`0..511` at `0x44bdeb–0x44be37`. Row bounds and row pointers are read from the
loader-built object at `0x44be8d`, `0x44becf`, and `0x44bf41–0x44bf63`; cell
entries are selected by `column - minimum`. Fully contained 16×16 tiles call
`FUN_00406f10` at `0x44bfab`, while edge tiles use `FUN_00406f50` at
`0x44c034`. The address arithmetic implies a screen origin of
`(tile_column * 16 - camera_x, tile_row * 16 - camera_y)` for the observed
viewport. The loop is not yet implemented as a portable renderer.

The course-0 runtime trace in run `20261105T042318Z-2116696` logged viewport
`(0,0)..(639,459)`, pitch 640, and camera `(5143,1925)`. Thus the first
top-left clipped tile is row 120, column 321, at screen origin `(-7,-5)`;
the next captured full tile is row 121, column 322, at `(9,11)`. The decoded
resource-0 map cells point to offsets `0x13edcf` and `0x148224`; each
resource-relative pattern start matches its corresponding 1,024-byte runtime
pattern capture exactly. Reproduce the canonical resource and these local
capture comparisons with:

```sh
build/core/mcr_course_payload_asset_tests \
  extracted/asphalt-duell/datfile.dat \
  --runtime-capture analysis/raw/runtime-traces/mcr03/followup/20261105T042318Z-2116696
```

The signed tile-index arithmetic and these two map-cell correlations are
verified for this function state. Other camera positions, clipped edges,
lookup-input initialization and whole-frame output remain open.

## Visible course raster and tile decompression

All addresses below are for the pinned EXE and use image base `0x400000`.
The isolated run `20261105T042318Z-2116696` verified the canonical EXE and DAT
hashes and the headless Xvfb smoke check. It captured local-only artifacts
under `analysis/raw/runtime-traces/mcr03/followup/20261105T042318Z-2116696/`.

1. `FUN_004215c0` reaches `FUN_0044bd80` from two frame gates, with call VAs
   `0x421718` and `0x42176e`, before the generic scene call at VA `0x421880`.
   The course-0 trace observed the first call; VA `0x42171d` is immediately
   after it. The dynamic trace logged selected course resource 0 at the frame
   body and map call site.
2. `FUN_0044bd80` (RVA `0x4bd80`) resolves visible row/cell entries and calls
   the full-tile wrapper `FUN_00406f10` at VA `0x44bfab`, or the clipped wrapper
   `FUN_00406f50` at VA `0x44c034`. The trace observed both calls against the
   course object's tile helper and the same target surface.
3. `FUN_00406f10` (RVA `0x6f10`) calls `FUN_00406b20` at VA `0x406f18`,
   `FUN_00406da0` at `0x406f1f`, and `FUN_004073c0` at `0x406f42`. The clipped
   wrapper at RVA `0x6f50` uses the same decode and palette setup, then calls
   `FUN_00407610` at `0x406f96`. The wrapper returns at `0x406f47` or
   `0x406f9b`.
4. In `FUN_00406b20` (RVA `0x6b20`), VA `0x406b2d` reads the pattern's first
   byte and VA `0x406b33` skips `1 + 2 * prefix_word_count` bytes. Instructions
   `0x406b67–0x406b96` read a signed 10-bit seed and a 4-bit run count.
   Instructions `0x406bab–0x406bc9` read each residual using a 2-bit width
   selector and a signed payload of `2 + 2 * selector` bits. The wrapper
   initializer at RVA `0x6fa0` sets the group count to 24.
5. `src/formats/asphalt_duell_tile_pattern.cpp` implements this bounded
   bitstream stage as groups and retains the 16-bit prefix words. The
   synthetic regression test covers signed 2/4/6/8-bit residuals, prefix
   storage, and malformed input. The optional local runtime comparison also
   checks the captured 512-byte decoded prefix.
6. `src/render/asphalt_duell_tile_renderer.cpp` implements the working-color
   expansion in `FUN_00406da0` and the full-tile RGB565 conversion in
   `FUN_004073c0`. It reads the generated tables as explicit inputs and keeps
   SDL and filesystem access outside the renderer. The synthetic test covers
   signed residual addition, zero residuals, prefix remapping, bounds, and
   representative RGB565 output.
7. The runtime trace captured the encoded pattern (1,024 bytes), a clipped
   pattern (1,024 bytes), decoded sample prefix (512 bytes), working colors
   (768 bytes), pattern lookup (131,072 bytes), pixel-format lookup
   (1,048,576 bytes), palette inputs (64 bytes), pixel-format fields (24
   bytes), and full target (588,800 bytes). At VA `0x42171d`, the target was
   dumped after the course rasterizer
   and before generic scene drawing. The optional comparison command
   `build/core/mcr_course_tile_renderer_tests --runtime-capture
   analysis/raw/runtime-traces/mcr03/followup/20261105T042318Z-2116696`
   generated the pattern lookup using the constructor swizzle and captured
   course parameter, then generated the pixel-format lookup from resolved
   RGB565 masks. Both tables matched every byte: 131,072 bytes for the pattern
   lookup and 1,048,576 bytes for the pixel-format lookup. It also matched the
   512-byte decoded prefix, 768-byte working-color buffer, and all 256 pixels
   of the 16 x 16 tile at origin
   `(9, 11)` with pitch 640. GDB detached cleanly after capture; the bounded
   game process later ended with runner timeout status 124. All captured
   binaries and images remain ignored under `analysis/raw/`.
8. The pinned binary's `FUN_00406da0` instructions at VA `0x406dcc` sign-extend
   each seed; `0x406dd8–0x406ded` select its 8-dword row and add baseline
   `0x40804080`. Residual zero is skipped at `0x406e1e–0x406e21`; nonzero
   residuals use signed row offsets at `0x406e23–0x406e29`, add eight dwords
   at `0x406e2b–0x406e56`, then advance the residual plane at `0x406e59`.
   Optional halfword remapping is evidenced by `0x406e91–0x406eb5`. The
   portable code reproduces these operations with explicit little-endian
   reads and unsigned 32-bit wraparound.
9. `FUN_004073c0` clamps the first working-color channel and forms the
   pixel-format lookup base at `0x407510–0x40754a`. It reads four lookup
   channels at `0x407550`, `0x407563`, `0x407570`, and `0x40757b`, and writes
   the 2 x 2 RGB565 result at `0x40755a`, `0x407567`, `0x407574`, and
   `0x40758e`. The C++ routine reconstructs that full-tile walk and matches
   the runtime target for one sample. These instruction references are for
   the pinned EXE SHA-256 recorded above; the dynamic correlation is run
   `20261105T042318Z-2116696`.

10. `FUN_0044c6f0` calls `FUN_00407080` (RVA `0x7080`) at VA `0x44cc2b`,
    passing the short course field at object offset `+0x37f8`; the captured
    value is 64. `FUN_00406ed0` (RVA `0x6ed0`) derives the 16-entry palette
    remap from helper data at `+0x334` and writes its 32-byte result at
    `+0x374`, using the passed parameter in the indexed calculation.
    `FUN_00406bf0` (RVA `0x6bf0`) builds the 128 KiB pattern lookup from the
    palette inputs with x87 cosine-basis calculations and 256-row loops.
    `FUN_004070a0` (RVA `0x70a0`) fills the 1 MiB pixel-format lookup in a
    64×64×128 loop; it also initializes dimensions and auxiliary metadata not
    included in the portable generator. `FUN_00407770` (RVA `0x7770`) resolves
    mask positions and widths; the pure calculation is ported, while mask
    acquisition and DirectDraw setup remain outside the portable code.
11. The captured x87 control word at entry to `FUN_00406bf0` was `0x027f`
    (53-bit precision, round-to-nearest). The portable GNU x86 implementation
    sets those control-word fields temporarily, uses x87 `FPATAN`, `FSQRT`,
    and `FCOS`, then restores the prior control word. At `FUN_00451f30` (RVA
    `0x51f30`), instructions `0x451f3a–0x451f46` prepare a temporary x87
    control word, `FISTP` at `0x451f49` converts with round-toward-zero, and
    `0x451f4c` restores the saved word. The portable float-to-integer cast
    uses the same truncation rule. Hosts without the supported GNU x86 path
    report that exact lookup generation is unsupported.
12. `FUN_00406f50` calls the clipped helper `FUN_00407610` (RVA `0x7610`) at
    VA `0x406f96`, passing four clip bounds after decoding the pattern and
    preparing working colors. In `FUN_00407610`, the row bound is tested at
    `0x4076b9–0x4076c6`, the column bound at `0x4076e4–0x4076e6`, and a
    halfword pixel is stored at `0x407723`; the corresponding Ghidra assembly
    Evidence is `ev_79732c3dccdf60bf3b1786eabaa4c2774125bef196cda7459a93b561a5e79bbb`.
    The run log observed the first course-map clipped call in `FUN_00406f50`
    with target `0x2d1e712`, pitch 640, and bounds `(7, 5, 16, 16)`. The
    render surface began at `0x2d20020`; adding `5 * 640 + 7` RGB565 words to
    the clipped target pointer reaches that surface origin. Thus the observed
    crop covers 9×11 = 99 tile pixels, with tile origin `(-7, -5)`.
13. `draw_asphalt_duell_tile_rgb565_clipped` composes the checked full-tile
    result at a signed tile origin and writes only the selected half-open
    rectangle. Runtime comparison using the captured clipped pattern and
    final 640×460 target matched all 99 pixels. This validates one top-left
    edge crop only; other clip edges and the original helper's complete call
    sequence are not established.
14. `FUN_0041d9a0` (RVA `0x1d9a0`) calls `FUN_00406990` (RVA `0x6990`) at VA
    `0x41da19`, passing the scene course object at `owner + 0x44c0` and its
    tile helper at `+0x27dc`. In `FUN_00406990`, the loop at VAs
    `0x406a44–0x406a5a` reads sixteen `(x, y)` coordinate pairs and writes
    each sequence index to helper slot `y + 4*x` at `+0x334`. The assembly
    Evidence IDs are `ev_1e2f50e9946772b1e22d16c322a4237254f2687a56a68a38dc08e227c04ca7fa`
    and `ev_e5934da09efab47801ac844735d280a83ffc3a20651628df2968cdd38fbd0dd3`.
    `make_asphalt_duell_tile_palette_indices()` ports this bounded swizzle
    computation. The test compares its 16 dwords with
    `mcr07-tile-palette-inputs.bin` from run `20261105T042318Z-2116696`, then
    uses the computed mapping when regenerating the captured pattern lookup.
    This establishes the swizzle as constructor state rather than a field
    decoded from the course resource; other helper defaults are not ported.
15. `FUN_0041ed10` (RVA `0x1ed10`) forms and passes an initialization record
    containing three global channel-mask values to `FUN_004234f0`. The
    returned object is saved at owner `+0x16c8`. `FUN_0041fbf0` (RVA
    `0x1fbf0`) reads the object's mask fields at `+0x334`, `+0x338`, and
    `+0x33c`, then passes them through `FUN_0044bd50` and `FUN_00406fa0` to
    `FUN_00407770` (RVA `0x7770`). At `0x40779a–0x4077a7`, the helper derives
    each mask's first set-bit position with `FUN_004256f0`; at
    `0x4077a7–0x4077b4`, `FUN_00425710` derives its contiguous width and
    rejects masks with later set bits after a gap. The assembly Evidence IDs
    for `FUN_0041ed10`, `FUN_0041fbf0`, `FUN_0044bd50`, `FUN_00406fa0`, and
    `FUN_00407770` are respectively
    `ev_4c96eca1f067eff9d58e317be3e0b0735ee4162ab328266d0de2bfd1c21fa84d`,
    `ev_17b1bf59f708a70750e03fe65ffc2951264525e957b498e6a536e1ad05321792`,
    `ev_4e9c55566da89175f1d80fcd663b5d516cfdf0e55fa61e05d047c4ff325660a7`,
    `ev_64021dad71288e000ff7f5ef06e411fe7f15856c73a52bc73a95e4b33be8a8cf`,
    and `ev_df31c861844808a3d559cc5fc3e51ad2000f7342530f3c338b822043395f91b9`.
    In the same Wine run, the 640×480 DirectDraw surface is logged as RGB565
    with masks `0xf800`, `0x07e0`, and `0x001f`. The portable
    `make_asphalt_duell_pixel_format_fields()` maps those to shifts
    `(11, 5, 0)` and widths `(5, 6, 5)`. The runtime comparison asserts all
    six values against `mcr07-tile-format-fields.bin`, then generates the
    1 MiB lookup from them and matches every byte. This verifies the resolver
    for the captured RGB565 format. The mask arguments were not captured
    directly at this call site; this is a same-run correlation among the
    static mask path, DirectDraw log, and helper output, not a direct argument
    capture. Other display formats and DirectDraw acquisition remain
    unverified.

The exact comparison verifies one captured helper-input state, one full tile,
and one top-left clipped tile; it is not a full-resource render comparison.
The pattern lookup now uses the constructor-derived palette swizzle; its
course parameter is still supplied from the runtime capture (the course loader
copies resource header word 2 to object `+0x37f8`). The pixel-format lookup
uses masks from the captured RGB565 DirectDraw mode, resolved by the portable
field helper and compared against the six captured helper fields. Connecting
the parsed course parameter to the pattern generator and selecting format
masks in the native viewer remain open. Auxiliary initialization in
`FUN_004070a0`, the `FUN_0044bd80` tile loop, clip cases beyond the one
verified edge tile, and additional camera positions remain incomplete. The
native viewer does not yet display these source-derived pixels.

## Selector-table candidates

`FUN_0044ed60` (RVA `0x4ed60`) reads 12-byte triples from executable table
VA `0x46cbb8` for ordinary rows 0–7 and VA `0x46cf78` for row `-1`. The first
dword gives 40 distinct ordinary candidate IDs 0–39 (five per row, repeated
in slots 5–9), plus 10 row-`-1` candidates 41–50. ID 40 is absent from these
tables. The second and third dwords are retained as unresolved fields.

This is a static candidate inventory, not proof of the exact UI track count.
Strings include league labels and a runtime screenshot shows “Liga G” and
“Zufall”, but no complete row/slot-to-label or click-procedure correlation has
been made. Only resource IDs 0, 1, and 2 have isolated started-race captures
and runtime resource-selection evidence. All 50 table candidates pass the
hash-gated `course-candidate-local-asset` map/geometry parser and
geometry-preparation audit; only IDs 0–2 can be
opened by the current native diagnostic viewer. The per-candidate matrix is
in [MCR-07 track inventory](MCR-07-TRACK-INVENTORY.md).

## Canonical decode results

| DAT ID | Resource length | Grid | Height range | Vertices | Face records | Geometry metadata |
| ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 0 | 3,088,384 | 64 x 64 | `[-0.425, 1.2813653]` | 268 | 270 | half extent 15; grid 32; cell 0.9375 |
| 1 | 4,026,544 | 64 x 64 | `[-0.1798077, 1.2924515]` | 458 | 558 | half extent 15; grid 32; cell 0.9375 |
| 2 | 3,430,440 | 64 x 64 | `[-1.1442307, 1.1745133]` | 452 | 542 | half extent 15; grid 32; cell 0.9375 |

Every first-three face index is signed, nonnegative, and within its resource's
vertex count. The native viewer composes one height-field surface and all
source triangles. It uses a false-color height ramp, generated display
normals, a fixed orange triangle color, axes, and a diagnostic camera. These
choices aid inspection and are not recovered original rendering behavior.

## Native viewer and visual evidence

Build target: `mcr_track_viewer`. The viewer opens the user's local canonical
DAT path, loads resource 0 by default, and accepts resources 0, 1, or 2. It
shows the loaded resource ID, byte size, grid and mesh counts, elevation
range, and graphics implementation. Controls are WASD movement, Q/E vertical
movement, right-mouse look, Shift for faster movement, R to reset, keys 0–2
for resource selection, F wireframe, H height field, M triangle data, X axes,
and Escape to quit.

The ignored native captures produced during this milestone are
`analysis/raw/mcr07-ghidra/track0-default.png`, `track0-alt.png`,
`track1-default.png`, and `track2-default.png`. Track 0 was inspected from the
default and an alternate pose; the other two resources show distinct
height-field and triangle layouts. The PR uses GitHub-hosted attachments for
review; the local capture files are not committed.

Representative resource-0 original-game capture:
`analysis/raw/runtime-traces/mcr03/followup/20261103T134051Z-1461740/screen.png`.
It depicts the lush initial race environment. Resource 1's run capture shows
the distinct desert course. The original screenshots provide course identity
and visual context only; there is no frame-matched image or coordinate
comparison against the diagnostic viewer.

## Reproduction

With the canonical DAT mounted or copied under an ignored local directory:

```sh
sha256sum /run/media/nerver/Asphalt\ Duell/datfile.dat
cmake --preset dev && cmake --build --preset dev --target mcr_track_viewer
build/dev/mcr_track_viewer --dat /run/media/nerver/Asphalt\ Duell/datfile.dat --track 0
```

Headless single-frame captures were made with the repository's Xvfb/Mesa
setup:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s '-screen 0 1280x800x24 +extension GLX +render -noreset' \
  build/dev/mcr_track_viewer --dat /run/media/nerver/Asphalt\ Duell/datfile.dat \
  --track 0 --capture analysis/raw/mcr07/track0-default.ppm
```

Repeat with `--track 1` and `--track 2`; use
`--camera 18 -20 13 132 -25` for the alternate resource-0 view. The
`--capture` option writes a PPM into the chosen local path and exits. It does
not launch Wine or read the original executable. The full local `dev` and
`core` configure/build/CTest commands and outcomes are recorded in the PR.

To reproduce the 50-candidate geometry-preparation audit without copying
proprietary data into the repository, configure the preset with the mounted
canonical DAT and run the optional hash-gated test:

```sh
cmake --preset dev \
  -DMCR_DAT_ASSET='/run/media/nerver/Asphalt Duell/datfile.dat'
cmake --build --preset dev --target mcr_course_payload_asset_tests
ctest --preset dev -R course-candidate-local-asset --output-on-failure
```

The tile-pattern regression is graphics-free and uses synthetic input:

```sh
ctest --preset dev -R asphalt-duell-course-tile-pattern --output-on-failure
```

## Fidelity boundary and next investigation

The parser follows the traced layout and is bounds checked; successful
canonical decoding is not proof that every field or call side effect has been
reconstructed. The native output is a diagnostic spatial visualization, not
an original-renderer match. No vehicle physics, race behavior, texture or
scenery reconstruction was added.

The next implementation step is to feed the verified lookup generators from
course-loader state, implement the `FUN_0044bd80` tile loop, and verify further
clipped-draw and camera cases. Then integrate a source-derived native
environment and compare it against original captures. In parallel, correlate
ordinary selector rows and the special row with visible names and determine
the complete UI track count. MCR-07 remains in progress until a recognizable
native environment, inventory coverage, and comparison requirements are met.
