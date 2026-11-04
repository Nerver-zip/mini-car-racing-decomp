---
title: "MCR-07 Course World Evidence"
summary: "Static loader and spatial-query evidence, canonical resources, diagnostic viewer results, reproducible commands, and remaining rendering questions."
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

The primary MCR-07 deliverable is an evidence-supported native spatial view
of course-associated data in DAT resources 0, 1, and 2. Each contains a 64 x
64 height field and a separate indexed triangle set. The portable C++20 parser
and SDL3/OpenGL viewer show the decoded elevations and triangles in a
free-camera scene. This is more than the previously decoded visibility grid:
the displayed positions and topology come from the original course resource.

**Observed:** the pinned executable initializes a course object from the
resource; its object fields are consumed by height and face spatial routines;
and the three resource IDs are selected for three started-race scenes in the
existing isolated runtime evidence. The current viewer loads those same
resource payloads and successfully renders all three.

**Inferred:** the height samples encode course elevation and the indexed
triangles are related course spatial geometry. Their placement in a viewer
produces useful, visibly different course outlines.

**Unverified:** whether these triangles are the original visible road surface,
collision-only geometry, or one layer among several; original materials,
texture mapping, scenery, visibility-mask effects, and exact axis semantics;
and pixel-level parity with the game. The native colors and lighting are
diagnostic.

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

## Fidelity boundary and next investigation

The parser follows the traced layout and is bounds checked; successful
canonical decoding is not proof that every field or call side effect has been
reconstructed. The native output is a diagnostic spatial visualization, not
an original-renderer match. No vehicle physics, race behavior, texture or
scenery reconstruction was added.

The next useful experiment is to follow a known source triangle or a
height-sampled ground point through the game's scene submission and drawing
consumer, while identifying the additional scene resources needed for visible
road surface, markings, and scenery. This would distinguish render geometry
from query or collision geometry and provide a measurable point for a later
original-versus-native comparison.
