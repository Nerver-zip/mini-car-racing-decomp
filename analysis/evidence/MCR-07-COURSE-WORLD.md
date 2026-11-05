---
title: "MCR-07 Course World Evidence"
summary: "Course loader and spatial-query evidence, the traced visible tile-raster path, its first portable decoder stage, selector-table candidates, and remaining rendering work."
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
recognizable race environment. A new isolated trace located the original
course background renderer and captured its 640 x 460 RGB565 output. A
portable C++ decoder now reproduces the first compressed tile-pattern stage,
but palette expansion, tile rasterization, map/camera behavior, and native
scene integration remain to be implemented.

**Observed:** the pinned executable calls `FUN_0044bd80` before the generic
scene pass. That routine submits course tile patterns to `FUN_00406f10` and
`FUN_00406f50`; the traced RGB565 target contains a recognizable road,
markings, barriers, banners, starting gantry, terrain, and trees. For one
runtime tile, the portable `FUN_00406b20` decoder's first 256 decoded 16-bit
values match the original process buffer exactly.

**Inferred:** the 28-byte indexed face table is a spatial-query representation
separate from the visible background raster in the captured scene. Its
complete role is not proven; the sampled renderer mesh used separate vertex
and face buffers.

**Unverified:** a source-derived native course scene, original materials and
scenery outside the captured background, selector-to-display-name mapping,
complete selectable-track coverage, and original-versus-native visual
comparison. No screenshot or runtime buffer is used as a substitute for a
portable implementation.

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

## Visible course raster and tile decompression

All addresses below are for the pinned EXE and use image base `0x400000`.
The isolated run `20261105T020040Z-2022641` verified both file hashes and
captured local-only artifacts under
`analysis/raw/runtime-traces/mcr03/followup/20261105T020040Z-2022641/`.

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
   bitstream stage as groups without assigning higher-level meaning. The
   synthetic regression test covers signed 2/4/6/8-bit residuals and malformed
   input. A one-off comparison against the original tile in this run matched
   the first 256 decoded 16-bit words. The GDB artifact is a 512-byte prefix of
   the original helper buffer; this is one tile sample, not a full resource
   audit or a full renderer comparison.
6. The trace captured the tile pattern (1,024 bytes), the helper's decoded
   sample prefix (512 bytes), working-color buffer (768 bytes), lookup table
   (131,072 bytes), and the complete target (588,800 bytes). The target dump
   occurs at `0x42171d`, after the course rasterizer and before generic scene
   drawing. It was converted locally for inspection; all such binaries and
   images remain ignored under `analysis/raw/`.

The traced target demonstrates that the course rasterizer draws recognizable
environment pixels. It does not yet show that the native viewer draws them.
The sample helper's color and tile raster stages (`FUN_00406da0`,
`FUN_004073c0`, `FUN_00407610`) and the map's camera-dependent coordinate
mapping remain unresolved in portable code.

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
hash-gated `course-candidate-local-asset` parser and geometry-preparation
audit; only IDs 0–2 can be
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

The next implementation step is to port the captured tile color/raster stages
and map-row lookup from the pinned instructions, then compare a native tile
and complete reference frame against the captured original buffers. In
parallel, correlate ordinary selector rows and the special row with the
visible names and determine the complete UI track count. MCR-07 remains in
progress until at least one source-derived native environment is recognizable
and the inventory and comparison requirements are met.
